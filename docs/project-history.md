# Rootnote project history

## Early iterations (v1–v4)

Rootnote began as a layered Qt 6 / C++ desktop shell for Debian-based Linux distributions, inspired by AIMP's compact playlist-first speed. Early iterations established:
- Reusable `rootnote_core` library, SQLite persistence, recursive async scanning with stable track IDs, TagLib metadata & embedded artwork extraction
- Compact collapsible player (`Ctrl+P`), Library mode (`Ctrl+L`), album cards & detail views, playlists, queue, shuffle/repeat, and theme palettes with custom accent colors

## 0.1.x Beta series

The 0.1.x releases turned the core player into an installable Linux application:
- Debian `amd64` `.deb` packaging with desktop MIME associations and scalable SVG icon
- Debounced `QFileSystemWatcher` folder watching, scan progress feedback, artist & album browsing
- Drag-reordered queue, undo (`Ctrl+Z`), MPRIS D-Bus desktop controls, and **Back to last session** resume
- Linux Bluetooth disconnect stability fix (`QT_AUDIO_BACKEND=pulseaudio`)

## 0.2.0 Beta

Rootnote 0.2.0 elevated the player into a complete, cohesive desktop music product:
- **Dual-deck GStreamer 1.0 audio engine:** equal-power crossfade, gapless playback, ReplayGain with clipping prevention, real-time 10-band Equalizer (`Ctrl+E`) with presets, and explicit default-sink routing so new tracks stay on connected Bluetooth devices.
- **Power-user library tools:** library sorting, `.m3u`/`.m3u8` import & export, single/batch TagLib tag & cover-art editing, dynamic rule-based Smart Playlists, asynchronous `ffmpeg` audio conversion, and strictly opt-in ListenBrainz/Last.fm scrobbling with offline SQLite queue.
- **Unified visual identity & window ergonomics:** frameless themed rounded shell (`10px` radius) with far-left Rootnote logo, 4 layout presets, Settings dialog, purpose-driven Compact & Library size bounds, and screen-clamped window position memory across all modes and companion windows.
- **Companion surfaces:** dedicated themed **Lyrics companion window** (`Ctrl+Y`) with automatic duration-matched LRCLIB synced lyrics, active-line pill highlighting, auto-scroll, click-to-seek, sync nudging, and inline editing; customizable **Floating Track Preview Banner** with hover playback controls.
- **Zero-friction everyday UX:** system tray icon with optional minimize-to-tray, sleep timer with smooth 5-second fade-out, one-click mute (`M`), mouse-wheel volume & seek, zero-mouse search-to-play (`/` / `Ctrl+F` → `Enter`), click-to-jump to playing track (`Ctrl+J`), first-run empty state, auto-watched added folders with visible **Refresh (`F5`)**, expanded About dialog, and 18 automated core tests.
