# 08 — Native audio output

## Goal

Read the Oboe callback until you can say, for one buffer, whether the samples came from the sine oscillator or the ring, whether the DSP graph ran, and what “underrun” counts in each mode.

## Read these

| Path | What to look at |
|------|-----------------|
| `native/audio-android/include/howl/audio_output.h` | `OutputMode`, `setProcessGraph`, `start` |
| `native/audio-android/src/oboe_output.cpp` | `Impl::onAudioReady`, `AudioOutput::start`, `copyDiagnostics` |
| `native/audio-android/README.md` | Local notes on the Oboe package |
| `native/audio-engine/include/howl/sine_osc.h` | `configure`, `next` |
| `native/audio-engine/include/howl/analysis_snapshot.h` | `LevelMeter::publish` and `snapshot` |
| `native/audio-engine/include/howl/diagnostics.h` | `EngineDiagnostics` fields the callback fills |
| `native/audio-engine/src/engine.cpp` | `prepareProcessGraphLocked` only |

## Key concepts

**`AudioOutput` hides Oboe behind `Impl`.** `Impl` implements `oboe::AudioStreamDataCallback` and `oboe::AudioStreamErrorCallback`. The stream is a `shared_ptr<oboe::AudioStream>`. The graph pointer is an `std::atomic<ProcessGraph*>` and the header static-asserts that pointer atomics are lock-free.

**`start` builds a low-latency float stereo stream.** `AudioOutput::start` sets `PerformanceMode::LowLatency`, `SharingMode::Shared`, `AudioFormat::Float`, `ChannelCount::Stereo`, `Usage::Media`, `ContentType::Music`. If `requestedSampleRate > 0` it also sets `SampleRateConversionQuality::Medium`. If `openStream` fails, it retries once with `PerformanceMode::None`. A second failure returns `DeviceOpenFailed`. After open it stores `sampleRate_`, `channelCount_`, and `framesPerBurst_`. Ring mode returns `UnsupportedFormat` when the ring’s channel count is not the stream’s channel count. Sine mode calls `osc.configure(440.0, sampleRate)`.

**The callback has three exits.**

1. `paused` is set: `memset` the whole buffer to 0, and if analysis is on, `meter.clear()`. The ring is not popped. Comment in the header: pause outputs silence and does not consume the ring.
2. `OutputMode::Ring`: `ring->pop`. If fewer frames come back, the tail is zeroed and `underrunCount` increments by one callback, not by one sample. Then `graph->process(out, got)` for the frames that contain audio. Then `meter.publish` on the whole callback buffer, including any silent tail.
3. Otherwise the sine path: for each frame, `osc.next(0.5f)` is written to every channel. Underruns in this mode are replaced by `audioStream->getXRunCount()` when that call returns a value.

**The graph sees popped frames only.** Silence used to fill a short pop is not passed to `ProcessGraph::process`. A null graph means a raw path. `Engine::prepareProcessGraphLocked` calls `processGraph_.prepare(rate, 2048, channels)`, `setBypassed(false)`, and `output_->setProcessGraph(&processGraph_)`. The `2048` is `kMaxBlock` in that function, described as a conservative max block.

**Analysis is a packed atomic, not a lock.** `LevelMeter::publish` stores peak and mean square in one `uint64_t`. `snapshot` unpacks peak and returns the square root of the mean square as RMS. `AudioOutput::analysis` returns an empty snapshot while paused. `Engine::analysis` returns that only when the engine is `Running` and `analysisEnabled_` is set.

**Diagnostics are a copy, not a live object.** `copyDiagnostics` fills sample rate, channels, frames per burst, last callback size, callback count, underrun count, and error count. If the stream exists it also sets `hardware_rate`, `device_id`, and `platform_xruns`. For the sine path, underrun count is overwritten with the platform xrun count. For the ring path, `useRingUnderruns` keeps the pop-short count.

**`onErrorAfterClose` only counts.** It increments `errorCount`. It does not reopen the stream.

## Call flow

```mermaid
flowchart TD
    Ready["onAudioReady"] --> Pause{"paused?"}
    Pause -->|yes| Z["memset silence, meter.clear"]
    Pause -->|no| Mode{"Ring and ring non-null?"}
    Mode -->|yes| Pop["PcmRingBuffer::pop"]
    Pop --> Short{"got less than numFrames?"}
    Short -->|yes| Tail["zero the tail, underrunCount++"]
    Short -->|no| Graph
    Tail --> Graph["ProcessGraph::process got frames"]
    Graph --> Pub["LevelMeter::publish"]
    Mode -->|no| Sine["SineOsc 440 Hz at amplitude 0.5"]
    Sine --> Pub
```

## Self-check

1. What frequency and amplitude does the sine test tone use, and where are the constants?
2. Ring underruns and sine underruns are different counters’ sources. What is each one measuring?
3. Why is `ProcessGraph::process` given `got` rather than `numFrames`?
4. What does the callback do on pause, and which buffer does it leave untouched?
5. `LevelMeter` publishes mean square. Where does the square root happen?

## Exercise

Read `onAudioReady` once with a pencil. For a ring callback of 192 frames where `pop` returns 100, write what each region of the output buffer contains before the function returns, and whether the graph ran on the silent part. Check your answer against the `memset` index `out + got * channels`.
