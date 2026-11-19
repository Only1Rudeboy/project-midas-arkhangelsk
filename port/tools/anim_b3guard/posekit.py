"""Fast pose kit for the prone / heavy-walk generators (v25fix stage 3):
vectorised guard FK (same conventions as anim_fk: row vectors, world =
local @ parent, mat_pos_rxyz eulers), the oliveguard mesh reduced to its
convex-hull vertices per part (exact for lowest-point tests), and a small
least-squares pose solver on joint offsets from the idle pose (degrees,
keyanim ddeg convention) + BASE rotation + root."""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "anim_bunk"))
sys.path.insert(0, str(HERE.parent / "anim_converter"))
sys.path.insert(0, str(HERE.parent / "anim_rest"))
import numpy as np  # noqa: E402

import gen_bunk as GB  # noqa: E402
from anim_fk import rad_to_u16, s16, u16_to_rad, u16_wrap  # noqa: E402

IDLE, BONES = GB._idle_and_bones()
FR0 = IDLE["frames_data"][0]
NAMES = {1: "BASE", 2: "BACK", 3: "NECK", 4: "RT_SHOULDER", 5: "LF_SHOULDER", 6: "RT_ELBOW",
         7: "LF_ELBOW", 8: "RT_WRIST", 9: "LF_WRIST", 10: "RT_HIP", 11: "LF_HIP", 12: "RT_KNEE",
         13: "LF_KNEE", 14: "RT_ANKLE", 15: "LF_ANKLE"}
JID = {n: j for j, n in NAMES.items()}
PARENT = {b["jid"]: b["parent"] for b in BONES}
ORIGIN = {b["jid"]: np.array(b["origin"], float) for b in BONES}
ORDER = [b["jid"] for b in BONES]
IDLE_EUL = {j: np.array([u16_to_rad(v) for v in FR0["joints"][j]]) for j in range(1, 16)}


def _hull(V):
    from scipy.spatial import ConvexHull
    V = np.asarray(V, float)
    try:
        return V[np.unique(ConvexHull(V).vertices)]
    except Exception:
        return V


PARTS = {j: _hull(V) for j, V in GB.per_parts().items()}


def rxyz(e):
    ax, ay, az = e
    cx, sx, cy, sy, cz, sz = math.cos(ax), math.sin(ax), math.cos(ay), math.sin(ay), math.cos(az), math.sin(az)
    return np.array([[cy * cz, cy * sz, -sy],
                     [sx * cz * sy - cx * sz, sx * sz * sy + cx * cz, sx * cy],
                     [cx * cz * sy + sx * sz, cx * sz * sy - sx * cz, cx * cy]])


def ry(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0.0, -s], [0.0, 1.0, 0.0], [s, 0.0, c]])


class Pose:
    """root (3, raw), yaw (rad), R_base (3x3 world, row convention, before
    the root yaw), dd {name: [deg x3]} for joints 2..15."""

    def __init__(self, root=(0.0, 0.0, 0.0), R_base=None, dd=None, yaw=0.0):
        self.root = np.array(root, float)
        self.R_base = np.array(R_base if R_base is not None else rxyz(IDLE_EUL[1]), float)
        self.dd = {k: np.array(v, float) for k, v in (dd or {}).items()}
        self.yaw = float(yaw)

    def copy(self):
        return Pose(self.root.copy(), self.R_base.copy(), {k: v.copy() for k, v in self.dd.items()}, self.yaw)

    def eul(self, j):
        return IDLE_EUL[j] + np.radians(self.dd.get(NAMES[j], np.zeros(3)))


def fk(p: Pose):
    """{jid: (R 3x3, t 3)} world."""
    W = {0: (ry(p.yaw), p.root)}
    for j in ORDER:
        Rp, tp = W[PARENT[j]]
        Rl = p.R_base if j == 1 else rxyz(p.eul(j))
        # local translation = origin; world = local @ parent
        W[j] = (Rl @ Rp, ORIGIN[j] @ Rp + tp)
    return W


def verts(p: Pose, W=None):
    W = W or fk(p)
    return {j: V @ W[j][0] + W[j][1] for j, V in PARTS.items()}


def lowest(p: Pose):
    return min(float(V[:, 1].min()) for V in verts(p).values())


def to_frame(p: Pose, guess=None):
    """Engine-style POSE frame (u16 eulers, absolute root) for emit/check."""
    fr = GB._copy(FR0)
    for j in range(2, 16):
        fr["joints"][j] = [rad_to_u16(a) for a in p.eul(j)]
    fr["joints"][1] = GB._u16_of_rot(p.R_base, guess)[0]
    for c in range(3):
        fr["root"][c] = u16_wrap(int(round(p.root[c])))
    fr["root"][3] = rad_to_u16(p.yaw)
    fr["yaw_deg"] = math.degrees(p.yaw)
    return fr


def from_frame(fr):
    dd = {}
    for j in range(2, 16):
        e = np.array([u16_to_rad(v) for v in fr["joints"][j]])
        d = (np.degrees(e - IDLE_EUL[j]) + 180.0) % 360.0 - 180.0
        dd[NAMES[j]] = d
    return Pose([s16(fr["root"][c]) for c in range(3)], GB._rot_of_u16(fr["joints"][1]), dd,
                u16_to_rad(fr["root"][3]))


def rotvec_row(v_deg):
    from scipy.spatial.transform import Rotation
    return Rotation.from_rotvec(np.radians(v_deg)).as_matrix().T


def rot_angle(Ra, Rb):
    c = (np.trace(Ra.T @ Rb) - 1.0) / 2.0
    return math.degrees(math.acos(max(-1.0, min(1.0, c))))


ALL = [NAMES[j] for j in range(2, 16)]


def solve(p0: Pose, cost, joints=ALL, base=True, root=(True, True, True), limits=None,
          reg=0.05, reg_to=None, nfev=60, root_scale=10.0):
    """Minimise cost(pose) (list of residual arrays) + reg * |x - x_ref|
    (x: BASE rotvec deg, root raw/10, dd deg). Joint bounds from limits
    {name: (lo3, hi3)} (absolute dd degrees)."""
    from scipy.optimize import least_squares
    ref = reg_to or p0
    nb = 3 if base else 0
    rmask = [i for i in range(3) if root[i]]
    x0 = np.concatenate([np.zeros(nb), (p0.root[rmask] - ref.root[rmask]) / root_scale,
                         np.concatenate([p0.dd.get(n, np.zeros(3)) for n in joints]) if joints else []])
    xr = np.concatenate([np.zeros(nb), np.zeros(len(rmask)),
                         np.concatenate([ref.dd.get(n, np.zeros(3)) for n in joints]) if joints else []])
    if base:
        # BASE relative to ref
        from scipy.spatial.transform import Rotation
        rel = p0.R_base @ ref.R_base.T  # p0 = rel @ ref?  row conv: R = Rref @ Rv -> Rv = Rref^T R
        rel = ref.R_base.T @ p0.R_base
        x0[:3] = np.degrees(Rotation.from_matrix(rel.T).as_rotvec())
    lo = np.full(len(x0), -np.inf)
    hi = np.full(len(x0), np.inf)
    off = nb + len(rmask)
    limits = limits or {}
    for i, n in enumerate(joints):
        if n in limits:
            lo[off + 3 * i:off + 3 * i + 3] = limits[n][0]
            hi[off + 3 * i:off + 3 * i + 3] = limits[n][1]
    x0 = np.clip(x0, lo + 1e-6, hi - 1e-6)

    def unpack(x):
        p = ref.copy()
        for k, n in enumerate(p0.dd):
            p.dd[n] = p0.dd[n].copy()
        p.root = ref.root.copy()
        for k, i in enumerate(rmask):
            p.root[i] = ref.root[i] + root_scale * x[nb + k]
        if base:
            p.R_base = ref.R_base @ rotvec_row(x[:3])
        else:
            p.R_base = p0.R_base.copy()
        for i, n in enumerate(joints):
            p.dd[n] = x[off + 3 * i:off + 3 * i + 3].copy()
        return p

    w = np.ones(len(x0)) * reg

    def res(x):
        r = [np.atleast_1d(np.asarray(c, float)) for c in cost(unpack(x))]
        r.append(w * (x - xr))
        return np.concatenate(r)

    sol = least_squares(res, x0, bounds=(lo, hi), max_nfev=nfev, diff_step=1e-3, x_scale=1.0)
    return unpack(sol.x), float(sol.cost)


def softplus_neg(y, k=8.0):
    """Penalty for y < 0 (raw), smooth."""
    y = np.asarray(y, float)
    return np.where(y < 0, -y, 0.0)


def low_of(V, n=1):
    s = np.sort(V[:, 1])
    return float(s[:n].mean())
