"""surbunk: read a stock file straight from the user's ROM image (read-only; offline checks only)."""
import csv, zlib, struct, functools
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
ROM = Path('/workspace/ge/rom.z64')
@functools.lru_cache(None)
def file(name):
    rom = ROM.read_bytes()
    for row in csv.reader((ROOT / 'scripts/filelist.u.csv').open()):
        if len(row) >= 3 and Path(row[2]).name == name:
            data = rom[int(row[0]):int(row[0]) + int(row[1])]
            if data[:2] == b'\x11\x72' and not name.startswith('bg_'): data = zlib.decompress(data[2:], -15)
            return data
    raise KeyError(name)
def stan_tiles(name):
    D = file(name); first = struct.unpack_from('>I', D, 4)[0]
    # header words: [?, firstroom ptr, region slots..., 0]; tiles start at the first-room pointer's offset within the file
    base = struct.unpack_from('>I', D, 8)[0]  # first region slot (N64 address) == first tile
    o = 8
    while struct.unpack_from('>I', D, o)[0]: o += 4
    o += 4; start = o; out = []
    while o + 8 <= len(D):
        idroom, mid, tail = struct.unpack_from('>IHH', D, o)
        n = tail >> 12
        if idroom == 0 or n < 3: break
        pts = [struct.unpack_from('>hhhH', D, o + 8 + 8 * k) for k in range(n)]
        out.append(dict(off=o - start, id=idroom >> 8, room=idroom & 255, n=n, pts=[p[:3] for p in pts], links=[p[3] for p in pts]))
        o += 8 + 8 * n
    return out
def _ptr(v): return v & 0xffffff if v else 0
def _blob(D, off):
    if not off or D[off:off+2] != b'\x11\x72': return None
    return zlib.decompressobj(-15).decompress(D[off+2:])
@functools.lru_cache(None)
def bg(name):
    """rooms {id: dict(org, vtx bytes, pri, sec, offs)} (end record dropped), portals [dict(a,b,pts)]"""
    D = file(name); h = struct.unpack_from('>5I', D, 0)
    rt, pt = _ptr(h[1]), _ptr(h[2]); rooms = {}; r = 1
    while True:
        p, pri, sec, x, y, z = struct.unpack_from('>3I3f', D, rt + 24 * r)
        if p == 0: break
        rooms[r] = dict(org=(x, y, z), offs=(_ptr(p), _ptr(pri), _ptr(sec)), vtx=_blob(D, _ptr(p)), pri=_blob(D, _ptr(pri)), sec=_blob(D, _ptr(sec)))
        r += 1
    last = max(rooms)
    if rooms[last]['vtx'] is None: rooms.pop(last)
    portals = []; o = pt
    while True:
        po, a, b, cb = struct.unpack_from('>IBBH', D, o)
        if po == 0: break
        q = _ptr(po); n = D[q]
        portals.append(dict(i=len(portals), a=a, b=b, cb=cb, pts=[struct.unpack_from('>3f', D, q + 4 + 12 * k) for k in range(n)]))
        o += 8
    return rooms, portals
