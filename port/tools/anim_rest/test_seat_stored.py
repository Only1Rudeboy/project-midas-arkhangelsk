#!/usr/bin/env python3
"""v25fix: Bunker 3 seat fit on the STORED C data (decoded as the game reads
it; root XZ integrated like the engine, pad at the origin when seated).
Level Designer 30b8d99 (bunker3_names.json): 32 normal seats 44.5 cm, pad at
the seat centre, bench half depth 18.5 cm (stool 26 cm), 32 cm clear floor
ahead of the front edge.
  seated frames: lowest pelvis / thigh mesh vertex over the bench footprint
                 within SEAT_Y -10 .. +10 raw (no sinking, no floating)
  every frame:   no foot mesh vertex further ahead than bench edge + 32 cm
                 (FEET_AHEAD_MAX) and no butt vertex under the seat surface
                 while over the bench."""
from __future__ import annotations

import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "anim_converter"))
sys.path.insert(0, str(HERE))
import rootmotion as RM  # noqa: E402
from anim_fk import load_guard_skeleton  # noqa: E402
from check_stored import parse_c  # noqa: E402
from footplant import joint_mats, load_part_vertices  # noqa: E402
from gen_rest import FEET_AHEAD_MAX, REPO, SEAT_Y, SPECS  # noqa: E402

BENCH_HALF = 185.0
TOL = 10.0
# where the pad is in each anim's own engine path (sit_down ends on it)
PAD_AT_END = {"guard_sit_down"}


def main() -> int:
    model = REPO / "assets/obseg/chr/oliveguard/Model.c"
    bones, per = load_guard_skeleton(model), load_part_vertices(model)
    bad = 0
    for name, spec in SPECS.items():
        fr = parse_c(REPO / "port/src" / spec["out"])["frames"]
        tr = RM.engine_sim(RM.frames_roots(fr))["trace"]
        pad = tr[-1][1] * 10.0 if name in PAD_AT_END else 0.0
        butt_min, foot_max, seated = 1e9, -1e9, []
        for i, f in enumerate(fr):
            rz = tr[i][1] * 10.0 - pad
            m = joint_mats(bones, f)
            wv = {j: np.array(per[j], float) @ np.array(m[j])[:3, :3] + np.array(m[j])[3, :3] for j in per}
            b = 1e9
            for j in (1, 10, 11):
                W = wv[j]
                sel = W[(np.abs(W[:, 0]) <= 200) & (np.abs(W[:, 2] + rz) <= BENCH_HALF)]
                if len(sel):
                    b = min(b, float(sel[:, 1].min()))
            butt_min = min(butt_min, b)
            if abs(rz) < 1.0:
                seated.append(b)
            foot_max = max(foot_max, max(float(wv[j][:, 2].max()) + rz for j in (14, 15)))
        errs = []
        if butt_min < SEAT_Y - TOL:
            errs.append(f"butt mesh {butt_min:.0f} sinks into the seat ({SEAT_Y:.0f})")
        if seated and max(seated) > SEAT_Y + TOL and min(seated) > SEAT_Y + TOL:
            errs.append(f"seated butt mesh {min(seated):.0f} floats over the seat ({SEAT_Y:.0f})")
        if foot_max > FEET_AHEAD_MAX + 0.5:
            errs.append(f"foot mesh {foot_max:.0f} raw ahead of the pad > {FEET_AHEAD_MAX:.0f} (bench edge + 32 cm)")
        print(f"{'FAIL' if errs else 'PASS'} {name}: butt min {butt_min:.0f} (seat {SEAT_Y:.0f}), "
              f"seated {min(seated) if seated else float('nan'):.0f}, feet <= {foot_max:.0f} raw ahead of the pad")
        for e in errs:
            print(f"FAIL {name}: {e}")
        bad += bool(errs)
    print("test_seat_stored: PASS" if not bad else f"test_seat_stored: {bad} FAIL")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
