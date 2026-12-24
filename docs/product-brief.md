# Rootnote product brief

## Vision

Rootnote is a fast, local-first music player for Linux users who want the speed and control of a classic desktop player with the cohesion and polish of a modern native application.

## Audience

- Music collectors with local libraries who want instant access to their files
- Linux desktop users who appreciate native performance, keyboard control, and clean theming
- Listeners who want serious playback features (equalizer, crossfade, gapless, ReplayGain, synced lyrics) without accounts, telemetry, or streaming subscriptions

## Product principles

- **Local first:** music files, metadata, playlists, cached lyrics, and settings live on the user's machine.
- **Zero unnecessary friction:** everyday things — opening a file, auto-watching added music folders, fetching & highlighting synced lyrics, resuming a previous session, or muting with a single key — should just work without configuration.
- **Power without clutter:** advanced tools (10-band EQ, smart playlists, batch tag editor, audio converter, scrobbler, banner customization) stay cleanly tucked away until needed.
- **Cohesive across every surface:** Compact Mode, Library Mode, the Lyrics companion window, the floating Track Preview Banner, and every dialog share one themed visual language and remember their window placement.
- **Linux-native:** integrates with MPRIS media keys, system tray, PipeWire/PulseAudio Bluetooth devices, desktop file associations, and Debian packaging.

## Product boundary

Rootnote is a local-first desktop player. Streaming catalogs, user accounts, cloud library synchronization, and social feeds are out of scope. Network access is used strictly for optional or transparent helper features that enhance local files (LRCLIB synced lyrics cached locally as `.lrc`, and strictly opt-in ListenBrainz/Last.fm scrobbling).

## Current product scope (v0.2.0 Beta)

Rootnote has completed its foundation, playback-quality, and power-user polish milestones:

- **Audio core:** dual-deck GStreamer 1.0 engine with equal-power crossfade, gapless playback, ReplayGain (with clipping prevention), live 10-band Equalizer with presets, and resilient Linux/Bluetooth audio routing.
- **Two coordinated modes:** playlist-first **Compact Mode** (`580×440`, bounded `480×340`–`760×680`) and expandable **Library Mode** (`1100×700`, freely resizable/maximizable) sharing live playback state, unified frameless themed rounded shell, 4 layout presets, and per-mode window position memory.
- **Companion surfaces:** dedicated themed **Lyrics companion window** (automatic duration-matched LRCLIB synced lyrics, active-line highlighting & auto-scroll, click-to-seek, offset nudging, inline editing) and customizable **Floating Track Preview Banner** (AIMP-style non-focus-stealing pill with hover controls).
- **Library & playlists:** auto-watched music folders with visible **Refresh (`F5`)**, recursive SQLite scanning, sorting, album/artist cover browsing, persistent playlists, rule-based **Smart Playlists**, `.m3u`/`.m3u8` import/export, TagLib single/batch tag & artwork editing, and asynchronous `ffmpeg` audio conversion.
- **Daily-use polish:** system tray icon with optional minimize-to-tray, sleep timer with smooth 5-second fade-out, one-click mute (`M`), mouse-wheel volume & seek, zero-mouse search-to-play (`/` / `Ctrl+F` → `Enter`), click-to-jump to playing track (`Ctrl+J`), **Back to last session** resume, MPRIS controls, opt-in scrobbling, and 18 automated core tests.

### Remaining future milestones
- Formal open-source license publication
- Signed APT repository and non-`amd64` builds
- Flatpak distribution

## Actual primary layout

- **Unified title bar:** far-left Rootnote logo, window title, and themed window controls (`Lyrics`, `Library mode`, `Collapse`, `Menu`, minimize/maximize/close).
- **Top player header:** square album artwork (click to jump to playing track), elided track title & artist/album, accent-highlighted favorite heart (`♥`), seek bar with elapsed/total time, transport controls (Shuffle, Previous, Play/Pause, Next, Repeat), speaker mute button, and volume slider.
- **Center workspace:**
  - In **Compact Mode**: temporary **Now playing** tab bar with one-click Refresh (`F5`), searchable track list, first-run empty state when library is empty, and **Back to last session** resume card at the bottom.
  - In **Library Mode**: left category & playlist/smart-playlist sidebar, optional group column, view header with Sort/Refresh/Play/Shuffle, album/artist cover grid or track list, and toggleable **Up next** queue panel.
- **Companion windows:** independent, theme-matched **Lyrics** window (`Ctrl+Y`) and floating **Track Preview Banner**.

## Acceptance criteria

- A clean install launches from the desktop menu without requiring a terminal.
- Adding a music folder automatically watches it for future additions, renames, or removals, and a visible Refresh (`F5`) action is always one click away.
- Tracks remain playable and resume reliably across restarts; switching modes never interrupts playback.
- Opening Lyrics automatically loads or fetches synced lyrics and highlights the active line with no manual setup.
- Library data, settings, and cached lyrics live in user application-data directories, never in the source tree.
- Every release passes the automated core test suite and builds cleanly as an `amd64` `.deb` package.
