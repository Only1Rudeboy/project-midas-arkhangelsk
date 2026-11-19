#!/usr/bin/env python3
"""Author guard water animations for the Caverns flood (v26).

Poses are authored in absolute root space (keyanim + procedural cycles),
then converted to engine per-frame deltas at emit time (see root_motion.py).
These are general guard anims with getters; they are never placed on
hit-reaction lists. Water depth, buoyancy and Y placement are Main's;
behavior/AI is the NPC bot's. Guard-side anims only.

Root Y convention
-----------------
engine units = 0.1 * raw s16 (typical guard scale). chrheight is 180;
a 45 cm ledge is 45 engine units = 450 raw.

- guard_wade: floor-relative walk. Root Y is a standing walk bob around
  idle (~1083). Play when water is waist- to chest-deep. Main leaves the
  character walking on the flooded floor; the authored water line is at
  raw Y=1250 (between pelvis and shoulders).
- guard_swim_surface: body horizontal, head up. Root Y stays near idle
  with a small bob. Main should place the character so the head stays
  just above the world water surface (preview line is computed from the
  pose, around the chin/neck).
- guard_climb_out: one-shot. Authored scene has water at raw Y=400 and a
  ledge at Y=850 (45 cm / 450 raw above the water). Root Y starts at the
  surface and rises to a standing pose on the ledge (feet on the ledge
  like idle on its floor: root Y = 1083 + 850). Main should start this when the character is at a ledge
  at most 45 cm above the water; the animation's root Y performs the climb.
- guard_swim_struggle: panicked underwater loop. Root Y is held at idle
  (neutral). Main's buoyancy/depth owns world Y; play fully underwater.
- death_drown: struggle weakens, goes limp, ends in a face-up float pose.
  Root Y is held at idle for every frame (neutral). No ground contact is
  assumed. Main's buoyancy handles floating and sinking.
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
CONV = HERE.parent / "anim_converter"
sys.path.insert(0, str(CONV))

from anim_fk import fk_frame, load_guard_skeleton, s16, u16_wrap  # noqa: E402
from gen_death_common import PORT_SRC, emit_c_anim, load_stocks  # noqa: E402
from keyanim import build_frames, pose_from_key  # noqa: E402
from root_motion import ENGINE_FROM_RAW, pos_xyz  # noqa: E402

REPO = Path(__file__).resolve().parents[3]

# 45 cm at guard scale (engine unit ~= cm).
LEDGE_ABOVE_WATER_ENGINE = 45.0
LEDGE_ABOVE_WATER_RAW = LEDGE_ABOVE_WATER_ENGINE / ENGINE_FROM_RAW  # 450

IDLE_ROOT_Y = 1083.0
IDLE_ANKLE_Y = 93.0

# Floor-relative wade: water between pelvis (~1083) and shoulders (~1404).
WATER_Y_WADE = 1250.0
# Climb scene: water well above Y=0 so the preview ground line is clear.
WATER_Y_CLIMB = 400.0
LEDGE_Y_CLIMB = WATER_Y_CLIMB + LEDGE_ABOVE_WATER_RAW  # 850
# Struggle is fully underwater; line sits above a reaching hand.
WATER_Y_STRUGGLE = 2100.0
# Drown ends limp; line sits above the floating torso so the body is under.
WATER_Y_DROWN = 1900.0

WADE_STEP_ENGINE = 2.0
SWIM_STEP_ENGINE = 2.5
WADE_STEP_RAW = WADE_STEP_ENGINE / ENGINE_FROM_RAW  # 20
SWIM_STEP_RAW = SWIM_STEP_ENGINE / ENGINE_FROM_RAW  # 25

SPECS = {
    "guard_wade": {
        "symbol": "port_anim_guard_wade",
        "init_fn": "portAnimGuardWadeInit",
        "out": "port_anim_guard_wade.c",
        "looping": True,
        "water_y": WATER_Y_WADE,
        "ledge_y": None,
        "comment": (
            "Looping waist/chest-deep wade: slow heavy steps, knees high "
            "through the water, arms raised a little for balance. Floor-"
            "relative; root Y is a walk bob around idle. Play when water is "
            "between the waist and the chest. ~2.0 engine units/frame."
        ),
    },
    "guard_swim_surface": {
        "symbol": "port_anim_guard_swim_surface",
        "init_fn": "portAnimGuardSwimSurfaceInit",
        "out": "port_anim_guard_swim_surface.c",
        "looping": True,
        "water_y": None,  # filled from the pose (chin / neck)
        "ledge_y": None,
        "comment": (
            "Looping surface swim, head above water, breaststroke with a "
            "frog kick and a short glide. Root Y stays near idle with a "
            "small bob; Main places the character so the head stays just "
            "above the world water surface. ~2.5 engine units/frame, pulsed "
            "with the kick."
        ),
    },
    "guard_climb_out": {
        "symbol": "port_anim_guard_climb_out",
        "init_fn": "portAnimGuardClimbOutInit",
        "out": "port_anim_guard_climb_out.c",
        "looping": False,
        "water_y": WATER_Y_CLIMB,
        "ledge_y": LEDGE_Y_CLIMB,
        "comment": (
            "One-shot climb out of water onto a ledge 45 cm (450 raw) above "
            "the water: hands plant, pull up, knee up, stand to idle. "
            "Authored water Y=400, ledge Y=850. Root Y performs the climb; "
            "small forward XZ onto the ledge, then a still idle hold. "
            "Main starts this at a ledge at most 45 cm above the water."
        ),
    },
    "guard_swim_struggle": {
        "symbol": "port_anim_guard_swim_struggle",
        "init_fn": "portAnimGuardSwimStruggleInit",
        "out": "port_anim_guard_swim_struggle.c",
        "looping": True,
        "water_y": WATER_Y_STRUGGLE,
        "ledge_y": None,
        "comment": (
            "Looping panicked underwater struggle, running out of air: "
            "arms reach up toward the surface, legs kick, head tilts up. "
            "Root Y is held at idle (neutral); no XZ travel. Main's "
            "buoyancy/depth owns world Y. Play fully underwater."
        ),
    },
    "death_drown": {
        "symbol": "port_anim_guard_death_drown",
        "init_fn": "portAnimGuardDeathDrownInit",
        "out": "port_anim_guard_death_drown.c",
        "looping": False,
        "water_y": WATER_Y_DROWN,
        "ledge_y": None,
        "comment": (
            "Drowning death, one-shot: the underwater struggle weakens, "
            "the body goes limp and settles into a face-up floating pose. "
            "Root Y is held at idle on every frame (neutral). No ground "
            "contact is assumed; Main's buoyancy handles floating and "
            "sinking. Ends held still."
        ),
    },
}


def _idle_and_bones(repo: Path | None = None):
    root = repo or REPO
    bones = load_guard_skeleton(root / "assets/obseg/chr/oliveguard/Model.c")
    idle = load_stocks("idle")["idle"]
    return idle, bones


def _from_keys(idle_frame, bones, keys: list[dict]) -> list[dict]:
    return build_frames({"keys": keys}, idle_frame, bones)


def _copy_fr(fr: dict) -> dict:
    out = {
        "root": list(fr["root"]),
        "joints": [list(j) for j in fr["joints"]],
    }
    if "yaw_deg" in fr:
        out["yaw_deg"] = float(fr["yaw_deg"])
    return out


def _hold_end(frames: list[dict], n: int = 8) -> list[dict]:
    if n <= 0 or not frames:
        return frames
    last = frames[-1]
    keep = frames[:-1]
    held = []
    for _ in range(n):
        held.append(_copy_fr(last))
    return keep + held


def _origin_rel(frames: list[dict]) -> list[dict]:
    """Shift authored XZ and yaw so frame 0 is at the origin, heading 0."""
    from root_motion import yaw_deg_of
    from anim_fk import rad_to_u16

    x0, _y0, z0 = pos_xyz(frames[0])
    h0 = yaw_deg_of(frames[0])
    out = []
    for fr in frames:
        x, y, z = pos_xyz(fr)
        h = yaw_deg_of(fr) - h0
        nf = {
            "root": [
                u16_wrap(int(round(x - x0))),
                u16_wrap(int(round(y))),
                u16_wrap(int(round(z - z0))),
                rad_to_u16(math.radians(h)),
            ],
            "joints": [list(j) for j in fr["joints"]],
            "yaw_deg": h,
        }
        out.append(nf)
    return out


def _set_root_xyz(fr: dict, x: float, y: float, z: float, yaw: float = 0.0) -> None:
    fr["root"][0] = u16_wrap(int(round(x)))
    fr["root"][1] = u16_wrap(int(round(y)))
    fr["root"][2] = u16_wrap(int(round(z)))
    fr["yaw_deg"] = float(yaw)


def _apply_z_path(frames: list[dict], zs: list[float], ys: list[float] | None = None) -> list[dict]:
    """Write a prepared X=0, yaw=0 path. zs/ys are per-frame authored values."""
    for i, fr in enumerate(frames):
        y = ys[i] if ys is not None else s16(fr["root"][1])
        _set_root_xyz(fr, 0.0, y, zs[i], 0.0)
    return frames


def _wrap_pose(frames: list[dict], n: int, z_end: float) -> list[dict]:
    """Replace or append a wrap pose: joints and Y of frame 0, Z = z_end."""
    wrap = {
        "root": [
            frames[0]["root"][0],
            frames[0]["root"][1],
            u16_wrap(int(round(z_end))),
            0,
        ],
        "joints": [list(j) for j in frames[0]["joints"]],
        "yaw_deg": 0.0,
    }
    if len(frames) == n + 1:
        frames[n] = wrap
    elif len(frames) == n:
        frames.append(wrap)
    else:
        frames[:] = frames[:n] + [wrap]
    return frames


def _constant_z(n: int, step: float) -> list[float]:
    """N+1 authored Z values, constant step, including the wrap pose."""
    return [step * i for i in range(n + 1)]


# ---------------------------------------------------------------------------
# guard_wade
# ---------------------------------------------------------------------------
def build_guard_wade(idle_frame, bones) -> list[dict]:
    """N+1 poses: slow heavy walk through waist/chest-deep water, +Z."""
    n = 48
    step = WADE_STEP_RAW
    frames = []
    for i in range(n):
        ph = 2.0 * math.pi * i / n
        swing = math.sin(ph)
        # Two steps per cycle. The raised knee lifts high (water resistance)
        # and the plant is a heavy, slightly delayed settle.
        lift_r = max(0.0, swing)
        lift_l = max(0.0, -swing)
        # Axis 1 is the squat/lift used by existing anims; axis 0 is a
        # forward/back swing (iterated against the preview).
        ddeg = {
            "BASE": [10 + 3 * math.sin(2 * ph), 0, 2.5 * math.sin(ph)],
            "BACK": [6 + 2 * math.sin(2 * ph), 0, 0],
            "NECK": [4 + 3 * math.sin(ph + 0.4), 6 * math.sin(ph * 0.5), 0],
            "RT_HIP": [14 * swing, -10 - 22 * lift_r, 4],
            "LF_HIP": [-14 * swing, 10 + 22 * lift_l, -4],
            "RT_KNEE": [0, 18 + 42 * lift_r, 0],
            "LF_KNEE": [0, -18 - 42 * lift_l, 0],
            "RT_ANKLE": [4, 10 * swing, -2],
            "LF_ANKLE": [4, -10 * swing, 2],
            # Arms raised a little, hands around the water line, slight swing.
            "RT_SHOULDER": [8, -12 + 6 * math.sin(ph + 0.6), 28 + 6 * math.sin(ph)],
            "LF_SHOULDER": [8, 12 + 6 * math.sin(ph + 0.6), -28 - 6 * math.sin(ph)],
            "RT_ELBOW": [0, 38 + 8 * math.sin(ph + 0.3), 0],
            "LF_ELBOW": [0, -38 - 8 * math.sin(ph + 0.3), 0],
        }
        key = {
            "ddeg": ddeg,
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": IDLE_ROOT_Y, "z": 0},
            "pin": "none",
        }
        frames.append(pose_from_key(idle_frame, key))
    # Wrap pose (joints of 0) appended after the path is applied.
    zs = _constant_z(n, step)
    ys = [IDLE_ROOT_Y + 8.0 * math.sin(2.0 * math.pi * i / n) for i in range(n)]
    ys.append(ys[0])
    frames.append(_copy_fr(frames[0]))
    _apply_z_path(frames, zs, ys)
    frames = _wrap_pose(frames, n, zs[n])
    return _origin_rel(frames)


# ---------------------------------------------------------------------------
# guard_swim_surface — breaststroke
# ---------------------------------------------------------------------------
def _breaststroke_ddeg(t: float) -> dict:
    """t in [0, 1) over one stroke: glide, outsweep, kick/insweep, recover."""
    # Phase windows (fractions of the cycle).
    # 0.00-0.22 glide, arms forward, legs together
    # 0.22-0.42 outsweep, arms open, knees begin to bend
    # 0.42-0.62 kick + insweep (power)
    # 0.62-0.85 recover, arms shoot forward, legs straighten
    # 0.85-1.00 glide into the wrap
    def smoothstep(a, b, x):
        if b == a:
            return 0.0
        u = max(0.0, min(1.0, (x - a) / (b - a)))
        return u * u * (3.0 - 2.0 * u)

    def pulse(t, a, b):
        # 0 outside [a,b], 1 at the midpoint.
        if t < a or t > b:
            return 0.0
        mid = 0.5 * (a + b)
        if t <= mid:
            return smoothstep(a, mid, t)
        return 1.0 - smoothstep(mid, b, t)

    arms_fwd = 1.0 - pulse(t, 0.22, 0.82)  # high during glide and late recover
    arms_open = pulse(t, 0.18, 0.48)
    arms_in = pulse(t, 0.42, 0.68)
    kick = pulse(t, 0.40, 0.66)
    recover = pulse(t, 0.60, 0.90)

    # Body almost horizontal, head lifted. A small undulation with the kick.
    base_p = 72 + 6 * kick - 3 * recover
    neck_p = -48 - 6 * kick + 4 * (1.0 - arms_fwd)

    # Arms: from a forward reach (glide) to a wide outsweep, then in to the
    # chest and back forward. Signs follow the mirrored shoulder convention.
    rt_sh = [
        20 + 25 * arms_fwd - 10 * arms_in,
        -50 * arms_fwd - 20 * arms_open + 30 * arms_in,
        15 + 40 * arms_open - 10 * arms_in,
    ]
    lf_sh = [
        20 + 25 * arms_fwd - 10 * arms_in,
        50 * arms_fwd + 20 * arms_open - 30 * arms_in,
        -15 - 40 * arms_open + 10 * arms_in,
    ]
    rt_el = [0, 15 + 55 * arms_in - 10 * arms_fwd, 0]
    lf_el = [0, -15 - 55 * arms_in + 10 * arms_fwd, 0]

    # Frog kick: knees and hips open out, then snap together.
    rt_hip = [8 * kick, 8 - 28 * kick, 14 * kick]
    lf_hip = [-8 * kick, -8 + 28 * kick, -14 * kick]
    rt_knee = [0, 8 + 70 * kick, 10 * kick]
    lf_knee = [0, -8 - 70 * kick, -10 * kick]
    rt_ank = [6 * kick, 8 * kick, 0]
    lf_ank = [6 * kick, -8 * kick, 0]

    return {
        "BASE": [base_p, 0, 0],
        "BACK": [8 + 3 * kick, 0, 0],
        "NECK": [neck_p, 4 * math.sin(2 * math.pi * t), 0],
        "RT_SHOULDER": rt_sh,
        "LF_SHOULDER": lf_sh,
        "RT_ELBOW": rt_el,
        "LF_ELBOW": lf_el,
        "RT_HIP": rt_hip,
        "LF_HIP": lf_hip,
        "RT_KNEE": rt_knee,
        "LF_KNEE": lf_knee,
        "RT_ANKLE": rt_ank,
        "LF_ANKLE": lf_ank,
    }


def _swim_speeds(n: int, mean: float) -> list[float]:
    """Per-frame +Z deltas, pulsed with the kick, mean `mean` raw units."""
    speeds = []
    for i in range(n):
        t = i / n
        # Kick window 0.40-0.66 is faster; glide is slower.
        if 0.40 <= t <= 0.66:
            k = math.sin(math.pi * (t - 0.40) / 0.26)
            speeds.append(mean * (0.80 + 0.50 * k))
        elif 0.22 <= t <= 0.40 or 0.66 <= t <= 0.85:
            speeds.append(mean * 0.90)
        else:
            speeds.append(mean * 0.70)
    # Rescale to the exact mean so the cycle travel is exact.
    s = sum(speeds) / n
    return [v * (mean / s) for v in speeds]


def _zs_from_speeds(speeds: list[float]) -> list[float]:
    """Authored Z including wrap: P[0]=0, P[i]=sum(s[1..i]), P[n]=P[n-1]+s[0]."""
    n = len(speeds)
    zs = [0.0]
    acc = 0.0
    for i in range(1, n):
        acc += speeds[i]
        zs.append(acc)
    zs.append(acc + speeds[0])
    return zs


def build_guard_swim_surface(idle_frame, bones) -> list[dict]:
    n = 48
    speeds = _swim_speeds(n, SWIM_STEP_RAW)
    zs = _zs_from_speeds(speeds)
    frames = []
    for i in range(n):
        t = i / n
        key = {
            "ddeg": _breaststroke_ddeg(t),
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": IDLE_ROOT_Y, "z": 0},
            "pin": "none",
        }
        frames.append(pose_from_key(idle_frame, key))
    frames.append(_copy_fr(frames[0]))
    ys = [IDLE_ROOT_Y + 10.0 * math.sin(2.0 * math.pi * (i / n) + 0.8) for i in range(n)]
    ys.append(ys[0])
    _apply_z_path(frames, zs, ys)
    frames = _wrap_pose(frames, n, zs[n])
    return _origin_rel(frames)


def swim_surface_water_y(frames: list[dict], bones) -> float:
    """Water line just below the mouth: mid-way between neck and head, median."""
    # Use interior frames (not the wrap pose).
    n = len(frames) - 1 if len(frames) > 2 else len(frames)
    vals = []
    for fr in frames[:n]:
        w = fk_frame(bones, fr)
        neck, head = w[3][1], w[16][1]
        vals.append(0.45 * neck + 0.55 * head - 20.0)
    vals.sort()
    return vals[len(vals) // 2]


# ---------------------------------------------------------------------------
# guard_climb_out
# ---------------------------------------------------------------------------
def build_guard_climb_out(idle_frame, bones) -> list[dict]:
    """One-shot: tread at the surface, plant hands on a 45 cm ledge, pull, stand."""
    y_water = WATER_Y_CLIMB
    y_ledge = LEDGE_Y_CLIMB
    # v25fix: stand like idle ON the ledge (idle ankle 93 above its floor).
    # Before, the ankle joint was put on the ledge and the shoes sank
    # 10 cm into it (stored foot mesh 751 vs ledge 850).
    y_stand = IDLE_ROOT_Y + y_ledge
    z_end = 300.0

    def pose(ddeg, y, z):
        key = {
            "ddeg": ddeg,
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y, "z": z},
            "pin": "none",
        }
        return pose_from_key(idle_frame, key)

    # Measure a treading pose at root Y=0 so we can place the head just
    # above the water (~22 cm) and later put the hands on the ledge.
    tread_ddeg = {
        "BASE": [8, 0, 0],
        "BACK": [4, 0, 0],
        "NECK": [-14, 0, 0],
        "RT_SHOULDER": [6, -25, -6],
        "LF_SHOULDER": [6, -20, 6],
        "RT_ELBOW": [0, 28, 0],
        "LF_ELBOW": [0, 24, 0],
        "RT_HIP": [4, -14, 6],
        "LF_HIP": [-4, 12, -6],
        "RT_KNEE": [0, 32, 0],
        "LF_KNEE": [0, -28, 0],
    }
    fr0 = pose(tread_ddeg, 0.0, 0.0)
    w0 = fk_frame(bones, fr0)
    head0 = w0[16][1]
    # Head ~22 cm above the water.
    y_tread = (y_water + 220.0) - head0

    # Arms-up plant pose at a trial Y; shift so wrists sit on the ledge.
    plant_ddeg = {
        "BASE": [22, 0, 0],
        "BACK": [8, 0, 0],
        "NECK": [-18, 0, 0],
        "RT_SHOULDER": [8, -140, -8],
        "LF_SHOULDER": [8, -140, 8],
        "RT_ELBOW": [0, 12, 0],
        "LF_ELBOW": [0, 10, 0],
        "RT_HIP": [8, -18, 8],
        "LF_HIP": [-6, 16, -6],
        "RT_KNEE": [0, 44, 0],
        "LF_KNEE": [0, -36, 0],
    }
    frp = pose(plant_ddeg, 0.0, 80.0)
    wp = fk_frame(bones, frp)
    wrist_y = 0.5 * (wp[8][1] + wp[9][1])
    y_plant = y_ledge - wrist_y

    keys = [
        # Treading at the surface, looking at the ledge.
        {
            "f": 0,
            "ddeg": tread_ddeg,
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y_tread, "z": 0},
            "pin": "none",
            "ease": "linear",
        },
        # Both hands reach up.
        {
            "f": 12,
            "ddeg": {
                "BASE": [14, 0, 0],
                "BACK": [6, 0, 0],
                "NECK": [-20, 0, 0],
                "RT_SHOULDER": [8, -110, -8],
                "LF_SHOULDER": [8, -100, 8],
                "RT_ELBOW": [0, 16, 0],
                "LF_ELBOW": [0, 14, 0],
                "RT_HIP": [8, -20, 8],
                "LF_HIP": [-6, 14, -6],
                "RT_KNEE": [0, 48, 0],
                "LF_KNEE": [0, -30, 0],
            },
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": (y_tread + y_plant) * 0.5, "z": 40},
            "pin": "none",
            "ease": "ease_out",
        },
        # Hands plant on the edge.
        {
            "f": 24,
            "ddeg": plant_ddeg,
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y_plant, "z": 80},
            "pin": "none",
            "ease": "ease_in_out",
        },
        # Pull-up: elbows bend, chest comes to the ledge, legs kick.
        {
            "f": 42,
            "ddeg": {
                "BASE": [48, 0, 0],
                "BACK": [12, 0, 0],
                "NECK": [-8, 4, 0],
                "RT_SHOULDER": [12, -90, -6],
                "LF_SHOULDER": [12, -90, 6],
                "RT_ELBOW": [0, 55, 0],
                "LF_ELBOW": [0, 50, 0],
                "RT_HIP": [10, -32, 10],
                "LF_HIP": [-8, 24, -8],
                "RT_KNEE": [0, 62, 0],
                "LF_KNEE": [0, -42, 0],
            },
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y_plant + 180, "z": 150},
            "pin": "none",
            "ease": "ease_in_out",
        },
        # Right knee hooks onto the ledge.
        {
            "f": 58,
            "ddeg": {
                "BASE": [52, 0, 0],
                "BACK": [10, 0, 0],
                "NECK": [4, 0, 0],
                "RT_SHOULDER": [10, -70, -4],
                "LF_SHOULDER": [10, -70, 4],
                "RT_ELBOW": [0, 40, 0],
                "LF_ELBOW": [0, 36, 0],
                "RT_HIP": [6, -58, 8],
                "LF_HIP": [-4, 18, -6],
                "RT_KNEE": [0, 98, 0],
                "LF_KNEE": [0, -32, 0],
            },
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y_ledge - 80, "z": 210},
            "pin": "none",
            "ease": "ease_in_out",
        },
        # Crouch on the ledge, both feet up.
        {
            "f": 74,
            "ddeg": {
                "BASE": [32, 0, 0],
                "BACK": [8, 0, 0],
                "NECK": [8, 0, 0],
                "RT_SHOULDER": [6, -20, -4],
                "LF_SHOULDER": [6, -16, 4],
                "RT_ELBOW": [0, 18, 0],
                "LF_ELBOW": [0, 16, 0],
                "RT_HIP": [0, -42, 4],
                "LF_HIP": [0, 42, -4],
                "RT_KNEE": [0, 82, 0],
                "LF_KNEE": [0, -82, 0],
            },
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y_stand - 180, "z": 260},
            "pin": "none",
            "ease": "ease_in_out",
        },
        # Rise.
        {
            "f": 90,
            "ddeg": {
                "BASE": [12, 0, 0],
                "BACK": [4, 0, 0],
                "NECK": [4, 0, 0],
                "RT_HIP": [0, -12, 0],
                "LF_HIP": [0, 12, 0],
                "RT_KNEE": [0, 24, 0],
                "LF_KNEE": [0, -24, 0],
            },
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y_stand - 40, "z": z_end},
            "pin": "none",
            "ease": "ease_in_out",
        },
        # Idle standing on the ledge.
        {
            "f": 104,
            "ddeg": {},
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y_stand, "z": z_end},
            "pin": "none",
            "ease": "ease_out",
        },
        {
            "f": 108,
            "ddeg": {},
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y_stand, "z": z_end},
            "pin": "none",
            "ease": "linear",
        },
    ]
    frames = _from_keys(idle_frame, bones, keys)
    frames = _hold_end(frames, 8)
    for fr in frames[-8:]:
        _set_root_xyz(fr, 0.0, y_stand, z_end, 0.0)
        fr["joints"] = [list(j) for j in frames[-9]["joints"]]
    return _origin_rel(frames)


def build_guard_swim_struggle(idle_frame, bones) -> list[dict]:
    """N+1 poses: panicked underwater reach (arms overhead), no XZ travel."""
    n = 40
    frames = []
    for i in range(n):
        ph = 2.0 * math.pi * i / n
        # Two overhead reaches per cycle, slightly uneven, still looping.
        # Shoulder axis 1 at -80..-150 raises the arm (same sign on both
        # sides; see guard_stretch). Axis 2 is only a small spread.
        reach_r = 0.5 + 0.5 * math.sin(ph)
        reach_l = 0.5 + 0.5 * math.sin(ph + math.pi + 0.35)
        kick = math.sin(2 * ph)
        ddeg = {
            "BASE": [-8 - 5 * math.sin(ph + 0.4), 5 * math.sin(ph), 3 * math.sin(2 * ph)],
            "BACK": [-6, 3 * math.sin(ph + 0.5), 0],
            "NECK": [-26 - 8 * math.sin(ph), 14 * math.sin(ph + 0.3), 0],
            "RT_SHOULDER": [6, -80 - 70 * reach_r, -8],
            "LF_SHOULDER": [6, -80 - 70 * reach_l, 8],
            "RT_ELBOW": [0, 8 + 16 * (1.0 - reach_r), 0],
            "LF_ELBOW": [0, 8 + 16 * (1.0 - reach_l), 0],
            "RT_WRIST": [6 * math.sin(ph), 0, 0],
            "LF_WRIST": [6 * math.sin(ph + 1.0), 0, 0],
            "RT_HIP": [10 * kick, -18 - 16 * max(0.0, kick), 8],
            "LF_HIP": [-10 * kick, 18 + 16 * max(0.0, -kick), -8],
            "RT_KNEE": [0, 30 + 40 * max(0.0, kick), 0],
            "LF_KNEE": [0, -30 - 40 * max(0.0, -kick), 0],
            "RT_ANKLE": [6, 8 * kick, 0],
            "LF_ANKLE": [6, -8 * kick, 0],
        }
        key = {
            "ddeg": ddeg,
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": IDLE_ROOT_Y, "z": 0},
            "pin": "none",
        }
        frames.append(pose_from_key(idle_frame, key))
    frames.append(_copy_fr(frames[0]))
    zs = [0.0] * (n + 1)
    ys = [IDLE_ROOT_Y] * (n + 1)
    _apply_z_path(frames, zs, ys)
    frames = _wrap_pose(frames, n, 0.0)
    return _origin_rel(frames)


def build_death_drown(idle_frame, bones) -> list[dict]:
    """Struggle weakens, body goes limp, ends face-up and still. Root Y constant."""
    y = IDLE_ROOT_Y
    keys = [
        # Start already in a panicked reach (matches the struggle vocabulary).
        {
            "f": 0,
            "ddeg": {
                "BASE": [-12, 0, 0],
                "BACK": [-6, 0, 0],
                "NECK": [-30, 8, 0],
                "RT_SHOULDER": [8, -150, -8],
                "LF_SHOULDER": [8, -110, 8],
                "RT_ELBOW": [0, 10, 0],
                "LF_ELBOW": [0, 16, 0],
                "RT_HIP": [6, -22, 8],
                "LF_HIP": [-8, 16, -6],
                "RT_KNEE": [0, 40, 0],
                "LF_KNEE": [0, -28, 0],
            },
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y, "z": 0},
            "pin": "none",
            "ease": "linear",
        },
        # Still fighting, other arm goes up, a kick.
        {
            "f": 14,
            "ddeg": {
                "BASE": [-14, 4, 3],
                "BACK": [-8, 3, 0],
                "NECK": [-34, -10, 0],
                "RT_SHOULDER": [8, -100, -8],
                "LF_SHOULDER": [8, -150, 8],
                "RT_ELBOW": [0, 16, 0],
                "LF_ELBOW": [0, 10, 0],
                "RT_HIP": [-6, -16, 6],
                "LF_HIP": [8, 28, -8],
                "RT_KNEE": [0, 28, 0],
                "LF_KNEE": [0, -50, 0],
            },
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y, "z": 0},
            "pin": "none",
            "ease": "ease_in_out",
        },
        # Weakening: reaches get smaller, head starts to drop.
        {
            "f": 32,
            "ddeg": {
                "BASE": [-20, 2, 0],
                "BACK": [-8, 0, 0],
                "NECK": [-18, 6, 0],
                "RT_SHOULDER": [6, -90, -6],
                "LF_SHOULDER": [6, -80, 6],
                "RT_ELBOW": [0, 18, 0],
                "LF_ELBOW": [0, 16, 0],
                "RT_HIP": [4, -14, 4],
                "LF_HIP": [-4, 16, -4],
                "RT_KNEE": [0, 30, 0],
                "LF_KNEE": [0, -26, 0],
            },
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y, "z": 0},
            "pin": "none",
            "ease": "ease_in_out",
        },
        # Last weak reach, torso beginning to fall back.
        {
            "f": 50,
            "ddeg": {
                "BASE": [-36, 0, 0],
                "BACK": [-10, 0, 0],
                "NECK": [-10, 4, 0],
                "RT_SHOULDER": [4, -50, -4],
                "LF_SHOULDER": [4, -70, 6],
                "RT_ELBOW": [0, 20, 0],
                "LF_ELBOW": [0, 16, 0],
                "RT_HIP": [2, -10, 4],
                "LF_HIP": [-2, 12, -4],
                "RT_KNEE": [0, 22, 0],
                "LF_KNEE": [0, -24, 0],
            },
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y, "z": 0},
            "pin": "none",
            "ease": "ease_in",
        },
        # Goes limp, falling onto the back.
        {
            "f": 70,
            "ddeg": {
                "BASE": [-62, 0, 0],
                "BACK": [-14, 0, 0],
                "NECK": [-22, 8, 0],
                "RT_SHOULDER": [4, 20, 25],
                "LF_SHOULDER": [4, -16, -30],
                "RT_ELBOW": [0, 18, 0],
                "LF_ELBOW": [0, -14, 0],
                "RT_HIP": [0, -8, 10],
                "LF_HIP": [0, 6, -12],
                "RT_KNEE": [0, 16, 0],
                "LF_KNEE": [0, -20, 0],
            },
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y, "z": 0},
            "pin": "none",
            "ease": "ease_in_out",
        },
        # Limp face-up float: back slightly arched, limbs loose, head back.
        {
            "f": 88,
            "ddeg": {
                "BASE": [-78, 0, 0],
                "BACK": [-16, 0, 0],
                "NECK": [-28, 6, 0],
                "RT_SHOULDER": [0, 28, 20],
                "LF_SHOULDER": [0, -22, -24],
                "RT_ELBOW": [0, 12, 0],
                "LF_ELBOW": [0, -16, 0],
                "RT_WRIST": [8, 0, 0],
                "LF_WRIST": [-6, 0, 0],
                "RT_HIP": [0, -4, 12],
                "LF_HIP": [0, 6, -14],
                "RT_KNEE": [0, 14, 0],
                "LF_KNEE": [0, -18, 0],
                "RT_ANKLE": [8, 0, 0],
                "LF_ANKLE": [6, 0, 0],
            },
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y, "z": 0},
            "pin": "none",
            "ease": "ease_out",
        },
        {
            "f": 98,
            "ddeg": {
                "BASE": [-78, 0, 0],
                "BACK": [-16, 0, 0],
                "NECK": [-28, 6, 0],
                "RT_SHOULDER": [0, 28, 20],
                "LF_SHOULDER": [0, -22, -24],
                "RT_ELBOW": [0, 12, 0],
                "LF_ELBOW": [0, -16, 0],
                "RT_WRIST": [8, 0, 0],
                "LF_WRIST": [-6, 0, 0],
                "RT_HIP": [0, -4, 12],
                "LF_HIP": [0, 6, -14],
                "RT_KNEE": [0, 14, 0],
                "LF_KNEE": [0, -18, 0],
                "RT_ANKLE": [8, 0, 0],
                "LF_ANKLE": [6, 0, 0],
            },
            "root_yaw_deg": 0,
            "root": {"x": 0, "y": y, "z": 0},
            "pin": "none",
            "ease": "linear",
        },
    ]
    frames = _from_keys(idle_frame, bones, keys)
    frames = _hold_end(frames, 10)
    # Force root Y to idle on every frame (Main owns buoyancy). XZ stays 0.
    for fr in frames:
        _set_root_xyz(fr, 0.0, y, 0.0, 0.0)
    return _origin_rel(frames)


BUILDERS = {
    "guard_wade": build_guard_wade,
    "guard_swim_surface": build_guard_swim_surface,
    "guard_climb_out": build_guard_climb_out,
    "guard_swim_struggle": build_guard_swim_struggle,
    "death_drown": build_death_drown,
}


def water_y_of(name: str, frames: list[dict] | None = None, bones=None) -> float | None:
    spec = SPECS[name]
    if name == "guard_swim_surface" and frames is not None and bones is not None:
        return swim_surface_water_y(frames, bones)
    return spec.get("water_y")


def build_named(name: str, repo: Path | None = None):
    if name not in BUILDERS:
        raise KeyError(name)
    idle, bones = _idle_and_bones(repo)
    idle_frame = idle["frames_data"][0]
    frames = BUILDERS[name](idle_frame, bones)
    looping = SPECS[name]["looping"]
    if FLOOR.get(name) == 0.0:
        # v25fix: wading on the flooded floor -> foot mesh on the floor
        # (stored foot mesh was 5 cm under it).
        from gen_death_common import plant_floor
        frames = plant_floor(frames)
    # Keep a looping wrap pose's Y in sync with frame 0.
    if looping and len(frames) >= 2:
        frames[-1]["root"][1] = frames[0]["root"][1]
    return SPECS[name], frames, looping, idle, bones


# Floor reference for check_stored (stored C data): None = no floor (Main's
# buoyancy owns world Y), a number = floor Y for every frame, ("end", y) =
# the last frame stands on a ledge at y.
FLOOR = {
    "guard_wade": 0.0,
    "guard_swim_surface": None,
    "guard_climb_out": ("end", LEDGE_Y_CLIMB),
    "guard_swim_struggle": None,
    "death_drown": None,
}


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
        script="port/tools/anim_water/gen_water.py",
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
    info["water_y"] = water_y_of(name, authored, bones)
    info["ledge_y"] = spec.get("ledge_y")
    return info


def main() -> int:
    names = sys.argv[1:] or list(SPECS)
    for name in names:
        print(f"==== {name} ====")
        info = emit_one(name)
        wy = info.get("water_y")
        ly = info.get("ledge_y")
        print(
            f"  looping={info['looping']} thud={info['thud']} "
            f"frames={info['frames']} water_y={wy} ledge_y={ly}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
