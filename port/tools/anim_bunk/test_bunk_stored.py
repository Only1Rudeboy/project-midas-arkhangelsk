#!/usr/bin/env python3
"""BUNK_LIE / BUNK_WAKE against the Bunker 3 lower bunk, on the STORED C data
(port/src/port_anim_guard_bunk_*.c decoded as the game reads it, root deltas
integrated): mattress contact while lying, nothing inside the platform or the
upper bunk, perch on the edge, end standing on the stand-up pad."""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np  # noqa: E402

import gen_bunk as G  # noqa: E402
from anim_fk import s16  # noqa: E402
from check_stored import parse_c  # noqa: E402
import rootmotion  # noqa: E402

TOL = 10.0  # raw, 1 cm

# The stored data plays in the chr frame the game uses: frame 0 at the pad,
# facing the FOOT end (+Z). The bunk then runs along Z, the stand-up edge
# is at -X and the stand-up pad at (-964, 0). gen_bunk's helpers use its
# authoring frame (bunk along X, stand-up edge +Z): map (x, z) -> (z, -x).


def to_authoring(frames):
    import math as _m
    from anim_fk import rad_to_u16, u16_to_rad
    out = []
    for f in frames:
        g = {"root": list(f["root"]), "joints": [list(j) for j in f["joints"]]}
        x, z = s16(f["root"][0]), s16(f["root"][2])
        g["root"][0] = int(round(z)) & 0xFFFF
        g["root"][2] = int(round(-x)) & 0xFFFF
        g["root"][3] = rad_to_u16(u16_to_rad(f["root"][3]) + _m.pi / 2)
        out.append(g)
    return out


def load(name):
    a = parse_c(G.PORT_SRC / f"port_anim_{name}.c")
    return to_authoring(rootmotion.engine_to_pose(a["frames"]))


MAX_TURN = 25.0  # deg/frame per joint; stock rescue_run peaks at 28


def joint_speeds(name):
    """Largest per-joint rotation (geodesic, deg/frame) and the largest error
    of the engine's per-component euler lerp at mid-frame vs the true slerp."""
    import math
    from scipy.spatial.transform import Rotation, Slerp
    a = parse_c(G.PORT_SRC / f"port_anim_{name}.c")
    fr = a["frames"]

    def rot(e):
        return Rotation.from_matrix(G._rot_of_u16(e).T)

    def lerpu(p, q):
        return (p + ((q - p + 32768) % 65536 - 32768) * 0.5) % 65536

    sp = er = 0.0
    n = len(fr) + (1 if a["loop"] else 0)
    for i in range(1, n):
        p, q = fr[i - 1], fr[i % len(fr)]
        for j in range(len(p["joints"])):
            ra, rb = rot(p["joints"][j]), rot(q["joints"][j])
            sp = max(sp, math.degrees((ra.inv() * rb).magnitude()))
            mid = Slerp([0, 1], Rotation.concatenate([ra, rb]))([0.5])[0]
            lm = rot([lerpu(p["joints"][j][c], q["joints"][j][c]) for c in range(3)])
            er = max(er, math.degrees((mid.inv() * lm).magnitude()))
    return sp, er


def main() -> int:
    _idle, bones = G._idle_and_bones()
    bad = 0

    def check(ok, msg):
        nonlocal bad
        print(("PASS " if ok else "FAIL ") + msg)
        bad += not ok

    for name in ("guard_bunk_lie", "guard_bunk_wake"):
        sp, er = joint_speeds(name)
        check(sp <= MAX_TURN and er <= 5.0, f"{name}: joints turn at most {sp:.1f} deg/frame (<= {MAX_TURN:.0f}), "
              f"engine euler lerp off by at most {er:.1f} deg (<= 5)")
        frames = load(name)
        plat = max(G.platform_need(bones, f) for f in frames)
        over = max(G.head_over(bones, f) for f in frames) - G.UNDER_Y
        check(plat <= TOL, f"{name}: mesh inside the 59.3 cm platform at most {plat:.1f} raw (<= {TOL:.0f})")
        check(over <= 0.0, f"{name}: highest mesh under the upper bunk {over:+.1f} raw vs its underside 1483")
        xs = [float(np.abs(V[:, 0]).max()) for f in frames for V in G.world_verts(bones, f).values()
              if G.in_bunk_xz(V).any()]
        check(max(xs) <= G.HALF_L, f"{name}: body within the bunk length (|X| <= {max(xs):.0f} of {G.HALF_L:.0f})")
    lie = load("guard_bunk_lie")
    lo, hi = 1e9, -1e9
    for f in lie:
        V = G.world_verts(bones, f)
        m = min(float(V[j][:, 1].min()) for j in (1, 2, 3)) - G.SURF_Y   # pelvis, torso, head
        lo, hi = min(lo, m), max(hi, m)
    check(-TOL <= lo and hi <= 20.0, f"guard_bunk_lie: pelvis/torso/head on the mattress every frame "
          f"({lo:+.1f}..{hi:+.1f} raw from the 593.3 surface)")
    zs = [float(np.abs(V[:, 2]).max()) for f in lie for V in G.world_verts(bones, f).values()]
    check(max(zs) <= G.HALF_W, f"guard_bunk_lie: inside the bunk width (|Z| <= {max(zs):.0f} of {G.HALF_W:.0f})")
    wake = load("guard_bunk_wake")
    seat = []
    for f in wake[G.PERCH_F - 2:G.PERCH_F + 4]:
        V = G.world_verts(bones, f)
        B = np.vstack([V[1], V[10], V[11]])
        B = B[G.in_bunk_xz(B)]
        seat.append(float(B[:, 1].min()) - G.SURF_Y)
    check(all(-TOL <= s <= 25.0 for s in seat), f"guard_bunk_wake: perched on the edge f{G.PERCH_F - 2}-{G.PERCH_F + 3}, butt "
          f"{min(seat):+.1f}..{max(seat):+.1f} raw from the surface")
    end = wake[-1]
    x, z = s16(end["root"][0]), s16(end["root"][2])
    check(abs(x) <= 10 and abs(z - G.STANDUP_Z) <= 10,
          f"guard_bunk_wake: ends on the stand-up pad (root X {x}, Z {z} vs 0, {G.STANDUP_Z:.0f})")
    V = G.world_verts(bones, end)
    fl = min(float(V[j][:, 1].min()) for j in (14, 15))
    check(-20.5 <= fl <= 20.0, f"guard_bunk_wake: end feet on the floor ({fl:+.1f} raw)")
    fz = min(float(V[j][:, 2].min()) for j in (14, 15))
    check(fz > G.HALF_W, f"guard_bunk_wake: end feet clear of the bunk edge (toe/heel Z >= {fz:.0f} > {G.HALF_W:.0f})")
    print("test_bunk_stored:", "FAIL" if bad else "PASS")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
