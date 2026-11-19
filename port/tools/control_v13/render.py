#!/usr/bin/env python3
"""control_v12 offline preview renderer (v9 + v12 hatch-leaf cylinders) (no game, no GPU): draws room 93 from the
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
G = {n.lower(): define('CP_G_' + n) for n in ('FAN0', 'FAN1', 'LEAF_W', 'LEAF_E', 'BOLTS', 'CARRIAGE', 'RAM_STAGE2', 'BEACON_LENS', 'CYL_W_BODY', 'CYL_W_ROD', 'CYL_E_BODY', 'CYL_E_ROD', 'CARR_BEACON')}
CBEAC = tuple(float(v) for v in re.search(r'kCpCarrBeacon\[2\] = \{(-?[\d.]+)f,(-?[\d.]+)f\}', H).groups())
def tint_rgb(c, L):
    """v12 red alarm light (= cpTintRGB)"""
    return [min(255, c[0]*(320 + L)//320), c[1]*(1024 - 18*L)//1024, c[2]*(1024 - 19*L)//1024]
CYL = [tuple(float(v) for v in m.groups()) for m in re.finditer(r'\{(-?[\d.]+)f,(-?[\d.]+)f,(-?[\d.]+)f,(-?[\d.]+)f,(-?[\d.]+)f\}', re.search(r'kCpCyl\[2\]\[5\] = \{(.*?)\};', H).group(1))]
def cyl_pose(sd, phi):
    """(cos, sin, ext) like cpCylPose"""
    ax, ay, bx0, by0, l0 = CYL[sd]; hx, hy = PIV[G['leaf_e'] if sd else G['leaf_w']]
    a = math.radians(-phi if sd else phi); c, s = math.cos(a), math.sin(a)
    bx, by = hx + (bx0 - hx)*c - (by0 - hy)*s, hy + (bx0 - hx)*s + (by0 - hy)*c
    l = math.hypot(bx - ax, by - ay); u0 = ((bx0 - ax)/l0, (by0 - ay)/l0); u = ((bx - ax)/l, (by - ay)/l)
    return u0[0]*u[0] + u0[1]*u[1], u0[0]*u[1] - u0[1]*u[0], l - l0
GUN_DROP = define('CP_GUN_DROP'); BOLT = define('CP_BOLT_TRAVEL')
SEQ = dict(bolts=(0, 30), leaf_e=(30, 96), leaf_w=(48, 114), lower=(114, 234))
def sm(t): t = max(0.0, min(1.0, t)); return t*t*(3 - 2*t)
def seq(tick):
    ph = lambda k: sm((tick - SEQ[k][0])/(SEQ[k][1] - SEQ[k][0]))
    return dict(bolt=BOLT*ph('bolts'), phiW=90*ph('leaf_w'), phiE=90*ph('leaf_e'), carr=-int(math.floor(GUN_DROP*ph('lower') + 0.5)))
def rnd(x): return int(x + 0.5) if x >= 0 else -int(-x + 0.5)
def posed_vtx(P, fan_deg=0.0, lens=1.0, beacon=None, tint=0):
    """beacon: sweep angle (rad) while the carriage travels, None = off; tint: red alarm light level 0..32"""
    V = [list(v) for v in VTX]
    if tint:
        for v in V: v[6:9] = tint_rgb(v[6:9], tint)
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
        if G['cyl_w_body'] <= grp <= G['cyl_e_rod']:
            sd = int(grp >= G['cyl_e_body']); c, s, e = cyl_pose(sd, P['phiE'] if sd else P['phiW'])
            ax, ay, bx0, by0, l0 = CYL[sd]
            if grp in (G['cyl_w_rod'], G['cyl_e_rod']): x, y = x + (bx0 - ax)/l0*e, y + (by0 - ay)/l0*e
            x, y = ax + (x - ax)*c - (y - ay)*s, ay + (x - ax)*s + (y - ay)*c
        if grp in (G['carriage'], G['carr_beacon']): y += P['carr']
        if grp == G['ram_stage2']: y += P['carr']/2
        V[idx][0], V[idx][1] = rnd(x), rnd(y)
        if grp == G['beacon_lens']: V[idx][6:9] = [int(c*lens) for c in VTX[idx][6:9]]
        if grp == G['carr_beacon']:
            dx, dz = fx - CBEAC[0], rz - CBEAC[1]; r2 = dx*dx + dz*dz
            if beacon is None: f = 0.15
            elif r2 < 0.25: f = 0.6
            else: d = (dx*math.cos(beacon) + dz*math.sin(beacon))/math.sqrt(r2); f = 0.2 + 0.8*(d*d if d > 0 else 0)
            V[idx][6:9] = [int(c*f) for c in VTX[idx][6:9]]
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
def gun_flat(yaw, lift, lateral=1, pitch=0.0, tilt=(0.0, 0.0)):
    out = []
    for part, tid, tri in GM.gun_tris(axis=(-1214.0, 404.0), yaw=yaw, lift=lift, lateral=lateral, pitch=pitch, tilt=tilt):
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
    # v12: the leaf cylinders through the swing. Section in the south end gap
    # (z 344..350, looking north at the leaf ends), both leaves, 6 frames.
    LOCAL = lambda t: [(p[0], p[1], p[2]) for p in t[2]]
    frames = []
    for tick in (30, 50, 64, 80, 96, 114):
        P = seq(tick)
        T = [t for t in triangles(posed_vtx(P, 0)) if all(-1290 < p[0] < -1156 and 290 < p[1] < 340 and 344.01 <= p[2] <= 350.1 for p in t[2]) and not all(p[2] >= 349.99 for p in t[2]) or (all(-1290 < p[0] < -1156 and 290 < p[1] < 340 and abs(p[2] - 350) < 0.01 for p in t[2]))]
        cam = Cam((-1223, 318, 300), (-1223, 318, 400), W=560, Hh=180, ortho=4.2)
        im = render(cam, T, texdir, cull=False, gain=2.2)
        _D.Draw(im).text((5, 5), 'tick %d  W %2.0f deg  E %2.0f deg' % (tick, P['phiW'], P['phiE']), fill=(255, 255, 0)); frames.append(im)
    sec = _I.new('RGB', (560*2, 180*3))
    for k, im in enumerate(frames): sec.paste(im, (560*(k % 2), 180*(k//2)))
    sec.save(outdir/'13_cylinders_section_swing.png'); shots.append(('13_cylinders_section_swing.png', 'v12: section through the south end gap (z 344-350, looking north): both leaves and their cylinders through the swing'))
    view_cyl = Cam((-1236, 262, 392), (-1259, 306, 347), fovy=55)
    for tick, nm in ((0, '14a'), (64, '14b'), (90, '14c'), (114, '14d')):
        P = seq(tick)
        shot('%s_cylinder_west_t%03d.png' % (nm, tick), view_cyl, P, GUN_DROP, label='v12: west leaf south cylinder from the room (tick %d, west leaf %.0f deg)' % (tick, P['phiW']))
    view_cylE = Cam((-1210, 262, 396), (-1187, 306, 441), fovy=55)
    for tick, nm in ((0, '15a'), (63, '15b'), (96, '15c'), (234, '15d')):
        P = seq(tick)
        shot('%s_cylinder_east_north_t%03d.png' % (nm, tick), view_cylE, P, GUN_DROP + P['carr'], label='v12: east leaf north cylinder from the room (tick %d, east leaf %.0f deg)' % (tick, P['phiE']))
    shot('16_plan_from_below_mid.png', plan, seq(72), GUN_DROP, label='v12: plan from below, leaves mid-swing: cylinders in the four end gaps (ortho)')
    # v12 lights. Carriage beacon while the carriage travels (3 sweep angles), from the room
    view_b = Cam((-1168, 120, 318), (-1199, 330, 360), fovy=50)
    frames = []
    for k, tick in enumerate((150, 160, 170, 180)):
        P = seq(tick); a = (tick - SEQ['lower'][0])*2*math.pi*1.5/60
        im = render(view_b, triangles(posed_vtx(P, 0, beacon=a)), texdir, gun=gun_flat(PARK, GUN_DROP + P['carr']))
        _D.Draw(im).text((8, 8), 'tick %d: carriage %d above, beacon sweep %.0f deg' % (tick, GUN_DROP + P['carr'], math.degrees(a) % 360), fill=(255, 255, 0)); frames.append(im.resize((400, 300)))
    P = seq(234); im = render(view_b, triangles(posed_vtx(P, 0, beacon=None)), texdir, gun=gun_flat(PARK, 0))
    _D.Draw(im).text((8, 8), 'tick 234: carriage down, beacon off', fill=(255, 255, 0)); frames.append(im.resize((400, 300)))
    P = seq(0); im = render(view_b, triangles(posed_vtx(P, 0, beacon=None)), texdir, gun=gun_flat(PARK, GUN_DROP))
    _D.Draw(im).text((8, 8), 'tick 0: stowed, beacon off', fill=(255, 255, 0)); frames.insert(0, im.resize((400, 300)))
    sheet = _I.new('RGB', (1200, 600))
    for k, im in enumerate(frames): sheet.paste(im, (400*(k % 3), 300*(k//3)))
    sheet.save(outdir/'17_carriage_beacon_travel.png'); shots.append(('17_carriage_beacon_travel.png', 'v12: yellow beacon under the carriage: off when stowed, sweeping while the carriage travels, off when down'))
    frames = []
    for tick in (150, 153, 156, 159, 162, 165):
        P = seq(tick); a = (tick - SEQ['lower'][0])*2*math.pi*1.5/60
        yb = 293.5 + GUN_DROP + P['carr']
        view_bc = Cam((-1176, yb - 40, 322), (-1197, yb, 357), fovy=40)
        im = render(view_bc, triangles(posed_vtx(P, 0, beacon=a)), texdir, gun=gun_flat(PARK, GUN_DROP + P['carr']))
        _D.Draw(im).text((8, 8), 'tick %d sweep %.0f deg' % (tick, math.degrees(a) % 360), fill=(255, 255, 0)); frames.append(im.resize((400, 300)))
    sheet = _I.new('RGB', (1200, 600))
    for k, im in enumerate(frames): sheet.paste(im, (400*(k % 3), 300*(k//3)))
    sheet.save(outdir/'18_carriage_beacon_closeup.png'); shots.append(('18_carriage_beacon_closeup.png', 'v12: beacon close-up, 3-tick steps: the bright sector turns 1.5 rev/s'))
    # red alarm light on the room: off / swell minimum (with flicker dip) / swell maximum
    for nm, cam, P, gl in (('19_red_alarm_light_room.png', view_gun, seq(234), 0), ('20_red_alarm_light_fans.png', view_fan, seq(0), GUN_DROP)):
        frames = []
        for L, lab in ((0, 'no alarm'), (15, 'alarm, swell minimum + flicker dip (47 %)'), (18, 'alarm, swell minimum (55 %)'), (32, 'alarm, swell maximum')):
            im = render(cam, triangles(posed_vtx(P, 10, tint=L)), texdir, gun=gun_flat(PARK, gl))
            _D.Draw(im).text((8, 8), 'level %d/32: %s' % (L, lab), fill=(255, 255, 0)); frames.append(im.resize((400, 300)))
        sheet = _I.new('RGB', (800, 600))
        for k, im in enumerate(frames): sheet.paste(im, (400*(k % 2), 300*(k//2)))
        sheet.save(outdir/nm); shots.append((nm, 'v12: red alarm light levels on room 93'))
    # level over time (same model as cpLightTick, rate-limited), 10 s
    W_, H_ = 1200, 260; im = _I.new('RGB', (W_, H_), (18, 18, 22)); dr = _D.Draw(im)
    L = 0; tt = 0; prev = None
    for t in range(600):
        ph = (tt % 72)*2*math.pi/72; h = (((tt//5) + 1)*2654435761) & 0xffffffff
        I = 0.55 + 0.45*(0.5 - 0.5*math.cos(ph)) - (0.08 if (h >> 28) < 3 else 0)
        want = int(I*32 + 0.5); tt += 1
        L += max(-3, min(3, want - L))
        pt = (t*2, H_ - 20 - L*6)
        if prev: dr.line([prev, pt], fill=(255, 60, 40), width=2)
        prev = pt
    dr.text((8, 8), 'v12 red alarm light level over the first 10 s of an alarm (0..32; 0.83 Hz swell, faint flicker dips, 3 levels/tick fade)', fill=(255, 255, 0))
    im.save(outdir/'21_red_alarm_light_level.png'); shots.append(('21_red_alarm_light_level.png', 'v12: red light level over time'))
    # v12 point 4: destroyed roof gun. Constants straight from the runtime source.
    _src = open(Path(__file__).resolve().parent.parent.parent/'src'/'port_controlpatch.c').read()
    WR = {k: float(re.search(r'#define CP_WRECK_%s\s+\(?(-?[0-9.]+)' % k, _src).group(1)) for k in ('PITCH', 'PITCH_TICKS', 'TAU', 'NOSE', 'ROLL', 'JOINT_DY')}
    def wk(t):
        if t < WR['PITCH_TICKS']: return 0.0
        u = (t - WR['PITCH_TICKS'])/WR['TAU']; return 1.0 - (1.0 + u)*math.exp(-u)
    TMAX = [float(v.rstrip('f')) for v in re.search(r'kCpGunPitchMax\[360\] = \{(.*?)\};', H).group(1).split(',')]
    TDRP = [float(v.rstrip('f')) for v in re.search(r'kCpWreckDroop\[360\] = \{(.*?)\};', H).group(1).split(',')]
    def LIM(yaw): i = int(math.degrees(yaw) % 360) % 360; return min(TMAX[i], TMAX[(i + 1) % 360])
    def DROOP(yaw): return TDRP[int(math.degrees(yaw) % 360) % 360]
    def wpitch(t, p0): return p0 + (DROOP(Y0) - p0)*min(1.0, t/WR['PITCH_TICKS'])
    OPEN = seq(234); Y0, P0 = math.radians(200), -0.55
    view_w = Cam((-1180, 150, 300), (-1214, 268, 404), fovy=50)
    frames = []
    for t, lab in ((None, 'live, aiming'), (0, 'destroyed (t 0)'), (6, 't 0.1 s: barrel drops'), (12, 't 0.2 s: droop %.2f rad' % DROOP(Y0)), (18, 't 0.3 s: sagging'), (36, 't 0.6 s'), (60, 't 1.0 s'), (240, 't 4 s: final, hangs crooked')):
        if t is None: g = gun_flat(Y0, 0, pitch=P0)
        else: k = wk(t); g = gun_flat(Y0, 0, pitch=wpitch(t, P0), tilt=(WR['NOSE']*k, WR['ROLL']*k))
        im = render(view_w, triangles(posed_vtx(OPEN, 0)), texdir, gun=g)
        _D.Draw(im).text((8, 8), lab + ('' if t is None else '  k %.2f' % wk(t)), fill=(255, 255, 0)); frames.append(im.resize((400, 300)))
    sheet = _I.new('RGB', (1600, 600))
    for k, im in enumerate(frames): sheet.paste(im, (400*(k % 4), 300*(k//4)))
    sheet.save(outdir/'22_destroyed_gun_sag.png'); shots.append(('22_destroyed_gun_sag.png', 'v12: destroyed roof gun: barrel droops, then the gun sags crooked on its torn mount (no overshoot), stays on the carriage'))
    frames = []
    for yd in (0, 60, 120, 180, 240, 300):
        im = render(view_w, triangles(posed_vtx(OPEN, 0)), texdir, gun=gun_flat(math.radians(yd), 0, pitch=DROOP(math.radians(yd)), tilt=(WR['NOSE'], WR['ROLL'])))
        _D.Draw(im).text((8, 8), 'destroyed at yaw %d deg: final pose' % yd, fill=(255, 255, 0)); frames.append(im.resize((400, 300)))
    sheet = _I.new('RGB', (1200, 600))
    for k, im in enumerate(frames): sheet.paste(im, (400*(k % 3), 300*(k//3)))
    sheet.save(outdir/'23_destroyed_gun_yaws.png'); shots.append(('23_destroyed_gun_yaws.png', 'v12: final crooked pose for 6 yaws (the yaw at destruction is kept)'))
    # side section through the gun axis: live vs destroyed against the carriage (clearance)
    T = [t for t in triangles(posed_vtx(OPEN, 0)) if all(-1300 < p[0] < -1145 and p[1] > 230 for p in t[2])]
    cam = Cam((-1214, 300, 300), (-1214, 300, 500), W=420, Hh=360, ortho=3.0)
    frames = []
    for lab, g in (('live, yaw 90 (at the limit %.2f)' % LIM(math.pi/2), gun_flat(math.pi/2, 0, pitch=min(0.0, LIM(math.pi/2)))), ('destroyed, yaw 90', gun_flat(math.pi/2, 0, pitch=DROOP(math.pi/2), tilt=(WR['NOSE'], WR['ROLL']))),
                   ('live, yaw 270 pitch 0', gun_flat(3*math.pi/2, 0)), ('destroyed, yaw 270', gun_flat(3*math.pi/2, 0, pitch=DROOP(3*math.pi/2), tilt=(WR['NOSE'], WR['ROLL'])))):
        im = render(cam, T, texdir, gun=g, cull=False, gain=2.4, gun_gain=0.5)
        _D.Draw(im).text((5, 5), lab, fill=(255, 255, 0)); frames.append(im)
    sec = _I.new('RGB', (420*4, 360))
    for k, im in enumerate(frames): sec.paste(im, (420*k, 0))
    sec.save(outdir/'24_destroyed_gun_section.png'); shots.append(('24_destroyed_gun_section.png', 'v12: section (looking north): live vs destroyed pose under the carriage - turn joint stays put, nothing pokes into the carriage'))
    # sparks + smoke at the torn mount: schematic overlay, same spawn rules as cpWreckTick
    # (world speeds / padScale 2.0045 -> authored units; gravity 0.2778 world/frame^2, cut at the floor)
    SC = 2.0045; im = render(view_w, triangles(posed_vtx(OPEN, 0)), texdir, gun=gun_flat(Y0, 0, pitch=DROOP(Y0), tilt=(WR['NOSE'], WR['ROLL'])))
    dr = _D.Draw(im); jx, jy, jz = -1214.0, 287.0 - WR['JOINT_DY'], 404.0
    rng = np.random.default_rng(7)
    for burst in range(3):
        for n in range(int(4 + rng.random()*4)):
            a = rng.random()*2*math.pi; h = 1 + rng.random()*2.5; vy = -0.5 + rng.random()*2.5
            pts = []
            x, y, z, vx, vyy, vz = jx, jy, jz, math.cos(a)*h/SC, vy/SC, math.sin(a)*h/SC
            for f in range(60):
                q = view_w.proj((x, y, z))
                if q[2] < 40 or y < 0: break                      # stop at the floor / near the camera
                pts.append((q[0], q[1])); x += vx; y += vyy; z += vz; vyy -= 0.2778/SC
            if len(pts) > 1: dr.line(pts, fill=(255, 200 - 40*burst, 60), width=2)
    sx, sy = view_w.proj((jx, jy - 2, jz))[:2]; r = 20*view_w.k/np.linalg.norm(np.array((jx, jy, jz)) - view_w.e)
    dr.ellipse((sx - r, sy - r, sx + r, sy + r), outline=(180, 180, 180), width=2)
    dr.text((8, 8), 'sparks (flash + 4-7 falling sparks, 3 bursts) and smoke puff at the torn mount - schematic paths', fill=(255, 255, 0))
    im.save(outdir/'25_destroyed_gun_sparks_smoke.png'); shots.append(('25_destroyed_gun_sparks_smoke.png', 'v12: spark paths and smoke position (stock effects drawn by the game; schematic here)'))
    # v12 point 5: barrel range
    view_r = Cam((-1262, 205, 340), (-1196, 268, 428), fovy=55)
    frames = []
    for yd in (0, 30, 90, 330):
        y = math.radians(yd)
        for v12 in (False, True):
            p = min(0.0, LIM(y)) if v12 else 0.0
            im = render(view_r, triangles(posed_vtx(OPEN, 0)), texdir, gun=gun_flat(y, 0, pitch=p))
            _D.Draw(im).text((8, 8), '%s yaw %d deg, pitch %.2f%s' % ('v12' if v12 else 'v11', yd, p, ' (limit)' if v12 else ' (level: barrel in the wall)'), fill=(255, 255, 0) if v12 else (255, 90, 90))
            frames.append(im.resize((400, 300)))
    sheet = _I.new('RGB', (1600, 600))
    for k, im in enumerate(frames): sheet.paste(im, (400*(k//2), 300*(k % 2)))
    sheet.save(outdir/'26_barrel_range_views.png'); shots.append(('26_barrel_range_views.png', 'v12: barrel range: top row v11 level aim into the north/east walls, bottom row v12 held at the proven limit'))
    # side section looking west, eye inside the room east of the gun (east wall cut away)
    T = [t for t in triangles(posed_vtx(OPEN, 0)) if all(p[1] > 150 for p in t[2])]
    cam = Cam((-1172, 255, 404), (-1300, 255, 404), W=520, Hh=420, ortho=3.2)
    frames = []
    for yd in (0, 30):
        y = math.radians(yd)
        for v12 in (False, True):
            p = min(0.0, LIM(y)) if v12 else 0.0
            im = render(cam, T, texdir, gun=gun_flat(y, 0, pitch=p), cull=False, gain=2.2, gun_gain=0.5)
            _D.Draw(im).text((5, 5), '%s yaw %d pitch %.2f' % ('v12' if v12 else 'v11', yd, p), fill=(255, 255, 0) if v12 else (255, 90, 90)); frames.append(im)
    sec = _I.new('RGB', (520*4, 420))
    for k, im in enumerate(frames): sec.paste(im, (520*k, 0))
    sec.save(outdir/'27_barrel_range_section.png'); shots.append(('27_barrel_range_section.png', 'v12: section across the gun (north wall at the left edge): level barrel in the wall (v11) vs held at the limit (v12)'))
    # plan from below: horizontal barrel reach per yaw, v11 (level) vs v12 (at the limit)
    im = render(plan, triangles(posed_vtx(OPEN, 0)), texdir, gun=gun_flat(math.radians(200), 0))
    dr = _D.Draw(im); ax, az, yb = -1214.0, 404.0, 274.7
    for yd in range(0, 360, 2):
        y = math.radians(yd); L = LIM(y)
        tip = lambda r: tuple(plan.proj((ax + r*math.sin(y), yb, az + r*math.cos(y)))[:2])
        dr.line([tip(0), tip(55.0)], fill=(255, 70, 70), width=1)
        dr.line([tip(0), tip(55.0*math.cos(min(0.0, L)))], fill=(80, 255, 80) if L < 0.49 else (200, 200, 200), width=2)
    dr.text((8, 8), 'plan from below: barrel reach per yaw - red v11 (level, 55 units), green v12 at the limit, grey unlimited', fill=(255, 255, 0))
    im.save(outdir/'28_barrel_range_plan.png'); shots.append(('28_barrel_range_plan.png', 'v12: barrel range seen from below'))
    W_, H_ = 1200, 360; im = _I.new('RGB', (W_, H_), (18, 18, 22)); dr = _D.Draw(im)
    py = lambda p: 30 + (0.5 - p)/(0.5 + math.pi/2)*(H_ - 60)
    for p in (0.5, 0.0, -0.5, -1.0, -1.5): dr.line([(40, py(p)), (W_ - 10, py(p))], fill=(60, 60, 70)); dr.text((2, py(p) - 6), '%.1f' % p, fill=(160, 160, 160))
    for yd in (0, 90, 180, 270, 359): dr.text((40 + yd*3.15, H_ - 22), '%d' % yd, fill=(160, 160, 160))
    dr.line([(40 + i*3.15, py(TMAX[i])) for i in range(360)], fill=(80, 255, 80), width=2)
    dr.line([(40 + i*3.15, py(TDRP[i])) for i in range(360)], fill=(255, 160, 60), width=1)
    dr.text((44, 6), 'v12 barrel range: highest pitch per yaw (green; rad, negative = down; 0 = N, 90 = E) and destroyed-gun droop (orange)', fill=(255, 255, 0))
    im.save(outdir/'29_barrel_range_limit.png'); shots.append(('29_barrel_range_limit.png', 'v12: pitch limit and wreck droop over yaw'))
    print('\n'.join('%s: %s' % s for s in shots))
