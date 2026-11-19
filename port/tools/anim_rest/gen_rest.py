#!/usr/bin/env python3
"""Author guard break-room sit/doze animations for Bunker 3.

Poses are authored in absolute root space, then converted to engine
per-frame deltas at emit time (root_motion.py). These are general
guard anims with getters; they are never placed on hit-reaction lists.
Guard-side only (no Bond hands, no AI).

Seat and facing (for Main / NPC pad placement)
----------------------------------------------
engine units = 0.1 * raw s16 (typical guard scale). 1 engine unit ~= 1 cm.

The chair is a flat seat with no armrests. Seat height is 45 cm =
45 engine units = 450 raw above the floor (Y=0). When seated, root Y
is authored at 450 so the pelvis sits on the seat. Place the pad on
the seat, at that height relative to the floor, facing +Z (chair back
at -Z).

Sit-idle and doze stay on the pad (root XZ = 0). The two stand-up
anims step forward off the seat by STAND_OFF_Z (320 raw = 32 cm) along
+Z, and sit-down starts 32 cm in front of the pad and steps back onto
the seat. After a wake the guard is ~32 cm in front of the pad; place
a standing chr there to play sit-down, or play sit-down after wake.
Do not add a second XZ offset on top of the authored travel.

Getters (ids 43-46) resolve on 007, and off 007 while
portBunker3Active() (same gate as the five takedown ids).
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
CONV = HERE.parent / "anim_converter"
sys.path.insert(0, str(CONV))

from anim_fk import add_angle_u16, fk_frame, load_guard_skeleton, s16  # noqa: E402
from gen_death_common import PORT_SRC, emit_c_anim, load_stocks  # noqa: E402
from keyanim import build_frames, pose_from_key  # noqa: E402
from root_motion import ENGINE_FROM_RAW  # noqa: E402

REPO = Path(__file__).resolve().parents[3]

# v25fix: Bunker 3 seats (Level Designer 30b8d99, bunker3_names.json): all
# 32 normal seats are 44.5 cm (24 BG), no backrests, pad at the seat centre,
# 32 cm clear floor ahead of the front edge (bench half depth 10 BG = 18.5 cm,
# stool 14 BG = 26 cm). 1 engine unit = 1 cm = 10 raw (guard scale).
SEAT_HEIGHT_CM = 44.5
SEAT_Y = SEAT_HEIGHT_CM / ENGINE_FROM_RAW  # 445: the seat SURFACE
# Seated root: the buttocks MESH (pelvis / thigh vertices over the seat) rests
# on the surface. Before, the pelvis JOINT sat at 450 and the mesh was 21 cm
# inside the seat (stored data: lowest butt vertex 240 vs seat 450).
SEAT_ROOT_Y = 656.0
IDLE_ROOT_Y = 1083.0
IDLE_ANKLE_Y = 93.0
FLOOR_Y = 70.0
# Forward stand-off: 32 cm / 32 engine units (mid of the 30-35 cm brief).
# Wake ends this far in front of the pad; sit-down starts here and
# steps back onto the seat.
# v25fix: 25 cm so the standing toes (23.5 cm ahead of the root) stay inside
# Bunker 3's clear floor: bench front edge 18.5 cm + 32 cm = 50.5 cm from the pad.
STAND_OFF_CM = 25.0
STAND_OFF_Z = STAND_OFF_CM / ENGINE_FROM_RAW  # 320

# Flat chair, no armrests. Raw units. Back is at -Z (behind a +Z-facing guard).
CHAIR = {
    "seat_y": SEAT_Y,
    "seat_x0": -200.0,
    "seat_x1": 200.0,
    "seat_z0": -185.0,   # rear edge (bench, pad at the centre)
    "seat_z1": 185.0,    # front edge (bench: 18.5 cm ahead of the pad)
    "seat_thick": 22.0,
    "back_z0": -245.0,   # preview only: Bunker 3 seats have no backrest
    "back_z1": -185.0,
    "back_y0": SEAT_Y,
    "back_y1": 1150.0,   # ~70 cm back
    "leg": 22.0,
}

# Tuned sitting legs: feet near the floor, thighs toward the front of the
# seat, shins roughly down. Offsets are degrees from the stock idle pose.
# v25fix: re-solved for SEAT_ROOT_Y: foot mesh on the floor, butt mesh on
# the seat, toes at most 47 cm ahead of the pad (bench front edge 18.5 cm +
# 32 cm clear floor = 50.5 cm).
SIT_LEGS = {
    "RT_HIP":   [42.4, -94.3, -21.0],
    "RT_KNEE":  [15.6, 116.0, 42.4],
    "LF_HIP":   [-44.1, 83.6, -26.2],
    "LF_KNEE":  [-56.3, -90.5, 16.8],
    "RT_ANKLE": [-0.8, 2.7, 0.4],
    "LF_ANKLE": [-3.6, -2.6, 0.1],
}
SIT_ARMS = {
    "RT_SHOULDER": [6.0, -16.0, -30.0],
    "RT_ELBOW":    [0.0, -18.0, 12.0],
    "LF_SHOULDER": [-6.0, -6.0, -16.0],
    "LF_ELBOW":    [0.0, 10.0, -22.0],
}
SIT_SPINE = {
    "BACK": [-8.0, 0.0, 0.0],
    "NECK": [-6.0, 0.0, 3.0],
}
DOZE_SPINE = {
    # Slump the torso and head only. Do not tilt BASE: the hips hang off
    # the pelvis, and a BASE rotation punches the feet through the floor.
    # Slight recline so the shoulders rest toward the chair back (not
    # through it). The neck drops the chin onto the chest and lolls
    # to the side. Shoulders round forward.
    "BACK": [-8.0, 0.0, 6.0],
    "NECK": [32.0, 16.0, -10.0],
}
# Limp arms, gun sagging on the lap: shoulders rolled forward and
# dropped, elbows loose, hands low on the thighs (not crossing).
DOZE_ARMS = {
    "RT_SHOULDER": [14.0, -6.0, -18.0],
    "RT_ELBOW":    [4.0, -6.0, 18.0],
    "RT_WRIST":    [0.0, 8.0, 10.0],
    "LF_SHOULDER": [-10.0, 4.0, -8.0],
    "LF_ELBOW":    [-4.0, 8.0, -16.0],
    "LF_WRIST":    [0.0, -8.0, -8.0],
}


def _merge(*dicts: dict) -> dict:
    out: dict = {}
    for d in dicts:
        out.update(d)
    return out


def _sit_ddeg(*extra: dict) -> dict:
    return _merge(SIT_LEGS, SIT_ARMS, SIT_SPINE, *extra)


def _doze_ddeg(*extra: dict) -> dict:
    return _merge(SIT_LEGS, DOZE_ARMS, DOZE_SPINE, *extra)


def _key(f: int, ddeg: dict, y: float, ease: str = "ease_in_out", *, z: float = 0.0) -> dict:
    return {
        "f": f,
        "ddeg": ddeg,
        "root": {"x": 0.0, "y": float(y), "z": float(z)},
        "root_yaw_deg": 0.0,
        "ease": ease,
        "pin": "none",
    }


def _standing_idle(idle_frame, z: float) -> dict:
    return pose_from_key(
        idle_frame,
        {"ddeg": {}, "root": {"x": 0, "y": IDLE_ROOT_Y, "z": z}, "root_yaw_deg": 0},
    )


def _idle_and_bones(repo: Path | None = None):
    root = repo or REPO
    bones = load_guard_skeleton(root / "assets/obseg/chr/oliveguard/Model.c")
    idle = load_stocks("idle")["idle"]
    return idle, bones


def _from_keys(idle_frame, bones, keys: list[dict]) -> list[dict]:
    return build_frames({"keys": keys}, idle_frame, bones)


def _copy_fr(fr: dict) -> dict:
    out = {
        "root": list(fr["root"]),
        "joints": [list(j) for j in fr["joints"]],
    }
    if "yaw_deg" in fr:
        out["yaw_deg"] = float(fr["yaw_deg"])
    return out


def _hold_end(frames: list[dict], n: int = 8) -> list[dict]:
    if n <= 0 or not frames:
        return frames
    last = frames[-1]
    keep = frames[:-1]
    held = [_copy_fr(last) for _ in range(n)]
    return keep + held


def _force_frame(dst: dict, src: dict) -> None:
    dst["root"] = list(src["root"])
    dst["joints"] = [list(j) for j in src["joints"]]
    if "yaw_deg" in src:
        dst["yaw_deg"] = float(src["yaw_deg"])


def _add_ddeg(base: dict, delta: dict) -> dict:
    out = {k: list(v) for k, v in base.items()}
    for name, trip in delta.items():
        cur = out.get(name, [0.0, 0.0, 0.0])
        out[name] = [cur[i] + trip[i] for i in range(3)]
    return out


def build_guard_sit_idle(idle_frame, bones) -> list[dict]:
    """Relaxed seated loop: weight shifts, slow breathing, gun on the lap."""
    rest = _sit_ddeg()
    keys = [
        _key(0, rest, SEAT_ROOT_Y),
        # Breathe in, slight right weight, glance right.
        # Do not add more recline — rest BACK already sits just in front of
        # the chair back, and a further negative BACK punches the head through.
        _key(16, _add_ddeg(rest, {
            "BACK": [1.0, 0.0, 2.0],
            "NECK": [1.0, 10.0, 0.0],
            "BASE": [0.0, 0.0, 3.0],
            "RT_SHOULDER": [0.0, -2.0, 0.0],
            "LF_SHOULDER": [0.0, 2.0, 0.0],
        }), SEAT_ROOT_Y),
        # Settle, look forward.
        _key(32, _add_ddeg(rest, {
            "BACK": [1.0, 0.0, 0.0],
            "NECK": [2.0, 0.0, 0.0],
        }), SEAT_ROOT_Y),
        # Breathe out, shift left, small head dip.
        _key(52, _add_ddeg(rest, {
            "BACK": [2.0, 0.0, -2.5],
            "NECK": [-2.0, -8.0, 0.0],
            "BASE": [0.0, 0.0, -3.0],
            "RT_SHOULDER": [0.0, 3.0, 0.0],
            "LF_SHOULDER": [0.0, -2.0, 0.0],
        }), SEAT_ROOT_Y),
        # Hands settle on the lap, look ahead.
        _key(72, _add_ddeg(rest, {
            "BACK": [-1.0, 0.0, 0.0],
            "NECK": [1.0, 4.0, 0.0],
            "RT_ELBOW": [0.0, -3.0, 0.0],
        }), SEAT_ROOT_Y),
        # Return to the rest pose so the loop seam is exact.
        _key(96, rest, SEAT_ROOT_Y),
    ]
    frames = _from_keys(idle_frame, bones, keys)
    # Exact wrap: last frame is a copy of frame 0 (joints and root).
    _force_frame(frames[-1], frames[0])
    return frames


def build_guard_sit_doze(idle_frame, bones) -> list[dict]:
    """Slumped seated sleep: deep breaths, two chin-to-chest nods, a jerk."""
    rest = _doze_ddeg()
    keys = [
        _key(0, rest, SEAT_ROOT_Y),
        # Slow deep breath in: shoulders rise a little, chest lifts.
        _key(22, _add_ddeg(rest, {
            "BACK": [-2.0, 0.0, 2.0],
            "NECK": [2.0, 2.0, 0.0],
            "RT_SHOULDER": [0.0, -4.0, 0.0],
            "LF_SHOULDER": [0.0, -4.0, 0.0],
        }), SEAT_ROOT_Y, "ease_in_out"),
        # Breath out, body sinks, chin heavier.
        _key(40, _add_ddeg(rest, {
            "BACK": [2.0, 0.0, 1.0],
            "NECK": [6.0, -2.0, 0.0],
            "RT_SHOULDER": [2.0, 2.0, 0.0],
            "LF_SHOULDER": [-2.0, 2.0, 0.0],
        }), SEAT_ROOT_Y),
        # First nod-off: chin drops clearly onto the chest, head lolls.
        _key(58, _add_ddeg(rest, {
            "BACK": [-2.0, 0.0, 2.0],
            "NECK": [22.0, 10.0, 4.0],
        }), SEAT_ROOT_Y, "ease_in"),
        _key(68, _add_ddeg(rest, {
            "BACK": [-2.0, 0.0, 2.0],
            "NECK": [24.0, 10.0, 4.0],
        }), SEAT_ROOT_Y, "linear"),
        # Recover a little, still asleep.
        _key(80, _add_ddeg(rest, {
            "NECK": [4.0, 2.0, 0.0],
        }), SEAT_ROOT_Y, "ease_in_out"),
        # Second, deeper nod-off.
        _key(100, _add_ddeg(rest, {
            "BACK": [-3.0, 0.0, 3.0],
            "NECK": [26.0, 12.0, 6.0],
            "RT_SHOULDER": [2.0, 0.0, 2.0],
            "LF_SHOULDER": [-2.0, 0.0, -2.0],
        }), SEAT_ROOT_Y, "ease_in"),
        _key(112, _add_ddeg(rest, {
            "BACK": [-3.0, 0.0, 3.0],
            "NECK": [28.0, 12.0, 6.0],
        }), SEAT_ROOT_Y, "linear"),
        # Small jerk — neck snaps up, shoulders twitch — then sink back.
        _key(122, _add_ddeg(rest, {
            "BACK": [6.0, 0.0, -2.0],
            "NECK": [-22.0, -12.0, 0.0],
            "RT_SHOULDER": [-8.0, 6.0, 6.0],
            "LF_SHOULDER": [6.0, 6.0, -6.0],
        }), SEAT_ROOT_Y, "ease_out"),
        _key(134, _add_ddeg(rest, {
            "NECK": [-2.0, 0.0, 0.0],
        }), SEAT_ROOT_Y, "ease_in_out"),
        _key(144, rest, SEAT_ROOT_Y),
    ]
    frames = _from_keys(idle_frame, bones, keys)
    _force_frame(frames[-1], frames[0])
    return frames


def build_guard_sit_down(idle_frame, bones, sit_idle0: dict) -> list[dict]:
    """Stand idle to seated. Ends on the first frame of guard_sit_idle."""
    sit = _sit_ddeg()
    mid = _merge(
        {n: [v * 0.45 for v in trip] for n, trip in SIT_LEGS.items()},
        {n: [v * 0.35 for v in trip] for n, trip in SIT_ARMS.items()},
        {"BACK": [-6.0, 0.0, 0.0], "NECK": [4.0, 0.0, 0.0]},
    )
    deep = _merge(
        {n: [v * 0.85 for v in trip] for n, trip in SIT_LEGS.items()},
        {n: [v * 0.8 for v in trip] for n, trip in SIT_ARMS.items()},
        {"BACK": [-12.0, 0.0, 0.0], "NECK": [-2.0, 0.0, 0.0]},
    )
    keys = [
        # Standing ~32 cm in front of the seat (pad is on the seat).
        _key(0, {}, IDLE_ROOT_Y, "ease_in_out", z=STAND_OFF_Z),
        # Anticipate: glance back at the chair, soft knees, start the step back.
        _key(10, {
            "NECK": [2.0, -8.0, 0.0],
            "RT_HIP": [0.0, -8.0, 0.0],
            "LF_HIP": [0.0, 8.0, 0.0],
            "RT_KNEE": [0.0, 8.0, 0.0],
            "LF_KNEE": [0.0, -8.0, 0.0],
        }, IDLE_ROOT_Y, "ease_in_out", z=STAND_OFF_Z),
        # Step back toward the chair as the root drops, hands to the lap.
        _key(28, mid, 933.0, "ease_in", z=STAND_OFF_Z * 0.55),
        _key(48, deep, 757.0, "ease_in_out", z=STAND_OFF_Z * 0.18),
        # Arrive on the seat in the rest pose (root XZ 0).
        _key(64, sit, SEAT_ROOT_Y, "ease_out", z=0.0),
    ]
    frames = _from_keys(idle_frame, bones, keys)
    # v25fix: feet planted (IK), one short shuffle back to the seated feet.
    _lock_feet(frames, bones, _ankles(bones, _standing_idle(idle_frame, STAND_OFF_Z)),
               _ankles(bones, sit_idle0), 8, 34)
    frames = _hold_end(frames, 8)
    # Seamless handoff into the sit-idle loop.
    _force_frame(frames[-1], sit_idle0)
    for fr in frames[-8:]:
        _force_frame(fr, sit_idle0)
    return frames


def build_guard_sit_wake_alert(idle_frame, bones, sit_idle0: dict) -> list[dict]:
    """Startled sit-to-stand. Starts on sit_idle f0, ends in stock idle."""
    sit = _sit_ddeg()
    jolt = _add_ddeg(sit, {
        "BACK": [6.0, 0.0, 0.0],
        "NECK": [18.0, 0.0, 0.0],
        "RT_SHOULDER": [-8.0, 6.0, 8.0],
        "LF_SHOULDER": [6.0, 6.0, -8.0],
    })
    # Lean forward and start to unweight the seat; the hip/knee/ankle IK in
    # _lock_feet extends the legs as the root rises so the feet stay down.
    rise = _merge(
        {n: [v * 0.9 for v in trip] for n, trip in SIT_LEGS.items()},
        {n: [v * 0.5 for v in trip] for n, trip in SIT_ARMS.items()},
        {"BACK": [-14.0, 0.0, 0.0], "NECK": [8.0, 0.0, 0.0]},
    )
    almost = _merge(
        {n: [v * 0.45 for v in trip] for n, trip in SIT_LEGS.items()},
        {n: [v * 0.15 for v in trip] for n, trip in SIT_ARMS.items()},
        {"BACK": [-4.0, 0.0, 0.0], "NECK": [2.0, 0.0, 0.0]},
    )
    keys = [
        _key(0, sit, SEAT_ROOT_Y, z=0.0),
        # Startle on the seat, then push up and step forward off the seat.
        _key(8, jolt, SEAT_ROOT_Y, "ease_out", z=0.0),
        _key(18, rise, 730.0, "ease_in", z=STAND_OFF_Z * 0.18),
        _key(36, almost, 906.0, "ease_in_out", z=STAND_OFF_Z * 0.58),
        _key(52, {
            "RT_HIP": [0.0, -10.0, 0.0],
            "LF_HIP": [0.0, 10.0, 0.0],
            "RT_KNEE": [0.0, 8.0, 0.0],
            "LF_KNEE": [0.0, -8.0, 0.0],
        }, 1000.0, "ease_in_out", z=STAND_OFF_Z * 0.88),
        # Exact stock idle, 32 cm in front of the pad, so stock AI can continue.
        _key(66, {}, IDLE_ROOT_Y, "ease_out", z=STAND_OFF_Z),
    ]
    frames = _from_keys(idle_frame, bones, keys)
    _force_frame(frames[0], sit_idle0)
    # v25fix: feet stay planted (IK) while rising, one short shuffle into the
    # idle stance at the stand-off.
    _lock_feet(frames[1:], bones, _ankles(bones, sit_idle0),
               _ankles(bones, _standing_idle(idle_frame, STAND_OFF_Z)), 30, 58)
    frames = _hold_end(frames, 8)
    idle0 = _standing_idle(idle_frame, STAND_OFF_Z)
    for fr in frames[-8:]:
        _force_frame(fr, idle0)
    return frames


def build_guard_sit_doze_wake(idle_frame, bones, doze0: dict) -> list[dict]:
    """Startled wake from the doze pose, then the same forward stand-up."""
    rest = _doze_ddeg()
    sit = _sit_ddeg()
    # Head snaps up, hands grab the gun, still on the seat.
    snap = _add_ddeg(rest, {
        "BACK": [10.0, 0.0, -4.0],
        "NECK": [-28.0, -14.0, 8.0],
        "RT_SHOULDER": [-10.0, 8.0, 8.0],
        "LF_SHOULDER": [8.0, 8.0, -8.0],
        "RT_ELBOW": [0.0, -8.0, 0.0],
        "LF_ELBOW": [0.0, 6.0, 0.0],
    })
    rise = _merge(
        {n: [v * 0.9 for v in trip] for n, trip in SIT_LEGS.items()},
        {n: [v * 0.7 for v in trip] for n, trip in SIT_ARMS.items()},
        {"BACK": [-10.0, 0.0, 0.0], "NECK": [8.0, 0.0, 0.0]},
    )
    almost = _merge(
        {n: [v * 0.45 for v in trip] for n, trip in SIT_LEGS.items()},
        {n: [v * 0.2 for v in trip] for n, trip in SIT_ARMS.items()},
        {"BACK": [-4.0, 0.0, 0.0], "NECK": [2.0, 0.0, 0.0]},
    )
    keys = [
        _key(0, rest, SEAT_ROOT_Y, z=0.0),
        _key(10, snap, SEAT_ROOT_Y, "ease_out", z=0.0),
        # Grab settles into the sit-idle arms, then the same rise as wake_alert.
        _key(16, sit, SEAT_ROOT_Y, "ease_in_out", z=0.0),
        _key(26, rise, 730.0, "ease_in", z=STAND_OFF_Z * 0.18),
        _key(44, almost, 906.0, "ease_in_out", z=STAND_OFF_Z * 0.58),
        _key(60, {
            "RT_HIP": [0.0, -10.0, 0.0],
            "LF_HIP": [0.0, 10.0, 0.0],
            "RT_KNEE": [0.0, 8.0, 0.0],
            "LF_KNEE": [0.0, -8.0, 0.0],
        }, 1000.0, "ease_in_out", z=STAND_OFF_Z * 0.88),
        _key(74, {}, IDLE_ROOT_Y, "ease_out", z=STAND_OFF_Z),
    ]
    frames = _from_keys(idle_frame, bones, keys)
    _force_frame(frames[0], doze0)
    _lock_feet(frames[1:], bones, _ankles(bones, doze0),
               _ankles(bones, _standing_idle(idle_frame, STAND_OFF_Z)), 38, 66)
    frames = _hold_end(frames, 8)
    idle0 = _standing_idle(idle_frame, STAND_OFF_Z)
    for fr in frames[-8:]:
        _force_frame(fr, idle0)
    return frames


SPECS = {
    "guard_sit_idle": {
        "symbol": "port_anim_guard_sit_idle",
        "init_fn": "portAnimGuardSitIdleInit",
        "out": "port_anim_guard_sit_idle.c",
        "looping": True,
        "comment": (
            "Looping relaxed sit on a flat 45 cm chair (no armrests): small "
            "weight shifts and breathing, gun resting on the lap. Root Y is "
            "450 raw (45 cm / 45 engine units) so the pelvis sits on the "
            "seat. Root XZ stays 0. The guard faces +Z; the chair back is "
            "at -Z. Place the pad on the seat, facing away from the back."
        ),
    },
    "guard_sit_doze": {
        "symbol": "port_anim_guard_sit_doze",
        "init_fn": "portAnimGuardSitDozeInit",
        "out": "port_anim_guard_sit_doze.c",
        "looping": True,
        "comment": (
            "Looping slumped seated sleep on the same 45 cm chair: slow "
            "deep breathing, two clear chin-to-chest nod-offs, a small "
            "jerk, limp arms with the gun sagging on the lap. Root Y is "
            "450 raw, XZ 0, facing +Z. Same pad placement as guard_sit_idle."
        ),
    },
    "guard_sit_wake_alert": {
        "symbol": "port_anim_guard_sit_wake_alert",
        "init_fn": "portAnimGuardSitWakeAlertInit",
        "out": "port_anim_guard_sit_wake_alert.c",
        "looping": False,
        "comment": (
            "One-shot startled stand from the seated rest pose to stock "
            "idle, so stock AI can continue. Starts on guard_sit_idle "
            "frame 0. Root Y rises from 656 (seated, butt mesh on a 44.5 cm seat) to the idle 1083; root travels "
            "+Z by 320 raw (32 cm) so the guard ends in front of the seat. "
            "Frame 0 is a zero step. The last frames hold the stock idle pose."
        ),
    },
    "guard_sit_doze_wake": {
        "symbol": "port_anim_guard_sit_doze_wake",
        "init_fn": "portAnimGuardSitDozeWakeInit",
        "out": "port_anim_guard_sit_doze_wake.c",
        "looping": False,
        "comment": (
            "One-shot startled wake from guard_sit_doze frame 0: the head "
            "snaps up, the hands grab the gun, then the same forward "
            "stand-up as guard_sit_wake_alert (root +Z 320 raw / 32 cm), "
            "ending in stock idle. Frame 0 is a zero step."
        ),
    },
    "guard_sit_down": {
        "symbol": "port_anim_guard_sit_down",
        "init_fn": "portAnimGuardSitDownInit",
        "out": "port_anim_guard_sit_down.c",
        "looping": False,
        "comment": (
            "One-shot sit-down from stock idle onto the 45 cm chair, "
            "ending on the first frame of guard_sit_idle so the loop is "
            "seamless. Starts standing 32 cm (320 raw) in front of the "
            "pad and steps back onto the seat (root Y 1083 -> 656). "
            "Frame 0 is a zero step. Facing +Z; place the standing chr "
            "32 cm in front of the seat pad."
        ),
    },
}


def build_all(idle_frame, bones):
    sit_idle = build_guard_sit_idle(idle_frame, bones)
    sit_doze = build_guard_sit_doze(idle_frame, bones)
    sit_down = build_guard_sit_down(idle_frame, bones, sit_idle[0])
    sit_wake = build_guard_sit_wake_alert(idle_frame, bones, sit_idle[0])
    sit_doze_wake = build_guard_sit_doze_wake(idle_frame, bones, sit_doze[0])
    return {
        "guard_sit_idle": sit_idle,
        "guard_sit_doze": sit_doze,
        "guard_sit_down": sit_down,
        "guard_sit_wake_alert": sit_wake,
        "guard_sit_doze_wake": sit_doze_wake,
    }


BUILDERS = {
    "guard_sit_idle": None,
    "guard_sit_doze": None,
    "guard_sit_down": None,
    "guard_sit_wake_alert": None,
    "guard_sit_doze_wake": None,
}


# v25fix: Bunker 3 clear floor ahead of the pad: bench front edge 18.5 cm +
# 32 cm = 50.5 cm (stool 58 cm). test_plausible checks the foot mesh against it.
FEET_AHEAD_MAX = 505.0


_PER = None


def _foot_pts(bones, fr, vis=None):
    """Per foot: ankle joint and toe (the foot mesh vertex furthest ahead,
    or the given vertex indices) in world coordinates; plus the index."""
    import numpy as np
    from footplant import load_part_vertices
    global _PER
    if _PER is None:
        _PER = load_part_vertices(REPO / "assets/obseg/chr/oliveguard/Model.c")
    w = fk_frame(bones, fr)
    out = []
    for ank in (14, 15):
        m = _world_mats(bones, fr)[ank]
        V = np.array(_PER[ank], float) @ m[:3, :3] + m[3, :3]
        t = int(np.argmax(V[:, 2])) if vis is None else vis[ank - 14]
        out.append((list(w[ank]), list(V[t]), t))
    return out


def _world_mats(bones, fr):
    """Joint matrices with the full root (X/Y/Z + yaw 0) for world points."""
    import numpy as np
    from footplant import joint_mats
    m = joint_mats(bones, fr)
    off = np.array([s16(fr["root"][0]), 0.0, s16(fr["root"][2])])
    out = {}
    for j, mj in m.items():
        a = np.array(mj, float)
        a[3, :3] += off
        out[j] = a
    return out


def _ankles(bones, fr):
    return fr  # _lock_feet takes the two end poses


def _lock_feet(frames: list[dict], bones, a_from, a_to, f0: int, f1: int, lift: float = 25.0) -> None:
    """v25fix: plant the feet (ankle AND toe, world X/Y/Z) instead of
    interpolating the legs: a_from up to frame f0, a short shuffle (lift
    `lift` raw) to a_to by f1, a_to after. Per frame a small least-squares IK
    on hip + knee + ankle (offsets from the keyed pose, regularized). Before,
    the interpolated sit legs slid the feet up to 30 cm forward (past Bunker
    3's clear floor) and the toes pivoted with the shin."""
    import numpy as np
    from scipy.optimize import least_squares
    a_from = _foot_pts(bones, a_from)
    a_to = _foot_pts(bones, a_to, [a_from[0][2], a_from[1][2]])
    sides = ((10, 12, 14, 0), (11, 13, 15, 1))
    for f, fr in enumerate(frames):
        u = 0.0 if f <= f0 else 1.0 if f >= f1 else (f - f0) / float(f1 - f0)
        u = u * u * (3.0 - 2.0 * u)
        for hip, knee, ank, k in sides:
            ta = np.array(a_from[k][0]) * (1.0 - u) + np.array(a_to[k][0]) * u
            tt = np.array(a_from[k][1]) * (1.0 - u) + np.array(a_to[k][1]) * u
            up = lift * math.sin(math.pi * u)
            ta[1] += up
            tt[1] += up
            vi = a_from[k][2]
            base = [list(fr["joints"][j]) for j in (hip, knee, ank)]

            def apply(x):
                for n, j in enumerate((hip, knee, ank)):
                    fr["joints"][j] = [add_angle_u16(base[n][i], math.radians(x[3 * n + i])) for i in range(3)]

            def res(x):
                apply(x)
                m = _world_mats(bones, fr)[ank]
                toe = np.array(_PER[ank][vi], float) @ m[:3, :3] + m[3, :3]
                return np.concatenate([m[3, :3] - ta, 0.5 * (toe - tt), 0.15 * x])

            def jac(x):
                r0 = res(x)
                cols = []
                for i in range(9):
                    xi = np.array(x, float)
                    xi[i] += 1.0  # 1 deg (u16 angles: a tiny step reads as 0)
                    cols.append(res(xi) - r0)
                return np.array(cols).T

            sol = least_squares(res, np.zeros(9), jac=jac, max_nfev=60)
            apply(sol.x)


def build_named(name: str, repo: Path | None = None):
    if name not in SPECS:
        raise KeyError(name)
    idle, bones = _idle_and_bones(repo)
    idle_frame = idle["frames_data"][0]
    frames = build_all(idle_frame, bones)[name]
    looping = SPECS[name]["looping"]
    # v25fix: foot MESH on the floor on every frame as stored (the joint-based
    # ankle plant left the toes up to 7.7 cm under the floor mid-rise).
    from gen_death_common import plant_floor
    frames = plant_floor(frames)
    if looping and len(frames) >= 2:
        _force_frame(frames[-1], frames[0])
    return SPECS[name], frames, looping, idle, bones


def chair_of(_name: str | None = None) -> dict:
    return dict(CHAIR)


# Floor reference for check_stored (stored C data): feet on the floor at
# Y = 0 on every frame (the seat is checked separately: seat_check()).
FLOOR = {name: 0.0 for name in SPECS}


def emitted_frames(name: str, repo: Path | None = None) -> list[dict]:
    """Frames exactly as encoded: authored pose -> engine per-frame X/Z/yaw
    deltas (f-2 heading lag, loop-aware: root_motion.authored_to_deltas)."""
    from root_motion import authored_to_deltas
    _spec, authored, looping, _idle, _bones = build_named(name, repo)
    return authored_to_deltas(authored, looping=looping)


def emit_one(name: str, repo: Path | None = None) -> dict:
    spec, authored, looping, idle, bones = build_named(name, repo)
    out_c = PORT_SRC / spec["out"]
    info = emit_c_anim(
        out_c=out_c,
        script="port/tools/anim_rest/gen_rest.py",
        comment=spec["comment"],
        symbol=spec["symbol"],
        init_fn=spec["init_fn"],
        frames=emitted_frames(name, repo),
        stock=idle,
        root_space="engine",
    )
    info["name"] = name
    info["looping"] = looping
    info["authored"] = authored
    info["chair"] = chair_of(name)
    return info


def main() -> int:
    names = sys.argv[1:] or list(SPECS)
    for name in names:
        print(f"==== {name} ====")
        info = emit_one(name)
        print(
            f"  looping={info['looping']} thud={info['thud']} "
            f"frames={info['frames']} seat_y={SEAT_Y}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
