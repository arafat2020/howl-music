# 05 — Playback service and media

## Goal

Follow one play command from `MediaController` through `HowlPlaybackService` and `HowlMedia3Player` until it becomes `HowlEngine.start`. Learn which behavior lives in Kotlin (shuffle, repeat-all, focus) and which is handed to native code.

## Read these

| Path | What to look at |
|------|-----------------|
| `android-media/src/main/java/com/howl/music/media/HowlPlaybackService.kt` | `onCreate`, `onGetSession`, `PlaybackCallback` |
| `android-media/src/main/java/com/howl/music/media/HowlMedia3Player.kt` | Constructor, `handleSetPlayWhenReady`, `startOrResumeStream`, `refreshPosition`, `prime` |
| `android-media/src/main/java/com/howl/music/media/AudioFocusPolicy.kt` | `acquire`, focus-loss cases |
| `android-media/src/main/java/com/howl/music/media/PlaybackQueue.kt` | `Action`, `edit` command |
| `android-media/src/main/java/com/howl/music/media/PlaybackEqualizer.kt` | `read`, `apply`, `Settings` |
| `android-media/src/main/java/com/howl/music/media/PlaybackAnalysis.kt` | `read`, `PEAK`, `RMS`, `DIAGNOSTICS_ONLY` |
| `android-media/src/main/java/com/howl/music/media/PlaybackOutputDiagnostics.kt` | Bundle fields the diagnostics screen reads |
| `android-media/src/main/java/com/howl/music/media/MediaModulePlaceholder.kt` | Leftover placeholder type, if you stumble on the name |
| `android-app/src/main/java/com/howl/music/ui/eq/EqualizerViewModel.kt` | `connect`, `submit`, `apply` |
| `android-app/src/main/java/com/howl/music/PlayerController.kt` | Session token and listener |

## Key concepts

**One service, one player, one engine.** `HowlPlaybackService` says so in its class comment. `onGetSession` returns the session only for the app’s own uid or a trusted controller. `onConnect` gives the app process the custom session commands and gives other trusted controllers a smaller transport set.

**Commands are synchronous on the player looper.** `HowlMedia3Player` extends `SimpleBasePlayer`. The class comment says create, command, and release it on `looper`. `command {}` runs the body immediately, catches `RuntimeException`, and then `schedulePoll()`.

**The engine is created at player construction.** The `engine` property calls `HowlEngine.create()` and `enableGaplessTransport()`. Failure closes the engine and throws. `HowlPlaybackService.onCreate` catches that, logs `Could not create the playback engine`, and `stopSelf()`.

**Play is prepare, then start or resume.** `handleSetPlayWhenReady(true)` sets `playWhenReady` and, if the state is `STATE_READY`, calls `startOrResumeStream`. That method asks `AudioFocusPolicy.acquire()`. If focus is refused, it clears `playWhenReady` and returns. If `started` is already true it calls `engine.resume()`. Otherwise it calls `engine.start()`, then `engine.seekMs` when the requested position is not 0, then `prime` for the next item.

**Gapless priming is a Kotlin decision.** `prime` calls `engine.setGaplessNext(path, token, nativeToken)`. `refreshPosition` notices when `snapshot.handoffToken` changes, moves `current` to the primed entry, and primes the following track. Repeat-all is `successor`, not native `RepeatMode.All`. `setNativeRepeatMode` sends `HowlEngine.RepeatMode.One` only when Media3 repeat is one and `prime` succeeded; otherwise it sends `RepeatMode.None`.

**Shuffle does not reshuffle the current item.** `shuffleUpcoming` runs Fisher–Yates on `playlist.subList(index + 1, playlist.size)` and then `prime`.

**EQ and meters are custom session commands, not Player commands.**

- `PlaybackEqualizer.apply` → `player.applyEqualizer` → `engine.applyEqState` when enabled, otherwise `engine.resetEqToFlat`.
- `PlaybackAnalysis.read` without `DIAGNOSTICS_ONLY` → `player.readAnalysis()`, which enables analysis, posts `expireAnalysis` after `ANALYSIS_LEASE_MS`, and returns `engine.analysis()`.
- The same command with `DIAGNOSTICS_ONLY` fills gapless status, underruns, callbacks, and `PlaybackOutputDiagnostics.write`.

**Focus loss pauses.** `AudioFocusPolicy` treats `AUDIOFOCUS_LOSS`, `LOSS_TRANSIENT`, and `LOSS_TRANSIENT_CAN_DUCK` as `onFocusLost`. The player wires that to `interruptPlayback`, which calls `pausePlayback`. `ACTION_AUDIO_BECOMING_NOISY` does the same. Ducking is not a volume change in this code; `setWillPauseWhenDucked(true)` is set, and the listener still pauses.

**Sources can be staged files.** `HowlPlaybackService` keeps a cache directory `playback-sources-<uuid>`. `onAddMediaItems` is the place to read how a content URI becomes a file path the native `load` can open. `discardSource` deletes staged files whose parent is that directory.

## Call flow

```mermaid
sequenceDiagram
    participant UI as MainActivity
    participant S as HowlPlaybackService
    participant P as HowlMedia3Player
    participant F as AudioFocusPolicy
    participant E as HowlEngine
    UI->>S: play
    S->>P: handleSetPlayWhenReady true
    P->>F: acquire
    F-->>P: granted
    P->>E: start
    P->>E: seekMs if position is not 0
    P->>E: setGaplessNext
    loop poll
        P->>E: transport
        P->>P: refreshPosition
    end
```

EQ from the fader:

```mermaid
sequenceDiagram
    participant VM as EqualizerViewModel
    participant S as PlaybackCallback
    participant P as HowlMedia3Player
    participant E as HowlEngine
    VM->>S: SessionCommand com.howl.music.eq.APPLY
    S->>P: applyEqualizer
    P->>E: applyEqState or resetEqToFlat
```

## Self-check

1. What does the player do in its constructor before any media item exists?
2. Why does repeat-all not call `HowlEngine.RepeatMode.All`?
3. Which session command string reads peak and RMS, and which extra boolean switches that command to diagnostics?
4. What happens if `AudioFocusPolicy.acquire` returns false inside `startOrResumeStream`?
5. `readAnalysis` enables analysis and schedules `stopAnalysis`. What makes the lease renew, and what happens when the player is not playing?

## Exercise

In `HowlMedia3Player`, list every `engine.` call inside `startOrResumeStream`, `pausePlayback`, and `stopStream`, in order. Mark which ones run only when `started` is already true. This list is the contract segment 06 must satisfy.
