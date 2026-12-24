# Rootnote design and interaction direction

This document describes how Rootnote's modes, companion surfaces, and everyday interactions work together as one product.

## Core philosophy

Rootnote is a **compact, playlist-first music player by default**, with an **expanded Library workspace** and **dedicated companion surfaces** available on demand. Inspired by the speed and directness of classic players like AIMP, it aims for **zero unnecessary friction**: common tasks should just work without hunting through menus or configuration screens.

## Two coordinated modes

### Compact Player Mode (default)
Built to sit effortlessly beside a browser, terminal, IDE, or file manager:
- **Purpose-driven bounds:** `580 × 440` default, bounded between `480 × 340` and `760 × 680` (not maximizable, preserving its compact character).
- Shows the top player header, temporary **Now playing** tab with one-click **Refresh (`F5`)**, searchable track list, first-run empty state when empty, and **Back to last session** resume card at the bottom.
- Collapses cleanly via `Ctrl+P` to a slim player-only strip.

### Expanded Library Mode (`Ctrl+L`)
Built for browsing, organizing, and editing larger collections:
- **Purpose-driven bounds:** `1100 × 700` default, minimum `880 × 560`, freely resizable and maximizable.
- Adds the left sidebar (**Listening**, **All tracks**, **Artists**, **Albums**, **Genres**, **Folders**, **Favorites**, **Recently added**, saved **Playlists**, and dynamic **Smart Playlists**), album/artist cover grid, view sort/refresh/play/shuffle bar, and toggleable **Up next** queue panel (`Ctrl+U`).

### Shared playback model & window memory
Both modes — plus the Lyrics companion window, Track Preview Banner, tray menu, and MPRIS — observe one `PlaybackController`:

```text
Compact Mode ──────┐
Library Mode ──────┤
Lyrics Window ─────┼──> PlaybackController ──> Dual-Deck GStreamer 1.0
Track Banner ──────┤          ├── Current track & position
Tray & MPRIS ──────┘          ├── Queue, shuffle, repeat, EQ, ReplayGain
                              └── Crossfade, gapless, Bluetooth sink routing
```

- Switching modes never interrupts playback.
- **Window position memory:** Compact Mode, Library Mode, Lyrics, Settings, and Equalizer each remember their own screen-clamped position and size independently, so windows stay anchored where you put them instead of drifting across the screen.

## Companion surfaces

### Dedicated Lyrics companion window (`Ctrl+Y`)
- Opens neatly beside Rootnote (and remembers its moved position/size; maximizable for full-screen karaoke).
- **Automatic by default:** opens with local `.lrc`/`.txt`/embedded lyrics, and automatically fetches duration-matched synced lyrics from LRCLIB whenever a track has no lyrics or only plain/unsynced lyrics (saving `.lrc` locally for instant offline playback).
- **Effortless reading & control:** active line highlights in accent color with a tinted pill and auto-scrolls smoothly; click any synced line to seek; includes mini Prev/Play-Pause/Next controls and a `⋯` menu for **Other versions…**, `-0.5s`/`+0.5s` timing nudge, and inline editing.

### Floating Track Preview Banner
- AIMP-style non-focus-stealing themed pill shown on track changes.
- Fully customizable in **Settings → Appearance**: trigger mode (`When unfocused` / `Always` / `Off`), screen corner/center position, style (`Standard` / `Compact` / `Minimal`), 4 sizes (`Small`–`Extra Large`), duration (`2–10 s`), opacity (`75–100%`), countdown accent bar, hover-to-pause with quick Prev/Play-Pause/Next controls, click to focus Rootnote, and a live **Preview banner** button.

## Zero-friction daily workflows

- **Auto-watched folders & Refresh (`F5` / `Ctrl+R`):** every folder added via **Add folder…** or **Scan music folder…** is automatically persisted and watched by `QFileSystemWatcher`; a visible Refresh icon sits in both Compact and Library views.
- **Zero-mouse Search-to-Play:** press `/` or `Ctrl+F`, type to filter, press `Enter` to immediately play the top match and focus the track list.
- **Jump to playing track:** click the header artwork or track title (or press `Ctrl+J`) to uncollapse if needed and scroll directly to the active track.
- **Direct audio controls:** one-click speaker mute (`M`), mouse-wheel over volume (`±5%`) and seek bar (`±5 s`), and **Sleep timer** (`15–60 min` with smooth 5-second fade-out, or *After current track*).
- **System tray & desktop integration:** left-click tray to show/hide, right-click for playback menu, optional *Minimize to system tray on close*, MPRIS media keys, and single-instance file-manager opening.
- **Drag and drop everywhere:** drop audio files, folders, or `.m3u`/`.m3u8` playlists onto the track list; drag rows to reorder playlists or the queue; undo playlist/queue edits with `Ctrl+Z`.
- **Safe session resume:** opening files from a file manager starts a clean temporary **Now playing** session without overwriting saved playlists, while **Back to last session** lets you return to your previous context in one click.
