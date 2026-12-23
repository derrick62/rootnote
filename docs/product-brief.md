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

The current product has moved beyond the initial MVP foundation. It supports compact and expanded presentation, persistent playlists, queue playback, favorites, library grouping, album browsing, embedded artwork, drag-and-drop import, file-manager launching, theme selection, custom accents, and core behavior tests.

Advanced tag editing, smart playlists, MPRIS, ReplayGain, equalizer processing, crossfade, and Flatpak distribution remain future work unless explicitly added in a later implementation version.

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
