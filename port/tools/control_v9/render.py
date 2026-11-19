#!/usr/bin/env python3
"""control_v9 offline preview renderer (no game, no GPU): draws room 93 from the
generated port_controlpatch_geo.h (the real vertex/DL streams the game loads),
poses the moving parts like the runtime (cpAnimPose) and adds the stock roof
gun (model 98) from gunmodel.py. Textures: decoded stock BG images
(<texdir>/<id>.raw = "w h fmt\\n" + RGBA). Software z-buffer, back faces culled
like the BG (G_CULL_BACK), texture * vertex colour, point sampled.

usage: render.py <texdir> <outdir>
"""
import re, sys, math, struct
from pathlib import Path
import numpy as np
from PIL import Image
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import gunmodel as GM
H = (HERE.parents[1]/'src'/'port_controlpatch_geo.h').read_text()
ORIGIN = (-1358, 153, -17)
def carr(name):
    body = re.search(r'static const u8 %s\[\] = \{(.*?)\};' % name, H, re.S).group(1)
    return bytes(int(x, 16) for x in re.findall(r'0x([0-9a-f]{2})', body))
VB = carr('kCp93Vtx'); DL = carr('kCp93Dl')
VTX = [list(struct.unpack_from('>hhhHhh4B', VB, i)) for i in range(0, len(VB), 16)]
def define(n): return int(re.search(r'#define %s (\d+)' % n, H).group(1))
ANIM = [tuple(float(x) for x in m.groups()) for m in re.finditer(r'\{(\d+),(\d+),0,(-?\d+),(-?\d+),(-?\d+),(-?[\d.]+)f,(-?[\d.]+)f\}', re.search(r'kCpAnimVtx\[CP_NANIMVTX\] = \{(.*?)\};', H, re.S).group(1))]
PIV = [tuple(float(v) for v in m.groups()) for m in re.finditer(r'\{(-?[\d.]+)f,(-?[\d.]+)f\}', re.search(r'kCpAnimPivot\[CP_NGRP\]\[2\] = \{(.*?)\};\n', H, re.S).group(1))]
G = {n.lower(): define('CP_G_' + n) for n in ('FAN0', 'FAN1', 'LEAF_W', 'LEAF_E', 'BOLTS', 'CARRIAGE', 'RAM_STAGE2', 'BEACON_LENS')}
GUN_DROP = define('CP_GUN_DROP'); BOLT = define('CP_BOLT_TRAVEL')
SEQ = dict(bolts=(0, 30), leaf_e=(30, 96), leaf_w=(48, 114), lower=(114, 234))
def sm(t): t = max(0.0, min(1.0, t)); return t*t*(3 - 2*t)
def seq(tick):
    ph = lambda k: sm((tick - SEQ[k][0])/(SEQ[k][1] - SEQ[k][0]))
    return dict(bolt=BOLT*ph('bolts'), phiW=90*ph('leaf_w'), phiE=90*ph('leaf_e'), carr=-int(math.floor(GUN_DROP*ph('lower') + 0.5)))
def rnd(x): return int(x + 0.5) if x >= 0 else -int(-x + 0.5)
def posed_vtx(P, fan_deg=0.0, lens=1.0):
    V = [list(v) for v in VTX]
    for idx, grp, rx, ry, rz, fx, fy in ANIM:
        idx = int(idx); grp = int(grp); x, y = fx, fy; a = 0.0
        if grp == G['bolts']: x -= P['bolt']
        if grp in (G['leaf_w'], G['bolts']): a = math.radians(P['phiW'])
        if grp == G['leaf_e']: a = -math.radians(P['phiE'])
        if grp == G['fan0']: a = math.radians(fan_deg)
        if grp == G['fan1']: a = math.radians(fan_deg + 36)
        if a:
            px, py = PIV[grp]; c, s = math.cos(a), math.sin(a)
            x, y = px + (x - px)*c - (y - py)*s, py + (x - px)*s + (y - py)*c
        if grp == G['carriage']: y += P['carr']
        if grp == G['ram_stage2']: y += P['carr']/2
        V[idx][0], V[idx][1] = rnd(x), rnd(y)
        if grp == G['beacon_lens']: V[idx][6:9] = [int(c*lens) for c in VTX[idx][6:9]]
    return V
def triangles(V):
    """(tex, mirror_t, [(x,y,z,s,t,r,g,b)]x3) world (authored) coordinates."""
    out = []; tex = 0; mir = False; cache = [0]*16
    for off in range(0, len(DL), 8):
        w0, w1 = struct.unpack_from('>II', DL, off); op = w0 >> 24
        if op == 0xc0: tex = w1 & 0xfff; mir = bool(w0 & (1 << 20))
        elif op == 0x04:
            n = ((w0 >> 20) & 15) + 1; base = (w1 & 0xffffff)//16; cache[:n] = range(base, base + n)
        elif op == 0xb1:
            for k in range(4):
                a, b, c = (w1 >> (k*8+4)) & 15, (w1 >> (k*8)) & 15, (w0 >> (k*4)) & 15
                if a == b == c == 0: continue
                out.append((tex, mir, [(V[cache[i]][0] + ORIGIN[0], V[cache[i]][1] + ORIGIN[1], V[cache[i]][2] + ORIGIN[2], V[cache[i]][4]/32, V[cache[i]][5]/32, *V[cache[i]][6:9]) for i in (a, b, c)]))
        elif op == 0xb8: break
    return out
TEX = {}
def tex(texdir, tid):
    if tid not in TEX:
        p = Path(texdir)/('%d.raw' % tid)
        if not p.exists(): TEX[tid] = np.full((8, 8, 3), 200, np.uint8); return TEX[tid]
        b = p.read_bytes(); nl = b.index(b'\n'); w, h, _ = b[:nl].split(); w, h = int(w), int(h)
        TEX[tid] = np.frombuffer(b[nl+1:nl+1+w*h*4], np.uint8).reshape(h, w, 4)[:, :, :3].copy()
    return TEX[tid]
MEAN = {}
def tex_mean(texdir, tid):
    if tid not in MEAN: MEAN[tid] = tex(texdir, tid).reshape(-1, 3).mean(0) if tid else np.array([150.0, 150, 150])
    return MEAN[tid]
class Cam:
    def __init__(self, eye, at, W=800, Hh=600, fovy=60, ortho=None, up=(0, 1, 0)):
        self.e = np.array(eye, float); f = np.array(at, float) - self.e; f /= np.linalg.norm(f)
        r = np.cross(f, up); r /= np.linalg.norm(r); u = np.cross(r, f)
        self.f, self.r, self.u = f, r, u; self.W, self.H = W, Hh; self.k = (Hh/2)/math.tan(math.radians(fovy)/2); self.ortho = ortho
    def proj(self, p):
        d = np.asarray(p, float) - self.e
        x, y, z = d @ self.r, d @ self.u, d @ self.f
        if self.ortho: return np.stack([self.W/2 + x*self.ortho, self.H/2 - y*self.ortho, z], -1)
        return np.stack([self.W/2 + x*self.k/z, self.H/2 - y*self.k/z, z], -1)
def render(cam, tris, texdir, gun=None, gain=1.55, bg=(18, 18, 22), cull=True, gun_gain=0.55):
    img = np.zeros((cam.H, cam.W, 3), float); img[:] = bg; zb = np.full((cam.H, cam.W), np.inf)
    items = [(t[0], t[1], t[2], False) for t in tris] + [(None, False, g, True) for g in (gun or [])]
    for tid, mir, tri, flat in items:
        P = np.array([p[:3] for p in tri], float)
        if cull and not flat:
            n = np.cross(P[1] - P[0], P[2] - P[0])
            view = P[0] - cam.e if not cam.ortho else cam.f
            if np.dot(n, view) <= 0: continue          # stock winding: normal points away from the viewer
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
        if cam.ortho: m &= z > 0                                    # section plane at the eye
        if not m.any(): continue
        col = np.array([p[3:6] if flat else p[-3:] for p in tri], float)
        shade = (w0[..., None]*col[0] + w1[..., None]*col[1] + w2[..., None]*col[2])/255.0
        if flat: c = shade*tex_mean(texdir, tri[0][6] if len(tri[0]) > 6 else 0)*gun_gain
        else:
            T = tex(texdir, tid); th, tw = T.shape[:2]
            st = np.array([[p[3], p[4]] for p in tri], float)
            s = w0*st[0, 0] + w1*st[1, 0] + w2*st[2, 0]; t = w0*st[0, 1] + w1*st[1, 1] + w2*st[2, 1]
            si = np.floor(s).astype(int) % tw
            ti = np.floor(t).astype(int)
            if mir: ti = np.where((ti // th) % 2 == 0, ti % th, th - 1 - (ti % th))
            else: ti = ti % th
            row = (th - 1 - ti) % th                                  # image rows run against t (see v8 fan/hazard mapping)
            c = T[row, si].astype(float)*shade
        sub = img[y0:y1+1, x0:x1+1]; sub[m] = np.clip(c[m]*gain, 0, 255); zz[m] = z[m]
    return Image.fromarray(img.astype(np.uint8))
def gun_flat(yaw, lift, lateral=1):
    out = []
    for part, tid, tri in GM.gun_tris(axis=(-1214.0, 404.0), yaw=yaw, lift=lift, lateral=lateral):
        out.append([(p[0], p[1], p[2], p[3], p[4], p[5], tid or 0) for p in tri])
    return out
if __name__ == '__main__':
    texdir, outdir = sys.argv[1], Path(sys.argv[2]); outdir.mkdir(parents=True, exist_ok=True)
    PARK = 3.92699
    shots = []
    def shot(name, cam, P, gun_lift, gun_yaw=PARK, fan=0.0, lens=1.0, label=''):
        img = render(cam, triangles(posed_vtx(P, fan, lens)), texdir, gun=gun_flat(gun_yaw, gun_lift))
        img.save(outdir/name); shots.append((name, label)); print('wrote', name, label)
    view_gun = Cam((-1195, 85, 250), (-1222, 300, 400))   # from room 93 south-east, under the duct
    view_gun2 = Cam((-1180, 85, 300), (-1222, 300, 400))
    closed = seq(0); opening = seq(80); open_low = seq(234); lowering = seq(170)
    shot('01_hatch_closed.png', view_gun, closed, GUN_DROP, label='hatch closed, gun stowed (level start)')
    shot('02_hatch_opening.png', view_gun, opening, GUN_DROP, label='alarm +1.3 s: bolts out, east leaf up, west leaf opening')
    shot('03_gun_lowering.png', view_gun, lowering, GUN_DROP + lowering['carr'], label='alarm +2.8 s: carriage lowering on the rails')
    shot('04_gun_down_open.png', view_gun, open_low, 0, label='alarm +3.9 s: gun down, hatch open, gun active')
    shot('05_hatch_closed_view2.png', view_gun2, closed, GUN_DROP, label='hatch closed, from the east side')
    shot('06_gun_down_view2.png', view_gun2, open_low, 0, gun_yaw=math.radians(200), label='gun down and aiming, from the east side')
    view_fan = Cam((-1326, 85, 150), (-1326, 50, 270))
    shot('07_fans_player.png', view_fan, closed, GUN_DROP, fan=10, label='both fans from the blast door side (player height)')
    shot('08_fans_player_rot.png', view_fan, closed, GUN_DROP, fan=40, label='same, rotors turned 30 degrees later')
    view_fan2 = Cam((-1385, 70, 225), (-1356, 48, 272), fovy=45)
    shot('09_fan_closeup.png', view_fan2, closed, GUN_DROP, fan=10, label='fan close-up, oblique: grille, pitched blades, hub, motor, stator')
    # orthographic: plan (from below) and side section through the gun axis
    plan = Cam((-1223, 0, 394), (-1223, 400, 394), W=700, Hh=700, ortho=6.0, up=(0, 0, 1))
    shot('10_plan_from_below_closed.png', plan, closed, GUN_DROP, label='plan from below, hatch closed (ortho)')
    shot('11_plan_from_below_open.png', plan, open_low, 0, label='plan from below, hatch open, gun down (ortho)')
    # side section (cut at z 396, looking north): the sequence in 6 steps
    from PIL import Image as _I, ImageDraw as _D
    frames = []
    for tick in (0, 40, 70, 100, 170, 234):
        P = seq(tick)
        T = [t for t in triangles(posed_vtx(P, 0)) if all(-1300 < p[0] < -1145 and p[1] > 230 for p in t[2])]
        cam = Cam((-1223, 360, 396), (-1223, 360, 500), W=330, Hh=520, ortho=2.3)
        im = render(cam, T, texdir, gun=gun_flat(PARK, GUN_DROP + P['carr']), cull=False, gain=2.6, gun_gain=0.4)
        _D.Draw(im).text((5, 5), 'tick %d (%.1f s)' % (tick, tick/60), fill=(255, 255, 0)); frames.append(im)
    sec = _I.new('RGB', (330*len(frames), 520))
    for k, im in enumerate(frames): sec.paste(im, (330*k, 0))
    sec.save(outdir/'12_section_sequence.png'); shots.append(('12_section_sequence.png', 'section through the shaft: closed, bolts out, leaves opening, open, lowering, down'))
    print('\n'.join('%s: %s' % s for s in shots))
