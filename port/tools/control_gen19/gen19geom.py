"""control_gen19: the new generator set of Control room 19 (authored world units).

Interpretation (the level data carry no name for it): a turbo-generator set.
West to east: intake pipe with control valve -> turbine casing (ribbed hood
on a plinth) -> coupling with flywheel -> generator/exciter cabinet with
cooling fans -> round exhaust/cable stack into the ceiling.

Everything is built INSIDE the envelope of the stock block (port/tools/
control_gen19/oldblock.py, checked in checks.py) or, for a few thin pipes and
flanges, inside the stock stan hole under the block (player collision never
changes; the stock triangles stay in the room list as the bullet/cover proxy).

Parts: 'static' plus the moving parts listed in MOVING (axis, pivot, motion).
"""
import math
import numpy as np
import mesh as M
from fan19 import Fan

# stock textures of room 19 (all used by room 19's own opaque list)
T_HOOD, T_RIB, T_PANEL, T_STRIP, T_RUST = 0x486, 0x48e, 0x48c, 0x48b, 0x48a   # 1158 1166 1164 1163 1162
T_STEEL, T_DARK, T_PLATE, T_SIGN, T_CTRL, T_DIAL = 0x3f1, 0x4ff, 0x490, 0x25e, 0x359, 0x13b   # 1009 1279 1168 606 857 315
ZC = -1333.5                     # block centre line (stock housing / intake / coupling)
YSH, ZSH = 42.0, -1336.5         # shaft axis (stock coupling centre)

class G:
    pass

def chaikin(pts, it=2):
    for _ in range(it):
        out = [pts[0]]
        for a, b in zip(pts, pts[1:]):
            out += [(0.75*a[0] + 0.25*b[0], 0.75*a[1] + 0.25*b[1]), (0.25*a[0] + 0.75*b[0], 0.25*a[1] + 0.75*b[1])]
        out.append(pts[-1]); pts = out
    return pts

def extrude_profile(m, part, tex, prof, x0, x1, col, dens=0.7, caps=True, cap_tex=None):
    """profile (dz, y) open at the bottom (first/last at the base), extruded along X"""
    arc = [0.0]
    for a, b in zip(prof, prof[1:]): arc.append(arc[-1] + math.hypot(b[0]-a[0], b[1]-a[1]))
    for k in range(len(prof) - 1):
        (z0, y0), (z1, y1) = prof[k], prof[k+1]
        want = (0.0, -(z1 - z0), (y1 - y0))
        if math.hypot(*want) < 1e-9: continue
        # outward = left normal of the profile walked from -z side over the top to +z
        want = (0.0, (z1 - z0), -(y1 - y0)) if False else (0.0, (z1 - z0), (y0 - y1))
        pts = [(x0, y0, ZC + z0), (x1, y0, ZC + z0), (x1, y1, ZC + z1), (x0, y1, ZC + z1)]
        uv = [(x0*dens, arc[k]*dens), (x1*dens, arc[k]*dens), (x1*dens, arc[k+1]*dens), (x0*dens, arc[k+1]*dens)]
        M.quad(m, part, tex, pts, want, col, uv=uv)
    if caps:
        base = [(z, y) for z, y in prof]
        for x, sgn in ((x0, -1), (x1, 1)):
            pts = [(x, y, ZC + z) for z, y in base]
            M.quad_poly = None
            vs = [M.V(p, p[2]*dens, p[1]*dens, col) for p in pts]
            m.poly(part, cap_tex or tex, vs, (sgn, 0.0, 0.0))

def slab(m, part, tex, prof, x0, x1, col, dens=0.7):
    """a fin: convex profile (dz, y) closed by its base, thickness x0..x1"""
    extrude_profile(m, part, tex, prof, x0, x1, col, dens, caps=True)

def recessed_face(m, part, tex_frame, tex_panel, axis, plane, out_sign, u0, u1, v0, v1, cols_u, rows_v, frame=3.0, depth=1.5, col=150, colp=130, dens=0.7):
    """a face on plane (axis = 'x' or 'z'), u = the other horizontal coordinate, v = y:
    flush frame strips + recessed panels with reveals. cols_u/rows_v: panel edges."""
    def P(u, v, d=0.0):
        a = plane - out_sign*d
        return (a, v, u) if axis == 'x' else (u, v, a)
    want = (out_sign, 0, 0) if axis == 'x' else (0, 0, out_sign)
    us = cols_u; vs = rows_v
    # frame strips: horizontal bands (full width) and vertical posts
    for (va, vb) in [(v0, vs[0] + frame/2)] + [(v - frame/2, v + frame/2) for v in vs[1:-1]] + [(vs[-1] - frame/2, v1)]:
        M.quad(m, part, tex_frame, [P(u0, va), P(u1, va), P(u1, vb), P(u0, vb)], want, col, dens)
    for i in range(len(vs) - 1):
        va, vb = vs[i] + frame/2, vs[i+1] - frame/2
        for (ua, ub) in [(u0, us[0] + frame/2)] + [(u - frame/2, u + frame/2) for u in us[1:-1]] + [(us[-1] - frame/2, u1)]:
            M.quad(m, part, tex_frame, [P(ua, va), P(ub, va), P(ub, vb), P(ua, vb)], want, col, dens)
        for j in range(len(us) - 1):
            ua, ub = us[j] + frame/2, us[j+1] - frame/2
            M.quad(m, part, tex_panel, [P(ua, va, depth), P(ub, va, depth), P(ub, vb, depth), P(ua, vb, depth)], want, colp, dens)
            # reveals (inward faces of the recess)
            for (pa, pb, w) in (((ua, va), (ub, va), (0, 1)), ((ub, vb), (ua, vb), (0, -1)), ((ua, vb), (ua, va), (1, 0)), ((ub, va), (ub, vb), (-1, 0))):
                wv = ((0, w[1], 0) if w[1] else ((w[0], 0, 0) if axis == 'z' else (0, 0, w[0])))
                M.quad(m, part, tex_frame, [P(*pa, 0), P(*pb, 0), P(*pb, depth), P(*pa, depth)], wv, round(col*0.7), dens)

def hole_square_fill(m, part, tex, axis, plane, out_sign, cu, cv, r_hole, half, col, n=24, dens=0.7):
    """square tile (side 2*half) around a circular hole of radius r_hole, on a face plane"""
    want = (out_sign, 0, 0) if axis == 'x' else (0, 0, out_sign)
    def P(u, v): return (plane, v, u) if axis == 'x' else (u, v, plane)
    for i in range(n):
        g0, g1 = 2*math.pi*i/n, 2*math.pi*(i+1)/n
        def sq(g):
            c, s = math.cos(g), math.sin(g); k = half/max(abs(c), abs(s)); return (cu + c*k, cv + s*k)
        a0, a1 = (cu + r_hole*math.cos(g0), cv + r_hole*math.sin(g0)), (cu + r_hole*math.cos(g1), cv + r_hole*math.sin(g1))
        b0, b1 = sq(g0), sq(g1)
        # corner of the square between g0 and g1
        pts = [P(*a0), P(*b0)]
        for cg in (math.pi/4, 3*math.pi/4, 5*math.pi/4, 7*math.pi/4):
            if g0 < cg < g1: pts.append(P(cu + half*math.copysign(1, math.cos(cg)), cv + half*math.copysign(1, math.sin(cg))))
        pts += [P(*b1), P(*a1)]
        m.poly(part, tex, [M.V(p, (p[2] if axis == 'x' else p[0])*dens, p[1]*dens, col) for p in pts], want)

def face_with_holes(m, part, tex, axis, plane, out_sign, u0, u1, v0, v1, holes, col, dens=0.7):
    """rectangle u0..u1 x v0..v1 minus square tiles (cu, cv, half) (filled by hole_square_fill)"""
    us = sorted(set([u0, u1] + [h[0] - h[2] for h in holes] + [h[0] + h[2] for h in holes]))
    vs = sorted(set([v0, v1] + [h[1] - h[2] for h in holes] + [h[1] + h[2] for h in holes]))
    want = (out_sign, 0, 0) if axis == 'x' else (0, 0, out_sign)
    def P(u, v): return (plane, v, u) if axis == 'x' else (u, v, plane)
    for i in range(len(us) - 1):
        for j in range(len(vs) - 1):
            cu, cv = (us[i] + us[i+1])/2, (vs[j] + vs[j+1])/2
            if any(abs(cu - h[0]) < h[2] and abs(cv - h[1]) < h[2] for h in holes): continue
            M.quad(m, part, tex, [P(us[i], vs[j]), P(us[i+1], vs[j]), P(us[i+1], vs[j+1]), P(us[i], vs[j+1])], want, col, dens)

def bolt(m, part, c, d, r=1.5, h=1.4, col=170, tex=T_STEEL, n=4):
    fr = M.Frame(c, d, (0, 1, 0) if abs(d[1]) < 0.9 else (1, 0, 0))
    M.cylinder(m, part, tex, fr, r, 0.0, h, n, col, caps=(False, True), tiles=1)

def flange(m, part, fr, a, r_in, r_out, th, nbolts, col=150, tex=T_RIB, bolt_r=None, bolts_side=1, faces=(True, True), n=20):
    M.revolve(m, part, tex, fr, [(r_out, a), (r_out, a + th)], n, +1, col, tiles=2)
    if faces[0]: M.disc(m, part, tex, fr, r_out, a, n, -1, col, r_in=r_in)
    if faces[1]: M.disc(m, part, tex, fr, r_out, a + th, n, +1, col, r_in=r_in)
    br = bolt_r if bolt_r else (r_in + r_out)/2 + 0.6
    for k in range(nbolts):
        g = 2*math.pi*(k + 0.5)/nbolts
        for side, aa in (((1, a + th),) if bolts_side > 0 else ((-1, a),)) if bolts_side else ((-1, a), (1, a + th)):
            p = fr.P(br, aa, g); bolt(m, part, p, tuple(fr.D*side), r=1.3, h=1.1)

def build():
    m = M.Mesh(); S = 'static'
    info = G(); info.moving = {}; info.fans = []; info.lamps = {}; info.notes = []

    # ---------------- 1. intake foot plate (stock base plate X -1572..-1498, Z -1371..-1296, Y 0..11)
    M.box(m, S, T_PLATE, -1570, -1500, 0, 7, -1369, -1298, 170, faces='nsewt')
    chamf = [(-1570, -1369), (-1500, -1369), (-1500, -1298), (-1570, -1298)]
    M.box(m, S, T_PLATE, -1566, -1504, 7, 9.5, -1365, -1302, 185, faces='nsewt')
    for x in (-1564, -1506):
        for z in (-1363, -1304): bolt(m, S, (x, 7.0, z), (0, 1, 0), r=1.8, h=1.6)

    # ---------------- 2. intake pipe: riser + real bend + horizontal run into the casing
    RP = 14.0
    path = [(-1535.0, 9.5, ZC), (-1535.0, 70.0, ZC), (-1466.0, 70.0, ZC)]
    M.pipe_path(m, S, T_RUST, path, RP, 20, 150, bend_r=22.0, tiles=3)
    fv = M.Frame((-1535.0, 9.5, ZC), (0, 1, 0), (1, 0, 0))
    flange(m, S, fv, 0.0, RP, 19.5, 3.5, 8, faces=(False, True))   # floor flange, Y 9.5..13
    flange(m, S, fv, 22.5, RP, 19.0, 3.0, 8, bolts_side=-1)                   # valve inlet flange Y 32..35
    M.revolve(m, S, T_STEEL, fv, [(17.0, 25.5), (17.0, 33.5)], 24, +1, 140, tiles=2)   # valve body Y 35..43
    flange(m, S, fv, 33.5, RP, 19.0, 3.0, 8)                   # valve outlet flange Y 43..46
    fe = M.Frame((-1470.0, 70.0, ZC), (1, 0, 0), (0, 1, 0))
    flange(m, S, fe, 0.0, RP, 19.5, 4.0, 8, bolts_side=-1, faces=(True, False))   # casing inlet flange X -1470..-1466
    # valve spindle (north, +Z) and its bonnet
    fsp = M.Frame((-1535.0, 39.0, ZC + 16.5), (0, 0, 1), (1, 0, 0))
    M.cylinder(m, S, T_STEEL, fsp, 3.2, -0.5, 2.0, 12, 160, caps=(False, True))
    # support saddle under the horizontal run
    M.box(m, S, T_RUST, -1493, -1487, 0, 50, ZC - 4.5, ZC + 4.5, 140, faces='nsewt')
    M.box(m, S, T_PLATE, -1496, -1484, 0, 2.5, ZC - 8, ZC + 8, 160, faces='nsewt')
    M.box(m, S, T_RUST, -1494, -1486, 50, 53.5, ZC - 9, ZC + 9, 150, faces='nsewtb')
    fcl = M.Frame((-1491.5, 70.0, ZC), (1, 0, 0), (0, 1, 0))
    M.revolve(m, S, T_STEEL, fcl, [(RP + 1.6, -1.5), (RP + 1.6, 1.5)], 24, +1, 160, tiles=2, a0=math.pi*0.0, a1=2*math.pi)
    M.disc(m, S, T_STEEL, fcl, RP + 1.6, -1.5, 24, -1, 150, r_in=RP)
    M.disc(m, S, T_STEEL, fcl, RP + 1.6, 1.5, 24, +1, 150, r_in=RP)
    # actuator (moving rod) on the foot plate + lever (moving) on the spindle
    fa = M.Frame((-1505.0, 9.5, ZC + 21.5), (0, 1, 0), (1, 0, 0))
    M.cylinder(m, S, T_STEEL, fa, 4.5, 0.0, 18.5, 16, 175, caps=(False, True))      # cylinder Y 9.5..28
    M.cylinder(m, S, T_RIB, fa, 5.2, 0.0, 2.0, 16, 140, caps=(False, True))         # foot ring
    M.cylinder(m, S, T_RIB, fa, 5.2, 16.0, 18.5, 16, 140, caps=(True, True))        # gland
    P = 'piston'
    fr_rod = M.Frame((-1505.0, 28.0, ZC + 21.5), (0, 1, 0), (1, 0, 0))
    M.cylinder(m, P, T_STEEL, fr_rod, 1.6, -3.0, 8.0, 12, 235, caps=(False, False))   # chrome rod Y 25..36
    M.box(m, P, T_STEEL, -1507.5, -1502.5, 36.0, 39.0, ZC + 19.0, ZC + 24.0, 190, faces='nsewtb')   # clevis yoke
    M.box(m, P, T_STEEL, -1507.5, -1502.5, 39.0, 41.5, ZC + 19.0, ZC + 19.9, 190, faces='nsewt')
    M.box(m, P, T_STEEL, -1507.5, -1502.5, 39.0, 41.5, ZC + 23.1, ZC + 24.0, 190, faces='nsewt')
    info.moving[P] = dict(kind='translate', axis=(0, 1, 0), pivot=(-1505.0, 39.0, ZC + 21.5), amp=2.5, period=4.0,
                          what='Regelventil-Stellzylinder: Kolbenstange hebt/senkt sich +-2.5 (4 s)')
    L = 'lever'
    M.box(m, L, T_RIB, -1535.0, -1503.5, 37.8, 40.2, ZC + 20.1, ZC + 22.9, 165, faces='nsewtb')   # lever arm, pin end at X -1505
    fpin = M.Frame((-1505.0, 39.0, ZC + 18.6), (0, 0, 1), (1, 0, 0))
    M.cylinder(m, L, T_STEEL, fpin, 0.9, 0.0, 5.8, 8, 220)
    flv = M.Frame((-1535.0, 39.0, ZC + 18.6), (0, 0, 1), (1, 0, 0))
    M.cylinder(m, L, T_STEEL, flv, 3.6, 0.0, 4.6, 12, 150)                           # hub on the spindle
    info.moving[L] = dict(kind='rotate_linked', axis=(0, 0, 1), pivot=(-1535.0, 39.0, ZC + 21.5), arm=30.0, link=P,
                          what='Ventilhebel: dreht um die Spindel, folgt der Kolbenstange (asin(d/30))')

    # ---------------- 3. turbine casing: plinth (= stock outline) + rounded ribbed hood
    # plinth: X -1439..-1217, Z -1450..-1217, Y 0..48, chamfer to y58 at Z -1439..-1228 (stock)
    # west step X -1466..-1439, Z -1408..-1259, Y 0..58 (stock)
    cu = [-1439 + k*(222/5) for k in range(6)]
    recessed_face(m, S, T_STRIP, T_PANEL, 'z', -1450.0, -1, -1439, -1217, 0, 48, cu, [0, 6, 44, 48][1:3] and [3, 45], frame=3.0)
    recessed_face(m, S, T_STRIP, T_PANEL, 'z', -1217.0, +1, -1439, -1217, 0, 48, cu, [3, 45], frame=3.0)
    recessed_face(m, S, T_STRIP, T_PANEL, 'x', -1439.0, -1, -1450, -1408, 0, 48, [-1450, -1408], [3, 45], frame=3.0)
    recessed_face(m, S, T_STRIP, T_PANEL, 'x', -1439.0, -1, -1259, -1217, 0, 48, [-1259, -1217], [3, 45], frame=3.0)
    M.box(m, S, T_STRIP, -1439, -1217, 48, 48.01, -1450, -1217, 150, faces='')          # (none)
    for z0, z1, zw, sg in ((-1450, -1439, -1450, -1), (-1228, -1217, -1217, 1)):
        # chamfer band y48 -> y58 (stock)
        if sg < 0: pts = [(-1439, 48, -1450), (-1217, 48, -1450), (-1217, 58, -1439), (-1439, 58, -1439)]
        else: pts = [(-1439, 48, -1217), (-1439, 58, -1228), (-1217, 58, -1228), (-1217, 48, -1217)]
        M.quad(m, S, T_STRIP, pts, (0, 0.7, -0.7*-sg*-1) if False else (0, 0.7, 0.7*sg), 165)
        # end triangles of the chamfer
        for x, sx in ((-1439, -1), (-1217, 1)):
            tri = [(x, 48, zw), (x, 58, z0 if sg < 0 else z1), (x, 48, z0 if sg < 0 else z1)]
            tri = [(x, 48, -1450), (x, 58, -1439), (x, 48, -1439)] if sg < 0 else [(x, 48, -1217), (x, 58, -1228), (x, 48, -1228)]
            m.poly(S, T_STRIP, [M.V(p, p[2]*0.7, p[1]*0.7, 140) for p in tri], (sx, 0, 0))
    # plinth top (between the chamfers, under the hood) and its west/east end faces above 48
    M.quad(m, S, T_PANEL, [(-1439, 58, -1439), (-1439, 58, -1228), (-1217, 58, -1228), (-1217, 58, -1439)], (0, 1, 0), 150)
    for x, sx in ((-1439, -1), (-1217, 1)):
        M.quad(m, S, T_STRIP, [(x, 48, -1439), (x, 58, -1439), (x, 58, -1228), (x, 48, -1228)] if sx > 0 else
               [(x, 48, -1439), (x, 48, -1228), (x, 58, -1228), (x, 58, -1439)], (sx, 0, 0), 140)
    # east face of the plinth (coupling side), with the bearing cap
    recessed_face(m, S, T_STRIP, T_PANEL, 'x', -1217.0, +1, -1450, -1217, 0, 48, [-1450, -1372, -1301, -1217], [3, 45], frame=3.0)
    # west step block
    M.box(m, S, T_PANEL, -1466, -1439, 0, 58, -1408, -1259, 150, faces='nswt')
    # hood: stock profile rounded (Chaikin stays inside the convex stock polygon), 1.5 % lower
    hp = [(-74.5, 58.0), (-62.5, 103.0), (-23.5, 131.0), (23.5, 131.0), (62.5, 103.0), (74.5, 58.0)]
    hp = [(z*0.992, 58 + (y - 58)*0.985) for z, y in chaikin(hp, 3)]
    extrude_profile(m, S, T_HOOD, hp, -1466.0, -1217.0, 165, dens=0.55, caps=True, cap_tex=T_PANEL)
    info.hood_profile = hp
    # split-line flange along both sides (on the plinth top) with bolts
    for sg in (-1, 1):
        z0, z1 = ZC + sg*72.5, ZC + sg*79.0
        M.box(m, S, T_RIB, -1464, -1219, 58, 62.5, min(z0, z1), max(z0, z1), 150, faces='nsewt')
        for k in range(12):
            x = -1458 + k*21.2
            bolt(m, S, (x, 62.5, ZC + sg*76.0), (0, 1, 0), r=1.5, h=1.6)
    # cooling fins: 3 per stock rib span, stock rib outline rounded
    rp = [(-103.5, 58.0), (-83.5, 119.0), (-31.5, 156.0), (31.5, 156.0), (83.5, 119.0), (103.5, 58.0)]
    rp = [(z*0.985, 58 + (y - 58)*0.985) for z, y in chaikin(rp, 2)]
    info.fins = []
    for xa, xb in ((-1439, -1392), (-1365, -1318), (-1291, -1244)):
        w = (xb - xa)
        for k in range(3):
            xc = xa + w*(k + 0.5)/3
            slab(m, S, T_RIB, rp, xc - 2.0, xc + 2.0, 175, dens=0.6)
            info.fins.append((xc - 2.0, xc + 2.0))
    # inspection cover + lifting eyes on the hood top
    ytop = max(y for _, y in hp)
    M.box(m, S, T_PANEL, -1352, -1306, ytop - 1.0, ytop + 0.4, ZC - 14, ZC + 14, 185, faces='nsewt')
    for x in (-1348, -1310):
        for z in (ZC - 11, ZC + 11): bolt(m, S, (x, ytop + 0.4, z), (0, 1, 0), r=1.1, h=0.5)
    # gauges on the plinth S face panels (recessed panels at -1448.5)
    info.gauges = []

    # ---------------- 4. coupling: bearing caps + flywheel (moving, axis X)
    fb1 = M.Frame((-1217.0, YSH, ZSH), (1, 0, 0), (0, 1, 0))
    M.cylinder(m, S, T_RIB, fb1, 12.0, 0.0, 3.0, 24, 150, caps=(False, True))
    fb2 = M.Frame((-1195.0, YSH, ZSH), (-1, 0, 0), (0, 1, 0))
    M.cylinder(m, S, T_RIB, fb2, 10.0, 0.0, 2.5, 24, 150, caps=(False, True))
    FW = 'flywheel'
    fw = M.Frame((-1206.0, YSH, ZSH), (1, 0, 0), (0, 1, 0))
    M.cylinder(m, FW, T_STEEL, M.Frame((-1214.0, YSH, ZSH), (1, 0, 0), (0, 1, 0)), 4.6, 0.0, 16.5, 16, 200, caps=(False, False))   # shaft
    # rim r 21..26, 8 thick, balancing stripes yellow/black on the running surface
    def rimcol(k, g):
        seg = int(math.floor(((g + 1e-4) % (2*math.pi))/(2*math.pi)*12))
        return (225, 185, 40) if seg % 2 == 0 else (55, 50, 40)
    M.revolve(m, FW, T_DIAL, fw, [(26.0, -4.0), (26.0, 4.0)], 36, +1, None, colfn=rimcol, tiles=12)
    M.revolve(m, FW, T_RIB, fw, [(21.0, 4.0), (21.0, -4.0)], 36, +1, 120, tiles=6)
    M.disc(m, FW, T_RIB, fw, 26.0, -4.0, 36, -1, 160, r_in=21.0)
    M.disc(m, FW, T_RIB, fw, 26.0, 4.0, 36, +1, 160, r_in=21.0)
    # hub
    M.cylinder(m, FW, T_RIB, M.Frame((-1211.0, YSH, ZSH), (1, 0, 0), (0, 1, 0)), 7.5, 0.0, 10.0, 16, 150)
    for k in range(6):
        g = 2*math.pi*k/6
        bolt(m, FW, fw.P(5.0, 5.0, g + math.pi/6), (1, 0, 0), r=0.9, h=0.8)
        bolt(m, FW, fw.P(5.0, -5.0, g + math.pi/6), (-1, 0, 0), r=0.9, h=0.8)
        # spoke: rectangular arm from the hub to the rim
        rad, tan_ = fw.radial(g), fw.radial(g + math.pi/2)
        def p(r, o, a): return tuple(fw.O + fw.D*a + rad*r + tan_*o)
        r0, r1, hw, ht = 7.3, 21.2, 2.4, 1.8
        for (a, s_) in ((-ht, -1), (ht, 1)):
            M.quad(m, FW, T_RIB, [p(r0, -hw, a), p(r1, -hw, a), p(r1, hw, a), p(r0, hw, a)], tuple(fw.D*s_), 150)
        for (o, s_) in ((-hw, -1), (hw, 1)):
            M.quad(m, FW, T_RIB, [p(r0, o, -ht), p(r1, o, -ht), p(r1, o, ht), p(r0, o, ht)], tuple(tan_*s_), 130)
    # coupling flange on the generator side (rotates with the shaft), bolts visible from N/S
    fcp = M.Frame((-1200.5, YSH, ZSH), (1, 0, 0), (0, 1, 0))
    M.cylinder(m, FW, T_RIB, fcp, 11.0, 0.0, 3.0, 24, 155)
    for k in range(8):
        g = 2*math.pi*(k + 0.5)/8
        bolt(m, FW, fcp.P(11.0, 1.5, g), tuple(fcp.radial(g)), r=1.0, h=0.9, col=200)
    info.moving[FW] = dict(kind='rotate', axis=(1, 0, 0), pivot=(-1206.0, YSH, ZSH), dps=90.0,
                           what='Schwungrad + Welle + Kupplungsflansch, 90 Grad/s um die Wellenachse (X)')

    # ---------------- 5. generator cabinet X -1195..-1010, Z -1431..-1242, Y 0..181 (stock)
    X0, X1, Z0, Z1 = -1194.0, -1011.0, -1430.0, -1243.0       # body faces 1.0 inside the stock faces
    M.box(m, S, T_STRIP, -1195, -1010, 0, 14, -1431, -1242, 120, faces='nsew')     # base frame (stock outline)
    M.box(m, S, T_STRIP, -1195, -1010, 176, 181, -1431, -1242, 170, faces='nsewt')  # top cap (stock outline)
    # fans: N face (Z -1242, D +z... into the body = -z), S face (Z -1431, into = +z), E face (X -1010, into = -x)
    fans = [Fan('fanN1', (-1145.0, 98.0, -1242.6), (0, 0, -1), (1, 0, 0), R=27.0, depth=34.0, nb=6, phase=0.0),
            Fan('fanN2', (-1060.0, 98.0, -1242.6), (0, 0, -1), (1, 0, 0), R=27.0, depth=34.0, nb=6, phase=30.0),
            Fan('fanS1', (-1145.0, 98.0, -1430.4), (0, 0, 1), (1, 0, 0), R=27.0, depth=34.0, nb=6, phase=15.0),
            Fan('fanS2', (-1060.0, 98.0, -1430.4), (0, 0, 1), (1, 0, 0), R=27.0, depth=34.0, nb=6, phase=45.0),
            Fan('fanE', (-1010.6, 104.0, ZSH), (-1, 0, 0), (0, 0, 1), R=33.0, depth=40.0, nb=7, phase=0.0)]
    for f in fans:
        f.build(); m.extend(f.m); info.fans.append(f)
        info.moving[f.name + '_rotor'] = dict(kind='rotate', axis=tuple(-f.fr.D), pivot=tuple(f.fr.O), dps=240.0 if f.name != 'fanE' else 180.0,
                                              what='Kuehlluefter %s (%d Fluegel, r %.0f)' % (f.name, f.nb, f.R))
    for f in fans:   # merge each fan's static part into 'static'
        pass
    m.tris = [(('static' if p.endswith('_static') else p), tx, vs, w, em) for p, tx, vs, w, em in m.tris]
    # N/S faces with the fan holes (square tiles hide the circle edge under the bezel collar)
    for zf, sg, nm in ((Z1, 1, 'N'), (Z0, -1, 'S')):
        holes = [(f.fr.O[0], f.fr.O[1], f.R + 4.5) for f in fans if f.name.startswith('fan' + nm)]
        face_with_holes(m, S, T_STRIP, 'z', zf, sg, X0, X1, 14, 176, holes, 150)
        for f in fans:
            if f.name.startswith('fan' + nm):
                hole_square_fill(m, S, T_STRIP, 'z', zf, sg, f.fr.O[0], f.fr.O[1], f.R + 3.0, f.R + 4.5, 150)
        # vertical seam strips (out to the stock face)
        zo = zf + sg*1.0
        for x in (-1188.0, -1102.5, -1017.0):
            M.box(m, S, T_RIB, x - 1.5, x + 1.5, 14, 176, min(zf, zo), max(zf, zo), 175, faces=('n' if sg > 0 else 's') + 'ew')
    # E face with the big fan; gauge panel south of the south band, sign + control panel north
    fE = fans[4]
    face_with_holes(m, S, T_STRIP, 'x', X1, 1, Z0, Z1, 14, 176, [(ZSH, fE.fr.O[1], fE.R + 4.5)], 150)
    hole_square_fill(m, S, T_STRIP, 'x', X1, 1, ZSH, fE.fr.O[1], fE.R + 3.0, fE.R + 4.5, 150)
    # W face (coupling side, plain with the bearing cap)
    face_with_holes(m, S, T_STRIP, 'x', X0, -1, Z0, Z1, 14, 176, [], 140)
    # vertical chamfered corners between the faces (from the body faces to the stock outline)
    for (x, z, sx, sz) in ((X0, Z0, -1, -1), (X1, Z0, 1, -1), (X0, Z1, -1, 1), (X1, Z1, 1, 1)):
        M.quad(m, S, T_RIB, [(x, 14, z + sz*0.0), (x, 176, z), (x + sx*1.0, 176, z - sz*1.0 + sz*1.0), (x + sx*1.0, 14, z)] if False else
               [(x, 14, z), (x + sx*1.0, 14, z + sz*1.0), (x + sx*1.0, 176, z + sz*1.0), (x, 176, z)], (sx*0.7, 0, sz*0.7), 160)
    # the two stock U-bands (Z -1394..-1383 and -1291..-1280): E leg, top, W leg, with bolts and hazard paint
    info.bands = []
    for za, zb in ((-1394.0, -1383.0), (-1291.0, -1280.0)):
        M.box(m, S, T_RIB, -1010.0, -1002.4, 0, 188, za, zb, 165, faces='nsewt')
        M.box(m, S, T_RIB, -1204.0, -1195.0, 0, 188, za, zb, 165, faces='nsewt')
        M.box(m, S, T_RIB, -1195.0, -1010.0, 181, 188, za, zb, 175, faces='nst')
        # hazard paint on the E leg front (the stock stripes were here): alternating bands
        for k in range(int((176 - 12)//10)):
            y0 = 12 + k*10
            col = (220, 180, 40) if k % 2 == 0 else (45, 42, 36)
            M.quad(m, S, T_DIAL, [(-1002.05, y0, za + 0.8), (-1002.05, y0, zb - 0.8), (-1002.05, y0 + 10, zb - 0.8), (-1002.05, y0 + 10, za + 0.8)], (1, 0, 0), col)
        info.bands.append((za, zb))
    # control panel (857) + high-voltage sign (606) north of the north band, gauges south of the south band
    M.quad(m, S, T_CTRL, [(-1010.5, 58, -1277.5), (-1010.5, 58, -1246), (-1010.5, 98, -1246), (-1010.5, 98, -1277.5)], (1, 0, 0), 200,
           uv=[(0, 0), (32, 0), (32, 32), (0, 32)])
    M.quad(m, S, T_SIGN, [(-1010.5, 122, -1274), (-1010.5, 122, -1250), (-1010.5, 146, -1250), (-1010.5, 146, -1274)], (1, 0, 0), 200,
           uv=[(0, 0), (32, 0), (32, 32), (0, 32)])
    # status lamps (lit windows, emissive) above the control panel
    for k, (zc, col) in enumerate(((-1272.0, (60, 255, 70)), (-1262.0, (60, 255, 70)), (-1252.0, (255, 190, 40)))):
        M.quad(m, S, T_DIAL, [(-1010.45, 103, zc - 3), (-1010.45, 103, zc + 3), (-1010.45, 109, zc + 3), (-1010.45, 109, zc - 3)], (1, 0, 0), col, emissive=True)
    # gauges: 3 on the E face (south zone), dial faces 0.4 in front of the body face
    gz = -1412.0
    for k, (gy, base, kind) in enumerate(((52.0, 35.0, 'p'), (92.0, -20.0, 't'), (132.0, 10.0, 'p'))):
        nm = 'needle%d' % (k + 1)
        fg = M.Frame((-1011.0, gy, gz), (1, 0, 0), (0, 1, 0))      # D = out of the face
        gauge(m, S, nm, fg, 9.0)
        info.moving[nm] = dict(kind='rotate_osc', axis=(1, 0, 0), pivot=(-1011.0, gy, gz), base=base, amp=4.0 if kind == 'p' else 1.2,
                               freq=0.7 + 0.23*k, what='Zeiger %s (%s), pendelt um %+.0f Grad' % (nm, 'Druck' if kind == 'p' else 'Drehzahl', base))
        info.gauges.append((nm, (-1011.0, gy, gz)))
    # 2 gauges on the plinth S panels (panel face at -1448.5, dial 0.4 in front)
    for k, gx in enumerate((-1372.4, -1283.6)):
        nm = 'needle%d' % (k + 4)
        fg = M.Frame((gx, 26.0, -1448.5), (0, 0, -1), (0, 1, 0))
        gauge(m, S, nm, fg, 8.0)
        info.moving[nm] = dict(kind='rotate_osc', axis=(0, 0, -1), pivot=(gx, 26.0, -1448.5), base=-15.0 + 30*k, amp=3.0, freq=0.55 + 0.3*k,
                               what='Zeiger %s (Oeldruck Turbine), pendelt' % nm)
        info.gauges.append((nm, (gx, 26.0, -1448.5)))
    # warning lamps on the cabinet top (alternate blinking, colour animation only)
    for k, (x, z) in enumerate(((-1180.0, -1336.5), (-1030.0, -1336.5))):
        nm = 'lamp%s' % 'AB'[k]
        fl = M.Frame((x, 181.0, z), (0, 1, 0), (1, 0, 0))
        M.cylinder(m, S, T_RIB, fl, 4.5, 0.0, 3.0, 12, 130, caps=(False, True))
        M.revolve(m, nm, T_DIAL, fl, [(3.6, 3.0), (3.6, 6.5), (2.6, 8.6), (0.0, 9.4)], 12, +1, (255, 40, 30), tiles=1, emissive=True)
        for g in range(4):   # wire cage
            gg = math.pi/4 + g*math.pi/2; rad = fl.radial(gg); tan_ = fl.radial(gg + math.pi/2)
            def cp(r, o, a): return tuple(fl.O + fl.D*a + rad*r + tan_*o)
            M.quad(m, S, T_STEEL, [cp(4.2, -0.4, 3.0), cp(4.2, 0.4, 3.0), cp(4.2, 0.4, 9.6), cp(4.2, -0.4, 9.6)], tuple(rad), 150)
        M.revolve(m, S, T_STEEL, fl, [(4.6, 9.6), (4.6, 10.2)], 12, +1, 150, tiles=1)
        info.lamps[nm] = dict(rgb_on=(255, 40, 30), rgb_off=(70, 14, 12), period=1.0, phase=0.5*k)
        info.moving[nm] = dict(kind='blink', axis=(0, 1, 0), pivot=(x, 181.0, z), period=1.0, phase=0.5*k, what='Warnleuchte rot, blinkt im Wechsel (1 Hz)')

    # ---------------- 6. exhaust / cable stack into the ceiling (stock lattice column X -1111..-1067, Z -1335..-1298, Y 181..360)
    fs = M.Frame((-1089.0, 181.0, -1316.5), (0, 1, 0), (1, 0, 0))
    M.revolve(m, S, T_RUST, fs, [(17.0, 5.0), (17.0, 179.0)], 24, +1, 140, tiles=3, tdens=0.5)
    for a in (0.0, 80.0, 160.0):
        flange(m, S, fs, a + (0.0 if a else 0.0), 17.0, 20.5, 4.0 if a else 5.0, 8)
    # cooling-water lines (north side): two real pipes with bends, flanges and saddles
    info.pipes = []
    for (yp, xdown, r_) in ((66.0, -1448.0, 4.5), (80.0, -1460.0, 4.5)):
        pth = [(-1186.0, yp, -1243.0), (-1186.0, yp, -1222.0), (xdown, yp, -1222.0), (xdown, 0.0, -1222.0)]
        M.pipe_path(m, S, T_STEEL, pth, r_, 10, 150, bend_r=10.0, tiles=1)
        ff = M.Frame((-1186.0, yp, -1243.0), (0, 0, 1), (1, 0, 0))
        flange(m, S, ff, 0.0, r_, 7.5, 2.0, 4, bolt_r=6.2, faces=(False, True), n=12)
        fd = M.Frame((xdown, 0.0, -1222.0), (0, 1, 0), (1, 0, 0))
        flange(m, S, fd, 0.0, r_, 8.0, 2.5, 4, bolt_r=6.4, faces=(False, True), n=12)
        info.pipes.append(pth)
    for xs in (-1262.0, -1392.0):     # saddle straps standing on the plinth chamfer/top
        M.box(m, S, T_RUST, xs - 1.5, xs + 1.5, 52.0, 88.0, -1228.0, -1216.0, 145, faces='nsewt')
        for yp in (66.0, 80.0):
            fc = M.Frame((xs - 1.5, yp, -1222.0), (1, 0, 0), (0, 1, 0))
            M.revolve(m, S, T_STEEL, fc, [(5.6, 0.0), (5.6, 3.0)], 12, +1, 165, tiles=1)
    return m, info

def gauge(m, S, nm, fg, R):
    """round gauge: bezel ring, white dial with ticks and a green/red arc, moving needle.
    fg.D points OUT of the face; dial at a = 0.4, needle at 0.6..0.75, bezel lip to 0.8."""
    M.revolve(m, S, T_RIB, fg, [(R + 1.6, 0.0), (R + 1.6, 0.8), (R + 0.3, 0.8)], 16, +1, 130, tiles=1)
    M.disc(m, S, T_DIAL, fg, R + 0.3, 0.4, 16, +1, (235, 232, 215))
    for k in range(9):
        g = math.radians(-135 + k*270/8) + math.pi/2
        rad, tan_ = fg.radial(g), fg.radial(g + math.pi/2)
        def p(r, o): return tuple(fg.O + fg.D*0.45 + rad*r + tan_*o)
        col = (200, 30, 25) if k >= 7 else ((40, 150, 50) if 2 <= k <= 5 else (30, 30, 30))
        M.quad(m, S, T_DIAL, [p(R*0.70, -0.35), p(R*0.70, 0.35), p(R*0.95, 0.35), p(R*0.95, -0.35)], tuple(fg.D), col, emissive=True)
    nd = fg
    def q(r, o, a): return tuple(nd.O + nd.D*a + nd.radial(math.pi/2)*r + nd.radial(math.pi)*o)
    # needle points 'up' (U rotated by 90 deg) at angle 0; rotation about D
    M.poly_pts = None
    pts = [q(-1.6, -0.6, 0.62), q(R*0.86, 0.0, 0.62), q(-1.6, 0.6, 0.62)]
    m.poly(nm, T_DIAL, [M.V(p, 0, 0, (210, 25, 20)) for p in pts], tuple(nd.D), emissive=True)
    M.cylinder(m, nm, T_DIAL, M.Frame(tuple(nd.O + nd.D*0.6), tuple(nd.D), (0, 1, 0)), 1.1, 0.0, 0.25, 8, (40, 40, 40), caps=(False, True), emissive=True)
