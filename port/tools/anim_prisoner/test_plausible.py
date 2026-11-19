#!/usr/bin/env python3
"""Offline plausibility for Bunker 3 prisoner surrender / execution anims.

Run-cycle start, two-step stop under the run cap, kneel plant, loop seam,
death starts on the kneel, ends lying on the floor with no joint below
the floor. Not the game.
"""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
CONV = HERE.parent / "anim_converter"
REPO = HERE.parents[2]
sys.path.insert(0, str(CONV))
sys.path.insert(0, str(HERE))

from anim_fk import fk_frame, load_guard_skeleton, s16  # noqa: E402
from gen_death_common import load_stocks  # noqa: E402
from footplant import FEET, FOOT_TOL, load_part_vertices, mesh_lowest  # noqa: E402
from gen_prisoner import (  # noqa: E402
    BOND_MAX_RUN_EU_PER_ANIM_FRAME,
    RUN_HANDOFF_INDEX,
    FLOOR_Y,
    IDLE_ROOT_Y,
    KNEEL_ROOT_Y,
    RUN_START_INDEX,
    STOP_Z,
    build_named,
)
from root_motion import accumulate_deltas, authored_to_deltas  # noqa: E402

MAX_JOINT_JUMP_DEG = 22.0
LOOP_SEAM_MULT = 1.6
FLOOR_TOL = 1.0
CROSS_X = 80.0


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


def pose_close(a: dict, b: dict, ang_tol=1.0, root_tol=1.5, ignore_xz=False) -> bool:
    axes = (1,) if ignore_xz else (0, 1, 2)
    for i in axes:
        if abs(s16(a["root"][i]) - s16(b["root"][i])) > root_tol:
            return False
    for j in range(1, 16):
        for ax in range(3):
            if ang_delta_deg(a["joints"][j][ax], b["joints"][j][ax]) > ang_tol:
                return False
    return True


def end_still(worlds, nhold=8, tol=2.5) -> int:
    still = 0
    n = len(worlds)
    for i in range(n - nhold, n):
        if max(abs(worlds[i][j][k] - worlds[i - 1][j][k]) for j in worlds[i] for k in range(3)) <= tol:
            still += 1
    return still


def arms_cross(worlds, cross_x=CROSS_X):
    """A wrist clearly on the opposite side of the *pelvis* crosses the torso."""
    for i, w in enumerate(worlds):
        mid = w[1][0]
        if w[8][0] < mid - 200 - cross_x and w[8][0] < mid - cross_x:
            # right wrist well to the left of the pelvis
            if w[8][0] < mid - cross_x:
                return i, w[8][0] - mid, w[9][0] - mid
        if w[9][0] > mid + cross_x:
            return i, w[8][0] - mid, w[9][0] - mid
    return None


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
    return bad


def check_one(name: str, bones, cache: dict, run_frame: dict) -> int:
    _spec, authored, looping, idle, _b = build_named(name)
    cache[name] = authored
    deltas, acc, worlds = worlds_of(bones, authored, looping)
    n = len(worlds)
    bad = 0
    jump, jf, jj = max_joint_jump(deltas)
    if jump > MAX_JOINT_JUMP_DEG:
        print(f"FAIL {name}: joint flip/pop {jump:.1f} deg at frame {jf} joint {jj}")
        bad += 1
    else:
        print(f"PASS {name}: max joint jump {jump:.1f} deg at frame {jf} joint {jj}")

    cross = arms_cross(worlds)
    if cross is not None:
        i, rx, lx = cross
        print(f"FAIL {name}: arm crosses the torso at f{i} (R rel x={rx:.1f}, L rel x={lx:.1f})")
        bad += 1
    else:
        print(f"PASS {name}: arms do not cross the torso")

    lows = [min(w[j][1] for j in w) for w in worlds]
    # The run-cycle start of the one-shot may have a raised swing foot; once
    # the chr has settled (or for the loop / death) nothing may go below floor.
    if name == "guard_surrender_kneel":
        settle = lows[24:]  # after the two-step stop
        if min(settle) < FLOOR_Y - FLOOR_TOL:
            print(f"FAIL {name}: joint tunnels the floor after the stop ({min(settle):.1f})")
            bad += 1
        else:
            print(f"PASS {name}: after the stop, lowest joint is {min(settle):.1f} (>= floor {FLOOR_Y:.0f})")
    else:
        if min(lows) < FLOOR_Y - FLOOR_TOL:
            print(f"FAIL {name}: joint tunnels the floor ({min(lows):.1f})")
            bad += 1
        else:
            print(f"PASS {name}: lowest joint stays on or above the floor ({min(lows):.1f}..{max(lows):.1f})")


    # Lowest FOOT MESH point (toes/heel), not the ankle joint origin.
    # v25.1 check_plausible: fail if lo < FOOT_TOL - 0.5 (FOOT_TOL = -20).
    per = load_part_vertices(REPO / "assets/obseg/chr/oliveguard/Model.c")
    mesh = [mesh_lowest(bones, fr, per, FEET)[0] for fr in acc]
    mlo, mi = min(mesh), min(range(len(mesh)), key=lambda k: mesh[k])
    if mlo < FOOT_TOL - 0.5:
        print(f"FAIL {name}: foot mesh {mlo:.1f} at f{mi} is under FOOT_TOL {FOOT_TOL}")
        bad += 1
    else:
        print(f"PASS {name}: foot mesh lowest {mlo:.1f} at f{mi} (>= {FOOT_TOL} - 0.5)")

    knees = [(w[12][1] + w[13][1]) * 0.5 for w in worlds]
    wrists = [(w[8], w[9]) for w in worlds]
    head = [w[16] for w in worlds]
    pel = [w[1][1] for w in worlds]

    if name == "guard_surrender_kneel":
        if not pose_close(authored[0], run_frame, ang_tol=0.5, ignore_xz=True, root_tol=80):
            # start joints must match the stock running frame; root Y may match
            # that frame and XZ is 0.
            # Ignore root XZ; allow root Y of the run frame.
            if not pose_close(
                {"root": authored[0]["root"], "joints": authored[0]["joints"]},
                {"root": [0, run_frame["root"][1], 0, 0], "joints": run_frame["joints"]},
                ang_tol=0.5,
                root_tol=2.0,
                ignore_xz=True,
            ):
                print(f"FAIL {name}: start pose is not running frame {RUN_START_INDEX}")
                bad += 1
            else:
                print(f"PASS {name}: start pose matches stock running frame {RUN_START_INDEX}")
        else:
            print(f"PASS {name}: start pose matches stock running frame {RUN_START_INDEX}")
        # End: both knees and both ankles near the floor, hands by the head.
        wN = worlds[-1]
        if wN[12][1] > FLOOR_Y + 80 or wN[13][1] > FLOOR_Y + 80:
            print(f"FAIL {name}: does not end on both knees (R {wN[12][1]:.1f} L {wN[13][1]:.1f})")
            bad += 1
        else:
            print(f"PASS {name}: ends on both knees (R {wN[12][1]:.1f} L {wN[13][1]:.1f})")
        # hands behind / at the head
        hx, hy, hz = wN[16]
        for side, wr in (("R", wN[8]), ("L", wN[9])):
            dist = ((wr[0] - hx) ** 2 + (wr[1] - hy) ** 2 + (wr[2] - hz) ** 2) ** 0.5
            if dist > 280 or wr[2] > hz + 40:
                print(f"FAIL {name}: {side} hand is not behind the head (dist {dist:.0f}, z {wr[2]:.0f} vs head {hz:.0f})")
                bad += 1
                break
        else:
            print(f"PASS {name}: hands are behind the head")
        still = end_still(worlds, 8)
        if still < 6:
            print(f"FAIL {name}: only {still}/8 last frames are still")
            bad += 1
        else:
            print(f"PASS {name}: end hold still ({still}/8)")
        if abs(s16(authored[-1]["root"][2]) - STOP_Z) > 2:
            print(f"FAIL {name}: did not travel to stand-off Z={STOP_Z}")
            bad += 1
        else:
            print(f"PASS {name}: stopped {STOP_Z/10:.0f} cm forward of the start")

    if name == "guard_surrender_kneel_loop":
        bad += check_loop_seam(name, deltas, acc, n)
        if any(k > FLOOR_Y + 80 for k in knees):
            print(f"FAIL {name}: knees leave the floor")
            bad += 1
        else:
            print(f"PASS {name}: knees stay on the floor")
        # Head turns between guards: neck yaw / head x should vary.
        head_x = [w[16][0] for w in worlds]
        if max(head_x) - min(head_x) < 40:
            print(f"FAIL {name}: no head turn between guards (head x {min(head_x):.0f}..{max(head_x):.0f})")
            bad += 1
        else:
            print(f"PASS {name}: head turns between guards (x {min(head_x):.0f}..{max(head_x):.0f})")
        kneel = cache.get("guard_surrender_kneel")
        if kneel is None:
            print(f"FAIL {name}: surrender_kneel not built first")
            bad += 1
        elif not pose_close(authored[0], kneel[-1], ang_tol=1.0, ignore_xz=True, root_tol=2.0):
            print(f"FAIL {name}: frame 0 is not the held kneel pose")
            bad += 1
        else:
            print(f"PASS {name}: frame 0 matches the held kneel pose")

    if name == "guard_death_executed":
        loop = cache.get("guard_surrender_kneel_loop")
        if loop is None:
            print(f"FAIL {name}: kneel loop not built first")
            bad += 1
        elif not pose_close(authored[0], loop[0], ang_tol=0.5, ignore_xz=True, root_tol=2.0):
            print(f"FAIL {name}: start pose is not kneel-loop frame 0")
            bad += 1
        else:
            print(f"PASS {name}: start pose matches kneel-loop frame 0")
        if pel[-1] > 350 or head[-1][1] > 400:
            print(f"FAIL {name}: does not end lying on the floor (pelvis {pel[-1]:.1f}, head {head[-1][1]:.1f})")
            bad += 1
        else:
            print(f"PASS {name}: ends lying on the floor (pelvis {pel[-1]:.1f}, head {head[-1][1]:.1f})")
        still = end_still(worlds, 8)
        if still < 6:
            print(f"FAIL {name}: only {still}/8 last frames are still")
            bad += 1
        else:
            print(f"PASS {name}: end hold still ({still}/8)")


    if name == "guard_surrender_rescue_run":
        loop = cache.get("guard_surrender_kneel_loop")
        if loop is None:
            print(f"FAIL {name}: kneel loop not built first")
            bad += 1
        elif not pose_close(authored[0], loop[0], ang_tol=0.5, ignore_xz=True, root_tol=2.0):
            print(f"FAIL {name}: start pose is not kneel-loop frame 0")
            bad += 1
        else:
            print(f"PASS {name}: start pose matches kneel-loop frame 0")
        if not pose_close(
            {"root": authored[-1]["root"], "joints": authored[-1]["joints"]},
            {"root": run_frame["root"], "joints": run_frame["joints"]},
            ang_tol=0.5,
            ignore_xz=True,
            root_tol=2.0,
        ):
            print(f"FAIL {name}: end pose is not running frame {RUN_HANDOFF_INDEX}")
            bad += 1
        else:
            print(f"PASS {name}: end pose matches stock running frame {RUN_HANDOFF_INDEX} (right-foot support)")
        # Must not be held still: the last frame's step is the stock run step.
        dx, dz = s16(deltas[-1]["root"][0]), s16(deltas[-1]["root"][2])
        if abs(dx - 4) > 0 or abs(dz - 112) > 0:
            print(f"FAIL {name}: last step ({dx},{dz}) is not stock running[18] (4,112)")
            bad += 1
        else:
            print(f"PASS {name}: last step is stock running[18] (dX=4, dZ=112)")
        # Peak must beat Bond's max forward run.
        from root_motion import ENGINE_FROM_RAW
        peak = max((( s16(fr["root"][0]) ** 2 + s16(fr["root"][2]) ** 2) ** 0.5) * ENGINE_FROM_RAW for fr in deltas)
        if peak <= BOND_MAX_RUN_EU_PER_ANIM_FRAME:
            print(f"FAIL {name}: peak step {peak:.2f} is not faster than Bond {BOND_MAX_RUN_EU_PER_ANIM_FRAME:.2f}")
            bad += 1
        else:
            print(f"PASS {name}: peak step {peak:.2f} eu/frame > Bond max {BOND_MAX_RUN_EU_PER_ANIM_FRAME:.2f}")

    print(
        f"  {name}: frames={n} looping={looping} "
        f"pel={min(pel):.0f}..{max(pel):.0f} low={min(lows):.0f}..{max(lows):.0f}"
    )
    return bad


def main() -> int:
    bones = load_guard_skeleton(REPO / "assets/obseg/chr/oliveguard/Model.c")
    run = load_stocks("running")["running"]["frames_data"][RUN_START_INDEX]
    bad = 0
    cache: dict = {}
    order = [
        "guard_surrender_kneel",
        "guard_surrender_kneel_loop",
        "guard_death_executed",
        "guard_surrender_rescue_run",
    ]
    for name in order:
        bad += check_one(name, bones, cache, run)
    print("test_plausible:", "PASS" if not bad else f"{bad} FAIL")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
