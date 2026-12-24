# Rootnote design and interaction direction

This document defines the visual and behavioral direction for Rootnote. It is intentionally specific so future implementation work remains aligned.

## Core experience

Rootnote is a compact, playlist-first music player by default, with an expanded library-management mode available when the user wants it. The compact experience is the primary identity and should be inspired by the efficiency, density, responsiveness, and skin-based flexibility of classic players such as AIMP.

Rootnote is not a copy of AIMP. It should learn from the interaction patterns that make AIMP effective while maintaining its own visual language, branding, and implementation.

## Two coordinated modes

### Compact Player Mode

This is the default mode. It should be small enough to keep beside a file manager, browser, terminal, or IDE.

It prioritizes:

- Current playlist
- Current track and album artwork
- Play, pause, previous, and next
- Progress and volume
- Shuffle, repeat, and queue state
- Drag-and-drop track addition and reordering
- Playlist tabs

It should use space efficiently. Large empty regions, oversized headings, and dashboard-style spacing do not belong in this mode.

### Expanded Library Mode

This mode is for collection management and discovery. It may provide:

- Artists, albums, genres, folders, and all-tracks views
- Search and filtering
- Album grids and richer artwork
- Metadata editing
- Playlist management
- Queue inspection
- Recently added and favorites views

Expanded mode changes presentation, not playback behavior. The same current track, queue, volume, shuffle mode, repeat mode, and playback position must remain active in both modes.

## Shared playback model

The playback controller is the central source of truth. UI surfaces must observe it rather than maintaining separate playback state.

```text
Compact UI ───────┐
Library UI ───────┼──> Playback Controller ──> Audio Engine
Playlist UI ──────┘             │
                                ├── Current track
                                ├── Queue
                                ├── Progress
                                ├── Volume
                                ├── Shuffle/repeat
                                └── Playback state
```

Changing playback in one mode must immediately update every other mode.

## File-manager integration

Rootnote should register common audio MIME types and accept file paths on startup. A user double-clicking an audio file should be able to open Rootnote, add the file to the current playlist according to their preference, and begin playback.

The application should support:

```text
rootnote song.mp3
rootnote album-folder/
```

The current launch policy should eventually be configurable:

- Replace the current playlist
- Append to the current playlist
- Append and begin playback

## Drag and drop

Drag and drop is a core interaction, not an enhancement.

- Drop files or folders onto the playlist to add them.
- Drop onto a row to insert before that track.
- Drag rows to reorder the current playlist.
- Drag tracks from the library into a playlist.
- Drag tracks onto a playlist tab to add them there.
- Provide visual feedback for valid drop targets.

## Playback controls

Playback buttons must support the whole UI, not just the visible panel. Every control should operate on shared state.

Required controls:

- Previous
- Play/pause
- Next
- Seek
- Volume
- Shuffle
- Repeat modes
- Queue visibility
- Stop, where appropriate for the compact skin

The current track, artwork, progress, elapsed time, and playback state should be visible without navigating away from the playlist.

The temporary Now playing tab may show a subtle active indicator while music is playing. A resume card may offer the previous listening context without forcing the user to restore it.

## App shell and mode sizing

Rootnote uses a unified frameless themed shell (`10px` rounded corners when unmaximized, `0px` when maximized) with an integrated title bar carrying the Rootnote logo at the far left so window chrome always matches the active color palette.

Window dimensions reinforce the identity of each mode:
- **Compact Mode:** default `580 × 440`, bounded between `480 × 340` and `760 × 680` (not maximizable, preserving its compact player character).
- **Library Mode:** default `1100 × 700`, minimum `880 × 560`, freely resizable and maximizable.

## Skin and layout system

Rootnote should eventually support skins or layout presets. A skin controls presentation, not application behavior.

```text
Rootnote/
├── Compact/
│   ├── Rootnote Compact
│   ├── Rootnote Minimal
│   └── Rootnote Classic
├── Library/
│   ├── Collection
│   ├── Album browser
│   └── Power user
└── Shared/
    ├── colors
    ├── typography
    ├── spacing
    └── playback controls
```

The compact skin receives priority. Expanded library views should inherit the same colors, typography, control language, and playback behavior so Rootnote feels like one product rather than separate applications.

## Visual principles

- Compact by default, expansive when needed.
- High information density without visual noise.
- Album artwork is important but should not displace the playlist.
- Use hierarchy rather than oversized elements.
- Use animation to communicate state, not to decorate constantly.
- Make selection, hover, playing, queued, and unavailable states distinct.
- Keep keyboard and mouse workflows equally capable.
- Maintain a clear dark theme first; add light themes after the layout system is stable.

## Implementation order

1. Establish a shared playback and queue model.
2. Make compact playlist mode the default shell.
3. Add file opening and drag-and-drop.
4. Add playlist tabs and persistent playlists.
5. Add an expanded library mode using the same state model.
6. Add artwork caching and polished artwork presentation.
7. Add skins, themes, and layout persistence.

## Acceptance criteria

- Rootnote opens in a compact, useful state.
- A user can drag files into the playlist and play them immediately.
- A user can double-click an audio file in the file manager to start Rootnote playback.
- A user can switch between compact and expanded views without interrupting playback.
- All playback controls remain synchronized across views.
- The current playlist is visually central in compact mode.
- The expanded library is available without forcing every session into dashboard mode.
