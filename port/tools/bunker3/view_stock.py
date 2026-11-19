"""Perspective views of stock Bunker 2 rooms (survey; offline rasteriser)."""
import sys, numpy as np
import bgroom as B, raster as R
from PIL import Image
def rooms_tris(rooms):
    out = []
    for r in rooms: out += R.stock_tris(B.decode(r))
    return out
VIEWS = {
 'corr17': ([17, 18, 13, 16, 19, 43, 44], (-542, 160, 1060), (-542, 150, 1500)),
 'room6': ([6, 5, 1, 7, 8], (-250, 200, -150), (400, 80, 500)),
 'room47': ([47, 54, 55, 58], (120, 200, 2360), (500, 60, 2500)),
 'room38': ([38, 39, 40], (-1940, 120, 2600), (-2050, -150, 2700)),
 'room11': ([11, 12], (-835, 200, 150), (-835, 100, 600)),
 'room40': ([40, 39, 41], (-1700, 120, 2380), (-1850, 40, 2500)),
 'room61': ([61, 60, 67], (-1760, 190, 900), (-2000, 100, 1250)),
 'room27': ([27, 26, 29, 28], (-860, 200, 2000), (-500, 60, 2400)),
}
if __name__ == '__main__':
    names = sys.argv[1:] or list(VIEWS)
    for n in names:
        rr, eye, at = VIEWS[n]
        img = R.render(R.Cam(eye, at, 640, 440, 70), rooms_tris(rr))
        img.save('/tmp/b3/stock_%s.png' % n); print(n)
