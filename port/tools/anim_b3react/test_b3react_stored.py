#!/usr/bin/env python3
"""Hit reactions (71-75) on the STORED C data (decoded as the game reads it,
root deltas integrated): joint speed / euler-lerp error (loop seams
included), feet on the floor, foot skid, hands / gun clear of head and body
(no deeper than the stock pose each is built on), the per-anim behaviour
(limp asymmetry, one-handed kicks, duck depth, head-first turn order,
reload hand path), start / end on stock idle f0 for the one-shots, break
frames. Prints the numbers for the report."""
from __future__ import annotations

import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "anim_b3idle"))
import numpy as np  # noqa: E402

import gen_b3react as G  # noqa: E402
import idlekit as I  # noqa: E402
import posekit as K  # noqa: E402
import b3keys as B  # noqa: E402
import stored as S  # noqa: E402
import gen_bunk as GB  # noqa: E402
import rootmotion  # noqa: E402
from test_b3idle_stored import hull_pen  # noqa: E402
from gen_death_common import load_stocks  # noqa: E402

bad = 0


def check(ok, msg):
    global bad
    print(("PASS " if ok else "FAIL ") + msg)
    bad += not ok


def part(W, j):
    return I.PARTS[(j, j)] @ W[j][0] + W[j][1]


def pens(W):
    """(forearms / hands into the torso hull, hands into the head, gun line into torso / head / legs)."""
    T, Hd = part(W, 2), part(W, 3)
    arm = max(hull_pen(part(W, j), T) for j in (6, 7, 8, 9))
    head = max(hull_pen(I.hand(W, j), Hd) for j in (8, 9))
    gl = I.gun_line(W, 24)
    gun = max(hull_pen(gl, part(W, j)) for j in (2, 3, 10, 11, 12, 13))
    return arm, head, gun


def common(name, ref):
    loop = G.SPECS[name]["looping"]
    sp, er, at = S.joint_speeds(name, loop)
    check(sp <= 25.0 and er <= 5.0, f"{name}: joints <= {sp:.1f} deg/frame (f{at[0]} j{at[1]}, <= 25), euler lerp <= {er:.2f} deg (<= 5)"
          + (" incl. the loop seam" if loop else ""))
    P = S.poses(name)
    feet = min(float(I.body(p)[:, 1].min()) for p in P)
    check(feet >= -20.0, f"{name}: lowest body vertex {feet:+.1f} raw (>= -20)")
    pr = np.array([pens(K.fk(p)) for p in P])
    rf = np.array([pens(K.fk(q)) for q in ref])
    lim = rf.max(0) + np.array([30.0, 1.0, 10.0])
    check((pr.max(0) <= lim).all(), f"{name}: forearms / hands into the torso {pr[:, 0].max():.0f} raw, hands into the head "
          f"{pr[:, 1].max():.0f}, gun line into body / head / legs {pr[:, 2].max():.0f} (stock base {rf[:, 0].max():.0f} / "
          f"{rf[:, 1].max():.0f} / {rf[:, 2].max():.0f})")
    print(f"INFO {name}: {len(P)} f = {len(P) / 30:.2f} s{' loop' if loop else ''}")
    return P


def skid(frames, bones, planted=None):
    """max X/Z speed (raw/frame) of sole vertices on the floor (< 0.8 cm) in two frames running."""
    P = rootmotion.engine_to_pose(frames)
    out, prev = 0.0, None
    for i, f in enumerate(P):
        V = GB.world_verts(bones, f)
        if prev is not None:
            for j in (14, 15):
                if planted is not None and not planted(i, j):
                    continue
                on = (V[j][:, 1] < 8.0) & (prev[j][:, 1] < 8.0)
                if on.any():
                    out = max(out, float(np.linalg.norm((V[j][on] - prev[j][on])[:, [0, 2]], axis=1).max()))
        prev = V
    return out


def starts_ends_idle(n, ends=True):
    I0 = B.stock("idle")[0]
    fr = S.frames(n)
    dd = [max(min((x - y) % 65536, (y - x) % 65536) for j in range(1, 15) for x, y in zip(f["joints"][j], I0["joints"][j])) * 360 / 65536
          for f in (fr[0], fr[-1])]
    check(max(dd) <= 0.5, f"{n}: f0 and the last frame are stock idle f0 (joints within {dd[0]:.2f} / {dd[1]:.2f} deg)")


def runs(ok):
    out, cur = [], None
    for i, v in enumerate(ok):
        if v:
            cur = [i, i] if cur is None else [cur[0], i]
        elif cur:
            out.append(tuple(cur))
            cur = None
    if cur:
        out.append(tuple(cur))
    return out


def limp(bones):
    n = "guard_limp"
    P = common(n, [B.spose("walking", i) for i in range(0, 37, 3)])
    fr = S.frames(n)
    sk = skid(fr + fr[:2], bones)
    ref = skid(load_stocks("walking")["walking"]["frames_data"], bones)
    check(sk <= 20.0 and sk < ref, f"{n}: sole vertices on the floor skid <= {sk:.1f} raw/frame (<= 20, stock walking {ref:.1f})")
    from anim_fk import s16
    dz = [s16(f["root"][2]) for f in fr]
    print(f"INFO {n}: root travel {sum(dz)} raw per cycle (+Z), {np.mean(dz):.2f} raw/frame (stock walking "
          f"{sum(s16(f['root'][2]) for f in load_stocks('walking')['walking']['frames_data'])} raw / 37 f)")
    # stance per foot from the stored data: sole within 2 cm of the floor
    Pp = rootmotion.engine_to_pose(fr)
    low = {j: [] for j in (14, 15)}
    for f in Pp:
        V = GB.world_verts(bones, f)
        for j in (14, 15):
            low[j].append(float(V[j][:, 1].min()) < 20.0)
    single = {j: sum(1 for i in range(len(fr)) if low[j][i] and not low[29 - j][i]) for j in (14, 15)}
    kr = max(float(p.dd["RT_KNEE"][1]) for p in P) - min(float(p.dd["RT_KNEE"][1]) for p in P)
    kl = max(float(p.dd["LF_KNEE"][1]) for p in P) - min(float(p.dd["LF_KNEE"][1]) for p in P)
    check(single[14] < single[15] and abs(kr) < abs(kl),
          f"{n}: limps on the right: single support right {single[14]} f < left {single[15]} f, right knee range "
          f"{abs(kr):.0f} deg < left {abs(kl):.0f} deg")
    both = [low[14][i] and low[15][i] for i in range(len(fr))]
    print(f"BREAK {n}: double support {runs(both)} (both feet planted; any frame blends, these cleanest)")


def shoulder_hold():
    n = "guard_shoulder_hold"
    P = common(n, [B.spose(*G.SH_BASE)])
    el, kick = [], []
    for i, p in enumerate(P):
        W = K.fk(p)
        d = I.GUN_AX @ W[8][0]
        el.append(math.degrees(math.asin(d[1])))
        kick.append(G._kick(i) > 0.0)
    quiet = [e for e, k in zip(el, kick) if not k]
    check(max(abs(e) for e in quiet) <= 6.0 and max(el) >= 8.0,
          f"{n}: gun level between shots ({min(quiet):+.1f}..{max(quiet):+.1f} deg), kicks up to {max(el):+.1f} deg at f{G.SH_SHOTS}")
    lw = max(float(np.linalg.norm(p.dd[j] - B.spose(*G.SH_BASE).dd[j])) for p in P for j in ("LF_SHOULDER", "LF_ELBOW", "LF_WRIST"))
    check(lw <= 0.5, f"{n}: wounded left arm = stock hit_left_arm f73 cradle (within {lw:.2f} deg)")
    print(f"BREAK {n}: {runs([not k for k in kick])} (between kicks; muzzle flash frames {G.SH_SHOTS})")


def duck(bones):
    n = "guard_duck"
    P = common(n, [B.spose("idle", 0)])
    starts_ends_idle(n)
    y = [p.root[1] for p in P]
    k = int(np.argmin(y))
    check(y[0] - min(y) >= 90.0 and k <= 9, f"{n}: ducks {(y[0] - min(y)) / 10:.1f} cm by f{k} (stock hit_neck: ~10 cm in 6-9 f)")
    fr = S.frames(n)
    sk = skid(fr, bones)
    check(sk <= 3.0, f"{n}: feet planted (sole skid {sk:.1f} raw/frame)")
    near = [abs(yy - y[0]) <= 15.0 for yy in y]
    print(f"BREAK {n}: {runs(near)} (root within 1.5 cm of idle height)")


def head_turn(bones):
    n = "guard_head_turn"
    P = common(n, [B.spose("idle", 0)])
    starts_ends_idle(n)
    yaw = [math.degrees(p.yaw) for p in P]
    W = [K.fk(p) for p in P]

    def heading(R):
        f = np.array([0.0, 0.0, 1.0]) @ R
        return math.degrees(math.atan2(f[0], f[2]))
    hd = [heading(w[3][0]) - heading(W[0][3][0]) for w in W]     # from his own f0 heading (idle chest is ~8 deg left)
    tr = [heading(w[2][0]) - heading(W[0][2][0]) for w in W]

    def first(a, v):
        return next(i for i, x in enumerate(a) if x >= v)
    fh, ft, fp = first(hd, 45.0), first(tr, 45.0), first(yaw, 45.0)
    check(fh < ft < fp and abs(yaw[-1] - G.HT_TURN) <= 0.5,
          f"{n}: head first (45 deg at f{fh}), trunk f{ft}, pelvis / root f{fp}; ends turned {yaw[-1]:.1f} deg (root yaw, right)")
    fr = S.frames(n)
    steps = G.HT_STEPS

    def planted(i, j):
        return not any(a - 1 <= i <= b + 1 for a, b, *_r in steps[j])
    sk = skid(fr, bones, planted)
    check(sk <= 6.0, f"{n}: planted feet skid {sk:.1f} raw/frame outside their steps (pivot on the sole, <= 6)")
    lo = min(s[0] for v in steps.values() for s in v)
    hi = max(s[1] for v in steps.values() for s in v)
    print(f"BREAK {n}: (0, {max(0, first(hd, 2.0) - 1)}) before the head moves, ({hi + 1}, {len(P) - 1}) feet planted "
          f"facing the noise; steps f{lo}-{hi}")


def reload_():
    n = "guard_reload"
    P = common(n, [B.spose("idle", 0)])
    starts_ends_idle(n)
    W = [K.fk(p) for p in P]
    lh = [I.GRIP[9] @ w[9][0] + w[9][1] for w in W]
    dp = min(float(np.linalg.norm(lh[i] - G.RL_POUCH)) for i in range(26, 34))
    gl = [I.gun_line(w, 2) for w in W]

    def well(i):
        a2 = I.GUN_AX @ W[i][8][0]
        dn = np.array([0.0, -1.0, 0.0]) - a2 * (-a2[1])
        dn /= np.linalg.norm(dn)
        return W[i][8][1] - a2 * G.RL_WELL_BACK + dn * G.RL_WELL_DOWN
    dw = float(np.linalg.norm(lh[G.RL_MAG_IN] - well(G.RL_MAG_IN)))
    check(dp <= 30.0 and dw <= 30.0, f"{n}: left hand at the belt pouch ({dp / 10:.1f} cm) and at the mag well at f{G.RL_MAG_IN} ({dw / 10:.1f} cm)")
    W0 = K.fk(B.spose("idle", 0))
    rel = (W0[9][1] - W0[8][1]) @ W0[8][0].T
    on = [float(np.linalg.norm((w[9][1] - w[8][1]) @ w[8][0].T - rel)) <= 40.0 for w in W]
    print(f"BREAK {n}: {runs(on)} (left hand on the gun); cues mag out f{G.RL_MAG_OUT}, mag in f{G.RL_MAG_IN}, slap f{G.RL_SLAP}")


def main() -> int:
    _idle, bones = GB._idle_and_bones()
    limp(bones)
    shoulder_hold()
    duck(bones)
    head_turn(bones)
    reload_()
    print("test_b3react_stored:", "FAIL" if bad else "PASS")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
