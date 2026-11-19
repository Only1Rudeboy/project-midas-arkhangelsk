#!/usr/bin/env python3
"""Extend the spin of death_backward_spin_face_down_left, then the stock flop."""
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

SPIN_END = 26   # start the flop a little earlier than the stock spin peak
SPIN_DST = 32   # only a slight stretch; stay close to the stock 69-frame length


def build_frames(spin) -> list[dict]:
    src = spin["frames_data"]
    out = stretch(src[: SPIN_END + 1], SPIN_DST, ease=ease_in_out)
    out.extend(copy_frame(fr) for fr in src[SPIN_END + 1 :])
    return out


def intended_frames() -> list[dict]:
    """Frames as emitted (v25fix: feet planted on the floor)."""
    stocks = load_stocks("death_backward_spin_face_down_left")
    return plant_floor(build_frames(stocks["death_backward_spin_face_down_left"]))


def main() -> int:
    stocks = load_stocks("death_backward_spin_face_down_left")
    frames = intended_frames()
    emit_c_anim(
        out_c=PORT_SRC / "port_anim_death_spin_flop.c",
        script="port/tools/anim_converter/gen_death_spin_flop.py",
        comment="Stock backward spin, flop starts a little earlier, length close to the 69-frame original.",
        symbol="port_anim_death_spin_flop",
        init_fn="portAnimDeathSpinFlopInit",
        frames=frames,
        stock=stocks["death_backward_spin_face_down_left"],
        root_space="engine",
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
