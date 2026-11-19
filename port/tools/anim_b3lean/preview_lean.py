#!/usr/bin/env python3
"""Side / front / top preview of GUARD_SMOKE_LEAN with the crate (red) and
thermos (amber) drawn. Usage: preview_lean.py [OUT.gif]"""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
for d in ("anim_b3idle", "anim_b3guard", "anim_converter"):
    sys.path.insert(0, str(HERE.parent / d))
import numpy as np  # noqa: E402
from PIL import Image, ImageDraw  # noqa: E402

import gen_b3lean as G  # noqa: E402
import idlekit as I  # noqa: E402
import posekit as K  # noqa: E402
import stored as S  # noqa: E402

LEFT, RIGHT = {5, 7, 9, 11, 13, 15}, {4, 6, 8, 10, 12, 14}
PW, H_ = 300, 300


def box_corners(A, box):
    nm, (x0, x1), (y0, y1), (z0, z1) = box
    out = []
    for x in (x0, x1):
        for z in (z0, z1):
            l = A.to_local([x, z])
            for y in (y0, y1):
                out.append([l[0], y * I.BG, l[1]])
    return np.array(out)


def thermos_pts(origin, n=8):
    """short cylinder at pad-local origin (base centre)."""
    r, h = G.THERMOS_R, G.THERMOS_H
    ang = np.linspace(0, 2 * np.pi, n, endpoint=False)
    ring = np.stack([r * np.cos(ang), np.zeros(n), r * np.sin(ang)], 1)
    return origin + ring, origin + ring + np.array([0.0, h, 0.0])


def thermos_origin(i, p):
    # same rule as the getter table
    if i < G.GRAB0 or i > G.PUT1:
        return G.THERMOS_REST.copy()
    W = K.fk(p)
    g = I.GRIP[9] @ W[9][0] + W[9][1]
    hand = g - np.array([0.0, 0.45 * G.THERMOS_H, 0.0])
    if i <= G.GRAB1:
        u = float(I.sched(i, [(G.GRAB0, 0.0), (G.GRAB1, 1.0)]))
        return G.THERMOS_REST * (1 - u) + hand * u
    if i < G.PUT0:
        return hand
    u = float(I.sched(i, [(G.PUT0, 0.0), (G.PUT1, 1.0)]))
    return hand * (1 - u) + G.THERMOS_REST * u


def render(poses, label=""):
    A = I.Anchor(G.ANCHOR_NAME)
    sc = (H_ - 30) / 2200.0
    boxes = [box_corners(A, b) for b in A.boxes]
    views = (("SIDE (+Z right)", 2, 1, 1, 0.0),
             ("FRONT (his right = screen left)", 0, -1, 1, 0.0),
             ("TOP (+Z up)", 0, 1, 2, 700.0))
    frames = []
    for i, p in enumerate(poses):
        im = Image.new("RGB", (PW * 3, H_), (18, 18, 22))
        Wm = K.fk(p)
        V = I.body(p, Wm)
        org = thermos_origin(i, p)
        lo, hi = thermos_pts(org)
        for k, (title, ax, sg, ay, voff) in enumerate(views):
            pan = Image.new("RGB", (PW, H_), (18, 18, 22))
            d = ImageDraw.Draw(pan)

            def P(v, ax=ax, sg=sg, ay=ay, voff=voff):
                return (PW / 2 + sg * v[ax] * sc, H_ - 15 - (v[ay] + voff) * sc)

            if ay == 1:
                d.line([(0, P(np.zeros(3))[1]), (PW, P(np.zeros(3))[1])], fill=(90, 90, 90))
            for C in boxes:
                pts = [P(c) for c in C]
                if ay == 2:
                    from scipy.spatial import ConvexHull
                    q = np.array(pts)
                    h = ConvexHull(q).vertices
                    d.polygon([tuple(q[t]) for t in h], outline=(190, 70, 70))
                else:
                    xs, ys = [q[0] for q in pts], [q[1] for q in pts]
                    d.rectangle([min(xs), min(ys), max(xs), max(ys)], outline=(190, 70, 70))
            # thermos
            for a, b in zip(lo, np.roll(lo, 1, 0)):
                d.line([P(a), P(b)], fill=(220, 170, 60), width=2)
            for a, b in zip(hi, np.roll(hi, 1, 0)):
                d.line([P(a), P(b)], fill=(220, 170, 60), width=2)
            for a, b in zip(lo, hi):
                d.line([P(a), P(b)], fill=(200, 150, 40), width=2)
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
        ImageDraw.Draw(im).text((8, H_ - 13), f"guard_smoke_lean f{i}/{len(poses) - 1} {label}", fill=(200, 200, 200))
        frames.append(im)
    return frames


def main() -> int:
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "/workspace/anim_preview/guard_smoke_lean_76.gif")
    out.parent.mkdir(parents=True, exist_ok=True)
    poses = S.poses("guard_smoke_lean")
    # every 2nd frame keeps the gif small but readable
    frames = render(poses[::2], "76 SMOKE_LEAN")
    frames[0].save(out, save_all=True, append_images=frames[1:], duration=int(1000 / 15), loop=0)
    print("wrote", out, "frames", len(frames))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
