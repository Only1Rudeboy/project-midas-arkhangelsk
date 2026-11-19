"""control_v13: the two ventilation fans of room 93, rebuilt.

v9..v12 drew each fan as a 20-unit-deep cup with the stock fan-grille TEXTURE
(0x5b6) on its back plate, a coarse 4-bar X guard and a 76-triangle rotor whose
vertices the runtime re-rounded to whole units every tick (= the wobble).

v13 (this module, authored world units, fan axis = +z into the unit):
  * bezel: collar, chamfer, front ring and rolled inner lip (32 segments)
  * a real round duct (r 20) 50 units deep into the unit body, darkening
    toward the back (baked), stator struts, motor can, dark back plate
  * guard grille: 5 concentric round wires (ridge profile = reads as round
    wire at oblique angles) over 16 radial spokes, domed centre badge
  * rotor: spinner (curved nose) + hub, 7 twisted, cambered blades with
    thickness, sweep and a pitch from 48 deg (root) to 24 deg (tip)
Everything except the back plate (kept in the room list for bullets) goes to
the matrix tail: vertices stored 16x finer than a BG unit around the fan
centre, drawn under a per-frame G_MTX (scale 1/16 [* rotation] + centre), so
the rotor turns RIGID about its exact axis and nothing is re-rounded.
"""
import math

N = 32            # segments: bezel, duct, grille rings
NH = 24           # segments: hub, spinner, motor
FZ = 270          # unit front face (z)
R_DUCT = 20.0
Z_BACK = 318.0    # duct end / back plate
HOLE_R = 21.5     # opening in the (integer) front face; hidden behind the bezel collar (r 23.4)
NB = 7
PHASE_DEG = 360.0/(2*NB)       # fan 1 runs half a blade pitch ahead (no visible lock-step)
K = 16                          # tail vertex units per BG unit
# blade sections: radius, half chord (deg), pitch (deg), sweep (deg), thickness
BLADE = [(4.6, 26.0, 48.0, 0.0, 0.70), (7.0, 23.0, 44.0, 1.0, 0.62), (10.0, 20.0, 38.0, 2.5, 0.52),
         (13.0, 17.5, 33.0, 4.5, 0.44), (16.0, 15.5, 28.0, 7.0, 0.36), (18.4, 13.5, 25.0, 9.5, 0.30),
         (19.0, 10.0, 24.0, 10.5, 0.26)]
ZC_BLADE = 291.0
HUB = [(0.0, 281.6), (2.4, 282.1), (4.2, 283.3), (5.2, 285.6), (5.2, 296.6)]
MOTOR = [(0.0, 297.6), (5.8, 297.6), (6.5, 298.5), (6.5, 318.0)]
STRUT_ANG = [90.0, 210.0, 330.0]
STRUT = dict(r0=6.2, r1=20.3, w=1.6, z0=300.0, z1=303.0)
GRILLE_RINGS = [10.0, 15.0, 19.6, 22.4]
GRILLE = dict(zr=266.0, zr_edge=266.35, wr=0.8, zs=266.9, zs_edge=267.25, ws=0.65, ns=16, r0=6.0, r1=22.4)
BEZEL = [(23.4, 270.0), (23.4, 268.8), (22.5, 267.8), (20.8, 267.8), (20.0, 268.6)]   # r 23.4: 0.6 clear of the conduit between the fans
DUCT_Z = [268.6, 274.0, 284.0, 296.0, 307.0, 318.0]
DUCT_T_TEXELS = 64.0            # duct depth = exactly 2 texture tiles
TILES_AROUND = 4                # 4 x 32 texels around (r 20: ~1 texel/unit), seam on a tile edge


def s15(t):
    t = max(0.0, min(1.0, t)); return t*t*(3 - 2*t)


class Fan:
    """Builds one fan. tris: list of (part, statekey, [v,v,v]) with v =
    [x,y,z,s*32,t*32,r,g,b,a] in authored world coordinates; part in
    ('static', 'rotor'); statekey in ('panel', 'duct', 'grille')."""

    def __init__(self, cx, cy, orient):
        self.cx, self.cy = cx, cy; self.orient = orient; self.tris = []

    def P(self, r, a, z): return (self.cx + r*math.cos(a), self.cy + r*math.sin(a), z)

    def add(self, part, st, pts, want):
        """pts: [(x,y,z,s,t,col)], quad or tri, visible side 'want'."""
        vs = [[x, y, z, s*32, t*32, c, c, c, 255] for x, y, z, s, t, c in pts]
        qs = [vs] if len(vs) == 3 else [[vs[0], vs[1], vs[2]], [vs[0], vs[2], vs[3]]]
        for q in qs:
            if _area(q) > 1e-6: self.tris.append((part, st, self.orient(q, want)))

    def revolve(self, part, st, prof, n, side, col, uv_t, s_tiles=TILES_AROUND, light=None):
        """Surface of revolution through profile points (r, z). The visible
        side's normal in the (r, z) plane is side*(dz, -dr) of each profile
        segment. col(i_profile, angle) -> colour; uv_t(i_profile) -> t texels;
        s runs s_tiles whole 32-texel tiles around (seam on a tile edge)."""
        for k in range(len(prof) - 1):
            (r0, z0), (r1, z1) = prof[k], prof[k + 1]
            dr, dz = r1 - r0, z1 - z0
            nr, nz = dz*side, -dr*side            # left normal in (r, z)
            for i in range(n):
                a0, a1 = 2*math.pi*i/n, 2*math.pi*(i + 1)/n; am = (a0 + a1)/2
                want = (nr*math.cos(am), nr*math.sin(am), nz)
                sa, sb = i*32.0*s_tiles/n, (i + 1)*32.0*s_tiles/n
                pts = []
                for (r, z, kk), a, s in (((r0, z0, k), a0, sa), ((r0, z0, k), a1, sb), ((r1, z1, k + 1), a1, sb), ((r1, z1, k + 1), a0, sa)):
                    pts.append((*self.P(r, a, z), s, uv_t(kk), col(kk, a)))
                if r0 < 1e-9: pts = [pts[0], pts[2], pts[3]]
                elif r1 < 1e-9: pts = pts[:3]
                self.add(part, st, pts, want)

    def build(self):
        up = lambda a: math.sin(a)                 # +y component of the radial direction
        # bezel (lit front)
        bcol = [118, 128, 168, 158, 132]
        arc = [0.0]
        for (r0, z0), (r1, z1) in zip(BEZEL, BEZEL[1:]): arc.append(arc[-1] + math.hypot(r1 - r0, z1 - z0))
        self.revolve('static', 'panel', BEZEL, N, -1, lambda k, a: round(bcol[k]*(0.92 + 0.08*up(a))), lambda k: arc[k]*8)
        # duct: inward visible side; darker with depth, the lower half (faces up, toward the lamp) a bit lighter
        def dcol(k, a):
            d = (DUCT_Z[k] - DUCT_Z[0])/(Z_BACK - DUCT_Z[0])
            return round(150*(1 - 0.80*s15(d))*(0.80 - 0.20*up(a)))
        self.revolve('static', 'duct', [(R_DUCT, z) for z in DUCT_Z], N, -1, dcol,
                     lambda k: (DUCT_Z[k] - DUCT_Z[0])/(Z_BACK - DUCT_Z[0])*DUCT_T_TEXELS)
        # motor can + stator struts (deep inside: dark)
        mcol = [70, 64, 56, 34]
        self.revolve('static', 'panel', MOTOR, 16, +1, lambda k, a: round(mcol[k]*(0.85 + 0.15*up(a))), lambda k: MOTOR[k][1]*0.8, s_tiles=1)
        for ad in STRUT_ANG:
            a = math.radians(ad); d = (math.cos(a), math.sin(a)); t = (-d[1], d[0]); S = STRUT
            def p(r, o, z): return (self.cx + d[0]*r + t[0]*o, self.cy + d[1]*r + t[1]*o, z)
            r0, r1, h, z0, z1 = S['r0'], S['r1'], S['w']/2, S['z0'], S['z1']
            L = r1 - r0
            self.add('static', 'panel', [(*p(r0, -h, z0), 0, 0, 52), (*p(r1, -h, z0), L, 0, 46), (*p(r1, h, z0), L, 1.6, 46), (*p(r0, h, z0), 0, 1.6, 52)], (0, 0, -1))
            for o, sgn in ((-h, -1), (h, 1)):
                self.add('static', 'panel', [(*p(r0, o, z0), 0, 0, 44), (*p(r1, o, z0), L, 0, 40), (*p(r1, o, z1), L, 3, 34), (*p(r0, o, z1), 0, 3, 38)], (t[0]*sgn, t[1]*sgn, 0))
        # guard grille: round wires (ridge) over radial spokes, domed badge
        G = GRILLE
        for R in GRILLE_RINGS:
            w = G['wr']/2
            prof = [(R + w, G['zr_edge']), (R, G['zr']), (R - w, G['zr_edge'])]
            gc = [150, 190, 140]
            self.revolve('static', 'grille', prof, N, -1, lambda k, a: round(gc[k]*(0.9 + 0.1*up(a))), lambda k: k*0.5)
        for j in range(G['ns']):
            a = 2*math.pi*(j + 0.5)/G['ns']; d = (math.cos(a), math.sin(a)); t = (-d[1], d[0]); h = G['ws']/2
            def q(r, o, z): return (self.cx + d[0]*r + t[0]*o, self.cy + d[1]*r + t[1]*o, z)
            r0, r1 = G['r0'], G['r1']; L = r1 - r0
            for o in (-h, h):
                pts = [(*q(r0, 0, G['zs']), 0, 0.5, 180), (*q(r1, 0, G['zs']), L, 0.5, 180), (*q(r1, o, G['zs_edge']), L, 0, 135), (*q(r0, o, G['zs_edge']), 0, 0, 135)]
                self.add('static', 'grille', pts, (t[0]*o*0.35/h, t[1]*o*0.35/h, -1))
        badge = [(0.0, 265.6), (2.2, 265.8), (4.0, 266.4)]
        self.revolve('static', 'grille', badge, 16, +1, lambda k, a: [200, 175, 135][k], lambda k: k*0.5, s_tiles=1)
        # rotor: spinner + hub
        hcol = [205, 192, 172, 150, 105]
        self.revolve('rotor', 'panel', HUB, NH, +1, lambda k, a: round(hcol[k]*(0.9 + 0.1*up(a))), lambda k: HUB[k][1]*0.8, s_tiles=1)
        for b in range(NB):
            self.blade(2*math.pi*b/NB)
        return self

    def blade(self, phi):
        """Twisted cambered blade with thickness; leading edge at +angle
        (direction of rotation) and nearer the front (intake: air into the duct)."""
        NC = 3
        F = []; B = []                               # [section][chord] -> (x,y,z,s,t)
        for ks, (r, hw, beta, sw, th) in enumerate(BLADE):
            hwr = math.radians(hw); arcl = 2*hwr*r; axial = arcl*math.tan(math.radians(beta))
            cam = 0.07*arcl
            fr, br = [], []
            for j in range(NC):
                u = j/(NC - 1)
                a = phi + math.radians(sw) + hwr*(1 - 2*u)
                zmid = ZC_BLADE - axial/2 + axial*u - cam*math.sin(math.pi*u)
                tt = th*(0.35 + 0.65*math.sin(math.pi*u))/2
                x, y, _ = self.P(r, a, 0)
                s = r*(a - phi)                      # arc position, 1 texel/unit
                fr.append((x, y, zmid - tt, s, r)); br.append((x, y, zmid + tt, s, r))
            F.append(fr); B.append(br)
        ns = len(BLADE)
        def col_f(ks, j): return round(150 + 40*ks/(ns - 1) - 12*j/(NC - 1))
        def col_b(ks, j): return round(82 + 18*ks/(ns - 1))
        for ks in range(ns - 1):
            for j in range(NC - 1):
                for surf, sgn, colf in ((F, -1, col_f), (B, 1, col_b)):
                    q = [surf[ks][j], surf[ks + 1][j], surf[ks + 1][j + 1], surf[ks][j + 1]]
                    n = _normal([p[:3] for p in q[:3]])
                    if n[2]*sgn < 0: n = [-c for c in n]
                    cols = [colf(ks, j), colf(ks + 1, j), colf(ks + 1, j + 1), colf(ks, j + 1)]
                    self.add('rotor', 'panel', [(p[0], p[1], p[2], p[3], p[4], c) for p, c in zip(q, cols)], n)
        # tip cap (closes the thickness at the tip)
        ks = ns - 1
        for j in range(NC - 1):
            q = [F[ks][j], F[ks][j + 1], B[ks][j + 1], B[ks][j]]
            mx, my = sum(p[0] for p in q)/4 - self.cx, sum(p[1] for p in q)/4 - self.cy
            self.add('rotor', 'panel', [(p[0], p[1], p[2], p[3], p[4], 120) for p in q], (mx, my, 0))


def _normal(p):
    a, b, c = p; u = [b[i] - a[i] for i in range(3)]; v = [c[i] - a[i] for i in range(3)]
    return [u[1]*v[2] - u[2]*v[1], u[2]*v[0] - u[0]*v[2], u[0]*v[1] - u[1]*v[0]]


def _area(t):
    n = _normal([p[:3] for p in t]); return math.sqrt(sum(c*c for c in n))/2
