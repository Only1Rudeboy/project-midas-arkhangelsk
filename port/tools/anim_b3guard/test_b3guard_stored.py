#!/usr/bin/env python3
"""SMOKE_IDLE (54) and GRATE_REACT (55) on the STORED C data (decoded as the
game reads it, root deltas integrated; chr at the origin facing +Z, floor
Y 0): joint speed / euler-lerp error, feet, root fixed, the stock frames
they are built from (idle, look_around f17), cigarette at the lips, the
smoker's mesh extent per frame range (for Main's icam0b silhouette) and
the breath-puff frames."""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np  # noqa: E402

import b3keys as B  # noqa: E402
import gen_b3guard as G  # noqa: E402
import gen_bunk as GB  # noqa: E402
from anim_fk import s16  # noqa: E402
from check_stored import parse_c  # noqa: E402
import rootmotion  # noqa: E402
import test_bunk_stored as TB  # noqa: E402

BG = 18.542  # raw per BG
FOOT_TOL = -20.0


_HEAD = None


def _head_model():
    """Stock guard head (headjoe) vertices in the head joint frame."""
    global _HEAD
    if _HEAD is None:
        import re
        t = (GB.REPO / "assets/obseg/chr/headjoe/Model.c").read_text()
        vs = [tuple(int(a) for a in m) for v in re.finditer(r"Vertex (Vertex_0x\w+)\[\w+\]\s*=\s*\{(.*?)\n\};", t, re.S)
              for m in re.findall(r"\{\s*\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\}", v.group(2))]
        _HEAD = np.array(vs, float)
    return _HEAD


def silhouette(bones, fr):
    """Body mesh for extents: the shoulder parts' seam vertices (stored in
    the torso frame, |local y| > 120) go through the BACK matrix, and the
    head placeholder is replaced by the stock guard head model."""
    per = GB.per_parts()
    m = {k: np.array(v) for k, v in GB.wmats(bones, fr).items()}
    out = []
    for j, L in per.items():
        L = np.asarray(L, float)
        if j == 3:
            L = _head_model()
        if j in (4, 5):
            seam = np.abs(L[:, 1]) > 120.0
            out.append(L[seam] @ m[2][:3, :3] + m[2][3, :3])
            L = L[~seam]
        out.append(L @ m[j][:3, :3] + m[j][3, :3])
    return np.concatenate(out)


def raw(name):
    return parse_c(GB.PORT_SRC / f"port_anim_{name}.c")


def same(a, b, joints, tol=2):
    return max(min((x - y) % 65536, (y - x) % 65536) for j in joints for x, y in zip(a["joints"][j], b["joints"][j])) <= tol


def main() -> int:
    _idle, bones = GB._idle_and_bones()
    bad = 0

    def check(ok, msg):
        nonlocal bad
        print(("PASS " if ok else "FAIL ") + msg)
        bad += not ok

    for n in ("guard_smoke_idle", "guard_grate_react"):
        sp, er = TB.joint_speeds(n)
        check(sp <= 25.0 and er <= 5.0, f"{n}: joints turn <= {sp:.1f} deg/frame (<= 25), euler lerp error <= {er:.1f} deg (<= 5)")
        fr = raw(n)["frames"]
        moved = max(abs(s16(f["root"][c])) for f in fr for c in (0, 2, 3))
        check(moved == 0, f"{n}: root X/Z/yaw fixed on the pad every frame (max delta {moved})")
        P = rootmotion.engine_to_pose(fr)
        feet = [min(float(V[j][:, 1].min()) for j in (14, 15)) for V in (GB.world_verts(bones, f) for f in P)]
        body = [min(float(V[:, 1].min()) for V in GB.world_verts(bones, f).values()) for f in P]
        check(min(feet) >= FOOT_TOL and min(body) >= FOOT_TOL,
              f"{n}: foot mesh {min(feet):+.1f}..{max(feet):+.1f} raw vs the floor, lowest body vertex {min(body):+.1f} (>= {FOOT_TOL:.0f})")

    # ---- smoke: stock idle frame for frame outside the left arm / neck / back
    st = B.stock("idle")
    S = raw("guard_smoke_idle")["frames"]
    keep = [1, 4, 6, 8, 10, 11, 12, 13, 14, 15]  # BASE, right arm (rifle), legs
    check(len(S) == len(st) and all(same(S[i], st[i], keep) for i in range(len(st))),
          f"guard_smoke_idle: BASE, right arm + rifle and legs == stock idle on all {len(st)} frames")
    check(all(abs(s16(S[i]["root"][1]) - s16(st[i]["root"][1])) <= 1 for i in range(len(st))), "guard_smoke_idle: root Y == stock idle")
    SP = rootmotion.engine_to_pose(S)
    lips = []
    for i in range(G.LIFT1, G.DRAG1 + 1):
        W = GB.wmats(bones, SP[i])
        R = np.array([[W[3][r][c] for c in range(3)] for r in range(3)])
        t = np.array([W[3][3][c] for c in range(3)])
        R9 = np.array([[W[9][r][c] for c in range(3)] for r in range(3)])
        t9 = np.array([W[9][3][c] for c in range(3)])
        fing = np.array([-110.0, 20.0, 0.0]) @ R9 + t9
        mouth = B.MOUTH @ R + t
        lips.append(float(np.linalg.norm(fing - mouth)))
    check(max(lips) <= 80.0, f"guard_smoke_idle: cigarette fingers {min(lips) / 10:.1f}..{max(lips) / 10:.1f} cm from the lips "
          f"f{G.LIFT1}-{G.DRAG1} (cigarette ~5 cm long)")
    rngs = [("rest", list(range(0, G.LIFT0)) + list(range(G.LOW1, G.FLICK)) + list(range(G.FLICK + 9, len(S)))),
            ("lift/drag/lower", list(range(G.LIFT0, G.LOW1))), ("ash flick", list(range(G.FLICK, G.FLICK + 9))),
            ("whole loop", list(range(len(S))))]
    print("EXTENT guard_smoke_idle mesh from the root (chr local: +X = his RIGHT, -X = his left, +Z = facing), BG (raw):")
    for tag, fs in rngs:
        V = np.concatenate([silhouette(bones, SP[i]) for i in fs])
        xs0, xs1, zs0, zs1 = V[:, 0].min(), V[:, 0].max(), V[:, 2].min(), V[:, 2].max()
        print(f"  {tag:16s} {len(fs):3d} f (f{fs[0]}..f{fs[-1]}): X {xs0 / BG:+.1f}..{xs1 / BG:+.1f} ({xs0:+.0f}..{xs1:+.0f}), "
              f"forward +Z {zs1 / BG:.1f} ({zs1:.0f}), behind {zs0 / BG:+.1f} ({zs0:+.0f})")
    Vi = silhouette(bones, B.stock("idle")[0])
    print(f"  (stock idle f0 for comparison: X {Vi[:, 0].min() / BG:+.1f}..{Vi[:, 0].max() / BG:+.1f}, forward {Vi[:, 2].max() / BG:.1f}, "
          f"behind {Vi[:, 2].min() / BG:+.1f}; no rifle model in these numbers)")
    # ---- grate reaction
    R = raw("guard_grate_react")["frames"]
    la = B.stock("look_around")
    allj = list(range(1, 16))
    check(same(R[0], st[0], allj, 1) and s16(R[0]["root"][1]) == s16(st[0]["root"][1]), "guard_grate_react f0 == stock idle f0")
    def rots_equal(a, b, tol=0.2):
        return max(np.degrees(np.arccos(np.clip((np.trace(GB._rot_of_u16(a["joints"][j]).T @ GB._rot_of_u16(b["joints"][j])) - 1) / 2, -1, 1)))
                   for j in allj) <= tol
    check(rots_equal(R[-1], la[17]) and abs(s16(R[-1]["root"][1]) - s16(la[17]["root"][1])) <= 1,
          f"guard_grate_react f{len(R) - 1} == stock look_around f17 (search entry), root Y {s16(R[-1]['root'][1])} vs {s16(la[17]['root'][1])}")
    head_only = all(same(R[i], st[0], [j for j in allj if j != 3], 1) for i in range(0, 9))
    check(head_only, "guard_grate_react f0-8: head-only glance (every joint but NECK == idle f0)")
    RP = rootmotion.engine_to_pose(R)
    W5 = GB.wmats(bones, RP[5])
    up = W5[3][2][1]
    print(f"INFO guard_grate_react: {len(R)} frames = {len(R) / 30.0:.2f} s at 30 fps; head forward Y at f5 {up:+.2f} (glance up)")
    # feet planted outside the steps
    def ankles(f):
        W = GB.wmats(bones, f)
        return [np.array([W[j][3][0], W[j][3][2]]) for j in (14, 15)]
    a0, a1 = ankles(RP[0]), ankles(RP[-1])
    slide = 0.0
    for i, f in enumerate(RP):
        a = ankles(f)
        for k, j in enumerate((14, 15)):
            s0, s1 = G.STEPS[j]
            ref = a0[k] if i <= s0 else (a1[k] if i >= s1 else None)
            if ref is not None:
                slide = max(slide, float(np.linalg.norm(a[k] - ref)))
    check(slide <= 15.0, f"guard_grate_react: planted feet slide <= {slide:.1f} raw outside the two steps (<= 15)")
    print("BREATH puff frames (stock idle has no breathing motion: shoulders vs pelvis vary 0.8 mm):")
    print("  smoke loop: smoke exhale f52-70 (main puff), breath puffs f0, f81 suggested; mouth = head joint + "
          f"({B.MOUTH[0]:.0f}, {B.MOUTH[1]:.0f}, {B.MOUTH[2]:.0f}) raw in the head joint frame")
    print("test_b3guard_stored:", "FAIL" if bad else "PASS")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
