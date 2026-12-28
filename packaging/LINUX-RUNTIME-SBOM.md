# Linux preview runtime SBOM

The original staged DEB filesystem had no package-manager database, so Syft
returned zero components. The new Linux scan root combines an unchanged copy
of the staged payload with authentic installed dpkg metadata scoped to the
DEB's declared Depends and recursively installed Depends/PreDepends.
Ubuntu os-release is retained so the scanner can select the appropriate
distribution vulnerability data. This extra metadata is not shipped in the DEB.

The dependency snapshot uses system python3-apt, includes all installed
satisfying alternatives conservatively, and fails if any required group
cannot be resolved. The SBOM is checked against the exact recorded package
names, architectures and installed versions before preview integrity is
generated. The existing Grype gate is unchanged. Real vulnerabilities,
unidentified components or scanner failures can still block approval.

The snapshot is specific to the CI build runner, not every possible end-user
system. Optional plugins and recommended packages are not exhaustively
covered. License review remains manual. No public release is approved.

macOS and Windows retain their existing payload scans and strict coverage
gate; they need separate Homebrew and MSYS2 package evidence. This change
does not claim to repair those gates.
