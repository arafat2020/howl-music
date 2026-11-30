# Phase 9.2 — Musical EQ and headroom

**Milestone:** 9 — Musical DSP and equalizer  
**Depends on:** 9.1  
**Status:** In progress. The native DSP graph is implemented and tested. Android settings integration and route validation are pending.

Give listeners predictable tonal changes with enough headroom for boosts. Extend Howl's existing process graph and settings path, which already handle preamp, graphic EQ and smoothed updates. Make the shipped Android backend the reference for response and UI data. The reference APK declares distinct headroom, preamp and limiter controls. Treat those as separate concepts when explaining Howl’s gain path.

**Work**

1. Keep the existing graphic EQ and preset values compatible. Add an opt-in parametric mode with peaking and shelf filters and editable frequency, gain and Q. Keep one mode active at a time. Use a single Howl coefficient generator for parametric playback, response evaluation and headroom estimation. Evaluate the same normalized coefficients at the active sample rate.
2. Add opt-in auto headroom based on the positive peak of the combined response, including preamp. Show applied attenuation and label the peak indicator as sample peak. Define the response and control behavior near Nyquist. Verify where the trim is applied and its effect on full-scale transients and combined boosts. A limiter remains a separate candidate pending measurements.
3. Preserve bypass and default flat behavior. Apply complete, versioned settings snapshots atomically, smooth changes, and keep allocation and locking outside the audio callback.

**Acceptance**

- Verify analytic response against Android-path rendered sweeps at 44.1 and 48 kHz. Cover individual peaking and shelf filters, overlapping bands, boost and cut, and a sample-rate change. Reject invalid values and cover extreme settings.
- Verify bypass and saved graphic preset compatibility. Worst-case boost and rapid-edit fixtures pass the agreed overload, transient and callback budgets.

## Native implementation and evidence

- The graph accepts a complete settings snapshot with Graphic or Parametric mode and optional automatic headroom. Parametric mode supports up to ten peaking and shelf bands. Its filter coefficients are generated on the control side and reused for response and headroom estimation. Graphic settings keep their existing representation and legacy entry point.
- A band at or above the active Nyquist frequency contributes unity. The automatic trim includes manual preamp and a 0.1 dB margin above positive estimated boost. The graph applies trim before EQ and smooths parameter changes over 20 ms. Peak estimation is based on a sampled steady-state frequency response. It does not bound arbitrary transients.
- Host regressions compared the analytic curve with rendered tones for peaking and shelf filters plus overlapping cuts. They also checked bypass identity, invalid updates, combined boost with preamp and allocation-free processing. The existing Phase 9.1 Graphic response and transition output remained identical at the probe’s printed precision.
- A standalone NDK probe on the ARM64 API 36 emulator rendered a 500 Hz tone through a shelf/peak/shelf chain with +12 dB preamp and automatic headroom. At both 44.1 and 48 kHz, rendered and predicted gain were −0.1000 dB, and the measured sample peaks were about 0.989. This exercised the native backend under Android outside the playback service.
- Remaining work includes wiring the versioned settings and live attenuation through JNI and the playback session, surfacing sample peak, and measuring full callback and transition behavior through Oboe on a device.
