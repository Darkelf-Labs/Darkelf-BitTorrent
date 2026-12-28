# macOS and Windows native SBOM provenance

The scan roots now contain a copy of the staged native payload plus selected
package-manager metadata. Existing binary installers are not modified.
Homebrew formula/receipt data comes from the exact installed keg associated
with a bundled Mach-O binary. The mapping uses equal SHA-256 or equal nonempty
Mach-O UUID/architecture sets and matching filenames; the latter is useful
after relocation and signing but is not cryptographic provenance.
MSYS2 package ownership comes from the UCRT64 pacman local database; only
staged files with an exact source hash get mapped. Ambiguity is not guessed.
The project's own executable is compared to the build output.

The native-provenance.json and native-package-metadata.tar.gz outputs are
included in the existing preview integrity manifest. Syft catalogs the
combined scan root with its existing pinned version. No fabricated PURLs,
CPEs, OS release metadata, or dependency versions are inserted.
The audit checks the provenance against the payload hash inventory and
requires each mapped package's ecosystem, name and exact version in the
resulting SBOM. Missing or unresolved mappings add blocking reasons; the
existing unknown-component and vulnerability gates are unchanged.

Homebrew and MSYS2 package identities can improve cataloging without proving
that the vulnerability database has complete or correct coverage. MSYS2 is
not Arch Linux, even though both use pacman. A relocated Qt6Core.dll may not
match its installed source hash; it remains unresolved until explicit
deployment evidence is available. Arbitrary Windows DLLs copied from
outside UCRT64 also remain unresolved. Original raw scanner components
remain visible and no incomplete scanner record is silently ignored.
A clean audit is not a public release approval. Manual licensing and
vulnerability review, including scanner ecosystem limitations, remain
necessary.
