#!/usr/bin/env python3
"""Foot contact frames for Main's footstep sounds / snow prints (v25fix),
derived from the STORED anim data, not keyed by hand.

For every anim: decode as the game reads it (stock: ROM segments,
read-only; ours: the port/src file defining port_anim_<sym>), integrate
the root deltas (rootmotion.engine_to_pose), pose the mesh (guards:
oliveguard + headjoe split; Bond's anims: snowbond, root x pov 1.0438)
and per foot take the sole's lowest vertex Y and the ankle's horizontal
speed. floor = 10th percentile of that foot's sole Y over the anim.
A foot is LIFTED once its sole is > LIFT_Y above floor; a lifted foot
CONTACTS on the first frame its sole is within PLANT_Y of floor AND its
ankle moves < max(PLANT_V, PLANT_VF x the peak speed of that swing) raw
per frame (stock run stance feet still skate 10-60 raw/frame, so ~0 is
relative). Same foot >= MIN_GAP frames apart. A foot that never leaves
the floor gives no contact. Loops (stock walk/run/sprint, enum
comments '/* N loop */') are scanned over two cycles, the second cycle
listed. VENT_CRAWL: the boots drag, so its contacts are the KNEES (shin
parts 12/13, lift only ~2 cm: plant 6 / lift 12 raw).

Output: port/tools/anim_footsteps/b3_footsteps.txt, one line per contact
  anim <id> <frame> <L|R>
<id> = PORT_ANIMEXT_* value (decimal) for the port anims, stock:<name>
(anim table name) for the stock ones. L = the chr's left foot (joints
13/15), R = right (12/14). Frames 0-based in the anim's own frames."""
from __future__ import annotations

import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parent
REPO = TOOLS.parents[1]
for d in ("anim_converter", "anim_bunk", "anim_b3guard", "anim_b3bond"):
    sys.path.insert(0, str(TOOLS / d))
import numpy as np  # noqa: E402

import gen_bunk as GB  # noqa: E402
import rootmotion  # noqa: E402
from check_stored import parse_c  # noqa: E402
from gen_death_common import load_stocks  # noqa: E402

OUT = HERE / "b3_footsteps.txt"
PLANT_Y, PLANT_V, PLANT_VF, LIFT_Y, MIN_GAP = 12.0, 8.0, 0.3, 25.0, 6
STOCK = ["walking", "running", "sprinting"]


def animext_table():
    """[(id, enum, symbol)] from port_animext.h (enum order) and the
    portAnimExtAnim switch in port_animext.c."""
    h = (REPO / "port/src/port_animext.h").read_text()
    body = h[h.index("PORT_ANIMEXT_KNEE = 0"):h.index("PORT_ANIMEXT_ANIM_COUNT")]
    ents = re.findall(r"(PORT_ANIMEXT_[A-Z0-9_]+)\s*(?:=\s*0)?\s*,[ \t]*(/\*[^\n]*?\*/)?", body)
    names = [e[0] for e in ents]
    LOOPS.update(e[0] for e in ents if "loop" in e[1])
    c = (REPO / "port/src/port_animext.c").read_text()
    sw = c[c.index("struct ModelAnimation *portAnimExtAnim(s32 id)"):]
    sw = sw[:sw.index("default:")]
    sym = dict(re.findall(r"case (PORT_ANIMEXT_[A-Z0-9_]+):\s*return &(port_anim_[a-z0-9_]+);", sw))
    return [(i, n, sym.get(n)) for i, n in enumerate(names)]


_DEFS: dict = {}
LOOPS: set = set()


def _file_of(sym):
    """port/src file that defines `struct ModelAnimation <sym>`."""
    if not _DEFS:
        for f in sorted((REPO / "port/src").glob("port_anim_*.c")):
            for m in re.finditer(r"^(?:const )?struct ModelAnimation (port_anim_[a-z0-9_]+)\b", f.read_text(), re.M):
                _DEFS[m.group(1)] = f
    return _DEFS[sym]


def _feet(frames, bond, parts=(14, 15)):
    """per frame: {jid: (sole y, ankle xz)} on the integrated pose."""
    P = rootmotion.engine_to_pose(frames)
    out = []
    if bond:
        import gen_b3bond as G
        K = G.K
        for f in P:
            p = K.from_frame(f)
            p.root = np.array(p.root, float) * G.POV
            W = K.fk(p)
            out.append({j: (float((K.PARTS[j] @ W[j][0] + W[j][1])[:, 1].min()), W[j][1][[0, 2]].copy()) for j in parts})
        return out
    _idle, bones = GB._idle_and_bones()
    for f in P:
        V = GB.world_verts(bones, f)
        W = GB.wmats(bones, f)
        out.append({j: (float(V[j][:, 1].min()), np.array([W[j][3][0], W[j][3][2]])) for j in parts})
    return out


def contacts(frames, loop, bond=False, parts=(14, 15), plant_y=None, lift_y=None):
    plant_y = PLANT_Y if plant_y is None else plant_y
    lift_y = LIFT_Y if lift_y is None else lift_y
    n = len(frames)
    seq = frames + frames if loop else frames
    F = _feet(seq, bond, parts)
    res = []
    for j in parts:
        ys = np.array([F[i][j][0] for i in range(len(F))])
        floor = float(np.percentile(ys, 10))
        xz = [F[i][j][1] for i in range(len(F))]
        vel = [float(np.linalg.norm(xz[i] - xz[i - 1])) if i else 0.0 for i in range(len(F))]
        vel[0] = vel[1]
        lifted, peak, last = False, 0.0, -99
        for i in range(len(F)):
            if ys[i] > floor + lift_y:
                if not lifted:
                    peak = 0.0
                lifted = True
            if lifted:
                peak = max(peak, vel[i])
            planted = ys[i] <= floor + plant_y and vel[i] < max(PLANT_V, PLANT_VF * peak)
            if planted and lifted:
                lifted = False
                if i - last >= MIN_GAP:
                    last = i
                    if not loop or i >= n:      # loops: the second cycle (wrap contacts once)
                        res.append((i % n, "R" if j in (12, 14) else "L"))
    return sorted(set(res))


def main() -> int:
    lines = ["# b3_footsteps.txt -- generated by port/tools/anim_footsteps/gen_footsteps.py from the stored anim data",
             "# anim <id> <frame> <L|R>   (id: PORT_ANIMEXT_* value, or stock:<name>; frame 0-based, 30 fps)",
             f"# planted: sole <= floor+{PLANT_Y:.0f} raw and ankle < {PLANT_V:.0f} raw/frame; contact = first planted frame after a lift > {LIFT_Y:.0f} raw; ankle limit = max({PLANT_V:.0f}, {PLANT_VF} x the swing's peak speed); same foot >= {MIN_GAP} f apart",
             "# id 58 (BOND_B3_VENT_CRAWL): KNEE contacts (the boots drag; plant 6 / lift 12 raw)",
             "# not listed: WATER_* (38-42, no floor contact); anims without a lift-and-plant have no lines",
             "# deaths: a line is a foot (re)planting during the stumble/fall, not a walk step"]
    for name in STOCK:
        fr = load_stocks(name)[name]["frames_data"]
        for f, s in contacts(fr, True):
            lines.append(f"anim stock:{name} {f} {s}")
    for i, enum, sym in animext_table():
        if sym is None:
            continue
        a = parse_c(_file_of(sym))
        bond = "bond" in sym
        if "_WATER_" in enum:
            continue                            # no floor contact (splash, not footsteps)
        if enum == "PORT_ANIMEXT_BOND_B3_VENT_CRAWL":
            cs = contacts(a["frames"], True, bond, (12, 13), plant_y=6.0, lift_y=12.0)
        else:
            cs = contacts(a["frames"], enum in LOOPS, bond)
        for f, s in cs:
            lines.append(f"anim {i} {f} {s}")
        print(f"{i:2d} {enum:42s} {len(a['frames']):4d} f loop={int(enum in LOOPS)} contacts={len(cs)}")
    OUT.write_text("\n".join(lines) + "\n")
    print("wrote", OUT, sum(1 for x in lines if x.startswith("anim ")), "contacts")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
