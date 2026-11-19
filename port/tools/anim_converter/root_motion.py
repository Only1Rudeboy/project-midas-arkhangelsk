#!/usr/bin/env python3
"""Engine-accurate root-motion encode / decode.

The game (src/game/model.c: modelSetAnimFrame2WithChrStuff around 3118/3124
and modelSetAnimation2 / modelTickAnim) treats root X, Z and yaw as
*per-frame deltas* and root Y as absolute.

XZ rotation heading is lagged. After modelSetAnimation2, flag unk01 is set
and each integer-frame step in WithChrStuff copies pos24 -> pos34, then
prepares the next pos24 by rotating that frame's local XZ delta by
header->unk30. unk30 is only written at the *end* of the call (unk14 is
copied from unk30 later in sub_GAME_7F06D490). With typical playback of
one integer frame per WithChrStuff call (anim speed <= 1), the delta of
frame f is therefore rotated by the facing as of frame f-2, not the
heading after the previous frame. Frames 0, 1 and 2 all use the start
heading (yaw[0] is not applied at anim start). Faster speeds reuse the
same unk30 for several frames inside one call; this helper models the
speed-<=1 case.

    world_x +=  dx * cos(H[f-2]) + dz * sin(H[f-2])
    world_y   =  y_abs
    world_z += -dx * sin(H[f-2]) + dz * cos(H[f-2])
    heading  +=  yaw_delta

Authored poses are absolute (world X/Z and a continuous yaw_deg). Convert
to deltas before encode_anim / emit_c_anim. The preview and tests must
accumulate the same way, otherwise GIFs hide in-game slides and spins.

Scale is *not* baked into the stored s16: the engine multiplies the
decoded translation by model->scale * model->anim_translation_scale.
Typical guards (chr_b.c makeonebody): scale = c_item_entries.scale * 0.1
(1.0 * 0.1 on oliveguard) and anim_translation_scale = pov (1.0), so
engine units = 0.1 * raw. Main's rootmotion_v25 / modelTickAnim harness
uses that unit; stock running is at most 12.6 engine units/frame.

Yaw is the same u16-angle units as joints: radians = u16 * tau / 65536.
A negative authored yaw step is stored as a wrapped u16; the engine adds
it and wraps at 2pi, which is the same as a signed step.
"""
from __future__ import annotations

import math
from typing import Iterable

from anim_fk import rad_to_u16, s16, u16_to_rad, u16_wrap

TAU = 6.2831855

# Guards: model->scale * anim_translation_scale. See module docstring.
ENGINE_FROM_RAW = 0.1
STOCK_MAX_ENGINE_STEP = 12.6


def copy_fr(fr: dict) -> dict:
    out = {
        "root": list(fr["root"]),
        "joints": [list(j) for j in fr["joints"]],
    }
    if "yaw_deg" in fr:
        out["yaw_deg"] = float(fr["yaw_deg"])
    return out


def yaw_deg_of(fr: dict) -> float:
    if "yaw_deg" in fr:
        return float(fr["yaw_deg"])
    return math.degrees(u16_to_rad(fr["root"][3]))


def pos_xyz(fr: dict) -> tuple[float, float, float]:
    r = fr["root"]
    return float(s16(r[0])), float(s16(r[1])), float(s16(r[2]))


def signed_u16_deg(u: int) -> float:
    """Signed degrees for a stored u16 yaw *delta* (or heading)."""
    u = int(u) & 0xFFFF
    deg = (u / 65536.0) * 360.0
    if deg >= 180.0:
        deg -= 360.0
    return deg


def world_to_local(dx: float, dz: float, heading_deg: float) -> tuple[float, float]:
    """Rotate a world XZ delta into the local frame of heading (R(-H))."""
    h = math.radians(heading_deg)
    c, s = math.cos(h), math.sin(h)
    lx = dx * c - dz * s
    lz = dx * s + dz * c
    return lx, lz


def local_to_world(lx: float, lz: float, heading_deg: float) -> tuple[float, float]:
    """Engine rotation of a local XZ delta by a heading (the f-2 facing)."""
    h = math.radians(heading_deg)
    c, s = math.cos(h), math.sin(h)
    wx = lx * c + lz * s
    wz = -lx * s + lz * c
    return wx, wz


def _rot_heading(i: int, src: list[dict], *, looping: bool, n_out: int) -> float:
    """Heading used to rotate the XZ delta of exported frame i (f-2 lag)."""
    if looping and i == 0:
        # Wrap step P[N]-P[N-1] is rotated by the heading of pose N-2.
        if len(src) >= 3:
            return yaw_deg_of(src[-3])
        return yaw_deg_of(src[0])
    if i <= 2:
        return yaw_deg_of(src[0])
    return yaw_deg_of(src[i - 2])


def authored_to_deltas(frames: list[dict], *, looping: bool = False) -> list[dict]:
    """Convert absolute authored roots to engine deltas.

    Y stays absolute. For a non-looping anim, frame 0 X/Z/yaw become 0 so
    the character starts where the game already placed them.

    For a looping anim, `frames` must include a wrap pose at the end
    (length N+1): joints and Y/yaw match frame 0, XZ has advanced by one
    cycle. The exported list has N frames; frame 0's X/Z/yaw delta is the
    wrap-around step (P[N] - P[N-1]), matching stock walking.

    XZ world steps are rotated into the local frame of the heading as of
    frame f-2 (see module docstring), not the previous frame.
    """
    if not frames:
        return []
    src = frames
    n_out = len(src) - 1 if looping else len(src)
    if n_out <= 0:
        raise ValueError("looping conversion needs an extra wrap pose")

    out: list[dict] = []
    for i in range(n_out):
        fr = copy_fr(src[i])
        x, y, z = pos_xyz(src[i])
        h = yaw_deg_of(src[i])
        if looping:
            if i == 0:
                cur_x, cur_y, cur_z = pos_xyz(src[-1])
                cur_h = yaw_deg_of(src[-1])
                prev = src[-2]
            else:
                cur_x, cur_y, cur_z = x, y, z
                cur_h = h
                prev = src[i - 1]
            px, _py, pz = pos_xyz(prev)
            ph = yaw_deg_of(prev)
            rh = _rot_heading(i, src, looping=True, n_out=n_out)
            lx, lz = world_to_local(cur_x - px, cur_z - pz, rh)
            dyaw = cur_h - ph
            fr["root"][0] = u16_wrap(int(round(lx)))
            fr["root"][1] = u16_wrap(int(round(y)))  # absolute Y of this frame
            fr["root"][2] = u16_wrap(int(round(lz)))
            fr["root"][3] = rad_to_u16(math.radians(dyaw))
            fr["yaw_deg"] = dyaw  # signed delta, for debug
            fr["yaw_is_delta"] = True
        else:
            if i == 0:
                fr["root"][0] = 0
                fr["root"][1] = u16_wrap(int(round(y)))
                fr["root"][2] = 0
                fr["root"][3] = 0
                fr["yaw_deg"] = 0.0
                fr["yaw_is_delta"] = True
            else:
                px, _py, pz = pos_xyz(src[i - 1])
                ph = yaw_deg_of(src[i - 1])
                rh = _rot_heading(i, src, looping=False, n_out=n_out)
                lx, lz = world_to_local(x - px, z - pz, rh)
                dyaw = h - ph
                fr["root"][0] = u16_wrap(int(round(lx)))
                fr["root"][1] = u16_wrap(int(round(y)))
                fr["root"][2] = u16_wrap(int(round(lz)))
                fr["root"][3] = rad_to_u16(math.radians(dyaw))
                fr["yaw_deg"] = dyaw
                fr["yaw_is_delta"] = True
        out.append(fr)
    return out


def accumulate_deltas(
    frames: list[dict],
    *,
    start_x: float = 0.0,
    start_z: float = 0.0,
    start_yaw_deg: float = 0.0,
    scale: float = 1.0,
) -> list[dict]:
    """Replay engine root accumulation (f-2 heading lag, speed <= 1).

    Returns absolute-root frame copies. start_x/z/yaw are the model's
    heading and XZ at anim start (usually 0). Y on each frame is taken
    from the encoded absolute channel (then scaled).

    `scale` is an extra preview multiplier and defaults to 1 so FK stays
    in raw anim units. Pass ENGINE_FROM_RAW (0.1) to get engine units.
    """
    x = float(start_x)
    z = float(start_z)
    yaw = float(start_yaw_deg)
    # head_after[k] = heading after arriving at frame k.
    # Frames 0, 1, 2 all rotate with the start heading.
    head_after: list[float] = [float(start_yaw_deg)]
    out: list[dict] = []
    for i, fr in enumerate(frames):
        if i <= 2:
            rh = start_yaw_deg
        else:
            rh = head_after[i - 2]
        dx = s16(fr["root"][0]) * scale
        y = s16(fr["root"][1]) * scale
        dz = s16(fr["root"][2]) * scale
        dyaw = signed_u16_deg(fr["root"][3])
        wx, wz = local_to_world(dx, dz, rh)
        x += wx
        z += wz
        yaw += dyaw
        if i == 0:
            head_after[0] = yaw
        else:
            head_after.append(yaw)
        abs_fr = copy_fr(fr)
        abs_fr["root"][0] = u16_wrap(int(round(x)))
        abs_fr["root"][1] = u16_wrap(int(round(y)))
        abs_fr["root"][2] = u16_wrap(int(round(z)))
        abs_fr["root"][3] = rad_to_u16(math.radians(yaw))
        abs_fr["yaw_deg"] = yaw
        abs_fr["yaw_is_delta"] = False
        abs_fr["accum"] = (x, y, z, yaw)
        out.append(abs_fr)
    return out


def path_of(abs_frames: Iterable[dict]) -> list[tuple[float, float, float, float]]:
    out = []
    for fr in abs_frames:
        if "accum" in fr:
            out.append(fr["accum"])
        else:
            x, y, z = pos_xyz(fr)
            out.append((x, y, z, yaw_deg_of(fr)))
    return out


def path_error(
    intended: list[tuple[float, float, float, float]],
    got: list[tuple[float, float, float, float]],
) -> dict:
    if len(intended) != len(got):
        return {"ok": False, "reason": f"length {len(got)} != {len(intended)}"}
    max_xz = 0.0
    max_y = 0.0
    max_yaw = 0.0
    worst = 0
    for i, (a, b) in enumerate(zip(intended, got)):
        ex = abs(a[0] - b[0])
        ey = abs(a[1] - b[1])
        ez = abs(a[2] - b[2])
        xz = math.hypot(ex, ez)
        dyaw = (a[3] - b[3] + 180.0) % 360.0 - 180.0
        if xz > max_xz:
            max_xz = xz
            worst = i
        if ey > max_y:
            max_y = ey
        if abs(dyaw) > max_yaw:
            max_yaw = abs(dyaw)
    return {
        "ok": True,
        "max_xz": max_xz,
        "max_y": max_y,
        "max_yaw_deg": max_yaw,
        "worst_frame": worst,
        "n": len(intended),
    }
