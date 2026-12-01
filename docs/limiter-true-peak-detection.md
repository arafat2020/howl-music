# Limiter and true-peak detection

This describes the headroom trim and the limiter as they are built on
`cursor/fix-eq-distortion-57b6`. It is not a proposal. Sources are the
files named below and the JUCE 8.0.6 tree fetched for the host build
(`project(JUCE VERSION 8.0.6 ...)` in that tree's `CMakeLists.txt`).

## Why the trim is the magnitude peak, and why the preamp is outside it

`estimateHeadroomAttenuationDb` in `native/audio-juce/src/eq/headroom.cpp`
measures only the EQ. It builds the graphic or parametric biquads, searches
the cascade magnitude (a 2048-point grid, the band centers, then a
golden-section refine), and returns

```text
max(0, 20 * log10(peakGain)) + 0.05 dB
```

`EqParams::kHeadroomMarginDb` is `0.05`. A full `0.1` does not survive the
conversion to `float` and still stay inside a 0.1 dB comparison, which is
why the margin is smaller than the test window. If the peak is not finite
or is at or below 0 dB, the trim is 0. Cuts therefore add nothing.

The preamp is not an input to that search. The comment in
`estimateHeadroomAttenuationDb` states the reason: folding the preamp into
the peak would cancel every preamp move. The trim is subtracted from the
preamp inside `ProcessGraph::Impl::consume`
(`native/audio-juce/src/process_graph.cpp`):

```text
gain target = preampDb - heldAttenuationDb
```

Raising the preamp by 6 dB still raises that target by 6 dB. An increase
in trim is applied immediately, so a louder boost cannot fade in ahead of
the cut. A decrease is held for one coefficient-ramp so the old, louder
filter is not heard at the new, smaller trim.

The earlier impulse-response sum is not used. It over-read cuts and bass.
That comparison is the study in `native/audio-juce/README_EQ.md`, not a new
measurement in this document.

## Signal flow

The audio-thread block is `ProcessGraph::Impl::processBlock`. Samples are
promoted to `double` for the gain and the filters, stored back to `float`
once, then limited.

```mermaid
flowchart LR
  in[Float block] --> ws[Double workspace]
  ws --> gain["GainNode<br/>preamp minus trim"]
  gain --> graphic[Graphic EQ]
  graphic --> parametric[Parametric EQ]
  parametric --> back[One float store]
  back --> lim["TruePeakLimiter<br/>only if autoHeadroom"]
  lim --> out[Float block]
```

`protectPeaks` is `autoHeadroom`. When that flag turns off, the limiter
resets. Engine playback turns the flag on. A `ProcessGraph` left at the
default does not.

The trim itself is computed on the control side, in `publish`, before the
audio thread sees the settings. The audio thread does not search the
magnitude response.

## The limiter as built

Class: `howl::TruePeakLimiter` in `native/audio-juce/include/howl/dsp/eq/headroom.h`
and `native/audio-juce/src/eq/headroom.cpp`.

One gain is applied to every channel. The detector takes the maximum
absolute value across channels at each sample and at each interpolated
phase, then the envelope is a single `gain_`.

### Lookahead and the latency it adds

`EqParams::kLimiterLookaheadSeconds` is `0.004`. `prepare` sets

```text
lookaheadFrames = round(sampleRate * 0.004)
```

and clamps that to at most `floor(sampleRate * 0.005)` and to the prepared
block size. At 48 kHz that is 192 frames, 4.0 ms. At 44.1 kHz, `round(44100 * 0.004)`
is 176 frames.

`ProcessGraph::limiterLatencyFrames()` returns that count. `Engine::diagnostics`
copies it to `limiter_latency_frames`. The JNI diagnostics array and
`EngineDiagnostics.limiterLatencyFrames` surface the same number, and
`formatLines()` prints `limiter lookahead=… frames`.

Oboe's own figure is separate. `AudioOutput::copyDiagnostics` stores
`AudioStream::calculateLatencyMillis()` in `output_latency_ms` when the
call succeeds. The limiter lookahead is not added to that number.

The lookahead does **not** delay the samples. The detector reads ahead
inside the current block, shapes the gain, and writes the same block.
While the block's true peak is at or below 0 dBFS and the gain is already
1, `process` returns without multiplying and without shifting. A permanent
delay line would move a full-scale sine off the dry buffer and fail
`EqHeadroomLevel.FlatEnabledEqMatchesBypass`.

So the added sample delay on the bypass path is 0. The 4.0 ms figure is
how far inside the block the gain envelope can see, and it is what the
engine reports as limiter latency. A peak in the first samples of a block
cannot be anticipated from the previous callback, because those samples
have already been returned.

### Attack, hold, and release

Times, from `EqParams`:

| Control | Value |
|---|---|
| Attack | 0.003 s |
| Hold | 0.020 s |
| Release | 0.150 s |

`prepare` turns attack and release into full-range linear steps:

```text
attackStep  = 1 / max(1, attackSeconds * sampleRate)
releaseStep = 1 / max(1, releaseSeconds * sampleRate)
holdSamples = max(1, round(holdSeconds * sampleRate))
```

A step of that size moves gain from 0 to 1, or from 1 to 0, in exactly the
named time. A smaller reduction finishes sooner. This is not an exponential
time constant. An exponential approach never lands on exactly 1.0 inside
one time constant, and in `float` it stalls near 1.

Per sample, after the 4x scan:

1. The lookahead window maximum is the largest true peak in
   `[n, min(blockEnd, n + lookahead))`. Past the end of the block the
   interpolator holds the last sample. It does not read those missing
   samples as zeros. A zero pad is a step, and the kernel reports the step
   as a peak.
2. The raw target is `ceiling / peak` when that peak is above 1.0, otherwise
   1.0. `ceiling` is `10^(-0.1 / 20)`, stored as `float`.
3. A hold keeps the lowest target. An equal target refreshes the hold. A
   higher target (a quieter stretch) counts the hold down and, once it
   expires, moves the gain toward that target by `releaseStep`, snapping
   to exactly 1.0 on the step that would reach or pass it.
4. Walking backward, if the next sample's gain plus `attackStep` is lower
   than this sample's gain, this sample is lowered to that. The drop
   therefore arrives over the attack instead of in one sample, for a peak
   the block can see in advance.
5. The envelope is then the gain. Samples are multiplied only when the
   gain is not exactly 1.

The 20 ms hold exists so a 60 Hz crest does not let the gain rise and snap
back every half-cycle. The absolute-value period of 60 Hz is about 8.3 ms,
which is longer than the 4 ms lookahead and shorter than the hold.

### True-peak detection

Oversampling factor: **4**. For each sample the detector keeps the sample
and three fractional phases, at 0.25, 0.5, and 0.75 of a sample
(`kPhases = 3`, fraction `(phase + 1) / 4`).

The filter is an 8-tap sinc (`sin(πx) / (πx)`), windowed by a Kaiser window
of β = 8. Each phase is normalized so its taps sum to 1, which sets the DC
gain to 1. `prepare` then scales every tap down if a 48-frequency by
8-phase sine grid, up to 0.45 times the sample rate, reads above 1. A short
kernel can sit a hair over unity; without that scale a legal full-scale
sine is reported as a true-peak over and the limiter leaves bypass.

This is **not** a JUCE `dsp::Oversampling` filter. QA asked which of those
filters is used. None. `juce::dsp::Oversampling` in the JUCE 8.0.6 tree
offers two designs, `filterHalfBandFIREquiripple` and
`filterHalfBandPolyphaseIIR`, at factors `2^n` from 2 to 16, and it inserts
its own latency (`juce_Oversampling.h`). Howl does not call it. The native
limiter is the one that runs with `HOWL_WITH_JUCE` either off or on.

Why this kernel instead of that class:

- The bypass path has to be bit-identical. A half-band up/down pair delays
  the samples even when the gain is 1.
- `dsp::Oversampling` is built to run a nonlinear process at the higher
  rate. This limiter only needs the intersample peak of the 1x block.
- The Android playback graph does not require the JUCE DSP module.

It is also **unknown** whether this 8-tap kernel matches the true-peak
filter in ITU-R BS.1770. That filter was not implemented here.

### Ceiling

`EqParams::kTruePeakCeilingDb` is `-0.1`. The linear ceiling is
`pow(10, -0.1 / 20)`. The gain target uses that value when the detected
peak is above 1.0 (0 dBFS).

The engagement threshold and the output ceiling are different on purpose.
A 0 dBFS sine is above −0.1 dBTP. Engaging at −0.1 dBTP would change it,
and `EqHeadroomLevel.FlatEnabledEqMatchesBypass` requires a max difference
of 0 against the dry buffer. Signals above 0 dBFS true peak are pulled to
the −0.1 dBTP ceiling, which is what keeps the measured 4x peak at or
below 1.0. The measured limited peak in the host tests was 0.988553.

`EqParams::kLimiterCeiling` (`0.999`) is still declared. The limiter does
not use it.

## No-op

`TruePeakLimiter::process` returns without writing the buffer when the
block true peak is at or below 1.0 and `gain_` is already 1.0. History is
captured first, so the next block's interpolator still sees a continuous
tail. There is no multiply on that path, so the output is the input bits.

If the gain is still below 1 from an earlier peak, a quiet block is not a
bypass. The hold and release run until the gain is exactly 1.0.

Invalid `prepare` arguments (non-finite or non-positive rate, non-positive
block size or channel count) leave the limiter unprepared, and `process`
then returns. `reset` sets the gain to 1, clears the hold, and zeroes the
FIR history.

## CPU

`EqHeadroomLevel.LimiterBlockCpuP99` measures `ProcessGraph::process` of
512 stereo frames at 48 kHz, with auto-headroom, preamp +12 dB, and every
graphic band at +12 dB, so the limiter is engaged. It fails if the 99th
percentile of 400 calls is 100 µs or more.

Measured on the Release host build that produced commit `66d16f3`, before
these docs:

- JUCE off: **74.654 µs**
- JUCE on: **72.499 µs**

That is the whole graph, not the limiter alone. A split of the limiter's
share of those microseconds was not measured. It is **unknown**.

## How to tune or extend it

The knobs are the `EqParams` constants in
`native/audio-juce/include/howl/dsp/eq/eq_params.h`. `prepare` reads them.
Nothing in `process` allocates or locks. Buffers are sized in `prepare`.

- Lookahead: `kLimiterLookaheadSeconds`, hard-capped at 5 ms and at the
  prepared block. Lengthening it lets the attack see further, but only
  inside the block.
- Attack and release: `kLimiterAttackSeconds`, `kLimiterReleaseSeconds`.
  The steps above are full-range. `EqRepair.HeadroomBoundsStackedFullScaleImpulse`
  allows recovery only for `release + lookahead`, so a longer release
  widens that test's window and a shorter one shrinks it.
- Hold: `kLimiterHoldSeconds`. Shorter than a low-frequency half-cycle, the
  gain pumps and SMPTE IMD rises. The tests want IMD under 1% at preamp
  +12 dB.
- Ceiling and threshold: `kTruePeakCeilingDb`, and the `1.0f` comparison
  in `process`. Moving the threshold below 0 dBFS makes the flat
  full-scale sine fail the bit-identical test.
- Kernel: `kTaps` and the Kaiser β in `designKernel`. More taps cost more
  of the p99 budget. The same kernel is what
  `interleavedTruePeak4x` uses, so a test and the limiter agree by
  construction. That helper allocates. It is not for the audio thread.

Extending it to a real sample delay of the lookahead would make the
reported latency match a delayed stream. It would also move every sample,
including the bypass path, and the flat test would have to change. That
has not been done.

## Why `juce::dsp::Limiter` is not enough

Judged from the JUCE 8.0.6 sources, not from a wrapper.

`juce::dsp::Limiter` (`modules/juce_dsp/widgets/juce_Limiter.h`) is
documented there as "a simple limiter with standard threshold and release
time controls, featuring two compressors and a hard clipper at 0 dB."
`process` runs `firstStageCompressor`, then `secondStageCompressor`,
multiplies by a smoothed output volume, then
`FloatVectorOperations::clip` to exactly ±1.0. There is no oversampling,
no true-peak detector, and no lookahead in that class.

`juce_Limiter.cpp` `update()` fixes the first compressor at threshold
−10 dB, ratio 4, attack 2 ms, release 200 ms. The second uses the caller's
threshold, ratio 1000, attack 0.001 ms, and the caller's release. The
default threshold member is −10 dB and the default release is 100 ms.
Bypass copies the input block unchanged. It does not implement "gain
exactly 1.0 below a 0 dBFS true-peak threshold."

That is a different processor from the one these tests lock: a linked
4x peak check, a −0.1 dBTP output ceiling, a finite attack that can see
4 ms ahead, a release that reaches exactly 1.0, and a bit-identical no-op
at or below 0 dBFS. The hard clip at ±1.0 is the behavior the earlier
sample guard already had, and the one the mixed-signal tests now forbid
(no run of three samples within 1e-4 of the ceiling).

JUCE's windowed-sinc interpolator (`juce::Interpolators::WindowedSinc` in
`juce_Interpolators.h`) is also not this detector. Its
`algorithmicLatency` is 100 samples and each evaluation sums 201 crossings
(`numCrossings = 100`). It is a resampler building block, not a 4x
true-peak meter, and it was not used.

## Tests that lock this behavior

| Test | What it locks |
|---|---|
| `EqState.AutomaticHeadroomAccountsForCombinedBoostAndPreamp` | Trim within 0.1 dB of the EQ magnitude peak, preamp excluded. No sample above 1.0. 4x peak at or below 1.0. |
| `EqState.AutoHeadroomCapsMixedSignalPeaksDuringRapidEdits` | Same ceiling bounds, no flat-top run of 3, SMPTE IMD under 1%, edit deltas under 2x the steady max, linked channels, no allocation in `process`. |
| `EqDiagnosis.AutoHeadroomHoldsTheSteadySine` | Preamp is +12 dB, so the limiter may work. Ceiling bounds, IMD under 1%, THD under 1% on a 1 kHz sine. |
| `EqDiagnosis.HeadroomKeepsMixedSignalBelowCeiling` | Ceiling bounds, no flat-top, IMD under 1%, no NaN or inf. |
| `EqRepair.HeadroomBoundsTheMixedSignalWithTheLimiter` | Same bounds as the diagnosis mixed-signal test. |
| `EqRepair.HeadroomBoundsStackedFullScaleImpulse` | No sample above 1.0, no NaN or inf, gain back to exactly 1.0 within release plus lookahead. |
| `EqHeadroomLevel.LimiterBlockCpuP99` | p99 under 100 µs per 512 stereo frames. |
| `EqHeadroomLevel.FlatEnabledEqMatchesBypass` | Enabled flat EQ, max difference from dry at most 1e-6. Measured difference was 0. |
| `EqHeadroomLevel.AllCutTrimIsZero` | All bands at −12 dB, trim within 0.1 dB of 0. |
| `EqHeadroomLevel.AllBoostLosesUnderHalfDbAtTheResponsePeak` | Full-scale sine at the response peak stays within 0.5 dB of full scale. |
| `EqHeadroomLevel.RaisingPreampRaisesOutput` | Preamp +6 dB on the same boost raises the output. |
| `EqHeadroomLevel.BassBoostStaysNearTheMagnitudeTrim` | Low-band boost at 60 Hz stays within 1 dB of dry. |
