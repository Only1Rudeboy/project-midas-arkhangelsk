"""Shared key-pose helpers for the Bunker 3 guard / Bond intro anims
(v25fix): stock-frame access, IK key solves on the oliveguard hull mesh
(posekit), Rare-style key interpolation (per-joint slerp, smoothstep holds
on the extremes, no Gaussian smoothing), frame conversion."""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "anim_converter"))
sys.path.insert(0, str(HERE.parent / "anim_bunk"))
import numpy as np  # noqa: E402
from scipy.spatial.transform import Rotation, Slerp  # noqa: E402

import posekit as K  # noqa: E402
import gen_bunk as GB  # noqa: E402
from anim_fk import rad_to_u16, u16_to_rad  # noqa: E402
from gen_death_common import load_stocks  # noqa: E402

# Mouth of the stock guard heads (headjoe: chin y -51, nose y 24 / z 155,
# front of the lips ~ y -20 / z 135) in the head joint's (joint 3) frame, raw.
MOUTH = np.array([0.0, -20.0, 135.0])

_ST: dict = {}


def stock(name):
    if name not in _ST:
        _ST[name] = load_stocks(name)[name]["frames_data"]
    return _ST[name]


def spose(name, f):
    p = K.from_frame(stock(name)[f])
    p.yaw = 0.0
    return p


def quats(p):
    Ls = [p.R_base] + [K.rxyz(p.eul(j)) for j in range(2, 16)]
    return Rotation.from_matrix(np.stack([R.T for R in Ls])).as_quat()


def from_quats(Q, root, guess):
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


def ss(t):
    t = min(max(t, 0.0), 1.0)
    return t * t * (3.0 - 2.0 * t)


def keyed(keys, n, ease=True):
    """keys [(frame, Pose)] -> n poses. Per joint slerp between neighbouring
    keys with a smoothstep in-between (each key is a held extreme, as in the
    stock key-framed anims), linear root."""
    fs = [f for f, _ in keys]
    Q = [quats(p) for _f, p in keys]
    out = []
    for i in range(n):
        k = max(0, min(len(fs) - 2, int(np.searchsorted(fs, i, side="right")) - 1))
        f0, f1 = fs[k], fs[k + 1]
        t = 0.0 if f1 == f0 else (i - f0) / float(f1 - f0)
        t = min(max(t, 0.0), 1.0)
        u = ss(t) if ease else t
        q = np.zeros((15, 4))
        for j in range(15):
            q[j] = Slerp([0, 1], Rotation.from_quat(np.stack([Q[k][j], Q[k + 1][j]])))([u])[0].as_quat()
        root = keys[k][1].root * (1 - u) + keys[k + 1][1].root * u
        g = out[-1] if out else keys[0][1]
        out.append(from_quats(q, root, g))
    return out


def ik(p0, cost, joints, limits=None, nfev=200, reg=0.05, root=(False, False, False), base=False):
    return K.solve(p0, cost, joints=joints, base=base, root=root, limits=limits, reg=reg, reg_to=p0, nfev=nfev)


def to_frames(poses):
    out = []
    guess = None
    for p in poses:
        fr = K.to_frame(p, guess)
        guess = [v * 2.0 * math.pi / 65536.0 for v in fr["joints"][1]]
        out.append(fr)
    return GB.euler_continuity(out)


def mouth_world(W):
    R, t = W[3]
    return MOUTH @ R + t


def head_local(W, x):
    R, t = W[3]
    return (np.asarray(x, float) - t) @ R.T


def set_joint(fr, j, eul_rad):
    fr["joints"][j] = [rad_to_u16(a) for a in eul_rad]


def joint_eul(fr, j):
    return np.array([u16_to_rad(v) for v in fr["joints"][j]])
