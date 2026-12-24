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

The test suite (`tests/test_core.cpp`, 17 test cases) covers stable IDs during rescans, duration extraction, favorites, playlist ordering, queue transitions, repeat, shuffle, playback-context edits, ReplayGain math & clipping prevention, 10-band EQ DSP & presets, gapless & crossfade transitions, library sorting, `.m3u`/`.m3u8` round-trip, TagLib tag editing, smart playlists, `.lrc`/LRCLIB lyrics parsing & saving, `ffmpeg` audio conversion, and scrobbler rules & offline queue.

## Current UI modes

- Compact mode (`580×440` default, bounded `480×340`–`760×680`) is the default playlist-first player.
- `Ctrl+P` collapses or restores the playlist/player body.
- `Ctrl+L` toggles the expanded library workspace (`1100×700` default, minimum `880×560`, maximizable).
- `Ctrl+E` opens the 10-band Equalizer; `Ctrl+Y` toggles the Lyrics drawer; `Ctrl+,` opens Settings.
- The themed frameless shell adapts to all built-in palettes and custom accent colors.

## Current packaging

`packaging/build-deb.sh` builds `dist/rootnote_<version>_amd64.deb` using `packaging/debian/control`, registering audio/video MIME associations and installing the scalable Rootnote SVG icon.

## 0.2.0 implementation notes

- `PlaybackController` uses dual GStreamer 1.0 decks (`gstreamer-1.0` + `equalizer-10bands`) and `main.cpp` defaults `QT_AUDIO_BACKEND=pulseaudio` to avoid Qt 6.11's native PipeWire Bluetooth disconnect segfault.
- `MainWindow` is split into `main_window.cpp`, `main_window_build.cpp`, `main_window_appearance.cpp`, `main_window_browse.cpp`, `main_window_player.cpp`, `main_window_session.cpp`, and `main_window_actions.cpp`.
- Dedicated dialogs live in `src/ui/` (`equalizer_dialog`, `tag_editor_dialog`, `smart_playlist_dialog`, `convert_dialog`, `scrobble_dialog`, `settings_dialog`).
