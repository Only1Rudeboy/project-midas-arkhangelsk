#!/usr/bin/env python3
"""Reconstruct the accumulated root path from exported engine deltas.

Same f-2 heading lag as model.c. SURRENDER_KNEEL decelerates forward
under the run cap; the kneel loop stays in place; DEATH_EXECUTED travels
a little +X/+Z as the body slumps. Not the game.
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
from gen_death_common import WIDE_ROOT_CHANNELS  # noqa: E402
from gen_prisoner import (  # noqa: E402
    BOND_MAX_RUN_EU_PER_ANIM_FRAME,
    RUN_HANDOFF_INDEX,
    DEATH_FWD_Z,
    DEATH_SIDE_X,
    FLOOR_Y,
    KNEEL_ROOT_Y,
    SPECS,
    STOP_Z,
    build_named,
)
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
STEP_TARGET = {name: (0.0, STOCK_MAX_ENGINE_STEP) for name in SPECS}
STEP_TARGET["guard_surrender_kneel_loop"] = (0.0, 0.4)
STEP_TARGET["guard_surrender_rescue_run"] = (0.0, 30.0)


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
    frames = [v for k, v in arrs.items() if k.endswith("_frames")][0]
    stream = [v for k, v in arrs.items() if k.endswith("_stream")][0]
    return {"n": n, "frames": frames, "stream": stream}


def _decode_c(path: Path) -> list[dict]:
    blob = _parse_c_blob(path)
    text = path.read_text()
    rootbits = int(re.search(r"\.unk0C = (\d+)", text).group(1))
    decoded = []
    for f in range(blob["n"]):
        root = [
            animfmt.read_root_channel(blob["stream"], d, rootbits * f) & 0xFFFF
            for d in WIDE_ROOT_CHANNELS
        ]
        decoded.append({"root": root, "joints": [[0, 0, 0] for _ in range(16)]})
    return decoded


def intended_path(authored, looping):
    n = len(authored) - 1 if looping else len(authored)
    return [
        (pos_xyz(authored[i])[0], pos_xyz(authored[i])[1], pos_xyz(authored[i])[2], yaw_deg_of(authored[i]))
        for i in range(n)
    ]


def check_one(name: str) -> int:
    spec, authored, looping, idle, _ = build_named(name)
    deltas = authored_to_deltas(authored, looping=looping)
    acc = accumulate_deltas(deltas)
    ix, iy, iz = pos_xyz(authored[0])
    ih = yaw_deg_of(authored[0])
    gx, gy, gz, gh = acc[0]["accum"]
    got = []
    for fr in acc:
        x, y, z, h = fr["accum"]
        got.append((x - gx + ix, y, z - gz + iz, h - gh + ih))
    want = intended_path(authored, looping)
    err = path_error(want, got)
    bad = 0
    if not err["ok"] or err["max_xz"] > MAX_XZ or err["max_y"] > MAX_Y or err["max_yaw_deg"] > MAX_YAW:
        print(f"FAIL {name}: memory path error {err}")
        bad = 1
    else:
        print(
            f"PASS {name}: memory path max_xz={err['max_xz']:.2f} "
            f"max_y={err['max_y']:.2f} max_yaw={err['max_yaw_deg']:.3f} n={err['n']}"
        )

    src = REPO / "port" / "src" / spec["out"]
    if not src.exists():
        print(f"FAIL {name}: missing {src}")
        return 1
    decoded = _decode_c(src)
    if len(decoded) != len(deltas):
        print(f"FAIL {name}: C frames {len(decoded)} != {len(deltas)}")
        return 1
    max_d = 0
    for a, b in zip(deltas, decoded):
        for c in range(4):
            da, db = a["root"][c] & 0xFFFF, b["root"][c] & 0xFFFF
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

    err2 = path_error(path_of(accumulate_deltas(decoded)), path_of(accumulate_deltas(deltas)))
    if not err2["ok"] or err2["max_xz"] > 0.01 or err2["max_y"] > 0.01 or err2["max_yaw_deg"] > 0.01:
        print(f"FAIL {name}: C accumulated path != memory path {err2}")
        bad = 1
    else:
        print(f"PASS {name}: C accumulated path matches memory path")

    lo, hi = STEP_TARGET[name]
    if not looping:
        r0 = decoded[0]["root"]
        if s16(r0[0]) != 0 or s16(r0[2]) != 0 or (r0[3] & 0xFFFF) != 0:
            print(f"FAIL {name}: frame 0 X/Z/yaw are not zero: {r0}")
            bad = 1
        else:
            print(f"PASS {name}: frame 0 X/Z/yaw are zero")
        if name == "guard_surrender_rescue_run":
            print(f"PASS {name}: last frames keep the stock run step (no end hold)")
        else:
            tail = decoded[-8:]
            creep = any(s16(fr["root"][0]) or s16(fr["root"][2]) or (fr["root"][3] & 0xFFFF) for fr in tail)
            if creep:
                print(f"FAIL {name}: last 8 frames still have X/Z/yaw motion")
                bad = 1
            else:
                print(f"PASS {name}: last 8 frames have no X/Z/yaw motion")
    else:
        mag0 = math.hypot(s16(decoded[0]["root"][0]), s16(decoded[0]["root"][2])) * ENGINE_FROM_RAW
        if mag0 > hi:
            print(f"FAIL {name}: wrap step {mag0:.2f} > {hi}")
            bad = 1
        else:
            print(f"PASS {name}: looping frame 0 wrap delta ~0 ({mag0:.2f})")

    steps = [math.hypot(s16(fr["root"][0]), s16(fr["root"][2])) * ENGINE_FROM_RAW for fr in deltas]
    max_e = max(steps)
    if name == "guard_surrender_rescue_run":
        if max_e <= BOND_MAX_RUN_EU_PER_ANIM_FRAME:
            print(
                f"FAIL {name}: peak step {max_e:.2f} is not faster than "
                f"Bond max {BOND_MAX_RUN_EU_PER_ANIM_FRAME:.2f} eu/frame"
            )
            bad = 1
        else:
            print(
                f"PASS {name}: peak step {max_e:.2f} eu/frame "
                f"(faster than Bond max {BOND_MAX_RUN_EU_PER_ANIM_FRAME:.2f})"
            )
    elif max_e > STOCK_MAX_ENGINE_STEP or max_e > hi:
        print(f"FAIL {name}: max |dXZ| {max_e:.2f} above cap")
        bad = 1
    else:
        print(
            f"PASS {name}: max |dXZ| {max_e:.2f} engine units/frame "
            f"(raw {max_e / ENGINE_FROM_RAW:.1f}, cap {STOCK_MAX_ENGINE_STEP})"
        )

    xs = [pos_xyz(fr)[0] for fr in authored]
    ys = [pos_xyz(fr)[1] for fr in authored]
    zs = [pos_xyz(fr)[2] for fr in authored]
    if name == "guard_surrender_kneel":
        if abs(zs[0]) > 0.5 or abs(zs[-1] - STOP_Z) > 0.5:
            print(f"FAIL {name}: root Z {zs[0]:.1f} -> {zs[-1]:.1f}, want 0 -> {STOP_Z}")
            bad = 1
        else:
            print(f"PASS {name}: root Z 0 -> {zs[-1]:.0f} ({STOP_Z/10:.0f} cm forward stop)")
        if abs(ys[-1] - KNEEL_ROOT_Y) > 2:
            print(f"FAIL {name}: end root Y {ys[-1]:.1f}, want kneel {KNEEL_ROOT_Y}")
            bad = 1
        else:
            print(f"PASS {name}: end root Y {ys[-1]:.0f} (kneel)")
    elif name == "guard_surrender_kneel_loop":
        if any(abs(z) > 0.5 or abs(x) > 0.5 for x, z in zip(xs, zs)):
            print(f"FAIL {name}: kneel loop left XZ 0")
            bad = 1
        else:
            print(f"PASS {name}: kneel loop stays at XZ 0")
        if any(abs(y - KNEEL_ROOT_Y) > 2 for y in ys):
            print(f"FAIL {name}: kneel loop root Y left {KNEEL_ROOT_Y}")
            bad = 1
        else:
            print(f"PASS {name}: kneel loop root Y stays at {KNEEL_ROOT_Y:.0f}")
    elif name == "guard_death_executed":
        if abs(xs[-1] - DEATH_SIDE_X) > 2 or abs(zs[-1] - DEATH_FWD_Z) > 2:
            print(f"FAIL {name}: end XZ {xs[-1]:.1f},{zs[-1]:.1f}, want {DEATH_SIDE_X},{DEATH_FWD_Z}")
            bad = 1
        else:
            print(
                f"PASS {name}: root travels +X {xs[-1]:.0f} raw ({xs[-1]/10:.0f} cm) "
                f"and +Z {zs[-1]:.0f} raw ({zs[-1]/10:.0f} cm)"
            )
        if ys[-1] > 350:
            print(f"FAIL {name}: end root Y {ys[-1]:.1f} is not at the ground")
            bad = 1
        else:
            print(f"PASS {name}: end root Y {ys[-1]:.0f} (at the ground)")
    elif name == "guard_surrender_rescue_run":
        if abs(ys[0] - KNEEL_ROOT_Y) > 2:
            print(f"FAIL {name}: start root Y {ys[0]:.1f}, want kneel {KNEEL_ROOT_Y}")
            bad = 1
        else:
            print(f"PASS {name}: start root Y {ys[0]:.0f} (kneel)")
        # Stock running[18] root Y is 1057.
        if abs(ys[-1] - 1057) > 2:
            print(f"FAIL {name}: end root Y {ys[-1]:.1f}, want running[{RUN_HANDOFF_INDEX}] 1057")
            bad = 1
        else:
            print(f"PASS {name}: end root Y {ys[-1]:.0f} (running[{RUN_HANDOFF_INDEX}])")
        dx, dz = s16(deltas[-1]["root"][0]), s16(deltas[-1]["root"][2])
        if abs(dx - 4) > 0 or abs(dz - 112) > 0:
            print(f"FAIL {name}: last step ({dx},{dz}) is not stock (4,112)")
            bad = 1
        else:
            print(f"PASS {name}: last step is stock running[{RUN_HANDOFF_INDEX}] (4,112)")
        if abs(s16(deltas[0]["root"][0])) > 0 or abs(s16(deltas[0]["root"][2])) > 0:
            print(f"FAIL {name}: frame 0 is not a zero step")
            bad = 1
        else:
            print(f"PASS {name}: frame 0 is a zero step")
    return bad


def main() -> int:
    _ = animfmt
    bad = 0
    for name in SPECS:
        bad += check_one(name)
    if bad:
        print(f"test_root_path: FAIL ({bad})")
        return 1
    print("test_root_path: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
