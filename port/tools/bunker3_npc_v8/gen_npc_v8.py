#!/usr/bin/env python3
"""NPC bot v8: generates port/src/port_bunker3_npc_tbl.h (the B3NpcRow table Main's runtime reads, same
format as v27.4) and port/src/port_bunker3_npc_v8_tbl.h (v8 extras: idle, pairs, anchors, radio list, officer
alarms, grates, covers, room hubs) from verteilung_v8.py and the LIVE designer data (port_bunker3_geo.h,
port/tools/bunker3/docs/b3_meta.json, now designer c2b0a5b). Every name is resolved live; a missing one fails the run.
Usage: gen_npc_v8.py [--check]  (--check: write to a temp dir and compare with the committed headers)."""
import sys, os, json, math, tempfile, filecmp
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import b3live as L, verteilung_v8 as V, b3floor as F
ROOT = str(L.ROOT)
META = json.load(open(os.path.join(ROOT, 'port/tools/bunker3/docs/b3_meta.json')))
IDLE = {None: 'NONE', 'bored': 'BORED', 'talk': 'TALK', 'listen': 'LISTEN', 'smoke': 'SMOKE', 'clipboard': 'CLIPBOARD',
        'locker': 'LOCKER', 'cold': 'COLD', 'workbench': 'WORKBENCH', 'k1_front': 'K1FRONT'}
def die(m): sys.exit('gen_npc_v8 FAIL: ' + m)
SHIFT_NEAR_BG = 600.0   # v8.6: 'erreichbare Naehe von K1' over the waynet
def need(n, why):
    if n not in L.NAMES: die('%s: name %s not in port_bunker3_geo.h' % (why, n))
    return L.info(n)
def c(s): return '"%s"' % s if s else '0'
def wp_len(a, b):
    p = L.wp_path(a, b)
    return None if p is None else sum(math.dist(L.WP[p[k]]['p'], L.WP[p[k + 1]]['p']) for k in range(len(p) - 1))
def near_wp(name):
    i = L.info(name); r = L.nearest_wp(i['p'], i['room']); return r[0] if r else None
# v8.4 FLASHLIGHT_UP 70: the spot under a CEILING grate from which the f0 beam (55 deg up) meets the grate centre.
# Starts on the line grate -> search waypoint (he comes from there), then turns around the grate in 15 deg steps and
# tries 0.9 / 1.1 / 0.8 / 1.25 of the reach: floor tile of the room below (not crawl), wall clearance >= 1.5 guard widths,
# a straight line over floor from the search waypoint (v8.5: or over the waynet to a waypoint of the room with a straight
# line to the spot, F.lamp_course). None (wall grates, no fit): the stock lamp from the search point.
def lamp_spot(m, wi, sw=None):
    if m.get('kind') != 'ceil' or not wi: return None
    lu = V.LAMP_UP; k = lu['bg_per_m'] / 100.0
    lens_y, lens_f = lu['lens_cm'][1] * k, lu['lens_cm'][2] * k
    el = math.atan2(lu['dir'][1], math.hypot(lu['dir'][0], lu['dir'][2]))
    cx, cy, cz = m['center']; rid = m['room_below_id']; fy = wi['p'][1]
    fl = F.floor(cx, fy + 1.0, cz, rid) or F.floor(wi['p'][0], fy + 1.0, wi['p'][2], rid)
    if not fl: return None
    reach = (cy - fl['y'] - lens_y) / math.tan(el) + lens_f
    if reach <= 0: return None
    a0 = math.atan2(wi['p'][0] - cx, wi['p'][2] - cz)
    half = min(m['size']) / 2.0
    L0, D0 = [v * k for v in lu['lens_cm']], lu['dir']
    t = (cy - fl['y'] - L0[1]) / D0[1]
    hl, hf = L0[0] + D0[0] * t, L0[2] + D0[2] * t   # f0 beam at the grate plane in his frame: hl to his right, hf ahead
    # he stands where that point is the grate centre: root = c - hl * right - hf * fwd; yaw swept from facing away from the
    # search point (he comes from there) in 15 deg steps; the lens sits left of his face, so he faces a little off the centre
    y0 = math.atan2(cx - wi['p'][0], cz - wi['p'][2])
    for s in range(0, 13):
        for sg in ((1,) if s in (0, 12) else (1, -1)):
            yaw = y0 + sg * math.radians(15 * s); fw = (math.sin(yaw), math.cos(yaw)); rt = (math.cos(yaw), -math.sin(yaw))
            x, z = cx - hl * rt[0] - hf * fw[0], cz - hl * rt[1] - hf * fw[1]
            q = F.floor(x, fl['y'] + 1.0, z, rid)
            if not q or q['crawl'] or q['wall'] < 1.5 * F.CLR or abs(q['y'] - fl['y']) > 2.0: continue
            if F.lamp_course(sw, x, z, fl['y'] + 1.0, rid) is None: continue   # v8.5: straight, or the waynet to a room waypoint + straight (G5)
            return (round(x, 1), round(q['y'], 1), round(z, 1), round(math.atan2(math.sin(yaw), math.cos(yaw)), 4))
    return None
rows = V.ROWS
idx = {r['pad']: k for k, r in enumerate(rows)}
FIGHT = lambda r: r['type'] not in ('ZIV',)
# ---- pairs (7.6 / 7.9): explicit ext pair, else mutual-closest calm posts in one room within 300 BG (00+)
pair = {k: -1 for k in range(len(rows))}; pfrom = {k: 0 for k in range(len(rows))}
for k, r in enumerate(rows):
    if 'pair' in r['ext']: pair[k] = idx[r['ext']['pair']]; pfrom[k] = max(r['diff'], rows[pair[k]]['diff'])
cand = [k for k, r in enumerate(rows) if r['beh'] == 'POST' and r['type'] not in ('ZIV', 'HVY', 'BOS') and pair[k] < 0]
def dist(a, b): pa, pb = L.info(rows[a]['pad'])['p'], L.info(rows[b]['pad'])['p']; return math.dist(pa, pb)
best = {}
for a in cand:
    o = [(dist(a, b), b) for b in cand if b != a and rows[b]['room'] == rows[a]['room'] and dist(a, b) <= 300.0]
    if o: best[a] = min(o)[1]
for a, b in best.items():
    if best.get(b) == a and pair[a] < 0:
        pair[a], pair[b] = b, a; pfrom[a] = pfrom[b] = max(2, rows[a]['diff'], rows[b]['diff'])
# ---- officer alarms (7.19, 00+): OFF rows without a Melder alarm (not the G6 radio man) -> nearest alarm on the waynet
alarms = sorted((n, i) for n, (k, i) in L.NAMES.items() if k == 3)
def alarm_near(pad):
    s = near_wp(pad); best = None
    import re
    for n, i in alarms:
        # alarm consoles are wall-mounted: their nearest waypoint in the alarm's room
        al = re.findall(r'\{\{%s,%s,%s\},\{(-?\d+),(-?\d+),(-?\d+)\},(\d+),%s\}' % ((L.FL,) * 3 + (L.FL,)), L._arr('kB3Alarms'))[i]
        room = int(al[6]); p = tuple(map(float, al[:3]))
        w = L.nearest_wp(p, room)
        if not w: continue
        d = wp_len(s, w[0])
        if d is not None and (best is None or d < best[0]): best = (d, int(n[1:]), n)
    return best
aext = {}
for k, r in enumerate(rows):
    if r['type'] == 'OFF' and not r['alarm'] and r['pad'] != 'G6_hub':
        b = alarm_near(r['pad'])
        if b: aext[k] = (2, b[1]); print('gen_npc_v8: 7.19 %s (officer, no Melder) -> %s from 00 (waynet %.0f BG)' % (r['pad'], b[2], b[0]))
# ---- radio check (7.2): asked = calm fighter posts / sitters, not M7_post1, not the G6 radio man
RADIO = 'M7_post1'
# v8.2: b3_meta cold_rooms (69a3545): a calm post without its own idle in a cold room (not a shaft) gets the cold idle
# (B3V8_IDLE_COLD) instead of 'bored'. Live from the meta, no room hard-coded.
COLD = {m['room'] for m in META.get('cold_rooms', []) if not m.get('shaft')}
# v8.4: b3_meta warm_zones (designer f4f42dc brings S3K_exhaust_warm: circle in x/z, y range, "no cold idles / breath-cold logic
# inside"): a pad inside one gets no cold idle and no cold anchor, whatever its room. No zones in the meta (c2b0a5b / 245c390):
# nothing changes; the smoker rule (never a COLD_CORNER break, coldBreak 0) stays on its own.
WARM = META.get('warm_zones', [])
def warm_at(name):
    p = L.info(name)['p']
    for z in WARM:
        if math.hypot(p[0] - z['center'][0], p[2] - z['center'][1]) <= z['radius'] and z['y'][0] - 1.0 <= p[1] <= z['y'][1] + 1.0: return z['name']
    return None
FAR_BG = 400   # designer audit.py 'pads' warns above 400 BG
ask = {k for k, r in enumerate(rows) if FIGHT(r) and r['beh'] in ('POST', 'SIT') and r['pad'] not in (RADIO, 'G6_hub')}
# ---- tables
def gen(outdir):
    t = ['/* generated by port/tools/bunker3_npc_v8/gen_npc_v8.py from the NPC bot plan v8 (verteilung_v8.py) and the',
         ' * live designer data c2b0a5b (port_bunker3_geo.h); do not edit by hand. */',
         '#define B3N_NROWS %d' % len(rows), 'static const B3NpcRow kB3NpcRows[B3N_NROWS] = {']
    for r in rows:
        for n in [r['pad']] + r['route'] + [x for x in (r['face'], r['alt']) if x]: need(n, r['pad'])
        rs = ', '.join('"%s"' % x for x in r['route']) or '0'
        te, ts, tl = 0, 0, (0.0, 0.0)
        if r['pad'] == 'L1_post1':   # v27.2/v27.4: 8 s rest, 4 s along the live pad look (into L2)
            lk = L.info('L1_post1')['look']; n = math.hypot(lk[0], lk[2]); te, ts, tl = 8, 4, (lk[0] / n, lk[2] / n)
        t.append('  { "%s", "%s", B3N_%s, %d, B3N_%s, %d, %d, %s, %d, {%s}, %d, %d, %s, %d, %s, %d, %d, {%.4ff, %.4ff} },   /* %s */' % (
            r['pad'], r['room'], r['type'], r['diff'], r['beh'], r['prio'], r['alarm'], r['body'] or '-1', len(r['route']), rs,
            r['stop'], r['sec'], c(r['face']), r['away'], c(r['alt']), te, ts, tl[0], tl[1], r['note'].replace('*/', '')))
    t.append('};')
    open(os.path.join(outdir, 'port_bunker3_npc_tbl.h'), 'w').write('\n'.join(t) + '\n')
    x = ['/* generated by port/tools/bunker3_npc_v8/gen_npc_v8.py (NPC bot plan v8, designer c2b0a5b); do not edit by hand. */',
         '#define B3V8_NROWS %d' % len(rows), 'static const B3V8Row kB3V8Rows[B3V8_NROWS] = {']
    for k, r in enumerate(rows):
        e = r['ext']
        idle = e.get('idle') or ((('cold' if r['room'] in COLD and not warm_at(r['pad']) else 'bored')) if r['beh'] == 'POST' and r['type'] not in ('ZIV',) else None)
        an = [t for t in e.get('anchors', []) if not (IDLE[t[2]] == 'COLD' and warm_at(t[1]))]   # no cold anchor in a warm zone
        if len(an) != len(e.get('anchors', [])): print('gen_npc_v8: %s: cold anchor in a warm zone dropped' % r['pad'])
        for node, a, kind in an: need(node, r['pad']); need(a, r['pad'])
        al = aext.get(k, (0, 0))
        anc = ', '.join('{"%s", "%s", B3V8_IDLE_%s}' % (n, a, IDLE[kd]) for n, a, kd in an) or '{0, 0, 0}'
        pi = L.info(r['pad']); nw = L.nearest_wp(pi['p'], pi['room'])
        far = 1 if r['beh'] in ('POST', 'SIT') and (nw is None or nw[1] > FAR_BG) else 0   # 9f7280a audit: > 400 BG from the room's waynet
        if far: print('gen_npc_v8: %s is %d BG from the nearest waypoint of %s -> stays at its post (no v8 walks)' % (r['pad'], nw[1] if nw else -1, r['room']))
        # v8.3.1: smokers never get a COLD_CORNER break, even in a b3_meta cold_room. S3_smoker stands at the
        # warm exhaust chimney of the air-intake station (that's why he's there). COLD_CORNER stays only at
        # W2_coldcorner (W1_round1). Variety later comes from the Animation Bot's lean variant, not from here.
        cb = 0
        x.append('  { "%s", B3V8_IDLE_%s, %d, %d, %d, %d, %d, %d, %d, %d, {%s}, %d, %d },' % (
            r['pad'], IDLE[idle], pair[k], pfrom[k], e.get('stopAll', 0), e.get('hold', 0), 1 if k in ask else 0, al[0], al[1], len(an), anc, far, cb))
    x.append('};')
    g = []
    for i, m in enumerate(META['grates']):
        if L.NAMES.get(m['name']) != (4, i): die('grate order %s' % m['name'])
        room = m['room_below']; rid = m['room_below_id']
        if L.ROOMID.get(room) != rid or rid in L.SHAFTS: die('grate room %s %s' % (m['name'], room))
        w = m['nearest_waypoint']['name']; wi = need(w, m['name'])
        sw = w if wi['room'] == rid else None   # S3_grate_tower: F points into W2 (S3K has no waynet) -> no search point
        ls = lamp_spot(m, wi if sw else None, sw)
        g.append('  { "%s", "%s", %s, {%.1ff, %.1ff, %.1ff}, %d, {%.1ff, %.1ff, %.1ff}, %.4ff, %d },' % (m['name'], room, c(sw), *m['center'], 1 if m['name'] == 'S3_grate_tower' else 0,
                 *(ls or (0.0, 0.0, 0.0, 0.0)), 1 if ls else 0))
    x += ['#define B3V8_NGRATES %d' % len(g), 'static const B3V8Grate kB3V8Grates[B3V8_NGRATES] = {'] + g + ['};']
    cv = []
    for m in META['cover_pads']:
        i = need(m['name'], 'cover')
        if i['roomkey'] != m['room']: die('cover room %s' % m['name'])
        if i['room'] not in L.WP_ROOMS: die('cover %s room without waynet' % m['name'])
        cv.append('  { "%s", "%s", %.1ff, %d },' % (m['name'], m['room'], m['cover_h'], 1 if m['stance'] == 'crouched' else 0))
    x += ['#define B3V8_NCOVERS %d' % len(cv), 'static const B3V8Cover kB3V8Covers[B3V8_NCOVERS] = {'] + cv + ['};']
    hubs = []
    for i, w in enumerate(L.WP):
        if w['role'] == 3 and L.WPNAME.get(i) and not any('"%s"' % L.ROOMKEY[w['room']] in h for h in hubs): hubs.append('  { "%s", "%s" },' % (L.ROOMKEY[w['room']], L.WPNAME[i]))
    fl = []
    for i, w in enumerate(L.WP):   # 7.18 flee targets: the door and hub waypoints of each room
        # v8.2: not from a waynet island (S3K, A5): v8Danger also takes flee pads of other rooms within 8 m, and an
        # island pad behind a wall (A5_hub next to A4) is unreachable; an island guard keeps its home / hub / route pads
        if w['role'] in (0, 3) and L.WPNAME.get(i) and w['room'] not in L.SHAFTS and L.COMP[i] == L.MAIN: fl.append('  { "%s", "%s" },' % (L.ROOMKEY[w['room']], L.WPNAME[i]))
    x += ['#define B3V8_NFLEE %d' % len(fl), 'static const B3V8Hub kB3V8Flee[B3V8_NFLEE] = {'] + fl + ['};']
    x += ['#define B3V8_NHUBS %d' % len(hubs), 'static const B3V8Hub kB3V8Hubs[B3V8_NHUBS] = {'] + hubs + ['};',
          '#define B3V8_RADIO_PAD "%s"' % RADIO]
    # v8.3.2: runtime pad moves (verteilung_v8.PAD_MOVES, Main order): from = the live designer spot, to = the new spot (BG)
    pm = []
    for n, (tx, tz) in sorted(V.PAD_MOVES.items()):
        i = need(n, 'PAD_MOVES')
        if i['kind'] not in ('pad', 'wp'): die('PAD_MOVES %s: kind %s (only plain pads / waypoints)' % (n, i['kind']))
        if math.dist((i['p'][0], i['p'][2]), (tx, tz)) > 40.0: die('PAD_MOVES %s: %.0f BG is no small nudge' % (n, math.dist((i['p'][0], i['p'][2]), (tx, tz))))
        pm.append('  { "%s", "%s", {%.2ff, %.2ff}, {%.2ff, %.2ff} },' % (n, i['roomkey'], i['p'][0], i['p'][2], tx, tz))
    x += ['#define B3V8_NPADMOVES %d' % len(pm), 'static const B3V8PadMove kB3V8PadMoves[B3V8_NPADMOVES + 1] = {'] + pm + ['  { 0, 0, {0.0f, 0.0f}, {0.0f, 0.0f} },', '};']
    # v8.3.2: lighter pair 67/68 (row ext 'lighter' = (taker row pad, taker spot pad)): giver on its pad, taker walks to the spot
    lt = []
    for k, r in enumerate(rows):
        if 'lighter' not in r['ext']: continue
        tk, sp = r['ext']['lighter']
        if tk not in idx: die('lighter %s: taker %s is no row' % (r['pad'], tk))
        si, gi = need(sp, 'lighter spot'), need(r['pad'], 'lighter giver')
        if si['room'] != gi['room'] or rows[idx[tk]]['room'] != r['room']: die('lighter %s: giver / taker / spot not in one room' % r['pad'])
        if pair[k] != idx[tk]: die('lighter %s: taker %s is not its pair partner' % (r['pad'], tk))
        lt.append('  { "%s", "%s", "%s", %d },' % (r['pad'], tk, sp, max(r['diff'], rows[idx[tk]]['diff'])))
    x += ['#define B3V8_NLIGHTER %d' % len(lt), 'static const B3V8Lighter kB3V8Lighter[B3V8_NLIGHTER + 1] = {'] + lt + ['  { 0, 0, 0, 0 },', '};']
    # v8.6 shift change (plan 7.5, Main 12.11.): the relief row (ext 'shift'), the K1 sleeper rows it may wake (live BUNK rows
    # of its room with a stand pad), the post the woken sleeper takes over: a quiet post of the room (no Melder, not the
    # W1 start group) within SHIFT_NEAR_BG over the waynet - none in the data -> the relief guard's own pad (a real relief)
    sh = [k for k, r in enumerate(rows) if r['ext'].get('shift') == 'relief']
    if len(sh) > 1: die('more than one shift relief row')
    shp, sht, shs = '0', '0', []
    if sh:
        rr = rows[sh[0]]
        if rr['beh'] != 'POST' or rr['alarm'] or rr['diff'] < 1: die('shift relief %s: must be a quiet post from SA' % rr['pad'])
        shs = [r['pad'] for r in rows if r['beh'] == 'BUNK' and r['room'] == rr['room'] and r['alt'] and need(r['alt'], 'shift stand')]
        if not shs: die('shift relief %s: no sleeper rows in %s' % (rr['pad'], rr['room']))
        hub = near_wp(rr['pad']); cand = []
        for k, r in enumerate(rows):
            if k == sh[0] or r['beh'] != 'POST' or r['alarm'] or r['type'] in ('ZIV', 'HVY', 'BOS', 'OFF') or r['room'] == 'W1': continue
            w = near_wp(r['pad']); dd = wp_len(hub, w) if hub is not None and w is not None else None
            if dd is not None and dd <= SHIFT_NEAR_BG: cand.append((dd, r['pad']))
        if cand: die('shift: a quiet post near %s exists now (%s): decide whether the woken sleeper relieves it (Main)' % (rr['pad'], min(cand)))
        shp = sht = c(rr['pad'])
        print('gen_npc_v8: shift relief %s (from %s), sleepers %s, takeover = %s (no quiet post within %d BG of %s)' % (rr['pad'], V.STUFEN[rr['diff']], shs, rr['pad'], SHIFT_NEAR_BG, rr['room']))
    x += ['/* v8.6 shift change (plan 7.5): relief row pad, takeover pad, the sleeper rows it may wake */',
          '#define B3V8_SHIFT_RELIEF %s' % shp, '#define B3V8_SHIFT_POST %s' % sht, '#define B3V8_NSHIFTSLEEPERS %d' % len(shs),
          'static const char *const kB3V8ShiftSleepers[B3V8_NSHIFTSLEEPERS + 1] = { %s };' % ', '.join(['"%s"' % n for n in shs] + ['0'])]
    open(os.path.join(outdir, 'port_bunker3_npc_v8_tbl.h'), 'w').write('\n'.join(x) + '\n')
SRC = os.path.join(ROOT, 'port/src')
if '--check' in sys.argv:
    d = tempfile.mkdtemp(); gen(d)
    for f in ('port_bunker3_npc_tbl.h', 'port_bunker3_npc_v8_tbl.h'):
        if not filecmp.cmp(os.path.join(d, f), os.path.join(SRC, f), shallow=False): die('%s differs from the plan v8 rows (rerun gen_npc_v8.py)' % f)
    print('gen_npc_v8: committed tables = plan v8 rows + live designer data (%d rows)' % len(rows))
else:
    gen(SRC); print('gen_npc_v8: %d rows -> port/src/port_bunker3_npc_tbl.h + port_bunker3_npc_v8_tbl.h' % len(rows))
print('gen_npc_v8: pairs %s' % sorted({tuple(sorted((rows[a]['pad'], rows[b]['pad']))) + (pfrom[a],) for a, b in pair.items() if b >= 0}))
print('gen_npc_v8: radio check asks %d posts' % len(ask))
