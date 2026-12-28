# SPDX-License-Identifier: LGPL-3.0-only
"""Resolve installed native DLL dependencies and generate a per-user NSIS installer."""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

work = Path(sys.argv[1])
rev = sys.argv[2]
if not re.fullmatch(r"[0-9a-f]{12}", rev):
    raise SystemExit("Invalid Git revision")
stage = work / "payload"
toolchain = Path(sys.executable).parent
system = Path(os.environ["SystemRoot"]) / "System32"
files = [p for p in stage.rglob("*") if p.suffix.lower() in (".exe", ".dll")]
seen = set()
while files:
    p = files.pop()
    if p in seen:
        continue
    seen.add(p)
    report = subprocess.check_output(["objdump", "-p", str(p)], text=True)
    for name in re.findall(r"^\s*DLL Name:\s*(\S+)\s*$", report, re.M):
        if not re.fullmatch(r"[A-Za-z0-9_.+-]+\.dll", name, re.I):
            raise SystemExit(f"Unexpected DLL filename: {name}")
        if name.lower().startswith(("api-ms-win-", "ext-ms-win-")):
            continue
        destination = stage / name
        if destination.exists() or (p.parent / name).exists():
            continue
        if (toolchain / name).is_file():
            shutil.copy2(toolchain / name, destination)
            files.append(destination)
        elif not (system / name).is_file():
            raise SystemExit(f"Unresolved DLL: {p.name}: {name}")
(out := work / "output").mkdir(exist_ok=True)
(out / "inspected-windows-binaries.txt").write_text(
    "\n".join(sorted(str(p.relative_to(stage)) for p in seen)) + "\n")
# Uninstall only files we install; never delete user downloads or AppData.
def rel(p):
    s = str(p.relative_to(stage)).replace("/", "\\")
    if any(c in s for c in ('"', '$', '\r', '\n')):
        raise SystemExit(f"Unsupported installer path: {s}")
    return s
lines = [
    'Unicode true',
    'Name "Darkelf BitTorrent Preview"',
    'OutFile "output\\Darkelf-BitTorrent-Windows-x64-preview.exe"',
    f'InstallDir "$LOCALAPPDATA\\Programs\\Darkelf BitTorrent Preview\\{rev}"',
    'RequestExecutionLevel user',
    'Page instfiles',
    'UninstPage uninstConfirm',
    'UninstPage instfiles',
    'Section "Application"',
    'SetShellVarContext current',
    'SetOutPath "$INSTDIR"',
    'File /r "payload\\*"',
    'WriteUninstaller "$INSTDIR\\Uninstall.exe"',
    f'CreateShortcut "$SMPROGRAMS\\Darkelf BitTorrent Preview {rev}.lnk" "$INSTDIR\\Darkelf BitTorrent.exe"',
    'SectionEnd',
    'Section "Uninstall"',
    'SetShellVarContext current',
    f'Delete "$SMPROGRAMS\\Darkelf BitTorrent Preview {rev}.lnk"',
]
lines.extend(f'Delete "$INSTDIR\\{rel(p)}"' for p in sorted(stage.rglob("*")) if p.is_file())
lines.append('Delete "$INSTDIR\\Uninstall.exe"')
lines.extend(f'RMDir "$INSTDIR\\{rel(p)}"' for p in sorted(
    (p for p in stage.rglob("*") if p.is_dir()),
    key=lambda p: len(p.parts), reverse=True))
lines.extend(['RMDir "$INSTDIR"', 'SectionEnd'])
(work / "installer.nsi").write_text("\n".join(lines) + "\n", encoding="utf-8")
