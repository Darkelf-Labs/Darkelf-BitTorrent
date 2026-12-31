#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-3.0-only
# Developer ID distribution pipeline. Run locally on macOS.
# Usage: bash packaging/release-macos.sh build|draft|publish
# Requires DARKELF_SIGN_IDENTITY (Developer ID Application name or SHA-1)
# and DARKELF_NOTARY_PROFILE (existing local notarytool keychain profile).
set -euo pipefail
die() { echo "ERROR: $*" >&2; exit 1; }
need() { command -v "$1" >/dev/null || die "Missing command: $1"; }
[[ "$(uname -s)" == Darwin ]] || die "macOS required"
ROOT="$(cd "$(dirname "$0")/.." && pwd -P)"
cd "$ROOT"
for c in git python3 xcrun codesign spctl hdiutil shasum ditto; do need "$c"; done
[[ "$(git branch --show-current)" == main ]] || die "Use your main branch"
git diff --quiet && git diff --cached --quiet || die "Commit or stash tracked modifications first"
case "$(git remote get-url origin)" in
  git@github.com:Darkelf-Labs/Darkelf-BitTorrent.git|https://github.com/Darkelf-Labs/Darkelf-BitTorrent.git|https://github.com/Darkelf-Labs/Darkelf-BitTorrent|ssh://git@github.com/Darkelf-Labs/Darkelf-BitTorrent.git) ;;
  *) die "Unexpected origin";;
esac
COMMIT="$(git rev-parse HEAD)"
VERSION="$(python3 - <<'PY'
import re
from pathlib import Path
m=re.search(r'setApplicationVersion\("([0-9]+\.[0-9]+\.[0-9]+(?:-alpha)?)"\)', Path("src/main.cpp").read_text())
if not m: raise SystemExit("Unknown app version")
print(m.group(1))
PY
)"
TAG="v$VERSION"
NOTES="docs/releases/$TAG.md"
git ls-files --error-unmatch "$NOTES" >/dev/null 2>&1 || die "Commit versioned release notes first: $NOTES"
ARCH="$(uname -m)"
DEST="${DARKELF_RELEASE_ROOT:-$HOME/Desktop/Darkelf-BitTorrent-Releases}/$VERSION-notarized-$ARCH"
FILE="Darkelf-BitTorrent-$VERSION-macOS-$ARCH.dmg"
ZIP="${FILE%.dmg}-Finder-icon.zip"
verify_dmg() {
  codesign --verify --verbose=2 "$1"
  codesign -dv --verbose=4 "$1" 2>&1 | grep '^Authority=Developer ID Application:'
  xcrun stapler validate "$1"
  spctl --assess --type open --context context:primary-signature --verbose=4 "$1"
  hdiutil verify "$1"
}
release_notes() {
  python3 - "$NOTES" <<'PYNOTES'
import sys
from pathlib import Path
s=Path(sys.argv[1]).read_text()
old="""The local packaging pipeline produces an ad-hoc signed, non-notarized DMG.
Gatekeeper may restrict opening it. No Apple Developer ID or notarization is
claimed. Do not disable system security protections."""
new="""This macOS release uses a Developer ID Application signature, Hardened
Runtime, Apple notarization and stapled tickets for both the application and
the DMG. The production packaging command only emits release assets after
signature, ticket, Gatekeeper and checksum validation succeed. See the two
Apple notarization receipts included with the release."""
s=s.replace(old,new)
print(s.rstrip())
print("\n## macOS distribution verification\n")
print("The production artifact includes Apple notarization acceptance receipts for the app and the disk image. The app and disk image have stapled tickets. The separate Finder-icon ZIP preserves the standalone disk image's macOS icon metadata. Clean-system testing and third-party distribution obligations remain separate from notarization.")
PYNOTES
}
check_main() {
  git fetch origin main
  [[ "$(git rev-parse FETCH_HEAD)" == "$COMMIT" ]] || die "Build from exact remote main"
}
case "${1:-}" in
build)
  need brew
  need cmake
  need security
  ID="${DARKELF_SIGN_IDENTITY:?Set DARKELF_SIGN_IDENTITY to an installed Developer ID Application identity}"
  PROFILE="${DARKELF_NOTARY_PROFILE:?Set DARKELF_NOTARY_PROFILE to your existing notarytool Keychain profile}"
  [[ "$ID" != "-" ]] || die "Ad-hoc signing is forbidden"
  # Require a valid Developer ID Application identity with private key.
  python3 - "$ID" <<'PY'
import re, subprocess, sys
identity=sys.argv[1]
output=subprocess.check_output(["security","find-identity","-v","-p","codesigning"],text=True)
matches=re.findall(r'([A-Fa-f0-9]{40}) "(Developer ID Application: [^"]+)"',output)
if len([(sha,name) for sha,name in matches if identity==name or identity.lower()==sha.lower()])!=1:
    raise SystemExit("Select one valid Developer ID Application identity by exact name or SHA-1")
PY
  xcrun notarytool history --keychain-profile "$PROFILE" >/dev/null
  check_main
  [[ ! -e "$DEST" ]] || die "Release already exists: $DEST (rename to preserve it before rebuilding)"
  mkdir -p "$(dirname "$DEST")"
  WORK="$(mktemp -d "$(dirname "$DEST")/.notarize-$VERSION.XXXXXX")"
  echo "Build and notarization logs retained in $WORK"
  git clone --quiet --local --no-hardlinks "$ROOT" "$WORK/repo"
  git -C "$WORK/repo" checkout --quiet --detach "$COMMIT"
  cd "$WORK/repo"
  export DARKELF_ZIM_PREFIX="$(brew --prefix libzim)"
  test -f "$DARKELF_ZIM_PREFIX/include/zim/archive.h"
  QT="$(brew --prefix qtbase)"
  LT="$(brew --prefix libtorrent-rasterbar)"
  export PKG_CONFIG_PATH="$LT/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
  BUILD="$WORK/build"
  STAGE="$WORK/stage"
  OUT="$WORK/output"
  mkdir "$STAGE" "$OUT"
  cmake -S . -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DDARKELF_CORE_TESTS_ONLY=OFF \
    "-DCMAKE_PREFIX_PATH=$QT;$LT;$(brew --prefix)"
  cmake --build "$BUILD" --parallel 2
  ctest --test-dir "$BUILD" --output-on-failure --no-tests=error
  python3 tests/test_plugin_host.py
  APP="$STAGE/Darkelf BitTorrent.app"
  ditto "$BUILD/Darkelf BitTorrent.app" "$APP"
  test -s "$APP/Contents/Resources/plugin_host.py"
  cmp branding/darkelf-bittorrent.icns "$APP/Contents/Resources/darkelf-bittorrent.icns"
  [[ "$(plutil -extract CFBundleIconFile raw -o - "$APP/Contents/Info.plist")" == darkelf-bittorrent.icns ]]
  [[ "$(plutil -extract CFBundleIdentifier raw -o - "$APP/Contents/Info.plist")" == org.darkelflabs.bittorrent ]]
  [[ "$(plutil -extract CFBundleShortVersionString raw -o - "$APP/Contents/Info.plist")" == "${VERSION%-alpha}" ]]

  # Explicit QtBase plug-ins, rather than automatic discovery of unrelated
  # optional SVG/PDF/QML/virtual keyboard plug-ins from other Qt installs.
  PLUGINS=""
  for query in "$QT/bin/qtpaths" "$QT/bin/qtpaths6" "$QT/bin/qmake" "$QT/bin/qmake6"; do
    if [[ -x "$query" ]]; then
      if [[ "$(basename "$query")" == qmake* ]]; then
        candidate="$("$query" -query QT_INSTALL_PLUGINS 2>/dev/null || true)"
      else
        candidate="$("$query" --query QT_INSTALL_PLUGINS 2>/dev/null || true)"
      fi
      if [[ -f "$candidate/platforms/libqcocoa.dylib" ]]; then PLUGINS="$candidate"; break; fi
    fi
  done
  if [[ -z "$PLUGINS" ]]; then
    for candidate in "$QT/plugins" "$QT/share/qt/plugins" "$QT/share/qt6/plugins"; do
      if [[ -f "$candidate/platforms/libqcocoa.dylib" ]]; then PLUGINS="$candidate"; break; fi
    done
  fi
  [[ -n "$PLUGINS" ]] || die "Qt Cocoa plug-in missing"
  args=()
  for rel in platforms/libqcocoa.dylib tls/libqsecuretransportbackend.dylib \
    imageformats/libqgif.dylib imageformats/libqico.dylib imageformats/libqjpeg.dylib \
    styles/libqmacstyle.dylib networkinformation/libqscnetworkreachability.dylib; do
    if [[ -f "$PLUGINS/$rel" ]]; then
      target="$APP/Contents/PlugIns/$rel"
      mkdir -p "$(dirname "$target")"
      ditto "$PLUGINS/$rel" "$target"
      args+=("-executable=$target")
    fi
  done
  test -f "$APP/Contents/PlugIns/platforms/libqcocoa.dylib"
  test -f "$APP/Contents/PlugIns/tls/libqsecuretransportbackend.dylib" || die "Native HTTPS TLS plug-in missing"
  "$QT/bin/macdeployqt" "$APP" -always-overwrite -no-plugins "-libpath=$QT/lib" "${args[@]}"
  printf '[Paths]\nPlugins = PlugIns\n' > "$APP/Contents/Resources/qt.conf"
  python3 packaging/macos-libraries.py "$APP" "$(brew --prefix)"

  # Stage licensing evidence before signing.
  bash packaging/stage-licenses.sh "$APP"

  cmp branding/darkelf-bittorrent.icns "$APP/Contents/Resources/darkelf-bittorrent.icns"

  # All filesystem/dependency modifications must be complete before signing.
  # Sign actual nested Mach-O files, then nested code bundles, then app.
  python3 - "$APP" "$ID" <<'PY'
from pathlib import Path
import os, subprocess, sys
app=Path(sys.argv[1]); identity=sys.argv[2]
magics={bytes.fromhex(x) for x in ("feedface","cefaedfe","feedfacf","cffaedfe","cafebabe","bebafeca","cafebabf","bfbafeca")}
def macho(p):
    if p.is_symlink() or not p.is_file(): return False
    with p.open("rb") as f: return f.read(4) in magics
def sign(p):
    subprocess.check_call(["codesign","--force","--timestamp","--options","runtime","--sign",identity,str(p)])
files=[]; bundles=[]
for root,dirs,names in os.walk(app,followlinks=False):
    for name in names:
        p=Path(root)/name
        if macho(p): files.append(p)
    for name in dirs:
        p=Path(root)/name
        if not p.is_symlink() and p.suffix in {".framework",".app",".xpc",".appex",".plugin",".bundle"}:
            # Qt packs some resource-only bundles: sign actual code bundles only.
            if p.suffix==".framework" or any(macho(x) for x in p.rglob("*")):
                bundles.append(p)
for p in sorted(files,key=lambda x:len(x.parts),reverse=True): sign(p)
for p in sorted(bundles,key=lambda x:len(x.parts),reverse=True): sign(p)
sign(app)
PY
  codesign --verify --deep --strict --verbose=2 "$APP"
  codesign -dv --verbose=4 "$APP" 2>&1 | grep '^Authority=Developer ID Application:'
  codesign -dv --verbose=4 "$APP" 2>&1 | grep -E 'flags=.*runtime'
  notarize() {
    local item="$1" label="$2" receipt="$OUT/$2-notary.json" status id
    echo "Submitting $label to Apple notarization service..."
    if ! xcrun notarytool submit "$item" --keychain-profile "$PROFILE" --wait --output-format json > "$receipt"; then
      cat "$receipt" >&2
      die "Notary submission failed; see $receipt"
    fi
    id="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("id",""))' "$receipt")"
    status="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("status",""))' "$receipt")"
    [[ -n "$id" ]] || die "Apple did not return a submission ID"
    xcrun notarytool log "$id" --keychain-profile "$PROFILE" "$WORK/$label-notary-log.json"
    [[ "$status" == Accepted ]] || die "Apple notary status $status; see $WORK/$label-notary-log.json"
    echo "Accepted: $label ($id)"
  }
  # Staple the app itself so the installed app also retains the ticket.
  ditto -c -k --keepParent "$APP" "$WORK/app-for-notary.zip"
  notarize "$WORK/app-for-notary.zip" app
  xcrun stapler staple "$APP"
  xcrun stapler validate "$APP"
  codesign --verify --deep --strict --verbose=2 "$APP"
  spctl --assess --type execute --verbose=4 "$APP"

  mkdir "$STAGE/Notices"
  cp LICENSE THIRD_PARTY_NOTICES.md "$STAGE/Notices/"
  cp -R LICENSES "$STAGE/Notices/"
  ln -s /Applications "$STAGE/Applications"
  ICON="$WORK/repo/branding/darkelf-volume.icns"
  test -s "$ICON"
  SETFILE="$(xcrun --find SetFile)"
  # FinderInfo flags are stored as a big-endian 16-bit value at offset 8.
  has_custom_icon() {
    python3 - "$1" <<'ICONPY'
import subprocess, sys
raw = subprocess.check_output(
    ["/usr/bin/xattr", "-px", "com.apple.FinderInfo", sys.argv[1]], text=True)
data = bytes.fromhex(raw)
if len(data) != 32 or not (int.from_bytes(data[8:10], "big") & 0x0400):
    raise SystemExit("Missing custom Finder icon flag: " + sys.argv[1])
ICONPY
  }
  cp "$ICON" "$STAGE/.VolumeIcon.icns"
  MOUNT="$WORK/mount"
  RW="$WORK/writable.dmg"
  DMG="$OUT/$FILE"
  mkdir "$MOUNT"
  attached=0
  cleanup() {
    if [[ "$attached" == 1 ]]; then hdiutil detach "$MOUNT" || true; fi
  }
  trap cleanup EXIT
  hdiutil create -volname "Darkelf BitTorrent" -srcfolder "$STAGE" -fs HFS+ -format UDRW "$RW"
  hdiutil attach "$RW" -nobrowse -owners off -mountpoint "$MOUNT"
  attached=1
  cmp "$ICON" "$MOUNT/.VolumeIcon.icns"
  "$SETFILE" -a C "$MOUNT"
  has_custom_icon "$MOUNT"
  hdiutil detach "$MOUNT"
  attached=0
  hdiutil convert "$RW" -format UDZO -o "$DMG"
  hdiutil verify "$DMG"

  # Sign the completed image, submit it separately, then staple its ticket.
  codesign --force --timestamp --sign "$ID" --identifier org.darkelflabs.bittorrent.dmg "$DMG"
  codesign --verify --verbose=2 "$DMG"
  notarize "$DMG" dmg
  xcrun stapler staple "$DMG"
  verify_dmg "$DMG"

  # Apply Finder custom file icon using the existing disk art; the embedded
  # volume icon and notarized app survive even if a download strips xattrs.
  cat > "$WORK/set-file-icon.swift" <<'SWIFT'
import AppKit
import Foundation
guard CommandLine.arguments.count == 3,
      let icon = NSImage(contentsOfFile: CommandLine.arguments[2]),
      icon.isValid,
      NSWorkspace.shared.setIcon(icon, forFile: CommandLine.arguments[1], options: []) else {
    exit(1)
}
SWIFT
  xcrun swift "$WORK/set-file-icon.swift" "$DMG" "$ICON"
  has_custom_icon "$DMG"
  xattr -p com.apple.ResourceFork "$DMG" >/dev/null
  verify_dmg "$DMG"

  # Inspect the final mounted compressed, signed, and stapled image.
  mkdir -p "$MOUNT"
  hdiutil attach "$DMG" -readonly -nobrowse -owners off -mountpoint "$MOUNT"
  attached=1
  cmp "$ICON" "$MOUNT/.VolumeIcon.icns"
  has_custom_icon "$MOUNT"
  mounted_app="$MOUNT/Darkelf BitTorrent.app"
  cmp branding/darkelf-bittorrent.icns "$mounted_app/Contents/Resources/darkelf-bittorrent.icns"
  codesign --verify --deep --strict --verbose=2 "$mounted_app"
  xcrun stapler validate "$mounted_app"
  spctl --assess --type execute --verbose=4 "$mounted_app"
  hdiutil detach "$MOUNT"
  attached=0
  trap - EXIT

  # Optional ZIP carries Finder resource-fork metadata through downloads.
  mkdir "$WORK/zip-stage" "$WORK/zip-check"
  ditto --rsrc "$DMG" "$WORK/zip-stage/$FILE"
  ditto -c -k --rsrc --sequesterRsrc "$WORK/zip-stage" "$OUT/$ZIP"
  ditto -x -k --rsrc "$OUT/$ZIP" "$WORK/zip-check"
  EXTRACTED="$(python3 - "$WORK/zip-check" "$FILE" <<'ZIP_PY'
from pathlib import Path
import sys
matches = [p for p in Path(sys.argv[1]).rglob(sys.argv[2])
           if p.is_file() and "__MACOSX" not in p.parts]
if len(matches) != 1:
    raise SystemExit("Expected exactly one DMG in extracted Finder-icon ZIP")
print(matches[0])
ZIP_PY
)"
  cmp "$DMG" "$EXTRACTED"
  has_custom_icon "$EXTRACTED"
  xattr -p com.apple.ResourceFork "$EXTRACTED" >/dev/null
  xcrun stapler validate "$EXTRACTED"
  # Checksums only after all modifications, signing and stapling.
  git archive --format=tar.gz --prefix=Darkelf-BitTorrent-source/ HEAD > "$OUT/source-${COMMIT:0:12}.tar.gz"
  printf '%s\n' "$COMMIT" > "$OUT/commit.txt"
  brew list --versions > "$OUT/installed-packages.txt"
  release_notes > "$OUT/RELEASE_NOTES.md"
  (cd "$OUT"; shasum -a 256 "$FILE" "$ZIP" source-*.tar.gz commit.txt installed-packages.txt RELEASE_NOTES.md app-notary.json dmg-notary.json > SHA256SUMS; shasum -a 256 -c SHA256SUMS)
  bash packaging/package_reader.sh "$OUT" "$VERSION" "${DARKELF_SOURCES:-$HOME/Desktop/Darkelf-Licensing-Audit/sources}"
  ditto --rsrc "$OUT" "$DEST"
  (cd "$DEST"; shasum -a 256 -c SHA256SUMS)
  has_custom_icon "$DEST/$FILE"
  xattr -p com.apple.ResourceFork "$DEST/$FILE" >/dev/null
  verify_dmg "$DEST/$FILE"
  echo "Developer ID signed, notarized, stapled, Gatekeeper assessed: $DEST/$FILE"
  echo "Still required: clean-system install test and third-party distribution license review."
  ;;
draft|publish)
  need gh
  check_main
  [[ -f "$DEST/commit.txt" && "$(cat "$DEST/commit.txt")" == "$COMMIT" ]] || die "Build the notarized DMG from this commit first"
  (cd "$DEST"; shasum -a 256 -c SHA256SUMS)
  release_notes | cmp - "$DEST/RELEASE_NOTES.md"
  python3 - "$DEST/app-notary.json" "$DEST/dmg-notary.json" <<'PY'
import json,sys
for path in sys.argv[1:]:
    with open(path) as f: receipt=json.load(f)
    if receipt.get("status")!="Accepted" or not receipt.get("id"):
        raise SystemExit("Unaccepted notarization: "+path)
PY
  verify_dmg "$DEST/$FILE"
  gh auth status
  repo=Darkelf-Labs/Darkelf-BitTorrent
  if gh release view "$TAG" --repo "$repo" >/dev/null 2>&1; then die "Release already exists; do not overwrite"; fi
  [[ -z "$(git ls-remote --tags origin "refs/tags/$TAG")" ]] || die "Tag already exists"
  [[ "$(git ls-remote origin refs/heads/main | cut -f1)" == "$COMMIT" ]] || die "Remote main does not match artifact"
  options=()
  if [[ "$1" == draft ]]; then
    options+=(--draft)
  else
    printf 'Publish signed %s after clean-system and corresponding-source checks? [yes/no] ' "$TAG"
    read -r answer
    [[ "$answer" == yes ]] || die "Publication cancelled"
    if [[ "$VERSION" != *-alpha ]]; then options+=(--latest); fi
  fi
  if [[ "$VERSION" == *-alpha ]]; then options+=(--prerelease); fi
  gh release create "$TAG" --repo "$repo" --target "$COMMIT" \
    "${options[@]}" --title "Darkelf BitTorrent $VERSION" --notes-file "$DEST/RELEASE_NOTES.md" \
    "$DEST/$FILE" "$DEST/$ZIP" "$DEST"/*.whl "$DEST/Darkelf-BitTorrent-Third-Party-Source.tar.gz" "$DEST"/source-*.tar.gz "$DEST/commit.txt" \
    "$DEST/installed-packages.txt" "$DEST/SHA256SUMS" "$DEST/app-notary.json" \
    "$DEST/dmg-notary.json" "$DEST/RELEASE_NOTES.md"
  if [[ "$1" == draft ]]; then
    echo "Draft created. Publish only after clean-system and bundled-license checks."
  else
    echo "===== RELEASE PUBLISHED ====="
  fi
  ;;
*) echo "Usage: bash packaging/release-macos.sh build|draft|publish"; exit 2 ;;
esac
