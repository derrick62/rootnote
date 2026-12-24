# Rootnote user guide

## What Rootnote is

Rootnote is a local music player for Linux. It plays files stored on your computer and does not require an account or subscription.

## Install and launch

Install the `amd64` `.deb` release package or build from source as described in [INSTALL.md](../INSTALL.md). Once installed, launch **Rootnote Player** from your desktop application menu or run `rootnote` in a terminal.

## Compact player

Rootnote opens in compact, playlist-first mode (`580×440` by default, bounded between `480×340` and `760×680` so it always stays compact). You can:

- Play, pause, skip, seek, mute (`M` or speaker button), and scroll the mouse wheel over the seek bar (`±5 s`) or volume slider (`±5%`)
- Toggle shuffle and repeat, or start a **Sleep timer** from the menu (`15`–`60 min` with a 5-second fade-out, or **After current track**)
- Drag audio files, folders, or `.m3u`/`.m3u8` playlists into the player
- Press `/` or `Ctrl+F` to filter and `Enter` to play the top match; click the header track title/artwork or press `Ctrl+J` to jump to the playing track
- Collapse the playlist with the playlist button or `Ctrl+P`
- Use `Ctrl+L` to switch to the expanded library workspace (`1100×700` by default, minimum `880×560`, resizable/maximizable)
- Control playback from the **system tray** icon (and optionally enable **Minimize to system tray when closing window** in Settings → Appearance)

Compact mode shows only the temporary **Now playing** session. Saved playlists and smart playlists live in Library mode.

## Add music & keep your library fresh

Use **Add files…** or **Add folder…**, drag files/folders into Rootnote, or double-click an associated audio file in your file manager. Supported formats include MP3, FLAC, Ogg, WAV, M4A, and AAC, depending on the codecs installed on your system.

Every folder you add via **Add folder…** (or the welcome card's **Scan music folder…**) is automatically watched for new, moved, or deleted tracks. Whenever you want to trigger a manual refresh right away, click the circular **Refresh** button in the tab bar or Library view bar, choose **Rescan library (`F5`)** from the menu, or press **`F5`** / **`Ctrl+R`**.

Opening a file, multiple selected files, or a folder from the file manager starts a fresh temporary listening session. The current queue is cleared, playback begins with the new selection, and saved playlists are not modified. Use **Add files** or **Add to queue** inside Rootnote when you want to preserve the current session.

Rootnote also recognizes common video containers such as MP4, Matroska, WebM, QuickTime, and AVI through desktop associations. They are imported and played as audio; Rootnote does not display video.

## Library mode

Library mode provides distinct views:

- **All tracks:** every supported audio file in the library.
- **Artists:** tracks grouped by artist.
- **Albums:** albums grouped by album artist and album title, independent of the folders containing their files.
- **Genres:** tracks grouped by genre, with missing genres shown as Unknown genre.
- **Folders:** tracks grouped by their containing folder.
- **Favorites:** only tracks marked as favorites.
- **Recently added:** the newest library entries.

The first playlist is the temporary **Now playing** session. It can be replaced when you start a new session without deleting saved playlists.

When Rootnote has a previous listening context, the Now playing view shows a **Back to last session** card. Select it to restore the previous track, position, playlist context, and queue.

Search filters the active view. Select an album card to view its tracks, then choose Play or Shuffle.

To favorite tracks, right-click one or more tracks and choose **Add to favorites**. The same action becomes **Remove from favorites** for tracks already favorited.

## Playlists and queue

Playlists are saved collections. The queue is the temporary order of upcoming playback. Tracks can be imported, reordered, and played without changing the original files.

## Artwork and metadata

Rootnote reads metadata through TagLib. It can use embedded MP3, FLAC, and M4A artwork, or common nearby files such as `cover.jpg`, `folder.jpg`, and `front.jpg`.

## Themes

Open the colour menu to choose a built-in theme or select a custom accent colour. Rootnote remembers the selected theme and compact/expanded layout settings.

## Desktop controls and queue editing

Rootnote exposes MPRIS controls when the desktop session provides D-Bus. Desktop media keys and compatible panels can control play/pause, next, previous, and current-track metadata. The Queue panel supports drag-reordering; use **Save as playlist** to turn the temporary Now playing session into a saved playlist.

Rootnote watches configured music folders and schedules a rescan after changes settle. This avoids repeatedly scanning while files are being copied. Playlist and queue edits can be undone with `Ctrl+Z`.

Artist and album cards provide a browsing layer above the track table. Album tracks use track-number metadata when available, and artist/album views remain linked to the same shared playback context.

## Audio quality, equalizer, and playback

- **Equalizer (`Ctrl+E`):** Live 10-band graphic equalizer (`31 Hz`–`16 kHz`) with preamp, bypass toggle, 8 built-in presets, and custom presets.
- **Crossfade:** Smooth equal-power transitions (`Off`, `2 s`, `4 s`, `6 s`, `8 s`) on automatic track changes.
- **Gapless playback:** Seamless transitions between consecutive tracks when Crossfade is off.
- **ReplayGain:** `Off`, `Track`, or `Album` loudness normalization with peak-clipping prevention.

## Sorting, smart playlists, tags, and conversion

- **Sorting:** Library views provide a **Sort** control (`Default`, `Title`, `Artist`, `Album`, `Year`, `Duration`, `Added`) with ascending/descending toggle without interrupting playback or changing manual playlist order.
- **Playlist import & export:** Import `.m3u`/`.m3u8` via Menu or drag-and-drop; right-click any playlist to rename, export to `.m3u8`, or delete.
- **Smart playlists:** Create rule-based dynamic playlists (`AND`/`OR` rules, sort, limit) from the Library sidebar (`+ Smart playlist`).
- **Tag editing:** Right-click one or more tracks and choose **Edit tags…** to edit metadata and embedded cover art (single or batch `<Mixed>` mode).
- **Audio conversion:** Right-click tracks and choose **Convert…** to convert to `MP3`, `FLAC`, `Opus`, `Ogg Vorbis`, `M4A`, or `WAV` via `ffmpeg`.

## Lyrics, layouts, and scrobbling

- **Lyrics (`Ctrl+Y` or header Lyrics button):** Opens the dedicated themed Lyrics companion window neatly beside Rootnote (maximizable for full-screen karaoke). Automatically fetches duration-matched synced lyrics from LRCLIB when none are saved locally (cached as `.lrc` for instant offline playback; can be disabled in Settings), highlights and auto-scrolls the active line by default with click-to-seek, includes mini playback controls, and provides a `⋯` menu for **Other versions…**, `-0.5s`/`+0.5s` sync nudging, and inline editing.
- **Layouts & Settings (`Ctrl+,`):** Choose between **Classic**, **Compact Dense**, **Spacious**, and **Mini Player** layouts, color themes, playback preferences, and the floating **Track preview** banner (`When unfocused`, `Always`, or `Off` — hovers to pause auto-hide and reveal quick Prev/Play-Pause/Next controls, click to focus Rootnote).
- **Scrobbling:** Strictly opt-in (`Off` by default) for ListenBrainz and Last.fm, with an offline SQLite retry queue.

## Troubleshooting

- If a file does not play, check that its codec is supported by the installed GStreamer plugins (`gstreamer1.0-plugins-good` / `libav`).
- If audio conversion is unavailable, install `ffmpeg` (`sudo apt install ffmpeg`).
- If artwork is missing, check that the file contains embedded artwork or that a supported cover image is beside it.
- If the library looks stale, use **Rescan library** from the menu or Settings.
- If Rootnote is already open, opening another audio file forwards it to the existing window.
