#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-3.0-only
set -euo pipefail
out="$1"
version="$2"
src="$3"
file="Darkelf-BitTorrent-$version-macOS-arm64.dmg"
tmp="$(mktemp -d)"
cleanup(){
  if [[ "$attached" == 1 ]]; then hdiutil detach "$mount" || return 1; fi
  if [[ -n "$tmp" && "$tmp" != / ]]; then rm -rf -- "$tmp"; fi
}
mount="$tmp/disk"
mkdir "$mount"
attached=0
trap cleanup EXIT
hdiutil attach "$out/$file" -readonly -nobrowse -mountpoint "$mount"
attached=1
app="$mount/Darkelf BitTorrent.app"
cmp branding/darkelf-volume.icns "$mount/.VolumeIcon.icns"
[[ "$(xcrun GetFileInfo -ac "$mount")" == 1 ]]
[[ "$(xcrun GetFileInfo -ac "$out/$file")" == 1 ]]
xattr -p com.apple.ResourceFork "$out/$file" >/dev/null
[[ "$(plutil -extract CFBundleShortVersionString raw -o - "$app/Contents/Info.plist")" == "$version" ]]
otool -L "$app/Contents/MacOS/Darkelf BitTorrent" | grep -E '@(rpath|loader_path|executable_path)/.*libzim.*dylib'
ditto -c -k --sequesterRsrc --keepParent "$app" "$tmp/application.zip"
hdiutil detach "$mount"
attached=0
ditto -x -k "$tmp/application.zip" "$tmp/unpacked"
app="$tmp/unpacked/Darkelf BitTorrent.app"
codesign --verify --deep --strict "$app"
xcrun stapler validate "$app"
spctl --assess --type execute "$app"
cmp branding/darkelf-bittorrent.icns "$app/Contents/Resources/darkelf-bittorrent.icns"
python3 - "$app" "$src" "$out" <<'PY'
from pathlib import Path
import json,sys,tarfile,subprocess
app,src,out=map(Path,sys.argv[1:])
frameworks=app/'Contents/Frameworks'
lic=app/'Contents/Resources/Licensing'
manifest=Path('licensing/manifests/corresponding-source-manifest.json')
if manifest.read_bytes()!=(lic/'SOURCE_MANIFEST.json').read_bytes():raise SystemExit('Stale dependency manifest')
for package in ('libzim','xapian'):
    if not any(frameworks.glob('lib'+package.removeprefix('lib')+'*.dylib')):raise SystemExit('Missing bundled '+package)
    if not (lic/'ThirdParty'/package).is_dir():raise SystemExit('Missing notices for '+package)
for p in [app/'Contents/MacOS/Darkelf BitTorrent',*frameworks.rglob('*.dylib')]:
    deps=subprocess.check_output(['otool','-L',p],text=True)
    if '/opt/homebrew/' in deps or '/usr/local/' in deps:raise SystemExit('External dependency in '+str(p))
with tarfile.open(out/'Darkelf-BitTorrent-Third-Party-Source.tar.gz','x:gz',compresslevel=1) as tar:
    tar.add(manifest,arcname=manifest.name)
    for record in json.loads(manifest.read_text()):
        name=record['local_archive']
        if name!=Path(name).name or (src/name).is_symlink():raise SystemExit('Unexpected archive path')
        tar.add(src/name,arcname='sources/'+name)
        formula=Path('licensing')/record['formula']
        tar.add(formula,arcname=str(formula))
PY
python3 packaging/make_wheel.py "$version" "$tmp/application.zip" "$out"
python3 -m venv "$tmp/verify"
"$tmp/verify/bin/python" -m pip install --no-index --no-deps "$out"/*.whl
"$tmp/verify/bin/python" -c 'from darkelf_bittorrent import main; from darkelf_bittorrent.payload import VERSION; import sys; assert VERSION==sys.argv[1]' "$version"
(cd "$out"; shasum -a 256 "$file" *.zip *.tar.gz *.whl commit.txt installed-packages.txt RELEASE_NOTES.md app-notary.json dmg-notary.json > SHA256SUMS; shasum -a 256 -c SHA256SUMS)
"$tmp/verify/bin/python" - "$app" <<'PYVERIFY'
import sys
from pathlib import Path
from darkelf_bittorrent import verify
verify(Path(sys.argv[1]))
PYVERIFY
echo "Application payload, library bundle, mounted volume icon and wheel verified."
