"""v4r: HQ watch face texture (Omega Seamaster Professional 300M quartz,
ref. 2541.80 - Bond's GoldenEye watch). Top-down planar map of dial + bezel.
Local units: 10 per mm; X = 3 o'clock, Z = 6 o'clock; image covers X,Z in [-E,E].
Writes watch_hq_face.rgb (N*N*3 raw RGB)."""
import math, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter
N = 1024; SS = 2; M = N * SS; E = 205.0
K = M / (2 * E)
FD = '/usr/share/fonts/truetype/'
def P(x, z): return ((x + E) * K, (z + E) * K)
def font(name, h): return ImageFont.truetype(FD + name, max(4, int(h * K)))
img = Image.new('RGB', (M, M), (150, 152, 156))
d = ImageDraw.Draw(img)
# ---- bezel (R 150..197 blue aluminium insert, 197..205 steel edge)
d.ellipse([*P(-205, -205), *P(205, 205)], fill=(168, 172, 178))
d.ellipse([*P(-198, -198), *P(198, 198)], fill=(44, 78, 150))
# subtle anodised gradient
grad = Image.new('L', (M, M)); gd = ImageDraw.Draw(grad)
for i in range(64):
    r = 198 - i * 0.75
    gd.ellipse([*P(-r, -r), *P(r, r)], fill=int(40 + i))
SIL = (222, 226, 232)
def polar(r, deg): a = math.radians(deg); return P(r * math.sin(a), -r * math.cos(a))
for m in range(60):
    a = m * 6
    if m == 0:
        tri = [polar(194, -7), polar(194, 7), polar(162, 0)]
        d.polygon(tri, fill=SIL)
        cx, cy = polar(181, 0); rr = 5.2 * K
        d.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], fill=(245, 245, 235), outline=(120, 120, 120))
    elif m % 10 == 0:
        continue
    elif m < 15:
        w = 3.0 if m % 5 else 5.0; r0 = 176 if m % 5 else 172
        p0 = polar(r0, a); p1 = polar(194, a)
        d.line([p0, p1], fill=SIL, width=int(w * K))
    elif m % 5 == 0:
        d.line([polar(172, a), polar(194, a)], fill=SIL, width=int(6 * K))
    else:
        cx, cy = polar(186, a); rr = 2.3 * K
        d.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], fill=SIL)
fnum = font('liberation/LiberationSans-Bold.ttf', 19)
for n in (10, 20, 30, 40, 50):
    a = n * 6
    t = Image.new('RGBA', (int(60 * K), int(30 * K)), (0, 0, 0, 0))
    td = ImageDraw.Draw(t); td.text((t.width / 2, t.height / 2), str(n), font=fnum, fill=SIL, anchor='mm')
    t = t.rotate(-a, resample=Image.BICUBIC, expand=True)  # top toward outside
    cx, cy = polar(178, a)
    img.paste(t, (int(cx - t.width / 2), int(cy - t.height / 2)), t)
d = ImageDraw.Draw(img)
# ---- dial (R 150): deep blue with horizontal wave relief
dial = Image.new('RGB', (M, M), (24, 44, 96)); dd = ImageDraw.Draw(dial)
step = 7.0; amp = 1.9; wl = 17.0
z = -150.0
while z < 151:
    pts = []
    x = -152.0
    while x < 152:
        pts.append(P(x, z + amp * math.sin(2 * math.pi * x / wl)))
        x += 1.0
    dd.line(pts, fill=(52, 82, 148), width=int(1.6 * K))
    pts2 = [(px, py + 1.3 * K) for px, py in pts]
    dd.line(pts2, fill=(14, 28, 66), width=int(1.0 * K))
    z += step
# light falloff (centre brighter, like the film close-ups)
mask = Image.new('L', (M, M), 0); md = ImageDraw.Draw(mask)
for i in range(40):
    r = 150 - i * 3.5
    md.ellipse([*P(-r - 20, -r - 25), *P(r - 20, r - 25)], fill=int(i * 2.2))
bright = Image.eval(dial, lambda v: min(255, int(v * 1.35)))
dial = Image.composite(bright, dial, mask.filter(ImageFilter.GaussianBlur(30 * SS)))
dmask = Image.new('L', (M, M), 0); ImageDraw.Draw(dmask).ellipse([*P(-151, -151), *P(151, 151)], fill=255)
img.paste(dial, (0, 0), dmask)
d = ImageDraw.Draw(img)
WH = (236, 238, 240)
# minute track dots
for m in range(60):
    cx, cy = polar(144, m * 6); rr = (1.5 if m % 5 else 0) * K
    if rr: d.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], fill=WH)
# date window (3 o'clock), white disc with black numerals
d.rectangle([*P(70, -12), *P(99, 12)], fill=(244, 244, 240))
d.text(P(84.5, 0.5), '12', font=font('liberation/LiberationSans-Bold.ttf', 17), fill=(15, 15, 15), anchor='mm')
# printing
d.text(P(0, -61), '\u03a9', font=font('dejavu/DejaVuSerif.ttf', 21), fill=WH, anchor='mm')
d.text(P(0, -44), 'OMEGA', font=font('liberation/LiberationSans-Bold.ttf', 10.5), fill=WH, anchor='mm')
d.text(P(0, 41), 'Seamaster', font=font('liberation/LiberationSerif-Italic.ttf', 15), fill=WH, anchor='mm')
d.text(P(0, 55), 'PROFESSIONAL', font=font('liberation/LiberationSans-Regular.ttf', 7.2), fill=WH, anchor='mm')
d.text(P(0, 69), '300m/1000ft', font=font('liberation/LiberationSans-Regular.ttf', 11), fill=WH, anchor='mm')
d.text(P(-22, 137), 'SWISS', font=font('liberation/LiberationSans-Regular.ttf', 4.5), fill=WH, anchor='mm')
d.text(P(22, 137), 'MADE', font=font('liberation/LiberationSans-Regular.ttf', 4.5), fill=WH, anchor='mm')
out = img.resize((N, N), Image.LANCZOS)
out.save(sys.argv[1] + '.png')
open(sys.argv[1], 'wb').write(out.tobytes())
