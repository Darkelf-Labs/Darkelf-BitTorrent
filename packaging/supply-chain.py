# SPDX-License-Identifier: LGPL-3.0-only
"""Record release-preview contents and verify artifact checksums.
No secrets, network access, signing keys, or system-wide scan.
"""
import argparse
import datetime as dt
import hashlib
import json
import os
from pathlib import Path
import re

PLATFORMS = {
    "macos": ("dmg/Darkelf BitTorrent.app", "*.dmg"),
    "windows": ("payload", "*.exe"),
    "linux": ("deb", "*.deb"),
}
CHECKSUMS = "SHA256SUMS"

def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()

def write_json(path, data):
    path.write_text(json.dumps(data, indent=2, sort_keys=True) + "\n", encoding="utf-8")

def file_inventory(root):
    if not root.is_dir() or root.is_symlink():
        raise ValueError(f"Invalid package staging directory: {root}")
    result = []
    for directory, dirs, files in os.walk(root, followlinks=False):
        parent = Path(directory)
        for name in sorted(dirs + files):
            p = parent / name
            relative = p.relative_to(root).as_posix()
            if p.is_symlink():
                # Never follow a symlink into the runner's host filesystem.
                target = os.readlink(p)
                if not p.resolve().is_relative_to(root.resolve()):
                    raise ValueError(f"External symlink in payload: {relative}")
                result.append({"path": relative, "kind": "symlink", "target": target})
            elif p.is_file():
                result.append({"path": relative, "kind": "file",
                               "size": p.stat().st_size, "sha256": sha256(p)})
    if not any(item["kind"] == "file" for item in result):
        raise ValueError("Empty staged payload")
    return sorted(result, key=lambda item: item["path"])

def output_files(out):
    if not out.is_dir() or out.is_symlink():
        raise ValueError("Invalid output directory")
    files = {}
    for p in out.iterdir():
        if p.name == CHECKSUMS:
            continue
        if not p.is_file() or p.is_symlink():
            raise ValueError(f"Unexpected staged output: {p.name}")
        if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.+-]*", p.name):
            raise ValueError(f"Unsupported output filename: {p.name}")
        files[p.name] = p
    return files

def make_checksums(out):
    files = output_files(out)
    manifest = out / CHECKSUMS
    with manifest.open("x", encoding="ascii", newline="\n") as stream:
        for name, p in sorted(files.items()):
            stream.write(f"{sha256(p)}  {name}\n")

def verify(out):
    manifest = out / CHECKSUMS
    if not manifest.is_file() or manifest.is_symlink():
        raise ValueError("Missing or invalid SHA256SUMS")
    expected = {}
    for line in manifest.read_text(encoding="ascii").splitlines():
        match = re.fullmatch(r"([0-9a-f]{64})  ([A-Za-z0-9][A-Za-z0-9_.+-]*)", line)
        if not match:
            raise ValueError("Malformed checksum line")
        digest, name = match.groups()
        if name in expected or name == CHECKSUMS:
            raise ValueError(f"Duplicate or invalid entry: {name}")
        expected[name] = digest
    actual = output_files(out)
    if not expected or set(actual) != set(expected):
        raise ValueError("Missing or unexpectedly added output files")
    for name, p in actual.items():
        if sha256(p) != expected[name]:
            raise ValueError(f"Checksum mismatch: {name}")
    record = json.loads((out / "build-record.json").read_text(encoding="utf-8"))
    if record.get("schema") != "darkelf-build-record/v1" or record.get("signed") is not False:
        raise ValueError("Invalid build record")
    commit = (out / "commit.txt").read_text(encoding="utf-8").strip()
    if record.get("source_commit") != commit:
        raise ValueError("Commit mismatch in build record")
    subjects = record.get("subjects")
    if not isinstance(subjects, dict) or not subjects:
        raise ValueError("Missing build record subjects")
    if set(subjects) != set(expected) - {"build-record.json"}:
        raise ValueError("Build record subject list mismatch")
    for name, info in subjects.items():
        if info.get("sha256") != expected[name] or info.get("size") != actual[name].stat().st_size:
            raise ValueError(f"Build record mismatch: {name}")
    print(f"Verified {len(actual)} files and unsigned build record")

def generate(work, platform):
    stage_rel, pattern = PLATFORMS[platform]
    stage, out = work / stage_rel, work / "output"
    if not out.is_dir() or out.is_symlink():
        raise ValueError("Packaging output not found")
    for name in (CHECKSUMS, "build-record.json", "payload-files.json"):
        if (out / name).exists() or (out / name).is_symlink():
            raise ValueError(f"Refusing to overwrite {name}; use a fresh packaging run")
    commit = (out / "commit.txt").read_text(encoding="utf-8").strip()
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise ValueError("Invalid Git commit")
    if os.environ.get("GITHUB_ACTIONS") == "true" and os.environ.get("GITHUB_SHA") != commit:
        raise ValueError("Source commit differs from workflow commit")
    packages = list(out.glob(pattern))
    if len(packages) != 1 or not packages[0].is_file() or packages[0].stat().st_size == 0:
        raise ValueError("Expected exactly one nonempty native package")
    source = out / f"source-{commit[:12]}.tar.gz"
    # Git may choose a longer unambiguous abbreviated commit in larger repos.
    if not source.is_file():
        matches = [p for p in out.glob("source-*.tar.gz")
                   if len(p.name[7:-7]) >= 12 and commit.startswith(p.name[7:-7])]
        if len(matches) != 1:
            raise ValueError("Missing or ambiguous corresponding source archive")
        source = matches[0]
    if source.stat().st_size == 0:
        raise ValueError("Empty corresponding source archive")
    inventory = out / "installed-packages.txt"
    if not inventory.is_file() or inventory.stat().st_size == 0:
        raise ValueError("Missing runner package inventory")
    sbom = json.loads((out / "sbom.cdx.json").read_text(encoding="utf-8"))
    if sbom.get("bomFormat") != "CycloneDX" or not sbom.get("specVersion"):
        raise ValueError("Invalid CycloneDX SBOM")
    components = sbom.get("components", [])
    if not isinstance(components, list):
        raise ValueError("Malformed SBOM components")
    write_json(out / "payload-files.json", {
        "schema": "darkelf-payload-files/v1", "scope": stage_rel,
        "files": file_inventory(stage),
    })
    subjects = {name: {"sha256": sha256(p), "size": p.stat().st_size}
                for name, p in sorted(output_files(out).items())}
    # Allowlist metadata; never copy environment wholesale or include tokens.
    metadata = {key.lower(): os.environ[key] for key in (
        "GITHUB_REPOSITORY", "GITHUB_WORKFLOW", "GITHUB_WORKFLOW_REF",
        "GITHUB_WORKFLOW_SHA", "GITHUB_RUN_ID", "GITHUB_RUN_ATTEMPT",
        "GITHUB_JOB", "GITHUB_REF", "RUNNER_OS", "RUNNER_ARCH"
    ) if key in os.environ}
    native_scope = (f"{platform}-native-scan"
                    if platform in ("macos", "windows") and
                    (out / "native-provenance.json").is_file() else None)
    write_json(out / "build-record.json", {
        "schema": "darkelf-build-record/v1",
        "signed": False,
        "source_commit": commit,
        "platform": platform,
        "generated_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
        "sbom_detected_component_count": len(components),
        "sbom_scope": native_scope or ("linux-runtime-scan (staged DEB and installed dependency metadata)"
                       if platform == "linux" and (out / "linux-runtime-packages.json").is_file()
                       else stage_rel),
        "workflow": metadata,
        "subjects": subjects,
        "limitations": [
            "Unsigned build metadata; not a SLSA attestation.",
            "Scanner may miss native libraries or dependency versions.",
            "Runner package inventory is broader than shipped dependencies.",
            "No assertion of license compliance or absence of vulnerabilities."
        ],
    })
    make_checksums(out)
    verify(out)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    g = sub.add_parser("generate")
    g.add_argument("platform", choices=PLATFORMS)
    g.add_argument("--work", type=Path, default=Path("build-packaging"))
    v = sub.add_parser("verify")
    v.add_argument("artifact_dir", type=Path)
    args = parser.parse_args()
    try:
        if args.command == "generate":
            generate(args.work, args.platform)
        else:
            verify(args.artifact_dir)
    except (OSError, ValueError, KeyError, TypeError) as exc:
        parser.exit(1, f"Integrity check failed: {exc}\n")

if __name__ == "__main__":
    main()
