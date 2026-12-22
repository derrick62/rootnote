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
