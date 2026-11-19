#!/usr/bin/env python3
"""v27 Bunker 3 prop budget (MAX_PROPS 600), from the stock setup source (UsetupsevbZ.c = ROM
setup), the designer's generated header (port_bunker3_geo.h) and the v27 own props
(port_bunker3_game.c B3G_OWN_* constants). Per difficulty, at level start, plus the runtime peak."""
import re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
S = (ROOT / 'assets/obseg/setup/UsetupsevbZ.c').read_text()
G = (ROOT / 'port/src/port_bunker3_geo.h').read_text()
C = (ROOT / 'port/src/port_bunker3_game.c').read_text()
PROPS = {'Armour', 'Cctv', 'Collectable', 'Door', 'Drone', 'Glass', 'Guard', 'HangingMonitor', 'Hat', 'Key', 'Safe', 'SingleMonitor', 'StandardProp'}
def words(b):
    out, cur, dep = [], '', 0
    for ch in b:
        if ch == ',' and dep == 0: out.append(cur.strip()); cur = ''; continue
        dep += (ch == '(') - (ch == ')'); cur += ch
    if cur.strip(): out.append(cur.strip())
    return [x for x in out if x]
def num(x):
    try: return int(x, 0)
    except ValueError: return 0
recs = []
for m in re.finditer(r'/\* Type = ([A-Za-z]+); index = (\d+) \*/\n\s*(.*)', S):
    t, i, b = m.groups()
    if t in PROPS: recs.append((t, words(b)))
total = len(recs)
guards = sum(1 for t, _ in recs if t == 'Guard')
attached = [(t, w) for t, w in recs if t != 'Guard' and num(w[2]) & 0x4000]
rest = [(t, w) for t, w in recs if t != 'Guard' and not num(w[2]) & 0x4000]
g = lambda k: int(re.search(rf'#define {k} (\d+)', G).group(1))
geo = g('B3_NLEAVES') + g('B3_NHIDDEN') + g('B3_NCAMS') + g('B3_NALARMS') + g('B3_NGRATES')
own = {k: int(v) for k, v in re.findall(r'#define (B3G_OWN_[A-Z_]+) (\d+)', C)}
own_static = own['B3G_OWN_KEYS'] + own['B3G_OWN_ARMOUR']
own_rt = own['B3G_OWN_MINE']
print(f"PROPS stock prop records {total}: guards {guards}, attached to guards (ASSIGNEDTOCHR) {len(attached)}, rest {len(rest)}")
print(f"PROPS Bunker 3 geometry {geo} = {g('B3_NLEAVES')} door leaves + {g('B3_NHIDDEN')} hidden walls + {g('B3_NCAMS')} cameras + {g('B3_NALARMS')} alarms + {g('B3_NGRATES')} gratings")
print(f"PROPS own (v27): {own_static} static ({own['B3G_OWN_KEYS']} keys + {own['B3G_OWN_ARMOUR']} body armour) + {own_rt} runtime (timed mine) = {own_static + own_rt} (limit 8)")
ok = own_static + own_rt <= 8
for d, name in enumerate(('Agent', 'Secret Agent', '00 Agent', '007')):
    live = sum(1 for t, w in rest if not (num(w[3]) >> (4 + d)) & 1)
    start = live + geo + own_static
    squad = (0, 2, 3, 4)[d]
    chrs = 1 + (3 * squad + 3 * 4 * 3 if d >= 1 else 0)   # prisoner + squad + 3 ambushes x 4 guards (3 props each: chr, gun, hat)
    peak = start + chrs + own_rt
    print(f"PROPS {name}: level start {start} (stock {live} + geometry {geo} + own {own_static}); runtime worst case +{chrs + own_rt} "
          f"(prisoner 1, squad {squad}x3, ambush guards {12 if d else 0}x3, mine {own_rt}) = {peak} / 600")
    ok &= peak <= 600
print("PASS: prop budget" if ok else "FAIL: prop budget")
sys.exit(0 if ok else 1)
