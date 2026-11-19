import sys, math
import numpy as np
from PIL import Image
import heli
from mesh import Mesh, box

def look(eye, tgt, fov=50, W=640, H=480):
    eye = np.array(eye, float); tgt = np.array(tgt, float)
    f = tgt - eye; f /= np.linalg.norm(f)
    r = np.cross(f, [0, 1, 0]); r /= np.linalg.norm(r); u = np.cross(r, f)
    fl = (H / 2) / math.tan(math.radians(fov) / 2)
    def proj(p):
        d = p - eye
        x, y, z = d @ r, d @ u, d @ f
        return np.stack([W / 2 + fl * x / z, H / 2 - fl * y / z, z], -1)
    return proj

def render(meshes, proj, W=640, H=480, door_open=0.0):
    img = np.zeros((H, W, 3)); img[:] = (200, 210, 222)
    img[H // 2:] = (236, 238, 242)
    zb = np.full((H, W), 1e9)
    def raster(m, group, offset=None):
        V = np.array(m.v); C = np.array(m.c, float)
        if offset is not None: V = V + offset
        S = proj(V)
        for (a, b, c) in m.t[group]:
            p = S[[a, b, c]]
            if (p[:, 2] < 0.05).any(): continue
            x0, x1 = int(max(0, p[:, 0].min())), int(min(W - 1, p[:, 0].max() + 1))
            y0, y1 = int(max(0, p[:, 1].min())), int(min(H - 1, p[:, 1].max() + 1))
            if x0 > x1 or y0 > y1: continue
            xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            d = (p[1, 1] - p[2, 1]) * (p[0, 0] - p[2, 0]) + (p[2, 0] - p[1, 0]) * (p[0, 1] - p[2, 1])
            if abs(d) < 1e-9: continue
            l0 = ((p[1, 1] - p[2, 1]) * (xs - p[2, 0]) + (p[2, 0] - p[1, 0]) * (ys - p[2, 1])) / d
            l1 = ((p[2, 1] - p[0, 1]) * (xs - p[2, 0]) + (p[0, 0] - p[2, 0]) * (ys - p[2, 1])) / d
            l2 = 1 - l0 - l1
            ins = (l0 >= 0) & (l1 >= 0) & (l2 >= 0)
            if not ins.any(): continue
            z = l0 * p[0, 2] + l1 * p[1, 2] + l2 * p[2, 2]
            col = l0[..., None] * C[a] + l1[..., None] * C[b] + l2[..., None] * C[c]
            sub = zb[y0:y1 + 1, x0:x1 + 1]
            ok = ins & (z < sub)
            if group == 'opa':
                sub[ok] = z[ok]
                img[y0:y1 + 1, x0:x1 + 1][ok] = col[ok][:, :3]
            else:
                al = col[..., 3:4] / 255.0
                blk = img[y0:y1 + 1, x0:x1 + 1]
                blk[ok] = blk[ok] * (1 - al[ok]) + col[ok][:, :3] * al[ok]
    for (m, off) in meshes:
        raster(m, 'opa', off)
    for (m, off) in meshes:
        raster(m, 'xlu', off)
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))

def figures():
    m = Mesh()
    # Bond standing in the cabin, 1.83 m
    box(m, 0.45, 0.85, 0.80, 0.80 + 1.83, 1.30, 1.65, (30, 30, 34))
    box(m, 0.55, 0.75, 0.80 + 1.60, 0.80 + 1.83, 1.38, 1.58, (200, 160, 130))
    # Natalya seated: torso + head above the seat pad
    sx, fy, sz = 0.55, 0.80, 4.05
    box(m, sx - 0.2, sx + 0.2, fy + 0.45, fy + 1.15, sz - 0.25, sz - 0.05, (60, 80, 50))
    box(m, sx - 0.1, sx + 0.1, fy + 1.15, fy + 1.40, sz - 0.22, sz - 0.02, (220, 180, 150))
    box(m, sx - 0.18, sx + 0.18, fy + 0.40, fy + 0.55, sz - 0.25, sz + 0.25, (60, 80, 50))
    return m

if __name__ == '__main__':
    parts, meta = heli.all_parts()
    out = sys.argv[1] if len(sys.argv) > 1 else '/tmp/heli_prev.png'
    dopen = float(sys.argv[2]) if len(sys.argv) > 2 else 0.0
    ms = [(parts[k], None) for k in ('hull', 'rotor', 'disc', 'tail', 'tdisc')]
    ms.append((parts['door'], np.array([0, 0, meta['door']['slide'] * dopen])))
    ms.append((figures(), None))
    views = [((9, 3.2, 7), (0, 1.8, 0.5)), ((10.5, 2.0, 1.5), (0, 1.8, 1.0)), ((-8, 4, 9), (0, 1.8, 1)), ((3.5, 2.2, 11), (0, 1.8, 3.5)),
             ((6, 1.6, 1.6), (0, 1.7, 1.6)), ((2.2, 2.6, 7.5), (0.5, 1.9, 4.0)), ((-6, 9, -12), (0, 2, -2)), ((0.3, 2.4, 1.2), (0.6, 1.7, 4.5))]
    tiles = []
    for (e, t) in views:
        tiles.append(render(ms, look(e, t)))
    W, H = 640, 480
    sheet = Image.new('RGB', (W * 4, H * 2))
    for k, im in enumerate(tiles):
        sheet.paste(im, ((k % 4) * W, (k // 4) * H))
    sheet.save(out)
