# Development guide

## Local workflow

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
./build/rootnote
```

Keep public headers beside their implementation files. Prefer small classes with one responsibility and use Qt signals for observable state changes.

## Suggested implementation order

1. Add a `Track` domain type and a library database schema.
2. Implement folder scanning and metadata extraction.
3. Connect the playback controller to GStreamer.
4. Add a real queue and playlist model.
5. Add settings persistence and a folder-picker flow.
6. Add MPRIS and media-key integration.

## Code quality

Build with warnings enabled. Before merging a feature, update the relevant documentation and add a focused test where the behavior is not obvious from the code.

## Clean rebuild troubleshooting

Qt's Meta-Object Compiler generates code for classes containing `Q_OBJECT`. After changing a Qt header, use a clean build if the linker reports an undefined vtable or `staticMetaObject`:

```bash
rm -rf /tmp/rootnote-build
cmake -S . -B /tmp/rootnote-build -DCMAKE_BUILD_TYPE=Debug
cmake --build /tmp/rootnote-build -j"$(nproc)"
```

Do not delete the source tree or the project's user data while troubleshooting. If multimedia or SQLite components are missing, install `qt6-multimedia-dev` and `libqt6sql6-sqlite`.

## Definition of done

A feature is complete when its code is separated into the correct layer, builds with warnings enabled, has a usable UI path, handles the obvious failure case, and has its behavior recorded in the product or development documentation.

## Current build and test workflow

The project builds a reusable core library, the Rootnote executable, and the Qt core test executable:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
```

If the desktop environment forces a Qt platform theme during headless testing, run tests with the theme override cleared:

```bash
QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= ctest --test-dir build --output-on-failure
```

The test suite covers stable IDs during rescans, duration extraction, favorites, playlist ordering, queue transitions, repeat, shuffle, and playback-context edits.

## Current UI modes

- Compact mode is the default playlist-first player.
- `Ctrl+P` collapses or restores the playlist/player body.
- `Ctrl+L` toggles the expanded library workspace.
- The theme menu supports built-in palettes and a custom accent color.
- Albums can be browsed as artwork cards and opened into an album track view.

## Current packaging

The desktop entry registers common audio MIME types, supports file arguments, and installs the scalable Rootnote SVG icon. A future release should add a Debian control directory or CPack configuration and document runtime dependencies separately from development dependencies.

## 0.1.4 implementation notes

The current library layer watches configured folders, debounces change events, emits scan progress, preserves missing database rows, and stores album artist, track number, and year metadata. The UI adds artist cards, album/artist detail views, drag-reordered queues, and a small undo stack for playlist and queue edits. MPRIS is implemented in `src/platform/` through Qt D-Bus.
