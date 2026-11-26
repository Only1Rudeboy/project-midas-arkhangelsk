#!/usr/bin/env python3
"""Author character deaths from JSON key poses with procedural interpolation.

Keys list joint offsets in degrees from the idle pose, a continuous root
yaw (so a pirouette can turn more than 180°), and optional root XYZ.
Frames between keys are lerp'd (shortest-arc on joint eulers, linear on
root translation, linear on unwrapped yaw) with the arriving key's ease.
Optional per-key pin keeps a planted ankle or the body off the floor.
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from anim_fk import (  # noqa: E402
    add_angle_u16,
    ankle_mid,
    fk_frame,
    load_guard_skeleton,
    rad_to_u16,
    s16,
    u16_to_rad,
)
from gen_death_common import (  # noqa: E402
    ROOT,
    copy_frame,
    ease_in,
    ease_in_out,
    ease_out,
    lerp_frame,
    lerp_s16,
    load_stocks,
    set_root_xyz,
)

JOINT_NAME = {
    1: "BASE",
    2: "BACK",
    3: "NECK",
    4: "RT_SHOULDER",
    5: "LF_SHOULDER",
    6: "RT_ELBOW",
    7: "LF_ELBOW",
    8: "RT_WRIST",
    9: "LF_WRIST",
    10: "RT_HIP",
    11: "LF_HIP",
    12: "RT_KNEE",
    13: "LF_KNEE",
    14: "RT_ANKLE",
    15: "LF_ANKLE",
}
JOINT_ID = {n: i for i, n in JOINT_NAME.items()}

EASE = {
    "linear": lambda t: t,
    "ease_in_out": ease_in_out,
    "ease_in": ease_in,
    "ease_out": ease_out,
}

FLOOR_Y = 70.0
KEYS_DIR = Path(__file__).resolve().parent / "keys"


def _deg_to_u16(deg: float) -> int:
    return rad_to_u16(math.radians(deg))


def _apply_ddeg(base: dict, ddeg: dict) -> dict:
    fr = copy_frame(base)
    for name, triple in ddeg.items():
        if name not in JOINT_ID:
            raise KeyError(f"unknown joint {name}")
        j = JOINT_ID[name]
        e = list(fr["joints"][j])
        for ax, d in enumerate(triple):
            if d:
                e[ax] = add_angle_u16(e[ax], math.radians(float(d)))
        fr["joints"][j] = e
    return fr


def _set_root(fr: dict, root: dict | None, yaw_deg: float | None) -> None:
    if root:
        x = s16(fr["root"][0]) if root.get("x") is None else root["x"]
        y = s16(fr["root"][1]) if root.get("y") is None else root["y"]
        z = s16(fr["root"][2]) if root.get("z") is None else root["z"]
        set_root_xyz(fr, x, y, z)
    if yaw_deg is not None:
        # Keep a continuous yaw in a side channel for interpolation, and
        # store the wrapped u16 on the frame.
        fr["yaw_deg"] = float(yaw_deg)
        fr["root"][3] = _deg_to_u16(yaw_deg)


def pose_from_key(idle: dict, key: dict) -> dict:
    ddeg = key.get("ddeg") or {}
    fr = _apply_ddeg(idle, ddeg)
    yaw = key.get("root_yaw_deg", 0.0)
    _set_root(fr, key.get("root"), yaw)
    return fr


def _lerp_yaw(a_deg: float, b_deg: float, t: float) -> float:
    """Linear yaw, NOT shortest-arc — allows multi-turn pirouettes."""
    return a_deg + (b_deg - a_deg) * t


def lerp_pose(a: dict, b: dict, t: float) -> dict:
    fr = lerp_frame(a, b, t)
    ya = float(a.get("yaw_deg", math.degrees(u16_to_rad(a["root"][3]))))
    yb = float(b.get("yaw_deg", math.degrees(u16_to_rad(b["root"][3]))))
    yaw = _lerp_yaw(ya, yb, t)
    fr["yaw_deg"] = yaw
    fr["root"][3] = _deg_to_u16(yaw)
    return fr


XZ_PINS = ("left_ankle", "right_ankle", "ankles")
MESH_FLOOR_Y = 0.0
_PER = None


def _mesh_low(bones, fr) -> float:
    global _PER
    from footplant import load_part_vertices, mesh_lowest
    if _PER is None:
        _PER = load_part_vertices(ROOT / "assets/obseg/chr/oliveguard/Model.c")
    return mesh_lowest(bones, fr, _PER)[0]


def _pin(fr: dict, bones, kind: str, planted: dict) -> tuple[int, int]:
    """Apply the pin; returns the root X/Z correction it made (ints)."""
    if not kind or kind == "none":
        return 0, 0
    world = fk_frame(bones, fr)
    dx = dy = dz = 0.0
    if kind == "left_ankle":
        tgt = planted["left_ankle"]
        cur = world[15]
        dx, dy, dz = tgt[0] - cur[0], tgt[1] - cur[1], tgt[2] - cur[2]
    elif kind == "right_ankle":
        tgt = planted["right_ankle"]
        cur = world[14]
        dx, dy, dz = tgt[0] - cur[0], tgt[1] - cur[1], tgt[2] - cur[2]
    elif kind == "ankles":
        tgt = planted["ankle_mid"]
        cur = ankle_mid(world)
        dx, dy, dz = tgt[0] - cur[0], tgt[1] - cur[1], tgt[2] - cur[2]
    elif kind == "ankles_y":
        tgt = planted["ankle_mid"]
        cur = ankle_mid(world)
        dy = tgt[1] - cur[1]
    elif kind == "mesh":
        # v25fix: rest the lowest MESH vertex of the oliveguard body on the
        # floor (raises OR lowers). Joint origins alone leave a body lying on
        # its back 10-15 cm in the air (the torso mesh is below its joints).
        dy = MESH_FLOOR_Y - _mesh_low(bones, fr)
    elif kind == "floor":
        # Always rest the lowest joint on the ground (raises OR lowers).
        ys = [world[j][1] for j in list(range(1, 16)) + [16]]
        low = min(ys)
        dy = FLOOR_Y - low
    else:
        raise KeyError(f"unknown pin {kind}")
    fr["root"][0] = (s16(fr["root"][0]) + int(round(dx))) & 0xFFFF
    fr["root"][1] = (s16(fr["root"][1]) + int(round(dy))) & 0xFFFF
    fr["root"][2] = (s16(fr["root"][2]) + int(round(dz))) & 0xFFFF
    # After a plant, lift (never lower) if any joint tunneled the floor.
    if kind in ("left_ankle", "right_ankle", "ankles", "ankles_y"):
        world2 = fk_frame(bones, fr)
        ys = [world2[j][1] for j in list(range(1, 16)) + [16]]
        low = min(ys)
        if low < FLOOR_Y:
            fr["root"][1] = (s16(fr["root"][1]) + int(round(FLOOR_Y - low))) & 0xFFFF
    return int(round(dx)), int(round(dz))


def build_frames(doc: dict, idle: dict, bones) -> list[dict]:
    keys = sorted(doc["keys"], key=lambda k: int(k["f"]))
    if not keys or int(keys[0]["f"]) != 0:
        raise ValueError("first key must be at frame 0")
    stand = fk_frame(bones, idle)
    planted = {
        "left_ankle": stand[15],
        "right_ankle": stand[14],
        "ankle_mid": ankle_mid(stand),
    }
    poses = [(int(k["f"]), pose_from_key(idle, k), k) for k in keys]
    last_f = poses[-1][0]
    out: list[dict] = []
    # v25: when an X/Z-planting pin (ankles / one ankle) hands over to a pin
    # that only fixes Y (ankles_y, floor, none), the last X/Z correction is
    # carried and eased out over the next key segment. Before, the root
    # snapped back to the bare key X/Z in one frame (a 35-42 unit body pop
    # in sit_slide / throat_clutch, also a root-motion spike in the game).
    carry = None  # (dx, dz) of the last X/Z-pinned frame
    fade = None   # (start frame, end frame) of the carry fade
    for i in range(last_f + 1):
        # find surrounding keys
        lo = poses[0]
        hi = poses[-1]
        for a, b in zip(poses, poses[1:]):
            if a[0] <= i <= b[0]:
                lo, hi = a, b
                break
        if i == lo[0] or hi[0] == lo[0]:
            fr = copy_frame(lo[1])
            fr["yaw_deg"] = lo[1].get("yaw_deg", 0.0)
            pin = lo[2].get("pin", "none")
        else:
            t = (i - lo[0]) / (hi[0] - lo[0])
            ease = EASE[hi[2].get("ease", "ease_in_out")]
            fr = lerp_pose(lo[1], hi[1], ease(t))
            # Keep the outgoing pin during the approach so a later "floor"
            # pin cannot slam a raised foot down mid-kick / mid-pirouette.
            pin = lo[2].get("pin", "none")
        if pin in XZ_PINS:
            fade = None
            carry = _pin(fr, bones, pin, planted)
        else:
            if carry is not None and fade is None:
                fade = (lo[0], hi[0]) if hi[0] > lo[0] else (lo[0], lo[0] + 1)
            if fade is not None:
                t = (i - fade[0]) / (fade[1] - fade[0])
                w = 1.0 - ease_in_out(t)
                if w > 0.0:
                    fr["root"][0] = (s16(fr["root"][0]) + int(round(carry[0] * w))) & 0xFFFF
                    fr["root"][2] = (s16(fr["root"][2]) + int(round(carry[1] * w))) & 0xFFFF
                else:
                    carry = fade = None
            _pin(fr, bones, pin, planted)
        out.append(fr)
    return out


def load_key_doc(path: Path) -> dict:
    return json.loads(path.read_text())


def build_named(name: str, repo: Path | None = None) -> tuple[dict, list[dict]]:
    path = KEYS_DIR / f"{name}.json"
    doc = load_key_doc(path)
    bones = load_guard_skeleton((repo or ROOT) / "assets/obseg/chr/oliveguard/Model.c")
    idle = load_stocks("idle")["idle"]["frames_data"][0]
    frames = build_frames(doc, idle, bones)
    # GM-13 (5.3): physics pass (gravity re-timing, secondary motion, impact + flush floor)
    if name.startswith("death_"):
        import physpass
        frames = physpass.apply(name, frames, verbose=False)
    # v25.1: mesh-based foot floor (ankle joints only, root untouched)
    # v25fix: every keyed anim; one-axis pass first for the golden headshot,
    # then the full (1-2 axis, stored-angle) pass for whatever is still low.
    from footplant import ONE_AXIS_ANIMS, PLANT_ANIMS, load_part_vertices, plant_feet, plant_feet_full
    if name in PLANT_ANIMS:
        per = load_part_vertices((repo or ROOT) / "assets/obseg/chr/oliveguard/Model.c")
        if name in ONE_AXIS_ANIMS:
            frames = plant_feet(frames, bones, per)
        frames = plant_feet_full(frames, bones, per, load_stocks("idle")["idle"]["angle_bits"])
    return doc, frames
