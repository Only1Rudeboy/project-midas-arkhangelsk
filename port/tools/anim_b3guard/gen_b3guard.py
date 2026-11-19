#!/usr/bin/env python3
"""Bunker 3 guard anims (v25fix stage 4). Style: built on the stock
GoldenEye anims (ROM data, read-only) and keyed like them.

  guard_smoke_idle   54  loop, 163 f = the stock `idle` loop frame for frame
                         (legs, pelvis, torso, right arm and rifle exactly
                         stock); the LEFT hand holds a cigarette: rest at
                         chest height, lift to the lips (10 f, like the
                         one-hand gestures of stock coughing_standing /
                         yawning), 14 f drag (chest rises), lower (10 f),
                         head tips back to exhale, one ash flick (two
                         3-frame beats). Root fixed on the pad.
  guard_grate_react  55  ~1 s: from stock idle f0 a head-only glance up
                         (look_around-style snap, 5 f), then the startle
                         (hit-style 3-frame jolt: shoulders up, knees dip),
                         body and rifle up toward the grate, hold, and down
                         into stock look_around f17 = the stock search
                         entry (chrlvActorLookFlustered plays look_around
                         from f17); the last frame IS look_around f17.

Local frame: facing +Z, root X/Z 0 (fixed), floor Y 0.
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np  # noqa: E402

import b3keys as B  # noqa: E402
import posekit as K  # noqa: E402
import gen_bunk as GB  # noqa: E402
from gen_death_common import PORT_SRC, emit_c_anim  # noqa: E402

SMOKE = json.loads((HERE / "smoke_keys.json").read_text())
ARM = {"LF_SHOULDER": 5, "LF_ELBOW": 7, "LF_WRIST": 9}

# smoking loop timeline (frames of the 163-frame stock idle loop)
N_SMOKE = 163
LIFT0, LIFT1 = 20, 30      # rest -> lips
DRAG1 = 44                 # hold at the lips (drag) to here
LOW1 = 54                  # back at rest
EXHALE = (52, 70)          # head back, smoke out (puff frames for Main)
FLICK = 104                # ash flick: two 2+2-frame beats, 104-112


def _sched(i, pts):
    """piecewise smoothstep through [(frame, value)] (held extremes)."""
    if i <= pts[0][0]:
        return np.asarray(pts[0][1], float)
    for (f0, v0), (f1, v1) in zip(pts, pts[1:]):
        if i <= f1:
            u = B.ss((i - f0) / float(f1 - f0))
            return np.asarray(v0, float) * (1 - u) + np.asarray(v1, float) * u
    return np.asarray(pts[-1][1], float)


def _arm_dd(i):
    w = _sched(i, [(LIFT0, 0.0), (LIFT1, 1.0), (DRAG1, 1.0), (LOW1, 0.0)])
    out = {}
    from scipy.spatial.transform import Rotation, Slerp
    for n, j in ARM.items():
        ra = Rotation.from_matrix(K.rxyz(K.IDLE_EUL[j] + np.radians(SMOKE["rest"][n])).T)
        rb = Rotation.from_matrix(K.rxyz(K.IDLE_EUL[j] + np.radians(SMOKE["mouth"][n])).T)
        r = Slerp([0, 1], Rotation.concatenate([ra, rb]))([float(w)])[0]
        _u, e = GB._u16_of_rot(r.as_matrix().T, list(K.IDLE_EUL[j] + np.radians(SMOKE["rest"][n])))
        out[j] = np.array(e)
    # ash flick: two quick 3-frame beats of the wrist (+ forearm)
    fl = _sched(i, [(FLICK, 0.0), (FLICK + 2, 1.0), (FLICK + 4, 0.0), (FLICK + 6, 0.7), (FLICK + 8, 0.0)])
    out[9] = out[9] + np.radians([0.0, 0.0, 22.0]) * fl
    out[7] = out[7] + np.radians([0.0, 6.0, 0.0]) * fl
    return out


def build_smoke():
    st = B.stock("idle")
    assert len(st) == N_SMOKE
    e0 = {j: B.joint_eul(st[0], j) for j in range(16)}
    frames = []
    for i in range(N_SMOKE):
        fr = GB._copy(st[i])
        fr["root"][0] = fr["root"][2] = fr["root"][3] = 0
        arm = _arm_dd(i)
        for j, e in arm.items():  # key arm + the stock idle's own micro motion
            B.set_joint(fr, j, e + (B.joint_eul(st[i], j) - e0[j]))
        neck = _sched(i, [(LIFT0 + 2, 0.0), (LIFT1, SMOKE["mouth_neck"][0]), (DRAG1, SMOKE["mouth_neck"][0]),
                          (EXHALE[0], -9.0), (EXHALE[1] + 6, -9.0), (EXHALE[1] + 18, 0.0)])
        back = _sched(i, [(LIFT1, 0.0), (DRAG1 - 2, -2.0), (EXHALE[0] + 4, 0.0)])  # chest rises on the drag
        B.set_joint(fr, 3, B.joint_eul(st[i], 3) + np.radians([neck if np.ndim(neck) == 0 else float(neck), 0.0, 0.0]))
        B.set_joint(fr, 2, B.joint_eul(st[i], 2) + np.radians([float(back), 0.0, 0.0]))
        frames.append(fr)
    frames.append(GB._copy(frames[0]))  # wrap pose (looping: N + 1)
    return frames


GRATE = json.loads((HERE / "grate_keys.json").read_text())
N_GRATE = 32
LEGS = ["RT_HIP", "LF_HIP", "RT_KNEE", "LF_KNEE", "RT_ANKLE", "LF_ANKLE"]
# foot steps back into the look_around stance during the startle:
# (ankle, lift frame window) -- RT f10-15, LF f13-18, 4 cm foot lift
STEPS = {14: (10, 15), 15: (13, 18)}
LIFT = 40.0


def _with(p, dd=None, root_y=None):
    q = p.copy()
    for n, v in (dd or {}).items():
        q.dd[n] = q.dd.get(n, np.zeros(3)) + np.asarray(v, float)
    if root_y is not None:
        q.root = np.array([0.0, float(root_y), 0.0])
    return q


def _up_key(tag):
    la = B.spose("look_around", 17)
    k = GRATE[tag]
    q = _with(la, {"BACK": k["back"], "NECK": k["neck"]})
    for n, v in k["dd"].items():
        q.dd[n] = np.asarray(v, float)
    return q


def _blend(pa, pb, t):
    from scipy.spatial.transform import Rotation, Slerp
    qa, qb = B.quats(pa), B.quats(pb)
    q = np.stack([Slerp([0, 1], Rotation.from_quat(np.stack([qa[j], qb[j]])))([t])[0].as_quat() for j in range(15)])
    return B.from_quats(q, pa.root * (1 - t) + pb.root * t, pa)


def _legs_blend(pa, pb, t):
    from scipy.spatial.transform import Rotation, Slerp
    q = pa.copy()
    for n in LEGS:
        j = K.JID[n]
        ra = Rotation.from_matrix(K.rxyz(pa.eul(j)).T)
        rb = Rotation.from_matrix(K.rxyz(pb.eul(j)).T)
        r = Slerp([0, 1], Rotation.concatenate([ra, rb]))([t])[0]
        _u, e = GB._u16_of_rot(r.as_matrix().T, list(pa.eul(j)))
        d = np.degrees(np.array(e) - K.IDLE_EUL[j])
        q.dd[n] = pa.dd[n] + ((d - pa.dd[n] + 180.0) % 360.0 - 180.0)
    return q


def build_grate():
    idle0, la17 = B.spose("idle", 0), B.spose("look_around", 17)
    idle0.root[[0, 2]] = 0.0
    la17.root[[0, 2]] = 0.0
    y0, y1 = idle0.root[1], la17.root[1]
    glance = _with(idle0, {"NECK": [-28.0, 0.0, 0.0]})
    up, settle = _up_key("up"), _up_key("settle")
    startle = _with(_blend(glance, up, 0.3), {"BACK": [-4.0, 0.0, 0.0], "NECK": [-4.0, 0.0, 0.0]}, y0 - 35.0)
    keys = [(0, idle0), (5, glance), (8, glance), (11, startle), (16, _with(up, root_y=y1 - 8.0)),
            (22, _with(settle, root_y=y1 - 3.0)), (29, la17), (N_GRATE - 1, la17)]
    ref = B.keyed(keys, N_GRATE)
    W0, W1 = K.fk(idle0), K.fk(la17)
    out = []
    prev = None
    for f, r in enumerate(ref):
        if f == 0 or f >= 29:
            out.append((idle0 if f == 0 else la17).copy())
            prev = out[-1]
            continue
        tg = {}
        for j, (s0, s1) in STEPS.items():
            u = B.ss((f - s0) / float(s1 - s0))
            pos = W0[j][1] * (1 - u) + W1[j][1] * u
            pos = pos + np.array([0.0, LIFT * math.sin(math.pi * u), 0.0])
            from scipy.spatial.transform import Rotation, Slerp
            Rr = Slerp([0, 1], Rotation.from_matrix(np.stack([W0[j][0].T, W1[j][0].T])))([u])[0].as_matrix().T
            tg[j] = (pos, Rr)

        def cost(p, tg=tg):
            W = K.fk(p)
            res = []
            for j, (pos, Rr) in tg.items():
                res.append(1.0 * (W[j][1] - pos))
                res.append(200.0 * (W[j][0] - Rr).ravel())
            return res
        seed = r.copy()
        if prev is not None:
            for n in LEGS:
                seed.dd[n] = prev.dd[n].copy()
        p, _c = K.solve(seed, cost, joints=LEGS, base=False, root=(False, False, False), reg=0.02, reg_to=seed, nfev=200)
        w = B.ss((f - 18) / 6.0)  # after the steps: hand the legs back to the keyed look_around legs
        if w > 0:
            p = _legs_blend(p, r, w)
        out.append(p)
        prev = p
    return out


SPECS = {
    "guard_smoke_idle": dict(symbol="port_anim_guard_smoke_idle", init_fn="portAnimGuardSmokeIdleInit",
                             out="port_anim_guard_smoke_idle.c", looping=True, build=build_smoke,
                             comment="Looping smoke break (stock idle loop + left-hand cigarette: lift to the lips, "
                                     "drag, exhale with the head back, ash flick); root fixed on the pad."),
    "guard_grate_react": dict(symbol="port_anim_guard_grate_react", init_fn="portAnimGuardGrateReactInit",
                              out="port_anim_guard_grate_react.c", looping=False, build=build_grate,
                              comment="Falling-grate reaction (Bunker 3): head-only glance up, startle with a half "
                                      "step back, body and rifle up to the grate, ends on stock look_around f17 "
                                      "(search entry)."),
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


def emit_one(name, repo=None):
    spec, _a, _l, idle, _b = build_named(name, repo)
    info = emit_c_anim(out_c=PORT_SRC / spec["out"], script="port/tools/anim_b3guard/gen_b3guard.py",
                       comment=spec["comment"], symbol=spec["symbol"], init_fn=spec["init_fn"],
                       frames=emitted_frames(name, repo), stock=idle, root_space="engine")
    info["name"] = name
    return info


def main() -> int:
    for name in sys.argv[1:] or list(SPECS):
        info = emit_one(name)
        print(f"wrote {name}: frames={info['frames']} thud={info['thud']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
