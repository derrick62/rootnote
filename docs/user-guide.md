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

## Add music

Use **Open files** or **Scan folder**, drag files/folders into Rootnote, or double-click an associated audio file in your file manager. Supported formats include MP3, FLAC, Ogg, WAV, M4A, and AAC, depending on the codecs installed on your system.

## Library mode

Library mode provides all tracks, artists, albums, genres, folders, favorites, recent tracks, search, and album artwork cards. Select an album to view its tracks, then choose Play or Shuffle.

## Playlists and queue

Playlists are saved collections. The queue is the temporary order of upcoming playback. Tracks can be imported, reordered, and played without changing the original files.

## Artwork and metadata

Rootnote reads metadata through TagLib. It can use embedded MP3, FLAC, and M4A artwork, or common nearby files such as `cover.jpg`, `folder.jpg`, and `front.jpg`.

## Themes

Open the colour menu to choose a built-in theme or select a custom accent colour. Rootnote remembers the selected theme and compact/expanded layout settings.

## Troubleshooting

- If a file does not play, check that its codec is supported by the installed Qt multimedia backend.
- If artwork is missing, check that the file contains embedded artwork or that a supported cover image is beside it.
- If the library looks stale, use Refresh or rescan the folder.
- If Rootnote is already open, opening another audio file forwards it to the existing window.
