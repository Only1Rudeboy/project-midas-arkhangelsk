#!/usr/bin/env python3
"""sight_v17: unmodified ROM inputs for the multi-level offline test (levels from argv[3:], as <bg>:<setup>, e.g. ark:ark).

Stan / setup files are inflated (0x1172 + raw deflate); the BG files stay as in
the ROM. rooms_<bg>.pack carries every room's inflated point table, primary and
secondary display list exactly as the ROM stores them (big-endian), so the C
harness can build the live (host-order) room buffers the game's room loader
produces. Format: 'RPK1', u32 count, then per room: u32 room, u32 nvtxbytes,
u32 npribytes, u32 nsecbytes, data. All big-endian."""
import csv, hashlib, json, struct, sys, zlib
from pathlib import Path
root = Path(__file__).resolve().parents[3]
rom = Path(sys.argv[1]).read_bytes()
assert rom[:4] == bytes.fromhex("80371240"), "z64 byte order required"
out = Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)
report = {"rom_sha256": hashlib.sha256(rom).hexdigest()}
WANT = []
for a in sys.argv[3:]:
    bgn, setup = a.split(":")
    WANT += ["bg_%s_all_p.bin" % bgn, "Tbg_%s_all_p_stanZ.bin" % bgn, "Usetup%sZ.bin" % setup]
WANT = tuple(dict.fromkeys(WANT))
def ptr(v): return v & 0xffffff if v else 0
def blob(D, off):
    if D[off:off+2] != b'\x11\x72': return None
    return zlib.decompress(D[off+2:], -15)
def pack(D):
    rt = ptr(struct.unpack_from('>5I', D, 0)[1]); rooms = []; r = 1
    while True:
        p, pri, sec, x, y, z = struct.unpack_from('>3I3f', D, rt + 24*r)
        if p == 0: break
        V = blob(D, ptr(p)) if p else None
        if V is not None:
            P = blob(D, ptr(pri)) if pri else b''
            S = blob(D, ptr(sec)) if sec else b''
            rooms.append((r, V, P or b'', S or b''))
        r += 1
    o = bytearray(b'RPK1' + struct.pack('>I', len(rooms)))
    for r, V, P, S in rooms:
        o += struct.pack('>4I', r, len(V), len(P), len(S)) + V + P + S
    return bytes(o), len(rooms), (rooms[-1][0] if rooms else 0)
found = set()
for row in csv.reader((root/"scripts/filelist.u.csv").open()):
    if len(row) < 3: continue
    name = Path(row[2]).name
    if name not in WANT: continue
    data = rom[int(row[0]):int(row[0])+int(row[1])]
    if not name.startswith("bg_"):
        assert data[:2] == bytes.fromhex("1172"), name
        data = zlib.decompress(data[2:], -15)
    (out/name).write_bytes(data); found.add(name)
    report[name] = {"bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}
    if name.startswith("bg_"):
        pk, n, last = pack(data)
        pn = "rooms_" + name[3:-len("_all_p.bin")] + ".pack"
        (out/pn).write_bytes(pk)
        report[pn] = {"rooms_with_geometry": n, "highest_room": last, "sha256": hashlib.sha256(pk).hexdigest()}
assert found == set(WANT), sorted(set(WANT) - found)
(out/"rom_inputs.json").write_text(json.dumps(report, indent=2) + "\n")
print(json.dumps(report, indent=2))
