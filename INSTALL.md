# Installing Rootnote

## Current status

Rootnote `0.2.0` is available as an `amd64` Debian package (`dist/rootnote_0.2.0_amd64.deb`) or built from source. The desktop entry and scalable icon are included.

## Install Debian package (`amd64`)

```bash
sudo apt install ./rootnote_0.2.0_amd64.deb
```

## Build dependencies

On Debian, Ubuntu, Linux Mint, or Kali:

```bash
sudo apt update
sudo apt install build-essential cmake qt6-base-dev qt6-multimedia-dev \
  libqt6sql6-sqlite libtag1-dev libgstreamer1.0-dev gstreamer1.0-plugins-base \
  gstreamer1.0-plugins-good pkg-config
```

Optional runtime tool for audio conversion:

```bash
sudo apt install ffmpeg
```

## Build

```bash
git clone <repository-url>
cd rootnote
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

## Run without installing

```bash
./build/rootnote
```

## Install to a local prefix

```bash
cmake --install build --prefix "$HOME/.local"
```

Ensure `$HOME/.local/bin` is on your `PATH`. The desktop entry is installed under the local applications directory and the Rootnote SVG under the scalable application-icon directory.

## Run tests

```bash
ctest --test-dir build --output-on-failure
```

## Runtime data

Rootnote stores its database, settings, and cache in the user-specific Qt application-data/settings/cache locations. Removing the build directory does not remove the music library database.
