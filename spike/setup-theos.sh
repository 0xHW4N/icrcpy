#!/bin/bash
# Installs Theos, the iOS toolchain and the iOS 16.5 SDK into ~/theos (run as a normal user).
set -euo pipefail
export THEOS="$HOME/theos"
COMMIT=338f84e134821d8dd33033432c0daebcb5c68b2c  # the version icrcpy is built with
if [ ! -d "$THEOS/.git" ]; then
  git clone --quiet https://github.com/theos/theos.git "$THEOS"
  git -C "$THEOS" checkout --quiet "$COMMIT"
  git -C "$THEOS" submodule --quiet update --init --recursive
fi
mkdir -p "$THEOS/toolchain" "$THEOS/sdks"
fetch() { # url, destination folder
  local tmp; tmp=$(mktemp)
  curl -fsSL -o "$tmp" "$1"
  tar -xJf "$tmp" -C "$2"
  rm -f "$tmp"
}
[ -x "$THEOS/toolchain/linux/iphone/bin/clang" ] ||
  fetch https://github.com/L1ghtmann/llvm-project/releases/latest/download/iOSToolchain-x86_64.tar.xz "$THEOS/toolchain"
[ -d "$THEOS/sdks/iPhoneOS16.5.sdk" ] ||
  fetch https://github.com/theos/sdks/releases/latest/download/iPhoneOS16.5.sdk.tar.xz "$THEOS/sdks"
"$THEOS/toolchain/linux/iphone/bin/clang" --version | head -1
ls "$THEOS/toolchain/linux/iphone/bin" | grep -E '^(ldid|ld|lld|ld64)' || true
ls "$THEOS/sdks"
du -sh "$THEOS"
