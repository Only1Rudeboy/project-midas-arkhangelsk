"""Offline software rasteriser for design self-checks (no game, no GPU).
Same conventions as control_v13/render.py: stock BG winding (computed normal
points AWAY from the viewer = front face), texture * vertex colour, point
sampled, z-buffer. Textures: stock ROM images decoded by
/workspace/ge/extract_textures.py (upright PNGs in /workspace/ge/orig)."""
import math, glob
import numpy as np
from PIL import Image
TEXDIR = '/workspace/ge/orig'
_TEX = {}
def tex(tid):
    if tid not in _TEX:
        f = glob.glob('%s/t%05d_*.png' % (TEXDIR, tid)) if tid is not None else []
        _TEX[tid] = np.asarray(Image.open(f[0]).convert('RGB')) if f else np.full((8, 8, 3), 170, np.uint8)
    return _TEX[tid]

class Cam:
    def __init__(self, eye, at, W=900, H=650, fovy=60, ortho=None, up=(0, 1, 0)):
        self.e = np.array(eye, float); f = np.array(at, float) - self.e; f /= np.linalg.norm(f)
        r = np.cross(f, up); r /= np.linalg.norm(r); u = np.cross(r, f)
        self.f, self.r, self.u = f, r, u; self.W, self.H = W, H
        self.k = (H/2)/math.tan(math.radians(fovy)/2); self.ortho = ortho
    def proj(self, p):
        d = np.asarray(p, float) - self.e
        x, y, z = d @ self.r, d @ self.u, d @ self.f
        if self.ortho: return np.stack([self.W/2 + x*self.ortho, self.H/2 - y*self.ortho, z], -1)
        return np.stack([self.W/2 + x*self.k/z, self.H/2 - y*self.k/z, z], -1)

def render(cam, tris, gain=1.6, bg=(18, 18, 22), cull=True, tint=None, zbuf=None, retz=False):
    """tris: iterable of (tex_id, mirror_t, [(x,y,z,s,t,r,g,b)]*3) with s,t in texels.
    tint: optional dict id(tri)->rgb multiplier (debug highlighting)."""
    img = np.zeros((cam.H, cam.W, 3), float); img[:] = bg; zb = np.full((cam.H, cam.W), np.inf) if zbuf is None else zbuf.copy()
    def near_clip(tri, zn=2.0):
        A = [np.array(p[:8], float) for p in tri]
        dz = [np.dot(a[:3] - cam.e, cam.f) - zn for a in A]
        if min(dz) >= 0: return [tri]
        if max(dz) < 0: return []
        out = []
        for i in range(3):
            a, b = A[i], A[(i+1) % 3]; da, db = dz[i], dz[(i+1) % 3]
            if da >= 0: out.append(a)
            if (da >= 0) != (db >= 0): out.append(a + (b-a)*(da/(da-db)))
        return [[tuple(out[0]), tuple(out[k]), tuple(out[k+1])] for k in range(1, len(out)-1)]
    expanded = []
    for item in tris:
        if cam.ortho: expanded.append(item); continue
        for tri in near_clip(item[2]): expanded.append((item[0], item[1], tri) + tuple(item[3:4]))
    for item in expanded:
        tid, mir, tri = item[:3]; hl = item[3] if len(item) > 3 else None
        P = np.array([p[:3] for p in tri], float)
        if cull:
            n = np.cross(P[1] - P[0], P[2] - P[0])
            view = P[0] - cam.e if not cam.ortho else cam.f
            if np.dot(n, view) <= 0: continue
        S = cam.proj(P)
        if not cam.ortho and np.any(S[:, 2] < 1.0): continue
        if cam.ortho and S[:, 2].max() <= 0: continue
        x0, x1 = int(max(0, math.floor(S[:, 0].min()))), int(min(cam.W - 1, math.ceil(S[:, 0].max())))
        y0, y1 = int(max(0, math.floor(S[:, 1].min()))), int(min(cam.H - 1, math.ceil(S[:, 1].max())))
        if x0 > x1 or y0 > y1: continue
        ys, xs = np.mgrid[y0:y1+1, x0:x1+1]; px = xs + 0.5; py = ys + 0.5
        (ax, ay, az), (bx, by, bz), (cx, cy, cz) = S
        d = (by - cy)*(ax - cx) + (cx - bx)*(ay - cy)
        if abs(d) < 1e-9: continue
        l0 = ((by - cy)*(px - cx) + (cx - bx)*(py - cy))/d; l1 = ((cy - ay)*(px - cx) + (ax - cx)*(py - cy))/d; l2 = 1 - l0 - l1
        m = (l0 >= -1e-6) & (l1 >= -1e-6) & (l2 >= -1e-6)
        if not m.any(): continue
        if cam.ortho: w0, w1, w2 = l0, l1, l2; z = l0*az + l1*bz + l2*cz
        else:
            iz = l0/az + l1/bz + l2/cz; z = 1/iz; w0, w1, w2 = l0/az*z, l1/bz*z, l2/cz*z
        zz = zb[y0:y1+1, x0:x1+1]; m &= z < zz
        if cam.ortho: m &= z > 0
        if not m.any(): continue
        col = np.array([p[5:8] for p in tri], float)
        shade = (w0[..., None]*col[0] + w1[..., None]*col[1] + w2[..., None]*col[2])/255.0
        T = tex(tid); th, tw = T.shape[:2]
        st = np.array([[p[3], p[4]] for p in tri], float)
        s = w0*st[0, 0] + w1*st[1, 0] + w2*st[2, 0]; t = w0*st[0, 1] + w1*st[1, 1] + w2*st[2, 1]
        si = np.floor(s).astype(int) % tw; ti = np.floor(t).astype(int)
        if mir: ti = np.where((ti // th) % 2 == 0, ti % th, th - 1 - (ti % th))
        else: ti = ti % th
        c = T[ti, si].astype(float)*shade
        if hl is not None: c = c*0.4 + np.array(hl, float)*0.6*shade.mean(-1, keepdims=True)*2
        sub = img[y0:y1+1, x0:x1+1]; sub[m] = np.clip(c[m]*gain, 0, 255); zz[m] = z[m]
    if retz: return img, zb
    return Image.fromarray(img.astype(np.uint8))

def stock_tris(room_dec, lists=('pri', 'sec')):
    out = []
    for l in lists:
        if l not in room_dec['lists']: continue
        for t in room_dec['lists'][l]['tris']:
            c0 = [(w0, w1) for w0, w1 in t['st'] if w0 >> 24 == 0xc0]
            mir = bool(c0[-1][0] & (1 << 20)) if c0 else False
            out.append((t['tex'], mir, [(p[0], p[1], p[2], p[3]/32, p[4]/32, p[5], p[6], p[7]) for p in t['v']], None, t))
    return out
