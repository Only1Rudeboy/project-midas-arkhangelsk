#!/usr/bin/env python3
"""v27.4: mock render (no game, no ROM textures) of Mission Select, stock (left) vs v27.4
five rows (right), at 2x of the 440 x 330 frontend, from the layout the menu harness prints
(port_b3menu.c constants). Grey boxes stand in for the photos; the Bunker 3 tile is the
mirrored, cold-tinted Bunker 2 photo in game; here highlighted."""
import json, sys
from PIL import Image, ImageDraw, ImageFont
L = json.load(open(sys.argv[2])); out = sys.argv[3]
K, Y0 = L['k'], L['y0']; S = 2
NAMES = ['DAM', 'FACILITY', 'RUNWAY', 'SURFACE', 'BUNKER', 'SILO', 'FRIGATE', 'SURFACE', 'BUNKER', 'STATUE',
         'ARCHIVES', 'STREETS', 'DEPOT', 'TRAIN', 'JUNGLE', 'CONTROL', 'CAVERNS', 'CRADLE', 'AZTEC', 'EGYPTIAN']
XT = [73, 142, 212, 282, 352]
try: F = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 9 * S)
except OSError: F = ImageFont.load_default()
def sx(mx): return (220 + K * mx) * S
def sy(my): return (Y0 - K * my) * S
def rect(d, x0, y0, x1, y1, c, ox): d.rectangle([ox + sx(x0), sy(y0), ox + sx(x1), sy(y1)], fill=c)
img = Image.new('RGB', (880 * 2 + 20, 660 + 40), (0, 0, 0)); d = ImageDraw.Draw(img)
for panel, rows5 in ((0, 0), (1, 1)):
    ox = panel * (880 + 20); P = L['npitch'] if rows5 else L['pitch']; nrows = 5 if rows5 else 4
    gap = P - 493; ys = L['rows'] if rows5 else L['stock']
    d.rectangle([ox, 0, ox + 880, 660], fill=(10, 10, 10))
    rect(d, -1821, 2107, 1679, 2023, (106, 102, 83), ox)
    for r in range(nrows):
        ft = 2023 - r * P; fb = ft - 493
        rect(d, -1821, ft, 1679, fb, (27, 27, 27), ox)
        if r == 4: rect(d, -1099, ft, 1679, fb, (106, 102, 83), ox)
        g = gap / 197.0
        rect(d, -1821, fb, 1679, fb - 84 * g if r < nrows - 1 else fb - 84, (106, 102, 83), ox)
        if r < nrows - 1:
            rect(d, -1821, fb - 84 * g, 1679, fb - 113 * g, (126, 121, 97), ox)
            rect(d, -1821, fb - 113 * g, 1679, fb - gap, (106, 102, 83), ox)
        else:
            rect(d, -1821, fb - 84, 1679, fb - 130, (126, 121, 97), ox)
            rect(d, -1821, fb - 130, 1679, -9999, (183, 176, 143), ox)
        for c in range(5 if r < 4 else 1):
            x0 = -1793 + c * 695; t0 = ft - 26
            hi = (r == 4)
            col = (235, 248, 255) if hi else ((98, 110, 120) if r == 4 else (110, 110, 110))
            rect(d, x0, t0, x0 + 666, t0 - 425, col, ox)
            name = 'BUNKER 3' if r == 4 else NAMES[r * 5 + c]
            if r == 4: d.text((ox + sx(x0) + 6, sy(t0) + 4), 'B2 photo\nmirrored', fill=(40, 40, 60), font=F)
            tc = (255, 255, 0) if hi else (150, 150, 150)
            d.text((ox + (XT[c] - 31) * S, (ys[r] + 29) * S - 11 * S), name, fill=tc, font=F)
    d.text((ox + 8, 662), ('v27.3 stock grid (Bunker 3 = text label below)' if not rows5 else
                          'v27.4: five rows, pitch %.1f px, BUNKER 3 tile (highlighted)' % (K * P)), fill=(220, 220, 220), font=F)
    d.line([ox, 660, ox + 880, 660], fill=(255, 0, 0))
img.save(out)
print('render_menu: %s (%dx%d, mock: geometry from port_b3menu.c, no ROM textures)' % (out, img.width, img.height))
