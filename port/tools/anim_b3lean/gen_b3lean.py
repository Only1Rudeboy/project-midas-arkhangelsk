#!/usr/bin/env python3
"""Bunker 3 S3_smoker lean loop (v25fix): GUARD_SMOKE_LEAN 76.

The smoker leans his back against the crate (LD f4f42dc, Rudi-approved),
smokes (stock idle + the set-54 cigarette keys), takes a warm-hands break
toward the chimney, then turns left ~90 deg, picks up the thermos on the
crate top, sips, puts it back on the same spot, and leans again.

Local frame: +Z = pad facing, +X = his right, floor Y 0, raw (10 = 1 cm).
World BG -> raw: 1 BG = 18.542 raw (idlekit). Root X/Z/yaw travel during
the sip only; the lean/smoke/warm stretch is planted on the pad.
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
for d in ("anim_b3idle", "anim_b3guard", "anim_bunk", "anim_converter"):
    sys.path.insert(0, str(HERE.parent / d))
import numpy as np  # noqa: E402
from scipy.spatial.transform import Rotation, Slerp  # noqa: E402

import idlekit as I  # noqa: E402
import b3keys as B  # noqa: E402
import posekit as K  # noqa: E402
import gen_bunk as GB  # noqa: E402
from gen_death_common import PORT_SRC, emit_c_anim  # noqa: E402

BG = I.BG  # 18.542 raw / world BG
DESIGNER = "designer-b3-standalone f4f42dc"

# ---- S3_smoker / crate / thermos (world BG, then pad-local raw) ------------
SMOKER = dict(pos=(-1790.0, 340.0, 740.0), look=(0.34, -0.94))
CRATE_C = np.array([-1799.98, 362.0, 767.23])
CRATE_SIZE = (34.0, 44.0, 34.0)          # BG, along right / up / look
CRATE_TOP_Y = 44.0                        # BG above the floor
LEAN_N = np.array([0.344, 0.0, -0.939])
FRONT_Z_BG = -12.0                        # crate front, 12 BG behind the root
THERMOS_W = np.array([-1792.9, 384.0, 774.08])  # base centre, world
THERMOS_R_BG, THERMOS_H_BG = 3.2, 13.0
CHIMNEY_W = np.array([-1722.0, 457.0, 725.0])

N = 256
LEAN_BACK = -10.5                         # deg, BACK x: negative = lean onto the crate
GRAB_YAW = -90.0                          # deg, to his left
GRAB_ROOT = (0.0, -56.0)                  # raw (x, z) at the grab
# timeline
LIFT0, LIFT1, DRAG1, LOW1 = 16, 26, 40, 50
EXHALE = (48, 66)
WARM0, WARM1, WARM2, WARM3 = 80, 92, 120, 132
TURN0, GRAB0, GRAB1 = 132, 164, 176
LIFT_T0, SIP0, SIP1 = 176, 200, 216
PUT0, PUT1, TURN1, SETTLE = 216, 236, 236, 250
# puff windows (inclusive) for Main
PUFF = [(52, 66), (208, 224)]
BREAK = [(0, 16), (66, 80), (124, 132), (250, 255)]

SMOKE = json.loads((HERE.parent / "anim_b3guard" / "smoke_keys.json").read_text())
ARM = ["LF_SHOULDER", "LF_ELBOW", "LF_WRIST"]


def _anchor():
    lx, lz = SMOKER["look"]
    n = math.hypot(lx, lz)
    look = np.array([lx / n, 0.0, lz / n])
    right = np.array([look[2], 0.0, -look[0]])
    root = np.array(SMOKER["pos"], float)
    return look, right, root


def _to_local(world):
    look, right, root = _anchor()
    d = np.asarray(world, float) - root
    return np.array([d @ right, d[1], d @ look]) * BG


def _box_from_world():
    """crate AABB in pad-local raw, plus the front plane z."""
    look, right, root = _anchor()
    c = _to_local(CRATE_C)
    # oriented as lean-face normal ~ look, so x = right, z = look
    hx, hy, hz = [0.5 * s * BG for s in CRATE_SIZE]
    # use the published front plane (12 BG behind the root) and 34 BG depth
    z1 = FRONT_Z_BG * BG
    z0 = z1 - CRATE_SIZE[2] * BG
    y0, y1 = 0.0, CRATE_TOP_Y * BG
    # centre x from the designer point
    x0, x1 = c[0] - hx, c[0] + hx
    return ("crate", (x0 / BG, x1 / BG), (y0 / BG, y1 / BG), (z0 / BG, z1 / BG))


LOOK, RIGHT, ROOT_W = _anchor()
THERMOS_REST = _to_local(THERMOS_W)          # base centre, pad-local raw
THERMOS_H = THERMOS_H_BG * BG
THERMOS_R = THERMOS_R_BG * BG
THERMOS_MID = THERMOS_REST + np.array([0.0, 0.5 * THERMOS_H, 0.0])
PLANE = FRONT_Z_BG * BG
CRATE_BOX = _box_from_world()
CHIMNEY_L = _to_local(CHIMNEY_W)

# Anchor in idlekit form (boxes in world BG) for preview / tests
ANCHOR_NAME = "S3_smoker"
I.ANCHORS[ANCHOR_NAME] = dict(
    pos=tuple(SMOKER["pos"]), look=tuple(SMOKER["look"]),
    boxes=[CRATE_BOX],
)


def _apply_arm_dd(p, tag, w=1.0):
    """tag 'rest'/'mouth' from smoke_keys, weight w onto pose p (dd add)."""
    q = p.copy()
    for n in ARM:
        q.dd[n] = q.dd.get(n, np.zeros(3)) + w * np.array(SMOKE[tag][n], float)
    return q


def _slerp_arm(p, w):
    """w=0 rest, w=1 mouth, on the current torso."""
    from scipy.spatial.transform import Rotation, Slerp
    q = p.copy()
    for n in ARM:
        j = K.JID[n]
        ra = Rotation.from_matrix(K.rxyz(K.IDLE_EUL[j] + np.radians(
            p.dd.get(n, np.zeros(3)) + SMOKE["rest"][n])).T)
        rb = Rotation.from_matrix(K.rxyz(K.IDLE_EUL[j] + np.radians(
            p.dd.get(n, np.zeros(3)) + SMOKE["mouth"][n])).T)
        r = Slerp([0, 1], Rotation.concatenate([ra, rb]))([float(w)])[0]
        d = np.degrees(np.array(GB._u16_of_rot(r.as_matrix().T, list(
            K.IDLE_EUL[j] + np.radians(p.dd.get(n, np.zeros(3)) + SMOKE["rest"][n])))[1])
            - K.IDLE_EUL[j])
        q.dd[n] = d
    return q


def _lean(p, back=LEAN_BACK):
    return I.with_dd(p, {"BACK": [back, 0.0, 0.0]})


def _blade_z(p):
    W = K.fk(p)
    V = I.body(p, W)
    U = V[(V[:, 1] > 1250.0) & (V[:, 1] < 1550.0)]
    return float(U[:, 2].min()) if len(U) else 0.0


def _fit_lean(p, lo=PLANE, hi=PLANE + 1.2 * BG):
    """nudge BACK x (added) so the shoulder blades sit on the crate front
    plane: no penetration, and no further than hi in front of it."""
    z0 = _blade_z(p)
    if lo <= z0 <= hi:
        return p
    # added BACK x: positive un-leans (z increases), negative leans back
    lo_a, hi_a = -8.0, 8.0
    best = p
    for _ in range(12):
        mid = 0.5 * (lo_a + hi_a)
        t = I.with_dd(p, {"BACK": [mid, 0.0, 0.0]})
        z = _blade_z(t)
        best = t
        if z < lo:          # penetrated: un-lean
            lo_a = mid
        elif z > hi:        # too far off the crate: lean more
            hi_a = mid
        else:
            return t
    return best



def _base_idle(i):
    p = B.spose("idle", i % 163)
    p.root[[0, 2]] = 0.0
    p.yaw = 0.0
    return p


def _solve_hand(seed, target, joints=None, feet=None, yaw=None, root=None, nfev=400):
    joints = joints or list(I.LARM)
    if yaw is not None:
        seed = seed.copy()
        seed.yaw = math.radians(yaw)
    if root is not None:
        seed = seed.copy()
        seed.root = np.array(root, float)

    def cost(p):
        W = K.fk(p)
        g = I.GRIP[9] @ W[9][0] + W[9][1]
        r = [3.0 * (g - target)]
        if feet:
            for j, (pos, R) in feet.items():
                r.append(2.0 * (W[j][1] - pos))
                r.append(30.0 * (W[j][0] - R).ravel())
        return r

    lim = dict(I.LIM)
    lim["LF_ELBOW"] = ([-25, -20, -45], [25, 150, 45])
    q, _c = K.solve(seed, cost, joints=joints, base=False,
                    root=(False, False, False), limits=lim, reg=0.025,
                    reg_to=seed, nfev=nfev)
    if yaw is not None:
        q.yaw = math.radians(yaw)
    if root is not None:
        q.root = np.array(root, float)
    return q


def _grab_feet(yaw_deg, dx, dz):
    p = _base_idle(0)
    W = K.fk(p)
    R = K.ry(math.radians(yaw_deg))
    out = {}
    for j in (14, 15):
        out[j] = (W[j][1] @ R + np.array([dx, 0.0, dz]), W[j][0] @ R)
    return out


def _key_lean_rest():
    p = _lean(_base_idle(0))
    return _apply_arm_dd(p, "rest")


def _key_lean_mouth():
    p = _lean(_base_idle(0))
    p = I.with_dd(p, {"NECK": SMOKE["mouth_neck"]})
    tgt = B.mouth_world(K.fk(p)) + np.array([-10.0, -5.0, 30.0])
    return _solve_hand(_apply_arm_dd(p, "mouth"), tgt, nfev=300)


def _key_warm():
    """hands cupped, slightly left and forward, toward the chimney."""
    p = _lean(_base_idle(0))
    W = K.fk(p)
    chest = W[2][1]
    # a point 22 cm in front and 14 cm to his left, mid-chest
    mid = chest + np.array([-140.0, 40.0, 200.0])
    # left hand on the mid, right a little under/right of it
    q = p.copy()

    def cost(p):
        W = K.fk(p)
        gl = I.GRIP[9] @ W[9][0] + W[9][1]
        gr = I.GRIP[8] @ W[8][0] + W[8][1]
        return [2.0 * (gl - mid), 2.0 * (gr - (mid + np.array([70.0, -30.0, -20.0])))]

    r, _c = K.solve(q, cost, joints=I.ARMS, base=False, root=(False, False, False),
                    limits=I.LIM, reg=0.04, reg_to=q, nfev=400)
    return r


def _key_grab():
    p = _base_idle(0)
    yaw, (dx, dz) = GRAB_YAW, GRAB_ROOT
    root = np.array([dx, p.root[1] - 40.0, dz])
    seed = I.with_dd(p, {"BACK": [6.0, 0.0, 0.0]}, root=root)
    seed.yaw = math.radians(yaw)
    feet = _grab_feet(yaw, dx, dz)
    return _solve_hand(seed, THERMOS_MID, joints=I.LARM + I.LEGS + ["BACK"],
                       feet=feet, yaw=yaw, root=root, nfev=500)


def _key_sip():
    """upright-ish, still yawed, left hand at the mouth, thermos at the lips."""
    p = _base_idle(0)
    yaw, (dx, dz) = GRAB_YAW * 0.5, (GRAB_ROOT[0] * 0.4, GRAB_ROOT[1] * 0.4)
    root = np.array([dx, p.root[1] - 10.0, dz])
    seed = I.with_dd(p, {"BACK": [-6.0, 0.0, 0.0], "NECK": [4.0, 0.0, 0.0]}, root=root)
    seed.yaw = math.radians(yaw)
    feet = _grab_feet(yaw, dx, dz)
    # target = mouth; solved after a first FK
    def cost(p):
        W = K.fk(p)
        g = I.GRIP[9] @ W[9][0] + W[9][1]
        m = B.mouth_world(W) + np.array([0.0, -15.0, 20.0])
        r = [3.0 * (g - m)]
        for j, (pos, R) in feet.items():
            r.append(2.0 * (W[j][1] - pos))
        return r
    lim = dict(I.LIM)
    lim["LF_ELBOW"] = ([-25, -20, -45], [25, 150, 45])
    q, _c = K.solve(seed, cost, joints=I.LARM + I.LEGS + ["BACK"], base=False,
                    root=(False, False, False), limits=lim, reg=0.03, reg_to=seed, nfev=400)
    q.yaw = math.radians(yaw)
    q.root = root
    return q


_KEYS = {}


def keys():
    if not _KEYS:
        _KEYS["rest"] = _key_lean_rest()
        _KEYS["mouth"] = _key_lean_mouth()
        _KEYS["warm"] = _key_warm()
        _KEYS["grab"] = _key_grab()
        _KEYS["sip"] = _key_sip()
    return _KEYS


def _blend_pose(pa, pb, t):
    t = B.ss(t)
    t = float(min(max(t, 0.0), 1.0))
    return B.from_quats(
        np.stack([Slerp([0, 1], Rotation.from_quat(np.stack([B.quats(pa)[j], B.quats(pb)[j]])))([t])[0].as_quat()
                  for j in range(15)]),
        pa.root * (1 - t) + pb.root * t,
        pa if t < 0.5 else pb,
    )


def _yaw_root(i):
    """(yaw_deg, root_x, root_z) for frame i."""
    yaw = float(I.sched(i, [(TURN0, 0.0), (GRAB0, GRAB_YAW), (PUT1, GRAB_YAW),
                            (SETTLE, 0.0)]))
    # during sip the yaw eases toward half for the drink, then back for the put
    yaw_sip = float(I.sched(i, [(GRAB1, GRAB_YAW), (SIP0, GRAB_YAW * 0.5),
                                (SIP1, GRAB_YAW * 0.5), (PUT1, GRAB_YAW)]))
    if GRAB1 <= i <= PUT1:
        yaw = yaw_sip
    rx = float(I.sched(i, [(TURN0, 0.0), (GRAB0, GRAB_ROOT[0]), (PUT1, GRAB_ROOT[0]),
                           (SETTLE, 0.0)]))
    rz = float(I.sched(i, [(TURN0, 0.0), (GRAB0, GRAB_ROOT[1]), (PUT1, GRAB_ROOT[1]),
                           (SETTLE, 0.0)]))
    if GRAB1 <= i <= PUT1:
        rx = float(I.sched(i, [(GRAB1, GRAB_ROOT[0]), (SIP0, GRAB_ROOT[0] * 0.4),
                               (SIP1, GRAB_ROOT[0] * 0.4), (PUT1, GRAB_ROOT[0])]))
        rz = float(I.sched(i, [(GRAB1, GRAB_ROOT[1]), (SIP0, GRAB_ROOT[1] * 0.4),
                               (SIP1, GRAB_ROOT[1] * 0.4), (PUT1, GRAB_ROOT[1])]))
    return yaw, rx, rz


def _foot_plan():
    """idlekit plan: turn out (L then R) and turn home (R then L)."""
    dx, dz = GRAB_ROOT
    # mid yaw half-way
    mid = (dx * 0.5, dz * 0.5, GRAB_YAW * 0.5)
    return {
        15: [  # left
            (TURN0 + 4, TURN0 + 16, (mid[0], mid[1]), mid[2]),
            (TURN0 + 22, GRAB0 - 2, (dx, dz), GRAB_YAW),
            (TURN1 + 2, TURN1 + 12, (mid[0], mid[1]), mid[2]),
            (TURN1 + 14, SETTLE - 6, (0.0, 0.0), 0.0),
        ],
        14: [  # right
            (TURN0 + 12, TURN0 + 24, (mid[0], mid[1]), mid[2]),
            (TURN0 + 26, GRAB0 - 2, (dx, dz), GRAB_YAW),
            (TURN1 + 8, TURN1 + 18, (mid[0], mid[1]), mid[2]),
            (TURN1 + 18, SETTLE - 6, (0.0, 0.0), 0.0),
        ],
    }


def build_lean():
    Ks = keys()
    plan = _foot_plan()
    out, prev = [], None
    for i in range(N):
        base = _lean(_base_idle(i))
        # smoke cigarette
        w_smoke = float(I.sched(i, [(LIFT0, 0.0), (LIFT1, 1.0), (DRAG1, 1.0), (LOW1, 0.0)]))
        if i < WARM0 or i >= SETTLE:
            r = _slerp_arm(base, w_smoke)
            neck = float(I.sched(i, [(LIFT0 + 2, 0.0), (LIFT1, SMOKE["mouth_neck"][0]),
                                     (DRAG1, SMOKE["mouth_neck"][0]),
                                     (EXHALE[0], -9.0), (EXHALE[1] + 4, -9.0),
                                     (EXHALE[1] + 14, 0.0)]))
            r = I.with_dd(r, {"NECK": [neck, 0.0, 0.0]})
        elif i < TURN0:
            # warm-hands: blend from rest to warm and back
            u = float(I.sched(i, [(WARM0, 0.0), (WARM1, 1.0), (WARM2, 1.0), (WARM3, 0.0)]))
            r = _blend_pose(_apply_arm_dd(base, "rest"), Ks["warm"], u)
            r.root = base.root.copy()
            r.yaw = 0.0
            # keep the lean
            r.dd["BACK"] = base.dd.get("BACK", np.zeros(3)).copy()
        else:
            # sip: blend rest -> grab -> sip -> grab -> rest
            if i < GRAB0:
                u = float(I.sched(i, [(TURN0, 0.0), (GRAB0, 1.0)]))
                r = _blend_pose(_apply_arm_dd(base, "rest"), Ks["grab"], u)
            elif i < LIFT_T0:
                u = float(I.sched(i, [(GRAB0, 0.0), (GRAB1, 1.0)]))
                r = _blend_pose(Ks["grab"], Ks["grab"], u)
            elif i < SIP0:
                u = float(I.sched(i, [(LIFT_T0, 0.0), (SIP0, 1.0)]))
                r = _blend_pose(Ks["grab"], Ks["sip"], u)
            elif i < SIP1:
                r = Ks["sip"].copy()
            elif i < PUT1:
                u = float(I.sched(i, [(SIP1, 0.0), (PUT1, 1.0)]))
                r = _blend_pose(Ks["sip"], Ks["grab"], u)
            else:
                u = float(I.sched(i, [(TURN1, 0.0), (SETTLE, 1.0)]))
                r = _blend_pose(Ks["grab"], _apply_arm_dd(base, "rest"), u)
                r.dd["BACK"] = r.dd.get("BACK", np.zeros(3)) * (1 - u) + base.dd.get("BACK", np.zeros(3)) * u
        if i < TURN0 or i >= SETTLE:
            r = _fit_lean(r)
        yaw, rx, rz = _yaw_root(i)
        r.yaw = math.radians(yaw)
        r.root = np.array([rx, r.root[1], rz])
        # plant / step the feet (skip only if already on stock idle legs at yaw 0)
        if i >= TURN0 and i < SETTLE:
            r = I.legs_frame(r, i, plan, prev=prev, w=45.0)
            r.yaw = math.radians(yaw)
            r.root[0], r.root[2] = rx, rz
        # after the grab window, pin the left hand onto the authored path
        if GRAB0 <= i <= PUT1:
            if i <= GRAB1:
                tgt = THERMOS_MID
            elif i <= SIP0:
                u = float(I.sched(i, [(LIFT_T0, 0.0), (SIP0, 1.0)]))
                m = B.mouth_world(K.fk(r)) + np.array([0.0, -15.0, 20.0])
                tgt = THERMOS_MID * (1 - u) + m * u
            elif i <= SIP1:
                tgt = B.mouth_world(K.fk(r)) + np.array([0.0, -15.0, 20.0])
            else:
                u = float(I.sched(i, [(SIP1, 0.0), (PUT1, 1.0)]))
                m = B.mouth_world(K.fk(r)) + np.array([0.0, -15.0, 20.0])
                tgt = m * (1 - u) + THERMOS_MID * u
            if prev is not None:
                for n in I.LARM:
                    r.dd[n] = prev.dd.get(n, r.dd.get(n, np.zeros(3))).copy()
            r = _solve_hand(r, tgt, joints=I.LARM, yaw=yaw, root=r.root, nfev=220)
        # post-sip puff: tip the head back
        if PUFF[1][0] <= i <= PUFF[1][1] + 8:
            hb = float(I.sched(i, [(PUFF[1][0], 0.0), (PUFF[1][0] + 4, -8.0),
                                   (PUFF[1][1], -8.0), (PUFF[1][1] + 8, 0.0)]))
            r = I.with_dd(r, {"NECK": [hb, 0.0, 0.0]})
        out.append(r)
        prev = r
    rest = _apply_arm_dd(_lean(_base_idle(0)), "rest")
    home0 = max(0, SETTLE - 8)
    for k in range(home0, N):
        u = B.ss((k - home0) / float(max(1, N - 1 - home0)))
        out[k] = _blend_pose(out[k], rest, u)
        out[k].yaw = math.radians((math.degrees(out[k].yaw) + 180.0) % 360.0 - 180.0) * (1.0 - u)
        out[k].root = out[k].root * (1.0 - u) + rest.root * u
        out[k].dd["BACK"] = out[k].dd.get("BACK", np.zeros(3)) * (1 - u) + rest.dd["BACK"] * u
    out[N - 1] = rest.copy()
    out[N - 1].yaw = 0.0
    out[N - 1].root = rest.root.copy()

    # cap per-joint turn at 22 deg/frame after settle, seam included
    def _jrel(pa, pb, n):
        j = K.JID[n]
        ra = Rotation.from_matrix(K.rxyz(pa.eul(j)).T)
        rb = Rotation.from_matrix(K.rxyz(pb.eul(j)).T)
        return ra.inv() * rb

    names = I.LARM + I.RARM + I.LEGS + ["BACK", "NECK"]
    for _pass in range(4):
        for i in range(1, N):
            for n in names:
                ang = _jrel(out[i - 1], out[i], n).magnitude() * 180.0 / math.pi
                if ang > 22.0:
                    t0 = 22.0 / ang
                    j = K.JID[n]
                    ra = Rotation.from_matrix(K.rxyz(out[i - 1].eul(j)).T)
                    rb = Rotation.from_matrix(K.rxyz(out[i].eul(j)).T)
                    r = Slerp([0, 1], Rotation.concatenate([ra, rb]))([t0])[0]
                    _u, e = GB._u16_of_rot(r.as_matrix().T, list(out[i - 1].eul(j)))
                    d = np.degrees(np.array(e) - K.IDLE_EUL[j])
                    g = out[i - 1].dd.get(n, np.zeros(3))
                    out[i].dd[n] = g + ((d - g + 180.0) % 360.0 - 180.0)

    out.append(out[0].copy())  # wrap

    return out


def thermos_origins(poses):
    """pad-local raw origin (base centre) per authored frame (not the wrap)."""
    out = []
    n = len(poses) - 1 if len(poses) == N + 1 else len(poses)
    for i in range(n):
        if i < GRAB0 or i > PUT1:
            out.append(THERMOS_REST.copy())
            continue
        W = K.fk(poses[i])
        g = I.GRIP[9] @ W[9][0] + W[9][1]
        # upright: the hand holds the body, base is below the palm
        hand_origin = g - np.array([0.0, 0.45 * THERMOS_H, 0.0])
        if i <= GRAB1:
            u = float(I.sched(i, [(GRAB0, 0.0), (GRAB1, 1.0)]))
            out.append(THERMOS_REST * (1 - u) + hand_origin * u)
        elif i < PUT0:
            out.append(hand_origin)
        else:
            u = float(I.sched(i, [(PUT0, 0.0), (PUT1, 1.0)]))
            out.append(hand_origin * (1 - u) + THERMOS_REST * u)
    # exact rest at the ends of the sip
    out[min(PUT1, n - 1)] = THERMOS_REST.copy()
    if GRAB0 > 0:
        out[GRAB0] = THERMOS_REST.copy()
    return out


SPECS = {
    "guard_smoke_lean": dict(
        symbol="port_anim_guard_smoke_lean",
        init_fn="portAnimGuardSmokeLeanInit",
        out="port_anim_guard_smoke_lean.c",
        looping=True,
        build=build_lean,
        anchor=ANCHOR_NAME,
        comment="Looping S3_smoker lean (stock idle + set-54 cigarette, back on the "
                "crate front plane, warm-hands break, thermos sip with "
                "portAnimExtThermosAttach). Root fixed on the pad except during the sip "
                "turn. Geometry: LD f4f42dc (approved). Unwired: Main hooks the smoker.",
    ),
}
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


def _append_thermos_table(path, poses):
    org = thermos_origins(poses)
    # snap to short
    vals = [[int(round(v)) for v in p] for p in org]
    # exact rest at crate frames
    rest = [int(round(v)) for v in THERMOS_REST]
    for i, row in enumerate(vals):
        if i < GRAB0 or i > PUT1:
            vals[i] = rest
    vals[PUT1] = rest
    lines = []
    for k in range(0, len(vals), 4):
        chunk = vals[k:k + 4]
        lines.append("    " + ", ".join("{%d, %d, %d}" % tuple(r) for r in chunk))
    with open(path, "a") as f:
        f.write("\n/* GUARD_SMOKE_LEAN thermos origin (base centre) per frame, pad-local\n"
                " * raw (+Z = the S3_smoker pad facing, +X his right, floor y 0; 10 raw = 1 cm).\n"
                f" * At rest (and after the put-back f{PUT1}): the crate-top spot "
                f"({THERMOS_REST[0]:.1f}, {THERMOS_REST[1]:.1f}, {THERMOS_REST[2]:.1f}).\n"
                f" * Held f{GRAB1}-{PUT0}: follows the left-hand grip. For Main: "
                "portAnimExtThermosAttach. */\n")
        f.write(f"const short port_anim_guard_smoke_lean_thermos[{len(vals)}][3] = {{\n")
        f.write(",\n".join(lines) + "\n};\n")


def emit_one(name, repo=None):
    # drop cache so a re-run is fresh
    _CACHE.pop(name, None)
    spec, authored, _l, idle, _b = build_named(name, repo)
    # keep Pose list for the thermos table (authored includes the wrap)
    poses = spec["build"]() if name not in _KEYS else None
    # build_named already called build(); use the pose cache if we still have it
    # Re-read via converting frames back is messier; call build_lean once more from cache of keys
    poses = build_lean()  # N+1 poses, keys already cached
    info = emit_c_anim(out_c=PORT_SRC / spec["out"], script="port/tools/anim_b3lean/gen_b3lean.py",
                       comment=spec["comment"], symbol=spec["symbol"], init_fn=spec["init_fn"],
                       frames=emitted_frames(name, repo), stock=idle, root_space="engine")
    _append_thermos_table(PORT_SRC / spec["out"], poses)
    info["name"] = name
    return info


def main() -> int:
    for name in sys.argv[1:] or list(SPECS):
        info = emit_one(name)
        print(f"wrote {name}: frames={info['frames']} thud={info['thud']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
