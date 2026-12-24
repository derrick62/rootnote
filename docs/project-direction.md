# Rootnote project direction

This document is the working agreement for how Rootnote evolves.

## What Rootnote is

Rootnote (**Rootnote Player** — *"Your library. Your sound."*) is a fast, local-first, customizable Linux music player targeting Debian-based distributions (Kali, Debian, Ubuntu, Linux Mint), with Flatpak planned later. It combines the compact efficiency and power-user control inspired by AIMP with a clean, cohesive modern Linux desktop experience.

## Technical and product decisions

- **Stack:** C++17, Qt 6 (`Widgets`, `Multimedia`, `Sql`, `Network`, `DBus`, `Test`), dual-deck GStreamer 1.0, TagLib, SQLite, CMake, and optional `ffmpeg` for audio conversion.
- **Local files first:** the user's folders and tags are the source of truth; cached `.lrc` lyrics, SQLite metadata, and `QSettings` stay in standard user data directories.
- **Cohesive multi-window UX:** Compact Mode, Library Mode, the Lyrics companion window, the floating Track Preview Banner, and dialogs all share Rootnote's themed frameless/palette system and remember their screen-clamped positions so windows stay predictable across sessions.
- **Zero-friction defaults:** synced lyrics auto-fetch and auto-scroll by default, added music folders are auto-watched by default, Bluetooth disconnects pause cleanly without crashing, and keyboard/mouse shortcuts work everywhere.

## Feature classification filter

Every new feature or change should fit cleanly into one of four buckets:

1. **Core playback & audio quality** (engine reliability, DSP, output routing, queue/session accuracy).
2. **Library & power-user workflows** (scanning, smart playlists, tags, conversion, import/export).
3. **Everyday UX & visual polish** (zero-friction controls, companion surfaces, theming, window behavior).
4. **Packaging, desktop integration, & documentation** (`.deb`, Flatpak, MPRIS, tray, tests, docs).

Streaming catalogs, accounts, cloud sync, and unrelated utilities remain out of scope.

## Current stage (v0.2.0 Beta)

The core foundation, dual-deck GStreamer audio engine, power-user library tools, dedicated Lyrics companion window, customizable Track Preview Banner, and daily-use UX polish are complete and covered by 18 automated tests. Current focus is stability, real-world desktop polish, and preparing for broader distribution (license selection, signed APT repo, Flatpak).

## Working style

Keep modules focused and readable (`MainWindow` split by concern, UI separated from `MusicLibrary` and `PlaybackController`), add unit tests for non-trivial behavior, keep documentation in sync with the actual product, and favor dependable, frictionless behavior over feature bloat.
