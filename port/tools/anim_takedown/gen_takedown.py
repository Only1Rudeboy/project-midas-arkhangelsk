#!/usr/bin/env python3
"""Author stealth-takedown guard animations (victim, drag, find-body).

Poses are authored in absolute root space (keyanim + pins), then converted
to engine per-frame deltas at emit time (see root_motion.py). These are
general guard anims with getters; they are never placed on hit-reaction
lists. Behavior/AI and Bond hands are out of scope.
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
CONV = HERE.parent / "anim_converter"
sys.path.insert(0, str(CONV))

from anim_fk import fk_frame, load_guard_skeleton, s16  # noqa: E402
from gen_death_common import (  # noqa: E402
    PORT_SRC,
    emit_c_anim,
    load_stocks,
    thud_frame,
)
from keyanim import (  # noqa: E402
    EASE,
    build_frames,
    pose_from_key,
)
from root_motion import ENGINE_FROM_RAW, authored_to_deltas, pos_xyz  # noqa: E402

REPO = Path(__file__).resolve().parents[3]

# Task names -> C symbol / init / comment
SPECS = {
    "takedown_neck_victim": {
        "symbol": "port_anim_guard_takedown_neck",
        "init_fn": "portAnimGuardTakedownNeckInit",
        "out": "port_anim_guard_takedown_neck.c",
        "looping": False,
        "comment": (
            "Stealth neck takedown, victim side: grabbed from behind, short "
            "struggle, head jerks, goes limp and slumps quietly onto the back."
        ),
    },
    "takedown_choke_victim": {
        "symbol": "port_anim_guard_takedown_choke",
        "init_fn": "portAnimGuardTakedownChokeInit",
        "out": "port_anim_guard_takedown_choke.c",
        "looping": False,
        "comment": (
            "Stealth choke takedown, victim side: hands at the throat, a few "
            "small leg kicks, then a slow silent sag onto the back."
        ),
    },
    "body_dragged": {
        "symbol": "port_anim_guard_body_dragged",
        "init_fn": "portAnimGuardBodyDraggedInit",
        "out": "port_anim_guard_body_dragged.c",
        "looping": True,
        "comment": (
            "Looping limp corpse being dragged backward by the shoulders; "
            "heels stay on the ground. Pair with guard_drag_body."
        ),
    },
    "guard_drag_body": {
        "symbol": "port_anim_guard_drag_body",
        "init_fn": "portAnimGuardDragBodyInit",
        "out": "port_anim_guard_drag_body.c",
        "looping": True,
        "comment": (
            "Looping guard bent over, walking backward, hands at the "
            "shoulder height of a lying body. Pair with body_dragged."
        ),
    },
    "guard_find_body": {
        "symbol": "port_anim_guard_find_body",
        "init_fn": "portAnimGuardFindBodyInit",
        "out": "port_anim_guard_find_body.c",
        "looping": False,
        "comment": (
            "Guard startles, crouches to look at a body on the ground, "
            "looks around nervously, then stands back to idle."
        ),
    },
}

# Engine root translation for a typical guard (chr_b.c makeonebody):
# model->scale = c_item_entries.scale * 0.1 (1.0 * 0.1 on oliveguard),
# anim_translation_scale = pov (1.0). Stored s16 is *raw* anim units;
# engine units = raw * ENGINE_FROM_RAW (0.1). Main's rootmotion_v25
# harness (real modelTickAnim) uses that unit. Stock running is at most
# 12.6 engine units/frame; a walk is about 4-6. Drag loops target 3-4.
DRAG_STEP_ENGINE = 3.0
DRAG_STEP_RAW = DRAG_STEP_ENGINE / ENGINE_FROM_RAW  # 30 raw s16 units


def _idle_and_bones(repo: Path | None = None):
    root = repo or REPO
    bones = load_guard_skeleton(root / "assets/obseg/chr/oliveguard/Model.c")
    idle = load_stocks("idle")["idle"]
    return idle, bones


def _from_keys(idle_frame, bones, keys: list[dict]) -> list[dict]:
    doc = {"keys": keys}
    # build_frames expects idle as a single frame dict
    return build_frames(doc, idle_frame, bones)


def _hold_end(frames: list[dict], n: int = 8) -> list[dict]:
    """Freeze the last pose for n frames so a corpse does not creep."""
    if n <= 0 or len(frames) < 2:
        return frames
    last = frames[-1]
    # Drop the last n-1 if we already have them, then append still copies.
    keep = frames[:-1]
    # Ensure we have at least one unique end pose
    held = []
    for _ in range(n):
        fr = {
            "root": list(last["root"]),
            "joints": [list(j) for j in last["joints"]],
        }
        if "yaw_deg" in last:
            fr["yaw_deg"] = last["yaw_deg"]
        held.append(fr)
    return keep + held



def lift_to_floor(frames: list[dict], bones, floor: float = 70.0) -> list[dict]:
    """Raise root Y just enough that no joint tunnels the floor."""
    from anim_fk import u16_wrap
    for fr in frames:
        world = fk_frame(bones, fr)
        low = min(p[1] for p in world.values())
        if low < floor:
            fr["root"][1] = u16_wrap(s16(fr["root"][1]) + int(round(floor - low)))
    return frames


def _lift_feet_mesh(frames: list[dict], bones, ease: int = 8) -> list[dict]:
    """v25fix: raise root Y (eased, never lowered) where the foot MESH dips
    under the floor; ankle turns alone (plant_floor) popped 40-50 deg per frame
    in the grabbed struggle (the victim goes up onto his toes instead)."""
    from anim_fk import u16_wrap
    from footplant import FEET, FOOT_TOL, load_part_vertices, mesh_lowest
    per = load_part_vertices(REPO / "assets/obseg/chr/oliveguard/Model.c")
    target = FOOT_TOL + 2.0
    need = [max(0.0, target - mesh_lowest(bones, fr, per, FEET)[0]) for fr in frames]
    n = len(frames)
    for f in range(n):
        lift = 0.0
        for g in range(max(0, f - ease), min(n, f + ease + 1)):
            w = 1.0 - abs(f - g) / (ease + 1.0)
            w = w * w * (3.0 - 2.0 * w)
            lift = max(lift, need[g] * w)
        if lift > 0.0:
            frames[f]["root"][1] = u16_wrap(s16(frames[f]["root"][1]) + int(math.ceil(lift)))
    return frames


def _origin_rel(frames: list[dict]) -> list[dict]:
    """Shift authored XZ and yaw so frame 0 is at the origin, heading 0."""
    from root_motion import pos_xyz, yaw_deg_of
    from anim_fk import rad_to_u16, u16_wrap

    x0, _y0, z0 = pos_xyz(frames[0])
    h0 = yaw_deg_of(frames[0])
    out = []
    for fr in frames:
        x, y, z = pos_xyz(fr)
        h = yaw_deg_of(fr) - h0
        nf = {
            "root": [
                u16_wrap(int(round(x - x0))),
                u16_wrap(int(round(y))),
                u16_wrap(int(round(z - z0))),
                rad_to_u16(math.radians(h)),
            ],
            "joints": [list(j) for j in fr["joints"]],
            "yaw_deg": h,
        }
        out.append(nf)
    return out


def _carry_plant_xz(frames: list[dict], max_step: float = 80.0) -> list[dict]:
    """Hold XZ when a pin release would snap the root back to the unpinned key.

    keyanim lerps unpinned key roots (idle XZ) and only then pins. When the
    pin changes from a full ankles lock to ankles_y / none / floor, the next
    frame jumps back to the origin. That is 20-30 engine units in one frame,
    above the 12.6 stock cap. Carry the last planted XZ so the body falls
    in place. 80 raw units is 8 engine units — above a struggle step, below
    the snap.
    """
    from anim_fk import u16_wrap

    if len(frames) < 2:
        return frames
    px, _py, pz = pos_xyz(frames[0])
    for i in range(1, len(frames)):
        cx, _y, cz = pos_xyz(frames[i])
        if math.hypot(cx - px, cz - pz) > max_step:
            frames[i]["root"][0] = u16_wrap(int(round(px)))
            frames[i]["root"][2] = u16_wrap(int(round(pz)))
            cx, cz = px, pz
        px, pz = cx, cz
    return frames


# Hands-at-throat vocabulary, taken from the stock-like throat_clutch authoring.
THROAT_ARMS = {
    "LF_SHOULDER": [20, 20, 30],
    "LF_ELBOW": [0, 75, 0],
    "RT_SHOULDER": [40, -90, 0],
    "RT_ELBOW": [0, 0, 0],
}

# Face-up lie with modest Euler offsets from idle (so the fall does not
# take a long-arc hip flip). Both heels stay near the ground, arms limp.
LIE_BACK = {
    "BASE": [-90, 12, -16],
    "BACK": [6, -14, -10],
    "NECK": [-16, -8, -10],
    # v25fix: arms lie ON the floor (stored mesh): the right upper arm was
    # 17.5 cm under it, the left hand 33 cm in the air.
    "RT_SHOULDER": [-8, 6, 100],
    "LF_SHOULDER": [-20, 38, -80],
    "RT_ELBOW": [0, 44, 0],
    "LF_ELBOW": [0, -20, 0],
    "RT_WRIST": [20, 10, 0],
    "LF_WRIST": [-20, -8, 0],
    "RT_HIP": [20, -8, 8],
    "LF_HIP": [-40, -20, 0],
    "RT_KNEE": [0, 8, 0],
    "LF_KNEE": [0, 20, 0],
    "RT_ANKLE": [10, 20, -10],
    "LF_ANKLE": [8, -20, 8],
}


def build_takedown_neck(idle_frame, bones) -> list[dict]:
    # ~3.5 s at 30 fps. Grab, short struggle, limp slump onto the back.
    throat = dict(THROAT_ARMS)
    keys = [
        {"f": 0, "ddeg": {}, "root_yaw_deg": 0, "pin": "ankles"},
        # Grab snaps the head back; arms start up. Fast ease-out.
        {
            "f": 8,
            "ddeg": {
                "NECK": [-22, 4, 4],
                "BASE": [-8, 0, 0],
                "BACK": [-6, 0, 0],
                **{k: [v * 0.6 for v in throat[k]] if k.endswith("SHOULDER") or k.endswith("ELBOW") else v
                   for k, v in throat.items()},
            },
            "root_yaw_deg": 0,
            "pin": "ankles",
            "ease": "ease_out",
        },
        # Struggle: head jerks right, weight to the left, hands at the throat.
        {
            "f": 18,
            "ddeg": {
                "NECK": [-20, 16, 8],
                "BASE": [-10, 5, 3],
                "BACK": [-8, 6, 2],
                **throat,
                "RT_HIP": [0, -8, 2],
                "LF_HIP": [0, 6, 0],
                "RT_KNEE": [0, 10, 0],
                "LF_KNEE": [0, -14, 0],
            },
            "root_yaw_deg": 3,
            "pin": "ankles",
            "ease": "ease_in_out",
        },
        # Jerk the other way, slightly weaker legs.
        {
            "f": 28,
            "ddeg": {
                "NECK": [-24, -14, -6],
                "BASE": [-12, -4, -3],
                "BACK": [-8, -5, -2],
                **throat,
                "RT_HIP": [0, -6, 0],
                "LF_HIP": [0, 10, 0],
                "RT_KNEE": [0, 16, 0],
                "LF_KNEE": [0, -12, 0],
            },
            "root_yaw_deg": -2,
            "pin": "ankles",
            "ease": "ease_in_out",
        },
        # Last twitch, knees softening, torso starting to sag.
        {
            "f": 38,
            "ddeg": {
                "NECK": [-14, 8, 2],
                "BASE": [-18, 2, 0],
                "BACK": [-10, 2, 0],
                "LF_SHOULDER": [16, 16, 24],
                "LF_ELBOW": [0, 60, 0],
                "RT_SHOULDER": [32, -70, 0],
                "RT_ELBOW": [0, 8, 0],
                "RT_HIP": [0, -22, 0],
                "LF_HIP": [0, 20, 0],
                "RT_KNEE": [0, 32, 0],
                "LF_KNEE": [0, -30, 0],
            },
            "root_yaw_deg": 1,
            "pin": "ankles_y",
            "ease": "ease_in_out",
        },
        # Goes limp: arms drop, knees buckle, lean back.
        {
            "f": 50,
            "ddeg": {
                "NECK": [-8, 2, 0],
                "BASE": [-38, 4, 0],
                "BACK": [-12, 0, 0],
                "LF_SHOULDER": [8, 8, 10],
                "LF_ELBOW": [0, 30, 0],
                "RT_SHOULDER": [14, -28, -6],
                "RT_ELBOW": [0, 10, 0],
                "RT_HIP": [4, -55, 4],
                "LF_HIP": [6, 50, -2],
                "RT_KNEE": [0, 70, 0],
                "LF_KNEE": [0, -64, 0],
            },
            "root_yaw_deg": 0,
            "pin": "ankles_y",
            "ease": "ease_in",
        },
        # Sit-back: hips down, legs starting to slide forward.
        {
            "f": 64,
            "ddeg": {
                "NECK": [-8, 0, -4],
                "BASE": [-62, 8, -4],
                "BACK": [-4, -4, -4],
                "RT_SHOULDER": [-15, 8, 40],
                "LF_SHOULDER": [-12, -6, -40],
                "RT_ELBOW": [0, 20, 0],
                "LF_ELBOW": [0, -18, 0],
                "RT_HIP": [10, -40, 6],
                "LF_HIP": [12, 36, -4],
                "RT_KNEE": [0, 50, 0],
                "LF_KNEE": [0, -48, 0],
            },
            "root_yaw_deg": 0,
            "pin": "floor",  # v25fix: was "none" -> 64 cm root Y jump at f65
            "ease": "ease_in_out",
        },
        # Shoulders reach the floor, body laid out on the back.
        {
            "f": 78,
            "ddeg": dict(LIE_BACK),
            "root_yaw_deg": 0,
            "root": {"y": 140},
            "pin": "floor",
            "ease": "ease_out",
        },
        # Soft settle, a little flatter, one arm more open.
        {
            "f": 90,
            "ddeg": dict(LIE_BACK),
            "root_yaw_deg": 0,
            "root": {"y": 130},
            "pin": "floor",
            "ease": "ease_out",
        },
        {
            "f": 98,
            "ddeg": dict(LIE_BACK),
            "root_yaw_deg": 0,
            "root": {"y": 128},
            "pin": "floor",
            "ease": "linear",
        },
    ]
    frames = _from_keys(idle_frame, bones, keys)
    frames = _hold_end(frames, 8)
    return _origin_rel(frames)


def build_takedown_choke(idle_frame, bones) -> list[dict]:
    # Longer, quieter than the neck snap. Hands stay at the throat until late.
    throat = dict(THROAT_ARMS)
    keys = [
        {"f": 0, "ddeg": {}, "root_yaw_deg": 0, "pin": "ankles"},
        # Hands rise to the throat, chin tucked a little, slight lean back.
        {
            "f": 12,
            "ddeg": {
                "NECK": [6, 0, 0],
                "BASE": [-6, 0, 0],
                "BACK": [-4, 0, 0],
                **throat,
            },
            "root_yaw_deg": 0,
            "pin": "ankles",
            "ease": "ease_out",
        },
        # Hold; small weight shift; right leg a short kick.
        {
            "f": 26,
            "ddeg": {
                "NECK": [8, 4, 2],
                "BASE": [-8, 2, 1],
                "BACK": [-5, 2, 0],
                **throat,
                "RT_HIP": [0, -14, 4],
                "LF_HIP": [0, 6, 0],
                "RT_KNEE": [0, 28, 0],
                "LF_KNEE": [0, -8, 0],
            },
            "root_yaw_deg": 2,
            "pin": "ankles",
            "ease": "ease_in_out",
        },
        # Kick recovers, left leg twitches, gradual squat starts.
        {
            "f": 40,
            "ddeg": {
                "NECK": [6, -3, 0],
                "BASE": [-10, -2, -1],
                "BACK": [-6, -2, 0],
                **throat,
                "RT_HIP": [0, -10, 0],
                "LF_HIP": [0, 16, 0],
                "RT_KNEE": [0, 16, 0],
                "LF_KNEE": [0, -30, 0],
            },
            "root_yaw_deg": -1,
            "pin": "ankles",
            "ease": "ease_in_out",
        },
        # Weaker; both knees softer; a last small right kick.
        {
            "f": 56,
            "ddeg": {
                "NECK": [4, 2, 0],
                "BASE": [-16, 2, 0],
                "BACK": [-8, 0, 0],
                "LF_SHOULDER": [18, 18, 28],
                "LF_ELBOW": [0, 72, 0],
                "RT_SHOULDER": [36, -82, 0],
                "RT_ELBOW": [0, 0, 0],
                "RT_HIP": [0, -22, 6],
                "LF_HIP": [0, 18, 0],
                "RT_KNEE": [0, 40, 0],
                "LF_KNEE": [0, -28, 0],
            },
            "root_yaw_deg": 1,
            "pin": "ankles_y",
            "ease": "ease_in_out",
        },
        # Strength leaving; deep squat, hands still at the throat.
        {
            "f": 74,
            "ddeg": {
                "NECK": [2, 0, 0],
                "BASE": [-28, 2, 0],
                "BACK": [-10, 0, 0],
                "LF_SHOULDER": [16, 14, 22],
                "LF_ELBOW": [0, 60, 0],
                "RT_SHOULDER": [28, -64, -4],
                "RT_ELBOW": [0, 6, 0],
                "RT_HIP": [0, -48, 0],
                "LF_HIP": [0, 44, 0],
                "RT_KNEE": [0, 68, 0],
                "LF_KNEE": [0, -62, 0],
            },
            "root_yaw_deg": 0,
            "pin": "ankles_y",
            "ease": "ease_in_out",
        },
        # Hands fall, body sags back.
        {
            "f": 92,
            "ddeg": {
                "NECK": [-6, 0, -2],
                "BASE": [-50, 6, -2],
                "BACK": [-8, -2, -2],
                "RT_SHOULDER": [-8, 6, 30],
                "LF_SHOULDER": [-8, -6, -30],
                "RT_ELBOW": [0, 18, 0],
                "LF_ELBOW": [0, -16, 0],
                "RT_HIP": [8, -50, 4],
                "LF_HIP": [10, 46, -4],
                "RT_KNEE": [0, 58, 0],
                "LF_KNEE": [0, -54, 0],
            },
            "root_yaw_deg": 0,
            "pin": "floor",  # v25fix: was "none" -> 57 cm root Y jump at f93
            "ease": "ease_in",
        },
        # Onto the back.
        {
            "f": 108,
            "ddeg": dict(LIE_BACK),
            "root_yaw_deg": 0,
            "root": {"y": 138},
            "pin": "floor",
            "ease": "ease_out",
        },
        {
            "f": 120,
            "ddeg": dict(LIE_BACK),
            "root_yaw_deg": 0,
            "root": {"y": 130},
            "pin": "floor",
            "ease": "ease_out",
        },
        {
            "f": 128,
            "ddeg": dict(LIE_BACK),
            "root_yaw_deg": 0,
            "root": {"y": 128},
            "pin": "floor",
            "ease": "linear",
        },
    ]
    frames = _from_keys(idle_frame, bones, keys)
    frames = _hold_end(frames, 8)
    return _origin_rel(frames)


def build_guard_find_body(idle_frame, bones) -> list[dict]:
    keys = [
        {"f": 0, "ddeg": {}, "root_yaw_deg": 0, "pin": "ankles"},
        # Startle: short backward lean, shoulders up, head pulls back.
        {
            "f": 7,
            "ddeg": {
                "NECK": [-10, 4, 0],
                "BASE": [-6, 0, 0],
                "BACK": [-4, 0, 0],
                "RT_SHOULDER": [0, 0, 12],
                "LF_SHOULDER": [0, 0, -14],
                "RT_HIP": [0, -4, 0],
                "LF_HIP": [0, 4, 0],
            },
            "root_yaw_deg": 0,
            "pin": "ankles",
            "ease": "ease_out",
        },
        # Recover, start looking down at the body in front.
        {
            "f": 16,
            "ddeg": {
                "NECK": [10, 0, 0],
                "BASE": [8, 0, 0],
                "BACK": [6, 0, 0],
                "RT_SHOULDER": [0, 0, 4],
                "LF_SHOULDER": [0, 0, -4],
            },
            "root_yaw_deg": 0,
            "pin": "ankles",
            "ease": "ease_in_out",
        },
        # Crouch and lean to inspect.
        {
            "f": 32,
            "ddeg": {
                "BASE": [28, 0, 0],
                "BACK": [12, 0, 0],
                "NECK": [20, 0, 0],
                "RT_HIP": [0, -25, 0],
                "LF_HIP": [0, 25, 0],
                "RT_KNEE": [0, 55, 0],
                "LF_KNEE": [0, -55, 0],
                "RT_SHOULDER": [0, 0, 8],
                "LF_SHOULDER": [0, 0, -8],
            },
            "root_yaw_deg": 0,
            "pin": "ankles",
            "ease": "ease_in_out",
        },
        # Look left, still crouched.
        {
            "f": 48,
            "ddeg": {
                "BASE": [26, -4, 0],
                "BACK": [10, -8, 0],
                "NECK": [14, -36, 0],
                "RT_HIP": [0, -24, 0],
                "LF_HIP": [0, 26, 0],
                "RT_KNEE": [0, 54, 0],
                "LF_KNEE": [0, -56, 0],
                "RT_SHOULDER": [0, 0, 6],
                "LF_SHOULDER": [0, 0, -4],
            },
            "root_yaw_deg": -4,
            "pin": "ankles",
            "ease": "ease_in_out",
        },
        # Look right, a little more nervous.
        {
            "f": 66,
            "ddeg": {
                "BASE": [26, 5, 0],
                "BACK": [10, 8, 0],
                "NECK": [12, 40, 0],
                "RT_HIP": [0, -26, 0],
                "LF_HIP": [0, 24, 0],
                "RT_KNEE": [0, 56, 0],
                "LF_KNEE": [0, -54, 0],
                "RT_SHOULDER": [0, 0, 4],
                "LF_SHOULDER": [0, 0, -6],
            },
            "root_yaw_deg": 5,
            "pin": "ankles",
            "ease": "ease_in_out",
        },
        # Eyes back on the body.
        {
            "f": 80,
            "ddeg": {
                "BASE": [28, 0, 0],
                "BACK": [12, 0, 0],
                "NECK": [18, 0, 0],
                "RT_HIP": [0, -25, 0],
                "LF_HIP": [0, 25, 0],
                "RT_KNEE": [0, 55, 0],
                "LF_KNEE": [0, -55, 0],
            },
            "root_yaw_deg": 0,
            "pin": "ankles",
            "ease": "ease_in_out",
        },
        # Stand up, ease out of the squat.
        {
            "f": 96,
            "ddeg": {
                "BASE": [8, 0, 0],
                "BACK": [4, 0, 0],
                "NECK": [4, 0, 0],
                "RT_HIP": [0, -8, 0],
                "LF_HIP": [0, 8, 0],
                "RT_KNEE": [0, 16, 0],
                "LF_KNEE": [0, -16, 0],
            },
            "root_yaw_deg": 0,
            "pin": "ankles",
            "ease": "ease_in_out",
        },
        # Back to idle.
        {
            "f": 110,
            "ddeg": {},
            "root_yaw_deg": 0,
            "pin": "ankles",
            "ease": "ease_out",
        },
        {
            "f": 116,
            "ddeg": {},
            "root_yaw_deg": 0,
            "pin": "ankles",
            "ease": "linear",
        },
    ]
    frames = _from_keys(idle_frame, bones, keys)
    return _origin_rel(frames)


def build_body_dragged(idle_frame, bones) -> list[dict]:
    """N+1 authored poses: limp face-up body sliding backward in -Z."""
    n = 28
    step = -DRAG_STEP_RAW
    from keyanim import _pin
    from anim_fk import u16_wrap

    # Bake one settled lie pose (floor-pinned once), then add only tiny
    # limb lag and a 3-unit Y bob so the pin cannot jack the body up.
    base_key = {
        "ddeg": dict(LIE_BACK),
        "root_yaw_deg": 0,
        "root": {"x": 0, "y": 130, "z": 0},
        "pin": "floor",
    }
    base_fr = pose_from_key(idle_frame, base_key)
    _pin(fr := base_fr, bones, "floor", {
        "left_ankle": (0, 0, 0),
        "right_ankle": (0, 0, 0),
        "ankle_mid": (0, 0, 0),
    })
    y0 = float(s16(base_fr["root"][1]))

    frames = []
    for i in range(n + 1):
        ph = 2.0 * math.pi * (i % n) / n
        ddeg = dict(LIE_BACK)
        if i != n:
            ddeg["BASE"] = [
                LIE_BACK["BASE"][0],
                LIE_BACK["BASE"][1] + 1.0 * math.sin(ph),
                LIE_BACK["BASE"][2] + 1.5 * math.sin(ph),
            ]
            ddeg["NECK"] = [
                LIE_BACK["NECK"][0] + 1.5 * math.sin(ph + 0.4),
                LIE_BACK["NECK"][1],
                LIE_BACK["NECK"][2] + 1.0 * math.sin(ph),
            ]
            ddeg["RT_KNEE"] = [0, LIE_BACK["RT_KNEE"][1] + 4 * math.sin(ph), 0]
            ddeg["LF_KNEE"] = [0, LIE_BACK["LF_KNEE"][1] + 4 * math.sin(ph + 0.7), 0]
            ddeg["RT_SHOULDER"] = [
                LIE_BACK["RT_SHOULDER"][0],
                LIE_BACK["RT_SHOULDER"][1] + 2 * math.sin(ph + 0.8),
                LIE_BACK["RT_SHOULDER"][2],
            ]
            ddeg["LF_SHOULDER"] = [
                LIE_BACK["LF_SHOULDER"][0],
                LIE_BACK["LF_SHOULDER"][1] + 2 * math.sin(ph + 1.0),
                LIE_BACK["LF_SHOULDER"][2],
            ]
        y = y0 + 3.0 * math.sin(ph)
        z = step * i
        if i == n:
            ddeg = dict(LIE_BACK)
            y = y0
        key = {
            "ddeg": ddeg,
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y, "z": z},
        }
        fr = pose_from_key(idle_frame, key)
        fr["root"][0] = 0
        fr["root"][1] = u16_wrap(int(round(y)))
        fr["root"][2] = u16_wrap(int(round(z)))
        fr["yaw_deg"] = 0.0
        frames.append(fr)
    return _origin_rel(frames)


def build_guard_drag_body(idle_frame, bones) -> list[dict]:
    """N+1 authored poses: bent-over backward walk, hands low in front."""
    n = 32
    step = -DRAG_STEP_RAW  # 3.0 engine units/frame; match body_dragged
    from keyanim import _pin, ankle_mid

    stand = fk_frame(bones, idle_frame)
    planted0 = {
        "left_ankle": stand[15],
        "right_ankle": stand[14],
        "ankle_mid": ankle_mid(stand),
    }

    def stance(i, z):
        ph = 2.0 * math.pi * (i % n) / n
        # Two steps per cycle: left plant on first half, right on second.
        # Hip/knee sinusoids around a deep bent-over squat.
        swing = math.sin(ph)
        # Right lag: phase 0
        rt_hip = -28 - 12 * swing
        lf_hip = 28 + 12 * swing
        # Knee bends more on the swinging side.
        rt_knee = 55 + 18 * max(0.0, swing)
        lf_knee = -55 - 18 * max(0.0, -swing)
        # Weight: body slightly toward the planted side.
        base_z = 3.0 * math.sin(ph + math.pi / 2)
        ddeg = {
            "BASE": [62, 0, base_z],
            "BACK": [14, 0, 0],
            "NECK": [12 + 3 * math.sin(ph * 0.5), 4 * math.sin(ph), 0],
            "RT_HIP": [0, rt_hip - 2, 4],
            "LF_HIP": [0, lf_hip + 2, -4],
            "RT_KNEE": [0, rt_knee + 4, 0],
            "LF_KNEE": [0, lf_knee - 4, 0],
            "RT_ANKLE": [6, 8 * math.sin(ph), -4],
            "LF_ANKLE": [6, -8 * math.sin(ph), 4],
            "RT_SHOULDER": [15, 4 * math.sin(ph), 8],
            "LF_SHOULDER": [15, -4 * math.sin(ph), -8],
            "RT_ELBOW": [0, 15, 0],
            "LF_ELBOW": [0, -15, 0],
        }
        return ddeg

    frames = []
    for i in range(n + 1):
        z = step * i
        ddeg = stance(0, 0) if i == n else stance(i, z)
        if i == n:
            # Exact joint match with frame 0, translation advanced.
            ddeg = frames[0]["_ddeg"]
        key = {
            "ddeg": ddeg,
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": 542, "z": z},
            "pin": "none",
            "ease": "linear",
        }
        fr = pose_from_key(idle_frame, key)
        # Plant the supporting foot in XZ during mid-stance to kill slide.
        # Left plant: frames ~2..14, right plant: ~18..30.
        ii = i % n
        pin = "none"
        if 3 <= ii <= 13:
            pin = "left_ankle"
        elif 19 <= ii <= 29:
            pin = "right_ankle"
        else:
            pin = "ankles_y"
        if i == n:
            pin = "none"
        # Track planted world positions from frame 0's stance after first pin.
        if i == 0:
            _pin(fr, bones, "ankles", planted0)
            w0 = fk_frame(bones, fr)
            planted = {
                "left_ankle": w0[15],
                "right_ankle": w0[14],
                "ankle_mid": ankle_mid(w0),
            }
            # After the first pin, remember the start XZ as the walk origin
            # and re-apply our intended Z path relative to that later.
            frames_planted = planted
        else:
            planted = frames_planted
            _pin(fr, bones, pin, planted)
        # Reassert the intended backward Z, keep pin-adjusted X and Y.
        from anim_fk import u16_wrap
        # For a backward walk the planted foot should stay while the pelvis
        # travels -Z. Overwriting Z would re-introduce slide. So we do NOT
        # force Z here; the pin owns the contact. We only set Z on the wrap
        # and on frames without a hard plant, by adding the cycle travel
        # after the fact... Actually without forcing Z the character may
        # walk in place. Better: compute the desired planted-ankle world
        # position as start_ankle + (0,0,z_travel_of_that_foot=0 during plant).
        #
        # Simpler quality path: do not pin XZ; ease a clean -Z translation
        # and accept a small amount of foot slide if the step cycle is
        # close. Then a post-pass IK-locks the plant foot by moving root.
        fr["yaw_deg"] = 0.0
        fr["_ddeg"] = ddeg
        frames.append(fr)

    # Post-pass: uniform -Z travel at DRAG_STEP_RAW (3.0 engine units/frame).
    # An earlier plant-lock moved the root to keep a foot planted, then
    # released it and the pelvis jumped ~330 raw (33 engine units) — above
    # the 12.6 stock cap. Keep the root path smooth; the hip/knee cycle
    # carries the backward shuffle. A little foot slide is preferable to
    # a teleport that fails Main's harness.
    from anim_fk import u16_wrap

    x0, y_ref, z0 = s16(frames[0]["root"][0]), s16(frames[0]["root"][1]), s16(frames[0]["root"][2])
    for i, fr in enumerate(frames):
        z = z0 + step * i
        fr["root"][0] = u16_wrap(int(round(x0)))
        fr["root"][2] = u16_wrap(int(round(z)))
        fr["yaw_deg"] = 0.0

    # Periodic root Y so the loop does not hitch: a small walk bob around
    # the median height, wrapping back to frame 0.
    ys = [s16(fr["root"][1]) for fr in frames[:n]]
    y_mid = sorted(ys)[len(ys) // 2]
    for i, fr in enumerate(frames[:n]):
        ph = 2.0 * math.pi * i / n
        fr["root"][1] = u16_wrap(int(round(y_mid + 5.0 * math.sin(2 * ph))))
        fr["yaw_deg"] = 0.0

    # Wrap pose: joints of 0, XZ = start + cycle, Y matches frame 0.
    wrap = {
        "root": [
            u16_wrap(int(round(s16(frames[0]["root"][0])))),
            frames[0]["root"][1],
            u16_wrap(int(round(s16(frames[0]["root"][2]) + step * n))),
            0,
        ],
        "joints": [list(j) for j in frames[0]["joints"]],
        "yaw_deg": 0.0,
    }
    # Replace the extra pose.
    frames[n] = wrap
    for fr in frames:
        fr.pop("_ddeg", None)
    return _origin_rel(frames)


# v25fix review: guard_drag_body's feet skated with the pelvis (the planted
# left ankle slid up to 46 raw/frame, the right foot never reached the
# floor, 4.5 cm above it all cycle). Legs re-solved by IK onto a foot-locked
# backward shuffle under the unchanged pelvis / upper body / hands / root
# path: each foot steps twice per 32 f cycle (480 raw = 48 cm per step at
# the 30 raw/frame drag speed), 10 f planted (fixed on the floor, stock idle
# sole), 6 f swing with a 45 raw lift, 2 f double support between steps.
DRAG_SWING = {"LF": (0, 8), "RT": (8, 16)}   # + 16: second step
DRAG_PLANT_REL = -600.0   # planted ankle Z vs root at touch-down (raw)
DRAG_LIFT = 35.0
DRAG_KNEE_W = 0.0
DRAG_RAISE = 300.0
DRAG_BOB = 10.0


def _drag_feet_locked(frames: list[dict]) -> list[dict]:
    sys.path.insert(0, str(HERE.parent / "anim_b3idle"))
    import idlekit as I
    import numpy as np
    import posekit as PK
    n = len(frames) - 1
    step = s16(frames[1]["root"][2]) - s16(frames[0]["root"][2])   # -30
    period = n // 2
    stance = period - (DRAG_SWING["LF"][1] - DRAG_SWING["LF"][0])
    foot0 = I._foot0()
    p0 = [PK.from_frame(f) for f in frames]
    xs = {}
    for side, j in (("RT", 14), ("LF", 15)):
        xs[side] = float(np.mean([PK.fk(p)[j][1][0] - p.root[0] for p in p0[:n]]))

    def target(i, side, j):
        rz = s16(frames[i]["root"][2])
        a, b = DRAG_SWING[side]
        k = (i - a) % period          # frames since this foot's lift
        sw = b - a
        lift_rel = DRAG_PLANT_REL - step * stance     # rel Z at lift (> plant)
        if k < sw:                                    # swing: lift -> next plant
            t = (k) / float(sw)
            u = t * t * (3 - 2 * t)
            z_lift = rz - step * k + lift_rel         # where it lifted (world)
            z_plant = z_lift + step * period          # one stride on
            z = z_lift * (1 - u) + z_plant * u
            y = foot0[j][0][1] + DRAG_LIFT * math.sin(math.pi * t)
        else:                                         # planted since k = sw
            z = rz - step * (k - sw) + DRAG_PLANT_REL
            y = foot0[j][0][1]
        pos = np.array([p0[i].root[0] + xs[side], y, z])
        return pos, foot0[j][1]

    if DRAG_RAISE:
        # pelvis up DRAG_RAISE raw; the trunk bends further and the arms
        # re-reach so both hands stay on the authored (victim) grip points
        # (lift_to_floor had bobbed the root Y by ~10 cm with the old
        # kneeling legs; the pelvis now runs at the lowest of those + the
        # raise with a 1 cm step bob, the hands follow the same offset)
        up = []
        prevu = None
        y_lo = min(p.root[1] for p in p0[:n])
        for i in range(n):
            Wa = PK.fk(p0[i])
            q = p0[i].copy()
            y_new = y_lo + DRAG_RAISE + DRAG_BOB * math.cos(2.0 * math.pi * i / (period / 2.0))
            dy = y_new - q.root[1]
            q.root = q.root + np.array([0.0, dy, 0.0])
            pins = [(j, Wa[j][1] + np.array([0.0, dy - DRAG_RAISE, 0.0]), Wa[j][0], 1.0) for j in (8, 9)]
            q = I.pin_frame(q, pins, ["BACK", "RT_SHOULDER", "LF_SHOULDER", "RT_ELBOW", "LF_ELBOW",
                                      "RT_WRIST", "LF_WRIST"], w=60.0, prev=prevu, nfev=200)
            prevu = q
            up.append(q)
        up.append(up[0])
        p0 = up
    out = [dict(f) for f in frames]
    prev = None
    sol = [None] * n
    for rep in range(2):
        for i in range(n):
            pins = [(j, *target(i, side, j), 1.0) for side, j in (("RT", 14), ("LF", 15))]
            # soft knee pins at the authored knees keep the legs trailing
            # back (shins clear of the floor) instead of kneeling
            Wa = PK.fk(p0[i])
            pins += [(j, Wa[j][1], None, DRAG_KNEE_W) for j in (12, 13)]
            sol[i] = I.pin_frame(p0[i], pins, I.LEGS, w=100.0, prev=prev, nfev=200)
            prev = sol[i]
    for i in range(n + 1):
        q = sol[i % n]
        fr = PK.to_frame(q)
        out[i] = dict(frames[i])
        js = [list(v) for v in frames[i]["joints"]]
        for j in (list(range(2, 16)) if DRAG_RAISE else range(10, 16)):
            js[j] = list(fr["joints"][j])
        if DRAG_RAISE:
            out[i]["root"] = list(frames[i]["root"])
            out[i]["root"][1] = fr["root"][1]
        out[i]["joints"] = js
    return out


BUILDERS = {
    "takedown_neck_victim": build_takedown_neck,
    "takedown_choke_victim": build_takedown_choke,
    "body_dragged": build_body_dragged,
    "guard_drag_body": build_guard_drag_body,
    "guard_find_body": build_guard_find_body,
}


def build_named(name: str, repo: Path | None = None):
    if name not in BUILDERS:
        raise KeyError(name)
    idle, bones = _idle_and_bones(repo)
    idle_frame = idle["frames_data"][0]
    frames = BUILDERS[name](idle_frame, bones)
    # One-shots: hold XZ across pin-release snaps (see _carry_plant_xz).
    if not SPECS[name]["looping"]:
        frames = _carry_plant_xz(frames)
    frames = lift_to_floor(frames, bones, floor=70.0)
    if name == "guard_drag_body":
        frames = _drag_feet_locked(frames)
    # v25fix: foot MESH (not the ankle joint) on the floor on every frame as
    # stored (kneeling toes / dragged heels sank up to 13.5 cm).
    from gen_death_common import plant_floor
    if name in ("takedown_neck_victim", "takedown_choke_victim"):
        frames = _lift_feet_mesh(frames, bones)
    frames = plant_floor(frames)
    if SPECS[name]["looping"] and len(frames) >= 2:
        frames[-1]["joints"] = [list(j) for j in frames[0]["joints"]]
    # After a lift, keep a looping wrap pose's Y in sync with frame 0.
    if SPECS[name]["looping"] and len(frames) >= 2:
        # builders include a wrap pose at the end (N+1 frames).
        # If the last pose is the wrap, match its Y to frame 0.
        frames[-1]["root"][1] = frames[0]["root"][1]
    return SPECS[name], frames, SPECS[name]["looping"], idle, bones


# Floor reference for check_stored (stored C data): every takedown anim is
# on the floor at Y = 0 (the foot / body mesh limits apply on every frame).
FLOOR = {name: 0.0 for name in SPECS}


def emitted_frames(name: str, repo: Path | None = None) -> list[dict]:
    """Frames exactly as encoded: authored pose -> engine per-frame X/Z/yaw
    deltas (f-2 heading lag, loop-aware: root_motion.authored_to_deltas)."""
    _spec, authored, looping, _idle, _bones = build_named(name, repo)
    return authored_to_deltas(authored, looping=looping)


def emit_one(name: str, repo: Path | None = None) -> dict:
    spec, authored, looping, idle, _bones = build_named(name, repo)
    out_c = PORT_SRC / spec["out"]
    info = emit_c_anim(
        out_c=out_c,
        script="port/tools/anim_takedown/gen_takedown.py",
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
    return info


def main() -> int:
    names = sys.argv[1:] or list(SPECS)
    for name in names:
        print(f"==== {name} ====")
        info = emit_one(name)
        print(f"  looping={info['looping']} thud={info['thud']} frames={info['frames']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
