"""Classify a stock room's triangles (floor/ceiling/wall + texture + texel density) to copy the construction."""
import sys, numpy as np, collections
import bgroom as B
def tri_info(t):
    P = np.array([p[:3] for p in t['v']], float); ST = np.array([p[3:5] for p in t['v']], float)/32.0
    n = np.cross(P[1]-P[0], P[2]-P[0]); a = np.linalg.norm(n)/2; n = n/(2*a) if a > 0 else n
    # texels per unit: solve affine map from 3D (in-plane) to st
    e1, e2 = P[1]-P[0], P[2]-P[0]; s1, s2 = ST[1]-ST[0], ST[2]-ST[0]
    dens = (np.linalg.norm(s1)+np.linalg.norm(s2))/(np.linalg.norm(e1)+np.linalg.norm(e2)+1e-9)
    kind = 'floor' if n[1] < -0.9 else 'ceil' if n[1] > 0.9 else 'wall'
    return kind, a, dens, P, n
def main(r):
    d = B.decode(r)
    g = collections.defaultdict(list)
    for l, L in d['lists'].items():
        for t in L['tris']:
            k, a, dens, P, n = tri_info(t)
            st = [w for w in t['st'] if w[0] >> 24 == 0xc0]
            g[(l, k, t['tex'])].append((a, dens, P[:, 1].min(), P[:, 1].max(), [hex(w0)+':'+hex(w1) for w0, w1 in st[-1:]], np.mean([p[5] for p in t['v']])))
    for key, v in sorted(g.items(), key=lambda kv: str(kv[0])):
        A = np.array([x[0] for x in v]); Dn = np.array([x[1] for x in v])
        print(r, key, 'n', len(v), 'area', int(A.sum()), 'dens med %.3f' % np.median(Dn), 'y %d..%d' % (min(x[2] for x in v), max(x[3] for x in v)), v[0][4], 'col %.0f' % np.mean([x[5] for x in v]))
for r in map(int, sys.argv[1:]): main(r)
