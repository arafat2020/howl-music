# Limiter and true-peak detection

This describes the headroom trim and the limiter as they are built now.
Sources are the files named below and the JUCE 8.0.6 tree fetched for the
host build (`project(JUCE VERSION 8.0.6 ...)` in that tree's `CMakeLists.txt`).
Numbers in the "Measured" section are from the Release host runs of
`howl_native_tests` on this branch.

## Why the trim is the magnitude peak, and why the preamp is outside it

`estimateHeadroomAttenuationDb` in `native/audio-juce/src/eq/headroom.cpp`
measures only the EQ. It builds the graphic or parametric biquads, searches
the cascade magnitude (a 2048-point grid, the band centers, then a
golden-section refine), and returns

```text
max(0, 20 * log10(peakGain)) + 0.05 dB
```

`EqParams::kHeadroomMarginDb` is `0.05`. A full `0.1` does not survive the
conversion to `float` and still stay inside a 0.1 dB comparison. If the
peak is not finite or is at or below 0 dB, the trim is 0. Cuts add nothing.

The preamp is not an input to that search. Folding it in would cancel
every preamp move. The trim is subtracted from the preamp in
`ProcessGraph::Impl::consume`:

```text
gain target = preampDb - heldAttenuationDb
```

Raising the preamp by 6 dB still raises that target by 6 dB. Both the
trim and the filter crossfade ramp. An upward trim used to snap in one
sample so the cut was in place before the boost. That snap was a click
under automation, so the gain node ramps it instead. While the ramp is
behind a louder filter, the limiter is what keeps the block inside the
ceiling. A downward trim is still held for one coefficient ramp so the
old, louder filter is not heard at the new, smaller trim.

## Signal flow

`ProcessGraph::Impl::processBlock` promotes samples to `double` for the
gain and the filters, stores them back to `float` once, then limits.
The limiter runs only when `autoHeadroom` is on.

```mermaid
flowchart LR
  in[Float block] --> ws[Double workspace]
  ws --> gain["GainNode<br/>preamp minus trim, ramped"]
  gain --> graphic[Graphic EQ]
  graphic --> parametric[Parametric EQ]
  parametric --> back[One float store]
  back --> delay["Delay of lookahead frames"]
  delay --> mul["Multiply by the gain<br/>scheduled for that sample"]
  mul --> out[Float block]
  back --> det["4x peak of the undelayed block"]
  det --> env["Attack, hold, release"]
  env --> mul
```

The trim search runs on the control side, in `publish`, before the audio
thread sees the settings.

## The delay is the lookahead

`EqParams::kLimiterLookaheadSeconds` is `0.004`. `prepare` sets

```text
lookaheadFrames = round(sampleRate * 0.004)
```

and clamps that to at most `floor(sampleRate * 0.005)` and to the prepared
block size. At 48 kHz that is 192 frames, 4.0 ms. At 44.1 kHz,
`round(44100 * 0.004)` is 176 frames.

While auto-headroom is on, every sample is written into a delay of that
length and the sample that leaves is the one that entered `lookaheadFrames`
ago. `ProcessGraph::limiterLatencyFrames()` returns that count when the
delay is engaged and a fade is not in progress, and 0 while the limiter
is bypassed. `Engine::diagnostics` copies it to `limiter_latency_frames`.
The JNI diagnostics array index 15 and `EngineDiagnostics.limiterLatencyFrames`
are the same number. `formatLines()` prints `limiter lookahead=… frames`.

Oboe's own figure is separate. `AudioOutput::copyDiagnostics` stores
`AudioStream::calculateLatencyMillis()` in `output_latency_ms` when the
call succeeds. The limiter delay is not added into that millisecond value.

A cross-correlation of a flat-EQ noise burst at 48 kHz peaks at lag 192,
which is the reported value. The test allows a miss of one frame.

The attack is required to finish inside the delay. `prepare` takes

```text
attackSamples = min(0.003 * sampleRate, lookaheadFrames)
attackStep    = 1 / attackSamples
```

so a full-range drop reaches its target before the peak sample leaves.
If a caller prepares a block shorter than 3 ms, the attack shortens to
the delay. It does not let the peak out early.

### When the delay turns on, off, or the rate changes

The delay is not inserted or removed as a hard splice.

- Stream start with auto-headroom already on: the delay line is silence.
  The first `lookaheadFrames` of output are zero, then the stream is a
  pure delay. That is the alignment `FlatEnabledEqMatchesBypass` uses.
- Auto-headroom turning off while audio is flowing: the output crossfades
  from the delayed signal to the live signal over one lookahead. The
  delay line keeps being filled, so turning it back on crossfades from
  the live signal onto a delay that already holds the recent input.
- Auto-headroom turning on after audio has already passed undelayed: same
  crossfade, live to delayed, over one lookahead.
- `prepare` while the limiter was already delaying (a sample-rate change
  does this): the old line is discarded and the next lookahead crossfades
  from the last output sample into the new delay, instead of stepping to
  zero. `prepare` while the limiter was bypassed leaves it bypassed, so a
  preamp-only graph is not delayed.

A 1 kHz full-scale sine through those three transitions stayed at the
sine's own sample-to-sample slope (ratio 0.998 against
`2 sin(π·1000/48000)`). That check is a one-off probe, not a locked test.

## Attack, hold, and release

| Control | Value |
|---|---|
| Attack | 0.003 s, or the delay if that is shorter |
| Hold | 0.020 s |
| Release | 0.150 s |

`prepare` turns attack and release into full-range linear steps:

```text
attackStep  = 1 / attackSamples
releaseStep = 1 / max(1, 0.150 * sampleRate)
holdSamples = max(1, round(0.020 * sampleRate))
```

A step of that size moves gain from 0 to 1, or from 1 to 0, in the named
time. A smaller move finishes sooner. This is not an exponential time
constant.

For each new sample the detector produces a true peak. The target gain is
`sampleTarget / peak` when the peak is above 1.0, otherwise 1.0.
`sampleTarget` is the −0.1 dBTP ceiling divided by
`kReconstructionMargin` (1.15). A hard step, reconstructed by a 64-tap
4× Kaiser, overshoots its sample height by about 1.12. The margin keeps
that reconstruction at or under the ceiling. The envelope then:

1. Drops to a lower target immediately and refreshes the hold.
2. Holds an equal target, so a repeating crest does not pump.
3. Counts the hold down when the target is higher, then moves toward it
   by `releaseStep`, snapping to exactly 1.0 on the step that would
   reach or pass it.

One backward pass then limits how fast the gain may fall:
`earlier = min(earlier, later + attackStep)`. The pass is over the delay
plus the new block, once per block, not once per sample. The gain that
multiplies a sample is the gain that was scheduled when that sample
entered, after later peaks have been allowed to pull it down.

One gain is used for every channel. The detector takes the max across
channels first.

## True-peak detection

Oversampling factor: **4**. For each sample the detector keeps the sample
and three fractional phases, at 0.25, 0.5, and 0.75
(`kPhases = 3`, fraction `(phase + 1) / 4`).

The product filter is an 8-tap sinc (`sin(πx) / (πx)`), windowed by a
Kaiser window of β = 8. Each phase is normalized so its taps sum to 1.
`prepare` then scales every tap so a 48-frequency by 8-phase sine grid,
up to 0.45 times the sample rate, does not read above 1. Without that
scale a legal full-scale sine is reported as a true-peak over and the
limiter leaves the unity-gain path.

This is **not** a JUCE `dsp::Oversampling` filter. QA asked which of
those filters is used. None. `juce::dsp::Oversampling` in JUCE 8.0.6
offers `filterHalfBandFIREquiripple` and `filterHalfBandPolyphaseIIR`,
at factors `2^n` from 2 to 16, and it inserts its own latency
(`juce_Oversampling.h`). Howl does not call it. The same native limiter
runs with `HOWL_WITH_JUCE` off or on.

The 8-tap kernel is not accurate enough on its own to certify the
output. An earlier build with no delay reported 0.988553 on its own meter
while a 32/64/128-tap Kaiser read 1.03 to 1.07 on the same edge. The
tests therefore measure with a separate 64-tap, β = 10, 4× Kaiser in
`native/tests/limit_checks.h` (`ReferenceTruePeak4x`). That class does
not call the limiter and does not share its kernel. It is **unknown**
whether either kernel matches the true-peak filter in ITU-R BS.1770.
That filter was not implemented here.

### Ceiling

`EqParams::kTruePeakCeilingDb` is `-0.1`. The linear ceiling is
`pow(10, -0.1 / 20)`, about 0.988553. The gain target uses
`ceiling / 1.15` when the detected peak is above 1.0 (0 dBFS).

The engagement threshold and the output ceiling are different on
purpose. A 0 dBFS sine is above −0.1 dBTP. Engaging there would change
it. `EqHeadroomLevel.FlatEnabledEqMatchesBypass` compares the output with
the dry buffer after shifting by the reported latency, and requires the
max difference to be at most 1e-6. Measured difference is 0: while the
gain stays 1, the output is the input delayed and nothing else.
`EqParams::kLimiterCeiling` (`0.999`) is still declared. The limiter does
not use it.

## No-op, in the delayed sense

"No-op" means the gain is exactly 1, not that the buffer is unshifted.
When every scheduled gain that leaves the delay is 1, the sample is
copied rather than multiplied. Sub-threshold audio is bit-identical to
the input after the delay. A quiet block does not skip the delay, or the
delay would appear and disappear with the signal.

If the gain is still below 1 from an earlier peak, the hold and release
run until it is exactly 1.0. Invalid `prepare` arguments leave the
limiter unprepared, and `process` returns without writing.

## CPU

`EqHeadroomLevel.LimiterBlockCpuP99` measures `ProcessGraph::process` of
512 stereo frames at 48 kHz, preamp +12 dB, every graphic band at +12 dB,
so the limiter is engaged. It fails if the 99th percentile of 400 calls
is 100 µs or more.

Measured on the Release host build of this commit:

- JUCE off: **67.0 µs**
- JUCE on: **68.3 µs**

That is the whole graph, not the limiter alone. A split of the limiter's
share was not measured. It is **unknown**.

## How to tune it

The knobs are the `EqParams` constants in
`native/audio-juce/include/howl/dsp/eq/eq_params.h`, plus
`TruePeakLimiter::kReconstructionMargin` and `kTaps`. `prepare` reads
the constants. `process` does not allocate or lock.

- Lookahead: `kLimiterLookaheadSeconds`, hard-capped at 5 ms and at the
  prepared block. This is a real delay, reported as latency.
- Attack, hold, release: the three `kLimiter*` time constants. The
  impulse test allows recovery only for `release + lookahead`.
- Margin: `kReconstructionMargin`. Lower it and a hard step's reference
  true peak climbs. The step test fails above 1.0.
- Kernel: `kTaps` and the Kaiser β in `designKernel`. More taps cost
  more of the p99 budget. The tests do not use this kernel.

## Why `juce::dsp::Limiter` is not enough

Judged from the JUCE 8.0.6 sources.

`juce::dsp::Limiter` (`modules/juce_dsp/widgets/juce_Limiter.h`) is
documented there as a simple limiter with two compressors and a hard
clipper at 0 dB. `process` runs the two compressors, multiplies by a
smoothed output volume, then `FloatVectorOperations::clip` to ±1.0.
There is no oversampling, no true-peak detector, and no lookahead.

`juce_Limiter.cpp` `update()` fixes the first compressor at threshold
−10 dB, ratio 4, attack 2 ms, release 200 ms. The second uses the
caller's threshold, ratio 1000, attack 0.001 ms, and the caller's
release. The default threshold is −10 dB and the default release is
100 ms. Bypass copies the input. It does not delay, and it does not
implement a unity gain below a 0 dBFS true-peak threshold.

JUCE's `Interpolators::WindowedSinc` (`juce_Interpolators.h`) is a
201-point sinc with `algorithmicLatency` of 100 samples. It is a
resampler building block, not a 4× true-peak meter, and it is not used
here.

## Tests that lock this behavior

| Test | What it locks |
|---|---|
| `EqState.AutomaticHeadroomAccountsForCombinedBoostAndPreamp` | Trim within 0.1 dB of the EQ magnitude peak, preamp excluded. No sample above 1.0. Reference 4× peak at or below 1.0. |
| `EqState.AutoHeadroomCapsMixedSignalPeaksDuringRapidEdits` | Same ceiling bounds on the reference meter, no flat-top run of 3, SMPTE IMD under 1%, edit deltas under 2× the steady max, linked channels, no allocation in `process`. |
| `EqDiagnosis.AutoHeadroomHoldsTheSteadySine` | Preamp is +12 dB. Reference ceiling bounds, IMD under 1%, THD under 1% on a 1 kHz sine. |
| `EqDiagnosis.HeadroomKeepsMixedSignalBelowCeiling` | Reference ceiling bounds, no flat-top, IMD under 1%, no NaN or inf. |
| `EqRepair.HeadroomBoundsTheMixedSignalWithTheLimiter` | Same bounds as the diagnosis mixed-signal test. |
| `EqRepair.HeadroomBoundsStackedFullScaleImpulse` | No sample above 1.0, no NaN or inf, gain back to exactly 1.0 within release plus lookahead. |
| `EqHeadroomLevel.LimiterBlockCpuP99` | p99 under 100 µs per 512 stereo frames. |
| `EqHeadroomLevel.LimiterStepToPlus6dBFS_TruePeakBounded` | Silence, then a step that is +6 dBFS after the preamp, at 44.1 kHz and 48 kHz. Reference 4× peak at or below 1.0. |
| `EqHeadroomLevel.LimiterReportedLatencyMatchesMeasuredDelay` | Cross-correlation lag within 1 frame of `limiterLatencyFrames()`. |
| `EqHeadroomLevel.AutomationClicksStayUnderTwiceSineSlope` | Random ±12 dB band edits about every 10 ms. Every sample step stays under 2× the steady +12 dB sine slope. |
| `EqHeadroomLevel.FlatEnabledEqMatchesBypass` | Enabled flat EQ, compared after the reported delay. Max difference at most 1e-6. Measured 0. |
| `EqHeadroomLevel.AllCutTrimIsZero` | All bands at −12 dB, trim within 0.1 dB of 0. |
| `EqHeadroomLevel.AllBoostLosesUnderHalfDbAtTheResponsePeak` | Full-scale sine at the response peak stays within 0.5 dB of full scale. |
| `EqHeadroomLevel.RaisingPreampRaisesOutput` | Preamp +6 dB on the same boost raises the output. |
| `EqHeadroomLevel.BassBoostStaysNearTheMagnitudeTrim` | Low-band boost at 60 Hz stays within 1 dB of dry. |

The reference meter for every true-peak number above is
`howl::test::ReferenceTruePeak4x`.
