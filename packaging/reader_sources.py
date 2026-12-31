# SPDX-License-Identifier: LGPL-3.0-only
"""Collect sources for the installed Homebrew libzim dependency tree."""
import hashlib,json,os,re,shutil,subprocess,sys,tarfile,tempfile
from pathlib import Path

root=Path('licensing')
manifest=root/'manifests/corresponding-source-manifest.json'
sources=Path(sys.argv[1]).resolve()
records=json.loads(manifest.read_text())
byname={x['package']:x for x in records}
def out(*args):
    return subprocess.check_output(args,text=True).strip()
def digest(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def check(cond,msg):
    if not cond:raise SystemExit(msg)
def collect(name):
    keg=Path(out('brew','--prefix',name)).resolve()
    version=keg.name
    if name in byname:
        check(byname[name]['installed_version']==version,f'{name} {version} differs from the manifest. Refresh its source evidence.')
        return
    formula=keg/'.brew'/(name+'.rb')
    info=json.loads(out('brew','info','--json=v2',name))['formulae'][0]
    stable=info['urls']['stable']
    expected=stable['checksum']
    check(version==info['versions']['stable']+('_'+str(info['revision']) if info['revision'] else ''),f'Homebrew version drift for {name}')
    check(expected and expected in formula.read_text(),f'Cannot match installed formula for {name}')
    if name in ('libzim','xapian'):
        check(info['license'] in ('GPL-2.0-or-later','GPL-3.0-or-later'),f'Review {name} license before proceeding')
    subprocess.run(['brew','fetch','--build-from-source',name],check=True)
    cache=Path(out('brew','--cache','--build-from-source',name))
    check(cache.is_file() and digest(cache)==expected,'Source checksum mismatch for '+name)
    archive=sources/cache.name
    if not archive.exists():shutil.copyfile(cache,archive)
    check(digest(archive)==expected,'Local archive mismatch for '+name)
    prov=root/'build-provenance'/name/version
    (prov/'.brew').mkdir(parents=True,exist_ok=True)
    shutil.copyfile(formula,prov/'.brew'/formula.name)
    receipt=json.loads((keg/'INSTALL_RECEIPT.json').read_text())
    # Keep only build fields, excluding local user paths.
    receipt={k:receipt[k] for k in ('built_as_bottle','poured_from_bottle','compiler','arch','runtime_dependencies','used_options','homebrew_version') if k in receipt}
    (prov/'INSTALL_RECEIPT.json').write_text(json.dumps(receipt,indent=2)+'\n')
    notices=root/'third-party'/name
    notices.mkdir(parents=True,exist_ok=True)
    with tarfile.open(archive) as tar:
        for entry in tar:
            path=Path(entry.name)
            if entry.isfile() and len(path.parts)<=3 and re.match(r'^(copying|licen[cs]e|notice|copyright)([._-].*)?$',path.name,re.I):
                if entry.size<2000000:
                    (notices/('_'.join(path.parts[1:]) or path.name)).write_bytes(tar.extractfile(entry).read())
    check(any(p.stat().st_size for p in notices.iterdir() if p.is_file()),'Missing upstream notices for '+name)
    patches=bool(re.search(r'^\s*(patch\b|resource\s|inreplace\b)',formula.read_text(),re.M))
    if patches:print('REVIEW Homebrew changes and additional sources:',formula)
    records.append(dict(package=name,installed_version=version,source_url=stable['url'],expected_sha256=expected,
        local_archive=archive.name,source_checksum_verified=True,patch_review_required=patches,formula=str((prov/'.brew'/formula.name).relative_to(root))))
    byname[name]=records[-1]

for name in dict.fromkeys(['libzim','xapian']+out('brew','deps','--installed','libzim').splitlines()):
    collect(name)
manifest.write_text(json.dumps(records,indent=2,ensure_ascii=False)+'\n')
