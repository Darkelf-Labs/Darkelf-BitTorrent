# SPDX-License-Identifier: LGPL-3.0-only
"""Capture actual installed Ubuntu runtime package records for SBOM cataloging.

This is a build-runner dependency snapshot, not an installed-user inventory.
No apt install/update, network calls or downloaded binary execution here.
"""
import argparse
import json
from pathlib import Path
import shutil


def paragraphs(text):
    return [s.strip() for s in text.split("\n\n") if s.strip()]


def fields(paragraph):
    result = {}
    for line in paragraph.splitlines():
        if line[:1].isspace():
            continue
        key, sep, value = line.partition(":")
        if sep:
            result[key] = value.strip()
    return result


def key(record):
    return (record["Package"], record["Architecture"], record["Version"])


def version_key(version):
    return (version.package.name.split(":", 1)[0],
            version.architecture, version.version)


def installed_closure(roots):
    """Walk required dependency alternatives satisfied on this actual runner.

    Include all currently installed satisfying alternatives (conservative).
    Never substitute a candidate version for an installed one.
    """
    queue = list(roots)
    seen = set()
    while queue:
        version = queue.pop()
        ident = version_key(version)
        if ident in seen:
            continue
        seen.add(ident)
        for group in version.get_dependencies("Depends", "PreDepends"):
            targets = [target for alternative in group.or_dependencies
                       for target in alternative.installed_target_versions]
            if not targets:
                raise ValueError(f"Unsatisfied installed dependency: {ident}: {group}")
            queue.extend(targets)
    return seen


def select_status(raw, selected):
    matches = {}
    for paragraph in paragraphs(raw):
        record = fields(paragraph)
        if record.get("Status") != "install ok installed":
            continue
        ident = key(record)
        if ident in selected:
            if ident in matches:
                raise ValueError(f"Duplicate installed record: {ident}")
            matches[ident] = paragraph
    missing = selected - matches.keys()
    if missing or not matches:
        raise ValueError(f"Missing installed package records: {sorted(missing)}")
    return "\n\n".join(matches[k] for k in sorted(matches)) + "\n\n"


def prepare(work):
    # Ubuntu system Python owns the python3-apt bindings.
    import apt
    import apt_pkg
    stage = work / "deb"
    out = work / "output"
    scan = work / "linux-runtime-scan"
    if scan.exists() or scan.is_symlink():
        raise ValueError("Use a fresh packaging workspace")
    control = fields((stage / "DEBIAN/control").read_text(encoding="utf-8"))
    cache = apt.Cache()
    roots = []
    declared = control["Depends"]
    for group in apt_pkg.parse_depends(declared, False):
        matches = []
        for name, version, op in group:
            if name in cache:
                candidate = cache[name].installed
                if candidate and (not op or apt_pkg.check_dep(candidate.version, op, version)):
                    matches.append(candidate)
        if not matches:
            raise ValueError(f"No installed package satisfies declared dependency: {group}")
        roots.extend(matches)
    if not roots:
        raise ValueError("No declared runtime dependencies")
    selected = installed_closure(roots)
    raw = Path("/var/lib/dpkg/status").read_text(encoding="utf-8")
    status = select_status(raw, selected)
    # Scan actual staged files plus selected authentic dpkg status paragraphs.
    # The package database is for analysis only; it is NOT shipped in the DEB.
    shutil.copytree(stage, scan, symlinks=True)
    (scan / "var/lib/dpkg").mkdir(parents=True)
    (scan / "var/lib/dpkg/status").write_text(status, encoding="utf-8")
    (scan / "etc").mkdir(exist_ok=True)
    shutil.copyfile("/etc/os-release", scan / "etc/os-release")
    (out / "linux-runtime-dpkg-status.txt").write_text(status, encoding="utf-8")
    shutil.copyfile("/etc/os-release", out / "linux-runtime-os-release.txt")
    info = {
        "schema": "darkelf-linux-runtime/v1",
        "scope": "Installed Depends and PreDepends closure of staged DEB on build runner",
        "declared_depends": declared,
        "roots": [dict(zip(("name", "architecture", "version"), k))
                  for k in sorted({version_key(v) for v in roots})],
        "packages": [dict(zip(("name", "architecture", "version"), k))
                     for k in sorted(selected)],
        "limitations": [
            "Not an inventory of packages installed on an end-user computer.",
            "Includes every installed satisfying alternative conservatively.",
            "Optional dependencies and externally installed plugins are not covered."
        ],
    }
    (out / "linux-runtime-packages.json").write_text(
        json.dumps(info, indent=2) + "\n", encoding="utf-8")
    print(f"Captured {len(selected)} installed runtime packages")


def all_components(components):
    for c in components:
        yield c
        yield from all_components(c.get("components", []))


def verify(out):
    """Fail if Syft omitted any package from the captured dependency snapshot."""
    from urllib.parse import unquote, parse_qs
    evidence = json.loads((out / "linux-runtime-packages.json").read_text(encoding="utf-8"))
    if evidence.get("schema") != "darkelf-linux-runtime/v1":
        raise ValueError("Invalid runtime package evidence")
    expected = {(p["name"], p["architecture"], p["version"])
                for p in evidence["packages"]}
    if not expected:
        raise ValueError("Empty runtime package inventory")
    snapshot = (out / "linux-runtime-dpkg-status.txt").read_text(encoding="utf-8")
    actual = {key(fields(p)) for p in paragraphs(snapshot)}
    if actual != expected:
        raise ValueError("Runtime status inventory mismatch")
    bom = json.loads((out / "sbom.cdx.json").read_text(encoding="utf-8"))
    if bom.get("bomFormat") != "CycloneDX":
        raise ValueError("Expected CycloneDX SBOM")
    found = set()
    for component in all_components(bom.get("components", [])):
        purl = component.get("purl", "")
        if not purl.startswith("pkg:deb/"):
            continue
        uri, _, query = purl.partition("?")
        name_version = uri.rsplit("/", 1)[-1]
        name, sep, version = name_version.partition("@")
        if not sep:
            continue
        arch = parse_qs(query).get("arch", [])
        if len(arch) != 1:
            continue
        name, version = unquote(name), unquote(version)
        if component.get("name") == name and component.get("version") == version:
            found.add((name, arch[0], version))
    missing = expected - found
    if missing:
        raise ValueError(f"SBOM omitted {len(missing)} installed dependency identities: {sorted(missing)}")
    print(f"Verified all {len(expected)} recorded runtime package identities in SBOM")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=("prepare", "verify"))
    parser.add_argument("path", type=Path)
    args = parser.parse_args()
    try:
        (prepare if args.command == "prepare" else verify)(args.path)
    except (OSError, ValueError, KeyError, TypeError, ImportError) as exc:
        parser.exit(1, f"Linux runtime SBOM: {exc}\n")


if __name__ == "__main__":
    main()
