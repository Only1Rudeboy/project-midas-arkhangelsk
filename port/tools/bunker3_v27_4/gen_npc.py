#!/usr/bin/env python3
"""v27.4 (from v27.2): B3WPad.look is f32 since designer 428f0a1, so the L1_post1 turn look
comes from the live kB3WPads look of L1_post1 in port_bunker3_geo.h (checked against
bunker3_names.json); 8 s / 4 s unchanged; no fallback any more (a missing look fails).
v27.2 text: (from v27.1): adds the turning look of L1_post1 (4 s into L2 through T42), read
from the designer's bunker3_names.json 'look' of L1_post1 when present, else the Level
Designer's value (-0.447, 0, -0.894). v27.1 text: port/src/port_bunker3_npc_tbl.h from the NPC bot's plan v3 table
(/workspace/npc_bunker3/scratch_v3/verteilung_v3.py, rows E) plus Main's behaviour
annotations below (routes, stops, seats, bunks, alarm raisers). The plan rows are the
source: a row missing here or an annotation for a pad not in the plan fails the run."""
import sys, os, json, math
sys.path.insert(0, '/workspace/npc_bunker3/scratch_v3')
import verteilung_v3 as V
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../..')
OUT = os.path.join(ROOT, 'port/src/port_bunker3_npc_tbl.h')
# behaviour: POST PATROL SIT BUNK CIV FLEE SNIPER AMBUSH
P, R, S, B, C, F, N, A = 'POST', 'PATROL', 'SIT', 'BUNK', 'CIV', 'FLEE', 'SNIPER', 'AMBUSH'
# pad: (behaviour, route/target names, stop node index, stop s, face name, face away, alarm A0x, body override, bunk fallback)
ANN = {
 'W1_seat2': (S, [], -1, 0, None, 0, 1, None, None),
 'W1_post2': (P,), 'O2_post1': (P,), 'O2_gallery': (N,),
 'O1_patrol1': (R, ['O1_patrol1', 'O2_hub']),
 'K1_bunk1': (B, [], -1, 0, None, 0, 0, None, 'K1_sleeper1'),
 'K1_bunk3': (B, [], -1, 0, None, 0, 0, None, 'K1_sleeper2'),
 'K1_bunk5': (B, [], -1, 0, None, 0, 0, None, 'K1_sleeper3'),
 'K1_hub': (R, ['K1_hub', 'K4_hub']),
 'K5_hub': (F, ['K4_hub'], -1, 0, None, 0, 0, 'BODY_Scientist_2_Female', None),
 'K6_hub': (R, ['K6_hub', 'K6_T21', 'K6_west', 'K6_T37']),
 'K6_west': (R, ['K6_west', 'K6_T21', 'K6_hub', 'K6_T37']),          # the same ring the other way round
 'M1_seat1': (S,), 'M1_seat6': (S,), 'M1_seat3': (S,), 'M6_seat1': (S,), 'Z2_seat1': (S,),
 'M1_path2': (P,),
 'M2_civilian1': (F, ['M3_hub']),
 'M7_post1': (P, [], -1, 0, None, 0, 6), 'A1_post1': (P, [], -1, 0, None, 0, 5),
 'A1_mg2': (P,), 'A3_guard2': (P,), 'A3_guard4': (P,),
 'A3_hub': (R, ['A3_hub', 'A3_T22', 'A3_T47', 'A3_T24']),
 'U6b_P06': (R, ['U6b_P06', 'U6b_T29'], 1, 3),                         # 3 s stop at the east end (+x)
 'U6b_hub': (R, ['U6b_hub', 'U6b_T29', 'U6b_P06'], 1, 3),              # offset second patrol
 'U5a_hub': (R, ['U5a_P05', 'U5a_hub', 'U5a_P03', 'U5a_hub'], 1, 4, 'U5a_T23', 1),   # 4 s stop, back to the T23 (U5b) opening
 'U2_hub': (R, ['U2_hub', 'U2_P08', 'U2_hub', 'U2_P01']),
 'L1_path1': (C,), 'L1_post1': (P,), 'L3_post1': (P, [], -1, 0, None, 0, 8),
 'V1_hub': (R, ['V1_hub', 'V1_P09', 'V1_P11']),
 'V1_path1': (R, ['V1_path1', 'V1_path2', 'V2_hub']),
 'V2_hub': (R, ['V2_hub', 'V2_P10']),
 'G1_patrol1': (R, ['G1_patrol1', 'G3_hub']),
 'G1_patrol2': (R, ['G1_patrol2', 'G1_west1', 'G1_west2']),
 'G1_mg1': (P,), 'G1_mg2': (P,), 'G1_path1': (C,),
 'G2_post1': (P, [], -1, 0, None, 0, 7), 'G2_path2': (C,),
 'G5_post1': (P, [], -1, 0, None, 0, 10),
 'G5_path3': (C, [], -1, 0, None, 0, 0, 'BODY_Scientist_2_Female'), 'G5_path1': (C,),
 'G5_path2': (P,), 'G6_hub': (P,), 'G7_hub': (P,),
 'G8a_patrol1': (R, ['G8a_patrol1', 'G8_path6', 'G8_path7']),
 'G8a_patrol2': (R, ['G8a_patrol2', 'G8_hub']),
 'G8_path3': (R, ['G8_path3', 'G8_path4', 'G8_path5', 'G8_path4']),
 'G8b_ambush1': (A,),
 'Y1a_hub': (R, ['Y1a_hub', 'Y1a_P12'], 0, 4, 'Y1a_T69', 0),            # 4 s stop looking at T69
 'Y1b_A09': (P, [], -1, 0, None, 0, 9), 'Y1b_hub': (P,),
 'Z3_post1': (P, [], -1, 0, None, 0, 2), 'Z3_post2': (P,),
 'Z1_hub': (R, ['Z1_hub', 'Z1_T74', 'Z1_hub', 'Z1_T75']),
 'Z2_path1': (P,),
 'A4_hub': (R, ['A4_hub', 'A4_path1', 'A4_T72']),
 'D1_hub': (P,), 'D1_east': (P,),
 'B1_officer1': (P,), 'B1_guard1': (P,), 'B1_post2': (P,), 'B1_wp_north': (P,), 'B1_path2': (P,), 'B1_sniper': (N,),
}
# v27.2: a post that turns: (pad, every s, look s) -> alt look from the names json or the fallback
TURN = {'L1_post1': (8, 4, (-0.447, 0.0, -0.894))}
NAMES_JSON = os.path.join(ROOT, 'port/tools/bunker3/docs/bunker3_names.json')
GEO_H = os.path.join(ROOT, 'port/src/port_bunker3_geo.h')
def turn_look(pad):
    import re
    every, sec, _ = TURN[pad]
    G = open(GEO_H).read()
    names = {n: (int(k), int(i)) for n, k, i in re.findall(r'\{"([^"]+)",(\d),(\d+)\}', G)}
    fl = r'(-?[\d.]+)f'
    body = re.search(r'kB3WPads\[[^\]]*\] = \{(.*?)\};\n', G, re.S).group(1)
    wq = re.findall(r'\{\{%s,%s,%s\},\{%s,%s,%s\},\d+,' % ((fl,) * 6), body)
    k, i = names[pad]
    if k != 0: sys.exit('FAIL: %s is no waypoint pad' % pad)
    lk = tuple(float(v) for v in wq[i][3:6])
    jl = [e.get('look') for e in json.load(open(NAMES_JSON))['names'] if e.get('name') == pad]
    if not jl or not jl[0] or any(abs(a - b) > 1e-4 for a, b in zip(lk, jl[0])):
        sys.exit('FAIL: %s look kB3WPads %s vs bunker3_names.json %s' % (pad, lk, jl))
    return every, sec, lk, 'kB3WPads (port_bunker3_geo.h, = bunker3_names.json)'
TYPES = ['STD', 'MAN', 'ELI', 'OFF', 'HVY', 'SNP', 'BOS', 'ZIV']
def main():
    pads = [r[4] for r in V.E]
    miss = [p for p in pads if p not in ANN]; extra = [p for p in ANN if p not in pads]
    if miss or extra: sys.exit('FAIL: annotations vs plan rows: missing %s, extra %s' % (miss, extra))
    out = ['/* generated by port/tools/bunker3_v27_4/gen_npc.py from the NPC bot plan v3 (verteilung_v3.py rows E)',
           ' * and Main\'s behaviour annotations; do not edit by hand. */',
           '#define B3N_NROWS %d' % len(V.E),
           'static const B3NpcRow kB3NpcRows[B3N_NROWS] = {']
    for r in V.E:
        a = ANN[r[4]] + (None,) * 9
        beh, route, stop, sec, face, away, alarm, body, alt = a[:9]
        route = route or []
        rs = ', '.join('"%s"' % x for x in route) or '0'
        te, ts, tl = 0, 0, (0.0, 0.0, 0.0)
        if r[4] in TURN:
            te, ts, tl, src = turn_look(r[4]); n = math.hypot(tl[0], tl[2]) or 1.0; tl = (tl[0] / n, 0.0, tl[2] / n)
            print('gen_npc: %s turns every %d s for %d s to look (%.3f, 0, %.3f) from %s' % (r[4], te, ts, tl[0], tl[2], src))
        out.append('  { "%s", "%s", B3N_%s, %d, B3N_%s, %d, %d, %s, %d, {%s}, %d, %d, %s, %d, %s, %d, %d, {%.4ff, %.4ff} },   /* %s */' % (
            r[4], r[1], r[2], V.ORD[r[3]], beh, r[6], alarm or 0, body or '-1', len(route), rs,
            -1 if stop is None else stop, sec or 0, '"%s"' % face if face else '0', away or 0, '"%s"' % alt if alt else '0',
            te, ts, tl[0], tl[2], r[5].replace('*/', '')))
    out.append('};')
    open(OUT, 'w').write('\n'.join(out) + '\n')
    print('gen_npc: %d rows -> %s' % (len(V.E), os.path.relpath(OUT, ROOT)))
main()
