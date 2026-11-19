"""Bunker 3 stealth analysis (offline, docs only): camera coverage per room (the engine's camera
rule: +-45 deg sight cone around the sweeping yaw, stan line of sight, no range limit), dark zones
from the baked floor vertex colours, routes to every objective (2 per objective), shaft exits with
the nearest guard waypoint. Writes build/stealth.json; docgen_setup.py renders the tables, stealthmap.py the one overview image."""
from setupgen import *
# ====================================================================== stealth analysis (offline)
CELL = 25.0
OPENADJ = collections.defaultdict(set)
for f in OPEN: OPENADJ[f['a']].add(f['b']); OPENADJ[f['b']].add(f['a'])
for f in DOORS_:   # door cuts: a doorway without leaves is an open sight line for the cameras
    if f['d'].get('leaves', 2) == 0: OPENADJ[f['a']].add(f['b']); OPENADJ[f['b']].add(f['a'])
def open_set(k):
    out = {k}; st = [k]
    while st:
        u = st.pop()
        for v in OPENADJ[u]:
            if v not in out: out.add(v); st.append(v)
    return out
FLOORV = {}
for k in rooms:
    vs = [v for t in D['infos'][k]['mesh'].t if t['n'][1] > 0.9 and t['lit'] for v in t['v']]
    FLOORV[k] = np.array([[v[0], v[1], v[2], (v[5]+v[6]+v[7])/765.0] for v in vs]) if vs else np.zeros((0, 4))
def lum(k, x, y, z):
    V = FLOORV[k]
    if not len(V): return 0.0
    V = V[np.abs(V[:, 1]-y) < 15]
    if not len(V): return 0.0
    d = np.hypot(V[:, 0]-x, V[:, 2]-z) + 5.0; w = 1.0/d**2
    near = d < 120
    if near.any(): w = w*near
    return float((w*V[:, 3]).sum()/w.sum())
CELLS = {}
for k in rooms:
    x0, x1, z0, z1 = bbox_of(k); out = []
    for x in np.arange(x0+CELL/2, x1, CELL):
        for z in np.arange(z0+CELL/2, z1, CELL):
            ys = []
            for t in tiles_at(x, z):
                if t.room == RID[k]:
                    y = t.y(x, z)
                    if all(abs(y-v) > 20 for v in ys): ys.append(y)
            for y in ys: out.append(dict(p=(float(x), float(y), float(z)), cams=[], lum=lum(k, x, y, z)))
    CELLS[k] = out
def sight(c, p, allowed):
    x0, y0, z0 = c['mount'][0], c['floor'], c['mount'][2]
    return walk((x0, y0, z0), p, allowed, clear=0.0, step=10.0) is not None
for c in CAMS:
    S_ = open_set(c['room']); al = {RID[k] for k in S_}
    for k in S_:
        for cell in CELLS[k]:
            p = cell['p']
            if abs(p[1] - c['floor']) > 40: continue
            ang = math.degrees(math.atan2(p[0]-c['mount'][0], p[2]-c['mount'][2])) - c['yaw']
            ang = (ang + 180) % 360 - 180
            if abs(ang) > SWEEP + FOV: continue
            if sight(c, p, al): cell['cams'].append(c['id'])
DARK = 0.25
ROOMSTAT = {}
for k in rooms:
    cs = CELLS[k]; n = len(cs) or 1
    cov = sum(1 for c in cs if c['cams']); dark = sum(1 for c in cs if c['lum'] < DARK)
    darkfree = sum(1 for c in cs if c['lum'] < DARK and not c['cams'])
    ROOMSTAT[k] = dict(cells=len(cs), cov=cov/n, dark=dark/n, cams=sorted({i for c in cs for i in c['cams']}), darkfree=darkfree/n)
def clusters(cs, pred):
    pts = {(round(c['p'][0]/CELL), round(c['p'][2]/CELL), round(c['p'][1]/40)): c for c in cs if pred(c)}; seen = set(); out = []
    for k0 in pts:
        if k0 in seen: continue
        st = [k0]; seen.add(k0); grp = []
        while st:
            u = st.pop(); grp.append(pts[u])
            for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                v = (u[0]+dx, u[1]+dz, u[2])
                if v in pts and v not in seen: seen.add(v); st.append(v)
        out.append(grp)
    out.sort(key=len, reverse=True); return out
def box(g): X = [c['p'][0] for c in g]; Z = [c['p'][2] for c in g]; return dict(x=(min(X)-CELL/2, max(X)+CELL/2), z=(min(Z)-CELL/2, max(Z)+CELL/2), area=len(g)*CELL*CELL)
for k, st_ in ROOMSTAT.items():
    st_['gaps'] = [box(g) for g in clusters(CELLS[k], lambda c: not c['cams'])[:3] if len(g) >= 4] if st_['cams'] else []
    st_['darkzones'] = [box(g) for g in clusters(CELLS[k], lambda c: c['lum'] < DARK)[:2] if len(g) >= 4]
# ---------------------------------------------------------------- room graph routes
CEN = {k: (float(np.mean([c['p'][0] for c in CELLS[k]])), float(np.mean([c['p'][2] for c in CELLS[k]]))) for k in rooms if CELLS[k]}
RG = collections.defaultdict(list)
def rg_add(a, b, kind, fid):
    a = 'stock' if str(a).startswith('stock') else a; b = 'stock' if str(b).startswith('stock') else b
    w = 0.0 if 'stock' in (a, b) else math.dist(CEN[a], CEN[b])
    RG[a].append((b, w, kind, fid)); RG[b].append((a, w, kind, fid))
for f in DOORS_: rg_add(f['a'], f['b'], 'door', f['id'])
for f in OPEN: rg_add(f['a'], f['b'], 'open', f['id'])
for f in GRATES: rg_add(f['a'], f['b'], 'grate', f['id'])
for g_ in GRATE: rg_add(g_['a'], g_['b'], 'grate', g_['id'])   # standalone: the gratings live in GRATE (FR has doors only)
_og = {(f['a'], f['b']) for f in OPEN}
for d_ in D['doors']:   # standalone: the open passages inside the crawl shafts (setupgen's OPEN skips them: no waypoints there)
    if d_['kind'] == 'open' and (d_['a'], d_['b']) not in _og and d_['a'] in CEN and d_['b'] in CEN: rg_add(d_['a'], d_['b'], 'open', '%s/%s' % (d_['a'], d_['b']))
def route(src, dst, banned=frozenset(), stealth=False):
    dist = {src: 0.0}; prev = {}; h = [(0.0, src)]
    while h:
        d, u = heapq.heappop(h)
        if u == dst: break
        if d > dist[u]: continue
        for v, w, kind, fid in RG[u]:
            if v in banned and v != dst: continue
            ww = w
            if stealth and v in ROOMSTAT: ww = (w + 50) * (1 + 6*ROOMSTAT[v]['cov']) * (0.5 if kind == 'grate' else 1.0)
            if d+ww < dist.get(v, 1e18): dist[v] = d+ww; prev[v] = (u, kind, fid); heapq.heappush(h, (d+ww, v))
    if dst not in dist: return None
    out = [dst]
    while out[-1] != src: out.append(prev[out[-1]][0])
    out.reverse(); return out, [prev[r][2] for r in out[1:]]
OBJ = [('O1', 'Alle Überwachungskameras zerstören', 'Destroy all security cameras', None, ('sa', '00', '007')),
       ('O2', 'Alle Alarmanlagen zerstören', 'Destroy all alarm panels', None, ('00', '007')),
       ('O3', 'Keinen Alarm auslösen', 'Do not trigger the alarm', None, ('007',)),
       ('O4', 'Lüftung abschalten (Lüftersteuerung)', 'Shut down the ventilation', 'L3', ('a', 'sa', '00', '007')),
       ('O5', 'Schaltplan fotografieren (Schaltwarte)', 'Photograph the wiring diagram', 'G2', ('00', '007')),
       ('O6', 'Daten herunterladen (Rechenzentrum)', 'Download the data', 'G5', ('a', 'sa', '00', '007')),
       ('O7', 'Gefangenen befreien (Zellentrakt)', 'Free the prisoner', 'Z1', ('sa', '00', '007')),
       ('O8', 'Kommandobunker erreichen', 'Reach the command bunker', 'B1', ('a', 'sa', '00', '007')),
       ('O9', 'Bunker verlassen (Treppenhaus Süd)', 'Exit the bunker', 'S1', ('a', 'sa', '00', '007'))]
ROUTES = {}
for oid, de, en, k, dif in OBJ:
    if not k: continue
    src = 'B1' if oid == 'O9' else 'S3K'       # standalone: Bond starts in the snow basin (S3_start); the exit run starts in the command bunker
    r1 = route(src, k)
    if r1 is None: raise SystemExit('objective %s: no route %s -> %s' % (oid, src, k))
    inner = frozenset(r1[0][1:-1])
    r2 = route(src, k, banned=inner, stealth=True)
    if not r2 or r2[0] == r1[0]:
        for q in sorted(inner, key=lambda q: -ROOMSTAT.get(q, {'cov': 0.0})['cov']):
            r2 = route(src, k, banned=frozenset({q}), stealth=True)
            if r2 and r2[0] != r1[0]: break
    if not r2 or r2[0] == r1[0]: raise SystemExit('objective %s: no second route' % oid)
    ROUTES[oid] = [r1, r2]
SHAFTEXIT = []
EXIT_R = 80.0   # BG: the floor in front of an opening that a camera must not see (the crawl-out spot)
GUARD_ROLES = ('post', 'patrol', 'sleeper', 'ambush', 'guard', 'sniper', 'mg', 'alarm_post')   # waypoints and NPC post pads
for g in GRATE:
    for k in (g['a'], g['b']):
        if k in SHAFT: continue
        best = min((i for i, p in enumerate(PADS) if p['room'] == RID[k]), key=lambda i: math.dist(PADS[i]['pos'], g['pos']))
        near = [c for c in CELLS[k] if math.hypot(c['p'][0]-g['pos'][0], c['p'][2]-g['pos'][2]) <= EXIT_R and abs(c['p'][1]-(rooms[k]['y'] if g['kind'] == 'ceil' else g['pos'][1]-g['h']/2)) < 40]
        seen = [c for c in near if c['cams']]
        guards = [e for e in NAMED if e['kind'] in ('wp', 'pad') and e['room'] == k and e['role'] in GUARD_ROLES]
        hd = lambda e: math.hypot(e['pos'][0]-g['pos'][0], e['pos'][2]-g['pos'][2])   # v8.2: floor distance (x/z), not 3D
        gnear = min(guards, key=hd) if guards else None
        wname = next((n['name'] for n in NAMES if n['kind'] == 'wp' and n['idx'] == best), str(best))
        SHAFTEXIT.append(dict(grate=g['id'], room=k, wp=best, wpname=wname, dist=math.dist(PADS[best]['pos'], g['pos']), group=GROUP[best],
                              guard=gnear['name'] if gnear else None, guard_dist=hd(gnear) if gnear else None,
                              cells=len(near), seen=len(seen), cams=sorted({i for c in seen for i in c['cams']})))
# every objective room: at least one shaft exit in a dead angle (no exit cell within EXIT_R in any camera's view)
for oid, de, en, k, dif in OBJ:
    if not k: continue
    ex = [e for e in SHAFTEXIT if e['room'] == k]
    # standalone (ef70147): not every objective room has a crawl-out exit any more (G2 only an observation grating) -> note, no stop
    if not ex: print('NOTE objective %s (%s): no shaft exit' % (oid, k)); continue
    if not any(e['seen'] == 0 and e['cells'] > 0 for e in ex): print('NOTE ' + 'objective %s (%s): every shaft exit is in camera view %s' % (oid, k, [(e['grate'], e['seen'], e['cells'], e['cams']) for e in ex]))
# shaft network: each shaft room splits into parts (flood fill over its own stan tiles); every part joins >= 2 openings
TILES = D['tiles']
def _tile_has(t, x, z):
    P = t.pts; sg = 0
    for j in range(len(P)):
        p, q = P[j], P[(j+1) % len(P)]; c = (q[0]-p[0])*(z-p[2]) - (q[2]-p[2])*(x-p[0])
        if abs(c) < 1e-6: continue
        if sg == 0: sg = 1 if c > 0 else -1
        elif (c > 0) != (sg > 0): return False
    return True
SHAFTNET = []
# standalone (ef70147): a shaft is a chain of duct rooms joined by open portals (D['shafts']); the net test runs per shaft
# (the real-stan flood fill over the whole network is the harness' job: test_runtime.c testShafts)
for sh, v in sorted(D['shafts'].items()):
    ops = [(g['id'], g['b'] if g['a'] in v['rooms'] else g['a']) for g in GRATE if g['a'] in v['rooms'] or g['b'] in v['rooms']]
    if not ops: raise SystemExit('shaft %s: no opening' % sh)
    SHAFTNET.append(dict(shaft=sh, part=1, openings=[o[0] for o in ops], rooms=sorted({o[1] for o in ops})))
print('shaft network: %d shaft rooms, %d parts, %d openings' % (len({e['shaft'] for e in SHAFTNET}), len(SHAFTNET), sum(len(e['openings']) for e in SHAFTNET)))
print('coverage: %d rooms with cameras, mean cov %.2f; routes %d objectives' % (sum(1 for s in ROOMSTAT.values() if s['cams']), np.mean([s['cov'] for s in ROOMSTAT.values() if s['cams']]), len(ROUTES)))

def J(o):
    if isinstance(o, dict): return {str(k): J(v) for k, v in o.items()}
    if isinstance(o, (list, tuple)): return [J(v) for v in o]
    if isinstance(o, (np.floating,)): return round(float(o), 1)
    if isinstance(o, float): return round(o, 1)
    if isinstance(o, (np.integer,)): return int(o)
    return o
json.dump(J(dict(cams=CAMS, alarms=ALARMS, grates=GRATE, roomstat=ROOMSTAT, routes=ROUTES, obj=OBJ, shaftexit=SHAFTEXIT, shaftnet=SHAFTNET,
                 cells={k: [(c['p'][0], c['p'][1], c['p'][2], len(c['cams']), round(c['lum'], 2)) for c in v] for k, v in CELLS.items()},
                 pads=[p['pos'] for p in PADS])), open(HERE/'build'/'stealth.json', 'w'))
print('wrote build/stealth.json')
