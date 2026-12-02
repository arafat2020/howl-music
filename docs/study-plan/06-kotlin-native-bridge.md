# 06 — Kotlin–native bridge

## Goal

See the one handle that crosses JNI, the status-code convention, and why every `HowlEngine` call is documented as a control-thread call.

## Read these

| Path | What to look at |
|------|-----------------|
| `audio-bridge/src/main/java/com/howl/music/bridge/HowlEngine.kt` | Class comment, `create`, `close`, external methods |
| `audio-bridge/src/main/java/com/howl/music/bridge/EqState.kt` | `BAND_COUNT`, copy-on-read `bandsDb` |
| `audio-bridge/src/main/java/com/howl/music/bridge/TransportSnapshot.kt` | Fields the player polls, including `durationMs` |
| `audio-bridge/src/main/java/com/howl/music/bridge/EngineDiagnostics.kt` | The 15 longs `diagnostics()` unpacks |
| `audio-bridge/src/main/java/com/howl/music/bridge/AnalysisSnapshot.kt` | `peak`, `rms`, `Silent` |
| `audio-bridge/src/main/java/com/howl/music/bridge/NativeSmoke.kt` | Early smoke helper, separate from `HowlEngine` |
| `audio-bridge/src/main/cpp/jni_api.cpp` | `Java_com_howl_music_bridge_HowlEngine_*` |
| `native/audio-engine/include/howl/engine_api.h` | `howl_engine_*` C functions and the POD structs |
| `native/audio-engine/src/engine.cpp` | Search `howl_engine_create` and the C wrappers near the bottom of the file |
| `docs/api/howl-engine-kotlin.md` | Written API notes. Prefer the Kotlin file if they differ. |

## Key concepts

**The handle is a `Long`.** `HowlEngine.create` calls `nativeCreate()`, checks it is not 0, and stores it. `close` calls `nativeDestroy` and sets the handle to 0. `requireHandle` throws `"HowlEngine already closed"` after that. The native side is `HowlEngineHandle` in `engine_api.h`, an opaque pointer.

**Library load is once, in the companion.** `System.loadLibrary("howl_engine")` runs in a `try` when the companion initializes. `libraryError()` returns the `LinkageError` message. `create` and `version` throw `IllegalStateException` if that failed.

**Status codes, not exceptions, for engine results.** Methods such as `start()` and `applyEqState` return `Int`. `0` is success. `statusName` calls `nativeStatusString`, which is `howl::statusToString`. The `Status` enum is in `native/audio-engine/include/howl/status.h`: `Ok`, `InvalidState`, `AlreadyRunning`, `NotRunning`, `NullHandle`, `DeviceOpenFailed`, `FileOpenFailed`, `UnsupportedFormat`, `IoError`, `InvalidArgument`.

**Paths cross as bytes.** `load`, `enqueue`, and `setGaplessNext` pass `path.encodeToByteArray()`, not a Java `String`, into JNI. Read `nativeLoad` in `jni_api.cpp` to see how those bytes become a C string. Do not assume a modified UTF-8 `jstring`.

**Snapshots are copied into arrays.** `transport()` uses a `LongArray` of `TRANSPORT_FIELDS` (7). `diagnostics()` uses `DIAG_FIELDS` (15). `analysis()` reuses `analysisBuffer`, a `FloatArray(2)` owned by the instance. The class comment says to serialize every call, including snapshot reads, on one control thread. Reusing `analysisBuffer` is safe only under that rule.

**EQ entry points on the bridge.** `setPreampGainDb` documents clamp `-24..+12`. `setEqBandGainDb` documents band 0 as 31.25 Hz and band 9 as 16 kHz, gains `-12..+12`. `applyEqState` sends preamp plus `state.bandsDb`. `resetEqToFlat` is the bypass path the player uses when EQ is disabled. `graphicEqResponse` is static: it does not need an engine handle. JNI rejects a band array whose length is not `howl::kEqBandCount`, and it rejects more than 256 frequency points.

**There is no Kotlin method for parametric settings.** `DspSettings` and `ProcessGraph::applyDspSettings` exist in C++ (segment 10). The JNI surface that `HowlEngine` calls for EQ is `howl_engine_apply_eq_state`, which takes a preamp and ten floats.

**Play and repeat enums match the C API.** `PlayMode.Sine` is 0, `File` is 1. `RepeatMode.None` is 0, `One` is 1, `All` is 2. The media layer’s choice to send only `None` or `One` is in segment 05; the enum value `All` still exists here and in `howl::RepeatMode`.

## Call flow

```mermaid
flowchart LR
    KT["HowlEngine.start"] --> JNI["Java_..._nativeStart"]
    JNI --> C["howl_engine_start"]
    C --> Cpp["Engine::start"]
    Cpp --> St["Status as jint"]
    St --> KT
```

`nativeGetTransport` fills the long array the Kotlin `transport()` reads. Gapless mode is an index into `TransportSnapshot.GaplessMode.entries`. If you change either side’s field order, the other side will not notice at compile time. `engine_api.h` says the diagnostics struct matches `howl::EngineDiagnostics` field order; the Kotlin side widens that with source and hardware fields in the same long array.

## Self-check

1. What does a non-zero return from `HowlEngine.load` mean, and how do you turn it into a name?
2. Why does `analysis()` require the same thread as `start()`?
3. Which JNI function implements the curve behind the EQ screen, and why does it not take an engine handle?
4. What happens if `applyEqState` is called with a `bandsDb` array whose length is not 10?
5. Where is `System.loadLibrary` called, and what does `create()` throw if it failed?

## Exercise

Pick `HowlEngine.seekMs`. Find the `external` method, the `Java_` function, and the `howl_engine_seek_ms` declaration. Write the three names. Then open `Engine::seekMs` only far enough to see that it converts milliseconds and calls `seekFrames`. Stop there; the flush rules are segment 07.
