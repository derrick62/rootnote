# Rootnote 0.1.0 Beta

Rootnote 0.1.0 is the first controlled beta release of Rootnote, a local-first Linux music player inspired by the compact, efficient workflow of classic players such as AIMP.

## Product overview

Rootnote is designed around two coordinated experiences:

- **Compact Player Mode:** a small, playlist-first player for everyday listening.
- **Library Mode:** an expanded workspace for managing and exploring a larger collection.

Both modes share the same playback controller, queue, current track, volume, shuffle, repeat, and playback position. Switching views does not interrupt playback.

## Highlights

- Local-first playback with no account or subscription required
- Compact player with collapsible playlist body
- Expanded library workspace
- Folder and file importing
- Drag-and-drop audio files and folders
- File-manager opening through desktop MIME associations
- Background library scanning
- SQLite-backed music library
- Stable track IDs across rescans
- TagLib metadata extraction
- MP3, FLAC, Ogg, WAV, M4A, and AAC library detection
- Embedded and folder-based album artwork
- Album artwork browser and album detail views
- Persistent playlists and playlist ordering
- Queue management
- Previous/next playback behavior
- Shuffle and repeat modes
- Favorites and recent tracks
- Search and library grouping
- Theme palettes and custom accent colors
- Keyboard shortcuts, including `Ctrl+P` and `Ctrl+L`
- Single-instance file forwarding
- Scalable Rootnote application icon

## Installation

This release includes an amd64 Debian package:

```bash
sudo apt install ./rootnote_0.1.0_amd64.deb
```

Rootnote can then be launched from the desktop application menu or with:

```bash
rootnote
```

The package targets Debian-based systems with Qt 6 and TagLib runtime libraries. It supports the current TagLib 2 runtime package (`libtag2`) and older distributions that provide `libtag1v5`. It is currently built for `amd64`.

## Building from source

```bash
sudo apt install build-essential cmake qt6-base-dev qt6-multimedia-dev \
  libqt6sql6-sqlite libtag1-dev pkg-config

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
```

## Tested release checks

- Release build completed successfully
- Core test suite passed
- Library rescans preserve track IDs
- Metadata duration extraction is tested
- Favorites persist
- Playlist ordering persists
- Queue transitions work
- Shuffle and repeat behavior are tested
- Playback-context edits preserve position

## Known limitations

This is a beta release. The following areas are still developing:

- No formal Debian repository or signed package feed yet
- Package currently targets amd64
- Advanced metadata editing is not included
- MPRIS/media-key integration is not yet complete
- ReplayGain, equalizer processing, and crossfade are not yet complete
- Smart playlists are not yet included
- Streaming services and cloud synchronization are outside the current product scope
- Broader testing across Debian-derived distributions and desktop environments is still needed

## Data and privacy

Rootnote is local-first. It reads local music files and stores its library, settings, and cache in user-specific application-data locations. It does not require an online account for local playback.

## Feedback requested

Beta testers should focus on:

- Startup and file-manager opening
- Dragging files and folders into Rootnote
- Scanning small and large libraries
- Metadata and artwork accuracy
- Compact/player-only behavior
- Playlist and queue workflows
- Theme readability
- Playback stability across MP3, FLAC, Ogg, WAV, M4A, and AAC files
- Behavior on Kali, Debian, Ubuntu, Linux Mint, GNOME, KDE, and XFCE

Please include distribution, desktop environment, audio format, reproduction steps, and relevant terminal output when reporting an issue.

## Rootnote 0.2.0 Beta

Rootnote 0.2.0 is a major milestone release upgrading the audio playback engine, adding power-user library tools, and introducing a unified themed rounded window shell.

### Audio & playback engine

- Upgraded playback to a dual-deck GStreamer 1.0 audio pipeline (`audioconvert`, `audioresample`, `equalizer-10bands`, `volume`, `pulsesink`).
- Added **Crossfade** (`Off`, `2 s`, `4 s`, `6 s`, `8 s`) with an equal-power curve, short-track guard, and live volume/pause/seek handling.
- Added **Gapless playback** for seamless album and continuous-mix transitions.
- Added **ReplayGain** (`Off`, `Track`, `Album`) with TagLib tag extraction (`REPLAYGAIN_*` and Opus `R128_*`), SQLite migration, Album-to-Track fallback, and peak-clipping prevention.
- Added a real-time **10-Band Equalizer** (`Ctrl+E`) with preamp, bypass toggle, 8 built-in presets, and custom preset saving/deletion.
- Fixed the Bluetooth disconnect crash on Linux and ensured new tracks explicitly route to the active default audio sink (e.g., connected Bluetooth devices) instead of falling back to built-in speakers.

### Library & playlists

- Added **Library sorting** (`Default`, `Title`, `Artist`, `Album`, `Year`, `Duration`, `Added`) with ascending/descending toggle while preserving manual playlist order and active playback.
- Added **Playlist import & export** for `.m3u` and `.m3u8` files (including drag-and-drop import, relative/absolute/`file://` paths, and `#EXTINF` metadata).
- Added **Tag & metadata editing** (single-track and multi-track batch editing with `<Mixed>` preservation and embedded cover art support).
- Added **Smart playlists** with `AND`/`OR` rule matching, sorting, limits, and automatic live updates.
- Fixed sidebar playlist **Rename** and **Delete playlist** actions.

### Listening experience & interface

- Added a **unified themed rounded app shell** with an integrated title bar, far-left Rootnote logo, subtle rounded corners, native dragging/resizing, and purpose-driven window size bounds (Compact Mode: default `580×440`, bounded `480×340`–`760×680`; Library Mode: default `1100×700`, minimum `880×560`, unbounded max).
- Added a **customizable floating track preview banner** (AIMP-style, non-focus-stealing themed pill) with configurable trigger mode (`When unfocused` / `Always` / `Off`), screen position (`Top center`, `Top right`, `Top left`, `Bottom center`, `Bottom right`), visual style (`Standard`, `Compact`, `Minimal`), display duration (`2 s`–`10 s`), opacity (`75%`–`100%`), countdown accent bar, hover playback controls, and a live **Preview banner** button in **Settings → Appearance**.
- Added a dedicated **Lyrics companion window** (`Ctrl+Y` or the header Lyrics button) sharing Rootnote's themed rounded frameless shell and far-left logo — opens neatly beside the main window (keeping Compact Mode pure), automatically fetches duration-matched synced lyrics from LRCLIB when none are saved locally (cached as `.lrc` for instant offline playback; configurable in Settings), highlights the active line with a tinted accent pill and auto-scrolls by default, supports click-to-seek and mini playback controls, and provides a `⋯` menu for **Other versions…**, `-0.5s`/`+0.5s` sync offset nudging, and inline local editing.
- Added **System tray icon** with playback controls and optional *Minimize to tray on close* in Settings.
- Added **One-click Mute (`M`)**, mouse-wheel volume (`±5%`) and seek (`±5 s`), **Sleep timer** (15–60 min with smooth 5-second fade-out, or *After current track*), **Search-to-Play** (`Ctrl+F` / `/` → `Enter`), click header artwork/title or `Ctrl+J` to **Jump to playing track**, a centered **First-run empty state**, accent-highlighted favorite heart, and an expanded themed **About Rootnote** dialog with **Copy system info**.
- Added **Customizable layouts** (`Classic`, `Compact Dense`, `Spacious`, `Mini Player`) and a dedicated **Settings** dialog.
- Added asynchronous **Audio conversion** (`MP3`, `FLAC`, `Opus`, `Ogg Vorbis`, `M4A`, `WAV`) via `ffmpeg` with metadata preservation.
- Added strictly opt-in **Scrobbling** for ListenBrainz and Last.fm with an offline SQLite retry queue.

### Verification

- Release build compiles cleanly on Debian/Kali `amd64`.
- Automated core test suite passes (`18/18` tests in `ctest`).
- Built Debian package: `dist/rootnote_0.2.0_amd64.deb`.

## Rootnote 0.1.6 Beta

- Compact mode now keeps the temporary **Now playing** tab visible.
- Persistent playlist tabs remain hidden in compact mode.
- The new-playlist button is available only in Library mode.
- Switching back to compact mode returns to the Now playing session without changing saved playlists.

## Rootnote 0.1.4 Beta

Rootnote 0.1.4 strengthens library management and everyday listening.

### Library and scanning

- Configured music folders are watched for changes.
- Rescanning is delayed until file-copy activity settles.
- Library scans report progress.
- Missing files are filtered from views without being silently deleted from the database.
- Album artist, track number, and year metadata are retained.
- Album ordering follows track numbers where available.

### Browsing and presentation

- Added artist browsing cards and artist detail views.
- Improved album grouping and album detail metadata.
- Added clearer view titles and category labels.
- Improved album and artist grouping for case variations.

### Safety and control

- Playlist edits can be undone with `Ctrl+Z`.
- Queue edits can be undone with `Ctrl+Z`.
- Queue rows can be reordered by dragging.
- The temporary Now playing session can be saved as a named playlist.
- MPRIS and Linux desktop playback controls remain available.

### Verification

- Debug and release targets compile successfully.
- Core tests compile successfully.
- The release package is built for `amd64`.

## Rootnote 0.1.1 Beta

Rootnote 0.1.1 is a focused follow-up release improving Library mode and making its navigation categories more precise.

### Library-mode changes

- **All tracks** now clearly represents every supported audio file in the library.
- **Artists** groups tracks by artist.
- **Albums** groups by album artist and album title rather than by folder, preventing one album from appearing as multiple albums simply because its files are stored in different directories.
- **Genres** groups tracks by genre and labels missing metadata as `Unknown genre`.
- **Folders** groups tracks by their containing folder.
- **Favorites** shows only favorited tracks.
- **Recently added** shows the newest library entries.
- Album cards and album detail views now follow the corrected album identity behavior.
- The user guide now documents the meaning of each Library-mode category.

### Verification

- Release build completed successfully.
- The application and test targets compile successfully.
- The test runner may require `QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=` in headless environments that force a desktop Qt theme.

## License

Rootnote is currently an unlicensed beta project. Add and publish a license before distributing it broadly.
