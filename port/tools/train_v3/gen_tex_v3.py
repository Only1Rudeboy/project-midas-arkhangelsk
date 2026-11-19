# Train v3: newly authored HD materials for every Train-stage environment
# texture (rooms, doors, fittings, props). Writes <out>/tNNNNN.bmp for
# Data/Textures/Train (loaded only on the Train stage) plus <out>/prev/.
#
# Usage: python3 gen_tex_v3.py OUT [ROMPNG_DIR] [ids...]
#   ROMPNG_DIR (optional, default /workspace/ge/orig) is a folder of PNGs the
#   user extracted from their own cartridge; it is read ONLY for the
#   silhouettes (alpha cut-outs) of a few see-through fittings so the new art
#   lines up with the game's geometry. No ROM pixels or colours are copied.
import sys, os, glob, math, time
import numpy as np
from PIL import Image
from scipy import ndimage
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from texlib import *

OUT = sys.argv[1] if len(sys.argv) > 1 else '/workspace/ge/train/v3/work/tex'
ROMPNG = sys.argv[2] if len(sys.argv) > 2 else '/workspace/ge/orig'
ONLY = set(int(a) for a in sys.argv[3:])
os.makedirs(OUT + '/prev', exist_ok=True)

def rom_alpha(num, H, W, thr=0.5, soft=1.5):
    """smooth HD silhouette from the cartridge texture's 1-bit alpha"""
    f = glob.glob('%s/t%05d_*.png' % (ROMPNG, num))
    a = np.asarray(Image.open(f[0]).convert('RGBA'), f32)[..., 3] / 255.0
    h, w = a.shape
    big = np.asarray(Image.fromarray((a * 255).astype(np.uint8)).resize((W, H), Image.BICUBIC), f32) / 255
    big = ndimage.gaussian_filter(big, sigma=max(W / w, H / h) * 0.35, mode='wrap')
    k = soft / max(W / w, H / h)
    return ss(thr - 0.08, thr + 0.08, big)

def inner_dist(mask):
    """distance (px) from the silhouette edge, inside"""
    return ndimage.distance_transform_edt(mask > 0.5).astype(f32)

# ============================================================== materials ==
def wood(H, W, seed, base, along='y', rings=9.0, ringamp=0.16, streak=0.08, knots=0, dark=0.0):
    """sawn wood; grain runs along `along`"""
    r = R(seed); x, y = grid(H, W)
    if along == 'y':
        u, v = y / H, x / W; disp = fnoise(H, W, seed + 1, 2.6, ax=1, ay=12) * 0.05
        st = fnoise(H, W, seed + 2, 1.0, ax=1, ay=30); fi = fnoise(H, W, seed + 3, 0.5, ax=1, ay=8)
    else:
        u, v = x / W, y / H; disp = fnoise(H, W, seed + 1, 2.6, ax=12, ay=1) * 0.05
        st = fnoise(H, W, seed + 2, 1.0, ax=30, ay=1); fi = fnoise(H, W, seed + 3, 0.5, ax=8, ay=1)
    kd = np.zeros((H, W), f32)
    for _ in range(knots):
        cx, cy = r.uniform(0, W), r.uniform(0, H)
        if along == 'y': d = (wrapd(x, cx, W) / (W * 0.03)) ** 2 + (wrapd(y, cy, H) / (H * 0.07)) ** 2
        else: d = (wrapd(x, cx, W) / (W * 0.07)) ** 2 + (wrapd(y, cy, H) / (H * 0.03)) ** 2
        kd += np.exp(-d)
    ph = (v + disp + 0.08 * kd) * rings * 2 * math.pi
    rg = (0.5 + 0.5 * np.sin(ph)) ** 4
    g = 1 + streak * st + 0.04 * fi - ringamp * rg - 0.4 * ss(0.3, 1.2, kd)
    c = col(base) * g[..., None]
    c = c * (1 - 0.08 * ss(0, 1, fnoise(H, W, seed + 4, 3.0)))[..., None]
    return c

def boards(H, W, seed, base, n, along='y', gap=0.006, var=0.10, rings=9, nails=None, nail_r=0.008, bevel=0.012):
    """n boards across the tile (whole boards; joints on the tile edges)"""
    r = R(seed); x, y = grid(H, W)
    across = x / W if along == 'y' else y / H
    k = np.floor(across * n).astype(int) % n; t = across * n - np.floor(across * n)
    c = np.zeros((H, W, 3), f32)
    for i in range(n):
        tint = col(base) * (1 + r.normal(0, var)) * col((1 + r.normal(0, var * 0.4), 1, 1 - r.normal(0, var * 0.4)))
        wv = wood(H, W, seed + 10 * i + 5, (1, 1, 1), along, rings=rings * r.uniform(0.8, 1.25), knots=r.integers(0, 2))
        c = np.where((k == i)[..., None], wv * tint, c)
    e = np.minimum(t, 1 - t) / n            # distance to the joint, in tile units
    hf = ss(0, bevel, e)
    c = c * (0.18 + 0.82 * ss(gap * 0.3, gap, e))[..., None]
    c = c * shade(hf, 6.0 * W / 1024)[..., None]
    if nails:
        S = max(H, W)
        for i in range(n):
            for (pa, pb) in nails:   # pa = across position inside the board 0..1, pb = along 0..1
                ax_ = (i + pa) / n
                cx, cy = (ax_ * W, pb * H) if along == 'y' else (pb * W, ax_ * H)
                cx += r.normal(0, S * 0.002); cy += r.normal(0, S * 0.002)
                d = np.sqrt(wrapd(x, cx, W) ** 2 + wrapd(y, cy, H) ** 2) / (nail_r * S)
                head = ss(1.05, 0.9, d); halo = ss(2.6, 1.0, d) * (1 - head)
                lit = np.clip(0.75 - 0.35 * (wrapd(x, cx, W) + wrapd(y, cy, H)) / (nail_r * S), 0.35, 1.3)
                nc = col((0.30, 0.29, 0.28)) * lit[..., None]
                c = c * (1 - 0.35 * halo)[..., None] + col((0.13, 0.06, 0.02)) * 0.35 * halo[..., None]
                c = lerp(c, nc, head)
    return c

def paint_steel(H, W, seed, base, mott=0.06, chips=0.0, chipcol=(0.33, 0.31, 0.29), rust=0.0):
    c = col(base) * (1 + mott * fnoise(H, W, seed, 2.8) + mott * 0.4 * fnoise(H, W, seed + 1, 1.0))[..., None]
    if chips:
        m = ss(2.2 - chips, 2.5 - chips, fnoise(H, W, seed + 2, 2.2) + 0.6 * fnoise(H, W, seed + 3, 1.0))
        c = lerp(c, col(chipcol) * (1 + 0.1 * fnoise(H, W, seed + 4, 1.0))[..., None], m)
    if rust:
        m = ss(1.6, 2.6, fnoise(H, W, seed + 5, 3.0) + 0.5 * fnoise(H, W, seed + 6, 1.5)) * rust
        c = lerp(c, col((0.36, 0.20, 0.10)) * (1 + 0.2 * fnoise(H, W, seed + 7, 1.2))[..., None], m)
    c = c * (1 + scratches(H, W, seed + 8, 40, (0.01, 0.06), 0.25))[..., None]
    return c

def brushed(H, W, seed, base, along='y', amt=0.10):
    if along == 'y': b = fnoise(H, W, seed, 1.0, ax=1, ay=60)
    else: b = fnoise(H, W, seed, 1.0, ax=60, ay=1)
    return col(base) * (1 + amt * b + 0.03 * fnoise(H, W, seed + 1, 2.5))[..., None]

def weave(H, W, seed, base, threads=180, amt=0.10):
    x, y = grid(H, W); s = max(H, W)
    fx = threads * W / s; fy = threads * H / s
    wx = np.sin(x / W * fx * 2 * math.pi); wy = np.sin(y / H * fy * 2 * math.pi)
    over = (np.floor(x / W * fx) + np.floor(y / H * fy)) % 2
    tex = np.where(over > 0, 0.5 + 0.5 * np.abs(wx), 0.5 + 0.5 * np.abs(wy))
    return col(base) * (1 + amt * (tex - 0.7) + 0.05 * fnoise(H, W, seed, 2.0) + 0.03 * fnoise(H, W, seed + 1, 0.3))[..., None]

def velvet(H, W, seed, base, nap=0.14):
    n1 = fnoise(H, W, seed, 2.2, ax=1, ay=2.5); n2 = fnoise(H, W, seed + 1, 0.2)
    return col(base) * (1 + nap * n1 + 0.06 * n2)[..., None]

def tufted(H, W, seed, base, nx, ny, depth=1.0, button=(0.18, 0.15, 0.10), fabric='velvet', sheen=0.0):
    """diamond-tufted upholstery: nx x ny diamonds per tile, buttons at the vertices"""
    x, y = grid(H, W)
    a = x / W * nx + y / H * ny; b = x / W * nx - y / H * ny
    fa = a - np.floor(a); fb = b - np.floor(b)
    pil = (np.sin(math.pi * fa) * np.sin(math.pi * fb)) ** 0.55
    wr = 0.04 * fnoise(H, W, seed + 3, 2.4) * pil
    hf = pil * depth + wr
    # creases pulled toward the buttons
    cr = np.exp(-((np.minimum(fa, 1 - fa) * 1.0 - 0.0) / 0.05) ** 2) * 0 
    sh = shade(hf, 10.0 * W / 1024 * max(nx, ny) / 4, lo=0.15)
    if fabric == 'velvet': c = velvet(H, W, seed, base)
    else: c = weave(H, W, seed, base, 220, 0.12)
    c = c * sh[..., None] * (0.55 + 0.45 * pil[..., None])
    if sheen: c = c + sheen * spec(hf, 10.0 * W / 1024 * max(nx, ny) / 4, 12)[..., None] * col(base) * 1.5
    # buttons at the lattice vertices: fa, fb near 0 / 1 together
    du = np.minimum(fa, 1 - fa); dv = np.minimum(fb, 1 - fb)
    # vertices are where both a and b are integers
    cellw = W / nx / 2
    d = np.sqrt((du * W / nx / 2 * 1.414) ** 2 + (dv * W / nx / 2 * 1.414) ** 2) / (cellw * 0.13)
    bt = ss(1.6, 1.4, d); ring = ss(2.6, 1.5, d) * (1 - bt)
    c = c * (1 - 0.5 * ring)[..., None]
    btn = col(button) * np.clip(1.3 - 0.5 * d, 0.6, 1.3)[..., None]
    c = lerp(c, btn, bt)
    return c

def granite(H, W, seed, cols, beta=1.3):
    """interlocking mineral grains; lower beta = finer grain"""
    r = R(seed); c = np.zeros((H, W, 3), f32); acc = np.full((H, W), -1e9, f32)
    for i, cc in enumerate(cols):
        n = fnoise(H, W, seed + i, beta) + 0.25 * fnoise(H, W, seed + 30 + i, beta + 1.2)
        sel = n > acc; acc = np.maximum(acc, n)
        c = np.where(sel[..., None], col(cc) * (1 + 0.1 * fnoise(H, W, seed + 60 + i, 0.5))[..., None], c)
    return c

def silhouette_metal(H, W, a, base, seed, bevel_px, k=3.0, specp=25, spamt=0.6):
    """render a cut-out as a rounded metal part (bevelled from its edge)"""
    d = inner_dist(a)
    hf = np.sqrt(np.clip(d / bevel_px, 0, 1) * (2 - np.clip(d / bevel_px, 0, 1)))
    hf = ndimage.gaussian_filter(hf, 1.0)
    sh = shade(hf, k * bevel_px / 8, lo=0.2, hi=1.5)
    c = col(base) * (1 + 0.05 * fnoise(H, W, seed, 2.0))[..., None] * sh[..., None]
    c = c + spamt * spec(hf, k * bevel_px / 8, specp)[..., None]
    return c

# ================================================================= designs ==
D = {}
def tex(num, rom_w, rom_h, k, mean=None):
    def deco(fn):
        D[num] = (fn, rom_w, rom_h, k, mean); return fn
    return deco

# ---- cargo wagons: quilted padding, plank floor, riveted steel -------------
def quilt(H, W, seed, base, grey=False):
    x, y = grid(H, W)
    a = x / W + y / H - 0.5; b = x / W - y / H - 0.5
    fa = a - np.floor(a); fb = b - np.floor(b)
    pil = (np.sin(math.pi * fa) * np.sin(math.pi * fb)) ** 0.45
    # stitched seam valleys + puckering toward the buttons
    du = np.minimum(fa, 1 - fa); dv = np.minimum(fb, 1 - fb)
    pucker = 0.06 * fnoise(H, W, seed + 3, 2.0) * pil + 0.03 * np.cos(14 * math.pi * fa) * np.cos(14 * math.pi * fb) * (1 - pil) ** 2
    hf = pil + pucker
    if grey:
        c = weave(H, W, seed, base, 260, 0.16) * (1 + 0.10 * fnoise(H, W, seed + 9, 0.6))[..., None]
    else:
        c = col(base) * (1 + 0.05 * fnoise(H, W, seed, 2.4) + 0.05 * fnoise(H, W, seed + 1, 0.8))[..., None]   # leatherette
    sh = shade(hf, 9.0, lo=0.12)
    c = c * sh[..., None] * (0.50 + 0.50 * pil[..., None])
    if not grey: c = c + 0.18 * spec(hf, 9.0, 18)[..., None] * col(base)
    # stitch line along each seam
    sd = np.minimum(du, dv) * W * 0.7071
    st = (np.sin((x + y) / W * 160 * math.pi) > 0.3) * (np.abs(sd - W * 0.010) < W * 0.0022)
    st2 = (np.sin((x - y) / W * 160 * math.pi) > 0.3) * (np.abs(sd - W * 0.010) < W * 0.0022)
    c = c * (1 - 0.35 * np.maximum(st, st2))[..., None]
    # cloth-covered buttons where four diamonds meet (edge mids of the tile)
    for (cx, cy) in ((0.5, 0.0), (0.0, 0.5)):
        d = np.sqrt(wrapd(x, cx * W, W) ** 2 + wrapd(y, cy * H, H) ** 2) / (W * 0.024)
        bt = ss(1.0, 0.85, d); ring = ss(2.2, 1.0, d) * (1 - bt)
        lit = np.clip(1.25 - 0.35 * (wrapd(x, cx * W, W) + wrapd(y, cy * H, H)) / (W * 0.024), 0.5, 1.4)
        c = c * (1 - 0.55 * ring)[..., None]
        c = lerp(c, col(base) * 0.8 * lit[..., None], bt)
    c = c * grime(H, W, seed + 11, 0.18)
    return c

@tex(227, 32, 32, 32, (0.625, 0.600, 0.534))
def t227(H, W): return quilt(H, W, 227, (0.66, 0.60, 0.47))
@tex(228, 32, 32, 32, (0.70, 0.70, 0.70))
def t228(H, W): return quilt(H, W, 228, (0.70, 0.70, 0.68), grey=True)

@tex(1204, 32, 32, 32, (0.518, 0.427, 0.271))
def t1204(H, W):   # cargo floor: 4 whole oak planks across, two nails per plank per sleeper
    return boards(H, W, 1204, (0.62, 0.48, 0.28), 4, 'y', nails=[(0.32, 0.12), (0.68, 0.12), (0.32, 0.68), (0.68, 0.68)], nail_r=0.010) \
        * grime(H, W, 1205, 0.22)

@tex(1426, 32, 32, 32, (0.287, 0.302, 0.220))
def t1426(H, W):   # old boards (ceilings / end walls), weathered olive-grey
    x, y = grid(H, W)
    c = boards(H, W, 1426, (0.36, 0.36, 0.25), 3, 'y', var=0.14, rings=6)
    c = c * (1 - 0.55 * ss(0.55, 1.0, y / H))[..., None]
    return c

def steel_plate(H, W, seed, base, rivet_pts=(), rr=0.035, chips=0.6, rust=0.15):
    c = paint_steel(H, W, seed, base, 0.07, chips, rust=rust)
    S = max(H, W)
    if rivet_pts:
        hf, m = rivets(H, W, [(px * W, py * H) for px, py in rivet_pts], rr * S, seed + 20)
        sh = shade(hf, 2.0 * S / 1024 * 30 * rr, lo=0.35)
        c = c * sh[..., None] + 0.25 * spec(hf, 60 * rr * S / 1024, 20)[..., None] * m[..., None]
        x, y = grid(H, W)
        for px, py in rivet_pts:   # rust weeping under the rivets
            dx = wrapd(x, px * W, W); dy = wrapd(y, py * H, H)
            st = np.exp(-(dx / (rr * S * 0.7)) ** 2) * ss(0, rr * S, dy) * ss(rr * S * 6, rr * S, dy)
            c = lerp(c, col((0.32, 0.20, 0.12)), st * 0.25)
    return c * grime(H, W, seed + 40, 0.2)

CORNERS = [(0.12, 0.12), (0.88, 0.12), (0.12, 0.88), (0.88, 0.88)]
@tex(229, 32, 32, 32, (0.549, 0.548, 0.548))
def t229(H, W): return steel_plate(H, W, 229, (0.57, 0.57, 0.56), CORNERS)

@tex(226, 32, 32, 32, (0.528, 0.526, 0.525))
def t226(H, W):    # riveted plate with a turn-lock inspection cover
    x, y = grid(H, W); S = W
    c = steel_plate(H, W, 226, (0.56, 0.56, 0.55), CORNERS)
    cx, cy = 0.5 * W, 0.42 * H
    d = np.sqrt((x - cx) ** 2 + (y - cy) ** 2) / S
    hf = ss(0.30, 0.27, d) * 0.6 + ss(0.24, 0.27, d) * ss(0.30, 0.27, d) * 0.6  # raised ring
    bar = (np.abs(y - cy) < S * 0.045) * (np.abs(x - cx) < S * 0.17)
    hf = hf + ndimage.gaussian_filter(bar.astype(f32), 3) * 1.2
    for a in (0.785, 2.356, 3.927, 5.498):
        bx, by = cx + math.cos(a) * S * 0.205, cy + math.sin(a) * S * 0.205
        hf = hf + 0.7 * np.clip(1 - ((x - bx) ** 2 + (y - by) ** 2) / (S * 0.018) ** 2, 0, 1) ** 0.5
    c = c * shade(hf, 12.0, lo=0.3)[..., None] + 0.2 * spec(hf, 12, 25)[..., None]
    c = c * (1 - 0.35 * (d < 0.24) * (d > 0.0) * 0.4)[..., None]
    return c

@tex(861, 32, 32, 32, (0.402, 0.400, 0.393))
def t861(H, W):    # grey steel with a pressure gauge port and a warning sticker
    x, y = grid(H, W); S = W
    c = paint_steel(H, W, 861, (0.43, 0.43, 0.42), 0.07, 0.4)
    c = c * (1.15 - 0.3 * (x / W * 0.5 + y / H * 0.5))[..., None]
    cx, cy = 0.5 * W, 0.24 * H; d = np.sqrt((x - cx) ** 2 + (y - cy) ** 2) / S
    hf = ss(0.15, 0.13, d) * ss(0.08, 0.10, d) * 0.8
    c = c * shade(hf, 14.0, lo=0.3)[..., None]
    c = lerp(c, col((0.20, 0.20, 0.20)), ss(0.085, 0.075, d))
    # yellow triangle sticker, a little worn
    tri = np.maximum(np.abs(x - 0.5 * W) * 1.15 + (y - 0.70 * H) * 0.66, -(y - 0.70 * H)) / S
    m = ss(0.075, 0.068, tri + 0.03)
    inner = ss(0.052, 0.046, tri + 0.03)
    sym = (np.abs(x - 0.5 * W) < S * 0.007) * (y > 0.615 * H) * (y < 0.665 * H) + (np.sqrt((x - 0.5 * W) ** 2 + (y - 0.678 * H) ** 2) < S * 0.008)
    st = lerp(col((0.08, 0.07, 0.05)), col((0.90, 0.72, 0.10)), inner)
    st = lerp(st, col((0.08, 0.07, 0.05)), sym.astype(f32))
    wear = ss(1.2, 2.0, fnoise(H, W, 862, 2.0))
    c = lerp(c, st, m * (1 - 0.6 * wear))
    return c

def framed(H, W, seed, frame_col, inner_fn, fw=0.07):
    x, y = grid(H, W)
    e = np.minimum(np.minimum(x / W, 1 - x / W), np.minimum(y / H, 1 - y / H))
    c = inner_fn(H, W)
    fr = brushed(H, W, seed, frame_col, 'x', 0.06)
    hf = ss(fw, fw - 0.012, e) * 0.8 + ss(0.0, 0.02, e) * 0.2
    sh = shade(hf, 12.0, lo=0.3)
    c = lerp(c * (1 - 0.4 * ss(fw + 0.02, fw, e))[..., None], fr, ss(fw - 0.003, fw - 0.006, e)) * sh[..., None]
    return c

@tex(257, 32, 32, 32, (0.671, 0.681, 0.687))
def t257(H, W):    # framed perforated steel panel
    def inner(H, W):
        x, y = grid(H, W); p = W / 26
        hx = wrapd(x, 0, p) ; hy = wrapd(y + (np.floor(x / p) % 2) * p / 2, 0, p)
        hole = ss(p * 0.30, p * 0.24, np.sqrt(hx ** 2 + hy ** 2))
        c = brushed(H, W, 257, (0.74, 0.75, 0.76), 'x', 0.05)
        return c * (1 - 0.82 * hole)[..., None]
    return framed(H, W, 258, (0.78, 0.80, 0.82), inner)

@tex(1076, 32, 32, 32, (0.605, 0.622, 0.591))
def t1076(H, W):   # framed insulation board (pressed fibre)
    def inner(H, W):
        c = granite(H, W, 1076, [(0.66, 0.64, 0.56), (0.55, 0.55, 0.50), (0.72, 0.71, 0.66), (0.46, 0.45, 0.42)], 2.0)
        return c * (1 + 0.06 * fnoise(H, W, 1077, 2.5))[..., None]
    return framed(H, W, 1078, (0.72, 0.76, 0.76), inner, 0.09)

@tex(1075, 32, 32, 32, (0.525, 0.576, 0.600))
def t1075(H, W):   # vent plate with pressed louvres
    x, y = grid(H, W)
    c = paint_steel(H, W, 1075, (0.60, 0.64, 0.66), 0.05, 0.3)
    hf = np.zeros((H, W), f32); slot = np.zeros((H, W), f32)
    for i in range(7):
        yc = (0.30 + i * 0.075) * H
        m = (np.abs(x - 0.5 * W) < 0.33 * W).astype(f32)
        m = ndimage.gaussian_filter(m, 2)
        t = (y - yc) / (0.03 * H)
        hf += m * np.exp(-t * t) * 1.0
        slot += m * ss(0.6, 0.2, np.abs(t + 0.8))
    c = c * shade(hf, 10.0, lo=0.3)[..., None] * (1 - 0.85 * np.clip(slot, 0, 1))[..., None]
    return c * grime(H, W, 1076, 0.15)

@tex(197, 32, 32, 32, (0.491, 0.556, 0.587))
def t197(H, W): return brushed(H, W, 197, (0.50, 0.57, 0.60), 'y', 0.12) * grime(H, W, 198, 0.12)

@tex(299, 32, 32, 32, (0.366, 0.359, 0.375))
def t299(H, W):    # pressed steel ribs, two per tile
    x, y = grid(H, W); v = y / H * 2; f = v - np.floor(v)
    hf = ss(0.35, 0.45, f) * ss(0.85, 0.75, f) + 0.25 * np.exp(-((f - 0.6) / 0.04) ** 2)
    c = brushed(H, W, 299, (0.40, 0.40, 0.42), 'x', 0.08)
    return c * shade(hf, 30.0, lo=0.2)[..., None] + 0.2 * spec(hf, 30, 30)[..., None]

@tex(452, 32, 32, 32, (0.432, 0.486, 0.513))
def t452(H, W):    # galvanised corrugated sheet, two waves per tile
    x, y = grid(H, W)
    hf = 0.5 + 0.5 * np.sin(y / H * 2 * 2 * math.pi)
    c = paint_steel(H, W, 452, (0.46, 0.51, 0.54), 0.10, 0.0, rust=0.2)
    sp = np.cos(y / H * 4 * math.pi + 0.8)
    c = c * (0.65 + 0.45 * sp)[..., None] + 0.25 * np.clip(sp, 0, 1)[..., None] ** 8
    return c * grime(H, W, 453, 0.15)

@tex(824, 32, 32, 32, (0.227, 0.228, 0.233))
def t824(H, W):    # two dark steel pipes
    x, y = grid(H, W); u = x / W * 2; f = u - np.floor(u)
    cyl = np.clip(np.sin(math.pi * f), 0, 1)
    c = brushed(H, W, 824, (0.25, 0.25, 0.26), 'y', 0.10)
    c = c * (0.25 + 0.9 * cyl ** 0.7)[..., None] + 0.35 * (np.exp(-((f - 0.36) / 0.05) ** 2))[..., None]
    return c

@tex(848, 32, 32, 32, (0.167, 0.167, 0.167))
def t848(H, W):    # ribbed rubber matting
    x, y = grid(H, W); f = x / W * 12; fr = f - np.floor(f)
    hf = ss(0.1, 0.35, fr) * ss(0.9, 0.65, fr)
    c = col((0.17, 0.17, 0.17)) * (1 + 0.08 * fnoise(H, W, 848, 1.5))[..., None]
    return c * shade(hf, 20.0, lo=0.4)[..., None] * grime(H, W, 849, 0.2)

OLIVE = (0.37, 0.41, 0.30)
@tex(579, 32, 32, 32, (0.543, 0.582, 0.479))
def t579(H, W): return paint_steel(H, W, 579, (0.55, 0.59, 0.47), 0.06, 0.3, rust=0.05) * grime(H, W, 580, 0.12)

@tex(862, 32, 32, 32, (0.375, 0.390, 0.332))
def t862(H, W):    # olive panel between bright trim strips, stencilled plate number
    x, y = grid(H, W)
    c = paint_steel(H, W, 862, (0.40, 0.43, 0.32), 0.06, 0.4)
    u = x / W
    for a, b in ((0.0, 0.055), (0.925, 0.985)):
        m = ss(a, a + 0.006, u) * ss(b, b - 0.006, u)
        cyl = np.sin(np.clip((u - a) / (b - a), 0, 1) * math.pi)
        c = lerp(c, col((0.86, 0.88, 0.92)) * (0.45 + 0.6 * cyl[..., None]), m)
    tm = text_mask(W, H, [('Т-2', 0.20 * W, 0.08 * H, 0.07 * H)])
    plate = (np.abs(x - 0.20 * W) < 0.11 * W) * (np.abs(y - 0.08 * H) < 0.045 * H)
    c = lerp(c, col((0.88, 0.88, 0.84)), plate.astype(f32))
    c = lerp(c, col((0.06, 0.06, 0.06)), tm)
    return c

@tex(863, 32, 32, 32, (0.173, 0.154, 0.164))
def t863(H, W):    # dark recess with a chrome sill
    x, y = grid(H, W); v = y / H
    c = col((0.07, 0.06, 0.065)) * (1 + 0.1 * fnoise(H, W, 863, 2.0))[..., None]
    m = ss(0.80, 0.81, v) * ss(0.97, 0.96, v)
    cyl = np.sin(np.clip((v - 0.80) / 0.17, 0, 1) * math.pi)
    c = lerp(c, col((0.80, 0.84, 0.92)) * (0.35 + 0.75 * cyl ** 2)[..., None], m)
    return c

@tex(864, 32, 32, 32, (0.185, 0.200, 0.195))
def t864(H, W):    # olive frame with a rubber-sealed triangular quarter-light
    x, y = grid(H, W); u, v = x / W, y / H
    c = paint_steel(H, W, 864, (0.32, 0.36, 0.26), 0.07, 0.4)
    # quarter light: right-angled triangle, vertical edge right, slanted left
    sdf = np.maximum.reduce([u - 0.74, 0.12 - v, v - 0.86, (0.70 - u) * 0.95 - (v - 0.12) * 0.42 * 1.0 - 0.0 + (u - 0.70) * 0 - 0.0 + 0.0 - (0.74 - 0.42 - (v - 0.12) * 0.42) + (0.74 - u) * 0 ])
    tri = (u < 0.74) & (v > 0.12) & (v < 0.86) & (u > 0.70 - (v - 0.12) * 0.55)
    tri = ndimage.gaussian_filter(tri.astype(f32), 2)
    seal = ndimage.gaussian_filter(((ndimage.binary_dilation(tri > 0.5, iterations=int(W * 0.035))) & ~(tri > 0.5)).astype(f32), 1.5)
    glass = col((0.42, 0.46, 0.50)) * (0.8 + 0.3 * (1 - v))[..., None] + 0.12 * np.clip(np.sin((u + v) * 9), 0, 1)[..., None]
    c = lerp(c, col((0.05, 0.05, 0.06)), seal)
    c = lerp(c, glass, tri)
    corner = ss(0.22, 0.18, u + v * 0.4) * (v < 0.6)
    return lerp(c, col((0.02, 0.02, 0.02)), corner * 0.9)

@tex(865, 32, 32, 32, (0.329, 0.331, 0.332))
def t865(H, W):    # olive frame, rubber seal, glazed window
    x, y = grid(H, W)
    c = paint_steel(H, W, 865, (0.32, 0.36, 0.26), 0.07, 0.4)
    sd = rect_sdf(x, y, 0.10 * W, 0.08 * H, 0.90 * W, 0.90 * H, 0.02 * W) / W
    c = lerp(c, col((0.04, 0.04, 0.05)), ss(0.012, 0.0, sd))
    glass = col((0.46, 0.47, 0.52)) * (0.85 + 0.25 * (1 - y / H))[..., None]
    glass = glass + 0.15 * ss(0.03, 0.0, np.abs((x - 0.2 * W) + (y - 0.3 * H) * 0.6) / W - 0.02)[..., None]
    glass = glass * (1 + 0.04 * fnoise(H, W, 866, 3.0))[..., None]
    return lerp(c, glass, ss(-0.02, -0.03, sd))

@tex(8, 32, 32, 32, (0.547, 0.547, 0.047))
def t8(H, W):      # worn hazard stripes on steel
    x, y = grid(H, W); u = x / W * 2; f = u - np.floor(u)
    yel = ss(0.49, 0.51, f) * ss(1.0, 0.99, f) + ss(0.0, 0.01, f) * 0 
    yel = (f > 0.5).astype(f32); yel = ndimage.gaussian_filter(yel, 1.2, mode='wrap')
    base = lerp(col((0.06, 0.06, 0.05)), col((0.95, 0.80, 0.06)), yel)
    c = base * (1 + 0.06 * fnoise(H, W, 8, 2.5))[..., None]
    chip = ss(1.7, 2.1, fnoise(H, W, 9, 2.4) + 0.5 * fnoise(H, W, 10, 1.0))
    c = lerp(c, col((0.38, 0.37, 0.35)), chip)
    return c * (1 + scratches(H, W, 11, 60, (0.01, 0.06), 0.3))[..., None] * grime(H, W, 12, 0.2)

@tex(6, 32, 32, 32, (0.593, 0.223, 0.223))
def t6(H, W):      # wagon number "715", stencilled red paint (cut-out)
    x, y = grid(H, W)
    m = text_mask(W, H, [('715', 0.5 * W, 0.5 * H, 1.02 * H, 0.94)])
    m = ndimage.gaussian_filter(m, 0.8)
    wear = ss(1.4, 2.1, fnoise(H, W, 6, 2.0) + 0.4 * fnoise(H, W, 7, 0.8))
    a = np.clip(m * (1 - 0.85 * wear), 0, 1)
    c = col((0.66, 0.10, 0.08)) * (1 + 0.08 * fnoise(H, W, 8, 2.0))[..., None]
    return c, ss(0.35, 0.6, a)

@tex(5, 32, 32, 32, (0.568, 0.568, 0.568))
def t5(H, W):      # flaking paint / grit decal (cut-out)
    n = fnoise(H, W, 5, 1.8, ax=4.0, ay=1) + 0.5 * fnoise(H, W, 6, 0.8, ax=3, ay=1)
    a = ss(0.85, 0.95, n)
    c = col((0.58, 0.58, 0.57)) * (1 + 0.15 * fnoise(H, W, 7, 0.4))[..., None]
    return c, a

@tex(147, 32, 32, 32, (0.640, 0.595, 0.544))
def t147(H, W):    # luggage-net cords with a knot (cut-out)
    x, y = grid(H, W)
    d1 = np.abs(wrapd(x - y, 0, W)) * 0.7071; d2 = np.abs(wrapd(x + y, 0, W)) * 0.7071
    r = W * 0.022
    tw = 0.5 + 0.5 * np.sin((x + y) / W * 90 * math.pi)  # twist along cord 1
    tw2 = 0.5 + 0.5 * np.sin((x - y) / W * 90 * math.pi)
    c1 = np.clip(1 - (d1 / r) ** 2, 0, 1); c2 = np.clip(1 - (d2 / r) ** 2, 0, 1)
    knot_d = np.sqrt(wrapd(x, W / 2, W) ** 2 + wrapd(y, H / 2, H) ** 2) / (W * 0.06)
    kn = np.clip(1 - knot_d ** 2, 0, 1)
    hf = np.maximum.reduce([c1 ** 0.5, c2 ** 0.5, kn ** 0.5 * 1.2])
    a = np.maximum.reduce([ss(r * 1.05, r * 0.85, d1), ss(r * 1.05, r * 0.85, d2), ss(1.05, 0.9, knot_d)])
    rope = col((0.66, 0.57, 0.42)) * (0.55 + 0.55 * np.where(c1 > c2, tw, tw2) ** 1.5)[..., None] * (1 + 0.12 * fnoise(H, W, 148, 0.5))[..., None]
    c = rope * shade(hf, 8.0, lo=0.4)[..., None]
    return c, a

@tex(175, 32, 32, 32, (0.158, 0.127, 0.138))
def t175(H, W):    # dark wool runner carpet
    c = col((0.17, 0.13, 0.14)) * (1 + 0.18 * fnoise(H, W, 175, 0.3) + 0.08 * fnoise(H, W, 176, 2.0))[..., None]
    return c

@tex(194, 32, 32, 32, (0.721, 0.679, 0.631))
def t194(H, W):    # polished brass rail (horizontal)
    x, y = grid(H, W); v = y / H
    prof = 0.55 + 0.45 * np.cos((v - 0.35) * 2 * math.pi)
    c = col((0.80, 0.66, 0.42)) * (0.35 + 0.75 * prof)[..., None]
    c = c + 0.5 * np.exp(-((v - 0.28) / 0.04) ** 2)[..., None] + 0.25 * np.exp(-((v - 0.86) / 0.03) ** 2)[..., None]
    c = c * (1 + 0.04 * fnoise(H, W, 194, 1.0, ax=40, ay=1))[..., None]
    return c

@tex(266, 32, 32, 32, (0.906, 0.916, 0.931))
def t266(H, W):    # chrome stanchion (vertical)
    x, y = grid(H, W); u = x / W
    c = col((0.92, 0.93, 0.95)) * (0.80 + 0.25 * np.exp(-((u - 0.45) / 0.25) ** 2))[..., None]
    c = lerp(c, col((0.45, 0.50, 0.58)), ss(0.10, 0.0, u) + ss(0.88, 1.0, u))
    c = c + 0.10 * np.exp(-((u - 0.18) / 0.02) ** 2)[..., None] - 0.12 * np.exp(-((u - 0.78) / 0.03) ** 2)[..., None]
    return c * (1 + 0.02 * fnoise(H, W, 266, 1.0, ax=1, ay=40))[..., None]

@tex(760, 32, 32, 32, (0.407, 0.232, 0.206))
def t760(H, W):    # polished red granite
    c = granite(H, W, 760, [(0.55, 0.30, 0.25), (0.35, 0.18, 0.16), (0.62, 0.42, 0.36), (0.18, 0.12, 0.12), (0.48, 0.24, 0.20)], 1.25)
    return c

@tex(1433, 32, 32, 32, (0.205, 0.209, 0.220))
def t1433(H, W):   # ballast / rubble, fading into shadow
    x, y = grid(H, W)
    st = np.zeros((H, W), f32); r = R(1433)
    base = granite(H, W, 1433, [(0.30, 0.30, 0.31), (0.22, 0.22, 0.24), (0.38, 0.37, 0.36), (0.15, 0.15, 0.16)], 1.1)
    hf = ss(-0.3, 1.0, fnoise(H, W, 1434, 0.8)) + 0.4 * fnoise(H, W, 1435, 2.0) * 0.2
    c = base * shade(hf, 30.0, lo=0.3)[..., None]
    return c * (1 - 0.65 * ss(0.3, 1.0, y / H))[..., None]

@tex(1429, 32, 32, 32, (0.469, 0.469, 0.469))
def t1429(H, W):   # terrazzo-like granulated floor (Natalya's car)
    c = granite(H, W, 1429, [(0.55, 0.55, 0.54), (0.36, 0.36, 0.36), (0.66, 0.65, 0.63), (0.25, 0.25, 0.26), (0.48, 0.47, 0.45)], 1.0)
    return c * (1 + 0.05 * fnoise(H, W, 1430, 3.0))[..., None]

def grey_door_panel(H, W, seed, hole=False):
    x, y = grid(H, W)
    c = paint_steel(H, W, seed, (0.31, 0.33, 0.37), 0.05, 0.25)
    c = c * (1 + 0.04 * fnoise(H, W, seed + 3, 1.0))[..., None]
    # recessed grab slot at the right
    sd = rect_sdf(x, y, 0.70 * W, 0.53 * H, 0.97 * W, 0.60 * H, 0.03 * W) / W
    hf = ss(0.0, -0.02, sd)
    c = c * shade(-hf, 14.0, lo=0.3)[..., None] * (1 - 0.5 * ss(0.0, -0.02, sd))[..., None]
    return c

@tex(1432, 32, 32, 32, (0.290, 0.312, 0.350))
def t1432(H, W):   # grey compartment door with an enamel number plate
    x, y = grid(H, W)
    c = grey_door_panel(H, W, 1432)
    pl = rect_sdf(x, y, 0.03 * W, 0.03 * H, 0.27 * W, 0.18 * H, 0.01 * W) / W
    c = lerp(c, col((0.86, 0.87, 0.90)), ss(0.002, -0.002, pl))
    c = lerp(c, col((0.08, 0.08, 0.10)), ss(0.002, -0.002, rect_sdf(x, y, 0.03 * W, 0.11 * H, 0.27 * W, 0.18 * H, 0.0) / W))
    tm = text_mask(W, H, [('№ 7', 0.15 * W, 0.065 * H, 0.08 * H)])
    return lerp(c, col((0.05, 0.05, 0.06)), tm)

@tex(1434, 32, 32, 32, (0.281, 0.303, 0.340))
def t1434(H, W):   # grey compartment door with a lock (see-through keyhole)
    x, y = grid(H, W)
    c = grey_door_panel(H, W, 1434)
    d = np.sqrt((x - 0.5 * W) ** 2 + (y - 0.53 * H) ** 2) / W
    hf = ss(0.09, 0.075, d)
    c = c * shade(hf, 10, lo=0.3)[..., None]
    c = lerp(c, col((0.72, 0.62, 0.40)) * shade(hf, 10, lo=0.3)[..., None] * 1.1, ss(0.075, 0.07, d))
    a = rom_alpha(1434, H, W)
    c = lerp(col((0.02, 0.02, 0.02)), c, a)
    return c, a

# ---- passenger / Natalya's car: wood, wallpaper, upholstery ----------------
MAHOG = (0.36, 0.21, 0.13)
@tex(1530, 32, 32, 32, (0.321, 0.200, 0.135))
def t1530(H, W): return wood(H, W, 1530, (0.36, 0.22, 0.145), 'y', rings=5, ringamp=0.12, knots=0) * (1 + 0.05 * fnoise(H, W, 1531, 3.0))[..., None]

def raised_panel(H, W, seed, base, inset=0.10, bevel=0.06, along='y', light_rail=True):
    x, y = grid(H, W)
    c = wood(H, W, seed, base, along, rings=6, ringamp=0.12)
    sd = rect_sdf(x, y, inset * W, inset * H, (1 - inset) * W, (1 - inset) * H, 0.01 * W) / W
    hf = ss(0.0, -bevel, sd) * 0.6 + ss(0.004, 0.0, sd) * -0.2
    c = c * shade(hf, 18.0, lo=0.25)[..., None]
    c = c * (1 - 0.25 * ss(-0.004, 0.003, sd) * ss(0.012, 0.004, sd))[..., None]
    return c, sd

@tex(1532, 32, 32, 32, (0.248, 0.172, 0.126))
def t1532(H, W):
    c, sd = raised_panel(H, W, 1532, (0.30, 0.19, 0.13))
    x, y = grid(H, W)
    return c * (1 + 0.25 * ss(0.86, 0.9, y / H) * ss(0.95, 0.9, y / H) * (sd > 0.0))[..., None]

@tex(1256, 32, 32, 32, (0.179, 0.116, 0.084))
def t1256(H, W):   # dark mahogany wainscot with a moulded rail at the top
    x, y = grid(H, W); v = y / H
    c = wood(H, W, 1256, (0.20, 0.13, 0.09), 'x', rings=7, ringamp=0.12)
    prof = np.interp(v, [0, 0.05, 0.10, 0.16, 0.22, 0.30, 0.36, 0.40, 1.0], [0.2, 0.6, 0.9, 0.5, 0.8, 0.4, 0.55, 0.0, 0.0])
    sh = shade(prof.astype(f32), 25.0, lo=0.3)
    return c * sh[..., None] + 0.08 * spec(prof.astype(f32), 25, 25)[..., None]

@tex(1430, 32, 32, 32, (0.198, 0.201, 0.156))
def t1430(H, W):   # dark oak raised panel with a centre bead
    x, y = grid(H, W)
    c, sd = raised_panel(H, W, 1430, (0.22, 0.21, 0.15), inset=0.06, bevel=0.05)
    bead = np.exp(-((x - 0.5 * W) / (0.012 * W)) ** 2) * (y > 0.14 * H) * (y < 0.86 * H)
    c = c * shade(bead.astype(f32), 6.0, lo=0.4)[..., None]
    return c

@tex(1431, 32, 32, 32, (0.323, 0.338, 0.285))
def t1431(H, W):   # carved oak panel: crest above, reeded band below
    x, y = grid(H, W); u, v = x / W, y / H
    c, sd = raised_panel(H, W, 1431, (0.34, 0.34, 0.27), inset=0.05, bevel=0.04)
    hf = np.zeros((H, W), f32)
    # reeds
    for i in range(4):
        yc = 0.56 + i * 0.075
        hf += np.exp(-((v - yc) / 0.022) ** 2) * ss(0.10, 0.13, u) * ss(0.90, 0.87, u)
    # crest: shield outline with a small dome
    sh_d = np.sqrt(((u - 0.5) / 0.16) ** 2 + ((v - 0.25) / 0.17) ** 2)
    hf += 0.8 * np.exp(-((sh_d - 1.0) / 0.10) ** 2) + 0.6 * np.clip(1 - (np.sqrt((u - 0.5) ** 2 + (v - 0.28) ** 2) / 0.05) ** 2, 0, 1)
    c = c * shade(hf, 14.0, lo=0.3)[..., None]
    return c

def carve(H, W, seed, base, curves, width=0.035, frame=None):
    """relief-carved wood: curves = list of polylines in 0..1 coords"""
    x, y = grid(H, W)
    c = wood(H, W, seed, base, 'x', rings=6, ringamp=0.10)
    hf = np.zeros((H, W), f32)
    for pts in curves:
        P = [(px * W, py * H) for px, py in pts]
        d = poly_dist(x, y, P, wrap=(W, H)) / W
        hf = np.maximum(hf, np.clip(1 - (d / width) ** 2, 0, 1) ** 0.6)
    if frame:
        for (a, b, axis) in frame:
            t = (x / W if axis == 'x' else y / H)
            hf = np.maximum(hf, ss(a, a + 0.01, t) * ss(b, b - 0.01, t) * 0.8)
    sh = shade(hf, 16.0, lo=0.2)
    ao = 1 - 0.35 * ss(0.0, 0.3, blur(hf, W * 0.02)) * (hf < 0.2)
    return c * sh[..., None] * ao[..., None] + 0.10 * spec(hf, 16, 20)[..., None] * col(base)

def spiral(cx, cy, r0, r1, turns, a0=0.0, sx=1.0, sy=1.0, n=80, cw=1):
    pts = []
    for i in range(n + 1):
        t = i / n; a = a0 + cw * t * turns * 2 * math.pi; r = r0 + (r1 - r0) * t
        pts.append((cx + math.cos(a) * r * sx, cy + math.sin(a) * r * sy))
    return pts

def scroll_pair(cx, cy, s):
    """S-scroll: two opposite spirals joined by a sweep"""
    a = spiral(cx - 0.22 * s, cy + 0.02 * s, 0.03 * s, 0.17 * s, 1.15, a0=0.0, cw=1)
    b = spiral(cx + 0.22 * s, cy - 0.02 * s, 0.03 * s, 0.17 * s, 1.15, a0=math.pi, cw=1)
    return [a[::-1] + b]

@tex(1537, 32, 32, 32, (0.277, 0.183, 0.133))
def t1537(H, W): return carve(H, W, 1537, (0.30, 0.19, 0.13), scroll_pair(0.5, 0.45, 1.0), 0.032, frame=[(0.88, 0.93, 'y')])
@tex(1538, 32, 32, 32, (0.280, 0.185, 0.137))
def t1538(H, W): return carve(H, W, 1538, (0.30, 0.19, 0.135), scroll_pair(0.52, 0.48, 0.9) + [[(0.06, 0.2), (0.06, 0.8)]], 0.030, frame=[(0.02, 0.07, 'x'), (0.93, 0.98, 'x')])
@tex(1539, 32, 32, 32, (0.288, 0.193, 0.145))
def t1539(H, W):
    cv = [spiral(0.30, 0.42, 0.03, 0.22, 1.4, a0=1.0), spiral(0.72, 0.44, 0.03, 0.18, 1.3, a0=4.0, cw=-1)]
    return carve(H, W, 1539, (0.31, 0.20, 0.145), cv, 0.030, frame=[(0.86, 0.92, 'y')])

@tex(1268, 32, 32, 32, (0.301, 0.271, 0.186))
def t1268(H, W):   # carved rosette in olive-stained oak
    cv = [spiral(0.6, 0.5, 0.02, 0.36, 2.6, a0=0.0, n=160)]
    for k in range(3): cv.append(spiral(0.6, 0.5, 0.12 + k * 0.11, 0.12 + k * 0.11 + 0.001, 1.0, n=90))
    return carve(H, W, 1268, (0.33, 0.29, 0.19), cv[:1] + cv[2:], 0.026)

def damask_bg(H, W, seed, base):
    c = weave(H, W, seed, base, 240, 0.10) * (1 + 0.07 * fnoise(H, W, seed + 2, 1.8))[..., None]
    return c

def swirl_paper(H, W, seed, base, motif):
    """flocked damask: mirrored acanthus scrolls, two motifs per tile (half-drop)"""
    x, y = grid(H, W)
    c = damask_bg(H, W, seed, base)
    lines = []
    for ox, oy in ((0.0, 0.0), (0.5, 0.5)):
        for sx in (1, -1):
            sp = spiral(0.25 + ox + sx * 0.10, 0.30 + oy, 0.02, 0.10, 1.25, a0=-1.2, sx=sx, n=60)
            stem = [(0.25 + ox, 0.08 + oy), (0.25 + ox + sx * 0.06, 0.18 + oy), (0.25 + ox + sx * 0.16, 0.26 + oy)]
            leaf = [(0.25 + ox, 0.48 + oy), (0.25 + ox + sx * 0.08, 0.40 + oy), (0.25 + ox + sx * 0.18, 0.42 + oy), (0.25 + ox + sx * 0.20, 0.36 + oy)]
            lines += [sp, stem, leaf]
        lines.append([(0.25 + ox, 0.06 + oy), (0.25 + ox, 0.50 + oy)])
    d = np.full((H, W), 1e9, f32)
    for pts in lines:
        d = np.minimum(d, poly_dist(x, y, [(px * W, py * H) for px, py in pts], wrap=(W, H)) / W)
    for ox, oy in ((0.0, 0.0), (0.5, 0.5)):   # bud on top of each stem
        dd = np.sqrt(wrapd(x, (0.25 + ox) * W, W) ** 2 + (wrapd(y, (0.05 + oy) * H, H) * 0.7) ** 2) / W
        d = np.minimum(d, np.maximum(dd - 0.025, 0))
    m = ss(0.013, 0.008, d)
    flock = velvet(H, W, seed + 5, motif, 0.18)
    return lerp(c, flock, m)

@tex(1427, 32, 32, 32, (0.126, 0.254, 0.149))
def t1427(H, W): return swirl_paper(H, W, 1427, (0.13, 0.27, 0.16), (0.22, 0.40, 0.25))
@tex(1428, 32, 32, 32, (0.126, 0.149, 0.254))
def t1428(H, W): return swirl_paper(H, W, 1428, (0.13, 0.16, 0.27), (0.22, 0.26, 0.42))

def medallion_paper(H, W, seed, base, motif, gilt=False):
    x, y = grid(H, W)
    c = damask_bg(H, W, seed, base)
    m = np.zeros((H, W), f32)
    for cx in (0.25, 0.75):
        for cy in (0.25, 0.75):
            dx = wrapd(x, cx * W, W) / W; dy = wrapd(y, cy * H, H) / H
            # stylised lily: an upright oval with two side leaves and a stem
            o = (dx / 0.05) ** 2 + (dy / 0.10) ** 2
            l1 = ((dx - 0.06) / 0.035) ** 2 + ((dy - 0.05) / 0.06) ** 2
            l2 = ((dx + 0.06) / 0.035) ** 2 + ((dy - 0.05) / 0.06) ** 2
            st = (np.abs(dx) < 0.007) * (dy > 0.05) * (dy < 0.17)
            mm = np.maximum.reduce([ss(1.1, 0.9, o), ss(1.1, 0.9, l1) * 0.9, ss(1.1, 0.9, l2) * 0.9, st.astype(f32)])
            m = np.maximum(m, mm)
    m = ndimage.gaussian_filter(m, W / 1024 * 1.2, mode='wrap')
    fl = velvet(H, W, seed + 4, motif, 0.15)
    if gilt: fl = fl + 0.15 * spec(m, 12, 10)[..., None]
    return lerp(c, fl, m)

@tex(1486, 32, 32, 32, (0.301, 0.522, 0.313))
def t1486(H, W): return medallion_paper(H, W, 1486, (0.28, 0.48, 0.29), (0.40, 0.68, 0.42))
@tex(1485, 32, 32, 32, (0.0, 0.0, 0.681))
def t1485(H, W): return medallion_paper(H, W, 1485, (0.05, 0.07, 0.60), (0.20, 0.24, 0.85))

@tex(1066, 32, 32, 32, (0.569, 0.457, 0.199))
def t1066(H, W): return tufted(H, W, 1066, (0.62, 0.50, 0.24), 4, 4, 1.0, (0.36, 0.27, 0.12), 'weave', sheen=0.15)
@tex(1067, 32, 64, 16, (0.0, 0.156, 0.281))
def t1067(H, W): return tufted(H, W, 1067, (0.02, 0.17, 0.32), 3, 6, 1.0, (0.01, 0.10, 0.20), 'velvet', sheen=0.15)
@tex(1509, 32, 32, 32, (0.097, 0.260, 0.480))
def t1509(H, W): return velvet(H, W, 1509, (0.10, 0.27, 0.50), 0.18) * (1 + 0.06 * fnoise(H, W, 1510, 1.2, ax=1, ay=4))[..., None]

def blinds(H, W, seed, num, base, framecol):
    """venetian blind slats; gaps see-through (positions from the game's cut-out)"""
    x, y = grid(H, W)
    a = rom_alpha(num, H, W)
    # each opaque run of rows is one slat: shade it as a curved slat
    rows = a[:, W // 2] > 0.5
    lab, n = ndimage.label(rows)
    prof = np.zeros(H, f32)
    for i in range(1, n + 1):
        idx = np.where(lab == i)[0]; t = (np.arange(len(idx)) + 0.5) / len(idx)
        prof[idx] = np.sin(t * math.pi) ** 0.6 * 0.8 + 0.2 * (1 - t)
    c = col(base) * (0.55 + 0.6 * prof[:, None, None]) * (1 + 0.04 * fnoise(H, W, seed, 1.0, ax=40, ay=1))[..., None]
    fr = wood(H, W, seed + 3, (0.30, 0.19, 0.12), 'y')
    left = ss(0.035, 0.03, x / W); bot = ss(0.92, 0.925, y / H) if num == 1435 else np.zeros((H, W), f32)
    top = ss(0.08, 0.075, y / H) if num == 1435 else np.zeros((H, W), f32)
    c = lerp(c, fr, np.maximum(left, bot))
    c = lerp(c, col((0.10, 0.10, 0.12)), top)
    return c, np.maximum(a, np.maximum(left, np.maximum(bot, top)))

@tex(1435, 32, 32, 32, (0.328, 0.321, 0.351))
def t1435(H, W): return blinds(H, W, 1435, 1435, (0.62, 0.62, 0.68), None)
@tex(1436, 32, 32, 32, (0.365, 0.370, 0.409))
def t1436(H, W): return blinds(H, W, 1436, 1436, (0.66, 0.67, 0.74), None)

@tex(1261, 32, 32, 32, (0.316, 0.347, 0.312))
def t1261(H, W):   # louvred shutter, painted grey-green
    x, y = grid(H, W); v = y / H * 6; f = v - np.floor(v)
    prof = ss(0.0, 0.15, f) * (1 - 0.6 * f)
    c = paint_steel(H, W, 1261, (0.44, 0.48, 0.43), 0.05, 0.2)
    c = c * (0.25 + 1.0 * prof)[..., None] + 0.15 * np.exp(-((f - 0.12) / 0.04) ** 2)[..., None]
    return c

@tex(1438, 32, 32, 32, (0.369, 0.338, 0.318))
def t1438(H, W):   # round ceiling lamp: brass bezel, ribbed opal glass (cut-out)
    a = rom_alpha(1438, H, W)
    x, y = grid(H, W)
    d = np.sqrt(((x - 0.5 * W) / (0.40 * W)) ** 2 + ((y - 0.40 * H) / (0.55 * H)) ** 2)
    c = silhouette_metal(H, W, a, (0.42, 0.34, 0.24), 1438, W * 0.06, 3.0, 30, 0.6)
    glass = col((0.90, 0.85, 0.74)) * (1.0 - 0.6 * d)[..., None] * (0.85 + 0.15 * np.cos(d * 22 * math.pi))[..., None]
    rim = np.exp(-((d - 0.62) / 0.04) ** 2)
    c = lerp(c, glass, ss(0.62, 0.58, d) * a)
    c = c + 0.5 * rim[..., None] * col((0.85, 0.70, 0.45)) * a[..., None]
    return c, a

@tex(869, 32, 32, 32, (0.681, 0.642, 0.599))
def t869(H, W):    # cast brass luggage-rack bracket (cut-out)
    a = rom_alpha(869, H, W, 0.45)
    return silhouette_metal(H, W, a, (0.74, 0.62, 0.40), 869, W * 0.012, 4.0, 40, 0.7), a

@tex(787, 32, 32, 32, (0.370, 0.347, 0.333))
def t787(H, W):    # steel coat hook (cut-out)
    a = rom_alpha(787, H, W)
    return silhouette_metal(H, W, a, (0.45, 0.43, 0.42), 787, W * 0.035, 4.0, 40, 0.8), a

@tex(662, 32, 32, 32, (0.666, 0.589, 0.469))
def t662(H, W):    # threaded brass lamp holder (cut-out)
    a = rom_alpha(662, H, W)
    x, y = grid(H, W)
    c = silhouette_metal(H, W, a, (0.76, 0.64, 0.42), 662, W * 0.06, 3.0, 25, 0.5)
    thr = 0.85 + 0.15 * np.sin(y / H * 70 * math.pi + x / W * 4)
    return c * np.where(y / H < 0.72, thr, 1.0)[..., None], a

@tex(867, 32, 32, 32, (0.151, 0.146, 0.144))
def t867(H, W):    # black bakelite fan / speaker housing on a brass foot (cut-out)
    a = rom_alpha(867, H, W)
    x, y = grid(H, W); d = np.sqrt((x - 0.5 * W) ** 2 + (y - 0.43 * H) ** 2) / W
    c = silhouette_metal(H, W, a, (0.15, 0.145, 0.14), 867, W * 0.04, 3.0, 40, 0.35)
    grille = 0.75 + 0.25 * np.cos(d * 90 * math.pi)
    c = c * np.where(d < 0.30, grille, 1.0)[..., None]
    c = lerp(c, col((0.55, 0.42, 0.25)) * shade(np.clip(1 - ((y / H - 0.96) / 0.03) ** 2, 0, 1), 10, lo=0.5)[..., None], ss(0.92, 0.94, y / H))
    return c, a

@tex(265, 64, 32, 16, (0.067, 0.067, 0.067))
def t265(H, W):    # rubber buffer bellows (cut-out)
    a = rom_alpha(265, H, W)
    x, y = grid(H, W)
    c = silhouette_metal(H, W, a, (0.07, 0.07, 0.07), 265, H * 0.08, 3.0, 20, 0.25)
    c = c * (0.85 + 0.15 * np.sin(x / W * 60 * math.pi))[..., None]
    return c, a

@tex(1384, 32, 32, 32, (0.565, 0.565, 0.565))
def t1384(H, W):   # framed sepia photograph: a steam locomotive under a mountain range
    x, y = grid(H, W); u, v = x / W, y / H
    sky = 0.80 - 0.2 * v
    mtn = 0.42 + 0.10 * np.sin(u * 9.0) * np.cos(u * 3.3) + 0.03 * fnoise(H, W, 1384, 1.5, ax=1, ay=40)
    img = np.where(v < mtn, sky, 0.45 + 0.1 * fnoise(H, W, 1385, 2.0))
    img = np.where((v > mtn) & (v < mtn + 0.04), 0.95, img)  # snow line
    # locomotive silhouette
    loco = ((u > 0.18) & (u < 0.70) & (v > 0.58) & (v < 0.75)) | ((u > 0.24) & (u < 0.30) & (v > 0.48) & (v < 0.60)) \
        | ((u > 0.56) & (u < 0.70) & (v > 0.50) & (v < 0.60))
    img = np.where(loco, 0.12, img)
    smoke = np.exp(-(((u - 0.27 - (0.48 - v) * 0.6) / 0.06) ** 2)) * (v < 0.50) * (v > 0.15)
    img = img * (1 - 0.0) + 0.25 * smoke * (1 - img)
    for wx in (0.26, 0.40, 0.54, 0.64):
        img = np.where(np.sqrt(((u - wx) / 1.0) ** 2 + ((v - 0.78) / 1.0) ** 2) < 0.045, 0.05, img)
    img = np.where(v > 0.83, 0.35 + 0.1 * np.sin(u * 200), img)  # rails
    img = blur(img.astype(f32), W * 0.002) * (1 + 0.06 * fnoise(H, W, 1386, 0.2))
    c = img[..., None] * col((1.0, 0.92, 0.78))
    # thin frame
    e = np.minimum(np.minimum(u, 1 - u), np.minimum(v, 1 - v))
    c = lerp(c, col((0.92, 0.92, 0.90)), ss(0.05, 0.04, e))
    return lerp(c, col((0.12, 0.10, 0.08)), ss(0.015, 0.01, e))

@tex(1080, 32, 32, 32, (0.414, 0.357, 0.347))
def t1080(H, W):   # steel stanchion with a rust-orange clamp (cut-out edges)
    a = rom_alpha(1080, H, W)
    x, y = grid(H, W); u, v = x / W, y / H
    c = granite(H, W, 1080, [(0.42, 0.42, 0.44), (0.32, 0.32, 0.34), (0.50, 0.50, 0.52)], 1.3)
    for p in (0.20, 0.80):
        c = lerp(c, col((0.70, 0.72, 0.74)) * (0.6 + 0.5 * np.exp(-((u - p) / 0.03) ** 2))[..., None], ss(0.045, 0.03, np.abs(u - p)))
    clamp = (np.abs(v - 0.43) < 0.13) & (np.abs(u - 0.5) < 0.30)
    c = lerp(c, paint_steel(H, W, 1081, (0.62, 0.30, 0.14), 0.1, 0.6), ndimage.gaussian_filter(clamp.astype(f32), 2))
    return c, a

@tex(1082, 64, 16, 16, (0.358, 0.315, 0.291))
def t1082(H, W):   # steel beam with a bolted fish-plate
    x, y = grid(H, W); u, v = x / W, y / H
    c = paint_steel(H, W, 1082, (0.36, 0.31, 0.28), 0.08, 0.5, rust=0.3)
    prof = np.interp(v, [0, 0.15, 0.3, 0.5, 0.7, 0.85, 1.0], [0.2, 1.0, 0.7, 0.4, 0.7, 1.0, 0.2])
    c = c * (0.5 + 0.6 * prof[..., None] if prof.ndim == 2 else 1)
    plate = (np.abs(u - 0.47) < 0.06) & (v > 0.1) & (v < 0.9)
    c = lerp(c, col((0.48, 0.40, 0.34)), ndimage.gaussian_filter(plate.astype(f32), 1.5))
    return c

@tex(284, 64, 32, 16, None)
def t284(H, W):    # format I (intensity = opacity): smeared, scratched window glass
    x, y = grid(H, W)
    g = 0.47 + 0.06 * fnoise(H, W, 284, 1.6, ax=1, ay=3) + 0.05 * fnoise(H, W, 285, 3.0)
    g = g + scratches(H, W, 286, 50, (0.02, 0.10), 0.35)[...] * 0.6 - 0.10 * ss(1.5, 2.5, fnoise(H, W, 287, 2.4))
    return np.repeat(np.clip(g, 0.2, 0.8)[..., None], 3, 2)
@tex(980, 64, 32, 16, None)
def t980(H, W):
    x, y = grid(H, W)
    g = 0.40 + 0.05 * fnoise(H, W, 980, 1.8, ax=4, ay=1) + 0.06 * ss(1.0, 2.5, fnoise(H, W, 981, 2.0))
    g = g + scratches(H, W, 982, 70, (0.02, 0.12), 0.4, ang=0.15) * 0.7 - 0.08 * ss(1.5, 2.5, fnoise(H, W, 983, 2.8))
    return np.repeat(np.clip(g, 0.15, 0.7)[..., None], 3, 2)


# ---- props / fittings on models (doors, crates, consoles, signs) ----------
def gray(c): return np.repeat(luma(c)[..., None], 3, 2)

@tex(1025, 32, 32, 32, (0.198, 0.234, 0.153))
def t1025(H, W):   # olive military door leaf: two recessed panels, ribs, chequer kick plate
    x, y = grid(H, W); u, v = x / W, y / H
    c = paint_steel(H, W, 1025, (0.22, 0.27, 0.16), 0.07, 0.5, rust=0.1)
    hf = np.zeros((H, W), f32)
    for x0 in (0.06, 0.53):
        sd = rect_sdf(x, y, x0 * W, 0.05 * H, (x0 + 0.41) * W, 0.80 * H, 0.015 * W) / W
        hf += -ss(0.0, -0.025, sd) * 0.8
        for yr in (0.28, 0.55):
            rib = np.exp(-((v - yr) / 0.018) ** 2) * (np.abs(u - x0 - 0.205) < 0.17)
            hf += rib.astype(f32) * 1.0
    c = c * shade(hf, 12.0, lo=0.25)[..., None]
    kp = ss(0.855, 0.86, v) * ss(0.985, 0.98, v)
    ch = (np.sin(x / W * 40 * math.pi + y / H * 40 * math.pi * 0) * np.sin(y / H * 40 * math.pi)) 
    dia = np.abs(wrapd(x + y, 0, W / 20)) < W * 0.007
    dia2 = np.abs(wrapd(x - y, W / 40, W / 20)) < W * 0.007
    plate = brushed(H, W, 1026, (0.62, 0.64, 0.66), 'x', 0.08) * (1 + 0.35 * (dia | dia2))[..., None]
    c = lerp(c, plate, kp)
    return c * grime(H, W, 1027, 0.2)

@tex(580, 32, 32, 16, (0.585, 0.585, 0.585))
def t580(H, W):    # door edge: white enamel face into a black rubber seal
    x, y = grid(H, W); u = x / W
    c = lerp(col((0.93, 0.93, 0.92)) * (1 + 0.03 * fnoise(H, W, 580, 2.5))[..., None],
             col((0.05, 0.05, 0.05)) * (1 + 0.15 * fnoise(H, W, 581, 1.5))[..., None], ss(0.40, 0.46, u))
    c = c * (1 - 0.35 * np.exp(-((u - 0.43) / 0.03) ** 2))[..., None] + 0.12 * np.exp(-((u - 0.62) / 0.06) ** 2)[..., None]
    return c

@tex(654, 54, 54, 16, None)
def t654(H, W):    # IA: tinted glass with soft reflections, 40 % opaque
    x, y = grid(H, W)
    g = 0.10 + 0.05 * fnoise(H, W, 654, 2.6, ax=1, ay=6) + 0.10 * ss(0.8, 2.0, fnoise(H, W, 655, 3.0, ax=1, ay=3))
    g = g + 0.10 * np.exp(-((x / W + y / H * 0.3 - 0.55) / 0.05) ** 2)
    g = np.clip(g, 0, 1)
    return np.repeat(g[..., None], 3, 2), np.full((H, W), 0.4, f32)

@tex(618, 64, 64, 16, None)
def t618(H, W):    # format I: dark glass with two chrome glints
    x, y = grid(H, W); v = y / H
    g = 0.05 + 0.03 * fnoise(H, W, 618, 2.0)
    for yc, w in ((0.10, 0.015), (0.31, 0.012)):
        g = g + 0.85 * np.exp(-((v - yc) / w) ** 2) * (0.8 + 0.2 * fnoise(H, W, 619, 1.0, ax=20, ay=1))
    g = g + 0.25 * ss(0.8, 2.5, fnoise(H, W, 620, 1.6, ax=8, ay=1)) * (v < 0.45)
    return np.repeat(np.clip(g, 0, 1)[..., None], 3, 2)

@tex(2676, 32, 32, 16, (0.350, 0.288, 0.282))
def t2676(H, W):   # two weathered steel bars on a dark ground
    x, y = grid(H, W); v = y / H * 2; f = v - np.floor(v)
    bar = ss(0.02, 0.06, f) * ss(0.62, 0.58, f)
    prof = np.sin(np.clip((f - 0.02) / 0.60, 0, 1) * math.pi)
    c = paint_steel(H, W, 2676, (0.46, 0.36, 0.33), 0.12, 0.8, rust=0.5)
    c = c * (0.4 + 0.8 * prof)[..., None]
    return lerp(col((0.04, 0.04, 0.04)), c, bar)

@tex(207, 64, 32, 16, None)
def t207(H, W):    # format I: grey plate with a round pressure gauge
    x, y = grid(H, W); u, v = x / W, y / H
    c = paint_steel(H, W, 207, (0.55, 0.55, 0.55), 0.06, 0.3)
    dx = (x - 0.5 * W) / (0.17 * W); dy = (y - 0.42 * H) / (0.28 * H); d = np.sqrt(dx * dx + dy * dy)
    hf = ss(1.05, 0.95, d)
    c = c * shade(hf, 10.0, lo=0.3)[..., None]
    face = col((0.92, 0.92, 0.90)) * np.ones((H, W, 1), f32)
    ang = np.arctan2(dy, dx)
    ticks = (np.abs(np.sin(ang * 18)) > 0.92) * (d > 0.72) * (d < 0.85) * (ang < 0.3) * (ang > -3.4)
    face = face * (1 - 0.8 * ticks[..., None])
    nd = np.abs(dx * math.sin(-0.5) - dy * math.cos(-0.5)) ; along = dx * math.cos(-0.5) + dy * math.sin(-0.5)
    needle = (nd < 0.045) * (along > -0.1) * (along < 0.75)
    face = face * (1 - 0.9 * needle[..., None])
    c = lerp(c, face, ss(0.90, 0.85, d))
    c = lerp(c, col((0.15, 0.15, 0.15)), ss(0.10, 0.05, d))
    return gray(c)

@tex(319, 64, 32, 16, None)
def t319(H, W):    # format I: steel cabinet with recessed panels
    x, y = grid(H, W)
    c = paint_steel(H, W, 319, (0.54, 0.54, 0.54), 0.04, 0.2)
    hf = np.zeros((H, W), f32)
    for x0, x1, y0, y1 in ((0.02, 0.48, 0.08, 0.45), (0.52, 0.98, 0.08, 0.45), (0.02, 0.32, 0.55, 0.92), (0.36, 0.64, 0.55, 0.92), (0.68, 0.98, 0.55, 0.92)):
        hf -= ss(0.0, -0.012, rect_sdf(x, y, x0 * W, y0 * H, x1 * W, y1 * H, 0.01 * W) / W)
    return gray(c * shade(hf, 8.0, lo=0.3)[..., None])

def hammertone(H, W, seed, base):
    hf = fnoise(H, W, seed, 1.6) * 0.5 + fnoise(H, W, seed + 1, 2.6) * 0.5
    return col(base) * shade(hf * 0.15, 6.0, lo=0.6, hi=1.3)[..., None] * (1 + 0.03 * fnoise(H, W, seed + 2, 0.8))[..., None]

@tex(208, 64, 64, 16, None)
def t208(H, W): return gray(hammertone(H, W, 208, (0.52, 0.52, 0.52)))

@tex(209, 64, 64, 16, None)
def t209(H, W):    # format I: hammertone grey with a pressed drawer pull and card holder
    x, y = grid(H, W)
    c = hammertone(H, W, 209, (0.57, 0.57, 0.57))
    sd = rect_sdf(x, y, 0.14 * W, 0.20 * H, 0.84 * W, 0.80 * H, 0.06 * W) / W
    cup = ss(0.0, -0.05, sd) * ss(0.30, 0.75, y / H)
    hf = -cup * 0.8 + ss(0.004, -0.004, sd) * 0.3
    c = c * shade(hf, 10.0, lo=0.25)[..., None]
    bar = rect_sdf(x, y, 0.20 * W, 0.22 * H, 0.80 * W, 0.29 * H, 0.03 * W) / W
    c = lerp(c, brushed(H, W, 210, (0.80, 0.80, 0.80), 'x', 0.08) * (1 + 0.3 * np.exp(-((y / H - 0.235) / 0.012) ** 2))[..., None], ss(0.003, -0.003, bar))
    card = rect_sdf(x, y, 0.36 * W, 0.40 * H, 0.64 * W, 0.52 * H, 0.0) / W
    c = lerp(c, col((0.88, 0.88, 0.85)), ss(0.002, -0.002, card))
    c = lerp(c, col((0.25, 0.25, 0.25)), text_mask(W, H, [('Б-12', 0.5 * W, 0.46 * H, 0.08 * H)]))
    return gray(c)

@tex(1228, 32, 32, 32, (0.634, 0.475, 0.463))
def t1228(H, W):   # Soviet dangerous-goods placard (newly drawn)
    x, y = grid(H, W); u, v = x / W, y / H
    c = col((0.86, 0.86, 0.84)) * (1 + 0.04 * fnoise(H, W, 1228, 2.5))[..., None]
    def box(x0, y0, x1, y1, cc, r=0.0):
        nonlocal c
        c = lerp(c, col(cc), ss(0.002, -0.002, rect_sdf(x, y, x0 * W, y0 * H, x1 * W, y1 * H, r * W) / W))
    box(0.03, 0.03, 0.97, 0.97, (0.12, 0.12, 0.12)); box(0.045, 0.045, 0.955, 0.955, (0.87, 0.87, 0.85))
    box(0.06, 0.06, 0.27, 0.40, (0.80, 0.12, 0.10))
    box(0.06, 0.45, 0.94, 0.47, (0.15, 0.15, 0.15)); box(0.585, 0.47, 0.60, 0.94, (0.15, 0.15, 0.15))
    tm = text_mask(W, H, [('ОГНЕОПАСНО', 0.48, 0.10, 0.065), ('ГРУЗ', 0.40, 0.19, 0.065), ('ВЗРЫВ', 0.40, 0.28, 0.065), ('1203', 0.43, 0.37, 0.07)][:0] or [])
    tm = text_mask(W, H, [('ОГНЕОПАСНО', 0.47 * W, 0.10 * H, 0.055 * H, 0.85), ('КЛАСС 3', 0.42 * W, 0.19 * H, 0.055 * H, 0.85),
                          ('ООН 1203', 0.43 * W, 0.28 * H, 0.055 * H, 0.85)], fill=0.8)
    c = lerp(c, col((0.12, 0.12, 0.12)), tm)
    num = text_mask(W, H, [('614', 0.82 * W, 0.22 * H, 0.22 * H)])
    c = lerp(c, col((0.86, 0.66, 0.10)), num)
    # diamond with a flame
    dd = (np.abs(u - 0.31) + np.abs(v - 0.70)) / 0.22
    c = lerp(c, col((0.10, 0.10, 0.10)), ss(1.02, 0.99, dd))
    c = lerp(c, col((0.82, 0.14, 0.10)), ss(0.93, 0.90, dd))
    wv = 0.055 * np.sqrt(np.clip((v - 0.57) / 0.18, 0, 1))
    flame = ((np.abs(u - 0.31 - 0.012 * np.sin((v - 0.57) * 30)) < wv) & (v < 0.75)) | (np.sqrt((u - 0.31) ** 2 + (v - 0.75) ** 2) < 0.055)
    c = lerp(c, col((0.08, 0.08, 0.08)), ndimage.gaussian_filter(flame.astype(f32), 1.5))
    c = lerp(c, col((0.95, 0.95, 0.93)), text_mask(W, H, [('ЖД', 0.165 * W, 0.23 * H, 0.13 * H)]))
    c = lerp(c, col((0.80, 0.12, 0.10)), text_mask(W, H, [('3', 0.78 * W, 0.70 * H, 0.46 * H)]))
    wear = ss(1.6, 2.3, fnoise(H, W, 1229, 2.2))
    c = lerp(c, col((0.55, 0.52, 0.48)), wear * 0.6)
    return c * grime(H, W, 1230, 0.2)

@tex(424, 128, 16, 16, None)
def t424(H, W):    # IA: white stencil lettering "ВАДКО" (cut-out)
    x, y = grid(H, W)
    m = text_mask(W, H, [('ВАДКО', 0.5 * W, 0.5 * H, 1.05 * H, 1.55)])
    gaps = np.zeros((H, W), f32)
    m = ndimage.gaussian_filter(m, 0.8)
    wear = ss(1.5, 2.3, fnoise(H, W, 424, 2.0) + 0.3 * fnoise(H, W, 425, 0.7))
    a = ss(0.4, 0.6, m * (1 - 0.8 * wear))
    g = 0.88 + 0.05 * fnoise(H, W, 426, 1.5)
    return np.repeat(g[..., None], 3, 2), a

def crate_wood(H, W, seed, along, base=0.66):
    return gray(wood(H, W, seed, (base, base, base), along, rings=7, ringamp=0.20, streak=0.12, knots=1))

@tex(396, 64, 64, 16, None)
def t396(H, W):    # format I: braced pine crate side
    x, y = grid(H, W); u, v = x / W, y / H
    n = 5; k = np.floor(v * n); t = v * n - k
    c = crate_wood(H, W, 396, 'x') * (1 + 0.10 * np.cos(k * 2.3))[..., None]
    c = c * (0.3 + 0.7 * ss(0.0, 0.03, np.minimum(t, 1 - t)))[..., None]
    fr = (u < 0.07) | (u > 0.93) | (v < 0.06) | (v > 0.94)
    d = np.abs((u - 0.07) - (0.94 - v) * (0.86 / 0.88)) / 1.41
    br = (d < 0.055) & (u > 0.07) & (u < 0.93) & (v > 0.06) & (v < 0.94)
    sh = np.ones((H, W), f32)
    sh *= np.where(br, 1.0, 1 - 0.45 * ss(0.10, 0.055, d))
    c = c * sh[..., None]
    c = np.where(br[..., None], crate_wood(H, W, 397, 'y', 0.74) * 1.05, c)
    frw = crate_wood(H, W, 398, 'y', 0.74)
    frw = np.where(((v < 0.06) | (v > 0.94))[..., None] & ~((u < 0.07) | (u > 0.93))[..., None], crate_wood(H, W, 399, 'x', 0.74), frw)
    c = np.where(fr[..., None], frw, c)
    e = np.minimum(np.minimum(np.abs(u - 0.07), np.abs(u - 0.93)), np.minimum(np.abs(v - 0.06), np.abs(v - 0.94)))
    c = c * (1 - 0.5 * ss(0.01, 0.0, e))[..., None]
    for px, py in ((0.035, 0.03), (0.965, 0.03), (0.035, 0.97), (0.965, 0.97), (0.035, 0.5), (0.965, 0.5)):
        dd = np.sqrt((u - px) ** 2 + (v - py) ** 2) / 0.012
        c = lerp(c, col((0.25, 0.25, 0.25)), ss(1.0, 0.8, dd))
    return gray(c)

@tex(910, 64, 64, 16, None)
def t910(H, W):    # format I: slatted crate (dark gaps between slats)
    x, y = grid(H, W); u, v = x / W, y / H
    n = 7; k = np.floor(u * n); t = u * n - k
    c = crate_wood(H, W, 910, 'y') * (1 + 0.10 * np.cos(k * 1.7))[..., None]
    slat = ss(0.18, 0.24, t) * ss(0.82, 0.76, t)
    c = c * (0.08 + 0.92 * slat)[..., None]
    fr = (v < 0.05) | (v > 0.93)
    c = np.where(fr[..., None], crate_wood(H, W, 911, 'x', 0.72), c)
    c = c * (1 - 0.45 * ss(0.012, 0.0, np.minimum(np.abs(v - 0.05), np.abs(v - 0.93))))[..., None]
    return gray(c)

@tex(1258, 32, 32, 32, (0.329, 0.324, 0.348))
def t1258(H, W):   # radiation / poison warning triangle on a ribbed blue-grey plate
    x, y = grid(H, W); u, v = x / W, y / H
    c = paint_steel(H, W, 1258, (0.30, 0.32, 0.40), 0.06, 0.3)
    c = c * (0.85 + 0.15 * np.sin(u * 14 * math.pi))[..., None]
    tri = np.maximum((np.abs(u - 0.5) * 1.732 - (v - 0.12)) * 0.5, v - 0.88)
    c = lerp(c, col((0.06, 0.06, 0.05)), ss(0.004, -0.002, tri))
    c = lerp(c, col((0.88, 0.74, 0.16)), ss(-0.030, -0.036, tri))
    # skull & crossbones
    sk = np.sqrt(((u - 0.5) / 0.11) ** 2 + ((v - 0.52) / 0.10) ** 2)
    jaw = rect_sdf(x, y, 0.44 * W, 0.56 * H, 0.56 * W, 0.66 * H, 0.02 * W) / W
    m = np.maximum(ss(1.04, 0.96, sk), ss(0.003, -0.003, jaw))
    for sgn in (1, -1):
        d, _ = seg_dist(x, y, (0.5 - 0.17 * sgn) * W, 0.62 * H, (0.5 + 0.17 * sgn) * W, 0.78 * H)
        m = np.maximum(m, ss(0.025, 0.018, d / W))
        for ex, ey in (((0.5 - 0.17 * sgn), 0.62), ((0.5 + 0.17 * sgn), 0.78)):
            m = np.maximum(m, ss(0.033, 0.026, np.sqrt((u - ex) ** 2 + (v - ey) ** 2)))
    eyes = np.minimum(np.sqrt(((u - 0.455) / 0.03) ** 2 + ((v - 0.51) / 0.035) ** 2), np.sqrt(((u - 0.545) / 0.03) ** 2 + ((v - 0.51) / 0.035) ** 2))
    m = m * (1 - ss(1.05, 0.9, eyes))
    c = lerp(c, col((0.07, 0.06, 0.05)), m)
    return c * grime(H, W, 1259, 0.2)

@tex(1528, 32, 32, 16, (0.593, 0.324, 0.236))
def t1528(H, W):   # oxide-red painted steel panel, shadowed top lip
    x, y = grid(H, W); v = y / H
    c = paint_steel(H, W, 1528, (0.62, 0.33, 0.24), 0.08, 0.6, rust=0.3)
    c = c * (1 - 0.45 * ss(0.20, 0.10, v))[..., None] * (1 - 0.3 * ss(0.85, 1.0, v))[..., None]
    return c

@tex(661, 32, 32, 16, (0.379, 0.373, 0.204))
def t661(H, W):    # olive-brass spherical tank / lamp globe
    x, y = grid(H, W); u, v = x / W - 0.5, y / H - 0.5
    d = np.sqrt(u * u + v * v) / 0.49
    z = np.sqrt(np.clip(1 - d * d, 0, 1))
    nx, ny = u / 0.49, v / 0.49
    L = np.array([-0.45, -0.55, 0.70]); L /= np.linalg.norm(L)
    lam = np.clip(nx * L[0] + ny * L[1] + z * L[2], 0, 1)
    c = col((0.52, 0.50, 0.26)) * (0.25 + 0.95 * lam)[..., None] * (1 + 0.10 * fnoise(H, W, 661, 2.0))[..., None]
    c = c + 0.5 * (lam ** 30)[..., None] + 0.25 * np.exp(-((v - 0.02) / 0.03) ** 2)[..., None] * (d < 1)[..., None]
    return lerp(col((0.02, 0.02, 0.02)), c, ss(1.01, 0.98, d))

@tex(44, 64, 32, 16, None)
def t44(H, W):     # format I: whitewashed panel, scuffed, dark skirting line
    x, y = grid(H, W); v = y / H
    g = 0.84 + 0.04 * fnoise(H, W, 44, 2.2) - 0.25 * ss(1.4, 2.4, fnoise(H, W, 45, 2.0) + 0.4 * fnoise(H, W, 46, 0.6))
    g = np.where(v > 0.92, 0.12, g)
    g = np.where(v < 0.03, 0.95, g)
    return np.repeat(np.clip(g, 0, 1)[..., None], 3, 2)

@tex(645, 16, 32, 32, (0.288, 0.288, 0.288))
def t645(H, W):    # cast steel strip with a domed knob
    x, y = grid(H, W)
    c = hammertone(H, W, 645, (0.30, 0.30, 0.30))
    d = np.sqrt(((x - 0.5 * W) / W) ** 2 + ((y - 0.56 * H) / W) ** 2) / 0.22
    hf = np.sqrt(np.clip(1 - d * d, 0, 1))
    c = c * shade(hf, 12.0, lo=0.25)[..., None] + 0.3 * spec(hf, 12, 30)[..., None]
    return c

@tex(1775, 32, 32, 16, (0.100, 0.100, 0.100))
def t1775(H, W):   # black leatherette panel with a chrome strip
    x, y = grid(H, W); v = y / H
    c = col((0.10, 0.10, 0.10)) * (1 + 0.15 * fnoise(H, W, 1775, 0.9))[..., None]
    m = ss(0.87, 0.88, v) * ss(0.93, 0.92, v)
    return lerp(c, col((0.75, 0.78, 0.82)) * (0.5 + 0.6 * np.sin(np.clip((v - 0.87) / 0.06, 0, 1) * math.pi))[..., None], m)

def navy_panel(H, W, seed, base):
    x, y = grid(H, W); v = y / H
    c = velvet(H, W, seed, base, 0.20)
    m = ss(0.90, 0.905, v) * ss(0.94, 0.935, v)
    c = lerp(c, col((0.75, 0.62, 0.35)) * (0.6 + 0.5 * np.sin(np.clip((v - 0.90) / 0.04, 0, 1) * math.pi))[..., None], m)
    return c

@tex(1777, 32, 48, 16, (0.031, 0.139, 0.257))
def t1777(H, W): return navy_panel(H, W, 1777, (0.04, 0.15, 0.28))

@tex(1778, 32, 48, 16, (0.115, 0.196, 0.249))
def t1778(H, W):   # navy panel with a brass wall lamp
    x, y = grid(H, W); u, v = x / W, y / H
    c = navy_panel(H, W, 1778, (0.05, 0.16, 0.28))
    plate = rect_sdf(x, y, 0.20 * W, 0.79 * H, 0.80 * W, 0.84 * H, 0.01 * W) / W
    c = lerp(c, col((0.70, 0.56, 0.28)), ss(0.003, -0.003, plate))
    d = np.sqrt(((u - 0.5) / 0.28) ** 2 + ((v - 0.70) / 0.12) ** 2)
    dome = np.sqrt(np.clip(1 - d * d, 0, 1)) * (v < 0.78)
    shadec = col((0.96, 0.90, 0.60)) * (0.6 + 0.6 * dome)[..., None]
    c = lerp(c, shadec, ss(1.03, 0.97, d) * (v < 0.78))
    glow = np.exp(-(((u - 0.5) / 0.30) ** 2 + ((v - 0.66) / 0.18) ** 2))
    return c + 0.10 * glow[..., None] * col((1.0, 0.85, 0.5))

@tex(836, 96, 48, 16, None)
def t836(H, W):    # format I: terminal keyboard (newly laid out)
    x, y = grid(H, W); u, v = x / W, y / H
    c = np.full((H, W, 3), 0.62, f32) * (1 + 0.03 * fnoise(H, W, 836, 2.0))[..., None]
    rows = [(0.08, 14, 0.0), (0.24, 14, 0.02), (0.40, 13, 0.035), (0.56, 12, 0.05), (0.72, 1, 0.25)]
    kw, kh = 0.054, 0.13
    for ry, n, off in rows:
        for i in range(n):
            w = kw if n > 1 else 0.40
            x0 = 0.02 + off + i * (kw + 0.006)
            if x0 + w > 0.80: break
            sd = rect_sdf(x, y, x0 * W, ry * H, (x0 + w) * W, (ry + kh) * H, 0.008 * W) / W
            key = ss(0.002, -0.002, sd)
            top = ss(-0.004, -0.010, sd)
            c = lerp(c, np.full_like(c, 0.30), key * 0.9)
            c = lerp(c, np.full_like(c, 0.92), top)
    # numeric pad
    for r_ in range(4):
        for cc in range(3):
            x0 = 0.83 + cc * 0.055; y0 = 0.08 + r_ * 0.16
            sd = rect_sdf(x, y, x0 * W, y0 * H, (x0 + kw) * W, (y0 + kh) * H, 0.008 * W) / W
            c = lerp(c, np.full_like(c, 0.30), ss(0.002, -0.002, sd) * 0.9)
            c = lerp(c, np.full_like(c, 0.88), ss(-0.004, -0.010, sd))
    c = c * (1 - 0.4 * ss(0.92, 1.0, v))[..., None]
    return c

@tex(468, 64, 48, 16, None)
def t468(H, W):    # format I: hammertone cabinet side with bright folded edges
    x, y = grid(H, W); v = y / H
    c = hammertone(H, W, 468, (0.58, 0.58, 0.58))
    c = c * (1 + 0.35 * np.exp(-((v - 0.015) / 0.012) ** 2) + 0.30 * np.exp(-((v - 0.985) / 0.012) ** 2))[..., None]
    return gray(c)

def console(H, W, seed, parts):
    x, y = grid(H, W); u, v = x / W, y / H
    c = hammertone(H, W, seed, (0.56, 0.56, 0.56))
    c = c * (1.12 - 0.35 * np.sqrt(u * u + v * v) / 1.41)[..., None]      # soft falloff from the top-left
    e = np.minimum(np.minimum(u, 1 - u), np.minimum(v, 1 - v))
    c = c * (1 - 0.35 * ss(0.03, 0.0, e))[..., None]
    def vent(x0, y0, n, w=0.022, h=0.12):
        nonlocal c
        for i in range(n):
            sd = rect_sdf(x, y, (x0 + i * w * 1.8) * W, y0 * H, (x0 + i * w * 1.8 + w) * W, (y0 + h) * H, 0.004 * W) / W
            c = c * (1 - 0.8 * ss(0.002, -0.002, sd))[..., None]
    for p in parts:
        if p[0] == 'vent': vent(*p[1:])
        elif p[0] == 'label':
            x0, y0, x1, y1, txt = p[1:]
            c = lerp(c, np.full_like(c, 0.85), ss(0.002, -0.002, rect_sdf(x, y, x0 * W, y0 * H, x1 * W, y1 * H, 0.0) / W))
            c = lerp(c, np.full_like(c, 0.2), text_mask(W, H, [(txt, (x0 + x1) / 2 * W, (y0 + y1) / 2 * H, (y1 - y0) * 0.55 * H)]))
        elif p[0] == 'bolt':
            x0, y0, x1, y1 = p[1:]
            c = lerp(c, np.full_like(c, 0.92), ss(0.002, -0.002, rect_sdf(x, y, x0 * W, y0 * H, x1 * W, y1 * H, 0.0) / W))
            tri = ((np.abs(u - (x0 + x1) / 2) * 2.0 + (v - y1)) * -1) > 0
            zz = np.abs((u - (x0 + x1) / 2) + (v - (y0 + y1) / 2) * 0.5) < 0.012
            c = lerp(c, np.full_like(c, 0.1), (zz & (v > y0 + 0.01) & (v < y1 - 0.01)).astype(f32))
        elif p[0] == 'buttons':
            x0, y0, n, m_ = p[1:]
            for i in range(n):
                for j in range(m_):
                    d = np.sqrt((u - x0 - i * 0.06) ** 2 + (v - y0 - j * 0.06) ** 2) / 0.018
                    c = c * shade(np.sqrt(np.clip(1 - d * d, 0, 1)), 8.0, lo=0.3)[..., None]
                    c = lerp(c, np.full_like(c, 0.2 if (i + j) % 2 else 0.85), ss(0.7, 0.5, d))
        elif p[0] == 'screen':
            x0, y0, x1, y1 = p[1:]
            sd = rect_sdf(x, y, x0 * W, y0 * H, x1 * W, y1 * H, 0.03 * W) / W
            bez = ss(0.04, 0.0, sd) * ss(-0.01, 0.0, sd)
            c = c * (1 - 0.3 * bez)[..., None]
            scr = 0.03 + 0.05 * np.exp(-(((u - (x0 + x1) / 2) / 0.4) ** 2 + ((v - (y0 + y1) / 2) / 0.4) ** 2)) + 0.03 * (np.sin(v * 400) > 0.6)
            c = lerp(c, np.repeat(scr[..., None], 3, 2), ss(0.002, -0.002, sd))
    return gray(c)

@tex(1448, 64, 64, 16, None)
def t1448(H, W): return console(H, W, 1448, [('vent', 0.62, 0.06, 6), ('label', 0.05, 0.56, 0.32, 0.70, 'ЭВМ-4'), ('bolt', 0.76, 0.48, 0.86, 0.62), ('vent', 0.05, 0.82, 6), ('buttons', 0.60, 0.80, 4, 2)])
@tex(1449, 64, 64, 16, None)
def t1449(H, W):
    c = console(H, W, 1449, [('screen', 0.06, 0.05, 0.94, 0.86), ('buttons', 0.55, 0.93, 6, 1)])
    return c
@tex(1450, 64, 64, 16, None)
def t1450(H, W): return console(H, W, 1450, [('vent', 0.58, 0.06, 7), ('label', 0.08, 0.86, 0.36, 0.94, 'ПУЛЬТ 2')])
@tex(1451, 64, 64, 16, None)
def t1451(H, W): return console(H, W, 1451, [('vent', 0.62, 0.62, 7, 0.022, 0.26), ('vent', 0.05, 0.84, 4)])

# ==================================================================== main ==
_shade, _spec = shade, spec
_KS = [1.0]
def shade(hf, k, **kw): return _shade(hf, k * _KS[0], **kw)
def spec(hf, k, p=30.0, **kw): return _spec(hf, k * _KS[0], p, **kw)

def luma(c): return c[..., 0] * 0.299 + c[..., 1] * 0.587 + c[..., 2] * 0.114

# brightness targets for the intensity (I / IA) textures, so the game's
# shading lands where the level was lit for
IMEAN = {284: 0.50, 980: 0.41, 618: 0.14, 207: 0.47, 319: 0.50, 208: 0.44, 209: 0.41, 396: 0.58, 910: 0.40,
         44: 0.72, 836: 0.78, 468: 0.59, 1448: 0.23, 1449: 0.16, 1450: 0.32, 1451: 0.32, 654: 0.11}

def run():
    done = []
    for num in sorted(D):
        if ONLY and num not in ONLY: continue
        fn, rw, rh, k, mean = D[num]
        W, H = rw * k, rh * k
        _KS[0] = max(W, H) / 64.0
        t0 = time.time()
        out = fn(H, W)
        rgb, a = (out if isinstance(out, tuple) else (out, None))
        rgb = np.clip(np.nan_to_num(rgb.astype(f32)), 0, 4)
        if mean is None and num in IMEAN:
            rgb = rgb * (IMEAN[num] / max(1e-4, float(luma(rgb).mean())))
        if mean is not None:
            m = (a > 0.5) if a is not None else np.ones((H, W), bool)
            cur = rgb[m].mean(0); tgt = np.array(mean, f32)
            gl = (tgt @ [0.299, 0.587, 0.114]) / max(1e-4, cur @ [0.299, 0.587, 0.114])
            rgb = rgb * gl
            cur = rgb[m].mean(0)
            gc = np.clip((tgt + 0.02) / (cur + 0.02), 0.6, 1.6) ** 0.5
            rgb = rgb * gc[None, None, :]
        save_bmp('%s/t%05d.bmp' % (OUT, num), rgb, a)
        pv = to_u8(rgb if a is None else lerp(col((1, 0, 1)), rgb, a))
        Image.fromarray(pv).resize((256 * rw // max(rw, rh), 256 * rh // max(rw, rh)), Image.LANCZOS).save('%s/prev/t%05d.png' % (OUT, num))
        print('t%05d %dx%d %s %.1fs' % (num, W, H, 'A' if a is not None else '-', time.time() - t0), flush=True)
        done.append(num)
    return done

if __name__ == '__main__':
    run()
