"""surbunk: stock data of Surface 1 (sevx) and Bunker 1 (sev). BG + stan come straight from the ROM image (sbrom; the
asset C of Bunker's stan is an older variant: 1065 vs 1066 tiles), setup pads still from the asset C (checked in P3).
Read-only; nothing here writes ROM data into the build. Used by the offline checks and the generator."""
import re, struct, zlib, functools
from pathlib import Path
R = Path(__file__).resolve().parents[3] / 'assets/obseg'
LV = {'S': ('sevx', 'UsetupsevxZ.c'), 'B': ('sev', 'UsetupsevbunkerZ.c')}
TILE_RE = re.compile(r'StandTile tile_(\d+) = \{\s*(0x[0-9a-fA-F]+), (0x[0-9a-fA-F]+),\s*(0x[0-9a-fA-F]+),\s*(0x[0-9a-fA-F]+), (0x[0-9a-fA-F]+), (0x[0-9a-fA-F]+),\s*(\d+),\s*(0x[0-9a-fA-F]+), (0x[0-9a-fA-F]+), (0x[0-9a-fA-F]+),\s*\{(.*?)\n\s*\}\s*\n\};', re.S)
@functools.lru_cache(None)
def stan(lv):
    src = (R / ('stan/Tbg_%s_all_p_stanZ.c' % LV[lv][0])).read_text(); out = []
    for m in TILE_RE.finditer(src):
        raw = re.findall(r'\{(-?\d+), (-?\d+), (-?\d+), (0x[0-9a-fA-F]+)\}', m.group(12))
        h = lambda k: int(m.group(k), 16)
        out.append(dict(i=int(m.group(1)), name=h(2), room=h(3), special=h(4), rgb=(h(5), h(6), h(7)), hdr=(h(9), h(10), h(11)),
                        pts=[tuple(int(v) for v in p[:3]) for p in raw], links=[int(p[3], 16) for p in raw]))
    return out
@functools.lru_cache(None)
def bgtext(lv): return (R / ('bg/bg_%s_all_p.c' % LV[lv][0])).read_text()
@functools.lru_cache(None)
def rooms(lv):
    """room id -> (x,y,z) origin, in table order (id = index)"""
    b = bgtext(lv); s = b[b.index('room_data_table[]'):]; s = s[:s.index('};')]
    out = {}; i = 0
    for line in s.split('\n')[1:]:
        m = re.search(r'\{(.*?), (-?[\d.]+), (-?[\d.]+), (-?[\d.]+)\}', line)
        if not m: continue
        if i and 'point_table_binary' in m.group(1): out[i] = tuple(float(m.group(k)) for k in (2, 3, 4))
        i += 1
    out.pop(max(out))   # last record = end record (sizes only, no geometry)
    return out
def _blob(lv, name):
    m = re.search(r'u32 %s\[\] = \{(.*?)\};' % name, bgtext(lv), re.S)
    if not m: return b''
    b = b''.join(struct.pack('>I', int(x, 16)) for x in re.findall(r'0x[0-9a-fA-F]+', m.group(1)))
    assert b[:2] == b'\x11\x72'; return zlib.decompressobj(-15).decompress(b[2:])
@functools.lru_cache(None)
def vtx(lv, r):
    """[(x,y,z) local s16, s,t, rgba] of room r"""
    b = _blob(lv, 'point_table_binary_%d' % r)
    return [struct.unpack('>hhhhhhBBBB', b[i:i+16])[:6] + (b[i+12:i+16],) for i in range(0, len(b) - 15, 16)]
@functools.lru_cache(None)
def portals(lv):
    b = bgtext(lv); P = {}
    for i, a, c in re.findall(r'\{&portal_(\d+), 0x([0-9A-Fa-f]+), 0x([0-9A-Fa-f]+), 0x[0-9A-Fa-f]{4}\}', b): P[int(i)] = dict(i=int(i), a=int(a, 16), b=int(c, 16))
    for m in re.finditer(r'struct portal_\d+_point portal_(\d+) = \{(\d+), 0, 0, 0, (.*?)\};', b):
        v = [float(x) for x in m.group(3).split(',')]; P[int(m.group(1))]['pts'] = [tuple(v[k:k+3]) for k in range(0, len(v), 3)]
    return [P[k] for k in sorted(P)]
@functools.lru_cache(None)
def setuptext(lv): return (R / ('setup/' + LV[lv][1])).read_text()
def padblock(lv, name):
    blk = setuptext(lv).split(name + '[] = {', 1)[1].split('\n};', 1)[0]; out = []
    for m in re.finditer(r'\{ \{(-?[\d.e+-]+)f?, (-?[\d.e+-]+)f?, (-?[\d.e+-]+)f?\}, \{([^}]*)\}, \{([^}]*)\}, (?:"([^"]*)"|NULL)', blk):
        f = lambda t: [float(x.strip().rstrip('f')) for x in t.split(',')]
        out.append(dict(pos=(float(m.group(1)), float(m.group(2)), float(m.group(3))), up=f(m.group(4)), look=f(m.group(5)), name=m.group(6)))
    return out
def pads(lv): return padblock(lv, 'PadRecord padlist')
def bpads(lv): return padblock(lv, 'BoundPadRecord pad3dlist')

# --- ROM-backed overrides (authoritative) ---
import sbrom
_BG = {'S': 'bg_sevx_all_p.bin', 'B': 'bg_sev_all_p.bin'}; _ST = {'S': 'Tbg_sevx_all_p_stanZ.bin', 'B': 'Tbg_sev_all_p_stanZ.bin'}
@functools.lru_cache(None)
def rooms(lv): return {r: v['org'] for r, v in sbrom.bg(_BG[lv])[0].items()}
@functools.lru_cache(None)
def vtx(lv, r):
    b = sbrom.bg(_BG[lv])[0][r]['vtx']
    return [struct.unpack('>hhhhhh', b[i:i+12]) + (b[i+12:i+16],) for i in range(0, len(b) - 15, 16)]
def roomdata(lv, r): return sbrom.bg(_BG[lv])[0][r]
@functools.lru_cache(None)
def portals(lv): return sbrom.bg(_BG[lv])[1]
@functools.lru_cache(None)
def stan(lv):
    return [dict(i=k, off=t['off'], name=t['id'], room=t['room'], pts=t['pts'], links=t['links']) for k, t in enumerate(sbrom.stan_tiles(_ST[lv]))]
