#!/bin/bash
# Builds icrcpy.exe and icrcpy_tests.exe and copies them to dist/.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
ROOT="${IOSM_BUILD:-$HOME/iosmirror-build}"
cmake -S "$HERE" -B "$ROOT/pc" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$HERE/cmake/mingw-w64.cmake" -DIOSM_DEPS="$ROOT/deps" >"$ROOT/pc-configure.log" \
  || { cat "$ROOT/pc-configure.log"; exit 1; }
cmake --build "$ROOT/pc"
mkdir -p "$HERE/dist"
cp "$ROOT/pc/icrcpy.exe" "$ROOT/pc/icrcpy_tests.exe" "$HERE/dist/"
