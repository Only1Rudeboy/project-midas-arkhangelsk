#!/usr/bin/env python3
"""Hit reactions (v25fix, ids 71+), 007-only (+ Bunker 3, the animext gate).
Built on the stock GoldenEye anims (ROM data, read-only), Rare-style keyed:
held extremes, smoothstep in-betweens.

  71 LIMP           walk loop after a RIGHT leg hit (left leg: play flipped)
  72 SHOULDER_HOLD  loop after a LEFT arm hit: arm cradled, one-handed fire
  73 RELOAD         rifle reload (the stock set has none for the rifle)
  74 DUCK           flinch / duck from a near miss
  75 HEAD_TURN      to a noise on his RIGHT, head first, body follows
                    (left: play flipped)

Local frame: facing +Z, +X = his right, floor Y 0."""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "anim_b3idle"))
sys.path.insert(0, str(HERE.parent / "anim_heavy"))
sys.path.insert(0, str(HERE.parent / "anim_b3aim"))
import numpy as np  # noqa: E402

import idlekit as I  # noqa: E402,F401  (paths)
import posekit as K  # noqa: E402
import b3keys as B  # noqa: E402
import gen_bunk as GB  # noqa: E402
import gen_heavy as H  # noqa: E402
from gen_death_common import PORT_SRC, emit_c_anim, load_stocks  # noqa: E402

# ================================================================ LIMP
# stock walking (37 f): right foot (joint 14) plants ~f23 and lifts ~f10,
# left plants ~f4 and lifts ~f21. The cycle is re-timed so the HURT (right)
# leg's stance half is short and the good leg's long (antalgic gait).
N_LIMP = 60                  # 2.0 s per two steps (stock walking 1.23 s)
LP_START = 23.0              # stock frame at limp f0 (right heel strike)
LP_HURT = 0.42               # share of the cycle on the hurt-stance half
LP_STRIDE = {"R": 0.62, "L": 0.85}   # leg swing amplitude vs stock (hurt leg short, stiff)
LP_KNEE_R = 0.45             # right knee flexion kept (stiff knee)
LP_ARMS = 0.35
LP_DD = {"BACK": [9.0, 0.0, 0.0], "NECK": [-6.0, 0.0, 0.0],
         "RT_ELBOW": [0.0, -8.0, 0.0], "LF_ELBOW": [0.0, 8.0, 0.0]}
LP_LURCH = 7.0               # trunk roll over the hurt leg in its stance (deg)
LP_DIP = 28.0                # extra pelvis drop over the hurt stance (raw)


def _limp_warp(t):
    """limp cycle fraction t -> stock frame (37-frame cycle, from LP_START)."""
    half = 37.0 / 2.0
    if t < LP_HURT:
        s = (t / LP_HURT) * half
    else:
        s = half + (t - LP_HURT) / (1.0 - LP_HURT) * half
    return (LP_START + s) % 37.0


def _hurt_bump(t):
    """0..1..0 over the hurt-stance half (smooth)."""
    if t >= LP_HURT:
        return 0.0
    return math.sin(math.pi * t / LP_HURT) ** 2


def limp_cycle():
    F = load_stocks("walking")["walking"]["frames_data"]
    src = [K.from_frame(f) for f in F]
    for p in src:
        p.yaw = 0.0
    m = len(src)
    Q = np.stack([H._quats(p) for p in src])
    for i in range(1, m):
        for j in range(15):
            if Q[i, j] @ Q[i - 1, j] < 0:
                Q[i, j] = -Q[i, j]
    mean = Q.mean(0)
    mean /= np.linalg.norm(mean, axis=1, keepdims=True)
    ys = np.array([p.root[1] for p in src])
    y0 = ys.mean()
    J = {n: K.JID[n] - 1 for n in K.JID if n in ("RT_HIP", "RT_KNEE", "RT_ANKLE", "LF_HIP", "LF_KNEE", "LF_ANKLE",
                                                   "RT_SHOULDER", "RT_ELBOW", "LF_SHOULDER", "LF_ELBOW")}
    scale = {J["RT_HIP"]: LP_STRIDE["R"], J["RT_ANKLE"]: LP_STRIDE["R"], J["RT_KNEE"]: LP_KNEE_R,
             J["LF_HIP"]: LP_STRIDE["L"], J["LF_KNEE"]: LP_STRIDE["L"], J["LF_ANKLE"]: LP_STRIDE["L"],
             J["RT_SHOULDER"]: LP_ARMS, J["RT_ELBOW"]: LP_ARMS, J["LF_SHOULDER"]: LP_ARMS, J["LF_ELBOW"]: LP_ARMS}
    out, guess = [], src[0]
    for i in range(N_LIMP):
        t = i / float(N_LIMP)
        s = _limp_warp(t)
        a = int(math.floor(s)) % m
        b = (a + 1) % m
        u = s - math.floor(s)
        q = np.stack([H._qslerp(Q[a, j], Q[b, j], u) for j in range(15)])
        for j in range(15):
            q[j] = H._qslerp(mean[j], q[j], scale.get(j, 1.0))
        y = (1 - u) * ys[a] + u * ys[b]
        hb = _hurt_bump(t)
        y = y0 + 1.2 * (y - y0) - H.DROP - LP_DIP * hb
        p = H._from_quats(q, [0.0, y, 0.0], guess)
        for n, d in LP_DD.items():
            p.dd[n] = p.dd.get(n, np.zeros(3)) + np.array(d)
        p.dd["BACK"] = p.dd["BACK"] + np.array([3.0 * hb, 0.0, LP_LURCH * hb])
        p.dd["NECK"] = p.dd["NECK"] + np.array([2.0 * hb, 0.0, -0.6 * LP_LURCH * hb])
        out.append(p)
        guess = p
    return out


def build_limp():
    saved = (H.N, H.inplace_cycle)
    H.N, H.inplace_cycle = N_LIMP, limp_cycle
    try:
        poses, v = H.build_heavy()
    finally:
        H.N, H.inplace_cycle = saved
    return poses, v


def _loop_frames(poses, v, n):
    frs, guess = [], None
    for p in poses:
        frs.append(K.to_frame(p, guess))
    wrap = GB._copy(frs[0])
    wrap["root"][2] = (int(round(v * n))) & 0xFFFF
    frs.append(wrap)
    frs = GB.euler_continuity(frs)
    frs[-1]["joints"] = [list(j) for j in frs[0]["joints"]]
    return frs


# ================================================================ SHOULDER_HOLD
# after a LEFT arm / shoulder hit (stock hit_left_arm): the wounded left arm
# stays cradled across the belly as at the end of stock hit_left_arm (f73,
# its left arm and trunk), the rifle (attached to the RIGHT hand in GE) is
# fired one-handed from the hip, level ahead, in short kicks; stance = the
# end of stock hit_left_arm, stock idle breathing on the trunk.
N_SH = 60
SH_BASE = ("hit_left_arm", 73)
SH_SHOTS = (6, 26, 44)               # muzzle flash frames (one round each)
SH_KICK = (10.0, 30.0)               # recoil: gun pitch up (deg), back along the barrel (raw)
SH_DECAY = 8
SH_GUN = np.array([-0.05, 0.02, 1.0])    # level along the facing, a touch inward (butt out past the chest)
SH_GRIP = np.array([260.0, 1260.0, 200.0])  # right wrist: chest high, 26 cm right, 20 cm ahead (gun at the shoulder)


def _kick(i):
    k = 0.0
    for f in SH_SHOTS:
        d = (i - f) % N_SH
        if d == 0:
            k = max(k, 0.6)
        elif d <= SH_DECAY:
            u = d / float(SH_DECAY)
            k = max(k, (1.0 - u) ** 2 if d > 1 else 1.0)
    return k


def build_shoulder_hold():
    import gen_b3aim as GA
    base = B.spose(*SH_BASE)
    W0 = K.fk(base)
    d0 = I.GUN_AX @ W0[8][0]
    dgun = SH_GUN / np.linalg.norm(SH_GUN)
    R8a = W0[8][0] @ GA._rot_to(d0, dgun).T
    idle0 = B.spose("idle", 0)
    out, prev, pins = [], None, []
    for i in range(N_SH):
        r = base.copy()
        for n in ("BACK", "NECK"):
            r.dd[n] = r.dd[n] + (B.spose("idle", i).dd[n] - idle0.dd[n]) * 0.8
        k = _kick(i)
        side = np.cross(dgun, [0.0, 1.0, 0.0])
        side /= np.linalg.norm(side)
        from scipy.spatial.transform import Rotation
        P = Rotation.from_rotvec(side * math.radians(SH_KICK[0] * k)).as_matrix()   # muzzle up
        d = P @ dgun
        R8 = R8a @ GA._rot_to(dgun, d).T
        g = SH_GRIP - d * SH_KICK[1] * k
        r.dd["BACK"] = r.dd["BACK"] + np.array([-1.5 * k, 0.0, 0.0])
        pp = [(8, g, R8, 2.0)]
        p = I.pin_frame(r, pp, ["RT_SHOULDER", "RT_ELBOW", "RT_WRIST"], w=90.0, nfev=300, prev=prev)
        out.append(p)
        prev = p
    out.append(out[0].copy())
    return out


def _idle_end(P, n, span=10):
    """blend the last `span` frames onto stock idle f0 (yaw / root kept)."""
    idle0 = B.spose("idle", 0)
    for i in range(n - span, n):
        u = B.ss((i - (n - span) + 1) / float(span))
        p = P[i]
        for nm in p.dd:
            p.dd[nm] = I._dd_slerp(p, idle0, nm, u)
        p.R_base = I.rslerp(p.R_base, idle0.R_base, u)
        p.root[1] = p.root[1] * (1 - u) + idle0.root[1] * u
    return P


# ================================================================ DUCK (flinch from a near miss)
# a round cracks past: snap down (knees, trunk forward, head ducked and
# turned away from his right), hold, come back up; timing of stock hit_neck
# (root ~10 cm down in 6-9 frames, BACK +14, held, back up by ~f45), on stock
# idle (start / end = idle f0, arms and rifle ride the trunk), feet planted.
N_FL = 50
FL_DROP = [(0, 0.0), (2, 0.0), (7, 110.0), (16, 100.0), (40, 0.0)]
FL_BACK = [(0, 0.0), (2, 0.0), (6, 18.0), (16, 15.0), (38, 0.0)]
FL_NECK = [(0, (0.0, 0.0)), (1, (0.0, 0.0)), (5, (22.0, -28.0)), (18, (18.0, -22.0)), (30, (4.0, 10.0)), (42, (0.0, 0.0))]


def build_duck():
    st = B.stock("idle")
    out, prev = [], None
    for i in range(N_FL):
        r = K.from_frame(st[i])
        r.yaw = 0.0
        r.root = np.array([0.0, r.root[1] - float(I.sched(i, FL_DROP)), 0.0])
        r.dd["BACK"] = r.dd["BACK"] + np.array([float(I.sched(i, FL_BACK)), 0.0, 0.0])
        nk = I.sched(i, [(f, np.array(v)) for f, v in FL_NECK])
        r.dd["NECK"] = r.dd["NECK"] + np.array([nk[0], nk[1], 0.0])
        q = I.legs_frame(r, i, {}, prev=prev, w=100.0)
        out.append(q)
        prev = q
    return _idle_end(out, N_FL, 8)


# ================================================================ HEAD_TURN (noise)
# a noise to his RIGHT (left: play flipped): the head snaps round first, the
# trunk follows, then the pelvis and feet (three steps) until he faces it
# (root yaw +90, ends on stock idle f0 turned 90 deg). Head-first order and
# timing from stock look_around / startled_and_looking_around (head leads
# the trunk by ~8-10 frames); stock idle arms / rifle frame for frame.
N_HT = 72
HT_TURN = 90.0
HT_HEAD = [(0, 0.0), (2, 0.0), (12, 60.0), (30, 75.0), (52, 90.0)]
HT_TRUNK = [(0, 0.0), (8, 0.0), (22, 40.0), (54, 90.0)]
HT_ROOT = [(0, 0.0), (18, 0.0), (34, 42.0), (50, 78.0), (58, 90.0)]
HT_STEPS = {14: [(20, 32, (0.0, 0.0), 45.0), (48, 58, (0.0, 0.0), 90.0)],
            15: [(33, 47, (0.0, 0.0), 90.0)]}


def build_head_turn():
    st = B.stock("idle")
    out, prev = [], None
    for i in range(N_HT):
        r = K.from_frame(st[i])
        y = float(I.sched(i, HT_ROOT))
        r.yaw = math.radians(y)
        r.root = np.array([0.0, r.root[1], 0.0])
        tr = float(I.sched(i, HT_TRUNK))
        hd = float(I.sched(i, HT_HEAD))
        # GE yaw sign: + turns his facing toward +X (his right)
        r.dd["BACK"] = r.dd["BACK"] + np.array([0.0, (tr - y) * 0.9, 0.0])     # + dd yaw = toward his right
        r.dd["NECK"] = r.dd["NECK"] + np.array([-4.0 * (hd - tr) / 60.0, hd - tr, 0.0])
        q = I.legs_frame(r, i, HT_STEPS, prev=prev, w=100.0)
        out.append(q)
        prev = q
    return _idle_end(out, N_HT, 10)


# ================================================================ RELOAD
# the stock set has no rifle reload (only pistol cocking: cock_one_handed_
# weapon_and_turn_around), so it is keyed on stock idle (start / end = idle
# f0, legs frame for frame) with the left-arm reach timing of stock
# extending_left_hand: the right hand cants the rifle (muzzle down / out),
# the left hand drops the empty magazine, pulls a fresh one from the left
# belt pouch, seats it under the receiver, slaps it home and goes back onto
# the gun. Sound cues for Main: RL_MAG_OUT (old mag leaves), RL_MAG_IN
# (seated), RL_SLAP.
N_RL = 84
RL_MAG_OUT, RL_MAG_IN, RL_SLAP = 14, 43, 49
RL_CANT = [(0, 0.0), (4, 0.0), (12, 1.0), (52, 1.0), (64, 0.0)]
RL_POUCH = np.array([-170.0, 1030.0, 160.0])       # left belt pouch (chr local raw)
RL_JOINTS = ["RT_SHOULDER", "RT_ELBOW", "RT_WRIST", "LF_SHOULDER", "LF_ELBOW"]   # left wrist stays stock (no flips)
RL_WELL_BACK = 360.0          # magazine well: this far behind the right wrist along the gun ...
RL_WELL_DOWN = 95.0           # ... and below the barrel (world down, square to the gun)
# left grip path: (frame, where): 'gun' = its idle hold on the rifle, 'well', 'below' (mag well, 12 cm under)
RL_PATH = [(0, "gun"), (6, "gun"), (13, "well"), (20, "below"), (28, "pouch"), (32, "pouch"), (38, "below"),
           (43, "well"), (46, "below2"), (49, "well"), (54, "well"), (64, "gun")]


def build_reload():
    from scipy.spatial.transform import Rotation
    st = B.stock("idle")
    W0 = K.fk(B.spose("idle", 0))
    rel_p = (I.GRIP[9] @ W0[9][0] + W0[9][1] - W0[8][1]) @ W0[8][0].T
    out, prev = [], None
    for i in range(N_RL):
        r = K.from_frame(st[i])
        r.yaw = 0.0
        Wi = K.fk(r)
        g, R8i = Wi[8][1], Wi[8][0]
        c = float(I.sched(i, RL_CANT))
        ax = I.GUN_AX @ R8i
        side = np.cross(ax, [0.0, 1.0, 0.0])
        side /= np.linalg.norm(side)
        # cant: roll 35 deg about the barrel, muzzle 12 deg down
        Rc = Rotation.from_rotvec(ax * math.radians(35.0 * c)).as_matrix() @ \
            Rotation.from_rotvec(side * math.radians(12.0 * c)).as_matrix()
        R8 = R8i @ Rc.T
        a2 = I.GUN_AX @ R8
        dn = np.array([0.0, -1.0, 0.0]) - a2 * (-a2[1])
        dn /= np.linalg.norm(dn)
        well = g - a2 * RL_WELL_BACK + dn * RL_WELL_DOWN
        spots = {"gun": g + rel_p @ R8, "well": well, "below": well + dn * 120.0, "below2": well + dn * 50.0,
                 "pouch": RL_POUCH + np.array([0.0, r.root[1] - 1083.0, 0.0])}
        lt = I.sched(i, [(f, spots[k]) for f, k in RL_PATH])
        r.dd["NECK"] = r.dd["NECK"] + np.array([14.0 * float(I.sched(i, [(4, 0.0), (12, 1.0), (50, 1.0), (62, 0.0)])),
                                                -10.0 * float(I.sched(i, [(18, 0.0), (26, 1.0), (32, 1.0), (40, 0.0)])), 0.0])
        p = I.pin_frame(r, [(8, g, R8, 2.0), (9, lt, None, 1.0, I.GRIP[9])], RL_JOINTS, w=90.0, nfev=300, prev=prev)
        out.append(p)
        prev = p
    return _idle_end(out, N_RL, 12)


SPECS = {
    "guard_limp": dict(symbol="port_anim_guard_limp", init_fn="portAnimGuardLimpInit",
                       out="port_anim_guard_limp.c", looping=True, kind="walk",
                       comment="Limp walk loop (+Z) after a RIGHT leg hit (left leg: play flipped): short stiff-kneed "
                               "stance on the hurt leg, trunk lurches over it, long stance on the good leg; stock "
                               "walking re-timed; stance feet locked; the root travels."),
    "guard_shoulder_hold": dict(symbol="port_anim_guard_shoulder_hold", init_fn="portAnimGuardShoulderHoldInit",
                                out="port_anim_guard_shoulder_hold.c", looping=True, build=build_shoulder_hold,
                                comment="Shoulder hold loop after a LEFT arm hit: wounded left arm cradled across the "
                                        "belly (stock hit_left_arm end), rifle fired one-handed from the right hip in "
                                        "three kicks (f6, f26, f44)."),
    "guard_duck": dict(symbol="port_anim_guard_duck", init_fn="portAnimGuardDuckInit",
                       out="port_anim_guard_duck.c", looping=False, build=build_duck,
                         comment="Flinch / duck from a near miss: snaps down (knees, trunk, head ducked away), holds, "
                                 "comes back up; stock hit_neck timing on stock idle; starts and ends on idle f0."),
    "guard_head_turn": dict(symbol="port_anim_guard_head_turn", init_fn="portAnimGuardHeadTurnInit",
                            out="port_anim_guard_head_turn.c", looping=False, build=build_head_turn,
                            comment="Head turn to a noise on his RIGHT (left: play flipped): head first, trunk, then "
                                    "pelvis and feet follow until he faces it (root yaw +90); ends on idle f0 turned."),
    "guard_reload": dict(symbol="port_anim_guard_reload", init_fn="portAnimGuardReloadInit",
                         out="port_anim_guard_reload.c", looping=False, build=build_reload,
                         comment="Rifle reload (no stock one): cant the rifle, drop the mag (f14), fresh one from the "
                                 "left belt pouch, seat it (f43), slap (f49), back on the gun; starts and ends on idle f0."),
}
FLOOR = {n: 0.0 for n in SPECS}
_CACHE: dict = {}


def build_named(name, repo=None):
    spec = SPECS[name]
    if name not in _CACHE:
        if name == "guard_limp":
            poses, v = build_limp()
            _CACHE[name] = (_loop_frames(poses, v, N_LIMP), v)
        else:
            fr = spec["build"]()
            _CACHE[name] = (fr if isinstance(fr[0], dict) else B.to_frames(fr), 0.0)
    idle, bones = GB._idle_and_bones(repo)
    return spec, [GB._copy(f) for f in _CACHE[name][0]], spec["looping"], idle, bones


def emitted_frames(name, repo=None):
    from root_motion import authored_to_deltas
    _s, authored, looping, _i, _b = build_named(name, repo)
    return authored_to_deltas(authored, looping=looping)


def emit_one(name, repo=None):
    spec, _a, _l, idle, _b = build_named(name, repo)
    info = emit_c_anim(out_c=PORT_SRC / spec["out"], script="port/tools/anim_b3react/gen_b3react.py",
                       comment=spec["comment"], symbol=spec["symbol"], init_fn=spec["init_fn"],
                       frames=emitted_frames(name, repo), stock=idle, root_space="engine")
    info["name"] = name
    return info


def main() -> int:
    for name in sys.argv[1:] or list(SPECS):
        info = emit_one(name)
        print(f"wrote {name}: frames={info['frames']} thud={info['thud']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
