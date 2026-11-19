#!/usr/bin/env python3
"""Furniture / gesture idles (ids 60+) on the STORED C data (decoded as the
game reads it, root deltas integrated, chr local frame): joint speed and
euler-lerp error (loop seam included), root, feet, the furniture of the
designer 69a3545 anchors (no body vertex inside a box), hand contacts,
locker door swing, K1_front fit of GUARD_STRETCH (28) + stock yawning,
safe break frames. Prints the numbers for the report."""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np  # noqa: E402

import idlekit as I  # noqa: E402
import gen_b3idle as G  # noqa: E402
import posekit as K  # noqa: E402
import b3keys as B  # noqa: E402
import stored as S  # noqa: E402
import rootmotion  # noqa: E402

BG = I.BG
FOOT_TOL = -20.0
SETS = {
    "furniture": ["guard_workbench", "guard_locker_open", "guard_locker_rummage", "guard_cold_corner"],
    "maptable": ["guard_maptable"],
    "gestures": ["guard_beckon", "guard_radio_ear"],
    "lighter": ["guard_lighter_give", "guard_lighter_take"],
}
bad = 0


def check(ok, msg):
    global bad
    print(("PASS " if ok else "FAIL ") + msg)
    bad += not ok


def common(name):
    spec = G.SPECS[name]
    loop = spec["looping"]
    sp, er, at = S.joint_speeds(name, loop)
    check(sp <= 25.0 and er <= 5.0, f"{name}: joints <= {sp:.1f} deg/frame (f{at[0]} j{at[1]}, <= 25), euler lerp <= {er:.1f} deg (<= 5)"
          + (" incl. the loop seam" if loop else ""))
    P = S.poses(name)
    feet = min(float(I.body(p)[:, 1].min()) for p in P)
    check(feet >= FOOT_TOL, f"{name}: lowest body vertex {feet:+.1f} raw (>= {FOOT_TOL:.0f})")
    tr = S.root_track(name)
    mv = max(abs(t[0]) + abs(t[2]) for t in tr)
    print(f"INFO {name}: {len(P)} f = {len(P) / 30:.2f} s{' loop' if loop else ''}; root X/Z travel max {mv:.0f} raw, "
          f"end ({tr[-1][0]}, {tr[-1][2]}) yaw {np.degrees(P[-1].yaw):+.1f}")
    return P


def furniture(name, P, skip=(), margin=0.0, frames=None):
    spec = G.SPECS[name]
    A = I.Anchor(spec["anchor"], spec.get("offset", (0.0, 0.0)), spec.get("yaw", 0.0))
    worst, wf, who = 0.0, 0, None
    clear = 1e9
    for i, p in enumerate(P):
        if frames is not None and i not in frames:
            continue
        V = I.body(p, skip=skip(i) if callable(skip) else skip)
        d, n = A.inside(V, margin)
        if d > worst:
            worst, wf, who = d, i, n
        clear = min(clear, A.clearance(V)[0])
    return worst, wf, who, clear


BAY = (-1510.0, 808.0, 842.0)   # the opened compartment (W1 opening z 808-842, face x -1510)


def locker_pen(A, p, bay_open, skip=()):
    """penetration of the body into the lockers; vertices in the opened
    compartment's doorway (z 807-841, inside the front) are allowed when the
    door is open (reaching in / leaning into the bay)."""
    V = I.body(p, skip=skip)
    if bay_open:
        xz, _y = A.to_world(V)
        V = V[~((xz[:, 1] > BAY[1] + 0.5) & (xz[:, 1] < BAY[2] - 0.5) & (xz[:, 0] >= BAY[0] - 1.0))]
    return A.inside(V)


def breaks(P, ok):
    """frames where both hands are free of contacts (ok(i)) and the body is
    near its own rest: list of runs."""
    runs, cur = [], None
    for i in range(len(P)):
        if ok(i):
            cur = [i, i] if cur is None else [cur[0], i]
        elif cur:
            runs.append(tuple(cur))
            cur = None
    if cur:
        runs.append(tuple(cur))
    return runs


def furniture_set():
    idle0 = B.spose("idle", 0)
    # ---- 60 workbench
    n = "guard_workbench"
    P = common(n)
    pen, f, who, cl = furniture(n, P)
    check(pen <= 0.5, f"{n}: no body vertex in the bench (max {pen:.1f} raw f{f}), closest {cl:.1f} raw")
    fist = [float(I.hand(K.fk(p), 8)[:, 1].min() - G.WB_TOP) for p in P]
    rest = [i for i in range(len(P)) if i < G.LIFT[0] or i > G.LOWER[1] + 2]
    check(max(fist[i] for i in rest) <= 25.0 and min(fist) >= -5.0,
          f"{n}: right fist rests on the bench top {min(fist[i] for i in rest):+.1f}..{max(fist[i] for i in rest):+.1f} raw "
          f"(rifle down), up to {max(fist):.0f} raw when lifted f{G.LIFT[0]}-{G.LOWER[1]}")
    W = K.fk(P[0])
    print(f"INFO {n}: bench front {G.WB_FRONT:.0f} raw ({G.WB_FRONT / BG:.1f} BG) ahead, top {G.WB_TOP:.0f} raw; BACK lean "
          f"{P[0].dd['BACK'][0]:.1f} deg; fist f0 z {W[8][1][2]:.0f}")
    print(f"BREAK {n}: {breaks(P, lambda i: i in rest and not any(a <= i <= c for a, _b, c in G.WIPE))}  (rifle on the bench, "
          f"left hand on the fore-end)")
    # ---- 61 / 62 locker
    n = "guard_locker_open"
    P = common(n)
    tr = S.root_track(n)
    end = np.array([tr[-1][0], tr[-1][2]])
    check(np.linalg.norm(end - G.LK_STAND) <= 6.0 and abs(np.degrees(P[-1].yaw) - G.LK_RUM_YAW) < 0.1,
          f"{n}: ends on the rummage spot {end.round(0).tolist()} raw (authored {G.LK_STAND.tolist()}, engine delta rounding "
          f"{np.linalg.norm(end - G.LK_STAND):.1f} raw), yaw {np.degrees(P[-1].yaw):+.1f} (= RUMMAGE frame {G.LK_RUM_YAW:+.0f})")
    R = S.frames("guard_locker_rummage")
    a, b = S.frames(n)[-1], R[0]
    dj = max(min((x - y) % 65536, (y - x) % 65536) for j in range(1, 15) for x, y in zip(a["joints"][j], b["joints"][j])) * 360 / 65536
    check(dj <= 0.1, f"{n}: last frame == LOCKER_RUMMAGE f0 (joints within {dj:.2f} deg)")
    W0 = K.fk(idle0)
    lag = max(np.linalg.norm(I.GRIP[9] @ K.fk(p)[9][0] + K.fk(p)[9][1] - G._lk_lhand(i, p.root[0], p.root[2], W0))
              for i, p in enumerate(P) if G.DOOR_GRIP <= i <= G.DOOR_PULL)
    check(lag <= 15.0, f"{n}: left hand on the door handle f{G.DOOR_GRIP}-{G.DOOR_PULL} (pulls 0 -> {G.PULL_DEG:.0f} deg), off by <= {lag:.1f} raw")
    dh, df = 0.0, 0
    hand_push = 0.0
    for i, p in enumerate(P):
        Wp = K.fk(p)
        for (fj, j), V in I.PARTS.items():
            d = G.door_hits(V @ Wp[fj][0] + Wp[fj][1], G.door_deg(i))
            if j == 9 and i <= G.DOOR_PULL + 2:
                hand_push = max(hand_push, d)
            elif d > dh:
                dh, df = d, i
    check(dh <= 2.0, f"{n}: door swing (0 -> {G.OPEN_DEG:.0f} deg, f{G.DOOR_GRIP}-{G.DOOR_FREE}) clears the body: max overlap {dh:.1f} raw f{df} "
          f"(the gripping hand pushes on the door face by {hand_push:.1f} raw at the release)")

    # v25fix locker refit (Main's built W1 door): hand on the recessed handle,
    # the getter's door angle follows the stored hand, leaf clearance, sweep
    tab = [G.door_deg(i) for i in range(G.N_OPEN)]
    grip = [I.GRIP[9] @ K.fk(p)[9][0] + K.fk(p)[9][1] for p in P]
    herr = [float(np.linalg.norm(grip[i] - G.door_handle(tab[i], 0.0))) / BG for i in range(G.N_OPEN)]
    follow = max(abs(G.grip_angle(grip[i]) - tab[i]) for i in range(G.DOOR_GRIP + 1, G.DOOR_PULL + 1))
    pull = max(herr[G.DOOR_GRIP:G.DOOR_PULL + 1])
    check(herr[G.DOOR_GRIP] <= 2.0 and pull <= 2.0 and follow <= 0.05 and abs(tab[-1] - G.OPEN_DEG) < 1e-6
          and tab[G.DOOR_GRIP] == 0.0,
          f"{n}: hand on the handle (centre (-1510, 155, 839.5) BG): grab f{G.DOOR_GRIP} {herr[G.DOOR_GRIP]:.2f} BG, pull "
          f"f{G.DOOR_GRIP}-{G.DOOR_PULL} <= {pull:.2f} BG (<= 2); door angle = the hand's within {follow:.3f} deg, "
          f"{tab[G.DOOR_PULL]:.1f} deg at the release, ends {tab[-1]:.1f}")
    print(f"INFO {n}: hand-to-handle BG per frame f{G.DOOR_GRIP - 4}-{G.DOOR_PULL + 4}: "
          + " ".join(f"f{i}:{herr[i]:.2f}" for i in range(G.DOOR_GRIP - 4, G.DOOR_PULL + 5)))
    lo, hi = G.DOOR_GRIP - 6, G.DOOR_PULL + 1          # the hand in the handle recess
    cl, clf, clj, recess = 1e9, 0, 0, 0.0
    for i, p in enumerate(P):
        Wp = K.fk(p)
        for (fj, j), V in I.PARTS.items():
            Vw = V @ Wp[fj][0] + Wp[fj][1]
            if j == 9 and lo <= i <= hi:
                recess = max(recess, G.door_hits(Vw, tab[i]))
                continue
            d = float(G.door_box_dist(Vw, tab[i]).min())
            if d < cl:
                cl, clf, clj = d, i, j
    check(cl > 0.0 and recess <= BG, f"{n}: no body part in the door leaf (34 x 2 x 125 BG) at any frame: min clearance "
          f"{cl:.1f} raw = {cl / BG:.2f} BG (f{clf} part {clj}); the gripping hand f{lo}-{hi} sits in the handle recess "
          f"<= {recess / BG:.2f} BG deep (<= 1)")
    rr = [float(np.hypot(p.root[0] - G.LK_HINGE[0], p.root[2] - G.LK_HINGE[1])) for p in P]
    check(min(rr) > G.LK_SWEEP_R, f"{n}: root never in the door sweep: >= {min(rr) / BG:.1f} BG from the hinge (leaf {G.LK_SWEEP_R / BG:.0f} BG)")
    A = I.Anchor("W1_locker", G.SPECS[n]["offset"], G.SPECS[n].get("yaw", 0.0))
    print(f"BREAK {n}: {breaks(P, lambda i: i < G.DOOR_GRIP - 6 or i > G.DOOR_PULL + 4)}  (hand off the door; after f{G.DOOR_PULL + 4} "
          f"the door swings on by itself, getter portAnimExtLockerDoorAngle)")
    pen, f, who, hp = 0.0, 0, None, 0.0
    for i, p in enumerate(P):
        d, w = locker_pen(A, p, G.door_deg(i) > 60.0, skip=(9,) if G.DOOR_GRIP - 6 <= i <= G.DOOR_PULL + 2 else ())
        if d > pen:
            pen, f, who = d, i, w
        if G.DOOR_GRIP - 6 <= i <= G.DOOR_PULL + 2 and G.door_deg(i) < 1.0:
            hp = max(hp, A.inside(I.body(p))[0])
    check(pen <= 0.5 and hp <= 5.0, f"{n}: body out of the lockers ({pen:.1f} raw f{f} {who or ''}; reaching into the opened bay allowed), "
          f"hand on the closed door's handle touches the face by {hp:.1f} raw (<= 5)")
    n = "guard_locker_rummage"
    P = common(n)
    A = I.Anchor("W1_locker", G.SPECS[n]["offset"], G.SPECS[n].get("yaw", 0.0))
    front = A.to_local([-1510.0, 825.0])[1]
    inside = []
    for i, p in enumerate(P):
        Wp = K.fk(p)
        g = I.GRIP[9] @ Wp[9][0] + Wp[9][1]
        inside.append(g[2] - front)
        V = I.body(p, Wp, skip=(9, 7))
        dd = G.door_hits(V @ K.ry(np.radians(G.LK_RUM_YAW)) + np.array([G.LK_STAND[0], 0.0, G.LK_STAND[1]]), G.OPEN_DEG)
        dh = max(dh, dd) if i else dd
    pen = max(locker_pen(A, p, True)[0] for p in P)
    arm = max(A.inside(I.body(p))[0] for p in P)
    R95 = K.ry(np.radians(G.LK_RUM_YAW))
    o = np.array([G.LK_STAND[0], 0.0, G.LK_STAND[1]])
    cl95 = min(float(G.door_box_dist(I.body(p) @ R95 + o, G.OPEN_DEG).min()) for p in P)
    check(cl95 > 0.0, f"{n}: clear of the open leaf (95 deg) every frame: min {cl95:.1f} raw = {cl95 / BG:.2f} BG")
    depth = []
    for p in P:
        Wp = K.fk(p)
        xz, _y = A.to_world(I.GRIP[9] @ Wp[9][0] + Wp[9][1])
        depth.append(float(xz[0, 0]) + 1510.0)
    print(f"INFO {n}: left grip up to {max(depth):.1f} BG = {max(depth) * BG / 10:.1f} cm past the locker face (x -1510)")
    check(pen <= 0.5 and dh <= 0.5, f"{n}: body out of the lockers ({pen:.1f} raw; arm/head inside the opened bay up to {arm / 10:.1f} cm) "
          f"and the open door ({dh:.1f} raw)")
    print(f"BREAK {n}: {breaks(P, lambda i: depth[i] < -1.0)}  (hand out of the locker: grip > 1 BG in front of the face)")
    print(f"DOOR angle LOCKER_OPEN f0..f{G.N_OPEN - 1}: " + " ".join(f"{G.door_deg(i):.0f}" for i in range(G.N_OPEN)))
    # ---- 63 cold corner
    n = "guard_cold_corner"
    P = common(n)
    pen, f, who, cl = furniture(n, P)
    check(pen <= 0.5, f"{n}: clear of the W2 north wall (closest {cl / BG:.1f} BG)")
    md = []
    for i in range(G.CC_BLOW[1], G.CC_BLOW[3] + 1):
        Wp = K.fk(P[i])
        md.append(float(np.linalg.norm(I.GRIP[9] @ Wp[9][0] + Wp[9][1] - B.mouth_world(Wp))))
    check(max(md) <= 120.0, f"{n}: cupped hand {min(md) / 10:.1f}..{max(md) / 10:.1f} cm from the mouth f{G.CC_BLOW[1]}-{G.CC_BLOW[3]} (blowing)")
    stamp = {}
    for j, (a, b) in G.CC_STAMP.items():
        stamp[j] = max(float(I.body(P[i])[:, 1].min()) for i in range(a, b))
    print(f"INFO {n}: stamps RT f{G.CC_STAMP[14]} LF f{G.CC_STAMP[15]}; exhale (breath puffs) {G.CC_EXHALE}")
    print(f"BREAK {n}: {breaks(P, lambda i: not (G.CC_BLOW[0] <= i <= G.CC_BLOW[4]) and not any(a - 2 <= i <= b + 2 for a, b in G.CC_STAMP.values()))}")
    # ---- K1_front: existing GUARD_STRETCH (28) + stock yawning, fit only
    A = I.Anchor("K1_front")
    for nm, P in (("guard_stretch (28)", S.poses("guard_stretch")),
                  ("stock yawning", [K.from_frame(f) for f in rootmotion.engine_to_pose(B.stock("yawning"))])):
        V = np.concatenate([I.body(p) for p in P])
        d, who = A.inside(V)
        cl, cw = A.clearance(V)
        check(d <= 0.0, f"K1_front {nm}: {len(P)} f, mesh X {V[:, 0].min() / BG:+.1f}..{V[:, 0].max() / BG:+.1f} BG, forward "
              f"{V[:, 2].max() / BG:.1f}, back {V[:, 2].min() / BG:+.1f}, top {V[:, 1].max() / BG:.1f} BG (ceiling 190): "
              f"closest {cl / BG:.1f} BG ({cw}) -> fits, nothing to build")


def maptable_set():
    n = "guard_maptable"
    P = common(n)
    st = [K.from_frame(f) for f in B.stock("idle")]
    pen, f, who, cl = furniture(n, P)
    rl = 1e9
    for p in P:
        W = K.fk(p)
        rl = min(rl, G.MT.clearance(I.rifle_line(W))[0])
    check(pen <= 0.0 and rl > 0.0, f"{n}: body clear of the map table and the two SE boxes (closest {cl / 10:.1f} cm), "
          f"rifle line {rl / 10:.1f} cm")
    S0 = S.frames(n)[0]
    I0 = B.stock("idle")[0]
    d0 = max(min((x - y) % 65536, (y - x) % 65536) for j in range(1, 15) for x, y in zip(S0["joints"][j], I0["joints"][j])) * 360 / 65536
    check(d0 <= 0.5, f"{n}: f0 (= loop end) is stock idle f0 (joints within {d0:.2f} deg): enters from / leaves to the stock idle")
    ang = []
    for k, (f0, f1) in enumerate([(42, 50), (66, 72), (84, 84)]):
        for i in range(f0, f1 + 1):
            W = K.fk(P[i])
            sh, g = W[5][1], I.GRIP[9] @ W[9][0] + W[9][1]
            t = G._mt_spot(k)
            a, b = g - sh, t - sh
            ang.append(math.degrees(math.acos(float(a @ b / np.linalg.norm(a) / np.linalg.norm(b)))))
    check(max(ang) <= 15.0, f"{n}: the left arm points at the map spots (shoulder->hand within {max(ang):.1f} deg of shoulder->spot)")
    A = G.MT
    edge = min(float(np.linalg.norm(A.to_local([x, 580.0]))) for x in np.linspace(415, 635, 221))
    print(f"INFO {n}: pad -> table edge {edge / 10:.1f} cm (nearest, 30 deg right of the look), ahead {A.to_local([565.5, 580.0])[1] / 10:.1f} cm; "
          f"a hand on the map is out of reach, so the guard points from the pad")
    print(f"BREAK {n}: {breaks(P, lambda i: i <= 29 or i >= 124)}  (left hand on the fore-end)")


def hull_pen(V, H):
    """max depth (raw) of points V inside the convex hull of H."""
    from scipy.spatial import ConvexHull
    eq = ConvexHull(H).equations
    d = V @ eq[:, :3].T + eq[:, 3]
    inside = (d <= 0).all(axis=1)
    return float((-d[inside].max(axis=1)).max()) if inside.any() else 0.0


def starts_ends_idle(n):
    I0 = B.stock("idle")[0]
    fr = S.frames(n)
    dd = [max(min((x - y) % 65536, (y - x) % 65536) for j in range(1, 15) for x, y in zip(f["joints"][j], I0["joints"][j])) * 360 / 65536
          for f in (fr[0], fr[-1])]
    check(max(dd) <= 0.5, f"{n}: f0 and the last frame are stock idle f0 (joints within {dd[0]:.2f} / {dd[1]:.2f} deg)")


def hand_on_fore(P, tol=40.0):
    W0 = K.fk(B.spose("idle", 0))
    rel = (W0[9][1] - W0[8][1]) @ W0[8][0].T
    out = []
    for p in P:
        W = K.fk(p)
        out.append(float(np.linalg.norm((W[9][1] - W[8][1]) @ W[8][0].T - rel)) <= tol)
    return out


def head_pen(P, j=9):
    return max(hull_pen(I.HAND[j] @ K.fk(p)[j][0] + K.fk(p)[j][1], I.PARTS[(3, 3)] @ K.fk(p)[3][0] + K.fk(p)[3][1]) for p in P)


def gesture_set():
    n = "guard_beckon"
    P = common(n)
    starts_ends_idle(n)
    el = [float(p.dd["LF_ELBOW"][1]) for p in P]
    a, b, k = G.BK_WAVES
    check(max(el[a:b + 1]) - min(el[a:b + 1]) >= 30.0, f"{n}: {k} curls f{a}-{b}, elbow flexion {min(el[a:b + 1]):.0f}..{max(el[a:b + 1]):.0f} deg")
    on = hand_on_fore(P)
    print(f"BREAK {n}: {breaks(P, lambda i: on[i])}  (left hand on the fore-end; no contacts: any frame blends cleanly)")
    n = "guard_radio_ear"
    P = common(n)
    starts_ends_idle(n)
    de = []
    for i in range(G.RD_HOLD[0], G.RD_HOLD[1] + 1):
        if G.RD_TALK[0] <= i <= G.RD_TALK[1]:
            continue
        W = K.fk(P[i])
        de.append(float(np.linalg.norm(I.GRIP[9] @ W[9][0] + W[9][1] - (G.EAR @ W[3][0] + W[3][1]))))
    hp = head_pen(P)
    check(max(de) <= 75.0 and hp <= 3.0, f"{n}: left hand at the ear f{G.RD_HOLD[0]}-{G.RD_HOLD[1]} (hand centre {min(de) / 10:.1f}-{max(de) / 10:.1f} cm "
          f"from the ear point), hand into the head mesh {hp:.1f} raw")
    on = hand_on_fore(P)
    print(f"BREAK {n}: {breaks(P, lambda i: on[i])}  (left hand on the fore-end; no contacts: any frame blends cleanly)")


def lighter_set():
    from scipy.spatial import cKDTree
    PG, PT = common("guard_lighter_give"), common("guard_lighter_take")
    starts_ends_idle("guard_lighter_give")
    starts_ends_idle("guard_lighter_take")
    check(len(PG) == len(PT), f"lighter pair: same length ({len(PG)} f), start together")

    def tw(V):
        return np.array([G._to_giver(v) for v in np.atleast_2d(V)])
    gap, rg, fl, fxz, lips, hp = 1e9, 1e9, [], [], [], 0.0
    for i in range(len(PG)):
        WG, WT = K.fk(PG[i]), K.fk(PT[i])
        VG, VT = I.body(PG[i], WG), tw(I.body(PT[i], WT))
        gap = min(gap, float(cKDTree(VG).query(VT)[0].min()))
        RT, RG = tw(I.rifle_line(WT)), I.rifle_line(WG)
        rg = min(rg, float(min(np.linalg.norm(RT - r, axis=1).min() for r in RG)))
        tip = G._to_giver(G.CIG @ WT[3][0] + WT[3][1])
        if G.GV_FLAME[0] <= i <= G.GV_FLAME[1]:
            top = (I.HAND[9] @ WG[9][0] + WG[9][1])[:, 1].max()
            fl.append(float(tip[1] - top))
            fxz.append(float(np.linalg.norm((I.GRIP[9] @ WG[9][0] + WG[9][1] - tip)[[0, 2]])))
        if G.TK_LIPS[1] <= i <= G.TK_AWAY[0]:
            lips.append(float(np.linalg.norm(I.GRIP[9] @ WT[9][0] + WT[9][1] - B.mouth_world(WT))))
        hp = max(hp, hull_pen(I.HAND[9] @ WT[9][0] + WT[9][1], I.PARTS[(3, 3)] @ WT[3][0] + WT[3][1]))
    check(gap > 0.0 and rg >= 50.0, f"lighter pair at the documented offset: bodies never touch (closest {gap / 10:.1f} cm), "
          f"rifles >= {rg / 10:.1f} cm apart")
    check(min(fl) >= 20.0 and max(fl) <= 80.0 and max(fxz) <= 25.0, f"lighter: flame f{G.GV_FLAME[0]}-{G.GV_FLAME[1]}: the lighter "
          f"hand's top {min(fl) / 10:.1f}-{max(fl) / 10:.1f} cm under the cigarette tip, centre within {max(fxz) / 10:.1f} cm of it (plan)")
    check(max(lips) <= 100.0 and hp <= 3.0, f"lighter taker: cigarette hand at the lips f{G.TK_LIPS[1]}-{G.TK_AWAY[0]} "
          f"({min(lips) / 10:.1f}-{max(lips) / 10:.1f} cm from the mouth point), into the head mesh {hp:.1f} raw")
    print(f"INFO lighter: TAKER root = giver + {G.LT_REL.tolist()} raw (= ({G.LT_REL[0] / BG:.2f}, 0, {G.LT_REL[2] / BG:.2f}) BG) in "
          f"the giver's frame, yaw {G.LT_YAW:.0f} deg; the giver = taker + the same vector in the taker's frame. "
          f"Inhale f{G.TK_INHALE}, exhale f{G.TK_EXHALE}")
    on = hand_on_fore(PG)
    print(f"BREAK guard_lighter_give: {breaks(PG, lambda i: on[i])}  (hand on the rifle; mid-gesture: break BOTH together)")
    on = hand_on_fore(PT)
    print(f"BREAK guard_lighter_take: {breaks(PT, lambda i: on[i])}")


def main() -> int:
    furniture_set()
    maptable_set()
    gesture_set()
    lighter_set()
    print("test_b3idle_stored:", "FAIL" if bad else "PASS")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
