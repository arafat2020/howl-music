# Phase 9.2 — Musical EQ and headroom

**Milestone:** 9 — Musical DSP and equalizer  
**Depends on:** 9.1  
**Status:** Planned

Give listeners predictable tonal changes with enough headroom for boosts. Extend Howl's existing process graph and settings path, which already handle preamp, graphic EQ and smoothed updates. Make the shipped Android backend the reference for response and UI data. The reference APK declares distinct headroom, preamp and limiter controls. Treat those as separate concepts when explaining Howl’s gain path.

**Work**

1. Keep the existing graphic EQ and preset values compatible. Add an opt-in parametric mode with peaking and shelf filters and editable frequency, gain and Q. Keep one mode active at a time. Use a single Howl coefficient generator for parametric playback, response evaluation and headroom estimation. Evaluate the same normalized coefficients at the active sample rate.
2. Add opt-in auto headroom based on the positive peak of the combined response, including preamp. Show applied attenuation and label the peak indicator as sample peak. Define the response and control behavior near Nyquist. Verify where the trim is applied and its effect on full-scale transients and combined boosts. A limiter remains a separate candidate pending measurements.
3. Preserve bypass and default flat behavior. Apply complete, versioned settings snapshots atomically, smooth changes, and keep allocation and locking outside the audio callback.

**Acceptance**

- Verify analytic response against Android-path rendered sweeps at 44.1 and 48 kHz. Cover individual peaking and shelf filters, overlapping bands, boost and cut, and a sample-rate change. Reject invalid values and cover extreme settings.
- Verify bypass and saved graphic preset compatibility. Worst-case boost and rapid-edit fixtures pass the agreed overload, transient and callback budgets.
