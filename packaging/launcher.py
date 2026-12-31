# SPDX-License-Identifier: LGPL-3.0-only
"""Launch a verified private copy of the Apple Silicon application."""
from pathlib import Path
import hashlib,os,plistlib,subprocess,tempfile

def main():
    from .payload import VERSION, SHA256
    source=Path(__file__).with_name('application.zip')
    if hashlib.sha256(source.read_bytes()).hexdigest()!=SHA256:
        raise SystemExit('Damaged application payload. Reinstall darkelf-bittorrent.')
    folder=Path.home()/'Library/Application Support/DarkelfLauncher'/VERSION
    folder.mkdir(mode=0o700,parents=True,exist_ok=True)
    dest=folder/SHA256
    if not (dest/'Darkelf BitTorrent.app').exists():
        with tempfile.TemporaryDirectory(dir=folder) as temp:
            subprocess.run(['/usr/bin/ditto','-x','-k',source,temp],check=True)
            extracted=Path(temp)/'Darkelf BitTorrent.app'
            verify(extracted)
            dest.mkdir(exist_ok=True)
            try: extracted.rename(dest/extracted.name)
            except OSError:
                if not (dest/extracted.name).is_dir():raise
    app=dest/'Darkelf BitTorrent.app'
    verify(app)
    subprocess.run(['/usr/bin/open',app],check=True)

def verify(app):
    from .payload import VERSION
    with (app/'Contents/Info.plist').open('rb') as f: meta=plistlib.load(f)
    if meta['CFBundleIdentifier']!='org.darkelflabs.bittorrent' or meta['CFBundleShortVersionString']!=VERSION:
        raise SystemExit('Unexpected Darkelf application identity')
    subprocess.run(['/usr/bin/codesign','--verify','--deep','--strict','-R=anchor apple generic and certificate leaf[subject.OU] = "C7352X2Z2S" and identifier "org.darkelflabs.bittorrent"',app],check=True)
    subprocess.run(['/usr/sbin/spctl','--assess','--type','execute',app],check=True)
