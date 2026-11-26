"""
build_decoder.py (v3) - Project Midas: new door decoder (handheld keypad decoder), HQ + LQ,
world/pickup (chrdoordecoder -> PchrdoordecoderZ) + held (doordecoder -> GdoordecoderZ).
v3: rear mount for the Facility door reader plate (socket pocket, card-edge tab, contacts).
v2: chunky stepped wrap-around shell + side flanges, proud bevelled faceplate, raised lower
cheeks with diagonal seam and recessed chin, raised LED block with recessed 10-window slot,
deep keypad pocket with tall tapered keycaps, custom squared-rounded digit glyphs, big glossy
rocker button in a recessed collar, sculpted toggle (washer, hex nut, threaded bushing, bat
lever), thick dome bezels with ruby lenses, baked AO + soft specular in the vertex colours.

Run: cd /workspace/midas/facility_end/doordecoder_model && python3 build_decoder.py
Original procedural geometry and textures; the stock models only give size, axes and DL
section layout (measure_stock.py -> stock_measure.json). v1 kept as build_decoder_v1.py.

Design space (W = 100): x right, y up (device top), z out of the face (faceplate z = 0).
  held  GdoordecoderZ  : X = x*SH, Y = z*SH + 5   (face +Y), Z = -y*SH (top -Z)
  world PchrdoordecoderZ: X = x*SW + 31.5, Y = -(z+17.9)*SW - 44.5 (face -Y), Z = y*SW + 41.5
"""
import os, sys, math, json
import numpy as np, bpy, bmesh
from mathutils import Vector, Matrix, Euler
from mathutils.bvhtree import BVHTree
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = '/workspace/midas/decoder_models_export/Data/Models/'
os.makedirs(OUT, exist_ok=True)
SH, SW = 0.79, 1.58
WORLD_C = (31.5, -44.5, 41.5); ZC = -17.9; HELD_FACE_Y = 5.0

# ---------------------------------------------------------------- layout ---
HW, HH = 50.0, 54.0            # outer shell half extents (1 : 1.08)
ZB = -35.0                     # back
RIM = (48.5, 52.5, -8.0, -4.5) # front step rim: half w, half h, z0, z1
PW, PH = 46.0, 50.0            # proud faceplate (z -4.5 .. 0)
KP, KEYB, KEYT = 17.0, 14.0, 12.0     # key pitch, base size, top size
KEY_Z0, KEY_Z1 = -6.2, 0.8            # keys: well floor -> 0.8 proud of the faceplate
WELL = (-27.5, 27.5, -27.5, 27.5, -6.0)
CHIN = (-27.5, 27.5, -47.0, -27.5, -3.5)            # recessed lower-centre chin panel
DIAG_L = ((-46.0, -10.5), (-27.5, -29.0))           # 45 deg seam, left; mirrored right
CHEEK_Z = 1.3
LEDBLK = (-31.0, 31.0, 32.0, 45.0, 3.0)             # raised LED block (67 % of the faceplate width)
LEDSLOT = (-27.6, 27.6, 35.0, 42.0, 1.4)            # recessed slot, floor z
LED_PITCH, LED_W, LED_H, LED_Z = 5.4, 4.6, 6.0, 2.4  # 10 windows, 0.8 dark dividers
LEDS_ON = (0, 9)
BTN_C = (-37.0, 8.5)           # left rocker (between rows 1 and 2, left of keys 1 / 4)
DOME_UR = (37.0, 8.5); DOME_LR = (36.0, -38.0); TOGGLE_C = (-36.0, -38.0)
DOME_R, DOME_Z = 4.2, 1.6
# v3 (Rudi t171u): rear mount for the Facility door reader plate (square brushed plate, 4 corner
# rivets, wide horizontal slot). The decoder seats over the plate: a square socket pocket in the
# back (plate outline + clearance, rivet reliefs in the corners) with a raised socket frame round
# it, and a card-edge tab with gold contacts standing out of the pocket floor into the slot.
MOUNT_C = (0.0, -3.0)          # pocket centre on the back (x, y)
POCKET_H, POCKET_D = 17.0, 3.2   # pocket half size, depth into the back
SOCKET_H, SOCKET_Z = 20.5, 1.6   # raised socket frame: outer half size, height above the cover
TAB_W, TAB_T, TAB_OUT = 10.0, 1.3, 5.5   # tab half width, half thickness, reach past the cover face

def hexc(h): return tuple(int(h[i:i + 2], 16) / 255 for i in (1, 3, 5))
COL = dict(housing=hexc('#32363c'), back=hexc('#2e3238'), cover=hexc('#363a40'), groove=hexc('#1c1e22'),
           plate=hexc('#383c43'), cheek=hexc('#3a3e45'), chin=hexc('#2a2d32'), well=hexc('#1c1e22'),
           ledblock=hexc('#2c3036'), ledslot=hexc('#0e1012'), collar=hexc('#25282d'),
           key=(1.0, 1.0, 1.0), led_on=hexc('#ff2414'), led_off=(0.055, 0.095, 0.105),
           metal=(0.86, 0.87, 0.90), screw=(0.50, 0.51, 0.53), lever=(0.050, 0.050, 0.055), btn=(0.040, 0.040, 0.045),
           domebezel=(0.040, 0.040, 0.045), dome=(0.40, 0.020, 0.040),
           pocket=hexc('#202328'), socket=hexc('#34383e'), tab=hexc('#1b2620'), contact=(0.86, 0.68, 0.30))
TEX = dict(key=('keys', 'key'), led_on=('led', 'led'), led_off=('led', 'led'), dome=('dome', 'dome'),
           metal=('metal', 'box'), screw=('metal', 'box'))
# rear mount parts stay in the body group (sec1 held, drawn first): the held model has no Z,
# a later section would paint the rear tab over the keypad face
GROUPS = [('body', ['housing', 'back', 'cover', 'groove', 'pocket', 'socket', 'tab', 'contact']),
          ('plate', ['plate', 'cheek', 'chin', 'well', 'ledblock', 'ledslot', 'collar']),
          ('keys', ['key']), ('leds', ['led_on', 'led_off']),
          ('metal', ['metal', 'screw']), ('dark', ['lever', 'btn', 'domebezel']), ('dome', ['dome'])]
GROUP_TEX = dict(body='body', plate='body', keys='keys', leds='led', metal='metal', dark='body', dome='dome')
GROUP_WRAP = dict(body='wrap', plate='wrap', keys='clamp', leds='clamp', metal='wrap', dark='wrap', dome='clamp')
# world Primary: ROM sec0..6 only (sec7 sets a decal XLU render mode); held Secondary: sec1 + extras base=1
WORLD_SEC = dict(body=0, plate=1, keys=2, leds=3, metal=4, dark=5, dome=6)
HELD_SEC = dict(body=1, plate=14, keys=15, leds=16, metal=17, dark=18, dome=19)
HELD_NROM = 14

Q = dict(hq=dict(corner=10, bevel=4, pb=4, sb=3, cyl=28, lathe=28, dome_rings=9, key_bevel=4, key_corner=4,
                 groove=True, screws=True, threads=True, rails=True, seam=True, ao=24),
         lq=dict(corner=2, bevel=1, pb=1, sb=0, cyl=8, lathe=8, dome_rings=3, key_bevel=1, key_corner=1,
                 groove=False, screws=False, threads=False, rails=True, seam=False, ao=16))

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
        if ang > math.pi - 1e-3: out.append(tuple(b)); continue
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

def prism(name, pts, z0, z1, tag, bevel=0.0, bsegs=0, top_only=True, top_scale=1.0, centre=(0, 0)):
    pts = ccw(pts); bm = bmesh.new(); cx, cy = centre
    bot = [bm.verts.new((x, y, z0)) for x, y in pts]
    top = [bm.verts.new((cx + (x - cx) * top_scale, cy + (y - cy) * top_scale, z1)) for x, y in pts]
    bm.faces.new(bot[::-1]); bm.faces.new(top); n = len(pts)
    for i in range(n):
        j = (i + 1) % n; bm.faces.new((bot[i], bot[j], top[j], top[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    if bevel > 0 and bsegs > 0:
        cap = [e for e in bm.edges if abs(e.verts[0].co.z - e.verts[1].co.z) < 1e-6 and
               (not top_only or abs(e.verts[0].co.z - z1) < 1e-6)]
        bmesh.ops.bevel(bm, geom=cap, offset=bevel, segments=bsegs, profile=0.5, affect='EDGES', clamp_overlap=True)
    return new_obj(name, bm, tag)

def cyl(name, cx, cy, r, z0, z1, segs, tag, bevel=0.0, bsegs=0, rot=0.0):
    pts = [(cx + r * math.cos(rot + 2 * math.pi * k / segs), cy + r * math.sin(rot + 2 * math.pi * k / segs)) for k in range(segs)]
    return prism(name, pts, z0, z1, tag, bevel, bsegs)

def box(name, x0, x1, y0, y1, z0, z1, tag): return prism(name, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], z0, z1, tag)

def lathe(name, prof, segs, tag, cx=0.0, cy=0.0):
    """revolve a (r, z) profile (bottom -> top) around the z axis at (cx, cy); r = 0 ends become poles"""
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
    return new_obj(name, bm, tag)

def boolean(target, cutter, op):
    bpy.context.view_layer.update()
    m = target.modifiers.new('b', 'BOOLEAN'); m.operation = op; m.solver = 'EXACT'; m.object = cutter
    try: m.material_mode = 'TRANSFER'
    except Exception: pass
    bpy.context.view_layer.objects.active = target
    bpy.ops.object.modifier_apply(modifier=m.name)
    bpy.data.objects.remove(cutter, do_unlink=True)

def key_centre(i):
    r, c = divmod(i, 3); return ((c - 1) * KP, (1 - r) * KP)
def led_centre(i): return (-(9 * LED_PITCH) / 2 + i * LED_PITCH, (LEDSLOT[2] + LEDSLOT[3]) / 2)
def mirror_x(pts): return [(-x, y) for x, y in pts][::-1]

# ----------------------------------------------------------------- build ---
def build(q):
    bpy.ops.wm.read_factory_settings(use_empty=True); MATS.clear(); P = Q[q]; hq = q == 'hq'; parts = []
    c2 = max(1, P['corner'] // 2); c3 = max(1, P['corner'] // 3)
    # chunky wrap-around shell (both edges bevelled), front step rim, side flanges
    hous = prism('housing', rrect(-HW, HW, -HH, HH, 9.0, P['corner']), ZB, RIM[2] + 0.2, 'housing', 3.0, P['bevel'], top_only=False)
    boolean(hous, prism('rim', rrect(-RIM[0], RIM[0], -RIM[1], RIM[1], 7.5, P['corner']), RIM[2], RIM[3] + 0.1, 'housing', 1.0, max(1, P['bevel'] - 1)), 'UNION')
    if P['rails']:
        for sx in (-1, 1):
            x0, x1 = sorted((sx * 46.8, sx * 51.6))
            boolean(hous, prism('rail', rrect(x0, x1, -45, 45, 2.0, c3), -15.0, -3.2, 'housing', 1.1, max(1, P['sb'])), 'UNION')
    # proud bevelled faceplate
    boolean(hous, prism('plate', rrect(-PW, PW, -PH, PH, 6.0, P['corner']), RIM[3] - 0.3, 0.0, 'plate', 1.8, P['pb']), 'UNION')
    # raised lower cheeks (molded plates below the 45 deg seam)
    (ax, ay), (bx, by) = DIAG_L; off = 0.75 if P['seam'] else 0.0
    cheekL = [(-PW + 1.0, ay - off - 1.0), (bx + 0.5, by - off), (bx + 0.5, -PH + 1.0), (-PW + 1.0, -PH + 1.0)]
    for nm, pts in (('cheekL', cheekL), ('cheekR', mirror_x(cheekL))):
        boolean(hous, prism(nm, round_poly(ccw(pts), 1.6, c3), -0.4, CHEEK_Z, 'cheek', 0.8, max(1, P['sb'])), 'UNION')
    # raised LED block
    boolean(hous, prism('ledblk', rrect(LEDBLK[0], LEDBLK[1], LEDBLK[2], LEDBLK[3], 2.0, c2), -0.4, LEDBLK[4], 'ledblock', 0.9, max(1, P['sb'])), 'UNION')
    # cuts: keypad pocket, chin panel, diagonal seams, LED slot, rocker collar recess
    boolean(hous, box('wellcut', WELL[0], WELL[1], WELL[2], WELL[3], WELL[4], 9, 'well'), 'DIFFERENCE')
    boolean(hous, box('chincut', CHIN[0], CHIN[1], CHIN[2], CHIN[3], CHIN[4], 9, 'chin'), 'DIFFERENCE')
    if P['seam']:
        for (Ax, Ay), (Bx, By) in (((ax, ay), (bx, by)), ((-ax, ay), (-bx, by))):
            L = math.hypot(Bx - Ax, By - Ay) + 1.0
            g = box('seam', -L / 2, L / 2, -0.7, 0.7, -2.6, 9, 'well')
            g.rotation_euler = (0, 0, math.atan2(By - Ay, Bx - Ax)); g.location = ((Ax + Bx) / 2, (Ay + By) / 2, 0)
            boolean(hous, g, 'DIFFERENCE')
    boolean(hous, box('ledslot', LEDSLOT[0], LEDSLOT[1], LEDSLOT[2], LEDSLOT[3], LEDSLOT[4], 9, 'ledslot'), 'DIFFERENCE')
    bxc, byc = BTN_C
    boolean(hous, prism('collarcut', rrect(bxc - 6.8, bxc + 6.8, byc - 6.8, byc + 6.8, 1.4, c3), -1.4, 9, 'collar'), 'DIFFERENCE')
    if P['groove']:
        ring = prism('groove_o', rrect(-HW - 1, HW + 1, -HH - 1, HH + 1, 10.0, P['corner']), -21.5, -20.5, 'groove', top_only=False)
        boolean(ring, prism('groove_i', rrect(-HW + 0.9, HW - 0.9, -HH + 0.9, HH - 0.9, 8.1, P['corner']), -23, -19, 'groove'), 'DIFFERENCE')
        boolean(hous, ring, 'DIFFERENCE')
    parts.append(hous)
    # rear battery cover + screws
    parts.append(prism('cover', rrect(-31, 31, -36, 30, 4.0, c2), ZB - 0.9, ZB + 0.2, 'cover', 0.5, max(1, P['sb']), top_only=False))
    if P['screws']:
        for sx, sy in ((-42, 46), (42, 46), (-42, -46), (42, -46)):
            parts.append(cyl('screw', sx, sy, 2.0, ZB - 0.6, ZB + 0.1, 12, 'screw', 0.3, 1))
    # v3 rear mount (pocket / socket frame / card-edge tab), see MOUNT_C
    mx, my = MOUNT_C; zc = ZB - 0.9                      # cover face (the outermost back surface)
    sock = prism('socket', rrect(mx - SOCKET_H, mx + SOCKET_H, my - SOCKET_H, my + SOCKET_H, 3.0, c2), zc - SOCKET_Z, zc + 0.5,
                 'socket', 0.6, max(1, P['sb']), top_only=False)
    cut = lambda: prism('pocketcut', rrect(mx - POCKET_H, mx + POCKET_H, my - POCKET_H, my + POCKET_H, 1.5, c3),
                        zc - SOCKET_Z - 2.0, zc + POCKET_D, 'pocket')
    boolean(sock, cut(), 'DIFFERENCE')
    cov = parts[-1 - (4 if P['screws'] else 0)]
    boolean(cov, cut(), 'DIFFERENCE')
    boolean(hous, cut(), 'DIFFERENCE')
    if hq:   # rivet reliefs: the plate's four corner rivets sit in round dimples of the pocket floor
        for sx in (-1, 1):
            for sy in (-1, 1):
                c = cyl('rivetcut', mx + sx * (POCKET_H - 3.2), my + sy * (POCKET_H - 3.2), 2.0, zc + POCKET_D - 1.0, zc + POCKET_D + 0.01, 12, 'pocket')
                boolean(hous, c, 'DIFFERENCE')
    parts.append(sock)
    zf = zc + POCKET_D                                   # pocket floor
    # floor liner (dark) so the pocket reads as a recess, then the tab and its contacts
    parts.append(box('pocketfloor', mx - POCKET_H + 0.3, mx + POCKET_H - 0.3, my - POCKET_H + 0.3, my + POCKET_H - 0.3, zf - 0.15, zf + 0.05, 'pocket'))
    parts.append(prism('tabbase', rrect(mx - TAB_W - 1.6, mx + TAB_W + 1.6, my - TAB_T - 1.4, my + TAB_T + 1.4, 0.8, c3), zf - 1.4, zf + 0.1,
                       'socket', 0.3, 1 if hq else 0))
    tz1 = zc - TAB_OUT
    parts.append(prism('tab', rrect(mx - TAB_W, mx + TAB_W, my - TAB_T, my + TAB_T, 0.4, 1), tz1 + 0.6, zf - 1.3, 'tab'))
    parts.append(prism('tabtip', rrect(mx - TAB_W + 0.4, mx + TAB_W - 0.4, my - TAB_T * 0.7, my + TAB_T * 0.7, 0.3, 1), tz1, tz1 + 0.7, 'tab'))
    nct = 8 if hq else 4; pitch = 2 * (TAB_W - 1.4) / nct
    for k in range(nct):
        cx0 = mx - TAB_W + 1.4 + k * pitch + 0.25
        for sy in (-1, 1):
            y0, y1 = sorted((my + sy * TAB_T, my + sy * (TAB_T + 0.12)))
            parts.append(box('contact', cx0, cx0 + pitch - 0.5, y0, y1, tz1 + 0.9, tz1 + 4.4, 'contact'))
    meta_mount = dict(centre=(mx, my), pocket_half=POCKET_H, pocket_floor_z=zf, tab_half_w=TAB_W, tab_half_t=TAB_T, tab_tip_z=tz1, cover_z=zc)
    # tall tapered keycaps
    for i in range(9):
        cx, cy = key_centre(i); h = KEYB / 2
        parts.append(prism('key%d' % (i + 1), rrect(cx - h, cx + h, cy - h, cy + h, 1.8, P['key_corner']), KEY_Z0, KEY_Z1, 'key',
                           1.5, P['key_bevel'], top_scale=KEYT / KEYB, centre=(cx, cy)))
    # LED windows
    for i in range(10):
        cx, cy = led_centre(i)
        parts.append(box('led%d' % i, cx - LED_W / 2, cx + LED_W / 2, cy - LED_H / 2, cy + LED_H / 2, LEDSLOT[4] - 0.2, LED_Z,
                         'led_on' if i in LEDS_ON else 'led_off'))
    # rocker: collar frame in the recess + big glossy black button with a bevelled, tilted face
    fr = prism('collar', rrect(bxc - 6.4, bxc + 6.4, byc - 6.4, byc + 6.4, 1.2, c3), -1.6, 0.6, 'collar', 0.5, max(1, P['sb']))
    boolean(fr, prism('collar_in', rrect(bxc - 5.0, bxc + 5.0, byc - 5.0, byc + 5.0, 0.8, c3), -1.0, 3, 'collar'), 'DIFFERENCE')
    parts.append(fr)
    b = prism('button', rrect(bxc - 4.5, bxc + 4.5, byc - 4.5, byc + 4.5, 1.0, c3), -2.4, 4.0, 'btn', 1.6, P['key_bevel'],
              top_scale=0.92, centre=BTN_C)
    b.data.transform(Matrix.Translation((bxc, byc, 0)) @ Matrix.Rotation(math.radians(-7), 4, 'Y') @ Matrix.Translation((-bxc, -byc, 0)))
    parts.append(b)
    # toggle switch on the lower-left cheek: washer, hex nut, threaded bushing, bat lever
    tx, ty = TOGGLE_C; z0 = CHEEK_Z
    parts.append(lathe('washer', [(6.9, z0 - 0.3), (7.0, z0 + 0.45), (6.6, z0 + 0.7), (0, z0 + 0.7)], P['lathe'], 'metal', tx, ty))
    parts.append(cyl('nut', tx, ty, 5.6, z0 + 0.6, z0 + 3.4, 6, 'metal', 0.55, 2 if hq else 0, rot=math.pi / 6))
    if P['threads']:
        prof = [(3.35, z0 + 3.3)]
        zz = z0 + 3.4
        for k in range(7): prof += [(3.35, zz), (3.0, zz + 0.33), (3.35, zz + 0.66)]; zz += 0.66
        prof += [(3.1, zz + 0.2), (2.4, zz + 0.45), (0, zz + 0.45)]
    else:
        zz = z0 + 8.0; prof = [(3.2, z0 + 3.3), (3.2, zz), (2.4, zz + 0.4), (0, zz + 0.4)]
    parts.append(lathe('bushing', prof, P['lathe'], 'metal', tx, ty))
    pivot = zz + 0.1
    bat = [(0, 0), (1.55, 0.05), (1.35, 1.2), (1.25, 3.0), (1.45, 6.0), (1.95, 9.0), (2.0, 9.6), (1.6, 10.3), (0, 10.5)] if hq else \
          [(0, 0), (1.4, 0.0), (1.9, 9.0), (1.2, 10.2), (0, 10.4)]
    lev = lathe('lever', [(r, z) for r, z in bat], max(8, P['lathe'] // 2), 'lever')
    lev.data.transform(Matrix.Translation((tx, ty, pivot)) @ Euler((math.radians(-40), 0, math.radians(25)), 'XYZ').to_matrix().to_4x4())
    parts.append(lev)
    # dome lamps: thick protruding black bezels + ruby hemispheres
    for nm, (dx, dy) in (('ur', DOME_UR), ('lr', DOME_LR)):
        zb = CHEEK_Z if nm == 'lr' else 0.0
        bz = [(6.2, zb - 0.4), (6.2, zb + 2.0), (5.9, zb + 2.7), (5.3, zb + 3.0), (4.7, zb + 2.8), (4.45, zb + 2.2), (0, zb + 2.2)]
        if not hq: bz = [(6.2, zb - 0.4), (6.2, zb + 2.4), (5.2, zb + 3.0), (4.5, zb + 2.2), (0, zb + 2.2)]
        parts.append(lathe('dbez_' + nm, bz, P['cyl'], 'domebezel', dx, dy))
        R = DOME_R; n = P['dome_rings']; base = zb + DOME_Z + 0.4
        prof = [(R * math.cos(math.pi / 2 * k / n), base + R * math.sin(math.pi / 2 * k / n)) for k in range(n)] + [(0, base + R)]
        parts.append(lathe('dome_' + nm, [(R * 0.98, base - 0.8)] + prof, P['lathe'], 'dome', dx, dy))
    meta = dict(dome_base={'ur': DOME_Z + 0.4, 'lr': CHEEK_Z + DOME_Z + 0.4}, mount=meta_mount)
    return parts, meta

def extract(parts):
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

KEY_TEX = 64; KEY_CELL = KEY_TEX / 3.0
def key_cell_uv(digit):
    r, c = divmod(digit - 1, 3); m = 0.6
    x0 = c * KEY_CELL + m; x1 = (c + 1) * KEY_CELL - m; y0 = r * KEY_CELL + m; y1 = (r + 1) * KEY_CELL - m
    return x0 / KEY_TEX, 1 - y1 / KEY_TEX, x1 / KEY_TEX, 1 - y0 / KEY_TEX

# own squared-rounded industrial digit glyphs (unit box, y down), drawn as stroked polylines
GLYPH = {1: [[(0.18, 0.20), (0.56, 0.0), (0.56, 1.0)]],
         2: [[(0.0, 0.0), (1.0, 0.0), (1.0, 0.5), (0.0, 0.5), (0.0, 1.0), (1.0, 1.0)]],
         3: [[(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)], [(0.25, 0.48), (1.0, 0.48)]],
         4: [[(0.72, 0.0), (0.0, 0.66), (1.0, 0.66)], [(0.76, 0.36), (0.76, 1.0)]],
         5: [[(1.0, 0.0), (0.0, 0.0), (0.0, 0.47), (1.0, 0.47), (1.0, 1.0), (0.0, 1.0)]],
         6: [[(1.0, 0.0), (0.0, 0.0), (0.0, 1.0), (1.0, 1.0), (1.0, 0.5), (0.0, 0.5)]],
         7: [[(0.0, 0.0), (1.0, 0.0), (0.38, 1.0)]],
         8: [[(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0), (0.0, 0.0), (0.5, 0.0)], [(0.0, 0.48), (1.0, 0.48)]],
         9: [[(0.0, 1.0), (1.0, 1.0), (1.0, 0.0), (0.0, 0.0), (0.0, 0.5), (1.0, 0.5)]]}

def make_keys():
    SS = 16; S = KEY_TEX * SS; img = Image.new('RGB', (S, S), (70, 70, 72)); d = ImageDraw.Draw(img)
    for dg in range(1, 10):
        u0, v0, u1, v1 = key_cell_uv(dg); x0, x1 = u0 * S, u1 * S; y0, y1 = (1 - v1) * S, (1 - v0) * S
        w = x1 - x0; e = w * (1.5 / KEYT)                                   # bevel band of the key top
        d.rectangle([x0, y0, x1, y1], fill=(212, 213, 206))
        d.polygon([(x0, y0), (x1, y0), (x1 - e, y0 + e), (x0 + e, y0 + e), (x0 + e, y1 - e), (x0, y1)], fill=(234, 235, 229))
        d.polygon([(x1, y1), (x0, y1), (x0 + e, y1 - e), (x1 - e, y1 - e), (x1 - e, y0 + e), (x1, y0)], fill=(168, 169, 163))
        d.rectangle([x0 + e, y0 + e, x1 - e, y1 - e], fill=(216, 217, 210))
        gh = w * 0.50; gw = gh * 0.56; cx, cy = (x0 + x1) / 2, (y0 + y1) / 2; sw = gh * 0.15
        for line in GLYPH[dg]:
            pts = [(cx + (px - 0.5) * gw, cy + (py - 0.5) * gh) for px, py in line]
            pts = round_poly(pts, gh * 0.16, 6, closed=False)
            d.line(pts, fill=(26, 27, 30), width=int(sw), joint='curve')
            for p in (pts[0], pts[-1]): d.ellipse([p[0] - sw * 0.35, p[1] - sw * 0.35, p[0] + sw * 0.35, p[1] + sw * 0.35], fill=(26, 27, 30))
    return quant(img.resize((KEY_TEX, KEY_TEX), Image.LANCZOS))

def make_tex(name, S):
    rng = np.random.default_rng(11); y, x = (np.mgrid[0:S, 0:S] + 0.5) / S
    if name == 'body':      # bead-blasted matte grain
        g = 0.93 + 0.035 * rng.standard_normal((S, S)).clip(-1.8, 1.8); L = np.stack([g, g, g * 1.01], -1)
    elif name == 'metal':
        st = rng.standard_normal(S)[:, None] * np.ones((1, S))
        g = 0.88 + 0.07 * st.clip(-1.5, 1.5) + 0.02 * rng.standard_normal((S, S)); L = np.stack([g, g, g * 1.02], -1)
    elif name == 'led':     # glassy window: inner bevel glow + small reflection
        ex = np.minimum(x, 1 - x) * 2; ey = np.minimum(y, 1 - y) * 2; e = np.clip(np.minimum(ex, ey) / 0.30, 0, 1)
        hl = np.exp(-(((x - 0.30) ** 2) / 0.01 + ((y - 0.25) ** 2) / 0.004))
        g = np.clip(0.62 + 0.38 * e ** 0.7 + 0.5 * hl, 0, 1); L = np.stack([g] * 3, -1)
    elif name == 'dome':
        r = np.hypot(x - 0.5, y - 0.5) / 0.5
        hl = np.exp(-(((x - 0.37) ** 2 + (y - 0.33) ** 2) / 0.006))
        g = np.clip(0.80 + 0.20 * np.clip(1 - r, 0, 1) ** 0.5, 0, 1)
        L = np.stack([np.clip(g + hl, 0, 1), np.clip(g * 0.9 + 1.2 * hl, 0, 1), np.clip(g * 0.9 + 1.2 * hl, 0, 1)], -1)
    return quant(Image.fromarray((np.clip(L, 0, 1) * 255).astype(np.uint8)))

TEXFILES = dict(body=('dec_body', 64), keys=('dec_keys', 64), metal=('dec_metal', 32), led=('dec_led', 32), dome=('dec_dome', 32))
def write_textures():
    info = {}
    for t, (nm, S) in TEXFILES.items():
        im = make_keys() if t == 'keys' else make_tex(t, S); p = OUT + nm + '.bmp'; im.save(p, format='BMP')
        info[nm] = dict(size=os.path.getsize(p), w=im.width, h=im.height, colours=len(set(map(tuple, np.asarray(im).reshape(-1, 3)))))
    Image.open(OUT + 'dec_keys.bmp').resize((512, 512), Image.NEAREST).save(os.path.join(HERE, 'keys_zoom.png'))
    return info

# ---------------------------------------------------- baked light (vcol) ---
LDIR = np.array([-0.45, 0.60, 1.0]); LDIR /= np.linalg.norm(LDIR)
VDIR = np.array([-0.35, 0.30, 1.0]); VDIR /= np.linalg.norm(VDIR)
HV = LDIR + VDIR; HV /= np.linalg.norm(HV)
ENV_UP = np.array([-0.30, 0.60, 0.75]); ENV_UP /= np.linalg.norm(ENV_UP)
GLOSS = dict(contact=(0.70, 40), btn=(0.55, 36), lever=(0.40, 24), domebezel=(0.30, 20), dome=(0.95, 70), led_off=(0.25, 30), key=(0.10, 10))
def shade(tag, N, ao):
    base = np.array(COL[tag]); lam = np.clip(N @ LDIR, 0, 1); a = ao[:, None]
    if tag == 'led_on':
        return np.clip(base[None, :] * (0.92 + 0.08 * lam)[:, None], 0, 1)
    if tag in ('metal', 'screw'):      # chrome: dark reflections vs bright sky band + hot highlight
        R = 2 * (N @ VDIR)[:, None] * N - VDIR[None, :]
        env = np.clip(((R @ ENV_UP) + 0.05) / 0.55, 0, 1) ** 1.4
        sp = np.clip(N @ HV, 0, 1) ** 60
        c = (0.10 + 0.85 * env[:, None] + 0.6 * sp[:, None]) * base[None, :]
        return np.clip(c * (0.55 + 0.45 * a), 0, 1)
    if tag == 'key': k = 0.74 + 0.26 * lam; aof = 0.62 + 0.38 * a
    else: k = 0.60 + 0.55 * lam; aof = 0.52 + 0.48 * a
    ks, p = GLOSS.get(tag, (0.05, 8))
    sp = np.clip(N @ HV, 0, 1) ** p
    spc = np.array([1.0, 0.80, 0.80]) if tag == 'dome' else np.ones(3)
    c = base[None, :] * k[:, None] * aof + ks * sp[:, None] * spc[None, :] * (0.5 + 0.5 * a)
    return np.clip(c, 0, 1)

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

UV_REPEAT = 25.0
def uvs(tag, P, fn, part):
    mode = TEX.get(tag, ('body', 'box'))[1]
    if mode == 'key':
        dg = int(part[3:]); cx, cy = key_centre(dg - 1); u0, v0, u1, v1 = key_cell_uv(dg); h = KEYT / 2
        u = u0 + (np.clip(P[:, 0], cx - h, cx + h) - (cx - h)) / KEYT * (u1 - u0)
        v = v0 + (np.clip(P[:, 1], cy - h, cy + h) - (cy - h)) / KEYT * (v1 - v0)
        if abs(fn[2]) < 0.5: u = np.clip(u, u0 + 0.01, u1 - 0.01); v = np.clip(v, v0 + 0.01, v1 - 0.01)
        return np.stack([u, v], -1)
    if mode == 'led':
        cx, cy = led_centre(int(part[3:]))
        return np.stack([np.clip((P[:, 0] - cx) / LED_W + 0.5, 0, 1), np.clip((P[:, 1] - cy) / LED_H + 0.5, 0, 1)], -1)
    if mode == 'dome':
        c = DOME_UR if part.endswith('ur') else DOME_LR
        return np.stack([np.clip((P[:, 0] - c[0]) / (2 * DOME_R) + 0.5, 0, 1), np.clip((P[:, 1] - c[1]) / (2 * DOME_R) + 0.5, 0, 1)], -1)
    ax = int(np.argmax(np.abs(fn))); i, j = ((1, 2), (0, 2), (0, 1))[ax]
    return np.stack([P[:, i] / UV_REPEAT, P[:, j] / UV_REPEAT], -1)

# ------------------------------------------------------------------ write ---
def to_held(P): return np.stack([P[..., 0] * SH, P[..., 2] * SH + HELD_FACE_Y, -P[..., 1] * SH], -1)
def to_world(P): return np.stack([P[..., 0] * SW + WORLD_C[0], -(P[..., 2] - ZC) * SW + WORLD_C[1], P[..., 1] * SW + WORLD_C[2]], -1)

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
def write_obj(kind, q, tris, norms, aos, meta):
    held = kind == 'held'; X = to_held if held else to_world
    base = ('doordecoder' if held else 'chrdoordecoder') + ('_hq' if q == 'hq' else '')
    secs = HELD_SEC if held else WORLD_SEC; g_of = {t: g for g, ts in GROUPS for t in ts}
    verts, vts, vindex, tindex, by_sec = [], [], {}, {}, {}
    for (tag, P, part), (N, fn), ao in zip(tris, norms, aos):
        if held and tag == 'screw': continue   # never seen in first person; without Z they would paint over the face
        g = g_of[tag]; M = X(P); C = shade(tag, N, ao); UV = uvs(tag, P, fn, part); f = []
        for k in range(3):
            kp = tuple(np.round(M[k], 4)); kc = tuple(np.round(C[k], 3)); kt = tuple(np.round(UV[k], 5))
            if (kp, kc) not in vindex: vindex[(kp, kc)] = len(verts) + 1; verts.append((kp, kc))
            if kt not in tindex: tindex[kt] = len(vts) + 1; vts.append(kt)
            f.append((vindex[(kp, kc)], tindex[kt]))
        by_sec.setdefault(secs[g], []).append((f, M.mean(0), g))
    path = OUT + base + '.obj'; stats = dict(file=base + '.obj', kind=kind, quality=q, tris=0, sections={})
    with open(path, 'w', newline='\n') as fo:
        fo.write(f'# Project Midas - new door decoder v3 (handheld keypad decoder), {q.upper()}, '
                 + ('held/first-person (GdoordecoderZ)\n' if held else 'world/pickup (PchrdoordecoderZ, DLCOLLISION)\n'))
        fo.write('# generated by facility_end/doordecoder_model/build_decoder.py - original procedural geometry, no ROM geometry/textures - private, do not commit\n')
        if held:
            fo.write('# axes: keypad face +Y (towards the viewer), device top -Z, right +X (stock GdoordecoderZ orientation)\n')
            fo.write('# sections address the SECONDARY DL (14 ROM sections; sec1 = cull-back state) - the Primary keeps only its state\n')
            fo.write('#@dl secondary\n')
        else:
            fo.write('# axes: keypad face -Y, device top +Z, right +X (stock PchrdoordecoderZ orientation); ROM Primary sec0..6 only\n')
        for (p, c) in verts: fo.write('v %.4f %.4f %.4f %.3f %.3f %.3f\n' % (p + c))
        for t in vts: fo.write('vt %.5f %.5f\n' % t)
        for sec in sorted(by_sec):
            fl = by_sec[sec]; g = fl[0][2]
            if held: fl.sort(key=lambda e: float(e[1] @ HELD_VIEW))
            opt = ' base=1' if held and sec >= HELD_NROM else ''
            fo.write(f'usemtl sec{sec}_vcol tex={TEXFILES[GROUP_TEX[g]][0]} wrap={GROUP_WRAP[g]}{opt}\n')
            for f, _, _ in fl: fo.write('f ' + ' '.join(f'{a}/{b}' for a, b in f) + '\n')
            stats['sections'][f'sec{sec}'] = dict(group=g, tags=dict(GROUPS)[g], tris=len(fl), tex=TEXFILES[GROUP_TEX[g]][0],
                                                  wrap=GROUP_WRAP[g], base=(1 if opt else None), loads=sim_loads([tuple(f) for f, _, _ in fl]))
            stats['tris'] += len(fl)
    A = np.array([p for p, c in verts])
    stats.update(size=os.path.getsize(path), v=len(verts), vt=len(vts), bbox=[A.min(0).round(3).tolist(), A.max(0).round(3).tolist()])
    s = SH if held else SW; face_n = [0, 1, 0] if held else [0, -1, 0]
    def tp(x, y, z): return X(np.array([x, y, z], float)).round(3).tolist()
    stats['axes'] = dict(face_normal=face_n, device_up=[0, 0, -1] if held else [0, 0, 1], device_right=[1, 0, 0], scale=s)
    leds = []
    for i in range(10):
        cx, cy = led_centre(i); a = tp(cx - LED_W / 2, cy - LED_H / 2, LED_Z); b = tp(cx + LED_W / 2, cy + LED_H / 2, LED_Z)
        leds.append(dict(index=i, on_by_default=i in LEDS_ON, centre=tp(cx, cy, LED_Z), size_x=round(LED_W * s, 3), size_up=round(LED_H * s, 3),
                         normal=face_n, rect_min=np.minimum(a, b).tolist(), rect_max=np.maximum(a, b).tolist(),
                         vcol_on=list(COL['led_on']), vcol_off=list(COL['led_off'])))
    stats['leds'] = leds
    stats['domes'] = [dict(name=nm, centre_base=tp(*c, meta['dome_base'][k]), apex=tp(*c, meta['dome_base'][k] + DOME_R), radius=round(DOME_R * s, 3),
                           bezel_radius=round(6.2 * s, 3), normal=face_n) for nm, k, c in (('upper_right', 'ur', DOME_UR), ('lower_right', 'lr', DOME_LR))]
    stats['keys'] = [dict(digit=i + 1, top_centre=tp(*key_centre(i), KEY_Z1), top_size=round(KEYT * s, 3)) for i in range(9)]
    mt = meta['mount']; mcx, mcy = mt['centre']
    stats['rear_mount'] = dict(note='socket pocket seats over the Facility door reader plate; card-edge tab enters its horizontal slot',
                               pocket_centre_floor=tp(mcx, mcy, mt['pocket_floor_z']), pocket_size=round(2 * mt['pocket_half'] * s, 3),
                               tab_tip_centre=tp(mcx, mcy, mt['tab_tip_z']), tab_width=round(2 * mt['tab_half_w'] * s, 3),
                               tab_thickness=round(2 * mt['tab_half_t'] * s, 3), back_normal=[-x for x in face_n],
                               cover_face=tp(mcx, mcy, mt['cover_z']))
    stats['toggle'] = dict(centre_base=tp(*TOGGLE_C, CHEEK_Z)); stats['square_button'] = dict(centre_top=tp(*BTN_C, 4.0))
    return stats

def main():
    st0 = os.path.join(HERE, 'stock_measure.json')
    report = dict(version='v3', textures=write_textures(), models=[])
    for q in ('hq', 'lq'):
        parts, meta = build(q); bpy.context.view_layer.update(); tris = extract(parts); norms = vnormals(tris)
        aos = bake_ao(tris, norms, Q[q]['ao'])
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, f'doordecoder_{q}.blend'))
        tags = {}
        for t, _, _ in tris: tags[t] = tags.get(t, 0) + 1
        print(q, 'tris by tag', tags)
        for kind in ('world', 'held'):
            st = write_obj(kind, q, tris, norms, aos, meta); report['models'].append(st)
            print('wrote', st['file'], st['tris'], 'tris', st['v'], 'v', st['bbox'])
    if os.path.exists(st0):
        s = json.load(open(st0))
        report['stock'] = {k: dict(vertices=v['vertices'], bbox=v['bbox_all_verts'],
                                   dls={d: [dict(sec=x['sec'], tex=x.get('tex'), tris=x['tris'], geom_mode=x.get('geom_mode')) for x in L] for d, L in v['dls'].items()})
                           for k, v in s.items()}
    json.dump(report, open(OUT + '../../export_report.json', 'w'), indent=1)

if __name__ == '__main__':
    main()
