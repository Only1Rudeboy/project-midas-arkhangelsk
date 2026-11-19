"""Bunker 3 stan (collision floor) generation.

Per floor region: conforming grid from all breakpoints (rect edges, the stock
15-unit wall clearance, door spans, fixture footprints), greedy rectangles,
then a global T-junction pass (collinear vertices inserted, as stock tiles with
up to 9 points), reciprocal links across shared edges, stock negative winding.
Stairs are ramps through the step nosings (stock stair stan)."""
import numpy as np
import geom as G

INSET = 15
MAXPTS = 9

class Tile:
    __slots__ = ('room', 'pts', 'links', 'rgb', 'hdr', 'tag', 'idx')
    def __init__(self, room, pts, tag=''):
        self.room = room; self.pts = [tuple(int(round(v)) for v in p) for p in pts]; self.links = None; self.rgb = 15; self.hdr = (0, 1, 2); self.tag = tag

def walk_grid(rects, walls, blocks, extra=(), xr=None):
    """walls: list of (axis, c, a0, a1, n) wall pieces (doors/passages excluded) that need clearance.
    blocks: XZ boxes not walkable. extra: rects walkable regardless (door thresholds into stock rooms)."""
    xs = {v for r in rects for v in (r[0], r[1])} | {v for r in extra for v in (r[0], r[1])}
    zs = {v for r in rects for v in (r[2], r[3])} | {v for r in extra for v in (r[2], r[3])}
    for ax, c, a0, a1, n in walls:
        (xs if ax == 'x' else zs).add(c + n*INSET)
        (zs if ax == 'x' else xs).update((a0, a1))
    for b in blocks:
        xs.update((b[0], b[1])); zs.update((b[2], b[3]))
    xs = sorted(xs); zs = sorted(zs)
    W = np.zeros((len(xs)-1, len(zs)-1), bool)
    for i in range(len(xs)-1):
        cx = (xs[i]+xs[i+1])/2
        for j in range(len(zs)-1):
            cz = (zs[j]+zs[j+1])/2
            ok = G.inside(rects, cx, cz)
            if ok:
                for ax, c, a0, a1, n in walls:
                    p, q = (cx, cz) if ax == 'x' else (cz, cx)
                    if a0 - INSET < q < a1 + INSET and 0 < (p - c)*n < INSET and a0 <= q <= a1:
                        ok = False; break
                    # wall end corners: keep the clearance square at outer corners too
                    if a0 - INSET < q < a1 + INSET and 0 < (p - c)*n < INSET and not (a0 <= q <= a1):
                        pass
            if ok and any(b[0] < cx < b[1] and b[2] < cz < b[3] for b in blocks): ok = False
            if not ok and any(r[0] < cx < r[1] and r[2] < cz < r[3] for r in extra): ok = True
            W[i, j] = ok
    return xs, zs, W

def rects_from_grid(xs, zs, W):
    W = W.copy(); out = []
    nx, nz = W.shape
    for j in range(nz):
        i = 0
        while i < nx:
            if not W[i, j]: i += 1; continue
            k = i
            while k+1 < nx and W[k+1, j]: k += 1
            j1 = j
            while j1+1 < nz and W[i:k+1, j1+1].all(): j1 += 1
            W[i:k+1, j:j1+1] = False
            out.append((xs[i], xs[k+1], zs[j], zs[j1+1]))
            i = k+1
    return out

def rect_tile(room, r, y, tag=''):
    x0, x1, z0, z1 = r
    yf = (lambda x, z: y) if not callable(y) else y
    # stock winding: signed area sum(x0*z1 - x1*z0) < 0
    P = [(x0, yf(x0, z0), z0), (x0, yf(x0, z1), z1), (x1, yf(x1, z1), z1), (x1, yf(x1, z0), z0)]
    t = Tile(room, P, tag); return t

def signed_area(P):
    return sum(P[i][0]*P[(i+1) % len(P)][2] - P[(i+1) % len(P)][0]*P[i][2] for i in range(len(P)))

def tjunctions(tiles):
    """Insert every tile vertex that lies inside another tile's edge (same height) into that edge."""
    from collections import defaultdict
    byline = defaultdict(list)     # ('x', x) / ('z', z) -> vertices on that line
    for t in tiles:
        for p in t.pts:
            byline[('x', p[0])].append(p); byline[('z', p[2])].append(p)
    for t in tiles:
        out = []
        n = len(t.pts)
        for i in range(n):
            a, b = t.pts[i], t.pts[(i+1) % n]
            out.append(a)
            if a[0] == b[0]: line = byline[('x', a[0])]; k = 2
            elif a[2] == b[2]: line = byline[('z', a[2])]; k = 0
            else: continue
            lo, hi = sorted((a[k], b[k]))
            mids = set()
            for p in line:
                if lo < p[k] < hi:
                    f = (p[k]-a[k])/(b[k]-a[k]); yy = a[1] + f*(b[1]-a[1])
                    if abs(p[1]-yy) <= 1.0: mids.add((p[0], int(round(yy)), p[2]))
            out += sorted(mids, key=lambda p: (p[k]-a[k])*(1 if b[k] > a[k] else -1))
        t.pts = out
    return tiles

def split_big(tiles_rects, maxpts=MAXPTS):
    return tiles_rects

def link(tiles, eps_y=1):
    edge = {}
    for ti, t in enumerate(tiles):
        n = len(t.pts)
        for e in range(n):
            a, b = t.pts[e], t.pts[(e+1) % n]
            edge.setdefault(((a[0], a[2]), (b[0], b[2])), []).append((ti, e, a[1], b[1]))
    for ti, t in enumerate(tiles):
        n = len(t.pts); t.links = [None]*n
        for e in range(n):
            a, b = t.pts[e], t.pts[(e+1) % n]
            cand = [c for c in edge.get(((b[0], b[2]), (a[0], a[2])), []) if abs(c[2]-b[1]) <= eps_y and abs(c[3]-a[1]) <= eps_y]
            assert len(cand) <= 1, ('ambiguous stan edge', t.room, a, b)
            if cand: t.links[e] = cand[0][0]
    return tiles

def hdr_for(t):
    """Plane triple: three points spanning the biggest triangle (stock: 'most extreme points')."""
    P = np.array(t.pts, float); n = len(P); best = (0, (0, 1, 2))
    for i in range(n):
        for j in range(i+1, n):
            for k in range(j+1, n):
                u = P[j]-P[i]; v = P[k]-P[i]; a = abs(u[0]*v[2]-u[2]*v[0])
                if a > best[0]: best = (a, (i, j, k))
    return best[1]

def corners(pts):
    """indices of the non-collinear vertices of a convex tile outline"""
    n = len(pts); out = []
    for i in range(n):
        a, b, c = pts[i-1], pts[i], pts[(i+1) % n]
        cr = (b[0]-a[0])*(c[2]-b[2]) - (b[2]-a[2])*(c[0]-b[0])
        if cr != 0: out.append(i)
    return out

def triangulate(t):
    """GE's floor finder only tests a tile's header triangle (stan.c
    stanFindTileBelowPos -> getShortest2dDispToInfTripleEdge): stock tiles are
    triangles with extra collinear points on their edges. Fan-split a convex
    tile into such triangles; the diagonals carry no extra points, so the
    pieces link to each other exactly and to the neighbours as before."""
    C = corners(t.pts)
    if len(C) <= 3: return [t]
    n = len(t.pts)
    def chain(i, j):   # boundary points from index i to j (inclusive), forward
        out = [t.pts[i]]
        while i != j: i = (i+1) % n; out.append(t.pts[i])
        return out
    res = []
    k = len(C)
    for m in range(1, k-1):
        ci, cj = C[m], C[m+1]
        pts = [t.pts[C[0]]] if m > 1 else chain(C[0], C[1])[:-1]
        pts += chain(ci, cj)
        if m == k-2: pts += chain(cj, C[0])[1:-1]
        nt = Tile(t.room, pts, t.tag); nt.rgb = t.rgb
        res.append(nt)
    return res
