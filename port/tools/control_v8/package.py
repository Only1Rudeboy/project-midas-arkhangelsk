#!/usr/bin/env python3
"""Package an already-built Windows Release; never copies to a PC or runs it."""
import hashlib, json, shutil, subprocess, sys, zipfile
from pathlib import Path
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
BASELINE = "01579940e94ee285ccf8b0bdf818ccbe3954a3cd722ce5682eb37f97b29567df"  # control_v7 release EXE (installed baseline)
def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args], text=True).strip()
def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()
build, out = (Path(p).resolve() for p in sys.argv[1:3])
assert git("branch", "--show-current")=="train-v1", "Wrong branch"
assert not git("status", "--porcelain"), "Commit all source changes first"
cache = (build/"CMakeCache.txt").read_text()
for setting in ("GE_ROMDATA_FALLBACK:BOOL=OFF", "CMAKE_BUILD_TYPE:STRING=Release",
                "CMAKE_HOME_DIRECTORY:INTERNAL="+str(ROOT)):
    assert setting in cache, "Wrong build setting: "+setting
exe = build/"ProjectMidas.exe"
assert exe.read_bytes()[:2]==b"MZ", "Not a Windows EXE"
out.mkdir() # refuse overwriting a prior release
payload=out/"payload";payload.mkdir()
shutil.copy2(exe,payload/exe.name)
change=payload/"CHANGELOG_control_v8.md"
shutil.copy2(HERE/change.name,change)
manifest=dict(version="control_v8",commit=git("rev-parse","HEAD"),branch="train-v1",
              baseline_exe_sha256=BASELINE,exe_sha256=sha(payload/exe.name),
              changelog_sha256=sha(change),architecture="Windows i386",
              configuration="Release",GE_ROMDATA_FALLBACK=False,
              ini_unchanged=True,game_started=False)
(payload/"manifest.json").write_text(json.dumps(manifest,indent=2)+"\n")
installer=out/"install_control_v8.ps1"
installer.write_text((HERE/"install.ps1").read_text().replace("@EXE_SHA256@",manifest["exe_sha256"]))
assert "@EXE_SHA256@" not in installer.read_text()
archive=out/"control_v8.zip"
with zipfile.ZipFile(archive,"w",zipfile.ZIP_DEFLATED,compresslevel=9) as z:
    for p in sorted(payload.iterdir()):
        z.write(p,p.name)
with zipfile.ZipFile(archive) as z:
    assert z.testzip() is None
    assert set(z.namelist())=={"ProjectMidas.exe","manifest.json",change.name}
    assert hashlib.sha256(z.read(exe.name)).hexdigest()==manifest["exe_sha256"]
report=dict(manifest,zip_path=str(archive),zip_sha256=sha(archive),
            installer_path=str(installer),installer_sha256=sha(installer),
            exe_path=str(payload/exe.name))
(out/"release_summary.json").write_text(json.dumps(report,indent=2)+"\n")
print(json.dumps(report,indent=2))
