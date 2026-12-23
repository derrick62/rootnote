# Rootnote visual system

## Direction

Rootnote uses a compact, modern audio-workstation aesthetic: dense enough for power users, calm enough for long listening sessions, and visually centered on the current track and artwork.

## Color tokens

```text
Application background:  #0e1015
Player surface:          #171a22
Playlist surface:        #1d212b
Raised control:          #272d3a
Divider:                 #303746
Primary accent:          #8b7cff
Accent highlight:        #a99eff
Primary text:            #f4f5f8
Secondary text:          #a5adbd
Muted text:              #6f7889
Playing-row surface:     #302b55
```

These are design tokens, not arbitrary widget colors. New UI should use an existing token or add a named token here before introducing a new color.

## Shape and spacing

- Compact controls use 4–6px corner radii.
- Major panels use 8px radii where the platform allows it.
- Compact spacing uses 6–12px gaps.
- Artwork should have a consistent square aspect ratio.
- Borders are subtle and should separate surfaces, not outline every control.

## Control language

Playback controls use recognizable symbols or icons instead of long text labels. The current track, playing row, active shuffle/repeat state, hover state, and disabled state must each be visually distinct.

## Motion

Panel visibility changes should use a restrained 180–240ms transition. Motion should communicate state and preserve context. Respect reduced-motion preferences by providing an immediate transition path.

## Compact mode priority

Compact mode prioritizes artwork, current-track information, playlist visibility, playback controls, progress, and volume. Expanded library mode may add navigation and collection views, but it must retain the same visual tokens and playback control language.
