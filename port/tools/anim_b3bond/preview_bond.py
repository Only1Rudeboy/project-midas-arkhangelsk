#!/usr/bin/env python3
"""Preview for Bond's Bunker 3 anims on HIS skeleton (snowbond): decodes
the stored C file (root deltas integrated, root * POV), draws side + front
views with the mesh silhouette points, the floor, the rope or the vent.
Usage: preview_bond.py NAME [NAME...] -> /workspace/anim_preview/<name>.gif
and a key-frame sheet; --set OUT.gif concatenates them into one GIF."""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np  # noqa: E402
from PIL import Image, ImageDraw  # noqa: E402

import bondkit as BK  # noqa: E402
import gen_b3bond as G  # noqa: E402

K = BK.K
LEFT = {5, 7, 9, 11, 13, 15}
RIGHT = {4, 6, 8, 10, 12, 14}


def stored_poses(name):
    import rootmotion
    from check_stored import parse_c
    fr = rootmotion.engine_to_pose(parse_c(G.PORT_SRC / f"port_anim_{name}.c")["frames"])
    out = []
    for f in fr:
        p = K.from_frame(f)
        p.root = p.root * G.POV
        out.append(p)
    return out


def render(name, poses, W=420, H=340, scene=None):
    allv = np.concatenate([BK.silhouette(p) for p in poses[:: max(1, len(poses) // 20)]])
    lo, hi = allv.min(0) - 150, allv.max(0) + 150
    lo[1] = min(lo[1], -50)
    span = max(hi[1] - lo[1], hi[2] - lo[2], hi[0] - lo[0])
    s = (H - 40) / span
    frames = []
    for i, p in enumerate(poses):
        im = Image.new("RGB", (W, H), (18, 18, 22))
        d = ImageDraw.Draw(im)
        Wm = K.fk(p)
        V = BK.silhouette(p, Wm)
        for view, x0, ax in (("SIDE", 10, 2), ("FRONT", W // 2 + 5, 0)):
            def P(v, ax=ax, x0=x0):
                return (x0 + (v[ax] - lo[ax]) * s, H - 20 - (v[1] - lo[1]) * s)
            gy = P(np.zeros(3))[1]
            d.line([(x0, gy), (x0 + W // 2 - 20, gy)], fill=(90, 90, 90))
            if scene:
                scene(d, P, ax)
            for v in V[::2]:
                q = P(v)
                d.point(q, fill=(70, 80, 90))
            for j in range(2, 16):
                a, b = Wm[K.PARENT[j]][1], Wm[j][1]
                col = (240, 140, 50) if j in LEFT else (60, 190, 220) if j in RIGHT else (230, 230, 230)
                d.line([P(a), P(b)], fill=col, width=2)
            h = Wm[3][1]
            q = P(h + np.array([0, 100, 0]))
            d.ellipse([q[0] - 5, q[1] - 5, q[0] + 5, q[1] + 5], outline=(240, 220, 180))
            d.text((x0, 4), f"{view}", fill=(150, 150, 150))
        d.text((10, H - 14), f"{name} f{i}/{len(poses) - 1}", fill=(200, 200, 200))
        frames.append(im)
    return frames


def scene_for(name):
    if "rope" in name:
        def sc(d, P, ax):
            a, b = P(np.array([0.0, 0.0, G.rope_z(0.0)])), P(np.array([0.0, 3400.0, G.rope_z(3400.0)]))  # the drawn, leaning rope
            if ax == 2:
                d.line([a, b], fill=(160, 140, 90), width=1)
            else:
                d.line([a, b], fill=(160, 140, 90), width=1)
        return sc
    if "crawl" in name:
        def sc(d, P, ax):
            if ax == 0:
                a, b = P(np.array([-G.VENT_W / 2, 0, 0])), P(np.array([G.VENT_W / 2, G.VENT_H, 0]))
                d.rectangle([a[0], b[1], b[0], a[1]], outline=(200, 80, 80))
            else:
                a = P(np.array([0, G.VENT_H, -2000.0]))
                b = P(np.array([0, G.VENT_H, 3000.0]))
                d.line([a, b], fill=(200, 80, 80))
        return sc
    if "crouch" in name:
        def sc(d, P, ax):
            gz = G.crouch_grate_z()
            if ax == 2:
                a, b = P(np.array([0, 0, gz])), P(np.array([0, G.GRATE_H * G.BG, gz]))
                d.line([a, b], fill=(200, 80, 80), width=2)
            else:
                a, b = P(np.array([-G.GRATE_W * G.BG / 2, 0, 0])), P(np.array([G.GRATE_W * G.BG / 2, G.GRATE_H * G.BG, 0]))
                d.rectangle([a[0], b[1], b[0], a[1]], outline=(200, 80, 80))
        return sc
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("names", nargs="+")
    ap.add_argument("--out", type=Path, default=Path("/workspace/anim_preview"))
    ap.add_argument("--set", default=None)
    a = ap.parse_args()
    allf = []
    for n in a.names:
        fr = render(n, stored_poses(n), scene=scene_for(n))
        reps = 2 if "crawl" in n else 1
        allf += fr * reps
        fr[0].save(a.out / f"{n}_v25fix.gif", save_all=True, append_images=fr[1:], duration=33, loop=0)
        keys = np.linspace(0, len(fr) - 1, 8).astype(int)
        sheet = Image.new("RGB", (420 * 4, 340 * 2))
        for k, f in enumerate(keys):
            sheet.paste(fr[f], ((k % 4) * 420, (k // 4) * 340))
        sheet.save(a.out / f"{n}_v25fix.png")
        print("wrote", a.out / f"{n}_v25fix.gif", len(fr), "frames; sheet keys", list(keys))
    if a.set:
        allf[0].save(a.out / a.set, save_all=True, append_images=allf[1:], duration=33, loop=0)
        print("wrote", a.out / a.set, len(allf))


if __name__ == "__main__":
    main()
