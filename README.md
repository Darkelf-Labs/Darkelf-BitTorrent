<div align="center">

<img src="branding/darkelf-bittorrent-256.png" width="120" alt="Darkelf BitTorrent">

# Darkelf BitTorrent

**Independent native BitTorrent, download and public research client**

**Developed by Darkelf Labs**

[![Release](https://img.shields.io/github/v/release/Darkelf-Labs/Darkelf-BitTorrent?color=8955ed)](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases/latest)
[![OpenSSF Best Practices](https://www.bestpractices.dev/projects/18927/badge)](https://www.bestpractices.dev/projects/18927)
[![OpenSSF Scorecard](https://api.scorecard.dev/projects/github.com/Darkelf-Labs/Darkelf-BitTorrent/badge)](https://scorecard.dev/viewer/?uri=github.com/Darkelf-Labs/Darkelf-BitTorrent)
[![PyPI](https://img.shields.io/pypi/v/darkelf-bittorrent?color=8955ed)](https://pypi.org/project/darkelf-bittorrent/)
[![License](https://img.shields.io/badge/License-LGPL--3.0--only-8955ed)](LICENSE)
[![Native CI](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/actions/workflows/ci.yml/badge.svg)](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/actions/workflows/ci.yml)
[![Windows CI](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/actions/workflows/windows-native.yml/badge.svg)](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/actions/workflows/windows-native.yml)
[![CodeQL](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/actions/workflows/codeql.yml/badge.svg)](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/actions/workflows/codeql.yml)
[![Security CI](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/actions/workflows/security-ci.yml/badge.svg)](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/actions/workflows/security-ci.yml)

[![Download macOS](https://img.shields.io/badge/Download-macOS_Apple_Silicon-8955ed?style=for-the-badge&logo=apple&logoColor=white)](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases/latest)

[Releases](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases) · [Release Notes](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases/latest/download/RELEASE_NOTES.md) · [Security](SECURITY.md) · [Contributing](CONTRIBUTING.md)

</div>

Darkelf BitTorrent is an independent native desktop application built with
C++20, Qt 6 and libtorrent-rasterbar. Application source is licensed under
LGPL-3.0-only. Third-party dependencies retain their respective licenses.

## Download — latest published release

| Platform | Availability |
| --- | --- |
| macOS Apple Silicon | [Signed and notarized DMG](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases/latest) |
| macOS Finder-icon ZIP | [Download ZIP](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases/latest) |
| Windows x64 | Native build and packaging preview |
| Linux x64 | Native build and packaging preview |

The published macOS release is Developer ID signed, Apple notarized,
stapled and Gatekeeper-validated.

### Installation

1. Download and open the DMG.
2. Drag Darkelf BitTorrent into Applications.
3. Eject the mounted disk image.
4. Launch Darkelf BitTorrent from Applications.

Python 3 is required only for optional compatible external search plugins.
The Apple Silicon release includes a ZIM reader. No separate Kiwix installation is required.

### Install from PyPI (Apple Silicon macOS)

    pipx install darkelf-bittorrent
    darkelf-bittorrent

The PyPI launcher installs and verifies the packaged native app on first launch.
Check the published package's supported macOS version before installing.
PyPI packages are published separately from GitHub releases. Check the version
shown on PyPI to determine which updates are available there.

### Release verification

- [SHA256 checksums](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases/latest/download/SHA256SUMS)
- [Release notes](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases/latest/download/RELEASE_NOTES.md)
- [Source code archive](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases/latest)
- [All release assets](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases/latest)

The published application includes Darkelf application and mounted-volume
icons. The optional Finder-icon ZIP preserves macOS file-icon metadata.

External provider availability and compatibility
may vary. Notarization does not guarantee the absence of vulnerabilities.

## Build from source on Apple Silicon macOS

Install missing dependencies only if needed:

    brew install cmake qtbase libtorrent-rasterbar libzim

Then:

    DARKELF_ZIM_PREFIX="$(brew --prefix libzim)" bash build-macos.sh

The resulting local application lives at
`build/Darkelf BitTorrent.app`. It uses local Homebrew libraries, not a
self-contained distribution. Use `--build-only` to skip launching or
`--smoke` to launch and quit automatically. The application has a separate
bundle ID, lock file, settings and metadata directory and defaults to the
system Downloads folder. No existing apps are deleted.

## First-launch search

Torrent Search includes native Internet Archive (explicit public-domain/CC0
metadata and public torrent-file verification) and official Linux torrents
without Python, existing plugin folders or an API key. Movie and music
categories map to Archive video and audio records. Results and peer availability
depend on the remote service; rights metadata is supplied by the catalogue and
is not a legal guarantee. Use only material you are authorized to download.
Other providers remain optional and existing registrations are preserved.

## Appearance and window behavior

Violet is the default accent for new installations. Ten selectable presets
apply to the main window, navigation and controls. Rounded dropdowns use
opaque themed surfaces, visible chevrons, hover feedback and keyboard selection.
On macOS, title-bar appearance is refreshed after native window transitions
without changing window geometry. Existing saved accent preferences remain intact.

All data tables feature accent-aware horizontal and vertical dividers, aligned column headers and adjustable column widths.

## Features

- Magnet links, local torrent metadata, HTTPS .torrent URLs, pause, resume,
  remove without deleting user files, background torrent creation from selected files/folders,
  per-transfer state and bandwidth limits.
- Queue source and save path persist; transfers are reloaded and data can be
  checked again at restart (fast-resume checkpoints are not implemented yet).
- Dedicated Offline Wikipedia and Linux Distributions search panels; Kiwix ZIM
  archives and official Debian/Ubuntu torrent catalogues,
  up to 48 MiB per catalogue rather than the old 4 MiB limit, topic/language/
  edition matching, * for listing, no fabricated search results.
- Direct HTTPS downloads, streamed to the configured Downloads destination with collision-safe naming and
  atomic finalization; no background direct-download resume/cancel yet.
- RSS/Atom discovery and reader, PDF/EPUB/comic URL downloads, authorized
  direct video URLs, in-app Wikipedia article search and attributed offline
  PDF export, plus YouTube metadata search; no YouTube stream extraction.
- Provider manager, search categories, explicit external-plugin registration,
  error status and execution log.
- Independent dark Qt workspace with Violet as the default accent, ten saved
  color choices, synchronized app titlebar/sidebar/control states, round color
  swatches, Settings cards and an integrated About panel.
- Resizable table columns and updated centered application artwork.
  Native macOS system menus remain controlled by macOS; no system preferences
  are changed.

## Existing search plugins (optional compatibility mode)

Open **Search providers**, check the trust box, and select **Register all detected**. The manager scans existing local compatibility profiles and standard plugin folders. Optionally enter a specific plugin file or folder. For example:

    ~/Desktop/Darkelf-BitTorrent-5.4.0alpha1-Downloads.1eeMrq/compat-profile/qBittorrent/data/nova3/engines/

Original files are preserved. Trusted provider files are copied into local application support storage. No third-party sources are fetched or redistributed by the project. Existing scripts can be enabled or disabled individually. Registration is not a compatibility guarantee or an upstream update check. Do not select Jackett (excluded), helper
modules, or unknown scripts. This is not a sandbox: imported code runs under
your OS account, only on an explicit search. The core application is C++;
legacy provider scripts optionally require an external Python 3 interpreter.
The Settings page allows choosing its full path.

The original compatibility runner implements a limited common interface:
`helpers.retrieve_url`, `helpers.download_file`, `novaprinter.prettyPrinter`,
byte-size helpers and conventional provider class dispatch. Plugins may use
additional APIs, dependencies, or blocked sites and can therefore fail.
Select one provider to debug it, or **All torrent providers** to
search them together. Source licensing does not automatically transfer to
external plugin code. Redistribution of those plugins requires their own
license review; none are included. Use search and download only for content
you may lawfully obtain and share.

## Linux developer build

Install Qt 6 Widgets/Network development files, CMake, a C++20 compiler and
libtorrent-rasterbar 2.x development files, then:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure

## Verification and limitations

Native CI and core tests are provided in GitHub Actions. The release packaging
script builds the application and runs tests before creating a DMG. A successful
build is not proof that every external provider or clean-system GUI works.
The client is an early independent implementation. Peer/tracker detail panels,
automated RSS downloads, fast-resume checkpoints, scheduling and full legacy
plugin coverage remain future work.

## Offline Wikipedia and Linux

Linux Distributions opens directly into its official Debian/Ubuntu catalogue
search. Offline Wikipedia offers two separate views:

- **ZIM Archives**: search collections by language, topic or edition, download a
  ZIM and double-click the completed download in reader-enabled builds.
- **Wikipedia Articles**: choose any supported language, search online and
  select an article. On macOS 11 or later, **Save full-page PDF** loads the
  selected revision in a temporary WebKit session without launching Safari.
  The PDF includes the rendered layout, loaded images and revision credits.
  Scripts can run and fetch external resources. Long pages are split into
  sections. Late images may be missing. Capture stops after 60 seconds,
  240,000 points or 64 MB. Linux and Windows retain text PDF export.
  Select Downloaded ZIMs to search saved archives in reader-enabled builds.

## Release Packaging

The published macOS ARM64 release is signed, notarized and stapled.

The production release script is:

    packaging/release-macos.sh

Local developer previews can be produced using:

    bash packaging/package-macos.sh

Developer previews are distinct from the notarized public distribution.
Windows and Linux preview packages are not published installers for this
release.

See the [published release notes](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases/latest/download/RELEASE_NOTES.md) and
[packaging documentation](packaging/README.md).

Third-party licensing and corresponding-source obligations apply
independently of Apple notarization.

## Integrated media catalogues

Books and comics: search Project Gutenberg via Gutendex (EPUB, TXT, PDF),
Internet Archive books or comics (open item, then select PDF/EPUB/CBZ/CBR/TXT/DjVu),
and Wikimedia Commons PDF files. Archive and Commons results require explicit
public-domain or CC0 metadata; restricted and private Archive files are excluded.
The resulting selection is queued in Direct downloads without opening a browser.
Gutenberg's public-domain status is US-based; local rights may differ.
Metadata is supplied by the external catalogues and is not a guarantee.

Video and YouTube: Wikimedia Commons offers direct public-domain or CC0
video files. Select YouTube search and enter your own YouTube Data API key
(password field, session only, optional DARKELF_YOUTUBE_API_KEY environment
variable). Search results are viewing links, with Copy source, not downloadable
media. No scraping, stream extraction or access-control bypass is implemented.
For files you are authorized to save, paste a direct HTTPS file URL into the
same panel. Official YouTube exports must be obtained via the platform’s
supported mechanisms.

All catalogue requests are on demand and use public HTTPS APIs. The public
Gutendex service is intended for testing/light usage; a production deployment
should arrange a suitable catalogue service. External APIs can be unavailable,
rate-limited, or return incomplete metadata. Existing torrent providers are
unchanged. Fixtures in tests/media_catalog_tests.cpp test parsers and rights
filters without contacting any service.


## Provider reliability and integrated RSS

Transient GET failures receive one bounded retry. A provider that returns HTTP
403 or 429 is not automatically retried and is excluded from general searches
for 15 minutes in the current session. Temporary connection, DNS and timeout
failures have a two-minute cooldown. The original plugins remain registered;
select one explicitly in the search scope to retry it, or use Clear cooldowns
in Search providers. Neither cooldown nor retry changes server access controls.
The log reports the actual error class instead of a generic process error.
Native catalogues also retry temporary failures once and distinguish timeout,
DNS, TLS, response-size and HTTP errors. Same-origin catalogue redirects are
supported; API-key requests do not follow redirects.

Add an HTTPS RSS or Atom subscription directly in Torrent search. Keep Include
RSS feeds enabled for combined results, choose RSS feeds only, or choose an
individual subscription in the provider selector. Search matches feed titles
(not the complete underlying index); the normal category filter applies only to
external torrent providers. Magnet links and recognized torrent enclosures enter
the torrent queue when selected. Ordinary article links are copied, not
downloaded or opened automatically. Subscriptions are saved in local settings
(including the feed URL; avoid putting secrets in a URL if possible). Manage or
remove subscriptions on the RSS feeds panel. No RSS feed is fetched until the
user initiates a search. No automatic downloading is enabled.

These changes cannot make an external server accept a refused request or
guarantee network reachability. No proxy, mirror, or certificate bypass is used.

### RSS discovery and reader

The native RSS workspace includes a curated directory of publisher feed URLs
organized by category. Discover filters locally by publisher, topic/category
or URL, and shows whether a feed is already subscribed. Preview a feed without
subscribing, choose Subscribe, or optionally add the recommended starter feeds.
Existing URLs in My subscriptions remain saved; the directory does not
automatically subscribe users or contact publishers on startup.

My subscriptions supports adding a custom HTTPS feed, unsubscribing, and
reading one or all subscriptions. Articles searches titles and feed-provided
summaries, displays plain-text previews and the source, and supports copying
links. Select **Download PDF** or double-click an article to save it to your
configured download folder. On macOS 11 or later, Darkelf uses a temporary
WebKit session to render the linked HTTPS webpage as a PDF with long pages split into sections,
including the layout and loaded images. Scripts run and the site can contact
third-party servers. Safari cookies and logins are separate. Consent overlays
may appear, and video, delayed images or infinite scrolling may be incomplete.
Capture stops above 60,000 pixels or 64 MB. Other platforms export readable
text. Direct PDFs retain their original content. Duplicate names are numbered.
Use **Copy link** to visit the source manually. Torrent enclosures still queue as torrents.
Search uses the currently delivered feed entries, not historical archives.
RSS requests are queued at most four at a time and use the existing retry,
size limits and cancellation logic. The 64 subscription limit prevents
unbounded work; older saved subscriptions are preserved. General torrent
search still uses only subscribed feeds when the RSS option is enabled.

Publisher references for bundled feeds include
https://www.theguardian.com/help/feeds,
https://e.vnexpress.net/rss, https://vnexpress.net/rss,
https://www.jpl.nasa.gov/rss/, https://kernel.org/faq.html,
https://planet.ubuntu.com/about.html and
https://www.gutenberg.org/ebooks/feeds.html.
Feed availability varies by publisher and network; directory entries are not
a guarantee of a live response or rights to republish publisher content.

### PDF documents

The PDF-only panel includes selectable Wikimedia Commons, Internet Archive,
arXiv, Europe PMC and Gutenberg catalogues. Wikimedia PDF results can include
explicit Creative Commons licenses as well as public-domain works; Archive
results retain explicit public-domain/CC0 checks and reveal actual PDF files.
arXiv uses the Atom API and a three-second minimum interval between queries;
Europe PMC requires its open-access indicator and an OA PDF link. Gutenberg
only provides PDF rows where that edition actually has a PDF. Sources are
searched individually, with pagination where provided. They do not index all
PDFs on the web. Publisher metadata is not a guarantee of rights in every
jurisdiction; check each source's conditions. Direct authorized HTTPS PDF links
can also be saved. The PDF panel requires HTTP 200 and a PDF header before
committing a file and preserves the existing Downloads destination. This
header check is not a full PDF parser, integrity check or malware scanner.

Sidebar destinations use native high-DPI line icons that follow the selected
accent. The PDF Documents panel sits between Books and Comics and Video and
YouTube. No external icon assets or services are needed.

Provider documentation: https://info.arxiv.org/help/api/user-manual.html,
https://europepmc.org/RestfulWebService and
https://commons.wikimedia.org/wiki/Help:PDF.

### Session privacy, ETA and public research

- Settings → Peer protocol: compatible mode permits unencrypted peers; strict
  mode requires legacy BitTorrent MSE/PE encryption (restart to apply).
  This is not a VPN, anonymous networking, or encryption of local files.
  HTTPS direct downloads use TLS with normal certificate validation.
- Transfers and Direct downloads show estimated time remaining based on actual
  payload rate and known remaining bytes. Unknown sizes and stalled transfers
  display an em dash.
- Execution log is limited to 1,000 in-memory lines and cleared at shutdown.
  Disable session logging in Settings or clear the panel immediately.
  Transfer state and preferences remain persistent; system diagnostics and
  imported plugin behavior are outside this guarantee.
- OSINT research: manual, passive DNS and public domain/IP RDAP lookups,
  plus local CVE/vendor/product filtering of the CISA KEV public mirror.
  No background scans, no private/contact data enrichment, and no persisted
  research history. DNS and RDAP services receive the query; online services
  may keep their own logs. Copying results puts them on the system clipboard.

### Local provider storage and macOS permissions

Registered Python provider files are copied into the app's Application Support
directory, under a content-hash namespace. Previously trusted registrations are
migrated once; disabled providers stay disabled. Files that cannot be copied
remain listed but do not run from their original location. Use **Retry local
copies** with the trust checkbox to retry. Original files are never deleted.
Only the registered .py file is copied; plugins needing adjacent third-party
modules or configuration may require additional setup. Ordinary searches do
not scan Desktop directories. To discover providers on Desktop, explicitly
enter the directory in Search providers.

New downloads already use the configured destination automatically; **Use
Downloads** in Settings resets that destination without altering existing
transfers. macOS may request permission once for Downloads or for the first
migration from Desktop. This application does not bypass user consent. A
consistent install location and signing identity can help permissions persist.


## Third-party licensing and source code

Darkelf BitTorrent distributes dynamically linked open-source
libraries, including Qt 6 and libtorrent.

- [Release-specific source assets and records](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases)
- [Third-party notices](THIRD_PARTY_NOTICES.md)
- [Source availability](licensing/SOURCE_AVAILABILITY.md)
- [LGPL library replacement](licensing/LGPL_RELINKING.md)
- [License](LICENSE)

## Reader-enabled distribution

The combined macOS application and its PyPI distribution include libzim and
Xapian under GPL-2.0-or-later, using the GPLv3 option. The combined work is
distributed under GPLv3. Darkelf application source remains LGPL-3.0-only.
See [source archives and build instructions](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases/tag/v0.1.6)
and the Licensing directory in the app. To rebuild with the reader, install
the recorded dependencies and set DARKELF_ZIM_PREFIX to the libzim prefix.
