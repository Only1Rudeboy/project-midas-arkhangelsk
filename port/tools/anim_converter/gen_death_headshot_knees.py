#!/usr/bin/env python3
"""Head reaction from death_head; legs stay stiff, then slowly give way."""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import anim_fk  # noqa: E402
from anim_fk import ankle_mid, fk_frame, load_guard_skeleton, s16  # noqa: E402
from gen_death_common import (  # noqa: E402
    ROOT,
    LOWER_JOINTS,
    PORT_SRC,
    ease_in_out,
    emit_c_anim,
    plant_floor,
    lerp_u16,
    load_stocks,
    mix_joints,
    root_y,
    sample_linear,
    set_root_y,
    stretch,
)

# Hold stiff legs for a beat, then ease them into death_head's crumpled legs.
LEG_START = 55
LEG_SPAN = 110


FLOOR_Y = 70.0  # keep ankles from punching through while the torso tilts


def build_frames(idle, head, bones=None) -> list[dict]:
    # Slightly stretch death_head so the head beat is readable.
    head_frames = stretch(head["frames_data"], 260)
    idle0 = idle["frames_data"][0]
    out = []
    n = len(head_frames)
    for i, src in enumerate(head_frames):
        if i <= LEG_START:
            t = 0.0
        else:
            t = ease_in_out(min(1.0, (i - LEG_START) / LEG_SPAN))
        # Upper (and BASE/BACK) stay on death_head; lower eulers idle -> head.
        fr = mix_joints(src, idle0, 1.0 - t, LOWER_JOINTS)
        # Delay the root-Y drop to follow the knees, keep head XZ.
        y_head = root_y(src)
        y_idle = root_y(idle0)
        set_root_y(fr, int(round(y_idle + (y_head - y_idle) * t)))
        if bones is not None:
            world = fk_frame(bones, fr)
            mid = ankle_mid(world)
            # Also lift if either ankle is under the floor.
            low = min(world[14][1], world[15][1], mid[1])
            if low < FLOOR_Y:
                fr["root"][1] = (s16(fr["root"][1]) + int(round(FLOOR_Y - low))) & 0xFFFF
        out.append(fr)
    return out


def intended_frames() -> list[dict]:
    """Frames as emitted (v25fix: feet planted on the floor)."""
    stocks = load_stocks("idle", "death_head")
    bones = load_guard_skeleton(ROOT / "assets/obseg/chr/oliveguard/Model.c")
    # GM-13 (5.3): the stock-derived engine root is integrated to pose space and run
    # through the physics pass; the C blob is written from pose (wide root channels).
    import physpass
    import rootmotion
    return plant_floor(physpass.apply("death_headshot_knees", rootmotion.engine_to_pose(build_frames(stocks["idle"], stocks["death_head"], bones)), verbose=False))


def main() -> int:
    stocks = load_stocks("idle", "death_head")
    frames = intended_frames()
    emit_c_anim(
        out_c=PORT_SRC / "port_anim_death_headshot_knees.c",
        script="port/tools/anim_converter/gen_death_headshot_knees.py",
        comment="death_head upper body; legs hold idle, then slowly give and the body drops.",
        symbol="port_anim_death_headshot_knees",
        init_fn="portAnimDeathHeadshotKneesInit",
        frames=frames,
        stock=stocks["death_head"],
        root_space="pose",
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
