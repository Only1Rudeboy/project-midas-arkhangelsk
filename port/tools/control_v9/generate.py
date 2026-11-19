#!/usr/bin/env python3
"""control_v9: build the runtime BG/stan data for the new room 93 north of 85.

v9 (on top of v8): the roof gun hangs from a real lowering mechanism (guide
rails on the shaft walls, a carriage plate with guide shoes, a three-stage
telescopic ram) behind a closed two-leaf ceiling hatch (hinges, two locking
bolts, hazard-stripe frame, warning beacon); the two fans are real 3D rotors
(hub, pitched blades, guard grille, shroud, motor, stator) instead of a
spinning texture. All moving parts sit at the tail of room 93's vertex
buffer; the runtime (port_controlpatch.c) moves them (kCpAnimVtx/kCpAnimGrp).

v8 (on top of v7): one ceiling lamp (stock Control linear lamp 0x567), small
details (duct clamps + tie strut, panel conduit, plinth hazard stripe, north
wall return-air grille), rotating fan rotors (UVs animated at runtime), a
recessed ceiling shaft for the retractable roof gun, and a baked vertex-colour
lighting pass (lamp falloff with soft shadows + contact shading). Stan,
collision, room 85 and everything v7 placed are unchanged.

Inputs are the audited stock Control room 85 streams (point_table/pri_mapping,
decompressed from the stock BG).  Room 93 is assembled from room 85's own
triangles (walls, pillars, rocky ceiling: same textures, UVs, vertex colours,
301-unit height), translated into the courtyard north of 85.  Only the blast
door opening is clipped out of room 85's north wall.  The ventilation plant
(air handling unit, intake/exhaust ducts into the ceiling) is authored here.
No ROM or asset file is modified: the arrays feed the live BG/stan hooks.
"""
from pathlib import Path
import struct, math, json, hashlib, sys, os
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
# v8: recessed shaft for the retractable roof gun (pad 233 at -1214/404).
# Off-centre on purpose: more room west/south (the barrel side), the east
# and north faces stay inside the room's walls.
SHAFT = (-1274, -1172, 344, 444)        # v9: x0,x1,z0,z1 (opening, authored units), room for hatch + mechanism
SHAFT_TOP = 465                         # v9: shaft roof (ceiling plane is 301)
COLLAR_Y = 299                          # steel frame under the rock edge (v9: integer, as the vertices)
GUN_DROP = 100                          # v9: stowed height above the deployed position (authored units)
SHAFTBOX = box(SHAFT[0], SHAFT[2], SHAFT[1], SHAFT[3])
assert CEILPOLY.contains(SHAFTBOX)
COLLAR = SHAFTBOX.buffer(5, join_style=2).intersection(CEILPOLY).difference(SHAFTBOX)
CEILVIS = CEILPOLY.difference(SHAFTBOX)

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
CUR_GRP = 0             # v9: animation group of what is emitted (0 = static)
def emit(st, tri): add93.append((st, tri, CUR_GRP))
cloned = Counter()
def band_split(tri, ys=(24, 278)):
    """v8: cut a wall triangle at the shading band heights (wall-floor and
    wall-ceiling corners get their own vertex rows); attributes interpolate."""
    pieces = [[list(v) for v in tri]]
    for y in ys:
        nxt = []
        for p in pieces:
            for q in (clip(p, 1, y, False), clip(p, 1, y, True)):
                if len(q) >= 3: nxt.append(q)
        pieces = nxt
    return [t for q in pieces for t in fan(q) if area3(t) > 1e-3]
def clone(kindname, f, clipper):
    for t in TRIS:
        if t['kind'] != kindname: continue
        tri = [f(v) for v in t['v']]
        for q in clipper(tri):
            for r in (band_split(q) if kindname in ('N', 'S', 'E') else [q]):
                emit(compress(t['st']), r); cloned[kindname] += 1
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
CEIL_CELLS = None
def ceil_clip(tri):
    # v8: clipped per 48-unit cell (outline minus the gun shaft) so the
    # corner/contact shading has vertices to live on
    r = []
    tp = Polygon([(p[0], p[2]) for p in tri])
    for cell in CEIL_CELLS:
        if cell.intersects(tp): r += clip_to(cell)(tri)
    return [orient(q, (0, -1, 0)) for q in r]
def _cells(poly, step):
    x0, z0, x1, z1 = poly.bounds; out = []
    for a in np.arange(math.floor(x0/step)*step, x1 + step, step):
        for b in np.arange(math.floor(z0/step)*step, z1 + step, step):
            cell = box(a, b, a + step, b + step).intersection(poly)
            for g in getattr(cell, 'geoms', [cell]):
                if g.geom_type == 'Polygon' and g.area > 1e-3: out.append(g)
    return out
CEIL_CELLS = _cells(CEILVIS, 48)
clone('ceil', xform_t(DX, DZN), ceil_clip)

# floor: walkable outline + unit hole (stan uses the same triangles' outline);
# visual floor gets an interior grid for 85-like light falloff (27 at walls, 68 inside)
def floor_colour(x, z):
    d = WALK.exterior.distance(Point(x, z))
    return round(27 + 41*min(1.0, d/70.0))
def grid_split(poly, step=32):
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
# plinth and main housing; v8: plinth sides carry the stock hazard stripe
HAZ = with_tex(PILLAR_ST, 0x44c)       # stock steel plate with a yellow/black band (rows 1..10)
LAMP = with_tex(PILLAR_ST, 0x567)      # stock Control linear lamp (rooms 80/84), IMAGE_LINEAR_LAMP
boxfaces(PLINTH[0], PLINTH[1], 0, 8, PLINTH[2], PLINTH[3], DUCTM, 40, 70, tex=32, per=33, faces='t')
def haz_face(p0, p1, want, c=84):
    """Vertical plinth side p0->p1 (x,z), y 0..8: the stripe band 1:1 texel/unit."""
    L = math.hypot(p1[0]-p0[0], p1[1]-p0[1])
    quad([pv(p0[0], 0, p0[1], 0, 9.6, c), pv(p1[0], 0, p1[1], L, 9.6, c),
          pv(p1[0], 8, p1[1], L, 1.6, c), pv(p0[0], 8, p0[1], 0, 1.6, c)], want, HAZ)
X0, X1, Z0, Z1 = PLINTH[0], PLINTH[1], PLINTH[2], PLINTH[3]
haz_face((X0, Z0), (X1, Z0), (0, 0, -1)); haz_face((X1, Z1), (X0, Z1), (0, 0, 1))
haz_face((X0, Z1), (X0, Z0), (-1, 0, 0)); haz_face((X1, Z0), (X1, Z1), (1, 0, 0))
# v9: housing without its front face; the front is rebuilt with two round fan openings
boxfaces(UNIT[0], UNIT[1], 8, UNIT_TOP, UNIT[2], UNIT[3], RIVET, 70, 140, faces='newt')
zf = UNIT[2] - 1                       # panel / conduit plane (as v8)
FAN_C = [(-1356, 48), (-1296, 48)]     # fan centres (x, y), axis along z
# v9 fan unit (authored units, z grows into the housing):
FAN_ZF = UNIT[2]                       # housing front face 270
FAN_RH = 20                            # opening / shroud radius
FAN_LIP = (268, 23)                    # shroud lip: front plane, outer radius
FAN_ZBACK = 290                        # back plate (fan grille texture) 20 deep
FAN_MOTOR = (7, 281)                   # motor housing radius, front face z (to the back plate)
FAN_HUB = (5, 276, 274)                # spinner radius, front ring z, nose tip z
FAN_NB = 5                             # blades
FAN_BLADE = [(5.5, 20.0), (12.0, 17.0), (18.5, 14.0)]   # (radius, half width in degrees) root -> tip
FAN_BLADE_Z = (276, 280)               # leading / trailing edge z (pitch)
FAN_GRILLE_Z = 267                     # guard grille plane, in front of the lip
FAN_N = 24                             # segments of the round parts
GRP_FAN = (1, 2)
def fcirc(cx, cy, r, n=FAN_N, a0=0.0):
    return [(cx + r*math.cos(a0 + 2*math.pi*i/n), cy + r*math.sin(a0 + 2*math.pi*i/n)) for i in range(n)]
def steel_uv(x, y): return (x*0.8, y*0.8)
def zring(cx, cy, r, z0, z1, st, c0, c1, inward=False, n=FAN_N):
    """Cylinder around the fan axis (z0 -> z1); visible from outside or inside."""
    P = fcirc(cx, cy, r, n)
    for i in range(n):
        (xa, ya), (xb, yb) = P[i], P[(i+1) % n]
        mx, my = (xa+xb)/2 - cx, (ya+yb)/2 - cy
        want = (-mx, -my, 0) if inward else (mx, my, 0)
        s0, s1 = i*r*2*math.pi/n*0.8, (i+1)*r*2*math.pi/n*0.8
        quad([pv(xa, ya, z0, s0, 0, c0), pv(xb, yb, z0, s1, 0, c0), pv(xb, yb, z1, s1, (z1-z0)*0.8, c1), pv(xa, ya, z1, s0, (z1-z0)*0.8, c1)], want, st)
def zdisc(cx, cy, r, z, want_z, st, col, uv=None, n=FAN_N, rin=0.0, zc=None):
    """Disc / annulus in a z plane (zc: centre z for a cone)."""
    P = fcirc(cx, cy, r, n); uv = uv or steel_uv
    for i in range(n):
        (xa, ya), (xb, yb) = P[i], P[(i+1) % n]
        if rin <= 0:
            c = (cx, cy, z if zc is None else zc)
            q = [pv(c[0], c[1], c[2], *uv(c[0] - cx, c[1] - cy), col), pv(xa, ya, z, *uv(xa - cx, ya - cy), col), pv(xb, yb, z, *uv(xb - cx, yb - cy), col)]
            emit(st, orient(q, (0, 0, want_z)))
        else:
            ia = (cx + (xa-cx)*rin/r, cy + (ya-cy)*rin/r); ib = (cx + (xb-cx)*rin/r, cy + (yb-cy)*rin/r)
            quad([pv(xa, ya, z, *uv(xa - cx, ya - cy), col), pv(xb, yb, z, *uv(xb - cx, yb - cy), col),
                  pv(ib[0], ib[1], z, *uv(ib[0] - cx, ib[1] - cy), col), pv(ia[0], ia[1], z, *uv(ia[0] - cx, ia[1] - cy), col)], (0, 0, want_z), st)
def zbar(cx, cy, ang, r0, r1, w, z, st, col):
    """Flat radial bar (guard grille / stator strut) in a z plane, facing -z."""
    d = (math.cos(ang), math.sin(ang)); nrm = (-d[1], d[0])
    P = [(cx + d[0]*r + nrm[0]*o, cy + d[1]*r + nrm[1]*o) for r, o in ((r0, -w/2), (r1, -w/2), (r1, w/2), (r0, w/2))]
    quad([pv(x, y, z, *steel_uv(x - cx, y - cy), col) for x, y in P], (0, 0, -1), st)
# housing front face with the two openings (same circle points as the shrouds)
FRONT = box(UNIT[0], 8, UNIT[1], UNIT_TOP)
for cx, cy in FAN_C: FRONT = FRONT.difference(Polygon(fcirc(cx, cy, FAN_RH)))
assert FRONT.is_valid and len(FRONT.interiors) == 2
def unit_front_v(x, y):
    k = 32/40.0; c = round(70 + (140 - 70)*(y - 8)/(UNIT_TOP - 8))
    return pv(x, y, FAN_ZF, (x - UNIT[0])*k, (y - 8)*k, c)
for tt in shapely.constrained_delaunay_triangles(FRONT).geoms:
    pts = list(tt.exterior.coords)[:3]
    emit(RIVET, orient([unit_front_v(x, y) for x, y in pts], (0, 0, -1)))
for fi, (cx, cy) in enumerate(FAN_C):
    # static: shroud lip, shroud, back plate (stock fan grille texture), motor, stator struts, guard grille
    zdisc(cx, cy, FAN_LIP[1], FAN_LIP[0], -1, DUCTM, 125, rin=FAN_RH)
    zring(cx, cy, FAN_LIP[1], FAN_LIP[0], FAN_ZF, DUCTM, 120, 110)
    zring(cx, cy, FAN_RH, FAN_LIP[0], FAN_ZBACK, PANEL, 95, 45, inward=True)
    zdisc(cx, cy, FAN_RH, FAN_ZBACK, -1, FANG, 70, uv=lambda dx, dy: (16 + dx*16/FAN_RH, dy*32/FAN_RH))
    zring(cx, cy, FAN_MOTOR[0], FAN_MOTOR[1], FAN_ZBACK, PANEL, 80, 55, n=12)
    zdisc(cx, cy, FAN_MOTOR[0], FAN_MOTOR[1], -1, PANEL, 85, n=12)
    for k in range(3): zbar(cx, cy, math.pi/2 + 2*math.pi*k/3, FAN_MOTOR[0] - 0.5, FAN_RH, 2, 286, DUCTM, 75)
    for k in range(4): zbar(cx, cy, math.pi/4 + math.pi/2*k, 3, FAN_LIP[1], 2, FAN_GRILLE_Z, DUCTM, 160)
    zdisc(cx, cy, 12, FAN_GRILLE_Z, -1, DUCTM, 160, rin=10)
    zdisc(cx, cy, 3.5, FAN_GRILLE_Z, -1, DUCTM, 150, n=8)
    # rotor (v9: real geometry, the runtime turns these vertices about the fan axis)
    CUR_GRP = GRP_FAN[fi]
    zring(cx, cy, FAN_HUB[0], FAN_HUB[1], FAN_MOTOR[1], PANEL, 150, 120, n=12)
    zdisc(cx, cy, FAN_HUB[0], FAN_HUB[1], -1, PANEL, 165, n=12, zc=FAN_HUB[2])
    for b in range(FAN_NB):
        ab = 2*math.pi*b/FAN_NB
        lead = [(cx + r*math.cos(ab + math.radians(hw)), cy + r*math.sin(ab + math.radians(hw))) for r, hw in FAN_BLADE]
        trail = [(cx + r*math.cos(ab - math.radians(hw)), cy + r*math.sin(ab - math.radians(hw))) for r, hw in FAN_BLADE]
        for j in range(len(FAN_BLADE) - 1):
            P = [(*lead[j], FAN_BLADE_Z[0]), (*lead[j+1], FAN_BLADE_Z[0]), (*trail[j+1], FAN_BLADE_Z[1]), (*trail[j], FAN_BLADE_Z[1])]
            for want, col in (((0, 0, -1), 165), ((0, 0, 1), 105)):   # both sides (BG culls back faces)
                quad([pv(x, y, z, (x - cx)*0.8, (y - cy)*0.8, col) for x, y, z in P], want, PANEL)
    CUR_GRP = 0
PANEL_Q = [pv(-1338, 80, zf, 0, 0, 150), pv(-1314, 80, zf, 32, 0, 150), pv(-1314, 104, zf, 32, 32, 170), pv(-1338, 104, zf, 0, 32, 170)]
quad(PANEL_Q, (0, 0, -1), CTRL)
# v8 detail: conduit from the panel down into the plinth + a small gland box
boxfaces(-1324, -1320, 8, 80, 265.5, 269, PANEL, 70, 110, faces='swe')
boxfaces(-1327, -1317, 8, 12, 265, 269.5, PANEL, 80, 95, faces='swet')
# back: large intake louvre
zb_ = UNIT[3] + 1
quad([pv(-1366, 30, zb_, 0, 0, 100), pv(-1286, 30, zb_, 64, 0, 100), pv(-1286, 90, zb_, 64, 48, 130), pv(-1366, 90, zb_, 0, 48, 130)], (0, 0, 1), LOUVRE)
# sides: service louvres
for x, want in ((UNIT[0]-1, (-1, 0, 0)), (UNIT[1]+1, (1, 0, 0))):
    z0, z1 = 286, 326
    quad([pv(x, 34, z0, 0, 0, 100), pv(x, 34, z1, 32, 0, 100), pv(x, 82, z1, 32, 38, 130), pv(x, 82, z0, 0, 38, 130)], want, LOUVRE)
# duct transition boxes on top of the housing (plenums), then round ducts into the ceiling
def ring(cx, cz, r, y0, y1, st, c0, c1, n=12, cap=None, splits=()):
    ys = [y0] + [y for y in splits if y0 < y < y1] + [y1]
    def col(y): return c0 + (c1 - c0)*(y - y0)/(y1 - y0)
    for i in range(n):
        a0 = 2*math.pi*i/n; a1 = 2*math.pi*(i+1)/n
        p0 = (cx + r*math.cos(a0), cz + r*math.sin(a0)); p1 = (cx + r*math.cos(a1), cz + r*math.sin(a1))
        s0 = i*32/ (n/2); s1 = (i+1)*32/(n/2)
        mid = ((p0[0]+p1[0])/2 - cx, 0, (p0[1]+p1[1])/2 - cz)
        for ya, yb in zip(ys, ys[1:]):
            q = [pv(p0[0], ya, p0[1], s0, (ya-y0)*0.47, col(ya)), pv(p1[0], ya, p1[1], s1, (ya-y0)*0.47, col(ya)),
                 pv(p1[0], yb, p1[1], s1, (yb-y0)*0.47, col(yb)), pv(p0[0], yb, p0[1], s0, (yb-y0)*0.47, col(yb))]
            quad(q, mid, st)
    caps = [] if cap is None else (cap if isinstance(cap, list) else [cap])
    for y, rin, want in caps:   # flat annulus top/bottom of a collar
        for i in range(n):
            a0 = 2*math.pi*i/n; a1 = 2*math.pi*(i+1)/n
            pts = [(cx + r*math.cos(a0), cz + r*math.sin(a0)), (cx + r*math.cos(a1), cz + r*math.sin(a1)),
                   (cx + rin*math.cos(a1), cz + rin*math.sin(a1)), (cx + rin*math.cos(a0), cz + rin*math.sin(a0))]
            quad([pv(x, y, z, (x-cx)*0.8, (z-cz)*0.8, c1) for x, z in pts], want, st)
CLAMP_Y = (250, 256)
for d in DUCTS:
    cx, cz, r = d['cx'], d['cz'], d['r']
    boxfaces(cx-26, cx+26, UNIT_TOP, UNIT_TOP+12, cz-26, cz+26, PANEL, 110, 140)           # plenum / transition
    ring(cx, cz, r+4, UNIT_TOP+12, UNIT_TOP+20, DUCTM, 120, 150, cap=[(UNIT_TOP+20, r, (0, 1, 0))])   # bottom flange
    ring(cx, cz, r, UNIT_TOP+20, 290, DUCTM, 150, 80, splits=(150, 192, 204, 212, 240, 250, 256, 274))  # duct body (v8: shading rows)
    ring(cx, cz, r+4, 204, 212, DUCTM, 120, 110, cap=[(212, r, (0, 1, 0)), (204, r, (0, -1, 0))])                 # mid stiffening band
    ring(cx, cz, r+3, CLAMP_Y[0], CLAMP_Y[1], RIVET, 110, 120, cap=[(CLAMP_Y[1], r, (0, 1, 0)), (CLAMP_Y[0], r, (0, -1, 0))])  # v8: pipe clamp
    ring(cx, cz, r+5, 290, 308, DUCTM, 90, 60, cap=[(290, r, (0, -1, 0))])                 # ceiling collar (into the rock)
    boxfaces(cx-26, cx+26, UNIT_TOP, UNIT_TOP+12, cz-26, cz+26, PANEL, 110, 140, faces='t')
# v8 detail: tie strut between the two pipe clamps (bottom face included)
STRUT = (-1335, -1317, 248, 258, 302, 310)
boxfaces(STRUT[0], STRUT[1], STRUT[2], STRUT[3], STRUT[4], STRUT[5], RIVET, 100, 120, faces='nst')
quad([pv(STRUT[0], STRUT[2], STRUT[4], 0, 0, 90), pv(STRUT[1], STRUT[2], STRUT[4], 14, 0, 90),
      pv(STRUT[1], STRUT[2], STRUT[5], 14, 6, 90), pv(STRUT[0], STRUT[2], STRUT[5], 0, 6, 90)], (0, -1, 0), RIVET)

# ------------------------------------------------------------------ v8: ceiling lamp
LAMP_BOX = (-1346, -1306, 219, 231, 288, 294)     # x0,x1,z0,z1,y0,y1 (housing)
LIGHT = (-1326.0, 284.0, 225.0)                  # light point just under the lamp face
LX0, LX1, LZ0, LZ1 = LAMP_BOX[:4]
boxfaces(LX0, LX1, LAMP_BOX[4], LAMP_BOX[5], LZ0, LZ1, PANEL, 100, 115)
quad([pv(LX0, 288, LZ0, 0, 0, 95), pv(LX1, 288, LZ0, 32, 0, 95), pv(LX1, 288, LZ1, 32, 10, 95), pv(LX0, 288, LZ1, 0, 10, 95)], (0, -1, 0), PANEL)
for hx in (-1340, -1312):                        # two hanger rods into the rock
    boxfaces(hx-1, hx+1, LAMP_BOX[5], 306, 224, 226, PANEL, 90, 70, faces='nsew')
LAMP_FACE = [pv(-1344, 287.5, 221, 0, 0, 255), pv(-1308, 287.5, 221, 32, 0, 255), pv(-1308, 287.5, 229, 32, 33.75, 255), pv(-1344, 287.5, 229, 0, 33.75, 255)]
quad(LAMP_FACE, (0, -1, 0), LAMP)

# ------------------------------------------------------------------ v8: north wall return-air grille
def wall93n(x): return 448 + (x + 1322)*(452 - 448)/(-1450 + 1322)
GX0, GX1 = -1420, -1380
gz0, gz1 = wall93n(GX0) - 1, wall93n(GX1) - 1
quad([pv(GX1, 20, gz1, 0, 0, 62), pv(GX0, 20, gz0, 32, 0, 62), pv(GX0, 48, gz0, 32, 22.4, 74), pv(GX1, 48, gz1, 0, 22.4, 74)], (0, 0, -1), LOUVRE)

# ------------------------------------------------------------------ v9: roof-gun shaft, hatch and lowering mechanism
SX0, SX1, SZ0, SZ1 = SHAFT
SH = PANEL
def pvc(x, y, z, s, t, rgb): return [x, y, z, s*32, t*32, rgb[0], rgb[1], rgb[2], 255]
def vface(a, b, y0, y1, want, st, c0, c1):
    L = math.hypot(b[0]-a[0], b[1]-a[1])
    quad([pv(a[0], y0, a[1], 0, 0, c0), pv(b[0], y0, b[1], L, 0, c0), pv(b[0], y1, b[1], L, (y1-y0), c1), pv(a[0], y1, a[1], 0, (y1-y0), c1)], want, st)
def ybox(x0, x1, y0, y1, z0, z1, st, col, faces='nsewbt', k=0.8):
    """Axis box, faces n s e w b(ottom) t(op); steel UVs ~1 texel per 1.25 units."""
    c = col if isinstance(col, tuple) else (col, col, col)
    def Q(pts, want, uvf): quad([pvc(x, y, z, *uvf(x, y, z), c) for x, y, z in pts], want, st)
    if 'b' in faces: Q([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0), lambda x, y, z: ((x - x0)*k, (z - z0)*k))
    if 't' in faces: Q([(x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)], (0, 1, 0), lambda x, y, z: ((x - x0)*k, (z - z0)*k))
    if 's' in faces: Q([(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)], (0, 0, -1), lambda x, y, z: ((x - x0)*k, (y - y0)*k))
    if 'n' in faces: Q([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1), lambda x, y, z: ((x - x0)*k, (y - y0)*k))
    if 'w' in faces: Q([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], (-1, 0, 0), lambda x, y, z: ((z - z0)*k, (y - y0)*k))
    if 'e' in faces: Q([(x1, y0, z0), (x1, y0, z1), (x1, y1, z1), (x1, y1, z0)], (1, 0, 0), lambda x, y, z: ((z - z0)*k, (y - y0)*k))
# shaft walls (shading rows) and roof
WALL_ROWS = [COLLAR_Y, 302, 330, 360, 400, SHAFT_TOP]
for a, b, want in (((SX0, SZ0), (SX1, SZ0), (0, 0, 1)), ((SX1, SZ1), (SX0, SZ1), (0, 0, -1)),
                   ((SX0, SZ1), (SX0, SZ0), (1, 0, 0)), ((SX1, SZ0), (SX1, SZ1), (-1, 0, 0))):
    for y0, y1 in zip(WALL_ROWS, WALL_ROWS[1:]):
        L = math.hypot(b[0]-a[0], b[1]-a[1])
        quad([pv(a[0], y0, a[1], 0, y0*0.8, 70), pv(b[0], y0, b[1], L*0.8, y0*0.8, 70), pv(b[0], y1, b[1], L*0.8, y1*0.8, 70), pv(a[0], y1, a[1], 0, y1*0.8, 70)], want, SH)
quad([pv(SX0, SHAFT_TOP, SZ0, 0, 0, 40), pv(SX1, SHAFT_TOP, SZ0, 80, 0, 40), pv(SX1, SHAFT_TOP, SZ1, 80, 80, 40), pv(SX0, SHAFT_TOP, SZ1, 0, 80, 40)], (0, -1, 0), SH)
# collar frame under the rock edge: hazard stripes (stock 0x44c band, t 1.6..9.6) all round
FRAME_W = 5
def frame_strip(poly, uvf):
    g = Polygon(poly).intersection(CEILPOLY)
    for gg in getattr(g, 'geoms', [g]):
        if gg.geom_type != 'Polygon' or gg.area < 1e-3: continue
        for tt in shapely.constrained_delaunay_triangles(gg).geoms:
            pts = list(tt.exterior.coords)[:3]
            emit(HAZ, orient([pv(x, COLLAR_Y, z, *uvf(x, z), 92) for x, z in pts], (0, -1, 0)))
F = FRAME_W
frame_strip([(SX0-F, SZ0-F), (SX1+F, SZ0-F), (SX1, SZ0), (SX0, SZ0)], lambda x, z: (x - SX0 + F, 1.6 + 8*(SZ0 - z)/F))
frame_strip([(SX0, SZ1), (SX1, SZ1), (SX1+F, SZ1+F), (SX0-F, SZ1+F)], lambda x, z: (x - SX0 + F, 1.6 + 8*(z - SZ1)/F))
frame_strip([(SX0-F, SZ0-F), (SX0, SZ0), (SX0, SZ1), (SX0-F, SZ1+F)], lambda x, z: (z - SZ0 + F, 1.6 + 8*(SX0 - x)/F))
frame_strip([(SX1, SZ0), (SX1+F, SZ0-F), (SX1+F, SZ1+F), (SX1, SZ1)], lambda x, z: (z - SZ0 + F, 1.6 + 8*(x - SX1)/F))
ce = list(COLLAR.exterior.coords)                     # outer lip up into the rock (as v8)
for a, b in zip(ce, ce[1:]):
    m = Point((a[0]+b[0])/2, (a[1]+b[1])/2)
    if CEILPOLY.exterior.distance(m) < 1.0: continue
    n = (b[1]-a[1], -(b[0]-a[0])); L = math.hypot(*n); n = (n[0]/L, n[1]/L)
    if COLLAR.contains(Point(m.x + n[0]*0.5, m.y + n[1]*0.5)): n = (-n[0], -n[1])
    vface(a, b, COLLAR_Y, 307, (n[0], 0, n[1]), RIVET, 85, 70)
# fixed sills along the south/north shaft walls (the guide rails stand on them)
HATCH_Y = (300, 302)                    # leaf underside / top
SILL = 5
SILL_S = (SZ0, SZ0 + SILL); SILL_N = (SZ1 - SILL, SZ1)
for z0, z1 in (SILL_S, SILL_N):
    ybox(SX0, SX1, HATCH_Y[0], HATCH_Y[1], z0, z1, RIVET, 88, faces='bnst')
# two hatch leaves, hinged along the west and east shaft walls, meeting in the middle
LEAF_Z = (SILL_S[1] + 1, SILL_N[0] - 1)  # 350..438
SEAM = (SX0 + SX1)//2                   # -1223
HINGE_W = (SX0 + 1, HATCH_Y[1]); HINGE_E = (SX1 - 1, HATCH_Y[1])   # axis (x, y), parallel to z
GRP_LEAFW, GRP_LEAFE, GRP_BOLTS, GRP_CARR, GRP_STAGE2, GRP_LENS = 3, 4, 5, 6, 7, 8
BOLT_Z = (392, 428)                     # two locking bolts across the seam
BOLT_ROD = (-1229, -1216); BOLT_TRAVEL = 12
STRAP_Z = (360, 394, 428 - 0)           # hinge straps on the leaf undersides
SEAM_GAP = (SEAM - 1, SEAM + 1)         # the leaves clear each other while turning; a flap closes the gap
def leaf(x0, x1, hinge_x, grp, west):
    global CUR_GRP
    CUR_GRP = grp
    y0, y1 = HATCH_Y; z0, z1 = LEAF_Z
    band = (x1 - 8, x1) if west else (x0, x0 + 8)
    plate = (x0, band[0]) if west else (band[1], x1)
    ybox(plate[0], plate[1], y0, y1, z0, z1, RIVET, 105, faces='b')
    quad([pv(x, y0, z, z - z0, 1.6 + 8*abs(x - (x1 if west else x0))/8, 110) for x, z in ((band[0], z0), (band[1], z0), (band[1], z1), (band[0], z1))], (0, -1, 0), HAZ)
    if west:                            # seam flap under the east leaf's edge (the east leaf opens first)
        ybox(x1 - 2, SEAM_GAP[1] + 2, y0 - 1, y0, z0, z1, PANEL, 95, faces='bnsew')
    ybox(x0, x1, y0, y1, z0, z1, PANEL, 80, faces='tnsew')
    for zs in STRAP_Z:                  # hinge straps
        hx0, hx1 = (hinge_x, hinge_x + 12) if west else (hinge_x - 12, hinge_x)
        ybox(hx0, hx1, y0 - 1, y0, zs - 3, zs + 3, RIVET, 120, faces='bnsew')
    for zb in BOLT_Z:                   # bolt housing (west) / keeper (east)
        if west: ybox(-1238, -1228, y0 - 3, y0, zb - 3, zb + 3, PANEL, 125, faces='bnsew')
        else: ybox(-1219, -1212, y0 - 3, y0, zb - 3, zb + 3, PANEL, 125, faces='bnsew')
    CUR_GRP = 0
leaf(HINGE_W[0], SEAM_GAP[0], HINGE_W[0], GRP_LEAFW, True)
leaf(SEAM_GAP[1], HINGE_E[0], HINGE_E[0], GRP_LEAFE, False)
CUR_GRP = GRP_BOLTS                      # bolt rods: slide west, then swing with the west leaf
for zb in BOLT_Z:
    ybox(BOLT_ROD[0], BOLT_ROD[1], HATCH_Y[0] - 2, HATCH_Y[0], zb - 1, zb + 1, DUCTM, 170, faces='bnsew')
CUR_GRP = 0
for hx in (HINGE_W[0], HINGE_E[0]):     # fixed hinge knuckles on the axis
    for zs in STRAP_Z:
        ybox(hx - 1, hx + 1, HATCH_Y[1] - 1, HATCH_Y[1] + 1, zs - 4, zs + 4, DUCTM, 95, faces='bnsew')
# warning beacon on the south frame strip, in line with the seam
BEACON = (SEAM - 4, SEAM + 4, SZ0 - 5, SZ0 - 1)
ybox(BEACON[0], BEACON[1], COLLAR_Y - 3, COLLAR_Y, BEACON[2], BEACON[3], PANEL, 70, faces='bnsew')
CUR_GRP = GRP_LENS
LENS_RGB = (255, 46, 28)
ybox(BEACON[0] + 1, BEACON[1] - 1, COLLAR_Y - 7, COLLAR_Y - 3, BEACON[2] + 1, BEACON[3] - 1, PANEL, LENS_RGB, faces='bnsew')
CUR_GRP = 0
# guide rails on the south/north walls, standing on the sills
RAIL_X = (-1218, -1210)
for z0, z1, face in ((SZ0, SILL_S[1], 'new'), (SILL_N[0], SZ1, 'sew')):
    ybox(RAIL_X[0], RAIL_X[1], HATCH_Y[1], SHAFT_TOP, z0, z1, DUCTM, 100, faces=face + 'b')
# telescopic ram (fixed outer cylinder + mount plate under the shaft roof)
GUN_AXIS = (-1214, 404)
RAM = dict(outer=(6, 405, SHAFT_TOP - 2), stage2=(4, 404, 461), stage3=(2.5, 400, 460))   # nested, overlap >= 6 when out
ring(GUN_AXIS[0], GUN_AXIS[1], RAM['outer'][0], RAM['outer'][1], RAM['outer'][2], DUCTM, 95, 60, cap=[(RAM['outer'][1], RAM['stage2'][0], (0, -1, 0))])
ybox(GUN_AXIS[0] - 10, GUN_AXIS[0] + 10, SHAFT_TOP - 2, SHAFT_TOP, GUN_AXIS[1] - 10, GUN_AXIS[1] + 10, RIVET, 70, faces='bnsew')
# carriage (stowed: GUN_DROP above its deployed place), its guide shoes, gun flange, ram stage 3
CARR_PLATE = (-1236, -1192, 297 + GUN_DROP, 300 + GUN_DROP, LEAF_Z[0] + 1, LEAF_Z[1] - 1)   # 351..437
CUR_GRP = GRP_CARR
cx0, cx1, cy0, cy1, cz0, cz1 = CARR_PLATE
ybox(cx0, cx1, cy0, cy1, cz0, cz1, RIVET, 120)
for zf_, zs_, zc0, zc1 in ((cz0 - 2, cz0, SZ0 + 1, SILL_S[1]), (cz1, cz1 - 2, SILL_N[0], SZ1 - 1)):
    ybox(RAIL_X[0] - 3, RAIL_X[1] + 3, cy1, cy0 + 12, zs_, zs_ + 2, PANEL, 112)               # standoff on the carriage
    ybox(RAIL_X[0] - 3, RAIL_X[1] + 3, cy0 + 6, cy0 + 12, zf_, zf_ + 2, PANEL, 110)          # shoe plate (clear of the sill)
    ybox(RAIL_X[0] - 3, RAIL_X[0], cy0 + 6, cy0 + 12, zc0, zc1, PANEL, 105, faces='bnsewt')  # cheeks round the rail
    ybox(RAIL_X[1], RAIL_X[1] + 3, cy0 + 6, cy0 + 12, zc0, zc1, PANEL, 105, faces='bnsewt')
ybox(GUN_AXIS[0] - 8, GUN_AXIS[0] + 8, cy0 - 1, cy0, GUN_AXIS[1] - 8, GUN_AXIS[1] + 8, DUCTM, 110, faces='bnsew')   # gun flange
ring(GUN_AXIS[0], GUN_AXIS[1], RAM['stage3'][0], RAM['stage3'][1], RAM['stage3'][2], DUCTM, 175, 140, n=8)
CUR_GRP = GRP_STAGE2
ring(GUN_AXIS[0], GUN_AXIS[1], RAM['stage2'][0], RAM['stage2'][1], RAM['stage2'][2], DUCTM, 150, 120, n=10, cap=[(RAM['stage2'][1], RAM['stage3'][0], (0, -1, 0))])
CUR_GRP = 0
GRP_SHADE_DY = {GRP_CARR: -GUN_DROP, GRP_STAGE2: -GUN_DROP/2}
# v9 deploy sequence (60 Hz ticks from the alarm): bolts, east leaf, west leaf (with the seam flap), lowering
SEQ = dict(bolts=(0, 30), leaf_e=(30, 96), leaf_w=(48, 114), lower=(114, 234))
HATCH_DEG = 90
def smooth01(t): t = max(0.0, min(1.0, t)); return t*t*(3 - 2*t)
def seq_pose(tick):
    def ph(k): a, b = SEQ[k]; return smooth01((tick - a)/(b - a))
    return dict(bolt=BOLT_TRAVEL*ph('bolts'), phiE=HATCH_DEG*ph('leaf_e'), phiW=HATCH_DEG*ph('leaf_w'),
                carr=-int(math.floor(GUN_DROP*ph('lower') + 0.5)), fan=0)   # bake the moving mechanism where it is seen: deployed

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
    armour=dict(pos=(-1464, 0, 192), look=(0.7, 0, 0.7)),         # v8: SW corner of 93 (007 only)
    guard3_spawn=dict(pos=(-1348, 0, 86), look=(0, 0, 1)),        # v8: room 85, south of the blast door (007 only)
    guard3_target=dict(pos=(-1372, 0, 214), look=(0, 0, 1)),      # v8: just inside 93, west of the door axis
)
PAD_ORDER = ('guard_a', 'guard_b', 'sentry', 'sentry_aim', 'armour', 'guard3_spawn', 'guard3_target')
PAD_ROOM = dict(guard3_spawn=85)
DOOR = dict(pos=(DOOR_X0 + 2.868087, 19.0, 153.5), up=(1.0, 0.0, 0.0), look=(0.0, 1.0, 0.0))  # stock pad 159 bbox
PORTAL = [(DOOR_X1, DOOR_Y, Z85E), (DOOR_X0, DOOR_Y, Z85W), (DOOR_X0, 0, Z85W), (DOOR_X1, 0, Z85E)]
TELEPORT = [(-1348, 196, 0.0), (-1312, 204, 0.0), (-1384, 204, 0.0)]   # theta 0 = facing +Z (into the room)
for k, p in PADS.items():
    if PAD_ROOM.get(k, 93) == 93: assert WALK.contains(Point(p['pos'][0], p['pos'][2]).buffer(12)), k
# armour: a corner, clear of the door aperture, the guards and the teleport spots
assert Point(PADS['armour']['pos'][0], PADS['armour']['pos'][2]).distance(LineString([(DOOR_X0, Z93W), (DOOR_X1, Z93E)])) > 50
for x, z, _ in TELEPORT: assert math.hypot(x - PADS['armour']['pos'][0], z - PADS['armour']['pos'][2]) > 60
# the third guard runs straight from 85 through the door aperture
assert DOOR_X0 + 20 < PADS['guard3_spawn']['pos'][0] < DOOR_X1 - 20
assert LineString([(PADS['guard3_spawn']['pos'][0], Z85W), (PADS['guard3_target']['pos'][0], PADS['guard3_target']['pos'][2])]).within(WALK.buffer(0.5).union(box(DOOR_X0, 140, DOOR_X1, 170)))
for x, z, _ in TELEPORT: assert WALK.contains(Point(x, z))
for d_ in DUCTS: assert HOLE.contains(Point(d_['cx'], d_['cz']).buffer(d_['r'] + 5))

# ------------------------------------------------------------------ v8: baked lighting (vertex colours)
import copy
add93 = [(st, [list(v) for v in tri], g) for st, tri, g in add93]     # every triangle owns its vertices
UNSHADED93 = copy.deepcopy(add93)
def _sub(a, b): return [a[i]-b[i] for i in range(3)]
def _dot(a, b): return sum(a[i]*b[i] for i in range(3))
def _norm(a):
    l = math.sqrt(_dot(a, a)) or 1.0; return [a[i]/l for i in range(3)]
def sat(x): return max(0.0, min(1.0, x))
OCC_BOX = [(PLINTH[0], 0, PLINTH[2], PLINTH[1], UNIT_TOP, PLINTH[3])]
OCC_BOX += [(d['cx']-26, UNIT_TOP, d['cz']-26, d['cx']+26, UNIT_TOP+12, d['cz']+26) for d in DUCTS]
OCC_BOX += [(STRUT[0], STRUT[2], STRUT[4], STRUT[1], STRUT[3], STRUT[5])]
OCC_CYL = [(d['cx'], d['cz'], d['r'] + 1, UNIT_TOP + 12, 306) for d in DUCTS]
LSAMP = [(LIGHT[0] + dx, LIGHT[1], LIGHT[2] + dz) for dx, dz in ((0, 0), (-14, -3), (14, -3), (-14, 3), (14, 3))]
def seg_box(p, q, b):
    t0, t1 = 0.0, 1.0
    for i in range(3):
        d = q[i] - p[i]; lo, hi = b[i], b[i+3]
        if abs(d) < 1e-9:
            if p[i] < lo or p[i] > hi: return False
        else:
            a_, b_ = (lo - p[i])/d, (hi - p[i])/d
            if a_ > b_: a_, b_ = b_, a_
            t0, t1 = max(t0, a_), min(t1, b_)
            if t0 > t1: return False
    return True
def seg_cyl(p, q, c):
    cx, cz, r, y0, y1 = c
    for k in range(1, 24):
        t = k/24; x = p[0] + (q[0]-p[0])*t; y = p[1] + (q[1]-p[1])*t; z = p[2] + (q[2]-p[2])*t
        if y0 <= y <= y1 and (x-cx)**2 + (z-cz)**2 < r*r: return True
    return False
def visibility(P):
    vis = 0
    for L in LSAMP:
        if not any(seg_box(P, L, b) for b in OCC_BOX) and not any(seg_cyl(P, L, c) for c in OCC_CYL): vis += 1
    return vis/len(LSAMP)
def s15(x): return sat(x)**1.5
def dist_rect(x, z, r):
    dx = max(r[0] - x, 0, x - r[1]); dz = max(r[2] - z, 0, z - r[3]); return math.hypot(dx, dz)
ROOMX = ROOM.exterior
LIGHT_BASE, LIGHT_GAIN, LIGHT_R = 0.94, 0.45, 650.0
SHADE_STATS = Counter()
def shade_vertex(v, nv, st, grp=0):
    x, y, z = v[0], v[1] + GRP_SHADE_DY.get(grp, 0), v[2]
    P = [x + nv[0]*1.5, y + nv[1]*1.5, z + nv[2]*1.5]
    dv = _sub(LIGHT, P); d = math.sqrt(_dot(dv, dv)); dn = [c/d for c in dv]
    lam = sat((_dot(nv, dn) + 0.3)/1.3)
    em = sat((LIGHT[1] - P[1])/d*2 + 0.15)          # the lamp lights downwards only
    fall = sat(1 - d/LIGHT_R)**2
    light = 0.0
    if lam > 0 and em > 0 and fall > 0 and y < CEIL + 0.5:
        light = LIGHT_GAIN*fall*lam*em*visibility(P)
    ao = 1.0
    inshaft = SX0 - 0.5 <= x <= SX1 + 0.5 and SZ0 - 0.5 <= z <= SZ1 + 0.5 and y >= COLLAR_Y + 0.5
    fanr = min(math.hypot(x - fx, y - fy) for fx, fy in FAN_C)
    if inshaft and y <= HATCH_Y[1] + 0.5 and nv[1] < -0.5:
        ao *= 0.9; SHADE_STATS['hatch'] += 1                          # v9: hatch / sill undersides at the ceiling
    elif inshaft and grp in (GRP_LEAFW, GRP_LEAFE, GRP_BOLTS):
        ao *= 0.62; SHADE_STATS['hatch'] += 1                         # leaf tops and edges (seen open, in the shaft)
    elif inshaft:
        ao *= 0.55 - 0.15*sat((y - COLLAR_Y)/40); SHADE_STATS['shaft'] += 1
    elif fanr < FAN_LIP[1] + 1.5 and FAN_GRILLE_Z - 0.5 <= z <= FAN_ZBACK + 0.5:
        ao *= 1 - 0.5*s15((z - FAN_ZF)/(FAN_ZBACK - FAN_ZF)) if z > FAN_ZF else 1.0   # v9: fan recess
        if z > FAN_ZF and fanr > FAN_RH - 3: ao *= 0.85                 # shroud wall / back corner
        SHADE_STATS['fan'] += 1
    elif st == FLOOR_ST and abs(y) < 0.01:
        dp = dist_rect(x, z, PLINTH)
        ao *= 1 - 0.38*s15(1 - dp/40)                                   # contact under the unit
        if z > PLINTH[3] and PLINTH[0] - 10 < x < PLINTH[1] + 10:
            ao *= 1 - 0.18*s15(1 - (z - PLINTH[3])/70)                   # behind the unit
        ao *= 1 - 0.15*s15(1 - ROOMX.distance(Point(x, z))/24)            # wall-floor corner
        SHADE_STATS['floor'] += 1
    elif PLINTH[0] - 2 <= x <= PLINTH[1] + 2 and PLINTH[2] - 6 <= z <= PLINTH[3] + 2 and y <= UNIT_TOP + 0.5:
        ao *= 0.72 + 0.28*sat(y/36); SHADE_STATS['machine'] += 1        # lower machine faces
    elif abs(nv[1]) < 0.5 and (ROOMX.distance(Point(x, z)) < 8 or (DOOR_X0 - 1 <= x <= DOOR_X1 + 1 and z < 175)):
        ao *= (1 - 0.22*s15(1 - y/26))*(1 - 0.18*s15(1 - (CEIL - y)/26)); SHADE_STATS['wall'] += 1
    elif nv[1] < -0.5 and y >= 295 and st == CEIL_ST:
        dw = CEILPOLY.exterior.distance(Point(x, z))
        ao *= 1 - 0.2*s15(1 - dw/40)
        for dd in DUCTS: ao *= 1 - 0.15*s15(1 - (math.hypot(x - dd['cx'], z - dd['cz']) - dd['r'] - 5)/20)
        ao *= 1 - 0.15*s15(1 - dist_rect(x, z, (SX0-5, SX1+5, SZ0-5, SZ1+5))/20)
        SHADE_STATS['ceil'] += 1
    else:
        for dd in DUCTS:
            rr_ = math.hypot(x - dd['cx'], z - dd['cz'])
            if rr_ < dd['r'] + 6 and UNIT_TOP + 12 <= y <= 310:
                ao *= 1 - 0.25*s15(1 - (y - (UNIT_TOP + 20))/14)        # above the bottom flange
                if 190 <= y <= 204: ao *= 1 - 0.25*s15(1 - (204 - y)/12)   # under the stiffening band
                if 238 <= y <= CLAMP_Y[0]: ao *= 1 - 0.22*s15(1 - (CLAMP_Y[0] - y)/12)   # under the clamp
                if 270 <= y <= 290: ao *= 1 - 0.2*s15(1 - (290 - y)/18)  # into the ceiling collar
                if nv[1] < -0.5: ao *= 0.8                               # undersides of band/clamp
                SHADE_STATS['duct'] += 1
        if STRUT[0] - 1 <= x <= STRUT[1] + 1 and STRUT[4] - 1 <= z <= STRUT[5] + 1 and nv[1] < -0.5: ao *= 0.75
    f = (LIGHT_BASE + light)*ao
    if light > 0.02: SHADE_STATS['lit'] += 1
    return f
for st, tri, grp in add93:
    if st == LAMP or grp == GRP_LENS: continue              # emitters keep their colour
    n = normal(tri); nv = _norm([-c for c in n])           # visible side (stock: normal faces away)
    for v in tri:
        f = shade_vertex(v, nv, st, grp)
        for k in (5, 6, 7): v[k] = max(0, min(255, v[k]*f))
# sort: static geometry first, by render state (first-use order) so the list
# switches state rarely; v9: the animated groups last, one after the other, so
# their vertices form one contiguous tail of the vertex buffer
order = {}
for st, _, _ in add93: order.setdefault(st, len(order))
add93.sort(key=lambda g: (g[2], order[g[0]]))
UNSHADED93.sort(key=lambda g: (g[2], order[g[0]]))

# ------------------------------------------------------------------ emit streams
def rhaz(x): return int(x + 0.5) if x >= 0 else -int(-x + 0.5)   # = runtime cpRound (half away from zero)
def local(v): return [rhaz(v[i] - ORIGIN[i]) for i in range(3)] + [int(round(v[3])), int(round(v[4]))] + [max(0, min(255, int(round(c)))) for c in v[5:9]]
def cmd(a, b): return struct.pack('>II', a & 0xffffffff, b & 0xffffffff)
def material(st): return b''.join(cmd(a, b) for a, b in st)
def emit_groups(groups, vbuf, start_state=None, vinfo=None):
    """Batch triangles of each render state into 16-vertex loads + TRI4.
    groups: (state, tri) or (state, tri, anim group). v9: a batch never mixes
    animation groups (the dedup key includes the group), so a moving vertex is
    never shared with a static triangle. vinfo gets (group, exact x, y, z) of
    every emitted vertex."""
    dl = bytearray(); cur = start_state; ntri = 0
    merged = []
    for g in groups:
        st, tri = g[0], g[1]; grp = g[2] if len(g) > 2 else 0
        if merged and merged[-1][0] == st and merged[-1][1] == grp: merged[-1][2].append(tri)
        else: merged.append((st, grp, [tri]))
    for st, grp, tris in merged:
        if st != cur: dl += material(st); cur = st
        i = 0
        while i < len(tris):
            batch = []; bt = []; src = {}
            while i < len(tris):
                lv = [tuple(local(v)) for v in tris[i]]
                if len(set(lv)) < 3: i += 1; continue
                need = [v for v in dict.fromkeys(lv) if v not in batch]
                if len(batch) + len(need) > 16: break
                for k_, v_ in zip(lv, tris[i]): src.setdefault(k_, v_)
                batch += need; bt.append([batch.index(v) for v in lv]); i += 1
            if not batch: continue
            base = len(vbuf); vbuf.extend(batch)
            if vinfo is not None: vinfo.extend((grp, src[k_][0], src[k_][1], src[k_][2]) for k_ in batch)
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
V93INFO = []
d93, n93 = emit_groups(add93, v93, None, V93INFO)
dl93 = d93 + cmd(0xb8000000, 0)
# v9: the moving parts are one contiguous tail of the vertex buffer
ANIM0 = next(i for i, g in enumerate(V93INFO) if g[0] != 0)
assert all(g[0] == 0 for g in V93INFO[:ANIM0]) and all(g[0] != 0 for g in V93INFO[ANIM0:]), 'animated vertices not contiguous'
GRP_NAMES = {1: 'fan0', 2: 'fan1', GRP_LEAFW: 'leaf_w', GRP_LEAFE: 'leaf_e', GRP_BOLTS: 'bolts', GRP_CARR: 'carriage', GRP_STAGE2: 'ram_stage2', GRP_LENS: 'beacon_lens'}
NGRP = max(GRP_NAMES) + 1
def Lf(x, y): return (x - ORIGIN[0], y - ORIGIN[1])
PIVOT = {1: Lf(*FAN_C[0]), 2: Lf(*FAN_C[1]), GRP_LEAFW: Lf(*HINGE_W), GRP_LEAFE: Lf(*HINGE_E), GRP_BOLTS: Lf(*HINGE_W),
         GRP_CARR: (0.0, 0.0), GRP_STAGE2: (0.0, 0.0), GRP_LENS: (0.0, 0.0)}
ANIMV = []
for i in range(ANIM0, len(v93)):
    grp, fx, fy, fz = V93INFO[i]; v = v93[i]
    lx, ly = fx - ORIGIN[0], fy - ORIGIN[1]
    assert (rhaz(lx), rhaz(ly), rhaz(fz - ORIGIN[2])) == tuple(v[:3]), (i, v, lx, ly)
    ANIMV.append((i, grp, v[0], v[1], v[2], lx, ly))
GRP_COUNT = Counter(g for _, g, *_ in ANIMV)
assert set(GRP_COUNT) == set(GRP_NAMES), GRP_COUNT
# every batch is either all static or all one group (bounds refresh relies on it)
for off in range(0, len(dl93), 8):
    w0, w1 = struct.unpack_from('>II', dl93, off)
    if w0 >> 24 == 0x04:
        base = (w1 & 0xffffff)//16; n = ((w0 >> 20) & 15) + 1
        assert base + n <= ANIM0 or base >= ANIM0, ('batch straddles the animated tail', base, n)
panel_keys = {tuple(local(v)[:5]) for v in PANEL_Q}
PANELV = [(i, *v[:3]) for i, v in enumerate(v93) if tuple(v[:5]) in panel_keys]
assert len(PANELV) >= 4, PANELV
assert len(dl93) <= 4096*8, len(dl93)   # bg.c controlScratch (v8: 4096 Gfx)
UNS_V = []; UNS_D, _ = emit_groups(UNSHADED93, UNS_V, None); UNS_D += cmd(0xb8000000, 0)
for v in v85 + v93:
    for c in v[:3]: assert -32768 <= c <= 32767
def vbytes(vs): return b''.join(struct.pack('>hhhHhh4B', v[0], v[1], v[2], 0, v[3], v[4], *v[5:9]) for v in vs)
def stock_vbytes(vs): return b''.join(struct.pack('>hhhHhh4B', *v) for v in vs)
V85B = stock_vbytes(v85[:len(V)]) + vbytes(v85[len(V):]); V93B = vbytes(v93)
assert V85B[:len(RAW)] == RAW
assert len(new85) <= 8*4096 and len(dl93) <= 8*4096
V93U = vbytes(UNS_V)

# ------------------------------------------------------------------ v9: clearance of the moving parts (offline proof)
if not os.environ.get('CP9_NO_CLEARANCE'):
    sys.path.insert(0, str(HERE))
    import clearance as CL, gunmodel as GM
    GN = {v: k for k, v in GRP_NAMES.items()}
    PIV = {g: Lf(*{GRP_LEAFW: HINGE_W, GRP_LEAFE: HINGE_E, GRP_BOLTS: HINGE_W}.get(g, (0, 0))) for g in GRP_NAMES}
    PIVA = {g: (PIV[g][0] + ORIGIN[0], PIV[g][1] + ORIGIN[1]) for g in GRP_NAMES}
    REG = (SX0 - 8, 248, SZ0 - 8), (SX1 + 8, SHAFT_TOP + 8, SZ1 + 8)
    def in_reg(t): return all(REG[0][0] <= p[0] <= REG[1][0] and REG[0][1] <= p[1] <= REG[1][1] and REG[0][2] <= p[2] <= REG[1][2] for p in t)
    SHAFTTRIS = [(tri, g) for st, tri, g in add93 if in_reg(tri)]
    def posed(sel, P):
        out = []
        for tri, g in SHAFTTRIS:
            if not sel(g, tri): continue
            out.append([(*CL.pose_xy(p[0], p[1], g, P, PIVA, GN), p[2]) for p in tri])
        return out
    def is_knuckle(tri):   # fixed hinge knuckles sit on the leaf axis by design
        return all(abs(p[0] - HINGE_W[0]) <= 1.01 or abs(p[0] - HINGE_E[0]) <= 1.01 for p in tri) and all(HATCH_Y[1] - 1.01 <= p[1] <= HATCH_Y[1] + 1.01 for p in tri)
    def is_rail(tri): return all(RAIL_X[0] - 0.01 <= p[0] <= RAIL_X[1] + 0.01 for p in tri) and min(p[1] for p in tri) >= HATCH_Y[1] - 0.01 and not (LEAF_Z[0] <= min(p[2] for p in tri) and max(p[2] for p in tri) <= LEAF_Z[1])
    def is_frame(tri): return max(p[1] for p in tri) <= COLLAR_Y + 0.01 or (min(p[1] for p in tri) >= COLLAR_Y - 0.01 and max(p[1] for p in tri) <= 307.01 and not all(SX0 - 0.01 <= p[0] <= SX1 + 0.01 and SZ0 - 0.01 <= p[2] <= SZ1 + 0.01 for p in tri))
    G = CL.Grid(REG[0], REG[1])
    STATIC_SEL = lambda g, t: g == 0 and not is_knuckle(t)
    CLEAR = {}
    def check(name, A, B, thr):
        if not len(A) or not len(B): raise SystemExit('clearance %s: empty set' % name)
        lo = A.min(0) - thr - 0.01; hi = A.max(0) + thr + 0.01
        B = B[np.all((B >= lo) & (B <= hi), axis=1)]
        CLEAR.setdefault(name, 0)
        if not len(B): return
        lo = B.min(0) - thr - 0.01; hi = B.max(0) + thr + 0.01
        A = A[np.all((A >= lo) & (A <= hi), axis=1)]
        if not len(A): return
        h = G.hits(G.occ(B, thr), A)
        CLEAR[name] = CLEAR.get(name, 0) + len(h)
        if len(h): raise SystemExit('clearance %s: %d sample points closer than %.1f, e.g. %r' % (name, len(h), thr, h[:3].tolist()))
    PARK = 3.92699
    REST = dict(bolt=0, phiE=0, phiW=0, carr=0, fan=0)
    leaves = lambda g, t: g in (GRP_LEAFW, GRP_LEAFE)
    static_pts = CL.sample(posed(STATIC_SEL, REST))
    static_norail = CL.sample(posed(lambda g, t: STATIC_SEL(g, t) and not is_rail(t), REST))
    stage2_rest = CL.sample(posed(lambda g, t: g == GRP_STAGE2, REST))
    carr_rest = CL.sample(posed(lambda g, t: g == GRP_CARR, REST))
    gun_parts = {lat: [(part, CL.sample([t for p_, _, t in GM.gun_tris(axis=GUN_AXIS, yaw=PARK, lift=GUN_DROP, lateral=lat) if p_ == part])) for part in ('root', 'turn', 'body', 'barrel')] for lat in (1, -1)}
    # 1.-4. the real deploy sequence, every 3 ticks: bolts, east leaf, west leaf (+ flap), lowering
    gun_static = {lat: [(part, CL.sample([t for p_, _, t in GM.gun_tris(axis=GUN_AXIS, yaw=PARK, lift=GUN_DROP, lateral=lat) if p_ == part])) for part in ('root', 'turn', 'body', 'barrel')] for lat in (1, -1)}
    for tick in sorted(set(list(range(0, SEQ['lower'][1] + 1, 4)) + [SEQ['leaf_e'][0] + 6, SEQ['leaf_w'][0] + 2, SEQ['lower'][1]])):
        P = seq_pose(tick)
        W_ = CL.sample(posed(lambda g, t: g in (GRP_LEAFW, GRP_BOLTS), P)); E_ = CL.sample(posed(lambda g, t: g == GRP_LEAFE, P))
        check('leaf_w+bolts vs shaft', W_, static_pts, 0.6); check('leaf_e vs shaft', E_, static_pts, 0.6)
        if P['phiE'] > 3: check('leaf_w+bolts vs leaf_e (east leaf lifted off the seam flap)', W_, E_, 0.6)
        if tick >= SEQ['bolts'][1] and P['phiE'] == 0:
            check('retracted bolts vs east leaf', CL.sample(posed(lambda g, t: g == GRP_BOLTS, P)), E_, 0.6)
        C_ = CL.sample(posed(lambda g, t: g == GRP_CARR, P)); S2 = CL.sample(posed(lambda g, t: g == GRP_STAGE2, P))
        check('carriage vs shaft/leaves', C_, np.vstack([static_norail, W_, E_]), 0.6)
        check('ram stage 2 vs leaves', S2, np.vstack([W_, E_]), 0.6)
        for lat in (1, -1):
            for part in ('root', 'turn', 'body', 'barrel'):
                pts = CL.sample([t for p_, _, t in GM.gun_tris(axis=GUN_AXIS, yaw=PARK, lift=GUN_DROP + P['carr'], lateral=lat) if p_ == part])
                check('gun %s vs shaft/leaves/ram' % part, pts, np.vstack([static_pts, W_, E_, S2]), 0.9)
                if part != 'root': check('gun %s vs carriage' % part, pts, C_, 0.9)
    if CLEAR.get('carriage vs shaft/leaves') is None: raise SystemExit('sequence not checked')
    OPEN = seq_pose(SEQ['lower'][1])
    open_leaves = CL.sample(posed(lambda g, t: g in (GRP_LEAFW, GRP_LEAFE, GRP_BOLTS), OPEN))
    # 5. deployed: the gun turns freely under the open hatch (any yaw). Only the
    # hatch/mechanism region (y >= 295): the barrel can reach room 93's north and
    # east walls when it aims straight there from pad 233 - unchanged since v7.
    mech_static = static_pts[static_pts[:, 1] >= 295]
    for yaw in range(0, 360, 15):
        for lat in (1, -1):
            pts = CL.sample([t for p_, _, t in GM.gun_tris(axis=GUN_AXIS, yaw=math.radians(yaw), lift=0, lateral=lat) if p_ != 'root'])
            check('deployed gun vs hatch/mechanism (any yaw)', pts, np.vstack([mech_static, open_leaves]), 0.9)
    print('clearance: %d checks, all clear (surfaces sampled every 0.8 units, exact point distances)' % len(CLEAR))
    CLEARANCE_CHECKS = len(CLEAR)
else:
    CLEARANCE_CHECKS = 0

def arr(name, b, typ='u8'):
    return 'static const u8 ' + name + '[] = {\n' + ''.join('    ' + ','.join(f'0x{x:02x}' for x in b[i:i+16]) + ',\n' for i in range(0, len(b), 16)) + '};\n'
lines = ['/* Generated by port/tools/control_v9/generate.py. Do not edit. */',
         '/* control_v9: room 85 with the blast-door opening and new room 93 (ventilation room, lamp, details, baked light,',
         ' * v9: roof-gun hatch + lowering mechanism, 3D fan rotors; moving parts in kCpAnimVtx). */']
h = '\n'.join(lines) + '\n' + arr('kCp85Vtx', V85B) + arr('kCp85Dl', new85) + arr('kCp93Vtx', V93B) + arr('kCp93Dl', dl93)
h += '#define CP_NTILES %d\n#define CP_INTERNAL_LINKS %d\n' % (len(tiles), internal)
h += 'static const s16 kCp93Tiles[CP_NTILES][3][2] = {\n' + ''.join('    {{%d,%d},{%d,%d},{%d,%d}},\n' % tuple(c for q in p for c in q) for p in tiles) + '};\n'
h += 'static const s16 kCpEdge85[7][2] = {' + ','.join('{%d,%d}' % q for q in EDGE85) + '};\n'
h += 'static const f32 kCpPortal[4][3] = {' + ','.join('{%.4ff,%.4ff,%.4ff}' % q for q in PORTAL) + '};\n'
def pad3(n, p): return '{%.4ff,%.4ff,%.4ff}' % p
h += '/* pads 231..237: ' + ', '.join(PAD_ORDER) + ' */\n'
h += '#define CP_NPADS %d\n' % len(PAD_ORDER)
h += 'static const f32 kCpPadPos[CP_NPADS][3] = {' + ','.join(pad3(k, PADS[k]['pos']) for k in PAD_ORDER) + '};\n'
h += 'static const f32 kCpPadLook[CP_NPADS][3] = {' + ','.join(pad3(k, PADS[k]['look']) for k in PAD_ORDER) + '};\n'
h += 'static const u8 kCpPadRoom[CP_NPADS] = {' + ','.join(str(PAD_ROOM.get(k, 93)) for k in PAD_ORDER) + '};\n'
h += '/* v9 moving parts: room-93 vertices %d.. (contiguous tail), rest position (local, check) + exact local x/y */\n' % ANIM0
h += ''.join('#define CP_G_%s %d\n' % (GRP_NAMES[g].upper(), g) for g in sorted(GRP_NAMES))
h += '#define CP_NGRP %d\n#define CP_ANIM_V0 %d\n#define CP_NANIMVTX %d\n' % (NGRP, ANIM0, len(ANIMV))
h += 'static const struct { u16 idx; u8 grp, pad; s16 x, y, z; f32 fx, fy; } kCpAnimVtx[CP_NANIMVTX] = {' + ','.join('{%d,%d,0,%d,%d,%d,%.4ff,%.4ff}' % q for q in ANIMV) + '};\n'
h += '/* rotation pivot per group (local x, y; axis parallel to z) */\n'
h += 'static const f32 kCpAnimPivot[CP_NGRP][2] = {{0.0f,0.0f},' + ','.join('{%.4ff,%.4ff}' % PIVOT[g] for g in range(1, NGRP)) + '};\n'
h += '#define CP_BOLT_TRAVEL %d   /* locking bolts slide this far (authored units, -x) */\n' % BOLT_TRAVEL
h += '#define CP_FAN_NBLADES %d\n' % FAN_NB
h += '/* hatch sequence (60 Hz ticks from the alarm, smoothstep per phase): bolts, east leaf, west leaf, lower */\n'
h += 'static const s16 kCpSeq[4][2] = {' + ','.join('{%d,%d}' % SEQ[k] for k in ('bolts', 'leaf_e', 'leaf_w', 'lower')) + '};\n'
h += '#define CP_HATCH_DEG %d\n' % HATCH_DEG
NB_ANIM = 0
for off in range(0, len(dl93), 8):
    w0, w1 = struct.unpack_from('>II', dl93, off)
    if w0 >> 24 == 0x04 and (w1 & 0xffffff)//16 >= ANIM0: NB_ANIM += 1
h += '#define CP_ANIM_NBATCH %d   /* G_VTX batches of the moving tail (vertex bounds refreshed after a move) */\n' % NB_ANIM
h += '/* bullet-impact clearing boxes (authored): shaft x0,x1,y0,y1,z0,z1; fan rotor discs cx,cy,r,z0,z1 */\n'
h += 'static const f32 kCpShaftBox[6] = {%.1ff,%.1ff,%.1ff,%.1ff,%.1ff,%.1ff};\n' % (SX0 - 1, SX1 + 1, COLLAR_Y - 8, SHAFT_TOP + 1, SZ0 - 1, SZ1 + 1)
h += 'static const f32 kCpFanDisc[2][5] = {' + ','.join('{%.1ff,%.1ff,%.1ff,%.1ff,%.1ff}' % (cx, cy, FAN_RH + 0.5, FAN_HUB[2] - 1, FAN_MOTOR[1] + 1) for cx, cy in FAN_C) + '};\n'
h += '#define CP_NPANELVTX %d\n' % len(PANELV)
h += 'static const struct { u16 idx; s16 x, y, z; } kCpPanelVtx[CP_NPANELVTX] = {' + ','.join('{%d,%d,%d,%d}' % q for q in PANELV) + '};\n'
h += '/* control panel hit box (authored): x0,x1,y0,y1,z0,z1 */\n'
h += 'static const f32 kCpPanelBox[6] = {-1340.0f,-1312.0f,78.0f,106.0f,265.0f,272.0f};\n'
h += '#define CP_GUN_DROP %d   /* roof gun stowed this far above its place, authored units (shaft roof %d) */\n' % (GUN_DROP, SHAFT_TOP)
h += 'static const f32 kCpUnitCentre[3] = {%.1ff,%.1ff,%.1ff};\n' % ((UNIT[0]+UNIT[1])/2, 60.0, (UNIT[2]+UNIT[3])/2)
h += 'static const f32 kCpLight[3] = {%.1ff,%.1ff,%.1ff};\n' % LIGHT
h += 'static const f32 kCpDoorPos[3] = {%.6ff,%.6ff,%.6ff};\n' % DOOR['pos']
h += 'static const struct { s16 x, z; f32 theta; } kCpWtSpots[3] = {' + ','.join('{%d,%d,%.1ff}' % q for q in TELEPORT) + '};\n'
OUT.write_text(h)

if os.environ.get('CP8_UNSHADED_OUT'):   # audit: same geometry without the baked lighting pass
    Path(os.environ['CP8_UNSHADED_OUT']).write_text(arr('kCp85Vtx', V85B) + arr('kCp85Dl', new85) + arr('kCp93Vtx', V93U) + arr('kCp93Dl', UNS_D))
meta = dict(version='control_v9', room85_origin=ORIGIN, ceiling_y=CEIL,
            room85_removed_triangles=removed85, room85_added_triangles=n85, room93_triangles=n93,
            room85_vtx=len(v85), room93_vtx=len(v93), room85_dl_bytes=len(new85), room93_dl_bytes=len(dl93),
            cloned_from_85=dict(cloned), kinds85=dict(KINDS),
            room93_outline=OUTLINE, room93_aabb=[ROOM.bounds[0], ROOM.bounds[2], ROOM.bounds[1], ROOM.bounds[3]],
            room93_area=ROOM.area, walk_area=WALK.area, unit_body=UNIT, plinth=PLINTH, unit_top=UNIT_TOP, ducts=DUCTS,
            door_opening=dict(x0=DOOR_X0, x1=DOOR_X1, y=DOOR_Y, z85=[Z85W, Z85E], z93=[Z93W, Z93E]),
            door_pad=DOOR, portal=PORTAL, pads=PADS, teleport=TELEPORT, edge85=EDGE85,
            stan_tiles=len(tiles), stan_internal_links=internal, stan_bridges=len(bridges),
            v8=dict(lamp_box=LAMP_BOX, light=LIGHT, shaft=SHAFT, shaft_top=SHAFT_TOP, collar_y=COLLAR_Y, gun_drop=GUN_DROP,
                    strut=STRUT, clamp_y=CLAMP_Y, fan_centres=FAN_C, panel_vertices=len(PANELV),
                    shade_stats=dict(SHADE_STATS), light_base=LIGHT_BASE, light_gain=LIGHT_GAIN, light_radius=LIGHT_R,
                    states93=len(order)),
            v9=dict(shaft=SHAFT, shaft_top=SHAFT_TOP, hatch_y=HATCH_Y, leaf_z=LEAF_Z, seam_x=SEAM, hinge_w=HINGE_W, hinge_e=HINGE_E,
                    sill=[SILL_S, SILL_N], bolt_z=BOLT_Z, bolt_rod=BOLT_ROD, bolt_travel=BOLT_TRAVEL, beacon=BEACON,
                    rails_x=RAIL_X, carriage_plate_stowed=CARR_PLATE, ram=RAM, gun_axis=GUN_AXIS, gun_drop=GUN_DROP,
                    fan=dict(centres=FAN_C, opening_r=FAN_RH, lip=FAN_LIP, back_z=FAN_ZBACK, motor=FAN_MOTOR, hub=FAN_HUB,
                             blades=FAN_NB, blade=FAN_BLADE, blade_z=FAN_BLADE_Z, grille_z=FAN_GRILLE_Z),
                    anim_first_vertex=ANIM0, anim_vertices=len(ANIMV), group_vertices={GRP_NAMES[g]: c for g, c in sorted(GRP_COUNT.items())},
                    pivots={GRP_NAMES[g]: PIVOT[g] for g in GRP_NAMES}, clearance_checks=CLEARANCE_CHECKS),
            inputs={f.name: hashlib.sha256(f.read_bytes()).hexdigest() for f in HERE.glob('*.bin')},
            header_sha256=hashlib.sha256(h.encode()).hexdigest())
(HERE / 'geometry.json').write_text(json.dumps(meta, indent=1) + '\n')
# preview dump for offline renders
import pickle
pickle.dump(dict(v93=v93, v93info=V93INFO, anim0=ANIM0, pivot=PIVOT, grp_names=GRP_NAMES, origin=ORIGIN, add85=add85, add93=add93, add93_unshaded=UNSHADED93, masked=masked, tiles=tiles), open(os.environ.get('CP9_GEO_PKL', '/tmp/cv9_geo.pkl'), 'wb'))
print(json.dumps({k: meta[k] for k in ('room85_removed_triangles', 'room85_added_triangles', 'room93_triangles', 'room85_vtx', 'room93_vtx', 'room85_dl_bytes', 'room93_dl_bytes', 'cloned_from_85', 'room93_aabb', 'stan_tiles', 'stan_internal_links', 'stan_bridges')}, indent=1))
