#!/usr/bin/env python3
"""Offline key solve for the smoking loop (not run by the build): the left
arm's REST (cigarette at chest height, elbow at the side) and MOUTH (finger
tips 5 cm in front of the lips, wrist low and to the left, elbow down)
keys on stock idle f0 (+ the MOUTH head tilt). Writes smoke_keys.json."""
from __future__ import annotations

import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np  # noqa: E402

import b3keys as B  # noqa: E402
import posekit as K  # noqa: E402

ARM = ["LF_SHOULDER", "LF_ELBOW", "LF_WRIST"]
LIM = {"LF_SHOULDER": ([-180] * 3, [180] * 3), "LF_ELBOW": ([-25, -55, -45], [25, 140, 45]),
       "LF_WRIST": ([-70, -60, -50], [70, 60, 50])}
FINGER = np.array([-110.0, 20.0, 0.0])  # LF hand point where the cigarette sits (wrist frame)
MOUTH_NECK = [5.0, 0.0, 0.0]  # head tips down 5 deg to meet the hand


def finger(W):
    R, t = W[9]
    return FINGER @ R + t


def main():
    base = B.spose("idle", 0)
    W0 = K.fk(base)
    sh = W0[5][1]

    def rest_cost(p):
        W = K.fk(p)
        r = [1.0 * (W[7][1] - np.array([-218.0, 1190.0, 25.0])),
             1.0 * (W[9][1] - np.array([-175.0, 1265.0, 250.0])),
             3.0 * min(0.0, -(W[7][1][0] - (sh[0] + 10.0))),  # elbow not inside the shoulder line
             ]
        return r

    rest, c = B.ik(base, rest_cost, ARM, LIM, reg=0.02)
    print("rest cost", round(c, 1), {n: rest.dd[n].round(1).tolist() for n in ARM})
    mb = base.copy()
    mb.dd["NECK"] = mb.dd.get("NECK", np.zeros(3)) + np.array(MOUTH_NECK)

    def mouth_cost(p):
        W = K.fk(p)
        tgt = B.MOUTH + np.array([-10.0, -5.0, 50.0])
        tgt_w = tgt @ W[3][0] + W[3][1]
        hl = B.head_local(W, W[9][1])
        r = [2.0 * (finger(W) - tgt_w),
             2.0 * min(0.0, -(hl[1] + 60.0)),                        # wrist under the mouth
             2.0 * min(0.0, -(hl[0] + 40.0)),                        # wrist left of the mouth
             1.0 * max(0.0, W[7][1][1] - (W[5][1][1] - 120.0)),       # elbow down
             1.0 * max(0.0, W[7][1][0] - (W[5][1][0] + 40.0)),        # elbow not across the body
             ]
        return r

    best = None
    for seed in (rest, base):
        q = seed.copy()
        q.dd["NECK"] = mb.dd["NECK"].copy()
        m, c = B.ik(q, mouth_cost, ARM, LIM, reg=0.01, nfev=400)
        if best is None or c < best[1]:
            best = (m, c)
    m, c = best
    W = K.fk(m)
    print("mouth cost", round(c, 2), {n: m.dd[n].round(1).tolist() for n in ARM},
          "finger-head", B.head_local(W, finger(W)).round(0), "elbow", W[7][1].round(0))
    out = {"rest": {n: rest.dd[n].round(3).tolist() for n in ARM},
           "mouth": {n: m.dd[n].round(3).tolist() for n in ARM}, "mouth_neck": MOUTH_NECK}
    (HERE / "smoke_keys.json").write_text(json.dumps(out, indent=1))


if __name__ == "__main__":
    main()
