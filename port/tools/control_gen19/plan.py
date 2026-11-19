"""Check plan (internal): top view + south elevation of the new generator with the
stan collision hull, the stock block outline and the crane zone from checks.json."""
import sys, json
import numpy as np
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.collections import PolyCollection
import gen19geom as G, oldblock as O, stan19, bgroom as B
OUT = sys.argv[1] if len(sys.argv) > 1 else '/workspace/ge/control/generator19'
m, info = G.build(); R = B.decode(19); _, sel = O.find(R); S = set(sel)
old = [t['v'] for l in ('pri', 'sec') for i, t in enumerate(R['lists'][l]['tris']) if (l, i) in S]
other = [t['v'] for l in ('pri', 'sec') for i, t in enumerate(R['lists'][l]['tris']) if (l, i) not in S and min(p[1] for p in t['v']) < 300]
ck = json.load(open('checks.json')); Z = ck['crane_zone']; hole = stan19.machine_hole()
def panel(ax, a, b, sa, sb, title, top):
    ax.add_collection(PolyCollection([[(sa*p[a], sb*p[b]) for p in v] for v in other], facecolors='none', edgecolors='0.75', linewidths=0.2))
    ax.add_collection(PolyCollection([[(sa*p[a], sb*p[b]) for p in v] for v in old], facecolors='none', edgecolors='tab:blue', linewidths=0.3))
    cols = {'static': '0.25'}
    ax.add_collection(PolyCollection([[(sa*p[a], sb*p[b]) for p in tr[2]] for tr in m.tris], facecolors='none',
                      edgecolors=['tab:red' if tr[0] != 'static' else '0.2' for tr in m.tris], linewidths=0.15))
    if top:
        x, z = hole.exterior.xy; ax.plot([sa*v for v in x], [sb*v for v in z], 'g-', lw=1.6, label='stan collision hull (hole in the floor)')
    za, zb = (Z['x'], Z['z']) if top else (Z['x'], Z['y'])
    ax.add_patch(plt.Rectangle((min(sa*za[0], sa*za[1]), min(sb*zb[0], sb*zb[1])), abs(za[1]-za[0]), abs(zb[1]-zb[0]), fc=(1, .6, 0, .18), ec='orange', lw=1.5, label='crane zone (keep free)'))
    ax.set_aspect('equal'); ax.autoscale(); ax.set_title(title); ax.grid(alpha=.3); ax.legend(loc='upper right', fontsize=8)
fig, (a1, a2) = plt.subplots(2, 1, figsize=(15, 19))
panel(a1, 0, 2, -1, 1, 'gen19 top view (-X right, +Z up): new (dark/red = moving), stock block (blue), room (grey)', True)
panel(a2, 0, 1, -1, 1, 'gen19 south elevation (-X right, Y up)', False)
fig.tight_layout(); fig.savefig(OUT + '/check_plan_top_south.png', dpi=100); print('ok')
