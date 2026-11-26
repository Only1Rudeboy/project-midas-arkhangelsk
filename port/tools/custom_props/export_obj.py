"""
export_obj.py - Project Midas: in-game OBJ/BMP export of the NEW Remote Mine and
Timed Mine (HQ + LQ, world/pickup + held) for port/src/port_models.c.

Run (box, Blender 5.3 as the bpy module):
    cd /workspace/midas/facility_end/remotemine_film && python3 export_obj.py [--keep-aspect]

Geometry source: the 3D-printable remote-mine replica STLs in src/MINE/STL
("3D Printed Goldeneye 007 Remote Mine", shaneblomberg, CC BY-NC-SA 4.0) plus
the procedural dish/button/LED/countdown-ring parts of v2.py (HQ) and n64.py
(LQ). NO stock (ROM) geometry or textures are used; the stock models only give
the target bounding boxes below (measured read-only from the extracted assets).

port_models.c rules this follows:
  * v x y z r g b  in N64 model units; every section is "_vcol" because the four
    stock DLs draw with G_LIGHTING off (geometry mode 0x2000 = cull back only, all
    stock vertex colours white): colour = BMP texel x vertex colour, so the
    material colour and a soft baked light live in the vertex colours.
  * vt u v, 0..1 = once across the BMP; BMPs: 24-bit uncompressed, power-of-two,
    <= 16 colours (CI4) so 64x64 fits TMEM (CI8 would be <= 2048 texels).
  * usemtl secN_vcol tex=<bmp> wrap=wrap|clamp [base=K]; N < ROM section count
    reuses that ROM section's state, N >= count needs base=K (copies its state).
  * World models (PchrremotemineZ: sec0 tex945 tile, sec1 tex941 tile;
    PchrtimedmineZ: sec0 945, sec1 940, sec2 778 = LOD mipmap -> left EMPTY):
    sec0 = bottom shell, sec1 = top shell, sec2../sec3.. = extras with base=0 (self-contained tile state).
  * Held models: GremotemineZ has an EMPTY Primary DL and GtimedmineZ keeps
    most geometry in its Secondary DL, which port_models.c does not handle yet
    (it only rebuilds Primary). The held OBJs address the SECONDARY DL sections
    (sec0 BELL, sec1 945 tile, sec2 946/943 mip) -> sec1 + sec3.. base=1, ready
    for a Secondary-DL extension (see report).
"""
import os, sys, math, json
import numpy as np, bpy, bmesh, trimesh
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
STL = os.path.join(HERE, 'src/MINE/STL/')
OUT = '/workspace/midas/mine_models_export/Data/Models/'
KEEP_ASPECT = '--keep-aspect' in sys.argv
os.makedirs(OUT, exist_ok=True)

# Stock bounding boxes (model units, measured from the extracted assets, read-only)
TARGET = {
    ('remote', 'world'): ((-74, 72), (-15, 18), (-73, 73)),
    ('timed',  'world'): ((-74, 72), (-14, 19), (-73, 73)),
    ('remote', 'held'):  ((-43, 43), (-9, 9), (-43, 43)),
    ('timed',  'held'):  ((-41, 41), (-9, 9), (-41, 41)),
    ('prox',   'world'): ((-74, 72), (-14, 20), (-73, 73)),   # PchrproximitymineZ
    ('prox',   'held'):  ((-43, 43), (-9, 9), (-43, 43)),     # GproximitymineZ (Secondary DL, as GremotemineZ)
}
FILES = {('remote', 'world'): 'chrremotemine', ('timed', 'world'): 'chrtimedmine',
         ('remote', 'held'): 'remotemine', ('timed', 'held'): 'timedmine',
         ('prox', 'world'): 'chrproximitymine', ('prox', 'held'): 'proximitymine'}
NAMES = dict(remote='Remote', timed='Timed', prox='Proximity')

TZ = 6.0                      # top shell lift (as v2.py / n64.py)
LEDPOS = [(0, 44.3), (-19.4, 40.1), (19.2, 40.1), (0, -44.3), (-19.4, -40.1), (19.2, -40.1)]
LED_ORDER = [4, 1, 0, 2, 5, 3]  # chase order used by the preview film (v2/n64 anim)

# sRGB vertex colours (v2.py linear material colours converted)
# Rudi 26.11.2026: "die minen muessen durchgehend das duenklere grau haben" - the whole body
# (shell, pads, dish, LED bezels / ring rims) in the darker base grey; only the orange button,
# the dark hole / ring well and the red LEDs stand out.
BODY = (0.20, 0.20, 0.21)
COL = dict(base=BODY, shell=BODY, pad=BODY,
           dish=BODY, chrome=BODY, button=(0.96, 0.36, 0.10),
           hole=(0.08, 0.08, 0.08), led=(0.42, 0.08, 0.07), ringbase=(0.12, 0.12, 0.13),
           ringseg=(0.16, 0.16, 0.17),
           # proximity mine (T-4): a smoked red sensor dome in place of the button and eight
           # dark amber sensor windows around it; port_mineprops.c lights them when thrown
           lens=(0.17, 0.05, 0.05), win=(0.13, 0.10, 0.06))
# tag -> (texture, wrap, uv mode)
TEX = dict(base=('plastic', 'wrap', 'box'), shell=('plastic', 'wrap', 'box'), pad=('rubber', 'wrap', 'box'),
           dish=('metal', 'wrap', 'box'), chrome=('metal', 'wrap', 'box'), button=('button', 'clamp', 'radial'),
           hole=('plastic', 'wrap', 'box'), led=('led', 'clamp', 'radial'), ringbase=('metal', 'wrap', 'box'),
           ringseg=('metal', 'wrap', 'box'), lens=('led', 'clamp', 'radial'), win=('plastic', 'wrap', 'box'))
EXTRA_ORDER = ['pad', 'dish', 'hole', 'button', 'chrome', 'led', 'ringbase', 'ringseg', 'lens', 'win']
# timed mine countdown ring (Rudi t175u): 30 segments in HQ and LQ, one per fuse tick
# (port_mineprops.c kRing*: same start / pitch / width)
RING_N, RING_PITCH, RING_WIDTH, RING_START = 30, 12.0, 8.4, 1.8
# proximity mine sensor windows: STL angle (clockwise from +y), radius, tangential x radial size, height
PROX_WIN_N, PROX_WIN_R, PROX_WIN_T, PROX_WIN_D, PROX_WIN_H = 8, 17.0, 5.6, 3.6, 1.3
PROX_DOME_R, PROX_DOME_H = 10.4, 6.2
UV_REPEAT_MM = 25.0

tm_top = trimesh.load(STL + 'Top_Shell.STL')
def surf(x, y):
    """top shell surface z (assembled, incl. TZ) and its normal at (x, y); None in the dish hole"""
    loc, _, tri = tm_top.ray.intersects_location([[x, y, 80]], [[0, 0, -1]])
    if not len(loc): return None, None
    i = int(np.argmax(loc[:, 2])); return loc[i, 2] + TZ, tm_top.face_normals[tri[i]]

ZC = 37.0  # surf_z(0,0) is None (hole) -> the scripts' fallback 37

# ------------------------------------------------------------------ build ---
def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)

PARTS = []   # (object, tag, radial centre (x,y) or None, radial radius)
def add(o, tag, rc=None, rr=1.0):
    PARTS.append((o, tag, rc, rr)); return o

def stl(name, tris, loc=(0, 0, 0), rot=(0, 0, 0), fill=False):
    bpy.ops.wm.stl_import(filepath=STL + name); o = bpy.context.selected_objects[0]
    o.location = loc; o.rotation_euler = rot
    if fill:
        sys.path.insert(0, HERE); import fillholes; fillholes.fill(o)
    if tris and tris < len(o.data.polygons):
        m = o.modifiers.new('d', 'DECIMATE'); m.ratio = tris / len(o.data.polygons)
    return o

def prim(op, **kw):
    op(**kw); return bpy.context.object

def arc(a0, a1, r0, r1, z, h, steps_deg):
    """ring sector, angles clockwise from 12 o'clock (+y) as in v2.py"""
    me = bpy.data.meshes.new('arc'); o = bpy.data.objects.new('arc', me); bpy.context.collection.objects.link(o)
    bm = bmesh.new(); n = max(1, int(math.ceil((a1 - a0) / steps_deg))); rows = []
    for i in range(n + 1):
        a = math.radians(a0 + (a1 - a0) * i / n); dx, dy = math.sin(a), math.cos(a)
        rows.append([bm.verts.new((dx * r, dy * r, z + zz)) for r in (r0, r1) for zz in (0, h)])
    for i in range(n):
        A, B = rows[i], rows[i + 1]
        bm.faces.new((A[1], A[3], B[3], B[1])); bm.faces.new((A[0], B[0], B[2], A[2]))
        bm.faces.new((A[0], A[1], B[1], B[0])); bm.faces.new((A[2], B[2], B[3], A[3]))
    bm.faces.new((rows[0][0], rows[0][2], rows[0][3], rows[0][1])); bm.faces.new((rows[-1][0], rows[-1][1], rows[-1][3], rows[-1][2]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:]); bm.to_mesh(me); bm.free(); return o

def flatseg(a0, a1, r0, r1, z):
    """one flat ring-sector quad facing +z (LQ, as n64.py)"""
    vs = []
    for r in (r0, r1):
        for a in (a0, a1): vs.append((r * math.sin(math.radians(a)), r * math.cos(math.radians(a)), z))
    me = bpy.data.meshes.new('seg'); me.from_pydata(vs, [], [(0, 2, 3, 1)]); me.update()
    o = bpy.data.objects.new('seg', me); bpy.context.collection.objects.link(o)
    bm = bmesh.new(); bm.from_mesh(me)
    for f in bm.faces:
        if f.normal.z < 0: f.normal_flip()
    bm.to_mesh(me); bm.free(); return o

def build(variant, q):
    """returns metadata (LEDs, ring) in assembled STL space (mm, z up)"""
    reset(); PARTS.clear(); hq = q == 'hq'; meta = {}
    B = dict(hq=dict(bot=2400, hatch=120, top=3600, pad=700), lq=dict(bot=330, hatch=12, top=300, pad=90))[q]
    if variant in ('timed', 'prox') and q == 'lq': B = dict(bot=300, hatch=12, top=240, pad=80)
    add(stl('Bottom_Shell.STL', B['bot']), 'base')
    add(stl('Battery_Hatch.STL', B['hatch']), 'base')          # flush in the bottom opening (not hanging below)
    add(stl('Top_Shell.STL', B['top'], loc=(0, 0, TZ), fill=(variant in ('timed', 'prox'))), 'shell')
    PZ = 30.0 if hq else 32.6
    for s in (-1, 1):
        add(stl('Grippy_Pad.STL', B['pad'], loc=(s * 35.5, 0, PZ), rot=(0, 0, math.pi if s > 0 else 0)), 'pad')
    zc = ZC
    d = prim(bpy.ops.mesh.primitive_cube_add, size=1, location=(0, 0, zc - 4.3)); d.scale = (46, 46, 8)
    bpy.ops.object.transform_apply(scale=True)
    m = d.modifiers.new('b', 'BEVEL'); m.width = 7; m.segments = 4 if hq else 2; m.limit_method = 'NONE'
    add(d, 'dish')
    seg = 32 if hq else 12
    if variant == 'prox':
        return build_prox(meta, hq, zc, seg)
    add(prim(bpy.ops.mesh.primitive_cylinder_add, radius=9.4, depth=1.5, vertices=seg, location=(0, 0, zc + 0.6)), 'hole')
    b = prim(bpy.ops.mesh.primitive_cylinder_add, radius=7.5, depth=9, vertices=seg, location=(0, 0, zc + 3.2))
    if hq:
        m = b.modifiers.new('b', 'BEVEL'); m.width = 0.5; m.segments = 2
    add(b, 'button', (0, 0), 7.5)
    meta['button'] = dict(centre=(0, 0, zc + 3.2), radius=7.5, top=zc + 7.7)
    if variant == 'remote':
        leds = []
        for i, (x, y) in enumerate(LEDPOS):
            zs = [surf(x + 5.8 * math.cos(a), y + 5.8 * math.sin(a))[0] for a in np.linspace(0, 2 * math.pi, 8, endpoint=False)]
            z = float(np.mean([v for v in zs if v is not None]))
            _, n = surf(x, y + (3.0 if y < 0 else -3.0))   # surface normal just inside the LED hole
            if hq:
                bz = prim(bpy.ops.mesh.primitive_cylinder_add, radius=4.7, depth=2.2, vertices=16, location=(x, y, z - 0.4))
                lr, lz = 3.1, z + 0.1
                sp = prim(bpy.ops.mesh.primitive_uv_sphere_add, radius=lr, segments=12, ring_count=6, location=(x, y, lz))
            else:
                z -= 0.3
                bz = prim(bpy.ops.mesh.primitive_cylinder_add, radius=4.7, depth=2.6, vertices=6, location=(x, y, z - 0.2))
                lr, lz = 3.3, z + 0.6
                sp = prim(bpy.ops.mesh.primitive_uv_sphere_add, radius=lr, segments=6, ring_count=3, location=(x, y, lz))
            add(bz, 'chrome'); add(sp, 'led', (x, y), lr)
            leds.append(dict(index=i, centre=(x, y, lz), radius=lr, bezel_radius=4.7,
                             surface_normal=[float(v) for v in (n if n is not None else (0, 0, 1))]))
        meta['leds'] = leds
    elif variant == 'timed':
        zr = zc + 0.3
        if hq:
            add(arc(0, 360, 12.0, 21.0, zr, 0.4, 5.0), 'ringbase')
            # Rudi (t175u): 30 countdown segments, one goes dark per tick (12 deg pitch, 3.6 deg gaps)
            for i in range(RING_N):
                add(arc(i * RING_PITCH + RING_START, i * RING_PITCH + RING_START + RING_WIDTH, 12.6, 20.6, zr + 0.4, 0.3, 3.0), 'ringseg')
            for R_ in (11.9, 21.7):
                add(prim(bpy.ops.mesh.primitive_torus_add, major_radius=R_, minor_radius=0.7, location=(0, 0, zr + 0.5),
                         major_segments=48, minor_segments=6), 'chrome')
            meta['ring'] = dict(centre=(0, 0, zr + 0.7), base_disc=(12.0, 21.0, zr, zr + 0.4), seg_inner=12.6, seg_outer=20.6,
                                segments=RING_N, seg_deg=RING_PITCH, seg_lit_deg=RING_WIDTH, seg_first_start_deg=RING_START, seg_off_top=zr + 0.7,
                                seg_lit_top=zr + 1.3)
        else:
            add(prim(bpy.ops.mesh.primitive_cylinder_add, radius=22.4, depth=0.8, vertices=24, location=(0, 0, zr - 0.1)), 'chrome')
            add(prim(bpy.ops.mesh.primitive_cylinder_add, radius=21.4, depth=1.0, vertices=24, location=(0, 0, zr)), 'ringbase')
            for i in range(RING_N):
                add(flatseg(i * RING_PITCH + RING_START, i * RING_PITCH + RING_START + RING_WIDTH, 12.6, 20.6, zr + 0.7), 'ringseg')
            add(prim(bpy.ops.mesh.primitive_cylinder_add, radius=12.2, depth=0.8, vertices=16, location=(0, 0, zr + 0.2)), 'chrome')
            add(prim(bpy.ops.mesh.primitive_cylinder_add, radius=10.6, depth=0.9, vertices=16, location=(0, 0, zr + 0.3)), 'hole')
            meta['ring'] = dict(centre=(0, 0, zr + 0.7), base_disc=(0.0, 21.4, zr - 0.5, zr + 0.5), seg_inner=12.6, seg_outer=20.6,
                                segments=RING_N, seg_deg=RING_PITCH, seg_lit_deg=RING_WIDTH, seg_first_start_deg=RING_START, seg_off_top=zr + 0.7,
                                seg_lit_top=zr + 0.7)
    return meta

def build_prox(meta, hq, zc, seg):
    """Proximity mine face (T-4): same shell / pads / dish as the remote and timed mines (one set),
    but a domed smoked sensor lens instead of the orange button, a body-grey bezel round it and
    eight small sensor windows on the dish - no button, no LEDs, no countdown ring."""
    zd = zc + 1.0                                                     # dome base plane
    add(prim(bpy.ops.mesh.primitive_cylinder_add, radius=12.6, depth=1.5, vertices=seg, location=(0, 0, zc + 0.6)), 'hole')
    d = prim(bpy.ops.mesh.primitive_uv_sphere_add, radius=PROX_DOME_R, segments=(32 if hq else 10), ring_count=(16 if hq else 6),
             location=(0, 0, zd))
    d.scale = (1, 1, PROX_DOME_H / PROX_DOME_R); bpy.ops.object.transform_apply(scale=True)
    add(d, 'lens', (0, 0), PROX_DOME_R)
    add(prim(bpy.ops.mesh.primitive_torus_add, major_radius=PROX_DOME_R + 1.0, minor_radius=1.0, location=(0, 0, zd + 0.3),
             major_segments=(48 if hq else 12), minor_segments=(6 if hq else 4)), 'chrome')
    wins = []
    for i in range(PROX_WIN_N):
        a = 22.5 + 360.0 / PROX_WIN_N * i; ar = math.radians(a)
        x, y = PROX_WIN_R * math.sin(ar), PROX_WIN_R * math.cos(ar)
        # frame (body grey) and the recessed window glass on top of the dish
        fr = prim(bpy.ops.mesh.primitive_cube_add, size=1, location=(x, y, zc + 0.2 + PROX_WIN_H * 0.5))
        fr.scale = (PROX_WIN_T + 1.6, PROX_WIN_D + 1.6, PROX_WIN_H); fr.rotation_euler = (0, 0, -ar)
        bpy.ops.object.transform_apply(scale=True, rotation=True)
        if hq:
            m = fr.modifiers.new('b', 'BEVEL'); m.width = 0.4; m.segments = 2; m.limit_method = 'NONE'
        add(fr, 'chrome')
        top = zc + 0.2 + PROX_WIN_H + 0.15
        g = prim(bpy.ops.mesh.primitive_cube_add, size=1, location=(x, y, top - 0.15))
        g.scale = (PROX_WIN_T, PROX_WIN_D, 0.3); g.rotation_euler = (0, 0, -ar)
        bpy.ops.object.transform_apply(scale=True, rotation=True)
        add(g, 'win')
        wins.append(dict(index=i, angle_stl_deg=a, centre=(x, y, top)))
    meta['prox'] = dict(dome_centre=(0, 0, zd), dome_r=PROX_DOME_R, dome_h=PROX_DOME_H, windows=wins,
                        win_t=PROX_WIN_T, win_d=PROX_WIN_D)
    return meta

# ---------------------------------------------------------------- extract ---
def extract():
    """triangles per tag in assembled STL space: list of (tag, P[n,3,3], Nc[n,3,3], rc, rr)"""
    dg = bpy.context.evaluated_depsgraph_get(); out = []
    for o, tag, rc, rr in PARTS:
        oe = o.evaluated_get(dg); me = oe.to_mesh(); me.calc_loop_triangles()
        mw = np.array(o.matrix_world)
        V = np.array([v.co for v in me.vertices]); V = V @ mw[:3, :3].T + mw[:3, 3]
        T = np.array([t.vertices[:] for t in me.loop_triangles], dtype=np.int64)
        oe.to_mesh_clear()
        if len(T) == 0: continue
        P = V[T]
        fn = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]); area = np.linalg.norm(fn, axis=1)
        keep = area > 1e-9; P, T, fn, area = P[keep], T[keep], fn[keep], area[keep]
        fnu = fn / area[:, None]
        # smooth-by-angle corner normals (40 deg), area weighted
        acc = {}
        for fi, tri in enumerate(T):
            for v in tri: acc.setdefault(int(v), []).append(fi)
        cos40 = math.cos(math.radians(40)); Nc = np.zeros_like(P)
        for fi, tri in enumerate(T):
            for k, v in enumerate(tri):
                fs = acc[int(v)]; w = fnu[fs] @ fnu[fi]; sel = [f for f, d in zip(fs, w) if d > cos40]
                n = (fn[sel]).sum(0); Nc[fi, k] = n / (np.linalg.norm(n) + 1e-12)
        out.append((tag, P, Nc, fnu, rc, rr))
    return out

# ------------------------------------------------------------- transform ---
def stl_to_model(p):
    """STL (x, y, z-up, mm) -> model axes (X=y_stl, Y=z_stl, Z=x_stl): +Y = button side, right-handed"""
    return p[..., [1, 2, 0]]

def fit(all_pts, key):
    tb = np.array(TARGET[key], dtype=float)
    mn, mx = all_pts.min(0), all_pts.max(0)
    s = (tb[:, 1] - tb[:, 0]) / (mx - mn)
    if KEEP_ASPECT:
        h = min(s[0], s[2]); s = np.array([h, h, h])
    off = tb[:, 0] - mn * s
    if KEEP_ASPECT:  # centre horizontally, bottom on the stock bottom
        off[0] = (tb[0, 0] + tb[0, 1]) / 2 - (mn[0] + mx[0]) / 2 * s[0]
        off[2] = (tb[2, 0] + tb[2, 1]) / 2 - (mn[2] + mx[2]) / 2 * s[2]
    return s, off

# ---------------------------------------------------------------- shading ---
LDIR = np.array([0.35, 1.0, 0.5]); LDIR /= np.linalg.norm(LDIR)
def shade(tag, n_model):
    base = np.array(COL[tag]); lam = np.clip(n_model @ LDIR, 0, 1)
    k = 0.60 + 0.40 * lam
    if tag in ('led', 'button', 'lens'): k = 0.80 + 0.20 * lam
    return np.clip(base[None, :] * k[:, None], 0, 1)

def uv_for(tag, P, fnu, rc, rr):
    mode = TEX[tag][2]
    if mode == 'radial':
        u = (P[..., 0] - rc[0]) / (2 * rr) + 0.5; v = (P[..., 1] - rc[1]) / (2 * rr) + 0.5
        return np.stack([np.clip(u, 0, 1), np.clip(v, 0, 1)], -1)
    ax = np.argmax(np.abs(fnu), axis=1); uv = np.zeros(P.shape[:2] + (2,))
    for a, (i, j) in enumerate(((1, 2), (0, 2), (0, 1))):
        sel = ax == a; uv[sel, :, 0] = P[sel][:, :, i] / UV_REPEAT_MM; uv[sel, :, 1] = P[sel][:, :, j] / UV_REPEAT_MM
    return uv

# ---------------------------------------------------------------- texture ---
def quant16(img):
    """<= 16 colours after RGBA5551 rounding (CI4 so 64x64 fits TMEM)"""
    a = np.asarray(img.convert('RGB')).astype(np.float32)
    a = np.round(a / 255 * 31) / 31 * 255
    im = Image.fromarray(a.astype(np.uint8)).quantize(colors=16, method=Image.Quantize.MEDIANCUT).convert('RGB')
    a = np.asarray(im).astype(np.float32); a = np.round(a / 255 * 31) / 31 * 255
    return Image.fromarray(a.astype(np.uint8))

def make_tex(name, S):
    rng = np.random.default_rng(7); y, x = np.mgrid[0:S, 0:S] / S
    if name == 'plastic':
        g = 0.90 + 0.06 * rng.standard_normal((S, S)).clip(-1.5, 1.5)
        L = np.stack([g, g, g * 1.01], -1)
    elif name == 'rubber':
        rib = 0.5 + 0.5 * np.cos(2 * math.pi * x * 4)
        g = 0.70 + 0.28 * rib + 0.03 * rng.standard_normal((S, S)); L = np.stack([g] * 3, -1)
    elif name == 'metal':
        streak = rng.standard_normal(S)[:, None] * np.ones((1, S))
        g = 0.86 + 0.07 * streak.clip(-1.5, 1.5) + 0.02 * rng.standard_normal((S, S)); L = np.stack([g, g, g * 1.02], -1)
    elif name == 'button':
        r = np.hypot(x - 0.5 + 0.5 / S, y - 0.5 + 0.5 / S) / 0.5
        hl = np.exp(-(((x - 0.38) ** 2 + (y - 0.36) ** 2) / 0.02))
        g = np.clip(0.78 + 0.22 * np.clip(1 - r, 0, 1) ** 0.5 + 0.25 * hl, 0, 1) * (r < 1.02) + 0.6 * (r >= 1.02)
        L = np.stack([g] * 3, -1)
    elif name == 'led':
        r = np.hypot(x - 0.5 + 0.5 / S, y - 0.5 + 0.5 / S) / 0.5
        hl = np.exp(-(((x - 0.40) ** 2 + (y - 0.38) ** 2) / 0.008))
        g = np.clip(0.55 + 0.45 * np.clip(1 - r, 0, 1) ** 0.7 + 0.5 * hl, 0, 1); L = np.stack([g] * 3, -1)
    img = Image.fromarray((np.clip(L, 0, 1) * 255).astype(np.uint8))
    return quant16(img)

def write_textures():
    info = {}
    for q, S in (('hq', 64), ('lq', 32)):
        for n in ('plastic', 'rubber', 'metal', 'button', 'led'):
            nm = f'mine_{n}_{q}'; p = OUT + nm + '.bmp'
            im = make_tex(n, S); im.save(p, format='BMP')    # 24-bit BI_RGB, bottom-up
            ncol = len(set(map(tuple, np.asarray(im).reshape(-1, 3))))
            info[nm] = dict(size=os.path.getsize(p), w=S, h=S, colours=ncol)
    return info

# ------------------------------------------------------------------ write ---
def sim_loads(faces):
    """port_models.c batching: greedy <=16 distinct vertices per G_VTX"""
    loads = 0; keys = set()
    for f in faces:
        need = len(set(f) - keys)
        if len(keys) + need > 16 or not keys:
            if keys or not loads: loads += 1
            keys = set()
        keys |= set(f)
    return loads

FIT = {}
def write_obj(variant, kind, q, tris, meta):
    key = (variant, kind); base = FILES[key] + ('_hq' if q == 'hq' else '')
    allP = np.concatenate([stl_to_model(t[1]).reshape(-1, 3) for t in tris])
    # one transform per (variant, kind): fitted on the HQ mesh, reused for LQ, so LED/ring
    # coordinates are identical in HQ and LQ (LQ bbox may differ by the decimation, < 1 unit)
    if key not in FIT: FIT[key] = fit(allP, key)
    s, off = FIT[key]
    invs = 1.0 / s
    # sections
    present = [t for t in EXTRA_ORDER if any(x[0] == t for x in tris)]
    if kind == 'world':
        secmap = {'base': 0, 'shell': 1}; nrom = 3 if variant == 'timed' else 2   # remote / prox: sec0 945 + sec1 941 / 942
    else:
        secmap = {'base': 1, 'shell': 1}; nrom = 3      # held: Secondary DL sec1 (945 tile) state
    nxt = nrom
    # extra sections copy a self-contained ROM state: world sec0 (pipe sync, TL_TILE, gsSPTexture level 1,
    # tile 945, detail/filter, geometry mode, matrix load) - NOT sec1, whose state is only a texture swap and
    # would inherit PchrtimedmineZ sec2's LOD/mipmap setup; held: Secondary sec1 (pipe sync, TL_TILE, tile 945)
    xbase = 0 if kind == 'world' else 1
    for t in present: secmap[t] = nxt; nxt += 1
    sec_tex = {}
    for tag, sec in secmap.items():
        sec_tex.setdefault(sec, tag)
    verts = []; vts = []; vindex = {}; tindex = {}; faces_by_sec = {}
    q_ = lambda a: tuple(np.round(a, 4))
    for tag, P, Nc, fnu, rc, rr in tris:
        sec = secmap[tag]
        M = stl_to_model(P) * s + off                                   # positions
        Nm = stl_to_model(Nc) * invs; Nm /= np.linalg.norm(Nm, axis=-1, keepdims=True) + 1e-12
        C = shade(tag, Nm.reshape(-1, 3)).reshape(M.shape)
        UV = uv_for(tag, P, fnu, rc, rr)
        fl = faces_by_sec.setdefault(sec, [])
        for fi in range(len(M)):
            f = []
            for k in range(3):
                kp = q_(M[fi, k]); kc = q_(C[fi, k]); kt = q_(UV[fi, k])
                kv = (kp, kc)
                if kv not in vindex: vindex[kv] = len(verts) + 1; verts.append((kp, kc))
                if kt not in tindex: tindex[kt] = len(vts) + 1; vts.append(kt)
                f.append((vindex[kv], tindex[kt]))
            fl.append(f)
    path = OUT + base + '.obj'
    stats = dict(file=base + '.obj', tris=0, sections={})
    with open(path, 'w', newline='\n') as fo:
        fo.write(f'# Project Midas - new {NAMES[variant]} Mine, {q.upper()}, '
                 f'{"world/pickup/planted (" + FILES[key] + ", P" + FILES[key] + "Z)" if kind=="world" else "held/first-person (G" + FILES[key] + "Z)"}\n')
        fo.write('# generated by facility_end/remotemine_film/export_obj.py - no ROM geometry/textures\n')
        fo.write('# geometry: "3D Printed Goldeneye 007 Remote Mine" by shaneblomberg (Instructables), CC BY-NC-SA 4.0 - private use, do not commit\n')
        fo.write(f'# model axes: +Y = button side (out of the surface), X = LED rows axis; stock bbox matched: {TARGET[key]}'
                 f'{" (keep-aspect)" if KEEP_ASPECT else ""}\n')
        fo.write(f'# scale model/mm = {s.round(5).tolist()}  offset = {off.round(4).tolist()}\n')
        if kind == 'held':
            fo.write('# NOTE: sections address the SECONDARY DL (sec0 BELL, sec1 945, sec2 946/943) - port_models.c "#@dl secondary"\n')
            fo.write('#@dl secondary\n')
        for (p, c) in verts:
            fo.write('v %.4f %.4f %.4f %.3f %.3f %.3f\n' % (p + c))
        for t in vts:
            fo.write('vt %.5f %.5f\n' % t)
        for sec in sorted(faces_by_sec):
            tag = sec_tex[sec]; tex, wrap, _ = TEX[tag]
            opt = f' base={xbase}' if sec >= nrom else ''
            fo.write(f'usemtl sec{sec}_vcol tex=mine_{tex}_{q} wrap={wrap}{opt}\n')
            fl = faces_by_sec[sec]
            for f in fl:
                fo.write('f ' + ' '.join(f'{a}/{b}' for a, b in f) + '\n')
            loads = sim_loads([tuple((a, b) for a, b in f) for f in fl])
            stats['sections'][f'sec{sec}'] = dict(tags=[t for t, sc in secmap.items() if sc == sec], tris=len(fl),
                                                  tex=f'mine_{tex}_{q}', wrap=wrap, base=(xbase if sec >= nrom else None), loads=loads)
            stats['tris'] += len(fl)
    allM = np.array([p for p, c in verts])
    stats.update(size=os.path.getsize(path), v=len(verts), vt=len(vts), bbox=[allM.min(0).round(3).tolist(), allM.max(0).round(3).tolist()],
                 scale=s.round(5).tolist(), offset=off.round(4).tolist())
    # metadata in model space
    def tp(p): return (stl_to_model(np.array(p, dtype=float)) * s + off).round(3).tolist()
    def tn(n):
        n = stl_to_model(np.array(n, dtype=float)) * invs; return (n / np.linalg.norm(n)).round(4).tolist()
    hs = float(s[0])  # horizontal scale (X); Z scale s[2]
    if 'leds' in meta:
        stats['leds'] = [dict(index=l['index'], chase_slot=LED_ORDER.index(l['index']), centre=tp(l['centre']),
                              radius_xz=round(l['radius'] * hs, 3), radius_y=round(l['radius'] * float(s[1]), 3),
                              bezel_radius=round(l['bezel_radius'] * hs, 3), geometry_axis=[0, 1, 0],
                              surface_normal=tn(l['surface_normal'])) for l in meta['leds']]
    if 'ring' in meta:
        r = meta['ring']
        stats['ring'] = dict(centre=tp(r['centre']), normal=[0, 1, 0], seg_inner=round(r['seg_inner'] * hs, 3),
                             seg_outer=round(r['seg_outer'] * hs, 3), base_inner=round(r['base_disc'][0] * hs, 3),
                             base_outer=round(r['base_disc'][1] * hs, 3),
                             base_y=[round(r['base_disc'][2] * s[1] + off[1], 3), round(r['base_disc'][3] * s[1] + off[1], 3)],
                             seg_off_top_y=round(r['seg_off_top'] * s[1] + off[1], 3), segments=r['segments'], seg_pitch_deg=r['seg_deg'],
                             seg_lit_width_deg=r['seg_lit_deg'], first_seg_start_deg=r['seg_first_start_deg'],
                             angle0_dir=[1, 0, 0], sweep='theta from +X toward +Z: dir = (cos t, 0, sin t)')
    if 'prox' in meta:
        pm = meta['prox']; dc = np.array(pm['dome_centre'], dtype=float)
        stats['prox'] = dict(dome_base=tp(dc), dome_r_xz=round(pm['dome_r'] * hs, 3), dome_h_y=round(pm['dome_h'] * float(s[1]), 3),
                             win_half_t=round(pm['win_t'] * 0.5 * hs, 3), win_half_d=round(pm['win_d'] * 0.5 * hs, 3),
                             windows=[dict(index=w['index'], centre=tp(w['centre']),
                                           dir_model=tn([math.sin(math.radians(w['angle_stl_deg'])), math.cos(math.radians(w['angle_stl_deg'])), 0]))
                                      for w in pm['windows']])
        return stats
    b = meta['button']
    stats['button'] = dict(centre=tp(b['centre']), radius=round(b['radius'] * hs, 3), top_y=round(b['top'] * s[1] + off[1], 3))
    return stats

def main():
    report = dict(textures=write_textures(), models=[])
    only = [a for a in sys.argv[1:] if a in ('remote', 'timed', 'prox')]
    for variant in (only or ('remote', 'timed', 'prox')):
        for q in ('hq', 'lq'):
            meta = build(variant, q); tris = extract()
            for kind in ('world', 'held'):
                st = write_obj(variant, kind, q, tris, meta); report['models'].append(st)
                print('wrote', st['file'], st['tris'], 'tris', st['v'], 'v', st['bbox'])
    json.dump(report, open(OUT + '../../export_report.json', 'w'), indent=1)
    print('report', OUT + '../../export_report.json')

if __name__ == '__main__':
    main()
