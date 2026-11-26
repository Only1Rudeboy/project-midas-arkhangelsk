#!/usr/bin/env python3
"""Procedural wobble, then a softened backward collapse around the feet."""
from __future__ import annotations

import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import anim_fk  # noqa: E402
from anim_fk import (  # noqa: E402
    add_angle_u16,
    ankle_mid,
    fk_frame,
    load_guard_skeleton,
    s16,
    u16_to_rad,
)
from gen_death_common import (  # noqa: E402
    PORT_SRC,
    ROOT,
    copy_frame,
    ease_in,
    mix_joints,
    emit_c_anim,
    plant_floor,
    load_stocks,
)

WOBBLE = 40
FALL = 40
SETTLE = 12
# Short of a rigid 90° plank; knees and spine take the rest.
FALL_ANGLE = math.radians(80)
FLOOR_Y = 70.0


def _pin_feet(fr, bones, pivot):
    """Translate root so the ankle midpoint returns to `pivot`."""
    world = fk_frame(bones, fr)
    mid = ankle_mid(world)
    dx = pivot[0] - mid[0]
    dy = pivot[1] - mid[1]
    dz = pivot[2] - mid[2]
    fr["root"][0] = (s16(fr["root"][0]) + int(round(dx))) & 0xFFFF
    fr["root"][1] = (s16(fr["root"][1]) + int(round(dy))) & 0xFFFF
    fr["root"][2] = (s16(fr["root"][2]) + int(round(dz))) & 0xFFFF


def _lift_floor(fr, bones, floor=FLOOR_Y):
    """If any joint tunneled, lift (do not lower)."""
    world = fk_frame(bones, fr)
    ys = [world[j][1] for j in list(range(1, 16)) + [16]]
    low = min(ys)
    if low < floor:
        fr["root"][1] = (s16(fr["root"][1]) + int(round(floor - low))) & 0xFFFF


def _ang_diff(target, current):
    """Shortest signed radian delta from current u16 to target radians."""
    cur = u16_to_rad(current)
    d = (target - cur + math.pi) % (2 * math.pi) - math.pi
    return d


def build_frames(idle, bones, arm_rest=None) -> list[dict]:
    base = copy_frame(idle["frames_data"][0])
    stand = fk_frame(bones, base)
    pivot = list(ankle_mid(stand))
    out = []

    # Growing wobble on BASE and BACK — then fall from this pose, no
    # full re-straightening back to idle.
    for i in range(WOBBLE):
        t = i / max(WOBBLE - 1, 1)
        # Slow, heavy stagger — not a high-frequency head snap.
        amp = (0.12 + 0.70 * t) * math.radians(16)
        ox = amp * math.sin(2 * math.pi * 1.8 * t) + 0.12 * amp * math.sin(2 * math.pi * 3.2 * t)
        oz = 0.85 * amp * math.sin(2 * math.pi * 1.3 * t + 0.5)
        oy = 0.25 * amp * math.sin(2 * math.pi * 1.1 * t)
        fr = copy_frame(base)
        bx, by, bz = fr["joints"][1]
        fr["joints"][1] = [add_angle_u16(bx, ox), add_angle_u16(by, oy), add_angle_u16(bz, oz)]
        cx, cy, cz = fr["joints"][2]
        fr["joints"][2] = [
            add_angle_u16(cx, ox * 0.45),
            add_angle_u16(cy, oy * 0.4),
            add_angle_u16(cz, oz * 0.45),
        ]
        _pin_feet(fr, bones, pivot)
        out.append(fr)

    last_wobble = copy_frame(out[-1])
    idle_bx = u16_to_rad(base["joints"][1][0])
    target_bx = idle_bx + FALL_ANGLE
    remain = _ang_diff(target_bx, last_wobble["joints"][1][0])

    for i in range(1, FALL + 1):
        t = ease_in(i / FALL)
        fr = copy_frame(last_wobble)
        # Fade the leftover wobble twist as the body goes down.
        fade = 1.0 - t
        bx, by, bz = fr["joints"][1]
        # Re-blend BASE Y/Z toward idle, add the fall pitch on X.
        ibx, iby, ibz = base["joints"][1]
        fr["joints"][1] = [
            add_angle_u16(bx, remain * t),
            add_angle_u16(iby, (u16_to_rad(by) - u16_to_rad(iby)) * fade),
            add_angle_u16(ibz, (u16_to_rad(bz) - u16_to_rad(ibz)) * fade),
        ]
        # Spine crumples, not a rigid plank.
        cx, cy, cz = fr["joints"][2]
        fr["joints"][2] = [
            add_angle_u16(cx, math.radians(22) * t),
            cy,
            cz,
        ]
        nx, ny, nz = fr["joints"][3]
        fr["joints"][3] = [add_angle_u16(nx, math.radians(10) * t), ny, nz]
        # Knees and hips give so the fall is a collapse, not a board.
        rh = list(fr["joints"][10])
        lh = list(fr["joints"][11])
        rk = list(fr["joints"][12])
        lk = list(fr["joints"][13])
        fr["joints"][10] = [rh[0], add_angle_u16(rh[1], math.radians(-18) * t), rh[2]]
        fr["joints"][11] = [lh[0], add_angle_u16(lh[1], math.radians(18) * t), lh[2]]
        fr["joints"][12] = [rk[0], add_angle_u16(rk[1], math.radians(42) * t), rk[2]]
        fr["joints"][13] = [lk[0], add_angle_u16(lk[1], math.radians(-42) * t), lk[2]]
        if arm_rest is not None:
            fr = mix_joints(fr, arm_rest, t, {4, 5, 6, 7, 8, 9})
        _pin_feet(fr, bones, pivot)
        _lift_floor(fr, bones)
        out.append(fr)

    fallen = copy_frame(out[-1])
    world = fk_frame(bones, fallen)
    high = max(world[1][1], world[3][1], world[16][1])
    drop = max(0.0, min(20.0, high - (FLOOR_Y + 50.0)))
    for i in range(SETTLE):
        t = (i + 1) / SETTLE
        fr = copy_frame(fallen)
        fade = (1.0 - t) ** 2
        if fade > 0.05:
            bx, by, bz = fr["joints"][1]
            fr["joints"][1] = [
                add_angle_u16(bx, math.radians(0.6) * fade * math.sin(i * 0.9)),
                by,
                add_angle_u16(bz, math.radians(0.4) * fade * math.cos(i * 0.8)),
            ]
        _pin_feet(fr, bones, pivot)
        fr["root"][1] = (s16(fr["root"][1]) - int(round(drop * t))) & 0xFFFF
        _lift_floor(fr, bones)
        out.append(fr)
    return out


def intended_frames() -> list[dict]:
    """Frames as emitted (v25fix: feet planted on the floor)."""
    stocks = load_stocks("idle", "death_head")
    bones = load_guard_skeleton(ROOT / "assets/obseg/chr/oliveguard/Model.c")
    arm_rest = copy_frame(stocks["death_head"]["frames_data"][-1])
    import physpass  # GM-13 (5.3): gravity re-timing, secondary motion, impact + flush floor
    return plant_floor(physpass.apply("death_timber", build_frames(stocks["idle"], bones, arm_rest=arm_rest), verbose=False))


def main() -> int:
    stocks = load_stocks("idle", "death_head")
    bones = load_guard_skeleton(ROOT / "assets/obseg/chr/oliveguard/Model.c")
    frames = intended_frames()
    world = fk_frame(bones, frames[-1])
    print(
        f"timber end: baseY={world[1][1]:.1f} ankleY={min(world[14][1], world[15][1]):.1f} "
        f"headY={world[16][1]:.1f} neckY={world[3][1]:.1f}"
    )
    emit_c_anim(
        out_c=PORT_SRC / "port_anim_death_timber.c",
        script="port/tools/anim_converter/gen_death_timber.py",
        comment="Growing wobble, then a shortened collapse with knee and spine bend, pinned at the feet.",
        symbol="port_anim_death_timber",
        init_fn="portAnimDeathTimberInit",
        frames=frames,
        stock=stocks["idle"],
        root_space="pose",
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
