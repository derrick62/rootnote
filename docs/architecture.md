# Rootnote architecture

## Current implementation

Rootnote is a Qt 6 desktop application built from a reusable `rootnote_core` static library and a thin executable entry point.

```text
main.cpp
  └── MainWindow
        ├── TrackView / TrackModel / PlaylistTabs
        ├── MusicLibrary ── SQLite + TagLib + worker scan thread
        ├── PlaybackController ── Qt Multimedia audio output
        └── Mpris ── D-Bus desktop controls
```

`MusicLibrary` owns schema creation/migrations, metadata, album artist/track number, favorites, playlists, ordering, configured music folders, and asynchronous import jobs. `PlaybackController` owns the current track, context, queue, history, shuffle, repeat, volume, seeking, and error handling. `Mpris` adapts playback state to the Linux desktop D-Bus/MPRIS interface. `MainWindow` composes compact mode, expanded library mode, artwork, search, themes, and controls.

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

- `MusicLibrary` owns the SQLite connection, schema creation, folder traversal, and track queries.
- `PlaybackController` owns the Qt Multimedia player boundary. The Linux backend uses the installed multimedia stack.
- `MainWindow` composes the initial presentation: sidebar, track table, queue, and now-playing bar.

Folder expansion and metadata scanning run on a worker thread and report progress. Configured folders are watched and rescanned after a debounce period when changes settle. Metadata extraction uses TagLib, including album artist, track number, and year, and preserves stable track IDs during rescans. Album artwork supports folder images and embedded MP3, FLAC, and M4A covers. Library views filter missing files without deleting their database records.

## Data locations

Application data belongs under Qt's `AppDataLocation`; it must not be written into the project directory. User settings should use `QSettings`. The database schema should be versioned before public releases.
