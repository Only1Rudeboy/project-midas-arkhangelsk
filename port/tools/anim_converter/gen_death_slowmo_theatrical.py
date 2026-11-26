#!/usr/bin/env python3
"""Theatrical slow-motion of death_forward_face_down_hard, with a held hit."""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gen_death_common import (  # noqa: E402
    PORT_SRC,
    copy_frame,
    ease_in_out,
    emit_c_anim,
    plant_floor,
    load_stocks,
    stretch,
)

HOLD = 6
HIT_END = 50     # leave the long upright mid-phase sooner
HIT_DST = 24     # compress the standing hit reaction
FALL_DST = 90    # mild slow-mo on the collapse, not a long theatrical stretch


def build_frames(hard) -> list[dict]:
    src = hard["frames_data"]
    # Short held hit, a compressed standing reaction, then a mildly
    # slowed collapse, finishing with the stock settle on the ground.
    out = [copy_frame(src[0]) for _ in range(HOLD)]
    out.extend(stretch(src[: HIT_END + 1], HIT_DST, ease=ease_in_out)[1:])
    fall = src[HIT_END:-8] if len(src) > HIT_END + 8 else src[HIT_END:]
    out.extend(stretch(fall, FALL_DST, ease=ease_in_out)[1:])
    out.extend(copy_frame(fr) for fr in src[-8:])
    return out


def intended_frames() -> list[dict]:
    """Frames as emitted (v25fix: feet planted on the floor)."""
    stocks = load_stocks("death_forward_face_down_hard")
    # GM-13 (5.3): the stock-derived engine root is integrated to pose space and run
    # through the physics pass; the C blob is written from pose (wide root channels).
    import physpass
    import rootmotion
    return plant_floor(physpass.apply("death_slowmo_theatrical", rootmotion.engine_to_pose(build_frames(stocks["death_forward_face_down_hard"])), verbose=False))


def main() -> int:
    stocks = load_stocks("death_forward_face_down_hard")
    frames = intended_frames()
    emit_c_anim(
        out_c=PORT_SRC / "port_anim_death_slowmo_theatrical.c",
        script="port/tools/anim_converter/gen_death_slowmo_theatrical.py",
        comment="Short held hit, compressed reaction, mildly slowed stock face-down-hard collapse.",
        symbol="port_anim_death_slowmo_theatrical",
        init_fn="portAnimDeathSlowmoInit",
        frames=frames,
        stock=stocks["death_forward_face_down_hard"],
        root_space="pose",
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
