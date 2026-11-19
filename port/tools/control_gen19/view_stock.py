import sys
import bgroom as B, raster as R
from PIL import Image, ImageDraw
OUT = '/workspace/ge/control/generator19'
r = B.decode(19); T = R.stock_tris(r)
C = (-1290, 90, -1335)
views = dict(
  a_from_east=((-760, 120, -1335), C), b_from_ne=((-860, 230, -930), C), c_from_south=((-1290, 140, -1720), C),
  d_from_nw=((-1720, 200, -960), C), e_from_north=((-1290, 120, -950), C), f_from_sw=((-1740, 160, -1700), C))
for n, (e, a) in views.items():
    im = R.render(R.Cam(e, a, fovy=62), T); ImageDraw.Draw(im).text((6, 6), 'stock room 19 ' + n + ' eye %s' % (e,), fill=(255, 255, 0))
    im.save('%s/survey_r19_%s.png' % (OUT, n))
print('ok')
