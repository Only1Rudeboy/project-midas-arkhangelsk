#!/usr/bin/env python3
"""v18: room 93 ventilation hum louder - static check of port_controlpatch.c
(the runtime path itself is exercised by control_v10..v14 test_runtime.c:
volume = 0x7fff * CP_HUM_GAIN at the unit)."""
import re, sys, math
from pathlib import Path
s = (Path(__file__).resolve().parents[2]/'src'/'port_controlpatch.c').read_text()
d = {k: float(v) for k, v in re.findall(r'#define (CP_HUM_(?:GAIN|NEAR|FAR)) ([\d.]+)f', s)}
F = []
def ok(c, m): print(('PASS ' if c else 'FAIL ') + m); (None if c else F.append(m))
ok(set(d) == {'CP_HUM_GAIN', 'CP_HUM_NEAR', 'CP_HUM_FAR'}, 'hum constants present: %s' % d)
g = d.get('CP_HUM_GAIN', 0)
ok(0.40 < g <= 0.80, 'hum gain %.2f: louder than v17 (0.40, %+.1f dB), capped at 0.80 (stays under gunfire / alarms)' % (g, 20 * math.log10(g / 0.40) if g > 0 else -99))
ok(d.get('CP_HUM_NEAR', 0) >= 400 and d.get('CP_HUM_FAR', 0) > d.get('CP_HUM_NEAR', 0) and d.get('CP_HUM_FAR', 0) <= 2000, 'hum near/far %.0f/%.0f (v17 400/1100)' % (d.get('CP_HUM_NEAR', 0), d.get('CP_HUM_FAR', 0)))
body = s[s.index('static void cpHumTick'):s.index('static void cpHumTick') + 1200]
ok('sub_GAME_7F053894(&pos,CP_HUM_NEAR,CP_HUM_FAR)*CP_HUM_GAIN' in body, 'cpHumTick uses the constants (distance volume x gain)')
ok("cpBondRoom()!=CP_ROOM" in body and '!s_cpRt.ventOn' in body, 'hum still only while Bond is in 93 and the ventilation runs (007 shutdown keeps it off)')
sys.exit(1 if F else 0)
