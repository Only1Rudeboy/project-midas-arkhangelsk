"""Arkhangelsk v0.2 generator (variant N, shared door): the new rooms (shaft 1, the F70
opening panel, the trimmed Runway rock + rock cap), the masks on stock display lists (terrain under the platform, vent
cap, Runway rock inside the Facility hall) with the stock triangles' remains re-emitted, dropped tiles / portals, the new tiles / stan edits / portals, and the combined stan's FNV.
Writes build/arkgen.json and port/src/port_ark_geo.h. Stock data is read from the ROM (surbunk/sbrom) - no ROM bytes
are written into the build (only the new geometry; render states are stock snapshots, as SurBunk / Bunker 3)."""
import sys, json, math, hashlib, collections, os
from pathlib import Path
import numpy as np
HERE = Path(__file__).resolve().parent; ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent / 'surbunk')); sys.path.insert(0, str(HERE.parent / 'bunker3'))
import sbrom, bgroom as B, kit as K, stanbuild as SBld
import arkgeo as A
rnd = A.rnd
LVN = {'D': 'dam', 'F': 'ark', 'R': 'run'}
BGF = {'D': 'bg_dam_all_p.bin', 'F': 'bg_ark_all_p.bin', 'R': 'bg_run_all_p.bin'}
STF = {'D': 'Tbg_dam_all_p_stanZ.bin', 'F': 'Tbg_ark_all_p_stanZ.bin', 'R': 'Tbg_run_all_p_stanZ.bin'}
SRC = {'D': 1, 'F': 2, 'R': 3, 'G': 4}
def T(lv, p):
    return tuple(float(c) for c in p) if lv == 'D' else (A.TF(p) if lv == 'F' else A.TR(p))
def Ti(lv, p): return tuple(rnd(c) for c in T(lv, p))
def croom(lv, r): return r if lv == 'D' else (A.froom(r) if lv == 'F' else A.rroom(r))
_dec = {}
def dec(lv, r):
    if (lv, r) not in _dec: B.use(LVN[lv]); _dec[(lv, r)] = B.decode(r); B.use('sevb')
    return _dec[(lv, r)]
def stock_tris(lv, r, ln='pri'): return dec(lv, r)['lists'][ln]['tris']
# ---------------------------------------------------------------- materials from stock triangles
def material(lv, r, tex):
    ts = [t for ln in dec(lv, r)['lists'] for t in dec(lv, r)['lists'][ln]['tris'] if t['tex'] == tex]
    assert ts, (lv, r, tex)
    st = collections.Counter(K.compress(t['st']) for t in ts).most_common(1)[0][0]
    cols = sorted(tuple(v[5:9]) for t in ts for v in t['v'])
    col = cols[len(cols) // 2]
    d = []
    for t in ts:          # texels per host unit along the triangle's edges
        for i in range(3):
            a, b = t['v'][i], t['v'][(i + 1) % 3]
            l3 = math.dist(T(lv, a[:3]), T(lv, b[:3])); l2 = math.hypot(a[3] - b[3], a[4] - b[4]) / 32.0
            if l3 > 1: d.append(l2 / l3)
    d.sort()
    return dict(st=st, col=col[:3], dens=d[len(d) // 2] if d else 1.0, tex=tex)
# ---------------------------------------------------------------- rooms
class Room:
    def __init__(self, rid, name): self.id, self.name, self.mesh, self.fixed_org = rid, name, K.Mesh(), None
    def quad(self, P, M, front):
        P = [np.asarray(p, float) for p in P]
        u = P[1] - P[0]; u /= np.linalg.norm(u)
        n = np.cross(P[1] - P[0], P[3] - P[0]); v = np.cross(n, u); v /= np.linalg.norm(v)
        o = P[0]; d = M['dens']
        n0 = len(self.mesh.t); uvf = lambda p: (float(np.dot(p - o, u)) * d, -float(np.dot(p - o, v)) * d)
        nu = max(1, int(math.ceil(np.linalg.norm(P[1] - P[0]) * d / 300.0))); nv = max(1, int(math.ceil(np.linalg.norm(P[3] - P[0]) * d / 300.0)))
        at = lambda a, b: P[0] + (P[1] - P[0]) * a + (P[3] - P[0]) * b + (P[2] - P[1] - P[3] + P[0]) * a * b
        for i in range(nu):         # cells of <= 300 texels: s / t stay inside s10.5 after the emitter's 256-texel shift
            for j in range(nv):
                a0, a1, b0, b1 = i / nu, (i + 1) / nu, j / nv, (j + 1) / nv
                self.mesh.quad(at(a0, b0), at(a1, b0), at(a1, b1), at(a0, b1), M['st'], np.asarray(front, float), uvf)
        for t in self.mesh.t[n0:]: t['v'] = [list(v_[:5]) + [*M['col'], 255] for v_ in t['v']]
    def rect_y(self, x0, x1, z0, z1, y, M, up):   # horizontal rect, visible from above (up) / below
        self.quad([(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)], M, (0, 1 if up else -1, 0))
    def wall_x(self, x, z0, z1, y0, y1, M, face):  # plane x = const, visible from +x (face 1) / -x (-1)
        self.quad([(x, y0, z0), (x, y0, z1), (x, y1, z1), (x, y1, z0)], M, (face, 0, 0))
    def wall_z(self, z, x0, x1, y0, y1, M, face):
        self.quad([(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], M, (0, 0, face))
    def raw(self, st, V):                           # V: [x,y,z,s,t,r,g,b,a] (s,t texels), stock winding kept
        self.mesh.t.append(dict(st=st, v=[list(map(float, v)) for v in V]))
    def bbox(self):
        V = np.array([v[:3] for t in self.mesh.t for v in t['v']]); return V.min(0), V.max(0)
    def origin(self):
        if self.fixed_org is not None: return self.fixed_org
        lo, hi = self.bbox(); return tuple(float(rnd(c)) for c in (lo + hi) / 2)
def ring(x0, x1, z0, z1, hx0, hx1, hz0, hz1):
    """rect minus an inner rect -> 4 rects (x0,x1,z0,z1)"""
    return [(x0, x1, z0, hz0), (x0, x1, hz1, z1), (x0, hx0, hz0, hz1), (hx1, x1, hz0, hz1)]
# ---------------------------------------------------------------- stock triangle minus a rectangle (xz), attributes affine
def clip(poly, f):
    out = []
    for i in range(len(poly)):
        a, b = poly[i], poly[(i + 1) % len(poly)]; fa_, fb = f(a), f(b)
        if fa_ >= 0: out.append(a)
        if (fa_ >= 0) != (fb >= 0):
            t = fa_ / (fa_ - fb); out.append([a[k] + t * (b[k] - a[k]) for k in range(len(a))])
    return out
def minus_rect(V, x0, x1, z0, z1):
    pieces = []
    for fs in ([lambda p: x0 - p[0]], [lambda p: p[0] - x1], [lambda p: p[0] - x0, lambda p: x1 - p[0], lambda p: z0 - p[2]],
               [lambda p: p[0] - x0, lambda p: x1 - p[0], lambda p: p[2] - z1]):
        P = [list(v) for v in V]
        for f in fs:
            P = clip(P, f)
            if len(P) < 3: break
        if len(P) >= 3:
            for k in range(1, len(P) - 1):
                tri = [P[0], P[k], P[k + 1]]
                a = np.cross(np.subtract(tri[1][:3], tri[0][:3]), np.subtract(tri[2][:3], tri[0][:3]))
                if np.linalg.norm(a) > 0.5: pieces.append(tri)
    return pieces
def overlaps(V, x0, x1, z0, z1):
    xs = [v[0] for v in V]; zs = [v[2] for v in V]
    if max(xs) <= x0 or min(xs) >= x1 or max(zs) <= z0 or min(zs) >= z1: return False
    return bool(minus_rect(V, x0, x1, z0, z1) != [V] and True)
MASKS = collections.defaultdict(list)     # (lv, room, list) -> [(off, k)]
def take(lv, r, sel, dst, rect, ln='pri'):
    """mask the stock triangles chosen by sel (tri dict -> bool) and re-emit (tri - rect) into room dst (host space)"""
    n = 0
    for t in stock_tris(lv, r, ln):
        if not sel(t): continue
        MASKS[(lv, r, ln)].append((t['off'], t['k'] if t['k'] >= 0 else 4)); n += 1   # slot 4 = a G_TRI1
        V = [list(T(lv, v[:3])) + [v[3] / 32.0, v[4] / 32.0] + list(v[5:9]) for v in t['v']]
        if rect:
            for P in minus_rect(V, *rect): dst.raw(K.compress(t['st']), P)
    return n
# ================================================================ geometry
ROOMS = []; TILES = []; EDITS = []; PORTALS = []
def tile(room, pts, links, mid, name):
    # stock stan winding: negative signed x/z area (stanFindTileBelowPos's edge test rejects the other one); a
    # counter-wound tile is reversed, edge j of the reversed list = old edge (n - 2 - j) mod n
    n = len(pts); ar = sum(pts[i][0] * pts[(i + 1) % n][2] - pts[(i + 1) % n][0] * pts[i][2] for i in range(n))
    if ar > 0: pts = pts[::-1]; links = [links[(n - 2 - j) % n] for j in range(n)]
    TILES.append(dict(room=room, pts=[list(p) for p in pts], links=links, mid=mid, name=name)); return len(TILES) - 1
CX, CZ = (A.S1X0 + A.S1X1) / 2, (A.S1Z0 + A.S1Z1) / 2      # shaft 1 / plate centre (host)
# ---- v0.2.1: no platform room - the jump ends on the stock ledge of Dam room 59 (x -50..50, z -329..-242, top -6255);
# its steel plate (tex 922, x -10..10, z -294..-277) and the black recess floor under it (tex 229, y -6282) are masked,
# the Train hatch (door 371) lies where the plate was, the stock recess walls (tex 452) stay and lead into shaft 1.
# The ledge's stan tiles stay 100 % stock (the plate square = tiles 2600 / 2601 'p11040c2' / 'p11040c1').
LEDGE_ROOM = 59
nmask59 = 0
for tex in (922, 229, 452):
    nmask59 += take('D', LEDGE_ROOM, lambda t, tex=tex: t['tex'] == tex, None, None)
assert nmask59 == 12, nmask59   # plate top + recess floor + recess walls (Facility vent starts at the plate)
_st = {t['id']: t for t in __import__('sbrom').stan_tiles(STF['D'])}
PLATE_STAN_ID = 0x2b2011                                       # tile 2601 (-x / -z half of the plate square)
assert _st[PLATE_STAN_ID]['room'] == LEDGE_ROOM and sorted(_st[PLATE_STAN_ID]['pts']) == sorted([(10, -6255, -294), (-10, -6255, -294), (-10, -6255, -277)])
PLATE_NAME = 'p%d%s%s' % (PLATE_STAN_ID >> 8, chr(97 + ((PLATE_STAN_ID & 0xff) >> 3)), str(PLATE_STAN_ID & 7) if PLATE_STAN_ID & 7 else '')
hx, hz = A.HOLE_X, A.HOLE_Z
assert (rnd(CX - hx), rnd(CX + hx), rnd(CZ - hz), rnd(CZ + hz)) == (-10, 10, -294, -277), (CX, CZ)
# ---- 232 shaft 1
M_VENT = material('F', 13, 671)
S = Room(A.R_SHAFT1, 'shaft 1 (rappel)'); ROOMS.append(S)
SHAFTOPT = int(os.environ.get('GE_ARK_SHAFTOPT') or '0')
if not SHAFTOPT:
    # v0.2.5: watertight shaft. The plate opening (20 x 17) is smaller than the F13
    # well (~24.8 square). v0.2.4 ran S1-sized walls up to Y_TOP with only a 1-unit
    # steel lip, which left the ledge shell (the masked recess) open around the hole.
    # Now: hole-sized 671 sleeve sealed to the plate opening, a short closed funnel
    # out to the F13 section, then the well down to the cap. Inner and outer faces
    # so the ledge hollow and the canyon cannot be seen through the walls.
    Y_TOP = A.PT - 0.15
    Y_SLEEVE = A.PT - 4.0          # short hole-sized collar through the lip
    Y_FLARE = A.PT - 12.0          # short closed bevel to S1, then a straight well
    VENT_FLOOR = A.TF((137, 272, -1154))[1]
    Y_CRAWL = -6536.25
    X_MOUTH = -37.2
    Y_MOUTH = A.CAPY - 1.0
    M_STEEL = material('D', 59, 922)
    M_DARK = material('D', 59, 229)
    n0 = len(S.mesh.t)
    BAND = 24.8
    hx0, hx1, hz0, hz1 = CX - hx, CX + hx, CZ - hz, CZ + hz
    def box(x0, x1, z0, z1, y0, y1, M, both=True):
        for s, x in ((1, x0), (-1, x1)):
            S.wall_x(x, z0, z1, y0, y1, M, s)
            if both: S.wall_x(x, z0, z1, y0, y1, M, -s)
        for s, z in ((1, z0), (-1, z1)):
            S.wall_z(z, x0, x1, y0, y1, M, s)
            if both: S.wall_z(z, x0, x1, y0, y1, M, -s)
    def funnel(y0, r0, y1, r1, M, both=True):
        x0a,x1a,z0a,z1a = r0; x0b,x1b,z0b,z1b = r1
        # inward-facing quads first (normal toward the shaft axis)
        faces = [
            ([(x0a,y0,z0a),(x0a,y0,z1a),(x0b,y1,z1b),(x0b,y1,z0b)], (1,0,0)),   # -X wall, visible from +X
            ([(x1a,y0,z1a),(x1a,y0,z0a),(x1b,y1,z0b),(x1b,y1,z1b)], (-1,0,0)),  # +X wall, visible from -X
            ([(x1a,y0,z0a),(x0a,y0,z0a),(x0b,y1,z0b),(x1b,y1,z0b)], (0,0,1)),   # -Z wall, visible from +Z
            ([(x0a,y0,z1a),(x1a,y0,z1a),(x1b,y1,z1b),(x0b,y1,z1b)], (0,0,-1)),  # +Z wall, visible from -Z
        ]
        for P, nrm in faces:
            S.quad(P, M, nrm)
            if both:
                S.quad(list(reversed(P)), M, tuple(-c for c in nrm))
    # S1-sized Facility well, cap -> bottom of the funnel, in short bands
    yb = A.CAPY
    while yb < Y_FLARE - 0.05:
        y1 = Y_FLARE if yb + BAND >= Y_FLARE - 0.05 else yb + BAND
        box(A.S1X0, A.S1X1, A.S1Z0, A.S1Z1, yb, y1, M_VENT, True)
        yb = y1
    # closed flare: hole rectangle at Y_SLEEVE -> S1 rectangle at Y_FLARE
    funnel(Y_SLEEVE, (hx0, hx1, hz0, hz1), Y_FLARE, (A.S1X0, A.S1X1, A.S1Z0, A.S1Z1), M_VENT, True)
    # hole-sized sleeve, plate lip down to the flare mouth
    box(hx0, hx1, hz0, hz1, Y_SLEEVE, Y_TOP, M_VENT, True)
    # short steel lip flush with the moss hole (no S1-sized shelf under the plate)
    n1 = len(S.mesh.t)
    for s, x in ((1, hx0), (-1, hx1)):
        S.wall_x(x, hz0, hz1, Y_TOP, A.PT, M_STEEL, s)
        S.wall_x(x, hz0, hz1, Y_TOP, A.PT, M_STEEL, -s)
    for s, z in ((1, hz0), (-1, hz1)):
        S.wall_z(z, hx0, hx1, Y_TOP, A.PT, M_STEEL, s)
        S.wall_z(z, hx0, hx1, Y_TOP, A.PT, M_STEEL, -s)
    for tri in S.mesh.t[n1:]:
        tri['v'] = [list(v[:5]) + [200, 195, 185, 255] for v in tri['v']]
    print('shaft 1: watertight hole sleeve + short bevel + F13 well, %d tris, y %.1f .. %.1f' % (len(S.mesh.t), A.CAPY, A.PT))
    # The stock F13 well is a closed 671 tube down to a 25-unit crawl opening at
    # the floor (west wall solid from the cap to y -6536). Looking down that
    # reads as a grey 672 floor-box, not an open vent. Open the west wall and
    # raise the first bay so the Facility duct is obvious from above; Bond still
    # lands on the stock well floor and crawls west.
    def f13_pts(t_):
        return [A.TF(v[:3]) for v in t_['v']]
    def is_west_well_wall(t_):
        if t_['tex'] != 671: return False
        P = f13_pts(t_); xs, ys, zs = [p[0] for p in P], [p[1] for p in P], [p[2] for p in P]
        if abs(min(xs) - A.S1X0) > 1.6 or abs(max(xs) - A.S1X0) > 1.6: return False
        if min(zs) < A.S1Z0 - 2 or max(zs) > A.S1Z1 + 2: return False
        return max(ys) > Y_CRAWL + 0.4 and min(ys) < A.CAPY + 1.0
    def is_mouth_ceil(t_):
        if t_['tex'] != 672: return False
        P = f13_pts(t_); xs, ys, zs = [p[0] for p in P], [p[1] for p in P], [p[2] for p in P]
        if abs(min(ys) - Y_CRAWL) > 2 or abs(max(ys) - Y_CRAWL) > 2: return False
        return max(xs) > A.S1X0 - 2 and min(xs) < X_MOUTH + 2 and min(zs) > A.S1Z0 - 2 and max(zs) < A.S1Z1 + 2
    nwest = take('F', 13, is_west_well_wall, None, None)
    nceil = take('F', 13, is_mouth_ceil, None, None)
    n2 = len(S.mesh.t)
    # tall mouth (in shaft 1, so it draws with the well from the ledge): ceiling,
    # side walls down to the stock crawl, bulkhead onto the 25-unit duct.
    M_MOUTH = M_VENT
    S.rect_y(X_MOUTH, A.S1X0, A.S1Z0, A.S1Z1, Y_MOUTH, M_MOUTH, False)
    S.wall_z(A.S1Z0, X_MOUTH, A.S1X0, VENT_FLOOR, Y_MOUTH, M_MOUTH, 1)
    S.wall_z(A.S1Z1, X_MOUTH, A.S1X0, VENT_FLOOR, Y_MOUTH, M_MOUTH, -1)
    S.wall_x(X_MOUTH, A.S1Z0, A.S1Z1, Y_CRAWL, Y_MOUTH, M_MOUTH, 1)
    print('F13 vent mouth: masked west %d + ceil %d, added %d tris, opening y %.1f .. %.1f' % (nwest, nceil, len(S.mesh.t) - n2, VENT_FLOOR, Y_MOUTH))
    # Depth cue: bright just under the plate, falling off to a dark well so a look
    # down the hole shows a small, darker floor several metres below.
    # The short steel lip (y >= Y_TOP) stays as already painted.
    span = Y_TOP - VENT_FLOOR
    n_col = 0
    for tri in S.mesh.t[n0:]:
        ys = [v[1] for v in tri['v']]
        if min(ys) >= Y_TOP - 0.05:
            continue
        vs = []
        for v in tri['v']:
            t = 0.0 if span <= 0 else max(0.0, min(1.0, (v[1] - VENT_FLOOR) / span))
            t = t ** 1.55
            r = int(22 + t * 148); g = int(24 + t * 144); b = int(30 + t * 134)
            vs.append(list(v[:5]) + [r, g, b, 255])
        tri['v'] = vs
        n_col += 1
    print('shaft 1: depth colours on %d tris, luma %.0f at plate to %.0f at vent floor' % (n_col, 22+148, 22))
    # Keep the room origin at the well centre (not pulled west/down by the mouth).
    # Mid-fall camera is ~y -6330; a cap-centred origin left that view empty (sky).
    S.fixed_org = (0.0, float(rnd((Y_FLARE + A.CAPY) * 0.5)), float(rnd((A.S1Z0 + A.S1Z1) * 0.5)))
else:
    # In-game design options (not the final shaft). Walls go ledge recess -> vent floor,
    # stock textures only, tiled, plus industrial details and a Dam-sky cap so the
    # plate hole is not a grey Facility-clear square.
    import shaft_opts as SO
    SO.build(S, SHAFTOPT, locals())
take('F', 13, lambda t: t['off'] == 640 and t['k'] in (2, 3), S, None)
T_S1 = tile(A.R_SHAFT1, [(rnd(CX - 3), rnd(A.CAPY + 2), rnd(CZ - 3)), (rnd(CX + 3), rnd(A.CAPY + 2), rnd(CZ - 3)), (rnd(CX), rnd(A.CAPY + 2), rnd(CZ + 3))], [None] * 3, ('F', 2325), 'shaft 1 (ride only)')
# ---- 233 F70 cap: Facility room 70 (the wall niche behind room 66's south wall) is dropped - it would cut the Runway
# hut; its opening in 66 (portal 97: x 8141..8301, y -497..-272, z -6234) gets a wall panel in 66's own wall material
DROPS = set()                                  # (lv, stock tile index) left out of the combined stan
PORTAL_REMAP = [('F', 96, 69, None), ('F', 97, 70, A.R_F70CAP)]   # Facility portal 66|69 -> 66|Runway 4 (the shared door), 70|66 -> panel|66
wall_tex = collections.Counter(t['tex'] for t in stock_tris('F', 66) if all(abs(v[2] + 6234) < 2 for v in t['v'])).most_common(1)[0][0]
M_F66W = material('F', 66, wall_tex)
# v0.2 (Rudi): the conveyor belt runs on. F70 is the belt tunnel behind 66's south wall; Runway room 2 (the hut's
# belt room) holds the same belt coming out of its back wall (z -812, inner opening z -817.2). In the variant-N transform
# both tunnels have the same cross-section and floor height but sit BELT_DX apart in x (Facility belt centre x 1565.7,
# Runway 1577.6; heights -7910.9 / -7912.2). Room 233 is F70's own triangles (stock textures) re-shaped into a short
# loft: at the hall wall exactly the stock Facility section, at z -817.2 exactly the Runway section, linear in between
# (an ~8 deg jog over 83 units); F70's black end cap (z -830) is left out - the tunnel opens into Runway room 2.
C = Room(A.R_F70CAP, 'F70 belt tunnel (loft to Runway room 2)'); ROOMS.append(C)
SH_Y, SH_Z = 1210.0, -535.5                      # v0.2.1 shift of Facility + Runway vs v0.2 (belt keys below are v0.2 host)
assert abs(A.TF((0, 0, 0))[1] - (-7823.902 + SH_Y)) < 1e-3 and abs(A.TF((0, 0, 0))[2] - (250 + 0.193654 * 1154 - 535.5)) < 1e-2
F70_Z0, F70_Z1, R2_Z = -733.762 + SH_Z, -830.0 + SH_Z, -817.2 + SH_Z
FKX = [1550.2, 1553.3, 1578.1, 1581.2]; RKX = [1561.9, 1564.5, 1590.6, 1593.2]          # tunnel wall, rail, rail, wall
FKY = [v + SH_Y for v in (-7920.1, -7910.9, -7907.8, -7876.6)]; RKY = [v + SH_Y for v in (-7920.0, -7912.2, -7909.6, -7878.3)]  # floor, belt, rail top, roof
BELT_DX = (sum(RKX) - sum(FKX)) / 4
def plmap(v, A_, B_, t):   # piecewise-linear map of v from keys A_ to keys lerp(A_, B_, t)
    K_ = [a + (b - a) * t for a, b in zip(A_, B_)]
    if v <= A_[0]: return K_[0] + (v - A_[0])
    for i in range(len(A_) - 1):
        if v <= A_[i + 1] + 1e-6: return K_[i] + (K_[i + 1] - K_[i]) * (v - A_[i]) / (A_[i + 1] - A_[i])
    return K_[-1] + (v - A_[-1])
def loft(p):
    t = min(1.0, max(0.0, (F70_Z0 - p[2]) / (F70_Z0 - F70_Z1)))
    return [plmap(p[0], FKX, RKX, t), plmap(p[1], FKY, RKY, t), F70_Z0 + (R2_Z - F70_Z0) * t]
# two ceiling lamps along the loft; vertex colours fall off from them (stock textures stay visible)
LIGHTS = []
for _t in (0.32, 0.68):
    _x = (FKX[0] + FKX[3]) * 0.5 * (1 - _t) + (RKX[0] + RKX[3]) * 0.5 * _t
    _y = FKY[3] * (1 - _t) + RKY[3] * _t - 3.5
    _z = F70_Z0 + (R2_Z - F70_Z0) * _t
    LIGHTS.append((_x, _y, _z))
R_LAMP = 42.0
def shade_vert(q):
    r0, g0, b0 = max(q[5], 88.0), max(q[6], 82.0), max(q[7], 78.0)
    att = 0.0
    for Lx, Ly, Lz in LIGHTS:
        d = math.dist(q[:3], (Lx, Ly, Lz))
        if d < R_LAMP:
            u = 1.0 - d / R_LAMP
            att += u * u
    att = min(1.0, att)
    q[5] = float(min(255, int(r0 * (0.88 + 0.12 * att) + att * 85)))
    q[6] = float(min(255, int(g0 * (0.82 + 0.08 * att) + att * 16)))
    q[7] = float(min(255, int(b0 * (0.80 + 0.06 * att) + att * 10)))
def split_z(V, n=8):
    z0, z1 = min(v[2] for v in V), max(v[2] for v in V)
    if z1 - z0 < 14: return [V]
    out = []
    for i in range(n):
        a = z0 + (z1 - z0) * i / n
        b = z0 + (z1 - z0) * (i + 1) / n
        P = [list(v) for v in V]
        P = clip(P, lambda p, a=a: p[2] - a)
        P = clip(P, lambda p, b=b: b - p[2])
        if len(P) >= 3:
            for k in range(1, len(P) - 1):
                tri = [P[0], P[k], P[k + 1]]
                ar = np.linalg.norm(np.cross(np.subtract(tri[1][:3], tri[0][:3]), np.subtract(tri[2][:3], tri[0][:3])))
                if ar > 0.4: out.append(tri)
    return out or [V]
NLOFT = 0
for ln in dec('F', 70)['lists']:
    for t_ in dec('F', 70)['lists'][ln]['tris']:
        V = [list(T('F', v[:3])) + [v[3] / 32.0, v[4] / 32.0] + list(v[5:9]) for v in t_['v']]
        if all(abs(v[2] - F70_Z1) < 0.5 for v in V): continue              # the untextured black end cap
        P0 = [loft(v[:3]) + v[3:] for v in V]
        for P in split_z(P0):
            for q in P: shade_vert(q)
            C.raw(K.compress(t_['st']), P); NLOFT += 1
# stock Facility ceiling-lamp panels (tex 160) as two small fixtures on the tunnel roof
M_LAMP = material('F', 12, 160)
M_HOUSE = material('F', 70, 308)
n_lamp = 0
def paint(n0, rgb):
    for t in C.mesh.t[n0:]:
        t['v'] = [list(v[:5]) + [rgb[0], rgb[1], rgb[2], 255] for v in t['v']]
for Lx, Ly, Lz in LIGHTS:
    y_roof = Ly + 3.5
    y_bot = y_roof - 2.4
    w, d = 5.0, 3.4
    n0 = len(C.mesh.t)
    # metal housing: sides + top lip, so it reads as a hanging fixture
    C.wall_x(Lx - w, Lz - d, Lz + d, y_bot, y_roof, M_HOUSE, 1)
    C.wall_x(Lx + w, Lz - d, Lz + d, y_bot, y_roof, M_HOUSE, -1)
    C.wall_z(Lz - d, Lx - w, Lx + w, y_bot, y_roof, M_HOUSE, 1)
    C.wall_z(Lz + d, Lx - w, Lx + w, y_bot, y_roof, M_HOUSE, -1)
    paint(n0, (110, 100, 95))
    n0 = len(C.mesh.t)
    C.rect_y(Lx - w, Lx + w, Lz - d, Lz + d, y_bot, M_LAMP, False)
    # UV: one texture tile on the panel so the stock lamp face is readable
    for t in C.mesh.t[n0:]:
        vs = t['v']
        xs = [v[0] for v in vs]; zs = [v[2] for v in vs]
        x0, x1, z0, z1 = min(xs), max(xs), min(zs), max(zs)
        t['v'] = [[v[0], v[1], v[2], 64.0 * (v[0]-x0) / max(x1-x0, 0.01), 64.0 * (v[2]-z0) / max(z1-z0, 0.01), 255, 240, 220, 255] for v in vs]
    n_lamp += 1
print('F70 loft: %d tris, %d lamps, belt offset dx %.2f (Facility -> Runway), belt height dy %.2f' % (NLOFT, n_lamp, BELT_DX, RKY[1] - FKY[1]))
# ---- the shared door: Facility doors 57 / 58 (portal 66|69 opening) == Runway room 4's back-wall hole
DHW, DH = A.F_DOOR_HW, A.F_DOOR_H
d0 = (rnd(A.DX - DHW), rnd(A.DY), rnd(A.DZ)); d1 = (rnd(A.DX + DHW), rnd(A.DY + DH), rnd(A.DZ))
VFIX = [(A.rroom(4), (x, y, -446), (xh, yh, d0[2])) for x, xh in ((674, d0[0]), (692, d1[0])) for y, yh in ((-41, d0[1]), (-22, d1[1]))]
# ---- 234 rock: Runway rock ring (R5 upper, R6, R7 lower) triangles reaching into the Facility hall (rooms 64-68 boxes)
# are masked; their parts outside the boxes are re-emitted here, plus a rock cap on the boxes' faces where rock was cut
BOX_ROOMS = (64, 65, 66, 67, 68)
def fbox(r):
    V = np.array([T('F', v[:3]) for ln in dec('F', r)['lists'] for t in dec('F', r)['lists'][ln]['tris'] for v in t['v']])
    return V.min(0), V.max(0)
BOXES = [fbox(r) for r in BOX_ROOMS]
def inbox(p, bx, e=0.0): return all(bx[0][i] + e < p[i] < bx[1][i] - e for i in range(3))
def minus_box(V, bx):
    lo, hi = bx; out = []
    seqs = [[lambda p: lo[0] - p[0]], [lambda p: p[0] - hi[0]],
            [lambda p: p[0] - lo[0], lambda p: hi[0] - p[0], lambda p: lo[1] - p[1]],
            [lambda p: p[0] - lo[0], lambda p: hi[0] - p[0], lambda p: p[1] - hi[1]],
            [lambda p: p[0] - lo[0], lambda p: hi[0] - p[0], lambda p: p[1] - lo[1], lambda p: hi[1] - p[1], lambda p: lo[2] - p[2]],
            [lambda p: p[0] - lo[0], lambda p: hi[0] - p[0], lambda p: p[1] - lo[1], lambda p: hi[1] - p[1], lambda p: p[2] - hi[2]]]
    for fs in seqs:
        P = [list(v) for v in V]
        for f in fs:
            P = clip(P, f)
            if len(P) < 3: break
        if len(P) >= 3:
            for k in range(1, len(P) - 1):
                tri = [P[0], P[k], P[k + 1]]
                if np.linalg.norm(np.cross(np.subtract(tri[1][:3], tri[0][:3]), np.subtract(tri[2][:3], tri[0][:3]))) > 0.05: out.append(tri)
    return out
def tri_hits_box(V, bx):
    P = [list(v) for v in V]
    for i in range(3):
        P = clip(P, lambda p, i=i: p[i] - bx[0][i] - 0.5)
        if len(P) < 3: return False
        P = clip(P, lambda p, i=i: bx[1][i] - 0.5 - p[i])
        if len(P) < 3: return False
    return True
K_ = Room(A.R_ROCK, 'Runway rock trimmed at the Facility hall + cap'); ROOMS.append(K_)
ROCK_ROOMS = (5, 6, 7)
TRIM = collections.Counter(); TRIM_OF = {}
for r in ROCK_ROOMS:
    for ln in ('pri', 'sec'):
        if ln not in dec('R', r)['lists']: continue
        tl = stock_tris('R', r, ln); TRIM_OF[(r, ln)] = len(tl)
        for t in tl:
            V = [list(T('R', v[:3])) + [v[3] / 32.0, v[4] / 32.0] + list(v[5:9]) for v in t['v']]
            if not any(tri_hits_box(V, bx) for bx in BOXES): continue
            MASKS[('R', r, ln)].append((t['off'], t['k'] if t['k'] >= 0 else 4)); TRIM[(r, ln)] += 1
            pieces = [V]
            for bx in BOXES:
                pieces = [q for p in pieces for q in minus_box(p, bx)]
            for P_ in pieces: K_.raw(K.compress(t['st']), P_)
# rock cap: box-face cells (8 auth) near a cut (<= 48 auth from a removed piece) that lie INSIDE the rock, i.e. behind
# the nearest rock-sheet triangle (stock BG winding: the computed normal points away from the viewer = into the rock)
REMOVED = []; ROCKT = []
for r in ROCK_ROOMS:
    for ln in dec('R', r)['lists']:
        for t in dec('R', r)['lists'][ln]['tris']:
            V = np.array([T('R', v[:3]) for v in t['v']]); n = np.cross(V[1] - V[0], V[2] - V[0])
            if np.linalg.norm(n) < 1e-6: continue
            ROCKT.append((V, n / np.linalg.norm(n)))
            for bx in BOXES:
                Pp = [list(v) for v in V]
                for i in range(3):
                    Pp = clip(Pp, lambda p, i=i: p[i] - bx[0][i]); Pp = clip(Pp, lambda p, i=i: bx[1][i] - p[i]) if len(Pp) >= 3 else Pp
                    if len(Pp) < 3: break
                if len(Pp) >= 3: REMOVED.append(np.array(Pp))
REMPTS = np.concatenate([np.array([p.mean(0)] + [q for q in p] + [(p[i] + p[(i + 1) % len(p)]) / 2 for i in range(len(p))]) for p in REMOVED]) if REMOVED else np.zeros((0, 3))
RT_LO = np.array([V.min(0) for V, n in ROCKT]); RT_HI = np.array([V.max(0) for V, n in ROCKT])
def closest_on_tri(p, a, b, c):
    ab, ac, ap = b - a, c - a, p - a; d1, d2 = ab @ ap, ac @ ap
    if d1 <= 0 and d2 <= 0: return a
    bp = p - b; d3, d4 = ab @ bp, ac @ bp
    if d3 >= 0 and d4 <= d3: return b
    vc = d1 * d4 - d3 * d2
    if vc <= 0 and d1 >= 0 and d3 <= 0: return a + ab * (d1 / (d1 - d3))
    cp = p - c; d5, d6 = ab @ cp, ac @ cp
    if d6 >= 0 and d5 <= d6: return c
    vb = d5 * d2 - d1 * d6
    if vb <= 0 and d2 >= 0 and d6 <= 0: return a + ac * (d2 / (d2 - d6))
    va = d3 * d6 - d5 * d4
    if va <= 0 and (d4 - d3) >= 0 and (d5 - d6) >= 0: return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)))
    den = 1.0 / (va + vb + vc); return a + ab * (vb * den) + ac * (vc * den)
def in_rock(p, rad=120.0):
    p = np.asarray(p, float); m = np.all((RT_LO - rad <= p) & (p <= RT_HI + rad), axis=1)
    best, sgn = 1e18, False
    for k in np.nonzero(m)[0]:
        V, n = ROCKT[k]; q = closest_on_tri(p, *V); d = float(np.sum((p - q) ** 2))
        if d < best - 1e-6: best, sgn = d, float((p - q) @ n) > 0
    return sgn and best < 1e17
rock_tex = collections.Counter(t['tex'] for t in stock_tris('R', 5)).most_common(1)[0][0]
M_ROCK = material('R', 5, rock_tex)
NCAP = 0; NCAPQ = 0
for bi, (lo, hi) in enumerate(BOXES):
    faces = [(0, lo[0], -1), (0, hi[0], 1), (1, hi[1], 1), (2, lo[2], -1), (2, hi[2], 1)]     # no bottom faces
    for ax, c, sg in faces:
        u_ax, v_ax = [a_ for a_ in range(3) if a_ != ax]
        nu = max(1, int(round((hi[u_ax] - lo[u_ax]) / 8.0))); nv = max(1, int(round((hi[v_ax] - lo[v_ax]) / 8.0)))
        U = lambda i: lo[u_ax] + (hi[u_ax] - lo[u_ax]) * i / nu; Vv = lambda j: lo[v_ax] + (hi[v_ax] - lo[v_ax]) * j / nv
        on = set()
        for i in range(nu):
            for j in range(nv):
                cen = [0.0, 0.0, 0.0]; cen[ax] = c; cen[u_ax] = (U(i) + U(i + 1)) / 2; cen[v_ax] = (Vv(j) + Vv(j + 1)) / 2
                if not len(REMPTS) or np.min(np.sum((REMPTS - np.array(cen)) ** 2, axis=1)) > 48.0 ** 2: continue
                if any(inbox(cen, bx, 0.5) for k2, bx in enumerate(BOXES) if k2 != bi): continue   # inside the next box
                if abs(cen[2] - A.DZ) < 1.0 and cen[1] < A.DY + 120: continue     # the shared door wall
                out_p = list(cen); out_p[ax] += sg * 0.5
                if in_rock(out_p): on.add((i, j))
        NCAP += len(on)
        def pt(uu, vv):
            p = [0.0, 0.0, 0.0]; p[ax] = c; p[u_ax] = uu; p[v_ax] = vv; return p
        nrm = [0, 0, 0]; nrm[ax] = sg
        while on:                       # greedy rectangles
            i0, j0 = min(on); i1 = i0
            while (i1 + 1, j0) in on: i1 += 1
            j1 = j0
            while all((i, j1 + 1) in on for i in range(i0, i1 + 1)): j1 += 1
            for i in range(i0, i1 + 1):
                for j in range(j0, j1 + 1): on.discard((i, j))
            K_.quad([pt(U(i0), Vv(j0)), pt(U(i1 + 1), Vv(j0)), pt(U(i1 + 1), Vv(j1 + 1)), pt(U(i0), Vv(j1 + 1))], M_ROCK, nrm); NCAPQ += 1
# ---- portals
# horizontal portal (a above, b below), wound so that the portal walk passes it from both rooms
# (v0.2 had the other winding: passable only from below, so the shaft was never drawn from above)
def hrect(x0, x1, z0, z1, y): return [(x0, y, z0), (x0, y, z1), (x1, y, z1), (x1, y, z0)]
PORTALS.append(dict(a=A.R_F70CAP, b=A.rroom(2), pts=[(RKX[3], RKY[0], R2_Z), (RKX[0], RKY[0], R2_Z), (RKX[0], RKY[3], R2_Z), (RKX[3], RKY[3], R2_Z)], what='belt: F70 tunnel | Runway 2'))
PORTALS.append(dict(a=LEDGE_ROOM, b=A.R_SHAFT1, pts=hrect(CX - hx, CX + hx, CZ - hz, CZ + hz, (A.PT - 0.2) if not SHAFTOPT else A.RECESS_Y), what='plate hole | shaft 1 (Facility vent)'))
_vent_portal_y = (A.TF((137, 272, -1154))[1] + 3.0) if SHAFTOPT else A.CAPY
PORTALS.append(dict(a=A.R_SHAFT1, b=A.froom(13), pts=hrect(A.S1X0, A.S1X1, A.S1Z0, A.S1Z1, _vent_portal_y), what='vent cap' + (' (option, at vent floor)' if SHAFTOPT else '')))
NROCKP = 0
for r in ROCK_ROOMS:
    B.use('run'); pl = B.portals_of(r); B.use('sevb')
    for p in pl:
        o_ = p['rooms'][1] if p['rooms'][0] == r else p['rooms'][0]
        PORTALS.append(dict(a=A.R_ROCK, b=A.rroom(o_), pts=[T('R', q) for q in p['pts']], what='rock proxy = Runway %d|%d' % p['rooms'], trim=1)); NROCKP += 1
# ---- the shared door threshold: Runway hut tile 425 (whose back edge is the hole) -> 3 fan tiles, the middle one links
# Facility room 66's doorway tile 677 (its link to room 69 is dropped)
yT = rnd(A.DY)
P0, P1, Q0 = Ti('R', (665, -41, -446)), Ti('R', (701, -41, -446)), Ti('R', (665, -41, -472))
Pa, Pb = (d0[0], yT, d0[2]), (d1[0], yT, d0[2])
g = len(TILES)
tile(A.rroom(4), [P0, Pa, Q0], [None, ('G', g + 1), None], ('R', 425), 'door threshold W')
tile(A.rroom(4), [Pa, Pb, Q0], [('F', 677), ('G', g + 2), ('G', g)], ('R', 425), 'door threshold (shared door)')
tile(A.rroom(4), [Pb, P1, Q0], [None, ('R', 429), ('G', g + 1)], ('R', 425), 'door threshold E')
f677 = [Ti('F', (9744, -577, -6235)), Ti('F', (9487, -577, -6234))]
EDITS.append(('F', 677, 0, ('G', g + 1), (f677[0][0], f677[0][2]), (f677[1][0], f677[1][2])))
EDITS.append(('R', 429, 2, ('G', g + 2), (Q0[0], Q0[2]), (P1[0], P1[2])))
# belt tunnel crouch-through (v0.2.2): floor tiles in R_F70CAP from hall tile 574 to Runway tile 439
# 574 e2: (1578,-1269)->(1553,-1269); 439 e1: (1564,-1353)->(1591,-1353). Mutual edges are the reverse.
bH0, bH1 = (1578, -6701, -1269), (1553, -6701, -1269)          # = 574's e2 endpoints
bR0, bR1 = (1564, -6702, -1353), (1591, -6702, -1353)          # = 439's e1 endpoints
gb = len(TILES)
# one quad as two tris: hall edge <-> runway edge. Winding = negative x/z area.
# tri0 pts [bH0, bR0, bH1]: e0 bH0->bR0 (to tri1), e1 bR0->bH1, e2 bH1->bH0 (= reverse of 574 e2)
# tri1 pts [bH0, bR1, bR0]: e0 bH0->bR1, e1 bR1->bR0 (= reverse of 439 e1), e2 bR0->bH0 (to tri0)
tile(A.R_F70CAP, [bH0, bR0, bH1], [('G', gb + 1), None, ('F', 574)], ('F', 176), 'belt tunnel hall')
tile(A.R_F70CAP, [bH0, bR1, bR0], [None, ('R', 439), ('G', gb)], ('F', 176), 'belt tunnel runway')
EDITS.append(('F', 574, 2, ('G', gb), (1578, -1269), (1553, -1269)))
EDITS.append(('R', 439, 1, ('G', gb + 1), (1564, -1353), (1591, -1353)))
# ================================================================ stock data, stan assembly
stock = {lv: sbrom.stan_tiles(STF[lv]) for lv in 'DFR'}
bgs = {lv: sbrom.bg(BGF[lv]) for lv in 'DFR'}
for i, t in enumerate(stock['F']):
    if t['room'] in (69, 70): DROPS.add(('F', i))
DROPS.add(('R', 425))
NEWID = {'D': lambda i: i, 'F': lambda i: i | 0x8000, 'R': lambda i: (i + 0x4000) | 0x8000}   # id >> 8 (pq bit, number)
def assemble():
    tiles = {}
    for lv in 'DFR':
        off = {t['off']: i for i, t in enumerate(stock[lv])}
        for i, t in enumerate(stock[lv]):
            if (lv, i) in DROPS: continue
            tiles[(lv, i)] = dict(room=croom(lv, t['room']), pts=[list(Ti(lv, p)) for p in t['pts']],
                                  links=[(lv, off[l * 8 - 0x80]) if l else None for l in t['links']])
    for t in tiles.values(): t['links'] = [l if l not in DROPS else None for l in t['links']]
    for k, t in enumerate(TILES):
        tiles[('G', k)] = dict(room=t['room'], pts=[list(p) for p in t['pts']], links=[tuple(l) if l else None for l in t['links']])
    for lv, i, e, ref, a, b in EDITS:
        t = tiles[(lv, i)]; n = len(t['pts']); p, q = t['pts'][e], t['pts'][(e + 1) % n]
        assert (p[0], p[2]) == tuple(a) and (q[0], q[2]) == tuple(b), ('edit', lv, i, e, p, q, a, b)
        assert t['links'][e] is None, 'edit on a linked edge'
        t['links'][e] = tuple(ref)
    return tiles
def order(tiles):
    out = []
    for room in range(1, A.MAXROOM + 1):
        for src in 'DFRG': out += sorted([k for k in tiles if k[0] == src and tiles[k]['room'] == room], key=lambda k: k[1])
    return out
def fnv_tiles(tiles, keys):
    h = 0x811c9dc5; idx = {k: i for i, k in enumerate(keys)}
    def put(v):
        nonlocal h
        for b in (v & 0xff, (v >> 8) & 0xff): h = ((h ^ b) * 0x01000193) & 0xffffffff
    for k in keys:
        t = tiles[k]; put(t['room']); put(len(t['pts']))
        for p, l in zip(t['pts'], t['links']):
            for c in p: put(c & 0xffff)
            put(idx[l] if l is not None else 0xffff)
    return h
def fnv(b):
    h = 0x811c9dc5
    for x in b: h = ((h ^ x) * 0x01000193) & 0xffffffff
    return h
tiles = assemble(); keys = order(tiles); FNV = fnv_tiles(tiles, keys)
# checks
bad = []
for k, t in tiles.items():
    for c in (c for p in t['pts'] for c in p):
        if not -32768 <= c <= 32767: bad.append(('s16', k)); break
    for e, l in enumerate(t['links']):
        if l is None: continue
        u = tiles[l]; n = len(t['pts']); a, b = t['pts'][e], t['pts'][(e + 1) % n]
        if not any(l2 == k for l2 in u['links']): bad.append(('link not mutual', k, l))
for k, t in tiles.items():   # every tile wound like the stock ones
    n = len(t['pts']); ar = sum(t['pts'][i][0] * t['pts'][(i + 1) % n][2] - t['pts'][(i + 1) % n][0] * t['pts'][i][2] for i in range(n))
    if ar > 0: bad.append(('winding', k))
assert not bad, bad[:10]
size = sum(8 + 8 * len(tiles[k]['pts']) for k in keys)
assert (size + 0x80) // 8 <= 0xffff, 'stan too big for 16-bit links'
# DL masks: stock bytes from the ROM must equal the asset C the triangles were decoded from
MASKOUT = []
for (lv, r, ln), lst in sorted(MASKS.items()):
    rom = bgs[lv][0][r]['pri' if ln == 'pri' else 'sec']
    assert hashlib.sha256(rom).hexdigest() == dec(lv, r)['lists'][ln]['sha'], ('asset C != ROM', lv, r)
    MASKOUT.append(dict(lv=lv, room=croom(lv, r), stock=r, list=ln, len=len(rom), fnv=fnv(rom), slots=sorted(lst)))
# rooms out
out = dict(rooms=[], tiles=TILES, edits=EDITS, portals=PORTALS, masks=MASKOUT, fnv=FNV, ntiles=len(keys), stan_bytes=size)
for R in ROOMS:
    org = R.origin(); vbuf = []
    for t in R.mesh.t:
        for v in t['v']:
            for c in range(3): assert abs(v[c] - org[c]) < 32000, (R.name, 'local coord out of s16')
    dl, ntri, _ = K.emit(R.mesh.t, org, vbuf); dl += K.cmd(0xb8000000, 0)
    out['rooms'].append(dict(id=R.id, name=R.name, org=org, vtx=K.vtx_bytes(vbuf).hex(), dl=dl.hex(), ntri=ntri, nv=len(vbuf), bbox=[list(map(float, x)) for x in R.bbox()]))
(HERE / 'build').mkdir(exist_ok=True)
json.dump(out, open(HERE / 'build' / 'arkgen.json', 'w'), indent=0, default=list)
# ================================================================ header
def carr(name, b):
    s = ['static const u8 %s[%d] __attribute__((aligned(8))) = {' % (name, len(b))]
    for i in range(0, len(b), 24): s.append(','.join('0x%02x' % x for x in b[i:i + 24]) + ',')
    s.append('};'); return '\n'.join(s)
D = lambda v: '%.17g' % v
o = ['/* port_ark_geo.h - GENERATED by port/tools/arkhangelsk/arkgen.py; do not edit.',
     ' * Arkhangelsk v0.2.4 (Facility vent starts at the plate, hatch slides aside): placement, new rooms, tiles, stan edits, portals, DL masks. Stock data is read',
     ' * from the ROM at runtime (Dam = host, Facility / Runway moved in). */',
     '#ifndef PORT_ARK_GEO_H', '#define PORT_ARK_GEO_H',
     '#define ARK_FA %s' % D(A.fa), '#define ARK_FR %s' % D(A.fr),
     '#define ARK_AX %s' % D(A.AX), '#define ARK_AZ %s' % D(A.AZ), '#define ARK_FSX %s' % D(A.FSX), '#define ARK_FSZ %s' % D(A.FSZ), '#define ARK_FY %s' % D(A.FY),
     '#define ARK_DX %s' % D(A.DX), '#define ARK_DY %s' % D(A.DY), '#define ARK_DZ %s' % D(A.DZ), '#define ARK_ROX %s' % D(A.R_O[0]), '#define ARK_ROY %s' % D(A.R_O[1]), '#define ARK_ROZ %s' % D(A.R_O[2]),
     '#define ARK_D_ROOMS %d' % A.D_ROOMS, '#define ARK_F_ROOMS %d' % A.F_ROOMS, '#define ARK_R_ROOMS %d' % A.R_ROOMS,
     '#define ARK_F_BASE %d' % A.F_BASE, '#define ARK_R_BASE %d' % A.R_BASE, '#define ARK_MAXROOM %d' % A.MAXROOM,
     '#define ARK_R_GEN0 %d' % A.R_GEN0, '#define ARK_LEDGE_ROOM %d' % LEDGE_ROOM, '#define ARK_R_SHAFT1 %d' % A.R_SHAFT1, '#define ARK_R_F70CAP %d' % A.R_F70CAP, '#define ARK_R_ROCK %d' % A.R_ROCK,
     '#define ARK_D_PORTALS %d' % len(bgs['D'][1]), '#define ARK_F_PORTALS %d' % len(bgs['F'][1]), '#define ARK_R_PORTALS %d' % len(bgs['R'][1]),
     '#define ARK_D_TILES %d' % len(stock['D']), '#define ARK_F_TILES %d' % len(stock['F']), '#define ARK_R_TILES %d' % len(stock['R']),
     '#define ARK_STAN_TILES %d' % len(keys), '#define ARK_STAN_FNV 0x%08xu' % FNV,
     '/* key points (host authored) */',
     '#define ARK_PT (%.1ff)' % A.PT, '#define ARK_HOLE_X (%.2ff)' % A.HOLE_X, '#define ARK_HOLE_Z (%.2ff)' % A.HOLE_Z, '#define ARK_TRA_S %s' % D(A.TRA_S), '#define ARK_TRA_CX (%.1f)' % A.TRA_C[0], '#define ARK_TRA_CY (%.1f)' % A.TRA_C[1], '#define ARK_TRA_CZ (%.1f)' % A.TRA_C[2], '#define ARK_V02_DZ (%.1ff)' % SH_Z, '#define ARK_V02_DY (%.1ff)' % SH_Y, '#define ARK_PLAT_X (%.3ff)' % CX, '#define ARK_PLAT_Z (%.3ff)' % CZ, '#define ARK_RECESS_Y (%.1ff)' % A.RECESS_Y, '#define ARK_HATCH_LIFT (%.2ff)' % A.HATCH_LIFT, '#define ARK_LAND_X (%.1ff)' % A.LAND[0], '#define ARK_LAND_Z (%.1ff)' % A.LAND[1], '#define ARK_LEDGE_X0 (%.1ff)' % A.LEDGE[0], '#define ARK_LEDGE_X1 (%.1ff)' % A.LEDGE[1], '#define ARK_LEDGE_Z0 (%.1ff)' % A.LEDGE[2], '#define ARK_LEDGE_Z1 (%.1ff)' % A.LEDGE[3],
     '#define ARK_CAPY (%.2ff)' % A.CAPY, '#define ARK_DOOR_X0 (%d)' % d0[0], '#define ARK_DOOR_X1 (%d)' % d1[0], '#define ARK_DOOR_Y0 (%d)' % d0[1], '#define ARK_DOOR_Y1 (%d)' % d1[1], '#define ARK_DOOR_Z (%d)' % d0[2],
     '#define ARK_VENT_FLOOR (%.2ff)' % A.TF((137, 272, -1154))[1],
     '#define ARK_PLATE_STAN "%s"' % PLATE_NAME, '#define ARK_T_S1 %d' % T_S1, '#define ARK_T_DOOR %d' % (g + 1)]
o.append('typedef struct { const u8 *vtx; u32 vtxBytes; const u8 *dl; u32 dlBytes; f32 org[3]; u8 room; const char *name; } ArkRoom;')
for r in out['rooms']:
    o.append(carr('kArkVtx_%d' % r['id'], bytes.fromhex(r['vtx']))); o.append(carr('kArkDl_%d' % r['id'], bytes.fromhex(r['dl'])))
o.append('#define ARK_NGROOMS %d' % len(out['rooms']))
o.append('static const ArkRoom kArkRooms[ARK_NGROOMS] = {')
for r in out['rooms']:
    o.append('  {kArkVtx_%d,%d,kArkDl_%d,%d,{%.1ff,%.1ff,%.1ff},%d,"%s"},' % (r['id'], len(r['vtx']) // 2, r['id'], len(r['dl']) // 2, *r['org'], r['id'], r['name']))
o.append('};')
o.append('typedef struct { u8 r1, r2, trim; f32 p[4][3]; } ArkPortal;   /* trim: rock proxy portal (off with GE_ARK_NOTRIM) */')
o.append('#define ARK_NPORTALS %d' % len(PORTALS))
o.append('static const ArkPortal kArkPortals[ARK_NPORTALS] = {')
for p in PORTALS: o.append('  {%d,%d,%d,{%s}},   /* %s */' % (p['a'], p['b'], p.get('trim', 0), ','.join('{%.1ff,%.1ff,%.1ff}' % tuple(q) for q in p['pts']), p['what']))
o.append('};')
dr = sorted(DROPS)
o.append('#define ARK_NDROPS %d' % len(dr))
o.append('static const struct { u8 lv; u16 idx; } kArkDrops[ARK_NDROPS] = {%s};   /* stock stan tiles left out (Facility 69 / 70, Runway hut tile 425; belt tunnel G tiles) */' % ','.join('{%d,%d}' % (SRC[l], i) for l, i in dr))
o.append('#define ARK_NPREMAP %d' % len(PORTAL_REMAP))
o.append('static const struct { u8 lv; u16 idx; u8 from, to; } kArkPortalRemap[ARK_NPREMAP] = {%s};   /* stock portals re-connected (stock room -> combined room) */' % ','.join('{%d,%d,%d,%d}' % (SRC[l], i, f, t if t else A.rroom(4)) for l, i, f, t in PORTAL_REMAP))
o.append('#define ARK_NVFIX %d' % len(VFIX))
o.append('static const struct { u8 room; s16 src[3]; s16 host[3]; } kArkVtxFix[ARK_NVFIX] = {%s};   /* Runway room 4 back wall: hut door hole -> Facility doorway size */' % ','.join('{%d,{%d,%d,%d},{%d,%d,%d}}' % (r, *a_, *b_) for r, a_, b_ in VFIX))
o.append('typedef struct { u8 room, n, hdr[3], midSrc; u16 midIdx; s16 p[10][3]; u8 lsrc[10]; u16 lidx[10]; } ArkTile;')
o.append('#define ARK_NGTILES %d' % len(TILES))
o.append('static const ArkTile kArkTiles[ARK_NGTILES] = {')
for t in TILES:
    class TT: pass
    tt = TT(); tt.pts = t['pts']; hd = SBld.hdr_for(tt)
    Pp = t['pts'] + [[0, 0, 0]] * (10 - len(t['pts'])); Ll = t['links'] + [None] * (10 - len(t['links']))
    o.append('  {%d,%d,{%d,%d,%d},%d,%d,{%s},{%s},{%s}},   /* %s */' % (t['room'], len(t['pts']), *hd, SRC[t['mid'][0]], t['mid'][1],
             ','.join('{%d,%d,%d}' % tuple(p) for p in Pp), ','.join(str(SRC[l[0]] if l else 0) for l in Ll), ','.join(str(l[1] if l else 0) for l in Ll), t['name']))
o.append('};')
o.append('typedef struct { u8 lv, edge, rsrc, pad; u16 tile, ridx; s16 a[2], b[2]; } ArkEdit;')
o.append('#define ARK_NEDITS %d' % len(EDITS))
o.append('static const ArkEdit kArkEdits[ARK_NEDITS] = {%s};' % ','.join('{%d,%d,%d,0,%d,%d,{%d,%d},{%d,%d}}' % (SRC[lv], e, SRC[ref[0]], i, ref[1], *a, *b) for lv, i, e, ref, a, b in EDITS))
o.append('typedef struct { u8 room, list; u16 n; u32 len, fnv; u16 slot[96][2]; } ArkMask;   /* combined room, 0 pri / 1 sec, stock DL size + fnv, (G_TRI4 byte offset, slot 0..3; slot 4 = the G_TRI1 there) */')
o.append('#define ARK_NMASKS %d' % len(MASKOUT))
o.append('static const ArkMask kArkMasks[ARK_NMASKS] = {')
for m in MASKOUT:
    assert len(m['slots']) <= 96, (m['stock'], len(m['slots']))
    o.append('  {%d,%d,%d,%du,0x%08xu,{%s}},   /* %s room %d */' % (m['room'], 0 if m['list'] == 'pri' else 1, len(m['slots']), m['len'], m['fnv'], ','.join('{%d,%d}' % s for s in m['slots']), LVN[m['lv']], m['stock']))
o.append('};')
o.append('#endif')
(ROOT / 'port/src/port_ark_geo.h').write_text('\n'.join(o) + '\n')
print('rooms', [(r['name'], r['id'], r['ntri'], r['nv']) for r in out['rooms']])
print('tiles', len(keys), 'generated', len(TILES), 'edits', len(EDITS), 'portals new', len(PORTALS), 'masks', [(m['lv'], m['stock'], len(m['slots'])) for m in MASKOUT], 'stan bytes', size, 'fnv %08x' % FNV)
print('room 59 tris masked', nmask59, 'plate stan', PLATE_NAME, 'rock trimmed', dict(TRIM), 'cap cells', NCAP, 'cap rects', NCAPQ, 'rock proxy portals', NROCKP, 'drops', len(DROPS))
print('boxes', [(r, [round(float(c), 1) for c in b[0]], [round(float(c), 1) for c in b[1]]) for r, b in zip(BOX_ROOMS, BOXES)])
