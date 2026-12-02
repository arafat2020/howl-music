# EQ study notes

This branch splits the equalizer into small pieces without changing what it does.
The distortion is still there. Search the code for `QA-FINDING` (causes) and
`QA-OPT` (things worth changing later). The owner's builder implements the fixes.

The measurement behind this note is `EqDiagnosis` in `native/tests/test_eq_diagnosis.cpp`.

## Signal flow

File playback reaches the graph as interleaved float32, from the decoder through
the ring buffer, inside the Oboe callback. The graph does not see integer PCM.
`ProcessGraph::process` runs four stages, in this order, in place:

```mermaid
flowchart LR
    in[Interleaved float32]
    pre[Preamp ramp]
    geq[Graphic peaks]
    peq[Parametric biquads]
    guard[Sample peak guard]
    out[Same buffer to Oboe]

    in --> pre --> geq --> peq --> guard --> out
```

One mode is active. Graphic mode clears the parametric targets to identity.
Parametric mode clears the graphic gains to 0 dB. During the 20 ms crossfade
both can be slightly away from bypass at once.

The peak guard runs only when `autoHeadroom` is true. That flag defaults to
false, and `nativeApplyEqState` never sets it. The Android screen therefore
plays the path with the guard skipped.

## What each knob does

Ranges and defaults live on `EqParams` in `include/howl/dsp/eq/eq_params.h`.

Preamp, decibels to linear amplitude, then a linear ramp of that amplitude over
`N = ceil(0.020 * sampleRate)` samples:

```text
target = 10^(dB / 20)
step   = (target - current) / N
```

Clamped to [-24, +12] dB. 0 dB is exactly unity after the ramp finishes.

Peaking band, RBJ cookbook. `A` is the square root of the linear gain:

```text
A     = 10^(gainDb / 40)
omega = 2 pi f / sampleRate
alpha = sin(omega) / (2 Q)
b0 = 1 + alpha A,  b1 = -2 cos(omega),  b2 = 1 - alpha A
a0 = 1 + alpha / A, a1 = b1,            a2 = 1 - alpha / A
```

The stored coefficients are divided by `a0`. Center gain is `gainDb`.

Graphic bands are ten of those peaks at fixed centers from 31.25 Hz to 16 kHz,
Q fixed at sqrt(2), gain clamped to [-12, +12] dB. The audio loop does not
store the five normalized coefficients. It stores a residual form that is the
same filter:

```text
mix = (b0 - a0) / a0
y   = x + mix * residual
```

`mix` is 0 at 0 dB, so a flat graphic band is bit-exact unity and is skipped.

Low shelf and high shelf use the same RBJ shelf with `alpha = sin(omega) / (2 Q)`
(the Q form, not the shelf-slope form). Low shelf uses direction `+1` and high
shelf uses direction `-1`. That sign is the only difference between
`low_shelf.cpp` and `high_shelf.cpp`. Parametric Q is clamped to [0.3, 10],
frequency to [20, 22000] Hz, gain to [-12, +12] dB.

Coefficient ramps are linear in the stored coefficients for 20 ms. For a
stable second-order denominator the stability region is convex, so a ramp
between two stable filters stays stable. It does not keep the magnitude
response inside the endpoint gains. One extreme morph measured here peaked at
13.1 dB between a +12 dB shelf and a -12 dB shelf.

## Where the distortion comes from

The filters are linear. A coherent THD check of a quiet sine, including every
graphic band at +12 dB and a low shelf at +12 dB, was under 0.00001%. There
were no NaNs. Coefficients match an independent RBJ peak to 0.000000 dB.

The shipping graph then applies that linear boost to a signal that is already
near full scale, and nothing turns it down.

Measured on a 512-frame stereo sine at the band frequency, auto-headroom off,
after the ramp had settled. "Clipped frames" means samples outside [-1, 1].
"THD after clip" is harmonics 2 through 8 of those samples hard-limited to
[-1, 1], which is what a float full-scale device does with them.

| Case | 44.1 kHz peak | 44.1 kHz frames outside [-1, 1] | THD after hard clip |
|---|---:|---:|---:|
| One band +12 dB, 0.80 sine at 1 kHz | 3.185 | 8173 / 10240 | 32.2% |
| All ten bands +12 dB, 0.80 sine at 500 Hz | 6.652 | 9266 / 10240 | 38.8% |
| All ten bands +12 dB, 1.00 sine at 500 Hz | 8.315 | 9450 / 10240 | 39.7% |
| Same, plus preamp +12 dB | 33.103 | 10056 / 10240 | 41.2% |
| Same stacked case with auto-headroom on | 0.989 | 0 / 10240 | at the noise floor |

48 kHz matched these peaks within 0.01. `EqDiagnosis.DefaultFullScaleStackedBoostExceedsFullScale`
locks the full-scale stacked case: peak above 8, and more than 90% of the
measured frames outside [-1, 1].

Checked and not the cause of that clipping:

- Coefficients are not rebuilt every block. Graphic coefficients are rebuilt
  on the audio thread only on the block where the target changes, then ramped.
  Filter state is not cleared by that rebuild. A 0 to +12 dB ramp of a full-scale
  1 kHz sine peaked at 3.981, which is exactly the settled gain, not a click spike.
- Preamp and bands convert dB with `10^(dB/20)` and `10^(dB/40)`. They do not
  treat dB as a linear multiply.
- Q of 0 and frequencies at or above Nyquist become an identity filter. They
  do not go unstable.
- Prepared stereo keeps a state per channel. Left-only input leaves the right
  channel at 0. `EqDiagnosis.MonoPrepareSmearsAStereoBuffer` shows the other
  case: prepare for 1 channel and pass interleaved stereo, and the silent
  right channel moves (measured right peak 0.140 from a 0.2 left sine). The
  Oboe path prepares with the stream's channel count and refuses a ring that
  does not match, so playback does not hit this.
- `prepare` is called with the opened stream rate, including when a track
  change reopens the stream. A file whose rate the stream cannot open is
  rejected. The EQ is not running at a stale rate on the success path.
- `process` does not allocate. The existing allocation test covers the callback,
  and the diagnosis run counted 0 allocations inside `process`.
- There is no float-to-int conversion in the EQ. WAV int16 is scaled by
  1/32768 on the way in. Oboe is opened as float.

The optional headroom path is a second, smaller distortion source. It is not
what the app turns on. For a steady sine it does hold the level (the row
above). For the mixed parametric fixture used in `docs/perf/dsp-validation.md`
(two tones plus a sample of 0.99 every 997 frames, snapshot B, preamp +12 dB),
the static magnitude grid is not a peak bound. Before the guard existed, that
fixture peaked at about 1.50. With the guard, this study measured the peak at
exactly 0.999, which is the limiter ceiling, at both 44.1 and 48 kHz.
`EqDiagnosis.HeadroomLimiterPinsTheMixedSignal` locks the 44.1 kHz case.
The guard's instant attack and 50 ms release change the waveform whenever
they engage.

## Gap versus Poweramp

Poweramp claims below are from the product page
[powerampapp.com](https://powerampapp.com/) unless a row says otherwise.
Anything that page does not specify is marked unknown. This is not a listening
test against Poweramp.

| Topic | Poweramp, as documented | Howl | Gap |
|---|---|---|---|
| Graphic bands | 5 to 32, including ISO 10, 15, and 31 | Fixed 10, octave centers 31.25 Hz to 16 kHz | Fewer layouts |
| Parametric bands | Up to 64. Low pass, high pass, band pass, peak, low shelf, high shelf. Per band on L+R, L, or R | Up to 10. Peak, low shelf, high shelf. Always both channels | Fewer bands, fewer types, no per-channel bands |
| Band range | Gain ±15 dB, Q 0.1 to 12, 20 Hz to 24 kHz | Gain ±12 dB, Q 0.3 to 10, 20 Hz to 22 kHz | Narrower |
| Preamp | ±24 dB | -24 dB to +12 dB | Less boost |
| Headroom | A headroom gain reduction exists. "No Headroom Gain Reduction" is an option that keeps full output gain on DAP wired outputs. "Smooth Tone Gains" lowers the boost near maximum volume | Static trim of estimated boost + 0.1 dB, off by default, not wired to the app | The documented Poweramp protection is on unless the user disables it. Howl's is off |
| Limiter | Linked across both channels, threshold 0 dBFS. The Limit button lights while gain is reduced | Linked sample guard at 0.999, only if auto-headroom is on. Instant attack, 50 ms release | Same job, different threshold and release. Howl's is off in the app. Attack and release curves beyond that sentence are unknown for Poweramp |
| Precision | "Biquad filters with 64-bit coefficients and state." "EQ filters always run in 64-bit, even in the default Float32 pipeline." | Coefficients and recursive state are double. Each band writes float32 before the next band | The inter-band signal is not 64-bit |
| Parameter changes | Unknown, other than Smooth Tone Gains and a dynamic engine reconfiguration. Zipper behavior is not specified | 20 ms linear ramp of amplitude or coefficients. No zipper on a held graphic ramp in the measurement above | Howl's ramp is known. Poweramp's ramp time is unknown |
| Latency and block cost | "No allocations, locks or blocking calls on the audio path." No millisecond latency and no per-block CPU figure on the page | No allocations or locks in `process`. 512-frame stereo, 10 bands at +12 dB, fresh input each call, -O2: p50 21.1 us and p99 27.1 us at 44.1 kHz, p50 21.1 us and p99 28.0 us at 48 kHz. That is about 0.23% of an 11.6 ms block at 44.1 kHz | Poweramp's CPU number is unknown, so there is no speed claim either way |
| Sample rate and hi-res | 44.1 kHz through 768 kHz, follow-track rate, family-matched upsampling so a 44.1 kHz track does not land on 48 kHz | Callback rate is the file rate when Oboe can open it. Otherwise playback is rejected. No designed 96k to 768k mode | Howl has no hi-res output mode of its own |
| Resampler | SoX, cutoff adjustable from 80% to 99% | No resampler in the engine. If the hardware rate differs from the callback rate, Oboe is asked for Medium conversion quality | Different resampler, and Howl does not expose a cutoff |
| Tone | Bass 20 to 250 Hz (90 Hz default, up to +22.5 dB, Q 0.1 to 2) and treble 5 to 15 kHz (10 kHz default, up to +15 dB, Q 0.1 to 2) | None. The graphic bands are the only tone controls | Missing |
| Loudness | ReplayGain is named as a DSP stage on the same page. The target loudness is not given there | No ReplayGain. The A/B screen says loudness matching is unavailable | Missing. Poweramp's LUFS target is unknown from that page |

## Optimization plan

Ranked by what it would change for the listener or the callback. None of this
is done on this branch.

1. Turn on headroom for the app path, and make the trim a real peak bound or
   keep the limiter from being the thing that catches ordinary boosts.
   Expected gain: the 32% to 41% clipped THD above goes away for the measured
   sines. Risk: every preset gets quieter, and the current limiter will still
   pump on signals the magnitude grid misses. Wire it in
   `nativeApplyEqState` and `EqParams::autoHeadroom`.

2. Replace the instant-attack sample guard with a short lookahead or a softer
   knee, or fix the estimator so the guard rarely engages.
   Expected gain: the mixed fixture stops sitting on 0.999. Risk: a lookahead
   adds latency. The guard is `applySamplePeakGuard`.

3. Keep the sample in double until the end of the chain instead of casting to
   float after every band.
   Expected gain: small. The quiet THD was already ~0, so this is not the
   distortion. It is the gap versus a 64-bit EQ pipeline. Risk: the float
   identity tests are bit-exact today and would need new tolerances. The casts
   are marked `QA-OPT` in the two process loops.

4. Build graphic coefficients on the control thread, next to the parametric
   ones, instead of inside `GraphicEq::process`.
   Expected gain: a `pow` and a few trig calls leave the callback on knob
   moves. The steady-state cost is already ~21 us, so this does not show up
   in the all-bands benchmark. Risk: low if the published coefficients are the
   ones the ramp already consumes.

5. Raise Oboe's sample-rate conversion quality when the hardware rate is not
   the file rate, or resample in the engine with a known cutoff.
   Expected gain: less imaging when Android is not running at the file rate.
   Risk: more CPU in the Oboe resampler, outside this graph. Marked in
   `oboe_output.cpp`. This does not fix the clipping.

6. Skip work that is already skipped for a flat graphic band, and enable
   flush-to-zero on the callback.
   Expected gain: little on the boosted benchmark (silence after a boost cost
   the same ~21 us, because the bands were still active). Worth it if many
   bands sit at 0 dB or the signal decays into denormals. Risk: low.
   `ScopedNoDenormals` is the missing piece. Do not add it by pulling JUCE
   into the Android build just for that helper. A platform FTZ scope is enough.

## How to add a band

Parametric types are the three files under `src/eq/`. To add a low pass:

1. Add a value to `ParametricFilterType`.
2. Create `src/eq/low_pass.cpp` with a function that returns a normalized
   `BiquadCoefficients`, divided by a0, using the same `omega` and `alpha` as
   the peak.
3. Call it from `makeParametricFilter` in `coefficient_factory.cpp`. Leave the
   stability test in place. A band that fails it must keep returning identity,
   or the ramp can leave the unit circle.
4. Teach `isValidParametricBand` the new type. Out-of-range Q and frequency
   must still return false.
5. The audio thread does not need a new runner. `processDirectForm1` already
   processes whatever coefficients you published. Do not give the new band its
   own state unless it is not a biquad.
6. Extend the headroom scan only if the new band's peak is not at DC, Nyquist,
   or its center frequency. Otherwise the trim will be short and the limiter
   will engage.
7. Add a rendered-tone check next to the ones in `test_eq_state.cpp`.
   `EqDiagnosis.DefaultFullScaleStackedBoostExceedsFullScale` currently expects
   the oversized peak, so it fails once a headroom fix brings that sine back
   inside full scale. Update it in the same change. A new boost band makes
   the current peak larger.
