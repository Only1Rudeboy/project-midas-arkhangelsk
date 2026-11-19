# Train v4b: generates port/src/port_trainpatch_loco.h : room 55 (= 0x37), the diesel locomotive.
# The ROM exterior stays ORIGINAL (geometry + textures). Only the interior is added, fitted inside the ROM shell:
# cab (desks, seats) behind the ROM cab windows, engine room under the ROM hood (cooling unit, compressor, diesel,
# generator, HV cabinet), bulkhead door, gangway door cut into the ROM rear plate (re-tessellated with the ROM
# texture/uv/colours) and bellows to the heli car. The ROM room DL culls back faces, so holes in the interior
# skin that line up with the ROM painted windows look out through them; elsewhere the interior is closed.
# A containment check asserts every generated vertex lies inside the ROM shell.
# All coordinates are world raw units (room-local = world - RP). Virtual texture IDs 0xF8D.. (port_trainpatch_tex.h).
import struct, math, sys, os
sys.path.insert(0, '/workspace/ge/train/v1/work')
from bgx import room
RP = (-3402, 197, -5)
pos, vs, dl, sec = room(55)
assert tuple(int(x) for x in pos) == RP and len(vs) == 1124
NV0 = len(vs)

# ---------------- textures ----------------
(T_TILE, T_TIE, T_HAZ, T_WALL, T_GREEN, T_RIB, T_LENS, T_STRAP, T_DOOR, T_STEEL, T_SIGN, T_BEACON, T_EXT) = range(0xF80, 0xF8D)
(L_ARMOR, L_ROOF, L_LOUVRE, L_UFRAME, L_WHEEL, L_INWALL, L_CHEQ, L_ENGINE, L_CYLHEAD, L_PIPE, L_GAUGES, L_DESKTOP,
 L_CABWALL, L_SEAT, L_CABINET, L_RUBBER, L_BELLOWS, L_RADIATOR, L_MARK, L_CABFLOOR, L_GENER, L_BEAM) = range(0xF8D, 0xFA3)
FLIPV = {T_SIGN, T_EXT, L_MARK, L_GAUGES, L_DESKTOP, L_CABINET}

# ---------------- ROM room 55 stays ORIGINAL (v4b) ----------------
# Only two pieces of the ROM shell are re-tessellated (same texture 0x592, same s/t, same vertex colours, so the
# outside looks identical): the lower rear-end plate (x -2967) gets the gangway door cut into it, and the hidden
# deck plane at y 29 is trimmed to the two outside walkway strips (its middle part lay inside the hood = engine room).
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
def WP(k): v = vs[k]; return (v[0] + RP[0], v[1] + RP[1], v[2] + RP[2])
removed = []; ROMSEL = {'rear_lo': [], 'rear_hi': [], 'deck': []}
for off, slot, w0, w1, tex, tri in scan(dl):
    if tex != 0x592: continue
    P = [WP(k) for k in tri]
    key = None
    if all(abs(p[0] + 2967) < 0.5 for p in P) and max(p[1] for p in P) <= 52.5:
        key = 'rear_lo' if max(p[1] for p in P) <= 29.5 else 'rear_hi'
    elif all(abs(p[1] - 29) < 0.5 for p in P) and min(p[0] for p in P) >= -3295.5 and max(p[0] for p in P) <= -3020.5 and min(p[2] for p in P) <= -64.5:
        key = 'deck'
    if key:
        removed.append(('pri', off, slot, w0, w1, tex))
        ROMSEL[key].append([(WP(k), vs[k][4], vs[k][5], tuple(vs[k][6:9])) for k in tri])
print('removed', len(removed), {k: len(v) for k, v in ROMSEL.items()})
assert [len(ROMSEL[k]) for k in ('rear_lo', 'rear_hi', 'deck')] == [2, 2, 2], ROMSEL
for r in removed: assert r[1] % 8 == 0 and r[3] >> 24 in (0xb1, 0xbf)
def affine(tri, ia, ib):
    """values (s, t, r, g, b) of a ROM tri as affine functions of world coords (ia, ib)"""
    (p0, s0, t0, c0), (p1, s1, t1, c1), (p2, s2, t2, c2) = tri
    a1, b1 = p1[ia] - p0[ia], p1[ib] - p0[ib]; a2, b2 = p2[ia] - p0[ia], p2[ib] - p0[ib]
    det = a1 * b2 - a2 * b1
    V = [(s0, t0) + tuple(c0), (s1, t1) + tuple(c1), (s2, t2) + tuple(c2)]
    def f(p):
        da, db = p[ia] - p0[ia], p[ib] - p0[ib]
        u = (da * b2 - db * a2) / det; w = (a1 * db - b1 * da) / det
        return tuple(V[0][i] + u * (V[1][i] - V[0][i]) + w * (V[2][i] - V[0][i]) for i in range(5))
    return f

# ---------------- main dimensions ----------------
XGW = -2952                      # heli car end face (room 54 / 55 portal)
XR, XRI = -2967, -2969           # loco rear end: outer face, inner face
ZO0, ZO1 = -65, 5                # outer body sides
ZI0, ZI1 = -63, 3                # inner wall faces
ZC = -30
YB, YF = 21, 25                  # body bottom, floor
YS, YSI = 72, 70                 # outer / inner side wall top (start of the roof arc)
ROUT = [(0, 72), (1, 75), (2, 77), (4, 79), (7, 81), (12, 82), (20, 83)]   # (d from the side face, y), flat to the centre
RIN = [(0, 70), (1, 73), (2, 75), (4, 77), (7, 79), (12, 80), (20, 81)]
# nose (side profile, x, y)
XNOSE, XBON, XWS = -3362, -3358, -3348        # nose plate, bonnet/sill, windscreen top = front roof cap
YNOSE, YSILL = 46, 50
XWSI0, YWSI0, XWSI1 = -3356, 48, -3346        # inner windscreen line (-3356,48) -> (-3346,70)
XCAPI = -3346
# rooms along x (inner)
XV0 = -2992                      # rear vestibule XRI..XV0
XRAD0, XRAD1 = -2994, -3050      # cooling unit
XCMP0, XCMP1 = -3056, -3084      # compressor
XDS0, XDS1 = -3090, -3224        # diesel frame
XGEN0, XGEN1 = -3228, -3266      # traction generator
XFV1 = -3290                     # front vestibule -3266..-3290 (side doors), cabinets -3290..-3298
XBH0, XBH1 = -3298, -3301        # bulkhead (engine side, cab side)
XDESK = -3334                    # front of the control desk
ZE0, ZE1 = -45, -15              # equipment line
LZ0, LZ1, LY1 = -38, -21, 60     # door openings (rear end, bulkhead) = the heli car's loco door
ZGI0, ZGI1, YGI = -39, -20, 63   # bellows inner
ZGO0, ZGO1, YGO0, YGO1 = -42, -17, 20, 67
# openings (shared by the outer and the inner skin)
WIN_SIDE = [(-3075, -3065, 54, 64), (-3155, -3145, 54, 64), (-3245, -3235, 54, 64)]   # engine room (x0,x1,y0,y1)
WIN_CAB = [(-3332, -3312, 50, 66)]
LOUVRE = [(-3046, -2996, 50, 68)]
SDOOR = (-3290, -3274, 25, 66)   # side entrance doors (closed): x0 x1 y0 y1
SDOOR_WIN = (-3286, -3278, 52, 62)
WIN_REAR = [(-56, -46, 48, 60), (-14, -4, 48, 60)]       # rear end (z0,z1,y0,y1)
WS_Z = [(-61, -33), (-27, 1)]    # windscreen panes z ranges
WS_T = (0.10, 0.90)              # along the slant (0 = sill, 1 = top)

def arc_y(P, d):
    for k in range(len(P) - 1):
        if P[k][0] <= d <= P[k + 1][0]:
            t = (d - P[k][0]) / float(P[k + 1][0] - P[k][0]); return P[k][1] + t * (P[k + 1][1] - P[k][1])
    return P[-1][1]
def roof_out(z): return arc_y(ROUT, min(z - ZO0, ZO1 - z))
def roof_in(z): return arc_y(RIN, min(z - ZI0, ZI1 - z))
ZARC_O = sorted({ZO0 + d for d, y in ROUT} | {ZO1 - d for d, y in ROUT})
ZARC_I = sorted({ZI0 + d for d, y in RIN} | {ZI1 - d for d, y in RIN})

# ---------------- lighting ----------------
LAMPS = []        # (pos, I, R, colour)
OCC = []          # occluder boxes (x0,x1,y0,y1,z0,z1) for the interior lamps
LCOL = (1.0, 0.86, 0.64)
def occluded(p, lp):
    d = [lp[i] - p[i] for i in range(3)]
    for b in OCC:
        t0, t1 = 0.02, 0.98
        ok = True
        for i in range(3):
            lo, hi = b[2 * i] + 0.05, b[2 * i + 1] - 0.05
            if abs(d[i]) < 1e-9:
                if not (lo < p[i] < hi): ok = False; break
            else:
                a, c = (lo - p[i]) / d[i], (hi - p[i]) / d[i]
                if a > c: a, c = c, a
                t0, t1 = max(t0, a), min(t1, c)
                if t0 >= t1: ok = False; break
        if ok: return True
    return False
def light_in(p, n, amb=0.27):
    x, y, z = p
    dz = min(abs(z - ZI0), abs(z - ZI1)); dy = abs(y - YF)
    occ = 1 - 0.18 * math.exp(-dz / 4.0) * math.exp(-dy / 5.0) - 0.10 * math.exp(-dy / 2.5)
    r = g = b = 0.0
    q = [p[i] + 0.4 * n[i] for i in range(3)]
    for (lp, I, R, col) in LAMPS:
        d = [lp[i] - p[i] for i in range(3)]; dd = math.sqrt(sum(t * t for t in d)) or 1
        if dd > 2.6 * R: continue
        lam = sum(d[i] * n[i] for i in range(3)) / dd
        if lam <= -0.2: continue
        f = I * math.exp(-(dd / R) ** 2) * (0.30 + 0.70 * max(0.0, lam))
        if f < 0.01: continue
        if occluded(q, lp): f *= 0.18
        r += f * col[0]; g += f * col[1]; b += f * col[2]
    c = [amb * 0.95 + r, amb * 0.92 + g, amb * 0.86 + b]
    return [max(14, min(255, int(round(255 * v * occ)))) for v in c]
def light_out(p, n):
    x, y, z = p
    v = 0.25 + 0.27 * max(0.0, n[1]) + 0.10 * max(0.0, -n[0]) + 0.03 * max(0.0, n[0]) - 0.13 * max(0.0, -n[1])
    if y < YB + 0.5: v *= 0.72 if ZO0 - 1 <= z <= ZO1 + 1 else 0.85
    if y < 10: v *= 0.85
    c = [v * 0.97, v * 0.99, v * 1.03]
    return [max(12, min(255, int(round(255 * t)))) for t in c]
def light_gang(p, n):
    c = light_in(p, n, amb=0.22); return c

# ---------------- quads ----------------
quads = []
CTX = {'L': 'out'}
def Q(tex, p, nrm, uv, emis=False, vn=None, L=None):
    # the renderer shows picture row (1 - v): textures with lettering/pictograms need v flipped, both for
    # explicit corner uvs and for projected (callable) uvs
    if tex in FLIPV:
        if callable(uv): uv = (lambda f: (lambda x, y, z: (lambda t: (t[0], 1.0 - t[1]))(f(x, y, z))))(uv)
        else: uv = [(a, 1.0 - b) for a, b in uv]
    quads.append((tex, [tuple(q) for q in p], nrm, uv, emis, vn, L or CTX['L']))
def seg(a, b, step):
    n = max(1, int(math.ceil(abs(b - a) / step - 1e-6))); return [a + (b - a) * i / n for i in range(n + 1)]
def uvp(S=18.0):
    def f(nrm):
        ax = max(range(3), key=lambda i: abs(nrm[i]))
        if ax == 1: return lambda x, y, z: (x / S, z / S)
        if ax == 0: return lambda x, y, z: (z / S, (120 - y) / S)
        return lambda x, y, z: (x / S, (120 - y) / S)
    return f
uv_plain = uvp(18.0)
FN = {'x': (-1, 0, 0), 'X': (1, 0, 0), 'y': (0, -1, 0), 'Y': (0, 1, 0), 'z': (0, 0, -1), 'Z': (0, 0, 1)}
def box(x0, x1, y0, y1, z0, z1, tex, faces='xXyYzZ', S=18.0, tf=None, emis=False):
    """tf: optional dict face -> tex override"""
    x0, x1 = min(x0, x1), max(x0, x1); y0, y1 = min(y0, y1), max(y0, y1); z0, z1 = min(z0, z1), max(z0, z1)
    for ax, (a, b), lo, hi in ((0, (x0, x1), 'x', 'X'), (1, (y0, y1), 'y', 'Y'), (2, (z0, z1), 'z', 'Z')):
        if (b - a) / S > 24:
            m = round((a + b) / 2.0)
            lim = [[x0, x1], [y0, y1], [z0, z1]]
            l1 = [list(t) for t in lim]; l1[ax][1] = m
            l2 = [list(t) for t in lim]; l2[ax][0] = m
            box(*l1[0], *l1[1], *l1[2], tex, faces=faces.replace(hi, ''), S=S, tf=tf, emis=emis)
            box(*l2[0], *l2[1], *l2[2], tex, faces=faces.replace(lo, ''), S=S, tf=tf, emis=emis)
            return
    F = {'x': [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)],
         'X': [(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)],
         'y': [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)],
         'Y': [(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)],
         'z': [(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)],
         'Z': [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]}
    for f in faces:
        t = (tf or {}).get(f, tex)
        Q(t, F[f], FN[f], uvp(S)(FN[f]), emis=emis)
def prism(poly, z0, z1, tex, cap_tex=None, S=18.0, smooth=False, uvfun=None):
    """extrude a closed (x, y) polygon along z; poly CCW or CW, normals derived outward from the centroid"""
    cx = sum(p[0] for p in poly) / len(poly); cy = sum(p[1] for p in poly) / len(poly)
    n = len(poly); per = 0.0; acc = [0.0]
    for k in range(n):
        a, b = poly[k], poly[(k + 1) % n]; per += math.hypot(b[0] - a[0], b[1] - a[1]); acc.append(per)
    for k in range(n):
        a, b = poly[k], poly[(k + 1) % n]
        ex, ey = b[0] - a[0], b[1] - a[1]; L = math.hypot(ex, ey)
        nx, ny = ey / L, -ex / L
        mx, my = (a[0] + b[0]) / 2 - cx, (a[1] + b[1]) / 2 - cy
        if nx * mx + ny * my < 0: nx, ny = -nx, -ny
        P = [(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)]
        if uvfun: uv = uvfun(k, acc[k], acc[k + 1], z0, z1)
        else: uv = [(acc[k] / S, z0 / S), (acc[k + 1] / S, z0 / S), (acc[k + 1] / S, z1 / S), (acc[k] / S, z1 / S)]
        Q(tex, P, (nx, ny, 0), uv)
    ct = cap_tex if cap_tex is not None else tex
    for zz, nzz in ((z0, -1), (z1, 1)):
        for k in range(1, n - 1, 2):
            ids = [0, k, k + 1, min(k + 2, n - 1)]
            P = [(poly[i][0], poly[i][1], zz) for i in ids]
            Q(ct, P, (0, 0, nzz), uvp(S)((0, 0, nzz)))
def cyl_x(x0, x1, yc, zc, r, tex, seg_n=12, caps=True, cap_tex=None, S=None):
    """cylinder along x"""
    pts = [(yc + r * math.cos(2 * math.pi * k / seg_n), zc + r * math.sin(2 * math.pi * k / seg_n)) for k in range(seg_n)]
    circ = 2 * math.pi * r
    for k in range(seg_n):
        (ya, za), (yb, zb) = pts[k], pts[(k + 1) % seg_n]
        am = 2 * math.pi * (k + 0.5) / seg_n
        n = (0, math.cos(am), math.sin(am))
        ua, ub = k / float(seg_n), (k + 1) / float(seg_n)
        L = (x1 - x0) / (S or circ)
        Q(tex, [(x0, ya, za), (x1, ya, za), (x1, yb, zb), (x0, yb, zb)], n, [(0, ua), (L, ua), (L, ub), (0, ub)],
          vn=[(0, math.cos(2 * math.pi * k / seg_n), math.sin(2 * math.pi * k / seg_n))] * 2 + [(0, math.cos(2 * math.pi * (k + 1) / seg_n), math.sin(2 * math.pi * (k + 1) / seg_n))] * 2)
    if caps:
        ct = cap_tex if cap_tex is not None else tex
        for xx, nx in ((x0, -1), (x1, 1)):
            for k in range(1, seg_n - 1, 2):
                ids = [0, k, k + 1, min(k + 2, seg_n - 1)]
                P = [(xx, pts[i][0], pts[i][1]) for i in ids]
                Q(ct, P, (nx, 0, 0), [(0.5 + (pts[i][1] - zc) / (2.2 * r), 0.5 - (pts[i][0] - yc) / (2.2 * r)) for i in ids])
def cyl_z(z0, z1, xc, yc, r, tex, seg_n=16, cap_tex=None, cap_uv=True, tread_tex=None):
    pts = [(xc + r * math.cos(2 * math.pi * k / seg_n), yc + r * math.sin(2 * math.pi * k / seg_n)) for k in range(seg_n)]
    for k in range(seg_n):
        (xa, ya), (xb, yb) = pts[k], pts[(k + 1) % seg_n]
        am = 2 * math.pi * (k + 0.5) / seg_n
        Q(tread_tex or tex, [(xa, ya, z0), (xb, yb, z0), (xb, yb, z1), (xa, ya, z1)], (math.cos(am), math.sin(am), 0),
          [(k / 4.0, 0), ((k + 1) / 4.0, 0), ((k + 1) / 4.0, (z1 - z0) / 8.0), (k / 4.0, (z1 - z0) / 8.0)])
    ct = cap_tex if cap_tex is not None else tex
    for zz, nzz in ((z0, -1), (z1, 1)):
        for k in range(1, seg_n - 1, 2):
            ids = [0, k, k + 1, min(k + 2, seg_n - 1)]
            P = [(pts[i][0], pts[i][1], zz) for i in ids]
            Q(ct, P, (0, 0, nzz), [(0.5 + (pts[i][0] - xc) / (2.0 * r), 0.5 - (pts[i][1] - yc) / (2.0 * r)) for i in ids])

# ---------------- generic planar wall with openings ----------------
def wall(tex, M, nrm, us, vbot, vtop, rects=(), du=16.0, vlev=(), uvf=None):
    """M(u, v) -> (x, y, z). us: u breakpoints (ends + slope breaks of vbot/vtop). rects: (u0,u1,v0,v1,kind) with
    kind None = hole, or (tex, uvfun_or_corners) = filled with another material. Every rect edge is a grid line,
    so the openings are exact and shared with the other skin."""
    ub = set(us)
    rects = [r for r in rects if min(us) <= r[0] and r[1] <= max(us)]
    for r in rects: ub |= {r[0], r[1]}
    ub = sorted(ub)
    allu = []
    for i in range(len(ub) - 1):
        s = seg(ub[i], ub[i + 1], du); allu += s[:-1]
    allu.append(ub[-1])
    levels = set(vlev)
    for r in rects: levels |= {r[2], r[3]}
    levels = sorted(levels)
    for i in range(len(allu) - 1):
        ua, ub_ = allu[i], allu[i + 1]; um = (ua + ub_) / 2
        ba, bb, ta, tb = vbot(ua), vbot(ub_), vtop(ua), vtop(ub_)
        if max(ta - ba, tb - bb) < 0.05: continue
        lo, hi = max(ba, bb), min(ta, tb)
        lv = [v for v in levels if lo + 0.05 < v < hi - 0.05]
        rows = [((ba, bb))] + [(v, v) for v in lv] + [((ta, tb))]
        for j in range(len(rows) - 1):
            (a0, b0), (a1, b1) = rows[j], rows[j + 1]
            vm = (a0 + b0 + a1 + b1) / 4
            kind = 'wall'
            for r in rects:
                if r[0] < um < r[1] and r[2] < vm < r[3]: kind = r[4]; rr = r; break
            if kind is None: continue
            P = [M(ua, a0), M(ub_, b0), M(ub_, b1), M(ua, a1)]
            if kind == 'wall':
                Q(tex, P, nrm, uvf)
            else:
                t2, f2 = kind
                if callable(f2): Q(t2, P, nrm, f2)
                else:
                    # corner atlas rect (s0, s1, t0, t1): map (u, v) inside rr linearly
                    s0, s1, t0, t1 = f2
                    def mp(u, v):
                        fu = (u - rr[0]) / (rr[1] - rr[0]); fv = (v - rr[2]) / (rr[3] - rr[2])
                        return (s0 + (s1 - s0) * fu, t1 + (t0 - t1) * fv)
                    Q(t2, P, nrm, [mp(ua, a0), mp(ub_, b0), mp(ub_, b1), mp(ua, a1)])
def reveal(tex, A, B, inward, S=10.0):
    """A, B: matching corner loops (outer skin, inner skin) of one opening; quads A[k]A[k+1]B[k+1]B[k];
    normal points into the opening (towards its centre)"""
    n = len(A)
    cx = [sum(p[i] for p in A + B) / (2 * n) for i in range(3)]
    for k in range(n):
        a0, a1, b0, b1 = A[k], A[(k + 1) % n], B[k], B[(k + 1) % n]
        e1 = [a1[i] - a0[i] for i in range(3)]; e2 = [b0[i] - a0[i] for i in range(3)]
        nn = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
        L = math.sqrt(sum(t * t for t in nn)) or 1; nn = [t / L for t in nn]
        m = [(a0[i] + a1[i]) / 2 - cx[i] for i in range(3)]
        if sum(nn[i] * m[i] for i in range(3)) > 0: nn = [-t for t in nn]
        L0 = math.sqrt(sum(t * t for t in e1)); L1 = math.sqrt(sum(t * t for t in e2))
        Q(tex, [a0, a1, b1, b0], tuple(nn), [(0, 0), (L0 / S, 0), (L0 / S, L1 / S), (0, L1 / S)], L=inward)
def ring(tex, M, nrm, u0, u1, v0, v1, w=1.0, proud=1.0, L=None):
    """rubber/steel frame around a rectangular opening, proud of the wall: face ring + outer edge"""
    pass

def frame_ring(P, nrm, tex, w=1.0, d=1.0, skip_bottom=False):
    """P(u, v) -> xyz on the wall plane; the frame covers u0-w..u1+w, v0-w..v1+w around the opening (u0,u1,v0,v1)
    and stands d proud along nrm: front ring (4) + outer edge (4) + inner edge (4)"""
    pass
def _ring(M, nrm, u0, u1, v0, v1, tex, w=1.0, d=1.0, nob=False):
    off = lambda p: tuple(p[i] + nrm[i] * d for i in range(3))
    I = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
    O = [(u0 - w, v0 - (0 if nob else w)), (u1 + w, v0 - (0 if nob else w)), (u1 + w, v1 + w), (u0 - w, v1 + w)]
    cu, cv = (u0 + u1) / 2.0, (v0 + v1) / 2.0
    for k in range(4):
        if nob and k == 0: continue
        a, b = I[k], I[(k + 1) % 4]; c, e = O[(k + 1) % 4], O[k]
        Q(tex, [off(M(*a)), off(M(*b)), off(M(*c)), off(M(*e))], nrm, [(0, 0), (1, 0), (1, 0.15), (0, 0.15)])
        for (p, q, outer) in ((a, b, False), (e, c, True)):
            mu, mv = (p[0] + q[0]) / 2.0 - cu, (p[1] + q[1]) / 2.0 - cv
            # edge normal in the wall plane: outward for the outer edge, towards the centre for the inner one
            A, B = M(*p), M(*q)
            C0 = M(cu, cv)
            mid = [(A[i] + B[i]) / 2.0 - C0[i] for i in range(3)]
            L = math.sqrt(sum(t * t for t in mid)) or 1
            n2 = [t / L for t in mid]
            ed = [B[i] - A[i] for i in range(3)]
            proj = sum(n2[i] * ed[i] for i in range(3)) / (sum(t * t for t in ed) or 1)
            n2 = [n2[i] - proj * ed[i] for i in range(3)]
            L = math.sqrt(sum(t * t for t in n2)) or 1; n2 = tuple((t / L) * (1 if outer else -1) for t in n2)
            Q(tex, [A, B, off(B), off(A)], n2, [(0, 0), (1, 0), (1, 0.15), (0, 0.15)])
    if nob:
        for (p, q) in ((O[0], I[0]), (I[1], O[1])):
            pass
def frame_z(zw, s, x0, x1, y0, y1, tex, w=1, d=1):
    nob = y0 <= YF + 0.01
    _ring(lambda u, v: (u, v, zw), (0, 0, s), x0, x1, y0, y1, tex, w, d, nob)
def frame_x(xw, s, z0, z1, y0, y1, tex, w=1, d=1):
    nob = y0 <= YF + 0.01
    _ring(lambda u, v: (xw, v, u), (s, 0, 0), z0, z1, y0, y1, tex, w, d, nob)

def nz(n):
    L = math.sqrt(sum(t * t for t in n)) or 1; return tuple(t / L for t in n)
# =====================================================================================================
# v4b: ROM exterior untouched; the interior is fitted INSIDE the original shell
#   ROM cab   : x -2967..-3021, sides z -65 / 5 (slanting in to -61 / 1 above y 52), roof 72/78/81
#   ROM hood  : x -3021..-3295, walls z -57 / -2 (y 29..72), roof 72/78/81
# =====================================================================================================
XR, XRI = -2967, -2969            # ROM rear face / inner rear wall
XCF, XBH = -3019, -3023           # cab-side bulkhead face / engine-room-side bulkhead face (ROM cab|hood joint at -3021)
XFR = -3293                       # inner front wall of the engine room (ROM hood ends at -3295)
LYR = 51                          # rear door top: stays in the ROM lower plate (painted windows start at y 52)
LYB = 66                          # bulkhead door top (v4d: was 60)
# v4d (Rudi 21:14 "ich stucke hier fest"): the bulkhead door is as wide as the cab aisle between
# the desks (z -40..-18 = 22, was 17) and the doorway is open - no leaf in the passage
LZB0, LZB1 = -40, -18
def csl(y): return max(0.0, y - 52) * 0.2
def zc0(y): return -63 + csl(y)
def zc1(y): return 3 - csl(y)
CAB_TOP = [(-63, 52), (-59.4, 70), (-52, 75.8), (-30, 78.8), (-7, 75.8), (-0.6, 70), (3, 52)]
HOOD_TOP = [(-55, 70), (-51.5, 75.5), (-30, 78.8), (-7.5, 75.5), (-4, 70)]
ZH0, ZH1 = -55, -4
def pl(P, z):
    for k in range(len(P) - 1):
        if P[k][0] <= z <= P[k + 1][0]:
            t = (z - P[k][0]) / float(P[k + 1][0] - P[k][0]); return P[k][1] + t * (P[k + 1][1] - P[k][1])
    return P[0][1] if z < P[0][0] else P[-1][1]
def cab_top(z): return pl(CAB_TOP, z)
def hood_top(z): return pl(HOOD_TOP, z)
# ROM outer profiles (for the containment check)
ROM_CAB_ROOF = [(-61, 72), (-53, 78), (-30, 81), (-6, 78), (1, 72)]
ROM_HOOD_ROOF = [(-57, 72), (-53, 78), (-30, 81), (-6, 78), (-2, 72)]
def inside_rom(p, eps=0.35):
    x, y, z = p
    if -3021 - eps <= x <= -2967 + eps:
        if y < 23 - eps: return False
        if not (-65 + csl(min(y, 72)) - eps <= z <= 5 - csl(min(y, 72)) + eps): return False
        return y <= pl(ROM_CAB_ROOF, min(max(z, -61), 1)) + eps
    if -3295 - eps <= x < -3021:
        if y < 3 - eps: return False
        if y >= 29: return -57 - eps <= z <= -2 + eps and y <= pl(ROM_HOOD_ROOF, min(max(z, -57), -2)) + eps
        return -65 - eps <= z <= 5 + eps
    return False

def light_in(p, n, amb=0.27):
    x, y, z = p
    za, zb = (-63, 3) if x > XCF - 0.5 else (ZH0, ZH1)
    dz = min(abs(z - za), abs(z - zb)); dy = abs(y - YF)
    occ = 1 - 0.18 * math.exp(-dz / 4.0) * math.exp(-dy / 5.0) - 0.10 * math.exp(-dy / 2.5)
    r = g = b = 0.0
    q = [p[i] + 0.4 * n[i] for i in range(3)]
    for (lp, I, R_, col) in LAMPS:
        d = [lp[i] - p[i] for i in range(3)]; dd = math.sqrt(sum(t * t for t in d)) or 1
        if dd > 2.6 * R_: continue
        lam = sum(d[i] * n[i] for i in range(3)) / dd
        if lam <= -0.2: continue
        f = I * math.exp(-(dd / R_) ** 2) * (0.30 + 0.70 * max(0.0, lam))
        if f < 0.01: continue
        if occluded(q, lp): f *= 0.18
        r += f * col[0]; g += f * col[1]; b += f * col[2]
    c = [amb * 0.95 + r, amb * 0.92 + g, amb * 0.86 + b]
    return [max(14, min(255, int(round(255 * v * occ)))) for v in c]
def light_gang(p, n): return light_in(p, n, amb=0.22)

# ---------------- ROM patches (re-tessellated original faces) ----------------
def patch(tex, M, u0, u1, v0, v1, holes, amap, nrm):
    us = sorted({u0, u1} | {h[k] for h in holes for k in (0, 1) if u0 < h[k] < u1})
    vv = sorted({v0, v1} | {h[k] for h in holes for k in (2, 3) if v0 < h[k] < v1})
    for i in range(len(us) - 1):
        for j in range(len(vv) - 1):
            um, vm = (us[i] + us[i + 1]) / 2.0, (vv[j] + vv[j + 1]) / 2.0
            if any(h[0] < um < h[1] and h[2] < vm < h[3] for h in holes): continue
            P = [M(us[i], vv[j]), M(us[i + 1], vv[j]), M(us[i + 1], vv[j + 1]), M(us[i], vv[j + 1])]
            A = [amap(p) for p in P]
            Q(tex, P, nrm, [(a[0] / 1024.0, a[1] / 1024.0) for a in A], emis=[tuple(int(round(max(0, min(255, c)))) for c in a[2:5]) for a in A], L='rom')
DOOR_R = (LZ0, LZ1, YF, LYR)
patch(0x592, lambda u, v: (XR, v, u), -65, 5, 16, 29, [DOOR_R], affine(ROMSEL['rear_lo'][0], 2, 1), (1, 0, 0))
patch(0x592, lambda u, v: (XR, v, u), -65, 5, 29, 52, [DOOR_R], affine(ROMSEL['rear_hi'][0], 2, 1), (1, 0, 0))
patch(0x592, lambda u, v: (u, 29, v), -3295, -3021, -65, 5, [(-3295, -3021, -57, -2)], affine(ROMSEL['deck'][0], 0, 2), (0, 1, 0))

# =====================================================================================================
# GANGWAY (bellows between the heli car end x -2952 and the ROM rear face x -2967); its top falls from the car's
# door height to just under the loco's painted rear windows so the ROM rear end stays fully visible
# =====================================================================================================
YGO_T = {XGW: 67, XR: 53}         # outer top at the car / at the loco
YGI_T = {XGW: 63, XR: 52}         # inner top
def uv_bel(x, y, z): return ((x - XGW) / 3.0, (67 - y) / 16.0)
def uv_belz(x, y, z): return ((x - XGW) / 3.0, z / 16.0)
def bel_side(zw, n, y0, top, rows):
    for k in range(rows):
        t0, t1 = k / float(rows), (k + 1) / float(rows)
        ya = lambda x, t: y0 + t * (top[x] - y0)
        Q(L_BELLOWS, [(XR, ya(XR, t0), zw), (XGW, ya(XGW, t0), zw), (XGW, ya(XGW, t1), zw), (XR, ya(XR, t1), zw)], n, uv_bel)
CTX['L'] = 'out'
for zw, n in ((ZGO0, (0, 0, -1)), (ZGO1, (0, 0, 1))): bel_side(zw, n, YGO0, YGO_T, 3)
_d = (XGW - XR, YGO_T[XGW] - YGO_T[XR]); _l = math.hypot(*_d); NBT = (-_d[1] / _l, _d[0] / _l, 0)
Q(L_BELLOWS, [(XR, YGO_T[XR], ZGO0), (XGW, YGO_T[XGW], ZGO0), (XGW, YGO_T[XGW], ZGO1), (XR, YGO_T[XR], ZGO1)], NBT, uv_belz)
Q(L_BELLOWS, [(XR, YGO0, ZGO0), (XGW, YGO0, ZGO0), (XGW, YGO0, ZGO1), (XR, YGO0, ZGO1)], (0, -1, 0), uv_belz)
CTX['L'] = 'gang'
for zw, n in ((ZGI0, (0, 0, 1)), (ZGI1, (0, 0, -1))): bel_side(zw, n, YF, YGI_T, 3)
Q(L_BELLOWS, [(XR, YGI_T[XR], ZGI0), (XGW, YGI_T[XGW], ZGI0), (XGW, YGI_T[XGW], ZGI1), (XR, YGI_T[XR], ZGI1)], (-NBT[0], -NBT[1], 0), uv_belz)
Q(T_STEEL, [(XR, YF, ZGI0), (XGW, YF, ZGI0), (XGW, YF, ZGI1), (XR, YF, ZGI1)], (0, 1, 0),
  lambda x, y, z: ((x - XGW) / 15.0, (z - ZGI0) / 19.0 * 1.25))
reveal(T_STEEL, [(XR, YF, LZ0), (XR, YF, LZ1), (XR, LYR, LZ1), (XR, LYR, LZ0)], [(XRI, YF, LZ0), (XRI, YF, LZ1), (XRI, LYR, LZ1), (XRI, LYR, LZ0)], 'gang', S=6.0)

# =====================================================================================================
# CAB SHELL (inside the ROM cab, 2 units in from every ROM face)
# =====================================================================================================
CTX['L'] = 'in'
S_IN = 24.0
def uv_inw(x, y, z): return (x / S_IN, (70 - y) / S_IN)
def uv_ine(x, y, z): return (z / S_IN, (70 - y) / S_IN)
WIN_CS = (-3017, -2994, 54, 69)                     # ROM 0x361 side window glass (both sides)
CDOOR = (-2989, -2970, 27, 68)                      # ROM 0x35e side door, inner leaf (closed)
WIN_RE = [(-57, -34, 54, 69), (-26, -2, 54, 69)]    # ROM 0x361 rear windows glass
for s in (1, -1):
    zf = zc0 if s > 0 else zc1
    zo = (lambda y: math.ceil(-65 + csl(y))) if s > 0 else (lambda y: math.floor(5 - csl(y)))   # on/just inside the ROM face (int grid)
    M = lambda u, v, zf=zf: (u, v, zf(v))
    rects = [WIN_CS + (None,), CDOOR + ((T_DOOR, lambda x, y, z: ((x - CDOOR[0]) / 19.0, (CDOOR[3] - y) / 41.0)),)]
    wall(L_CABWALL, M, (0, 0.2 * s, s), [XCF, XRI], lambda u: YF, lambda u: 70, rects, du=13, vlev=[44, 52], uvf=uv_inw)
    x0, x1, y0, y1 = WIN_CS
    reveal(T_GREEN, [(x0, y0, zo(y0)), (x1, y0, zo(y0)), (x1, y1, zo(y1)), (x0, y1, zo(y1))],
           [(x0, y0, zf(y0)), (x1, y0, zf(y0)), (x1, y1, zf(y1)), (x0, y1, zf(y1))], 'in', S=6.0)
    _ring(M, (0, 0, s), x0, x1, y0, y1, T_STEEL, 1, 0.8)
    _ring(M, (0, 0, s), CDOOR[0], CDOOR[1], CDOOR[2], CDOOR[3], T_STEEL, 1, 0.8)
    zh = zf(44) + s * 0.0
    za, zb = sorted((zh, zh + s * 2)); box(CDOOR[1] - 4, CDOOR[1] - 2, 42, 45, za, zb, T_STEEL, S=4.0)    # door handle
CAB_US = [z for z, y in CAB_TOP]
# rear wall (inside) with the gangway door and the two ROM rear windows
REAR_RECTS = [DOOR_R + (None,)] + [w + (None,) for w in WIN_RE]
wall(L_CABWALL, lambda u, v: (XRI, v, u), (-1, 0, 0), CAB_US, lambda u: YF, cab_top, REAR_RECTS, du=13, vlev=[44], uvf=uv_ine)
for (z0, z1, y0, y1) in WIN_RE:
    reveal(T_GREEN, [(XR, y0, z0), (XR, y0, z1), (XR, y1, z1), (XR, y1, z0)], [(XRI, y0, z0), (XRI, y0, z1), (XRI, y1, z1), (XRI, y1, z0)], 'in', S=6.0)
    frame_x(XRI, -1, z0, z1, y0, y1, T_STEEL, d=0.8)
frame_x(XRI, -1, LZ0, LZ1, YF, LYR, T_STEEL, d=0.8)
# roofs (inside)
def rooff(tex, P, x0, x1, step=26, S=24.0):
    L = [0.0]
    for k in range(1, len(P)): L.append(L[-1] + math.hypot(P[k][0] - P[k - 1][0], P[k][1] - P[k - 1][1]))
    ns = []
    for k in range(len(P) - 1):
        dz, dy = P[k + 1][0] - P[k][0], P[k + 1][1] - P[k][1]; l = math.hypot(dz, dy); ns.append((0, -dz / l, dy / l))
    vn = []
    for k in range(len(P)):
        a = ns[max(0, k - 1)]; b = ns[min(len(ns) - 1, k)]; vn.append(nz(tuple(a[i] + b[i] for i in range(3))))
    xs_ = seg(x0, x1, step)
    for k in range(len(P) - 1):
        (za, ya), (zb, yb) = P[k], P[k + 1]
        for i in range(len(xs_) - 1):
            xa, xb = xs_[i], xs_[i + 1]
            Q(tex, [(xa, ya, za), (xb, ya, za), (xb, yb, zb), (xa, yb, zb)], ns[k],
              [(xa / S, L[k] / S), (xb / S, L[k] / S), (xb / S, L[k + 1] / S), (xa / S, L[k + 1] / S)], vn=[vn[k], vn[k], vn[k + 1], vn[k + 1]])
rooff(L_CABWALL, CAB_TOP[1:-1], XCF, XRI)
rooff(L_INWALL, HOOD_TOP, XFR, XBH)
# bulkhead cab | engine room (open doorway, v4d); the ROM cab front strips (x -3021) are covered from inside
BH_HOLE = [(LZB0, LZB1, YF, LYB, None)]
wall(L_CABWALL, lambda u, v: (XCF, v, u), (1, 0, 0), CAB_US, lambda u: YF, cab_top, BH_HOLE, du=13, vlev=[44], uvf=uv_ine)
wall(L_INWALL, lambda u, v: (XBH, v, u), (-1, 0, 0), [z for z, y in HOOD_TOP], lambda u: YF, hood_top, BH_HOLE, du=13, vlev=[44], uvf=uv_ine)
reveal(T_STEEL, [(XCF, YF, LZB0), (XCF, YF, LZB1), (XCF, LYB, LZB1), (XCF, LYB, LZB0)], [(XBH, YF, LZB0), (XBH, YF, LZB1), (XBH, LYB, LZB1), (XBH, LYB, LZB0)], 'in', S=6.0)
frame_x(XCF, 1, LZB0, LZB1, YF, LYB, T_STEEL, d=0.8)
frame_x(XBH, -1, LZB0, LZB1, YF, LYB, T_STEEL, d=0.8)
# v4d: no door leaf any more - the old one stood open into the cab right at the door edge and,
# with the cooling unit only 8 behind the bulkhead, left a slot narrower than Bond (diameter 9)
# engine room shell: side walls (radiator grilles inside the ROM louvre positions), front wall
LOUV = [(-3061, -3045), (-3100, -3084), (-3244, -3201)]
for zw, s in ((ZH0, 1), (ZH1, -1)):
    rects = [(x0, x1, 33, 65, (L_RADIATOR, lambda x, y, z: (x / 17.0, (65 - y) / 16.0))) for (x0, x1) in LOUV]
    wall(L_INWALL, lambda u, v, zw=zw: (u, v, zw), (0, 0, s), [XFR, XBH], lambda u: YF, lambda u: 70, rects, du=22, vlev=[44], uvf=uv_inw)
    for (x0, x1) in LOUV: frame_z(zw, s, x0, x1, 33, 65, T_STEEL, d=0.8)
wall(L_INWALL, lambda u, v: (XFR, v, u), (1, 0, 0), [z for z, y in HOOD_TOP], lambda u: YF, hood_top, [], du=13, vlev=[44], uvf=uv_ine)
def floor(tex, x0, x1, z0, z1, nx, nzt, skip=()):
    tx = (x1 - x0) / float(nx); tz = (z1 - z0) / float(nzt)
    for i in range(0, nx, 2):
        xa, xb = x0 + i * tx, x0 + min(nx, i + 2) * tx
        for j in range(nzt):
            za, zb = z0 + j * tz, z0 + (j + 1) * tz
            if any(s0 <= min(xa, xb) and max(xa, xb) <= s1 and t0 <= za and zb <= t1 for (s0, s1, t0, t1) in skip): continue
            Q(tex, [(xa, YF, za), (xb, YF, za), (xb, YF, zb), (xa, YF, zb)], (0, 1, 0),
              lambda x, y, z, x0=x0, tx=tx, tz=tz, z0=z0: ((x - x0) / tx, (z - z0) / tz))

# =====================================================================================================
# ENGINE ROOM EQUIPMENT (narrow hood: machines on the centre line z -40..-19, walkways ~15 wide either side)
# =====================================================================================================
CTX['L'] = 'in'
def mach(x0, x1, y0, y1, z0, z1, tex, faces='xXzZY', tf=None, S=18.0, occ=True):
    box(x0, x1, y0, y1, z0, z1, tex, faces=faces, tf=tf, S=S)
    if occ: OCC.append((min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1), min(z0, z1), max(z0, z1)))
FOOT = []
EZ0, EZ1 = -40, -19
# cooling unit (radiator sections facing the walkways, fan shroud up under the roof)
XRAD0, XRAD1 = -3049, -3078      # v4d: starts 26 behind the bulkhead (was -3031: 8 = narrower than Bond)
mach(XRAD1, XRAD0, YF, 68, EZ0, EZ1, L_ENGINE, tf={'z': L_RADIATOR, 'Z': L_RADIATOR}, S=20.0); FOOT.append((XRAD1, XRAD0, EZ0, EZ1))
mach(XRAD1 + 2, XRAD0 - 2, 68, 76.5, -38, -21, L_ENGINE, faces='xXzZ', S=16.0)
for zw in (EZ0, EZ1):
    s = -1 if zw == EZ0 else 1
    za, zb = sorted((zw, zw + 2 * s))
    box(XRAD1 + 2, XRAD0 - 2, 64, 66, za, zb, L_PIPE, faces='xXyYzZ', S=8.0)
    box(XRAD1 + 2, XRAD0 - 2, 28, 30, za, zb, L_PIPE, faces='xXyYzZ', S=8.0)
# compressor
XCMP0, XCMP1 = -3082, -3104
mach(XCMP1, XCMP0, YF, 38, -38, -21, L_ENGINE, S=14.0); FOOT.append((XCMP1, XCMP0, -38, -21))
for xc in (-3088, -3098):
    mach(xc - 4, xc + 4, 38, 50, -35, -24, L_CYLHEAD, faces='xXzZ', S=12.0)
    mach(xc - 5, xc + 5, 50, 53, -36, -23, T_STEEL, faces='xXzZY', S=8.0, occ=False)
box(-3094, -3092, 53, 68, -31, -29, L_PIPE, faces='xXzZ', S=6.0)
box(-3094, -3092, 66, 68, ZH0, -31, L_PIPE, faces='xXyYz', S=6.0)
# diesel engine
XDS0, XDS1 = -3110, -3222
mach(XDS1, XDS0, YF, 29, -41, -18, L_UFRAME, S=16.0); FOOT.append((XDS1, XDS0, -41, -18))
mach(XDS1 + 2, XDS0 - 2, 29, 50, EZ0, EZ1, L_ENGINE, faces='xXzZ', S=21.8)
mach(XDS1 + 4, XDS0 - 4, 50, 57, -37, -22, L_CYLHEAD, tf={'Y': L_CYLHEAD}, S=12.6)
Q(L_ENGINE, [(XDS1 + 2, 50, EZ0), (XDS0 - 2, 50, EZ0), (XDS0 - 2, 50, -37), (XDS1 + 2, 50, -37)], (0, 1, 0), uvp(12)((0, 1, 0)))
Q(L_ENGINE, [(XDS1 + 2, 50, -22), (XDS0 - 2, 50, -22), (XDS0 - 2, 50, EZ1), (XDS1 + 2, 50, EZ1)], (0, 1, 0), uvp(12)((0, 1, 0)))
mach(XDS1 + 8, XDS0 - 8, 57, 61, -32, -27, L_PIPE, faces='xXzZY', S=8.0)
for xi in seg(XDS1 + 10, XDS0 - 10, 12.6):
    box(round(xi) - 1, round(xi) + 1, 57, 59, -35, -24, L_PIPE, faces='xXzZY', S=4.0)
mach(-3214, -3196, 57, 67, -37, -22, L_ENGINE, S=10.0, faces='xXzZY')     # turbocharger
cyl_x(-3196, -3184, 62, -29.5, 3.5, L_PIPE, seg_n=8, S=10.0)
box(-3160, -3152, 61, 77.5, -34, -26, L_PIPE, faces='xXzZ', S=8.0)       # exhaust stack (ends under the ROM roof)
OCC.append((-3160, -3152, 61, 77.5, -34, -26))
for zr in (-42, -18):
    za, zb = (zr, zr + 1)
    box(XDS1 + 4, XDS0 - 4, 46, 48, za, zb, T_STEEL, faces='xXyYzZ', S=6.0)
    for xi in seg(XDS1 + 10, XDS0 - 10, 12.6):
        box(round(xi) - 1, round(xi) + 1, 40, 46, za, zb, T_STEEL, faces='xXzZ', S=4.0)
XGEN0, XGEN1 = -3228, -3260
mach(XGEN0, XDS1, 27, 56, EZ0, EZ1, L_ENGINE, faces='xXzZY', S=14.0)      # flywheel housing
mach(XGEN1, XGEN0, YF, 32, -38, -21, L_UFRAME, S=12.0); FOOT.append((XGEN1, XGEN0, -38, -21))
cyl_x(XGEN1, XGEN0 - 0.5, 43, -29.5, 11.5, L_GENER, seg_n=12, cap_tex=L_ENGINE, S=40.0)
OCC.append((XGEN1, XGEN0, 31, 55, -41, -18))
box(-3256, -3248, 54, 59, -35, -24, L_ENGINE, faces='xXzZY', S=8.0)
# high-voltage cabinet against the front wall
mach(XFR, -3266, YF, 68, EZ0, EZ1, L_ENGINE, faces='XzZY', tf={'X': L_CABINET}, S=14.0); FOOT.append((XFR, -3266, EZ0, EZ1))
# cable trays / pipes along both walls
for zw, s in ((ZH0, 1), (ZH1, -1)):
    for (y0, y1, tex) in ((28, 30, L_PIPE), (30.5, 31.5, L_PIPE)):
        za, zb = sorted((zw + s * 1, zw + s * (2 + (y1 - y0) * 0.5)))
        box(-3262, -3031, y0, y1, za, zb, tex, faces='yYzZ', S=8.0)
    za, zb = sorted((zw, zw + s * 3))
    box(-3262, -3031, 68, 69, za, zb, T_STEEL, faces='yYzZ', S=6.0)
    for xb_ in seg(-3262, -3031, 33):
        za2, zb2 = sorted((zw, zw + s * 2.5))
        box(round(xb_), round(xb_) + 1, 27, 32, za2, zb2, T_STEEL, faces='xXzZ', S=4.0)

# =====================================================================================================
# CAB (driver faces -x, along the hood; desks either side of the bulkhead door)
# =====================================================================================================
CTX['L'] = 'in'
XDESK = -3009
DESKS = [(-63, -40, 1.0, 0.5), (-18, 3, 0.5, 0.0)]     # (z0, z1, desktop atlas s0, s1)
def zquad(tex, a, b, z0, z1, nrm, uv):
    Q(tex, [(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)], nrm, uv)
D_A, D_B, D_C, D_D = (XDESK, YF), (XDESK, 40), (XDESK - 4, 44), (XCF, 44)
nd = nz((4, 4, 0))
for (z0, z1, s0, s1) in DESKS:
    zquad(L_CABWALL, D_A, D_B, z0, z1, (1, 0, 0), uv_ine)
    zquad(L_DESKTOP, D_B, D_C, z0, z1, nd, [(s0, 0.0), (s0, 1.0), (s1, 1.0), (s1, 0.0)])
    zquad(L_CABWALL, D_C, D_D, z0, z1, (0, 1, 0), uvp(16)((0, 1, 0)))
    for zz, nzz in ((z0, -1), (z1, 1)):
        if (zz <= -62) or (zz >= 2): continue
        Q(L_CABWALL, [(XCF, YF, zz), (XDESK, YF, zz), (XDESK, 40, zz), (XDESK - 4, 44, zz)] , (0, 0, nzz), uvp(12)((0, 0, nzz)))
        Q(L_CABWALL, [(XCF, YF, zz), (XDESK - 4, 44, zz), (XCF, 44, zz), (XCF, 44, zz)], (0, 0, nzz), uvp(12)((0, 0, nzz)))
    OCC.append((XCF, XDESK, YF, 44, z0, z1))
def panel(x0, x1, y0, y1, z0, z1, s0, s1):
    a, b = (x0, y0), (x1, y1); c = (x1 - 1.5, y1 - 1); d = (x1 - 1.5, y0)
    e = (b[0] - a[0], b[1] - a[1]); n = (e[1], -e[0], 0); L = math.hypot(n[0], n[1]); n = (n[0] / L, n[1] / L, 0)
    if n[0] < 0: n = (-n[0], -n[1], 0)
    Q(L_GAUGES, [(a[0], a[1], z1), (b[0], b[1], z1), (b[0], b[1], z0), (a[0], a[1], z0)], n, [(s0, 1.0), (s0, 0.0), (s1, 0.0), (s1, 1.0)])
    for zz, nzz in ((z0, -1), (z1, 1)):
        Q(L_CABWALL, [(a[0], a[1], zz), (b[0], b[1], zz), (c[0], c[1], zz), (d[0], d[1], zz)], (0, 0, nzz), uvp(8)((0, 0, nzz)))
panel(-3014, -3017.5, 44, 53, -60, -41, 0.0, 0.62)
panel(-3014, -3016.5, 44, 49, -17, 0, 0.62, 1.0)
box(-3013, -3009, 42, 47, -45, -41, L_CABINET, faces='xXYzZ', S=8.0)      # controller
box(-3012, -3010, 47, 51, -44, -42, T_STEEL, S=3.0)
box(-3012.5, -3009.5, 51, 52, -44.5, -41.5, L_RUBBER, S=3.0)
box(-3013, -3009, 42, 45, -62, -58, T_STEEL, faces='xXYzZ', S=4.0)        # train brake valve
box(-3012, -3007, 45, 46, -61, -59, T_STEEL, S=3.0)
SEATS = [-51, -9]
for zc in SEATS:
    box(-3001, -2997, YF, 32, zc - 2, zc + 2, T_STEEL, faces='xXzZ', S=6.0)
    box(-3004, -2993, 32, 35, zc - 5, zc + 5, L_SEAT, S=10.0)
    box(-2993, -2990, 35, 50, zc - 5, zc + 5, L_SEAT, S=10.0)
    OCC.append((-3004, -2990, YF, 50, zc - 5, zc + 5))
box(-2973, XRI, 30, 46, -11, -7, T_EXT, faces='xYyzZ', S=6.0)             # fire extinguisher on the rear wall
box(-2973, XRI, 40, 50, -50, -38.5, L_CABINET, faces='xYyzZ', S=10.0)     # radio set

# =====================================================================================================
# LAMPS (closed rectangular housings under the ROM roof line)
# =====================================================================================================
def lamp(x, z, top_fn, hx=4, hz=3):
    y_top = min(top_fn(z - hz), top_fn(z + hz), top_fn(z)) - 0.4
    box(x - hx, x + hx, y_top - 2, y_top, z - hz, z + hz, T_STEEL, faces='xXyzZ', S=6.0)
    box(x - hx + 1, x + hx - 1, y_top - 3, y_top - 2, z - hz + 1, z + hz - 1, T_LENS, faces='xXyzZ', S=8.0, emis=(255, 238, 200))
    LAMPS.append(((x, y_top - 4, z), 0.85, 44.0, LCOL))
for x in (-3038, -3088, -3138, -3188, -3238, -3282):
    for z in (-47, -12):
        lamp(x, z, hood_top)
lamp(-2994, -29.5, cab_top, hx=5, hz=4)
floor(L_CHEQ, XFR, XBH, ZH0, ZH1, 30, 5, skip=FOOT)
floor(L_CABFLOOR, XCF, XRI, -63, 3, 4, 6)

# =====================================================================================================
# EMIT verts + DL (same format as gen_r54)
# =====================================================================================================
def R(p): return tuple(int(round(c)) for c in p)
def nz(n):
    L = math.sqrt(sum(t * t for t in n)) or 1; return tuple(t / L for t in n)
groups = {}
BAD = []
for tex, p, nrm, uv, emis, vn, L in quads:
    p = [R(q) for q in p]
    if L != 'rom':
        for q in p:
            if q[0] < XR and not inside_rom(q): BAD.append((hex(tex), q))
    if callable(uv): uv = [uv(*q) for q in p]
    a, b, c = p[0], p[1], p[2]
    e1 = [b[i] - a[i] for i in range(3)]; e2 = [c[i] - a[i] for i in range(3)]
    cr = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
    if all(v == 0 for v in cr):
        a, b, c = p[0], p[2], p[3]
        e1 = [b[i] - a[i] for i in range(3)]; e2 = [c[i] - a[i] for i in range(3)]
        cr = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
        if all(v == 0 for v in cr): continue
    if len(set(p)) < 3: continue
    if sum(cr[i] * nrm[i] for i in range(3)) > 0:
        p = p[::-1]; uv = uv[::-1]
        if vn: vn = vn[::-1]
        if isinstance(emis, list): emis = emis[::-1]
    groups.setdefault(tex, []).append((p, nrm, uv, emis, vn, L))
def st(uv):
    out = [[u * 1024.0, v * 1024.0] for (u, v) in uv]
    for k in range(2):
        m = min(o[k] for o in out); sh = math.floor(m / 4096.0) * 4096
        for o in out: o[k] = int(round(o[k] - sh))
    assert all(-32768 <= o[k] <= 32767 for o in out for k in range(2)), out
    return out
LF = {'in': light_in, 'out': light_out, 'gang': light_gang}
verts = []; dlw = []
def cmd(a, b): dlw.append((a & 0xffffffff, b & 0xffffffff))
for a, b in [(0xe7000000, 0), (0xba001402, 0x00100000), (0xb900031d, 0x0c182078), (0xfc26a004, 0x1f1093ff),
             (0xba001001, 0x00010000), (0xbb002801, 0xffffffff), (0xba001102, 0), (0xba000c02, 0x2000),
             (0xb7000000, 0x2000), (0xfb000000, 0xff)]:
    cmd(a, b)
for tex in sorted(groups):
    cmd(0xe7000000, 0); cmd(0xfc26a004, 0x1f1093ff); cmd(0xc0080002, tex)
    qs = groups[tex]
    for qi in range(0, len(qs), 4):
        chunk = qs[qi:qi + 4]; base = NV0 + len(verts)
        for P, nrm, uv, emis, vn, L in chunk:
            S = st(uv)
            for k, ((x, y, z), (s, t)) in enumerate(zip(P, S)):
                if isinstance(emis, list): col = list(emis[k])
                elif isinstance(emis, tuple): col = list(emis)
                elif emis: col = [255, 238, 205]
                else: col = LF[L]((x, y, z), nz(vn[k] if vn else nrm))
                verts.append((x - RP[0], y - RP[1], z - RP[2], 0, s, t, col[0], col[1], col[2], 255))
        n = len(chunk) * 4
        cmd(0x04000000 | ((n - 1) << 20) | (n * 16), 0x0e000000 | (base * 16))
        tris = []
        for k in range(len(chunk)):
            b = 4 * k; tris += [(b, b + 1, b + 2), (b, b + 2, b + 3)]
        for ti in range(0, len(tris), 4):
            w0 = 0xb1000000; w1 = 0
            for s, (x, y, z) in enumerate(tris[ti:ti + 4]):
                w1 |= (x << (s * 8 + 4)) | (y << (s * 8)); w0 |= z << (s * 4)
            cmd(w0, w1)
print('containment violations', len(BAD), BAD[:20])
assert not BAD, 'interior pokes through the ROM shell'
print('quads', len(quads), 'verts', len(verts), 'dl cmds', len(dlw), 'per tex', {hex(k): len(v) for k, v in sorted(groups.items())})
assert all(-32768 <= v[i] <= 32767 for v in verts for i in range(3))

# =====================================================================================================
# STAN (walkable floor y 25): gangway, engine room corridors/vestibules, bulkhead door, cab
# =====================================================================================================
WALK = [(XRI, XGW, LZ0, LZ1), (XCF, XRI, -63, 3), (XBH, XCF, LZB0, LZB1), (XFR, XBH, ZH0, ZH1)]
HOLES = [(a, b, c, d) for (a, b, c, d) in FOOT] + [
    (XGEN1, XGEN0, -42, -17), (XGEN0, XDS1, EZ0, EZ1),
    (XCF, XDESK, -63, -40), (XCF, XDESK, -18, 3), (-2973, XRI, -50, -39),   # v4d: leaf hole gone; radio set (stan grid is integer)
    (-2973, XRI, -11, -7)] + [(-3004, -2990, zc - 5, zc + 5) for zc in SEATS]
xs = set(); zs = set()
for (a, b, c, d) in WALK + HOLES: xs |= {a, b}; zs |= {c, d}
xs = sorted(xs); zs = sorted(zs)
def inwalk(cx, cz): return any(a < cx < b and c < cz < d for (a, b, c, d) in WALK)
def inhole(cx, cz): return any(a < cx < b and c < cz < d for (a, b, c, d) in HOLES)
stan = []
def addtri(a, b, c):
    cr = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    if cr > 0: b, c = c, b
    stan.append([a, b, c])
for i in range(len(xs) - 1):
    for j in range(len(zs) - 1):
        cx, cz = (xs[i] + xs[i + 1]) / 2.0, (zs[j] + zs[j + 1]) / 2.0
        if not inwalk(cx, cz) or inhole(cx, cz): continue
        q = [(xs[i], zs[j]), (xs[i], zs[j + 1]), (xs[i + 1], zs[j + 1]), (xs[i + 1], zs[j])]
        addtri(q[0], q[1], q[2]); addtri(q[0], q[2], q[3])
def key(a, b): return tuple(sorted([a, b]))
edges = {}
for ti, t in enumerate(stan):
    for k in range(3): edges.setdefault(key(t[k], t[(k + 1) % 3]), []).append((ti, k))
links = [[None] * 3 for _ in stan]
for e, Lst in edges.items():
    assert len(Lst) <= 2
    if len(Lst) == 2:
        (a, ka), (b, kb) = Lst; links[a][ka] = b; links[b][kb] = a
gang = None
for ti, t in enumerate(stan):
    for k in range(3):
        if key(t[k], t[(k + 1) % 3]) == key((XGW, LZ0), (XGW, LZ1)): links[ti][k] = -54; gang = (ti, k)
assert gang, 'gangway edge'
seen = {gang[0]}; st_ = [gang[0]]
while st_:
    t = st_.pop()
    for l in links[t]:
        if l is not None and l >= 0 and l not in seen: seen.add(l); st_.append(l)
assert len(seen) == len(stan), ('unreachable stan tris', len(stan) - len(seen))
# T-junction check: every unlinked edge must not be partially shared by another tri's edge
print('stan tris', len(stan), 'xs', len(xs), 'zs', len(zs))

out = '/workspace/train_wt/port/src/port_trainpatch_loco.h'
with open(out, 'w') as f:
    f.write('/* GENERATED by port/tools/train_v4/gen_loco.py - Train v4 locomotive (room 55 = 0x37). Do not edit. */\n')
    f.write('#define TP_R55_NV0 %d\n#define TP_R55_NVTX %d\n#define TP_R55_NDL %d\n#define TP_R55_NREM %d\n#define TP_R55_NSTAN %d\n' % (NV0, len(verts), len(dlw), len(removed), len(stan)))
    f.write('#define TP_R55_RPX %d\n#define TP_R55_RPY %d\n#define TP_R55_RPZ %d\n' % RP)
    f.write('static const s16 kTpR55Vtx[TP_R55_NVTX][8] = { /* x y z flag s t (rgb packed) */\n')
    for i in range(0, len(verts), 4):
        f.write('  ' + ''.join('{%d,%d,%d,%d,%d,%d,%d,%d},' % (v[0], v[1], v[2], v[3], v[4], v[5], (v[6] << 8) | v[7], (v[8] << 8) | v[9]) for v in verts[i:i + 4]) + '\n')
    f.write('};\n')
    f.write('static const u32 kTpR55Dl[TP_R55_NDL][2] = {\n')
    for i in range(0, len(dlw), 4): f.write('  ' + ''.join('{0x%08x,0x%08x},' % d for d in dlw[i:i + 4]) + '\n')
    f.write('};\n')
    f.write('/* ROM triangles removed: {sec?, byte offset, tri4 slot, w0, w1} */\n')
    f.write('static const u32 kTpR55Rem[TP_R55_NREM][5] = {\n')
    for r in removed: f.write('  {%d,%d,%d,0x%08x,0x%08x}, /* %s tex %s */\n' % (r[0] == 'sec', r[1], r[2], r[3], r[4], r[0], hex(r[5]) if r[5] is not None else '-'))
    f.write('};\n')
    f.write('/* stan tris: x0 z0 x1 z1 x2 z2 link0 link1 link2 (-1 none, -54 = room-54 loco door reveal tile, else local idx) */\n')
    f.write('static const s16 kTpR55Stan[TP_R55_NSTAN][9] = {\n')
    for t, L in zip(stan, links):
        f.write('  {%d,%d,%d,%d,%d,%d,%d,%d,%d},\n' % (int(t[0][0]), int(t[0][1]), int(t[1][0]), int(t[1][1]), int(t[2][0]), int(t[2][1]), *[(-1 if l is None else l) for l in L]))
    f.write('};\n')
    f.write('#define TP_R55_GANG_TILE %d\n#define TP_R55_GANG_EDGE %d\n' % gang)
    f.write('/* portal room 54 <-> 55 (world raw): the heli car end face x %d, z %d..%d, y %d..%d */\n' % (XGW, ZGI0, ZGI1, YF, YGI))
    f.write('#define TP_R55_PORTAL_X %d\n#define TP_R55_PORTAL_Z0 %d\n#define TP_R55_PORTAL_Z1 %d\n#define TP_R55_PORTAL_Y0 %d\n#define TP_R55_PORTAL_Y1 %d\n' % (XGW, LZ0, LZ1, YF, LY1))
print('ok', out)
