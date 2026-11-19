"""control_v9: offline clearance checks of the moving parts (hatch, bolts,
carriage, ram) and the stock roof gun, on sampled surfaces in a 0.5-unit grid.
pose(): the same transforms as the runtime (port_controlpatch.c cpAnimPose)."""
import math
import numpy as np
RES = 0.5
def pose_xy(x, y, grp, P, pivot, G):
    """Apply a pose P (dict: bolt, phi_deg, carr, fan) to an authored point of group grp."""
    if grp == G['bolts']: x = x - P['bolt']
    if grp in (G['leaf_w'], G['leaf_e'], G['bolts']):
        a = math.radians(P['phiE'])*-1 if grp == G['leaf_e'] else math.radians(P['phiW'])
        px, py = pivot[grp]; c, s = math.cos(a), math.sin(a)
        x, y = px + (x - px)*c - (y - py)*s, py + (x - px)*s + (y - py)*c
    if grp == G['carriage'] or grp == G.get('carr_beacon'): y += P['carr']
    if grp == G['ram_stage2']: y += P['carr']/2
    return x, y
def sample(tris, step=0.8):
    pts = []
    for t in tris:
        a, b, c = [np.array(p[:3], float) for p in t]
        n = max(1, int(math.ceil(max(np.linalg.norm(b - a), np.linalg.norm(c - a), np.linalg.norm(c - b))/step)))
        for i in range(n + 1):
            for j in range(n + 1 - i):
                u, v = i/n, j/n
                pts.append(a + (b - a)*u + (c - a)*v)
    return np.array(pts) if pts else np.zeros((0, 3))
class Grid:
    """Exact nearest-distance test on sampled points (cell hashing)."""
    def __init__(self, lo, hi): pass
    def occ(self, pts, thr):
        cell = max(thr, 0.5)
        keys = np.floor(pts/cell).astype(np.int64)
        order = np.lexsort(keys.T[::-1]); keys = keys[order]; pts = pts[order]
        uk, start = np.unique(keys, axis=0, return_index=True)
        d = {tuple(k): pts[start[i]:(start[i+1] if i + 1 < len(start) else len(pts))] for i, k in enumerate(uk)}
        return (d, cell, thr)
    def hits(self, occ, pts):
        d, cell, thr = occ
        keys = np.floor(pts/cell).astype(np.int64)
        uk, inv = np.unique(keys, axis=0, return_inverse=True)
        bad = []
        for i, k in enumerate(uk):
            near = [d[n] for n in ((k[0]+a, k[1]+b, k[2]+c) for a in (-1, 0, 1) for b in (-1, 0, 1) for c in (-1, 0, 1)) if n in d]
            if not near: continue
            B = np.vstack(near); A = pts[inv.ravel() == i]
            dd = ((A[:, None, :] - B[None, :, :])**2).sum(-1).min(1)
            bad.append(A[dd < thr*thr])
        return np.vstack(bad) if bad else np.zeros((0, 3))
