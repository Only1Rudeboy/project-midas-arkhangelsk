#!/usr/bin/env python3
"""SurBunk v4.3 (Rudi 22:16): Bond jumps out of the parked transport heli at
Surface's start. One original anim on Bond's skeleton, built from his stock
poses with the Bunker 3 Bond kit (anim_b3bond: bpose / blend / keyed / the
rope landing's fall, touch and knee-absorb keys):

  f0-17   ready in the cabin door: half crouch, leaning out, small breath bob
  f17-24  coils deeper
  f24-30  push-off: legs extend, the body rises off the deck
  f30-44  airborne (gravity arc) - legs reach for the snow, arms open
  f44     touch-down, knees already giving
  f44-52  knee absorb (rope_land's land pose), f52-63 stands up
  f63-72  settles into stock idle_unarmed f0 (Bond's own stand), holds to f77

Root Y is relative to the stand (the engine keeps the boots on the chr ground; the deck height and the
leap arc and the horizontal travel door -> Bond's stock start are carried by the game
(port_surbunk_intro.c, frames JA 30 .. JB 44), so root X/Z stay 0.
Authored in true units (root / POV on store, as gen_b3bond)."""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "anim_b3bond"))
sys.path.insert(0, str(HERE.parent / "anim_b3guard"))
sys.path.insert(0, str(HERE.parent / "anim_converter"))
import numpy as np  # noqa: E402

import gen_b3bond as G  # noqa: E402
import b3keys as B  # noqa: E402
from gen_death_common import PORT_SRC, emit_c_anim  # noqa: E402

N = 78
READY, COIL, OUT, TAKE, TOUCH, LOW, UP, IDLE = 14, 20, 27, 32, 46, 53, 63, 72   # OUT: still crouched while he leaves the door (the cabin roof is lower than he is tall)
DECK = 0.0       # the deck height is the game's (chr ground hook): the engine keeps the boots on the chr ground
HOP = 60.0        # push-off: the pelvis rises over its standing height (the arc itself is the game's ground curve)


def build():
    stand = G.bpose("idle_unarmed", 0)
    crouch = G.bpose("draw_one_handed_weapon_and_stand_up", 0)
    hang = G.hang_key(2000.0)
    ready = G.blend(stand, crouch, 0.72)   # deep: the cabin opening is ~0.95 m high
    ready.dd["BACK"] = ready.dd["BACK"] + np.array([14.0, 0.0, 0.0])
    ready.dd["NECK"] = ready.dd["NECK"] + np.array([-10.0, 0.0, 0.0])
    coil = G.blend(stand, crouch, 0.88)
    coil.dd["BACK"] = coil.dd["BACK"] + np.array([20.0, 0.0, 0.0])
    coil.dd["NECK"] = coil.dd["NECK"] + np.array([-14.0, 0.0, 0.0])
    lean = G.blend(stand, crouch, 0.80)
    lean.dd["BACK"] = lean.dd["BACK"] + np.array([26.0, 0.0, 0.0])
    lean.dd["NECK"] = lean.dd["NECK"] + np.array([-16.0, 0.0, 0.0])
    take = stand.copy()
    take.dd["BACK"] = take.dd["BACK"] + np.array([12.0, 0.0, 0.0])
    fall = G.blend(hang, stand, 0.62)
    fall.dd["RT_SHOULDER"] = hang.dd["RT_SHOULDER"] * 0.35 + stand.dd["RT_SHOULDER"] * 0.65
    fall.dd["LF_SHOULDER"] = hang.dd["LF_SHOULDER"] * 0.35 + stand.dd["LF_SHOULDER"] * 0.65
    land = G.blend(stand, crouch, 0.55)
    land.dd["BACK"] = land.dd["BACK"] + np.array([10.0, 0.0, 0.0])
    touch = G.blend(fall, stand, 0.6)
    tl = G.blend(stand, land, 0.35)
    for n in G.LEGS:
        touch.dd[n] = tl.dd[n].copy()
    keys = [(0, ready), (READY, ready), (COIL, coil), (OUT, lean), (TAKE, take), (TAKE + 5, fall), (TOUCH, touch),
            (LOW, land), (UP, stand), (IDLE, stand), (N - 1, stand)]
    ref = G.keyed(keys, N)
    ys = stand.root[1]
    y_ready, y_coil = DECK + ready.root[1], DECK + coil.root[1]
    y_take = DECK + ys + HOP
    y_touch = ys - 35.0
    y_low = 864.0
    for i in range(N):
        if i <= READY:
            y = y_ready + 10.0 * np.sin(i / float(READY) * np.pi)
        elif i <= COIL:
            y = y_ready + (y_coil - y_ready) * B.ss((i - READY) / float(COIL - READY))
        elif i <= OUT:
            y = y_coil
        elif i <= TAKE:
            y = y_coil + (y_take - y_coil) * B.ss((i - OUT) / float(TAKE - OUT))
        elif i <= TOUCH:   # ballistic: still rising a little after the push, then falls onto the snow
            t = (i - TAKE) / float(TOUCH - TAKE)
            y = y_take + 4.0 * 60.0 * t * (1.0 - t) * 0.5 + (y_touch - y_take) * t * t
        elif i <= LOW:
            t = (i - TOUCH) / float(LOW - TOUCH)
            y = y_touch - (y_touch - y_low) * (1 - (1 - t) ** 1.6)
        elif i <= UP:
            y = y_low + (ys - y_low) * B.ss((i - LOW) / float(UP - LOW))
        else:
            y = ys
        ref[i].root = np.array([0.0, y, 0.0])
        ref[i].yaw = 0.0
    return ref


SPEC = dict(symbol="port_anim_bond_heli_jump", init_fn="portAnimBondHeliJumpInit", out="port_anim_bond_heli_jump.c",
            comment="Bond, SurBunk v4.3 intro: ready in the heli cabin door, push-off, airborne arc onto the snow, "
                    "knee absorb, stands, ends in stock idle_unarmed f0.")


def main() -> int:
    from root_motion import authored_to_deltas
    import gen_bunk as GB
    frames = G._store(build())
    idle, _bones = GB._idle_and_bones(None)
    info = emit_c_anim(out_c=PORT_SRC / SPEC["out"], script="port/tools/anim_heli/gen_helijump.py",
                       comment=SPEC["comment"], symbol=SPEC["symbol"], init_fn=SPEC["init_fn"],
                       frames=authored_to_deltas(frames, looping=False), stock=idle, root_space="engine")
    print(f"wrote bond_heli_jump: frames={info['frames']} thud={info['thud']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
