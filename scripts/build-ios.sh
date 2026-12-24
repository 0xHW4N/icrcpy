#!/bin/bash
# Tests the portable part of the iPhone daemon, then builds it. Needs scripts/setup-deps.sh and Theos.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
export THEOS="${THEOS:-$HOME/theos}"
WORK="${IOSM_BUILD:-$HOME/iosmirror-build}/ios"
make -s -C "$HERE/ios/tests" run
# Built outside the Windows drive: faster, and files keep real permissions.
rm -rf "$WORK"; mkdir -p "$WORK"
cp -r "$HERE/ios/." "$HERE/shared" "$WORK/"
cd "$WORK"
# Files on the Windows drive all look executable; dpkg and launchd need real modes.
find layout -type f -exec chmod 644 {} +
chmod 755 layout/DEBIAN/postinst layout/DEBIAN/prerm layout/DEBIAN/postrm
make package FINALPACKAGE=1
VERSION="$(sed -n "s/^Version: //p" control)"
DEB="$HERE/dist/icrcpy_${VERSION}_iphoneos-arm64.deb"
mkdir -p "$HERE/dist"
cp packages/*.deb "$DEB"
CONTENTS="$(dpkg-deb -c "$DEB" | grep -v '^d')"
echo "$CONTENTS"
FILES="$(echo "$CONTENTS" | awk '{print $NF}' | sed 's|^\./||' | LC_ALL=C sort | xargs)"
if [ "$FILES" != "var/jb/Library/LaunchDaemons/com.icrcpy.daemon.plist var/jb/etc/icrcpy.plist var/jb/usr/libexec/icrcpyd" ]; then
  echo "unexpected files in the package: $FILES"
  exit 1
fi
