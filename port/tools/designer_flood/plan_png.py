#!/usr/bin/env python3
"""one plan view: arrival time of the water per stan tile, exits, the new step. Usage: plan_png.py <dumpdir> <flut_daten.json> <out.png>"""
import json, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from flutlib import *
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import Polygon
from matplotlib import cm, colors
G = Geo(sys.argv[1] + '/cave_geo.json'); D = json.load(open(sys.argv[2]))
rooms = {r['room']: r for r in D['rooms']}
fig, ax = plt.subplots(figsize=(13, 9), dpi=110); fig.patch.set_facecolor('#101418'); ax.set_facecolor('#101418')
norm = colors.Normalize(0, max(r['arrival_s'] for r in D['rooms'])); cmap = matplotlib.colormaps['cool']
for t in G.T:
    pts = [(q[0], q[2]) for q in t['pts']]
    r = t['room']
    if r in rooms:
        ro = rooms[r]; c = cmap(norm(ro['arrival_s']))
        ax.add_patch(Polygon(pts, closed=True, fc=c, ec=c, lw=0.3, alpha=0.95 if ro['status'] != 'Tauchpassage' else 0.55, hatch='///' if ro['status'] == 'Tauchpassage' else None))
    else:
        ax.add_patch(Polygon(pts, closed=True, fc='#2a3038', ec='#39414b', lw=0.3))
for po in D['portals']:
    x, y, z = po['centre']['bg']; ax.text(x, z, 'P%d' % po['portal'], color='white', fontsize=7, ha='center', va='center', bbox=dict(fc='#000000aa', ec='none', pad=1))
for r, ro in rooms.items():
    ts = [t for t in G.T if t['room'] == r]
    x = sum(sum(q[0] for q in t['pts']) / len(t['pts']) for t in ts) / len(ts); z = sum(sum(q[2] for q in t['pts']) / len(t['pts']) for t in ts) / len(ts)
    ax.text(x, z + 22, '%d\n%.0f s' % (r, ro['arrival_s']), color='#ffe9a8', fontsize=7.5, ha='center', weight='bold')
sp = D['spiral']['spring']['bg']; ax.plot(sp[0], sp[2], marker='*', ms=18, color='#4fc3ff', mec='white')
ax.text(sp[0] + 25, sp[2], 'Quelle', color='#4fc3ff', fontsize=9, weight='bold')
MK = {'ufer': ('o', '#7CFC00'), 'stehufer': ('o', '#26c6da'), 'treppe': ('^', '#7CFC00'), 'kante': ('s', '#ffd54f'), 'stufe_neu': ('D', '#ff7043')}
for e in D['exits']:
    x, y, z = e['pos']['bg'] if e['kind'] != 'treppe' else e['head']['bg']; m, c = MK[e['kind']]
    ax.plot(x, z, marker=m, ms=9, color=c, mec='black'); ax.text(x + 12, z - 12, e['id'], color=c, fontsize=8, weight='bold')
for s in D['steps']:
    for st in s['faces']:
        if st['part'] != 'top': continue
        ax.add_patch(Polygon([(s['verts'][i][0], s['verts'][i][2]) for i in st['v']], closed=True, fc='#ff7043', ec='black', lw=0.4))
path = D['path']; xs = []; zs = []
for r in path[1:]:
    po = next(p for p in D['portals'] if p['portal'] == rooms[r]['entry_portal']); xs.append(po['centre']['bg'][0]); zs.append(po['centre']['bg'][2])
ax.plot([sp[0]] + xs, [sp[2]] + zs, color='white', lw=1.2, ls='--', alpha=0.7)
allx = [q[0] for r in path for i in G.byroom[r] for q in G.T[i]['pts']]; allz = [q[2] for r in path for i in G.byroom[r] for q in G.T[i]['pts']]
ax.set_xlim(min(allx) - 60, max(allx) + 60); ax.set_ylim(max(allz) + 60, min(allz) - 60); ax.set_aspect('equal'); ax.axis('off')
sm = cm.ScalarMappable(norm=norm, cmap=cmap); cb = fig.colorbar(sm, ax=ax, fraction=0.025, pad=0.01); cb.set_label('Wasser kommt an (s)', color='white'); cb.ax.tick_params(colors='white')
ax.set_title('Caverns – Flut v26: Spiralhöhle → Halle → Startseite → Lift   (schraffiert = Tauchstrecke im Endzustand, %s BG)' % D['final_level']['bg'], color='white', fontsize=11)
lg = [plt.Line2D([], [], marker=m, ls='', color=c, mec='black', label=l) for l, (m, c) in
      [('Ufer (trocken)', MK['ufer']), ('Stehufer', MK['stehufer']), ('Treppe (Stock)', MK['treppe']), ('Kante hochziehen', MK['kante']), ('neue Stufe S1', MK['stufe_neu'])]]
ax.legend(handles=lg, loc='lower left', facecolor='#1c2229', labelcolor='white', fontsize=8)
plt.savefig(sys.argv[3], facecolor=fig.get_facecolor(), bbox_inches='tight'); print('wrote', sys.argv[3])
