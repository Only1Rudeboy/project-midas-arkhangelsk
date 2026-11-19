import math
import numpy as np
from mesh import Mesh, shade, poly, box, tube, disc

OLIVE = (92, 100, 64); BELLY = (146, 152, 146); DARK = (34, 36, 36); FRAME = (48, 52, 46)
INNER = (98, 104, 94); FLOOR = (58, 60, 58); RED = (150, 34, 28); WHITE = (214, 214, 206)
GLASS = (110, 140, 160)

# cross-section stations: z, half width, bottom, top, corner radius
STATIONS = [
    (5.72, 0.22, 1.06, 1.40, 0.10),
    (5.50, 0.62, 0.76, 1.86, 0.30),
    (5.08, 0.96, 0.62, 2.28, 0.40),
    (4.50, 1.16, 0.56, 2.60, 0.38),
    (3.90, 1.23, 0.55, 2.80, 0.30),
    (3.40, 1.25, 0.55, 2.90, 0.25),
    (2.40, 1.25, 0.55, 2.90, 0.25),
    (0.60, 1.25, 0.55, 2.90, 0.25),
    (-0.90, 1.25, 0.55, 2.90, 0.25),
    (-1.80, 1.06, 0.86, 2.86, 0.32),
    (-2.80, 0.70, 1.36, 2.70, 0.30),
    (-3.60, 0.42, 1.82, 2.54, 0.18),
    (-6.40, 0.30, 2.06, 2.56, 0.13),
    (-7.90, 0.25, 2.18, 2.62, 0.11),
    (-8.30, 0.24, 2.21, 2.63, 0.10),
    (-9.15, 0.16, 2.33, 2.62, 0.07),
]
SIDE_F = [0.0, 0.30, 0.62, 1.0]
NARC = 3
DOOR_Z0, DOOR_Z1 = 0.60, 2.40
FLOOR_Y = 0.80
INSET = 0.045


def profile(w, yb, yt, r):
    """rounded rectangle, fixed topology; returns list of (x, y, role)"""
    side = []
    side.append((w - r, yb, 'bot'))
    for k in range(1, NARC + 1):
        a = -math.pi / 2 + (math.pi / 2) * k / (NARC + 1)
        side.append((w - r + r * math.cos(a), yb + r + r * math.sin(a), 'arcb'))
    y0, y1 = yb + r, yt - r
    for i, f in enumerate(SIDE_F):
        side.append((w, y0 + (y1 - y0) * f, 'side%d' % i))
    for k in range(1, NARC + 1):
        a = (math.pi / 2) * k / (NARC + 1)
        side.append((w - r + r * math.cos(a), yt - r + r * math.sin(a), 'arct'))
    side.append((w - r, yt, 'top'))
    pts = [(0.0, yb, 'botc')] + side + [(0.0, yt, 'topc')] + [(-x, y, role) for (x, y, role) in reversed(side)]
    return pts   # closed loop: botc, +x side up, topc, -x side down


NP = len(profile(1, 0, 1, 0.2))
IDX = {}
_p = profile(1, 0, 1, 0.2)
for j, (x, y, role) in enumerate(_p):
    IDX.setdefault((role, x > 0), []).append(j)
J_SIDE0_P = IDX[('side0', True)][0]; J_SIDE3_P = IDX[('side3', True)][0]
J_SIDE1_P = IDX[('side1', True)][0]; J_SIDE1_N = IDX[('side1', False)][0]
J_SIDE0_N = IDX[('side0', False)][0]; J_SIDE3_N = IDX[('side3', False)][0]
J_TOPC = IDX[('topc', False)][0]


def livery(x, y, z):
    if z < -7.85 and z > -8.35:
        return RED
    if y < 0.92 and z > -2.5:
        return BELLY
    return OLIVE


def hole(si, j):
    """is the outer quad between station si..si+1 and profile j..j+1 an opening? -> None / 'door' / 'glass'"""
    z0, z1 = STATIONS[si + 1][0], STATIONS[si][0]   # z1 > z0
    jj = j
    # door: +x side between side0 and side3, cabin door span
    if abs(z0 - DOOR_Z0) < 1e-6 and abs(z1 - DOOR_Z1) < 1e-6 and J_SIDE0_P <= jj < J_SIDE3_P:
        return 'door'
    # windscreen: front stations 3.90..5.50, from side1 up over the shoulder, both sides, roof centre kept
    if z0 >= 3.89 and z1 <= 5.51:
        topc = J_TOPC
        if J_SIDE1_P <= jj < topc - 2 or topc + 2 <= jj < J_SIDE1_N:
            return 'glass'
        if z1 >= 5.49 and (J_SIDE0_P <= jj < J_SIDE1_P or J_SIDE1_N <= jj < J_SIDE0_N):
            return 'glass'   # chin windows
    # cockpit side windows (pilot doors) 3.40..3.90
    if abs(z0 - 3.40) < 1e-6 and abs(z1 - 3.90) < 1e-6:
        if J_SIDE1_P <= jj < J_SIDE3_P or J_SIDE3_N <= jj < J_SIDE1_N:
            return 'glass'
    return None


def build():
    m = Mesh()
    meta = {}
    S = len(STATIONS)
    P = np.zeros((S, NP, 3))
    for i, (z, w, yb, yt, r) in enumerate(STATIONS):
        for j, (x, y, role) in enumerate(profile(w, yb, yt, r)):
            P[i, j] = (x, y, z)
    # smooth normals
    N = np.zeros_like(P)
    for i in range(S):
        for j in range(NP):
            a = P[i, (j + 1) % NP] - P[i, (j - 1) % NP]
            b = P[max(0, i - 1), j] - P[min(S - 1, i + 1), j]   # forward direction
            n = np.cross(b, a)
            c = np.array([0, (STATIONS[i][2] + STATIONS[i][3]) / 2, P[i, j, 2]])
            if np.dot(n, P[i, j] - c) < 0: n = -n
            N[i, j] = n / (np.linalg.norm(n) + 1e-9)
    outer = [[m.add_v(P[i, j], shade(livery(*P[i, j]), N[i, j], y=P[i, j, 1])) for j in range(NP)] for i in range(S)]
    glass_quads = []
    for i in range(S - 1):
        for j in range(NP):
            j2 = (j + 1) % NP
            h = hole(i, j)
            if h == 'glass':
                glass_quads.append((i, j)); continue
            if h == 'door':
                continue
            a, b, c, d = outer[i][j], outer[i][j2], outer[i + 1][j2], outer[i + 1][j]
            m.tri(a, b, c); m.tri(a, c, d)
    # nose & tail caps
    for (i, tipz) in ((0, 5.80), (S - 1, -9.20)):
        z, w, yb, yt, r = STATIONS[i]
        cen = np.array([0, (yb + yt) / 2, tipz])
        ci = m.add_v(cen, shade(OLIVE if i else OLIVE, (0, 0.3, 1 if i == 0 else -1)))
        for j in range(NP):
            m.tri(ci, outer[i][j], outer[i][(j + 1) % NP])
    # glass panes (outer surface), translucent
    for (i, j) in glass_quads:
        j2 = (j + 1) % NP
        pts = [P[i, j], P[i, j2], P[i + 1, j2], P[i + 1, j]]
        ids = [m.add_v(p, list(shade(GLASS, N[i, j], y=2.0))[:3] + [72]) for p in pts]
        m.tri(ids[0], ids[1], ids[2], 'xlu'); m.tri(ids[0], ids[2], ids[3], 'xlu')
    # inner shell for the cabin + cockpit stations (z -0.9 .. 5.08)
    ins = [i for i, s in enumerate(STATIONS) if -0.91 <= s[0] <= 5.09]
    inner = {}
    for i in ins:
        inner[i] = []
        for j in range(NP):
            q = P[i, j] - N[i, j] * INSET
            inner[i].append(m.add_v(q, shade(INNER, -N[i, j], inside=True)))
    for i in ins[:-1]:
        for j in range(NP):
            j2 = (j + 1) % NP
            h = hole(i, j)
            if h is None:
                a, b, c, d = inner[i][j], inner[i][j2], inner[i + 1][j2], inner[i + 1][j]
                m.tri(a, c, b); m.tri(a, d, c)
            else:
                # jambs around the opening: connect outer edge to inner edge where the neighbour quad is solid
                for (ia, ja, ib, jb, nb) in ((i, j, i, j2, (i - 1, j)), (i + 1, j, i + 1, j2, (i + 1, j)),
                                             (i, j, i + 1, j, (i, j - 1)), (i, j2, i + 1, j2, (i, j + 1))):
                    ni, nj = nb
                    solid = (0 <= ni < S - 1) and hole(ni, nj % NP) is None
                    if ni < 0 or ni >= S - 1: solid = True
                    if not solid: continue
                    pts = [P[ia, ja], P[ib, jb], P[ib, jb] - N[ib, jb] * INSET, P[ia, ja] - N[ia, ja] * INSET]
                    poly(m, pts, FRAME, normal=np.cross(pts[1] - pts[0], pts[3] - pts[0]))
    # the inner shell's front edge at station 5.08 meets the outer shell: close the gap with a ring
    iF = ins[0]
    for j in range(NP):
        j2 = (j + 1) % NP
        if hole(iF - 1, j) is None:
            m.tri(outer[iF][j], inner[iF][j], inner[iF][j2]); m.tri(outer[iF][j], inner[iF][j2], outer[iF][j2])

    def inner_halfwidth(z, y):
        """inner shell half width at station z (exact station) and height y"""
        i = [k for k, s in enumerate(STATIONS) if abs(s[0] - z) < 1e-6][0]
        best = 0
        for j in range(NP):
            a = P[i, j] - N[i, j] * INSET; b = P[i, (j + 1) % NP] - N[i, (j + 1) % NP] * INSET
            if (a[1] - y) * (b[1] - y) <= 0 and a[1] != b[1]:
                t = (y - a[1]) / (b[1] - a[1]); best = max(best, abs(a[0] + (b[0] - a[0]) * t))
        return best

    def inner_poly(z):
        i = [k for k, s in enumerate(STATIONS) if abs(s[0] - z) < 1e-6][0]
        return [P[i, j] - N[i, j] * INSET for j in range(NP)]

    def clip(pts, f):
        """Sutherland-Hodgman against half plane f(p) >= 0"""
        out = []
        for k in range(len(pts)):
            a, b = pts[k], pts[(k + 1) % len(pts)]
            fa, fb = f(a), f(b)
            if fa >= 0: out.append(a)
            if (fa >= 0) != (fb >= 0):
                t = fa / (fa - fb); out.append(a + (b - a) * t)
        return out

    # floors: cabin + cockpit, one strip per station span
    fz = [s[0] for s in STATIONS if -0.91 <= s[0] <= 4.51]
    for k in range(len(fz) - 1):
        za, zb = fz[k + 1], fz[k]
        wa, wb = inner_halfwidth(za, FLOOR_Y), inner_halfwidth(zb, FLOOR_Y)
        poly(m, [(-wa, FLOOR_Y, za), (wa, FLOOR_Y, za), (wb, FLOOR_Y, zb), (-wb, FLOOR_Y, zb)], FLOOR, inside=True, normal=(0, 1, 0))
    # floor ribs (lighter strips) in the cabin
    for zr in np.arange(-0.6, 3.3, 0.45):
        poly(m, [(-1.15, FLOOR_Y + 0.004, zr), (1.15, FLOOR_Y + 0.004, zr), (1.15, FLOOR_Y + 0.004, zr + 0.05), (-1.15, FLOOR_Y + 0.004, zr + 0.05)],
             (88, 90, 86), inside=True, normal=(0, 1, 0))
    # bulkheads
    above = lambda p: p[1] - FLOOR_Y
    rear = clip(inner_poly(-0.90), above)
    poly(m, rear, (84, 90, 80), inside=True, normal=(0, 0, 1))
    front = clip(inner_poly(3.40), above)
    for f in (lambda p: -0.42 - p[0], lambda p: p[0] - 0.42):
        poly(m, clip(front, f), (84, 90, 80), inside=True, normal=(0, 0, -1))
    poly(m, clip(clip(clip(front, lambda p: p[0] + 0.42), lambda p: 0.42 - p[0]), lambda p: p[1] - 2.42), (84, 90, 80), inside=True, normal=(0, 0, -1))
    # cockpit side of the bulkhead (seen through the windscreen): same pieces, darker, a hair forward
    for f in (lambda p: -0.42 - p[0], lambda p: p[0] - 0.42):
        poly(m, [q + np.array([0, 0, 0.01]) for q in clip(front, f)], (60, 64, 58), inside=True, normal=(0, 0, 1))
    # benches along the -x wall and a short one behind the door
    def bench(x0, x1, z0, z1):
        box(m, x0, x1, FLOOR_Y, FLOOR_Y + 0.42, z0, z1, (70, 74, 70), inside=True, faces='xXYzZ')
        box(m, x0 + 0.04, x1 - 0.04, FLOOR_Y + 0.42, FLOOR_Y + 0.50, z0 + 0.03, z1 - 0.03, (140, 62, 40), inside=True, faces='xXYzZ')
    bench(-1.19, -0.74, -0.70, 3.20)
    bench(0.74, 1.19, -0.70, 0.45)
    # backrest webbing on the -x wall
    for zc in np.arange(-0.5, 3.1, 0.62):
        box(m, -1.19, -1.15, FLOOR_Y + 0.62, FLOOR_Y + 1.25, zc, zc + 0.50, (128, 58, 38), inside=True, faces='XyYzZ')
    # roof light strip + grab rail
    poly(m, [(-0.12, 2.80, -0.6), (0.12, 2.80, -0.6), (0.12, 2.80, 3.1), (-0.12, 2.80, 3.1)], (238, 232, 196), inside=True, normal=(0, 1, 0))
    tube(m, (0.55, 2.62, -0.7), (0.55, 2.62, 3.2), 0.025, (150, 150, 140), seg=6, caps=False)
    # cockpit: seats, dashboard, console
    def seat(xc, zc):
        box(m, xc - 0.26, xc + 0.26, FLOOR_Y, FLOOR_Y + 0.38, zc - 0.25, zc + 0.25, (50, 52, 50), inside=True, faces='xXYzZ')
        box(m, xc - 0.27, xc + 0.27, FLOOR_Y + 0.38, FLOOR_Y + 0.45, zc - 0.27, zc + 0.27, (64, 60, 52), inside=True)
        box(m, xc - 0.27, xc + 0.27, FLOOR_Y + 0.40, FLOOR_Y + 1.30, zc - 0.40, zc - 0.29, (64, 60, 52), inside=True)
    meta['seat_pilot'] = (0.55, FLOOR_Y, 4.05)
    seat(0.55, 4.05); seat(-0.55, 4.05)
    box(m, -0.95, 0.95, FLOOR_Y + 0.55, FLOOR_Y + 0.80, 4.90, 5.05, (40, 42, 42), inside=True)   # dash
    poly(m, [(-0.95, FLOOR_Y + 0.80, 4.90), (0.95, FLOOR_Y + 0.80, 4.90), (0.95, FLOOR_Y + 0.95, 5.05), (-0.95, FLOOR_Y + 0.95, 5.05)], (30, 32, 32), inside=True)
    for xi in np.arange(-0.8, 0.85, 0.18):
        col = (60, 170, 90) if int(round(xi * 10)) % 3 else (200, 150, 60)
        poly(m, [(xi, FLOOR_Y + 0.62, 4.897), (xi + 0.08, FLOOR_Y + 0.62, 4.897), (xi + 0.08, FLOOR_Y + 0.72, 4.897), (xi, FLOOR_Y + 0.72, 4.897)], col, inside=True, normal=(0, 0, -1))
    box(m, -0.12, 0.12, FLOOR_Y, FLOOR_Y + 0.55, 4.0, 4.9, (44, 46, 46), inside=True)   # console
    # v4.3.2: the pilot's controls, where Natalya's hands are (anim_heli/gen_pilot.py -> pilot_grips.json: metres
    # from the seat pad, y over the floor, x + door side, z + nose)
    import json, os
    gp = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'anim_heli', 'pilot_grips.json')))
    sx, sz = meta['seat_pilot'][0], meta['seat_pilot'][2]
    cg = np.array([sx + gp['cyc'][0], FLOOR_Y + gp['cyc'][1], sz + gp['cyc'][2]])
    tube(m, (cg[0], FLOOR_Y, cg[2] + 0.06), cg - np.array([0, 0.05, 0]), 0.016, (52, 54, 54), seg=6)          # cyclic stick
    tube(m, cg - np.array([0, 0.06, 0]), cg + np.array([0, 0.05, 0]), 0.026, (24, 24, 24), seg=6)             # its grip
    box(m, cg[0] - 0.07, cg[0] + 0.07, FLOOR_Y, FLOOR_Y + 0.03, cg[2] - 0.03, cg[2] + 0.15, (40, 40, 40), inside=True, faces='xXYzZ')   # boot
    lg = np.array([sx + gp['coll'][0], FLOOR_Y + gp['coll'][1], sz + gp['coll'][2]])
    piv = np.array([lg[0], FLOOR_Y + 0.26, sz - 0.30])
    tube(m, piv, lg - (lg - piv) / np.linalg.norm(lg - piv) * 0.05, 0.018, (52, 54, 54), seg=6)                  # collective lever
    tube(m, lg - (lg - piv) / np.linalg.norm(lg - piv) * 0.07, lg + (lg - piv) / np.linalg.norm(lg - piv) * 0.06, 0.027, (24, 24, 24), seg=6)
    box(m, piv[0] - 0.04, piv[0] + 0.04, FLOOR_Y, piv[1] + 0.02, piv[2] - 0.05, piv[2] + 0.05, (44, 46, 46), inside=True)   # its pivot box
    # v4.3.2: a low partition in the walkway behind the seats: the cabin's red bench webbing showed through it right
    # behind Natalya's chest (Rudi: "braunes kastenförmiges Objekt auf ihrem Schoß")
    for zz, col, nz in ((3.395, (84, 90, 80), -1), (3.405, (60, 64, 58), 1)):
        poly(m, [(-0.42, FLOOR_Y, zz), (0.42, FLOOR_Y, zz), (0.42, FLOOR_Y + 1.40, zz), (-0.42, FLOOR_Y + 1.40, zz)], col, inside=True, normal=(0, 0, nz))
    meta['grip_cyc'] = tuple(float(v) for v in cg); meta['grip_coll'] = tuple(float(v) for v in lg)
    meta['floor_y'] = FLOOR_Y
    return m, meta, P, N


def exterior(m, meta):
    # engine cowling (lofted rounded box) on the roof
    cow = [(3.0, 0.40, 2.88, 3.12, 0.18), (2.70, 0.72, 2.88, 3.42, 0.24), (-0.20, 0.76, 2.88, 3.46, 0.26), (-0.90, 0.60, 2.88, 3.30, 0.22), (-1.40, 0.36, 2.84, 3.00, 0.12)]
    R = []
    for (z, w, yb, yt, r) in cow:
        R.append([np.array([x, y, z]) for (x, y, role) in profile(w, yb, yt, r)])
    for i in range(len(R) - 1):
        for j in range(NP):
            j2 = (j + 1) % NP
            if R[i][j][1] < 2.9 and R[i][j2][1] < 2.9: continue
            pts = [R[i][j], R[i][j2], R[i + 1][j2], R[i + 1][j]]
            n = np.cross(pts[1] - pts[0], pts[3] - pts[0])
            c = np.array([0, 3.1, pts[0][2]])
            if np.dot(n, pts[0] - c) < 0: n = -n
            poly(m, pts, OLIVE, normal=n)
    for (i, d) in ((0, 1), (len(R) - 1, -1)):
        pts = [p for p in R[i] if p[1] >= 2.87]
        poly(m, pts, OLIVE, normal=(0, 0, d))
    # intakes (dark ovals) and exhausts
    for sx in (1, -1):
        poly(m, [(sx * 0.18, 3.00, 3.005), (sx * 0.38, 3.00, 3.005), (sx * 0.38, 3.10, 3.005), (sx * 0.18, 3.10, 3.005)], DARK, normal=(0, 0, 1))
        tube(m, (sx * 0.50, 3.15, -0.70), (sx * 0.86, 3.10, -1.30), 0.13, (54, 50, 46), seg=8)
        poly(m, [(sx * 0.62, 3.00, 2.0), (sx * 0.765, 3.10, 2.0), (sx * 0.765, 3.10, 0.6), (sx * 0.62, 3.00, 0.6)], (64, 70, 46), normal=(sx, 0.3, 0))
    # mast
    hub = (0.0, 3.92, 1.10)
    meta['hub'] = hub
    tube(m, (0, 3.40, 1.10), (0, 3.80, 1.10), 0.11, (60, 62, 60), seg=8)
    tube(m, (0, 3.80, 1.10), (0, 3.86, 1.10), 0.22, (52, 54, 52), seg=10)
    # skids
    for sx in (1, -1):
        x = sx * 1.32
        tube(m, (x, 0.07, -1.30), (x, 0.07, 3.70), 0.055, (70, 72, 70), seg=8)
        tube(m, (x, 0.07, 3.70), (x, 0.24, 4.15), 0.055, (70, 72, 70), seg=8)
        for z in (0.0, 2.95):
            tube(m, (sx * 0.95, 0.62, z), (sx * 1.20, 0.30, z), 0.05, (70, 72, 70), seg=8, caps=False)
            tube(m, (sx * 1.20, 0.30, z), (x, 0.07, z), 0.05, (70, 72, 70), seg=8, caps=False)
        # steps
        box(m, sx * 1.10, sx * 1.10 + sx * 0.0001 + 0.0, 0.0, 0.0, 0, 0, OLIVE, faces='')
    tube(m, (-0.95, 0.62, 0.0), (0.95, 0.62, 0.0), 0.05, (70, 72, 70), seg=8, caps=False)
    tube(m, (-0.95, 0.62, 2.95), (0.95, 0.62, 2.95), 0.05, (70, 72, 70), seg=8, caps=False)
    # door step (on the door side) under the sill
    box(m, 1.25, 1.50, 0.44, 0.48, 0.9, 2.1, (64, 66, 64))
    # fin + stabilisers
    fin = [(-8.45, 2.50), (-9.15, 2.50), (-9.55, 4.05), (-9.10, 4.10), (-8.60, 2.95)]
    for sx in (0.05, -0.05):
        poly(m, [(sx, y, z) for (z, y) in (fin if sx > 0 else fin[::-1])], OLIVE, normal=(np.sign(sx), 0, 0))
    for k in range(len(fin)):
        a, b = fin[k], fin[(k + 1) % len(fin)]
        poly(m, [(0.05, a[1], a[0]), (0.05, b[1], b[0]), (-0.05, b[1], b[0]), (-0.05, a[1], a[0])], OLIVE,
             normal=(0, b[0] - a[0], -(b[1] - a[1])) if True else None)
    poly(m, [(0.051, 3.55, -9.22), (0.051, 3.55, -9.55), (0.051, 4.05, -9.55), (0.051, 4.10, -9.10)], RED, normal=(1, 0, 0))
    for sx in (1, -1):
        st = [(sx * 0.20, 2.38, -6.90), (sx * 1.35, 2.38, -7.20), (sx * 1.35, 2.38, -7.62), (sx * 0.20, 2.38, -7.70)]
        poly(m, st if sx > 0 else st[::-1], OLIVE, normal=(0, 1, 0))
        poly(m, [(p[0], p[1] - 0.05, p[2]) for p in (st[::-1] if sx > 0 else st)], OLIVE, normal=(0, -1, 0))
        box(m, sx * 1.33 - 0.02, sx * 1.33 + 0.02, 2.25, 2.55, -7.62, -7.20, OLIVE)
    meta['tail_hub'] = (0.20, 3.40, -9.05)
    tube(m, (0.04, 3.40, -9.05), (0.22, 3.40, -9.05), 0.07, (50, 50, 50), seg=8)
    # tail skid
    tube(m, (0, 2.30, -8.5), (0, 1.75, -9.1), 0.03, (70, 72, 70), seg=6)
    # decals: round cabin windows on the -x side, the "07" on the cabin rear, red stripe
    def window(x, y, z, r, sx):
        pts = [(x, y + r * math.sin(2 * math.pi * k / 10), z + r * math.cos(2 * math.pi * k / 10)) for k in range(10)]
        poly(m, pts if sx < 0 else pts[::-1], (40, 52, 62), normal=(sx, 0, 0))
        pts2 = [(x, y + r * 1.18 * math.sin(2 * math.pi * k / 10), z + r * 1.18 * math.cos(2 * math.pi * k / 10)) for k in range(10)]
    for z in (-0.35, 0.65, 1.65, 2.65):
        window(-1.262, 1.95, z, 0.24, -1)
    window(1.262, 1.95, -0.35, 0.24, 1)
    font = {'0': ["111", "101", "101", "101", "111"], '7': ["111", "001", "010", "010", "010"], 'S': ["111", "100", "111", "001", "111"], 'B': ["110", "101", "110", "101", "110"]}
    def text(s, x, y, z, px, sx, col):
        cz = z
        for ch in s:
            g = font[ch]
            for row in range(5):
                for colk in range(3):
                    if g[row][colk] == '1':
                        zz = cz - sx * colk * px if sx > 0 else cz + colk * px
                        zz = cz - colk * px * (1 if sx > 0 else -1)
                        yy = y - row * px
                        pts = [(x, yy, zz), (x, yy - px, zz), (x, yy - px, zz - px * (1 if sx > 0 else -1)), (x, yy, zz - px * (1 if sx > 0 else -1))]
                        poly(m, pts if sx > 0 else pts[::-1], col, normal=(sx, 0, 0))
            cz -= 4 * px * (1 if sx > 0 else -1)
    text("07", 0.432, 2.45, -3.75, 0.075, 1, WHITE)
    text("07", -0.432, 2.45, -4.65, 0.075, -1, WHITE)
    # red star-ish roundel on the cabin (a simple red disc with a white ring) both sides at z -0.45? -> keep it restrained: cheat line
    for sx in (1, -1):
        x = sx * 1.2515
        a, b = (0.6, -0.90) if sx > 0 else (5.0, -0.90)
        pts = [(x, 1.12, a), (x, 1.20, a), (x, 1.20, b), (x, 1.12, b)]
        poly(m, pts if sx > 0 else pts[::-1], (60, 64, 44), normal=(sx, 0, 0))
        if sx > 0:
            poly(m, [(x, 1.12, 3.4), (x, 1.20, 3.4), (x, 1.20, 2.40), (x, 1.12, 2.40)], (60, 64, 44), normal=(sx, 0, 0))
    # lights
    box(m, 1.23, 1.26, 2.55, 2.62, 4.1, 4.2, (40, 200, 60))
    box(m, -1.26, -1.23, 2.55, 2.62, 4.1, 4.2, (220, 40, 30))
    return m


def door(meta):
    """sliding cabin door (own mesh, translated aft when open)"""
    m = Mesh()
    x0, x1 = 1.255, 1.30
    z0, z1, y0, y1 = DOOR_Z0 - 0.04, DOOR_Z1 + 0.04, 0.76, 2.70
    box(m, x0, x1, y0, y1, z0, z1, OLIVE, faces='XyYzZ')
    box(m, x0 - 0.002, x0, y0, y1, z0, z1, INNER, inside=True, faces='x')
    pts = [(x1 + 0.002, 1.95 + 0.26 * math.sin(2 * math.pi * k / 10), 1.5 + 0.26 * math.cos(2 * math.pi * k / 10)) for k in range(10)]
    poly(m, pts[::-1], (40, 52, 62), normal=(1, 0, 0))
    box(m, x1, x1 + 0.03, 1.45, 1.52, 2.05, 2.25, (40, 40, 40))
    # belly-colour lower strip so it matches the fuselage two-tone
    poly(m, [(x1 + 0.001, y0, z0), (x1 + 0.001, 0.92, z0), (x1 + 0.001, 0.92, z1), (x1 + 0.001, y0, z1)][::-1], BELLY, normal=(1, 0, 0))
    meta['door'] = dict(z0=DOOR_Z0, z1=DOOR_Z1, y0=FLOOR_Y, y1=2.65, x=1.25, slide=-1.95)
    return m


def rotor_main(meta, nblades=5, R=7.6):
    m = Mesh()
    hub = np.array(meta['hub'])
    tube(m, hub + (0, -0.08, 0), hub + (0, 0.10, 0), 0.30, (46, 48, 48), seg=10)
    for b in range(nblades):
        a = 2 * math.pi * b / nblades
        d = np.array([math.cos(a), 0, math.sin(a)]); t = np.array([-math.sin(a), 0, math.cos(a)])
        chord, th = 0.50, 0.05
        for (r0, r1, col) in ((0.30, R - 0.45, (38, 40, 42)), (R - 0.45, R, (220, 190, 40))):
            c0, c1 = hub + d * r0, hub + d * r1
            q = lambda c, s, h: c + t * s + np.array([0, h, 0])
            poly(m, [q(c0, -chord / 2, th / 2), q(c1, -chord / 2, th / 2), q(c1, chord / 2, th / 2), q(c0, chord / 2, th / 2)][::-1], col, normal=(0, 1, 0))
            poly(m, [q(c0, -chord / 2, -th / 2), q(c1, -chord / 2, -th / 2), q(c1, chord / 2, -th / 2), q(c0, chord / 2, -th / 2)], (col[0] * .7, col[1] * .7, col[2] * .7), normal=(0, -1, 0))
            poly(m, [q(c0, chord / 2, -th / 2), q(c1, chord / 2, -th / 2), q(c1, chord / 2, th / 2), q(c0, chord / 2, th / 2)], col, normal=t)
            poly(m, [q(c0, -chord / 2, th / 2), q(c1, -chord / 2, th / 2), q(c1, -chord / 2, -th / 2), q(c0, -chord / 2, -th / 2)], col, normal=-t)
    meta['rotor_r'] = R
    return m


def rotor_disc(meta):
    m = Mesh()
    disc(m, meta['hub'], meta['rotor_r'], (52, 54, 56), 32, 'xlu', 18, 64)
    return m


def rotor_tail(meta, R=1.25):
    m = Mesh()
    hub = np.array(meta['tail_hub'])
    for b in range(3):
        a = 2 * math.pi * b / 3
        d = np.array([0, math.cos(a), math.sin(a)]); t = np.array([0, -math.sin(a), math.cos(a)])
        c0, c1 = hub + d * 0.08, hub + d * R
        ch = 0.18
        poly(m, [c0 - t * ch / 2, c1 - t * ch / 2, c1 + t * ch / 2, c0 + t * ch / 2], (40, 40, 42), normal=(1, 0, 0))
        poly(m, [c0 - t * ch / 2 + (0.02, 0, 0), c0 + t * ch / 2 + (0.02, 0, 0), c1 + t * ch / 2 + (0.02, 0, 0), c1 - t * ch / 2 + (0.02, 0, 0)], (40, 40, 42), normal=(1, 0, 0))
        tipc = (220, 190, 40)
        poly(m, [c1 - d * 0.18 - t * ch / 2 + (0.03, 0, 0), c1 - t * ch / 2 + (0.03, 0, 0), c1 + t * ch / 2 + (0.03, 0, 0), c1 - d * 0.18 + t * ch / 2 + (0.03, 0, 0)], tipc, normal=(1, 0, 0))
    meta['tail_r'] = R
    return m


def tail_disc(meta):
    m = Mesh()
    disc(m, meta['tail_hub'], meta['tail_r'], (50, 50, 52), 16, 'xlu', 20, 70, axis='x', y_off=0.03)
    return m


def all_parts():
    m, meta, P, N = build()
    exterior(m, meta)
    parts = {'hull': m, 'door': door(meta), 'rotor': rotor_main(meta)}
    parts['disc'] = rotor_disc(meta)
    parts['tail'] = rotor_tail(meta)
    parts['tdisc'] = tail_disc(meta)
    return parts, meta
