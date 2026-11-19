"""Room extraction for Bunker 2 (bg_sevb_all_p; copied from control_lab) straight from the stock BG.

Reads a room's point table / primary + secondary DL from the asset C file
(each array is a 0x1172 + raw-deflate block, exactly the bytes in the ROM BG)
and decodes vertices + triangles with the same opcode rules as control_v13
(0x04 G_VTX, 0xB1 G_TRI4, 0xBF G_TRI1, 0xB8 G_ENDDL, whitelist for state).
Vertices are returned in WORLD coordinates (room origin added)."""
import re, struct, zlib, hashlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
BGC = ROOT / 'assets/obseg/bg/bg_sevb_all_p.c'
_srcs = {}
def use(level='sevb'):
    global BGC, _src
    _srcs[str(BGC)] = _src
    BGC = ROOT / ('assets/obseg/bg/bg_%s_all_p.c' % level); _src = _srcs.get(str(BGC))
STATE_OPS = {0xe7, 0xba, 0xb9, 0xfc, 0xbb, 0xb7, 0xb6, 0xfb, 0xc0, 0xbc, 0xbd, 0xbe, 0x03, 0x06}
_src = None

def src():
    global _src
    if _src is None: _src = BGC.read_text()
    return _src

def array_bytes(name):
    m = re.search(r'u32 %s\[\] = \{(.*?)\};' % re.escape(name), src(), re.S)
    if not m: return None
    words = [int(w, 16) for w in re.findall(r'0x([0-9A-Fa-f]{8})', m.group(1))]
    return b''.join(struct.pack('>I', w) for w in words)

def inflate(blob):
    assert blob[:2] == b'\x11\x72', 'not a 1172 block'
    return zlib.decompressobj(-15).decompress(blob[2:])

def room_origin(room):
    rows = re.findall(r'\{&point_table_binary_(\d+),[^}]*?, (-?[\d.]+), (-?[\d.]+), (-?[\d.]+)\}', src())
    for r, x, y, z in rows:
        if int(r) == room: return (float(x), float(y), float(z))
    raise KeyError(room)

def portals_of(room):
    out = []
    tbl = re.findall(r'\{&portal_(\d+), 0x([0-9A-F]+), 0x([0-9A-F]+), 0x[0-9A-F]{4}\}', src())
    pts = {int(i): [float(v) for v in s.split(',')] for i, s in re.findall(r'struct portal_\d+_point portal_(\d+) = \{\d+, 0, 0, 0, (.*?)\};', src())}
    for i, a, b in tbl:
        i, a, b = int(i), int(a, 16), int(b, 16)
        if room in (a, b):
            v = pts[i]; out.append(dict(index=i, rooms=(a, b), pts=[tuple(v[k:k+3]) for k in range(0, len(v), 3)]))
    return out

def decode(room):
    org = room_origin(room)
    raw = inflate(array_bytes('point_table_binary_%d' % room))
    V = [struct.unpack_from('>hhhHhh4B', raw, i) for i in range(0, len(raw) - 15, 16)]
    res = dict(room=room, origin=org, nvtx=len(V), vtx_sha=hashlib.sha256(raw).hexdigest(), lists={})
    for lname in ('pri', 'sec'):
        blob = array_bytes('%s_mapping_binary_%d' % (lname, room))
        if blob is None: continue
        D = inflate(blob)
        cache = [None]*16; states = []; tris = []; vused = set(); end = None; unknown = set()
        for off in range(0, len(D) - 7, 8):
            w0, w1 = struct.unpack_from('>II', D, off); op = w0 >> 24
            if op == 0x04:
                n = ((w0 >> 20) & 15) + 1; idx = (w0 >> 16) & 15; base = (w1 & 0xffffff)//16
                cache[idx:idx+n] = range(base, base+n)
            elif op == 0xb1:
                for k in range(4):
                    a, b, c = (w1 >> (k*8+4)) & 15, (w1 >> (k*8)) & 15, (w0 >> (k*4)) & 15
                    if a == b == c == 0: continue
                    tris.append(dict(off=off, k=k, vi=[cache[i] for i in (a, b, c)], st=tuple(states)))
            elif op == 0xbf:
                a, b, c = ((w1 >> 16) & 0xff)//10, ((w1 >> 8) & 0xff)//10, (w1 & 0xff)//10
                tris.append(dict(off=off, k=-1, vi=[cache[i] for i in (a, b, c)], st=tuple(states)))
            elif op == 0xb8:
                end = off; break
            else:
                if op not in STATE_OPS: unknown.add(op)
                states.append((w0, w1))
        for t in tris:
            vs = [V[i] for i in t['vi']]
            t['v'] = [[v[0]+org[0], v[1]+org[1], v[2]+org[2], v[4], v[5], v[6], v[7], v[8], v[9]] for v in vs]
            tex = [w1 for w0, w1 in t['st'] if w0 >> 24 == 0xc0]
            t['tex'] = (tex[-1] & 0xfff) if tex else None
        res['lists'][lname] = dict(tris=tris, end=end, bytes=len(D), unknown_ops=sorted(unknown), sha=hashlib.sha256(D).hexdigest())
    return res
