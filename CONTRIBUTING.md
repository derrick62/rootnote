# Contributing to Rootnote

## Before changing code

Read:

1. [Project direction](docs/project-direction.md)
2. [Design direction](docs/design-direction.md)
3. [Architecture](docs/architecture.md)
4. [Development guide](docs/development.md)

## Build and test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
```

## Where changes belong

- Library persistence, scanning, metadata, and playlists: `src/library/`
- Playback, queue, shuffle, repeat, and audio state: `src/playback/`
- Track presentation and reusable visual components: `src/ui/`
- Application startup and single-instance behavior: `src/main.cpp`
- Product and user-facing behavior: `docs/`
- Desktop integration and icons: `packaging/`

## Change guidelines

- Keep playback state centralized in `PlaybackController`.
- Do not block the UI thread with folder scans or metadata work.
- Preserve stable track IDs during rescans.
- Do not write to user audio files unless an explicit editing feature requests it.
- Add or update tests for library and playback behavior.
- Update documentation when a user-visible behavior or build requirement changes.
- Keep compact mode efficient and preserve the expanded library mode.

## Pull request checklist

- The project builds successfully.
- `ctest` passes.
- User-visible behavior is documented.
- The compact and expanded layouts remain usable.
- No unrelated generated files or user data are committed.
