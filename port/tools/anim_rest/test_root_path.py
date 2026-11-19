#!/usr/bin/env python3
"""Reconstruct the accumulated root path from exported engine deltas.

Same f-2 heading lag as model.c. Sit loops stay on the seat (XZ 0). Wake / doze-wake travel +Z by
STAND_OFF_Z (25 cm, Bunker 3 clear floor); sit-down starts at +STAND_OFF_Z and travels -Z
onto the seat. Not the game.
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
from gen_death_common import WIDE_ROOT_CHANNELS, load_stocks  # noqa: E402
from gen_rest import BUILDERS, SPECS, SEAT_ROOT_Y, IDLE_ROOT_Y, STAND_OFF_Z, build_named  # noqa: E402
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
# Loops have no XZ travel. One-shots may travel, but stay under the run cap.
STEP_TARGET = {name: (0.0, 0.4) for name in SPECS}
for _n, _s in SPECS.items():
    if not _s["looping"]:
        STEP_TARGET[_n] = (0.0, STOCK_MAX_ENGINE_STEP)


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
    return [(pos_xyz(authored[i])[0], pos_xyz(authored[i])[1], pos_xyz(authored[i])[2], yaw_deg_of(authored[i])) for i in range(n)]


def check_one(name: str) -> int:
    spec, authored, looping, idle, _ = build_named(name)
    deltas = authored_to_deltas(authored, looping=looping)
    # Rebase the engine path onto authored frame 0 so a one-shot that
    # starts standing in front of the seat (z = STAND_OFF_Z) is compared
    # in the same space. Frame 0 of a one-shot is a zero step, so the
    # un-rebased path would start at the origin and fail the sit-down check.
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
            print(f"FAIL {name}: sit wrap step {mag0:.2f} > {hi}")
            bad = 1
        else:
            print(f"PASS {name}: looping frame 0 wrap delta ~0 ({mag0:.2f})")

    steps = [math.hypot(s16(fr["root"][0]), s16(fr["root"][2])) * ENGINE_FROM_RAW for fr in deltas]
    max_e = max(steps)
    if max_e > STOCK_MAX_ENGINE_STEP or max_e > hi:
        print(f"FAIL {name}: max |dXZ| {max_e:.2f} above cap")
        bad = 1
    else:
        print(f"PASS {name}: max |dXZ| {max_e:.2f} engine units/frame (raw {max_e / ENGINE_FROM_RAW:.1f}, cap {STOCK_MAX_ENGINE_STEP})")

    # Seated root Y, or a Y rise/drop with no XZ teleport.
    ys = [pos_xyz(fr)[1] for fr in authored]
    if name in ("guard_sit_idle", "guard_sit_doze"):
        if any(abs(y - SEAT_ROOT_Y) > 0.5 for y in ys):
            print(f"FAIL {name}: seated root Y left {SEAT_ROOT_Y}: {min(ys):.1f}..{max(ys):.1f}")
            bad = 1
        else:
            print(f"PASS {name}: seated root Y stays at {SEAT_ROOT_Y:.0f} raw (45 cm)")
    elif name == "guard_sit_down":
        if abs(ys[0] - IDLE_ROOT_Y) > 0.5 or abs(ys[-1] - SEAT_ROOT_Y) > 0.5:
            print(f"FAIL {name}: root Y {ys[0]:.1f} -> {ys[-1]:.1f}, want {IDLE_ROOT_Y} -> {SEAT_ROOT_Y}")
            bad = 1
        else:
            print(f"PASS {name}: root Y {ys[0]:.0f} -> {ys[-1]:.0f} (stand to seat)")
    elif name in ("guard_sit_wake_alert", "guard_sit_doze_wake"):
        if abs(ys[0] - SEAT_ROOT_Y) > 0.5 or abs(ys[-1] - IDLE_ROOT_Y) > 0.5:
            print(f"FAIL {name}: root Y {ys[0]:.1f} -> {ys[-1]:.1f}, want {SEAT_ROOT_Y} -> {IDLE_ROOT_Y}")
            bad = 1
        else:
            print(f"PASS {name}: root Y {ys[0]:.0f} -> {ys[-1]:.0f} (seat to stand)")

    zs = [pos_xyz(fr)[2] for fr in authored]
    if name in ("guard_sit_idle", "guard_sit_doze"):
        if any(abs(z) > 0.5 for z in zs):
            print(f"FAIL {name}: seated root Z left 0: {min(zs):.1f}..{max(zs):.1f}")
            bad = 1
        else:
            print(f"PASS {name}: seated root Z stays at 0")
    elif name == "guard_sit_down":
        if abs(zs[0] - STAND_OFF_Z) > 0.5 or abs(zs[-1]) > 0.5:
            print(f"FAIL {name}: root Z {zs[0]:.1f} -> {zs[-1]:.1f}, want {STAND_OFF_Z} -> 0")
            bad = 1
        else:
            print(f"PASS {name}: root Z {zs[0]:.0f} -> {zs[-1]:.0f} (stand-off {STAND_OFF_Z:.0f} raw / {STAND_OFF_Z/10:.0f} cm back onto the seat)")
    elif name in ("guard_sit_wake_alert", "guard_sit_doze_wake"):
        if abs(zs[0]) > 0.5 or abs(zs[-1] - STAND_OFF_Z) > 0.5:
            print(f"FAIL {name}: root Z {zs[0]:.1f} -> {zs[-1]:.1f}, want 0 -> {STAND_OFF_Z}")
            bad = 1
        else:
            print(f"PASS {name}: root Z {zs[0]:.0f} -> {zs[-1]:.0f} (forward {STAND_OFF_Z:.0f} raw / {STAND_OFF_Z/10:.0f} cm off the seat)")
    return bad


def main() -> int:
    # Silence unused import if animfmt is only used via read_root_channel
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
