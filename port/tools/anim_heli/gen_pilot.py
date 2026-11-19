#!/usr/bin/env python3
"""SurBunk v4.3.2 (Rudi 03:49 "Natalya: Hände wirklich an den Steuern (Cyclic zwischen den Beinen, Collective links),
Kopf nach dem Aufsetzen leicht zu Bond/zur Tür"): two seated pilot loops on the guard skeleton, built on the
Bunker 3 sit pose (anim_rest/gen_rest.py: legs, seat 44.5 cm, root on the pad, facing +Z):

  natalya_heli_pilot (ext id 81, loop 96 f): the hand on the door side (+X, her left) on the collective lever
      beside the seat, the other hand on the cyclic between her knees; small corrections on the stick, breathing.
  natalya_heli_look  (ext id 82, loop 96 f): same hands, the head turned towards the door (+X) and a little down
      to Bond on the snow.

The arms are solved (least squares on shoulder / elbow / wrist) so the wrists sit on the grips; the grip points are
printed in metres over the cockpit floor relative to the seat pad (x +door side, z +nose) and written to
pilot_grips.json, which heli_mesh/heli.py reads for the cyclic and collective (one source for both)."""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "anim_rest"))
sys.path.insert(0, str(HERE.parent / "anim_converter"))
import numpy as np  # noqa: E402
from scipy.optimize import least_squares  # noqa: E402

import gen_rest as R  # noqa: E402
from anim_fk import add_angle_u16  # noqa: E402
from gen_death_common import PORT_SRC, emit_c_anim, plant_floor  # noqa: E402

# wrist targets (raw, 10 raw = 1 cm; floor y 0, pad at x/z 0, facing +Z)
COLL_WRIST = np.array([300.0, 610.0, 150.0])    # +X arm (joints 4/6/8): beside the left thigh, low
CYC_WRIST = np.array([-95.0, 740.0, 255.0])     # -X arm (joints 5/7/9): between the knees, over the thighs
GRIP_OUT = 65.0                                 # grip centre this far past the wrist along the forearm
ARMS = ((4, 6, 8, "coll"), (5, 7, 9, "cyc"))
LOOK_NECK = [6.0, 0.0, 0.0]                      # filled by the head solve (yaw towards +X)


def mats(fr):
    return R._world_mats(R._BONES, fr)


def solve_arm(fr, sh, el, wr, tgt):
    base = [list(fr["joints"][j]) for j in (sh, el, wr)]

    def apply(x):
        for n, j in enumerate((sh, el, wr)):
            fr["joints"][j] = [add_angle_u16(base[n][i], math.radians(x[3 * n + i])) for i in range(3)]

    def res(x):
        apply(x)
        return np.concatenate([mats(fr)[wr][3, :3] - tgt, 0.6 * x[:6], 2.0 * x[6:]])

    def jac(x):
        r0 = res(x)
        cols = []
        for i in range(9):
            xi = np.array(x, float); xi[i] += 1.0   # 1 deg (u16 angles: a tiny step reads as 0)
            cols.append(res(xi) - r0)
        return np.array(cols).T

    sol = least_squares(res, np.zeros(9), jac=jac, max_nfev=300)
    apply(sol.x)
    return sol.x


def head_dir(fr):
    m = mats(fr)[3]
    return m[2, :3] / np.linalg.norm(m[2, :3])


def build(look: bool):
    idle, bones = R._idle_and_bones(None)
    R._BONES = bones
    idle_frame = idle["frames_data"][0]
    rest = R._sit_ddeg()
    neck = [-4.0, 0.0, 0.0]
    if look:
        neck = [10.0, LOOK_YAW, 0.0]
    keys = []
    for f, d in ((0, {}), (24, {"BACK": [1.0, 0.0, 1.0]}), (48, {"BACK": [1.5, 0.0, 0.0]}), (72, {"BACK": [0.5, 0.0, -1.0]}), (96, {})):
        dd = R._add_ddeg(rest, d)
        dd["NECK"] = [neck[0] + (0.0 if f % 48 == 0 else 1.5), neck[1] + (2.0 if f == 24 else -2.0 if f == 72 else 0.0), neck[2]]
        keys.append(R._key(f, dd, R.SEAT_ROOT_Y))
    frames = R._from_keys(idle_frame, bones, keys)
    grips = {}
    for f, fr in enumerate(frames):
        wob = math.sin(2 * math.pi * f / 96.0)
        for sh, el, wr, nm in ARMS:
            t = (COLL_WRIST if nm == "coll" else CYC_WRIST).copy()
            if nm == "cyc": t += np.array([6.0 * wob, 0.0, 5.0 * math.cos(2 * math.pi * f / 48.0)])   # stick corrections
            solve_arm(fr, sh, el, wr, t)
            if f == 0:
                m = mats(fr)
                w, e = m[wr][3, :3], m[el][3, :3]
                g = w + (w - e) / np.linalg.norm(w - e) * GRIP_OUT
                grips[nm] = [round(float(v) / 1000.0, 3) for v in g]
                grips[nm + "_wrist_err"] = round(float(np.linalg.norm(w - t)), 1)
    frames = plant_floor(frames)
    R._force_frame(frames[-1], frames[0])
    return frames, idle, grips


LOOK_YAW = 0.0


def main() -> int:
    global LOOK_YAW
    from root_motion import authored_to_deltas
    # head yaw towards +X (the door): pick the sign whose face vector points to +X
    fr0, _i, _g = build(False)
    LOOK_YAW = 32.0
    a, _i, _g = build(True)
    if head_dir(a[0])[0] < head_dir(fr0[0])[0]:
        LOOK_YAW = -32.0
    out = {}
    for nm, look, sym, init, fn in (("natalya_heli_pilot", False, "port_anim_natalya_heli_pilot", "portAnimNatalyaHeliPilotInit", "port_anim_natalya_heli_pilot.c"),
                                    ("natalya_heli_look", True, "port_anim_natalya_heli_look", "portAnimNatalyaHeliLookInit", "port_anim_natalya_heli_look.c")):
        frames, idle, grips = build(look)
        info = emit_c_anim(out_c=PORT_SRC / fn, script="port/tools/anim_heli/gen_pilot.py",
                           comment=("Natalya, SurBunk v4.3.2 heli pilot seated loop: guard_sit_idle legs on the 44.5 cm seat, the +X hand on "
                                    "the collective, the -X hand on the cyclic between the knees" + (", head turned to the door (+X)" if look else "") +
                                    ". Root Y on the seat, XZ 0, facing +Z, 96 frames, loop."),
                           symbol=sym, init_fn=init, frames=authored_to_deltas(frames, looping=True), stock=idle, root_space="engine")
        print(nm, info["frames"], "grips (m over the floor, from the pad):", grips, "head", head_dir(frames[0]).round(2))
        out = grips
    out["look_yaw_deg"] = LOOK_YAW
    (HERE / "pilot_grips.json").write_text(json.dumps(out, indent=1) + "\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
