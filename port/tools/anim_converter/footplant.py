#!/usr/bin/env python3
"""v25.1: keep the feet of keyed deaths out of the floor (mesh, not joints).

keyanim's floor pins and check_plausible only look at joint ORIGINS
(FLOOR_Y = 70 on the ankle joint). The foot mesh hangs up to ~25 cm below
the ankle when the foot points down (kneeling, lying on the back with the
toes down), so in the game the shoes and shins sank 5-15 cm into the floor
(golden headshot 6.7 cm at frame 48; stock deaths stay within ~3 cm).

plant_feet() turns only the ankle joints (14/15, leaf joints: nothing else
moves, root X/Y/Z/yaw untouched) by the smallest angle that brings the
lowest foot vertex of the oliveguard mesh back to FOOT_TOL, with one axis
per foot and animation, and eases the correction in and out over a few
frames so the foot does not pop."""
from __future__ import annotations

import math
import re
from pathlib import Path

from anim_fk import mat_mul, mat_pos_rxyz, mat_pos_ry, frame_eulers, s16, rad_to_u16, u16_to_rad

# v25.1: only the golden headshot (Rudi's report). The other keyed deaths
# dip 5-15 cm too, but a one-axis ankle turn does not fix all of them
# cleanly; their ankle keys go back to the Animation Bot (see
# check_plausible's foot table).
PLANT_ANIMS = ("death_golden_headshot",)
# v25fix: with the pelvis stored as authored every keyed anim is planted
# (plant_feet_full below); the golden headshot keeps the one-axis pass first.
ONE_AXIS_ANIMS = PLANT_ANIMS
PLANT_ANIMS = (
    "death_arm_spindown", "death_back_stumble", "death_bond_clutch_knees", "death_bond_side_spin",
    "death_bond_wall_slide", "death_choke_wild", "death_double_tap", "death_expl_fwd_knock",
    "death_expl_side_roll", "death_expl_tumble_back", "death_golden_headshot", "death_gut_fold",
    "death_hand_to_heart", "death_knee_struggle", "death_leg_kick", "death_neck_spin_face",
    "death_shoulder_throw", "death_sit_down", "death_sit_slide", "death_stagger_steps",
    "death_throat_clutch",
    "guard_check_watch", "guard_flinch_chest", "guard_flinch_leg", "guard_look_around",
    "guard_scratch_bored", "guard_stretch",
)
FOOT_TOL = -20.0      # model units (0.1 = 2 cm in the game): stock deaths' typical foot dip
FEET = (14, 15)
MAX_DEG = 80
EASE_FRAMES = 5


def load_part_vertices(model_c: Path) -> dict[int, list[tuple[int, int, int]]]:
    """Vertices of every display list, keyed by the joint of its group."""
    m = model_c.read_text()
    grp = {g.group(1): int(g.group(2), 16) for g in re.finditer(
        r"ModelRoData_GroupRecord (GroupRecord_\w+)\s*=\s*\{.*?(0x[0-9A-Fa-f]+),\s*//JointID", m, re.S)}
    nodes = {}
    for n in re.finditer(r"ModelNode (ModelNode_\w+) = \{([^}]+)\};", m):
        p = [x.strip() for x in n.group(2).split(",")]
        nodes[n.group(1)] = (p[1].lstrip("&"), None if p[2] == "NULL" else p[2].lstrip("&"))
    dlv = {d.group(1): d.group(2) for d in re.finditer(
        r"DisplayList_CollisionRecord (DLCollisionRecord_\w+)\s*=\s*\{.*?\n\s*(Vertex_0x\w+),", m, re.S)}
    vtx = {v.group(1): [tuple(int(a) for a in t) for t in re.findall(
        r"\{\s*\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\}", v.group(2))]
        for v in re.finditer(r"Vertex (Vertex_0x\w+)\[\w+\]\s*=\s*\{(.*?)\n\};", m, re.S)}
    per: dict[int, list] = {}
    for _n, (data, parent) in nodes.items():
        if data in dlv:
            q = parent
            while q and not nodes[q][0].startswith("GroupRecord"):
                q = nodes[q][1]
            if q:
                per.setdefault(grp[nodes[q][0]], []).extend(vtx[dlv[data]])
    return per


def joint_mats(bones, fr, eul=None):
    """Joint matrices of a pose frame; X/Z/yaw do not change heights, so the
    root is placed at (0, rootY, 0) with heading 0."""
    eul = eul or frame_eulers(fr)
    mats = {0: mat_pos_ry((0.0, float(s16(fr["root"][1])), 0.0), 0.0)}
    for b in bones:
        mats[b["jid"]] = mat_mul(mats[b["parent"]], mat_pos_rxyz(b["origin"], eul[b["jid"]]))
    return mats


def _low(m, verts) -> float:
    return min(m[0][1] * x + m[1][1] * y + m[2][1] * z + m[3][1] for x, y, z in verts)


def mesh_lowest(bones, fr, per, joints=None) -> tuple[float, int]:
    mats = joint_mats(bones, fr)
    best = (1e9, 0)
    for j, vs in per.items():
        if joints is not None and j not in joints:
            continue
        lo = _low(mats[j], vs)
        if lo < best[0]:
            best = (lo, j)
    return best


def _foot_low(bones_by, parent_m, jid, rot, verts) -> float:
    return _low(mat_mul(parent_m, mat_pos_rxyz(bones_by[jid]["origin"], rot)), verts)


def _need(bones_by, pm, jid, rot, verts, axis) -> tuple[float, float]:
    """Smallest signed offset (rad) on `axis` that lifts the foot to
    FOOT_TOL; (offset, resulting low). Falls back to the best reachable."""
    base = _foot_low(bones_by, pm, jid, rot, verts)
    if base >= FOOT_TOL:
        return 0.0, base
    best = (0.0, base)
    for d in range(1, MAX_DEG + 1):
        for sgn in (1, -1):
            r = list(rot)
            r[axis] += sgn * math.radians(d)
            lo = _foot_low(bones_by, pm, jid, r, verts)
            if lo >= FOOT_TOL:
                return sgn * math.radians(d), lo
            if lo > best[1]:
                best = (sgn * math.radians(d), lo)
    return best


def plant_feet(frames: list[dict], bones, per) -> list[dict]:
    bones_by = {b["jid"]: b for b in bones}
    out = [dict(f, root=list(f["root"]), joints={k: list(v) for k, v in f["joints"].items()}
                if isinstance(f["joints"], dict) else [list(v) for v in f["joints"]]) for f in frames]
    for jid in FEET:
        verts = per.get(jid)
        if not verts:
            continue
        used = set()
        for _pass in range(1):
            if not _plant_one(out, bones, bones_by, jid, verts, used):
                break
    return out


def _plant_one(out, bones, bones_by, jid, verts, used) -> bool:
    """One axis pass on one foot; False when nothing is left to fix."""
    if True:
        ctx = []
        for fr in out:
            eul = frame_eulers(fr)
            mats = joint_mats(bones, fr, eul)
            ctx.append((mats[bones_by[jid]["parent"]], list(eul[jid])))
        if all(_foot_low(bones_by, pm, jid, rot, verts) >= FOOT_TOL - 0.5 for pm, rot in ctx):
            return False
        # one axis per foot and animation: the one with the smallest total turn
        plans = []
        for axis in range(3):
            if axis in used:
                continue
            offs = [_need(bones_by, pm, jid, rot, verts, axis) for pm, rot in ctx]
            worst = min(lo for _o, lo in offs)
            plans.append((worst < FOOT_TOL - 0.5, sum(abs(o) for o, _l in offs), axis, offs))
        plans.sort(key=lambda p: (p[0], p[1]))
        if not plans:
            return False
        _bad, _tot, axis, offs = plans[0]
        used.add(axis)
        raw = [o for o, _l in offs]
        n = len(raw)
        # ease in/out: each frame takes the strongest nearby need, weighted
        sm = []
        for f in range(n):
            pick = 0.0
            for g in range(max(0, f - EASE_FRAMES), min(n, f + EASE_FRAMES + 1)):
                w = 1.0 - abs(f - g) / (EASE_FRAMES + 1.0)
                w = w * w * (3.0 - 2.0 * w)
                if abs(raw[g]) * w > abs(pick):
                    pick = raw[g] * w
            sm.append(pick)
        for f, fr in enumerate(out):
            if sm[f] == 0.0:
                continue
            e = fr["joints"][jid]
            # re-check after smoothing: never less than this frame's own need
            pm, rot = ctx[f]
            off = sm[f]
            r = list(rot)
            r[axis] += off
            if _foot_low(bones_by, pm, jid, r, verts) < FOOT_TOL and abs(raw[f]) > abs(off):
                off = raw[f]
            e[axis] = rad_to_u16(u16_to_rad(e[axis]) + off)
        return True


# ---- v25fix (Animation Bot): full ankle plant for every keyed anim ---------
#
# With the BASE channel fixed (anim v25fix A) the stored pelvis is the
# authored one, so the keyed deaths now lie where they were authored - and
# their feet dip 5-15 cm into the floor (check_plausible's WARN table). A
# single ankle axis does not lift all of them, so after plant_feet() a
# second pass searches each frame's smallest ankle turn on one or two axes
# (2 deg grid, <= 90 deg, nearest to the previous frame's turn so the foot
# does not flip), eases it in/out like plant_feet, and measures on the
# angles as stored (12-bit, truncated) so the C data itself passes.
# Only the two ankle joints (leaves) change: root and every other joint stay.

FULL_TARGET = FOOT_TOL + 1.5   # lift to here (quantization headroom)
FULL_TRIGGER = FOOT_TOL + 0.5  # frames below this (as stored) get the pass
FULL_STEP_DEG = 2
FULL_MAX_DEG = 90


def _np_grid():
    import numpy as np
    r = np.radians(np.arange(-FULL_MAX_DEG, FULL_MAX_DEG + 1, FULL_STEP_DEG, dtype=float))
    z = np.zeros_like(r)
    combos = [np.stack([r, z, z], 1), np.stack([z, r, z], 1), np.stack([z, z, r], 1)]
    a, b = np.meshgrid(r, r, indexing="ij")
    a, b = a.ravel(), b.ravel()
    zz = np.zeros_like(a)
    combos += [np.stack([a, b, zz], 1), np.stack([a, zz, b], 1), np.stack([zz, a, b], 1)]
    g = np.unique(np.concatenate(combos), axis=0)
    return g


def _np_low(pm, origin, rots, verts):
    """Lowest world Y of `verts` for many local rotations (N,3) at once;
    same math as mat_mul(pm, mat_pos_rxyz(origin, rot)) + _low()."""
    import numpy as np
    ax, ay, az = rots[:, 0], rots[:, 1], rots[:, 2]
    cx, sx, cy, sy, cz, sz = np.cos(ax), np.sin(ax), np.cos(ay), np.sin(ay), np.cos(az), np.sin(az)
    r0 = np.stack([cy * cz, cy * sz, -sy], 1)
    r1 = np.stack([sx * cz * sy - cx * sz, sx * sz * sy + cx * cz, sx * cy], 1)
    r2 = np.stack([cx * cz * sy + sx * sz, cx * sz * sy - sx * cz, cx * cy], 1)
    p = np.array([pm[0][1], pm[1][1], pm[2][1]], dtype=float)
    c0, c1, c2 = r0 @ p, r1 @ p, r2 @ p
    t = float(np.dot(np.asarray(origin, dtype=float), p) + pm[3][1])
    v = np.asarray(verts, dtype=float)
    ys = np.outer(c0, v[:, 0]) + np.outer(c1, v[:, 1]) + np.outer(c2, v[:, 2]) + t
    return ys.min(1)


def _quant(u16: int, width: int) -> int:
    return (int(u16) & 0xFFFF) & ((0xFFFF << (16 - width)) & 0xFFFF)


def _stored_rot(e, width):
    return [u16_to_rad(_quant(v, width)) for v in e]


def plant_feet_full(frames: list[dict], bones, per, width: int = 12) -> list[dict]:
    import numpy as np
    bones_by = {b["jid"]: b for b in bones}
    out = [dict(f, root=list(f["root"]), joints=[list(v) for v in f["joints"]]) for f in frames]
    grid = _np_grid()
    gnorm = np.linalg.norm(grid, axis=1)
    for jid in FEET:
        verts = per.get(jid)
        if not verts:
            continue
        origin = bones_by[jid]["origin"]
        pms, rots = [], []
        for fr in out:
            q = dict(fr, joints=[[_quant(v, width) for v in j] for j in fr["joints"]])
            pms.append(joint_mats(bones, q)[bones_by[jid]["parent"]])
            rots.append(np.array(_stored_rot(fr["joints"][jid], width)))
        need = []
        prev = np.zeros(3)
        for pm, rot in zip(pms, rots):
            lo = _np_low(pm, origin, rot[None, :], verts)[0]
            if lo >= FULL_TRIGGER:
                need.append(np.zeros(3))
                prev = np.zeros(3)
                continue
            lows = _np_low(pm, origin, rot[None, :] + grid, verts)
            ok = lows >= FULL_TARGET
            if ok.any():
                cost = gnorm + 0.5 * np.linalg.norm(grid - prev, axis=1)
                cost[~ok] = np.inf
                d = grid[int(np.argmin(cost))]
            else:
                d = grid[int(np.argmax(lows))]
            need.append(d)
            prev = d
        n = len(need)
        for f in range(n):
            pick = np.zeros(3)
            for g in range(max(0, f - EASE_FRAMES), min(n, f + EASE_FRAMES + 1)):
                w = 1.0 - abs(f - g) / (EASE_FRAMES + 1.0)
                w = w * w * (3.0 - 2.0 * w)
                if np.linalg.norm(need[g]) * w > np.linalg.norm(pick):
                    pick = need[g] * w
            if not pick.any():
                continue
            cand = [pick, need[f]]
            e = out[f]["joints"][jid]
            for off in cand:
                newe = [rad_to_u16(u16_to_rad(e[k]) + float(off[k])) for k in range(3)]
                lo = _np_low(pms[f], origin, np.array([_stored_rot(newe, width)]), verts)[0]
                if lo >= FULL_TRIGGER or off is cand[-1]:
                    out[f]["joints"][jid] = newe
                    break
    return out
