# Rootnote project direction

This document is the working agreement for implementation.

## What we are building

Rootnote is a polished, fast, customizable, local-first music player for Kali and other Debian-based Linux distributions. It is inspired by AIMP's power-user experience, not a clone of AIMP.

## Decisions already made

- The name is **Rootnote**.
- The product name is **Rootnote Player**.
- The working tagline is **Your library. Your sound.**
- The initial platform is Linux desktop.
- The initial packaging target is Debian-based systems, with Flatpak later.
- The application should be native-feeling and lightweight.
- The recommended stack is C++20, Qt 6, Qt Multimedia/GStreamer backend, SQLite, and TagLib.
- Local files are the primary source of truth.

## Avoiding deviation

Before implementing a feature, classify it as one of:

1. Core playback and library behavior.
2. A power-user workflow.
3. Visual or interaction polish.
4. Packaging, integration, or documentation.

If it does not support one of those areas, defer it unless we explicitly revise the product direction. Do not add streaming, accounts, cloud sync, or unrelated utilities during the MVP.

## Current milestone

The active milestone is the playable local-library foundation: SQLite storage, recursive scanning, metadata and artwork, real playback, queue behavior, and the AIMP-inspired shell layout.

## Working style

Keep classes small, keep UI code out of the backend, document user-visible behavior, and prefer reliable behavior over a large feature count. When a technical choice changes the product experience, record the decision here before expanding the implementation.
