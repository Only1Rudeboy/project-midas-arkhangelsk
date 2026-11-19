#!/usr/bin/env python3
"""HEAVY_WALK guard loop (v25fix, id 59) for the Bunker 3 heavy MG guards.

From the stock `walking` cycle (37 frames, in place): resampled to 56
frames (1.5x the cadence), stride 0.85x, then a heavier gait: trunk leaned
forward, head up, knees softer, elbows bent, small arm swing, a deeper
bob. The root travels forward at the stance foot's speed and each foot is
locked in world X/Y/Z during its stance (leg IK on hip/knee/ankle, foot
orientation kept, sole on the floor), eased in/out over 3 frames. The
stance targets are built over three unrolled cycles and the middle one
kept, so the loop seam (frame 56 = frame 0 + one cycle of travel) is exact.
Local frame: facing +Z, root yaw 0; floor Y 0.
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "anim_b3guard"))  # posekit (shared copy; anim_prone is parked)
import numpy as np  # noqa: E402

import posekit as K  # noqa: E402
import gen_bunk as GB  # noqa: E402
from gen_death_common import PORT_SRC, emit_c_anim, load_stocks  # noqa: E402

N = 56
STRIDE = 0.85
ARM_SWING = 0.5
BOB = 1.35
DROP = 30.0  # raw the pelvis sits lower (softer knees)
HEAVY_DD = {
    "BACK": [7.0, 0.0, 0.0],
    "NECK": [-6.0, 0.0, 0.0],
    "RT_ELBOW": [0.0, -12.0, 0.0],
    "LF_ELBOW": [0.0, 12.0, 0.0],
    "RT_KNEE": [0.0, 5.0, 0.0],
    "LF_KNEE": [0.0, -5.0, 0.0],
}
LEGS = {14: ("RT_HIP", "RT_KNEE", "RT_ANKLE"), 15: ("LF_HIP", "LF_KNEE", "LF_ANKLE")}
STANCE_Y = 30.0  # raw
EASE = 6
EASE_IN = 1  # the landing approach already brings the foot to rest


HEEL_RISE = 0.6  # fraction of the stance after which the heel lifts (toe pivot)


def _slerp_row(Ra, Rb, t):
    from scipy.spatial.transform import Rotation, Slerp
    S = Slerp([0.0, 1.0], Rotation.from_matrix(np.stack([Ra.T, Rb.T])))
    return S([t])[0].as_matrix().T


def _smooth(u):
    return u * u * (3.0 - 2.0 * u)


def _quats(p):
    from scipy.spatial.transform import Rotation
    return Rotation.from_matrix(np.stack([R.T for R in [p.R_base] + [K.rxyz(p.eul(j)) for j in range(2, 16)]])).as_quat()


def _from_quats(Q, root, guess):
    from scipy.spatial.transform import Rotation
    Rs = Rotation.from_quat(Q).as_matrix()
    p = guess.copy()
    p.root = np.array(root, float)
    p.R_base = Rs[0].T
    for k, j in enumerate(range(2, 16)):
        _u, e = GB._u16_of_rot(Rs[k + 1].T, list(guess.eul(j)))
        d = np.degrees(np.array(e) - K.IDLE_EUL[j])
        g = guess.dd.get(K.NAMES[j], np.zeros(3))
        p.dd[K.NAMES[j]] = g + ((d - g + 180.0) % 360.0 - 180.0)
    return p


def _qslerp(a, b, t):
    if a @ b < 0:
        b = -b
    om = math.acos(max(-1.0, min(1.0, float(a @ b))))
    if om < 1e-6:
        return a
    return (math.sin((1 - t) * om) * a + math.sin(t * om) * b) / math.sin(om)


def inplace_cycle():
    """N in-place poses (root X/Z 0): resampled, stride/arm scaled, heavy."""
    F = load_stocks("walking")["walking"]["frames_data"]
    src = [K.from_frame(f) for f in F]
    for p in src:
        p.yaw = 0.0
    m = len(src)
    Q = np.stack([_quats(p) for p in src])  # (m, 15, 4)
    for i in range(1, m):
        for j in range(15):
            if Q[i, j] @ Q[i - 1, j] < 0:
                Q[i, j] = -Q[i, j]
    mean = Q.mean(0)
    mean /= np.linalg.norm(mean, axis=1, keepdims=True)
    ys = np.array([p.root[1] for p in src])
    y0 = ys.mean()
    leg = {K.JID[n] - 1 for n in ("RT_HIP", "RT_KNEE", "RT_ANKLE", "LF_HIP", "LF_KNEE", "LF_ANKLE")}
    arm = {K.JID[n] - 1 for n in ("RT_SHOULDER", "RT_ELBOW", "LF_SHOULDER", "LF_ELBOW")}
    out = []
    guess = src[0]
    for i in range(N):
        s = i * m / float(N)
        a = int(math.floor(s)) % m
        b = (a + 1) % m
        t = s - math.floor(s)
        q = np.stack([_qslerp(Q[a, j], Q[b, j], t) for j in range(15)])
        for j in range(15):
            k = STRIDE if j in leg else ARM_SWING if j in arm else 1.0
            q[j] = _qslerp(mean[j], q[j], k)
        y = (1 - t) * ys[a] + t * ys[b]
        y = y0 + BOB * (y - y0) - DROP
        p = _from_quats(q, [0.0, y, 0.0], guess)
        for n, d in HEAVY_DD.items():
            p.dd[n] = p.dd.get(n, np.zeros(3)) + np.array(d)
        out.append(p)
        guess = p
    return out


def _stance(cyc, j):
    """Foot j is in stance where its sole is within STANCE_Y of the lower
    foot (the in-place cycle sits a little low before the IK)."""
    out = []
    for p in cyc:
        V = K.verts(p)
        lo = {k: float(V[k][:, 1].min()) for k in LEGS}
        out.append(lo[j] <= min(lo.values()) + STANCE_Y)
    return _clean(out)


def _runs(b):
    n = len(b)
    start = next((i for i in range(n) if b[i] != b[i - 1]), None)
    if start is None:
        return []
    runs, i = [], start
    while True:
        j = i
        while b[(j + 1) % n] == b[i] and (j + 1) % n != start:
            j += 1
        runs.append((i, (j - i) % n + 1, b[i]))
        i = (j + 1) % n
        if i == start:
            return runs


def _clean(b, k=3):
    """Cyclic: drop stance/swing runs shorter than k frames."""
    b = list(b)
    for val in (False, True):
        for i, ln, v in _runs(b):
            if v == val and ln < k:
                for d in range(ln):
                    b[(i + d) % len(b)] = not val
    return b


def walk_speed(cyc):
    """Mean backward speed of the stance foot (raw/frame) in place."""
    v = []
    for j in LEGS:
        st = _stance(cyc, j)
        for i in range(N):
            if st[i] and st[(i + 1) % N]:
                v.append(K.fk(cyc[i])[j][1][2] - K.fk(cyc[(i + 1) % N])[j][1][2])
    return float(np.median(v))


NFEV = 150
LAND = 6
LAND_CLEAR = 5.0  # raw of sole clearance per frame before the plant
STANCE_V = 12.0  # raw/frame: the natural foot is planted below this world speed


def _stance_world(cyc, j, v):
    """Foot j is planted where its natural world ankle (in-place cycle plus
    the root travel) moves slower than STANCE_V in X/Z."""
    z = [K.fk(p)[j][1] + np.array([0.0, 0.0, v * i]) for i, p in enumerate(cyc)]
    out = []
    for i in range(N):
        a = z[(i - 1) % N] - (np.array([0.0, 0.0, v * N]) if i == 0 else 0.0)
        b = z[(i + 1) % N] + (np.array([0.0, 0.0, v * N]) if i == N - 1 else 0.0)
        out.append(float(np.hypot(*((b - a) / 2.0)[[0, 2]])) < STANCE_V)
    return _clean(out)


SMOOTH_ROUNDS = 1
SMOOTH_SIGMA = 1.0
CONT = 0.02  # seed choice: cost of the joint change from the previous frame (per deg^2)


def _seeded(p, prev, joints):
    s = p.copy()
    for n in joints:
        s.dd[n] = prev.dd[n].copy()
    return s


def build_heavy():
    cyc = inplace_cycle()
    v = walk_speed(cyc)
    W0 = [K.fk(p) for p in cyc]
    nat = {j: [W0[i][j][1].copy() for i in range(N)] for j in LEGS}
    rot = {j: [W0[i][j][0].copy() for i in range(N)] for j in LEGS}
    st = {j: _stance_world(cyc, j, v) for j in LEGS}
    T = 3 * N
    tgt = {}
    lock = {j: [None] * T for j in LEGS}
    arot = {j: [None] * T for j in LEGS}
    for j in LEGS:
        # unrolled natural world ankle positions (root travels v/frame)
        natw = [nat[j][i % N] + np.array([0.0, 0.0, v * i]) for i in range(T)]
        s = [st[j][i % N] for i in range(T)]
        corr = [np.zeros(3) for _ in range(T)]
        # stance segments: ankle fixed at its mid-stance position
        segs = []
        i = 0
        while i < T:
            if s[i]:
                a = i
                while i < T and s[i]:
                    i += 1
                segs.append((a, i - 1))
            else:
                i += 1
        for a, b in segs:
            mid = (a + b) // 2
            # flattest stance frame: the foot's forward axis closest to level
            # (searched in the early stance; the heel rises from HEEL_RISE on)
            ke = a + max(1, int(round(HEEL_RISE * (b - a))))
            kf = min(range(a, ke), key=lambda k: abs(rot[j][k % N][2][1]))
            Rf = rot[j][kf % N]
            yf = -float((K.PARTS[j] @ Rf)[:, 1].min())
            P = K.PARTS[j]
            toe_l = min((u for u in P if u[2] > 150.0), key=lambda u: float((u @ Rf)[1]))
            lp = np.array([natw[mid][0], yf, natw[mid][2]])
            toe_w = toe_l @ Rf + lp
            Rend = rot[j][(b + 1) % N]
            pivot = {}
            for k in range(a, min(T, b + 1 + EASE)):
                u = 0.0 if k <= ke else min(1.0, (k - ke) / float(max(1, b + 1 - ke)))
                Rk = _slerp_row(Rf, Rend, _smooth(u))
                lock[j][k] = (lp, Rk, toe_l, toe_w, u)
                if ke < k <= b:
                    pivot[k] = toe_w - toe_l @ Rk  # ankle when rolling on the planted toe
            fix = natw[mid].copy()
            for k in range(a, b + 1):
                c = fix - natw[k]
                c[1] = 0.0  # keep the natural heel-toe height
                if k in pivot:
                    c = pivot[k] - np.array([0.0, DROP, 0.0]) - natw[k]
                corr[k] = c
        # swing: blend the correction from the end of one stance to the next
        for (a0, b0), (a1, b1) in zip(segs, segs[1:]):
            for k in range(b0 + 1, a1):
                u = (k - b0) / float(a1 - b0)
                u = u * u * (3 - 2 * u)
                corr[k] = corr[b0] * (1 - u) + corr[a1] * u
        tgt[j] = [natw[k] + corr[k] for k in range(T)]
        # landing: over the last LAND swing frames the ankle eases onto its
        # stance spot in X/Z with zero speed at the plant (no skid on contact)
        for a1, _b1 in segs:
            if a1 - LAND < 0:
                continue
            dest = tgt[j][a1]
            for k in range(a1 - LAND, a1):
                t = _smooth((k - (a1 - LAND)) / float(LAND))
                q = tgt[j][k].copy()
                q[[0, 2]] = q[[0, 2]] * (1.0 - t) + dest[[0, 2]] * t
                tgt[j][k] = q
                arot[j][k] = (lock[j][a1][1], t)
    frames = [None] * N
    costs = {}
    prev = None
    # two passes: the second seeds every frame from its solved predecessor
    # (the wrap included), which keeps the IK on one branch
    for i in list(range(N)) * 2:
        k = N + i
        p = cyc[i].copy()
        p.root = np.array([0.0, p.root[1], v * i])
        targets = {j: tgt[j][k] - np.array([0.0, 0.0, v * N]) for j in LEGS}
        ramps = {}
        k_ins = {}
        k_after = {}
        k_until = {}
        for j in LEGS:
            ka = 0
            while ka < N and not st[j][(i - ka) % N]:
                ka += 1
            k_after[j] = ka
            ku = 0
            while ku < N and not st[j][(i + ku) % N]:
                ku += 1
            k_until[j] = ku
            k_in = 0
            while k_in < N and st[j][(i - k_in) % N]:
                k_in += 1
            k_out = 0
            while k_out < N and st[j][(i + k_out) % N]:
                k_out += 1
            k_ins[j] = k_in
            ramps[j] = 0.0 if not st[j][i] else _smooth(min(1.0, k_in / float(EASE_IN + 1)))

        locks = {}
        arots = {j: arot[j][k] for j in LEGS}
        for j in LEGS:
            L = lock[j][k]
            dz = np.array([0.0, 0.0, v * N])
            locks[j] = None if L is None else (L[0] - dz, L[1], L[2], L[3] - dz, L[4])

        def cost(q, targets=targets, i=i, ramps=ramps, locks=locks, k_ins=k_ins, k_after=k_after, k_until=k_until, arots=arots):
            W = K.fk(q)
            V = K.verts(q, W)
            r = []
            for j in LEGS:
                lo = float(V[j][:, 1].min())
                ramp = ramps[j]
                tp = targets[j] + np.array([0.0, DROP, 0.0])
                tr = rot[j][i]
                pw = 2.0
                if arots[j] is not None:
                    tr = tr * (1.0 - arots[j][1]) + arots[j][0] * arots[j][1]
                if locks[j] is not None:
                    lp, lr, toe_l, toe_w, u = locks[j]
                    # heel rise: past the flattest frame the foot rolls back to its
                    # natural (heel-up) orientation, pivoting on the planted toe
                    g = ramps[j] * (1.0 - _smooth(u))
                    tp = tp * (1.0 - g) + lp * g
                    gr = ramps[j] if k_ins[j] > 0 else 0.0
                    tr = tr * (1.0 - gr) + lr * gr
                    pw = 6.0 * g + 2.0 * (1.0 - ramps[j]) + (0.3 if u > 0 else 0.0)
                    if k_ins[j] > 0 or 0 < k_after[j] <= EASE:
                        tw = 8.0 if k_ins[j] > 0 else 8.0 * _smooth(1.0 - k_after[j] / float(EASE + 1))
                        tw *= max(ramps[j], 0.0) if k_ins[j] > 0 else 1.0
                        r.append(tw * (toe_l @ W[j][0] + W[j][1] - toe_w))
                r.append(pw * (W[j][1] - tp))
                if locks[j] is not None and k_ins[j] > 0:
                    r.append(6.0 * ramps[j] * lo)  # planted: sole on the floor
                r.append(60.0 * (W[j][0] - tr).ravel())
                r.append(10.0 * min(0.0, lo))
                if 0 < k_until[j] <= LAND:
                    # swing foot comes down onto the floor only as it plants
                    r.append(10.0 * min(0.0, lo - LAND_CLEAR * k_until[j]))
            return r
        joints = [n for j in LEGS for n in LEGS[j]]
        best = None
        seeds = [p] if prev is None else [p, _seeded(p, prev, joints)]
        for s0 in seeds:
            q, c = K.solve(s0, cost, joints=joints, base=False, root=(False, False, False), reg=0.2,
                           reg_to=p, nfev=NFEV)
            if prev is not None:
                c = c + CONT * sum(float(np.sum((q.dd[n] - prev.dd[n]) ** 2)) for n in joints)
            if best is None or c < best[1]:
                best = (q, c)
        frames[i] = prev = best[0]
        costs[i] = (p, cost)
    # one smoothing round: cyclic Gaussian on the leg rotations, then the IK
    # again from (and regularised to) the smoothed frames
    for _r in range(SMOOTH_ROUNDS):
        sm = _smooth_legs(frames, SMOOTH_SIGMA)
        for i in range(N):
            p, cost = costs[i]
            q, _c = K.solve(sm[i], cost, joints=joints, base=False, root=(False, False, False),
                            reg=0.6, reg_to=sm[i], nfev=NFEV)
            frames[i] = q
    return frames, v


def _rot_quat(R):
    from scipy.spatial.transform import Rotation
    return Rotation.from_matrix(R.T).as_quat()


def _dd_of(q, jid, g):
    from scipy.spatial.transform import Rotation
    R = Rotation.from_quat(q).as_matrix().T
    _u, e = GB._u16_of_rot(R, list(K.IDLE_EUL[jid] + np.radians(g)))
    d = np.degrees(np.array(e) - K.IDLE_EUL[jid])
    return g + ((d - g + 180.0) % 360.0 - 180.0)


def _smooth_legs(frames, sigma):
    from scipy.ndimage import gaussian_filter1d
    names = [n for j in LEGS for n in LEGS[j]]
    out = [f.copy() for f in frames]
    for n in names:
        jid = K.JID[n]
        Q = np.stack([_rot_quat(K.rxyz(f.eul(jid))) for f in frames])
        for i in range(1, len(Q)):
            if Q[i] @ Q[i - 1] < 0:
                Q[i] = -Q[i]
        Qs = gaussian_filter1d(Q, sigma, axis=0, mode="wrap")
        Qs /= np.linalg.norm(Qs, axis=1, keepdims=True)
        for i, f in enumerate(out):
            f.dd[n] = _dd_of(Qs[i], jid, frames[i].dd.get(n, np.zeros(3)))
    return out
    return frames, v


SPECS = {
    "guard_heavy_walk": dict(symbol="port_anim_guard_heavy_walk", init_fn="portAnimGuardHeavyWalkInit",
                             out="port_anim_guard_heavy_walk.c", looping=True,
                             comment="Looping heavy walk (+Z): slower than the stock walk, trunk forward, "
                                     "softer knees, small arm swing; stance feet locked; the root travels."),
}
FLOOR = {n: 0.0 for n in SPECS}
_CACHE: dict = {}


def build_named(name, repo=None):
    spec = SPECS[name]
    if name not in _CACHE:
        poses, v = build_heavy()
        frs = []
        guess = None
        for p in poses:
            fr = K.to_frame(p, guess)
            frs.append(fr)
        wrap = GB._copy(frs[0])
        wrap["root"][2] = (int(round(v * N))) & 0xFFFF
        frs.append(wrap)
        frs = GB.euler_continuity(frs)
        frs[-1]["joints"] = [list(j) for j in frs[0]["joints"]]
        _CACHE[name] = (frs, v)
    idle, bones = GB._idle_and_bones(repo)
    return spec, [GB._copy(f) for f in _CACHE[name][0]], True, idle, bones


def emitted_frames(name, repo=None):
    from root_motion import authored_to_deltas
    _s, authored, looping, _i, _b = build_named(name, repo)
    return authored_to_deltas(authored, looping=looping)


def emit_one(name, repo=None):
    spec, authored, looping, idle, bones = build_named(name, repo)
    info = emit_c_anim(out_c=PORT_SRC / spec["out"], script="port/tools/anim_heavy/gen_heavy.py",
                       comment=spec["comment"], symbol=spec["symbol"], init_fn=spec["init_fn"],
                       frames=emitted_frames(name, repo), stock=idle, root_space="engine")
    info["name"] = name
    return info


def main() -> int:
    for name in sys.argv[1:] or list(SPECS):
        info = emit_one(name)
        print(f"wrote {name}: frames={info['frames']} thud={info['thud']} speed={_CACHE[name][1]:.2f} raw/frame")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
