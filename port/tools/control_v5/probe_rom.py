#!/usr/bin/env python3
"""Prove the Control BG table count and extract test input; never starts a game."""
import csv, hashlib, json, struct, sys
from pathlib import Path
root = Path(__file__).resolve().parents[3]
rom = Path(sys.argv[1]).read_bytes()
assert rom[:4] == bytes.fromhex("80371240"), "Supply a z64-order ROM"
with (root / "scripts/filelist.u.csv").open() as f:
    row = next(r for r in csv.reader(f) if len(r)>2 and r[2]=="assets/obseg/bg/bg_arec_all_p.bin")
bg = rom[int(row[0]):int(row[0])+int(row[1])]
word = lambda o: struct.unpack_from(">I", bg, o)[0]
room, portal, vis = (word(o)&0xffffff for o in (4,8,12))
n=0
while word(portal+8*n):
    n+=1
maxrooms=0
while word(room+24*(maxrooms+1)+4):
    maxrooms+=1
report = dict(rom_sha256=hashlib.sha256(rom).hexdigest(), bg_sha256=hashlib.sha256(bg).hexdigest(),
              portal_table_count=n, maxrooms=maxrooms, room_table_entries=(vis-room)//24,
              room93_primary=word(room+24*93+4), room94_primary=word(room+24*94+4))
assert n==141 and maxrooms==92 and report["room93_primary"]==report["room94_primary"]==0
Path(sys.argv[2]).write_bytes(bg)
print(json.dumps(report, indent=2))
