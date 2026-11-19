#!/usr/bin/env python3
"""Offline solver for the gen_bunk / gen_prone key poses (not run by the
build): BASE from a body up/forward direction, joints by a small
least-squares IK on joint targets (degrees from the idle pose, kept near a
reference). Prints the ddeg / BASE u16 constants pasted into gen_*.py."""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np  # noqa: E402

import gen_bunk as G  # noqa: E402
from anim_fk import fk_frame  # noqa: E402
from keyanim import pose_from_key  # noqa: E402

IDLE, BONES = G._idle_and_bones()
FR0 = IDLE["frames_data"][0]
_, R_IDLE = G._bases(FR0)
_w = fk_frame(BONES, FR0)
UP_L = np.array(_w[3]) - np.array(_w[1])
UP_L = UP_L / np.linalg.norm(UP_L) @ np.linalg.inv(R_IDLE)
FWD_L = np.array([0.0, 0.0, 1.0]) @ np.linalg.inv(R_IDLE)


def _frame3(u, f):
    u = np.asarray(u, float)
    u = u / np.linalg.norm(u)
    f = np.asarray(f, float)
    f = f - (f @ u) * u
    f = f / np.linalg.norm(f)
    return np.stack([u, f, np.cross(u, f)])


def base_from(up, fwd):
    """BASE world rotation (row-vector convention) with the body's spine
    direction `up` and chest normal `fwd` (world)."""
    L = _frame3(UP_L, FWD_L)
    W = _frame3(up, fwd)
    R = np.linalg.inv(L) @ W
    u, _s, vt = np.linalg.svd(R)
    return u @ vt


def make(dd, root, R):
    fr = pose_from_key(FR0, {"ddeg": dd, "root": {"x": root[0], "y": root[1], "z": root[2]}, "root_yaw_deg": 0})
    fr["joints"][1] = G._u16_of_rot(R)[0]
    return fr


def _rotvec_row(v_deg):
    from scipy.spatial.transform import Rotation
    return Rotation.from_rotvec(np.radians(v_deg)).as_matrix().T


# Joint ranges (degrees from idle) used by the solver; knees bend one way.
LIMITS = {
    "BACK": ([-30, -25, -25], [60, 25, 25]),
    "NECK": ([-40, -45, -30], [45, 45, 30]),
    "RT_KNEE": ([-30, -25, -60], [30, 140, 60]),
    "LF_KNEE": ([-60, -140, -30], [60, 25, 30]),
    "RT_HIP": ([-60, -130, -60], [60, 40, 60]),
    "LF_HIP": ([-80, -40, -60], [60, 130, 60]),
    "RT_ELBOW": ([-30, -150, -60], [30, 150, 60]),
    "LF_ELBOW": ([-30, -150, -60], [30, 150, 60]),
}


def ik(dd0, root, R, targets, joints, reg=0.02, extra=None, base_var=False, weights=None, nfev=80):
    """targets: {jid: xyz world}; joints: names solved (3 eulers each).
    base_var: also solve a world rotation (rotation vector, deg) applied
    after R. Returns (ddeg, frame, R_used)."""
    from scipy.optimize import least_squares
    nb = 3 if base_var else 0
    x0 = np.array([0.0] * nb + [v for n in joints for v in dd0.get(n, [0, 0, 0])], float)
    lo = [-180.0] * nb
    hi = [180.0] * nb
    for n in joints:
        a, b = LIMITS.get(n, ([-180] * 3, [180] * 3))
        lo += [float(v) for v in a]
        hi += [float(v) for v in b]
    lo, hi = np.array(lo), np.array(hi)
    x0 = np.clip(x0, lo + 1e-3, hi - 1e-3)
    weights = weights or {}

    def unpack(x):
        d = {k: list(v) for k, v in dd0.items()}
        for i, n in enumerate(joints):
            d[n] = list(x[nb + 3 * i:nb + 3 * i + 3])
        Rb = R @ _rotvec_row(x[:3]) if nb else R
        return d, Rb

    def res(x):
        d, Rb = unpack(x)
        fr = make(d, root, Rb)
        w = fk_frame(BONES, fr)
        r = [weights.get(j, 1.0) * (np.array(w[j]) - np.array(t)) for j, t in targets.items()]
        r.append(reg * 10.0 * (x - x0))
        if extra:
            r.append(np.atleast_1d(extra(fr)))
        return np.concatenate(r)

    def jac(x):
        r0 = res(x)
        return np.array([res(x + np.eye(len(x))[i]) - r0 for i in range(len(x))]).T

    sol = least_squares(res, x0, jac=jac, max_nfev=nfev, bounds=(lo, hi))
    d, Rb = unpack(sol.x)
    d = {k: [round(float(v), 1) for v in d[k]] for k in d}
    return d, make(d, root, Rb), Rb


# ---------------------------------------------------------------------------
# BUNK_WAKE sit-up track: one IK solve per frame (warm start), written to
# bunk_wake_track.json and read by gen_bunk.py.

def _slerp_vec(a, b, t):
    la, lb = np.linalg.norm(a), np.linalg.norm(b)
    ua, ub = a / la, b / lb
    om = math.acos(max(-1.0, min(1.0, float(ua @ ub))))
    u = ua if om < 1e-6 else (math.sin((1 - t) * om) * ua + math.sin(t * om) * ub) / math.sin(om)
    return u * ((1 - t) * la + t * lb)


def _path(points, t):
    """points: [(t_i, vec_i)] relative vectors, piecewise slerp."""
    for (ta, va), (tb, vb) in zip(points, points[1:]):
        if t <= tb:
            return _slerp_vec(np.array(va, float), np.array(vb, float), (t - ta) / (tb - ta))
    return np.array(points[-1][1], float)


TRACK_JOINTS = ["BACK", "NECK", "RT_HIP", "RT_KNEE", "LF_HIP", "LF_KNEE",
                "RT_SHOULDER", "RT_ELBOW", "LF_SHOULDER", "LF_ELBOW"]


def solve_wake_track(n=40, out=HERE / "bunk_wake_track.json"):
    from scipy.optimize import least_squares
    SURF = G.SURF_Y
    bl, bi = G._bases(FR0)
    st = make(G.STARTLE_DD, (0.0, G.LIE_ROOT_Y, 0.0), bl)
    ed = make(G.EDGE_DD, G.EDGE_ROOT, bi)
    wa = {k: np.array(v) for k, v in fk_frame(BONES, st).items()}
    wb = {k: np.array(v) for k, v in fk_frame(BONES, ed).items()}
    rel = lambda w, j: w[j] - w[1]  # noqa: E731
    legs = {j: [(0.0, rel(wa, j)), (0.3, G.K1_LEG[j]), (0.55, G.K1B_LEG[j]), (0.78, G.K2_LEG[j]), (1.0, rel(wb, j))]
            for j in (12, 13, 14, 15)}
    head = [(0.0, rel(wa, 16)), (1.0, rel(wb, 16))]
    dd_prev = {k: list(v) for k, v in G.STARTLE_DD.items()}
    R_prev = bl
    y_prev = G.LIE_ROOT_Y
    track = []
    for i in range(1, n + 1):
        t = i / float(n)
        s = t * t * (3 - 2 * t)
        px = 0.0
        pz = G.EDGE_ROOT[2] * s
        tg = {16: head and _path(head, s)}
        for j in (12, 13, 14, 15):
            tg[j] = _path(legs[j], s)
        for j in (8, 9):
            p = (1 - s) * wa[j] + s * wb[j]
            tg[j] = p - np.array([px, 0.0, pz])  # relative to the pelvis XZ (Y absolute below)
        ddg = {k: list(v) for k, v in dd_prev.items()}
        for k, v in G.EDGE_DD.items():
            if k not in TRACK_JOINTS:
                ddg[k] = [dd_prev.get(k, [0, 0, 0])[c] * 0.9 + v[c] * 0.1 for c in range(3)]
        lo, hi = [-180.0] * 3 + [y_prev - 150], [180.0] * 3 + [y_prev + 150]
        x0 = [0.0, 0.0, 0.0, y_prev]
        for nme in TRACK_JOINTS:
            a, b = LIMITS.get(nme, ([-180] * 3, [180] * 3))
            lo += list(map(float, a))
            hi += list(map(float, b))
            x0 += list(ddg.get(nme, [0, 0, 0]))
        lo, hi, x0 = np.array(lo), np.array(hi), np.array(x0, float)
        x0 = np.clip(x0, lo + 1e-3, hi - 1e-3)
        xref = x0.copy()

        def unpack(x):
            d = {k: list(v) for k, v in ddg.items()}
            for q, nme in enumerate(TRACK_JOINTS):
                d[nme] = list(x[4 + 3 * q:7 + 3 * q])
            return d, R_prev @ _rotvec_row(x[:3]), x[3]

        def res(x):
            d, Rb, y = unpack(x)
            fr = make(d, (px, y, pz), Rb)
            w = fk_frame(BONES, fr)
            pel = np.array(w[1])
            r = []
            for j, v in tg.items():
                if j in (8, 9):
                    want = np.array([v[0] + px, max(v[1], SURF + 70), v[2] + pz])
                    r.append(0.3 * (np.array(w[j]) - want))
                else:
                    r.append((1.5 if j == 16 else 1.0) * (np.array(w[j]) - (pel + v)))
            V = G.world_verts(BONES, fr)
            B = np.vstack([V[1], V[10], V[11]])
            onb = B[G.in_bunk_xz(B)]
            lowp = float(onb[:, 1].min()) if len(onb) else SURF
            r.append([2.0 * (lowp - SURF - 4.0)])                      # pelvis on the mattress
            r.append([3.0 * G.platform_need(BONES, fr)])                # nothing in the platform
            r.append([3.0 * max(0.0, G.head_over(BONES, fr) - (G.UNDER_Y - G.HEAD_MARGIN))])
            r.append(0.15 * (x - xref))                                 # smooth in time
            return np.concatenate([np.ravel(a) for a in r])

        def jac(x):
            r0 = res(x)
            return np.array([res(x + np.eye(len(x))[q] * (1.0 if q != 3 else 2.0)) - r0 / 1.0
                             for q in range(len(x))]).T / np.array([1.0] * 3 + [2.0] + [1.0] * (len(x) - 4))

        sol = least_squares(res, x0, jac=jac, max_nfev=100, bounds=(lo, hi))
        d, Rb, y = unpack(sol.x)
        fr = make(d, (px, y, pz), Rb)
        track.append({"dd": {k: [round(float(c), 2) for c in v] for k, v in d.items()},
                      "base": [int(v) for v in fr["joints"][1]], "root": [px, round(float(y), 1), round(pz, 1)],
                      "plat": round(G.platform_need(BONES, fr), 1),
                      "over": round(G.head_over(BONES, fr) - G.UNDER_Y, 1)})
        print(i, track[-1]["root"], "plat", track[-1]["plat"], "over", track[-1]["over"], "cost", round(sol.cost, 1),
              flush=True)
        dd_prev, R_prev, y_prev = d, Rb, y
    out.write_text(json.dumps(track))
    return track


if __name__ == "__main__":
    if "wake" in sys.argv[1:]:
        solve_wake_track()
    else:
        print(json.dumps({"UP_L": UP_L.round(4).tolist(), "FWD_L": FWD_L.round(4).tolist()}))
