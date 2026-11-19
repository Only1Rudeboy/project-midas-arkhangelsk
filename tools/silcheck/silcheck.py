#!/usr/bin/env python3
"""v17 objective intersection check of the silencer hand.
usage: silcheck.py <family 0|1> <records.bin> [--json out.json]
Gun + silencer geometry from the game's GE_SIL_DUMP (/tmp/sildump_<item>.txt),
hand samples from tools/silcheck (every frame, game math)."""
import sys, json, math
import numpy as np
from scipy.spatial import ConvexHull
sys.path.insert(0, __file__.rsplit('/',1)[0])
from parsedump import parse

fam = int(sys.argv[1]); recf = sys.argv[2]
item = 5 if fam == 0 else 11
dls = parse('/tmp/sildump_%d.txt' % item)
# joint offsets relative to slot 0 (GROUP positions; the root's is in slot 0 itself)
joff = {}
for ln in open('/tmp/sildump_%d.txt' % item):
    t = ln.split()
    if t and t[0] == 'GROUP':
        m = int(t[7])
        if m > 0: joff[m] = np.array([float(t[1]), float(t[2]), float(t[3])])
# the silencer: the DL with the largest min z (nv >= 20), like the game
cand = [(min(p[2] for p in d['v']), i) for i, d in enumerate(dls) if len(d['v']) >= 20]
sil = max(cand)[1]
sv = np.array(dls[sil]['v'], float)
ax = (sv[:,0].min() + sv[:,0].max()) / 2; ay = (sv[:,1].min() + sv[:,1].max()) / 2
R = np.hypot(sv[:,0]-ax, sv[:,1]-ay).max(); z0, z1 = sv[:,2].min(), sv[:,2].max()
parts = []
for i, d in enumerate(dls):
    if i == sil or not d['v']: continue
    mt = sorted(set(d['mtx'])) or [0]
    if mt[0] in (1, 2): continue          # muzzle flash planes (hidden)
    v = np.array(d['v'], float)
    if mt[0] in joff: v = v + joff[mt[0]]
    try:
        h = ConvexHull(v, qhull_options='QJ')
    except Exception:
        continue
    lo, hi = v.min(0), v.max(0)
    parts.append(dict(i=i, eq=h.equations, lo=lo, hi=hi))
rec = np.fromfile(recf, dtype=np.float32).reshape(-1, 10)
mode, t, part = rec[:,0], rec[:,1], rec[:,2]
W = rec[:,3:6].astype(float); L = rec[:,6:9].astype(float)
# silencer penetration (its own model space)
r = np.hypot(L[:,0]-ax, L[:,1]-ay)
dsil = np.minimum.reduce([R - r, L[:,2]-z0, z1-L[:,2]])
dsil = np.where(dsil > 0, dsil, 0.0)
# gun penetration: inside a part's convex hull, depth = distance to its nearest face
dgun = np.zeros(len(W)); gpart = np.full(len(W), -1)
for p in parts:
    m = np.all((W >= p['lo']) & (W <= p['hi']), axis=1)
    if not m.any(): continue
    idx = np.nonzero(m)[0]
    s = W[idx] @ p['eq'][:,:3].T + p['eq'][:,3]
    inside = np.all(s <= 0, axis=1)
    d = np.where(inside, -s.max(axis=1), 0.0)
    better = d > dgun[idx]
    dgun[idx[better]] = d[better]; gpart[idx[better]] = p['i']
ATT, DET = 1, 2
phases = {ATT: [('carry-in', 0, 0.66), ('screw-on', 0.66, 2.06), ('release+leave', 2.06, 9)],
          DET: [('reach-in+grip', 0, 0.74), ('unscrew', 0.74, 1.94), ('pull-away', 1.94, 9)]}
out = dict(family=fam, R=round(float(R),3), axis=[float(ax), float(ay)], z=[float(z0), float(z1)],
           frames=int(len(np.unique(np.round(t*1000)+mode*10000))), samples=int(len(rec)), phases=[])
tol = 0.05
for md in (ATT, DET):
    for name, a, b in phases[md]:
        m = (mode == md) & (t >= a - 1e-6) & (t < b - 1e-6)
        if not m.any(): continue
        ds, dg = dsil[m], dgun[m]
        inz = m & (L[:,2] > z0) & (L[:,2] < z1)
        gap = float((r[inz] - R).min()) if inz.any() else 99.0   # closest skin to the silencer surface
        e = dict(mode='attach' if md == ATT else 'detach', phase=name, t=[a, min(b, 2.6)],
                 sil_max=round(float(ds.max()),3), sil_gap=round(gap,2), gun_max=round(float(dg.max()),3),
                 sil_pts=int((ds > tol).sum()), gun_pts=int((dg > tol).sum()),
                 sil_frames=int(len(np.unique(t[m][ds > tol]))), gun_frames=int(len(np.unique(t[m][dg > tol]))))
        if ds.max() > tol:
            j = np.argmax(ds); e['sil_worst'] = dict(t=round(float(t[m][j]),3), part=int(part[m][j]))
        if dg.max() > tol:
            j = np.argmax(dg); e['gun_worst'] = dict(t=round(float(t[m][j]),3), part=int(part[m][j]), gunpart=int(gpart[m][j]))
        out['phases'].append(e)
for e in out['phases']:
    print('%-7s %-14s sil max %6.2f gap %5.2f (%5d pts, %3d frames)  gun max %6.2f (%5d pts, %3d frames) %s %s' % (
        e['mode'], e['phase'], e['sil_max'], e['sil_gap'], e['sil_pts'], e['sil_frames'], e['gun_max'], e['gun_pts'], e['gun_frames'],
        e.get('sil_worst',''), e.get('gun_worst','')))
print('silencer R %.2f axis (%.1f,%.1f) z %g..%g, %d frames, %d samples' % (R, ax, ay, z0, z1, out['frames'], out['samples']))
if '--json' in sys.argv: json.dump(out, open(sys.argv[sys.argv.index('--json')+1], 'w'), indent=1)
