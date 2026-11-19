#!/usr/bin/env python3
"""control_v7: build the runtime BG/stan data for the new room 93 north of 85.

Inputs are the audited stock Control room 85 streams (point_table/pri_mapping,
decompressed from the stock BG).  Room 93 is assembled from room 85's own
triangles (walls, pillars, rocky ceiling: same textures, UVs, vertex colours,
301-unit height), translated into the courtyard north of 85.  Only the blast
door opening is clipped out of room 85's north wall.  The ventilation plant
(air handling unit, intake/exhaust ducts into the ceiling) is authored here.
No ROM or asset file is modified: the arrays feed the live BG/stan hooks.
"""
from pathlib import Path
import struct, math, json, hashlib, sys
from shapely.geometry import Polygon, Point, LineString, box
from shapely.ops import unary_union
import shapely

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[1] / 'src' / 'port_controlpatch_geo.h'
ORIGIN = (-1358, 153, -17)          # room 85 origin; room 93 reuses it
CEIL = 301                          # measured: room 85 ceiling plane (rock bumps to 306)

# ------------------------------------------------------------------ stock 85
RAW = (HERE / 'point_table_binary_85.bin').read_bytes()
V = [list(struct.unpack_from('>hhhHhh4B', RAW, i)) for i in range(0, len(RAW), 16)]
D = bytearray((HERE / 'pri_mapping_binary_85.bin').read_bytes())
assert hashlib.sha256(RAW).hexdigest().startswith('e449570c44ce9245')
assert hashlib.sha256(bytes(D)).hexdigest().startswith('c3a33b212a58128e')

def W(v):  # vertex -> world [x,y,z,s,t,r,g,b,a] (s,t raw S10.5)
    return [v[0]+ORIGIN[0], v[1]+ORIGIN[1], v[2]+ORIGIN[2], v[4], v[5], *v[6:10]]

cache = [None]*16; states = []; TRIS = []; END = None
for off in range(0, len(D), 8):
    w0, w1 = struct.unpack_from('>II', D, off); op = w0 >> 24
    if op == 0x04:
        n = ((w0 >> 20) & 15) + 1; idx = (w0 >> 16) & 15; base = (w1 & 0xffffff)//16
        cache[idx:idx+n] = range(base, base+n)
    elif op == 0xb1:
        for k in range(4):
            a, b, c = (w1 >> (k*8+4)) & 15, (w1 >> (k*8)) & 15, (w0 >> (k*4)) & 15
            if a == b == c == 0: continue
            TRIS.append(dict(off=off, k=k, v=[W(V[cache[i]]) for i in (a, b, c)], st=tuple(states)))
    elif op == 0xbf:   # F3DEX G_TRI1, indices *10
        a, b, c = ((w1 >> 16) & 0xff)//10, ((w1 >> 8) & 0xff)//10, (w1 & 0xff)//10
        TRIS.append(dict(off=off, k=-1, v=[W(V[cache[i]]) for i in (a, b, c)], st=tuple(states)))
    elif op == 0xb8:
        END = off; break
    else:
        states.append((w0, w1))
assert END is not None and len(TRIS) == 274, len(TRIS)

def kind(t):
    xs = [p[0] for p in t['v']]; ys = [p[1] for p in t['v']]; zs = [p[2] for p in t['v']]
    if max(ys) - min(ys) < 1 and ys[0] < 10: return 'floor'
    if min(ys) >= CEIL - 0.5 and max(ys) - min(ys) < 8 and not (min(zs) > 100 and max(xs)-min(xs) < 20): return 'ceil'
    if min(zs) > 100: return 'N'
    if max(zs) < -160: return 'S'
    if min(xs) > -1210: return 'E'
    raise SystemExit('unclassified 85 triangle %r' % t)
for t in TRIS: t['kind'] = kind(t)
from collections import Counter
KINDS = Counter(t['kind'] for t in TRIS)
assert KINDS == {"N": 83, "S": 71, "ceil": 60, "E": 32, "floor": 28}, KINDS

def compress(st):
    """Final render state of a stock snapshot: last command of each class,
    original order, the texture command (G_NOOP/0xC0) last."""
    last = {}
    for i, (w0, w1) in enumerate(st):
        op = w0 >> 24
        key = (op, w0 & 0xffff) if op in (0xba, 0xb9) else (op,)
        last[key] = i
    keep = sorted(last.values())
    out = ([st[i] for i in keep if st[i][0] >> 24 == 0xe7] + [st[i] for i in keep if st[i][0] >> 24 not in (0xc0, 0xe7)] +
           [st[i] for i in keep if st[i][0] >> 24 == 0xc0])
    assert all((w0 >> 24) in (0xe7, 0xba, 0xb9, 0xfc, 0xbb, 0xb7, 0xb6, 0xfb, 0xc0) for w0, _ in out), out
    return tuple(out)
def tex_of(st): return [w1 for w0, w1 in st if w0 >> 24 == 0xc0][-1] & 0xfff
FLOOR_ST = compress(next(t['st'] for t in TRIS if t['kind'] == 'floor'))
CEIL_ST = compress(next(t['st'] for t in TRIS if t['kind'] == 'ceil'))
PILLAR_ST = compress(next(t['st'] for t in TRIS if tex_of(t['st']) == 0x8d9))
assert tex_of(FLOOR_ST) == 0x8d8 and tex_of(CEIL_ST) == 0x8c0 and tex_of(PILLAR_ST) == 0x8d9
def with_tex(st, tex, mirror_t=False):   # same 2-cycle stock state as 85's pillars, other texture
    # c0080002 = stock texture command (type 2, wrap/wrap); bit 20 = tmode G_TX_MIRROR
    return tuple(st[:-1]) + ((0xc0080002 | (1 << 20 if mirror_t else 0), tex),)

# ------------------------------------------------------------------ geometry helpers
def lerp(a, b, t): return [x + (y - x)*t for x, y in zip(a, b)]
def clip(poly, axis, bound, keep_ge):
    out = []
    for a, b in zip(poly, poly[1:] + poly[:1]):
        fa = (a[axis] - bound) * (1 if keep_ge else -1); fb = (b[axis] - bound) * (1 if keep_ge else -1)
        if fa >= -1e-9: out.append(a)
        if (fa < -1e-9) != (fb < -1e-9) and abs(fa - fb) > 1e-12:
            out.append(lerp(a, b, fa/(fa - fb)))
    return out
def fan(p): return [[p[0], p[i], p[i+1]] for i in range(1, len(p) - 1)]
def area3(t):
    a, b, c = [p[:3] for p in t]; u = [b[i]-a[i] for i in range(3)]; v = [c[i]-a[i] for i in range(3)]
    return math.sqrt(sum((u[(i+1)%3]*v[(i+2)%3] - u[(i+2)%3]*v[(i+1)%3])**2 for i in range(3)))/2
def cut_box(tri, x0, x1, y1):
    """Pieces of a triangle outside the aperture box x0<x<x1, y<y1 (disjoint)."""
    p = [list(v) for v in tri]
    pieces = [clip(p, 0, x0, False), clip(p, 0, x1, True), clip(clip(clip(p, 0, x0, True), 0, x1, False), 1, y1, True)]
    return [t for q in pieces if len(q) >= 3 for t in fan(q) if area3(t) > 1e-3]
def normal(t):
    a, b, c = [p[:3] for p in t]; u = [b[i]-a[i] for i in range(3)]; v = [c[i]-a[i] for i in range(3)]
    return [u[1]*v[2]-u[2]*v[1], u[2]*v[0]-u[0]*v[2], u[0]*v[1]-u[1]*v[0]]
def orient(t, want):
    """GE BG winding as in room 85: computed normal points AWAY from the viewer
    (85's floor triangles give (0,-1,0)). Flip to match the visible side."""
    n = normal(t)
    return t if sum(n[i]*want[i] for i in range(3)) < 0 else [t[0], t[2], t[1]]
# check the stock convention once
fl = next(t for t in TRIS if t['kind'] == 'floor')
assert normal(fl['v'])[1] < 0, 'expected stock floor winding'

def xform_t(dx, dz):
    return lambda v: [v[0]+dx, v[1], v[2]+dz] + list(v[3:])
def xform_r180(cx, cz):   # rotation by 180 deg about the vertical axis (no mirroring)
    return lambda v: [2*cx - v[0], v[1], 2*cz - v[2]] + list(v[3:])

# ------------------------------------------------------------------ layout (measured, see audit)
DX = 31                      # 85 -> 93 X shift: 85's X span -1523..-1192 becomes -1492..-1161
DZN = 305                    # 85 north wall Z 139..148  -> 93 north wall 444..453
DZS = 341                    # 85 south wall Z -183..-170 -> 93 south wall 158..171
DOOR_X0, DOOR_X1, DOOR_Y = -1405, -1292, 151   # one stock Natalya blast door, 113 x 151
# Room 85 north wall (inside face) at the aperture edges, from the stock vertices:
def wall85(x):   # piecewise linear base line of 85's north wall
    pts = [(-1481, 147), (-1353, 143), (-1346, 136), (-1328, 135), (-1320, 142), (-1256, 141), (-1192, 139)]
    for (a, za), (b, zb) in zip(pts, pts[1:]):
        if a <= x <= b: return za + (zb - za)*(x - a)/(b - a)
    raise ValueError(x)
def wall93s(x):  # 93's south wall base line = 85 south wall translated
    pts = [(-1523, -174), (-1395, -177), (-1387, -170), (-1369, -170), (-1362, -178), (-1298, -180), (-1234, -182)]
    pts = [(a + DX, z + DZS) for a, z in pts]
    for (a, za), (b, zb) in zip(pts, pts[1:]):
        if a <= x <= b: return za + (zb - za)*(x - a)/(b - a)
    raise ValueError(x)
Z85W, Z85E = wall85(DOOR_X0), wall85(DOOR_X1)    # 144.59, 141.56
Z93W, Z93E = wall93s(DOOR_X0), wall93s(DOOR_X1)  # 164.79, 161.78

# Stan / floor outline of room 93 (integer stan coordinates, measured from the
# cloned wall bases; the six south edges coincide with room 85's edited edges).
EDGE85 = [(-1405, 145), (-1396, 144), (-1353, 143), (-1346, 143), (-1328, 142), (-1320, 142), (-1292, 142)]
OUTLINE = (
    [(-1491, 167), (-1405, 165)] + EDGE85 + [(-1292, 162), (-1267, 161), (-1203, 159), (-1195, 167), (-1178, 166), (-1170, 158)] +
    [(-1169, 193), (-1166, 267), (-1164, 341), (-1162, 411), (-1170, 419), (-1169, 436), (-1161, 444)] +
    [(-1225, 446), (-1289, 447), (-1297, 440), (-1315, 441), (-1322, 448), (-1450, 452), (-1458, 445), (-1475, 445), (-1483, 453)] +
    [(-1484, 382), (-1487, 308), (-1489, 234)])
ROOM = Polygon(OUTLINE)
assert ROOM.is_valid and ROOM.exterior.is_simple
# Ventilation plant (air handling unit) in the middle of the room
UNIT = (-1386, -1266, 270, 342)          # body x0,x1,z0,z1
PLINTH = (-1390, -1262, 266, 346)
UNIT_TOP = 118
HOLE = box(PLINTH[0], PLINTH[2], PLINTH[1], PLINTH[3])
WALK = ROOM.difference(HOLE)
assert WALK.is_valid and len(WALK.interiors) == 1
DUCTS = [dict(name='Zuluft (intake from ceiling)', cx=-1356, cz=306, r=19),
         dict(name='Abluft (exhaust into ceiling)', cx=-1296, cz=306, r=19)]
# Ceiling outline: room without the door tunnel (tunnel has its own soffit)
CEILPOLY = Polygon([(-1491, 167), (DOOR_X0, Z93W), (DOOR_X1, Z93E)] + OUTLINE[OUTLINE.index((-1292, 162))+1:])
assert CEILPOLY.is_valid

# ------------------------------------------------------------------ room 85 rebuild
masked = []            # (off, k) slots removed from the stock DL
add85 = []             # (state, tri)
def overlaps_aperture(t):
    xs = [p[0] for p in t['v']]; ys = [p[1] for p in t['v']]
    return t['kind'] == 'N' and min(xs) < DOOR_X1 - 1e-6 and max(xs) > DOOR_X0 + 1e-6 and min(ys) < DOOR_Y - 1e-6
for t in TRIS:
    if overlaps_aperture(t):
        masked.append((t['off'], t['k']))
        for q in cut_box(t['v'], DOOR_X0, DOOR_X1, DOOR_Y):
            add85.append((compress(t['st']), q))
removed85 = len(masked)
# floor UV (affine fit from 85's own floor) and pillar UV conventions
import numpy as np
def fit_uv(tris, axes):
    A = []; S = []; T = []
    for t in tris:
        for p in t['v']:
            A.append([p[axes[0]], p[axes[1]], 1]); S.append(p[3]); T.append(p[4])
    A = np.array(A, float)
    cs = np.linalg.lstsq(A, np.array(S, float), rcond=None)[0]; ct = np.linalg.lstsq(A, np.array(T, float), rcond=None)[0]
    return cs, ct
# 85's floor is mapped in two charts; take the largest consistent one (most triangles)
floors = [t for t in TRIS if t['kind'] == 'floor']
FS, FT = fit_uv([t for t in floors if t['v'][0][3] < 0 or t['v'][0][4] > 60], (0, 2))
def floor_v(x, z, c):
    return [x, 0, z, FS[0]*x + FS[1]*z + FS[2], FT[0]*x + FT[1]*z + FT[2], c, c, c, 255]
def pillar_soffit(poly, y):  # horizontal underside of a cut pillar, pillar texture, ~1 texel/unit
    out = []
    for q in fan([[x, y, z, (x - poly[0][0])*32, (z - poly[0][1])*32, 120, 120, 120, 255] for x, z in poly]):
        out.append(orient(q, (0, -1, 0)))
    return out
# room 85 side of the opening: floor under the removed pillar foot, pillar stub underside
DENT = [(-1353, 143), (-1320, 142), (-1328, 135), (-1346, 136)]
for q in fan([floor_v(x, z, 27) for x, z in DENT]): add85.append((FLOOR_ST, orient(q, (0, 1, 0))))
for q in pillar_soffit(DENT, DOOR_Y): add85.append((PILLAR_ST, q))

# ------------------------------------------------------------------ room 93
add93 = []
def emit(st, tri): add93.append((st, tri))
cloned = Counter()
def clone(kindname, f, clipper):
    for t in TRIS:
        if t['kind'] != kindname: continue
        tri = [f(v) for v in t['v']]
        for q in clipper(tri):
            emit(compress(t['st']), q); cloned[kindname] += 1
def keep_all(tri): return [tri]
def zmin_clip(z0):
    def c(tri):
        q = clip([list(v) for v in tri], 2, z0, True)
        return [t for t in fan(q) if area3(t) > 1e-3] if len(q) >= 3 else []
    return c
# north wall incl. NE corner pillar: 85's north wall translated
clone('N', xform_t(DX, DZN), keep_all)
# east wall: 85's east wall translated, cut at 93's south wall line
clone('E', xform_t(DX, DZN), zmin_clip(158))
# west wall: 85's east wall turned 180 deg (same handedness, no mirror) about (-1342,135)
clone('E', xform_r180(-1342, 135), zmin_clip(167))
# south wall: 85's south wall translated, blast door opening cut out
clone('S', xform_t(DX, DZS), lambda tri: cut_box(tri, DOOR_X0, DOOR_X1, DOOR_Y))
# rocky ceiling: 85's ceiling translated and clipped to 93's outline
def clip_to(poly):
    def c(tri):
        tp = Polygon([(p[0], p[2]) for p in tri])
        if tp.area < 1e-6: return []
        inter = tp.intersection(poly)
        res = []
        for g in getattr(inter, 'geoms', [inter]):
            if g.geom_type != 'Polygon' or g.area < 1e-3: continue
            for tt in shapely.constrained_delaunay_triangles(g).geoms:
                pts = list(tt.exterior.coords)[:3]
                res.append([bary(tri, x, z) for x, z in pts])
        return res
    return c
def bary(tri, x, z):
    (x0, _, z0), (x1, _, z1), (x2, _, z2) = [p[:3] for p in tri]
    d = (z1 - z2)*(x0 - x2) + (x2 - x1)*(z0 - z2)
    l0 = ((z1 - z2)*(x - x2) + (x2 - x1)*(z - z2))/d; l1 = ((z2 - z0)*(x - x2) + (x0 - x2)*(z - z2))/d; l2 = 1 - l0 - l1
    return [l0*a + l1*b + l2*c for a, b, c in zip(*tri)]
ceil_tris = []
def ceil_clip(tri):
    r = clip_to(CEILPOLY)(tri)
    return [orient(q, (0, -1, 0)) for q in r]
clone('ceil', xform_t(DX, DZN), ceil_clip)

# floor: walkable outline + unit hole (stan uses the same triangles' outline);
# visual floor gets an interior grid for 85-like light falloff (27 at walls, 68 inside)
def floor_colour(x, z):
    d = WALK.exterior.distance(Point(x, z))
    return round(27 + 41*min(1.0, d/70.0))
def grid_split(poly, step=56):
    x0, z0, x1, z1 = poly.bounds; out = []
    gx = np.arange(math.floor(x0/step)*step, x1 + step, step); gz = np.arange(math.floor(z0/step)*step, z1 + step, step)
    for a in gx:
        for b in gz:
            cell = box(a, b, a + step, b + step).intersection(poly)
            for g in getattr(cell, 'geoms', [cell]):
                if g.geom_type == 'Polygon' and g.area > 1e-3: out.append(g)
    return out
FLOORVIS = ROOM.difference(HOLE)
for cell in grid_split(FLOORVIS):
    for tt in shapely.constrained_delaunay_triangles(cell).geoms:
        pts = list(tt.exterior.coords)[:3]
        q = [floor_v(x, z, floor_colour(x, z)) for x, z in pts]
        if area3(q) > 1e-3: emit(FLOOR_ST, orient(q, (0, 1, 0)))

# blast door tunnel: jambs and lintel soffit in the pillar material
def quad(p, want, st):
    for q in fan(p): emit(st, orient(q, want))
def pv(x, y, z, s, t, c): return [x, y, z, s*32, t*32, c, c, c, 255]
for x, za, zb, want in ((DOOR_X0, Z85W, Z93W, (1, 0, 0)), (DOOR_X1, Z85E, Z93E, (-1, 0, 0))):
    L = zb - za   # pillar texture: 32 texels per 33 units across, 71.5 per 151 up (as 85's pillars)
    quad([pv(x, 0, za, 0, -71.5, 68), pv(x, 0, zb, L*32/33, -71.5, 68),
          pv(x, DOOR_Y, zb, L*32/33, 0, 138), pv(x, DOOR_Y, za, 0, 0, 138)], want, PILLAR_ST)
SOFF = [(DOOR_X0, Z85W), (DOOR_X1, Z85E), (DOOR_X1, Z93E), (DOOR_X0, Z93W)]
quad([pv(x, DOOR_Y, z, (x - DOOR_X0)*32/33, (z - Z85W)*32/33, 112) for x, z in SOFF], (0, -1, 0), PILLAR_ST)
# underside of 93's south pillar stub above the door (85 south pillar -1395..-1362 +31)
P93 = [(-1364, 164), (-1356, 171), (-1338, 171), (-1331, 163)]
for q in pillar_soffit(P93, DOOR_Y): emit(PILLAR_ST, q)

# ------------------------------------------------------------------ ventilation plant
RIVET = with_tex(PILLAR_ST, 0x48c)     # riveted steel plate 
PANEL = with_tex(PILLAR_ST, 0x4fe)     # plain steel panel 
FANG = with_tex(PILLAR_ST, 0x5b6, True)  # fan grille half (arch); mirrored in T -> full round fan
LOUVRE = with_tex(PILLAR_ST, 0x305)    # horizontal louvre grille (stock Control room 45)
CTRL = with_tex(PILLAR_ST, 0x173)      # small control panel with lamps 
DUCTM = PILLAR_ST                      # ducts: room 85's own pillar steel 0x8d9
def boxfaces(x0, x1, y0, y1, z0, z1, st, col_lo, col_hi, tex=32.0, per=40.0, top=True, faces='nsewt'):
    k = tex/per
    def c(y): return round(col_lo + (col_hi - col_lo)*(y - y0)/max(1, y1 - y0))
    if 's' in faces: quad([pv(x0, y0, z0, 0, 0, c(y0)), pv(x1, y0, z0, (x1-x0)*k, 0, c(y0)), pv(x1, y1, z0, (x1-x0)*k, (y1-y0)*k, c(y1)), pv(x0, y1, z0, 0, (y1-y0)*k, c(y1))], (0, 0, -1), st)
    if 'n' in faces: quad([pv(x1, y0, z1, 0, 0, c(y0)), pv(x0, y0, z1, (x1-x0)*k, 0, c(y0)), pv(x0, y1, z1, (x1-x0)*k, (y1-y0)*k, c(y1)), pv(x1, y1, z1, 0, (y1-y0)*k, c(y1))], (0, 0, 1), st)
    if 'w' in faces: quad([pv(x0, y0, z1, 0, 0, c(y0)), pv(x0, y0, z0, (z1-z0)*k, 0, c(y0)), pv(x0, y1, z0, (z1-z0)*k, (y1-y0)*k, c(y1)), pv(x0, y1, z1, 0, (y1-y0)*k, c(y1))], (-1, 0, 0), st)
    if 'e' in faces: quad([pv(x1, y0, z0, 0, 0, c(y0)), pv(x1, y0, z1, (z1-z0)*k, 0, c(y0)), pv(x1, y1, z1, (z1-z0)*k, (y1-y0)*k, c(y1)), pv(x1, y1, z0, 0, (y1-y0)*k, c(y1))], (1, 0, 0), st)
    if 't' in faces and top: quad([pv(x0, y1, z0, 0, 0, col_hi), pv(x1, y1, z0, (x1-x0)*k, 0, col_hi), pv(x1, y1, z1, (x1-x0)*k, (z1-z0)*k, col_hi), pv(x0, y1, z1, 0, (z1-z0)*k, col_hi)], (0, 1, 0), st)
# plinth and main housing
boxfaces(PLINTH[0], PLINTH[1], 0, 8, PLINTH[2], PLINTH[3], DUCTM, 40, 70, tex=32, per=33)
boxfaces(UNIT[0], UNIT[1], 8, UNIT_TOP, UNIT[2], UNIT[3], RIVET, 70, 140)
# front (towards the blast door): two fans + control panel, 1 unit proud of the housing
zf = UNIT[2] - 1
for cx in (-1356, -1296):
    quad([pv(cx-22, 26, zf, 0, -32, 120), pv(cx+22, 26, zf, 32, -32, 120), pv(cx+22, 70, zf, 32, 32, 150), pv(cx-22, 70, zf, 0, 32, 150)], (0, 0, -1), FANG)
quad([pv(-1338, 80, zf, 0, 0, 150), pv(-1314, 80, zf, 32, 0, 150), pv(-1314, 104, zf, 32, 32, 170), pv(-1338, 104, zf, 0, 32, 170)], (0, 0, -1), CTRL)
# back: large intake louvre
zb_ = UNIT[3] + 1
quad([pv(-1366, 30, zb_, 0, 0, 100), pv(-1286, 30, zb_, 64, 0, 100), pv(-1286, 90, zb_, 64, 48, 130), pv(-1366, 90, zb_, 0, 48, 130)], (0, 0, 1), LOUVRE)
# sides: service louvres
for x, want in ((UNIT[0]-1, (-1, 0, 0)), (UNIT[1]+1, (1, 0, 0))):
    z0, z1 = 286, 326
    quad([pv(x, 34, z0, 0, 0, 100), pv(x, 34, z1, 32, 0, 100), pv(x, 82, z1, 32, 38, 130), pv(x, 82, z0, 0, 38, 130)], want, LOUVRE)
# duct transition boxes on top of the housing (plenums), then round ducts into the ceiling
def ring(cx, cz, r, y0, y1, st, c0, c1, n=12, cap=None):
    for i in range(n):
        a0 = 2*math.pi*i/n; a1 = 2*math.pi*(i+1)/n
        p0 = (cx + r*math.cos(a0), cz + r*math.sin(a0)); p1 = (cx + r*math.cos(a1), cz + r*math.sin(a1))
        s0 = i*32/ (n/2); s1 = (i+1)*32/(n/2)
        q = [pv(p0[0], y0, p0[1], s0, 0, c0), pv(p1[0], y0, p1[1], s1, 0, c0), pv(p1[0], y1, p1[1], s1, (y1-y0)*0.47, c1), pv(p0[0], y1, p0[1], s0, (y1-y0)*0.47, c1)]
        mid = ((p0[0]+p1[0])/2 - cx, 0, (p0[1]+p1[1])/2 - cz)
        quad(q, mid, st)
    caps = [] if cap is None else (cap if isinstance(cap, list) else [cap])
    for y, rin, want in caps:   # flat annulus top/bottom of a collar
        for i in range(n):
            a0 = 2*math.pi*i/n; a1 = 2*math.pi*(i+1)/n
            pts = [(cx + r*math.cos(a0), cz + r*math.sin(a0)), (cx + r*math.cos(a1), cz + r*math.sin(a1)),
                   (cx + rin*math.cos(a1), cz + rin*math.sin(a1)), (cx + rin*math.cos(a0), cz + rin*math.sin(a0))]
            quad([pv(x, y, z, (x-cx)*0.8, (z-cz)*0.8, c1) for x, z in pts], want, st)
for d in DUCTS:
    cx, cz, r = d['cx'], d['cz'], d['r']
    boxfaces(cx-26, cx+26, UNIT_TOP, UNIT_TOP+12, cz-26, cz+26, PANEL, 110, 140)           # plenum / transition
    ring(cx, cz, r+4, UNIT_TOP+12, UNIT_TOP+20, DUCTM, 120, 150, cap=[(UNIT_TOP+20, r, (0, 1, 0))])   # bottom flange
    ring(cx, cz, r, UNIT_TOP+20, 290, DUCTM, 150, 80)                                     # duct body
    ring(cx, cz, r+4, 204, 212, DUCTM, 120, 110, cap=[(212, r, (0, 1, 0)), (204, r, (0, -1, 0))])                 # mid stiffening band
    ring(cx, cz, r+5, 290, 308, DUCTM, 90, 60, cap=[(290, r, (0, -1, 0))])                 # ceiling collar (into the rock)
    boxfaces(cx-26, cx+26, UNIT_TOP, UNIT_TOP+12, cz-26, cz+26, PANEL, 110, 140, faces='t')

# ------------------------------------------------------------------ stan tiles for 93
def tri_int(t): return [(int(round(x)), int(round(z))) for x, z in list(t.exterior.coords)[:3]]
tiles = []
for tt in shapely.constrained_delaunay_triangles(WALK).geoms:
    p = tri_int(tt)
    a = sum(p[i][0]*p[(i+1)%3][1] - p[(i+1)%3][0]*p[i][1] for i in range(3))/2
    if abs(a) < 0.5: raise SystemExit('degenerate stan tile %r' % p)
    if a > 0: p = [p[0], p[2], p[1]]          # stock negative winding (x,z)
    tiles.append(p)
verts = set(OUTLINE) | set(map(tuple, map(lambda c: (int(c[0]), int(c[1])), HOLE.exterior.coords)))
for p in tiles:
    for q in p: assert q in verts, ('stan vertex not on outline', q)
# internal links + 85 bridges
edges = {}
for i, p in enumerate(tiles):
    for e in range(3): edges[(p[e], p[(e+1)%3])] = (i, e)
internal = sum(1 for (a, b) in edges if (b, a) in edges)
bridges = [(b, a) for a, b in zip(EDGE85, EDGE85[1:]) if (b, a) in edges]
assert len(bridges) == 6, bridges
# the unit hole and outer walls stay closed
open_edges = [(a, b) for (a, b) in edges if (b, a) not in edges]
assert all(LineString([a, b]).buffer(0.01).intersects(ROOM.exterior) or LineString([a, b]).buffer(0.01).intersects(HOLE.exterior) for a, b in open_edges)
assert abs(sum(Polygon(p).area for p in tiles) - WALK.area) < 1.0

# ------------------------------------------------------------------ pads, door, portal (authored units)
PADS = dict(
    guard_a=dict(pos=(-1440, 0, 392), look=(0.37, 0, -0.93)),    # NW, watches the blast door
    guard_b=dict(pos=(-1212, 0, 236), look=(-0.87, 0, -0.49)),   # E, watches the blast door
    sentry=dict(pos=(-1214, 287, 404), up=(0, -1, 0), look=(0, 0, -1)),   # ceiling gun, NE corner (map upper-left)
    sentry_aim=dict(pos=(-1348, 27, 240), look=(0, 0, -1)),      # gun's initial aim: the area inside the blast door
)
DOOR = dict(pos=(DOOR_X0 + 2.868087, 19.0, 153.5), up=(1.0, 0.0, 0.0), look=(0.0, 1.0, 0.0))  # stock pad 159 bbox
PORTAL = [(DOOR_X1, DOOR_Y, Z85E), (DOOR_X0, DOOR_Y, Z85W), (DOOR_X0, 0, Z85W), (DOOR_X1, 0, Z85E)]
TELEPORT = [(-1348, 196, 0.0), (-1312, 204, 0.0), (-1384, 204, 0.0)]   # theta 0 = facing +Z (into the room)
for k, p in PADS.items():
    assert WALK.contains(Point(p['pos'][0], p['pos'][2])), k
for x, z, _ in TELEPORT: assert WALK.contains(Point(x, z))
for d_ in DUCTS: assert HOLE.contains(Point(d_['cx'], d_['cz']).buffer(d_['r'] + 5))

# ------------------------------------------------------------------ emit streams
def local(v): return [int(round(v[i] - ORIGIN[i])) for i in range(3)] + [int(round(v[3])), int(round(v[4]))] + [max(0, min(255, int(round(c)))) for c in v[5:9]]
def cmd(a, b): return struct.pack('>II', a & 0xffffffff, b & 0xffffffff)
def material(st): return b''.join(cmd(a, b) for a, b in st)
def emit_groups(groups, vbuf, start_state=None):
    """Batch triangles of each render state into 16-vertex loads + TRI4."""
    dl = bytearray(); cur = start_state; ntri = 0
    merged = []
    for st, tri in groups:
        if merged and merged[-1][0] == st: merged[-1][1].append(tri)
        else: merged.append((st, [tri]))
    for st, tris in merged:
        if st != cur: dl += material(st); cur = st
        i = 0
        while i < len(tris):
            batch = []; bt = []
            while i < len(tris):
                lv = [tuple(local(v)) for v in tris[i]]
                if len(set(lv)) < 3: i += 1; continue
                need = [v for v in dict.fromkeys(lv) if v not in batch]
                if len(batch) + len(need) > 16: break
                batch += need; bt.append([batch.index(v) for v in lv]); i += 1
            if not batch: continue
            base = len(vbuf); vbuf.extend(batch)
            dl += cmd(0x04000000 | ((len(batch) - 1) << 20) | (len(batch)*16), 0x0e000000 + base*16)
            for j in range(0, len(bt), 4):
                w0 = 0xb1000000; w1 = 0
                for k, (a, b, c) in enumerate(bt[j:j+4]):
                    w1 |= ((a << 4) | b) << (k*8); w0 |= c << (k*4)
                dl += cmd(w0, w1); ntri += len(bt[j:j+4])
    return dl, ntri
# room 85: stock stream with the aperture slots masked, plus replacements
new85 = bytearray(D[:END])
for off, k in masked:
    w0, w1 = struct.unpack_from('>II', new85, off)
    if k < 0:   # G_TRI1 -> degenerate (all indices 0), draws nothing
        struct.pack_into('>II', new85, off, w0, 0)
    else:
        struct.pack_into('>II', new85, off, w0 & ~(15 << (k*4)), w1 & ~(255 << (k*8)))
v85 = [list(v) for v in V]
d85, n85 = emit_groups(add85, v85, None)
new85 += d85 + cmd(0xb8000000, 0)
v93 = []
first = add93[0][0]
d93, n93 = emit_groups(add93, v93, None)
dl93 = d93 + cmd(0xb8000000, 0)
for v in v85 + v93:
    for c in v[:3]: assert -32768 <= c <= 32767
def vbytes(vs): return b''.join(struct.pack('>hhhHhh4B', v[0], v[1], v[2], 0, v[3], v[4], *v[5:9]) for v in vs)
def stock_vbytes(vs): return b''.join(struct.pack('>hhhHhh4B', *v) for v in vs)
V85B = stock_vbytes(v85[:len(V)]) + vbytes(v85[len(V):]); V93B = vbytes(v93)
assert V85B[:len(RAW)] == RAW
assert len(new85) <= 8*4096 and len(dl93) <= 8*4096

def arr(name, b, typ='u8'):
    return 'static const u8 ' + name + '[] = {\n' + ''.join('    ' + ','.join(f'0x{x:02x}' for x in b[i:i+16]) + ',\n' for i in range(0, len(b), 16)) + '};\n'
lines = ['/* Generated by port/tools/control_v7/generate.py. Do not edit. */',
         '/* control_v7: room 85 with the blast-door opening and new room 93 (ventilation room). */']
h = '\n'.join(lines) + '\n' + arr('kCp85Vtx', V85B) + arr('kCp85Dl', new85) + arr('kCp93Vtx', V93B) + arr('kCp93Dl', dl93)
h += '#define CP_NTILES %d\n#define CP_INTERNAL_LINKS %d\n' % (len(tiles), internal)
h += 'static const s16 kCp93Tiles[CP_NTILES][3][2] = {\n' + ''.join('    {{%d,%d},{%d,%d},{%d,%d}},\n' % tuple(c for q in p for c in q) for p in tiles) + '};\n'
h += 'static const s16 kCpEdge85[7][2] = {' + ','.join('{%d,%d}' % q for q in EDGE85) + '};\n'
h += 'static const f32 kCpPortal[4][3] = {' + ','.join('{%.4ff,%.4ff,%.4ff}' % q for q in PORTAL) + '};\n'
def pad3(n, p): return '{%.4ff,%.4ff,%.4ff}' % p
h += '/* pads: guard_a, guard_b, sentry (ceiling, upside down), sentry aim */\n'
h += 'static const f32 kCpPadPos[4][3] = {' + ','.join(pad3(k, PADS[k]['pos']) for k in ('guard_a', 'guard_b', 'sentry', 'sentry_aim')) + '};\n'
h += 'static const f32 kCpPadLook[4][3] = {' + ','.join(pad3(k, PADS[k]['look']) for k in ('guard_a', 'guard_b', 'sentry', 'sentry_aim')) + '};\n'
h += 'static const f32 kCpDoorPos[3] = {%.6ff,%.6ff,%.6ff};\n' % DOOR['pos']
h += 'static const struct { s16 x, z; f32 theta; } kCpWtSpots[3] = {' + ','.join('{%d,%d,%.1ff}' % q for q in TELEPORT) + '};\n'
OUT.write_text(h)

meta = dict(version='control_v7', room85_origin=ORIGIN, ceiling_y=CEIL,
            room85_removed_triangles=removed85, room85_added_triangles=n85, room93_triangles=n93,
            room85_vtx=len(v85), room93_vtx=len(v93), room85_dl_bytes=len(new85), room93_dl_bytes=len(dl93),
            cloned_from_85=dict(cloned), kinds85=dict(KINDS),
            room93_outline=OUTLINE, room93_aabb=[ROOM.bounds[0], ROOM.bounds[2], ROOM.bounds[1], ROOM.bounds[3]],
            room93_area=ROOM.area, walk_area=WALK.area, unit_body=UNIT, plinth=PLINTH, unit_top=UNIT_TOP, ducts=DUCTS,
            door_opening=dict(x0=DOOR_X0, x1=DOOR_X1, y=DOOR_Y, z85=[Z85W, Z85E], z93=[Z93W, Z93E]),
            door_pad=DOOR, portal=PORTAL, pads=PADS, teleport=TELEPORT, edge85=EDGE85,
            stan_tiles=len(tiles), stan_internal_links=internal, stan_bridges=len(bridges),
            inputs={f.name: hashlib.sha256(f.read_bytes()).hexdigest() for f in HERE.glob('*.bin')},
            header_sha256=hashlib.sha256(h.encode()).hexdigest())
(HERE / 'geometry.json').write_text(json.dumps(meta, indent=1) + '\n')
# preview dump for offline renders
import pickle
pickle.dump(dict(add85=add85, add93=add93, masked=masked, tiles=tiles), open('/tmp/cv7_geo.pkl', 'wb'))
print(json.dumps({k: meta[k] for k in ('room85_removed_triangles', 'room85_added_triangles', 'room93_triangles', 'room85_vtx', 'room93_vtx', 'room85_dl_bytes', 'room93_dl_bytes', 'cloned_from_85', 'room93_aabb', 'stan_tiles', 'stan_internal_links', 'stan_bridges')}, indent=1))
