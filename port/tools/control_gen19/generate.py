#!/usr/bin/env python3
"""control_gen19: build the runtime data for the new generator set of Control
room 19 (port/src/port_gen19_geo.h) from the stock room 19 (asset C streams,
verified byte-identical against the ROM BG by test.sh) and gen19geom.py.

Runtime model (port/src/port_gen19.c, see INTEGRATION.md):
  * room 19's STOCK triangles and vertices stay exactly as they are (bullets,
    impacts, lights, batch bounds, stan: nothing changes);
  * the primary DL gets, at its live G_ENDDL, a G_DL(seg 14 -> snapshot tail)
    followed by G_ENDDL and the MATRIX TAIL (after the end, invisible to every
    BG walker; texLoadFromGdl converts its materials like the rest);
  * per frame room 19's vertex segment points at a snapshot: [live room vertices
    with the 727 stock-block vertices collapsed onto one point (their 390
    triangles become degenerate = not drawn)][generator vertices, 16x units
    around each part pivot][one matrix per part][copy of the converted tail];
  * HQ Mode off, a failed check or no memory: the snapshot keeps the stock
    vertices and the tail is an immediate G_ENDDL (= the stock look).
"""
import struct, math, json, hashlib, sys, os
from pathlib import Path
from collections import Counter, OrderedDict
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import bgroom as B, oldblock as O, mesh as M, gen19geom as GG, sfxbank

ROOT = HERE.parents[2]
OUTH = Path(os.environ.get('G19_OUT_H', ROOT/'port'/'src'/'port_gen19_geo.h'))
K = 16                                   # tail vertex units per BG unit (as control_v13)
ROOM = 19

# ------------------------------------------------------------------ stock room 19
R = B.decode(ROOM)
ORG = R['origin']
PRI = R['lists']['pri']
assert R['nvtx'] == 2210 and len(PRI['tris']) == 1155 and len(R['lists']['sec']['tris']) == 102, (R['nvtx'], len(PRI['tris']))
DLB = B.inflate(B.array_bytes('pri_mapping_binary_%d' % ROOM))
END = PRI['end']
assert struct.unpack_from('>I', DLB, END)[0] == 0xb8000000
def fnv1a(b):
    h = 0x811c9dc5
    for x in b: h = ((h ^ x)*0x01000193) & 0xffffffff
    return h
STOCK_FNV = fnv1a(DLB[:END + 8])
VRAW = B.inflate(B.array_bytes('point_table_binary_%d' % ROOM))
VSTOCK = [struct.unpack_from('>hhhHhh4B', VRAW, i) for i in range(0, R['nvtx']*16, 16)]
_, SEL = O.find(R)
TRIS = {('pri', i): t for i, t in enumerate(PRI['tris'])}; TRIS.update({('sec', i): t for i, t in enumerate(R['lists']['sec']['tris'])})
OLDV = sorted({v for k in SEL for v in TRIS[k]['vi']})
OTHERV = {v for k, t in TRIS.items() if k not in set(SEL) for v in t['vi']}
assert len(SEL) == 390 and len(OLDV) == 727 and not (set(OLDV) & OTHERV), (len(SEL), len(OLDV))

# stock render states per texture (room 19's own opaque list), compressed like control_v13
def compress(st):
    last = {}
    for i, (w0, w1) in enumerate(st):
        op = w0 >> 24
        key = (op, w0 & 0xffff) if op in (0xba, 0xb9) else (op,)
        last[key] = i
    keep = sorted(last.values())
    out = ([st[i] for i in keep if st[i][0] >> 24 == 0xe7] + [st[i] for i in keep if st[i][0] >> 24 not in (0xc0, 0xe7)] +
           [st[i] for i in keep if st[i][0] >> 24 == 0xc0])
    assert all((w0 >> 24) in (0xe7, 0xba, 0xb9, 0xfc, 0xbb, 0xb7, 0xb6, 0xfb, 0xc0) for w0, _ in out), [hex(w0) for w0, _ in out]
    return tuple(out)
STATE = {}
for t in PRI['tris']:
    if t['tex'] is not None and t['tex'] not in STATE:
        st = compress(t['st'])
        # the generator uses the stock texture's own state; force wrap/wrap (no clamp, no mirror) on the texture command
        STATE[t['tex']] = st

# ------------------------------------------------------------------ the new generator
MESH, INFO = GG.build()
M.bake(MESH)
# texture coordinates: shift each triangle by whole 64-texel periods (a multiple of
# every used texture size) so the S10.5 values stay small; the picture is unchanged
def _uvshift(vs):
    ss = math.floor(min(v[3] for v in vs)/64.0)*64.0; tt = math.floor(min(v[4] for v in vs)/64.0)*64.0
    return [v[:3] + [v[3] - ss, v[4] - tt] + v[5:] for v in vs]
MESH.tris = [(p, tx, _uvshift(vs), w, em) for p, tx, vs, w, em in MESH.tris]
for _p, _tx, _vs, _w, _em in MESH.tris:
    for _v in _vs: assert -1000 < _v[3] < 1000 and -1000 < _v[4] < 1000, ('uv span too large', _p, _tx, _vs)
TEXUSED = Counter(t[1] for t in MESH.tris)
missing = [hex(x) for x in TEXUSED if x not in STATE]
assert not missing, 'textures not in room 19\'s opaque list: %r' % missing
def texstate(tex):
    st = list(STATE[tex])
    w0, w1 = st[-1]; assert w0 >> 24 == 0xc0
    st[-1] = (w0 & ~(0x3 << 20) & ~(0x3 << 18) if False else w0, w1)
    return tuple(st)

PARTS = ['static'] + sorted(p for p in INFO.moving)          # matrix index = position
MOV = INFO.moving
def pivot(part): return (-1290.0, 90.0, -1334.0) if part == 'static' or MOV[part]['kind'] == 'blink' else tuple(MOV[part]['pivot'])
def rhaz(x): return int(x + 0.5) if x >= 0 else -int(-x + 0.5)
def qv(v, piv):
    return [rhaz((v[0] - piv[0])*K), rhaz((v[1] - piv[1])*K), rhaz((v[2] - piv[2])*K), int(round(v[3]*32)), int(round(v[4]*32))] + \
           [max(0, min(255, int(round(c)))) for c in v[5:8]] + [255]

def cmd(a, b): return struct.pack('>II', a & 0xffffffff, b & 0xffffffff)
def material(st): return b''.join(cmd(a, b) for a, b in st)
GV = []                     # generator vertices (quantised), in the snapshot after the room vertices
GV_PART = []
PART_RANGE = OrderedDict()
TAIL = bytearray(); NTAIL = 0; CUR = [None]
VTX_REL = 0x00000000        # G_VTX w1 in the stored tail: 0x0e000000 + offset INTO the generator vertex block (relocated live)
MTX_TAG = 0x00800000        # G_MTX w1 in the stored tail: 0x0e800000 + 64*k (relocated live)
for k, part in enumerate(PARTS):
    piv = pivot(part)
    tris = [t for t in MESH.tris if t[0] == part]
    order = {}
    for t in tris: order.setdefault(t[1], len(order))
    tris.sort(key=lambda t: order[t[1]])
    TAIL += cmd(0x01040040, 0x0e000000 | MTX_TAG | k*64)          # G_MTX modelview | mul | push (64 bytes), as control_v13
    v0 = len(GV)
    i = 0
    while i < len(tris):
        tex = tris[i][1]
        if CUR[0] != tex: TAIL += material(texstate(tex)); CUR[0] = tex
        batch = []; bt = []
        while i < len(tris) and tris[i][1] == tex:
            lv = [tuple(qv(v, piv)) for v in tris[i][2]]
            if len(set(tuple(x[:3]) for x in lv)) < 3: i += 1; continue
            need = [v for v in dict.fromkeys(lv) if v not in batch]
            if len(batch) + len(need) > 16: break
            batch += need; bt.append([batch.index(v) for v in lv]); i += 1
        if not batch: continue
        base = len(GV); GV.extend(batch); GV_PART.extend([part]*len(batch))
        TAIL += cmd(0x04000000 | ((len(batch) - 1) << 20) | (len(batch)*16), 0x0e000000 | (VTX_REL + base*16))
        for j in range(0, len(bt), 4):
            w0 = 0xb1000000; w1 = 0
            for kk, (a, b, c) in enumerate(bt[j:j+4]):
                w1 |= ((a << 4) | b) << (kk*8); w0 |= c << (kk*4)
            TAIL += cmd(w0, w1); NTAIL += len(bt[j:j+4])
    TAIL += cmd(0xbd000000, 0)                                       # G_POPMTX
    PART_RANGE[part] = (v0, len(GV) - v0)
TAIL += cmd(0xb8000000, 0)
for v in GV:
    for c in v[:3]: assert -32768 <= c <= 32767, v
GVB = b''.join(struct.pack('>hhhHhh4B', v[0], v[1], v[2], 0, v[3], v[4], *v[5:9]) for v in GV)
NPART = len(PARTS)
TAIL_CAP = (len(TAIL) + 8192 + 15) & ~15          # converted tail (texLoadFromGdl may expand materials)
STUB = cmd(0x06000000, 0) + cmd(0xb8000000, 0)     # G_DL w1 relocated live to 0x0e000000 + tail offset

# old block: AABBs per stock component (bullet impacts on the hidden proxy are dropped there)
OLDBOX = []
import numpy as np
def comp_boxes():
    boxes = [('base plate', (-1572, -1498, 0, 11, -1371, -1296)), ('intake elbow', (-1550, -1466, 11, 85, -1349, -1318)),
             ('casing', (-1466, -1217, 0, 156, -1450, -1217)), ('coupling', (-1217, -1195, 7, 70, -1368, -1305)),
             ('cabinet', (-1204, -1002, 0, 188, -1431, -1231)), ('column', (-1111, -1067, 181, 360, -1335, -1298))]
    allp = np.array([p[:3] for k in SEL for p in TRIS[k]['v']])
    for p in allp:
        assert any(b[0] - 0.01 <= p[0] <= b[1] + 0.01 and b[2] - 0.01 <= p[1] <= b[3] + 0.01 and b[4] - 0.01 <= p[2] <= b[5] + 0.01 for _, b in boxes), p
    return boxes
OLDBOX = comp_boxes()

# sound (ROM sfx.ctl, game id N = SGI sound N-1): both must be held loops
SFX = sfxbank.load()
SND = [dict(name='generator hum', id=246, sym='MAGNETIC_HUM_SFX', gain=0.42, pitch=1.00, near=250.0, far=1300.0, pos=(-1102.0, 100.0, -1336.5)),
       dict(name='turbine run', id=60, sym='ENGINE_ROOM_SFX', gain=0.30, pitch=0.78, near=180.0, far=950.0, pos=(-1340.0, 90.0, -1333.5))]
for s in SND: assert SFX[s['id']]['held'], s

# ------------------------------------------------------------------ header
def arr(name, b):
    lines = ['static const u8 %s[%d] = {' % (name, len(b))]
    for i in range(0, len(b), 24): lines.append('  ' + ','.join('0x%02x' % x for x in b[i:i+24]) + ',')
    return '\n'.join(lines) + '\n};\n'
def lf(p): return tuple(p[i] - ORG[i] for i in range(3))
KIND = dict(static=0, rotate=1, rotate_osc=2, rotate_linked=3, translate=4, blink=5)
h = []
h.append('/* port_gen19_geo.h - GENERATED by port/tools/control_gen19/generate.py, do not edit.')
h.append(' * Control room 19: new generator set (matrix tail of room 19\'s primary DL).')
h.append(' * Inputs: stock room 19 point table / primary DL (asset C streams, = ROM BG), gen19geom.py. */')
h.append('#ifndef PORT_GEN19_GEO_H\n#define PORT_GEN19_GEO_H')
h.append('#define G19_ROOM %d' % ROOM)
h.append('#define G19_K %d   /* tail vertex units per BG unit */' % K)
h.append('#define G19_STOCK_NVTX %d   /* expected live vertex count (checked, fail closed) */' % R['nvtx'])
h.append('#define G19_STOCK_DL_FNV 0x%08xu   /* FNV-1a of the decompressed stock primary DL up to and incl. its G_ENDDL */' % STOCK_FNV)
h.append('#define G19_NVTX %d\n#define G19_NPART %d\n#define G19_NOLD %d\n#define G19_TAIL_TRIS %d' % (len(GV), NPART, len(OLDV), NTAIL))
h.append('#define G19_TAIL_BYTES %d\n#define G19_TAIL_CAP %d' % (len(TAIL), TAIL_CAP))
h.append('static const f32 kG19Origin[3] = {%.1ff,%.1ff,%.1ff};   /* room 19 position (BG world), checked live against getRoomPositionByIndex */' % tuple(ORG))
h.append('/* draw snapshot layout (port_gen19.c): [room vertices][generator vertices][G19_NPART matrices][converted tail copy] */')
h.append('#define G19_SNAP_VOFF (G19_STOCK_NVTX*16)\n#define G19_SNAP_MOFF (G19_SNAP_VOFF + G19_NVTX*16)\n#define G19_SNAP_TOFF (G19_SNAP_MOFF + G19_NPART*64)\n#define G19_SNAP_BYTES (G19_SNAP_TOFF + G19_TAIL_CAP)')
h.append('#define G19_VTX_TAG 0x0e000000u   /* stored tail G_VTX: | offset into the generator vertex block */')
h.append('#define G19_MTX_TAG 0x0e800000u   /* stored tail G_MTX: | 64*part */')
h.append(arr('kG19Vtx', GVB))
h.append(arr('kG19Tail', bytes(TAIL)))
h.append('/* stock-block vertices of room 19 (index, room-local x y z): collapsed in the draw snapshot only */')
h.append('static const s16 kG19Old[G19_NOLD][4] = {' + ','.join('{%d,%d,%d,%d}' % (i, VSTOCK[i][0], VSTOCK[i][1], VSTOCK[i][2]) for i in OLDV) + '};')
h.append('/* parts: kind (0 static 1 rotate 2 rotate_osc 3 rotate_linked 4 translate 5 blink), link part, axis, pivot (room-local), p0..p3:')
h.append(' *  rotate: dps | osc: base deg, amp deg, freq Hz | linked: arm | translate: amp, period s | blink: period s, phase */')
h.append('typedef struct { s32 kind, link, v0, nv; f64 axis[3], piv[3], p[4]; } G19Part;')
rows = []
def dbl(x): x = float(x); return '%.17g' % (0.0 if x == 0 else x)   # exact doubles (= the values motion.py uses)
for k, part in enumerate(PARTS):
    mv = MOV.get(part, dict(kind='static', axis=(0, 1, 0)))
    piv = lf(pivot(part)); ax = mv['axis']; kind = KIND[mv['kind']]
    p = [0.0]*4; link = -1
    if mv['kind'] == 'rotate': p[0] = mv['dps']
    if mv['kind'] == 'rotate_osc': p[:3] = [mv['base'], mv['amp'], mv['freq']]
    if mv['kind'] == 'rotate_linked': p[0] = mv['arm']; link = PARTS.index(mv['link'])
    if mv['kind'] == 'translate': p[:2] = [mv['amp'], mv['period']]
    if mv['kind'] == 'blink': p[:2] = [mv['period'], mv['phase']]
    v0, nv = PART_RANGE[part]
    rows.append('  /* %2d %-12s */ {%d,%d,%d,%d,{%s},{%s},{%s}}' % (k, part, kind, link, v0, nv, ','.join(map(dbl, ax)), ','.join(map(dbl, piv)), ','.join(map(dbl, p))))
h.append('static const G19Part kG19Part[G19_NPART] = {\n' + ',\n'.join(rows) + '\n};')
lamp = [(PARTS.index(n), L['rgb_on'], L['rgb_off']) for n, L in INFO.lamps.items()]
h.append('#define G19_NLAMP %d' % len(lamp))
h.append('static const u8 kG19Lamp[G19_NLAMP][7] = {' + ','.join('{%d,%d,%d,%d,%d,%d,%d}' % (pi, *on, *off) for pi, on, off in lamp) + '};   /* part, rgb on, rgb off */')
h.append('/* stock block components (room-local AABB x0 x1 y0 y1 z0 z1): impacts on the hidden proxy are dropped there */')
h.append('#define G19_NOLDBOX %d' % len(OLDBOX))
h.append('static const f32 kG19OldBox[G19_NOLDBOX][6] = {' + ','.join('{%.1ff,%.1ff,%.1ff,%.1ff,%.1ff,%.1ff}' % (b[0] - ORG[0] - 1, b[1] - ORG[0] + 1, b[2] - ORG[1] + 0.25, b[3] - ORG[1] + 1, b[4] - ORG[2] - 1, b[5] - ORG[2] + 1) for _, b in OLDBOX) + '};')
h.append('/* sounds: ROM sfx id (held loops, checked against the ROM bank), gain, pitch, near/far (BG units), position (BG world) */')
h.append('#define G19_NSND %d' % len(SND))
h.append('static const struct { s32 id; f32 gain, pitch, nearr, farr, pos[3]; } kG19Snd[G19_NSND] = {' +
         ','.join('{%s,%.2ff,%.2ff,%.1ff,%.1ff,{%.1ff,%.1ff,%.1ff}}' % (s['sym'], s['gain'], s['pitch'], s['near'], s['far'], *s['pos']) for s in SND) + '};')
P3 = np.array([v[:3] for t in MESH.tris for v in t[2]])
AABB = (P3.min(0).tolist(), P3.max(0).tolist())
h.append('/* new generator AABB (BG world): x %.1f..%.1f  y %.1f..%.1f  z %.1f..%.1f */' % (AABB[0][0], AABB[1][0], AABB[0][1], AABB[1][1], AABB[0][2], AABB[1][2]))
h.append('#endif')
HTXT = '\n'.join(h) + '\n'
OUTH.write_text(HTXT)
HSHA = hashlib.sha256(HTXT.encode()).hexdigest()

# ------------------------------------------------------------------ report
stock_old_tris = len(SEL)
rep = OrderedDict(header=(str(OUTH.relative_to(ROOT)) if OUTH.is_relative_to(ROOT) else str(OUTH)),   # v18: repo-relative (no worktree path in the report)
                  header_sha256=HSHA, room19_origin=ORG, room19_stock=dict(vtx=R['nvtx'], pri_tris=len(PRI['tris']), sec_tris=len(R['lists']['sec']['tris']),
                  pri_dl_bytes=len(DLB), pri_end=END, stock_dl_fnv='0x%08x' % STOCK_FNV),
                  old_block=dict(tris=stock_old_tris, vtx=len(OLDV), components=OLDBOX),
                  new=dict(tris=len(MESH.tris), tail_tris=NTAIL, vtx=len(GV), parts=NPART, tail_bytes=len(TAIL), tail_cap=TAIL_CAP, vtx_bytes=len(GVB),
                           per_part={p: dict(tris=sum(1 for t in MESH.tris if t[0] == p), vtx=PART_RANGE[p][1]) for p in PARTS},
                           textures={'%d' % k: v for k, v in TEXUSED.items()}, aabb=AABB),
                  snapshot_bytes=R['nvtx']*16 + len(GVB) + NPART*64 + TAIL_CAP,
                  moving={k: {kk: vv for kk, vv in v.items()} for k, v in MOV.items()}, sound=SND)
if 'G19_OUT_H' not in os.environ: (HERE/'geometry.json').write_text(json.dumps(rep, indent=1, default=list) + '\n')
if os.environ.get('G19_PKL'):
    import pickle; pickle.dump(dict(mesh=MESH.tris, info=dict(moving=MOV, lamps=INFO.lamps), parts=PARTS, part_range=PART_RANGE, gv=GV, gv_part=GV_PART, sel=SEL, oldv=OLDV), open(os.environ['G19_PKL'], 'wb'))
print('room 19 stock: %d vtx, %d+%d tris; old block %d tris / %d vtx (not shared)' % (R['nvtx'], len(PRI['tris']), len(R['lists']['sec']['tris']), stock_old_tris, len(OLDV)))
print('new generator: %d tris (tail %d), %d vtx, %d parts, tail %d bytes (cap %d), snapshot %d bytes' % (len(MESH.tris), NTAIL, len(GV), NPART, len(TAIL), TAIL_CAP, rep['snapshot_bytes']))
print('AABB new: x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f' % (AABB[0][0], AABB[1][0], AABB[0][1], AABB[1][1], AABB[0][2], AABB[1][2]))
print('header %s sha256 %s' % (OUTH, HSHA))
