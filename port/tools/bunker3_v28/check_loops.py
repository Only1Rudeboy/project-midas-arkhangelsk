#!/usr/bin/env python3
"""v28.3: which animext extras are loops, read from the STORED data (animext carries no loop flag, unk07 = 0):
a loop's last frame must chain into frame 0 as smoothly as its own frame steps (seam <= inner step max, joints).
Checks the Animation Bot's portAnimExtIsLoop table (b5d2935) against the data seams, the harness stubs against the
table, and that no B3 / flood start site loops by hand any more (portAnimExtStartLoop, port_animloop.h). Exit 1 on a mismatch."""
import re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "port/tools/anim_converter"))
from check_stored import parse_c  # noqa: E402

src = (ROOT / "port/src/port_animext.c").read_text()
hdr = (ROOT / "port/src/port_animext.h").read_text()
en = re.search(r"enum \{\s*PORT_ANIMEXT_KNEE = 0,(.*?)PORT_ANIMEXT_ANIM_COUNT", hdr, re.S).group(1)
names = ["PORT_ANIMEXT_KNEE"] + re.findall(r"(PORT_ANIMEXT_\w+),", en)
ids = {n: i for i, n in enumerate(names)}
case = dict(re.findall(r"case (PORT_ANIMEXT_\w+):\s*return &(port_anim_\w+);", src))

def d16(a, b):
    d = (b - a) % 65536
    return min(d, 65536 - d) * 360.0 / 65536

def step(p, q):
    return max(d16(p["joints"][j][c], q["joints"][j][c]) for j in range(len(p["joints"])) for c in range(3))

seam_loops = set()
rows = []
for n, i in sorted(ids.items(), key=lambda t: t[1]):
    if i < 33 or n not in case: continue
    f = ROOT / "port/src" / (case[n] + ".c")
    if not f.exists(): continue
    d = parse_c(f); fr = d["frames"]
    inner = max(step(fr[k - 1], fr[k]) for k in range(1, len(fr)))
    seam = step(fr[-1], fr[0])
    lp = seam <= inner * 1.05 + 0.01
    if lp: seam_loops.add(i)
    rows.append((i, n[13:], len(fr), inner, seam, lp))
for r in rows:
    print(f"{r[0]:3d} {r[1]:28s} {r[2]:4d} f  inner max {r[3]:6.2f} deg  seam {r[4]:7.2f} deg  {'seam ok' if r[5] else '-'}")
an = (ROOT / "port/src/port_animext.c").read_text()
m = re.search(r"s_anim_loop\[PORT_ANIMEXT_ANIM_COUNT\]\s*=\s*\{(.*?)\};", an, re.S)
code = {ids[t] for t in re.findall(r"\[(PORT_ANIMEXT_\w+)\]\s*=\s*1", m.group(1))} if m else set()
bad = 0
print("data seam ok   :", sorted(seam_loops), "(a seam that blends is necessary, not sufficient: 37/65-68 start AND end on idle f0)")
print("portAnimExtIsLoop:", sorted(code))
nos = sorted(code - seam_loops)
if nos: print("FAIL: loop ids whose last frame does not blend into f0:", nos); bad += 1
want = {35, 36, 38, 39, 41, 43, 44, 49, 52, 54, 58, 59, 60, 62, 63, 64, 69, 70, 71, 72, 76}   # v28.4: b5d2935 + 69-72 (bacf6ff / 9793cb7, 68ffd40: 20 loops); v28.5: + 76 SMOKE_LEAN (b6d99c9: 21 loops)
if code != want: print("FAIL: table != Animation Bot b6d99c9 list", sorted(want)); bad += 1
for st in ["port/tools/bunker3_npc_v8/test_sim.c", "port/tools/bunker3_v28/test_glue.c", "port/tools/flood_v26/test_flood26.c"]:
    t = (ROOT / st).read_text()
    mm = re.search(r"s32 portAnimExtIsLoop\(s32 id\) \{ switch \(id\) \{(.*?)return 1", t)
    sl = {int(x) for x in re.findall(r"case (\d+):", mm.group(1))} if mm else None
    ok = sl == code
    print(("PASS " if ok else "FAIL ") + f"stub {st} == table")
    bad += not ok
# every extra start goes through portAnimExtStartLoop; the only direct modelSetAnimLooping left is the stock talk pair
for f in ["port_bunker3_guards.c", "port_bunker3_game.c", "port_b3v28_game.c", "port_flood26.c", "port_bunker3_guards_v8.inc"]:
    for ln, line in enumerate((ROOT / "port/src" / f).read_text().splitlines(), 1):
        if "modelSetAnimLooping(" in line and not line.lstrip().startswith(("*", "/*")) and "stock talk" not in line:
            print(f"FAIL: direct modelSetAnimLooping {f}:{ln}"); bad += 1
print("loop table", "PASS" if not bad else "FAIL")
sys.exit(1 if bad else 0)
