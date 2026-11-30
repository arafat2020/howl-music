# Phase 9.3 — Interactive EQ in the Howl theme

**Milestone:** 9 — Musical DSP and equalizer  
**Depends on:** 9.2  
**Status:** Planned

Make sound shaping easy to understand by replacing the existing band-gain guide with a response curve derived from Howl's active filters. Design the layout for Howl and use the existing `HowlTheme` color tokens, typography, shapes and spacing.

**Work**

1. Place the response curve above the controls. Show the current gain trace on a log-frequency axis, with headroom and sample-peak indicators labeled independently. Derive the curve from the active sample rate and the engine’s applied settings snapshot and coefficient model. Keep the applied curve and headroom estimate tied to the same settings and sample rate. Refresh it after a sample-rate change and identify previews while an edit is still pending.
2. Provide Graphic and Parametric editing, draggable nodes in Parametric mode, equivalent sliders or step controls, and accessible readouts for frequency, gain and Q.
3. Keep bypass, reset and preset recall easy to reach. Give Graphic and Parametric explicit mode controls. When a preset changes modes, immediately reflect the active mode and retain the previous draft. In reduced motion, draw a stable static trace and preserve all editing functions.

**Acceptance**

- Compare the curve to measured engine response for representative curves at both rates. Explain attenuation and bypass state visually and through accessibility semantics.
- Verify touch, TalkBack, large text, compact screens, dark and light themes, reduced motion and rotation. Existing presets remain selectable and editable. Verify that a mode-changing preset updates the visible controls, curve and accessibility state together.
