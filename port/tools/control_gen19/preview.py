"""Offline self-check renders (no game): stock room 19 without the old block
+ the new generator (posed at time t). Internal check images only."""
import sys, math
import numpy as np
from PIL import ImageDraw
import raster as R, oldblock as O, bgroom as B
import mesh as M

def room_without_old():
    r, sel = O.find(); S = set(sel); out = []; k = 0
    for l in ('pri', 'sec'):
        for i, t in enumerate(r['lists'][l]['tris']):
            if (l, i) in S: continue
            c0 = [(w0, w1) for w0, w1 in t['st'] if w0 >> 24 == 0xc0]
            mir = bool(c0[-1][0] & (1 << 20)) if c0 else False
            out.append((t['tex'], mir, [(p[0], p[1], p[2], p[3]/32, p[4]/32, p[5], p[6], p[7]) for p in t['v']]))
    return out

def rot(v, axis, ang, piv):
    a = np.array(axis, float); a /= np.linalg.norm(a); p = np.array(v, float) - piv
    c, s = math.cos(ang), math.sin(ang)
    return piv + p*c + np.cross(a, p)*s + a*np.dot(a, p)*(1 - c)

def posed(m, info, t):
    import motion
    out = []
    for part, tex, vs, want, em in m.tris:
        mv = info.moving.get(part)
        pts = []
        for v in vs:
            p = np.array(v[:3], float); col = v[5:8]
            if mv:
                p, col = motion.apply(mv, info, part, p, col, t)
            pts.append((p[0], p[1], p[2], v[3], v[4], *col))
        out.append((tex, False, pts))
    return out

if __name__ == '__main__':
    import gen19geom as G
    OUT = sys.argv[1] if len(sys.argv) > 1 else '/workspace/ge/control/generator19'
    m, info = G.build(); M.bake(m)
    room = room_without_old(); new = posed(m, info, 0.37)
    C = (-1290, 80, -1335)
    views = dict(p1_from_sw=((-1650, 120, -1650), C), p2_from_se=((-880, 110, -1640), C), p3_from_ne=((-860, 200, -1000), C),
                 p4_from_nw=((-1700, 170, -1000), C), p5_east_close=((-900, 100, -1337), (-1010, 100, -1337)),
                 p6_coupling_n=((-1212, 32, -1150), (-1206, 42, -1336)), p7_intake=((-1600, 70, -1260), (-1520, 40, -1333)))
    for n, (e, a) in views.items():
        im = R.render(R.Cam(e, a, fovy=60), room + new)
        ImageDraw.Draw(im).text((6, 6), 'gen19 preview %s (offline, not in-game)' % n, fill=(255, 255, 0))
        im.save('%s/preview_%s.png' % (OUT, n))
    print('ok')

def ortho_views(OUT):
    import gen19geom as G
    m, info = G.build(); M.bake(m); new = posed(m, info, 0.37); C = np.array((-1286, 100, -1333))
    for n, d, up, sc in (('o_top', (0, 1, 0), (0, 0, -1), 1.45), ('o_south', (0, 0, -1), (0, 1, 0), 1.45),
                         ('o_north', (0, 0, 1), (0, 1, 0), 1.45), ('o_east', (1, 0, 0), (0, 1, 0), 2.2), ('o_west', (-1, 0, 0), (0, 1, 0), 2.2)):
        e = C + np.array(d, float)*900
        im = R.render(R.Cam(e, C, W=900, H=650, ortho=sc, up=up), new)
        ImageDraw.Draw(im).text((6, 6), 'gen19 new block only, ortho %s (offline)' % n, fill=(255, 255, 0))
        im.save('%s/check_%s.png' % (OUT, n))
