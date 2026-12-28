# Private preview supply-chain evidence

The manually triggered release-preview workflow now scans the staged payload
on each native runner using Anchore Syft, producing CycloneDX JSON. The action
is pinned to v0.24.3 by commit and its tool version to v1.54.0.

Each packaging artifact now also contains:

- sbom.cdx.json: automatically detected packages, scoped to the actual staged
  application tree (macOS app bundle, Windows payload, Linux DEB filesystem).
- installed-packages.txt: full runner package inventory from packaging.
- payload-files.json: SHA-256 hashes and sizes of regular staged files, and
  internal symlink targets. Does not follow external symlinks.
- build-record.json: unsigned build metadata, source commit, runner and
  workflow identity, and hashes of the other preview outputs.
- SHA256SUMS: SHA-256 checksums of every uploaded file except itself.
- source-*.tar.gz and commit.txt: corresponding tracked project source.

After downloading one artifact into its own directory:

    python3 packaging/supply-chain.py verify /path/to/one/artifact

Do not mix platform artifacts in one directory because each has its own
manifest. Verification rejects tampering, missing files or added files.
Keep the original manifest from a trusted workflow: checksums do not prove
authenticity if an attacker can also replace the manifest and build record.

Native C++ dependencies may not all be identified by Syft. An empty/partial
component list is possible, particularly for a DEB payload whose dependencies
are installed by apt. Review the runner inventory, package metadata, imported
DLLs/dylibs and payload-file list alongside the SBOM. The macOS scan excludes
the outer DMG notice directory and Applications shortcut; the final DMG
itself is hashed. This does not certify licensing or vulnerability status.

No dependency snapshot, release upload, OIDC signing, paid GitHub feature,
changes to application code, or publishing are enabled. The build record
is explicitly unsigned, not a signed GitHub artifact attestation or a
claim of SLSA conformance. GitHub's private-repository artifact attestation
feature has separate plan requirements. Review and test preview packages
on clean systems before release.

References:
- https://github.com/anchore/sbom-action/releases/tag/v0.24.3
- https://github.com/anchore/sbom-action
- https://docs.github.com/en/actions/how-tos/secure-your-work/use-artifact-attestations/use-artifact-attestations
