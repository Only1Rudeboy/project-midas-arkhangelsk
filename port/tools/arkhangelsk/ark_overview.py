"""Arkhangelsk v0.1 review sheet: the stack cross-section (y over x, host auth) with the route, plus the walkthrough
screenshots of an arkcheck run. Usage: ark_overview.py <arkcheck out dir> <png out>"""
import sys, glob, os
from pathlib import Path
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
import matplotlib.image as mpimg
HERE = Path(__file__).resolve().parent; sys.path.insert(0, str(HERE))
import arkgeo as A
out_dir, png = sys.argv[1], sys.argv[2]
shots = sorted(glob.glob(os.path.join(out_dir, '*.png')))
n = len(shots); cols = 4; rows = (n + cols - 1) // cols
fig = plt.figure(figsize=(20, 6 + 3.4 * rows))
gs = fig.add_gridspec(1 + rows, cols, height_ratios=[2.2] + [1] * rows)
ax = fig.add_subplot(gs[0, :])
L = [('Dam', -8455, 2811, -2400, 1500, '#8aa'), ('Facility', -13574.8, -13127.8, -300, 2400, '#a98'), ('Runway', -19810, -18247.6, -700, 3000, '#9a8')]
for name, y0, y1, x0, x1, c in L:
    ax.add_patch(plt.Rectangle((x0, y0), x1 - x0, y1 - y0, color=c, alpha=0.35)); ax.text(x0 + 30, y1 - 300, name, fontsize=13, weight='bold')
cx = 0.0; bx = A.BX
route = [(-1, 0, 'bungee pad 330 (crest)'), (0, A.PT, 'platform + laser plate'), (0, A.CAPY, 'shaft 1 -> vent (Facility 13)'),
         (bx, A.HFLOOR, 'exit 57/58 -> lift head'), (bx, A.RFLOOR, 'shaft 2 -> Runway room 1'), (1095, -19277.9, 'aircraft')]
xs = [p[0] for p in route]; ys = [p[1] for p in route]
ax.plot(xs[:2], ys[:2], 'b--', lw=2, label='bungee')
ax.plot([0, 0], [A.PT, A.CAPY], 'r-', lw=4, label='shaft 1 (rappel)')
ax.plot([0, bx], [A.VENT_FLOOR if hasattr(A, 'VENT_FLOOR') else A.CAPY, A.HFLOOR], 'k:', lw=1.5, label='walk through Facility')
ax.plot([bx, bx], [A.HFLOOR, A.RFLOOR], 'm-', lw=4, label='shaft 2 (freight lift)')
ax.plot([bx, 1095], [A.RFLOOR, -19277.9], 'k:', lw=1.5)
for x, y, t in route: ax.plot(x, y, 'ko'); ax.annotate(t, (x, y), textcoords='offset points', xytext=(8, 6), fontsize=10)
ax.set_xlim(-2600, 3300); ax.set_ylim(-20500, 3500); ax.set_xlabel('x (Dam authored)'); ax.set_ylabel('y (Dam authored)')
ax.set_title('Arkhangelsk v0.1 walkthrough - stack cross-section (G = 20000 live, axes A x=0 / B x=%.0f)' % bx); ax.legend(loc='lower left')
for i, s in enumerate(shots):
    a = fig.add_subplot(gs[1 + i // cols, i % cols]); a.imshow(mpimg.imread(s)); a.set_title(os.path.basename(s), fontsize=10); a.axis('off')
fig.tight_layout(); fig.savefig(png, dpi=70); print('wrote', png, n, 'shots')
