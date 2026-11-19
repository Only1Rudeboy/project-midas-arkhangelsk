"""ONE overview image for the stealth design (Entwurf offline, NICHT im Spiel): per layer the floors
(grey = lit, dark blue = dark zone), camera coverage (red), cameras with their sweep cone, alarms,
vent shafts + gratings, and the stealth route (route 2) of every objective.
Inputs build/bunker3.pkl, build/stealth.json. Output docs path given on the command line."""
import pickle, json, sys, math, collections
from pathlib import Path
import numpy as np
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import Wedge, Polygon
HERE = Path(__file__).parent
D = pickle.load(open(HERE/'build'/'bunker3.pkl', 'rb')); ST = json.load(open(HERE/'build'/'stealth.json'))
rooms = D['rooms']; LAYERS = ['E0', 'E-1', 'E-2', 'E-3']
cellmap = {}
for k, cs in ST['cells'].items():
    for x, y, z, nc, lum in cs: cellmap[(k, round(x), round(z))] = (nc, lum)
fig, axs = plt.subplots(2, 2, figsize=(20, 22)); fig.patch.set_facecolor('#111318')
CEN = {}
for k, cs in ST['cells'].items():
    if cs: CEN[k] = (float(np.mean([c[0] for c in cs])), float(np.mean([c[2] for c in cs])))
ROUTECOL = ['#40c0ff', '#ff9a30', '#b070ff', '#50e070', '#ff60b0', '#e0e040']
for ax, L in zip(axs.flat, LAYERS):
    ax.set_facecolor('#111318')
    ks = [k for k, r in rooms.items() if r['layer'] == L]
    for k in ks:
        for x, y, z, nc, lum in ST['cells'].get(k, []):
            col = '#c83030' if nc else ('#1c2a5a' if lum < 0.25 else '#6c7078')
            ax.add_patch(plt.Rectangle((x-12.5, z-12.5), 25, 25, color=col, lw=0))
        if rooms[k].get('shaft'):
            for (x0, x1, z0, z1) in rooms[k]['rects']: ax.add_patch(plt.Rectangle((x0, z0), x1-x0, z1-z0, fill=False, ec='#30e0a0', lw=1.5, ls='--'))
        if k in CEN: ax.text(CEN[k][0], CEN[k][1], k, color='w', fontsize=8, ha='center', va='center', weight='bold')
    for c in ST['cams']:
        if rooms[c['room']]['layer'] != L: continue
        mx, my, mz = c['mount']
        # matplotlib angles: 0 = +x, ccw; our yaw = atan2(dx, dz) -> direction (sin, cos)
        a = math.degrees(math.atan2(math.cos(math.radians(c['yaw'])), math.sin(math.radians(c['yaw']))))
        ax.add_patch(Wedge((mx, mz), 160, a-75, a+75, color='#ff4040', alpha=0.25, lw=0))
        ax.plot(mx, mz, 's', color='#ff3030', ms=7, mec='w'); ax.text(mx+12, mz+12, c['id'], color='#ffb0b0', fontsize=7)
    for a in ST['alarms']:
        if rooms[a['room']]['layer'] != L: continue
        ax.plot(a['pos'][0], a['pos'][2], '^', color='#ffd800', ms=9, mec='k'); ax.text(a['pos'][0]+12, a['pos'][2]-22, a['id'], color='#ffe680', fontsize=7)
    for g in ST['grates']:
        if rooms[g['a']]['layer'] != L: continue
        ax.plot(g['pos'][0], g['pos'][2], 'D', color='#30e0a0', ms=7, mec='k')
    li = 0
    for oid, rr in ST['routes'].items():
        path = [k for k in rr[1][0] if k in CEN and rooms[k]['layer'] == L]
        if len(path) < 2: continue
        P = np.array([CEN[k] for k in path]); col = ROUTECOL[li % len(ROUTECOL)]; li += 1
        ax.plot(P[:, 0], P[:, 1], '-', color=col, lw=2.2, alpha=0.9); ax.text(P[-1, 0], P[-1, 1]-30, oid, color=col, fontsize=9, weight='bold')
    ax.set_aspect('equal'); ax.autoscale_view(); ax.tick_params(colors='#888', labelsize=7)
    ax.set_title('%s  (BG units, X right, Z up)' % L, color='w')
fig.suptitle('Bunker 3 Stealth-Übersicht – Entwurf offline, NICHT im Spiel\n'
             'rot = Kamera-Abdeckung (Schwenk ±30° + Sichtkegel ±45°), dunkelblau = Dunkelzone, grau = beleuchtet & unbeobachtet; '
             '■ Kamera, ▲ Alarm, ◆ Lüftungsgitter, -- Schacht; Linien = Stealth-Route je Ziel', color='w', fontsize=13)
for ax in axs.flat:
    ax.text(0.5, 0.5, 'Entwurf offline, NICHT im Spiel', transform=ax.transAxes, color='#ffffff22', fontsize=28, ha='center', va='center', rotation=30)
out = sys.argv[1] if len(sys.argv) > 1 else str(HERE/'docs'/'stealth_overview.png')
fig.savefig(out, dpi=55, bbox_inches='tight', facecolor=fig.get_facecolor()); print('wrote', out)
