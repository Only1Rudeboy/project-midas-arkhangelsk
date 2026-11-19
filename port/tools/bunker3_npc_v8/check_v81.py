#!/usr/bin/env python3
"""NPC bot v8.1 (after Main's merge 9a19aba): extra live checks on top of check_v8.py. Nothing hard-coded:
names, rooms, tiles, shafts and the bolt / grate table come from port_bunker3_geo.h, port_b3v28_meta.h,
port_b3v28_alias.h and src/game (chr width).
 A alias: the v27 door alias is off for the v8 table (9a19aba). Every name of both NPC tables resolves directly;
   names that are also an OLD v27 name (alias key) are listed with their live room and must sit in their row's room
   (or be connected to it over the waynet) - i.e. no row points at a door that moved away
 B stan: every NPC position (row pad / alt / route / face / anchors / covers / grate search points / hubs) lies over
   a stan tile of its own room (seats / bunks: their 'bind' floor point, as b3Bind in port_bunker3.c) (point in the tile polygon, floor below the pad), never on a crawl tile, not in a shaft;
   wall clearance vs the guard collision width (src/game/chr.c chrwidth, world -> BG via b3_meta scale)
 C grate contract: Main's grateTick sends b3gdOnGrateOpen(bolt / 4) - the v8 grate table must have the same order and
   the same positions as Main's kB3vGrates
 D route nodes / alarm walk targets never in a shaft room"""
import sys, os, re, math, json
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import b3live as L, verteilung_v8 as V
ROOT = str(L.ROOT)
rd = lambda p: open(os.path.join(ROOT, p)).read()
T3, T8 = rd('port/src/port_bunker3_npc_tbl.h'), rd('port/src/port_bunker3_npc_v8_tbl.h')
err, warn = [], []
E, W = err.append, warn.append
POS = ('wp', 'pad', 'seat', 'bunk')
# ------------------------------------------------ A alias
AL = dict(re.findall(r'\{"(\w+)", "(\w+)"\}', rd('port/src/port_b3v28_alias.h')))
GS = rd('port/src/port_bunker3_guards.c')
if 'b3vNpcName(' in re.sub(r'/\*.*?\*/', '', GS, flags=re.S): E('guards.c still calls b3vNpcName (alias on)')
toks = set(re.findall(r'"(\w+)"', T3)) | set(re.findall(r'"(\w+)"', T8))
roomkeys = set(L.ROOMID)
used = sorted(t for t in toks if t in L.NAMES)
unknown = sorted(t for t in toks if t not in L.NAMES and t not in roomkeys and not t.startswith('B3V8_'))
rowroom = {}
for r in V.ROWS:
    for n in [r['pad'], r['alt'], r['face']] + r['route']:
        if n: rowroom.setdefault(n, set()).add(r['room'])
for t in unknown: W('name %s in an NPC table is neither a live name nor a room key (check context)' % t)
ovl = [t for t in used if t in AL]
for t in ovl:
    i = L.info(t); rr = rowroom.get(t, set())
    tgt = L.info(AL[t]) if AL[t] in L.NAMES else None
    moved = tgt and i.get('p') and math.dist(i['p'], tgt['p'])
    ok = not rr or i.get('roomkey') in rr or any(L.wp_path(L.nearest_wp(i['p'], i['room'])[0], L.nearest_wp(L.info(x['pad'])['p'], L.info(x['pad'])['room'])[0]) is not None
                                                  for x in V.ROWS if x['room'] in rr)
    print('ALIAS-KEY %-14s live room %-4s (the v27 alias would give %s, %.0f BG away) rows in %s%s' % (t, i.get('roomkey'), AL[t], moved or 0, ','.join(sorted(rr)) or '-', '' if ok else '  <-- WRONG'))
    if not ok: E('%s: row room %s, live name in %s' % (t, rr, i.get('roomkey')))
# ------------------------------------------------ B stan
FL = r'(-?\d+)'
TILES = []
for m in re.finditer(r'\{(\d+),(\d+),\d+,\{[^}]*\},\{(\d+),\d+\},\{(.*?)\}\},\{([-\d,]+)\}\}', L._arr('kB3Tiles')):
    room, n, special = int(m.group(1)), int(m.group(2)), int(m.group(3))
    pts = [tuple(map(int, p)) for p in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+)\}', m.group(4))][:n]
    links = list(map(int, m.group(5).split(',')))[:n]
    TILES.append(dict(room=room, pts=pts, links=links, special=special))
NT = int(re.search(r'#define B3_NTILES (\d+)', L.G).group(1))
assert len(TILES) == NT, (len(TILES), NT)
BYROOM = {}
for k, t in enumerate(TILES): BYROOM.setdefault(t['room'], []).append(k)
def inside(P, x, z):
    c = False; n = len(P)
    for a in range(n):
        x1, z1 = P[a][0], P[a][2]; x2, z2 = P[(a + 1) % n][0], P[(a + 1) % n][2]
        if (z1 > z) != (z2 > z) and x < (x2 - x1) * (z - z1) / (z2 - z1) + x1: c = not c
    return c
def onedge(P, x, z, eps=0.01):
    n = len(P)
    for a in range(n):
        if segd(P[a], P[(a + 1) % n], x, z) < eps: return True
    return False
def plane_y(P, x, z):
    a = P[0]
    for b in P[1:]:
        for c in P[2:]:
            u = [b[i] - a[i] for i in range(3)]; v = [c[i] - a[i] for i in range(3)]
            nx, ny, nz = u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]
            if abs(ny) > 1e-6: return a[1] - (nx * (x - a[0]) + nz * (z - a[2])) / ny
    return a[1]
def segd(p, q, x, z):
    dx, dz = q[0] - p[0], q[2] - p[2]; L2 = dx * dx + dz * dz
    t = 0 if L2 == 0 else max(0, min(1, ((x - p[0]) * dx + (z - p[2]) * dz) / L2))
    return math.hypot(x - (p[0] + t * dx), z - (p[2] + t * dz))
CHRW = float(re.search(r'chrwidth = ([\d.]+)f;', rd('src/game/chr.c')).group(1))
SC = json.load(open(os.path.join(ROOT, 'port/tools/bunker3/docs/b3_meta.json')))['scale_world_per_bg']
CLR = CHRW / SC   # BG
def stan(name, what):
    i = L.info(name)
    if not i or i['kind'] not in POS: return None
    x, y, z = i['p']; room = i['room']
    if i['kind'] in ('seat', 'bunk'):   # port_bunker3.c: seat / bunk pad lies on the furniture, its stan is the floor at 'bind'
        x, y, z = L.rec(name)['bind']
    if room in L.SHAFTS: E('%s (%s): in shaft room %s' % (name, what, i['roomkey'])); return None
    best = None
    for k in BYROOM.get(room, []):
        P = TILES[k]['pts']
        if inside(P, x, z) or onedge(P, x, z):
            ty = plane_y(P, x, z); dy = y - ty
            if -2 <= dy <= 80 and (best is None or dy < best[1]): best = (k, dy)
    if best is None:
        near = min((min(segd(TILES[k]['pts'][a], TILES[k]['pts'][(a + 1) % len(TILES[k]['pts'])], x, z) for a in range(len(TILES[k]['pts']))), k) for k in BYROOM.get(room, [(0)])) if BYROOM.get(room) else (None, None)
        E('%s (%s): no stan tile of %s under (%.0f,%.0f,%.0f) (nearest tile edge %s BG)' % (name, what, i['roomkey'], x, y, z, '%.1f' % near[0] if near[0] is not None else '-'))
        return None
    k, dy = best
    if TILES[k]['special'] == 1: E('%s (%s): on a crawl tile in %s' % (name, what, i['roomkey']))
    ty = y - dy; wall = 1e9
    for kk in BYROOM[room]:
        P = TILES[kk]['pts']
        for a in range(len(P)):
            if TILES[kk]['links'][a] != -1: continue
            if abs(P[a][1] - ty) > 30 and abs(P[(a + 1) % len(P)][1] - ty) > 30: continue
            wall = min(wall, segd(P[a], P[(a + 1) % len(P)], x, z))
    return dict(dy=dy, wall=wall, kind=i['kind'], room=i['roomkey'])
pts = {}
def add(n, w):
    if n and n in L.NAMES: pts.setdefault(n, set()).add(w)
for r in V.ROWS:
    add(r['pad'], 'post'); add(r['alt'], 'alt'); add(r['face'], 'face')
    for n in r['route']: add(n, 'route')
for n in re.findall(r'\{"(\w+)", "(\w+)", B3V8_IDLE_\w+\}', T8):
    add(n[0], 'anchor-from'); add(n[1], 'anchor')
for n in re.findall(r'\{ "(B3_cover_\w+)"', T8): add(n, 'cover')
for n in re.findall(r'\{ "\w+", "\w+", "(\w+)", \{', T8): add(n, 'grate search')
for t in used:
    if t not in pts: add(t, 'table')
res = {n: stan(n, '/'.join(sorted(w))) for n, w in sorted(pts.items())}
ok = {n: v for n, v in res.items() if v}
tight = sorted((v['wall'], n) for n, v in ok.items() if v['wall'] < CLR and v['kind'] in ('wp', 'pad'))
for d, n in tight:
    (E if d < 1.0 else W)('%s (%s, %s): %.1f BG from a wall edge (guard width %.1f BG)' % (n, '/'.join(sorted(pts[n])), ok[n]['room'], d, CLR))
dys = sorted(v['dy'] for v in ok.values())
print('STAN %d NPC positions checked: %d over their room floor (pad above floor %.0f..%.0f BG), %d with a wall closer than the guard width %.1f BG, crawl 0 = %s' % (
    len(res), len(ok), dys[0] if dys else 0, dys[-1] if dys else 0, len(tight), CLR, not any('crawl' in e for e in err)))
# ------------------------------------------------ C grate contract with Main (port_b3v28_meta.h)
M = rd('port/src/port_b3v28_meta.h'); i = M.find('kB3vGrates['); mb = M[i:M.find('};', i)]
mg = re.findall(r'\{ "(\w+)", "\w+", "\w+", \d, \{([^}]*)\}', mb)
vg = re.findall(r'\{ "(\w+)", "\w+", (?:0|"\w+"), \{([^}]*)\}', T8)
fl = lambda s: [float(v.strip().rstrip('f')) for v in s.split(',')]
if len(mg) != len(vg): E('grate tables: Main %d, v8 %d' % (len(mg), len(vg)))
nbad = 0
for k, (a, b) in enumerate(zip(vg, mg)):
    if a[0] != b[0] or math.dist(fl(a[1]), fl(b[1])) > 0.01: nbad += 1; E('grate %d: v8 %s, Main %s (b3gdOnGrateOpen index)' % (k, a[0], b[0]))
nbolt = int(re.search(r'#define B3V_NBOLTS (\d+)', M).group(1)) if re.search(r'#define B3V_NBOLTS (\d+)', M) else 4 * len(mg)
print('GRATE contract: Main kB3vGrates %d = v8 kB3V8Grates %d, order + position %s, bolts %d = 4 per grate' % (len(mg), len(vg), 'equal' if not nbad else 'DIFFERENT', nbolt))
# ------------------------------------------------ D
for r in V.ROWS:
    for n in r['route']:
        i = L.info(n)
        if i and i.get('room') in L.SHAFTS: E('%s: route node %s in a shaft' % (r['pad'], n))
print('ALIAS %d names in the NPC tables, %d of them also old v27 names (direct lookup, see ALIAS-KEY lines), %d unknown tokens' % (len(used), len(ovl), len(unknown)))
for w in warn: print('WARN', w)
for e in err: print('ERROR', e)
print('PASS: check_v81' if not err else 'FAIL: check_v81 (%d errors)' % len(err))
sys.exit(1 if err else 0)
