#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-only
"""Small tracked-file credential-pattern gate. Never prints credential values."""
import pathlib
import re
import subprocess
import sys

PATTERNS = {
    "GitHub token": re.compile(rb"(?:gh[pousr]_" + rb"[A-Za-z0-9]{30,}|github_pat_" + rb"[A-Za-z0-9_]{30,})"),
    "AWS access key ID": re.compile(rb"(?:AKIA|ASIA)" + rb"[A-Z0-9]{16}"),
    "Google API key": re.compile(rb"AIza" + rb"[A-Za-z0-9_-]{35}"),
    "private key": re.compile(rb"-----BEGIN " + rb"(?:RSA |EC |OPENSSH |DSA |ENCRYPTED )?PRIVATE KEY-----"),
}
FORBIDDEN_SUFFIXES = {".p12", ".pfx", ".key", ".pem", ".fastresume", ".torrent"}
MAX_BYTES = 4 * 1024 * 1024

def matches(data):
    return [label for label, pattern in PATTERNS.items() if pattern.search(data)]

def self_test():
    samples = (
        b"ghp_" + b"a" * 36,
        b"github_pat_" + b"b" * 36,
        b"AKIA" + b"Z" * 16,
        b"AIza" + b"C" * 35,
        b"-----BEGIN " + b"OPENSSH PRIVATE KEY-----",
    )
    for sample in samples:
        assert matches(sample), "expected synthetic credential detection"
    assert not matches(b"DARKELF_YOUTUBE_API_KEY")
    print("Credential detector fixtures passed.")

def main():
    if sys.argv[1:] == ["--self-test"]:
        self_test()
        return 0
    root = pathlib.Path(subprocess.check_output(["git", "rev-parse", "--show-toplevel"], text=True).strip())
    paths = subprocess.check_output(["git", "-C", str(root), "ls-files", "-z"]).decode("utf-8", errors="surrogateescape").split("\0")
    failures = 0
    count = 0
    for name in filter(None, paths):
        p = root / name
        count += 1
        if p.is_symlink() or not p.is_file():
            print(f"Review non-regular tracked path: {name}")
            failures += 1
            continue
        if p.suffix.lower() in FORBIDDEN_SUFFIXES or p.name == ".env" or p.name.startswith(".env."):
            print(f"Review sensitive file type: {name}")
            failures += 1
            continue
        if p.stat().st_size > MAX_BYTES:
            print(f"Review oversized tracked file: {name}")
            failures += 1
            continue
        labels = matches(p.read_bytes())
        if labels:
            print(f"Possible credential in {name}: {', '.join(labels)}")
            failures += 1
    print(f"Checked {count} tracked files; {failures} require review.")
    return int(failures != 0)

if __name__ == "__main__":
    sys.exit(main())
