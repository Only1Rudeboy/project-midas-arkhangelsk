"""O7 'Zange' check (NPC plan v3: two guards side by side at the route pads O7_route18-22 and 31-33):
free walkable width (stan floor, i.e. wall/fixture clearance already applied) across the route direction at
each pad and its neighbours. Two figures of ~30 cm radius plus spacing need >= 120 cm = 64.7 BG.
If a pad is too narrow, the nearest spot on the route (within 250 BG) with enough width is proposed.
Writes build/zange.json; docgen_setup.py renders the table into STEALTH_BUNKER3.md."""
import json, pickle, math, sys
from pathlib import Path
import numpy as np
HERE = Path(__file__).parent; sys.path.insert(0, str(HERE))
D = pickle.load(open(HERE/'build'/'bunker3.pkl', 'rb')); S = json.load(open(HERE/'build'/'setup.json'))
SCALE = 0.53931433; NEED = 120.0 * SCALE; OFF = 45.0 * SCALE   # 45 cm either side of the route line
tiles = D['tiles']
BOX = [(min(p[0] for p in t.pts), max(p[0] for p in t.pts), min(p[2] for p in t.pts), max(p[2] for p in t.pts)) for t in tiles]
def floor_y(x, z, y, rooms_=None):
    for t, b in zip(tiles, BOX):
        if rooms_ and t.room not in rooms_: continue
        if not (b[0] - 1e-6 <= x <= b[1] + 1e-6 and b[2] - 1e-6 <= z <= b[3] + 1e-6): continue
        P = t.pts; sg = 0; ok = True
        for j in range(len(P)):
            p, q = P[j], P[(j+1) % len(P)]; c = (q[0]-p[0])*(z-p[2]) - (q[2]-p[2])*(x-p[0])
            if abs(c) < 1e-6: continue
            if sg == 0: sg = 1 if c > 0 else -1
            elif (c > 0) != (sg > 0): ok = False; break
        if not ok: continue
        a_, b_, c_ = (np.array(P[i], float) for i in range(3)); n = np.cross(b_ - a_, c_ - a_)
        yy = a_[1] - (n[0]*(x - a_[0]) + n[2]*(z - a_[2])) / n[1] if abs(n[1]) > 1e-9 else a_[1]
        if abs(yy - y) < 30: return yy
    return None
OPENN = {}
for q in S['passages']: OPENN.setdefault(q['a'], set()).add(q['b']); OPENN.setdefault(q['b'], set()).add(q['a'])
def width(p, d, room):
    """floor of the pad's room and of rooms joined by open passages (not through doors)"""
    rs = {room} | OPENN.get(room, set())
    nx, nz = -d[1], d[0]; out = []
    for sg in (1, -1):
        s = 0.0; y = p[1]
        while s < 400:
            yy = floor_y(p[0] + sg*nx*(s+1), p[2] + sg*nz*(s+1), y, rs)
            if yy is None: break
            s += 1; y = yy
        out.append(s)
    return out[0] + out[1], out
N = {e['name']: e for e in S['named']}; R = [N[n] for n in S['route']]
def _d(a, b):
    dx, dz = b[0]-a[0], b[2]-a[2]; L = math.hypot(dx, dz) or 1; return dx/L, dz/L
def dirs(i):
    """incoming and outgoing route direction (one of them at the ends)"""
    out = []
    if i > 0: out.append(_d(R[i-1]['pos'], R[i]['pos']))
    if i + 1 < len(R): out.append(_d(R[i]['pos'], R[i+1]['pos']))
    return out
def seg_points(i, rng=250.0, step=10.0):
    """points on the route polyline within rng (path distance) of pad i, with their direction"""
    pts = []
    for j in range(len(R)-1):
        a, b = R[j]['pos'], R[j+1]['pos']; L = math.dist(a, b)
        if L < 1: continue
        for k in range(int(L // step) + 1):
            t = k*step/L; q = [a[m] + t*(b[m]-a[m]) for m in range(3)]
            if math.dist(q, R[i]['pos']) <= rng: pts.append((q, ((b[0]-a[0])/math.hypot(b[0]-a[0], b[2]-a[2]), (b[2]-a[2])/math.hypot(b[0]-a[0], b[2]-a[2])), j))
    return pts
ZANGE = list(range(17, 22)) + list(range(30, 33))   # O7_route18-22, 31-33 (0-based)
CHECK = sorted(set(ZANGE) | {i-1 for i in ZANGE} | {i+1 for i in ZANGE if i+1 < len(R)})
rows = []
for i in CHECK:
    e = R[i]; w, (l, r) = min((width(e['pos'], d, e['room']) for d in dirs(i)), key=lambda t: t[0]); ok = w >= NEED   # the narrower cross-section
    alt = None
    if not ok:
        best = None
        for q, d, j in seg_points(i):
            w2, _ = width(q, d, R[j]['room'])
            if w2 >= NEED and (best is None or math.dist(q, e['pos']) < best[0]): best = (math.dist(q, e['pos']), q, w2)
        if best: alt = dict(pos=[round(v, 1) for v in best[1]], dist_bg=round(best[0], 1), width_bg=round(best[2], 1), width_cm=round(best[2]/SCALE))
    # the two guards side by side: centres +-OFF across the route (2 x 30 cm radius + 30 cm between = 90 cm apart),
    # each needs the 24 BG floor clearance of the NPC plan v3 (question 8) -> both sides of the pad >= OFF + 24
    d = min(dirs(i), key=lambda d: width(e['pos'], d, e['room'])[0]); nx, nz = -d[1], d[0]
    pair = [[round(e['pos'][0] + sg*nx*OFF, 1), e['pos'][1], round(e['pos'][2] + sg*nz*OFF, 1)] for sg in (1, -1)]
    pair_ok = min(l, r) >= OFF + 24.0
    ok = ok and pair_ok
    rows.append(dict(name=e['name'], room=e['room'], pos=e['pos'], zange=i in ZANGE, width_bg=round(w, 1), width_cm=round(w/SCALE), left_bg=l, right_bg=r,
                     pair=pair, pair_clear_bg=round(min(l, r) - OFF, 1), fits=ok, alt=alt))
    print('%-11s %-4s width %5.1f BG = %4.0f cm  L %3d R %3d  pair clear %5.1f  %s %s' % (e['name'], e['room'], w, w/SCALE, l, r, min(l, r) - OFF, 'ok' if ok else 'NO', alt or ''))
json.dump(dict(need_bg=round(NEED, 1), need_cm=120, rows=rows), open(HERE/'build'/'zange.json', 'w'), indent=1)
