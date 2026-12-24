# Rootnote visual system

## Aesthetic direction

Rootnote uses a cohesive, audio-workstation visual language: dense enough for everyday power use, calm enough for long listening sessions, and unified from edge to edge so the window chrome, player controls, playlist, companion windows, and dialogs feel like a single crafted instrument.

## Unified frameless shell

- **Integrated title bar:** Rootnote renders its own themed title bar (`32px`) with the scalable Rootnote SVG logo pinned at the far left, window title, and subtle vector window controls (`Minimize`, `Maximize/Restore`, `Close`), supporting native window dragging and edge resizing.
- **Subtle rounding:** Outer window corners use a `10px` radius when unmaximized (with a crisp `1px` divider border) and snap cleanly to `0px` when maximized or fullscreen so no background leaks at screen edges.
- **Shared companion chrome:** The dedicated **Lyrics companion window** uses the exact same frameless rounded shell, far-left Rootnote logo, and live theme stylesheet as the main window.

## Color token architecture

All surfaces read from named semantic tokens defined in `src/ui/theme.h` rather than hardcoded widget colors. The default **Midnight** palette:

```text
Background:      #0e1015   Deep canvas / base surface
Surface:         #171a22   Header, title bar, sidebar, cards
Playlist:        #1d212b   Track list & lyrics reading canvas
Raised:          #272d3a   Hover pills, badges, buttons, sliders
Divider:         #303746   1px structural borders & separators
Accent:          #8b7cff   Primary accent (Play button, active slider, focus)
Highlight:       #a99eff   Active lyrics line, favorited heart, active toggles
Text:            #f4f5f8   Primary foreground text
Secondary:       #a5adbd   Artist/album subtitles & upcoming lyrics
Muted:           #6f7889   Past lyrics, timestamps, inactive icons
PlayingRow:      #302b55   Subtle accent-tinted surface for playing row & active lyric pill
OnAccent:        #ffffff   High-contrast glyph/text on accent fills
```

### Multi-theme & custom accent system
Rootnote ships with multiple built-in dark and light palettes plus a **custom accent color picker** that automatically derives harmonious `Accent`, `Highlight`, `PlayingRow`, and `OnAccent` tokens. Changing the theme updates the main window, Lyrics companion window, floating Track Preview Banner, Equalizer, Settings, and About dialogs live without restart.

## Layout presets

Presentation density adapts cleanly across 4 built-in presets (**Settings → Appearance**):
- **Classic:** balanced default header (`18px` title, standard track rows).
- **Compact Dense:** tighter row height for seeing more of long playlists at once.
- **Spacious:** larger `20px` title and generous breathing room.
- **Mini Player:** streamlined `15px` title header for minimal desktop footprint.

## Shape, spacing, and typography

- **Window shell:** `10px` corner radius (`0px` maximized); floating Track Preview Banner uses a `12px` pill radius.
- **Controls & cards:** `6px` radius for buttons/pills, `8px` for album artwork, lyrics rows, and grouped cards, `5px` for metadata badges.
- **Artwork:** square aspect ratio with smooth rounded clipping (`48×48` in Lyrics strip, `132×132` album grid cards, crisp header cover).
- **Lyrics typography:** centered karaoke-style hierarchy — active line scales up (`19px` normal / `23px` maximized/wide), bold in `Highlight` on a `PlayingRow` tinted pill; past lines recede to `Muted`; upcoming lines stay clear in `Secondary`.

## Vector glyph system

All playback, navigation, and window icons (`Play`, `Pause`, `Previous`, `Next`, `Shuffle`, `Repeat`, `RepeatOne`, `Volume`, `VolumeMuted`, `Refresh`, `Library`, `Lyrics`, `Collapse`, `Expand`, `Menu`, `Palette`, `Minimize`, `Maximize`, `Restore`, `Close`) are drawn programmatically via `QPainter` in `Theme::icon()`. Controls stay razor-sharp at any DPI and never break across different Linux system icon themes or fonts.

## Motion & states

- **State clarity:** active playing track, favorited heart (`Highlight`), muted speaker (`Muted`), active shuffle/repeat, hover pills, and drag-drop insertion lines are each unmistakably distinct.
- **Restrained motion:** panel transitions and Track Preview Banner fade-in/out stay smooth and brief, honoring the **Reduce motion** preference in Settings.
