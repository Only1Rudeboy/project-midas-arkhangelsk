"""surbunk P0 checks/report on the stock data + the map (offline, read-only). Exit 1 on any hard issue."""
import sys, collections
import sbdata as d, sbmap as m
TS = [0x20,0x20,0x20,0x20,0x28,0x30,0x38,0x40,0x48,0x50,0x58]
issues = []; rep = []
def P(*a): rep.append(' '.join(str(x) for x in a))
def tile_index(lv):
    T = d.stan(lv); return T, {t['off']: k for k, t in enumerate(T)}
def links(lv):
    """resolve every link -> (tile, edge) -> neighbour index; verify reciprocal reversed edge"""
    T, off = tile_index(lv); L = {}; bad = 0
    for k, t in enumerate(T):
        n = len(t['pts'])
        for e, l in enumerate(t['links']):
            if not l: continue
            j = off.get(l * 8 - 0x80)
            if j is None: bad += 1; continue
            a, b = t['pts'][e], t['pts'][(e + 1) % n]; u = T[j]; nu = len(u['pts'])
            ok = any(u['pts'][q][0::2] == b[0::2] and u['pts'][(q + 1) % nu][0::2] == a[0::2] for q in range(nu))
            if not ok: bad += 1
            L[(k, e)] = j
    return T, L, bad
# 1. source stan integrity
for lv in 'SB':
    T, L, bad = links(lv)
    P('stan', lv, 'tiles', len(T), 'links', len(L), 'unresolved/non-reciprocal', bad)
    if bad: issues.append('stan %s: %d bad links' % (lv, bad))
# 2. rooms/limits
nS = len([r for r in m.S_ROOMS if r not in m.S_DROP]); nB = len(m.B_KEEP)
P('rooms: Surface kept', nS, 'Bunker kept', nB, '-> ids', min(m.BMAP.values()), '..', max(m.BMAP.values()), 'generated from', m.G_BASE, 'limit', m.ROOM_LIMIT)
# 3. bbox overlap of transformed Bunker rooms vs kept Surface rooms (vertex level)
def wbox(lv, r, f=None):
    o = d.rooms(lv)[r]; pts = [(v[0] + o[0], v[1] + o[1], v[2] + o[2]) for v in d.vtx(lv, r)]
    if f: pts = [f(p) for p in pts]
    return [min(p[i] for p in pts) for i in range(3)], [max(p[i] for p in pts) for i in range(3)], pts
SB = {r: wbox('S', r) for r in m.S_ROOMS if r not in m.S_DROP}
for r in m.B_KEEP:
    lo, hi, pts = wbox('B', r, m.T)
    for s, (slo, shi, spts) in SB.items():
        if all(lo[i] < shi[i] and slo[i] < hi[i] for i in range(3)):
            inside = sum(all(slo[i] + 1 < p[i] < shi[i] - 1 for i in range(3)) for p in pts)
            P('  bbox overlap B%d(->%d) with S%d: %d Bunker vertices inside the Surface box' % (r, m.BMAP[r], s, inside))
            if inside: issues.append('overlap B%d S%d' % (r, s))
    if hi[1] > m.S33_BOTTOM: P('  B%d top %.0f above Surface 33 bottom %.0f' % (r, hi[1], m.S33_BOTTOM))
lo = [min(wbox('B', r, m.T)[0][i] for r in m.B_KEEP) for i in range(3)]; hi = [max(wbox('B', r, m.T)[1][i] for r in m.B_KEEP) for i in range(3)]
P('Bunker kept extent (S auth): x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f' % (lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]))
# 4. local s16 range after T (vertex rewrite relative to the rounded new origin)
worst = 0
for r in m.B_KEEP:
    o = d.rooms('B')[r]; no = m.Ti(o)
    for v in d.vtx('B', r):
        q = m.Ti((v[0] + o[0], v[1] + o[1], v[2] + o[2])); worst = max(worst, *(abs(q[i] - no[i]) for i in range(3)))
P('max |local| after T', worst, '(s16 ok)' if worst < 32000 else 'OVERFLOW')
if worst >= 32000: issues.append('s16 overflow')
# 5. seam inventory: stan edges into dropped rooms, portals touching dropped rooms
for lv, drop in (('S', m.S_DROP), ('B', m.B_DROP)):
    T, L, _ = links(lv); cnt = collections.Counter()
    for (k, e), j in L.items():
        a, b = T[k]['room'], T[j]['room']
        if a not in drop and b in drop: cnt[(a, b)] += 1
    P('seam stan edges', lv, dict(cnt))
    for p in d.portals(lv):
        if (p['a'] in drop) != (p['b'] in drop): P('  seam portal', lv, p['i'], p['a'], '-', p['b'], [tuple(round(c) for c in q) for q in p['pts']])
# 6. shaft column: Surface grate hole inside the moved Bunker shaft (room 28 inner walls x -861..-636 z 1137..1363)
a, b = m.T((-861, 0, 1137)), m.T((-636, 0, 1363))
bx = sorted((a[0], b[0])); bz = sorted((a[2], b[2]))
hole = ((3052, 3149), (-2535, -2410))
ok = bx[0] < hole[0][0] and hole[0][1] < bx[1] and bz[0] < hole[1][0] and hole[1][1] < bz[1]
P('Bunker shaft inner (S auth) x %.0f..%.0f z %.0f..%.0f; grate hole x 3052..3149 z -2535..-2410 inside: %s' % (bx[0], bx[1], bz[0], bz[1], ok))
if not ok: issues.append('grate column outside the Bunker shaft')
fl = m.T((0, 93, 0))[1]
P('fall: hatch 124 -> Bunker landing floor %.0f = %.0f auth = %.0f live' % (fl, 124 - fl, (124 - fl) / m.LS_S))
# 7. connector C endpoints: Bunker portal 4 (B1-B6) and Surface 36 inner end
p4 = [m.T(q) for q in d.portals('B')[4]['pts']]
P('C start (Bunker portal 4 moved):', [tuple(round(c) for c in q) for q in p4])
s36 = wbox('S', 36); P('C end (Surface 36 inner end): z %.0f, x %.0f..%.0f, y %.0f..%.0f' % (s36[0][2], s36[0][0], s36[1][0], s36[0][1], s36[1][1]))
cx = sum(q[0] for q in p4) / 4; cy = min(q[1] for q in p4); cz = sum(q[2] for q in p4) / 4
dx, dy = cx - 0, -192 - cy
P('C span: dx %.0f auth (%.0f live), rise %.0f auth (%.0f live), slope %.1f deg if straight' % (dx, dx / m.LS_S, dy, dy / m.LS_S, __import__('math').degrees(__import__('math').atan2(dy, dx))))
# 8. pads in dropped rooms (by stan tile below the pad)
def roomof(lv, p):
    best = None
    for t in d.stan(lv):
        pts = t['pts']; n = len(pts); inside = True
        for e in range(n):
            ax, az = pts[e][0], pts[e][2]; bx_, bz_ = pts[(e + 1) % n][0], pts[(e + 1) % n][2]
            if (bx_ - ax) * (p[2] - az) - (bz_ - az) * (p[0] - ax) > 0.5: inside = False; break
        if not inside:
            inside = True
            for e in range(n):
                ax, az = pts[e][0], pts[e][2]; bx_, bz_ = pts[(e + 1) % n][0], pts[(e + 1) % n][2]
                if (bx_ - ax) * (p[2] - az) - (bz_ - az) * (p[0] - ax) < -0.5: inside = False; break
        if inside:
            y = sum(q[1] for q in pts) / n
            if y <= p[1] + 5 and (best is None or y > best[0]): best = (y, t['room'])
    return best[1] if best else None
for lv, drop in (('S', m.S_DROP), ('B', m.B_DROP)):
    for kind, pl in (('pad', d.pads(lv)), ('pad3d', d.bpads(lv))):
        hit = [(i, roomof(lv, q['pos'])) for i, q in enumerate(pl)]
        nr = sum(1 for _, r in hit if r is None); dd = [(i, r) for i, r in hit if r in drop]
        P('%s %s: %d, no floor below %d, in dropped rooms %d: %s' % (lv, kind, len(pl), nr, len(dd), dd))
P('counts: pads %d pad3d %d portals S%d B%d' % (len(d.pads('S')) + len(d.pads('B')), len(d.bpads('S')) + len(d.bpads('B')), len(d.portals('S')), len(d.portals('B'))))
print('\n'.join(rep)); print('ISSUES', len(issues), issues)
sys.exit(1 if issues else 0)
