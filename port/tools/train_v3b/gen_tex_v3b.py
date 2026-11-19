# Train v3b: photoreal rework of the Train textures.
# Re-uses the v3 designs (same UV layouts, cut-outs and brightness targets) but
# swaps every material primitive for photo-based materials (photomat.py,
# generated photos, no game data) and redraws the prominent surfaces
# (padded walls, tufted seats, wallpapers, floors). Key surfaces at 2048.
#
# Usage: python3 gen_tex_v3b.py OUT [ROMPNG_DIR] [ids...]
import sys, os, math
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'train_v3'))
import numpy as np
import gen_tex_v3 as G
import photomat as P
from texlib import fnoise, grid, ss, col, lerp, wrapd, f32, R, scratches, blur

def _lumc(c): return c[0] * 0.299 + c[1] * 0.587 + c[2] * 0.114
def _sat(c): return (max(c) - min(c)) / (max(c) + 1e-4)

# ---------------------------------------------------------------- materials --
def wood(H, W, seed, base, along='y', rings=9.0, ringamp=0.16, streak=0.08, knots=0, dark=0.0):
    b = tuple(base)
    if b == (1, 1, 1) or b == (1.0, 1.0, 1.0): name = 'oak'
    elif _lumc(b) < 0.27 and b[0] > b[2] * 1.5: name = 'mahogany'
    elif _sat(b) < 0.30: name = 'oldwood'
    else: name = 'oak'
    rot = (along != 'y')
    c = P.tinted(name, H, W, b, seed, 1, rot, amt=1.25, keep_hue=0.5)
    sc = scratches(H, W, seed + 77, 25, (0.02, 0.08), 0.18)
    return c * (1 + sc)[..., None] * (1 - 0.10 * ss(0.5, 2.5, fnoise(H, W, seed + 4, 3.0)))[..., None]

def _rustmask(H, W, seed):
    p = P.photo('olive_steel', H, W, seed + 9)
    return np.clip((p[..., 0] - p[..., 1]) * 6.0, 0, 1)

def paint_steel(H, W, seed, base, mott=0.06, chips=0.0, chipcol=(0.33, 0.31, 0.29), rust=0.0):
    green = base[1] > base[0] * 1.05 and base[1] > base[2] * 1.1
    name = 'olive_steel' if (green and rust > 0) else 'grey_steel'
    d = P.detail(name, H, W, seed, 1, False, amt=0.6 + 0.8 * min(1, chips + 0.3), keep_hue=0.0)
    c = col(base) * d
    if rust or green:
        m = _rustmask(H, W, seed) * min(1.0, 0.25 + rust * 4)
        c = lerp(c, col((0.30, 0.15, 0.07)) * (0.7 + 0.6 * d[..., :1]), m * 0.85)
    c = c * (1 + mott * 0.6 * fnoise(H, W, seed, 2.8))[..., None]
    c = c * (1 + scratches(H, W, seed + 8, 40, (0.01, 0.06), 0.25))[..., None]
    return c

def brushed(H, W, seed, base, along='y', amt=0.10):
    return col(base) * P.detail('brushed', H, W, seed, 1, along != 'y', amt=min(2.5, amt * 14), keep_hue=0)

def weave(H, W, seed, base, threads=180, amt=0.10):
    rep = max(1, int(round(threads / 200)))
    return col(base) * P.detail('grey_canvas', H, W, seed, rep, False, amt=min(1.6, amt * 9), keep_hue=0)

def velvet(H, W, seed, base, nap=0.14):
    return col(base) * P.detail('blue_velvet', H, W, seed, 1, False, amt=min(1.6, nap * 7), keep_hue=0)

def granite(H, W, seed, cols, beta=1.3):
    m = np.mean(np.array(cols, f32), 0)
    if m[0] > m[1] * 1.3: name = 'granite'
    elif _lumc(m) < 0.30: name = 'ballast'
    elif _sat(m) > 0.10: name = 'leather_tan'      # pressed fibre board
    else: name = 'terrazzo'
    return P.tinted(name, H, W, tuple(m * 1.0), seed, 1, False, amt=1.0, keep_hue=0.6 if name == 'granite' else 0.15)

def hammertone(H, W, seed, base):
    return col(base) * P.detail('hammertone', H, W, seed, 1, False, amt=1.0, keep_hue=0)

def rough_metal(h, w, seed, base, var=0.08, scale=1.0):
    return col(base) * P.detail('grey_steel', h, w, seed, 1, False, amt=0.5 + 3 * var, keep_hue=0)

def grime(h, w, seed, amt=0.25, beta=3.0):
    g = ss(0.3, 2.2, fnoise(h, w, seed, beta)) * 0.7 + 0.3 * ss(0.0, 2.0, fnoise(h, w, seed + 1, 1.6))
    return (1 - amt * 1.2 * g)[..., None]

def damask_bg(H, W, seed, base):
    b = tuple(base)
    name = 'blue_silk' if b[2] > b[1] else 'green_silk'
    return P.tinted(name, H, W, b, seed, 1, False, amt=1.3, keep_hue=0.0)

# ----------------------------------------------- redrawn prominent surfaces --
def _wrapsafe(fn, a):
    """run a non-periodic filter (gradient/blur) so the result tiles: blend the
    plain result with copies computed on half-shifted inputs near the edges"""
    H, W = a.shape[:2]
    x, y = grid(H, W)
    wx = np.abs(np.cos(math.pi * x / W)) ** 2; wy = np.abs(np.cos(math.pi * y / H)) ** 2
    out = 0
    for sy, py in ((0, 1 - wy), (H // 2, wy)):
        for sx, px in ((0, 1 - wx), (W // 2, wx)):
            r = np.roll(np.roll(fn(np.roll(np.roll(a, sy, 0), sx, 1)), -sy, 0), -sx, 1)
            out = out + r * (py * px if r.ndim == 2 else (py * px)[..., None])
    return out

def quilt(H, W, seed, base, grey=False, n=2):
    """v3b: deep-buttoned (Chesterfield) padding, twice as dense as the ROM
    quilt: covered buttons, radial folds pulled into each button, puffy
    per-pillow loft, leatherette/canvas photo surface; all filters wrap-safe"""
    x, y = grid(H, W)
    a = x / W * n + y / H * n; b = x / W * n - y / H * n
    ia = np.floor(a); ib = np.floor(b)
    fa = a - ia; fb = b - ib
    rng = np.random.RandomState(seed)
    loft = rng.uniform(0.85, 1.15, (2 * n + 2, 2 * n + 2)).astype(f32)
    lf = loft[(ia % n).astype(int), (ib % n).astype(int)]   # periodic: a,b shift by n per tile
    pil = (np.clip(np.sin(math.pi * fa), 0, 1) * np.clip(np.sin(math.pi * fb), 0, 1)) ** 0.45
    du = np.minimum(fa, 1 - fa); dv = np.minimum(fb, 1 - fb)
    vd = np.sqrt(du ** 2 + dv ** 2)                    # lattice distance to the nearest button
    ang = np.arctan2(dv - 0.0, du - 0.0)
    folds = 0.09 * np.cos(ang * 8 + 2 * fnoise(H, W, seed + 6, 3.0)) * ss(0.40, 0.04, vd) * ss(0.015, 0.07, vd)
    seamd = np.minimum(du, dv)
    pinch = -0.10 * ss(0.05, 0.0, seamd) * ss(0.30, 0.10, vd)   # fabric pulled along the button lines
    wr = 0.04 * fnoise(H, W, seed + 3, 3.4) + 0.01 * fnoise(H, W, seed + 4, 2.6)
    hf = pil * lf + folds + pinch + wr * (0.3 + pil)
    hf = _wrapsafe(lambda t: blur(t, W / 1024.0 * 2.5), hf)
    if grey: c = P.tinted('grey_canvas', H, W, base, seed, 2, amt=0.8, keep_hue=0)
    else: c = P.tinted('leather_tan', H, W, base, seed, 2, amt=0.5, keep_hue=0.4)
    sh = _wrapsafe(lambda t: G.shade(t, 2.2 * n, lo=0.25), hf)
    c = c * sh[..., None] * (0.55 + 0.45 * pil[..., None])
    c = c + (0.10 if grey else 0.20) * _wrapsafe(lambda t: G.spec(t, 1.8 * n, 12 if grey else 18), hf)[..., None] * col(base)
    d = vd / 0.055                                      # button radius 0.055 lattice
    bt = ss(1.05, 0.85, d); ring = ss(2.2, 1.0, d) * (1 - bt)
    c = c * (1 - 0.55 * ring)[..., None]
    btn = col(base) * 0.55 * np.clip(1.5 - 0.8 * d, 0.6, 1.5)[..., None]
    c = lerp(c, btn, bt)
    return c * grime(H, W, seed + 11, 0.12)

def tufted(H, W, seed, base, nx, ny, depth=1.0, button=(0.18, 0.15, 0.10), fabric='velvet', sheen=0.0):
    """deep-buttoned upholstery: soft diamond pillows, folds between buttons"""
    x, y = grid(H, W)
    a = x / W * nx + y / H * ny; b = x / W * nx - y / H * ny
    fa = a - np.floor(a); fb = b - np.floor(b)
    pil = (np.sin(math.pi * fa) * np.sin(math.pi * fb)) ** 0.5
    du = np.minimum(fa, 1 - fa); dv = np.minimum(fb, 1 - fb)
    vd = np.sqrt(du ** 2 + dv ** 2)                       # distance to a button (lattice units)
    ang = np.arctan2(dv, du)
    folds = 0.10 * np.cos(ang * 6) * ss(0.35, 0.05, vd) * ss(0.02, 0.08, vd)
    wr = 0.05 * fnoise(H, W, seed + 3, 2.4)
    hf = blur(pil * depth + folds + wr * pil, W / 1024.0 * 3)
    if fabric == 'velvet': c = P.tinted('blue_velvet', H, W, base, seed, 1, amt=0.8, keep_hue=0)
    else: c = P.tinted('leather_tan', H, W, base, seed, 3, amt=0.45, keep_hue=0.2)
    sh = G.shade(hf, 1.0 * max(nx, ny) / 4, lo=0.3)
    c = c * sh[..., None] * (0.50 + 0.50 * pil[..., None])
    c = c + (sheen + 0.08) * G.spec(hf, 1.6 * max(nx, ny) / 4, 8)[..., None] * col(base) * 1.6
    cellw = W / nx / 2
    d = vd * W / nx / 2 * 1.414 / (cellw * 0.13)
    bt = ss(1.5, 1.3, d); ring = ss(2.8, 1.4, d) * (1 - bt)
    c = c * (1 - 0.6 * ring)[..., None]
    btn = col(button) * np.clip(1.4 - 0.6 * d, 0.5, 1.4)[..., None]
    return lerp(c, btn, bt)

for name in ('wood', 'paint_steel', 'brushed', 'weave', 'velvet', 'granite', 'hammertone',
             'rough_metal', 'grime', 'damask_bg', 'quilt', 'tufted'):
    setattr(G, name, globals()[name])

# ----------------------------------------------------- direct redesigns -----
def _set(num, fn):
    f, rw, rh, k, mean = G.D[num]; G.D[num] = (fn, rw, rh, k, mean)

_set(175, lambda H, W: P.tinted('carpet', H, W, (0.17, 0.13, 0.14), 175, 1, amt=1.2, keep_hue=0.3)
     * (1 - 0.18 * ss(0.0, 2.0, fnoise(H, W, 176, 2.5)))[..., None])
_set(760, lambda H, W: P.tinted('granite', H, W, (0.41, 0.23, 0.21), 760, 1, amt=1.0, keep_hue=0.7)
     + 0.03 * ss(1.0, 2.5, fnoise(H, W, 761, 3.0))[..., None])
_set(1429, lambda H, W: P.tinted('terrazzo', H, W, (0.47, 0.47, 0.47), 1429, 1, amt=1.1, keep_hue=0.2) * grime(H, W, 1430, 0.15))

_old1433 = G.D[1433][0]
def t1433(H, W):
    x, y = grid(H, W)
    c = P.tinted('ballast', H, W, (0.24, 0.24, 0.25), 1433, 1, amt=1.2, keep_hue=0.3)
    return c * (1 - 0.65 * ss(0.3, 1.0, y / H))[..., None]
_set(1433, t1433)

# 2048 on the surfaces that fill the screen; everything else stays 1024
BIG = [227, 228, 1204, 1426, 229, 1427, 1428, 1486, 1485, 1066, 1067, 1509, 175, 1429, 1532]
for n in BIG:
    f, rw, rh, k, mean = G.D[n]
    G.D[n] = (f, rw, rh, max(k, 2048 // max(rw, rh)), mean)

if __name__ == '__main__':
    G.run()
