# Deep dive: media load failure on real devices

**Date:** 2026-11-30  
**Context:** Investigate before Wave A UI work. No physical phone was attached during this write-up; conclusions are from the **current** playback pipeline vs what a real library contains. Confirm with `adb logcat` on device (commands below).

## What the user sees

[`MainActivity.updatePlayer`](../../android-app/src/main/java/com/howl/music/MainActivity.kt) sets mini-player / Now Playing status from:

```text
player.playerError?.message ?: …
```

[`HowlMedia3Player`](../../android-media/src/main/java/com/howl/music/media/HowlMedia3Player.kt) turns native failures into:

```text
PlaybackException("<operation> failed (<StatusName>)", …, ERROR_CODE_IO_UNSPECIFIED)
```

So a typical on-device string is:

| Visible status | Meaning |
|----------------|---------|
| `This format isn’t supported yet. Howl plays stereo WAV and FLAC.` | Staged file opened, but decoder rejected it (`UnsupportedFormat`) |
| `Couldn’t open the audio file.` | Path missing / unreadable after staging (`FileOpenFailed`) |
| `Couldn’t copy track for playback (permission or storage).` | Staging failed or non-file URI reached load |
| `Couldn’t update the queue.` / staging IO copy | Queue edit rejected (`RESULT_ERROR_IO` / bad URI) |

Also watch Logcat tags:

- `HowlPlaybackService` — `Could not stage the selected track`
- `HowlPlaybackService` — `Could not create the playback engine`

---

## End-to-end load path

```mermaid
sequenceDiagram
  participant UI as Library_MainActivity
  participant Sess as HowlPlaybackService
  participant Stage as sourceExecutor_stageTrack
  participant P as HowlMedia3Player
  participant E as HowlEngine_openDecoder

  UI->>Sess: Queue AddNow with content MediaStore URI
  Sess->>Sess: indexedTrackUri gate
  Sess->>Stage: copy content URI to cache file
  Stage-->>P: MediaItem with file:// staged path
  P->>E: load(path)
  E-->>P: Ok or UnsupportedFormat_FileOpenFailed
  P-->>UI: playerError message or Playing
```

### Gate 1 — URI shape ([`indexedTrackUri`](../../android-media/src/main/java/com/howl/music/media/HowlPlaybackService.kt))

Accepts only:

```text
content://media/<volume>/audio/media/<positiveId>
```

(`scheme=content`, `authority=media`, exactly four path segments, third = `media`).

Library scan builds that form via `ContentUris.withAppendedId` ([`MediaScanner`](../../android-app/src/main/java/com/howl/music/data/scan/MediaScanner.kt)). Odd OEM or tree URIs outside this shape never stage → queue edit fails.

### Gate 2 — Staging (content → private file)

Native decoders need a **seekable filesystem path**. The service copies the MediaStore stream into `cacheDir/playback-sources-…/track-….audio`.

Failure modes (more common on phones than emulators):

- `SecurityException` / permission revoked after scan
- Provider closes / cloud-backed media not fully downloaded
- Disk full / cache quota
- Interrupted copy on service destroy

On failure, staging **returns the item still pointing at the content URI**. Prepare then dies at Gate 3 with a file-URI error—not a codec error.

### Gate 3 — Native `engine.load(path)`

[`openDecoder`](../../native/audio-engine/src/decoder_factory.cpp) supports **WAV** and **FLAC** only ([decoder-strategy.md](../decisions/decoder-strategy.md)).

[`MediaScanner`](../../android-app/src/main/java/com/howl/music/data/scan/MediaScanner.kt) indexes **all** `IS_MUSIC` rows with `MIME_TYPE LIKE 'audio/%'` — typically **MP3, AAC/M4A, Ogg, Opus**, etc.

So on a real phone library:

1. Scan succeeds (rows appear).
2. User taps a normal MP3/M4A.
3. Staging often succeeds (bytes copy).
4. `load` → **`UnsupportedFormat`** → UI: `Load media failed (UnsupportedFormat)`.

This is the **most likely** explanation for “media load failed” when the library looks populated but playback dies.

Emulator tests often use planted **WAV/FLAC** fixtures, so they pass while the phone fails.

### Gate 4 — Start / stream policy

Even for WAV/FLAC, Engine still requires **stereo**. Mono files → `UnsupportedFormat`. Sample-rate handling may reopen Oboe or reject depending on path; mismatches are a secondary failure after format support.

---

## Why emulator can lie

| Emulator | Real device |
|----------|-------------|
| Small library, often Howl’s own WAV/FLAC assets | Hundreds of MP3/AAC tracks |
| Fresh grants, local MediaStore files | OEM MediaStore, SD card, “pending” cloud items |
| Instrumentation plants compatible fixtures | User taps whatever is listed |

Release builds also hide the debug sample-tone fallback (`BuildConfig.DEBUG` only in [`togglePlayback`](../../android-app/src/main/java/com/howl/music/MainActivity.kt)).

---

## Ranked root causes (real device)

1. **Critical — Codec coverage:** Library indexes compressed formats; engine only WAV/FLAC → `Load media failed (UnsupportedFormat)`.
2. **High — Staging / permission:** Copy fails → file URI errors; check Logcat `Could not stage`.
3. **Medium — Mono / exotic WAV/FLAC** → `UnsupportedFormat` after open.
4. **Medium — URI gate:** Non-standard content URIs never enter staging.
5. **Lower — Service create:** Engine/session create fails → “Playback is unavailable” style states (separate from load).

Foreground service permissions for media playback are declared in the media module manifest; that is unlikely to be the *load* error if the session connects and the track title appears.

---

## Confirm on the phone (5 minutes)

```bash
adb devices
adb logcat -c
# Reproduce: open Howl → Scan → play a typical library track
adb logcat -s HowlPlaybackService:* HowlEngine:* AndroidRuntime:E *:S
```

Also note the exact **status line** under the title (mini player / Now Playing).

Optional MIME check for the failing track’s MediaStore id:

```bash
adb shell content query --uri content://media/external/audio/media/<ID> \
  --projection _id:_display_name:mime_type:_data
```

If `mime_type` is `audio/mpeg` / `audio/mp4` / `audio/aac`, that confirms Gate 3.

---

## Fix direction

| Priority | Change | Status |
|----------|--------|--------|
| P0 | Filter MediaStore scan to playable MIME types; prune stale rows on completed scan | **Done** (WAV/FLAC, then +MP3) |
| P0 | Human error for `UnsupportedFormat` / staging failures instead of raw status names | **Done** |
| P1 | Staging fail-closed (never hand `content://` to `loadCurrentItem`); log MIME + display name | **Done** |
| P2 | Broader MediaStore URI acceptance if OEMs break the 4-segment assumption | Open |
| Tier B | MediaCodec MP3 (`MediaCodecDecoder`) | **Done** (2026-11-30); AAC still open |

**On device:** reinstall → **Scan music** again so MP3 rows return to Library.

---

## Relation to UI audit

[ui-poweramp-parity.md](ui-poweramp-parity.md) Wave A assumes listening works. **Unblock load/format before or in parallel with A1–A2**, or restrict the demo library to WAV/FLAC and label that clearly in Library.

## Poweramp native media-open comparison

Ghidra 12.1.4, Poweramp build 1038, ARM64 audio core. The analysis uses the APK and ELF identities recorded in the [DSP reference notes](../decisions/poweramp-dsp-reference.md). Addresses below are Ghidra addresses with import base `0x100000`.

| Evidence | Observed behavior |
|---|---|
| `0x003dbf30` and `0x003dc144`, JNI tables for `native_open_fd` and `native_open_fd_str` | Open filesystem inputs and return descriptors or open errors. |
| `0x00408b40`, FFmpeg decoder open path | Duplicates a supplied descriptor, examines it with `fstat`, and checks the current seek position for a regular file. The function has a custom AVIO path and calls `avformat_open_input`, `avformat_find_stream_info` and `avcodec_open2`. |
| `0x004104f0`, Musepack open path | Has separate branches for opening a path and duplicating an existing descriptor before wrapping it with `fdopen`. |

The static trace establishes descriptor-based paths and container/codec negotiation. It does not establish which path Poweramp chose for a particular library track or prove the cause of a Howl failure on a phone. Howl currently stages MediaStore bytes in a cache file before the native engine sees them. The MP3 decoder already passes a descriptor to Android’s extractor, but that descriptor refers to the staged cache file.

A descriptor-first Howl path would retain the provider's offset and length, test seekability, and keep an owned descriptor for each decoder lifetime. Copying remains a fallback for providers that cannot supply a seekable descriptor. That change needs playback, seek, gapless and cleanup coverage across providers. The current diagnostic change identifies media permission, a stale library location, a staging I/O failure, native decoder rejection, or output-device open failure in the app.
