# Phase 9.1 — Reference research and audio baseline

**Milestone:** 9 — Musical DSP and equalizer  
**Depends on:** 8.4  
**Status:** Static research and native-backend host and Android emulator baselines recorded. Callback timing and reference listening pending.

Establish how Howl sounds and behaves before changing the signal path. Use the supplied Poweramp build as a reference for observable workflows and [REA’s documented evidence workflow](https://github.com/morluto/rea/blob/main/docs/getting-started/cli.md) for targeted, local inspection if a question requires it. Use independent filter designs and original Howl UI assets.

The supplied APK was identified by Android SDK metadata as `com.maxmpz.audioplayer`, `build-1038-uni` (version code 1038009), for ARM64 and ARMv7. Its SHA-256 is `029bdaa9e90c3c83fd783850ffd8ee12356983257c8439e931e9cd8a8fea6040`. See [Poweramp static DSP evidence](../decisions/poweramp-dsp-reference.md) for the REA inventory and direct Ghidra trace. The trace found a coefficient helper shared by the single-band calculator and response evaluator. Reference playback order and limiter behavior still need evidence.

The [DSP baseline](../perf/dsp-baseline.md) records the host and Android emulator measurements, proposed budgets, reproducible probe and remaining Android and reference checks.

**Work**

1. Record a small set of reference questions about how users find tone controls, see headroom, and compare presets. Use the static findings to test how mode changes, preamp, limiter and preset recall behave with the same locally owned WAV/FLAC material and device route. Record whether a selected preset changes the active mode and measure its effect at a matched listening level. Record the REA version, provider, input hash and supporting observation for any later REA inspection.
2. Measure Howl's bypass, flat EQ, strong boosts and preset transitions at 44.1 and 48 kHz. Capture response, peak level, smoothing behavior and callback timing. Use the Android native path as the device baseline alongside host tests.
3. Select excerpts for bass and kick separation, vocal presence, acoustic detail and dense transients. Level-match comparisons and retain listening notes with the fixture and device details.

**Acceptance**

- Record the baseline fixtures, outputs, playback route and reference observations. Mark unavailable observations explicitly.
- Establish response, overload, transition and callback budgets before tuning. Capture initial preference notes at matched volume.
