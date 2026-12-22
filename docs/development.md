# Development guide

## Local workflow

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"
./build/rootnote
```

Keep public headers beside their implementation files. Prefer small classes with one responsibility and use Qt signals for observable state changes.

## Suggested implementation order

1. Add a `Track` domain type and a library database schema.
2. Implement folder scanning and metadata extraction.
3. Connect the playback controller to GStreamer.
4. Add a real queue and playlist model.
5. Add settings persistence and a folder-picker flow.
6. Add MPRIS and media-key integration.

## Code quality

Build with warnings enabled. Before merging a feature, update the relevant documentation and add a focused test where the behavior is not obvious from the code.
