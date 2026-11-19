#!/usr/bin/env python3
"""Bunker 3 furniture / gesture idles (v25fix stage 5, ids 60+), built on
the stock GoldenEye anims (ROM data, read-only) and keyed like them: held
extremes with smoothstep in-betweens, stock idle legs and weight shift
frame for frame under a keyed upper body, hands pinned per frame by IK
where they touch something (rifle, bench, locker door, table).

Local frame: facing +Z, +X = his right, floor Y 0, root X/Z fixed unless
stated (see idlekit). Anchor numbers: designer-b3-standalone 69a3545."""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np  # noqa: E402
from scipy.spatial.transform import Rotation  # noqa: E402

import idlekit as I  # noqa: E402
import b3keys as B  # noqa: E402
import posekit as K  # noqa: E402
import gen_bunk as GB  # noqa: E402
from gen_death_common import PORT_SRC, emit_c_anim  # noqa: E402

UPPER = ["BACK", "NECK"] + I.ARMS


def _rifle_pose(W):
    """(grip position, R8) of the right hand = the rifle's pose."""
    return W[8][1].copy(), W[8][0].copy()


def _forend_rel(W):
    return (W[9][1] - W[8][1]) @ W[8][0].T, W[9][0] @ W[8][0].T


def solve_upper(base, targets, joints=UPPER, extra=None, lim_back=((-5, -20, -6), (35, 20, 6)), nfev=500, reg=0.02):
    """key solve: targets = [(jid, pos|None, R|None, w)], extra(W, p) -> residuals."""
    lim = dict(I.LIM)
    lim["BACK"] = (np.array(lim_back[0], float), np.array(lim_back[1], float))
    lim["NECK"] = (np.array([-40.0, -60.0, -20.0]), np.array([45.0, 60.0, 20.0]))

    def cost(p):
        W = K.fk(p)
        r = []
        for j, pos, R, w in targets:
            if pos is not None:
                r.append(w * (W[j][1] - pos))
            if R is not None:
                r.append(w * 150.0 * (W[j][0] - R).ravel())
        if extra:
            r += extra(W, p)
        return r
    p, c = K.solve(base, cost, joints=joints, base=False, root=(False, False, False), limits=lim, reg=reg, reg_to=base, nfev=nfev)
    return p, c


def _level(R8, yaw=0.0, pitch=0.0):
    """R8 rotated so the rifle axis is horizontal (+ extra yaw about Y,
    pitch about the horizontal perpendicular), keeping the roll."""
    ax = I.RIFLE_AX @ R8
    want = np.array([ax[0], 0.0, ax[2]])
    want /= np.linalg.norm(want)
    rv = np.cross(ax, want)
    s = np.linalg.norm(rv)
    M = np.eye(3)
    if s > 1e-9:
        M = Rotation.from_rotvec(rv / s * math.asin(min(1.0, s))).as_matrix()
    Y = Rotation.from_euler("y", yaw).as_matrix()
    want2 = Y @ want
    side = np.cross(want2, [0.0, 1.0, 0.0])
    P = Rotation.from_rotvec(side / np.linalg.norm(side) * pitch).as_matrix()
    T = P @ Y @ M                      # column-vector rotation of world dirs
    return R8 @ T.T                    # row convention: dir_world = local @ R


# =========================================================== 60 WORKBENCH
WB = I.Anchor("G9_workbench")
WB_TOP = 55.0 * I.BG                   # 1019.8 raw
WB_FRONT = (1750.0 - WB.root[2]) * I.BG  # 445 raw in front of the root
N_WB = 163                             # = the stock idle loop (legs frame for frame)
# timeline (frames of the 163-f loop)
WIPE = [(10, 22, 34), (40, 52, 64)]    # left hand: out along the barrel, back (2 strokes)
LIFT = (78, 92)                        # rifle up to the chest (inspect)
CYC = (100, 104, 107, 111)             # left hand to the bolt, pull, release, back to the fore-end
LOWER = (116, 132)                     # rifle back onto the bench
GLANCE = (138, 146, 154, 160)          # head: look to the left along the bench and back


def wb_keys():
    idle = B.spose("idle", 0)
    idle.root[[0, 2]] = 0.0
    W0 = K.fk(idle)
    g0, R0 = _rifle_pose(W0)
    rel_p, rel_R = _forend_rel(W0)
    Rb = _level(R0, yaw=math.radians(-8.0))
    # right fist resting on the bench (its lowest vertex ~0.5 cm over the top: the fist
    # hangs 10.7 cm under the wrist joint), rifle across the bench 8 cm in from the edge
    gb = np.array([150.0, WB_TOP + 112.0, WB_FRONT + 80.0])

    def lh_target(g, R, ds=0.0, up=0.0):
        """left hand on the fore-end (rigid to the rifle as in stock idle),
        slid ds raw along the barrel and lifted `up` raw."""
        ax = I.RIFLE_AX @ R
        return g + rel_p @ R + ax * ds + np.array([0.0, up, 0.0]), rel_R @ R

    def bench_extra(W, p):
        V = np.concatenate([I.body(p, W, skip=(10, 11, 12, 13, 14, 15))])
        d, _n = WB.inside(V, margin=5.0)
        return [3.0 * d]
    lp, lR = lh_target(gb, Rb)
    bench, c = solve_upper(I.with_dd(idle, {"BACK": [14.0, 0, 0], "NECK": [18.0, 0, 0]}),
                           [(8, gb, Rb, 2.0), (9, lp, lR, 1.0)], extra=bench_extra)
    # inspect: rifle up at the chest, muzzle turned out to the left-front, pitched up
    Ri = _level(R0, yaw=math.radians(-25.0), pitch=math.radians(12.0))
    gi = np.array([150.0, 1240.0, 330.0])
    lp, lR = lh_target(gi, Ri)
    insp, ci = solve_upper(I.with_dd(idle, {"BACK": [4.0, 0, 0], "NECK": [14.0, 0, 0]}),
                           [(8, gi, Ri, 2.0), (9, lp, lR, 1.0)])
    return dict(idle=idle, bench=bench, insp=insp, gb=gb, Rb=Rb, gi=gi, Ri=Ri, rel=(rel_p, rel_R), lh=lh_target,
                cost=(c, ci))


def build_workbench():
    k = wb_keys()
    st = B.stock("idle")
    bench, insp = k["bench"], k["insp"]
    # upper body key track (held extremes)
    keys = [(0, bench), (LIFT[0], bench), (LIFT[1], insp), (LOWER[0], insp), (LOWER[1], bench), (N_WB, bench)]
    ref = B.keyed(keys, N_WB + 1)
    out = []
    prev = None
    for i in range(N_WB):
        r = I.stock_legs(ref[i], st[i])
        # head: look down at the work on the bench, glance left along it
        gl = float(I.sched(i, [(GLANCE[0], 0.0), (GLANCE[1], 1.0), (GLANCE[2], 1.0), (GLANCE[3], 0.0)]))
        r.dd["NECK"] = r.dd["NECK"] + np.array([-6.0 * gl, 28.0 * gl, 0.0])
        # rifle pose: on the bench <-> at the chest
        u = float(I.sched(i, [(LIFT[0], 0.0), (LIFT[1], 1.0), (LOWER[0], 1.0), (LOWER[1], 0.0)]))
        g = k["gb"] * (1 - u) + k["gi"] * u
        R8 = I.rslerp(k["Rb"], k["Ri"], u)
        # left hand: fore-end, or wiping along the barrel, or on the bolt
        ds = up = 0.0
        for a, b, c in WIPE:
            if a <= i <= c:
                w = float(I.sched(i, [(a, 0.0), (b, 1.0), (c, 0.0)]))
                h = float(I.sched(i, [(a, 0.0), (a + 4, 1.0), (c - 4, 1.0), (c, 0.0)]))
                ds = 260.0 * w
                up = 35.0 * h + 10.0 * math.sin(math.pi * w)
        if CYC[0] - 5 <= i <= CYC[3] + 5:
            w = float(I.sched(i, [(CYC[0] - 5, 0.0), (CYC[0], 1.0), (CYC[2] + 1, 1.0), (CYC[3] + 5, 0.0)]))
            pull = float(I.sched(i, [(CYC[0], 0.0), (CYC[1], 1.0), (CYC[2], 0.0)]))
            ds = (-185.0 - 80.0 * pull) * w
            up = 40.0 * w
        lp, lR = k["lh"](g, R8, ds, up)
        p = I.pin_frame(r, [(8, g, R8, 2.0), (9, lp, lR, 1.0)], I.ARMS, w=35.0, prev=prev)
        out.append(p)
        prev = p
    out.append(out[0].copy())         # wrap pose (loop: N + 1)
    return out


# =========================================================== 61/62 LOCKER
# W1_locker, Main's built door (v25fix locker refit, world BG): the root
# stays at x -1566 (anchor offset 6.2 BG back of the pad, facing +X), the
# locker is recessed in the east wall: door plane x -1510, hinge at
# (x -1510, z 808.5) on the chr's RIGHT, leaf 34 BG wide (z 808..842), 2 BG
# thick, y 0..125 above the floor, opens toward -x (toward the chr) 0..95
# deg; recessed handle centre on the face 62 BG up, 2.5 BG from the free
# edge (z 839.5). The floor swept by the leaf (34 BG around the hinge) is
# blocked: the root never enters it (LK_SWEEP_R + margin).
LK_OFF = (0.0, -6.2)
LK = I.Anchor("W1_locker", LK_OFF)
LK_HINGE = LK.to_local([-1510.0, 808.5])         # (432, 1038) raw: his right, 104 cm ahead
LK_DOOR_W = 34.0 * I.BG
LK_DOOR_T = 2.0 * I.BG
LK_DOOR_H = 125.0 * I.BG
LK_HANDLE_IN, LK_HANDLE_Y, LK_HANDLE_OUT = 2.5 * I.BG, 62.0 * I.BG, 0.0
LK_GRIP_OUT = 1.6 * I.BG       # fist centre 1.6 BG out of the recessed handle (fingers in the recess)
LK_PRE_OUT = 3.5 * I.BG
LK_ELBOW_N, LK_ELBOW_W = 0.6, 0.35
LK_REL_N, LK_REL_A, LK_REL_B = 6, 760.0, 120.0   # release: f38-44 out to 760 raw from the hinge, 120 off the face
LK_SWEEP_R = LK_DOOR_W         # the leaf's swept floor (root must stay out)
N_OPEN = 72
DOOR_GRIP, DOOR_PULL, DOOR_FREE = 24, 38, 58        # grab, pulled to PULL_DEG, swung to OPEN_DEG
OPEN_DEG = 95.0
PULL_DEG = 28.0


def _lk_rel(rx, rz):
    """local root position from (x, z) relative to the hinge."""
    return (LK_HINGE[0] + rx, LK_HINGE[1] + rz)


LK_GRIPSPOT = _lk_rel(-700.0, -380.0)               # grabs the handle from here (r 797 from the hinge)
LK_SIDE = _lk_rel(-600.0, -700.0)                   # backs off in front of the opening leaf while pulling (r 922)
LK_TWIST = 8.0
LK_YAW = 25.0                                       # turned toward the door (his right) while pulling
LK_STAND = np.array(_lk_rel(-560.0, -330.0))        # rummage root (local raw) where OPEN ends (r 650)
LK_RUM_YAW = 20.0                                   # ... turned 20 deg right, toward the bay
OPEN_ROOT = [(0, (0.0, 0.0)), (4, (0.0, 0.0)), (20, LK_GRIPSPOT), (24, LK_GRIPSPOT), (38, LK_SIDE), (50, LK_SIDE),
             (68, tuple(LK_STAND))]
LK_MID = (0.5 * LK_GRIPSPOT[0], 0.5 * LK_GRIPSPOT[1])   # 71 cm to the grip spot: three steps L R L
OPEN_STEPS = {15: [(4, 11, LK_MID, 11.0), (14, 20, LK_GRIPSPOT, 22.0), (25, 33, LK_SIDE, LK_YAW),
                   (50, 59, tuple(LK_STAND), LK_RUM_YAW)],
              14: [(8, 16, LK_GRIPSPOT, 22.0), (30, 38, LK_SIDE, LK_YAW), (57, 66, tuple(LK_STAND), LK_RUM_YAW)]}
OPEN_YAW = [(0, 0.0), (4, 0.0), (20, 22.0), (24, 22.0), (38, LK_YAW), (50, LK_YAW), (68, LK_RUM_YAW)]


def door_deg_plan(f):
    if f <= DOOR_GRIP:
        return 0.0
    if f <= DOOR_PULL:
        u = (f - DOOR_GRIP) / float(DOOR_PULL - DOOR_GRIP)
        return PULL_DEG * (0.5 * u * u + 0.5 * B.ss(u))   # eases in, leaves with speed
    if f <= DOOR_FREE:
        # swinging free: leaves the hand at the pull's own speed, then a
        # longer push-off swing easing out onto OPEN_DEG (cubic Hermite)
        u = (f - DOOR_PULL) / float(DOOR_FREE - DOOR_PULL)
        n = float(DOOR_FREE - DOOR_PULL)
        v0 = PULL_DEG * 1.5 / (DOOR_PULL - DOOR_GRIP) * n      # d(angle)/du at the release
        h00, h10, h01 = 2 * u ** 3 - 3 * u ** 2 + 1, u ** 3 - 2 * u ** 2 + u, -2 * u ** 3 + 3 * u ** 2
        return PULL_DEG * h00 + v0 * h10 + OPEN_DEG * h01
    return OPEN_DEG


_DOOR_TAB = {}


def _stored_door_table():
    """the per-frame door angle as stored for the getter (centidegrees in
    port_anim_guard_locker_open.c), None before the first emit."""
    if "t" not in _DOOR_TAB:
        import re
        t = None
        path = PORT_SRC / "port_anim_guard_locker_open.c"
        if path.exists():
            m = re.search(r"port_anim_guard_locker_open_door_cdeg\[\d+\] = \{([^}]*)\}", path.read_text())
            if m:
                t = [int(v) / 100.0 for v in m.group(1).replace("\n", " ").split(",") if v.strip()]
        _DOOR_TAB["t"] = t
    return _DOOR_TAB["t"]


def door_deg(f):
    """the door angle per LOCKER_OPEN frame as the getter returns it: during
    the pull the angle of the stored (decoded) left grip about the hinge, so
    the door follows the hand exactly; then the free swing to OPEN_DEG
    (door_table()). Falls back to the plan before the first emit."""
    t = _stored_door_table()
    if t is None:
        return door_deg_plan(f)
    return t[max(0, min(N_OPEN - 1, int(f)))]


def door_dir(deg):
    t = math.radians(deg)
    return np.array([-math.cos(t), 0.0, -math.sin(t)])


def door_normal(deg):
    """outer face normal (toward the chr at 0 deg: -Z)."""
    t = math.radians(deg)
    return np.array([math.sin(t), 0.0, -math.cos(t)])


def door_handle(deg, out=LK_HANDLE_OUT):
    h = np.array([LK_HINGE[0], LK_HANDLE_Y, LK_HINGE[1]])
    return h + door_dir(deg) * (LK_DOOR_W - LK_HANDLE_IN) + door_normal(deg) * out


def grip_angle(g, out=LK_GRIP_OUT):
    """door angle (deg) whose handle (fist centre `out` in front of the
    face) is closest to the grip point g: the door follows the hand."""
    d = np.array([g[0] - LK_HINGE[0], g[2] - LK_HINGE[1]])
    a = math.atan2(-d[1], -d[0])
    r = LK_DOOR_W - LK_HANDLE_IN
    best = None
    for sg in (1.0, -1.0):
        t = a + sg * math.atan2(out, r)
        e = np.linalg.norm(door_handle(math.degrees(t), out)[[0, 2]] - np.array([g[0], g[2]]))
        if best is None or e < best[0]:
            best = (e, math.degrees(t))
    return best[1]


def door_table(P):
    """per-frame door angle from the stored poses P of LOCKER_OPEN."""
    hand = [grip_angle(I.GRIP[9] @ K.fk(p)[9][0] + K.fk(p)[9][1]) for p in P]
    t = []
    rel = hand[DOOR_PULL] - door_deg_plan(DOOR_PULL)
    for i in range(N_OPEN):
        if i <= DOOR_GRIP:
            t.append(0.0)
        elif i <= DOOR_PULL:
            t.append(max(0.0, hand[i]))
        elif i <= DOOR_FREE:
            u = (i - DOOR_PULL) / float(DOOR_FREE - DOOR_PULL)
            t.append(door_deg_plan(i) + rel * (1.0 - B.ss(u)))
        else:
            t.append(OPEN_DEG)
    return t


def door_box_dist(V, deg):
    """per-vertex distance (raw, 0 inside) of local vertices V to the leaf
    box (34 x 2 x 125 BG; the 2 BG behind the face plane at 0 deg)."""
    h = np.array([LK_HINGE[0], 0.0, LK_HINGE[1]])
    u = door_dir(deg)
    nrm = door_normal(deg)
    d = np.atleast_2d(V) - h
    a, b, y = d @ u, d @ nrm, d[:, 1]
    da = np.maximum.reduce([-a, np.zeros(len(a)), a - LK_DOOR_W])
    db = np.maximum.reduce([b, np.zeros(len(b)), -LK_DOOR_T - b])
    dy = np.maximum.reduce([-y, np.zeros(len(y)), y - LK_DOOR_H])
    return np.sqrt(da * da + db * db + dy * dy)


def door_hits(V, deg, thick=LK_DOOR_T):
    """max penetration (raw) of local vertices V into the door slab."""
    h = np.array([LK_HINGE[0], 0.0, LK_HINGE[1]])
    u = door_dir(deg)
    nrm = door_normal(deg)
    d = V - h
    a, b, y = d @ u, d @ nrm, V[:, 1]
    pen = np.minimum.reduce([a, LK_DOOR_W - a, b + thick, -b, y, LK_DOOR_H - y])
    return float(max(0.0, pen.max()))


_LOWARM = None


def rifle_low(p, w):
    """right arm (+ rifle) blended toward the lowered one-hand carry of stock
    step_forward_and_hold_one_handed_weapon f0 (fist at the thigh, muzzle down)."""
    global _LOWARM
    if _LOWARM is None:
        _LOWARM = B.spose("step_forward_and_hold_one_handed_weapon", 0)
    if w <= 0.0:
        return p
    q = p.copy()
    for n in I.RARM:
        q.dd[n] = I._dd_slerp(p, _LOWARM, n, w)
    return q


def _lk_upper(fr_idle):
    """stock idle frame with the left hand free (smoke-style: right arm, rifle,
    torso stay stock)."""
    p = K.from_frame(fr_idle)
    p.yaw = 0.0
    return p


def _lk_lhand(i, rx, rz, W0):
    """left wrist target of LOCKER_OPEN frame i (None = keyed only)."""
    Ry = K.ry(math.radians(float(I.sched(i, OPEN_YAW))))
    at = np.array([rx, 0.0, rz])
    start = (I.GRIP[9] @ W0[9][0] + W0[9][1]) @ Ry + at
    reach = np.array([-40.0, 1330.0, 300.0]) @ K.ry(math.radians(LK_RUM_YAW)) + np.array([LK_STAND[0], 0.0, LK_STAND[1]])
    if i <= 8:
        return start
    if i <= DOOR_GRIP:
        # reaches out to a point 6.5 cm in front of the handle, then straight
        # in onto it along the face normal (no sweep over the closed face)
        pre = door_handle(0.0, LK_GRIP_OUT + LK_PRE_OUT)
        if i <= DOOR_GRIP - 6:
            u = float(I.sched(i, [(8, 0.0), (DOOR_GRIP - 6, 1.0)]))
            return start * (1 - u) + pre * u
        u = float(I.sched(i, [(DOOR_GRIP - 6, 0.0), (DOOR_GRIP - 2, 1.0)]))
        return pre * (1 - u) + door_handle(0.0, LK_GRIP_OUT) * u
    if i <= DOOR_PULL:
        return door_handle(door_deg_plan(i), LK_GRIP_OUT)
    # lets go cleanly: first off the face and out past the free edge in the
    # frame of the still-swinging leaf (it can never catch the hand), then
    # one arc to the chest
    chest = np.array([-150.0, 1230.0, 120.0]) @ Ry + at
    r0 = LK_DOOR_W - LK_HANDLE_IN
    if i <= DOOR_PULL + LK_REL_N:
        t = (i - DOOR_PULL) / float(LK_REL_N)
        u = B.ss(t)
        deg = door_deg_plan(i)
        a = r0 + (LK_REL_A - r0) * u
        b = LK_GRIP_OUT + (LK_REL_B - LK_GRIP_OUT) * math.sin(0.5 * math.pi * min(1.0, 2.0 * t))
        h = np.array([LK_HINGE[0], LK_HANDLE_Y, LK_HINGE[1]])
        return h + door_dir(deg) * a + door_normal(deg) * b + np.array([0.0, 60.0 * u, 0.0])
    if i <= DOOR_PULL + 14:
        deg = door_deg_plan(DOOR_PULL + LK_REL_N)
        p0 = (np.array([LK_HINGE[0], LK_HANDLE_Y + 60.0, LK_HINGE[1]]) + door_dir(deg) * LK_REL_A
              + door_normal(deg) * LK_REL_B)
        u = float(I.sched(i, [(DOOR_PULL + LK_REL_N, 0.0), (DOOR_PULL + 14, 1.0)]))
        return p0 * (1 - u) + chest * u
    u = float(I.sched(i, [(DOOR_PULL + 14, 0.0), (N_OPEN - 1, 1.0)]))
    return chest * (1 - u) + reach * u


def build_locker_open():
    st = B.stock("idle")
    W0 = K.fk(B.spose("idle", 0))
    body, prev, roots = [], None, []
    for i in range(N_OPEN):
        r = _lk_upper(st[i])
        rx, rz = I.sched(i, [(f, np.array(v)) for f, v in OPEN_ROOT])
        roots.append((rx, rz))
        r.root = np.array([rx, r.root[1], rz])
        r.yaw = math.radians(float(I.sched(i, OPEN_YAW)))
        lean = float(I.sched(i, [(8, 0.0), (20, 6.0), (DOOR_PULL, 4.0), (DOOR_FREE, 0.0), (64, 5.0), (N_OPEN, 8.0)]))
        twist = float(I.sched(i, [(8, 0.0), (20, 8.0), (DOOR_PULL, LK_TWIST), (DOOR_FREE, -4.0), (N_OPEN, 0.0)]))
        r.dd["BACK"] = r.dd["BACK"] + np.array([lean, twist, 0.0])
        look = float(I.sched(i, [(4, 0.0), (12, 1.0), (DOOR_FREE, 1.0), (N_OPEN, 0.4)]))
        nyaw = float(I.sched(i, [(4, 0.0), (12, 18.0), (DOOR_PULL - 4, 18.0), (DOOR_FREE, -6.0), (N_OPEN, -6.0)]))
        r.dd["NECK"] = r.dd["NECK"] + np.array([6.0 * look, nyaw, 0.0])
        r = rifle_low(r, float(I.sched(i, [(6, 0.0), (20, 1.0)])))
        q = I.legs_frame(r, i, OPEN_STEPS, prev=prev)
        body.append(q)
        prev = q

    fore = float(np.linalg.norm(W0[9][1] - W0[7][1]))

    def pins(i):
        rx, rz = roots[i]
        g = _lk_lhand(i, rx, rz, W0)
        out = [(9, g, None, 1.0, I.GRIP[9])]
        if DOOR_GRIP - 6 <= i <= DOOR_PULL + 1:
            # forearm off the door face: the elbow held out along the face
            # normal, leaning toward the shoulder (soft)
            deg = door_deg_plan(min(i, DOOR_PULL))
            sh = K.fk(body[i])[5][1]
            to_sh = sh - g
            to_sh[1] = 0.0
            to_sh /= np.linalg.norm(to_sh)
            e = LK_ELBOW_N * door_normal(deg) + (1.0 - LK_ELBOW_N) * to_sh
            e /= np.linalg.norm(e)
            out.append((7, g + e * fore + np.array([0.0, -60.0, 0.0]), None, LK_ELBOW_W))
        return out
    return I.arm_track(body, pins, [8, 13, 18, DOOR_GRIP - 2, DOOR_GRIP, 30, 35, DOOR_PULL, DOOR_PULL + 3, DOOR_PULL + 6, DOOR_PULL + 10, DOOR_PULL + 14, 58, 64, N_OPEN - 1], I.LARM2, w=30.0)


N_RUM = 120
# rummage keys (frame, grip target in the RUMMAGE frame (root at LK_STAND), BACK lean, NECK pitch/yaw)
# v25fix locker refit: the stand stays out of the leaf sweep (545 raw left
# of the hinge; the bay spans 0..630 left of it), turned LK_RUM_YAW right:
# the in-locker keys are bay points (x, y, depth past the face; relative to
# the hinge) in the free-edge half of the bay the left hand reaches


def _rum_local(rx, y, depth):
    w = np.array([LK_HINGE[0] + rx - LK_STAND[0], y, LK_HINGE[1] + depth - LK_STAND[1]])
    return tuple(w @ K.ry(math.radians(LK_RUM_YAW)).T)


RUM_KEYS = [(0, None, 8.0, (10.0, 0.0)), (12, _rum_local(-470.0, 1690.0, 110.0), 0.0, (-14.0, 4.0)),
            (36, _rum_local(-430.0, 1350.0, 150.0), 8.0, (6.0, 8.0)), (60, _rum_local(-470.0, 1090.0, 110.0), 26.0, (26.0, 4.0)),
            (88, (-70.0, 1340.0, 260.0), 6.0, (24.0, -8.0)), (104, (-70.0, 1340.0, 260.0), 6.0, (22.0, -10.0)),
            (N_RUM, None, 8.0, (10.0, 0.0))]
JIGGLE = [(16, 32), (40, 56), (62, 70)]            # hand rummages (small loops) while held in the locker
_OPEN_END = {}


def open_end():
    if "p" not in _OPEN_END:
        _OPEN_END["p"] = build_named("guard_locker_open")[1][-1]
    return _OPEN_END["p"]


def build_locker_rummage():
    end = K.from_frame(open_end())
    end.yaw = 0.0
    end.root = np.array([0.0, end.root[1], 0.0])
    W = K.fk(end)
    start = I.GRIP[9] @ W[9][0] + W[9][1]
    base_back, base_neck = end.dd["BACK"].copy(), end.dd["NECK"].copy()
    lean0 = RUM_KEYS[0][2]
    neck0 = np.array(RUM_KEYS[0][3])
    refs, tg = [], []
    for i in range(N_RUM):
        r = end.copy()
        lean = float(I.sched(i, [(f, l) for f, _t, l, _n in RUM_KEYS])) - lean0
        nk = I.sched(i, [(f, np.array(n)) for f, _t, _l, n in RUM_KEYS]) - neck0
        r.dd["BACK"] = base_back + np.array([lean, 0.0, 0.0])
        r.dd["NECK"] = base_neck + np.array([nk[0], nk[1], 0.0])
        pts = [(f, np.array(t) if t is not None else start) for f, t, _l, _n in RUM_KEYS]
        g = I.sched(i, pts)
        for a, b in JIGGLE:
            if a <= i <= b:
                u = (i - a) / float(b - a)
                g = g + B.ss(min(1.0, 4 * u, 4 * (1 - u))) * np.array([40.0 * math.sin(4 * math.pi * u), 25.0 * math.sin(2 * math.pi * u), 20.0 * math.cos(4 * math.pi * u) - 20.0])
        refs.append(r)
        tg.append(g)
    # keep every target inside the arm's reach (soft clamp at 43-47 cm from
    # the shoulder, arm max 51.6): a straight, saturated arm flips the shoulder
    for i, r in enumerate(refs):
        sh = K.fk(r)[5][1]
        d = tg[i] - sh
        n = float(np.linalg.norm(d))
        if n > 430.0:
            tg[i] = sh + d / n * (430.0 + 40.0 * math.tanh((n - 430.0) / 40.0))
    kf = sorted([f for f, *_ in RUM_KEYS if f < N_RUM] + [24, 48, N_RUM - 1])
    out = I.arm_track(refs, lambda i: [(9, tg[i], None, 1.0, I.GRIP[9])], kf, I.LARM2, w=30.0,
                      fixed={0: end, N_RUM - 1: end}, nopin=(0,) + tuple(range(71, 88)))
    # f71-87: the arm comes out of the locker on the keyed track alone (the
    # low-shelf key has the arm straight; pinning the hand path there flips
    # the shoulder)
    out[0] = end.copy()
    for n in I.LARM:
        out[0].dd[n] = end.dd[n].copy()
    out.append(out[0].copy())
    return out


# =========================================================== 63 COLD_CORNER
CC = I.Anchor("W2_coldcorner")
N_CC = 163                                          # = the stock idle loop (legs frame for frame)
CC_RUB = [(10, 52, 4), (98, 122, 2)]                # (from, to, strokes): left hand rubs over the right fist
CC_BLOW = (55, 68, 72, 84, 98)                      # hand to the mouth, cupped; exhale 72-84; back down
CC_STAMP = {14: (126, 133), 15: (137, 144)}         # stamps the feet (RT, LF), 5 cm lift
CC_SHIVER = (148, 158)
CC_EXHALE = [(72, 84), (24, 30), (110, 116)]        # breath puffs (main: into the hands)


def build_cold_corner():
    st = B.stock("idle")
    refs, tg = [], []
    plan = {j: [(a, b, (0.0, 0.0))] for j, (a, b) in CC_STAMP.items()}
    prev = None
    for i in range(N_CC):
        r = K.from_frame(st[i])
        r.yaw = 0.0
        r.root = np.array([0.0, r.root[1], 0.0])
        hunch = float(I.sched(i, [(0, 1.0)]))
        shiver = 0.0
        if CC_SHIVER[0] <= i <= CC_SHIVER[1]:
            u = (i - CC_SHIVER[0]) / float(CC_SHIVER[1] - CC_SHIVER[0])
            shiver = math.sin(u * 5 * math.pi) * math.sin(u * math.pi)
        blow = float(I.sched(i, [(CC_BLOW[0], 0.0), (CC_BLOW[1], 1.0), (CC_BLOW[3], 1.0), (CC_BLOW[4], 0.0)]))
        r.dd["BACK"] = r.dd["BACK"] + np.array([7.0 * hunch + 3.0 * blow, 2.5 * shiver, 1.5 * shiver])
        r.dd["NECK"] = r.dd["NECK"] + np.array([8.0 + 6.0 * blow, -4.0 * blow, 0.0])
        if any(a - 2 <= i <= b + 2 for a, b in CC_STAMP.values()):
            r = I.legs_frame(r, i, {j: [(a, b, (0.0, 0.0))] for j, (a, b) in CC_STAMP.items()}, prev=prev)
        W = K.fk(r)
        fist = I.GRIP[8] @ W[8][0] + W[8][1]
        fore = I.GRIP[9] @ W[9][0] + W[9][1]
        rub = fist + np.array([-60.0, 45.0, 10.0])
        mouth = B.mouth_world(W) + np.array([-15.0, -45.0, 70.0])
        on = float(I.sched(i, [(4, 0.0), (CC_RUB[0][0], 1.0), (CC_RUB[1][1] + 4, 1.0), (N_CC - 8, 0.0)]))
        g = fore * (1 - on) + rub * on
        for a, b, n in CC_RUB:
            if a <= i <= b:
                u = (i - a) / float(b - a)
                env = B.ss(min(1.0, 5 * u, 5 * (1 - u)))
                g = g + env * np.array([70.0 * math.sin(2 * math.pi * n * u), 20.0 * math.sin(4 * math.pi * n * u), 0.0])
        g = g * (1 - blow) + mouth * blow
        refs.append(r)
        tg.append(g)
        prev = r
    kf = [0, 8, 30, 52, CC_BLOW[0], CC_BLOW[1], CC_BLOW[3], CC_BLOW[4], 110, 126, N_CC - 8, N_CC - 1]
    idle0 = refs[0].copy()
    last = refs[N_CC - 1].copy()
    for n in I.LARM:
        last.dd[n] = idle0.dd[n].copy()
    out = I.arm_track(refs, lambda i: [(9, tg[i], None, 1.0, I.GRIP[9])], kf, I.LARM2, w=30.0,
                      fixed={0: idle0, N_CC - 1: last}, nopin=(0, N_CC - 1))
    out.append(out[0].copy())
    return out


# =========================================================== 64 MAPTABLE
# B1_maptable: the pad is 27.7 BG (51 cm) off the table's south edge, the edge
# runs 30 deg across the look and the near edge point is 24 cm right / 45 cm
# ahead: a hand on the map is out of reach (20-29 cm short at a 38 deg lean,
# the stock idle body clears the table by only 6 cm 4 BG further in). So the
# guard studies the map from the pad ("Blick ueber die Karte"): head down,
# left hand off the fore-end pointing at spots on the map (stock
# extending_left_hand reach), sweeps between them, hand to the chin
# (coughing_standing / yawning hand-to-face timing), glances up at the north
# screens; right arm, rifle and legs = stock idle frame for frame (as
# SMOKE_IDLE), f0 and the loop end = stock idle f0.
MT = I.Anchor("B1_maptable")
N_MT = 163
MT_TOP = 50.0 * I.BG
MT_SPOTS = [(560.0, 615.0), (600.0, 640.0), (520.0, 660.0)]    # world BG on the map
# left hand: fore-end -> A (hold, 2 taps) -> sweep to B -> C -> chin -> fore-end
MT_HAND = [(0, "fore"), (28, "fore"), (42, 0), (50, 0), (66, 1), (72, 1), (84, 2), (96, "chin"), (112, "chin"), (126, "fore"),
           (N_MT, "fore")]
MT_TAPS = [(43, 49), (67, 71)]
MT_LOOKUP = (128, 136, 144, 152)                                 # glance up at the B1 north screens (z 900)


def _mt_spot(k):
    t = MT.to_local(MT_SPOTS[k])
    return np.array([t[0], MT_TOP, t[1]])


def build_maptable():
    st = B.stock("idle")
    refs, tg = [], []
    for i in range(N_MT):
        r = K.from_frame(st[i])
        r.yaw = 0.0
        r.root = np.array([0.0, r.root[1], 0.0])
        study = float(I.sched(i, [(0, 0.0), (14, 1.0), (124, 1.0), (128, 0.6), (152, 0.6), (158, 0.0)]))
        up = float(I.sched(i, [(MT_LOOKUP[0], 0.0), (MT_LOOKUP[1], 1.0), (MT_LOOKUP[2], 1.0), (MT_LOOKUP[3], 0.0)]))
        chin = float(I.sched(i, [(86, 0.0), (96, 1.0), (112, 1.0), (122, 0.0)]))
        nod = math.sin((i - 96) / 16.0 * 2 * math.pi) * 3.0 if 96 <= i <= 112 else 0.0
        r.dd["BACK"] = r.dd["BACK"] + np.array([7.0 * study - 3.0 * chin, 5.0 * study, 0.0])
        r.dd["NECK"] = r.dd["NECK"] + np.array([24.0 * study - 30.0 * up + nod, -6.0 * study + 30.0 * up, 0.0])
        W = K.fk(r)
        fore = I.GRIP[9] @ W[9][0] + W[9][1]
        sh = W[5][1]

        def spot(k, tap=0.0):
            d = _mt_spot(k) - sh
            return sh + d / np.linalg.norm(d) * (450.0 - 30.0 * tap) + np.array([0.0, -25.0 * tap, 0.0])

        tap = 0.0
        for a, b in MT_TAPS:
            if a <= i <= b:
                tap = abs(math.sin((i - a) / float(b - a) * 2 * math.pi))
        pts = []
        for f, w in MT_HAND:
            if w == "fore":
                pts.append((f, fore))
            elif w == "chin":
                pts.append((f, B.mouth_world(W) + np.array([-20.0, -80.0, 55.0])))
            else:
                pts.append((f, spot(w, tap)))
        g = I.sched(i, pts)
        refs.append(r)
        tg.append(g)
    kf = [0, 28, 36, 42, 50, 58, 66, 72, 78, 84, 90, 96, 112, 119, 126, N_MT - 1]
    first = refs[0].copy()
    last = refs[N_MT - 1].copy()
    for n in I.LARM:
        last.dd[n] = K.from_frame(st[N_MT - 1]).dd[n].copy()
    out = I.arm_track(refs, lambda i: [(9, tg[i], None, 1.0, I.GRIP[9])], kf, I.LARM2, w=30.0,
                      fixed={0: first, N_MT - 1: last}, nopin=(0, N_MT - 1))
    out.append(out[0].copy())
    return out


def scene_guard_maptable(i, W):
    return []


# =========================================================== 65 BECKON / 66 RADIO_EAR
# one-shots anywhere (no anchor): start on stock idle f0, stock idle legs,
# right arm and rifle frame for frame, last 12 frames blend back to idle f0
# (the last frame IS stock idle f0: Main returns to the stock idle loop).
N_BK = 66
BK_UP = (6, 18)                    # left hand off the fore-end, up in front of the left shoulder
BK_WAVES = (20, 44, 3)             # three "come here" curls (elbow flexion, fist turned up)
BK_DOWN = (46, 56)                 # back on the fore-end
N_RD = 111
RD_UP = (8, 27)                    # left hand to the left ear (earpiece / radio)
RD_HOLD = (27, 84)                 # listening: head tilted into the hand, eyes down-left
RD_ACK = (60, 68)                  # nod: acknowledged
RD_TALK = (70, 80)                 # hand a little forward to the mouth side (answers)
RD_DOWN = (84, 100)
EAR = np.array([-78.0, -5.0, 25.0])    # headjoe left ear (joint-3 frame), hand centre 6 cm outside it


def _back_to_idle(p, i, n, idle0, span=12):
    w = float(I.sched(i, [(n - 1 - span, 0.0), (n - 1, 1.0)]))
    if w <= 0.0:
        return p
    q = p.copy()
    for nm in q.dd:
        q.dd[nm] = I._dd_slerp(p, idle0, nm, w)
    q.root = p.root * (1 - w) + idle0.root * w
    q.R_base = I.rslerp(p.R_base, idle0.R_base, w)
    return q


def _idle_refs(n):
    st = B.stock("idle")
    out = []
    for i in range(n):
        r = K.from_frame(st[i])
        r.yaw = 0.0
        r.root = np.array([0.0, r.root[1], 0.0])
        out.append(r)
    return out


def build_beckon():
    refs = _idle_refs(N_BK)
    idle0 = refs[0].copy()
    tg = []
    for i, r in enumerate(refs):
        look = float(I.sched(i, [(2, 0.0), (12, 1.0), (BK_DOWN[0], 1.0), (BK_DOWN[1] + 4, 0.0)]))
        r.dd["NECK"] = r.dd["NECK"] + np.array([-4.0 * look, 0.0, 0.0])            # chin up at the one he calls
        r.dd["BACK"] = r.dd["BACK"] + np.array([0.0, 6.0 * look, 0.0])             # left shoulder a little forward
        W = K.fk(r)
        fore = I.GRIP[9] @ W[9][0] + W[9][1]
        out_p = np.array([-150.0, 1330.0, 340.0])
        curl = np.array([-165.0, 1420.0, 215.0])
        a, b, n = BK_WAVES
        c = 0.0
        if a <= i <= b:
            u = (i - a) / float(b - a)
            c = 0.5 - 0.5 * math.cos(2 * math.pi * n * u)
        up = float(I.sched(i, [(BK_UP[0], 0.0), (BK_UP[1], 1.0), (BK_DOWN[0], 1.0), (BK_DOWN[1], 0.0)]))
        g = fore * (1 - up) + (out_p * (1 - c) + curl * c) * up
        tg.append(g)
    kf = [0, BK_UP[0], 13, BK_UP[1], 24, 28, 32, 36, 40, BK_WAVES[1], BK_DOWN[0], 51, BK_DOWN[1], N_BK - 1]
    out = I.arm_track(refs, lambda i: [(9, tg[i], None, 1.0, I.GRIP[9])], kf, I.LARM2, w=30.0,
                      fixed={0: idle0, N_BK - 1: idle0}, nopin=(0, N_BK - 1))
    return [_back_to_idle(p, i, N_BK, idle0) for i, p in enumerate(out)]


def build_radio_ear():
    refs = _idle_refs(N_RD)
    idle0 = refs[0].copy()
    tg = []
    for i, r in enumerate(refs):
        hold = float(I.sched(i, [(RD_UP[0], 0.0), (RD_UP[1], 1.0), (RD_HOLD[1], 1.0), (RD_DOWN[1], 0.0)]))
        nod = math.sin((i - RD_ACK[0]) / float(RD_ACK[1] - RD_ACK[0]) * math.pi) if RD_ACK[0] <= i <= RD_ACK[1] else 0.0
        talk = float(I.sched(i, [(RD_TALK[0], 0.0), (RD_TALK[0] + 3, 1.0), (RD_TALK[1] - 3, 1.0), (RD_TALK[1], 0.0)]))
        # conversation_listener head: tilted toward the ear, eyes down-left, nod
        r.dd["NECK"] = r.dd["NECK"] + np.array([12.0 * hold + 10.0 * nod - 4.0 * talk, -14.0 * hold, -9.0 * hold])
        r.dd["BACK"] = r.dd["BACK"] + np.array([2.0 * hold, -4.0 * hold, 0.0])
        W = K.fk(r)
        fore = I.GRIP[9] @ W[9][0] + W[9][1]
        R3, t3 = W[3]
        ear = (EAR + np.array([-62.0, -10.0, 0.0])) @ R3 + t3
        mouthside = np.array([-110.0, -60.0, 115.0]) @ R3 + t3
        e = ear * (1 - talk) + mouthside * talk
        g = fore * (1 - hold) + e * hold
        tg.append(g)
    kf = [0, RD_UP[0], 14, 19, RD_UP[1], 40, RD_ACK[0], RD_TALK[0] + 3, RD_TALK[1], RD_HOLD[1], 90, 95, RD_DOWN[1], N_RD - 1]
    out = I.arm_track(refs, lambda i: [(9, tg[i], None, 1.0, I.GRIP[9])], kf, I.LARM2, w=30.0,
                      fixed={0: idle0, N_RD - 1: idle0}, nopin=(0, N_RD - 1))
    return [_back_to_idle(p, i, N_RD, idle0) for i, p in enumerate(out)]


def scene_guard_beckon(i, W):
    return []


def scene_guard_radio_ear(i, W):
    return []


# =========================================================== 67 LIGHTER_GIVE / 68 LIGHTER_TAKE
# paired one-shots (play together, same start frame): the GIVER root at the
# origin facing +Z, the TAKER root at LT_REL = (-120, 0, 620) raw in the
# giver's frame (12 cm to the giver's left, 62 cm ahead), facing the giver
# (yaw 180 deg). Both start and end on stock idle f0; legs / right arm /
# rifle = stock idle frame for frame. Taker = SMOKE_IDLE's lips pose (stock
# coughing_standing hand-to-mouth timing) + lean in; giver = extending_left_
# hand reach with a pocket draw (stock idle -> chest).
N_LT = 112
LT_REL = np.array([-120.0, 0.0, 620.0])
LT_YAW = 180.0
# taker
TK_LIPS = (6, 22)             # cigarette to the lips
TK_LEAN = (22, 36, 66, 78)    # leans in to the flame, back
TK_INHALE = (46, 64)
TK_AWAY = (78, 90)            # cigarette off the lips (hand at the chest), then back to the fore-end
TK_EXHALE = (84, 100)
TK_FORE = (90, 100)
CIG = np.array([0.0, -24.0, 215.0])     # cigarette tip in the head frame (mouth (0, -20, 135) + 8 cm)
# giver
GV_POCKET = (8, 20, 24)       # hand to the left breast pocket, lighter out
GV_REACH = (24, 38)           # lighter under the cigarette tip
GV_FLICK = (38, 41)           # thumb strike (small dip)
GV_FLAME = (41, 68)           # flame lit, held 4 cm under the tip
GV_BACK = (70, 84, 88, 100)   # lighter shut f70, into the pocket f84, hand back to the fore-end f100


def _taker_frames():
    refs = _idle_refs(N_LT)
    idle0 = refs[0].copy()
    tg = []
    for i, r in enumerate(refs):
        lean = float(I.sched(i, [(TK_LEAN[0], 0.0), (TK_LEAN[1], 1.0), (TK_LEAN[2], 1.0), (TK_LEAN[3], 0.0)]))
        inh = float(I.sched(i, [(TK_INHALE[0], 0.0), (TK_INHALE[0] + 4, 1.0), (TK_INHALE[1] - 3, 1.0), (TK_INHALE[1], 0.0)]))
        exh = float(I.sched(i, [(TK_EXHALE[0], 0.0), (TK_EXHALE[0] + 4, 1.0), (TK_EXHALE[1], 0.0)]))
        r.dd["BACK"] = r.dd["BACK"] + np.array([9.0 * lean - 2.0 * inh, 0.0, 0.0])
        r.dd["NECK"] = r.dd["NECK"] + np.array([8.0 * lean - 3.0 * inh - 10.0 * exh, -4.0 * lean, 0.0])
        W = K.fk(r)
        fore = I.GRIP[9] @ W[9][0] + W[9][1]
        R3, t3 = W[3]
        lips = np.array([-25.0, -100.0, 175.0]) @ R3 + t3        # fist just under the cigarette, at the lips (smoke_idle lips)
        chest = np.array([-120.0, 1300.0, 260.0])
        on = float(I.sched(i, [(TK_LIPS[0], 0.0), (TK_LIPS[1], 1.0), (TK_AWAY[0], 1.0), (TK_AWAY[1], 0.0)]))
        ch = float(I.sched(i, [(TK_AWAY[0], 0.0), (TK_AWAY[1], 1.0), (TK_FORE[0], 1.0), (TK_FORE[1], 0.0)]))
        g = lips * on + chest * ch + fore * max(0.0, 1.0 - on - ch)
        tg.append(g)
    kf = [0, TK_LIPS[0], 14, TK_LIPS[1], TK_LEAN[1], 46, 56, TK_LEAN[2], TK_LEAN[3], 84, TK_AWAY[1], 95, TK_FORE[1], N_LT - 1]
    out = I.arm_track(refs, lambda i: [(9, tg[i], None, 1.0, I.GRIP[9])], kf, I.LARM2, w=30.0,
                      fixed={0: idle0, N_LT - 1: idle0}, nopin=(0, N_LT - 1))
    return [_back_to_idle(p, i, N_LT, idle0) for i, p in enumerate(out)]


_TAKER: dict = {}


def build_lighter_take():
    if "p" not in _TAKER:
        _TAKER["p"] = _taker_frames()
    return [p.copy() for p in _TAKER["p"]]


def _to_giver(v):
    """taker-local raw point -> giver-local raw point."""
    c, s = math.cos(math.radians(LT_YAW)), math.sin(math.radians(LT_YAW))
    x, y, z = v
    return LT_REL + np.array([c * x + s * z, y, -s * x + c * z])


def cig_tip_giver(i):
    W = K.fk(build_lighter_take()[i])
    R3, t3 = W[3]
    return _to_giver(CIG @ R3 + t3)


def build_lighter_give():
    refs = _idle_refs(N_LT)
    idle0 = refs[0].copy()
    tg = []
    for i, r in enumerate(refs):
        reach = float(I.sched(i, [(GV_REACH[0], 0.0), (GV_REACH[1], 1.0), (GV_BACK[0], 1.0), (GV_BACK[1], 0.0)]))
        r.dd["BACK"] = r.dd["BACK"] + np.array([3.0 * reach, 5.0 * reach, 0.0])
        r.dd["NECK"] = r.dd["NECK"] + np.array([10.0 * reach, -6.0 * reach, 0.0])     # watches the flame
        W = K.fk(r)
        fore = I.GRIP[9] @ W[9][0] + W[9][1]
        pocket = np.array([-90.0, 1330.0, 150.0])
        flick = 0.0
        if GV_FLICK[0] <= i <= GV_FLICK[1]:
            flick = math.sin((i - GV_FLICK[0]) / float(GV_FLICK[1] - GV_FLICK[0]) * math.pi)
        flame = cig_tip_giver(i) + np.array([0.0, -110.0 - 15.0 * flick, 0.0])   # flame 4 cm under the tip, hand under it
        pk = float(I.sched(i, [(GV_POCKET[0], 0.0), (GV_POCKET[1], 1.0), (GV_POCKET[2], 1.0), (GV_REACH[0], 1.0),
                               (GV_REACH[1], 0.0), (GV_BACK[0], 0.0), (GV_BACK[1], 1.0), (GV_BACK[2], 1.0), (GV_BACK[3], 0.0)]))
        out_of_pocket = float(I.sched(i, [(GV_POCKET[0], 0.0), (GV_POCKET[1], 1.0), (GV_BACK[2], 1.0), (GV_BACK[3], 0.0)]))
        g = fore * (1.0 - out_of_pocket) + (pocket * pk + flame * (1.0 - pk)) * out_of_pocket
        tg.append(g)
    kf = [0, GV_POCKET[0], 14, GV_POCKET[1], GV_POCKET[2], 31, GV_REACH[1], 50, 60, GV_FLAME[1], GV_BACK[0], 77, GV_BACK[1],
          GV_BACK[2], 94, GV_BACK[3], N_LT - 1]
    out = I.arm_track(refs, lambda i: [(9, tg[i], None, 1.0, I.GRIP[9])], kf, I.LARM2, w=30.0,
                      fixed={0: idle0, N_LT - 1: idle0}, nopin=(0, N_LT - 1))
    return [_back_to_idle(p, i, N_LT, idle0) for i, p in enumerate(out)]


def _partner_segs(P, i, rel, yaw):
    """the partner's skeleton in this chr's frame (preview)."""
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    W = K.fk(P[i])
    pts = {j: rel + np.array([c * t[0] + s * t[2], t[1], -s * t[0] + c * t[2]]) for j, (_R, t) in W.items()}
    col = (150, 150, 220)
    return [(col, (pts[j], pts[K.PARENT[j]])) for j in pts if K.PARENT.get(j) in pts]


def scene_guard_lighter_give(i, W):
    return _partner_segs(build_lighter_take(), i, LT_REL, LT_YAW)


def scene_guard_lighter_take(i, W):
    # the giver in the taker's frame: inverse offset
    c, s = math.cos(math.radians(-LT_YAW)), math.sin(math.radians(-LT_YAW))
    rel = -np.array([c * LT_REL[0] + s * LT_REL[2], 0.0, -s * LT_REL[0] + c * LT_REL[2]])
    return _partner_segs(build_lighter_give(), i, rel, -LT_YAW)


def scene_guard_cold_corner(i, W):
    return []


def _door_segs(deg, shift=(0.0, 0.0), yaw=0.0):
    """door leaf outline in the anim frame (OPEN frame, or the RUMMAGE frame:
    root at `shift`, turned `yaw` deg right)."""
    R = K.ry(math.radians(yaw))
    o = np.array([shift[0], 0.0, shift[1]])
    h = np.array([LK_HINGE[0], 0.0, LK_HINGE[1]])
    e = h + door_dir(deg) * LK_DOOR_W
    up = np.array([0, LK_DOOR_H, 0])
    loc = [(v - o) @ R.T for v in (h, e, h + up, e + up)]
    col = (200, 160, 90)
    return [(col, (loc[0], loc[1])), (col, (loc[2], loc[3])), (col, (loc[1], loc[3]))]


def scene_guard_locker_open(i, W):
    # the preview draws in the OPEN frame (root path included): door at its frame angle
    return _door_segs(door_deg(i))


def scene_guard_locker_rummage(i, W):
    return _door_segs(OPEN_DEG, tuple(LK_STAND), LK_RUM_YAW)


SPECS = {
    "guard_workbench": dict(symbol="port_anim_guard_workbench", init_fn="portAnimGuardWorkbenchInit",
                            out="port_anim_guard_workbench.c", looping=True, build=build_workbench, anchor="G9_workbench",
                            comment="Workbench loop (Bunker 3 G9_workbench): rifle laid across the bench, "
                                    "left hand wipes the barrel, rifle up to the chest, bolt cycled, back down; "
                                    "stock idle legs frame for frame."),
}
SPECS.update({
    "guard_locker_open": dict(symbol="port_anim_guard_locker_open", init_fn="portAnimGuardLockerOpenInit",
                              out="port_anim_guard_locker_open.c", looping=False, build=build_locker_open,
                              anchor="W1_locker", offset=LK_OFF,
                              comment="Locker open (Bunker 3 W1_locker): left hand grips Main's recessed handle f24 "
                                      "and pulls the right-hinged door to 28 deg (f38), steps aside while it swings "
                                      "on to 95 deg, steps to the bay, yaw +20 (ends on LOCKER_RUMMAGE f0)."),
    "guard_locker_rummage": dict(symbol="port_anim_guard_locker_rummage", init_fn="portAnimGuardLockerRummageInit",
                                 out="port_anim_guard_locker_rummage.c", looping=True, build=build_locker_rummage,
                                 anchor="W1_locker", offset=(LK_OFF[0] + LK_STAND[0] / I.BG, LK_OFF[1] + LK_STAND[1] / I.BG), yaw=LK_RUM_YAW,
                                 comment="Locker rummage loop (Bunker 3 W1_locker, door open 95 deg): left hand "
                                         "searches the top shelf, the middle and low down (bends), pulls something "
                                         "out and looks at it; rifle lowered in the right hand."),
    "guard_cold_corner": dict(symbol="port_anim_guard_cold_corner", init_fn="portAnimGuardColdCornerInit",
                              out="port_anim_guard_cold_corner.c", looping=True, build=build_cold_corner,
                              anchor="W2_coldcorner",
                              comment="Cold corner loop (Bunker 3 W2_coldcorner): hunched, left hand rubs over the "
                                      "rifle hand, blows into the cupped hand, stamps both feet, shivers; stock idle "
                                      "legs and rifle frame for frame."),
})
SPECS.update({
    "guard_maptable": dict(symbol="port_anim_guard_maptable", init_fn="portAnimGuardMaptableInit",
                           out="port_anim_guard_maptable.c", looping=True, build=build_maptable,
                           anchor="B1_maptable",
                           comment="Map table loop (Bunker 3 B1_maptable): studies the map from the pad, left "
                                   "hand points at spots and sweeps between them, hand to the chin, glances up "
                                   "at the screens; stock idle legs, right arm and rifle frame for frame."),
})
SPECS.update({
    "guard_beckon": dict(symbol="port_anim_guard_beckon", init_fn="portAnimGuardBeckonInit",
                         out="port_anim_guard_beckon.c", looping=False, build=build_beckon,
                         comment="Beckon (one-shot): left hand off the fore-end, three 'come here' curls, "
                                 "back on the rifle; starts and ends on stock idle f0."),
    "guard_radio_ear": dict(symbol="port_anim_guard_radio_ear", init_fn="portAnimGuardRadioEarInit",
                            out="port_anim_guard_radio_ear.c", looping=False, build=build_radio_ear,
                            comment="Radio to the ear (one-shot): left hand to the earpiece, listens with the "
                                    "head tilted, nods, answers, hand back to the rifle; starts and ends on "
                                    "stock idle f0."),
})
SPECS.update({
    "guard_lighter_give": dict(symbol="port_anim_guard_lighter_give", init_fn="portAnimGuardLighterGiveInit",
                               out="port_anim_guard_lighter_give.c", looping=False, build=build_lighter_give,
                               comment="Lighter, giver (one-shot, pair with LIGHTER_TAKE at LT_REL): lighter out of "
                                       "the breast pocket, flame under the taker's cigarette, back; starts and ends "
                                       "on stock idle f0."),
    "guard_lighter_take": dict(symbol="port_anim_guard_lighter_take", init_fn="portAnimGuardLighterTakeInit",
                               out="port_anim_guard_lighter_take.c", looping=False, build=build_lighter_take,
                               comment="Lighter, taker (one-shot, pair with LIGHTER_GIVE; root at the giver's "
                                       "(-120, 0, 620) raw, facing him): cigarette to the lips, leans in, draws, "
                                       "straightens and exhales; starts and ends on stock idle f0."),
})
FLOOR = {n: 0.0 for n in SPECS}
_CACHE: dict = {}


def build_named(name, repo=None):
    spec = SPECS[name]
    if name not in _CACHE:
        fr = spec["build"]()
        _CACHE[name] = fr if isinstance(fr[0], dict) else B.to_frames(fr)
    idle, bones = GB._idle_and_bones(repo)
    return spec, [GB._copy(f) for f in _CACHE[name]], spec["looping"], idle, bones


def emitted_frames(name, repo=None):
    from root_motion import authored_to_deltas
    _s, authored, looping, _i, _b = build_named(name, repo)
    return authored_to_deltas(authored, looping=looping)


def emit_one(name, repo=None):
    spec, _a, _l, idle, _b = build_named(name, repo)
    info = emit_c_anim(out_c=PORT_SRC / spec["out"], script="port/tools/anim_b3idle/gen_b3idle.py",
                       comment=spec["comment"], symbol=spec["symbol"], init_fn=spec["init_fn"],
                       frames=emitted_frames(name, repo), stock=idle, root_space="engine")
    if name == "guard_locker_open":
        _append_door_table(PORT_SRC / spec["out"])
    info["name"] = name
    return info


def _append_door_table(path):
    """the locker door swing per LOCKER_OPEN frame (centidegrees, 0 closed ..
    OPEN_DEG, outward toward the chr about the hinge) for Main's door prop
    (portAnimExtLockerDoorAngle): computed from the STORED poses just
    written (decoded as the game reads them), so during the pull it is the
    angle of the left grip itself."""
    import stored as S
    _DOOR_TAB.clear()
    P = S.poses("guard_locker_open")
    vals = [int(round(100.0 * d)) for d in door_table(P)]
    rows = [", ".join(str(v) for v in vals[k:k + 12]) for k in range(0, N_OPEN, 12)]
    with open(path, "a") as f:
        f.write("\n/* W1 locker door angle (centidegrees) per frame: hinge (x -1510, z 808.5) on\n"
                f" * the chr's right, leaf {LK_DOOR_W / I.BG:.0f} BG wide, opens toward the chr (-x). Grip f{DOOR_GRIP};\n"
                f" * f{DOOR_GRIP + 1}-{DOOR_PULL} = the angle of the stored left grip (the door follows the hand,\n"
                f" * ~{PULL_DEG:.0f} deg at the release f{DOOR_PULL}); free swing to {OPEN_DEG:.0f} deg by f{DOOR_FREE}. */\n")
        f.write(f"const short port_anim_guard_locker_open_door_cdeg[{N_OPEN}] = {{\n")
        f.write(",\n".join("    " + r for r in rows) + "\n};\n")
    _DOOR_TAB.clear()


def main() -> int:
    for name in sys.argv[1:] or list(SPECS):
        info = emit_one(name)
        print(f"wrote {name}: frames={info['frames']} thud={info['thud']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
