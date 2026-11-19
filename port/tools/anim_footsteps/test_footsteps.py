#!/usr/bin/env python3
"""Parse b3_footsteps.txt and check every line: `anim <id> <frame> <L|R>`,
id in PORT_ANIMEXT range (or a stock anim name), frame < that anim's
frame count, no duplicates, and the required anims are covered."""
import re
import sys
from pathlib import Path

import gen_footsteps as F
from check_stored import parse_c
from gen_death_common import load_stocks

def main() -> int:
    tab = {i: (e, s) for i, e, s in F.animext_table()}
    h = (F.REPO / "port/src/port_animext.h").read_text()
    count = len(tab)
    # the id list must end on the last enum entry (the list grows per set)
    last = int(re.search(r"/\* (\d+)[^*]*\*/\s*PORT_ANIMEXT_ANIM_COUNT", h).group(1))
    assert "PORT_ANIMEXT_ANIM_COUNT" in h and count >= 64 and count == last + 1, (count, last)
    nfr = {}
    seen, bad = set(), []
    for ln, line in enumerate(F.OUT.read_text().splitlines(), 1):
        if not line or line.startswith("#"):
            continue
        m = re.fullmatch(r"anim (stock:[a-z0-9_]+|\d+) (\d+) ([LR])", line)
        if not m:
            bad.append(f"{ln}: syntax: {line}")
            continue
        aid, fr = m.group(1), int(m.group(2))
        if aid not in nfr:
            if aid.startswith("stock:"):
                nm = aid[6:]
                nfr[aid] = len(load_stocks(nm)[nm]["frames_data"])
            else:
                i = int(aid)
                if not 0 <= i < count:
                    bad.append(f"{ln}: id {i} out of range 0..{count - 1}")
                    continue
                nfr[aid] = len(parse_c(F._file_of(tab[i][1]))["frames"])
        if not 0 <= fr < nfr[aid]:
            bad.append(f"{ln}: frame {fr} out of range for {aid} ({nfr[aid]} f)")
        if line in seen:
            bad.append(f"{ln}: duplicate {line}")
        seen.add(line)
    need = ["stock:walking", "stock:running", "stock:sprinting", "36", "56", "58", "59", "61", "63", "71", "75"]
    for a in need:
        sides = {l.split()[3] for l in seen if l.split()[1] == a}
        if sides != {"L", "R"}:
            bad.append(f"{a}: needs L and R contacts, has {sorted(sides)}")
    for b in bad:
        print("FAIL", b)
    print(f"{len(seen)} contacts in {len(nfr)} anims:", "FAIL" if bad else "PASS")
    return 1 if bad else 0

if __name__ == "__main__":
    raise SystemExit(main())
