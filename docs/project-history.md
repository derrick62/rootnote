# Rootnote project history

## Foundation

Rootnote began as a documented Qt desktop shell with separate application, UI, library, and playback layers. The original goal was a fast, customizable music player for Kali and other Debian-based distributions.

## Product direction

The project then focused on the experience that makes AIMP compelling: compact presentation, playlist-first interaction, fast playback, file-manager launching, drag-and-drop, artwork, and skins. The expanded library dashboard was retained as an optional mode rather than the default experience.

## v1

The first supplied implementation established the application shell, CMake project, Qt UI, library boundary, playback boundary, packaging entry, and documentation.

## v2

The second implementation introduced a reusable `rootnote_core` library, asynchronous scanning, stable track IDs, database migrations, favorites, persistent playlists, queue behavior, shuffle/repeat, playback history, error handling, single-instance launching, and automated tests.

## v3

The third implementation added compact-player collapse, `Ctrl+P`, persistent collapsed state, a theme picker, palette swatches, and custom accent colors.

## v4

The fourth implementation added embedded artwork extraction for MP3, FLAC, and M4A, album cards, album detail views, play/shuffle album actions, improved library grouping, album counts, responsive cover loading, and a Library-mode toggle.

## 0.1.x Beta series

The 0.1.x beta releases introduced Debian `.deb` packaging, live folder watching with debounced rescans, artist and album card views, drag-reordered queues, undo (`Ctrl+Z`), MPRIS D-Bus controls, session resume (*Back to last session*), and Linux Bluetooth disconnect stability.

## 0.2.0 Beta

Rootnote 0.2.0 upgraded the audio core to a dual-deck GStreamer 1.0 engine (equal-power crossfade, gapless playback, ReplayGain, and a live 10-band equalizer), added library sorting, `.m3u`/`.m3u8` import/export, TagLib tag & cover editing, smart playlists, synced `.lrc`/LRCLIB lyrics with auto-scroll, customizable layouts, a dedicated Settings dialog, `ffmpeg` audio conversion, opt-in ListenBrainz/Last.fm scrobbling, and a unified themed rounded shell with purpose-driven Compact and Library window bounds.

## Current state

The current project is the 0.2.0 beta release with a modular `MainWindow` architecture, 17 automated core tests, and Debian `amd64` packaging. Compact mode remains the focused playlist-first identity; Library mode is the expanded collection workspace.
