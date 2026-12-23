# Rootnote

Rootnote is a local-first, Linux-native music player for Debian-based systems. It is inspired by the speed and power of classic players such as AIMP, while aiming for a clean, customizable, and maintainable desktop experience.

## Project status

The repository currently contains the initial application shell and project foundation. Playback, library scanning, playlists, and metadata services are intentionally separated so they can be added without turning the UI into a monolith.

## Planned capabilities

- Local audio playback through GStreamer
- Artist, album, genre, folder, and search views
- Multiple playlists and queue management
- Tag and album-art reading through TagLib
- ReplayGain, equalizer, crossfade, and gapless playback
- Linux media-key and MPRIS integration
- Customizable compact and library-focused layouts
- Debian packages, with Flatpak support planned later

## Technology

- C++20
- Qt 6 Widgets
- GStreamer 1.0
- TagLib
- SQLite
- CMake

## Build prerequisites

On Debian, Ubuntu, Linux Mint, or Kali, install the development toolchain:

```bash
sudo apt install build-essential cmake qt6-base-dev \
  libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev \
  libtag1-dev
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

- [Product brief](docs/product-brief.md)
- [Design and interaction direction](docs/design-direction.md)
- [Visual system](docs/visual-system.md)
- [Architecture](docs/architecture.md)
- [Development guide](docs/development.md)
- [Packaging](packaging/README.md)

## License

Rootnote is currently an unlicensed prototype. Choose and add a license before publishing or distributing it.
