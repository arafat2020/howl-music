# 09 — DSP fundamentals

## Goal

Learn the words the next segment uses, with the numbers this repository actually chose. This segment explains the ideas. Segment 10 names the functions that implement them. Do not treat a textbook diagram as an API.

## Read these

Read them only to see the constants. The walk-through of `process` is segment 10.

| Path | Constant or comment to notice |
|------|-------------------------------|
| `native/audio-engine/include/howl/pcm_ring_buffer.h` | Float32 interleaved, fixed capacity, non-blocking `push`/`pop` |
| `native/audio-engine/include/howl/engine.h` | `kRingCapacityFrames = 16384`, `kRingChannels = 2` |
| `native/audio-android/src/oboe_output.cpp` | Float stereo, `kSineHz = 440`, `kAmplitude = 0.5f`, realtime comment |
| `native/audio-juce/src/gain_node.cpp` | `kRampSeconds = 0.020`, linear gain `pow(10, dB/20)` |
| `native/audio-juce/src/graphic_eq.cpp` | `kBandQ = sqrt(2)`, same 20 ms ramp, ten centers in the header |
| `native/audio-juce/include/howl/dsp/graphic_eq.h` | `kBandCentersHz` from 31.25 Hz through 16 kHz |
| `native/audio-juce/include/howl/dsp/parametric_filter.h` | `BiquadCoefficients` `b0 b1 b2 a1 a2` |
| `native/audio-juce/src/parametric_filter.cpp` | Validity ranges. The direct-form difference equation lives in `ParametricStage::process` inside `process_graph.cpp`. |
| `native/audio-juce/include/howl/dsp/process_graph.h` | Class comment: `process()` only on the callback |
| `native/audio-engine/include/howl/analysis_snapshot.h` | Peak and RMS of one block, 1.0 is full scale |

## Key concepts

**A sample is one number per channel.** This engine’s output format is 32-bit float. Full scale is about `1.0` and `-1.0`. `AnalysisSnapshot` says `1.0` is digital full scale. The sine path writes `0.5 * sin`, so the test tone sits 6 dB under full scale because `20*log10(0.5) = -6`.

**Sample rate is how many frames per second.** A frame is one sample of every channel at the same time. Stereo at 48000 Hz is 48000 frames, 96000 floats, per second. `framesToMs` in `transport.h` is `(frames * 1000) / sampleRate`. `AudioOutput::start` may ask Oboe for `SampleRateConversionQuality::Medium` when a file rate is requested. `Engine::start` still returns `UnsupportedFormat` if the decoder rate and the opened stream rate differ, so a mismatched file does not reach the graph. Howl’s own sources do not resample PCM before the ring.

**A buffer is a slice of frames, not the whole song.** Oboe asks `onAudioReady` for `numFrames` (often related to `framesPerBurst`, but the callback records the actual `numFrames`). The ring holds 16384 stereo frames. At 48000 Hz that is `16384/48000` seconds, about a third of a second, of decoded audio waiting. The worker fills it; the callback drains it. If `pop` returns less than requested, the listener hears a gap. That callback increments `underrunCount`.

**Interleaved means L, R, L, R.** Every DSP function in this tree that takes `float*` documents that order. A frame index `i` starts at sample `i * channelCount`.

**Gain in dB is a ratio.** `GainNode` converts dB with `10^(dB/20)` because decibels of amplitude use 20, not 10. `+6 dB` is about `×2`. `0 dB` is `×1`. The preamp target is clamped to `-24..+12` dB in `ProcessGraph::setTargetGainDb`. Band targets are clamped to `-12..+12` dB.

**A biquad is five coefficients and four memories.** `BiquadCoefficients` stores `b0, b1, b2, a1, a2` with the leading denominator term implied as 1. The parametric stage applies, per channel:

`y = b0*x + b1*x1 + b2*x2 - a1*y1 - a2*y2`

then shifts the memories. That is the direct form used in `ParametricStage::process`. The graphic EQ does not store the five coefficients that way. `GraphicEq::makePeak` returns a residual mix plus `a1` and `a2`, and `process` adds `mix * residual` back onto the dry sample so a 0 dB band can become an exact copy (mix goes to 0).

**Poles have to stay inside the circle.** `makeParametricFilter` rejects coefficients that fail `abs(a2) < 1`, `1 + a1 + a2 > 0`, and `1 - a1 + a2 > 0`. `GraphicEq::process` comments that interpolating those stable denominators keeps the intermediate filters stable. Both ramps last `ceil(sampleRate * 0.020)` frames: 20 ms. At 48000 Hz that is 960 frames, several callbacks, so a fader move does not click as a single-sample jump.

**Q describes how narrow a peaking band is.** The graphic bands use `kBandQ = sqrt(2)`, about 1.414, the same for every band. Centers are fixed octaves from 31.25 Hz to 16 kHz. A band whose center is at or above Nyquist (`sampleRate/2`) is skipped. At 44100 Hz, 16 kHz is still below Nyquist. A center that is not would be ignored rather than folded.

**Frequency response is the filter’s gain at a steady sine.** `BiquadCoefficients::magnitude` evaluates the transfer function on the unit circle. `HowlEngine.graphicEqResponse` multiplies the ten band magnitudes and converts to dB, then adds the clamped preamp. That curve is a prediction. It is not a measurement of the samples that reached the speaker.

**Headroom is gain you give away so a boost does not exceed full scale.** `estimateAttenuation` in `process_graph.cpp` samples the combined magnitude, converts the peak boost to dB, and if it is positive asks for that many dB plus `0.1`. It runs only when `DspSettings::autoHeadroom` is true. The playback UI does not set that flag (segment 10). `protectSamplePeaks` is a separate last stage: if a sample’s absolute value exceeds `0.999`, it applies one gain to every channel and releases back toward 1 over a 50 ms time constant (`peakRelease` uses `0.050 * sampleRate`).

**Realtime safety is a list of things the callback must not do.** From the comments on `AudioOutput::Impl::onAudioReady` and `ProcessGraph::process`: no heap allocation, no lock, no file I/O, no JNI, no log. Parameter changes are published from the control thread and consumed at the start of `process` with a lock-free slot exchange. The mutex in `ProcessGraph::Impl` is documented as serializing control writers only. Taking it on the callback would violate the comment on `process`.

## Call flow

One callback, as DSP sees it:

```mermaid
flowchart LR
    Frames["float frames at the stream rate"] --> Gain["multiply by smoothed linear gain"]
    Gain --> Bands["ten peaking sections, or parametric biquads"]
    Bands --> Limit["optional sample-peak protection"]
    Limit --> Out["same buffer, in place"]
```

The buffer is not copied between stages. Each stage reads and writes `interleaved`.

## Self-check

1. Why does a 20 ms gain ramp at 48000 Hz last 960 frames, and which constant is `0.020`?
2. What is the difference between an underrun and clipping, in one sentence each, using this code’s counters and `protectSamplePeaks`?
3. Why can a 0 dB graphic band be skipped as an identity, and which coefficient going to zero makes that true?
4. A 16 kHz band on a 48000 Hz stream is usable. What comparison would drop it?
5. Which thread may call `new`, open a file, or take `targetMutex`?

## Exercise

Without writing code, compute the linear gain for a preamp of `-6 dB` and for `+6 dB` using the same formula as `GainNode::setTargetGainDb`. Then compute how many frames `kRampSeconds` is at 44100 Hz (`ceil(44100 * 0.020)`). Check the formula against `gain_node.cpp` after you have the numbers, not before.
