# Rootnote architecture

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

The current shell intentionally contains interfaces and placeholders. Each subsystem can now grow independently as the MVP is implemented.

## Current implementation map

- `MusicLibrary` owns the SQLite connection, schema creation, folder traversal, and track queries.
- `PlaybackController` owns the Qt Multimedia player boundary. The Linux backend uses the installed multimedia stack.
- `MainWindow` composes the initial presentation: sidebar, track table, queue, and now-playing bar.

As the project grows, move long-running scans to a worker so the UI thread is never blocked. Metadata extraction should be isolated behind a service and should update existing database rows rather than treating filenames as permanent metadata.

## Data locations

Application data belongs under Qt's `AppDataLocation`; it must not be written into the project directory. User settings should use `QSettings`. The database schema should be versioned before public releases.
