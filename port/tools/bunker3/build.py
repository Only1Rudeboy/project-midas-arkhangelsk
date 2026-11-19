"""Bunker 3 generator: layout -> geometry, baked light, stan, portals, stock cuts.
Writes build/bunker3.json (+ pickled meshes for previews). Run: python3 build.py"""
import json, math, pickle, random, hashlib, struct, sys, collections
from pathlib import Path
import numpy as np
import kit as K, geom as G, stanbuild as SB, layout as LY, bgroom as B
import s3k_detail as S3D
import shapely
from shapely.geometry import Polygon, box as sbox
from shapely.ops import unary_union

OUT = Path(__file__).with_name('build'); OUT.mkdir(exist_ok=True)
FIRST_ROOM = 1            # standalone (Option A): our rooms replace the whole Bunker 2 room table, 1..N
STAN_ID_BASE = 0xB30000   # new 24-bit stan ids (checked unused at runtime)
DATA = json.load(open(Path(__file__).with_name('data_sevb.json')))

# ------------------------------------------------------------------ maze
def make_maze():
    Mz = LY.MAZE; n = Mz['n']; rnd = random.Random(Mz['seed'])
    op = np.zeros((n, n), bool)
    cells = [(i, j) for i in range(1, n, 2) for j in range(1, n, 2)]
    start = (1, 1); op[start] = True; stack = [start]; seen = {start}
    while stack:
        i, j = stack[-1]
        nb = [(i+di, j+dj) for di, dj in ((2, 0), (-2, 0), (0, 2), (0, -2)) if 0 < i+di < n and 0 < j+dj < n and (i+di, j+dj) not in seen]
        if not nb: stack.pop(); continue
        a = rnd.choice(nb); op[(i+a[0])//2, (j+a[1])//2] = True; op[a] = True; seen.add(a); stack.append(a)
    # loops: knock out a few extra walls (labyrinth with several routes)
    walls = [(i, j) for i in range(1, n-1) for j in range(1, n-1) if not op[i, j] and (i+j) % 2 == 1]
    rnd.shuffle(walls)
    for w in walls[:6]: op[w] = True
    for (i, j) in ((10, 7), (1, 0), (7, 10), (1, 10), (10, 3)): op[i, j] = True     # entrances (V2, T4, G9, G10, hidden wall to G1)
    rects = {'G8': []}
    c = Mz['cell']
    for i in range(n):
        for j in range(n):
            if op[i, j]:
                r = (Mz['x0']+i*c, Mz['x0']+(i+1)*c, Mz['z0']+j*c, Mz['z0']+(j+1)*c)
                rects['G8'].append(tuple(map(float, r)))
    # the old breach to the generator hall: a 100-deep stub from cell (10, 3) to G1's west wall (hidden wall)
    rects['G8'].append((float(Mz['x0']+n*c), -250.0, float(Mz['z0']+3*c), float(Mz['z0']+4*c)))
    return op, rects

def resolve():
    op, mr = make_maze()
    for k, v in mr.items(): LY.ROOMS[k]['rects'] = v
    keys = list(LY.ROOMS)
    for i, k in enumerate(keys): LY.ROOMS[k]['id'] = FIRST_ROOM + i
    for k, r in LY.ROOMS.items():
        if r['kind'] == 'ustair':
            S = LY.STAIRS[k]; r['h'] = S['ytop'] - S['ybot'] + 158
    # door bookkeeping
    for d in LY.DOORS:
        d['side'] = {}; d['yfloor'] = {}; d['other_h'] = {}
        for me, other in ((d['a'], d['b']), (d['b'], d['a'])):
            if me not in LY.ROOMS: continue
            r = LY.ROOMS[me]; mid = (d['lo']+d['hi'])/2
            # which side of the plane is the room on
            probe = lambda s: (d['c']+s*1.0, mid) if d['axis'] == 'x' else (mid, d['c']+s*1.0)
            side = [s for s in (1, -1) if G.inside(r['rects'], *probe(s))]
            assert len(side) == 1, ('door not on the boundary of', me, d)
            d['side'][me] = side[0]
            y = d['y'] if d['y'] is not None else r['y']
            d['yfloor'][me] = y
            if other in LY.ROOMS:
                o = LY.ROOMS[other]
                d['other_h'][me] = (o['h'] if o['kind'] != 'ustair' else 158) + (o['y'] if d['y'] is None else d['y']) - y
            else: d['other_h'][me] = 158
        if d.get('stock') is not None:
            d['reveal'] = (d['c'], d['stock_plane'])
    return op

# ------------------------------------------------------------------ light bake (vectorised)
def hits(O, Dv, tmax, lo, hi):
    """O,Dv (M,3), tmax (M,), boxes lo/hi (B,3) -> (M,) any hit."""
    if len(lo) == 0: return np.zeros(len(O), bool)
    with np.errstate(divide='ignore', invalid='ignore'):
        inv = 1.0/np.where(np.abs(Dv) < 1e-12, 1e-12, Dv)
        t1 = (lo[None, :, :] - O[:, None, :])*inv[:, None, :]
        t2 = (hi[None, :, :] - O[:, None, :])*inv[:, None, :]
    tn = np.minimum(t1, t2).max(2); tf = np.maximum(t1, t2).min(2)
    h = (tn <= tf) & (tf > 1e-2) & (tn < tmax[:, None] - 1e-2)
    return h.any(1)
EMIT_EXP = 0.7
HEMI = None
def bake(mesh, lights, occ, amb, planes, gain=1.0):
    global HEMI
    if HEMI is None:
        rng = np.random.default_rng(11); v = rng.normal(size=(64, 3)); HEMI = v/np.linalg.norm(v, axis=1)[:, None]
    keys = {}; V = []; N = []; F = []
    for t in mesh.t:
        for v in t['v']:
            k = (round(v[0], 1), round(v[1], 1), round(v[2], 1), round(t['n'][0], 2), round(t['n'][1], 2), round(t['n'][2], 2), t['lit'], t['glow'], t['occl'])
            if k not in keys: keys[k] = len(V); V.append(v[:3]); N.append(t['n']); F.append((t['lit'], t['glow'], t['occl']))
            v.append(keys[k]) if len(v) == 5 else None
    V = np.array(V, float); N = np.array(N, float); nv = len(V)
    lit = np.array([f[0] for f in F]); glow = np.array([f[1] for f in F]); occl = np.array([f[2] for f in F])
    lo = np.array([o[0] for o in occ], float).reshape(-1, 3); hi = np.array([o[1] for o in occ], float).reshape(-1, 3)
    Q = V + N*1.5
    C = np.zeros((nv, 3))
    for L in lights:
        d = L.p[None, :] - Q; dist = np.linalg.norm(d, axis=1); d /= np.maximum(dist, 1e-6)[:, None]
        lam = (d*N).sum(1); m = (lam > 0) & (dist < L.r)
        idx = np.nonzero(m)[0]
        if not len(idx): continue
        sh = np.zeros(len(idx), bool)
        if len(lo):
            near = np.nonzero(occl[idx])[0]
            if len(near): sh[near] = hits(Q[idx][near], d[idx][near], dist[idx][near], lo, hi)
        fall = (1 - dist[idx]/L.r)**1.5
        # ceiling lamps / cove strips emit downwards (stock: ceilings stay at the ambient level)
        emit = np.ones(len(idx)) if L.kind == 'screen' else np.clip(-(-d[idx][:, 1]), 0, 1)**EMIT_EXP
        C[idx] += (L.rgb[None, :]*L.k)*(lam[idx]*fall*emit*(~sh))[:, None]
    # ambient occlusion: fixture boxes (rays) + room corners (distance to the shell planes)
    ao = np.ones(nv)
    if len(lo):
        for b0 in range(0, nv, 2000):
            sl = slice(b0, min(nv, b0+2000)); q = Q[sl]; n_ = N[sl]
            cnt = np.zeros(len(q))
            tot = np.zeros(len(q))
            for hv in HEMI[:24]:
                ok = (n_ @ hv) > 0.2
                if not ok.any(): continue
                ii = np.nonzero(ok)[0]
                h = hits(q[ii], np.repeat(hv[None, :], len(ii), 0), np.full(len(ii), 70.0), lo, hi)
                cnt[ii] += h; tot[ii] += 1
            ao[sl] *= 1 - 0.5*cnt/np.maximum(tot, 1)
    for ax, c, nrm in planes:
        dd = np.abs(V[:, ax] - c)
        own = np.abs(N[:, ax]) > 0.9
        f = np.where(own & (dd < 2), 1.0, 1 - 0.32*np.exp(-dd/22.0))
        ao *= f
    col = np.clip((amb*ao)[:, None] + C*gain*np.sqrt(ao)[:, None], 0, 1)
    col = np.where(lit[:, None], col, 1.0)
    col = np.clip(col + glow[:, None], 0, 1)
    rgba = np.concatenate([np.round(col*255), np.full((nv, 1), 255)], 1).astype(int)
    for t in mesh.t:
        for v in t['v']:
            i = v[5]; del v[5:]; v.extend(rgba[i].tolist())
    return C, ao

# ------------------------------------------------------------------ per room
def room_planes(r):
    P = []
    for s in G.outline(r['rects']):
        P.append((0 if s['axis'] == 'x' else 2, s['c'], s['n']))
    P.append((1, r['y'], 1)); P.append((1, r['y']+r['h'], -1))
    return P

def auto_lamps(r, fxo):
    """Corridors: the cove strips light them (stock). Rooms: ceiling panels on a ~260 grid."""
    if isinstance(r['lamps'], list):
        for x, z in r['lamps']: fxo.lamp(x, z)
        return
    if r['kind'] in ('maze', 'duct', 'corridor') or r['kind'] == 'room' and min(min(q[1]-q[0], q[3]-q[2]) for q in r['rects']) <= 160:
        # sparse ceiling lamps in addition to the coves, every ~420 units on the centre line
        for x0, x1, z0, z1 in r['rects']:
            if r['kind'] == 'maze':
                continue
            L = max(x1-x0, z1-z0); k = max(1, int(L // 450))
            for i in range(k):
                f = (i+0.5)/k
                x, z = (x0+(x1-x0)*f, (z0+z1)/2) if x1-x0 > z1-z0 else ((x0+x1)/2, z0+(z1-z0)*f)
                fxo.lamp(x, z, size=30, k=0.9, r=330)
        return
    big = [q for q in r['rects'] if (q[1]-q[0])*(q[3]-q[2]) > 30000]
    for x0, x1, z0, z1 in big:
        fxo.lampgrid(x0, x1, z0, z1, 260 if r['h'] < 300 else 330, k=1.2 if r['h'] < 300 else 1.6)

def maze_lamps(r, op, fxo):
    """Sparse caged lamps in the maintenance maze: only every few tunnel cells -> dark stretches."""
    Mz = LY.MAZE; c = Mz['cell']; rnd = random.Random(42 + r['id'])
    i0, i1 = r['cols']
    for i in range(i0, i1):
        for j in range(Mz['n']):
            if op[i, j] and (i % 2 == 1) and (j % 2 == 1) and rnd.random() < 0.38:
                fxo.lamp(Mz['x0']+i*c+c/2, Mz['z0']+j*c+c/2, size=22, k=0.95, r=300)

TONES = {'cold': (0.74, 0.86, 1.08), 'cool': (0.84, 0.92, 1.04), 'cool2': (0.94, 0.97, 1.01), 'snow': (0.86, 0.92, 1.05)}
def grate_lights(r, lights):
    """Light falls into a shaft only through its gratings: bright vertex spots at the grates, dark in between.
    Omni samples just below each floor grating / just outside each wall grating (kind 'screen' = no down-only lobe)."""
    key = r['key']
    for g in LY.GRATES:
        if g['b'] != key and g['a'] != key: continue
        if g['kind'] == 'ceil' and g['b'] == key:
            x0, x1, z0, z1 = g['rect']; below = LY.ROOMS[g['a']]
            k = 0.85 if below.get('lamps') != [] else 0.35
            lights.append(K.Light(((x0+x1)/2, g['yc'] - 6, (z0+z1)/2), rgb=(1.0, 0.97, 0.88), radius=105 + 0.6*max(x1-x0, z1-z0), power=k, kind='screen'))
        elif g['kind'] == 'wall':
            d = g['door']; other = g['a'] if g['b'] == key else g['b']
            if LY.ROOMS[other]['kind'] in ('duct', 'ramp'): continue
            side = d['side'].get(other, 1) if 'side' in d else 1
            c = d['c'] + side*14; mid = (d['lo'] + d['hi'])/2; y = g['y'] + g['h']*0.6
            if other == 'S3K':   # bug review: daylight spill from the bright basin into the tower (the 130 sample sat outside and missed the floor)
                c = d['c'] - side*18; pos = (c, y, mid) if d['axis'] == 'x' else (mid, y, c)
                lights.append(K.Light(pos, rgb=(0.82, 0.9, 1.0), radius=300, power=1.15, kind='screen')); continue
            pos = (c, y, mid) if d['axis'] == 'x' else (mid, y, c)
            k = 0.7
            lights.append(K.Light(pos, rgb=(1.0, 0.97, 0.88), radius=130, power=k, kind='screen'))
def fanvent(r, mesh, fxo):
    F = LY.FANVENT; x, _, z = F['pos']; R = F['r']; e = R + 3
    if r['key'] == F['shaft']:
        y = r['y'] + 0.4
        mesh.quad((x-e, y, z-e), (x+e, y, z-e), (x+e, y, z+e), (x-e, y, z+e), G.sec(674), np.array([0, 1., 0]), lambda p: ((p[0]-x)*1.2, (p[2]-z)*1.2))
        mesh.quad((x-e, y-0.8, z-e), (x+e, y-0.8, z-e), (x+e, y-0.8, z+e), (x-e, y-0.8, z+e), G.sec(674), np.array([0, -1., 0]), lambda p: ((p[0]-x)*1.2, (p[2]-z)*1.2))
    if r['key'] == F['below']:
        fxo.f_fancollar(x, z, R, F['collar'])
def build_room(r, op):
    mesh = K.Mesh(); occ = []; lights = []; blk = []; parts = {}
    doors = [d for d in LY.DOORS if r['key'] in (d['a'], d['b'])]
    t_meta0 = (len(G.META['lamps']), len(G.META['screens']))
    if r['kind'] == 'ustair':
        S = LY.STAIRS[r['key']]
        G.build_stair(r, S, doors, mesh, lights, occ)
    elif r['kind'] == 'kessel':
        build_kessel(r, mesh, occ, lights, blk, parts)
    else:
        sh = G.Shell(r, doors, mesh, occ, lights, blk); sh.build()
        fxo = G.FX(r, mesh, occ, lights, blk, parts)
        for f in r['fx']:
            getattr(fxo, 'f_' + f[0])(*f[1:])
        if r['kind'] == 'maze': maze_lamps(r, op, fxo)
        elif r.get('shaft'): pass                      # crawl ducts and the tower: no lamps of their own
        else: auto_lamps(r, fxo)
        for (gr, gy) in r['galleries']: gallery(r, gr, gy, mesh, occ, blk, lights, fxo)
        if r.get('deadend'): deadend_sign(r, fxo)
        if r['key'] in (LY.FANVENT['shaft'], LY.FANVENT['below']): fanvent(r, mesh, fxo)
        if r['key'] == 'S3T':
            S3D.build_filter_chamber(r, mesh, occ); T_ = LY.TOWER; blk.append((T_[0]+4, T_[1]-4, T_[2], T_[2]+31))
        if r['key'] in ('D0a', 'D0k', 'D0b'): S3D.build_duct_detail(r, mesh)
    if r.get('shaft'): grate_lights(r, lights)
    amb = r['amb'] if r['amb'] is not None else (K.AMB_LIT if r['kind'] not in ('maze', 'duct') else 0.10)
    C, ao = bake(mesh, lights, occ, amb, room_planes(r) if r['kind'] not in ('ustair', 'kessel') else [], gain=1.0)
    tone = TONES.get(r.get('tone') or ('snow' if r['kind'] == 'kessel' else ''))
    if tone:
        for t in mesh.t:
            for v in t['v']:
                for i in range(3): v[5+i] = int(max(0, min(255, round(v[5+i]*tone[i]))))
    if r['kind'] == 'kessel':   # thawed ground round the exhaust stack: brownish blend on the floor vertices
        for t in mesh.t:
            for v in t['v']:
                if abs(v[1] - r['y']) < 1.0:
                    f = S3D.warm_tint(v[0], v[2])
                    for i in range(3): v[5+i] = int(max(0, min(255, round(v[5+i]*f[i]))))
        _sun = np.array([0.45, 0.75, -0.48]); _sun /= np.linalg.norm(_sun)
        for t in mesh.t:   # snow drifts: per-face sky/sun term from the real (drifted) geometry, so slopes read (vertex colour only)
            if K.tex_of(t['st']) != 1264: continue
            P_ = [np.array(v[:3], float) for v in t['v']]; nn = np.cross(P_[1] - P_[0], P_[2] - P_[0]); ln = np.linalg.norm(nn)
            if ln < 1e-6: continue
            nn = nn/ln if nn[1] >= 0 else -nn/ln
            if nn[1] > 0.995: continue
            f = 0.78 + 0.30*max(0.0, float(np.dot(nn, _sun))) - 0.05
            for v in t['v']:
                for i in range(3): v[5+i] = int(max(0, min(255, round(v[5+i]*f*(1.0, 1.0, 1.05)[i]))))
        for t in mesh.t:   # rock walls: contact shadow at the snow line + per-vertex variation (vertex colour only)
            if K.tex_of(t['st']) not in (949, 1263) or abs(t['n'][1]) > 0.9: continue
            for v in t['v']:
                f = S3D.rock_shade(v[1], v[0], v[2])
                for i in range(3): v[5+i] = int(max(0, min(255, round(v[5+i]*f[i]))))
    return dict(mesh=mesh, occ=occ, lights=lights, blk=blk, parts=parts, doors=doors, amb=amb)

# ------------------------------------------------------------------ S3K snow basin (Surface 3)
def build_kessel(r, mesh, occ, lights, blk, parts):
    """Octagonal snow floor (1264) minus the tower footprint, leaning snow-rock walls all round (bug review 12.11.:
    Dam granite 949 with snow flecks on the lower row, Surface snow cap 1263 on the upper row; 440 was a Surface 2
    metal wall texture and read as dark plates), open sky, the rope (1366) down the north rock and the intake
    tower's outside (1164, stays metal). Texel densities as stock Surface 2 snow (0.14 / texel per BG)."""
    y0 = r['y']; yc = LY.K_CROWN; P = LY.KESSEL; T = LY.TOWER
    # detail pass (s3k_detail.py): no floor under the solids, thawed gravel disc + blend ring round the exhaust stack
    poly = Polygon(P).difference(sbox(T[0], T[2], T[1], T[3])).difference(S3D.floor_cut())
    for part_, st_, dens_ in S3D.floor_polys(poly):
        if part_.is_empty: continue
        for tri in shapely.constrained_delaunay_triangles(part_).geoms:
            c = list(tri.exterior.coords)[:3]
            pts = [np.array([x, y0 + S3D.snow_h(x, z), z]) for x, z in c]   # drifts / height variation (visual; walk zones stay flat)
            mesh.tri(pts, [(p[0]*dens_, p[2]*dens_) for p in pts], st_, np.array([0, 1., 0]))
    cx, cz = np.mean([p[0] for p in P]), np.mean([p[1] for p in P])
    rnd = random.Random(3)
    def outward(x, z, d):
        v = np.array([x-cx, z-cz]); v /= np.linalg.norm(v); return x + v[0]*d, z + v[1]*d
    n = len(P)
    # detail pass: rock facets. Per edge 3 columns (corner, 1/3, 2/3), 4 rows: floor (on the outline), lower ledge
    # (y0+95..135, 4..22 out: never into the basin at body height), upper ledge (y0+215..275, -10..50: overhangs and
    # set-backs), crown (yc-70..yc+30, 60..100 out: rock walls of different height); snow cap texture on the top row
    NC = 3; LV = 4
    cols = []
    for i in range(n):
        for k in range(NC):
            t = k/NC; a, b = P[i], P[(i+1) % n]; cols.append((a[0] + (b[0]-a[0])*t, a[1] + (b[1]-a[1])*t))
    grid = []
    for ci, (x, z) in enumerate(cols):
        corner = ci % NC == 0
        rowp = [(x, y0, z)]
        for lvl, (yy, dd) in enumerate(((y0 + 95 + rnd.uniform(0, 40), 2 + rnd.uniform(0, 30)),
                                        (y0 + 215 + rnd.uniform(0, 60), (-24 if not corner and rnd.random() < 0.45 else 12) + rnd.uniform(0, 48)),
                                        (yc - 70 + rnd.uniform(0, 100), 60 + rnd.uniform(0, 40)))):
            if math.dist((x, z), (LY.ROPE_FOOT[0], LY.ROPE_FOOT[2])) < 110:   # rope wall: no overhang, crown as before (anchor on the rim)
                yy, dd = ((y0 + 115, 12), (y0 + 240, 40), (yc, 80))[lvl]
            ox, oz = outward(x, z, dd); rowp.append((ox, yy, oz))
        grid.append(rowp)
    NG = len(cols)
    def V(ci, lvl): return np.array(grid[ci % NG][lvl], float)
    # u = arc length round the ring (continuous across the edges), v from the height
    arc = [0.0]
    for i in range(n): arc.append(arc[-1] + math.dist(P[i], P[(i+1) % n]))
    rock = G.K.mat_like(949, 440)          # Dam granite in the opaque Surface 2 rock-wall state (z-buffered)
    yl = y0 + 230
    for ci in range(NG):
        i = ci // NC; j = (i+1) % n
        inward = np.array([cx - (P[i][0]+P[j][0])/2, 0, cz - (P[i][1]+P[j][1])/2]); inward /= np.linalg.norm(inward)
        e = np.array([P[j][0]-P[i][0], P[j][1]-P[i][1]], float); e /= np.linalg.norm(e)
        def uv(p, l, i=i, e=e):
            s = arc[i] + np.dot([p[0]-P[i][0], p[2]-P[i][1]], e)
            if l < 2: return (s*0.42, -(p[1]-y0)*0.42)                     # 949 64x64: one tile ~150 BG
            return (s*0.2, (yc - p[1])/(yc - yl)*32.0)                    # 1263: snow on top, rock band below it
        for l in range(LV - 1):
            tex = rock if l < 2 else G.st(1263)
            A0, A1, B0, B1 = V(ci, l), V(ci, l+1), V(ci+1, l), V(ci+1, l+1)
            for tri in ((A0, B0, B1), (A0, B1, A1)):
                mesh.tri(list(tri), [uv(p, l) for p in tri], tex, inward + np.array([0, 0.3, 0]))
    # rope: two crossed 3-wide strips from the crown anchor to the floor, both faces (seen from every side),
    # anchor block at the top. Opaque: 1366 is an I4 texture without an alpha channel (see report)
    a, b = np.array(LY.ROPE_TOP), np.array(LY.ROPE_FOOT)
    rope = G.K.mat_like(1366, 440)
    for off in (np.array([1.5, 0, 0]), np.array([0, 0, 1.5])):
        q = [a - off, a + off, b + off, b - off]
        L_ = np.linalg.norm(a-b)
        nf = np.array([0, 0, -1.]) if off[0] else np.array([-1., 0, 0])
        uvr = lambda p: (0.0 if np.dot(p-a, off) < 0 else 8.0, np.linalg.norm(p-a)/L_*96)
        mesh.quad(*q, rope, nf, uvr)
        mesh.quad(q[3], q[2], q[1], q[0], rope, -nf, uvr)
    mesh.box(a[0]-5, a[0]+5, a[1]-8, a[1]+2, a[2]-6, a[2]+4, G.st(1164), faces='xXyYzZ')
    # intake station (detail pass, s3k_detail.py): concrete filter house half in a rock spur, intake hood with fan, ...
    fxo = G.FX(r, mesh, occ, lights, blk, parts)
    S3D.build_station(r, mesh, occ, lights, fxo)
    S3D.build_basin_details(r, mesh, occ, rock)
    # sky light: overcast omni high above the basin (bright snow as stock Surface 2: vertex ~200-235 on the snow,
    # ~150-180 on the rock) + a faint bounce from the snow
    lights.append(K.Light((cx, yc + 600, cz), rgb=(0.80, 0.88, 1.0), radius=2600, power=0.62, kind='screen'))
    lights.append(K.Light((cx, y0 + 40, cz), rgb=(0.85, 0.9, 1.0), radius=420, power=0.15, kind='screen'))

def gallery(r, gr, gy, mesh, occ, blk, lights, fxo):
    x0, x1, z0, z1 = gr
    up = np.array([0, 1., 0])
    mesh.grid_quad((x0, gy, z0), (1, 0, 0), (0, 0, 1), x1-x0, z1-z0, G.st(619), up, lambda p: (p[0]*0.82, p[2]*0.82), maxq=100)
    mesh.grid_quad((x0, gy-20, z0), (1, 0, 0), (0, 0, 1), x1-x0, z1-z0, G.st(1164), -up, lambda p: (p[0]*0.5, p[2]*0.5), maxq=150)
    mesh.grid_quad((x1, gy-20, z0), (0, 0, 1), (0, 1, 0), z1-z0, 20, G.st(1164), np.array([1., 0, 0]), lambda p: (p[2]*0.5, -p[1]*0.5), maxq=150)
    occ.append(((x0, gy-20, z0), (x1, gy, z1)))
    for z in np.arange(z0+30, z1-10, 110):
        mesh.box(x1-6, x1-2, gy, gy+62, z, z+4, G.st(299), faces='xXzZ')
    mesh.box(x1-7, x1-1, gy+58, gy+64, z0, z1, G.st(299), faces='xXyY')
    mesh.box(x1-6, x1-2, gy+30, gy+34, z0, z1, G.st(299), faces='xXyY')
    for z in np.arange(z0+120, z1, 260): fxo.lamp((x0+x1)/2, z, y=r['y']+r['h'], size=30, k=1.3, r=520)
    # support columns down to the hall floor
    for z in np.arange(z0+150, z1-100, 350):
        mesh.box(x1-24, x1-6, r['y'], gy-20, z, z+18, G.st(1164), faces='xXzZ')
        occ.append(((x1-24, r['y'], z), (x1-6, gy-20, z+18))); blk.append((x1-24, x1-6, z, z+18))

def deadend_sign(r, fxo):
    """Stock Russian 'ТУПИК' (dead end) sign at the blind end of a tunnel."""
    x0, x1, z0, z1 = r['rects'][-1] if r['deadend'] == 'x+' else r['rects'][0]
    if r['deadend'] == 'z+': fxo.sign(412, 'z', z1-0.6, -1, (x0+x1)/2, r['y']+100, 96, 12)
    elif r['deadend'] == 'x+': fxo.sign(412, 'x', x1-0.6, -1, (z0+z1)/2, r['y']+100, 96, 12)

# ------------------------------------------------------------------ stan
SHAFT_PAD = 7          # shaft stan reaches 7 past the walls (Facility vents: Bond's 16-radius fits the 43 section)
def poly_rects(poly):
    """Rectilinear (multi)polygon -> disjoint rectangles (grid of its vertex coordinates, greedy merge)."""
    poly = shapely.set_precision(poly, 1.0)          # integer stan grid (no sub-unit slivers after rounding)
    geoms = [g for g in (list(poly.geoms) if hasattr(poly, 'geoms') else [poly]) if g.geom_type == 'Polygon' and g.area > 0]
    if not geoms: return []
    xs = sorted({round(c[0], 3) for g in geoms for ring in [g.exterior, *g.interiors] for c in ring.coords})
    zs = sorted({round(c[1], 3) for g in geoms for ring in [g.exterior, *g.interiors] for c in ring.coords})
    W = np.zeros((len(xs)-1, len(zs)-1), bool)
    from shapely.geometry import Point
    for i in range(len(xs)-1):
        for j in range(len(zs)-1):
            W[i, j] = poly.contains(Point((xs[i]+xs[i+1])/2, (zs[j]+zs[j+1])/2))
    return [q for q in SB.rects_from_grid(xs, zs, W) if q[1] - q[0] >= 1 and q[3] - q[2] >= 1]
def rpoly(rects): return unary_union([sbox(q[0], q[2], q[1], q[3]) for q in rects])
def shaft_poly(key):
    """Stan outline of a crawl room: its rects grown by SHAFT_PAD, minus what lies across its open passages
    (that part belongs to the neighbour), minus observation openings, minus drop openings (own tile)."""
    r = LY.ROOMS[key]; P = rpoly(r['rects']).buffer(SHAFT_PAD, join_style=2)
    for d in LY.DOORS:
        if key not in (d['a'], d['b']): continue
        side = d['side'][key]; c = d['c']; e = SHAFT_PAD + 1
        lo, hi = d['lo'] - e, d['hi'] + e
        if d['axis'] == 'x': cut = sbox(c, lo, c + e, hi) if side < 0 else sbox(c - e, lo, c, hi)
        else: cut = sbox(lo, c, hi, c + e) if side < 0 else sbox(lo, c - e, hi, c)
        P = P.difference(cut)
    for h in r.get('floor_holes', []):
        x0, x1, z0, z1 = h['rect']; P = P.difference(sbox(x0, z0, x1, z1))
    for (x0, x1, z0, z1) in r.get('floor_cut', []): P = P.difference(sbox(x0, z0, x1, z1))
    return P
def drop_tile(g):
    """Steep slide through an open floor grating: high on the edge Bond crawls over (shaft floor), low on the
    opposite edge (floor of the room below, linked to that room's tile there). Belongs to the room below."""
    x0, x1, z0, z1 = g['rect']; yf = g['yf']; yb = LY.ROOMS[g['a']]['y']; ax, sg = g['drop'][0], g['drop'][1]
    if ax == 'z':
        hi_at = z0 if sg == '-' else z1
        f = lambda x, z: yf + (yb - yf)*abs(z - hi_at)/(z1 - z0)
    else:
        hi_at = x0 if sg == '-' else x1
        f = lambda x, z: yf + (yb - yf)*abs(x - hi_at)/(x1 - x0)
    return SB.rect_tile(g['a'], g['rect'], f, 'drop')
def room_stan(r, info, op):
    key = r['key']; tiles = []
    if r['kind'] == 'kessel':
        P = S3D.stan_poly()   # walkable snow (shared with the visual drift pass: the drifts stay outside it)
        P = P.segmentize(60.0)    # boundary split -> no long sliver tiles; 60 keeps every S3K plain pad >= 2 BG off a tile edge (S3_start pinned)
        for tri in shapely.constrained_delaunay_triangles(P).geoms:
            c = list(tri.exterior.coords)[:3]
            t = SB.Tile(key, [(x, r['y'], z) for x, z in c], 'snow')
            if abs(SB.signed_area(t.pts)) > 0: tiles.append(t)
        return tiles
    if r.get('shaft') and r['kind'] in ('duct', 'ramp'):
        P = shaft_poly(key)
        if r['kind'] == 'ramp':
            R = r['ramp']; k = 0 if R['axis'] == 'x' else 2
            f = lambda x, z: R['y0'] + (R['y1'] - R['y0'])*(((x if k == 0 else z) - R['a0'])/(R['a1'] - R['a0']))
            # the 7-pad past the ramp ends belongs to the neighbours (cut above); clamp the height to the ramp span
            fy = lambda x, z: min(max(f(x, z), min(R['y0'], R['y1'])), max(R['y0'], R['y1']))
        else: fy = r['y']
        for q in poly_rects(P): tiles.append(SB.rect_tile(key, q, fy, 'duct'))
        # wall-grating entries from a sloped stair strip are handled by the stair (threshold triangles)
        return tiles
    if r['kind'] == 'tower':
        gd = [d for d in LY.DOORS if d.get('name') == 'S3_grate_tower'][0]; x0, x1, z0, z1 = r['rects'][0]
        info['blk'] = list(info['blk']) + [(gd['lo'], gd['hi'], z1 - 30, z1)]
        g = dict(rect=(gd['lo'], gd['hi'], z1 - 30, z1), yf=LY.K_FLOOR, a='S3T', drop='z+')
        tiles.append(drop_tile(g))
    if r['kind'] == 'ustair':
        S = LY.STAIRS[key]; x0, zn, dz, L = S['x0'], S['zn'], S['dirn'], S['L']; run = S['run']
        Zt = lambda t: zn + dz*t
        ymid = S['ytop'] - S['n']*S['rise']
        for s, (xa, xb) in (('A', (x0+15, x0+135)), ('B', (x0+185, x0+305))):
            fl = S['flat']
            for t0, t1 in ((0, fl), (fl, fl+run)):
                za, zb = sorted((Zt(t0), Zt(t1)))
                yf = (lambda s_: (lambda x, z: G.stair_ramp(S, s_, (z-zn)*dz)))(s)
                tiles.append(SB.rect_tile(key, (xa, xb, za, zb), yf, 'stair'))
        za, zb = sorted((Zt(L-150), Zt(L-15)))
        tiles.append(SB.rect_tile(key, (x0+15, x0+305, za, zb), ymid, 'landing'))
        for d in info['doors']:
            if d['axis'] == 'x':      # side opening (crawl-duct grating): threshold to the side wall
                east = abs(d['c'] - (x0+320)) < 1e-6
                xi = x0+305 if east else x0+15; strip = 'B' if east else 'A'
                yd = d['yfloor'][key]
                # heights on the strip's (planar) run tile, not the step profile: the edge split must match it exactly
                _t0, _t1 = S['flat'], S['flat'] + run; _y0, _y1 = (G.stair_ramp(S, strip, t_) for t_ in (_t0, _t1))
                _za, _zb, _ya, _yb = round(Zt(_t0)), round(Zt(_t1)), round(_y0), round(_y1)   # the tile's integer corners
                _lin = lambda zz: _ya + (_yb - _ya)*((zz - _za)/(_zb - _za))
                ya, yb = ((round(_lin(zz)) if _t0 <= (zz - zn)*dz <= _t1 else G.stair_ramp(S, strip, (zz - zn)*dz)) for zz in (d['lo'], d['hi']))
                if abs(ya - yd) < 0.5 and abs(yb - yd) < 0.5:
                    tiles.append(SB.rect_tile(key, (min(xi, d['c']), max(xi, d['c']), d['lo'], d['hi']), yd, 'threshold'))
                else:
                    # sloped strip edge (A, B) -> flat duct mouth (C, D): two planar triangles, both stock-linkable
                    A, B_ = (xi, ya, d['lo']), (xi, yb, d['hi']); C, D = (d['c'], yd, d['lo']), (d['c'], yd, d['hi'])
                    for tri in ((A, B_, D), (A, D, C)):
                        t = SB.Tile(key, tri, 'threshold')
                        if SB.signed_area(t.pts) > 0: t.pts = t.pts[::-1]
                        tiles.append(t)
            if d.get('stock') is not None:
                za, zb = sorted((zn, d['stock_plane']))
                tiles.append(SB.rect_tile(key, (d['lo'], d['hi'], za, zb), d['yfloor'][key], 'threshold'))
        return tiles
    def walls_of(rects, holes_from_doors=True, extra_open=()):
        segs = G.outline(rects); W = []
        for s in segs:
            cuts = []
            for d in info['doors']:
                if d['axis'] == s['axis'] and abs(d['c']-s['c']) < 1e-6 and d['lo'] < s['a1'] and d['hi'] > s['a0']:
                    if d['yfloor'][key] != r['y'] and not r['galleries']: pass
                    cuts.append((d['lo'], d['hi']))
            a = s['a0']
            for lo, hi in sorted(cuts):
                if lo > a: W.append((s['axis'], s['c'], a, lo, s['n']))
                a = max(a, hi)
            if a < s['a1']: W.append((s['axis'], s['c'], a, s['a1'], s['n']))
        return W
    extra = []
    for d in info['doors']:
        if d.get('stock') is not None:
            a, b = d['reveal']; lo, hi = d['lo'], d['hi']
            extra.append((min(a, b), max(a, b), lo, hi) if d['axis'] == 'x' else (lo, hi, min(a, b), max(a, b)))
    # main floor (doors at other heights do not open the main floor walls)
    main_doors = [d for d in info['doors'] if d['yfloor'][key] == r['y']]
    keep = info['doors']; info['doors'] = main_doors
    W = walls_of(r['rects']); info['doors'] = keep
    blocks = [tuple(b) for b in info['blk']]
    for g in LY.GRATES:                     # open floor gratings above: their slide tile owns that floor patch
        if g['kind'] == 'ceil' and g['a'] == key and g.get('drop'):
            blocks.append(tuple(g['rect'])); tiles.append(drop_tile(g))
    xs, zs, M = SB.walk_grid(r['rects'] + [e for e in extra], W, blocks, extra=extra)
    for q in SB.rects_from_grid(xs, zs, M): tiles.append(SB.rect_tile(key, q, r['y'], 'floor'))
    for (gr, gy) in r['galleries']:
        gd = [d for d in info['doors'] if d['yfloor'][key] == gy]
        x0, x1, z0, z1 = gr
        Wg = []
        segs = G.outline([gr])
        for s in segs:
            if s['axis'] == 'x' and abs(s['c'] - x1) < 1e-6:
                Wg.append(('x', x1 + 5, s['a0'], s['a1'], -1)); continue      # railing edge (10 clearance)
            cuts = [(d['lo'], d['hi']) for d in gd if d['axis'] == s['axis'] and abs(d['c']-s['c']) < 1e-6]
            a = s['a0']
            for lo, hi in sorted(cuts):
                if lo > a: Wg.append((s['axis'], s['c'], a, lo, s['n']))
                a = hi
            if a < s['a1']: Wg.append((s['axis'], s['c'], a, s['a1'], s['n']))
        xs, zs, M = SB.walk_grid([gr], Wg, [])
        for q in SB.rects_from_grid(xs, zs, M): tiles.append(SB.rect_tile(key, q, gy, 'gallery'))
    return tiles

def stock_bridge_tiles():
    """Stock tiles of the 3 rooms we open, as T-junction sources (their door-edge vertices)."""
    out = []
    for d in LY.DOORS:
        if d.get('stock') is None: continue
        for t in DATA['tiles']:
            if t['room'] != d['stock']: continue
            out.append(SB.Tile('stock%d' % d['stock'], t['pts'], 'stock'))
    return out

def stan_all(rooms, infos, op):
    tiles = []
    for k, r in rooms.items(): tiles += room_stan(r, infos[k], op)
    # split tiles that would exceed 9 points after the T-junction pass
    for it in range(6):
        stock = stock_bridge_tiles()
        allt = SB.tjunctions([SB.Tile(t.room, t.pts, t.tag) for t in tiles] + stock)
        bad = [i for i, t in enumerate(allt[:len(tiles)]) if len(t.pts) > SB.MAXPTS]
        if not bad: break
        new = []
        for i, t in enumerate(tiles):
            if i not in bad: new.append(t); continue
            P = np.array(t.pts); x0, x1 = P[:, 0].min(), P[:, 0].max(); z0, z1 = P[:, 2].min(), P[:, 2].max()
            yv = {(p[0], p[2]): p[1] for p in t.pts}
            def yf(x, z, t=t, x0=x0, x1=x1, z0=z0, z1=z1):
                # bilinear on the corner heights (rect tiles are planar)
                a = yv.get((x0, z0)); b = yv.get((x1, z0)); c = yv.get((x0, z1))
                fx = (x-x0)/(x1-x0) if x1 > x0 else 0; fz = (z-z0)/(z1-z0) if z1 > z0 else 0
                return a + (b-a)*fx + (c-a)*fz
            if x1-x0 >= z1-z0: xm = int(round((x0+x1)/2/5))*5; parts = [(x0, xm, z0, z1), (xm, x1, z0, z1)]
            else: zm = int(round((z0+z1)/2/5))*5; parts = [(x0, x1, z0, zm), (x0, x1, zm, z1)]
            for q in parts: new.append(SB.rect_tile(t.room, q, yf, t.tag))
        tiles = new
    stock = stock_bridge_tiles()
    allt = SB.tjunctions(tiles + stock)
    tiles = allt[:len(tiles)]; stock = allt[len(tiles):]
    tiles = [p for t in tiles for p in SB.triangulate(t)]
    for t in tiles:
        assert len(SB.corners(t.pts)) == 3, (t.room, t.pts)
        if SB.signed_area(t.pts) > 0: t.pts = t.pts[::-1]
        assert len(t.pts) <= SB.MAXPTS, (t.room, len(t.pts))
    SB.link(tiles + stock)
    # stock bridges: our tile edges that link to a stock tile
    bridges = []
    for ti, t in enumerate(tiles):
        for e, l in enumerate(t.links):
            if l is not None and l >= len(tiles):
                st_ = stock[l - len(tiles)]
                a, b = t.pts[e], t.pts[(e+1) % len(t.pts)]
                bridges.append(dict(tile=ti, edge=e, stock_room=int(st_.room[5:]), a=a, b=b))
                t.links[e] = ('stock', len(bridges)-1)
    for t in tiles: t.hdr = SB.hdr_for(t)
    return tiles, bridges

def stock_edges_for_bridges(bridges):
    """For the runtime: the stock tile edge each bridge sub-edge lies on (its endpoints in stock order)."""
    out = []
    for b in bridges:
        lo = (b['b'][0], b['b'][2]); hi = (b['a'][0], b['a'][2])   # stock direction: reverse of ours
        found = None
        for t in DATA['tiles']:
            if t['room'] != b['stock_room']: continue
            P = t['pts']
            for i in range(len(P)):
                p, q = P[i], P[(i+1) % len(P)]
                # collinear and containing both bridge points
                def on(pt):
                    cr = (q[0]-p[0])*(pt[1]-p[2]) - (q[2]-p[2])*(pt[0]-p[0])
                    if cr != 0: return False
                    return min(p[0], q[0]) <= pt[0] <= max(p[0], q[0]) and min(p[2], q[2]) <= pt[1] <= max(p[2], q[2])
                if on(lo) and on(hi): found = (t['i'], i, p, q)
        assert found, b
        out.append(dict(b, stock_tile=found[0], stock_edge=found[1], stock_p=found[2], stock_q=found[3]))
    return out

# ------------------------------------------------------------------ stock wall cuts
def clip_poly(P, axis, val, keep_less):
    out = []
    n = len(P)
    for i in range(n):
        a, b = P[i], P[(i+1) % n]
        ina = (a[axis] <= val) if keep_less else (a[axis] >= val)
        inb = (b[axis] <= val) if keep_less else (b[axis] >= val)
        if ina: out.append(a)
        if ina != inb:
            f = (val - a[axis])/(b[axis]-a[axis]); out.append([a[k] + f*(b[k]-a[k]) for k in range(len(a))])
    return out
def subtract_box(tri, box):
    """Pieces of a triangle (list of 3 attribute vectors x,y,z,s,t,r,g,b,a) outside an AABB."""
    pieces = []; rest = [list(map(float, v)) for v in tri]
    for axis, lo, hi in ((0, box[0][0], box[1][0]), (1, box[0][1], box[1][1]), (2, box[0][2], box[1][2])):
        if not rest: break
        below = clip_poly(rest, axis, lo, True)
        if len(below) >= 3: pieces.append(below)
        rest = clip_poly(rest, axis, lo, False)
        if len(rest) < 3: rest = []; break
        above = clip_poly(rest, axis, hi, False)
        if len(above) >= 3: pieces.append(above)
        rest = clip_poly(rest, axis, hi, True)
        if len(rest) < 3: rest = []; break
    out = []
    for P in pieces:
        for i in range(1, len(P)-1):
            tri_ = [P[0], P[i], P[i+1]]
            a = np.array(tri_[0][:3]); b = np.array(tri_[1][:3]); c = np.array(tri_[2][:3])
            if np.linalg.norm(np.cross(b-a, c-a)) > 1e-3: out.append(tri_)
    return out

def stock_cut(room, doors):
    """Mask the stock triangles crossing our doorways (TRI slots -> degenerate, as control_v7) and
    append their outside-the-door remainders (UV/colour interpolated) + the stock-side door casing."""
    d0 = B.decode(room)
    org = d0['origin']
    boxes = []
    for d in doors:
        y0 = d['yfloor'][d['a']]; yt = y0 + d.get('h', G.DOOR_H)
        sp = d['stock_plane']; c = d['c']
        lo_c, hi_c = min(sp, c) - 20, max(sp, c) + 2
        if d['axis'] == 'x': boxes.append(((lo_c, y0 - 1, d['lo']), (hi_c, yt, d['hi'])))
        else: boxes.append(((d['lo'], y0 - 1, lo_c), (d['hi'], yt, hi_c)))
    res = {}
    for lname in ('pri', 'sec'):
        if lname not in d0['lists']: continue
        masked = []; newt = []
        for t in d0['lists'][lname]['tris']:
            P = np.array([v[:3] for v in t['v']])
            touched = False
            if np.all(np.abs(P[:, 1] - doors[0]['yfloor'][doors[0]['a']]) < 0.5): continue   # floors are never cut
            for bx in boxes:
                lo, hi = np.array(bx[0]), np.array(bx[1])
                if (P.max(0) > lo + 1e-6).all() and (P.min(0) < hi - 1e-6).all():
                    touched = True
            if not touched: continue
            # pieces outside every door box
            pcs = [[list(map(float, v)) for v in t['v']]]
            for bx in boxes:
                nxt = []
                for pc in pcs: nxt += subtract_box(pc, bx)
                pcs = nxt
            masked.append((t['off'], t['k']))
            for pc in pcs:
                newt.append(dict(st=K.compress(t['st']), v=[[v[0], v[1], v[2], v[3]/32.0, v[4]/32.0, v[5], v[6], v[7], v[8]] for v in pc]))
        res[lname] = dict(masked=masked, new=newt)
    return d0, res

def stock_casing(sr, doors, d0, res):
    """Stock-side 295 door casing where the stock stan runs to the wall (rooms 7, 8): the frame
    belongs to the stock room's patched display list (visible whenever that room is drawn).
    Vertex colour = the stock wall colour around the cut (no re-lighting of stock rooms)."""
    out = []
    for d in doors:
        if abs(d['stock_plane'] - d['c']) > 3: continue      # room 60: 17-deep reveal, no casing
        cut = res['pri']['new']
        cols = [v[5:8] for t in cut for v in t['v']]
        col = np.mean(cols, 0)*0.85 if cols else np.array([100, 100, 100])
        m = K.Mesh(); key = 'stock%d' % sr
        dd = dict(d); dd['c'] = d['stock_plane']; dd.pop('reveal', None); dd.pop('stock', None)
        me = d['a']
        dd['side'] = {key: -d['side'][me]}; dd['yfloor'] = {key: d['yfloor'][me]}
        G.Shell({'key': key}, [], m, [], [], []).door_frame(dd)
        for t in m.t:
            for v in t['v']:
                v.extend([int(col[0]), int(col[1]), int(col[2]), 255])
            out.append(dict(st=t['st'], v=t['v']))
    return out


# ------------------------------------------------------------------ light seams (bug review 12.11.)
GLOW_TEX = (1383, 888)
def _seam_side(info, cen, nrm, Q):
    """Vertices of a room near a portal: (refs, d to the portal rect, measured mean as the audit does it)."""
    refs = []; P = []; C = []; meas = []
    lo, hi = Q.min(0), Q.max(0)
    for t in info['mesh'].t:
        glow = K.tex_of(t['st']) in GLOW_TEX
        for v in t['v']:
            p = np.array(v[:3], float); d = float(np.linalg.norm(p - np.clip(p, lo, hi)))
            if np.linalg.norm(p - cen) < 70 and abs(float((p - cen) @ nrm)) < 45 and not glow: meas.append(np.mean(v[5:8]))
            if d < 160 and not glow: refs.append((v, d))
    return refs, (float(np.mean(meas)) if len(meas) >= 3 else None)
def seam_light(infos, portals):
    """Hard vertex light steps across open passages (duct <-> chamber, tower <-> duct) and floor gratings.
    open: both sides are pulled towards each other near the seam (taper over 120 BG), target <= x1.6.
    grate_h: light only comes from the room below, so the shaft side is darkened near the grating to <= x4."""
    out = []
    for p in portals:
        if p['kind'] not in ('open', 'grate_h'): continue
        Q = np.array(p['pts'], float); cen = Q.mean(0); nrm = np.cross(Q[1]-Q[0], Q[2]-Q[0]); nrm /= np.linalg.norm(nrm)
        S = {k: _seam_side(infos[k], cen, nrm, Q) for k in (p['a'], p['b']) if k in infos}
        if len(S) < 2 or None in [v[1] for v in S.values()]: continue
        la, lb = S[p['a']][1], S[p['b']][1]
        ratio = max(la, lb)/max(1.0, min(la, lb)); tgt = 1.6 if p['kind'] == 'open' else 4.0
        if ratio <= tgt: continue
        hi_k = p['a'] if la > lb else p['b']; lo_k = p['b'] if hi_k == p['a'] else p['a']
        g = math.log(ratio/tgt)
        if p['kind'] == 'open': fac = {hi_k: -g/2, lo_k: g/2}; R = 120.0
        else: fac = {p['b']: -g if p['b'] == hi_k else 0.0, p['a']: 0.0}; R = 170.0
        for k, e in fac.items():
            if e == 0: continue
            done = set()
            for v, d in S[k][0]:
                if id(v) in done: continue
                done.add(id(v))
                w = min(1.0, max(0.0, 1.3 - d/R))
                f = math.exp(e*w)
                for i in range(5, 8): v[i] = int(max(0, min(255, round(v[i]*f))))
        out.append((p['a'], p['b'], p['kind'], round(la), round(lb)))
    return out

# ------------------------------------------------------------------ main
def main():
    op = resolve()
    rooms = LY.ROOMS; infos = {}
    for k, r in rooms.items():
        infos[k] = build_room(r, op)
        sys.stdout.write('.'); sys.stdout.flush()
    print()
    tiles, bridges = stan_all(rooms, infos, op)
    bridges = stock_edges_for_bridges(bridges)
    # stan tile light nibbles from the bake (floor light at the tile centre, as the stock rgb nibbles)
    for t in tiles:
        r = rooms[t.room]; info = infos[r['key']]
        P = np.array(t.pts, float); c = P.mean(0) + np.array([0, 2.0, 0])
        v = info['amb']
        for L in info['lights']:
            d = L.p - c; dist = np.linalg.norm(d)
            if dist < L.r and d[1] > 0: v += L.k*(d[1]/dist)*(1-dist/L.r)**1.5
        t.rgb = int(max(1, min(15, round(15*min(1.0, v)))))
    # portals
    portals = []
    for d in LY.DOORS:
        y0 = d['yfloor'].get(d['a'], d['y']); hgt = d.get('h', G.DOOR_H) if d['kind'] in ('door', 'hidden', 'grate') else min(158, d['other_h'].get(d['a'], 158))
        if d['kind'] == 'open':
            ra = rooms[d['a']]; rb = rooms.get(d['b'])
            hgt = min(ra['h'] if ra['kind'] != 'ustair' else 158, (rb['h'] if rb['kind'] != 'ustair' else 158) if rb else 158)
        c = d.get('stock_plane', d['c'])
        pts = [G.P3(d['axis'], c, a, y).tolist() for a, y in ((d['lo'], y0), (d['hi'], y0), (d['hi'], y0+hgt), (d['lo'], y0+hgt))]
        ra = rooms[d['a']]['id']; rb = rooms[d['b']]['id'] if d['b'] in rooms else d['stock']
        portals.append(dict(a=d['a'], b=d['b'], ra=ra, rb=rb, pts=pts, kind=d['kind'], stock=d.get('stock')))
    # horizontal portals through the floor gratings (room below <-> shaft), in the shaft floor plane
    for g in LY.GRATES:
        if g['kind'] != 'ceil': continue
        x0, x1, z0, z1 = g['rect']; y = g['yc']   # bug review: in the ceiling plane of the room below, so the 7-unit slab reveal lies on the shaft side
        pts = [[x0, y, z0], [x1, y, z0], [x1, y, z1], [x0, y, z1]]
        portals.append(dict(a=g['a'], b=g['b'], ra=rooms[g['a']]['id'], rb=rooms[g['b']]['id'], pts=pts, kind='grate_h', stock=None, grate=g['name']))
    seams = seam_light(infos, portals)
    print('light seams softened', len(seams), seams)
    # stock cuts
    stock = {}
    for sr in sorted({d['stock'] for d in LY.DOORS if d.get('stock') is not None}):
        dd = [d for d in LY.DOORS if d.get('stock') == sr]
        d0, res = stock_cut(sr, dd)
        stock[sr] = dict(decoded=d0, cut=res, doors=dd, casing=stock_casing(sr, dd, d0, res))
    pickle.dump(dict(rooms=rooms, infos={k: dict(mesh=v['mesh'], parts=v['parts'], lights=[(L.p.tolist(), L.r, L.k, L.kind) for L in v['lights']], occ=v['occ'], blk=v['blk']) for k, v in infos.items()},
                     tiles=tiles, bridges=bridges, portals=portals, stock=stock, maze=op, doors=LY.DOORS, stairs=LY.STAIRS,
                     grates=[{k: v for k, v in g.items() if k != 'door'} for g in LY.GRATES], shafts=LY.SHAFTS, shaft_before=LY.SHAFT_LEN_BEFORE,
                     fanvent=LY.FANVENT, plan_grates=LY.PLAN_GRATES, meta=G.META if hasattr(G, 'META') else {}),
                open(OUT/'bunker3.pkl', 'wb'))
    print('rooms', len(rooms), 'tiles', len(tiles), 'bridges', len(bridges), 'portals', len(portals))

if __name__ == '__main__':
    main()
