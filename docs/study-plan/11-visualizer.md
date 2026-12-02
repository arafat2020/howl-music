# 11 — Visualizer

## Goal

See that the drawing is a consumer of the analysis snapshot from segment 08, polled through the Media3 command from segment 05, and that reduced motion never starts that poll.

## Read these

| Path | What to look at |
|------|-----------------|
| `android-app/src/main/java/com/howl/music/ui/visualizer/VisualizerScreen.kt` | `VisualizerScreen`, `VisualizerBody`, `WolfRing`, `LevelBars`, `Style` |
| `android-app/src/main/java/com/howl/music/ui/visualizer/RingPalette.kt` | `ringPalette`, `ThemeRings` |
| `android-app/src/main/java/com/howl/music/ui/theme/Orbit.kt` | `drawGlassOrbit`, used by the player as well |
| `android-app/src/main/java/com/howl/music/MainActivity.kt` | `readAnalysis` |
| `android-media/src/main/java/com/howl/music/media/PlaybackAnalysis.kt` | Bundle keys |
| `android-media/src/main/java/com/howl/music/media/HowlMedia3Player.kt` | `readAnalysis`, `ANALYSIS_LEASE_MS`, `stopAnalysis` |
| `native/audio-engine/include/howl/analysis_snapshot.h` | What `peak` and `rms` mean |
| `android-app/src/main/java/com/howl/music/ui/nav/HowlNavHost.kt` | The `visualizer` route and the `readAnalysis` parameter |

## Key concepts

**The screen does not hold an engine.** `VisualizerScreen` takes `readAnalysis: suspend () -> AnalysisSnapshot`. `MainActivity.readAnalysis` sends `PlaybackAnalysis.read` with an empty bundle. The service puts `PEAK` and `RMS` on the result. A missing controller or a missing session command becomes `AnalysisSnapshot.Silent`.

**Polling is 50 ms, and only while playing with full motion.** `live` is `playback.isPlaying && !reducedMotion`, and `reducedMotion` is true whenever `LocalMotionMode.current` is not `MotionMode.Full`. When `live` is true, `produceState` runs `repeatOnLifecycle(RESUMED)` and loops: read, `smooth` toward the sample, `displayLevel`, `delay(50)`. The `finally` block clears the levels. When `live` is false, `VisualizerBody` is given fixed levels `0.18` and `0.34` and the poll does not run.

**Two drawings, one measurement.** `Style` is remembered with `rememberSaveable`. `Pulse` draws `WolfRing`. The other style draws `LevelBars`. Both use `VisualizerLevels`. The chips and the play button sit in a second `HowlGlass`.

**Color can come from the cover.** `rememberTrackRing` loads artwork at 128 pixels on `Dispatchers.IO` through `ArtworkRepository` and `Bitmap.ringPalette()`. Failure or a missing URI uses `ThemeRings`. In `MotionMode.Full` the three colors animate over 680 ms; otherwise they `snap`.

**Enabling analysis is lazy and leased.** The first successful `HowlMedia3Player.readAnalysis` while playing calls `engine.setAnalysisEnabled(true)`. Each read removes and reposts `expireAnalysis`. When the lease fires, or when playback pauses, `setAnalysisEnabled(false)` runs. On the native side the callback checks `analysisEnabled` before `LevelMeter::publish`. A stopped or paused engine returns an empty snapshot from `Engine::analysis` and from `AudioOutput::analysis` while paused.

**The meter is the block that just played, including a silent tail.** Segment 08: ring mode publishes the whole callback buffer. A short `pop` therefore lowers RMS even though `ProcessGraph` did not see the zeros. The visualizer smooths that again in `smooth`. Read that function so you know it is a UI filter, not a second DSP stage.

## Call flow

```mermaid
sequenceDiagram
    participant V as VisualizerScreen
    participant M as MainActivity
    participant P as HowlMedia3Player
    participant E as HowlEngine
    participant CB as onAudioReady
    CB->>CB: LevelMeter.publish
    loop every 50 ms while playing and motion is Full
        V->>M: readAnalysis
        M->>P: custom command analysis.READ
        P->>E: setAnalysisEnabled once, then analysis
        E-->>V: peak, rms
    end
```

## Self-check

1. What two conditions make `live` true, and what levels does the body use when they are false?
2. Which process enables the native meter, the composable or the player?
3. Why can the ring colors change when the track changes even though peak and RMS did not?
4. What does the `finally` block in the poll guarantee if you leave the screen mid-loop?
5. Is `displayLevel` applied before or after `smooth`? Read the two calls in the loop.

## Exercise

Count how many times analysis is read per second while the visualizer is live (`delay(50)`). Then find `ANALYSIS_LEASE_MS` in `HowlMedia3Player` and decide whether a 50 ms poll keeps the lease alive. Write the comparison. If the constant is shorter than the gap between reads, say what `stopAnalysis` would do between polls.
