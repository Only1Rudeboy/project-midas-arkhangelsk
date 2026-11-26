#!/usr/bin/env python3
"""v25fix: check the STORED C data of every port_anim_*.c (decoded exactly as
the game reads it: joint channels + root stream), not the authored frames.

Per animation:
  stored == intended  every joint channel of every frame equals what the
                      generator authors (keys/*.json via keyanim.build_named,
                      timber, and port/tools/anim_*/gen_*.py SPECS), at the
                      file's angle width. Channel 0 must hold the BASE
                      (pelvis, joint 1) rotation. Root = generator's engine
                      deltas.
  foot mesh           lowest foot (joints 14/15) mesh vertex of the
                      oliveguard body >= footplant.FOOT_TOL on EVERY frame.
  body mesh           lowest vertex of the whole body >= the stock deaths'
                      own worst frame (decoded from the ROM, never hardcoded).
  height jump         |root Y step| per frame <= the stock deaths' max.
  end slide           engine travel over the last 10 frames <= the stock
                      deaths' max (deaths and non-locomotion anims only).
Limits are printed; exit 1 on any FAIL. Not the game."""
from __future__ import annotations

import importlib
import json
import math
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import animfmt  # noqa: E402
import rootmotion as RM  # noqa: E402
from anim_fk import load_guard_skeleton, s16  # noqa: E402
from footplant import FEET, FOOT_TOL, load_part_vertices, mesh_lowest  # noqa: E402
from gen_death_common import ROOT, load_stocks  # noqa: E402
import floor_policy as FP  # noqa: E402

TAIL = 10
# Generators that are not key files: module -> port_anim_<name>.c
STOCK_GENS = {
    "gen_death_timber": "death_timber",
    "gen_death_headshot_knees": "death_headshot_knees",
    "gen_death_knee_faceplant": "death_knee_faceplant",
    "gen_death_slowmo_theatrical": "death_slowmo_theatrical",
    "gen_death_spin_flop": "death_spin_flop",
    "gen_death_knee_collapse": "death_knee",
}
# Anims whose root is meant to travel to the last frame (locomotion / carry
# loops, Main moves the body): no end-slide limit, the other checks apply.
TRAVEL_OK = {"guard_wade", "guard_swim_surface", "guard_swim_struggle", "guard_body_dragged",
             "guard_drag_body", "guard_surrender_kneel",
             "guard_surrender_rescue_run",  # ends in the stock run handoff (f18 step)
             "guard_bunk_wake",  # gets up and steps 96.4 cm to the stand-up pad
             "bond_b3_vent_crawl",  # crawl loop, 48 cm per cycle
             "guard_heavy_walk",  # walk loop
             "guard_limp",  # walk loop (v25fix reactions)
             "guard_locker_open"}  # side-steps to the door, ends 13 cm on (rummage spot)


# Filled by intended(): anims whose generator gives the encoded frames, and
# per-anim floor policy (None = no floor, y = floor Y, ("end", y) = the last
# frame stands on a ledge at y). Default: the floor at Y = 0.
RAW_ROOT: set[str] = set()
FLOOR_OF: dict = {}


def parse_c(path: Path) -> dict | None:
    s = path.read_text()
    arrs = {m.group(1): bytes(int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]+", m.group(3)))
            for m in re.finditer(r"unsigned char (\w+)\[(\d+)\]\s*=\s*\{(.*?)\};", s, re.S)}
    dm = re.search(r"PortAnimBitField \w+_desc\[\d+\]\s*=\s*\{(.*?)\};", s, re.S)
    if not dm:
        return None
    descs = [dict(zip(["bit_offset", "bit_count", "pad", "value_offset"], map(int, t)))
             for t in re.findall(r"\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\s*\}", dm.group(1))]

    def g(field):
        return int(re.search(r"\." + field + r"\s*=\s*(\d+)", s).group(1))

    fr_arr = [v for k, v in arrs.items() if k.endswith("_frames")][0]
    st = [v for k, v in arrs.items() if k.endswith("_stream")][0]
    n, width, rb, fbits, flags = g("unk04"), g("unk06"), g("unk0C"), g("unk0E"), g("unk07")
    fb = fbits >> 3
    frames = []
    for f in range(n):
        src = fr_arr[f * fb:(f + 1) * fb]
        frames.append({
            "root": [animfmt.read_root_channel(st, d, rb * f) & 0xFFFF for d in descs[:4]],
            "joints": [[animfmt.read_angle(src, width, a * width + k * width) for k in range(3)]
                       for _n, a, _b in animfmt.JOINTS],
        })
    return {"name": path.stem.replace("port_anim_", ""), "frames": frames, "width": width, "loop": flags}


def intended() -> dict[str, list[dict]]:
    """name -> pose frames the generators author (absolute root)."""
    out: dict[str, list[dict]] = {}
    from keyanim import build_named
    for p in sorted((HERE / "keys").glob("*.json")):
        out[p.stem] = build_named(p.stem)[1]
    for mod, name in STOCK_GENS.items():
        out[name] = importlib.import_module(mod).intended_frames()
    for gdir in sorted((ROOT / "port/tools").glob("anim_*")):
        for gp in sorted(gdir.glob("gen_*.py")):
            sys.path.insert(0, str(gdir))
            mod = importlib.import_module(gp.stem)
            specs = getattr(mod, "SPECS", None)
            if not specs or not hasattr(mod, "build_named"):
                continue
            floors = getattr(mod, "FLOOR", {})
            for name, spec in specs.items():
                key = spec["out"].replace("port_anim_", "").replace(".c", "")
                if hasattr(mod, "emitted_frames"):
                    # frames exactly as encoded (engine root): compare raw
                    out[key] = mod.emitted_frames(name)
                    RAW_ROOT.add(key)
                else:
                    out[key] = mod.build_named(name)[1]
                if name in floors:
                    FLOOR_OF[key] = floors[name]
    return out


def tail_slide(roots: list[list[int]]) -> float:
    tr = RM.engine_sim(roots)["trace"]
    return sum(math.hypot(tr[i][0] - tr[i - 1][0], tr[i][1] - tr[i - 1][1])
               for i in range(max(1, len(tr) - TAIL), len(tr)))


def ystep(frames: list[dict]) -> tuple[int, int]:
    best = (0, 0)
    for i in range(1, len(frames)):
        d = abs(s16(frames[i]["root"][1]) - s16(frames[i - 1]["root"][1]))
        if d > best[0]:
            best = (d, i)
    return best


def measure(frames, bones, per) -> dict:
    foot = [mesh_lowest(bones, f, per, FEET)[0] for f in frames]
    body = [mesh_lowest(bones, f, per)[0] for f in frames]
    fi = min(range(len(foot)), key=lambda k: foot[k])
    bi = min(range(len(body)), key=lambda k: body[k])
    js, jf = ystep(frames)
    return {"n": len(frames), "foot_min": foot[fi], "foot_min_f": fi, "foot_end": foot[-1],
            "body_min": body[bi], "body_min_f": bi, "body_end": body[-1],
            "ystep": js, "ystep_f": jf, "tail": tail_slide(RM.frames_roots(frames))}


def main() -> int:
    jout = sys.argv[1] if len(sys.argv) > 1 else None
    bones = load_guard_skeleton(ROOT / "assets/obseg/chr/oliveguard/Model.c")
    per = load_part_vertices(ROOT / "assets/obseg/chr/oliveguard/Model.c")
    names = RM.stock_death_names(ROOT)
    stocks = load_stocks(*names)
    lim = {"body": 0.0, "ystep": 0, "tail": 0.0}
    for n in names:
        m = measure(stocks[n]["frames_data"], bones, per)
        lim["body"] = min(lim["body"], m["body_min"])
        lim["ystep"] = max(lim["ystep"], m["ystep"])
        lim["tail"] = max(lim["tail"], m["tail"])
    print(f"limits from {len(names)} stock deaths: body mesh >= {lim['body']:.1f}, |dY| <= {lim['ystep']}/frame, "
          f"end slide (last {TAIL} frames) <= {lim['tail']:.1f}; foot mesh >= {FOOT_TOL:.1f} (model units, 10 = 1 cm)")
    want = intended()
    bad = 0
    rows = {}
    for src in sorted((ROOT / "port/src").glob("port_anim_*.c")):
        a = parse_c(src)
        if a is None:
            continue
        name, fr = a["name"], a["frames"]
        errs = []
        w = want.get(name)
        if w is not None and name in RAW_ROOT:
            w = [dict(f, root=list(f["root"])) for f in w]
        if w is not None:
            mask = (0xFFFF << (16 - a["width"])) & 0xFFFF
            if len(w) != len(fr):
                errs.append(f"frame count {len(fr)} != generator {len(w)}")
            else:
                exp_roots = RM.frames_roots(w if name in RAW_ROOT else RM.pose_to_engine(w))
                for i, (fs, fw) in enumerate(zip(fr, w)):
                    for ji in range(len(animfmt.JOINTS)):
                        src_j = 1 if ji == 0 else ji  # channel 0 = BASE
                        got = [v & mask for v in fs["joints"][ji]]
                        exp = [int(v) & mask for v in fw["joints"][src_j]]
                        if got != exp:
                            errs.append(f"frame {i} joint {ji} stored {got} != intended {exp}")
                            break
                    else:
                        if fs["root"] != exp_roots[i] and fs["root"] != RM.frames_roots([fw])[0]:
                            errs.append(f"frame {i} root stored {fs['root']} != generator {exp_roots[i]}")
                    if errs:
                        break
        m = measure(fr, bones, per)
        m["checked_vs_intended"] = w is not None
        floor = FLOOR_OF.get(name, FP.EXTERNAL.get(name, 0.0))
        m["floor"] = floor
        if floor == "room":
            # GM-13 floor policy (floor_policy.py): room geometry checked by the generator, dY under free fall
            ff = FP.freefall_dy([s16(f["root"][1]) for f in fr])
            if m["ystep"] > ff:
                errs.append(f"root Y jump {m['ystep']} at frame {m['ystep_f']} > free fall {ff:.0f}")
        elif isinstance(floor, (int, float)):
            if m["foot_min"] - floor < FOOT_TOL - 0.5:
                errs.append(f"foot mesh {m['foot_min']:.1f} at frame {m['foot_min_f']} < floor {floor:.0f} {FOOT_TOL:+.1f}")
            if m["body_min"] - floor < lim["body"] - 0.5:
                errs.append(f"body mesh {m['body_min']:.1f} at frame {m['body_min_f']} < stock {lim['body']:.1f}")
        elif isinstance(floor, tuple) and floor[0] == "end":
            # stands on a ledge at the end: no sinking, no floating
            if not (FOOT_TOL - 0.5 <= m["foot_end"] - floor[1] <= -FOOT_TOL):
                errs.append(f"end foot mesh {m['foot_end']:.1f} not on the ledge {floor[1]:.0f} (+-{-FOOT_TOL:.0f})")
        if floor != "room" and m["ystep"] > lim["ystep"]:
            errs.append(f"root Y jump {m['ystep']} at frame {m['ystep_f']} > stock {lim['ystep']}")
        if name not in TRAVEL_OK and not a["loop"] and m["tail"] > lim["tail"] + 0.05:
            errs.append(f"end slide {m['tail']:.1f} > stock {lim['tail']:.1f}")
        tag = "FAIL" if errs else "ok"
        print(f"{name:34s} n{m['n']:4d} foot min {m['foot_min']:7.1f}@{m['foot_min_f']:<3d} end {m['foot_end']:7.1f}  "
              f"body min {m['body_min']:7.1f}@{m['body_min_f']:<3d} end {m['body_end']:7.1f}  dY {m['ystep']:4d}@{m['ystep_f']:<3d} "
              f"slide {m['tail']:5.1f}  {'=gen' if w is not None else '    '} "
              f"{'' if m['floor'] == 0.0 else 'floor=' + str(m['floor']) + ' '}{tag}")
        for e in errs:
            print(f"FAIL {name}: {e}")
        bad += bool(errs)
        rows[name] = m
    if jout:
        Path(jout).write_text(json.dumps({"limits": lim, "rows": rows}, indent=1))
    if bad:
        print(f"check_stored FAIL ({bad} animations)")
        return 1
    print(f"check_stored PASS ({len(rows)} animations)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
