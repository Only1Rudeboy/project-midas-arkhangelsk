#!/usr/bin/env python3
"""HEAVY_WALK (59) on the STORED C data (decoded as the game reads it, root
deltas integrated, guard mesh): joint speed / euler-lerp error over the
loop seam, feet vs the floor, planted-foot slide, root travel per cycle."""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np  # noqa: E402

import gen_heavy as G  # noqa: E402
import gen_bunk as GB  # noqa: E402
from anim_fk import s16  # noqa: E402
from check_stored import parse_c  # noqa: E402
from gen_death_common import load_stocks  # noqa: E402
import rootmotion  # noqa: E402
import test_bunk_stored as TB  # noqa: E402

FOOT_TOL = -20.0
N = "guard_heavy_walk"


def skid(fr, bones):
    """largest X/Z step of a sole vertex that is on the floor (< 0.8 cm) in two consecutive frames (loop)."""
    P = rootmotion.engine_to_pose(fr + fr[:2])
    out, prev = 0.0, None
    for f in P:
        V = GB.world_verts(bones, f)
        if prev is not None:
            for j in (14, 15):
                on = (V[j][:, 1] < 8.0) & (prev[j][:, 1] < 8.0)
                if on.any():
                    out = max(out, float(np.linalg.norm((V[j][on] - prev[j][on])[:, [0, 2]], axis=1).max()))
        prev = V
    return out


def main() -> int:
    bad = 0

    def check(ok, msg):
        nonlocal bad
        print(("PASS " if ok else "FAIL ") + msg)
        bad += not ok

    _idle, bones = GB._idle_and_bones()
    a = parse_c(GB.PORT_SRC / f"port_anim_{N}.c")
    fr = a["frames"]
    check(len(fr) == G.N, f"{N}: {len(fr)} frames ({len(fr) / 30.0:.2f} s per two steps at 30 fps; stock walking 37)")
    sp, er = TB.joint_speeds(N)
    check(sp <= 25.0 and er <= 5.0, f"{N}: joints turn <= {sp:.1f} deg/frame over the loop seam (<= 25), euler lerp error <= {er:.1f} deg (<= 5)")
    dz = [s16(f["root"][2]) for f in fr]
    dx = [s16(f["root"][0]) for f in fr]
    print(f"INFO {N}: root travel {sum(dz)} raw per cycle (+Z), {np.mean(dz):.2f} raw/frame (min {min(dz)}, max {max(dz)}), "
          f"X drift {sum(dx)} raw; stock walking {sum(s16(f['root'][2]) for f in load_stocks('walking')['walking']['frames_data'])} raw / 37 f")
    P = rootmotion.engine_to_pose(fr + fr[:2])
    lows, slide = [], 0.0
    prev = None
    for f in P:
        W = GB.wmats(bones, f)
        V = GB.world_verts(bones, f)
        lo = {j: float(V[j][:, 1].min()) for j in (14, 15)}
        an = {j: np.array([W[j][3][0], W[j][3][2]]) for j in (14, 15)}
        lows.append(min(lo.values()))
        if prev is not None:  # skid: a sole vertex on the floor (< 0.8 cm) in both frames moving in X/Z
            for j in (14, 15):
                on = (V[j][:, 1] < 8.0) & (prev[2][j][:, 1] < 8.0)
                if on.any():
                    slide = max(slide, float(np.linalg.norm((V[j][on] - prev[2][j][on])[:, [0, 2]], axis=1).max()))
        prev = (lo, an, V)
    check(min(lows) >= FOOT_TOL, f"{N}: lowest sole {min(lows):+.1f} raw vs the floor (>= {FOOT_TOL:.0f})")
    ref = skid(load_stocks("walking")["walking"]["frames_data"], bones)
    check(slide <= 20.0 and slide < ref, f"{N}: sole vertices on the floor skid <= {slide:.1f} raw/frame "
          f"(<= 20 and below stock walking's own {ref:.1f})")
    print("test_heavy_stored:", "FAIL" if bad else "PASS")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
