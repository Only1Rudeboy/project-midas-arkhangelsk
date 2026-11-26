"""
build_bomb6m.py (v3) - Project Midas: the Facility bottling-room 6-minute bomb (GoldenEye 1995 film
charge Bond sets on the tank; Alec cuts the timer 6:00 -> 3:00), HQ + LQ,
world prop (chrbomb6m) + held (bomb6m).

v3.1 (runtime step): same geometry; host = the stock bomb case (sections below), the world plunger cap is drawn by
      port_bomb6m.c so the action button can press it. v3 kept as build_bomb6m_v3_prehost.py.
v3 (Rudi t183u): the wide v2 window stays, the MM.SS digits go back to the film size, centred
with a wide dark glass margin. v2 kept as build_bomb6m_v2.py.
v2 (Rudi t180u-t182u): near-borderless display stretched across the upper module face, bigger
slanted digits; lower block and baseplate 20 units shorter (compact, stout). v1 kept as build_bomb6m_v1.py.

Run: cd /workspace/midas/facility_end/bomb6m_model && python3 build_bomb6m.py
Original procedural geometry and textures, built from a written description of two film frames
(3/4 profile on the tank wall + front close-up of the 4-digit red 7-segment timer reading 05.36).
No ROM or film data in here. Private renders, do not commit the exports.

Design space (mm-like units): x right, y up (device top, red plunger), z out of the display face,
back (magnetic baseplate, against the tank) at z = -30.
  world chrbomb6m: X = x*SW, Y = (z - ZB)*SW (display face +Y, the back plane at Y = 0 = the wall), Z = -y*SW
                   (v3.1: a placed bomb case sticks with model +Y out of the surface and model -Z up the wall)
  held  bomb6m   : X = x*SH, Y = z*SH + HELD_FACE_Y (display +Y, towards the viewer), Z = -y*SH (top -Z)
  (the same axis conventions as the door decoder exports; the host ROM model / section map is
   provisional until the runtime step picks one)
The display window is left as dark tinted glass with faint unlit segment ghosts; the runtime draws
the lit red digits on the display plane (export_report.json: display.*).
"""
import os, sys, math, json
import numpy as np, bpy, bmesh
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = '/workspace/midas/bomb6m_models_export/Data/Models/'
os.makedirs(OUT, exist_ok=True)
SW, SH = 3.16, 0.79   # v3.1: world x2 (1.58 read matchbox-sized on the in-game tank; the film charge is hand-sized)
ZB = -30.0                      # back plane (tank wall)
HELD_FACE_Y = 6.0

# ---------------------------------------------------------------- layout ---
BASE = (-33.0, 33.0, -43.0, 53.0, ZB, -25.0)          # black magnetic baseplate
LOWER = (-28.5, 28.5, -38.0, -3.0, -25.0, -8.0)       # flatter lower block (charcoal)
UPPER = (-30.0, 30.0, -5.0, 47.0, -25.0, 1.0)         # protruding gunmetal upper module
STEP = (-30.8, 30.8, -6.5, -2.0, -25.0, -4.0)         # step band where the upper module sits on the lower
CASING = [(28.2, 15.2, 1.0), (27.9, 14.9, 1.7), (27.4, 14.4, 1.7)]   # slim black casing strip round the bezel (loops)
# mitered bezel: (half w, y0, y1, z) loops from the outer foot to the glass
DISP_C = (0.0, 22.0)
BEZEL = [(27.4, 14.4, 1.7), (27.1, 14.1, 2.3), (26.75, 13.75, 2.3), (26.75, 13.75, 1.95), (26.4, 13.4, 1.95),
         (26.4, 13.4, 1.5)]   # (half w, half h, z): a thin mitered rim, double-stepped lip, near borderless
GLASS_Z = 1.5                   # recessed 0.8 below the rim, just proud of the upper face (z 1)
WIN_HW, WIN_HH = 26.4, 13.4
# 7-segment digits (design units): 4 digits, decimal dot after digit 2 (bottom right)
DIG_H, DIG_W, DIG_T = 11.0, 6.0, 1.5                   # digit height, width, segment thickness (film size)
DIG_X = (-12.6, -4.3, 5.0, 13.3)                       # digit centres (a gap for the dot), centred in the window
DIG_Y0 = DISP_C[1] - DIG_H / 2                         # digit baseline
SLANT = math.radians(8.0)                              # right italic
DOT_R = 1.05
_dy = DOT_R + 0.15 - DIG_H / 2   # dot height vs the digit middle (slant offset)
DOT_C = ((DIG_X[1] + DIG_X[2]) / 2 + _dy * math.tan(SLANT), DIG_Y0 + DOT_R + 0.15)
# top plunger (lathe around the device y axis at x = 0, z = CAP_Z)
CAP_Z = -12.0
COLLAR = [(8.6, 46.6), (8.6, 48.4), (7.8, 49.2), (5.6, 49.2), (5.6, 54.2)]
CAP_R, CAP_Y0, CAP_Y1 = 11.0, 54.2, 64.8
KNOB = dict(y=38.0, z=-10.0, r=3.3, len=4.6)          # right-side knob (axis +x from the side wall)
CATCH = (-31.7, -30.0, 12.0, 36.0, -16.0, -6.0)        # left-side vertical catch
STUD = (0.0, -20.75, 2.6)                                # lower block centre stud (x, y, r)

CAP_PROFILE = {}
def hexc(h): return tuple(int(h[i:i + 2], 16) / 255 for i in (1, 3, 5))
COL = dict(base=hexc('#151618'), lower=hexc('#2e3034'), upper=hexc('#5a5f66'), step=hexc('#4c5056'),
           casing=hexc('#1a1b1e'), bezel=hexc('#141517'), glass=hexc('#2a1012'), groove=hexc('#0c0d0e'),
           dark=hexc('#1c1d20'), metal=hexc('#9a9ea4'), rivet=hexc('#7c8086'), cap=hexc('#7a1420'))
GROUPS = [('body', ['base', 'lower', 'groove', 'dark']), ('upper', ['upper', 'step']),
          ('front', ['casing', 'bezel']), ('glass', ['glass']), ('metal', ['metal', 'rivet']), ('cap', ['cap'])]
TEXFILES = dict(body='bomb6m_body', metal='bomb6m_metal', glass='bomb6m_glass', cap='bomb6m_cap')
GROUP_TEX = dict(body='body', upper='metal', front='body', glass='glass', metal='metal', cap='cap')
GROUP_WRAP = dict(body='wrap', upper='wrap', front='wrap', glass='clamp', metal='wrap', cap='wrap')
# v3.1 host (runtime step): the stock bomb case. PchrbombcaseZ = one DLCOLLISION node, 4 Primary
# sections (+ a Secondary the loader keeps as render state only); GbombcaseZ = one DL node, 6 Primary
# sections (sec5 is a texgen one, not used). Extra sections copy ROM section 0's state (base=0).
WORLD_SEC = dict(body=0, upper=1, front=2, glass=3, metal=4, cap=5)
HELD_SEC = dict(body=0, upper=1, front=2, glass=3, metal=4, cap=6)
WORLD_NROM, HELD_NROM_BC = 4, 6
WORLD_CAP_RUNTIME = True   # the world plunger cap is drawn (and pressed) by port_bomb6m.c, not in the OBJ

Q = dict(hq=dict(corner=10, bevel=4, cyl=48, lathe=56, arc=8, rivets=True, seams=True, ao=24, knurl=True, bezel_sub=8),
         lq=dict(corner=2, bevel=2, cyl=18, lathe=22, arc=3, rivets=False, seams=True, ao=16, knurl=False, bezel_sub=1))

# --------------------------------------------------------------- helpers ---
MATS = {}
def mat(tag):
    if tag not in MATS:
        m = bpy.data.materials.new(tag); m.diffuse_color = COL[tag] + (1,); MATS[tag] = m
    return MATS[tag]

def new_obj(name, bm, tag):
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); bpy.context.collection.objects.link(o)
    o.data.materials.append(mat(tag)); return o

def round_poly(pts, r, segs, closed=True):
    if segs <= 0 or r <= 0: return [tuple(p) for p in pts]
    out = []; n = len(pts); P = [np.array(p, float) for p in pts]
    idx = range(n) if closed else range(1, n - 1)
    if not closed: out.append(tuple(P[0]))
    for i in idx:
        a, b, c = P[i - 1], P[i], P[(i + 1) % n]
        u = (a - b) / np.linalg.norm(a - b); w = (c - b) / np.linalg.norm(c - b)
        ang = math.acos(np.clip(u @ w, -1, 1))
        t = min(r / math.tan(ang / 2), 0.45 * np.linalg.norm(a - b), 0.45 * np.linalg.norm(c - b)); rr = t * math.tan(ang / 2)
        p0, p1 = b + u * t, b + w * t
        bis = (u + w) / np.linalg.norm(u + w); cen = b + bis * (rr / math.sin(ang / 2))
        a0 = math.atan2(*(p0 - cen)[::-1]); a1 = math.atan2(*(p1 - cen)[::-1]); d = a1 - a0
        while d > math.pi: d -= 2 * math.pi
        while d < -math.pi: d += 2 * math.pi
        for k in range(segs + 1):
            aa = a0 + d * k / segs; out.append((cen[0] + rr * math.cos(aa), cen[1] + rr * math.sin(aa)))
    if not closed: out.append(tuple(P[-1]))
    return out

def rrect(x0, x1, y0, y1, r, segs): return round_poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], r, segs)

def ccw(pts):
    a = sum(pts[i][0] * pts[(i + 1) % len(pts)][1] - pts[(i + 1) % len(pts)][0] * pts[i][1] for i in range(len(pts)))
    return pts if a > 0 else pts[::-1]

def prism(name, pts, z0, z1, tag, bevel=0.0, bsegs=0, top_only=True):
    pts = ccw(pts); bm = bmesh.new()
    bot = [bm.verts.new((x, y, z0)) for x, y in pts]; top = [bm.verts.new((x, y, z1)) for x, y in pts]
    bm.faces.new(bot[::-1]); bm.faces.new(top); n = len(pts)
    for i in range(n):
        j = (i + 1) % n; bm.faces.new((bot[i], bot[j], top[j], top[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    if bevel > 0 and bsegs > 0:
        cap = [e for e in bm.edges if abs(e.verts[0].co.z - e.verts[1].co.z) < 1e-6 and
               (not top_only or abs(e.verts[0].co.z - z1) < 1e-6)]
        bmesh.ops.bevel(bm, geom=cap, offset=bevel, segments=bsegs, profile=0.5, affect='EDGES', clamp_overlap=True)
    return new_obj(name, bm, tag)

def box(name, x0, x1, y0, y1, z0, z1, tag, bevel=0.0, bsegs=0, r=0.0, rsegs=0):
    return prism(name, rrect(x0, x1, y0, y1, r, rsegs) if r > 0 and rsegs > 0 else [(x0, y0), (x1, y0), (x1, y1), (x0, y1)],
                 z0, z1, tag, bevel, bsegs)

def lathe(name, prof, segs, tag, cx=0.0, cy=0.0, rot=None, loc=None):
    """revolve an (r, z) profile (bottom -> top) round the z axis at (cx, cy); r = 0 ends become poles"""
    bm = bmesh.new(); rings = []
    for r, z in prof:
        if r < 1e-6: rings.append([bm.verts.new((cx, cy, z))])
        else: rings.append([bm.verts.new((cx + r * math.cos(2 * math.pi * k / segs), cy + r * math.sin(2 * math.pi * k / segs), z)) for k in range(segs)])
    for A, B in zip(rings, rings[1:]):
        for k in range(segs):
            k1 = (k + 1) % segs
            if len(A) == 1 and len(B) == 1: continue
            if len(A) == 1: bm.faces.new((A[0], B[k], B[k1]))
            elif len(B) == 1: bm.faces.new((A[k], B[0], A[k1]))
            else: bm.faces.new((A[k], B[k], B[k1], A[k1]))
    if len(rings[0]) > 1: bm.faces.new(rings[0][::-1])
    if len(rings[-1]) > 1: bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    o = new_obj(name, bm, tag)
    if rot is not None: o.rotation_euler = rot
    if loc is not None: o.location = loc
    return o

def frame(name, loops, tag, sub=1):
    """bridge rectangular loops (half w, half h, z) round DISP_C: a mitered frame (45 deg corner seams);
    sub > 1 splits each straight side so the long faces shade evenly"""
    bm = bmesh.new(); cx, cy = DISP_C; L = []
    for hw, hh, z in loops:
        cs = [(-hw, -hh), (hw, -hh), (hw, hh), (-hw, hh)]; ring = []
        for i in range(4):
            a, b = cs[i], cs[(i + 1) % 4]
            for k in range(sub): t = k / sub; ring.append(bm.verts.new((cx + a[0] + (b[0] - a[0]) * t, cy + a[1] + (b[1] - a[1]) * t, z)))
        L.append(ring)
    n = len(L[0]); fs = []
    for A, B in zip(L, L[1:]):
        for k in range(n):
            k1 = (k + 1) % n
            if (A[k].co - B[k].co).length < 1e-6 and (A[k1].co - B[k1].co).length < 1e-6: continue
            fs.append(bm.faces.new((A[k], A[k1], B[k1], B[k])))
    bm.normal_update()
    top = [f for f in fs if abs(f.calc_center_median().z - loops[1][2]) < 1e-4 and abs(f.normal.z) > 0.9]
    if top and top[0].normal.z < 0:
        for f in fs: f.normal_flip()
    return new_obj(name, bm, tag)

def quad(name, x0, x1, y0, y1, z, tag):
    bm = bmesh.new(); v = [bm.verts.new(p) for p in ((x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z))]
    bm.faces.new(v); return new_obj(name, bm, tag)

def arc_prof(r0, y0, r1, y1, segs):
    """quarter round from the side wall (r0, y0) up and in to the top (r1, y1)"""
    out = []
    for k in range(1, segs + 1):
        a = (math.pi / 2) * k / segs; out.append((r1 + (r0 - r1) * math.cos(a), y0 + (y1 - y0) * math.sin(a)))
    return out

# --------------------------------------------------------- 7-seg geometry ---
# segment quads in digit-local units (0..1 wide, 0..1 high, y up), before the slant
def seg_polys():
    w, h, t = DIG_W, DIG_H, DIG_T; g = 0.14; hh = h / 2
    def hseg(y): return [(t / 2 + g, y), (t + g, y - t / 2), (w - t - g, y - t / 2), (w - t / 2 - g, y), (w - t - g, y + t / 2), (t + g, y + t / 2)]
    def vseg(x, y0, y1): return [(x, y0 + g), (x + t / 2, y0 + t / 2 + g), (x + t / 2, y1 - t / 2 - g), (x, y1 - g), (x - t / 2, y1 - t / 2 - g), (x - t / 2, y0 + t / 2 + g)]
    return dict(a=hseg(h - t / 2), g=hseg(hh), d=hseg(t / 2),
                b=vseg(w - t / 2, hh, h - 0), c=vseg(w - t / 2, 0, hh), f=vseg(t / 2, hh, h), e=vseg(t / 2, 0, hh))
SEGS = 'abcdefg'
DIGITS = {'0': 'abcdef', '1': 'bc', '2': 'abdeg', '3': 'abcdg', '4': 'bcfg', '5': 'acdfg', '6': 'acdefg',
          '7': 'abc', '8': 'abcdefg', '9': 'abcdfg'}
def seg_design(i, s):
    """segment s of digit i in design space (x, y) on the display plane (slanted)"""
    P = seg_polys()[s]; x0 = DIG_X[i] - DIG_W / 2
    return [(x0 + x + (y) * math.tan(SLANT) - DIG_H / 2 * math.tan(SLANT), DIG_Y0 + y) for x, y in P]

# ----------------------------------------------------------------- build ---
def build(q):
    bpy.ops.wm.read_factory_settings(use_empty=True); MATS.clear(); P = Q[q]; hq = q == 'hq'; parts = []
    cs, bv = P['corner'], P['bevel']
    # magnetic baseplate (flat black, softly chamfered front edge)
    parts.append(box('base', *BASE[:4], BASE[4], BASE[5], 'base', 0.9, max(1, bv - 1), 3.0, cs))
    # lower block (flatter, charcoal) and the step band
    parts.append(box('lower', *LOWER[:4], LOWER[4], LOWER[5], 'lower', 1.4, bv, 2.0, cs))
    parts.append(box('step', *STEP[:4], STEP[4], STEP[5], 'step', 0.6, max(1, bv - 1), 2.2, cs))
    # upper module: softly bevelled vertical edges (corner radius) + bevelled front
    parts.append(box('upper', *UPPER[:4], UPPER[4], UPPER[5], 'upper', 1.8, bv, 4.5, cs))
    # black textured casing round the bezel
    parts.append(frame('casing', CASING, 'casing', P['bezel_sub']))
    # mitered bezel (outer chamfer, top, double-stepped inner lip) + recessed tinted glass
    parts.append(frame('bezel', BEZEL, 'bezel', P['bezel_sub']))
    parts.append(quad('glass', DISP_C[0] - WIN_HW, DISP_C[0] + WIN_HW, DISP_C[1] - WIN_HH, DISP_C[1] + WIN_HH, GLASS_Z, 'glass'))
    # seams on the lower block (thin dark inset strips) and a vertical one on the upper module sides
    if P['seams']:
        for y in (-29.0, -12.5):
            parts.append(box(f'seam{int(y)}', LOWER[0] + 2.5, LOWER[1] - 2.5, y - 0.35, y + 0.35, LOWER[5] - 0.2, LOWER[5] + 0.06, 'groove'))
    # centre stud on the lower block
    sx, sy, sr = STUD
    prof = [(sr + 0.9, LOWER[5]), (sr + 0.9, LOWER[5] + 0.5), (sr, LOWER[5] + 0.7), (sr, LOWER[5] + 1.5)] + \
           [(sr * math.cos(a), LOWER[5] + 1.5 + 1.1 * math.sin(a)) for a in np.linspace(0, math.pi / 2, P['arc'] + 1)[1:]]
    parts.append(lathe('stud', prof, P['cyl'], 'metal', sx, sy))
    if P['rivets']:
        for (x, y) in ((-23.5, -33.5), (23.5, -33.5), (-23.5, -8.5), (23.5, -8.5)):
            parts.append(lathe(f'rivet{x}{y}', [(1.5, LOWER[5]), (1.5, LOWER[5] + 0.3)] +
                               [(1.5 * math.cos(a), LOWER[5] + 0.3 + 0.8 * math.sin(a)) for a in np.linspace(0, math.pi / 2, 4)[1:]], 16, 'rivet', x, y))
        for (x, y) in ((-25.5, 44.0), (25.5, 44.0)):   # upper module face screws
            parts.append(lathe(f'screw{x}', [(1.3, UPPER[5]), (1.3, UPPER[5] + 0.25)] +
                               [(1.3 * math.cos(a), UPPER[5] + 0.25 + 0.5 * math.sin(a)) for a in np.linspace(0, math.pi / 2, 4)[1:]], 16, 'rivet', x, y))
        for (x, y) in ((-30.0, -40.0), (30.0, -40.0), (-30.0, 50.0), (30.0, 50.0)):   # baseplate corner screws
            parts.append(lathe(f'bscrew{x}{y}', [(1.2, BASE[5]), (1.2, BASE[5] + 0.3), (0.0, BASE[5] + 0.55)], 12, 'rivet', x, y))
    # left-side vertical catch (with a small slot) and the right-side knob
    c = CATCH
    parts.append(box('catch', c[0], c[1] + 0.4, c[2], c[3], c[4], c[5], 'dark'))
    parts[-1].rotation_euler = (0, 0, 0)
    parts.append(box('catchbar', c[0] - 0.6, c[0] + 0.2, c[2] + 4.0, c[3] - 4.0, c[4] + 2.6, c[5] - 2.6, 'metal'))
    kr = KNOB['r']; kl = KNOB['len']
    kprof = [(kr + 1.2, 0.0), (kr + 1.2, 0.8), (kr, 0.8)]
    if P['knurl']: kprof += [(kr, kl - 0.9), (kr - 0.15, kl - 0.5), (kr - 0.6, kl - 0.1), (kr - 1.2, kl), (0.0, kl + 0.1)]
    else: kprof += [(kr, kl - 0.4), (kr - 0.8, kl), (0.0, kl)]
    parts.append(lathe('knob', kprof, P['cyl'], 'metal', -KNOB['z'], KNOB['y'], rot=(0, math.pi / 2, 0), loc=(UPPER[1], 0, 0)))
    # top plunger: metal collar + stem, burgundy cap with a rounded top edge and a slight dome
    parts.append(lathe('collar', COLLAR, P['lathe'], 'metal', 0.0, -CAP_Z, rot=(-math.pi / 2, 0, 0)))
    cap = [(CAP_R - 1.0, CAP_Y0), (CAP_R, CAP_Y0 + 0.9), (CAP_R, CAP_Y1 - 2.2)] + arc_prof(CAP_R, CAP_Y1 - 2.2, CAP_R - 2.2, CAP_Y1, P['arc'])
    cap += [(CAP_R * 0.55, CAP_Y1 + 0.45), (CAP_R * 0.25, CAP_Y1 + 0.6), (0.0, CAP_Y1 + 0.65)] if hq else [(0.0, CAP_Y1 + 0.5)]
    if hq:   # a shallow ring groove round the cap side
        g = (CAP_Y0 + CAP_Y1) / 2 - 1.5
        cap = cap[:2] + [(CAP_R, g - 0.5), (CAP_R - 0.45, g - 0.2), (CAP_R - 0.45, g + 0.2), (CAP_R, g + 0.5)] + cap[2:]
    CAP_PROFILE[q] = dict(profile=[(round(r, 4), round(y, 4)) for r, y in cap], segments=P['lathe'])
    parts.append(lathe('cap', cap, P['lathe'], 'cap', 0.0, -CAP_Z, rot=(-math.pi / 2, 0, 0)))
    return parts

def extract(parts):
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get(); tris = []
    for o in parts:
        oe = o.evaluated_get(dg); me = oe.to_mesh(); me.calc_loop_triangles(); M = o.matrix_world
        mats = [m.name for m in o.data.materials]
        for lt in me.loop_triangles:
            P = np.array([tuple(M @ me.vertices[v].co) for v in lt.vertices])
            if np.linalg.norm(np.cross(P[1] - P[0], P[2] - P[0])) < 1e-7: continue
            tris.append((mats[lt.material_index] if lt.material_index < len(mats) else mats[0], P, o.name))
        oe.to_mesh_clear()
    return tris

# --------------------------------------------------------------- texture ---
def quant(img, n=16):
    a = np.asarray(img.convert('RGB')).astype(np.float32); a = np.round(a / 255 * 31) / 31 * 255
    im = Image.fromarray(a.astype(np.uint8)).quantize(colors=n, method=Image.Quantize.MEDIANCUT).convert('RGB')
    a = np.asarray(im).astype(np.float32); a = np.round(a / 255 * 31) / 31 * 255
    return Image.fromarray(a.astype(np.uint8))

def make_glass(S=64):
    """dark tinted display glass: faint unlit segment ghosts, a soft reflection band; mapped 1:1 onto the window"""
    SS = 16; W = S * SS; H = S * SS; img = Image.new('RGB', (W, H), (14, 6, 7)); d = ImageDraw.Draw(img)
    def to_px(x, y): return ((x - (DISP_C[0] - WIN_HW)) / (2 * WIN_HW) * W, (1 - (y - (DISP_C[1] - WIN_HH)) / (2 * WIN_HH)) * H)
    for i in range(4):
        for s in SEGS: d.polygon([to_px(*p) for p in seg_design(i, s)], fill=(30, 12, 12))
    d.ellipse([to_px(DOT_C[0] - DOT_R, DOT_C[1] + DOT_R), to_px(DOT_C[0] + DOT_R, DOT_C[1] - DOT_R)], fill=(30, 12, 12))
    a = np.asarray(img).astype(np.float32) / 255
    y, x = (np.mgrid[0:H, 0:W] + 0.5) / np.array([H, W])[:, None, None]
    band = np.exp(-((x - 0.85 * y - 0.10) ** 2) / 0.004) * 0.07 + np.exp(-((x - 0.85 * y - 0.22) ** 2) / 0.0015) * 0.04
    edge = np.clip(1 - np.minimum(np.minimum(x, 1 - x) * (WIN_HW / WIN_HH), np.minimum(y, 1 - y)) / 0.10, 0, 1) * 0.05
    a = np.clip(a + (band + edge)[..., None] * np.array([1.0, 0.9, 0.9]), 0, 1)
    return quant(Image.fromarray((a * 255).astype(np.uint8)).resize((S, S), Image.LANCZOS))

def make_tex(name, S=64):
    rng = np.random.default_rng({'body': 11, 'metal': 12, 'cap': 13}[name]); y, x = (np.mgrid[0:S, 0:S] + 0.5) / S
    if name == 'body':      # fine matte texture (bead blasted / crinkle)
        n = rng.standard_normal((S, S)); n = (n + np.roll(n, 1, 0) * 0.5 + np.roll(n, 1, 1) * 0.5) / 2.0
        g = 0.92 + 0.045 * n.clip(-2, 2); L = np.stack([g, g, g * 1.01], -1)
    elif name == 'metal':   # brushed: horizontal streaks
        st = rng.standard_normal(S)[:, None] * np.ones((1, S)); st = (st + np.roll(st, 1, 0)) / 2
        g = 0.86 + 0.08 * st.clip(-1.6, 1.6) + 0.02 * rng.standard_normal((S, S)); L = np.stack([g, g, g * 1.02], -1)
    else:                   # cap: satin painted burgundy, slight mottling
        n = rng.standard_normal((S // 4, S // 4)); n = np.kron(n, np.ones((4, 4)))
        g = 0.93 + 0.03 * n + 0.015 * rng.standard_normal((S, S)); L = np.stack([g, g * 0.97, g * 0.97], -1)
    return quant(Image.fromarray((np.clip(L, 0, 1) * 255).astype(np.uint8)))

def write_textures():
    info = {}
    for t, nm in TEXFILES.items():
        im = make_glass() if t == 'glass' else make_tex(t); p = OUT + nm + '.bmp'; im.save(p, format='BMP')
        info[nm] = dict(size=os.path.getsize(p), w=im.width, h=im.height, colours=len(set(map(tuple, np.asarray(im).reshape(-1, 3)))))
    return info

# ---------------------------------------------------- baked light (vcol) ---
LDIR = np.array([-0.45, 0.60, 1.0]); LDIR /= np.linalg.norm(LDIR)
VDIR = np.array([-0.35, 0.30, 1.0]); VDIR /= np.linalg.norm(VDIR)
HV = LDIR + VDIR; HV /= np.linalg.norm(HV)
ENV_UP = np.array([-0.30, 0.60, 0.75]); ENV_UP /= np.linalg.norm(ENV_UP)
GLOSS = dict(glass=(0.55, 60), cap=(0.40, 26), upper=(0.22, 18), step=(0.18, 16), bezel=(0.10, 12), lower=(0.10, 10))
def shade(tag, N, ao):
    base = np.array(COL[tag]); lam = np.clip(N @ LDIR, 0, 1); a = ao[:, None]
    if tag in ('metal', 'rivet'):      # polished steel: environment band + hot highlight
        R = 2 * (N @ VDIR)[:, None] * N - VDIR[None, :]
        env = np.clip(((R @ ENV_UP) + 0.05) / 0.55, 0, 1) ** 1.4; sp = np.clip(N @ HV, 0, 1) ** 60
        c = (0.18 + 0.75 * env[:, None] + 0.5 * sp[:, None]) * base[None, :]
        return np.clip(c * (0.55 + 0.45 * a), 0, 1)
    if tag == 'upper' or tag == 'step':   # brushed gunmetal: a broad anisotropic sheen
        R = 2 * (N @ VDIR)[:, None] * N - VDIR[None, :]
        env = np.clip(((R @ ENV_UP) + 0.2) / 0.8, 0, 1)
        k = 0.55 + 0.45 * lam; c = base[None, :] * (k * (0.75 + 0.35 * env))[:, None]
        sp = np.clip(N @ HV, 0, 1) ** 18
        return np.clip(c * (0.55 + 0.45 * a) + 0.18 * sp[:, None] * (0.5 + 0.5 * a), 0, 1)
    k = 0.60 + 0.55 * lam; aof = 0.52 + 0.48 * a
    ks, p = GLOSS.get(tag, (0.05, 8)); sp = np.clip(N @ HV, 0, 1) ** p
    spc = np.array([1.0, 0.80, 0.80]) if tag in ('cap', 'glass') else np.ones(3)
    return np.clip(base[None, :] * k[:, None] * aof + ks * sp[:, None] * spc[None, :] * (0.5 + 0.5 * a), 0, 1)

def vnormals(tris):
    acc = {}; fns = []
    for tag, P, part in tris:
        n = np.cross(P[1] - P[0], P[2] - P[0]); n = n / (np.linalg.norm(n) + 1e-12); fns.append(n)
        for p in P: acc.setdefault((part, tuple(np.round(p, 3))), []).append(n)
    out = []
    for (tag, P, part), fn in zip(tris, fns):
        N = []
        for p in P:
            ns = [m for m in acc[(part, tuple(np.round(p, 3)))] if m @ fn > math.cos(math.radians(40))]
            s = np.sum(ns, 0); N.append(s / (np.linalg.norm(s) + 1e-12))
        out.append((np.array(N), fn))
    return out

def bake_ao(tris, norms, nsamp):
    allP = [tuple(p) for _, P, _ in tris for p in P]
    bvh = BVHTree.FromPolygons(allP, [(3 * i, 3 * i + 1, 3 * i + 2) for i in range(len(tris))], all_triangles=True)
    rng = np.random.default_rng(3); D = rng.standard_normal((nsamp, 3)); D /= np.linalg.norm(D, axis=1, keepdims=True)
    cache = {}; out = []
    for (tag, P, part), (N, fn) in zip(tris, norms):
        A = []
        for p, n in zip(P, N):
            key = (tuple(np.round(p, 2)), tuple(np.round(n, 2)))
            if key not in cache:
                occ = 0.0; wsum = 0.0
                for d in D:
                    if d @ n < 0: d = -d
                    w = d @ n + 0.15; wsum += w
                    hit = bvh.ray_cast(Vector(p + n * 0.06), Vector(d), 9.0)
                    if hit[0] is not None: occ += w * (1 - hit[3] / 9.0) ** 0.5
                cache[key] = 1 - occ / wsum
            A.append(cache[key])
        out.append(np.array(A))
    return out

UV_REPEAT = 30.0
def uvs(tag, P, fn):
    if tag == 'glass':
        return np.stack([np.clip((P[:, 0] - (DISP_C[0] - WIN_HW)) / (2 * WIN_HW), 0, 1),
                         np.clip((P[:, 1] - (DISP_C[1] - WIN_HH)) / (2 * WIN_HH), 0, 1)], -1)
    ax = int(np.argmax(np.abs(fn))); i, j = ((1, 2), (0, 2), (0, 1))[ax]
    if tag in ('upper', 'step', 'metal') and ax != 1: i, j = (j, i) if ax == 0 else (i, j)   # streaks run across the face
    return np.stack([P[:, i] / UV_REPEAT, P[:, j] / UV_REPEAT], -1)

# ------------------------------------------------------------------ write ---
def to_held(P): return np.stack([P[..., 0] * SH, P[..., 2] * SH + HELD_FACE_Y, -P[..., 1] * SH], -1)
def to_world(P): return np.stack([P[..., 0] * SW, (P[..., 2] - ZB) * SW, -P[..., 1] * SW], -1)

def sim_loads(faces):
    loads = 0; keys = set()
    for f in faces:
        need = len(set(f) - keys)
        if len(keys) + need > 16 or not keys:
            if keys or not loads: loads += 1
            keys = set()
        keys |= set(f)
    return loads

HELD_VIEW = np.array([0.0, 0.8, 0.6]); HELD_VIEW /= np.linalg.norm(HELD_VIEW)
def write_obj(kind, q, tris, norms, aos):
    held = kind == 'held'; X = to_held if held else to_world
    base = ('bomb6m' if held else 'chrbomb6m') + ('_hq' if q == 'hq' else '')
    secs = HELD_SEC if held else WORLD_SEC; g_of = {t: g for g, ts in GROUPS for t in ts}
    verts, vts, vindex, tindex, by_sec = [], [], {}, {}, {}
    for (tag, P, part), (N, fn), ao in zip(tris, norms, aos):
        if held and fn[2] < -0.95 and P[:, 2].max() <= ZB + 1e-3: continue   # the flat back is never seen in hand
        if not held and tag == 'cap' and WORLD_CAP_RUNTIME: continue          # runtime-drawn plunger cap
        g = g_of[tag]; M = X(P); C = shade(tag, N, ao); UV = uvs(tag, P, fn); f = []
        for k in range(3):
            kp = tuple(np.round(M[k], 4)); kc = tuple(np.round(C[k], 3)); kt = tuple(np.round(UV[k], 5))
            if (kp, kc) not in vindex: vindex[(kp, kc)] = len(verts) + 1; verts.append((kp, kc))
            if kt not in tindex: tindex[kt] = len(vts) + 1; vts.append(kt)
            f.append((vindex[(kp, kc)], tindex[kt]))
        by_sec.setdefault(secs[g], []).append((f, M.mean(0), g))
    path = OUT + base + '.obj'; stats = dict(file=base + '.obj', kind=kind, quality=q, tris=0, sections={})
    with open(path, 'w', newline='\n') as fo:
        fo.write(f'# Project Midas - Facility bottling-room 6-minute bomb v3.1, {q.upper()}, ' + ('held/first-person\n' if held else 'world prop\n'))
        fo.write('# generated by facility_end/bomb6m_model/build_bomb6m.py - original procedural geometry, no ROM geometry/textures - private, do not commit\n')
        if held:
            fo.write('# axes: display face +Y (towards the viewer), device top -Z, right +X (door decoder held convention)\n')
            fo.write('# host GbombcaseZ: sections address its Primary DL (sec0..4 ROM sections, sec6 base=0)\n')
        else:
            fo.write('# axes: display face +Y, device top -Z, right +X; back (magnetic plate) at Y = 0 = the tank wall\n')
            fo.write('# host PchrbombcaseZ (DLCOLLISION, 4 ROM sections; sec4+ base=0). The red plunger cap is not in here:\n')
            fo.write('# port_bomb6m.c draws it (lathe from export_report.json top_button.profile_design) so it can be pressed\n')
        for (p, c) in verts: fo.write('v %.4f %.4f %.4f %.3f %.3f %.3f\n' % (p + c))
        for t in vts: fo.write('vt %.5f %.5f\n' % t)
        for sec in sorted(by_sec):
            fl = by_sec[sec]; g = fl[0][2]
            if held: fl.sort(key=lambda e: float(e[1] @ HELD_VIEW))
            opt = ' base=0' if sec >= (HELD_NROM_BC if held else WORLD_NROM) else ''
            fo.write(f'usemtl sec{sec}_vcol tex={TEXFILES[GROUP_TEX[g]]} wrap={GROUP_WRAP[g]}{opt}\n')
            for f, _, _ in fl: fo.write('f ' + ' '.join(f'{a}/{b}' for a, b in f) + '\n')
            stats['sections'][f'sec{sec}'] = dict(group=g, tags=dict(GROUPS)[g], tris=len(fl), tex=TEXFILES[GROUP_TEX[g]],
                                                  wrap=GROUP_WRAP[g], base=(0 if opt else None), loads=sim_loads([tuple(f) for f, _, _ in fl]))
            stats['tris'] += len(fl)
    A = np.array([p for p, c in verts])
    stats.update(size=os.path.getsize(path), v=len(verts), vt=len(vts), bbox=[A.min(0).round(3).tolist(), A.max(0).round(3).tolist()])
    s = SH if held else SW; face_n = [0, 1, 0]; up = [0, 0, -1]
    def tp(x, y, z): return X(np.array([x, y, z], float)).round(3).tolist()
    zl = GLASS_Z + 0.12   # digits drawn just in front of the glass
    digits = []
    for i in range(4):
        segs = {sname: [tp(x, y, zl) for x, y in seg_design(i, sname)] for sname in SEGS}
        xs = [p[0] for sname in SEGS for p in seg_design(i, sname)]; ys = [p[1] for sname in SEGS for p in seg_design(i, sname)]
        a = tp(min(xs), min(ys), zl); b = tp(max(xs), max(ys), zl)
        digits.append(dict(index=i, centre=tp(DIG_X[i], DISP_C[1], zl), bbox_min=np.minimum(a, b).tolist(), bbox_max=np.maximum(a, b).tolist(),
                           segments=segs))
    stats['display'] = dict(
        note='dark tinted glass, unlit segment ghosts in bomb6m_glass.bmp; draw lit segments as flat quads/hexagons at plane_point '
             '(already 0.12 design units in front of the glass), facing normal. Digits 0..3 left to right; the decimal dot sits '
             'after digit 1 (MM.SS, e.g. 06.00 / 05.36 / 03.00), no colon',
        normal=face_n, up=up, right=[1, 0, 0], scale=s, plane_point=tp(*DISP_C, zl), glass_point=tp(*DISP_C, GLASS_Z),
        window_min=np.minimum(tp(-WIN_HW, DISP_C[1] - WIN_HH, GLASS_Z), tp(WIN_HW, DISP_C[1] + WIN_HH, GLASS_Z)).tolist(),
        window_max=np.maximum(tp(-WIN_HW, DISP_C[1] - WIN_HH, GLASS_Z), tp(WIN_HW, DISP_C[1] + WIN_HH, GLASS_Z)).tolist(),
        window_size=[round(2 * WIN_HW * s, 3), round(2 * WIN_HH * s, 3)],
        digit_height=round(DIG_H * s, 3), digit_width=round(DIG_W * s, 3), segment_thickness=round(DIG_T * s, 3),
        slant_deg=round(math.degrees(SLANT), 2), segment_order=SEGS, digit_segments=DIGITS, digits=digits,
        decimal_dot=dict(after_digit=1, centre=tp(*DOT_C, zl), radius=round(DOT_R * s, 3)),
        colour_lit=[1.0, 0.05, 0.03], colour_unlit=[0.12, 0.047, 0.047], examples=['06.00', '05.36', '03.00'])
    stats['top_button'] = dict(note='red plunger: press = 6:00 -> 3:00', axis=up, cap_top_centre=tp(0, CAP_Y1 + 0.6, CAP_Z),
                               cap_radius=round(CAP_R * s, 3), cap_base_centre=tp(0, CAP_Y0, CAP_Z), stroke_hint=round(3.0 * s, 3),
                               drawn_by_runtime=(not held and WORLD_CAP_RUNTIME), profile_design=CAP_PROFILE[q]['profile'],
                               lathe_segments=CAP_PROFILE[q]['segments'], lathe_centre_design=[0.0, CAP_Z], colour_base=list(COL['cap']))
    stats['side_knob'] = dict(centre_tip=tp(UPPER[1] + KNOB['len'], KNOB['y'], KNOB['z']), axis=[1, 0, 0], radius=round(KNOB['r'] * s, 3))
    stats['back_plate'] = dict(centre=tp(0, (BASE[2] + BASE[3]) / 2, ZB), normal=[-x for x in face_n], size=[round((BASE[1] - BASE[0]) * s, 3), round((BASE[3] - BASE[2]) * s, 3)])
    return stats

def main():
    report = dict(version='v3.1', version_note='v3.1: v3 geometry unchanged; sections mapped onto the bomb case host (PchrbombcaseZ / GbombcaseZ), world plunger cap drawn by the runtime', model='bomb6m (Facility bottling room 6-minute bomb, GoldenEye 1995 film charge)',
                  source='original procedural build from a written description of two film frames', textures=write_textures(), models=[])
    for q in ('hq', 'lq'):
        parts = build(q); tris = extract(parts); norms = vnormals(tris); aos = bake_ao(tris, norms, Q[q]['ao'])
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, f'bomb6m_{q}.blend'))
        tags = {}
        for t, _, _ in tris: tags[t] = tags.get(t, 0) + 1
        print(q, 'tris by tag', tags)
        for kind in ('world', 'held'):
            st = write_obj(kind, q, tris, norms, aos); report['models'].append(st)
            print('wrote', st['file'], st['tris'], 'tris', st['v'], 'v', st['bbox'])
    json.dump(report, open(OUT + '../../export_report.json', 'w'), indent=1)

if __name__ == '__main__':
    main()
