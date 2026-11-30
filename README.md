<p align="center">
  <img src="android-app/src/main/res/drawable-nodpi/howl_wolf_splash.webp" width="180" alt="Howl’s lime-lit wolf logo">
</p>

# Howl Music

Howl is a local music player for Android with a native audio engine, a ten-band equalizer, and a charcoal interface with lime and violet accents.

## A quick tour

| Now Playing | Equalizer |
| --- | --- |
| <img src="docs/evidence/readme-now-playing.png" width="270" alt="Howl Now Playing with playback, seek, shuffle, repeat, and Visualizer controls"> | <img src="docs/evidence/readme-equalizer.png" width="270" alt="Howl Graphic EQ with a boosted 125 Hz fader and the corresponding frequency-response curve"> |

1. In **Library**, tap **Scan music** and grant music access. Browse tracks, albums, or artists, or use search.
2. Pick a track and tap the mini-player to open **Now Playing**. From there you can open the queue, seek, or show the visualizer.
3. Open **EQ** to adjust the ten bands and preamp. Try **Warmth**, **Vocal presence**, or **Bass definition**, then use **Compare A/B** to switch between two settings. A/B previews currently use their original playback levels.
4. While a track plays, open **Settings → Output diagnostics** to see the decoded source rate, Howl’s stream rate, and the hardware-reported rate when Android provides it.

## Build a test APK

Use JDK 17, Android SDK Platform 35, NDK `28.2.13676358`, and CMake `3.22.1`. For your first emulator test, add a stereo FLAC or a stereo WAV with 16-bit integer or 32-bit float audio to the device’s Music folder.

From the repository root:

```sh
./gradlew :android-app:assembleRelease -PhowlProfileRelease=true

adb -e install -r android-app/build/outputs/apk/release/android-app-release.apk
adb -e shell am start -n com.howl.music.profile/com.howl.music.MainActivity
```

The release-profile APK is locally signed for testing and uses the separate package ID `com.howl.music.profile`. With multiple emulators connected, use `adb devices` to find the target and replace `adb -e` with `adb -s EMULATOR_ID`.

## Project status

Howl is in development. Gapless handoff is available for compatible queued tracks at the same decoded sample rate. Physical-device playback, USB DAC behavior, and sustained battery performance remain under validation.

See the [setup guide](docs/03-project-setup.md), [roadmap](docs/05-phased-roadmap.md), and [known limitations](docs/release/known-limitations.md).
