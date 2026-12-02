# 12 — Tests and debugging

## Goal

Know which failures a host test can catch, which ones need a device, and which screen shows the counters the callback already increments.

## Read these

| Path | What to look at |
|------|-----------------|
| `native/tests/CMakeLists.txt` | The real list of translation units. Prefer this over the older table in `native/tests/README.md`. |
| `native/tests/README.md` | How to run. Its coverage table stops early; the CMake file has more suites. |
| `native/tests/fixtures/README.md` | WAV fixtures |
| `scripts/run-host-native-tests.sh` | The command |
| `native/tests/test_engine_lifecycle.cpp` | State machine |
| `native/tests/test_sine_osc.cpp` | `SineOsc` |
| `native/tests/test_wav_decoder.cpp` | WAV open/read/seek |
| `native/tests/test_flac_decoder.cpp` | FLAC and `openDecoder` sniff |
| `native/tests/test_pcm_ring_buffer.cpp` | SPSC ring |
| `native/tests/test_queue_controller.cpp` | Queue order and repeat |
| `native/tests/test_process_graph.cpp` | Graph |
| `native/tests/test_graphic_eq.cpp` | Graphic EQ |
| `native/tests/test_eq_state.cpp` | `EqState` and `DspSettings` |
| `native/tests/test_analysis_snapshot.cpp` | `LevelMeter` packing |
| `native/tests/test_gapless_handoff.cpp` | `GaplessHandoff` |
| `android-app/src/test/java/com/howl/music/SmokeTest.kt` | JVM unit test, no device |
| `android-app/src/androidTest/java/com/howl/music/EngineApiInstrumentation.kt` | Device checks: `verifyLifecycle`, `verifyGapless`, `verifyGraphicResponse`, `verifyMedia3`, `verifyServicePlayback`, `verifySessionEqualizer`, `verifyOutputDiagnostics`, `verifyAudioFocus` |
| `android-app/src/androidTest/java/com/howl/music/data/db/RoomSchemaChecks.kt` | Schema |
| `android-app/src/androidTest/java/com/howl/music/data/scan/LibraryScanChecks.kt` | Scan |
| `android-app/src/main/java/com/howl/music/ui/settings/DiagnosticsScreen.kt` | What the user can see |
| `android-app/src/main/java/com/howl/music/EngineDebugActivity.kt` | Debug player, debug manifest only |
| `scripts/dsp-baseline.cpp` | Offline graph measurement |
| `scripts/dsp-stress.cpp` | Offline parametric stress |
| `scripts/profile-android.sh` | Device profiling helper. Read it before running it. |
| `docs/perf/baseline.md` | Recorded app numbers |
| `docs/perf/dsp-baseline.md` | Recorded DSP numbers |
| `docs/audits/media-load-failure-deep-dive.md` | A written investigation. Check it against `openDecoder` before trusting a conclusion. |

`native/tests/test_eq_diagnosis.cpp` is not in this list. It exists at commit `1925ae6` and is not on `main`. See segment 10.

## Key concepts

**Host tests link the engine and the DSP library, not Oboe.** `howl_native_tests` is excluded from the Android CMake build. `Engine::start` on the host only flips `EngineState`. A green host run does not mean a stream opened.

**Device checks live in one instrumentation class.** `android-app/build.gradle.kts` sets `testInstrumentationRunner` to `com.howl.music.EngineApiInstrumentation`. That class drives `HowlEngine` and a real `MediaController`. It is the place that can fail on `DeviceOpenFailed`, focus, or a gapless handoff against the emulator clock.

**Diagnostics the UI can show** come from `engine.diagnostics()` packed by `PlaybackOutputDiagnostics`. `DiagnosticsScreen.OutputFields` prints rates as hertz when the value is `> 0` and `"Unavailable"` otherwise. The service adds a route name from `AudioDeviceInfo` in `HowlPlaybackService.outputRoute` only as a label. `docs/release/known-limitations.md` says hardware rate and route can be missing, and that Android may resample after Howl.

**Underrun on the diagnostics screen is the engine counter.** For file playback that counter increments when a ring `pop` is short. It is not automatically the Oboe xrun count. Both numbers exist: `underrunCount` and `platformXruns` (`-1` when the stream cannot report one). Read `AudioOutput::copyDiagnostics` again if the screen’s number surprises you.

**Two different diagnostics entry points.** Settings → Output diagnostics is the `diagnostics` route, which composes `DiagnosticsScreen` and calls `readOutputDiagnostics`. The debug-only button labeled Engine diagnostics calls `MainActivity.openDiagnostics`. That sets `pendingDiagnostics`, replaces the current item with `MediaItem.EMPTY` when one is loaded, and `completePendingAction` starts `EngineDebugActivity` once `currentMediaItem` is null. The activity is registered only in the debug manifest.

**Stale test docs.** `native/tests/README.md` still says the suite does not cover later phases and lists four areas. `CMakeLists.txt` also compiles the FLAC, queue, graph, EQ, analysis, and gapless tests. When you add a test, the CMake list is the one `ctest` discovers.

## Call flow

```mermaid
flowchart TD
    Host["scripts/run-host-native-tests.sh"] --> G["howl_native_tests"]
    G --> Logic["decoders, ring, graph, gapless handoff state"]
    Device["instrumentation EngineApiInstrumentation"] --> So["libhowl_engine.so"]
    So --> Oboe["AudioOutput on a device or emulator"]
    UI["DiagnosticsScreen"] --> Cmd["PlaybackAnalysis.read diagnosticsOnly"]
    Cmd --> So
```

## Self-check

1. Which file decides the host test list, and which document is behind it?
2. Why can `test_engine_lifecycle.cpp` call `start` on a machine with no audio device?
3. Name one assertion-style method in `EngineApiInstrumentation` that talks to `HowlEngine` directly and one that needs a `MediaController`.
4. For a playing file, which diagnostics field counts short ring pops, and which one copies `getXRunCount`?
5. Where do you read the EQ study test that is not on `main`?

## Exercise

Read `native/tests/CMakeLists.txt` and write the ten `.cpp` files next to a word for what each protects. Then open `DiagnosticsScreen.kt` and underline every label that can display `Unavailable`. That is the list to check on a device before you trust a sample-rate comparison.
