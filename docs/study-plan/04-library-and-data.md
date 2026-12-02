# 04 — Library and data

## Goal

See how a scan becomes Room rows, how artwork is cached, and which of those rows the player actually needs. Playback itself is the next segment.

## Read these

| Path | What to look at |
|------|-----------------|
| `android-app/src/main/java/com/howl/music/data/db/HowlDatabase.kt` | Entities, version 2, `AutoMigration(from = 1, to = 2)`, `open` |
| `android-app/src/main/java/com/howl/music/data/db/entities/TrackEntity.kt` | Track columns |
| `android-app/src/main/java/com/howl/music/data/db/entities/AlbumEntity.kt` | Album |
| `android-app/src/main/java/com/howl/music/data/db/entities/ArtistEntity.kt` | Artist |
| `android-app/src/main/java/com/howl/music/data/db/entities/PlaylistEntity.kt` | Playlist |
| `android-app/src/main/java/com/howl/music/data/db/entities/PlaylistTrackEntity.kt` | Playlist membership |
| `android-app/src/main/java/com/howl/music/data/db/entities/PreferencesEntity.kt` | Stored playback prefs |
| `android-app/src/main/java/com/howl/music/data/db/entities/EqPresetEntity.kt` | Saved EQ |
| `android-app/src/main/java/com/howl/music/data/db/LibraryRow.kt` | The row the UI plays |
| `android-app/src/main/java/com/howl/music/data/db/dao/LibraryDao.kt` | Library queries |
| `android-app/src/main/java/com/howl/music/data/db/dao/PlaylistDao.kt` | Playlist queries |
| `android-app/src/main/java/com/howl/music/data/db/dao/PreferencesDao.kt` | Preferences |
| `android-app/src/main/java/com/howl/music/data/db/dao/EqPresetDao.kt` | Presets |
| `android-app/src/main/java/com/howl/music/data/scan/MediaScanner.kt` | `SUPPORTED_MIME_TYPES`, `tracks()` |
| `android-app/src/main/java/com/howl/music/data/scan/LibraryScanRepository.kt` | `scan`, `saveBatch`, `pruneMissing` |
| `android-app/src/main/java/com/howl/music/ui/library/LibraryViewModel.kt` | What `LibraryScreen` collects |
| `android-app/src/main/java/com/howl/music/ui/debug/ScanActivity.kt` | The scan UI `MainActivity.onScan` starts |
| `android-app/src/main/java/com/howl/music/data/artwork/ArtworkRepository.kt` | `request`, Coil `ImageLoader` |
| `android-app/src/main/java/com/howl/music/data/playlist/PlaylistRepository.kt` | Playlist writes |
| `android-app/src/main/java/com/howl/music/data/prefs/PreferencesRepository.kt` | `reducedMotion`, repeat, shuffle |
| `android-app/src/main/java/com/howl/music/data/prefs/MotionPreferences.kt` | Motion preference helpers |
| `android-app/src/main/java/com/howl/music/data/eq/EqPresetRepository.kt` | `create`, `presets` |
| `android-app/schemas/` | Exported Room schema (directory next to the app module sources) |

## Key concepts

**One database file, more than one opener.** `HowlDatabase.open` builds `howl-library.db` with `enableMultiInstanceInvalidation()`. `MainActivity` opens one instance. `EqualizerViewModel` opens another for presets. They are not a shared singleton. The comment on `open` says the caller owns the instance.

**Scan is MediaStore, then Room.** `MediaScanner.tracks()` queries `MediaStore` with `IS_MUSIC != 0` and a MIME allow-list: FLAC (`audio/flac`, `audio/x-flac`), WAV (`audio/wav`, `audio/x-wav`, `audio/wave`, `audio/vnd.wave`), and MPEG (`audio/mpeg`, `audio/mp3`, `audio/x-mpeg`). `LibraryScanRepository.scan` batches those `ScannedTrack`s and prunes URIs that disappeared.

**The library does not decode.** Indexed MIME types are a catalog. What `openDecoder` will actually open is segment 07. `docs/release/known-limitations.md` states the playback set: stereo WAV (16-bit integer and 32-bit float), stereo FLAC, and MP3 via MediaCodec. AAC/M4A is not in the scanner list.

**Preferences are applied when the controller attaches.** `MainActivity.applyPlaybackPreferences` reads `preferences.get()` and sets `repeatMode` and `shuffleModeEnabled` on the `MediaController`, except it skips repeat for `HowlPlaybackService.SAMPLE_MEDIA_ID`.

**Artwork is a Coil pipeline.** `ArtworkRepository.request` builds an `ImageRequest`. The loader’s key and fetcher live in `createLoader`. The visualizer later asks for a 128-pixel bitmap to color the ring. That is segment 11.

**EQ presets are gains, not DSP objects.** `EqPresetRepository.create` stores a name and an `EqState`. Applying them is `EqualizerViewModel.applyPreset`, which clamps preamp to `-24..12` and each band to `-12..12` before `submit`.

## Call flow

```mermaid
flowchart LR
    Store["MediaStore audio"] --> Scan["MediaScanner.tracks"]
    Scan --> Repo["LibraryScanRepository.scan"]
    Repo --> Room["HowlDatabase track/album/artist"]
    Room --> VM["LibraryViewModel"]
    VM --> UI["LibraryScreen"]
    UI --> Play["MainActivity.playTrack"]
    Play --> MC["MediaController setMediaItem"]
```

`playTrack` is still in `MainActivity`. This segment ends when a `LibraryRow` becomes a `MediaItem`. The service stages the file in the next segment.

## Self-check

1. Which MIME types can appear in the library, and where is the array declared?
2. Why can the equalizer and the activity each call `HowlDatabase.open`?
3. What does `pruneMissing` protect against after a scan?
4. Which repository feeds `HowlTheme`’s reduced-motion flag?
5. A saved preset can contain values outside the fader range. Which function clamps them, and to what limits?

## Exercise

Open `MediaScanner.kt` and `docs/release/known-limitations.md`. Make a two-column list: MIME types the scanner accepts, and formats the release notes say can play. Note any scanner entry whose decoder you have not met yet (you will, in segment 07). Do not add a format.
