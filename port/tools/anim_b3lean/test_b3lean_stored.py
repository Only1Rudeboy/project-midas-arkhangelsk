#!/usr/bin/env python3
"""Checks on the stored GUARD_SMOKE_LEAN (76) C data: loop seam, joint
speed, feet, crate contact / no penetration, thermos reach, puff/break
windows, getter table. Prints the report numbers."""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
for d in ("anim_b3lean", "anim_b3idle", "anim_b3guard", "anim_bunk", "anim_converter"):
    sys.path.insert(0, str(HERE.parent / d))
import numpy as np  # noqa: E402

import gen_b3lean as G  # noqa: E402
import idlekit as I  # noqa: E402
import b3keys as B  # noqa: E402
import posekit as K  # noqa: E402
import stored as S  # noqa: E402
from check_stored import parse_c  # noqa: E402
import gen_bunk as GB  # noqa: E402

FOOT_TOL = -20.0
MAX_TURN = 25.0
MAX_Y = 288
CONTACT = 1.5 * G.BG          # blade within 1.5 BG of the front plane
GRAB_LIM = 2.0 * G.BG
SRC = GB.PORT_SRC / "port_anim_guard_smoke_lean.c"


def check(cond, msg):
    if not cond:
        print("FAIL", msg)
        return 1
    return 0


def joint_turn(a, b):
    return max(abs(((x - y + 0x8000) & 0xFFFF) - 0x8000) * 360.0 / 65536.0
               for ja, jb in zip(a["joints"], b["joints"]) for x, y in zip(ja, jb))


def main() -> int:
    bad = 0
    fr = parse_c(SRC)["frames"]
    bad += check(len(fr) == G.N, f"frame count {len(fr)} != {G.N}")
    steps = [joint_turn(fr[i], fr[i + 1]) for i in range(len(fr) - 1)]
    seam = joint_turn(fr[-1], fr[0])
    print(f"INFO loop {G.N} f  last->f0 {seam:.2f}  max step {max(steps):.2f} @ f{steps.index(max(steps)) + 1}")
    bad += check(seam <= max(steps) + 3.0 and seam <= 15.0, f"loop seam {seam:.2f}")
    bad += check(max(steps) <= MAX_TURN, f"joint turn {max(steps):.2f} > {MAX_TURN}")

    P = S.poses("guard_smoke_lean")
    A = I.Anchor(G.ANCHOR_NAME)
    foot_min, foot_f, yj, yjf, pen_max, pen_f = 99.0, 0, 0.0, 0, 0.0, 0
    blade_pen, blade_gap = 0.0, 0.0
    grab_best, put_d, sip_d = 1e9, 1e9, 1e9
    for i, p in enumerate(P):
        W = K.fk(p)
        V = I.body(p, W)
        fy = float(V[:, 1].min())
        if fy < foot_min:
            foot_min, foot_f = fy, i
        if i:
            dy = abs(p.root[1] - P[i - 1].root[1])
            if dy > yj:
                yj, yjf = dy, i
        pen, _w = A.inside(V)
        if pen > pen_max:
            pen_max, pen_f = pen, i
        if i < G.TURN0 or i >= G.SETTLE:
            U = V[(V[:, 1] > 1250.0) & (V[:, 1] < 1550.0)]
            bz = float(U[:, 2].min())
            blade_pen = max(blade_pen, max(0.0, G.PLANE - bz))
            blade_gap = max(blade_gap, bz - G.PLANE)
        g = I.GRIP[9] @ W[9][0] + W[9][1]
        if G.GRAB0 <= i <= G.GRAB1:
            grab_best = min(grab_best, float(np.linalg.norm(g - G.THERMOS_MID)))
        if i == G.PUT1:
            put_d = float(np.linalg.norm(g - G.THERMOS_MID))
        if G.SIP0 <= i <= G.SIP1 - 6:
            sip_d = min(sip_d, float(np.linalg.norm(g - B.mouth_world(W))))

    print(f"INFO foot min {foot_min:.1f} raw @ f{foot_f} (tol {FOOT_TOL:.0f})")
    print(f"INFO Y jump {yj:.1f} raw @ f{yjf} (lim {MAX_Y})")
    print(f"INFO crate penetration max {pen_max:.2f} raw @ f{pen_f}")
    print(f"INFO lean blade: penet {blade_pen:.2f} raw, max gap {blade_gap:.2f} raw "
          f"({blade_gap / G.BG:.2f} BG), plane {G.PLANE:.1f}, contact lim {CONTACT:.1f}")
    print(f"INFO grab hand-thermos {grab_best:.1f} raw ({grab_best / G.BG:.2f} BG)  "
          f"put-back {put_d:.1f}  sip hand-mouth {sip_d:.1f} ({sip_d / G.BG:.2f} BG)")
    print(f"BREAK {G.BREAK}  (lean rest, left hand at the cigarette; not mid-sip / mid-warm)")
    print(f"PUFF {G.PUFF}  (mouth point joint 3 + (0,-20,135); like set 54)")
    print(f"INFO thermos rest pad-local raw {G.THERMOS_REST.round(1).tolist()}  "
          f"mid {G.THERMOS_MID.round(1).tolist()}  plane z {G.PLANE:.1f}")

    bad += check(foot_min >= FOOT_TOL - 0.5, f"foot min {foot_min:.1f} < {FOOT_TOL}")
    bad += check(yj <= MAX_Y, f"Y jump {yj} > {MAX_Y}")
    bad += check(pen_max <= 0.05, f"crate penetration {pen_max:.2f}")
    bad += check(blade_pen <= 0.5, f"blade penetrated the plane by {blade_pen:.1f}")
    bad += check(blade_gap <= CONTACT + 0.5, f"blade gap {blade_gap:.1f} > {CONTACT:.1f}")
    bad += check(grab_best <= GRAB_LIM, f"grab {grab_best / G.BG:.2f} BG > 2")
    bad += check(put_d <= GRAB_LIM, f"put-back {put_d / G.BG:.2f} BG > 2")

    # thermos table: rest on the crate outside the hold window
    import re
    src = SRC.read_text()
    m = re.search(r"port_anim_guard_smoke_lean_thermos\[(\d+)\]\[3\] = \{(.*?)\};", src, re.S)
    bad += check(m is not None and int(m.group(1)) == G.N, "thermos table missing or wrong length")
    if m:
        rows = re.findall(r"\{(-?\d+), (-?\d+), (-?\d+)\}", m.group(2))
        bad += check(len(rows) == G.N, f"thermos rows {len(rows)}")
        rest = [int(round(v)) for v in G.THERMOS_REST]
        for i, row in enumerate(rows):
            got = [int(x) for x in row]
            if i < G.GRAB0 or i >= G.PUT1:
                if got != rest:
                    bad += check(False, f"thermos f{i} {got} != rest {rest}")
                    break
        print(f"INFO getter table rest {rest}  hold f{G.GRAB0}-{G.PUT1}")
    print("test_b3lean_stored:", "FAIL" if bad else "PASS")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
