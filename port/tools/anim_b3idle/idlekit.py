"""Shared kit for the Bunker 3 furniture / gesture idles (v25fix stage 5,
ids 60+): the Level Designer's idle anchors (designer-b3-standalone
69a3545 (fix commit on 9f7280a; the G9 / W1 / W2 / K4 geometry and pads are unchanged), port/tools/bunker3/setupgen.py section (G) + docs/b3_meta.json,
copied here as numbers: the designer tree is read-only for us), the
furniture as boxes in the chr's local frame, the guard body mesh (oliveguard
hull per part, shoulder seam vertices through BACK, stock headjoe head), the
rifle line held in the right hand, and per-frame IK pins.

Chr local frame (as the anims are authored): +Z = facing, +X = his RIGHT,
+Y up, floor Y 0, raw units (10 = 1 cm). World = pad + x * right + z * look
(BG = raw / 18.542), right = (look.z, 0, -look.x) (the engine's yaw
rotation: facing +X puts his right hand to -Z)."""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
for d in ("anim_b3guard", "anim_bunk", "anim_converter", "anim_rest"):
    sys.path.insert(0, str(HERE.parent / d))
import numpy as np  # noqa: E402
from scipy.spatial.transform import Rotation, Slerp  # noqa: E402

import b3keys as B  # noqa: E402
import posekit as K  # noqa: E402
import gen_bunk as GB  # noqa: E402

BG = 18.542
DESIGNER = "designer-b3-standalone 69a3545"

# ---- anchors (BG, world) from 69a3545 b3_meta.json + geo.h idle_anchors -----------
ANCHORS = {
    "G9_workbench": dict(pos=(-837.5, -840.0, 1726.0), look=(0.0, 1.0),
                         # counter 'workbench' along the north wall z 1800, front z 1750, top 55
                         boxes=[("bench", (-975.0, -700.0), (0.0, 55.0), (1750.0, 1800.0))]),
    "W1_locker": dict(pos=(-1559.8, 93.0, 831.8), look=(1.0, 0.0),
                      # v25fix locker refit, Main's built W1 door: locker recessed in the east
                      # wall (face x -1510), opening z 808..842, y 0..125; bay depth 34 assumed
                      # (Main gave the leaf only); the leaf itself: gen_b3idle.door_box_dist
                      boxes=[("wall_s", (-1510.0, -1466.0), (0.0, 140.0), (600.0, 808.0)),
                             ("wall_n", (-1510.0, -1466.0), (0.0, 140.0), (842.0, 874.0)),
                             ("lintel", (-1510.0, -1466.0), (125.0, 140.0), (808.0, 842.0)),
                             ("bay_back", (-1476.0, -1466.0), (0.0, 125.0), (808.0, 842.0))]),
    "W2_coldcorner": dict(pos=(-1903.5, 93.0, 844.5), look=(1.0, 0.0),
                          # W2 rect x -2260..-1770, z 724..874: north wall z 874
                          boxes=[("wall_n", (-2260.0, -1770.0), (0.0, 140.0), (874.0, 884.0))]),
    "K1_front": dict(pos=(-1580.0, -420.0, 340.0), look=(-0.32, 0.95),
                     # K4 rect x -1790..-1190, z 100..400 (height 190); door T35/T33 to K1 at x -1660..-1540, z 400;
                     # lockers z 400 x -1460..-1220 (34 deep), bench (-1500, 250) 120 x 28, seat top SEAT_H
                     boxes=[("wall_n_w", (-1790.0, -1660.0), (0.0, 190.0), (400.0, 410.0)),
                            ("wall_n_e", (-1540.0, -1190.0), (0.0, 190.0), (400.0, 410.0)),
                            ("lockers_n", (-1460.0, -1220.0), (0.0, 125.0), (366.0, 400.0)),
                            ("bench", (-1560.0, -1440.0), (0.0, 25.0), (236.0, 264.0)),
                            ("wall_w", (-1800.0, -1790.0), (0.0, 190.0), (100.0, 400.0)),
                            ("ceiling", (-1790.0, -1190.0), (190.0, 200.0), (100.0, 400.0))]),
    "B1_maptable": dict(pos=(581.5, -1260.0, 552.3), look=(-0.5, 0.87),
                        # 69a3545 geo.h kB3Vtx_B1 (unchanged vs 9f7280a): map table x 415..635, z 580..720,
                        # top 50 (centre (525, 650); layout.py says (525, 600)); two 56 BG boxes SE of it
                        boxes=[("table", (415.0, 635.0), (0.0, 50.0), (580.0, 720.0)),
                               ("box_se_w", (607.0, 663.0), (0.0, 56.0), (542.0, 598.0)),
                               ("box_se_e", (667.0, 723.0), (0.0, 56.0), (542.0, 598.0))]),
}


class Anchor:
    def __init__(self, name, offset=(0.0, 0.0), yaw=0.0):
        a = ANCHORS[name]
        self.name = name
        lx, lz = a["look"]
        n = math.hypot(lx, lz)
        self.look = np.array([lx / n, 0.0, lz / n])
        self.right = np.array([self.look[2], 0.0, -self.look[0]])
        p = np.array(a["pos"], float)
        # offset: (right, forward) BG -- the chr root relative to the pad
        self.root = p + offset[0] * self.right + offset[1] * self.look
        if yaw:
            # yaw (deg, + = turned to his right) of the chr frame vs the pad
            c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            lk = c * self.look + s * self.right
            self.look = lk
            self.right = np.array([lk[2], 0.0, -lk[0]])
        self.boxes = a["boxes"]

    def to_world(self, v):
        """local raw (N, 3) -> world BG (N, 3); y relative to the floor."""
        v = np.atleast_2d(np.asarray(v, float)) / BG
        return (self.root[None, [0, 2]] + v[:, [0]] * self.right[None, [0, 2]] + v[:, [2]] * self.look[None, [0, 2]],
                v[:, 1])

    def to_local(self, xz):
        d = np.asarray(xz, float) - self.root[[0, 2]]
        return np.array([d @ self.right[[0, 2]], d @ self.look[[0, 2]]]) * BG

    def inside(self, V, margin=0.0, names=None):
        """max penetration depth (raw) of local vertices V into the boxes."""
        xz, y = self.to_world(V)
        worst, who = 0.0, None
        for nm, (x0, x1), (y0, y1), (z0, z1) in self.boxes:
            if names and nm not in names:
                continue
            m = margin / BG
            d = np.minimum.reduce([xz[:, 0] - (x0 - m), (x1 + m) - xz[:, 0], y - (y0 - m), (y1 + m) - y,
                                   xz[:, 1] - (z0 - m), (z1 + m) - xz[:, 1]])
            k = float(d.max()) * BG
            if k > worst:
                worst, who = k, nm
        return worst, who

    def clearance(self, V, names=None):
        """smallest distance (raw) from local vertices V to any box (0 if inside)."""
        xz, y = self.to_world(V)
        best, who = 1e9, None
        for nm, (x0, x1), (y0, y1), (z0, z1) in self.boxes:
            if names and nm not in names:
                continue
            dx = np.maximum.reduce([x0 - xz[:, 0], np.zeros(len(y)), xz[:, 0] - x1])
            dy = np.maximum.reduce([y0 - y, np.zeros(len(y)), y - y1])
            dz = np.maximum.reduce([z0 - xz[:, 1], np.zeros(len(y)), xz[:, 1] - z1])
            k = float(np.sqrt(dx * dx + dy * dy + dz * dz).min()) * BG
            if k < best:
                best, who = k, nm
        return best, who


# ---- body mesh (local raw) ---------------------------------------------
def _hull(V):
    from scipy.spatial import ConvexHull
    V = np.asarray(V, float)
    try:
        return V[np.unique(ConvexHull(V).vertices)]
    except Exception:
        return V


def _parts():
    import meshsplit as MS
    per = GB.per_parts()
    out = {}
    for j, L in per.items():
        L = np.asarray(L, float)
        if j == 3:
            L = MS.head_model("headjoe")
        if j in (4, 5):
            seam = np.abs(L[:, 1]) > 120.0
            out[(2, j)] = _hull(L[seam])
            L = L[~seam]
        out[(j, j)] = _hull(L)
    return out


sys.path.insert(0, str(HERE.parent / "anim_b3guard"))
PARTS = _parts()
HAND = {8: PARTS[(8, 8)], 9: PARTS[(9, 9)]}


GRIP = {j: V.mean(0) for j, V in HAND.items()}   # palm / grip point in the wrist frame


def body(p, W=None, skip=()):
    W = W or K.fk(p)
    return np.concatenate([V @ W[f][0] + W[f][1] for (f, j), V in PARTS.items() if j not in skip])


def hand(W, j):
    return HAND[j] @ W[j][0] + W[j][1]


# ---- the rifle (held in the RIGHT hand; stock idle holds it two-handed) ----
def _rifle_axis():
    p = B.spose("idle", 0)
    W = K.fk(p)
    d = (W[9][1] - W[8][1]) @ W[8][0].T   # right wrist -> left wrist (fore-end) in the right wrist frame
    return d / np.linalg.norm(d), float(np.linalg.norm(W[9][1] - W[8][1]))


RIFLE_AX, FOREND = _rifle_axis()
RIFLE_BACK, RIFLE_FWD = -250.0, 620.0   # butt / muzzle along the axis from the grip (raw, approx.)


def rifle_line(W, n=12):
    ax = RIFLE_AX @ W[8][0]
    return W[8][1][None, :] + np.linspace(RIFLE_BACK, RIFLE_FWD, n)[:, None] * ax[None, :]


# the gun barrel (muzzle direction) in the RIGHT wrist frame. Fitted (least
# squares) to the left->right wrist line over stock idle, walking, running,
# fire_standing(_fast), fire_standing_aiming_down_sights, fire_kneel_aiming_
# down_sights and fire_walking two-handed frames (the gun is rigid in the
# right wrist frame; the left hand sits on it 25-47 cm behind the right
# one): within 5-11 deg in the steady aimed frames, where it points along
# the facing (+Z). The right (joint 8) hand is the FORWARD hand on the gun,
# the left (9) the rear one at the shoulder / stock (stock data).
GUN_AX = np.array([0.185, -0.11, 0.977]) / np.linalg.norm([0.185, -0.11, 0.977])
GUN_BACK, GUN_FWD = -520.0, 230.0       # stock end / muzzle from the right wrist along GUN_AX (raw, KF7 approx.)


def gun_line(W, n=12):
    ax = GUN_AX @ W[8][0]
    return W[8][1][None, :] + np.linspace(GUN_BACK, GUN_FWD, n)[:, None] * ax[None, :]


# ---- interpolation / IK helpers ---------------------------------------
def sched(i, pts):
    """piecewise smoothstep through [(frame, value)] (held extremes, Rare-style)."""
    if i <= pts[0][0]:
        return np.asarray(pts[0][1], float)
    for (f0, v0), (f1, v1) in zip(pts, pts[1:]):
        if i <= f1:
            u = B.ss((i - f0) / float(f1 - f0)) if f1 > f0 else 1.0
            return np.asarray(v0, float) * (1 - u) + np.asarray(v1, float) * u
    return np.asarray(pts[-1][1], float)


def rslerp(Ra, Rb, t):
    return Slerp([0, 1], Rotation.from_matrix(np.stack([Ra.T, Rb.T])))([t])[0].as_matrix().T


ARMS = ["RT_SHOULDER", "LF_SHOULDER", "RT_ELBOW", "LF_ELBOW", "RT_WRIST", "LF_WRIST"]
LARM = ["LF_SHOULDER", "LF_ELBOW", "LF_WRIST"]
LARM2 = ["LF_SHOULDER", "LF_ELBOW"]          # position pins: the wrist stays keyed
RARM = ["RT_SHOULDER", "RT_ELBOW", "RT_WRIST"]
LEGS = ["RT_HIP", "LF_HIP", "RT_KNEE", "LF_KNEE", "RT_ANKLE", "LF_ANKLE"]
LIM = {"RT_SHOULDER": ([-180] * 3, [180] * 3), "LF_SHOULDER": ([-180] * 3, [180] * 3),
       "RT_ELBOW": ([-12, -140, -15], [12, 20, 15]), "LF_ELBOW": ([-12, -20, -15], [12, 140, 15]),   # no hyperextension
       "RT_WRIST": ([-70, -60, -50], [70, 60, 50]), "LF_WRIST": ([-70, -60, -50], [70, 60, 50])}


def near_lim(p, names, w=30.0):
    """key-relative limit window (+-w deg) intersected with LIM: keeps the
    per-frame solve on the keyed branch (no elbow / gimbal flips)."""
    out = {}
    for n in names:
        c = p.dd.get(n, np.zeros(3))
        lo, hi = np.array(LIM.get(n, ([-180] * 3, [180] * 3)), float)
        ww = np.array([w / 4.0, w, w / 4.0]) if "ELBOW" in n else np.full(3, w)   # elbow: a hinge (bend = y)
        out[n] = (np.maximum(lo, c - ww), np.minimum(hi, c + ww))
        out[n] = (np.minimum(out[n][0], c - 1e-3), np.maximum(out[n][1], c + 1e-3))
    return out


def with_dd(p, dd=None, root=None):
    q = p.copy()
    for n, v in (dd or {}).items():
        q.dd[n] = q.dd.get(n, np.zeros(3)) + np.asarray(v, float)
    if root is not None:
        q.root = np.asarray(root, float)
    return q


def pin_frame(ref, pins, joints, w=30.0, reg=0.03, nfev=150, prev=None):
    """re-solve `joints` of `ref` so the pins hold: pins = list of
    (jid, pos or None, R or None, weight). Seeded from prev (continuity)."""
    seed = ref.copy()
    if prev is not None:
        for n in joints:
            seed.dd[n] = prev.dd[n].copy()

    def cost(p):
        W = K.fk(p)
        r = []
        for pin in pins:
            j, pos, R, wt = pin[:4]
            if pos is not None:
                at = W[j][1] if len(pin) < 5 else pin[4] @ W[j][0] + W[j][1]
                r.append(wt * (at - pos))
            if R is not None:
                r.append(wt * 150.0 * (W[j][0] - R).ravel())
        return r
    p, _c = K.solve(seed, cost, joints=joints, base=False, root=(False, False, False),
                    limits=near_lim(ref, joints, w), reg=reg, reg_to=ref, nfev=nfev)
    return p


def stock_legs(p, st):
    """legs + BASE + root Y of stock frame st on pose p (the stock idle's own
    weight shift under the keyed upper body)."""
    s = K.from_frame(st)
    q = p.copy()
    for n in LEGS:
        q.dd[n] = s.dd[n].copy()
    q.R_base = s.R_base.copy()
    q.root = np.array([0.0, s.root[1], 0.0])
    return q


# ---- stepping (feet planted between steps, leg IK) ------------------------
FOOT0 = None


def _foot0():
    global FOOT0
    if FOOT0 is None:
        p = B.spose("idle", 0)
        p.root[[0, 2]] = 0.0
        W = K.fk(p)
        FOOT0 = {j: (W[j][1].copy(), W[j][0].copy()) for j in (14, 15)}
    return FOOT0


def foot_target(f, plan, j, lift=45.0):
    """plan[j] = [(f0, f1, (dx, dz)[, yaw_deg])...]: the planted spots of
    ankle j = its stock idle spot turned by yaw about the origin + (dx, dz)
    (raw), stepping f0 -> f1 with a `lift` raw arc."""
    pos0, R0 = _foot0()[j]

    def spot(e):
        if e is None:
            return pos0.copy(), R0.copy()
        yaw = math.radians(e[3]) if len(e) > 3 else 0.0
        Ry = K.ry(yaw)
        return pos0 @ Ry + np.array([e[2][0], 0.0, e[2][1]]), R0 @ Ry
    cur = None
    for e in plan.get(j, []):
        f0, f1 = e[0], e[1]
        if f >= f1:
            cur = e
            continue
        if f > f0:
            (pa, Ra), (pb, Rb) = spot(cur), spot(e)
            u = B.ss((f - f0) / float(f1 - f0))
            pos = pa * (1 - u) + pb * u + np.array([0.0, lift * math.sin(math.pi * (f - f0) / (f1 - f0)), 0.0])
            return pos, rslerp(Ra, Rb, u)
        break
    return spot(cur)


def legs_frame(ref, f, plan, prev=None, w=40.0):
    pins = []
    for j in (14, 15):
        pos, R = foot_target(f, plan, j)
        pins.append((j, pos, R, 1.0))
    return pin_frame(ref, pins, LEGS, w=w, prev=prev, nfev=200)


def solve_full(p0, pins, joints, extra=None, nfev=400, reg=0.02, lim=None):
    """unwindowed key solve (LIM bounds) of `joints` for pins [(jid, pos, R, w)]."""
    def cost(p):
        W = K.fk(p)
        r = []
        for pin in pins:
            j, pos, R, wt = pin[:4]
            if pos is not None:
                at = W[j][1] if len(pin) < 5 else pin[4] @ W[j][0] + W[j][1]
                r.append(wt * (at - pos))
            if R is not None:
                r.append(wt * 150.0 * (W[j][0] - R).ravel())
        if extra:
            r += extra(W, p)
        return r
    L = dict(LIM)
    L.update(lim or {})
    return K.solve(p0, cost, joints=joints, base=False, root=(False, False, False), limits=L, reg=reg, reg_to=p0, nfev=nfev)[0]


def _dd_slerp(pa, pb, n, t):
    j = K.JID[n]
    ra = Rotation.from_matrix(K.rxyz(pa.eul(j)).T)
    rb = Rotation.from_matrix(K.rxyz(pb.eul(j)).T)
    r = Slerp([0, 1], Rotation.concatenate([ra, rb]))([t])[0]
    _u, e = GB._u16_of_rot(r.as_matrix().T, list(pa.eul(j)))
    d = np.degrees(np.array(e) - K.IDLE_EUL[j])
    return pa.dd[n] + ((d - pa.dd[n] + 180.0) % 360.0 - 180.0)


def arm_track(refs, pins_fn, keyframes, joints, w=30.0, extra=None, fixed=None, nopin=()):
    """refs: per-frame poses (other joints final); pins_fn(i) -> pins.
    1) unwindowed key solves at `keyframes` (each seeded from the previous),
    2) per-joint slerp of `joints` between the keys (smoothstep, held keys),
    3) per-frame windowed pin solve around that keyed track."""
    keys = {}
    seed = None
    for f in keyframes:
        if fixed and f in fixed:
            keys[f] = fixed[f]
            seed = keys[f]
            continue
        p0 = refs[f].copy()
        if seed is not None:
            for n in joints:
                p0.dd[n] = seed.dd[n].copy()
        keys[f] = solve_full(p0, pins_fn(f), joints, extra=extra)
        seed = keys[f]
    out, prev = [], None
    kf = sorted(keys)
    for i, r in enumerate(refs):
        q = r.copy()
        if i <= kf[0]:
            a = b = keys[kf[0]]
            t = 0.0
        elif i >= kf[-1]:
            a = b = keys[kf[-1]]
            t = 0.0
        else:
            k = max(x for x in kf if x <= i)
            k2 = min(x for x in kf if x > i)
            a, b, t = keys[k], keys[k2], B.ss((i - k) / float(k2 - k))
        for n in joints:
            q.dd[n] = _dd_slerp(a, b, n, t)
        pins = pins_fn(i) if i not in nopin else None
        if pins:
            q = pin_frame(q, pins, joints, w=w, prev=prev, nfev=150)
        out.append(q)
        prev = q
    return out
