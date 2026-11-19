"""control_v9: the stock roof gun (model 98, assets/obseg/prop/roofgun/Model.c)
as triangles in room-93 authored units, for clearance checks and previews.

Model space -> authored units (measured in v8 against the live prop on pad 233):
  scale 0.1 world per model unit, world -> authored / 2.00454736 (Control);
  y_auth = pad_y + k*(Y - 200)  (the 200-unit bracket hangs from the pad);
  the barrel (model -X) points along (sin yaw, cos yaw); model Z is the
  lateral axis. Its handedness is not measurable offline, so callers check
  both signs (lateral = +1 / -1).
"""
import re, math
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
K = 0.1/2.00454736
SRC = (ROOT/'assets/obseg/prop/roofgun/Model.c').read_text()
def _vtx(name):
    body = re.search(r'Vertex %s\[[^\]]*\] = \s*\{(.*?)\n\};' % name, SRC, re.S).group(1)
    out = []
    for m in re.finditer(r'\{ \{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\},\s*0x[0-9A-Fa-f]+,\s*(-?(?:0x)?[0-9A-Fa-f]+),\s*(-?(?:0x)?[0-9A-Fa-f]+),\s*0x([0-9A-F]+),\s*0x([0-9A-F]+),\s*0x([0-9A-F]+)', body):
        out.append(tuple(int(m.group(i)) for i in (1, 2, 3)) + tuple(int(m.group(i), 16) for i in (6, 7, 8)))
    return out
def _dl(name):
    body = re.search(r'Gfx %s\[\] = \s*\{(.*?)\n\};' % name, SRC, re.S).group(1)
    base = 0; tris = []; tex = None
    for line in body.split('\n'):
        line = line.strip()
        m = re.match(r'gsSPVertex\(0x04([0-9A-Fa-f]{6}), (\d+), (\d+)\)', line)
        if m: base = int(m.group(1), 16)//16 - int(m.group(3)); continue
        m = re.match(r'gsSPUseTexture\(.*IMAGE_(\d+)\)', line)
        if m: tex = int(m.group(1)); continue
        m = re.match(r'gsSP([124])Triangles?\((.*)\)', line)
        if m:
            a = [int(x) for x in m.group(2).replace(' ', '').split(',')]
            n = int(m.group(1)); step = 4 if n == 2 else 3
            for i in range(n): tris.append((tex, tuple(base + x for x in a[i*step:i*step+3])))
    return tris
GROUP_POS = {'root': (0.0, 200.0, 0.0), 'turn': (0.0, 0.0, 0.0), 'body': (0.0, -46.86469268798828, 0.0),
             'barrel': (-1000.0, -0.3080190122127533 - 46.86469268798828, -327.17352294921875)}
PARTS = [('root', 'Vertex_0x280', 'GFX_PRIMARY_0xdf8'), ('turn', 'Vertex_0x448', 'GFX_PRIMARY_0xe68'),
         ('body', 'Vertex_0x5c8', 'GFX_PRIMARY_0xec0'), ('body', 'Vertex_0x7a8', 'GFX_PRIMARY_0xf50'),
         ('barrel', 'Vertex_0xa90', 'GFX_PRIMARY_0x1058')]
MODEL = []          # (part, tex, [(X,Y,Z,r,g,b) x3]) in model space (group offsets applied)
for part, vn, dn in PARTS:
    V = _vtx(vn); g = GROUP_POS[part]
    for tex, idx in _dl(dn):
        MODEL.append((part, tex, [(V[i][0] + g[0], V[i][1] + g[1], V[i][2] + g[2]) + V[i][3:] for i in idx]))
assert len(MODEL) > 40, len(MODEL)
PITCH_JOINT_Y = GROUP_POS['body'][1]     # v12: body/barrel pitch joint (model Y), mtxs[2] = RotZ(-pitch)
def tilt_rot(yaw, nose, roll):
    """v12 destroyed-gun tilt (= cpGunTiltMtx): nose-down about the horizontal axis across the
    barrel, then roll about the level barrel line; world 3x3 as a function on vectors."""
    f = (math.sin(yaw), 0.0, math.cos(yaw)); a = (math.cos(yaw), 0.0, -math.sin(yaw))
    def rod(v, k, t):
        c, s_ = math.cos(t), math.sin(t); d = k[0]*v[0] + k[1]*v[1] + k[2]*v[2]
        x = (k[1]*v[2] - k[2]*v[1], k[2]*v[0] - k[0]*v[2], k[0]*v[1] - k[1]*v[0])
        return tuple(v[i]*c + x[i]*s_ + k[i]*d*(1 - c) for i in range(3))
    return lambda v: rod(rod(v, a, nose), f, roll)
def gun_tris(axis=(-1214.0, 404.0), pad_y=287.0, yaw=0.0, lift=0.0, lateral=1, pitch=0.0, tilt=(0.0, 0.0)):
    """Gun triangles [(x, y, z, r, g, b) x3] in authored units; lift raises it (stowed = +GUN_DROP).
    v12: pitch (rad, negative = barrel down) turns body + barrel about their joint; tilt =
    (nose-down, roll) rad turns turn/body/barrel about the turn joint (destroyed gun)."""
    f = (math.sin(yaw), math.cos(yaw)); l = (math.cos(yaw)*lateral, -math.sin(yaw)*lateral)
    ca, sa = math.cos(-pitch), math.sin(-pitch)
    T = tilt_rot(yaw, *tilt) if tilt != (0.0, 0.0) else None
    jy = pad_y + K*(0 - 200) + lift          # turn joint (model origin)
    out = []
    for part, tex, tri in MODEL:
        q = []
        for X, Y, Z, r, g, b in tri:
            if pitch and part in ('body', 'barrel'):
                X, Y = X*ca - (Y - PITCH_JOINT_Y)*sa, X*sa + (Y - PITCH_JOINT_Y)*ca + PITCH_JOINT_Y
            a = -X*K; c = Z*K
            p = (a*f[0] + c*l[0], pad_y + K*(Y - 200) + lift - jy, a*f[1] + c*l[1])
            if T and part != 'root': p = T(p)
            q.append((axis[0] + p[0], jy + p[1], axis[1] + p[2], r, g, b))
        out.append((part, tex, q))
    return out
if __name__ == '__main__':
    for lat in (1, -1):
        T = gun_tris(yaw=3.92699, lateral=lat)
        P = [p for _, _, t in T for p in t]
        print('lateral', lat, 'x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f' % (min(p[0] for p in P), max(p[0] for p in P), min(p[1] for p in P), max(p[1] for p in P), min(p[2] for p in P), max(p[2] for p in P)))
    T = gun_tris()
    for part in ('root', 'turn', 'body', 'barrel'):
        P = [p for pp, _, t in T if pp == part for p in t]
        print(part, 'y %.2f..%.2f' % (min(p[1] for p in P), max(p[1] for p in P)), 'r %.1f' % max(math.hypot(p[0] + 1214, p[2] - 404) for p in P))
