#!/usr/bin/env python3
"""Validate release licensing evidence."""

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LICENSING = ROOT / "licensing"
ERRORS = []

REQUIRED = [
    ROOT / "LICENSE",
    ROOT / "LICENSES/GPL-3.0-only.txt",
    ROOT / "LICENSES/LGPL-3.0-only.txt",
    ROOT / "THIRD_PARTY_NOTICES.md",
    LICENSING / "manifests/corresponding-source-manifest.json",
    LICENSING / "SOURCE_AVAILABILITY.md",
    LICENSING / "LGPL_RELINKING.md",
]

for path in REQUIRED:
    if not path.is_file() or path.stat().st_size == 0:
        ERRORS.append(f"Missing or empty: {path.relative_to(ROOT)}")

manifest = LICENSING / "manifests/corresponding-source-manifest.json"

if manifest.is_file():
    records = json.loads(manifest.read_text())

    if not records:
        ERRORS.append("Empty source manifest")

    for record in records:
        package = record["package"]
        version = record["installed_version"]

        print(f"Checking {package} {version}")

        if not record.get("source_checksum_verified"):
            ERRORS.append(f"Unverified source: {package}")

        licenses = LICENSING / "third-party" / package

        if not licenses.is_dir():
            ERRORS.append(f"Missing license directory: {package}")
        elif not any(
            p.is_file()
            and p.stat().st_size > 0
            and p.name != "formula.json"
            for p in licenses.rglob("*")
        ):
            ERRORS.append(f"No license evidence: {package}")

        provenance = (
            LICENSING / "build-provenance" / package / version
        )

        if not (provenance / "INSTALL_RECEIPT.json").is_file():
            ERRORS.append(f"Missing receipt: {package}")

        if not list((provenance / ".brew").glob("*.rb")):
            ERRORS.append(f"Missing formula: {package}")

print("\n===== LICENSING VALIDATION =====")

if ERRORS:
    for error in ERRORS:
        print(f"FAIL: {error}")
    sys.exit(1)

print("PASS: Preliminary licensing evidence checks")
