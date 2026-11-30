# Phase 9.4 — Listening presets and A/B comparison

**Milestone:** 9 — Musical DSP and equalizer  
**Depends on:** 9.2, 9.3  
**Status:** Planned

Turn musical goals into useful, original presets. Start with gentle tuning for warmth, vocal presence and low-end definition. Keep the flat setting as the default. The reference APK describes a mode-changing preset workflow, so Howl presets should explicitly store their mode and restore it on recall.

**Work**

1. Tune on the Phase 9.1 excerpts at matched loudness. Record where each curve helped or hurt, including on a speaker and headphones when available.
2. Add two editable comparison slots. Level-match A/B previews using measured loudness where available and show when a match is unavailable. Keep previews and their trim transient.
3. Save and recall the new settings through the existing preset flow. Version stored settings, migrate previous presets as Graphic and preserve user edits. Cover presets recalled across modes and undoing a mode-changing recall.

**Acceptance**

- Compare each new preset to Flat using matched playback levels and record audible tradeoffs on representative material.
- A/B switching avoids audible clicks and persists settings only when saved. Old presets recall their original curves after upgrade and process restart.
