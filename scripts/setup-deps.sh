#!/bin/bash
# Downloads and builds the PC libraries (static, for Windows) into ~/iosmirror-build/deps.
set -euo pipefail
ROOT="${IOSM_BUILD:-$HOME/iosmirror-build}"
DEPS="$ROOT/deps" SRC="$ROOT/src"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
SDL=3.4.22 FFMPEG=9.0.3 DOCTEST=2.5.3
mkdir -p "$DEPS/include/doctest" "$SRC"

# checksums.txt pins every download: a changed file stops the build.
fetch() { # url, file name
  local file="$SRC/$2" want got
  [ -f "$file" ] || { curl -fsSL -o "$file.part" "$1"; mv "$file.part" "$file"; }
  want=$(awk -v f="$2" '$2 == f {print $1}' "$HERE/scripts/checksums.txt")
  got=$(sha256sum "$file" | cut -d' ' -f1)
  [ "$got" = "$want" ] || { echo "checksum mismatch: $2 is $got, expected '${want:-nothing pinned}'" >&2; exit 1; }
}

fetch "https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL3-$SDL.tar.gz" "SDL3-$SDL.tar.gz"
fetch "https://ffmpeg.org/releases/ffmpeg-$FFMPEG.tar.xz" "ffmpeg-$FFMPEG.tar.xz"
fetch "https://raw.githubusercontent.com/doctest/doctest/v$DOCTEST/doctest/doctest.h" "doctest-$DOCTEST.h"
cp "$SRC/doctest-$DOCTEST.h" "$DEPS/include/doctest/doctest.h"

if [ ! -f "$DEPS/lib/libSDL3.a" ]; then
  tar -xzf "$SRC/SDL3-$SDL.tar.gz" -C "$SRC"
  cmake -S "$SRC/SDL3-$SDL" -B "$ROOT/sdl" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$HERE/cmake/mingw-w64.cmake" -DCMAKE_INSTALL_PREFIX="$DEPS" \
    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF >"$ROOT/sdl.log" 2>&1
  cmake --build "$ROOT/sdl" --target install >>"$ROOT/sdl.log" 2>&1
fi

if [ ! -f "$DEPS/lib/libavcodec.a" ]; then
  tar -xJf "$SRC/ffmpeg-$FFMPEG.tar.xz" -C "$SRC"
  mkdir -p "$ROOT/ffmpeg"
  cd "$ROOT/ffmpeg"
  "$SRC/ffmpeg-$FFMPEG/configure" --prefix="$DEPS" --target-os=mingw32 --arch=x86_64 \
    --cross-prefix=x86_64-w64-mingw32- --disable-everything --disable-autodetect --disable-programs \
    --disable-doc --disable-network --disable-shared --enable-static --enable-decoder=h264 >"$ROOT/ffmpeg.log" 2>&1
  make -j"$(nproc)" install >>"$ROOT/ffmpeg.log" 2>&1
fi
ls "$DEPS/lib/libSDL3.a" "$DEPS/lib/libavcodec.a" "$DEPS/lib/libavutil.a"
echo "deps ready"
