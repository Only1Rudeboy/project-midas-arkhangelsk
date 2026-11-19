"""Bunker 3 offline bug review (no game): geometry / stan / pads / bolts / light / shafts / names.
Reads build/bunker3.pkl, build/setup.json, docs/*.json and the game source (laser range) live.
Every section prints its numbers; findings go to build/audit.json; exit 1 on any finding (FAIL)."""
import json, pickle, sys, math, re, collections
import numpy as np
from pathlib import Path
import shapely
from shapely.geometry import Polygon, Point, box as sbox
from shapely.ops import unary_union
HERE = Path(__file__).parent
SRC = HERE.parents[2]
D = pickle.load(open(HERE/'build'/'bunker3.pkl', 'rb'))
S = json.load(open(HERE/'build'/'setup.json'))
NAMES = json.load(open(HERE/'docs'/'bunker3_names.json'))
META = json.load(open(HERE/'docs'/'b3_meta.json'))
import kit as K
import layout as LY
rooms, infos, tiles, portals = D['rooms'], D['infos'], D['tiles'], D['portals']
RID = {k: r['id'] for k, r in rooms.items()}; KEY = {v: k for k, v in RID.items()}
FAIL = []; WARN = []; REP = collections.OrderedDict()
def fail(sec, msg): FAIL.append('[%s] %s' % (sec, msg))
def warn(sec, msg): WARN.append('[%s] %s' % (sec, msg))
ONLY = set(sys.argv[1:])
def want(s): return not ONLY or s in ONLY

# ------------------------------------------------------------------ mesh arrays
TRI = {}
for k, inf in infos.items():
    P = np.array([[v[:3] for v in t['v']] for t in inf['mesh'].t], float)
    C = np.array([[v[5:8] for v in t['v']] for t in inf['mesh'].t], float)
    F = np.array([t['n'] for t in inf['mesh'].t], float)
    N = np.cross(P[:, 1]-P[:, 0], P[:, 2]-P[:, 0]); L = np.linalg.norm(N, axis=1); ok = L > 1e-9
    N[ok] /= L[ok, None]
    sg = np.sign(np.einsum('ij,ij->i', N, F)); sg[sg == 0] = 1; N *= sg[:, None]   # geometric normal on the front side
    T = np.array([K.tex_of(t['st']) for t in inf['mesh'].t])
    TRI[k] = dict(P=P[ok], C=C[ok], N=N[ok], T=T[ok], part=[t['part'] for i, t in enumerate(inf['mesh'].t) if ok[i]])
PORT = collections.defaultdict(list)
for i, p in enumerate(portals):
    Q = np.array(p['pts'], float)
    PORT[p['a']].append((i, Q)); PORT[p['b']].append((i, Q))

def ray_tris(O, Dd, P, eps=1e-7):
    """O (R,3), Dd (R,3) vs tris P (T,3,3): t (R,T) (inf = miss)."""
    if len(P) == 0: return np.full((len(O), 0), np.inf)
    e1 = P[:, 1]-P[:, 0]; e2 = P[:, 2]-P[:, 0]
    pv = np.cross(Dd[:, None, :], e2[None]); det = np.einsum('rtk,tk->rt', pv, e1)
    inv = np.where(np.abs(det) > eps, 1/np.where(np.abs(det) > eps, det, 1), 0)
    tv = O[:, None, :] - P[None, :, 0]
    u = np.einsum('rtk,rtk->rt', tv, pv)*inv
    qv = np.cross(tv, e1[None]); v = np.einsum('rk,rtk->rt', Dd, qv)*inv
    t = np.einsum('tk,rtk->rt', e2, qv)*inv
    ok = (np.abs(det) > eps) & (u >= -1e-6) & (v >= -1e-6) & (u+v <= 1+1e-6) & (t > 1e-4)
    return np.where(ok, t, np.inf)
def quad_tris(Q): return np.array([[Q[0], Q[1], Q[2]], [Q[0], Q[2], Q[3]]])
def sphere(n):
    i = np.arange(n)+0.5; ph = np.arccos(1-2*i/n); th = np.pi*(1+5**0.5)*i
    return np.stack([np.cos(th)*np.sin(ph), np.cos(ph), np.sin(th)*np.sin(ph)], 1)

# ------------------------------------------------------------------ tile helpers
TP = [np.array(t.pts, float) for t in tiles]
TPOLY = [Polygon([(p[0], p[2]) for p in t.pts]) for t in tiles]
def tile_plane(i):
    Q = TP[i]; best = None
    for j in range(1, len(Q)-1):
        nn = np.cross(Q[j]-Q[0], Q[j+1]-Q[0])
        if best is None or abs(nn[1]) > abs(best[1]): best = nn
    return Q[0], best
def tile_y(i, x, z):
    a, n = tile_plane(i)
    return a[1] - (n[0]*(x-a[0]) + n[2]*(z-a[2]))/n[1] if abs(n[1]) > 1e-9 else a[1]
def inside_tile(i, x, z, eps=1e-6):
    P = tiles[i].pts; n = len(P)
    return all((P[(j+1) % n][0]-P[j][0])*(z-P[j][2]) - (P[(j+1) % n][2]-P[j][2])*(x-P[j][0]) <= eps for j in range(n))
TB = collections.defaultdict(list)
for i, t in enumerate(tiles):
    x0, z0, x1, z1 = TPOLY[i].bounds
    for a in range(int(x0//100), int(x1//100)+1):
        for b in range(int(z0//100), int(z1//100)+1): TB[(a, b)].append(i)
def tiles_at(x, z, room=None, y=None, dy=40):
    out = []
    for i in TB[(int(x//100), int(z//100))]:
        if room and tiles[i].room != room: continue
        if inside_tile(i, x, z):
            if y is None or abs(tile_y(i, x, z) - y) < dy: out.append(i)
    return out
ADJ = collections.defaultdict(set)
for i, t in enumerate(tiles):
    for l in t.links:
        if isinstance(l, int): ADJ[i].add(l)
s0 = tiles_at(-1900, 1035, 'S3K')[0]
REACH = {s0}; st = [s0]
while st:
    u = st.pop()
    for v in ADJ[u]:
        if v not in REACH: REACH.add(v); st.append(v)

# ================================================================== 1 portals / leaks
if want('portals'):
    sec = 'portals'
    # 1a every door/passage/grate has exactly one portal, both rooms exist, quad on the boundary of both rooms
    keyset = collections.Counter(tuple(sorted((p['a'], p['b']))) for p in portals)
    for p in portals:
        if p['a'] not in rooms or p['b'] not in rooms: fail(sec, 'portal %s-%s: room missing' % (p['a'], p['b']))
        Q = np.array(p['pts'])
        n = np.cross(Q[1]-Q[0], Q[2]-Q[0]); A = np.linalg.norm(n)/1
        if A < 1: fail(sec, 'portal %s-%s degenerate' % (p['a'], p['b']))
        if np.abs(np.dot(Q - Q[0], n/np.linalg.norm(n))).max() > 0.01: fail(sec, 'portal %s-%s not planar' % (p['a'], p['b']))
    # 1b overlapping portal quads (same plane, area overlap)
    nov = 0
    for i in range(len(portals)):
        for j in range(i+1, len(portals)):
            A, B = np.array(portals[i]['pts']), np.array(portals[j]['pts'])
            na = np.cross(A[1]-A[0], A[2]-A[0]); nb = np.cross(B[1]-B[0], B[2]-B[0])
            na /= np.linalg.norm(na); nb /= np.linalg.norm(nb)
            if abs(abs(np.dot(na, nb)) - 1) > 1e-6 or abs(np.dot(B[0]-A[0], na)) > 0.5: continue
            ax = int(np.argmax(np.abs(na))); keep = [c for c in range(3) if c != ax]
            pa = Polygon(A[:, keep]); pb = Polygon(B[:, keep])
            if pa.intersection(pb).area > 1.0: fail(sec, 'portals %d (%s-%s) and %d (%s-%s) overlap %.0f' % (i, portals[i]['a'], portals[i]['b'], j, portals[j]['a'], portals[j]['b'], pa.intersection(pb).area)); nov += 1
    # 1c leak test: rays from inside every room must hit its own front faces or one of its portals first
    DIRS = sphere(96)
    leaks = collections.Counter(); back = collections.Counter(); detail = collections.Counter(); rotor_edge = collections.Counter(); nray = 0; examples = {}
    for k in rooms:
        r = rooms[k]; tr = TRI[k]['P']; nr = TRI[k]['N']
        pq = [quad_tris(Q) for _, Q in PORT[k]]
        PQ = np.concatenate(pq) if pq else np.zeros((0, 3, 3))
        ts = [i for i, t in enumerate(tiles) if t.room == k and t.tag not in ('drop',)]
        rnd = np.random.RandomState(RID[k])
        if len(ts) > 30: ts = list(rnd.choice(ts, 30, replace=False))
        O = []
        RP = unary_union([sbox(q[0], q[2], q[1], q[3]) for q in r['rects']]).buffer(-3, join_style=2)
        for i in ts:
            c = TPOLY[i].intersection(RP)
            if c.is_empty or c.area < 4: continue
            c = c.representative_point(); y = tile_y(i, c.x, c.y)
            hh = 29.0 if r.get('shaft') and r['kind'] != 'tower' else min(80.0, float(r['h'])*0.45)
            O.append((c.x, y + hh, c.y))
        if not O: continue
        O = np.array(O); R = np.repeat(O, len(DIRS), 0); Dd = np.tile(DIRS, (len(O), 1))
        th = ray_tris(R, Dd, tr); tp = ray_tris(R, Dd, PQ)
        front = (Dd @ nr.T) < 0                                    # (R, T): the face looks at the ray origin
        tf = np.where(front, th, np.inf); tb = np.where(~front, th, np.inf)
        mf = tf.min(1) if tf.shape[1] else np.full(len(R), np.inf)
        mb = tb.min(1) if tb.shape[1] else np.full(len(R), np.inf); ib = tb.argmin(1) if tb.shape[1] else None
        mp = tp.min(1) if tp.shape[1] else np.full(len(R), np.inf)
        nray += len(R)
        shell = {int(r['wall']), int(r['floor']), int(r['ceil'] or 0)}
        for q in range(len(R)):
            first = min(mf[q], mp[q])
            if not np.isfinite(first):
                if r.get('outdoor') and Dd[q][1] > 0: continue   # open sky over the basin
                leaks[k] += 1; examples.setdefault(k, ('miss', R[q].round(0).tolist(), Dd[q].round(2).tolist())); continue
            if mb[q] < first - 0.05:                              # a culled back face in front of what is drawn
                tx = int(TRI[k]['T'][ib[q]])
                if TRI[k]['part'][ib[q]].startswith('rotor:'): rotor_edge[k] += 1; continue   # 1.6-thick moving blade edge
                (back if tx in shell else detail)[(k, tx)] += 1
                examples.setdefault((k, tx), (R[q].round(0).tolist(), Dd[q].round(2).tolist(), tr[ib[q]].round(0).tolist()))
    for k in leaks: fail(sec, 'room %s: %d of its rays leave the room without a wall or portal, e.g. %s' % (k, leaks[k], examples[k]))
    for kt in back: fail(sec, 'room %s: %d rays see its own shell (tex %d) from behind, e.g. %s' % (kt[0], back[kt], kt[1], examples[kt]))
    for kt in detail: fail(sec, 'room %s: %d rays look into an open detail (tex %d, back face culled), e.g. %s' % (kt[0], detail[kt], kt[1], examples[kt]))
    REP['portals'] = dict(portals=len(portals), kinds=dict(collections.Counter(p['kind'] for p in portals)), overlaps=nov, rays=nray,
                          leak_rooms=len(leaks), shell_backface=len(back), open_details=len(detail), rotor_blade_edge_rays=sum(rotor_edge.values()))

# ================================================================== 2 stan
if want('stan'):
    sec = 'stan'
    # 2a tile height vs the drawn floor under it (rays down from 30 above the tile at its corners pulled in and centre)
    bad_h = []; no_floor = []; nsamp = 0
    for k in rooms:
        r = rooms[k]; tr = TRI[k]['P']; up = TRI[k]['N'][:, 1] > 0.3
        # the plinth slopes are wall texture (stan runs to the plinth foot), snow drifts (1264 indoors) are soft
        up &= TRI[k]['T'] != int(r['wall'])
        if r['kind'] != 'kessel': up &= TRI[k]['T'] != 1264
        F = tr[up]
        ids = [i for i, t in enumerate(tiles) if t.room == k]
        for i in ids:
            t = tiles[i]
            if t.tag in ('drop',): continue
            c = np.array(TPOLY[i].centroid.coords[0]); pts = [c] + [c + (np.array([p[0], p[2]]) - c)*0.8 for p in t.pts]
            for (x, z) in pts:
                y = tile_y(i, x, z); nsamp += 1
                O = np.array([[x, y + 30, z]]); d = np.array([[0, -1.0, 0]])
                th = ray_tris(O, d, F)[0] if len(F) else np.array([np.inf])
                hit = th.min()
                if not np.isfinite(hit):
                    no_floor.append((k, i, t.tag, round(x), round(y), round(z))); continue
                yf = y + 30 - hit
                tol = 1.5 if r['kind'] != 'ustair' or t.tag == 'landing' else 30.0   # stair ramps run over the step nosings
                if abs(yf - y) > tol: bad_h.append((k, i, t.tag, round(x), round(y), round(z), round(yf, 1)))
    # the shaft stan reaches SHAFT_PAD past the duct walls, the S3K snow tiles stop 15 short of the rock: no floor hit there is expected
    def _expected_nofloor(e):
        k, i, tag, x, y, z = e; r = rooms[k]
        if r.get('shaft'):
            return not any(q[0] + 2 < x < q[1] - 2 and q[2] + 2 < z < q[3] - 2 for q in r['rects'])
        return False
    nf = [e for e in no_floor if not _expected_nofloor(e)]
    for e in nf[:20]: fail(sec, 'tile over no drawn floor %s' % (e,))
    if len(nf) > 20: fail(sec, '... %d more tiles over no floor' % (len(nf) - 20))
    for e in bad_h[:20]: fail(sec, 'tile height off the drawn floor %s' % (e,))
    # 2b link continuity: both tiles agree on the height along the shared edge
    nlink = 0; steps = []
    for i, t in enumerate(tiles):
        n = len(t.pts)
        for e, l in enumerate(t.links):
            if not isinstance(l, int) or l < i: continue
            nlink += 1
            for p in (t.pts[e], t.pts[(e+1) % n]):
                ya = p[1]; yb = tile_y(l, p[0], p[2])
                if abs(ya - yb) > 1.01: steps.append((t.room, tiles[l].room, i, l, p, round(yb, 1)))
    for s_ in steps[:20]: fail(sec, 'height step across a link %s' % (s_,))
    # 2c holes: walkable floor (room outline minus 16 wall clearance, minus fixtures) without stan
    holes = []
    for k in rooms:
        r = rooms[k]
        if r['kind'] in ('kessel', 'ustair', 'maze') or r.get('shaft'): continue
        U = unary_union([TPOLY[i] for i, t in enumerate(tiles) if t.room == k]).buffer(0.5)
        A = unary_union([sbox(q[0], q[2], q[1], q[3]) for q in r['rects']]).buffer(-17, join_style=2)
        B = unary_union([sbox(b[0]-17, b[2]-17, b[1]+17, b[3]+17) for b in infos[k]['blk']]) if infos[k]['blk'] else None
        if B is not None: A = A.difference(B)
        miss = A.difference(U)
        for g in (list(miss.geoms) if hasattr(miss, 'geoms') else [miss]):
            if not g.is_empty and g.area > 25 and min(g.bounds[2]-g.bounds[0], g.bounds[3]-g.bounds[1]) > 3:
                holes.append((k, round(g.area), [round(v) for v in g.bounds]))
    for h_ in holes[:30]: fail(sec, 'stan hole (walkable floor without tile) %s' % (h_,))
    # 2d crouch flag: only crawl rooms, all of them (header)
    import re as _re
    H = (SRC/'port'/'src'/'port_bunker3_geo.h').read_text()
    rows = _re.findall(r'^  \{(\d+),(\d+),(\d+),\{\d+,\d+,\d+\},\{(\d+),0\}', H.split('kB3Tiles[B3_NTILES] = {')[1].split('};')[0], _re.M)
    crawl = {r['id'] for r in rooms.values() if r.get('shaft') and r.get('crouch', True)}
    badc = [i for i, row in enumerate(rows) if (int(row[0]) in crawl) != (row[3] == '1')]
    if badc: fail(sec, '%d tiles with a wrong crouch flag' % len(badc))
    # 2e transitions: every entry grating joins the two sides in the stan graph (link across the grating);
    #    the S3K tower grating via its drop tile; observation gratings (no drop) have no link
    trans = {}
    for g in D['grates']:
        a, b = g['a'], g['b']; ia = {i for i, t in enumerate(tiles) if t.room == a}; ib = {i for i, t in enumerate(tiles) if t.room == b}
        lk = sum(1 for i in ia for l in ADJ[i] if l in ib)
        entry = g['kind'] == 'wall' and not g.get('obs') or g['kind'] == 'ceil' and g.get('drop')
        trans[g['name']] = lk
        if entry and lk == 0: fail(sec, 'grating %s: no stan link between %s and %s' % (g['name'], a, b))
        if not entry and lk: fail(sec, 'observation grating %s is walkable (%d links)' % (g['name'], lk))
    REP['stan'] = dict(tiles=len(tiles), samples=nsamp, height_off=len(bad_h), over_no_floor=len(nf), links=nlink, link_steps=len(steps),
                       holes=len(holes), crouch_tiles=sum(1 for row in rows if row[3] == '1'), crouch_wrong=len(badc), grate_links=trans,
                       reachable_from_start=len(REACH))
    if len(REACH) != len(tiles): fail(sec, '%d tiles not reachable from S3_start' % (len(tiles) - len(REACH)))

# ================================================================== 3 pads / waynet
NM = NAMES['names']
SPADS = S['pads']; NB = S['nb']
# ---- v8.2: exit gratings vs guards: floor distance (x/z, not 3D) >= 150 BG from every post / guard / MG pad of the room below
# (NPC bot); M7 / A1 target 165 (Main). A1 reaches 152 at most while the A1 guard pads stay where the NPC bot put them -> WARN
EXIT_MIN, EXIT_165 = 150.0, {'M7_grate_exit': 'fail', 'A1_grate_exit': 'warn'}
RUNTIME_MOVES = {'A1_grate_exit': {'A1_guard1': (281.0, -420.0, 555.0), 'A1_mg2': (570.0, -420.0, 640.0)}}
# NPC 12.11. variant B: no exemption any more (M7_post1 obeys the alarm-guard exit rule); own pin check below
EXIT_EXEMPT = set()
_gp = [n for n in S['named'] if n['role'] in ('post', 'guard', 'mg') or '_post' in n['name'] or '_guard' in n['name']]
_gp = [n for n in _gp if n['name'] not in EXIT_EXEMPT]
_ex = 0
for g in D['grates']:
    if g['kind'] != 'ceil' or g.get('obs') or 'usstieg' not in g.get('role_de', ''): continue
    _ex += 1; gx, _, gz = g['pos']
    near = sorted((math.hypot(n['pos'][0]-gx, n['pos'][2]-gz), n['name']) for n in _gp if n['room'] == g['a'])
    if not near: continue
    if near[0][0] < EXIT_MIN: fail('grates', 'exit %s is %.0f BG (floor) from %s (< %.0f)' % (g['name'], near[0][0], near[0][1], EXIT_MIN))
    elif g['name'] in EXIT_165 and near[0][0] < 165.0:
        _rt = ''
        if g['name'] in RUNTIME_MOVES:   # NPC v8.3.2 32728fb: kB3V8PadMoves moves these pads at runtime (only if they sit at the designer spot)
            _rn = sorted((math.hypot((RUNTIME_MOVES[g['name']].get(n['name']) or n['pos'])[0]-gx, (RUNTIME_MOVES[g['name']].get(n['name']) or n['pos'])[2]-gz), n['name'])
                         for n in _gp if n['room'] == g['a'])
            _rt = '; solved at runtime by kB3V8PadMoves (NPC v8.3.2): %s -> nearest %s %.1f BG' % (
                  ', '.join('%s (%.0f, %.0f)' % (k_, v_[0], v_[2]) for k_, v_ in RUNTIME_MOVES[g['name']].items()), _rn[0][1], _rn[0][0])
        (fail if EXIT_165[g['name']] == 'fail' else warn)('grates', 'exit %s is %.0f BG (floor) from %s (target 165)%s' % (g['name'], near[0][0], near[0][1], _rt))
if _ex < 8: fail('grates', 'only %d exit gratings found for the guard distance check' % _ex)
# ---- v8.2: wall gratings: the bolts lie on Bond's side and Bond's room is a or b (Main's port_bunker3.c takes the bolt / leaf side
# from bondRoom, ca5b207: L1_grate_obs has a = room, b = duct like every other grating since 69a3545)
_SG = {g['id']: g for g in S['grates']}
for b_ in S['bolts']:
    g = _SG[b_['grate']]
    if g['kind'] != 'wall': continue
    if g['bond'] not in (g['a'], g['b']): fail('grates', '%s: Bond side %s is neither room' % (g['id'], g['bond']))
    bx, _, bz = b_['pos']
    if b_['room'] != g['bond']: fail('grates', '%s: bolt room %s != Bond side %s' % (b_['name'], b_['room'], g['bond']))
    inb = (Polygon(LY.KESSEL).contains(Point(bx, bz)) if g['bond'] == 'S3K' else
           any(q[0] < bx < q[1] and q[2] < bz < q[3] for q in rooms[g['bond']]['rects']))
    if not inb: fail('grates', '%s lies on the far side of %s (away from Bond in %s)' % (b_['name'], g['id'], g['bond']))
# ---- v8.2: pinned positions (Animation Bot fits: anims 54, 56, 60-64; Main check_rope.py): name, position and look exact
PINNED = {'B1_maptable': ([581.5, -1260.0, 552.3], [-0.5, 0.0, 0.87]), 'G9_workbench': ([-837.5, -840.0, 1726.0], [0.0, 0.0, 1.0]),
          'W1_locker': ([-1559.8, 93.0, 831.8], [1.0, 0.0, 0.0]), 'W2_coldcorner': ([-1903.5, 93.0, 844.5], [1.0, 0.0, 0.0]),
          'K1_front': ([-1580.0, -420.0, 340.0], [-0.32, 0.0, 0.95]), 'S3_smoker': ([-1790.0, 340.0, 740.0], [0.34, 0.0, -0.94]),
          'S3_rope_top': ([-1900.0, 692.0, 1131.0], [0.0, 0.0, 1.0]), 'S3_rope_foot': ([-1900.0, 340.0, 1055.0], [0.0, 0.0, 1.0]),
          'S3_start': ([-1900.0, 340.0, 1035.0], [0.0, 0.0, -1.0])}
_NJ = {n['name']: n for n in json.load(open(HERE/'docs'/'bunker3_names.json'))['names']}
for nm, (pp, lk) in PINNED.items():
    n = _NJ.get(nm)
    if not n: fail('pinned', '%s missing in names.json' % nm); continue
    if math.dist(n['pos_bg'], pp) > 0.06: fail('pinned', '%s moved: %s (pinned %s)' % (nm, n['pos_bg'], pp))
    sn = next((e for e in S['named'] if e['name'] == nm), None)
    if sn is None or math.dist([round(v, 2) for v in sn['look']], lk) > 0.011: fail('pinned', '%s look %s (pinned %s)' % (nm, sn and sn['look'], lk))
# ---- v8.3.3 (NPC bot): M7_post1 looks at door T39 (<= 25 deg), M7_grate_exit >= 120 deg off his look (outside the +-110 deg guard sight), T39 <= 60 deg, 165..200 BG (x/z) away, >= 40 BG of floor ahead
_mp = next((e for e in S['named'] if e['name'] == 'M7_post1'), None)
_mg = next((g for g in D['grates'] if g['name'] == 'M7_grate_exit'), None)
_md = next((f for f in json.load(open(HERE/'docs'/'tueren.json'))['frames'] if f['id'] == 'T39'), None)
if not (_mp and _mg and _md): fail('pinned', 'M7_post1 / M7_grate_exit / T39 missing')
else:
    def _ang(v, w): return math.degrees(math.acos(max(-1.0, min(1.0, (v[0]*w[0] + v[1]*w[1]) / (math.hypot(*v)*math.hypot(*w))))))
    _lk = (_mp['look'][0], _mp['look'][2]); _p = (_mp['pos'][0], _mp['pos'][2])
    _ad = _ang(_lk, (_md['center_bg'][0] - _p[0], _md['center_bg'][2] - _p[1])); _ag = _ang(_lk, (_mg['pos'][0] - _p[0], _mg['pos'][2] - _p[1]))
    _dg = math.hypot(_mg['pos'][0] - _p[0], _mg['pos'][2] - _p[1])
    if _ad > 60.0: fail('pinned', 'M7_post1: door T39 %.1f deg off his look (max 60)' % _ad)
    _ty = unary_union([TPOLY[i] for i, t in enumerate(tiles) if t.room == 'M7']); _free = 0.0
    while _free < 200 and _ty.buffer(0.5).contains(Point(_p[0] + _lk[0]/math.hypot(*_lk)*(_free + 2), _p[1] + _lk[1]/math.hypot(*_lk)*(_free + 2))): _free += 2
    if _free < 40: fail('pinned', 'M7_post1 looks into a wall %.0f BG ahead (min 40)' % _free)
    if _ag < 120.0: fail('pinned', 'M7_post1: M7_grate_exit only %.1f deg off his look (min 120)' % _ag)
    if not 165.0 <= _dg <= 200.0: fail('pinned', 'M7_post1: %.1f BG from M7_grate_exit (want 165..200)' % _dg)
    if _mp.get('pad') != 184: fail('pinned', 'M7_post1 is wp %s, not 184' % _mp.get('pad'))
    print('M7_post1 %s look %s: T39 %.2f deg, grate %.2f deg / %.1f BG, floor ahead %.0f BG' % (_mp['pos'], _mp['look'], _ad, _ag, _dg, _free))
# ---- v8.3: lighter give/take (anims 67/68): taker = giver + (-6.47, 0, 33.44) in the giver frame, look = -giver look, same room, index last
_gv = next((e for e in S['named'] if e['name'] == 'W1_talk1'), None); _tk = next((e for e in S['named'] if e['name'].endswith('_lightgive_taker')), None)
if not _gv or not _tk: fail('pinned', 'lighter give/take pads missing')
else:
    _f = _gv['look']; _w = (_gv['pos'][0] - 6.47*_f[2] + 33.44*_f[0], _gv['pos'][1], _gv['pos'][2] + 6.47*_f[0] + 33.44*_f[2])
    if math.dist(_tk['pos'], _w) > 0.06: fail('pinned', '%s at %s, want %s' % (_tk['name'], _tk['pos'], _w))
    if math.dist(_tk['look'], (-_f[0], 0.0, -_f[2])) > 0.011: fail('pinned', '%s look %s, want -giver look' % (_tk['name'], _tk['look']))
    if _tk['room'] != _gv['room']: warn('pinned', 'taker room %s != giver room %s' % (_tk['room'], _gv['room']))
    if _tk['xpad'] != max(e['xpad'] for e in S['named'] if e.get('xpad') is not None): fail('pinned', 'taker pad is not the last plain pad (indices would shift)')
# ---- v8.2: stable NPC stand names (alias rows) resolve to a waypoint at exactly their spot
_AJ = json.load(open(HERE/'docs'/'bunker3_names.json'))['aliases']
_st = [a_ for a_ in _AJ if re.match(r'^[A-Z][A-Za-z0-9]*_npc\d+$', a_['alias'])]
if len(_st) != 17: fail('names', '%d NPC stand aliases (want 17)' % len(_st))
for a_ in _st:
    if a_['kind'] != 'wp' or SPADS[a_['idx']]['role'] != 'path': fail('names', 'NPC stand %s -> %s is not a path waypoint' % (a_['alias'], a_['name']))
def _comp():
    seen = {}; comps = []
    for i in range(len(SPADS)):
        if i in seen: continue
        c = len(comps); comps.append([]); st = [i]; seen[i] = c
        while st:
            u = st.pop(); comps[c].append(u)
            for v in NB[u]:
                if v not in seen: seen[v] = c; st.append(v)
    return seen, comps
if want('pads'):
    sec = 'pads'
    seen, comps = _comp()
    s3k = RID['S3K']
    main = max(range(len(comps)), key=lambda c: len(comps[c]))
    for c, members in enumerate(comps):
        if c == main: continue
        rr = {SPADS[i]['room'] for i in members}
        # islands allowed: S3K (snow basin, tower grating locked) and A5 (secret archive, NPC review 12.11.: not linked through the
        # hidden wall, guards would open it); each island must stay inside its one room
        if rr not in ({s3k}, {RID['A5']}): fail(sec, 'waypoint island outside the bunker graph: rooms %s, %d pads' % (sorted(KEY[x] for x in rr), len(members)))
    if not any(SPADS[i]['room'] == s3k for i in range(len(SPADS))): fail(sec, 'S3K has no waypoint (guards there cannot path)')
    for i, p in enumerate(SPADS):
        if not NB[i]: fail(sec, 'waypoint %d (%s) has no neighbour' % (i, KEY[p['room']]))
        if len(NB[i]) != len(set(NB[i])) or i in NB[i]: fail(sec, 'waypoint %d neighbour list broken %s' % (i, NB[i]))
        for j in NB[i]:
            if i not in NB[j]: fail(sec, 'waypoint link %d->%d one-way' % (i, j))
    AIR = {'intro_cam'}
    n_ok = 0; offs = []
    wp_by_room = collections.defaultdict(list)
    for i, p in enumerate(SPADS): wp_by_room[KEY[p['room']]].append(i)
    for e in NM:
        if e['kind'] not in ('wp', 'pad'): continue
        if e['role'] in AIR or e['name'] == 'S3_rope_top': continue
        x, y, z = e['pos_bg']; k = e['room']
        ts = tiles_at(x, z, k, y)
        if not ts:
            other = [tiles[i].room for i in tiles_at(x, z, None, y)]
            fail(sec, '%s (%s, %s) is not on a %s stan tile%s' % (e['name'], e['kind'], e['role'], k, (' (on %s)' % other) if other else '')); continue
        if not any(t in REACH for t in ts): fail(sec, '%s: tile not reachable from S3_start' % e['name'])
        if e['kind'] == 'wp':
            if SPADS[e['idx']]['room'] != RID[k] or math.dist(SPADS[e['idx']]['pos'], e['pos_bg']) > 0.6:
                fail(sec, '%s: names entry differs from setup waypoint %d' % (e['name'], e['idx']))
        else:   # plain pad: a waypoint of its room (or the next room) is within a straight walk
            cand = wp_by_room.get(k, [])
            if not cand and not rooms[k].get('shaft'):
                hid = all(d['kind'] == 'hidden' or d.get('grate') for d in D['doors'] if k in (d['a'], d['b']))
                (warn if hid else fail)(sec, '%s: room %s has no waypoint%s' % (e['name'], k, ' (only behind a hidden wall / grating: by design)' if hid else '')); continue
            if cand:
                dmin = min(math.dist((SPADS[i]['pos'][0], SPADS[i]['pos'][2]), (x, z)) for i in cand)
                if dmin > 400: offs.append((e['name'], round(dmin)))
        n_ok += 1
    for o in offs: warn(sec, 'pad %s is %d BG from the nearest waypoint of its room' % o)
    REP['pads'] = dict(waypoints=len(SPADS), components=len(comps), s3k_waypoints=sum(1 for p in SPADS if p['room'] == s3k),
                       named_checked=n_ok, far_from_waynet=len(offs))

# ================================================================== 4 bolts (watch laser)
GF = (SRC/'src'/'game'/'gunfire.c').read_text()
m_ = re.search(r'if \(item == ITEM_WATCHLASER\)\s*\{\s*if \((\w+) > ([\d.]+)f\)', GF)
LASER_WORLD = float(m_.group(2))
BV = (SRC/'src'/'game'/'bondview.c').read_text()
EYE_W = float(re.search(r'eyeheight = \(\(g_playerPerm->player_perspective_height \* ([\d.]+)f \* \(s32\)1\) - ([\d.]+)f\)', BV).group(1)) - \
        float(re.search(r'eyeheight = \(\(g_playerPerm->player_perspective_height \* ([\d.]+)f \* \(s32\)1\) - ([\d.]+)f\)', BV).group(2))
CROUCH_W = float(re.search(r'#define FULL_CROUCH_OFFSET (-?[\d.]+)f', BV).group(1))
WPB = META['scale_world_per_bg']
LASER = LASER_WORLD/WPB; EYE = EYE_W/WPB; EYE_C = (EYE_W + CROUCH_W)/WPB
if want('bolts'):
    sec = 'bolts'
    GR = {g['name']: g for g in D['grates']}; DOOR = {d.get('name'): d for d in D['doors'] if d.get('name')}
    best = {}; nb_ = 0
    for mg in META['grates']:
        g = GR[mg['name']]; bs = mg['bond_side']; bolts = mg['bolts']
        if len(bolts) != 4: fail(sec, '%s has %d bolts' % (g['name'], len(bolts)))
        if g['kind'] == 'wall':
            d = DOOR[g['name']]; ax = 0 if d['axis'] == 'x' else 2; al = 2 if ax == 0 else 0
            y0 = d['yfloor'].get(bs, d.get('y')) if 'yfloor' in d else d['y']; y0 = g['y']; hh = g['h']
        rect = g.get('rect')
        crouch = rooms[bs].get('shaft') and rooms[bs].get('crouch', True)
        eye_h = EYE_C if crouch else EYE
        # Bond's positions: reachable stan of the bond-side room on a 10 BG grid within laser range
        cand = []
        bx = np.mean([b['pos'] for b in bolts], 0)
        for i, t in enumerate(tiles):
            if t.room != bs or i not in REACH: continue
            x0_, z0_, x1_, z1_ = TPOLY[i].bounds
            if x1_ < bx[0] - LASER or x0_ > bx[0] + LASER or z1_ < bx[2] - LASER or z0_ > bx[2] + LASER: continue
            for x in np.arange(math.floor(x0_) + 2, x1_ - 1, 10.0):
                for z in np.arange(math.floor(z0_) + 2, z1_ - 1, 10.0):
                    if inside_tile(i, x, z): cand.append((x, tile_y(i, x, z) + eye_h, z))
        cand = np.array(cand) if cand else np.zeros((0, 3))
        for b in bolts:
            nb_ += 1; p = np.array(b['pos'], float)
            # inside the grating face
            if g['kind'] == 'wall':
                ok = abs(p[ax] - d['c']) <= 3.0 and d['lo'] + 1 <= p[al] <= d['hi'] - 1 and y0 <= p[1] <= y0 + hh
            else:
                ok = rect[0] + 1 <= p[0] <= rect[1] - 1 and rect[2] + 1 <= p[2] <= rect[3] - 1 and g['yc'] - 3 <= p[1] <= g['yf'] + 3
            if not ok: fail(sec, '%s outside its grating face %s' % (b['name'], p.round(1).tolist()))
            if not len(cand): fail(sec, '%s: no Bond position in %s within laser range' % (b['name'], bs)); continue
            dv = p[None, :] - cand; dist = np.linalg.norm(dv, axis=1)
            sel = np.nonzero(dist <= LASER - 2)[0]
            if not len(sel): fail(sec, '%s: nearest Bond eye %.0f BG > laser %.0f BG' % (b['name'], dist.min(), LASER)); continue
            dd = dv[sel]/dist[sel, None]
            pitch = np.degrees(np.arcsin(np.clip(dd[:, 1], -1, 1)))
            th = ray_tris(cand[sel], dd, TRI[bs]['P'])
            clear = (th.min(1) if th.shape[1] else np.full(len(sel), np.inf)) >= dist[sel] - 2.5
            good = clear & (np.abs(pitch) <= 70)
            if not good.any(): fail(sec, '%s: no line of sight from %s within %.0f BG' % (b['name'], bs, LASER)); continue
            j = sel[np.nonzero(good)[0][np.argmin(dist[sel][good])]]
            best[b['name']] = dict(eye=cand[j].round(1).tolist(), dist=round(float(dist[j]), 1), positions=int(good.sum()))
    REP['bolts'] = dict(bolts=nb_, laser_world=LASER_WORLD, laser_bg=round(LASER, 1), eye_stand_bg=round(EYE, 1), eye_crouch_bg=round(EYE_C, 1),
                        reachable=len(best), min_positions=min((v['positions'] for v in best.values()), default=0),
                        max_best_dist=max((v['dist'] for v in best.values()), default=0))
    json.dump(best, open(HERE/'build'/'audit_bolts.json', 'w'), indent=1)

# ================================================================== 5 light
def lum(c): return float(np.mean(c))
if want('light'):
    sec = 'light'
    jumps = []
    for p in portals:
        Q = np.array(p['pts']); cen = Q.mean(0); nrm = np.cross(Q[1]-Q[0], Q[2]-Q[0]); nrm /= np.linalg.norm(nrm)
        side = {}
        for k in (p['a'], p['b']):
            P = TRI[k]['P'].reshape(-1, 3); C = TRI[k]['C'].reshape(-1, 3)
            glow = np.repeat(np.array([t_ in (1383, 888) for t_ in TRI[k]['T']]), 3)
            dist = np.linalg.norm(P - cen, axis=1)
            m = (dist < 70) & ~glow & (np.abs((P - cen) @ nrm) < 45)
            if m.sum() >= 3: side[k] = float(C[m].mean())
        if len(side) == 2:
            a, b = side[p['a']], side[p['b']]; ratio = max(a, b)/max(1.0, min(a, b))
            lim = 2.0 if p['kind'] == 'open' else 3.0
            if p['kind'] in ('grate', 'grate_h'): lim = 6.0          # daylight / lit room vs dark duct is wanted
            if ratio > lim: jumps.append((p['a'], p['b'], p['kind'], round(a), round(b), round(ratio, 2)))
    for j in jumps: (warn if j[2] == 'door' else fail)(sec, 'hard light step at portal %s-%s (%s): %d vs %d (x%.2f)' % j)   # a door frame is a natural light edge: WARN
    # lamps: the floor right under a lamp is brighter than the room's floor median
    dark_lamps = []
    for L in META['lamps']:
        k = L['room']
        if k not in TRI: continue
        P = TRI[k]['P'].reshape(-1, 3); C = TRI[k]['C'].reshape(-1, 3); N = np.repeat(TRI[k]['N'], 3, 0)
        fl = (N[:, 1] > 0.9) & (np.abs(P[:, 1] - float(rooms[k]['y'])) < 0.6) if rooms[k]['kind'] not in ('ustair',) else N[:, 1] > 0.9   # the floor, not table / shelf tops
        if fl.sum() < 6: continue
        lp = np.array(L['pos']); dxz = np.hypot(P[:, 0]-lp[0], P[:, 2]-lp[2])
        under_f = np.zeros(len(P), bool)   # floor in a furniture shadow (table, bunk, console): darker by design
        for lo, hi in infos[k]['occ']:
            under_f |= (P[:, 0] > lo[0]-6) & (P[:, 0] < hi[0]+6) & (P[:, 2] > lo[2]-6) & (P[:, 2] < hi[2]+6) & (P[:, 1] <= lo[1] + 0.6)
        fl = fl & ~under_f
        if fl.sum() < 6: continue
        if not any(np.linalg.norm(np.array(l_[0]) - lp) < 15 and l_[3] == 'lamp' for l_ in infos[k]['lights']):
            fail(sec, 'lamp %s in %s has no light source at its fixture' % (L['id'], k)); continue
        near = fl & (dxz < 90) & (P[:, 1] < lp[1] - 20)
        if len({tuple(np.round(q, 1)) for q in P[near]}) < 3: continue   # floor too coarse here to judge (big quads)
        if C[near].mean() < np.median(C[fl].mean(1))*0.85: dark_lamps.append((L['id'], k, round(float(C[near].mean())), round(float(np.median(C[fl].mean(1))))))
    for d_ in dark_lamps: fail(sec, 'lamp %s in %s: floor under it (%d) darker than the room floor median (%d)' % d_)
    # under furniture: floor vertices under raised boxes (table tops, shelves, beds) darker than around them
    lit_under = []; nchk = 0
    for k in rooms:
        if k not in TRI: continue
        P = TRI[k]['P'].reshape(-1, 3); C = TRI[k]['C'].reshape(-1, 3).mean(1); N = np.repeat(TRI[k]['N'], 3, 0)
        y0 = float(rooms[k]['y']) if not isinstance(rooms[k]['y'], str) else float(rooms[k]['y'])
        fl = (N[:, 1] > 0.9) & (np.abs(P[:, 1] - y0) < 0.6)
        for lo, hi in infos[k]['occ']:
            if lo[1] < y0 + 20 or hi[1] - y0 > 160: continue
            under = fl & (P[:, 0] > lo[0]+4) & (P[:, 0] < hi[0]-4) & (P[:, 2] > lo[2]+4) & (P[:, 2] < hi[2]-4)
            ring = fl & (P[:, 0] > lo[0]-80) & (P[:, 0] < hi[0]+80) & (P[:, 2] > lo[2]-80) & (P[:, 2] < hi[2]+80) & ~((P[:, 0] > lo[0]-10) & (P[:, 0] < hi[0]+10) & (P[:, 2] > lo[2]-10) & (P[:, 2] < hi[2]+10))
            if under.sum() and ring.sum() >= 2:
                nchk += 1
                if C[under].mean() > C[ring].mean()*0.97: lit_under.append((k, [round(v) for v in lo], round(float(C[under].mean())), round(float(C[ring].mean()))))
    for u in lit_under[:20]: fail(sec, 'floor under furniture not darker in %s at %s: %d vs %d around' % u)
    REP['light'] = dict(portals_checked=len(portals), hard_steps=len(jumps), lamps=len(META['lamps']), dark_lamps=len(dark_lamps),
                        furniture_checked=nchk, furniture_lit_under=len(lit_under))

# ================================================================== 6 shaft section
if want('shafts'):
    sec = 'shafts'
    SHW, SHH = 43.0, 58.0
    legs = 0; chambers = []; meas = 0; badm = []
    for k, r in rooms.items():
        if not r.get('shaft') or r['kind'] == 'tower': continue
        if r['kind'] == 'ramp':
            if abs(r['h'] - (SHH + abs(r['ramp']['y1'] - r['ramp']['y0']))) > 0.01: fail(sec, 'ramp %s height %.1f' % (k, r['h']))
        elif abs(r['h'] - SHH) > 0.01: fail(sec, 'duct %s height %.1f != %.0f' % (k, r['h'], SHH))
        for q in r['rects']:
            w, dpt = q[1] - q[0], q[3] - q[2]
            if r['kind'] == 'ramp':   # a ramp piece may be shorter than wide: the cross-section is across its axis
                cw = dpt if r['ramp']['axis'] == 'x' else w
                if abs(cw - SHW) < 0.01: legs += 1
                else: fail(sec, 'ramp %s width %.1f != %.0f' % (k, cw, SHW))
                continue
            if abs(min(w, dpt) - SHW) < 0.01: legs += 1
            elif min(w, dpt) > SHW: chambers.append((k, round(w), round(dpt)))
            else: fail(sec, '%s rect %s narrower than %.0f' % (k, q, SHW))
        # measured in the drawn mesh: floor->ceiling 58, wall->wall 43 across every leg
        for q in r['rects']:
            w, dpt = q[1] - q[0], q[3] - q[2]
            if r['kind'] == 'ramp': along = 0 if r['ramp']['axis'] == 'x' else 2
            elif abs(min(w, dpt) - SHW) > 0.01: continue
            else: along = 0 if w > dpt else 2
            n_ = max(2, int(max(w, dpt)//60))
            for f in np.linspace(0.15, 0.85, n_):
                x = q[0] + (q[1]-q[0])*(f if along == 0 else 0.5); z = q[2] + (q[3]-q[2])*(f if along == 2 else 0.5)
                if sum(1 for o in r['rects'] if o[0] - 0.5 <= x <= o[1] + 0.5 and o[2] - 0.5 <= z <= o[3] + 0.5) > 1: continue   # junction / corner square
                if r['kind'] != 'ramp' and min((x - q[0], q[1] - x) if along == 0 else (z - q[2], q[3] - z)) < SHW + 1: continue   # bend square at a leg end (owned by this leg)
                ts = tiles_at(x, z, k)
                if not ts: continue
                yb = tile_y(ts[0], x, z); O = np.array([[x, yb + 20, z]] * 4, float)
                Dd = np.array([[0, 1, 0], [0, -1, 0], [1, 0, 0] if along == 2 else [0, 0, 1], [-1, 0, 0] if along == 2 else [0, 0, -1]], float)
                th = ray_tris(O, Dd, TRI[k]['P']); tm = th.min(1)
                if not np.isfinite(tm).all(): continue   # an opening (grating / junction) on this cross-section
                meas += 1
                hgt = tm[0] + tm[1]; wid = tm[2] + tm[3]
                if r['kind'] == 'ramp':
                    R = r['ramp']; cos = math.cos(math.atan2(abs(R['y1']-R['y0']), abs(R['a1']-R['a0']))); hgt *= cos; ref_h = SHH*cos
                else: ref_h = SHH
                if abs(hgt - ref_h) > 0.6 or abs(wid - SHW) > 0.6: badm.append((k, round(x), round(z), round(hgt, 1), round(wid, 1)))
    for b in badm: fail(sec, 'section off 43x58 in %s at (%d, %d): h %.1f w %.1f' % b)
    for k, v in META['shafts'].items():
        if v['length_after_bg'] > 400 and v['bends'] < 1: fail(sec, 'shaft %s %d BG without a bend' % (k, v['length_after_bg']))
        if v['straight_max_bg'] > 402: fail(sec, 'shaft %s straight %d BG' % (k, v['straight_max_bg']))
    REP['shafts'] = dict(duct_rooms=sum(1 for r in rooms.values() if r.get('shaft') and r['kind'] != 'tower'), legs_43=legs,
                         chambers_plan=chambers, measured_sections=meas, off=len(badm),
                         bends={k: v['bends'] for k, v in META['shafts'].items()}, straight_max={k: v['straight_max_bg'] for k, v in META['shafts'].items()})

# ================================================================== 7 names
if want('names'):
    sec = 'names'
    c = collections.Counter(e['name'] for e in NM)
    d_ = [k for k, v in c.items() if v > 1]
    if d_: fail(sec, 'duplicate names %s' % d_[:10])
    al = collections.Counter(e['alias'] for e in NM if e.get('alias'))
    if any(v > 1 for v in al.values()): fail(sec, 'duplicate aliases %s' % [k for k, v in al.items() if v > 1])
    if set(al) & set(c): fail(sec, 'alias equals a name: %s' % sorted(set(al) & set(c))[:5])
    sn = [e['name'] for e in NM if re.search('sniper|scharfsch', (e['name'] + ' ' + str(e.get('role')) + ' ' + str(e.get('alias', ''))), re.I)]
    if sn: fail(sec, 'sniper names/roles: %s' % sn)
    H = (SRC/'port'/'src'/'port_bunker3_geo.h').read_text()
    hd = {m.group(1): int(m.group(2)) for m in re.finditer(r'#define (B3_N\w+) (\d+)', H)}
    kc = collections.Counter(e['kind'] for e in NM)
    want_ = {'wp': hd['B3_NWPADS'], 'pad': hd['B3_NXPADS'], 'bolt': hd['B3_NBOLTS'], 'grate': hd['B3_NGRATES'], 'cam': hd['B3_NCAMS'],
             'alarm': hd['B3_NALARMS'], 'hidden': hd['B3_NHIDDEN'], 'seat': hd['B3_NSEATS']}
    for k, v in want_.items():
        if kc[k] != v: fail(sec, 'kind %s: %d names, header %d' % (k, kc[k], v))
    for k in ('wp', 'pad', 'bolt', 'grate', 'cam', 'alarm'):
        idx = sorted(e['idx'] for e in NM if e['kind'] == k)
        if idx != list(range(len(idx))): fail(sec, 'kind %s: idx not 0..n-1' % k)
    if hd['B3_NNAMES'] != len(NM) + len(al): fail(sec, 'B3_NNAMES %d != %d names + %d aliases' % (hd['B3_NNAMES'], len(NM), len(al)))
    # one source: counts block, alias list and header (B3_NNAMES_PRIMARY / B3_NALIASES / alias rows) must agree
    cn = NAMES.get('counts', {})
    if cn != dict(names=len(NM), aliases=len(al), lookup_entries=len(NM) + len(al)): fail(sec, 'names.json counts %s != %d/%d' % (cn, len(NM), len(al)))
    if hd.get('B3_NNAMES_PRIMARY') != len(NM) or hd.get('B3_NALIASES') != len(al):
        fail(sec, 'header B3_NNAMES_PRIMARY/B3_NALIASES %s/%s != names %d / aliases %d' % (hd.get('B3_NNAMES_PRIMARY'), hd.get('B3_NALIASES'), len(NM), len(al)))
    byn = {e['name']: e for e in NM}
    if sorted((a_['alias'], a_['name']) for a_ in NAMES.get('aliases', [])) != sorted((e['alias'], e['name']) for e in NM if e.get('alias')):
        fail(sec, 'aliases list != alias fields of the names')
    rows = re.findall(r'\{"([^"]+)",(\d+),(\d+)\},(?:\s*/\* alias -> (\S+) \*/)?', H[H.index('kB3Names[B3_NNAMES]'):])
    if len(rows) != hd['B3_NNAMES']: fail(sec, 'kB3Names rows %d != B3_NNAMES %d' % (len(rows), hd['B3_NNAMES']))
    NKH = {'wp': 0, 'pad': 1, 'cam': 2, 'alarm': 3, 'grate': 4, 'seat': 5, 'hidden': 6, 'bunk': 7, 'bolt': 8}
    for nm_, k_, i_, tgt in rows:
        e = byn.get(tgt or nm_)
        if e is None or (tgt and e.get('alias') != nm_) or (not tgt and nm_ != e['name']) or (NKH[e['kind']], e['idx']) != (int(k_), int(i_)):
            fail(sec, 'header row %s (%s) does not match names.json' % (nm_, tgt or 'name')); break
    for e in NM:
        if not all(k_ in rooms for k_ in str(e['room']).split('/')): fail(sec, '%s: unknown room %s' % (e['name'], e['room']))   # hidden walls: 'A/B'
    if len(SPADS) != hd['B3_NWPADS']: fail(sec, 'setup waypoints %d != header %d' % (len(SPADS), hd['B3_NWPADS']))
    # door references (NPC review 12.11.): every ROOM_Tnn door waypoint name must sit on frame Tnn of docs/tueren.json, on that
    # room's side, with the waypoint index the frame lists; frame_ids.json (old -> current) must point at existing frames/names
    TU = {f['id']: f for f in json.load(open(HERE/'docs'/'tueren.json'))['frames']}
    ndoor = 0
    for e in NM:
        m_ = re.fullmatch(r'(\w+?)_(T\d\d)', e['name'])
        if e['kind'] == 'wp' and e['role'] == 'door':
            f = TU.get(m_.group(2)) if m_ else None
            side = None if f is None else (0 if f['a'] == e['room'] else 1 if f['b'] == e['room'] else None)
            if f is None or side is None or f['waypoints'][side] != e['idx'] or e.get('frame') != f['id'] or e.get('door') != '%s>%s' % (e['room'], f['b'] if side == 0 else f['a']):
                fail(sec, 'door waypoint %s does not match docs/tueren.json' % e['name'])
            ndoor += 1
        elif m_: fail(sec, '%s looks like a door name but is %s/%s' % (e['name'], e['kind'], e['role']))
    FI = json.load(open(HERE/'docs'/'frame_ids.json'))
    if [(f['id'], f['a'], f['b']) for f in FI['current']] != [(f['id'], f['a'], f['b']) for f in TU.values() if f['kind'] == 'door']:
        fail(sec, 'docs/frame_ids.json is stale (run frame_map.py)')
    allnames = set(c) | set(al)
    for cm, v in FI['commits'].items():
        bad = [(k, x) for k, x in v['names'].items() if x is not None and x not in allnames] + [(f['old'], f['new']) for f in v['frames'] if f['new'] is not None and f['new'] not in TU]
        if bad: fail(sec, 'frame_ids.json %s points at missing %s' % (cm, bad[:5]))
    # names referenced in the generated docs must exist (ROOM_role tokens)
    pref = '|'.join(sorted({re.escape(str(e['room']).split('/')[0]) for e in NM}, key=len, reverse=True))
    for md in ('STEALTH_BUNKER3.md', 'TUEREN.md', 'DESIGN_BUNKER3.md', 'INTEGRATION.md', '_pads.md', 'door_cut_plan.md'):
        P_ = HERE/'docs'/md
        if not P_.exists(): continue
        toks = set(re.findall(r'\b(?:%s)_(?:T\d\d|path\d+|hub|post\d+|guard\d+|mg\d+|grate_\w+)\b' % pref, P_.read_text()))
        miss_ = sorted(t_ for t_ in toks if t_ not in allnames)
        if miss_: fail(sec, '%s references names that do not exist: %s' % (md, miss_[:10]))
    REP['names_doors'] = dict(door_waypoints=ndoor, frames=len(TU))
    REP['names'] = dict(names=len(NM), aliases=len(al), kinds=dict(kc), header={k: hd[k] for k in ('B3_NNAMES', 'B3_NWPADS', 'B3_NXPADS', 'B3_NBOLTS')})

if __name__ == '__main__':
    json.dump(dict(report=REP, fails=FAIL, warns=WARN), open(HERE/'build'/'audit.json', 'w'), indent=1, default=str)
    print(json.dumps(REP, indent=1, default=str))
    for w in WARN: print('WARN', w)
    for f in FAIL: print('FAIL', f)
    print('AUDIT FAILS: %d, WARNS: %d' % (len(FAIL), len(WARN)))
    sys.exit(1 if FAIL else 0)
