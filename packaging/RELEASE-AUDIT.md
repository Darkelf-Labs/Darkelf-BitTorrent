# Release Security Audit

Automatically audits successful Release Packaging Preview runs on main, or
manually scans a selected successful run ID. All three platform artifacts are
verified against their checksum manifest, source commit, run and platform.
No downloaded executables or source archives are executed. Only read
permissions for contents and Actions are granted.

Grype scans the CycloneDX SBOM using a pinned action and a vulnerability
database no older than 120h. No ignore-unfixed filter or vulnerability
exclusion is configured. The gate blocks high, critical and unknown-
severity matches, ignored matches, failed or malformed scans, and incomplete
detected package identity metadata, including an empty SBOM. Reports are
retained even when the gate fails.

Each platform audit produces grype.json (when available), coverage.json,
license-review.json and security-gate.json. License metadata and copyleft
obligation flags require human review; no license is automatically deemed
incompatible. Every report expressly leaves public release approval false.

A passing gate only concerns detected components, not all actual libraries.
Native C++ dependencies, distro-installed DEB dependencies and plugins
may be absent from the SBOM. Review package inventories, bundled files,
exact license notices, corresponding source/relinking obligations and
clean-system installation before public distribution. A finding does not
necessarily imply that Darkelf is exploitable. A failed gate must be
investigated, not disabled to obtain a green check.

There is no release publishing, SARIF upload, signing, paid GitHub feature,
or application-source change. Existing packaging and CI workflows are
untouched; a private preview can still be tested even if this audit blocks.

Manual re-scan: gh workflow run release-audit.yml --ref main -f run_id=RUN_ID
Replace RUN_ID with a successful release-preview run's numeric ID.
If the artifacts have expired, generate a fresh preview.

References:
- https://github.com/anchore/scan-action/releases/tag/v7.4.2
- https://oss.anchore.com/docs/guides/vulnerability/database/
