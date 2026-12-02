# 01 — Overview and architecture

## Goal

Name the four Gradle modules, the three native libraries, and the one thread rule that every later segment depends on. After this segment you should be able to point at the file that owns a feature without opening the whole tree.

## Read these

| Path | What to look at |
|------|-----------------|
| `settings.gradle.kts` | `include(":android-app")`, `:android-media`, `:audio-bridge` |
| `docs/04-repository-structure.md` | Intended module boundaries. Packages it calls “later” now exist. |
| `README.md` | What the shipping app claims: local player, ten-band EQ, charcoal/lime UI |
| `docs/release/known-limitations.md` | Formats, gapless limits, USB DAC still unverified |
| `android-app/src/main/AndroidManifest.xml` | `MainActivity`, `ScanActivity`, audio read permissions |
| `android-app/src/debug/AndroidManifest.xml` | Debug-only activities |
| `android-media/src/main/AndroidManifest.xml` | `HowlPlaybackService` |
| `native/CMakeLists.txt` | `audio-juce`, `audio-engine`, and `audio-android` only when `ANDROID` |
| `audio-bridge/src/main/cpp/CMakeLists.txt` | The one shared library, `howl_engine` |
| `native/audio-engine/include/howl/engine.h` | Class comment: control thread vs audio callback |
| `native/audio-engine/include/howl/status.h` | `Status`, `EngineState` |

## Key concepts

**Four Gradle modules, one process.** `android-app` is the Compose application (`com.howl.music`). `android-media` is a library that owns the Media3 session. `audio-bridge` is a library that loads `libhowl_engine.so` and exposes `HowlEngine`. `native/` is not a Gradle module. The bridge’s CMake file adds it as a subdirectory.

**Three static native libraries, one `.so`.** `howl_audio_juce` holds the DSP graph. `howl_audio_engine` holds transport, decode, the ring, and the queue, and it links the DSP library. `howl_audio_android` holds the Oboe stream and is built only for Android. `audio-bridge/src/main/cpp/CMakeLists.txt` links those into the shared library `howl_engine`.

**Two clocks.** The control thread is the player looper inside `HowlMedia3Player`. It may open files, seek, and change EQ targets. The audio callback is `AudioOutput::Impl::onAudioReady`. The comment on that function says: no alloc, no log, no JNI, no locks on the ring/graph path. `docs/README.md` states the same rule in the working rules.

**The app does not play from Compose.** `MainActivity` binds a `MediaController`. The service owns the `HowlEngine`. UI custom commands (`PlaybackEqualizer`, `PlaybackAnalysis`, `PlaybackQueue`) are how screens reach the engine without holding the native handle.

**Debug activities are not in the release manifest.** `EngineDebugActivity`, `ArtworkPreviewActivity`, and `ComponentGalleryActivity` are declared only in `android-app/src/debug/AndroidManifest.xml`. `MainActivity` shows their buttons when `BuildConfig.DEBUG` is true.

## Call flow

A track tap does not touch Oboe directly.

```mermaid
sequenceDiagram
    participant UI as MainActivity
    participant MC as MediaController
    participant Svc as HowlPlaybackService
    participant P as HowlMedia3Player
    participant E as HowlEngine
    participant N as howl::Engine
    UI->>MC: setMediaItems / play
    MC->>Svc: MediaSession
    Svc->>P: handleSetMediaItems / handleSetPlayWhenReady
    P->>E: setPlayMode, load, start
    E->>N: howl_engine_* via JNI
    Note over N: DecodeWorker fills PcmRingBuffer
    Note over N: onAudioReady pops, then ProcessGraph::process
```

`HowlPlaybackService.onCreate` constructs `HowlMedia3Player`, which constructs `HowlEngine.create()` and calls `enableGaplessTransport()` before any track is chosen. If that status is not 0, the player closes the engine and throws.

## Self-check

1. Which Gradle module is allowed to call `System.loadLibrary("howl_engine")`, and which module is the application that depends on it?
2. Why is `audio-android` absent from a host build of `native/CMakeLists.txt`?
3. Name the two threads that must not do each other’s work, and one function that is allowed on each.
4. Where does a release build hide `EngineDebugActivity`?
5. Which document in `docs/` is stale about the “current phase,” and what should you trust instead?

## Exercise

On paper, list every top-level directory you can see from the repo root. Mark each as Gradle module, native library, docs, or other. Then open `settings.gradle.kts` and `native/CMakeLists.txt` and correct the list. You should end with three Gradle includes and three native `add_subdirectory` calls, one of them conditional.
