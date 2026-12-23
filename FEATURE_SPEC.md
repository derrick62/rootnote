# Rootnote — Planned Features Specification & Verification Checklist

> **Temporary working document** (delete once all features are implemented and verified).
> Every feature below defines **what it does**, **exact expected behavior**, **what counts as standard final-version quality**, and **how to test and confirm it** (both automated `ctest` checks and manual UI checks).

---

## Progress Tracker

| # | Feature | Category | Automated Tests | Manual Check | Status |
|---|---------|----------|-----------------|--------------|--------|
| 1 | Crossfade | Audio & Playback | Passed (`ctest`) | Ready | Implemented |
| 2 | Gapless Playback | Audio & Playback | Passed (`ctest`) | Ready | Implemented |
| 3 | ReplayGain | Audio & Playback | Passed (`ctest`) | Ready | Implemented |
| 4 | 10-Band Equalizer | Audio & Playback | Passed (`ctest`) | Ready | Implemented |
| 5 | Library Sorting | Audio & Playback | Passed (`ctest`) | Ready | Implemented |
| 6 | Playlist Import / Export (`.m3u` / `.m3u8`) | Power-User & Library | Passed (`ctest`) | Ready | Implemented |
| 7 | Tag & Metadata Editing | Power-User & Library | Passed (`ctest`) | Ready | Implemented |
| 8 | Lyrics (Embedded & `.lrc`) | Power-User & Library | Passed (`ctest`) | Ready | Implemented |
| 9 | Smart Playlists | Power-User & Library | Passed (`ctest`) | Ready | Implemented |
| 10 | Customizable Layouts / Presets | Power-User & Library | Passed (`ctest`) | Ready | Implemented |
| 11 | Audio Conversion | Power-User & Library | Passed (`ctest`) | Ready | Implemented |
| 12 | Scrobbling (ListenBrainz / Last.fm) | Power-User & Library | Passed (`ctest`) | Ready | Implemented |

---

## 1. Crossfade

### What it does
Smoothly fades out the end of the currently playing track while simultaneously fading in the start of the next track using dual playback decks.

### Expected behavior
- Configurable via Menu → **Crossfade** with presets: `Off` (default), `2 s`, `4 s`, `6 s`, `8 s`. Setting persists across restarts (`QSettings`).
- Applies on **automatic** track-to-track transitions (playlist, queue, shuffle, repeat).
- Manual skips (**Next**, **Previous**, double-clicking a track) stay responsive (instant cut or optional short micro-fade, never a sluggish 6 s wait).
- Uses an **equal-power curve** (no audible volume dip in the middle of the fade).
- **Short-track guard:** tracks shorter than `2 × crossfadeDuration` do not crossfade.
- **Live controls during a fade:**
  - Changing master volume scales both decks proportionally.
  - Pressing **Pause** pauses both decks cleanly.
  - Seeking backwards cancels the in-progress fade and restores full volume on the active deck.
  - Bluetooth disconnect pauses both decks and rebinds both audio outputs safely.
- Header title, artwork, progress bar, playing row, and MPRIS switch to the incoming track as soon as the fade begins.

### Final-version quality bar
- Zero audible clicks, pops, or volume dips during transition.
- Zero leaked audio from the outgoing deck after the fade finishes.
- All existing queue/shuffle/repeat/Bluetooth behaviors remain intact.

### How to test & confirm
- **Automated (`ctest`):** Verify crossfade duration persistence, short-track guard, deck swap state, queue/repeat/shuffle transition with crossfade enabled, and seek/pause cancellation.
- **Manual:**
  1. Set Crossfade to `4 s`, play a track, and seek to `duration - 8 s`.
  2. Confirm the next track fades in smoothly over the last 4 s with no volume dip, and the UI/MPRIS switches cleanly.
  3. Adjust volume mid-fade and confirm both tracks respond together; press Pause mid-fade and confirm silence.

---

## 2. Gapless Playback

### What it does
Eliminates the audible silence gap between consecutive tracks (essential for live albums, DJ mixes, and continuous concept albums).

### Expected behavior
- Toggleable via Menu → **Gapless playback** (enabled by default when Crossfade is `Off`; persists in `QSettings`).
- When Crossfade is `Off` and Gapless is `On`, the standby deck preloads the next track ~1–2 s before the current track ends so it starts seamlessly at sample/frame boundary with no noticeable pause.
- Works across playlists, album views, queue items, and repeat modes.
- When Crossfade is enabled (`> 0 s`), Crossfade takes precedence over Gapless.

### Final-version quality bar
- No perceptible stutter, silence gap, or double-start between two back-to-back tracks (e.g., continuous sine wave or live album tracks).
- Preloading does not corrupt `current()` metadata, play counts, or MPRIS before the actual transition occurs.

### How to test & confirm
- **Automated (`ctest`):** Generate two consecutive continuous WAV files, verify next track preloads without prematurely changing `current()`, and advances immediately on end-of-media.
- **Manual:**
  1. Turn Crossfade `Off` and Gapless `On`.
  2. Play two consecutive tracks from a continuous/live album.
  3. Confirm the transition has no dead air gap and the UI updates right at the boundary.

---

## 3. ReplayGain

### What it does
Reads standard ReplayGain tags (`REPLAYGAIN_TRACK_GAIN`, `REPLAYGAIN_TRACK_PEAK`, `REPLAYGAIN_ALBUM_GAIN`, `REPLAYGAIN_ALBUM_PEAK`, plus `R128_TRACK_GAIN` / `R128_ALBUM_GAIN` for Opus) via TagLib and automatically normalizes loudness across tracks and albums.

### Expected behavior
- Configurable via Menu → **ReplayGain**: `Off` (default), `Track`, `Album`. Persists in `QSettings`.
- Optional preamp / fallback gain for untagged tracks (default `0 dB`) and **peak-clipping prevention** (gain is clamped so `peak × linearGain <= 1.0`).
- Gain values are extracted during library scan and stored in SQLite (with automatic schema migration for existing libraries).
- Switching ReplayGain mode updates the active track's playback gain immediately without restarting the track.
- In `Album` mode, falls back to `Track` gain if album gain tags are absent.

### Final-version quality bar
- Loudly mastered tracks (e.g., `-9 dB` tag) and quiet tracks (e.g., `+3 dB` tag) play at consistent perceived loudness.
- Never distorts/clips when peak tag indicates headroom limit.
- Untagged tracks play normally without errors or sudden volume jumps.

### How to test & confirm
- **Automated (`ctest`):** Write test audio files with ReplayGain tags, verify TagLib extraction + SQLite storage, verify dB-to-linear gain math, verify Album→Track fallback, and verify peak-clipping clamp.
- **Manual:**
  1. Play a track tagged `-10 dB` and toggle ReplayGain between `Off` and `Track`.
  2. Confirm immediate, smooth volume drop when enabled and restoration when disabled.

---

## 4. 10-Band Equalizer

### What it does
Provides a real-time 10-band graphic equalizer (`31 Hz`, `62 Hz`, `125 Hz`, `250 Hz`, `500 Hz`, `1 kHz`, `2 kHz`, `4 kHz`, `8 kHz`, `16 kHz`) plus a preamp slider and built-in/custom presets.

### Expected behavior
- Accessible via Menu → **Equalizer…** (or shortcut `Ctrl+E`), opening a compact themed dialog matching Rootnote's active palette.
- Master **Enable / Bypass** toggle and **Reset (Flat)** button.
- Each band adjustable from `-12 dB` to `+12 dB` with live real-time audio effect (no track restart required).
- Built-in presets: `Flat`, `Bass Boost`, `Vocal`, `Acoustic`, `Electronic`, `Rock`, `Classical`, `Late Night`.
- Ability to save and delete custom user presets; active preset, band values, and enabled state persist in `QSettings`.
- Audio processing runs through a real DSP/GStreamer pipeline (`equalizer-10bands`) with zero audio dropouts when dragging sliders.

### Final-version quality bar
- Clearly audible frequency shaping in real time as any slider is dragged.
- Bypassing immediately returns to untouched flat audio.
- Works cleanly alongside volume, ReplayGain, crossfade, and Bluetooth disconnects.

### How to test & confirm
- **Automated (`ctest`):** Verify preset definitions, clamping to `[-12, +12] dB`, custom preset save/load/delete in `QSettings`, and DSP pipeline initialization.
- **Manual:**
  1. Open Equalizer (`Ctrl+E`) while music is playing.
  2. Enable EQ, drag `62 Hz` / `125 Hz` up to `+10 dB` and `8 kHz` / `16 kHz` down to `-10 dB` — confirm clear real-time bass boost and treble cut.
  3. Toggle Bypass on/off and restart Rootnote to confirm settings persist.

---

## 5. Library Sorting

### What it does
Allows sorting tracks in library views (`All tracks`, `Favorites`, `Recently added`, `Artists`, `Albums`, `Genres`, `Folders`) by multiple fields in ascending or descending order.

### Expected behavior
- Sort control in the view bar (compact themed dropdown + ascending/descending toggle) for sortable views:
  - `Default` (track number in album view, newest first in Recently added, etc.)
  - `Title`
  - `Artist`
  - `Album`
  - `Year`
  - `Duration`
  - `Recently added`
- Custom playlists (`Now playing` and user playlists) preserve their manual drag-and-drop order (not overwritten by library sort).
- Sort choice persists per-view or globally in `QSettings`.
- Changing sort order while playing updates `PlaybackController`'s context via `updateContext()` so the currently playing track keeps playing without interruption and Next/Previous follow the new order.

### Final-version quality bar
- Case-insensitive natural sorting; missing years/metadata sort cleanly to the bottom instead of scrambling the top.
- Instantaneous on libraries with thousands of tracks.
- Never disrupts active playback or mutates saved playlist ordering.

### How to test & confirm
- **Automated (`ctest`):** Verify sort order for every sort field (asc + desc), case-insensitivity, missing-field handling, and `updateContext()` preserving current track after re-sort.
- **Manual:**
  1. Open **All tracks**, start playing a track, switch sort to **Duration (Descending)** and **Year (Ascending)**.
  2. Confirm playback continues uninterrupted, rows re-order immediately, and pressing Next plays the next row in the new order.

---

## 6. Playlist Import / Export (`.m3u` / `.m3u8`)

### What it does
Imports standard `.m3u` / `.m3u8` playlists into Rootnote and exports any saved playlist (or *Now playing*) to a standard `.m3u8` file with `#EXTM3U` / `#EXTINF` metadata.

### Expected behavior
- **Export:** Right-click a playlist tab/sidebar item (or Menu → **Export playlist…**) → saves a UTF-8 `.m3u8` file with `#EXTM3U`, `#EXTINF:<seconds>,<Artist> - <Title>`, and track paths.
- **Import:** Menu → **Import playlist…** (or drag-and-drop / open a `.m3u` / `.m3u8` file) → parses relative and absolute paths (plus `file://` URLs), imports any unknown tracks into the library, creates a named playlist from the filename, and preserves exact track order.
- Missing entries in an imported `.m3u` are gracefully skipped with a clear status summary (e.g., *"Imported 18 tracks (2 missing)"*).

### Final-version quality bar
- Exported `.m3u8` opens cleanly in VLC, AIMP, and Rootnote itself (round-trip fidelity).
- Handles spaces, Unicode characters, Windows `\r\n` line endings, comments (`#`), and relative paths cleanly.

### How to test & confirm
- **Automated (`ctest`):** Export a playlist to `.m3u8`, verify `#EXTM3U`/`#EXTINF` format, re-import from both absolute and relative paths (including Unicode filenames and missing files), and assert exact track order.
- **Manual:**
  1. Export a playlist to `/tmp/test.m3u8`, inspect it, then import it back into Rootnote.
  2. Confirm the new playlist has the exact same tracks in the exact same order.

---

## 7. Tag & Metadata Editing

### What it does
Lets the user inspect and edit track tags (`Title`, `Artist`, `Album`, `Album artist`, `Genre`, `Year`, `Track number`, and embedded cover art) and writes changes directly to the audio file via TagLib while updating SQLite immediately.

### Expected behavior
- Right-click one or more tracks → **Edit tags…** opens a themed tag editor dialog.
- **Single-track mode:** pre-fills all current fields and shows current artwork (with **Choose cover…** and **Remove cover**).
- **Multi-track batch mode:** fields that differ across selected tracks show `<Mixed>` and are left untouched unless explicitly edited; shared fields (like `Album`, `Artist`, `Genre`, `Year`) can be updated across all selected tracks at once.
- On **Save**:
  - Writes tags to disk via TagLib (MP3 ID3v2, FLAC/Ogg Vorbis, M4A/MP4).
  - Updates SQLite metadata immediately and refreshes all views, album/artist cards, header, and MPRIS without losing track IDs, favorites, or playlist membership.
  - If a file is read-only or fails to write, reports a clear error and does not corrupt the file or database.

### Final-version quality bar
- Edits persist across rescans and are readable by external tools (`ffprobe`, VLC, file manager).
- Never deletes or corrupts audio data or unrelated tags (e.g., ReplayGain tags stay intact).
- Safe to edit metadata of the currently playing track without crashing playback.

### How to test & confirm
- **Automated (`ctest`):** Edit tags on a temporary audio file (single and batch `<Mixed>` preservation), reopen with TagLib + rescan `MusicLibrary`, confirm updated fields persist and track ID / favorite flag are preserved.
- **Manual:**
  1. Right-click a track → **Edit tags…**, change Title and Genre, click Save.
  2. Confirm UI updates immediately, restart Rootnote, and verify changes remain (and `ffprobe` shows the new tags).

---

## 8. Lyrics (Embedded & `.lrc`)

### What it does
Displays track lyrics — supporting both synchronized `.lrc` sidecar files (with `[mm:ss.xx]` timestamps that auto-highlight and scroll with playback) and unsynchronized plain/embedded lyrics (`USLT` / `LYRICS` tags via TagLib).

### Expected behavior
- Toggleable **Lyrics** drawer/panel (Menu → **Lyrics** or shortcut `Ctrl+Y`, or button in the player bar), styled to match the active theme.
- Lookup priority for the active track:
  1. Sidecar `.lrc` file next to the audio file (same basename, e.g. `song.lrc`).
  2. Sidecar `.txt` file next to the audio file (`song.txt`), if present.
  3. Embedded lyrics tag (`USLT` for ID3v2, `LYRICS` for Vorbis/FLAC, `©lyr` for MP4).
- **Synced `.lrc` mode:** highlights the active line in `Theme::Highlight`, smoothly scrolls to keep it centered, and clicking a lyric line seeks playback to that timestamp.
- **Unsynced mode:** displays clean scrollable plain text.
- **No lyrics found:** displays a clean, unobtrusive empty state (*"No lyrics found for this track"*).

### Final-version quality bar
- Parses multi-timestamp `.lrc` lines (e.g. `[00:12.50][01:02.50]Chorus`), ignores metadata tags like `[ar:]`/`[ti:]`, and handles UTF-8 cleanly.
- Zero UI lag during playback; updates cleanly on track change and seek.

### How to test & confirm
- **Automated (`ctest`):** Unit-test `.lrc` parser (single timestamps, multi-timestamps, centiseconds/milliseconds, metadata headers, active-line lookup by playback position) and sidecar file discovery.
- **Manual:**
  1. Place a `.lrc` file beside a test track and open the Lyrics panel (`Ctrl+Y`).
  2. Confirm active line highlights and scrolls as the track plays, and clicking a line seeks to that timestamp.

---

## 9. Smart Playlists

### What it does
Creates dynamic, rule-based playlists that automatically stay up to date as your library changes, without manually adding or removing tracks.

### Expected behavior
- Accessible in Library mode sidebar under Playlists (e.g. **+ Smart playlist** or via Menu), clearly distinguished from manual playlists with an icon/badge.
- Rule builder dialog supporting:
  - Match **All** (`AND`) or **Any** (`OR`) rules
  - Fields: `Title`, `Artist`, `Album`, `Genre`, `Year`, `Duration`, `Favorite`, `Recently added (days)`
  - Operators: `contains`, `equals`, `starts with`, `is greater than`, `is less than`, `is true / false`
  - Optional sort order and track limit (e.g., *Top 50*)
- Persisted in SQLite (`smart_playlists` table with JSON rule definition); supports edit and delete from context menu.
- Updates automatically when library rescans, tags are edited, or tracks are favorited/unfavorited.
- Works seamlessly with Play, Shuffle, Queue, and Export `.m3u8`.

### Final-version quality bar
- Rules evaluate cleanly via SQLite/in-memory filter with zero crashes on empty rules or special characters.
- Cannot accidentally drag-reorder a smart playlist (read-only membership, editable rules).

### How to test & confirm
- **Automated (`ctest`):** Create smart playlists with `AND` and `OR` rules, numeric year/duration filters, favorite filter, and limit; verify matching track sets update automatically after toggling a favorite or editing a tag.
- **Manual:**
  1. Create a smart playlist: *Genre contains "Rock" AND Year >= 2000*.
  2. Confirm matching tracks appear automatically; edit another track's genre to "Rock" and confirm it appears immediately.

---

## 10. Customizable Layouts / Presets

### What it does
Provides distinct layout presets (beyond color palettes) so listeners can tailor Rootnote's density and structure to their workflow.

### Expected behavior
- Accessible via Menu → **Layout** with presets persisted in `QSettings`:
  - **Classic** (default balanced layout — current Rootnote look)
  - **Compact Dense** (tighter padding, single-line compact track rows, smaller `88px` artwork for maximum playlist density like classic AIMP)
  - **Spacious** (larger `144px` artwork, airy track rows, larger typography for high-DPI / desktop listening)
  - **Mini Player** (ultra-compact strip with artwork, title, seek, and play/prev/next controls)
- Switching layout updates the window live without interrupting playback and works seamlessly with all color themes and the rounded shell.

### Final-version quality bar
- Every preset remains readable, aligned, and free of clipped text or overlapping controls at minimum window size and maximized size.
- Works cleanly with `Ctrl+P` (collapse) and `Ctrl+L` (Library mode).

### How to test & confirm
- **Automated (`ctest`):** Verify layout preset persistence in `QSettings` and valid enum/fallback handling.
- **Manual:**
  1. Switch through all four layout presets in both Compact and Library mode, and across a dark theme (Copper) and a light theme (Daylight).
  2. Confirm no clipped controls, no interrupted playback, and layout persists after restart.

---

## 11. Audio Conversion

### What it does
Converts selected local audio tracks to another format (`MP3`, `FLAC`, `Ogg Vorbis`, `Opus`, `WAV`, `M4A/AAC`) in the background using `ffmpeg`, preserving metadata tags and album artwork.

### Expected behavior
- Right-click one or more tracks → **Convert…** opens a themed dialog:
  - Target format (`MP3`, `FLAC`, `Opus`, `Ogg Vorbis`, `M4A`, `WAV`)
  - Quality / bitrate preset (e.g. `128k`, `192k`, `320k` / lossless for FLAC/WAV)
  - Destination folder picker (defaults to source folder or user-chosen directory; never overwrites original files without confirmation)
  - Optional *"Add converted files to library"* checkbox
- Runs asynchronously (`QProcess` invoking `ffmpeg`) with live progress (`Converting 2 of 5…`) and a **Cancel** button so playback and UI stay 100% responsive.
- Gracefully detects if `ffmpeg` is missing and shows a clear message explaining how to install it.

### Final-version quality bar
- Preserves tags (`-map_metadata 0`) and embedded cover art where supported by the target container.
- Never blocks the UI thread or interrupts playback.
- Cleanly deletes partial output files if cancelled or if conversion fails.

### How to test & confirm
- **Automated (`ctest`):** Convert a generated test `.wav` to `.flac` and `.mp3` (when `ffmpeg` is present), verify output file exists, is readable by TagLib, and preserves metadata.
- **Manual:**
  1. Select 2 tracks → Right-click → **Convert…** → convert to `FLAC` or `MP3 320k` into `/tmp/converted`.
  2. Confirm progress updates smoothly, playback continues uninterrupted, and converted files play cleanly with tags intact.

---

## 12. Scrobbling (ListenBrainz & Last.fm)

### What it does
Optionally submits listening history ("Now Playing" and completed scrobbles) to **ListenBrainz** (open, token-based) and/or **Last.fm** (API key + session key) over HTTPS using `Qt6::Network`.

### Expected behavior
- **Strictly opt-in (`Off` by default)** — zero network traffic unless the user explicitly enables scrobbling and enters credentials in Menu → **Scrobbling…**.
- Follows standard scrobble rules:
  - Sends *Now Playing* shortly after a track starts.
  - Submits a scrobble once the track has played for **50% of its duration or 4 minutes** (whichever comes first), and only for tracks `>= 30 seconds` long.
  - Each listen is scrobbled at most once (seeking back does not double-scrobble).
- **Offline queue:** if the network is down or the server returns a transient error, pending scrobbles are stored locally in SQLite and retried automatically later.
- Never blocks playback or shows disruptive popups on network errors (reports quietly in the Scrobbling settings status).

### Final-version quality bar
- Completely silent / zero network calls when disabled (honors Rootnote's local-first principle).
- Accurate playback-time accumulation (pausing stops the scrobble timer; seeking doesn't fake elapsed time).
- Credentials stored cleanly in user settings; easy **Test connection** button in the dialog.

### How to test & confirm
- **Automated (`ctest`):** Unit-test scrobble threshold logic (`< 30 s` ignored, `50%` vs `4 min` rule, pause stops accumulation, no double-scrobble), ListenBrainz JSON payload formatting, Last.fm MD5 signature generation, and offline SQLite queue persistence.
- **Manual:**
  1. Confirm zero network requests when disabled.
  2. Enter a ListenBrainz user token, click **Test connection**, play a track past 50%, and verify it appears on ListenBrainz (or inspect offline queue when disconnected).

---

## Recommended Implementation Order

To keep every milestone stable, testable, and cleanly layered:

1. **Milestone A — Core Playback Engine (GStreamer / Dual-Deck):**
   Crossfade (#1), Gapless Playback (#2), ReplayGain (#3), 10-Band Equalizer (#4)
2. **Milestone B — Library & Playlist Power Features:**
   Library Sorting (#5), Playlist Import/Export `.m3u`/`.m3u8` (#6), Tag & Metadata Editing (#7), Smart Playlists (#9)
3. **Milestone C — Listening Experience & Utilities:**
   Lyrics `.lrc`/Embedded (#8), Customizable Layouts (#10), Audio Conversion (#11), Scrobbling (#12)
