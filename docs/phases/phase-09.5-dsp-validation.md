# Phase 9.5 — DSP and UI validation

**Milestone:** 9 — Musical DSP and equalizer  
**Depends on:** 9.1–9.4  
**Status:** In progress. Host and emulator evidence recorded. Physical device testing and Android Parametric integration are pending.

Validate the DSP milestone on physical devices before folding it into a release candidate. Use the existing release checklist and device matrix for evidence.

The [DSP validation report](../perf/dsp-validation.md) records matched Graphic measurements, a mixed-signal overload case with fixed and rapidly changing EQ, and remaining release checks. The current decision is to keep the milestone in internal validation.

**Work**

1. Run native and Android suites against the Android filter configuration. Cover flat and bypass, rapid edits, gapless joins, route and sample-rate changes, preset migration, mode-changing preset recall and background playback. Include near-full-scale transients and distinguish estimated EQ boost, reported sample peak and audible overload.
2. Compare callback timing, underruns, CPU and sustained screen-off battery cost against Phase 9.1. Repeat on the primary physical Android device with speakers and headphones, then smoke-test on a second device.
3. Record level-matched listening feedback and verify response accuracy, theme consistency and accessible control behavior. Publish claims supported by this matrix.

**Acceptance**

- Meet the Phase 9.1 response, overload, transition and performance budgets. Record any missing physical-device evidence as pending.
- Record a DSP go/no-go and known limitations. The separate public-release gates remain in the release checklist.
