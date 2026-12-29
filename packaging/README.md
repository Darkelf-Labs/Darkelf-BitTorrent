# Private release packaging previews

Run Release Packaging Preview manually from the Actions tab. It builds the
native application and tests before producing artifacts. No automatic GitHub
release, tag, publication, certificate access or paid security feature is used.
Each runner produces the package, a tracked-source archive of its commit and
a package inventory. Existing native/security workflows are not altered.

- macOS: DMG, native runner architecture, Qt deployment and dylib audit,
  ad-hoc code signature only. Not Developer ID signed or notarized.
  The app icon and mounted volume icon are embedded; the standalone DMG's
  Finder icon is attached as macOS resource-fork metadata. Direct uploads
  may strip this metadata. An optional macOS metadata-preserving ZIP from
  the local release workflow retains the pre-mount icon when extracted with
  Archive Utility or ditto. The raw DMG remains independently installable.
  Qt deployment is restricted to the required native Widgets/Cocoa and
  system TLS plug-ins plus supported QtBase image/style/network plug-ins.
  Unresolved Mach-O imports remain fatal.
- Windows: x64 per-user NSIS installer, Qt deployment and recursive DLL import
  inspection. The package is unsigned. The uninstall script removes installed
  files and its shortcut, not user downloads or AppData.
- Linux: Ubuntu 24.04 native DEB and desktop launcher, with distro library
  dependencies calculated using dpkg-shlibdeps. Install on compatible systems
  via apt install ./package.deb. Not a portable AppImage.

Python 3 remains external for search providers on Windows and macOS. Configure
the interpreter in the app if necessary. No external search provider scripts
or private profiles are bundled. No live searches or download tests run.
Compilation, packaging and static dependency inspection do not prove runtime
GUI compatibility on a clean computer. Test installs on clean systems before
making these available to users.

These are internal test packages, not approved public distributions. The
project license texts and notices are included, but the exact license and
corresponding-source obligations for every bundled library and runtime must
be reviewed and fulfilled before distributing the binaries. Installed package
inventories assist that review but are not a complete license inventory.
No release signing keys are required or used.

For local testing, run the appropriate package-*.sh script from this folder's
repository. Each run requires a fresh build-packaging directory, which is
ignored by the existing /build-*/ rule. Rename previous output to retain it.

## Production macOS release

Run on macOS from a clean, reviewed main branch. Set the installed Developer ID
Application signing identity and existing notarytool Keychain profile, then run:

    bash packaging/release-macos.sh build

After the build, verify the signed/stapled DMG on a clean system and confirm
release-specific third-party corresponding-source availability and redistribution
obligations. Publish the validated assets directly (no draft):

    bash packaging/release-macos.sh publish

The raw DMG, Finder-icon ZIP, source snapshot, checksums, package inventory,
notary receipts and release notes are included. PyPI publication is separate.
