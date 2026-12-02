# 13 — Exercises and next steps

## Goal

Leave with a short list you can do alone, in the tree as it is, without inventing a feature. Each item points at files you have already opened.

## Do these in order

1. **Trace one tap.** From `LibraryScreen`’s play callback, write the function names through `MainActivity`, `HowlMedia3Player.startOrResumeStream`, `HowlEngine.start`, `Engine::start`, and `AudioOutput::start`. Stop at `requestStart`. Ten names is enough.

2. **Explain a pause.** Using `HowlMedia3Player.pausePlayback` and `AudioOutput::Impl::onAudioReady`, say what happens to audio focus, the analysis lease, the ring, and the position counter. One sentence each.

3. **Read a flat graph.** Set every `Warmth` number aside. For `EqState()` (preamp 0, ten zeros), follow `applyEqState` into `GraphicEq::process` and say which branch makes each band do no work after reset. Cite `current[0] == 0.0`.

4. **Read one preset against the centers.** Use the exercise from segment 10. Then open `native/tests/test_graphic_eq.cpp` and find the test whose name is about a band gain or a ramp. Read that test until you can say what it would fail on.

5. **Host tests, if CMake is installed.** From the repo root, `./scripts/run-host-native-tests.sh`. If the first configure cannot reach GitHub, it will fail fetching googletest or JUCE. That is a network fact, not an engine failure. Read the last error line before you change a flag.

6. **Device, if you already have an emulator.** The README’s profile command is the supported install path. After a track plays, open Settings → Output diagnostics and write down source rate, stream rate, and hardware rate, including any `Unavailable`. Do not treat the emulator as a judgment of USB DACs. `docs/release/known-limitations.md` says that work is unverified.

## Maps that are safe to extend later

Only after the traces above feel boring.

| Interest | Start here | Do not assume |
|----------|------------|----------------|
| A new graphic-band preset | `ListeningPresets.kt`, `EqState`, `EqualizerViewModel.applyPreset` | The native clamp still applies if you skip the ViewModel |
| Why a file will not load | `MediaScanner` MIME list, then `openDecoder` in `decoder_factory.cpp` | A MIME match means the decoder accepts the file |
| Gapless skip | `HowlMedia3Player.prime` and `GaplessHandoff::configure` | Repeat-all is native `RepeatMode.All` |
| Sample-rate mismatch | `Engine::start` comparison after `AudioOutput::start` | `SampleRateConversionQuality::Medium` means a mismatched file will play |
| The removed EQ modules | `git show 1925ae6:native/audio-juce/README_EQ.md` | Those headers are included by `main` |

## Things the code does not settle

These are observations from reading, not bugs to file from this document.

- `docs/README.md` still names phase 2.3 as current. The sources do not.
- `native/tests/README.md` describes a smaller suite than `native/tests/CMakeLists.txt`.
- `DspSettings` parametric mode and `autoHeadroom` have host tests and `scripts/dsp-stress.cpp`. The session EQ command only sends `EqState`.
- `howl::RepeatMode::All` exists. `HowlMedia3Player.setNativeRepeatMode` sends `One` or `None`.
- `HowlDatabase.open` is called from `MainActivity` and from `EqualizerViewModel`. Both enable multi-instance invalidation. There is no single shared instance in the code.
- Android builds set `HOWL_WITH_JUCE` off. The library is still called `howl_audio_juce`. `backendName()` is how you tell which coefficient path you compiled.

## Self-check

1. Which exercise forces you to notice that bypass and “EQ off” are different?
2. What should you write down from the diagnostics screen, and which note says not to treat the emulator as a DAC test?
3. Where do you read the EQ design that PR #9 removed, without checking out that commit onto `main`?
4. What is the first project file you would open for a file that scans but will not `load`?
5. Which script measures the graph without Android, and which dependency fetch can make it fail on a clean machine?

## Exercise

Close the editor. Draw the boxes from the README’s diagram from memory: Compose, MediaSession, `HowlEngine`, `Engine`, `DecodeWorker`, ring, callback, `ProcessGraph`, `LevelMeter`. Then open `docs/study-plan/README.md` and correct the arrows you missed. That picture is the whole app.
