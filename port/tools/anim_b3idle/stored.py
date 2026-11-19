"""Stored-data access for the anim_b3idle tests / preview: decode
port/src/port_anim_<name>.c as the game reads it, integrate the root
deltas, poses in the chr local frame; joint speed and euler-lerp error
over every frame step INCLUDING the loop seam."""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import idlekit as I  # noqa: E402,F401  (sets sys.path)
import numpy as np  # noqa: E402
from scipy.spatial.transform import Rotation, Slerp  # noqa: E402

import posekit as K  # noqa: E402
import gen_bunk as GB  # noqa: E402
import rootmotion  # noqa: E402
from check_stored import parse_c  # noqa: E402


def frames(name):
    return parse_c(GB.PORT_SRC / f"port_anim_{name}.c")["frames"]


def poses(name):
    out = []
    for f in rootmotion.engine_to_pose(frames(name)):
        p = K.from_frame(f)
        out.append(p)
    return out


def joint_speeds(name, loop):
    fr = frames(name)

    def rot(e):
        return Rotation.from_matrix(GB._rot_of_u16(e).T)

    def lerpu(p, q):
        return (p + ((q - p + 32768) % 65536 - 32768) * 0.5) % 65536
    sp = er = 0.0
    at = (0, 0)
    n = len(fr) + (1 if loop else 0)
    for i in range(1, n):
        p, q = fr[i - 1], fr[i % len(fr)]
        for j in range(len(p["joints"])):
            ra, rb = rot(p["joints"][j]), rot(q["joints"][j])
            s = math.degrees((ra.inv() * rb).magnitude())
            if s > sp:
                sp, at = s, (i, j)
            mid = Slerp([0, 1], Rotation.concatenate([ra, rb]))([0.5])[0]
            lm = rot([lerpu(p["joints"][j][c], q["joints"][j][c]) for c in range(3)])
            er = max(er, math.degrees((mid.inv() * lm).magnitude()))
    return sp, er, at


def root_track(name):
    P = rootmotion.engine_to_pose(frames(name))
    from anim_fk import s16
    return [(s16(f["root"][0]), s16(f["root"][1]), s16(f["root"][2]), f.get("yaw_deg", 0.0)) for f in P]
