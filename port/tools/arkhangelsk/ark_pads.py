import re, sys, json
from pathlib import Path
import ark_measure as M
SET = M.SET
def pads(f, name='PadRecord padlist'):
    blk = (SET / f).read_text().split(name + '[] = {', 1)[1].split('\n};', 1)[0]
    return [(float(a), float(b), float(c), n) for a, b, c, n in re.findall(r'\{ \{(-?[\d.e+-]+)f?, (-?[\d.e+-]+)f?, (-?[\d.e+-]+)f?\}, \{[^}]*\}, \{[^}]*\}, "([^"]*)"', blk)]
def tile_at(k, x, z, y):
    """stan tile (room, floor y) under auth point: point-in-polygon in xz, best tile with y <= y+50"""
    best = None
    for t in M.sbrom.stan_tiles(M.LV[k][1]):
        P = t['pts']; ins = False; j = len(P) - 1
        for i in range(len(P)):
            xi, zi = P[i][0], P[i][2]; xj, zj = P[j][0], P[j][2]
            if (zi > z) != (zj > z) and x < (xj - xi) * (z - zi) / (zj - zi + 1e-9) + xi: ins = not ins
            j = i
        if ins:
            fy = sum(p[1] for p in P) / len(P)
            if fy <= y + 60 and (best is None or fy > best[1]): best = (t['room'], fy)
    return best
if __name__ == '__main__':
    k, f = sys.argv[1], sys.argv[2]
    P = pads(f)
    for i in map(int, sys.argv[3:]):
        x, y, z, n = P[i]; sc = M.LV[k][3]
        print(k, 'pad', i, n, 'auth', (x, y, z), 'live', tuple(round(c / sc) for c in (x, y, z)), 'tile', tile_at(k, x, z, y))
