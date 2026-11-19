#!/usr/bin/env python3
"""Preview of the anim_b3idle anims from the STORED C data: side / front /
top views of the guard mesh points + skeleton (left limbs orange, right
cyan), the gun line (yellow, approx., idlekit.GUN_AX), the furniture of the anchor
(red, designer 69a3545 numbers) and props (locker door, partner chr).
Usage: preview_idle.py NAME [NAME...] [--set OUT.gif]"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np  # noqa: E402
from PIL import Image, ImageDraw  # noqa: E402

import idlekit as I  # noqa: E402
import posekit as K  # noqa: E402
import stored as S  # noqa: E402

LEFT = {5, 7, 9, 11, 13, 15}
RIGHT = {4, 6, 8, 10, 12, 14}
W_, H_ = 900, 300


def box_corners(A, box):
    nm, (x0, x1), (y0, y1), (z0, z1) = box
    out = []
    for x in (x0, x1):
        for z in (z0, z1):
            l = A.to_local([x, z])
            for y in (y0, y1):
                out.append([l[0], y * I.BG, l[1]])
    return np.array(out)


PW = 300


_GENS: list = []


def gens():
    """every port/tools/anim_b3*/gen_b3*.py module with SPECS."""
    import importlib.util
    if _GENS:
        return _GENS
    out = _GENS
    for f in sorted(HERE.parent.glob("anim_b3*/gen_b3*.py")):
        if f.parent.name == "anim_b3guard":
            continue
        sys.path.insert(0, str(f.parent))
        spec = importlib.util.spec_from_file_location(f.stem, f)
        m = importlib.util.module_from_spec(spec)
        sys.modules[f.stem] = m
        spec.loader.exec_module(m)
        out.append(m)
    return out


def module_of(name):
    for m in gens():
        if name in m.SPECS:
            return m
    raise KeyError(name)


def render(name, poses, scene=None, label=""):
    G = module_of(name)
    spec = G.SPECS[name]
    A = I.Anchor(spec["anchor"], spec.get("offset", (0.0, 0.0)), spec.get("yaw", 0.0)) if spec.get("anchor") else None
    sc = (H_ - 30) / 2200.0
    boxes = [box_corners(A, b) for b in A.boxes] if A is not None else []
    # view: (title, horizontal axis, sign, vertical axis, vertical offset raw)
    views = (("SIDE (+Z right)", 2, 1, 1, 0.0), ("FRONT (his right = screen left)", 0, -1, 1, 0.0),
             ("TOP (+Z up)", 0, 1, 2, 700.0))
    frames = []
    for i, p in enumerate(poses):
        im = Image.new("RGB", (PW * 3, H_), (18, 18, 22))
        Wm = K.fk(p)
        V = I.body(p, Wm)
        extra = scene(i, Wm) if scene else []
        for k, (title, ax, sg, ay, voff) in enumerate(views):
            pan = Image.new("RGB", (PW, H_), (18, 18, 22))
            d = ImageDraw.Draw(pan)

            def P(v, ax=ax, sg=sg, ay=ay, voff=voff):
                return (PW / 2 + sg * v[ax] * sc, H_ - 15 - (v[ay] + voff) * sc)
            if ay == 1:
                gy = P(np.zeros(3))[1]
                d.line([(0, gy), (PW, gy)], fill=(90, 90, 90))
            for C in boxes:
                pts = [P(c) for c in C]
                if ay == 2:   # top view: true rotated footprint
                    from scipy.spatial import ConvexHull
                    q = np.array(pts)
                    h = ConvexHull(q).vertices
                    d.polygon([tuple(q[t]) for t in h], outline=(190, 70, 70))
                else:
                    xs, ys = [q[0] for q in pts], [q[1] for q in pts]
                    d.rectangle([min(xs), min(ys), max(xs), max(ys)], outline=(190, 70, 70))
            for col, seg in extra:
                d.line([P(seg[0]), P(seg[1])], fill=col, width=2)
            for v in V[::2]:
                d.point(P(v), fill=(70, 80, 95))
            for j in range(2, 16):
                a, b = Wm[K.PARENT[j]][1], Wm[j][1]
                col = (240, 140, 50) if j in LEFT else (60, 190, 220) if j in RIGHT else (230, 230, 230)
                d.line([P(a), P(b)], fill=col, width=2)
            rl = I.gun_line(Wm, 2)
            d.line([P(rl[0]), P(rl[1])], fill=(230, 210, 60), width=2)
            d.text((4, 3), title, fill=(150, 150, 150))
            d.line([(PW - 1, 0), (PW - 1, H_)], fill=(60, 60, 60))
            im.paste(pan, (k * PW, 0))
        ImageDraw.Draw(im).text((8, H_ - 13), f"{name} f{i}/{len(poses) - 1} {label}", fill=(200, 200, 200))
        frames.append(im)
    return frames


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("names", nargs="+")
    ap.add_argument("--out", type=Path, default=Path("/workspace/anim_preview"))
    ap.add_argument("--set", default=None)
    a = ap.parse_args()
    allf = []
    for n in a.names:
        G = module_of(n)
        sc = getattr(G, "scene_" + n, None)
        fr = render(n, S.poses(n), scene=sc, label=G.SPECS[n].get("anchor", ""))
        allf += fr
        fr[0].save(a.out / f"{n}_v25fix.gif", save_all=True, append_images=fr[1:], duration=33, loop=0)
        keys = np.linspace(0, len(fr) - 1, 8).astype(int)
        sheet = Image.new("RGB", (W_ * 2, H_ * 4))
        for k, f in enumerate(keys):
            sheet.paste(fr[f], ((k % 2) * W_, (k // 2) * H_))
        sheet.save(a.out / f"{n}_v25fix.png")
        print("wrote", a.out / f"{n}_v25fix.gif", len(fr), "frames")
    if a.set:
        allf[0].save(a.out / a.set, save_all=True, append_images=allf[1:], duration=33, loop=0)
        print("wrote", a.out / a.set, len(allf))


if __name__ == "__main__":
    main()
