"""Cooling fan for the room-19 generator, after control_v13/fan13.py (room 93):
round bezel (collar, chamfer, rolled lip), a real round duct into the
cabinet body (baked darkening toward the back), 3 stator struts, motor can,
guard grille (round wires + radial spokes + centre badge) and a rotor with
spinner/hub and twisted, cambered blades with thickness.

Frame: origin = fan centre on the cabinet face plane, D = axis INTO the body.
Parts: '<name>_static' (bezel, duct, struts, motor, grille, back plate) and
'<name>_rotor' (hub + blades: the only moving part, rigid about the axis)."""
import math
import mesh as M

TEX_BEZEL, TEX_DUCT, TEX_GRILLE, TEX_ROTOR, TEX_MOTOR = 0x3f1, 0x4ff, 0x3f1, 0x3f1, 0x48a
# 0x3f1 = 1009 clean steel, 0x4ff = 1279 dark grey plate, 0x48a = 1162 rusty steel

class Fan:
    def __init__(self, name, O, D, U, R=24.0, depth=34.0, nb=6, n=20, phase=0.0, spin=+1):
        self.name, self.R, self.depth, self.nb, self.n, self.phase, self.spin = name, R, depth, nb, n, phase, spin
        self.fr = M.Frame(O, D, U)
        self.m = M.Mesh()

    def build(self):
        fr, R, n, m = self.fr, self.R, self.n, self.m
        st, ro = self.name + '_static', self.name + '_rotor'
        # bezel profile (r, a): a < 0 is in front of the cabinet face (a = 0); it
        # never sits in front of a = -0.5 (stays inside the stock envelope)
        Bz = [(R + 3.4, 1.2), (R + 3.4, -0.5), (R + 1.6, -0.5), (R + 0.1, 0.6)]
        bc = [150, 175, 200, 150]
        M.revolve(m, st, TEX_BEZEL, fr, Bz, n, -1, None, colfn=lambda k, g: bc[k], tiles=4)
        # duct: inside visible, darker with depth
        zs = [0.6, 8.0, 20.0, self.depth]
        dc = lambda k, g: round(150*(1 - 0.78*(zs[k]/self.depth)**1.2))
        M.revolve(m, st, TEX_DUCT, fr, [(R, z) for z in zs], n, -1, None, colfn=dc, tiles=4)
        # back plate (dark), facing out
        M.disc(m, st, TEX_DUCT, fr, R + 0.5, self.depth, n, -1, 26)
        # motor can + struts
        mot = [(0.0, self.depth*0.52), (R*0.27, self.depth*0.52), (R*0.30, self.depth*0.56), (R*0.30, self.depth)]
        mc = [80, 72, 62, 40]
        M.revolve(m, st, TEX_MOTOR, fr, mot, 10, -1 * -1, None, colfn=lambda k, g: mc[k], tiles=1)
        for k in range(3):
            g = 2*math.pi*(k/3) + math.pi/2
            a0, a1 = self.depth*0.56, self.depth*0.56 + 3.0
            r0, r1, hw = R*0.29, R + 0.2, 0.8
            rad, tan_ = fr.radial(g), fr.radial(g + math.pi/2)
            def p(r, o, a): return tuple(fr.O + fr.D*a + rad*r + tan_*o)
            M.quad(m, st, TEX_MOTOR, [p(r0, -hw, a0), p(r1, -hw, a0), p(r1, hw, a0), p(r0, hw, a0)], tuple(-fr.D), 58)
            for o, sg in ((-hw, -1), (hw, 1)):
                M.quad(m, st, TEX_MOTOR, [p(r0, o, a0), p(r1, o, a0), p(r1, o, a1), p(r0, o, a1)], tuple(tan_*sg), 46)
        # guard grille: round wires (ridge) at a = -0.2 .. 0.4, spokes, badge
        for Rr in (R*0.45, R*0.75, R + 1.2):
            w = 0.45
            M.revolve(m, st, TEX_GRILLE, fr, [(Rr + w, 0.25), (Rr, -0.2), (Rr - w, 0.25)], 14, -1, None, colfn=lambda k, g: [150, 205, 150][k], tiles=2)
        ns = 12
        for j in range(ns):
            g = 2*math.pi*(j + 0.5)/ns; rad, tan_ = fr.radial(g), fr.radial(g + math.pi/2)
            r0, r1, h = R*0.22, R + 1.2, 0.35
            def q(r, o, a): return tuple(fr.O + fr.D*a + rad*r + tan_*o)
            for o in (-h, h):
                M.quad(m, st, TEX_GRILLE, [q(r0, 0, 0.0), q(r1, 0, 0.0), q(r1, o, 0.35), q(r0, o, 0.35)],
                       tuple(tan_*(1 if o > 0 else -1)*0.4 - fr.D), [190, 190, 140, 140])
        M.revolve(m, st, TEX_GRILLE, fr, [(0.0, -0.1), (R*0.12, 0.0), (R*0.22, 0.35)], 12, +1 * -1 * -1, None, colfn=lambda k, g: [215, 185, 140][k], tiles=1)
        # rotor: spinner + hub (moving)
        az = self.depth*0.30
        hub = [(0.0, az - 5.0), (R*0.10, az - 4.6), (R*0.18, az - 3.4), (R*0.22, az - 1.2), (R*0.22, self.depth*0.50)]
        hc = [215, 200, 180, 160, 110]
        M.revolve(m, ro, TEX_ROTOR, fr, hub, 12, +1, None, colfn=lambda k, g: hc[k], tiles=1)
        for b in range(self.nb):
            self.blade(ro, 2*math.pi*b/self.nb + math.radians(self.phase), az)
        return self

    def blade(self, part, phi, az):
        fr, R, m = self.fr, self.R, self.m
        secs = [(R*0.22, 26.0, 46.0, 0.0, 0.9), (R*0.40, 22.0, 40.0, 1.5, 0.75), (R*0.62, 18.0, 32.0, 4.0, 0.6),
                (R*0.82, 15.0, 27.0, 7.0, 0.45), (R*0.95, 12.0, 24.0, 9.5, 0.35)]
        NC = 3; F = []; B = []
        for (r, hw, beta, sw, th) in secs:
            hwr = math.radians(hw); arcl = 2*hwr*r; axial = arcl*math.tan(math.radians(beta)); cam = 0.07*arcl
            fr_, br_ = [], []
            for j in range(NC):
                u = j/(NC - 1)
                a = phi + self.spin*(math.radians(sw) + hwr*(1 - 2*u))
                amid = az - axial/2 + axial*u - cam*math.sin(math.pi*u)
                tt = th*(0.35 + 0.65*math.sin(math.pi*u))/2
                p = fr.P(r, 0.0, a); s = r*(a - phi)*0.9
                fr_.append((p, amid - tt, s, r)); br_.append((p, amid + tt, s, r))
            F.append(fr_); B.append(br_)
        def pt(e): return tuple(M.np.array(e[0]) + fr.D*e[1])
        ns = len(secs)
        for k in range(ns - 1):
            for j in range(NC - 1):
                for surf, sgn, c0 in ((F, -1, 175), (B, 1, 95)):
                    q = [surf[k][j], surf[k+1][j], surf[k+1][j+1], surf[k][j+1]]
                    P = [pt(e) for e in q]
                    nrm = M.norm(M.tri_normal(P[:3]))
                    if M._dot(nrm, tuple(fr.D))*sgn < 0: nrm = tuple(-c for c in nrm)
                    col = [round(c0 + 30*kk/(ns - 1)) for kk in (k, k+1, k+1, k)]
                    m.poly(part, TEX_ROTOR, [M.V(P[i], q[i][2], q[i][3], col[i]) for i in range(4)], nrm)
        k = ns - 1
        for j in range(NC - 1):
            q = [F[k][j], F[k][j+1], B[k][j+1], B[k][j]]; P = [pt(e) for e in q]
            out = tuple(fr.radial(phi))
            m.poly(part, TEX_ROTOR, [M.V(P[i], q[i][2], q[i][3], 120) for i in range(4)], out)
        for side, kk in ((F, 0), (B, 0)):
            pass

    def rotor_radius(self): return self.R*0.95
