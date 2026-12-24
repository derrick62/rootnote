# Development guide

## Build and run locally

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
./build/rootnote
```

## Running the test suite

`rootnote_tests` (`tests/test_core.cpp`) runs 18 automated tests covering:
- Stable track IDs across rescans and duration extraction
- Queue transitions, repeat, shuffle, and live playback-context edits
- ReplayGain math & peak-clipping prevention
- 10-band Equalizer DSP, clamping, and presets
- Gapless and crossfade transitions (via GStreamer `fakesink` in offscreen mode)
- Library sorting and missing-value ordering
- `.m3u`/`.m3u8` export and import round-trip
- TagLib tag editing persistence across rescans
- Smart playlists CRUD and rule evaluation
- `.lrc` parser, `[offset:...]` nudging, sidecar discovery, and LRCLIB multi-match/instrumental parsing
- `ffmpeg` audio conversion
- Scrobbler rules, ListenBrainz/Last.fm payloads, and offline SQLite queue
- `SeekSlider` mouse-wheel stepping/clamping and vector glyph rendering

Run headless tests (clearing `QT_QPA_PLATFORMTHEME` if your desktop forces a Qt theme):

```bash
QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= ctest --test-dir build --output-on-failure -V
```

## Packaging a Debian `.deb`

```bash
umask 022 && ./packaging/build-deb.sh
sudo apt install --reinstall ./dist/rootnote_0.2.0_amd64.deb
```

`packaging/build-deb.sh` builds a Release binary, stages files via `packaging/debian/control`, registers audio/video MIME associations (`packaging/rootnote.desktop`), installs `packaging/rootnote.svg`, and produces `dist/rootnote_<version>_amd64.deb`.

## Code organization

- `src/main.cpp`: single-instance IPC and `QT_AUDIO_BACKEND=pulseaudio` bootstrap (required to avoid Qt 6.11's PipeWire Bluetooth disconnect segfault).
- `src/library/`: `music_library.*`, `lyrics.*`.
- `src/playback/`: `playback_controller.*` (dual-deck GStreamer 1.0 engine + `applyDeckDevice()` Bluetooth sink routing).
- `src/platform/`: `mpris.*`, `scrobbler.*`.
- `src/ui/`:
  - `main_window.h`, `main_window_internal.h`, and 7 focused `.cpp` modules (`main_window`, `_build`, `_appearance`, `_browse`, `_player`, `_session`, `_actions`)
  - `theme.h` (semantic palettes, custom accent generator, `QPainter` vector glyphs)
  - `track_view.*` (`TrackView`, `TrackModel`, `PlaylistTabs`, `SeekSlider` with wheel support)
  - `lyrics_view.*` (dedicated themed Lyrics companion window)
  - `track_banner.*` (customizable floating Track Preview Banner)
  - Dialogs: `equalizer_dialog.*`, `settings_dialog.*`, `tag_editor_dialog.*`, `smart_playlist_dialog.*`, `convert_dialog.*`, `scrobble_dialog.*`

## Clean rebuild troubleshooting

Qt's MOC generates code for `Q_OBJECT` classes. After modifying headers, if the linker reports an undefined vtable or `staticMetaObject`, perform a clean configure/build in a fresh build directory rather than deleting user data or source files:

```bash
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
```

## Definition of done

A change is complete when it lives in the right architectural layer, compiles cleanly without warnings, has a clear zero-friction UI path, preserves existing user preferences, includes focused unit tests where applicable, passes `ctest`, and updates the relevant docs.
