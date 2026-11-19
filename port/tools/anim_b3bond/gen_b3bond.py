#!/usr/bin/env python3
"""Bond's Bunker 3 intro, third person (v25fix stage 4), on his Bunker 3
body (snowbond + headbrosnansnow; bondkit.py). Pads from the Level
Designer's PLAN_B3_STANDALONE.md N2.3, re-checked against the committed
geometry 9f7280a (designer-b3-standalone on ef70147: docs/bunker3_names.json,
b3_meta.json, layout.py; BG, 1 BG = 18.542 raw):
  S3_rope_foot pad (-1900, 340, 1055) [N2 had 1058]; the DRAWN rope runs
  from its foot ring (-1900, 340, 1058) to the anchor on the crown rim
  (-1900, 692, 1131) (9f7280a moved it from mid-air (700, 1066)), so it
  leans 12 deg toward the rock; rock face at x -1900: z 1074 at the floor,
  ~1137 at the rim. S3_start (-1900, 340, 1035) facing (0, 0, -1),
  S3_grate_tower centre (-1900, 369, 840), 43 x 58, bottom on the floor
  (y 340), meta normal (0, 0, -1) (into the tower; Bond is on the +Z S3K
  side), hatch bolts 1 BG proud of the grate (z 841).

  bond_b3_rope_land     56  last 80 cm hand-under-hand down the leaning rope (three
                            12-frame hand beats), lets go 50 cm up, drops
                            (9 f), lands in a knee absorb (between the stock
                            Bond stand and the stock crouch), stands, turns
                            180 deg in four pivot steps and ends in stock
                            idle_unarmed f0 on S3_start facing the tower.
  bond_b3_grate_crouch  57  stock idle_unarmed f0 -> crouch in front of the
                            tower grate, ends ON stock
                            draw_one_handed_weapon_and_stand_up f0 (the
                            stock Bond crouch of the stage intros).
  bond_b3_vent_crawl    58  loop: hands-and-knees crawl that fits the
                            43 x 58 BG (79.7 x 107.5 cm) vent.

Authoring: true model units (Bond's skeleton, floor Y 0, facing +Z); the
stored root is divided by POV 1.0438 because the engine scales a Bond
anim's root translation by his pov (chr_b.c). Joints are stock wherever
the anim touches a stock pose; the root Y of the stock stand / crouch is
lifted 25 raw so the snow boots sit on the floor (the stock data sinks
them 2.0-3.6 cm on this body).
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "anim_b3guard"))
import numpy as np  # noqa: E402
from scipy.spatial.transform import Rotation, Slerp  # noqa: E402

import bondkit as BK  # noqa: E402
import b3keys as B  # noqa: E402
import gen_bunk as GB  # noqa: E402
from gen_death_common import PORT_SRC, emit_c_anim  # noqa: E402

K = BK.K
POV = BK.POV
BG = 18.542
BOOT_LIFT = 25.0

# pads (BG)
ROPE_FOOT = np.array([-1900.0, 340.0, 1055.0])  # S3_rope_foot pad (9f7280a names.json; N2 had 1058)
# The DRAWN rope (9f7280a layout.py ROPE_FOOT / ROPE_TOP): foot ring (-1900, 340, 1058), anchor on the crown
# rim (-1900, 692, 1131); it leans 73 BG toward +Z (the rock) over its 352 BG. The hands follow this line.
ROPE_LINE_FOOT = np.array([-1900.0, 340.0, 1058.0])
ROPE_LINE_TOP = np.array([-1900.0, 692.0, 1131.0])
ROPE_SLOPE = (ROPE_LINE_TOP[2] - ROPE_LINE_FOOT[2]) / (ROPE_LINE_TOP[1] - ROPE_LINE_FOOT[1])   # dz/dy 0.2074
# rock face behind the rope at x -1900: basin outline z 1074 at the floor (KESSEL), crown rim z ~1137 at y 692
ROCK_FOOT_Z, ROCK_TOP = 1074.0, (692.0, 1137.0)
ROCK_SLOPE = (ROCK_TOP[1] - ROCK_FOOT_Z) / (ROCK_TOP[0] - 340.0)
S3_START = np.array([-1900.0, 340.0, 1035.0])
GRATE_C = np.array([-1900.0, 369.0, 840.0])
GRATE_W, GRATE_H = 43.0, 58.0
VENT_W, VENT_H = 43.0 * BG, 58.0 * BG   # 797 x 1075 raw

ROPE_Z = 220.0   # rope in front of the pelvis while hanging (raw, local +Z)
ARMS = ["RT_SHOULDER", "LF_SHOULDER", "RT_ELBOW", "LF_ELBOW", "RT_WRIST", "LF_WRIST"]
LEGS = ["RT_HIP", "LF_HIP", "RT_KNEE", "LF_KNEE", "RT_ANKLE", "LF_ANKLE"]
LIM = {"RT_SHOULDER": ([-180] * 3, [180] * 3), "LF_SHOULDER": ([-180] * 3, [180] * 3),
       "RT_ELBOW": ([-25, -140, -45], [25, 75, 45]), "LF_ELBOW": ([-25, -75, -45], [25, 140, 45]),
       "RT_WRIST": ([-70, -60, -50], [70, 60, 50]), "LF_WRIST": ([-70, -60, -50], [70, 60, 50]),
       "RT_HIP": ([-100, -130, -60], [60, 40, 60]), "LF_HIP": ([-100, -40, -60], [60, 130, 60]),
       "RT_KNEE": ([-6, -6, -12], [6, 140, 12]), "LF_KNEE": ([-6, -140, -12], [6, 6, 12]),
       "RT_ANKLE": ([-60, -40, -40], [60, 40, 40]), "LF_ANKLE": ([-60, -40, -40], [60, 40, 40]),
       "BACK": ([-35, -30, -30], [45, 30, 30]), "NECK": ([-60, -50, -35], [45, 50, 35])}
HAND_PT = {8: np.array([70.0, 35.0, 0.0]), 9: np.array([-70.0, 45.0, 0.0])}  # palm centre, wrist frame


def bpose(name, f, lift=BOOT_LIFT):
    """Stock frame as a Bond pose in true units (root * POV, + boot lift)."""
    p = K.from_frame(B.stock(name)[f])
    p.yaw = 0.0
    p.root = np.array([0.0, p.root[1] * POV + lift, 0.0])
    return p


def palm(W, j):
    return HAND_PT[j] @ W[j][0] + W[j][1]


def blend(pa, pb, t):
    from b3keys import quats, from_quats
    qa, qb = quats(pa), quats(pb)
    q = np.stack([Slerp([0, 1], Rotation.from_quat(np.stack([qa[j], qb[j]])))([t])[0].as_quat() for j in range(15)])
    out = from_quats(q, pa.root * (1 - t) + pb.root * t, pa)
    out.yaw = pa.yaw * (1 - t) + pb.yaw * t
    return out


def keyed(keys, n):
    out = B.keyed(keys, n)
    fs = [f for f, _ in keys]
    for i, p in enumerate(out):  # yaw is not in the quaternion set: smoothstep it too
        k = max(0, min(len(fs) - 2, int(np.searchsorted(fs, i, side="right")) - 1))
        f0, f1 = fs[k], fs[k + 1]
        u = B.ss((i - f0) / float(max(1, f1 - f0)))
        p.yaw = keys[k][1].yaw * (1 - u) + keys[k + 1][1].yaw * u
    return out


def pin_solve(ref, pins, joints, reg=0.03, nfev=300, seed=None, limits=LIM):
    """pins: [(jid, 'palm'|'joint', xyz, w)] and [(jid, 'rot', R, w)]."""
    def cost(p):
        W = K.fk(p)
        r = []
        for j, kind, t, w in pins:
            if kind == "palm":
                r.append(w * (palm(W, j) - t))
            elif kind == "joint":
                tt = np.asarray(t, float)
                m = ~np.isnan(tt)
                r.append(w * (W[j][1][m] - tt[m]))
            elif kind == "rot":
                r.append(w * (W[j][0] - t).ravel())
            elif kind == "rock":  # every limb vertex at least t raw in front of the rock face
                for jj in (6, 7, 8, 9, 10, 11, 12, 13, 14, 15):
                    V = K.PARTS[jj] @ W[jj][0] + W[jj][1]
                    over = V[:, 2] - (rock_z(V[:, 1]) - t)
                    r.append([w * max(0.0, float(over.max()))])
                continue
            elif kind == "low":  # lowest vertex of the part at y = t
                ys = K.PARTS[j] @ W[j][0][:, 1] + W[j][1][1]
                r.append(w * (float(np.sort(ys)[:2].mean()) - t))
        return r
    s = seed.copy() if seed is not None else ref.copy()
    p, _c = K.solve(s, cost, joints=joints, base=False, root=(False, False, False), limits=limits, reg=reg,
                    reg_to=ref, nfev=nfev)
    p.yaw = ref.yaw
    p.root = ref.root.copy()
    p.R_base = ref.R_base.copy()  # BASE is never solved here
    for n in ref.dd:  # joints not solved follow the keyed reference, never the seed
        if n not in joints:
            p.dd[n] = ref.dd[n].copy()
    return p


# ---------------------------------------------------------------------------
# ROPE_LAND
N_ROPE = 100
REL, TOUCH, LOW, UP, T0, END = 36, 45, 53, 64, 66, 94
STEPS = [(14, 66, 73, 60.0), (15, 73, 80, 120.0), (14, 80, 87, 180.0), (15, 87, 94, 180.0)]  # foot, frames, stance yaw
Y_TOP, Y_REL = 2400.0, 1640.0
PUSH = 120.0  # raw the drop drifts away from the rock
BEAT = 12


def start_z():
    """World Z (BG) of the chr at f0: the drawn rope passes ROPE_Z in front
    of the pelvis at the f0 pelvis height (Y_TOP true raw over the floor)."""
    return ROPE_LINE_FOOT[2] + ROPE_SLOPE * Y_TOP / BG - ROPE_Z / BG


def rope_z(y):
    """Local Z (raw) of the drawn rope at local height y (raw, floor 0)."""
    return (ROPE_LINE_FOOT[2] - start_z()) * BG + ROPE_SLOPE * y


def rock_z(y):
    """Local Z (raw) of the rock face behind the rope at local height y."""
    return (ROCK_FOOT_Z - start_z()) * BG + ROCK_SLOPE * y


def _end_root():
    dz = (S3_START[2] - start_z()) * BG     # world +Z = the chr's facing at f0
    return np.array([0.0, 0.0, dz])


Z_REL = None  # set by build_rope: root Z at the release (he drops straight down)


def hang_key(y):
    """Hanging on the rope, pelvis at y: hands on the rope above, knees up,
    boots clamping the rope below."""
    st = bpose("idle_unarmed", 0)
    p = st.copy()
    p.root = np.array([0.0, y, 0.0])
    p.dd["BACK"] = p.dd["BACK"] + np.array([12.0, 0.0, 0.0])
    p.dd["NECK"] = p.dd["NECK"] + np.array([-8.0, 0.0, 0.0])
    rz = lambda dy: ROPE_Z + ROPE_SLOPE * dy  # noqa: E731  rope vs the pelvis (root at z 0)
    pins = [(8, "palm", np.array([0.0, y + 600.0, rz(600.0)]), 1.0), (9, "palm", np.array([0.0, y + 500.0, rz(500.0)]), 1.0),
            (14, "joint", np.array([40.0, y - 800.0, rz(-800.0) - 70.0]), 1.0),
            (15, "joint", np.array([-40.0, y - 740.0, rz(-740.0) - 90.0]), 1.0)]
    return pin_solve(p, pins, ARMS + LEGS, reg=0.01, nfev=400)


def build_rope():
    stand = bpose("idle_unarmed", 0)
    crouch = bpose("draw_one_handed_weapon_and_stand_up", 0)
    end = stand.copy()
    er = _end_root()
    end.root = np.array([er[0], stand.root[1], er[2]])
    end.yaw = math.pi
    hang = hang_key(2000.0)
    # free fall: legs reach for the floor, hands open above
    fall = blend(hang, stand, 0.55)
    fall.dd["RT_SHOULDER"] = hang.dd["RT_SHOULDER"] * 0.5 + stand.dd["RT_SHOULDER"] * 0.5
    fall.dd["LF_SHOULDER"] = hang.dd["LF_SHOULDER"] * 0.5 + stand.dd["LF_SHOULDER"] * 0.5
    land = blend(stand, crouch, 0.55)
    land.dd["BACK"] = land.dd["BACK"] + np.array([10.0, 0.0, 0.0])
    touch = blend(fall, stand, 0.6)
    tl = blend(stand, land, 0.35)  # knees already giving at touch-down (no straight-leg slam)
    for n in LEGS:
        touch.dd[n] = tl.dd[n].copy()
    Y_TOUCH = stand.root[1] - 35.0
    touch.root = np.array([0.0, Y_TOUCH, 0.0])
    land.root = np.array([0.0, 864.0, 0.0])
    keys = [(0, hang), (REL, hang), (REL + 4, fall), (TOUCH, touch), (LOW, land),
            (UP, stand), (T0, stand), (END, end), (N_ROPE - 1, end)]
    ref = keyed(keys, N_ROPE)
    # root: descent in three ease beats, fall (gravity), absorb, rise
    for i in range(N_ROPE):
        if i <= REL:
            b = min(i // BEAT, 2)
            u = B.ss((i - b * BEAT) / float(BEAT))
            yb = Y_TOP - (Y_TOP - Y_REL) * (b + u) / 3.0
            ref[i].root = np.array([0.0, yb, rope_z(yb) - ROPE_Z])  # slides down the leaning rope
        elif i <= TOUCH:
            t = (i - REL) / float(TOUCH - REL)
            y_touch = Y_TOUCH
            ref[i].root = np.array([0.0, Y_REL - (Y_REL - y_touch) * t * t, 0.0])
        elif i <= UP:  # knee absorb: decelerating dip (impact speed), then the stand-up beat
            yl = 864.0
            if i <= LOW:
                t = (i - TOUCH) / float(LOW - TOUCH)
                ref[i].root = np.array([0.0, Y_TOUCH - (Y_TOUCH - yl) * (1 - (1 - t) ** 1.6), 0.0])
            else:
                ref[i].root = np.array([0.0, yl + (stand.root[1] - yl) * B.ss((i - LOW) / float(UP - LOW)), 0.0])
        elif T0 <= i <= END:
            f = B.ss((i - T0) / float(END - 2 - T0))
            ref[i].root = np.array([er[0] * f, stand.root[1], er[2] * f])
            ref[i].yaw = math.pi * f
    z_rel = rope_z(Y_REL) - ROPE_Z - PUSH
    for i in range(REL + 1, T0):  # pushes off the rope / rock with the boots as he lets go
        ref[i].root[2] = rope_z(Y_REL) - ROPE_Z - PUSH * B.ss((i - REL) / float(TOUCH - REL))
    for i in range(T0, N_ROPE):
        f = B.ss((i - T0) / float(END - 2 - T0))
        ref[i].root[2] = z_rel + (er[2] - z_rel) * f
    # per-frame contacts
    stand0 = stand.copy()
    W_land, W_end = K.fk(stand0), K.fk(end)
    hold = 6
    D = (Y_TOP - Y_REL) / float(REL)  # body slide per frame

    def grip(j, i):
        """palm height of hand j at frame i: holds 6 f, slides down 6 f."""
        off = 0 if j == 8 else hold
        base = Y_TOP + (560.0 if j == 8 else 500.0)
        t = i + off
        n = t // (2 * hold)
        ph = t % (2 * hold)
        drop = 2 * hold * D
        y = base - n * drop - (B.ss((ph - hold) / float(hold)) * drop if ph >= hold else 0.0)
        return y + (off * D if j == 9 else 0.0) * 0.0

    er = _end_root()

    def root_frac(f):
        return B.ss((f - T0) / float(END - 2 - T0))

    def placed_foot(j, psi_deg, frac):
        """stock-stand foot j placed with the chr at yaw psi, root at frac of the way."""
        q = stand0.copy()
        q.yaw = math.radians(psi_deg)
        q.root = np.array([er[0] * frac, stand0.root[1], z_rel + (er[2] - z_rel) * frac])
        Wq = K.fk(q)
        return Wq[j][1].copy(), Wq[j][0].copy()

    out = []
    prev = None
    for i, r in enumerate(ref):
        if REL < i < TOUCH:  # let go: from the solved last grip pose into the keyed drop (6 frames)
            w = B.ss((i - REL) / 6.0)
            q = blend(out[REL], r, w)
            q.root, q.yaw = r.root.copy(), r.yaw
            r = q
        pins, joints, seed = [], [], prev
        if i <= REL:
            y = r.root[1]
            for j in (8, 9):
                pins.append((j, "palm", np.array([0.0, grip(j, i), rope_z(grip(j, i))]), 3.0))
            pins.append((14, "joint", np.array([40.0, y - 800.0, rope_z(y - 800.0) - 70.0]), 0.8))
            pins.append((15, "joint", np.array([-40.0, y - 740.0, rope_z(y - 740.0) - 90.0]), 0.8))
            joints = ARMS + LEGS
        elif TOUCH <= i < END:
            for j in (14, 15):
                pa, Ra = placed_foot(j, 0.0, 0.0)
                pb, Rb = pa, Ra
                u = 0.0
                for (jj, s0, s1, psi) in STEPS:  # the last step of this foot that started
                    if jj != j or i < s0:
                        continue
                    prev_psi = max([q for (k, a0, a1, q) in STEPS if k == j and a1 <= s0] or [0.0])
                    pa, Ra = placed_foot(j, prev_psi, root_frac(max([a1 for (k, a0, a1, q) in STEPS if k == j and a1 <= s0] or [T0])))
                    pb, Rb = placed_foot(j, psi, root_frac(s1))
                    u = B.ss((i - s0) / float(s1 - s0))
                pos = pa * (1 - u) + pb * u
                Rr = Slerp([0, 1], Rotation.from_matrix(np.stack([Ra.T, Rb.T])))([u])[0].as_matrix().T
                lift = 38.0 * math.sin(math.pi * u)
                pins.append((j, "joint", [pos[0], np.nan, pos[2]], 1.0))
                pins.append((j, "rot", Rr, 150.0))
                ylow = float(min(K.PARTS[j] @ Rr[:, 1] + pos[1]))
                pins.append((j, "low", max(ylow, 0.0) + lift, 2.0))
            joints = LEGS
            if i == TOUCH:
                seed = None
            else:  # straight knee = IK singularity: start every landing / step solve slightly bent
                seed = prev.copy()
                seed.dd["RT_KNEE"][1] = max(seed.dd["RT_KNEE"][1], 20.0)
                seed.dd["LF_KNEE"][1] = min(seed.dd["LF_KNEE"][1], -20.0)
        if REL < i < TOUCH:  # the drop: keyed arms, the legs only kept off the rock
            joints = LEGS
        if pins or REL < i < TOUCH:
            if i <= TOUCH:  # legs / arms keep clear of the rock face behind the rope
                pins.append((None, "rock", 40.0, 4.0))
            if i <= REL:  # elbows out to the sides (one IK branch through the hand slides)
                pins.append((6, "joint", [230.0, np.nan, np.nan], 0.4))
                pins.append((7, "joint", [-230.0, np.nan, np.nan], 0.4))
            p = pin_solve(r, pins, joints, seed=seed)
            if i >= TOUCH:  # legs back onto the keyed (stock) legs before the end hold
                w = B.ss((i - (END - 5)) / 5.0)
                if w > 0:
                    p = legs_blend(p, r, w)
        else:
            p = r.copy()
        out.append(p)
        prev = p
    return out


def legs_blend(pa, pb, t):
    q = pa.copy()
    for n in LEGS:
        j = K.JID[n]
        ra = Rotation.from_matrix(K.rxyz(pa.eul(j)).T)
        rb = Rotation.from_matrix(K.rxyz(pb.eul(j)).T)
        r = Slerp([0, 1], Rotation.concatenate([ra, rb]))([t])[0]
        _u, e = GB._u16_of_rot(r.as_matrix().T, list(pa.eul(j)))
        d = np.degrees(np.array(e) - K.IDLE_EUL[j])
        q.dd[n] = pa.dd[n] + ((d - pa.dd[n] + 180.0) % 360.0 - 180.0)
    return q


# ---------------------------------------------------------------------------
# GRATE_CROUCH: the stock stand-up of draw_one_handed_weapon_and_stand_up
# (f65 -> f96, 31 frames) played backwards for the legs / root / spine, so the
# crouch has Rare's own timing and pose vocabulary, ending ON the stock crouch
# f0; arms go from the unarmed carry to the stock crouch arms.
N_CROUCH = 48
C_HOLD, C_SU0, C_SU1, C_END = 3, 96, 65, 43   # anim f3.. plays stock f96 -> f65 backwards
CROUCH_STOCK = "draw_one_handed_weapon_and_stand_up"
BODY = ["BASE", "BACK", "NECK"] + LEGS


def build_crouch():
    stand = bpose("idle_unarmed", 0)
    c0 = bpose(CROUCH_STOCK, 0)
    from anim_fk import s16
    st = B.stock(CROUCH_STOCK)
    P = np.cumsum([[s16(f["root"][0]), s16(f["root"][2])] for f in st], axis=0) * POV
    n_su = C_SU0 - C_SU1                       # 31

    def rxz(k):  # root X/Z of the reversed stand-up, k frames in (true raw)
        d = P[C_SU0 - k] - P[C_SU0]
        x, z = -d[0], d[1]        # stock X delta is mirrored vs the pose's +X (checked on the planted foot)
        # bend the stock root path so the planted (left, kneeling) foot ends where it stood in idle
        u = B.ss(k / float(n_su))
        return x + CORR[0] * u, z + CORR[1] * u
    Ws, Wc = K.fk(stand), K.fk(c0)
    lf_idle = Ws[15][1][[0, 2]]
    full = P[C_SU0 - n_su] - P[C_SU0]
    CORR = (lf_idle - Wc[15][1][[0, 2]]) - np.array([-full[0], full[1]])
    out = []
    for i in range(N_CROUCH):
        if i <= C_HOLD:
            body = stand
        elif i <= C_HOLD + n_su:
            k = i - C_HOLD                     # 1..31
            sf = bpose(CROUCH_STOCK, C_SU0 - k)
            w = B.ss(k / 6.0)                  # idle legs -> stock stand-up legs in the first beat
            body = blend(stand, sf, w)
            x, z = rxz(k)
            body.root = np.array([x, sf.root[1] * w + stand.root[1] * (1 - w), z])
        elif i < C_END:
            t = B.ss((i - C_HOLD - n_su) / float(C_END - C_HOLD - n_su))
            body = blend(bpose(CROUCH_STOCK, C_SU1), c0, t)
            x, z = rxz(n_su)
            body.root = np.array([x, body.root[1], z])
        else:
            body = c0
        # arms: unarmed carry -> stock crouch arms, following the descent (keyed, eased)
        ya, yb = stand.root[1], c0.root[1]
        u = B.ss(min(1.0, max(0.0, (ya - body.root[1]) / (ya - yb))) ** 0.8) if i < C_END else 1.0
        arms = blend(stand, c0, u)
        p = body.copy()
        for n in ARMS:
            p.dd[n] = arms.dd[n].copy()
        p.yaw = 0.0
        out.append(p)
    # feet: the kneeling (left) foot stays where it stood; the right foot plants for good after its step
    x, z = rxz(n_su)
    cend = c0.copy()
    cend.root = np.array([x, c0.root[1], z])
    rt_end = K.fk(cend)[14][1]
    prev = None
    for i in range(C_HOLD + 1, C_END):
        r = out[i]
        W = K.fk(r)   # heights and foot rotations stay the stock ones
        pins = [(15, "joint", [lf_idle[0], W[15][1][1], lf_idle[1]], 1.0), (15, "rot", W[15][0], 150.0),
                (14, "rot", W[14][0], 150.0)]
        w = B.ss((i - 16) / 4.0)
        t = W[14][1] * (1 - w) + rt_end * w
        pins.append((14, "joint", [t[0], W[14][1][1], t[2]], 1.0 if w > 0 else 0.3))
        seed = (prev or r).copy()
        lim = {n: (r.dd[n] - 30.0, r.dd[n] + 30.0) for n in LEGS}  # stay on the stock leg branch (eulers outside LIM)
        if prev is not None:
            seed = prev.copy()
            for n in LEGS:  # same euler branch as the ref
                seed.dd[n] = np.clip(seed.dd[n], lim[n][0] + 0.1, lim[n][1] - 0.1)
        q = pin_solve(r, pins, LEGS, reg=0.05, seed=seed, limits=lim)
        out[i] = q
        prev = q
    out[-1 - (N_CROUCH - 1 - C_END):] = [c0.copy() for _ in range(N_CROUCH - C_END)]
    x, z = rxz(n_su)
    for q in out[C_END:]:
        q.root = np.array([x, c0.root[1], z])
        q.yaw = 0.0
    return out


# ---------------------------------------------------------------------------
# VENT_CRAWL (loop): hands-and-knees crawl through the 43 x 58 BG vent.
# No stock crawl exists: the cadence is the stock walking one (a 2-beat
# diagonal gait, right hand with left knee, each limb swings in a short
# eased beat and is planted the rest of the cycle), the posture is keyed
# from one solved key pose with a small two-per-cycle bob and hip roll
# only -- stiff, few moving parts, no secondary motion.
N_CRAWL = 40                     # authored 41 (wrap)
STRIDE = 480.0                   # raw per cycle (true)
V_CRAWL = STRIDE / N_CRAWL
HAND = {8: (150.0, 345.0), 9: (-150.0, 345.0)}      # x, z vs root at mid-stance
KNEE = {12: (105.0, -109.0), 13: (-105.0, -109.0)}
ANKLE_Z = -595.0
SWING = {8: (0, 16), 13: (1, 15), 9: (20, 36), 12: (21, 35)}   # swing frames
CRAWL_LIM = dict(LIM, NECK=([-80, -8, -8], [45, 8, 8]), BACK=([-45, -4, -4], [45, 4, 4]))
LOOK = np.array([0.0, -0.85, 1.0]) / np.linalg.norm([0.0, -0.85, 1.0])
_CRAWL_KEY = None


def _limb_rel(j, i):
    """root-relative z offset and swing progress u (None in stance) of limb j at frame i."""
    s0, s1 = SWING[j]
    ip = (i - s0) % N_CRAWL
    n_sw = s1 - s0
    half = (N_CRAWL - n_sw) * V_CRAWL / 2.0       # stance travel / 2
    if ip < n_sw:
        u = B.ss(ip / float(n_sw))
        prog = u
    else:
        u, prog = None, 1.0
    return -half + STRIDE * prog - V_CRAWL * ip, u


def _crawl_cost(targets, look_w=300.0):
    def cost(q):
        W = K.fk(q)
        r = []
        for j, (x, z, lift) in targets["hands"].items():
            pl = palm(W, j)
            r.append(np.array([pl[0] - x, pl[2] - z]))
            ys = K.PARTS[j] @ W[j][0][:, 1] + W[j][1][1]
            r.append([2.0 * (ys.min() - lift)])
        for j, (x, z, lift) in targets["knees"].items():
            a = j + 2
            r.append((W[j][1] - np.array([x, 0.0, z]))[[0, 2]])
            ys = K.PARTS[j] @ W[j][0][:, 1] + W[j][1][1]
            r.append([3.0 * (ys.min() - 2.0 - lift)])
            ys = K.PARTS[a] @ W[a][0][:, 1] + W[a][1][1]
            r.append([3.0 * min(0.0, ys.min() - 2.0)])   # toes never through the floor
            r.append(0.3 * (W[a][1] - np.array([x * 1.1, 140.0 + lift, z + ANKLE_Z + 109.0])))
        r.append(look_w * (W[3][0][2] - LOOK))
        for j, x in ((6, 195.0), (7, -195.0)):  # elbows tucked over the hands, both sides alike
            r.append([0.3 * (W[j][1][0] - x)])
        for j, (R, w) in targets.get("rots", {}).items():
            r.append(w * (W[j][0] - R).ravel())
        return r
    return cost


def crawl_key():
    """The one solved crawl key: torso pitched 70 deg, hands under the
    shoulders, knees under the hips, shins on the floor, head up 40 deg."""
    global _CRAWL_KEY
    if _CRAWL_KEY is not None:
        return _CRAWL_KEY.copy()
    st = bpose("idle_unarmed", 0)
    p = st.copy()
    p.R_base = st.R_base @ K.rotvec_row([70.0, 0.0, 0.0])
    p.root = np.array([0.0, 480.0, 0.0])
    for n, d in (("RT_HIP", (0, -80, 0)), ("LF_HIP", (0, 80, 0)), ("RT_KNEE", (0, 90, 0)), ("LF_KNEE", (0, -90, 0)),
                 ("RT_SHOULDER", (0, -75, 0)), ("LF_SHOULDER", (0, 75, 0)), ("NECK", (-45, 0, 0)), ("BACK", (-10, 0, 0))):
        p.dd[n] = p.dd[n] + np.array(d, float)
    tg = {"hands": {j: (x, z, 0.0) for j, (x, z) in HAND.items()},
          "knees": {j: (x, z, 0.0) for j, (x, z) in KNEE.items()}}
    base = _crawl_cost(tg)

    def cost(q):
        W = K.fk(q)
        return base(q) + [[0.5 * (W[4][1][2] - W[5][1][2]), 0.5 * (W[4][1][1] - W[5][1][1])]]
    q, _c = K.solve(p, cost, joints=ARMS + LEGS + ["BACK", "NECK"], base=False, root=(False, True, False),
                    limits=CRAWL_LIM, reg=0.02, nfev=600)
    _CRAWL_KEY = q
    return q.copy()


def build_crawl():
    key = crawl_key()
    out = []
    prev = None
    for i in range(N_CRAWL + 1):
        r = key.copy()
        bob = -10.0 * math.cos(4.0 * math.pi * i / N_CRAWL)     # lowest at the two plants
        r.root = np.array([0.0, key.root[1] + bob, V_CRAWL * i])
        roll = 3.0 * math.sin(2.0 * math.pi * i / N_CRAWL)      # hips over the stance side
        r.R_base = key.R_base @ K.rotvec_row([0.0, 0.0, roll])
        tg = {"hands": {}, "knees": {}}
        for j, (x, z) in HAND.items():
            dz, u = _limb_rel(j, i)
            tg["hands"][j] = (x, r.root[2] + z + dz, 0.0 if u is None else 55.0 * math.sin(math.pi * u))
        for j, (x, z) in KNEE.items():
            dz, u = _limb_rel(j, i)
            tg["knees"][j] = (x, r.root[2] + z + dz, 0.0 if u is None else 30.0 * math.sin(math.pi * u))
        Wk = K.fk(key)
        tg["rots"] = {j: (Wk[j][0], 60.0) for j in (8, 9, 14, 15)}   # palms flat, feet as in the key
        seed = prev.copy() if prev is not None else key.copy()
        seed.root, seed.R_base = r.root.copy(), r.R_base.copy()
        lim = dict(CRAWL_LIM)
        for n in ARMS:  # stay on the key's branch (shoulders near gimbal, elbows near straight)
            win = 45.0 if n.endswith("SHOULDER") else 30.0
            lim[n] = (key.dd[n] - win, key.dd[n] + win)
        for n in ARMS + LEGS:
            seed.dd[n] = np.clip(seed.dd[n], np.array(lim[n][0]) + 0.01, np.array(lim[n][1]) - 0.01)
        q, _c = K.solve(seed, _crawl_cost(tg), joints=ARMS + LEGS + ["BACK", "NECK"], base=False,
                        root=(False, False, False), limits=lim, reg=0.03, reg_to=r, nfev=300)
        q.yaw = 0.0
        out.append(q)
        prev = q
    return out


def crouch_grate_z():
    """Root standoff of the crouch's START position from the grate plane
    (raw, true): the crouch's forward mesh extent over the whole anim + the
    hatch bolts (1 BG proud of the grate, ef70147) + 3 cm."""
    ps = build_crouch()
    return max(float(BK.silhouette(p)[:, 2].max()) for p in ps) + BG + 30.0


def _store(poses):
    """True units -> stored: root / POV; frames for the encoder."""
    q = []
    for p in poses:
        s = p.copy()
        s.root = p.root / POV
        q.append(s)
    return B.to_frames(q)


SPECS = {
    "bond_b3_rope_land": dict(symbol="port_anim_bond_b3_rope_land", init_fn="portAnimBondB3RopeLandInit",
                              out="port_anim_bond_b3_rope_land.c", looping=False, build=build_rope,
                              comment="Bond (snowbond), Bunker 3 intro: last 80 cm down the rope, drop, land, "
                                      "turn 180 deg, ends in stock idle_unarmed f0 on S3_start."),
    "bond_b3_grate_crouch": dict(symbol="port_anim_bond_b3_grate_crouch", init_fn="portAnimBondB3GrateCrouchInit",
                                 out="port_anim_bond_b3_grate_crouch.c", looping=False, build=build_crouch,
                                 comment="Bond (snowbond), Bunker 3 intro: stock idle_unarmed f0 -> crouch at the tower "
                                         "grate (stock stand-up of draw_one_handed_weapon_and_stand_up reversed), ends on "
                                         "its stock f0 crouch."),
    "bond_b3_vent_crawl": dict(symbol="port_anim_bond_b3_vent_crawl", init_fn="portAnimBondB3VentCrawlInit",
                               out="port_anim_bond_b3_vent_crawl.c", looping=True, build=build_crawl,
                               comment="Bond (snowbond), Bunker 3 intro: hands-and-knees crawl loop through the 43 x 58 BG "
                                       "tower vent, 40 frames, 48 cm per cycle (diagonal gait on the stock walking cadence)."),
}
# check_stored measures feet on the GUARD mesh (oliveguard); Bond's body differs
# most on all fours (shins / boots flat on the floor), so the crawl's floor is
# checked on Bond's own mesh in test_b3bond_stored.py instead (lowest -1.9 raw).
FLOOR = {n: (None if n == "bond_b3_vent_crawl" else 0.0) for n in SPECS}
_CACHE: dict = {}


def build_named(name, repo=None):
    spec = SPECS[name]
    if name not in _CACHE:
        _CACHE[name] = _store(spec["build"]())
        if spec["looping"]:  # wrap pose = frame 0, advanced by the cycle's root X/Z
            w = GB._copy(_CACHE[name][0])
            w["root"][0], w["root"][2] = _CACHE[name][-1]["root"][0], _CACHE[name][-1]["root"][2]
            _CACHE[name][-1] = w
    idle, bones = GB._idle_and_bones(repo)
    return spec, [GB._copy(f) for f in _CACHE[name]], spec["looping"], idle, bones


def true_poses(name):
    """The authored poses in true units (tests)."""
    _s, fr, _l, _i, _b = build_named(name)
    out = []
    for f in fr:
        p = K.from_frame(f)
        p.root = p.root * POV
        out.append(p)
    return out


def emitted_frames(name, repo=None):
    from root_motion import authored_to_deltas
    _s, authored, looping, _i, _b = build_named(name, repo)
    return authored_to_deltas(authored, looping=looping)


def emit_one(name, repo=None):
    spec, _a, _l, idle, _b = build_named(name, repo)
    info = emit_c_anim(out_c=PORT_SRC / spec["out"], script="port/tools/anim_b3bond/gen_b3bond.py",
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
