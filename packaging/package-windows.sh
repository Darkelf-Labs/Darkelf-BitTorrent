#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-3.0-only
set -euo pipefail
[[ "${MSYSTEM:-}" == UCRT64 ]]
source "$(dirname "$0")/common.sh"
cmake -S . -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DDARKELF_CORE_TESTS_ONLY=OFF -DCMAKE_CXX_COMPILER=g++ \
  "-DCMAKE_PREFIX_PATH=$(cygpath -m /ucrt64)"
cmake --build "$BUILD" --parallel 2
ctest --test-dir "$BUILD" --output-on-failure --no-tests=error
python tests/test_plugin_host.py
mkdir "$WORK/payload"
cp "$BUILD/Darkelf BitTorrent.exe" "$BUILD/plugin_host.py" "$WORK/payload/"
windeployqt --release --no-translations "$(cygpath -m "$WORK/payload/Darkelf BitTorrent.exe")"
test -f "$WORK/payload/platforms/qwindows.dll"
copy_notices "$WORK/payload/Notices"
python packaging/windows-installer.py "$(cygpath -m "$WORK")" "$REV"
(
  cd "$WORK"
  makensis installer.nsi
)
test -s "$OUT/Darkelf-BitTorrent-Windows-x64-preview.exe"
pacman -Q > "$OUT/installed-packages.txt"
