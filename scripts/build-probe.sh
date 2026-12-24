#!/bin/bash
# Builds the temporary probe package into dist/.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
export THEOS="${THEOS:-$HOME/theos}"
WORK="${IOSM_BUILD:-$HOME/iosmirror-build}/probe"
rm -rf "$WORK"; mkdir -p "$WORK" "$HERE/dist"
cp -r "$HERE/spike/ios" "$HERE/spike/probe" "$WORK/"
cd "$WORK/probe"
# Files on the Windows drive all look executable; dpkg and launchd need real modes.
find . -type f -exec chmod 644 {} +
chmod 755 layout/DEBIAN/*
make package FINALPACKAGE=1
cp packages/*.deb "$HERE/dist/"
dpkg-deb -c packages/*.deb
