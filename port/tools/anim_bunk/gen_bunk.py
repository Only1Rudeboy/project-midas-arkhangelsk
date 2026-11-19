#!/usr/bin/env python3
"""Bunker 3 lower-bunk sleep + get-up guard anims (v25fix stage 3).

Fitted to the Level Designer's lower bunks (designer-bunker3 30b8d99,
bunker3_names.json "Etagenbett unten", geom.py f_bunks):
  lying surface 32 BG = 59.3 cm above the floor (platform 20..32 BG),
  bunk 62 x 134 BG = 115 x 248.5 cm, pad on the surface centre,
  upper bunk underside 80 BG = 148.3 cm (89 cm above the mattress),
  stand-up pad 52 BG = 96.4 cm to the side (standup_side) on the floor.
1 BG = 1.8542 cm; anim raw = 0.1 cm at guard scale (10 raw = 1 cm).

Authoring frame (this file's helpers): facing +Z = the stand-up side,
root X/Z at the pad; the bunk spans X -1242..+1242, Z -575..+575 raw;
the guard lies on his back, head toward -X, feet toward +X (the stand-up
side is his left). BUNK_WAKE sits up hunched (head kept under the upper
bunk), swings the legs over the +Z edge, sits on the edge bent forward,
stands and ends in stock idle on the stand-up pad (Z +964 raw = 96.4 cm).

Stored data: while lying the root yaw is +90 deg (apply_heading), so the
BASE eulers stay far from gimbal; the frame-0 yaw is not applied by the
engine, so in the chr's own frame he lies with the FEET toward facing
(+Z), head toward -Z, the stand-up side is local -X and the stand-up pad
at local (-964, 0). BUNK_WAKE turns the root -90 deg (f20..f60) and ends
facing the stand-up side.

Placement for Main: chr ground = the bunk's floor (pad y - 32 BG), root
X/Z = the bunk pad X/Z, chr facing the FOOT end (= -head, heading
atan2(-h.x, -h.z)). The stand-up side is then (h.z, -h.x): bunks whose
standup_side == (h.z, 0, -h.x) (K1_bunk1/3/5/7). Mirrored bunks (standup
on the guard's right) do not fit; the get-up would end inside the wall
side. BUNK_WAKE ends on the stand-up pad facing standup_side.
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
CONV = HERE.parent / "anim_converter"
sys.path.insert(0, str(CONV))
sys.path.insert(0, str(HERE.parent / "anim_takedown"))
sys.path.insert(0, str(HERE.parent / "anim_rest"))

import numpy as np  # noqa: E402

from anim_fk import add_angle_u16, fk_frame, load_guard_skeleton, mat_pos_rxyz, rad_to_u16, s16, u16_wrap  # noqa: E402
from gen_death_common import PORT_SRC, emit_c_anim, load_stocks, plant_floor  # noqa: E402
from keyanim import pose_from_key  # noqa: E402

REPO = Path(__file__).resolve().parents[3]

BG_CM = 1.0 / 0.53931433          # 1 BG = 1.8542 world units = cm
RAW = 10.0 * BG_CM                # raw anim units per BG (guard scale 0.1)
SURF_Y = 32 * RAW                 # 593.3 lying surface (mattress top)
PLAT_Y0 = 20 * RAW                # 370.8 platform underside
UNDER_Y = 80 * RAW                # 1483.4 upper bunk underside
UPPER_Y1 = 92 * RAW               # 1705.9 upper bunk top
HALF_W = 31 * RAW                 # 574.8 half width (Z), stand-up edge at +Z
HALF_L = 67 * RAW                 # 1242.3 half length (X)
STANDUP_Z = 52 * RAW              # 964.2 stand-up pad
HEAD_MARGIN = 40.0                # 4 cm under the upper bunk
IDLE_ROOT_Y = 1083.0

# Face-up sleeping pose (BASE given as u16 eulers: body along X, head -X),
# solved on the oliveguard mesh: pelvis/torso/head/heels on the mattress,
# right arm up beside the head, left hand by the thigh, all inside the
# bunk (|Z| <= 43 cm of 57.5).
LIE_BASE_U16 = [30790, 13596, 48694]
LIE_DD = {
    "BACK": [6, -14, -10],
    "NECK": [-17.0, -6.5, 11.8],
    "RT_SHOULDER": [-13.6, 8.1, 143.4], "RT_ELBOW": [-0.6, 46.4, 24.7], "RT_WRIST": [20.3, 10.5, 6.6],
    "LF_SHOULDER": [18.3, 37.0, -40.2], "LF_ELBOW": [0.5, -10.7, -10.1], "LF_WRIST": [-18.8, -5.8, -4.2],
    "RT_HIP": [20.9, -7.1, 8.4], "LF_HIP": [-39.2, -17.0, -0.5],
    "RT_KNEE": [0.7, 7.7, 0.0], "LF_KNEE": [0.8, 19.3, -0.2],
    "RT_ANKLE": [13.4, 12.0, -9.4], "LF_ANKLE": [7.8, -20.5, 8.0],
}
LIE_ROOT_Y = SURF_Y + 106.9       # lowest of pelvis/torso mesh on the surface

# Sitting on the +Z edge, bent forward (head out past the upper bunk),
# hands near the knees, feet on the floor 65 cm out (solved, opt_edge).
EDGE_DD = {
    "RT_HIP": [28.7, -83.3, -22.5], "RT_KNEE": [15.6, 90.4, 45.4], "RT_ANKLE": [-0.6, 32.3, -0.9],
    "LF_HIP": [-51.2, 71.4, -18.7], "LF_KNEE": [-54.9, -85.6, 18.1], "LF_ANKLE": [-2.8, -10.2, 5.2],
    "RT_SHOULDER": [21.4, -30.7, -40.4], "RT_ELBOW": [0.2, -17.7, 10.5],
    "LF_SHOULDER": [-14.1, -24.9, -16.5], "LF_ELBOW": [0.0, 6.3, -28.3],
    "BACK": [47.5, 0.0, 0.0], "NECK": [10.0, 0.0, 3.0],
}
EDGE_ROOT = (0.0, 804.1, 395.5)

# Leg paths relative to the pelvis for the sit-up track (raw): knees drawn
# up over the mattress (K1), thighs over the +Z edge, shins hanging (K2).
K1_LEG = {12: (320, 280, 170), 13: (250, 250, 120), 14: (600, -30, 330), 15: (560, -35, 230)}
K1B_LEG = {12: (260, 220, 330), 13: (150, 200, 300), 14: (380, 40, 560), 15: (260, 30, 540)}
K2_LEG = {12: (130, 60, 400), 13: (-120, 50, 380), 14: (170, -330, 480), 15: (-160, -340, 460)}

# Wake key poses (solve_keys.py: head path slerped around the pelvis from the
# startle to the edge perch, knees/feet over the mattress until past the edge,
# pelvis on the mattress, joint ranges limited). BASE as u16 eulers.
STARTLE_DD = {"BACK": [6.0, -14.0, -10.0], "NECK": [7.0, 0, 0], "RT_SHOULDER": [13.6, 11.4, 5.4], "RT_ELBOW": [0.3, 44.2, -4.7], "RT_WRIST": [20.3, 10.5, 6.6], "LF_SHOULDER": [18.3, 37.0, -40.2], "LF_ELBOW": [0.5, -10.7, -10.1], "LF_WRIST": [-18.8, -5.8, -4.2], "RT_HIP": [20.9, -7.1, 8.4], "LF_HIP": [-39.2, -17.0, -0.5], "RT_KNEE": [0.7, 7.7, 0.0], "LF_KNEE": [0.8, 19.3, -0.2], "RT_ANKLE": [13.4, 12.0, -9.4], "LF_ANKLE": [7.8, -20.5, 8.0]}
K1_DD = {"RT_SHOULDER": [1.5, 11.6, -42.4], "RT_KNEE": [6.4, 83.3, 12.6], "BACK": [1.8, 18.7, 12.4], "RT_ELBOW": [-0.7, 56.9, 14.7], "LF_ANKLE": [4.6, -17.4, 7.2], "LF_KNEE": [-18.3, -109.9, 29.9], "RT_ANKLE": [9.2, 18.1, -6.8], "LF_WRIST": [-13.2, -4.1, -2.9], "RT_HIP": [0.5, -71.6, -28.4], "NECK": [-2.2, -11.4, 19.4], "LF_ELBOW": [0.5, 32.7, -14.5], "LF_SHOULDER": [6.5, 67.8, -70.9], "RT_WRIST": [14.2, 7.3, 4.6], "LF_HIP": [40.5, 59.9, 60.0]}
K1_BASE_U16 = [63786, 11663, 11413]
K1_ROOT = (0.0, 823.9, 118.8)
K2_DD = {"RT_SHOULDER": [23.8, -1.0, -33.2], "RT_KNEE": [6.4, 97.9, 60.0], "BACK": [25.9, -21.3, 3.2], "RT_ELBOW": [0.3, 21.6, 1.1], "LF_ANKLE": [1.4, -14.3, 6.3], "LF_KNEE": [-29.2, -101.4, -1.1], "RT_ANKLE": [5.0, 24.2, -4.3], "LF_WRIST": [-7.5, -2.3, -1.7], "RT_HIP": [2.2, -107.3, -18.3], "NECK": [9.8, -3.5, 10.5], "LF_ELBOW": [0.3, 10.1, -24.0], "LF_SHOULDER": [1.2, -18.0, -15.2], "RT_WRIST": [8.1, 4.2, 2.6], "LF_HIP": [27.3, 123.6, 8.1]}
K2_BASE_U16 = [64983, 1257, 6436]
K2_ROOT = (0.0, 873.8, 237.6)
K3_DD = {"RT_SHOULDER": [18.5, -9.6, -28.2], "RT_KNEE": [13.5, 88.0, 38.3], "BACK": [47.7, -5.3, 9.2], "RT_ELBOW": [0.4, -24.8, 7.9], "LF_ANKLE": [-1.2, -11.7, 5.6], "LF_KNEE": [-46.4, -86.8, 15.2], "RT_ANKLE": [1.5, 29.3, -2.2], "LF_WRIST": [-2.8, -0.9, -0.6], "RT_HIP": [23.6, -82.0, -24.9], "NECK": [5.4, 0.5, 0.2], "LF_ELBOW": [0.2, 20.0, -28.8], "LF_SHOULDER": [-12.8, -23.0, -18.9], "RT_WRIST": [3.0, 1.6, 1.0], "LF_HIP": [-52.0, 72.3, -25.1]}
K3_BASE_U16 = [63762, 63380, 1119]
K3_ROOT = (0.0, 821.2, 336.6)

_PER = None


def per_parts():
    global _PER
    if _PER is None:
        from footplant import load_part_vertices
        _PER = load_part_vertices(REPO / "assets/obseg/chr/oliveguard/Model.c")
    return _PER


def _idle_and_bones(repo: Path | None = None):
    root = repo or REPO
    bones = load_guard_skeleton(root / "assets/obseg/chr/oliveguard/Model.c")
    idle = load_stocks("idle")["idle"]
    return idle, bones


def _rot_of_u16(e):
    from anim_fk import u16_to_rad
    return np.array(mat_pos_rxyz((0, 0, 0), [u16_to_rad(v) for v in e]))[:3, :3]


def _u16_of_rot(Rt, guess=None):
    from scipy.optimize import least_squares
    best = None
    starts = [guess] if guess is not None else []
    starts += [(0, 0, 0), (math.pi, 0, 0), (0, math.pi, 0), (0, 0, math.pi), (1, 1, 1), (-1, 1, -1)]
    for g in starts:
        r = least_squares(lambda e: (np.array(mat_pos_rxyz((0, 0, 0), e))[:3, :3] - Rt).ravel(),
                          np.array(g, float))
        if best is None or r.cost < best.cost:
            best = r
        if best.cost < 1e-12:
            break
    return [rad_to_u16(a) for a in best.x], best.x


def _slerp(Ra, Rb, t):
    from scipy.spatial.transform import Rotation, Slerp
    s = Slerp([0.0, 1.0], Rotation.from_matrix(np.stack([Ra.T, Rb.T])))
    return s([t]).as_matrix()[0].T


def _ease(name, t):
    if name == "linear":
        return t
    if name == "ease_in":
        return t * t
    if name == "ease_out":
        return 1.0 - (1.0 - t) ** 2
    return t * t * (3.0 - 2.0 * t)


def build_keys(idle_frame, keys):
    """keys: (f, ddeg, (x, y, z), R_base, ease). Joint offsets and root lerp
    with the arriving key's ease; BASE slerps between the keys' rotations."""
    frames = []
    guess = None
    for k in range(len(keys) - 1):
        fa, da, ra, Ra, _ea = keys[k]
        fb, db, rb, Rb, eb = keys[k + 1]
        for f in range(fa, fb + (1 if k == len(keys) - 2 else 0)):
            t = _ease(eb, (f - fa) / float(fb - fa))
            names = set(da) | set(db)
            dd = {n: [da.get(n, [0, 0, 0])[i] * (1 - t) + db.get(n, [0, 0, 0])[i] * t for i in range(3)]
                  for n in names if n != "BASE"}
            r = [ra[i] * (1 - t) + rb[i] * t for i in range(3)]
            fr = pose_from_key(idle_frame, {"ddeg": dd, "root": {"x": r[0], "y": r[1], "z": r[2]},
                                            "root_yaw_deg": 0})
            u16, guess = _u16_of_rot(_slerp(Ra, Rb, t), guess)
            fr["joints"][1] = u16
            fr["yaw_deg"] = 0.0
            frames.append(fr)
    return frames


def wmats(bones, fr):
    """World joint matrices with the full root (X/Y/Z and yaw)."""
    from anim_fk import frame_eulers, frame_root, mat_mul, mat_pos_ry
    pos, yaw = frame_root(fr)
    eul = frame_eulers(fr)
    mats = {0: mat_pos_ry(pos, yaw)}
    for b in bones:
        mats[b["jid"]] = mat_mul(mats[b["parent"]], mat_pos_rxyz(b["origin"], eul[b["jid"]]))
    return {j: np.array(m, float) for j, m in mats.items()}


def world_verts(bones, fr):
    per = per_parts()
    m = wmats(bones, fr)
    return {j: np.array(V, float) @ m[j][:3, :3] + m[j][3, :3] for j, V in per.items()}


def in_bunk_xz(V, pad=0.0):
    return (np.abs(V[:, 0]) <= HALF_L + pad) & (np.abs(V[:, 2]) <= HALF_W + pad)


def platform_need(bones, fr) -> float:
    """Raw Y the mesh is inside the lower platform (surface 593, underside 371)."""
    need = 0.0
    for V in world_verts(bones, fr).values():
        sel = V[in_bunk_xz(V) & (V[:, 1] < SURF_Y) & (V[:, 1] > PLAT_Y0 - 1.0)]
        if len(sel):
            need = max(need, SURF_Y - float(sel[:, 1].min()))
    return need


def head_over(bones, fr) -> float:
    """Highest mesh vertex under the upper bunk footprint (raw Y)."""
    hi = -1e9
    for V in world_verts(bones, fr).values():
        sel = V[in_bunk_xz(V)]
        if len(sel):
            hi = max(hi, float(sel[:, 1].max()))
    return hi


def _lift(frames, need, ease=6):
    n = len(frames)
    for f in range(n):
        lift = 0.0
        for g in range(max(0, f - ease), min(n, f + ease + 1)):
            w = 1.0 - abs(f - g) / (ease + 1.0)
            lift = max(lift, need[g] * w * w * (3.0 - 2.0 * w))
        if lift > 0.0:
            frames[f]["root"][1] = u16_wrap(s16(frames[f]["root"][1]) + int(math.ceil(lift)))


def fit_bunk(frames, bones, protect=()):
    """Nothing inside the mattress platform; nothing into the upper bunk
    (extra forward BACK/NECK bend, eased)."""
    for _it in range(6):
        need = [0.0 if i in protect else platform_need(bones, fr) for i, fr in enumerate(frames)]
        if max(need) <= 0.5:
            break
        _lift(frames, [v + 2.0 if v > 0.5 else 0.0 for v in need])
    for _it in range(12):
        over = [0.0 if i in protect else max(0.0, head_over(bones, fr) - (UNDER_Y - HEAD_MARGIN))
                for i, fr in enumerate(frames)]
        if max(over) <= 0.5:
            break
        n = len(frames)
        for f in range(n):
            amt = 0.0
            for g in range(max(0, f - 5), min(n, f + 6)):
                w = 1.0 - abs(f - g) / 6.0
                amt = max(amt, over[g] * w)
            if amt > 0.0:
                deg = min(6.0, amt / 15.0 + 0.5)
                for j, k in ((2, 0.7), (3, 0.3)):
                    fr = frames[f]
                    fr["joints"][j][0] = add_angle_u16(fr["joints"][j][0], math.radians(deg * k))


def apply_heading(frames, yaws):
    """Same world pose, expressed with chr heading `yaw` (deg): BASE =
    R_world @ Ry(yaw)^T, root yaw = yaw. Lying, the chr faces the foot end
    (heading +90 in the authoring frame) so the BASE eulers stay far from
    their gimbal (pitch 90) and the get-up turns the chr, not the pelvis."""
    from anim_fk import mat_pos_ry
    for fr, yaw in zip(frames, yaws):
        Rw = _rot_of_u16(fr["joints"][1])
        Ry = np.array(mat_pos_ry((0, 0, 0), math.radians(yaw)))[:3, :3]
        fr["joints"][1] = _u16_of_rot(Rw @ Ry.T)[0]
        fr["root"][3] = rad_to_u16(math.radians(yaw))
        fr["yaw_deg"] = float(yaw)
    return frames


def heading_schedule(name, n):
    """Authoring-frame heading per frame: +90 lying (facing the feet), 0 on
    the edge perch and after (facing the stand-up side)."""
    if name == "guard_bunk_lie":
        return [LIE_HEADING] * n
    out = []
    for f in range(n):
        if f <= TRACK_F0:
            out.append(LIE_HEADING)
        elif f >= TRACK_F0 + TRACK_N:
            out.append(0.0)
        else:
            t = (f - TRACK_F0) / float(TRACK_N)
            out.append(LIE_HEADING * (1.0 - t * t * (3.0 - 2.0 * t)))
    return out


def euler_continuity(frames, loop=False):
    """Pick, per joint and frame, the euler triple (a, b, c) or its twin
    (a + 180, 180 - b, c + 180) closest to the previous frame: same rotation,
    no 180 deg component flips between stored frames (the engine lerps the
    components between frames)."""
    def dist(a, b):
        return sum(min((x - y) % 65536, (y - x) % 65536) for x, y in zip(a, b))
    for i in range(1, len(frames)):
        prev, cur = frames[i - 1], frames[i]
        for j in range(1, 16):
            e = cur["joints"][j]
            twin = [(e[0] + 32768) % 65536, (32768 - e[1]) % 65536, (e[2] + 32768) % 65536]
            if dist(twin, prev["joints"][j]) < dist(e, prev["joints"][j]):
                cur["joints"][j] = twin
    return frames


def _lock_feet(frames, bones, a_from, a_to, f0, f1, lift=25.0):
    import gen_rest
    gen_rest._lock_feet(frames, bones, a_from, a_to, f0, f1, lift)


def _copy(fr):
    out = {"root": list(fr["root"]), "joints": [list(j) for j in fr["joints"]]}
    if "yaw_deg" in fr:
        out["yaw_deg"] = float(fr["yaw_deg"])
    return out


def _bases(idle_frame):
    return _rot_of_u16(LIE_BASE_U16), _rot_of_u16(idle_frame["joints"][1])


def _add(base, delta):
    out = {k: list(v) for k, v in base.items()}
    for n, t in delta.items():
        c = out.get(n, [0.0, 0.0, 0.0])
        out[n] = [c[i] + t[i] for i in range(3)]
    return out


LIE_ROOT = (0.0, LIE_ROOT_Y, 0.0)


def build_bunk_lie(idle_frame, bones):
    """Sleeping loop: slow breathing, one head roll, a leg shift."""
    bl, bi = _bases(idle_frame)
    L = LIE_DD
    keys = [
        (0, L, LIE_ROOT, bl, "ease_in_out"),
        # breath in: chest and shoulders rise a little (BACK flex lifts the chest)
        (30, _add(L, {"BACK": [1.2, 0, 0], "RT_SHOULDER": [0, 0, -2], "LF_SHOULDER": [0, 0, 2]}),
         LIE_ROOT, bl, "ease_in_out"),
        (60, L, LIE_ROOT, bl, "ease_in_out"),
        # head rolls toward the wall side, chin lifted so it stays on the mattress
        (84, _add(L, {"NECK": [0.6, 9.0, -4.0], "BACK": [0.5, 0, 0]}), LIE_ROOT, bl, "ease_in_out"),
        (112, _add(L, {"NECK": [0.8, 10.0, -4.0], "BACK": [0.6, 0, 0], "LF_ANKLE": [0, 0, 8],
                       "RT_ANKLE": [0, 0, -6]}), LIE_ROOT, bl, "ease_in_out"),
        (140, _add(L, {"NECK": [1.0, 3.0, -1.0], "BACK": [0.4, 0, 0]}), LIE_ROOT, bl, "ease_in_out"),
        (160, L, LIE_ROOT, bl, "ease_in_out"),
    ]
    frames = build_keys(idle_frame, keys)
    frames[-1] = _copy(frames[0])
    return frames


PERCH_F = 66  # first frame on the edge perch (21 startle + 40 track + 6 settle - 1)
TRACK_F0 = 20  # last startle frame; the solved sit-up track is f21..f60
TRACK_N = 40
LIE_HEADING = 90.0


SETTLE_N = 6  # frames after the solved track that finish the blend onto the perch
BLEND_N = 22  # crossfade window (track tail + settle) onto the edge perch


def _track_frames(idle_frame, startle, edge, sigma=2.0, pad=6):
    """Sit-up track solved offline per frame (solve_keys.py wake), finished
    by a crossfade onto the edge perch and smoothed in time. Everything is
    done per joint on rotations (quaternions), never on euler components:
    hips and shoulders sit near euler gimbal here, so component blends would
    whip. Returns the track plus SETTLE_N settle frames."""
    import json
    from scipy.ndimage import gaussian_filter1d
    from scipy.spatial.transform import Rotation
    track = json.loads((HERE / "bunk_wake_track.json").read_text())
    raw = []
    for t in track:
        r = t["root"]
        fr = pose_from_key(idle_frame, {"ddeg": t["dd"], "root": {"x": r[0], "y": r[1], "z": r[2]},
                                        "root_yaw_deg": 0})
        fr["joints"][1] = list(t["base"])
        raw.append(fr)
    raw += [_copy(raw[-1]) for _ in range(SETTLE_N)]
    n = len(raw)
    nj = len(edge["joints"])
    seq = [startle] * pad + raw + [edge] * pad
    m = len(seq)
    wts = np.zeros(m)
    for k in range(n):
        u = (k - (n - BLEND_N)) / float(BLEND_N - 1)
        wts[pad + k] = _ease("ease_in_out", min(max(u, 0.0), 1.0))
    wts[pad + n:] = 1.0
    out = [_copy(f) for f in raw]
    for j in range(1, nj):
        Ra = [_rot_of_u16(f["joints"][j]) for f in seq]
        Re = _rot_of_u16(edge["joints"][j])
        Rs = [_slerp(Ra[k], Re, wts[k]) if 0 < wts[k] < 1 else (Re if wts[k] >= 1 else Ra[k])
              for k in range(m)]
        Q = Rotation.from_matrix(np.stack([r.T for r in Rs])).as_quat()
        for i in range(1, m):
            if Q[i] @ Q[i - 1] < 0:
                Q[i] = -Q[i]
        Q = gaussian_filter1d(Q, sigma, axis=0, mode="nearest")
        Q /= np.linalg.norm(Q, axis=1, keepdims=True)
        guess = None
        from anim_fk import u16_to_rad
        guess = [u16_to_rad(v) for v in startle["joints"][j]]
        for k in range(n):
            u16, guess = _u16_of_rot(Rotation.from_quat(Q[pad + k]).as_matrix().T, guess)
            out[k]["joints"][j] = u16
    P = np.array([[s16(v) for v in f["root"][:3]] for f in seq], float)
    Pe = P[-1]
    P = P * (1 - wts[:, None]) + Pe[None, :] * wts[:, None]
    P = gaussian_filter1d(P, sigma, axis=0, mode="nearest")
    for k in range(n):
        for c in range(3):
            out[k]["root"][c] = u16_wrap(int(round(P[pad + k][c])))
        out[k]["yaw_deg"] = 0.0
    return out


def build_bunk_wake(idle_frame, bones, lie0):
    """Startle, sit up hunched under the upper bunk while turning to the
    +Z edge, legs over the edge, perch bent forward, stand on the pad."""
    from gen_death_common import lerp_frame
    bl, bi = _bases(idle_frame)
    E = EDGE_DD
    rise = _add(E, {"BACK": [-8.0, 0, 0], "NECK": [-4.0, 0, 0]})
    up = {"BACK": [12.0, 0, 0], "NECK": [-4.0, 0, 0], "RT_HIP": [10, -10, 0], "LF_HIP": [-10, 10, 0],
          "RT_KNEE": [0, 14, 0], "LF_KNEE": [0, -14, 0]}
    ex, ey, ez = EDGE_ROOT
    st_root = (0.0, LIE_ROOT_Y, 0.0)
    head = build_keys(idle_frame, [
        (0, LIE_DD, LIE_ROOT, bl, "ease_in_out"),
        # startle: head comes up off the mattress, right arm drops to the side
        (8, _add(LIE_DD, {"NECK": [STARTLE_DD["NECK"][i] - LIE_DD["NECK"][i] for i in range(3)]}),
         st_root, bl, "ease_out"),
        (20, STARTLE_DD, st_root, bl, "ease_in_out"),
    ])
    head[0] = _copy(lie0)
    # f15..54: sit up turning toward the edge (head kept under the upper
    # bunk), knees drawn up, legs over the edge, hands push beside the hips
    # f21..66: crossfade from the solved track onto the edge perch, bent forward
    edge = pose_from_key(idle_frame, {"ddeg": E, "root": {"x": ex, "y": ey, "z": ez}, "root_yaw_deg": 0})
    edge["joints"][1] = _u16_of_rot(bi)[0]
    track = _track_frames(idle_frame, head[-1], edge)
    settle = []
    # f60..92: push up off the edge onto the feet, step out to the stand-up pad
    p = PERCH_F
    tail = build_keys(idle_frame, [
        (p, E, EDGE_ROOT, bi, "linear"),
        (p + 4, E, EDGE_ROOT, bi, "linear"),
        (p + 14, rise, (0.0, ey + 40, ez + 90), bi, "ease_in"),
        (p + 26, up, (0.0, 1010.0, STANDUP_Z - 70), bi, "ease_in_out"),
        (p + 36, {}, (0.0, IDLE_ROOT_Y, STANDUP_Z), bi, "ease_out"),
    ])
    frames = head + track + settle + tail[1:]
    assert len(head) + len(track) + len(settle) == PERCH_F + 1
    idle_end = pose_from_key(idle_frame, {"ddeg": {}, "root": {"x": 0, "y": IDLE_ROOT_Y, "z": STANDUP_Z},
                                          "root_yaw_deg": 0})
    # feet planted from the perch through the stand, one shuffle step
    sub = frames[PERCH_F:]
    _lock_feet(sub, bones, _copy(frames[PERCH_F]), idle_end, 12, 32)
    fit_bunk(frames, bones, protect={0})
    frames = frames + [_copy(idle_end) for _ in range(12)]
    return frames


SPECS = {
    "guard_bunk_lie": {
        "symbol": "port_anim_guard_bunk_lie",
        "init_fn": "portAnimGuardBunkLieInit",
        "out": "port_anim_guard_bunk_lie.c",
        "looping": True,
        "comment": (
            "Looping sleep on a Bunker 3 lower bunk (lying surface 59.3 cm): on the back, "
            "head toward local -X, feet +X, slow breathing, a head roll, a leg shift. "
            "Chr ground = the floor, root X/Z on the bunk pad, facing the stand-up side "
            "(+Z). Root Y 700 raw; the body mesh rests on the 593 raw surface."
        ),
    },
    "guard_bunk_wake": {
        "symbol": "port_anim_guard_bunk_wake",
        "init_fn": "portAnimGuardBunkWakeInit",
        "out": "port_anim_guard_bunk_wake.c",
        "looping": False,
        "comment": (
            "One-shot startled get-up from guard_bunk_lie frame 0: sits up bent under the "
            "upper bunk (underside 148.3 cm), swings the legs over the +Z edge, perches "
            "leaning forward, stands and ends in stock idle on the stand-up pad (root "
            "+Z 964 raw = 96.4 cm, X 0). Frame 0 is a zero step; the last 12 frames hold."
        ),
    },
}

# check_stored floor (Y 0 = the K1 floor) and the bunk boxes for the
# stored-data furniture test and the preview (raw, local frame).
FLOOR = {name: 0.0 for name in SPECS}
FURNITURE = [
    (-HALF_L, HALF_L, PLAT_Y0, SURF_Y, -HALF_W, HALF_W),     # lower bunk platform
    (-HALF_L, HALF_L, UNDER_Y, UPPER_Y1, -HALF_W, HALF_W),   # upper bunk
]


def build_all(idle_frame, bones):
    lie = build_bunk_lie(idle_frame, bones)
    wake = build_bunk_wake(idle_frame, bones, lie[0])
    return {"guard_bunk_lie": lie, "guard_bunk_wake": wake}


_CACHE: dict = {}


def build_named(name: str, repo: Path | None = None):
    if name not in SPECS:
        raise KeyError(name)
    idle, bones = _idle_and_bones(repo)
    if "all" not in _CACHE:
        built = build_all(idle["frames_data"][0], bones)
        built = {n: euler_continuity(apply_heading(plant_floor(f), heading_schedule(n, len(f))))
                 for n, f in built.items()}
        for n, f in built.items():
            if SPECS[n]["looping"]:
                f[-1] = _copy(f[0])
        _CACHE["all"] = built
    frames = [_copy(f) for f in _CACHE["all"][name]]
    return SPECS[name], frames, SPECS[name]["looping"], idle, bones


def emitted_frames(name: str, repo: Path | None = None) -> list[dict]:
    from root_motion import authored_to_deltas
    _spec, authored, looping, _idle, _bones = build_named(name, repo)
    return authored_to_deltas(authored, looping=looping)


def emit_one(name: str, repo: Path | None = None) -> dict:
    spec, authored, looping, idle, bones = build_named(name, repo)
    info = emit_c_anim(
        out_c=PORT_SRC / spec["out"],
        script="port/tools/anim_bunk/gen_bunk.py",
        comment=spec["comment"],
        symbol=spec["symbol"],
        init_fn=spec["init_fn"],
        frames=emitted_frames(name, repo),
        stock=idle,
        root_space="engine",
    )
    info["name"] = name
    return info


def main() -> int:
    for name in sys.argv[1:] or list(SPECS):
        info = emit_one(name)
        print(f"wrote {name}: frames={info['frames']} thud={info['thud']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
