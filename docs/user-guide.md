# Rootnote user guide

## What Rootnote is

Rootnote is a local music player for Linux. It plays files stored on your computer and does not require an account or subscription.

## Install and launch

The project is currently distributed from source. Build instructions are in [INSTALL.md](../INSTALL.md). Once installed, launch **Rootnote Player** from your desktop application menu or run `rootnote` in a terminal.

## Compact player

Rootnote opens in compact, playlist-first mode. You can:

- Play, pause, skip, seek, and change volume
- Toggle shuffle and repeat
- Drag audio files or folders into the player
- Collapse the playlist with the playlist button or `Ctrl+P`
- Use `Ctrl+L` to switch to the expanded library workspace

Compact mode shows only the temporary **Now playing** session. Saved playlist tabs are intentionally hidden until Library mode is opened.

## Add music

Use **Open files** or **Scan folder**, drag files/folders into Rootnote, or double-click an associated audio file in your file manager. Supported formats include MP3, FLAC, Ogg, WAV, M4A, and AAC, depending on the codecs installed on your system.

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

## Troubleshooting

- If a file does not play, check that its codec is supported by the installed Qt multimedia backend.
- If artwork is missing, check that the file contains embedded artwork or that a supported cover image is beside it.
- If the library looks stale, use Refresh or rescan the folder.
- If Rootnote is already open, opening another audio file forwards it to the existing window.
