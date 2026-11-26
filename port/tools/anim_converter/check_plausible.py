#!/usr/bin/env python3
"""v17.1 integration check (Main): every keyframed extra anim vs the stock
deaths, by forward kinematics on the oliveguard skeleton (no game run):
frame count, thud frame inside the anim, lowest joint never below the floor
(ground = lowest ankle of frame 0; tolerance = the stock deaths' own dip),
lying at the end (pelvis height), still at the end (no early freeze = the
body must be down when the motion stops). Prints a table, FAIL lines on
violations, exit 1 on any.

v25: root motion. Every generated port_anim_*.c is decoded and played the
way the game loop plays it (rootmotion.engine_sim = model.c pos34/anglecur
semantics, both gunhands); total travel, per-frame step and total yaw must
stay within the stock deaths' maxima (decoded from the ROM table, never
hardcoded) times the headroom in rootmotion.py. The keyed blobs must also
equal what the generator emits now (pose -> engine deltas), so an absolute
root written by an old generator fails here."""
import re, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
from anim_fk import fk_frame, load_guard_skeleton          # noqa: E402
from keyanim import build_named, ROOT                       # noqa: E402
from gen_death_common import load_stocks                    # noqa: E402
import rootmotion as RM                                     # noqa: E402

bones = load_guard_skeleton(ROOT / "assets/obseg/chr/oliveguard/Model.c")
def metrics(frames):
    W = [fk_frame(bones, f) for f in frames]
    g = min(W[0][14][1], W[0][15][1])
    low = min(min(p[1] for p in w.values()) for w in W) - g
    pel = [w[1][1] - g for w in W]
    stand = pel[0]
    # last frame with real motion (any joint moves > 2 units frame-to-frame)
    last = 0
    for i in range(1, len(W)):
        if max(abs(W[i][j][k] - W[i-1][j][k]) for j in W[i] for k in range(3)) > 2.0: last = i
    return len(W), low, pel[-1] / stand, pel[last] / stand, last

stock = load_stocks("death_neck", "death_forward_face_down", "death_backward_fall_face_up1")
rows, bad = [], 0
sdip = 0.0
for n, d in stock.items():
    m = metrics(d["frames_data"]); sdip = min(sdip, m[1])
    rows.append((n + " (stock)", m, None))
tol = sdip - 5.0
for p in sorted((ROOT / "port/tools/anim_converter/keys").glob("*.json")):
    name = p.stem
    doc, frames = build_named(name)
    m = metrics(frames)
    src = ROOT / "port/src" / f"port_anim_{name}.c"
    if not src.exists():
        src = next((ROOT / "port/src").glob(f"port_anim*{name.replace('death_', '')}*.c"), None)
    th = None
    if src:
        mm = re.search(r"thudframe\s*=\s*(\d+)", src.read_text())
        th = int(mm.group(1)) if mm else None
    rows.append((name, m, th))
    if not name.startswith(("death_", "guard_")): continue
    if m[1] < tol: print(f"FAIL {name}: lowest joint {m[1]:.1f} below floor (stock dip {sdip:.1f})"); bad += 1
    if th is not None and not (0 < th < m[0]): print(f"FAIL {name}: thud {th} outside 1..{m[0]-1}"); bad += 1
    if name.startswith("death_") and name != "death_golden_headshot" and m[2] > 0.45:
        print(f"FAIL {name}: still upright at the end (pelvis {m[2]:.2f} of standing)"); bad += 1
    if name.startswith("death_") and m[3] > 0.45:
        print(f"FAIL {name}: motion stops at frame {m[4]} while the pelvis is at {m[3]:.2f} of standing (early freeze)"); bad += 1
    if name.startswith("guard_") and (m[2] < 0.8 or m[1] < tol): print(f"FAIL {name}: idle does not end standing"); bad += 1
# ---- v25.1 foot mesh vs floor (joint origins alone let shoes sink) ----
from footplant import FEET, FOOT_TOL, PLANT_ANIMS, load_part_vertices, mesh_lowest  # noqa: E402
_per = load_part_vertices(ROOT / "assets/obseg/chr/oliveguard/Model.c")
def foot_dip(frames):
    lows = [mesh_lowest(bones, f, _per, FEET)[0] for f in frames]
    i = min(range(len(lows)), key=lambda k: lows[k])
    return lows[i], i
sfoot = min(foot_dip(d["frames_data"])[0] for d in load_stocks(*[n for n in ("death_forward_face_down", "death_neck", "death_backward_spin_face_up_left")]).values())
# v25fix: measured on the STORED C data (decoded from the generated
# port_anim_*.c arrays, exactly what the game reads), not the authored pose.
# Every generated anim is listed; any foot below the tolerance FAILs.
from check_stored import parse_c  # noqa: E402
import importlib  # noqa: E402
# Floor policy of the general-anim generators (port/tools/anim_*/gen_*.py
# FLOOR): None = no floor (water, Main's buoyancy), ("end", y) = ends
# standing on a ledge at y. Everything else: the floor at Y 0.
import floor_policy as _FP  # noqa: E402
_floor = {}
for _gp in sorted((ROOT / "port/tools").glob("anim_*/gen_*.py")):
    sys.path.insert(0, str(_gp.parent))
    _m = importlib.import_module(_gp.stem)
    for _n, _sp in getattr(_m, "SPECS", {}).items():
        if _n in getattr(_m, "FLOOR", {}):
            _floor[_sp["out"].replace("port_anim_", "").replace(".c", "")] = _m.FLOOR[_n]
print(f"foot mesh vs floor, stored C data (model units, 10 = 1 cm; stock sample worst {sfoot:.1f}, tolerance {FOOT_TOL:.1f}):")
for src in sorted((ROOT / "port/src").glob("port_anim_*.c")):
    a = parse_c(src)
    if a is None:
        continue
    fl = _floor.get(a["name"], _FP.EXTERNAL.get(a["name"], 0.0))
    if fl == "room":   # GM-13 floor policy: checked against the room geometry by its generator (floor_policy.py)
        print(f"  {a['name']:30s} room geometry (generator contact report)  skip"); continue
    if fl is None:
        print(f"  {a['name']:30s} no floor (water)  skip"); continue
    if isinstance(fl, tuple):
        lo, i = foot_dip(a["frames"][-1:])[0] - fl[1], len(a["frames"]) - 1
    else:
        lo, i = foot_dip(a["frames"])
        lo -= fl
    tag = "ok" if lo >= FOOT_TOL - 0.5 else "FAIL"
    print(f"  {a['name']:30s} lowest foot {lo:7.1f} at frame {i:3d}  {tag}")
    if tag == "FAIL":
        print(f"FAIL {a['name']}: stored foot mesh {lo:.1f} below the floor tolerance"); bad += 1
# ---- v25 root motion (engine semantics) ----
SL = RM.stock_limits(ROOT)
lim = SL["limits"]
print(f"stock deaths ({lim['count']}): path <= {lim['path']:.1f}, net <= {lim['net']:.1f}, "
      f"step <= {lim['max_step']:.1f}/frame, yaw <= {lim['yaw_total']:.1f} deg (guard scale)")
rm_rows = []
for src in sorted((ROOT / "port/src").glob("port_anim_*.c")):
    a = RM.parse_port_c(src)
    if a is None:
        continue
    for e in RM.check_engine_roots(a["name"], a["roots"], lim):
        print(f"FAIL root motion {e}"); bad += 1
    rm_rows.append((a["name"], RM.engine_sim(a["roots"])))
    kp = ROOT / "port/tools/anim_converter/keys" / f"{a['name']}.json"
    if kp.exists():
        _d, fr = build_named(a["name"])
        want = RM.frames_roots(RM.pose_to_engine(fr))
        if want != a["roots"]:
            nd = sum(1 for x, y in zip(want, a["roots"]) if x != y)
            print(f"FAIL root motion {a['name']}: C blob root differs from the generator ({nd} frames; regenerate with gen_death_from_keys.py)"); bad += 1
if not rm_rows:
    print("FAIL root motion: no port anims found"); bad += 1
print(f"{'root motion (game loop)':34s} {'path':>7s} {'net':>7s} {'step':>6s} {'yaw':>7s}")
for n, m in rm_rows:
    print(f"{n:34s} {m['path']:7.1f} {m['net']:7.1f} {m['max_step']:6.1f} {m['yaw_total']:7.1f}")
print(f"{'anim':34s} {'frames':>6s} {'thud':>5s} {'lowest':>7s} {'pelvis end':>10s} {'motion stops':>12s}")
for n, m, th in rows:
    print(f"{n:34s} {m[0]:6d} {str(th) if th is not None else '-':>5s} {m[1]:7.1f} {m[2]:10.2f} {m[4]:12d}")
print("check_plausible:", "PASS" if not bad else f"{bad} FAIL")
sys.exit(1 if bad else 0)
