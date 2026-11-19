"""Orthographic views of ONLY the stock machine block (the replaced triangles)."""
import raster as R, oldblock as O
from PIL import ImageDraw
OUT = '/workspace/ge/control/generator19'
r, sel = O.find(); S = set(sel)
T = [t for t in R.stock_tris(r) if (('pri' if t[4] in r['lists']['pri']['tris'] else 'sec'), None)]
allt = R.stock_tris(r)
idx = {}
k = 0
for l in ('pri', 'sec'):
    for i, _ in enumerate(r['lists'][l]['tris']): idx[k] = (l, i); k += 1
old = [t for j, t in enumerate(allt) if idx[j] in S]
C = (-1290, 120, -1333)
for n, eye, up in (('south', (-1290, 120, -2500), (0, 1, 0)), ('west', (-2500, 120, -1333), (0, 1, 0)), ('top', (-1290, 2000, -1333), (0, 0, 1)), ('east', (0, 120, -1333), (0, 1, 0))):
    cam = R.Cam(eye, C, W=1000, H=560 if n != 'top' else 500, ortho=1.55, up=up)
    im = R.render(cam, old, cull=False)
    ImageDraw.Draw(im).text((6, 6), 'stock block only (%d tris), ortho from %s, 1.55 px/unit' % (len(old), n), fill=(255, 255, 0))
    im.save('%s/survey_oldblock_%s.png' % (OUT, n))
