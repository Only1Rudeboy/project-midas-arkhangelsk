#!/usr/bin/env python3
"""Offline plausibility for the stealth-takedown guard anims.

Uses engine-accumulated root motion and the oliveguard skeleton:
ground contact, no joint flips, believable endings, and smooth loop
seams for the two drag loops. Not the game.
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

from anim_fk import fk_frame, load_guard_skeleton, u16_to_rad  # noqa: E402
from gen_takedown import BUILDERS, build_named  # noqa: E402
from root_motion import accumulate_deltas, authored_to_deltas  # noqa: E402

DRAG_PLANT_SLIDE_MAX = 8.0
FLOOR_TOL_BELOW = 25.0  # stock deaths can dip ~20-50 below the standing ankle
MAX_JOINT_JUMP_DEG = 22.0
VICTIM_PELVIS_MAX = 0.16
VICTIM_PELVIS_MIN = 0.03
FIND_END_PELVIS_MIN = 0.90
DRAG_HAND_Y_MAX = 520.0  # hands stay down near a lying body's shoulders
LOOP_SEAM_MULT = 1.6  # wrap jump may be slightly above the mid-cycle mean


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


def check_one(name: str, bones) -> int:
    _spec, authored, looping, _idle, _b = build_named(name)
    deltas, acc, worlds = worlds_of(bones, authored, looping)
    n = len(worlds)
    bad = 0
    # Floor is the lowest joint at frame 0 (ankles when standing, a
    # shoulder or heel when already lying). Later frames may not dip
    # much below that.
    g = min(p[1] for p in worlds[0].values())
    lows = [min(p[1] for p in w.values()) - g for w in worlds]
    low = min(lows)
    pel = [w[1][1] - g for w in worlds]
    # For already-lying or crouched loops, compare pelvis to a standing
    # guard (~1083), not to frame 0.
    stand_ref = 1083.0
    stand = max(pel[0], 1.0) if name in ("guard_find_body",) else stand_ref
    pel_end = worlds[-1][1][1] / stand_ref if name != "guard_find_body" else pel[-1] / stand
    jump, jf, jj = max_joint_jump(deltas)

    if low < -FLOOR_TOL_BELOW:
        print(f"FAIL {name}: lowest joint {low:.1f} below start-ankle floor")
        bad += 1
    else:
        print(f"PASS {name}: lowest joint {low:.1f} vs start-ankle (tol {-FLOOR_TOL_BELOW:.0f})")

    if jump > MAX_JOINT_JUMP_DEG:
        print(f"FAIL {name}: joint flip/pop {jump:.1f} deg at frame {jf} joint {jj}")
        bad += 1
    else:
        print(f"PASS {name}: max joint jump {jump:.1f} deg at frame {jf} joint {jj}")

    if name.endswith("_victim"):
        if not (VICTIM_PELVIS_MIN <= pel_end <= VICTIM_PELVIS_MAX):
            print(f"FAIL {name}: pelvis at end is {pel_end:.3f} of standing (want {VICTIM_PELVIS_MIN}-{VICTIM_PELVIS_MAX})")
            bad += 1
        else:
            print(f"PASS {name}: lying pelvis {pel_end:.3f} of standing")
        # Motion should be over before the hold: last 6 frames almost still.
        still = 0
        for i in range(n - 6, n):
            if max(abs(worlds[i][j][k] - worlds[i - 1][j][k]) for j in worlds[i] for k in range(3)) <= 2.5:
                still += 1
        if still < 5:
            print(f"FAIL {name}: only {still}/6 last frames are still")
            bad += 1
        else:
            print(f"PASS {name}: end hold still ({still}/6)")

    if name == "guard_find_body":
        if pel_end < FIND_END_PELVIS_MIN:
            print(f"FAIL {name}: does not end standing (pelvis {pel_end:.3f})")
            bad += 1
        else:
            print(f"PASS {name}: ends standing (pelvis {pel_end:.3f})")
        # Feet should not skate around: ankles stay near their start XZ,
        # aside from a small weight shift.
        def ankle_xz(w, j):
            return (w[j][0], w[j][2])
        sL, sR = ankle_xz(worlds[0], 15), ankle_xz(worlds[0], 14)
        eL, eR = ankle_xz(worlds[-1], 15), ankle_xz(worlds[-1], 14)
        dL = math.hypot(eL[0] - sL[0], eL[1] - sL[1])
        dR = math.hypot(eR[0] - sR[0], eR[1] - sR[1])
        if dL > 25.0 or dR > 25.0:
            print(f"FAIL {name}: ankle slide at end L={dL:.1f} R={dR:.1f}")
            bad += 1
        else:
            print(f"PASS {name}: ankles nearly planted at end L={dL:.1f} R={dR:.1f}")

    if looping:
        # Joint seam: jump from last to first vs typical mid-cycle jump.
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
        # Root Y loops.
        y0 = acc[0]["accum"][1]
        yN = acc[-1]["accum"][1]
        if abs(y0 - yN) > 8.0:
            print(f"FAIL {name}: loop root Y {y0:.1f} -> {yN:.1f}")
            bad += 1
        else:
            print(f"PASS {name}: loop root Y {y0:.1f} -> {yN:.1f}")

    if name == "body_dragged":
        # Heels stay near the ground throughout (world Y, not vs a high start ankle).
        heel = [min(w[14][1], w[15][1]) for w in worlds]
        if min(heel) < g - FLOOR_TOL_BELOW or max(heel) > 200.0:
            print(f"FAIL {name}: heels leave the ground ({min(heel):.1f}..{max(heel):.1f})")
            bad += 1
        else:
            print(f"PASS {name}: heels on ground ({min(heel):.1f}..{max(heel):.1f})")
        if pel_end > 0.25:
            print(f"FAIL {name}: corpse not lying (pelvis {pel_end:.3f})")
            bad += 1
        else:
            print(f"PASS {name}: corpse stays lying (pelvis {pel_end:.3f})")

    if name == "guard_drag_body":
        # v25fix review: feet lock while planted (they skated with the
        # pelvis at up to 46 raw/frame) and both feet reach the floor
        import numpy as _np
        worst = 0.0
        for jid in (14, 15):
            ys = [w[jid][1] for w in worlds]
            lo = min(ys)
            if lo > g + 30.0:
                print(f"FAIL {name}: ankle {jid} never reaches the floor (min {lo:.0f} vs {g:.0f})")
                bad += 1
            for k in range(1, len(worlds)):
                if ys[k] <= lo + 8.0 and ys[k - 1] <= lo + 8.0:
                    a, b = _np.array(worlds[k][jid]), _np.array(worlds[k - 1][jid])
                    worst = max(worst, float(_np.hypot(a[0] - b[0], a[2] - b[2])))
        if worst > DRAG_PLANT_SLIDE_MAX:
            print(f"FAIL {name}: planted ankle slides {worst:.1f} raw/frame (> {DRAG_PLANT_SLIDE_MAX})")
            bad += 1
        else:
            print(f"PASS {name}: planted ankles slide <= {worst:.1f} raw/frame (<= {DRAG_PLANT_SLIDE_MAX})")
        hands = [(w[8][1] + w[9][1]) * 0.5 for w in worlds]
        if max(hands) > DRAG_HAND_Y_MAX:
            print(f"FAIL {name}: hands too high (max {max(hands):.0f})")
            bad += 1
        else:
            print(f"PASS {name}: hands stay low (max {max(hands):.0f}, min {min(hands):.0f})")

    print(f"  {name}: frames={n} looping={looping} pelvis_end={pel_end:.3f} low={low:.1f}")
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
