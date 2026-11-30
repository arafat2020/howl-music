# Phase 9.5 DSP validation

**Decision:** Keep the milestone open for internal validation. Graphic EQ and preset regression passed on the emulator. Parametric playback integration, overload on mixed signals, physical-device performance and matched listening remain open before a DSP release decision.

Tests used Howl through commit `402dbf6` plus the existing local release-profile build changes, on the Google ARM64 emulator (`emulator-5556`, Android 16 / API 36, build `BE2A.250530.026.D1`). ADB showed one emulator and no phones. Phase 9.1 budgets and setup are in the [DSP baseline](dsp-baseline.md). The [release checklist](../release/checklist.md) tracks the public release gate.

| Check | Evidence | Result |
|---|---|---|
| Host native | Rebuilt and ran GoogleTest with JUCE enabled and disabled | 72 passed in each build |
| Android app regression | Release-profile instrumentation, including Graphic EQ curve and preset responses, playback, focus, service reconnect, and MediaStore | Passed |
| Gapless and analysis | Emulator analysis windows and same-rate WAV and FLAC joins | Zero added underruns in the measured windows |
| Graphic response and compatibility | Both 44.1 and 48 kHz. Three alternating runs of the Phase 9.1 and current NDK probes on the same emulator | Response and transition outputs matched exactly at printed precision. Flat and Bypass preserved samples exactly. |
| Parametric steady state | Native tests compare peaking and shelf responses to rendered tones. The Phase 9.2 Android probe matched its prediction at both rates. | Passed at the tested points. Live Parametric app controls remain pending. |
| Parametric rapid edits and transients | Standalone Android graph probe with auto headroom and near-full-scale input | Finite samples throughout, with excursions above full scale under fixed snapshot B and during rapid editing. See details below. |
| Presets and A/B | Phase 9.4 emulator smoke exercised both slots, preset selection, and restore | Passed for existing Graphic settings. Parametric recall, schema migration, and matched listening pending. |
| Route and accessibility | Emulator regression covered 44.1 and 48 kHz app streams on built-in speaker, with prior EQ UI smoke in Howl’s theme | Physical route changes, TalkBack, large text and expanded accessibility review pending. |

## Same-target DSP timing

Both binaries used the Native backend on the same ARM64 emulator and scored 4,000 DSP calls per run, with ten Graphic bands changing between +6 and −6 dB every 16 stereo blocks. These figures measure `ProcessGraph::process` only.

| App rate | Block period | Phase 9.1 DSP p99 median of three | Current DSP p99 median of three |
|---|---:|---:|---:|
| 44.1 kHz | 5.80 ms | 23.79 µs | 23.92 µs |
| 48 kHz | 5.33 ms | 22.92 µs | 24.58 µs |

The 48 kHz median moved by about 1.7 µs, with overlapping run-to-run ranges. The measured DSP share stayed below 0.5% of either block period. The full Oboe callback duration, physical under-load performance and battery still require measurement.

## Emulator background playback

Two 20-second release-profile runs used the same 150-second 48 kHz stereo FLAC from the [earlier performance baseline](baseline.md), with Howl behind the launcher. Both completed with zero added underruns across 1,994 and 1,992 callbacks. Process CPU was 0.96% and 0.91% of a core, compared with 0.66% and 0.59% in the earlier runs. These short runs show the measured difference for this workload. They do not establish its cause or battery cost.

Two separate 30-second runs with Howl’s repeating internal sample counted 82 and 80 underruns. The fixture and repeat behavior differ from the continuous FLAC runs. Timing of those events relative to repeat boundaries remains unverified.

## Mixed-signal overload case

The standalone ARM64 probe ran 4,200 stereo blocks of 256 frames at each rate. Both Parametric snapshots enabled automatic headroom and +12 dB manual preamp. The tuple for each filter is frequency in Hz, gain in dB, and Q.

| Snapshot | Low shelf | Peaking | High shelf |
|---|---|---|---|
| A | (200, +10, 0.8) | (500, +12, 2) | (1600, −4, 1) |
| B | (200, −6, 0.8) | (1300, −8, 2) | (1600, +10, 1) |

The input summed 500 and 1300 Hz sines at 0.49 amplitude each, replacing every 997th sample with 0.99. The probe ran the same input with A held fixed, B held fixed, and with A/B switching every two blocks, faster than the 20 ms ramp. It also measured an isolated 0.99 impulse after settling each fixed snapshot from silence.

| Rate | Fixed A peak / over-range frames | Fixed B peak / over-range frames | Alternating peak / over-range frames |
|---|---:|---:|---:|
| 44.1 kHz | 0.664782 / 0 | 1.498268 / 357 | 1.049682 / 3 |
| 48 kHz | 0.664255 / 0 | 1.515590 / 324 | 1.017464 / 2 |

The isolated impulse peaked at 0.163/0.162 under A and 0.835/0.843 under B at 44.1/48 kHz. Alternating snapshots used about 6.7 µs p99 per block. The fixed B control shows that the sampled steady-state response estimate can leave mixed-signal excursions even when the settings are held constant. These are float samples inside the graph. Audible clipping and downstream handling remain unmeasured. Re-run the fixture through the app after Android integration and use the controls to verify any gain-management change.

Build [the stress probe](../../scripts/dsp-stress.cpp) using the baseline instructions, substituting `scripts/dsp-stress.cpp` for `scripts/dsp-baseline.cpp`. Run it with `A`, `B`, and `X` for the two controls and alternating case. The probe reports overload observations and exits successfully if the samples remain finite.

## Remaining device checks

- Primary physical phone with speaker and headphones. Repeat 44.1 and 48 kHz response, rapid edits, live route changes, interruptions, and callback/underrun measurement.
- Secondary physical phone on a different Android build or device family. Inspect the EQ curve and bypass behavior, compare presets, and smoke-test output recovery.
- Sustained screen-off CPU and battery, level-matched listening on representative local excerpts, and audible-transition checks. Record device, route, playback level and test duration.
- Complete the Android Parametric path before testing its controls, headroom and sample-peak displays, and preset migration.

## Native peak-protection follow-up

With automatic headroom enabled, Howl now applies a stereo-linked sample peak guard after EQ. The guard reduces gain immediately above 0.999 full scale and recovers with a 50 ms release time constant. The static headroom estimate and its reported attenuation still describe the pre-EQ gain. They exclude this separate dynamic reduction. Bypass and settings with automatic headroom off keep the existing signal path.

The ARM64 Android probe repeated A, B and X at 44.1 and 48 kHz. All six runs reported zero frames above full scale. Fixed B and alternating snapshots both peaked at 0.999000. The probe’s highest process p99 was 16.0 µs. The 73-test native suite passed with JUCE enabled and disabled, including a check for channel balance and allocation-free callbacks during protection.

This guard measures digital samples. Inter-sample peaks, device playback, and audible changes from the release envelope remain validation items. The internal-validation decision still applies.
