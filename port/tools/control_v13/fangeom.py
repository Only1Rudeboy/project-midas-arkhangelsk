"""control_v13: automated geometry checks for the 3D fans (no images).

Reads the generator pickle (CP13_GEO_PKL, default /tmp/cv13_geo.pkl):
  * every fan part stays inside its shell: in front of the housing face only
    within the bezel collar, behind it only inside the 21.5 opening, never
    behind the back plate, inside the housing block, fans never overlap;
  * no room-list triangle (walls, panels, conduits, struts of the housing ...)
    reaches into a fan's volume except the housing front face (z 270, with
    the opening) and the duct back plate (z 318);
  * the rotor clears the duct wall, the grille and the stator struts at any
    angle (radial / axial gaps);
  * the room-list back plate covers the duct (bullets stop there).
Exit code != 0 on any failure.  Text output only."""
import math, os, pickle, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fan13 as F
G = pickle.load(open(os.environ.get('CP13_GEO_PKL', '/tmp/cv13_geo.pkl'), 'rb'))
FC = G['fan_c']; FT = G['fan_tris']; add93 = G['add93']
UNIT = (-1386, -1266, 270, 342); UNIT_Y = (8, 118)
EPS = 1e-6
bad = []
def ok(c, msg):
    if not c: bad.append(msg)
def rz(v, c): return math.hypot(v[0] - c[0], v[1] - c[1])
# 1. fan parts inside their shells
stat = {}
for (fi, part), tris in FT.items():
    c = FC[fi]; rmax_front = rmax_back = 0; zmin = 1e9; zmax = -1e9; rrot = 0; zr = [1e9, -1e9]
    for st, t in tris:
        for v in t:
            r = rz(v, c); z = v[2]
            zmin = min(zmin, z); zmax = max(zmax, z)
            if z < F.FZ - EPS: rmax_front = max(rmax_front, r)
            elif z > F.FZ + EPS: rmax_back = max(rmax_back, r)
            ok(UNIT[0] < v[0] < UNIT[1] and UNIT_Y[0] < v[1] < UNIT_Y[1], 'fan %d %s vertex outside the housing block %s' % (fi, part, v[:3]))
            if part == 'rotor': rrot = max(rrot, r); zr = [min(zr[0], z), max(zr[1], z)]
    ok(rmax_front <= F.BEZEL[0][0] + EPS, 'fan %d %s: in front of the face beyond the bezel (r %.2f)' % (fi, part, rmax_front))
    ok(rmax_back <= F.HOLE_R + EPS, 'fan %d %s: behind the face outside the opening (r %.2f)' % (fi, part, rmax_back))
    ok(zmax <= F.Z_BACK + EPS, 'fan %d %s: behind the back plate (z %.2f)' % (fi, part, zmax))
    ok(zmin >= F.GRILLE['zr'] - 0.5, 'fan %d %s: sticks out of the grille plane (z %.2f)' % (fi, part, zmin))
    stat[(fi, part)] = (len(tris), rmax_front, rmax_back, zmin, zmax, rrot, zr)
    print('fan %d %-6s %4d tris  r front %.2f  r inside %.2f  z %.2f..%.2f' % (fi, part, len(tris), rmax_front, rmax_back, zmin, zmax))
d = math.hypot(FC[0][0] - FC[1][0], FC[0][1] - FC[1][1])
ok(d > 2*F.BEZEL[0][0] + 1, 'fan bezels overlap (centre distance %.1f)' % d)
# 2. rotor clearances (the rotor is a solid of revolution envelope at any angle)
for fi in range(2):
    n, _, _, _, _, rr, zr = stat[(fi, 'rotor')]
    gap_r = F.R_DUCT - rr
    gap_front = zr[0] - max(F.GRILLE['zr_edge'], F.GRILLE['zs_edge'])
    gap_strut = F.STRUT['z0'] - zr[1]
    ok(gap_r >= 0.5, 'fan %d rotor tip gap to the duct %.2f' % (fi, gap_r))
    ok(gap_front >= 2.0, 'fan %d rotor gap to the grille %.2f' % (fi, gap_front))
    ok(gap_strut >= 1.0, 'fan %d rotor gap to the stator struts %.2f' % (fi, gap_strut))
    print('fan %d rotor: tip radius %.2f (duct %.1f, gap %.2f), z %.2f..%.2f (grille gap %.2f, strut gap %.2f)' % (fi, rr, F.R_DUCT, gap_r, zr[0], zr[1], gap_front, gap_strut))
# 3. no room-list triangle inside a fan volume (front of face r<=bezel+0.5, inside r<=hole)
def samples(t, n=12):
    for i in range(n + 1):
        for j in range(n + 1 - i):
            a, b = i/n, j/n; cc = 1 - a - b
            yield [a*t[0][k] + b*t[1][k] + cc*t[2][k] for k in range(3)]
hits = 0; near = 0
for st, t, grp in add93:
    xs = [v[0] for v in t]; ys = [v[1] for v in t]; zs = [v[2] for v in t]
    for fi, c in enumerate(FC):
        R = F.BEZEL[0][0] + 0.5
        if max(xs) < c[0] - R or min(xs) > c[0] + R or max(ys) < c[1] - R or min(ys) > c[1] + R: continue
        if max(zs) < F.GRILLE['zr'] - 1 or min(zs) > F.Z_BACK + EPS: continue
        flat_face = all(abs(z - F.FZ) < EPS for z in zs); back = all(abs(z - F.Z_BACK) < EPS for z in zs)
        if flat_face or back: continue
        near += 1
        for p in samples(t):
            r = rz(p, c); z = p[2]
            inside = (F.GRILLE['zr'] - 1 < z < F.FZ - EPS and r < R) or (F.FZ + EPS < z < F.Z_BACK - EPS and r < F.HOLE_R)
            if inside: hits += 1; bad.append('room triangle in fan %d volume: %s' % (fi, [v[:3] for v in t])); break
# the (integer) face triangles may cover the rim of the opening behind the bezel, never the duct itself
for st, t, grp in add93:
    if not all(abs(v[2] - F.FZ) < EPS for v in t): continue
    for fi, c in enumerate(FC):
        for p in samples(t, 6):
            if rz(p, c) < F.R_DUCT + 0.3: bad.append('front face reaches into fan %d duct' % fi); break
# 4. back plate covers the duct
for fi, c in enumerate(FC):
    disc = [t for st, t, grp in add93 if all(abs(v[2] - F.Z_BACK) < EPS for v in t) and all(rz(v, c) < F.R_DUCT + 1.5 for v in t)]
    ok(len(disc) >= F.N, 'fan %d back plate missing (%d triangles)' % (fi, len(disc)))
    rin = min(max(rz(v, c) for v in t) for t in disc) if disc else 0
    ok(rin * math.cos(math.pi / F.N) >= F.R_DUCT - EPS, 'fan %d back plate narrower than the duct' % fi)
print('room-list triangles near the fans checked: %d, intruding: %d' % (near, hits))
if bad:
    for b in bad[:20]: print('FAIL', b)
    sys.exit(1)
print('PASS v13 fan geometry: shells, clearances, no room geometry in the ducts, back plates cover the ducts')
