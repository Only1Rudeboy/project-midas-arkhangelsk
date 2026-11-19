"""Temporary in-game design options for shaft 1 (ledge plate -> Facility vent).
Called from arkgen.py when GE_ARK_SHAFTOPT=1/2/3. Not a final shaft."""
import math
import numpy as np

def build(S, opt, ctx):
    A, material, take, T, ring, CX, CZ, hx, hz = (ctx[k] for k in
        ('A', 'material', 'take', 'T', 'ring', 'CX', 'CZ', 'hx', 'hz'))
    M_VENT = ctx['M_VENT']
    M_STEEL = material('D', 59, 922)
    M_REC = material('D', 59, 452)
    M_DARK = material('D', 59, 229)
    M_STRIPE = material('R', 2, 291)
    M_LAMP = material('F', 12, 160)
    M_TILE = material('F', 13, 672)
    M_VENT2 = material('F', 13, 673)
    VENT_Y = A.TF((137, 272, -1154))[1]
    Y0, Y1 = VENT_Y, A.RECESS_Y          # bottom (vent floor) .. top (recess)
    # slight inset so we cover F13's well walls without z-fighting the stock faces
    inset = 0.55
    x0, x1 = A.S1X0 + inset, A.S1X1 - inset
    z0, z1 = A.S1Z0 + inset, A.S1Z1 - inset

    def is_well_wall(t):
        P = [T('F', v[:3]) for v in t['v']]
        n = np.cross(np.subtract(P[1], P[0]), np.subtract(P[2], P[0]))
        if abs(n[1]) >= max(abs(n[0]), abs(n[2])) * 0.8:
            return False
        cx = sum(p[0] for p in P) / 3.0
        cz = sum(p[2] for p in P) / 3.0
        return abs(cx) < 20 and -305 < cz < -265

    take('F', 13, is_well_wall, None, None)

    def paint_from(n0, rgb=None, lights=None):
        for t in S.mesh.t[n0:]:
            vs = []
            for v in t['v']:
                r, g, b = (rgb if rgb is not None else v[5:8])
                if lights:
                    att = 0.0
                    for L in lights:
                        d = math.dist(v[:3], L[:3])
                        rad = L[3]
                        if d < rad:
                            u = 1.0 - d / rad
                            att += u * u * L[4]
                    att = min(1.2, att)
                    r = min(255, r * (0.55 + 0.45 * min(1, att)) + att * 40)
                    g = min(255, g * (0.55 + 0.45 * min(1, att)) + att * 30)
                    b = min(255, b * (0.55 + 0.45 * min(1, att)) + att * 22)
                vs.append(list(v[:5]) + [int(r), int(g), int(b), 255])
            t['v'] = vs

    def walls(M, rgb=(160, 155, 150)):
        n0 = len(S.mesh.t)
        for s, x in ((1, x0), (-1, x1)):
            S.wall_x(x, z0, z1, Y0, Y1, M, s)
        for s, z in ((1, z0), (-1, z1)):
            S.wall_z(z, x0, x1, Y0, Y1, M, s)
        for r in ring(x0, x1, z0, z1, CX - hx, CX + hx, CZ - hz, CZ + hz):
            S.rect_y(*r, Y1, M, False)
        paint_from(n0, rgb)

    def hole_lip():
        """Steel rim in the plate plane, visible from below as the real hole edge."""
        n0 = len(S.mesh.t)
        lip, y = 1.15, A.PT
        # underside of the remaining plate around the hole (outer  S1, inner hole)
        for r in ring(A.S1X0 - 1.0, A.S1X1 + 1.0, A.S1Z0 - 1.0, A.S1Z1 + 1.0,
                      CX - hx, CX + hx, CZ - hz, CZ + hz):
            S.rect_y(*r, y - 0.15, M_STEEL, False)
        # inner vertical lip
        for s, x in ((1, CX - hx), (-1, CX + hx)):
            S.wall_x(x, CZ - hz, CZ + hz, y - 1.2, y, M_STEEL, s)
        for s, z in ((1, CZ - hz), (-1, CZ + hz)):
            S.wall_z(z, CX - hx, CX + hx, y - 1.2, y, M_STEEL, s)
        paint_from(n0, (200, 195, 185))

    def dam_sky():
        """Wide downward-facing sky cap above the ledge: Dam fog blue, not Facility clear."""
        n0 = len(S.mesh.t)
        y = A.PT + 160.0          # well above Bond's eye on the ledge
        S.rect_y(CX - 22, CX + 22, CZ - 20, CZ + 20, y, M_DARK, False)
        for t in S.mesh.t[n0:]:
            vs = []
            for v in t['v']:
                u = min(1.0, math.hypot(v[0] - CX, v[2] - CZ) / 22.0)
                r = int(20 + (1 - u) * 28)
                g = int(56 + (1 - u) * 36)
                b = int(110 + (1 - u) * 50)
                # pin UV to one texel so the Dam-sky colour is flat, not a rivet pattern
                vs.append([v[0], v[1], v[2], 0.5, 0.5, r, g, b, 255])
            t['v'] = vs

    def ladder(xw, face):
        """Stock-steel ladder with rails and rungs, clear of the drop centre."""
        n0 = len(S.mesh.t)
        # xw is the wall x; ladder stands 1.1 in front of it
        xs = xw + face * 1.15
        rail_off = 3.2
        zr0, zr1 = CZ - rail_off, CZ + rail_off
        # rails
        for zr in (zr0, zr1):
            S.wall_z(zr - 0.18, xs - 0.22, xs + 0.22, Y0 + 4, Y1 - 4, M_STEEL, 1)
            S.wall_z(zr + 0.18, xs - 0.22, xs + 0.22, Y0 + 4, Y1 - 4, M_STEEL, -1)
            S.wall_x(xs - 0.22, zr - 0.18, zr + 0.18, Y0 + 4, Y1 - 4, M_STEEL, -face)
            S.wall_x(xs + 0.22, zr - 0.18, zr + 0.18, Y0 + 4, Y1 - 4, M_STEEL, face)
        # rungs every ~18 auth
        y = Y0 + 8
        while y < Y1 - 8:
            S.rect_y(xs - 0.35, xs + 0.35, zr0, zr1, y, M_STEEL, True)
            S.rect_y(xs - 0.35, xs + 0.35, zr0, zr1, y - 0.45, M_STEEL, False)
            y += 18.0
        paint_from(n0, (180, 175, 165))

    def rungs_in_wall(xw, face):
        """Climbing irons recessed on one wall."""
        n0 = len(S.mesh.t)
        xs = xw + face * 0.7
        y = Y0 + 10
        while y < Y1 - 8:
            S.rect_y(xs - 0.4, xs + 0.15 * face, CZ - 2.6, CZ + 2.6, y, M_STEEL, True)
            S.rect_y(xs - 0.4, xs + 0.15 * face, CZ - 2.6, CZ + 2.6, y - 0.4, M_STEEL, False)
            y += 16.0
        paint_from(n0, (175, 170, 160))

    def pipes(xc, zc):
        """Two vertical pipes with flange disks, in a corner (clear of the drop)."""
        n0 = len(S.mesh.t)
        for i, (px, pz, rad) in enumerate(((xc, zc, 1.15), (xc + 2.6, zc - 0.4, 0.8))):
            # octagonal shaft
            for k in range(8):
                a0, a1 = k * math.pi / 4, (k + 1) * math.pi / 4
                p0 = (px + rad * math.cos(a0), Y0 + 2, pz + rad * math.sin(a0))
                p1 = (px + rad * math.cos(a1), Y0 + 2, pz + rad * math.sin(a1))
                p2 = (px + rad * math.cos(a1), Y1 - 2, pz + rad * math.sin(a1))
                p3 = (px + rad * math.cos(a0), Y1 - 2, pz + rad * math.sin(a0))
                S.quad([p0, p1, p2, p3], M_STEEL, (math.cos((a0+a1)/2), 0, math.sin((a0+a1)/2)))
            # flanges
            for yf in (Y0 + 25, (Y0 + Y1) * 0.5, Y1 - 25):
                fr = rad + 0.45
                S.rect_y(px - fr, px + fr, pz - fr, pz + fr, yf, M_STEEL, True)
                S.rect_y(px - fr, px + fr, pz - fr, pz + fr, yf - 0.7, M_STEEL, False)
        paint_from(n0, (140, 138, 132))

    def grating_ring(y):
        """Walkway ring of tiled grating, opening in the middle for the drop."""
        n0 = len(S.mesh.t)
        hole = 6.0
        for r in ring(x0 + 0.2, x1 - 0.2, z0 + 0.2, z1 - 0.2, CX - hole, CX + hole, CZ - hole, CZ + hole):
            S.rect_y(*r, y, M_TILE, True)
            S.rect_y(*r, y - 0.6, M_TILE, False)
        paint_from(n0, (150, 150, 145))

    def stripe_band(y, h=8.0):
        n0 = len(S.mesh.t)
        for s, x in ((1, x0 + 0.04), (-1, x1 - 0.04)):
            S.wall_x(x, z0, z1, y, y + h, M_STRIPE, s)
        for s, z in ((1, z0 + 0.04), (-1, z1 - 0.04)):
            S.wall_z(z, x0, x1, y, y + h, M_STRIPE, s)
        paint_from(n0, (220, 200, 80))

    def lamp(px, py, pz):
        n0 = len(S.mesh.t)
        w, d, h = 3.2, 2.2, 1.4
        S.wall_x(px - w, pz - d, pz + d, py - h, py, M_STEEL, 1)
        S.wall_x(px + w, pz - d, pz + d, py - h, py, M_STEEL, -1)
        S.wall_z(pz - d, px - w, px + w, py - h, py, M_STEEL, 1)
        S.wall_z(pz + d, px - w, px + w, py - h, py, M_STEEL, -1)
        paint_from(n0, (90, 85, 80))
        n0 = len(S.mesh.t)
        S.rect_y(px - w + 0.15, px + w - 0.15, pz - d + 0.15, pz + d - 0.15, py - h, M_LAMP, False)
        for t in S.mesh.t[n0:]:
            t['v'] = [list(v[:5]) + [255, 240, 220, 255] for v in t['v']]
        return (px, py - h, pz, 55.0, 1.0)   # light sample

    hole_lip()
    lights = []
    # one lamp on the -Z wall, upper third; one mid
    lights.append(lamp(CX, Y1 - 30, z0 + 2.8))
    lights.append(lamp(CX, (Y0 + Y1) * 0.5 + 10, z0 + 2.8))

    if opt == 1:
        # Leiter und Nietbleche: steel-rivet look (recess + plate textures), full ladder
        walls(M_REC, rgb=(150, 145, 138))
        # panel seams: thin steel strips every ~40 units of height
        n0 = len(S.mesh.t)
        y = Y0 + 20
        while y < Y1 - 5:
            for s, x in ((1, x0 + 0.03), (-1, x1 - 0.03)):
                S.wall_x(x, z0, z1, y, y + 1.1, M_STEEL, s)
            for s, z in ((1, z0 + 0.03), (-1, z1 - 0.03)):
                S.wall_z(z, x0, x1, y, y + 1.1, M_STEEL, s)
            y += 40.0
        paint_from(n0, (170, 165, 155))
        ladder(x1, -1)
    elif opt == 2:
        # Rohre und Gitterrost: tiled vent panels, pipes in a corner, mid grating
        walls(M_VENT, rgb=(145, 155, 160))
        pipes(x0 + 3.2, z1 - 3.2)
        grating_ring((Y0 + Y1) * 0.5)
        ladder(x1, -1)
    else:
        # Industrie-Schacht: dark metal, hazard stripes at the top, climbing irons, grating patches
        walls(M_DARK, rgb=(100, 98, 95))
        stripe_band(Y1 - 14, 10.0)
        stripe_band(Y0 + 6, 8.0)
        rungs_in_wall(x1, -1)
        # a few grating patches on the -X wall
        n0 = len(S.mesh.t)
        y = Y0 + 30
        while y < Y1 - 30:
            S.wall_x(x0 + 0.08, CZ - 4, CZ + 4, y, y + 18, M_TILE, 1)
            y += 50.0
        paint_from(n0, (140, 140, 135))

    # bake a little lamp falloff onto ALL shaft verts so walls aren't flat
    paint_from(0, None, lights)
    dam_sky()   # after the lamp bake, so the Dam sky stays blue
    print('shaft option %d: %d tris, y %.1f .. %.1f' % (opt, len(S.mesh.t), Y0, Y1))
