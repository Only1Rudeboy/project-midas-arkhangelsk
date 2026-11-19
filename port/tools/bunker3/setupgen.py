"""Bunker 3 setup data (runtime-hook data, no setup file is edited): real doors in every door
frame, waypoint pads + guard path graph through every door, stealth props (cameras, alarms,
vent gratings) and the stealth analysis (camera coverage, dark zones, routes).
Inputs: build/bunker3.pkl (generator), sevb_setup.json (the ROM Bunker 2 setup as converted by
the production converter, dumped by harness/dump_setup.c; test.sh re-dumps and compares),
data_sevb.json (stock stan). Writes build/setup.json (emit.py -> header) and docs/tueren.json.
All positions BG units (= raw setup units); world = BG / 0.53931433."""
import pickle, json, math, heapq, collections
import numpy as np
from pathlib import Path
HERE = Path(__file__).parent
D = pickle.load(open(HERE/'build'/'bunker3.pkl', 'rb'))
S = json.load(open(HERE/'sevb_setup.json'))
SV = json.load(open(HERE/'data_sevb.json'))
rooms = D['rooms']; RID = {k: r['id'] for k, r in rooms.items()}; KEY = {v: k for k, v in RID.items()}
SCALE = 0.53931433
def rid(k): return int(k[5:]) if isinstance(k, str) and k.startswith('stock') else RID[k]
def rname(i): return KEY.get(i, 'stock%d' % i)
SHAFT = {k for k, r in rooms.items() if r.get('shaft')}
# ------------------------------------------------------------------ floor model (new + stock tiles)
class T:
    __slots__ = ('room', 'P', 'pl', 'bb')
    def __init__(s, room, pts):
        s.room = room; s.P = np.array(pts, float)
        a, b, c = s.P[0], s.P[1], s.P[2]
        for j in range(2, len(s.P)):
            n = np.cross(s.P[1]-s.P[0], s.P[j]-s.P[0])
            if abs(n[1]) > 1e-6: break
        s.pl = (n, float(np.dot(n, s.P[0])))
        s.bb = (s.P[:, 0].min(), s.P[:, 0].max(), s.P[:, 2].min(), s.P[:, 2].max())
    def has(s, x, z):
        x0, x1, z0, z1 = s.bb
        if x < x0-1e-6 or x > x1+1e-6 or z < z0-1e-6 or z > z1+1e-6: return False
        P = s.P; n = len(P); c = False
        for i in range(n):
            a = P[i]; b = P[(i+1) % n]
            if (a[2] > z) != (b[2] > z):
                if a[0] + (z-a[2])*(b[0]-a[0])/(b[2]-a[2]) > x: c = not c
        if c: return True
        for i in range(n):   # on an edge counts
            a = P[i]; b = P[(i+1) % n]; e = b-a; L = e[0]**2+e[2]**2
            if L < 1e-9: continue
            t = ((x-a[0])*e[0]+(z-a[2])*e[2])/L
            if 0 <= t <= 1 and (a[0]+t*e[0]-x)**2+(a[2]+t*e[2]-z)**2 < 0.25: return True
        return False
    def y(s, x, z):
        n, d = s.pl; return (d - n[0]*x - n[2]*z)/n[1]
TILES = [T(RID[t.room], t.pts) for t in D['tiles']]     # standalone: no stock floor
B = collections.defaultdict(list)
for t in TILES:
    for i in range(int(t.bb[0]//100), int(t.bb[1]//100)+1):
        for j in range(int(t.bb[2]//100), int(t.bb[3]//100)+1): B[(i, j)].append(t)
def tiles_at(x, z): return [t for t in B[(int(x//100), int(z//100))] if t.has(x, z)]
def floor_at(x, z, y, allowed=None, dy=14):
    best = None
    for t in tiles_at(x, z):
        if allowed is not None and t.room not in allowed: continue
        ty = t.y(x, z)
        if abs(ty-y) <= dy and (best is None or abs(ty-y) < abs(best[1]-y)): best = (t, ty)
    return best
CLEAR = 14.0   # BG (~26 world): half a guard plus margin, every sample needs floor this far sideways
def walk(p, q, allowed, clear=CLEAR, step=8.0):
    """Floor-continuous straight walk p -> q (BG; p[1] = floor y at p) through `allowed` rooms."""
    x0, y, z0 = p; x1, _, z1 = q; L = math.hypot(x1-x0, z1-z0)
    if L < 1e-6: return y
    ux, uz = (x1-x0)/L, (z1-z0)/L; k = max(1, int(math.ceil(L/step)))
    for i in range(k+1):
        x = x0+(x1-x0)*i/k; z = z0+(z1-z0)*i/k
        f = floor_at(x, z, y, allowed)
        if not f: return None
        y = f[1]
        for s in (-clear, clear):
            if not floor_at(x-uz*s, z+ux*s, y, allowed, 20): return None
    return y if abs(y-q[1]) < 20 else None
# ------------------------------------------------------------------ frames
def frame_center(d):
    y0 = min(d['yfloor'].values()) if d['yfloor'] else d['y']
    pl = (d['c'] + d['stock_plane'])/2 if d.get('stock') is not None else d['c']
    m = (d['lo']+d['hi'])/2
    return (pl, y0, m) if d['axis'] == 'x' else (m, y0, pl)
def side_of(d, k):
    """+1/-1 along the frame axis: which side of the plane room k lies on."""
    if k in d['side']: return d['side'][k]
    return -list(d['side'].values())[0]
FR = []
for d in D['doors']:
    if d['kind'] != 'door': continue
    a, b = d['a'], d['b']
    c = frame_center(d); h = d.get('h', 138.0); w = d['hi']-d['lo']
    n = [0, 0, 0]; n['xyz'.index(d['axis'])] = side_of(d, b)   # normal from room a towards room b
    FR.append(dict(d=d, a=a, b=b, c=c, w=w, h=h, n=n, grate=bool(d.get('grate')), stock=d.get('stock')))
FR.sort(key=lambda f: (f['grate'], f['stock'] is None, rid(f['a']), rid(f['b']), f['c'][0], f['c'][2]))
for i, f in enumerate(FR): f['id'] = ('G%02d' % (i+1-sum(1 for g in FR if not g['grate']))) if f['grate'] else ('T%02d' % (i+1))
DOORS_ = [f for f in FR if not f['grate']]; GRATES = [f for f in FR if f['grate']]
# stock door props of Bunker 2 (the converted ROM setup)
SD = [p for p in S['props'] if p['type'] == 1]
def stock_door_sizes():
    out = collections.OrderedDict()
    for p in SD:
        bp = S['boundpads'][p['pad']]; bb = bp[9:15]
        key = (p['obj'], p['doorType'])
        e = out.setdefault(key, dict(obj=p['obj'], doorType=p['doorType'], n=0, leafW=0, H=0, T=0, idx=[], linked=0))
        e['n'] += 1; e['idx'].append(p['i']); e['linked'] += p['link'] != 0
        e['leafW'] = max(e['leafW'], round(bb[3]-bb[2])); e['H'] = max(e['H'], round(bb[5]-bb[4])); e['T'] = max(e['T'], round(bb[1]-bb[0]))
    return list(out.values())
TPL = (46, 47)    # the stock 138 double sliding door pair (PROP_SEV_DOOR4_WIND, linked +1/-1, Bunker 2 corridors)
tA, tB = S['props'][TPL[0]], S['props'][TPL[1]]
assert tA['obj'] == tB['obj'] == 138 and tA['link'] == 1 and tB['link'] == -1 and tA['doorType'] == 0 and tA['keyflags'] == 0
BBOX_LEAF = S['boundpads'][tA['pad']][9:15]   # x thickness, y along `up` (leaf width), z along `look` (height)
LEAF_W = BBOX_LEAF[3]-BBOX_LEAF[2]; LEAF_H = BBOX_LEAF[5]-BBOX_LEAF[4]
def leaves(f):
    """Two leaves as the stock pairs: pad on the jamb 2 units in, `up` towards the middle, look +Y,
    pad y = floor - bbox zmin (stock: floor 93 -> pad 121)."""
    d = f['d']; ax = d['axis']; x, y, z = f['c']; py = y - BBOX_LEAF[4]
    if ax == 'z':   # plane z = c, spans x
        L = [dict(pos=(d['hi']-2-BBOX_LEAF[2]-2, py, z), up=(-1, 0, 0)), dict(pos=(d['lo']+2+BBOX_LEAF[2]+2, py, z), up=(1, 0, 0))]
    else: L = [dict(pos=(x, py, d['hi']-2-BBOX_LEAF[2]-2), up=(0, 0, -1)), dict(pos=(x, py, d['lo']+2+BBOX_LEAF[2]+2), up=(0, 0, 1))]
    n = d.get('leaves', 2)   # door cuts: 1 = one stock leaf in the narrowed 60 opening (leaf 0 covers it exactly), 0 = doorway
    assert n == 2 and abs(d['hi']-d['lo'] - 2*LEAF_W) < 1e-6 or n == 1 and abs(d['hi']-d['lo'] - LEAF_W) < 1e-6 or n == 0, (d, n)
    return L[:n]
# check: the stock pair geometry (pad 80/81 at x -777/-893, opening -895..-775) is what leaves() makes
_chk = leaves(dict(d=dict(axis='z', lo=-895.0, hi=-775.0), c=(-835.0, 93.0, 707.0)))
assert [round(v) for v in _chk[0]['pos']] == [-777, 121, 707] and [round(v) for v in _chk[1]['pos']] == [-893, 121, 707], _chk
# ------------------------------------------------------------------ waypoint pads at every door
PADS = []          # dict(pos, room, role, frame)
def _edge_margin(x, z, y, room):
    """distance from (x, z) to the nearest edge of the floor tile under it (0 if none)."""
    f = floor_at(x, z, y, {room}, 20)
    if not f: return 0.0
    P = f[0].P; best = 1e9
    for i in range(len(P)):
        a = P[i]; b = P[(i+1) % len(P)]; ex, ez = b[0]-a[0], b[2]-a[2]; L = ex*ex+ez*ez
        t = 0.0 if L < 1e-9 else max(0.0, min(1.0, ((x-a[0])*ex+(z-a[2])*ez)/L))
        best = min(best, math.hypot(a[0]+t*ex-x, a[2]+t*ez-z))
    return best
def _free_r(x, y, z, rmax=40.0):
    """NPC review 12.11.: radius of free floor around (x, z) - first radius (1 BG steps, 32 directions) where any floor
    (any room, within 20 BG of y) is missing = distance to the nearest obstacle / wall edge"""
    r = 1.0
    while r <= rmax:
        for a in range(32):
            if not floor_at(x + r*math.cos(a*math.pi/16), z + r*math.sin(a*math.pi/16), y, None, 20): return r - 1.0
        r += 1.0
    return rmax
def _nudge(k, pos, need=30.0, keep=lambda q: True, r_max=80, others=()):
    """nearest spot (2 BG spiral) with _free_r >= need that satisfies keep(q) and keeps 30 BG from `others` (xz)"""
    x, y, z = pos; best = None
    for r in range(0, r_max + 1, 2):
        for a in ([0] if r == 0 else range(max(8, int(2*math.pi*r/4)))):
            ang = 2*math.pi*a/max(8, int(2*math.pi*r/4)) if r else 0.0
            cx, cz = x + r*math.cos(ang), z + r*math.sin(ang)
            f = floor_at(cx, cz, y, {RID[k]}, 20)
            if not f or any(math.hypot(cx-o[0], cz-o[2]) < 30 for o in others): continue
            q = (round(cx, 1), f[1], round(cz, 1))
            fr_ = _free_r(cx, f[1], cz, need + 1)
            if fr_ >= need and keep(q): return q
            if keep(q) and (best is None or fr_ > best[0]): best = (fr_, q)
    print('WARN nudge %s: no spot with %d BG free floor near %s, best %s' % (k, need, pos, best))
    if best is None: raise SystemExit('nudge %s: nothing near %s' % (k, pos))
    return best[1]
def off_edges(pos, room):
    """The real stan finder is not inclusive on shared tile edges: keep every pad >= 2 BG off them."""
    x, y, z = pos
    for dx, dz in ((0, 0), (3, 0), (-3, 0), (0, 3), (0, -3), (3, 3), (-3, -3), (3, -3), (-3, 3), (5, 0), (0, 5), (-5, 0), (0, -5)):
        if _edge_margin(x+dx, z+dz, y, room) >= 2.0: return (x+dx, y, z+dz)
    raise SystemExit('pad %s room %d sits on tile edges' % (pos, room))
def add_pad(pos, room, role, frame=None, look=(0, 0, 1)):
    pos = off_edges(pos, room)
    PADS.append(dict(pos=tuple(float(round(v, 1)) for v in pos), room=room, role=role, frame=frame, look=look)); return len(PADS)-1
def side_pad(f, which):
    d = f['d']; ax = d['axis']; k = (f['a'], f['b'])[which]; room = rid(k); s = -1 if which == 0 else 1
    plane = d['stock_plane'] if (d.get('stock') is not None and which == 1) else d['c']
    base = f['c']; ia = 'xyz'.index(ax)
    for dist in (60, 50, 70, 40, 85, 100):
        p = list(base); p[ia] = plane + s*f['n'][ia]*dist
        fl = floor_at(p[0], p[2], base[1], {room}, 30)
        if fl and walk((p[0], fl[1], p[2]), (p[0], fl[1], p[2]), {room}) is not None and \
           floor_at(p[0], p[2], fl[1], {room}) and _clear(p[0], fl[1], p[2], {room}):
            p[1] = fl[1]; return p
    raise SystemExit('no waypoint spot at %s side %s' % (f['id'], k))
def _clear(x, y, z, allowed, r=CLEAR):
    return all(floor_at(x+r*math.cos(a*math.pi/4), z+r*math.sin(a*math.pi/4), y, allowed, 20) for a in range(8))
# open passages (full-section, no door): a waypoint pair as well, so the graph runs through them
OPEN = []
for d in D['doors']:
    if d['kind'] != 'open': continue
    if d['a'] in SHAFT or d['b'] in SHAFT: continue          # crawl ducts: no waypoints (guards never follow)
    n_ = [0, 0, 0]; n_['xyz'.index(d['axis'])] = side_of(d, d['b'])
    OPEN.append(dict(d=d, a=d['a'], b=d['b'], c=frame_center(d), w=d['hi']-d['lo'], h=None, n=n_, grate=False, stock=None,
                     id='P%02d' % (len(OPEN)+1)))
for f in DOORS_ + OPEN:
    f['wp'] = [add_pad(side_pad(f, w), rid((f['a'], f['b'])[w]), 'door' if f['id'][0] == 'T' else 'pass', f['id'],
                       tuple(float(-v if w == 0 else v) for v in f['n'])) for w in (0, 1)]
print('frames %d (doors %d, grates %d), door-side pads %d' % (len(FR), len(DOORS_), len(GRATES), len(PADS)))
def bbox_of(k):
    ts = [t for t in TILES if t.room == RID[k]]
    return (min(t.bb[0] for t in ts), max(t.bb[1] for t in ts), min(t.bb[2] for t in ts), max(t.bb[3] for t in ts))
def floor_pt(k, x, z, y=None):
    y = rooms[k]['y'] if y is None else y
    f = floor_at(x, z, y, {RID[k]}, 25); return f[1] if f else None
# alarms (stock wall alarm PROP_ALARM2 as Bunker 1): (id, room, wall plane axis, plane coord, position along)
ALARM_SPEC = [('A01', 'W1', 'x', -1510, 690), ('A02', 'Z3', 'x', -1750, 280), ('A03', 'B1', 'z', 950, 860),
              ('A04', 'B1', 'x', 150, 400), ('A05', 'A1', 'x', 200, 560), ('A06', 'M7', 'z', 1950, -1280),
              ('A07', 'G2', 'z', 300, 1050), ('A08', 'L3', 'x', 1300, 1262), ('A09', 'Y1b', 'z', -150, 100),
              ('A10', 'G5', 'z', 1800, -700)]   # G5 Rechenzentrum (O6 ab Agent): neben dem Operator-Posten
ALARMS = []
for aid, k, ax, c, a in ALARM_SPEC:
    x0, x1, z0, z1 = bbox_of(k); ia = 0 if ax == 'x' else 2
    inward = 1 if abs(c - (x0 if ax == 'x' else z0)) < abs(c - (x1 if ax == 'x' else z1)) else -1
    p = [0.0, 0.0, 0.0]; p[ia] = c + inward*3; p[2 - ia] = a
    fy = None
    for dd in (30, 45, 60, 80):
        q = list(p); q[ia] = c + inward*dd; fy = floor_pt(k, q[0], q[2])
        if fy is not None: break
    if fy is None: raise SystemExit('alarm %s: no floor in front' % aid)
    for f in FR:
        if f['d']['axis'] == ax and abs(f['d']['c'] - c) < 25 and f['d']['lo'] - 60 < a < f['d']['hi'] + 60 and rid(f['a']) != 0:
            if k in (f['a'], f['b']): raise SystemExit('alarm %s next to frame %s' % (aid, f['id']))
    p[1] = fy + 91; up = [0, 0, 0]; up[ia] = inward
    ALARMS.append(dict(id=aid, room=k, pos=tuple(p), up=tuple(up), floor=fy, probe=dd - 3))   # probe: BG along up to the floor point
# ------------------------------------------------------------------ named pads for the NPC bot (all in the setup)
# (name, room, (x, z) | 'hub', kind, role, old pads.json name or '', note)
#  kind 'wp'  = a waypoint pad joined into the room's path network (guards: posts, patrol points, sleepers)
#  kind 'pad' = a plain pad (objective consoles, pickups, secrets): not a waypoint, nobody stands there by default
NAMED_SPEC = [
    ('W1_post1', 'W1', (-1625, 820), 'wp', 'post', 'bunker3_w1_guard1', 'am Tisch neben dem Hocker Nord (Sitz-Pad W1_seat2), Alarmgeber A01'),
    ('W1_post2', 'W1', (-1710, 690), 'wp', 'post', 'bunker3_w1_guard2', '2. Posten, Blick auf T05/T04'),
    ('O1_patrol1', 'O1', (1152, 890), 'wp', 'patrol', 'bunker3_o1_patrol1', 'Patrouille O1 <-> O2-Galerie'),
    ('O2_post1', 'O2', (1700, 940), 'wp', 'post', 'bunker3_o2_guard1', 'Hallenboden zwischen den Schachtausstiegen'),
    ('K1_sleeper1', 'K1', (-1784, 835), 'wp', 'sleeper', 'bunker3_k1_sleeper1', 'neben Etagenbett 1 (Nordwand)'),
    ('K1_sleeper2', 'K1', (-1614, 835), 'wp', 'sleeper', 'bunker3_k1_sleeper2', 'neben Etagenbett 2 (Nordwand)'),
    # NPC review 12.11.: was (-1584, 470), 375 BG from K1_bunk5. Now beside bunk 5 (lower, rect x -1560..-1498, z 766..900, north
    # wall), on its stand-up side +x, 30 BG off the frame (find_spot keeps 30 BG floor around); look parallel to the bunk (+z, head end)
    ('K1_sleeper3', 'K1', (-1468, 833), 'wp', 'sleeper', 'bunker3_k1_sleeper3', 'neben Etagenbett 5 (K1_bunk5, Nordwand), Aufsteh-Seite +x'),
    ('M1_post1', 'M1', (-1830, 1400), 'wp', 'post', 'bunker3_m1_guard1', 'isst an der Westseite der Tische'),
    ('M1_post2', 'M1', (-1300, 1110), 'wp', 'post', 'bunker3_m1_guard2', 'an der Essensausgabe'),
    ('M2_civilian1', 'M2', (-980, 1545), 'wp', 'civilian', 'bunker3_m2_civilian1', 'Koch'),
    ('M7_post1', 'M7', (-1116, 2210), 'wp', 'post', '', 'Funker, Alarmgeber A06; NPC 12.11. Variante B: Blick 38 Grad x/z, T39 ~58 Grad, M7_grate_exit ~121 Grad (ausserhalb +-110 Grad Wachsicht), 165..200 BG (Alarmwachen-Regel)'),
    ('L1_post1', 'L1', (780, 1700), 'wp', 'post', 'bunker3_l1_guard1', 'Techniker'),
    ('L3_post1', 'L3', (1240, 1180), 'wp', 'post', '', 'vor Alarm A08, abseits der Zielkonsole'),
    ('L3_objective1', 'L3', (975, 1115), 'pad', 'objective', 'bunker3_l3_objective1', 'O4 Lüftersteuerung: vor der Konsole'),
    ('A1_post1', 'A1', (413.8, 741.2), 'wp', 'post', 'bunker3_a1_guard1', 'Alarmgeber A05'),   # v8.2: the 69a3545 spot (was spec (435, 720), nudged off the old exit)
    ('A1_post2', 'A1', (680, 680), 'wp', 'post', 'bunker3_a1_guard2', '2. Posten zur A2-Tür'),
    ('A2_pickup1', 'A2', (840, 655), 'pad', 'pickup', 'bunker3_a2_pickup1', 'Munition'),
    ('G1_patrol1', 'G1', (405, 370), 'wp', 'patrol', 'bunker3_g1_patrol1', 'Patrouille 1'),
    ('G1_patrol2', 'G1', (-170, -80), 'wp', 'patrol', 'bunker3_g1_patrol2', 'Patrouille 2, Westteil (Laufsteg ist nur Optik, kein Boden)'),
    ('G1_west1', 'G1', (-170, 380), 'wp', 'patrol', '', 'Westteil Mitte'),
    ('G1_west2', 'G1', (-170, 760), 'wp', 'patrol', '', 'Westteil Nord'),
    ('G2_post1', 'G2', (1220, 523), 'wp', 'post', '', 'Schaltwarte, Alarmgeber A07'),
    ('G2_objective1', 'G2', (1340, 700), 'pad', 'objective', 'bunker3_g2_objective1', 'O5 Schaltplan'),
    ('G5_post1', 'G5', (-885, 1990), 'wp', 'post', '', 'Operator, Alarmgeber A10'),
    ('G5_objective1', 'G5', (-845, 2080), 'pad', 'objective', 'bunker3_g5_objective1', 'O6 Daten herunterladen'),
    ('G8a_patrol1', 'G8', (-1535, 690), 'wp', 'patrol', 'bunker3_g8a_patrol1', 'Labyrinth West'),
    ('G8a_patrol2', 'G8', (-1775, -100), 'wp', 'patrol', 'bunker3_g8a_patrol2', 'Labyrinth West, Südende'),
    ('G8b_ambush1', 'G8', (-860, 735), 'wp', 'ambush', 'bunker3_g8b_ambush1', 'Sackgasse, Hinterhalt'),
    ('Z3_post1', 'Z3', (-1595, 180), 'wp', 'post', 'bunker3_z3_guard1', 'Wachhabender, Alarmgeber A02'),
    ('Z3_post2', 'Z3', (-1530, 110), 'wp', 'post', 'bunker3_z3_guard2', '2. Posten (nicht auf dem Türpad)'),
    ('Z1_objective1', 'Z1', (-1290, 800), 'pad', 'objective', 'bunker3_z1_objective1', 'O7 Gefangener in Zelle 3 West (Zelle mit Schachtgitter X3)'),
    ('A4_pickup1', 'A4', (-185, 670), 'pad', 'pickup', 'bunker3_a4_pickup1', 'Schlüsselkarte'),
    ('B1_post1', 'B1', (205, 395), 'wp', 'post', '', 'vor Alarm A04'),
    ('B1_post2', 'B1', (850, 920), 'wp', 'post', '', 'vor Alarm A03'),
    ('B1_officer1', 'B1', (380, 620), 'wp', 'post', 'bunker3_b1_secret1', 'Offizier am Kartentisch (Schutzweste)'),
    ('B1_wp_east', 'B1', (800, 450), 'wp', 'path', '', 'Wegnetz B1 Ost'),
    ('B1_wp_north', 'B1', (525, 840), 'wp', 'path', '', 'Wegnetz B1 Nord'),
    ('Y2_secret1', 'Y2', (-1805, 770), 'pad', 'secret', 'bunker3_y2_secret1', 'Granatenkiste hinter Geröll'),
    ('A5_secret1', 'A5', (-100, 960), 'pad', 'secret', '', 'Sonderarchiv hinter der versteckten Wand H01: KGB-Akten'),
    # NPC plan v2 (LD2, LD4): exact names from WACHEN_BUNKER3_PLAN_v2
    ('K6_west', 'K6', (-1690, -60), 'wp', 'patrol', '', 'LD2: 2. Patrouille West im Regal-Labyrinth (gegenläufig zu K6_hub)'),
    ('D1_east', 'D1', (585, 270), 'wp', 'post', '', 'LD4: Schwere Wache vor der B1-Tür (D1/B1), Ostseite'),
]
def find_spot(room, x, z, y, clear=30.0, avoid=()):
    """nearest spot (spiral, 5 BG steps, <= 60 BG) with floor `clear` BG around and off tile edges"""
    for r in range(0, 61, 5):
        cand = [(x, z)] if r == 0 else [(x + r*math.cos(a*math.pi/8), z + r*math.sin(a*math.pi/8)) for a in range(16)]
        for cx, cz in cand:
            f = floor_at(cx, cz, y, {room}, 20)
            if any(math.dist((cx, cz), (q[0], q[2])) < 30 for q in avoid): continue
            if f and _clear(cx, f[1], cz, {room}, clear) and _clear(cx, f[1], cz, {room}, clear/2) and _edge_margin(cx, cz, f[1], room) >= 2.0:
                return (round(cx, 1), f[1], round(cz, 1)), math.hypot(cx-x, cz-z)
    raise SystemExit('named pad at (%s, %s) room %d: no clear floor within 60 BG' % (x, z, room))
NAMED = []         # dict(name, room key, kind, role, alias, note, pad (waypoint pad index) | xpad (extra pad index), pos, moved)
XPADS = []         # plain extra pads: dict(pos, room, look)
for name, k, at, kind, role, alias, note in NAMED_SPEC:
    e = dict(name=name, room=k, kind=kind, role=role, alias=alias, note=note, at=at)
    if at != 'hub':
        pos, moved = find_spot(RID[k], at[0], at[1], rooms[k]['y'] if rooms[k]['kind'] != 'ustair' else None,
                               avoid=[p['pos'] for p in PADS if p['room'] == RID[k]] + [o['pos'] for o in NAMED if o['room'] == k and 'pos' in o])
        e.update(pos=pos, moved=round(moved, 1))
        if kind == 'wp': e['pad'] = add_pad(pos, RID[k], role, None)
        else: XPADS.append(dict(pos=pos, room=RID[k], look=(0.0, 0.0, 1.0))); e['xpad'] = len(XPADS) - 1
    NAMED.append(e)
# NPC review 12.11.: D1_east (heavy guard in front of the B1 door) stood 6 BG off an obstacle edge -> >= 30 BG free floor around
for e in NAMED:
    if e['name'] == 'D1_east':
        _o = [p['pos'] for i, p in enumerate(PADS) if p['room'] == RID['D1'] and i != e['pad']]
        q = _nudge('D1', e['pos'], 30.0, others=_o); e['moved'] = round(e['moved'] + math.dist(q, e['pos']), 1); e['pos'] = q; PADS[e['pad']]['pos'] = q
# every alarm gets a reporter spot (named waypoint) in front of it unless a named post is already within 120 BG
for al in ALARMS:
    ia = 0 if abs(al['up'][0]) > 0.5 else 2
    fx_, fz_ = al['pos'][0] + al['up'][0]*45, al['pos'][2] + al['up'][2]*45
    if any(e['kind'] == 'wp' and e['room'] == al['room'] and math.hypot(e['pos'][0]-fx_, e['pos'][2]-fz_) <= 120 for e in NAMED): continue
    pos, moved = find_spot(RID[al['room']], fx_, fz_, al['floor'],
                           avoid=[p['pos'] for p in PADS if p['room'] == RID[al['room']]] + [o['pos'] for o in NAMED if o['room'] == al['room'] and 'pos' in o])
    NAMED.append(dict(name='%s_%s' % (al['room'], al['id']), room=al['room'], kind='wp', role='post', alias='', note='Meldeposten vor Alarm %s' % al['id'],
                      at=(fx_, fz_), pos=pos, moved=round(moved, 1), pad=add_pad(pos, RID[al['room']], 'post', None)))
assert len({e['name'] for e in NAMED}) == len(NAMED)
# every door: the two side pads must be joined by a straight floor walk through the opening
EDGES = set(); BAD = []
def edge(i, j): EDGES.add((min(i, j), max(i, j)))
for f in DOORS_ + OPEN:
    i, j = f['wp']; A, Bp = PADS[i], PADS[j]
    if walk(A['pos'], Bp['pos'], {A['room'], Bp['room']}) is None: BAD.append(f['id'] + ' ' + f['a'] + '/' + str(f['b']))
    edge(i, j)
if BAD: raise SystemExit('doors without a straight walk between the side pads: %s' % BAD)
# ------------------------------------------------------------------ per-room path network
GRID = 40.0
def room_nodes(k):
    """Walkable grid nodes of a room (several per xz on multi-level rooms), with CLEAR margin."""
    room = RID[k]; ts = [t for t in TILES if t.room == room]
    x0 = min(t.bb[0] for t in ts); x1 = max(t.bb[1] for t in ts); z0 = min(t.bb[2] for t in ts); z1 = max(t.bb[3] for t in ts)
    out = []
    for x in np.arange(x0+GRID/2, x1, GRID):
        for z in np.arange(z0+GRID/2, z1, GRID):
            ys = []
            for t in tiles_at(x, z):
                if t.room != room: continue
                y = t.y(x, z)
                if all(abs(y-v) > 20 for v in ys) and _clear(x, y, z, {room}): ys.append(y)
            out += [(float(x), float(y), float(z)) for y in ys]
    return out
AVOID_R = 60.0     # the hub (a guard post) keeps this far from objective / pickup pads
def room_graph(k, imp):
    """imp: pad ids that must be joined. Returns list of (pos list path) segments to add."""
    room = RID[k]; G = room_nodes(k); P = [PADS[i]['pos'] for i in imp] + G
    n = len(P); adj = collections.defaultdict(list)
    idx = collections.defaultdict(list)
    for a, p in enumerate(P): idx[(int(p[0]//(GRID*1.6)), int(p[2]//(GRID*1.6)))].append(a)
    def near(p, R):
        cx, cz = int(p[0]//(GRID*1.6)), int(p[2]//(GRID*1.6)); rr = int(R//(GRID*1.6))+1
        for i in range(cx-rr, cx+rr+1):
            for j in range(cz-rr, cz+rr+1): yield from idx.get((i, j), ())
    for a in range(n):
        R = GRID*1.5 if a >= len(imp) else GRID*2.2
        for b in near(P[a], R):
            if b <= a and not (a < len(imp) and b >= len(imp)): continue
            if b == a: continue
            d = math.dist((P[a][0], P[a][2]), (P[b][0], P[b][2]))
            if d > R or abs(P[a][1]-P[b][1]) > 40: continue
            if walk(P[a], P[b], {room}) is not None: adj[a].append((b, d)); adj[b].append((a, d))
    def dij(s):
        dist = {s: 0.0}; prev = {}; h = [(0.0, s)]
        while h:
            dd, u = heapq.heappop(h)
            if dd > dist[u]: continue
            for v, w in adj[u]:
                if dd+w < dist.get(v, 1e18): dist[v] = dd+w; prev[v] = u; heapq.heappush(h, (dd+w, v))
        return dist, prev
    # center node: the grid node closest to the room's centroid (patrol target / hub)
    if G:
        C = np.mean([p for p in G], axis=0)
        avoid = [e['pos'] for e in NAMED if e['room'] == k and e['kind'] == 'pad']
        busy = [PADS[i]['pos'] for i in imp]
        def score(p):
            bad = any(math.dist((p[0], p[2]), (q[0], q[2])) < AVOID_R for q in avoid) or any(math.dist((p[0], p[2]), (q[0], q[2])) < 30 for q in busy)
            return (bad, math.dist((p[0], p[2]), (C[0], C[2])))
        cen = len(imp) + min(range(len(G)), key=lambda i: score(G[i]))
        terms = list(range(len(imp))) + [cen]
    else: terms = list(range(len(imp)))
    # MST over terminals by grid path length (Prim), then string-pull each path
    paths = []; inT = {terms[0]}; rest = set(terms[1:])
    D0 = {terms[0]: dij(terms[0])}
    while rest:
        best = None
        for s in inT:
            dist, prev = D0.setdefault(s, dij(s))
            for t_ in rest:
                if t_ in dist and (best is None or dist[t_] < best[0]): best = (dist[t_], s, t_)
        if best is None:   # another floor level of the same room (galleries): its own tree / group
            t_ = min(rest); inT.add(t_); rest.discard(t_); D0[t_] = dij(t_); continue
        _, s, t_ = best; dist, prev = D0[s]
        path = [t_]
        while path[-1] != s: path.append(prev[path[-1]])
        path.reverse()
        # string pulling
        out = [path[0]]; i = 0
        while i < len(path)-1:
            j = len(path)-1
            while j > i+1 and walk(P[path[i]], P[path[j]], {room}) is None: j -= 1
            out.append(path[j]); i = j
        paths.append([P[v] if v >= len(imp) else ('pad', imp[v]) for v in out])
        inT.add(t_); rest.discard(t_)
    return paths, (P[cen] if G else None)
ROOMWP = collections.defaultdict(list)
for i, p in enumerate(PADS): ROOMWP[p['room']].append(i)
HUB = {}
# bug review 12.11.: the snow basin gets its own small waynet (island: the tower grating is locked, nobody patrols out).
# Seeds: in front of the tower grating, by the smoker's post, by the rope foot, the west side; the room graph adds
# the paths between them and a hub. Without it the smoker (00/007) had no waypoint to path from.
S3K_SEEDS = [(-1900, 890), (-1760, 790), (-1840, 1010), (-2040, 880)]
# NPC review 12.11.: A5 (secret archive behind the hidden wall H in A4) gets a small island too, so a guard placed there
# (or one the NPC bot spawns) can path. NOT linked through the hidden wall: the wall is a door record and guards open
# every unlocked door on their route - a link would let patrols reveal the secret. Seeds: inside the wall, by the desk, west.
A5_SEEDS = [(-100, 885), (-45, 945), (-205, 905)]
ISLAND_SEEDS = {'S3K': S3K_SEEDS, 'A5': A5_SEEDS}
ISLANDS = tuple(ISLAND_SEEDS)
for k in sorted(rooms, key=lambda k: {'S3K': 1, 'A5': 2}.get(k, 0)):   # islands last (S3K, then A5): earlier pad indices stay
    if k in SHAFT: continue
    if k in ISLAND_SEEDS:
        for x, z in ISLAND_SEEDS[k]:
            if not _clear(x, rooms[k]['y'], z, {RID[k]}): raise SystemExit('%s waypoint seed (%d, %d) without clearance' % (k, x, z))
            ROOMWP[RID[k]].append(add_pad((float(x), float(rooms[k]['y']), float(z)), RID[k], 'path', None))
    imp = ROOMWP.get(RID[k], [])
    if not imp and all(d['kind'] == 'hidden' or d.get('grate') for d in D['doors'] if k in (d['a'], d['b'])): continue   # only behind a hidden wall: no waypoints (guards never go there)
    if not imp: raise SystemExit('room %s has no door pads' % k)
    paths, cen = room_graph(k, imp)
    padof = {}
    def node(v):
        if isinstance(v, tuple) and v and v[0] == 'pad': return v[1]
        key = (round(v[0]), round(v[1]), round(v[2]))
        if key not in padof: padof[key] = add_pad(v, RID[k], 'path', None)
        return padof[key]
    for path in paths:
        ids = [node(v) for v in path]
        for a, b in zip(ids, ids[1:]): edge(a, b)
    if cen is not None:
        key = (round(cen[0]), round(cen[1]), round(cen[2])); HUB[k] = padof.get(key)
        if HUB[k] is None:   # centre was a terminal on a path end only if it was also a door pad
            HUB[k] = node(cen)
        PADS[HUB[k]]['role'] = 'hub'
# NPC review 12.11. (optional item): one waypoint in the north-east corner of A3 (+x, +z), appended (indices stay), linked to
# the nearest A3 waypoint it reaches by a straight floor walk
def _corner_wp(k, cx, cz, step=10.0):
    y0 = rooms[k]['y']; own = [i for i, p in enumerate(PADS) if p['room'] == RID[k]]
    for r in range(0, 400, int(step)):
        for dx, dz in ((-r, -r), (-r, 0), (0, -r), (-r, -r//2), (-r//2, -r)):
            x, z = cx + dx, cz + dz
            f = floor_at(x, z, y0, {RID[k]}, 20)
            if not f or not _clear(x, f[1], z, {RID[k]}, 20.0): continue
            if any(math.dist((x, z), (PADS[i]['pos'][0], PADS[i]['pos'][2])) < 60 for i in own): continue
            for i in sorted(own, key=lambda i: math.dist((x, z), (PADS[i]['pos'][0], PADS[i]['pos'][2]))):
                q = PADS[i]['pos']
                if math.dist((x, z), (q[0], q[2])) > 900: break
                if walk((x, f[1], z), q, {RID[k]}) is not None and walk(q, (x, f[1], z), {RID[k]}) is not None:
                    j = add_pad((x, f[1], z), RID[k], 'path', None); edge(i, j); return j
    raise SystemExit('no corner waypoint in %s near (%d, %d): own pads %s' % (k, cx, cz, [tuple(round(c) for c in PADS[i]['pos']) for i in own]))
_bb = [t for t in TILES if t.room == RID['A3']]
A3_NE = _corner_wp('A3', max(t.bb[1] for t in _bb) - 40, max(t.bb[3] for t in _bb) - 40)
print('waypoint pads %d (door %d), edges %d' % (len(PADS), sum(1 for p in PADS if p['role'] == 'door'), len(EDGES)))
for e in NAMED:
    if e['at'] == 'hub': e['pad'] = HUB[e['room']]; e['pos'] = PADS[HUB[e['room']]]['pos']; e['moved'] = 0.0
# one figure per pad: named posts at least 30 BG from every other waypoint pad, never on an objective / pickup pad
for e in NAMED:
    if e['kind'] != 'wp': continue
    for i, p in enumerate(PADS):
        if i != e['pad'] and p['room'] == RID[e['room']] and p['role'] in ('door', 'pass', 'hub') + tuple(o['role'] for o in NAMED) \
           and p['role'] != 'path' and math.dist(p['pos'], e['pos']) < 30:
            raise SystemExit('named pad %s within 30 BG of waypoint pad %d (%s)' % (e['name'], i, p['role']))
    for o in NAMED:
        if o['kind'] == 'pad' and o['room'] == e['room'] and math.dist(o['pos'], e['pos']) < AVOID_R:
            raise SystemExit('post %s stands on %s' % (e['name'], o['name']))
for k in rooms:   # every hub (a default post) keeps off the objective / pickup pads too
    if k in HUB:
        for o in NAMED:
            if o['kind'] == 'pad' and o['room'] == k and math.dist(o['pos'], PADS[HUB[k]]['pos']) < AVOID_R:
                raise SystemExit('hub of %s stands on %s' % (k, o['name']))
# ------------------------------------------------------------------ groups ("halls"): one per connected floor of a room
ADJ = collections.defaultdict(set)
for a, b in EDGES: ADJ[a].add(b); ADJ[b].add(a)
GROUP = {}; GROUPS = []
for i, p in enumerate(PADS):
    if i in GROUP: continue
    g = len(GROUPS); GROUPS.append(dict(room=p['room'], w=[])); st = [i]; GROUP[i] = g
    while st:
        u = st.pop(); GROUPS[g]['w'].append(u)
        for v in ADJ[u]:
            if v not in GROUP and PADS[v]['room'] == p['room']: GROUP[v] = g; st.append(v)
for g in GROUPS: g['w'].sort()
# ------------------------------------------------------------------ standalone: no stock graph. One connected guard graph
# for the bunker (from W1), the snow basin S3K is its own island (only the tower grating leads in; nobody patrols out).
STOCKLINK = []; SWP = []; SP = []; SG = {}
ADJ_ = collections.defaultdict(set)
for a_, b_ in EDGES: ADJ_[a_].add(b_); ADJ_[b_].add(a_)
seen = {0}; st = [0]
while st:
    u = st.pop()
    for v in ADJ_[u]:
        if v not in seen: seen.add(v); st.append(v)
miss = [i for i in range(len(PADS)) if i not in seen and PADS[i]['room'] not in {RID[k_] for k_ in ISLANDS}]
if miss: raise SystemExit('waypoints not connected to the bunker graph: %s' % [(i, rname(PADS[i]['room']), PADS[i]['pos']) for i in miss[:10]])
print('groups %d, standalone graph: %d waypoints connected to W1 (S3K island %d, A5 island %d)' % (len(GROUPS), len(seen), sum(1 for p in PADS if p['room'] == RID['S3K']), sum(1 for p in PADS if p['room'] == RID['A5'])))
# ====================================================================== stealth props
# cameras: (id, room, corner (0/1 x, 0/1 z) of the room's floor bbox, target: 'hub' | frame id | (x, z))
CAMS_SPEC = [
    ('C01', 'W1', (1, 0), 'hub'), ('C02', 'O1', (1, 1), 'hub'), ('C03', 'U1', (0, 1), (-2015, 300)),
    ('C04', 'U6b', (1, 1), (-200, 975)), ('C05', 'A1', (0, 0), 'hub'), ('C06', 'A3', (1, 0), 'hub'),
    ('C07', 'M1', (0, 0), 'hub'), ('C08', 'L1', (0, 0), 'hub'), ('C09', 'K6', (1, 1), 'hub'),
    ('C10', 'V1', (1, 1), (-2000, 2375)), ('C11', 'G1', (0, 0), 'hub'), ('C12', 'G5', (1, 1), 'hub'),
    ('C13', 'G2', ('wall', (1015, 735)), (1015, 330)), ('C14', 'Y1a', ('wall', (-1300, -25)), (-600, -75)), ('C15', 'Z1', (1, 0), (-1125, 800)),
    ('C16', 'B1', ('wall', (165, 905)), (800, 885)), ('C17', 'B1', (1, 1), 'hub'), ('C18', 'D1', (1, 1), 'hub')]
SWEEP = 30.0; FOV = 45.0      # stock Bunker 2 camera (unkCC/unkD0 0x1555 = +-30 deg) + the engine's +-45 deg sight cone
CAMS = []
for cid, k, (xi, zi), tgt in CAMS_SPEC:   # (xi, zi) = bbox corner, or ('wall', (x, z))
    x0, x1, z0, z1 = bbox_of(k); r = rooms[k]
    if xi == 'wall':      # explicit wall mount (x, z), e.g. mid-corridor so the camera leaves the space behind it free
        mx, mz = zi
        if floor_pt(k, mx, mz) is None: raise SystemExit('camera %s: no floor' % cid)
    else:
        mx, mz = (x0+12, x1-12)[xi], (z0+12, z1-12)[zi]
        for step in range(0, 400, 10):     # slide in along the diagonal until the mount is over this room's floor
            ux = mx + (1 if xi == 0 else -1)*step; uz = mz + (1 if zi == 0 else -1)*step
            if floor_pt(k, ux, uz) is not None: mx, mz = ux, uz; break
        else: raise SystemExit('camera %s: no floor' % cid)
    fy = floor_pt(k, mx, mz); my = fy + min(r['h'], 200) - 13
    if tgt == 'hub': t = PADS[HUB[k]]['pos']
    elif isinstance(tgt, str): t = PADS[[f for f in DOORS_ if f['id'] == tgt][0]['wp'][0 if [f for f in DOORS_ if f['id'] == tgt][0]['a'] == k else 1]]['pos']
    else: t = (tgt[0], floor_pt(k, tgt[0], tgt[1]), tgt[1])
    assert t[1] is not None, cid
    CAMS.append(dict(id=cid, room=k, mount=(mx, my, mz), floor=fy, look=tuple(t), yaw=math.degrees(math.atan2(t[0]-mx, t[2]-mz))))
GRATE = []
def _wall_normal(g):   # unit normal of a wall grating, from room a towards room b
    ia = 0 if g['axis'] == 'x' else 2; bx = bbox_of(g['b']); cb = ((bx[0]+bx[1])/2, 0, (bx[2]+bx[3])/2)
    n = [0, 0, 0]; n[ia] = 1 if cb[ia] > g['c'] else -1; return tuple(n)
for g in D['grates']:
    up = (0, -1, 0) if g['kind'] == 'ceil' else _wall_normal(g)
    GRATE.append(dict(id=g['name'], kind=g['kind'], a=g['a'], b=g['b'], pos=tuple(float(v) for v in g['pos']), up=up, w=float(g['w']), h=float(g['h']),
                      rect=g.get('rect'), yc=g.get('yc'), yf=g.get('yf'), drop=g.get('drop'), bond=g['bond_side'], role=g.get('role_de', ''),
                      role_en=g.get('role_en', ''), axis=g.get('axis'), c=g.get('c'), mid=g.get('mid'), y=g.get('y')))
print('cameras %d, alarms %d, gratings %d' % (len(CAMS), len(ALARMS), len(GRATE)))
import geom as _G
# ====================================================================== offline 3D line of sight
# A sample point must lie inside one of the allowed rooms' boxes (rects x floor..ceiling) or inside an
# opening between two allowed rooms (door, open passage, vent grating = see-through grill; closed
# hidden walls are walls); no sample may lie inside a solid fixture box (occ) of an allowed room.
OPENINGS = [d for d in D['doors'] if d['kind'] in ('door', 'open', 'grate') and not str(d['b']).startswith('stock')]
HOLES = [g for g in D['grates'] if g['kind'] == 'ceil']
def _in_room(k, p):
    r = rooms[k]
    if r['kind'] == 'ustair': return False
    return any(x0-0.5 <= p[0] <= x1+0.5 and z0-0.5 <= p[2] <= z1+0.5 for x0, x1, z0, z1 in r['rects']) and r['y']-0.5 <= p[1] <= r['y']+r['h']
def _in_opening(ks, p):
    for g in HOLES:      # ceiling gratings: the hole through the slab between the room below and the duct
        if g['a'] in ks and g['b'] in ks:
            x0, x1, z0, z1 = g['rect']
            if x0 <= p[0] <= x1 and z0 <= p[2] <= z1 and g['yc'] - 1 <= p[1] <= g['yf'] + 1: return True
    for d in OPENINGS:
        if d['a'] not in ks or d['b'] not in ks: continue
        ia = 0 if d['axis'] == 'x' else 2; u = p[2] if ia == 0 else p[0]
        if abs(p[ia]-d['c']) > 20 or not (d['lo'] <= u <= d['hi']): continue
        y0 = min(d['yfloor'].values()) if d.get('yfloor') else d['y']; h = d.get('h') or min(rooms[d['a']]['h'], rooms[d['b']]['h'])
        if y0 <= p[1] <= y0 + h: return True
    return False
OCC = {k: D['infos'][k]['occ'] for k in rooms}
def los(p, q, ks, step=4.0):
    """True when the straight segment p -> q (BG, 3D) is free (see above)."""
    ks = set(ks); L = math.dist(p, q); n = max(1, int(math.ceil(L/step)))
    boxes = [b for k in ks for b in OCC[k]]
    for i in range(1, n):
        t = i/n; s = (p[0]+(q[0]-p[0])*t, p[1]+(q[1]-p[1])*t, p[2]+(q[2]-p[2])*t)
        if not (any(_in_room(k, s) for k in ks) or _in_opening(ks, s)): return False
        for (a, b) in boxes:
            if a[0]+0.5 < s[0] < b[0]-0.5 and a[1]+0.5 < s[1] < b[1]-0.5 and a[2]+0.5 < s[2] < b[2]-0.5: return False
    return True
def _floorlum(k):
    vs = [v for t in D['infos'][k]['mesh'].t if t['n'][1] > 0.9 and t['lit'] for v in t['v']]
    return np.array([[v[0], v[1], v[2], (v[5]+v[6]+v[7])/765.0] for v in vs]) if vs else np.zeros((0, 4))
def lum_at(k, x, y, z):
    V = _floorlum(k); V = V[np.abs(V[:, 1]-y) < 15] if len(V) else V
    if not len(V): return 0.0
    d = np.hypot(V[:, 0]-x, V[:, 2]-z) + 5.0; w = 1.0/d**2
    return float((w*V[:, 3]).sum()/w.sum())
def room_at(x, z, y, ks=None):
    f = floor_at(x, z, y, None if ks is None else {RID[k] for k in ks}, 16)
    return (rname(f[0].room), f[1]) if f else (None, None)
def hlook(a, b):
    dx, dz = b[0]-a[0], b[2]-a[2]; L = math.hypot(dx, dz) or 1.0; return (round(dx/L, 4), 0.0, round(dz/L, 4))
def walk_y(p, q, allowed, clear=CLEAR, step=8.0):
    """walk() without the end-height check: the floor y at q, or None."""
    x0, y, z0 = p; x1, z1 = q[0], q[2]; L = math.hypot(x1-x0, z1-z0)
    if L < 1e-6: return y, 0.0
    ux, uz = (x1-x0)/L, (z1-z0)/L; k = max(1, int(math.ceil(L/step))); ys = [y]
    for i in range(k+1):
        x = x0+(x1-x0)*i/k; z = z0+(z1-z0)*i/k
        f = floor_at(x, z, y, allowed)
        if not f: return None, None
        y = f[1]; ys.append(y)
        for s in (-clear, clear):
            if not floor_at(x-uz*s, z+ux*s, y, allowed, 20): return None, None
    return y, max(ys)-min(ys)
ALLPADS = lambda: [p['pos'] for p in PADS] + [x['pos'] for x in XPADS]
def xpad(name, k, pos, look, role, note, extra=None):
    """a named plain pad (setup pad, not a waypoint) with a facing; kept >= 2 BG off tile edges"""
    pos = tuple(off_edges(pos, RID[k]))
    XPADS.append(dict(pos=pos, room=RID[k], look=tuple(look)))
    e = dict(name=name, room=k, kind='pad', role=role, alias='', note=note, at=None, pos=pos, moved=0.0, xpad=len(XPADS)-1, look=tuple(look))
    if extra: e.update(extra)
    NAMED.append(e); return e
def spot(k, x, z, y=None, clear=30.0, r_max=60, avoid_r=30.0):
    """find_spot with every existing pad (waypoints + plain pads) as avoid list; None if nothing fits"""
    y = rooms[k]['y'] if y is None else y
    av = [q for q in ALLPADS() if abs(q[1]-y) < 60]
    for r in range(0, r_max+1, 5):
        cand = [(x, z)] if r == 0 else [(x + r*math.cos(a*math.pi/8), z + r*math.sin(a*math.pi/8)) for a in range(16)]
        for cx, cz in cand:
            if any(math.hypot(cx-q[0], cz-q[2]) < avoid_r for q in av): continue
            f = floor_at(cx, cz, y, {RID[k]}, 20)
            if f and _clear(cx, f[1], cz, {RID[k]}, clear) and _clear(cx, f[1], cz, {RID[k]}, clear/2) and _edge_margin(cx, cz, f[1], RID[k]) >= 2.0:
                return (round(cx, 1), f[1], round(cz, 1))
    return None
OBJROOMS = ('L3', 'G2', 'G5', 'Z1', 'B1', 'S1')
def _objpads(k): return [e['pos'] for e in NAMED if e['room'] == k and e['kind'] == 'pad' and e['role'] in ('objective', 'pickup', 'secret')]
# ====================================================================== hidden walls (PROP_ARCHSECDOOR1)
HIDDEN = []
for d in D['doors']:
    if d['kind'] != 'hidden': continue
    c = frame_center(d); n_ = [0, 0, 0]; n_['xyz'.index(d['axis'])] = side_of(d, d['b']); w = d['hi']-d['lo']
    py = c[1] - BBOX_LEAF[4]
    if d['axis'] == 'z': pos, up = (d['hi']-2-BBOX_LEAF[2]-2, py, c[2]), (-1, 0, 0)
    else: pos, up = (c[0], py, d['hi']-2-BBOX_LEAF[2]-2), (0, 0, -1)
    box = [BBOX_LEAF[0], BBOX_LEAF[1], BBOX_LEAF[2], BBOX_LEAF[2] + w, BBOX_LEAF[4], BBOX_LEAF[5]]
    # both sides of the panel must be floor (Bond stands there to press action)
    sides = []
    for k, sg in ((d['a'], -1), (d['b'], 1)):
        q = list(c); q['xyz'.index(d['axis'])] += sg*n_['xyz'.index(d['axis'])]*45
        sides.append(dict(room=k, pos=tuple(q), floor=floor_pt(k, q[0], q[2])))
    if any(s['floor'] is None for s in sides): raise SystemExit('hidden wall %s/%s: no floor in front' % (d['a'], d['b']))
    # walker through the opened panel (80% slide = 96 BG clear width)
    wy, _ = walk_y((sides[0]['pos'][0], sides[0]['floor'], sides[0]['pos'][2]), sides[1]['pos'], {RID[d['a']], RID[d['b']]}, clear=CLEAR)
    HIDDEN.append(dict(id='H%02d' % (len(HIDDEN)+1), a=d['a'], b=d['b'], axis=d['axis'], c=d['c'], lo=d['lo'], hi=d['hi'], center=c, w=w,
                       pos=pos, up=up, box=box, why_de=d['why_de'], why_en=d['why_en'], walk=wy is not None))
    if wy is None: raise SystemExit('hidden wall %s: no walk through the opening' % HIDDEN[-1]['id'])
print('hidden walls %d' % len(HIDDEN))
# ====================================================================== seats (fixtures, no props): pad on the seat surface
# facing: no backrests anywhere (stools, benches, bunk edges); the facing points away from where a
# backrest would be: at a table towards the table, otherwise towards the free floor.
# 32 cm check: 17.3 BG of walkable floor straight ahead, measured from the seat's front edge,
# walker with 8 BG (15 cm) lateral clearance.
FRONT = 32.0*SCALE   # 17.26 BG
SEATS = []
def _seat(k, typ, x, z, h, looks, half):
    y = rooms[k]['y']; res = None; x_, z_ = x, z
    for lk in looks:
        x, z = x_, z_
        if isinstance(lk[0], tuple): lk, x, z = lk
        sx, sz = x + lk[0]*(half+0.5), z + lk[2]*(half+0.5)
        f = floor_at(sx, sz, y, {RID[k]}, 6)
        ok = False
        if f:
            ey, dy = walk_y((sx, f[1], sz), (sx+lk[0]*FRONT, 0, sz+lk[2]*FRONT), {RID[k]}, clear=8.0, step=2.0)
            ok = ey is not None and dy < 1.0
        res = (lk, ok, (sx, f[1] if f else y, sz))
        if ok: break
    lk, ok, fp = res; x, z = fp[0] - lk[0]*(half+0.5), fp[2] - lk[2]*(half+0.5)
    cm = h/SCALE
    SEATS.append(dict(room=k, type=typ, pos=(round(x, 1), y + h, round(z, 1)), look=lk, seat_bg=h, seat_cm=round(cm, 1), dev_cm=round(cm-45.0, 1),
                      flag=abs(cm-45.0) > 5.0, front_ok=ok, probe=half+5.0, floor=y))
for k, r in rooms.items():
    for f in r.get('fx', []):
        t = f[0]
        if t == 'chairpair':
            x, z = f[1], f[2]; o = f[3] if len(f) > 3 else 'x'
            for d in (-_G.CHAIR_D, _G.CHAIR_D):
                sx, sz = (x, z+d) if o == 'x' else (x+d, z)
                lk = (0.0, 0.0, -math.copysign(1, d)) if o == 'x' else (-math.copysign(1, d), 0.0, 0.0)
                _seat(k, 'Hocker am Tisch', sx, sz, _G.SEAT_H, [lk], 14)
        elif t == 'bench':
            x, z, o = f[1], f[2], f[3]
            for u in (-30, 30):
                sx, sz = (x+u, z) if o == 'x' else (x, z+u)
                looks = [(0.0, 0.0, -1.0), (0.0, 0.0, 1.0)] if o == 'x' else [(1.0, 0.0, 0.0), (-1.0, 0.0, 0.0)]
                cx, cz = (bbox_of(k)[0]+bbox_of(k)[1])/2, (bbox_of(k)[2]+bbox_of(k)[3])/2
                looks.sort(key=lambda lk: -((cx-sx)*lk[0] + (cz-sz)*lk[2]))   # towards the room centre first
                _seat(k, 'Bank', sx, sz, _G.SEAT_H, looks, 14)
        elif t == 'messtables':
            x0, x1, z0, z1, rows = f[1], f[2], f[3], f[4], f[5]
            for i in range(rows):
                zc = z0 + 60 + i*(z1-z0-120)/max(1, rows-1)
                for sz_ in (-1, 1):
                    for u in np.linspace(x0+130, x1-130, 4):
                        _seat(k, 'Bank am Messetisch', float(u), zc+sz_*_G.BENCH_D, _G.SEAT_H, [(0.0, 0.0, -float(sz_))], 10)
        elif t == 'bunks' and f[1] == 'z':
            _, plane, c, a0, nb = f; sg = 1 if abs(c - bbox_of(k)[2]) < abs(c - bbox_of(k)[3]) else -1
            for i in range(nb):
                xa = a0 + i*170; zc = c + sg*67
                _seat(k, 'Etagenbett unten (Bettkante)', 0, 0, 32, [((1.0, 0.0, 0.0), xa+62-15, zc), ((-1.0, 0.0, 0.0), xa+15, zc)], 15)
        elif t == 'cellbunks':
            south = f[1] if len(f) > 1 else ()
            for ri, (x0, x1, z0, z1) in enumerate(r['rects']):
                if ri < 2 or x1 - x0 < 100: continue
                if ri in south: _seat(k, 'Zellenpritsche (Kante)', x0+45+65, z0+66-15, 40, [(0.0, 0.0, 1.0)], 15)
                else:
                    xa = x0 + 6 if x0 < -1300 else x1 - 66
                    _seat(k, 'Zellenpritsche (Kante)', (xa+60-15) if x0 < -1300 else (xa+15), z0+8+65, 40, [(1.0, 0.0, 0.0)] if x0 < -1300 else [(-1.0, 0.0, 0.0)], 15)
        elif t == 'beds':
            _, plane, c, a0, nb = f
            for i in range(nb):
                u = a0 + i*140; zc = c + 65
                _seat(k, 'Krankenbett (Kante)', 0, 0, 40, [((1.0, 0.0, 0.0), u+66-15, zc), ((-1.0, 0.0, 0.0), u+15, zc)], 15)
_sc = collections.Counter()
for s_ in SEATS:
    _sc[s_['room']] += 1; s_['name'] = '%s_seat%d' % (s_['room'], _sc[s_['room']])
bad = [s_['name'] for s_ in SEATS if not s_['flag'] and not s_['front_ok']]
if bad: raise SystemExit('seats without 32 cm free floor in front: %s' % bad)
print('seats %d (%d off 45 cm by more than 5 cm, flagged)' % (len(SEATS), sum(s_['flag'] for s_ in SEATS)))
# ====================================================================== guard posts for the NPC bot (plain named pads with a facing)
# The NPC bot decides how many guards and which types; the geometry offers many spots: several posts per
# room and corridor, sniper posts on the long (and the one raised) sight lines, MG nests at choke points.
POSTS = []
def _rects_area(k): return sum((x1-x0)*(z1-z0) for x0, x1, z0, z1 in rooms[k]['rects'])
def _is_corridor(k): return all(min(x1-x0, z1-z0) <= 160 for x0, x1, z0, z1 in rooms[k]['rects'] if (x1-x0)*(z1-z0) > 6000)
def _cen(k): x0, x1, z0, z1 = bbox_of(k); return ((x0+x1)/2, (z0+z1)/2)
def add_post(k, cand, look_to, role, note, n_max, pref):
    got = 0
    for (x, z) in cand:
        if got >= n_max: break
        p = spot(k, x, z, avoid_r=45.0)
        if p is None or any(math.dist(p, q) < 60 for q in _objpads(k)): continue
        tgt = look_to(p)
        if math.hypot(tgt[0]-p[0], tgt[1]-p[2]) < 20: continue
        n = sum(1 for e in POSTS if e['room'] == k and e['role'] == role) + 1
        POSTS.append(xpad('%s_%s%d' % (k, pref, n), k, p, hlook(p, (tgt[0], 0, tgt[1])), role, note)); got += 1
    return got
for k, r in rooms.items():
    if k in SHAFT or k in ISLANDS or r['kind'] in ('ustair',) or not any(p['room'] == RID[k] for p in PADS): continue
    x0, x1, z0, z1 = bbox_of(k); cx, cz = _cen(k)
    if _is_corridor(k):
        big = max(r['rects'], key=lambda q: max(q[1]-q[0], q[3]-q[2])); bx0, bx1, bz0, bz1 = big
        along_x = (bx1-bx0) >= (bz1-bz0); L = max(bx1-bx0, bz1-bz0)
        fr = (0.12, 0.88) if L < 600 else (0.1, 0.5, 0.9) if L < 1400 else (0.08, 0.36, 0.64, 0.92)
        cand = [((bx0+(bx1-bx0)*t, (bz0+bz1)/2) if along_x else ((bx0+bx1)/2, bz0+(bz1-bz0)*t)) for t in fr]
        far = lambda p, bx0=bx0, bx1=bx1, bz0=bz0, bz1=bz1, ax=along_x: ((bx1 if p[0] < (bx0+bx1)/2 else bx0), p[2]) if ax else (p[0], (bz1 if p[2] < (bz0+bz1)/2 else bz0))
        add_post(k, cand, far, 'guard', 'Gangposten, Blick den Gang entlang', len(fr), 'guard')
    else:
        a = _rects_area(k); n = 2 if a < 80000 else 3 if a < 250000 else 4
        big = max(r['rects'], key=lambda q: (q[1]-q[0])*(q[3]-q[2])); bx0, bx1, bz0, bz1 = big
        cand = [(bx0+55, bz0+55), (bx1-55, bz1-55), (bx1-55, bz0+55), (bx0+55, bz1-55)]
        cand += [((q[0]+q[1])/2, (q[2]+q[3])/2) for q in r['rects'] if q is not big and (q[1]-q[0])*(q[3]-q[2]) > 20000]
        add_post(k, cand, lambda p, cx=cx, cz=cz: (cx, cz), 'guard', 'Raumposten in der Ecke, Blick in den Raum', n, 'guard')
# --- no snipers in Bunker 3 (Rudi 11.11.): no *_sniper* pads. The O2 gallery keeps one raised guard post (LD1), role post
SNIPER = []
for gx, gz in ((1500, 950), (1500, 800), (1500, 1100), (1500, 700)):
    p = spot('O2', gx, gz, y=81, clear=20.0, avoid_r=30.0)
    if not p: continue
    lk = (0.7071, 0.0, 0.7071)
    POSTS.append(xpad('O2_gallery', 'O2', p, lk, 'post', 'LD1: Wachposten erhöht auf der Galerie (+501 BG über dem Hallenboden), Blick in die Halle (kein Scharfschütze)'))
    break
else: raise SystemExit('no raised post on the O2 gallery (LD1)')
# --- MG nests: 140..260 BG inside a hall from a choke-point door, chest-height line of fire to the door
# centre; cover = a solid fixture (crate, console, generator, table ...) waist-high between nest and door
def _cover(k, p, q):
    for (a, b) in OCC[k]:
        if b[1] - a[1] < 20 or b[1] < p[1]+35: continue
        for i in range(1, 21):
            t = i/20*min(1.0, 90.0/max(1.0, math.hypot(q[0]-p[0], q[2]-p[2])))
            s = (p[0]+(q[0]-p[0])*t, p[1]+35, p[2]+(q[2]-p[2])*t)
            if a[0] < s[0] < b[0] and a[2] < s[2] < b[2] and a[1] < s[1] < b[1]: return True
    return False
MG_ROOMS = ['G1', 'A3', 'O2', 'Y1a', 'B1', 'G5', 'L1', 'A1', 'M1', 'K6', 'A4', 'G2', 'L3', 'Z3', 'D1', 'L5']
# NPC review 12.11. (follow-up of the D1_east finding): corner / corridor posts closer than 20 BG to an obstacle edge (guard
# width 10.8 BG) are moved to the nearest spot with >= 20 BG free floor (same xpad index, look re-aimed at the same target)
POST_NUDGED = []
for e in POSTS:
    if e['role'] != 'guard' or _free_r(*e['pos'], 21) >= 20: continue
    _o = [q for q in ALLPADS() if abs(q[1] - e['pos'][1]) < 60 and math.dist(q, e['pos']) > 1]
    _rid = RID[e['room']]
    q = _nudge(e['room'], e['pos'], 20.0, others=_o, r_max=40, keep=lambda q: _clear(q[0], q[1], q[2], {_rid}, 30.0) and _clear(q[0], q[1], q[2], {_rid}, 15.0))
    lk = e['look']; tgt = (e['pos'][0] + lk[0]*300, 0, e['pos'][2] + lk[2]*300)
    POST_NUDGED.append((e['name'], [round(float(v), 1) for v in e['pos']], [round(float(v), 1) for v in q]))
    e['pos'] = q; XPADS[e['xpad']]['pos'] = q; e['look'] = hlook(q, tgt); XPADS[e['xpad']]['look'] = tuple(e['look'])
print('posts nudged off obstacle edges: %s' % POST_NUDGED)
MG = []
# built nests first (layout.mgnest: two crates as cover), the gunner 70 BG behind them
_mgn = collections.Counter()
for k, r in rooms.items():
    for f in r.get('fx', []):
        if f[0] != 'mgnest': continue
        _, bx, bz, ax, other, mid = f
        fr = [g for g in DOORS_ + OPEN if {g['a'], g['b']} == {k, other} and abs(((g['d']['lo']+g['d']['hi'])/2) - mid) < 60][0]
        dc = fr['c']; dv = hlook(dc, (bx, 0, bz))
        p = spot(k, bx + dv[0]*70, bz + dv[2]*70, clear=24.0, r_max=15, avoid_r=30.0)
        if p is None: raise SystemExit('MG nest %s/%s: no spot behind the crates' % (k, other))
        tgt = (dc[0], min(fr['d']['yfloor'].values()) + 70, dc[2])
        if not los((p[0], p[1]+70, p[2]), tgt, {k}): raise SystemExit('MG nest %s/%s: no line of fire over the crates' % (k, other))
        cov = _cover(k, p, tgt)
        if not cov: raise SystemExit('MG nest %s/%s: crates do not cover' % (k, other))
        _mgn[k] += 1
        MG.append(xpad('%s_mg%d' % (k, _mgn[k]), k, p, hlook(p, dc), 'mg', 'MG-Nest hinter zwei Kisten (1 m hoch) vor %s (%s/%s)' % (fr['id'], fr['a'], fr['b']),
                       dict(frame=fr['id'], cover=True, built=True, door_dist=round(math.hypot(p[0]-dc[0], p[2]-dc[2]), 1))))
for k in MG_ROOMS:
    frs = [f for f in DOORS_ + OPEN if k in (f['a'], f['b'])]
    frs.sort(key=lambda f: -len([g for g in DOORS_ + OPEN if (f['b'] if f['a'] == k else f['a']) in (g['a'], g['b'])]))
    n = 0
    for f in frs[:2]:
        d = f['d']; ia = 'xyz'.index(d['axis']); sg = -1 if f['a'] == k else 1
        cdoor = list(f['c']); yk = rooms[k]['y'] if rooms[k]['kind'] != 'ustair' else cdoor[1]
        best = None
        for dist in (140, 170, 200, 230, 260, 290):
            for ang in (-55, -40, -25, -10, 0, 10, 25, 40, 55):
                a_ = math.radians(ang); nx, nz = (sg*f['n'][0], sg*f['n'][2])
                ux, uz = nx*math.cos(a_) - nz*math.sin(a_), nx*math.sin(a_) + nz*math.cos(a_)
                p = spot(k, cdoor[0]+ux*dist, cdoor[2]+uz*dist, y=yk, clear=24.0, r_max=10, avoid_r=30.0)
                if not p: continue
                tgt = (cdoor[0], min(d['yfloor'].values()) + 70, cdoor[2])
                if not los((p[0], p[1]+70, p[2]), tgt, {k}): continue
                cov = _cover(k, p, tgt)
                sc = (not cov, abs(dist-200))
                if best is None or sc < best[0]: best = (sc, p, cov)
        if not best: continue
        if any(e['room'] == k and e.get('frame') == f['id'] for e in MG): continue
        _mgn[k] += 1; p, cov = best[1], best[2]
        MG.append(xpad('%s_mg%d' % (k, _mgn[k]), k, p, hlook(p, f['c']), 'mg', 'MG-Nest vor %s (%s/%s), %s' % (f['id'], f['a'], f['b'], 'Deckung hinter Einbau' if cov else 'ohne Deckung (freie Feuerlinie)'),
                       dict(frame=f['id'], cover=cov, built=False, door_dist=round(math.hypot(p[0]-f['c'][0], p[2]-f['c'][2]), 1))))
# --- B1_maptable (was B1_sniper, renamed: no snipers): same place at the map table, looking over the map (idle anchor)
_t77 = [f for f in DOORS_ if {f['a'], f['b']} == {'D1', 'B1'}][0]
MAPTABLE = [f for f in D['meta'].get('fixtures', []) if f['kind'] == 'maptable' and f['room'] == 'B1'][0]
_mt = (MAPTABLE['pos'][0], 0.0, MAPTABLE['pos'][1])
for bx, bz in ((560, 575), (600, 560), (480, 560), (560, 540), (525, 690), (525, 510)):
    p = spot('B1', bx, bz, clear=24.0, r_max=20, avoid_r=30.0)
    if not p: continue
    IDLE_B1 = xpad('B1_maptable', 'B1', p, hlook(p, _mt), 'idle', 'Kartentisch-Posten (vormals B1_sniper, umbenannt: keine Scharfschützen), Blick über die Karte',
                   dict(idle='maptable', surface_top=round(rooms['B1']['y'] + MAPTABLE['top'], 1), renamed_from='B1_sniper'))
    POSTS.append(IDLE_B1)
    break
else: raise SystemExit('LD5: no B1 map table spot')
print('posts %d, sniper %d (raised %d), MG %d (with cover %d)' % (len(POSTS), len(SNIPER), sum(1 for e in SNIPER if e.get('raised')), len(MG), sum(1 for e in MG if e['cover'])))
# ====================================================================== O7: prisoner cell, reinforcement posts, escape route
# The logic (sprint, surround, kneel, mine, alarm = death) is the NPC bot's / Main's; this is geometry only.
def grate_by(name):
    g = [f for f in GRATE if f['id'] == name]
    assert len(g) == 1, name; return g[0]
# plan N1.1/N2.9 view pads (Bond crouched 20-36 BG behind the opening edge); amb1 follows its moved opening (z -450..-330)
VIEWS = {'O7_amb1_grate': (-1180.0, -499.0 + 21.0), 'O7_amb2_grate': (-49.0, 780.0), 'O7_amb3_grate': (-219.0, -307.5),
         'Z1_grate_a': (-1016.0, 55.0), 'Z1_grate_b': (-1150.0, 571.0), 'W1_grate_obs': (-1764.0, 737.5)}
def viewpoint(f):
    duct, room = f['b'], f['a']; x, z = VIEWS[f['id']]
    return duct, room, (x, rooms[duct]['y'], z)
EYE = 30.0; HEAD, CHEST, KNEEL = 92.0, 70.0, 100.0*SCALE   # BG above the floor; 100 cm kneeling head = 53.9 BG
def vis(vp, ks, tgt, hs=(HEAD, CHEST)):
    return {h: los((vp[0], vp[1]+EYE, vp[2]), (tgt[0], tgt[1]+h, tgt[2]), ks) for h in hs}
# --- prisoner cell: west cell 3 of Z1 (under Z1_grate_b); Z1_objective1 sits in it
CELL3 = (-1450, -1215, 660, 840)
_zo = [e for e in NAMED if e['name'] == 'Z1_objective1'][0]
assert CELL3[0] < _zo['pos'][0] < CELL3[1] and CELL3[2] < _zo['pos'][2] < CELL3[3], ('Z1_objective1 not in the prisoner cell', _zo['pos'])
G_Z1 = grate_by('Z1_grate_b'); _d, _r, VP_Z1 = viewpoint(G_Z1)
# --- LD6: Z1 alarm squad posts (alarm BEFORE the cell is opened: prisoner lives, O3 lost, these posts are
# manned until the end). Bond reaches the cell from Y1a (door Y1a/Z1); cover point Z1_cover1 behind the crate at
# the corridor junction sees all four posts (3D LOS, head and chest).
def _fr(a, b): return [f for f in DOORS_ if {f['a'], f['b']} == {a, b}][0]
_t70, _t76, _t75 = _fr('Y1a', 'Z1'), _fr('Z3', 'Z1'), _fr('Z1', 'Z2')
_celldoor = (-1207.5, 0.0, 750.0)
ALARM_SPEC_Z1 = [('Z1_alarm1', (-1160, 715), _celldoor, 'vor der Zellentür (Zelle 3 West), Blick auf die Zelle', 'SA'),
                 ('Z1_alarm2', (-1160, 38), (-1125.0, 0, -150.0), 'in der Tür %s (Y1a/Z1, Z1-Seite), Blick nach Y1a' % _t70['id'], 'SA'),
                 ('Z1_alarm3', (-1385, 75), (-1050.0, 0, 75.0), 'an der Tür %s (Z3/Z1, West), Blick den Gang nach Osten' % _t76['id'], '00'),
                 ('Z1_alarm4', (-1088, 880), (-1125.0, 0, 150.0), 'nahe der Tür %s (Z1/Z2, Nord), Blick den Zellengang hinunter' % _t75['id'], '007')]
_cv = spot('Z1', -1068, 105, clear=14.0, r_max=15, avoid_r=25.0)
if _cv is None: raise SystemExit('Z1 cover point: no spot')
REINF = []
for nm, (x, z), tgt, what, lvl in ALARM_SPEC_Z1:
    p = spot('Z1', x, z, avoid_r=30.0, r_max=25)
    if p is None: raise SystemExit('%s: no spot' % nm)
    v = vis(_cv, {'Z1'}, p)
    REINF.append(xpad(nm, 'Z1', p, hlook(p, tgt), 'alarm_post', 'Z1-Alarmtrupp ab %s: %s' % (lvl, what),
                      dict(level=lvl, vis_head=v[HEAD], vis_chest=v[CHEST], vp_dist=round(math.dist(p, _cv), 1))))
    if not all(v.values()): raise SystemExit('%s not visible from the Z1 cover point %s' % (nm, v))
Z1COVER = xpad('Z1_cover1', 'Z1', _cv, hlook(_cv, (-1125.0, 0, 500.0)), 'cover_view', 'Deckungspunkt hinter der Kiste an der Gangkreuzung (erreichbar über Y1a, Tür %s): LOS auf Z1_alarm1–4' % _t70['id'],
               dict(lum=round(lum_at('Z1', _cv[0], _cv[1], _cv[2]), 2)))
# --- LD7: spawn pads at the bottom of the deep stairwells, out of every camera's sight (no camera in the stairs)
SPAWN = []
for nm, k, (x, z) in (('T4_spawn', 'T4', (-1660, -280)), ('T3_spawn', 'T3', (545, -182))):
    S_ = D['stairs'][k]
    p = spot(k, x, z, y=S_['ybot'], clear=20.0, r_max=30, avoid_r=25.0)
    if p is None: raise SystemExit('%s: no spot' % nm)
    if any(c['room'] == k for c in CAMS): raise SystemExit('%s: camera in the stairwell' % nm)
    door = [f for f in DOORS_ if k in (f['a'], f['b']) and min(f['d']['yfloor'].values()) == S_['ybot']][0]
    SPAWN.append(xpad(nm, k, p, hlook(p, door['c']), 'spawn', 'LD7: Spawn außer Sicht am unteren Ende von %s (Ausgang %s %s/%s)' % (k, door['id'], door['a'], door['b']),
                      dict(exit=door['id'])))
# --- the escape route Z1 -> S1: doors and stairs only, sprint radius 24 BG (walker lateral clearance)
SPRINT = 24.0
def _stair(k, up_from):
    S_ = D['stairs'][k]; x0, zn, dn, L = S_['x0'], S_['zn'], S_['dirn'], S_['L']
    xa, xb = x0+75, x0+245; zf = zn + dn*(L-75); z0 = zn + dn*55
    return [(xb, z0), (xb, zf), (xa, zf), (xa, z0)] if up_from == 'B' else [(xa, z0), (xa, zf), (xb, zf), (xb, z0)]
AMB_SPEC = [   # (id, kneel (x, z), room, rescue grating rooms)
    ('amb1', (-1125.0, -280.0), 'Y1a', 'O7_amb1_grate', 'Wachhalle vor dem Zellentrakt (E-3)'),
    ('amb2', (375.0, 700.0), 'G1', 'O7_amb2_grate', 'Kraftwerkshalle zwischen den Generatoren (E-2)'),
    ('amb3', (60.0, -250.0), 'A3', 'O7_amb3_grate', 'Ladezone der Lagerhalle (E-1)')]
ROUTE_XZ = ([(-1320, 765), (-1125, 765), ('amb1',), (-800, -280), (-800, -75), (470, -75), (545, -110)] + _stair('T3', 'B') +
            [(375, -100), ('amb2',), (100, 840), (100, 975), (-5, 975)] + _stair('T1', 'B') +
            [(-175, 990), (-325, 975), (-325, 60), (-150, 60), (60, -100), ('amb3',), (60, -370), (60, -502), (430, -502)] + _stair('S1', 'B')[:-1] + [(260, -650)])
KN = {a[0]: a[1] for a in AMB_SPEC}
pts = [KN[q[0]] if isinstance(q[0], str) else q for q in ROUTE_XZ]
RALLOW = {RID[k] for k in ('Z1', 'Y1a', 'Y1b', 'T3', 'G1', 'V2', 'T1', 'U6b', 'U5a', 'A3', 'U3b', 'S1')}
y = rooms['Z1']['y']; RP = [(pts[0][0], y, pts[0][1])]; RSEG = []
for i in range(1, len(pts)):
    a, b = RP[-1], pts[i]
    ey, dy = walk_y(a, (b[0], 0, b[1]), RALLOW, clear=SPRINT, step=6.0)
    if ey is None: raise SystemExit('escape route: no sprint-wide walk %s -> %s' % (a, b))
    RP.append((float(b[0]), ey, float(b[1])))
def _turn(i):
    if i == 0 or i == len(RP)-1: return 0.0
    a, b, c = RP[i-1], RP[i], RP[i+1]
    u = (b[0]-a[0], b[2]-a[2]); v = (c[0]-b[0], c[2]-b[2])
    return abs(math.degrees(math.atan2(u[0]*v[1]-u[1]*v[0], u[0]*v[0]+u[1]*v[1])))
TURNS = [_turn(i) for i in range(len(RP))]
if max(TURNS) > 90.0 + 1e-6: raise SystemExit('escape route: turn of %.0f deg' % max(TURNS))
ROUTE = []
for i, p in enumerate(RP):
    k, _ = room_at(p[0], p[2], p[1])
    lk = hlook(p, RP[i+1]) if i+1 < len(RP) else hlook(RP[i-1], p)
    nm = 'O7_route%02d' % (i+1)
    if i == 0: note = 'Start: Gefangener in Zelle 3 West (Z1)'
    elif i == len(RP)-1: note = 'Ziel: oberer Treppenabsatz S1 an der Stock-Tür (Ausgang)'
    else: note = 'Fluchtroute, Knick %.0f°' % TURNS[i]
    ROUTE.append(xpad(nm, k, p, lk, 'route', note, dict(turn=round(TURNS[i], 1), seq=i+1)))
_rl = sum(math.dist(RP[i], RP[i+1]) for i in range(len(RP)-1))
# --- ambush sections
AMB = []
for aid, kn, k, grooms, where in AMB_SPEC:
    i = [j for j, p in enumerate(RP) if abs(p[0]-kn[0]) < 1 and abs(p[2]-kn[1]) < 1][0]
    K_ = RP[i]; prev = RP[i-1]; dirv = hlook(prev, K_)
    run = math.hypot(K_[0]-prev[0], K_[2]-prev[2])
    BR = 140.0*SCALE
    if run < BR - 1e-6: raise SystemExit('%s: only %.1f BG straight before the kneel point' % (aid, run))
    bp = (K_[0]-dirv[0]*BR, 0, K_[2]-dirv[2]*BR)
    by_, bdy = walk_y((bp[0], floor_pt(k, bp[0], bp[2]), bp[2]), K_, {RID[k]}, clear=SPRINT, step=2.0)
    if by_ is None or bdy > 1.0: raise SystemExit('%s: brake run not straight and level (%s, dy %s)' % (aid, by_, bdy))
    e_k = xpad('O7_%s_kneel' % aid, k, K_, dirv, 'kneel', 'Kniepunkt des Gefangenen (SURRENDER_KNEEL, ID 48) = Umzingelungspunkt, %s' % where)
    e_b = xpad('O7_%s_brake' % aid, k, (bp[0], floor_pt(k, bp[0], bp[2]), bp[2]), dirv, 'brake', 'Brems-Ansatzpunkt: 140 cm (75,5 BG) vor dem Kniepunkt, gerade und eben')
    duct, room_, VP = viewpoint(grate_by(grooms))
    ks = {duct, k}
    # Bond unseen from the pads: every sight line pad -> VP runs through the one grating between duct and room (LOS samples
    # are restricted to these two rooms and their openings); the engine's guard sight (chraction.c chrCanSeeBond:
    # stanTestLineUnobstructed with CDTYPE_OBJS) is blocked by the intact grating prop
    if len([g for g in GRATE if {g['a'], g['b']} == ks]) != 1 or any(d_['a'] in ks and d_['b'] in ks for d_ in DOORS_ + OPEN):
        raise SystemExit('%s: viewpoint duct %s joins %s through more than one grating' % (aid, duct, k))
    guards = []
    for j, ang in enumerate((45, 135, 225, 315)):
        for R_ in (130, 120, 145, 110, 155):
            a_ = math.radians(ang); x, z = K_[0] + R_*math.cos(a_), K_[2] + R_*math.sin(a_)
            p = spot(k, x, z, clear=24.0, r_max=0, avoid_r=30.0)
            if not p: continue
            rr = math.hypot(p[0]-K_[0], p[2]-K_[2])
            if not (108 <= rr <= 162): continue
            if not los((p[0], p[1]+HEAD, p[2]), (K_[0], K_[1]+KNEEL, K_[2]), {k}): continue
            v = vis(VP, ks, p)
            if not all(v.values()): continue
            break
        else: raise SystemExit('%s: no surround spot at %d deg' % (aid, ang))
        f2v = hlook(p, VP); f2k = hlook(p, K_)
        off = math.degrees(math.acos(max(-1, min(1, f2v[0]*f2k[0]+f2v[2]*f2k[2]))))
        guards.append(xpad('O7_%s_guard%d' % (aid, j+1), k, p, f2k, 'surround', 'Umzingelung %s, Blick auf den Kniepunkt' % aid,
                           dict(radius=round(rr, 1), vp_dist=round(math.dist(p, VP), 1), vp_angle=round(off, 1))))
    mine = None
    for R_ in (70, 90, 110):
        for ang in range(0, 360, 30):
            x, z = K_[0] + R_*math.cos(math.radians(ang)), K_[2] + R_*math.sin(math.radians(ang))
            p = spot(k, x, z, clear=30.0, r_max=0, avoid_r=30.0)
            if not p: continue
            if max(abs((floor_at(p[0]+30*math.cos(b*math.pi/4), p[2]+30*math.sin(b*math.pi/4), p[1], {RID[k]}, 6) or (0, 1e9))[1]-p[1]) for b in range(8)) > 1.0: continue
            mine = p; break
        if mine: break
    if not mine: raise SystemExit('%s: no flat mine area' % aid)
    e_m = xpad('O7_%s_mine' % aid, k, mine, (0.0, 0.0, 1.0), 'mine', 'Freie ebene Fläche (Radius 30 BG = 56 cm) für eine Timed Mine')
    vk = vis(VP, ks, K_, (HEAD, CHEST, KNEEL))
    if not all(vk.values()): raise SystemExit('%s: kneel point not visible from the viewpoint %s' % (aid, vk))
    dmax = max(math.dist(VP, q['pos']) for q in guards + [e_k])
    if dmax > 15.0*100*SCALE: raise SystemExit('%s: viewpoint %.0f BG away' % (aid, dmax))
    vl = lum_at(duct, VP[0], VP[1], VP[2])
    e_v = xpad('O7_%s_view' % aid, duct, VP, hlook(VP, K_), 'rescue_view', 'Rettungs-Sichtpunkt neben der Schachtöffnung %s (%s über %s)' % (grooms, duct, k),
               dict(grate=grooms, lum=round(vl, 2), dist_max=round(dmax, 1)))
    gp = [q['pos'] for q in guards]
    near_posts = sorted({e['name'] for e in NAMED if e['kind'] in ('wp', 'pad') and e['role'] in ('post', 'patrol', 'guard', 'sniper', 'mg', 'ambush') and e['room'] == k})
    AMB.append(dict(id=aid, room=k, where=where, kneel=e_k['name'], kneel_pos=K_, brake=e_b['name'], brake_pos=e_b['pos'], run_bg=round(run, 1), brake_dy=round(bdy, 2),
                    guards=[q['name'] for q in guards], guard_r=[q['radius'] for q in guards], guard_vp_angle=[q['vp_angle'] for q in guards],
                    mine=e_m['name'], view=e_v['name'], view_pos=VP, grate=e_v['grate'], view_lum=e_v['lum'], view_dist_max=e_v['dist_max'],
                    vis=dict(kneel=vk, guards=[vis(VP, ks, q) for q in gp]), room_posts=near_posts))
# guard posts along the route (within 250 BG of a route segment, same floor)
def _segd(p, a, b):
    ax, az, bx, bz = a[0], a[2], b[0], b[2]; L = (bx-ax)**2+(bz-az)**2
    t = 0 if L < 1e-9 else max(0, min(1, ((p[0]-ax)*(bx-ax)+(p[2]-az)*(bz-az))/L))
    return math.hypot(ax+t*(bx-ax)-p[0], az+t*(bz-az)-p[2])
ROUTE_POSTS = sorted({e['name'] for e in NAMED if e['role'] in ('post', 'patrol', 'guard', 'sniper', 'mg', 'ambush', 'sleeper') and 'pos' in e and e['pos'] is not None
                      and any(_segd(e['pos'], RP[i], RP[i+1]) <= 250 and abs(e['pos'][1]-RP[i][1]) < 60 for i in range(len(RP)-1))})
ROUTE[-1]['alias'] = 'S1_exit'
# --- LD9: surround ring check along the whole route: 4 ring points at 140 cm (75.5 BG) around each route pad,
# rotated in 15 deg steps, a point counts when it has floor with 14 BG clearance and a straight walk to the pad
RING_R = 140.0*SCALE
RING = []
for e in ROUTE:
    p = e['pos']; best = (0, 0)
    for rot in range(0, 90, 15):
        n_ok = 0
        for j in range(4):
            a_ = math.radians(rot + 90*j); x, z = p[0] + RING_R*math.cos(a_), p[2] + RING_R*math.sin(a_)
            f = floor_at(x, z, p[1], RALLOW, 14)
            if f and _clear(x, f[1], z, RALLOW, 14.0) and walk((x, f[1], z), p, RALLOW, clear=8.0) is not None: n_ok += 1
        if n_ok > best[0]: best = (n_ok, rot)
        if n_ok == 4: break
    RING.append(dict(name=e['name'], room=e['room'], ok=best[0], rot=best[1]))
# --- bunk list (the Animation Bot's "lying in the bunk"): lying surface, pad on it (mattress centre), head
# towards the wall end, free floor beside it to stand up (40 x 40 BG next to the long side, walker test)
BUNKS = []
def _bunk(k, typ, x0, x1, z0, z1, top, head, sides):
    y = rooms[k]['y']; cx, cz = (x0+x1)/2, (z0+z1)/2; ok = None
    for sd in sides:   # +-x or +-z of the long side
        if sd in ('+x', '-x'):
            sx = (x1 if sd == '+x' else x0) + (21 if sd == '+x' else -21); pts_ = [(sx, cz-20), (sx, cz+20)]
        else:
            sz = (z1 if sd == '+z' else z0) + (21 if sd == '+z' else -21); pts_ = [(cx-20, sz), (cx+20, sz)]
        f0 = floor_at(pts_[0][0], pts_[0][1], y, {RID[k]}, 6)
        if f0 and walk((pts_[0][0], f0[1], pts_[0][1]), (pts_[1][0], f0[1], pts_[1][1]), {RID[k]}, clear=18.0, step=2.0) is not None:
            ok = (sd, ((pts_[0][0]+pts_[1][0])/2, f0[1], (pts_[0][1]+pts_[1][1])/2)); break
    BUNKS.append(dict(room=k, type=typ, pos=(round(cx, 1), y + top, round(cz, 1)), top_bg=top, top_cm=round(top/SCALE, 1), head=head,
                      standup_side=ok[0] if ok else None, standup_pos=ok[1] if ok else None, standup_ok=ok is not None, rect=(x0, x1, z0, z1), floor=y))
for k, r in rooms.items():
    for f in r.get('fx', []):
        if f[0] == 'bunks' and f[1] == 'z':
            _, plane, c, a0, nb = f; sg = 1 if abs(c - bbox_of(k)[2]) < abs(c - bbox_of(k)[3]) else -1
            for i in range(nb):
                xa = a0 + i*170; z0, z1 = sorted((c, c + sg*134))
                hd = (0.0, 0.0, -float(sg))   # head at the wall end
                _bunk(k, 'Etagenbett unten', xa, xa+62, z0, z1, 32, hd, ('+x', '-x'))
                _bunk(k, 'Etagenbett oben', xa, xa+62, z0, z1, 92, hd, ('+x', '-x'))
        elif f[0] == 'cellbunks':
            south = f[1] if len(f) > 1 else ()
            for ri, (x0, x1, z0, z1) in enumerate(r['rects']):
                if ri < 2 or x1 - x0 < 100: continue
                if ri in south: _bunk(k, 'Zellenpritsche', x0+45, x0+175, z0+6, z0+66, 40, (-1.0, 0.0, 0.0), ('+z',))
                else:
                    xa = x0 + 6 if x0 < -1300 else x1 - 66
                    _bunk(k, 'Zellenpritsche', xa, xa+60, z0+8, z0+138, 40, (0.0, 0.0, -1.0), ('+x',) if x0 < -1300 else ('-x',))
        elif f[0] == 'beds':
            _, plane, c, a0, nb = f
            for i in range(nb):
                u = a0 + i*140; _bunk(k, 'Krankenbett', u, u+66, c, c+130, 40, (0.0, 0.0, -1.0), ('+x', '-x'))
_bc = collections.Counter()
for b_ in BUNKS:
    _bc[b_['room']] += 1; b_['name'] = '%s_bunk%d' % (b_['room'], _bc[b_['room']])
bad = [b_['name'] for b_ in BUNKS if not b_['standup_ok'] and 'oben' not in b_['type']]
if bad: raise SystemExit('bunks without stand-up floor: %s' % bad)
print('bunks %d (stand-up ok %d), ring check: %d/%d route pads with 4 ring points' % (len(BUNKS), sum(b_['standup_ok'] for b_ in BUNKS), sum(1 for q in RING if q['ok'] == 4), len(RING)))
print('O7 route %d pads, %.0f BG (%.0f m), max turn %.0f deg, %d ambush sections, %d guard posts within 250 BG' % (len(RP), _rl, _rl/SCALE/100, max(TURNS), len(AMB), len(ROUTE_POSTS)))
# ====================================================================== outputs
GN = collections.defaultdict(set); GS = collections.defaultdict(set)   # our group -> our groups / stock groups
for a, b in EDGES:
    if GROUP[a] != GROUP[b]: GN[GROUP[a]].add(GROUP[b]); GN[GROUP[b]].add(GROUP[a])
for o, w in STOCKLINK: GS[GROUP[o]].add(SG[w])
NB = collections.defaultdict(set)
for a, b in EDGES: NB[a].add(b); NB[b].add(a)
# GE pathing invariants (init_path_table_links would hang the game on any of these)
for i in range(len(PADS)): assert i not in NB[i] and all(i in NB[j] for j in NB[i])
for g in range(len(GROUPS)): assert g not in GN[g] and all(g in GN[h] for h in GN[g])
for g, G_ in enumerate(GROUPS):   # every group connected inside itself
    seen = {G_['w'][0]}; st = [G_['w'][0]]
    while st:
        u = st.pop()
        for v in NB[u]:
            if GROUP[v] == g and v not in seen: seen.add(v); st.append(v)
    assert len(seen) == len(G_['w']), g
assert not any(PADS[i]['room'] in {RID[k] for k in SHAFT} for i in range(len(PADS))), 'waypoint in a shaft'
# ====================================================================== plan N2.9 pads (standalone start, intro cameras, shaft views)
_have = lambda n: any(e['name'] == n for e in NAMED)
PLANPADS = []; PLANMOVED = {}
def _pp(name, k, pos, look=(0.0, 0.0, 1.0), role='pad', note='', floor=True):
    if _have(name): return
    x, y, z = pos
    if floor:
        f = floor_at(x, z, y, {RID[k]}, 20)
        if not f:      # e.g. the landing under a drop grating: the patch under the hole is the slide, the pad goes to the nearest floor
            for r in range(4, 44, 4):
                c = [(x + r*math.cos(i*math.pi/8), z + r*math.sin(i*math.pi/8)) for i in range(16)]
                c = [(cx, cz) for cx, cz in c if floor_at(cx, cz, y, {RID[k]}, 20) and _edge_margin(cx, cz, y, RID[k]) >= 2.0]
                if c: x, z = min(c, key=lambda q: math.hypot(q[0]-pos[0], q[1]-pos[2])); f = floor_at(x, z, y, {RID[k]}, 20); break
            else: raise SystemExit('plan pad %s: no floor in %s at %s' % (name, k, pos))
            PLANMOVED[name] = (round(x, 1), round(z, 1))
        y = f[1]
        PLANPADS.append(xpad(name, k, (x, y, z), look, role, note))
    else:   # camera position in the air: a plain pad record above the floor (no off-edge shift needed for the look-from point)
        XPADS.append(dict(pos=(x, y, z), room=RID[k], look=tuple(look)))
        e = dict(name=name, room=k, kind='pad', role=role, alias='', note=note, at=None, pos=(x, y, z), moved=0.0, xpad=len(XPADS)-1, look=tuple(look))
        NAMED.append(e); PLANPADS.append(e)
_pp('S3_start', 'S3K', (-1900, 340, 1035), (0.0, 0.0, -1.0), 'start', 'Bond-Start am Seilfuß, Blick zum Turmgitter')
_pp('S3_rope_foot', 'S3K', (-1900, 340, 1058), role='anchor', note='Seilfuß (Bodenkontakt, Seilring)')
_pp('S3_rope_top', 'S3K', (-1900, 692, 1131), role='pad', note='Seil-Anker auf der Felskrone (Rand)', floor=False)
_pp('S3_smoker', 'S3K', (-1790, 340, 740), (0.344, 0.0, -0.939), 'post', 'rauchende Wache (00/007), Blick weg vom Seil')
_pp('S3_tower_drop', 'S3T', (-1900, 258, 800), (1.0, 0.0, 0.0), 'pad', 'Boden Turmschacht nach dem Fall (82 BG)')
_pp('S3_hub', 'S3K', (-1900, 340, 950), role='search', note='Kessel-Mitte (kein Wegnetz, nur Suchpunkt)')
for nm, k, pos, lk, note in (('B3_icam0', 'S3K', (-1780, 430, 900), (-0.656, -0.164, 0.738), 'Bond am Seil'),
                             ('B3_icam0b', 'S3K', (-1900, 420, 920), (0.0, -0.542, -0.84), 'Turmgitter von außen'),
                             ('B3_icam1', 'S3T', (-1890, 287, 780), (1.0, 0.0, 0.0), 'Turmschacht unten, Blick in den Kriechschacht'),
                             ('B3_icam2', 'D0a', (-1838, 287, 780), (1.0, 0.0, 0.0), 'Schachtmund Ostwand Turm'),
                             ('B3_icam4', 'D0k', (-1760, 287, 740), (0.8, -0.6, 0.0), 'Blick durch W1_grate_obs'),
                             ('B3_icam5', 'D0b', (-1720, 287, 640), (0.0, 0.0, -1.0), 'Kurve Südast'),
                             ('B3_icam6', 'D0b', (-1720, 287, 600), (0.0, -0.05, -0.999), 'über Wand W1/W4'),
                             ('B3_icam7', 'D0b', (-1720, 287, 550), (0.0, -0.77, -0.638), 'Blick auf W4_grate_exit')):
    _pp(nm, k, pos, lk, 'intro_cam', note, floor=False)
for nm, pos, lk, role in (('W1_talk1', (-1590, 93, 700), (0.0, 0.0, 1.0), 'post'), ('W1_talk2', (-1590, 93, 780), (0.0, 0.0, -1.0), 'post'),
                          ('W1_round1', (-1560, 93, 650), (-0.138, 0.0, 0.99), 'patrol'), ('W1_round2', (-1585, 93, 830), (-1.0, 0.0, 0.0), 'patrol'),
                          ('W1_round3', (-1650, 93, 830), (-0.968, 0.0, -0.25), 'patrol'), ('W1_round4', (-1650, 93, 650), (1.0, 0.0, 0.0), 'patrol')):
    _pp(nm, 'W1', pos, lk, role, 'Startgruppe W1')
_pp('W1_view', 'D0k', (-1764, 258, 737.5), (0.8, -0.6, 0.0), 'view', 'Bond geduckt am Beobachtungsgitter')
_pp('W4_drop', 'W4', (-1720, 93, 520), (0.6, 0.0, 0.8), 'landing', 'Landepunkt unter W4_grate_exit (Schneehaufen)')
_pp('W4_cover', 'W4', (-1660, 93, 560), (0.6, 0.0, 0.8), 'cover', 'Deckung vor der W4-Tür')
_pp('Z1_view_a', 'D6c', (-1016, -1063, 55), (-0.82, -0.58, 0.0), 'view', 'Bond geduckt neben der Öffnung Z1_grate_a')
_pp('Z1_view_b', 'D6d', (-1150, -1063, 571), (0.08, -0.61, 0.79), 'view', 'Bond geduckt neben der Öffnung Z1_grate_b')
_pp('Z1_mine_a', 'D6c', (-1005, -1063, 107), role='mine', note='Mine-Landepunkt im Schacht')
_pp('Z1_mine_b', 'D6d', (-1098, -1063, 560), role='mine', note='Mine-Landepunkt im Schacht')
_pp('O7_amb1_mine_up', 'D6', (-1128, -1095, -489), role='mine', note='Mine-Landepunkt im Schacht (amb1)')
_pp('O7_amb2_mine_up', 'D4a', (-49, -453, 840), role='mine', note='Mine-Landepunkt im Schacht (amb2)')
_pp('O7_amb3_mine_up', 'D2', (-219, -153, -247.5), role='mine', note='Mine-Landepunkt im Schacht (amb3)')
# ====================================================================== (G) idle anchors at furniture (Animation Bot)
_fx = {(f['kind'], f['room']): f for f in D['meta'].get('fixtures', []) if f['kind'] in ('counter', 'lockers', 'maptable')}
IDLE = [IDLE_B1]
_wb = _fx[('counter', 'G9')]   # workshop counter along the north wall z 1800, front at z 1750
p = spot('G9', (_wb['a'][0]+_wb['a'][1])/2, _wb['c'] - _wb['side']*-1*0 - 50 - 24, clear=20.0, r_max=30, avoid_r=25.0)
if not p: raise SystemExit('idle: no workbench spot')
IDLE.append(xpad('G9_workbench', 'G9', p, (0.0, 0.0, 1.0), 'idle', 'Werkbank (Werkstatt G9): Gewehr putzen/durchladen, Blick auf die Arbeitsfläche',
                 dict(idle='workbench', surface_top=round(rooms['G9']['y'] + _wb['top'], 1), surface_h=_wb['top'], front_plane='z=%.0f' % (_wb['c'] - _wb['depth']))))
_lk = _fx[('lockers', 'W1')]   # lockers on the east wall x -1509, fronts at x -1543, doors 34 wide
_lz = (_lk['a'][0] + _lk['a'][1])/2 + 18
p = spot('W1', _lk['c'] - _lk['depth'] - 26, _lz, clear=14.0, r_max=20, avoid_r=20.0)
if not p: raise SystemExit('idle: no W1 locker spot')
IDLE.append(xpad('W1_locker', 'W1', p, (1.0, 0.0, 0.0), 'idle', 'W1-Spind: kramen; Spindtür Scharnier links (Süd, -z), öffnet nach außen zur Wache hin, schwenkt nach Süden',
                 dict(idle='locker', surface_top=round(rooms['W1']['y'] + _lk['top'], 1), locker_top_h=_lk['top'], front_plane='x=%.0f' % (_lk['c'] - _lk['depth']),
                      hinge='left (south edge, -z, seen from the guard)', door_opens='outward towards -x, swinging to the south (-z)', door_w=_lk['door_w'])))
p = spot('W2', -1900, 848, clear=14.0, r_max=25, avoid_r=20.0)
if not p: raise SystemExit('idle: no cold corner spot')
IDLE.append(xpad('W2_coldcorner', 'W2', p, (1.0, 0.0, 0.0), 'idle', 'kalte Ecke unter dem Ansaugturm (Kessel-Eingang, W2 Nordwand): Händereiben, Blick zur W1-Tür',
                 dict(idle='cold_corner')))
_k1d = sorted([f for f in DOORS_ if 'K1' in (f['a'], f['b'])], key=lambda f: f['c'][2])[0]
_k1o = _k1d['b'] if _k1d['a'] == 'K1' else _k1d['a']
_q = PADS[_k1d['wp'][0 if _k1d['a'] == _k1o else 1]]['pos']    # the door waypoint on the corridor side
p = spot(_k1o, _q[0], _q[2], clear=14.0, r_max=45, avoid_r=16.0)
if not p: raise SystemExit('idle: no spot in front of K1')
IDLE.append(xpad('K1_front', _k1o, p, hlook(p, _k1d['c']), 'idle', 'vor der Mannschaftsunterkunft K1 (Tür %s, %s-Seite), Blick zur Tür' % (_k1d['id'], _k1o),
                 dict(idle='k1_front', door=_k1d['id'])))
# ====================================================================== (J) cover pads for 007 guards: MG spots behind a real fixture
def _cover_h(k, p, q):
    best = 0.0
    for (a, b) in OCC[k]:
        for i in range(1, 21):
            t = i/20*min(1.0, 90.0/max(1.0, math.hypot(q[0]-p[0], q[2]-p[2])))
            sx, sz = p[0]+(q[0]-p[0])*t, p[2]+(q[2]-p[2])*t
            if a[0] < sx < b[0] and a[2] < sz < b[2] and a[1] <= p[1]+35 < b[1]: best = max(best, b[1]-p[1])
    return best
COVER = []; _used = set()
for e in MG:
    if not e.get('cover') or e['room'] in _used or len(COVER) >= 8: continue
    fr = [f for f in DOORS_ + OPEN if f['id'] == e['frame']][0]
    h = _cover_h(e['room'], e['pos'], fr['c'])
    if h < 30: continue
    _used.add(e['room'])
    if e['room'] == 'D1' and _free_r(*e['pos']) < 30:
        # NPC review 12.11.: B3_cover_D1 (= the D1 MG nest pad) stood 3 BG off the cover block -> >= 30 BG free floor around,
        # same cover height (the block between the pad and the door frame stays the same), the MG pad moves with it
        _h0 = h; _fc = fr['c']
        q = _nudge(e['room'], e['pos'], 30.0, keep=lambda q: abs(_cover_h(e['room'], q, _fc) - _h0) < 0.5)
        e['pos'] = q; XPADS[e['xpad']]['pos'] = q; e['look'] = hlook(q, fr['c']); XPADS[e['xpad']]['look'] = tuple(e['look']); h = _cover_h(e['room'], q, fr['c'])
    COVER.append(xpad('B3_cover_%s' % e['room'], e['room'], (e['pos'][0], e['pos'][1], e['pos'][2]), e['look'], 'cover',
                      'Deckung hinter Einbau (%.0f BG hoch) mit Blick auf %s' % (h, fr['id']), dict(cover_h=round(h, 1), stance='crouched' if h < 85 else 'standing',
                      frame=fr['id'])))
# NPC v8.3.2 (12.11.): B3_cover_A1 sat on the old MG spot, 14 BG in front of A1_mg2 at its runtime position (570, 640;
# kB3V8PadMoves). New spot: >= 60 BG from (570, 640), crouched behind the crate stack (cover 30..85 BG high between the
# pad and A1_grate_exit, block <= 30 BG away), sight over it onto the exit, 24 BG free floor, 30 BG from every other pad.
A1_MG2_RUNTIME = (570.0, -420.0, 640.0)
_ca = next((e for e in COVER if e['name'] == 'B3_cover_A1'), None)
if _ca is not None:
    _ex = next(g for g in GRATE if g['id'] == 'A1_grate_exit')['pos']; _old = tuple(_ca['pos']); _cands = []
    _oth = [q for q in ALLPADS() if math.dist((q[0], q[2]), (_old[0], _old[2])) > 0.5 and abs(q[1] - _old[1]) < 60]
    for gx in range(210, 700, 4):
        for gz in range(505, 900, 4):
            q = (float(gx), _old[1], float(gz))
            if math.dist((gx, gz), (A1_MG2_RUNTIME[0], A1_MG2_RUNTIME[2])) < 60 or not floor_at(gx, gz, q[1], {RID['A1']}, 14): continue
            if _edge_margin(gx, gz, q[1], RID['A1']) < 2.0 or min(math.dist((gx, gz), (o[0], o[2])) for o in _oth) < 30: continue
            h = _cover_h('A1', q, _ex)
            if not (30.0 <= h <= 85.0): continue
            dblk = min(max(a[0] - gx, gx - b[0], a[2] - gz, gz - b[2], 0.0) for a, b in OCC['A1'])
            if dblk > 30.0 or _free_r(*q, 30) < 24.0: continue
            _cands.append((dblk + 0.05*math.dist((gx, gz), (_ex[0], _ex[2])), q, h))
    if not _cands: raise SystemExit('B3_cover_A1: no cover spot')
    _, q, h = min(_cands)
    _ca['pos'] = q; XPADS[_ca['xpad']]['pos'] = q; _ca['look'] = hlook(q, _ex); XPADS[_ca['xpad']]['look'] = tuple(_ca['look'])
    _ca.update(cover_h=round(h, 1), stance='crouched' if h < 85 else 'standing', frame='A1_grate_exit',
               note='Deckung hinter dem Kistenstapel (%.0f BG hoch) mit Blick auf A1_grate_exit (v8.3.2: weg vom MG-Platz)' % h)
    print('B3_cover_A1 %s -> %s (%.1f BG from A1_mg2 runtime, cover %.0f, look %s, free %.0f)' % (_old, q, math.dist((q[0], q[2]), (570, 640)), h, _ca['look'], _free_r(*q, 40)))
print('plan pads %d (moved %s), idle anchors %d, cover pads %d' % (len(PLANPADS), PLANMOVED, len(IDLE), len(COVER)))
if len(COVER) < 6: raise SystemExit('only %d cover pads' % len(COVER))
# ====================================================================== bolts: 4 PROP_HATCHBOLT per grating on Bond's side, 5 BG in from the corners
BOLTS = []
def _drawn_floor(k, x, z, ytop):
    """Highest upward-facing drawn triangle of room k under (x, z) below ytop (BG), -inf if none."""
    best = -1e9
    for t in D['infos'][k]['mesh'].t:
        if t['n'][1] < 0.7: continue
        a, b, c = [np.array(v[:3], float) for v in t['v']]
        d = (b[2]-c[2])*(a[0]-c[0]) + (c[0]-b[0])*(a[2]-c[2])
        if abs(d) < 1e-9: continue
        l1 = ((b[2]-c[2])*(x-c[0]) + (c[0]-b[0])*(z-c[2]))/d; l2 = ((c[2]-a[2])*(x-c[0]) + (a[0]-c[0])*(z-c[2]))/d; l3 = 1-l1-l2
        if min(l1, l2, l3) < -1e-6: continue
        y = l1*a[1] + l2*b[1] + l3*c[1]
        if y < ytop and y > best: best = y
    return best
for gi, g in enumerate(GRATE):
    x, y, z = g['pos']
    if g['kind'] == 'ceil':
        x0, x1, z0, z1 = g['rect']; yb = g['yf'] + 1.0
        cs = [(x0+5, z0+5), (x1-5, z0+5), (x1-5, z1-5), (x0+5, z1-5)]
        P = [(cx, yb, cz) for cx, cz in cs]
    else:
        ia = 0 if g['axis'] == 'x' else 2; bs = bbox_of(g['bond']); cb = ((bs[0]+bs[1])/2, (bs[2]+bs[3])/2)[0 if ia == 0 else 1]
        off = g['c'] + (1.0 if cb > g['c'] else -1.0)
        y0, y1 = g['y'] + 5, g['y'] + g['h'] - 5; m0, m1 = g['mid'] - g['w']/2 + 5, g['mid'] + g['w']/2 - 5
        P = [(off, y0, m0), (off, y0, m1), (off, y1, m1), (off, y1, m0)] if ia == 0 else [(m0, y0, off), (m1, y0, off), (m1, y1, off), (m0, y1, off)]
        # bug review: on a stair wall a tread can cover a lower corner of the opening (D1_grate_in: the strip-B step
        # at -175 covers z -252..-244 of the -183 sill) -> lower bolts 5 BG above the drawn floor in front of them
        side = 1.0 if cb > g['c'] else -1.0
        P = [(q[0], max(q[1], _drawn_floor(g['bond'], q[0] + (side*4 if ia == 0 else 0), q[2] + (side*4 if ia == 2 else 0), g['y'] + g['h']) + 5), q[2]) for q in P]
    for j, q in enumerate(P):
        BOLTS.append(dict(name='%s_bolt%d' % (g['id'], j+1), grate=g['id'], grate_idx=gi, pos=tuple(round(v, 1) for v in q), room=g['bond'], obj=119,
                          model='PROP_HATCHBOLT'))
print('bolts %d' % len(BOLTS))
# ------------------------------------------------------------------ names (NPC bot lookup: portBunker3PadByName etc.)
NAMEKIND = {'wp': 0, 'pad': 1, 'cam': 2, 'alarm': 3, 'grate': 4, 'seat': 5, 'hidden': 6, 'bunk': 7, 'bolt': 8}
# v8.2 (NPC bot: guard pads are not the designer's to move): the moved exit gratings changed the automatic nudges of these
# guard pads; they stay at their 69a3545 positions (all >= 150 BG floor distance from the new exits), >= 2 BG off tile edges
PIN_69A3545 = {'M7_guard2': (-1012.1, -420.0, 2252.1), 'Y2_guard2': (-1842.7, -1260.0, 657.3)}
for e in NAMED:
    if e['name'] not in PIN_69A3545 or e.get('xpad') is None: continue
    q = tuple(off_edges(PIN_69A3545[e['name']], RID[e['room']]))
    lk = e.get('look') or (0.0, 0.0, 1.0); tgt = (e['pos'][0] + lk[0]*300, 0, e['pos'][2] + lk[2]*300)
    e['pos'] = q; XPADS[e['xpad']]['pos'] = q; e['look'] = hlook(q, tgt); XPADS[e['xpad']]['look'] = tuple(e['look'])
# (appended as the LAST plain pad so every existing pad index stays stable)
# NPC v8.3 / Animation Bot 67/68 (LIGHTER_GIVE / LIGHTER_TAKE): the taker stands at offset (-6.47, 0, 33.44) BG in the giver's
# local frame (local +z = giver look, local +x = (look.z, 0, -look.x)), turned 180 deg (look = -giver look). Giver = W1_talk1 (live).
_gv = next(e for e in NAMED if e['name'] == 'W1_talk1'); _f = _gv['look']; _ox, _oz = -6.47, 33.44
_tp = (round(float(_gv['pos'][0] + _ox*_f[2] + _oz*_f[0]), 2), float(_gv['pos'][1]), round(float(_gv['pos'][2] - _ox*_f[0] + _oz*_f[2]), 2))
_tf = floor_at(_tp[0], _tp[2], _tp[1], None, 20)
if not _tf: raise SystemExit('lightgive taker: no floor at %s' % (_tp,))
_tk = rname(_tf[0].room) if isinstance(_tf[0].room, int) else _tf[0].room
_pp('%s_lightgive_taker' % _tk, _tk, _tp, (0.0 - _f[0] + 0.0, 0.0, 0.0 - _f[2]), 'idle', 'Nehmer beim Feuer-Geben (Anim 68), Geber W1_talk1 (Anim 67), Offset (-6.47, 0, 33.44) im Geber-Rahmen, 180 Grad gedreht')
_tke = next(e for e in NAMED if e['name'] == '%s_lightgive_taker' % _tk)
print('lightgive taker %s at %s (computed %s, moved %.2f BG, free %.0f BG), look %s' % (_tke['name'], _tke['pos'], tuple(round(v, 2) for v in _tp),
      math.dist((_tke['pos'][0], _tke['pos'][2]), (_tp[0], _tp[2])), _free_r(*_tke['pos'], 40), _tke['look']))
NAMES = []   # dict(name, kind, idx, room, pos, role, alias, note)
_wpname = {e['pad']: e for e in NAMED if e['kind'] == 'wp'}
_cnt = collections.Counter()
for i, p in enumerate(PADS):
    k = rname(p['room'])
    if i in _wpname:
        e = _wpname[i]; NAMES.append(dict(name=e['name'], kind='wp', idx=i, room=k, pos=p['pos'], role=e['role'], alias=e['alias'], note=e['note']))
        if e['at'] != 'hub': continue
    if p['role'] in ('door', 'pass'): nm = '%s_%s' % (k, p['frame'])
    elif p['role'] == 'hub': nm = '%s_hub' % k
    elif k == 'O2' and p['pos'][1] > 0: _cnt[(k, 'gallery')] += 1; nm = '%s_gallery%d' % (k, _cnt[(k, 'gallery')])
    elif p['role'] == 'path': _cnt[(k, 'path')] += 1; nm = '%s_path%d' % (k, _cnt[(k, 'path')])
    else: continue
    NAMES.append(dict(name=nm, kind='wp', idx=i, room=k, pos=p['pos'], role=p['role'], alias='', note=''))
# NPC v8.2: stable names for the NPC standing / patrol spots that sit on anonymous path waypoints (Raum_pathN is renumbered
# whenever the waypoint graph changes). Each is an alias row on the waypoint at exactly this spot (<= 1 BG); if the graph
# ever moves the spot, setupgen stops here instead of silently pointing the name somewhere else.
NPC_STAND = [('M1_npc1', 'M1', -1680, 1510), ('L1_npc1', 'L1', 760, 1643), ('V1_npc1', 'V1', 95, 2350), ('V1_npc2', 'V1', 135, 2310),
             ('G1_npc1', 'G1', 527, 470), ('G2_npc1', 'G2', 1143, 480), ('G5_npc1', 'G5', -885, 1860), ('G5_npc2', 'G5', -805, 1860),
             ('G5_npc3', 'G5', -565, 1860), ('G8_npc1', 'G8', -1495, 830), ('G8_npc2', 'G8', -1495, 1190), ('G8_npc3', 'G8', -535, 1030),
             ('G8_npc4', 'G8', -615, 1230), ('G8_npc5', 'G8', -815, 1313), ('Z2_npc1', 'Z2', -1145, 973), ('A4_npc1', 'A4', -105, 60),
             ('B1_npc1', 'B1', 385, 730)]
STAND_MAP = []
for al, k, x, z in NPC_STAND:
    c = [n for n in NAMES if n['kind'] == 'wp' and n['room'] == k and math.hypot(n['pos'][0]-x, n['pos'][2]-z) <= 1.0]
    if len(c) != 1: raise SystemExit('NPC stand %s: %d waypoints within 1 BG of %s (%s, %s)' % (al, len(c), k, x, z))
    if c[0]['alias']: raise SystemExit('NPC stand %s: %s already has alias %s' % (al, c[0]['name'], c[0]['alias']))
    c[0]['alias'] = al; STAND_MAP.append((al, c[0]['name'], c[0]['idx']))
print('NPC stand names: %s' % ', '.join('%s=%s(%d)' % t for t in STAND_MAP))
for e in NAMED:
    if e['kind'] == 'pad': NAMES.append(dict(name=e['name'], kind='pad', idx=e['xpad'], room=e['room'], pos=e['pos'], role=e['role'], alias=e['alias'], note=e['note']))
for i, c in enumerate(CAMS): NAMES.append(dict(name=c['id'], kind='cam', idx=i, room=c['room'], pos=c['mount'], role='camera', alias='', note=''))
for i, a_ in enumerate(ALARMS): NAMES.append(dict(name=a_['id'], kind='alarm', idx=i, room=a_['room'], pos=a_['pos'], role='alarm', alias='', note=''))
for i, g in enumerate(GRATE): NAMES.append(dict(name=g['id'], kind='grate', idx=i, room=g['a'], pos=g['pos'], role='grate', alias='', note=g['role']))
for i, b_ in enumerate(BOLTS): NAMES.append(dict(name=b_['name'], kind='bolt', idx=i, room=b_['room'], pos=b_['pos'], role='bolt', alias='', note='PROP_HATCHBOLT -> %s' % b_['grate']))
for i, s_ in enumerate(SEATS): NAMES.append(dict(name=s_['name'], kind='seat', idx=i, room=s_['room'], pos=s_['pos'], role='seat', alias='', note=s_['type']))
for i, b_ in enumerate(BUNKS): NAMES.append(dict(name=b_['name'], kind='bunk', idx=i, room=b_['room'], pos=b_['pos'], role='bunk', alias='', note=b_['type']))
for i, h_ in enumerate(HIDDEN): NAMES.append(dict(name=h_['id'], kind='hidden', idx=i, room='%s/%s' % (h_['a'], h_['b']), pos=h_['pos'], role='hidden', alias='', note=h_['why_de']))
_all = [n['name'] for n in NAMES] + [n['alias'] for n in NAMES if n['alias']]
assert len(_all) == len(set(_all)), [x for x in _all if _all.count(x) > 1][:5]
assert all(len(x) < 32 for x in _all)
print('names %d (+%d aliases)' % (len(NAMES), sum(1 for n in NAMES if n['alias'])))
# Waypoint posts (role=post): facings from NPC plan v3, computed from live pad positions (not hardcoded).
# Target is a name, a tuple of names (look at their midpoint), 'away:NAME' (that pad is behind), or a vector.
_POS = {n['name']: n['pos'] for n in NAMES}
def _face(src, tgt):
    if isinstance(tgt, str) and tgt.startswith('away:'):
        return hlook(_POS[tgt[5:]], src)
    if isinstance(tgt, str) and tgt.startswith('door:') and '|' in tgt:   # 'door:ID|NAME|deg': door look turned deg (x/z) away from pad NAME
        d_, nm_, dg_ = tgt.split('|'); lx, _, lz = _face(src, d_); g = _POS[nm_]; gx, gz = g[0] - src[0], g[2] - src[2]
        sg_ = -1.0 if lx*gz - lz*gx > 0 else 1.0; a_ = math.radians(float(dg_))*sg_
        return (round(lx*math.cos(a_) - lz*math.sin(a_), 4), 0.0, round(lx*math.sin(a_) + lz*math.cos(a_), 4))
    if isinstance(tgt, str) and tgt.startswith('door:'):   # unit vector (x/z) to the door frame centre, read live from DOORS_
        f = next(f for f in DOORS_ if f['id'] == tgt[5:]); return hlook(src, f['c'])
    if isinstance(tgt, str):
        return hlook(src, _POS[tgt])
    if isinstance(tgt, (list, tuple)) and tgt and isinstance(tgt[0], str):
        ps = [_POS[k] for k in tgt]
        mid = (sum(q[0] for q in ps)/len(ps), sum(q[1] for q in ps)/len(ps), sum(q[2] for q in ps)/len(ps))
        return hlook(src, mid)
    return (round(float(tgt[0]), 4), round(float(tgt[1]), 4), round(float(tgt[2]), 4))
# L1_post1: 4 s look into L2 through door T40 (L2/L1). The others: plan v3 names a facing for that post.
def _dpads(k, other=None):   # names of room k's door waypoints (optionally only the door to `other`)
    return tuple('%s_%s' % (k, f['id']) for f in DOORS_ if k in (f['a'], f['b']) and (other is None or other in (f['a'], f['b'])) and '%s_%s' % (k, f['id']) in _POS)
WP_POST_LOOK = [
    ('L1_post1', _dpads('L1', 'L2')),        # Blick in L2 (Tür L1/L2)
    ('K1_sleeper3', (0.0, 0.0, 1.0)),        # NPC review 12.11.: parallel to K1_bunk5 (head end +z)
    ('W1_post2', _dpads('W1')),              # Blick auf die W1-Türen
    ('M7_post1', (0.788, 0.0, 0.616)),   # NPC 12.11.: 38 deg in x/z: grate ~121 deg off (outside the +-110 deg guard sight, chraction.c), T39 ~58 deg;   # NPC 12.11. variant B: T39 24 deg off the look, the grate turned away to the side;                # NPC v8.3.2: guards the room, looks at door M7_T39 (centre live); M7_grate_exit behind him (Bond sneaks up from behind)
    ('L3_post1', _dpads('L3')),              # Blick zu den L3-Türen, L3_grate_exit im Rücken
    ('G2_post1', 'away:G2_grate_obs'),       # G2_grate_obs im Rücken
    ('Z3_post1', _dpads('Z3')),
    ('Z3_post2', _dpads('Z3')),
    ('G5_post1', 'away:G5_grate_exit'),      # plan N2.6: look vectors for G5_post1 / A1_post1 away from the exit grates
    ('A1_post1', 'away:A1_grate_exit'),
]
_NAMED_BY = {e['name']: e for e in NAMED}
for nm, tgt in WP_POST_LOOK:
    if nm not in _POS or nm not in _NAMED_BY: raise SystemExit('post look: %s not a named waypoint' % nm)
    if isinstance(tgt, tuple) and not tgt: raise SystemExit('post look %s: no door pads' % nm)
    e = _NAMED_BY[nm]; lk = _face(e['pos'], tgt); e['look'] = lk
    if 'pad' in e: PADS[e['pad']]['look'] = lk
print('post looks %d (%s)' % (len(WP_POST_LOOK), ', '.join('%s=%s' % (n, _NAMED_BY[n]['look']) for n, _ in WP_POST_LOOK)))
def r1(v): return round(float(v), 1)
def frame_json(f):
    d = f['d']; x, y, z = f['c']; cy = y + f['h']/2
    out = dict(id=f['id'], kind='grate' if f['grate'] else 'door', a=f['a'], b=f['b'], a_id=rid(f['a']), b_id=rid(f['b']),
               center_bg=[r1(x), r1(cy), r1(z)], center_world=[r1(x/SCALE), r1(cy/SCALE), r1(z/SCALE)], floor_bg=r1(y),
               width=r1(f['w']), height=r1(f['h']), normal=f['n'], plane=d['axis'] + '=' + str(r1(d['c'])),
               stock_wall=f['stock'] is not None)
    if not f['grate']:
        nl = d.get('leaves', 2)
        out.update(model='PROP_SEV_DOOR4_WIND (138) x%d' % nl if nl else 'keine (Durchgang)', template_props=list(TPL), resized=False,
                   n_leaves=nl, lidx=d.get('lidx'), cut=d.get('cut'),
                   leaves=[dict(pos=[r1(v) for v in L['pos']], up=list(L['up'])) for L in leaves(f)], waypoints=f['wp'])
    else: out.update(model='PROP_HATCHSEVX (295) StandardProp, shootable')
    return out
KEYDOORS = {   # suggestions (not set at runtime: keyflags 0 everywhere, the NPC bot owns keys and objectives)
    'Z1': 'Zellentrakt: Y1a->Z1 und Z3->Z1 verschlossen, Schlüssel (Key 0x04, stock Bunker-2-Zellenschlüssel-Stil) beim Wachhabenden in Z3',
    'B1': 'Kommandobunker: D1->B1 verschlossen, Schlüsselkarte im Archiv A4 oder beim Offizier in G6',
    'A1': 'Waffenkammer: U6b->A1 und A3->A1 verschlossen, Schlüssel in der Wachstube W1 (Spind)'}
for f in DOORS_:
    for k in (f['a'], f['b']):
        if k in KEYDOORS and not (f['a'] in KEYDOORS and f['b'] in KEYDOORS): f.setdefault('key', KEYDOORS[k])
out = dict(scale=SCALE, template_pair=list(TPL), template_fields={k: tA[k] for k in ('obj', 'flags', 'flags2', 'doorType', 'doorFlags', 'maxFrac', 'perimFrac', 'accel', 'decel', 'maxSpeed', 'autoClose', 'sound')},
           leaf_bbox=BBOX_LEAF, stock_doors=stock_door_sizes(),
           frames=[dict(frame_json(f), **({'key_suggestion': f['key']} if f.get('key') else {})) for f in FR],
           passages=[dict(id=f['id'], a=f['a'], b=f['b'], waypoints=f['wp']) for f in OPEN],
           pads=[dict(pos=list(p['pos']), room=p['room'], role=p['role'], frame=p['frame'], look=list(p['look'])) for p in PADS],
           nb=[sorted(NB[i]) for i in range(len(PADS))], group_of=[GROUP[i] for i in range(len(PADS))],
           groups=[dict(room=G_['room'], w=G_['w'], n=sorted(GN[g]), stock_n=sorted(GS[g])) for g, G_ in enumerate(GROUPS)],
           stocklinks=[dict(ours=o, stock_wp=w, stock_pad=SWP[w]['pad'], stock_pad_pos=SP[SWP[w]['pad']][:3], stock_group=SG[w]) for o, w in STOCKLINK],
           cams=CAMS, alarms=ALARMS, grates=GRATE, bolts=BOLTS, hub=HUB, idle=[e['name'] for e in IDLE], cover=[e['name'] for e in COVER], planmoved=PLANMOVED,
           named=[{k_: v for k_, v in e.items() if k_ != 'at'} for e in NAMED], xpads=XPADS, seats=SEATS, names=NAMES,
           hidden=HIDDEN, bunks=BUNKS, ring=RING, spawn=[e['name'] for e in SPAWN], z1cover=Z1COVER['name'], route=[e['name'] for e in ROUTE], route_len=_rl, ambush=AMB, route_posts=ROUTE_POSTS, reinforce=[e['name'] for e in REINF])
def J(o):
    if isinstance(o, dict): return {str(k): J(v) for k, v in o.items()}
    if isinstance(o, (list, tuple)): return [J(v) for v in o]
    if isinstance(o, (float, np.floating)): return round(float(o), 2)
    if isinstance(o, (np.integer,)): return int(o)
    if isinstance(o, np.bool_): return bool(o)
    return o
sj = J(out)
_wp_look = {n for n, _ in WP_POST_LOOK}
for e in NAMED:
    if e['name'] in _wp_look:
        lk = [round(float(v), 4) for v in e['look']]
        if 'pad' in e: sj['pads'][e['pad']]['look'] = lk
        for ne in sj['named']:
            if ne.get('name') == e['name']: ne['look'] = lk
json.dump(sj, open(HERE/'build'/'setup.json', 'w'), indent=None, separators=(',', ':'), sort_keys=True)
tj = J(dict(note='Bunker 3 door frames (Entwurf offline, NICHT im Spiel getestet). BG units = raw setup units; world = BG / %.8f.' % SCALE,
            stock_doors=out['stock_doors'], frames=out['frames']))
json.dump(tj, open(HERE/'docs'/'tueren.json', 'w'), indent=1, ensure_ascii=False, sort_keys=True)
_LOOK = {e['name']: e['look'] for e in NAMED if e.get('look')}
_LOOK.update({s_['name']: s_['look'] for s_ in SEATS}); _LOOK.update({b_['name']: b_['head'] for b_ in BUNKS})
nj = J(dict(note='Bunker 3 names for the NPC bot (Entwurf offline, NICHT im Spiel getestet). Lookup at runtime: port_bunker3.h '
                 'portBunker3PadByName(name) / portBunker3WaypointByName(name) (live ids, -1 when not live). idx = Bunker-3 index of its kind. '
                 'BG units = raw setup units; world = BG / %.8f; 100 world = 1 m.' % SCALE,
            kinds={'wp': 'waypoint pad (path network)', 'pad': 'plain pad (objective, pickup, secret)', 'cam': 'camera mount bound pad',
                   'alarm': 'alarm bound pad', 'grate': 'vent grating bound pad', 'seat': 'seat pad (on the seat surface, look = facing)',
                   'hidden': 'hidden wall leaf bound pad (PROP_ARCHSECDOOR1)', 'bunk': 'bunk pad (on the lying surface, look = head direction)',
                   'bolt': 'PROP_HATCHBOLT (obj 119) bound pad, 4 per grating on Bond\'s side; shooting all 4 opens the grating (LockDoor, as Train)'},
            names=[dict(name=n['name'], kind=n['kind'], idx=n['idx'], room=n['room'], pos_bg=[r1(v) for v in n['pos']], role=n['role'],
                        **({'alias': n['alias']} if n['alias'] else {}), **({'note': n['note']} if n['note'] else {}),
                        **({'look': list(_LOOK[n['name']])} if n['name'] in _LOOK else {})) for n in NAMES],
            seats=SEATS, bunks=BUNKS, ambush=AMB, route=[e['name'] for e in ROUTE], reinforce=[e['name'] for e in REINF]))
for n in nj['names']:
    if n['name'] in _wp_look:
        n['look'] = [round(float(v), 4) for v in _LOOK[n['name']]]
# NPC review 12.11.: one source for names AND the header lookup table. 'names' = primary names (one per object); 'aliases' =
# extra lookup keys (NPC plan names) pointing at a primary name; the header kB3Names has names + aliases rows (alias rows
# carry an /* alias -> NAME */ comment). counts.lookup_entries == B3_NNAMES, counts.names == B3_NNAMES_PRIMARY.
# door-side waypoints: stable door key next to the (renumbered) frame id - door = 'ROOM>OTHER' (this side > far side), frame = Tnn.
# Old names / ids of earlier commits: docs/frame_ids.json (frame_map.py).
_wpframe = {w: f for f in out['frames'] for w in f['waypoints']}
for n in nj['names']:
    if n['kind'] == 'wp' and n['role'] == 'door':
        f = _wpframe[n['idx']]; n['frame'] = f['id']; n['door'] = '%s>%s' % (n['room'], f['b'] if n['room'] == f['a'] else f['a'])
nj['aliases'] = [dict(alias=n['alias'], name=n['name'], kind=n['kind'], idx=n['idx']) for n in nj['names'] if n.get('alias')]
nj['counts'] = dict(names=len(nj['names']), aliases=len(nj['aliases']), lookup_entries=len(nj['names']) + len(nj['aliases']))
json.dump(nj, open(HERE/'docs'/'bunker3_names.json', 'w'), indent=1, ensure_ascii=False)
# pads.json (hand-off file, same format as before): now generated from the named pads that ARE in the setup
json.dump([dict(name=e['name'], alias=e['alias'], room=e['room'], room_id=RID[e['room']], role=e['role'], kind=e['kind'],
                pos=[r1(v) for v in e['pos']], note=e['note']) for e in NAMED], open(HERE/'pads.json', 'w'), indent=1, ensure_ascii=False)
print('wrote build/setup.json, docs/tueren.json')
# NPC review 12.11.: free floor radius around the NPC pads (guard width 10.8 BG); the three moved pads listed explicitly
_fr = sorted((round(_free_r(*e['pos']), 1), e['name']) for e in NAMED if e['role'] in ('guard', 'post', 'mg', 'cover', 'patrol', 'sleeper', 'alarm_post', 'idle', 'ambush'))
print('free radius: D1_east %.0f, B3_cover_D1 %.0f, K1_sleeper3 %.0f BG; lowest NPC pads %s' % tuple(
    [next(r for r, n in _fr if n == k) for k in ('D1_east', 'B3_cover_D1', 'K1_sleeper3')] + [_fr[:6]]))
