#!/usr/bin/env python3
"""Reconstruct the accumulated root path from exported engine deltas.

Authored absolute XZ/yaw is converted to per-frame deltas, the C blob is
decoded, and both are accumulated the same way as model.c (add rotated
X/Z, replace Y, add yaw). The reconstructed path must match the intended
trajectory within rounding tolerance. Not the game.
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
from anim_fk import s16  # noqa: E402
from gen_death_common import WIDE_ROOT_CHANNELS, WIDE_ROOT_BITS, load_stocks  # noqa: E402
from gen_takedown import BUILDERS, SPECS, build_named  # noqa: E402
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
from anim_fk import u16_wrap  # noqa: E402

# Rounding of s16 deltas can drift a little over a long fall; a couple of
# units is well under a centimetre at typical chr scale.
MAX_XZ = 6.0
MAX_Y = 1.5
MAX_YAW = 0.6

# Main's rootmotion_v25 unit: raw s16 * 0.1. Stock running cap is 12.6.
# Drag loops should sit at ~3-4 engine units/frame.
DRAG_ENGINE_MIN = 2.5
DRAG_ENGINE_MAX = 4.5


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
    """Decode root channels from the emitted C blob (joints unused here)."""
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
    """World path the converted deltas should reconstruct.

    Non-loop: starts at P[0] (typically the origin after _origin_rel).
    Loop: accumulate from a start such that frame 0 lands on P[0].
    """
    n = len(authored) - 1 if looping else len(authored)
    pts = []
    for i in range(n):
        x, y, z = pos_xyz(authored[i])
        pts.append((x, y, z, yaw_deg_of(authored[i])))
    return pts


def check_one(name: str, stock_idle: dict) -> int:
    spec, authored, looping, idle, _ = build_named(name)
    deltas = authored_to_deltas(authored, looping=looping)
    # Path from in-memory conversion
    if looping:
        acc = accumulate_deltas(deltas)
        # Shift so frame 0 matches authored P[0]
        ix, iy, iz, ih = pos_xyz(authored[0]) + (yaw_deg_of(authored[0]),) if False else (*pos_xyz(authored[0]), yaw_deg_of(authored[0]))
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

    # Decode the emitted C and compare to the in-memory deltas (and path).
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

    # Non-loop: frame 0 X/Z/yaw must be 0 so the start does not jump.
    # End of a held death: last few XZ/yaw deltas must be 0 (no creep).
    if not looping:
        r0 = decoded[0]["root"]
        if s16(r0[0]) != 0 or s16(r0[2]) != 0 or (r0[3] & 0xFFFF) != 0:
            print(f"FAIL {name}: frame 0 X/Z/yaw are not zero: {r0}")
            bad = 1
        else:
            print(f"PASS {name}: frame 0 X/Z/yaw are zero")
        if name.endswith("_victim"):
            tail = decoded[-6:]
            creep = any(
                s16(fr["root"][0]) != 0
                or s16(fr["root"][2]) != 0
                or (fr["root"][3] & 0xFFFF) != 0
                for fr in tail
            )
            if creep:
                print(f"FAIL {name}: last 6 frames still have X/Z/yaw motion")
                bad = 1
            else:
                print(f"PASS {name}: last 6 frames have no X/Z/yaw motion")
    else:
        # Loop wrap: frame 0 delta is a real step, not zero (stock walking style).
        r0 = decoded[0]["root"]
        if s16(r0[0]) == 0 and s16(r0[2]) == 0:
            print(f"FAIL {name}: looping frame 0 XZ delta is zero (seam hitch)")
            bad = 1
        else:
            print(
                f"PASS {name}: looping frame 0 wrap delta "
                f"xz=({s16(r0[0])},{s16(r0[2])})"
            )

    # Engine-unit step cap (raw * 0.1). Anything above stock running
    # (12.6) fails Main's rootmotion_v25 / modelTickAnim harness.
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
    if looping:
        bad_drag = [s for s in steps if not (DRAG_ENGINE_MIN <= s[0] <= DRAG_ENGINE_MAX)]
        if bad_drag:
            print(
                f"FAIL {name}: {len(bad_drag)} frames outside drag target "
                f"{DRAG_ENGINE_MIN}-{DRAG_ENGINE_MAX} engine units/frame "
                f"(e.g. f{bad_drag[0][1]} = {bad_drag[0][0]:.2f})"
            )
            bad = 1
        else:
            print(
                f"PASS {name}: all {len(steps)} loop steps in "
                f"{DRAG_ENGINE_MIN}-{DRAG_ENGINE_MAX} engine units/frame "
                f"(target 3-4)"
            )
    return bad


def _blank(n=16):
    return {"root": [0, 1083, 0, 0], "joints": [[0, 0, 0] for _ in range(n)], "yaw_deg": 0.0}


def check_f2_heading() -> int:
    """Encode must use H[f-2], not H[f-1], matching modelTickAnim.

    Turn 90 deg in place on frame 1, then translate world +Z on frame 2.
    Frame 2's delta is rotated by the start heading (0), so the stored
    local delta is (0, +50), not the (-50, 0) you would get from H[1].
    """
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
    # f-2 (heading 0): local = (0, 50). f-1 (heading 90): local = (-50, 0).
    if abs(d2x) > 2 or abs(d2z - 50) > 2:
        print(f"FAIL f2_heading: frame 2 local delta is ({d2x},{d2z}), want (0,50)")
        return 1
    acc = accumulate_deltas(deltas)
    # Authored frame 2 is world (0, 50). Reconstruct it.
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
