"""S3K / S3T / D0 detail pass (Rudi 11.11. night: "etwas Echtes, Logisches"): the intake tower becomes the bunker's Soviet
air-intake station - a concrete filter house set half into a rock spur of the basin wall, snowed in. Main element: a
large louvred intake hood over the north face with a slowly turning fan behind it (rotor part, animated by the
runtime like the other rotors; listed in b3_meta.json `fans`). Bond's maintenance grating stays exactly where it was
(43 x 58, z 840), now in a steel frame with depth (outside the opening, no narrowing). Around it: one mushroom intake
head on the roof, a thick pipe with flanges into the ground, a locked louvred steel door with a caged lamp (real vertex
light) and a Cyrillic stock sign (712 "ОПАСНО! НЕ ВХОДИТЬ"), a small exhaust stack against the east rock with thawed
ground (gravel, vertex-colour blend; steam position in b3_meta.json `steam_vents`), the smoker's crate on the warm
spot with a thermos and butts (`smoker_spot`), an iced compressor box, a mast with antenna / anemometer and a cable
run, boulders and corner drifts, icicles on the roof edge and the intake hood. No ladder anywhere.
Stock textures only (/workspace/ge/orig), low poly. Solids are cut out of the S3K stan (SOLIDS), keep-out zones are
asserted (rope foot -> S3_start -> grating, the crouch spot z 882, the smoker, every S3K waypoint >= 40 BG).
Offline only, never run in the game."""
import math, random
import numpy as np
import shapely
import kit as K, geom as G, layout as LY
from shapely.geometry import Polygon, Point, box as sbox
from shapely.ops import unary_union

T = LY.TOWER; Y0 = LY.K_FLOOR; YT = LY.TOWER_TOP
def OP(t): return K.mat(t) if t in K.materials() else K.mat_like(t, 1164)      # opaque stock state, texture swapped
def AL(t): return K.mat_like(t, 1463)                                           # alpha-tested grille state
CONC, CONC2, STEEL, RUST, SNOW, SNOWF, ICE = 311, 1094, 299, 1164, 1263, 1264, 982
GRATE_LO, GRATE_HI = -1900 - LY.SHW/2, -1900 + LY.SHW/2
# --------------------------------------------------------------------------------------------- placements (BG)
SPUR = [(-2050, 655), (-1990, 622), (-1900, 630), (-1818, 642), (-1806, 688), (-1836, 726), (-1962, 726),
        (-1992, 742), (-2016, 774), (-2040, 742)]                  # rock spur from the south wall up to the house
WING = [(-2012, 726), (-1960, 726), (-1960, 782), (-1992, 782)]   # sloped concrete blast wing on the west face
CHIM = (-1722.0, 725.0, 24.0, 456.0)                                   # exhaust stack: x, z, side, top y
SMOKER = (-1790.0, 740.0)
SMOKER_LOOK = (0.344, 0.0, -0.939)                                      # pinned (setupgen / audit PINNED), never changed here
# smoker's crate BEHIND him (at -look), turned with his look so one face looks straight at his back: 12 BG behind the
# feet (stan cut +3 leaves the 8+ BG lean floor of checks.LEAN), side 34 (40 closed the neck to the tower: smoker 30 BG west), height 44
_BK = (-SMOKER_LOOK[0], -SMOKER_LOOK[2]); _RT = (_BK[1], -_BK[0])
CRATE = (SMOKER[0] + _BK[0]*29.0, SMOKER[1] + _BK[1]*29.0, 34.0, 44.0)  # x, z, side, height (centre)
def crate_corners(grow=0.0):
    h = CRATE[2]/2 + grow
    return [(CRATE[0] + _BK[0]*a*h + _RT[0]*b*h, CRATE[1] + _BK[1]*a*h + _RT[1]*b*h) for a, b in ((-1, -1), (-1, 1), (1, 1), (1, -1))]
COMP = (-2040.0, 975.0, 50.0, 30.0, 45.0)   # polish 12.11.: north-west foot, readable from the start view                          # compressor box: x, z, w (x), d (z), h
PIPE = dict(x=-1945.0, y=402.0, z_out=860.0, r=8.0)              # pipe out of the north face (west of the grating), elbow down into the snow
BOULDERS = [(-2105.0, 930.0, 22.0, 30.0), (-1735.0, 960.0, 22.0, 26.0), (-1712.0, 870.0, 18.0, 24.0),
            (-2100.0, 760.0, 22.0, 30.0), (-2085.0, 690.0, 16.0, 22.0)]   # + 4 at the wall foot (polish)
DRIFTS = [0, 7, 5, 4]                                              # kessel corner indices with a snow drift
WARM = (-1756.0, 735.0, 40.0, 66.0)                                # thawed ground: centre, gravel radius, blend radius (stack + smoker)
HOOD = dict(x0=-1950.0, x1=-1850.0, y0=444.0, y1=528.0, d=26.0)    # intake hood on the north face (z 840 .. 866), bottom above head height
FAN = dict(c=(-1900.0, 486.0, 851.0), axis='z', R=33.0, blades=5)
DOOR = dict(z0=755.0, z1=805.0, y1=465.0)                          # locked steel door, east face x = -1840
LAMP = (-1834.0, 470.0, 818.0)                                     # caged wall lamp beside the door
MAST = (-1852.0, 815.0)                                            # on the roof, front right (readable from the start view)
MUSH = (-1940.0, 826.0)                                            # mushroom head on the roof, front left
MUSH2 = (-1975.0, 985.0)                                           # second intake head standing in the snow (north-west)
CABLE = [(-1838.0, 846.0), (-1958.0, 850.0), (-1966.0, 968.0), (-2014.0, 975.0)]   # ground cable: house NE corner -> mushroom -> compressor
def roof_y(z): return 562.0 - (z - 720.0) * (10.0/130.0)          # sloped roof: 562 at the rear (rock) .. 552 at the front
SOLIDS = [Polygon(SPUR), sbox(CHIM[0]-CHIM[2]/2, CHIM[1]-CHIM[2]/2, CHIM[0]+CHIM[2]/2, CHIM[1]+CHIM[2]/2),
          Polygon(crate_corners()),
          sbox(COMP[0]-COMP[2]/2, COMP[1]-COMP[3]/2, COMP[0]+COMP[2]/2, COMP[1]+COMP[3]/2),
          Point(PIPE['x'], PIPE['z_out']).buffer(PIPE['r']+5, 2), Point(*MUSH2).buffer(14, 2)] + [Point(x, z).buffer(r*0.85, 2) for x, z, r, h in BOULDERS]
CRATE_POLY = SOLIDS[2]
def stan_cut(): return unary_union(SOLIDS)
def floor_cut(): return SOLIDS[0]   # only the big solids are cut out of the visible floor (budget)
KEEP = dict(path=sbox(GRATE_LO - 4, 840, GRATE_HI + 4, 1062),     # rope foot -> S3_start -> grating
            crouch=Point(-1900, 882).buffer(30), smoker=Point(*SMOKER).buffer(11))
def check_keepout(waypoints):
    cut = stan_cut(); bad = []
    for k, g in KEEP.items():
        if g.intersects(cut): bad.append(k)
    big = unary_union([g for g in SOLIDS if g is not CRATE_POLY])
    for name, (x, z) in waypoints:   # 40 BG from the big solids; the low crate (44 high) at the smoker only 25 BG (body 16 + margin)
        if Point(x, z).distance(big) < 40 or Point(x, z).distance(CRATE_POLY) < 25: bad.append('%s %.0f' % (name, Point(x, z).distance(cut)))
    if bad: raise SystemExit('S3K detail: keep-out zones hit: %s' % bad)

# --------------------------------------------------------------------------------------------- helpers
def quad(m, a, b, c, d, st, front, uvf, **kw): m.quad(a, b, c, d, st, np.array(front, float), uvf, **kw)
def uv_xy(s=1.0): return lambda p: (p[0]*s, -p[1]*s)
def uv_zy(s=1.0): return lambda p: (p[2]*s, -p[1]*s)
def uv_xz(s=1.0): return lambda p: (p[0]*s, p[2]*s)
def prism(m, poly, ylo, yhi_of, st_side, st_top, side_uv=0.42, top=True, inward=False, jag=None, skip=None):
    """Extruded footprint (rock or concrete), side faces outward, top from yhi_of(x, z) (fan triangulated)."""
    n = len(poly); cx = np.mean([p[0] for p in poly]); cz = np.mean([p[1] for p in poly])
    ccw = 1.0 if Polygon(poly).exterior.is_ccw else -1.0
    for i in range(n):
        (x0, z0), (x1, z1) = poly[i], poly[(i+1) % n]
        out = np.array([(z1-z0), 0, -(x1-x0)], float)*ccw; out /= np.linalg.norm(out)   # by orientation (concave footprints)
        L = math.hypot(x1-x0, z1-z0); s0 = 0.0
        if skip and skip(((x0+x1)/2, (z0+z1)/2)): continue
        A, B = (x0, ylo, z0), (x1, ylo, z1); C, D = (x1, yhi_of(x1, z1), z1), (x0, yhi_of(x0, z0), z0)
        if jag:   # a mid row pushed out / in: rock facets
            mx, mz = (x0+x1)/2 + out[0]*jag[i % len(jag)], (z0+z1)/2 + out[2]*jag[i % len(jag)]; my = (ylo + (C[1]+D[1])/2)/2
            M = (mx, my, mz)
            uvf = lambda p, x0=x0, z0=z0: (math.hypot(p[0]-x0, p[2]-z0)*side_uv, -(p[1]-ylo)*side_uv)
            for tri in ((A, B, M), (B, C, M), (C, D, M), (D, A, M)):
                m.tri(list(tri), [uvf(np.array(q)) for q in tri], st_side, out)
        else:
            quad(m, A, B, C, D, st_side, out, lambda p, x0=x0, z0=z0: (math.hypot(p[0]-x0, p[2]-z0)*side_uv, -(p[1]-ylo)*side_uv))
    if top:
        # constrained triangulation (a centroid fan overhangs concave footprints)
        for T_ in shapely.constrained_delaunay_triangles(Polygon(poly)).geoms:
            tri = [(x, yhi_of(x, z), z) for x, z in list(T_.exterior.coords)[:3]]
            m.tri(tri, [(q[0]*0.2, q[2]*0.2) for q in tri], st_top, np.array([0, 1., 0]))
def cyl8(m, axis, a, b, r, h0, h1, st, caps=(False, False), seg=8):
    """8-sided cylinder: axis 'y' (a=x, b=z), 'x' (a=y, b=z), 'z' (a=x, b=y); h along the axis."""
    def P(t, h):
        c, s = math.cos(t)*r, math.sin(t)*r
        return {'y': (a+c, h, b+s), 'x': (h, a+c, b+s), 'z': (a+c, b+s, h)}[axis]
    d = K.DENS.get(K.tex_of(st), 1.0)
    for i in range(seg):
        t0, t1 = 2*math.pi*i/seg, 2*math.pi*(i+1)/seg; tm = (t0+t1)/2
        fr = np.array(P(tm, (h0+h1)/2), float) - np.array(P(0, (h0+h1)/2), float)*0 - np.array({'y': (a, (h0+h1)/2, b), 'x': ((h0+h1)/2, a, b), 'z': (a, b, (h0+h1)/2)}[axis], float)
        S = [(t0*r*d, 0), (t1*r*d, 0), (t1*r*d, -(h1-h0)*d), (t0*r*d, -(h1-h0)*d)]
        Q = [P(t0, h0), P(t1, h0), P(t1, h1), P(t0, h1)]
        m.tri([Q[0], Q[1], Q[2]], [S[0], S[1], S[2]], st, fr); m.tri([Q[0], Q[2], Q[3]], [S[0], S[2], S[3]], st, fr)
        for k, (h, sg) in enumerate(((h0, -1), (h1, 1))):
            if not caps[k]: continue
            c = {'y': (a, h, b), 'x': (h, a, b), 'z': (a, b, h)}[axis]
            ax = np.array({'y': (0, 1, 0), 'x': (1, 0, 0), 'z': (0, 0, 1)}[axis], float)*sg
            m.tri([c, P(t0, h), P(t1, h)], [(0, 0), (r*d*math.cos(t0), r*d*math.sin(t0)), (r*d*math.cos(t1), r*d*math.sin(t1))], st, ax)
def icicle(m, x, y, z, n, L, w=3.0, both=False):
    """a pointed ice sliver hanging from (x, y, z), facing n (two crossed triangles)"""
    for u in (np.array([1., 0, 0]) if abs(n[0]) < 0.5 else np.array([0, 0, 1.]), np.array([0, 0, 1.]) if abs(n[0]) < 0.5 else np.array([1., 0, 0])):
        a = np.array([x, y, z]) - u*w; b = np.array([x, y, z]) + u*w; c = np.array([x, y - L, z])
        fr = np.cross(u, [0, 1, 0]); fr = fr if np.dot(fr, n) >= 0 else -fr
        m.tri([a, b, c], [(0, 0), (8, 0), (4, 24)], OP(ICE), fr if np.linalg.norm(fr) > 0.1 else n, glow=0.15)
        if both: m.tri([b, a, c], [(8, 0), (0, 0), (4, 24)], OP(ICE), -(fr if np.linalg.norm(fr) > 0.1 else n), glow=0.15)

# --------------------------------------------------------------------------------------------- the station
TRIS = {}
def _mark(m, name, n0): TRIS[name] = TRIS.get(name, 0) + len(m.t) - n0; return len(m.t)
def build_station(r, mesh, occ, lights, fx):
    m = mesh; _n = len(m.t); x0, x1, z0, z1 = T; b = 8.0       # corner chamfer
    conc = OP(CONC); conc2 = OP(CONC2); snow = OP(SNOW); steel = OP(STEEL)
    # walls: north face (with the grating hole), east and west faces, chamfered north corners; the south face is in the rock
    yb = Y0
    for (ua, ub, va, vb) in ((x0+b, GRATE_LO-8, yb, YT), (GRATE_HI+8, x1-b, yb, YT), (GRATE_LO-8, GRATE_HI+8, 406, HOOD['y0'])):
        quad(m, (ua, va, z1), (ub, va, z1), (ub, vb, z1), (ua, vb, z1), conc, (0, 0, 1), uv_xy(0.5))
    quad(m, (GRATE_LO-8, HOOD['y1'], z1), (GRATE_HI+8, HOOD['y1'], z1), (GRATE_HI+8, YT, z1), (GRATE_LO-8, YT, z1), conc, (0, 0, 1), uv_xy(0.5))
    for xs, sg in ((x0, -1), (x1, 1)):
        if sg > 0:   # east face carries door and lamp: subdivided so the lamp's vertex light shows on the concrete
            m.grid_quad(np.array([xs, yb, z0], float), np.array([0, 0, 1.]), np.array([0, 1., 0]), z1-b-z0, YT-yb, conc, np.array([1., 0, 0]), uv_zy(0.5), maxq=70)
        else:
            quad(m, (xs, yb, z0), (xs, yb, z1-b), (xs, YT, z1-b), (xs, YT, z0), conc, (sg, 0, 0), uv_zy(0.5))
        xc = xs - sg*b   # chamfer face
        quad(m, (xs, yb, z1-b), (xc, yb, z1), (xc, YT, z1), (xs, YT, z1-b), conc, (sg*0.7, 0, 0.7), lambda p: ((p[0]+p[2])*0.5, -p[1]*0.5))
    occ.append(((x0, yb, z0), (x1, YT, z1)))
    _n = _mark(m, 'walls', _n)
    # plinth / foundation: 6 out, chamfered top with snow on it (north face skips the grating frame)
    for (ua, ub) in ((x0+b, GRATE_LO-8), (GRATE_HI+8, x1-b)):
        quad(m, (ua, yb, z1+6), (ub, yb, z1+6), (ub, yb+8, z1+6), (ua, yb+8, z1+6), conc2, (0, 0, 1), uv_xy(0.5))
        quad(m, (ua, yb+8, z1+6), (ub, yb+8, z1+6), (ub, yb+14, z1), (ua, yb+14, z1), snow, (0, 0.7, 0.7), lambda p: (p[0]*0.3, p[2]*2))
    # end caps of the north plinth runs (at the grating frame and at the chamfer corners): no open profile
    for (ua, ub) in ((x0+b, GRATE_LO-8), (GRATE_HI+8, x1-b)):
        for xe_, sg_ in ((ua, -1), (ub, 1)):
            m.tri([(xe_, yb, z1), (xe_, yb, z1+6), (xe_, yb+8, z1+6)], [(0, 0), (3, 0), (3, -4)], conc2, np.array([sg_, 0, 0.]))
            m.tri([(xe_, yb, z1), (xe_, yb+8, z1+6), (xe_, yb+14, z1)], [(0, 0), (3, -4), (0, -7)], conc2, np.array([sg_, 0, 0.]))
    for xs, sg in ((x0, -1), (x1, 1)):
        zs = (z0+30, z1-b) if sg < 0 else (z0+10, z1-b)
        quad(m, (xs+sg*6, yb, zs[0]), (xs+sg*6, yb, zs[1]), (xs+sg*6, yb+8, zs[1]), (xs+sg*6, yb+8, zs[0]), conc2, (sg, 0, 0), uv_zy(0.5))
        quad(m, (xs+sg*6, yb+8, zs[0]), (xs+sg*6, yb+8, zs[1]), (xs, yb+14, zs[1]), (xs, yb+14, zs[0]), snow, (sg*0.7, 0.7, 0), lambda p: (p[2]*0.3, p[0]*2))
        for ze_, sz_ in ((zs[0], -1), (zs[1], 1)):
            m.tri([(xs, yb, ze_), (xs+sg*6, yb, ze_), (xs+sg*6, yb+8, ze_)], [(0, 0), (3, 0), (3, -4)], conc2, np.array([0, 0, sz_*1.]))
            m.tri([(xs, yb, ze_), (xs+sg*6, yb+8, ze_), (xs, yb+14, ze_)], [(0, 0), (3, -4), (0, -7)], conc2, np.array([0, 0, sz_*1.]))
    _n = _mark(m, 'plinth', _n)
    # roof: slab with 10 overhang, sloped top (rear 562 -> front 552), snow on top, icicles on the front edge
    rx0, rx1, rz0, rz1 = x0-10, x1+10, z0-30, z1+10; ry_lo = YT
    top = lambda x, z: roof_y(z)
    quad(m, (rx0, top(0, rz0), rz0), (rx1, top(0, rz0), rz0), (rx1, top(0, rz1), rz1), (rx0, top(0, rz1), rz1), snow, (0, 1, 0), uv_xz(0.25))
    quad(m, (rx0, ry_lo, rz1), (rx1, ry_lo, rz1), (rx1, top(0, rz1), rz1), (rx0, top(0, rz1), rz1), conc, (0, 0, 1), uv_xy(0.5))
    for xs, sg in ((rx0, -1), (rx1, 1)):
        quad(m, (xs, ry_lo, rz0), (xs, ry_lo, rz1), (xs, top(0, rz1), rz1), (xs, top(0, rz0), rz0), conc, (sg, 0, 0), uv_zy(0.5))
    quad(m, (rx0, ry_lo, rz0), (rx1, ry_lo, rz0), (rx1, ry_lo, rz1), (rx0, ry_lo, rz1), conc, (0, -1, 0), uv_xz(0.5))
    for k, xi in enumerate((-1962, -1931, -1903, -1868, -1838)):
        icicle(m, xi, ry_lo, rz1 - 1, np.array([0, 0, 1.]), (9, 14, 7, 12, 10)[k])
    _n = _mark(m, 'roof', _n)
    # intake hood (main element): 26 deep, louvre of 5 real steel slats, fan rotor behind it, snow on top
    hx0, hx1, hy0, hy1, hd = HOOD['x0'], HOOD['x1'], HOOD['y0'], HOOD['y1'], HOOD['d']; zf = z1 + hd; w = 8.0
    for (a0, a1, c0, c1, faces) in ((hx0, hx1, hy1-w, hy1, 'xXyZ'), (hx0, hx1, hy0, hy0+w, 'xXyYZ'), (hx0, hx0+w, hy0+w, hy1-w, 'xXZ'), (hx1-w, hx1, hy0+w, hy1-w, 'xXZ')):
        m.box(a0, a1, c0, c1, z1, zf, conc, faces=faces)
    quad(m, (hx0, hy1, z1), (hx1, hy1, z1), (hx1, hy1, zf), (hx0, hy1, zf), snow, (0, 1, 0), uv_xz(0.3))   # snow = the hood top (no seam)
    quad(m, (hx0+w, hy0+w, z1+0.6), (hx1-w, hy0+w, z1+0.6), (hx1-w, hy1-w, z1+0.6), (hx0+w, hy1-w, z1+0.6), steel, (0, 0, 1), uv_xy(0.9))   # dark duct back
    # louvre: 5 real slats (steel, 30 deg, double-sided) with gaps, so the turning fan shows through from the basin
    ly0, ly1 = hy0 + w, hy1 - w; nsl = 5; pitch = (ly1 - ly0)/nsl
    for k in range(nsl):
        yc_ = ly0 + pitch*(k + 0.5)
        A = (hx0+w, yc_-2.5, zf-1); B = (hx1-w, yc_-2.5, zf-1); C = (hx1-w, yc_+2.5, zf-9); D = (hx0+w, yc_+2.5, zf-9)
        quad(m, A, B, C, D, steel, (0, -0.85, 0.5), lambda p: (p[0]*0.9, p[2]*0.9 + p[1]*0.5))
        quad(m, D, C, B, A, steel, (0, 0.85, -0.5), lambda p: (p[0]*0.9, p[2]*0.9 + p[1]*0.5))
    fx.rotor(*FAN['c'], FAN['axis'], FAN['R'], FAN['blades'], 'S3K_intake')
    for k, xi in enumerate((-1942, -1916, -1884, -1858)):
        icicle(m, xi, hy0, zf - 1, np.array([0, 0, 1.]), (8, 12, 6, 10)[k], w=2.5, both=True)
    _n = _mark(m, 'hood+fan', _n)
    # Bond's maintenance grating: steel frame with 12 depth OUTSIDE the 43 x 58 opening (inner faces on the opening edges)
    fz0, fz1, fw = z1, z1 + 12, 8.0
    m.box(GRATE_LO-fw, GRATE_LO, Y0, Y0+58+fw, fz0, fz1, steel, faces='xXZY')
    m.box(GRATE_HI, GRATE_HI+fw, Y0, Y0+58+fw, fz0, fz1, steel, faces='xXZY')
    m.box(GRATE_LO, GRATE_HI, Y0+58, Y0+58+fw, fz0, fz1, steel, faces='yZ')
    quad(m, (GRATE_LO-fw, Y0+58, fz1+0.4), (GRATE_HI+fw, Y0+58, fz1+0.4), (GRATE_HI+fw, Y0+58+fw, fz1+0.4), (GRATE_LO-fw, Y0+58+fw, fz1+0.4),
         OP(1101), (0, 0, 1), lambda p: (p[0]*1.0, 32 - (p[1]-(Y0+58))/fw*12))            # hazard stripe on the lintel
    quad(m, (GRATE_LO-fw, Y0+58+fw, fz0), (GRATE_HI+fw, Y0+58+fw, fz0), (GRATE_HI+fw, Y0+58+fw+0.6, fz1), (GRATE_LO-fw, Y0+58+fw+0.6, fz1), snow, (0, 1, 0), uv_xz(0.3))
    # small warning sign over the entry (between the frame lintel and the hood): 712 "ОПАСНО! НЕ ВХОДИТЬ"
    quad(m, (-1918, 422, z1+0.8), (-1882, 422, z1+0.8), (-1882, 431, z1+0.8), (-1918, 431, z1+0.8), OP(712), (0, 0, 1),
         lambda p: ((p[0]+1918)/36*64, 16 - (p[1]-422)/9*16))
    _n = _mark(m, 'grate frame', _n)
    # east face: locked louvred steel door in a concrete frame, sign 712, caged lamp with real light, cable up to the mast
    xe = x1; dz0, dz1, dy1 = DOOR['z0'], DOOR['z1'], DOOR['y1']
    quad(m, (xe+0.6, Y0, dz0), (xe+0.6, Y0, dz1), (xe+0.6, dy1, dz1), (xe+0.6, dy1, dz0), OP(1004), (1, 0, 0),
         lambda p: ((p[2]-dz0)/(dz1-dz0)*32, -(p[1]-Y0)/(dy1-Y0)*32))
    m.box(xe, xe+6, Y0, dy1, dz0-8, dz0, conc, faces='XzZ'); m.box(xe, xe+6, Y0, dy1, dz1, dz1+8, conc, faces='XzZ')
    m.box(xe, xe+7, dy1, dy1+8, dz0-8, dz1+8, conc, faces='XyzZ')
    quad(m, (xe+7.4, dy1+8, dz0-8), (xe+7.4, dy1+8, dz1+8), (xe, dy1+8.6, dz1+8), (xe, dy1+8.6, dz0-8), snow, (0.3, 1, 0), uv_xz(0.3))
    quad(m, (xe+1.0, 418, 762), (xe+1.0, 418, 798), (xe+1.0, 427, 798), (xe+1.0, 427, 762), OP(712), (1, 0, 0),
         lambda p: ((p[2]-762)/36*64, 16 - (p[1]-418)/9*16))
    lx, ly, lz = LAMP
    m.box(xe, lx-1, ly-7, ly+7, lz-6, lz+6, steel, faces='zZyYX')
    t0 = len(m.t)
    quad(m, (lx-0.5, ly-6, lz-5), (lx-0.5, ly-6, lz+5), (lx-0.5, ly+6, lz+5), (lx-0.5, ly+6, lz-5), G.sec(205), (1, 0, 0),
         lambda p: ((p[2]-(lz-5))/10*32, -(p[1]-(ly-6))/12*32), glow=0.9, lit=False)
    lights.append(K.Light((lx+14, ly, lz), rgb=(1.0, 0.93, 0.78), radius=230, power=1.0))
    G.META['lamps'].append(dict(room=r['key'], pos=[float(lx), float(ly), float(lz)], size=10, power=1.0, radius=230, tris=[t0, len(m.t)], light=len(lights)-1))
    m.box(xe, xe+3, ly+8, roof_y(828)+1, 826, 830, steel, faces='XZ')                   # cable run lamp -> roof -> mast
    m.box(xe-12, xe-9, roof_y(780), roof_y(780)+3, MAST[1]+2, 830, steel, faces='YxX')
    _n = _mark(m, 'door+lamp+cable', _n)
    # mast on the roof: pole, cross arm with two anemometer cups, antenna whip
    mx, mz = MAST; my = roof_y(mz)
    m.box(mx-2, mx+2, my, my+130, mz-2, mz+2, steel, faces='xXzZ')
    m.box(mx-16, mx+16, my+118, my+121, mz-1.5, mz+1.5, steel, faces='zZY')
    for cxp, fc in ((mx-16, 'xZ'), (mx+16, 'XZ')): m.box(cxp-3, cxp+3, my+116, my+124, mz-3, mz+3, OP(RUST), faces=fc)
    m.box(mx-0.8, mx+0.8, my+130, my+175, mz-0.8, mz+0.8, steel, faces='xZ')
    _n = _mark(m, 'mast', _n)
    # mushroom intake head on the roof (8 sides): pipe, grille band, hood
    ux, uz = MUSH; uy = roof_y(uz)
    cyl8(m, 'y', ux, uz, 7, uy-2, uy+38, steel, seg=6)
    cyl8(m, 'y', ux, uz, 12, uy+38, uy+50, OP(1463), seg=6)
    hood = [(ux + 18*math.cos(2*math.pi*i/8), uy+50, uz + 18*math.sin(2*math.pi*i/8)) for i in range(8)]
    for i in range(8):
        tri = [(ux, uy+62, uz), hood[i], hood[(i+1) % 8]]
        m.tri(tri, [(q[0]*0.3, q[2]*0.3) for q in tri], snow, np.array([0, 1., 0]))
    for i in range(1, 7):   # hood underside (8-gon fan)
        tri = [hood[0], hood[i+1], hood[i]]
        m.tri(tri, [(q[0]*0.3, q[2]*0.3) for q in tri], steel, np.array([0, -1., 0]))
    _n = _mark(m, 'mushroom', _n)
    # second intake head standing in the snow (taller pipe, same hood), cable trench marker posts
    ux2, uz2 = MUSH2
    cyl8(m, 'y', ux2, uz2, 8, Y0, Y0+66, steel, seg=6)
    cyl8(m, 'y', ux2, uz2, 12, Y0+66, Y0+78, OP(1463), seg=6)
    hood2 = [(ux2 + 18*math.cos(2*math.pi*i/8), Y0+78, uz2 + 18*math.sin(2*math.pi*i/8)) for i in range(8)]
    for i in range(8):
        tri = [(ux2, Y0+90, uz2), hood2[i], hood2[(i+1) % 8]]
        m.tri(tri, [(q[0]*0.3, q[2]*0.3) for q in tri], snow, np.array([0, 1., 0]))
    for i in range(1, 7):
        tri = [hood2[0], hood2[i+1], hood2[i]]
        m.tri(tri, [(q[0]*0.3, q[2]*0.3) for q in tri], steel, np.array([0, -1., 0]))
    occ.append(((ux2-12, Y0, uz2-12), (ux2+12, Y0+90, uz2+12)))
    _n = _mark(m, 'mushroom2', _n)
    # cable: down the NE house corner, then a black rubber cable on the snow to the second head and the compressor
    m.box(x1, x1+2.5, Y0, roof_y(838)+1, 836, 838.5, steel, faces='XZ')
    for (ax, az), (bx_, bz_) in zip(CABLE, CABLE[1:]):
        dx, dz = bx_ - ax, bz_ - az; L = math.hypot(dx, dz); nx, nz = -dz/L*1.4, dx/L*1.4; ns = max(1, int(math.ceil(L/12.0)))
        for q in range(ns):   # draped over the drifts in 12 BG steps (on the flat walk area it lies 0.7 above the snow)
            a0, b0 = q/ns, (q+1)/ns; pa = (ax + dx*a0, az + dz*a0); pb = (ax + dx*b0, az + dz*b0)
            ya, yb = Y0 + _cab_y(*pa), Y0 + _cab_y(*pb)
            quad(m, (pa[0]-nx, ya, pa[1]-nz), (pb[0]-nx, yb, pb[1]-nz), (pb[0]+nx, yb, pb[1]+nz), (pa[0]+nx, ya, pa[1]+nz), OP(1366), (0, 1, 0), lambda p: (p[0]*0.5, p[2]*0.5))
    _n = _mark(m, 'cable', _n)
    # thick pipe out of the north face (west of the grating), elbow, down into the snow; flanges at the wall and on the ground
    px, py, pzo, pr = PIPE['x'], PIPE['y'], PIPE['z_out'], PIPE['r']
    cyl8(m, 'z', px, py, pr, z1, pzo - pr, steel, seg=6)
    m.box(px-pr-1, px+pr+1, py-pr-1, py+pr+1, pzo-pr-1, pzo+pr+1, OP(RUST), faces='xXYzZy')                 # elbow
    cyl8(m, 'y', px, pzo, pr, Y0, py-pr-1, steel, seg=6)
    m.box(px-13, px+13, py-13, py+13, z1, z1+4, OP(RUST), faces='xXyYZ')                                   # wall flange
    m.box(px-13, px+13, Y0, Y0+4, pzo-13, pzo+13, OP(RUST), faces='xXzZY')                                 # ground flange
    occ.append(((px-pr, Y0, z1), (px+pr, py+pr, pzo+pr)))
    _n = _mark(m, 'pipe', _n)
    _n = _mark(m, 'wing', _n)
    # exhaust stack (warm air, steam from Main's hook) with a cap; thawed gravel ground around it (floor pass below)
    cx_, cz_, cs, ctop = CHIM; h2 = cs/2
    m.box(cx_-h2, cx_+h2, Y0, ctop-6, cz_-h2, cz_+h2, conc, faces='xXzZ')
    m.box(cx_-h2-3, cx_+h2+3, ctop-6, ctop, cz_-h2-3, cz_+h2+3, steel, faces='xXzZyY')
    occ.append(((cx_-h2, Y0, cz_-h2), (cx_+h2, ctop, cz_+h2)))
    # exhaust duct house -> stack along the rock foot, above head height (y 432..448): the stack is fed by the station
    m.box(x1, cx_-h2, 432, 448, cz_-h2+2, cz_-h2+18, steel, faces='yYzZ')
    _n = _mark(m, 'stack', _n)
    # smoker's crate (stock 1137) on the warm spot, thermos (6 sides) on top, three butts on the ground
    kx, kz, ks, kh = CRATE; k2 = ks/2; cc = crate_corners(); y1 = Y0 + kh; cst = OP(1137)
    for i in range(4):     # four sides (outward normals), stock crate texture one tile per face
        (ax, az), (bx_, bz_) = cc[i], cc[(i+1) % 4]; nx, nz = (bz_ - az), -(bx_ - ax); ln = math.hypot(nx, nz); nx, nz = nx/ln, nz/ln
        if nx*(ax - kx) + nz*(az - kz) < 0: nx, nz = -nx, -nz; (ax, az), (bx_, bz_) = (bx_, bz_), (ax, az)
        A, B_, C_, D_ = (ax, Y0, az), (bx_, Y0, bz_), (bx_, y1, bz_), (ax, y1, az)
        quad(m, D_, C_, B_, A, cst, (nx, 0, nz), lambda p, a0=(ax, az): (math.dist((p[0], p[2]), a0)/ks*32, -(p[1]-Y0)/kh*32))   # 1137 is 32x32: one crate face per side
    quad(m, (cc[0][0], y1, cc[0][1]), (cc[1][0], y1, cc[1][1]), (cc[2][0], y1, cc[2][1]), (cc[3][0], y1, cc[3][1]), cst, (0, 1, 0),
         lambda p: (((p[0]-kx)*_RT[0] + (p[2]-kz)*_RT[1])/ks*32 + 16, ((p[0]-kx)*_BK[0] + (p[2]-kz)*_BK[1])/ks*32 + 16))
    lc = crate_corners(0.3); ly0 = y1 - 4      # steel lid band + corner battens, 0.3 BG proud (size / top 384 unchanged)
    for i in range(4):
        (ax, az), (bx_, bz_) = lc[i], lc[(i+1) % 4]; mx_, mz_ = (ax+bx_)/2 - kx, (az+bz_)/2 - kz
        quad(m, (ax, y1, az), (bx_, y1, bz_), (bx_, ly0, bz_), (ax, ly0, az), OP(STEEL), (mx_, 0, mz_), lambda p: (p[0]*0.6 + p[2]*0.6, -p[1]*0.6))
    for (cx0, cz0) in lc:
        ux_, uz_ = (cx0 - kx), (cz0 - kz); L = math.hypot(ux_, uz_); ux_, uz_ = ux_/L, uz_/L
        for (wx, wz) in (_BK, _RT):
            sg = math.copysign(1, (cx0-kx)*wx + (cz0-kz)*wz); ex, ez = cx0 - wx*4*sg, cz0 - wz*4*sg
            quad(m, (cx0, Y0, cz0), (ex, Y0, ez), (ex, ly0, ez), (cx0, ly0, cz0), OP(STEEL), (ux_, 0, uz_), lambda p: (p[0]*0.6 + p[2]*0.6, -p[1]*0.6))
    occ.append(((min(c[0] for c in cc), Y0, min(c[1] for c in cc)), (max(c[0] for c in cc), y1, max(c[1] for c in cc))))
    tx, tz = kx + _RT[0]*9 + _BK[0]*4, kz + _RT[1]*9 + _BK[1]*4      # thermos on the top (Animation Bot value f4f42dc)
    cyl8(m, 'y', tx, tz, 3.2, y1, y1 + 13, OP(914), caps=(False, True), seg=6)
    BUTTS = [(SMOKER[0] + SMOKER_LOOK[0]*13 + _RT[0]*s_, SMOKER[1] + SMOKER_LOOK[2]*13 + _RT[1]*s_, a) for s_, a in ((-6, 0.3), (7, 2.2))]
    for (bx, bz, a) in BUTTS:   # two butts in front of his feet
        u = np.array([math.cos(a), 0, math.sin(a)])*2.2; v = np.array([-math.sin(a), 0, math.cos(a)])*0.7; c = np.array([bx, Y0+0.4, bz])
        quad(m, c-u-v, c+u-v, c+u+v, c-u+v, OP(295), (0, 1, 0), lambda p: (p[0], p[2]))
    _n = _mark(m, 'crate', _n)
    # iced compressor box, grille on its north face, snow and two icicles
    qx, qz, qw, qd, qh = COMP
    m.box(qx-qw/2, qx+qw/2, Y0, Y0+qh, qz-qd/2, qz+qd/2, OP(RUST), faces='xXzZY')
    quad(m, (qx-qw/2+6, Y0+8, qz+qd/2+0.5), (qx+qw/2-6, Y0+8, qz+qd/2+0.5), (qx+qw/2-6, Y0+qh-8, qz+qd/2+0.5), (qx-qw/2+6, Y0+qh-8, qz+qd/2+0.5),
         OP(1461), (0, 0, 1), lambda p: ((p[0]-(qx-qw/2+6))/(qw-12)*32, -(p[1]-(Y0+8))/(qh-16)*32))
    quad(m, (qx-qw/2-1, Y0+qh, qz-qd/2-1), (qx+qw/2+1, Y0+qh, qz-qd/2-1), (qx+qw/2+1, Y0+qh+2, qz+qd/2+1), (qx-qw/2-1, Y0+qh+2, qz+qd/2+1), snow, (0, 1, 0), uv_xz(0.3))
    for xi in (qx-12, qx+9): icicle(m, xi, Y0+qh, qz+qd/2+1, np.array([0, 0, 1.]), 9, w=2.2)
    occ.append(((qx-qw/2, Y0, qz-qd/2), (qx+qw/2, Y0+qh, qz+qd/2)))
    _n = _mark(m, 'compressor', _n)
    # meta for Main / NPC / Animation Bot
    G.META.setdefault('s3k', {})
    G.META['s3k'].update(
        fan=dict(room='S3K', part='rotor:S3K_intake', center=list(FAN['c']), axis=[0, 0, 1], radius=FAN['R'], blades=FAN['blades'],
                 behind='intake hood louvre (5 steel slats) on the north face, z %.0f; NOT behind Bond\'s grating' % (z1+hd)),
        steam_vents=[dict(room='S3K', pos=[cx_, ctop + 1.0, cz_], dir=[0.0, 1.0, 0.0], radius=h2 - 2, what='exhaust stack (warm bunker air)')],
        smoker_spot=dict(room='S3K', crate=dict(center=[round(kx, 2), Y0 + kh/2, round(kz, 2)], size=[ks, kh, ks], top_y=Y0 + kh, texture=1137,
                                                 yaw_face_normal=[SMOKER_LOOK[0], 0.0, SMOKER_LOOK[2]], corners_xz=[[round(a, 2), round(b, 2)] for a, b in cc]),
                         lean_normal=[SMOKER_LOOK[0], 0.0, SMOKER_LOOK[2]], lean_gap=12.0, thermos=dict(pos=[round(tx, 2), Y0 + kh, round(tz, 2)], radius=3.2, height=13.0, sides=6),
                         butts=[[round(bx, 2), Y0, round(bz, 2)] for bx, bz, _ in BUTTS], warm_air_from=[cx_, Y0 + 60, cz_],
                         guard=dict(name='S3_smoker', pos=[SMOKER[0], Y0, SMOKER[1]], look=list(SMOKER_LOOK), back_to='crate face 12 BG behind him (at -look), crate turned with his look')),
        lamp=dict(pos=list(LAMP), radius=230, power=1.0, texture='sec 205 (caged lamp)'), door=dict(x=xe, z=[dz0, dz1], y=[Y0, dy1], texture=1004, sign=712, usable=False),
        mushroom=dict(pos=[ux, uy, uz], height=62, radius=18), mast=dict(pos=[mx, my, mz], height=175),
        exhaust_duct=dict(x=[x1, cx_-h2], y=[432, 448], z=[cz_-h2+2, cz_-h2+18]),
        thawed=dict(center=[WARM[0], WARM[1]], gravel_r=WARM[2], blend_r=WARM[3], texture=1063),
        warm_zones=[dict(name='S3K_exhaust_warm', room='S3K', center=[WARM[0], WARM[1]], radius=WARM[3], y=[Y0, ctop + 40.0],
                         covers=['exhaust stack', 'steam vent', 'S3_smoker', 'smoker crate'],
                         note='circle in x/z, y range world BG: no cold idles / breath-cold logic inside')])

def warm_tint(x, z):
    """vertex-colour factor of the thawed ring (1 = untouched snow)"""
    d = math.hypot(x - WARM[0], z - WARM[1])
    t = max(0.0, min(1.0, (d - WARM[2]) / (WARM[3] - WARM[2])))
    t = t*t*(3 - 2*t)
    return (0.62 + 0.38*t, 0.56 + 0.44*t, 0.50 + 0.50*t)
def rock_shade(y, x, z):
    """vertex-colour factor on the basin rock (no extra triangles): contact shadow at the snow line, darker lower band,
    full light on the snowy crown, a slight per-vertex variation so the facets do not read as one flat print"""
    h = max(0.0, min(1.0, (y - Y0) / 260.0)); h = h*h*(3 - 2*h)
    v = 0.92 + 0.16*((math.sin(x*0.071 + z*0.053) + math.sin(x*0.029 - z*0.087)) * 0.25 + 0.5)
    f = (0.58 + 0.42*h) * v
    return (f*0.97, f*0.99, f*1.04)                  # cold, slightly blue in the shade
_STAN = None
def stan_poly():
    """walkable snow of S3K (build.room_stan): basin -15, tower +15, solids +10 (crate +3), necks < 16 opened, the grating mouth"""
    global _STAN
    if _STAN is None:
        gd = [d for d in LY.DOORS if d.get('name') == 'S3_grate_tower'][0]
        P = Polygon(LY.KESSEL).buffer(-15, join_style=2).difference(sbox(T[0]-15, T[2]-15, T[1]+15, T[3]+15))
        P = P.difference(unary_union([g.buffer(3 if g is CRATE_POLY else 10, join_style=2) for g in SOLIDS]))
        P = P.buffer(-8, join_style=2).buffer(8, join_style=2).intersection(P)
        if P.geom_type == 'MultiPolygon': P = max(P.geoms, key=lambda g: g.area)
        P = P.union(sbox(gd['lo'], T[3], gd['hi'], T[3] + 16)).buffer(0)
        if P.geom_type == 'MultiPolygon': P = max(P.geoms, key=lambda g: g.area)
        _STAN = P
    return _STAN
_KIN = Polygon(LY.KESSEL); _BLD = unary_union([sbox(T[0], T[2], T[1], T[3]), Polygon(SPUR), Polygon(WING)])
_WALK = None
def _walk():
    global _WALK
    if _WALK is None:
        _WALK = (stan_poly().buffer(3.0, join_style=2), unary_union(list(KEEP.values())).buffer(6), unary_union([Point(x, z).buffer(30) for x, z in PADS_FLAT]))
    return _WALK
PADS_FLAT = [(-1900, 1035), (-1900, 1055), (-1790, 740), (-1900, 950), (-1900, 890), (-1760, 790), (-1840, 1010), (-2040, 880), (-1936, 916), (-1816, 876)]
def snow_h(x, z):
    """visual snow height above the floor (BG): drifts blown against the rock walls and the house, low wind ripples; the
    keep-out zones (rope foot -> start -> grating, crouch spot, smoker) and 30 BG round every S3K pad stay at 0, the walkable
    stan area (+2) <= 1.2 BG, the thawed gravel 0; the real drifts lie in the 15 BG wall margin and round the solids"""
    p = Point(x, z); walk, keep, pads = _walk()
    dw = _KIN.exterior.distance(p); db = _BLD.distance(p)
    h = 24.0*max(0.0, 1 - dw/55.0)**2 + 15.0*max(0.0, 1 - db/38.0)**2 + 1.6*(math.sin(x*0.043 + z*0.017) + math.sin(z*0.061 - x*0.029) + 2)
    dwarm = math.hypot(x - WARM[0], z - WARM[1]); h *= max(0.0, min(1.0, (dwarm - WARM[2] - 2) / 26.0))
    if keep.contains(p) or pads.contains(p): return 0.0
    if walk.contains(p): h = min(h, 1.2)              # stan area: ripples only (audit: drawn floor within 1.5 BG of the stan)
    return round(h, 2)
def _cab_y(x, z):
    """cable height over the floor: 0.7 over the drifts, on the walk area at most 1.45 (audit: drawn floor within 1.5 BG of the stan)"""
    h = snow_h(x, z)
    return min(h + 0.3, 1.45) if _walk()[0].contains(Point(x, z)) else h + 0.7
def floor_polys(poly):
    """split the snow floor: gravel disc (thawed, 8-gon) and the rest; the soft edge comes from warm_tint (vertex colour)"""
    disc = Point(WARM[0], WARM[1]).buffer(WARM[2], 2).intersection(poly)
    rest = poly.difference(disc); W = stan_poly().buffer(2.0, join_style=2); cells = []
    for part, C in ((rest.intersection(W), 90.0), (rest.difference(W), 60.0)):   # flat walk area (coarse), drift margin (finer)
        if part.is_empty: continue
        x0, z0, x1, z1 = part.bounds
        for i in range(int((x1 - x0)//C) + 1):
            for j in range(int((z1 - z0)//C) + 1):
                c = part.intersection(sbox(x0 + i*C, z0 + j*C, x0 + (i+1)*C, z0 + (j+1)*C))
                if not c.is_empty and c.area > 1: cells.append(c)
    return [(disc, OP(1063), 0.5)] + [(c, OP(SNOWF), 0.14) for c in cells]

# --------------------------------------------------------------------------------------------- basin details
def build_basin_details(r, mesh, occ, rock):
    m = mesh; _n = len(m.t); snow = OP(SNOW)
    # rock spur: facets with an outward jag row, top falls from the crown (rear) to the house roof (front), snow on top
    def spur_y(x, z): return 572.0 + (min(726.0, max(622.0, z)) - 726.0) * -1.15 + 18*math.sin(x*0.05)
    kin = Polygon(LY.KESSEL).buffer(-2)
    prism(m, SPUR, Y0, spur_y, rock, snow, side_uv=0.42, jag=[10, -6, 14, 4, 12, -4, 8, 10, 6, 12],
          skip=lambda c: not kin.contains(Point(*c)))   # faces outside the basin are never seen
    occ.append(((-2050, Y0, 622), (-1806, 690, 726)))
    _n = _mark(m, 'spur', _n)
    # boulders: low-poly rocks (6 around + 2 on top)
    for i, (bx, bz, br, bh) in enumerate(BOULDERS):
        rnd = random.Random(31 + i)
        ring = [(bx + br*(0.8 + 0.3*rnd.random())*math.cos(2*math.pi*k/5 + 0.3), Y0, bz + br*(0.8 + 0.3*rnd.random())*math.sin(2*math.pi*k/5 + 0.3)) for k in range(5)]
        mid = [(bx + (q[0]-bx)*0.7, Y0 + bh*(0.55 + 0.2*rnd.random()), bz + (q[2]-bz)*0.7) for q in ring]
        topp = (bx + rnd.uniform(-4, 4), Y0 + bh, bz + rnd.uniform(-4, 4))
        for k in range(5):
            a, b2, c, d = ring[k], ring[(k+1) % 5], mid[(k+1) % 5], mid[k]
            fr = np.array([(a[0]+b2[0])/2 - bx, 0.3, (a[2]+b2[2])/2 - bz])
            m.tri([a, b2, c], [(a[0]*0.42, -0), (b2[0]*0.42, 0), (c[0]*0.42, -bh*0.3)], rock, fr)
            m.tri([a, c, d], [(a[0]*0.42, 0), (c[0]*0.42, -bh*0.3), (d[0]*0.42, -bh*0.3)], rock, fr)
            m.tri([d, c, topp], [(d[0]*0.2, d[2]*0.2), (c[0]*0.2, c[2]*0.2), (topp[0]*0.2, topp[2]*0.2)], snow, np.array([0, 1., 0]))
        occ.append(((bx-br, Y0, bz-br), (bx+br, Y0+bh, bz+br)))
    _n = _mark(m, 'boulders', _n)
    # corner drifts (low, inside the 15 BG wall margin plus a little): 3 tris each
    P = LY.KESSEL; n = len(P)
    cx, cz = np.mean([p[0] for p in P]), np.mean([p[1] for p in P])
    for i in DRIFTS:
        c = np.array([P[i][0], Y0, P[i][1]]); a = np.array([P[(i-1) % n][0], Y0, P[(i-1) % n][1]]); b2 = np.array([P[(i+1) % n][0], Y0, P[(i+1) % n][1]])
        ua = (a - c)/np.linalg.norm(a - c); ub = (b2 - c)/np.linalg.norm(b2 - c)
        inn = np.array([cx - c[0], 0, cz - c[2]]); inn /= np.linalg.norm(inn)
        top = c + np.array([0, 34, 0]); A = c + ua*55; B = c + ub*55; I = c + inn*16   # stays inside the 15 BG wall margin (no stan under it)
        for tri in ((top, A, I), (top, I, B)):
            m.tri(list(tri), [(q[0]*0.14, q[2]*0.14) for q in tri], OP(SNOWF), np.array([inn[0], 1.0, inn[2]]))
    _n = _mark(m, 'drifts', _n)
    # rope anchor: steel plate + eye bolt in the rock at the rope top
    a = np.array(LY.ROPE_TOP)
    m.box(a[0]-7, a[0]+7, a[1]-12, a[1]+4, a[2]+3, a[2]+5, OP(STEEL), faces='zxXyY')
    m.box(a[0]-1.5, a[0]+1.5, a[1]-3, a[1]+3, a[2]-6, a[2]+3, OP(RUST), faces='xXyYz')

# --------------------------------------------------------------------------------------------- S3T inside + D0
def build_filter_chamber(r, mesh, occ):
    """inside the house (visible through Bond's grating and in the intro): a row of filter cassettes on the south wall,
    the fan duct box above them, frost on the floor under the grating"""
    m = mesh; x0, x1, z0, z1 = T; y = r['y']
    m.box(x0+4, x1-4, y, y+6, z0+1, z0+30, OP(STEEL), faces='Zy' if False else 'Z')
    for i in range(4):
        u0 = x0 + 8 + i*27; u1 = u0 + 24
        m.box(u0, u1, y+6, y+78, z0+1, z0+28, OP(RUST), faces='Zx' if i == 0 else 'Z')
        quad(m, (u0+3, y+12, z0+28.6), (u1-3, y+12, z0+28.6), (u1-3, y+72, z0+28.6), (u0+3, y+72, z0+28.6), OP(773), (0, 0, 1),
             lambda p, u0=u0: ((p[0]-u0)*1.2, -(p[1]-y)*0.9))
    m.box(x0+4, x1-4, y+78, y+84, z0+1, z0+31, OP(STEEL), faces='ZY')
    m.box(-1925, -1875, y+150, y+230, z0+1, z0+40, OP(RUST), faces='Zxy')                 # fan duct box down from the hood
    for (a0, a1, b0, b1) in ((-1925, -1880, 805, 838), (-1955, -1915, 760, 800)):        # frost
        quad(m, (a0, y+0.5, b0), (a1, y+0.5, b0), (a1, y+0.5, b1), (a0, y+0.5, b1), OP(1265), (0, 1, 0), uv_xz(0.6))
    occ.append(((x0, y, z0), (x1, y+84, z0+31)))
def build_duct_detail(r, mesh):
    """D0 ducts: joint frames every ~64 BG (299 strips), a cable bundle under the roof, frost in D0a, a bent sheet at the
    D0k -> D0b bend"""
    m = mesh; key = r['key']; y0 = r['y']; h = r['h']; st = OP(STEEL)
    for (x0, x1, z0, z1) in r['rects']:
        along_x = (x1 - x0) >= (z1 - z0)
        L = (x1 - x0) if along_x else (z1 - z0)
        n_j = max(1, int(L // 64))
        for j in range(1, n_j + 1):
            u = (x0 if along_x else z0) + L*j/(n_j + 1)
            if along_x:
                for (zz, sg) in ((z0 + 0.4, 1), (z1 - 0.4, -1)):
                    quad(m, (u-2, y0, zz), (u+2, y0, zz), (u+2, y0+h, zz), (u-2, y0, zz) if False else (u-2, y0+h, zz), st, (0, 0, sg), uv_xy(0.9))
                quad(m, (u-2, y0+h-0.4, z0), (u+2, y0+h-0.4, z0), (u+2, y0+h-0.4, z1), (u-2, y0+h-0.4, z1), st, (0, -1, 0), uv_xz(0.9))
            else:
                for (xx, sg) in ((x0 + 0.4, 1), (x1 - 0.4, -1)):
                    quad(m, (xx, y0, u-2), (xx, y0, u+2), (xx, y0+h, u+2), (xx, y0+h, u-2), st, (sg, 0, 0), uv_zy(0.9))
                quad(m, (x0, y0+h-0.4, u-2), (x0, y0+h-0.4, u+2), (x1, y0+h-0.4, u+2), (x1, y0+h-0.4, u-2), st, (0, -1, 0), uv_xz(0.9))
        # cable bundle under the roof along the duct, 4 BG off one wall
        if along_x: m.box(x0, x1, y0+h-5, y0+h-1, z1-9, z1-5, OP(RUST), faces='yz')
        else: m.box(x1-9, x1-5, y0+h-5, y0+h-1, z0, z1, OP(RUST), faces='yx')
    if key == 'D0a':
        x0, x1, z0, z1 = r['rects'][0]
        quad(m, (x0, y0+0.5, z0+2), (x0+30, y0+0.5, z0+2), (x0+30, y0+0.5, z1-2), (x0, y0+0.5, z1-2), OP(1265), (0, 1, 0), uv_xz(0.6))
        for zz, sg in ((z0+0.6, 1), (z1-0.6, -1)):
            quad(m, (x0, y0+2, zz), (x0+22, y0+2, zz), (x0+10, y0+26, zz), (x0, y0+34, zz), OP(1265), (0, 0, sg), uv_xy(0.6))
    if key == 'D0k':   # bent sheet (Blechwinkel) at the bend into D0b
        x0, x1, z0, z1 = r['rects'][0]; xb = -1720 - LY.SHW/2
        quad(m, (xb, y0+h-12, z0+0.5), (xb+12, y0+h-0.5, z0+0.5), (xb+12, y0+h-0.5, z0+16), (xb, y0+h-12, z0+16), st, (0.7, -0.7, 0), uv_zy(0.9))
