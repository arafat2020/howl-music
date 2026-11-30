# Howl UI ↔ Poweramp parity audit

**Date:** 2026-11-30  
**Baseline:** Current product UI on `main` (~`9594d05` + local working tree). **Not** the Phase 0–3 smoke `MainActivity` player.  
**Scope chosen:** Wave **A** (listening core) first, then Wave **B** (product surface). Report only — no UI implementation in this pass.  
**Identity rule:** Keep Howl palette (lime / purple / orange on `#101014`), Barlow typography, and Howl controls. Match Poweramp on **capability and clarity**, not chrome or skins.

DSP algorithm claims stay Howl-owned. Poweramp APK study evidence is in [poweramp-dsp-reference.md](../decisions/poweramp-dsp-reference.md). This audit covers **UI/UX surfaces**, not coefficient cloning.

---

## 1. Current map

### Information architecture

```mermaid
flowchart TB
  subgraph tabs [Bottom tabs]
    Library
    EQ
    Settings
  end
  MiniPlayer --> NowPlaying
  NowPlaying --> Queue
  NowPlaying --> Visualizer
  Settings --> Diagnostics
  Library --> MiniPlayer
  EQ --> MiniPlayer
  Settings --> MiniPlayer
```

| Surface | Primary file(s) | What ships today |
|---------|-----------------|------------------|
| Shell / nav | `ui/nav/HowlNavHost.kt` | Tabs Library · EQ · Settings; snackbars; motion-aware transitions |
| Mini player | `ui/player/MiniPlayer.kt` | Art, title, status line, Play/Pause; tap opens Now Playing |
| Now Playing | `ui/player/NowPlayingScreen.kt` | Large art (tilt/parallax), title/artist, scrubber, Prev/Play/Next (or ±seek), Queue, Visualizer |
| Library | `ui/library/LibraryScreen.kt` | Tracks / Albums / Artists; search; A–Z sort; Scan; play / play next |
| Equalizer | `ui/eq/EqualizerScreen.kt` | Graphic 10-band faders, response chart, preamp, bypass, presets, A/B compare, save |
| Queue | `ui/queue/QueueScreen.kt` | Current + upcoming; reorder / edit when allowed |
| Visualizer | `ui/visualizer/VisualizerScreen.kt` | Pulse / Levels from analysis feed |
| Settings | inline in `HowlNavHost` | Reduce motion; link to diagnostics; debug tools hook |
| Output diagnostics | `ui/settings/DiagnosticsScreen.kt` | Source/stream/hardware rates, route, EQ on/off, gapless state, underruns |
| Theme | `ui/theme/*`, `ui/components/*` | HowlTheme dark-first; Barlow; HowlButton / HowlSlider / AlbumArt / rows |

### Backing product data (UI incomplete)

| Capability | Data / engine | Product UI |
|------------|---------------|------------|
| Playlists | Room + `PlaylistRepository` | **No** browse/edit screen in nav |
| Repeat / shuffle prefs | `PreferencesRepository` | **No** Now Playing / Settings controls (engine/session support exists) |
| Parametric EQ | Native Phase 9.2 path; Phase 9.3 UI open | **Graphic only** in product EQ |
| Headroom / sample peak / limiter | Spec + diagnostics evolution | **Not** first-class on EQ screen (Phase 9.3 acceptance still open) |

---

## 2. Parity matrix

Severity: **Critical** = blocks “feels like a serious player while listening”; **High** = Poweramp users notice immediately; **Medium** = depth / power-user; **Later** = skins/widgets/ecosystem or explicit non-goal for Howl v1.

| Poweramp-class surface | Howl today | Severity | Wave |
|------------------------|------------|----------|------|
| Immersive Now Playing + dense transport | Present but text-heavy buttons; no shuffle/repeat UI; skip often ±seconds when queue thin | Critical | A |
| Persistent mini player with next/queue cues | Mini exists; no next, progress, or queue chip | High | A |
| Graphic EQ + live response | Strong start (chart + faders + presets + A/B) | — (baseline) | A |
| Parametric EQ + explicit Graphic/Parametric mode | Missing in product UI | Critical | A |
| Preamp + headroom / peak / limiter clarity | Preamp yes; headroom/peak/limiter not labeled independently on EQ | Critical | A |
| Preset recall with mode restore | Graphic presets + save; multi-mode storage pending (9.4) | High | A |
| A/B listening with loudness match | A/B slots exist; loudness match unavailable | Medium | A |
| Output / hi-res / route trust UI | Diagnostics screen rich but buried under Settings | High | A |
| Notification / lock screen / MediaSession | Service + Media3 present | Medium* | A |
| Library: albums / artists / tracks | Present | — | B |
| Library: folders / filesystem | Absent | High | B |
| Library: genres / years / rankings | Absent | Medium | B |
| Playlists UI | Data only | Critical | B |
| Queue editing | Present | — | B |
| Search depth (in-library + tags) | Simple title search | Medium | B |
| Settings density (DSP chain, output, gapless, RG) | Thin (motion + diagnostics link) | High | B |
| Visualizer | Present (v1) | Later polish | B |
| Skins / widgets / Android Auto skins | Absent | Later / non-goal | — |
| Clone Poweramp look | Must not | Non-goal | — |

\*System chrome depends on MediaSession metadata quality; treat as Wave A verification, not a new Compose screen.

---

## 3. Wave A — Listening core (ranked)

Goal: while a track is playing, Howl should feel as **controllable and trustworthy** as Poweramp’s listening surfaces—without becoming Poweramp visually.

### A1 — Now Playing transport density — Critical

**Gap:** Controls are labeled text buttons (`Previous` / `Play` / `Next` / `Queue` / `Visualizer`). Shuffle and repeat are not exposed though prefs/engine can support them. When the queue has no prev/next item, skip falls back to −5 s / +15 s without a clear mode indicator.

**Target:** Icon-first transport row; visible shuffle + repeat; always-visible queue affordance; optional seek-mode vs track-skip clarity; keep reduced-motion art behavior.

**Hooks:** Extend Phase 6.4; reuse `PreferencesRepository` repeat/shuffle.

### A2 — Mini player as command strip — High

**Gap:** Only Play/Pause. No scrublet, next, or queue depth cue. Status string often dominates over artist.

**Target:** Art · title/artist · optional thin progress · play + next; long-press or chevron still opens Now Playing.

**Hooks:** Phase 6.2 refresh.

### A3 — EQ modes + Parametric UX — Critical

**Gap:** Product EQ is Graphic-only. Phase 9.3 calls for Graphic/Parametric mode controls, draggable nodes, and mode-changing preset recall. Poweramp users expect both modes and an explicit mode switch.

**Target:** Mode toggle; Parametric editors (f, gain, Q); response curve stays source of truth from applied settings; bypass/reset/presets stay one tap away.

**Hooks:** Finish Phase 9.3; keep HowlTheme tokens (do not restyle as Poweramp).

### A4 — Headroom, sample peak, limiter as labeled UI — Critical

**Gap:** Poweramp APK surfaces distinct preamp / headroom / limiter language ([poweramp-dsp-reference.md](../decisions/poweramp-dsp-reference.md)). Howl EQ shows preamp; Phase 9.3 still requires independent headroom and sample-peak indicators. Users cannot tell boost room from clipping risk on the EQ screen.

**Target:** On EQ (and optionally Now Playing chrome): show estimated boost headroom vs reported sample peak; limiter as separate stage if/when shipped; never merge into one “gain” label.

**Hooks:** Phase 9.2–9.3 acceptance; diagnostics fields may feed the same snapshot.

### A5 — Preset / mode workflow honesty — High

**Gap:** Listening presets (Warmth / Vocal / Bass) and user saves work for Graphic. Multi-mode versioned storage and mode-changing recall still open (9.4). A/B reports loudness matching unavailable.

**Target:** Presets store mode; recall updates mode + editors + curve together; A/B level-match when measurement exists, otherwise keep the honest unavailable label.

**Hooks:** Complete Phase 9.4.

### A6 — Output trust in the listening path — High

**Gap:** `DiagnosticsScreen` already shows source codec/rate, app stream rate, hardware rate, route, EQ, gapless, underruns—competitive raw data—but it is a Settings sub-page, not part of the listening loop.

**Target:** Compact “Output” chip or sheet from Now Playing / EQ (rate · route · EQ on); full diagnostics remains deep link. Prefer clarity over dumping every field on Now Playing.

**Hooks:** Phase 8.2 + thin Wave A chrome on 6.4/6.5.

### A7 — System media surfaces check — Medium

**Gap:** Playback service exists; Poweramp parity includes reliable lock-screen / notification artwork, transport, and EQ-state honesty.

**Target:** Manual matrix: notification play/pause/skip, headset keys, artwork, no stale title after queue advance.

**Hooks:** Phase 4.3 / 4.4 verification under Wave A, not a redesign.

---

## 4. Wave B — Product surface (ranked)

Do **after** Wave A feels solid in daily listening.

### B1 — Playlists product UI — Critical

Room + `PlaylistRepository` already support create/rename/delete/reorder. No tab or library section. Poweramp users live in playlists.

**Target:** Playlists section in Library (or fourth tab later); add-to-playlist from track menus; edit order.

**Hooks:** Phase 5.3 data done → new UI slice (suggest Phase 6.3+ or short `10.x` UI-parity track).

### B2 — Folder / path browse — High

Poweramp’s folder browser is a core identity for local files. Howl is album/artist/track only.

**Target:** Folder tree or path grouping from scan URIs; play folder; respect SAF/MediaStore limits.

**Hooks:** Phase 5.2 scan extensions + Library UI.

### B3 — Settings density — High

Poweramp settings are deep (output, DSP order, gapless/crossfade, ReplayGain, lists). Howl Settings is almost empty.

**Target:** Grouped settings: Playback (repeat/shuffle defaults, gapless), Audio output (link diagnostics), EQ defaults, Accessibility (reduce motion), About. Wire to existing prefs/engine—avoid new DSP claims.

**Hooks:** New settings IA; Phase 8.x for output/gapless copy.

### B4 — Library depth (genre / year / other) — Medium

**Target:** Extra browse facets once scan metadata is reliable; don’t block Wave A.

### B5 — Search & track menus — Medium

**Target:** Richer search; long-press: play next, add to playlist, go to album/artist.

### B6 — Visualizer polish — Later

v1 Pulse/Levels is enough for Wave A. Spectrum/FFT polish stays Phase 7.x.

### Explicit Later / non-goals (unless product expands)

| Item | Reason |
|------|--------|
| Poweramp-style skins / theme market | Wrong brand strategy; Howl keeps one design system |
| Homescreen widgets clone | Nice-to-have after core IA |
| Pixel-perfect Poweramp layout | Violates identity rule |
| Claiming identical DSP / “Poweramp EQ” | Forbidden; Howl coefficients + Phase 9 validation only |
| Full Android Auto custom UI | Separate milestone |

---

## 5. Howl identity (do / don’t)

**Do**

- Keep `HowlPalette` + Barlow + existing shapes/spacing.
- Prefer denser **icon** transport and clearer **labels for audio state** (headroom, peak, bypass, pending apply).
- Reuse `HowlButton` / `HowlSlider` / list rows; extend rather than fork a second design language.
- Stay honest: “loudness matching unavailable”, pending EQ apply, preview vs applied curve.

**Don’t**

- Recreate Poweramp’s blue/skin chrome or widget aesthetic.
- Hide clipping risk behind a single preamp slider.
- Ship Parametric chrome before the engine path is selectable from Android playback (per 9.3).

---

## 6. Phase hooks

| Gap | Existing phase | Suggested action |
|-----|----------------|------------------|
| NP / mini density, shuffle/repeat UI | 6.2, 6.4 | **Reopen polish** under mentoring (Wave A1–A2) |
| EQ Graphic chart (done) | 9.3 partial | Keep; don’t regress |
| Parametric + mode controls | 9.3 open | **Primary Wave A3** |
| Headroom / peak UI | 9.2 / 9.3 | **Primary Wave A4** |
| Presets mode + A/B loudness | 9.4 open | Wave A5 |
| Physical DSP validation | 9.5 | Parallel; not blocked by chrome polish |
| Output diagnostics surface | 8.2 | Wave A6 promotion into listening chrome |
| Playlists UI | 5.3 data | Wave B1 UI phase |
| Folders | 5.2 / 6.3 | Wave B2 |
| Settings IA | — | Wave B3 new thin phase |
| Visualizer | 7.2 | Wave B6 later |
| Gapless UX copy | 8.1 | Settings + diagnostics wording |

**Suggested short track name (optional):** Milestone **10 — Listening UI parity** with phases 10.1 Now Playing/Mini, 10.2 EQ trust chrome, 10.3 Library/playlists/settings—only if you want Wave A/B separated from Milestone 9 DSP validation paperwork.

---

## 7. Recommended execution order (after report approval)

1. **A1 + A2** — Now Playing + mini (fast perceived leap).  
2. **A4** — Headroom/peak labels on EQ (trust).  
3. **A3** — Parametric + mode (largest EQ gap; depends on playback integration).  
4. **A5 + A6** — Preset mode honesty + output chip.  
5. **A7** — System media checklist.  
6. Then **B1 → B3 → B2** (playlists, settings, folders).

Stop and review after each step (existing mentoring rule).

---

## 8. Success criteria for “toe to toe” (Wave A)

Wave A is “good enough to claim listening parity” when:

- Shuffle/repeat and queue are obvious on Now Playing without opening Settings.
- Mini player can advance tracks without opening Now Playing.
- EQ shows Graphic/Parametric mode (or a dated “Parametric coming” only if engine truly blocked—prefer shipping mode).
- Preamp, headroom, and sample peak are independently readable; bypass state is obvious.
- Output rate/route is one tap from the listening path.
- Nothing claims Poweramp-identical processing.

Wave B “toe to toe” on **library product** additionally needs playlists UI + folder browse + a real settings hierarchy.

---

## 9. Sources

- Live Compose tree under `android-app/src/main/java/com/howl/music/ui/`
- [docs/decisions/poweramp-dsp-reference.md](../decisions/poweramp-dsp-reference.md)
- Phase docs 6.1–6.6, 7.x, 8.2, 9.1–9.5
