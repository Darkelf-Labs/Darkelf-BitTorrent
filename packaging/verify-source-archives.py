#!/usr/bin/env python3
"""Verify release source archives against recorded SHA-256 values."""

import hashlib
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

if len(sys.argv) != 2:
    raise SystemExit(
        "Usage: verify-source-archives.py SOURCE_DIRECTORY"
    )

sources = Path(sys.argv[1]).resolve()

manifest = (
    ROOT / "licensing/manifests/"
    "corresponding-source-manifest.json"
)

records = json.loads(manifest.read_text())
errors = []
verified = 0

if not records:
    raise SystemExit("FAIL: Empty source manifest")

for record in records:
    package = record["package"]
    filename = record.get("local_archive")
    expected = record.get("expected_sha256")

    if not filename or not expected:
        errors.append(f"{package}: Missing source metadata")
        continue

    archive = sources / filename

    if not archive.is_file():
        errors.append(f"{package}: Missing archive")
        continue

    with archive.open("rb") as f:
        actual = hashlib.file_digest(f, "sha256").hexdigest()

    if actual != expected:
        errors.append(f"{package}: SHA256 mismatch")
        continue

    print(f"PASS: {package} {record['installed_version']}")
    verified += 1

print("\n===== SOURCE ARCHIVE VERIFICATION =====")
print(f"Verified: {verified}/{len(records)}")

for error in errors:
    print(f"FAIL: {error}")

sys.exit(1 if errors else 0)
