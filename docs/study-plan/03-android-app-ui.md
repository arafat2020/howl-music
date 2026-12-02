# 03 — Android app UI

## Goal

Walk the Compose tree from `MainActivity` through `HowlTheme` and `HowlNavHost`, and see how Glass, motion, and the player screens share one playback snapshot they do not own.

## Read these

| Path | What to look at |
|------|-----------------|
| `android-app/src/main/java/com/howl/music/MainActivity.kt` | `setContent`, `HowlTheme`, `HowlLaunchGate`, `HowlNavHost`, `onStart` / `onStop` |
| `android-app/src/main/java/com/howl/music/PlayerController.kt` | Builds the `MediaController` for `HowlPlaybackService` |
| `android-app/src/main/java/com/howl/music/ui/launch/HowlLaunchScreen.kt` | `HowlLaunchGate` |
| `android-app/src/main/java/com/howl/music/ui/theme/Theme.kt` | `HowlTheme`, `Atmosphere` |
| `android-app/src/main/java/com/howl/music/ui/theme/Color.kt` | `HowlPalette` |
| `android-app/src/main/java/com/howl/music/ui/theme/Shape.kt` | `HowlSpacing` |
| `android-app/src/main/java/com/howl/music/ui/theme/Typography.kt` | Type scale |
| `android-app/src/main/java/com/howl/music/ui/theme/Glass.kt` | `HowlGlass`, `canBlurBackdrop`, `howlLayers` |
| `android-app/src/main/java/com/howl/music/ui/theme/Motion.kt` | `MotionMode`, `HowlMotion`, `silkDrift` |
| `android-app/src/main/java/com/howl/music/ui/theme/Orbit.kt` | `drawGlassOrbit` |
| `android-app/src/main/java/com/howl/music/ui/nav/HowlNavHost.kt` | `Tab`, route constants, `Scaffold`, transitions |
| `android-app/src/main/java/com/howl/music/ui/player/MiniPlayer.kt` | Collapsed player |
| `android-app/src/main/java/com/howl/music/ui/player/NowPlayingScreen.kt` | `NowPlayingScreen`, `PlaybackProgress` |
| `android-app/src/main/java/com/howl/music/ui/player/TransportIcons.kt` | Glyphs and `RepeatUiMode` |
| `android-app/src/main/java/com/howl/music/ui/library/LibraryScreen.kt` | Browse UI. Data loading is segment 04. |
| `android-app/src/main/java/com/howl/music/ui/eq/EqualizerScreen.kt` | Faders. The ViewModel is segment 05’s customer and segment 10’s UI. |
| `android-app/src/main/java/com/howl/music/ui/queue/QueueScreen.kt` | `QueueUiState`, drag edit |
| `android-app/src/main/java/com/howl/music/ui/settings/DiagnosticsScreen.kt` | Renders `PlaybackOutputDiagnostics` |
| `android-app/src/main/java/com/howl/music/ui/components/HowlControls.kt` | `HowlButton` and related controls |
| `android-app/src/main/res/values/themes.xml` | `Theme.HowlMusic` and the starting theme |

## Key concepts

**The activity holds the player, the screens do not.** `MainActivity` keeps `player`, `playback`, and `queue` in `mutableStateOf`. `HowlNavHost` receives `playback: PlaybackUiState` and lambdas (`onToggle`, `onSeek`, `onPlayTrack`). Recomposition happens when those states change. The native engine is not in this module.

**Routes are strings on one `NavHost`.** In `HowlNavHost.kt`, tabs are `library`, `eq`, and `settings`. Full-screen routes are `now-playing`, `queue`, `visualizer`, and `diagnostics`. The bottom bar, including `MiniPlayer`, is omitted when the route is one of those four.

**Hidden pages stay composed.** `page()` wraps every destination. If the route is not active, it adds `clearAndSetSemantics { invisibleToUser() }`. Transitions for the player expansion use `HowlMotion` and collapse to `EnterTransition.None` when `MotionMode.Off`.

**Glass is a tint plus an optional blur.** `HowlGlass` documents itself: API 31+ blurs a colored wash (`canBlurBackdrop`); older releases use radial gradients. `frost` and `elevation` are parameters. Colors come from `MaterialTheme.colorScheme`, which `HowlTheme` installs from `HowlPalette`.

**Motion has three modes.** `MotionMode` is `Full`, `Reduced`, and `Off`. `MainActivity` passes `preferences.reducedMotion` into `HowlTheme(reduceMotion = ...)`. Segment 04 shows where that preference is stored.

**Launch gate.** `HowlLaunchGate` sits between the theme and the nav host. Read it before assuming the first frame is the library.

## Call flow

```mermaid
flowchart TD
    Start["MainActivity.onStart"] --> PC["PlayerController"]
    PC --> Attach["attachPlayer"]
    Attach --> State["playback / queue state"]
    State --> Nav["HowlNavHost"]
    Nav --> Lib["LibraryScreen"]
    Nav --> Eq["EqualizerScreen"]
    Nav --> Set["settings + DiagnosticsScreen"]
    Nav --> Mini["MiniPlayer"]
    Mini --> NP["now-playing NowPlayingScreen"]
    NP --> Q["queue"]
    NP --> V["visualizer"]
```

Seeking is gated in `MainActivity.seek`: the controller must be the current item, `pendingMediaId` must be null, and `Player.COMMAND_SEEK_IN_CURRENT_MEDIA_ITEM` must be available. The screen calls `onSeek`; it does not call `HowlEngine.seekMs`.

## Self-check

1. Which function composable owns the `NavHost`, and what is `startDestination`?
2. When is `MiniPlayer` absent, and which route constant is the expand target?
3. What does `HowlGlass` do on API levels that cannot blur a backdrop?
4. Where does reduced motion enter the composition, and which enum does the theme expose?
5. Why can a release user not open `ComponentGalleryActivity` from the settings debug buttons?

## Exercise

Pick one control on `NowPlayingScreen` (play/pause or the seek bar). Follow the lambda from the composable to the method on `MainActivity` and stop at the `MediaController` call. Write the three function names in order. Do not follow into `HowlMedia3Player` yet; that is segment 05.
