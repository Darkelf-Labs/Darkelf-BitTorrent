# SPDX-License-Identifier: LGPL-3.0-only
"""Audit a verified private preview. Never run downloaded executables."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import re
import sys

SEVERITIES = {"critical", "high", "medium", "low", "negligible"}
REVIEW_LICENSE = re.compile(r"(^|[^A-Za-z])(?:A?GPL|LGPL|SSPL|BUSL|LicenseRef-)", re.I)

def load(path):
    data = json.loads(Path(path).read_text(encoding="utf-8"))
    if not isinstance(data, dict):
        raise ValueError("Expected JSON object")
    return data

def save(path, value):
    Path(path).write_text(json.dumps(value, indent=2, sort_keys=True) + "\n", encoding="utf-8")

def validate_run(run):
    repo = os.environ["GITHUB_REPOSITORY"]
    if (str(run.get("id")) != os.environ["PREVIEW_RUN_ID"]
            or run.get("path", "").split("@", 1)[0] != ".github/workflows/release-preview.yml"
            or run.get("event") != "workflow_dispatch"
            or run.get("status") != "completed"
            or run.get("conclusion") != "success"
            or run.get("head_branch") != "main"
            or (run.get("head_repository") or {}).get("full_name") != repo
            or (run.get("repository") or {}).get("full_name") != repo
            or not re.fullmatch(r"[0-9a-f]{40}", run.get("head_sha", ""))):
        raise ValueError("Expected successful manual packaging run from this repository's main branch")
    return run["head_sha"]

def flatten(components, depth=0):
    if not isinstance(components, list) or depth > 64:
        raise ValueError("Malformed component list")
    for c in components:
        if not isinstance(c, dict) or not isinstance(c.get("name"), str) or not c["name"]:
            raise ValueError("Malformed component")
        yield c
        yield from flatten(c.get("components", []), depth + 1)

def license_strings(component):
    result = set()
    for choice in component.get("licenses", []):
        data = choice.get("license", {})
        val = choice.get("expression") or data.get("id") or data.get("name")
        if isinstance(val, str) and val.strip():
            result.add(val.strip())
    return sorted(result)

def native_coverage(preview, bom, record):
    platform = record["platform"]
    evidence = preview / "native-provenance.json"
    if not evidence.is_file():
        if "native-scan" in record.get("sbom_scope", ""):
            raise ValueError("Native provenance missing from enhanced preview")
        return None
    p = load(evidence)
    if (p.get("schema") != "darkelf-native-provenance/v1"
            or p.get("platform") != platform
            or p.get("source_commit") != record["source_commit"]):
        raise ValueError("Native provenance identity mismatch")
    payload = load(preview / "payload-files.json")
    if payload.get("scope") != p.get("payload_scope"):
        raise ValueError("Native provenance payload scope mismatch")
    hashes = {f["path"]: f["sha256"] for f in payload["files"] if f["kind"] == "file"}
    catalog = {(c.get("name"), c.get("version"),
                c.get("purl", "").split(":", 1)[-1].split("/", 1)[0])
               for c in flatten(bom.get("components", []))
               if isinstance(c.get("purl"), str) and c["purl"].startswith("pkg:")}
    seen, mapped, unresolved, missing = set(), set(), [], set()
    own = 0
    for row in p["binaries"]:
        path = row["path"]
        if path in seen or hashes.get(path) != row["sha256"]:
            raise ValueError("Native provenance payload hash mismatch")
        seen.add(path)
        if row["status"] == "project-binary":
            own += 1
        elif row["status"] == "unresolved":
            unresolved.append(path)
        elif row["status"] == "mapped":
            info = row["package"]
            identity = (info["name"], info["version"], info["ecosystem"])
            mapped.add(identity)
            if identity not in catalog:
                missing.add(identity)
        else:
            raise ValueError("Unknown native provenance status")
    return {"native_binary_count": len(seen), "project_binary_count": own,
            "mapped_package_count": len(mapped), "unresolved_binaries": sorted(unresolved),
            "missing_sbom_packages": sorted(missing),
            "note": "Package identity coverage, not vulnerability feed completeness."}

def review(preview, run_file, reports):
    sha = validate_run(load(run_file))
    record = load(preview / "build-record.json")
    if (record.get("source_commit") != sha
            or record.get("platform") != os.environ["PLATFORM"]
            or record.get("workflow", {}).get("github_run_id") != os.environ["PREVIEW_RUN_ID"]):
        raise ValueError("Preview identity mismatch")
    bom = load(preview / "sbom.cdx.json")
    if bom.get("bomFormat") != "CycloneDX":
        raise ValueError("Expected CycloneDX SBOM")
    identified = unknown_versions = unidentified = missing_licenses = 0
    rows = []
    for c in flatten(bom.get("components", [])):
        version = c.get("version")
        has_version = isinstance(version, str) and version.strip().lower() not in ("", "unknown", "n/a", "none")
        identifiers = [x for x in (c.get("purl"), c.get("cpe")) if isinstance(x, str) and x]
        unknown_versions += not has_version
        unidentified += not bool(identifiers)
        identified += bool(has_version and identifiers)
        licenses = license_strings(c)
        missing_licenses += not bool(licenses)
        flags = []
        if not licenses:
            flags.append("missing-license-metadata")
        if any(REVIEW_LICENSE.search(x) for x in licenses):
            flags.append("review-license-obligations")
        rows.append({"name": c["name"], "version": version, "identifiers": identifiers,
                     "licenses": licenses, "review_flags": flags})
    rows.sort(key=lambda r: (r["name"], str(r["version"])))
    save(reports / "license-review.json", {
        "source_commit": sha, "platform": os.environ["PLATFORM"], "component_count": len(rows),
        "missing_license_count": missing_licenses, "components": rows,
        "public_release_approved": False, "status": "manual-review-required",
        "note": "Verify exact dependency notices and source/relinking obligations; metadata is not proof of compliance."
    })
    native = native_coverage(preview, bom, record)
    if native is not None:
        save(reports / "native-coverage.json", native)
    save(reports / "coverage.json", {
        "native": native,
        "preview_run_id": os.environ["PREVIEW_RUN_ID"], "source_commit": sha,
        "platform": os.environ["PLATFORM"], "component_count": len(rows),
        "version_and_identifier_count": identified, "unknown_version_count": unknown_versions,
        "missing_identifier_count": unidentified,
        "note": "Measures SBOM metadata, not completeness of native dependency detection."
    })
    print(f"Review: {len(rows)} detected components; {missing_licenses} lack license metadata.")

def gate(reports):
    coverage = load(reports / "coverage.json")
    reasons, findings = [], []
    counts = Counter()
    if os.environ.get("SCAN_OUTCOME") != "success":
        reasons.append("Scanner did not complete successfully")
    else:
        try:
            scan = load(reports / "grype.json")
            matches = scan.get("matches")
            ignored = scan.get("ignoredMatches", [])
            if not isinstance(matches, list) or not isinstance(ignored, list):
                raise ValueError("Malformed Grype matches")
            if ignored:
                reasons.append("Scanner reported ignored matches; review exclusions")
            for match in matches:
                vuln, artifact = match["vulnerability"], match["artifact"]
                severity = str(vuln["severity"]).lower()
                if severity not in SEVERITIES:
                    severity = "unknown"
                counts[severity] += 1
                if severity in ("high", "critical", "unknown"):
                    findings.append({"id": vuln["id"], "severity": severity,
                                     "package": artifact["name"], "version": artifact.get("version"),
                                     "fix": vuln.get("fix", {})})
            if findings:
                reasons.append("High, critical or unknown-severity matches require review")
        except (OSError, ValueError, KeyError, TypeError, AttributeError):
            reasons.append("Scanner report could not be interpreted")
    if not coverage.get("version_and_identifier_count"):
        reasons.append("No versioned components with package identifiers; insufficient scan coverage")
    if coverage.get("unknown_version_count") or coverage.get("missing_identifier_count"):
        reasons.append("Detected components lack version or package identity; investigate coverage")
    native = coverage.get("native")
    if native is not None:
        if native["project_binary_count"] != 1 or not native["mapped_package_count"]:
            reasons.append("Missing verified project or native package identity")
        if native["unresolved_binaries"] or native["missing_sbom_packages"]:
            reasons.append("Native package provenance incomplete; see native-coverage.json")
    status = "blocked" if reasons else "no-blocking-matches-in-detected-components"
    save(reports / "security-gate.json", {
        "schema": "darkelf-preview-security-gate/v1", "coverage": coverage,
        "status": status, "severity_counts": dict(counts), "blocking_findings": findings,
        "reasons": reasons, "license_review": "manual-review-required",
        "public_release_approved": False
    })
    message = f"Preview gate: {status}\n" + "\n".join(reasons) + "\nPublic release approval: not granted."
    print(message)
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as f:
            f.write("## Preview security gate\n\n" + message + "\n")
    return int(bool(reasons))

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    v = sub.add_parser("validate-run")
    v.add_argument("run", type=Path)
    r = sub.add_parser("review")
    r.add_argument("preview", type=Path)
    r.add_argument("run", type=Path)
    r.add_argument("reports", type=Path)
    g = sub.add_parser("gate")
    g.add_argument("reports", type=Path)
    a = parser.parse_args()
    try:
        if a.command == "validate-run":
            validate_run(load(a.run))
            print("Verified successful same-repository main preview")
        elif a.command == "review":
            review(a.preview, a.run, a.reports)
        else:
            return gate(a.reports)
    except (KeyError, TypeError, OSError, ValueError, AttributeError) as exc:
        parser.exit(1, f"Audit failed: {exc}\n")
    return 0

if __name__ == "__main__":
    sys.exit(main())
