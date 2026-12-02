# 10 — DSP in this codebase

## Goal

Read the graph that actually runs on a callback: who publishes targets, who consumes them, and which features the Android UI can reach. This segment documents `main`. A short note at the end points at an older EQ layout that is not in the tree.

## Read these

| Path | What to look at |
|------|-----------------|
| `native/audio-juce/include/howl/dsp/process_graph.h` | `prepare`, `process`, `applyEqState`, `applyDspSettings`, `backendName` |
| `native/audio-juce/src/process_graph.cpp` | `Impl`, `publish`, `consume`, `process`, `estimateAttenuation`, `ParametricStage` |
| `native/audio-juce/src/gain_node.h` | Ramp fields |
| `native/audio-juce/src/gain_node.cpp` | `process` |
| `native/audio-juce/include/howl/dsp/graphic_eq.h` | `kBandCentersHz`, `FilterState`, `responseCoefficients` |
| `native/audio-juce/src/graphic_eq.cpp` | `makePeak`, `process` |
| `native/audio-juce/include/howl/dsp/parametric_filter.h` | `ParametricFilterType`, `isValidParametricBand` is in the `.cpp` |
| `native/audio-juce/src/parametric_filter.cpp` | `makeParametricFilter`, `magnitude` |
| `native/audio-juce/include/howl/dsp/eq_state.h` | `EqState`, `DspSettings`, `kEqBandCount`, `EqMode` |
| `native/audio-juce/CMakeLists.txt` | `HOWL_WITH_JUCE` |
| `native/audio-engine/src/engine.cpp` | `setPreampGainDb`, `applyEqState`, `prepareProcessGraphLocked` |
| `audio-bridge/src/main/cpp/jni_api.cpp` | `nativeApplyEqState`, `nativeGraphicEqResponse` |
| `android-app/src/main/java/com/howl/music/ui/eq/ListeningPresets.kt` | `Warmth`, `Vocal presence`, `Bass definition` |
| `native/tests/test_process_graph.cpp` | What the graph promises |
| `native/tests/test_graphic_eq.cpp` | Band behavior |
| `native/tests/test_eq_state.cpp` | Parametric and `autoHeadroom` cases |
| `scripts/dsp-baseline.cpp` | Host measurement of `ProcessGraph` |
| `scripts/dsp-stress.cpp` | Host stress of `applyDspSettings` |
| `docs/decisions/juce-license.md` | Why `juce_dsp` is optional |
| `docs/decisions/poweramp-dsp-reference.md` | Reference notes, not the running code |
| `docs/perf/dsp-baseline.md` | Recorded numbers. Re-read the script before quoting them. |

## Key concepts

**The graph runs in place on the callback.** `ProcessGraph::process` returns immediately if the impl is missing, the pointer is null, `frames <= 0`, the graph is not prepared, or `bypassed` is true. Otherwise:

1. `consume()` swaps in a pending settings slot if the control side published one.
2. `gain.process` — smoothed preamp, already reduced by headroom attenuation when that was published.
3. `eq.process` — ten graphic bands. In parametric mode, `consume` publishes zeros here so this stage is flat.
4. `parametric.process` — up to ten biquads. In graphic mode their target filters stay at the default identity, and an identity band with no ramp left is skipped.
5. `protectSamplePeaks` — runs only when the consumed settings have `autoHeadroom`.

**Targets move through three slots.** `Impl` has `slots[3]`, `writeSlot`, `readSlot`, and `exchangeSlot`. `publish` fills the writer’s slot and exchanges it with `kPending` set (`1u << 2`). `consume` exchanges only when that bit is set. The comment says each side owns its slot until the exchange. `targetMutex` is held by `setTargetGainDb`, `setEqBandGainDb`, `applyDspSettings`, `resetEqToFlat`, and the `prepare` publish. `process` does not lock.

**`applyEqState` is the graphic path.** It constructs `DspSettings{state}`, so `mode` stays `EqMode::Graphic`, `autoHeadroom` stays false, and `parametricBandCount` stays 0. That is what JNI and `HowlMedia3Player.applyEqualizer` call. Invalid non-finite gains return false and leave the previous target. Finite gains are clamped.

**Parametric mode and automatic headroom are real, and the player does not send them.** `applyDspSettings` accepts `EqMode::Parametric`, a band count, and `autoHeadroom`. `isValidParametricBand` requires type peak, low shelf, or high shelf; frequency 20..22000 Hz; gain `-12..12`; Q `0.3..10`. `scripts/dsp-stress.cpp` and `native/tests/test_eq_state.cpp` call `applyDspSettings` directly. No `howl_engine_*` function takes a `DspSettings`.

**Graphic coefficients have two builds.** `GraphicEq::makePeak` uses `juce::dsp::IIR::ArrayCoefficients<double>::makePeakFilter` when `HOWL_WITH_JUCE` is 1, with gain `10^(dB/20)` and Q `sqrt(2)`. The `#else` branch is the Audio EQ Cookbook peaking form with `10^(dB/40)` as `A` and `alpha = sin(omega)/(2Q)`. Both paths then convert to the residual-mix representation. Android defaults `HOWL_WITH_JUCE` to OFF, so a device build uses the `#else` branch. A host build defaults ON and fetches JUCE 8.0.6. `ProcessGraph::backendName()` returns `"juce_dsp"` or `"native"` to match. The CMake target is named `howl_audio_juce` in both cases. JUCE types do not appear in `process_graph.cpp`.

**The response curve uses the five-coefficient form.** `GraphicEq::responseCoefficients` turns the residual `(mix, a1, a2)` into `b0 = 1+mix`, `b1 = a1`, `b2 = a2-mix`, `a1`, `a2`. `nativeGraphicEqResponse` multiplies magnitudes and adds preamp, clamped. The EQ screen can call `HowlEngine.graphicEqResponse` without a running engine. That function does not include `autoHeadroom` attenuation, because it never sees a `DspSettings`.

**Presets are ten floats plus a preamp.** `ListeningPresets.kt` defines `Flat`, `Warmth`, `Vocal presence`, and `Bass definition`. The three colored presets use preamp `-3 dB`. `EqualizerViewModel` can A/B two `ListeningPreset`s through `EqComparison`. The player still applies them as one `EqState`.

**Bypass is two different switches.** `ProcessGraph::setBypassed` makes `process` return without touching samples. The player does not call it when the user disables EQ. `HowlMedia3Player.applyEqualizer` calls `resetEqToFlat` instead, which publishes a default `DspSettings` and lets the 20 ms ramp reach unity. `Engine::prepareProcessGraphLocked` sets bypass to false once, when the stream starts.

**Identity is an optimization, not a mode flag.** `GraphicEq::process` continues past a band whose residual mix is 0 and whose ramp is finished, and it clears that band’s `FilterState`. `GainNode::process` skips the steady loop when `current_ == 1`. Flat EQ is cheap because of those checks, not because the graph is removed.

## History that is not on `main`

Commit `1925ae6` (merge of PR #7) contains a split of the EQ into per-file modules and a diagnosis test. PR #9, merge commit `c1511a5` on `main`, does not contain those files. They are absent from the current tree:

- `native/audio-juce/include/howl/dsp/eq/` (`coefficient_factory.h`, `denormal.h`, `direct_form.h`, `eq_params.h`, `headroom.h`, `high_shelf.h`, `low_shelf.h`, `peak_band.h`, `smoothing.h`)
- `native/audio-juce/src/eq/` (the matching `.cpp` files)
- `native/audio-juce/README_EQ.md`
- `native/tests/test_eq_diagnosis.cpp`

To read that layout, use `git show 1925ae6:<path>`. Do not look for those paths on `main`. The same commit also contains `docs/limiter-true-peak-detection.md`, `docs/libsoxr-resampler.md`, `native/audio-juce/include/howl/dsp/playback_process.h`, `native/tests/test_eq_headroom_level.cpp`, `native/tests/test_eq_repair.cpp`, and `native/tests/limit_checks.h`, which are also absent from `main`. Current headroom behavior is `estimateAttenuation` and `protectSamplePeaks` in `process_graph.cpp`.

## Call flow

```mermaid
sequenceDiagram
    participant UI as EqualizerViewModel
    participant P as HowlMedia3Player
    participant E as Engine
    participant G as ProcessGraph
    participant CB as onAudioReady
    UI->>P: APPLY EqState
    P->>E: applyEqState
    E->>G: applyEqState
    Note over G: publish under targetMutex
    CB->>G: process
    Note over G: consume, GainNode, GraphicEq, ParametricStage, protectSamplePeaks
```

## Self-check

1. List the calls inside `ProcessGraph::process` in order, and name the condition that skips all of them.
2. Why does disabling EQ in the player ramp to flat instead of setting `bypassed`?
3. Which build, host or Android, compiles `juce::dsp::IIR::ArrayCoefficients::makePeakFilter` by default?
4. What does `applyEqState` leave unchanged when the preamp is NaN?
5. Name two files that exist at `1925ae6` and not on `main`, and the function on `main` that currently estimates boost.

## Exercise

Open `ListeningPresets.kt` and copy the `Warmth` band array onto paper next to `GraphicEq::kBandCentersHz`. Mark which centers are cuts and which are boosts. Then find the single `if` in `GraphicEq::process` that will, after the ramp, stop processing a band whose target is `0 dB`. Do not change the preset.
