#!/usr/bin/env python3
"""Bunker 3 aim-up pair (v25fix, ids 69-70): the guard aims / shines up at a
ceiling grate or vent. Both share ONE back bend (BEND: trunk arched back,
head up) and one gun track (elevation 55 deg, slow scan); AIM_UP holds the
rifle two-handed (left hand on the fore-end, rigid to the gun as in
the stock ADS hold, slid 11 cm up the gun), FLASHLIGHT_UP holds a torch in
the left fist beside the fore-end (16 cm to his left of the barrel, 33 cm
behind the right hand; at 55 deg straight 'under' the barrel is inside the
chest), beam parallel to the barrel. Stock bases: fire_standing_aiming_
down_sights f60 (stance: legs, pelvis turn, root; the two-hand shouldered
hold: right hand forward on the gun, left at the stock; gun axis
idlekit.GUN_AX), idle (breathing on the trunk frame for frame, 163 f loop
length), look_around (slow held-extreme scan). The hold rides the arched
trunk and turns up about a point between the hands.

Local frame: facing +Z, +X = his right, floor Y 0, root fixed."""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "anim_b3idle"))
import numpy as np  # noqa: E402
from scipy.spatial.transform import Rotation  # noqa: E402

import idlekit as I  # noqa: E402
import b3keys as B  # noqa: E402
import posekit as K  # noqa: E402
import gen_bunk as GB  # noqa: E402
import gen_b3idle as GI  # noqa: E402
from gen_death_common import PORT_SRC, emit_c_anim  # noqa: E402

N_AIM = 163
ELEV = 55.0                                   # gun elevation (deg above horizontal), mid scan
# shared back bend (added to stock idle): trunk arched back, head up the gun line
BEND = {"BACK": np.array([-13.0, 0.0, 0.0]), "NECK": np.array([-34.0, 0.0, 0.0])}
ADS = ("fire_standing_aiming_down_sights", 60)   # stock shouldered aim (gun 10 deg up, along +Z)
SCAN = [(0, 0.0, 0.0), (30, -9.0, 3.0), (62, -9.0, 3.0), (96, 10.0, -3.0), (128, 10.0, -3.0), (N_AIM, 0.0, 0.0)]
SCAN_FL = [(0, 0.0, 0.0), (26, -15.0, 4.0), (52, -15.0, 4.0), (90, 14.0, -4.0), (122, 14.0, -2.0), (N_AIM, 0.0, 0.0)]
TORCH_DOWN = -40.0                            # torch fist: 4 cm off the barrel AWAY from the chest (at 55 deg 'under' = into the chest) ...
TORCH_SIDE = 160.0                            # ... 16 cm to his left of it ...
TORCH_BACK = 330.0                            # ... 33 cm behind the forward (right) hand; beam parallel to the barrel
PIV_S = 0.3                                   # gun pivot: 30% from the rear (left) to the forward hand ...
PIV_OFF = np.array([-140.0, -40.0, 140.0])    # ... 14 cm to his left, 4 cm lower, 14 cm forward (both hands in reach, clear of the chest)
SLIDE = 110.0                                 # rear (left) hand 11 cm further up the gun than in ADS (else it sinks into the chest)
SEAM = 40                                     # loop seam ramp (frames)
LENS = 75.0                                   # torch lens ahead of the fist centre along the beam


def gun_dir(i, scan):
    yaw, de = I.sched(i, [(f, np.array([y, e])) for f, y, e in scan])
    e, y = math.radians(ELEV + de), math.radians(yaw)
    return np.array([math.sin(y) * math.cos(e), math.sin(e), math.cos(y) * math.cos(e)])


def _down(d):
    """unit vector perpendicular to the barrel d, pointing 'under' it."""
    up = np.array([0.0, 1.0, 0.0])
    side = np.cross(d, up)
    side /= np.linalg.norm(side)
    return np.cross(d, side) * -1.0 if np.cross(d, side)[1] > 0 else np.cross(d, side)


def _left(d):
    """unit vector perpendicular to the barrel d, horizontal, to the chr's left (-X)."""
    s = np.cross(np.array([0.0, 1.0, 0.0]), d)     # (d_z, 0, -d_x): +X for d = +Z
    return -s / np.linalg.norm(s)


def _rot_to(a, d):
    """world rotation matrix (column convention) turning unit a onto unit d."""
    v = np.cross(a, d)
    sn, c = np.linalg.norm(v), float(a @ d)
    return np.eye(3) if sn < 1e-9 else Rotation.from_rotvec(v / sn * math.atan2(sn, c)).as_matrix()


def _hold_in_trunk(Wa):
    """the ADS hold (right wrist pos / rot, left wrist pos) in the BACK
    (joint 2) frame, so it rides the arched trunk."""
    R2, t2 = Wa[2]
    return ((Wa[8][1] - t2) @ R2.T, Wa[8][0] @ R2.T, (Wa[9][1] - t2) @ R2.T)


def _build(torch):
    ads = B.spose(*ADS)
    ads.yaw = 0.0
    Wa = K.fk(ads)
    h8, hR8, h9 = _hold_in_trunk(Wa)
    rel_p, rel_R = GI._forend_rel(Wa)            # left hand rigid to the gun (stock shouldered hold)
    scan = SCAN_FL if torch else SCAN
    out, prev, pins = [], None, []
    for i in range(N_AIM):
        r = ads.copy()                           # ADS f60 stance: legs, pelvis turn, root
        yaw = float(I.sched(i, [(f, y) for f, y, _e in scan]))
        # stock idle breathing / weight shift on the trunk (delta from idle f0)
        for n in ("BACK", "NECK"):
            r.dd[n] = r.dd[n] + (B.spose("idle", i).dd[n] - B.spose("idle", 0).dd[n]) * 0.6
        for n, v in BEND.items():
            r.dd[n] = r.dd[n] + v
        r.dd["NECK"] = r.dd["NECK"] + np.array([0.0, 0.8 * yaw, 0.0])
        r.dd["BACK"] = r.dd["BACK"] + np.array([0.0, 0.4 * yaw, 0.0])
        Wb = K.fk(r)
        R2, t2 = Wb[2]
        g0, R80, l0 = h8 @ R2 + t2, hR8 @ R2, h9 @ R2 + t2
        d0 = I.GUN_AX @ R80
        d = gun_dir(i, scan)
        M = _rot_to(d0, d)
        piv = l0 + PIV_S * (g0 - l0) + PIV_OFF   # the hold turns about a point between the hands
        g = piv + M @ (g0 - piv)
        R8 = R80 @ M.T
        lp, lR = g + rel_p @ R8 + d * SLIDE, rel_R @ R8
        if torch:
            lp, lR = g + _down(d) * TORCH_DOWN + _left(d) * TORCH_SIDE - d * TORCH_BACK, None
        p = I.pin_frame(r, [(8, g, R8, 2.0), (9, lp, lR, 1.0)], I.ARMS, w=90.0, nfev=300, prev=prev)
        out.append(p)
        prev = p
        pins.append(([(8, g, R8, 2.0), (9, lp, lR, 1.0)], r))
    # loop seam: the IK drifts to a neighbouring arm solution over the loop
    # (same targets at f0 and f162, up to 25 deg apart at the left shoulder);
    # ramp that difference out over the last SEAM frames and re-pin there.
    delta = {n: out[0].dd[n] - out[-1].dd[n] for n in I.ARMS}
    for k in range(N_AIM - SEAM, N_AIM):
        u = (k - (N_AIM - SEAM) + 1) / float(SEAM)
        t = u * u * (3.0 - 2.0 * u)
        seed = out[k].copy()
        for n in I.ARMS:
            seed.dd[n] = seed.dd[n] + t * delta[n]
        pp, r = pins[k]
        out[k] = I.pin_frame(r, pp, I.ARMS, w=90.0, nfev=300, prev=seed)
    out.append(out[0].copy())
    return out


def build_aim_up():
    return _build(False)


def build_flashlight_up():
    return _build(True)


def torch_ray(W):
    """(lens origin, unit beam dir) of the torch in the left fist: beam =
    the barrel direction (the torch is held parallel under the fore-end)."""
    d = I.GUN_AX @ W[8][0]
    c = I.GRIP[9] @ W[9][0] + W[9][1]
    return c + d * LENS, d


def scene_guard_aim_up(i, W):
    m = W[8][1] + (I.GUN_AX @ W[8][0]) * I.GUN_FWD
    return [((255, 80, 80), (m, m + (I.GUN_AX @ W[8][0]) * 900.0))]


def scene_guard_flashlight_up(i, W):
    o, d = torch_ray(W)
    return [((255, 240, 120), (o, o + d * 1400.0))]


SPECS = {
    "guard_aim_up": dict(symbol="port_anim_guard_aim_up", init_fn="portAnimGuardAimUpInit",
                         out="port_anim_guard_aim_up.c", looping=True, build=build_aim_up,
                         comment="Aim up loop (ceiling grate / vent): trunk arched back, head up, rifle "
                                 "two-handed 55 deg up, slow scan; stock idle legs frame for frame."),
    "guard_flashlight_up": dict(symbol="port_anim_guard_flashlight_up", init_fn="portAnimGuardFlashlightUpInit",
                                out="port_anim_guard_flashlight_up.c", looping=True, build=build_flashlight_up,
                                comment="Flashlight up loop: AIM_UP's back bend and gun track, torch in the left "
                                        "fist under the fore-end (beam = barrel), wider scan; ray table for Main."),
}
FLOOR = {n: 0.0 for n in SPECS}
_CACHE: dict = {}


def build_named(name, repo=None):
    spec = SPECS[name]
    if name not in _CACHE:
        fr = spec["build"]()
        _CACHE[name] = fr if isinstance(fr[0], dict) else B.to_frames(fr)
    idle, bones = GB._idle_and_bones(repo)
    return spec, [GB._copy(f) for f in _CACHE[name]], spec["looping"], idle, bones


def emitted_frames(name, repo=None):
    from root_motion import authored_to_deltas
    _s, authored, looping, _i, _b = build_named(name, repo)
    return authored_to_deltas(authored, looping=looping)


def _append_ray_table(name, path):
    """per stored frame: torch lens origin (raw, chr local) and beam dir
    (x 16384), computed from the STORED data (decoded as the game reads it)."""
    import stored as S
    P = S.poses(name)
    rows = []
    for p in P:
        o, d = torch_ray(K.fk(p))
        rows.append([int(round(v)) for v in o] + [int(round(v * 16384.0)) for v in d])
    with open(path, "a") as f:
        f.write(f"\n/* FLASHLIGHT_UP torch ray per frame (chr local raw, +Z facing, +X his right,\n"
                f" * floor y 0): lens origin xyz, beam direction xyz * 16384. */\n")
        f.write(f"const short port_anim_guard_flashlight_up_ray[{len(rows)}][6] = {{\n")
        f.write(",\n".join("    {" + ", ".join(str(v) for v in r) + "}" for r in rows) + "\n};\n")
    return len(rows)


def emit_one(name, repo=None):
    spec, _a, _l, idle, _b = build_named(name, repo)
    info = emit_c_anim(out_c=PORT_SRC / spec["out"], script="port/tools/anim_b3aim/gen_b3aim.py",
                       comment=spec["comment"], symbol=spec["symbol"], init_fn=spec["init_fn"],
                       frames=emitted_frames(name, repo), stock=idle, root_space="engine")
    if name == "guard_flashlight_up":
        info["rays"] = _append_ray_table(name, PORT_SRC / spec["out"])
    info["name"] = name
    return info


def main() -> int:
    for name in sys.argv[1:] or list(SPECS):
        info = emit_one(name)
        print(f"wrote {name}: frames={info['frames']} thud={info['thud']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
