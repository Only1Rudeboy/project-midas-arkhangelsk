#!/usr/bin/env python3
"""idle stand, slower knee buckle, then stock death_forward_face_down."""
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
    lerp_frame,
    load_stocks,
    sample_linear,
    stretch,
)

LEAD = 16
BUCKLE_DST = 70  # stretch early face-down drop so the knees give first


def build_frames(idle, face) -> list[dict]:
    out = []
    a0 = idle["frames_data"][0]
    b0 = face["frames_data"][0]
    for i in range(LEAD):
        t = ease_in_out((i + 1) / LEAD)
        out.append(lerp_frame(a0, b0, t))
    # Slower first half of the face-down (the drop), then the rest at pace.
    mid = 45
    buckle_src = face["frames_data"][: mid + 1]
    out.extend(stretch(buckle_src, BUCKLE_DST, ease=ease_in_out)[1:])
    out.extend(copy_frame(fr) for fr in face["frames_data"][mid + 1 :])
    return out


def intended_frames() -> list[dict]:
    """Frames as emitted (v25fix: feet planted on the floor)."""
    stocks = load_stocks("idle", "death_forward_face_down")
    # GM-13 (5.3): the stock-derived engine root is integrated to pose space and run
    # through the physics pass; the C blob is written from pose (wide root channels).
    import physpass
    import rootmotion
    return plant_floor(physpass.apply("death_knee_faceplant", rootmotion.engine_to_pose(build_frames(stocks["idle"], stocks["death_forward_face_down"])), verbose=False))


def main() -> int:
    stocks = load_stocks("idle", "death_forward_face_down")
    frames = intended_frames()
    emit_c_anim(
        out_c=PORT_SRC / "port_anim_death_knee_faceplant.c",
        script="port/tools/anim_converter/gen_death_knee_faceplant.py",
        comment="Idle stand, slower knee buckle, then stock death_forward_face_down (faceplant).",
        symbol="port_anim_death_knee_faceplant",
        init_fn="portAnimDeathKneeFaceplantInit",
        frames=frames,
        stock=stocks["death_forward_face_down"],
        root_space="pose",
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
