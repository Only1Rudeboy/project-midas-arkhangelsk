"""Survey of stock room 19: top-down + elevations of the real BG triangles and
the stan floor tiles (only for designing; writes PNGs into the audit dir)."""
import json, sys, numpy as np
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.collections import PolyCollection
import bgroom as B
OUTD = sys.argv[1] if len(sys.argv) > 1 else '/workspace/ge/control/generator19'
r = B.decode(19)
T = r['lists']['pri']['tris'] + r['lists']['sec']['tris']
d = json.load(open('/workspace/ctlmap/data.json'))
tiles = [t for t in d['tiles'] if t['room'] == 19]

def topdown(fn, tris, title, ymax=None):
    fig, ax = plt.subplots(figsize=(16, 13))
    polys = []; cols = []
    for t in sorted(tris, key=lambda t: max(p[1] for p in t['v'])):
        ys = [p[1] for p in t['v']]
        if ymax is not None and min(ys) > ymax: continue
        polys.append([(-p[0], p[2]) for p in t['v']]); cols.append(max(ys))
    pc = PolyCollection(polys, array=np.array(cols), cmap='viridis', edgecolors='k', linewidths=0.15)
    ax.add_collection(pc); fig.colorbar(pc, ax=ax, label='max Y')
    for t in tiles:
        ax.fill([-p[0] for p in t['pts']], [p[2] for p in t['pts']], fill=False, ec='r', lw=0.6)
    for p in B.portals_of(19):
        xs = [-q[0] for q in p['pts']]; zs = [q[2] for q in p['pts']]
        ax.plot(xs, zs, 'm-', lw=3); ax.text(np.mean(xs), np.mean(zs), 'portal %d' % p['index'], color='m')
    ax.set_aspect('equal'); ax.autoscale(); ax.set_title(title + '  (+Z up, -X right)')
    ax.set_xlabel('-X'); ax.set_ylabel('Z'); ax.grid(alpha=0.3)
    fig.savefig(fn, dpi=110); plt.close(fig)

if __name__ == '__main__':
    topdown(OUTD + '/survey_r19_topdown_all.png', T, 'room 19 BG (stock) + stan tiles (red)')
    topdown(OUTD + '/survey_r19_topdown_below300.png', [t for t in T if min(p[1] for p in t['v']) < 300], 'room 19 BG without ceiling (min Y < 300)')
    print('ok')
