"""SurBunk v4.3.1: an original transport helicopter ("SB-8") for the Surface intro, built procedurally.
Model space in metres: x = left (the cabin door side), y = up (0 = the snow under the skids), z = forward.
Exported to the hull node of the carrier aircraft prop (model 282 at scale 470: 1 m = 528 local units, origin
1.513 m above the snow). Lighting is baked into the vertex colours (sun from the upper front left)."""
import math
import numpy as np

L_PER_M = 528.0
ORIGIN_Y = 1.513

SUN = np.array([0.45, 0.80, 0.40]); SUN /= np.linalg.norm(SUN)


class Mesh:
    def __init__(self):
        self.v = []      # (x, y, z)
        self.c = []      # (r, g, b, a)
        self.t = {'opa': [], 'xlu': []}

    def add_v(self, p, col):
        self.v.append(tuple(float(q) for q in p)); self.c.append(tuple(int(max(0, min(255, round(q)))) for q in col))
        return len(self.v) - 1

    def tri(self, a, b, c, group='opa'):
        self.t[group].append((a, b, c))


def shade(base, n, inside=False, ao=1.0, y=None):
    n = np.asarray(n, float); ln = np.linalg.norm(n)
    n = n / ln if ln > 1e-9 else np.array([0.0, 1.0, 0.0])
    d = max(0.0, float(np.dot(n, SUN)))
    back = max(0.0, float(np.dot(n, -SUN)))
    if inside:
        k = 0.55 + 0.25 * d + 0.12 * (n[1] * 0.5 + 0.5)
    else:
        k = 0.40 + 0.58 * d + 0.20 * (n[1] * 0.5 + 0.5) + 0.06 * back
    if y is not None and not inside:
        k *= 0.86 + 0.14 * min(1.0, max(0.0, (y - 0.5) / 2.5))   # a little darker low down
    k *= ao
    return [base[0] * k, base[1] * k, base[2] * k, base[3] if len(base) > 3 else 255]


def poly(m, pts, base, group='opa', inside=False, ao=1.0, flip=False, normal=None):
    """flat polygon (convex, fan) with one shade"""
    pts = [np.asarray(p, float) for p in pts]
    n = normal if normal is not None else np.cross(pts[1] - pts[0], pts[2] - pts[0])
    if flip: n = -np.asarray(n)
    yc = sum(p[1] for p in pts) / len(pts)
    col = shade(base, n, inside, ao, yc)
    ids = [m.add_v(p, col) for p in pts]
    for i in range(1, len(ids) - 1):
        m.tri(ids[0], ids[i], ids[i + 1], group)
    return ids


def box(m, x0, x1, y0, y1, z0, z1, base, inside=False, ao=1.0, faces='xyzXYZ', group='opa'):
    P = lambda a, b, c: (a, b, c)
    if 'x' in faces: poly(m, [P(x0, y0, z0), P(x0, y0, z1), P(x0, y1, z1), P(x0, y1, z0)], base, group, inside, ao, normal=(-1, 0, 0))
    if 'X' in faces: poly(m, [P(x1, y0, z0), P(x1, y1, z0), P(x1, y1, z1), P(x1, y0, z1)], base, group, inside, ao, normal=(1, 0, 0))
    if 'y' in faces: poly(m, [P(x0, y0, z0), P(x1, y0, z0), P(x1, y0, z1), P(x0, y0, z1)], base, group, inside, ao, normal=(0, -1, 0))
    if 'Y' in faces: poly(m, [P(x0, y1, z0), P(x0, y1, z1), P(x1, y1, z1), P(x1, y1, z0)], base, group, inside, ao, normal=(0, 1, 0))
    if 'z' in faces: poly(m, [P(x0, y0, z0), P(x0, y1, z0), P(x1, y1, z0), P(x1, y0, z0)], base, group, inside, ao, normal=(0, 0, -1))
    if 'Z' in faces: poly(m, [P(x0, y0, z1), P(x1, y0, z1), P(x1, y1, z1), P(x0, y1, z1)], base, group, inside, ao, normal=(0, 0, 1))


def tube(m, a, b, r, base, seg=8, caps=True):
    a = np.asarray(a, float); b = np.asarray(b, float)
    ax = b - a; ax /= np.linalg.norm(ax)
    up = np.array([0, 1, 0]) if abs(ax[1]) < 0.9 else np.array([1, 0, 0])
    u = np.cross(ax, up); u /= np.linalg.norm(u); w = np.cross(ax, u)
    ring = lambda c: [c + r * (math.cos(2 * math.pi * k / seg) * u + math.sin(2 * math.pi * k / seg) * w) for k in range(seg)]
    ra, rb = ring(a), ring(b)
    for k in range(seg):
        k2 = (k + 1) % seg
        n = (ra[k] + ra[k2]) / 2 - a
        poly(m, [ra[k], ra[k2], rb[k2], rb[k]], base, normal=n)
    if caps:
        poly(m, ra[::-1], base, normal=-ax); poly(m, rb, base, normal=ax)


def disc(m, c, r, base, seg, group, alpha_in, alpha_out, axis='y', y_off=0.0):
    c = np.asarray(c, float)
    def pt(k, rr):
        a = 2 * math.pi * k / seg
        if axis == 'y': return c + np.array([rr * math.cos(a), y_off, rr * math.sin(a)])
        return c + np.array([y_off, rr * math.cos(a), rr * math.sin(a)])
    col_i = list(base[:3]) + [alpha_in]; col_o = list(base[:3]) + [alpha_out]
    ci = m.add_v(c + (np.array([0, y_off, 0]) if axis == 'y' else np.array([y_off, 0, 0])), col_i)
    mid = [m.add_v(pt(k, r * 0.55), list(base[:3]) + [int((alpha_in + alpha_out) * 0.7)]) for k in range(seg)]
    out = [m.add_v(pt(k, r), col_o) for k in range(seg)]
    for k in range(seg):
        k2 = (k + 1) % seg
        m.tri(ci, mid[k], mid[k2], group)
        m.tri(mid[k], out[k], out[k2], group); m.tri(mid[k], out[k2], mid[k2], group)
