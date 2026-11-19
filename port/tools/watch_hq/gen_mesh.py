"""v4r: HQ watch mesh - Omega Seamaster Professional 300M quartz (2541.80),
built around the ROM watch arm's dial centre so it sits exactly where the old
watch was. Output: port/src/port_watch_hq_mesh.h (vertex/triangle batches per
part, drawn back-to-front without Z by port_watch_hq.c).

Frame: part 0 is in the arm root space relative to the dial centre
(-419.4, 152.24, 32.18) (X = 3 o'clock, Y = up out of the dial, Z = 6
o'clock); parts 1..3 are the hour / minute / seconds hands in the ROM hand
node space (pivot = origin, 12 o'clock = -Z). Coordinates are stored x4."""
import math, sys
Q = 4
L = (-0.35, 0.80, -0.48); ln = math.sqrt(sum(c * c for c in L)); L = tuple(c / ln for c in L)
Vw = (0.0, 0.85, 0.53)  # roughly where the camera sits for the raised arm
H = tuple(a + b for a, b in zip(L, Vw)); hn = math.sqrt(sum(c * c for c in H)); H = tuple(c / hn for c in H)
def norm(v):
    n = math.sqrt(sum(c * c for c in v)) or 1.0
    return tuple(c / n for c in v)
def cross(a, b): return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def sub(a, b): return tuple(x - y for x, y in zip(a, b))
def dot(a, b): return sum(x * y for x, y in zip(a, b))
STEEL = (206, 210, 216)
def shade(n, base, spec=0.55, sp=18, amb=0.42, dif=0.55):
    n = norm(n)
    k = amb + dif * max(0.0, dot(n, L))
    s = spec * max(0.0, dot(n, H)) ** sp
    # polished steel also mirrors the dark sleeve / bright sky a little
    env = 0.10 * n[1]
    return tuple(max(0, min(255, int(c * (k + env) + 255 * s))) for c in base)

class Part:
    def __init__(self, name, mtx, tex):
        self.name, self.mtx, self.tex = name, mtx, tex
        self.v = []; self.t = []
    def vert(self, p, col, uv=(0, 0)):
        self.v.append((p, col, uv)); return len(self.v) - 1
    def tri(self, a, b, c): self.t.append((a, b, c))
    # polygon with flat normal from winding (CCW seen from outside)
    def poly(self, pts, base, spec=0.55, sp=18, uvf=None, cols=None, nrm=None):
        n = nrm or norm(cross(sub(pts[1], pts[0]), sub(pts[2], pts[0])))
        if dot(n, n) == 0: return
        ids = []
        for i, p in enumerate(pts):
            c = cols[i] if cols else (base if self.tex else shade(n, base, spec, sp))
            ids.append(self.vert(p, c, uvf(p) if uvf else (0, 0)))
        for i in range(1, len(ids) - 1): self.tri(ids[0], ids[i], ids[i + 1])
    def quad_s(self, pts, nrms, base, spec=0.55, sp=18):  # smooth-shaded quad, wound to face its normals
        fn = cross(sub(pts[1], pts[0]), sub(pts[2], pts[0]))
        if dot(fn, tuple(sum(c) for c in zip(*nrms))) < 0: pts = pts[::-1]; nrms = nrms[::-1]
        ids = [self.vert(p, shade(n, base, spec, sp)) for p, n in zip(pts, nrms)]
        self.tri(ids[0], ids[1], ids[2]); self.tri(ids[0], ids[2], ids[3])

def pol(r, deg, y):  # clockwise from 12 (-Z)
    a = math.radians(deg); return (r * math.sin(a), y, -r * math.cos(a))
E = 205.0
def uv_face(p): return ((p[0] + E) / (2 * E), (p[2] + E) / (2 * E))
parts = []
# ------------------------------------------------------------ bracelet ---
# v4t: a closed bracelet hugging the wrist. Built in the final frame (dial
# plane at y ~ 0, see YSHIFT): the wrist section measured from the ROM laser
# watch arm is an ellipse round (y -225, z 0), half axes 325 (z) x 205 (y).
br = Part('bracelet', 0, 0); parts.append(br)
YSHIFT = -149.24         # the case/dial were modelled 150 units high; the ROM dial is at y ~ +0.76
WC, WA, WB = -225.0, 325.0, 205.0
RW = 1000.0              # link() works in "RW + offset" radii
TH0 = math.atan2(160.0, -15.0 - WC)          # start of the bracelet between the lugs
def rell(phi): return 1.0 / math.sqrt((math.sin(phi) / WA) ** 2 + (math.cos(phi) / WB) ** 2)
R0 = math.hypot(160.0, -15.0 - WC) - 6.0
def rin(phi):            # inner surface: ellipse + 6 gap, swelling up to the lugs near the case
    a = abs(phi); r = rell(a) + 6.0
    bump = max(0.0, R0 - rell(TH0) - 6.0)
    if a < TH0: return r + bump
    if a < TH0 + 0.6: return r + bump * 0.5 * (1 + math.cos(math.pi * (a - TH0) / 0.6))
    return r
def arc(phi, r, x):      # phi > 0 towards 6 o'clock, 0 = up, pi = under the wrist
    d = rin(phi) + (r - RW)
    return (x, WC + d * math.cos(phi), d * math.sin(phi))
def arcn(phi, x=0.0): return norm((x, math.cos(phi), math.sin(phi)))
def link(x0, x1, p0, p1, th, base, spec, sp, crown=0.0, full=True):
    """one curved link: top (3 segments, slight crown); sides and ends only where they can be seen"""
    segs = 3
    ro, ri = RW + th, RW - 2
    phis = [p0 + (p1 - p0) * i / segs for i in range(segs + 1)]
    xs = [x0, (x0 + x1) / 2, x1]
    for i in range(segs):
        for j in range(2):
            a, b = phis[i], phis[i + 1]
            xa, xb = xs[j], xs[j + 1]
            ca = crown
            pts = [arc(a, ro + (ca if j == 1 else 0), xa), arc(a, ro + (ca if j == 0 else 0), xb),
                   arc(b, ro + (ca if j == 0 else 0), xb), arc(b, ro + (ca if j == 1 else 0), xa)]
            tilt = (-0.25 if j == 0 else 0.25) if crown else 0.0
            nr = [norm(tuple(c + d for c, d in zip(arcn(ph), (tilt, 0, 0)))) for ph, x in
                  ((a, xa), (a, xb), (b, xb), (b, xa))]
            if p1 < p0: pts = pts[::-1]; nr = nr[::-1]
            br.quad_s(pts, nr, base, spec, sp)
    if not full: return
    def facing(pts, out):
        fn = cross(sub(pts[1], pts[0]), sub(pts[2], pts[0]))
        return pts if dot(fn, out) >= 0 else pts[::-1]
    for i in range(segs):  # sides
        a, b = phis[i], phis[i + 1]
        for x, sgn in ((x0, -1), (x1, 1)):
            pts = [arc(a, ri, x), arc(b, ri, x), arc(b, ro, x), arc(a, ro, x)]
            br.poly(facing(pts, (sgn, 0, 0)), base, spec, sp)
    for ph, sgn in ((p0, -1), (p1, 1)):  # ends
        pts = [arc(ph, ri, x0), arc(ph, ro, x0), arc(ph, ro, x1), arc(ph, ri, x1)]
        tg = (0, -math.sin(ph), math.cos(ph)); d = sgn * (1 if p1 > p0 else -1)
        br.poly(facing(pts, tuple(c * d for c in tg)), tuple(int(c * 0.8) for c in base), spec, sp)
POL = (226, 230, 236); BRU = (178, 182, 188)
CL = math.radians(160)   # deployant clasp from 160 deg round under the wrist to -160 deg
NL = 10
for side in (1, -1):
    a0 = TH0
    s = a0 + 0.06
    pitch = (CL - s) / NL; g = 0.006
    link(-100, 100, side * (a0 - 0.02), side * s, 20, BRU, 0.25, 8, crown=3)   # end piece in the lug gap
    for k in range(NL):
        p0, p1 = s + k * pitch + g, s + (k + 1) * pitch - g
        full = p1 < math.radians(100)        # under the wrist: outer surfaces only (drawn without depth on the raised arm)
        for xa, xb in ((-100, -66), (66, 100)):
            link(xa, xb, side * p0, side * p1, 18, BRU, 0.25, 8, crown=2, full=full)
        q0 = s + (k - 0.5) * pitch + g if k else s + g
        for xa, xb in ((-62, -7), (7, 62)):
            link(xa, xb, side * q0, side * p1, 19, BRU, 0.3, 10, crown=3, full=full)
        for h in range(2):
            c0 = s + k * pitch + h * pitch / 2 + g; c1 = c0 + pitch / 2 - 2 * g
            link(-5, 5, side * c0, side * c1, 19.5, POL, 0.8, 30, crown=1.5, full=full)
# clasp: brushed cover with polished edges and the centre seam, closing the loop
link(-100, -88, CL, 2 * math.pi - CL, 20, POL, 0.8, 30, crown=1, full=False)
link(88, 100, CL, 2 * math.pi - CL, 20, POL, 0.8, 30, crown=1, full=False)
link(-88, 88, CL, math.pi - 0.004, 21, BRU, 0.3, 10, crown=2, full=False)
link(-88, 88, math.pi + 0.004, 2 * math.pi - CL, 21, BRU, 0.3, 10, crown=2, full=False)
link(-88, 88, math.pi - 0.004, math.pi + 0.004, 19, (60, 62, 66), 0.1, 4, full=False)
# ------------------------------------------------------------- case ------
case = Part('case', 0, 0); parts.append(case)
SEG = 72
Y0, Y1, RC = 112.0, 146.0, 196.0
for i in range(SEG):  # mid case (polished)
    a, b = i * 360.0 / SEG, (i + 1) * 360.0 / SEG
    pts = [pol(RC, a, Y0), pol(RC, b, Y0), pol(RC, b, Y1), pol(RC, a, Y1)]
    na = norm(pol(1, a, 0.15)); nb = norm(pol(1, b, 0.15))
    case.quad_s(pts[::-1], [na, na, nb, nb][::-1] and [na, nb, nb, na][::-1], POL, 0.7, 22)
# case top shoulder between mid case and bezel (brushed ring)
for i in range(SEG):
    a, b = i * 360.0 / SEG, (i + 1) * 360.0 / SEG
    case.poly([pol(RC, a, Y1), pol(RC, b, Y1), pol(200, b, 151), pol(200, a, 151)][::-1], BRU, 0.3, 8)
# lugs (twisted lyre lugs: top bevel facet + brushed top)
for zs in (-1, 1):
    for xs in (-1, 1):
        xo, xi = xs * 104, xs * 68
        z0, z1 = zs * 150, zs * 222
        yt0, yt1, yb0, yb1 = 156, 142, 116, 126
        xm = xs * 90
        top_a = [(xi, yt0, z0), (xm, yt0 + 2, z0), (xm, yt1 + 2, z1), (xi, yt1, z1)]
        bev = [(xm, yt0 + 2, z0), (xo, yt0 - 14, z0), (xo, yt1 - 12, z1), (xm, yt1 + 2, z1)]
        for poly, base, sp in ((top_a, BRU, 0.3), (bev, POL, 0.8)):
            p = poly if (xs * zs) < 0 else poly[::-1]
            n = norm(cross(sub(p[1], p[0]), sub(p[2], p[0])))
            if n[1] < 0: p = p[::-1]
            case.poly(p, base, sp, 20)
        # outer side, inner side, tip
        for poly in ([(xo, yt0 - 14, z0), (xo, yb0, z0), (xo, yb1, z1), (xo, yt1 - 12, z1)],
                     [(xi, yt0, z0), (xi, yt1, z1), (xi, yb1, z1), (xi, yb0, z0)],
                     [(xi, yt1, z1), (xm, yt1 + 2, z1), (xo, yt1 - 12, z1), (xo, yb1, z1), (xi, yb1, z1)]):
            c = (sum(p[0] for p in poly) / len(poly), 0, sum(p[2] for p in poly) / len(poly))
            n = norm(cross(sub(poly[1], poly[0]), sub(poly[2], poly[0])))
            out = (c[0] - xs * 86, 0, c[2] - zs * 150) if poly[0][2] != z1 or poly[1][2] != z1 else (0, 0, zs)
            if dot(n, out) < 0: poly = poly[::-1]
            case.poly(poly, POL, 0.6, 18)
def cyl(part, c, axis, r, l, seg, base, spec, sp, knurl=0, cap=True):
    ax = norm(axis); up = (0, 1, 0) if abs(ax[1]) < 0.9 else (1, 0, 0)
    u = norm(cross(ax, up)); v = cross(u, ax)
    end = tuple(ci + ai * l for ci, ai in zip(c, ax))
    for i in range(seg):
        a, b = 2 * math.pi * i / seg, 2 * math.pi * (i + 1) / seg
        da = tuple(math.cos(a) * ui + math.sin(a) * vi for ui, vi in zip(u, v))
        db = tuple(math.cos(b) * ui + math.sin(b) * vi for ui, vi in zip(u, v))
        rr = r * (0.94 if (knurl and i % 2) else 1.0)
        pts = [tuple(ci + rr * d for ci, d in zip(c, da)), tuple(ci + rr * d for ci, d in zip(end, da)),
               tuple(ci + rr * d for ci, d in zip(end, db)), tuple(ci + rr * d for ci, d in zip(c, db))]
        n = norm(cross(sub(pts[1], pts[0]), sub(pts[2], pts[0])))
        if dot(n, da) < 0: pts = pts[::-1]
        part.quad_s(pts, [da, da, db, db] if pts[0] == tuple(ci + rr * d for ci, d in zip(c, da)) else [db, db, da, da], base, spec, sp)
    if cap:
        ring = [tuple(ei + r * (math.cos(2 * math.pi * i / seg) * ui + math.sin(2 * math.pi * i / seg) * vi) for ei, ui, vi in zip(end, u, v)) for i in range(seg)]
        n = norm(cross(sub(ring[1], ring[0]), sub(ring[2], ring[0])))
        if dot(n, ax) < 0: ring = ring[::-1]
        part.poly(ring, base, spec, sp, nrm=ax)
# crown guards at 3 o'clock
for s in (-1, 1):
    a0, a1 = 90 + s * 7, 90 + s * 17
    yb, yt = 116.0, 148.0
    p = [pol(RC - 4, a0, yt), pol(222, a0 + s * 2, yt - 6), pol(222, a1, yt - 8), pol(RC - 4, a1 + s * 3, yt)]
    p = p if s < 0 else p[::-1]
    if norm(cross(sub(p[1], p[0]), sub(p[2], p[0])))[1] < 0: p = p[::-1]
    case.poly(p, POL, 0.7, 20)
    for q in ([pol(RC - 4, a0, yt), pol(RC - 4, a0, yb), pol(222, a0 + s * 2, yb + 4), pol(222, a0 + s * 2, yt - 6)],
              [pol(222, a0 + s * 2, yt - 6), pol(222, a0 + s * 2, yb + 4), pol(222, a1, yb + 4), pol(222, a1, yt - 8)],
              [pol(222, a1, yt - 8), pol(222, a1, yb + 4), pol(RC - 4, a1 + s * 3, yb), pol(RC - 4, a1 + s * 3, yt)]):
        n = norm(cross(sub(q[1], q[0]), sub(q[2], q[0])))
        c = tuple(sum(v[i] for v in q) / 4 for i in range(3))
        if dot(n, (c[0], 0, c[2])) < 0 and q[0][0] < 221: q = q[::-1]
        elif q[0][0] >= 221 and n[0] < 0: q = q[::-1]
        case.poly(q, POL, 0.6, 18)
cyl(case, (190, 136, 0), (1, 0, 0), 25, 52, 20, POL, 0.7, 20, knurl=1)       # screw-down crown
cyl(case, (190, 136, 0), (1, 0, 0), 17, 12, 12, BRU, 0.3, 8, cap=False)       # crown tube
hd = norm(pol(1, 300, 0))
cyl(case, tuple(c * 188 for c in hd)[:1] + (136,) + (hd[2] * 188,), hd, 21, 38, 18, POL, 0.7, 20, knurl=1)  # helium valve
# ------------------------------------------------------------ bezel ------
bz = Part('bezel_side', 0, 0); parts.append(bz)
for i in range(SEG * 2):   # scalloped outer edge
    a, b = i * 180.0 / SEG, (i + 1) * 180.0 / SEG
    ra = 202 + 3.5 * math.cos(math.radians(a) * 24); rb = 202 + 3.5 * math.cos(math.radians(b) * 24)
    pts = [pol(ra, a, 150), pol(rb, b, 150), pol(rb, b, 168), pol(ra, a, 168)][::-1]
    na, nb = norm(pol(1, a, 0.25)), norm(pol(1, b, 0.25))
    sa = 0.75 + 0.25 * math.cos(math.radians(a) * 48)
    bz.quad_s(pts, [na, nb, nb, na][::-1], tuple(int(c * sa) for c in POL), 0.6, 16)
inner = Part('bezel_inner', 0, 0); parts.append(inner)
for i in range(SEG):       # inner wall from the dial up to the crystal seat
    a, b = i * 360.0 / SEG, (i + 1) * 360.0 / SEG
    pts = [pol(151, a, 150), pol(151, a, 165), pol(151, b, 165), pol(151, b, 150)][::-1]
    inner.poly(pts, (150, 156, 166), 0.4, 10)
# ------------------------------------------------------------- dial ------
dial = Part('dial', 0, 1); parts.append(dial)
RINGS = [0, 40, 80, 120, 151]
for j in range(len(RINGS) - 1):
    for i in range(SEG):
        a, b = i * 360.0 / SEG, (i + 1) * 360.0 / SEG
        r0, r1 = RINGS[j], RINGS[j + 1]
        pts = [pol(r0, a, 150), pol(r1, a, 150), pol(r1, b, 150), pol(r0, b, 150)]
        if r0 == 0: pts = pts[1:]
        pts = pts[::-1]
        cols = []
        for p in pts:
            k = 0.92 + 0.08 * (1 - math.hypot(p[0] + 30, p[2] + 30) / 220)
            cols.append(tuple(int(255 * k) for _ in range(3)))
        dial.poly(pts, None, uvf=uv_face, cols=cols, nrm=(0, 1, 0))
idx = Part('indices', 0, 0); parts.append(idx)
LUME = (238, 240, 226); FRAME = (232, 236, 242)
def raised(part, outline, h0, h1, base, top_col=None, spec=0.7):
    n = len(outline)
    top = [(p[0], h1, p[1]) for p in outline]
    part.poly(top[::-1] if norm(cross(sub(top[1], top[0]), sub(top[2], top[0])))[1] < 0 else top,
              top_col or base, spec, 16)
    for i in range(n):
        a, b = outline[i], outline[(i + 1) % n]
        q = [(a[0], h0, a[1]), (b[0], h0, b[1]), (b[0], h1, b[1]), (a[0], h1, a[1])]
        c = (sum(p[0] for p in outline) / n, sum(p[1] for p in outline) / n)
        m = ((a[0] + b[0]) / 2 - c[0], 0, (a[1] + b[1]) / 2 - c[1])
        nn = norm(cross(sub(q[1], q[0]), sub(q[2], q[0])))
        if dot(nn, m) < 0: q = q[::-1]
        part.poly(q, base, spec, 16)
def circ(cx, cz, r, seg=16): return [(cx + r * math.sin(2 * math.pi * i / seg), cz - r * math.cos(2 * math.pi * i / seg)) for i in range(seg)]
def rect_radial(deg, r0, r1, w, off=0.0):
    a = math.radians(deg); d = (math.sin(a), -math.cos(a)); t = (math.cos(a), math.sin(a))
    return [(d[0] * r0 + t[0] * (off - w / 2), d[1] * r0 + t[1] * (off - w / 2)),
            (d[0] * r1 + t[0] * (off - w / 2), d[1] * r1 + t[1] * (off - w / 2)),
            (d[0] * r1 + t[0] * (off + w / 2), d[1] * r1 + t[1] * (off + w / 2)),
            (d[0] * r0 + t[0] * (off + w / 2), d[1] * r0 + t[1] * (off + w / 2))]
def inset(poly, k):
    c = (sum(p[0] for p in poly) / len(poly), sum(p[1] for p in poly) / len(poly))
    return [(c[0] + (p[0] - c[0]) * k, c[1] + (p[1] - c[1]) * k) for p in poly]
for hr in range(12):
    deg = hr * 30
    if hr in (1, 2, 4, 5, 7, 8, 10, 11):
        cx, cz = 112 * math.sin(math.radians(deg)), -112 * math.cos(math.radians(deg))
        raised(idx, circ(cx, cz, 12.5, 18), 150, 153, FRAME)
        raised(idx, circ(cx, cz, 10.2, 18), 153, 154.5, LUME, spec=0.15)
    elif hr == 0:
        for off in (-8.5, 8.5):
            o = rect_radial(0, 98, 137, 12, off); raised(idx, o, 150, 153, FRAME)
            raised(idx, inset(o, 0.78), 153, 154.5, LUME, spec=0.15)
    elif hr in (6, 9):
        o = rect_radial(deg, 98, 137, 14); raised(idx, o, 150, 153, FRAME)
        raised(idx, inset(o, 0.8), 153, 154.5, LUME, spec=0.15)
    else:  # 3 o'clock: short baton outside the date window
        o = rect_radial(90, 108, 137, 13); raised(idx, o, 150, 153, FRAME)
        raised(idx, inset(o, 0.78), 153, 154.5, LUME, spec=0.15)
# date window frame
fo = [(67, -15), (102, -15), (102, 15), (67, 15)]; fi = [(70, -12), (99, -12), (99, 12), (70, 12)]
for i in range(4):
    a, b, c_, d_ = fo[i], fo[(i + 1) % 4], fi[(i + 1) % 4], fi[i]
    q = [(a[0], 152.5, a[1]), (b[0], 152.5, b[1]), (c_[0], 152.5, c_[1]), (d_[0], 152.5, d_[1])]
    if norm(cross(sub(q[1], q[0]), sub(q[2], q[0])))[1] < 0: q = q[::-1]
    idx.poly(q, FRAME, 0.7, 16)
# ----------------------------------------------------- bezel top insert --
bt = Part('bezel_top', 0, 1); parts.append(bt)
for i in range(SEG * 2):
    a, b = i * 180.0 / SEG, (i + 1) * 180.0 / SEG
    for r0, r1, y0, y1 in ((151, 160, 165, 168), (160, 205, 168, 168)):
        pts = [pol(r0, a, y0), pol(r1, a, y1), pol(r1, b, y1), pol(r0, b, y0)][::-1]
        cols = [tuple([int(255 * (0.86 + 0.14 * max(0, math.cos(math.radians(ang + 40)))))] * 3) for ang in (a, a, b, b)][::-1]
        bt.poly(pts, None, uvf=uv_face, cols=cols, nrm=(0, 1, 0))
# ------------------------------------------------------------- hands -----
def sword(part, length, w, y, lume_from):
    """skeleton sword hand along -Z: polished frame, open centre, lume tip"""
    tip = length; wide = length * 0.72
    outer = [(0, 8), (-w * 0.32, 0), (-w * 0.32, -length * 0.18), (-w / 2, -wide), (0, -tip), (w / 2, -wide),
             (w * 0.32, -length * 0.18), (w * 0.32, 0)]
    outer = [(x, z) for x, z in outer]
    def flat(pts, col, yy, spec=0.8):
        P3 = [(x, yy, z) for x, z in pts]
        if norm(cross(sub(P3[1], P3[0]), sub(P3[2], P3[0])))[1] < 0: P3 = P3[::-1]
        part.poly(P3, col, spec, 24)
    flat(outer[:3] + outer[-2:], POL, y)               # neck
    flat([outer[2], outer[3], outer[5], outer[6]], POL, y)
    flat([outer[3], outer[4], outer[5]], POL, y)
    # skeleton opening (dark dial blue) + lume tip
    k = 0.62
    oz = -length * 0.2; lz = -lume_from
    flat([(-w * 0.32 * k, oz), (-w * 0.5 * k * ((-lz) / wide) - 0.5, lz), (w * 0.5 * k * ((-lz) / wide) + 0.5, lz), (w * 0.32 * k, oz)],
         (22, 38, 84), y + 0.4, 0.05)
    flat([(-w * 0.5 * k * ((-lz) / wide), lz + 1.5), (-w * 0.5 * k, -wide), (0, -tip + w * 0.5), (w * 0.5 * k, -wide),
          (w * 0.5 * k * ((-lz) / wide), lz + 1.5)], LUME, y + 0.4, 0.1)
hh = Part('hour', 1, 0); parts.append(hh); sword(hh, 82, 17, 4.0, 46)
mh = Part('minute', 2, 0); parts.append(mh); sword(mh, 128, 15, 6.5, 74)
sh = Part('seconds', 3, 0); parts.append(sh)
def flat_s(part, pts, col, yy, spec=0.6):
    P3 = [(x, yy, z) for x, z in pts]
    if norm(cross(sub(P3[1], P3[0]), sub(P3[2], P3[0])))[1] < 0: P3 = P3[::-1]
    part.poly(P3, col, spec, 24)
flat_s(sh, [(-1.3, 34), (-1.1, -112), (1.1, -112), (1.3, 34)], (240, 240, 240), 9.0)
flat_s(sh, [(-1.1, -112), (-0.8, -136), (0.8, -136), (1.1, -112)], (210, 30, 30), 9.0)
flat_s(sh, circ(0, -100, 7.0, 16)[::-1], (240, 240, 240), 9.1)
flat_s(sh, circ(0, -100, 5.2, 16)[::-1], LUME, 9.3, 0.1)
flat_s(sh, circ(0, 0, 7.0, 16)[::-1], POL, 9.4, 0.9)
# --------------------------------------------------------------- emit ----
ORDER = ['bracelet', 'case', 'bezel_side', 'bezel_inner', 'dial', 'indices', 'hour', 'minute', 'seconds', 'bezel_top']
byname = {p.name: p for p in parts}
FACE = {'dial', 'indices', 'hour', 'minute', 'seconds'}
vtx, tris, batches, plist = [], [], [], []
for name in ORDER:
    p = byname[name]; first = len(batches)
    t = list(p.t); i = 0
    while i < len(t):
        m = {}; bt_ = []
        while i < len(t):
            need = [v for v in t[i] if v not in m]
            if len(m) + len(need) > 16: break
            for v in need: m[v] = len(m)
            bt_.append(tuple(m[v] for v in t[i])); i += 1
        vs = len(vtx)
        for v, _ in sorted(m.items(), key=lambda kv: kv[1]):
            (x, y, z), col, (u, w) = p.v[v]
            if p.mtx == 0 and name != 'bracelet': y += YSHIFT
            vtx.append((round(x * Q), round(y * Q), round(z * Q), round(u * 32 * 32), round(w * 32 * 32), col))
        batches.append((vs, len(m), len(tris), len(bt_))); tris.extend(bt_)
    plist.append((name, p.mtx, p.tex, 1 if name in FACE else 0, first, len(batches) - first))
o = open(sys.argv[1], 'w')
o.write('/* generated by port/tools/watch_hq/gen_mesh.py - do not edit */\n')
o.write('#define WHQ_Q %d\n#define WHQ_NVTX %d\n#define WHQ_NTRI %d\n#define WHQ_NBATCH %d\n#define WHQ_NPART %d\n' % (Q, len(vtx), len(tris), len(batches), len(plist)))
o.write('static const s16 sWhqVtx[WHQ_NVTX][5] = {\n' + ',\n'.join('{%d,%d,%d,%d,%d}' % v[:5] for v in vtx) + '};\n')
o.write('static const u8 sWhqCol[WHQ_NVTX][3] = {\n' + ',\n'.join('{%d,%d,%d}' % tuple(v[5]) for v in vtx) + '};\n')
o.write('static const u8 sWhqTri[WHQ_NTRI][3] = {\n' + ',\n'.join('{%d,%d,%d}' % t for t in tris) + '};\n')
o.write('static const u16 sWhqBatch[WHQ_NBATCH][4] = {\n' + ',\n'.join('{%d,%d,%d,%d}' % b for b in batches) + '};\n')
o.write('/* name, matrix (0 arm root, 1-3 hands), textured, face-only, first batch, batches */\n')
o.write('static const struct { const char *name; u8 mtx, tex, face; u16 first, count; } sWhqPart[WHQ_NPART] = {\n' +
        ',\n'.join('{"%s",%d,%d,%d,%d,%d}' % pl for pl in plist) + '};\n')
o.close()
print('verts', len(vtx), 'tris', len(tris), 'batches', len(batches))
