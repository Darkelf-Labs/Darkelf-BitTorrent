# Third-party dependencies

This source archive includes no third-party executable, library or search plugin.
Dependencies are installed separately by the local developer. Do not remove
their attribution, license notices or source/relinking rights.

- Qt 6 Core, Gui, Widgets and Network: dynamically linked, under the applicable
  Qt open-source licensing terms (LGPL-3.0 option for these modules); see
  https://www.qt.io/development/open-source-lgpl-obligations
- libtorrent-rasterbar: BSD-3-Clause; Arvid Norberg and contributors,
  https://www.libtorrent.org/. The exact installed version's copyright
  and BSD license must be preserved in any binary distribution.
- Python 3 is an optional external interpreter, with its own PSF license and
  third-party packages. It is only used for external plugins. The project
  does not ship those plugins, their runtime or their dependencies.
- Kiwix, Debian and Ubuntu are independent services and trademarks; the
  application links to their public download catalogues without bundling content.

Before distributing a DMG, wheel, app bundle or other binary, inventory the
actual library versions and their transitive dependencies (including Boost and
TLS libraries), include their exact license texts and notices, and meet the
corresponding-source and replacement/relinking requirements for LGPL libraries.
This package is source plus a development build script, not a release-ready DMG.

## Reader-enabled distribution

The combined macOS application and its PyPI distribution include libzim and
Xapian under GPL-2.0-or-later, using the GPLv3 option. The combined work is
distributed under GPLv3. Darkelf application source remains LGPL-3.0-only.
See [source archives and build instructions](https://github.com/Darkelf-Labs/Darkelf-BitTorrent/releases/tag/v0.1.6)
and the Licensing directory in the app. To rebuild with the reader, install
the recorded dependencies and set DARKELF_ZIM_PREFIX to the libzim prefix.
