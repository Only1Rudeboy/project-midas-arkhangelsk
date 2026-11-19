"""Bunker 3 room geometry: stock Bunker 2 construction (plinth, cove light,
150x158 sections, 120x138 doors, 295 frames), dog-leg stairs, galleries,
maze tunnels and the fixture library. All output goes into a kit.Mesh plus
occluder boxes (shadows), stan blocks (fixture footprints) and light points."""
import math, random
import numpy as np
import kit as K
import layout as LY

PL_IN, PL_H1, PL_H2 = 15, 11, 23        # stock plinth: face 15 in, 11 high, slope to the wall at 23
CV_IN, CV_H = 11, 12                    # stock cove light strip: 11 in, 12 high
DOOR_H, FRAME_W, FRAME_D = 138, 12, 6
WALLQ, FLOORQ, CEILQ, BOXQ = 150, 160, 300, 400   # light-bake subdivision (stock walls are coarse)
M = K.mat
PAINT_LO, PAINT_HI = 1474, 1469   # the moving wall's own textures (PROP_ARCHSECDOOR1): green dado, grey plaster
def st(tex):
    M_ = K.materials()
    if tex in (PAINT_LO, PAINT_HI) and tex not in M_: return K.mat_like(tex, 315)   # opaque wall state, texture swapped
    return M_[tex] if tex in M_ else M_[('sec', tex)]
def sec(tex): return K.materials()[('sec', tex)]

# ------------------------------------------------------------------ rect union outline
def grid(rects):
    xs = sorted({v for r in rects for v in (r[0], r[1])}); zs = sorted({v for r in rects for v in (r[2], r[3])})
    ins = np.zeros((len(xs)-1, len(zs)-1), bool)
    for i in range(len(xs)-1):
        for j in range(len(zs)-1):
            cx, cz = (xs[i]+xs[i+1])/2, (zs[j]+zs[j+1])/2
            ins[i, j] = any(r[0] < cx < r[1] and r[2] < cz < r[3] for r in rects)
    return xs, zs, ins
def inside(rects, x, z, eps=0.0):
    return any(r[0]-eps < x < r[1]+eps and r[2]-eps < z < r[3]+eps for r in rects)
def area(rects):
    xs, zs, ins = grid(rects)
    return sum((xs[i+1]-xs[i])*(zs[j+1]-zs[j]) for i in range(len(xs)-1) for j in range(len(zs)-1) if ins[i, j])
def floor_cells(rects):
    """Disjoint rectangles covering the union (row-merged grid cells)."""
    xs, zs, ins = grid(rects); out = []
    for j in range(len(zs)-1):
        i = 0
        while i < len(xs)-1:
            if not ins[i, j]: i += 1; continue
            k = i
            while k+1 < len(xs)-1 and ins[k+1, j]: k += 1
            out.append((xs[i], xs[k+1], zs[j], zs[j+1])); i = k+1
    return out
def cells_minus(rects, holes):
    """Disjoint rectangles covering the union of rects minus the hole rects."""
    if not holes: return floor_cells(rects)
    xs = sorted({v for r in list(rects)+list(holes) for v in (r[0], r[1])}); zs = sorted({v for r in list(rects)+list(holes) for v in (r[2], r[3])})
    out = []
    for j in range(len(zs)-1):
        cz = (zs[j]+zs[j+1])/2; i = 0
        ok = [inside(rects, (xs[k]+xs[k+1])/2, cz) and not inside(holes, (xs[k]+xs[k+1])/2, cz) for k in range(len(xs)-1)]
        while i < len(ok):
            if not ok[i]: i += 1; continue
            k = i
            while k+1 < len(ok) and ok[k+1]: k += 1
            out.append((xs[i], xs[k+1], zs[j], zs[j+1])); i = k+1
    return out
def outline(rects):
    """Boundary segments: dict(axis, c, a0, a1, n) with axis 'x' (plane x=c, spans z a0..a1) or 'z';
    n = inward normal sign along the plane axis (+1: room is on the + side)."""
    xs, zs, ins = grid(rects); nx, nz = ins.shape
    I = lambda i, j: 0 <= i < nx and 0 <= j < nz and ins[i, j]
    segs = []
    for i in range(nx+1):
        for j in range(nz):
            a, b = I(i-1, j), I(i, j)
            if a != b: segs.append(['x', xs[i], zs[j], zs[j+1], 1 if b else -1])
    for j in range(nz+1):
        for i in range(nx):
            a, b = I(i, j-1), I(i, j)
            if a != b: segs.append(['z', zs[j], xs[i], xs[i+1], 1 if b else -1])
    segs.sort(key=lambda s: (s[0], s[1], s[4], s[2]))
    out = []
    for s in segs:
        if out and out[-1][0] == s[0] and out[-1][1] == s[1] and out[-1][4] == s[4] and abs(out[-1][3]-s[2]) < 1e-6:
            out[-1][3] = s[3]
        else: out.append(list(s))
    return [dict(axis=a, c=c, a0=a0, a1=a1, n=n) for a, c, a0, a1, n in out]
def P3(axis, c, a, y):
    return np.array([c, y, a], float) if axis == 'x' else np.array([a, y, c], float)
def nvec(axis, n): return np.array([n, 0, 0], float) if axis == 'x' else np.array([0, 0, n], float)
def avec(axis): return np.array([0, 0, 1], float) if axis == 'x' else np.array([1, 0, 0], float)

def corner_inset(seg, end, segs, insetf):
    """Offset along the segment direction at one end (a0 or a1) for a strip inset d: the neighbouring
    perpendicular wall at that corner pushes the strip end by its own inset (mitre)."""
    a = seg['a0'] if end == 0 else seg['a1']
    for o in segs:
        if o['axis'] == seg['axis']: continue
        if abs(o['c'] - a) > 1e-6: continue
        if not (o['a0']-1e-6 <= seg['c'] <= o['a1']+1e-6): continue
        d = insetf(o, seg['c'])
        if d == 0: return 0.0
        # o's inward normal points along our segment direction: +1 means the room is on the + side of a
        return o['n']*d
    return 0.0

# ------------------------------------------------------------------ room shell
CHAIR_D = 58  # BG: stool centre to table centre; leaves 20 BG (37 cm) between stool front and table edge
BENCH_D = 54  # BG: mess bench centre to table centre; 19 BG (35 cm) leg room in front of the bench
SEAT_H = 24   # BG: seat top of stools / benches = 24 / 0.53931 = 44.5 world = 44.5 cm (GE: 100 world = 1 m)
# v28.3 (Main): the W1 locker the guard opens (Animation Bot 61 LOCKER_OPEN / 62 LOCKER_RUMMAGE): an open bay behind a hinged door
LOCKER_BAYS = {('W1', 'x', 807.0)}   # (room, plane, first z of the locker) - the W1_locker anchor's locker (stock box 857 -> door + niche)
# v28.3 (designer c2b0a5b locker_wall + LD): the door sits in the W1 east wall plane, hinge 1.5 BG north of the stock locker's
# south edge (the 34 leaf then clears box 296 at 95 deg); niche behind the wall (nothing there until O1)
LB_HINGE = (-1510.0, 808.5)  # x = W1 wall plane (room rect x1), z = 807 + 1.5
LB_W = 34.0                  # door leaf = stock locker door_w
LB_OPEN = (808.0, 842.0)     # leaf / wall hole / niche z: geo.h vertices are whole BG, so the leaf is z 808..842 and the hinge pin
                             # (rotor axis, a float) sits 0.5 inside its south edge
LB_H = 125.0                 # BG, the stock locker height (y 93..218)
LB_DOOR_T = 2.0              # door slab (gen_b3idle door_hits thick 37 raw = 2.0 BG), behind the wall plane: closed it is flush
LB_DEPTH = 30.0              # niche depth behind the wall plane (55.6 cm; LD minimum 14 cm = 7.55 BG)
LB_HINGE_SOUTH = True        # hinge on the south (-z) edge = the guard's right
LB_GRIP = (838.0, 841.0, 59.0, 65.0, 1.0)   # recessed pull grip in the door face (z, y over the floor, depth): a proud bar (gen_b3idle
                             # 80 raw = 4.31 BG, or even 1 BG) would hit box 296's north face before 95 deg
LB_SHELF_IN = 9.5            # shelf fronts 9.5 BG behind the wall plane
LB_SHELVES = (55.0, 69.0, 84.0)
LB_HAT = 105.0               # hat shelf
WALL_NICHES = {'W1': [('x', -1510.0, LB_OPEN[0], LB_OPEN[1], 0.0, LB_H)]}   # wall holes (axis, c, lo, hi, y over floor)
class Shell:
    def __init__(self, room, doors, mesh, occ, lights, stanblk, ex=None):
        self.r = room; self.doors = doors; self.m = mesh; self.occ = occ; self.L = lights; self.blk = stanblk
        self.ex = ex or {}
    def build(self):
        r = self.r; y0 = r['y']; h = r['h']; rects = r['rects']
        segs = outline(rects); self.segs = segs
        wall = st(r['wall']); flo = st(r['floor']); cei = st(r['ceil'])
        # open spans and door holes per segment
        for s in segs:
            s['open'] = []; s['holes'] = []
            for d in self.doors:
                if d['axis'] != s['axis'] or abs(d['c'] - s['c']) > 1e-6: continue
                if d['hi'] <= s['a0'] + 1e-6 or d['lo'] >= s['a1'] - 1e-6: continue
                assert s['a0']-1e-6 <= d['lo'] and d['hi'] <= s['a1']+1e-6, ('door outside wall', r['key'], d)
                dy = d['yfloor'][r['key']]
                if d['kind'] == 'open': s['open'].append((d['lo'], d['hi'], d['other_h'][r['key']]))
                else: s['holes'].append((d['lo'], d['hi'], dy, dy+d.get('h', DOOR_H), d))
            for ax_, c_, lo_, hi_, yl_, yh_ in WALL_NICHES.get(r['key'], []):   # v28.3: locker niche opening
                if ax_ == s['axis'] and abs(c_ - s['c']) < 1e-6 and s['a0'] - 1e-6 <= lo_ and hi_ <= s['a1'] + 1e-6:
                    s['holes'].append((lo_, hi_, r['y'] + yl_, r['y'] + yh_, None))
        def insetf(o, a, d=PL_IN):
            if not r['plinth']: return 0
            for lo, hi, _ in o['open']:
                if lo-1e-6 <= a <= hi+1e-6: return 0
            return d
        # floor + ceiling (minus grating holes; crawl ramps get sloped surfaces)
        fh = [q['rect'] for q in r.get('floor_holes', [])] + list(r.get('floor_cut', []))
        ch = [q['rect'] for q in r.get('ceil_holes', [])] + list(r.get('ceil_cut', []))
        K_ = K.DENS.get(r['floor'], 1.38); Kc = K.DENS.get(r['ceil'], 1.1)
        if r['kind'] == 'ramp':
            self.ramp_surfaces(flo, cei, K_, Kc)
        else:
            for x0, x1, z0, z1 in cells_minus(rects, fh):
                self.m.grid_quad((x0, y0, z0), (1, 0, 0), (0, 0, 1), x1-x0, z1-z0, flo, np.array([0, 1., 0]),
                                 lambda p: (p[0]*K_, p[2]*K_), maxq=FLOORQ)
            if r['ceil']:
                for x0, x1, z0, z1 in cells_minus(rects, ch):
                    self.m.grid_quad((x0, y0+h, z0), (1, 0, 0), (0, 0, 1), x1-x0, z1-z0, cei, np.array([0, -1., 0]),
                                     lambda p: (p[0]*Kc, p[2]*Kc), maxq=CEILQ)
        # slab reveals of the floor holes (shaft side: from the room ceiling below up to the shaft floor)
        for q in r.get('floor_holes', []):
            x0, x1, z0, z1 = q['rect']; yb = q['yc']
            for ax, c, a0, a1, nn in (('x', x0, z0, z1, 1), ('x', x1, z0, z1, -1), ('z', z0, x0, x1, 1), ('z', z1, x0, x1, -1)):
                self.m.grid_quad(P3(ax, c, a0, yb), avec(ax), (0, 1, 0), a1-a0, y0-yb, wall, nvec(ax, nn),
                                 lambda p, ax=ax: (np.dot(p, avec(ax))*0.9, -p[1]*0.9), maxq=100)
        for s in segs:
            self.wall_segment(s, segs, insetf, wall)
        for d in self.doors:
            if d['kind'] == 'door': self.door_frame(d)
    def ramp_surfaces(self, flo, cei, K_, Kc):
        R = self.r['ramp']; ax = R['axis']
        def P(a, w, y): return np.array([a, y, w], float) if ax == 'x' else np.array([w, y, a], float)
        for yo, tex, kk, up in ((0.0, flo, K_, 1.0), (LY.SHH, cei, Kc, -1.0)):
            p0, p1, p2, p3 = P(R['a0'], R['lo'], R['y0']+yo), P(R['a1'], R['lo'], R['y1']+yo), P(R['a1'], R['hi'], R['y1']+yo), P(R['a0'], R['hi'], R['y0']+yo)
            n = np.cross(p1-p0, p3-p0); n = n/np.linalg.norm(n); n = n*np.sign(n[1])*up
            self.m.quad(p0, p1, p2, p3, tex, n, lambda p, kk=kk: (p[0]*kk, p[2]*kk))
    def pieces(self, s):
        """Split a segment into ('wall'|'open', a0, a1, other_h) pieces."""
        cuts = sorted(s['open']); out = []; a = s['a0']
        for lo, hi, oh in cuts:
            if lo > a+1e-6: out.append(('wall', a, lo, None))
            out.append(('open', max(lo, s['a0']), min(hi, s['a1']), oh)); a = hi
        if a < s['a1']-1e-6: out.append(('wall', a, s['a1'], None))
        return out
    def wall_segment(self, s, segs, insetf, wall):
        r = self.r; y0 = r['y']; h = r['h']; ax = s['axis']; n = nvec(ax, s['n']); av = avec(ax)
        dens = K.DENS.get(r['wall'], 0.89)
        uv = lambda p: (np.dot(p, av)*dens, -p[1]*dens)
        painted = any(pa == ax and abs(pc - s['c']) < 1e-6 for pa, pc in r.get('paint', []))
        if painted:
            # the host wall of a hidden wall: painted like the moving wall (green dado up to the panel's
            # mid line, grey plaster above), on the whole wall so the panel reads as part of it
            ymid = y0 + DOOR_H/2; lo_t, hi_t = st(PAINT_LO), st(PAINT_HI)
            def gq(p0, w_, hh, _t=None):
                yb_, yt_ = p0[1], p0[1] + hh
                if yb_ < ymid - 0.5:
                    t_ = min(yt_, ymid)
                    self.m.grid_quad(P3(ax, s['c'], np.dot(p0, av), yb_), av, (0, 1, 0), w_, t_ - yb_, lo_t, n, lambda p: (np.dot(p, av)*0.89, -(p[1]-y0)*0.89/2.16), maxq=WALLQ)
                if yt_ > ymid + 0.5:
                    b_ = max(yb_, ymid)
                    self.m.grid_quad(P3(ax, s['c'], np.dot(p0, av), b_), av, (0, 1, 0), w_, yt_ - b_, hi_t, n, lambda p: (np.dot(p, av)*0.89, -(p[1]-ymid)*0.89/2.16), maxq=WALLQ)
        for kind, a0, a1, oh in self.pieces(s):
            if kind == 'open':
                if oh is not None and oh < h - 1:       # header above a lower passage
                    self.m.grid_quad(P3(ax, s['c'], a0, y0+oh), av, (0, 1, 0), a1-a0, h-oh, wall, n, uv)
                continue
            # wall face with holes
            holes = [hh for hh in s['holes'] if hh[0] < a1 and hh[1] > a0]
            ybot = y0 + (PL_H2 if r['plinth'] else 0)
            xs = sorted({a0, a1} | {v for hh in holes for v in (hh[0], hh[1])})
            for u0, u1 in zip(xs, xs[1:]):
                hole = [hh for hh in holes if hh[0] <= u0+1e-6 and hh[1] >= u1-1e-6]
                face = (lambda p0, w_, hh: gq(p0, w_, hh)) if painted else \
                       (lambda p0, w_, hh: self.m.grid_quad(p0, av, (0, 1, 0), w_, hh, wall, n, uv, maxq=WALLQ))
                if hole:
                    ht = hole[0][3]
                    if ht < y0+h: face(P3(ax, s['c'], u0, ht), u1-u0, y0+h-ht)
                    if hole[0][2] > ybot + 1:
                        face(P3(ax, s['c'], u0, ybot), u1-u0, hole[0][2]-ybot)
                else:
                    face(P3(ax, s['c'], u0, ybot), u1-u0, y0+h-ybot)
                    if r['stripe'] and h <= 400 and not painted:
                        sy = y0 + 61
                        self.m.grid_quad(P3(ax, s['c'], u0, sy)+n*0.0, av, (0, 1, 0), u1-u0, 8, sec(1483), n,
                                         lambda p: (np.dot(p, av)*0.91, 0.0 if p[1] < sy+4 else 0.95), maxq=200)
            # plinth / cove strips (mitred at the room corners, capped at doors and passages)
            # bug review: only openings down at the floor cut the plinth (a raised gallery door / wall grating left a
            # 23-high gap under it: below ybot there was neither wall nor plinth)
            if r['plinth']: self.strip(s, segs, a0, a1, [hh for hh in holes if hh[2] <= y0 + 1], insetf, 'plinth')
            if r['cove']: self.strip(s, segs, a0, a1, [], lambda o, a: insetf(o, a, CV_IN) and CV_IN, 'cove')
    def strip(self, s, segs, a0, a1, holes, insetf, which):
        r = self.r; ax = s['axis']; n = nvec(ax, s['n']); av = avec(ax); c = s['c']; y0 = r['y']; h = r['h']
        # end offsets: at a true corner the perpendicular wall's inset, else 0 (square cap)
        e0 = corner_inset(s, 0, segs, insetf) if abs(a0 - s['a0']) < 1e-6 else 0.0
        e1 = corner_inset(s, 1, segs, insetf) if abs(a1 - s['a1']) < 1e-6 else 0.0
        spans = []; a = a0
        for lo, hi, *_ in sorted(holes):
            if lo > a: spans.append((a, lo, e0 if a == a0 else 0, 0))
            a = hi
        if a < a1: spans.append((a, a1, e0 if a == a0 else 0, e1))
        chunks = []
        for u0, u1, f0, f1 in spans:
            k_ = max(1, int(math.ceil((u1-u0)/300.0)))
            for i_ in range(k_):
                a_, b_ = u0+(u1-u0)*i_/k_, u0+(u1-u0)*(i_+1)/k_
                chunks.append((a_, b_, f0 if i_ == 0 else None, f1 if i_ == k_-1 else None))
        for u0, u1, f0, f1 in chunks:
            cap0, cap1 = f0 == 0, f1 == 0
            f0 = f0 or 0; f1 = f1 or 0
            if which == 'plinth':
                d = PL_IN; ya, yb, yc = y0, y0+PL_H1, y0+PL_H2
                tex = st(self.r['wall']) if self.r['wall'] != 723 else st(723)
                # inner line endpoints (mitre): the end offsets push along +a by f (f signed)
                i0 = u0 + (f0 if f0 > 0 else 0) - (0 if f0 >= 0 else -f0)*0
                p_in0 = P3(ax, c, u0 + max(f0, 0) - max(-f0, 0)*0, 0)
                def Q(a, y, depth): return P3(ax, c, a, y) + n*depth
                A0 = u0 + (abs(f0) if f0 > 0 else -abs(f0)); A1 = u1 + (abs(f1) if f1 > 0 else -abs(f1))
                # f>0 at the a0 end: the room is on +a side of the perpendicular wall -> strip starts inset
                A0 = u0 + f0 if True else u0; A1 = u1 + f1
                dens = 0.89
                uv = lambda p: (np.dot(p, av)*dens, -p[1]*dens)
                self.m.quad(Q(A0, ya, d), Q(A1, ya, d), Q(A1, yb, d), Q(A0, yb, d), tex, n, uv)
                self.m.quad(Q(A0, yb, d), Q(A1, yb, d), Q(u1, yc, 0), Q(u0, yc, 0), tex, n + np.array([0, 1, 0]), uv)
                # caps where the strip ends square (doors, passages)
                for end, A, U, f, cap in ((0, A0, u0, f0, cap0), (1, A1, u1, f1, cap1)):
                    if not cap: continue
                    sgn = 1 if end == 0 else -1
                    cn = -av*sgn
                    self.m.quad(Q(U, ya, 0), Q(U, ya, d), Q(U, yb, d), Q(U, yc, 0), tex, cn, uv)
            else:
                d = CV_IN; ya, yb = y0+h-CV_H, y0+h
                tex = st(1383)
                def Q(a, y, depth): return P3(ax, c, a, y) + n*depth
                A0 = u0 + (f0 if f0 else 0); A1 = u1 + (f1 if f1 else 0)
                uv = lambda p: (np.dot(p, av)*1.0, -(p[1]-ya)*2.6)
                self.m.quad(Q(u0, ya, 0), Q(u1, ya, 0), Q(A1, yb, d), Q(A0, yb, d), tex, n - np.array([0, 1, 0]), uv, lit=False, glow=0.0)
                # the stock cove is the corridor light: emit light samples along it
                L = u1 - u0; k = max(1, int(L // 110))
                for i in range(k):
                    a = u0 + (i+0.5)*L/k
                    self.L.append(K.Light(Q(a, yb-7, d+6), radius=self.ex.get('cove_r', 300), power=self.ex.get('cove_k', 0.70)))
    def door_frame(self, d):
        """Stock 295 frame on this room's side of a 120x138 door (12 wide border, 6 deep; both rooms
        together give a 12-deep reveal at the shared plane, like the stock 19-deep frames)."""
        r = self.r; ax = d['axis']; side = d['side'][r['key']]; n = nvec(ax, side); av = avec(ax)
        y0 = d['yfloor'][r['key']]; c = d['c']; lo, hi = d['lo'], d['hi']; yt = y0 + d.get('h', DOOR_H)
        tex = st(295); D = FRAME_D + d.get('extra_depth', {}).get(r['key'], 0); W = FRAME_W
        uv = lambda p: (np.dot(p, av)*0.8, -p[1]*0.8)
        uvd = lambda p: (np.dot(p, n)*0.8 + np.dot(p, av)*0.0, -p[1]*0.8)
        Q = lambda a, y, dd: P3(ax, c, a, y) + n*dd
        # front faces (left, right, top)
        self.m.quad(Q(lo-W, y0, D), Q(lo, y0, D), Q(lo, yt, D), Q(lo-W, yt+W, D), tex, n, uv)
        self.m.quad(Q(hi, y0, D), Q(hi+W, y0, D), Q(hi+W, yt+W, D), Q(hi, yt, D), tex, n, uv)
        self.m.quad(Q(lo, yt, D), Q(hi, yt, D), Q(hi+W, yt+W, D), Q(lo-W, yt+W, D), tex, n, uv)
        # reveals (inside the opening, from the plane out to the front)
        uvr = lambda p: (np.dot(p, n)*0.8*side + 0.0, -p[1]*0.8)
        self.m.quad(Q(lo, y0, 0), Q(lo, y0, D), Q(lo, yt, D), Q(lo, yt, 0), tex, av, lambda p: (np.dot(p, n)*0.8, -p[1]*0.8))
        self.m.quad(Q(hi, y0, 0), Q(hi, y0, D), Q(hi, yt, D), Q(hi, yt, 0), tex, -av, lambda p: (np.dot(p, n)*0.8, -p[1]*0.8))
        self.m.quad(Q(lo, yt, 0), Q(hi, yt, 0), Q(hi, yt, D), Q(lo, yt, D), tex, np.array([0, -1., 0]), lambda p: (np.dot(p, av)*0.8, np.dot(p, n)*0.8))
        # outer sides of the casing
        self.m.quad(Q(lo-W, y0, 0), Q(lo-W, y0, D), Q(lo-W, yt+W, D), Q(lo-W, yt+W, 0), tex, -av, lambda p: (np.dot(p, n)*0.8, -p[1]*0.8))
        self.m.quad(Q(hi+W, y0, 0), Q(hi+W, y0, D), Q(hi+W, yt+W, D), Q(hi+W, yt+W, 0), tex, av, lambda p: (np.dot(p, n)*0.8, -p[1]*0.8))
        self.m.quad(Q(lo-W, yt+W, 0), Q(hi+W, yt+W, 0), Q(hi+W, yt+W, D), Q(lo-W, yt+W, D), tex, np.array([0, 1., 0]), lambda p: (np.dot(p, av)*0.8, np.dot(p, n)*0.8))
        if d.get('stock') is not None and d.get('reveal'):
            # threshold to the stock stan edge: floor + jambs + lintel between our plane and the stock wall
            a, b = d['reveal']           # plane coordinates (ours c, stock stan edge)
            dd = b - a                   # signed, towards the stock room
            nn = nvec(ax, 1 if dd > 0 else -1); L_ = abs(dd)
            Qs = lambda aa, y, t: P3(ax, c, aa, y) + nn*t
            fl = st(901)
            self.m.quad(Qs(lo, y0, 0), Qs(hi, y0, 0), Qs(hi, y0, L_), Qs(lo, y0, L_), fl, np.array([0, 1., 0]), lambda p: (p[0]*1.38, p[2]*1.38))
            self.m.quad(Qs(lo, y0, 0), Qs(lo, y0, L_), Qs(lo, yt, L_), Qs(lo, yt, 0), tex, av, lambda p: (np.dot(p, nn)*0.8, -p[1]*0.8))
            self.m.quad(Qs(hi, y0, 0), Qs(hi, y0, L_), Qs(hi, yt, L_), Qs(hi, yt, 0), tex, -av, lambda p: (np.dot(p, nn)*0.8, -p[1]*0.8))
            self.m.quad(Qs(lo, yt, 0), Qs(hi, yt, 0), Qs(hi, yt, L_), Qs(lo, yt, L_), tex, np.array([0, -1., 0]), lambda p: (np.dot(p, av)*0.8, np.dot(p, nn)*0.8))

# ------------------------------------------------------------------ dog-leg stairs
def stair_profile(S, strip, t):
    """Floor height of strip 'A'/'B' at distance t from the near end (0..L)."""
    n, rise, tread, run, F = S['n'], S['rise'], S['tread'], S['run'], S['flat']
    ymid = S['ytop'] - n*rise
    if strip == 'A':
        if t <= F: return S['ytop']
        if t >= F + run: return ymid
        k = math.floor((t-F)/tread); return S['ytop'] - (k+1)*rise
    else:
        if t <= F: return S['ybot']
        if t >= F + run: return ymid
        k = math.floor((F+run-t)/tread); return ymid - (k+1)*rise
def stair_ramp(S, strip, t):
    """Walk surface (stan): straight line through the step nosings."""
    n, rise, tread, run, F = S['n'], S['rise'], S['tread'], S['run'], S['flat']; ymid = S['ytop'] - n*rise
    if strip == 'A':
        if t <= F: return S['ytop']
        if t >= F+run: return ymid
        return S['ytop'] - (t-F)/run*(S['ytop']-ymid)
    if t <= F: return S['ybot']
    if t >= F+run: return ymid
    return S['ybot'] + (t-F)/run*(ymid-S['ybot'])
def side_wall(mesh, wall, xw, nrm, za, zb, yf, yc0, yc1, holes, uvw):
    """Stair side-wall band at x = xw between z = za and zb (any order): floor yf, ceiling yc0 (at za) -> yc1 (at zb),
    with rectangular openings (crawl-duct gratings: z lo..hi, y = their floor .. +h) cut out."""
    n = np.array([nrm, 0, 0.])
    ceil = lambda z: yc0 + (yc1 - yc0)*((z - za)/(zb - za) if zb != za else 0)
    lo_z, hi_z = min(za, zb), max(za, zb)
    hs = [(max(lo_z, d['lo']), min(hi_z, d['hi']), d) for d in holes if d['lo'] < hi_z and d['hi'] > lo_z]
    cuts = sorted({lo_z, hi_z} | {v for a, b, _ in hs for v in (a, b)})
    for u0, u1 in zip(cuts, cuts[1:]):
        m = (u0 + u1)/2; h = [d for a, b, d in hs if a <= m <= b]
        if not h:
            mesh.quad((xw, yf, u0), (xw, yf, u1), (xw, ceil(u1), u1), (xw, ceil(u0), u0), wall, n, uvw); continue
        d = h[0]; y0 = d['y'] if d.get('y') is not None else yf; y1 = y0 + d.get('h', DOOR_H)
        if y0 > yf + 0.5: mesh.quad((xw, yf, u0), (xw, yf, u1), (xw, y0, u1), (xw, y0, u0), wall, n, uvw)
        if ceil(u0) > y1 + 0.5 or ceil(u1) > y1 + 0.5:
            mesh.quad((xw, y1, u0), (xw, y1, u1), (xw, max(y1, ceil(u1)), u1), (xw, max(y1, ceil(u0)), u0), wall, n, uvw)
def build_stair(room, S, doors, mesh, lights, occ):
    x0, zn, dz = S['x0'], S['zn'], S['dirn']; L = S['L']; n = S['n']; rise = S['rise']; tread = S['tread']; run = S['run']; F = S['flat']
    ymid = S['ytop'] - n*rise
    Zt = lambda t: zn + dz*t
    wall, flo, cei = st(315), st(901), st(257)
    strips = {'A': (x0, x0+150), 'B': (x0+170, x0+320)}
    up = np.array([0, 1., 0]); dn = -up; fwd = np.array([0, 0, dz], float)
    uvf = lambda p: (p[0]*1.38, p[2]*1.38)
    uvw = lambda p: (p[2]*0.89, -p[1]*0.89)
    uvwx = lambda p: (p[0]*0.89, -p[1]*0.89)
    for s, (xa, xb) in strips.items():
        # treads + risers
        ts = [0, F] + [F + (k+1)*tread for k in range(n)]
        for t0, t1 in zip(ts, ts[1:]):
            y = stair_profile(S, s, (t0+t1)/2)
            mesh.quad((xa, y, Zt(t0)), (xb, y, Zt(t0)), (xb, y, Zt(t1)), (xa, y, Zt(t1)), flo, up, uvf)
        for k in range(n):
            t = F + k*tread if s == 'A' else F + (k+1)*tread
            ya = stair_profile(S, s, t - 0.5); yb = stair_profile(S, s, t + 0.5)
            lo_, hi_ = min(ya, yb), max(ya, yb)
            facing = -fwd if s == 'A' else fwd      # risers face the walker going up
            if s == 'A': facing = fwd*-1 if ya > yb else fwd
            mesh.quad((xa, lo_, Zt(t)), (xb, lo_, Zt(t)), (xb, hi_, Zt(t)), (xa, hi_, Zt(t)), wall,
                      fwd if ya > yb else -fwd, uvwx)
        # ceiling following the walk line + 158
        cts = [0, F, F+run, L-150]
        for t0, t1 in zip(cts, cts[1:]):
            if t1 <= t0: continue
            k_ = max(1, int(math.ceil((t1-t0)/80)))
            for i_ in range(k_):
                u0_, u1_ = t0 + (t1-t0)*i_/k_, t0 + (t1-t0)*(i_+1)/k_
                ya, yb = stair_ramp(S, s, u0_)+158, stair_ramp(S, s, u1_)+158
                mesh.quad((xa, ya, Zt(u0_)), (xb, ya, Zt(u0_)), (xb, yb, Zt(u1_)), (xa, yb, Zt(u1_)), cei, dn, uvf)
        # side walls: outer wall + divider face, a band under the ceiling down to the step profile
        for xw, nrm in ((xa, 1), (xb, -1)):
            if (s == 'A' and xw == xb) or (s == 'B' and xw == xa): pass
            side = [dd for dd in doors if dd['axis'] == 'x' and abs(dd['c'] - xw) < 1e-6]   # crawl-duct gratings in the side walls
            for k, (t0, t1) in enumerate(zip(ts, ts[1:])):
                yf = stair_profile(S, s, (t0+t1)/2)
                yc0, yc1 = stair_ramp(S, s, t0)+158, stair_ramp(S, s, t1)+158
                side_wall(mesh, wall, xw, nrm, Zt(t0), Zt(t1), yf, yc0, yc1, side, uvw)
            # walk light: one lamp per flight
        lights.append(K.Light((xa+75, stair_ramp(S, s, F+run/2)+150, Zt(F+run/2)), radius=330, power=1.5))
    # far landing (both strips + divider gap) at ymid
    t0, t1 = L-150, L
    mesh.quad((x0, ymid, Zt(t0)), (x0+320, ymid, Zt(t0)), (x0+320, ymid, Zt(t1)), (x0, ymid, Zt(t1)), flo, up, uvf)
    mesh.quad((x0, ymid+158, Zt(t0)), (x0+320, ymid+158, Zt(t0)), (x0+320, ymid+158, Zt(t1)), (x0, ymid+158, Zt(t1)), cei, dn, uvf)
    mesh.quad((x0, ymid, Zt(L)), (x0+320, ymid, Zt(L)), (x0+320, ymid+158, Zt(L)), (x0, ymid+158, Zt(L)), wall, -fwd, uvwx)
    for xw, nrm in ((x0, 1), (x0+320, -1)):
        side = [dd for dd in doors if dd['axis'] == 'x' and abs(dd['c'] - xw) < 1e-6]
        side_wall(mesh, wall, xw, nrm, Zt(t0), Zt(t1), ymid, ymid+158, ymid+158, side, uvw)
    # divider end cap facing the landing, and the 20-wide strip of ceiling/floor over the divider gap at the near end
    ya = stair_ramp(S, 'A', t0)+158; yb = stair_ramp(S, 'B', t0)
    mesh.quad((x0+150, ymid, Zt(t0)), (x0+170, ymid, Zt(t0)), (x0+170, ymid+158, Zt(t0)), (x0+150, ymid+158, Zt(t0)), wall, fwd, uvwx)
    lights.append(K.Light((x0+160, ymid+150, Zt(L-75)), radius=330, power=1.6))
    # near-end walls with the two doors (A top, B bottom)
    for s, (xa, xb) in strips.items():
        yf = S['ytop'] if s == 'A' else S['ybot']
        d = [dd for dd in doors if abs(dd['c'] - zn) < 1e-6 and xa <= dd['lo'] and dd['hi'] <= xb][0]
        nrm = fwd
        for u0, u1 in ((xa, d['lo']), (d['hi'], xb)):
            mesh.quad((u0, yf, zn), (u1, yf, zn), (u1, yf+158, zn), (u0, yf+158, zn), wall, nrm, uvwx)
        mesh.quad((d['lo'], yf+DOOR_H, zn), (d['hi'], yf+DOOR_H, zn), (d['hi'], yf+158, zn), (d['lo'], yf+158, zn), wall, nrm, uvwx)
        lights.append(K.Light((xa+75, yf+150, Zt(20)), radius=260, power=1.2))
        if d.get('stock') is not None:
            # reveal through the stock wall up to its stan edge (floor, jambs, lintel), stock 295/901
            sp = d['stock_plane']; L_ = abs(sp - zn); nn = np.array([0, 0, 1. if sp > zn else -1.])
            Qs = lambda a, y, t: np.array([a, y, zn], float) + nn*t
            mesh.quad(Qs(d['lo'], yf, 0), Qs(d['hi'], yf, 0), Qs(d['hi'], yf, L_), Qs(d['lo'], yf, L_), flo, up, uvf)
            mesh.quad(Qs(d['lo'], yf, 0), Qs(d['lo'], yf, L_), Qs(d['lo'], yf+DOOR_H, L_), Qs(d['lo'], yf+DOOR_H, 0), st(295), np.array([1., 0, 0]), uvw)
            mesh.quad(Qs(d['hi'], yf, 0), Qs(d['hi'], yf, L_), Qs(d['hi'], yf+DOOR_H, L_), Qs(d['hi'], yf+DOOR_H, 0), st(295), np.array([-1., 0, 0]), uvw)
            mesh.quad(Qs(d['lo'], yf+DOOR_H, 0), Qs(d['hi'], yf+DOOR_H, 0), Qs(d['hi'], yf+DOOR_H, L_), Qs(d['lo'], yf+DOOR_H, L_), st(295), dn, uvf)
    # divider near end: wall between the two near-end openings (20 wide), from B floor to A ceiling
    mesh.quad((x0+150, S['ybot'], zn), (x0+170, S['ybot'], zn), (x0+170, S['ytop']+158, zn), (x0+150, S['ytop']+158, zn), wall, fwd, uvwx)
    occ.append(((x0+150, S['ybot']-1, min(zn, Zt(L-150))), (x0+170, S['ytop']+160, max(zn, Zt(L-150)))))

# ------------------------------------------------------------------ fixtures (simple stock-textured blocks)
META = dict(screens=[], lamps=[], fixtures=[])   # for b3_meta.json (Main: dyntex, lamp shoot-out, idle anchors)
class FX:
    def __init__(self, room, mesh, occ, lights, blk, parts):
        self.r = room; self.m = mesh; self.occ = occ; self.L = lights; self.blk = blk; self.parts = parts
        self.y = room['y']; self.h = room['h']
    def box(self, x0, x1, y0, y1, z0, z1, tex, faces='xXyYzZ', solid=True, block=True, dens=None, **kw):
        stt = tex if isinstance(tex, tuple) else st(tex)
        kw.setdefault('maxq', BOXQ)
        self.m.box(x0, x1, y0, y1, z0, z1, stt, dens=dens, faces=faces, **kw)
        if solid: self.occ.append(((x0, y0, z0), (x1, y1, z1)))
        if block and y0 < self.y + 60: self.blk.append((x0, x1, z0, z1))
    def lamp(self, x, z, y=None, size=40, k=1.25, r=380):
        """Stock-style ceiling light panel (1383 glowing) + its light."""
        yy = (self.y + self.h) if y is None else y
        if y is None and self.h > 280:
            # tall halls: pendant lamp on a rod, 250 above the floor (stock lamps hang into high rooms)
            top = yy; yy = self.y + 250
            self.m.box(x-2, x+2, yy, top, z-2, z+2, st(299), faces='xXzZ')
            self.m.box(x-size/2-3, x+size/2+3, yy, yy+8, z-size/2-3, z+size/2+3, st(295), faces='xXzZY')
        t0 = len(self.m.t)
        self.m.box(x-size/2, x+size/2, yy-7, yy, z-size/2, z+size/2, st(1383), faces='y', lit=False)
        self.m.box(x-size/2-3, x+size/2+3, yy-6, yy, z-size/2-3, z+size/2+3, st(295), faces='xXzZy')   # closed housing (bug review: open rim)
        self.L.append(K.Light((x, yy-12, z), radius=r, power=k))
        META['lamps'].append(dict(room=self.r['key'], pos=[float(x), float(yy-7), float(z)], size=size, power=k, radius=r, tris=[t0, len(self.m.t)],
                                  light=len(self.L)-1))
    def screen(self, x0, x1, y0, y1, plane, c, nsgn, tex=888, glow=0.35):
        """Glowing console screen (stock panel texture), lights its surroundings a little."""
        t0 = len(self.m.t)
        cen = [c, (y0+y1)/2, (x0+x1)/2] if plane == 'x' else [(x0+x1)/2, (y0+y1)/2, c]
        nrm = [nsgn, 0, 0] if plane == 'x' else [0, 0, nsgn]
        META['screens'].append(dict(room=self.r['key'], tex=tex, center=[float(v) for v in cen], normal=nrm, w=float(abs(x1-x0)), h=float(y1-y0),
                                    tris=[t0, t0+2], kind='geometry'))
        if plane == 'x':
            self.m.quad((c, y0, x0), (c, y0, x1), (c, y1, x1), (c, y1, x0), st(tex), np.array([nsgn, 0, 0.]),
                        lambda p: ((p[2]-x0)/(x1-x0)*32, -(p[1]-y0)/(y1-y0)*32), glow=glow)
            self.L.append(K.Light((c+nsgn*30, (y0+y1)/2, (x0+x1)/2), rgb=(0.55, 0.75, 0.9), radius=160, power=0.35, kind='screen'))
        else:
            self.m.quad((x0, y0, c), (x1, y0, c), (x1, y1, c), (x0, y1, c), st(tex), np.array([0, 0, nsgn*1.]),
                        lambda p: ((p[0]-x0)/(x1-x0)*32, -(p[1]-y0)/(y1-y0)*32), glow=glow)
            self.L.append(K.Light(((x0+x1)/2, (y0+y1)/2, c+nsgn*30), rgb=(0.55, 0.75, 0.9), radius=160, power=0.35, kind='screen'))
    def sign(self, tex, plane, c, nsgn, u, y, w, hh):
        stt = sec(tex) if ('sec', tex) in K.materials() else st(tex)
        tw, th = K.texsize(tex)
        if plane == 'x':
            self.m.quad((c, y, u-w/2), (c, y, u+w/2), (c, y+hh, u+w/2), (c, y+hh, u-w/2), stt, np.array([nsgn, 0, 0.]),
                        lambda p: ((p[2]-(u-w/2))/w*tw if nsgn > 0 else ((u+w/2)-p[2])/w*tw, -(p[1]-y)/hh*th + th))
        else:
            self.m.quad((u-w/2, y, c), (u+w/2, y, c), (u+w/2, y+hh, c), (u-w/2, y+hh, c), stt, np.array([0, 0, nsgn*1.]),
                        lambda p: (((u+w/2)-p[0])/w*tw if nsgn > 0 else (p[0]-(u-w/2))/w*tw, -(p[1]-y)/hh*th + th))
    # -------------------------------------------------- library
    def wall_place(self, plane, c, inward):
        """Helper: wall at plane=c, room on +inward side."""
        return c + inward*1
    def side(self, plane, c):
        """Which side of the plane the room is on (+1/-1)."""
        cx = np.mean([(q[0]+q[1])/2 for q in self.r['rects']]); cz = np.mean([(q[2]+q[3])/2 for q in self.r['rects']])
        return 1 if ((cx if plane == 'x' else cz) > c) else -1
    def f_table(self, x, z, o='x'):
        y = self.y; w, d = (80, 46) if o == 'x' else (46, 80)
        self.box(x-w/2, x+w/2, y+46, y+50, z-d/2, z+d/2, 1137, block=False)
        for sx in (-1, 1):
            for sz in (-1, 1):
                self.box(x+sx*(w/2-4)-2, x+sx*(w/2-4)+2, y, y+46, z+sz*(d/2-4)-2, z+sz*(d/2-4)+2, 299, faces='xXzZ', solid=False, block=False)
        self.blk.append((x-w/2, x+w/2, z-d/2, z+d/2))
        self.occ.append(((x-w/2, y+46, z-d/2), (x+w/2, y+50, z+d/2)))
    def f_desk(self, x, z):
        self.box(x-60, x+60, self.y, self.y+50, z-30, z+30, 296)
        sg = -1 if self.side('z', z) < 0 else 1
        # monitor body behind the screen (bug review: the bare screen quad was invisible from behind)
        b0, b1 = sorted((z, z - sg*14))
        self.box(x-30, x+30, self.y+52, self.y+80, b0, b1, 296, faces='xXyY' + ('z' if sg > 0 else 'Z'), solid=False, block=False)
        self.box(x-8, x+8, self.y+50, self.y+52, min(b0, b1)+3, max(b0, b1)-3, 299, faces='xXzZ', solid=False, block=False)
        self.screen(x-30, x+30, self.y+52, self.y+80, 'z', z, sg)
    def f_chairpair(self, x, z, o='x'):
        """two stools either side of a table (along z for o='x'), seat top SEAT_H"""
        for d in (-CHAIR_D, CHAIR_D):
            cx, cz = (x, z+d) if o == 'x' else (x+d, z)
            self.box(cx-14, cx+14, self.y, self.y+SEAT_H, cz-14, cz+14, 1137)
    def f_lockers(self, plane, c, a0, a1):
        sgn = self.side(plane, c); d = 34
        META['fixtures'].append(dict(kind='lockers', room=self.r['key'], plane=plane, c=float(c), a=[float(a0), float(a1)], depth=34.0, top=125.0, side=sgn,
                                     pitch=36.0, door_w=34.0))
        n = int((a1-a0)//36)
        for i in range(n):
            u0 = a0 + i*36 + 1; u1 = u0 + 34
            if (self.r['key'], plane, float(u0)) in LOCKER_BAYS:
                self.locker_bay(plane, c, sgn, d, u0, u1); continue
            if plane == 'x':
                x0, x1 = (c, c+sgn*d) if sgn > 0 else (c-d, c)
                self.box(min(x0, x1), max(x0, x1), self.y, self.y+125, u0, u1, 857 if i % 2 else 296)
            else:
                z0, z1 = (c, c+sgn*d)
                self.box(u0, u1, self.y, self.y+125, min(z0, z1), max(z0, z1), 857 if i % 2 else 296)
    def locker_bay(self, plane, c, sgn, d, u0, u1):
        """v28.3 (Main; Animation Bot 61/62 LOCKER_OPEN / RUMMAGE; designer c2b0a5b locker_wall): the stock locker box in front
        of the W1_locker anchor (857, z 807..841) becomes a steel locker set into the east wall: a hinged door in the wall plane
        (WALL_NICHES cuts the wall, plinth capped) and a niche LB_DEPTH deep behind it. The floor in front stays blocked as the
        stock box (Bond's / the guards' paths unchanged, Bond out of the door's sweep). The door is a rotor part (axis y through
        LB_HINGE), angle 0 at rest, turned at runtime from portAnimExtLockerDoorAngle. Stock textures: 296 sides / door,
        773 louvre, 299 back / handle, 295 shelves."""
        assert plane == 'x' and sgn < 0, 'locker_bay: built for an east-wall locker (front toward -x) only'
        y = self.y; hx, hz = LB_HINGE; T = LB_DOOR_T; W = LB_W
        z0, z1 = LB_OPEN; xw = hx; xb = hx + LB_DEPTH
        self.blk.append((c - d, c, float(u0), float(u1)))             # floor blocked as the stock locker was
        self.box(xw, xb + 2, y, y+LB_H, z0-1, z0, 296, faces='Z', solid=False, block=False)        # south jamb / side (faces +z into the niche)
        self.box(xw, xb + 2, y, y+LB_H, z1, z1+1, 296, faces='z', solid=False, block=False)        # north side
        self.box(xw, xb + 2, y+LB_H, y+LB_H+1, z0-1, z1+1, 296, faces='y', solid=False, block=False)   # top (face down)
        self.box(xw, xb, y-1, y, z0, z1, 296, faces='Y', solid=False, block=False)                 # floor strip under the door
        self.box(xw+T, xb, y, y+4, z0, z1, 296, faces='xY', solid=False, block=False)             # plinth = locker floor
        self.box(xb, xb+2, y, y+LB_H, z0, z1, 299, faces='x', solid=False, block=False)            # back panel
        for h in LB_SHELVES:
            self.box(xw+LB_SHELF_IN, xb, y+h-1, y+h, z0, z1, 295, faces='xyY', solid=False, block=False)
        self.box(xw+T, xb, y+LB_HAT-1, y+LB_HAT, z0, z1, 295, faces='xyY', solid=False, block=False)   # hat shelf
        part = 'rotor:door_%s_%d' % (self.r['key'], int(u0))
        self.parts[part] = dict(c=(hx, y+LB_H/2, hz), axis='y', R=36.0, blades=0, door=dict(w=W, h=LB_H, t=T))
        gz0, gz1, gy0, gy1, gd = LB_GRIP; lv = (z0+5, z1-5, y+100, y+112)
        self.m.box(xw, xw+T, y, y+LB_H, z0, z1, st(296), faces='XyYzZ', part=part)           # slab (front face below, in pieces)
        for a0, a1, b0, b1 in cells_minus([(z0, z1, y, y+LB_H)], [lv, (gz0, gz1, y+gy0, y+gy1)]):
            self.m.box(xw, xw+T, b0, b1, a0, a1, st(296), faces='x', part=part)
        self.m.box(xw, xw+T, lv[2], lv[3], lv[0], lv[1], st(773), faces='x', part=part)      # louvre (in the face plane)
        self.m.box(xw+gd, xw+T, y+gy0, y+gy1, gz0, gz1, st(299), faces='x', part=part)         # grip pocket: back plate
        self.m.box(xw, xw+gd, y+gy0-1, y+gy0, gz0, gz1, st(299), faces='Y', part=part)         # pocket floor
        self.m.box(xw, xw+gd, y+gy1, y+gy1+1, gz0, gz1, st(299), faces='y', part=part)         # pocket lid (the finger edge)
        self.m.box(xw, xw+gd, y+gy0, y+gy1, gz0-1, gz0, st(299), faces='Z', part=part)
        self.m.box(xw, xw+gd, y+gy0, y+gy1, gz1, gz1+1, st(299), faces='z', part=part)
        hc = (gz0 + gz1) / 2
        META['fixtures'].append(dict(kind='locker_bay', room=self.r['key'], front=float(xw), back=float(xb), z=[z0, z1], y=float(y),
                                     h=LB_H, door_t=T, hinge=[float(hx), float(hz)], hinge_south=LB_HINGE_SOUTH, door_w=W,
                                     grip=dict(z=[gz0, gz1], y=[gy0, gy1], depth=gd, centre=[float(xw), (gy0 + gy1) / 2, hc]),
                                     shelves=list(LB_SHELVES), hat=LB_HAT, shelf_in=LB_SHELF_IN, depth=LB_DEPTH,
                                     blocked=[c - d, c, float(u0), float(u1)], part=part))
    def f_bunks(self, plane, c, a0, nb):
        sgn = self.side(plane, c)
        for i in range(nb):
            u = a0 + i*170
            z0, z1 = sorted((c, c+sgn*134))
            if plane == 'z':
                xa, xb = u, u+62
                for yy in (self.y+20, self.y+80):
                    self.box(xa, xb, yy, yy+12, z0, z1, 296, block=False)
                for px in (xa, xb-4):
                    for pz in (z0, z1-4):
                        self.box(px, px+4, self.y, self.y+110, pz, pz+4, 299, solid=False, block=False, faces='xXzZ')
                self.blk.append((xa, xb, z0, z1))
            else:
                za, zb = u, u+62; x0, x1 = sorted((c, c+sgn*134))
                for yy in (self.y+20, self.y+80): self.box(x0, x1, yy, yy+12, za, zb, 296, block=False)
                self.blk.append((x0, x1, za, zb))
    def f_bench(self, x, z, o):
        w, d = (120, 28) if o == 'x' else (28, 120)
        self.box(x-w/2, x+w/2, self.y+SEAT_H-6, self.y+SEAT_H, z-d/2, z+d/2, 1137)
        self.box(x-w/2+8, x+w/2-8, self.y, self.y+SEAT_H-6, z-4, z+4, 299, solid=False) if o == 'x' else self.box(x-4, x+4, self.y, self.y+SEAT_H-6, z-d/2+8, z+d/2-8, 299, solid=False)
    def f_console(self, plane, c, a0, a1):
        sgn = self.side(plane, c)
        if plane == 'z':
            z0, z1 = sorted((c, c+sgn*40))
            self.box(a0, a1, self.y, self.y+60, z0, z1, 296)
            self.screen(a0+10, a1-10, self.y+64, self.y+100, 'z', c+sgn*1, sgn)
        else:
            x0, x1 = sorted((c, c+sgn*40))
            self.box(x0, x1, self.y, self.y+60, a0, a1, 296)
            self.screen(a0+10, a1-10, self.y+64, self.y+100, 'x', c+sgn*1, sgn)
    def f_consoles(self, plane, c, a0, a1):
        L = a1 - a0; k = max(1, int(L // 130))
        for i in range(k):
            u0 = a0 + i*L/k + 6; u1 = a0 + (i+1)*L/k - 6
            self.f_console(plane, c, u0, u1)
    def f_cabinet(self, plane, c, a0, a1): self.f_lockers(plane, c, a0, a1)
    def f_beds(self, plane, c, a0, nb):
        sgn = self.side(plane, c)
        for i in range(nb):
            u = a0 + i*140
            z0, z1 = sorted((c, c+sgn*130))
            self.box(u, u+66, self.y+30, self.y+40, z0, z1, 719)
            self.box(u, u+66, self.y, self.y+30, z0+4, z1-4, 296)
    def f_shelves(self, plane, c, a0, a1):
        sgn = self.side(plane, c)
        z0, z1 = sorted((c, c+sgn*40))
        for yy in (self.y+4, self.y+50, self.y+96):
            if plane == 'z': self.box(a0, a1, yy, yy+5, z0, z1, 1137, block=False)
            else: self.box(z0, z1, yy, yy+5, a0, a1, 1137, block=False)
        if plane == 'z':
            for u in np.linspace(a0, a1-4, max(2, int((a1-a0)//120)+1)): self.box(u, u+4, self.y, self.y+140, z0, z1, 299, solid=False, block=False)
            self.blk.append((a0, a1, z0, z1)); self.occ.append(((a0, self.y, z0), (a1, self.y+140, z1)))
        else:
            for u in np.linspace(a0, a1-4, max(2, int((a1-a0)//120)+1)): self.box(z0, z1, self.y, self.y+140, u, u+4, 299, solid=False, block=False)
            self.blk.append((z0, z1, a0, a1)); self.occ.append(((z0, self.y, a0), (z1, self.y+140, a1)))
    def f_crates(self, x, z, n):
        rnd = random.Random(int(x*7+z*13))
        for i in range(n):
            dx = (i % 2)*62; dz = (i//2)*62
            s = 56
            self.box(x+dx-s/2, x+dx+s/2, self.y, self.y+s, z+dz-s/2, z+dz+s/2, 1164 if rnd.random() < 0.5 else 1137)
            if rnd.random() < 0.4: self.box(x+dx-s/2+6, x+dx+s/2-6, self.y+s, self.y+s+44, z+dz-s/2+6, z+dz+s/2-6, 1164)
    def f_racks(self, plane, c, a0, a1):
        self.f_shelves(plane, c, a0, a1)
    def f_shelfmaze(self, x0, x1, z0, z1, rows):
        """Rows of tall shelving with staggered gaps: a small labyrinth of aisles (archive/stores)."""
        rnd = random.Random(int(x0*3+z1))
        W = x1 - x0; step = W/(rows+1)
        for i in range(rows):
            x = x0 + (i+1)*step
            gaps = sorted(rnd.sample(range(1, 5), 2))
            span = (z1 - z0 - 140)
            segs = []; a = z0 + 70
            for g in gaps:
                gz = z0 + 70 + g*span/5
                if gz - 60 > a: segs.append((a, gz-60))
                a = gz + 60
            if a < z1-70: segs.append((a, z1-70))
            for s0, s1 in segs:
                if s1 - s0 < 40: continue
                self.box(x-20, x+20, self.y, self.y+150, s0, s1, 1137, faces='xXzZY')
                for yy in (self.y+50, self.y+100): self.box(x-22, x+22, yy, yy+4, s0, s1, 296, solid=False, block=False, faces='YyxX')   # board edges closed (bug review)
        self.lampgrid(x0, x1, z0, z1, 260)
    def f_mgnest(self, x, z, axis, other=None, mid=None):
        """MG cover: two stock crates (56 high) side by side across the line to the door"""
        for i, u in enumerate((-30, 30)):
            cx, cz = (x, z+u) if axis == 'x' else (x+u, z)
            self.box(cx-28, cx+28, self.y, self.y+56, cz-28, cz+28, 1164 if i else 1137)
    def f_cratemaze(self, x0, x1, z0, z1, n, keep=()):
        """crate stacks in a checkerboard of 150 cells; `keep` = rects left as open floor (loading zone, sight lines)"""
        rnd = random.Random(1997)
        cells = [(i, j) for i in range(int((x1-x0)//150)) for j in range(int((z1-z0)//150))]
        rnd.shuffle(cells)
        nbox = 0
        for i, j in cells:
            if nbox >= n: break
            if (i + j) % 2 == 0 or i == 0 or j == 0: continue
            cx = x0 + i*150 + 75; cz = z0 + j*150 + 75
            if cx > x1-150 or cz > z1-150: continue
            if any(cx-31-28 < kx1 and cx+31+28 > kx0 and cz-31-28 < kz1 and cz+31+28 > kz0 for kx0, kx1, kz0, kz1 in keep): continue
            self.f_crates(cx-31, cz-31, 4 if rnd.random() < 0.5 else 3); nbox += 1
        self.lampgrid(x0, x1, z0, z1, 300)
    def f_messtables(self, x0, x1, z0, z1, rows):
        for i in range(rows):
            z = z0 + 60 + i*(z1-z0-120)/max(1, rows-1)
            self.box(x0+80, x1-80, self.y+46, self.y+50, z-25, z+25, 1137, block=False)
            for u in np.linspace(x0+90, x1-94, 4): self.box(u, u+4, self.y, self.y+46, z-2, z+2, 299, solid=False, block=False)
            for sz in (-1, 1):
                self.box(x0+80, x1-80, self.y+SEAT_H-4, self.y+SEAT_H, z+sz*BENCH_D-10, z+sz*BENCH_D+10, 296, block=False)
                for u in np.linspace(x0+100, x1-104, 3): self.box(u, u+4, self.y, self.y+SEAT_H-4, z+sz*BENCH_D-2, z+sz*BENCH_D+2, 299, solid=False, block=False)
                self.blk.append((x0+80, x1-80, z+sz*BENCH_D-10, z+sz*BENCH_D+10))
            self.blk.append((x0+80, x1-80, z-25, z+25))   # table; the leg room between table and benches stays floor
            self.occ.append(((x0+80, self.y+46, z-25), (x1-80, self.y+50, z+25)))
    def f_counter(self, plane, c, a0, a1):
        sgn = self.side(plane, c)
        META['fixtures'].append(dict(kind='counter', room=self.r['key'], plane=plane, c=float(c), a=[float(a0), float(a1)], depth=50.0, top=55.0, side=sgn))
        d0, d1 = sorted((c, c+sgn*50))
        if plane == 'x': self.box(d0, d1, self.y, self.y+55, a0, a1, 296)
        else: self.box(a0, a1, self.y, self.y+55, d0, d1, 296)
    def f_stoves(self, plane, c, a0, a1):
        sgn = self.side(plane, c); d0, d1 = sorted((c, c+sgn*60))
        n = max(1, int((a1-a0)//90))
        for i in range(n):
            u0 = a0 + i*(a1-a0)/n + 4; u1 = a0 + (i+1)*(a1-a0)/n - 4
            self.box(u0, u1, self.y, self.y+56, d0, d1, 1137)
            self.box(u0+8, u1-8, self.y+56, self.y+58, d0+8, d1-8, 173, solid=False, block=False, faces='Y')
        # extractor hood (ventilation!)
        self.box(a0, a1, self.y+self.h-40, self.y+self.h, d0, d1, 773, faces='xXzZy', block=False)
    # --- washrooms: stock Facility (bg_ark room 12) fixture textures, rebuilt to Bunker scale
    def f_wc_row(self, plane, c, a0, n):
        """WC cubicles along a wall: partition walls (723 tiles), toilet bowl (1419), cistern (1460), door gap."""
        sgn = self.side(plane, c); y = self.y
        for i in range(n):
            u0 = a0 + i*90; u1 = u0 + 84
            d0, d1 = sorted((c, c+sgn*110))
            if plane == 'x':
                # partitions at u0 and u1 (thin boxes), bowl + cistern against the wall
                self.box(d0, d1, y, y+110, u0, u0+4, 723, block=True)
                if i == n-1: self.box(d0, d1, y, y+110, u1, u1+4, 723)
                wx = c + sgn*4; bx0, bx1 = sorted((wx, wx+sgn*40))
                self.box(bx0, bx1, y, y+26, u0+28, u0+58, 1419)
                cx0, cx1 = sorted((c, c+sgn*12)); self.box(cx0, cx1, y+40, y+70, u0+24, u0+62, 1460)
            else:
                self.box(u0, u0+4, y, y+110, d0, d1, 723)
                if i == n-1: self.box(u1, u1+4, y, y+110, d0, d1, 723)
                wz = c + sgn*4; bz0, bz1 = sorted((wz, wz+sgn*40))
                self.box(u0+28, u0+58, y, y+26, bz0, bz1, 1419)
                cz0, cz1 = sorted((c, c+sgn*12)); self.box(u0+24, u0+62, y+40, y+70, cz0, cz1, 1460)
        mid = a0 + n*45
        self.lamp(*((c+sgn*60, mid) if plane == 'x' else (mid, c+sgn*60)), k=1.1, r=300)
        self.sign(1488, plane, c+sgn*0.5, sgn, a0+n*90+30, y+95, 26, 26) if False else None
    def f_urinals(self, plane, c, a0, n):
        sgn = self.side(plane, c); y = self.y
        for i in range(n):
            u = a0 + 30 + i*60
            d0, d1 = sorted((c, c+sgn*22))
            if plane == 'x': self.box(d0, d1, y+30, y+75, u-14, u+14, 160)
            else: self.box(u-14, u+14, y+30, y+75, d0, d1, 160)
    def f_sinks(self, plane, c, a0, n):
        sgn = self.side(plane, c); y = self.y
        for i in range(n):
            u = a0 + 40 + i*75
            d0, d1 = sorted((c, c+sgn*36))
            if plane == 'x':
                self.box(d0, d1, y+52, y+62, u-22, u+22, 1460, block=False); self.box(min(c, c+sgn*8), max(c, c+sgn*8), y, y+52, u-6, u+6, 299, solid=False, block=False)
                self.sign(1492, 'x', c+sgn*0.6, sgn, u, y+80, 28, 28)
            else:
                self.box(u-22, u+22, y+52, y+62, d0, d1, 1460, block=False); self.box(u-6, u+6, y, y+52, min(c, c+sgn*8), max(c, c+sgn*8), 299, solid=False, block=False)
                self.sign(1492, 'z', c+sgn*0.6, sgn, u, y+80, 28, 28)
            self.blk.append((d0, d1, u-22, u+22) if plane == 'x' else (u-22, u+22, d0, d1))
    def f_showers(self, plane, c, a0, n):
        sgn = self.side(plane, c); y = self.y
        for i in range(n):
            u = a0 + 40 + i*80
            if plane == 'x':
                self.box(min(c, c+sgn*4), max(c, c+sgn*4), y+20, y+130, u-2, u+2, 299, solid=False, block=False)
                hx = c + sgn*20; self.box(min(c, hx), max(c, hx), y+128, y+134, u-3, u+3, 299, solid=False, block=False)
                self.box(hx-6, hx+6, y+122, y+128, u-6, u+6, 1460, solid=False, block=False)
                self.box(min(c, c+sgn*70), max(c, c+sgn*70), y, y+120, u+36, u+39, 723, block=True)
            else:
                self.box(u-2, u+2, y+20, y+130, min(c, c+sgn*4), max(c, c+sgn*4), 299, solid=False, block=False)
                hz = c + sgn*20; self.box(u-3, u+3, y+128, y+134, min(c, hz), max(c, hz), 299, solid=False, block=False)
                self.box(u-6, u+6, y+122, y+128, hz-6, hz+6, 1460, solid=False, block=False)
                self.box(u+36, u+39, y, y+120, min(c, c+sgn*70), max(c, c+sgn*70), 723, block=True)
    def f_hazard(self):
        r = self.r['rects'][0]
        self.sign(1258, 'z', r[3]-0.6, -1, (r[0]+r[1])/2, self.y+70, 40, 40)
    # --- ventilation: fans with separately-built rotors (moving part groups), ducts, filters
    def rotor(self, cx, cy, cz, axis, R, blades, name):
        """Rotor blades as their own part (contiguous vertices, animatable about the axis)."""
        part = 'rotor:%s' % name
        self.parts[part] = dict(c=(cx, cy, cz), axis=axis, R=R, blades=blades)
        for b in range(blades):
            a = 2*math.pi*b/blades
            for side_ in (1, -1):
                pts = []
                for rr, w in ((R*0.18, 0.30), (R*0.92, 0.55)):
                    for s_ in (-1, 1):
                        ang = a + s_*w/rr*R*0.22
                        u, v = rr*math.cos(ang), rr*math.sin(ang)
                        tw = s_*2.5 + side_*0.8      # bug review: both faces with the same twist, 1.6 apart (they crossed before)
                        pts.append((u, v, tw))
                P = pts
                def W(u, v, t):
                    if axis == 'x': return (cx+t, cy+v, cz+u)
                    if axis == 'z': return (cx+u, cy+v, cz+t)
                    return (cx+u, cy+t, cz+v)
                q = [W(*P[0]), W(*P[1]), W(*P[3]), W(*P[2])]
                nrm = np.array([1., 0, 0]) if axis == 'x' else np.array([0, 0, 1.]) if axis == 'z' else np.array([0, 1., 0])
                self.m.quad(*q, st(1137), nrm*side_, lambda p: (p[0]*0.6+p[2]*0.6, -p[1]*0.6), part=part)
        # hub
        if axis in ('x', 'z'):
            self.m.cyl(cy, cz if axis == 'x' else cx, R*0.16, (cx if axis == 'x' else cz)-6, (cx if axis == 'x' else cz)+6, st(299), seg=8,
                       axis=axis if axis == 'x' else 'z', part=part) if False else None
    def f_wallfan(self, plane, c, u, R):
        """Wall fan in a square housing (773 slats / 1463 grille ring), rotor in front of the duct."""
        sgn = self.side(plane, c); y = self.y; cy = y + 20 + R
        d = 30
        if plane == 'x':
            x0, x1 = sorted((c, c+sgn*d))
            # housing ring as 4 boxes
            for z0, z1, y0_, y1_ in ((u-R-12, u-R, cy-R-12, cy+R+12), (u+R, u+R+12, cy-R-12, cy+R+12),
                                     (u-R, u+R, cy-R-12, cy-R), (u-R, u+R, cy+R, cy+R+12)):
                self.box(x0, x1, y0_, y1_, z0, z1, 1164, block=False)
            self.m.quad((c+sgn*1, cy-R, u-R), (c+sgn*1, cy-R, u+R), (c+sgn*1, cy+R, u+R), (c+sgn*1, cy+R, u-R), st(773), np.array([sgn, 0, 0.]),
                        lambda p: ((p[2]-u)/R*32, -(p[1]-cy)/R*32))
            self.rotor(c+sgn*16, cy, u, 'x', R*0.95, 5, '%s_%d' % (self.r['key'], int(u)))
        else:
            z0, z1 = sorted((c, c+sgn*d))
            for x0, x1, y0_, y1_ in ((u-R-12, u-R, cy-R-12, cy+R+12), (u+R, u+R+12, cy-R-12, cy+R+12),
                                     (u-R, u+R, cy-R-12, cy-R), (u-R, u+R, cy+R, cy+R+12)):
                self.box(x0, x1, y0_, y1_, z0, z1, 1164, block=False)
            self.m.quad((u-R, cy-R, c+sgn*1), (u+R, cy-R, c+sgn*1), (u+R, cy+R, c+sgn*1), (u-R, cy+R, c+sgn*1), st(773), np.array([0, 0, sgn*1.]),
                        lambda p: ((p[0]-u)/R*32, -(p[1]-cy)/R*32))
            self.rotor(u, cy, c+sgn*16, 'z', R*0.95, 5, '%s_%d' % (self.r['key'], int(u)))
        self.parts.setdefault('_sounds', []).append(('fan', plane, c, u, cy))
    def f_bigfan(self, plane, c, u, R, cy):
        sgn = self.side(plane, c); d = 60
        if plane == 'x':
            x0, x1 = sorted((c, c+sgn*d))
            for z0, z1, y0_, y1_ in ((u-R-20, u-R, cy-R-20, cy+R+20), (u+R, u+R+20, cy-R-20, cy+R+20),
                                     (u-R, u+R, cy-R-20, cy-R), (u-R, u+R, cy+R, cy+R+20)):
                self.box(x0, x1, y0_, y1_, z0, z1, 1164, block=False)
            self.m.quad((c+sgn*1, cy-R, u-R), (c+sgn*1, cy-R, u+R), (c+sgn*1, cy+R, u+R), (c+sgn*1, cy+R, u-R), st(1463), np.array([sgn, 0, 0.]),
                        lambda p: ((p[2]-(u-R))/(2*R)*64, -(p[1]-(cy-R))/(2*R)*64 + 64), glow=0.0)
            self.rotor(c+sgn*36, cy, u, 'x', R*0.9, 6, '%s_%d' % (self.r['key'], int(u)))
            self.L.append(K.Light((c+sgn*25, cy, u), radius=260, power=0.25))
        self.parts.setdefault('_sounds', []).append(('bigfan', plane, c, u, cy))
    def f_axialfan(self, x, z, o, R):
        """Free-standing axial fan unit on a plinth: housing drum, rotor, duct stub to the ceiling trunk."""
        y = self.y; cy = y + 30 + R + 10
        if o == 'z':
            self.box(x-R-30, x+R+30, y, y+30, z-60, z+60, 296)
            n0 = len(self.m.t)
            self.m.cyl(x, cy, R+10, z-50, z+50, st(1164), seg=12, axis='z', caps=False)
            for t in list(self.m.t[n0:]):   # drum seen from both sides (inside shows past the rotor)
                q = dict(t); q['v'] = [list(v) for v in t['v'][::-1]]; q['n'] = -np.asarray(t['n'], float); self.m.t.append(q)
            self.occ.append(((x-R-10, cy-R-10, z-50), (x+R+10, cy+R+10, z+50)))
            self.blk.append((x-R-30, x+R+30, z-60, z+60))
            self.rotor(x, cy, z-54, 'z', R*0.95, 7, '%s_%d' % (self.r['key'], int(x)))
            # exhaust duct up to the ceiling
            self.box(x-50, x+50, cy+R+10, self.y+self.h, z-40, z+40, 1164, faces='xXzZ', block=False)
        self.parts.setdefault('_sounds', []).append(('axialfan', 'z', z, x, cy))
    def f_duct(self, plane, c, a0, a1, size, y=None):
        """Rectangular duct trunk along a wall under the ceiling (rusted 1164 plate, 773 vent grilles)."""
        sgn = self.side(plane, c)
        yt = self.y + self.h - 4 if y is None else self.y + self.h - 4
        yb = yt - size
        d0, d1 = sorted((c, c+sgn*size))
        if plane == 'z':
            self.box(a0, a1, yb, yt, d0, d1, 1164, faces='yzZxX', block=False)
            for u in np.arange(a0+60, a1-60, 160):
                self.m.quad((u, yb-0.5, d0), (u+50, yb-0.5, d0), (u+50, yb-0.5, d1), (u, yb-0.5, d1), st(773), np.array([0, -1., 0]), lambda p: (p[0]*0.64, p[2]*0.64))
        else:
            self.box(d0, d1, yb, yt, a0, a1, 1164, faces='yzZxX', block=False)
            for u in np.arange(a0+60, a1-60, 160):
                self.m.quad((d0, yb-0.5, u), (d1, yb-0.5, u), (d1, yb-0.5, u+50), (d0, yb-0.5, u+50), st(773), np.array([0, -1., 0]), lambda p: (p[2]*0.64, p[0]*0.64))
    def f_filters(self, plane, c, a0, a1):
        sgn = self.side(plane, c); d0, d1 = sorted((c, c+sgn*50))
        n = max(1, int((a1-a0)//110))
        for i in range(n):
            u0 = a0 + i*(a1-a0)/n + 5; u1 = a0 + (i+1)*(a1-a0)/n - 5
            if plane == 'x':
                self.box(d0, d1, self.y, self.y+150, u0, u1, 1164)
                self.m.quad((c+sgn*51, self.y+20, u0+8), (c+sgn*51, self.y+20, u1-8), (c+sgn*51, self.y+140, u1-8), (c+sgn*51, self.y+140, u0+8), st(773), np.array([sgn, 0, 0.]), lambda p: (p[2]*0.64, -p[1]*0.64))
            else:
                self.box(u0, u1, self.y, self.y+150, d0, d1, 1164)
                self.m.quad((u0+8, self.y+20, c+sgn*51), (u1-8, self.y+20, c+sgn*51), (u1-8, self.y+140, c+sgn*51), (u0+8, self.y+140, c+sgn*51), st(773), np.array([0, 0, sgn*1.]), lambda p: (p[0]*0.64, -p[1]*0.64))
    def f_pipes(self, plane, c, a0, a1, yfloor):
        """Two horizontal pipes (stock 299 banded pipe texture) along a wall with brackets."""
        sgn = self.side(plane, c)
        for k, (yy, rr) in enumerate(((yfloor+100, 9), (yfloor+125, 6))):
            off = c + sgn*(16 + k*4)
            # closed ends (bug review: open pipe ends showed culled inner faces)
            if plane == 'z': self.box(a0, a1, yy-rr, yy+rr, min(off-rr, off+rr), max(off-rr, off+rr), 299, faces='yYzZxX', block=False)
            else: self.box(min(off-rr, off+rr), max(off-rr, off+rr), yy-rr, yy+rr, a0, a1, 299, faces='yYxXzZ', block=False)
    def f_cabletrays(self, plane, c, a0, a1):
        sgn = self.side(plane, c)
        for yy in (self.y+70, self.y+110):
            d0, d1 = sorted((c, c+sgn*22))
            if plane == 'x': self.box(d0, d1, yy, yy+4, a0, a1, 923, block=False)
            else: self.box(a0, a1, yy, yy+4, d0, d1, 923, block=False)
    # --- power / technical
    def f_generator(self, x, z, o):
        """Generator set: base, long drum (stock 1164 plate), exciter, control box with glowing panel."""
        y = self.y
        L, R = 260, 55
        self.box(x-L/2-20, x+L/2+20, y, y+20, z-R-20, z+R+20, 296)
        self.box(x-L/2, x+L/2, y+20, y+20+2*R, z-R, z+R, 1164)
        self.box(x-L/2+20, x+L/2-20, y+20+2*R, y+30+2*R, z-R+10, z+R-10, 299)
        self.box(x+L/2, x+L/2+40, y+20, y+20+R*1.4, z-R*0.6, z+R*0.6, 296)
        self.screen(z-R*0.4, z+R*0.4, y+40, y+80, 'x', x+L/2+41, 1, tex=888, glow=0.3)
        self.sign(607, 'z', z-R-0.6, -1, x, y+70, 30, 30)
        self.parts.setdefault('_sounds', []).append(('generator', 'x', x, z, y+60))
        self.lamp(x, z+R+90, k=1.4, r=420) if self.h > 300 else None
    def f_transformer(self, x, z):
        y = self.y
        self.box(x-70, x+70, y, y+130, z-50, z+50, 1164)
        for dx in (-40, 0, 40): self.box(x+dx-6, x+dx+6, y+130, y+175, z-6, z+6, 299, solid=False, block=False)
        self.sign(607, 'z', z-50.6, -1, x, y+70, 32, 32)
        self.parts.setdefault('_sounds', []).append(('hum', 'x', x, z, y+60))
    def f_warnsign(self, plane, c, u):
        sgn = self.side(plane, c); self.sign(607, plane, c+sgn*0.6, sgn, u, self.y+80, 32, 32)
    def f_catwalk(self, x0, x1, z0, z1, yc):
        """Steel walkway along the hall wall (visual; reached by no stairs = no stan)."""
        self.box(x0, x1, yc-6, yc, z0, z1, 619, faces='yY', block=False)
        for u in np.arange(x0+40, x1, 160): self.box(u, u+5, self.y, yc-6, z0+5, z0+10, 299, solid=False, block=False)
        self.box(x0, x1, yc+50, yc+54, z0, z0+4, 299, solid=False, block=False)
    def f_pump(self, x, z):
        y = self.y
        self.box(x-55, x+55, y, y+20, z-55, z+55, 296)
        self.m.cyl(x, z, 40, y+20, y+120, st(1164), seg=10)
        self.occ.append(((x-40, y+20, z-40), (x+40, y+120, z+40))); self.blk.append((x-55, x+55, z-55, z+55))
        self.box(x-8, x+8, y+120, y+self.h-4, z-8, z+8, 299, solid=False, block=False)
        self.parts.setdefault('_sounds', []).append(('pump', 'y', x, z, y+60))
    def f_basin(self, x0, x1, z0, z1):
        """Sunken water channel under a stock grate (619 over 1509 water, as room 38's cistern)."""
        y = self.y
        self.m.quad((x0, y-1, z0), (x1, y-1, z0), (x1, y-1, z1), (x0, y-1, z1), st(1509), np.array([0, 1., 0]), lambda p: (p[0]*0.3, p[2]*0.3), glow=0.05)
        self.m.quad((x0, y+0.5, z0), (x1, y+0.5, z0), (x1, y+0.5, z1), (x0, y+0.5, z1), sec(619), np.array([0, 1., 0]), lambda p: (p[0]*0.82, p[2]*0.82))
    def f_serverrows(self, x0, x1, z0, z1, rows):
        for i in range(rows):
            x = x0 + 120 + i*(x1-x0-240)/max(1, rows-1)
            for zz in np.arange(z0+80, z1-80-60, 64):
                self.box(x-24, x+24, self.y, self.y+140, zz, zz+60, 888)
            self.L.append(K.Light((x+40, self.y+100, (z0+z1)/2), rgb=(0.45, 0.8, 0.55), radius=170, power=0.25, kind='screen'))
        self.lampgrid(x0, x1, z0, z1, 280, k=1.0)
    def f_workbench(self, plane, c, a0, a1):
        self.f_counter(plane, c, a0, a1)
    def f_lathe(self, x, z):
        self.box(x-70, x+70, self.y, self.y+50, z-25, z+25, 296)
        self.box(x-60, x+20, self.y+50, self.y+80, z-15, z+15, 1164)
    def f_maptable(self, x, z):
        self.box(x-110, x+110, self.y, self.y+50, z-70, z+70, 296)
        META['screens'].append(dict(room=self.r['key'], tex=888, center=[float(x), self.y+50.5, float(z)], normal=[0, 1, 0], w=200.0, h=120.0,
                                    tris=[len(self.m.t), len(self.m.t)+2], kind='geometry', note='horizontal map table screen'))
        META['fixtures'].append(dict(kind='maptable', room=self.r['key'], pos=[float(x), float(z)], top=50.0, size=[220, 140]))
        self.m.quad((x-100, self.y+50.5, z-60), (x+100, self.y+50.5, z-60), (x+100, self.y+50.5, z+60), (x-100, self.y+50.5, z+60), st(888), np.array([0, 1., 0]),
                    lambda p: ((p[0]-x)/100*32, (p[2]-z)/60*32), glow=0.35)
        self.L.append(K.Light((x, self.y+90, z), rgb=(0.55, 0.75, 0.9), radius=220, power=0.5, kind='screen'))
    def f_screens(self, plane, c, a0, a1):
        sgn = self.side(plane, c)
        n = max(1, int((a1-a0)//140))
        for i in range(n):
            u0 = a0 + i*(a1-a0)/n + 10; u1 = a0 + (i+1)*(a1-a0)/n - 10
            self.screen(u0, u1, self.y+110, self.y+200, plane, c+sgn*0.8, sgn, tex=888, glow=0.45)
    def f_cellbunks(self, south=()):
        """one bunk per cell against the outer wall; cells in `south` (rect indices) have the
        vent grating in that wall, so their bunk stands along the south wall instead."""
        for ri, (x0, x1, z0, z1) in enumerate(self.r['rects']):
            if ri < 2 or x1 - x0 < 100: continue
            if ri in south:
                xa = x0 + 45
                self.box(xa, xa+130, self.y+30, self.y+40, z0+6, z0+66, 296)
                self.box(xa+2, xa+128, self.y, self.y+30, z0+8, z0+64, 1164)
            else:
                xa = x0 + 6 if x0 < -1300 else x1 - 66
                self.box(xa, xa+60, self.y+30, self.y+40, z0+8, z0+8+130, 296)
                self.box(xa+2, xa+58, self.y, self.y+30, z0+12, z0+134, 1164)
            self.lamp((x0+x1)/2, (z0+z1)/2, size=24, k=0.75, r=200)
    def f_snowdrift(self, x, z, rx, rz):
        """Low flat snow drift (blown in through the exit grating): 8-sided, 9 high, no stan block, no occluder."""
        n = 8; c = np.array([x, self.y + 9.0, z]); ring = [np.array([x + rx*math.cos(2*math.pi*i/n), self.y + 0.6, z + rz*math.sin(2*math.pi*i/n)]) for i in range(n)]
        mid = [np.array([x + 0.55*rx*math.cos(2*math.pi*(i+0.5)/n), self.y + 6.0, z + 0.55*rz*math.sin(2*math.pi*(i+0.5)/n)]) for i in range(n)]
        uv = lambda p: (p[0]*1.6, p[2]*1.6)
        for i in range(n):
            a, b, m = ring[i], ring[(i+1) % n], mid[i]
            self.m.tri([a, m, b], [uv(a), uv(m), uv(b)], st(1264), np.array([0, 1., 0]))
            self.m.tri([m, c, mid[(i+1) % n]], [uv(m), uv(c), uv(mid[(i+1) % n])], st(1264), np.array([0, 1., 0]))
            self.m.tri([b, m, mid[(i+1) % n]], [uv(b), uv(m), uv(mid[(i+1) % n])], st(1264), np.array([0, 1., 0]))
        META['fixtures'].append(dict(kind='snowdrift', room=self.r['key'], pos=[float(x), float(z)], r=[rx, rz], top=9.0))
    def f_fancollar(self, x, z, R, depth):
        """Collar under a fixed ceiling grille (fan vent): 4 thin walls hanging from the ceiling; the wheel is Main's."""
        y1 = self.y + self.h; y0 = y1 - depth; e = R + 4
        self.box(x-e, x+e, y0, y1, z-e, z-e+3, 1164, solid=True, block=False); self.box(x-e, x+e, y0, y1, z+e-3, z+e, 1164, solid=True, block=False)
        self.box(x-e, x-e+3, y0, y1, z-e, z+e, 1164, solid=True, block=False); self.box(x+e-3, x+e, y0, y1, z-e, z+e, 1164, solid=True, block=False)
    def f_rubble(self, x, z):
        rnd = random.Random(7)
        for i in range(6):
            dx, dz, s = rnd.uniform(-60, 40), rnd.uniform(-55, 55), rnd.uniform(25, 55)
            self.box(x+dx-s/2, x+dx+s/2, self.y, self.y+s*rnd.uniform(0.5, 1.2), z+dz-s/2, z+dz+s/2, 186)
        self.box(x+40, x+75, self.y, self.y+self.h, z-75, z+75, 186)
        self.blk.append((x+40, x+600, z-80, z+80))      # collapsed beyond the rubble wall: no floor
    def lampgrid(self, x0, x1, z0, z1, step, k=1.25):
        nx = max(1, int(round((x1-x0)/step))); nz = max(1, int(round((z1-z0)/step)))
        for i in range(nx):
            for j in range(nz):
                self.lamp(x0+(i+0.5)*(x1-x0)/nx, z0+(j+0.5)*(z1-z0)/nz, k=k, r=max(380, step*1.5))
