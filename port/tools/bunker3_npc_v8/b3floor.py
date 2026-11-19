"""NPC bot v8.4: floor tiles of the live designer header (port_bunker3_geo.h kB3Tiles) for the generator and check_v84 -
the same tile / plane / wall-clearance code as check_v81 / check_v832 (copied, so the generator does not exec a check).
floor(x, y, z, room) -> dict(tile, dy, wall, crawl) or None; line_on_floor(p, q, y, rooms) -> worst wall clearance or None."""
import os, re, math, json
import b3live as L
ROOT = str(L.ROOT)
TILES = []
for m in re.finditer(r'\{(\d+),(\d+),\d+,\{[^}]*\},\{(\d+),\d+\},\{(.*?)\}\},\{([-\d,]+)\}\}', L._arr('kB3Tiles')):
    room, n, special = int(m.group(1)), int(m.group(2)), int(m.group(3))
    pts = [tuple(map(int, p)) for p in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+)\}', m.group(4))][:n]
    links = list(map(int, m.group(5).split(',')))[:n]
    TILES.append(dict(room=room, pts=pts, links=links, special=special))
assert len(TILES) == int(re.search(r'#define B3_NTILES (\d+)', L.G).group(1))
BYROOM = {}
for k, t in enumerate(TILES): BYROOM.setdefault(t['room'], []).append(k)
def segd(p, q, x, z):
    dx, dz = q[0] - p[0], q[2] - p[2]; L2 = dx * dx + dz * dz
    t = 0 if L2 == 0 else max(0, min(1, ((x - p[0]) * dx + (z - p[2]) * dz) / L2))
    return math.hypot(x - (p[0] + t * dx), z - (p[2] + t * dz))
def inside(P, x, z):
    c = False; n = len(P)
    for a in range(n):
        x1, z1 = P[a][0], P[a][2]; x2, z2 = P[(a + 1) % n][0], P[(a + 1) % n][2]
        if (z1 > z) != (z2 > z) and x < (x2 - x1) * (z - z1) / (z2 - z1) + x1: c = not c
    return c
def onedge(P, x, z, eps=0.01): return any(segd(P[a], P[(a + 1) % len(P)], x, z) < eps for a in range(len(P)))
def plane_y(P, x, z):
    a = P[0]
    for b in P[1:]:
        for c in P[2:]:
            u = [b[i] - a[i] for i in range(3)]; v = [c[i] - a[i] for i in range(3)]
            nx, ny, nz = u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]
            if abs(ny) > 1e-6: return a[1] - (nx * (x - a[0]) + nz * (z - a[2])) / ny
    return a[1]
_src = open(os.path.join(ROOT, 'src/game/chr.c')).read()
CHRW = float(re.search(r'chrwidth = ([\d.]+)f;', _src).group(1))
SC = json.load(open(os.path.join(ROOT, 'port/tools/bunker3/docs/b3_meta.json')))['scale_world_per_bg']
CLR = CHRW / SC   # guard collision width in BG
def floor(x, y, z, room):
    best = None
    for k in BYROOM.get(room, []):
        P = TILES[k]['pts']
        if inside(P, x, z) or onedge(P, x, z):
            dy = y - plane_y(P, x, z)
            if -2 <= dy <= 80 and (best is None or dy < best[1]): best = (k, dy)
    if not best: return None
    k, dy = best; ty = y - dy; wall = 1e9
    for kk in BYROOM[room]:
        P = TILES[kk]['pts']
        for a in range(len(P)):
            if TILES[kk]['links'][a] != -1: continue
            if abs(P[a][1] - ty) > 30 and abs(P[(a + 1) % len(P)][1] - ty) > 30: continue
            wall = min(wall, segd(P[a], P[(a + 1) % len(P)], x, z))
    return dict(tile=k, dy=dy, wall=wall, crawl=TILES[k]['special'] == 1, y=ty)
def line_on_floor(p, q, y, rooms, step=2.0):
    n = max(1, int(math.dist(p, q) / step)); worst = 1e9
    for i in range(n + 1):
        x, z = p[0] + (q[0] - p[0]) * i / n, p[1] + (q[1] - p[1]) * i / n
        f = next((f for f in (floor(x, y, z, r) for r in rooms) if f), None)
        if not f: return None
        worst = min(worst, f['wall'])
    return worst
def lamp_course(sw, x, z, y, rid):
    """v8.5: how the lamp guard reaches a lamp spot from the search waypoint sw (Main's plot_course_for_actor = stock
    waynet + a straight last leg): '' = straight floor line from sw; else the name of the nearest waypoint of the same
    room with a straight floor line to the spot that sw reaches over the waynet; None = no course"""
    w = L.info(sw)
    if not w: return None
    if line_on_floor((w['p'][0], w['p'][2]), (x, z), y, [rid]) is not None: return ''
    best = None
    for n, (k, i) in L.NAMES.items():
        if k != 0: continue
        v = L.info(n)
        if not v or v['room'] != rid or n == sw: continue
        d = math.dist((v['p'][0], v['p'][2]), (x, z))
        if best and d >= best[0]: continue
        if line_on_floor((v['p'][0], v['p'][2]), (x, z), y, [rid]) is None or L.wp_path(w['idx'], i) is None: continue
        best = (d, n)
    return best[1] if best else None
