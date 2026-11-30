# Phase 9.4 — Listening presets and A/B comparison

**Milestone:** 9 — Musical DSP and equalizer  
**Depends on:** 9.2, 9.3  
**Status:** In progress. Graphic listening presets and manual A/B previews implemented. Matched listening and versioned multi-mode storage are pending.

Turn musical goals into useful, original presets. Start with gentle tuning for warmth, vocal presence and low-end definition. Keep the flat setting as the default. The reference APK describes a mode-changing preset workflow, so Howl presets should explicitly store their mode and restore it on recall.

**Work**

1. Tune on the Phase 9.1 excerpts at matched loudness. Record where each curve helped or hurt, including on a speaker and headphones when available.
2. Add two editable comparison slots. Level-match A/B previews using measured loudness where available and show when a match is unavailable. Keep previews and their trim transient.
3. Save and recall the new settings through the existing preset flow. Version stored settings, migrate previous presets as Graphic and preserve user edits. Cover presets recalled across modes and undoing a mode-changing recall.

**Acceptance**

- Compare each new preset to Flat using matched playback levels and record audible tradeoffs on representative material.
- A/B switching avoids audible clicks and persists settings only when saved. Old presets recall their original curves after upgrade and process restart.

## Graphic preset and comparison implementation

The preset picker includes Flat and three original Graphic curves. The three listening presets use −3 dB preamp. At 44.1 and 48 kHz the sampled steady-state response remains at or below unity, including preamp. Individual boosts stay within 2 dB. These are starting curves for listening evaluation.

| Preset | Tuning intent | Representative response relative to manually set preamp |
|---|---|---|
| Warmth | Emphasize body around 125–250 Hz with a gentle treble reduction | About +2.4 dB at 125 Hz and −1.2 dB at 8 kHz |
| Vocal presence | Bring forward the range around 2 kHz | About +2.3 dB at 2 kHz and −1.3 dB at 62.5 Hz |
| Bass definition | Emphasize the bass fundamentals while easing lower-mid buildup | About +2.1 dB at 62.5 Hz and −1.1 dB at 500 Hz |

A/B starts with the current settings in A and Flat in B. Either slot can select a listening or saved preset. Switching uses the existing smoothed Graphic DSP controls. Ending a comparison restores the settings active when it began. Slots are transient and the dialog reports that loudness matching is unavailable.

Android unit tests and the release-profile regression passed. The regression checked the native response of the presets on a 20 Hz to 20 kHz grid at both rates. The API 36 emulator UI check selected Warmth, assigned different presets to both slots, and verified that ending a Flat preview restored the original −3 dB preamp.

Remaining work includes listening with representative excerpts and matched levels, verifying switching artifacts through the device output, and migrating stored settings when Parametric mode becomes selectable through Android playback.
