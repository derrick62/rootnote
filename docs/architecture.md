# Rootnote architecture

## Current implementation

Rootnote is a Qt 6 desktop application built from a reusable `rootnote_core` static library and a thin executable entry point.

```text
main.cpp
  └── MainWindow
        ├── TrackView / TrackModel / PlaylistTabs
        ├── MusicLibrary ── SQLite + TagLib + worker scan thread
        └── PlaybackController ── Qt Multimedia audio output
```

`MusicLibrary` owns schema creation/migrations, metadata, favorites, playlists, ordering, and asynchronous import jobs. `PlaybackController` owns the current track, context, queue, history, shuffle, repeat, volume, seeking, and error handling. `MainWindow` composes compact mode, expanded library mode, artwork, search, themes, and controls.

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

Folder expansion and metadata scanning run on a worker thread. Metadata extraction uses TagLib and preserves stable track IDs during rescans. Album artwork supports folder images and embedded MP3, FLAC, and M4A covers.

## Data locations

Application data belongs under Qt's `AppDataLocation`; it must not be written into the project directory. User settings should use `QSettings`. The database schema should be versioned before public releases.
