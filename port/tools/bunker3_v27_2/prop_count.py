#!/usr/bin/env python3
"""v27.2 (from v27.1: the general reinforcement is built and in the peak; NPC bot 007 limit 548). v27.1 text: Bunker 3 prop budget (MAX_PROPS 600; the NPC bot's runtime limit 580), per difficulty:
level start = stock props that still spawn (ROM setup UsetupsevbZ.c, stock guards and their
attached objects skipped) + designer geometry (port_bunker3_geo.h) + Main's own static props
(B3G_OWN_*) + the plan v3 guards of that difficulty (rows port_bunker3_npc_tbl.h x type cost
in port_bunker3_npc.c: chr + weapon + hat). Runtime peak = start + prisoner + full alarm squad
(the Z1_alarm1-4 guards from T4_spawn, b3nSquadType) + the timed mine. O7 ambushes and the
pincer use existing guards (no spawns). The plan's 'general reinforcement 2' is not built; a
second line shows the peak if it were."""
import re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'port/tools/bunker3_v27'))
S = (ROOT / 'assets/obseg/setup/UsetupsevbZ.c').read_text()
G = (ROOT / 'port/src/port_bunker3_geo.h').read_text()
C = (ROOT / 'port/src/port_bunker3_game.c').read_text()
T = (ROOT / 'port/src/port_bunker3_npc_tbl.h').read_text()
N = (ROOT / 'port/src/port_bunker3_npc.c').read_text()
LIMIT_NPC, LIMIT_007, MAX_PROPS = 580, 548, 600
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
recs = [(t, words(b)) for t, i, b in re.findall(r'/\* Type = ([A-Za-z]+); index = (\d+) \*/\n\s*(.*)', S) if t in PROPS]
rest = [(t, w) for t, w in recs if t != 'Guard' and not num(w[2]) & 0x4000]
g = lambda k: int(re.search(rf'#define {k} (\d+)', G).group(1))
geo = g('B3_NLEAVES') + g('B3_NHIDDEN') + g('B3_NCAMS') + g('B3_NALARMS') + g('B3_NGRATES')
own = {k: int(v) for k, v in re.findall(r'#define (B3G_OWN_[A-Z_]+) (\d+)', C)}
own_static = own['B3G_OWN_KEYS'] + own['B3G_OWN_ARMOUR']
# type costs, in enum order STD MAN ELI OFF HVY SNP BOS ZIV
types = ['STD', 'MAN', 'ELI', 'OFF', 'HVY', 'SNP', 'BOS', 'ZIV']
trows = re.findall(r'\{ "(\w[\w-]*)",\s+BODY_\w+,.*?,\s*(\d+),\s*(\d+) \},', N)
assert len(trows) == 8, trows
cost = {types[i]: int(c) for i, (_, c, _) in enumerate(trows)}
rows = [(t, int(d)) for t, d in re.findall(r'\{ "\w+", "\w+", B3N_(\w+), (\d)', T)]
assert len(rows) == int(re.search(r'#define B3N_NROWS (\d+)', T).group(1))
squad_types = lambda n: ['STD' if k < 2 else 'ELI' for k in range(n)]   # b3nSquadType
print(f"PROPS stock rest {len(rest)} records (stock guards + attached skipped); geometry {geo}; own static {own_static} (keys {own['B3G_OWN_KEYS']}, armour {own['B3G_OWN_ARMOUR']}), runtime mine {own['B3G_OWN_MINE']}")
print(f"PROPS type cost: " + ', '.join(f'{t} {cost[t]}' for t in types))
ok = True
for d, name in enumerate(('Agent', 'Secret Agent', '00 Agent', '007')):
    live = sum(1 for t, w in rest if not (num(w[3]) >> (4 + d)) & 1)
    act = [t for t, md in rows if md <= d]
    npc = sum(cost[t] for t in act)
    start = live + geo + own_static + npc
    sq = squad_types((0, 2, 3, 4)[d]); sqp = sum(cost[t] for t in sq)
    mine = own['B3G_OWN_MINE'] if d >= 1 else 0   # thrown only in O7 (not on Agent)
    reinf = 2 * cost['STD'] if d >= 2 else 0   # b3nReinfSize: 00 / 007 2 standard guards
    peak = start + 1 + sqp + reinf + mine
    print(f"PROPS {name}: {len(act) + 1} figures; level start {start} (stock {live} + geometry {geo} + own {own_static} + guards {npc}); "
          f"runtime peak {peak} (+ prisoner 1 + alarm squad {len(sq)} [{'/'.join(sq) or '-'}] {sqp} + reinforcement {reinf // 3} x STD {reinf} + mine {mine}) / limit {LIMIT_NPC} (MAX_PROPS {MAX_PROPS})")
    ok &= peak <= MAX_PROPS
    if d == 3:
        print(f"PROPS 007 runtime peak, all guards + full Z1 squad + reinforcement 2 + mine: {peak} -> {'OK' if peak <= LIMIT_007 else 'ABOVE'} the NPC bot's 007 limit {LIMIT_007} (margin {LIMIT_007 - peak})")
        ok &= peak <= LIMIT_007
print("PASS: prop budget" if ok else "FAIL: prop budget")
sys.exit(0 if ok else 1)
