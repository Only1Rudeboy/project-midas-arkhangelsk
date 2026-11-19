"""Identifies the stock machine block of room 19 (the triangles that the new
generator replaces visually) and the crane, from the decoded stock BG."""
import numpy as np
import bgroom as B
BOX = dict(x0=-1575.0, x1=-999.0, z0=-1452.0, z1=-1214.0)       # plan-view search box (world)
COLUMN = dict(x0=-1112.0, x1=-1066.0, z0=-1336.0, z1=-1297.0)    # lattice column on the cabinet (tex 0x190) to the ceiling

def _inside(t, b, ymax):
    P = np.array([p[:3] for p in t['v']])
    return (P[:, 0].min() >= b['x0'] and P[:, 0].max() <= b['x1'] and P[:, 2].min() >= b['z0'] and P[:, 2].max() <= b['z1']
            and P[:, 1].max() <= ymax)

def is_floor(t):
    ys = [p[1] for p in t['v']]
    return max(ys) < 0.5

def find(room=None):
    r = room or B.decode(19)
    sel = []
    for l in ('pri', 'sec'):
        for i, t in enumerate(r['lists'][l]['tris']):
            if is_floor(t): continue
            if _inside(t, BOX, 190.0) or (_inside(t, COLUMN, 361.0) and t['tex'] == 0x190):
                sel.append((l, i))
    return r, sel

def crane(r=None):
    """Crane = yellow bridge girder (0x60b) at Z ~ -1561, trolley (0x2d6/0x3f1)
    under it, hook block, cable (0xd3) and hook (0x313). Returned as AABBs."""
    r = r or B.decode(19)
    parts = dict(girder=[], trolley=[], hook=[])
    for l in ('pri', 'sec'):
        for t in r['lists'][l]['tris']:
            P = np.array([p[:3] for p in t['v']])
            if not (P[:, 2].min() >= -1575 and P[:, 2].max() <= -1545): continue
            if t['tex'] in (0x60b, 0x3f4) and P[:, 1].min() >= 260: parts['girder'].append(P)
            elif P[:, 1].min() >= 236 and P[:, 1].max() <= 272 and P[:, 0].min() > -1100 and P[:, 0].max() < -1050: parts['trolley'].append(P)
            elif P[:, 1].max() <= 238 and P[:, 1].min() >= 160 and P[:, 0].min() > -1100 and P[:, 0].max() < -1050: parts['hook'].append(P)
    out = {}
    for k, v in parts.items():
        A = np.vstack(v); out[k] = (A.min(0).tolist(), A.max(0).tolist(), len(v))
    return out
