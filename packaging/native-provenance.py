# SPDX-License-Identifier: LGPL-3.0-only
"""Trace bundled native binaries to installed package receipts, not guesses."""
import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import tarfile

MACHO = {bytes.fromhex(m) for m in (
    "feedface", "cefaedfe", "feedfacf", "cffaedfe",
    "cafebabe", "bebafeca", "cafebabf", "bfbafeca")}
SCOPE = {
    "macos": ("dmg/Darkelf BitTorrent.app", "Darkelf BitTorrent.app",
              "Contents/MacOS/Darkelf BitTorrent"),
    "windows": ("payload", "payload", "Darkelf BitTorrent.exe")
}


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for part in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(part)
    return h.hexdigest()


def native(path, platform):
    if path.is_symlink() or not path.is_file():
        return False
    if platform == "windows":
        # Detect PE files even when the extension is nonstandard.
        with path.open("rb") as stream:
            if stream.read(2) != b"MZ":
                return False
            stream.seek(60)
            offset = int.from_bytes(stream.read(4), "little")
            if offset < 64 or offset > path.stat().st_size - 4:
                return False
            stream.seek(offset)
            return stream.read(4) == b"PE\0\0"
    with path.open("rb") as stream:
        return stream.read(4) in MACHO


def uuids(path):
    # UUID is retained across install_name_tool relocation and ad-hoc signing.
    # It is corroborating build identity, not a cryptographic authenticity check.
    result = subprocess.run(
        ["dwarfdump", "--uuid", str(path)], capture_output=True,
        text=True, check=False)
    if result.returncode:
        return frozenset()
    return frozenset((m[0].lower(), m[1]) for m in re.findall(
        r"UUID: ([0-9A-Fa-f-]{36}) \(([^)]+)\)", result.stdout))


def compare(target, source, platform):
    if digest(target) == digest(source):
        return "sha256-equal"
    if platform == "macos":
        a, b = uuids(target), uuids(source)
        if a and a == b:
            return "same-macho-uuid-and-architecture"
    return None


def pacman_fields(path):
    fields = {}
    for paragraph in path.read_text(encoding="utf-8").strip().split("\n\n"):
        lines = paragraph.splitlines()
        if lines and re.fullmatch(r"%[A-Z0-9_]+%", lines[0]):
            fields[lines[0][1:-1]] = lines[1:]
    return fields


def safe_relative(name):
    p = PurePosixPath(name)
    if p.is_absolute() or ".." in p.parts or "\\" in name or ":" in name:
        raise ValueError(f"Unsafe package path: {name}")
    return p


def brew_index(root, wanted):
    index = defaultdict(list)
    for formula in sorted(root.iterdir()):
        if not formula.is_dir() or formula.is_symlink():
            continue
        for keg in sorted(formula.iterdir()):
            receipt = keg / "INSTALL_RECEIPT.json"
            definitions = sorted((keg / ".brew").glob("*.rb"))
            if not keg.is_dir() or keg.is_symlink() or not receipt.is_file() or not definitions:
                continue
            package = {"name": formula.name, "version": keg.name, "ecosystem": "homebrew"}
            for path in keg.rglob("*"):
                if path.name not in wanted or not path.is_file():
                    continue
                source = path.resolve()
                if not source.is_relative_to(keg.resolve()) or not native(source, "macos"):
                    continue
                index[path.name].append((source, package, keg,
                                         [receipt, *definitions]))
    return index


def windows_index(root, wanted):
    index = defaultdict(list)
    db = root / "var/lib/pacman/local"
    for desc in sorted(db.glob("*/desc")):
        package = pacman_fields(desc)
        names, versions = package.get("NAME", []), package.get("VERSION", [])
        if len(names) != 1 or len(versions) != 1:
            continue
        files = desc.parent / "files"
        if not files.is_file():
            continue
        info = {"name": names[0], "version": versions[0], "ecosystem": "alpm",
                "licenses": package.get("LICENSE", [])}
        for entry in pacman_fields(files).get("FILES", []):
            if not entry.startswith("ucrt64/") or entry.endswith("/"):
                continue
            rel = safe_relative(entry)
            if rel.name.lower() not in wanted:
                continue
            source = root.joinpath(*rel.parts).resolve()
            if not source.is_relative_to(root.resolve()) or not native(source, "windows"):
                continue
            index[rel.name.lower()].append((source, info, desc.parent, [desc]))
    return index


def choose(target, candidates, platform):
    matches = []
    for source, info, owner, records in candidates:
        method = compare(target, source, platform)
        if method:
            matches.append((source, info, owner, records, method))
    if not matches:
        return None, "no-matching-installed-binary"
    # Multiple alias paths within the same installed package are fine.
    identities = {(m[1]["name"], m[1]["version"], m[1]["ecosystem"]) for m in matches}
    if len(identities) != 1:
        return None, "ambiguous-package-ownership"
    # Prefer full byte equality over UUID evidence.
    matches.sort(key=lambda m: (m[-1] != "sha256-equal", str(m[0])))
    return matches[0], None


def prepare(platform, work, root):
    stage_rel, stage_name, main_rel = SCOPE[platform]
    stage = work / stage_rel
    scan = work / f"{platform}-native-scan"
    metadata = work / f"{platform}-native-metadata"
    out = work / "output"
    if not stage.is_dir() or scan.exists() or metadata.exists():
        raise ValueError("Missing staged package or existing scan directory")
    binaries = sorted(p for p in stage.rglob("*") if native(p, platform))
    if not binaries:
        raise ValueError("No native binaries in staged payload")
    key = (lambda p: p.name) if platform == "macos" else (lambda p: p.name.lower())
    wanted = {key(p) for p in binaries}
    index = brew_index(root, wanted) if platform == "macos" else windows_index(root, wanted)
    metadata.mkdir()
    rows = []
    for p in binaries:
        relative = p.relative_to(stage).as_posix()
        row = {"path": relative, "sha256": digest(p)}
        # Verify the project executable against the binary actually built.
        if relative == main_rel:
            built = work / "build" / stage_name / main_rel if platform == "macos" else work / "build" / main_rel
            method = compare(p, built, platform) if built.is_file() else None
            if method:
                row.update(status="project-binary", method=method)
                rows.append(row)
                continue
        match, reason = choose(p, index.get(key(p), []), platform)
        if match is None:
            row.update(status="unresolved", reason=reason)
        else:
            source, info, owner, records, method = match
            row.update(status="mapped", method=method, package=info,
                       source_path=source.relative_to(root.resolve()).as_posix(),
                       source_sha256=digest(source))
            for record in records:
                if platform == "macos":
                    rel = Path("Cellar") / record.relative_to(root)
                else:
                    rel = Path("var/lib/pacman/local") / owner.name / record.name
                destination = metadata / rel
                destination.parent.mkdir(parents=True, exist_ok=True)
                if not destination.exists():
                    shutil.copyfile(record, destination)
        rows.append(row)
    # Preserve the staged tree unchanged; dependencies' package-manager receipts
    # exist only in the scan directory and the audit evidence archive.
    shutil.copytree(metadata, scan)
    shutil.copytree(stage, scan / stage_name, symlinks=True)
    with tarfile.open(out / "native-package-metadata.tar.gz", "w:gz") as archive:
        for p in sorted(metadata.rglob("*")):
            if p.is_file():
                archive.add(p, arcname=p.relative_to(metadata).as_posix(), recursive=False)
    report = {
        "schema": "darkelf-native-provenance/v1", "platform": platform,
        "source_commit": (out / "commit.txt").read_text(encoding="utf-8").strip(),
        "payload_scope": stage_rel, "binaries": rows,
        "limitations": [
            "Only bundled native payload files are inventoried, not optional plugins or operating system libraries.",
            "Mach-O UUID correspondence is deployment provenance, not a signature or proof of source integrity.",
            "MSYS2 ALPM packages are not Arch Linux packages; no Arch distribution identity is assigned.",
            "Modified Windows files without an exact source match remain unresolved.",
            "Package detection does not establish vulnerability feed coverage."
        ]
    }
    (out / "native-provenance.json").write_text(
        json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Native binaries: {len(rows)}, mapped: {sum(r['status']=='mapped' for r in rows)}, "
          f"unresolved: {sum(r['status']=='unresolved' for r in rows)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform", choices=SCOPE)
    parser.add_argument("work", type=Path)
    parser.add_argument("package_root", type=Path)
    args = parser.parse_args()
    try:
        prepare(args.platform, args.work.resolve(), args.package_root.resolve())
    except (OSError, ValueError, KeyError, TypeError) as exc:
        parser.exit(1, f"Native provenance: {exc}\n")


if __name__ == "__main__":
    main()
