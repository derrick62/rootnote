#!/usr/bin/env bash
# Stage a self-contained Windows x64 build (MSYS2 UCRT64) into dist/rootnote-win64,
# create a portable .zip, and build the Inno Setup installer if iscc is available.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build-win}"
VERSION="$(sed -n 's/^project(Rootnote VERSION \([^ ]*\).*/\1/p' "$ROOT/CMakeLists.txt")"
STAGE="$ROOT/dist/rootnote-win64"
MSYS_PREFIX="${MINGW_PREFIX:-/ucrt64}"

rm -rf "$STAGE"
mkdir -p "$STAGE/lib/gstreamer-1.0" "$ROOT/dist"

cp "$BUILD_DIR/rootnote.exe" "$STAGE/"
if [[ -f "$MSYS_PREFIX/bin/ffmpeg.exe" ]]; then
    cp "$MSYS_PREFIX/bin/ffmpeg.exe" "$STAGE/"
fi

# Deploy Qt 6 DLLs, platform plugins, SQLite driver, and TLS backends.
WINDEPLOYQT="$(command -v windeployqt-qt6 || command -v windeployqt6 || command -v windeployqt || true)"
if [[ -z "$WINDEPLOYQT" ]]; then
    echo "Error: windeployqt not found (install mingw-w64-ucrt-x86_64-qt6-tools)" >&2
    exit 1
fi
"$WINDEPLOYQT" --release --no-translations --no-opengl-sw --no-system-d3d-compiler \
    --dir "$STAGE" "$STAGE/rootnote.exe"

# Copy core GStreamer audio plugins needed by Rootnote's dual-deck pipeline.
shopt -s nullglob
GST_SRC="$MSYS_PREFIX/lib/gstreamer-1.0"
PLUGINS=(
    libgstcoreelements.dll
    libgstplayback.dll
    libgsttypefindfunctions.dll
    libgstaudioconvert.dll
    libgstaudioresample.dll
    libgstvolume.dll
    libgstequalizer.dll
    libgstautodetect.dll
    libgstwasapi2.dll
    libgstwasapi.dll
    libgstdirectsound.dll
    libgstwavparse.dll
    libgstflac.dll
    libgstogg.dll
    libgstvorbis.dll
    libgstopus.dll
    libgstmpg123.dll
    libgstisomp4.dll
    libgstmatroska.dll
    libgstaudioparsers.dll
    libgstid3demux.dll
    libgstapetag.dll
    libgstlibav.dll
)
for p in "${PLUGINS[@]}"; do
    if [[ -f "$GST_SRC/$p" ]]; then
        cp "$GST_SRC/$p" "$STAGE/lib/gstreamer-1.0/"
    fi
done

# Remove unused SQL drivers (Rootnote only uses SQLite).
rm -f "$STAGE"/sqldrivers/qsqlibase.dll "$STAGE"/sqldrivers/qsqlmysql.dll \
      "$STAGE"/sqldrivers/qsqlodbc.dll "$STAGE"/sqldrivers/qsqlpsql.dll

# Collect all transitive UCRT64 runtime DLLs for rootnote.exe and bundled GStreamer plugins.
copy_deps() {
    local target="$1"
    local deps
    deps="$(ldd "$target" 2>/dev/null | awk '{print $3}' | grep -i "^$MSYS_PREFIX/bin/" || true)"
    while IFS= read -r dll; do
        [[ -z "$dll" ]] && continue
        if [[ -f "$dll" && ! -f "$STAGE/$(basename "$dll")" ]]; then
            cp "$dll" "$STAGE/"
        fi
    done <<< "$deps"
}

copy_deps "$STAGE/rootnote.exe"
if [[ -f "$STAGE/ffmpeg.exe" ]]; then
    copy_deps "$STAGE/ffmpeg.exe"
fi
for dll in "$STAGE"/lib/gstreamer-1.0/*.dll; do
    copy_deps "$dll"
done
# Second pass for transitive dependencies of copied DLLs (e.g. OpenSSL, TagLib, GLib, FFmpeg).
for dll in "$STAGE"/*.dll; do
    copy_deps "$dll"
done

# Copy OpenSSL DLLs explicitly if present so HTTPS (LRCLIB / scrobbling) works out of the box.
for ssl in libssl-3-x64.dll libcrypto-3-x64.dll; do
    if [[ -f "$MSYS_PREFIX/bin/$ssl" && ! -f "$STAGE/$ssl" ]]; then
        cp "$MSYS_PREFIX/bin/$ssl" "$STAGE/"
    fi
done

# Create portable .zip archive.
ZIP_PATH="$ROOT/dist/rootnote_${VERSION}_win64_portable.zip"
rm -f "$ZIP_PATH"
(cd "$ROOT/dist" && powershell.exe -NoProfile -Command "Compress-Archive -Path 'rootnote-win64\*' -DestinationPath 'rootnote_${VERSION}_win64_portable.zip' -Force")
echo "Created $ZIP_PATH"

# Build Inno Setup installer if iscc is installed (preinstalled on GitHub Actions windows-latest).
ISCC="$(command -v iscc || echo "/c/Program Files (x86)/Inno Setup 6/ISCC.exe")"
if [[ -x "$ISCC" ]]; then
    MSYS2_ARG_CONV_EXCL="*" "$ISCC" "/DAppVersion=$VERSION" "/DStageDir=$(cygpath -w "$STAGE")" "$(cygpath -w "$ROOT/packaging/windows/rootnote.iss")"
    echo "Created $ROOT/dist/rootnote_${VERSION}_win64_setup.exe"
else
    echo "Inno Setup (iscc) not found; skipping .exe installer."
fi
