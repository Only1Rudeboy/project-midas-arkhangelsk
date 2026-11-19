"""Final preview set (Entwurf offline, NICHT im Spiel): 4 layer plans, overview, 6 views."""
import json, sys
from pathlib import Path
from PIL import Image, ImageDraw
import preview as P
D = P.D
OUT = P.OUTD
for f in OUT.glob('view_t_*.png'): f.unlink()   # bring-up test views
def overview():
    plans = [P.plan(l, t) for l, t in P.LAYERS]
    ims = [Image.open(p) for p in plans]
    w = max(i.width for i in ims)//2; h = max(i.height for i in ims)//2
    sec_h = 430
    img = Image.new('RGB', (2*w, 2*h + sec_h + 40), (12, 12, 16)); d = ImageDraw.Draw(img)
    for n, im in enumerate(ims):
        img.paste(im.resize((w, h)), ((n % 2)*w, (n//2)*h))
    # section X-Y: every room as floor..ceiling over its X extent
    x0, x1, y0, y1 = -2400, 2150, -1500, 420
    sx = (2*w - 40)/(x1 - x0); sy = (sec_h - 50)/(y1 - y0); top = 2*h + 30
    X = lambda x: 20 + (x - x0)*sx; Y = lambda y: top + (y1 - y)*sy
    d.text((20, 2*h + 6), 'Schnitt West-Ost (X gegen Höhe): grau = Bunker 2, farbig = neu, weiß = Treppen. Neu nie höher als die Stock-Decke.', fill=(230, 230, 230), font=P.font(13))
    S = json.load(open(Path(P.__file__).with_name('survey_sevb.json')))
    for rn, r in S['rooms'].items():
        if int(rn) == 68 or not r.get('aabb'): continue
        a = r['aabb']; d.rectangle((X(a[0][0]), Y(a[1][1]), X(a[1][0]), Y(a[0][1])), outline=(110, 110, 115), fill=(55, 55, 60))
    for k, r in D['rooms'].items():
        xs = [q[0] for q in r['rects']] + [q[1] for q in r['rects']]
        yb = r['y'] if r['kind'] != 'ustair' else D['stairs'][k]['ybot']
        yt = (r['y'] + r['h']) if r['kind'] != 'ustair' else D['stairs'][k]['ytop'] + 158
        c = P.COL[r['layer']] if r['kind'] != 'ustair' else (240, 240, 240)
        d.rectangle((X(min(xs)), Y(yt), X(max(xs)), Y(yb)), outline=c)
    for yy, t in ((93, 'E0 93/81'), (-420, 'E-1 -420'), (-840, 'E-2 -840'), (-1260, 'E-3 -1260')):
        d.line((20, Y(yy), 2*w - 20, Y(yy)), fill=(70, 70, 90)); d.text((2*w - 120, Y(yy) - 14), t, fill=(200, 200, 200), font=P.font(12))
    P.stamp(img, 'Übersicht: 4 Ebenen + Schnitt')
    p = OUT/'overview.png'; img.save(p); return p
VIEWS = [
    ('wc_K2', (-1175, -310, 415), (-760, -360, 890), ['K2'], 'K2 Waschraum & WC (E-1)'),
    ('lueftung_L1', (320, -300, 1320), (1250, -390, 2060), ['L1'], 'L1 Lüftungszentrale mit Axiallüftern (E-1)'),
    ('lueftungshalle_O2', (1440, -330, 630), (1760, -40, 1260), ['O2'], 'O2 Lüftungshalle Ost, Blick von unten zur Galerie (E-1 -> E0)'),
    ('labyrinth_G8', (-1775, -730, -130), (-1775, -770, 700), ['G8'], 'G8 Wartungslabyrinth (E-2)'),
    ('kraftwerk_G1', (-230, -600, -130), (700, -760, 820), ['G1'], 'G1 Kraftwerkshalle (E-2)'),
    ('zellen_Z1', (-1125, -1150, 165), (-1125, -1210, 940), ['Z1'], 'Z1 Zellentrakt (E-3)'),
]
if __name__ == '__main__':
    print(overview())
    for name, eye, at, keys, title in VIEWS:
        if len(sys.argv) > 1 and name not in sys.argv[1:]: continue
        print(P.persp(name, eye, at, keys, title=title))
