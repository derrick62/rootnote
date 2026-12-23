# Packaging Rootnote

The CMake install target installs the executable, desktop entry, and scalable application icon. The desktop entry registers common audio MIME types and passes selected files to Rootnote.

For a local install:

```bash
cmake --install build --prefix "$HOME/.local"
```

A Debian package can be added with CPack or a `debian/` directory once the runtime dependencies and application icon are finalized. Keep the package name lowercase: `rootnote`.

The current project is source-installable but does not yet publish a release-grade `.deb`. Do not describe the current build as a finished package distribution.
