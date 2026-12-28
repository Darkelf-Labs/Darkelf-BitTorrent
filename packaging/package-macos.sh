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
cmp "$ROOT/branding/darkelf-bittorrent.icns" "$APP/Contents/Resources/darkelf-bittorrent.icns"
[[ "$(plutil -extract CFBundleIconFile raw -o - "$APP/Contents/Info.plist")" == darkelf-bittorrent.icns ]]
# Use only the QtBase plug-ins this Widgets application needs. Automatic
# discovery can pick up SVG, PDF and virtual keyboard plug-ins left by
# other Homebrew Qt installations, with unresolved optional frameworks.
PLUGINS=""
for query in "$QT/bin/qtpaths" "$QT/bin/qtpaths6" "$QT/bin/qmake" "$QT/bin/qmake6"; do
  if [[ -x "$query" ]]; then
    if [[ "$(basename "$query")" == qmake* ]]; then
      candidate="$("$query" -query QT_INSTALL_PLUGINS 2>/dev/null || true)"
    else
      candidate="$("$query" --query QT_INSTALL_PLUGINS 2>/dev/null || true)"
    fi
    if [[ -f "$candidate/platforms/libqcocoa.dylib" ]]; then
      PLUGINS="$candidate"
      break
    fi
  fi
done
if [[ -z "$PLUGINS" ]]; then
  for candidate in "$QT/plugins" "$QT/share/qt/plugins" "$QT/share/qt6/plugins"; do
    if [[ -f "$candidate/platforms/libqcocoa.dylib" ]]; then
      PLUGINS="$candidate"
      break
    fi
  done
fi
[[ -n "$PLUGINS" ]] || { echo "Cannot locate QtBase Cocoa plug-in" >&2; exit 1; }
deploy_args=()
deploy_plugin() {
  local rel="$1" target="$APP/Contents/PlugIns/$1"
  [[ -f "$PLUGINS/$rel" ]] || return 0
  mkdir -p "$(dirname "$target")"
  ditto "$PLUGINS/$rel" "$target"
  deploy_args+=("-executable=$target")
  echo "Deploy plug-in: $rel"
}
deploy_plugin platforms/libqcocoa.dylib
# For HTTPS use the native system TLS backend, not an external runtime.
deploy_plugin tls/libqsecuretransportbackend.dylib
test -f "$APP/Contents/PlugIns/tls/libqsecuretransportbackend.dylib" || {
  echo "QtBase native Secure Transport TLS plug-in missing; review Qt build." >&2
  exit 1
}
for rel in imageformats/libqgif.dylib imageformats/libqico.dylib \
           imageformats/libqjpeg.dylib styles/libqmacstyle.dylib \
           networkinformation/libqscnetworkreachability.dylib; do
  deploy_plugin "$rel"
done
"$QT/bin/macdeployqt" "$APP" -always-overwrite -no-plugins "-libpath=$QT/lib" "${deploy_args[@]}"
printf '[Paths]\nPlugins = PlugIns\n' > "$APP/Contents/Resources/qt.conf"
# Do not weaken the separate Mach-O dependency audit below.
python3 packaging/macos-libraries.py "$APP" "$(brew --prefix)"
test -f "$APP/Contents/PlugIns/platforms/libqcocoa.dylib"
copy_notices "$WORK/dmg/Notices"
brew list --versions > "$OUT/installed-packages.txt"
# Local ad-hoc signature only. No Developer ID or notarization.
codesign --force --deep --sign - "$APP"
codesign --verify --deep --strict "$APP"
cmp "$ROOT/branding/darkelf-bittorrent.icns" "$APP/Contents/Resources/darkelf-bittorrent.icns"
ln -s /Applications "$WORK/dmg/Applications"
DMG="$OUT/Darkelf-BitTorrent-macOS-$(uname -m)-preview.dmg"
bash packaging/create-branded-dmg.sh "$WORK/dmg" "$DMG" "$ROOT/branding/darkelf-volume.icns"
