#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-3.0-only
set -euo pipefail
[[ "$(uname -s)" == Darwin ]]
source "$(dirname "$0")/common.sh"
QT="$(brew --prefix qtbase)"
LT="$(brew --prefix libtorrent-rasterbar)"
export PKG_CONFIG_PATH="$LT/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
cmake -S . -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DDARKELF_CORE_TESTS_ONLY=OFF \
  "-DCMAKE_PREFIX_PATH=$QT;$LT;$(brew --prefix)"
cmake --build "$BUILD" --parallel 2
native_tests
mkdir "$WORK/dmg"
APP="$WORK/dmg/Darkelf BitTorrent.app"
ditto "$BUILD/Darkelf BitTorrent.app" "$APP"
test -f "$APP/Contents/Resources/plugin_host.py"
test -s "$APP/Contents/Resources/darkelf-bittorrent.icns"
[[ "$(plutil -extract CFBundleIconFile raw -o - "$APP/Contents/Info.plist")" == darkelf-bittorrent.icns ]]
"$QT/bin/macdeployqt" "$APP" -always-overwrite
python3 packaging/macos-libraries.py "$APP" "$(brew --prefix)"
test -f "$APP/Contents/PlugIns/platforms/libqcocoa.dylib"
copy_notices "$WORK/dmg/Notices"
brew list --versions > "$OUT/installed-packages.txt"
# Local ad-hoc signature only. No Developer ID or notarization.
codesign --force --deep --sign - "$APP"
codesign --verify --deep --strict "$APP"
ln -s /Applications "$WORK/dmg/Applications"
DMG="$OUT/Darkelf-BitTorrent-macOS-$(uname -m)-preview.dmg"
bash packaging/create-branded-dmg.sh "$WORK/dmg" "$DMG" "$ROOT/branding/darkelf-volume.icns"
