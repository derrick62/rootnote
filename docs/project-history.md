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

## Current state

The current project is the v4 implementation plus the polished Rootnote application icon and the accumulated project documentation. The compact player remains the product identity; the library workspace is the richer management mode.
