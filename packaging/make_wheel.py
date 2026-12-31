# SPDX-License-Identifier: LGPL-3.0-only
import base64,csv,hashlib,io,sys,zipfile
from pathlib import Path

def make(version,payload,folder):
    stem='darkelf_bittorrent-'+version
    meta=stem+'.dist-info/'
    tag='py3-none-macosx_27_0_arm64'
    name=folder/(stem+'-'+tag+'.whl')
    data=payload.read_bytes()
    url='https://github.com/Darkelf-Labs/Darkelf-BitTorrent'
    files={
        'darkelf_bittorrent/application.zip':data,
        'darkelf_bittorrent/__init__.py':Path('packaging/launcher.py').read_bytes(),
        'darkelf_bittorrent/payload.py':f'VERSION={version!r}\nSHA256="{hashlib.sha256(data).hexdigest()}"\n'.encode(),
        meta+'WHEEL':f'Wheel-Version: 1.0\nGenerator: Darkelf\nRoot-Is-Purelib: false\nTag: {tag}\n'.encode(),
        meta+'entry_points.txt':b'[console_scripts]\ndarkelf-bittorrent = darkelf_bittorrent:main\n',
        meta+'licenses/GPL-3.0-only.txt':Path('LICENSES/GPL-3.0-only.txt').read_bytes(),
        meta+'licenses/LGPL-3.0-only.txt':Path('LICENSES/LGPL-3.0-only.txt').read_bytes(),
        meta+'METADATA':f"""Metadata-Version: 2.4
Name: darkelf-bittorrent
Version: {version}
Summary: Darkelf BitTorrent desktop client and offline ZIM reader for Apple Silicon
Requires-Python: >=3.10
License-Expression: GPL-3.0-only
License-File: GPL-3.0-only.txt
License-File: LGPL-3.0-only.txt
Project-URL: Source, {url}
Project-URL: Corresponding source, {url}/releases/tag/v{version}
Description-Content-Type: text/markdown

# Darkelf BitTorrent {version}

For Apple Silicon running macOS 27 or later. Run `darkelf-bittorrent` after installation.
The launcher checks the packaged app and its Developer ID signature before opening.
This combined package includes the libzim offline reader. Darkelf source remains LGPL-3.0-only.
[Source archives, dependency sources and checksums]({url}/releases/tag/v{version}).
""".encode()}
    record=io.StringIO()
    writer=csv.writer(record)
    with zipfile.ZipFile(name,'x',compression=zipfile.ZIP_DEFLATED) as z:
        for path,content in files.items():
            z.writestr(path,content)
            h=base64.urlsafe_b64encode(hashlib.sha256(content).digest()).decode().rstrip('=')
            writer.writerow([path,'sha256='+h,len(content)])
        writer.writerow([meta+'RECORD','',''])
        z.writestr(meta+'RECORD',record.getvalue())
    with zipfile.ZipFile(name) as z:
        if z.testzip() or z.read('darkelf_bittorrent/application.zip')!=data:raise SystemExit('Invalid wheel')
    return name
if __name__=='__main__': print(make(sys.argv[1],Path(sys.argv[2]),Path(sys.argv[3])))
