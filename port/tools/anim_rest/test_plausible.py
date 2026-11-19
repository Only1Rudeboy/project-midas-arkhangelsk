#!/usr/bin/env python3
"""Offline plausibility for Bunker 3 sit / doze / stand-up anims.

Engine-accumulated root motion and the oliveguard skeleton: no joint
flips, clean loop seams, seated root on the 44.5 cm seat (butt mesh), feet near the
floor, seamless sit_down -> sit_idle, sit_idle -> wake_alert -> idle, and
doze -> doze_wake -> idle. Wake / doze-wake travel +Z off the seat;
sit-down starts in front and steps back. Arms must not cross the torso.
Not the game.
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
from gen_rest import (  # noqa: E402
    BUILDERS,
    CHAIR,
    IDLE_ANKLE_Y,
    IDLE_ROOT_Y,
    SEAT_ROOT_Y,
    SPECS,
    STAND_OFF_Z,
    build_named,
)
from root_motion import accumulate_deltas, authored_to_deltas  # noqa: E402

MAX_JOINT_JUMP_DEG = 22.0
LOOP_SEAM_MULT = 1.6
FLOOR_TOL = 35.0
SEAT_TOL = 8.0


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


def pose_close(a: dict, b: dict, ang_tol=1.0, root_tol=1.5) -> bool:
    for i in range(3):
        if abs(s16(a["root"][i]) - s16(b["root"][i])) > root_tol:
            return False
    for j in range(1, 16):
        for ax in range(3):
            if ang_delta_deg(a["joints"][j][ax], b["joints"][j][ax]) > ang_tol:
                return False
    return True


def count_nods(heads, dip=18.0) -> int:
    """Count distinct chin-drops of at least `dip` raw, each followed by a lift."""
    nods = 0
    peak = heads[0]
    dipped = False
    trough = heads[0]
    for h in heads:
        if not dipped:
            peak = max(peak, h)
            if h <= peak - dip:
                dipped = True
                trough = h
        else:
            trough = min(trough, h)
            if h >= trough + dip * 0.5:
                nods += 1
                dipped = False
                peak = h
    return nods


def arms_cross(worlds, cross_x=80.0):
    """A wrist clearly on the opposite side of the body crosses the torso.

    Wrists may meet near the midline on the lap; that is not a cross.
    """
    for i, w in enumerate(worlds):
        rx, lx = w[8][0], w[9][0]
        if rx < -cross_x or lx > cross_x:
            return i, rx, lx
    return None


def end_still(worlds, nhold=8, tol=2.5) -> int:
    still = 0
    n = len(worlds)
    for i in range(n - nhold, n):
        if max(abs(worlds[i][j][k] - worlds[i - 1][j][k]) for j in worlds[i] for k in range(3)) <= tol:
            still += 1
    return still


def check_one(name: str, bones, cache: dict) -> int:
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
        print(f"FAIL {name}: arm crosses the torso at f{i} (R wrist x={rx:.1f}, L wrist x={lx:.1f})")
        bad += 1
    else:
        print(f"PASS {name}: arms do not cross the torso or legs")

    ankles = [min(w[14][1], w[15][1]) for w in worlds]
    pel = [w[1][1] for w in worlds]
    hands = [(w[8][1] + w[9][1]) * 0.5 for w in worlds]
    if min(ankles) < IDLE_ANKLE_Y - FLOOR_TOL:
        print(f"FAIL {name}: ankles tunnel the floor ({min(ankles):.1f})")
        bad += 1
    else:
        print(f"PASS {name}: ankles stay near the floor ({min(ankles):.1f}..{max(ankles):.1f})")

    if looping:
        bad += check_loop_seam(name, deltas, acc, n)
        if any(abs(s16(fr["root"][1]) - SEAT_ROOT_Y) > SEAT_TOL for fr in authored):
            print(f"FAIL {name}: seated root Y left the 44.5 cm seat (butt mesh)")
            bad += 1
        else:
            print(f"PASS {name}: seated root Y on the 44.5 cm seat (butt mesh) ({SEAT_ROOT_Y:.0f} raw)")
        # Head stays in front of the chair back (world z, pad at origin).
        heads_z = [w[16][2] for w in worlds]
        if min(heads_z) < CHAIR["back_z0"]:
            print(f"FAIL {name}: head goes through the chair back (min z {min(heads_z):.1f}, back {CHAIR['back_z0']})")
            bad += 1
        else:
            print(f"PASS {name}: head stays in front of the chair back (min z {min(heads_z):.1f})")
        # Hands rest near the lap (around seat / mid-thigh), not at standing height.
        if min(hands) > SEAT_ROOT_Y + 250:
            print(f"FAIL {name}: hands are not on the lap (min {min(hands):.1f}, seat {SEAT_ROOT_Y})")
            bad += 1
        else:
            print(f"PASS {name}: hands rest on the lap (min {min(hands):.1f}, seat {SEAT_ROOT_Y:.0f})")
        if abs(pel[0] - SEAT_ROOT_Y) > 8:
            print(f"FAIL {name}: pelvis not on the seat ({pel[0]:.1f} vs {SEAT_ROOT_Y})")
            bad += 1
        else:
            print(f"PASS {name}: pelvis sits at seat height ({pel[0]:.1f})")

    if name == "guard_sit_doze":
        # Clearly asleep: chin drops well below the start, twice per loop.
        heads = [w[16][1] for w in worlds]
        nods = count_nods(heads, dip=18.0)
        if min(heads) > heads[0] - 30:
            print(f"FAIL {name}: nod is too shallow (min {min(heads):.1f}, start {heads[0]:.1f})")
            bad += 1
        elif nods < 2:
            print(f"FAIL {name}: expected two nod-offs, got {nods} (min {min(heads):.1f}, start {heads[0]:.1f})")
            bad += 1
        else:
            print(f"PASS {name}: head nods off {nods} times (min {min(heads):.1f}, start {heads[0]:.1f})")

    if name == "guard_sit_down":
        if abs(pel[0] - IDLE_ROOT_Y) > 8:
            print(f"FAIL {name}: does not start standing (pelvis {pel[0]:.1f})")
            bad += 1
        else:
            print(f"PASS {name}: starts standing (pelvis {pel[0]:.1f})")
        if abs(pel[-1] - SEAT_ROOT_Y) > 8:
            print(f"FAIL {name}: does not end seated (pelvis {pel[-1]:.1f}, seat {SEAT_ROOT_Y})")
            bad += 1
        else:
            print(f"PASS {name}: ends seated (pelvis {pel[-1]:.1f})")
        still = end_still(worlds, 8)
        if still < 6:
            print(f"FAIL {name}: only {still}/8 last frames are still")
            bad += 1
        else:
            print(f"PASS {name}: end hold still ({still}/8)")
        idle_sit = cache.get("guard_sit_idle")
        if idle_sit is None:
            print(f"FAIL {name}: sit_idle not built first")
            bad += 1
        elif not pose_close(authored[-1], idle_sit[0]):
            print(f"FAIL {name}: end pose is not guard_sit_idle frame 0")
            bad += 1
        else:
            print(f"PASS {name}: end pose matches guard_sit_idle frame 0")

    if name == "guard_sit_wake_alert":
        if abs(pel[0] - SEAT_ROOT_Y) > 8:
            print(f"FAIL {name}: does not start seated (pelvis {pel[0]:.1f})")
            bad += 1
        else:
            print(f"PASS {name}: starts seated (pelvis {pel[0]:.1f})")
        if abs(pel[-1] - IDLE_ROOT_Y) > 8:
            print(f"FAIL {name}: does not end standing idle (pelvis {pel[-1]:.1f})")
            bad += 1
        else:
            print(f"PASS {name}: ends standing idle (pelvis {pel[-1]:.1f})")
        still = end_still(worlds, 8)
        if still < 6:
            print(f"FAIL {name}: only {still}/8 last frames are still")
            bad += 1
        else:
            print(f"PASS {name}: end hold still ({still}/8)")
        idle_sit = cache.get("guard_sit_idle")
        if idle_sit is not None and not pose_close(authored[0], idle_sit[0]):
            print(f"FAIL {name}: start pose is not guard_sit_idle frame 0")
            bad += 1
        elif idle_sit is not None:
            print(f"PASS {name}: start pose matches guard_sit_idle frame 0")
        idle0 = idle["frames_data"][0]
        # End should match stock idle joints; root Y is idle, root Z is
        # the stand-off in front of the seat (not a teleport back to 0).
        if not pose_close(authored[-1], {"root": [0, int(IDLE_ROOT_Y), int(STAND_OFF_Z), 0], "joints": idle0["joints"]}, ang_tol=1.5, root_tol=2.0):
            print(f"FAIL {name}: end pose is not stock idle at stand-off Z={STAND_OFF_Z}")
            bad += 1
        else:
            print(f"PASS {name}: end pose matches stock idle at Z={STAND_OFF_Z:.0f} ({STAND_OFF_Z/10:.0f} cm in front of the pad)")

    if name == "guard_sit_doze_wake":
        if abs(pel[0] - SEAT_ROOT_Y) > 8:
            print(f"FAIL {name}: does not start seated (pelvis {pel[0]:.1f})")
            bad += 1
        else:
            print(f"PASS {name}: starts seated (pelvis {pel[0]:.1f})")
        if abs(pel[-1] - IDLE_ROOT_Y) > 8:
            print(f"FAIL {name}: does not end standing idle (pelvis {pel[-1]:.1f})")
            bad += 1
        else:
            print(f"PASS {name}: ends standing idle (pelvis {pel[-1]:.1f})")
        still = end_still(worlds, 8)
        if still < 6:
            print(f"FAIL {name}: only {still}/8 last frames are still")
            bad += 1
        else:
            print(f"PASS {name}: end hold still ({still}/8)")
        doze = cache.get("guard_sit_doze")
        if doze is None:
            print(f"FAIL {name}: sit_doze not built first")
            bad += 1
        elif not pose_close(authored[0], doze[0]):
            print(f"FAIL {name}: start pose is not guard_sit_doze frame 0")
            bad += 1
        else:
            print(f"PASS {name}: start pose matches guard_sit_doze frame 0")
        idle0 = idle["frames_data"][0]
        if not pose_close(authored[-1], {"root": [0, int(IDLE_ROOT_Y), int(STAND_OFF_Z), 0], "joints": idle0["joints"]}, ang_tol=1.5, root_tol=2.0):
            print(f"FAIL {name}: end pose is not stock idle at stand-off Z={STAND_OFF_Z}")
            bad += 1
        else:
            print(f"PASS {name}: end pose matches stock idle at Z={STAND_OFF_Z:.0f} ({STAND_OFF_Z/10:.0f} cm in front of the pad)")

    if name in ("guard_sit_wake_alert", "guard_sit_doze_wake"):
        zs = [s16(fr["root"][2]) for fr in authored]
        if abs(zs[0]) > 2 or abs(zs[-1] - STAND_OFF_Z) > 2:
            print(f"FAIL {name}: root Z {zs[0]:.1f} -> {zs[-1]:.1f}, want 0 -> {STAND_OFF_Z}")
            bad += 1
        else:
            print(f"PASS {name}: root travels +Z {zs[-1] - zs[0]:.0f} raw ({(zs[-1]-zs[0])/10:.0f} cm) off the seat")
    if name == "guard_sit_down":
        zs = [s16(fr["root"][2]) for fr in authored]
        if abs(zs[0] - STAND_OFF_Z) > 2 or abs(zs[-1]) > 2:
            print(f"FAIL {name}: root Z {zs[0]:.1f} -> {zs[-1]:.1f}, want {STAND_OFF_Z} -> 0")
            bad += 1
        else:
            print(f"PASS {name}: root travels -Z {zs[0] - zs[-1]:.0f} raw ({(zs[0]-zs[-1])/10:.0f} cm) onto the seat")

    print(
        f"  {name}: frames={n} looping={looping} "
        f"pel={min(pel):.0f}..{max(pel):.0f} ank={min(ankles):.0f}..{max(ankles):.0f}"
    )
    return bad


def main() -> int:
    bones = load_guard_skeleton(REPO / "assets/obseg/chr/oliveguard/Model.c")
    bad = 0
    cache: dict = {}
    # sit_idle / sit_doze first so sit_down / wake / doze_wake can compare against them.
    order = ["guard_sit_idle", "guard_sit_doze", "guard_sit_down", "guard_sit_wake_alert", "guard_sit_doze_wake"]
    for name in order:
        bad += check_one(name, bones, cache)
    print("test_plausible:", "PASS" if not bad else f"{bad} FAIL")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
