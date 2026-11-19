#!/usr/bin/env python3
"""Offline key solve for the falling-grate reaction (not run by the build):
the rifle-up key = stock look_around f17 (search entry, rifle at the
ready) leaned back, head up, both arms re-solved so the rifle (right hand
frame, left hand on the fore-end relative to it) is pitched up by PITCH
about the right shoulder. Writes grate_keys.json."""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np  # noqa: E402
from scipy.spatial.transform import Rotation  # noqa: E402

import b3keys as B  # noqa: E402
import posekit as K  # noqa: E402

ARMS = ["RT_SHOULDER", "LF_SHOULDER", "RT_ELBOW", "LF_ELBOW", "RT_WRIST", "LF_WRIST"]
LIM = {"RT_SHOULDER": ([-180] * 3, [180] * 3), "LF_SHOULDER": ([-180] * 3, [180] * 3),
       "RT_ELBOW": ([-25, -140, -45], [25, 75, 45]), "LF_ELBOW": ([-25, -75, -45], [25, 140, 45]),
       "RT_WRIST": ([-70, -60, -50], [70, 60, 50]), "LF_WRIST": ([-70, -60, -50], [70, 60, 50])}


def raised(base_lean, pitch):
    W = K.fk(base_lean)
    sh, (R8, w8), (R9, w9) = W[4][1], W[8], W[9]
    M = Rotation.from_euler("x", -math.radians(pitch)).as_matrix()  # world: forward (+Z) -> up (+Y)
    R8t = R8 @ M.T
    w8t = sh + (w8 - sh) @ M.T
    rel_p = (w9 - w8) @ R8.T
    rel_R = R9 @ R8.T

    def cost(p):
        Wp = K.fk(p)
        r = [1.0 * (Wp[8][1] - w8t), 300.0 * (Wp[8][0] - R8t).ravel(),
             1.0 * ((Wp[9][1] - Wp[8][1]) @ Wp[8][0].T - rel_p), 150.0 * (Wp[9][0] @ Wp[8][0].T - rel_R).ravel()]
        return r
    p, c = B.ik(base_lean, cost, ARMS, LIM, reg=0.01, nfev=400)
    Wp = K.fk(p)
    print(f"pitch {pitch}: cost {c:.2f} rh {Wp[8][1].round(0)} (target {w8t.round(0)})")
    return p


def lean(p, back, neck):
    q = p.copy()
    q.dd["BACK"] = q.dd.get("BACK", np.zeros(3)) + np.array(back, float)
    q.dd["NECK"] = q.dd.get("NECK", np.zeros(3)) + np.array(neck, float)
    return q


def main():
    la = B.spose("look_around", 17)
    out = {}
    for tag, pitch, back, neck in (("up", 32.0, [-8.0, 0, 0], [-26.0, 0, 0]), ("settle", 26.0, [-6.0, 0, 0], [-22.0, 0, 0])):
        p = raised(lean(la, back, neck), pitch)
        out[tag] = {"back": back, "neck": neck, "dd": {n: p.dd[n].round(3).tolist() for n in ARMS}}
    (HERE / "grate_keys.json").write_text(json.dumps(out, indent=1))


if __name__ == "__main__":
    main()
