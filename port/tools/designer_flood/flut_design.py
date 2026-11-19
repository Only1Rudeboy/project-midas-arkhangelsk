#!/usr/bin/env python3
"""designer_flood: level-design data for the Caverns flood v26 (Main builds the
mechanics). Reads the real level live (cave_geo.json from build_dump.sh on the
stock ROM, plus ray probes through the real room triangles) and writes
flut_daten.json + FLUT_ENTWURF.md.
Usage: flut_design.py <dumpdir> <outdir>"""
import json, math, sys, collections
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from flutlib import *

DUMP, OUT = sys.argv[1], Path(sys.argv[2]); OUT.mkdir(parents=True, exist_ok=True)
G = Geo(DUMP + '/cave_geo.json'); C = constants(G.d); PR = Prober(DUMP)
SC = C['scale']; CM = C['cm_per_unit']
# ---- design parameters (mine; everything else is read from the level) ----
MARGIN_CM = 15.0        # water over the highest crest on the way, so it really reaches the lift
CLIMB_MAX_CM = 45.0     # proposed max pull-out height: ledge top above the water surface
V_FRONT = 1.5           # m/s: the water front running over a dry floor
DT = 0.05               # s
CELL = 8.0              # authored: volume raster
CLIMB = CLIMB_MAX_CM * SC
FD = C['float_depth']; AIRN = C['air_need']; STAND = C['stand_h']
u2m = CM / 100.0        # authored -> m

def r1(v, n=1): return round(v, n)
# ---------------------------------------------------------------- 1. rooms
v20 = G.d['v20']; shaft = v20['shaft']
spawn_room = G.d['spawn_room']
# the lift: rooms behind a portal with PROP_SILO_LIFT_DOOR doors; the cabin is the smaller room; nearest the spawn
lift_portals = sorted({d['portal'] for d in G.d['doors'] if d['model'] == C['lift_door_model'] and d['portal'] >= 0})
cands = []
for pi in lift_portals:
    a, b = G.P[pi]['a'], G.P[pi]['b']
    cab = a if len(G.byroom[a]) <= len(G.byroom[b]) else b
    path = G.bfs(spawn_room, cab)
    cands.append((len(path) if path else 999, cab, pi))
cands.sort(); lift_room, lift_portal = cands[0][1], cands[0][2]
# spiral check: the shaft's floor winds around its centre while it climbs
st = [G.T[i] for i in G.byroom[shaft]]
cx = sum(sum(q[0] for q in t['pts']) / len(t['pts']) for t in st) / len(st)
cz = sum(sum(q[2] for q in t['pts']) / len(t['pts']) for t in st) / len(st)
order = sorted(st, key=lambda t: sum(q[1] for q in t['pts']))
ang = []; prev = None; acc = 0.0
for t in order:
    x = sum(q[0] for q in t['pts']) / len(t['pts']); z = sum(q[2] for q in t['pts']) / len(t['pts'])
    a = math.atan2(z - cz, x - cx)
    if prev is not None:
        da = (a - prev + math.pi) % (2 * math.pi) - math.pi
        if abs(da) < 1.2: acc += da
    prev = a
turns = abs(acc) / (2 * math.pi)
shaft_ys = [q[1] for t in st for q in t['pts']]
# ---------------------------------------------------------------- 2. path
path = G.bfs(shaft, lift_room)
assert path, "no portal path from the shaft to the lift"
P_ROOMS = [r for r, _ in path]; ENTRY = {r: pi for r, pi in path}
PORT = {pi: G.portal_info(pi) for _, pi in path if pi is not None}
for r in P_ROOMS:
    assert G.byroom[r], "room %d without stan" % r
def rfloor(r):
    ys = [q[1] for i in G.byroom[r] for q in G.T[i]['pts']]; return min(ys), max(ys)
crest = max(PORT[pi]['sill'] for pi in PORT)
crest_portal = max(PORT, key=lambda pi: PORT[pi]['sill'])
# ---------------------------------------------------------------- 2b. air (ceilings over every floor tile, real triangles)
rays = []; rk = []
for r in P_ROOMS:
    for i in G.byroom[r]:
        tt_ = G.T[i]; n = len(tt_['pts'])
        x = sum(q[0] for q in tt_['pts']) / n; z = sum(q[2] for q in tt_['pts']) / n; y = tile_plane_y(tt_, x, z)
        rays.append((x, y + 3, z, 0, 1200, 0)); rk.append((r, i, y))
res = PR.run(rays); ceil_t = {}
for (r, i, y), f in zip(rk, res): ceil_t[i] = (y + 3 + 1200 * f) if f <= 1.0 else None
def room_air(r, W):
    best = -1e9
    for i in G.byroom[r]:
        c = ceil_t[i]; ty = sum(q[1] for q in G.T[i]['pts']) / len(G.T[i]['pts'])
        if c is None: return 1e9
        if ty < W: best = max(best, c - W)
        else: best = max(best, 1e9)
    return best
room_ceil = {r: max((ceil_t[i] for i in G.byroom[r] if ceil_t[i] is not None), default=None) for r in P_ROOMS}
# final level: MARGIN over the crest, but never so high that a room which still has breathable air
# just above the crest loses it (rooms whose ceiling is below that anyway become dive passages)
LMAX_WANT = crest + MARGIN_CM * SC
air_caps = {r: room_ceil[r] - AIRN - 1.0 for r in P_ROOMS if room_ceil[r] is not None and room_ceil[r] - AIRN - 1.0 > crest + 1.0}
LMAX = float(math.floor(min([LMAX_WANT] + list(air_caps.values()))))
air_limited_by = min(air_caps, key=air_caps.get) if air_caps and min(air_caps.values()) < LMAX_WANT else None
assert LMAX > crest, "no level reaches the lift without drowning a breathable room"

# leaks: openings of path rooms to other rooms below the final level
leaks = []
for r in P_ROOMS:
    for o, pi in G.adj[r]:
        if o in P_ROOMS or o <= 0: continue
        inf = G.portal_info(pi)
        if inf['sill'] < LMAX: leaks.append((r, o, pi, inf['sill']))
assert not leaks, "water would leak: %r" % leaks
# ---------------------------------------------------------------- 3. volume raster (stan cover + enclosed voids probed)
cells = {}
for r in P_ROOMS:
    bb = G.rooms[r]['bb']; xs = [G.rooms[r]['bb'][0], G.rooms[r]['bb'][1]]
    nx = int((bb[1] - bb[0]) / CELL) + 1; nz = int((bb[5] - bb[4]) / CELL) + 1
    cov = {}
    for ix in range(nx):
        for iz in range(nz):
            x = bb[0] + (ix + 0.5) * CELL; z = bb[4] + (iz + 0.5) * CELL
            ys = [y for y, i in G.tiles_at(x, z, {r})]
            if ys: cov[(ix, iz)] = min(ys)
    # uncovered cells enclosed by the room's own floor on all four sides (e.g. the spiral's open centre)
    void = []
    for ix in range(nx):
        for iz in range(nz):
            if (ix, iz) in cov: continue
            hit = 0
            for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                k = 1
                while 0 <= ix + dx * k < nx and 0 <= iz + dz * k < nz:
                    if (ix + dx * k, iz + dz * k) in cov: hit += 1; break
                    k += 1
            if hit == 4: void.append((ix, iz))
    rays = [(bb[0] + (ix + .5) * CELL, LMAX + 30, bb[4] + (iz + .5) * CELL, 0, -600, 0) for ix, iz in void]
    res = PR.run(rays); vb = {}
    for (ix, iz), f, ray in zip(void, res, rays):
        if f <= 1.0:
            y = ray[1] - 600 * f
            if y < LMAX - 1: vb[(ix, iz)] = y
    cells[r] = dict(cov=cov, void=vb, bb=bb)
def vol_table(r):
    bs = list(cells[r]['cov'].values()) + list(cells[r]['void'].values())
    return sorted(bs)
BOT = {r: vol_table(r) for r in P_ROOMS}
CA = (CELL * u2m) ** 2
def V(r, h):   # m^3
    s = 0.0
    for b in BOT[r]:
        if b >= h: break
        s += h - b
    return s * u2m * CA
def A(r, h):   # m^2 wet surface
    n = 0
    for b in BOT[r]:
        if b >= h: break
        n += 1
    return n * CA
TAB = {}
for r in P_ROOMS:
    lo = BOT[r][0]; hs = [lo + 0.25 * k for k in range(int((LMAX + 4 - lo) / 0.25) + 2)]
    TAB[r] = (hs, [V(r, h) for h in hs])
def H(r, vol):
    hs, vs = TAB[r]
    if vol <= 0: return hs[0]
    lo, hi = 0, len(vs) - 1
    if vol >= vs[-1]: return hs[-1] + (vol - vs[-1]) / max(A(r, hs[-1]), 1e-6) / u2m
    while hi - lo > 1:
        m = (lo + hi) // 2
        if vs[m] < vol: lo = m
        else: hi = m
    f = (vol - vs[lo]) / max(vs[hi] - vs[lo], 1e-12); return hs[lo] + f * (hs[hi] - hs[lo])
# ---------------------------------------------------------------- 4. the flood: fill and spill along the real portal chain
# The spring sits at the spiral cave's lowest point. A lake (consecutive rooms at one level) rises until it
# reaches the sill to the next room; only then does the water above the sill spill over, and only once the
# water front has run across the lake's last room (V_FRONT over the real distance entry -> exit portal).
# A spilled lake that reaches the sill it came over joins the lake upstream (one level from then on).
import bisect
# the spring: the middle of the spiral's lowest floor (stan or the probed open core), not just its first cell
_all = list(cells[shaft]['cov'].items()) + list(cells[shaft]['void'].items()); _ymin = min(y for _, y in _all)
_low = [(cells[shaft]['bb'][0] + (ix + .5) * CELL, cells[shaft]['bb'][4] + (iz + .5) * CELL) for (ix, iz), y in _all if y <= _ymin + 1]
_cx = sum(p[0] for p in _low) / len(_low); _cz = sum(p[1] for p in _low) / len(_low)
_sx, _sz = min(_low, key=lambda p: (p[0] - _cx) ** 2 + (p[1] - _cz) ** 2)
SRC = [_sx, _ymin, _sz]
pit = min((r for r in P_ROOMS), key=lambda r: BOT[r][0])
pit_rooms = [r for r in P_ROOMS if BOT[r][0] <= BOT[pit][0] + 1]
pit_sill = min(PORT[pi]['sill'] for pi in PORT if pit in PORT[pi]['rooms'] and PORT[pi]['sill'] > BOT[pit][0] + 1)
mid = (BOT[pit][0] + pit_sill) / 2
Q = C['rate_hall'] / 100.0 * sum(A(r, mid) for r in pit_rooms)   # m^3/s: v20's hall rate (20 cm/s) at the pit's mid-height
VT = sum(V(r, LMAX) for r in P_ROOMS)
N = len(P_ROOMS)
SILL = [None] + [PORT[ENTRY[P_ROOMS[k]]]['sill'] for k in range(1, N)]      # SILL[k]: between room k-1 and k
nextp = {P_ROOMS[k]: ENTRY[P_ROOMS[k + 1]] for k in range(N - 1)}
def cen(pi): return PORT[pi]['centre']
travel = {}
for k, r in enumerate(P_ROOMS[:-1]):
    a = SRC if k == 0 else cen(ENTRY[r]); b = cen(nextp[r])
    travel[r] = math.hypot(a[0] - b[0], a[2] - b[2]) * u2m / V_FRONT
def Vt(r, hh):
    hs, vs = TAB[r]
    if hh <= hs[0]: return 0.0
    k = max(1, min(bisect.bisect_left(hs, hh), len(hs) - 1))
    f = (hh - hs[k - 1]) / (hs[k] - hs[k - 1]); return vs[k - 1] + f * (vs[k] - vs[k - 1])
def level_of(ks, v):
    lo = min(BOT[P_ROOMS[k]][0] for k in ks); hi = LMAX + 200
    if v <= 0: return lo
    for _ in range(60):
        m = (lo + hi) / 2
        if sum(Vt(P_ROOMS[k], m) for k in ks) < v: lo = m
        else: hi = m
    return (lo + hi) / 2
lakes = [[0, 0, BOT[shaft][0], 0.0]]      # first room index, last room index, level, volume (m^3)
wet = {shaft: 0.0}; first_in = {}; spill_at = {}; added = 0.0; t = 0.0; hist = collections.defaultdict(list); full = {}
merge_at = {}
def room_levels():
    out = {r: BOT[r][0] for r in P_ROOMS}
    for a, b, L, v in lakes:
        for k in range(a, b + 1): out[P_ROOMS[k]] = max(L, BOT[P_ROOMS[k]][0])
    return out
while t < 3600:
    inc = 0.0
    inc = Q * DT; added += inc
    i = 0
    while i < len(lakes):
        lk = lakes[i]; a, b = lk[0], lk[1]
        lk[3] += inc; inc = 0.0
        L = level_of(range(a, b + 1), lk[3])
        if b < N - 1:
            s = SILL[b + 1]; r = P_ROOMS[b]
            if L > s and t >= wet[r] + travel[r]:
                # over the sill: what stands above it, at most what the opening passes (free weir, Cd 0.6)
                cap = sum(Vt(P_ROOMS[k], s) for k in range(a, b + 1))
                dn_L = lakes[i + 1][2] if i + 1 < len(lakes) and lakes[i + 1][0] == b + 1 else -1e9
                Hu = (L - s) * u2m; Hd = max(0.0, (dn_L - s) * u2m)
                weir = (2.0 / 3.0) * 0.6 * PORT[ENTRY[P_ROOMS[b + 1]]]['width'] * u2m * math.sqrt(2 * 9.81) * Hu ** 1.5 * max(0.0, 1 - (Hd / Hu) ** 1.5) ** 0.385 * DT
                eq = 1e30
                if dn_L > -1e8:   # never more than half of what would equalise the two levels (no overshoot)
                    au = sum(A(P_ROOMS[k], L) for k in range(a, b + 1)); ad = max(sum(A(P_ROOMS[k], dn_L + 0.25) for k in range(b + 1, lakes[i + 1][1] + 1)), 1e-6)
                    eq = 0.5 * (L - max(dn_L, s)) * u2m * au * ad / (au + ad)
                inc = max(0.0, min(lk[3] - cap, weir, eq)); lk[3] -= inc; L = level_of(range(a, b + 1), lk[3])
                nr = P_ROOMS[b + 1]
                if i + 1 >= len(lakes) or lakes[i + 1][0] != b + 1:
                    lakes.insert(i + 1, [b + 1, b + 1, BOT[nr][0], 0.0]); wet.setdefault(nr, t)
                    first_in.setdefault(nr, ENTRY[nr]); spill_at.setdefault((ENTRY[nr], r), (t, s))
        if i == 0 and L > LMAX:     # the spring is throttled at the final level (never above it)
            cap = sum(Vt(P_ROOMS[k], LMAX) for k in range(a, b + 1)); added -= lk[3] - cap; lk[3] = cap; L = LMAX
        lk[2] = L
        i += 1
    assert inc == 0.0 or lakes[-1][1] == N - 1
    if inc: lakes[-1][3] += inc
    # joins: a downstream lake that has risen to the sill it was fed over
    i = 0
    while i + 1 < len(lakes):
        up, dn = lakes[i], lakes[i + 1]
        s = SILL[dn[0]]
        if up[1] + 1 == dn[0] and dn[2] >= s - 1e-6 and up[2] - dn[2] < 0.25:
            merge_at.setdefault(P_ROOMS[dn[0]], t)
            lakes[i] = [up[0], dn[1], 0.0, up[3] + dn[3]]; lakes[i][2] = level_of(range(up[0], dn[1] + 1), lakes[i][3]); del lakes[i + 1]
        else: i += 1
    tot = sum(lk[3] for lk in lakes)
    assert abs(tot - added) < 1e-6 * max(1.0, added), (tot, added)
    h = room_levels()
    for r in P_ROOMS:
        if r not in full and r in wet and h[r] >= LMAX - 0.5: full[r] = t
    t += DT
    if int(round(t / DT)) % int(round(0.5 / DT)) == 0:
        for r in P_ROOMS: hist[r].append((round(t, 2), h[r]))
    if len(lakes) == 1 and lakes[0][1] == N - 1 and abs(lakes[0][2] - LMAX) < 0.05: break
T_END = t
for r in P_ROOMS: hist[r].append((round(t, 2), h[r]))
def level_at(r, tt):
    hs = hist[r]
    if tt <= hs[0][0]: return BOT[r][0] if tt < wet.get(r, 1e9) else hs[0][1]
    for (t0, h0), (t1, h1) in zip(hs, hs[1:]):
        if t0 <= tt <= t1: return h0 + (h1 - h0) * (tt - t0) / max(t1 - t0, 1e-9)
    return hs[-1][1]
def time_level(r, y):   # first time the room's water reaches y
    for tt, hh in hist[r]:
        if hh >= y: return tt
    return None
def simplify(pts, tol):
    if len(pts) < 3: return pts
    a, b = pts[0], pts[-1]; best = -1; bi = 0
    for i in range(1, len(pts) - 1):
        f = (pts[i][0] - a[0]) / max(b[0] - a[0], 1e-9); e = abs(pts[i][1] - (a[1] + f * (b[1] - a[1])))
        if e > best: best, bi = e, i
    if best <= tol: return [a, b]
    return simplify(pts[:bi + 1], tol)[:-1] + simplify(pts[bi:], tol)
# ---------------------------------------------------------------- 6. exits
def tcen(i):
    t_ = G.T[i]; n = len(t_['pts']); return sum(q[0] for q in t_['pts']) / n, sum(q[2] for q in t_['pts']) / n
def window_times(r, wlo, whi):
    """first and last time (s) the room's water stands within [wlo, whi]"""
    ts = [tt for tt, hh in hist[r] if wlo <= hh <= whi and r in wet and tt >= wet[r]]
    if not ts: return None
    end = ts[-1] if ts[-1] < hist[r][-1][0] else None   # None: until the end
    return [ts[0], end]
segs = []
for r in P_ROOMS:
    for i in G.byroom[r]:
        t_ = G.T[i]; n = len(t_['pts']); cx_, cz_ = tcen(i)
        for k in range(n):
            p = t_['pts'][k]; q = t_['pts'][(k + 1) % n]
            if p[3]: continue
            ex, ez = q[0] - p[0], q[2] - p[2]; ln = math.hypot(ex, ez)
            if ln < 2: continue
            nx_, nz_ = ez / ln, -ex / ln
            mx, mz = (p[0] + q[0]) / 2, (p[2] + q[2]) / 2
            if (mx - cx_) * nx_ + (mz - cz_) * nz_ < 0: nx_, nz_ = -nx_, -nz_
            ya = (p[1] + q[1]) / 2
            best = None
            for off in (2, 4, 7, 10, 14):
                X, Z = mx + nx_ * off, mz + nz_ * off
                hits = [(y, j) for y, j in G.tiles_at(X, Z) if j != i and ya + 5 <= y <= ya + 160]
                if hits: best = min(hits) + (off,); break
            if not best: continue
            yb, j, off = best
            if yb > LMAX + CLIMB: continue
            segs.append(dict(room=r, tile=i, ledge_tile=j, ledge_room=G.T[j]['room'], ya=ya, yb=yb, off=off,
                             p=(p[0], p[2]), q=(q[0], q[2]), n=(nx_, nz_), len=ln))
# merge collinear neighbours with the same ledge height into one exit edge
used = [False] * len(segs); merged = []
for a_ in range(len(segs)):
    if used[a_]: continue
    grp = [segs[a_]]; used[a_] = True; grew = True
    while grew:
        grew = False
        for b_ in range(len(segs)):
            if used[b_]: continue
            sb = segs[b_]
            if any(sb['room'] == g['room'] and abs(sb['yb'] - g['yb']) < 3 and abs(sb['ya'] - g['ya']) < 3 and
                   (sb['n'][0] * g['n'][0] + sb['n'][1] * g['n'][1]) > 0.85 and
                   (min(math.dist(sb['p'], g['q']), math.dist(sb['q'], g['p']), math.dist(sb['p'], g['p']), math.dist(sb['q'], g['q'])) < 1.5)
                   for g in grp):
                grp.append(sb); used[b_] = True; grew = True
    L_ = sum(g['len'] for g in grp)
    mx = sum((g['p'][0] + g['q'][0]) / 2 * g['len'] for g in grp) / L_; mz = sum((g['p'][1] + g['q'][1]) / 2 * g['len'] for g in grp) / L_
    nx_ = sum(g['n'][0] * g['len'] for g in grp) / L_; nz_ = sum(g['n'][1] * g['len'] for g in grp) / L_; nn = math.hypot(nx_, nz_); nx_ /= nn; nz_ /= nn
    # snap the midpoint onto the nearest real sub-edge
    g0 = min(grp, key=lambda g: math.dist(((g['p'][0] + g['q'][0]) / 2, (g['p'][1] + g['q'][1]) / 2), (mx, mz)))
    mx, mz = (g0['p'][0] + g0['q'][0]) / 2, (g0['p'][1] + g0['q'][1]) / 2
    yb = G.floor_y(g0['ledge_room'], mx + nx_ * (g0['off'] + 2), mz + nz_ * (g0['off'] + 2)) or g0['yb']
    merged.append(dict(room=g0['room'], ledge_room=g0['ledge_room'], ya=r1(min(g['ya'] for g in grp)), yb=yb, len=L_, x=mx, z=mz, nx=nx_, nz=nz_, off=g0['off'], parts=len(grp)))
# probes: headroom on the ledge, free reach over the edge
rays = []
for m in merged:
    lx, lz = m['x'] + m['nx'] * (m['off'] + 8), m['z'] + m['nz'] * (m['off'] + 8)
    rays.append((lx, m['yb'] + 2, lz, 0, STAND, 0))
    rays.append((m['x'] - m['nx'] * 10, m['yb'] + 12, m['z'] - m['nz'] * 10, m['nx'] * (m['off'] + 22), 0, m['nz'] * (m['off'] + 22)))
res = PR.run(rays)
for k, m in enumerate(merged):
    m['headroom_ok'] = res[2 * k] > 1.0; m['reach_ok'] = res[2 * k + 1] > 1.0
# natural exits: linked stan edges where a floating spot meets a standing one (stairs / ramps out of the water)
def shoreline(W, rooms):
    out = []
    for e, l in G.edge.items():
        if len(l) != 2: continue
        (i, k), (j, kk) = l
        ti, tj = G.T[i], G.T[j]
        if ti['room'] not in rooms and tj['room'] not in rooms: continue
        pts = list(e); ym = sum(p[1] for p in pts) / 2
        yi = sum(q[1] for q in ti['pts']) / len(ti['pts']); yj = sum(q[1] for q in tj['pts']) / len(tj['pts'])
        lo, hi = (i, j) if yi < yj else (j, i)
        if min(yi, yj) < W - FD <= max(yi, yj) and ym <= W + 1:
            out.append(dict(room=G.T[hi]['room'], x=sum(p[0] for p in pts) / 2, y=ym, z=sum(p[2] for p in pts) / 2,
                            len=math.dist((pts[0][0], pts[0][2]), (pts[1][0], pts[1][2]))))
    return out
def cluster(points, d):
    cl = []
    for p in points:
        for c in cl:
            if c['room'] == p['room'] and math.hypot(c['x'] - p['x'], c['z'] - p['z']) < d:
                c['n'] += 1; c['len'] += p['len']; c['pts'].append(p); break
        else: cl.append(dict(room=p['room'], x=p['x'], z=p['z'], n=1, len=p['len'], pts=[p]))
    for c in cl:
        c['x'] = sum(p['x'] for p in c['pts']) / len(c['pts']); c['z'] = sum(p['z'] for p in c['pts']) / len(c['pts']); c['y'] = sum(p['y'] for p in c['pts']) / len(c['pts'])
    return cl
shore_final = cluster(shoreline(LMAX, set(P_ROOMS)), 120)
# stairs in the pit: linked tiles between the pit floor and the walkway
def stairs_in(r):
    lo = BOT[r][0]; tiles = [i for i in G.byroom[r] if lo + 1 < max(q[1] for q in G.T[i]['pts']) and min(q[1] for q in G.T[i]['pts']) < pit_sill - 1]
    pts = []
    for i in tiles:
        x, z = tcen(i); pts.append(dict(room=r, x=x, z=z, y=sum(q[1] for q in G.T[i]['pts']) / len(G.T[i]['pts']), len=0, i=i))
    cl = cluster(pts, 60)
    for c in cl:
        foot = min(c['pts'], key=lambda p: p['y']); head = max(c['pts'], key=lambda p: p['y'])
        c['foot'] = [r1(foot['x'], 0), r1(foot['y'], 0), r1(foot['z'], 0)]; c['head'] = [r1(head['x'], 0), r1(head['y'], 0), r1(head['z'], 0)]
        c['steps'] = len({round(min(q[1] for q in G.T[p['i']]['pts'])) for p in c['pts']})
    return [c for c in cl if c['n'] >= 4]
pit_stairs = [s_ for r in pit_rooms for s_ in stairs_in(r)]
# ---------------------------------------------------------------- 7. swim gaps at the final level -> steps
SWIM_MAX_M = 15.0      # proposed: no floating stretch with air longer than this without a place to stand
STEP_DEPTH = 24.0      # authored (~90 cm): how far the step block reaches into the room
MAX_STEPS = 2
PASSAGE_MIN = 26.0     # authored (~97 cm) free width left beside a step block
chain = [SRC] + [cen(ENTRY[r]) for r in P_ROOMS[1:]]
seg_of = {r: k for k, r in enumerate(P_ROOMS)}     # room k: chain[k] -> chain[k+1] (the lift: its entry only)
cum = [0.0]
for k in range(1, len(chain)): cum.append(cum[-1] + math.hypot(chain[k][0] - chain[k - 1][0], chain[k][2] - chain[k - 1][2]))
def chain_s(r, x, z):
    k = seg_of[r]
    if k >= len(chain) - 1: return cum[-1]
    a, b = chain[k], chain[k + 1]; dx, dz = b[0] - a[0], b[2] - a[2]; L2 = dx * dx + dz * dz
    f = 0.0 if L2 < 1e-9 else max(0.0, min(1.0, ((x - a[0]) * dx + (z - a[2]) * dz) / L2))
    return cum[k] + f * math.sqrt(L2)
def deep_rooms(W):
    return [r for r in P_ROOMS if any(sum(q[1] for q in G.T[i]['pts']) / len(G.T[i]['pts']) < W - FD for i in G.byroom[r])]
air_final = {r: room_air(r, LMAX) for r in P_ROOMS}
# air stretches between dives along the chain, cut by the natural exits
stretches = []; cur = None
for r in P_ROOMS:
    k = seg_of[r]; s0 = cum[k]; s1 = cum[k + 1] if k + 1 < len(cum) else cum[k]
    floating = r in deep_rooms(LMAX); breath = air_final[r] >= AIRN
    if floating and breath:
        if cur is None: cur = dict(rooms=[], s0=s0, s1=s1)
        cur['rooms'].append(r); cur['s1'] = s1
    else:
        if cur: stretches.append(cur); cur = None
if cur: stretches.append(cur)
for st_ in stretches:   # a natural exit inside a stretch ends it there
    for c in shore_final:
        if c['room'] in st_['rooms']:
            sc_ = chain_s(c['room'], c['x'], c['z'])
            if sc_ - st_['s0'] > (st_['s1'] - sc_): st_['s1'] = min(st_['s1'], sc_)
            else: st_['s0'] = max(st_['s0'], sc_)
    st_['len_m'] = (st_['s1'] - st_['s0']) * u2m
# stock stair rhythm from the real pit stairs: rise = most common step, tread = run / steps
rises = collections.Counter()
for c in pit_stairs:
    ys = sorted({round(min(q[1] for q in G.T[p_['i']]['pts'])) for p_ in c['pts']})
    for a_, b_ in zip(ys, ys[1:]): rises[b_ - a_] += 1
RISE = float(rises.most_common(1)[0][0])
big = max(pit_stairs, key=lambda c: c['n'])
TREAD = math.hypot(big['head'][0] - big['foot'][0], big['head'][2] - big['foot'][2]) / max(1, (big['head'][1] - big['foot'][1]) / RISE)
STEP_TOP_WANT = LMAX - FD + 2.0   # Bond stands on the top step with his eye just above the final surface
def step_top(base):                # whole stock risers; the top may sit up to 1.5 below the wish if the eye still clears
    n = math.floor((STEP_TOP_WANT - base) / RISE)
    return base + RISE * (n if base + RISE * n >= LMAX - FD + 0.5 else n + 1)
# room textures (stock Caverns): the texture of the floor / wall triangles at a spot, from the room's own display list
import struct
def room_tris(r):
    D = open(DUMP + '/rooms_cave.pack', 'rb').read(); n = struct.unpack('>I', D[4:8])[0]; o = 8
    for _ in range(n):
        rr, nv, npri, nsec = struct.unpack('>4I', D[o:o + 16]); o += 16
        Vb = D[o:o + nv]; o += nv; Pb = D[o:o + npri]; o += npri; o += nsec
        if rr != r: continue
        pos = G.rooms[r]['pos']; vb = [None] * 16; tex = None; out = []
        for c in range(0, len(Pb), 8):
            w0, w1 = struct.unpack('>II', Pb[c:c + 8]); op = w0 >> 24
            if op == 0xC0: tex = w1
            elif op == 0x04:
                cnt = (((w0 >> 16) & 0xff) >> 4) + 1; v0 = (w0 >> 16) & 0xf; a = w1 & 0xffffff
                for k in range(cnt):
                    x, y, z = struct.unpack('>3h', Vb[a + 16 * k:a + 16 * k + 6]); vb[v0 + k] = (x + pos[0], y + pos[1], z + pos[2])
            elif op == 0xBF:
                idx = [((w1 >> 16) & 0xff) // 10, ((w1 >> 8) & 0xff) // 10, (w1 & 0xff) // 10]; out.append((tex, [vb[i] for i in idx]))
            elif op == 0xB1:
                for (x_, y_, z_) in ((w1 & 0xf, (w1 >> 4) & 0xf, w0 & 0xf), ((w1 >> 8) & 0xf, (w1 >> 12) & 0xf, (w0 >> 4) & 0xf),
                                     ((w1 >> 16) & 0xf, (w1 >> 20) & 0xf, (w0 >> 8) & 0xf), ((w1 >> 24) & 0xf, (w1 >> 28) & 0xf, (w0 >> 12) & 0xf)):
                    if x_ == y_ == z_ == 0: continue
                    out.append((tex, [vb[x_], vb[y_], vb[z_]]))
            elif op == 0xB8: break
        return [(t_, v) for t_, v in out if all(v)]
    return []
def tri_n(v):
    a, b, c = v; u = [b[i] - a[i] for i in range(3)]; w = [c[i] - a[i] for i in range(3)]
    n = [u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]]; l = math.sqrt(sum(x * x for x in n)) or 1
    return [x / l for x in n]
def tex_at(r, x, y, z, kind):
    best = None
    for tex, v in room_tris(r):
        n = tri_n(v)
        if kind == 'floor' and abs(n[1]) < 0.9: continue
        if kind == 'wall' and abs(n[1]) > 0.3: continue
        cx_ = sum(p[0] for p in v) / 3; cy_ = sum(p[1] for p in v) / 3; cz_ = sum(p[2] for p in v) / 3
        if kind == 'floor' and inpoly(x, z, [(p[0], p[1], p[2]) for p in v]) and abs(cy_ - y) < 6: dd = 0
        else: dd = math.dist((cx_, cy_, cz_), (x, y, z))
        if best is None or dd < best[0]: best = (dd, tex)
    return best[1] if best else None
def build_step(r, wall, target_s):
    """a stock-rhythm stair block against the wall edge `wall` (merged unlinked edge of a deep floor tile)"""
    (x0, z0), (x1, z1), (nx_, nz_), base = wall
    STEP_TOP = step_top(base)
    L_ = math.hypot(x1 - x0, z1 - z0); tx, tz = (x1 - x0) / L_, (z1 - z0) / L_
    nsteps = int(math.ceil((STEP_TOP - base) / RISE)); run = nsteps * TREAD
    if run + 4 > L_: return None, 'wall edge shorter than the stair run'
    # centre the run on the edge; inward = -n
    s0 = (L_ - run) / 2; ax, az = x0 + tx * s0, z0 + tz * s0
    ix, iz = -nx_, -nz_
    steps = []; verts = []; faces = []
    for k in range(nsteps):
        top = base + RISE * (k + 1)
        a0 = (ax + tx * TREAD * k, az + tz * TREAD * k); a1 = (ax + tx * TREAD * (k + 1), az + tz * TREAD * (k + 1))
        c = [(a0[0], a0[1]), (a1[0], a1[1]), (a1[0] + ix * STEP_DEPTH, a1[1] + iz * STEP_DEPTH), (a0[0] + ix * STEP_DEPTH, a0[1] + iz * STEP_DEPTH)]
        steps.append(dict(top=r1(top, 1), quad_xz=[[r1(p[0]), r1(p[1])] for p in c]))
        b = len(verts)
        for p in c: verts.append([r1(p[0]), r1(top, 1), r1(p[1])])
        for p in c: verts.append([r1(p[0]), r1(base, 1), r1(p[1])])
        faces += [dict(v=[b, b + 1, b + 2, b + 3], part='top', tex='floor'),          # tread
                  dict(v=[b + 3, b + 2, b + 6, b + 7], part='front', tex='wall'),     # room side
                  dict(v=[b, b + 3, b + 7, b + 4], part='riser', tex='wall')]         # the riser facing down the stairs
        if k == nsteps - 1: faces.append(dict(v=[b + 2, b + 1, b + 5, b + 6], part='end', tex='wall'))
    foot = steps[0]['quad_xz']; head = steps[-1]['quad_xz']
    stan = [dict(kind='ramp', pts=[[foot[0][0], base, foot[0][1]], [head[1][0], STEP_TOP, head[1][1]], [head[2][0], STEP_TOP, head[2][1]], [foot[3][0], base, foot[3][1]]],
                 link_foot_edge_to='existing floor tile under the foot (room %d)' % r)]
    # fit checks on the real level
    checks = {}
    corners = [(p[0], p[1]) for st_ in steps for p in st_['quad_xz']]
    fl = [G.floor_y(r, x, z) for x, z in corners]
    checks['footprint_on_room_floor'] = all(f is not None and abs(f - base) <= 1.5 for f in fl)
    cxs = sum(p[0] for p in corners) / len(corners); czs = sum(p[1] for p in corners) / len(corners)
    rays = [(cxs, base + 3, czs, x - cxs, 0, z - czs) for x, z in corners]
    rays.append((cxs, STEP_TOP + 1, czs, 0, STAND + 2, 0))
    rays.append((cxs + ix * (STEP_DEPTH / 2 + 0.5), base + 20, czs + iz * (STEP_DEPTH / 2 + 0.5), ix * PASSAGE_MIN, 0, iz * PASSAGE_MIN))    # the passage beside it stays open
    pr = PR.run(rays)
    checks['footprint_free_of_walls'] = all(f > 0.98 for f in pr[:len(corners)])
    checks['headroom_on_top_step'] = pr[len(corners)] > 1.0
    checks['passage_beside_free'] = pr[len(corners) + 1] > 1.0
    checks['no_pad_inside'] = not any(p['room'] == r and inpoly(p['pos'][0], p['pos'][2], [(q[0], 0, q[1]) for q in c]) for p in G.pads for c in [st_['quad_xz'] for st_ in steps])
    checks['away_from_portals_40'] = all(math.hypot(PORT[pi]['centre'][0] - cxs, PORT[pi]['centre'][2] - czs) >= 40 for pi in PORT)
    ok = all(checks.values())
    return dict(room=r, base=base, top=STEP_TOP, steps=nsteps, rise=RISE, tread=r1(TREAD), depth=STEP_DEPTH, run=r1(run),
                centre=[r1(cxs), r1((base + STEP_TOP) / 2), r1(czs)], foot=[r1((foot[0][0] + foot[3][0]) / 2), base, r1((foot[0][1] + foot[3][1]) / 2)],
                head=[r1((head[1][0] + head[2][0]) / 2), STEP_TOP, r1((head[1][1] + head[2][1]) / 2)],
                along=[r1(tx, 3), r1(tz, 3)], inward=[r1(ix, 3), r1(iz, 3)], verts=verts, faces=faces, stan=stan, checks=checks, ok=ok), None
def walls_of(r):
    """long unlinked edges of deep floor tiles that are plain walls (no ledge across)"""
    out = []
    for i in G.byroom[r]:
        t_ = G.T[i]; n = len(t_['pts']); cx_, cz_ = tcen(i)
        ty = sum(q[1] for q in t_['pts']) / n
        if ty >= LMAX - FD or max(q[1] for q in t_['pts']) - min(q[1] for q in t_['pts']) > 0.5: continue
        for k in range(n):
            p = t_['pts'][k]; q = t_['pts'][(k + 1) % n]
            if p[3]: continue
            ex, ez = q[0] - p[0], q[2] - p[2]; ln = math.hypot(ex, ez)
            nx_, nz_ = ez / ln, -ex / ln
            mx, mz = (p[0] + q[0]) / 2, (p[2] + q[2]) / 2
            if (mx - cx_) * nx_ + (mz - cz_) * nz_ < 0: nx_, nz_ = -nx_, -nz_
            if G.tiles_at(mx + nx_ * 4, mz + nz_ * 4): continue      # something walkable behind: not a plain wall
            out.append(((p[0], p[2]), (q[0], q[2]), (nx_, nz_), ty, ln))
    return out
steps_out = []; step_rejects = []
for st_ in sorted(stretches, key=lambda s_: -s_['len_m']):
    if st_['len_m'] <= SWIM_MAX_M or len(steps_out) >= MAX_STEPS: continue
    mid_s = (st_['s0'] + st_['s1']) / 2
    # the air room of the stretch that holds its middle
    rr = min(st_['rooms'], key=lambda r: 0 if cum[seg_of[r]] <= mid_s <= cum[min(seg_of[r] + 1, len(cum) - 1)] else 1e9 + abs(cum[seg_of[r]] - mid_s))
    k = seg_of[rr]; a, b = chain[k], chain[k + 1]; f = (mid_s - cum[k]) / max(cum[k + 1] - cum[k], 1e-9)
    tx_, tz_ = a[0] + f * (b[0] - a[0]), a[2] + f * (b[2] - a[2])
    cand = sorted(walls_of(rr), key=lambda w: math.hypot((w[0][0] + w[1][0]) / 2 - tx_, (w[0][1] + w[1][1]) / 2 - tz_))
    placed = None
    for w in cand[:40]:
        stp, why = build_step(rr, (w[0], w[1], w[2], w[3]), mid_s)
        if stp and stp['ok']:
            placed = stp; break
        step_rejects.append(dict(room=rr, edge=[[r1(w[0][0]), r1(w[0][1])], [r1(w[1][0]), r1(w[1][1])]], why=why or [k_ for k_, v in stp['checks'].items() if not v]))
    if placed:
        placed['stretch_rooms'] = st_['rooms']; placed['stretch_m'] = r1(st_['len_m'])
        placed['tex_floor'] = tex_at(rr, placed['centre'][0], placed['base'], placed['centre'][2], 'floor')
        placed['tex_wall'] = tex_at(rr, placed['centre'][0], placed['base'] + 20, placed['centre'][2], 'wall')
        placed['nearest_pad'] = G.nearest_pad(placed['head'][0], placed['top'], placed['head'][2], {rr}, 200)
        placed['eye_above_final_cm'] = r1((placed['top'] + C['eyeh'] * SC - LMAX) * CM, 0)
        steps_out.append(placed)
# ---------------------------------------------------------------- 8. exits chosen for the design
def W_(y): return r1(y / SC, 0)                       # authored/BG -> world cm
def P3(x, y, z): return dict(bg=[r1(x), r1(y), r1(z)], world_cm=[W_(x), W_(y), W_(z)])
DOOR_PADS = {d['bound_pad'] for d in G.d['doors']}
def dry_until(r, y):
    """last moment the point (floor y) in room r is still dry; None = stays dry to the end"""
    if y >= LMAX: return None
    if y <= BOT[r][0]: return r1(wet[r])
    t_ = time_level(r, y); return r1(max(t_, wet[r])) if t_ is not None else None
def depth_end_cm(y): return r1(max(0.0, LMAX - y) * CM, 0)
# ---- S1 walkable surface (stan) + its own pad: built before the exits so the exit can use the new pad
from shapely.geometry import Polygon as SPoly
from shapely.ops import unary_union
import shapely
def tri_sign(pts): return (pts[1][0] - pts[0][0]) * (pts[2][2] - pts[0][2]) - (pts[2][0] - pts[0][0]) * (pts[1][2] - pts[0][2])
names = {t_['name'] for t_ in G.T}; next_num = max(n_ >> 8 & 0x7fff for n_ in names) + 1
def new_name():
    global next_num
    n_ = next_num; next_num += 1; nm = (n_ << 8) | (0 << 3) | 1      # "p<n>a1": letter p, file a, subtri 1
    assert nm not in names; names.add(nm); return 'p%da1' % n_, nm
def stan_name(nm): return 'p%d%s%d' % (nm >> 8 & 0x7fff, chr(ord('a') + ((nm & 0xff) >> 3)), nm & 7)
pad_dy = sorted(p_['pos'][1] - p_['floor'] for p_ in G.pads if p_['pad'] < 10000 and p_['floor'] is not None and p_['room'] in P_ROOMS)
PAD_DY = pad_dy[len(pad_dy) // 2]                                   # stock: pad height above its floor (median, live)
for si, s_ in enumerate(steps_out):
    r = s_['room']; base = s_['base']; top = s_['top']; q = [[(s_['verts'][8 * k + j][0], s_['verts'][8 * k + j][2]) for j in range(4)] for k in range(s_['steps'])]
    W0, I0 = q[0][0], q[0][3]; Wn1, In1 = q[-1][0], q[-1][3]; Wn, In = q[-1][1], q[-1][2]
    foot = SPoly([q[0][0], q[-1][1], q[-1][2], q[0][3]])
    ref_sign = 1 if tri_sign(G.T[G.byroom[r][0]]['pts']) > 0 else -1
    def orient(pts):
        return pts if (tri_sign(pts) > 0) == (ref_sign > 0) else [pts[0], pts[2], pts[1]]
    new = []
    def add(kind, pts):
        nm, iv = new_name(); t_ = dict(name=nm, name_int=iv, room=r, kind=kind, pts=orient([[r1(x, 2), r1(y, 2), r1(z, 2)] for x, y, z in pts])); new.append(t_); return t_
    # ramp from the floor at the foot line up to the front of the top tread, then the flat top tread
    add('rampe', [(W0[0], base, W0[1]), (I0[0], base, I0[1]), (In1[0], top, In1[1])])
    add('rampe', [(W0[0], base, W0[1]), (In1[0], top, In1[1]), (Wn1[0], top, Wn1[1])])
    add('podest', [(Wn1[0], top, Wn1[1]), (In1[0], top, In1[1]), (In[0], top, In[1])])
    add('podest', [(Wn1[0], top, Wn1[1]), (In[0], top, In[1]), (Wn[0], top, Wn[1])])
    # the floor under the block: replace the overlapped floor tiles by (their union - footprint), constrained triangulation
    repl = [i for i in G.byroom[r] if SPoly([(p_[0], p_[2]) for p_ in G.T[i]['pts']]).intersection(foot).area > 1e-6]
    upoly = unary_union([SPoly([(p_[0], p_[2]) for p_ in G.T[i]['pts']]) for i in repl]); rest = upoly.difference(foot)
    for tri in shapely.constrained_delaunay_triangles(rest).geoms:
        cs = list(tri.exterior.coords)[:3]
        add('boden', [(x, base, z) for x, z in cs])
    # links: shared edges between new tiles; edges on an old linked boundary keep that neighbour; the rest is wall
    def ekey(a_, b_): return frozenset([(round(a_[0], 1), round(a_[1], 1), round(a_[2], 1)), (round(b_[0], 1), round(b_[1], 1), round(b_[2], 1))])
    old_links = {}; old_owner = {}
    for i in repl:
        pts = G.T[i]['pts']
        for k in range(len(pts)):
            p0, p1 = pts[k], pts[(k + 1) % len(pts)]
            if not p0[3]: continue
            ek = ekey(p0, p1)
            for e_, l_ in G.edge.items():
                pe = list(e_)
                if ekey(pe[0], pe[1]) == ek:
                    for j, _ in l_:
                        if j != i and j not in repl: old_links[ek] = G.T[j]['name']; old_owner[ek] = (j, i)
    by_edge = collections.defaultdict(list); relink = []
    for t_ in new:
        for k in range(3):
            by_edge[ekey(t_['pts'][k], t_['pts'][(k + 1) % 3])].append(t_['name'])
    for t_ in new:
        lk = []
        for k in range(3):
            ek = ekey(t_['pts'][k], t_['pts'][(k + 1) % 3])
            others = [n_ for n_ in by_edge[ek] if n_ != t_['name']]
            if others: lk.append(dict(to=others[0], new=True))
            elif ek in old_links:
                lk.append(dict(to=stan_name(old_links[ek]), new=False))
                j, i_old = old_owner[ek]
                relink.append(dict(tile=stan_name(G.T[j]['name']), edge=[list(p_) for p_ in sorted(ek)], old=stan_name(G.T[i_old]['name']), new=t_['name']))
            else: lk.append(None)
        t_['links'] = lk       # links[k]: edge pts[k] -> pts[k+1]; None = wall (link 0)
    cx_, cz_ = (Wn1[0] + In[0]) / 2, (Wn1[1] + In[1]) / 2
    from shapely.geometry import Point as SPt
    pad_tile = next(t_ for t_ in new if t_['kind'] == 'podest' and SPoly([(p_[0], p_[2]) for p_ in t_['pts']]).buffer(1e-6).contains(SPt(cx_, cz_)))
    s_['stan'] = dict(new_tiles=new, relink_neighbours=relink, replaces=[dict(i=i, name=stan_name(G.T[i]['name']), pts=G.T[i]['pts']) for i in repl],
                      note='Laufzeit-Hook: die ersetzten Bodenkacheln aus der Raumliste von Raum %d nehmen, die neuen einhängen; links[k] gilt für die Kante pts[k]→pts[k+1], None = Wand (link 0)' % r)
    s_['new_pad'] = dict(pad=G.d['pad_count'], kind='neu', room=r, pos=P3(cx_, top + PAD_DY, cz_), floor=top,
                         up=[0.0, 1.0, 0.0], look=[s_['inward'][0], 0.0, s_['inward'][1]], plink=pad_tile['name'],
                         note='neues Pad, wird hinter den %d Stock-Pads angehängt (Index %d); plink = Podest-Kachel' % (G.d['pad_count'], G.d['pad_count']))
# ---- exits
exits = []
def add_exit(kind, room, x, y, z, stand, stand_room, **kw):
    e = dict(id='A%d' % (len(exits) + 1), kind=kind, room=room, pos=P3(x, y, z), stand=P3(*stand), stand_room=stand_room)
    e.update(kw); e['dry_until_s'] = dry_until(stand_room, stand[1]); e['depth_end_cm'] = depth_end_cm(stand[1]); exits.append(e); return e
def waterline(W, rooms):
    out = []
    for e_, l_ in G.edge.items():
        if len(l_) != 2: continue
        (i, _), (j, _) = l_; ti, tj = G.T[i], G.T[j]
        if ti['room'] not in rooms or tj['room'] not in rooms: continue
        yi = sum(q[1] for q in ti['pts']) / 3; yj = sum(q[1] for q in tj['pts']) / 3
        lo_, hi_ = (i, j) if yi < yj else (j, i)
        if min(yi, yj) < W <= max(yi, yj):
            out.append(hi_)
    return out
for c in shore_final:
    r = c['room']
    hi_tiles = waterline(LMAX, {r})
    if hi_tiles:   # dry land: the first tile above the final surface next to the shore
        i = min(hi_tiles, key=lambda i: math.hypot(tcen(i)[0] - c['x'], tcen(i)[1] - c['z']) + 0 * i)
        x_, z_ = tcen(i); stand = (x_, tile_plane_y(G.T[i], x_, z_), z_); kind = 'ufer'
        note = 'Ufer: aus dem Schwimmwasser die Rampe hoch aufs Trockene'
    else:          # no dry floor in reach: the shallowest floor of this room and the next path room
        cand = [i for rr in (r, P_ROOMS[P_ROOMS.index(r) + 1]) for i in G.byroom[rr]]
        top_y = max(tile_plane_y(G.T[i], *tcen(i)) for i in cand)
        i = min((i for i in cand if tile_plane_y(G.T[i], *tcen(i)) >= top_y - 0.5), key=lambda i: math.hypot(tcen(i)[0] - c['x'], tcen(i)[1] - c['z']))
        x_, z_ = tcen(i); stand = (x_, tile_plane_y(G.T[i], x_, z_), z_); kind = 'stehufer'
        note = 'Stehufer: hier endet das Schwimmen, dahinter Watwasser (es gibt auf dieser Seite keinen trockenen Boden)'
    add_exit(kind, r, c['x'], c['y'], c['z'], stand, G.T[i]['room'], note=note, edge_len_bg=r1(c['len']), dh_bg=0.0,
             swim_ends_at=P3(c['x'], c['y'], c['z']), usable_s=[r1(wet[r]), None])
# one flight per stair: chain clusters whose head meets the next one's foot
flights = []
for c in sorted(pit_stairs, key=lambda c: (c['room'], c['foot'][1])):
    for f_ in flights:
        h_ = f_[-1]['head']
        if f_[-1]['room'] == c['room'] and math.hypot(h_[0] - c['foot'][0], h_[2] - c['foot'][2]) < 40 and abs(h_[1] - c['foot'][1]) < 12:
            f_.append(c); break
    else: flights.append([c])
for f_ in flights:
    c = dict(room=f_[0]['room'], foot=f_[0]['foot'], head=f_[-1]['head'], steps=sum(x['steps'] for x in f_), via=[x['head'] for x in f_[:-1]])
    if c['steps'] < 4 or c['foot'][1] > BOT[c['room']][0] + 10: continue
    hy = c['head'][1]
    add_exit('treppe', c['room'], *c['foot'], stand=tuple(c['head']), stand_room=c['room'], head=P3(*c['head']), via=[P3(*v) for v in c['via']], steps=c['steps'],
             note='Stock-Treppe im Hallenbecken: man laeuft aus dem Wasser', dh_bg=0.0,
             usable_s=[r1(wet[c['room']]), time_level(c['room'], hy + FD)])
kept = []
for m in sorted(merged, key=lambda m: -m['len']):
    if not (m['headroom_ok'] and m['reach_ok']): continue
    if m['yb'] - m['ya'] < 60: continue                # the low stair-side ledges duplicate the stairs themselves
    if any(k_['room'] == m['room'] and abs(k_['yb'] - m['yb']) < 3 and math.hypot(k_['x'] - m['x'], k_['z'] - m['z']) < 70 for k_ in kept): continue
    kept.append(m)
for m in sorted(kept, key=lambda m: (m['room'], m['yb'])):
    win = window_times(m['room'], m['yb'] - CLIMB, m['yb'] + FD)
    lx, lz = m['x'] + m['nx'] * (m['off'] + 8), m['z'] + m['nz'] * (m['off'] + 8)
    add_exit('kante', m['room'], m['x'], m['yb'], m['z'], stand=(lx, m['yb'], lz), stand_room=m['ledge_room'], edge_len_bg=r1(m['len']), facing=[r1(m['nx'], 2), r1(m['nz'], 2)],
             ledge=r1(m['yb']), pit_floor=r1(m['ya']), dh_at_floor_bg=r1(m['yb'] - m['ya']),
             climb_from_water_level=r1(m['yb'] - CLIMB), note='Kante: hochziehen, sobald das Wasser hoechstens %.0f cm darunter steht' % CLIMB_MAX_CM,
             usable_s=win)
for s_ in steps_out:
    np_ = s_['new_pad']
    add_exit('stufe_neu', s_['room'], *s_['head'], stand=(np_['pos']['bg'][0], s_['top'], np_['pos']['bg'][2]), stand_room=s_['room'],
             foot=P3(*s_['foot']), step='S%d' % (steps_out.index(s_) + 1),
             note='neuer Stufenblock (Stand-/Ausstiegspunkt im Endzustand)', dh_bg=0.0, usable_s=[r1(wet[s_['room']]), None])
# pads: each exit its own stock pad at its stand point (never a door's bound pad); S1 gets its new pad
PAD_MAX = 60.0
pairs = []
for k, e in enumerate(exits):
    if e['kind'] == 'stufe_neu': continue
    sx, sy, sz = e['stand']['bg']
    for p_ in G.pads:
        if p_['pad'] >= 10000 or p_['pad'] in DOOR_PADS or p_['floor'] is None or p_['room'] != e['stand_room']: continue
        if abs(p_['floor'] - sy) > 6: continue          # same floor level as the stand point
        d_ = math.dist((sx, sy, sz), (p_['pos'][0], p_['floor'], p_['pos'][2]))
        if d_ <= PAD_MAX: pairs.append((d_, k, p_['pad']))
used_p = set(); got = {}
for d_, k, pn in sorted(pairs):
    if k in got or pn in used_p: continue
    got[k] = (d_, pn); used_p.add(pn)
PADS = {p_['pad']: p_ for p_ in G.pads}
def pad_info(pn, d_):
    p_ = PADS[pn]; return dict(pad=pn, kind='pad', dist_bg=r1(d_), room=p_['room'], floor=r1(p_['floor'], 2),
                               dry_until_s=dry_until(p_['room'], p_['floor']), depth_end_cm=depth_end_cm(p_['floor']))
for k, e in enumerate(exits):
    if e['kind'] == 'stufe_neu':
        s_ = steps_out[int(e['step'][1:]) - 1]; np_ = s_['new_pad']
        e['pad'] = dict(pad=np_['pad'], kind='neu', dist_bg=0.0, room=np_['room'], floor=np_['floor'],
                        dry_until_s=dry_until(np_['room'], np_['floor']), depth_end_cm=depth_end_cm(np_['floor']))
    elif k in got: e['pad'] = pad_info(got[k][1], got[k][0])
    else: e['pad'] = None; e['pad_note'] = 'kein freies passendes Pad (<= %g BG, gleiche Ebene, kein Tür-Pad): nur Koordinate' % PAD_MAX
# truly dry pads at the end, and the pads the NPC bot named
dry_pads = [dict(pad=p_['pad'], room=p_['room'], floor=r1(p_['floor'], 2), above_end_cm=r1((p_['floor'] - LMAX) * CM, 0))
            for p_ in G.pads if p_['pad'] < 10000 and p_['room'] in P_ROOMS and p_['floor'] is not None and p_['floor'] >= LMAX]
npc_check = []
for pn in (228, 193, 368):
    p_ = PADS[pn]
    npc_check.append(dict(pad=pn, room=p_['room'], floor=r1(p_['floor'], 2), dry_at_end=p_['floor'] >= LMAX,
                          depth_end_cm=depth_end_cm(p_['floor']), dry_until_s=dry_until(p_['room'], p_['floor'])))
side_rooms = [r for r in P_ROOMS if P_ROOMS.index(r) >= P_ROOMS.index(6)]
shallow = min((p_ for p_ in G.pads if p_['pad'] < 10000 and p_['room'] in side_rooms and p_['floor'] is not None), key=lambda p_: LMAX - p_['floor'])
start_side_note = dict(rooms=side_rooms, highest_floor=max(max(q[1] for i in G.byroom[r] for q in G.T[i]['pts']) for r in side_rooms),
                       dry_pads=[d_ for d_ in dry_pads if d_['room'] in side_rooms], shallowest_pad_depth_cm=depth_end_cm(shallow['floor']))
# ---------------------------------------------------------------- 9. per-room table
def tfrac(r, f):
    lo = BOT[r][0]; return time_level(r, lo + f * (LMAX - lo))
def keyframes_of(r):
    """floor until the water arrives, then the simplified curve; the arrival point is always a keyframe"""
    t0, y0 = wet[r], BOT[r][0]
    tail = [(t0, y0)] + [p for p in hist[r] if p[0] > t0 + 1e-9]
    kf = simplify(tail, 0.5)
    kf = [(t0, y0)] + kf[1:]
    if t0 > 0: kf = [(0.0, y0)] + kf
    return [[r1(t_, 2), r1(h_, 1)] for t_, h_ in kf]
rooms_out = []
for k, r in enumerate(P_ROOMS):
    fl = rfloor(r); hs = hist[r]
    rates = [(h1 - h0) / max(t1 - t0, 1e-9) for (t0, h0), (t1, h1) in zip(hs, hs[1:]) if t0 >= wet.get(r, 0)]
    win = []
    for a_ in range(0, len(rates), 10): win.append(sum(rates[a_:a_ + 10]) / len(rates[a_:a_ + 10]))
    t_w = wet.get(r); t95 = tfrac(r, 0.95)
    mean = (0.95 * (LMAX - BOT[r][0])) / max(t95 - t_w, 1e-9) if t_w is not None and t95 else None
    status = 'Tauchpassage' if air_final[r] < AIRN else ('schwimmen' if r in deep_rooms(LMAX) else 'waten')
    rooms_out.append(dict(
        order=k, room=r, role='Spiralhoehle (Quelle)' if r == shaft else ('Lift' if r == lift_room else ''),
        entry_portal=ENTRY[r], from_room=P_ROOMS[k - 1] if k else None, entry_sill=PORT[ENTRY[r]]['sill'] if ENTRY[r] is not None else None,
        exit_portal=nextp.get(r), exit_sill=PORT[nextp[r]]['sill'] if r in nextp else None,
        stan_floor=[r1(fl[0]), r1(fl[1])], basin_bottom=r1(BOT[r][0]), ceiling_max=room_ceil[r] and r1(room_ceil[r]),
        arrival_s=r1(t_w, 2), spill_out_s=r1(spill_at[(nextp[r], r)][0]) if r in nextp and (nextp[r], r) in spill_at else None,
        merged_s=r1(merge_at[r]) if r in merge_at else None, t50_s=tfrac(r, 0.5), t95_s=t95, full_s=r1(full[r]) if r in full else None,
        max_level_bg=LMAX, max_level_world_cm=W_(LMAX), max_depth_cm=r1((LMAX - BOT[r][0]) * CM, 0),
        air_at_max_cm=r1(air_final[r] * CM, 0) if air_final[r] < 1e8 else None, status=status,
        rise_mean_cm_s=r1(mean * CM, 1) if mean else None, rise_peak_cm_s=r1(max(win) * CM, 1) if win else None,
        volume_m3=r1(V(r, LMAX), 1), path_m=r1(((cum[k + 1] if k + 1 < len(cum) else cum[k]) - cum[k]) * u2m, 1),
        keyframes=keyframes_of(r)))
# doors on the path portals: Main has to keep them open (or the water stops there)
import re as _re
_bc = (ROOT / 'src/bondconstants.h').read_text()
def model_name(m):
    for nm in ('PROP_SILO_LIFT_DOOR', 'PROP_DOOR_EYELID', 'PROP_DOOR_IRIS', 'PROP_VERTDOOR'):
        if enum_index('src/bondconstants.h', nm) == m: return nm
    return 'model %d' % m
doors_out = [dict(setup_index=d['setup_index'], model=d['model'], model_name=model_name(d['model']), portal=d['portal'],
                  rooms=PORT[d['portal']]['rooms'], bound_pad=d['bound_pad'], doorType=d['doorType'])
             for d in G.d['doors'] if d['portal'] in PORT]
# ---------------------------------------------------------------- 10. write
data = dict(
    level='Caverns', mode='Solo, Story', source='live aus dem Stock-ROM (build_dump.sh) + Strahlproben auf die echten Raumdreiecke',
    live_counts=dict(portals=G.d['portal_count'], room_slots=G.d['room_slots'], rooms_loaded=G.d['rooms_loaded'], stan_tiles=len(G.T),
                     pads=G.d['pad_count'], bound_pads=G.d['bound_pad_count'], doors=len(G.d['doors'])),
    units=dict(bg='autorierte/BG-Einheiten = stan-Rohkoordinaten', world='cm, world = bg / scale', scale=SC, cm_per_bg=r1(CM, 4)),
    bond=dict(eye_h_world=C['eyeh'], float_depth_bg=r1(FD, 2), air_need_bg=r1(AIRN, 2), stand_h_bg=r1(STAND, 2)),
    params=dict(margin_cm=MARGIN_CM, climb_max_cm=CLIMB_MAX_CM, climb_max_bg=r1(CLIMB, 2), v_front_m_s=V_FRONT, swim_max_m=SWIM_MAX_M,
                spring_m3_s=r1(Q, 2), time_scale=1.0, time_scale_note='Main kann alle Zeiten mit einem Faktor skalieren (z. B. 0.5 = doppelt so schnell)'),
    spiral=dict(room=shaft, turns=r1(turns, 2), floor_min=r1(min(shaft_ys)), floor_max=r1(max(shaft_ys)), basin_bottom=r1(BOT[shaft][0]),
                spring=P3(*SRC), v20_shaft=v20['shaft'], v20_hall=v20['hall']),
    lift=dict(room=lift_room, portal=lift_portal, spawn_pad=G.d['spawn_pad'], spawn_room=spawn_room),
    final_level=dict(bg=LMAX, world_cm=W_(LMAX), crest_bg=crest, crest_portal=crest_portal, wanted_bg=r1(LMAX_WANT, 2), limited_by_air_in_room=air_limited_by),
    path=[r for r in P_ROOMS],
    portals=[dict(portal=pi, rooms=PORT[pi]['rooms'], sill=PORT[pi]['sill'], top=PORT[pi]['top'], width_bg=PORT[pi]['width'],
                  centre=P3(*PORT[pi]['centre']), submerged_at_end=PORT[pi]['top'] < LMAX + AIRN,
                  first_spill_s=r1(spill_at[(pi, P_ROOMS[P_ROOMS.index(PORT[pi]['rooms'][0] if PORT[pi]['rooms'][1] in P_ROOMS[P_ROOMS.index(PORT[pi]['rooms'][0]) + 1:] else PORT[pi]['rooms'][1])])][0])
                  if any(key[0] == pi for key in spill_at) else None) for pi in PORT],
    rooms=rooms_out, doors_on_path=doors_out, exits=exits, door_pads=sorted(DOOR_PADS),
    dry_pads_at_end=dry_pads, npc_pad_check=npc_check, start_side=start_side_note,
    steps=[{k: v for k, v in s_.items()} | dict(id='S%d' % (i + 1)) for i, s_ in enumerate(steps_out)],
    step_rejects=step_rejects, stretches_final=[dict(rooms=s_['rooms'], len_m=r1(s_['len_m'])) for s_ in stretches],
    t_end_s=r1(T_END), total_volume_m3=r1(VT, 0))
(OUT / 'flut_daten.json').write_text(json.dumps(data, indent=1, ensure_ascii=False))
print('wrote', OUT / 'flut_daten.json', 'rooms', len(rooms_out), 'exits', len(exits), 'steps', len(steps_out), 't_end', r1(T_END))
# ---------------------------------------------------------------- 11. FLUT_ENTWURF.md (German)
def f(v, n=1, dash='–'):
    if v is None: return dash
    return ('%.' + str(n) + 'f') % v
def xyz(p): return '(%s, %s, %s)' % tuple(f(v, 0) for v in p['bg'])
def xyzw(p): return '(%s, %s, %s)' % tuple(f(v, 0) for v in p['world_cm'])
STAT = {'Tauchpassage': 'Tauchstrecke', 'schwimmen': 'schwimmen', 'waten': 'waten (stehen)'}
L = []
A_ = L.append
A_('# Caverns – Flut-Entwurf für v26 (Level-Design-Daten)\n')
A_('Erzeugt von `port/tools/designer_flood/flut_design.py` aus dem Stock-ROM (Räume, Portale, stan, Pads live gelesen, '
   'Decken und Hohlräume per Strahlprobe auf die echten Raumdreiecke). Nichts ist im ROM geändert; alles hier ist Laufzeit-Hook-Datenmaterial für Main.\n')
lc = data['live_counts']
A_('**Level:** Caverns (Solo/Story). v20 (`port/src/port_flood20.c`) zielt per Code eindeutig auf Caverns: Halle = Räume %s, Schacht = Raum %d, '
   'Sperre auf Portal 11. Der Code prüft überall `LEVELID_CAVERNS` und läuft nur in 007/Solo. Mit „in control“ ist also diese Caverns-Mechanik gemeint; in Control gibt es keine Flut.\n' % (v20['hall'], v20['shaft']))
A_('**Live gelesen:** %d Portale, %d Raum-Slots (%d geladen), %d stan-Kacheln, %d Pads, %d Bound-Pads, %d Türen. Spawn-Pad %d in Raum %d.\n'
   % (lc['portals'], lc['room_slots'], lc['rooms_loaded'], lc['stan_tiles'], lc['pads'], lc['bound_pads'], lc['doors'], G.d['spawn_pad'], spawn_room))
A_('**Einheiten:** BG = autorierte Einheiten = stan-Rohkoordinaten. Welt (cm) = BG / %.8f, also 1 BG ≈ %.3f cm. Koordinaten stehen als (x, y, z) in BG, '
   'Welt-cm in der JSON.\n' % (SC, CM))
A_('![Plan: Ankunftszeit je Kachel, Ausstiege, Stufe S1](flut_plan.png)\n\n(`plan_png.py` erzeugt das Bild aus `flut_daten.json`.)\n')
A_('## 1. Das v20-Modell (kurz)\n')
A_('- Halle 12+13 (Beckenboden %d) füllt sich zuerst bis zur Schwelle %d, dann laufen Halle und Schacht 16 gemeinsam bis %d hoch.\n'
   '- Die Startseite bleibt trocken (Tür auf Portal 11 = 12|11 gesperrt). Darum „kommt das Wasser von unten“: Es steigt in der Halle gleichmäßig aus dem Boden.\n'
   '- Auftrieb: Füße = Oberfläche + %g − Augenhöhe; Luft %g s, dann Ertrinken; je Raum ein durchscheinendes Oberflächengitter.\n'
   % (v20['hall_floor'], v20['sill'], v20['top'], C['eye_above'], C['air_s']))
A_('## 2. Quelle, Weg, Ziel\n')
A_('- **Spiralhöhle = Raum %d.** Ihr Boden windet sich %.2f-mal um die Mitte (stan y %d … %d), offener Kern bis %d. '
   'Die Quelle sitzt am tiefsten Punkt der Spirale: %s, Welt %s.\n' % (shaft, turns, min(shaft_ys), max(shaft_ys), BOT[shaft][0], xyz(data['spiral']['spring']), xyzw(data['spiral']['spring'])))
A_('- **Lift = Raum %d** (Spawn-Raum, hinter Portal %d mit PROP_SILO_LIFT_DOOR).\n' % (lift_room, lift_portal))
A_('- **Fließweg (echte Portalkette, BFS):** ' + ' → '.join('%d' % r if k == 0 else '[P%d] %d' % (ENTRY[r], r) for k, r in enumerate(P_ROOMS)) + '\n')
A_('- **Endpegel %s BG (Welt %s cm).** Der höchste Sattel auf dem Weg ist Portal %d mit %s. Gewünscht wäre Sattel + %g cm = %s; gedeckelt wird er von der Luft in Raum %s, '
   'die dort zum Atmen reichen muss. Hinter den Startraum fließt nichts ab (keine Öffnung eines Wegraums zu einem Nachbarraum unter dem Endpegel).\n'
   % (f(LMAX, 0), f(W_(LMAX), 0), crest_portal, f(crest, 0), MARGIN_CM, f(LMAX_WANT, 1), air_limited_by))
A_('- **Füllen vor Überlaufen:** Jeder Raum steigt erst bis zur Schwelle des nächsten Portals, dann läuft er über, und zwar erst, nachdem die Wasserfront den Raum durchquert hat '
   '(%g m/s über die echte Strecke Eintritts→Austrittsportal). Der Überlauf ist durch ein freies Wehr mit der echten Portalbreite begrenzt. Hat ein unterer See die Schwelle erreicht, '
   'verschmilzt er mit dem oberen. Quellstärke %.1f m³/s (v20-Hallenrate %g cm/s × Beckenfläche); Gesamtvolumen %.0f m³.\n' % (V_FRONT, Q, C['rate_hall'], VT))
A_('## 3. Räume auf dem Weg\n')
A_('Zeiten in s ab Auslösung. „Ankunft“ = erstes Wasser im Raum; „über“ = Raum läuft ins nächste Portal über; t50/t95 = halbe bzw. 95 % Endtiefe. '
   'Höhen in BG (Welt-cm in der JSON). Steigrate in cm/s (Mittel bis t95 / Spitze über 5 s).\n')
A_('| # | Raum | von (Portal) | Schwelle ein | Boden | Ankunft | über (Portal, Schwelle) | t50 | t95 | max. Pegel | Tiefe cm | Luft cm | Steigen Ø/max | Weg m | Zustand |')
A_('|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|')
for ro in rooms_out:
    A_('| %d | %d%s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s / %s | %s | %s |' % (
        ro['order'], ro['room'], ' (%s)' % ('Spirale' if ro['room'] == shaft else 'Lift') if ro['role'] else '',
        '–' if ro['from_room'] is None else '%d (P%d)' % (ro['from_room'], ro['entry_portal']), f(ro['entry_sill'], 0), f(ro['basin_bottom'], 0),
        f(ro['arrival_s']), '–' if ro['exit_portal'] is None else '%s (P%d, %s)' % (f(ro['spill_out_s']), ro['exit_portal'], f(ro['exit_sill'], 0)),
        f(ro['t50_s']), f(ro['t95_s']), f(LMAX, 0), f(ro['max_depth_cm'], 0),
        'offen' if ro['air_at_max_cm'] is None else ('keine' if ro['status'] == 'Tauchpassage' else f(ro['air_at_max_cm'], 0)),
        f(ro['rise_mean_cm_s']), f(ro['rise_peak_cm_s']), f(ro['path_m']), STAT[ro['status']]))
A_('\nDer Raum %d hat keine Decke im Strahlbereich (offener Schacht). Die Pegelkurven je Raum stehen als Keyframes `[t, y]` in `flut_daten.json` (`rooms[].keyframes`, '
   'linear zu interpolieren, Fehler ≤ 0,5 BG). Damit kann Main v26 direkt treiben, ohne die Simulation nachzubauen. '
   'Wenn ein See auf den leeren Boden des nächsten Raums überläuft, sinkt er kurz um bis zu ~8 cm ab (9/10 bei 135 s). Das ist gewollt: Die Wasserfront läuft sichtbar weiter.\n' % shaft)
A_('**So läuft es ab:** Zuerst füllt sich der Spiralkern (0–%.0f s), sichtbar von unten in der Spirale. Dann läuft er über P14/P13 und stürzt ab %.0f s in das Hallenbecken (13, dann 12), '
   'das bis ~%.0f s auf die Laufstegkante %d steigt. Ab %.0f s schwappt es über P11 in den Gang 11/10 und läuft Raum für Raum zur Startseite: 9 (%.0f s), 8 (%.0f s), 7 (%.0f s), '
   '6 (%.0f s), 5 (%.0f s), über den Sattel P%d in 4 (%.0f s) und durch 3, 2, 1 bis zum Lift (%.0f s). Vorn bleibt es flach (%s cm im Lift); die letzten %.0f cm über dem Sattel laufen nur noch als Rinnsal '
   'über P%d und brauchen bis ~%.0f s. Wenn das zu träge ist: `params.time_scale` (z. B. 0,5) skaliert alle Zeiten.\n'
   % (spill_at[(14, 16)][0], first_in and wet[13], time_level(12, pit_sill) or 0, pit_sill, wet[11], wet[9], wet[8], wet[7], wet[6], wet[5], crest_portal, wet[4], wet[lift_room],
      f(rooms_out[-1]['max_depth_cm'], 0), (LMAX - crest) * CM, crest_portal, T_END))
A_('### Portale auf dem Weg\n')
A_('| Portal | Räume | Schwelle | Sturz | Breite BG | erster Überlauf s | am Ende unter Wasser |')
A_('|---|---|---|---|---|---|---|')
for po in data['portals']:
    A_('| P%d | %d|%d | %s | %s | %s | %s | %s |' % (po['portal'], po['rooms'][0], po['rooms'][1], f(po['sill'], 0), f(po['top'], 0), f(po['width_bg'], 0), f(po['first_spill_s']), 'ja (tauchen)' if po['submerged_at_end'] else 'nein'))
A_('\n**Türen auf dem Weg** (müssen für die Flut offen bleiben oder offen gehalten werden, sonst stoppt das Wasser dort):\n')
for d_ in doors_out:
    A_('- Setup-Objekt %d, %s auf P%d (%d|%d), Bound-Pad %d' % (d_['setup_index'], d_['model_name'], d_['portal'], d_['rooms'][0], d_['rooms'][1], d_['bound_pad']))
A_('\nDie v20-Sperre auf P11 muss in v26 entfallen, sonst erreicht das Wasser die Startseite nie.\n')
A_('## 4. Ausstiegsstellen\n')
A_('**Vorschlag maximale Ausstiegshöhe: %g cm** (%.1f BG) von der Wasseroberfläche bis zur Kantenoberkante. Zum Vergleich: Schwimmtiefe der Füße %.0f cm (%.1f BG), '
   'Stehhöhe mit Kopf %.0f cm (%.1f BG). Eine Kante ist also erreichbar, sobald das Wasser höchstens %g cm darunter steht, und sinnvoll, bis sie %.0f cm unter der Oberfläche liegt '
   '(dann steht man einfach darauf).\n' % (CLIMB_MAX_CM, CLIMB, FD * CM, FD, STAND * CM, STAND, CLIMB_MAX_CM, FD * CM))
A_('„Standpunkt“ = wo Bond nach dem Ausstieg steht. „trocken bis“ = bis wann der Standpunkt trocken ist (– = bleibt bis zum Ende trocken). '
   'Wassertiefe am Ende jeweils am Standpunkt und am Pad (Endpegel %s BG). Pads sind nie Tür-Bound-Pads, und jedes Pad gehört nur zu einem Ausstieg.\n' % f(LMAX, 0))
A_('| ID | Art | Raum | Ausstieg BG | Standpunkt BG (Raum) | Kante/Richtung | Höhenunterschied | nutzbar (s) | trocken bis t | Wassertiefe Ende Standpunkt | Pad | trocken bis t (Pad) | Wassertiefe Ende am Pad |')
A_('|---|---|---|---|---|---|---|---|---|---|---|---|---|')
KIND = {'ufer': 'Ufer (trocken)', 'stehufer': 'Stehufer (Watwasser)', 'treppe': 'Treppe (Stock)', 'kante': 'Kante hochziehen', 'stufe_neu': 'neue Stufe S1'}
def tt(v): return '– (bleibt trocken)' if v is None else '%s s' % f(v, 0)
for e in exits:
    if e['kind'] == 'kante':
        edge = 'L %s, nach (%s, %s)' % (f(e['edge_len_bg'], 0), f(e['facing'][0], 2), f(e['facing'][1], 2))
        dh = 'Kante %s über Beckenboden %s (%s BG); ab Pegel %s ≤ %g cm' % (f(e['ledge'], 0), f(e['pit_floor'], 0), f(e['dh_at_floor_bg'], 0), f(e['climb_from_water_level'], 0), CLIMB_MAX_CM)
    elif e['kind'] == 'treppe':
        edge = '%d Stufen' % e['steps']; dh = '0 (man läuft heraus)'
    elif e['kind'] in ('ufer', 'stehufer'):
        edge = 'Schwimmende an der Rampe, L %s' % f(e['edge_len_bg'], 0); dh = '0 (Rampe)'
    else:
        edge = 'Fuß %s' % xyz(e['foot']); dh = '0 (Treppe)'
    us = e['usable_s']; uss = '–' if not us else '%s – %s' % (f(us[0], 0), 'Ende' if us[1] is None else f(us[1], 0))
    pd = e['pad']
    if pd: pds = ('**neues Pad %d**' % pd['pad'] if pd['kind'] == 'neu' else 'Pad %d' % pd['pad']) + ' (%s BG)' % f(pd['dist_bg'], 0); pdt = tt(pd['dry_until_s']); pdd = '%s cm' % f(pd['depth_end_cm'], 0)
    else: pds = 'nur Koordinate'; pdt = '–'; pdd = '–'
    A_('| %s | %s | %d | %s | %s (%d) | %s | %s | %s | %s | %s cm | %s | %s | %s |' % (e['id'], KIND[e['kind']], e['room'], xyz(e['pos']), xyz(e['stand']), e['stand_room'],
       edge, dh, uss, tt(e['dry_until_s']), f(e['depth_end_cm'], 0), pds, pdt, pdd))
A_('\nDie Becken-Ausstiege (Treppen, Kanten) sind nur während des Anstiegs Ausstiege; nach ~%.0f s sind sie überflutet. Im Endzustand bleiben das Ufer A1 in der Spirale (trocken), '
   'das Stehufer A2 (Schwimmen endet in Raum 6, danach Watwasser bis zum Lift) und die Stufe S1 (Stand mit Kopf über Wasser).\n'
   % max(e['dry_until_s'] or 0 for e in exits if e['kind'] in ('kante', 'treppe')))
A_('### Wirklich trockene Pads am Ende (Boden ≥ %s BG)\n' % f(LMAX, 0))
A_('- Nur in der Spirale (Raum %d): %d Pads, das tiefste Pad %d liegt %s cm über dem Endpegel. Die Pads nahe dem Wasser sind: %s.\n'
   % (shaft, len(dry_pads), min(dry_pads, key=lambda d_: d_['above_end_cm'])['pad'], f(min(d_['above_end_cm'] for d_ in dry_pads), 0),
      ', '.join('Pad %d (+%s cm)' % (d_['pad'], f(d_['above_end_cm'], 0)) for d_ in sorted(dry_pads, key=lambda d_: d_['above_end_cm'])[:5])))
A_('- **Startseite (Räume %s): kein trockener Boden.** Der höchste Boden liegt bei %s BG, unter dem Endpegel; jedes Pad dort steht am Ende mindestens %s cm im Wasser. '
   'Das ist zwingend: Damit Wasser über den Sattel P%d (%s) bis zum Lift läuft, muss der Pegel über dem Sattel liegen. Wachen stehen dort im Watwasser, und das geht, weil man erst ab %s cm schwimmt.\n'
   % (', '.join(map(str, start_side_note['rooms'])), f(start_side_note['highest_floor'], 0), f(start_side_note['shallowest_pad_depth_cm'], 0), crest_portal, f(crest, 0), f(FD * CM, 0)))
A_('- Gegenprüfung der vom NPC-Bot genannten Pads:\n')
for n_ in npc_check:
    A_('  - Pad %d (Raum %d, Boden %s): %s' % (n_['pad'], n_['room'], f(n_['floor'], 1),
       'trocken bis zum Ende ✔' if n_['dry_at_end'] else 'NICHT trocken: ab %s s nass, am Ende %s cm Wasser' % (f(n_['dry_until_s'], 0), f(n_['depth_end_cm'], 0))))
A_('')
A_('**Endzustand (%s BG):** Schwimmbare Strecken mit Luft zwischen Tauchstellen und Ausstiegen:\n' % f(LMAX, 0))
for s_ in stretches:
    A_('- Räume %s: %.1f m' % (', '.join(map(str, s_['rooms'])), s_['len_m']))
A_('\nRegel: Keine Schwimmstrecke mit Luft länger als %g m ohne Stand- oder Ausstiegspunkt.\n' % SWIM_MAX_M)
A_('## 5. Neue Stufe(n)\n')
if not steps_out: A_('Keine nötig.\n')
for i, s_ in enumerate(steps_out):
    A_('### S%d – Stufenblock in Raum %d (Gang zwischen P%d und P%d)\n' % (i + 1, s_['room'], ENTRY[s_['room']], nextp[s_['room']]))
    A_('Grund: Die Strecke %s ist im Endzustand %.1f m lang und hat weder Kante noch Ufer (Boden überall %s, %.0f cm unter Wasser). '
       'Der Block macht Raum %d zum Rastpunkt mit Kopf über Wasser und ist während des Anstiegs eine Treppe aus dem Wasser.\n'
       % ('/'.join(map(str, s_['stretch_rooms'])), s_['stretch_m'], f(s_['base'], 0), (LMAX - s_['base']) * CM, s_['room']))
    A_('- Stock-Rhythmus wie die Beckentreppen (live gemessen): Steigung %g BG (%.0f cm), Auftritt %.1f BG (%.0f cm), %d Stufen, Lauf %.1f BG, Tiefe %.0f BG (%.0f cm).\n'
       '- An der Wand bei x = %s, Lauf entlang (%s, %s), Block ragt nach (%s, %s) in den Gang. Fuß %s, oberste Stufe %s auf y = %s (Welt %s cm). '
       'Augen stehen dort %s cm über dem Endpegel.\n'
       '- Texturen aus Raum %d, Display-Liste: Auftritte 0x%x (Boden darunter), Setzstufen und Seiten 0x%x (Wand dahinter).\n'
       '- Geometrie: %d Vertices, %d Quads (Auftritt, Vorderseite, Setzstufe je Stufe, Abschluss). Alles in `flut_daten.json → steps[%d]`.\n'
       % (s_['rise'], s_['rise'] * CM, s_['tread'], s_['tread'] * CM, s_['steps'], s_['run'], s_['depth'], s_['depth'] * CM,
          f(s_['foot'][0] - s_['inward'][0] * s_['depth'] / 2, 0), f(s_['along'][0], 0), f(s_['along'][1], 0), f(s_['inward'][0], 0), f(s_['inward'][1], 0),
          '(%s, %s, %s)' % tuple(f(v, 0) for v in s_['foot']), '(%s, %s, %s)' % tuple(f(v, 0) for v in s_['head']), f(s_['top'], 0), f(W_(s_['top']), 0),
          f(s_['eye_above_final_cm'], 0), s_['room'], s_['tex_floor'], s_['tex_wall'], len(s_['verts']), len(s_['faces']), i))
    A_('- Passprobe (echte Raumdreiecke und stan): ' + ', '.join('%s %s' % (k_, 'ok' if v_ else 'FEHLER') for k_, v_ in s_['checks'].items()) + '.\n')
    st = s_['stan']; np_ = s_['new_pad']
    A_('- **Lauffläche (stan), neu:** %d Dreiecke in Raum %d: %s. Sie ersetzen die Stock-Bodenkacheln %s, deren Fläche minus Grundfläche neu trianguliert ist '
       '(gleiche Außenkanten). Neue Namen %s … %s; die Nummern sind live frei. Links: Rampe ↔ Boden an der Fußkante, Rampe ↔ Podest, sonst Wand. '
       'Nachbarn, die neu verlinkt werden müssen: %s. Volle Daten: `steps[%d].stan`.\n'
       % (len(st['new_tiles']), s_['room'], ', '.join('%d× %s' % (sum(1 for t_ in st['new_tiles'] if t_['kind'] == k_), k_) for k_ in ('rampe', 'podest', 'boden')),
          ', '.join('%s (#%d)' % (x['name'], x['i']) for x in st['replaces']), st['new_tiles'][0]['name'], st['new_tiles'][-1]['name'],
          '; '.join('%s: %s → %s' % (x['tile'], x['old'], x['new']) for x in st['relink_neighbours']), i))
    A_('- **Neues Pad %d** auf der obersten Stufe: pos %s (Welt %s), up (0, 1, 0), look (%s, 0, %s) in den Gang, plink `%s` (Podest-Kachel). '
       'Der Abstand des Pads über dem Boden (%s BG) ist der Median der Stock-Pads. Trocken bis %s, am Ende steht es %s cm unter Wasser: '
       'Eine trockene Stufe passt in Raum 9 nicht, weil die Decke (max. %s) über einem trockenen Podest keine Stehhöhe ließe. Als Ziel für Wachen taugt es also bis ~%s s.\n'
       % (np_['pad'], xyz(np_['pos']), xyzw(np_['pos']), f(np_['look'][0], 0), f(np_['look'][2], 0), np_['plink'], f(PAD_DY, 0),
          tt(dry_until(s_['room'], s_['top'])), f(depth_end_cm(s_['top']), 0), f(room_ceil[s_['room']], 1), f(dry_until(s_['room'], s_['top']), 0)))
hall_rej = [x for x in step_rejects if x['room'] not in [s_['room'] for s_ in steps_out]]
WHY = {'wall edge shorter than the stair run': 'Wand kürzer als der Lauf', 'footprint_on_room_floor': 'Grundfläche nicht auf ebenem Boden',
       'headroom_on_top_step': 'keine Kopffreiheit über der obersten Stufe', 'passage_beside_free': 'Durchgang daneben zu eng',
       'footprint_free_of_walls': 'Wand in der Grundfläche', 'no_pad_inside': 'Pad in der Grundfläche', 'away_from_portals_40': 'zu nah am Portal'}
if hall_rej:
    rr_ = sorted({x['room'] for x in hall_rej}); cnt = collections.Counter()
    for x in hall_rej:
        for w_ in ([x['why']] if isinstance(x['why'], str) else x['why']): cnt[WHY.get(w_, w_)] += 1
    dive = [r for r in P_ROOMS if air_final[r] < AIRN]
    A_('Kein Block in Raum %s. Die Strecke dort ist mit %.1f m knapp über der Regel, aber alle %d geprüften Wandstücke scheitern an der Passprobe (%s). '
       'Im Endzustand gibt es dort nur %s cm Luft. Die Halle bleibt Schwimmzone. Heraus kommt man vor ~%.0f s über die Laufstegkanten A5–A8, danach nur noch tauchend: '
       'über P11 → 11 (%.1f m tauchen) → 10 (Luftblase) → S1, oder über 13 → 14 (%.1f m tauchen) zur Spirale A1.\n'
       % (', '.join(map(str, rr_)), max(s_['len_m'] for s_ in stretches if set(s_['rooms']) & set(rr_)), len(hall_rej), ', '.join('%s ×%d' % kv for kv in cnt.most_common()),
          f(air_final[rr_[0]] * CM, 0), max(e['usable_s'][1] or 0 for e in exits if e['kind'] == 'kante'),
          next(ro['path_m'] for ro in rooms_out if ro['room'] == 11), sum(ro['path_m'] for ro in rooms_out if ro['room'] in (13, 14))))
A_('## 6. Für Main (v26)\n')
A_('- Quelle in Raum %d an %s, kein gleichmäßiger Anstieg von unten mehr. Pegel je Raum aus `rooms[].keyframes`; sie sind konsistent mit Böden, Schwellen und Füllen-vor-Überlaufen (siehe `check_flut.py`).\n' % (shaft, xyz(data['spiral']['spring'])))
A_('- Tauchstellen im Endzustand: Räume %s und die Portale %s. Luftblase in Raum 10 nur %s cm.\n' % (', '.join(str(r) for r in P_ROOMS if air_final[r] < AIRN),
   ', '.join('P%d' % po['portal'] for po in data['portals'] if po['submerged_at_end']), f(air_final[10] * CM, 0)))
A_('- Ausstieg: Kante greifbar, wenn Kante − Oberfläche ≤ %g cm und über der Kante %s BG Kopffreiheit sind. Die Kanten A5–A8 sind mit der Strahlprobe geprüft.\n' % (CLIMB_MAX_CM, f(STAND, 1)))
A_('- Nach Änderung prüfen: `python3 port/tools/designer_flood/check_flut.py <dumpdir> <flut_daten.json>`.\n')
(OUT / 'FLUT_ENTWURF.md').write_text('\n'.join(L) + '\n')
print('wrote', OUT / 'FLUT_ENTWURF.md')
