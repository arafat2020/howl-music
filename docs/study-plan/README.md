# Howl study plan

A reading plan for the owner of this repository. It follows the code on `main`. It does not change the app.

The engineering docs under `docs/` were written as a phased plan. `docs/README.md` still says the current phase is 2.3. The source has moved past that: library scan, Media3 playback, a ten-band EQ, gapless handoff, a visualizer, and the glass UI are all in the tree. When a phase doc and a source file disagree, trust the source file named in that segment.

## How to use this

Read in order the first time. Each segment names files and symbols that exist. Open those files. Do the exercise before the next segment. The DSP track is segments 09 and 10; do not skip 07 and 08, because the graph only runs inside the audio callback those segments describe.

Suggested pace is focused reading, not calendar time. The DSP segments are the long ones.

| # | Segment | Focus | Suggested time |
|---|---------|--------|----------------|
| 01 | [Overview and architecture](01-overview-architecture.md) | Modules, threads, one playback path | 45 min |
| 02 | [Build and tooling](02-build-and-tooling.md) | Gradle, CMake, NDK, host tests | 40 min |
| 03 | [Android app UI](03-android-app-ui.md) | Compose, theme, Glass, navigation | 75 min |
| 04 | [Library and data](04-library-and-data.md) | Room, scan, playlists, presets, artwork | 50 min |
| 05 | [Playback service and media](05-playback-service-and-media.md) | MediaSession, player, focus, queue | 80 min |
| 06 | [Kotlin–native bridge](06-kotlin-native-bridge.md) | JNI, `HowlEngine`, C API | 55 min |
| 07 | [Native engine, decode, and queue](07-native-engine-decode-and-queue.md) | `Engine`, decoders, ring, gapless | 80 min |
| 08 | [Native audio output](08-native-audio-output.md) | Oboe callback, sine vs ring | 50 min |
| 09 | [DSP fundamentals](09-dsp-fundamentals.md) | Rate, buffers, gain, biquads, realtime rules | 90 min |
| 10 | [DSP in this codebase](10-dsp-in-this-codebase.md) | Graph, nodes, EQ state, JUCE switch | 120 min |
| 11 | [Visualizer](11-visualizer.md) | Analysis feed and the two drawings | 40 min |
| 12 | [Tests and debugging](12-tests-and-debugging.md) | Host gtest, instrumentation, diagnostics | 50 min |
| 13 | [Exercises and next steps](13-exercises-and-next-steps.md) | A short path after the tour | 40 min, then ongoing |

Segments 04 and 07 are in the plan because those subsystems exist and the rest of the app is hard to follow without them. The sample outline folded them into UI and output.

## One picture to keep

```mermaid
flowchart LR
    UI["android-app Compose"] --> Media["android-media HowlPlaybackService"]
    Media --> Bridge["audio-bridge HowlEngine"]
    Bridge --> JNI["jni_api.cpp"]
    JNI --> Engine["howl::Engine"]
    Engine --> Worker["DecodeWorker"]
    Worker --> Ring["PcmRingBuffer"]
    Ring --> Oboe["AudioOutput onAudioReady"]
    Oboe --> Graph["ProcessGraph"]
    Graph --> Speaker["Oboe stream"]
    Oboe --> Meter["LevelMeter"]
    Meter --> UI
```

Control calls (`load`, `seek`, EQ updates) stay off the audio callback. The callback only pops the ring, runs `ProcessGraph::process`, and publishes a level snapshot.

## What this plan does not cover

- Third-party headers in `native/third_party/dr_libs/` beyond the fact that `FlacDecoder` uses them.
- The product brief PDF, except as the original intent document named from `docs/README.md`.
- EQ study modules that are not on `main`. Segment 10 points at commit `1925ae6` for that history.
