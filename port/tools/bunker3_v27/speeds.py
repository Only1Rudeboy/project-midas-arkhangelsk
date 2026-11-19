#!/usr/bin/env python3
"""v27 Bunker 3: ground speeds in engine units (BG at model scale 0.1) per tick (1/60 s),
read from the stock animations (assets = ROM extraction) with the engine root-motion model
(port/tools/anim_converter rootmotion.engine_sim, validated by rootmotion_v25).

  Bond      : bondhead.c g_BondMoveAnimationSetup[1] = sprinting, loop frames 7.5..17,
              anim speed = 0.5 * speedforwards (full stick 1.08) = 0.54, headamplitude 0.9
  prisoner  : unarmed male guard sprint = sprinting_one_handed_weapon at 0.5 (chraction.c 3709/3725)
  Trevelyan : Caverns chr 88, guard_sprints_to_pad, two-handed PROP_CHRAUTOSHOT -> sprinting at 0.5
              (body scale 1.0 like guards)
Factor (tunable constant B3_PRISONER_SPEED_FACTOR) = max(1.10 * Bond, Trevelyan) / prisoner.
Prints SPEED lines and checks the C constant in port/src/port_bunker3_rules.h."""
import math, re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "port/tools/anim_converter"))
import animfmt, rootmotion  # noqa: E402
from anim_fk import s16  # noqa: E402

data, entries, doffs, _ = animfmt.load_segments(ROOT)

def steps(name):
    d = animfmt.decode_anim(name, data, entries, doffs[name])
    roots = rootmotion.frames_roots(d["frames_data"])
    out = [0.0]
    for f in range(1, len(roots)):
        out.append(math.hypot(s16(roots[f][0]), s16(roots[f][2])) * rootmotion.CHR_SCALE)
    return out

sp = steps("sprinting"); s1 = steps("sprinting_one_handed_weapon")
mean = lambda a: sum(a) / len(a)
sp_all, s1_all = mean(sp[1:]), mean(s1[1:])
sp_loop = mean(sp[8:18])                 # Bond's loop 7.5..17
bond = sp_loop * 0.54 * 0.9
prisoner = s1_all * 0.5
trev = sp_all * 0.5
target = max(1.10 * bond, trev)
factor = target / prisoner
print(f"SPEED anim sprinting mean {sp_all:.3f} loop8-17 {sp_loop:.3f} per anim frame; sprinting_one_handed_weapon mean {s1_all:.3f}")
print(f"SPEED bond_sprint {bond:.3f} per tick")
print(f"SPEED prisoner_stock_sprint {prisoner:.3f} per tick")
print(f"SPEED trevelyan_caverns_escape {trev:.3f} per tick")
print(f"SPEED target max(1.10*bond={1.10*bond:.3f}, trevelyan={trev:.3f}) = {target:.3f}; factor {factor:.4f}")
print(f"SPEED prisoner_with_factor {prisoner*factor:.3f} per tick ({prisoner*factor/bond:.3f} x Bond)")
h = (ROOT / "port/src/port_bunker3_rules.h").read_text()
m = re.search(r"#define B3_PRISONER_SPEED_FACTOR\s+([0-9.]+)f", h)
c = float(m.group(1)) if m else None
ok = c is not None and abs(c - factor) < 0.0015 and prisoner * c > bond
print(("PASS" if ok else "FAIL") + f": B3_PRISONER_SPEED_FACTOR {c} vs measured {factor:.4f}; prisoner faster than Bond")
sys.exit(0 if ok else 1)
