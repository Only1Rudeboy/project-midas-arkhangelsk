#!/usr/bin/env python3
"""Rare-1997 style metrics (v25fix): compares an anim's motion texture with
the stock GoldenEye anims it is based on, on decoded data (stock: ROM
segments read-only; ours: the stored port/src/port_anim_<name>.c).

Per anim (all joints, geodesic deg per frame, frame = 1/30 s at speed 0.5):
  n       frames
  med/p95 median / 95th percentile of the per-frame largest joint turn
  hold    fraction of frames where every joint turns < 0.6 deg (held poses)
  jerk    mean |2nd difference| of the per-frame body turn / its mean
          (higher = snappier, key-to-key accents; mocap-smooth is low)
Usage: style_rare.py stock:<name> ... port:<name> ..."""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np  # noqa: E402
from scipy.spatial.transform import Rotation  # noqa: E402

from anim_fk import u16_to_rad  # noqa: E402


def _rot(e):
    sys.path.insert(0, str(HERE.parent / "anim_bunk"))
    import gen_bunk as GB  # engine euler order (mat_pos_rxyz), row convention
    return Rotation.from_matrix(GB._rot_of_u16(e).T)


def frames_of(tag):
    kind, name = tag.split(":", 1)
    if kind == "stock":
        from gen_death_common import load_stocks
        return [f["joints"] for f in load_stocks(name)[name]["frames_data"]]
    from check_stored import parse_c
    from gen_death_common import PORT_SRC
    return [f["joints"] for f in parse_c(PORT_SRC / f"port_anim_{name}.c")["frames"]]


def stats(fr):
    sp = []
    for i in range(1, len(fr)):
        per = [math.degrees((_rot(a).inv() * _rot(b)).magnitude()) for a, b in zip(fr[i - 1][1:], fr[i][1:])]
        sp.append(per)
    sp = np.array(sp)
    mx = sp.max(1)
    body = sp.sum(1)
    d2 = np.abs(np.diff(body, 2)) if len(body) > 2 else np.zeros(1)
    return {"n": len(fr), "med": float(np.median(mx)), "p95": float(np.percentile(mx, 95)),
            "hold": float((mx < 0.6).mean()), "jerk": float(d2.mean() / max(1e-6, body.mean()))}


def main(argv):
    for tag in argv:
        s = stats(frames_of(tag))
        print(f"{tag:48s} n={s['n']:4d} med={s['med']:5.2f} p95={s['p95']:5.2f} hold={s['hold']:.2f} jerk={s['jerk']:.2f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
