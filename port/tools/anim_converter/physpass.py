#!/usr/bin/env python3
"""GM-13 (Facility Finale item 5.3): physics pass for the custom deaths.

The keyed / remixed deaths were authored as poses lerp'd with smoothstep eases
(v17-v25). That reads as floaty slow motion (the body sinks at a constant-ish
speed and stops dead), with stiff limbs and no reaction to the impact. This
pass keeps each anim's choreography (its key poses in order) and re-solves the
motion with physics, in POSE space (absolute root X/Y/Z + yaw, 30 fps =
the port's speed 0.5 at 60 Hz, 1 raw = 1 mm):

1. Gravity re-timing. Every descent of the centre of mass (CoM, segment-
   weighted, >= 12 cm) is re-timed so the CoM height follows
   h(t) = h0 - v0 t - 1/2 k g t^2 (g = 9.81 m/s^2 = 10.9 raw/frame^2, k = the
   share of gravity not carried by buckling legs / a wall: 0.85 knee drop,
   0.72 topple to the floor). Descents are only ever shortened, never
   slowed; per-frame root step and yaw stay inside the engine limits.
2. Secondary motion. Neck/head, spine, shoulders, elbows and wrists follow
   the authored pose through damped springs on their segment tips in world
   space (inertia: lag on the way down, whip on impact, settle). After the
   collapse begins the springs go limp (lower frequency + gravity sag).
   Elbows only bend about their hinge axis and never hyper-extend. Tips
   cannot go through the floor (contact with friction).
3. Impact. The final landing gets a small decaying rebound (two hops, scaled
   by the impact speed, <= 2.4 cm) and every frame from the landing on rests
   the lowest mesh vertex of the oliveguard body exactly on the floor
   (no floating, no sinking). Before the landing nothing may tunnel the floor
   (lift only). A settle tail of >= 18 frames is kept.

The pass is deterministic (the C blobs are reproducible from the generators).
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from anim_fk import s16, u16_to_rad, rad_to_u16  # noqa: E402

FPS = 30.0
G_RAW = 9810.0 / (FPS * FPS)       # 10.9 raw / frame^2
MIN_DROP = 200.0                   # raw: CoM descents smaller than this (crouches, flinches) keep their timing
STEP_MAX = 175.0                   # raw/frame root X/Z in pose units (= 17.5 at guard scale 0.1; engine check 18.9)
YAW_STEP_MAX = 11.0                # deg/frame (engine limit 12)
JOINT_STEP_MAX = 20.0              # deg/frame on any joint channel (600 deg/s; no limb snaps)
SETTLE_TAIL = 22
HEAD_LOCAL = np.array([0.0, 140.0, 0.0])
FEET = (14, 15)        # the shoes are planted by turning the ankles (footplant), not by moving the body

# CoM weights: (joint a, joint b, mass share) - segment mid points
_SEGS = [
    (1, 1, 0.15), (2, 3, 0.30), (3, 16, 0.08),
    (4, 6, 0.028), (5, 7, 0.028), (6, 8, 0.016), (7, 9, 0.016), (8, 8, 0.006), (9, 9, 0.006),
    (10, 12, 0.10), (11, 13, 0.10), (12, 14, 0.047), (13, 15, 0.047), (14, 14, 0.015), (15, 15, 0.015),
]
_WSUM = sum(s[2] for s in _SEGS)

# follower joints: jid -> (tip child jid or 'head', freq alive Hz, freq limp Hz, zeta, max dev deg, tip radius)
FOLLOW = [
    (2, 3, 3.5, 2.6, 0.75, 12.0, 0.0),
    (3, "head", 4.0, 2.4, 0.45, 22.0, 100.0),
    (4, 6, 3.6, 1.9, 0.32, 32.0, 55.0),
    (5, 7, 3.6, 1.9, 0.32, 32.0, 55.0),
    (6, 8, 4.0, 2.2, 0.35, 30.0, 45.0),
    (7, 9, 4.0, 2.2, 0.35, 30.0, 45.0),
    (8, "hand", 5.0, 2.8, 0.40, 28.0, 38.0),
    (9, "hand", 5.0, 2.8, 0.40, 28.0, 38.0),
]
HAND_LOCAL = {8: np.array([110.0, 0.0, 0.0]), 9: np.array([-110.0, 0.0, 0.0])}
GRAV_SAG = {2: 0.0, 3: 0.35, 4: 1.0, 5: 1.0, 6: 1.0, 7: 1.0, 8: 1.0, 9: 1.0}


# ------------------------------------------------------------------ rotation helpers (column convention)
def _rx(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]], float)


def _ry(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]], float)


def _rz(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]], float)


def euler_mat(e):
    """local rotation of model.c (T(origin) Rz Ry Rx), column convention."""
    return _rz(e[2]) @ _ry(e[1]) @ _rx(e[0])


def mat_euler(C, ref):
    """Rz Ry Rx decomposition nearest to `ref` (radians, per channel mod 2pi)."""
    sy = max(-1.0, min(1.0, -C[2, 0]))
    y1 = math.asin(sy)
    if abs(math.cos(y1)) > 1e-6:
        x1 = math.atan2(C[2, 1], C[2, 2])
        z1 = math.atan2(C[1, 0], C[0, 0])
    else:
        x1 = math.atan2(-C[1, 2], C[1, 1]); z1 = 0.0
    cands = [(x1, y1, z1), (x1 + math.pi, math.pi - y1, z1 + math.pi)]

    def near(a, r):
        return r + ((a - r + math.pi) % (2 * math.pi) - math.pi)
    best = None
    for c in cands:
        n = tuple(near(c[k], ref[k]) for k in range(3))
        d = sum((n[k] - ref[k]) ** 2 for k in range(3))
        if best is None or d < best[0]:
            best = (d, n)
    return best[1]


def axis_angle_between(a, b):
    a = a / (np.linalg.norm(a) + 1e-12); b = b / (np.linalg.norm(b) + 1e-12)
    ax = np.cross(a, b); s = np.linalg.norm(ax); c = float(np.dot(a, b))
    ang = math.atan2(s, c)
    if s < 1e-9:
        return np.array([1.0, 0.0, 0.0]), 0.0
    return ax / s, ang


def rodrigues(axis, ang):
    axis = axis / (np.linalg.norm(axis) + 1e-12)
    K = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]], float)
    return np.eye(3) + math.sin(ang) * K + (1 - math.cos(ang)) * (K @ K)


# ------------------------------------------------------------------ skeleton / FK
class Rig:
    def __init__(self, bones, per):
        self.bones = bones
        self.by = {b["jid"]: b for b in bones}
        self.parent = {b["jid"]: b["parent"] for b in bones}
        self.origin = {b["jid"]: np.array(b["origin"], float) for b in bones}
        self.per = {j: np.array(v, float) for j, v in per.items()}
        self.children = {}
        for b in bones:
            self.children.setdefault(b["parent"], []).append(b["jid"])

    def eulers(self, fr):
        return {j: [u16_to_rad(fr["joints"][j][k]) for k in range(3)] for j in range(1, 16)}

    def fk(self, fr, eul=None):
        eul = eul if eul is not None else self.eulers(fr)
        r = fr["root"]
        C = {0: _ry(u16_to_rad(r[3]))}
        P = {0: np.array([s16(r[0]), s16(r[1]), s16(r[2])], float)}
        for b in self.bones:
            j, p = b["jid"], b["parent"]
            C[j] = C[p] @ euler_mat(eul[j])
            P[j] = P[p] + C[p] @ self.origin[j]
        P[16] = P[3] + C[3] @ HEAD_LOCAL
        return C, P

    def trunk_com(self, P):
        """pelvis + torso + head (0.53 of the body mass): the part that falls; the limbs hang off it."""
        return (0.15 * P[1] + 0.30 * 0.5 * (P[2] + P[3]) + 0.08 * 0.5 * (P[3] + P[16])) / 0.53

    def com(self, P):
        acc = np.zeros(3)
        for a, b, w in _SEGS:
            acc += w * 0.5 * (P[a] + P[b])
        return acc / _WSUM

    joint_floor = None     # optional: joint origins (not ankles) count as points at this height

    def mesh_low(self, C, P, exclude=()):
        lo = 1e9
        if self.joint_floor is not None and 14 in exclude:
            lo = min(float(P[j][1]) - self.joint_floor for j in range(1, 14))
        for j, v in self.per.items():
            if j in exclude:
                continue
            y = (v @ C[j][1, :]) + P[j][1]
            lo = min(lo, float(y.min()))
        return lo


# ------------------------------------------------------------------ frame helpers
def _copy(fr):
    out = dict(fr)
    out["root"] = list(fr["root"])
    out["joints"] = [list(j) for j in fr["joints"]]
    return out


def _lerp_u16(a, b, t):
    da = ((int(b) - int(a) + 32768) & 0xFFFF) - 32768
    return int(round(int(a) + da * t)) & 0xFFFF


def _sample(frames, u):
    if u <= 0:
        return _copy(frames[0])
    n = len(frames) - 1
    if u >= n:
        return _copy(frames[n])
    i = int(math.floor(u)); t = u - i
    a, b = frames[i], frames[i + 1]
    fr = _copy(a)
    for k in range(3):
        fr["root"][k] = int(round(s16(a["root"][k]) + (s16(b["root"][k]) - s16(a["root"][k])) * t)) & 0xFFFF
    fr["root"][3] = _lerp_u16(a["root"][3], b["root"][3], t)
    for j in range(16):
        fr["joints"][j] = [_lerp_u16(a["joints"][j][k], b["joints"][j][k], t) for k in range(3)]
    if "yaw_deg" in a and "yaw_deg" in b:
        fr["yaw_deg"] = a["yaw_deg"] + (b["yaw_deg"] - a["yaw_deg"]) * t
    return fr


def _set_eulers(fr, eul, joints):
    for j in joints:
        fr["joints"][j] = [rad_to_u16(eul[j][k]) for k in range(3)]
    fr["joints"][0] = list(fr["joints"][1])


# ------------------------------------------------------------------ 1. gravity re-timing
def find_descents(com_y):
    n = len(com_y)
    c = np.array(com_y, float)
    sm = c.copy()
    for i in range(1, n - 1):
        sm[i] = 0.25 * c[i - 1] + 0.5 * c[i] + 0.25 * c[i + 1]
    v = np.diff(sm)
    segs = []
    i = 0
    while i < n - 1:
        if v[i] < -1.5:
            s = i
            while s > 0 and v[s - 1] < -0.4:
                s -= 1
            lo, lo_i, j = sm[i], i, i
            while j < n - 1:
                j += 1
                if sm[j] < lo:
                    lo, lo_i = sm[j], j
                elif sm[j] - lo > 8.0 or (j - lo_i) > 6:
                    break
            if c[s] - c[lo_i] >= MIN_DROP:
                segs.append((s, lo_i))
            i = max(lo_i, i + 1)
        else:
            i += 1
    # merge touching segments
    out = []
    for s, e in segs:
        if out and s <= out[-1][1] + 1:
            out[-1] = (out[-1][0], max(e, out[-1][1]))
        else:
            out.append((s, e))
    return out


_LAST_FAIL = [""]


def _joint_step_max(seg_frames):
    m = 0.0
    for a, b in zip(seg_frames, seg_frames[1:]):
        for j in range(1, 16):
            for k in range(3):
                m = max(m, abs(s16(int(b["joints"][j][k]) - int(a["joints"][j][k]))) * 360.0 / 65536.0)
    return m


def _steps_ok(seg_frames, joint_lim=JOINT_STEP_MAX):
    for i, (a, b) in enumerate(zip(seg_frames, seg_frames[1:])):
        dx = s16(b["root"][0]) - s16(a["root"][0]); dz = s16(b["root"][2]) - s16(a["root"][2])
        if math.hypot(dx, dz) > STEP_MAX:
            _LAST_FAIL[0] = f"step {math.hypot(dx, dz):.1f} at +{i}"
            return False
        dyaw = abs(s16(int(b["root"][3]) - int(a["root"][3]))) * 360.0 / 65536.0
        if dyaw > YAW_STEP_MAX:
            _LAST_FAIL[0] = f"yaw {dyaw:.1f} at +{i}"
            return False
        for j in range(1, 16):
            for k in range(3):
                d = abs(s16(int(b["joints"][j][k]) - int(a["joints"][j][k]))) * 360.0 / 65536.0
                if d > joint_lim:
                    _LAST_FAIL[0] = f"joint {j} {d:.1f} deg at +{i}"
                    return False
    return True


def ground_authored(frames, rig, opts, log):
    """Step 0, on the authored timing (slow, so every correction is smooth): nothing
    tunnels the floor before the landing (smoothed lift), the authored lying pose
    rests flush on the floor from the landing on, and the flush correction is blended
    in over the last descent by fall progress (CoM drop fraction, so the re-timing
    turns it into part of the gravity path)."""
    n = len(frames)
    floor = opts.get("floor", 0.0)
    lows = []
    for f in frames:
        C, P = rig.fk(f)
        lows.append(rig.mesh_low(C, P, exclude=FEET))
    stand_tol = min(lows[0], floor - 10.0) - 0.5
    com = [rig.trunk_com(rig.fk(f)[1])[1] for f in frames]
    segs = find_descents(com)
    land = segs[-1][1] if segs else None
    corr = np.zeros(n)
    if land is not None:
        c_land = floor - lows[land]
        s_last = segs[-1][0]
        D = max(1.0, com[s_last] - com[land])
        for f in range(s_last, land):
            prog = min(1.0, max(0.0, (com[s_last] - com[f]) / D))
            corr[f] = c_land * prog * prog
    need = np.zeros(n)
    end_pre = land if land is not None else n
    for f in range(end_pre):
        need[f] = max(0.0, stand_tol - (lows[f] + corr[f]))
    lift = need.copy()
    ker = np.array([1, 4, 6, 4, 1], float) / 16.0
    for _ in range(3):
        mx = np.array([lift[max(0, f - 3):f + 4].max() for f in range(n)])
        sm = np.convolve(np.pad(mx, 2, mode="edge"), ker, mode="valid")
        lift = np.maximum(need, sm)
    if land is not None:
        lift[land:] = 0.0
        k0 = max(0, land - 6)
        for f in range(k0, land):
            t = (f - k0 + 1) / (land - k0 + 1)
            lift[f] = max(need[f], lift[f] * (1.0 - t))
    out = []
    for f in range(n):
        fr = _copy(frames[f])
        dy = (floor - lows[f]) if (land is not None and f >= land) else corr[f] + lift[f]
        if dy:
            fr["root"][1] = (s16(fr["root"][1]) + int(round(dy))) & 0xFFFF
        out.append(fr)
    log.append(f"  ground (authored timing): stand tol {stand_tol:.1f}, max lift {lift.max():.1f}, "
               f"landing correction {(floor - lows[land]) if land is not None else 0.0:.1f} raw")
    return out


def retime(frames, rig, opts, log):
    com = [rig.trunk_com(rig.fk(f)[1])[1] for f in frames]
    segs = find_descents(com)
    if not segs:
        return frames, [], com
    out, cursor, new_segs = [], 0, []
    for s, e in segs:
        # the top of a descent (hit reaction, stagger, crouch: still carried by the legs)
        # keeps its authored timing; the fall proper starts once 12 % of the drop is gone
        D_all = com[s] - com[e]
        while s < e - 1 and com[s + 1] >= com[e] + (1.0 - opts.get("window", 0.12)) * D_all:
            s += 1
        out.extend(_copy(f) for f in frames[cursor:s])
        c0, c1 = com[s], com[e]
        D = c0 - c1
        v0 = max(0.0, com[s - 1] - com[s]) if s > 0 else 0.0
        lying = c1 < opts.get("lying_com", 480.0)
        k = opts.get("k_floor", 0.62) if lying else opts.get("k_knee", 0.80)
        a = k * G_RAW
        T = (-v0 + math.sqrt(v0 * v0 + 2 * a * D)) / a
        L = e - s
        N = max(4, int(math.ceil(T)))
        # monotone envelope of the authored CoM over the segment
        env = np.minimum.accumulate(np.array(com[s:e + 1], float))
        seg = None
        # a re-timed limb never turns faster than 20 deg/frame, or than the authored one
        jlim = max(JOINT_STEP_MAX, _joint_step_max(frames[s:e + 1]) + 0.5)
        if L > N:
            while N < L:
                us = []
                for i in range(N + 1):
                    t = i * T / N
                    p = min(1.0, (v0 * t + 0.5 * a * t * t) / D)
                    target = c0 - p * D
                    # first authored fractional frame whose envelope reaches target
                    idx = int(np.argmax(env <= target + 1e-6))
                    if idx == 0:
                        u = 0.0
                    else:
                        y0, y1 = env[idx - 1], env[idx]
                        u = idx - 1 + (0.0 if y0 == y1 else (y0 - target) / (y0 - y1))
                    us.append(s + u)
                us[-1] = float(e)
                cand = [_sample(frames, u) for u in us]
                if _steps_ok(cand, jlim):
                    seg = cand
                    break
                N += 1
        if seg is None:
            seg = [_copy(f) for f in frames[s:e + 1]]
            N = L
        v_imp = (v0 + a * T) if L > N or seg is not None else 0.0
        new_s = len(out)
        out.extend(seg[:-1])
        new_segs.append({"s": new_s, "e": new_s + len(seg) - 1, "auth_len": L, "new_len": len(seg) - 1,
                         "drop": D, "k": k, "v_imp": v_imp, "lying": lying})
        if L > 0 and len(seg) - 1 == L:
            log.append(f"  (kept authored timing: {_LAST_FAIL[0]})")
        log.append(f"  descent f{s}-{e}: CoM {c0:.0f}->{c1:.0f} (drop {D:.0f}), {L} -> {len(seg)-1} frames "
                   f"({'floor' if lying else 'knee'} k={k:.2f}, impact {v_imp*FPS/1000:.2f} m/s)")
        cursor = e
    out.extend(_copy(f) for f in frames[cursor:])
    return out, new_segs, com


# ------------------------------------------------------------------ 2. secondary motion
def _tip_local(rig, j, tip):
    if tip == "head":
        return HEAD_LOCAL
    if tip == "hand":
        return HAND_LOCAL[j]
    return rig.origin[tip]


def _limp_curve(n, segs, opts):
    """0 = alive (pre-hit tone) .. 1 = limp; ramps over the first descent."""
    lim = np.zeros(n)
    if not segs:
        hit = opts.get("hit_frame", 0)
        for f in range(n):
            lim[f] = min(1.0, max(0.0, (f - hit) / 30.0)) * 0.6
        return lim
    s0 = segs[0]["s"]; e_last = segs[-1]["e"]
    for f in range(n):
        if f <= s0:
            lim[f] = 0.25 * f / max(1, s0)
        elif f <= e_last:
            lim[f] = 0.25 + 0.75 * (f - s0) / max(1, e_last - s0)
        else:
            lim[f] = 1.0
    return lim


def secondary(frames, rig, segs, opts, log):
    n = len(frames)
    lim = _limp_curve(n, segs, opts)
    eul = [rig.eulers(f) for f in frames]
    dt = 1.0 / FPS
    sub = 6
    floor = opts.get("floor", 0.0)
    devs = {}
    for (j, tip, f_alive, f_limp, zeta0, maxdev, rad) in FOLLOW:
        if j in opts.get("no_follow", ()):
            continue
        tl = _tip_local(rig, j, tip)
        auth_tip, base = [], []
        for f in range(n):
            C, P = rig.fk(frames[f], eul[f])
            base.append(P[j]); auth_tip.append(P[j] + C[j] @ tl)
        base = np.array(base); auth_tip = np.array(auth_tip)
        p = auth_tip[0].copy(); vel = (auth_tip[1] - auth_tip[0]) / dt if n > 1 else np.zeros(3)
        sim = [p.copy()]
        land_f = segs[-1]["e"] if segs else n
        for f in range(1, n):
            w = 2 * math.pi * (f_alive + (f_limp - f_alive) * lim[f])
            # lying on the floor: friction damps the limbs (critically damped settle)
            zeta = zeta0 if f < land_f else max(zeta0, 1.0)
            tgt0, tgt1 = auth_tip[f - 1], auth_tip[f]
            tv = (tgt1 - tgt0) / dt
            g = np.array([0.0, -9810.0 * GRAV_SAG.get(j, 0.0) * lim[f] * 0.35, 0.0])
            for k in range(sub):
                t = (k + 1) / sub
                tgt = tgt0 + (tgt1 - tgt0) * t
                acc = w * w * (tgt - p) + 2 * zeta * w * (tv - vel) + g
                # nothing falls faster than gravity: a limp segment is not pulled down by its spring
                if acc[1] < -9810.0:
                    acc[1] = -9810.0
                vel = vel + acc * (dt / sub)
                p = p + vel * (dt / sub)
                lim_y = min(tgt[1], floor + rad)
                if rad > 0 and p[1] < lim_y:
                    p[1] = lim_y
                    if vel[1] < 0:
                        vel[1] = 0.0
                    vel[0] *= 0.6; vel[2] *= 0.6
            sim.append(p.copy())
        mx = 0.0
        prev_out = {}
        auth_j = [list(eul[f][j]) for f in range(n)]
        for f in range(n):
            C, P = rig.fk(frames[f], eul[f])
            d_a = C[j] @ tl
            d_s = sim[f] - P[j]
            if np.linalg.norm(d_s) < 1e-6:
                continue
            ax, ang = axis_angle_between(d_a, d_s)
            cap = math.radians(maxdev)
            # fade in over the first frames so frame 0 is the authored pose exactly
            ang = cap * math.tanh(ang / cap) * min(1.0, f / 4.0)     # soft limit: no kink at the cap
            if j in (6, 7):
                # elbow: hinge only, no hyper-extension
                up = C[rig.parent[j]] @ rig.origin[j]          # shoulder -> elbow (parent seg)
                fore = d_a
                hinge = np.cross(up, fore)
                hn = np.linalg.norm(hinge)
                if hn < 1e-3 * np.linalg.norm(up) * np.linalg.norm(fore):
                    continue
                hinge /= hn
                comp = float(np.dot(ax * ang, hinge))
                bend = math.atan2(hn / (np.linalg.norm(up) * np.linalg.norm(fore)),
                                  float(np.dot(up, fore)) / (np.linalg.norm(up) * np.linalg.norm(fore)))
                newb = min(math.radians(150.0), max(math.radians(4.0), bend + comp))
                comp = newb - bend
                ax, ang = hinge, comp
            if abs(ang) < 1e-5:
                continue
            Cp = C[rig.parent[j]]
            ref = prev_out[j] if prev_out.get(j) is not None else eul[f][j]
            for _h in range(6):
                Rw = rodrigues(ax, ang)
                ne = mat_euler(Cp.T @ Rw @ C[j], ref)
                # near gimbal lock (Euler Y ~ +-90 deg) a small turn swings X/Z far round:
                # no channel may move more than the turn itself (+6 deg) against the authored
                # frame, else the turn is halved (engine lerps channels: no flips)
                dch = max(abs(((ne[k] - eul[f][j][k]) + math.pi) % (2 * math.pi) - math.pi) for k in range(3))
                if dch <= abs(ang) + math.radians(6.0):
                    break
                ang *= 0.5
            else:
                prev_out[j] = list(eul[f][j])
                continue
            eul[f][j] = list(ne)
            prev_out[j] = list(ne)
            mx = max(mx, abs(math.degrees(ang)))
        # angular speed limit (continuous): no channel turns faster than the authored one
        # + 8 deg/frame, and never more than 20 deg/frame on top of the authored speed
        prev = list(eul[0][j])
        for f in range(1, n):
            cur = list(eul[f][j])
            for k in range(3):
                ad = abs(((auth_j[f][k] - auth_j[f - 1][k]) + math.pi) % (2 * math.pi) - math.pi)
                lim_k = min(max(ad + math.radians(8.0), math.radians(JOINT_STEP_MAX)), max(ad, math.radians(22.0)))
                d = ((cur[k] - prev[k]) + math.pi) % (2 * math.pi) - math.pi
                if abs(d) > lim_k:
                    cur[k] = prev[k] + math.copysign(lim_k, d)
                else:
                    cur[k] = prev[k] + d
            eul[f][j] = cur
            prev = cur
        devs[j] = mx
    out = []
    in_fall = np.zeros(n, bool)
    ramp = np.zeros(n)
    for sg in segs:
        in_fall[sg["s"] + 1:sg["e"]] = True
        for f in range(sg["s"] + 1, sg["e"]):
            # eased in over 4 frames: the lag built up before the fall is not removed in one step
            ramp[f] = min(1.0, (f - sg["s"]) / 4.0)
    for f in range(n):
        fr = _copy(frames[f])
        _set_eulers(fr, eul[f], [j for j, *_r in FOLLOW])
        if in_fall[f]:
            # internal (spring) forces cannot move the centre of mass: while airborne the
            # trunk CoM stays on its gravity path, the root takes up the difference
            Ca, Pa = rig.fk(frames[f])
            want = rig.trunk_com(Pa)[1]
            Cb, Pb = rig.fk(fr)
            have = rig.trunk_com(Pb)[1]
            dy = want - have
            # ... unless that would push a foot / knee into the floor (then it is a contact)
            # (arms are not counted: the floor stage pulls a swung arm back instead)
            ex = FEET + (4, 5, 6, 7, 8, 9)
            floor_ok = min(rig.mesh_low(Ca, Pa, exclude=ex), floor - 10.5)
            lo_new = rig.mesh_low(Cb, Pb, exclude=ex)
            dy *= ramp[f]
            if lo_new + dy < floor_ok:
                dy = floor_ok - lo_new
            fr["root"][1] = (s16(fr["root"][1]) + int(round(dy))) & 0xFFFF
        out.append(fr)
    log.append("  secondary max deviation (deg): " + ", ".join(f"j{j} {d:.1f}" for j, d in devs.items()))
    return out


# ------------------------------------------------------------------ 3. impact, floor, settle
ARM_JOINTS = (4, 5, 6, 7, 8, 9)


def _blend_arms(auth, sec, w, joints=ARM_JOINTS):
    fr = _copy(sec)
    for j in joints:
        fr["joints"][j] = [_lerp_u16(auth["joints"][j][k], sec["joints"][j][k], w) for k in range(3)]
    return fr


def floor_and_bounce(frames, rig, segs, opts, log, auth=None):
    n = len(frames)
    floor = opts.get("floor", 0.0)
    C0, P0 = rig.fk(frames[0])
    stand_tol = min(rig.mesh_low(C0, P0, exclude=FEET), floor - 10.0) - 0.5
    land = segs[-1]["e"] if segs else None
    bounce = np.zeros(n)
    for sg in segs:
        A = min(24.0, 0.11 * sg["v_imp"]) * (1.0 if sg is segs[-1] else 0.5)
        if A < 2.0:
            continue
        for t in range(1, 16):
            f = sg["e"] + t
            if f >= n:
                break
            bounce[f] = max(bounce[f], A * math.exp(-t / 4.5) * abs(math.sin(math.pi * t / 5.5)))
    out = []
    worst_pre, worst_flush = 0.0, 0.0
    # the floor height of a frame comes from its authored pose (secondary motion off):
    # a limb that the springs swing toward the floor must not lift the whole body
    lows = []
    for f in range(n):
        C, P = rig.fk(auth[f] if auth is not None else frames[f])
        lows.append(rig.mesh_low(C, P, exclude=FEET))
    # the flush correction of the landing frame is eased in over the last descent
    # (weight = fall progress^2) so the body does not pop onto the floor
    pre = np.zeros(n)
    if land is not None:
        c_land = floor - lows[land]
        s_last = segs[-1]["s"]
        for f in range(s_last, land):
            t = (f - s_last) / max(1, land - s_last)
            pre[f] = c_land * t * t
    # lift-only before the landing, smoothed (max envelope + 5-tap kernel) so a foot or
    # knee that the authored pose put into the floor does not make the body jump
    need = np.zeros(n)
    end_pre = land if land is not None else n
    for f in range(end_pre):
        need[f] = max(0.0, stand_tol - (lows[f] + pre[f]))
    lift = need.copy()
    ker = np.array([1, 4, 6, 4, 1], float) / 16.0
    for _ in range(3):
        mx = np.array([lift[max(0, f - 3):f + 4].max() for f in range(n)])
        sm = np.convolve(np.pad(mx, 2, mode="edge"), ker, mode="valid")
        lift = np.maximum(need, sm)
    if land is not None:
        lift[land:] = 0.0
        # hand the smoothed lift over to the flush pin without a step
        k0 = max(0, land - 4)
        for f in range(k0, land):
            t = (f - k0 + 1) / (land - k0 + 1)
            lift[f] = max(need[f], lift[f] * (1.0 - t))
    # pass 1: per frame the root shift, and how much of the spring deviation (arms, and
    # spine/head once lying) can stay without a limb going into the floor / below the rest
    pre_frames, w_need, jsets = [], np.ones(n), []
    for f in range(n):
        fr = _copy(frames[f])
        lying = land is not None and f >= land
        dy = 0.0 if lying else pre[f] + lift[f] + bounce[f]
        if dy:
            fr["root"][1] = (s16(fr["root"][1]) + int(round(dy))) & 0xFFFF
        js = ((2, 3) + ARM_JOINTS) if lying else ARM_JOINTS
        jsets.append(js)
        if auth is not None:
            a = _copy(auth[f]); a["root"] = list(fr["root"])
            if lying:
                lim_lo = rig.mesh_low(*rig.fk(a), exclude=FEET) - 0.5      # not lower than the authored rest
            else:
                lim_lo = min(stand_tol, lows[f] + dy) - 0.5
            if rig.mesh_low(*rig.fk(fr), exclude=FEET) < lim_lo:
                wlo, whi = 0.0, 1.0
                for _ in range(10):
                    wm = 0.5 * (wlo + whi)
                    if rig.mesh_low(*rig.fk(_blend_arms(a, fr, wm, js)), exclude=FEET) >= lim_lo:
                        wlo = wm
                    else:
                        whi = wm
                w_need[f] = wlo
        pre_frames.append(fr)
    # pass 2: the pull-back is eased over neighbouring frames (no pops), never weaker than needed
    w = np.array([w_need[max(0, f - 4):f + 5].min() for f in range(n)])
    ker = np.array([1, 4, 6, 4, 1], float) / 16.0
    w = np.minimum(w_need, np.convolve(np.pad(w, 2, mode="edge"), ker, mode="valid"))
    for f in range(n):
        fr = pre_frames[f]
        if auth is not None and w[f] < 1.0:
            a = _copy(auth[f]); a["root"] = list(fr["root"])
            fr = _blend_arms(a, fr, float(w[f]), jsets[f])
        if land is not None and f >= land:
            # lying: the lowest body vertex rests exactly on the floor (+ the rebound)
            lo_s = rig.mesh_low(*rig.fk(fr), exclude=FEET)
            fr["root"][1] = (s16(fr["root"][1]) + int(round(floor - lo_s + bounce[f]))) & 0xFFFF
        lo2 = rig.mesh_low(*rig.fk(fr), exclude=FEET)
        if land is not None and f >= land and bounce[f] == 0:
            worst_flush = max(worst_flush, abs(lo2 - floor))
        else:
            worst_pre = min(worst_pre, lo2 - floor)
        out.append(fr)
    log.append(f"  floor: landing f{land}, rebound {bounce.max():.1f} raw, flush error {worst_flush:.1f} raw, "
               f"lowest before landing {worst_pre:.1f} raw")
    return out


def plant_feet_lying(frames, rig, land, log):
    """From the landing on the shoes rest ON the floor (>= -1 raw): the smallest
    ankle turn (footplant's grid search, eased in over the 6 frames before)."""
    import footplant as FPL
    k0 = max(0, land - 6)
    saved = (FPL.FULL_TARGET, FPL.FULL_TRIGGER)
    FPL.FULL_TARGET, FPL.FULL_TRIGGER = 1.0, -1.0
    try:
        tail = FPL.plant_feet_full(frames[k0:], rig.bones, {j: v.tolist() for j, v in rig.per.items()})
    finally:
        FPL.FULL_TARGET, FPL.FULL_TRIGGER = saved
    out = frames[:k0] + tail
    worst = min(rig.mesh_low(*rig.fk(f), exclude=tuple(j for j in rig.per if j not in FEET)) for f in out[land:])
    log.append(f"  feet after landing: lowest shoe {worst:.1f} raw")
    return out


def end_still(frames, rig, nhold=8, tol=2.0):
    """number of the last `nhold` frames on which no joint moves more than `tol` raw."""
    W = [rig.fk(f)[1] for f in frames[-(nhold + 1):]]
    return sum(1 for i in range(1, len(W))
               if max(float(np.abs(W[i][j] - W[i - 1][j]).max()) for j in W[i]) <= tol)


# ------------------------------------------------------------------ driver
_RIG = None
INFO: dict = {}     # name -> descents / log of the last apply() (reports, thud constants)


def get_rig():
    global _RIG
    if _RIG is None:
        from anim_fk import load_guard_skeleton
        from footplant import load_part_vertices
        root = Path(__file__).resolve().parents[3]
        model = root / "assets/obseg/chr/oliveguard/Model.c"
        _RIG = Rig(load_guard_skeleton(model), load_part_vertices(model))
    return _RIG


# per-anim physics options (k = share of gravity in the descent; see the module doc)
OPTS = {
    "death_bond_wall_slide": {"k_knee": 0.45, "k_floor": 0.45},   # back slides down a wall: friction
    "death_headshot_knees": {"k_knee": 0.70},
    "death_hand_to_heart": {"k_knee": 0.80},
    "death_sit_down": {"k_knee": 0.75, "k_floor": 0.70},
    # kneeling start (CoM already low); its own test also keeps the joint origins >= 69 (stock convention)
    "guard_death_executed": {"k_floor": 0.80, "joint_floor": 69.5},
}


def apply(name, frames, verbose=True):
    """frames: POSE-space frames. Returns new POSE-space frames."""
    rig = get_rig()
    opts = OPTS.get(name, {})
    log = [f"physpass {name}: {len(frames)} frames in"]
    rig.joint_floor = opts.get("joint_floor")
    try:
        return _apply(name, frames, rig, opts, log, verbose)
    finally:
        rig.joint_floor = None


def _apply(name, frames, rig, opts, log, verbose):
    fr0 = ground_authored(frames, rig, opts, log)
    fr1, segs, _com = retime(fr0, rig, opts, log)
    if segs:
        tail = len(fr1) - 1 - segs[-1]["e"]
        fr1 = fr1 + [_copy(fr1[-1]) for _ in range(max(0, SETTLE_TAIL - tail))]
    for _try in range(6):
        sub_log = []
        fr2 = secondary(fr1, rig, segs, opts, sub_log)
        fr3 = floor_and_bounce(fr2, rig, segs, opts, sub_log, auth=fr1)
        if not segs or end_still(fr3, rig) >= 8:
            break
        fr1 = fr1 + [_copy(fr1[-1]) for _ in range(6)]     # let the settle finish
    log.extend(sub_log)
    if segs:
        fr3 = plant_feet_lying(fr3, rig, segs[-1]["e"], log)
    # shoes never deeper than the stock deaths' tolerance on any frame (footplant, ankles only)
    import footplant as FPL
    fr3 = FPL.plant_feet_full(fr3, rig.bones, {j: v.tolist() for j, v in rig.per.items()})
    log.append(f"  -> {len(fr3)} frames out")
    INFO[name] = {"segs": segs, "frames": len(fr3), "log": list(log)}
    if verbose:
        print("\n".join(log))
    return fr3


def metrics(frames):
    """CoM / floor metrics of POSE frames for reports and the GM-13 check."""
    rig = get_rig()
    com, low, low_body = [], [], []
    for f in frames:
        C, P = rig.fk(f)
        # trunk CoM (pelvis 0.15, torso 0.30, head 0.08): free of the limb springs
        com.append((0.15 * P[1][1] + 0.30 * 0.5 * (P[2][1] + P[3][1]) + 0.08 * 0.5 * (P[3][1] + P[16][1])) / 0.53)
        low.append(rig.mesh_low(C, P))
        low_body.append(rig.mesh_low(C, P, exclude=(14, 15)))
    com = np.array(com)
    acc = np.diff(com, 2) if len(com) > 2 else np.zeros(1)
    return {"com": com, "low": np.array(low), "low_body": np.array(low_body),
            "max_down_acc_g": float(max(0.0, -acc.min()) / G_RAW) if len(acc) else 0.0}
