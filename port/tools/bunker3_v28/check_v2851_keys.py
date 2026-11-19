#!/usr/bin/env python3
"""v28.5.1 regression: Bunker 3 places no key, and no Bunker 3 door takes one.

v27 put the stock Bunker 2 keys 0x4 / 0x8 on Bond's start pad (the stock start room was locked without
the guards' keys). Since v28 Bond starts on S3_start in the new level, so the keys lay at his feet and he
picked them up at once (v28.5 log: "own records: keys 0xc on pad 774"). Checks:
 1 port_bunker3_game.c: B3G_OWN_KEYS == 0, no PROPDEF_KEY record appended, no keys-needed mask
 2 port_bunker3.c: the door template is a leaf-A record without keyflags; grates clear keyflags
 3 stock setup (UsetupsevbZ.c): every unkeyed leaf A of a +1/-1 pair has an unkeyed leaf B, so the
   copied Bunker 3 doors carry no key whichever pair matches the leaf bbox
Usage: check_v2851_keys.py [port_bunker3_game.c]  (exit 1 on a failure; the a07a97f file must fail 1)
"""
import re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
game = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'port/src/port_bunker3_game.c'
G = game.read_text(); B = (ROOT / 'port/src/port_bunker3.c').read_text()
S = (ROOT / 'assets/obseg/setup/UsetupsevbZ.c').read_text()
fails = 0
def check(ok, msg):
    global fails
    print(('ok   ' if ok else 'FAIL ') + msg); fails += not ok

m = re.search(r'#define B3G_OWN_KEYS (\d+)', G)
check(m and int(m.group(1)) == 0, f"1 B3G_OWN_KEYS = {m.group(1) if m else '?'} (0: no keys placed)")
code = re.sub(r'/\*.*?\*/', '', G, flags=re.S)
check('PROPDEF_KEY' not in code and 'keyTpl' not in code and 'KEYS_NEEDED' not in code, "1 no key template / key record / keys-needed mask in the setup code")

check(re.search(r'tplA \|\| h->type != PROPDEF_DOOR .*d->keyflags', B) is not None, "2 door template: leaf A without keyflags")
check('dr->keyflags = 0' in B, "2 grates: keyflags cleared")

def words(b):
    out, cur, dep = [], '', 0
    for ch in b:
        if ch == ',' and dep == 0: out.append(cur.strip()); cur = ''; continue
        dep += (ch == '(') - (ch == ')'); cur += ch
    if cur.strip(): out.append(cur.strip())
    return [x for x in out if x]
doors = {}
for m in re.finditer(r'/\* Type = Door; index = (\d+) \*/\n\s*(.*)', S):
    w = words(m.group(2)); doors[int(m.group(1))] = int(w[39], 0)   # DoorRecord keyflags (keys_check.py)
bad = [(a, a + 1) for a in sorted(doors) if a + 1 in doors and a % 2 == 0 and doors[a] == 0 and doors[a + 1] != 0]
check(not bad, f"3 stock door pairs: unkeyed leaf A with keyed leaf B: {bad or 'none'} ({len(doors)} stock doors)")
print(f"check_v2851_keys: {fails} FAIL")
sys.exit(1 if fails else 0)
