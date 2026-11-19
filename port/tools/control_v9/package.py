#!/usr/bin/env python3
"""control_v9: package an already-built Windows Debug exe (same configuration as
the translation builds) with SDL2.dll, changelog, test report and previews.
Never copies to a PC, never runs the game.
usage: package.py build_win_dir out_dir PRUEFBERICHT.txt previews_dir"""
import hashlib, json, shutil, subprocess, sys
from pathlib import Path
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
def git(*args): return subprocess.check_output(["git", "-C", str(ROOT), *args], text=True).strip()
def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
build, out, report, prev = (Path(p).resolve() for p in sys.argv[1:5])
assert git("branch", "--show-current") == "train-v1", "Wrong branch"
assert not git("status", "--porcelain", "--untracked-files=no"), "Commit all source changes first"
cache = (build/"CMakeCache.txt").read_text()
for setting in ("GE_ROMDATA_FALLBACK:BOOL=OFF", "CMAKE_BUILD_TYPE:STRING=Debug", "CMAKE_HOME_DIRECTORY:INTERNAL="+str(ROOT)):
    assert setting in cache, "Wrong build setting: "+setting
exe = build/"ProjectMidas.exe"
assert exe.read_bytes()[:2] == b"MZ", "Not a Windows EXE"
assert git("rev-parse", "--short=9", "HEAD").encode() in exe.read_bytes(), "exe was not built from HEAD"
out.mkdir()   # refuse overwriting a prior release
shutil.copy2(exe, out/exe.name); shutil.copy2(build/"SDL2.dll", out/"SDL2.dll")
shutil.copy2(HERE/"CHANGELOG_control_v9.md", out/"CHANGELOG_control_v9.md")
shutil.copy2(report, out/"PRUEFBERICHT.txt")
(out/"vorschau").mkdir()
for p in sorted(prev.glob("*.png")): shutil.copy2(p, out/"vorschau"/p.name)
manifest = dict(version="control_v9", commit=git("rev-parse", "HEAD"), branch="train-v1",
                exe_sha256=sha(out/exe.name), architecture="Windows i386", configuration="Debug",
                GE_ROMDATA_FALLBACK=False, installed=False, game_started=False)
(out/"manifest.json").write_text(json.dumps(manifest, indent=2)+"\n")
files = sorted(p for p in out.rglob("*") if p.is_file() and p.name != "SHA256SUMS.txt")
(out/"SHA256SUMS.txt").write_text("".join("%s  %s\n" % (sha(p), p.relative_to(out).as_posix()) for p in files))
print(json.dumps(manifest, indent=2))
