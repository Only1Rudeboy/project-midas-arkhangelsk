"""Arkhangelsk: quick top / side views of stock rooms (authored coords) for planning the connections."""
import sys, json
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'bunker3'))
import bgroom as B
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.collections import PolyCollection
LVN = {'dam': 'dam', 'ark': 'ark', 'run': 'run'}
def tris(lv, r):
    B.use(LVN[lv]); d = B.decode(r); out = []
    for ln, L in d['lists'].items():
        for t in L['tris']: out.append((ln, [tuple(v[:3]) for v in t['v']], t))
    return out
def view(lv, rooms, path, axes=((0, 2), (0, 1), (2, 1)), mark=()):
    fig, ax = plt.subplots(1, len(axes), figsize=(7 * len(axes), 7))
    cols = plt.cm.tab20.colors
    for k, (a, b) in enumerate(axes):
        for i, r in enumerate(rooms):
            P = [[(v[a], v[b]) for v in T] for ln, T, _ in tris(lv, r)]
            ax[k].add_collection(PolyCollection(P, facecolor=cols[i % 20], edgecolor='k', linewidth=0.2, alpha=0.35))
            xs = [p[0] for Q in P for p in Q]; ys = [p[1] for Q in P for p in Q]
            if xs: ax[k].text(sum(xs) / len(xs), sum(ys) / len(ys), str(r), fontsize=9)
        for m in mark: ax[k].plot(m[a], m[b], 'r+', ms=14)
        ax[k].autoscale(); ax[k].set_aspect('equal'); ax[k].set_title('%s %s axes %s%s' % (lv, rooms, 'xyz'[a], 'xyz'[b]))
    fig.savefig(path, dpi=80); plt.close(fig)
if __name__ == '__main__':
    lv = sys.argv[1]; rooms = [int(x) for x in sys.argv[3].split(',')]
    mark = [tuple(map(float, m.split(','))) for m in sys.argv[4:]]
    view(lv, rooms, sys.argv[2], mark=mark)
