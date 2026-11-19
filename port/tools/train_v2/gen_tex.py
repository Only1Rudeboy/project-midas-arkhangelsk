# Train v2: procedural (newly authored, not upscaled) materials for room 54,
# the helicopter transport wagon. Writes
#   HD pictures  -> <out>/tNNNNN.bmp  (Data/Textures/Base replacements, 1024-2048 px)
#   previews     -> <out>/prev/*.jpg
#   low-res base -> port/src/port_trainpatch_tex.h (32x32 RGBA5551, area-averaged
#                   from the same HD picture; used when no BMP is installed)
# Everything is periodic (FFT noise, wrapped stamps) so it tiles seamlessly.
import numpy as np, sys, os, math
from PIL import Image, ImageDraw, ImageFont

OUT = sys.argv[1] if len(sys.argv) > 1 else '/workspace/ge/train/v2/work/tex'
HDR = '/workspace/train_wt/port/src/port_trainpatch_tex.h'
FONT = '/usr/share/fonts/truetype/sand-box/google/Fira Sans Extra Condensed/FiraSansExtraCondensed-Bold.ttf'
QUICK = os.environ.get('QUICK') == '1'          # half-size, for iteration
os.makedirs(OUT + '/prev', exist_ok=True)
f32 = np.float32

def R(seed): return np.random.default_rng(seed)

def fnoise(n, seed, beta=2.0, ax=1.0, ay=1.0, fmin=0.0):
    """periodic 1/f^beta noise, n x n, unit std. ax/ay > 1 = smoother along that axis"""
    w = R(seed).standard_normal((n, n)).astype(f32)
    F = np.fft.rfft2(w)
    fy = np.fft.fftfreq(n)[:, None] * n; fx = np.fft.rfftfreq(n)[None, :] * n
    f = np.sqrt((fx * ax) ** 2 + (fy * ay) ** 2); f[0, 0] = 1
    F = F / f ** (beta / 2); F[0, 0] = 0
    if fmin: F[f < fmin] = 0
    o = np.fft.irfft2(F, s=(n, n)).astype(f32)
    o -= o.mean(); o /= (o.std() + 1e-9)
    return o

def blur(a, s):
    """periodic gaussian blur (FFT), sigma s px"""
    n = a.shape[0]
    fy = np.fft.fftfreq(n)[:, None]; fx = np.fft.rfftfreq(n)[None, :]
    g = np.exp(-2 * (math.pi * s) ** 2 * (fx ** 2 + fy ** 2)).astype(f32)
    if a.ndim == 2: return np.fft.irfft2(np.fft.rfft2(a) * g, s=a.shape).astype(f32)
    return np.stack([blur(a[..., c], s) for c in range(a.shape[2])], -1)

def shade(h, k, L=(-0.45, -0.55, 0.70)):
    """lambert from a height field (periodic); light from upper left; flat = 1"""
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * k
    gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * k
    L = np.array(L, f32); L /= np.linalg.norm(L)
    d = (-gx * L[0] - gy * L[1] + L[2]) / np.sqrt(gx * gx + gy * gy + 1)
    return np.clip(d / L[2], 0.25, 1.6)

def ss(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t)

def grid(n):
    y, x = np.mgrid[0:n, 0:n].astype(f32); return x, y

def wrapd(a, c, n):
    d = a - c; return d - n * np.round(d / n)

def col(c): return np.array(c, f32)[None, None, :]

def stamp(acc, n, cx, cy, r, fn):
    """apply fn(dx, dy, sub-view) on a wrapped window around (cx,cy)"""
    r = int(math.ceil(r)); x0 = int(cx) - r; y0 = int(cy) - r
    ys = np.arange(y0, y0 + 2 * r + 1) % n; xs = np.arange(x0, x0 + 2 * r + 1) % n
    dy = (np.arange(y0, y0 + 2 * r + 1) - cy)[:, None].astype(f32)
    dx = (np.arange(x0, x0 + 2 * r + 1) - cx)[None, :].astype(f32)
    for a in acc:
        pass
    return np.ix_(ys, xs), dx, dy

# ------------------------------------------------------------------ wood --
def planks(n, nplank, seed, base, tint_var, gap, bolts, bolt_r, nail=False, oil=0.0, worn=0.5):
    r = R(seed); x, y = grid(n)
    pw = n / nplank
    k = np.floor(y / pw).astype(int); ty = (y - k * pw) / pw          # 0..1 across plank
    # butt joints: 1 or 2 per plank per tile, staggered
    seg = np.zeros((n, n), int); jdist = np.full((n, n), 1e9, f32)
    joints = []
    for p in range(nplank):
        js = sorted(r.uniform(0, n, size=r.integers(1, 3)))
        joints.append(js)
        rows = (k == p)
        for j in js:
            d = np.abs(wrapd(x, j, n)); jdist = np.where(rows, np.minimum(jdist, d), jdist)
        s = np.zeros((n,), int)
        for j in js: s += (np.arange(n) >= j)
        seg[rows] = (s[None, :].repeat(n, 0))[rows] % len(js) + p * 3
    nseg = nplank * 3
    warm = r.normal(0, tint_var * 0.35, nseg).astype(f32)
    tint = warm[:, None] * np.array([1.0, 0.55, 0.1], f32)[None, :]
    bright = 1 + r.normal(0, tint_var, nseg).astype(f32)
    freq = r.uniform(5, 13, nseg).astype(f32); ph = r.uniform(0, 6.28, nseg).astype(f32)
    # grain
    lowdisp = fnoise(n, seed + 1, 2.5, ax=10, ay=1) * 0.35
    streak = fnoise(n, seed + 2, 1.2, ax=24, ay=1)
    fine = fnoise(n, seed + 3, 0.6, ax=6, ay=1)
    # knots
    kdist = np.zeros((n, n), f32)
    for _ in range(int(nplank * 0.5)):
        cx, cy = r.uniform(0, n), (r.integers(0, nplank) + r.uniform(0.3, 0.7)) * pw
        rx, ry = r.uniform(0.25, 0.6) * pw, r.uniform(0.08, 0.18) * pw
        d = (wrapd(x, cx, n) / rx) ** 2 + (wrapd(y, cy, n) / ry) ** 2
        kdist += np.exp(-d * 1.5)
    phase = freq[seg] * (ty + lowdisp + 0.6 * kdist) * 6.283 + ph[seg]
    rings = 0.5 + 0.5 * np.sin(phase)
    rings = rings ** 3
    g = 1 + 0.07 * streak + 0.035 * fine - 0.16 * rings - 0.35 * ss(0.4, 1.4, kdist)
    c = col(base) * (bright[seg][..., None] + tint[seg]) * g[..., None]
    # height: plank faces, chamfered/rounded edges, gaps and joints
    gp = gap / pw
    edge = np.minimum(ty, 1 - ty)
    h = ss(0, gp * 2.2, edge) * ss(0, gap * 1.5, jdist)
    h += 0.04 * fnoise(n, seed + 4, 2.8) + 0.02 * streak
    sh = shade(h, 14.0)
    gapm = 1 - (1 - ss(0, gp * 1.1, edge) * ss(0, gap * 0.8, jdist))
    c = c * sh[..., None]
    c = c * (0.12 + 0.88 * gapm[..., None])                            # dark gaps
    # wear & dirt
    dirt = fnoise(n, seed + 5, 3.0)
    c *= (1 + 0.10 * dirt)[..., None]
    grime = 1 - ss(0.25, 0.0, edge) * 0.25                               # dirt collects at plank edges
    c *= grime[..., None]
    if oil:
        o = ss(0.9, 2.2, fnoise(n, seed + 6, 3.2)) * oil
        c *= (1 - 0.55 * o)[..., None]
        c = c * (1 - 0.15 * o[..., None]) + 0.0
    # scratches along the planks
    sc = np.zeros((n, n), f32)
    for _ in range(int(60 * worn)):
        cy = r.uniform(0, n); cx = r.uniform(0, n); L = r.uniform(0.05, 0.3) * n; a = r.normal(0, 0.03)
        t = wrapd(x, cx, n); m = (np.abs(t) < L / 2)
        d = np.abs(wrapd(y, cy + a * t, n))
        sc = np.maximum(sc, m * np.exp(-(d / r.uniform(0.6, 1.6)) ** 2) * r.uniform(0.3, 1))
    c = c * (1 + 0.35 * sc[..., None])
    # fasteners
    if bolts:
        for p in range(nplank):
            for bx in bolts:
                for off in ((0.28, 0.72) if not nail else (0.3, 0.7)):
                    cx = bx + r.normal(0, n * 0.003); cy = (p + off) * pw + r.normal(0, n * 0.002)
                    rr = bolt_r * r.uniform(0.9, 1.1)
                    dx = wrapd(x, cx, n); dy = wrapd(y, cy, n); d = np.sqrt(dx * dx + dy * dy)
                    m = d < rr * 2.6
                    if not m.any(): continue
                    hh = np.sqrt(np.clip(1 - (d / rr) ** 2, 0, 1))
                    if nail: hh = np.where(np.maximum(np.abs(dx), np.abs(dy)) < rr * 0.8, 0.6, 0)
                    halo = ss(rr * 2.6, rr, d) * (d > rr)
                    stl = np.array([0.30, 0.29, 0.27], f32) * (0.6 + 0.8 * hh[..., None] ** 0.5)
                    lit = 0.75 + 0.5 * np.clip(-dx / rr * 0.5 - dy / rr * 0.6 + 0.4, 0, 1)
                    head = (d < rr)
                    c[m] = np.where(head[m][:, None], (stl * lit[..., None])[m], c[m] * (1 - 0.45 * halo[m][:, None]) + np.array([0.20, 0.09, 0.03], f32) * 0.45 * halo[m][:, None])
    return np.clip(c, 0, 1)

# ----------------------------------------------------------------- steel --
def rivet_field(n, pts, R0, seed, rough=1.0):
    """height + mask for big hammered rivet heads at pts"""
    r = R(seed); x, y = grid(n)
    h = np.zeros((n, n), f32); m = np.zeros((n, n), f32); ring = np.zeros((n, n), f32)
    hn = fnoise(n, seed + 7, 2.2); he = fnoise(n, seed + 8, 3.6)
    for (cx, cy) in pts:
        rr = R0 * r.uniform(0.88, 1.12); e = r.uniform(0.9, 1.1); a = r.uniform(0, 3.14)
        cx += r.normal(0, R0 * 0.08); cy += r.normal(0, R0 * 0.08)
        win = int(rr * 2.2)
        ys = np.arange(int(cy) - win, int(cy) + win + 1); xs = np.arange(int(cx) - win, int(cx) + win + 1)
        ix = np.ix_(ys % n, xs % n)
        dx = (xs - cx)[None, :].astype(f32); dy = (ys - cy)[:, None].astype(f32)
        u = dx * math.cos(a) + dy * math.sin(a); v = (-dx * math.sin(a) + dy * math.cos(a)) * e
        d = np.sqrt(u * u + v * v) / rr
        # chunky, slightly flattened dome with an uneven, hammered edge
        edge = 1 + 0.05 * rough * he[ix]
        dome = np.clip(1 - (d / edge) ** 2, 0, 1) ** 0.42
        dome = np.minimum(dome, 0.88 + 0.05 * he[ix]) + 0.012 * rough * hn[ix] * (d < edge)
        h[ix] = np.maximum(h[ix], dome * 1.0)
        m[ix] = np.maximum(m[ix], (d < edge).astype(f32))
        ring[ix] = np.maximum(ring[ix], ss(1.9, 1.0, d) * (d >= 0.95))
    return h, m, ring

def green_panels(n, seed):
    r = R(seed); x, y = grid(n)
    paint = col((0.215, 0.300, 0.185))
    R0 = n * 0.024                                # ~5.5 cm chunky rivet heads at 2.4 m/tile
    pitch = n / 14.0
    pts = []
    straps = []
    for sx in (0.0, 0.5):                         # vertical joint straps (u), every 1.2 m
        X = sx * n; straps.append(('v', X, n * 0.06))
        for j in range(14):
            for o in (-0.03, 0.03):
                pts.append(((X + o * n) % n, (j + 0.5) * pitch))
    Y = 0.0; straps.append(('h', Y, n * 0.04))    # horizontal seam at the tile edge
    for j in range(28):
        if any(abs(((j + 0.5) * n / 28) - s[1]) < n * 0.07 or abs(((j + 0.5) * n / 28) - s[1] - n) < n * 0.07 for s in straps[:2]):
            continue
        pts.append(((j + 0.5) * n / 28, Y))
    hstrap = np.zeros((n, n), f32)
    for kind, P, w in straps:
        d = np.abs(wrapd(x if kind == 'v' else y, P, n))
        hstrap = np.maximum(hstrap, ss(w, w - n * 0.004, d) * 0.35)
    # plate oil-canning + hammer marks + rolling marks
    hp = 0.6 * fnoise(n, seed + 1, 4.0) + 0.004 * fnoise(n, seed + 2, 2.0) + 0.003 * fnoise(n, seed + 3, 1.6, ax=1, ay=12)
    hr, mr, ring = rivet_field(n, pts, R0, seed + 4)
    h = hp * 0.25 + hstrap + hr * 0.9
    sh = shade(h, 40.0)
    c = paint * (1 + 0.08 * fnoise(n, seed + 5, 3.0)[..., None]) * (1 + 0.015 * fnoise(n, seed + 6, 1.0)[..., None])
    # rough brushed paint, slight hue drift
    c = c * (1 + 0.05 * fnoise(n, seed + 17, 2.8)[..., None] * col((1.0, 0.6, 1.2)))
    # paint chips: concentrated on rivet heads, ring around and strap edges
    chipn = fnoise(n, seed + 9, 2.7)
    edgefac = mr * 0.55 * (1 - hr) + ring * 0.35
    for kind, P, w in straps:
        d = np.abs(wrapd(x if kind == 'v' else y, P, n)); edgefac = np.maximum(edgefac, ss(n * 0.01, 0, np.abs(d - w)) * 0.7)
    chip = ss(2.0, 2.25, chipn + edgefac * 2.2 + 0.35 * fnoise(n, seed + 10, 2.0))
    steel = col((0.17, 0.16, 0.15)) * (1 + 0.2 * fnoise(n, seed + 11, 2.2)[..., None])
    rust = col((0.33, 0.15, 0.06)) * (1 + 0.25 * fnoise(n, seed + 12, 1.5)[..., None])
    rmix = ss(-0.2, 0.8, fnoise(n, seed + 13, 1.8))[..., None]
    bare = steel * (1 - rmix) + rust * rmix
    c = c * (1 - chip[..., None]) + bare * chip[..., None]
    # rust bleed rings/streaks below rivets (image down = world down)
    bleed = np.zeros((n, n), f32)
    for (cx, cy) in pts:
        if r.random() < 0.35:
            L = r.uniform(2, 7) * R0; wdt = R0 * r.uniform(0.25, 0.6)
            ys = np.arange(int(cy), int(cy + L)); xs = np.arange(int(cx - 2 * wdt), int(cx + 2 * wdt) + 1)
            ix = np.ix_(ys % n, xs % n)
            t = ((ys - cy) / L)[:, None]; dx = (xs - cx)[None, :]
            bleed[ix] = np.maximum(bleed[ix], (1 - t) ** 1.5 * np.exp(-(dx / wdt) ** 2) * r.uniform(0.3, 0.8))
    bleed += ring * 0.25
    c = c * (1 - 0.55 * bleed[..., None]) + col((0.30, 0.13, 0.05)) * 0.55 * bleed[..., None]
    scr = ss(2.0, 2.8, fnoise(n, seed + 14, 1.7, ax=1, ay=10)) + ss(2.1, 2.9, fnoise(n, seed + 15, 1.7, ax=10, ay=1))
    c = c * (1 - 0.35 * np.clip(scr, 0, 1)[..., None]) + bare * 0.35 * np.clip(scr, 0, 1)[..., None]
    c *= (1 - 0.18 * ss(0.5, 2.0, fnoise(n, seed + 16, 3.4)))[..., None]
    # grime in crevices around rivets / straps (AO from blurred height)
    ao = np.clip(blur(h, n * 0.006) - h, 0, 1)
    c *= (1 - 1.6 * ao)[..., None]
    c *= sh[..., None]
    # specular-ish highlight on rivet crowns
    c += (0.10 * np.clip(sh - 1.05, 0, 1) * mr)[..., None]
    return np.clip(c, 0, 1)

def deck(n, seed):
    """painted steel tread plate (diamond pattern) + one recessed tie-down ring per tile"""
    r = R(seed); x, y = grid(n)
    cell = n / 32.0
    i = np.floor(x / cell); j = np.floor(y / cell)
    fx = x / cell - i - 0.5; fy = y / cell - j - 0.5
    alt = ((i + j) % 2 == 0)
    a = np.where(alt, 1.0, -1.0) * (math.pi / 4)
    u = fx * np.cos(a) + fy * np.sin(a); v = -fx * np.sin(a) + fy * np.cos(a)
    lens = (u / 0.40) ** 2 + (v / 0.11) ** 2
    hb = np.clip(1 - lens, 0, 1) ** 0.5
    h = 0.55 * hb + 0.05 * fnoise(n, seed + 1, 2.8)
    # plate seam at the tile border, welded
    for P, ax in ((0, x), (0, y)):
        d = np.abs(wrapd(ax, P, n))
        h -= 0.5 * ss(n * 0.004, 0, d)
        h += 0.25 * ss(n * 0.012, n * 0.005, d) * (d > n * 0.004) * (0.6 + 0.4 * fnoise(n, seed + 2, 1.0))
    # tie-down cup in the centre
    cx = cy = n / 2
    dx = x - cx; dy = y - cy; d = np.sqrt(dx * dx + dy * dy)
    Rc = n * 0.075
    cup = ss(Rc, Rc * 0.9, d)
    h = h * (1 - ss(Rc * 1.25, Rc, d)) - 0.9 * cup + 0.25 * ss(Rc * 1.3, Rc * 1.15, d) * ss(Rc * 1.0, Rc * 1.15, d)
    # D-ring lying flat: torus ring + a bar across the cup
    rr = Rc * 0.62; tk = Rc * 0.11
    dt = np.abs(d - rr)
    ring = np.sqrt(np.clip(1 - (dt / tk) ** 2, 0, 1)) * (dy > -rr * 0.25)
    bar = np.sqrt(np.clip(1 - (np.abs(dy + rr * 0.25) / tk) ** 2, 0, 1)) * (np.abs(dx) < rr * 1.1)
    hr = np.maximum(ring, bar) * (d < Rc)
    h = np.where(hr > 0, -0.9 + 1.0 * hr, h)
    sh = shade(h, 22.0)
    paint = col((0.27, 0.285, 0.27)) * (1 + 0.07 * fnoise(n, seed + 3, 2.6)[..., None])
    c = paint.copy() * np.ones((n, n, 1), f32)
    # wear: tread tops polished to bare steel
    wear = ss(0.35, 0.8, hb + 0.35 * fnoise(n, seed + 4, 1.6) + 0.4 * ss(0.3, 1.2, fnoise(n, seed + 5, 3.0)))
    steel = col((0.50, 0.50, 0.48)) * (1 + 0.15 * fnoise(n, seed + 6, 0.9)[..., None])
    c = c * (1 - wear[..., None]) + steel * wear[..., None]
    # cup: dark, oily; ring: worn galvanised
    c = c * (1 - cup[..., None] * 0.65)
    ringc = col((0.55, 0.52, 0.45)) * (0.8 + 0.3 * fnoise(n, seed + 7, 1.2)[..., None])
    c = np.where((hr > 0)[..., None], ringc, c)
    # oil / hydraulic stains and skid scuffs
    o = ss(0.8, 2.0, fnoise(n, seed + 8, 3.3))
    c *= (1 - 0.45 * o)[..., None]
    rustm = ss(1.2, 2.2, fnoise(n, seed + 9, 2.4) + 0.8 * ss(Rc * 1.6, Rc, d))
    c = c * (1 - 0.6 * rustm[..., None]) + col((0.32, 0.16, 0.07)) * 0.6 * rustm[..., None]
    ao = np.clip(blur(h, n * 0.003) - h, 0, 1)
    c *= (1 - 1.2 * ao)[..., None]
    c *= sh[..., None]
    return np.clip(c, 0, 1)

def hazard(n, seed):
    x, y = grid(n)
    P = n / 4.0
    s = ((x + y) % P) < P / 2
    # soften the paint edge slightly (periodic)
    t = ((x + y) % P) / P
    e = np.minimum(np.abs(t - 0.0), np.minimum(np.abs(t - 0.5), np.abs(t - 1.0)))
    yel = col((0.86, 0.64, 0.08)) * (1 + 0.06 * fnoise(n, seed, 2.0)[..., None])
    blk = col((0.055, 0.055, 0.05)) * np.ones((n, n, 1), f32)
    c = np.where(s[..., None], yel, blk)
    # worn through to the steel deck: along the walking direction (u) + noise
    base = deck(n, seed + 100) if not QUICK else np.ones((n, n, 3), f32) * 0.3
    w = ss(0.9, 1.5, fnoise(n, seed + 1, 1.6) + 0.9 * fnoise(n, seed + 2, 2.6, ax=1, ay=6))
    c = c * (1 - w[..., None]) + base * w[..., None]
    sc = ss(1.6, 2.4, fnoise(n, seed + 3, 0.9, ax=12, ay=1))
    c = c * (1 - 0.5 * sc[..., None]) + base * 0.5 * sc[..., None]
    c *= (1 + 0.08 * fnoise(n, seed + 4, 3.0))[..., None]
    c *= (1 - 0.35 * ss(0.8, 2.2, fnoise(n, seed + 5, 3.3)))[..., None]
    return np.clip(c, 0, 1)

def rib(n, seed):
    """front face of a vertical riveted rib (u = across, v = along, tiles in v)"""
    r = R(seed); x, y = grid(n)
    R0 = n * 0.085                                          # chunky, like the wall rivets (tile = 2 x rib width)
    pts = [(n / 2, (k + 0.5) * n / 2) for k in range(2)]
    hr, mr, ring = rivet_field(n, pts, R0, seed + 1, 1.2)
    u = x / n
    hf = ss(0.0, 0.08, u) * ss(1.0, 0.92, u)                # rounded flange edges
    h = 0.4 * hf + 0.04 * fnoise(n, seed + 2, 3.2) + hr * 0.9
    sh = shade(h, 14.0)
    paint = col((0.18, 0.25, 0.155)) * (1 + 0.07 * fnoise(n, seed + 3, 2.4)[..., None])
    c = paint * np.ones((n, n, 1), f32)
    chip = ss(1.3, 1.8, fnoise(n, seed + 4, 1.6) + mr * 0.5 * (1 - hr) + ring * 0.4 + (1 - hf) * 1.0)
    bare = col((0.18, 0.15, 0.13)) * (1 - ss(-0.5, 0.8, fnoise(n, seed + 5, 1.8))[..., None]) + col((0.32, 0.14, 0.05)) * ss(-0.5, 0.8, fnoise(n, seed + 5, 1.8))[..., None]
    c = c * (1 - chip[..., None]) + bare * chip[..., None]
    ao = np.clip(blur(h, n * 0.01) - h, 0, 1)
    c *= (1 - 1.4 * ao)[..., None]
    c *= sh[..., None]
    c *= (1 - 0.3 * ss(0.8, 2.2, fnoise(n, seed + 6, 3.0)))[..., None]
    return np.clip(c, 0, 1)

def corrugated(n, seed):
    x, y = grid(n)
    waves = 6
    h = 0.5 + 0.5 * np.cos(2 * math.pi * waves * x / n)
    h = h + 0.03 * fnoise(n, seed, 3.0)
    sh = shade(h, 9.0, L=(-0.7, -0.2, 0.68))
    c = col((0.50, 0.53, 0.48)) * (1 + 0.08 * fnoise(n, seed + 1, 2.6)[..., None])
    # soot / exhaust grime and water stains, darker in troughs
    c *= (1 - 0.25 * (1 - h))[..., None]
    st = ss(0.6, 2.0, fnoise(n, seed + 2, 2.2, ax=8, ay=1))
    c *= (1 - 0.35 * st)[..., None]
    rs = ss(1.4, 2.4, fnoise(n, seed + 3, 1.8))
    c = c * (1 - 0.5 * rs[..., None]) + col((0.30, 0.15, 0.07)) * 0.5 * rs[..., None]
    # purlin rivet line across the sheets at v = 0
    pts = [((k + 0.5) * n / (waves * 2), 0.0) for k in range(waves * 2)]
    hr, mr, ring = rivet_field(n, pts, n * 0.02, seed + 4)
    c = c * (1 - 0.3 * ring[..., None])
    c *= shade(hr, 25.0)[..., None]
    c *= sh[..., None]
    return np.clip(c, 0, 1)

def lamp(n, seed):
    """caged bulkhead lamp: frosted rectangular lens behind parallel guard bars
    (no ring/cross: Rudi 11:25, the old ring+cross cage read as a shooting target)"""
    x, y = grid(n)
    dx = (x - n / 2) / (n / 2); dy = (y - n / 2) / (n / 2)
    q = np.maximum(np.abs(dx) / 0.80, np.abs(dy) / 0.62)      # rounded-rect distance
    glow = np.clip(1 - np.sqrt(dx * dx + dy * dy) / 0.95, 0, 1)
    c = col((1.0, 0.86, 0.62)) * (0.80 + 0.20 * glow[..., None] ** 0.5)
    c = c * (1 + 0.04 * fnoise(n, seed, 1.0)[..., None])        # frosted glass
    # guard: 4 parallel bars across the short side, shadows below them
    bar = np.zeros_like(dx)
    for xb in (-0.48, -0.16, 0.16, 0.48):
        bar = np.maximum(bar, ss(0.035, 0.012, np.abs(dx - xb)))
        sh = ss(0.06, 0.0, np.abs(dx - xb - 0.05)) * 0.35
        c = c * (1 - sh[..., None])
    bar = bar * (q < 1.02)
    c = c * (1 - 0.85 * bar[..., None]) + col((0.11, 0.10, 0.08)) * 0.85 * bar[..., None]
    rim = ss(0.96, 1.04, q)
    c = c * (1 - rim[..., None]) + col((0.13, 0.15, 0.11)) * rim[..., None] * shade(np.clip(1 - np.abs(q - 1.12) * 6, 0, 1), 4.0)[..., None]
    return np.clip(c, 0, 1)

def stencil_text(n, lines, colr, alpha, seed):
    """spray stencil text with bridges, returns (mask) float n x n"""
    im = Image.new('L', (n, n), 0); dr = ImageDraw.Draw(im)
    for (txt, cx, cy, size) in lines:
        f = ImageFont.truetype(FONT, int(size * n))
        bb = dr.textbbox((0, 0), txt, font=f)
        w, h = bb[2] - bb[0], bb[3] - bb[1]
        X = cx * n - w / 2 - bb[0]; Y = cy * n - h / 2 - bb[1]
        dr.text((X, Y), txt, font=f, fill=255)
    m = np.asarray(im, f32) / 255.0
    m = blur(m, n * 0.0018)
    m = m * (0.75 + 0.25 * ss(-1.0, 0.5, fnoise(n, seed, 1.0)))     # overspray density
    m = m * (1 - ss(0.9, 1.6, fnoise(n, seed + 1, 1.5)))            # worn off
    return np.clip(m * alpha, 0, 1)

def crate(n, seed):
    r = R(seed)
    c = planks(n, 6, seed, (0.60, 0.48, 0.32), 0.06, n * 0.006, None, 0, worn=0.3)
    x, y = grid(n)
    fw = n * 0.085
    fr = (x < fw) | (x > n - fw) | (y < fw) | (y > n - fw)
    frame = planks(n, 12, seed + 50, (0.50, 0.38, 0.25), 0.05, n * 0.006, None, 0, worn=0.6)
    frame_v = np.transpose(frame, (1, 0, 2))
    c = np.where(fr[..., None], np.where(((x < fw) | (x > n - fw))[..., None], frame_v, frame), c)
    # frame edge shadow + nails
    e = np.minimum(np.minimum(np.abs(x - fw), np.abs(x - (n - fw))), np.minimum(np.abs(y - fw), np.abs(y - (n - fw))))
    c *= (1 - 0.5 * ss(n * 0.012, 0, e) * (~fr))[..., None]
    for k in range(5):
        for (px, py) in ((fw / 2, (k + 0.5) * n / 5), (n - fw / 2, (k + 0.5) * n / 5), ((k + 0.5) * n / 5, fw / 2), ((k + 0.5) * n / 5, n - fw / 2)):
            d = np.sqrt((x - px) ** 2 + (y - py) ** 2); m = d < n * 0.007
            c[m] = (0.18, 0.17, 0.16)
    m = stencil_text(n, [('ЗИП', 0.5, 0.40, 0.26), ('Ми-24 № 0617', 0.5, 0.62, 0.075), ('НЕ КАНТОВАТЬ', 0.5, 0.74, 0.06)], None, 0.9, seed + 3)
    c = c * (1 - m[..., None]) + col((0.05, 0.05, 0.05)) * m[..., None]
    c *= (1 - 0.25 * ss(0.8, 2.0, fnoise(n, seed + 4, 3.0)))[..., None]
    return np.clip(c, 0, 1)

def jerrycan(n, seed):
    x, y = grid(n); u = x / n; v = y / n
    # can face occupies u 0.12..1 ; u < 0.12 = plain painted strip for the narrow sides/top
    fu = (u - 0.12) / 0.88
    h = np.zeros((n, n), f32)
    inner = ss(0.0, 0.04, fu) * ss(1.0, 0.96, fu) * ss(0.0, 0.04, v) * ss(1.0, 0.96, v)
    h += 0.4 * inner
    # embossed X
    for s in (1, -1):
        d = np.abs((fu - 0.5) - s * (v - 0.5) * 0.88 / 1.0) / math.sqrt(2)
        h += 0.35 * ss(0.035, 0.015, d) * (np.abs(fu - 0.5) < 0.42) * (np.abs(v - 0.5) < 0.44) * (fu > 0)
    rim = ss(0.08, 0.06, np.minimum(np.minimum(fu, 1 - fu), np.minimum(v, 1 - v))) * (fu > 0)
    h -= 0.25 * rim
    h += 0.02 * fnoise(n, seed, 2.8)
    sh = shade(h, 18.0)
    c = col((0.25, 0.30, 0.18)) * (1 + 0.06 * fnoise(n, seed + 1, 2.4)[..., None]) * np.ones((n, n, 1), f32)
    chip = ss(1.4, 1.8, fnoise(n, seed + 2, 1.3) + 0.6 * (h > 0.6))
    c = c * (1 - chip[..., None]) + col((0.20, 0.16, 0.13)) * chip[..., None]
    m = stencil_text(n, [('ДТ', 0.56 + 0.06, 0.20, 0.10), ('20 л', 0.56 + 0.06, 0.82, 0.07)], None, 0.85, seed + 3)
    m *= (fu > 0)
    c = c * (1 - m[..., None]) + col((0.80, 0.78, 0.70)) * m[..., None]
    ao = np.clip(blur(h, n * 0.008) - h, 0, 1)
    c *= (1 - 1.2 * ao)[..., None]
    c *= sh[..., None]
    c *= (1 - 0.3 * ss(0.8, 2.0, fnoise(n, seed + 4, 3.0)))[..., None]
    return np.clip(c, 0, 1)

def strap(n, seed):
    x, y = grid(n); u = x / n
    # twill weave: diagonal ribs along v
    tw = 0.5 + 0.5 * np.sin(2 * math.pi * (x + y) / (n / 48))
    h = 0.3 * tw + 0.06 * fnoise(n, seed, 2.0, ax=1, ay=8)
    # edge selvedge + 2 stitch lines
    edge = np.minimum(u, 1 - u)
    h += 0.4 * ss(0.06, 0.02, edge)
    st = (np.abs(edge - 0.12) < 0.012) & (((y // (n / 32)) % 2) == 0)
    sh = shade(h, 6.0)
    c = col((0.86, 0.42, 0.07)) * (1 + 0.07 * fnoise(n, seed + 1, 2.0, ax=1, ay=6)[..., None]) * np.ones((n, n, 1), f32)
    c = np.where(st[..., None], col((0.95, 0.85, 0.55)), c)
    c *= (1 - 0.45 * ss(0.5, 2.0, fnoise(n, seed + 2, 2.8)))[..., None]          # grease, dirt
    c *= sh[..., None]
    c *= (1 - 0.35 * ss(0.03, 0.0, edge))[..., None]
    return np.clip(c, 0, 1)

def plain_green(n, seed):
    """unriveted green steel (rib sides, hatch undersides, lamp housings)"""
    h = 0.4 * fnoise(n, seed, 3.2) + 0.01 * fnoise(n, seed + 1, 1.8)
    c = col((0.20, 0.28, 0.17)) * (1 + 0.07 * fnoise(n, seed + 2, 2.4)[..., None])
    chip = ss(1.6, 2.0, fnoise(n, seed + 3, 1.3))
    c = c * (1 - chip[..., None]) + col((0.25, 0.13, 0.06)) * chip[..., None]
    c *= (1 - 0.3 * ss(0.8, 2.2, fnoise(n, seed + 4, 3.0)))[..., None]
    c *= shade(h, 6.0)[..., None]
    return np.clip(c, 0, 1)


# ------------------------------------------------- v2b: floor tiles + ribs --
def floor_tile(n, seed, kind='plain'):
    """one square floor tile per repeat (matches the Natalya car's tile size:
    6 across the car): dark grey granite-like composite with a bevelled,
    dirt-filled joint around the border. kind: plain | tiedown | hazard"""
    r = R(seed); x, y = grid(n)
    # stone body: fine speckle + mid mottling (granite / terrazzo)
    sp = fnoise(n, seed + 1, 0.2)
    grains = ss(1.2, 1.9, sp) - ss(1.3, 2.0, -sp)
    mott = fnoise(n, seed + 2, 2.6)
    g = 0.255 + 0.010 * mott + 0.055 * grains + 0.012 * fnoise(n, seed + 3, 1.2)
    c = np.stack([g * 0.99, g * 1.0, g * 1.02], -1).astype(f32)
    # joint: dark groove at the border, bevel shading, chipped edges
    ex = np.minimum(x, n - 1 - x); ey = np.minimum(y, n - 1 - y)
    e = np.minimum(ex, ey).astype(f32)
    jw = n * 0.010; bw = n * 0.020
    nz = 1 + 0.35 * fnoise(n, seed + 4, 1.4)
    groove = ss(jw * nz, jw * 0.4, e)
    h = ss(jw, jw + bw, e) - 0.05 * groove + 0.015 * mott + 0.01 * grains
    sh = shade(h, 30.0)
    c = c * sh[..., None]
    c = c * (1 - groove[..., None]) + col((0.05, 0.048, 0.045)) * groove[..., None]
    # wear: polished walking lane, scuffs, oil / tyre marks, dust in the joints
    sc = ss(1.4, 2.6, fnoise(n, seed + 5, 1.5, ax=1, ay=9))
    c = c * (1 - 0.18 * sc[..., None]) + col((0.34, 0.33, 0.31)) * 0.18 * sc[..., None]
    oil = ss(1.2, 2.6, fnoise(n, seed + 6, 2.2))
    c *= (1 - 0.18 * oil)[..., None]
    c *= (1 + 0.05 * fnoise(n, seed + 7, 3.0))[..., None]
    dust = ss(bw * 1.6, 0, e) * (1 - groove) * 0.25
    c = c * (1 - dust[..., None]) + col((0.30, 0.27, 0.22)) * dust[..., None]
    if kind == 'tiedown':
        cx = cy = n / 2
        dx = x - cx; dy = y - cy; d = np.sqrt(dx * dx + dy * dy)
        Rc = n * 0.16
        plate = ss(Rc * 1.42, Rc * 1.35, np.maximum(np.abs(dx), np.abs(dy)))
        hp = plate * 0.6 + 0.05 * fnoise(n, seed + 8, 2.8)
        cup = ss(Rc, Rc * 0.92, d)
        hp = hp - 0.9 * cup
        rr = Rc * 0.62; tk = Rc * 0.12
        dt = np.abs(d - rr)
        ring = np.sqrt(np.clip(1 - (dt / tk) ** 2, 0, 1)) * (dy > -rr * 0.25)
        bar = np.sqrt(np.clip(1 - (np.abs(dy + rr * 0.25) / tk) ** 2, 0, 1)) * (np.abs(dx) < rr * 1.1)
        hr = np.maximum(ring, bar) * (d < Rc)
        hp = np.where(hr > 0, -0.9 + 1.0 * hr, hp)
        # 4 countersunk bolts in the plate corners
        bolts = [(cx + sx * Rc * 1.12, cy + sy * Rc * 1.12) for sx in (-1, 1) for sy in (-1, 1)]
        hb, mb, rb = rivet_field(n, bolts, Rc * 0.13, seed + 9, 0.6)
        hp = hp + 0.5 * hb * plate
        shp = shade(hp, 18.0)
        steel = col((0.36, 0.36, 0.35)) * (1 + 0.15 * fnoise(n, seed + 10, 1.0)[..., None])
        steel = steel * (1 - 0.45 * ss(0.8, 2.0, fnoise(n, seed + 11, 2.2)))[..., None]
        rust = ss(1.0, 2.0, fnoise(n, seed + 12, 2.0) + 0.9 * cup)
        steel = steel * (1 - 0.5 * rust[..., None]) + col((0.30, 0.15, 0.06)) * 0.5 * rust[..., None]
        steel = steel * (1 - cup[..., None] * 0.7)
        ringc = col((0.58, 0.55, 0.48)) * (0.8 + 0.3 * fnoise(n, seed + 13, 1.2)[..., None])
        steel = np.where((hr > 0)[..., None], ringc, steel)
        steel *= shp[..., None]
        edge = ss(Rc * 1.5, Rc * 1.42, np.maximum(np.abs(dx), np.abs(dy)))
        c = c * (1 - edge[..., None] * 0.5)
        c = c * (1 - plate[..., None]) + steel * plate[..., None]
    if kind == 'hazard':
        P = n / 3.0
        t = ((x + y) % P) / P
        s = t < 0.5
        inner = ss(jw + bw * 1.5, jw + bw * 2.5, e)                  # painted inside the joint
        yel = col((0.80, 0.58, 0.07)) * (1 + 0.06 * fnoise(n, seed + 14, 2.0)[..., None])
        blk = col((0.045, 0.045, 0.04)) * np.ones((n, n, 1), f32)
        paint = np.where(s[..., None], yel, blk) * sh[..., None]
        w = ss(0.8, 1.6, fnoise(n, seed + 15, 1.7) + 0.9 * fnoise(n, seed + 16, 2.6, ax=1, ay=6))
        a = inner * (1 - w) * 0.95
        c = c * (1 - a[..., None]) + paint * a[..., None]
    return np.clip(c, 0, 1)

def wall_ribbed(n, seed):
    """the car's exterior skin, inside: olive-green vertical ribbed (corrugated)
    sheet like ROM 0x592, 6 ribs per repeat, a riveted horizontal seam strap at
    v = 0 and a riveted vertical joint at u = 0 - big, coarse, hammered rivets"""
    r = R(seed); x, y = grid(n)
    nr = 6; P = n / nr
    t = (x % P) / P
    # trapezoid rib: flat crest, sloped flanks, flat valley
    prof = ss(0.10, 0.28, t) * ss(0.90, 0.72, t)
    h = 1.0 * prof + 0.25 * fnoise(n, seed + 1, 4.0) * 0.1 + 0.004 * fnoise(n, seed + 2, 1.6, ax=1, ay=10)
    # seam strap (horizontal, v = 0) and joint strap (vertical, u = 0)
    sw = n * 0.055
    dys = np.abs(wrapd(y, 0, n)); dxs = np.abs(wrapd(x, 0, n))
    strap_h = ss(sw, sw - n * 0.004, dys)
    strap_v = ss(sw * 0.8, sw * 0.8 - n * 0.004, dxs)
    st = np.maximum(strap_h, strap_v)
    h = h * (1 - st) + 0.75 * st
    pts = [((k + 0.5) * n / 14, 0.0) for k in range(14)]
    pts += [(0.0, (k + 0.5) * n / 11) for k in range(11) if abs((k + 0.5) / 14 - 0.0) > 0.05 and abs((k + 0.5) / 14 - 1.0) > 0.05]
    R0 = n * 0.026
    hr, mr, ring = rivet_field(n, pts, R0, seed + 3, 1.5)
    h = h + 0.9 * hr
    sh = shade(h, 34.0, L=(-0.70, -0.35, 0.62))
    paint = col((0.20, 0.235, 0.145)) * (1 + 0.09 * fnoise(n, seed + 4, 3.0)[..., None])
    paint = paint * (1 + 0.05 * fnoise(n, seed + 5, 2.6)[..., None] * col((1.0, 0.6, 1.2)))
    c = paint * np.ones((n, n, 1), f32)
    # vertical weather streaks (the exterior's look) + crest wear
    streak = fnoise(n, seed + 6, 1.8, ax=12, ay=1)
    c *= (1 + 0.10 * streak)[..., None]
    chipn = fnoise(n, seed + 7, 2.7)
    edgefac = mr * 0.55 * (1 - hr) + ring * 0.35 + 0.35 * ss(0.85, 1.0, prof) * ss(1.0, 2.0, fnoise(n, seed + 8, 1.6))
    chip = ss(2.0, 2.3, chipn + edgefac * 2.2 + 0.35 * fnoise(n, seed + 9, 2.0))
    steel = col((0.17, 0.16, 0.15)) * (1 + 0.2 * fnoise(n, seed + 10, 2.2)[..., None])
    rust = col((0.33, 0.15, 0.06)) * (1 + 0.25 * fnoise(n, seed + 11, 1.5)[..., None])
    rmix = ss(-0.2, 0.8, fnoise(n, seed + 12, 1.8))[..., None]
    bare = steel * (1 - rmix) + rust * rmix
    c = c * (1 - chip[..., None]) + bare * chip[..., None]
    bleed = np.zeros((n, n), f32)
    for (cx, cy) in pts:
        if r.random() < 0.45:
            L = r.uniform(2, 8) * R0; wdt = R0 * r.uniform(0.25, 0.6)
            ys = np.arange(int(cy), int(cy + L)); xs = np.arange(int(cx - 2 * wdt), int(cx + 2 * wdt) + 1)
            ix = np.ix_(ys % n, xs % n)
            tt = ((ys - cy) / L)[:, None]; dx = (xs - cx)[None, :]
            bleed[ix] = np.maximum(bleed[ix], (1 - tt) ** 1.5 * np.exp(-(dx / wdt) ** 2) * r.uniform(0.3, 0.8))
    bleed += ring * 0.25
    c = c * (1 - 0.55 * bleed[..., None]) + col((0.30, 0.13, 0.05)) * 0.55 * bleed[..., None]
    # grime collects in the rib valleys, lower half darker
    c *= (1 - 0.22 * (1 - prof) * (0.6 + 0.4 * ss(-1, 1.5, fnoise(n, seed + 13, 2.0, ax=1, ay=6))))[..., None]
    c *= (1 - 0.18 * ss(0.5, 2.0, fnoise(n, seed + 14, 3.4)))[..., None]
    ao = np.clip(blur(h, n * 0.006) - h, 0, 1)
    c *= (1 - 1.5 * ao)[..., None]
    c *= sh[..., None]
    c += (0.10 * np.clip(sh - 1.05, 0, 1) * mr)[..., None]
    return np.clip(c, 0, 1)


# ------------------------------------------------ v2c: loco door (Rudi 11:16) --
def door_steel(n, seed):
    """riveted steel door leaf of the heli car's loco end, one tile = one half
    of the leaf (u across the door, v = 0 at the top of the half; the leaf maps
    0..2 in v). Same paint, chips, rust bleed and coarse hammered rivets as the
    ribbed wall: raised riveted border strap, recessed panel with a pressed X."""
    r = R(seed); x, y = grid(n); u = x / n; v = y / n
    bw = 0.085
    dv = np.abs(wrapd(y, 0, n)) / n                         # distance to the seam between the halves
    de = np.minimum(np.minimum(u, 1 - u), dv)
    border = ss(bw + 0.006, bw, de)
    pin = ss(bw + 0.006, bw + 0.035, de)                    # bevel down into the panel
    h = 0.62 * border + 0.62 * (1 - pin) * (1 - border) * ss(bw + 0.035, bw + 0.006, de)
    # pressed X in the panel
    a = np.abs(u - v) / math.sqrt(2); b = np.abs(u + v - 1) / math.sqrt(2)
    ridge = np.maximum(ss(0.032, 0.012, a), ss(0.032, 0.012, b)) * pin
    h = h + 0.30 * ridge
    h = h + 0.5 * fnoise(n, seed + 1, 4.0) * 0.06 + 0.003 * fnoise(n, seed + 2, 1.6, ax=1, ay=10)
    k = 7; pts = []
    for i in range(k):
        t = (i + 0.5) / k
        pts += [(0.042 * n, t * n), (0.958 * n, t * n)]
    for i in range(6):
        pts += [((0.17 + i * 0.132) * n, 0.0)]
    pts += [(0.5 * n, 0.5 * n)]
    R0 = n * 0.044
    hr, mr, ring = rivet_field(n, pts, R0, seed + 3, 1.5)
    h = h + 0.9 * hr
    sh = shade(h, 30.0, L=(-0.70, -0.35, 0.62))
    paint = col((0.195, 0.228, 0.140)) * (1 + 0.09 * fnoise(n, seed + 4, 3.0)[..., None])
    paint = paint * (1 + 0.05 * fnoise(n, seed + 5, 2.6)[..., None] * col((1.0, 0.6, 1.2)))
    c = paint * np.ones((n, n, 1), f32)
    c *= (1 + 0.08 * fnoise(n, seed + 6, 1.8, ax=12, ay=1))[..., None]
    chipn = fnoise(n, seed + 7, 2.7)
    edgefac = mr * 0.55 * (1 - hr) + ring * 0.35 + 0.5 * border * ss(bw - 0.01, bw, de) + 0.3 * ridge
    # hand wear around the handle (u ~ 0.85, lower half of the upper tile)
    hw = np.exp(-(((u - 0.86) / 0.10) ** 2 + ((v - 0.80) / 0.16) ** 2))
    chip = ss(2.0, 2.3, chipn + edgefac * 2.2 + 0.35 * fnoise(n, seed + 9, 2.0) + 1.2 * hw)
    steel = col((0.17, 0.16, 0.15)) * (1 + 0.2 * fnoise(n, seed + 10, 2.2)[..., None])
    rust = col((0.33, 0.15, 0.06)) * (1 + 0.25 * fnoise(n, seed + 11, 1.5)[..., None])
    rmix = ss(-0.2, 0.8, fnoise(n, seed + 12, 1.8))[..., None]
    bare = steel * (1 - rmix) + rust * rmix
    c = c * (1 - chip[..., None]) + bare * chip[..., None]
    bleed = np.zeros((n, n), f32)
    for (cx, cy) in pts:
        if r.random() < 0.5:
            L = r.uniform(2, 6) * R0; wdt = R0 * r.uniform(0.25, 0.5)
            ys = np.arange(int(cy), int(cy + L)); xs = np.arange(int(cx - 2 * wdt), int(cx + 2 * wdt) + 1)
            ix = np.ix_(ys % n, xs % n)
            tt = ((ys - cy) / L)[:, None]; dx = (xs - cx)[None, :]
            bleed[ix] = np.maximum(bleed[ix], (1 - tt) ** 1.5 * np.exp(-(dx / wdt) ** 2) * r.uniform(0.3, 0.8))
    bleed += ring * 0.25
    c = c * (1 - 0.55 * bleed[..., None]) + col((0.30, 0.13, 0.05)) * 0.55 * bleed[..., None]
    c *= (1 - 0.15 * ss(0.5, 2.0, fnoise(n, seed + 14, 3.4)))[..., None]
    c *= (1 - 0.10 * pin * (1 - ridge))[..., None]           # panel a touch darker than the strap
    ao = np.clip(blur(h, n * 0.006) - h, 0, 1)
    c *= (1 - 1.5 * ao)[..., None]
    c *= sh[..., None]
    c += (0.10 * np.clip(sh - 1.05, 0, 1) * mr)[..., None]
    return np.clip(c, 0, 1)

def dark_steel(n, seed):
    """worn dark steel (door handle, lock plate, hinges, kick plate, sill)"""
    h = 0.3 * fnoise(n, seed, 3.4) + 0.02 * fnoise(n, seed + 1, 1.6, ax=1, ay=10)
    c = col((0.15, 0.145, 0.135)) * (1 + 0.12 * fnoise(n, seed + 2, 2.2)[..., None])
    pol = ss(0.6, 2.0, fnoise(n, seed + 3, 1.5, ax=1, ay=6))        # polished by hands/feet
    c = c * (1 - 0.6 * pol[..., None]) + col((0.36, 0.35, 0.33)) * 0.6 * pol[..., None]
    rust = ss(1.2, 2.2, fnoise(n, seed + 4, 1.7))
    c = c * (1 - 0.7 * rust[..., None]) + col((0.30, 0.14, 0.06)) * 0.7 * rust[..., None]
    pt = ss(1.0, 1.6, fnoise(n, seed + 5, 2.0))                     # olive paint remnants
    c = c * (1 - 0.5 * pt[..., None]) + col((0.20, 0.235, 0.145)) * 0.5 * pt[..., None]
    c *= shade(h, 8.0)[..., None]
    return np.clip(c, 0, 1)

# ------------------------------------------- v2 T9: signs, beacon, extinguisher --
def _text_mask(w, h, lines):
    """lines: (txt, cy (0..1 of h), size (0..1 of h), maxw (0..1 of w)) -> float mask h x w"""
    im = Image.new('L', (w, h), 0); dr = ImageDraw.Draw(im)
    for txt, cy, size, maxw in lines:
        sz = int(size * h)
        while True:
            fnt = ImageFont.truetype(FONT, sz)
            bb = dr.textbbox((0, 0), txt, font=fnt)
            if bb[2] - bb[0] <= maxw * w or sz < 8: break
            sz -= 2
        tw, th = bb[2] - bb[0], bb[3] - bb[1]
        dr.text((w / 2 - tw / 2 - bb[0], cy * h - th / 2 - bb[1]), txt, font=fnt, fill=255)
    return np.asarray(im, f32) / 255.0

def sign_atlas(n, seed):
    """4 riveted enamel/steel plates stacked as 4:1 bands (Cyrillic stencils):
    0 car number, 1 flammable/no smoking, 2 rotor danger, 3 extinguisher"""
    hb = n // 4
    bands = [
        ((0.17, 0.21, 0.13), (0.86, 0.84, 0.76), None, [('ВАГОН № 54', 0.40, 0.46, 0.86), ('МПС СССР  ·  ВЕРТОЛЁТНЫЙ  ·  ГРУЗ 6 Т', 0.78, 0.17, 0.86)]),
        ((0.86, 0.64, 0.09), (0.05, 0.05, 0.04), (0.62, 0.07, 0.05), [('ОГНЕОПАСНО!', 0.40, 0.44, 0.84), ('НЕ КУРИТЬ', 0.78, 0.24, 0.84)]),
        ((0.62, 0.08, 0.06), (0.92, 0.90, 0.84), None, [('ОСТОРОЖНО! ВИНТ', 0.40, 0.44, 0.86), ('НЕ ПОДХОДИТЬ ПРИ РАБОТЕ ДВИГАТЕЛЯ', 0.78, 0.18, 0.86)]),
        ((0.66, 0.07, 0.05), (0.94, 0.92, 0.86), None, [('ОГНЕТУШИТЕЛЬ', 0.52, 0.56, 0.80)]),
    ]
    out = np.zeros((n, n, 3), f32)
    for bi, (bg, fg, frame, lines) in enumerate(bands):
        y, x = np.mgrid[0:hb, 0:n].astype(f32)
        ex = np.minimum(x, n - 1 - x); ey = np.minimum(y, hb - 1 - y); e = np.minimum(ex, ey)
        noise = fnoise(n, seed + bi, 2.4)[:hb]
        c = col(bg) * (1 + 0.06 * noise[..., None])
        if frame is not None:
            fr = ss(hb * 0.075, hb * 0.06, e) * ss(hb * 0.02, hb * 0.035, e)
            c = c * (1 - fr[..., None]) + col(frame) * fr[..., None]
        m = _text_mask(n, hb, lines)
        m = m * (0.8 + 0.2 * ss(-1.0, 0.5, fnoise(n, seed + 10 + bi, 1.0)[:hb]))
        c = c * (1 - m[..., None]) + col(fg) * m[..., None]
        # rivets in the corners, bevelled rim, grime + chipped paint
        hgt = np.zeros((hb, n), f32)
        for cx, cy in ((hb * 0.16, hb * 0.18), (n - hb * 0.16, hb * 0.18), (hb * 0.16, hb * 0.82), (n - hb * 0.16, hb * 0.82)):
            d = np.sqrt((x - cx) ** 2 + (y - cy) ** 2) / (hb * 0.07)
            hgt = np.maximum(hgt, np.clip(1 - d * d, 0, 1) ** 0.5)
        hgt += 0.6 * ss(hb * 0.03, hb * 0.0, e)
        riv = (hgt > 0.02) & (e > hb * 0.05)
        c = np.where(riv[..., None], col((0.42, 0.41, 0.38)) * (0.6 + 0.5 * hgt[..., None]), c)
        chip = ss(1.4, 2.1, fnoise(n, seed + 20 + bi, 1.5)[:hb])
        c = c * (1 - 0.85 * chip[..., None]) + col((0.30, 0.29, 0.27)) * 0.85 * chip[..., None]
        grime = ss(0.0, 1.8, fnoise(n, seed + 30 + bi, 2.0)[:hb]) * 0.35 + 0.25 * ss(hb * 0.25, 0, e)
        c = c * (1 - 0.5 * grime[..., None])
        c *= shade(np.pad(hgt, ((0, n - hb), (0, 0))), 6.0)[:hb, :, None]
        edge = ss(hb * 0.012, 0, e)
        c = c * (1 - edge[..., None]) + col((0.08, 0.08, 0.07)) * edge[..., None]
        out[bi * hb:(bi + 1) * hb] = c
    return np.clip(out, 0, 1)

def beacon_lens(n, seed):
    """red ribbed (fresnel) glass of a rotating warning beacon; dim when the vertex colour is low"""
    x, y = grid(n)
    rib = 0.5 + 0.5 * np.cos(x / n * 2 * math.pi * 6)
    band = 0.5 + 0.5 * np.cos(y / n * 2 * math.pi * 4)
    g = 0.70 + 0.22 * rib ** 3 + 0.08 * band
    c = col((1.0, 0.10, 0.06)) * g[..., None] * (1 + 0.04 * fnoise(n, seed, 1.2)[..., None])
    hi = ss(0.86, 1.0, rib) * 0.25
    c = c + col((1.0, 0.55, 0.45)) * hi[..., None]
    return np.clip(c, 0, 1)

def extinguisher(n, seed):
    """red CO2 extinguisher body (u around the cylinder, v top->bottom) with a white Russian label"""
    x, y = grid(n); u = x / n; v = y / n
    c = col((0.70, 0.07, 0.05)) * (1 + 0.05 * fnoise(n, seed, 2.2)[..., None])
    spec = ss(0.10, 0.0, np.abs(u - 0.30)) * 0.35
    c = c + col((1.0, 0.6, 0.5)) * spec[..., None]
    lab = (np.abs(u - 0.44) < 0.16) & (v > 0.30) & (v < 0.76)
    labc = col((0.90, 0.88, 0.80)) * (1 - 0.15 * ss(0.5, 2.0, fnoise(n, seed + 1, 2.0)))[..., None]
    c = np.where(lab[..., None], labc, c)
    m = np.zeros((n, n), f32)
    w = int(0.32 * n); h = int(0.46 * n); x0 = int((0.44 - 0.16) * n); y0 = int(0.30 * n)
    m[y0:y0 + h, x0:x0 + w] = _text_mask(w, h, [('ОУ-5', 0.22, 0.20, 0.9), ('УГЛЕКИСЛОТНЫЙ', 0.50, 0.08, 0.92), ('ТИП Б  · 1979', 0.70, 0.07, 0.9)])
    c = c * (1 - m[..., None]) + col((0.06, 0.06, 0.06)) * m[..., None]
    for vb in (0.10, 0.92):                        # rolled seams
        sm = ss(0.012, 0.0, np.abs(v - vb)) * 0.5
        c = c * (1 - sm[..., None])
    scuff = ss(1.3, 2.2, fnoise(n, seed + 2, 1.6))
    c = c * (1 - 0.6 * scuff[..., None]) + col((0.35, 0.33, 0.30)) * 0.6 * scuff[..., None]
    return np.clip(c, 0, 1)

# id, name, size, fn, seed
TEX = [
    (0xF80, 'floor_tile', 1024, lambda n: floor_tile(n, 11), 11),
    (0xF81, 'floor_tile_tiedown', 1024, lambda n: floor_tile(n, 11, 'tiedown'), 21),
    (0xF82, 'floor_tile_hazard', 1024, lambda n: floor_tile(n, 11, 'hazard'), 31),
    (0xF83, 'wall_ribbed_green', 2048, lambda n: wall_ribbed(n, 41), 41),
    (0xF84, 'green_plain', 1024, lambda n: plain_green(n, 121), 121),
    (0xF85, 'rib_rivets', 1024, lambda n: rib(n, 61), 61),
    (0xF86, 'lamp_lens', 512, lambda n: lamp(n, 81), 81),
    (0xF87, 'strap', 512, lambda n: strap(n, 111), 111),
    (0xF88, 'door_steel', 1024, lambda n: door_steel(n, 141), 141),
    (0xF89, 'dark_steel', 512, lambda n: dark_steel(n, 151), 151),
    (0xF8A, 'sign_plates_cyr', 1024, lambda n: sign_atlas(n, 161), 161),
    (0xF8B, 'beacon_lens_red', 512, lambda n: beacon_lens(n, 171), 171),
    (0xF8C, 'extinguisher_red', 512, lambda n: extinguisher(n, 181), 181),
]

only = os.environ.get('ONLY')
base = {}
for num, name, S, fn, seed in TEX:
    if only and name not in only.split(','): continue
    n = S // 2 if QUICK else S
    img = fn(n).astype(f32)
    u8 = (np.clip(img, 0, 1) ** (1 / 1.0) * 255 + 0.5).astype(np.uint8)
    Image.fromarray(u8).save('%s/t%05d.bmp' % (OUT, num))
    Image.fromarray(u8).resize((512, 512), Image.LANCZOS).save('%s/prev/%s.jpg' % (OUT, name), quality=90)
    # 32x32 base: box average of the HD picture
    k = n // 32
    b = img.reshape(32, k, 32, k, 3).mean((1, 3))
    base[num] = b
    print('tex %#x %-20s %d px  mean %s' % (num, name, n, np.round(img.mean((0, 1)), 3)), flush=True)

if not only:
    with open(HDR, 'w') as f:
        f.write('/* GENERATED by port/tools/train_v2/gen_tex.py - Train v2 room-54 materials.\n'
                ' * Low-res (32x32 RGBA5551) base of each new texture, box-averaged from the\n'
                ' * procedurally authored HD picture (Data/Textures/Base/tNNNNN.bmp). Not ROM data. */\n')
        f.write('#define TP_VTEX_FIRST 0x%X\n#define TP_VTEX_COUNT %d\n#define TP_VTEX_W 32\n#define TP_VTEX_H 32\n' % (TEX[0][0], len(TEX)))
        f.write('static const u16 kTpVTex[TP_VTEX_COUNT][32 * 32] = {\n')
        for num, name, S, fn, seed in TEX:
            b = base[num]
            px = []
            for yy in range(32):
                for xx in range(32):
                    rr, gg, bb = [int(min(255, max(0, round(v * 255)))) for v in b[yy, xx]]
                    px.append(((rr >> 3) << 11) | ((gg >> 3) << 6) | ((bb >> 3) << 1) | 1)
            f.write('  { /* %#x %s */\n' % (num, name))
            for i in range(0, 1024, 16):
                f.write('    ' + ','.join('0x%04x' % p for p in px[i:i + 16]) + ',\n')
            f.write('  },\n')
        f.write('};\n')
    print('wrote', HDR)
