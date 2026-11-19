# Train v2: generates port/src/port_trainpatch_geo.h : room-54 (green heli transport car) interior.
# v2 design (Rudi 7:22/7:24): green ribbed walls with a rounded wall->roof transition, own animated roof flaps
# (closed until takeoff), granite tile floor 6 tiles across like Natalya's car (room 52), no crates.
# Virtual texture IDs 0xF80.. (port_trainpatch_tex.h).
import struct, math, sys
sys.path.insert(0, '/workspace/ge/train/v1/work')
from bgx import room
RP = (-2723, 197, -21)
pos, vs, dl, sec = room(54)
assert tuple(int(x) for x in pos) == RP and len(vs) == 748
NV0 = len(vs)

XD, XG, XE = -2503, -2531, -2945
ZGN, ZGP = -39, -20
ZN, ZP = -57, -2            # same as Natalya's car floor (0x595): 55 raw = 6 tiles
ZC = -29.5
YF, YGC = 25, 62
XB1, XB2 = -2605, -2851     # bay = ROM roof-box x range
BOXZN, BOXZP = -71, 13
HZN, HZP = (74.0, -59.0), (74.0, 0.0)   # flap hinges (y, z)
HELI = (-2728, -29.5); FLEE = (-2570, -30)
T_TILE, T_TIE, T_HAZ, T_WALL, T_GREEN, T_RIB, T_LENS, T_STRAP, T_DOOR, T_STEEL, T_SIGN, T_BEACON, T_EXT = range(0xF80, 0xF8D)
# loco door (Rudi 11:16): in the far end wall XE (room 55 = the loco lies at x < -2952), opening z LZ0..LZ1, y YF..LY1
LZ0, LZ1, LY1 = -38, -21, 60
LHX, LHZ = XE + 0.5, LZ1    # vertical hinge axis of the leaf (hinge side = z LZ1, handle side = z LZ0)
REP = 35.8                  # wall-plate repeat (raw)

vols = [((XG, XD + 3), (YF, YGC), (ZGN, ZGP)), ((XE, XG), (YF, 75), (ZN, ZP))]
def tri_aabb(tri, box, shrink=0.5):
    c = [(box[i][0] + box[i][1]) / 2 for i in range(3)]
    h = [(box[i][1] - box[i][0]) / 2 - shrink for i in range(3)]
    v = [[p[i] - c[i] for i in range(3)] for p in tri]
    e = [[v[(k + 1) % 3][i] - v[k][i] for i in range(3)] for k in range(3)]
    def sep(ax):
        if all(abs(a) < 1e-9 for a in ax): return False
        p = [sum(vv[i] * ax[i] for i in range(3)) for vv in v]
        r = sum(h[i] * abs(ax[i]) for i in range(3))
        return min(p) > r or max(p) < -r
    for i in range(3):
        ax = [0, 0, 0]; ax[i] = 1
        if sep(ax): return False
    n = [e[0][1] * e[1][2] - e[0][2] * e[1][1], e[0][2] * e[1][0] - e[0][0] * e[1][2], e[0][0] * e[1][1] - e[0][1] * e[1][0]]
    if sep(n): return False
    for i in range(3):
        for k in range(3):
            u = [0, 0, 0]; u[i] = 1
            ax = [u[1] * e[k][2] - u[2] * e[k][1], u[2] * e[k][0] - u[0] * e[k][2], u[0] * e[k][1] - u[1] * e[k][0]]
            if sep(ax): return False
    return True
def W(k): v = vs[k]; return (v[0] + RP[0], v[1] + RP[1], v[2] + RP[2])
def scan(d):
    vb = [None] * 16; tex = None
    for i in range(0, len(d), 8):
        w0, w1 = struct.unpack('>II', d[i:i + 8]); op = w0 >> 24
        if op == 0x04:
            n = ((w0 >> 20) & 0xf) + 1; idx = (w0 >> 16) & 0xf; off = (w1 & 0xffffff) // 16
            for k in range(n): vb[idx + k] = off + k
        elif op == 0xc0: tex = w1 & 0xffff
        elif op == 0xbf:
            yield (i, 0, w0, w1, tex, (vb[((w1 >> 16) & 0xff) // 10], vb[((w1 >> 8) & 0xff) // 10], vb[(w1 & 0xff) // 10]))
        elif op == 0xb1:
            for k in range(4):
                x = (w1 >> (k * 8 + 4)) & 15; y = (w1 >> (k * 8)) & 15; z = (w0 >> (k * 4)) & 15
                if x == 0 and y == 0 and z == 0: continue
                yield (i, k, w0, w1, tex, (vb[x], vb[y], vb[z]))
        elif op == 0xb8: break
removed = []; remtex = {}
for which, d in (('pri', dl), ('sec', sec)):
    for off, slot, w0, w1, tex, (a, b, c) in scan(d):
        T = [W(a), W(b), W(c)]
        why = None
        if tex != 0x3d4 and all(XB2 - 0.5 <= p[0] <= XB1 + 0.5 and p[1] >= 73.5 and BOXZN <= p[2] <= BOXZP for p in T):
            why = 'flap'
        elif any(tri_aabb(T, v) for v in vols):
            why = 'vol'
        elif tex in (0x596, 0x597) and all(p[0] == -2952 and -39 <= p[2] <= -20 and p[1] >= 20 for p in T):
            why = 'lokpanel'   # v4: the recessed end-door panel -> open gangway door to the loco (room 55)
        if why:
            removed.append((which, off, slot, w0, w1, tex, why, T)); remtex[(why, tex)] = remtex.get((why, tex), 0) + 1
print('removed', len(removed), {('%s:%#x' % k): v for k, v in sorted(remtex.items())})
if '-v' in sys.argv:
    for r in removed:
        print(r[6], hex(r[5]), [tuple(round(c, 1) for c in p) for p in r[7]])
# ---------------- lighting ----------------
WARM = (1.0, 0.86, 0.66)
LAMPS = []   # (pos, intensity, radius, colour)
def inbay(x): return XB2 <= x <= XB1
def lamp_light(p, nrm):
    x, y, z = p
    bay = 1.0 if inbay(x) else max(0.0, 1 - min(abs(x - XB1), abs(x - XB2)) / 40.0)
    amb = 0.44 + 0.08 * bay
    dz = min(abs(z - ZN), abs(z - ZP)); dy = abs(y - YF)
    occ = 1 - 0.20 * math.exp(-dz / 4.0) * math.exp(-dy / 5.0) - 0.08 * math.exp(-dy / 2.5)
    if y > 62 and not inbay(x): occ *= 0.93
    r = g = b = 0.0
    for (lp, I, R, col) in LAMPS:
        d = [lp[i] - p[i] for i in range(3)]; dd = math.sqrt(sum(t * t for t in d)) or 1
        lam = max(0.0, sum(d[i] * nrm[i] for i in range(3)) / dd) if nrm else 1.0
        f = I * math.exp(-(dd / R) ** 2) * (0.35 + 0.65 * lam)
        r += f * col[0]; g += f * col[1]; b += f * col[2]
    c = [amb * WARM[0] + r, amb * WARM[1] + g, amb * WARM[2] + b]
    return [max(20, min(255, int(round(255 * v * occ)))) for v in c]

# ---------------- geometry ----------------
# quad: (tex, pts, nrm, uv, emis, flap)   uv: list of (u,v) in repeats, or a function f(x,y,z)->(u,v) applied
# to the ROUNDED vertex positions (so linear mappings stay exactly continuous across quads).
# vn: optional per-vertex normals (smooth lighting across the arc segments); emis: True or a fixed (r,g,b)
quads = []
def Q(tex, p, nrm, uv, emis=False, flap=0, vn=None):
    if tex in (T_SIGN, T_EXT): uv = [(a, 1.0 - b) for a, b in uv]   # the HD picture's rows run the other way (still T9)
    quads.append((tex, list(p), nrm, uv, emis, flap, vn))
def seg(a, b, step):
    n = max(1, int(math.ceil(abs(b - a) / step - 1e-6))); return [a + (b - a) * i / n for i in range(n + 1)]
def uv_wall_x(x, y, z): return (x / REP, 0.0)   # placeholder (t supplied per profile)
def uv_plain(nrm):
    ax = max(range(3), key=lambda i: abs(nrm[i]))
    if ax == 1: return lambda x, y, z: (x / 18., z / 18.)
    if ax == 0: return lambda x, y, z: (z / 18., (120 - y) / 18.)
    return lambda x, y, z: (x / 18., (120 - y) / 18.)
def box(x0, x1, y0, y1, z0, z1, tex, faces='xXyYzZ'):
    F = {'x': ([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], (-1, 0, 0)),
         'X': ([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], (1, 0, 0)),
         'y': ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0)),
         'Y': ([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], (0, 1, 0)),
         'z': ([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], (0, 0, -1)),
         'Z': ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1))}
    for f in faces:
        p, n = F[f]; Q(tex, p, n, uv_plain(n))

# --- lamps (lighting first) ---
LCOL = (1.0, 0.80, 0.54)
ceil_lamps = [-2556, -2584, -2876, -2918]
for x in ceil_lamps: LAMPS.append(((x, 70.0, ZC), 0.60, 32.0, LCOL))
flood_x = [-2667, -2790]
for x in flood_x:
    for zw, s in ((ZN, 1), (ZP, -1)): LAMPS.append(((x, 67.0, zw + 4 * s), 0.62, 46.0, LCOL))
LAMPS.append(((-2516, 58.0, ZC), 0.35, 20.0, LCOL))

# --- floor: granite tiles, EXACTLY 6 whole tiles across the visible floor between the kick plates
# (53/6 raw) and 47 whole rows XG..XE (414/47 raw; square within 0.3%) - no partial rows/columns.
# Vestibule: 3 rows of 28/3. UVs come from the exact (unrounded) grid, so every tile is one full repeat.
FZN, FZP = ZN + 1, ZP - 1
TZ = (FZP - FZN) / 6.0
NROW = 47
TL = (XG - XE) / float(NROW)
def tile_uv(x, y, z):
    u = (XG - x) / TL if x <= XG + 1e-6 else (XG - x) * 3.0 / 28.0
    return (u, (FZP - z) / TZ)
def row_x(k): return (XG - TL * (k + 1), XG - TL * k)       # car tile row k (x0 < x1)
def col_z(c): return (FZP - TZ * (c + 1), FZP - TZ * c)     # tile column c (z0 < z1)
special = []   # (tex, x0, x1, z0, z1) rects on the exact tile grid
HAZ_ROWS = [k for k in range(NROW) if any(row_x(k)[0] < xb < row_x(k)[1] for xb in (XB1, XB2))]
assert HAZ_ROWS == [8, 36], HAZ_ROWS                       # hazard rows straddle the bay ends
for k in HAZ_ROWS:
    a, b = row_x(k); special.append((T_HAZ, a, b, ZN, ZP))
for k in (15, 22, 29):                                       # tie-down tiles around the heli (-2667/-2729/-2791)
    a, b = row_x(k)
    for c in (1, 4):
        special.append((T_TIE, a, b) + col_z(c))
def floor_area(x0, x1, z0, z1):
    xb = {x0, x1}                                  # special (tile-grid) bounds win over the 27-raw strips
    for t, a, b, c, d in special:
        if x0 <= a <= x1: xb.add(a)
        if x0 <= b <= x1: xb.add(b)
    for v in seg(x0, x1, 27):
        if all(abs(v - w) > 0.75 for w in xb): xb.add(v)
    xb = sorted(xb)
    for i in range(len(xb) - 1):
        xa, xc = xb[i], xb[i + 1]; xm = (xa + xc) / 2
        zb = {z0, z1, -30}
        for t, a, b, c, d in special:
            if a < xm < b: zb |= {c, d}
        if any(abs(-30 - v) <= 0.75 for v in zb - {-30}): zb.discard(-30)
        zb = sorted(v for v in zb if z0 <= v <= z1)
        for j in range(len(zb) - 1):
            za, zc_ = zb[j], zb[j + 1]; zm = (za + zc_) / 2
            tex = T_TILE
            for t, a, b, c, d in special:
                if a < xm < b and c < zm < d: tex = t
            P = [(xa, YF, za), (xc, YF, za), (xc, YF, zc_), (xa, YF, zc_)]
            Q(tex, P, (0, 1, 0), [tile_uv(*q) for q in P])
# v4e: finer floor cells around the oil drum (rust stains are vertex colours)
_rx = list(range(-2575, XG, 4)) + [XG]; _rz = list(range(ZN, -32, 4)) + [-33]
for _i in range(len(_rx) - 1):
    for _j in range(len(_rz) - 1): special.append((T_TILE, _rx[_i], _rx[_i + 1], _rz[_j], _rz[_j + 1]))
floor_area(XD - 28, XD, ZGN, ZGP)         # vestibule (XG..XD)
floor_area(XE, XG, ZN, ZP)

# --- vestibule: ribbed walls + flat ceiling (as v1 geometry) ---
def uv_endwall(x, y, z): return (z / REP, (YF - y) / REP)
def uv_sidewall(x, y, z): return (x / REP, (YF - y) / REP)
for z, nz_ in ((ZGN, 1), (ZGP, -1)):
    for xs in [seg(XG, XD, 15)]:
        for i in range(len(xs) - 1):
            for ya, yb in ((YF, 43.5), (43.5, YGC)):
                Q(T_WALL, [(xs[i], ya, z), (xs[i + 1], ya, z), (xs[i + 1], yb, z), (xs[i], yb, z)], (0, 0, nz_), uv_sidewall)
xs = seg(XG, XD, 15); zs = [ZGN, ZC, ZGP]
for i in range(len(xs) - 1):
    for j in range(2):
        Q(T_GREEN, [(xs[i], YGC, zs[j]), (xs[i + 1], YGC, zs[j]), (xs[i + 1], YGC, zs[j + 1]), (xs[i], YGC, zs[j + 1])], (0, -1, 0), uv_plain((0, -1, 0)))

# --- car profile: wall -> 8-segment arc (radius ~13, directions strictly turning on the integer grid)
# -> low gable to the ridge (non-bay); bay walls go up to the hinge. Smooth vertex normals hide the facets.
NB = [(0, 25), (0, 42), (0, 57), (1, 60), (2, 62), (4, 65), (5, 66), (8, 68), (10, 69), (13, 70), (27.5, 74)]
BAY = [(0, 25), (0, 42), (0, 60), (0, 72), (-2, 74)]
def prof_pts(P, zw, s):          # -> list of (z, y, arclen)
    out = []; L = 0.0
    for i, (d, y) in enumerate(P):
        if i: L += math.hypot(d - P[i - 1][0], y - P[i - 1][1])
        out.append((zw + s * d, y, L))
    return out
def seg_n(pp, k, s):
    (za, ya, La), (zb, yb, Lb) = pp[k], pp[k + 1]
    dz, dy = zb - za, yb - ya; L = math.hypot(dz, dy)
    return (0, -abs(dz) / L, s * dy / L)
def prof_vn(pp, s, ridge):
    ns = [seg_n(pp, k, s) for k in range(len(pp) - 1)]
    out = []
    for k in range(len(pp)):
        if k == 0: n = ns[0]
        elif k == len(pp) - 1: n = (0, -1.0, 0) if ridge else ns[-1]
        else: n = tuple(ns[k - 1][i] + ns[k][i] for i in range(3))
        L = math.sqrt(sum(t * t for t in n)); out.append(tuple(t / L for t in n))
    return out
def surface(tex, x0, x1, P, zw, s, step=25, smooth=False):
    pp = prof_pts(P, zw, s); xs = seg(x0, x1, step)
    vn = prof_vn(pp, s, True) if smooth else None
    for k in range(len(pp) - 1):
        (za, ya, La), (zb, yb, Lb) = pp[k], pp[k + 1]
        # inward normal: perpendicular to the segment, pointing to the car centre / down
        dz, dy = zb - za, yb - ya; L = math.hypot(dz, dy)
        n = (0, -abs(dz) / L, s * dy / L)
        both = (P[k + 1][0] < P[k][0])          # outward chamfer: emit both sides
        for i in range(len(xs) - 1):
            P4 = [(xs[i], ya, za), (xs[i + 1], ya, za), (xs[i + 1], yb, zb), (xs[i], yb, zb)]
            uv = [(xs[i] / REP, -La / REP), (xs[i + 1] / REP, -La / REP), (xs[i + 1] / REP, -Lb / REP), (xs[i] / REP, -Lb / REP)]
            Q(tex, P4, n, uv, vn=[vn[k], vn[k], vn[k + 1], vn[k + 1]] if vn else None)
            if both: Q(tex, P4, (0, -n[1], -n[2]), uv)
for zw, s in ((ZN, 1), (ZP, -1)):
    surface(T_WALL, XB1, XG, NB, zw, s, smooth=True)
    surface(T_WALL, XE, XB2, NB, zw, s, smooth=True)
    surface(T_WALL, XB2, XB1, BAY, zw, s, step=41)
def nb_h(z):
    d = min(z - ZN, ZP - z)
    for k in range(len(NB) - 1):
        if NB[k][0] <= d <= NB[k + 1][0] and NB[k + 1][0] > NB[k][0]:
            t = (d - NB[k][0]) / (NB[k + 1][0] - NB[k][0]); return NB[k][1] + t * (NB[k + 1][1] - NB[k][1])
    return NB[-1][1]
NBZ = sorted({ZN + d for d, y in NB} | {ZP - d for d, y in NB})
def endwall(x, nx, door, hole=None):
    zs = sorted(set(NBZ) | ({ZGN, ZGP} if door else set()) | (set(hole[:2]) if hole else set()))
    for i in range(len(zs) - 1):
        za, zb = zs[i], zs[i + 1]; zm = (za + zb) / 2
        y0 = YGC if (door and ZGN < zm < ZGP) else YF
        if hole and hole[0] < zm < hole[1]: y0 = hole[2]
        ha, hb = nb_h(za), nb_h(zb)
        ym_a, ym_b = (y0 + ha) / 2, (y0 + hb) / 2
        for (a0, b0, a1, b1) in ((y0, y0, ym_a, ym_b), (ym_a, ym_b, ha, hb)):
            Q(T_WALL, [(x, a0, za), (x, b0, zb), (x, b1, zb), (x, a1, za)], (nx, 0, 0), uv_endwall)
endwall(XG, -1, True)
endwall(XE, +1, False, (LZ0, LZ1, LY1))

# --- loco door: riveted steel leaf in a heavy riveted frame (closed + locked; built so it can swing open later) ---
FW = 2                                   # frame width = rib width (RW)
def frontq(tex, x, z0, z1, y0, y1, uvf, fl=0):
    Q(tex, [(x, y0, z1), (x, y0, z0), (x, y1, z0), (x, y1, z1)], (1, 0, 0), uvf, flap=fl)
def lbox(x0, x1, y0, y1, z0, z1, tex, faces, fl):
    for f in faces:
        n = {'x': (-1, 0, 0), 'X': (1, 0, 0), 'y': (0, -1, 0), 'Y': (0, 1, 0), 'z': (0, 0, -1), 'Z': (0, 0, 1)}[f]
        before = len(quads); box(x0, x1, y0, y1, z0, z1, tex, faces=f)
        for i in range(before, len(quads)): quads[i] = quads[i][:5] + (fl,) + quads[i][6:]
# frame: jambs + header, 2 proud, T_RIB face (same rivets/pitch as the car's frames), green sides
for z0, z1 in ((LZ0 - FW, LZ0), (LZ1, LZ1 + FW)):
    frontq(T_RIB, XE + FW, z0, z1, YF, LY1 + FW, lambda x, y, z, z0=z0: ((z - z0) / FW, (LY1 + FW - y) / 5.0))
    for zz, nz_ in ((z0, -1), (z1, 1)):
        Q(T_GREEN, [(XE, YF, zz), (XE + FW, YF, zz), (XE + FW, LY1 + FW, zz), (XE, LY1 + FW, zz)], (0, 0, nz_), uv_plain((0, 0, nz_)))
frontq(T_RIB, XE + FW, LZ0, LZ1, LY1, LY1 + FW, lambda x, y, z: ((LY1 + FW - y) / FW, (z - LZ0) / 5.0))
Q(T_GREEN, [(XE, LY1 + FW, LZ0 - FW), (XE + FW, LY1 + FW, LZ0 - FW), (XE + FW, LY1 + FW, LZ1 + FW), (XE, LY1 + FW, LZ1 + FW)], (0, 1, 0), uv_plain((0, 1, 0)))
Q(T_GREEN, [(XE, LY1, LZ0), (XE + FW, LY1, LZ0), (XE + FW, LY1, LZ1), (XE, LY1, LZ1)], (0, -1, 0), uv_plain((0, -1, 0)))
# sill (tread plate across the opening, in front of the leaf)
box(XE + 1, XE + 3, YF, YF + 1, LZ0, LZ1, T_STEEL, faces='XYzZ')
# hinge knuckles on the jamb (static)
for y0 in (29, 51):
    box(XE + FW, XE + FW + 1, y0, y0 + 4, LZ1 - 1, LZ1 + 1, T_STEEL, faces='XyYzZ')
# leaf (group 'L': front 2x4 quads for smooth lamp light, back + edges for later opening)
DL_ = 'L'
zl = [LZ0, -30, LZ1]; yl = [YF, 34, 42, 51, LY1]
uvl = lambda x, y, z: ((LZ1 - z) / float(LZ1 - LZ0), (LY1 - y) / ((LY1 - YF) / 2.0))
for i in range(2):
    for j in range(4):
        frontq(T_DOOR, XE + 1, zl[i], zl[i + 1], yl[j], yl[j + 1], uvl, fl=DL_)
lbox(XE, XE + 1, YF, LY1, LZ0, LZ1, T_GREEN, 'xyYzZ', DL_)
# leaf hardware (moves with the leaf): hinge straps, kick plate, lock case + lever handle
for y0 in (30, 52):
    lbox(XE + 1, XE + 2, y0, y0 + 2, LZ1 - 6, LZ1, T_STEEL, 'XyYz', DL_)
lbox(XE + 1, XE + 2, YF + 1, YF + 4, LZ0 + 1, LZ1 - 1, T_STEEL, 'XYzZ', DL_)
lbox(XE + 1, XE + 2, 37, 47, LZ0 + 1, LZ0 + 4, T_STEEL, 'XyYzZ', DL_)
lbox(XE + 2, XE + 3, 41, 43, LZ0 + 2, LZ0 + 3, T_STEEL, 'XyYzZ', DL_)      # spindle boss
lbox(XE + 3, XE + 4, 41, 42, LZ0 + 2, LZ0 + 8, T_STEEL, 'xXyYzZ', DL_)     # lever, points to the hinge side

# --- roof flaps: full slabs in the ROM open pose; animated closed->open around the hinges ---
FL = {'N': dict(H=HZN, I=[(74, -59), (82, -62), (104, -63)], O=[(74, -66), (82, -69), (104, -70)], s=-1, tipz=-29.0),
      'P': dict(H=HZP, I=[(74, 0), (82, 3), (104, 4)], O=[(74, 7), (82, 11), (104, 12)], s=1, tipz=-30.0)}
def rot(p, H, a):
    dy, dz = p[0] - H[0], p[1] - H[1]; c, s_ = math.cos(a), math.sin(a)
    return (H[0] + dy * c - dz * s_, H[1] + dy * s_ + dz * c)
for key, f in FL.items():
    H = f['H']; I2 = f['I'][2]
    L = math.hypot(I2[0] - H[0], I2[1] - H[1]); dz = f['tipz'] - H[1]
    tgt = (math.sqrt(L * L - dz * dz), dz)
    f['ang'] = math.atan2(tgt[1], tgt[0]) - math.atan2(I2[1] - H[1], I2[0] - H[0])
    f['Ic'] = [rot(p, H, f['ang']) for p in f['I']]
    f['Oc'] = [rot(p, H, f['ang']) for p in f['O']]
    print('flap', key, 'closed angle %.1f deg' % math.degrees(f['ang']), 'inner closed', [(round(a, 1), round(b, 1)) for a, b in f['Ic']],
          'outer tip', [round(v, 1) for v in f['Oc'][2]])
V4B_ROMFLAP = True   # v4b: roof flaps look like the ROM roof box from outside (ROM textures/uvs/shades)
def romshade(p):
    x, y, z = p
    if y < 100: return (27, 27, 27)
    v = int(round(27 + 93 * (x - XB2) / float(XB1 - XB2))); return (v, v, v)
def flap(key):
    f = FL[key]; sid = 1 if key == 'P' else -1
    I, O = f['I'], f['O']; xs = seg(XB2, XB1, 41)
    def strip(A, B, nrm_closed_dir, tex, vrep):
        La = 0.0
        for k in range(len(A) - 1):
            (ya, za), (yb, zb) = A[k], A[k + 1]; Lb = La + math.hypot(yb - ya, zb - za)
            n = (0, 0.0, 0.0)
            for i in range(len(xs) - 1):
                P4 = [(xs[i], ya, za), (xs[i + 1], ya, za), (xs[i + 1], yb, zb), (xs[i], yb, zb)]
                uv = [(xs[i] / REP, La / vrep), (xs[i + 1] / REP, La / vrep), (xs[i + 1] / REP, Lb / vrep), (xs[i] / REP, Lb / vrep)]
                Q(tex, P4, nrm_closed_dir(ya, za, yb, zb), uv, flap=sid)
            La = Lb
    # inner face: normal toward the opening (open pose); outer face: away
    def n_in(ya, za, yb, zb):
        dy, dz = yb - ya, zb - za; L = math.hypot(dy, dz); n = (0, -dz / L, dy / L)
        return n if n[2] * (-f['s']) > 0 else (0, -n[1], -n[2])
    def n_out(ya, za, yb, zb):
        n = n_in(ya, za, yb, zb); return (0, -n[1], -n[2])
    strip(I, I, n_in, T_WALL, REP)
    if not V4B_ROMFLAP:
        strip(O, O, n_out, T_WALL, REP)
    else:
        # v4b (exterior = ROM): outer face in the ROM roof-box skin 0x592 with the ROM's own s/t
        # (s = 1547 + 21.24/unit along x, t 861..929 on the lower strip, 771..931 on the upper one)
        # and the ROM's grey vertex shades; seen from inside the car nothing changes.
        TROM = [(861, 929), (771, 931)]
        for k in range(len(O) - 1):
            (ya, za), (yb, zb) = O[k], O[k + 1]
            for i in range(len(xs) - 1):
                P4 = [(xs[i], ya, za), (xs[i + 1], ya, za), (xs[i + 1], yb, zb), (xs[i], yb, zb)]
                su = lambda x: (1547 + (x - XB2) * (6771 - 1547) / float(XB1 - XB2)) / 1024.0
                ta, tb = TROM[k][0] / 1024.0, TROM[k][1] / 1024.0
                uv = [(su(xs[i]), ta), (su(xs[i + 1]), ta), (su(xs[i + 1]), tb), (su(xs[i]), tb)]
                Q(0x592, P4, n_out(ya, za, yb, zb), uv, emis=[romshade(p) for p in P4], flap=sid)
    capt = 0x12b if V4B_ROMFLAP else T_GREEN
    for (A, B, ny) in ((I[2], O[2], 1), (I[0], O[0], -1)):           # top / bottom caps
        for i in range(len(xs) - 1):
            P4 = [(xs[i], A[0], A[1]), (xs[i + 1], A[0], A[1]), (xs[i + 1], B[0], B[1]), (xs[i], B[0], B[1])]
            if V4B_ROMFLAP:
                Q(capt, P4, (0, ny, 0), [((x_ - XB2) * 60.3 / 1024.0, t_) for (x_, t_) in ((xs[i], 0), (xs[i + 1], 0), (xs[i + 1], 0.43), (xs[i], 0.43))],
                  emis=[romshade(p) for p in P4], flap=sid)
            else:
                Q(T_GREEN, P4, (0, ny, 0), [(xs[i] / 18., 0), (xs[i + 1] / 18., 0), (xs[i + 1] / 18., 7 / 18.), (xs[i] / 18., 7 / 18.)], flap=sid)
    for x, nx in ((XB1, 1), (XB2, -1)):                               # end caps
        La = 0.0
        for k in range(2):
            P4 = [(x, I[k][0], I[k][1]), (x, I[k + 1][0], I[k + 1][1]), (x, O[k + 1][0], O[k + 1][1]), (x, O[k][0], O[k][1])]
            Lb = La + math.hypot(I[k + 1][0] - I[k][0], I[k + 1][1] - I[k][1])
            if V4B_ROMFLAP:
                Q(capt, P4, (nx, 0, 0), [(-La * 90 / 1024.0, 0), (-Lb * 90 / 1024.0, 0), (-Lb * 90 / 1024.0, 0.61), (-La * 90 / 1024.0, 0.61)],
                  emis=[romshade(p) for p in P4], flap=sid)
            else:
                Q(T_GREEN, P4, (nx, 0, 0), [(p[2] / 18., (120 - p[1]) / 18.) for p in P4], flap=sid)
            La = Lb
flap('N'); flap('P')
# headers at the bay ends: between the non-bay tunnel profile (below) and the closed flap underside (+1, above)
def header(x, nx):
    top = [(HZN[1], HZN[0])] + [(z, y + 1.0) for (y, z) in FL['N']['Ic'][1:]]
    topP = [(HZP[1], HZP[0])] + [(z, y + 1.0) for (y, z) in FL['P']['Ic'][1:]]
    top = sorted(top + topP)
    def top_h(z):
        for k in range(len(top) - 1):
            if top[k][0] <= z <= top[k + 1][0]:
                t = (z - top[k][0]) / ((top[k + 1][0] - top[k][0]) or 1); return top[k][1] + t * (top[k + 1][1] - top[k][1])
        return top[-1][1]
    def low_h(z):
        if z < ZN: return 72 + (ZN - z) / 2 * 2      # chamfer (ZN,72)->(-59,74)
        if z > ZP: return 72 + (z - ZP) / 2 * 2
        return nb_h(z)
    zs = sorted(set([HZN[1], HZP[1], ZN, ZP] + NBZ + [z for z, y in top]))
    for i in range(len(zs) - 1):
        za, zb = zs[i], zs[i + 1]
        P4 = [(x, low_h(za), za), (x, low_h(zb), zb), (x, top_h(zb), zb), (x, top_h(za), za)]
        if P4[3][1] - P4[0][1] < 0.05 and P4[2][1] - P4[1][1] < 0.05: continue
        Q(T_WALL, P4, (nx, 0, 0), uv_endwall)
header(XB1, -1); header(XB2, 1)

# --- frames: heavy U-ribs following the profile (non-bay) and vertical ribs on the bay walls ---
RW, RD = 2, 2
def frame(x, P, zw, s, top_closed=True):
    pp = prof_pts(P, zw, s); vn = prof_vn(pp, s, P[-1][0] > 20)
    for k in range(len(pp) - 1):
        (za, ya, La), (zb, yb, Lb) = pp[k], pp[k + 1]
        dz, dy = zb - za, yb - ya; L = math.hypot(dz, dy)
        n = (0, -abs(dz) / L, s * dy / L)
        o = lambda zz, yy: (zz + n[2] * RD, yy + n[1] * RD)
        (fza, fya), (fzb, fyb) = o(za, ya), o(zb, yb)
        x0, x1 = x - RW / 2, x + RW / 2
        Q(T_RIB, [(x0, fya, fza), (x1, fya, fza), (x1, fyb, fzb), (x0, fyb, fzb)], n, [(0, La / 5), (1, La / 5), (1, Lb / 5), (0, Lb / 5)],
          vn=[vn[k], vn[k], vn[k + 1], vn[k + 1]])
        for xx, nx in ((x0, -1), (x1, 1)):
            Q(T_GREEN, [(xx, ya, za), (xx, yb, zb), (xx, fyb, fzb), (xx, fya, fza)], (nx, 0, 0), uv_plain((nx, 0, 0)))
for x in (-2568, -2897):
    for zw, s in ((ZN, 1), (ZP, -1)):
        frame(x, NB, zw, s)
for x in (-2646, -2687, -2728, -2769, -2810):
    for zw, s in ((ZN, 1), (ZP, -1)):
        frame(x, [(0, 25), (0, 50), (0, 72)], zw, s)
        za, zb = sorted((zw, zw + RD * s))
        Q(T_GREEN, [(x - 1, 72, za), (x + 1, 72, za), (x + 1, 72, zb), (x - 1, 72, zb)], (0, 1, 0), uv_plain((0, 1, 0)))
# kick plate along the floor (all walls of the car), 3 raw high, 1 raw proud
for x0, x1 in ((XE, XG),):
    for zw, s in ((ZN, 1), (ZP, -1)):
        zf = zw + s
        for xs_ in [seg(x0, x1, 60)]:
            for i in range(len(xs_) - 1):
                Q(T_GREEN, [(xs_[i], YF, zf), (xs_[i + 1], YF, zf), (xs_[i + 1], YF + 3, zf), (xs_[i], YF + 3, zf)], (0, 0, s), uv_plain((0, 0, s)))
                za, zb = sorted((zw, zf))
                Q(T_GREEN, [(xs_[i], YF + 3, za), (xs_[i + 1], YF + 3, za), (xs_[i + 1], YF + 3, zb), (xs_[i], YF + 3, zb)], (0, 1, 0), uv_plain((0, 1, 0)))

# --- lamp fixtures (v4, Rudi 17:44: fully rectangular + enclosed) ---
# ceiling lamps: closed steel housing reaching into the gable (top hidden above the ceiling), a bezel ring
# at the bottom and the lens recessed 1 raw into it (4 inner walls) - no open sides, no gaps.
def lens_recess(x0, x1, z0, z1, yb, depth):
    """bottom-facing recessed lens: bezel ring is drawn by the caller; inner walls yb..yb+depth, lens at yb+depth"""
    for (P, n) in (([(x0, yb, z0), (x0, yb, z1), (x0, yb + depth, z1), (x0, yb + depth, z0)], (1, 0, 0)),
                   ([(x1, yb, z1), (x1, yb, z0), (x1, yb + depth, z0), (x1, yb + depth, z1)], (-1, 0, 0)),
                   ([(x1, yb, z0), (x0, yb, z0), (x0, yb + depth, z0), (x1, yb + depth, z0)], (0, 0, 1)),
                   ([(x0, yb, z1), (x1, yb, z1), (x1, yb + depth, z1), (x0, yb + depth, z1)], (0, 0, -1))):
        Q(T_STEEL, P, n, uv_plain(n))
    Q(T_LENS, [(x0, yb + depth, z0), (x1, yb + depth, z0), (x1, yb + depth, z1), (x0, yb + depth, z1)], (0, -1, 0),
      [(0, 0), (1, 0), (1, 1), (0, 1)], emis=True)
for x in ceil_lamps:      # at the ridge (rounded z = -30)
    top = int(math.ceil(max(nb_h(-34), nb_h(-26)))) + 1
    box(x - 4, x + 4, 70, top, -34, -26, T_STEEL, faces='xXzZ')
    for P in ([(x - 4, 70, -34), (x + 4, 70, -34), (x + 3, 70, -33), (x - 3, 70, -33)],
              [(x + 4, 70, -34), (x + 4, 70, -26), (x + 3, 70, -27), (x + 3, 70, -33)],
              [(x + 4, 70, -26), (x - 4, 70, -26), (x - 3, 70, -27), (x + 3, 70, -27)],
              [(x - 4, 70, -26), (x - 4, 70, -34), (x - 3, 70, -33), (x - 3, 70, -27)]):
        Q(T_STEEL, P, (0, -1, 0), uv_plain((0, -1, 0)))
    lens_recess(x - 3, x + 3, -33, -27, 70, 1)
for x in flood_x:         # hangar floods on the bay walls: closed rectangular box, recessed flat lens
    for zw, s in ((ZN, 1), (ZP, -1)):
        zf = zw + 4 * s; zl = zw + 3 * s
        za, zb = sorted((zw, zf))
        box(x - 4, x + 4, 62, 71, za, zb, T_STEEL, faces='xXyY')
        ring = [((x - 4, 62), (x + 4, 62), (x + 3, 63), (x - 3, 63)), ((x + 4, 62), (x + 4, 71), (x + 3, 70), (x + 3, 63)),
                ((x + 4, 71), (x - 4, 71), (x - 3, 70), (x + 3, 70)), ((x - 4, 71), (x - 4, 62), (x - 3, 63), (x - 3, 70))]
        for R4 in ring:
            Q(T_STEEL, [(a, b, zf) for a, b in R4], (0, 0, s), uv_plain((0, 0, s)))
        for (P, n) in (([(x - 3, 63, zf), (x - 3, 70, zf), (x - 3, 70, zl), (x - 3, 63, zl)], (1, 0, 0)),
                       ([(x + 3, 63, zf), (x + 3, 63, zl), (x + 3, 70, zl), (x + 3, 70, zf)], (-1, 0, 0)),
                       ([(x - 3, 63, zf), (x - 3, 63, zl), (x + 3, 63, zl), (x + 3, 63, zf)], (0, 1, 0)),
                       ([(x - 3, 70, zf), (x + 3, 70, zf), (x + 3, 70, zl), (x - 3, 70, zl)], (0, -1, 0))):
            Q(T_STEEL, P, n, uv_plain(n))
        Q(T_LENS, [(x - 3, 63, zl), (x + 3, 63, zl), (x + 3, 70, zl), (x - 3, 70, zl)], (0, 0, s),
          [(0, 1), (1, 1), (1, 0), (0, 0)], emis=True)
# v4: gangway door reveal XE -> XG2 (the ROM end face, -2952) and a steel frame around it on the outer face
XG2 = -2952
Q(T_GREEN, [(XE, YF, LZ0), (XG2, YF, LZ0), (XG2, LY1, LZ0), (XE, LY1, LZ0)], (0, 0, 1), uv_plain((0, 0, 1)))
Q(T_GREEN, [(XG2, YF, LZ1), (XE, YF, LZ1), (XE, LY1, LZ1), (XG2, LY1, LZ1)], (0, 0, -1), uv_plain((0, 0, -1)))
Q(T_GREEN, [(XG2, LY1, LZ0), (XG2, LY1, LZ1), (XE, LY1, LZ1), (XE, LY1, LZ0)], (0, -1, 0), uv_plain((0, -1, 0)))
Q(T_STEEL, [(XG2, YF, LZ1), (XG2, YF, LZ0), (XE + 1, YF, LZ0), (XE + 1, YF, LZ1)], (0, 1, 0), uv_plain((0, 1, 0)))
for (z0, z1, y0, y1) in ((-39, LZ0, 20, 67), (LZ1, -20, 20, 67), (LZ0, LZ1, LY1, 67), (LZ0, LZ1, 20, YF)):
    Q(T_STEEL, [(XG2, y0, z1), (XG2, y0, z0), (XG2, y1, z0), (XG2, y1, z1)], (-1, 0, 0), uv_plain((-1, 0, 0)))
# --- straps hanging on the bay walls (between the ribs) ---
for x in (-2708, -2749):
    for zw, s in ((ZN, 1), (ZP, -1)):
        zf = zw + s; w = 1.0
        y0, y1 = 31.0, 63.0; L = (y1 - y0) / 3.0
        if s > 0: P = [(x + w, y0, zf), (x - w, y0, zf), (x - w, y1, zf), (x + w, y1, zf)]
        else: P = [(x - w, y0, zf), (x + w, y0, zf), (x + w, y1, zf), (x - w, y1, zf)]
        Q(T_STRAP, P, (0, 0, s), [(0, L), (1, L), (1, 0), (0, 0)])
        za, zb = sorted((zw, zw + 2 * s))
        box(x - 1, x + 1, y1, y1 + 2, za, zb, T_GREEN, faces='xXyY' + ('Z' if s > 0 else 'z'))
# --- extras (Rudi 12:07 "was du meinst was auch mega waere"): nothing on the open floor ---
# (1) two red rotating warning beacons under the ridge at the bay ends (C spins them during the take-off:
#     the lens vertices + a red sweep over every surface vertex nearby, kTpR54Glow)
BEACONS = [(XB1 + 8, -30), (XB2 - 8, -30)]
BEAC_Y0, BEAC_Y1 = 66, 71
OCT = [(1, 3), (3, 1), (3, -1), (1, -3), (-1, -3), (-3, -1), (-3, 1), (-1, 3)]   # (dx, dz), r ~3.2
LENS_COL = (92, 74, 72)   # v4f: a touch of red in the closed lens (was 78,78,78)
for bi, (bx, bz) in enumerate(BEACONS):
    box(bx - 4, bx + 4, BEAC_Y1, 74, bz - 4, bz + 4, T_STEEL, faces='xXyzZ')        # base plate on the ridge
    box(bx - 1, bx + 1, BEAC_Y0 - 1, BEAC_Y0, bz - 1, bz + 1, T_STEEL, faces='xXyzZ')  # bottom nut
    for k in range(8):
        (ax, az), (cx, cz) = OCT[k], OCT[(k + 1) % 8]
        mx, mz = (ax + cx) / 2.0, (az + cz) / 2.0; L = math.hypot(mx, mz)
        P = [(bx + ax, BEAC_Y0, bz + az), (bx + cx, BEAC_Y0, bz + cz), (bx + cx, BEAC_Y1, bz + cz), (bx + ax, BEAC_Y1, bz + az)]
        Q(T_BEACON, P, (mx / L, 0, mz / L), [(k / 8.0 * 2, 1), ((k + 1) / 8.0 * 2, 1), ((k + 1) / 8.0 * 2, 0), (k / 8.0 * 2, 0)],
          emis=LENS_COL, flap=('G', bi))
    cap = [(bx + dx, BEAC_Y0, bz + dz) for dx, dz in OCT]
    for ids in ((0, 1, 2, 3), (0, 3, 4, 7), (7, 4, 5, 6)):
        P = [cap[i] for i in ids]
        Q(T_BEACON, P, (0, -1, 0), [((p[0] - bx) / 8.0 + 0.5, (p[2] - bz) / 8.0 + 0.5) for p in P], emis=LENS_COL, flap=('G', bi))
# (2) stencilled Cyrillic sign plates (atlas T_SIGN: 4 bands of 4:1), riveted, 1 raw proud
def plate_side(band, x0, x1, y0, y1, zw, s):
    zf = zw + s
    v0, v1 = band / 4.0 + 0.004, (band + 1) / 4.0 - 0.004
    if s > 0: P = [(x0, y0, zf), (x1, y0, zf), (x1, y1, zf), (x0, y1, zf)]; uv = [(0, v1), (1, v1), (1, v0), (0, v0)]
    else: P = [(x1, y0, zf), (x0, y0, zf), (x0, y1, zf), (x1, y1, zf)]; uv = [(0, v1), (1, v1), (1, v0), (0, v0)]
    Q(T_SIGN, P, (0, 0, s), uv)
    za, zb = sorted((zw, zf))
    box(x0, x1, y0, y1, za, zb, T_STEEL, faces='xXyY')
def plate_end(band, x, nx, z0, z1, y0, y1):
    xf = x + nx
    v0, v1 = band / 4.0 + 0.004, (band + 1) / 4.0 - 0.004
    if nx < 0: P = [(xf, y0, z0), (xf, y0, z1), (xf, y1, z1), (xf, y1, z0)]   # viewer faces +x: right = +z
    else: P = [(xf, y0, z1), (xf, y0, z0), (xf, y1, z0), (xf, y1, z1)]
    Q(T_SIGN, P, (nx, 0, 0), [(0, v1), (1, v1), (1, v0), (0, v0)])
    xa, xb = sorted((x, xf))
    box(xa, xb, y0, y1, z0, z1, T_STEEL, faces='yYzZ')
plate_end(0, XG, -1, -40, -20, 63, 68)              # above door 348: "ВАГОН № 54"
plate_side(1, -2810 + 4, -2769 - 4, 44, 52, ZN, 1)     # bay wall ZN: ОГНЕОПАСНО / НЕ КУРИТЬ
plate_side(2, -2683, -2650, 44, 52, ZP, -1)   # bay wall ZP: ОСТОРОЖНО ВИНТ
# (3) wall fire extinguisher next to the entrance (ZP wall, between door end and the first U-rib)
EXX, EXZ = -2556, -6
plate_side(3, EXX - 6, EXX + 6, 50, 53, ZP, -1)        # "ОГНЕТУШИТЕЛЬ"
EOCT = [(1, 2), (2, 1), (2, -1), (1, -2), (-1, -2), (-2, -1), (-2, 1), (-1, 2)]
EY0, EY1 = 31, 42
for k in range(8):
    (ax, az), (cx, cz) = EOCT[k], EOCT[(k + 1) % 8]
    mx, mz = (ax + cx) / 2.0, (az + cz) / 2.0; L = math.hypot(mx, mz)
    P = [(EXX + ax, EY0, EXZ + az), (EXX + cx, EY0, EXZ + cz), (EXX + cx, EY1, EXZ + cz), (EXX + ax, EY1, EXZ + az)]
    Q(T_EXT, P, (mx / L, 0, mz / L), [(k / 8.0, 1), ((k + 1) / 8.0, 1), ((k + 1) / 8.0, 0), (k / 8.0, 0)])
top = [(EXX + dx, EY1, EXZ + dz) for dx, dz in EOCT]
for ids in ((0, 1, 2, 3), (0, 3, 4, 7), (7, 4, 5, 6)):
    P = [top[i] for i in ids]; Q(T_EXT, P, (0, 1, 0), [(0.02, 0.02)] * 4)
box(EXX - 1, EXX + 1, EY1, EY1 + 2, EXZ - 1, EXZ + 1, T_STEEL, faces='xXYzZ')   # valve
box(EXX - 1, EXX + 3, EY1 + 2, EY1 + 3, EXZ - 1, EXZ, T_STEEL, faces='xXyYzZ')   # lever
box(EXX - 3, EXX - 2, 33, EY1 + 1, EXZ + 2, EXZ + 3, T_STEEL, faces='xXyYz')        # hose down the side
box(EXX - 3, EXX + 3, 30, 31, EXZ - 2, ZP - 1, T_STEEL, faces='xXyYz')          # bracket shelf
box(EXX - 3, EXX + 3, 38, 39, EXZ + 2, ZP - 1, T_STEEL, faces='xXyYz')          # strap
holes = [(XE, XE + 18, LZ1, LZ1 + 4)]   # v4: swept/open loco door leaf (hinge side)
# ======================= v4e: hydraulic hatch rams, oil drum + rust, tool board, cables =======================
def R(p): return tuple(int(round(c)) for c in p)
def nz(n):
    L = math.sqrt(sum(t * t for t in n)) or 1; return tuple(t / L for t in n)
def tint(P, nrm, k):
    out = []
    for p in P:
        c = lamp_light(R(p), nz(nrm)); out.append(tuple(max(8, min(255, int(round(c[i] * k[i])))) for i in range(3)))
    return out
def QT(tex, P, nrm, k, uv=None, flap=0):
    Q(tex, P, nrm, uv if uv is not None else uv_plain(nrm), emis=tint(P, nrm, k), flap=flap)
def tbox(x0, x1, y0, y1, z0, z1, tex, k, faces='xXyYzZ'):
    F = {'x': ([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], (-1, 0, 0)),
         'X': ([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], (1, 0, 0)),
         'y': ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0)),
         'Y': ([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], (0, 1, 0)),
         'z': ([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], (0, 0, -1)),
         'Z': ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1))}
    for f in faces:
        p, n = F[f]; QT(tex, p, n, k)
def cround(v): return int(v + 0.5) if v >= 0 else -int(-v + 0.5)       # = tpRound (C)
T_ENAM, T_PIPE, T_RUB, T_RED = 0xF94, 0xF96, 0xF9C, 0xFA2
K_STEEL = (1.0, 1.0, 1.0); K_ROD = (2.1, 2.15, 2.25); K_CYL = (1.45, 1.6, 1.35)

# (1) hydraulic rams: cylinder pivots on a wall gusset at B, the rod eye is pinned to a lug on the hatch's
# inner face; C (tpFlapTick) re-places the cylinder top ring / rod rings from the hatch angle every update.
ARM_X = [-2625, -2831]
ARM_B, ARM_D, ARM_OFF, ARM_LC, ARM_LR = (59.0, -51.0), 4.0, 4.0, 11.5, 11.5
def lug_local(I, d, off, side):
    for k in range(2):
        a, b = I[k], I[k + 1]; l = math.hypot(b[0] - a[0], b[1] - a[1])
        if d <= l or k == 1:
            t = d / l; p = (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
            ny, nz_ = -(b[1] - a[1]) / l, (b[0] - a[0]) / l
            if nz_ * (-side) < 0: ny, nz_ = -ny, -nz_          # towards the car centre
            return (p[0] + ny * off, p[1] + nz_ * off)
        d -= l
ARMS = []   # (x, side, (by, bz), (ty, tz) open, ang)
for key in ('N', 'P'):
    f = FL[key]; s = f['s']
    B = ARM_B if key == 'N' else (ARM_B[0], -59.0 - ARM_B[1])
    T = lug_local(f['I'], ARM_D, ARM_OFF, s)
    for ax in ARM_X: ARMS.append((ax, s, B, T, f['ang'], f['H']))
def arm_axis(arm, o):
    ax, s, B, T0, ang, H = arm
    T = rot(T0, H, ang * (1 - o)); d = (T[0] - B[0], T[1] - B[1]); L = math.hypot(*d); d = (d[0] / L, d[1] / L)
    return {0: B, 1: (B[0] + d[0] * ARM_LC, B[1] + d[1] * ARM_LC), 2: (T[0] - d[0] * ARM_LR, T[1] - d[1] * ARM_LR), 3: T}, L
for o in (0.0, 1.0):
    for a in ARMS:
        _, L = arm_axis(a, o); assert ARM_LR + 1 <= L + 1e-6 and L <= ARM_LC + ARM_LR - 2 + 1e-6, (o, L)
CYL8 = [(1, 2), (2, 1), (2, -1), (1, -2), (-1, -2), (-2, -1), (-2, 1), (-1, 2)]
ROD4 = [(1, 0), (0, -1), (-1, 0), (0, 1)]
ARMV_TAG = lambda ai, kind, oz: ('A', ai, kind, oz)
def ringpt(ai, kind, ox, oz):
    ax_ = ARMS[ai][0]; c, _ = arm_axis(ARMS[ai], 1.0); y, z = c[kind]
    return (ax_ + ox, cround(y - RP[1]) + RP[1], cround(z - RP[2]) + RP[2] + oz)
for ai, arm in enumerate(ARMS):
    ax_, s, B, T0, ang, H = arm
    # cylinder: 8 sides between the static bottom ring (kind 0) and the moving top ring (kind 1)
    for kind_a, kind_b, xsec, tex, k in ((0, 1, CYL8, T_STEEL, K_CYL), (2, 3, ROD4, T_STEEL, K_ROD)):
        n = len(xsec)
        for i in range(n):
            (ox0, oz0), (ox1, oz1) = xsec[i], xsec[(i + 1) % n]
            P = [ringpt(ai, kind_a, ox0, oz0), ringpt(ai, kind_a, ox1, oz1), ringpt(ai, kind_b, ox1, oz1), ringpt(ai, kind_b, ox0, oz0)]
            mx, mz = (ox0 + ox1) / 2.0, (oz0 + oz1) / 2.0; L = math.hypot(mx, mz)
            tags = [ARMV_TAG(ai, kind_a, oz0) if kind_a else 0, ARMV_TAG(ai, kind_a, oz1) if kind_a else 0,
                    ARMV_TAG(ai, kind_b, oz1), ARMV_TAG(ai, kind_b, oz0)]
            QT(tex, P, (mx / L, 0, mz / L), k, uv=[(i / 4.0, 0), ((i + 1) / 4.0, 0), ((i + 1) / 4.0, 0.6), (i / 4.0, 0.6)], flap=tags)
    # cylinder top cap (gland) + rod eye cap
    top = [ringpt(ai, 1, ox, oz) for ox, oz in CYL8]
    for ids in ((0, 1, 2, 3), (0, 3, 4, 7), (7, 4, 5, 6)):
        QT(T_STEEL, [top[i] for i in ids], (0, 1, 0), K_CYL, uv=[(0.1, 0.1)] * 4, flap=[ARMV_TAG(ai, 1, CYL8[i][1]) for i in ids])
    rt = [ringpt(ai, 3, ox, oz) for ox, oz in ROD4]
    QT(T_STEEL, rt, (0, 1, 0), K_ROD, uv=[(0.1, 0.1)] * 4, flap=[ARMV_TAG(ai, 3, oz) for ox, oz in ROD4])
    # lug (clevis block) on the hatch inner face: rotates with the hatch (flap verts)
    sid = -1 if s < 0 else 1
    L4 = [lug_local(FL['N' if s < 0 else 'P']['I'], dd, oo, s) for dd, oo in ((1.5, -0.5), (6.5, -0.5), (6.5, 5.5), (1.5, 5.5))]
    for xa, xb_, nx in ((ax_ - 2, ax_ - 2, -1), (ax_ + 2, ax_ + 2, 1)):
        QT(T_STEEL, [(xa, y, z) for y, z in L4], (nx, 0, 0), K_STEEL, flap=sid)
    for i in range(4):
        (ya, za), (yb, zb) = L4[i], L4[(i + 1) % 4]
        cy, cz = sum(p[0] for p in L4) / 4, sum(p[1] for p in L4) / 4
        ny_, nz2 = (ya + yb) / 2 - cy, (za + zb) / 2 - cz
        QT(T_STEEL, [(ax_ - 2, ya, za), (ax_ + 2, ya, za), (ax_ + 2, yb, zb), (ax_ - 2, yb, zb)], (0, ny_, nz2), K_STEEL, flap=sid)
    # wall gusset under the cylinder foot (tapers towards the wall, out of head height)
    zw = ZN if s < 0 else ZP; zo = B[1] + (1 if s < 0 else -1) * 1.0      # 1 raw past the pivot
    G = [(zw, 50), (zw, B[0]), (zo, B[0]), (zo, B[0] - 2)]
    for xg, nx in ((ax_ - 3, -1), (ax_ + 3, 1)):
        QT(T_STEEL, [(xg, y, z) for z, y in G], (nx, 0, 0), K_STEEL)
    for i in (1, 2, 3):
        (za, ya), (zb, yb) = G[i], G[(i + 1) % 4]
        nrm = (0, 1, 0) if i == 1 else ((0, 0, -s) if i == 2 else (0, -1, -s))
        QT(T_STEEL, [(ax_ - 3, ya, za), (ax_ + 3, ya, za), (ax_ + 3, yb, zb), (ax_ - 3, yb, zb)], nrm, K_STEEL)
    tbox(ax_ - 4, ax_ - 3, B[0] - 2, B[0], min(B[1], zo) - 0, max(B[1], zo), T_STEEL, K_ROD, faces='xyYzZ')     # pivot pin ends
    tbox(ax_ + 3, ax_ + 4, B[0] - 2, B[0], min(B[1], zo) - 0, max(B[1], zo), T_STEEL, K_ROD, faces='XyYzZ')

# (4) oil drum in the corner XG/ZN + rust on the floor around it
DRX, DRZ = -2538, -50
D5 = [(2, 5), (5, 2), (5, -2), (2, -5), (-2, -5), (-5, -2), (-5, 2), (-2, 5)]
D6 = [(2, 6), (6, 2), (6, -2), (2, -6), (-2, -6), (-6, -2), (-6, 2), (-2, 6)]
K_DRUM = (0.92, 0.88, 0.86)          # red paint + grime, rust towards the foot
def drum_k(y):
    r = max(0.0, min(1.0, (31 - y) / 6.0)); return (K_DRUM[0] * (1 - r) + 1.0 * r, K_DRUM[1] * (1 - r) + 0.66 * r, K_DRUM[2] * (1 - r) + 0.42 * r)
def ring(sec, y0, y1, tex, u0=0.0):
    for i in range(8):
        (ax, az), (cx, cz) = sec[i], sec[(i + 1) % 8]
        mx, mz = (ax + cx) / 2.0, (az + cz) / 2.0; L = math.hypot(mx, mz)
        P = [(DRX + ax, y0, DRZ + az), (DRX + cx, y0, DRZ + cz), (DRX + cx, y1, DRZ + cz), (DRX + ax, y1, DRZ + az)]
        n = (mx / L, 0, mz / L)
        em = [tuple(max(8, min(255, int(round(c * kk)))) for c, kk in zip(lamp_light(p, n), drum_k(p[1]))) for p in P]
        Q(tex, P, n, [(u0 + i / 8.0, (41 - y0) / 16.0), (u0 + (i + 1) / 8.0, (41 - y0) / 16.0), (u0 + (i + 1) / 8.0, (41 - y1) / 16.0), (u0 + i / 8.0, (41 - y1) / 16.0)], emis=em)
for y0, y1 in ((26, 30), (31, 35), (36, 40)): ring(D5, y0, y1, T_RED)
for y0, y1 in ((25, 26), (30, 31), (35, 36), (40, 42)):               # chimes + rolling hoops, 1 proud
    ring(D6, y0, y1, T_RED)
    for i in range(8):                                                 # hoop ledges (top/bottom)
        for yy, ny in ((y1, 1), (y0, -1)):
            if yy == 25: continue
            (a5, b5), (c5, d5), (c6, d6), (a6, b6) = D5[i], D5[(i + 1) % 8], D6[(i + 1) % 8], D6[i]
            P = [(DRX + a5, yy, DRZ + b5), (DRX + c5, yy, DRZ + d5), (DRX + c6, yy, DRZ + d6), (DRX + a6, yy, DRZ + b6)]
            QT(T_RED, P, (0, ny, 0), drum_k(yy), uv=[(0.3, 0.9)] * 4)
for i in range(8):                                                     # inner wall of the top chime
    (ax, az), (cx, cz) = D5[i], D5[(i + 1) % 8]
    mx, mz = (ax + cx) / 2.0, (az + cz) / 2.0; L = math.hypot(mx, mz)
    QT(T_RED, [(DRX + ax, 41, DRZ + az), (DRX + cx, 41, DRZ + cz), (DRX + cx, 42, DRZ + cz), (DRX + ax, 42, DRZ + az)], (-mx / L, 0, -mz / L), (0.5, 0.5, 0.6), uv=[(0.5, 0.95)] * 4)
lid = [(DRX + dx, 41, DRZ + dz) for dx, dz in D5]
for ids in ((0, 1, 2, 3), (0, 3, 4, 7), (7, 4, 5, 6)):
    QT(T_STEEL, [lid[i] for i in ids], (0, 1, 0), (0.95, 0.9, 0.85))
tbox(DRX + 1, DRX + 3, 41, 42, DRZ + 1, DRZ + 3, T_STEEL, (1.2, 1.15, 1.1), faces='xXYzZ')        # bung
tbox(DRX - 3, DRX - 2, 41, 42, DRZ - 3, DRZ - 2, T_STEEL, (1.2, 1.15, 1.1), faces='xXYzZ')        # vent bung
holes.append((DRX - 6, XG, ZN, DRZ + 6))                               # stan hole: the drum (with hoops)
RUST = [((DRX, DRZ), 14.0, 1.0), ((-2551, -44), 7.0, 0.95), ((-2546, -37), 5.5, 0.8), ((-2558, -52), 6.0, 0.75), ((-2534, -40), 4.5, 0.7), ((-2565, -46), 4.0, 0.5)]
RUST = [(c, r * 1.25, min(1.0, w * 1.15)) for c, r, w in RUST]   # v4f: stains around the drum a bit more visible
def rust_amt(x, z):
    a = 0.0
    for (cx, cz), r, w in RUST:
        d = math.hypot(x - cx, z - cz); a = max(a, w * max(0.0, 1 - (d / r) ** 2) ** 0.7)
    return a
RUST_BOX = (-2575, XG, ZN, -33)
def rust_col(col, x, z):
    a = rust_amt(x, z)
    if a <= 0: return col
    a = min(1.0, a); m = (col[0] + col[1] + col[2]) / 3.0                       # blend toward an oxide brown, slightly darker
    rc = (m * 1.45, m * 0.58, m * 0.24)   # v4f: richer oxide (was 1.35/0.62/0.28, darken 0.18)
    return [max(0, min(255, int(round((col[i] * (1 - a) + rc[i] * a) * (1 - 0.22 * a))))) for i in range(3)]

# (2) tool board on the ZN wall at the loco end: enamelled steel panel, red crowbar on two pegs, screwdriver in a clip
BX0, BX1, BY0, BY1 = -2889, -2865, 36, 54
ZB = ZN + 1
tbox(BX0, BX1, BY0, BY1, ZN, ZB, T_ENAM, (0.80, 0.92, 0.80), faces='xXyYZ')
for xa, xb_ in ((BX0 - 1, BX0), (BX1, BX1 + 1)):
    tbox(xa, xb_, BY0 - 1, BY1 + 1, ZN, ZB + 1, T_STEEL, K_STEEL, faces='xXyYZ')
for ya, yb in ((BY0 - 1, BY0), (BY1, BY1 + 1)):
    tbox(BX0, BX1, ya, yb, ZN, ZB + 1, T_STEEL, K_STEEL, faces='yYZ')
ZT = ZB + 1                                                           # tools lie 1 raw proud of the board
CB = -2884
tbox(CB, CB + 1, 39, 50, ZB, ZT, T_RED, (1.0, 1.0, 1.0), faces='xXZ')              # crowbar shank
tbox(CB, CB + 4, 50, 51, ZB, ZT, T_RED, (1.0, 1.0, 1.0), faces='xXyYZ')            # gooseneck
tbox(CB + 3, CB + 4, 47, 50, ZB, ZT, T_RED, (1.0, 1.0, 1.0), faces='xXyZ')         # hook down
tbox(CB + 3, CB + 5, 46, 47, ZB, ZT, T_STEEL, K_ROD, faces='xXyYZ')                 # split claw
tbox(CB - 1, CB + 1, 38, 39, ZB, ZT, T_STEEL, K_ROD, faces='xXyYZ')                 # chisel end
tbox(CB + 1, CB + 2, 48, 49, ZB, ZT + 1, T_STEEL, K_ROD, faces='xXyYZ')             # pegs
tbox(CB + 1, CB + 2, 41, 42, ZB, ZT + 1, T_STEEL, K_ROD, faces='xXyYZ')
SX = -2874
tbox(SX - 2, SX + 2, 47, 48, ZB, ZT + 2, T_STEEL, K_STEEL, faces='xXyYZ')           # clip
tbox(SX - 1, SX + 1, 48, 53, ZB, ZT + 1, T_STEEL, (1.25, 0.85, 0.30), faces='xXyYZ')  # amber handle
tbox(SX, SX + 1, 40, 47, ZB, ZT, T_STEEL, K_ROD, faces='xXyZ')                      # shaft + blade
tbox(SX - 1, SX + 2, 40, 41, ZB, ZT, T_STEEL, K_ROD, faces='xXyZ')

# (3) loose cables from the ceiling (non-bay ceilings only, ends above head height y >= 61)
CABLES = [[(-2592, 73, -38), (-2592, 69, -39), (-2591, 65, -40), (-2591, 62, -41)],
          [(-2575, 72, -17), (-2575, 68, -17), (-2576, 65, -16), (-2577, 63, -16)],
          [(-2888, 72, -40), (-2888, 68, -41), (-2889, 65, -42)],
          [(-2910, 73, -21), (-2910, 69, -21), (-2911, 66, -20), (-2911, 62, -19)]]
for ci, cpts in enumerate(CABLES):
    for j in range(len(cpts) - 1):
        (xa, ya, za), (xb_, yb, zb) = cpts[j], cpts[j + 1]
        for ox0, oz0, ox1, oz1, n in ((0, 0, 1, 0, (0, 0, -1)), (1, 0, 1, 1, (1, 0, 0)), (1, 1, 0, 1, (0, 0, 1)), (0, 1, 0, 0, (-1, 0, 0))):
            P = [(xa + ox0, ya, za + oz0), (xa + ox1, ya, za + oz1), (xb_ + ox1, yb, zb + oz1), (xb_ + ox0, yb, zb + oz0)]
            QT(T_RUB, P, n, (1.0, 1.0, 1.0), uv=[(0, 0), (0.1, 0), (0.1, 0.5), (0, 0.5)])
    xe, ye, ze = cpts[-1]
    if ci == 2:      # connector plug on the shortest one
        tbox(xe - 1, xe + 2, ye - 3, ye, ze - 1, ze + 2, T_STEEL, K_STEEL, faces='xXyzZ')
    else:
        QT(T_PIPE if ci == 1 else T_RUB, [(xe, ye, ze), (xe + 1, ye, ze), (xe + 1, ye, ze + 1), (xe, ye, ze + 1)], (0, -1, 0), (1.6, 1.3, 0.8), uv=[(0.5, 0.5)] * 4)   # bare copper end
for p in [c[-1] for c in CABLES]: assert p[1] >= 59
# v4: the ROM heli car has no exterior skin on its -z side above y 20 (interior visible from outside).
# Mirror the +z ROM skin (tex 0x592, z 0..4) to z' = -59 - z; the +z door opening (x -2939..-2923) is
# closed by stretching the main strips to x -2939 (s extrapolated, ~21.3 texels/unit).
_rmset = set((r[0], r[1], r[2]) for r in removed)
NSKIN = 0; NROOF = 0
# v4b (Rudi 19:50): all exteriors stay ROM-original -> no mirrored -z skin/roof any more
V4_ZSKIN = False
def _mz(z):
    if z >= -0.5: return -59.0 - z
    if z >= -7: return -59.0 - z * 8.0 / 7.0
    return -58.0 - z
for _which, _d in (('pri', dl), ('sec', sec)):
    for _off, _slot, _w0, _w1, _tex, _tri in scan(_d):
        if not V4_ZSKIN or _tex != 0x592 or (_which, _off, _slot) in _rmset: continue
        _T = [W(k) for k in _tri]
        _roof = False
        if min(p[1] for p in _T) < 19.5: continue
        if min(p[2] for p in _T) < -0.5:
            # v4 (Rudi 18:53, closed from above): the ROM roof also exists only on the +z half
            # (74,z0) -> (78,z-7) -> ridge (81,z-29); mirror it onto the -z half like the ROM end walls
            # (74,-59) -> (78,-51) -> (81,-29), ridge vertices shared exactly.
            if min(p[2] for p in _T) < -29.5 or min(p[1] for p in _T) < 73.5: continue
            if max(p[0] for p in _T) > -2528 or min(p[0] for p in _T) < -2947: continue   # end corners exist on -z
            _roof = True
        _xs = [p[0] for p in _T]
        if max(_xs) <= -2942.5: continue                      # end strip already exists on -z
        if max(_xs) - min(_xs) < 0.5: continue                # door jambs
        if min(_xs) >= -2939.5 and max(_xs) <= -2922.5: continue   # door lintel
        _P = []; _UV = []; _C = []
        for k, p in zip(_tri, _T):
            x, y, z = p; sv, tv = vs[k][4], vs[k][5]
            if abs(x + 2923) < 0.6 and max(_xs) > -2920:
                x = -2939.0; sv = sv - 16 * 21.3
            _P.append((x, y, _mz(z))); _UV.append((sv / 1024.0, tv / 1024.0)); _C.append(vs[k][6:9])
        quads.append((0x592, _P + [_P[2]], (0, 0.7, -0.7) if _roof else (0, 0, -1), _UV + [_UV[2]], [tuple(c) for c in _C + [_C[2]]], None, None))
        NSKIN += 1; NROOF += _roof
print('v4 -z skin tris', NSKIN, 'roof', NROOF)
# ---------------- emit verts + DL ----------------
def R(p): return tuple(int(round(c)) for c in p)
groups = {}
for tex, p, nrm, uv, emis, fl, vn in quads:
    p = [R(q) for q in p]
    if callable(uv): uv = [uv(*q) for q in p]
    a, b, c = p[0], p[1], p[2]
    e1 = [b[i] - a[i] for i in range(3)]; e2 = [c[i] - a[i] for i in range(3)]
    cr = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
    if all(v == 0 for v in cr):
        a, b, c = p[0], p[2], p[3]
        e1 = [b[i] - a[i] for i in range(3)]; e2 = [c[i] - a[i] for i in range(3)]
        cr = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
        if all(v == 0 for v in cr): continue        # degenerate after rounding
    if sum(cr[i] * nrm[i] for i in range(3)) > 0:
        p = p[::-1]; uv = uv[::-1]
        if vn: vn = vn[::-1]
        if isinstance(emis, list): emis = emis[::-1]
        if isinstance(fl, list): fl = fl[::-1]
    groups.setdefault(tex, []).append((p, nrm, uv, emis, fl, vn))

def st(uv):
    out = [[u * 1024.0, v * 1024.0] for (u, v) in uv]
    for k in range(2):
        m = min(o[k] for o in out); sh = math.floor(m / 4096.0) * 4096
        for o in out: o[k] = int(round(o[k] - sh))
    assert all(-32768 <= o[k] <= 32767 for o in out for k in range(2)), out
    return out

def nz(n):
    L = math.sqrt(sum(t * t for t in n)) or 1; return tuple(t / L for t in n)
order = sorted(groups)
verts = []; dlw = []; flapv = []; lokv = []; lensv = []; vnorm = []; armv = []
def cmd(a, b): dlw.append((a & 0xffffffff, b & 0xffffffff))
for a, b in [(0xe7000000, 0), (0xba001402, 0x00100000), (0xb900031d, 0x0c182078), (0xfc26a004, 0x1f1093ff),
             (0xba001001, 0x00010000), (0xbb002801, 0xffffffff), (0xba001102, 0), (0xba000c02, 0x2000),
             (0xb7000000, 0x2000), (0xfb000000, 0xff)]:
    cmd(a, b)
for tex in order:
    cmd(0xe7000000, 0); cmd(0xfc26a004, 0x1f1093ff)
    cmd(0xc0080002, tex)
    qs = groups[tex]
    for qi in range(0, len(qs), 4):
        chunk = qs[qi:qi + 4]
        base = NV0 + len(verts)
        for P, nrm, uv, emis, fl, vn in chunk:
            S = st(uv)
            for k, ((x, y, z), (s, t)) in enumerate(zip(P, S)):
                if isinstance(emis, list): col = list(emis[k])
                elif isinstance(emis, tuple): col = list(emis)
                elif emis: col = [255, 238, 205]
                else: col = lamp_light((x, y, z), nz(vn[k] if vn else nrm))
                vnorm.append(nz(vn[k] if vn else nrm))
                if tex == T_TILE and y == YF and RUST_BOX[0] <= x <= RUST_BOX[1] and RUST_BOX[2] <= z <= RUST_BOX[3]:
                    col = rust_col(col, x, z)
                fk = fl[k] if isinstance(fl, list) else fl
                if isinstance(fk, tuple) and fk[0] == 'G': lensv.append((len(verts), fk[1]))
                elif isinstance(fk, tuple) and fk[0] == 'A': armv.append((len(verts), fk[1], fk[2], fk[3]))
                elif fk == 'L': lokv.append(len(verts))
                elif fk: flapv.append((len(verts), fk))
                verts.append((x - RP[0], y - RP[1], z - RP[2], 0, s, t, col[0], col[1], col[2], 255))
        n = len(chunk) * 4
        cmd(0x04000000 | ((n - 1) << 20) | (0 << 16) | (n * 16), 0x0e000000 | (base * 16))
        tris = []
        for k in range(len(chunk)):
            b = 4 * k; tris += [(b, b + 1, b + 2), (b, b + 2, b + 3)]
        for ti in range(0, len(tris), 4):
            w0 = 0xb1000000; w1 = 0
            for s, (x, y, z) in enumerate(tris[ti:ti + 4]):
                w1 |= (x << (s * 8 + 4)) | (y << (s * 8)); w0 |= z << (s * 4)
            cmd(w0, w1)
print('quads', len(quads), 'verts', len(verts), 'dl cmds', len(dlw), 'flap verts', len(flapv), 'door verts', len(lokv), 'per tex', {hex(k): len(v) for k, v in groups.items()})
assert len(verts) <= 6400
print('v4e arm verts', len(armv))
# beacon glow table: lens verts (kind 1) + surface verts within GLR raw of a beacon (kind 0), weight by
# distance + facing; angle = direction from the beacon axis (deg, x->z) for the rotating beam
GLR = 100.0
glow = []
lensset = {i for i, b in lensv}
for i, b in lensv:
    v = verts[i]; bx, bz = BEACONS[b]
    ang = math.degrees(math.atan2(v[2] + RP[2] - bz, v[0] + RP[0] - bx)) % 360
    glow.append((i, b + 2, int(round(ang)), 255))
beacon_box = [(bx - 4.5, bx + 4.5, bz - 4.5, bz + 4.5) for bx, bz in BEACONS]
for i, v in enumerate(verts):
    if i in lensset: continue
    x, y, z = v[0] + RP[0], v[1] + RP[1], v[2] + RP[2]
    if y > BEAC_Y1 - 0.5 and any(a <= x <= b and c <= z <= d for a, b, c, d in beacon_box): continue
    for b, (bx, bz) in enumerate(BEACONS):
        d = [bx - x, (BEAC_Y0 + BEAC_Y1) / 2.0 - y, bz - z]; dd = math.sqrt(sum(t * t for t in d))
        if dd >= GLR or dd < 1e-3: continue
        n = vnorm[i]; fac = sum(d[k] * n[k] for k in range(3)) / dd
        if fac <= 0.05: continue
        w = 1.9 * (1 - dd / GLR) ** 0.9 * (0.45 + 0.55 * fac)
        if w < 0.04: continue
        ang = math.degrees(math.atan2(z - bz, x - bx)) % 360
        glow.append((i, b, int(round(ang)), int(round(255 * min(1, w)))))
print('beacon glow verts', len(glow), 'lens', len(lensv))

# ---------------- stan: global x/z grid with holes at the props ----------------
xs = {XG, XB1, XB2, XE}; zs = {ZN, ZGN, ZGP, ZP}
for h in holes[1:]: zs |= {h[2], h[3]}   # v4e: the drum hole splits every column (no pockets)
for hx0, hx1, hz0, hz1 in holes: xs |= {hx0, hx1}
xs = sorted(xs); zs = sorted(zs)
# v4: only the column at the loco door (XE..XE+18) is split at the door jambs and the leaf zone; its
# neighbour column gets those points on its shared edge (convex fan, no T-junctions)
ZDOOR = sorted(set(zs) | {LZ0, LZ1} | {h[2] for h in holes} | {h[3] for h in holes})
def zcol(i): return ZDOOR if xs[i] == XE else zs
for p in (HELI, FLEE):
    assert all(abs(p[0] - x) > 0.6 for x in xs) and all(abs(p[1] - z) > 0.6 for z in ZDOOR), p
def inhole(xa, xb, za, zb):
    cx, cz = (xa + xb) / 2, (za + zb) / 2
    return any(h[0] < cx < h[1] and h[2] < cz < h[3] for h in holes)
stan = []
def addtri(a, b, c):
    cr = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    if cr > 0: b, c = c, b
    stan.append([a, b, c])
def addrect(x0, z0, x1, z1):
    q = [(x0, z0), (x0, z1), (x1, z1), (x1, z0)]
    addtri(q[0], q[1], q[2]); addtri(q[0], q[2], q[3])
addrect(XD, ZGN, XG, ZGP)
ncell = 0
for i in range(len(xs) - 1):
    Z = zcol(i)
    for j in range(len(Z) - 1):
        x0, x1, z0, z1 = xs[i], xs[i + 1], Z[j], Z[j + 1]
        if inhole(x0, x1, z0, z1): continue
        ncell += 1
        extra = sorted(z for z in zcol(i - 1) if z0 < z < z1) if i > 0 and zcol(i - 1) is not Z else []
        if not extra:
            addrect(x0, z0, x1, z1); continue
        # polygon: right-bottom, right-top, left-top, left extras (descending), left-bottom; fan from right-bottom
        P = [(x1, z0), (x1, z1), (x0, z1)] + [(x0, z) for z in reversed(extra)] + [(x0, z0)]
        for k in range(1, len(P) - 1): addtri(P[0], P[k], P[k + 1])
addrect(XG2, LZ0, XE, LZ1)   # v4: door reveal tile (room 54) -> room-55 gangway at x = XG2
def key(a, b): return tuple(sorted([a, b]))
edges = {}
for ti, t in enumerate(stan):
    for k in range(3): edges.setdefault(key(t[k], t[(k + 1) % 3]), []).append((ti, k))
links = [[None] * 3 for _ in stan]
for e, L in edges.items():
    assert len(L) <= 2
    if len(L) == 2:
        (a, ka), (b, kb) = L; links[a][ka] = b; links[b][kb] = a
door_edge = None
for ti, t in enumerate(stan):
    for k in range(3):
        if key(t[k], t[(k + 1) % 3]) == key((XD, ZGN), (XD, ZGP)): links[ti][k] = -85; door_edge = (ti, k)
assert door_edge
gang_edge = dyn = None
for ti, t in enumerate(stan):
    for k in range(3):
        if key(t[k], t[(k + 1) % 3]) == key((XG2, LZ0), (XG2, LZ1)): links[ti][k] = -55; gang_edge = (ti, k)
for e, L in edges.items():
    if e == key((XE, LZ0), (XE, LZ1)):
        assert len(L) == 2; dyn = L
assert gang_edge and dyn
# connectivity check: every tri reachable from the door tile
seen = {door_edge[0]}; st_ = [door_edge[0]]
while st_:
    t = st_.pop()
    for l in links[t]:
        if l is not None and l >= 0 and l not in seen: seen.add(l); st_.append(l)
assert len(seen) == len(stan), (len(seen), len(stan))
# every boundary edge must lie on a wall or a hole edge (no T-junction gaps)
def onwall(a, b):
    if a[0] == b[0] and a[0] in (XE,) : return True
    if a[1] == b[1] and a[1] in (LZ0, LZ1) and XG2 <= min(a[0], b[0]) and max(a[0], b[0]) <= XE: return True
    for h in holes:
        if a[0] == b[0] and a[0] in (h[0], h[1]) and h[2] <= min(a[1], b[1]) and max(a[1], b[1]) <= h[3]: return True
        if a[1] == b[1] and a[1] in (h[2], h[3]) and h[0] <= min(a[0], b[0]) and max(a[0], b[0]) <= h[1]: return True
    if a[1] == b[1] and a[1] in (ZN, ZP): return True
    if a[0] == b[0] == XG and not (ZGN <= min(a[1], b[1]) and max(a[1], b[1]) <= ZGP): return True
    if a[1] == b[1] and a[1] in (ZGN, ZGP) and min(a[0], b[0]) >= XG: return True
    return False
for ti, t in enumerate(stan):
    for k in range(3):
        if links[ti][k] is None:
            a, b = t[k], t[(k + 1) % 3]
            assert onwall(a, b), ('open edge', a, b)
print('stan tris', len(stan), 'cells', ncell, 'xs', len(xs), 'zs', len(zs))
assert all(float(v).is_integer() for t in stan for p in t for v in p)

out = '/workspace/train_wt/port/src/port_trainpatch_geo.h'
with open(out, 'w') as f:
    f.write('/* GENERATED by port/tools/train_v2/gen_r54.py - Train v2 heli transport car (room 54) interior. Do not edit. */\n')
    f.write('#define TP_R54_NV0 %d\n#define TP_R54_NVTX %d\n#define TP_R54_NDL %d\n#define TP_R54_NREM %d\n#define TP_R54_NSTAN %d\n' % (NV0, len(verts), len(dlw), len(removed), len(stan)))
    f.write('static const s16 kTpR54Vtx[TP_R54_NVTX][8] = { /* x y z flag s t (rgb packed) */\n')
    for v in verts:
        f.write('  {%d,%d,%d,%d,%d,%d,%d,%d},\n' % (v[0], v[1], v[2], v[3], v[4], v[5], (v[6] << 8) | v[7], (v[8] << 8) | v[9]))
    f.write('};\n')
    f.write('static const u32 kTpR54Dl[TP_R54_NDL][2] = {\n')
    for a, b in dlw: f.write('  {0x%08x,0x%08x},\n' % (a, b))
    f.write('};\n')
    if not removed:
        f.write('/* (no ROM triangles removed: NREM = 0) */\n')
    else:
        f.write('static const u32 kTpR54Rem[TP_R54_NREM][5] = {\n')
        for r in removed: f.write('  {%d,%d,%d,0x%08x,0x%08x}, /* %s tex %#x */\n' % (r[0] == 'sec', r[1], r[2], r[3], r[4], r[6], r[5]))
        f.write('};\n')
    f.write('/* stan tris: x0 z0 x1 z1 x2 z2 link0 link1 link2 (-1 none, -85 = ROM tile 85, -55 = room-55 gangway, else local idx) */\n')
    f.write('static const s16 kTpR54Stan[TP_R54_NSTAN][9] = {\n')
    for t, L in zip(stan, links):
        f.write('  {%d,%d,%d,%d,%d,%d,%d,%d,%d},\n' % (int(t[0][0]), int(t[0][1]), int(t[1][0]), int(t[1][1]), int(t[2][0]), int(t[2][1]), *[(-1 if l is None else l) for l in L]))
    f.write('};\n')
    f.write('#define TP_R54_DOOR_TILE %d\n#define TP_R54_DOOR_EDGE %d\n' % door_edge)
    f.write('/* v4: reveal tile edge at x %d -> room-55 gangway (-55); door-plane edge pair at x %d (closed: 0) */\n' % (XG2, XE))
    f.write('#define TP_R54_GANG_TILE %d\n#define TP_R54_GANG_EDGE %d\n' % gang_edge)
    f.write('#define TP_R54_DYN_A_TILE %d\n#define TP_R54_DYN_A_EDGE %d\n#define TP_R54_DYN_B_TILE %d\n#define TP_R54_DYN_B_EDGE %d\n' % (dyn[0] + dyn[1]))
    fN, fP = FL['N'], FL['P']
    f.write('/* roof flaps: vertex index (into kTpR54Vtx) + side (-1 = ZN flap, +1 = ZP flap); built in the OPEN (ROM) pose */\n')
    f.write('#define TP_R54_NFLAPV %d\n' % len(flapv))
    f.write('static const s16 kTpR54FlapV[TP_R54_NFLAPV][2] = {\n')
    for i, sd in flapv: f.write('  {%d,%d},\n' % (i, sd))
    f.write('};\n')
    f.write('/* hinge (room-local y, z) and the rotation (rad) from open to closed, per side */\n')
    f.write('#define TP_R54_FLAPN_HY %.3ff\n#define TP_R54_FLAPN_HZ %.3ff\n#define TP_R54_FLAPN_ANG %.5ff\n' % (fN['H'][0] - RP[1], fN['H'][1] - RP[2], fN['ang']))
    f.write('#define TP_R54_FLAPP_HY %.3ff\n#define TP_R54_FLAPP_HZ %.3ff\n#define TP_R54_FLAPP_ANG %.5ff\n' % (fP['H'][0] - RP[1], fP['H'][1] - RP[2], fP['ang']))
    f.write('/* v4e hydraulic hatch rams: per ram {side (+1 = P flap), base pivot y z, rod eye y z in the OPEN pose\n'
            ' * (room-local), cylinder length, rod length}; moving ring vertices {vertex, ram, kind 1 cyl top | 2 rod\n'
            ' * bottom | 3 rod eye, z offset}: y/z = rounded axis point + z offset, x as built */\n')
    f.write('#define TP_R54_NARM %d\n#define TP_R54_NARMV %d\n' % (len(ARMS), len(armv)))
    f.write('#define TP_R54_DRUM_X0 %d.0f   /* drum stan hole x min (raw, walk test) */\n#define TP_R54_DRUM_Z1 %d.0f\n' % (DRX - 6, DRZ + 6))
    f.write('static const f32 kTpR54Arm[TP_R54_NARM][7] = {\n')
    for ax_, s_, B, T0, ang, H in ARMS:
        f.write('  {%d,%.4ff,%.4ff,%.4ff,%.4ff,%.4ff,%.4ff},\n' % (1 if s_ > 0 else -1, B[0] - RP[1], B[1] - RP[2], T0[0] - RP[1], T0[1] - RP[2], ARM_LC, ARM_LR))
    f.write('};\n')
    f.write('static const s16 kTpR54ArmV[TP_R54_NARMV][4] = {\n')
    for i in range(0, len(armv), 8): f.write('  ' + ''.join('{%d,%d,%d,%d},' % g for g in armv[i:i + 8]) + '\n')
    f.write('};\n')
    f.write('/* loco door (end wall XE): leaf vertices (built CLOSED), vertical hinge axis (room-local x, z),\n'
            ' * opening in world raw units (x of the wall, z range, top y) and the swing (rad, + = into the car) */\n')
    f.write('#define TP_R54_NLOKV %d\n' % len(lokv))
    f.write('static const s16 kTpR54LokV[TP_R54_NLOKV] = {\n')
    for i in range(0, len(lokv), 16): f.write('  ' + ','.join(str(v) for v in lokv[i:i + 16]) + ',\n')
    f.write('};\n')
    f.write('#define TP_R54_LOK_HX %.3ff\n#define TP_R54_LOK_HZ %.3ff\n#define TP_R54_LOK_ANG %.5ff\n' % (LHX - RP[0], LHZ - RP[2], math.radians(100)))
    f.write('#define TP_R54_LOK_X %d\n#define TP_R54_LOK_Z0 %d\n#define TP_R54_LOK_Z1 %d\n#define TP_R54_LOK_Y1 %d\n' % (XE, LZ0, LZ1, LY1))
    f.write('/* rotating beacons: centre (room-local x, z); glow table {vertex, beacon | 2 = lens vertex, angle deg, weight 0..255} */\n')
    f.write('#define TP_R54_NBEACON %d\n' % len(BEACONS))
    f.write('static const s16 kTpR54Beacon[TP_R54_NBEACON][2] = {%s};\n' % ','.join('{%d,%d}' % (bx - RP[0], bz - RP[2]) for bx, bz in BEACONS))
    f.write('#define TP_R54_NGLOW %d\n' % len(glow))
    f.write('static const s16 kTpR54Glow[TP_R54_NGLOW][4] = {\n')
    for i in range(0, len(glow), 8): f.write('  ' + ''.join('{%d,%d,%d,%d},' % g for g in glow[i:i + 8]) + '\n')
    f.write('};\n')
print('ok', out)
