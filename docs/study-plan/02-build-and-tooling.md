# 02 — Build and tooling

## Goal

Build a mental model of how one `./gradlew` invocation produces `libhowl_engine.so`, and how the host GoogleTest binary is a separate CMake tree that never links Oboe.

## Read these

| Path | What to look at |
|------|-----------------|
| `gradle/libs.versions.toml` | AGP `8.7.3`, Kotlin `2.0.21`, `compile` versions for Oboe `1.9.3`, Media3 `1.6.1`, Room `2.7.2`, Compose BOM `2024.12.01` |
| `build.gradle.kts` | Plugins applied `false` at the root |
| `android-app/build.gradle.kts` | `compileSdk = 35`, `minSdk = 26`, `applicationId`, `howlProfileRelease`, Room schema dir, module deps |
| `android-media/build.gradle.kts` | `api(project(":audio-bridge"))` so the app sees the bridge through media |
| `audio-bridge/build.gradle.kts` | `ndkVersion = "28.2.13676358"`, `abiFilters` `arm64-v8a` and `x86_64`, `prefab = true`, CMake path and `-DANDROID_STL=c++_shared` |
| `audio-bridge/src/main/cpp/CMakeLists.txt` | `HOWL_NATIVE_ROOT`, `add_library(howl_engine SHARED jni_api.cpp)` |
| `native/CMakeLists.txt` | `HOWL_BUILD_TESTS` skipped when `ANDROID` |
| `native/audio-juce/CMakeLists.txt` | `HOWL_WITH_JUCE` default OFF on Android, ON otherwise; JUCE tag `8.0.6` |
| `native/audio-engine/CMakeLists.txt` | Sources, `dr_libs` include, `mediandk` on Android |
| `native/audio-android/CMakeLists.txt` | `find_package(oboe REQUIRED CONFIG)` |
| `native/tests/CMakeLists.txt` | Executable `howl_native_tests`, googletest tag `v1.15.2` |
| `scripts/run-host-native-tests.sh` | Host configure of `native/` only |
| `docs/03-project-setup.md` | Locked JDK 17, NDK, and CMake versions. The machine table there is historical. |
| `README.md` | The release-profile Gradle command and package id `com.howl.music.profile` |

## Key concepts

**Version catalog.** Dependencies are names in `gradle/libs.versions.toml`. App and library Gradle files use `libs.something`. There is no second place that pins Oboe or Media3.

**NDK is wired only in `audio-bridge`.** `android-app` sets the same ABI filter so every packaged ABI contains the engine, including transitive native libraries (see the comment in `defaultConfig`). The CMake that actually compiles C++ is `audio-bridge/src/main/cpp/CMakeLists.txt`, version `3.22.1`.

**Prefab Oboe.** `audio-bridge` depends on `libs.oboe` and sets `buildFeatures.prefab = true`. `native/audio-android/CMakeLists.txt` then `find_package(oboe)`. The note in `audio-bridge/build.gradle.kts` says the shared STL is required (`c++_shared`).

**Two CMake trees.**

- Android: Gradle’s external native build. `ANDROID` is set, so `audio-android` is added and `HOWL_BUILD_TESTS` does not add `native/tests`. `HOWL_WITH_JUCE` defaults to OFF. `ProcessGraph::backendName()` returns `"native"` in that build.
- Host: `scripts/run-host-native-tests.sh` runs CMake on `native/` with `HOWL_BUILD_TESTS=ON`. No Oboe. `HOWL_WITH_JUCE` defaults to ON, so the first configure fetches JUCE `8.0.6` and googletest `v1.15.2`.

**Profile release is a Gradle property, not a build type name.** `android-app/build.gradle.kts` reads `howlProfileRelease`. When it is `"true"`, the release build type gets `applicationIdSuffix = ".profile"` and the debug signing config. `README.md` shows `./gradlew :android-app:assembleRelease -PhowlProfileRelease=true`.

**Third-party notices are generated assets.** `GenerateThirdPartyAssets` in `audio-bridge/build.gradle.kts` copies `THIRD_PARTY_NOTICES.txt`, `licenses/`, and the NDK `NOTICE` files into the library assets.

## Call flow

```mermaid
flowchart TD
    Gradle["./gradlew :android-app:assembleRelease"] --> App["android-app"]
    App --> Media["android-media"]
    Media --> Bridge["audio-bridge"]
    Bridge --> CMake["src/main/cpp/CMakeLists.txt"]
    CMake --> Native["native/CMakeLists.txt"]
    Native --> Juce["howl_audio_juce HOWL_WITH_JUCE=OFF"]
    Native --> Engine["howl_audio_engine"]
    Native --> Android["howl_audio_android + oboe"]
    CMake --> So["libhowl_engine.so"]
    Host["./scripts/run-host-native-tests.sh"] --> NativeHost["native/ CMake, not ANDROID"]
    NativeHost --> GTest["howl_native_tests"]
```

## Self-check

1. Which ABIs are packaged, and where is that list duplicated?
2. Why does a host test binary never open an Oboe stream?
3. What does `HOWL_WITH_JUCE` default to on Android, and which `message(STATUS ...)` line tells you at configure time?
4. What package id does the profile release APK use, and which property turns that suffix on?
5. Which script prefers the SDK CMake at `$ANDROID_HOME/cmake/3.22.1`?

## Exercise

Read `audio-bridge/build.gradle.kts` and `native/audio-juce/CMakeLists.txt` side by side. Write down, in one sentence each: what Gradle fetches, what CMake compiles, and which of those steps needs network on a clean machine. Do not run a full Android build unless you already have the SDK. If you do have CMake, you can stop after reading the script; the test segment runs it later.
