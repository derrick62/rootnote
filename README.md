# Rootnote

Rootnote is a local-first, Linux-native music player for Debian-based systems. It combines an AIMP-inspired compact playlist player with an expanded music-management workspace.

## Project status

The current **0.2.0** implementation includes a dual-deck GStreamer 1.0 audio engine (with equal-power crossfade, gapless playback, ReplayGain, and a live 10-band equalizer), background folder scanning & watching, library sorting, smart playlists, `.m3u`/`.m3u8` import & export, TagLib metadata & cover-art editing, synchronized `.lrc`/embedded/LRCLIB lyrics with auto-scroll, customizable layouts & themed rounded window shell, asynchronous `ffmpeg` audio conversion, opt-in ListenBrainz/Last.fm scrobbling, MPRIS desktop controls, file-manager integration, and 17 automated core tests.

## Future roadmap

- Formal open-source license selection and publication
- Signed Debian / APT repository and broader architecture packages (beyond `amd64`)
- Flatpak distribution

## Current experience

Rootnote opens compact and playlist-focused. The playlist can be collapsed so only the player, artwork, transport controls, progress, and volume remain visible. Library mode provides artists, albums, genres, folders, favorites, recent tracks, search, album cards, and album detail views without interrupting playback.

## Technology

- C++17
- Qt 6 Widgets & Network & D-Bus
- GStreamer 1.0 dual-deck audio engine
- TagLib
- SQLite
- CMake
- `ffmpeg` (optional, for audio conversion)

## Build prerequisites

On Debian, Ubuntu, Linux Mint, or Kali, install the development toolchain:

```bash
sudo apt install build-essential cmake qt6-base-dev qt6-multimedia-dev \
  libqt6sql6-sqlite libtag1-dev libgstreamer1.0-dev gstreamer1.0-plugins-base \
  gstreamer1.0-plugins-good pkg-config
```

Optional runtime tool for **Convert…**:

```bash
sudo apt install ffmpeg
```

Then configure and build:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
```

Run it with:

```bash
./build/rootnote
```

## Repository layout

```text
src/
  app/        Application bootstrap and main window
  domain/     Core value types and business concepts
  library/    Music-library persistence and scanning
  playback/   Audio-engine boundary
  ui/         Qt widgets and presentation code
packaging/    Desktop entry and Debian packaging notes
docs/         Product and architecture documentation
```

## Design principles

1. Local files remain the primary source of truth.
2. Playback logic must not be coupled to individual widgets.
3. User data and settings must be portable and easy to back up.
4. Features should remain usable with keyboard and media keys.
5. The application should be fast on older Linux hardware.

## Documentation

### For users

- [Installation](INSTALL.md)
- [User guide](docs/user-guide.md)

### For contributors

- [Contributing](CONTRIBUTING.md)
- [Development guide](docs/development.md)
- [Architecture](docs/architecture.md)

### Product reference

- [Product brief](docs/product-brief.md)
- [Design and interaction direction](docs/design-direction.md)
- [Visual system](docs/visual-system.md)
- [Project history](docs/project-history.md)
- [Architecture](docs/architecture.md)
- [Development guide](docs/development.md)
- [Packaging](packaging/README.md)

## License

Rootnote is currently an unlicensed prototype. Choose and add a license before publishing or distributing it.
