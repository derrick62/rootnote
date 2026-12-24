# Rootnote product brief

## Vision

Rootnote is a fast, local-first music player for Linux users who want the control of a classic desktop player with the polish of a modern application.

## Audience

- Music collectors with local libraries
- Linux power users
- People who value keyboard control and customization
- Listeners who want advanced playback without a streaming subscription

## Product principles

- **Local first:** files, metadata, playlists, and settings belong to the user.
- **Power without clutter:** advanced features are discoverable but do not overwhelm the default view.
- **Fast by default:** startup, search, and playback should feel immediate.
- **Customizable:** compact and expanded layouts should both be first-class experiences.
- **Linux-native:** integrate with media keys, MPRIS, desktop themes, and Debian packaging.

## MVP success criteria

Someone can install Rootnote, select a music directory, find an album quickly, start playback, create a playlist, and control playback from their keyboard without reading documentation.

## Current product scope

As of **0.2.0**, Rootnote has completed its Phase 1, Phase 2, and core Phase 3 goals: dual-deck GStreamer playback (crossfade, gapless, ReplayGain, 10-band equalizer), compact and expanded presentation with purpose-driven window bounds and a unified themed rounded shell, persistent & smart playlists, `.m3u`/`.m3u8` import/export, sorting, TagLib metadata & cover-art editing, synced `.lrc`/embedded/LRCLIB lyrics, `ffmpeg` audio conversion, opt-in ListenBrainz/Last.fm scrobbling, MPRIS desktop controls, and 17 automated core tests.

Formal license publication, a signed APT repository, non-`amd64` builds, and Flatpak distribution remain future work.

## Product boundary

Rootnote is a local-first desktop player. Streaming services, accounts, cloud synchronization, mobile clients, and social features are outside the first release. They must not complicate the core local-library experience.

## Experience direction

Rootnote takes inspiration from AIMP's compactness, speed, playlist control, and power-user features. It should also borrow the best modern conventions from polished library players: clear hierarchy, fast search, useful album artwork, strong keyboard support, and a refined dark theme. Inspiration must not copy another product's branding, assets, or exact visual design.

## Primary layout

- Left sidebar: Library, All tracks, Artists, Albums, Genres, Favorites, and Playlists.
- Center workspace: the active library view with sortable, searchable track rows.
- Right panel: the current queue, with reorder and remove actions planned.
- Bottom player bar: artwork/title, transport controls, seek position, volume, and playback status.

The compact player view and expanded library view are both first-class goals. Customization should be introduced after the core layout is stable.

## Feature phases

### Phase 1 — playable foundation

SQLite library, folder scanning, basic metadata, local playback, track table, queue, and persistent settings.

### Phase 2 — music-player quality

Accurate metadata and embedded artwork, playlists, search/filtering, sorting, next/previous behavior, gapless playback, ReplayGain, crossfade, and keyboard/media-key controls.

### Phase 3 — power-user polish

Tag editing, audio conversion, customizable layouts, themes, smart playlists, lyrics, scrobbling, MPRIS controls, and robust import/export.

## Acceptance criteria

- A clean install starts without requiring a terminal.
- Scanning a folder is recursive, repeatable, and does not duplicate tracks.
- A track remains playable after restarting the application.
- The UI remains responsive during scanning.
- Library data is stored in the user's application-data directory, not in the source tree.
- Every new feature updates the relevant documentation and preserves the local-first boundary.
