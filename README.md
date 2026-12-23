# Rootnote

Rootnote is a local-first, Linux-native music player for Debian-based systems. It combines an AIMP-inspired compact playlist player with an expanded music-management workspace.

## Project status

The current 0.1.4 implementation includes background scanning, watched music folders, scan progress, persistent playlists, queue playback, queue reordering, undo for playlist/queue edits, album and artist browsing, embedded artwork extraction, theme customization, compact-player collapse, MPRIS desktop controls, file-manager integration, and automated core tests.

## Planned capabilities

- Local audio playback through GStreamer
- Artist, album, genre, folder, and search views
- Multiple playlists and queue management
- Tag and album-art reading through TagLib
- ReplayGain, equalizer, crossfade, and gapless playback
- Linux media-key and MPRIS integration
- Customizable compact and library-focused layouts
- Debian packages, with Flatpak support planned later

## Current experience

Rootnote opens compact and playlist-focused. The playlist can be collapsed so only the player, artwork, transport controls, progress, and volume remain visible. Library mode provides artists, albums, genres, folders, favorites, recent tracks, search, album cards, and album detail views without interrupting playback.

## Technology

- C++17
- Qt 6 Widgets
- Qt Multimedia audio backend
- TagLib
- SQLite
- CMake

## Build prerequisites

On Debian, Ubuntu, Linux Mint, or Kali, install the development toolchain:

```bash
sudo apt install build-essential cmake qt6-base-dev qt6-multimedia-dev \
  libqt6sql6-sqlite libtag1-dev pkg-config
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
