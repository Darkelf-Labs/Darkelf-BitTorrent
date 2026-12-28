#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-3.0-only
set -euo pipefail
[[ "$(uname -s)" == Linux ]]
source "$(dirname "$0")/common.sh"
cmake -S . -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DDARKELF_CORE_TESTS_ONLY=OFF
cmake --build "$BUILD" --parallel 2
native_tests
STAGE="$WORK/deb"
mkdir -p "$STAGE/DEBIAN" "$STAGE/usr/bin" "$STAGE/usr/lib/darkelf-bittorrent" \
  "$STAGE/usr/share/applications"
install -m 755 "$BUILD/Darkelf BitTorrent" "$STAGE/usr/lib/darkelf-bittorrent/Darkelf BitTorrent"
install -m 644 "$BUILD/plugin_host.py" "$STAGE/usr/lib/darkelf-bittorrent/plugin_host.py"
cat > "$STAGE/usr/bin/darkelf-bittorrent" <<'LAUNCH'
#!/bin/sh
exec "/usr/lib/darkelf-bittorrent/Darkelf BitTorrent" "$@"
LAUNCH
chmod 755 "$STAGE/usr/bin/darkelf-bittorrent"
install -Dm644 branding/darkelf-bittorrent-256.png "$STAGE/usr/share/icons/hicolor/256x256/apps/org.darkelflabs.bittorrent.png"
cat > "$STAGE/usr/share/applications/org.darkelflabs.bittorrent.desktop" <<'DESKTOP'
[Desktop Entry]
Type=Application
Name=Darkelf BitTorrent
Exec=darkelf-bittorrent
Icon=org.darkelflabs.bittorrent
Terminal=false
Categories=Network;FileTransfer;
DESKTOP
copy_notices "$STAGE/usr/share/doc/darkelf-bittorrent-preview"
# dpkg-shlibdeps derives native distro library dependencies from the executable.
mkdir -p "$WORK/debian"
cat > "$WORK/debian/control" <<'CONTROL'
Source: darkelf-bittorrent-preview
Section: net
Priority: optional
Maintainer: Darkelf Labs

Package: darkelf-bittorrent-preview
Architecture: any
Description: Independent BitTorrent client preview
CONTROL
DEPS="$(cd "$WORK" && dpkg-shlibdeps -O -e"$STAGE/usr/lib/darkelf-bittorrent/Darkelf BitTorrent")"
DEPS="${DEPS#shlibs:Depends=}"
test -n "$DEPS"
ARCH="$(dpkg --print-architecture)"
VERSION="$(python3 -c 'import re; from pathlib import Path; print(re.search(r"project\(DarkelfBitTorrent\s+VERSION\s+(\d+\.\d+\.\d+)", Path("CMakeLists.txt").read_text()).group(1))')"
cat > "$STAGE/DEBIAN/control" <<CONTROL
Package: darkelf-bittorrent-preview
Version: $VERSION~preview+git$REV
Architecture: $ARCH
Maintainer: Darkelf Labs
Section: net
Priority: optional
Depends: $DEPS, qt6-qpa-plugins, python3
Description: Independent Darkelf BitTorrent private development preview
CONTROL
PKG="$OUT/darkelf-bittorrent-preview_$ARCH.deb"
dpkg-deb --root-owner-group --build "$STAGE" "$PKG"
dpkg-deb --info "$PKG"
dpkg-deb --contents "$PKG" > "$OUT/package-contents.txt"
dpkg-query -W > "$OUT/installed-packages.txt"
