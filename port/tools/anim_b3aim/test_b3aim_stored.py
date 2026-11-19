#!/usr/bin/env python3
"""AIM_UP / FLASHLIGHT_UP (69-70) on the STORED C data (decoded as the game
reads it): joint speed and euler-lerp error incl. the loop seam, feet, gun
elevation, both hands where they belong (no hand / forearm deeper in the
torso than the stock ADS hold, nothing in the head mesh, gun clear of the
head), the shared back bend, the torch ray table (== the stored poses,
unit beam, parallel to the barrel), break frames. Prints the numbers."""
from __future__ import annotations

import math
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "anim_b3idle"))
import numpy as np  # noqa: E402

import gen_b3aim as G  # noqa: E402
import idlekit as I  # noqa: E402
import posekit as K  # noqa: E402
import b3keys as B  # noqa: E402
import stored as S  # noqa: E402
from test_b3idle_stored import hull_pen  # noqa: E402

bad = 0
NAMES = ["guard_aim_up", "guard_flashlight_up"]


def check(ok, msg):
    global bad
    print(("PASS " if ok else "FAIL ") + msg)
    bad += not ok


def part(W, j):
    return I.PARTS[(j, j)] @ W[j][0] + W[j][1]


def seg_dist(p, a, b):
    ab = b - a
    t = np.clip((p - a) @ ab / (ab @ ab), 0.0, 1.0)
    return float(np.linalg.norm(p - (a + t * ab)))


def arm_in_torso(W):
    T = part(W, 2)
    return max(hull_pen(part(W, j), T) for j in (6, 7, 8, 9))


def main() -> int:
    Wads = K.fk(B.spose(*G.ADS))
    ads_arm = arm_in_torso(Wads)
    P = {}
    for n in NAMES:
        sp, er, at = S.joint_speeds(n, True)
        check(sp <= 25.0 and er <= 5.0, f"{n}: joints <= {sp:.1f} deg/frame (f{at[0]} j{at[1]}, <= 25), euler lerp "
              f"<= {er:.2f} deg (<= 5) incl. the loop seam")
        Q = S.poses(n)
        P[n] = Q
        feet = min(float(I.body(p)[:, 1].min()) for p in Q)
        tr = S.root_track(n)
        mv = max(abs(t[0]) + abs(t[2]) for t in tr)
        check(feet >= -20.0 and mv <= 2, f"{n}: {len(Q)} f loop, lowest body vertex {feet:+.1f} raw, root fixed (X/Z {mv} raw)")
        el, gh, hh, ar = [], 0.0, 0.0, 0.0
        for p in Q:
            W = K.fk(p)
            d = I.GUN_AX @ W[8][0]
            el.append(math.degrees(math.asin(d[1])))
            head = part(W, 3)
            gh = max(gh, hull_pen(I.gun_line(W, 24), head))
            hh = max(hh, max(hull_pen(I.hand(W, j), head) for j in (8, 9)))
            ar = max(ar, arm_in_torso(W))
        check(min(el) >= 45.0 and max(el) <= 65.0, f"{n}: gun elevation {min(el):.1f}..{max(el):.1f} deg (45..65)")
        check(gh <= 1.0 and hh <= 1.0, f"{n}: gun line in the head mesh {gh:.1f} raw, hands in the head {hh:.1f} raw")
        check(ar <= ads_arm + 3.0, f"{n}: hands / forearms into the torso hull {ar:.1f} raw (stock ADS f60 hold: {ads_arm:.1f})")
        # the shared back bend: same BACK / NECK pitch offset over the ADS stance
        bp = [float(p.dd["BACK"][0]) for p in Q]
        print(f"INFO {n}: BACK pitch {min(bp):.1f}..{max(bp):.1f} deg, ADS {float(B.spose(*G.ADS).dd['BACK'][0]):.1f}")
    # both share one bend: same trunk / neck pitch every frame (scan differs only in yaw)
    db = max(abs(float(a.dd[k][0] - b.dd[k][0])) for a, b in zip(P[NAMES[0]], P[NAMES[1]]) for k in ("BACK", "NECK"))
    check(db <= 1.0, f"AIM_UP / FLASHLIGHT_UP share one back bend (BACK / NECK pitch differ by {db:.2f} deg)")
    # AIM_UP: left (rear) hand on the gun: as close to the gun line as in ADS
    ads_ld = seg_dist(I.GRIP[9] @ Wads[9][0] + Wads[9][1], *I.gun_line(Wads, 2))
    ld = [seg_dist(I.GRIP[9] @ K.fk(p)[9][0] + K.fk(p)[9][1], *I.gun_line(K.fk(p), 2)) for p in P[NAMES[0]]]
    check(max(ld) <= ads_ld + 15.0, f"guard_aim_up: left hand on the gun ({min(ld):.0f}..{max(ld):.0f} raw from the gun line; ADS {ads_ld:.0f})")
    # FLASHLIGHT_UP: ray table == stored poses, unit beam parallel to the barrel, lens in the open
    src = (G.PORT_SRC / "port_anim_guard_flashlight_up.c").read_text()
    m = re.search(r"port_anim_guard_flashlight_up_ray\[(\d+)\]\[6\] = \{(.*?)\};", src, re.S)
    rows = np.array([int(v) for v in re.findall(r"-?\d+", m.group(2))], float).reshape(-1, 6)
    Q = P[NAMES[1]]
    eo = ed = 0.0
    par = 0.0
    lens_body = 0.0
    side = []
    for i, p in enumerate(Q):
        W = K.fk(p)
        o, d = G.torch_ray(W)
        eo = max(eo, float(np.abs(rows[i, :3] - o).max()))
        ed = max(ed, float(np.abs(rows[i, 3:] / 16384.0 - d).max()))
        par = max(par, math.degrees(math.acos(min(1.0, float(d @ (I.GUN_AX @ W[8][0]))))))
        lens_body = max(lens_body, max(hull_pen(o[None, :], part(W, j)) for j in (2, 3)))
        fist = I.GRIP[9] @ W[9][0] + W[9][1]
        side.append(seg_dist(fist, *I.gun_line(W, 2)))
    check(len(rows) == len(Q) and eo <= 0.51 and ed <= 1.0 / 16384.0 + 1e-6,
          f"guard_flashlight_up: ray table {len(rows)} rows == stored poses (origin within {eo:.2f} raw, dir within {ed * 16384:.2f}/16384)")
    nrm = np.linalg.norm(rows[:, 3:] / 16384.0, axis=1)
    check(abs(nrm - 1).max() <= 2e-4 and par <= 0.5 and lens_body <= 0.0,
          f"guard_flashlight_up: beam unit (|d| {nrm.min():.5f}..{nrm.max():.5f}), parallel to the barrel ({par:.2f} deg), lens outside torso / head")
    print(f"INFO guard_flashlight_up: torch fist {min(side) / 10:.1f}-{max(side) / 10:.1f} cm from the barrel line; lens y "
          f"{rows[:, 1].min():.0f}..{rows[:, 1].max():.0f} raw")
    print("BREAK guard_aim_up / guard_flashlight_up: any frame (no contacts besides the gun / torch held in "
          "the hands); scan-centred f0 / f162 blend most cleanly")
    print("test_b3aim_stored:", "FAIL" if bad else "PASS")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
