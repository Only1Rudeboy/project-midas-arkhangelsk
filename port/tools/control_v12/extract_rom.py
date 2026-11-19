#!/usr/bin/env python3
"""Extract unmodified Control stan/BG for offline production-converter tests."""
import csv, hashlib, json, re, sys, zlib
from pathlib import Path
root=Path(__file__).resolve().parents[3]
rom=Path(sys.argv[1]).read_bytes()
assert rom[:4]==bytes.fromhex("80371240"), "z64 byte order required"
out=Path(sys.argv[2]);out.mkdir(parents=True,exist_ok=True)
report={"rom_sha256":hashlib.sha256(rom).hexdigest()}
# Catch drift from the real production Control scale.
assert re.search(r'LEVELID_CONTROL,.*?0\.49886572,', (root/"src/game/bg.c").read_text())
for row in csv.reader((root/"scripts/filelist.u.csv").open()):
    if len(row)<3: continue
    name=row[2]
    if name.endswith("Tbg_arec_all_p_stanZ.bin") or name.endswith("bg_arec_all_p.bin") or name.endswith("UsetupcontrolZ.bin"):
        data=rom[int(row[0]):int(row[0])+int(row[1])]
        if name.endswith("stanZ.bin") or name.endswith("UsetupcontrolZ.bin"):
            assert data[:2]==bytes.fromhex("1172")
            data=zlib.decompress(data[2:],-15)
        path=out/Path(name).name;path.write_bytes(data)
        report[path.name]={"bytes":len(data),"sha256":hashlib.sha256(data).hexdigest()}
(out/"rom_inputs.json").write_text(json.dumps(report,indent=2)+"\n")
print(json.dumps(report,indent=2))
