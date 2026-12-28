#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP="${1:?Usage: stage-licenses.sh /path/to/application.app}"

if [[ ! -d "$APP/Contents" ]]; then
    echo "ERROR: Invalid application bundle"
    exit 1
fi

python3 "$ROOT/packaging/verify-licenses.py"

DEST="$APP/Contents/Resources/Licensing"

mkdir -p "$DEST/ThirdParty"

cp "$ROOT/LICENSE" "$DEST/"
cp "$ROOT/THIRD_PARTY_NOTICES.md" "$DEST/"
cp -R "$ROOT/LICENSES" "$DEST/"

cp -R "$ROOT/licensing/third-party/." \
    "$DEST/ThirdParty/"

cp "$ROOT/licensing/manifests/corresponding-source-manifest.json" \
    "$DEST/SOURCE_MANIFEST.json"

cp "$ROOT/licensing/SOURCE_AVAILABILITY.md" "$DEST/"
cp "$ROOT/licensing/LGPL_RELINKING.md" "$DEST/"

echo "Licensing documents staged successfully."
du -sh "$DEST"
