#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-3.0-only
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
ROOT="$(pwd -P)"
WORK="$ROOT/build-packaging"
# Never overwrite previous output. Rename previous build-packaging to retain it.
if [[ -e "$WORK" || -L "$WORK" ]]; then
  echo "Existing packaging workspace: $WORK. Rename it before a new build." >&2
  exit 1
fi
mkdir -p "$WORK/output"
BUILD="$WORK/build"
OUT="$WORK/output"
REV="$(git rev-parse --short=12 HEAD)"
# Only tracked source, never user downloads, local providers or private configuration.
git archive --format=tar.gz --prefix=Darkelf-BitTorrent-source/ HEAD > "$OUT/source-$REV.tar.gz"
git rev-parse HEAD > "$OUT/commit.txt"
copy_notices() {
  mkdir -p "$1"
  cp "$ROOT/LICENSE" "$ROOT/THIRD_PARTY_NOTICES.md" "$1/"
  cp -R "$ROOT/LICENSES" "$1/"
  cp "$ROOT/packaging/README.md" "$1/PREVIEW.md"
}
native_tests() {
  ctest --test-dir "$BUILD" --output-on-failure --no-tests=error
  python3 tests/test_plugin_host.py
}
