#!/usr/bin/env python3
"""Reconstruct the accumulated root path from exported engine deltas.

Authored absolute XZ/yaw is converted to per-frame deltas, the C blob is
decoded, and both are accumulated the same way as model.c (f-2 heading
lag, add rotated X/Z, replace Y, add yaw). Not the game.
"""
from __future__ import annotations

import math
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
CONV = HERE.parent / "anim_converter"
REPO = HERE.parents[2]
sys.path.insert(0, str(CONV))
sys.path.insert(0, str(HERE))

import animfmt  # noqa: E402
from anim_fk import s16, u16_wrap  # noqa: E402
from gen_death_common import WIDE_ROOT_CHANNELS, load_stocks  # noqa: E402
from gen_water import BUILDERS, SPECS, build_named  # noqa: E402
from root_motion import (  # noqa: E402
    ENGINE_FROM_RAW,
    STOCK_MAX_ENGINE_STEP,
    accumulate_deltas,
    authored_to_deltas,
    path_error,
    path_of,
    pos_xyz,
    yaw_deg_of,
)

MAX_XZ = 6.0
MAX_Y = 1.5
MAX_YAW = 0.6

# Per-anim engine-unit step targets (raw * 0.1). Struggle is ~0;
# climb_out is a small forward then 0; drown has no XZ travel.
STEP_TARGET = {
    "guard_wade": (1.5, 2.5),
    "guard_swim_surface": (1.4, 4.0),  # pulsed around 2.5
    "guard_swim_struggle": (0.0, 0.4),
    "guard_climb_out": (0.0, 5.0),
    "death_drown": (0.0, 0.4),
}


def _parse_c_blob(path: Path) -> dict:
    text = path.read_text()
    arrs = {}
    for m in re.finditer(
        r"unsigned char (\w+)\[(\d+)\]\s*=\s*\{(.*?)\};", text, re.S
    ):
        arrs[m.group(1)] = bytes(
            int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]+", m.group(3))
        )
    n = int(re.search(r"\.unk04 = (\d+)", text).group(1))
    width = int(re.search(r"\.unk06 = (\d+)", text).group(1))
    rootbits = int(re.search(r"\.unk0C = (\d+)", text).group(1))
    framebits = int(re.search(r"\.unk0E = (\d+)", text).group(1))
    frames = [v for k, v in arrs.items() if k.endswith("_frames")][0]
    stream = [v for k, v in arrs.items() if k.endswith("_stream")][0]
    return {
        "n": n,
        "width": width,
        "rootbits": rootbits,
        "framebits": framebits,
        "frames": frames,
        "stream": stream,
    }


def _decode_c(path: Path, stock_idle: dict) -> list[dict]:
    blob = _parse_c_blob(path)
    decoded = []
    for f in range(blob["n"]):
        root = [
            animfmt.read_root_channel(blob["stream"], d, blob["rootbits"] * f)
            & 0xFFFF
            for d in WIDE_ROOT_CHANNELS
        ]
        decoded.append({"root": root, "joints": [[0, 0, 0] for _ in range(16)]})
    return decoded


def intended_path(authored, looping):
    n = len(authored) - 1 if looping else len(authored)
    pts = []
    for i in range(n):
        x, y, z = pos_xyz(authored[i])
        pts.append((x, y, z, yaw_deg_of(authored[i])))
    return pts


def check_one(name: str, stock_idle: dict) -> int:
    spec, authored, looping, idle, _ = build_named(name)
    deltas = authored_to_deltas(authored, looping=looping)
    if looping:
        acc = accumulate_deltas(deltas)
        ix, iy, iz = pos_xyz(authored[0])
        ih = yaw_deg_of(authored[0])
        gx, gy, gz, gh = acc[0]["accum"]
        shifted = []
        for fr in acc:
            x, y, z, h = fr["accum"]
            shifted.append((x - gx + ix, y, z - gz + iz, h - gh + ih))
        got = shifted
    else:
        got = path_of(accumulate_deltas(deltas))
    want = intended_path(authored, looping)
    err = path_error(want, got)
    bad = 0
    if not err["ok"]:
        print(f"FAIL {name}: {err}")
        return 1
    if err["max_xz"] > MAX_XZ or err["max_y"] > MAX_Y or err["max_yaw_deg"] > MAX_YAW:
        print(f"FAIL {name}: memory path error {err}")
        bad = 1
    else:
        print(
            f"PASS {name}: memory path max_xz={err['max_xz']:.2f} "
            f"max_y={err['max_y']:.2f} max_yaw={err['max_yaw_deg']:.3f} "
            f"n={err['n']}"
        )

    src = REPO / "port" / "src" / spec["out"]
    if not src.exists():
        print(f"FAIL {name}: missing {src}")
        return 1
    decoded = _decode_c(src, stock_idle)
    if len(decoded) != len(deltas):
        print(f"FAIL {name}: C frames {len(decoded)} != {len(deltas)}")
        return 1
    max_d = 0
    for i, (a, b) in enumerate(zip(deltas, decoded)):
        for c in range(4):
            da = a["root"][c] & 0xFFFF
            db = b["root"][c] & 0xFFFF
            d = min((da - db) & 0xFFFF, (db - da) & 0xFFFF)
            if c < 3:
                d = abs(s16(da) - s16(db))
            if d > max_d:
                max_d = d
    if max_d > 0:
        print(f"FAIL {name}: C root channels differ from exported deltas (max {max_d})")
        bad = 1
    else:
        print(f"PASS {name}: C blob root channels match exported deltas ({len(decoded)} frames)")

    c_acc = path_of(accumulate_deltas(decoded))
    mem_acc = path_of(accumulate_deltas(deltas))
    err2 = path_error(mem_acc, c_acc)
    if not err2["ok"] or err2["max_xz"] > 0.01 or err2["max_y"] > 0.01 or err2["max_yaw_deg"] > 0.01:
        print(f"FAIL {name}: C accumulated path != memory path {err2}")
        bad = 1
    else:
        print(f"PASS {name}: C accumulated path matches memory path")

    if not looping:
        r0 = decoded[0]["root"]
        if s16(r0[0]) != 0 or s16(r0[2]) != 0 or (r0[3] & 0xFFFF) != 0:
            print(f"FAIL {name}: frame 0 X/Z/yaw are not zero: {r0}")
            bad = 1
        else:
            print(f"PASS {name}: frame 0 X/Z/yaw are zero")
        # End hold: last frames have no XZ/yaw motion.
        tail_n = 8 if name == "death_drown" else 6
        tail = decoded[-tail_n:]
        creep = any(
            s16(fr["root"][0]) != 0
            or s16(fr["root"][2]) != 0
            or (fr["root"][3] & 0xFFFF) != 0
            for fr in tail
        )
        if creep:
            print(f"FAIL {name}: last {tail_n} frames still have X/Z/yaw motion")
            bad = 1
        else:
            print(f"PASS {name}: last {tail_n} frames have no X/Z/yaw motion")
    else:
        r0 = decoded[0]["root"]
        mag0 = math.hypot(s16(r0[0]), s16(r0[2])) * ENGINE_FROM_RAW
        lo, hi = STEP_TARGET[name]
        # Travel loops must have a real wrap step; zero-travel loops must
        # wrap at ~0 (not a hitch, the intended stand-in-place step).
        if name == "guard_swim_struggle":
            if mag0 > hi:
                print(f"FAIL {name}: struggle wrap step {mag0:.2f} > {hi}")
                bad = 1
            else:
                print(f"PASS {name}: looping frame 0 wrap delta ~0 ({mag0:.2f})")
        else:
            if mag0 < lo:
                print(
                    f"FAIL {name}: looping frame 0 wrap delta {mag0:.2f} "
                    f"below target {lo}-{hi} (seam hitch)"
                )
                bad = 1
            else:
                print(
                    f"PASS {name}: looping frame 0 wrap delta "
                    f"xz=({s16(r0[0])},{s16(r0[2])}) = {mag0:.2f} engine"
                )

    steps = []
    for i, fr in enumerate(deltas):
        mag = math.hypot(s16(fr["root"][0]), s16(fr["root"][2])) * ENGINE_FROM_RAW
        steps.append((mag, i))
    max_e, max_i = max(steps)
    if max_e > STOCK_MAX_ENGINE_STEP:
        print(
            f"FAIL {name}: max |dXZ| {max_e:.2f} engine units/frame "
            f"(raw {max_e / ENGINE_FROM_RAW:.1f}) at frame {max_i} "
            f"> stock cap {STOCK_MAX_ENGINE_STEP}"
        )
        bad = 1
    else:
        print(
            f"PASS {name}: max |dXZ| {max_e:.2f} engine units/frame "
            f"(raw {max_e / ENGINE_FROM_RAW:.1f}, cap {STOCK_MAX_ENGINE_STEP})"
        )

    lo, hi = STEP_TARGET[name]
    if name == "guard_climb_out":
        # Small forward onto the ledge, then a still end. No frame above hi.
        over = [s for s in steps if s[0] > hi]
        if over:
            print(f"FAIL {name}: {len(over)} frames above climb cap {hi} (e.g. f{over[0][1]}={over[0][0]:.2f})")
            bad = 1
        else:
            moving = [s for s in steps if s[0] > 0.05]
            print(
                f"PASS {name}: climb |dXZ| max {max_e:.2f}, "
                f"{len(moving)} moving frames, end still"
            )
    elif name == "death_drown":
        over = [s for s in steps if s[0] > hi]
        if over:
            print(f"FAIL {name}: drown XZ should stay ~0, got {over[0]}")
            bad = 1
        else:
            print(f"PASS {name}: drown |dXZ| max {max_e:.2f} (target ~0)")
        # Root Y is absolute and must stay at the first frame's Y (neutral).
        ys = [s16(fr["root"][1]) for fr in deltas]
        if max(ys) - min(ys) > 1:
            print(f"FAIL {name}: root Y is not constant ({min(ys)}..{max(ys)})")
            bad = 1
        else:
            print(f"PASS {name}: root Y constant at {ys[0]} (Main owns buoyancy)")
    else:
        bad_steps = [s for s in steps if not (lo - 1e-6 <= s[0] <= hi + 1e-6)]
        if bad_steps:
            print(
                f"FAIL {name}: {len(bad_steps)} frames outside target "
                f"{lo}-{hi} engine units/frame "
                f"(e.g. f{bad_steps[0][1]} = {bad_steps[0][0]:.2f})"
            )
            bad = 1
        else:
            mean = sum(s[0] for s in steps) / len(steps)
            print(
                f"PASS {name}: all {len(steps)} steps in {lo}-{hi} "
                f"engine units/frame (mean {mean:.2f})"
            )
    return bad


def _blank(n=16):
    return {"root": [0, 1083, 0, 0], "joints": [[0, 0, 0] for _ in range(n)], "yaw_deg": 0.0}


def check_f2_heading() -> int:
    frames = []
    for i, (x, z, yaw) in enumerate([
        (0, 0, 0.0),
        (0, 0, 90.0),
        (0, 50, 90.0),
        (0, 100, 90.0),
    ]):
        fr = _blank()
        fr["root"][0] = u16_wrap(int(round(x)))
        fr["root"][1] = 1083
        fr["root"][2] = u16_wrap(int(round(z)))
        fr["yaw_deg"] = yaw
        frames.append(fr)
    deltas = authored_to_deltas(frames, looping=False)
    d2x, d2z = s16(deltas[2]["root"][0]), s16(deltas[2]["root"][2])
    if abs(d2x) > 2 or abs(d2z - 50) > 2:
        print(f"FAIL f2_heading: frame 2 local delta is ({d2x},{d2z}), want (0,50)")
        return 1
    acc = accumulate_deltas(deltas)
    x, _y, z, h = acc[2]["accum"]
    if abs(x) > 2 or abs(z - 50) > 2 or abs(((h - 90) + 180) % 360 - 180) > 0.6:
        print(f"FAIL f2_heading: accumulated frame 2 is ({x:.1f},{z:.1f},yaw={h:.1f})")
        return 1
    print("PASS f2_heading: XZ of frame f is rotated by the heading of frame f-2")
    return 0


def main() -> int:
    stock = load_stocks("idle")["idle"]
    bad = check_f2_heading()
    for name in BUILDERS:
        bad += check_one(name, stock)
    print("test_root_path:", "PASS" if not bad else f"{bad} FAIL")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
