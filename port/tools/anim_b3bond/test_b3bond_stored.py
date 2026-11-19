#!/usr/bin/env python3
"""Bond's Bunker 3 intro (ROPE_LAND 56, GRATE_CROUCH 57, VENT_CRAWL 58) on
the STORED C data (decoded as the game reads it, root deltas integrated,
root x pov 1.0438 as the engine applies it to Bond; Bond's snowbond +
headbrosnansnow mesh): joint speed / euler-lerp error, boots and lowest
vertex vs the floor, hands on the rope, end pad vs S3_start, the stock
poses the anims start / end on, crouch standoff from the tower grate, crawl
clearance in the 43 x 58 BG vent. Pads / rope / rock: 9f7280a (designer-b3-standalone)."""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np  # noqa: E402

import gen_b3bond as G  # noqa: E402
import gen_bunk as GB  # noqa: E402
from check_stored import parse_c  # noqa: E402
import rootmotion  # noqa: E402
import test_bunk_stored as TB  # noqa: E402

K, BK, BG, POV = G.K, G.BK, G.BG, G.POV
FOOT_TOL = -20.0


def poses(name):
    fr = parse_c(GB.PORT_SRC / f"port_anim_{name}.c")["frames"]
    out = []
    for f in rootmotion.engine_to_pose(fr):
        p = K.from_frame(f)
        p.root = np.array(p.root, float) * POV
        out.append(p)
    return fr, out


def rot_err(pa, pb):
    """largest joint rotation difference (deg), BASE included."""
    Wa, Wb = K.fk(pa), K.fk(pb)
    return max(math.degrees(K.rot_angle(Wa[j][0] @ np.linalg.inv(Wa[0][0]), Wb[j][0] @ np.linalg.inv(Wb[0][0])))
               for j in K.ORDER)


def main() -> int:
    bad = 0

    def check(ok, msg):
        nonlocal bad
        print(("PASS " if ok else "FAIL ") + msg)
        bad += not ok

    P = {}
    for n in G.SPECS:
        sp, er = TB.joint_speeds(n)
        check(sp <= 25.0 and er <= 5.0, f"{n}: joints turn <= {sp:.1f} deg/frame (<= 25), euler lerp error <= {er:.1f} deg (<= 5)")
        fr, ps = poses(n)
        P[n] = ps
        feet, body = [], []
        for p in ps:
            W = K.fk(p)
            feet.append(min(float((K.PARTS[j] @ W[j][0] + W[j][1])[:, 1].min()) for j in (14, 15)))
            body.append(float(BK.silhouette(p, W)[:, 1].min()))
        lo = [f for f, b in zip(feet, body)]
        landed = [i for i in range(len(ps)) if n != "bond_b3_rope_land" or i >= G.TOUCH]
        check(min(body[i] for i in landed) >= FOOT_TOL and min(feet) >= FOOT_TOL,
              f"{n}: lowest vertex {min(body[i] for i in landed):+.1f} raw, boots {min(feet):+.1f}..{max(lo[i] for i in landed):+.1f} "
              f"on the ground frames (>= {FOOT_TOL:.0f})")

    # ---- ROPE_LAND
    ps = P["bond_b3_rope_land"]
    d, rock = [], []
    for i in range(0, G.TOUCH + 1):
        W = K.fk(ps[i])
        if i <= G.REL:
            for j in (8, 9):
                pl = G.palm(W, j)
                d.append(float(np.hypot(pl[0], pl[2] - G.rope_z(pl[1]))))
        V = BK.silhouette(ps[i], W)
        rock.append(float((np.array([G.rock_z(y) for y in V[:, 1]]) - V[:, 2]).min()))
    check(max(d) <= 30.0, f"bond_b3_rope_land: palms on the drawn (leaning) rope f0-{G.REL}: <= {max(d):.1f} raw off it (<= 30)")
    check(min(rock) >= 20.0, f"bond_b3_rope_land: mesh stays {min(rock) / 10:.1f} cm in front of the rock face f0-{G.TOUCH} (>= 2 cm; IK keeps the limbs 4 cm off while hanging)")
    start_z = G.start_z()
    end = ps[-1]
    ez = start_z + end.root[2] / BG
    ex = G.ROPE_FOOT[0] + end.root[0] / BG
    yaw = math.degrees(end.yaw) % 360.0
    err = math.hypot(ez - G.S3_START[2], ex - G.S3_START[0])
    check(err <= 0.5 and abs(yaw - 180.0) <= 1.0,
          f"bond_b3_rope_land: f0 chr at (-1900, y 340 + {G.Y_TOP / BG:.1f}, z {start_z:.2f}) BG facing +Z (rope {G.ROPE_Z / BG:.1f} BG in front "
          f"of the pelvis); end root "
          f"({ex:.2f}, {ez:.2f}) BG vs S3_start (-1900, 1035): {err:.2f} BG off, yaw {yaw:.1f} deg (facing -Z, the grate)")
    st = G.bpose("idle_unarmed", 0)
    st.root, st.yaw = end.root.copy(), end.yaw
    e = rot_err(end, st)
    check(e <= 0.3 and abs(end.root[1] - G.bpose("idle_unarmed", 0).root[1]) <= 2.0,
          f"bond_b3_rope_land: last frame == stock idle_unarmed f0 (joints within {e:.2f} deg, root Y {end.root[1]:.0f})")
    # ---- GRATE_CROUCH
    ps = P["bond_b3_grate_crouch"]
    st = G.bpose("idle_unarmed", 0)
    st.root = ps[0].root.copy()
    e0 = rot_err(ps[0], st)
    c0 = G.bpose(G.CROUCH_STOCK, 0)
    c0.root = ps[-1].root.copy()
    e1 = rot_err(ps[-1], c0)
    check(e0 <= 0.3 and e1 <= 0.3, f"bond_b3_grate_crouch: f0 == stock idle_unarmed f0 ({e0:.2f} deg), last frame == stock "
          f"{G.CROUCH_STOCK} f0 ({e1:.2f} deg)")
    W0 = K.fk(ps[0])
    lf0 = W0[15][1][[0, 2]]
    sl = max(float(np.linalg.norm(K.fk(p)[15][1][[0, 2]] - lf0)) for p in ps)
    check(sl <= 30.0, f"bond_b3_grate_crouch: kneeling (left) foot slides <= {sl:.1f} raw (<= 30; it pivots onto the toes)")
    fwd = max(float(BK.silhouette(p)[:, 2].max()) for p in ps)
    so = G.crouch_grate_z()
    print(f"INFO bond_b3_grate_crouch: root goes {ps[-1].root[2] / BG:.1f} BG forward; mesh reaches {fwd / BG:.1f} BG ahead of the START "
          f"root -> start the crouch with the root {so / BG:.1f} BG from the grate plane (z 840): root z {840.0 + so / BG:.1f} BG, "
          f"facing -Z (bolts at z 841 + 3 cm clear); S3_start is {1035 - 840 - so / BG:.1f} BG further back")
    # ---- VENT_CRAWL
    ps = P["bond_b3_vent_crawl"]
    V = np.concatenate([BK.silhouette(p) for p in ps])
    half, top = G.VENT_W / 2.0, G.VENT_H
    xc, yc = max(-V[:, 0].min(), V[:, 0].max()), V[:, 1].max()
    check(half - xc >= 50.0 and top - yc >= 50.0,
          f"bond_b3_vent_crawl: widest mesh point x {V[:, 0].min():+.0f}..{V[:, 0].max():+.0f} raw vs +-{half:.0f} ({(half - xc) / 10:.1f} cm clear), "
          f"highest {yc:.0f} raw vs {top:.0f} ({(top - yc) / 10:.1f} cm clear) (>= 5 cm)")
    dz = ps[-1].root[2] - ps[0].root[2]
    print(f"INFO bond_b3_vent_crawl: {len(ps)} f loop, root +{dz + G.V_CRAWL:.0f} raw true per cycle ({(dz + G.V_CRAWL) / BG:.1f} BG, "
          f"{G.V_CRAWL / BG * 30:.1f} BG/s at 30 fps)")
    print("test_b3bond_stored:", "FAIL" if bad else "PASS")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
