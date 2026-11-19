#!/usr/bin/env python3
"""Emit RAM-resident C blobs from authored JSON key files."""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gen_death_common import PORT_SRC, emit_c_anim, load_stocks, thud_frame  # noqa: E402
from keyanim import KEYS_DIR, build_named  # noqa: E402


def emit_one(name: str) -> None:
    doc, frames = build_named(name)
    idle = load_stocks("idle")["idle"]
    thud = thud_frame(frames)
    out_c = PORT_SRC / f"port_anim_{name}.c"
    emit_c_anim(
        out_c=out_c,
        script="port/tools/anim_converter/gen_death_from_keys.py",
        comment=doc.get("comment", name),
        symbol=doc["symbol"],
        init_fn=doc["init_fn"],
        frames=frames,
        stock=idle,
        root_space="pose",
    )
    print(f"  thud={thud} frames={len(frames)}")


def main() -> int:
    names = sys.argv[1:]
    if not names:
        names = sorted(p.stem for p in KEYS_DIR.glob("*.json"))
    for name in names:
        print(f"==== {name} ====")
        emit_one(name)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
