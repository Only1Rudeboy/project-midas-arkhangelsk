#!/usr/bin/env python3
"""The portAnimExtIsLoop table (port_animext.c s_anim_loop) must list exactly
the enum entries commented "/* N loop */" in port_animext.h, and every one of
them must be a cycle in the stored data (last frame -> f0 no bigger than the
anim's own largest frame step + 3 deg and <= 15 deg; the C test checks the same on the
compiled data)."""
import math
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "port/tools/anim_footsteps"))
import gen_footsteps as F          # noqa: E402
from check_stored import parse_c   # noqa: E402

h = (ROOT / "port/src/port_animext.h").read_text()
c = (ROOT / "port/src/port_animext.c").read_text()
enum = h[h.index("PORT_ANIMEXT_KNEE"):h.index("PORT_ANIMEXT_ANIM_COUNT")]
ids = {e: int(n) for e, n in re.findall(r"(PORT_ANIMEXT_\w+),\s*/\*\s*(\d+)", enum)}
commented = {e for e, _n in re.findall(r"(PORT_ANIMEXT_\w+),\s*/\*\s*(\d+) loop", enum)}
body = re.search(r"s_anim_loop\[PORT_ANIMEXT_ANIM_COUNT\]\s*=\s*\{(.*?)\};", c, re.S).group(1)
table = set(re.findall(r"\[(PORT_ANIMEXT_\w+)\]\s*=\s*1", body))
assert table == commented, ("table vs enum loop comments", sorted(table ^ commented))

sym = {i: s for i, _e, s in F.animext_table()}


def turn(a, b):
    return max(abs(((x - y + 0x8000) & 0xFFFF) - 0x8000) * 360.0 / 65536.0
               for ja, jb in zip(a["joints"], b["joints"]) for x, y in zip(ja, jb))


bad = []
for e in sorted(table, key=ids.get):
    fr = parse_c(F._file_of(sym[ids[e]]))["frames"]
    step = max(turn(fr[k], fr[k + 1]) for k in range(len(fr) - 1))
    seam = turn(fr[-1], fr[0])
    print(f"loop {ids[e]:3d} {e:40s} {len(fr):4d} f  last->f0 {seam:5.1f}  max step {step:5.1f}")
    if not (seam <= step + 3.0 and seam <= 15.0):
        bad.append(e)
assert not bad, bad
print(f"OK: {len(table)} loop ids: {sorted(ids[e] for e in table)}")
