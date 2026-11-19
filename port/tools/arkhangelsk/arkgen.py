"""Arkhangelsk v0.1 generator: the new rooms (platform + laser plate seat, shaft 1, lift head, shaft 2), the masks on
stock display lists (terrain under the platform, vent cap, room 69 far wall, Runway ceiling panel) with the stock
triangles' remains re-emitted, the new tiles / stan edits / portals, and the combined stan's FNV.
Writes build/arkgen.json and port/src/port_ark_geo.h. Stock data is read from the ROM (surbunk/sbrom) - no ROM bytes
are written into the build (only the new geometry; render states are stock snapshots, as SurBunk / Bunker 3)."""
import sys, json, math, hashlib, collections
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
    def __init__(self, rid, name): self.id, self.name, self.mesh = rid, name, K.Mesh()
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
# ---- 231 platform
M_CON = material('D', 59, 291); M_STRIPE = material('D', 135, 1127)
P = Room(A.R_PLAT, 'platform + laser plate seat'); ROOMS.append(P)
ph, pi = A.PH, A.PH - A.PAR_T; hx, hz = A.HOLE_X, A.HOLE_Z; band = 6.0
for r in ring(CX - pi, CX + pi, CZ - pi, CZ + pi, CX - hx - band, CX + hx + band, CZ - hz - band, CZ + hz + band): P.rect_y(*r, A.PT, M_CON, True)
for r in ring(CX - hx - band, CX + hx + band, CZ - hz - band, CZ + hz + band, CX - hx, CX + hx, CZ - hz, CZ + hz): P.rect_y(*r, A.PT, M_STRIPE, True)
top = A.PT + A.PAR_H
for s in (-1, 1):
    P.wall_x(CX + s * ph, CZ - ph, CZ + ph, A.PBOT, top, M_CON, s)          # outer (slab side + parapet)
    P.wall_z(CZ + s * ph, CX - ph, CX + ph, A.PBOT, top, M_CON, s)
    P.wall_x(CX + s * pi, CZ - pi, CZ + pi, A.PT, top, M_CON, -s)           # parapet inner
    P.wall_z(CZ + s * pi, CX - pi, CX + pi, A.PT, top, M_CON, -s)
    P.wall_x(CX + s * hx, CZ - hz, CZ + hz, A.PT - A.SLAB, A.PT, M_CON, -s)    # hole walls
    P.wall_z(CZ + s * hz, CX - hx, CX + hx, A.PT - A.SLAB, A.PT, M_CON, -s)
for r in ring(CX - ph, CX + ph, CZ - ph, CZ + ph, CX - pi, CX + pi, CZ - pi, CZ + pi): P.rect_y(*r, top, M_CON, True)   # parapet caps
for r in ring(A.S1X0, A.S1X1, A.S1Z0, A.S1Z1, CX - hx, CX + hx, CZ - hz, CZ + hz): P.rect_y(*r, A.PT - A.SLAB, M_CON, False)  # underside ledge
FOOT = (CX - ph, CX + ph, CZ - ph, CZ + ph)
n17 = take('D', 17, lambda t: overlaps([v[:3] for v in t['v']], *FOOT), P, FOOT)
# tiles: 3 x 3 grid inside the parapet, the middle one is the plate (hole)
xs = [rnd(CX - pi), rnd(CX - hx), rnd(CX + hx), rnd(CX + pi)]; zs = [rnd(CZ - pi), rnd(CZ - hz), rnd(CZ + hz), rnd(CZ + pi)]
y = rnd(A.PT); base = len(TILES); grid = {}
for i in range(3):
    for j in range(3): grid[(i, j)] = base + i * 3 + j
for i in range(3):
    for j in range(3):
        x0, x1, z0, z1 = xs[i], xs[i + 1], zs[j], zs[j + 1]
        pts = [(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)]
        nb = [grid.get((i, j - 1)), grid.get((i + 1, j)), grid.get((i, j + 1)), grid.get((i - 1, j))]
        tile(A.R_PLAT, pts, [('G', k) if k is not None else None for k in nb], ('D', 2591), 'plate' if (i, j) == (1, 1) else 'platform %d%d' % (i, j))
T_PLATE = grid[(1, 1)]
# ---- 232 shaft 1
M_VENT = material('F', 13, 671)
S = Room(A.R_SHAFT1, 'shaft 1 (rappel)'); ROOMS.append(S)
for s, x in ((1, A.S1X0), (-1, A.S1X1)): S.wall_x(x, A.S1Z0, A.S1Z1, A.CAPY, A.PT - A.SLAB, M_VENT, s)
for s, z in ((1, A.S1Z0), (-1, A.S1Z1)): S.wall_z(z, A.S1X0, A.S1X1, A.CAPY, A.PT - A.SLAB, M_VENT, s)
take('F', 13, lambda t: t['off'] == 640 and t['k'] in (2, 3), S, None)
T_S1 = tile(A.R_SHAFT1, [(rnd(CX - 3), rnd(A.CAPY + 2), rnd(CZ - 3)), (rnd(CX + 3), rnd(A.CAPY + 2), rnd(CZ - 3)), (rnd(CX), rnd(A.CAPY + 2), rnd(CZ + 3))], [None] * 3, ('F', 2325), 'shaft 1 (ride only)')
# ---- 233 lift head
M_WALL = material('F', 69, 282)
ceil_tex = collections.Counter(t['tex'] for t in stock_tris('F', 69) if min(v[1] for v in t['v']) >= -161).most_common(1)[0][0]
M_CEIL = material('F', 69, ceil_tex)
H = Room(A.R_HEAD, 'lift head (Facility exit)'); ROOMS.append(H)
o0, o1 = Ti('F', (A.F_EXIT[0], A.F_EXIT[3], A.F_EXIT[2])), Ti('F', (A.F_EXIT[1], A.F_EXIT[3], A.F_EXIT[2]))
hx0, hx1, hzw, hzb = o0[0], o1[0], o0[2], rnd(A.S2Z0)
H.wall_x(hx0, hzb, hzw, A.HFLOOR, A.HCEIL, M_WALL, 1); H.wall_x(hx1, hzb, hzw, A.HFLOOR, A.HCEIL, M_WALL, -1)
H.wall_z(hzb, hx0, hx1, A.HFLOOR, A.HCEIL, M_WALL, 1); H.rect_y(hx0, hx1, hzb, hzw, A.HCEIL, M_CEIL, False)
take('F', 69, lambda t: t['off'] == 96 and t['k'] in (2, 3), H, None)
T_HEAD = tile(A.R_HEAD, [o1, o0, (hx0, o0[1], hzb), (hx1, o0[1], hzb)], [('F', 192), None, None, None], ('F', 192), 'lift head (cage top)')
EDITS.append(('F', 192, 2, ('G', T_HEAD), (o1[0], o1[2]), (o0[0], o0[2])))
# ---- 234 shaft 2 (+ the Runway ceiling panel's remains round the shaft)
M_S2 = material('F', 69, 291)
S2 = Room(A.R_SHAFT2, 'shaft 2 (freight lift)'); ROOMS.append(S2)
S2.wall_x(hx0, hzb, hzw, A.RCEIL, A.HFLOOR, M_S2, 1); S2.wall_x(hx1, hzb, hzw, A.RCEIL, A.HFLOOR, M_S2, -1)
S2.wall_z(hzb, hx0, hx1, A.RCEIL, A.HFLOOR, M_S2, 1); S2.wall_z(hzw, hx0, hx1, A.RCEIL, A.HFLOOR, M_S2, -1)
n_r1 = take('R', 1, lambda t: t['off'] == 584, S2, (hx0, hx1, hzb, hzw))
T_S2 = tile(A.R_SHAFT2, [(rnd(A.BX - 3), rnd(A.RCEIL + 2), rnd(A.BZ - 3)), (rnd(A.BX + 3), rnd(A.RCEIL + 2), rnd(A.BZ - 3)), (rnd(A.BX), rnd(A.RCEIL + 2), rnd(A.BZ + 3))], [None] * 3, ('R', 461), 'shaft 2 (ride only)')
# ---- portals
lo, hi = P.bbox(); bx0, bx1, bz0, bz1 = lo[0] - 2, hi[0] + 2, lo[2] - 2, hi[2] + 2; by0, by1 = lo[1] - 2, A.PT + 300
PORTALS += [dict(a=A.R_PLAT, b=17, pts=q, what='platform box') for q in (
    [(bx0, by1, bz0), (bx1, by1, bz0), (bx1, by1, bz1), (bx0, by1, bz1)],
    [(bx0, by0, bz0), (bx1, by0, bz0), (bx1, by1, bz0), (bx0, by1, bz0)],
    [(bx0, by0, bz1), (bx1, by0, bz1), (bx1, by1, bz1), (bx0, by1, bz1)],
    [(bx0, by0, bz0), (bx0, by0, bz1), (bx0, by1, bz1), (bx0, by1, bz0)],
    [(bx1, by0, bz0), (bx1, by0, bz1), (bx1, by1, bz1), (bx1, by1, bz0)])]
def hrect(x0, x1, z0, z1, y): return [(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)]
PORTALS.append(dict(a=A.R_PLAT, b=A.R_SHAFT1, pts=hrect(A.S1X0, A.S1X1, A.S1Z0, A.S1Z1, A.PT - A.SLAB), what='plate hole'))
PORTALS.append(dict(a=A.R_SHAFT1, b=A.froom(13), pts=hrect(A.S1X0, A.S1X1, A.S1Z0, A.S1Z1, A.CAPY), what='vent cap'))
PORTALS.append(dict(a=A.froom(69), b=A.R_HEAD, pts=[(hx0, A.HFLOOR, hzw), (hx1, A.HFLOOR, hzw), (hx1, A.HCEIL, hzw), (hx0, A.HCEIL, hzw)], what='room 69 far wall'))
PORTALS.append(dict(a=A.R_HEAD, b=A.R_SHAFT2, pts=hrect(hx0, hx1, hzb, hzw, A.HFLOOR), what='cage floor'))
pc = [T('R', (x, 0, z)) for x, z in ((A.R_PANEL[0], A.R_PANEL[2]), (A.R_PANEL[1], A.R_PANEL[2]), (A.R_PANEL[1], A.R_PANEL[3]), (A.R_PANEL[0], A.R_PANEL[3]))]
PORTALS.append(dict(a=A.R_SHAFT2, b=A.rroom(1), pts=pc, what='Runway ceiling panel'))
# ================================================================ stock data, stan assembly
stock = {lv: sbrom.stan_tiles(STF[lv]) for lv in 'DFR'}
bgs = {lv: sbrom.bg(BGF[lv]) for lv in 'DFR'}
NEWID = {'D': lambda i: i, 'F': lambda i: i | 0x8000, 'R': lambda i: (i + 0x4000) | 0x8000}   # id >> 8 (pq bit, number)
def assemble():
    tiles = {}
    for lv in 'DFR':
        off = {t['off']: i for i, t in enumerate(stock[lv])}
        for i, t in enumerate(stock[lv]):
            tiles[(lv, i)] = dict(room=croom(lv, t['room']), pts=[list(Ti(lv, p)) for p in t['pts']],
                                  links=[(lv, off[l * 8 - 0x80]) if l else None for l in t['links']])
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
     ' * Arkhangelsk v0.1 (walkthrough): placement, new rooms, tiles, stan edits, portals, DL masks. Stock data is read',
     ' * from the ROM at runtime (Dam = host, Facility / Runway moved in). */',
     '#ifndef PORT_ARK_GEO_H', '#define PORT_ARK_GEO_H',
     '#define ARK_FA %s' % D(A.fa), '#define ARK_FR %s' % D(A.fr),
     '#define ARK_AX %s' % D(A.AX), '#define ARK_AZ %s' % D(A.AZ), '#define ARK_FSX %s' % D(A.FSX), '#define ARK_FSZ %s' % D(A.FSZ), '#define ARK_FY %s' % D(A.FY),
     '#define ARK_BX %s' % D(A.BX), '#define ARK_BZ %s' % D(A.BZ), '#define ARK_RSX %s' % D(A.RSX), '#define ARK_RSZ %s' % D(A.RSZ), '#define ARK_RY %s' % D(A.RY),
     '#define ARK_D_ROOMS %d' % A.D_ROOMS, '#define ARK_F_ROOMS %d' % A.F_ROOMS, '#define ARK_R_ROOMS %d' % A.R_ROOMS,
     '#define ARK_F_BASE %d' % A.F_BASE, '#define ARK_R_BASE %d' % A.R_BASE, '#define ARK_MAXROOM %d' % A.MAXROOM,
     '#define ARK_R_PLAT %d' % A.R_PLAT, '#define ARK_R_SHAFT1 %d' % A.R_SHAFT1, '#define ARK_R_HEAD %d' % A.R_HEAD, '#define ARK_R_SHAFT2 %d' % A.R_SHAFT2,
     '#define ARK_D_PORTALS %d' % len(bgs['D'][1]), '#define ARK_F_PORTALS %d' % len(bgs['F'][1]), '#define ARK_R_PORTALS %d' % len(bgs['R'][1]),
     '#define ARK_D_TILES %d' % len(stock['D']), '#define ARK_F_TILES %d' % len(stock['F']), '#define ARK_R_TILES %d' % len(stock['R']),
     '#define ARK_STAN_TILES %d' % len(keys), '#define ARK_STAN_FNV 0x%08xu' % FNV,
     '/* key points (host authored) */',
     '#define ARK_PT (%.1ff)' % A.PT, '#define ARK_HOLE_X (%.2ff)' % A.HOLE_X, '#define ARK_HOLE_Z (%.2ff)' % A.HOLE_Z, '#define ARK_TRA_S %s' % D(A.TRA_S), '#define ARK_TRA_CX (%.1f)' % A.TRA_C[0], '#define ARK_TRA_CY (%.1f)' % A.TRA_C[1], '#define ARK_TRA_CZ (%.1f)' % A.TRA_C[2], '#define ARK_PLAT_X (%.3ff)' % CX, '#define ARK_PLAT_Z (%.3ff)' % CZ, '#define ARK_PLAT_IN (%.1ff)' % pi,
     '#define ARK_CAPY (%.2ff)' % A.CAPY, '#define ARK_HFLOOR (%.2ff)' % A.HFLOOR, '#define ARK_HCEIL (%.2ff)' % A.HCEIL, '#define ARK_RCEIL (%.2ff)' % A.RCEIL, '#define ARK_RFLOOR (%.2ff)' % A.RFLOOR,
     '#define ARK_HX0 (%d)' % hx0, '#define ARK_HX1 (%d)' % hx1, '#define ARK_HZB (%d)' % hzb, '#define ARK_HZW (%d)' % hzw,
     '#define ARK_VENT_FLOOR (%.2ff)' % A.TF((137, 272, -1154))[1],
     '#define ARK_Y_DAM_FAC (%.1ff)   /* layer switch heights (host auth): live -46188 / -68101 */' % (-46188 * A.SD), '#define ARK_Y_FAC_RUN (%.1ff)' % (-68101 * A.SD),
     '#define ARK_T_PLATE %d' % T_PLATE, '#define ARK_T_S1 %d' % T_S1, '#define ARK_T_HEAD %d' % T_HEAD, '#define ARK_T_S2 %d' % T_S2]
o.append('typedef struct { const u8 *vtx; u32 vtxBytes; const u8 *dl; u32 dlBytes; f32 org[3]; u8 room; const char *name; } ArkRoom;')
for r in out['rooms']:
    o.append(carr('kArkVtx_%d' % r['id'], bytes.fromhex(r['vtx']))); o.append(carr('kArkDl_%d' % r['id'], bytes.fromhex(r['dl'])))
o.append('#define ARK_NGROOMS %d' % len(out['rooms']))
o.append('static const ArkRoom kArkRooms[ARK_NGROOMS] = {')
for r in out['rooms']:
    o.append('  {kArkVtx_%d,%d,kArkDl_%d,%d,{%.1ff,%.1ff,%.1ff},%d,"%s"},' % (r['id'], len(r['vtx']) // 2, r['id'], len(r['dl']) // 2, *r['org'], r['id'], r['name']))
o.append('};')
o.append('typedef struct { u8 r1, r2; f32 p[4][3]; } ArkPortal;')
o.append('#define ARK_NPORTALS %d' % len(PORTALS))
o.append('static const ArkPortal kArkPortals[ARK_NPORTALS] = {')
for p in PORTALS: o.append('  {%d,%d,{%s}},   /* %s */' % (p['a'], p['b'], ','.join('{%.1ff,%.1ff,%.1ff}' % tuple(q) for q in p['pts']), p['what']))
o.append('};')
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
o.append('typedef struct { u8 room, list; u16 n; u32 len, fnv; u16 slot[48][2]; } ArkMask;   /* combined room, 0 pri / 1 sec, stock DL size + fnv, (G_TRI4 byte offset, slot 0..3; slot 4 = the G_TRI1 there) */')
o.append('#define ARK_NMASKS %d' % len(MASKOUT))
o.append('static const ArkMask kArkMasks[ARK_NMASKS] = {')
for m in MASKOUT:
    assert len(m['slots']) <= 48
    o.append('  {%d,%d,%d,%du,0x%08xu,{%s}},   /* %s room %d */' % (m['room'], 0 if m['list'] == 'pri' else 1, len(m['slots']), m['len'], m['fnv'], ','.join('{%d,%d}' % s for s in m['slots']), LVN[m['lv']], m['stock']))
o.append('};')
o.append('#endif')
(ROOT / 'port/src/port_ark_geo.h').write_text('\n'.join(o) + '\n')
print('rooms', [(r['name'], r['id'], r['ntri'], r['nv']) for r in out['rooms']])
print('tiles', len(keys), 'generated', len(TILES), 'edits', len(EDITS), 'portals new', len(PORTALS), 'masks', [(m['lv'], m['stock'], len(m['slots'])) for m in MASKOUT], 'stan bytes', size, 'fnv %08x' % FNV)
print('room 17 tris masked', n17, 'runway panel tris', n_r1)
