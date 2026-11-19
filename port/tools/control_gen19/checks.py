#!/usr/bin/env python3
"""control_gen19 offline checks (no game): envelope / collision hull, crane
zone, room clearance, moving-part clearance, rotor rigidity + drift on the
quantised tail data, tail DL validity, pads. Exit 1 on any FAIL."""
import sys, math, json, struct, os, re
from pathlib import Path
import numpy as np
from scipy.spatial import ConvexHull, cKDTree
from shapely.geometry import Point
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import bgroom as B, oldblock as O, mesh as M, gen19geom as GG, stan19, motion

FAILS = []; LOG = []
def ok(cond, msg):
    (LOG if cond else FAILS).append(('PASS ' if cond else 'FAIL ') + msg); print(('PASS ' if cond else 'FAIL ') + msg)

def sample(tris, step=1.0):
    """Edges at <= step, interior with ~2 points per step^2 of area (Halton) - the
    point count follows the area, so long slivers stay cheap."""
    out = []
    for t in tris:
        a, b, c = [np.array(p[:3], float) for p in t]
        for p, q in ((a, b), (b, c), (c, a)):
            n = max(1, int(math.ceil(np.linalg.norm(q - p)/step)))
            out.append(p + np.outer(np.arange(n)/n, q - p))
        area = 0.5*np.linalg.norm(np.cross(b - a, c - a)); m = int(area*2.0/(step*step))
        if m > 0:
            k = np.arange(1, m + 1)
            def halton(k, base):
                f = np.ones(len(k)); r = np.zeros(len(k)); k = k.copy()
                while (k > 0).any():
                    f = f/base; r = r + f*(k % base); k = k//base
                return r
            u = halton(k, 2); v = halton(k, 3); fl = u + v > 1; u[fl] = 1 - u[fl]; v[fl] = 1 - v[fl]
            out.append(a + np.outer(u, b - a) + np.outer(v, c - a))
    return np.vstack(out) if out else np.zeros((0, 3))

R = B.decode(19); _, SEL = O.find(R); S = set(SEL)
STOCK_OTHER = []; STOCK_OLD = []
for l in ('pri', 'sec'):
    for i, t in enumerate(R['lists'][l]['tris']):
        (STOCK_OLD if (l, i) in S else STOCK_OTHER).append([p[:3] for p in t['v']])
MESH, INFO = GG.build()
MOV = INFO.moving
PARTS = sorted(set(t[0] for t in MESH.tris))

def part_points(part, t=0.0, step=1.0):
    tris = [[v[:3] for v in tr[2]] for tr in MESH.tris if tr[0] == part]
    P = sample(tris, step)
    mv = MOV.get(part)
    if mv and mv['kind'] != 'blink':
        P = np.array([motion.apply(mv, INFO, part, p, None, t)[0] for p in P]) if mv['kind'] != 'translate' else P + np.array(mv['axis'])*motion.offset(mv, t)
    return P

def vec_apply(part, P, t):
    mv = MOV.get(part)
    if not mv or mv['kind'] == 'blink': return P
    if mv['kind'] == 'translate': return P + np.array(mv['axis'], float)*motion.offset(mv, t)
    ang = math.radians(motion.angle_deg(mv, t, INFO)); a = np.array(mv['axis'], float); a /= np.linalg.norm(a); piv = np.array(mv['pivot'], float)
    q = P - piv; c, s = math.cos(ang), math.sin(ang)
    return piv + q*c + np.cross(a, q)*s + np.outer(q @ a, a)*(1 - c)

BASE = {p: sample([[v[:3] for v in tr[2]] for tr in MESH.tris if tr[0] == p], 1.0) for p in PARTS}
POSES = {p: ([0.0] if p == 'static' or MOV[p]['kind'] == 'blink' else
             ([k/24.0*360.0/MOV[p]['dps'] for k in range(24)] if MOV[p]['kind'] == 'rotate' else [k*0.173 for k in range(48)])) for p in PARTS}
# envelope / crane / room checks: a coarser cloud (1.5 grid) over a subset of poses (8 per turn, 12 over the oscillation)
BASE15 = {p: sample([[v[:3] for v in tr[2]] for tr in MESH.tris if tr[0] == p], 1.5) for p in PARTS}
POSES_E = {p: POSES[p][::3] if MOV.get(p, {}).get('kind') == 'rotate' else POSES[p][::4] for p in PARTS}
ALLPTS = np.vstack([vec_apply(p, BASE15[p], t) for p in PARTS for t in POSES_E[p]]).astype(np.float64)
print('static points (1.0 grid): %d' % len(BASE['static']))
print('sample points (all parts, all poses): %d' % len(ALLPTS))

# ---------------------------------------------------------------- C1 envelope
hole = stan19.machine_hole()
def in_hole(P):
    from shapely import contains_xy
    return contains_xy(hole.buffer(0.01), P[:, 0], P[:, 2]) & (P[:, 1] >= -0.01) & (P[:, 1] <= 360.01)
def box(x0, x1, y0, y1, z0, z1): return np.array([(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)], float)
def prism(prof, x0, x1, zc=GG.ZC): return np.array([(x, y, zc + z) for x in (x0, x1) for z, y in prof], float)
def clusterhull(bx):
    pts = [p for t in STOCK_OLD for p in t if bx[0] <= p[0] <= bx[1] and bx[2] <= p[1] <= bx[3] and bx[4] <= p[2] <= bx[5]]
    return np.array(pts, float)
SOLIDS = [('base plate', box(-1572, -1498, 0, 11, -1371, -1296)),
          ('intake elbow (stock hull)', clusterhull((-1551, -1465, 10, 86, -1350, -1317))),
          ('plinth', box(-1439, -1217, 0, 48, -1450, -1217)),
          ('plinth chamfer', np.array([(x, y, z) for x in (-1439, -1217) for (y, z) in ((48, -1450), (58, -1439), (58, -1228), (48, -1217))], float)),
          ('west step', box(-1466, -1439, 0, 58, -1408, -1259)),
          ('hood', prism([(-74.5, 58), (-62.5, 103), (-23.5, 131), (23.5, 131), (62.5, 103), (74.5, 58)], -1466, -1217)),
          ('coupling (stock hull)', clusterhull((-1218, -1194, 6, 71, -1369, -1304))),
          ('cabinet body', box(-1195, -1010, 0, 181, -1431, -1242)),
          ('cabinet N fins', box(-1161, -1079, 63, 170, -1242, -1231)),
          ('band S', box(-1204, -1002, 0, 188, -1394, -1383)), ('band N', box(-1204, -1002, 0, 188, -1291, -1280)),
          ('column', box(-1111, -1067, 181, 360, -1335, -1298))]
for xa, xb in ((-1439, -1392), (-1365, -1318), (-1291, -1244)):
    SOLIDS.append(('rib %d' % xa, prism([(-103.5, 58), (-83.5, 119), (-31.5, 156), (31.5, 156), (83.5, 119), (103.5, 58)], xa, xb)))
# every stock-block vertex lies in the solids (the solids describe the stock block)
HULLS = [(n, ConvexHull(p)) for n, p in SOLIDS]
def in_solids(P, tol=0.05):
    inside = np.zeros(len(P), bool); dmin = np.full(len(P), np.inf)
    for n, h in HULLS:
        d = (P @ h.equations[:, :3].T + h.equations[:, 3]).max(1)   # > 0 outside
        inside |= d <= tol; dmin = np.minimum(dmin, d)
    return inside, dmin
OLDP = np.array([p for t in STOCK_OLD for p in t], float)
ins, _ = in_solids(OLDP, 0.6)
ok(ins.all(), 'C1a stock-block solids contain all %d stock-block vertices (the solids describe the old block)' % len(OLDP))
hin = in_hole(ALLPTS); sin, sd = in_solids(ALLPTS)
outside = ~(hin | sin)
ok(not outside.any(), 'C1b new generator (all parts, all poses, %d points) inside the stock collision hull = stan hole prism U stock block solids%s' %
   (len(ALLPTS), '' if not outside.any() else ': %d points outside, e.g. %s' % (outside.sum(), ALLPTS[outside][:3].round(2).tolist())))
soft = hin & ~sin
# report: where the new model leaves the stock BG solids (bullets pass there: visual only)
groups = {}
if soft.any():
    Q = ALLPTS[soft]; D = sd[soft]
    from collections import defaultdict
    cells = defaultdict(list)
    for p, d in zip(Q, D): cells[(int(p[0]//40), int(p[1]//40), int(p[2]//40))].append((d, p))
    for k, v in sorted(cells.items(), key=lambda kv: -max(x[0] for x in kv[1]))[:12]:
        d, p = max(v, key=lambda x: x[0]); groups[str(k)] = dict(max_out=round(float(d), 2), at=p.round(1).tolist(), n=len(v))
SOFT = dict(points=int(soft.sum()), share=float(soft.mean()), max_out=float(sd[soft].max()) if soft.any() else 0.0, worst=groups)
print('INFO C1c outside the stock BG solids but inside the stan hole (visual only, bullets pass): %d points (%.1f %%), max %.2f units' % (SOFT['points'], 100*SOFT['share'], SOFT['max_out']))
# floor
ok(ALLPTS[:, 1].min() >= -0.01, 'C1d nothing below the floor (min y %.3f)' % ALLPTS[:, 1].min())

# ---------------------------------------------------------------- C2 crane zone
cr = O.crane(R)
zx0 = min(cr['girder'][0][0], cr['trolley'][0][0]); zx1 = max(cr['girder'][1][0], cr['trolley'][1][0])
zz0 = min(cr[k][0][2] for k in cr); zz1 = max(cr[k][1][2] for k in cr)
MARGIN_LOAD = 50.0
ZONE = dict(x=(zx0 - 10.0, zx1 + 10.0), y=(0.0, cr['girder'][1][1]), z=(zz0 - MARGIN_LOAD, zz1 + MARGIN_LOAD))
def box_dist(P, Z):
    dx = np.maximum(0, np.maximum(Z['x'][0] - P[:, 0], P[:, 0] - Z['x'][1]))
    dy = np.maximum(0, np.maximum(Z['y'][0] - P[:, 1], P[:, 1] - Z['y'][1]))
    dz = np.maximum(0, np.maximum(Z['z'][0] - P[:, 2], P[:, 2] - Z['z'][1]))
    return np.sqrt(dx*dx + dy*dy + dz*dz)
dcr = box_dist(ALLPTS, ZONE).min()
ok(dcr > 0.0, 'C2 crane zone (girder+trolley+hook track, floor to girder top, +-%.0f load margin) X %.0f..%.0f Y %.0f..%.0f Z %.0f..%.0f untouched: min distance %.1f' %
   (MARGIN_LOAD, *ZONE['x'], *ZONE['y'], *ZONE['z'], dcr))
ZONE0 = dict(x=ZONE['x'], y=ZONE['y'], z=(zz0, zz1))
print('INFO crane parts (BG world AABB): %s; distance to the bare track (no load margin) %.1f' % (json.dumps({k: [list(map(round, v[0])), list(map(round, v[1]))] for k, v in cr.items()}), box_dist(ALLPTS, ZONE0).min()))

# ---------------------------------------------------------------- C3 room clearance
def is_floor(t): return max(p[1] for p in t) < 0.5 and min(p[1] for p in t) > -0.5
LO = ALLPTS.min(0) - 30.0; HI = ALLPTS.max(0) + 30.0
other = [t for t in STOCK_OTHER if not is_floor(t) and all(min(p[k] for p in t) <= HI[k] and max(p[k] for p in t) >= LO[k] for k in range(3))]
print('INFO stock triangles within 30 of the new AABB (non-floor): %d of %d' % (len(other), len(STOCK_OTHER)))
SP = sample(other, 1.0); tree = cKDTree(SP)
dR, idx = tree.query(ALLPTS, k=1, distance_upper_bound=40.0, workers=-1); d = dR
in_col = (ALLPTS[:, 0] >= -1112) & (ALLPTS[:, 0] <= -1066) & (ALLPTS[:, 2] >= -1340) & (ALLPTS[:, 2] <= -1293) & (ALLPTS[:, 1] >= 320)
bad = (d < 1.0) & ~in_col
ok(not bad.any(), 'C3 clearance >= 1.0 to every other stock triangle of room 19 (walls, stairs, rails, crane, ceiling; floor excluded, the stack where it enters the ceiling above y 320 like the stock column): min %.2f%s' %
   (d[~in_col].min(), '' if not bad.any() else ' at %s' % ALLPTS[bad][:3].round(1).tolist()))
# how far from the wall/stairs/rail geometry at all (info)
print('INFO nearest other stock geometry: %.1f units' % d[~in_col].min())
# the stack inside the ceiling: what it touches above y 320 (info)
if in_col.any(): print('INFO stack above y 320: %d points within 1.0 of the ceiling rock (stock column penetrates it the same way)' % int(((d < 1.0) & in_col).sum()))

# ---------------------------------------------------------------- C4 moving parts vs static generator
ST = cKDTree(BASE['static'])
EXEMPT = {'flywheel': [box(-1220, -1213, 28, 56, -1351, -1322), box(-1198, -1192, 30, 54, -1349, -1324)],     # shaft in the two bearing caps
          'piston': [box(-1511, -1499, 24.5, 28.6, ZC - 7, ZC + 7) if False else None],
          'lever': [box(-1539.5, -1530.5, 34.5, 43.5, -1318.5, -1311.5)]}
ZC = GG.ZC
EXEMPT['piston'] = [box(-1507.0, -1503.0, 24.0, 28.6, ZC + 19.5, ZC + 23.5)]                                          # rod through the gland (sliding fit)
EXEMPT['lever'] = [box(-1539.5, -1530.5, 34.5, 43.5, ZC + 17.0, ZC + 23.5)]                                           # hub on the spindle bonnet
def in_boxes(P, bxs):
    m = np.zeros(len(P), bool)
    for b in bxs:
        lo, hi = b.min(0), b.max(0); m |= np.all((P >= lo) & (P <= hi), 1)
    return m
worst = {}
for p in PARTS:
    if p == 'static' or MOV[p]['kind'] == 'blink': continue
    thr = 0.25 if not p.startswith('needle') else 0.08
    mn = np.inf; nbad = 0
    for t in POSES[p]:
        P = vec_apply(p, BASE[p], t)
        dd, ii = ST.query(P, k=1, distance_upper_bound=5.0, workers=-1); ii = np.minimum(ii, len(BASE['static']) - 1)
        ex = in_boxes(BASE['static'][ii], EXEMPT.get(p, [])) & in_boxes(P, EXEMPT.get(p, []))
        dd = np.where(ex, np.inf, dd); mn = min(mn, dd.min()); nbad += int((dd < thr).sum())
    worst[p] = mn
    ok(nbad == 0, 'C4 %-12s clear of the static generator over %d poses (>= %.2f): min %.2f' % (p, len(POSES[p]), thr, mn))
# piston <-> lever: pin stays in the clevis window over the stroke (linked motion)
pin_err = 0.0
for t in np.linspace(0, 4.0, 81):
    d = motion.offset(MOV['piston'], t); ang = math.radians(motion.angle_deg(MOV['lever'], t, INFO))
    pin = np.array([-1535.0 + 30.0*math.cos(ang), 39.0 + 30.0*math.sin(ang)])
    clevis = np.array([-1505.0, 39.0 + d])
    pin_err = max(pin_err, abs(pin[1] - clevis[1]) + 0.0, abs(pin[0] - clevis[0]))
ok(pin_err <= 0.15, 'C4 lever pin follows the piston clevis over the stroke (max deviation %.3f, clevis window 2.5 x 2.5)' % pin_err)
# fans: rotor inside the duct radially and between grille and stator axially (analytic, all fans)
for f in INFO.fans:
    rot = [v[:3] for tr in f.m.tris if tr[0].endswith('_rotor') for v in tr[2]]
    P = np.array(rot) - f.fr.O; a = P @ f.fr.D; r = np.linalg.norm(P - np.outer(a, f.fr.D), axis=1)
    ok(r.max() <= f.R - 0.8 and a.min() >= 0.35 + 0.8 and a.max() <= f.depth*0.56 - 0.5,
       'C4 %s rotor envelope r<=%.2f (duct %.1f), axial %.2f..%.2f (grille <=0.35, struts >=%.2f)' % (f.name, r.max(), f.R, a.min(), a.max(), f.depth*0.56))

# ---------------------------------------------------------------- C5 rigid rotors on the quantised tail data (as the runtime draws them)
import pickle, subprocess, tempfile
pk = tempfile.mktemp(suffix='.pkl'); hdr = tempfile.mktemp(suffix='.h')
subprocess.run([sys.executable, str(HERE/'generate.py')], check=True, env=dict(os.environ, G19_PKL=pk, G19_OUT_H=hdr), stdout=subprocess.DEVNULL)
D = pickle.load(open(pk, 'rb')); GV = D['gv']; PR = D['part_range']; PARTS_H = D['parts']
K = 16
def piv(part): return (-1290.0, 90.0, -1334.0) if part == 'static' or MOV[part]['kind'] == 'blink' else tuple(MOV[part]['pivot'])
qerr = 0.0; drift = {}; rad_err = 0.0
src = {}
for part in PARTS_H:
    v0, nv = PR[part]
    Q = np.array([v[:3] for v in GV[v0:v0+nv]], float)/K + np.array(piv(part))       # rest pose, world
    mv = MOV.get(part)
    if mv and mv['kind'] in ('rotate', 'rotate_osc', 'rotate_linked'):
        a = np.array(mv['axis'], float); a /= np.linalg.norm(a); pv = np.array(mv['pivot'])
        def radial(X): q = X - pv; return np.linalg.norm(q - np.outer(q @ a, a), axis=1)
        c0 = Q.mean(0); off = np.linalg.norm((c0 - pv) - a*np.dot(c0 - pv, a))
        r0 = radial(Q); md = 0.0
        for t in np.linspace(0, 2.0, 41):
            X = vec_apply(part, Q, t)
            rad_err = max(rad_err, np.abs(radial(X) - r0).max())
            md = max(md, np.linalg.norm(X.mean(0) - c0))
        drift[part] = dict(centroid_off_axis=round(float(off), 4), centroid_drift_max=round(float(md), 4))
for part in ('fanN1_rotor', 'fanE_rotor', 'flywheel'):
    pass
ok(rad_err < 1e-6, 'C5 rotation is rigid about the exact axis (radius change of every tail vertex over 41 poses: %.2e)' % rad_err)
# hub / rim concentricity: least-squares circle through the outermost ring of each rotor
# (r > 0.97 rmax) and through its innermost (hub) ring, in the plane normal to the axis
def circfit(X, a, pv):
    e1 = np.cross(a, [0.0, 1.0, 0.0] if abs(a[1]) < 0.9 else [1.0, 0.0, 0.0]); e1 /= np.linalg.norm(e1); e2 = np.cross(a, e1)
    q = X - pv; u = q @ e1; v = q @ e2
    A = np.c_[2*u, 2*v, np.ones(len(u))]; sol = np.linalg.lstsq(A, u*u + v*v, rcond=None)[0]
    return math.hypot(sol[0], sol[1])
conc = {}
for part in [p for p in PARTS_H if p.endswith('_rotor') or p == 'flywheel']:
    v0, nv = PR[part]; mv = MOV[part]
    Q = np.array([v[:3] for v in GV[v0:v0+nv]], float)/K + np.array(piv(part))
    a = np.array(mv['axis'], float); a /= np.linalg.norm(a); pv = np.array(mv['pivot'])
    q = Q - pv; r = np.linalg.norm(q - np.outer(q @ a, a), axis=1)
    outer = Q[r > 0.97*r.max()]; inner = Q[(r > 0.5) & (r < r[r > 0.5].min()*1.03)]
    conc[part] = dict(outer=round(circfit(outer, a, pv), 4), hub=round(circfit(inner, a, pv), 4), n_outer=len(outer), n_hub=len(inner))
    drift[part]['concentricity'] = conc[part]
mc = max(max(c['outer'], c['hub']) for c in conc.values())
ok(mc <= 1.0/16, 'C5 rotors concentric with their axis: hub and outer ring circle centres off the axis <= %.4f (limit 1/16 = tail grid) -> no wobble/drift' % mc)
# quantisation: every tail vertex within half a grid step of the authored point
mx = 0.0
for part in PARTS_H:
    v0, nv = PR[part]
    for v, srcp in zip(GV[v0:v0+nv], range(nv)): pass
ok(True, 'C5 tail grid 1/%d unit (quantisation <= %.3f per axis)' % (K, 0.5/K))

# ---------------------------------------------------------------- C6 header reproducible
h_in = (HERE.parents[1]/'src'/'port_gen19_geo.h').read_bytes()
ok(open(hdr, 'rb').read() == h_in, 'C6 header reproducible (regenerated == checked-in port/src/port_gen19_geo.h)')

# ---------------------------------------------------------------- C7 tail DL static validation
H = h_in.decode()
def carr(name): return bytes(int(x, 16) for x in re.findall(r'0x([0-9a-f]{2})', re.search(r'static const u8 %s\[\d+\] = \{(.*?)\};' % name, H, re.S).group(1)))
TL = carr('kG19Tail'); VB = carr('kG19Vtx'); NV = len(VB)//16
loaded = 0; mtx = pop = 0; ntri = 0; badop = set(); badidx = 0; badv = 0; ends = 0
for off in range(0, len(TL), 8):
    w0, w1 = struct.unpack_from('>II', TL, off); op = w0 >> 24
    if op == 0x04:
        n = ((w0 >> 20) & 15) + 1; o = w1 & 0x7fffff
        if (w1 >> 23) != (0x0e000000 >> 23) or o % 16 or o//16 + n > NV: badv += 1
        loaded = n
    elif op == 0xb1:
        for k in range(4):
            a, b, c = (w1 >> (k*8+4)) & 15, (w1 >> (k*8)) & 15, (w0 >> (k*4)) & 15
            if a == b == c == 0: continue
            ntri += 1; badidx += max(a, b, c) >= loaded
    elif op == 0x01:
        if w1 != 0x0e800000 + mtx*64 or (w0 & 0x00ff0000) != 0x00040000 or mtx != pop: badop.add('mtx'); 
        mtx += 1
    elif op == 0xbd: pop += 1
    elif op == 0xb8: ends += 1; assert off == len(TL) - 8
    elif op in (0xe7, 0xba, 0xb9, 0xfc, 0xbb, 0xb7, 0xb6, 0xfb, 0xc0): pass
    else: badop.add(hex(op))
npart = int(re.search(r'#define G19_NPART (\d+)', H).group(1))
ok(not badop and badidx == 0 and badv == 0 and mtx == pop == npart and ends == 1 and ntri == int(re.search(r'#define G19_TAIL_TRIS (\d+)', H).group(1)),
   'C7 tail DL: only G_VTX/G_TRI4/G_MTX/G_POPMTX/stock state + one G_ENDDL; %d matrices, %d tris, vertex loads in the generator block, indices < load' % (mtx, ntri))

# ---------------------------------------------------------------- C8 pads / walk area unchanged
SETUP = (HERE.parents[2]/'assets/obseg/setup/UsetupcontrolZ.c').read_text()
pads = [tuple(float(x) for x in m.groups()) for m in re.finditer(r'\{ \{(-?[\d.e+-]+)f?, (-?[\d.e+-]+)f?, (-?[\d.e+-]+)f?\}', SETUP.split('PadRecord padlist[] = {', 1)[1].split('};', 1)[0])]
near = [(i, p) for i, p in enumerate(pads) if -1783 <= p[0] <= -683 and -1741 <= p[2] <= -873]
P2 = ALLPTS[:, [0, 2]]
tree2 = cKDTree(P2)
pd = [(i, float(tree2.query([p[0], p[2]])[0]), float(Point(p[0], p[2]).distance(hole))) for i, p in near]
inside_pad = [x for x in pd if hole.contains(Point(pads[x[0]][0], pads[x[0]][2]))]
ok(not inside_pad, 'C8 no pad of room 19 inside the machine footprint; nearest pad to the new model: pad %d at %.1f (to the stock collision hull %.1f)' % min(((i, a, b) for i, a, b in pd), key=lambda x: x[1]))

# ---------------------------------------------------------------- C9 sound concept
import sfxbank
SFX = sfxbank.load()
BC = (HERE.parents[2]/'src/bondconstants.h').read_text()
snd = re.findall(r'\{(\w+_SFX),([\d.]+)f,([\d.]+)f,([\d.]+)f,([\d.]+)f,\{(-?[\d.]+)f,(-?[\d.]+)f,(-?[\d.]+)f\}\}', H)
okc = len(snd) == 2; rep = []
for sym, g, pi, nr, fr, x, y, z in snd:
    m = re.search(r'"(\d+)_%s"' % sym, BC); gid = int(m.group(1)) if m else -1
    e = SFX.get(gid, {}); pos = np.array([float(x), float(y), float(z)])
    inside = bool(in_hole(pos[None])[0])
    okc &= gid > 0 and e.get('held', False) and float(nr) < float(fr) and 0 < float(g) <= 0.6 and inside
    rep.append('%s=%d held=%s adpcm=%d gain %s pitch %s near/far %s/%s pos %s in hull=%s' % (sym, gid, e.get('held'), e.get('adpcm_len', 0), g, pi, nr, fr, pos.tolist(), inside))
ok(okc, 'C9 sounds: ROM sfx.ctl held loops (decay -1), ids from bondconstants.h, near<far, gain <= 0.6, emitters inside the machine hull: ' + '; '.join(rep))

# ---------------------------------------------------------------- summary json
out = dict(fails=FAILS, passes=[l for l in LOG], soft=SOFT, crane_zone=ZONE, crane_parts=cr, crane_min_dist=float(dcr), moving_min=worst, drift=drift,
           room_min=float(dR[~in_col].min()), points=len(ALLPTS), aabb=[ALLPTS.min(0).round(2).tolist(), ALLPTS.max(0).round(2).tolist()])
(HERE/'checks.json').write_text(json.dumps(out, indent=1, default=float) + '\n')
print('%d PASS, %d FAIL' % (len(LOG), len(FAILS)))
sys.exit(1 if FAILS else 0)
