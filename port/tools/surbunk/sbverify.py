"""surbunk: assemble the combined stan exactly like the runtime (Surface stock - dropped, Bunker moved - dropped,
generated, edits) and check it. Exit 1 on issues."""
import json, sys, collections, math
from pathlib import Path
import sbdata as d, sbmap as m
G = json.load(open(Path(__file__).parent / 'build' / 'sbgen.json'))
issues = []
def bad(s): issues.append(s)
import sbasm
tiles = sbasm.assemble(G, bad)
# links into dropped tiles must all have been edited away
for k, t in tiles.items():
    for e, l in enumerate(t['links']):
        if l is not None and l not in tiles: bad('tile %s edge %d links dropped %s' % (k, e, l)); t['links'][e] = None
# reciprocity / geometry
oneway = {('S', i) for i in (895, 897, 900, 902)}
H = ('G', G['H']['k']); HS = {('G', k) for k in G['H']['ks']}
def orient(P): return sum(P[i][0] * P[(i + 1) % len(P)][2] - P[(i + 1) % len(P)][0] * P[i][2] for i in range(len(P)))
sign = collections.Counter((orient(t['pts']) > 0) for k, t in tiles.items() if abs(orient(t['pts'])) > 0 and (k[0] == 'G' or k == ('S', 80)))
if len(sign) != 1: bad('mixed winding %s %s' % (sign, ''))
nl = nr = ny = 0
for k, t in tiles.items():
    n = len(t['pts'])
    if not 3 <= n <= 10: bad('tile %s has %d points' % (k, n))
    if not (0 < t['room'] <= m.MAXROOM): bad('tile %s room %d' % (k, t['room']))
    for e, l in enumerate(t['links']):
        if l is None: continue
        nl += 1; p, q = t['pts'][e], t['pts'][(e + 1) % n]; u = tiles[l]; nu = len(u['pts'])
        f = [g for g in range(nu) if (u['pts'][g][0], u['pts'][g][2]) == (q[0], q[2]) and (u['pts'][(g + 1) % nu][0], u['pts'][(g + 1) % nu][2]) == (p[0], p[2])]
        f = sorted(f, key=lambda g: u['links'][g] != k)
        if not f:
            if (k in oneway and l in HS) or (k in HS and l in oneway): continue   # funnel <-> H (H's north / south edges are split at the strips)
            bad('link %s e%d -> %s: no reversed edge' % (k, e, l)); continue
        g = f[0]
        if u['links'][g] != k and not (k in oneway and l in HS): nr += 1; bad('non-reciprocal %s e%d -> %s (back %s)' % (k, e, l, u['links'][g]))
        if abs(u['pts'][g][1] - q[1]) > 3 or abs(u['pts'][(g + 1) % nu][1] - p[1]) > 3:
            if k not in oneway: ny += 1; bad('height step %s e%d -> %s: %s %s vs %s %s' % (k, e, l, p, q, u['pts'][(g + 1) % nu], u['pts'][g]))
# H's hole-boundary edges lead only to the four funnel tiles (like stock 92 / 93), the strips' never to room 14
for h in HS:
    for e, l in enumerate(tiles[h]['links']):
        if l is not None and tiles[l]['room'] == 14 and not (l in oneway): bad('H links back to room 14 (%s)' % (l,))
if sum(1 for h in HS for l in tiles[h]['links'] if l in oneway) < 6: bad('H: not every outer edge leads to a funnel tile')
# the engine's floor test: every point of a tile lies inside its header triangle (stan.c, 2 units of slack)
import itertools
def _hdr(P):
    best = (0, (0, 1, 2))
    for i, j, k in itertools.combinations(range(len(P)), 3):
        a = abs((P[j][0] - P[i][0]) * (P[k][2] - P[i][2]) - (P[j][2] - P[i][2]) * (P[k][0] - P[i][0]))
        if a > best[0]: best = (a, (i, j, k))
    return best[1]
for k, t in tiles.items():
    if k[0] != 'G': continue
    P = t['pts']; h = _hdr(P)
    for x, _, z in P:
        for i in range(3):
            a, b = P[h[i]], P[h[(i + 1) % 3]]; ex, ez = b[0] - a[0], b[2] - a[2]; L = math.hypot(ex, ez)
            if L and abs((ez * (x - a[0]) - ex * (z - a[2])) / L) > 2 and (ez * (x - a[0]) - ex * (z - a[2])) * (ez * (P[h[(i + 2) % 3]][0] - a[0]) - ex * (P[h[(i + 2) % 3]][2] - a[2])) < 0:
                bad('tile %s point (%d,%d) outside its header triangle' % (k, x, z))
# connectivity (xz graph over links): Surface outside -> H -> Bunker -> C -> Surface tunnel
adj = collections.defaultdict(set)
for k, t in tiles.items():
    for l in t['links']:
        if l: adj[k].add(l)
def reach(src):
    seen = {src}; st = [src]
    while st:
        x = st.pop()
        for y in adj[x]:
            if y not in seen: seen.add(y); st.append(y)
    return seen
r14 = next(k for k, t in tiles.items() if t['room'] == 14 and k[0] == 'S')
fromS = reach(r14); fromH = reach(H)
rooms_fromH = {tiles[k]['room'] for k in fromH}
print('reach from Surface room 14 tile: H %s; from H: %d tiles, rooms %s' % (H in fromS, len(fromH), sorted(rooms_fromH)))
if H not in fromS: bad('H not reachable from the hatch')
for need in (m.BMAP[6], m.R_CE, m.R_R1, m.R_R2, m.R_CW, 36, 15): 
    if need not in rooms_fromH: bad('room %d not reachable from H' % need)
need_bunker = set(m.BMAP.values()) - {m.BMAP[25], m.BMAP[28]}
miss = need_bunker - rooms_fromH
if miss: bad('Bunker rooms not reachable from H: %s' % sorted(miss))
rooms = collections.Counter(t['room'] for t in tiles.values())
print('tiles %d (S %d, B %d, G %d), links %d, rooms with tiles %d, max room %d' % (len(tiles), sum(k[0] == 'S' for k in tiles), sum(k[0] == 'B' for k in tiles), sum(k[0] == 'G' for k in tiles), nl, len(rooms), max(rooms)))
for p in G['portals']:
    P = p['pts']; import numpy as np
    A = np.array(P); n = np.cross(A[1] - A[0], A[2] - A[0]); dev = max(abs(np.dot(A[i] - A[0], n / np.linalg.norm(n))) for i in range(4))
    if dev > 0.5: bad('portal %d-%d not planar (%.2f)' % (p['a'], p['b'], dev))
print('ISSUES', len(issues)); [print(' ', s) for s in issues[:40]]
sys.exit(1 if issues else 0)
