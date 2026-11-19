#!/usr/bin/env python3
"""v28.2: the rope landing (anim 56) is fitted to the designer's rope and S3_start. B3V_ROPE_BACK (port_b3v28.h)
must equal gen_b3bond.start_z() - S3_start z, and the rope / pads the Animation Bot fitted to must still be the
designer's (layout.py ROPE_TOP / ROPE_FOOT, names.json S3_start / S3_rope_foot / S3_rope_top). If the designer
moves the rope or the start (start area redesign), this fails: anim 56 needs a refit first."""
import json, math, re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'port/tools/anim_b3bond'))
import gen_b3bond as G
names = {n['name']: n for n in json.load(open(ROOT / 'port/tools/bunker3/docs/bunker3_names.json'))['names']}
lay = (ROOT / 'port/tools/bunker3/layout.py').read_text()
m = re.search(r'^ROPE_TOP, ROPE_FOOT = \(([^)]*)\), \(([^)]*)\)', lay, re.M)
top = [float(v) for v in m.group(1).split(',')]; foot = [float(v) for v in m.group(2).split(',')]
back = float(re.search(r'#define B3V_ROPE_BACK ([0-9.]+)f', (ROOT / 'port/src/port_b3v28.h').read_text()).group(1))
fails = 0
def check(ok, msg):
    global fails
    print(('ok   ' if ok else 'FAIL ') + msg); fails += not ok
check(math.dist(top, G.ROPE_LINE_TOP) < 0.01 and math.dist(foot, G.ROPE_LINE_FOOT) < 0.01, 'rope: layout.py ROPE_TOP %s / ROPE_FOOT %s = anim 56 fit' % (top, foot))
check(math.dist(names['S3_rope_top']['pos_bg'], G.ROPE_LINE_TOP) < 0.01, 'rope: S3_rope_top %s = anchor of the fit' % names['S3_rope_top']['pos_bg'])
check(math.dist(names['S3_rope_foot']['pos_bg'], G.ROPE_FOOT) < 0.01, 'rope: S3_rope_foot %s = fit' % names['S3_rope_foot']['pos_bg'])
check(math.dist(names['S3_start']['pos_bg'], G.S3_START) < 0.01 and names['S3_start']['look'] == [0.0, 0.0, -1.0], 'rope: S3_start %s facing -Z = end of the fit' % names['S3_start']['pos_bg'])
check(abs(G.start_z() - G.S3_START[2] - back) < 0.01, 'rope: B3V_ROPE_BACK %.3f = start_z %.3f - S3_start z' % (back, G.start_z()))
print('check_rope: %d failures' % fails)
sys.exit(fails != 0)
