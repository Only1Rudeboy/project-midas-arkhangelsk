"""surbunk P1 generator: the new geometry (G1 shaft ledge, connector C = CE/R1/R2/CW), the stan edits and the
portal edits of the combined level. Writes build/sbgen.json (for sbverify.py) and port/src/port_surbunk_geo.h.
Stock data is read from the ROM (sbdata); only NEW geometry is baked (states = stock snapshots of Surface 33/36)."""
import json, math, collections, sys
from pathlib import Path
import numpy as np
import sbdata as d, sbmap as m, sbgeo as SG
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'bunker3'))
import kit as K
HERE = Path(__file__).parent; ROOT = HERE.parents[2]
(HERE / 'build').mkdir(exist_ok=True)

# ---------------------------------------------------------------- materials (stock states of Surface 33 / 36)
def mats(lv, r):
    c = collections.defaultdict(collections.Counter)
    for t in SG.tris(lv, r):
        if t['tex'] is not None: c[t['tex']][K.compress(t['st'])] += 1
    return {k: v.most_common(1)[0][0] for k, v in c.items()}
M36 = mats('S', 36); M33 = mats('S', 33)
ST_FLOOR, ST_WALL, ST_LAMP, ST_SHAFT = M36[901], M36[315], M36[1383], M33[296]
# v4 (Rudi 15:27, markings glitch): the paint is no longer an overlay 0.4 above the floor (z-fight at a distance) but
# coplanar decals in the stock decal render mode (ZMODE_DEC, no z update), drawn after their floor: the renderer pulls
# ZMODE_DEC toward the eye (gfx_pc dec_pull), the way GE draws its own floor signs
def _decal(st):
    out = []
    for a, b in st:
        if a == 0xb900031d: b = (b & ~0xc20) | 0xc00          # render mode: ZMODE_DEC, Z_UPD off (Z_CMP stays)
        out.append((a, b))
    assert any(a == 0xb900031d for a, _ in st); return tuple(out)
ST_FLOOR_DEC, ST_SHAFT_DEC = _decal(ST_FLOOR), _decal(ST_SHAFT)
DENS = {901: 1.75, 315: 0.71, 1383: 1.33, 296: 1.19}
COL = {'floor': (255, 255, 255), 'wall': (70, 70, 70), 'ceil': (68, 68, 68), 'lamp': (255, 255, 255), 'shaft': (68, 68, 68), 'ledge': (82, 82, 82)}
def planar_uv(o, u, v, dens):
    o, u, v = (np.asarray(a, float) for a in (o, u, v))
    return lambda p: (float(np.dot(p - o, u)) * dens, -float(np.dot(p - o, v)) * dens)
class Room:
    def __init__(self, rid, name): self.id, self.name, self.mesh, self.col = rid, name, K.Mesh(), []
    def quad(self, P, st, front, dens, col, uvo=None, uu=None, vv=None):
        P = [np.asarray(p, float) for p in P]
        uu = np.asarray(uu if uu is not None else P[1] - P[0], float); uu /= np.linalg.norm(uu)
        nrm = np.cross(P[1] - P[0], P[3] - P[0]); vv = np.asarray(vv if vv is not None else np.cross(nrm, uu), float); vv /= np.linalg.norm(vv)
        n0 = len(self.mesh.t)
        self.mesh.quad(*P, st, np.asarray(front, float), planar_uv(uvo if uvo is not None else P[0], uu, vv, dens))
        for t in self.mesh.t[n0:]: t['v'] = [v + [*col, 255] for v in t['v']]
    def origin(self):
        V = np.array([v[:3] for t in self.mesh.t for v in t['v']])
        return tuple(float(m.rnd(c)) for c in (V.min(0) + V.max(0)) / 2)
ROOMS = []
# ---------------------------------------------------------------- G1: Surface 33's 12-sided wall panels continue -391 -> Y_LEDGE
# (same faces, texture rows and vertex light continued), then a 12-sided ledge ring from that wall foot to Bunker 28's
# top ring (same shape, smaller), so there is no gap and no square corner anywhere around the hole.
x0, x1, z0, z1 = 2919, 3281, -2660, -2298                       # Surface 33 inner wall planes (vertices at y -391)
ia, ib = m.Ti((-636, 590, 1363)), m.Ti((-861, 590, 1137))       # Bunker 28 inner wall top ring (moved)
hx0, hx1, hz0, hz1 = ia[0], ib[0], ia[2], ib[2]                 # 3006..3195, -2574..-2384
yt, yl = m.S33_BOTTOM, m.Y_LEDGE
G1 = Room(m.R_G1, 'G1 shaft ledge')
GC = ((x0 + x1) / 2, (z0 + z1) / 2)
TPU = (5116 - 118) / (-164 - (-391))                            # S33 panel texture rows per unit of height (raw s10.5)
def _ang(p): return math.atan2(p[2] - GC[1], p[0] - GC[0])
def _ring(tris, y, xf=lambda v: v[:3]):
    """the 12 ring sides at height y: [(pa, pb, va, vb)] (va/vb raw vertex rows), ordered by angle"""
    sides = []
    for t in tris:
        V = [(tuple(float(m.rnd(c)) for c in xf(v)), v) for v in t['v']]
        on = [q for q in V if q[0][1] == y]
        if len(on) == 2: sides.append(on)
    seen = {}
    for (pa, va), (pb, vb) in sides:
        k = frozenset(((pa[0], pa[2]), (pb[0], pb[2])))
        if k not in seen: seen[k] = (pa, pb, va, vb)
    assert len(seen) == 12, len(seen)
    return sorted(seen.values(), key=lambda s: _ang(((s[0][0] + s[1][0]) / 2, 0, (s[0][2] + s[1][2]) / 2)))
S33T = SG.tris('S', 33); B28T = SG.tris('B', 28)
RO = _ring(S33T, yt)                                            # outer: Surface 33 wall foot
RI = _ring(B28T, yl, xf=lambda v: m.T(v[:3]))                   # inner: Bunker 28 wall top
def _col(tris, y, xf=lambda v: v[:3]):
    c = collections.defaultdict(list)
    for t in tris:
        for v in t['v']:
            p = tuple(float(m.rnd(q)) for q in xf(v))
            if p[1] == y: c[(p[0], p[2])].append(v[5:9])
    return {k: [sum(x[i] for x in L) / len(L) for i in range(4)] for k, L in c.items()}
CO, CI = _col(S33T, yt), _col(B28T, yl, xf=lambda v: m.T(v[:3]))
def _tri(P, UV, C, front, st=None):
    n0 = len(G1.mesh.t); G1.mesh.tri(P, UV, st or ST_SHAFT, np.asarray(front, float))
    if len(G1.mesh.t) == n0: return
    t = G1.mesh.t[-1]
    # tri() may swap vertices 1/2: re-attach colours by position
    cm = {tuple(np.round(np.asarray(p, float), 3)): c for p, c in zip(P, C)}
    t['v'] = [v + list(cm[tuple(np.round(np.asarray(v[:3], float), 3))]) for v in t['v']]
for pa, pb, va, vb in RO:                                       # walls: the S33 panel continued down, same s, t rows continued
    qa, qb = (pa[0], yl, pa[2]), (pb[0], yl, pb[2])
    ua, ub = (va[3] / 32, va[4] / 32), (vb[3] / 32, vb[4] / 32)
    dt = (yt - yl) * TPU / 32
    la, lb = (ua[0], ua[1] - dt), (ub[0], ub[1] - dt)
    ca, cb = list(va[5:9]), list(vb[5:9])
    da, db = [c * 0.8 for c in ca[:3]] + [255], [c * 0.8 for c in cb[:3]] + [255]   # foot in the ledge's shadow
    mid = np.array([(pa[0] + pb[0]) / 2, 0, (pa[2] + pb[2]) / 2]); fr = np.array([GC[0], 0, GC[1]]) - mid
    _tri([pa, pb, qb], [ua, ub, lb], [ca, cb, db], fr); _tri([pa, qb, qa], [ua, lb, la], [ca, db, da], fr)
def _corners12(R):
    """ring sides -> 12 corner points in order (shared endpoints)"""
    P = []
    for pa, pb, _, _ in R:
        for q in (pa, pb):
            if (q[0], q[2]) not in [(r[0], r[2]) for r in P]: P.append(q)
    return sorted(P, key=_ang)
PO = [(p[0], yl, p[2]) for p in _corners12(RO)]; PI = _corners12(RI)
assert len(PO) == 12 and len(PI) == 12
dens = DENS[296]
def _fuv(p): return ((p[0] - x0) * dens, -(p[2] - z0) * dens)
for i in range(12):                                             # ledge ring floor, 12 quads
    a, b, c, e = PO[i], PO[(i + 1) % 12], PI[(i + 1) % 12], PI[i]
    cols = [[k * 0.8 for k in CO[(q[0], q[2])][:3]] + [255] for q in (a, b)] + [CI[(q[0], q[2])] for q in (c, e)]
    _tri([a, b, c], [_fuv(a), _fuv(b), _fuv(c)], [cols[0], cols[1], cols[2]], (0, 1, 0))
    _tri([a, c, e], [_fuv(a), _fuv(c), _fuv(e)], [cols[0], cols[2], cols[3]], (0, 1, 0))
# v2.1: a yellow / black hazard band on the ledge round the hole into Bunker 28 (12 sides, 2 stripes each)
for i in range(12):
    e, c = PI[i], PI[(i + 1) % 12]
    def _out(p, k=9.0):
        dx, dz = p[0] - GC[0], p[2] - GC[1]; L = math.hypot(dx, dz); return (p[0] + dx / L * k, yl, p[2] + dz / L * k)
    for j in range(2):
        t0, t1 = j / 2, (j + 1) / 2
        p0 = (e[0] + (c[0] - e[0]) * t0, yl, e[2] + (c[2] - e[2]) * t0); p1 = (e[0] + (c[0] - e[0]) * t1, yl, e[2] + (c[2] - e[2]) * t1)
        q0, q1 = _out(p0), _out(p1)
        col = [210, 170, 30, 255] if (2 * i + j) % 2 == 0 else [40, 38, 34, 255]
        _tri([p0, p1, q1], [_fuv(p0), _fuv(p1), _fuv(q1)], [col, col, col], (0, 1, 0), ST_SHAFT_DEC); _tri([p0, q1, q0], [_fuv(p0), _fuv(q1), _fuv(q0)], [col, col, col], (0, 1, 0), ST_SHAFT_DEC)
ROOMS.append(G1)
# ---------------------------------------------------------------- connector C
pE = [m.T(q) for q in d.portals('B')[4]['pts']]
EX0, EX1 = m.rnd(min(q[0] for q in pE)), m.rnd(max(q[0] for q in pE)); EY0, EY1 = m.rnd(min(q[1] for q in pE)), m.rnd(max(q[1] for q in pE))
EZ = m.rnd(pE[0][2])                                             # -1231
# v2 layout (Rudi 2026-11-17): the Bunker's blast door is the lock at the entrance of the east vestibule CE (moved onto
# the seam, sbsetup DOOR_DZ); the run starts only behind it (band BZ0..BZ1, its north wall in line with Surface 36's
# mouth), flat landings LF at both ends of the ramp, one straight run west, a plain turn north into 36.
WX0, WX1, WZ, WY0, WY1 = -68, 68, -1077, -192, -60               # Surface 36 inner end
BZ1 = WZ; BZ0 = BZ1 - (EX1 - EX0)                                # run band: north wall = 36's mouth line, width = door width 111
CZ1 = BZ1                                                        # CE's north wall (vestibule EZ..BZ1)
# v3 (Rudi 2026-11-17 09:30): real stairs instead of the ramp, and whole floor tiles everywhere. One floor tile grid
# for the whole connector: square-ish tiles (PX x PZ, ~20 units, the stock 36 scale is ~18), 4 whole tiles across the
# visible floor between the kick plates (BZ0+15 .. BZ1-15), x grid lines on both kick plate faces (x -53 in CW and
# EX0+15 in the vestibule). One tread = one tile; risers on grid lines SA (first, east) .. SB + PX (last, west).
GX0 = -53.0; GZ0 = BZ0 + 15.0
PX = (EX0 + 15 - GX0) / 124.0; PZ = (BZ1 - BZ0 - 30) / 4.0
SA, SB = GX0 + 116 * PX, GX0 + 14 * PX                            # stair foot (east) / top landing edge (west)
NST = 102; RISE = (WY0 - EY0) / NST                               # 102 risers of ~7.4 (~17 cm), treads ~20 (one tile)
assert abs(SA - NST * PX - SB) < 1e-6
KA, KB = SA + PX / 2, SB + PX / 2                                 # the collision slope's knees: it runs through every tread's middle
RX_MID = SA - 51 * PX                                             # the R1 / R2 cut on a riser
def riser_x(k): return SA - k * PX
def tread_y(k): return EY0 + (k + 1) * RISE                       # tread k: x riser_x(k+1) .. riser_x(k)
def grid_st(x, z): return ((z - GZ0) * 32.0 / PZ, (x - GX0) * 32.0 / PX)
def _ramp_t(x): return min(1.0, max(0.0, (KA - x) / (KA - KB)))
def yf(x): return EY0 + _ramp_t(x) * (WY0 - EY0)                  # ramp floor
def hc(x): return (EY1 - EY0) + _ramp_t(x) * ((WY1 - WY0) - (EY1 - EY0))
def ramp_xs(xa, xb, nseg):
    """segment x's from xb (east) down to xa, every knee inside included"""
    xs = [xb + (xa - xb) * k / nseg for k in range(nseg + 1)]
    for kx in (KA, KB):
        if xa < kx < xb and all(abs(kx - x) > 1 for x in xs): xs.append(kx)
    return sorted({int(round(x)) for x in xs}, reverse=True)
# Surface 36's tunnel profile swept along both connector walls (sbtunnel.py), panel ceiling, floor as before,
# support frames, pipes and vents. Stan is unchanged (detail stays in the 15-unit wall inset / above head height).
import sbtunnel as TN
def c_floor(x): return EY0 if x >= EX0 else (WY0 if x <= WX1 else yf(x))
def c_ceil(x): return c_floor(x) + ((EY1 - EY0) if x >= EX0 else ((WY1 - WY0) if x <= WX1 else hc(x)))
def c_wall(x): return EY0 if x >= SA else (WY0 if x <= SB else EY0 + (SA - x) / (SA - SB) * (WY0 - EY0))   # wall foot: through the riser feet (never above a tread)
CB = TN.Builder(c_wall, c_ceil, None)
VA = [(EX0, EZ), (EX0, BZ0), (KA, BZ0), (SA, BZ0), (RX_MID, BZ0), (KB, BZ0), (SB, BZ0), (WX1, BZ0), (-68, BZ0), (-68, WZ)]   # CE west stub, run south wall, CW west wall
VB = [(EX1, EZ), (EX1, BZ1), (EX0, BZ1), (KA, BZ1), (SA, BZ1), (RX_MID, BZ1), (KB, BZ1), (SB, BZ1), (68, BZ1)]             # CE east wall, run north wall up to 36's mouth
SUP = [int(x) for x in np.arange(WX1 + 140, EX0 - 60, 190)]       # support frames (v6: they interrupt the lamp slope)
FHW = 5.0                                                         # frame half width (x)
CB.sweep(VA, -1, [(x - FHW, x + FHW) for x in SUP]); CB.sweep(VB, 1, [(x - FHW, x + FHW) for x in SUP])
CB.cap(VA, -1, 0, (0, -1)); CB.cap(VA, -1, 1, (0, 1)); CB.cap(VB, 1, 0, (0, -1)); CB.cap(VB, 1, 1, (-1, 0))
for x in (WX0 + 4, WX1 - 2):                                     # 36 is 128 wide at its south end: close the 4-unit strip x 64..68 in the portal
    xa, xb = (WX0, -64) if x < 0 else (64, WX1)
    CB.poly(315, [(xa, WY0, WZ, 0, 0, 75, 75, 75, 255), (xb, WY0, WZ, 3, 0, 75, 75, 75, 255), (xb, WY1, WZ, 3, 94, 75, 75, 75, 255), (xa, WY1, WZ, 0, 94, 75, 75, 75, 255)], (0, 0, -1))   # seen from CW through the portal (36's wall is at x +-64 behind it)
fc = TN.FIT['ceil'][1]
def ceil_strip(xa, xb, za, zb, along_x):
    xs = [xa + (xb - xa) * k / max(1, int(math.ceil(abs(xb - xa) / 120.0))) for k in range(max(1, int(math.ceil(abs(xb - xa) / 120.0))) + 1)]
    for kx in (KA, KB):
        if along_x and min(xa, xb) < kx < max(xa, xb): xs.append(kx)
    xs = sorted(set(xs), reverse=xb < xa)
    for x0_, x1_ in zip(xs, xs[1:]):
        Q = []
        for x, z in ((x0_, za), (x1_, za), (x1_, zb), (x0_, zb)):
            if along_x: w, dd = (z - BZ0) / 136.0 + (136 - (BZ1 - BZ0)) / 272.0, -x
            else: w, dd = (x + 68) / 136.0, z + 987
            s_, t_ = TN.uvat(fc, w, dd); Q.append((x, c_ceil(x), z, s_, t_, 68, 68, 68, 255))
        CB.poly(257, Q, (0, -1, 0))
ceil_strip(EX1, EX0, EZ, BZ1, True); ceil_strip(EX0, WX1, BZ0, BZ1, True); ceil_strip(WX1, WX0, BZ0, WZ, False)
# support frames + vents + pipes
MET, METC = 296, (96, 98, 104, 255)
MDENS = 0.52                                                      # texels / unit: stock Surface tex 296 (median over its triangles)
_SK = math.sqrt(1 + ((WY1 - EY1) / (KA - KB)) ** 2)                # along-slope length factor of the ceiling (~1.07)
def sx_len(x):
    """x measured along the floor / ceiling (world-anchored, the stairs' slope length included)"""
    return KB + (min(max(x, KB), KA) - KB) * _SK + max(0.0, x - KA) + min(0.0, x - KB)
# v6 support frames (Rudi 14:05, "Träger nicht sauber"): per side a post from the bevel up to the lamp slope, a knee
# under the lamp slope, one beam wall to wall under the ceiling; every vertex follows the floor / ceiling at its own x
# (sloped on the stairs, vertical edges stay vertical), the lamp slope is left out at the frame (the knee + beam fill
# it), world-aligned UVs at the stock metal density. Profile: inset from the wall, 'f' floor / 'c' ceiling + h
_OF = (3.69, -15.38)                                              # the lamp slope (0,-12)->(11,0) offset 5 into the tunnel
_KH = -15.38 + (5 - 3.69) * 12.0 / 11.0                           # knee meets the post front (inset 5): -13.95
_KI = 3.69 + (-6 + 15.38) * 11.0 / 12.0                           # knee meets the beam bottom (h -6): inset 12.29
for x in SUP:
    for zw, nz in ((BZ0, 1), (BZ1, -1)):
        z = lambda i: zw + nz * i
        CB.frame(x, FHW, [(z(0), 'f', 22), (z(5), 'f', 18.33), (z(5), 'c', _KH), (z(0), 'c', _KH)], True, ((0, 1), (1, 2)), MET, METC, MDENS, sx_len)
        CB.frame(x, FHW, [(z(0), 'c', _KH), (z(5), 'c', _KH), (z(_KI), 'c', -6), (z(0), 'c', -6)], True, ((1, 2),), MET, METC, MDENS, sx_len)
    CB.frame(x, FHW, [(BZ0, 'c', -6), (BZ1, 'c', -6), (BZ1, 'c', 0), (BZ0, 'c', 0)], True, (), MET, METC, MDENS, sx_len)
    CB.frame(x, FHW, [(BZ0 + _KI, 'c', -6), (BZ1 - _KI, 'c', -6)], False, ((0, 1),), MET, METC, MDENS, sx_len, cen=((BZ0 + BZ1) / 2, 'c', 0))
for x in list(np.arange(WX1 + 235, EX0 - 60, 380)):
    c = c_ceil(x) - 0.6; zm = (BZ0 + BZ1) / 2
    CB.poly(259, [(x - 10, c, zm - 10, 0, 0, 68, 68, 68, 255), (x + 10, c, zm - 10, 32, 0, 68, 68, 68, 255), (x + 10, c, zm + 10, 32, 32, 68, 68, 68, 255), (x - 10, c, zm + 10, 0, 32, 68, 68, 68, 255)], (0, -1, 0))
PIPE_E0 = 30                                                      # v4.1: the CE end clear of the blast door frame (its jamb reaches ~24 into CE)
def pipe_path(V, side, inset, mode, h, into=12, into0=None, r=3.0):
    """pipe centre line: the wall polyline offset by inset; it leaves / enters the wall 'into' units from each end
    (into0: the first end). v4.1 (Rudi 19:06, the pipes ran into the blast door frame): each end is an elbow, the
    run bends through 45 degrees into the wall over ~2 r before the end instead of a square corner"""
    TN.SIDE[0] = side; P, _ = TN.offset_poly(V, inset); W, _ = TN.offset_poly(V, -6)
    def toward(a, b, L):
        dx, dz = b[0] - a[0], b[1] - a[1]; n = math.hypot(dx, dz); return (a[0] + dx / n * L, a[1] + dz / n * L)
    def elbow(Pa, Pb, Wa, Wb, L):
        """wall end -> a rounded elbow (radius e, 3 legs: into the wall, 45 degrees, out along the run)"""
        e = 1.6 * r
        def at(l, i):                                            # l along the wall from its end, i inset (-6 = in the wall)
            w, p = toward(Wa, Wb, l), toward(Pa, Pb, l); f = (i + 6.0) / (inset + 6.0)
            return (w[0] + (p[0] - w[0]) * f, w[1] + (p[1] - w[1]) * f)
        return [at(L, -6.0), at(L, inset - e), at(L + 0.293 * e, inset - 0.293 * e), at(L + e, inset)]
    i0 = into if into0 is None else into0
    head = elbow(P[0], P[1], W[0], W[1], i0)
    tail = elbow(P[-1], P[-2], W[-1], W[-2], into)[::-1]
    xz = head + P[1:-1] + tail
    return [(x, CB.y(x, mode, h), z) for x, z in xz]
CB.pipe(pipe_path(VB, 1, 6, 'c', -22, into0=PIPE_E0, r=3.0), 3.0, MET, (120, 112, 96, 255))
CB.pipe(pipe_path(VB, 1, 6, 'c', -31, into0=PIPE_E0 + 4, r=2.2), 2.2, MET, (150, 90, 70, 255))
CB.pipe(pipe_path(VA[1:], -1, 8, 'f', 36, r=4.5), 4.5, MET, (110, 112, 118, 255))
for x in SUP:                                                     # pipe brackets at the frames
    for zp, yp, r in ((BZ1 - 6, c_ceil(x) - 22, 3.0), (BZ1 - 6, c_ceil(x) - 31, 2.2), (BZ0 + 8, c_wall(x) + 36, 4.5)):
        sl = ((c_ceil(x + 1) - c_ceil(x - 1)) if zp > (BZ0 + BZ1) / 2 else (c_wall(x + 1) - c_wall(x - 1))) / 2.0
        CB.box(MET, (x, yp, zp), (1, 0, 0), (0, 1, 0), (0, 0, 1), 6, 2 * r + 2, 2 * r + 2, (70, 72, 76, 255), MDENS, sl)
# markings (floor paint: coplanar ZMODE_DEC decals since v4, the stock floor texture tinted): yellow / black chevron bands on both sides
# of the blast door, a yellow band across at each ramp knee, a dashed yellow guide line down the run's middle
YEL, BLK = (210, 170, 30, 255), (40, 38, 34, 255)
def paint(P, col, y=None):
    """floor paint: the floor tiles tinted (same grid UVs, so the tiles show through whole)"""
    CB.poly('dec901', [(x, (c_floor(x) if y is None else y), z) + grid_st(x, z) + tuple(col) for x, z in P], (0, 1, 0))
DOOR_Z = -1219                                                    # the blast door (sbsetup DOOR_DZ)
for za, zb in ((DOOR_Z + 12, BZ0 - 2),):                         # behind the door (its B6 side is the seam)
    n = 6; w = (EX1 - EX0 - 8) / n
    for k in range(n):
        xa = EX0 + 4 + k * w
        paint([(xa, za), (xa + w, za), (xa + w, zb), (xa, zb)], YEL if k % 2 == 0 else BLK)
for xa_, xb_, y_ in ((SA + 6, SA, EY0), (riser_x(NST - 1), riser_x(NST - 1) - 6, WY0)):   # yellow bands before the first / after the last riser
    paint([(xa_, BZ0 + 6), (xb_, BZ0 + 6), (xb_, BZ1 - 6), (xa_, BZ1 - 6)], YEL, y_)
for k in range(NST - 1):                                           # yellow nosing on the first and last three steps
    if k < 3 or k >= NST - 4:
        xn = riser_x(k)
        paint([(xn, BZ0 + 15), (xn - 3, BZ0 + 15), (xn - 3, BZ1 - 15), (xn, BZ1 - 15)], YEL, tread_y(k))
# v2.1 detail (Rudi 2026-11-17, "a bit more, the stock look"): yellow chevrons on the floor at both landings and in
# the vestibule (the way to the Surface: west, then north), grey junction boxes with a conduit stub on the north wall
def chevron(xc, z0_, z1_, d, col=YEL, w=7):
    zc = (z0_ + z1_) / 2; h = (z1_ - z0_) / 2
    for zs in (1, -1):                                             # two arms meeting at the tip (xc + d*14, zc)
        a, b = (xc + d * 14, zc), (xc, zc + zs * h)
        paint([(a[0], a[1]), (a[0] - d * w, a[1]), (b[0] - d * w, b[1]), (b[0], b[1])][::(1 if zs * d > 0 else -1)], col)
for xc in (KA + 90, KA + 40, KB - 40, KB - 90):                    # landings: pointing west (-x)
    chevron(xc, BZ0 + 22, BZ1 - 22, -1)
for xb in np.arange(KA - 170, KB + 100, -420):                     # junction boxes, the north wall, waist high
    cy = c_wall(xb) + 44
    CB.box(MET, (xb, cy, BZ1 - 4), (1, 0, 0), (0, 1, 0), (0, 0, 1), 16, 20, 7, METC, MDENS)
    CB.box(MET, (xb, cy + 10 + (c_ceil(xb) - 31 - cy - 10) / 2, BZ1 - 3), (1, 0, 0), (0, 1, 0), (0, 0, 1), 3, c_ceil(xb) - 31 - cy - 10, 3, METC, MDENS)
# floors (v3): flat parts and the stairs, all on the one tile grid; the door sill (metal) where the grid would leave a
# part tile under the blast door
WHITE, RISEC = (255, 255, 255, 255), (205, 205, 205, 255)
def floor_quad(xa, xb, za, zb, y, col=WHITE):
    CB.poly(901, [(xa, y, za) + grid_st(xa, za) + col, (xb, y, za) + grid_st(xb, za) + col, (xb, y, zb) + grid_st(xb, zb) + col, (xa, y, zb) + grid_st(xa, zb) + col], (0, 1, 0))
ZSILL = GZ0 - 2 * PZ                                               # the grid line just north of the door (-1213.5)
assert EZ < DOOR_Z < ZSILL < BZ0
floor_quad(EX0, EX1, ZSILL, BZ1, EY0)                               # CE (vestibule), tiles
CB.poly(296, [(x, EY0, z) + (x * 1.19, z * 1.19) + METC for x, z in ((EX0, EZ), (EX1, EZ), (EX1, ZSILL), (EX0, ZSILL))], (0, 1, 0))   # the sill
floor_quad(SA, EX0, BZ0, BZ1, EY0)                                  # east landing
floor_quad(-68, riser_x(NST - 1), BZ0, BZ1, WY0)                    # top landing + CW
for k in range(NST - 1):                                           # treads
    floor_quad(riser_x(k + 1), riser_x(k), BZ0, BZ1, tread_y(k))
for k in range(NST):                                               # risers, facing east (down the stairs); UVs wrap round the nosing
    x = riser_x(k); y0, y1 = EY0 + k * RISE, EY0 + (k + 1) * RISE
    def rst(y, z): s_, t_ = grid_st(x, z); return (s_, t_ + (y1 - y) * 32.0 / PX)
    CB.poly(901, [(x, y0, BZ0) + rst(y0, BZ0) + RISEC, (x, y0, BZ1) + rst(y0, BZ1) + RISEC, (x, y1, BZ1) + rst(y1, BZ1) + RISEC, (x, y1, BZ0) + rst(y1, BZ0) + RISEC], (1, 0, 0))
STK = {'dec901': ST_FLOOR_DEC, 315: ST_WALL, 1383: ST_LAMP, 257: M36[257], 259: M36[259], 296: ST_SHAFT, 901: ST_FLOOR}
CUTS = [(EX0, 1e9, m.R_CE), (RX_MID, EX0, m.R_R1), (WX1, RX_MID, m.R_R2), (-1e9, WX1, m.R_CW)]
def emit_polys(R, polys):
    polys = [q for q in polys if not str(q[0]).startswith('dec')] + [q for q in polys if str(q[0]).startswith('dec')]   # decals after their floor
    for tex, P, fr in polys:
        for k in range(1, len(P) - 1):
            Q = [P[0], P[k], P[k + 1]]
            n0 = len(R.mesh.t); R.mesh.tri([q[:3] for q in Q], [q[3:5] for q in Q], STK[tex], np.asarray(fr, float))
            if len(R.mesh.t) == n0: continue
            t = R.mesh.t[-1]; cm = {tuple(np.round(q[:3], 3)): q[5:9] for q in Q}
            t['v'] = [v + list(cm[tuple(np.round(np.asarray(v[:3], float), 3))]) for v in t['v']]
def box_floor(R, xa, xb, za, zb, ya):
    R.quad([(xa, ya, za), (xb, ya, za), (xb, ya, zb), (xa, ya, zb)], ST_FLOOR, (0, 1, 0), DENS[901], COL['floor'], uvo=(0, ya, 0), uu=(1, 0, 0), vv=(0, 0, 1))
def ramp_floor(R, xa, xb, nseg):
    xs = ramp_xs(xa, xb, nseg)
    for a_, b_ in zip(xs, xs[1:]):
        R.quad([(b_, yf(b_), BZ0), (a_, yf(a_), BZ0), (a_, yf(a_), BZ1), (b_, yf(b_), BZ1)], ST_FLOOR, (0, 1, 0), DENS[901], COL['floor'], uvo=(0, 0, 0), uu=(1, 0, 0), vv=(0, 0, 1))
RP = TN.to_rooms(CB.polys, CUTS)
CE = Room(m.R_CE, 'C east vestibule'); emit_polys(CE, RP[m.R_CE]); ROOMS.append(CE)
CW = Room(m.R_CW, 'C west corner'); emit_polys(CW, RP[m.R_CW]); ROOMS.append(CW)
R1 = Room(m.R_R1, 'C stairs east'); emit_polys(R1, RP[m.R_R1]); ROOMS.append(R1)
R2 = Room(m.R_R2, 'C stairs west'); emit_polys(R2, RP[m.R_R2]); ROOMS.append(R2)

# ---------------------------------------------------------------- portals
def quadp(*P): return [list(map(float, p)) for p in P]
NEWPORTALS = [
    dict(a=m.R_G1, b=m.BMAP[28], pts=quadp((hx0, yl, hz0), (hx1, yl, hz0), (hx1, yl, hz1), (hx0, yl, hz1)), replace_s=96),
    dict(a=m.R_CE, b=m.R_R1, pts=quadp((EX0, EY0, BZ0), (EX0, EY0, BZ1), (EX0, EY1, BZ1), (EX0, EY1, BZ0))),
    dict(a=m.R_R1, b=m.R_R2, pts=quadp((RX_MID, yf(RX_MID) - RISE, BZ0), (RX_MID, yf(RX_MID) - RISE, BZ1), (RX_MID, yf(RX_MID) + hc(RX_MID), BZ1), (RX_MID, yf(RX_MID) + hc(RX_MID), BZ0))),
    dict(a=m.R_R2, b=m.R_CW, pts=quadp((WX1, WY0, BZ0), (WX1, WY0, BZ1), (WX1, WY1, BZ1), (WX1, WY1, BZ0))),
    dict(a=m.R_CW, b=36, pts=quadp((WX0, WY0, WZ), (WX1, WY0, WZ), (WX1, WY1, WZ), (WX0, WY1, WZ))),
]
B_PORTAL_DROP = [p['i'] for p in d.portals('B') if p['i'] != 4 and (p['a'] in m.B_DROP or p['b'] in m.B_DROP)]

# ---------------------------------------------------------------- stan
def orient(pts):
    a = 0
    for i in range(len(pts)):
        p, q = pts[i], pts[(i + 1) % len(pts)]; a += p[0] * q[2] - q[0] * p[2]
    return a
SIGN = 1 if orient(d.stan('S')[80]['pts']) > 0 else -1              # stock winding sign (xz)
GT = []                                                              # generated tiles: room, pts [(x,y,z)], links [ref|None]
def tile(room, pts, name):
    pts = [tuple(int(c) for c in p) for p in pts]
    if (orient(pts) > 0) != (SIGN > 0): raise SystemExit('winding of %s' % name)
    GT.append(dict(room=room, pts=pts, links=[None] * len(pts), name=name, mid=('S', 80) if room in (m.R_CE, m.R_CW, m.R_R1, m.R_R2) else ('B', 246))); return len(GT) - 1
def ring(xa, xb, za, zb, ya_w=None, ya_e=None, extra=()):
    """rect tile points in stock winding; y per side (west/east), optional extra points inserted (already ordered)"""
    yw = ya_w; ye = ya_e if ya_e is not None else ya_w
    P = [(xa, yw, za), (xa, yw, zb), (xb, ye, zb), (xb, ye, za)]
    if (orient(P) > 0) != (SIGN > 0): P = P[::-1]
    return P
def edge_link(k, a, b, ref):
    """set link of generated tile k on its edge a->b (xz)"""
    t = GT[k]; n = len(t['pts'])
    for e in range(n):
        p, q = t['pts'][e], t['pts'][(e + 1) % n]
        if (p[0], p[2]) == tuple(a) and (q[0], q[2]) == tuple(b): t['links'][e] = ref; return
    raise SystemExit('edge %s->%s not in %s' % (a, b, t['name']))
def find_edge(pts, a, b):
    n = len(pts)
    for e in range(n):
        if (pts[e][0], pts[e][2]) == tuple(a) and (pts[(e + 1) % n][0], pts[(e + 1) % n][2]) == tuple(b): return e
    return None
def link_pair(k1, k2):
    """reciprocal links between two generated tiles on every shared reversed edge"""
    A, B_ = GT[k1], GT[k2]; c = 0
    for e in range(len(A['pts'])):
        p, q = A['pts'][e], A['pts'][(e + 1) % len(A['pts'])]
        f = find_edge(B_['pts'], (q[0], q[2]), (p[0], p[2]))
        if f is not None: A['links'][e] = ('G', k2); B_['links'][f] = ('G', k1); c += 1
    if not c: raise SystemExit('no shared edge %s %s' % (A['name'], B_['name']))
BT = d.stan('B'); ST_ = d.stan('S')
def Bt(i): return [m.Ti(p) for p in BT[i]['pts']]
EDITS = []          # (lv, tile, edge, ref, expect_a, expect_b)  stock tile edge relink (points in combined space)
YEDITS = []         # (lv, tile, point, newy)
# H: the hole column on the Bunker shaft-bottom floor (room B29), Surface hatch rim x 3052..3149 z -2535..-2410
FY = m.Ti((0, 93, 0))[1]
sx0, sx1 = Bt(246)[1][0], Bt(246)[0][0]                              # Bunker strip x 3075..3126
sz0, sz1 = Bt(246)[0][2], Bt(245)[1][2]                              # -2574, -2384
HX0, HX1, HZ0, HZ1 = 3052, 3149, -2535, -2410
assert HX0 < sx0 < sx1 < HX1 and sz0 < HZ0 < HZ1 < sz1
Hp = [(HX0, FY, HZ0), (sx0, FY, HZ0), (sx1, FY, HZ0), (HX1, FY, HZ0), (HX1, FY, HZ1), (sx1, FY, HZ1), (sx0, FY, HZ1), (HX0, FY, HZ1)]
if (orient(Hp) > 0) != (SIGN > 0): Hp = Hp[::-1]
kH = tile(m.BMAP[29], Hp, 'H hole column')
kSS = tile(m.BMAP[29], ring(sx0, sx1, sz0, HZ0, FY), 'strip south'); kSN = tile(m.BMAP[29], ring(sx0, sx1, HZ1, sz1, FY), 'strip north')
link_pair(kH, kSS); link_pair(kH, kSN)
# strip <-> Bunker 247 (edge (3075,-2574)->(3126,-2574)) and 250 (edge (3126,-2384)->(3075,-2384))
for k, bi in ((kSS, 247), (kSN, 250)):
    P = Bt(bi); hit = 0
    for e in range(len(P)):
        a, b = P[e], P[(e + 1) % len(P)]
        f = find_edge(GT[k]['pts'], (b[0], b[2]), (a[0], a[2]))
        if f is not None: GT[k]['links'][f] = ('B', bi); EDITS.append(('B', bi, e, ('G', k), (a[0], a[2]), (b[0], b[2]))); hit += 1
    assert hit == 1, (bi, hit)
# H's outer edges -> the funnel tile on that side (the stock shaft floor 92 / 93 links back to the funnel too): with
# walls there Bond's collision cylinder at the hatch rim touched H's wall edge and he could not step into the hole
# from the west / east (or off the strip's width from north / south) - Rudi 2026-11-17
for e in range(len(GT[kH]['pts'])):
    if GT[kH]['links'][e] is not None: continue
    p, q = GT[kH]['pts'][e], GT[kH]['pts'][(e + 1) % len(GT[kH]['pts'])]
    side = 897 if p[0] == q[0] == HX0 else 902 if p[0] == q[0] == HX1 else 895 if p[2] == q[2] == HZ1 else 900 if p[2] == q[2] == HZ0 else None
    assert side is not None, (p, q)
    GT[kH]['links'][e] = ('S', side)
# Surface hatch funnel tiles (room 14, zero-area in xz) <-> H; their -673 points -> FY
for si in (895, 897, 900, 902):
    t = ST_[si]
    for e, l in enumerate(t['links']):
        p, q = t['pts'][e], t['pts'][(e + 1) % len(t['pts'])]
        if p[1] == -673 and q[1] == -673: EDITS.append(('S', si, e, ('G', kH), (p[0], p[2]), (q[0], q[2])))
FUNNEL = sorted({t['i'] for t in ST_ if t['room'] == 14 and any(p[1] == -673 and 3040 <= p[0] <= 3160 and -2545 <= p[2] <= -2400 for p in t['pts'])})
for si in FUNNEL:
    for pi, p in enumerate(ST_[si]['pts']):
        if p[1] == -673: YEDITS.append(('S', si, pi, FY))
# connector floor tiles
def poly(room, xz, y, name):
    """polygon from an xz loop (any winding), y = number or f(x)"""
    P = [(x, m.rnd(y(x)) if callable(y) else y, z) for x, z in xz]
    if (orient(P) > 0) != (SIGN > 0): P = P[::-1]
    return tile(room, P, name)
MIDE = Bt(835)[(1 + 1) % 3] if False else None
b835 = Bt(835); b837 = Bt(837)
sa, sb = (b835[1][0], b835[1][2]), (b835[2][0], b835[2][2])        # B6 seam edges (moved): 835 edge1, 837 edge2
sc, sd = (b837[2][0], b837[2][2]), (b837[0][0], b837[0][2])
assert sa == (EX0, EZ) and sb == sc and sd == (EX1, EZ), (sa, sb, sc, sd)
kCE = poly(m.R_CE, [(EX0, EZ), (sb[0], EZ), (EX1, EZ), (EX1, BZ1), (EX0, BZ1), (EX0, BZ0)], EY0, 'CE floor')
for bi, e in ((835, 1), (837, 2)):
    P = Bt(bi); a, b = P[e], P[(e + 1) % len(P)]
    edge_link(kCE, (b[0], b[2]), (a[0], a[2]), ('B', bi)); EDITS.append(('B', bi, e, ('G', kCE), (a[0], a[2]), (b[0], b[2])))
def stair_xs(xa, xb):
    """stan tile x's from xb (east) down to xa: one tile pair per step (cut on every riser), plus the slope knees"""
    xs = {int(round(xa)), int(round(xb))} | {int(round(riser_x(k))) for k in range(NST) if xa + 1 < riser_x(k) < xb - 1}
    xs |= {int(round(kx)) for kx in (KA, KB) if xa + 1 < kx < xb - 1}
    return sorted(xs, reverse=True)
def ramp_tiles(room, xa, xb, nseg, name):
    xs = stair_xs(xa, xb); ks = []
    for a, b in zip(xs, xs[1:]):
        ks.append(poly(room, [(b, BZ0), (a, BZ0), (a, BZ1), (b, BZ1)], yf, '%s %d' % (name, len(ks))))
    for k1, k2 in zip(ks, ks[1:]): link_pair(k1, k2)
    return ks
kR1 = ramp_tiles(m.R_R1, RX_MID, EX0, 4, 'R1'); kR2 = ramp_tiles(m.R_R2, WX1, RX_MID, 4, 'R2')
link_pair(kCE, kR1[0]); link_pair(kR1[-1], kR2[0])
kCWb = poly(m.R_CW, [(64, BZ0), (WX1, BZ0), (WX1, BZ1), (64, BZ1)], WY0, 'CW strip'); link_pair(kR2[-1], kCWb)
kCWa = poly(m.R_CW, [(-64, BZ0), (64, BZ0), (64, WZ), (-64, WZ)], WY0, 'CW floor'); link_pair(kCWa, kCWb)
t80 = ST_[80]; e80 = find_edge(t80['pts'], (64, -1077), (-64, -1077)); assert e80 is not None
edge_link(kCWa, (-64, WZ), (64, WZ), ('S', 80)); EDITS.append(('S', 80, e80, ('G', kCWa), (64, -1077), (-64, -1077)))
assert all(GT[k]['pts'][i][1] == GT[k]['pts'][i][1] for k in range(len(GT)) for i in range(len(GT[k]['pts'])))
# ---------------------------------------------------------------- triangle split (P2 finding)
# The engine's floor lookup (stan.c stanFindTileBelowPos / walk) rejects any point outside the tile's header
# triangle (the 3 points of tail nibbles 1..3, 2 units of slack): a tile must be a triangle, collinear extra points on
# its sides allowed (stock Surface: 2528 of 2555 tiles are triangles, the rest are covered by their triangle).
# Every generated quad (corners c0..c3, extra side points kept) is split along c0-c2 into two such tiles.
def _corners(P):
    n = len(P); out = []
    for i in range(n):
        a, b, c = P[i - 1], P[i], P[(i + 1) % n]
        if (b[0] - a[0]) * (c[2] - b[2]) - (b[2] - a[2]) * (c[0] - b[0]) != 0: out.append(i)
    return out
def _inside(P, x, z, eps=0.01):
    n = len(P); sg = []
    for i in range(n):
        a, b = P[i], P[(i + 1) % n]; sg.append((b[0] - a[0]) * (z - a[2]) - (b[2] - a[2]) * (x - a[0]))
    return all(v * SIGN >= -eps for v in sg) or all(v * SIGN <= eps for v in sg)
SPLIT = {}            # old G index -> [new G indices]
NGT = []
for k, t in enumerate(GT):
    P, L = t['pts'], t['links']; C = _corners(P); n = len(P)
    if len(C) == 3: parts = [list(range(n))]
    elif len(C) == 4:
        c0, c2 = C[0], C[2]
        parts = [list(range(c0, c2 + 1)), [i % n for i in range(c2, c0 + n + 1)]]
    else: raise SystemExit('tile %s has %d corners' % (t['name'], len(C)))
    SPLIT[k] = []
    for j, idx in enumerate(parts):
        q = dict(room=t['room'], pts=[P[i] for i in idx], links=[], name=t['name'] + ('' if len(parts) == 1 else ' %c' % 'ab'[j]), mid=t['mid'])
        for e in range(len(idx)):
            i0, i1 = idx[e], idx[(e + 1) % len(idx)]
            q['links'].append(L[i0] if i1 == (i0 + 1) % n else ('D', k, 1 - j))   # diagonal -> the other half
        SPLIT[k].append(len(NGT)); NGT.append(q)
def _resolve(k, a, b):
    """the half of old tile k that owns the (reversed) segment a->b"""
    cands = SPLIT[k]
    for c in cands:
        if find_edge(NGT[c]['pts'], b, a) is not None: return c
    mx, mz = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
    hit = [c for c in cands if _inside(NGT[c]['pts'], mx, mz)]
    if not hit: raise SystemExit('cannot resolve link into %s at %s-%s' % (GT[k]['name'], a, b))
    return hit[0]
for c, q in enumerate(NGT):
    for e, l in enumerate(q['links']):
        if not l: continue
        p0, p1 = q['pts'][e], q['pts'][(e + 1) % len(q['pts'])]
        if l[0] == 'D': q['links'][e] = ('G', SPLIT[l[1]][l[2]])
        elif l[0] == 'G': q['links'][e] = ('G', _resolve(l[1], (p0[0], p0[2]), (p1[0], p1[2])))
EDITS = [(lv, i, e, ('G', _resolve(r[1], a, b)) if r[0] == 'G' else r, a, b) for lv, i, e, r, a, b in EDITS]
GT[:] = NGT
KH_ALL = SPLIT[kH]; kH = KH_ALL[0]
S_TILE_DROP = [t['i'] for t in ST_ if t['room'] in m.S_DROP]
B_TILE_DROP = [t['i'] for t in BT if t['room'] in m.B_DROP] + [245, 246]
# ---------------------------------------------------------------- B28 cap/roof (secondary DL) tri mask
CAPMASK = [(t['off'], t['k']) for t in SG.tris('B', 28, 'sec') if all(v[1] >= 589 for v in t['v'])]
assert len(CAPMASK) == 4
# ---------------------------------------------------------------- v4 item 8: Surface 36 / 37 floor on the connector grid
# (Rudi 15:2x, "one continuous world-aligned grid"): the stock tunnel floor (tex 901) of 36 and 37 gets the connector's
# grid_st UVs, so CW's tile lines run on into the tunnel up to 38's ramp foot; vertex colours (36's dark band at the
# mouth) stay stock. Runtime: portSurbunkRoomVtx rewrites s/t of these vertex indices after checking the stock s/t.
FLOORFIX = []
for r_ in (36, 37):
    T_ = [t for t in SG.tris('S', r_) if t['tex'] == 901]
    VV = {}
    for t in T_:
        for i_, v in zip(t['vi'], t['v']): VV[i_] = v
    S_ = {i_: grid_st(v[0], v[2]) for i_, v in VV.items()}
    ds = math.floor(min(q[0] for q in S_.values()) / 64.0) * 64.0; dt = math.floor(min(q[1] for q in S_.values()) / 64.0) * 64.0
    for i_ in sorted(VV):
        v = VV[i_]; sn, tn = int(round((S_[i_][0] - ds) * 32)), int(round((S_[i_][1] - dt) * 32))
        assert -32768 <= sn < 32768 and -32768 <= tn < 32768
        FLOORFIX.append((r_, i_, int(v[0]), int(v[1]), int(v[2]), int(v[3]), int(v[4]), sn, tn))
# ---------------------------------------------------------------- output
out = dict(rooms=[], portals=NEWPORTALS, b_portal_drop=B_PORTAL_DROP, tiles=GT, edits=EDITS, yedits=YEDITS,
           s_tile_drop=S_TILE_DROP, b_tile_drop=B_TILE_DROP, capmask=CAPMASK, floorfix=FLOORFIX, H=dict(k=kH, ks=KH_ALL, x=(HX0, HX1), z=(HZ0, HZ1), y=FY))
for R in ROOMS:
    org = R.origin(); vbuf = []
    dl, ntri, _ = K.emit(R.mesh.t, org, vbuf); dl += K.cmd(0xb8000000, 0)
    out['rooms'].append(dict(id=R.id, name=R.name, org=org, vtx=K.vtx_bytes(vbuf).hex(), dl=dl.hex(), ntri=ntri, nv=len(vbuf)))
json.dump(out, open(HERE / 'build' / 'sbgen.json', 'w'), indent=0, default=list)
print('rooms', [(r['name'], r['id'], r['ntri'], r['nv']) for r in out['rooms']])
print('tiles', len(GT), 'edits', len(EDITS), 'yedits', len(YEDITS), 'S drop', len(S_TILE_DROP), 'B drop', len(B_TILE_DROP), 'portals new', len(NEWPORTALS), 'B portal drop', B_PORTAL_DROP)
