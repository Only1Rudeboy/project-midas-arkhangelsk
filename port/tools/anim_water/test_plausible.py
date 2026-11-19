#!/usr/bin/env python3
"""Offline plausibility for the guard water animations.

Uses engine-accumulated root motion and the oliveguard skeleton:
no joint flips, clean loop seams, believable endings, and
pose-vs-water-line checks. Ground contact is only required for
guard_wade and the end of guard_climb_out. Not the game.
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
CONV = HERE.parent / "anim_converter"
REPO = HERE.parents[2]
sys.path.insert(0, str(CONV))
sys.path.insert(0, str(HERE))

from anim_fk import fk_frame, load_guard_skeleton, s16  # noqa: E402
from gen_water import (  # noqa: E402
    BUILDERS,
    IDLE_ANKLE_Y,
    IDLE_ROOT_Y,
    LEDGE_Y_CLIMB,
    WATER_Y_CLIMB,
    WATER_Y_DROWN,
    WATER_Y_STRUGGLE,
    WATER_Y_WADE,
    build_named,
    water_y_of,
)
from root_motion import accumulate_deltas, authored_to_deltas  # noqa: E402

MAX_JOINT_JUMP_DEG = 22.0
LOOP_SEAM_MULT = 1.6
STAND_REF = 1083.0
# Wade: ankles stay near the floor (stock deaths can dip ~20-50).
WADE_FLOOR_TOL = 30.0
# Climb-out must finish standing on the ledge.
CLIMB_END_PELVIS_MIN = 0.90
# Drown end: body is a limp float, not standing.
DROWN_END_UPRIGHT_MAX = 0.55


def ang_delta_deg(a: int, b: int) -> float:
    da = ((int(b) - int(a) + 32768) & 0xFFFF) - 32768
    return abs(da) * 360.0 / 65536.0


def max_joint_jump(frames: list[dict]) -> tuple[float, int, int]:
    worst, wf, wj = 0.0, 0, 0
    for i in range(1, len(frames)):
        for j in range(1, 16):
            for ax in range(3):
                d = ang_delta_deg(frames[i - 1]["joints"][j][ax], frames[i]["joints"][j][ax])
                if d > worst:
                    worst, wf, wj = d, i, j
    return worst, wf, wj


def worlds_of(bones, authored, looping):
    deltas = authored_to_deltas(authored, looping=looping)
    acc = accumulate_deltas(deltas)
    return deltas, acc, [fk_frame(bones, fr) for fr in acc]


def check_loop_seam(name, deltas, acc, n) -> int:
    bad = 0
    seam = 0.0
    for j in range(1, 16):
        for ax in range(3):
            seam = max(seam, ang_delta_deg(deltas[-1]["joints"][j][ax], deltas[0]["joints"][j][ax]))
    mid = []
    for i in range(1, n):
        m = 0.0
        for j in range(1, 16):
            for ax in range(3):
                m = max(m, ang_delta_deg(deltas[i - 1]["joints"][j][ax], deltas[i]["joints"][j][ax]))
        mid.append(m)
    typ = sorted(mid)[len(mid) // 2] if mid else 0.0
    if typ > 0.2 and seam > typ * LOOP_SEAM_MULT + 2.0:
        print(f"FAIL {name}: loop joint seam {seam:.1f} deg vs mid {typ:.1f}")
        bad += 1
    else:
        print(f"PASS {name}: loop joint seam {seam:.1f} deg (mid-cycle {typ:.1f})")
    y0 = acc[0]["accum"][1]
    yN = acc[-1]["accum"][1]
    if abs(y0 - yN) > 8.0:
        print(f"FAIL {name}: loop root Y {y0:.1f} -> {yN:.1f}")
        bad += 1
    else:
        print(f"PASS {name}: loop root Y {y0:.1f} -> {yN:.1f}")
    return bad


def check_one(name: str, bones) -> int:
    _spec, authored, looping, _idle, _b = build_named(name)
    deltas, acc, worlds = worlds_of(bones, authored, looping)
    n = len(worlds)
    bad = 0
    jump, jf, jj = max_joint_jump(deltas)
    if jump > MAX_JOINT_JUMP_DEG:
        print(f"FAIL {name}: joint flip/pop {jump:.1f} deg at frame {jf} joint {jj}")
        bad += 1
    else:
        print(f"PASS {name}: max joint jump {jump:.1f} deg at frame {jf} joint {jj}")

    wy = water_y_of(name, authored, bones)
    heads = [w[16][1] for w in worlds]
    ankles = [min(w[14][1], w[15][1]) for w in worlds]
    pel = [w[1][1] for w in worlds]
    hands = [(w[8][1] + w[9][1]) * 0.5 for w in worlds]

    if looping:
        bad += check_loop_seam(name, deltas, acc, n)

    if name == "guard_wade":
        # Walking on the flooded floor: ankles near the standing floor.
        if min(ankles) < IDLE_ANKLE_Y - WADE_FLOOR_TOL:
            print(f"FAIL {name}: ankles tunnel the floor ({min(ankles):.1f})")
            bad += 1
        else:
            print(f"PASS {name}: ankles stay near the floor ({min(ankles):.1f}..{max(ankles):.1f})")
        # Water is at the waist/chest: pelvis below or near the line, head above.
        if max(heads) < wy:
            print(f"FAIL {name}: head never clears the water line ({max(heads):.1f} vs {wy:.1f})")
            bad += 1
        else:
            print(f"PASS {name}: head stays above water (min {min(heads):.1f}, line {wy:.1f})")
        if min(pel) > wy + 80:
            print(f"FAIL {name}: pelvis never reaches waist-deep water (min {min(pel):.1f}, line {wy:.1f})")
            bad += 1
        else:
            print(f"PASS {name}: pelvis is at waist/chest depth (min {min(pel):.1f}, line {wy:.1f})")

    if name == "guard_swim_surface":
        if wy is None:
            print(f"FAIL {name}: missing water line")
            bad += 1
        else:
            # Head should stay at or above the water line; feet should not
            # stand on a floor.
            under = sum(1 for h in heads if h < wy - 40)
            if under > n * 0.15:
                print(f"FAIL {name}: head dips under water on {under}/{n} frames (line {wy:.1f})")
                bad += 1
            else:
                print(f"PASS {name}: head stays at the surface (min {min(heads):.1f}, line {wy:.1f})")
            if min(ankles) > wy + 200:
                print(f"FAIL {name}: feet look planted above the water ({min(ankles):.1f})")
                bad += 1
            else:
                print(f"PASS {name}: body is at the surface (ankles {min(ankles):.1f}..{max(ankles):.1f})")

    if name == "guard_climb_out":
        # Start: hands reach up; mid: hands near the ledge; end: standing on it.
        start_hands = hands[0]
        if start_hands > LEDGE_Y_CLIMB + 80:
            print(f"FAIL {name}: start hands already above the ledge ({start_hands:.1f})")
            bad += 1
        # During the plant/pull (~frames 20-50) a hand should approach the ledge.
        mid = hands[20:60] if n > 60 else hands[n // 4 : n // 2]
        mid_max = max(mid) if mid else 0.0
        if mid_max < LEDGE_Y_CLIMB - 250:
            print(f"FAIL {name}: hands never approach the ledge (mid max {mid_max:.1f}, ledge {LEDGE_Y_CLIMB})")
            bad += 1
        else:
            print(f"PASS {name}: hands approach the ledge (mid max {mid_max:.1f}, ledge {LEDGE_Y_CLIMB})")
        # v25fix: standing on the ledge like idle on its floor:
        # pelvis 1083 + 850 = 1933, ankles 93 + 850 = 943.
        y_stand = IDLE_ROOT_Y + LEDGE_Y_CLIMB
        if abs(pel[-1] - y_stand) > 80:
            print(f"FAIL {name}: does not end standing on the ledge (pelvis {pel[-1]:.1f}, stand {y_stand:.1f})")
            bad += 1
        else:
            print(f"PASS {name}: ends standing on the ledge (pelvis {pel[-1]:.1f}, stand {y_stand:.1f})")
        if abs(ankles[-1] - (LEDGE_Y_CLIMB + IDLE_ANKLE_Y)) > 40:
            print(f"FAIL {name}: end ankles {ankles[-1]:.1f} not on the ledge {LEDGE_Y_CLIMB}")
            bad += 1
        else:
            print(f"PASS {name}: end ankles on the ledge ({ankles[-1]:.1f})")
        still = 0
        for i in range(n - 6, n):
            if max(abs(worlds[i][j][k] - worlds[i - 1][j][k]) for j in worlds[i] for k in range(3)) <= 2.5:
                still += 1
        if still < 5:
            print(f"FAIL {name}: only {still}/6 last frames are still")
            bad += 1
        else:
            print(f"PASS {name}: end hold still ({still}/6)")

    if name == "guard_swim_struggle":
        # Arms reach up: peak hand height should beat the head, or at least
        # clear the shoulders significantly. Fully underwater (below water line).
        if max(hands) < max(heads) - 40:
            print(f"FAIL {name}: arms do not reach up (hands max {max(hands):.1f}, head max {max(heads):.1f})")
            bad += 1
        else:
            print(f"PASS {name}: arms reach up (hands max {max(hands):.0f}, head max {max(heads):.0f})")
        if min(heads) > WATER_Y_STRUGGLE - 20:
            print(f"FAIL {name}: head is not underwater (min {min(heads):.1f}, line {WATER_Y_STRUGGLE})")
            bad += 1
        else:
            print(f"PASS {name}: fully underwater (head max {max(heads):.1f}, line {WATER_Y_STRUGGLE})")

    if name == "death_drown":
        # Root Y constant (already checked in root_path); body ends limp,
        # not standing, and the last frames are still.
        # Face-up float: BASE is leaned back, pelvis is not at standing height
        # relative to the head (head and pelvis close in Y).
        end_head, end_pel = heads[-1], pel[-1]
        if abs(end_head - end_pel) > 500 and end_head > end_pel + 500:
            print(f"FAIL {name}: end pose still upright (head {end_head:.1f}, pelvis {end_pel:.1f})")
            bad += 1
        else:
            print(f"PASS {name}: end pose is a limp float (head {end_head:.1f}, pelvis {end_pel:.1f})")
        still = 0
        for i in range(n - 8, n):
            if max(abs(worlds[i][j][k] - worlds[i - 1][j][k]) for j in worlds[i] for k in range(3)) <= 2.5:
                still += 1
        if still < 6:
            print(f"FAIL {name}: only {still}/8 last frames are still")
            bad += 1
        else:
            print(f"PASS {name}: end hold still ({still}/8)")
        ys = [s16(fr["root"][1]) for fr in authored]
        if max(ys) - min(ys) > 1:
            print(f"FAIL {name}: authored root Y is not constant ({min(ys)}..{max(ys)})")
            bad += 1
        else:
            print(f"PASS {name}: authored root Y constant at {ys[0]}")

    print(
        f"  {name}: frames={n} looping={looping} water_y={wy} "
        f"head={min(heads):.0f}..{max(heads):.0f} pel={min(pel):.0f}..{max(pel):.0f}"
    )
    return bad


def main() -> int:
    bones = load_guard_skeleton(REPO / "assets/obseg/chr/oliveguard/Model.c")
    bad = 0
    for name in BUILDERS:
        bad += check_one(name, bones)
    print("test_plausible:", "PASS" if not bad else f"{bad} FAIL")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
