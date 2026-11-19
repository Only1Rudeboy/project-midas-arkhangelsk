"""Arkhangelsk P1: read-only measurements of Dam / Facility / Runway (ROM via surbunk/sbrom). No writes into the build."""
import sys, struct, re, json
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'surbunk'))
import sbrom
SET = Path(__file__).resolve().parents[3] / 'assets/obseg/setup'
LV = {'dam': ('bg_dam_all_p.bin', 'Tbg_dam_all_p_stanZ.bin', 'UsetupdamZ.c', 0.23363999),
      'ark': ('bg_ark_all_p.bin', 'Tbg_ark_all_p_stanZ.bin', 'UsetuparkZ.c', 1.20648),
      'run': ('bg_run_all_p.bin', 'Tbg_run_all_p_stanZ.bin', 'UsetuprunZ.c', 0.089571431),
      'sevx': ('bg_sevx_all_p.bin', 'Tbg_sevx_all_p_stanZ.bin', 'UsetupsevxZ.c', 0.45445713),
      'sev': ('bg_sev_all_p.bin', 'Tbg_sev_all_p_stanZ.bin', 'UsetupsevbunkerZ.c', 0.53931433)}
def vtx(b): return [struct.unpack_from('>hhh', b, i) for i in range(0, len(b) - 15, 16)]
def measure(k):
    bgf, stf, sf, sc = LV[k]
    D = sbrom.file(bgf); rooms, portals = sbrom.bg(bgf); tiles = sbrom.stan_tiles(stf)
    R = {}; comp = 0; decomp = 0; maxloc = 0
    for r, v in rooms.items():
        o = v['org']; vs = vtx(v['vtx'] or b'')
        decomp += len(v['vtx'] or b'') + len(v['pri'] or b'') + len(v['sec'] or b'')
        if not vs: continue
        maxloc = max(maxloc, max(max(abs(c) for c in p) for p in vs))
        P = [(p[0] + o[0], p[1] + o[1], p[2] + o[2]) for p in vs]
        xs, ys, zs = zip(*P)
        R[r] = dict(n=len(vs), bb=[min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)])
    allb = [b['bb'] for b in R.values()]
    bb = [min(b[0] for b in allb), max(b[1] for b in allb), min(b[2] for b in allb), max(b[3] for b in allb), min(b[4] for b in allb), max(b[5] for b in allb)]
    st = [t for t in tiles]; ty = [p[1] for t in st for p in t['pts']]
    src = (SET / sf).read_text()
    def cnt(name):
        m = re.search(name + r'\[\] = \{(.*?)\n\};', src, re.S)
        return len(re.findall(r'^\s*\{', m.group(1), re.M)) if m else None
    pads = cnt('PadRecord padlist'); bp = cnt('BoundPadRecord pad3dlist')
    ai = len(set(re.findall(r'^u8 ai_(\d+)\[\]|^s32 ai_(\d+)\[\]', src, re.M))) or len(re.findall(r'^\w+ ai_\w+\[\] = \{', src, re.M))
    wp = len(re.findall(r'^s32 path_neighbors_\d+', src, re.M))
    return dict(level=k, scale=sc, bg_file=len(D), rooms=len(rooms), geo_rooms=len(R), portals=len(portals), tiles=len(tiles),
                tile_rooms=len({t['room'] for t in tiles}), maxloc=maxloc, decomp=decomp, bbox_auth=bb,
                bbox_live=[c * sc for c in bb], stan_y=[min(ty), max(ty)], pads=pads, pad3d=bp, waypoints=wp, ai=ai,
                roomsbb=R)
if __name__ == '__main__':
    out = {}
    for k in sys.argv[1:] or ['dam', 'ark', 'run', 'sevx', 'sev']:
        m = measure(k); out[k] = m
        print(k, {a: (round(b, 1) if isinstance(b, float) else ([round(c) for c in b] if isinstance(b, list) else b)) for a, b in m.items() if a != 'roomsbb'})
    json.dump(out, open('/workspace/ge/ark/measure.json', 'w'), indent=0)
def textures(k):
    """distinct BG texture ids (0xC0 GBI words, id = w1 & 0xfff) over all room DLs"""
    rooms, _ = sbrom.bg(LV[k][0]); S = set(); per = []
    for r, v in rooms.items():
        s = set()
        for b in (v['pri'], v['sec']):
            if not b: continue
            for i in range(0, len(b) - 7, 8):
                w0, w1 = struct.unpack_from('>II', b, i)
                if w0 >> 24 == 0xc0: s.add(w1 & 0xfff)
        S |= s; per.append(len(s))
    return S, max(per)
