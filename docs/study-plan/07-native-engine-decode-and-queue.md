# 07 — Native engine, decode, and queue

## Goal

Read `Engine` as the owner of state, the queue, the decoder worker, and the ring. The Oboe callback is the next segment; here you learn how PCM gets into the ring and how a second file is allowed to join.

## Read these

| Path | What to look at |
|------|-----------------|
| `native/audio-engine/include/howl/engine.h` | Public methods, `kRingCapacityFrames`, `prepareProcessGraphLocked` |
| `native/audio-engine/src/engine.cpp` | `start`, `stop`, `pause`, `seekFrames`, `setGaplessNext`, `queueWatchMain` |
| `native/audio-engine/include/howl/engine_api.h` | C wrappers the bridge calls |
| `native/audio-engine/include/howl/decoder.h` | `IDecoder`, `openDecoder` |
| `native/audio-engine/src/decoder_factory.cpp` | `sniffFile`, `openDecoder` switch |
| `native/audio-engine/include/howl/wav_decoder.h` | `WavDecoder` |
| `native/audio-engine/include/howl/flac_decoder.h` | `FlacDecoder` |
| `native/audio-engine/include/howl/mediacodec_decoder.h` | `MediaCodecDecoder` |
| `native/audio-engine/include/howl/decode_worker.h` | `start`, `setPushEnabled`, `prefill`, `setNext` |
| `native/audio-engine/include/howl/pcm_ring_buffer.h` | SPSC contract, `push`, `pop`, `clear` |
| `native/audio-engine/include/howl/queue.h` | `QueueController`, `RepeatMode` |
| `native/audio-engine/include/howl/gapless_handoff.h` | `GaplessMode`, `GaplessHandoff` |
| `native/audio-engine/include/howl/transport.h` | `TransportSnapshot`, `framesToMs`, `msToFrames` |
| `native/audio-engine/include/howl/audio_format.h` | Format fields the decoders fill |
| `docs/decisions/decoder-strategy.md` | Why WAV, FLAC, and MediaCodec are split this way |
| `docs/decisions/gapless-status.md` | Written status of gapless. Recheck against `GaplessHandoff`. |

## Key concepts

**`Engine` is control-thread state plus Android-only playback objects.** `prepare`, `start`, `stop`, `load`, queue edits, pause, resume, and seek take `mutex_`. On Android the members `ring_`, `worker_`, and `output_` exist. `PlayMode::Sine` starts an output with no decoder. `PlayMode::File` opens a decoder, starts the output paused, checks the rate, then starts the worker.

**Start order for a file** (`Engine::start`):

1. If the queue is non-empty, `syncLoadedFromQueue`.
2. Build a `PcmRingBuffer(16384, 2)`, a `DecodeWorker`, and an `AudioOutput`.
3. `openDecoder`. Store `durationFrames_` and `fileSampleRate_`.
4. `output->setOutputMode(OutputMode::Ring, ring)` and `output->start(fileSampleRate_, true)` so the stream starts paused.
5. If `decoder->format().sampleRate != output->sampleRate()`, stop the output and return `UnsupportedFormat`. Oboe is asked for a rate, and a mismatch is still rejected.
6. `worker->start`. Under the lock, `prepareProcessGraphLocked`, `worker->prefill(8)`, `setPushEnabled(true)`, `setPaused(false)`, `state_ = Running`, `startQueueWatch`.

**The ring is single-producer, single-consumer.** Capacity is fixed and power-of-two. `push` is the worker. `pop` is the audio callback. Neither call blocks or allocates. `clear` is control-thread only when idle. The header states the assumption: one pusher, one popper.

**Decoders do not run on the callback.** `IDecoder::read` and `seek` are documented as worker/control only. `openDecoder` sniffs the file. FLAC and WAV open on every platform. MP3 uses `createMediaCodecDecoder` only when `__ANDROID__` is set; the host path returns `UnsupportedFormat`.

**Pause does not flush.** `Engine::pause` sets the paused flag. The callback then writes silence and does not pop. Seek is different: `seekFrames` is specified as a file-mode seek that flushes the ring, and `DecodeWorker::seekToFrame` must be called while push is disabled and the callback is not popping.

**Gapless is a second decoder, not a second stream.** `enableGaplessTransport` opts in. `setGaplessNext` opens the successor on the control thread and gives it to the worker (`DecodeWorker::setNext` → `GaplessHandoff::configure`). Modes are `Idle`, `Primed`, `Joined`, `Fallback`. `docs/release/known-limitations.md` says compatible queued tracks at the same decoded sample rate can join; different rates, manual skips, and repeat-one use ordinary transitions.

**The queue watcher is a thread, not the callback.** `queueWatchMain` exists so EOF can call `handleEofAdvance` / `changeTrack` off the audio thread. Read those two functions after `start`. They are the non-gapless track change.

**Host `start` does not open a device.** The `#else` branch of `Engine::start` only moves `EngineState` to `Running`. That is why host tests can cover the state machine without Oboe.

**Version string.** `Engine::version` returns `"howl_engine/0.8.0-dsp-graph"`. `HowlEngine.version()` reads it through `howl_engine_version`.

## Call flow

```mermaid
flowchart TD
    Start["Engine::start File"] --> Open["openDecoder"]
    Open --> Out["AudioOutput::start paused"]
    Out --> Rate{"decoder rate equals stream rate?"}
    Rate -->|no| Fail["UnsupportedFormat"]
    Rate -->|yes| Work["DecodeWorker::start"]
    Work --> Graph["prepareProcessGraphLocked"]
    Graph --> Prefill["prefill 8 chunks"]
    Prefill --> Run["setPaused false, state Running"]
    Work --> Ring["PcmRingBuffer::push"]
    Ring --> Pop["callback pop — segment 08"]
```

## Self-check

1. How many frames can the ring hold, and how many channels is it built with?
2. Why does file start pass `true` as `initiallyPaused` to `AudioOutput::start`?
3. What status does `Engine::start` return when the opened file’s sample rate is not the stream rate?
4. Which type is allowed to call `PcmRingBuffer::push`, and which is allowed to call `pop`?
5. What is the difference between pause and seek regarding data already in the ring?

## Exercise

In `decoder_factory.cpp`, write the `ContainerKind` branches inside `openDecoder` and the status each failure path stores. Then name the test file that locks the FLAC and WAV sniff: `native/tests/test_flac_decoder.cpp` and `native/tests/test_wav_decoder.cpp`. Read only the test names, not the assertions, unless one status surprises you.
