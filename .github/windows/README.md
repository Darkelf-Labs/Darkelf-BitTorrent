# Windows native CI

This independent Windows x64 job builds the actual Qt/libtorrent GUI executable
with the MSYS2 UCRT64 toolchain. It does not use qBittorrent or the core-only
CMake configuration. Debug builds retain runtime assertions. The existing
Native CI and Security CI workflows are unchanged.

The job runs CTest and the offline Python plugin-host fixtures, verifies the
executable is Windows PE x64, verifies the copied plugin host and records compiler,
package and imported DLL metadata. The metadata artifact contains no app binary.
MSYS2 packages are rolling releases; their versions are recorded, not frozen.
No live torrent searches, application launch, installer creation, signing or
publishing is performed. A successful run proves compilation and these test
checks, not complete Windows GUI or end-user runtime compatibility.

The setup action is pinned to its v2.32.0 commit. See:
- https://github.com/msys2/setup-msys2/releases/tag/v2.32.0
- https://www.msys2.org/docs/environments/
- https://packages.msys2.org/package/mingw-w64-ucrt-x86_64-qt6-base
- https://packages.msys2.org/package/mingw-w64-ucrt-x86_64-libtorrent-rasterbar

GitHub-hosted Windows jobs consume Actions minutes according to the repository's plan.
