#!/usr/bin/env python3
"""NPC bot v8.2 (after designer 69a3545): live checks on top of check_v8.py / check_v81.py. Nothing hard-coded: names,
positions, waynet, tiles, meta and Main's grate table are read from port_bunker3_geo.h, bunker3_names.json,
b3_meta.json, wp_renumber_9f7280a.json and port_b3v28_meta.h; the designer's notes are only cross-checked.
 A renumber: no NPC table names a removed waypoint (wp_renumber 'removed'); every name of both tables exists and the
   anonymous Room_pathN rows sit at their at() place; the C runtime / sim name pads only (no waypoint index literals)
 B names.json = geo.h lookup table (B3_NNAMES_PRIMARY / B3_NALIASES / B3_NNAMES, same kind / idx per name)
 C farWp: computed from the live waynet (> 400 BG), lists the posts that keep it; A3_guard2 has a waypoint in reach
 D K1 sleepers: the alt (home after waking) pad lies next to its bunk's stand-up point (bind), same room, on the waynet
 E clearance: the posts / covers the designer moved off obstacle edges (69a3545) vs the guard width (src/game chr.c)
 F grate exits: every NPC position (row pads, routes, alts) of every difficulty vs the B1/G5 exit gratings
 G cold idle only in b3_meta cold_rooms (not shafts) or at a designer cold_corner anchor; H flee table without waynet islands; I grate contract (24 / 96)"""
import sys, os, re, math, json, io, contextlib
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import b3live as L, verteilung_v8 as V
ROOT = str(L.ROOT)
rd = lambda p: open(os.path.join(ROOT, p)).read()
class _NS: pass
C = _NS()
_g = {'__name__': 'check_v81', '__file__': os.path.join(HERE, 'check_v81.py')}
with contextlib.redirect_stdout(io.StringIO()):   # reuse check_v81's stan / clearance code (its own output is in test.sh)
    try:
        exec(compile(open(_g['__file__']).read(), _g['__file__'], 'exec'), _g)
    except SystemExit:
        pass
C.__dict__.update(_g)
T3, T8 = rd('port/src/port_bunker3_npc_tbl.h'), rd('port/src/port_bunker3_npc_v8_tbl.h')
META = json.load(open(os.path.join(ROOT, 'port/tools/bunker3/docs/b3_meta.json')))
NJ = json.load(open(os.path.join(ROOT, 'port/tools/bunker3/docs/bunker3_names.json')))
err, warn = [], []
E, W = err.append, warn.append
toks = (set(re.findall(r'"(\w+)"', T3)) | set(re.findall(r'"(\w+)"', T8))) - set(L.ROOMID)
# ------------------------------------------------ A
RN = os.path.join(ROOT, 'port/tools/bunker3/docs/wp_renumber_9f7280a.json')
ren = json.load(open(RN)) if os.path.exists(RN) else {'removed': {}, 'changed': {}}
for n in sorted(toks & set(ren.get('removed', {}))): E('%s: removed by the designer renumbering but still in an NPC table' % n)
for n in sorted(toks):
    if n not in L.NAMES and not n.startswith('B3V8_'): E('%s: not a live name' % n)
ch = sorted(toks & set(ren.get('changed', {})))
anon = [r['pad'] for r in V.ROWS if re.search(r'_path\d+$', r['pad'])] + [n for r in V.ROWS for n in r['route'] if re.search(r'_path\d+$', n)]
src = ''.join(rd(p) for p in ('port/src/port_bunker3_guards.c', 'port/src/port_bunker3_guards_v8.inc', 'port/src/port_bunker3_npc_v8.c',
                              'port/src/port_bunker3_npc.c', 'port/src/port_bunker3_hooks_v8.c', 'port/tools/bunker3_npc_v8/test_sim.c',
                              'port/tools/bunker3_npc_v8/test_v8.c'))
lit = re.findall(r'(?:WaypointPad|WaypointId|SitPad|BoltPad|GratePad)\(\s*\d+\s*\)|kB3WPads\[\s*\d+\s*\]', src)
if lit: E('waypoint / pad index literals in the NPC code: %s' % lit)
print('RENUMBER %d names in the NPC tables, removed ones 0, renumbered-but-same-name %d (%s), anonymous path rows/route nodes %d by place (at()), index literals in code %d' % (
    len(toks), len(ch), ', '.join(ch) or '-', len(anon), len(lit)))
# ------------------------------------------------ B
G = L.G
def d(k): m = re.search(r'#define %s (\d+)' % k, G); return int(m.group(1)) if m else None
c = NJ.get('counts', {})
if (d('B3_NNAMES_PRIMARY'), d('B3_NALIASES'), d('B3_NNAMES')) != (c.get('names'), c.get('aliases'), c.get('lookup_entries')):
    E('names.json counts %s != geo.h %s' % (c, (d('B3_NNAMES_PRIMARY'), d('B3_NALIASES'), d('B3_NNAMES'))))
KC = {v: k for k, v in L.KINDS.items()}
bad = [e['name'] for e in NJ['names'] if L.NAMES.get(e['name']) != (KC.get(e['kind'], -1), e['idx'])]
bad += [a['alias'] for a in NJ.get('aliases', []) if L.NAMES.get(a['alias']) != (KC.get(a['kind'], -1), a['idx'])]
if bad: E('names.json vs geo.h kind/idx differ: %s' % bad[:10])
print('NAMES names.json %d + %d aliases = %d = geo.h B3_NNAMES %d, kind/idx equal %s' % (c.get('names'), c.get('aliases'), c.get('lookup_entries'), d('B3_NNAMES'), not bad))
# ------------------------------------------------ C
far = re.findall(r'\{ "(\w+)", B3V8_IDLE_\w+, (?:-?\d+, ){8}\{.*?\}, (\d), \d \}', T8)   # v8.3: + coldBreak
keep = [n for n, f in far if f == '1']
for n in ('A3_guard2',):
    i = L.info(n); w = L.nearest_wp(i['p'], i['room'])
    print('FARWP %s: nearest waypoint %s at %.0f BG (limit 400) -> farWp %s' % (n, L.WPNAME.get(w[0]), w[1], dict(far).get(n)))
    if dict(far).get(n) != ('1' if w[1] > 400 else '0'): E('%s farWp flag does not match the live distance' % n)
print('FARWP rows with farWp: %s' % (', '.join(keep) or 'none'))
# ------------------------------------------------ D
for r in V.ROWS:
    if r['beh'] != 'BUNK': continue
    b, a = L.rec(r['pad']), L.info(r['alt'])
    dd = math.dist((b['bind'][0], b['bind'][2]), (a['p'][0], a['p'][2]))
    s = C.stan(r['alt'], 'alt')
    print('BUNK %-9s alt %-12s %.0f BG from the stand-up point, room %s, wall %.1f BG, waypoint part %s' % (
        r['pad'], r['alt'], dd, a['roomkey'], s['wall'] if s else -1, 'main' if L.COMP[a['idx']] == L.MAIN else 'ISLAND'))
    if a['room'] != b['room'] or dd > 60 or L.COMP[a['idx']] != L.MAIN: E('%s: alt %s %.0f BG from its bunk / other room / island' % (r['pad'], r['alt'], dd))
# ------------------------------------------------ E
watch = [n for n in ('D1_east', 'B3_cover_D1', 'D1_mg1', 'K2_guard3', 'D1_guard2', 'K1_sleeper3', 'B1_guard1', 'A3_guard2') if n in L.NAMES]
for n in watch:
    s = C.stan(n, 'watch')
    used = n in toks
    if not s: E('%s: no floor under it' % n); continue
    print('CLEAR %-12s %-4s %5.1f BG to the nearest wall / obstacle edge (guard width %.1f BG)%s' % (n, s['room'], s['wall'], C.CLR, '' if used else '  (not used by an NPC row)'))
    if used and s['wall'] < C.CLR: E('%s %.1f BG < guard width' % (n, s['wall']))
    elif s['wall'] < C.CLR: W('%s %.1f BG < guard width (designer pad, no NPC row)' % (n, s['wall']))
# ------------------------------------------------ F
pos = {}
for r in V.ROWS:
    for n in [r['pad'], r['alt']] + r['route']:
        if n: pos.setdefault(n, r['ab'])
for g in META['grates']:
    if not g['name'].endswith('_exit'): continue
    # v8.3.2: positions after the NPC runtime pad moves (verteilung_v8.PAD_MOVES, applied by b3gdAppend)
    xz = lambda n: getattr(V, 'PAD_MOVES', {}).get(n) or (L.info(n)['p'][0], L.info(n)['p'][2])
    gc = g['center']; cand = [(math.dist(xz(n), (gc[0], gc[2])), n) for n in pos if L.info(n).get('room') == L.ROOMID[g['room_below']]]
    if not cand: print('EXIT %-14s %s: no NPC position in the room' % (g['name'], g['room_below'])); continue
    best = min(cand)
    p3 = L.info(best[1])['p']; d3 = math.dist(p3, gc)
    print('EXIT %-14s %s: nearest NPC position %s (from %s)%s %.0f BG on the floor plane (%.0f BG 3D from the opening)' % (g['name'], g['room_below'], best[1], pos[best[1]], ' [moved]' if best[1] in getattr(V, 'PAD_MOVES', {}) else '', best[0], d3))
    if best[0] < 165: W('%s: Bond drops %.0f BG (floor plane) beside %s (from %s); designer c2b0a5b keeps >= 150 BG, Main wants >= 165' % (g['name'], best[0], best[1], pos[best[1]]))
# ------------------------------------------------ G
COLD = {m['room'] for m in META.get('cold_rooms', []) if not m.get('shaft')}
rows8 = re.findall(r'\{ "(\w+)", B3V8_IDLE_(\w+),', T8)
room = {r['pad']: r['room'] for r in V.ROWS}
for n, k in rows8:
    if k == 'COLD' and room[n] not in COLD: E('%s: cold idle outside the cold rooms' % n)
    if k == 'BORED' and room[n] in COLD: E('%s: bored idle in cold room %s' % (n, room[n]))
CA = {a['name'] for a in META.get('idle_anchors', []) if a.get('idle') == 'cold_corner'}   # designer's explicit cold spots
for frm, anc, k in re.findall(r'\{"(\w+)", "(\w+)", B3V8_IDLE_(\w+)\}', T8):
    if k == 'COLD' and L.info(anc)['roomkey'] not in COLD and anc not in CA: E('cold anchor %s neither in a cold room nor a designer cold_corner' % anc)
    if k == 'COLD' and L.info(anc)['roomkey'] not in COLD: print('COLD anchor %s in %s: designer idle_anchor cold_corner, room not in cold_rooms (kept, designer note)' % (anc, L.info(anc)['roomkey']))
inc = [(r['pad'], r['room'], r['ext'].get('idle') or '-') for r in V.ROWS if r['room'] in COLD]
print('COLD rooms %s (shafts left out); NPC rows there: %s' % (sorted(COLD), inc or 'none'))
# ------------------------------------------------ H
fl = re.findall(r'\{ "(\w+)", "(\w+)" \}', T8.split('kB3V8Flee')[1].split('};')[0])
isl = [f for _, f in fl if L.COMP[L.NAMES[f][1]] != L.MAIN]
parts = sorted({L.ROOMKEY[L.WP[i]['room']] for i in range(len(L.WP)) if L.COMP[i] != L.MAIN})
if isl: E('flee table has island pads %s' % isl)
print('FLEE %d pads, all in the main waynet part (islands %s left out)' % (len(fl), parts))
for r in V.ROWS:
    for n in [r['pad']] + r['route']:
        i = L.info(n); w = L.nearest_wp(i['p'], i['room'])
        if w and L.COMP[w[0]] != L.MAIN and not r['ext'].get('hold'): E('%s: on island %s without hold' % (r['pad'], i['roomkey']))
# ------------------------------------------------ I
M = rd('port/src/port_b3v28_meta.h'); i = M.find('kB3vGrates['); mb = M[i:M.find('};', i)]
mg = re.findall(r'\{ "(\w+)", "\w+", "\w+", \d, \{([^}]*)\}', mb)
vg = re.findall(r'\{ "(\w+)", "\w+", (?:0|"\w+"), \{([^}]*)\}', T8)
nb = sum(len(g['bolts']) for g in META['grates'])
if not (len(mg) == len(vg) == len(META['grates'])) or [a for a, _ in mg] != [a for a, _ in vg] or nb != 4 * len(vg): E('grate contract')
print('GRATES meta %d / Main %d / v8 %d, same order %s, bolts %d' % (len(META['grates']), len(mg), len(vg), [a for a, _ in mg] == [a for a, _ in vg], nb))
for w in warn: print('WARN', w)
for e in err: print('ERROR', e)
print('PASS: check_v82' if not err else 'FAIL: check_v82 (%d errors)' % len(err))
sys.exit(1 if err else 0)
