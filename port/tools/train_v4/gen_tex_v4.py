# Train v4: newly authored materials for the locomotive (room 55), ids 0xF8D..0xFA2.
# Procedural structure (FFT noise, rivets, stencils from train_v2/gen_tex.py) on top of the v3b
# photographic material library (photomat: newly generated material photos, no game data).
# Writes <out>/tNNNNN.bmp (HD, Data/Textures/Base) + previews and rewrites port_trainpatch_tex.h
# with ALL virtual bases (the 13 v2 bases are copied unchanged from the current header).
import sys, os, re, math
import numpy as np
from PIL import Image, ImageDraw, ImageFont
HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, '..', 'train_v2', 'gen_tex.py')).read()
src = src[:src.index('# id, name, size, fn, seed')]
OUT = sys.argv[1] if len(sys.argv) > 1 else '/workspace/ge/train/v4/work/tex'
sys.argv = [sys.argv[0], OUT]
exec(compile(src, 'gen_tex.py', 'exec'))
sys.path.insert(0, os.path.join(HERE, '..', 'train_v3b'))
import photomat as PM
HDR = '/workspace/train_wt/port/src/port_trainpatch_tex.h'

def lerp(a, b, t): return a * (1 - t[..., None]) + b * t[..., None]
def paint_wear(c, n, seed, edge=None, amt=1.0, bare=(0.17, 0.16, 0.15)):
    chipn = fnoise(n, seed, 2.7) + (edge * 2.2 if edge is not None else 0)
    chip = ss(2.1, 2.35, chipn + 0.3 * fnoise(n, seed + 1, 2.0)) * amt
    st = col(bare) * (1 + 0.2 * fnoise(n, seed + 2, 2.2)[..., None])
    rust = col((0.33, 0.15, 0.06)) * (1 + 0.25 * fnoise(n, seed + 3, 1.5)[..., None])
    rm = ss(-0.2, 0.8, fnoise(n, seed + 4, 1.8))
    return lerp(c, lerp(st, rust, rm), chip)
def streaks(n, seed, amt=0.25):
    """vertical grime streaks (image down = world down)"""
    s = fnoise(n, seed, 1.8, ax=14, ay=1)
    return 1 - amt * ss(0.2, 1.8, s)
def text(w, h, lines): return _text_mask(w, h, lines)
def rect_mask(x, y, x0, y0, x1, y1, soft=1.5):
    return ss(-soft, soft, np.minimum(np.minimum(x - x0, x1 - x), np.minimum(y - y0, y1 - y)))

# ---- 0xF8D exterior body: TE-series green, welded panels, one yellow band (v 0.62..0.71 -> y 52..49) ----
def armor(n, seed):
    x, y = grid(n); u, v = x / n, y / n
    base = PM.tinted('olive_steel', n, n, (0.16, 0.30, 0.17), seed, rep=2, amt=0.45, keep_hue=0.2)
    h = 0.25 * fnoise(n, seed + 1, 4.0)
    seam = ss(n * 0.004, 0, np.abs(wrapd(x, n * 0.5, n)))           # welded vertical panel joint
    h += 0.5 * seam
    band = ss(0.618, 0.622, v) * ss(0.712, 0.708, v)
    yel = col((0.78, 0.60, 0.12)) * PM.detail('hammertone', n, n, seed + 2, 2, amt=0.3)
    c = lerp(base, yel, band)
    pin = ss(0.004, 0.0, np.abs(v - 0.615)) + ss(0.004, 0.0, np.abs(v - 0.715))
    c *= (1 - 0.35 * pin)[..., None]
    c = paint_wear(c, n, seed + 5, seam * 0.6, 0.6)
    c *= streaks(n, seed + 7, 0.22)[..., None]
    c *= (1 - 0.18 * ss(0.75, 1.0, v))[..., None]                     # road dirt low on the body
    c *= shade(h, 14.0)[..., None]
    return np.clip(c, 0, 1)
# ---- 0xF8E roof: grey, soot from the stack, anti-slip, seams ----
def roofmat(n, seed):
    x, y = grid(n)
    c = PM.tinted('grey_steel', n, n, (0.30, 0.31, 0.30), seed, rep=2, amt=0.5, keep_hue=0.1)
    seam = ss(n * 0.005, 0, np.abs(wrapd(x, 0, n)))
    soot = ss(-0.6, 1.6, fnoise(n, seed + 1, 2.4))
    c = lerp(c, col((0.06, 0.06, 0.06)), 0.55 * soot)
    c = paint_wear(c, n, seed + 2, seam, 0.5)
    c *= shade(0.2 * fnoise(n, seed + 3, 3.6) + 0.6 * seam, 12.0)[..., None]
    return np.clip(c, 0, 1)
# ---- 0xF8F louvre shutters (exterior radiator): angled slats in a frame ----
def louvre(n, seed):
    x, y = grid(n); u, v = x / n, y / n
    k = 9; f = (v * k) % 1.0
    slat = ss(0.0, 0.75, f) * ss(1.0, 0.85, f)
    h = slat * 0.8
    gap = ss(0.80, 0.9, f)
    c = PM.tinted('olive_steel', n, n, (0.15, 0.27, 0.15), seed, rep=2, amt=0.35, keep_hue=0.2)
    c = c * (0.55 + 0.55 * slat)[..., None]
    c = lerp(c, col((0.02, 0.02, 0.02)), gap * 0.9)
    frm = 1 - rect_mask(x, y, n * 0.03, -10, n * 0.97, n + 10, 2)
    c = lerp(c, col((0.15, 0.27, 0.15)), frm)
    c = paint_wear(c, n, seed + 3, frm, 0.5)
    c *= streaks(n, seed + 4, 0.25)[..., None]
    c *= shade(h + 0.5 * frm, 10.0)[..., None]
    return np.clip(c, 0, 1)
# ---- 0xF90 underframe: black, brake dust, rust, grease ----
def uframe(n, seed):
    c = PM.tinted('grey_steel', n, n, (0.07, 0.065, 0.06), seed, rep=2, amt=0.6, keep_hue=0.0)
    dust = ss(-0.5, 1.5, fnoise(n, seed + 1, 2.0))
    c = lerp(c, col((0.24, 0.15, 0.09)), 0.45 * dust)
    gr = ss(1.0, 2.0, fnoise(n, seed + 2, 2.6))
    c = lerp(c, col((0.02, 0.02, 0.015)), 0.6 * gr)
    c *= shade(0.3 * fnoise(n, seed + 3, 3.2), 10.0)[..., None]
    return np.clip(c, 0, 1)
# ---- 0xF91 wheel face: disc wheel with hub, bolts, polished tyre rim ----
def wheel(n, seed):
    x, y = grid(n); dx, dy = (x - n / 2) / (n / 2), (y - n / 2) / (n / 2); r = np.sqrt(dx * dx + dy * dy)
    a = np.arctan2(dy, dx)
    c = PM.tinted('grey_steel', n, n, (0.10, 0.09, 0.085), seed, rep=1, amt=0.5)
    tyre = ss(0.80, 0.82, r)
    c = lerp(c, col((0.42, 0.41, 0.39)) * PM.detail('brushed', n, n, seed, 1, amt=0.5), tyre)
    c = lerp(c, col((0.20, 0.19, 0.18)), ss(0.86, 0.88, r) * ss(0.95, 0.93, r))
    hub = ss(0.30, 0.28, r)
    c = lerp(c, col((0.16, 0.15, 0.14)), hub)
    h = 0.6 * ss(0.32, 0.28, r) + 0.4 * ss(0.78, 0.82, r) + 0.2 * ss(0.5, 0.0, np.abs(r - 0.55)) * 0
    bolts = np.zeros_like(r)
    for k in range(8):
        bx, by = 0.2 * math.cos(k * math.pi / 4), 0.2 * math.sin(k * math.pi / 4)
        bolts = np.maximum(bolts, ss(0.045, 0.03, np.sqrt((dx - bx) ** 2 + (dy - by) ** 2)))
    h += 0.5 * bolts
    rust = ss(0.0, 1.8, fnoise(n, seed + 3, 2.0)) * (r < 0.8)
    c = lerp(c, col((0.30, 0.15, 0.07)), 0.5 * rust)
    c *= shade(h, 12.0)[..., None]
    return np.clip(c, 0, 1)
# ---- 0xF92 engine room wall: pale green (Soviet "salad") panels, rivet lines ----
def inwall(n, seed, rgb=(0.47, 0.58, 0.48)):
    x, y = grid(n)
    c = PM.tinted('hammertone', n, n, rgb, seed, rep=2, amt=0.25, keep_hue=0.0)
    seam = ss(n * 0.004, 0, np.abs(wrapd(x, 0, n))) + ss(n * 0.004, 0, np.abs(wrapd(y, 0, n)))
    pts = [(n * 0.025, (j + 0.5) * n / 16) for j in range(16)] + [((j + 0.5) * n / 16, n * 0.025) for j in range(16)]
    hr, mr, ring = rivet_field(n, pts, n * 0.012, seed + 1)
    h = 0.15 * fnoise(n, seed + 2, 4.0) + 0.6 * seam + 0.6 * hr
    c = paint_wear(c, n, seed + 3, mr * 0.5 + seam * 0.5, 0.35)
    oil = ss(0.6, 2.2, fnoise(n, seed + 4, 2.2)) * ss(0.6, 1.0, y / n)
    c = lerp(c, col((0.12, 0.10, 0.06)), 0.45 * oil)
    c *= streaks(n, seed + 5, 0.12)[..., None]
    c *= shade(h, 12.0)[..., None]
    return np.clip(c, 0, 1)
# ---- 0xF93 chequer plate floor tile (one plate = one repeat, edge bevel + 4 countersunk bolts) ----
def cheq(n, seed):
    x, y = grid(n)
    p = n / 12.0
    def lozenge(ox, oy, ang):
        X = wrapd(x, ox, p); Y = wrapd(y, oy, p)
        ca, sa = math.cos(ang), math.sin(ang)
        U = X * ca + Y * sa; V = -X * sa + Y * ca
        return ss(1.0, 0.0, np.sqrt((U / (p * 0.36)) ** 2 + (V / (p * 0.09)) ** 2))
    h = np.maximum(lozenge(0, 0, math.pi / 4), lozenge(p / 2, p / 2, -math.pi / 4))
    c = PM.tinted('brushed', n, n, (0.33, 0.33, 0.32), seed, rep=1, amt=0.4)
    c = lerp(c, col((0.48, 0.47, 0.45)), 0.5 * h)                     # worn shiny tops
    e = np.minimum(np.minimum(x, n - 1 - x), np.minimum(y, n - 1 - y))
    edge = ss(n * 0.012, 0, e)
    c = lerp(c, col((0.05, 0.05, 0.05)), edge)
    bolts = np.zeros((n, n), f32)
    for bx, by in ((0.06, 0.06), (0.94, 0.06), (0.06, 0.94), (0.94, 0.94)):
        d = np.sqrt((x - bx * n) ** 2 + (y - by * n) ** 2) / (n * 0.018)
        bolts = np.maximum(bolts, ss(1.0, 0.8, d))
        c = lerp(c, col((0.10, 0.10, 0.10)), ss(1.0, 0.9, d) * ss(0.4, 0.5, d))
    oil = ss(0.4, 2.0, fnoise(n, seed + 2, 2.2))
    c = lerp(c, col((0.05, 0.045, 0.035)), 0.55 * oil)
    c *= shade(0.9 * h - 0.5 * edge + 0.3 * bolts, 10.0)[..., None]
    return np.clip(c, 0, 1)
# ---- 0xF94 machinery enamel (diesel, compressor, cabinets sides) ----
def engine(n, seed):
    x, y = grid(n)
    c = PM.tinted('hammertone', n, n, (0.20, 0.25, 0.23), seed, rep=2, amt=0.35, keep_hue=0.0)
    pts = [((i + 0.5) * n / 8, n * 0.04) for i in range(8)] + [((i + 0.5) * n / 8, n * 0.96) for i in range(8)]
    hr, mr, ring = rivet_field(n, pts, n * 0.016, seed + 1, 0.5)
    flange = ss(n * 0.015, n * 0.01, np.abs(wrapd(y, 0, n)))
    h = 0.15 * fnoise(n, seed + 2, 4.0) + 0.5 * flange + 0.8 * hr
    oil = ss(0.3, 2.0, fnoise(n, seed + 3, 2.4)) * (0.5 + 0.5 * ss(0.3, 1.0, y / n))
    c = lerp(c, col((0.06, 0.05, 0.03)), 0.6 * oil)
    c = paint_wear(c, n, seed + 4, mr * 0.6 + flange * 0.4, 0.5, bare=(0.30, 0.29, 0.27))
    c *= streaks(n, seed + 5, 0.25)[..., None]
    c *= shade(h, 14.0)[..., None]
    return np.clip(c, 0, 1)
# ---- 0xF95 cylinder head covers: a row of bolted covers ----
def cylhead(n, seed):
    x, y = grid(n); u, v = x / n, y / n
    c = PM.tinted('hammertone', n, n, (0.22, 0.27, 0.25), seed, rep=1, amt=0.35)
    cov = rect_mask(x, y, n * 0.08, n * 0.08, n * 0.92, n * 0.92, 3)
    dome = cov * (1 - ((u - 0.5) ** 2 + (v - 0.5) ** 2) * 1.6)
    h = 0.8 * dome
    for bx, by in ((0.14, 0.14), (0.86, 0.14), (0.14, 0.86), (0.86, 0.86), (0.5, 0.14), (0.5, 0.86)):
        d = np.sqrt((u - bx) ** 2 + (v - by) ** 2) / 0.03
        h += 0.6 * ss(1.0, 0.6, d)
        c = lerp(c, col((0.36, 0.35, 0.33)), ss(1.0, 0.8, d))
    gap = 1 - ss(0.0, 0.01, np.minimum(np.minimum(u, 1 - u), np.minimum(v, 1 - v)))
    c = lerp(c, col((0.03, 0.03, 0.03)), gap)
    oil = ss(0.6, 2.0, fnoise(n, seed + 2, 2.2))
    c = lerp(c, col((0.07, 0.05, 0.03)), 0.5 * oil)
    c *= shade(h, 14.0)[..., None]
    return np.clip(c, 0, 1)
# ---- 0xF96 pipes: grey-blue paint with flow arrows bands ----
def pipe(n, seed):
    x, y = grid(n)
    c = PM.tinted('grey_steel', n, n, (0.30, 0.34, 0.38), seed, rep=1, amt=0.4, keep_hue=0.0)
    band = ss(n * 0.03, n * 0.025, np.abs(wrapd(x, n / 2, n)))
    c = lerp(c, col((0.62, 0.48, 0.10)), band)
    oil = ss(0.4, 2.0, fnoise(n, seed + 1, 2.2))
    c = lerp(c, col((0.06, 0.05, 0.04)), 0.5 * oil)
    c = paint_wear(c, n, seed + 2, None, 0.5)
    return np.clip(c, 0, 1)
# ---- 0xF97 driver's panel atlas: driver 0..0.62, assistant 0.62..1 (u); row 0 = top ----
def gauges(n, seed):
    H = n // 2; W = n
    x, y = np.mgrid[0:n, 0:n].astype(f32)[::-1][::-1]
    y, x = np.mgrid[0:n, 0:n].astype(f32)
    c = PM.tinted('hammertone', n, n, (0.34, 0.44, 0.44), seed, rep=1, amt=0.25)
    h = np.zeros((n, n), f32)
    img = Image.new('L', (n, n), 0); dr = ImageDraw.Draw(img)
    fnt = ImageFont.truetype(FONT, int(n * 0.022))
    r = np.random.default_rng(seed)
    def dial(cx, cy, rr, label, red=0.75):
        nonlocal c, h
        d = np.sqrt((x - cx) ** 2 + (y - cy) ** 2) / rr
        bez = ss(1.12, 1.05, d) * ss(0.92, 0.98, d)
        face = ss(0.97, 0.94, d)
        c = lerp(c, col((0.92, 0.91, 0.86)), face)
        c = lerp(c, col((0.10, 0.10, 0.10)), bez)
        h += 0.6 * bez
        ang = np.arctan2(y - cy, x - cx)
        for k in range(11):
            a = math.radians(135 + k * 27)
            tx, ty = cx + math.cos(a) * rr * 0.8, cy + math.sin(a) * rr * 0.8
            tx2, ty2 = cx + math.cos(a) * rr * 0.92, cy + math.sin(a) * rr * 0.92
            dr.line([(tx, ty), (tx2, ty2)], fill=255, width=max(1, int(rr * 0.05)))
        a0 = math.radians(135 + 270 * red)
        arc = face * ss(0.05, 0.0, np.abs(d - 0.86)) * (((ang - a0) % (2 * math.pi)) < math.radians(270 * (1 - red)) * 1.0)
        c = lerp(c, col((0.80, 0.08, 0.05)), arc)
        a = math.radians(135 + 270 * r.uniform(0.15, 0.6))
        dr.line([(cx, cy), (cx + math.cos(a) * rr * 0.78, cy + math.sin(a) * rr * 0.78)], fill=255, width=max(2, int(rr * 0.07)))
        bb = dr.textbbox((0, 0), label, font=fnt)
        dr.text((cx - (bb[2] - bb[0]) / 2, cy + rr * 0.35), label, font=fnt, fill=255)
    def lamp_(cx, cy, rr, rgb):
        nonlocal c, h
        d = np.sqrt((x - cx) ** 2 + (y - cy) ** 2) / rr
        c = lerp(c, col(rgb), ss(1.0, 0.85, d)); c = lerp(c, col((0.08, 0.08, 0.08)), ss(1.3, 1.2, d) * ss(1.0, 1.1, d))
        h += 0.7 * ss(1.0, 0.3, d)
    def toggle(cx, cy, s):
        nonlocal c, h
        m = rect_mask(x, y, cx - s, cy - s * 1.5, cx + s, cy + s * 1.5, 1)
        c = lerp(c, col((0.12, 0.12, 0.12)), m); h += 0.3 * m
        k = rect_mask(x, y, cx - s * 0.25, cy - s * 1.6, cx + s * 0.25, cy, 1)
        c = lerp(c, col((0.70, 0.69, 0.66)), k); h += 0.6 * k
    # driver: 2 rows of dials (brake cyl, brake pipe, main res, ammeter, voltmeter, speed), lamps, switches
    D = 0.62 * n
    labels = ['ТЦ', 'ТМ', 'ГР', 'А', 'В', 'км/ч']
    for i, lb in enumerate(labels[:3]):
        dial(D * (0.18 + 0.29 * i), n * 0.25, n * 0.085, lb)
    for i, lb in enumerate(labels[3:]):
        dial(D * (0.18 + 0.29 * i), n * 0.52, n * (0.11 if lb == 'км/ч' else 0.07), lb, 0.85)
    for i in range(8):
        lamp_(D * (0.1 + 0.115 * i), n * 0.74, n * 0.014, [(0.9, 0.15, 0.1), (0.2, 0.8, 0.2), (0.95, 0.75, 0.1), (0.9, 0.9, 0.85)][i % 4])
    for i in range(10):
        toggle(D * (0.08 + 0.093 * i), n * 0.86, n * 0.012)
    # assistant: 2 dials, lamp row, switches
    A0 = D + n * 0.02; AW = n - A0
    dial(A0 + AW * 0.3, n * 0.30, n * 0.07, 'ДМ'); dial(A0 + AW * 0.72, n * 0.30, n * 0.07, 'ТМ')
    for i in range(5): lamp_(A0 + AW * (0.12 + 0.18 * i), n * 0.6, n * 0.014, [(0.2, 0.8, 0.2), (0.9, 0.15, 0.1)][i % 2])
    for i in range(5): toggle(A0 + AW * (0.12 + 0.18 * i), n * 0.78, n * 0.012)
    # divider between the two panels
    c = lerp(c, col((0.05, 0.05, 0.05)), ss(n * 0.006, 0, np.abs(x - D)))
    m = np.asarray(img, f32) / 255.0
    c = lerp(c, col((0.05, 0.05, 0.05)), m)
    e = np.minimum(np.minimum(x, n - 1 - x), np.minimum(y, n - 1 - y))
    c = lerp(c, col((0.06, 0.06, 0.06)), ss(n * 0.01, 0, e))
    c = paint_wear(c, n, seed + 5, None, 0.25)
    c *= shade(h, 6.0)[..., None]
    return np.clip(c, 0, 1)
# ---- 0xF98 desk top: driver half (u 0..0.5) + assistant half, brown bakelite with labels ----
def desktop(n, seed):
    y, x = np.mgrid[0:n, 0:n].astype(f32)
    c = PM.tinted('vinyl_grey', n, n, (0.20, 0.16, 0.12), seed, rep=1, amt=0.35)
    img = Image.new('L', (n, n), 0); dr = ImageDraw.Draw(img); fnt = ImageFont.truetype(FONT, int(n * 0.03))
    h = np.zeros((n, n), f32)
    for i, t in enumerate(['ПЕСОК', 'ТИФОН', 'СВИСТОК', 'ПРОЖЕКТОР', 'БУКСОВАНИЕ']):
        cx, cy = n * (0.08 + 0.085 * i), n * 0.55
        d = np.sqrt((x - cx) ** 2 + (y - cy) ** 2) / (n * 0.022)
        c = lerp(c, col((0.10, 0.10, 0.10)), ss(1.0, 0.9, d)); h += 0.6 * ss(1.0, 0.2, d)
        bb = dr.textbbox((0, 0), t, font=fnt)
        dr.text((cx - (bb[2] - bb[0]) / 2, cy + n * 0.04), t, font=ImageFont.truetype(FONT, int(n * 0.012)), fill=255)
    for i in range(4):
        cx, cy = n * (0.62 + 0.09 * i), n * 0.5
        d = np.sqrt((x - cx) ** 2 + (y - cy) ** 2) / (n * 0.02)
        c = lerp(c, col((0.12, 0.12, 0.12)), ss(1.0, 0.9, d)); h += 0.5 * ss(1.0, 0.2, d)
    m = np.asarray(img, f32) / 255.0
    c = lerp(c, col((0.85, 0.83, 0.75)), m)
    seam = ss(n * 0.004, 0, np.abs(x - n / 2)); c = lerp(c, col((0.04, 0.04, 0.04)), seam)
    e = np.minimum(np.minimum(x, n - 1 - x), np.minimum(y, n - 1 - y))
    c = lerp(c, col((0.36, 0.35, 0.33)), ss(n * 0.012, n * 0.008, e))
    wear = ss(0.6, 2.0, fnoise(n, seed + 3, 2.2)); c = lerp(c, col((0.30, 0.26, 0.20)), 0.3 * wear)
    c *= shade(h, 6.0)[..., None]
    return np.clip(c, 0, 1)
# ---- 0xF99 cab wall: pale turquoise painted panels with screws ----
def cabwall(n, seed): return inwall(n, seed, (0.50, 0.62, 0.60))
# ---- 0xF9A seat leatherette (brown) with quilting ----
def seat(n, seed):
    y, x = np.mgrid[0:n, 0:n].astype(f32)
    c = PM.tinted('leather_tan', n, n, (0.26, 0.16, 0.10), seed, rep=1, amt=0.6, keep_hue=0.3)
    q = ss(n * 0.01, 0, np.abs(wrapd(x, 0, n / 4))) + ss(n * 0.01, 0, np.abs(wrapd(y, 0, n / 3)))
    c *= (1 - 0.45 * np.clip(q, 0, 1))[..., None]
    pu = 0.5 + 0.5 * np.cos(x / (n / 4) * 2 * math.pi) * np.cos(y / (n / 3) * 2 * math.pi)
    c *= shade(0.6 * pu - 0.4 * q, 10.0)[..., None]
    return np.clip(c, 0, 1)
# ---- 0xF9B electrical cabinet front: two doors, handles, HV sign, vent slots (row 0 = top) ----
def cabinet(n, seed):
    y, x = np.mgrid[0:n, 0:n].astype(f32)
    c = PM.tinted('hammertone', n, n, (0.40, 0.44, 0.42), seed, rep=1, amt=0.3)
    h = 0.1 * fnoise(n, seed + 1, 4.0)
    gap = ss(n * 0.005, 0, np.abs(x - n / 2)) + (1 - ss(0, n * 0.01, np.minimum(np.minimum(x, n - 1 - x), np.minimum(y, n - 1 - y))))
    c = lerp(c, col((0.04, 0.04, 0.04)), np.clip(gap, 0, 1)); h -= 0.6 * gap
    for xc in (0.42, 0.58):
        m = rect_mask(x, y, n * (xc - 0.012), n * 0.40, n * (xc + 0.012), n * 0.56, 1.5)
        c = lerp(c, col((0.12, 0.12, 0.12)), m); h += 0.8 * m
    for j in range(6):
        for xc in (0.25, 0.75):
            m = rect_mask(x, y, n * (xc - 0.12), n * (0.72 + j * 0.035), n * (xc + 0.12), n * (0.72 + j * 0.035 + 0.012), 1)
            c = lerp(c, col((0.02, 0.02, 0.02)), m); h -= 0.4 * m
    for xc in (0.25, 0.75):   # HV warning triangle with lightning bolt
        tri = Image.new('L', (n, n), 0); dr = ImageDraw.Draw(tri)
        cx, cy, s = n * xc, n * 0.22, n * 0.11
        dr.polygon([(cx, cy - s), (cx + s, cy + s * 0.75), (cx - s, cy + s * 0.75)], fill=255)
        t = np.asarray(tri, f32) / 255.0
        c = lerp(c, col((0.88, 0.70, 0.10)), t)
        bolt = Image.new('L', (n, n), 0); d2 = ImageDraw.Draw(bolt)
        d2.polygon([(cx + s * 0.1, cy - s * 0.55), (cx - s * 0.25, cy + s * 0.15), (cx, cy + s * 0.1), (cx - s * 0.15, cy + s * 0.6),
                    (cx + s * 0.28, cy - s * 0.05), (cx + s * 0.02, cy), ], fill=255)
        c = lerp(c, col((0.05, 0.05, 0.05)), np.asarray(bolt, f32) / 255.0)
        m = text(n, n, [('ВЫСОКОЕ', 0.37, 0.035, 0.22), ('НАПРЯЖЕНИЕ', 0.405, 0.035, 0.22)])
        m = np.roll(m, int(n * (xc - 0.5)), 1)
        c = lerp(c, col((0.70, 0.08, 0.05)), m)
    c = paint_wear(c, n, seed + 4, None, 0.3)
    c *= streaks(n, seed + 5, 0.12)[..., None]
    c *= shade(h, 8.0)[..., None]
    return np.clip(c, 0, 1)
def rubber(n, seed):
    c = PM.tinted('rubber', n, n, (0.05, 0.05, 0.05), seed, rep=2, amt=0.5)
    return np.clip(c * (1 + 0.1 * fnoise(n, seed, 2.0))[..., None], 0, 1)
def bellows(n, seed):
    """black canvas gangway bellows; u = 1 fold"""
    y, x = np.mgrid[0:n, 0:n].astype(f32)
    c = PM.tinted('grey_canvas', n, n, (0.07, 0.07, 0.065), seed, rep=1, amt=0.5)
    f = 0.5 + 0.5 * np.cos(x / n * 2 * math.pi)
    c *= (0.45 + 0.8 * f)[..., None]
    dust = ss(0.0, 1.8, fnoise(n, seed + 1, 2.0)); c = lerp(c, col((0.22, 0.20, 0.17)), 0.25 * dust)
    return np.clip(c, 0, 1)
def radiator(n, seed):
    """radiator core: fine vertical fins + horizontal tubes, dusty"""
    y, x = np.mgrid[0:n, 0:n].astype(f32)
    fin = 0.5 + 0.5 * np.cos(x / n * 2 * math.pi * 48)
    tube = ss(0.0, 0.3, np.abs(((y / n) * 12) % 1.0 - 0.5))
    c = col((0.16, 0.17, 0.16)) * (0.35 + 0.8 * fin[..., None]) * (0.5 + 0.5 * tube[..., None])
    c *= PM.detail('brushed', n, n, seed, 2, amt=0.3)
    dust = ss(-0.5, 1.5, fnoise(n, seed + 1, 2.0)); c = lerp(c, col((0.25, 0.22, 0.18)), 0.35 * dust)
    return np.clip(c, 0, 1)
def marks(n, seed):
    """atlas (row 0 = top): red star (0..0.5, 0..0.5), coat of arms roundel (0.5..1, 0..0.5),
    bands: number, type, HV warning, no entry"""
    y, x = np.mgrid[0:n, 0:n].astype(f32)
    c = np.ones((n, n, 3), f32) * col((0.16, 0.30, 0.17))
    # star with a gold rim
    def starmask(cx, cy, R, r):
        im = Image.new('L', (n, n), 0); dr = ImageDraw.Draw(im)
        pts = [(cx + (R if k % 2 == 0 else r) * math.sin(k * math.pi / 5), cy - (R if k % 2 == 0 else r) * math.cos(k * math.pi / 5)) for k in range(10)]
        dr.polygon(pts, fill=255); return np.asarray(im, f32) / 255.0
    c = lerp(c, col((0.85, 0.66, 0.15)), starmask(n * 0.25, n * 0.26, n * 0.23, n * 0.095))
    c = lerp(c, col((0.70, 0.05, 0.04)), starmask(n * 0.25, n * 0.26, n * 0.205, n * 0.083))
    d = np.sqrt((x - n * 0.75) ** 2 + (y - n * 0.25) ** 2) / (n * 0.2)
    c = lerp(c, col((0.78, 0.60, 0.13)), ss(1.0, 0.97, d)); c = lerp(c, col((0.62, 0.06, 0.04)), ss(0.92, 0.89, d))
    m = text(n, n // 2, [('СССР', 0.5, 0.18, 0.18)]); m = np.roll(np.pad(m, ((0, n - n // 2), (0, 0))), n // 4, 1)
    c = lerp(c, col((0.85, 0.66, 0.15)), m)
    bands = [('2ТЭ10М-3112', (0.80, 0.70, 0.30)), ('СЕКЦИЯ А  ·  ДЕПО ЛЕНИНГРАД', (0.80, 0.70, 0.30)),
             ('ОПАСНО! ВЫСОКОЕ НАПРЯЖЕНИЕ', (0.90, 0.75, 0.10)), ('ВХОД ЗАПРЕЩЁН', (0.90, 0.90, 0.85))]
    for i, (t, rgb) in enumerate(bands):
        y0 = n // 2 + i * n // 8
        m = text(n, n // 8, [(t, 0.5, 0.62, 0.92)])
        sl = c[y0:y0 + n // 8]
        c[y0:y0 + n // 8] = lerp(sl, col(rgb), m)
    c = paint_wear(c, n, seed + 2, None, 0.3)
    c *= streaks(n, seed + 3, 0.12)[..., None]
    return np.clip(c, 0, 1)
def cabfloor(n, seed):
    """cab floor: ribbed brown rubber mat, one repeat across 1/3 of the cab"""
    y, x = np.mgrid[0:n, 0:n].astype(f32)
    c = PM.tinted('rubber', n, n, (0.13, 0.09, 0.07), seed, rep=1, amt=0.4)
    rib = 0.5 + 0.5 * np.cos(y / n * 2 * math.pi * 24)
    c *= (0.7 + 0.4 * rib)[..., None]
    e = np.minimum(np.minimum(x, n - 1 - x), np.minimum(y, n - 1 - y)); c = lerp(c, col((0.03, 0.03, 0.03)), ss(n * 0.01, 0, e))
    wear = ss(0.4, 2.0, fnoise(n, seed + 1, 2.0)); c = lerp(c, col((0.22, 0.18, 0.14)), 0.3 * wear)
    c *= shade(rib * 0.5, 6.0)[..., None]
    return np.clip(c, 0, 1)
def gener(n, seed):
    """traction generator frame: grey enamel, cooling slots, rating plate"""
    y, x = np.mgrid[0:n, 0:n].astype(f32)
    c = PM.tinted('hammertone', n, n, (0.30, 0.33, 0.33), seed, rep=1, amt=0.35)
    h = 0.1 * fnoise(n, seed + 1, 4.0)
    for j in range(10):
        m = rect_mask(x, y, n * 0.1, n * (0.05 + j * 0.1), n * 0.9, n * (0.05 + j * 0.1 + 0.03), 1.5) * (np.abs(x / n - 0.5) > 0.12)
        c = lerp(c, col((0.03, 0.03, 0.03)), m); h -= 0.5 * m
    m = rect_mask(x, y, n * 0.40, n * 0.40, n * 0.60, n * 0.52, 1)
    c = lerp(c, col((0.62, 0.58, 0.45)), m)
    t = text(n, n, [('ГП-311Б', 0.445, 0.03, 0.18), ('2000 кВт', 0.49, 0.02, 0.18)])
    c = lerp(c, col((0.1, 0.1, 0.1)), t * m)
    oil = ss(0.6, 2.0, fnoise(n, seed + 2, 2.2)); c = lerp(c, col((0.06, 0.05, 0.03)), 0.4 * oil)
    c *= shade(h, 8.0)[..., None]
    return np.clip(c, 0, 1)
def beam(n, seed):
    """buffer beam: red paint with black/yellow hazard chevrons at the ends? -> red + grime"""
    y, x = np.mgrid[0:n, 0:n].astype(f32)
    c = PM.tinted('hammertone', n, n, (0.48, 0.07, 0.05), seed, rep=1, amt=0.3)
    c = paint_wear(c, n, seed + 1, None, 0.7)
    c *= streaks(n, seed + 2, 0.3)[..., None]
    return np.clip(c, 0, 1)

TEX = [
    (0xF8D, 'loco_body_green', 1024, armor), (0xF8E, 'loco_roof', 1024, roofmat), (0xF8F, 'loco_louvre', 512, louvre),
    (0xF90, 'loco_underframe', 512, uframe), (0xF91, 'loco_wheel', 512, wheel), (0xF92, 'loco_inwall', 1024, inwall),
    (0xF93, 'loco_chequer', 1024, cheq), (0xF94, 'loco_engine', 1024, engine), (0xF95, 'loco_cylhead', 512, cylhead),
    (0xF96, 'loco_pipe', 512, pipe), (0xF97, 'loco_gauges', 2048, gauges), (0xF98, 'loco_desktop', 1024, desktop),
    (0xF99, 'loco_cabwall', 1024, cabwall), (0xF9A, 'loco_seat', 512, seat), (0xF9B, 'loco_cabinet', 1024, cabinet),
    (0xF9C, 'loco_rubber', 256, rubber), (0xF9D, 'loco_bellows', 512, bellows), (0xF9E, 'loco_radiator', 512, radiator),
    (0xF9F, 'loco_marks', 1024, marks), (0xFA0, 'loco_cabfloor', 512, cabfloor), (0xFA1, 'loco_generator', 1024, gener),
    (0xFA2, 'loco_beam', 512, beam),
]
assert [t[0] for t in TEX] == list(range(0xF8D, 0xFA3))
only = os.environ.get('ONLY')
base = {}
for num, name, S, fn in TEX:
    if only and name not in only.split(','): continue
    n = S // 2 if QUICK else S
    img = fn(n, num & 0xff).astype(f32)
    u8 = (np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)
    Image.fromarray(u8).save('%s/t%05d.bmp' % (OUT, num))
    Image.fromarray(u8).resize((384, 384), Image.LANCZOS).save('%s/prev/%s.jpg' % (OUT, name), quality=88)
    k = n // 32
    base[num] = img.reshape(32, k, 32, k, 3).mean((1, 3))
    print('tex %#x %-18s %d px mean %s' % (num, name, n, np.round(img.mean((0, 1)), 3)), flush=True)
if not only:
    old = open(HDR).read()
    blocks = re.findall(r'  \{ /\* (0x[0-9a-f]+) ([^ ]+) \*/\n(.*?)\n  \},\n', old, re.S)
    assert len(blocks) >= 13
    blocks = [b for b in blocks if int(b[0], 16) < 0xF8D]
    assert len(blocks) == 13, len(blocks)
    with open(HDR, 'w') as f:
        f.write('/* GENERATED by port/tools/train_v2/gen_tex.py (0xF80..0xF8C) + port/tools/train_v4/gen_tex_v4.py\n'
                ' * (0xF8D..0xFA2, the v4 locomotive). Low-res (32x32 RGBA5551) base of each new texture,\n'
                ' * box-averaged from the newly authored HD picture (Data/Textures/Base/tNNNNN.bmp). Not ROM data. */\n')
        f.write('#define TP_VTEX_FIRST 0xF80\n#define TP_VTEX_COUNT %d\n#define TP_VTEX_W 32\n#define TP_VTEX_H 32\n' % (13 + len(TEX)))
        f.write('static const u16 kTpVTex[TP_VTEX_COUNT][32 * 32] = {\n')
        for num, name, body in blocks:
            f.write('  { /* %s %s */\n%s\n  },\n' % (num, name, body))
        for num, name, S, fn in TEX:
            b = base[num]; px = []
            for yy in range(32):
                for xx in range(32):
                    rr, gg, bb = [int(min(255, max(0, round(v * 255)))) for v in b[yy, xx]]
                    px.append(((rr >> 3) << 11) | ((gg >> 3) << 6) | ((bb >> 3) << 1) | 1)
            f.write('  { /* %#x %s */\n' % (num, name))
            for i in range(0, 1024, 16): f.write('    ' + ','.join('0x%04x' % p for p in px[i:i + 16]) + ',\n')
            f.write('  },\n')
        f.write('};\n')
    print('wrote', HDR)
