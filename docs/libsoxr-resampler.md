# libsoxr resampler — design only

This is a design note. It does not add libsoxr, r8brain, or any other
resampler, and it does not change the playback graph. Nothing here was
built or benchmarked in this tree. A number that is only a vendor claim,
or that this pass did not re-check, is marked **unknown** rather than
treated as a Howl measurement.

## Why a resampler is needed

Howl's engine has no sample-rate converter of its own.

`native/audio-android/src/oboe_output.cpp` opens the stream with
`oboe::SampleRateConversionQuality::Medium` whenever a sample rate is
requested. The comment there says Medium is what runs when the device
rate is not the callback rate, and that Howl still accepts the stream
when the callback rate matches the file even if the hardware rate
differs. The study in `native/audio-juce/README_EQ.md` records the same
gap: no resampler in the engine, Oboe Medium when the rates differ.

Oboe's guide says `SampleRateConversionQuality` defaults to Medium, and
that converting inside Oboe can still allow a low-latency stream where
leaving conversion to the Android framework would not
([Oboe `AudioStreamBuilder`](https://google.github.io/oboe/classoboe_1_1_audio_stream_builder.html),
[Oboe FAQ](https://github.com/google/oboe/blob/main/docs/FAQ.md)).
Oboe's own converter is a sinc windowed by a hyperbolic cosine
([resampler README](https://github.com/google/oboe/blob/main/src/flowgraph/resampler/README.md)).
The tap count of `Medium` in the Oboe 1.9.3 package this repo vendors
was not read from that package's headers. It is **unknown**. A 2019
Oboe change notes Medium as 8 taps and High as 16
([oboe#530](https://github.com/google/oboe/pull/530)). A generated
binding comment says Medium is 16 taps
([oboe-sys](https://docs.rs/oboe-sys/latest/x86_64-linux-android/oboe_sys/constant.oboe_SampleRateConversionQuality_Medium.html)).
Those disagree, so neither is used as the tap count of this build.

`docs/decisions/decoder-strategy.md` says Oboe opens at the device rate
and that a file whose rate does not match the open stream fails with
`UnsupportedFormat`, or the stream is reopened when the new file rate
is accepted. `docs/decisions/gapless-design-notes.md` says the stream
stays open only when rate and channel count match. There is no engine
stage that converts a 44.1 kHz file onto a 48 kHz device, or the
reverse, while keeping the stream and the EQ state.

JUCE 8.0.6, the tree fetched for the host build, is not a substitute.

- `juce::ResamplingAudioSource` (`juce_ResamplingAudioSource.h`) changes
  an `AudioSource` ratio and points at `LagrangeInterpolator` and
  `CatmullRomInterpolator`. Both have `algorithmicLatency` of 2 samples
  (`juce_Interpolators.h`). That header does not expose a passband,
  stopband, or phase setting.
- `juce::Interpolators::WindowedSinc` is a 201-point windowed sinc
  (`numCrossings = 100`) with `algorithmicLatency` of 100 samples. It
  is a fixed interpolator, not a streaming converter with a configurable
  cutoff.
- `juce::dsp::Oversampling` only does integer 2, 4, 8, or 16 times
  up/down for nonlinear processing (`juce_Oversampling.h`). It is not
  a 44100-to-48000 converter.

None of those is a streaming resampler whose passband can be set the
way SoX's `rate` effect can. That is the gap.

### Poweramp and SoX

QA says Poweramp uses SoX. The sources checked for this note:

- Poweramp's forum, including a reply from the developer account
  `maxmp`, describes a SoX resampler and gives its ffmpeg `aresample`
  options as `precision=20`, `cheby=0`, `linear_interp=1`
  ([soxr filter options](https://forum.powerampapp.com/topic/31455-soxr-filter-options-values/)).
- The same forum discusses a user-facing "SOX Resampler" and a cutoff
  ratio. A moderator wrote that Poweramp's default cutoff is 97%
  because the developer chose that compromise, and a quoted SoX note
  recommends leaving bandwidth at 95%
  ([Resampling](https://forum.powerampapp.com/topic/24568-resampling/)).
  Users also report enabling "SOX Resampler"
  ([audio settings thread](https://forum.powerampapp.com/topic/20203-some-questions-about-audio-settings/)).

`native/audio-juce/README_EQ.md` attributes "SoX, cutoff adjustable from
80% to 99%" to [powerampapp.com](https://powerampapp.com/). That page
was not re-fetched while writing this note, so that exact wording is
**unknown** here. The forum posts above are the sources this note
relies on. Which SoX quality recipe and phase Poweramp actually
compiles in, beyond the three ffmpeg fields `maxmp` named, is
**unknown**.

## libsoxr and r8brain-free-src

Neither library was compiled or run in this workspace. CPU figures
below are the upstream claims, not Howl measurements.

| | libsoxr | r8brain-free-src |
|---|---|---|
| What it is | C library, the SoX resampler split out of libsox | Header-only C++ (`r8b::CDSPResampler`) |
| License | GNU LGPL 2.1 or later ([LICENCE](https://github.com/chirlu/soxr/blob/master/LICENCE)) | MIT, copyright 2013–2026 Aleksey Vaneev ([LICENSE](https://github.com/avaneev/r8brain-free-src/blob/master/LICENSE)) |
| Quality controls | Recipes `SOXR_QQ` through `SOXR_VHQ`, plus phase (`SOXR_LINEAR_PHASE`, `SOXR_INTERMEDIATE_PHASE`, `SOXR_MINIMUM_PHASE`), `SOXR_STEEP_FILTER`, and `passband_end` / `stopband_begin` on `soxr_quality_spec` ([soxr.h](https://github.com/chirlu/soxr/blob/master/src/soxr.h)) | Transition band 0.5% to 45% and stop-band attenuation 49 dB to 218 dB, on `r8b::CDSPResampler` ([README](https://github.com/avaneev/r8brain-free-src)) |
| Upstream quality claim | "Bit-perfect within practical occupied-bandwidth limits" ([README](https://github.com/chirlu/soxr/blob/master/README)). Not re-measured here. | "High-quality" / "most precise" in the same README. Not re-measured here. A head-to-head number on the same signal is **unknown**. |
| Upstream CPU claim | "Fast", and multi-channel work can use more than one core. No MHz or µs figure in the README. A Howl p99 is **unknown**. | README: `CDSPResampler24`, one channel, 44100 to 96000, 2% transition, Ryzen 3700X, `38 * n_cores` Mrops, or `56 * n_cores` with Intel IPP. That machine and that ratio were not reproduced here. |
| Latency claim | README: HQ between 44100 and 48000 is around 1000 output samples, roughly 20 ms, and passband / FFT size can lower it. Not measured here. | `CDSPResampler::getInputRequiredForOutput()`. A number for 44100 to 48000 was not taken. It is **unknown**. |
| Android / NDK | CMake C library ([INSTALL is referenced from the README](https://github.com/chirlu/soxr/blob/master/README)). An NDK build was not attempted. Whether the current NDK flags in this repo accept it unmodified is **unknown**. Optional `pffft.c` has its own licence, called out in the libsoxr `LICENCE` file. That licence text was not copied here. | Header-only C++ plus the standard library. Optional `fft/pffft_double.c` uses NEON when `R8B_PFFFT_DOUBLE` is set. An NDK build was not attempted. The README says a separate resampler object per channel, and that the object is an asynchronous pull processor. |

libsoxr's default `soxr_create` quality is `soxr_quality_spec(SOXR_HQ, 0)`.
`SOXR_HQ` is `SOXR_20_BITQ`. The struct comments give default
`passband_end` 0.913 and linear-leaning phase 50. `soxr_oneshot`
defaults to `SOXR_LQ`. Those are header comments, not a Howl preset.

r8brain asks for the credit line "Sample rate converter designed by
Aleksey Vaneev of Voxengo" if it is used.

### Why the design prefers libsoxr anyway

The license is the worse of the two for an app store binary. LGPL 2.1
section 6 lets a program under other terms link the library only if the
user can modify the library and relink
([LGPL 2.1](https://www.gnu.org/licenses/old-licenses/lgpl-2.1.en.html)).
Shipping libsoxr as its own `.so`, loaded by the app, is the usual way
to meet that. Static linking would require shipping object files or an
equivalent relink path. This repo has not had that reviewed by counsel.
The practical obligation, if libsoxr is chosen, is:

- build libsoxr as a shared library in the Android ABI(s) the app ships
- keep its LGPL text and the source offer with the app
- do not static-link it into `libhowl` unless a relinkable build is
  also shipped

r8brain's MIT licence does not require that. It is the better licence
fit. It is not the closer match to the SoX controls Poweramp exposes
(`passband_end` / cutoff, precision, phase). That match is why this
note plans libsoxr and not r8brain. A later measurement could reverse
the choice. No such measurement exists.

## Integration plan

Not implemented. The stage would sit on the decode/worker side, after
PCM leaves the decoder and before it is written to the ring that the
Oboe callback reads. `docs/02-architecture-review.md` already says
resample on the worker, not inside the callback. The EQ graph stays at
the stream rate. One resampler instance per open stream, reset when the
file rate or the device rate changes. Do not construct it in the
callback.

Suggested call shape, when someone does the work:

1. Open Oboe at the device rate with `SampleRateConversionQuality::None`,
   so Oboe does not run a second converter behind this one. If the open
   fails, the current fallback in `oboe_output.cpp` stays. Whether
   `None` still gets a low-latency stream on the devices Howl cares
   about is **unknown** until that open is tried.
2. If `fileRate == deviceRate`, do not create a resampler. Gapless
   handoff between two files at the device rate stays as it is.
3. Otherwise `soxr_create(fileRate, deviceRate, channels, …)` with an
   explicit `soxr_quality_spec`. Re-create it on a rate change. Drain
   or reset it on seek. A seek policy was not designed in detail. It
   is **unknown** which `soxr` reset call drops the least audible
   click. That has to be tried.
4. The worker pulls enough output frames to fill the ring. libsoxr's
   README warns that the output count for a given input count varies
   and that HQ latency is on the order of 20 ms for 44100 to 48000.
   The ring already absorbs a bounded delay. The diagnostics should
   report the resampler delay the same way `limiter_latency_frames`
   is reported, in frames at the output rate, plus milliseconds.

### Quality presets

Three named presets, mapped onto `soxr_quality_spec` rather than invented
filter lengths. Defaults below are the header's own numbers. A listening
pass has not chosen among them.

| Preset | Recipe | Notes from `soxr.h` |
|---|---|---|
| Low | `SOXR_LQ` or `SOXR_MQ` | 16-bit class, more rolloff. For a constrained device. CPU **unknown**. |
| High | `SOXR_HQ` (`SOXR_20_BITQ`) | libsoxr's default for `soxr_create`. Matches the precision `maxmp` named for Poweramp (`precision=20`). |
| Very high | `SOXR_VHQ` (`SOXR_28_BITQ`) | The README's example of the slow, high-quality end. CPU **unknown**. |

Phase: start at `SOXR_LINEAR_PHASE` (the header default of 50 is the
linear midpoint). `SOXR_MINIMUM_PHASE` cuts delay. How much, at
44100 to 48000, is **unknown** until `soxr_delay` is called.

Passband: `passband_end` is the 0 dB bandwidth in units of Nyquist, so
0.97 is a 97% cutoff of the kind the Poweramp forum discusses. Propose
0.95 as the shipped default, because that is the bandwidth the SoX
note quoted on the forum says to leave alone, and expose 0.91, 0.95,
and 0.99 as the tunable set. `stopband_begin` stays at the header
default of 1 unless `SOXR_STEEP_FILTER` is selected. Steep versus
default aliasing was not measured. It is **unknown**.

`SOXR_VR` (variable rate) is not needed for constant file and device
rates. Leave it off.

Hi-res: a file above the device rate is a downsample, and the passband
is a fraction of the **output** Nyquist only in the sense `passband_end`
documents ("bandwidth to preserve; nyquist=1"). Whether libsoxr applies
that fraction to the input or the output Nyquist is the header's
"nyquist=1" comment, not a measured frequency response. Confirm with a
sine sweep before shipping a 96 kHz or 192 kHz path. Family-matched
upsampling (44.1 kHz kept in the 44.1 family instead of being forced to
48 kHz), which `README_EQ.md` attributes to Poweramp, is a device-open
policy, not a libsoxr feature. It stays **unknown** until an Oboe open
at 44100, 88200, and 176400 is tried on a device that advertises them.

Rate switches: recreate the resampler, reset the EQ graph only when the
**output** rate changes, and do not recreate it when the next gapless
file has the same rate as the current one. A crossfade across a rate
change is out of scope. The current code reopens Oboe instead.

Latency: report `soxr_delay` (declared in `soxr.h`; the value for each
preset was not queried). Add it to the same diagnostics record as the
limiter lookahead, as its own field, so the two are not added twice
into Oboe's `calculateLatencyMillis()`.

## LGPL, if libsoxr is actually linked

- Shared library only, one `.so` per ABI, loaded by the app. Not
  archived into the engine static library.
- Ship the LGPL 2.1 text and a way to obtain the libsoxr source that
  was built. The exact notice format is **unknown** until someone
  reads the licence against the Play packaging this app uses.
- Do not compile in `pffft.c` until its embedded licence is read.
  libsoxr's `LICENCE` says to look there. This note did not.
- r8brain avoids this section. Choosing it instead is a licence
  decision, not a quality measurement.

## Test plan

None of this is automated today. The tests below are what an
implementation would add. They should run on the host against the
resampler directly, with the device path covered separately.

1. Identity. `fileRate == deviceRate` does not create a resampler, and
   a known PCM buffer is unchanged at the ring. Bit-identical, not
   "close".
2. Rates. 44100 to 48000 and 48000 to 44100, stereo float. Output
   length over a one-second input is within one frame of the ideal
   ratio. No NaN or inf.
3. Passband. A sine at 0.5 times the lower Nyquist, after settle,
   keeps its level within a bound set by the chosen `passband_end`.
   The numeric bound is **unknown** until the first measurement. Do
   not invent one in the test before that.
4. Stopband. A sine above the output Nyquist, on a downsample, is
   attenuated. Again, the decibel bound waits on a measurement.
5. Latency. The reported delay matches `soxr_delay` for that preset,
   and a impulse's first non-zero output frame is not earlier than
   that delay. Tolerance is **unknown** until the first run.
6. Reset and rate change. `soxr_create` again, then the identity test.
   Seek to zero and confirm the output does not keep samples from
   before the seek.
7. Gapless. Two files at the same rate share the resampler state only
   if the design says so. The recommended start is to reset at each
   file boundary even when the rate matches, and to test that the
   join stays gapless when both files are already at the device rate
   and the resampler is absent.
8. CPU. p99 of a 512-frame output pull, stereo, HQ, 44100 to 48000,
   on the host Release build. No budget is set here. The limiter's
   100 µs budget is for the EQ block and does not transfer.
9. Realtime. The worker is the only caller. A test that the Oboe
   callback does not call `soxr_process` can be a source scan, the
   same way `EqDiagnosis.PlaybackBufferEntryUsesThreeArgumentProcess`
   scans the playback entry.
10. Device. One phone whose hardware rate is 48000, playing a 44100
    file, with Oboe conversion set to `None`. Confirm the stream still
    opens and the diagnostics show the resampler delay. Devices where
    `None` fails the open are **unknown**.

Host tests do not prove the Android `.so` packaging. A packaging check
is a separate build, and `assembleDebug` stays with QA.
