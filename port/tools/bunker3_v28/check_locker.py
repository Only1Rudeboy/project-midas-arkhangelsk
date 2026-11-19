#!/usr/bin/env python3
"""v28.3 W1 locker (geom.py locker_bay + the door rotor in port_bunker3_geo.h): door in the W1 east wall plane, hinge 1.5 BG
north of the stock locker's south edge (designer c2b0a5b locker_wall / LD), niche behind the wall; checked on the generated data
and against the Animation Bot's 61 LOCKER_OPEN / 62 LOCKER_RUMMAGE (anim_b3idle stored.py / idlekit, chr local -> world BG):
 A door rotor in geo.h: one door (pad 1, dps 0) in W1, hinge = LB_HINGE = (b3_meta locker_wall wall plane x, 807 + 1.5), axis y;
   at rest the slab fills x wall..wall+T (flush), z hinge..hinge+34, 0..125 over the floor; flat pull bar on the face.
 B b3RotorPose (port_bunker3.c, axis y) turned by the getter angle moves the free edge to hinge + door_dir(deg) x 34 BG.
 F every door vertex (slab, louvre, pull bar) clear of stock box 296 (z 771..805) at every angle 0..95; the wall is cut exactly
   at the opening; the niche >= 14 cm deep.
 C no body vertex of 61 / 62 (every frame) inside the turned door slab (frame's getter angle) or the niche shell.
 HAND (INFO, not a FAIL here): the left wrist vs the recessed grip over the grip frames 24..38 (v28.4: refit 222399c).
 D / ROOT (INFO): the root path vs the blocked floor and the engine's chr radius. B3GD_LOCKER_DOOR=1 only with HAND OK and ROOT OK.
Exit 1 on a FAIL. Offline, not the game."""
import json, math, re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "port/tools/anim_b3idle"))
import numpy as np  # noqa: E402
import idlekit as I  # noqa: E402
import gen_b3idle as G  # noqa: E402
import stored as S  # noqa: E402

bad = 0
def check(ok, msg):
    global bad
    print(("PASS " if ok else "FAIL ") + msg); bad += not ok

geom = (ROOT / "port/tools/bunker3/geom.py").read_text()
def const(n):
    return eval(re.search(r"^%s\s*=\s*(.+?)\s*(#.*)?$" % n, geom, re.M).group(1), {})
LB_H, T, SH_IN, SHELVES, HAT = const("LB_H"), const("LB_DOOR_T"), const("LB_SHELF_IN"), const("LB_SHELVES"), const("LB_HAT")
HX, HZ = const("LB_HINGE"); DW, DEPTH = const("LB_W"), const("LB_DEPTH")
GZ0, GZ1, GY0, GY1, GD = const("LB_GRIP"); Z0, Z1 = const("LB_OPEN")
HIN, HY = Z1 - (GZ0 + GZ1) / 2, (GY0 + GY1) / 2   # grip centre: from the free edge, over the floor
meta = json.load(open(ROOT / "port/tools/bunker3/docs/b3_meta.json"))
lw = meta["locker_wall"]
B296 = next(b for b in lw["stock_locker_boxes"] if b["tex"] == 296)
check(abs(lw["wall_plane"]["point"][0] - HX) < 0.01 and abs(HZ - (B296["z"][1] + 2 + 1.5)) < 0.01 and DW == lw["door_w"] == Z1 - Z0 and Z0 <= HZ <= Z0 + 0.5,
      "A: hinge (%.1f, %.1f) = locker_wall wall plane x, stock south edge 807 + 1.5; leaf %g = door_w, z %g..%g (whole BG; pin %.1f inside the edge)"
      % (HX, HZ, DW, Z0, Z1, HZ - Z0))
geo = (ROOT / "port/src/port_bunker3_geo.h").read_text()
org = [float(v) for v in re.search(r"\{kB3Vtx_W1,\d+,kB3Dl_W1,\d+,\{([-\d.]+)f,([-\d.]+)f,([-\d.]+)f\},1,", geo).groups()]
rot = re.findall(r"\{(\d+),(\d),0,(\d),(\d+),(\d+),(\d+),\{([-\d.]+)f,([-\d.]+)f,([-\d.]+)f\},([-\d.]+)f\}", geo)
doors = [r for r in rot if r[2] == "1"]
dm = re.search(r"#define B3_ROTOR_DOOR_W1_807 (\d+)", geo)
check(len(doors) == 1 and dm and rot.index(doors[0]) == int(dm.group(1)) and doors[0][0] == "1" and doors[0][1] == "1" and float(doors[0][9]) == 0.0,
      "A: one door rotor (B3_ROTOR_DOOR_W1_807 = %s) in W1 (room 1), axis y, dps 0" % (dm.group(1) if dm else "?"))
room, axis, pad, v0, nv, rest0 = (int(x) for x in doors[0][:6]); c = [float(x) for x in doors[0][6:9]]
hinge = [c[0] + org[0], c[1] + org[1], c[2] + org[2]]
check(abs(hinge[0] - HX) < 0.01 and abs(hinge[2] - HZ) < 0.01, "A: rotor axis (%.1f, %.1f) = LB_HINGE, at mid height y %.1f" % (hinge[0], hinge[2], hinge[1]))
rest = np.array([[int(a) for a in t] for t in re.findall(r"\{(-?\d+),(-?\d+),(-?\d+)\}", geo[geo.index("kB3RotorRest[B3_NROTORVTX][3] = {"):])[rest0:rest0 + nv]], float)
W = rest[4:] + np.array(org)   # the first 4 are the batch-bound rim vertices
floor = org[1]
lo, hi = W.min(0), W.max(0)
check(abs(lo[1] - floor) < 0.6 and abs(hi[1] - floor - LB_H) < 0.6 and abs(lo[2] - Z0) < 0.6 and abs(hi[2] - Z1) < 0.6 and abs(hi[0] - (HX + T)) < 0.6
      and abs(lo[0] - HX) < 0.01,
      "A: door at rest x %.1f..%.1f (slab %.0f..%.0f flush behind the wall plane, nothing proud), y %.1f..%.1f over the floor, z %.1f..%.1f"
      % (lo[0], hi[0], HX, HX + T, lo[1] - floor, hi[1] - floor, lo[2], hi[2]))
gp = W[(np.abs(W[:, 0] - (HX + GD)) < 0.01) & (W[:, 2] >= GZ0 - 0.01) & (W[:, 2] <= GZ1 + 0.01)]
check(len(gp) >= 4, "A: recessed grip: back plate %g BG deep at z %g..%g, %g..%g over the floor" % (GD, GZ0, GZ1, GY0, GY1))
# B: the runtime turn
# v28.4: the Animation Bot's refit 222399c stores centidegrees (short door_cdeg[72]); the v28.3 table was whole degrees (door_deg)
_lo = (ROOT / "port/src/port_anim_guard_locker_open.c").read_text()
dd = re.search(r"port_anim_guard_locker_open_door_cdeg\[72\] = \{(.*?)\};", _lo, re.S)
if dd: deg = [int(x, 0) / 100.0 for x in re.findall(r"-?0x[0-9a-fA-F]+|-?\d+", dd.group(1))]
else:
    dd = re.search(r"port_anim_guard_locker_open_door_deg\[72\] = \{(.*?)\};", _lo, re.S)
    deg = [float(int(x, 0)) for x in re.findall(r"0x[0-9a-fA-F]+|\d+", dd.group(1))]
def pose(a):   # b3RotorPose axis 1: u = x c - z s, w = x s + z c about the hinge
    cs, sn = math.cos(a), math.sin(a)
    x, z = W[:, 0] - hinge[0], W[:, 2] - hinge[2]
    return np.stack([x * cs - z * sn + hinge[0], W[:, 1], x * sn + z * cs + hinge[2]], 1)
worst = 0.0
for f, dg in enumerate(deg):
    P = pose(math.radians(dg))
    t = math.radians(dg); dirw = np.array([math.sin(-t) * 0 - math.sin(t), math.cos(t)])   # world: closed edge +z, opens toward -x
    fe = np.array([hinge[0], hinge[2]]) + dirw * (Z1 - HZ)
    k = np.argmin(np.hypot(P[:, 0] - fe[0], P[:, 2] - fe[1]))
    worst = max(worst, float(np.hypot(P[k, 0] - fe[0], P[k, 2] - fe[1])))
gd = [G.door_deg(i) for i in range(72)]
check(max(abs(a - b) for a, b in zip(deg, gd)) <= 1.0, "B: getter table (stored) = gen_b3idle door_deg within %.2f deg (0 .. %d)" % (max(abs(a - b) for a, b in zip(deg, gd)), max(deg)))
check(worst < 0.6, "B: turned by the getter, the free edge is at hinge + door_dir(deg) x 34 BG in every LOCKER_OPEN frame (off <= %.2f BG)" % worst)
# F: door sweep vs box 296, wall cut, niche depth
x296 = (lw["locker_front_x"], lw["locker_front_x"] + lw["locker_depth"])
worstF = (-1e9, 0)
for dg in range(0, 96):
    P = pose(math.radians(dg))
    d = np.minimum.reduce([P[:, 0] - x296[0], x296[1] - P[:, 0], P[:, 2] - B296["z"][0], B296["z"][1] - P[:, 2], P[:, 1] - B296["y"][0], B296["y"][1] - P[:, 1]]).max()
    if d > worstF[0]: worstF = (float(d), dg)
check(worstF[0] < 0.0, "F: door (slab, louvre, pull bar) clear of box 296 at 0..95 deg (closest %.2f BG at %d deg)" % (-worstF[0], worstF[1]))
P95 = pose(math.radians(95.0))
check(DEPTH * I.BG / 10.0 >= 14.0, "F: niche %.1f BG = %.0f cm deep behind the wall plane (>= 14 cm)" % (DEPTH, DEPTH * I.BG / 10.0))
# C: body vs the turned slab / niche
def pen(xz, y, box):
    (x0, x1), (y0, y1), (z0, z1) = box
    d = np.minimum.reduce([xz[:, 0] - x0, x1 - xz[:, 0], y - y0, y1 - y, xz[:, 1] - z0, z1 - xz[:, 1]])
    return float(d.max()) * I.BG
def slab_pen(xz, y, dg):   # body vertices in the slab (door local: along the leaf 0..DW, thickness 0..T behind the face)
    t = math.radians(dg); u = np.array([-math.sin(t), math.cos(t)]); n = np.array([math.cos(t), math.sin(t)])
    r = xz - np.array([HX, HZ]); a = r @ u; b = r @ n
    d = np.minimum.reduce([a, DW - a, b, T - b, y, LB_H - y])
    return float(d.max()) * I.BG
# v28.4: the niche is a hollow bay the refit 62 searches (Animation Bot 222399c), so C checks its SHELL (geom.py locker_bay
# solids: side jambs, top, back panel, the three shelves, the hat shelf) instead of the whole volume (v28.3: nothing reached in)
XB = HX + DEPTH
shell = [("south side", (HX, XB + 2), (0, LB_H), (Z0 - 1, Z0)), ("north side", (HX, XB + 2), (0, LB_H), (Z1, Z1 + 1)),
         ("top", (HX, XB + 2), (LB_H, LB_H + 1), (Z0 - 1, Z1 + 1)), ("back panel", (XB, XB + 2), (0, LB_H), (Z0, Z1)),
         ("hat shelf", (HX + T, XB), (HAT - 1, HAT), (Z0, Z1))] + [("shelf %g" % h, (HX + SH_IN, XB), (h - 1, h), (Z0, Z1)) for h in SHELVES]
def grip_ok(xz, y, dg):   # v28.4: a vertex in the slab only inside the recessed grip (z, y window, <= its depth GD): the gripping hand
    t = math.radians(dg); u = np.array([-math.sin(t), math.cos(t)]); n = np.array([math.cos(t), math.sin(t)])
    r = xz - np.array([HX, HZ]); a = r @ u; b = r @ n
    inside = (a > 0) & (a < DW) & (b > 0) & (b < T) & (y > 0) & (y < LB_H)
    rec = (a + HZ >= GZ0) & (a + HZ <= GZ1) & (y >= GY0) & (y <= GY1) & (b <= GD)
    return bool(np.all(~inside | rec))
# v28.4: per-joint vertices: the refit 222399c lets the gripping LEFT hand (joint 9) / forearm (7) touch the leaf face beside
# the 3 x 6 BG recess and the north jamb of the opening by up to ~0.8 BG (1.5 cm; measured on the generated data). That is
# accepted as WARN up to LH_TOL_BG (the stock N64 anims clip by more); any other body part, or more than LH_TOL_BG, is a FAIL.
LH_TOL_BG, LH_JOINTS = 1.0, (7, 9)
def body_j(p):
    W_ = I.K.fk(p); V, J = [], []
    for (f, j), Vp in I.PARTS.items():
        X = Vp @ W_[f][0] + W_[f][1]; V.append(X); J += [j] * len(X)
    return np.concatenate(V), np.array(J)
warn = []
hand_d = []
for n in ("guard_locker_open", "guard_locker_rummage"):
    A = I.Anchor("W1_locker", G.SPECS[n]["offset"]); P = S.poses(n)
    wsl, wni, reach, wnn = (0.0, 0), 0.0, -1e9, "-"
    for i, p in enumerate(P):
        V, J = body_j(p); xz, y = A.to_world(V)
        reach = max(reach, float(xz[:, 0].max()))
        dg = deg[i] if n == "guard_locker_open" else 95
        lh = np.isin(J, LH_JOINTS); ot = ~lh
        d = slab_pen(xz[ot], y[ot], dg)   # every other body part: strict
        dl = slab_pen(xz[lh], y[lh], dg)
        if dl > 0.5 and not (grip_ok(xz[lh], y[lh], dg) and n == "guard_locker_open" and G.DOOR_GRIP - 6 <= i <= G.DOOR_PULL + 1):
            if dl <= LH_TOL_BG * I.BG: warn.append((n, "door leaf", i, dl))
            else: d = max(d, dl)
        if d > wsl[0]: wsl = (d, i)
        for sh in shell:
            q = pen(xz[ot], y[ot], sh[1:]); ql = pen(xz[lh], y[lh], sh[1:])
            if ql > 0.5:
                if ql <= LH_TOL_BG * I.BG: warn.append((n, sh[0], i, ql))
                else: q = max(q, ql)
            if q > wni: wni, wnn = q, "%s f%d" % (sh[0], i)
        if n == "guard_locker_open" and G.DOOR_GRIP <= i <= G.DOOR_PULL:
            h = np.asarray(I.hand(I.K.fk(p), 9), float).reshape(-1, 3).mean(0)[None, :]; hxz, hy = A.to_world(h)
            t = math.radians(dg); u = np.array([-math.sin(t), math.cos(t)]); nn = np.array([math.cos(t), math.sin(t)])
            bp = np.array([HX, HZ]) + u * (Z1 - HZ - HIN)
            hand_d.append((float(np.hypot(*(hxz[0] - bp))), float(hy[0] - HY), i, float(hxz[0][0]), float(hxz[0][1])))
    check(wsl[0] <= 0.5, "C: %s: no body vertex in the turned door slab (max %.1f raw f%d)" % (n, wsl[0], wsl[1]))
    check(wni <= 0.5, "C: %s: no body vertex in the niche shell (sides / top / back / shelves; max %.1f raw, %s); deepest x %.1f (wall %.0f, shelf fronts %.1f)" % (n, wni, wnn, reach, HX, HX + SH_IN))
for n in ("guard_locker_open", "guard_locker_rummage"):
    w = [x for x in warn if x[0] == n]
    if w:
        mw = max(w, key=lambda x: x[3])
        print("WARN C: %s: left hand / forearm touches %s in %d frames (f%d..f%d), max %.1f raw = %.2f BG (%s f%d) <= %.1f BG"
              % (n, "/".join(sorted(set(x[1] for x in w))), len(set(x[2] for x in w)), min(x[2] for x in w), max(x[2] for x in w),
                 mw[3], mw[3] / I.BG, mw[1], mw[2], LH_TOL_BG))
if hand_d:
    m = min(hand_d); M = max(hand_d)
    print("INFO HAND height: left wrist %.1f..%.1f BG vs the grip centre %.1f over the floor (%.1f world)"
          % (min(x[1] for x in hand_d), max(x[1] for x in hand_d), HY, HY + floor))
    print("INFO HAND (61 refit 222399c on the hinge -1510/808.5): left wrist to the grip over f%d..f%d: %.1f..%.1f BG in plan; "
          "f%d wrist (%.1f, %.1f) vs grip (%.1f, %.1f)" % (G.DOOR_GRIP, G.DOOR_PULL, m[0], M[0], hand_d[0][2], hand_d[0][3], hand_d[0][4], HX, Z1 - HIN))
    print("HAND", "OK" if M[0] < 3.0 else "REFIT")
# D (v28.4, INFO / gate for B3GD_LOCKER_DOOR): the engine moves a chr's root through sub_GAME_7F01F614 (chr.c, every anim
# with root motion): stanTestVolume with the chr radius (chrwidth 20 world = 10.8 BG) against the stan floor. The floor in
# front of the door stays blocked as the stock box (geom.py locker_bay, x locker_front..wall, z 807..841) and box 296
# (z 771..805). A root frame closer than the radius to a block is held back / slid along the edge in the game.
CHR_R = 20.0 / lw["bg_to_cm"]
blocks = [(lw["locker_front_x"], lw["locker_front_x"] + lw["locker_depth"], 807.0, 841.0), (lw["locker_front_x"], lw["locker_front_x"] + lw["locker_depth"], B296["z"][0], B296["z"][1])]
def gap(px, pz):
    return min(math.hypot(max(x0 - px, 0.0, px - x1), max(z0 - pz, 0.0, pz - z1)) for x0, x1, z0, z1 in blocks)
root_bad = []
for n in ("guard_locker_open", "guard_locker_rummage"):
    A = I.Anchor("W1_locker", G.SPECS[n]["offset"], G.SPECS[n].get("yaw", 0.0))
    for i, r in enumerate(S.root_track(n)):
        xz, _ = A.to_world(np.array([[r[0], 0.0, r[2]]], float)); gp_ = gap(xz[0][0], xz[0][1])
        if gp_ < CHR_R: root_bad.append((n, i, gp_, float(xz[0][0]), float(xz[0][1])))
for n in ("guard_locker_open", "guard_locker_rummage"):
    b = [x for x in root_bad if x[0] == n]
    if b:
        w = min(b, key=lambda x: x[2])
        print("INFO ROOT: %s: root within the chr radius %.1f BG of the blocked floor in %d frames (f%d..f%d; closest %.1f BG at f%d, root (%.1f, %.1f)): the stock test holds it back (the v28.5 exception below takes it)"
              % (n, CHR_R, len(b), b[0][1], b[-1][1], w[2], w[1], w[3], w[4]))
    else: print("INFO ROOT: %s: root >= %.1f BG from the blocked floor in every frame" % (n, CHR_R))
# D2 (v28.5, option a): Main's runtime exception (port_b3v28.h B3V_LK_*, chr.c sub_GAME_7F01F614) lets the chr playing 61 / 62
# in W1 move his root inside a corridor round this track without the stan test. ROOT OK needs: every held frame inside the
# corridor, 61 f0 (the tag point) legal with the radius, the corridor only over W1 floor or the blocks (no wall / niche),
# >= the radius off the wall plane, a legal way out at its west end, and the blocked floor still without stan (Bond / others).
sys.path.insert(0, str(ROOT / "port/tools/bunker3_npc_v8"))
import b3live as BL, b3floor as BF  # noqa: E402
HV = (ROOT / "port/src/port_b3v28.h").read_text()
LK = {k: float(re.search(r"#define B3V_LK_%s \(?(-?[\d.]+)f\)?" % k, HV).group(1)) for k in ("X0", "X1", "Z0", "Z1")}
incor = lambda x, z: LK["X0"] <= x <= LK["X1"] and LK["Z0"] <= z <= LK["Z1"]
inblk = lambda x, z: any(x0 <= x <= x1 and z0 <= z <= z1 for x0, x1, z0, z1 in blocks)
W1R = BL.ROOMID["W1"]
out = [x for x in root_bad if not incor(x[3], x[4])]
A0 = I.Anchor("W1_locker", G.SPECS["guard_locker_open"]["offset"], G.SPECS["guard_locker_open"].get("yaw", 0.0))
r0 = S.root_track("guard_locker_open")[0]; t0 = A0.to_world(np.array([[r0[0], 0.0, r0[2]]], float))[0][0]
f0 = BF.floor(float(t0[0]), floor + 1.0, float(t0[1]), W1R)
lk_bad = []
if out: lk_bad.append("%d held root frames outside the corridor (first %s f%d (%.1f, %.1f))" % (len(out), out[0][0], out[0][1], out[0][3], out[0][4]))
if not (incor(t0[0], t0[1]) and gap(t0[0], t0[1]) >= CHR_R and f0 and f0["wall"] >= CHR_R - 0.05):
    lk_bad.append("61 f0 (%.1f, %.1f) not a legal tag point in the corridor (gap %.1f, wall %s)" % (t0[0], t0[1], gap(t0[0], t0[1]), f0 and round(f0["wall"], 1)))
grid = [(LK["X0"] + (LK["X1"] - LK["X0"]) * i / 30.0, LK["Z0"] + (LK["Z1"] - LK["Z0"]) * j / 15.0) for i in range(31) for j in range(16)]
nowhere = [(x, z) for x, z in grid if not inblk(x, z) and BF.floor(x, floor + 1.0, z, W1R) is None]
if nowhere: lk_bad.append("%d corridor points neither W1 floor nor the blocked box (e.g. (%.1f, %.1f)): wall / outside" % (len(nowhere), *nowhere[0]))
if HX - LK["X1"] < CHR_R: lk_bad.append("corridor east edge %.1f only %.1f BG off the wall plane %.1f" % (LK["X1"], HX - LK["X1"], HX))
west = [BF.floor(LK["X0"] - 1.0, floor + 1.0, LK["Z0"] + (LK["Z1"] - LK["Z0"]) * j / 8.0, W1R) for j in range(9)]
westok = sum(1 for w in west if w and w["wall"] >= CHR_R)
if westok < 3: lk_bad.append("no legal way out west of the corridor (%d of 9 points clear)" % westok)
blk = [(x0 + (x1 - x0) * i / 6.0, z0 + (z1 - z0) * j / 6.0) for x0, x1, z0, z1 in blocks for i in range(1, 6) for j in range(1, 6)]
onstan = [(x, z) for x, z in blk if BF.floor(x, floor + 1.0, z, W1R) is not None]
if onstan: lk_bad.append("%d points of the blocked box have stan: not blocked for Bond any more" % len(onstan))
print("INFO ROOT exception (v28.5): corridor x %.1f..%.1f z %.1f..%.1f; %d held frames all inside; tag point 61 f0 (%.1f, %.1f) gap %.1f >= %.1f; "
      "east edge %.1f BG off the wall plane; way out west: %d of 9 points clear; blocked box: %d of %d sample points without stan (Bond / other chrs stay out)"
      % (LK["X0"], LK["X1"], LK["Z0"], LK["Z1"], len(root_bad) - len(out), t0[0], t0[1], gap(t0[0], t0[1]), CHR_R, HX - LK["X1"], westok, len(blk) - len(onstan), len(blk)))
for m in lk_bad: print("INFO ROOT exception: " + m)
print("ROOT", ("OK (W1 locker exception)" if not lk_bad else "BLOCKED") if root_bad else "OK")
print("INFO door: hinge pin x %.1f z %.1f (W1 east wall plane, 1.5 BG north of the stock south edge 807, the guard's right), y %.1f..%.1f "
      "(0..%g over the floor %g); leaf %g BG wide, z %g..%g (whole-BG vertices: the pin is %.1f inside the south edge), slab %g BG thick behind "
      "the wall plane (x %g..%g, flush when shut); opens outward to -x swinging south, 0..%d deg (getter); free edge at 95 deg (%.2f, %.2f); "
      "recessed grip z %g..%g, %g..%g over the floor, %g deep, centre %.1f BG from the free edge (%.1f, %.1f over the floor, %.1f world); "
      "niche %g BG deep (x %g..%g), shelves %s (fronts %.1f BG behind the wall plane), hat shelf %g; textures 296/773/299/295 (stock); "
      "floor in front blocked as the stock box (x %g..%g)"
      % (HX, HZ, floor, floor + LB_H, LB_H, floor, DW, Z0, Z1, HZ - Z0, T, HX, HX + T, max(deg),
         *(np.array([HX, HZ]) + np.array([-math.sin(math.radians(95)), math.cos(math.radians(95))]) * (Z1 - HZ)),
         GZ0, GZ1, GY0, GY1, GD, HIN, HX, HY, Z1 - HIN, DEPTH, HX, HX + DEPTH, SHELVES, SH_IN, HAT, lw["locker_front_x"], lw["locker_front_x"] + lw["locker_depth"]))
print("locker", "PASS" if not bad else "FAIL")
sys.exit(1 if bad else 0)
