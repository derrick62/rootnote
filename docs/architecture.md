# Rootnote architecture

## Overview

Rootnote is a Qt 6 / C++17 desktop application structured as a reusable static library (`rootnote_core`) shared by the `rootnote` executable and the `rootnote_tests` suite.

```text
src/main.cpp  (single-instance IPC, QT_AUDIO_BACKEND=pulseaudio bootstrap)
  └── MainWindow (src/ui/main_window*.cpp)
        ├── TrackView / TrackModel / PlaylistTabs / SeekSlider
        ├── Companion windows: LyricsView, TrackBanner, QSystemTrayIcon
        ├── Dialogs: EqualizerDialog, TagEditorDialog, SmartPlaylistDialog,
        │            ConvertDialog, ScrobbleDialog, SettingsDialog, About
        ├── Theme (semantic tokens, multi-palette + custom accent, QPainter glyphs)
        ├── MusicLibrary + Lyrics ── SQLite + TagLib + worker scan thread
        ├── PlaybackController    ── Dual-deck GStreamer 1.0 + QMediaDevices monitor
        ├── Mpris                 ── D-Bus desktop media controls
        └── Scrobbler             ── Opt-in ListenBrainz / Last.fm + SQLite offline queue
```

## Core layers

### 1. Library & metadata (`src/library/`)
- **`MusicLibrary` (`music_library.*`):** owns the SQLite database and schema migrations (tracks with ReplayGain fields, playlists, smart playlists), recursive background folder scanning on a worker thread with progress signals, stable track IDs across rescans, TagLib metadata & embedded cover-art extraction/writing, `.m3u`/`.m3u8` import/export, sorting, favorites, and smart-playlist rule evaluation. Missing files are filtered from views without deleting their database rows.
- **`Lyrics` (`lyrics.*`):** parses `.lrc` timestamps and `[offset:...]` tags, computes active lines for any playback timestamp, discovers local lyrics with synced priority (sidecar `.lrc` → cached `.lrc` → sidecar `.txt` → cached `.txt` → embedded TagLib `USLT`/`©lyr`/`LYRICS`), parses LRCLIB JSON responses, and saves sidecar `.lrc`/`.txt` files (falling back to app-data cache when a music directory is read-only).

### 2. Audio engine (`src/playback/`)
- **`PlaybackController` (`playback_controller.*`):** owns two GStreamer 1.0 `playbin` decks wired to `audioconvert ! audioresample ! equalizer-10bands ! volume ! pulsesink` (using `fakesink sync=TRUE` under `QT_QPA_PLATFORM=offscreen` for deterministic headless tests).
- Implements equal-power crossfade, gapless transitions (`about-to-finish`), ReplayGain gain & peak-clipping math, live 10-band EQ + preamp + bypass, queue, history, shuffle, repeat, and `QMediaDevices` monitoring.
- **Linux/Bluetooth resilience:** `main.cpp` defaults `QT_AUDIO_BACKEND=pulseaudio` to avoid Qt 6.11's PipeWire disconnect crash; `PlaybackController` pauses cleanly on output loss and applies the active default sink explicitly via `applyDeckDevice()` so new tracks route to connected Bluetooth devices rather than falling back to speakers.

### 3. Platform integrations (`src/platform/`)
- **`Mpris` (`mpris.*`):** adapts `PlaybackController` state and metadata to Linux D-Bus/MPRIS2 for hardware media keys and desktop applets.
- **`Scrobbler` (`scrobbler.*`):** strictly opt-in (`Off` by default) ListenBrainz and Last.fm client with threshold checks (`>= 30 s` and `>= min(50%, 240 s)`) and a persistent SQLite offline retry queue.

### 4. Presentation (`src/ui/`)
- **`MainWindow`** is split by concern across 7 focused files:
  - `main_window.cpp`: lifecycle, watcher/timer wiring, library & playback signal routing
  - `main_window_build.cpp`: frameless shell, header, transport, sidebar, track/album views, menus, shortcuts
  - `main_window_appearance.cpp`: themes, layout presets, Compact/Library bounds, screen-clamped window geometry memory (`clampRectToScreen()`), frameless drag/resize
  - `main_window_browse.cpp`: views, sorting, album cover loading, search-to-play, empty state
  - `main_window_player.cpp`: header/artwork sync, mute, jump-to-track, sleep timer fade-out, automatic LRCLIB synced lyrics fetch/upgrade, Track Preview Banner, system tray
  - `main_window_session.cpp`: session persistence, **Back to last session** snapshot, close-to-tray handling
  - `main_window_actions.cpp`: folder watching (`chooseFolder()` persists & watches new folders), rescan (`F5`), playlists, smart playlists, `.m3u` import/export, tag editor, converter, About & shortcuts
- **Companion windows & dialogs:** `LyricsView` (independent frameless themed window), `TrackBanner` (non-focus-stealing floating pill), `EqualizerDialog`, `SettingsDialog`, `TagEditorDialog`, `SmartPlaylistDialog`, `ConvertDialog`, `ScrobbleDialog`.

## Architectural rules

- UI classes render state and dispatch user intent; they do not scan directories or own audio pipelines.
- Domain models (`Track`, `SmartPlaylist`, `LyricsData`) do not depend on Qt Widgets.
- `PlaybackController` emits signals on state changes rather than requiring UI polling.
- Application data (`library.db`, `scrobble.db`, cached lyrics) lives under Qt's `AppDataLocation`, and user preferences/window geometries live in `QSettings` — never in the project source tree.
