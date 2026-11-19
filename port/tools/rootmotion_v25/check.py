#!/usr/bin/env python3
"""rootmotion_v25 checks on the harness log (real model.c loop).

1. stock limits: every stock death of the ROM table through the Python
   engine model (rootmotion.stock_limits), never hardcoded.
2. Python engine model == real loop for every "frame" run (speed 1, one
   frame per tick): path, net, step, yaw within 0.5 units / 0.5 deg (yaw
   is skipped when a single step is >= 90 deg: the u16 yaw is ambiguous
   there; the old blobs only).
3. every port anim, both gunhands, frame and death runs inside the limits
   x the headroom of rootmotion.py.
--expect-fail: the run must show violations (repro on the old anims).
Usage: check.py [--expect-fail] LOG ANIM_DIR
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "port/tools/anim_converter"))
import rootmotion as RM  # noqa: E402

args = [a for a in sys.argv[1:] if not a.startswith("--")]
expect_fail = "--expect-fail" in sys.argv
log, adir = Path(args[0]), Path(args[1])

lim = RM.stock_limits(ROOT)["limits"]
print(f"stock deaths ({lim['count']}, ROM table): path <= {lim['path']:.1f}, net <= {lim['net']:.1f}, "
      f"step <= {lim['max_step']:.1f}, yaw <= {lim['yaw_total']:.1f} deg; headroom x{RM.TRAVEL_FACTOR}, "
      f"yaw <= {RM.YAW_TOTAL_MAX:.0f} deg, yaw step <= {RM.YAW_STEP_MAX:.0f} deg")

rx = re.compile(r"^ROOT (\w+) (\S+) flip (\d) frames (\d+) ticks (\d+) path (\S+) net (\S+) step (\S+) yaw (\S+) ystep (\S+)")
runs = []
for line in log.read_text().splitlines():
    m = rx.match(line)
    if m:
        runs.append(dict(tag=m.group(1), sym=m.group(2), flip=int(m.group(3)), frames=int(m.group(4)),
                         path=float(m.group(6)), net=float(m.group(7)), step=float(m.group(8)),
                         yaw=float(m.group(9)), ystep=float(m.group(10))))
anims = {}
for p in sorted(adir.glob("port_anim_*.c")):
    a = RM.parse_port_c(p)
    if a:
        m = re.search(r"^struct ModelAnimation (\w+);", p.read_text(), re.M)
        anims[m.group(1) if m else "port_anim_" + a["name"]] = a

bad = model_bad = 0
nmodel = 0
for r in runs:
    a = anims.get(r["sym"])
    if a is None:
        print(f"FAIL {r['sym']}: no source in {adir}"); bad += 1
        continue
    if r["tag"] == "frame":
        m = RM.engine_sim(a["roots"], bool(r["flip"]))
        nmodel += 1
        diffs = [abs(m["path"] - r["path"]), abs(m["net"] - r["net"]), abs(m["max_step"] - r["step"])]
        ok = max(diffs) <= 0.5
        if m["max_yaw_step"] < 90.0:
            ok = ok and abs(m["yaw_total"] - r["yaw"]) <= 0.5
        if not ok:
            model_bad += 1
            print(f"FAIL model {r['sym']} flip {r['flip']}: python path {m['path']:.2f} net {m['net']:.2f} "
                  f"step {m['max_step']:.2f} yaw {m['yaw_total']:.2f} | real {r['path']:.2f} {r['net']:.2f} {r['step']:.2f} {r['yaw']:.2f}")
    errs = []
    if r["path"] > lim["path"] * RM.TRAVEL_FACTOR: errs.append(f"path {r['path']:.1f}")
    if r["net"] > lim["net"] * RM.TRAVEL_FACTOR: errs.append(f"net {r['net']:.1f}")
    if r["tag"] == "frame" and r["step"] > lim["max_step"] * RM.TRAVEL_FACTOR: errs.append(f"step {r['step']:.1f}")
    if abs(r["yaw"]) > max(RM.YAW_TOTAL_MAX, lim["yaw_total"]): errs.append(f"yaw {r['yaw']:.0f}")
    if r["tag"] == "frame" and r["ystep"] > max(RM.YAW_STEP_MAX, lim["max_yaw_step"]): errs.append(f"yaw step {r['ystep']:.1f}")
    if errs:
        bad += 1
        print(f"{'LIMIT' if expect_fail else 'FAIL'} {r['tag']} {r['sym']} flip {r['flip']}: " + ", ".join(errs))

print(f"{'run':6s} {'anim':38s} {'flip':>4s} {'path':>8s} {'net':>8s} {'step':>6s} {'yaw':>8s}")
for r in runs:
    print(f"{r['tag']:6s} {r['sym']:38s} {r['flip']:4d} {r['path']:8.1f} {r['net']:8.1f} {r['step']:6.1f} {r['yaw']:8.1f}")
names_bad = sorted({r["sym"] for r in runs
                    if r["path"] > lim["path"] * RM.TRAVEL_FACTOR or r["net"] > lim["net"] * RM.TRAVEL_FACTOR
                    or (r["tag"] == "frame" and r["step"] > lim["max_step"] * RM.TRAVEL_FACTOR)
                    or abs(r["yaw"]) > max(RM.YAW_TOTAL_MAX, lim["yaw_total"])
                    or (r["tag"] == "frame" and r["ystep"] > max(RM.YAW_STEP_MAX, lim["max_yaw_step"]))})
print(f"model check: {nmodel - model_bad}/{nmodel} frame runs match the real loop")
if model_bad:
    print("FAIL model: the Python engine model differs from the real loop"); sys.exit(1)
if not runs:
    print("FAIL no ROOT lines"); sys.exit(1)
if expect_fail:
    if names_bad:
        print(f"PASS repro: {len(names_bad)} anims outside the stock limits are caught")
        sys.exit(0)
    print("FAIL repro: nothing caught"); sys.exit(1)
if bad:
    print(f"FAIL rootmotion_v25: {bad} violations"); sys.exit(1)
print(f"PASS rootmotion_v25: {len(anims)} port anims x 2 gunhands x (frame, death start) within the stock limits")
