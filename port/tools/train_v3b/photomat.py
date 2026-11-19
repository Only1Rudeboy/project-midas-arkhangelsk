# Train v3b: photographic material library.
# Source pictures are newly generated material photos (no game data) kept in
# SRC as <name>.jpg. Each is made seamless (offset blend with a variance-
# preserving window, x then y), de-lit (large-scale lighting divided out) and
# cached, then resampled onto any texture size as a whole number of repeats,
# so every result tiles exactly.
import os, math
import numpy as np
from PIL import Image
f32 = np.float32
SRC = os.environ.get('TRAINV3B_SRC', '/workspace/ge/train/v3b/src')
_cache = {}

def _pblur(a, s):
    if a.ndim == 3: return np.stack([_pblur(a[..., c], s) for c in range(a.shape[2])], -1)
    h, w = a.shape
    fy = np.fft.fftfreq(h)[:, None]; fx = np.fft.rfftfreq(w)[None, :]
    g = np.exp(-2 * (math.pi * s) ** 2 * (fx ** 2 + fy ** 2)).astype(f32)
    return np.fft.irfft2(np.fft.rfft2(a) * g, s=a.shape).astype(f32)

def _seam1(I, axis):
    n = I.shape[axis]
    t = (np.arange(n) + 0.5) / n
    w = np.sin(math.pi * t) ** 2                     # 0 at the borders, 1 in the middle
    sh = [1, 1, 1]; sh[axis] = n; w = w.reshape(sh).astype(f32)
    Rr = np.roll(I, n // 2, axis)
    m = I.mean((0, 1), keepdims=True)
    return m + (w * (I - m) + (1 - w) * (Rr - m)) / np.sqrt(w * w + (1 - w) ** 2)

def base(name):
    """seamless, de-lit photo (float RGB 0..1, ~1024^2)"""
    if name in _cache: return _cache[name]
    im = np.asarray(Image.open('%s/%s.jpg' % (SRC, name)).convert('RGB'), f32) / 255.0
    im = im ** 2.2                                   # work in linear light
    im = _seam1(_seam1(im, 1), 0)
    low = _pblur(im, im.shape[0] / 10.0)
    m = im.mean((0, 1), keepdims=True)
    im = im / np.maximum(low, 1e-3) * m              # remove soft lighting / blotches
    im = np.clip(im, 0, None) ** (1 / 2.2)
    _cache[name] = im.astype(f32)
    return _cache[name]

def _resize_wrap(img, h, w):
    """resample a periodic image to h x w keeping it periodic"""
    H, W = img.shape[:2]; p = 16
    pad = np.concatenate([img[-p:], img, img[:p]], 0)
    pad = np.concatenate([pad[:, -p:], pad, pad[:, :p]], 1)
    sy, sx = h / H, w / W
    out = []
    for c in range(3):
        ch = Image.fromarray(pad[..., c].astype(f32), 'F').resize((int(round((W + 2 * p) * sx)), int(round((H + 2 * p) * sy))), Image.LANCZOS)
        out.append(np.asarray(ch, f32))
    o = np.stack(out, -1)
    oy, ox = int(round(p * sy)), int(round(p * sx))
    return o[oy:oy + h, ox:ox + w]

def photo(name, H, W, seed=0, rep=1, rot=False, flip=False):
    """photo material tiled exactly onto H x W; `rep` repeats across the larger side"""
    b = base(name)
    if rot: b = np.ascontiguousarray(np.rot90(b))
    r = np.random.default_rng(seed)
    b = np.roll(b, (int(r.integers(0, b.shape[0])), int(r.integers(0, b.shape[1]))), (0, 1))
    if flip and r.random() < 0.5: b = b[:, ::-1]
    s = max(H, W)
    ny = max(1, int(round(rep * H / s))); nx = max(1, int(round(rep * W / s)))
    t = _resize_wrap(b, H // ny, W // nx)
    o = np.tile(t, (ny, nx, 1))
    if o.shape[0] != H or o.shape[1] != W:
        o = _resize_wrap(o, H, W)
    return o.astype(f32)

def lum(c): return c[..., 0] * 0.299 + c[..., 1] * 0.587 + c[..., 2] * 0.114

def detail(name, H, W, seed=0, rep=1, rot=False, amt=1.0, keep_hue=0.0):
    """relative detail map (mean 1), optionally keeping some of the photo's own hue"""
    p = photo(name, H, W, seed, rep, rot)
    l = lum(p); m = max(1e-4, float(l.mean()))
    d = (1 + amt * (l / m - 1))[..., None] * np.ones(3, f32)
    if keep_hue:
        ch = p / np.maximum(l[..., None], 1e-3)
        ch = ch / np.maximum(ch.reshape(-1, 3).mean(0), 1e-3)
        d = d * (1 + keep_hue * (ch - 1))
    return np.clip(d, 0, 4).astype(f32)

def tinted(name, H, W, base_rgb, seed=0, rep=1, rot=False, amt=1.0, keep_hue=0.5):
    return np.array(base_rgb, f32)[None, None, :] * detail(name, H, W, seed, rep, rot, amt, keep_hue)

def height(name, H, W, seed=0, rep=1, rot=False, sigma=1.0):
    """pseudo height from luminance (bright = high), zero-mean, unit std"""
    l = lum(photo(name, H, W, seed, rep, rot))
    if sigma: l = _pblur(l, sigma)
    l = l - l.mean(); return (l / (l.std() + 1e-6)).astype(f32)
