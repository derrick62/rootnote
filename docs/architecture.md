# Rootnote architecture

## Current implementation

Rootnote is a Qt 6 desktop application built from a reusable `rootnote_core` static library and a thin executable entry point.

```text
main.cpp
  └── MainWindow (main_window*.cpp)
        ├── TrackView / TrackModel / PlaylistTabs
        ├── Dialogs (Equalizer, TagEditor, SmartPlaylist, Convert, Scrobble, Settings)
        ├── MusicLibrary + Lyrics ── SQLite + TagLib + worker scan thread
        ├── PlaybackController ── Dual-deck GStreamer 1.0 + QMediaDevices monitor
        ├── Mpris ── D-Bus desktop controls
        └── Scrobbler ── Opt-in ListenBrainz / Last.fm + SQLite offline queue
```

`MusicLibrary` owns schema creation/migrations (tracks with ReplayGain tags, playlists, smart playlists), metadata & TagLib tag writing, `.m3u`/`.m3u8` parsing/export, sorting, favorites, and asynchronous import jobs. `PlaybackController` owns dual GStreamer 1.0 audio decks (`playbin` + `audioconvert ! audioresample ! equalizer-10bands ! volume ! pulsesink`) for equal-power crossfade, gapless playback (`about-to-finish`), ReplayGain, live 10-band EQ, queue, history, shuffle, repeat, and Bluetooth disconnect pause handling. `Mpris` adapts playback state to D-Bus/MPRIS, and `Scrobbler` handles strictly opt-in listening submissions with an offline SQLite queue. `MainWindow` is split into focused modules (`build`, `appearance`, `browse`, `player`, `session`, `actions`) composing the themed rounded shell, compact mode, expanded library workspace, lyrics drawer, and dialogs.

The current 0.1.4 UI also maintains a debounced folder watcher, scan-progress feedback, artist/album card views, and reversible playlist/queue edits.

The UI stores a lightweight resume snapshot in `QSettings`: context key, track IDs, queue IDs, current track, and position. Restoring that snapshot is explicit through the Back to last session card so starting a fresh session remains effortless.

Rootnote uses a layered structure:

```text
UI (Qt widgets)
  ↓ commands and state
Application services
  ├── Playback controller → GStreamer
  ├── Music library       → SQLite
  └── Metadata service    → TagLib
```

## Rules

- UI classes display state and dispatch user intent; they do not scan folders or own playback logic.
- Domain types should not depend on Qt widgets.
- Playback emits state changes rather than requiring the UI to poll.
- Library writes should be transactional and resilient to interrupted scans.
- External integrations such as MPRIS should sit behind their own adapter.

The current implementation is beyond the initial shell: the core library and playback services are covered by automated tests, while UI behavior remains intentionally composed in `MainWindow`, `TrackView`, and the theme helpers.

## Current implementation map

- `MusicLibrary` owns the SQLite connection, schema migrations, folder traversal, track queries, TagLib read/write, `.m3u`/`.m3u8` import/export, and smart playlist evaluation.
- `Lyrics` handles `.lrc` parsing, active-line lookup, sidecar/cache/TagLib loading, and LRCLIB response parsing/saving.
- `PlaybackController` owns the dual-deck GStreamer 1.0 audio engine and `QMediaDevices` output-loss monitoring.
- `MainWindow` (split across `src/ui/main_window*.cpp`) composes the themed frameless shell, compact/library sizing bounds, sidebar, track table, queue, lyrics drawer, and settings/tool dialogs.

Folder expansion and metadata scanning run on a worker thread and report progress. Configured folders are watched and rescanned after a debounce period when changes settle. Metadata extraction uses TagLib, including album artist, track number, and year, and preserves stable track IDs during rescans. Album artwork supports folder images and embedded MP3, FLAC, and M4A covers. Library views filter missing files without deleting their database records.

## Data locations

Application data belongs under Qt's `AppDataLocation`; it must not be written into the project directory. User settings should use `QSettings`. The database schema should be versioned before public releases.
