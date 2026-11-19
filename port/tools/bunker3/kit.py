"""Bunker 3 geometry kit: stock materials, BG-style mesh primitives, baked
vertex light, stock-format vertex/DL emission.

Everything visible is built from STOCK data:
 - render states (G_SETOTHERMODE/combine/texture commands) are the compressed
   state snapshots of real Bunker 2 triangles (Facility room 12 for the WC
   fixtures), the texture command is the stock one for that texture;
 - texel densities are the measured stock values (anatomy.py);
 - vertex colours are baked from the lamps actually placed in each room,
   calibrated to the stock Bunker 2 range (ceiling 62, lit floor 255,
   neutral grey with the slight warm cast of the stock rooms: b = 0.965 r).
Winding = stock BG rule: computed normal points AWAY from the viewer."""
import math, struct, collections
import numpy as np
import bgroom as B

# ---------------------------------------------------------------- materials
def compress(st):
    """Final render state of a stock snapshot (control_v7 rule): last command of each
    class in original order, G_SETOTHERMODE_L/H keyed by shift, texture command last."""
    last = {}
    for i, (w0, w1) in enumerate(st):
        op = w0 >> 24
        key = (op, w0 & 0xffff) if op in (0xba, 0xb9) else (op,)
        last[key] = i
    keep = sorted(last.values())
    out = ([st[i] for i in keep if st[i][0] >> 24 == 0xe7] + [st[i] for i in keep if st[i][0] >> 24 not in (0xc0, 0xe7)] +
           [st[i] for i in keep if st[i][0] >> 24 == 0xc0])
    assert all((w0 >> 24) in (0xe7, 0xba, 0xb9, 0xfc, 0xbb, 0xb7, 0xb6, 0xfb, 0xc0) for w0, _ in out), [hex(a) for a, b in out]
    return tuple(out)

_MAT = {}
def _scan(level, rooms, lists=('pri',)):
    B.use(level)
    found = collections.defaultdict(collections.Counter)
    for r in rooms:
        try: d = B.decode(r)
        except Exception: continue
        for l in lists:
            if l not in d['lists']: continue
            for t in d['lists'][l]['tris']:
                if t['tex'] is None: continue
                found[t['tex']][compress(t['st'])] += 1
    B.use('sevb')
    return {k: v.most_common(1)[0][0] for k, v in found.items()}
def materials():
    if not _MAT:
        _MAT.update(_scan('ark', [12, 15]))                 # Facility washroom: WC fixtures; room 15: the vent (671 wall, 672, 673, 674)
        _MAT.update(_scan('sevb', range(1, 68)))            # Bunker 2 wins for shared ids
        for k, v in _scan('sevx', range(1, 120)).items():   # Surface 2: snow 1263/1264/1265/1267, rock 440 (basin, frost)
            if k in (440, 1263, 1264, 1265, 1267, 1366): _MAT.setdefault(k, v)
        sec = _scan('sevb', range(1, 68), ('sec',))
        for k, v in sec.items(): _MAT.setdefault(('sec', k), v)
        for k, v in _scan('ark', [15], ('sec',)).items(): _MAT.setdefault(('sec', k), v)   # 674: the Facility vent grille
    return _MAT
def mat(tex):
    M = materials()
    if tex in M: return M[tex]
    raise KeyError('no stock state for texture %d' % tex)
def mat_like(tex, like):
    """Stock state of `like` with the texture command swapped to `tex` (v7 with_tex):
    for stock textures that Bunker 2 only draws in its translucent list."""
    st = mat(like)
    w0, w1 = st[-1]; assert w0 >> 24 == 0xc0
    return tuple(st[:-1]) + ((w0, (w1 & ~0xfff) | tex),)

# texel densities (texels per BG unit), measured on stock Bunker 2 (anatomy.py)
DENS = {901: 1.38, 257: 1.105, 259: 1.30, 295: 0.80, 296: 0.85, 315: 0.89, 1383: 1.0, 1483: 0.91, 1482: 0.99,
        8: 0.9, 7: 1.0, 1137: 1.19, 254: 1.3, 299: 0.9, 1463: 1.0, 923: 0.9, 186: 0.25, 619: 0.82, 1196: 1.0,
        151: 1.0, 915: 0.9, 982: 1.0, 252: 1.0, 256: 1.0, 203: 1.0, 205: 1.0, 777: 1.0, 1509: 0.3,
        1419: 1.0, 160: 1.0, 1460: 1.0, 291: 0.6, 288: 0.6, 719: 0.6, 723: 0.6, 695: 0.6, 1420: 1.0, 1488: 1.0, 1492: 1.0}
TEXSIZE = {}
def texsize(tid):
    if tid not in TEXSIZE:
        import glob
        f = glob.glob('/workspace/ge/orig/t%05d_*.png' % tid)
        w, h = (32, 32)
        if f:
            wh = f[0].rsplit('_', 1)[1][:-4].split('x'); w, h = int(wh[0]), int(wh[1])
        TEXSIZE[tid] = (w, h)
    return TEXSIZE[tid]
def tex_of(st): return [w1 for w0, w1 in st if w0 >> 24 == 0xc0][-1] & 0xfff

# ---------------------------------------------------------------- mesh
class Mesh:
    """Triangles: dict(st=state, v=[[x,y,z,s,t]]*3 (s,t in texels), n=outward normal toward
    the viewer side, part=group, glow=emissive 0..1, lit=bool, col=base rgb multiplier)."""
    def __init__(self): self.t = []
    def tri(self, P, ST, st, front, part='static', glow=0.0, col=(1, 1, 1), lit=True, occl=True):
        P = [np.asarray(p, float) for p in P]
        n = np.cross(P[1]-P[0], P[2]-P[0]); nn = np.linalg.norm(n)
        if nn < 1e-6: return
        if np.dot(n, front) > 0: P = [P[0], P[2], P[1]]; ST = [ST[0], ST[2], ST[1]]; n = -n
        self.t.append(dict(st=st, v=[[*p, *s] for p, s in zip(P, ST)], n=-n/nn, part=part, glow=glow, col=col, lit=lit, occl=occl))
    def quad(self, p0, p1, p2, p3, st, front, uv, **kw):
        """p0..p3 in order around the quad; uv(p)->(s,t) texels. Split into 2 tris."""
        S = [uv(np.asarray(p, float)) for p in (p0, p1, p2, p3)]
        # bring s/t near zero (whole texture periods) to stay inside S10.5
        tid = tex_of(st); w, h = texsize(tid)
        ds = math.floor(min(s[0] for s in S)/w)*w; dt = math.floor(min(s[1] for s in S)/(2*h))*(2*h)
        S = [(s[0]-ds, s[1]-dt) for s in S]
        self.tri([p0, p1, p2], [S[0], S[1], S[2]], st, front, **kw)
        self.tri([p0, p2, p3], [S[0], S[2], S[3]], st, front, **kw)
    def grid_quad(self, o, u, v, lu, lv, st, front, uv, maxq=80.0, **kw):
        """Subdivided planar rectangle o + a*u + b*v, a in [0,lu], b in [0,lv] (u,v unit).
        Subdivision gives the baked light its resolution (stock walls are coarse; we keep
        cells <= maxq units, about the size of a stock wall panel)."""
        o, u, v = (np.asarray(a, float) for a in (o, u, v))
        nu = max(1, int(math.ceil(lu/maxq))); nv = max(1, int(math.ceil(lv/maxq)))
        for i in range(nu):
            for j in range(nv):
                a0, a1 = lu*i/nu, lu*(i+1)/nu; b0, b1 = lv*j/nv, lv*(j+1)/nv
                self.quad(o+a0*u+b0*v, o+a1*u+b0*v, o+a1*u+b1*v, o+a0*u+b1*v, st, front, uv, **kw)
    def box(self, x0, x1, y0, y1, z0, z1, st, dens=None, faces='xXyYzZ', maxq=400.0, **kw):
        """Closed box (viewed from outside). faces: x=-X side, X=+X, y=bottom, Y=top, z=-Z, Z=+Z."""
        d = dens or DENS.get(tex_of(st), 1.0)
        F = {
            'x': ((x0, y0, z1), (0, 0, -1), (0, 1, 0), z1-z0, y1-y0, (-1, 0, 0)),
            'X': ((x1, y0, z0), (0, 0, 1), (0, 1, 0), z1-z0, y1-y0, (1, 0, 0)),
            'z': ((x0, y0, z0), (1, 0, 0), (0, 1, 0), x1-x0, y1-y0, (0, 0, -1)),
            'Z': ((x1, y0, z1), (-1, 0, 0), (0, 1, 0), x1-x0, y1-y0, (0, 0, 1)),
            'Y': ((x0, y1, z0), (1, 0, 0), (0, 0, 1), x1-x0, z1-z0, (0, 1, 0)),
            'y': ((x0, y0, z1), (1, 0, 0), (0, 0, -1), x1-x0, z1-z0, (0, -1, 0)),
        }
        for f in faces:
            o, u, v, lu, lv, fr = F[f]
            o = np.asarray(o, float); u = np.asarray(u, float); v = np.asarray(v, float)
            uvf = (lambda o, u, v: (lambda p: (np.dot(p-o, u)*d, -np.dot(p-o, v)*d)))(o, u, v)
            self.grid_quad(o, u, v, lu, lv, st, np.asarray(fr, float), uvf, maxq=maxq, **kw)
    def cyl(self, cx, cz, r, y0, y1, st, seg=10, caps=True, dens=None, axis='y', **kw):
        """Upright cylinder (axis y) or along x/z: (cx,cz) = the two other coordinates."""
        d = dens or DENS.get(tex_of(st), 1.0)
        def P(a, h):
            c, s = math.cos(a)*r, math.sin(a)*r
            if axis == 'y': return np.array([cx+c, h, cz+s])
            if axis == 'x': return np.array([h, cx+c, cz+s])
            return np.array([cx+c, cz+s, h])
        for i in range(seg):
            a0, a1 = 2*math.pi*i/seg, 2*math.pi*(i+1)/seg; am = (a0+a1)/2
            fr = P(am, 0) - P(am, 0)*0; fr = P(am, (y0+y1)/2) - (np.array([cx, (y0+y1)/2, cz]) if axis == 'y' else np.array([(y0+y1)/2, cx, cz]) if axis == 'x' else np.array([cx, cz, (y0+y1)/2]))
            L = 2*math.pi*r
            uv = lambda p, a0=a0, a1=a1: None
            S = [(a0*r*d, 0), (a1*r*d, 0), (a1*r*d, -(y1-y0)*d), (a0*r*d, -(y1-y0)*d)]
            Pq = [P(a0, y0), P(a1, y0), P(a1, y1), P(a0, y1)]
            self.tri([Pq[0], Pq[1], Pq[2]], [S[0], S[1], S[2]], st, fr, **kw)
            self.tri([Pq[0], Pq[2], Pq[3]], [S[0], S[2], S[3]], st, fr, **kw)
            if caps:
                for h, sg in ((y1, 1), (y0, -1)):
                    c = np.array([cx, h, cz]) if axis == 'y' else np.array([h, cx, cz]) if axis == 'x' else np.array([cx, cz, h])
                    ax = {'y': np.array([0, 1, 0]), 'x': np.array([1, 0, 0]), 'z': np.array([0, 0, 1])}[axis]*sg
                    self.tri([c, P(a0, h), P(a1, h)], [(0, 0), (r*d*math.cos(a0), r*d*math.sin(a0)), (r*d*math.cos(a1), r*d*math.sin(a1))], st, ax, **kw)

# ---------------------------------------------------------------- light bake
class Light:
    def __init__(self, pos, rgb=(1.0, 1.0, 0.965), radius=420.0, power=1.0, kind='lamp'):
        self.p = np.asarray(pos, float); self.rgb = np.asarray(rgb, float); self.r = radius; self.k = power; self.kind = kind
AMB_LIT = 70/255.0      # stock: ceiling / unlit side of a lit corridor
AMB_DARK = 36/255.0     # stock: dark rooms (63, 64)
def ray_box(o, d, lo, hi, tmax):
    """Slab test, returns True if the segment o + t d, 0<t<tmax hits the box."""
    t0, t1 = 1e-3, tmax - 1e-3
    for k in range(3):
        if abs(d[k]) < 1e-12:
            if o[k] < lo[k] or o[k] > hi[k]: return False
            continue
        a = (lo[k]-o[k])/d[k]; b = (hi[k]-o[k])/d[k]
        if a > b: a, b = b, a
        t0 = max(t0, a); t1 = min(t1, b)
        if t0 > t1: return False
    return True
_HEMI = None
def hemi(n=12):
    global _HEMI
    if _HEMI is None:
        rng = np.random.default_rng(7); v = rng.normal(size=(400, 3)); v /= np.linalg.norm(v, axis=1)[:, None]; _HEMI = v
    return _HEMI
def bake(mesh, lights, occluders, amb=AMB_LIT, ao_boxes=None, ao_dist=60.0, gain=1.0):
    """Vertex colour = base * (amb*ao + sum lambert*falloff*shadow) (+ glow).
    occluders: list of (lo, hi) boxes (furniture, machines) that cast shadows;
    ao_boxes: boxes + room shell slabs used for the corner/under-furniture darkening."""
    cache = {}
    H = hemi()
    for t in mesh.t:
        n = t['n']
        for v in t['v']:
            p = np.asarray(v[:3], float)
            key = (round(p[0], 1), round(p[1], 1), round(p[2], 1), round(n[0], 2), round(n[1], 2), round(n[2], 2), t['glow'] > 0, t['lit'])
            if key in cache: v[5:9] = cache[key]; continue
            if not t['lit']:
                c = np.ones(3)*t['glow'] if t['glow'] > 0 else np.ones(3)
            else:
                q = p + n*1.5
                # ambient occlusion (corners, under furniture): fraction of short hemisphere rays blocked
                ao = 1.0
                if ao_boxes:
                    dirs = H[(H @ n) > 0.15][:48]; hit = 0
                    for d in dirs:
                        for lo, hi in ao_boxes:
                            if ray_box(q, d, lo, hi, ao_dist): hit += 1; break
                    ao = 1.0 - 0.55*hit/max(1, len(dirs))
                c = np.ones(3)*amb*ao
                for L in lights:
                    d = L.p - q; dist = np.linalg.norm(d)
                    if dist < 1e-6 or dist > L.r: continue
                    d /= dist
                    lam = float(np.dot(d, n))
                    if lam <= 0: continue
                    if t['occl'] and any(ray_box(q, d, lo, hi, dist) for lo, hi in occluders): continue
                    fall = (1 - dist/L.r)**1.5
                    c = c + L.rgb*L.k*lam*fall
                c = c*gain + t['glow']
            c = np.clip(c*np.asarray(t['col'], float), 0, 1)
            rgba = [int(round(c[0]*255)), int(round(c[1]*255)), int(round(min(c[2], c[0]*0.965 if t['glow'] == 0 else c[2])*255)), 255]
            cache[key] = rgba; v[5:9] = rgba
    for t in mesh.t:
        for v in t['v']:
            if len(v) < 9: v.extend([255, 255, 255, 255])

# ---------------------------------------------------------------- emission (stock DL format)
def cmd(a, b): return struct.pack('>II', a & 0xffffffff, b & 0xffffffff)
def material_bytes(st): return b''.join(cmd(a, b) for a, b in st)
def local(v, org):
    return (int(round(v[0]-org[0])), int(round(v[1]-org[1])), int(round(v[2]-org[2])),
            int(round(v[3]*32)), int(round(v[4]*32)), *[max(0, min(255, int(c))) for c in v[5:9]])
def emit(tris, org, vbuf, start_state=None):
    """Batch triangles by render state into 16-vertex G_VTX loads + G_TRI4 (control_v7 emit_groups)."""
    dl = bytearray(); cur = start_state; ntri = 0
    groups = collections.OrderedDict()
    for t in tris: groups.setdefault(t['st'], []).append(t)
    for st, ts in groups.items():
        if st != cur: dl += material_bytes(st); cur = st
        i = 0
        while i < len(ts):
            batch = []; bt = []
            while i < len(ts):
                tv = ts[i]['v']   # wrap-preserving UV shift (multiples of 256 texels) so s10.5 texture coords stay in range
                su = math.floor(min(v[3] for v in tv)/256.0)*256.0; sv = math.floor(min(v[4] for v in tv)/256.0)*256.0
                lv = [local([v[0], v[1], v[2], v[3]-su, v[4]-sv, *v[5:]], org) for v in tv]
                if len(set(lv)) < 3: i += 1; continue
                need = [v for v in dict.fromkeys(lv) if v not in batch]
                if len(batch) + len(need) > 16: break
                batch += need; bt.append([batch.index(v) for v in lv]); i += 1
            if not batch: continue
            base = len(vbuf); vbuf.extend(batch)
            dl += cmd(0x04000000 | ((len(batch)-1) << 20) | (len(batch)*16), 0x0e000000 + base*16)
            for j in range(0, len(bt), 4):
                w0 = 0xb1000000; w1 = 0
                for k, (a, b, c) in enumerate(bt[j:j+4]):
                    w1 |= ((a << 4) | b) << (k*8); w0 |= c << (k*4)
                dl += cmd(w0, w1); ntri += len(bt[j:j+4])
    return dl, ntri, cur
def vtx_bytes(vs): return b''.join(struct.pack('>hhhHhh4B', v[0], v[1], v[2], 0, v[3], v[4], *v[5:9]) for v in vs)
