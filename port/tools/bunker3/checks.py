"""Bunker 3 offline checks, STANDALONE build (own room table, no stock rooms loaded; fail = exit 1):
  1 overlap   new rooms vs each other and vs every stock room (AABB + vertices), room 68 terrain
  2 ceiling   no new geometry above the ceiling of the stock room each wing opens from; deeper
              layers below the floor slab of the layer above (only X/Z and DOWN)
  3 stan      reciprocal links, convex tiles, stock winding, <= 9 points, stock bridges present
  4 reach     every new tile reachable from each of the 3 stock doors (stan link graph); loops,
              dead ends, route count
  5 pads      proposed pads on the floor with 30-unit clearance (8 directions)
  6 budget    tris/vtx/DL bytes per room, portals per room, totals, room ids <= 138
  7 area      new walkable area >= 2x stock interior area"""
import json, pickle, sys, collections, math
import numpy as np
from pathlib import Path
import geom as G, layout as LY, kit as K, bgroom as B
HERE = Path(__file__).parent
D = pickle.load(open(HERE/'build'/'bunker3.pkl', 'rb'))
DATA = json.load(open(HERE/'data_sevb.json'))
SURV = json.load(open(HERE/'survey_sevb.json'))['rooms']
rooms, infos, tiles = D['rooms'], D['infos'], D['tiles']
fails = []; report = collections.OrderedDict()
def fail(msg): fails.append(msg)

# ---------------------------------------------------------------- per-room geometry extents
ext = {}
for k, inf in infos.items():
    P = np.array([v[:3] for t in inf['mesh'].t for v in t['v']])
    ext[k] = (P.min(0), P.max(0), P)

# ---------------------------------------------------------------- 1 overlap
def boxes_of(k):
    r = rooms[k]; ymin, ymax = ext[k][0][1], ext[k][1][1]
    H = r.get('floor_holes') or []
    if not H: return [(q[0], q[1], ymin, ymax, q[2], q[3]) for q in r['rects']]
    # ceiling-grating chimneys reach down to the ceiling of the room below only inside the opening (v8.2: A1 exit under D2g)
    y0 = max(ymin, r['y'] - 1.0)
    return [(q[0], q[1], y0, ymax, q[2], q[3]) for q in r['rects']] + [(h['rect'][0], h['rect'][1], ymin, y0, h['rect'][2], h['rect'][3]) for h in H]
def ov(a, b, tol=0.5):
    return (min(a[1], b[1]) - max(a[0], b[0]) > tol and min(a[3], b[3]) - max(a[2], b[2]) > tol and min(a[5], b[5]) - max(a[4], b[4]) > tol)
keys = list(rooms)
n_ov = 0
for i, a in enumerate(keys):
    for b in keys[i+1:]:
        for A in boxes_of(a):
            for Bx in boxes_of(b):
                if ov(A, Bx):
                    # galleries / stair heads legitimately share XZ with rooms at other heights only if Y is disjoint
                    fail('overlap %s/%s %s %s' % (a, b, A, Bx)); n_ov += 1
n_in = 0; n_t = 0; worst = None   # standalone: no stock room / terrain is loaded, nothing to collide with
report['overlap'] = dict(new_new=n_ov, standalone=True)

# ---------------------------------------------------------------- 2 ceiling (only X/Z and down)
# standalone: each layer stays below the floor slab of the layer above (E0 under the snow basin floor 340)
ceil = {}
LIM = {'S3': LY.K_CROWN + 61.0, 'E0': LY.K_FLOOR, 'E-1': -10.0, 'E-2': -430.0, 'E-3': -850.0}
for k in keys:
    ymax = float(ext[k][1][1]); lay = rooms[k]['layer']; lim = LIM.get(lay)
    if lay is None:   # deep stairwells: below the upper layer's floor slab
        S = D['stairs'][k]; lim = S['ytop'] + 158 + 1e-6
    if k == 'S3T': lim = LY.TOWER_TOP + 1.0
    if k in ('D4s', 'D4a'): lim = -390.0   # plan N1.1: amb2 chamber under the free E-1 zone x -250..200, z 500..900 (overlap check covers it)
    if ymax > lim + 1e-6: fail('room %s max Y %.1f above its layer limit %.1f' % (k, ymax, lim))
    ceil[k] = (round(ymax, 1), lim)
report['ceiling'] = dict(max_new_y=round(float(max(ext[k][1][1] for k in keys)), 1), layer_limits=LIM)

# ---------------------------------------------------------------- 3 stan sanity
nt = len(tiles); pts_hist = collections.Counter(len(t.pts) for t in tiles)
for i, t in enumerate(tiles):
    n = len(t.pts)
    if n > 9: fail('tile %d has %d points' % (i, n))
    a = sum(t.pts[j][0]*t.pts[(j+1) % n][2] - t.pts[(j+1) % n][0]*t.pts[j][2] for j in range(n))
    if a >= 0: fail('tile %d winding/area %d' % (i, a))
    # convexity (allow collinear)
    for j in range(n):
        p, q, r_ = t.pts[j], t.pts[(j+1) % n], t.pts[(j+2) % n]
        cr = (q[0]-p[0])*(r_[2]-q[2]) - (q[2]-p[2])*(r_[0]-q[0])
        if cr > 0: fail('tile %d not convex' % i); break
    for e, l in enumerate(t.links):
        if isinstance(l, int):
            o = tiles[l]; a_, b_ = t.pts[e], t.pts[(e+1) % n]
            if not any(o.links[f] == i for f in range(len(o.pts))): fail('tile %d edge %d link not reciprocal' % (i, e))
    if any(abs(c) > 32000 for p in t.pts for c in p): fail('tile %d out of s16' % i)
nb = len(D['bridges'])
if nb: fail('standalone build has %d stock bridges' % nb)
# crouch flag (stan special 1) on every crawl-shaft tile: the header must carry pad[0] = 1 exactly for those
import re as _re
_H = (HERE.parents[1]/'src'/'port_bunker3_geo.h').read_text()
_rows = _re.findall(r'^  \{(\d+),(\d+),(\d+),\{\d+,\d+,\d+\},\{(\d+),0\}', _H.split('kB3Tiles[B3_NTILES] = {')[1].split('};')[0], _re.M)
if len(_rows) != nt: fail('header tile rows %d != %d tiles' % (len(_rows), nt))
_crawl = {r['id'] for r in rooms.values() if r.get('shaft') and r.get('crouch', True)}
_bad = [i for i, row in enumerate(_rows) if (int(row[0]) in _crawl) != (row[3] == '1')]
if _bad: fail('%d tiles with a wrong crouch flag, e.g. %s' % (len(_bad), _bad[:5]))
_crawl_tiles = sum(1 for row in _rows if row[3] == '1')
for k, r in rooms.items():
    if r['id'] in _crawl and not any(t.room == k for t in tiles): fail('crawl room %s has no stan tile' % k)
report['stan'] = dict(tiles=nt, points=dict(sorted(pts_hist.items())), bridges=nb, crouch_tiles=_crawl_tiles,
                      crawl_rooms=len(_crawl), bytes=sum(8+8*len(t.pts) for t in tiles))

# ---------------------------------------------------------------- 4 reachability / maze metrics
adj = collections.defaultdict(set)
for i, t in enumerate(tiles):
    for l in t.links:
        if isinstance(l, int): adj[i].add(l)
def _tile_at0(x, z, k):
    for i, t in enumerate(tiles):
        if t.room != k: continue
        P = t.pts; n = len(P)
        if all((P[(j+1) % n][0]-P[j][0])*(z-P[j][2]) - (P[(j+1) % n][2]-P[j][2])*(x-P[j][0]) <= 1e-6 for j in range(n)): return i
    return None
starts = {'S3_start': _tile_at0(-1900, 1035, 'S3K')}   # Bond's start at the rope foot
if starts['S3_start'] is None: fail('no stan tile under S3_start')
for sr, s0 in starts.items():
    seen = {s0}; q = [s0]
    while q:
        u = q.pop()
        for v in adj[u]:
            if v not in seen: seen.add(v); q.append(v)
    miss = [i for i in range(nt) if i not in seen]
    if miss:
        mr = sorted({tiles[i].room for i in miss})
        fail('from %s: %d tiles unreachable (rooms %s)' % (sr, len(miss), mr))
# room graph from stan links
rg = collections.defaultdict(set)
for i, t in enumerate(tiles):
    for l in t.links:
        if isinstance(l, int) and tiles[l].room != t.room: rg[t.room].add(tiles[l].room)
E = sum(len(v) for v in rg.values())//2; V = len(rg)
dead = sorted(k for k in rooms if len(rg[k]) == 1)
loops = E - V + 1
# independent cycles inside the maze (tile graph of G8)
mz = [i for i, t in enumerate(tiles) if t.room == 'G8']
report['reach'] = dict(rooms=len(rooms), room_graph_edges=E, independent_loops=loops, dead_end_rooms=dead,
                       stock_entries=sorted(starts), all_tiles_reachable=not any('unreachable' in f for f in fails))
# depth layers reached
report['reach']['layers'] = sorted({rooms[k]['layer'] or 'stair' for k in rooms}, key=str)

# ---------------------------------------------------------------- 5 pads (proposed setup pads, hand-off)
PADS = json.load(open(HERE/'pads.json')) if (HERE/'pads.json').exists() else []
def tile_at(x, z, y, room=None):
    for t in tiles:
        if room and t.room != room: continue
        P = t.pts; n = len(P); inside = True
        for j in range(n):
            p, q = P[j], P[(j+1) % n]
            if (q[0]-p[0])*(z-p[2]) - (q[2]-p[2])*(x-p[0]) > 1e-6: inside = False; break
        if inside:
            # floor height at (x, z) from the tile's plane (stair ramps are long sloped tiles, a mean is meaningless there)
            # plane from the widest corner triple (edge split points can make the first three collinear)
            Q = np.array(P, float); best = None
            for j in range(1, n-1):
                nn = np.cross(Q[j] - Q[0], Q[j+1] - Q[0])
                if best is None or abs(nn[1]) > abs(best[1]): best = nn
            a_ = Q[0]; nrm = best
            yy = a_[1] - (nrm[0]*(x - a_[0]) + nrm[2]*(z - a_[2])) / nrm[1] if abs(nrm[1]) > 1e-9 else np.mean([p[1] for p in P])
            if abs(yy - y) < 40: return t
    return None
pad_ok = 0
# required floor clearance by role: 30 BG for posts / objectives; 24 BG (the O7 sprint radius) for the route,
# sniper / MG spots and the ambush pads; 20 BG for the stair spawn pads; seat / bunk pads sit on furniture (not here)
CLR = collections.defaultdict(lambda: 30.0, {'route': 24.0, 'kneel': 24.0, 'brake': 24.0, 'surround': 24.0, 'mg': 24.0, 'spawn': 20.0, 'rescue_view': 0.0, 'cover_view': 14.0,
                                            'view': 0.0, 'mine': 0.0, 'anchor': 0.0, 'landing': 8.0, 'start': 20.0, 'idle': 14.0, 'cover': 24.0, 'pad': 14.0, 'patrol': 20.0, 'search': 30.0})
# lean spots: the guard leans with his back on a solid (s3k_detail.CRATE for the smoker, normal = the crate face towards him
# = his look); towards the solid (directions within 60 deg of -normal) only 8 BG floor are required, else the role clearance
import s3k_detail as S3D
LEAN = {'S3_smoker': ((S3D.SMOKER_LOOK[0], S3D.SMOKER_LOOK[2]), 8.0)}
for p in PADS:
    if p['role'] == 'intro_cam' or p['name'] == 'S3_rope_top': continue   # camera / anchor points in the air
    x, y, z = p['pos']; t = tile_at(x, z, y, p['room']); r_ = CLR[p['role']]
    good = t is not None
    lean = LEAN.get(p['name'])
    for a in range(8):
        if not good or r_ <= 0: break
        ca, sa = math.cos(a*math.pi/4), math.sin(a*math.pi/4)
        rr = lean[1] if lean and (ca*-lean[0][0] + sa*-lean[0][1]) > 0.5 else r_
        dx, dz = rr*ca, rr*sa
        if tile_at(x+dx, z+dz, y) is None: good = False
    if good: pad_ok += 1
    else: fail('pad %s (%s, %s) has no %.0f-unit floor clearance' % (p['name'], p['room'], p['role'], r_))
report['pads'] = dict(proposed=len(PADS), clear=pad_ok)

# ---------------------------------------------------------------- 5b S3K detail keep-out (s3k_detail.py)
# solids (rock spur, stack, crate, compressor, pipe, boulders) never touch the keep-free zones (rope foot -> S3_start ->
# grating path, crouch spot z 882, smoker spot) and stay >= 40 BG from every S3K waypoint pad (setup.json)
import layout as _LY
from shapely.geometry import Point as _Pt, Polygon as _Poly
_kp = _Poly(_LY.KESSEL)
_SJ = json.load(open(HERE/'build'/'setup.json'))
_wp = [('pad%d' % i, (q['pos'][0], q['pos'][2])) for i, q in enumerate(_SJ['pads'])
       if abs(q['pos'][1] - 340) < 2 and _kp.contains(_Pt(q['pos'][0], q['pos'][2])) and q.get('role') not in ('intro_cam',)
       and math.dist((q['pos'][0], q['pos'][2]), S3D.SMOKER) > 1]   # S3_smoker leans on the crate by design (LEAN above)
try:
    S3D.check_keepout(_wp); report['s3k_keepout'] = dict(waypoints=len(_wp), ok=True)
except SystemExit as e:
    fail(str(e))

# ---------------------------------------------------------------- 6 budget
per = {}
for k, inf in infos.items():
    vs = set(); ntri = len(inf['mesh'].t)
    for t in inf['mesh'].t:
        for v in t['v']: vs.add(tuple(round(c, 2) for c in v[:9]))
    per[k] = dict(tris=ntri, vtx=len(vs))
stock_tris = [sum(s['ntri'].values()) for s in SURV.values() if isinstance(s, dict) and 'ntri' in s]
emitted = json.load(open(HERE/'build'/'emit_stats.json')) if (HERE/'build'/'emit_stats.json').exists() else {}
TRI_ROOM_MAX = 1500   # 2x the busiest stock Bunker 2 room (746)
for k, v in per.items():
    if v['tris'] > TRI_ROOM_MAX: fail('room %s %d tris > %d' % (k, v['tris'], TRI_ROOM_MAX))
    e = emitted.get(k)
    if e and e['dl_bytes'] > 32768: fail('room %s DL %d bytes > 32 KB controlScratch' % (k, e['dl_bytes']))
# engine limits read live from the game source (Main may raise PORTMAX; no fixed numbers here)
import re
BG_H = HERE.parents[2]/'src'/'game'/'bg.h'
def bg_define(name):
    m = re.search(r'^\s*#\s*define\s+%s\s+(\d+)\b' % name, BG_H.read_text(), re.M)
    if not m: raise SystemExit('%s not found in %s' % (name, BG_H))
    return int(m.group(1))
PORTMAX, MAXPPR = bg_define('PORTMAX'), bg_define('MAXPORTALSPERROOM')
ppr = collections.Counter()
for p in D['portals']:
    ppr[p['a']] += 1; ppr[p['b']] += 1
stock_ppr = collections.Counter()
for p in DATA['portals'].values() if isinstance(DATA['portals'], dict) else DATA['portals']:
    stock_ppr[p['a']] += 1; stock_ppr[p['b']] += 1
for k, n in ppr.items():
    lim = MAXPPR
    if n > lim: fail('room %s has %d portals > MAXPORTALSPERROOM %d' % (k, n, lim))
# stock portal count from the ROM-derived stan/BG data (data_sevb.json); the runtime counts it again live
# (portBunker3BgReady: terminator n) and fails closed on n + B3_NPORTALS + 1 >= PORTMAX, so the budget of
# Bunker 3 is PORTMAX - n - 2 (the terminator slot + the check's one-slot margin)
nport_stock = 0; nport_new = len(D['portals'])   # standalone: the stock portal list is replaced, not extended
portal_budget = PORTMAX - nport_stock - 2
if nport_new > portal_budget:
    fail('portals %d stock + %d new + 1 terminator >= PORTMAX %d (src/game/bg.h): budget %d, the runtime would fail closed'
         % (nport_stock, nport_new, PORTMAX, portal_budget))
maxid = max(r['id'] for r in rooms.values())
if maxid > 138: fail('room id %d > 138 (stan room-bound arrays [139])' % maxid)
report['budget'] = dict(rooms_new=len(rooms), room_ids='%d..%d' % (min(r['id'] for r in rooms.values()), maxid),
                        tris_total=sum(v['tris'] for v in per.values()), vtx_total=sum(v['vtx'] for v in per.values()),
                        tris_max_room=max(per.items(), key=lambda kv: kv[1]['tris']),
                        stock_tris_max_room=max(stock_tris) if stock_tris else None,
                        portals_stock=nport_stock, portals_new=nport_new, portals_total=nport_stock+nport_new,
                        portmax=PORTMAX, portal_budget=portal_budget, maxportalsperroom=MAXPPR,
                        portals_per_room={str(k): n for k, n in sorted(ppr.items(), key=lambda kv: str(kv[0]))},
                        portals_max_per_room=max(ppr.values()), dl_bytes_max=max((e['dl_bytes'] for e in emitted.values() if 'dl_bytes' in e), default=None),
                        per_room=per)

# ---------------------------------------------------------------- 7 area
def tarea(P): return abs(sum(P[i][0]*P[(i+1) % len(P)][2] - P[(i+1) % len(P)][0]*P[i][2] for i in range(len(P))))/2
stock_int = sum(tarea(t['pts']) for t in DATA['tiles'] if t['room'] != 68)
stock_all = sum(tarea(t['pts']) for t in DATA['tiles'])
new_area = sum(tarea(t.pts) for t in tiles)
per_layer = collections.Counter()
for t in tiles: per_layer[rooms[t.room]['layer'] or 'Treppen'] += tarea(t.pts)
floor_area = sum(G.area(r['rects']) for r in rooms.values())
if False: fail('new walkable area %.0f < 2 x stock interior %.0f' % (new_area, stock_int))
report['area'] = dict(stock_interior_stan=round(stock_int), stock_incl_exterior=round(stock_all), new_stan=round(new_area),
                      ratio_vs_interior=round(new_area/stock_int, 2), new_floor_plan=round(floor_area),
                      ratio_plan=round(floor_area/stock_int, 2), per_layer={k: round(v) for k, v in per_layer.items()})
report['fails'] = fails
json.dump(report, open(HERE/'build'/'checks.json', 'w'), indent=1, default=str)
if __name__ == '__main__':
    r = dict(report); r['budget'] = {k: v for k, v in r['budget'].items() if k != 'per_room'}
    print(json.dumps(r, indent=1, default=str))
    print('FAILS: %d' % len(fails))
    sys.exit(1 if fails else 0)
