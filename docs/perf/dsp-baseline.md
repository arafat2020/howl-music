# Phase 9.1 DSP baseline

Measured on an ARM64 Mac using the same JUCE-disabled C++ processing backend compiled into Howl for Android. The runner calls the production `ProcessGraph` directly. It does not include Oboe, the Android audio callback, a device route, or downstream clipping. On retry, the ARM64 Android probe ran on the Pixel emulator (Android 16 / API 36, build BE2A.250530.026.D1). The 70 tests from the existing JUCE-enabled host test binary also passed.

## Measurements

The source is a deterministic stereo sine at 0.8 full scale, generated continuously across 256-frame blocks. Each frequency runs for two seconds, and the second is scored. Single-band runs apply +12 dB at each band center. The combined-boost run sets every graphic band to +12 dB and samples the ten band centers. Preamp is 0 dB in these runs.

| Sample rate | Flat / bypass at 1 kHz | Single band at center | All bands at 500 Hz | Preamp ramp from 0 to +12 dB | 1 kHz preset onset delta / settled gain | DSP-only block p50 / p99 |
|---|---|---|---|---|---|---|
| 44.1 kHz | Exact identity | +12 dB | +18.397 dB, peak 6.652 | 882 frames / 20 ms | 0.0000663 / +12 dB | 17.50 / 22.83 µs |
| 48 kHz | Exact identity | +12 dB | +18.403 dB, peak 6.656 | 960 frames / 20 ms | 0.0000561 / +12 dB | 15.63 / 21.63 µs |

The Android probe matched the host response data, transition frame counts and preset deltas to the probe’s printed precision. At 44.1 kHz its DSP-only p50/p99 were 17.29/36.88 µs per 256-frame block, and at 48 kHz they were 15.58/21.71 µs. The probe ran as an Android shell executable without an output route.

The 500 Hz case had the largest peak among the ten sampled centers at each rate. A linear peak above 1.0 identifies samples outside the full-scale range inside the float graph. The probe recorded 39,900 such frames at 44.1 kHz and 43,000 at 48 kHz out of one second each. That establishes a reason to add headroom. It does not establish how a real output route handles those samples.

The preset onset delta compares the first processed sample with the dry sample while switching from Flat to +12 dB at 1 kHz. Settled gain uses the 100–200 ms window. Timing is from one host run of 4,000 measured process calls after warm-up, with all ten bands toggled between +6 and −6 dB every 16 blocks. Instrumenting Oboe on a device remains necessary to establish callback timing and underruns.

The emulator’s installed debug app also passed the full `EngineApiInstrumentation` regression. Its built-in speaker diagnostics reported 44.1 kHz and 48 kHz app streams and a 48 kHz hardware rate in both cases. The service snapshots showed 0 cumulative app underruns at 44.1 kHz and 11 at 48 kHz, with 0 platform XRuns in both. These snapshots cover different scenarios. The controlled analysis windows and WAV/FLAC gapless boundaries each reported zero added underruns. Callback duration was outside the instrumentation’s reported metrics.

## Proposed acceptance budgets

These are Phase 9.2 starting targets for Howl. Confirm the timing targets on Android before using them as release criteria.

| Area | Target |
|---|---|
| Identity | Exact Flat and Bypass sample identity in the DSP harness. Check Bypass with boosts configured. |
| Response | Rendered versus calculated steady-state magnitude within 0.25 dB at 44.1 and 48 kHz at safe test levels. Include individual filters, overlapping bands, cuts and frequencies approaching Nyquist. |
| Overload | With optional automatic headroom active, zero samples above full scale on the steady-state near-full-scale sine and combined-boost fixtures. Report transient and multitone excursions separately. A frequency-response estimate cannot guarantee a peak bound for arbitrary program material. |
| Transitions | Preserve the 20 ms preamp ramp. At both rates, keep the measured 1 kHz preset onset delta within 0.001 linear full scale and reach within 0.25 dB of the target by the 100–200 ms window. Exercise rapid edits and check for nonfinite samples and audible switching artifacts. |
| Callback | On the same Android target, rate, block size and workload, target DSP p99 within 10% of the callback period and zero added underruns versus the matched Flat run. Measure Android separately from host timing. |

## Reproduce

From the repository root, build and run the host probe. The output includes a CSV response table plus transition and timing lines.

```sh
clang++ -O2 -std=c++20 -DHOWL_WITH_JUCE=0 -Inative/audio-juce/include \
  scripts/dsp-baseline.cpp native/audio-juce/src/process_graph.cpp \
  native/audio-juce/src/gain_node.cpp native/audio-juce/src/graphic_eq.cpp \
  native/audio-juce/src/parametric_filter.cpp \
  -o /tmp/howl-dsp-baseline
/tmp/howl-dsp-baseline
```

For the ARM64 Android probe, substitute the NDK’s `aarch64-linux-android26-clang++` for `clang++`, add `-static-libstdc++`, and use a separate output path. Push that binary to `/data/local/tmp` on the selected device, run it with `adb shell`, and remove it after collection. This runs the production DSP graph under Android. Use app playback on the same device to measure the actual Oboe route, callback and underruns.

## Listening and reference checks

The [Poweramp reference notes](../decisions/poweramp-dsp-reference.md) establish static findings. Runtime checks and listening preferences are pending. No representative music excerpts were supplied or selected during this run. Use locally owned 15–30 second WAV or FLAC excerpts with isolated kick and bass, close vocals, sparse acoustic detail, and a dense transient passage. Record file and time range, sample rate, device and output route. Match playback levels within 0.5 dB using the same measurement for both versions and keep the route and system volume fixed.

For the reference run, record how quickly each control can be reached, whether recalling a Graphic preset changes mode, how changing preamp and headroom affects level, and whether the limiter changes the peaks or recovery envelope of a stepped-level signal. Use generated signals for measurement and the selected excerpts for listening. Record listener preference and audible tradeoffs independently of level and performance data.
