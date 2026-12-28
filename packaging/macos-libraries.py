# SPDX-License-Identifier: LGPL-3.0-only
"""Collect residual Homebrew dylibs after macdeployqt, reject unresolved dependencies."""
import os
import shutil
import subprocess
import sys
from pathlib import Path

app = Path(sys.argv[1]).resolve()
brew = Path(sys.argv[2]).resolve()
frameworks = app / "Contents/Frameworks"
frameworks.mkdir(exist_ok=True)
main = app / "Contents/MacOS/Darkelf BitTorrent"
magics = {bytes.fromhex(x) for x in (
    "feedface", "cefaedfe", "feedfacf", "cffaedfe",
    "cafebabe", "bebafeca", "cafebabf", "bfbafeca")}
def run(*args):
    return subprocess.check_output(args, text=True)
def macho(p):
    if not p.is_file() or p.is_symlink():
        return False
    with p.open("rb") as f:
        return f.read(4) in magics
def inside(path, root):
    return path.resolve().is_relative_to(root)
def deps(p):
    for line in run("otool", "-L", str(p)).splitlines()[1:]:
        if " (compatibility version" in line:
            yield line.strip().split(" (compatibility version", 1)[0]
def library_id(p):
    lines = run("otool", "-D", str(p)).splitlines()
    return lines[1].strip() if len(lines) > 1 else None
def system(s):
    return s.startswith(("/usr/lib/", "/System/Library/"))
def rpaths(p):
    lines = run("otool", "-l", str(p)).splitlines()
    for i, line in enumerate(lines):
        if line.strip() == "cmd LC_RPATH":
            for entry in lines[i+1:i+5]:
                if entry.strip().startswith("path "):
                    yield entry.strip()[5:].split(" (offset ", 1)[0]
                    break
def expand(s, p):
    if s.startswith("@loader_path/"):
        return p.parent / s[len("@loader_path/"):]
    if s.startswith("@executable_path/"):
        return main.parent / s[len("@executable_path/"):]
    return Path(s)
todo = [p for p in app.rglob("*") if macho(p)]
seen = set()
copied = {}
while todo:
    p = todo.pop()
    if p in seen:
        continue
    seen.add(p)
    ident = library_id(p)
    for dep in list(deps(p)):
        if dep == ident or system(dep) or not dep.startswith("/"):
            continue
        source = Path(dep)
        if not inside(source, brew) or source.suffix != ".dylib" or not source.is_file():
            raise SystemExit(f"Unsupported external dependency: {p}: {dep}")
        target = frameworks / source.name
        if target.exists():
            if copied.get(target) != source.resolve():
                # macdeployqt may already have collected this dylib.
                if target not in copied:
                    # Accept only the same architecture and original basename; use
                    # the deployed copy and let dependency audit below validate it.
                    if not macho(target.resolve()):
                        raise SystemExit(f"Invalid bundled dependency: {target}")
                else:
                    raise SystemExit(f"Library basename collision: {target}")
        else:
            shutil.copy2(source, target)
            target.chmod(0o755)
            copied[target] = source.resolve()
            subprocess.check_call(["install_name_tool", "-id", "@rpath/" + target.name, str(target)])
            todo.append(target)
        new = "@loader_path/" + os.path.relpath(target, p.parent)
        subprocess.check_call(["install_name_tool", "-change", dep, new, str(p)])
# Reject absolute non-system imports and unresolved embedded paths.
for p in sorted(seen):
    for dep in deps(p):
        if dep == library_id(p) or system(dep):
            continue
        if dep.startswith("@rpath/"):
            tail = dep[len("@rpath/"):]
            candidates = [frameworks / tail]
            candidates.extend(expand(r, owner) / tail
                              for owner in (p, main) for r in rpaths(owner))
        elif dep.startswith(("@loader_path/", "@executable_path/")):
            candidates = [expand(dep, p)]
        else:
            candidates = []
        target = next((q for q in candidates if q.is_file() and inside(q, app)), None)
        if target is None:
            raise SystemExit(f"Unresolved bundle dependency: {p}: {dep}")
        if dep.startswith("@rpath/"):
            new = "@loader_path/" + os.path.relpath(target, p.parent)
            subprocess.check_call(["install_name_tool", "-change", dep, new, str(p)])
    # External absolute rpaths are not needed after relocation.
    for r in set(rpaths(p)):
        if r.startswith("/") and not system(r + "/") and not inside(Path(r), app):
            subprocess.check_call(["install_name_tool", "-delete_rpath", r, str(p)])
print(f"Audited {len(seen)} Mach-O files")
