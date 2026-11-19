# Train v3: shared helpers for the procedural (newly authored) Train textures.
# Everything works on (h, w) arrays and is periodic, so a picture tiles exactly
# like the ROM texture it replaces.
import numpy as np, math
from PIL import Image, ImageDraw, ImageFont
f32 = np.float32
FONT_B = '/usr/share/fonts/truetype/sand-box/google/Fira Sans Extra Condensed/FiraSansExtraCondensed-Bold.ttf'
FONT_R = '/usr/share/fonts/truetype/sand-box/google/Fira Sans Extra Condensed/FiraSansExtraCondensed-Medium.ttf'

def R(seed): return np.random.default_rng(seed)

def fnoise(h, w, seed, beta=2.0, ax=1.0, ay=1.0, fmin=0.0):
    """periodic 1/f^beta noise h x w, unit std; ax/ay > 1 = smoother along x/y"""
    n = R(seed).standard_normal((h, w)).astype(f32)
    F = np.fft.rfft2(n)
    fy = np.fft.fftfreq(h)[:, None] * h; fx = np.fft.rfftfreq(w)[None, :] * w
    # frequencies in cycles per tile, scaled so a non-square tile keeps square features
    s = max(h, w)
    fx = fx * (s / w); fy = fy * (s / h)
    f = np.sqrt((fx * ax) ** 2 + (fy * ay) ** 2); f[0, 0] = 1
    F = F / f ** (beta / 2); F[0, 0] = 0
    if fmin: F[f < fmin] = 0
    o = np.fft.irfft2(F, s=(h, w)).astype(f32)
    o -= o.mean(); o /= (o.std() + 1e-9)
    return o

def blur(a, s):
    """periodic gaussian blur, sigma s px"""
    if a.ndim == 3: return np.stack([blur(a[..., c], s) for c in range(a.shape[2])], -1)
    h, w = a.shape
    fy = np.fft.fftfreq(h)[:, None]; fx = np.fft.rfftfreq(w)[None, :]
    g = np.exp(-2 * (math.pi * s) ** 2 * (fx ** 2 + fy ** 2)).astype(f32)
    return np.fft.irfft2(np.fft.rfft2(a) * g, s=a.shape).astype(f32)

def shade(hf, k, L=(-0.45, -0.55, 0.70), lo=0.25, hi=1.6):
    """lambert from a periodic height field; light from the upper left; flat = 1"""
    gx = (np.roll(hf, -1, 1) - np.roll(hf, 1, 1)) * 0.5 * k
    gy = (np.roll(hf, -1, 0) - np.roll(hf, 1, 0)) * 0.5 * k
    L = np.array(L, f32); L /= np.linalg.norm(L)
    d = (-gx * L[0] - gy * L[1] + L[2]) / np.sqrt(gx * gx + gy * gy + 1)
    return np.clip(d / L[2], lo, hi)

def spec(hf, k, p=30.0, L=(-0.45, -0.55, 0.70)):
    """blinn highlight (viewer straight on) from a height field"""
    gx = (np.roll(hf, -1, 1) - np.roll(hf, 1, 1)) * 0.5 * k
    gy = (np.roll(hf, -1, 0) - np.roll(hf, 1, 0)) * 0.5 * k
    L = np.array(L, f32); L /= np.linalg.norm(L); H = L + np.array([0, 0, 1], f32); H /= np.linalg.norm(H)
    nn = np.sqrt(gx * gx + gy * gy + 1)
    d = np.clip((-gx * H[0] - gy * H[1] + H[2]) / nn, 0, 1)
    return d ** p

def ss(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t)

def grid(h, w):
    y, x = np.mgrid[0:h, 0:w].astype(f32); return x, y

def wrapd(a, c, n):
    d = a - c; return d - n * np.round(d / n)

def col(c): return np.array(c, f32)[None, None, :]

def lerp(a, b, t):
    t = np.asarray(t, f32)
    if t.ndim == 2: t = t[..., None]
    return a + (b - a) * t

def seg_dist(x, y, ax, ay, bx, by):
    """distance to segment a-b (not wrapped)"""
    px, py = x - ax, y - ay; dx, dy = bx - ax, by - ay
    t = np.clip((px * dx + py * dy) / (dx * dx + dy * dy + 1e-9), 0, 1)
    return np.sqrt((px - t * dx) ** 2 + (py - t * dy) ** 2), t

def poly_dist(x, y, pts, wrap=None):
    """min distance to a polyline (list of (x,y)); wrap=(w,h) repeats it in a 3x3 neighbourhood"""
    d = np.full(x.shape, 1e9, f32)
    offs = [(0, 0)] if wrap is None else [(i * wrap[0], j * wrap[1]) for i in (-1, 0, 1) for j in (-1, 0, 1)]
    for ox, oy in offs:
        for (a, b) in zip(pts[:-1], pts[1:]):
            bb = (min(a[0], b[0]) + ox, max(a[0], b[0]) + ox, min(a[1], b[1]) + oy, max(a[1], b[1]) + oy)
            dd, _ = seg_dist(x, y, a[0] + ox, a[1] + oy, b[0] + ox, b[1] + oy)
            d = np.minimum(d, dd)
    return d

def rect_sdf(x, y, x0, y0, x1, y1, r=0.0):
    """signed distance to an axis-aligned (rounded) rectangle, negative inside"""
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2; hx, hy = (x1 - x0) / 2 - r, (y1 - y0) / 2 - r
    qx = np.abs(x - cx) - hx; qy = np.abs(y - cy) - hy
    return np.sqrt(np.maximum(qx, 0) ** 2 + np.maximum(qy, 0) ** 2) + np.minimum(np.maximum(qx, qy), 0) - r

def text_mask(w, h, lines, font=FONT_B, fill=0.8):
    """lines: [(text, cx, cy, size_px, (sx stretch))]; returns h x w float mask"""
    im = Image.new('L', (w, h), 0); d = ImageDraw.Draw(im)
    for ln in lines:
        t, cx, cy, sz = ln[:4]; sx = ln[4] if len(ln) > 4 else 1.0
        f = ImageFont.truetype(ln[5] if len(ln) > 5 else font, int(sz))
        bb = d.textbbox((0, 0), t, font=f); tw, th = bb[2] - bb[0], bb[3] - bb[1]
        tmp = Image.new('L', (tw + 8, th + 8), 0); ImageDraw.Draw(tmp).text((4 - bb[0], 4 - bb[1]), t, font=f, fill=255)
        if sx != 1.0: tmp = tmp.resize((max(1, int(tmp.width * sx)), tmp.height), Image.LANCZOS)
        im.paste(tmp, (int(cx - tmp.width / 2), int(cy - tmp.height / 2)), tmp)
    return np.asarray(im, f32) / 255.0

def rough_metal(h, w, seed, base, var=0.08, scale=1.0):
    """painted / bare steel: mottling, fine grain, faint scratches"""
    c = col(base) * (1 + var * fnoise(h, w, seed, 2.6) + var * 0.5 * fnoise(h, w, seed + 1, 1.2))[..., None]
    return c

def grime(h, w, seed, amt=0.25, beta=3.0):
    g = ss(0.3, 2.2, fnoise(h, w, seed, beta)); return (1 - amt * g)[..., None]

def scratches(h, w, seed, n=80, length=(0.03, 0.15), amt=0.3, ang=None):
    r = R(seed); x, y = grid(h, w); s = max(h, w)
    sc = np.zeros((h, w), f32)
    for _ in range(n):
        cx, cy = r.uniform(0, w), r.uniform(0, h); L = r.uniform(*length) * s
        a = r.uniform(0, math.pi) if ang is None else ang + r.normal(0, 0.15)
        ca, sa = math.cos(a), math.sin(a)
        dx = wrapd(x, cx, w); dy = wrapd(y, cy, h)
        t = dx * ca + dy * sa; q = -dx * sa + dy * ca
        m = np.abs(t) < L / 2
        sc = np.maximum(sc, m * np.exp(-(q / r.uniform(0.5, 1.3)) ** 2) * r.uniform(0.3, 1) * (1 - (2 * np.abs(t) / L) ** 2).clip(0, 1))
    return sc * amt

def rivets(h, w, pts, rr, seed, dome=1.0):
    """height field + mask of round rivet heads, wrapped"""
    x, y = grid(h, w); r = R(seed)
    hf = np.zeros((h, w), f32); m = np.zeros((h, w), f32)
    for (cx, cy) in pts:
        k = rr * r.uniform(0.92, 1.08)
        d = np.sqrt(wrapd(x, cx, w) ** 2 + wrapd(y, cy, h) ** 2) / k
        hh = np.clip(1 - d * d, 0, 1) ** 0.5 * dome
        hf = np.maximum(hf, hh); m = np.maximum(m, ss(1.05, 0.95, d))
    return hf, m

def to_u8(c):
    return (np.clip(c, 0, 1) * 255 + 0.5).astype(np.uint8)

def save_bmp(path, rgb, alpha=None):
    """24-bit BMP when opaque, else 32-bit with alpha (BITMAPV4, what the port reads)"""
    if alpha is None:
        Image.fromarray(to_u8(rgb), 'RGB').save(path)
    else:
        a = to_u8(alpha)
        Image.fromarray(np.dstack([to_u8(rgb), a]), 'RGBA').save(path)
