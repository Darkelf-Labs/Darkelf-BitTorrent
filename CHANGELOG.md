# Changelog

## 0.1.9

- Removed the explicit preference for legacy RC4 encryption.
- Corrected native compiler diagnostics and portability issues.
- Updated application and build version metadata.
- Added a version-specific security review.
- Published the signed and notarized Apple Silicon DMG.
- See [release notes](docs/releases/v0.1.9.md).

## 0.1.8

- See [release notes](docs/releases/v0.1.8.md).


## 0.1.7

- Unified pure black macOS window chrome and application header.
- Fixed fullscreen transition title-bar flicker.
- Preserved native window controls and accent customization.
- See [release notes](docs/releases/v0.1.7.md).

## 0.1.6

- Bundle the offline ZIM reader in the Apple Silicon release.
- Add grouped navigation, header artwork and download context menus.
- Save long RSS and Wikipedia pages as paginated PDFs on macOS.
- See [release notes](docs/releases/v0.1.6.md).

## 0.1.5

- Add vertical dividers between all table columns.
- Add matching column-header separators.
- Enable native Qt grid rendering across all tables.
- Preserve accent colors, selection and adjustable columns.
- Update application and network user-agent versions.
- See [release notes](docs/releases/v0.1.5.md).


## 0.1.4

- Repair macOS title-bar accent synchronization after fullscreen, minimize and restore.
- Replace dropdown rendering with rounded opaque themed controls and popup rows.
- Preserve selected accent, hover feedback, chevrons and keyboard navigation.
- Add Qt offscreen rendering and selection regression tests for all ten presets.
- Harden production DMG Finder-icon and ZIP metadata verification.
- See [release notes](docs/releases/v0.1.4.md).

## 0.1.3

- Enable native torrent search on clean installs, independently of Python plugins.
- Add Internet Archive public-domain/CC0 torrent discovery with item metadata checks.
- Include official Linux torrent catalogues in general all/software searches.
- Keep imported providers, search scope and existing settings compatible.

## 0.1.2

- Add third-party dependency licensing documentation.
- Embed licensing notices within the macOS application bundle.
- Add dependency source checksum verification.
- Preserve Homebrew build provenance and dependency patches.
- Add preliminary automated licensing validation.
- Update application version and HTTP user-agent identifiers.

## 0.1.1

- Violet default, ten selectable accents, synchronized window chrome and
  improved Settings and About panels, title-case navigation and centered icons.
- Dedicated Linux and Wikipedia search panels, local ZIM opening in native
  Kiwix, and attributed online Wikipedia article-to-text-PDF export.
- Resizable columns and improved Wikimedia catalogue requests and feedback.
- See [release notes](docs/releases/v0.1.1.md) for installation,
  licensing and limitations.

## 0.1.0-alpha (development)

- Independent C++20/Qt 6 desktop client using libtorrent.
- Torrent queue, creation, direct HTTPS transfers, ETA and automatic download destination.
- Wikipedia ZIM and Linux catalogues, RSS discovery, books, comics and PDF catalogues.
- Optional external Python provider compatibility, excluding Jackett.
- YouTube metadata search, public research tools, and session log controls.
- Experimental release: platform builds and live providers still require validation.
