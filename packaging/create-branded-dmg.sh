#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-3.0-only
# Create a compressed DMG with a verified Finder custom volume icon.
set -euo pipefail
[[ "$(uname -s)" == Darwin ]]
[[ "$#" -eq 3 ]] || { echo "Usage: create-branded-dmg.sh STAGE OUTPUT.dmg ICON.icns" >&2; exit 2; }
STAGE="$1"
DMG="$2"
ICON="$3"
[[ -d "$STAGE" && -s "$ICON" && ! -e "$DMG" ]]
# Require Xcode CLI tools rather than silently producing unbranded output.
SETFILE="$(xcrun --find SetFile)"
# Verify the Finder custom icon flag directly, as in production releases.
has_custom_icon() {
  python3 - "$1" <<'ICONPY'
import subprocess, sys
raw = subprocess.check_output(
    ["/usr/bin/xattr", "-px", "com.apple.FinderInfo", sys.argv[1]],
    text=True
)
data = bytes.fromhex(raw)
if len(data) != 32 or not (
    int.from_bytes(data[8:10], "big") & 0x0400
):
    raise SystemExit("Missing custom Finder icon flag: " + sys.argv[1])
ICONPY
}
TEMP="$(mktemp -d "${TMPDIR:-/tmp}/darkelf-dmg.XXXXXX")"
# hdiutil requires an absolute, existing mountpoint.
MOUNT="$TEMP/mount"
RW="$TEMP/writable.dmg"
mkdir "$MOUNT"
attached=0
cleanup() {
  status=$?
  trap - EXIT
  if [[ "$attached" == 1 ]]; then
    if ! hdiutil detach "$MOUNT"; then
      echo "Could not detach $MOUNT; leaving temporary image intact." >&2
      exit 1
    fi
  fi
  rm -rf "$TEMP"
  exit "$status"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
# Include the icon at image creation to ensure the writable image has room.
cp "$ICON" "$STAGE/.VolumeIcon.icns"
hdiutil create -volname 'Darkelf BitTorrent' -srcfolder "$STAGE" \
  -fs HFS+ -format UDRW "$RW"
hdiutil attach "$RW" -nobrowse -owners off -mountpoint "$MOUNT"
attached=1
cmp -s "$ICON" "$MOUNT/.VolumeIcon.icns"
"$SETFILE" -a C "$MOUNT"
has_custom_icon "$MOUNT"
hdiutil detach "$MOUNT"
attached=0
hdiutil convert "$RW" -format UDZO -o "$DMG"
hdiutil verify "$DMG"
# Check the actual delivered compressed image, not just the temporary volume.
mkdir -p "$MOUNT"
hdiutil attach "$DMG" -readonly -nobrowse -owners off -mountpoint "$MOUNT"
attached=1
cmp -s "$ICON" "$MOUNT/.VolumeIcon.icns"
has_custom_icon "$MOUNT"
hdiutil detach "$MOUNT"
attached=0
# Apply the same disk artwork to the Finder file itself. The image's data
# fork remains unchanged; Finder custom icon metadata is external to it.
xcrun swift "$(dirname "$0")/set-dmg-file-icon.swift" "$DMG" "$ICON"
has_custom_icon "$DMG"
xattr -p com.apple.ResourceFork "$DMG" >/dev/null
hdiutil verify "$DMG"
echo "Verified branded compressed DMG volume and local Finder file icon: $DMG"
