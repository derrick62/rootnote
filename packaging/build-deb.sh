#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build-release"
STAGE_DIR="${ROOT_DIR}/.deb-stage"
OUTPUT_DIR="${ROOT_DIR}/dist"
VERSION="$(sed -n 's/^project(Rootnote VERSION \([0-9.]*\).*/\1/p' "${ROOT_DIR}/CMakeLists.txt")"
PACKAGE_DIR="${STAGE_DIR}/rootnote"

rm -rf "$STAGE_DIR"
mkdir -p "$PACKAGE_DIR/DEBIAN" "$OUTPUT_DIR"

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" -j"$(nproc)"
DESTDIR="$PACKAGE_DIR" cmake --install "$BUILD_DIR" --prefix /usr

install -m 0644 "$ROOT_DIR/packaging/debian/control" "$PACKAGE_DIR/DEBIAN/control"
dpkg-deb --build --root-owner-group "$PACKAGE_DIR" "$OUTPUT_DIR/rootnote_${VERSION}_amd64.deb"

echo "Created $OUTPUT_DIR/rootnote_${VERSION}_amd64.deb"
