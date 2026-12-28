#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-3.0-only
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
BUILD="${DARKELF_BUILD_DIR:-$ROOT/build}"
MODE="${1:---launch}"
case "$MODE" in --launch|--build-only|--smoke) ;; *) echo "Usage: bash build-macos.sh [--launch|--build-only|--smoke]" >&2; exit 2 ;; esac
[[ "$(uname -s)" == Darwin ]] || { echo "This launcher is for macOS. See README for Linux." >&2; exit 1; }
BREW="$(command -v brew || true)"
[[ -n "$BREW" ]] || { echo 'Homebrew is required; see https://brew.sh/'; exit 1; }
missing=()
for dep in cmake libtorrent-rasterbar; do
    "$BREW" list --versions "$dep" >/dev/null 2>&1 || missing+=("$dep")
done
if ! "$BREW" list --versions qtbase >/dev/null 2>&1 && ! "$BREW" list --versions qt >/dev/null 2>&1; then
    missing+=(qtbase)
fi
if (( ${#missing[@]} )); then
    printf 'Missing dependencies: %s\n' "${missing[*]}"
    printf 'Install with: brew install %s\n' "${missing[*]}"
    exit 1
fi
QT_PREFIX="${DARKELF_QT_PREFIX:-}"
if [[ -z "$QT_PREFIX" ]]; then
    if "$BREW" list --versions qtbase >/dev/null 2>&1; then QT_PREFIX="$("$BREW" --prefix qtbase)"; else QT_PREFIX="$("$BREW" --prefix qt)"; fi
fi
LT_PREFIX="$("$BREW" --prefix libtorrent-rasterbar)"
CMAKE="$(command -v cmake || true)"
[[ -n "$CMAKE" ]] || CMAKE="$("$BREW" --prefix cmake)/bin/cmake"
export PKG_CONFIG_PATH="$LT_PREFIX/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
echo '===== CONFIGURE INDEPENDENT DARK ELF ====='
"$CMAKE" -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT_PREFIX;$LT_PREFIX;$("$BREW" --prefix)"
echo '===== BUILD ====='
"$CMAKE" --build "$BUILD" --parallel "${DARKELF_JOBS:-4}"
echo '===== TESTS ====='
"$(dirname "$CMAKE")/ctest" --test-dir "$BUILD" --output-on-failure
if command -v python3 >/dev/null; then python3 "$ROOT/tests/test_plugin_host.py"; fi
APP="$BUILD/Darkelf BitTorrent.app"
[[ -x "$APP/Contents/MacOS/Darkelf BitTorrent" ]] || { echo "Missing app bundle: $APP"; exit 1; }
file "$APP/Contents/MacOS/Darkelf BitTorrent"
otool -L "$APP/Contents/MacOS/Darkelf BitTorrent"
echo "App: $APP"
case "$MODE" in
    --build-only) ;;
    --smoke) "$APP/Contents/MacOS/Darkelf BitTorrent" --smoke ;;
    --launch) open "$APP" ;;
esac
