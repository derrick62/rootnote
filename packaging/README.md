# Packaging Rootnote

The CMake install target installs the executable, desktop entry, and scalable application icon. The desktop entry registers common audio MIME types and passes selected files to Rootnote.

For a local install:

```bash
cmake --install build --prefix "$HOME/.local"
```

A Debian package can be added with CPack or a `debian/` directory once the runtime dependencies and application icon are finalized. Keep the package name lowercase: `rootnote`.

Build the beta Debian package with:

```bash
./packaging/build-deb.sh
```

The package is written to `dist/rootnote_0.1.4_amd64.deb`. This is an amd64 beta package, not yet a signed repository release.
