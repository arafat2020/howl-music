# Phase 9.3 — Interactive EQ in the Howl theme

**Milestone:** 9 — Musical DSP and equalizer  
**Depends on:** 9.2  
**Status:** In progress. Graphic EQ response chart implemented. Parametric editing and live metering depend on Android playback integration from Phase 9.2.

Make sound shaping easy to understand by replacing the existing band-gain guide with a response curve derived from Howl's active filters. Design the layout for Howl and use the existing `HowlTheme` color tokens, typography, shapes and spacing.

**Work**

1. Place the response curve above the controls. Show the current gain trace on a log-frequency axis, with headroom and sample-peak indicators labeled independently. Derive the curve from the active sample rate and the engine’s applied settings snapshot and coefficient model. Keep the applied curve and headroom estimate tied to the same settings and sample rate. Refresh it after a sample-rate change and identify previews while an edit is still pending.
2. Provide Graphic and Parametric editing, draggable nodes in Parametric mode, equivalent sliders or step controls, and accessible readouts for frequency, gain and Q.
3. Keep bypass, reset and preset recall easy to reach. Give Graphic and Parametric explicit mode controls. When a preset changes modes, immediately reflect the active mode and retain the previous draft. In reduced motion, draw a stable static trace and preserve all editing functions.

**Acceptance**

- Compare the curve to measured engine response for representative curves at both rates. Explain attenuation and bypass state visually and through accessibility semantics.
- Verify touch, TalkBack, large text, compact screens, dark and light themes, reduced motion and rotation. Existing presets remain selectable and editable. Verify that a mode-changing preset updates the visible controls, curve and accessibility state together.

## Graphic response chart

The Graphic EQ panel uses Howl’s existing Material color and typography tokens. It plots the native Graphic filter response plus preamp on a logarithmic frequency axis. The panel reads the active app stream rate only while the EQ screen is active and labels a 48 kHz preview when the stream rate is unavailable. Queued settings are labeled pending while the session acknowledges them. Bypass displays the zero-dB trace. Existing presets and controls remain available.

The ARM64 API 36 emulator smoke check showed the idle preview, accepted a +7 dB preamp edit, and displayed a flat zero-dB trace after bypass. The release-profile regression passed. Its Android bridge check covers Flat and a +12 dB band with −3 dB preamp at 44.1 and 48 kHz, and rejects a request above Nyquist. Parametric controls, published headroom and sample peak, and broader accessibility/device checks remain open.
