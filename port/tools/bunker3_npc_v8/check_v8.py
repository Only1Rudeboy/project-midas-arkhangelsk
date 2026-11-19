#!/usr/bin/env python3
"""NPC bot plan v8: live check of the guard rows against the designer data (ef70147, port_bunker3_geo.h) and
the v28 tree. Nothing guessed: every pad / room / alarm comes from the header. Exit 1 on an error; warnings are
known designer-data points (listed in NACHTSCHICHT_LOG.md / plan v8 section 9).
 1 every name exists (pad / route / face / alt / anchor / cover / search point), kind = waypoint / pad / seat / bunk
 2 the pad lies in the row's room, not in a shaft, and that room has a waynet (exception: hold rows, reported)
 3 every guard has a look: pad look, a face pad or a turn; patrol nodes: look for stopAll routes
 4 patrol routes are connected over the waynet (BFS) in both directions of the loop; FLEE targets reachable
 5 no two guards of one difficulty start closer than 40 BG (same floor)
 6 alarm chains: every Melder / 7.19 officer reaches its alarm's room over the waynet; the alarm exists
 7 props per difficulty against MAX_PROPS (src/game/chrai.h) with the v27.2 peak formula (prop_count.py)
 8 grates: order = live grate index, room not a shaft, search point in the grate room"""
import sys, os, re, math, subprocess
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import b3live as L, verteilung_v8 as V
ROOT = str(L.ROOT)
T8 = open(os.path.join(ROOT, 'port/src/port_bunker3_npc_v8_tbl.h')).read()
err, warn = [], []
def E(m): err.append(m)
def W(m): warn.append(m)
OKK = ('wp', 'pad', 'seat', 'bunk')
def wpOf(name):
    i = L.info(name)
    if i['kind'] == 'wp': return i['idx']
    n = L.nearest_wp(i['p'], i['room']); return n[0] if n else None
rows = V.ROWS
ext = re.findall(r'\{ "(\w+)", B3V8_IDLE_(\w+), (-?\d+), (\d+), (\d+), (\d+), (\d+), (\d+), (\d+), (\d+), \{(.*?)\}, (\d), \d \},', T8)   # v8.3: + coldBreak
assert len(ext) == len(rows), (len(ext), len(rows))
hold = {e[0] for e in ext if e[5] == '1'}
stopAll = {e[0] for e in ext if e[4] != '0'}
aext = {e[0]: int(e[8]) for e in ext if e[8] != '0'}
anchors = {e[0]: re.findall(r'\{"(\w+)", "(\w+)", B3V8_IDLE_\w+\}', e[10]) for e in ext}
# 1-3
for r in rows:
    names = [r['pad']] + r['route'] + [x for x in (r['face'], r['alt']) if x] + [a for n, a in anchors[r['pad']]]
    bad = [n for n in names if not L.info(n) or L.info(n)['kind'] not in OKK]
    if bad: E('%s: missing / wrong kind %s' % (r['pad'], bad)); continue
    i = L.info(r['pad'])
    if i['roomkey'] != r['room']: E('%s: pad room %s, row room %s' % (r['pad'], i['roomkey'], r['room']))
    if i['room'] in L.SHAFTS: E('%s: in shaft room %d' % (r['pad'], i['room']))
    if i['room'] in L.WP_ROOMS:
        nw = L.nearest_wp(i['p'], i['room'])
        if nw[1] > 400: W('%s: %d BG from the nearest waypoint %s of %s -> stays at its post (farWp: no v8 walks); in-game check: finds a path on alarm' % (r['pad'], nw[1], L.WPNAME.get(nw[0]), r['room']))
    if i['room'] not in L.WP_ROOMS:
        (W if r['pad'] in hold else E)('%s: room %s has no waynet%s' % (r['pad'], r['room'], ' (hold row: stays at its pad)' if r['pad'] in hold else ''))
    if r['alt']:
        a = L.info(r['alt'])
        if a['room'] not in L.WP_ROOMS or a['room'] in L.SHAFTS: E('%s: alt %s room' % (r['pad'], r['alt']))
    lk = i['look']; has = math.hypot(lk[0], lk[2]) > 0.05
    if not (has or r['face'] or r['pad'] == 'L1_post1' or r['beh'] == 'PATROL'): E('%s: no look' % r['pad'])
    if r['pad'] in stopAll:
        for n in r['route']:
            l2 = L.info(n)['look']
            if math.hypot(l2[0], l2[2]) < 0.05: E('%s: stopAll node %s without look' % (r['pad'], n))
looks = sum(1 for r in rows if L.info(r['pad']) and math.hypot(L.info(r['pad'])['look'][0], L.info(r['pad'])['look'][2]) > 0.05)
# 4 routes
nroutes = 0
for r in rows:
    if r['beh'] not in ('PATROL', 'FLEE') or any(not L.info(n) for n in [r['pad']] + r['route']): continue
    seq = [r['pad']] + r['route'] if r['beh'] == 'FLEE' else r['route'] + r['route'][:1]
    if r['beh'] == 'PATROL' and r['route'][0] != r['pad']:
        seq = [r['pad']] + seq
    for a, b in zip(seq, seq[1:]):
        if a == b: continue
        wa, wb = wpOf(a), wpOf(b)
        if wa is None or wb is None or L.wp_path(wa, wb) is None: E('%s: route %s -> %s not connected' % (r['pad'], a, b))
    for n, a in anchors[r['pad']]:
        for x, y in ((n, a), (a, n)):
            if L.wp_path(wpOf(x), wpOf(y)) is None: E('%s: anchor %s <-> %s not connected' % (r['pad'], n, a))
    nroutes += 1
# 5 overlap
for d in range(4):
    act = [r for r in rows if r['diff'] <= d and L.info(r['pad'])]
    for k, a in enumerate(act):
        for b in act[k + 1:]:
            pa = L.info(a['alt'] or a['pad'])['p'] if a['beh'] == 'BUNK' else L.info(a['pad'])['p']
            pb = L.info(b['alt'] or b['pad'])['p'] if b['beh'] == 'BUNK' else L.info(b['pad'])['p']
            dd = math.dist((pa[0], pa[2]), (pb[0], pb[2]))
            if dd < 40 and abs(pa[1] - pb[1]) < 100: E('%s: %s and %s start %.0f BG apart' % (V.STUFEN[d], a['pad'], b['pad'], dd))
# 6 alarms
LF = r'(-?[\d.]+)f?'
AL = [dict(p=tuple(map(float, x[:3])), room=int(x[6])) for x in re.findall(r'\{\{%s,%s,%s\},\{%s,%s,%s\},(\d+),%s\}' % ((LF,) * 7), L._arr('kB3Alarms'))]
nal = int(re.search(r'#define B3_NALARMS (\d+)', L.G).group(1))
assert len(AL) == nal, (len(AL), nal)
chains = 0
for r in rows:
    al = r['alarm'] or aext.get(r['pad'], 0)
    if not al: continue
    if not 1 <= al <= nal: E('%s: alarm A%02d does not exist' % (r['pad'], al)); continue
    A = AL[al - 1]
    if A['room'] not in L.WP_ROOMS: E('%s: alarm A%02d room %d without waynet' % (r['pad'], al, A['room'])); continue
    wa, wb = wpOf(r['pad']), L.nearest_wp(A['p'], A['room'])[0]
    p = L.wp_path(wa, wb)
    if p is None: E('%s: no path to alarm A%02d' % (r['pad'], al)); continue
    m = sum(math.dist(L.WP[a]['p'], L.WP[b]['p']) for a, b in zip(p, p[1:])) / 53.93
    chains += 1
    print('ALARM %-12s -> A%02d in %-4s %2d waypoints, %5.1f m%s' % (r['pad'], al, L.ROOMKEY.get(A['room']), len(p), m, '  (7.19 officer, from 00)' if not r['alarm'] else ''))
# 7 props
pc = subprocess.run([sys.executable, os.path.join(ROOT, 'port/tools/bunker3_v27_2/prop_count.py')], capture_output=True, text=True).stdout
MAXP = int(re.search(r'#define MAX_PROPS (\d+)', open(os.path.join(ROOT, 'src/game/chrai.h')).read()).group(1))
for d, name in enumerate(V.STUFEN):
    m = re.search(r'PROPS %s: (\d+) figures; level start (\d+) .*?runtime peak (\d+)' % re.escape(name), pc)
    if not m: E('prop_count: no line for %s' % name); continue
    fig, start, peak = map(int, m.groups())
    if fig != V.figures(d): E('%s: prop_count %d figures, plan %d' % (name, fig, V.figures(d)))
    if peak > MAXP: E('%s: peak %d > MAX_PROPS %d' % (name, peak, MAXP))
    print('PROPS %-12s %2d figures (+prisoner), guard props %3d; level start %d, runtime peak %d / MAX_PROPS %d (%d free)' % (name, fig, V.props(d), start, peak, MAXP, MAXP - peak))
# 8 grates
gr = re.findall(r'\{ "(\w+)", "(\w+)", (0|"\w+"), \{', T8)
for k, (n, room, sw) in enumerate(gr):
    if L.NAMES.get(n) != (4, k): E('grate %s: index %d is not the live grate index' % (n, k))
    if L.ROOMID.get(room) in L.SHAFTS or room not in L.ROOMID: E('grate %s: room %s' % (n, room))
    if sw == '0': W('grate %s: no search point in %s (no waynet) - guards there only turn / look' % (n, room))
    elif L.info(sw.strip('"'))['roomkey'] != room: E('grate %s: search point %s not in %s' % (n, sw, room))
cv = re.findall(r'\{ "(B3_cover_\w+)", "(\w+)"', T8)
for n, room in cv:
    i = L.info(n)
    if not i or i['roomkey'] != room or i['room'] not in L.WP_ROOMS: E('cover %s / %s' % (n, room))
print('CHECK rows %d (%d with a pad look), routes %d, alarm chains %d, grates %d, covers %d' % (len(rows), looks, nroutes, chains, len(gr), len(cv)))
for w in warn: print('WARN', w)
for e in err: print('ERROR', e)
print('PASS: check_v8' if not err else 'FAIL: check_v8 (%d errors)' % len(err))
sys.exit(1 if err else 0)
