# Generates port/src/port_trainpatch_geo.h : room-54 (green car) interior
import struct, math, sys
sys.path.insert(0, '/workspace/ge/train/v1/work')
from bgx import room
RP = (-2723, 197, -21)
pos, vs, dl, sec = room(54)
assert tuple(int(x) for x in pos) == RP and len(vs) == 748
NV0 = len(vs)

# ---- interior volumes (world) ----
XD, XG, XE = -2503, -2531, -2946       # door plane, gangway/car end wall, rear wall
ZGN, ZGP = -39, -20                     # gangway width (= door portal / stan)
ZN, ZP = -56, -3                        # car inner walls
YF, YGC, YC, YT = 25, 62, 66, 104       # floor, gangway ceiling, car ceiling, bay top
XB1, XB2 = -2607, -2849                 # bay (open roof) ends
BOXZN, BOXZP, BOXX1, BOXX2 = -70, 12, -2605, -2851
vols = [((XG, XD + 3), (YF, YGC), (ZGN, ZGP)),       # gangway, through door plane
        ((XE, XG), (YF, YC), (ZN, ZP)),
        ((XB2, XB1), (YC, 400), (ZN, ZP))]

def tri_aabb(tri, box, shrink=0.5):
    c = [(box[i][0] + box[i][1]) / 2 for i in range(3)]
    h = [(box[i][1] - box[i][0]) / 2 - shrink for i in range(3)]
    v = [[p[i] - c[i] for i in range(3)] for p in tri]
    e = [[v[(k + 1) % 3][i] - v[k][i] for i in range(3)] for k in range(3)]
    def sep(ax):
        if all(abs(a) < 1e-9 for a in ax): return False
        p = [sum(vv[i] * ax[i] for i in range(3)) for vv in v]
        r = sum(h[i] * abs(ax[i]) for i in range(3))
        return min(p) > r or max(p) < -r
    for i in range(3):
        ax = [0, 0, 0]; ax[i] = 1
        if sep(ax): return False
    n = [e[0][1] * e[1][2] - e[0][2] * e[1][1], e[0][2] * e[1][0] - e[0][0] * e[1][2], e[0][0] * e[1][1] - e[0][1] * e[1][0]]
    if sep(n): return False
    for i in range(3):
        for k in range(3):
            u = [0, 0, 0]; u[i] = 1
            ax = [u[1] * e[k][2] - u[2] * e[k][1], u[2] * e[k][0] - u[0] * e[k][2], u[0] * e[k][1] - u[1] * e[k][0]]
            if sep(ax): return False
    return True

def W(k): v = vs[k]; return (v[0] + RP[0], v[1] + RP[1], v[2] + RP[2])

def scan(d):
    """yield (cmdoff, slot, w0, w1, tex, (a,b,c)) for every tri"""
    vb = [None] * 16; tex = None
    for i in range(0, len(d), 8):
        w0, w1 = struct.unpack('>II', d[i:i + 8]); op = w0 >> 24
        if op == 0x04:
            n = ((w0 >> 20) & 0xf) + 1; idx = (w0 >> 16) & 0xf; off = (w1 & 0xffffff) // 16
            for k in range(n): vb[idx + k] = off + k
        elif op == 0xc0: tex = w1 & 0xffff
        elif op == 0xbf:
            yield (i, 0, w0, w1, tex, (vb[((w1 >> 16) & 0xff) // 10], vb[((w1 >> 8) & 0xff) // 10], vb[(w1 & 0xff) // 10]))
        elif op == 0xb1:
            for k in range(4):
                x = (w1 >> (k * 8 + 4)) & 15; y = (w1 >> (k * 8)) & 15; z = (w0 >> (k * 4)) & 15
                if x == 0 and y == 0 and z == 0: continue
                yield (i, k, w0, w1, tex, (vb[x], vb[y], vb[z]))
        elif op == 0xb8: break

removed = []; boxtoptex = {}
for which, d in (('pri', dl), ('sec', sec)):
    for off, slot, w0, w1, tex, (a, b, c) in scan(d):
        T = [W(a), W(b), W(c)]
        e1 = [T[1][i] - T[0][i] for i in range(3)]; e2 = [T[2][i] - T[0][i] for i in range(3)]
        n = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
        L = math.sqrt(sum(x * x for x in n)) or 1
        ny = -n[1] / L       # front-face normal = -(cross)  (GE winding)
        why = None
        if all(BOXX2 - 0.5 <= p[0] <= BOXX1 + 0.5 and p[1] >= YC + 0.5 and BOXZN - 0.5 <= p[2] <= BOXZP + 0.5 for p in T) and ny > 0.5:
            why = 'roof'; boxtoptex[tex] = boxtoptex.get(tex, 0) + 1
        elif any(tri_aabb(T, v) for v in vols):
            why = 'vol'
        if why:
            removed.append((which, off, slot, w0, w1, tex, why, T))
print('removed', len(removed), 'roof tex', {hex(k): v for k, v in boxtoptex.items()})
for r in removed: print(r[0], r[1] // 8, r[2], hex(r[5]), r[6], [tuple(int(x) for x in p) for p in r[7]])

# ---- new geometry ----
def light(x, y, z):
    bay = max(0.0, 1 - max(0, abs(x - (XB1 + XB2) / 2) - 100) / 140.0)
    v = 105 + 95 * bay + (y - YF) * (0.8 if bay > 0.5 else 0.25)
    return max(60, min(235, int(v)))

DENS = {0x595: (110, 110), 0x434: (55, 76), 0x101: (60, 60), 0x598: (51, 67), 0xc5: (42, 27)}
quads = []   # (tex, [4 pts], normal, (u-axis, v-axis))
def quad(tex, p, nrm):
    quads.append((tex, p, nrm))

def seg(a, b, step):
    n = max(1, int(math.ceil(abs(b - a) / step))); return [a + (b - a) * i / n for i in range(n + 1)]

# floor (normal +y): gangway + car
def floor(x0, x1, z0, z1):
    xs = seg(x0, x1, 28); zs = seg(z0, z1, 28)
    for i in range(len(xs) - 1):
        for j in range(len(zs) - 1):
            quad(0x595, [(xs[i], YF, zs[j]), (xs[i + 1], YF, zs[j]), (xs[i + 1], YF, zs[j + 1]), (xs[i], YF, zs[j + 1])], (0, 1, 0))
floor(XD, XG, ZGN, ZGP); floor(XG, XE, ZN, ZP)
# ceilings (normal -y)
def ceil(x0, x1, z0, z1, y):
    xs = seg(x0, x1, 30); zs = seg(z0, z1, 30)
    for i in range(len(xs) - 1):
        for j in range(len(zs) - 1):
            quad(0x101, [(xs[i], y, zs[j]), (xs[i + 1], y, zs[j]), (xs[i + 1], y, zs[j + 1]), (xs[i], y, zs[j + 1])], (0, -1, 0))
ceil(XD, XG, ZGN, ZGP, YGC); ceil(XG, XB1, ZN, ZP, YC); ceil(XB2, XE, ZN, ZP, YC)
# walls along x at z = const (normal +-z)
def wallz(z, x0, x1, y0, y1, nz, tex=0x434):
    xs = seg(x0, x1, 18.5); ys = seg(y0, y1, 26)
    for i in range(len(xs) - 1):
        for j in range(len(ys) - 1):
            quad(tex, [(xs[i], ys[j], z), (xs[i + 1], ys[j], z), (xs[i + 1], ys[j + 1], z), (xs[i], ys[j + 1], z)], (0, 0, nz))
def wallx(x, z0, z1, y0, y1, nx, tex=0x434):
    zs = seg(z0, z1, 18.5); ys = seg(y0, y1, 26)
    for i in range(len(zs) - 1):
        for j in range(len(ys) - 1):
            quad(tex, [(x, ys[j], zs[i]), (x, ys[j], zs[i + 1]), (x, ys[j + 1], zs[i + 1]), (x, ys[j + 1], zs[i])], (nx, 0, 0))
# gangway side walls
wallz(ZGN, XD, XG, YF, YGC, +1); wallz(ZGP, XD, XG, YF, YGC, -1)
# car end wall at XG (faces -x, into car) with door hole ZGN..ZGP, YF..YGC
wallx(XG, ZN, ZGN, YF, YC, -1); wallx(XG, ZGP, ZP, YF, YC, -1); wallx(XG, ZGN, ZGP, YGC, YC, -1)
# rear end wall (faces +x)  -> closed, no passage to the loco
wallx(XE, ZN, ZP, YF, YC, +1)
# long walls, lower band 0x598 panels + upper 0x434
for x0, x1 in ((XG, XE),):
    wallz(ZN, x0, x1, YF, 40, +1, 0x598); wallz(ZP, x0, x1, YF, 40, -1, 0x598)
    wallz(ZN, x0, x1, 40, YC, +1); wallz(ZP, x0, x1, 40, YC, -1)
# bay: walls up to YT, ends between YC..YT
wallz(ZN, XB1, XB2, YC, YT, +1); wallz(ZP, XB1, XB2, YC, YT, -1)
wallx(XB1, ZN, ZP, YC, YT, -1); wallx(XB2, ZN, ZP, YC, YT, +1)
# rim tops at YT (normal +y): out to the raised-box edges
RIMTEX = max(boxtoptex, key=boxtoptex.get) if boxtoptex else 0x434
DENS.setdefault(RIMTEX, (55, 55))
def rim(x0, x1, z0, z1):
    xs = seg(x0, x1, 30)
    for i in range(len(xs) - 1):
        quads.append((RIMTEX, [(xs[i], YT, z0), (xs[i + 1], YT, z0), (xs[i + 1], YT, z1), (xs[i], YT, z1)], (0, 1, 0)))
rim(BOXX1, BOXX2, BOXZN, ZN); rim(BOXX1, BOXX2, ZP, BOXZP)
rim(BOXX1, XB1, ZN, ZP); rim(XB2, BOXX2, ZN, ZP)

# ---- emit verts + DL ----
verts = []; groups = {}
for tex, p, nrm in quads:
    # winding: front-face normal must equal -(b-a)x(c-a)
    a, b, c = p[0], p[1], p[2]
    e1 = [b[i] - a[i] for i in range(3)]; e2 = [c[i] - a[i] for i in range(3)]
    cr = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
    if sum(cr[i] * nrm[i] for i in range(3)) > 0: p = p[::-1]
    groups.setdefault(tex, []).append((p, nrm))

def st(tex, P, nrm):
    du, dv = DENS[tex]
    out = []
    for (x, y, z) in P:
        if nrm[1] != 0: u, v = x * du, z * dv
        elif nrm[0] != 0: u, v = z * du, y * dv
        else: u, v = x * du, y * dv
        out.append([u, v])
    # shift into s16 range by a multiple of 4096 (period-safe for <=128px)
    for k in range(2):
        m = min(o[k] for o in out); sh = math.floor(m / 4096.0) * 4096
        for o in out: o[k] = int(round(o[k] - sh))
    assert all(-32768 <= o[k] <= 32767 for o in out for k in range(2))
    return out

order = sorted(groups)
dlw = []
def cmd(a, b): dlw.append((a & 0xffffffff, b & 0xffffffff))
# prologue copied from room 52's primary DL
for a, b in [(0xe7000000, 0), (0xba001402, 0x00100000), (0xb900031d, 0x0c182078), (0xfc26a004, 0x1f1093ff),
             (0xba001001, 0x00010000), (0xbb002801, 0xffffffff), (0xba001102, 0), (0xba000c02, 0x2000),
             (0xb7000000, 0x2000), (0xfb000000, 0xff)]:
    cmd(a, b)
for tex in order:
    if tex == 0x595: cmd(0xe7000000, 0); cmd(0xfc26a004, 0x1ffc93fc)
    else: cmd(0xe7000000, 0); cmd(0xfc26a004, 0x1f1093ff)
    cmd(0xc0080002, tex)
    qs = groups[tex]
    for qi in range(0, len(qs), 4):
        chunk = qs[qi:qi + 4]
        base = NV0 + len(verts)
        for P, nrm in chunk:
            S = st(tex, P, nrm)
            for (x, y, z), (s, t) in zip(P, S):
                L = light(x, y, z)
                verts.append((int(round(x - RP[0])), int(round(y - RP[1])), int(round(z - RP[2])), 0, s, t, L, L, L, 255))
        n = len(chunk) * 4
        cmd(0x04000000 | ((n - 1) << 20) | (0 << 16) | (n * 16), 0x0e000000 | (base * 16))
        tris = []
        for k in range(len(chunk)):
            b = 4 * k; tris += [(b, b + 1, b + 2), (b, b + 2, b + 3)]
        for ti in range(0, len(tris), 4):
            w0 = 0xb1000000; w1 = 0
            for s, (x, y, z) in enumerate(tris[ti:ti + 4]):
                w1 |= (x << (s * 8 + 4)) | (y << (s * 8)); w0 |= z << (s * 4)
            cmd(w0, w1)
print('quads', len(quads), 'verts', len(verts), 'dl cmds', len(dlw))

# ---- stan tiles (triangles, world coords), local ids 0.. ; link = ('t',i) / ('ext85') / None
rects = [((XD, ZGN), (XG, ZGP)), ((XG, ZGN), (XE, ZGP)), ((XG, ZN), (XE, ZGN)), ((XG, ZGP), (XE, ZP))]
# Build triangles; ensure same orientation as tile 85: cross_xz < 0  (x*z' - z*x')
stan = []
def addtri(a, b, c):
    cr = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    if cr > 0: b, c = c, b
    stan.append([a, b, c])
# gangway split (rect0): add vertices at shared x positions so edges match exactly
G = [(XD, ZGN), (XD, ZGP), (XG, ZGP), (XG, ZGN)]
addtri(G[0], G[1], G[2]); addtri(G[0], G[2], G[3])
# car: centre strip C, north N, south S, each split into two triangles; shared edges at z=ZGN/ZGP spanning XG..XE
for (x0, z0), (x1, z1) in rects[1:]:
    q = [(x0, z0), (x0, z1), (x1, z1), (x1, z0)]
    addtri(q[0], q[1], q[2]); addtri(q[0], q[2], q[3])
# compute links by shared edges
def key(a, b): return tuple(sorted([a, b]))
edges = {}
for ti, t in enumerate(stan):
    for k in range(3): edges.setdefault(key(t[k], t[(k + 1) % 3]), []).append((ti, k))
links = [[None] * 3 for _ in stan]
for e, L in edges.items():
    if len(L) == 2:
        (a, ka), (b, kb) = L; links[a][ka] = b; links[b][kb] = a
# door edge to tile 85: edge (XD,ZGN)-(XD,ZGP)
door_edge = None
for ti, t in enumerate(stan):
    for k in range(3):
        if key(t[k], t[(k + 1) % 3]) == key((XD, ZGN), (XD, ZGP)): links[ti][k] = -85; door_edge = (ti, k)
assert door_edge
# centre-strip edges against N/S strips are not shared geometrically per triangle? check
unl = [(ti, k) for ti in range(len(stan)) for k in range(3) if links[ti][k] is None]
print('stan tris', len(stan), 'unlinked edges', len(unl))

# also: centre strip C long edges (z=ZGN / ZGP from XG..XE) are shared with N/S as full edges -> linked above.
# gangway->car: edge (XG,ZGN)-(XG,ZGP) shared with C's front edge -> linked.

with open('/workspace/train_wt/port/src/port_trainpatch_geo.h', 'w') as f:
    f.write('/* GENERATED by gen_r54.py - Train v1 green car (room 54) interior. Do not edit. */\n')
    f.write('#define TP_R54_NV0 %d\n#define TP_R54_NVTX %d\n#define TP_R54_NDL %d\n#define TP_R54_NREM %d\n#define TP_R54_NSTAN %d\n' % (NV0, len(verts), len(dlw), len(removed), len(stan)))
    f.write('static const s16 kTpR54Vtx[TP_R54_NVTX][8] = { /* x y z flag s t (rgb packed) */\n')
    for v in verts:
        f.write('  {%d,%d,%d,%d,%d,%d,%d,%d},\n' % (v[0], v[1], v[2], v[3], v[4], v[5], (v[6] << 8) | v[7], (v[8] << 8) | v[9]))
    f.write('};\n')
    f.write('static const u32 kTpR54Dl[TP_R54_NDL][2] = {\n')
    for a, b in dlw: f.write('  {0x%08x,0x%08x},\n' % (a, b))
    f.write('};\n')
    if not removed:
        f.write('/* (no ROM triangles removed: NREM = 0) */\n')
    else:
      f.write('/* removed original tris: {secondary, cmd byte offset, slot, w0, w1} */\n')
      f.write('static const u32 kTpR54Rem[TP_R54_NREM][5] = {\n')
      for r in removed: f.write('  {%d,%d,%d,0x%08x,0x%08x}, /* %s tex %#x */\n' % (r[0] == 'sec', r[1], r[2], r[3], r[4], r[6], r[5]))
      f.write('};\n')
    f.write('/* stan tris: x0 z0 x1 z1 x2 z2 link0 link1 link2 (-1 none, -85 = ROM tile 85, else local idx) */\n')
    f.write('static const s16 kTpR54Stan[TP_R54_NSTAN][9] = {\n')
    for t, L in zip(stan, links):
        f.write('  {%d,%d,%d,%d,%d,%d,%d,%d,%d},\n' % (t[0][0], t[0][1], t[1][0], t[1][1], t[2][0], t[2][1], *[(-1 if l is None else l) for l in L]))
    f.write('};\n')
    f.write('#define TP_R54_DOOR_TILE %d\n#define TP_R54_DOOR_EDGE %d\n' % door_edge)
print('ok')
