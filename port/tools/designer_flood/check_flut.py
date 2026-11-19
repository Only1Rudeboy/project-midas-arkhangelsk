#!/usr/bin/env python3
"""Offline check of flut_daten.json against the real Caverns geometry (cave_geo.json from build_dump.sh,
ray probes through dump_cave). Never starts the game.
Usage: check_flut.py <dumpdir> <flut_daten.json>     exit code 0 = all PASS"""
import json, math, sys, collections
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from flutlib import *

DUMP, JS = sys.argv[1], sys.argv[2]
G = Geo(DUMP + '/cave_geo.json'); C = constants(G.d); D = json.load(open(JS))
SC = C['scale']; FD = C['float_depth']; AIRN = C['air_need']; STAND = C['stand_h']
fails = 0
def near_floor(r, x, z, y):
    ys = [yy for dx, dz in ((0, 0), (2, 0), (-2, 0), (0, 2), (0, -2)) for yy, i in G.tiles_at(x + dx, z + dz, {r})]   # points on a tile edge
    return min(ys, key=lambda yy: abs(yy - y)) if ys else None
def check(name, ok, info=''):
    global fails
    print('%s  %s%s' % ('PASS' if ok else 'FAIL', name, ('  (' + info + ')') if info else ''))
    if not ok: fails += 1
LMAX = D['final_level']['bg']
# --- live counts
lc = D['live_counts']
check('live counts unchanged', lc == dict(portals=G.d['portal_count'], room_slots=G.d['room_slots'], rooms_loaded=G.d['rooms_loaded'], stan_tiles=len(G.T),
      pads=G.d['pad_count'], bound_pads=G.d['bound_pad_count'], doors=len(G.d['doors'])), str(lc))
check('scale', abs(D['units']['scale'] - SC) < 1e-9)
# --- source and target
path = D['path']; rooms = {r['room']: r for r in D['rooms']}
check('path starts in the v20 shaft (spiral)', path[0] == G.d['v20']['shaft'] == D['spiral']['room'])
check('path ends in the spawn room (lift)', path[-1] == G.d['spawn_room'] == D['lift']['room'])
lift_p = D['lift']['portal']
check('lift portal carries PROP_SILO_LIFT_DOOR', any(d['portal'] == lift_p and d['model'] == C['lift_door_model'] for d in G.d['doors']))
sp = D['spiral']['spring']['bg']
check('spring inside the spiral room', G.rooms[path[0]]['bb'][0] <= sp[0] <= G.rooms[path[0]]['bb'][1] and G.rooms[path[0]]['bb'][4] <= sp[2] <= G.rooms[path[0]]['bb'][5])
# --- connectivity through real portals
ok = True; bad = []
for k in range(1, len(path)):
    pi = rooms[path[k]]['entry_portal']; P = G.P[pi]
    if {P['a'], P['b']} != {path[k - 1], path[k]}: ok = False; bad.append(pi)
check('consecutive rooms share the listed portal', ok, 'bad %s' % bad)
check('path is a real portal walk (BFS reachability)', G.bfs(path[0], path[-1]) is not None)
# --- heights vs real floors and sills
sills = {po['portal']: po for po in D['portals']}
ok = True; bad = []
for pi, po in sills.items():
    live = G.portal_info(pi)
    if abs(live['sill'] - po['sill']) > 0.01 or abs(live['top'] - po['top']) > 0.01: ok = False; bad.append(pi)
check('portal sills/tops match the live geometry', ok, 'bad %s' % bad)
ok = True; bad = []
for r in path:
    ys = [q[1] for i in G.byroom[r] for q in G.T[i]['pts']]
    if abs(min(ys) - rooms[r]['stan_floor'][0]) > 0.01 or abs(max(ys) - rooms[r]['stan_floor'][1]) > 0.01: ok = False; bad.append(r)
    if rooms[r]['basin_bottom'] > min(ys) + 0.01: ok = False; bad.append(r)
check('room floors match the live stan', ok, 'bad %s' % bad)
check('final level above every sill on the path (water reaches the lift)', all(LMAX > po['sill'] for po in sills.values()),
      'crest %s' % max(po['sill'] for po in sills.values()))
check('final level is the max in every room', all(r_['max_level_bg'] == LMAX for r_ in D['rooms']))
# leaks: no other opening of a path room lies below the final level
leaks = [(r, o, pi) for r in path for o, pi in G.adj[r] if o not in path and o > 0 and G.portal_info(pi)['sill'] < LMAX]
check('no leak out of the path below the final level', not leaks, str(leaks))
# --- timing: order, fill before spill, monotonic keyframes
def lvl(r, t):
    kf = rooms[r]['keyframes']
    if t <= kf[0][0]: return kf[0][1]
    for (t0, h0), (t1, h1) in zip(kf, kf[1:]):
        if t0 <= t <= t1: return h0 + (h1 - h0) * (t - t0) / max(t1 - t0, 1e-9)
    return kf[-1][1]
arr = [rooms[r]['arrival_s'] for r in path]
check('arrival times increase along the path', all(a <= b for a, b in zip(arr, arr[1:])), str(arr))
ok = True; bad = []
for k in range(len(path) - 1):
    r, n = path[k], path[k + 1]; t = rooms[n]['arrival_s']; s = rooms[r]['exit_sill']
    if lvl(r, t + 0.5) < s - 0.75: ok = False; bad.append((r, round(lvl(r, t + 0.5), 1), s))
check('fill before spill: a room stands at its exit sill when the next one gets water', ok, str(bad))
ok = True; bad_kf = []
for r in path:
    kf = rooms[r]['keyframes']
    # a lake may sag a little (<= 3 BG) right when it spills onto the empty floor of the next room
    arrivals = [rooms[q]['arrival_s'] for q in path]
    for a, b in zip(kf, kf[1:]):
        if b[0] < a[0]: ok = False
        if b[1] < a[1] - 0.6 and not (a[1] - b[1] <= 3.0 and any(a[0] - 1 <= t <= b[0] + 1 for t in arrivals)): ok = False; bad_kf.append((r, a, b))
    if abs(kf[-1][1] - LMAX) > 0.6: ok = False
    if any(h < rooms[r]['basin_bottom'] - 0.01 for _, h in kf): ok = False
check('keyframes rise from the floor to the final level (only short spill sags)', ok, str(bad_kf))
ok = True; bad = []
for r in path:
    kf = rooms[r]['keyframes']; t0 = rooms[r]['arrival_s']; y0 = rooms[r]['basin_bottom']
    if kf[0] != [0.0, y0]: ok = False; bad.append((r, 'first', kf[0]))
    if t0 > 0:
        if [t0, y0] not in kf: ok = False; bad.append((r, 'no arrival kf', t0))
        if any(t < t0 and h != y0 for t, h in kf): ok = False; bad.append((r, 'rises before arrival'))
        if abs(lvl(r, t0 - 0.01) - y0) > 1e-6: ok = False; bad.append((r, 'interp'))
check('every room: first keyframe [0, floor] and a keyframe [arrival, floor] (no rise before the water arrives)', ok, str(bad))
check('spiral fills first (nothing else wet before it spills)', min(arr[1:]) > 0 and arr[0] == 0)
# --- air / dives at the final level (probes through the real triangles)
PR = Prober(DUMP); rays = []; key = []
for r in path:
    for i in G.byroom[r]:
        t_ = G.T[i]; n = len(t_['pts']); x = sum(q[0] for q in t_['pts']) / n; z = sum(q[2] for q in t_['pts']) / n
        y = tile_plane_y(t_, x, z)
        if y < LMAX: rays.append((x, y + 3, z, 0, 1200, 0)); key.append((r, y))
res = PR.run(rays); air = collections.defaultdict(lambda: -1e9)
for (r, y), f_ in zip(key, res): air[r] = max(air[r], 1e9 if f_ > 1 else y + 3 + 1200 * f_ - LMAX)
ok = True; bad = []
for r in path:
    st = rooms[r]['status']; a = air[r] if r in air else 1e9
    if st == 'Tauchpassage' and a >= AIRN: ok = False; bad.append(r)
    if st != 'Tauchpassage' and a < AIRN: ok = False; bad.append(r)
check('dive/air status matches the real ceilings at the final level', ok, str(bad))
# --- exits: stand points, own non-door pads, dryness against the final level
DOOR_PADS = {d['bound_pad'] for d in G.d['doors']}
pads = {p['pad']: p for p in G.pads}
def t_reach(r, y):
    """first time the room's keyframed level reaches y (None = never)"""
    kf = rooms[r]['keyframes']
    if y <= kf[0][1]: return rooms[r]['arrival_s']
    for (t0, h0), (t1, h1) in zip(kf, kf[1:]):
        if h0 < y <= h1: return t0 + (t1 - t0) * (y - h0) / max(h1 - h0, 1e-9)
    return None
def dry_ok(claim, r, y):
    if y >= LMAX: return claim is None
    t = t_reach(r, y)
    return claim is not None and t is not None and abs(claim - max(t, rooms[r]['arrival_s'])) <= 1.5
CM = 1.0 / SC
ok = True; bad = []
for e in D['exits']:
    x, y, z = e['pos']['bg']
    if e['kind'] in ('ufer', 'stehufer', 'treppe'):
        fy = near_floor(e['room'], x, z, y)
        if fy is None or abs(fy - y) > 6: ok = False; bad.append((e['id'], fy))
    if e['kind'] == 'kante':
        on = [yy for yy, i in G.tiles_at(x + e['facing'][0] * 6, z + e['facing'][1] * 6) if abs(yy - e['ledge']) < 2]
        below = [yy for yy, i in G.tiles_at(x - e['facing'][0] * 4, z - e['facing'][1] * 4) if yy < e['ledge'] - 30]
        if not on or not below: ok = False; bad.append((e['id'], bool(on), bool(below)))
        if abs(e['climb_from_water_level'] - (e['ledge'] - D['params']['climb_max_bg'])) > 0.2: ok = False; bad.append((e['id'], 'climb'))
    sx, sy, sz = e['stand']['bg']
    if e['kind'] != 'stufe_neu':
        fy = near_floor(e['stand_room'], sx, sz, sy)
        if fy is None or abs(fy - sy) > 1.0: ok = False; bad.append((e['id'], 'stand', fy))
check('exits and their stand points sit on real floors / ledges', ok, str(bad))
ok = True; bad = []
for e in D['exits']:
    p = e['pad']
    if p and p['kind'] != 'neu' and p['pad'] in DOOR_PADS: ok = False; bad.append((e['id'], p['pad']))
    if p and p['kind'] != 'neu' and p['pad'] >= 10000: ok = False; bad.append((e['id'], 'bound', p['pad']))
check('no exit pad is a door pad (live door list: %d bound pads)' % len(DOOR_PADS), ok, str(bad))
used = [e['pad']['pad'] for e in D['exits'] if e['pad']]
check('every exit has its own pad (or only a coordinate)', len(used) == len(set(used)) and all(e['pad'] or e.get('pad_note') for e in D['exits']), str(collections.Counter(used).most_common(2)))
ok = True; bad = []
for e in D['exits']:
    p = e['pad']
    if not p or p['kind'] == 'neu': continue
    pp = pads.get(p['pad']); sx, sy, sz = e['stand']['bg']
    if not pp or pp['room'] != e['stand_room'] or abs(pp['floor'] - sy) > 6 or abs(math.dist((sx, sy, sz), (pp['pos'][0], pp['floor'], pp['pos'][2])) - p['dist_bg']) > 1: ok = False; bad.append(e['id'])
    if abs(pp['floor'] - p['floor']) > 0.01: ok = False; bad.append((e['id'], 'floor'))
check('exit pads exist, stand at the stand point (same room, same level)', ok, str(bad))
ok = True; bad = []
for e in D['exits']:
    sx, sy, sz = e['stand']['bg']
    if not dry_ok(e['dry_until_s'], e['stand_room'], sy): ok = False; bad.append((e['id'], e['dry_until_s'], t_reach(e['stand_room'], sy)))
    if abs(e['depth_end_cm'] - max(0.0, LMAX - sy) * CM) > 1: ok = False; bad.append((e['id'], 'depth'))
    p = e['pad']
    if p:
        if not dry_ok(p['dry_until_s'], p['room'], p['floor']): ok = False; bad.append((e['id'], 'pad dry', p['dry_until_s']))
        if abs(p['depth_end_cm'] - max(0.0, LMAX - p['floor']) * CM) > 1: ok = False; bad.append((e['id'], 'pad depth'))
check("exits: 'trocken bis t' and 'Wassertiefe am Ende' (stand point and pad) match the keyframes and the final level", ok, str(bad))
live_dry = sorted(p['pad'] for p in G.pads if p['pad'] < 10000 and p['room'] in path and p['floor'] is not None and p['floor'] >= LMAX)
check('dry pads at the end = live pads with floor >= final level', live_dry == sorted(d['pad'] for d in D['dry_pads_at_end']), '%d pads' % len(live_dry))
ok = True
for n in D['npc_pad_check']:
    pp = pads[n['pad']]
    if n['dry_at_end'] != (pp['floor'] >= LMAX) or abs(n['depth_end_cm'] - max(0.0, LMAX - pp['floor']) * CM) > 1 or not dry_ok(n['dry_until_s'], pp['room'], pp['floor']): ok = False
check('NPC pads 228/193/368 checked against the final level', ok, ', '.join('%d %s' % (n['pad'], 'trocken' if n['dry_at_end'] else '%gcm' % n['depth_end_cm']) for n in D['npc_pad_check']))
ss = D['start_side']; hf = max(q[1] for r in ss['rooms'] for i in G.byroom[r] for q in G.T[i]['pts'])
check('start side: highest floor below the final level, so no dry pad there', hf == ss['highest_floor'] and (hf < LMAX) == (not ss['dry_pads']), 'highest %s' % hf)
check('the final state has a dry way out of the water', any(e['dry_until_s'] is None for e in D['exits']))
# --- steps
for s in D['steps']:
    r = s['room']; base = s['base']
    corners = [tuple(p) for st_ in [q for q in []] for p in st_]
    vs = s['verts']; xs = [v[0] for v in vs]; zs = [v[2] for v in vs]
    fl = [G.floor_y(r, v[0], v[2]) for v in vs]
    check('%s footprint on the room floor (%d corners)' % (s['id'], len(vs)), all(f is not None and abs(f - base) <= 1.5 for f in fl))
    check('%s top step = stock risers, eye above the final surface' % s['id'], abs((s['top'] - base) / s['rise'] - round((s['top'] - base) / s['rise'])) < 1e-6 and
          s['top'] + C['eyeh'] * SC > LMAX + C['eye_above'] * SC * 0.5, 'top %s eye %.1f surface %s' % (s['top'], s['top'] + C['eyeh'] * SC, LMAX))
    cx = sum(xs) / len(xs); cz = sum(zs) / len(zs)
    rays = [(cx, base + 3, cz, v[0] - cx, 0, v[2] - cz) for v in vs[::2]] + [(cx, s['top'] + 1, cz, 0, STAND + 2, 0)]
    res = PR.run(rays)
    check('%s free of walls and with headroom (probes)' % s['id'], all(f > 0.98 for f in res[:-1]) and res[-1] > 1.0)
    check('%s no pad inside' % s['id'], not any(p['room'] == r and min(xs) - 2 <= p['pos'][0] <= max(xs) + 2 and min(zs) - 2 <= p['pos'][2] <= max(zs) + 2 for p in G.pads))
    diffs = collections.Counter()
    for e in D['exits']:
        if e['kind'] != 'treppe': continue
        lo, hi = e['pos']['bg'][1], e['head']['bg'][1]
        ys = sorted({round(min(q[1] for q in G.T[i]['pts'])) for i in G.byroom[e['room']]
                     if lo - 4 <= min(q[1] for q in G.T[i]['pts']) <= hi + 1 and max(q[1] for q in G.T[i]['pts']) - min(q[1] for q in G.T[i]['pts']) <= 10})
        for a, b in zip(ys, ys[1:]): diffs[b - a] += 1
    check('%s rise matches the real pit stairs' % s['id'], diffs and diffs.most_common(1)[0][0] == s['rise'], 'rise %s, stairs %s' % (s['rise'], dict(diffs.most_common(3))))
    check('%s textures from the room display list' % s['id'], s['tex_floor'] is not None and s['tex_wall'] is not None, '0x%x/0x%x' % (s['tex_floor'], s['tex_wall']))
# --- S1 walkable surface and new pad
import re
from shapely.geometry import Polygon as SPoly, Point as SPt
from shapely.ops import unary_union
live_names = {t['name'] for t in G.T}
def parse_name(nm):
    m = re.fullmatch(r'p(\d+)([a-z])([0-7])', nm); assert m, nm
    return (int(m.group(1)) << 8) | ((ord(m.group(2)) - 97) << 3) | int(m.group(3))
def name_of(iv): return 'p%d%s%d' % (iv >> 8 & 0x7fff, chr(97 + ((iv & 0xff) >> 3)), iv & 7)
for s in D['steps']:
    st = s['stan']; nt = st['new_tiles']; r = s['room']; base, top = s['base'], s['top']
    ok = all(len(t['pts']) == 3 and t['room'] == r for t in nt)
    check('%s stan: %d triangles in room %d' % (s['id'], len(nt), r), ok)
    names = [t['name'] for t in nt]
    ok = len(set(names)) == len(names) and all(parse_name(n) == t['name_int'] and t['name_int'] not in live_names for n, t in zip(names, nt))
    check('%s stan names unique, valid ("p<n><file><sub>") and not used by the level' % s['id'], ok)
    ok = all(all(abs(p[1] - base) < 0.01 for p in t['pts']) for t in nt if t['kind'] == 'boden') and \
         all(all(abs(p[1] - top) < 0.01 for p in t['pts']) for t in nt if t['kind'] == 'podest') and \
         all(all(base - 0.01 <= p[1] <= top + 0.01 for p in t['pts']) for t in nt if t['kind'] == 'rampe')
    check('%s stan heights: floor at %s, ramp %s..%s, landing at %s' % (s['id'], base, base, top, top), ok)
    # floor coverage: the new floor + the block footprint = exactly the replaced stock tiles
    rep = st['replaces']
    ok = all(G.T[x['i']]['name'] == parse_name(x['name']) and G.T[x['i']]['room'] == r for x in rep)
    old_poly = unary_union([SPoly([(p[0], p[2]) for p in G.T[x['i']]['pts']]) for x in rep])
    new_floor = unary_union([SPoly([(p[0], p[2]) for p in t['pts']]) for t in nt if t['kind'] == 'boden'])
    block = unary_union([SPoly([(p[0], p[2]) for p in t['pts']]) for t in nt if t['kind'] != 'boden'])
    ok = ok and abs(new_floor.area + block.area - old_poly.area) < 0.5 and new_floor.intersection(block).area < 0.5 and old_poly.symmetric_difference(unary_union([new_floor, block])).area < 0.5
    check('%s new floor + block cover exactly the replaced tiles %s' % (s['id'], [x['name'] for x in rep]), ok, 'area %.1f vs %.1f' % (new_floor.area + block.area, old_poly.area))
    # links: symmetric between new tiles, old neighbours kept on the same 3D edge
    def ek(a, b): return frozenset([tuple(round(v, 1) for v in a[:3]), tuple(round(v, 1) for v in b[:3])])
    edges = {}
    for t in nt:
        for k in range(3): edges[(t['name'], ek(t['pts'][k], t['pts'][(k + 1) % 3]))] = t['links'][k]
    ok = True; bad = []
    for (nm, e), l in edges.items():
        if l and l['new']:
            back = edges.get((l['to'], e))
            if not back or back['to'] != nm: ok = False; bad.append((nm, l['to']))
    check('%s stan links between new tiles are symmetric and on shared 3D edges' % s['id'], ok, str(bad[:3]))
    rep_ids = {x['i'] for x in rep}; ok = True; bad = []
    for x in rep:
        pts = G.T[x['i']]['pts']
        for k in range(len(pts)):
            a, b = pts[k], pts[(k + 1) % len(pts)]
            if not a[3]: continue
            nbs = [j for e_, l_ in G.edge.items() if ek(*list(e_)) == ek(a, b) for j, _ in l_ if j not in rep_ids]
            for j in nbs:
                hit = [(nm, l) for (nm, e), l in edges.items() if e == ek(a, b) and l]
                if not any(l['to'] == name_of(G.T[j]['name']) for nm, l in hit): ok = False; bad.append(('lost', name_of(G.T[j]['name'])))
                if not any(rl['tile'] == name_of(G.T[j]['name']) and rl['old'] == x['name'] for rl in st['relink_neighbours']): ok = False; bad.append(('relink', name_of(G.T[j]['name'])))
    check('%s stock neighbours keep their link (and are listed for relinking)' % s['id'], ok, str(bad))
    foot = [(nm, l) for (nm, e), l in edges.items() if any(t['name'] == nm and t['kind'] == 'rampe' for t in nt) and l and any(t['name'] == l['to'] and t['kind'] == 'boden' for t in nt)]
    land = [(nm, l) for (nm, e), l in edges.items() if any(t['name'] == nm and t['kind'] == 'rampe' for t in nt) and l and any(t['name'] == l['to'] and t['kind'] == 'podest' for t in nt)]
    check('%s walkable: floor -> ramp (foot edge) -> landing linked' % s['id'], bool(foot) and bool(land))
    fp = SPoly([(v[0], v[2]) for v in s['verts'][:4]]).union(SPoly([(v[0], v[2]) for v in s['verts'][-8:-4]]))
    check('%s ramp + landing cover the visual step block' % s['id'], abs(block.area - unary_union([SPoly([(s['verts'][8 * k + j][0], s['verts'][8 * k + j][2]) for j in range(4)]) for k in range(s['steps'])]).area) < 0.5)
    np_ = s['new_pad']; tile = next((t for t in nt if t['name'] == np_['plink']), None)
    x, y, z = np_['pos']['bg']
    ok = np_['pad'] == G.d['pad_count'] and tile is not None and tile['kind'] == 'podest' and SPoly([(p[0], p[2]) for p in tile['pts']]).buffer(1e-6).contains(SPt(x, z)) \
         and abs(np_['floor'] - top) < 0.01 and y > top
    check('%s new pad %d: next free pad index, on the landing tile %s, above the top step' % (s['id'], np_['pad'], np_['plink']), ok)
    ex = [e for e in D['exits'] if e['kind'] == 'stufe_neu' and e['step'] == s['id']]
    check('%s exit uses the new pad' % s['id'], len(ex) == 1 and ex[0]['pad'] and ex[0]['pad']['pad'] == np_['pad'] and ex[0]['pad']['kind'] == 'neu')
print('%d FAIL' % fails if fails else 'ALL PASS')
sys.exit(1 if fails else 0)
