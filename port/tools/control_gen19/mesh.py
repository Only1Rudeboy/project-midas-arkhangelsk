"""Small mesh toolkit for the room-19 generator (world units, authored).

A triangle is (part, tex, [v0, v1, v2]) with v = [x, y, z, s, t, r, g, b]
(s, t in texels). Winding follows the stock BG: the computed normal
cross(b - a, c - a) points AWAY from the viewer, so every face is built from a
'want' vector = the outward (visible-side) normal and oriented accordingly.
Colours are the base colour; lighting is baked later (bake())."""
import math
import numpy as np

def _sub(a, b): return (a[0]-b[0], a[1]-b[1], a[2]-b[2])
def _cross(a, b): return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def _dot(a, b): return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]
def norm(v):
    l = math.sqrt(_dot(v, v)); return (v[0]/l, v[1]/l, v[2]/l) if l > 1e-12 else (0.0, 0.0, 0.0)
def tri_normal(t): return _cross(_sub(t[1], t[0]), _sub(t[2], t[0]))
def area(t): return 0.5*math.sqrt(_dot(tri_normal(t), tri_normal(t)))

class Mesh:
    def __init__(self):
        self.tris = []          # (part, tex, [v,v,v], want(unit), flags)
    def tri(self, part, tex, vs, want, emissive=False):
        vs = [list(v) for v in vs]
        if area([v[:3] for v in vs]) < 1e-5: return
        if _dot(tri_normal([v[:3] for v in vs]), want) > 0: vs = [vs[0], vs[2], vs[1]]
        self.tris.append((part, tex, vs, norm(want), emissive))
    def poly(self, part, tex, vs, want, emissive=False):
        for i in range(1, len(vs) - 1): self.tri(part, tex, [vs[0], vs[i], vs[i+1]], want, emissive)
    def extend(self, other): self.tris.extend(other.tris)

def V(p, s, t, c):
    c = c if isinstance(c, (tuple, list)) else (c, c, c)
    return [p[0], p[1], p[2], s, t, c[0], c[1], c[2]]

def planar_uv(p, n, dens):
    """world-planar texture coordinates (texels) on the dominant plane of n"""
    ax = max(range(3), key=lambda i: abs(n[i]))
    if ax == 0: return p[2]*dens, p[1]*dens
    if ax == 1: return p[0]*dens, p[2]*dens
    return p[0]*dens, p[1]*dens

def quad(m, part, tex, pts, want, col, dens=0.75, uv=None, emissive=False):
    """pts: 4 corners in order; uv: optional 4 (s,t) texel pairs"""
    cs = col if (isinstance(col, list) and len(col) == 4) else [col]*4
    if uv is None: uv = [planar_uv(p, want, dens) for p in pts]
    vs = [V(p, uv[i][0], uv[i][1], cs[i]) for i, p in enumerate(pts)]
    m.poly(part, tex, vs, want, emissive)

def box(m, part, tex, x0, x1, y0, y1, z0, z1, col, faces='nsewtb', dens=0.75, texmap=None):
    """axis-aligned box; faces: n(+z) s(-z) e(+x) w(-x) t(+y) b(-y)"""
    F = dict(n=((0, 0, 1), [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]),
             s=((0, 0, -1), [(x0, y0, z0), (x0, y1, z0), (x1, y1, z0), (x1, y0, z0)]),
             e=((1, 0, 0), [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)]),
             w=((-1, 0, 0), [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)]),
             t=((0, 1, 0), [(x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (x1, y1, z0)]),
             b=((0, -1, 0), [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)]))
    for f in faces:
        n, pts = F[f]
        quad(m, part, (texmap or {}).get(f, tex), pts, n, col, dens)

class Frame:
    """axis frame: origin O, axis D, radial basis U, W (right-handed U x W = D)"""
    def __init__(self, O, D, U):
        self.O = np.array(O, float); self.D = np.array(norm(D)); u = np.array(U, float)
        u = u - self.D*np.dot(u, self.D); self.U = u/np.linalg.norm(u); self.W = np.cross(self.D, self.U)
    def P(self, r, a, ang):
        return tuple(self.O + self.D*a + r*(math.cos(ang)*self.U + math.sin(ang)*self.W))
    def radial(self, ang): return math.cos(ang)*self.U + math.sin(ang)*self.W

def revolve(m, part, tex, fr, prof, n, side, col, a0=0.0, a1=2*math.pi, tiles=4, tdens=0.75, emissive=False, colfn=None):
    """surface of revolution through (r, a) profile points about frame fr.
    side=+1: visible normal = (+da, -dr) rotated, i.e. outside for a profile that
    runs in +a with constant r; side=-1 inside. tiles: whole 32-texel tiles around."""
    arc = [0.0]
    for (r0, z0), (r1, z1) in zip(prof, prof[1:]): arc.append(arc[-1] + math.hypot(r1-r0, z1-z0))
    full = abs(a1 - a0 - 2*math.pi) < 1e-9
    for k in range(len(prof) - 1):
        (r0, z0), (r1, z1) = prof[k], prof[k+1]
        nr, na = (z1 - z0)*side, -(r1 - r0)*side
        for i in range(n):
            g0 = a0 + (a1 - a0)*i/n; g1 = a0 + (a1 - a0)*(i+1)/n; gm = (g0 + g1)/2
            want = tuple(nr*fr.radial(gm) + na*fr.D)
            s0, s1 = (i*32.0*tiles/n, (i+1)*32.0*tiles/n) if full else ((g0-a0)*max(r0, r1)*tdens, (g1-a0)*max(r0, r1)*tdens)
            def cc(kk, g): return colfn(kk, g) if colfn else col
            pts = [V(fr.P(r0, z0, g0), s0, arc[k]*tdens, cc(k, g0)), V(fr.P(r0, z0, g1), s1, arc[k]*tdens, cc(k, g1)),
                   V(fr.P(r1, z1, g1), s1, arc[k+1]*tdens, cc(k+1, g1)), V(fr.P(r1, z1, g0), s0, arc[k+1]*tdens, cc(k+1, g0))]
            if r0 < 1e-9: pts = [pts[0], pts[2], pts[3]]
            elif r1 < 1e-9: pts = pts[:3]
            m.poly(part, tex, pts, want, emissive)

def disc(m, part, tex, fr, r, a, n, facing, col, r_in=0.0, dens=0.75, emissive=False):
    """flat disc/annulus in the plane a, visible toward facing*D"""
    want = tuple(fr.D*facing)
    for i in range(n):
        g0, g1 = 2*math.pi*i/n, 2*math.pi*(i+1)/n
        p = [fr.P(r, a, g0), fr.P(r, a, g1)]
        if r_in > 0:
            q = [fr.P(r_in, a, g1), fr.P(r_in, a, g0)]
            pts = p + q
        else:
            pts = p + [fr.P(0, a, 0)]
        uv = [(np.dot(np.array(x) - fr.O, fr.U)*dens, np.dot(np.array(x) - fr.O, fr.W)*dens) for x in pts]
        m.poly(part, tex, [V(x, uv[j][0], uv[j][1], col) for j, x in enumerate(pts)], want, emissive)

def cylinder(m, part, tex, fr, r, a0, a1, n, col, caps=(True, True), tiles=2, emissive=False):
    revolve(m, part, tex, fr, [(r, a0), (r, a1)], n, +1, col, tiles=tiles, emissive=emissive)
    if caps[0]: disc(m, part, tex, fr, r, a0, n, -1, col, emissive=emissive)
    if caps[1]: disc(m, part, tex, fr, r, a1, n, +1, col, emissive=emissive)

def pipe_path(m, part, tex, pts, r, n, col, bend_r, tiles=2, tdens=0.6):
    """round pipe along a polyline with real torus bends of radius bend_r at
    the inner corners. Returns the list of (point, direction) ring stations."""
    P = [np.array(p, float) for p in pts]
    rings = []                      # (centre, direction, normal ref)
    def dirn(a, b): d = b - a; return d/np.linalg.norm(d)
    rings.append((P[0], dirn(P[0], P[1])))
    for i in range(1, len(P) - 1):
        d0, d1 = dirn(P[i-1], P[i]), dirn(P[i], P[i+1])
        ang = math.acos(max(-1.0, min(1.0, float(np.dot(d0, d1)))))
        if ang < 1e-6: continue
        t = bend_r*math.tan(ang/2)
        a_, b_ = P[i] - d0*t, P[i] + d1*t
        bis = (d1 - d0); bis /= np.linalg.norm(bis); c = P[i] + bis*(bend_r/math.cos(ang/2))
        nseg = max(4, int(math.ceil(math.degrees(ang)/15.0)))
        ax = np.cross(d0, d1); ax /= np.linalg.norm(ax)
        for k in range(nseg + 1):
            th = ang*k/nseg
            v0 = a_ - c
            v = v0*math.cos(th) + np.cross(ax, v0)*math.sin(th) + ax*np.dot(ax, v0)*(1 - math.cos(th))
            dk = d0*math.cos(th) + np.cross(ax, d0)*math.sin(th) + ax*np.dot(ax, d0)*(1 - math.cos(th))
            rings.append((c + v, dk))
    rings.append((P[-1], dirn(P[-2], P[-1])))
    # parallel-transported ring frames
    ref = np.cross(rings[0][1], (0, 1, 0) if abs(rings[0][1][1]) < 0.9 else (1, 0, 0)); ref /= np.linalg.norm(ref)
    frames = []
    for c, d in rings:
        ref = ref - d*np.dot(ref, d); ref /= np.linalg.norm(ref); frames.append((c, d, ref.copy()))
    along = 0.0
    for k in range(len(frames) - 1):
        (c0, d0, u0), (c1, d1, u1) = frames[k], frames[k+1]
        w0, w1 = np.cross(d0, u0), np.cross(d1, u1)
        L = float(np.linalg.norm(c1 - c0))
        for i in range(n):
            g0, g1 = 2*math.pi*i/n, 2*math.pi*(i+1)/n; gm = (g0 + g1)/2
            def p(c, u, w, g): return tuple(c + r*(math.cos(g)*u + math.sin(g)*w))
            want = tuple(math.cos(gm)*(u0 + u1)/2 + math.sin(gm)*(w0 + w1)/2)
            s0, s1 = i*32.0*tiles/n, (i+1)*32.0*tiles/n
            pts = [V(p(c0, u0, w0, g0), s0, along*tdens, col), V(p(c0, u0, w0, g1), s1, along*tdens, col),
                   V(p(c1, u1, w1, g1), s1, (along + L)*tdens, col), V(p(c1, u1, w1, g0), s0, (along + L)*tdens, col)]
            m.poly(part, tex, pts, want)
        along += L
    return frames

def bake(m, lamp_dir=(0.25, 1.0, -0.35), amb=0.50, key=0.42, fill=0.10, ao_h=36.0, gain=1.0, ao_fn=None):
    """baked vertex light: ambient + key from the ceiling lamps + a little fill,
    contact darkening near the floor (and an optional extra AO term)."""
    L = norm(lamp_dir); F = norm((-L[0], 0.3, -L[2]))
    out = []
    for part, tex, vs, want, em in m.tris:
        if em: out.append((part, tex, vs, want, em)); continue
        nv = want
        sh = amb + key*max(0.0, _dot(nv, L)) + fill*max(0.0, _dot(nv, F))
        nvs = []
        for v in vs:
            ao = 0.62 + 0.38*min(1.0, max(0.0, v[1]/ao_h))
            if ao_fn: ao *= ao_fn(v)
            f = sh*ao*gain
            nvs.append(v[:5] + [max(0, min(255, round(c*f))) for c in v[5:8]])
        out.append((part, tex, nvs, want, em))
    m.tris = out
