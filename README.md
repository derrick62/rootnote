# Rootnote

**Your library. Your sound.**

Rootnote is a fast, local-first Linux music player built for Debian-based distributions. It pairs an AIMP-inspired compact playlist player with an expanded library workspace, a dual-deck GStreamer audio engine, a dedicated synced Lyrics companion window, and a unified themed window shell — with zero accounts, subscriptions, or cloud lock-in.

## Highlights (v0.2.0 Beta)

### Audio & playback engine
- **Dual-deck GStreamer 1.0 pipeline:** smooth equal-power **Crossfade** (`Off`, `2–8 s`), **Gapless playback**, **ReplayGain** (`Off` / `Track` / `Album` with clipping prevention), and a real-time **10-band Equalizer** (`Ctrl+E`) with preamp, bypass, 8 built-in presets, and custom presets.
- **Linux audio & Bluetooth reliability:** handles Bluetooth disconnects gracefully (pauses cleanly without crashing) and routes new tracks to the active default audio sink.

### Everyday listening experience
- **Two coordinated modes:** opens in **Compact Player Mode** (`580×440`, bounded `480×340`–`760×680`) and expands to **Library Mode** (`1100×700`, freely resizable/maximizable) via `Ctrl+L` without interrupting playback. Every window remembers its screen-clamped position and size.
- **Unified themed rounded shell:** frameless window with an integrated title bar, far-left Rootnote logo, subtle rounded corners, multiple built-in color palettes, custom accent colors, and 4 layout presets (**Classic**, **Compact Dense**, **Spacious**, **Mini Player**).
- **Dedicated Lyrics companion window (`Ctrl+Y`):** opens neatly beside Rootnote with matching theme & shell, automatically fetches duration-matched synced lyrics from LRCLIB (cached locally as `.lrc` for instant offline playback), highlights and auto-scrolls the active line by default, supports click-to-seek, `-0.5s`/`+0.5s` sync nudging, **Other versions…**, and inline editing.
- **Customizable floating Track Preview Banner:** AIMP-style non-focus-stealing pill on track changes with configurable trigger mode, screen position, style, 4 sizes, duration, opacity, countdown bar, and hover playback controls.
- **Zero-friction controls:** **System tray** icon with playback menu & optional *Minimize to tray on close*, **Sleep timer** (15–60 min with 5-second fade-out, or *After current track*), one-click **Mute (`M`)**, mouse-wheel volume (`±5%`) & seek (`±5 s`), **Search-to-Play** (`/` or `Ctrl+F` → `Enter`), click header artwork/title or `Ctrl+J` to **Jump to playing track**, and **Back to last session** resume.

### Library & power-user tools
- **Auto-watched folders & one-click Refresh (`F5` / `Ctrl+R`):** folders you add are automatically watched for new, moved, or deleted tracks, with a visible Refresh button in both Compact and Library views.
- **Collection browsing & sorting:** All tracks, Artists, Albums (cover grid & detail views), Genres, Folders, Favorites, Recently added, and live sorting (`Title`, `Artist`, `Album`, `Year`, `Duration`, `Added`).
- **Playlists & Smart Playlists:** persistent playlists with drag-reordering, undo (`Ctrl+Z`), `.m3u`/`.m3u8` import & export, and rule-based dynamic **Smart Playlists** (`AND`/`OR`, sort, limit).
- **Tag & cover-art editor:** single-track and multi-track batch TagLib metadata and embedded artwork editing.
- **Audio converter:** asynchronous `MP3`, `FLAC`, `Opus`, `Ogg Vorbis`, `M4A`, and `WAV` conversion via `ffmpeg`.
- **Desktop integration:** MPRIS D-Bus media-key controls, single-instance file-manager launching, and strictly opt-in **ListenBrainz / Last.fm** scrobbling with an offline SQLite retry queue.

## Technology

- **C++17** & **Qt 6** (`Widgets`, `Multimedia`, `Sql`, `Network`, `DBus`, `Test`)
- **GStreamer 1.0** dual-deck audio engine (`equalizer-10bands`, `volume`, `pulsesink`)
- **TagLib** metadata & artwork extraction/editing
- **SQLite** local library & scrobble queue
- **CMake** & Debian `.deb` packaging (`amd64`)
- **`ffmpeg`** (optional runtime dependency for audio conversion)

## Build from source

On Debian, Ubuntu, Linux Mint, or Kali:

```bash
sudo apt install build-essential cmake qt6-base-dev qt6-multimedia-dev \
  libqt6sql6-sqlite libtag1-dev libgstreamer1.0-dev gstreamer1.0-plugins-base \
  gstreamer1.0-plugins-good pkg-config
```

Optional runtime tool for **Convert…**:

```bash
sudo apt install ffmpeg
```

Configure, build, and run tests:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= ctest --test-dir build --output-on-failure
./build/rootnote
```

Build a Debian `.deb` package:

```bash
./packaging/build-deb.sh
sudo apt install --reinstall ./dist/rootnote_0.2.0_amd64.deb
```

## Repository layout

```text
src/
  main.cpp         Entry point, single-instance forwarding, audio backend bootstrap
  library/         SQLite music library, TagLib metadata/tag editing, .lrc/LRCLIB lyrics
  playback/        Dual-deck GStreamer 1.0 engine, crossfade, gapless, ReplayGain, EQ, queue
  platform/        MPRIS D-Bus integration and opt-in ListenBrainz/Last.fm scrobbler
  ui/              Modular MainWindow, LyricsView, TrackBanner, TrackView, Theme, dialogs
tests/             Qt Test core suite (18 automated test cases)
packaging/         Desktop entry, scalable SVG icon, Debian control & build script
docs/              Product, design, visual system, architecture, and user documentation
```

## Documentation

### For users
- [Installation](INSTALL.md)
- [User guide](docs/user-guide.md)
- [Release notes](RELEASE_NOTES.md)

### For contributors & product reference
- [Product brief](docs/product-brief.md)
- [Project direction](docs/project-direction.md)
- [Design and interaction direction](docs/design-direction.md)
- [Visual system](docs/visual-system.md)
- [Architecture](docs/architecture.md)
- [Development guide](docs/development.md)
- [Project history](docs/project-history.md)
- [Packaging](packaging/README.md)
- [Contributing](CONTRIBUTING.md)

## Roadmap

- Formal open-source license selection and publication
- Signed Debian / APT repository and additional architecture builds beyond `amd64`
- Flatpak distribution

## License

Rootnote is currently an unlicensed beta project by Derrick Bwalya. A formal open-source license will be chosen and added before broad public distribution.
