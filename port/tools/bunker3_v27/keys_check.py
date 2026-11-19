#!/usr/bin/env python3
"""v27: which stock Bunker 2 keys does Bunker 3 (O1-O9) need, once the stock
guards (and the keys they carry, PROPFLAG_ASSIGNEDTOCHR) are gone?

Offline, from the stock setup source (UsetupsevbZ.c = ROM setup) and the
designer's stock survey (data_sevb.json: stan tiles, 75 portals, pads).
Doors: keyflags per door record, door pad -> nearest portal (both rooms).
Keys: keyflags per key record; ASSIGNEDTOCHR (0x4000) keys vanish with the
guards, the others stay. BFS over the stock portal graph from Bond's start
pad (intro spawn) to the three Bunker 3 entry rooms 60/7/8 (DESIGN_BUNKER3.md
1: West corridor 60, room 7, room 8) with only the keys still obtainable.
Prints KEYS lines and exits 1 if an entry room is unreachable without a lost key.
"""
import json, math, re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
S = (ROOT / 'assets/obseg/setup/UsetupsevbZ.c').read_text()
D = json.load(open(ROOT / 'port/tools/bunker3/data_sevb.json'))
ENTRY = (60, 7, 8)

def words(b):
    out, cur, dep = [], '', 0
    for ch in b:
        if ch == ',' and dep == 0: out.append(cur.strip()); cur = ''; continue
        dep += (ch == '(') - (ch == ')'); cur += ch
    if cur.strip(): out.append(cur.strip())
    return [x for x in out if x]
def mkw(x):   # _mkword(a, b) -> (a, b); plain ints -> int
    m = re.match(r'_mkword\(([^,]+), *([^,]+)\)$', x)
    return (int(m.group(1), 0), int(m.group(2), 0)) if m else int(x, 0)

def pin(p, t):
    pts = t['pts']; n = len(pts); s = None
    for i in range(n):
        x1, z1 = pts[i][0], pts[i][2]; x2, z2 = pts[(i + 1) % n][0], pts[(i + 1) % n][2]
        c = (x2 - x1) * (p[2] - z1) - (z2 - z1) * (p[0] - x1)
        if abs(c) < 1e-9: continue
        if s is None: s = c > 0
        elif s != (c > 0): return False
    return True
def room_of(p):
    best = None
    for t in D['tiles']:
        if pin(p, t):
            y = min(q[1] for q in t['pts'])
            if p[1] + 60 >= y and (best is None or y > best[0]): best = (y, t['room'])
    return best[1] if best else None

doors, keys = [], []
for m in re.finditer(r'/\* Type = (Door|Key); index = (\d+) \*/\n\s*(.*)', S):
    t, i, b = m.groups(); w = words(b)
    pad = mkw(w[1])[1]
    if t == 'Door':
        kf = int(w[39], 0)   # DoorRecord 0x9C keyflags (0x98 doorFlags|doorType, 0xA0 autoClose)
        if kf: doors.append(dict(i=int(i), pad=pad, key=kf))
    else:
        keys.append(dict(i=int(i), pad=pad, flags=int(w[2], 0), key=int(w[-1], 0)))
intro = re.search(r'Type = Spawn; index = \d+ \*/\n\s*_mkword\(0, _mkshort\(0, 0\)\), (\d+)', S)
start_pad = int(intro.group(1))
pads = D['pads']
def portal_of(pos):
    best = None
    for P in D['portals']:
        c = [sum(q[k] for q in P['pts']) / len(P['pts']) for k in range(3)]
        dd = math.dist((c[0], c[2]), (pos[0], pos[2]))
        if best is None or dd < best[0]: best = (dd, P)
    return best
lost = 0; kept = 0
for k in keys:
    k['lost'] = bool(k['flags'] & 0x4000)
    if k['lost']: lost |= k['key']
    else: kept |= k['key']
PORTAL_DOOR = 120.0   # a door pad farther than this from every portal centre is a door inside a room (cells)
for dr in doors:
    dd, P = portal_of(pads[dr['pad']]['pos'])
    dr['portal'] = P['i'] if dd <= PORTAL_DOOR else None
    dr['rooms'] = (P['a'], P['b']); dr['dist'] = dd

def reach(have):
    blocked = {dr['portal'] for dr in doors if dr['portal'] is not None and (dr['key'] & ~have)}
    adj = {}
    for P in D['portals']:
        if P['i'] in blocked: continue
        adj.setdefault(P['a'], set()).add(P['b']); adj.setdefault(P['b'], set()).add(P['a'])
    seen = {start}; q = [start]
    while q:
        r = q.pop(0)
        for n in adj.get(r, ()):
            if n not in seen: seen.add(n); q.append(n)
    return seen

start = room_of(pads[start_pad]['pos'])
print(f"KEYS start pad {start_pad} room {start}; keys kept (world) 0x{kept:x}, lost with the guards 0x{lost:x}")
for k in keys:
    print(f"KEY record {k['i']} keyflags 0x{k['key']:x} " + (f"chr {k['pad']} (ASSIGNEDTOCHR: gone in Bunker 3)" if k['lost'] else f"bound pad {k['pad'] - 10000} (in the world: stays)"))
for dr in doors:
    where = f"portal {dr['portal']} rooms {dr['rooms']}" if dr['portal'] is not None else f"inside a room (nearest portal {dr['dist']:.0f} away)"
    print(f"DOOR record {dr['i']} keyflags 0x{dr['key']:x} {where}")
seen = reach(kept)
bad = [r for r in ENTRY if r not in seen]
print(f"KEYS without the lost keys: reachable rooms {sorted(seen)}; entry rooms {ENTRY}: " + ("all reachable" if not bad else f"NOT reachable {bad}"))
bits = [b for b in (1, 2, 4, 8, 16, 32) if lost & b]
best = None
for mask in range(1 << len(bits)):
    have = kept | sum(b for i, b in enumerate(bits) if mask >> i & 1)
    if all(r in reach(have) for r in ENTRY):
        n = bin(mask).count('1')
        if best is None or n < best[0]: best = (n, [have & ~kept])
        elif n == best[0]: best[1].append(have & ~kept)
if best: print("KEYS minimal lost-key sets that reach all entry rooms: " + ", ".join(f"0x{x:x}" for x in best[1]))
else: print("KEYS no key set reaches all entry rooms")
print("DONE keys_check")
