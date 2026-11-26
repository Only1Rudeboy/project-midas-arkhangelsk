#!/usr/bin/env python3
"""Author Bunker 3 prisoner guard-skeleton anims.

The Bunker 3 prisoner (O7) uses a guard-skeleton body. If spotted while
fleeing, he is surrounded; these anims cover the surrender and the
execution. General guard anims with getters; never placed on hit-reaction
lists. Same gate as the other extras: 007 || portBunker3Active().

Root motion
-----------
engine units = 0.1 * raw s16 (typical guard scale). 1 engine unit ~= 1 cm.
The stock run cap is 12.6 engine units/frame (126 raw/frame). Frame 0 of
a one-shot is a zero step. X/Z/yaw are authored in absolute space and
converted to engine per-frame deltas at emit time.

GUARD_SURRENDER_KNEEL starts in a stock running-cycle pose (running
frame 18, right-foot support) facing +Z, with forward momentum. It
decelerates over two steps, travels STOP_Z raw (~140 cm) along +Z,
raises both hands, then sinks onto both knees with the hands behind
the head, and holds. Place the fleeing chr so the kneel ends where
the surround should happen; after the one-shot the root is STOP_Z
in front of the start. The kneel loop plays in place on that pose.
DEATH_EXECUTED starts on kneel-loop frame 0 and slumps sideways and
forward onto the floor; a little extra +X/+Z travel is authored.
Do not add a second XZ offset on top of the authored travel.

GUARD_SURRENDER_RESCUE_RUN starts exactly on kneel-loop frame 0,
brings the hands down, looks around, pushes up off the right knee
over a planted left foot and accelerates +Z into a sprint. It ends
pose-matched on stock running frame 18 (right-foot support) with
that frame's root step so the engine run cycle takes over with no
slide or pop. The last frames are not held still.

Foot mesh (toes/heel, not just the ankle joint) stays at or above
the floor tolerance used by v25.1 check_plausible/footplant.py
(FOOT_TOL = -20 raw, about 2 cm). Mid-pose ankle keys are planted
so the shoes do not sink.

Getters (ids 48-51) resolve on 007, and off 007 while
portBunker3Active().
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
CONV = HERE.parent / "anim_converter"
sys.path.insert(0, str(CONV))

from anim_fk import add_angle_u16, fk_frame, load_guard_skeleton, rad_to_u16, s16, u16_to_rad, u16_wrap  # noqa: E402
from gen_death_common import PORT_SRC, copy_frame, ease_in, ease_in_out, ease_out, emit_c_anim, load_stocks, thud_frame  # noqa: E402
from keyanim import lerp_pose, pose_from_key  # noqa: E402
from root_motion import ENGINE_FROM_RAW, STOCK_MAX_ENGINE_STEP  # noqa: E402

REPO = Path(__file__).resolve().parents[3]

IDLE_ROOT_Y = 1083.0
IDLE_ANKLE_Y = 93.0
FLOOR_Y = 70.0

# Upright kneel: both knees and both ankles on the floor, thighs mostly
# vertical, shins going back along -Z. Tuned against the oliveguard FK.
KNEEL_ROOT_Y = 588.0
KNEEL_LEGS = {
    "RT_HIP":  [2.5, -8.5, 3.0],
    "LF_HIP":  [-8.0, 10.0, 4.5],
    "RT_KNEE": [-56.0, 100.0, 43.5],
    "LF_KNEE": [-88.0, -99.5, -0.5],
}
# Hands behind the head, elbows out. Slight fearful hunch, chin almost level.
KNEEL_SPINE = {
    "BACK": [6.0, 0.0, 0.0],
    "NECK": [8.0, 0.0, 0.0],
}
KNEEL_ARMS = {
    "RT_SHOULDER": [-32.0, 12.5, 134.5],
    "LF_SHOULDER": [80.5, -163.5, 31.0],
    "RT_ELBOW":    [-84.0, -100.0, -80.5],
    "LF_ELBOW":    [-188.0, 92.0, 68.0],
}

# Mid "don't shoot" pose: hands raised high and out, not yet behind the head.
HANDS_UP_ARMS = {
    "RT_SHOULDER": [0.0, -90.0, 40.0],
    "LF_SHOULDER": [0.0, -90.0, -40.0],
    "RT_ELBOW":    [0.0, -50.0, 0.0],
    "LF_ELBOW":    [0.0, 50.0, 0.0],
}

# Start at running frame 18 (right-foot support) so the first deceleration
# step plants the left foot, then a short second step plants the right.
RUN_START_INDEX = 18

# Forward stop travel: ~140 cm over two decelerating steps, under the run cap.
STOP_CM = 140.0
STOP_Z = STOP_CM / ENGINE_FROM_RAW  # 1400

# Death slump: a little to the prisoner's right (+X) and forward (+Z).
DEATH_SIDE_X = 280.0   # 28 cm
DEATH_FWD_Z = 420.0    # 42 cm, on top of STOP_Z if played after the kneel
# When the death is played from the kneel (root already at STOP_Z in world),
# authored death starts at z=0 (the kneel loop is in place at whatever
# world position the one-shot left). Do not bake STOP_Z into the death.

# Rescue run handoff: stock running frame 18 is a clear right-foot support
# (right ankle ~144 raw, left ~671) with a step under the run cap
# (dX=4, dZ=112, |dXZ|=112.1 raw / 11.21 engine units). The one-shot
# ends pose-matched on this frame with the same last-frame step so the
# engine run cycle can take over with no slide or pop.
RUN_HANDOFF_INDEX = 18  # right-foot support
RESCUE_PLANT_JOINT = 15  # left ankle planted during the push-off

# Bond's max forward run, from bondview2.c / bondhead.c / initBondDATAdefaults.c:
#   speedforwards is clamped to 1, then multiplied by 1.08 and by speedboost,
#   and speedboost ramps to SPEED_RUN_MAX (1.25). Max scalar = 1.08 * 1.25 = 1.35.
#   The sprint loop is PTR_ANIM_sprinting frames 7..16 (setup 7.5..17.0);
#   sub_GAME_7F0062C0 sums raw Z over those 10 frames (= 1790).
#   speedMultiplier = 1790 * IDO_POINT_ONE / 9.5  (~18.842 eu per anim frame).
#   modelSetAnimSpeed(speed * 0.5), so at max run the gait advances 0.675
#   anim frames per 60 Hz tick. In our authored units (one anim frame, the
#   same 30 fps unit as the 12.6 guard-run cap) Bond's max is:
#       1.35 * 18.842... = 25.4368 engine units/frame.
# The rescue sprint's 2x-cadence peak (exact sums of two stock running
# steps, up to 26.12 eu/frame) is faster than that, then the last frames
# settle onto running[16..18] so the engine run can take over.
BOND_SPEEDFORWARDS_SCALE = 1.08
BOND_SPEED_RUN_MAX = 1.25
BOND_SPRINT_LOOP_SUM_Z = 1790.0
BOND_SPRINT_LOOP_SPAN = 17.0 - 7.5  # 9.5, matches g_BondMoveAnimationSetup[1]
BOND_MAX_RUN_EU_PER_ANIM_FRAME = (
    BOND_SPEEDFORWARDS_SCALE
    * BOND_SPEED_RUN_MAX
    * (BOND_SPRINT_LOOP_SUM_Z * ENGINE_FROM_RAW)
    / BOND_SPRINT_LOOP_SPAN
)


def _merge(*dicts: dict) -> dict:
    out: dict = {}
    for d in dicts:
        out.update(d)
    return out


def _kneel_ddeg(*extra: dict) -> dict:
    return _merge(KNEEL_LEGS, KNEEL_ARMS, KNEEL_SPINE, *extra)


def _key_pose(idle_frame, ddeg: dict, y: float, z: float = 0.0, x: float = 0.0) -> dict:
    return pose_from_key(
        idle_frame,
        {"ddeg": ddeg, "root": {"x": x, "y": float(y), "z": float(z)}, "root_yaw_deg": 0},
    )


def _copy_fr(fr: dict) -> dict:
    out = copy_frame(fr)
    if "yaw_deg" in fr:
        out["yaw_deg"] = float(fr["yaw_deg"])
    else:
        out["yaw_deg"] = 0.0
    return out


def _force_frame(dst: dict, src: dict) -> None:
    dst["root"] = list(src["root"])
    dst["joints"] = [list(j) for j in src["joints"]]
    if "yaw_deg" in src:
        dst["yaw_deg"] = float(src["yaw_deg"])
    else:
        dst["yaw_deg"] = 0.0


def _hold_end(frames: list[dict], n: int = 8) -> list[dict]:
    """Append n held copies of the last pose so the last 8 deltas are zero."""
    if n <= 0 or not frames:
        return frames
    last = frames[-1]
    return list(frames) + [_copy_fr(last) for _ in range(n)]


def _set_root(fr: dict, x: float, y: float, z: float) -> None:
    fr["root"][0] = u16_wrap(int(round(x)))
    fr["root"][1] = u16_wrap(int(round(y)))
    fr["root"][2] = u16_wrap(int(round(z)))
    fr["yaw_deg"] = float(fr.get("yaw_deg", 0.0))
    if len(fr["root"]) > 3:
        # yaw already on the frame
        pass


def _run_pose(run_frames: list[dict], idx: int, z: float, y: float | None = None) -> dict:
    fr = _copy_fr(run_frames[idx % len(run_frames)])
    if y is None:
        y = float(s16(fr["root"][1]))
    _set_root(fr, 0.0, y, z)
    fr["root"][3] = 0
    fr["yaw_deg"] = 0.0
    return fr


def _fill(frames: list, f0: int, f1: int, a: dict, b: dict, ease=ease_in_out) -> None:
    span = max(1, f1 - f0)
    for f in range(f0, f1 + 1):
        t = (f - f0) / span
        t = ease(t)
        frames[f] = lerp_pose(a, b, t)


def _apply_stop_z(frames: list[dict], z_end: float = STOP_Z, v0: float = 118.0, n_travel: int = 24) -> None:
    """Overwrite authored Z with a capped deceleration curve.

    Frame 0 stays at 0 (zero step). Frames 1..n_travel ease from v0 raw/frame
    down to 0, scaled so the last travel frame lands on z_end. Later frames
    hold z_end. v0 is under the 126 raw run cap; scaling is ~1 so it stays under.
    """
    z = 0.0
    zs = [0.0]
    for i in range(1, n_travel + 1):
        t = (i - 1) / max(1, n_travel - 1)
        z += v0 * (1.0 - t)
        zs.append(z)
    scale = z_end / zs[-1] if zs[-1] else 1.0
    zs = [v * scale for v in zs]
    for i, fr in enumerate(frames):
        zi = zs[i] if i < len(zs) else z_end
        _set_root(fr, s16(fr["root"][0]), s16(fr["root"][1]), zi)


def _lowest_y(fr: dict, bones) -> float:
    w = fk_frame(bones, fr)
    return min(w[j][1] for j in w)


def _apply_ddeg(base: dict, ddeg: dict) -> dict:
    """Add degree offsets to an existing pose's joints; keep the root."""
    from keyanim import JOINT_ID
    fr = _copy_fr(base)
    for name, triple in ddeg.items():
        if name not in JOINT_ID:
            raise KeyError(name)
        j = JOINT_ID[name]
        e = list(fr["joints"][j])
        for ax, d in enumerate(triple):
            if d:
                e[ax] = add_angle_u16(e[ax], math.radians(float(d)))
        fr["joints"][j] = e
    return fr


def _lift_floor(fr: dict, bones, floor: float = FLOOR_Y) -> None:
    """Raise root Y just enough that every joint stays at or above the floor."""
    low = _lowest_y(fr, bones)
    if low < floor:
        # ceil so we cannot land 0.5 raw below the floor from rounding
        fr["root"][1] = u16_wrap(int(s16(fr["root"][1]) + math.ceil(floor - low)))


def _lift_frames(frames: list[dict], bones, floor: float = FLOOR_Y, skip_head: int = 0) -> None:
    for i in range(skip_head, len(frames)):
        _lift_floor(frames[i], bones, floor)


def _foot_verts(repo: Path | None = None):
    from footplant import load_part_vertices
    return load_part_vertices((repo or REPO) / "assets/obseg/chr/oliveguard/Model.c")


def _eul_deg(fr: dict, jid: int) -> list[float]:
    return [u16_to_rad(fr["joints"][jid][a]) * 180.0 / math.pi for a in range(3)]


def _set_eul_deg(fr: dict, jid: int, deg: list[float]) -> None:
    fr["joints"][jid] = [rad_to_u16(math.radians(d)) for d in deg]


def _lerp_u16(a: int, b: int, t: float) -> int:
    d = ((int(b) - int(a) + 32768) & 0xFFFF) - 32768
    return (int(a) + int(round(d * t))) & 0xFFFF


def _blend_joints_toward(fr: dict, src: dict, jids, t: float) -> None:
    for jid in jids:
        fr["joints"][jid] = [
            _lerp_u16(fr["joints"][jid][ax], src["joints"][jid][ax], t) for ax in range(3)
        ]


def _ik_ankle(fr: dict, bones, joint: int, target, jids, niter: int = 90, step0: float = 8.0) -> dict:
    """Coordinate-descent IK: move `joint` to world `target` by rotating `jids`."""
    out = _copy_fr(fr)

    def err(f):
        w = fk_frame(bones, f)
        return (
            (w[joint][0] - target[0]) ** 2
            + (w[joint][1] - target[1]) ** 2
            + (w[joint][2] - target[2]) ** 2
        )

    best_e = err(out)
    step = step0
    for _ in range(niter):
        improved = False
        for jid in jids:
            for ax in range(3):
                for sgn in (1, -1):
                    cand = _copy_fr(out)
                    e = _eul_deg(cand, jid)
                    e[ax] += sgn * step
                    _set_eul_deg(cand, jid, e)
                    ev = err(cand)
                    if ev < best_e:
                        out, best_e, improved = cand, ev, True
        if not improved:
            step *= 0.5
            if step < 0.2:
                break
    return out


def _need_axis(bones_by, pm, jid, rot, verts, axis, tol, max_deg=120):
    """Smallest signed offset (rad) on `axis` that lifts the foot to `tol`."""
    from footplant import _foot_low
    base = _foot_low(bones_by, pm, jid, rot, verts)
    if base >= tol:
        return 0.0, base
    best = (0.0, base)
    for d in range(1, max_deg + 1):
        for sgn in (1, -1):
            r = list(rot)
            r[axis] += sgn * math.radians(d)
            lo = _foot_low(bones_by, pm, jid, r, verts)
            if lo >= tol:
                return sgn * math.radians(d), lo
            if lo > best[1]:
                best = (sgn * math.radians(d), lo)
    return best


def shortest_rad(a: float, b: float) -> float:
    """Signed shortest delta a -> b in radians, in (-pi, pi]."""
    return (b - a + math.pi) % (2 * math.pi) - math.pi


def plant_foot_mesh(frames: list[dict], bones, per=None, protect=(), tol: float | None = None,
                    max_jump_deg: float = 18.0, protect_foot_frames=None) -> list[dict]:
    """Rotate ankle keys so the lowest foot-mesh vertex stays >= FOOT_TOL.

    Joint origins alone leave the toes under the floor. Matches v25.1
    footplant.py (FOOT_TOL = -20 raw). Root X/Y/Z/yaw are not moved.
    `protect` frames keep their ankle keys (start / handoff / hold).

    Each non-protected frame is planted on up to two axes, then adjacent
    ankle jumps are rate-limited. A neighbour that dips is re-lifted on
    any leftover axis so the ramp can continue. There is no final
    shrinking envelope — that was putting mid-descent toes back under
    the floor.
    """
    from footplant import FEET, FOOT_TOL, joint_mats, _foot_low, frame_eulers

    if tol is None:
        tol = FOOT_TOL
    if per is None:
        per = _foot_verts()
    bones_by = {b["jid"]: b for b in bones}
    protect = set(protect)
    protect_foot_frames = protect_foot_frames or {}
    max_rad = math.radians(max_jump_deg)

    def ctx_of(fr, jid):
        eul = frame_eulers(fr)
        mats = joint_mats(bones, fr, eul)
        return mats[bones_by[jid]["parent"]], list(eul[jid])

    def height(pm, rot, verts):
        return _foot_low(bones_by, pm, jid, rot, verts)

    for jid in FEET:
        verts = per.get(jid)
        if not verts:
            continue
        foot_protect = protect | set(protect_foot_frames.get(jid, ()))
        pms = []
        rots = []
        for fr in frames:
            pm, rot = ctx_of(fr, jid)
            pms.append(pm)
            rots.append(list(rot))
        orig = [list(r) for r in rots]
        # Pick one consistent axis per foot (fewest leftover dips, then
        # smallest adjacent shortest-arc jump), then a second axis only
        # for frames the first cannot lift.
        axis_scores = []
        for ax in range(3):
            offs = []
            lows = []
            for i, (pm, rot) in enumerate(zip(pms, rots)):
                if i in foot_protect:
                    offs.append(0.0)
                    lows.append(height(pm, rot, verts))
                    continue
                off, lo = _need_axis(bones_by, pm, jid, rot, verts, ax, tol)
                offs.append(off)
                lows.append(lo)
            nbad = sum(1 for lo in lows if lo < tol - 0.5)
            jumps = [abs(shortest_rad(offs[i - 1], offs[i])) for i in range(1, len(offs))]
            axis_scores.append((nbad, -min(lows), max(jumps) if jumps else 0.0, sum(abs(o) for o in offs), ax, offs))
        axis_scores.sort()
        axis1 = axis_scores[0][4]
        offs1 = axis_scores[0][5]
        for i, (pm, rot) in enumerate(zip(pms, rots)):
            if i in foot_protect:
                continue
            r = list(rot)
            r[axis1] = r[axis1] + offs1[i]
            rots[i] = r
        still = [i for i in range(len(rots)) if i not in foot_protect and height(pms[i], rots[i], verts) < tol - 0.5]
        if still:
            s_scores = []
            for ax2 in range(3):
                if ax2 == axis1:
                    continue
                o2 = [0.0] * len(rots)
                lows2 = []
                for i, (pm, rot) in enumerate(zip(pms, rots)):
                    if i in still:
                        off, lo = _need_axis(bones_by, pm, jid, rot, verts, ax2, tol)
                        o2[i] = off
                        r = list(rot)
                        r[ax2] += off
                        lows2.append(height(pm, r, verts))
                    else:
                        lows2.append(height(pm, rot, verts))
                s_scores.append((sum(1 for lo in lows2 if lo < tol - 0.5), -min(lows2), ax2, o2))
            s_scores.sort()
            ax2, o2 = s_scores[0][2], s_scores[0][3]
            for i in still:
                rots[i][ax2] = rots[i][ax2] + o2[i]
        def _envelope(offs):
            """Local ramps around each needed offset so |vel| <= max_rad.
            Peaks are not shrunk and the flatten does not bleed to a
            foot_protected frame (or through a long zero region)."""
            n = len(offs)
            p = [0.0] * n
            for i, o in enumerate(offs):
                if i in foot_protect:
                    continue
                if abs(o) > abs(p[i]):
                    p[i] = o
                nstep = int(math.ceil(abs(o) / max_rad - 1e-12)) if max_rad else 0
                for k in range(1, nstep + 1):
                    remain = abs(o) - k * max_rad
                    if remain <= 0.0:
                        break
                    need = math.copysign(remain, o)
                    for j in (i - k, i + k):
                        if j < 0 or j >= n or j in foot_protect:
                            continue
                        if p[j] * need >= 0 and abs(p[j]) + 1e-12 >= abs(need):
                            continue
                        p[j] = need
            return p

        for ax in range(3):
            offs = [shortest_rad(orig[i][ax], rots[i][ax]) for i in range(len(rots))]
            env = _envelope(offs)
            for i in range(len(rots)):
                if i in foot_protect:
                    continue
                rots[i][ax] = orig[i][ax] + env[i]
        for _pass in range(3):
            extra = [[0.0, 0.0, 0.0] for _ in rots]
            dipped = False
            for i, (pm, rot) in enumerate(zip(pms, rots)):
                if i in foot_protect or height(pm, rot, verts) >= tol - 0.5:
                    continue
                dipped = True
                used = set()
                r = list(rot)
                for _axpass in range(2):
                    best = None
                    for ax in range(3):
                        if ax in used:
                            continue
                        off, lo = _need_axis(bones_by, pm, jid, r, verts, ax, tol)
                        if best is None or lo > best[0]:
                            best = (lo, off, ax)
                    if best is None or best[1] == 0.0:
                        break
                    extra[i][best[2]] += best[1]
                    r[best[2]] += best[1]
                    used.add(best[2])
                    if best[0] >= tol:
                        break
            if not dipped:
                break
            for ax in range(3):
                env = _envelope([extra[i][ax] for i in range(len(rots))])
                for i in range(len(rots)):
                    if i in foot_protect:
                        continue
                    rots[i][ax] = rots[i][ax] + env[i]

        for i, fr in enumerate(frames):
            if i in foot_protect:
                continue
            for ax in range(3):
                if abs(shortest_rad(orig[i][ax], rots[i][ax])) > 1e-9:
                    fr["joints"][jid][ax] = rad_to_u16(rots[i][ax])
    return frames


def _idle_and_bones(repo: Path | None = None):
    root = repo or REPO
    bones = load_guard_skeleton(root / "assets/obseg/chr/oliveguard/Model.c")
    stocks = load_stocks("idle", "running")
    return stocks["idle"], stocks["running"], bones


def kneel_pose(idle_frame, z: float = 0.0, extra: dict | None = None) -> dict:
    ddeg = _kneel_ddeg() if extra is None else _kneel_ddeg(extra)
    return _key_pose(idle_frame, ddeg, KNEEL_ROOT_Y, z=z)


# ---------------------------------------------------------------------------
# 1) SURRENDER_KNEEL — run stop, hands up, down to both knees
# ---------------------------------------------------------------------------


def lift_feet_with_knees(frames, bones, per=None, protect=(), tol: float | None = None,
                         axes=None) -> list[dict]:
    """Just-enough knee/hip rotation to keep the foot mesh >= FOOT_TOL.

    Mid-descent standing ankles bury the toes because the shin is still
    long; a small, smooth tweak on one knee axis lifts the toes without
    the 50 deg ankle pops of a late exact plant. Root is not moved.
    """
    from footplant import FOOT_TOL, joint_mats, _foot_low, frame_eulers

    if tol is None:
        tol = FOOT_TOL
    if per is None:
        per = _foot_verts()
    if axes is None:
        # (joint, axis, foot_jid). Knee ax2 is a smooth just-enough path
        # on the kneel descent; hips are a fallback.
        axes = [
            (13, 2, 15), (12, 2, 14),
            (11, 2, 15), (10, 2, 14),
        ]
    bones_by = {b["jid"]: b for b in bones}
    protect = set(protect)
    floor = tol - 0.5

    def height(fr, foot_jid):
        verts = per.get(foot_jid)
        if not verts:
            return 0.0
        eul = frame_eulers(fr)
        mats = joint_mats(bones, fr, eul)
        return _foot_low(bones_by, mats[bones_by[foot_jid]["parent"]], foot_jid, eul[foot_jid], verts)

    def with_offset(fr, jid, ax, rad):
        eul = frame_eulers(fr)
        return rad_to_u16(eul[jid][ax] + rad)

    for i, fr in enumerate(frames):
        if i in protect:
            continue
        for jid, ax, foot in axes:
            if height(fr, foot) >= floor:
                continue
            orig = fr["joints"][jid][ax]
            best_h = height(fr, foot)
            best_rad = 0.0
            found = None  # smallest |rad| that reaches floor
            # Coarse scan both ways, then refine the winning side.
            for deg in range(-80, 81, 2):
                if deg == 0:
                    continue
                rad = math.radians(deg)
                fr["joints"][jid][ax] = with_offset(fr, jid, ax, rad)
                # with_offset used eul of already-maybe-modified fr if we
                # didn't restore; always restore first.
                fr["joints"][jid][ax] = orig
                fr["joints"][jid][ax] = with_offset(fr, jid, ax, rad)
                h = height(fr, foot)
                fr["joints"][jid][ax] = orig
                if h > best_h:
                    best_h, best_rad = h, rad
                if h >= floor and (found is None or abs(rad) < abs(found)):
                    found = rad
            pick = found if found is not None else best_rad
            if pick:
                # refine to 0.25 deg
                sign = 1.0 if pick > 0 else -1.0
                lo, hi = 0.0, abs(pick)
                for _ in range(10):
                    mid = (lo + hi) * 0.5
                    fr["joints"][jid][ax] = orig
                    fr["joints"][jid][ax] = with_offset(fr, jid, ax, sign * mid)
                    if height(fr, foot) >= floor:
                        hi = mid
                    else:
                        lo = mid
                fr["joints"][jid][ax] = orig
                fr["joints"][jid][ax] = with_offset(fr, jid, ax, sign * hi)
    return frames


def build_surrender_kneel(idle_frame, run_stock, bones) -> list[dict]:
    run = run_stock["frames_data"]
    n_run = len(run)
    # Travel keys (absolute z). Frame 0 is a zero step at z=0.
    # Two decelerating steps, max |dZ| stays under the run cap (126 raw).
    z0 = 0.0
    z_step1 = 800.0    # ~100 raw/frame over 8 frames
    z_step2 = 1280.0   # ~60 raw/frame over 8 frames
    z_stop = STOP_Z    # 1400; last ~20 raw/frame, then still

    start = _run_pose(run, RUN_START_INDEX, z0)
    # First step: continue the run cycle ~10 frames (left foot plants).
    step1_end_idx = (RUN_START_INDEX + 12) % n_run  # f6, left support
    step1 = _run_pose(run, step1_end_idx, z_step1)
    # Begin raising the arms on the first step, toward a hands-up run.
    hands_up_run = _key_pose(idle_frame, _merge(
        {n: [0, 0, 0] for n in ()},
        HANDS_UP_ARMS,
    ), s16(step1["root"][1]), z=z_step1)
    # Mix: take legs/spine from the run pose, arms from hands-up.
    step1_up = lerp_pose(step1, _mix_upper(step1, hands_up_run), 0.65)

    # Second, shorter step: blend toward a standing plant with hands up.
    stand_up = _key_pose(idle_frame, _merge(HANDS_UP_ARMS), IDLE_ROOT_Y, z=z_step2)
    planted = _key_pose(idle_frame, _merge(KNEEL_ARMS, KNEEL_SPINE), IDLE_ROOT_Y, z=z_stop)
    kneel = kneel_pose(idle_frame, z=z_stop)

    # ~80 authored frames + 8-frame hold.
    n = 80
    frames = [None] * n
    frames[0] = start
    _fill(frames, 0, 12, start, step1_up, ease_out)
    _force_frame(frames[0], start)  # keep the exact run-cycle pose
    _fill(frames, 12, 24, step1_up, stand_up, ease_in_out)
    _fill(frames, 24, 36, stand_up, planted, ease_in_out)
    _fill(frames, 36, 60, planted, kneel, ease_in)
    _fill(frames, 60, 71, kneel, kneel, ease_in_out)
    # frames 72..79 filled by hold
    # Ensure 72-79 exist before hold (71 is last written)
    built = [fr for fr in frames if fr is not None]
    # Reconstruct densely: _fill should have filled 0..71
    if any(fr is None for fr in frames[:72]):
        missing = [i for i, fr in enumerate(frames[:72]) if fr is None]
        raise RuntimeError(f"unfilled frames {missing}")
    frames = frames[:72]
    _apply_stop_z(frames, z_end=STOP_Z, v0=118.0, n_travel=24)
    _lift_frames(frames, bones, skip_head=1)  # keep the run start un-lifted
    frames = _hold_end(frames, 8)
    # Force the last 8 to an exact, lifted kneel at z=STOP_Z.
    end = kneel_pose(idle_frame, z=STOP_Z)
    _lift_floor(end, bones)
    for fr in frames[-8:]:
        _force_frame(fr, end)
    # During the descent, blend ankles toward the held kneel so the toes
    # flatten gradually (a late exact plant would be an 80 deg pop).
    n = len(frames)
    descend0, descend1 = 32, n - 9
    for i in range(descend0, descend1 + 1):
        t = (i - descend0) / max(1, descend1 - descend0)
        t = ease_in_out(t)
        _blend_joints_toward(frames[i], end, (14, 15), t)
    # Lift buried mid-descent toes with a smooth knee-ax2 tweak so the
    # ankle plant does not have to snap 50 deg in one frame.
    lift_feet_with_knees(frames, bones, protect={0, *range(n - 8, n)})
    # Leftover mid-frame dips: rotate ankles onto FOOT_TOL without
    # touching the run start or the held kneel.
    plant_foot_mesh(frames, bones, protect={0, *range(n - 8, n)})
    return frames


def _mix_upper(legs_src: dict, arms_src: dict) -> dict:
    """Legs and BASE from legs_src; back/neck/arms from arms_src. Root from legs_src."""
    fr = _copy_fr(legs_src)
    for j in (2, 3, 4, 5, 6, 7, 8, 9):  # BACK, NECK, shoulders, elbows, wrists
        fr["joints"][j] = list(arms_src["joints"][j])
    return fr


# ---------------------------------------------------------------------------
# 2) SURRENDER_KNEEL_LOOP — fearful breathing, look between guards
# ---------------------------------------------------------------------------

def build_surrender_kneel_loop(idle_frame, bones, kneel0: dict) -> list[dict]:
    """In-place kneel loop. Frame 0 and the last frame are exact copies of kneel0."""
    rest = _kneel_ddeg()
    # 120-frame loop: two slow breaths, look left, look right, a small twitch.
    keys = [
        (0, rest),
        # Breath in, glance toward a guard on the left.
        (20, _add_ddeg(rest, {
            "BACK": [-2.0, 0.0, 2.0],
            "NECK": [2.0, 0.0, -22.0],
            "RT_SHOULDER": [0.0, -3.0, 0.0],
            "LF_SHOULDER": [0.0, -3.0, 0.0],
        })),
        (32, _add_ddeg(rest, {
            "BACK": [-2.0, 0.0, 2.0],
            "NECK": [2.0, 0.0, -26.0],
        })),
        # Breath out, look forward again.
        (48, _add_ddeg(rest, {
            "BACK": [2.0, 0.0, 0.0],
            "NECK": [4.0, 0.0, 0.0],
        })),
        # Breath in, glance toward a guard on the right.
        (70, _add_ddeg(rest, {
            "BACK": [-2.0, 0.0, -2.0],
            "NECK": [2.0, 0.0, 22.0],
            "RT_SHOULDER": [0.0, -3.0, 0.0],
            "LF_SHOULDER": [0.0, -3.0, 0.0],
        })),
        (82, _add_ddeg(rest, {
            "BACK": [-2.0, 0.0, -2.0],
            "NECK": [2.0, 0.0, 26.0],
        })),
        # Small fearful twitch, then drift back to rest.
        (96, _add_ddeg(rest, {
            "BACK": [3.0, 0.0, 0.0],
            "NECK": [-6.0, 0.0, 6.0],
            "RT_SHOULDER": [-4.0, 4.0, 0.0],
            "LF_SHOULDER": [4.0, 4.0, 0.0],
        })),
        (108, _add_ddeg(rest, {
            "NECK": [1.0, 0.0, 0.0],
        })),
        (120, rest),
    ]
    poses = [(_key_pose(idle_frame, ddeg, KNEEL_ROOT_Y, z=0.0), f) for f, ddeg in keys]
    # Use the exact held kneel for the first and last keys so the one-shot
    # and the loop share a pose (root z of the loop is 0: it plays in place).
    # The held kneel from the one-shot is at z=STOP_Z; the loop is authored
    # at z=0 and is played after the one-shot has already moved the chr.
    loop0 = _copy_fr(kneel0)
    _set_root(loop0, 0.0, s16(kneel0["root"][1]), 0.0)
    loop0["root"][3] = 0
    loop0["yaw_deg"] = 0.0

    n = 121  # last key is 120, then we force wrap
    frames = [None] * n
    frames[0] = loop0
    for (pose_a, fa), (pose_b, fb) in zip(poses, poses[1:]):
        a = pose_a if fa != 0 else loop0
        b = pose_b if fb != 120 else loop0
        # For f=0 we already have loop0; _fill will rewrite 0 when fa==0
        _fill(frames, fa, fb, a, b, ease_in_out)
    _force_frame(frames[0], loop0)
    _force_frame(frames[-1], loop0)
    _lift_frames(frames, bones)
    # Re-force the seam after lift so the wrap is exact.
    _force_frame(frames[0], loop0)
    _lift_floor(frames[0], bones)
    _force_frame(frames[-1], frames[0])
    return frames


def _add_ddeg(base: dict, delta: dict) -> dict:
    out = {k: list(v) for k, v in base.items()}
    for name, trip in delta.items():
        cur = out.get(name, [0.0, 0.0, 0.0])
        out[name] = [cur[i] + trip[i] for i in range(3)]
    return out


# ---------------------------------------------------------------------------
# 3) DEATH_EXECUTED — shots, then a sideways/forward slump to the floor
# ---------------------------------------------------------------------------

# End pose is the stock forward-face-down settle with a slight BASE roll
# so the body lies a little on its side, then lifted so no joint is below
# the floor. Pelvis ends near stock ground height (~250 raw).
# v25fix: was 15 deg: the left upper arm ended 9.4 cm under the floor (stored
# mesh); the unrolled stock face-down rest lies on it (torso -0.1 cm).
DEATH_ROLL_DEG = 0.0


def death_end_pose(bones, x: float, z: float) -> dict:
    stock = load_stocks("death_forward_face_down")["death_forward_face_down"]
    fr = _copy_fr(stock["frames_data"][-1])
    fr["joints"][1][2] = add_angle_u16(fr["joints"][1][2], math.radians(DEATH_ROLL_DEG))
    _set_root(fr, x, s16(fr["root"][1]), z)
    fr["root"][3] = 0
    fr["yaw_deg"] = 0.0
    _lift_floor(fr, bones)
    return fr


def _offset_kneel(kneel: dict, ddeg: dict, x: float, y: float, z: float) -> dict:
    """Shot / lean poses built from the real kneel frame (no euler rebuild)."""
    fr = _apply_ddeg(kneel, ddeg)
    _set_root(fr, x, y, z)
    fr["root"][3] = 0
    fr["yaw_deg"] = 0.0
    return fr


def _lift_body_mesh(frames: list[dict], bones, floor: float = -15.0, ease: int = 6) -> None:
    """v25fix: raise root Y (eased, never lowered) where any body MESH vertex
    goes under `floor` mid-fall (joints alone left a shoulder 6.4 cm in it)."""
    from footplant import load_part_vertices, mesh_lowest
    per = load_part_vertices(REPO / "assets/obseg/chr/oliveguard/Model.c")
    need = [max(0.0, floor - mesh_lowest(bones, fr, per)[0]) for fr in frames]
    n = len(frames)
    for f in range(1, n):
        lift = 0.0
        for g in range(max(1, f - ease), min(n, f + ease + 1)):
            w = 1.0 - abs(f - g) / (ease + 1.0)
            lift = max(lift, need[g] * w * w * (3.0 - 2.0 * w))
        if lift > 0.0:
            frames[f]["root"][1] = u16_wrap(s16(frames[f]["root"][1]) + int(math.ceil(lift)))


def build_death_executed(idle_frame, bones, kneel0: dict) -> list[dict]:
    """Start exactly on the kneel-loop frame 0, then a realistic execution."""
    start = _copy_fr(kneel0)
    _set_root(start, 0.0, s16(kneel0["root"][1]), 0.0)
    start["root"][3] = 0
    start["yaw_deg"] = 0.0

    # Shot 1: torso/head jerk, still on both knees.
    shot1 = _offset_kneel(start, {
        "BACK": [10.0, 0.0, -6.0],
        "NECK": [-16.0, 8.0, 6.0],
        "RT_SHOULDER": [-8.0, 6.0, 6.0],
        "LF_SHOULDER": [8.0, 6.0, -6.0],
        "BASE": [4.0, 0.0, 4.0],
    }, x=12.0, y=KNEEL_ROOT_Y, z=24.0)

    # Recover, wounded, still kneeling.
    wounded = _offset_kneel(start, {
        "BACK": [6.0, 0.0, 2.0],
        "NECK": [10.0, -4.0, 0.0],
        "BASE": [3.0, 0.0, 3.0],
    }, x=20.0, y=KNEEL_ROOT_Y - 6.0, z=40.0)

    # Shot 2: bigger hit, starts to lose the side.
    shot2 = _offset_kneel(start, {
        "BACK": [6.0, 6.0, -6.0],
        "NECK": [-14.0, -8.0, 6.0],
        "RT_SHOULDER": [8.0, 8.0, 8.0],
        "BASE": [14.0, 4.0, 10.0],
    }, x=50.0, y=KNEEL_ROOT_Y - 30.0, z=80.0)

    end = death_end_pose(bones, x=DEATH_SIDE_X, z=DEATH_FWD_Z)
    # Mid-fall poses are interpolations toward the end, so eulers take the
    # short path and stay under the 22 deg/frame jump cap.
    falling = lerp_pose(shot2, end, 0.35)
    _set_root(falling, 140.0, s16(falling["root"][1]), 200.0)
    mid = lerp_pose(shot2, end, 0.70)
    _set_root(mid, 220.0, s16(mid["root"][1]), 320.0)

    n = 80
    frames = [None] * n
    _fill(frames, 0, 8, start, shot1, ease_out)
    _fill(frames, 8, 16, shot1, wounded, ease_in_out)
    _fill(frames, 16, 24, wounded, shot2, ease_out)
    _fill(frames, 24, 36, shot2, falling, ease_in)
    _fill(frames, 36, 50, falling, mid, ease_in_out)
    _fill(frames, 50, 63, mid, end, ease_out)
    if any(fr is None for fr in frames[:64]):
        missing = [i for i, fr in enumerate(frames[:64]) if fr is None]
        raise RuntimeError(f"unfilled death frames {missing}")
    frames = frames[:64]
    _force_frame(frames[0], start)
    _lift_frames(frames, bones, skip_head=1)
    _lift_body_mesh(frames, bones)
    frames = _hold_end(frames, 8)
    end_lifted = _copy_fr(end)
    _lift_floor(end_lifted, bones)
    for fr in frames[-8:]:
        _force_frame(fr, end_lifted)
    n = len(frames)
    plant_foot_mesh(frames, bones, protect={0, *range(n - 8, n)})
    return frames


# ---------------------------------------------------------------------------
# 4) SURRENDER_RESCUE_RUN — stand from the kneel and accelerate into a run
# ---------------------------------------------------------------------------

def _run_abs(run_frames: list[dict], idx: int, x: float, y: float | None, z: float) -> dict:
    fr = _copy_fr(run_frames[idx % len(run_frames)])
    if y is None:
        y = float(s16(fr["root"][1]))
    _set_root(fr, x, y, z)
    fr["root"][3] = 0
    fr["yaw_deg"] = 0.0
    return fr


def _mix_arms(legs_src: dict, arms_src: dict) -> dict:
    fr = _copy_fr(legs_src)
    for j in (2, 3, 4, 5, 6, 7, 8, 9):  # BACK, NECK, arms
        fr["joints"][j] = list(arms_src["joints"][j])
    return fr


def _ankle_xz(fr: dict, bones, joint: int) -> tuple[float, float]:
    w = fk_frame(bones, fr)
    return w[joint][0], w[joint][2]


def _plant_ankle_xz(frames: list[dict], bones, joint: int, f0: int, f1: int) -> None:
    """Shift root XZ so `joint` stays at its f0 world XZ through f1 (no slide)."""
    tx, tz = _ankle_xz(frames[f0], bones, joint)
    for i in range(f0 + 1, f1 + 1):
        cx, cz = _ankle_xz(frames[i], bones, joint)
        _set_root(
            frames[i],
            s16(frames[i]["root"][0]) + (tx - cx),
            s16(frames[i]["root"][1]),
            s16(frames[i]["root"][2]) + (tz - cz),
        )


def stock_run_step(run_frames: list[dict], idx: int) -> tuple[int, int, int]:
    """Return (dX, dZ, rootY) of a stock running frame."""
    fr = run_frames[idx % len(run_frames)]
    return s16(fr["root"][0]), s16(fr["root"][2]), s16(fr["root"][1])


# Set by build_surrender_rescue_run so tests can check the plant window.
RESCUE_PLANT_RANGE = (0, 0)


def build_surrender_rescue_run(idle_frame, run_stock, bones, kneel0: dict) -> list[dict]:
    """Stand from the kneel and hand off to stock running[RUN_HANDOFF_INDEX]."""
    global RESCUE_PLANT_RANGE
    run = run_stock["frames_data"]
    idle0 = idle_frame
    per = _foot_verts()
    start = _copy_fr(kneel0)
    _set_root(start, 0.0, float(s16(kneel0["root"][1])), 0.0)
    start["root"][3] = 0
    start["yaw_deg"] = 0.0

    # Hands come down onto a kneeling pose (idle arms, kneel legs).
    hands_down = _copy_fr(start)
    for j in (4, 5, 6, 7, 8, 9):
        hands_down["joints"][j] = list(idle0["joints"][j])
    look_l = _apply_ddeg(hands_down, {"NECK": [2.0, 0.0, -24.0]})
    look_r = _apply_ddeg(hands_down, {"NECK": [2.0, 0.0, 24.0]})
    look_fwd = _copy_fr(hands_down)

    # Swing the left foot forward along the floor (IK), then plant it
    # and push up off the right knee. Root Y stays at the kneel height
    # until the rise; do not lift the pelvis to keep a swinging ankle up.
    def _ik_at(tgt, src=None, niter=120):
        # Chain from the previous key so the IK stays in the same knee
        # configuration (independent solves from the kneel pose were
        # flipping LKN ~160 deg between nearby targets).
        base = src if src is not None else look_fwd
        fr = _ik_ankle(base, bones, 15, tgt, (11, 13, 15), niter=niter, step0=4.0)
        _set_root(fr, 0.0, KNEEL_ROOT_Y, 0.0)
        return fr

    # Lift straight up first (same XZ as the kneel left ankle) so the
    # lerp out of the kneel does not drive the toes through the floor.
    foot_up = _ik_at((-112.0, 240.0, -353.0))
    foot_lift = _ik_at((-112.0, 200.0, -280.0), foot_up)
    foot_mid = _ik_at((-100.0, 230.0, -120.0), foot_lift)
    foot_mid2 = _ik_at((-95.0, 230.0, -35.0), foot_mid)
    foot_pass = _ik_at((-90.0, 220.0, 50.0), foot_mid2)
    foot_pre0 = _ik_at((-85.0, 180.0, 95.0), foot_pass)
    foot_pre = _ik_at((-80.0, 140.0, 140.0), foot_pre0)
    foot_plant = _ik_at((-70.0, 85.0, 220.0), foot_pre)
    # Flatten the planted / almost-planted feet so the toes are not in the floor.
    plant_foot_mesh([foot_pre0, foot_pre, foot_plant], bones, per=per)

    risen = _run_abs(run, 7, 0.0, None, 0.0)  # stock run[7], left-foot support

    # Named waypoints so the foot-swing can be stretched without the
    # later rise / sprint / handoff indices drifting out of sync.
    t_look_l, t_look_r, t_fwd = 20, 28, 34
    t_up, t_lift, t_mid, t_mid2 = 48, 60, 72, 84
    t_pass, t_pre0, t_pre, t_plant = 96, 108, 116, 124
    t_risen = 142
    sprint_start = t_risen + 1          # 135; 1x poses 8..13
    f_2x = sprint_start + 6             # 141; 2x onto pose 15
    trio0 = f_2x + 1                    # 142; exact 16, 17, 18
    n = trio0 + 3                       # 145
    frames = [None] * n
    _fill(frames, 0, t_look_l, start, look_l, ease_in_out)
    _fill(frames, t_look_l, t_look_r, look_l, look_r, ease_in_out)
    _fill(frames, t_look_r, t_fwd, look_r, look_fwd, ease_in_out)
    _fill(frames, t_fwd, t_up, look_fwd, foot_up, ease_in_out)
    _fill(frames, t_up, t_lift, foot_up, foot_lift, ease_in_out)
    _fill(frames, t_lift, t_mid, foot_lift, foot_mid, ease_in_out)
    _fill(frames, t_mid, t_mid2, foot_mid, foot_mid2, ease_in_out)
    _fill(frames, t_mid2, t_pass, foot_mid2, foot_pass, ease_in_out)
    _fill(frames, t_pass, t_pre0, foot_pass, foot_pre0, ease_in_out)
    _fill(frames, t_pre0, t_pre, foot_pre0, foot_pre, ease_in_out)
    _fill(frames, t_pre, t_plant, foot_pre, foot_plant, ease_in_out)
    _fill(frames, t_plant, t_risen, foot_plant, risen, ease_in_out)
    _force_frame(frames[0], start)

    # After the rise (running[7]), take stock 1x steps through frame 13
    # (planted, under 22 deg), then one 2x-cadence step onto a lightly
    # adjusted running[15]. The remaining 14+15 pair sums to 25.62 eu/frame,
    # just over Bond's 25.44 max, without skating. Stock 13->15 is 25.9 deg
    # on the right knee (j12 ax1); we pull that axis 4 deg toward 13 so
    # the jump is 21.9, and 15->16 stays at the stock 17.1. Then the
    # exact 16, 17, 18 handoff.
    # sprint_start, f_2x, trio0 already set with the waypoints above.
    sprint_plan = []  # (out_frame, pose_index, dX, dZ, rootY, pose_or_None)
    # 1x: poses 8..13 at frames 111..116, each with that frame's stock step
    # (the step of pose k is stock_run_step(k); we start from pose 7).
    for k, idx in enumerate(range(8, 14)):
        dx, dz, y = stock_run_step(run, idx)
        # Wait: step into pose idx is the delta stored ON pose idx, i.e. stock_run_step(run, idx).
        sprint_plan.append((sprint_start + k, idx, dx, dz, y, None))
        frames[sprint_start + k] = _run_abs(run, idx, 0.0, None, 0.0)
    # 2x: frame 117 is pose 15. We are already on pose 13, so the planted
    # root step is stock[14] + stock[15] (26.00 was 13+14, which would
    # double-count the step already taken onto 13). 14+15 = 25.62 eu.
    dx14, dz14, _ = stock_run_step(run, 14)
    dx15, dz15, y15 = stock_run_step(run, 15)
    pose15 = _run_abs(run, 15, 0.0, None, 0.0)
    # Cap j12 ax1 so 13 -> 15 is 21.9 deg (stock is 25.9).
    da = _eul_deg(run[13], 12)
    db = _eul_deg(pose15, 12)
    delta = shortest_rad(math.radians(da[1]), math.radians(db[1]))
    cap = math.radians(21.9)
    if abs(delta) > cap:
        db = list(db)
        db[1] = math.degrees(math.radians(da[1]) + math.copysign(cap, delta))
        _set_eul_deg(pose15, 12, db)
    sprint_plan.append((f_2x, 15, dx14 + dx15, dz14 + dz15, y15, pose15))
    frames[f_2x] = pose15
    dx16, dz16, y16 = stock_run_step(run, 16)
    dx17, dz17, y17 = stock_run_step(run, 17)
    dx18, dz18, y18 = stock_run_step(run, 18)
    frames[trio0] = _run_abs(run, 16, 0.0, None, 0.0)
    frames[trio0 + 1] = _run_abs(run, 17, 0.0, None, 0.0)
    frames[trio0 + 2] = _run_abs(run, 18, 0.0, None, 0.0)
    # n was 130; shrink to 121 now that the sprint is shorter.
    if any(fr is None for fr in frames):
        missing = [i for i, fr in enumerate(frames) if fr is None]
        raise RuntimeError(f"unfilled rescue frames {missing}")

    # During the rise, blend the left ankle toward run[7] so the toes
    # do not stay pointed at the floor while the shin comes up.
    for i in range(t_plant, t_risen + 1):
        t = (i - t_plant) / max(1, t_risen - t_plant)
        t = ease_in_out(t)
        _blend_joints_toward(frames[i], risen, (15,), t)

    # Plant the left ankle in world XZ during the push-off.
    plant_f0, plant_f1 = t_plant, t_risen
    _plant_ankle_xz(frames, bones, RESCUE_PLANT_JOINT, plant_f0, plant_f1)
    RESCUE_PLANT_RANGE = (plant_f0, plant_f1)

    # Travel: 2x-cadence exact pair sums, then the stock 16/17/18 handoff.
    x = float(s16(frames[plant_f1]["root"][0]))
    z = float(s16(frames[plant_f1]["root"][2]))
    for i, idx, dx, dz, y, pose in sprint_plan:
        x += dx
        z += dz
        fr = pose if pose is not None else _run_abs(run, idx, 0.0, None, 0.0)
        _set_root(fr, x, y, z)
        _force_frame(frames[i], fr)
    for i, (dx, dz, y, idx) in (
        (trio0, (dx16, dz16, y16, 16)),
        (trio0 + 1, (dx17, dz17, y17, 17)),
        (trio0 + 2, (dx18, dz18, y18, 18)),
    ):
        x += dx
        z += dz
        _force_frame(frames[i], _run_abs(run, idx, x, y, z))

    # Foot-mesh plant on mid frames only. Do not change frame 0 (kneel
    # loop 0) or the last three stock-run handoff poses. Do not lift the
    # root to hide a sinking shoe — that pops pelvis height.
    # Knee-lift only during the rise; the swing and the stock sprint
    # already have their own keys and a full-range lift popped LKN.
    lift_feet_with_knees(
        frames, bones, per=per,
        protect=set(range(0, t_plant + 1)) | set(range(t_risen, n)),
    )
    plant_foot_mesh(
        frames, bones, per=per,
        protect={0, trio0, trio0 + 1, trio0 + 2},
        # Left foot is in the air from the first swing until the plant.
        # Planting it onto the floor mid-swing caused 40-50 deg ankle pops.
        protect_foot_frames={15: range(t_fwd + 1, t_pre)},
    )
    _force_frame(frames[0], start)
    # Re-apply the exact handoff poses (and the 2x sprint stock poses)
    # in case the foot plant tried to touch them.
    x = s16(frames[plant_f1]["root"][0])
    z = s16(frames[plant_f1]["root"][2])
    for i, idx, dx, dz, y, pose in sprint_plan:
        x += dx
        z += dz
        fr = pose if pose is not None else _run_abs(run, idx, 0.0, None, 0.0)
        _set_root(fr, x, y, z)
        _force_frame(frames[i], fr)
    for i, (dx, dz, y, idx) in (
        (trio0, (dx16, dz16, y16, 16)),
        (trio0 + 1, (dx17, dz17, y17, 17)),
        (trio0 + 2, (dx18, dz18, y18, 18)),
    ):
        x += dx
        z += dz
        _force_frame(frames[i], _run_abs(run, idx, x, y, z))
    return frames


# ---------------------------------------------------------------------------
# emit / specs
# ---------------------------------------------------------------------------

SPECS = {
    "guard_surrender_kneel": {
        "symbol": "port_anim_guard_surrender_kneel",
        "init_fn": "portAnimGuardSurrenderKneelInit",
        "out": "port_anim_guard_surrender_kneel.c",
        "looping": False,
        "comment": (
            "One-shot run-stop surrender: starts on a stock running-cycle "
            "pose (running frame 18) with forward momentum, decelerates "
            "two steps along +Z (1400 raw / 140 cm, under the run cap), "
            "raises both hands, sinks to both knees with the hands behind "
            "the head, and holds. Frame 0 is a zero step. The last frames "
            "hold the kneel pose that guard_surrender_kneel_loop starts on."
        ),
    },
    "guard_surrender_kneel_loop": {
        "symbol": "port_anim_guard_surrender_kneel_loop",
        "init_fn": "portAnimGuardSurrenderKneelLoopInit",
        "out": "port_anim_guard_surrender_kneel_loop.c",
        "looping": True,
        "comment": (
            "Looping kneel on both knees, hands behind the head. Fearful "
            "breathing and small head turns between the surrounding guards. "
            "Plays in place (root XZ 0). Frame 0 matches the held end of "
            "guard_surrender_kneel (and the start of death_executed)."
        ),
    },
    "guard_death_executed": {
        "symbol": "port_anim_guard_death_executed",
        "init_fn": "portAnimGuardDeathExecutedInit",
        "out": "port_anim_guard_death_executed.c",
        "looping": False,
        "comment": (
            "One-shot execution death from the kneel. Starts exactly on "
            "guard_surrender_kneel_loop frame 0. Several shot hits, then a "
            "sideways and forward slump onto the floor. Ends lying flat; "
            "root Y is at the ground and no joint sinks below the floor. "
            "Not on any hit-reaction list; Main / NPC triggers it. "
            "Frame 0 is a zero step. Travels +X 280 raw and +Z 420 raw."
        ),
    },
    "guard_surrender_rescue_run": {
        "symbol": "port_anim_guard_surrender_rescue_run",
        "init_fn": "portAnimGuardSurrenderRescueRunInit",
        "out": "port_anim_guard_surrender_rescue_run.c",
        "looping": False,
        "comment": (
            "One-shot rescue run: starts exactly on guard_surrender_kneel_loop "
            "frame 0 (hands behind the head, kneeling). Hands come down, a "
            "quick look around, then a push up off the right knee over a "
            "planted left foot and an acceleration forward (+Z) into a sprint. "
            "Ends pose-matched on stock running frame 18 (right-foot support) "
            "with the same last-frame root step (dX=4, dZ=112 raw, 11.21 "
            "engine units) so the engine run cycle takes over with no slide "
            "or pop. Frame 0 is a zero step. Max step is under the 12.6 "
            "engine-unit run cap. The last frames are not held still."
        ),
    },
}


def build_all(idle, run_stock, bones):
    kneel = build_surrender_kneel(idle["frames_data"][0], run_stock, bones)
    # Loop / death start from the held kneel joints, with root XZ at 0
    # (they play at the world position the one-shot left the chr in).
    kneel_hold = _copy_fr(kneel[-1])
    _set_root(kneel_hold, 0.0, s16(kneel[-1]["root"][1]), 0.0)
    kneel_hold["root"][3] = 0
    kneel_hold["yaw_deg"] = 0.0
    loop = build_surrender_kneel_loop(idle["frames_data"][0], bones, kneel_hold)
    death = build_death_executed(idle["frames_data"][0], bones, loop[0])
    # GM-13 (5.3): physics pass (gravity re-timing of the slump, secondary motion,
    # impact rebound, flush floor rest); frame 0 stays kneel-loop frame 0.
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "anim_converter"))
    import physpass
    death = physpass.apply("guard_death_executed", death, verbose=False)
    rescue = build_surrender_rescue_run(
        idle["frames_data"][0], run_stock, bones, loop[0]
    )
    return {
        "guard_surrender_kneel": kneel,
        "guard_surrender_kneel_loop": loop,
        "guard_death_executed": death,
        "guard_surrender_rescue_run": rescue,
    }


def build_named(name: str, repo: Path | None = None):
    if name not in SPECS:
        raise KeyError(name)
    idle, run_stock, bones = _idle_and_bones(repo)
    frames = build_all(idle, run_stock, bones)[name]
    looping = SPECS[name]["looping"]
    if looping and len(frames) >= 2:
        _force_frame(frames[-1], frames[0])
    return SPECS[name], frames, looping, idle, bones


# Floor reference for check_stored (stored C data): all on the floor at Y = 0.
FLOOR = {name: 0.0 for name in SPECS}


def emitted_frames(name: str, repo: Path | None = None) -> list[dict]:
    """Frames exactly as encoded: authored pose -> engine per-frame X/Z/yaw
    deltas (f-2 heading lag, loop-aware: root_motion.authored_to_deltas)."""
    from root_motion import authored_to_deltas
    _spec, authored, looping, _idle, _bones = build_named(name, repo)
    return authored_to_deltas(authored, looping=looping)


def emit_one(name: str, repo: Path | None = None) -> dict:
    spec, authored, looping, idle, bones = build_named(name, repo)
    out_c = PORT_SRC / spec["out"]
    info = emit_c_anim(
        out_c=out_c,
        script="port/tools/anim_prisoner/gen_prisoner.py",
        comment=spec["comment"],
        symbol=spec["symbol"],
        init_fn=spec["init_fn"],
        frames=emitted_frames(name, repo),
        stock=idle,
        root_space="engine",
    )
    info["name"] = name
    info["looping"] = looping
    info["authored"] = authored
    if name == "guard_surrender_rescue_run":
        # Root Y rises 588 -> 1057; thud_frame would pick frame 0.
        # This is a takeoff, not a landing — no foot-plant thud.
        src = out_c.read_text()
        src = src.replace(
            f"{spec['symbol']}_thudframe = {info['thud']};",
            f"{spec['symbol']}_thudframe = -1;",
        )
        src = src.replace(f"thud={info['thud']},", "thud=-1,")
        out_c.write_text(src)
        info["thud"] = -1
    return info


def main() -> int:
    names = sys.argv[1:] or list(SPECS)
    for name in names:
        print(f"==== {name} ====")
        info = emit_one(name)
        print(
            f"  looping={info['looping']} thud={info['thud']} "
            f"frames={info['frames']}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
