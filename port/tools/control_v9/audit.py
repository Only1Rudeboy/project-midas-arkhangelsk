#!/usr/bin/env python3
"""control_v9 audit (stan unchanged since v7): clearance check + top-down overview from the LIVE stan
dumped by test_runtime (CP8_DUMP) and the generator's geometry.json.
usage: audit.py live_stan.txt out_dir"""
import json, re, struct, sys, zlib
from pathlib import Path
from shapely.geometry import Polygon, Point
from shapely.ops import unary_union
from PIL import Image, ImageDraw, ImageFont
HERE = Path(__file__).resolve().parent; ROOT = HERE.parents[2]
live, out = Path(sys.argv[1]), Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)
G = json.loads((HERE/'geometry.json').read_text())
rooms = {}
for line in live.read_text().split('\n'):
    if not line.strip(): continue
    f = line.split(); r = int(f[0]); v = list(map(int, f[2:]))
    pts = [(v[i], v[i+1]) for i in range(0, len(v), 3)]
    rooms.setdefault(r, []).append(Polygon(pts).buffer(0))
U = {r: unary_union(p) for r, p in rooms.items()}
r93 = U[93]
rep = {}
for r in (80, 87, 88, 90):
    rep['stan_clearance_93_to_%d' % r] = round(r93.distance(U[r]), 2)
    assert r93.distance(U[r]) >= 2.0, r
assert r93.intersection(U[85]).area < 1.0
rep['stan_overlap_93_85_area'] = round(r93.intersection(U[85]).area, 3)
# BG vertices of neighbouring rooms must not lie inside room 93's outline (+2 margin)
src = (ROOT/'assets/obseg/bg/bg_arec_all_p.c').read_text()
outline = Polygon(G['room93_outline']).buffer(2.0)
for r in (80, 87, 88, 90, 85):
    m = re.search(r'u32 point_table_binary_%d\[\] = \{(.*?)\};' % r, src, re.S)
    b = b''.join(struct.pack('>I', int(x, 16)) for x in re.findall(r'0x[0-9A-Fa-f]+', m.group(1)))
    d = zlib.decompressobj(-15).decompress(b[2:])
    o = re.search(r'\{&point_table_binary_%d, [^,]+, 0, ([-\d.]+), ([-\d.]+), ([-\d.]+)\}' % r, src)
    ox, oz = float(o.group(1)), float(o.group(3))
    inside = 0
    for i in range(0, len(d), 16):
        x, y, z = struct.unpack_from('>hhh', d, i)
        P = Point(x + ox, z + oz)
        if r == 85:
            # 85 shares the door edge with 93: its own wall-line vertices may sit <1.5 u on it
            if Polygon(G["room93_outline"]).buffer(-1.5).contains(P): inside += 1
        elif outline.contains(P): inside += 1
    rep['bg_vertices_of_%d_inside_93' % r] = inside
    assert inside == 0, (r, inside)
(out/'clearance.json').write_text(json.dumps(rep, indent=1) + '\n')
# ---------------- overview drawing
S = 2.0; X0, X1, Z0, Z1 = -2200, -1050, -700, 640
W, H = int((X1 - X0)*S/1.6), int((Z1 - Z0)*S/1.6)
k = S/1.6
TOP = 80
def px(x, z): return ((X1 - x)*k, (Z1 - z)*k + TOP)     # -X to the right, +Z up (same as Rudi's image)
im = Image.new('RGB', (W, H + 80), (24, 24, 28)); d = ImageDraw.Draw(im)
_text = d.text
def T(xy, s, **kw):
    kw.setdefault('stroke_width', 2); kw.setdefault('stroke_fill', (0, 0, 0)); _text(xy, s, **kw)
d.text = T
try: F = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 15); FB = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 18)
except Exception: F = FB = ImageFont.load_default()
col = {80: (90, 110, 140), 85: (150, 150, 150), 87: (110, 140, 95), 88: (140, 115, 90), 90: (130, 95, 130), 91: (95, 120, 120), 93: (60, 120, 210)}
for r, polys in rooms.items():
    for p in polys:
        for g in getattr(p, 'geoms', [p]):
            if g.is_empty or g.geom_type != 'Polygon': continue
            d.polygon([px(x, z) for x, z in g.exterior.coords], fill=col[r], outline=(20, 20, 20))
for r, (lx, lz) in {80: (-1600, 300), 85: (-1358, -60), 87: (-1100, 300), 88: (-1240, 560), 90: (-1420, 560), 91: (-2050, -480)}.items():
    c = U[r].representative_point() if r not in (85,) else Point(lx, lz)
    d.text(px(c.x, c.y), 'Raum %d' % r, fill=(255, 255, 255), font=FB, anchor='mm')
# unit, ducts, door, pads
u = G['plinth']; d.rectangle([px(u[1], u[3]), px(u[0], u[2])], fill=(70, 70, 70), outline=(230, 230, 230))
d.text(px((u[0]+u[1])/2, (u[2]+u[3])/2 + 26), 'Lueftungsgeraet', fill=(255, 255, 255), font=F, anchor='mm')
for du, lab in zip(G['ducts'], ('Zuluft', 'Abluft')):
    cx, cz, r = du['cx'], du['cz'], du['r']
    a, b = px(cx + r, cz + r), px(cx - r, cz - r)
    d.ellipse([a, b], fill=(160, 160, 170), outline=(255, 255, 255)); d.text(px(cx, cz - 30), lab, fill=(255, 255, 255), font=F, anchor='mm')
do = G['door_opening']
d.rectangle([px(do['x1'], do['z85'][1] + 16), px(do['x0'], do['z85'][0] + 4)], fill=(240, 200, 40))
d.text(px((do['x0'] + do['x1'])/2, 125), 'Blast Door (Modell 176)', fill=(255, 230, 80), font=F, anchor='mm')
for x in (-1391, -1306):   # Rudi's green marks
    d.line([px(x, 128), px(x, 160)], fill=(60, 230, 60), width=4)
P = G['pads']
for name, lab, c in (('guard_a', 'Wache Chr 34 (Pad 231)', (255, 90, 90)), ('guard_b', 'Wache Chr 35 (Pad 232)', (255, 90, 90)), ('sentry', 'Sentry Gun (Pad 233, Deckenschacht)', (255, 160, 0)), ('armour', 'Koerperpanzer 007 (Pad 235)', (80, 220, 255)), ('guard3_spawn', '3. Soldat 007 (Pad 236, Raum 85)', (255, 120, 200)), ('guard3_target', 'Ziel 3. Soldat (Pad 237)', (255, 120, 200))):
    x, _, z = P[name]['pos']; a, b = px(x + 7, z + 7), px(x - 7, z - 7); d.ellipse([a, b], fill=c)
    lx, _, lz = P[name]['look']
    if name in ('guard_a', 'guard_b', 'guard3_spawn'): d.line([px(x, z), px(x + lx*40, z + lz*40)], fill=c, width=3)
    d.text(px(x, z + 18), lab, fill=c, font=F, anchor='mm')
tx, tz, _ = G['teleport'][0]; d.polygon([px(tx, tz + 14), px(tx - 7, tz), px(tx + 7, tz)], fill=(255, 255, 255))
d.text(px(tx + 60, tz), 'control_wachstube', fill=(255, 255, 255), font=F, anchor='mm')
# old v6 93/94 site (west of room 91) - now empty
d.rectangle([px(-1986, -354), px(-2128, -621)], outline=(255, 90, 90), width=2)
d.text(px(-2057, -330), 'alter Bereich 93/94 (v6) - entfernt, leer', fill=(255, 120, 120), font=F, anchor='mm')
d.text((10, 6), 'control_v9: Raum 93 (Lueftungsraum) noerdlich von Raum 85 - Draufsicht, Live-Stan (Masse: Control-Einheiten)', fill=(255, 255, 255), font=FB)
d.text((10, 32), 'Abstand Raum 93 zu 80/87/88/90: %s' % ', '.join('%d: %.0f' % (r, rep['stan_clearance_93_to_%d' % r]) for r in (80, 87, 88, 90)), fill=(220, 220, 220), font=F)
d.text((10, 54), 'gruen = Rudis Markierungen; gelb = neue Blast Door; blau = neuer Raum 93; -X nach rechts, +Z nach oben (wie Rudis Bild)', fill=(220, 220, 220), font=F)
im.save(out/'control_v9_raum_uebersicht.png')
print(json.dumps(rep, indent=1))
