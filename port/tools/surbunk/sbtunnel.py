"""connector C detail: Surface 36's tunnel profile (kick plate, lit bevel, wall panel, lamp chamfer, panel ceiling)
swept along both connector walls with mitred corners, plus support frames, pipes with brackets and ceiling vents.
Textures / vertex light are fitted from the stock Surface 36 section (z -987..-720), so the connector reads as the
same tunnel. Stan (collision) is not touched: all detail stays inside the 15-unit wall inset or above head height."""
import math, collections
import numpy as np
import sbgeo as SG
S36 = SG.tris('S', 36)
Z0S, Z1S = -987.0, -720.0
def fit(tex, A, B):
    """s,t = c0 + c1*w + c2*z over the stock strip A->B (left side); colour at A and B"""
    rows, ca, cb = [], [], []
    for t in S36:
        if t['tex'] != tex: continue
        xy = [(round(v[0]), round(v[1])) for v in t['v']]
        if not all(q in (A, B) for q in xy) or not all(Z0S - 1 <= v[2] <= Z1S + 1 for v in t['v']): continue
        for v, q in zip(t['v'], xy):
            w = 0.0 if q == A else 1.0
            rows.append((w, v[2], v[3] / 32.0, v[4] / 32.0)); (ca if w == 0 else cb).append(v[5:9])
    R = np.array(rows); X = np.c_[np.ones(len(R)), R[:, 0], R[:, 1]]
    cs = np.linalg.lstsq(X, R[:, 2], rcond=None)[0]; ct = np.linalg.lstsq(X, R[:, 3], rcond=None)[0]
    avg = lambda L: [sum(c[i] for c in L) / len(L) for i in range(4)]
    return dict(s=cs, t=ct, ca=avg(ca), cb=avg(cb))
FIT = {
    'kick': (315, fit(315, (-53, -192), (-53, -181))),
    'bevel': (315, fit(315, (-53, -181), (-68, -170))),
    'wall': (315, fit(315, (-68, -170), (-68, -60))),
    'lamp': (1383, fit(1383, (-68, -72), (-57, -60))),
    'ceil': (257, fit(257, (-68, -60), (68, -60))),
}
# profile points: (inset from the wall plane, 'f' floor / 'c' ceiling relative, height)
PROF = {'kick': ((15, 'f', 0), (15, 'f', 11)), 'bevel': ((15, 'f', 11), (0, 'f', 22)), 'wall': ((0, 'f', 22), (0, 'c', -12)),
        'lamp': ((0, 'c', -12), (11, 'c', 0))}
def uvat(f, w, d): return (f['s'][0] + f['s'][1] * w + f['s'][2] * (Z0S + d), f['t'][0] + f['t'][1] * w + f['t'][2] * (Z0S + d))
def colat(f, w): return [a + (b - a) * w for a, b in zip(f['ca'], f['cb'])]

def offset_poly(V, i):
    """axis-aligned polyline V (xz), inward normals per segment -> polyline offset by i (mitred)"""
    N = []
    for a, b in zip(V, V[1:]):
        dx, dz = b[0] - a[0], b[1] - a[1]; L = math.hypot(dx, dz)
        N.append((-dz / L * SIDE[0], dx / L * SIDE[0]))
    out = []
    for k, p in enumerate(V):
        if k == 0: n = N[0]
        elif k == len(V) - 1: n = N[-1]
        else:
            na, nb = N[k - 1], N[k]
            n = na if abs(na[0] - nb[0]) < 1e-9 and abs(na[1] - nb[1]) < 1e-9 else (na[0] + nb[0], na[1] + nb[1])
        out.append((p[0] + i * n[0], p[1] + i * n[1]))
    return out, N
SIDE = [1]
def subdiv(V, mx=120.0):
    out = [V[0]]
    for a, b in zip(V, V[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1]); n = max(1, int(math.ceil(L / mx)))
        for k in range(1, n + 1): out.append((a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n))
    return out
def along(V):
    d = [0.0]
    for a, b in zip(V, V[1:]): d.append(d[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
    return d

class Builder:
    """collects polygons (pts with uv + colour) per material; clipped to rooms by x planes"""
    def __init__(self, floor, ceil, rooms):
        self.floor, self.ceil, self.rooms, self.polys = floor, ceil, rooms, []
    def y(self, x, mode, h): return self.floor(x) + h if mode == 'f' else self.ceil(x) + h
    def poly(self, st_key, P, front):
        """P: [(x,y,z,s,t,r,g,b,a)]"""
        self.polys.append((st_key, [list(map(float, p)) for p in P], np.asarray(front, float)))
    def sweep(self, V, side, cuts=()):
        """the wall profile along polyline V (xz), interior on the left (side=1) or right (side=-1) of V's direction;
        cuts: x intervals where the lamp slope is left out (a support frame fills it)"""
        SIDE[0] = side; V = subdiv(V)
        if cuts:   # break the x-running segments at the cut edges
            W = [V[0]]
            for a, b in zip(V, V[1:]):
                if abs(a[1] - b[1]) < 1e-9 and abs(a[0] - b[0]) > 1e-9:
                    lo, hi = min(a[0], b[0]), max(a[0], b[0])
                    xs = sorted({e for c in cuts for e in c if lo + 1e-6 < e < hi - 1e-6}, reverse=b[0] < a[0])
                    W += [(x, a[1]) for x in xs]
                W.append(b)
            V = W
        dd = along(V)
        def cut(a, b):
            if abs(a[1] - b[1]) > 1e-9: return False
            xm = (a[0] + b[0]) / 2; return any(c[0] < xm < c[1] for c in cuts)
        for key, (A, B) in PROF.items():
            tex, f = FIT[key]
            OA, N = offset_poly(V, A[0]); OB, _ = offset_poly(V, B[0])
            for k in range(len(V) - 1):
                if key == 'lamp' and cut(V[k], V[k + 1]): continue
                n = N[k]
                q = []
                for (pt, prof, w, d) in ((OA[k], A, 0.0, dd[k]), (OA[k + 1], A, 0.0, dd[k + 1]), (OB[k + 1], B, 1.0, dd[k + 1]), (OB[k], B, 1.0, dd[k])):
                    s, t = uvat(f, w, d); q.append((pt[0], self.y(pt[0], prof[1], prof[2]), pt[1], s, t, *colat(f, w)))
                self.poly(tex, q, (n[0], 0.0 if key == 'wall' else (1.0 if key in ('kick', 'bevel') else -1.0) * 0.3, n[1]) if key != 'wall' else (n[0], 0, n[1]))
        return dd
    def cap(self, V, side, end, face):
        """end cap of the profile at polyline start (end=0) or end (end=1); face = outward direction (xz)"""
        SIDE[0] = side
        k = 0 if end == 0 else -1
        def P(i, mode, h):
            o, _ = offset_poly(V, i); p = o[k]; return (p[0], self.y(p[0], mode, h), p[1])
        col = [70, 70, 70, 255]
        fr = (face[0], 0, face[1])
        lo = [P(0, 'f', 0), P(15, 'f', 0), P(15, 'f', 11), P(0, 'f', 22)]
        hi = [P(0, 'c', -12), P(11, 'c', 0), P(0, 'c', 0)]
        for G in (lo, hi):
            self.poly(315, [(*p, (p[0] + p[2]) * 0.71, p[1] * 0.71, *col) for p in G], fr)
    def box(self, tex, c, u, v, n, lu, lv, ln, col, dens=1.0, slope=0.0):
        """oriented box: centre c, unit axes u (length lu), v (lv), n (ln); all 6 faces outward. slope: sheared in y along
        x (dy/dx, it follows a sloped pipe / floor). UVs world-aligned (the two world axes across the face's normal)"""
        c, u, v, n = (np.asarray(a, float) for a in (c, u, v, n))
        h = [u * lu / 2, v * lv / 2, n * ln / 2]
        for ax in range(3):
            for sg in (-1, 1):
                a, b = h[(ax + 1) % 3], h[(ax + 2) % 3]; o = c + sg * h[ax]
                P = [o - a - b, o + a - b, o + a + b, o - a + b]
                P = [np.array([p[0], p[1] + (p[0] - c[0]) * slope, p[2]]) for p in P]
                d = int(np.argmax(np.abs(h[ax])))
                ia, ib = [(2, 1), (0, 2), (0, 1)][d]
                self.poly(tex, [(*p, p[ia] * dens, -p[ib] * dens if ib == 1 else p[ib] * dens, *col) for p in P], sg * h[ax])
    def frame(self, x, hw, prof, caps, strips, tex, col, dens, sx, cen=None):
        """a piece extruded along x (x-hw..x+hw); prof: [(z, mode, h)] convex cap polygon (y = floor/ceiling at the cap's
        x + h: it follows the slope per vertex, its vertical edges stay vertical); strips: (i, j) profile edges emitted as
        faces (the rest lies against wall / ceiling); world-aligned UVs: caps (z, y), strips (along-slope x, profile length)"""
        xa, xb = x - hw, x + hw
        def P(xx, q): return (xx, self.y(xx, q[1], q[2]), q[0])
        if caps:
            for xx, sg in ((xa, -1), (xb, 1)):
                pts = [P(xx, q) for q in prof]
                if sg < 0: pts = pts[::-1]
                self.poly(tex, [(*p, p[2] * dens, -p[1] * dens, *col) for p in pts], (sg, 0, 0))
        for i, j in strips:
            a0, b0, a1, b1 = P(xa, prof[i]), P(xa, prof[j]), P(xb, prof[i]), P(xb, prof[j])
            # profile length from the profile's first point (world anchored in z/y) for t
            L = math.hypot(b0[1] - a0[1], b0[2] - a0[2]) * dens
            ya, yb = -a0[1] * dens, -b0[1] * dens
            # t: world y for steep faces, world z for flat ones
            if abs(b0[1] - a0[1]) >= abs(b0[2] - a0[2]): t0, t1 = ya, ya + (L if yb > ya else -L)
            else: t0, t1 = a0[2] * dens, a0[2] * dens + (L if b0[2] > a0[2] else -L)
            s0, s1 = sx(xa) * dens, sx(xb) * dens
            mid = [(a0[c] + b0[c]) / 2 for c in range(3)]
            # outward: away from the profile's centroid
            if cen: cz, cy = cen[0], self.y(x, cen[1], cen[2])
            else: cz = sum(q[0] for q in prof) / len(prof); cy = sum(self.y(x, q[1], q[2]) for q in prof) / len(prof)
            fr = (0.0, mid[1] - cy, mid[2] - cz)
            self.poly(tex, [(*a0, s0, t0, *col), (*a1, s1, t0, *col), (*b1, s1, t1, *col), (*b0, s0, t1, *col)], fr)
    def pipe(self, path, r, tex, col, nside=6):
        """pipe along a 3D polyline: one straight hexagonal tube per leg, legs overlap by r at the joints, end caps"""
        path = [np.asarray(p, float) for p in path]
        for k in range(len(path) - 1):
            p0, p1 = path[k].copy(), path[k + 1].copy(); t = p1 - p0; L = float(np.linalg.norm(t)); t /= L
            def ext(q0, q1, q2):                                  # mitre: r tan(half the bend) past the joint (r at 90 degrees)
                u, v = q1 - q0, q2 - q1; c = float(np.dot(u, v) / (np.linalg.norm(u) * np.linalg.norm(v)))
                th = math.acos(max(-1.0, min(1.0, c))); return r * min(1.0, math.tan(th / 2.0)) if th > 1e-4 else 0.0
            if k > 0: p0 = p0 - t * ext(path[k - 1], path[k], path[k + 1])
            if k < len(path) - 2: p1 = p1 + t * ext(path[k], path[k + 1], path[k + 2])
            up = np.array([0, 1.0, 0]) if abs(t[1]) < 0.9 else np.array([1.0, 0, 0])
            a = np.cross(t, up); a /= np.linalg.norm(a); b = np.cross(a, t)
            ring = [[p + r * (a * math.cos(2 * math.pi * j / nside) + b * math.sin(2 * math.pi * j / nside)) for j in range(nside)] for p in (p0, p1)]
            LL = float(np.linalg.norm(p1 - p0)); n = max(1, int(math.ceil(LL / 150.0)))
            for m_ in range(n):
                f0, f1 = m_ / n, (m_ + 1) / n
                for j in range(nside):
                    j2 = (j + 1) % nside
                    A = ring[0][j] + (ring[1][j] - ring[0][j]) * f0; B = ring[0][j2] + (ring[1][j2] - ring[0][j2]) * f0
                    C = ring[0][j2] + (ring[1][j2] - ring[0][j2]) * f1; D = ring[0][j] + (ring[1][j] - ring[0][j]) * f1
                    shade = 0.8 + 0.35 * math.sin(2 * math.pi * (j + 0.5) / nside)
                    cc = [min(255, c * shade) for c in col[:3]] + [255]
                    u0, u1 = LL * f0 * 0.5, LL * f1 * 0.5
                    fr = (A + B + C + D) / 4 - (p0 + (p1 - p0) * (f0 + f1) / 2)
                    self.poly(tex, [(*A, j * 8.0, u0, *cc), (*B, j * 8.0 + 8, u0, *cc), (*C, j * 8.0 + 8, u1, *cc), (*D, j * 8.0, u1, *cc)], fr)
            for e, rg, fr in ((k == 0, ring[0], -t), (k == len(path) - 2, ring[1], t)):
                if e: self.poly(tex, [(*q, 8 * math.cos(2 * math.pi * j / nside) + 8, 8 * math.sin(2 * math.pi * j / nside) + 8, *[c * 0.7 for c in col[:3]], 255) for j, q in enumerate(rg)], fr)

def clip(P, x, keep_ge):
    out = []
    for i in range(len(P)):
        a, b = P[i], P[(i + 1) % len(P)]
        ia = (a[0] >= x) if keep_ge else (a[0] <= x); ib = (b[0] >= x) if keep_ge else (b[0] <= x)
        if ia: out.append(a)
        if ia != ib:
            t = (x - a[0]) / (b[0] - a[0]); out.append([a[j] + (b[j] - a[j]) * t for j in range(len(a))])
    return out
def to_rooms(polys, cuts):
    """cuts: [(xlo, xhi, room)] -> {room: [(tex, P, front)]}"""
    R = collections.defaultdict(list)
    for tex, P, fr in polys:
        for lo, hi, room in cuts:
            Q = clip(clip(P, lo, True), hi, False)
            if len(Q) >= 3: R[room].append((tex, Q, fr))
    return R
