#!/usr/bin/env python3
"""Root motion in engine semantics (v25).

The game never reads a root channel as an absolute pose. Per consumed frame
f the real loop (src/game/model.c modelSetAnimFrame2WithChrStuff, the
`pos34 += ...` / `anglecur += angledelta` lines) does:

    d     = (x, z)[f] * scale                (flip: x negated)
    pos  += Ry(h) * d                        x' = x cos h + z sin h
                                             z' = -x sin h + z cos h
    y     = y[f] * scale                     (absolute)
    heading += yaw[f]                        (u16 -> rad; flip: 0x10000 - yaw)

h is header->unk14, which the render side (sub_GAME_7F06D490) refreshes from
unk30 one call late: the delta of frame f is rotated by the heading after
frame f-2 (measured with the rootmotion_v25 harness against the real loop).
Frame 0 is never consumed when an animation starts at 0. Valid at speeds
<= 1 frame per tick (all deaths: 0.5).

Authoring tools (keyanim pins, timber pins, FK, previews) work in POSE space:
absolute root X/Y/Z plus absolute yaw relative to frame 0. pose_to_engine()
converts pose frames to the per-frame deltas the engine expects (with the
f-2 heading lag and integer error feedback, so the integrated engine path
tracks the pose to within rounding); engine_to_pose() is the inverse
integration. Before v25 the generators wrote pose values straight into the
engine stream (41 m of slide and 411 deg of spin for the golden headshot).
"""
from __future__ import annotations

import math
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from anim_fk import s16  # noqa: E402

TAU = 6.2831855
U16 = 65536.0
CHR_SCALE = 0.1        # model scale of guard bodies (modelSetScale 0.1)
# Headroom over the stock deaths' maxima (decoded from the ROM, never fixed
# numbers): travel and per-frame step x1.5; yaw: stock deaths never turn,
# a port death may turn up to one full turn, at most 12 deg per frame.
TRAVEL_FACTOR = 1.5
YAW_TOTAL_MAX = 360.0
YAW_STEP_MAX = 12.0


def _rot(h: float, x: float, z: float) -> tuple[float, float]:
    """Engine rotation (model.c): local (x, z) at heading h -> world."""
    c, s = math.cos(h), math.sin(h)
    return x * c + z * s, -x * s + z * c


def _unrot(h: float, x: float, z: float) -> tuple[float, float]:
    c, s = math.cos(h), math.sin(h)
    return x * c - z * s, x * s + z * c


def _yaw_rad(v: int, flip: bool = False) -> float:
    v = int(v) & 0xFFFF
    if flip and v:
        v = 0x10000 - v
    return v * TAU / U16


def _copy(fr: dict) -> dict:
    out = dict(fr)
    out["root"] = list(fr["root"])
    if "joints" in fr:
        out["joints"] = {k: list(v) for k, v in fr["joints"].items()} if isinstance(fr["joints"], dict) else [list(j) for j in fr["joints"]]
    return out


def pose_to_engine(frames: list[dict]) -> list[dict]:
    """Pose root (absolute X/Z, absolute yaw) -> engine per-frame deltas.

    Frame 0 gets X/Z/yaw 0 (never consumed). Y stays absolute. Each delta is
    rotated into the frame of the heading the engine will use for it (the
    integrated heading after frame f-2) and rounded; the rounding error is fed
    back (the target is always the pose, the reference the integrated path).
    """
    out = [_copy(fr) for fr in frames]
    if not frames:
        return out
    x0, z0 = s16(frames[0]["root"][0]), s16(frames[0]["root"][2])
    # unwrapped pose yaw (u16 steps, each frame change < 180 deg)
    yaw_pose = [0]
    for f in range(1, len(frames)):
        yaw_pose.append(yaw_pose[-1] + s16(int(frames[f]["root"][3]) - int(frames[f - 1]["root"][3])))
    qx = qz = 0.0          # integrated engine position (pose units)
    eyaw = 0               # integrated engine yaw (u16 units, unwrapped)
    heads = [0.0]          # heading after frame f (rad); heads[0] = 0
    for f, fr in enumerate(out):
        if f == 0:
            fr["root"][0] = 0
            fr["root"][2] = 0
            fr["root"][3] = 0
            continue
        hq = heads[f - 2] if f >= 2 else 0.0
        tx = s16(frames[f]["root"][0]) - x0
        tz = s16(frames[f]["root"][2]) - z0
        lx, lz = _unrot(hq, tx - qx, tz - qz)
        ix, iz = int(round(lx)), int(round(lz))
        wx, wz = _rot(hq, ix, iz)
        qx += wx
        qz += wz
        dy = int(yaw_pose[f] - eyaw)
        eyaw += dy
        fr["root"][0] = ix & 0xFFFF
        fr["root"][2] = iz & 0xFFFF
        fr["root"][3] = dy & 0xFFFF
        heads.append(heads[-1] + s16(dy) * TAU / U16)
    return out


def engine_to_pose(frames: list[dict]) -> list[dict]:
    """Integrate engine deltas back into pose space (frame 0 at the origin,
    heading 0). Inverse of pose_to_engine up to rounding."""
    out = [_copy(fr) for fr in frames]
    px = pz = 0.0
    yaw = 0
    heads = [0.0]
    for f, fr in enumerate(out):
        if f == 0:
            fr["root"][0] = fr["root"][2] = fr["root"][3] = 0
            continue
        hq = heads[f - 2] if f >= 2 else 0.0
        wx, wz = _rot(hq, s16(frames[f]["root"][0]), s16(frames[f]["root"][2]))
        px += wx
        pz += wz
        yaw += s16(frames[f]["root"][3])
        heads.append(heads[-1] + s16(frames[f]["root"][3]) * TAU / U16)
        fr["root"][0] = int(round(px)) & 0xFFFF
        fr["root"][2] = int(round(pz)) & 0xFFFF
        fr["root"][3] = yaw & 0xFFFF
    return out


def frames_roots(frames: list[dict]) -> list[list[int]]:
    return [[int(v) & 0xFFFF for v in fr["root"][:4]] for fr in frames]


def engine_sim(roots: list[list[int]], flip: bool = False, scale: float = CHR_SCALE) -> dict:
    """Play stored root values the way the game loop does (one frame per
    tick from frame 0). Returns path, net, max_step, yaw_total (deg, signed),
    max_yaw_step (deg) in world units at `scale`, plus the trace."""
    px = pz = 0.0
    heads = [0.0]
    path = step = ystep = 0.0
    trace = [(0.0, 0.0, 0.0)]
    for f in range(1, len(roots)):
        r = roots[f]
        hq = heads[f - 2] if f >= 2 else 0.0
        x = s16(r[0]) * scale
        z = s16(r[2]) * scale
        if flip:
            x = -x
        wx, wz = _rot(hq, x, z)
        px += wx
        pz += wz
        d = math.hypot(wx, wz)
        path += d
        step = max(step, d)
        a = _yaw_rad(r[3], flip)
        if a > math.pi:
            a -= TAU
        heads.append(heads[-1] + a)
        ystep = max(ystep, abs(math.degrees(a)))
        trace.append((px, pz, heads[-1]))
    return {
        "path": path,
        "net": math.hypot(px, pz),
        "max_step": step,
        "yaw_total": math.degrees(heads[-1]),
        "max_yaw_step": ystep,
        "trace": trace,
    }


def pose_metrics(frames: list[dict], scale: float = CHR_SCALE) -> dict:
    """Intended travel of pose frames (absolute root) at `scale`."""
    path = step = ystep = 0.0
    yaw = 0
    for f in range(1, len(frames)):
        a, b = frames[f - 1]["root"], frames[f]["root"]
        d = math.hypot(s16(b[0]) - s16(a[0]), s16(b[2]) - s16(a[2])) * scale
        path += d
        step = max(step, d)
        dy = s16(int(b[3]) - int(a[3]))
        yaw += dy
        ystep = max(ystep, abs(dy) * 360.0 / U16)
    a, b = frames[0]["root"], frames[-1]["root"]
    return {
        "path": path,
        "net": math.hypot(s16(b[0]) - s16(a[0]), s16(b[2]) - s16(a[2])) * scale,
        "max_step": step,
        "yaw_total": yaw * 360.0 / U16,
        "max_yaw_step": ystep,
    }


# ---- stock limits -----------------------------------------------------------

def stock_death_names(root: Path | None = None) -> list[str]:
    import animfmt
    _d, _e, offs, _eo = animfmt.load_segments(root or Path(__file__).resolve().parents[3])
    return sorted(k for k in offs if k.startswith("death_") and offs[k] is not None)


def stock_limits(root: Path | None = None) -> dict:
    """Maxima over every stock death in the ROM animation table (both
    gunhands): the reference for check_engine_roots. Never hardcoded."""
    import gen_death_common as common
    names = stock_death_names(root)
    stocks = common.load_stocks(*names)
    rows = {}
    lim = {"path": 0.0, "net": 0.0, "max_step": 0.0, "yaw_total": 0.0, "max_yaw_step": 0.0}
    for n in names:
        roots = frames_roots(stocks[n]["frames_data"])
        for flip in (False, True):
            m = engine_sim(roots, flip)
            if not flip:
                rows[n] = m
            for k in lim:
                lim[k] = max(lim[k], abs(m[k]))
    lim["count"] = len(names)
    return {"limits": lim, "rows": rows}


def check_engine_roots(name: str, roots: list[list[int]], lim: dict) -> list[str]:
    errs = []
    for flip in (False, True):
        tag = name + (" (flip)" if flip else "")
        m = engine_sim(roots, flip)
        if m["path"] > lim["path"] * TRAVEL_FACTOR:
            errs.append(f"{tag}: root path {m['path']:.1f} > {lim['path'] * TRAVEL_FACTOR:.1f} (stock max {lim['path']:.1f} x{TRAVEL_FACTOR})")
        if m["net"] > lim["net"] * TRAVEL_FACTOR:
            errs.append(f"{tag}: root net {m['net']:.1f} > {lim['net'] * TRAVEL_FACTOR:.1f} (stock max {lim['net']:.1f} x{TRAVEL_FACTOR})")
        if m["max_step"] > lim["max_step"] * TRAVEL_FACTOR:
            errs.append(f"{tag}: root step {m['max_step']:.1f}/frame > {lim['max_step'] * TRAVEL_FACTOR:.1f} (stock max {lim['max_step']:.1f} x{TRAVEL_FACTOR})")
        ymax = max(YAW_TOTAL_MAX, lim["yaw_total"])
        if abs(m["yaw_total"]) > ymax:
            errs.append(f"{tag}: root yaw {m['yaw_total']:.0f} deg > {ymax:.0f}")
        ysmax = max(YAW_STEP_MAX, lim["max_yaw_step"])
        if m["max_yaw_step"] > ysmax:
            errs.append(f"{tag}: root yaw step {m['max_yaw_step']:.1f} deg/frame > {ysmax:.1f}")
    return errs


# ---- port C blobs -------------------------------------------------------------

def parse_port_c(path: Path) -> dict | None:
    """Decode a generated port_anim_*.c (stream array, descriptor table,
    Init field values) into the stored root values per frame."""
    import animfmt
    s = Path(path).read_text()
    arrs = {}
    for m in re.finditer(r"unsigned char (\w+)\[(\d+)\]\s*=\s*\{(.*?)\};", s, re.S):
        arrs[m.group(1)] = bytes(int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]+", m.group(3)))
    dm = re.search(r"PortAnimBitField \w+_desc\[\d+\]\s*=\s*\{(.*?)\};", s, re.S)
    if not dm:
        return None
    descs = [dict(zip(["bit_offset", "bit_count", "pad", "value_offset"], map(int, t)))
             for t in re.findall(r"\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\s*\}", dm.group(1))]

    def g(field):
        return int(re.search(r"\." + field + r"\s*=\s*(\d+)", s).group(1))

    st = [v for k, v in arrs.items() if k.endswith("_stream")][0]
    n, rb = g("unk04"), g("unk0C")
    roots = [[animfmt.read_root_channel(st, d, rb * f) & 0xFFFF for d in descs[:4]] for f in range(n)]
    return {"name": Path(path).stem.replace("port_anim_", ""), "frames": n, "roots": roots}


if __name__ == "__main__":
    import glob
    root = Path(__file__).resolve().parents[3]
    L = stock_limits(root)["limits"]
    print("stock limits", {k: round(v, 1) for k, v in L.items()})
    for p in sorted(glob.glob(str(root / "port/src/port_anim_*.c"))):
        a = parse_port_c(Path(p))
        if not a:
            continue
        m = engine_sim(a["roots"])
        e = check_engine_roots(a["name"], a["roots"], L)
        print(f"{a['name']:30s} path {m['path']:7.1f} net {m['net']:7.1f} step {m['max_step']:6.1f} "
              f"yaw {m['yaw_total']:8.1f} ystep {m['max_yaw_step']:5.1f} {'FAIL' if e else 'ok'}")
