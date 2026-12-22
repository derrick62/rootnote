# Packaging Rootnote

The CMake install target installs the executable to `bin` and the desktop entry to `share/applications`.

For a local install:

```bash
cmake --install build --prefix "$HOME/.local"
```

A Debian package can be added with CPack or a `debian/` directory once the runtime dependencies and application icon are finalized. Keep the package name lowercase: `rootnote`.
