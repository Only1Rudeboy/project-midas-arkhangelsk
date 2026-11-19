#!/usr/bin/env python3
"""SurBunk v4.3.1 (Rudi 02:00 "Bond steht im Heli drin, da muss Platz sein, dann springt er einfach raus"):
Bond stands upright in the heli cabin (floor 0.80 m, roof 2.85 m), steps to the open sliding door and jumps out
onto the snow. One original anim on Bond's skeleton (Bunker 3 Bond kit, stock poses), ext id 80 BOND_HELI_CABIN:

  f0-15   stands in the cabin (stock idle_unarmed f0, a slow breath, weight on both feet) while the door slides open
  f15-26  one step towards the door (right foot to the sill: a shortened stock walking_unarmed stride)
  f26-30  gathers in the door: half crouch under the door top (2.65 m), leans out
  f30-94  the v4.3 jump from its ready pose on (gen_helijump.build() frames 14..77): coil, push-off (f37),
          airborne arc, touch-down (f62) with the knees giving, stands, ends in stock idle_unarmed f0

Root X/Z stay 0: the game carries the step (f15-26) and the leap (f37-f62) and drives the frame from the intro
clock (port_surbunk_intro.c: push-off GE_SBBEAT_PUSH 10.4 s, touch-down GE_SBBEAT_LAND 11.2 s). Root Y is relative
to the stand (the engine keeps the boots on the chr ground, the game puts the ground on the cabin floor)."""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "anim_b3bond"))
sys.path.insert(0, str(HERE.parent / "anim_b3guard"))
sys.path.insert(0, str(HERE.parent / "anim_converter"))
import numpy as np  # noqa: E402

import gen_b3bond as G  # noqa: E402
import b3keys as B  # noqa: E402
import gen_helijump as J  # noqa: E402
from gen_death_common import PORT_SRC, emit_c_anim  # noqa: E402

STAND_END, STEP_END, GATHER_END = 15, 26, 30
RAIL_Y, RAIL_Z = 1790.0, -60.0   # grab rail vs his boots / pelvis (raw true units, ~1 mm)
JUMP_FROM = J.READY                      # 14: the v4.3 jump's ready pose
JA = GATHER_END + (21 - JUMP_FROM)       # 37 push-off (v4.3 JA 21)
JB = GATHER_END + (46 - JUMP_FROM)       # 62 touch-down (v4.3 JB 46)


def stride_pose(t):
    """a short step: stock walking_unarmed at its right-heel contact, blended t towards the stand"""
    stand = G.bpose("idle_unarmed", 0)
    walk = G.bpose("walking_unarmed", 0)
    return G.blend(stand, walk, t)


def build():
    jump = J.build()
    stand = G.bpose("idle_unarmed", 0)
    ready = jump[JUMP_FROM]
    breath = stand.copy()
    breath.dd["BACK"] = breath.dd["BACK"] + np.array([-2.5, 0.0, 0.0])
    breath.dd["NECK"] = breath.dd["NECK"] + np.array([1.5, 0.0, 0.0])
    # v4.3.2 (Rudi 03:49 "Bond hält sich am Türrahmen/Griff fest"): while the door opens in the hover he holds the
    # cabin's overhead grab rail (heli_mesh: x 0.55 m, 1.82 m over the floor, along the cabin) with the nose-side
    # hand (-X); he stands 0.64 m inside the door plane, the rail runs 6 cm behind his shoulders
    arm = ["LF_SHOULDER", "LF_ELBOW", "LF_WRIST"]
    rail = lambda dx: [(9, "palm", np.array([-300.0 + dx, RAIL_Y, RAIL_Z]), 1.0)]   # noqa: E731
    stand = G.pin_solve(stand, rail(0.0), arm, reg=0.01, nfev=400)
    breath = G.pin_solve(breath, rail(0.0), arm, reg=0.01, nfev=400)
    mid = stride_pose(0.55)               # the step
    plant = G.blend(stride_pose(0.45), ready, 0.35)
    keys = [(0, stand), (8, breath), (STAND_END, stand), (20, mid), (STEP_END, plant), (GATHER_END, ready)]
    head = G.keyed(keys, GATHER_END + 1)
    ys = stand.root[1]
    for i in range(GATHER_END + 1):
        if i <= STEP_END:
            y = ys + (mid.root[1] - ys) * np.sin(np.pi * max(0, i - STAND_END) / float(STEP_END - STAND_END)) * (i > STAND_END)
        else:
            u = B.ss((i - STEP_END) / float(GATHER_END - STEP_END))
            y = ys * (1 - u) + ready.root[1] * u
        head[i].root = np.array([0.0, y, 0.0])
        head[i].yaw = 0.0
    out = head[:GATHER_END] + [p for p in jump[JUMP_FROM:]]
    return out


SPEC = dict(symbol="port_anim_bond_heli_cabin", init_fn="portAnimBondHeliCabinInit", out="port_anim_bond_heli_cabin.c",
            comment="Bond, SurBunk v4.3.1 intro: stands in the heli cabin, steps to the open door, gathers, push-off f37, "
                    "airborne arc, touch-down f62, knee absorb, stands, ends in stock idle_unarmed f0.")


def main() -> int:
    from root_motion import authored_to_deltas
    import gen_bunk as GB
    frames = G._store(build())
    idle, _bones = GB._idle_and_bones(None)
    info = emit_c_anim(out_c=PORT_SRC / SPEC["out"], script="port/tools/anim_heli/gen_helicabin.py",
                       comment=SPEC["comment"], symbol=SPEC["symbol"], init_fn=SPEC["init_fn"],
                       frames=authored_to_deltas(frames, looping=False), stock=idle, root_space="engine")
    print(f"wrote bond_heli_cabin: frames={info['frames']} JA={JA} JB={JB}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
