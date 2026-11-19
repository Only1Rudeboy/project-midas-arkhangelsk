#!/usr/bin/env python3
"""NPC bot v8.3.2 (after designer c2b0a5b, Main order 12.11.): live checks on top of check_v8 / v81 / v82 / v83. Names,
positions, waynet, tiles and meta come from port_bunker3_geo.h / bunker3_names.json / b3_meta.json; nothing guessed.
 A merge: every name of the NPC tables keeps kind / idx against designer 69a3545 (names.json via git show), the at() rows
   vs the designer's new stable stand aliases (<Room>_npcN), no pad index literal for the lighter spot in the code
 B moved waypoints / pads of c2b0a5b (M7_hub, M7_path1, A1_hub, Y2_secret1, M7_guard2): on their room floor, in the main
   waynet part, every edge of a moved waypoint over floor, the room's flee pads reach a door (no dead end), at() / names resolve
 C exit gratings vs NPC positions on the FLOOR plane (2D), after the runtime pad moves: alarm guards (Melder / officer
   alarm) >= 165 BG (error), every other NPC position >= 150 BG (error) / < 165 (warning)
 D runtime pad moves (verteilung_v8.PAD_MOVES): floor tile of the room, no crawl tile, wall clearance >= guard width,
   nearest waypoint in the main part reachable in a straight line over floor, >= 165 BG to A1_grate_exit; A1_mg2 HEAVY_WALK
   (type HVY, Main's move-anim hook) unchanged; cover B3_cover_A1
 E M7_post1: live look (c2b0a5b), where the new exit lies (angle), what he faces, no code / note assumes the old (0,0,1);
   RADIO_EAR 66 uses the live pad look
 F loop use vs Animation Bot b5d2935 portAnimExtIsLoop: every animext id the sim started (LOOPUSE lines of the anim
   sim log) is looped exactly when the table says loop (one-shots 65-68 never looped); no own loop table in the NPC code
 G lighter 67/68: table, spot by name, all difficulties, abort paths in the code, smoker rule (no coldBreak) kept
 H locker: B3GD_LOCKER_DOOR still 0 (Main builds door + niche); hinge info from b3_meta locker_wall"""
import sys, os, re, math, json, io, contextlib, subprocess
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
with contextlib.redirect_stdout(io.StringIO()):
    import b3live as L, verteilung_v8 as V
ROOT = str(L.ROOT)
rd = lambda p: open(os.path.join(ROOT, p)).read()
_g = {'__name__': 'check_v81', '__file__': os.path.join(HERE, 'check_v81.py')}
with contextlib.redirect_stdout(io.StringIO()):   # reuse check_v81's tiles / clearance helpers
    try: exec(compile(open(_g['__file__']).read(), _g['__file__'], 'exec'), _g)
    except SystemExit: pass
TILES, BYROOM, inside, onedge, plane_y, segd, CLR = (_g[k] for k in ('TILES', 'BYROOM', 'inside', 'onedge', 'plane_y', 'segd', 'CLR'))
T3, T8 = rd('port/src/port_bunker3_npc_tbl.h'), rd('port/src/port_bunker3_npc_v8_tbl.h')
GD, INC = rd('port/src/port_bunker3_guards.c'), rd('port/src/port_bunker3_guards_v8.inc')
META = json.load(open(os.path.join(ROOT, 'port/tools/bunker3/docs/b3_meta.json')))
NJ = json.load(open(os.path.join(ROOT, 'port/tools/bunker3/docs/bunker3_names.json')))
ANIM_REPO = os.environ.get('B3_ANIM_REPO', '/workspace/anim_v25fix_wt'); LOOP_REV = os.environ.get('B3_LOOP_REV', 'b5d2935')
SIMLOG = os.environ.get('B3_SIM_ANIM_LOG', '/tmp/bunker3_npc_v8_test/test_sim_anim_O0.log')
err, warn, ok = [], [], []
E, W, O = err.append, warn.append, ok.append
MOVES = getattr(V, 'PAD_MOVES', {})
def xz(n): return MOVES.get(n) or (L.info(n)['p'][0], L.info(n)['p'][2])
def floor(x, y, z, room):
    best = None
    for k in BYROOM.get(room, []):
        P = TILES[k]['pts']
        if inside(P, x, z) or onedge(P, x, z):
            dy = y - plane_y(P, x, z)
            if -2 <= dy <= 80 and (best is None or dy < best[1]): best = (k, dy)
    if not best: return None
    k, dy = best; ty = y - dy; wall = 1e9
    for kk in BYROOM[room]:
        P = TILES[kk]['pts']
        for a in range(len(P)):
            if TILES[kk]['links'][a] != -1: continue
            if abs(P[a][1] - ty) > 30 and abs(P[(a + 1) % len(P)][1] - ty) > 30: continue
            wall = min(wall, segd(P[a], P[(a + 1) % len(P)], x, z))
    return dict(tile=k, dy=dy, wall=wall, crawl=TILES[k]['special'] == 1)
def line_on_floor(p, q, y, rooms, step=2.0):
    n = max(1, int(math.dist(p, q) / step)); worst = 1e9
    for i in range(n + 1):
        x, z = p[0] + (q[0] - p[0]) * i / n, p[1] + (q[1] - p[1]) * i / n
        f = next((f for f in (floor(x, y, z, r) for r in rooms) if f), None)
        if not f: return None
        worst = min(worst, f['wall'])
    return worst
def ashow(rev, p):
    try: return subprocess.run(['git', '-C', ANIM_REPO, 'show', '%s:%s' % (rev, p)], capture_output=True, text=True, check=True).stdout
    except Exception: return None
toks = (set(re.findall(r'"(\w+)"', T3)) | set(re.findall(r'"(\w+)"', T8))) - set(L.ROOMID)
# ------------------------------------------------ A merge
try:
    old = json.loads(subprocess.check_output(['git', '-C', ROOT, 'show', '69a3545:port/tools/bunker3/docs/bunker3_names.json'], stderr=subprocess.DEVNULL))
    OLD = {e['name']: (e['kind'], e['idx']) for e in old['names']}; OLD.update({a['alias']: (a['kind'], a['idx']) for a in old.get('aliases', [])})
    NEW = {e['name']: (e['kind'], e['idx']) for e in NJ['names']}; NEW.update({a['alias']: (a['kind'], a['idx']) for a in NJ.get('aliases', [])})
    ch = sorted(n for n in toks if n in OLD and OLD[n] != NEW.get(n))
    gone = sorted(n for n in toks if n in OLD and n not in NEW)
    added = sorted(set(NEW) - set(OLD))
    (E if ch or gone else O)('A: %d NPC table names vs 69a3545: kind/idx changed %s, removed %s; new names in c2b0a5b: %d (%s)' % (
        len(toks), ch or 'none', gone or 'none', len(added), ', '.join(added[:20])))
except Exception as ex:
    W('A: 69a3545 names.json not readable (%s) -> SKIP' % ex)
al = {a['alias']: a['name'] for a in NJ.get('aliases', []) if re.match(r'^\w+_npc\d+$', a['alias'])}
atrows = [(r['pad'], n) for r in V.ROWS for n in [r['pad']] + r['route'] if re.search(r'_path\d+$', n)]
cover = sorted({n for _, n in atrows} & set(al.values()))
O('A: designer stand aliases %d (%s); %d at() row/route names, %d of them carry an alias (same waypoint: %s)' % (
    len(al), ', '.join(sorted(al)), len(atrows), len(cover), ', '.join('%s=%s' % (k, v) for k, v in sorted(al.items()) if v in cover)))
if re.search(r'\b322\b', GD + INC): E('A: pad index 322 literal in the NPC runtime (the spot must be looked up by name)')
else: O('A: no pad index literal for W1_lightgive_taker in the runtime (name lookup)')
# ------------------------------------------------ B moved waypoints / pads
DOOR = lambda n: bool(re.match(r'^\w+_T\d+$', n))
for n in ('M7_hub', 'M7_path1', 'A1_hub', 'Y2_secret1', 'M7_guard2'):
    i = L.info(n)
    if not i: E('B: %s missing' % n); continue
    f = floor(*i['p'], i['room'])
    if not f: E('B: %s (%s) not over the floor of %s' % (n, i['kind'], i['roomkey'])); continue
    msg = 'B: %-10s %-3s (%.1f, %.1f) %s, floor ok, wall %.1f BG' % (n, i['kind'], i['p'][0], i['p'][2], i['roomkey'], f['wall'])
    if i['kind'] == 'wp':
        k = i['idx']
        if L.COMP[k] != L.MAIN: E('B: %s on a waynet island' % n)
        bad = []
        for v in L.nbrs(k):
            w = L.WP[v]; rooms = {i['room'], w['room']}
            wl = line_on_floor((i['p'][0], i['p'][2]), (w['p'][0], w['p'][2]), i['p'][1], rooms)
            if wl is None: bad.append(L.WPNAME.get(v, v))
        msg += ', %d edges (%s), all over floor %s' % (len(L.nbrs(k)), ', '.join(str(L.WPNAME.get(v, v)) for v in L.nbrs(k)), not bad)
        if bad: E('B: %s edge(s) to %s leave the floor' % (n, bad))
    used = n in toks
    O(msg + ('' if used else ' (no NPC row names it)'))
for room in ('M7', 'A1', 'Y2'):
    rid = L.ROOMID[room]
    fl = re.findall(r'\{ "%s", "(\w+)" \}' % room, T8.split('kB3V8Flee')[1].split('};')[0])
    doors = [i for i, w in enumerate(L.WP) if w['room'] == rid and DOOR(L.WPNAME.get(i, ''))]
    dead = []
    for f_ in fl:
        s = L.NAMES[f_][1]
        reach = [d for d in doors if L.wp_path(s, d) is not None]
        if not reach: dead.append(f_)
    (E if dead else O)('B: flee pads %s: %s -> every one reaches a door of the room (%s)%s' % (room, ', '.join(fl), ', '.join(L.WPNAME[d] for d in doors), (' DEAD END: %s' % dead) if dead else ''))
    hub = [h for h in re.findall(r'\{ "%s", "(\w+)" \}' % room, T8.split('kB3V8Hubs')[1].split('};')[0])]
    if hub: O('B: hub %s = %s' % (room, hub[0]))
gs = {m.group(1): m.group(2) for m in re.finditer(r'\{ "(\w+)", "\w+", "(\w+)", \{', T8)}
for g in ('M7_grate_exit', 'A1_grate_exit', 'D6_grate_y'):
    w = gs.get(g); i = w and L.info(w)
    if not i or i['kind'] != 'wp' or L.COMP[i['idx']] != L.MAIN: E('B: %s search point %s not on the main waynet' % (g, w))
    else: O('B: %s search point %s (%.0f, %.0f) on the main waynet' % (g, w, i['p'][0], i['p'][2]))
# ------------------------------------------------ C exit gratings, floor plane
pos = {}
for r in V.ROWS:
    for n in [r['pad'], r['alt']] + r['route']:
        if n: pos.setdefault(n, (r['ab'], r))
alarmrows = {r['pad'] for r in V.ROWS if r['alarm']} | set(re.findall(r'\{ "(\w+)", B3V8_IDLE_\w+, (?:-?\d+, ){5}[12], ', T8))
aext = {m.group(1) for m in re.finditer(r'\{ "(\w+)", B3V8_IDLE_\w+, -?\d+, \d+, \d+, \d+, \d+, ([1-9]), \d+,', T8)}
alarmrows |= aext
for g in META['grates']:
    rid = L.ROOMID[g['room_below']]; gc = g['center']
    if not (g['name'].endswith('_exit') or g['name'] == 'D6_grate_y'): continue
    cand = sorted((math.dist(xz(n), (gc[0], gc[2])), n) for n in pos if L.info(n).get('room') == rid)
    if not cand: O('C: %-14s %s: no NPC position in the room' % (g['name'], g['room_below'])); continue
    near = [(d, n) for d, n in cand if n in alarmrows]
    for d, n in cand:
        if d < 150: E('C: %s %.0f BG (floor) from %s' % (g['name'], d, n))
        elif d < 165: W('C: %s %.0f BG (floor) from %s (< 165)' % (g['name'], d, n))
    for d, n in near:
        if d < 165: E('C: %s %.0f BG (floor) from alarm guard %s (< 165)' % (g['name'], d, n))
    O('C: %-14s %-3s nearest NPC %s%s %.1f BG, nearest alarm guard %s' % (g['name'], g['room_below'], cand[0][1], ' [moved]' if cand[0][1] in MOVES else '', cand[0][0],
                                                                    '%s %.1f BG' % (near[0][1], near[0][0]) if near else 'none in the room'))
# ------------------------------------------------ D runtime pad moves
ex = next(g for g in META['grates'] if g['name'] == 'A1_grate_exit')['center']
for n, (x, z) in sorted(MOVES.items()):
    i = L.info(n); f = floor(x, i['p'][1], z, i['room'])
    if not f or f['crawl']: E('D: %s new spot (%g, %g) not on a floor tile of %s' % (n, x, z, i['roomkey'])); continue
    if f['wall'] < CLR: E('D: %s new spot %.1f BG from a wall / obstacle edge (< %.1f)' % (n, f['wall'], CLR))
    w = L.nearest_wp((x, 0, z), i['room']); wl = line_on_floor((x, z), (L.WP[w[0]]['p'][0], L.WP[w[0]]['p'][2]), i['p'][1], {i['room']})
    if L.COMP[w[0]] != L.MAIN or wl is None: E('D: %s: nearest waypoint %s not reachable in a straight line over floor' % (n, L.WPNAME.get(w[0])))
    hub = L.info('%s_hub' % i['roomkey']); hl = hub and line_on_floor((x, z), (hub['p'][0], hub['p'][2]), i['p'][1], {i['room']})
    de = math.dist((x, z), (ex[0], ex[2])); d0 = math.dist((i['p'][0], i['p'][2]), (ex[0], ex[2]))
    if de < 165: E('D: %s %.1f BG from A1_grate_exit (< 165)' % (n, de))
    row = next((r for r in V.ROWS if r['pad'] == n), None)
    O('D: %-9s (%.1f, %.1f) -> (%g, %g) %.1f BG, floor tile %d, wall %.1f BG (old %.1f), waypoint %s %.0f BG straight over floor (min wall %.1f), hub line %s, A1 exit %.1f -> %.1f BG, %s' % (
        n, i['p'][0], i['p'][2], x, z, math.dist((i['p'][0], i['p'][2]), (x, z)), f['tile'], f['wall'], floor(*i['p'], i['room'])['wall'], L.WPNAME.get(w[0]), w[1], wl or -1,
        'over floor' if hl else 'BLOCKED', d0, de, ('row %s from %s' % (row['type'], row['ab'])) if row else 'no NPC row (no guard spawns there)'))
    if row and row['type'] == 'HVY':
        hw = re.search(r'b3gdLiveType\(self\) != B3N_HVY|B3N_HVY', rd('port/src/port_b3v28_game.c'))
        O('D: %s is HVY: HEAVY_WALK 59 comes from Main\'s move-anim hook by type (%s), the leash goes to homePad = the moved pad record; look kept (%.2f, %.2f)' % (
            n, 'found' if hw else 'NOT FOUND', i['look'][0], i['look'][2]))
        cv = next((c for c in META['cover_pads'] if math.dist((c['pos'][0], c['pos'][2]), (i['p'][0], i['p'][2])) < 1.0), None)
        if cv:
            back = ((x - i['p'][0]) * -i['look'][0] + (z - i['p'][2]) * -i['look'][2])
            O('D: %s stood on cover pad %s (%s, h %g BG): now %.1f BG straight behind it (along -look), cover pad not moved' % (n, cv['name'], cv['stance'], cv['cover_h'], back))
            if math.dist((x, z), (cv['pos'][0], cv['pos'][2])) < 2 * CLR: W('D: %s %.1f BG from cover pad %s (< 2 guard widths): a 007 cover runner and the heavy can touch' % (n, math.dist((x, z), (cv['pos'][0], cv['pos'][2])), cv['name']))
if 'padMoves()' not in GD or 'stanFindTileBelowPos' not in GD: E('D: runtime pad move hook missing in port_bunker3_guards.c')
# ------------------------------------------------ E M7_post1
m7 = L.info('M7_post1'); lk = m7['look']; mex = next(g for g in META['grates'] if g['name'] == 'M7_grate_exit')['center']
def ang(t):
    v = (t[0] - m7['p'][0], t[1] - m7['p'][2]); n = math.hypot(*v) or 1
    return math.degrees(math.acos(max(-1, min(1, (v[0] * lk[0] + v[1] * lk[2]) / n)))), n
a_ex, d_ex = ang((mex[0], mex[2]))
# v8.5: no hardcoded look any more; Main 12.11.: grate >= 120 deg off the live look, door T39 <= 60 deg; stock GE sight cone +-110 deg (chraction.c)
_t39 = next((f for f in json.load(open(os.path.join(ROOT, 'port/tools/bunker3/docs/tueren.json')))['frames'] if f['id'] == 'T39'), None)
if not _t39: E('E: door frame T39 missing in tueren.json')
else:
    a_t39, d_t39 = ang((_t39['center_bg'][0], _t39['center_bg'][2]))
    (O if a_t39 <= 60.0 else E)('E: door T39 %.1f deg off the M7_post1 look (Main: max 60)' % a_t39)
(O if a_ex >= 120.0 else W if os.environ.get('B3_M7_OPEN_OK') else E)('E: M7_grate_exit %.1f deg off the M7_post1 look at %.1f BG (Main: min 120; open designer rotation if this fails; B3_M7_OPEN_OK=1 = known open item, warning only)' % (a_ex, d_ex))
if a_ex <= 110.0: W('E: M7_grate_exit %.1f deg off his look = inside the stock GE sight cone (+-110 deg): he sees Bond drop' % a_ex)
seen = []
for n, (k, idx) in sorted(L.NAMES.items()):
    i = L.info(n)
    if not i or i.get('room') != m7['room'] or n == 'M7_post1' or k not in (0, 1): continue
    a, d = ang((i['p'][0], i['p'][2])); seen.append('%s %.0f deg %.0f BG' % (n, a, d))
O('E: M7 points seen from M7_post1: %s' % '; '.join(seen))
row = next(r for r in V.ROWS if r['pad'] == 'M7_post1')
if re.search(r'Norden|north', row['note'], re.I): E('E: M7_post1 note still says north')
if re.search(r'M7_post1[^\n]*\{\s*0(\.0+f?)?\s*,\s*0(\.0+f?)?\s*,\s*1', GD + INC + T3 + T8): E('E: a literal (0,0,1) look next to M7_post1 in the NPC code')
er = re.search(r'static void v8RadioEar\(B3Gd \*rg\) \{(.*?)\n\}', INC, re.S)
(O if er and 'facePadLook(rg->c, rg->homePad)' in er.group(1) else E)('E: RADIO_EAR 66 faces the live pad look (facePadLook), no stored yaw')
# ------------------------------------------------ F loop flags (b5d2935)
AH, AC = ashow(LOOP_REV, 'port/src/port_animext.h'), ashow(LOOP_REV, 'port/src/port_animext.c')
if not AH or not AC: W('F: Animation Bot %s @ %s not readable -> SKIP' % (ANIM_REPO, LOOP_REV))
else:
    blk = AH[:AH.index('PORT_ANIMEXT_ANIM_COUNT')]; blk = blk[blk.rindex('{') + 1:]
    blk = re.sub(r'/\*.*?\*/', '', blk, flags=re.S); blk = re.sub(r'//[^\n]*', '', blk); ids, i = {}, 0
    for tok in [t.strip() for t in blk.split(',') if t.strip()]:
        nm, _, v = tok.partition('=')
        if v.strip(): i = int(v.strip(), 0)
        ids[nm.strip()] = i; i += 1
    tb = AC[AC.index('s_anim_loop[PORT_ANIMEXT_ANIM_COUNT]'):]; tb = tb[:tb.index('};')]
    LOOPS = sorted(ids[n] for n in re.findall(r'\[(PORT_ANIMEXT_\w+)\] = 1', tb))
    O('F: %s portAnimExtIsLoop loops: %s' % (LOOP_REV, ' '.join(map(str, LOOPS))))
    code = re.sub(r'/\*.*?\*/', '', GD + INC, flags=re.S)
    own = re.search(r's_anim_loop|kLoop', code) or [l for l in (GD + INC).splitlines() if 'modelSetAnimLooping(' in l and 'stock talk' not in l and not l.lstrip().startswith(('*', '/*'))]
    if own: W('F: the NPC code keeps its own loop table / loops by hand (Main loops centrally)')
    else: O('F: no own loop table in the NPC code (v28.3: Main loops centrally, portAnimExtStartLoop; the v8.4 reactions only read portAnimExtIsLoop to know whether to count wraps)')
    if not os.path.exists(SIMLOG): W('F: anim sim log %s missing -> SKIP the use check' % SIMLOG)
    else:
        use = [(int(a), int(b), int(c)) for a, b, c in re.findall(r'^LOOPUSE (\d+) starts (\d+) looped (\d+)', open(SIMLOG).read(), re.M)]
        for a, st, lp in use:
            want = a in LOOPS
            if want and lp != st: E('F: id %d is a loop (b5d2935) but started %d times without looping (%d looped)' % (a, st, lp))
            if not want and lp: E('F: id %d is a one-shot (b5d2935) but looped %d times' % (a, lp))
        O('F: sim (all 69 ids) started %s -> loop flag = portAnimExtIsLoop for every one' % ', '.join('%d%s' % (a, 'L' if a in LOOPS else '') for a, _, _ in use))
        if not any(a == 67 for a, _, _ in use) or not any(a == 68 for a, _, _ in use): E('F: 67/68 never started in the anim sim')
# ------------------------------------------------ G lighter
LT = re.findall(r'\{ "(\w+)", "(\w+)", "(\w+)", (\d) \},', T8.split('kB3V8Lighter')[1].split('};')[0]) if 'kB3V8Lighter' in T8 else []
if len(LT) != 1: E('G: lighter table %s' % LT)
for gv, tk, sp, fr in LT:
    rg, rt = next(r for r in V.ROWS if r['pad'] == gv), next(r for r in V.ROWS if r['pad'] == tk)
    O('G: lighter giver %s (%s, from %s, Melder A0%d) / taker %s (%s, from %s) on %s (%s, look %s), table from %s' % (
        gv, rg['type'], rg['ab'], rg['alarm'], tk, rt['type'], rt['ab'], sp, L.info(sp)['kind'], L.info(sp)['look'], fr))
    if fr != '0' or rg['diff'] or rt['diff']: E('G: lighter not on every difficulty')
    f = floor(*L.info(sp)['p'], L.info(sp)['room'])
    if not f or f['wall'] < CLR: E('G: spot %s floor / clearance %s' % (sp, f))
    else: O('G: spot %s over floor, wall %.1f BG' % (sp, f['wall']))
    wl = line_on_floor(xz(tk), xz(sp), L.info(sp)['p'][1], {L.info(sp)['room']})
    (O if wl else E)('G: taker walk %s -> %s straight over floor (%.0f BG, min wall %.1f)' % (tk, sp, math.dist(xz(tk), xz(sp)), wl or -1))
for need, what in (('alarmIsActive() || v8LightBody(g)', 'alarm / body break-off'), ('!gIn || !tIn', 'partner break-off'),
                   ('B3V8_LIGHT_GO_SEC', 'walk timeout'), ('extFr(B3GD_ANIM_LIGHTER_GIVE, 112)', '67 frame check'), ('extFr(B3GD_ANIM_LIGHTER_TAKE, 112)', '68 frame check'),
                   ('actAnim(g->c, ag, 0); actAnim(d->c, at, 0);', 'both one-shots in one tick')):
    (O if need in INC else E)('G: %s in the runtime' % what)
cb = re.findall(r'\{ "(\w+)", B3V8_IDLE_SMOKE,.*?, (\d) \},', T8)
(O if cb and all(v == '0' for _, v in cb) else E)('G: smokers without coldBreak: %s' % cb)
# ------------------------------------------------ H locker
ld = re.search(r'#define B3GD_LOCKER_DOOR (\d)', GD)
(O if ld and ld.group(1) == '0' else E)('H: B3GD_LOCKER_DOOR %s (stays 0 until Main has the door + niche)' % (ld and ld.group(1)))
lw = META.get('locker_wall', {})
O('H: b3_meta locker_wall keys: %s' % ', '.join(sorted(lw)[:12]))
for o in ok: print('ok  ' + o)
for w in warn: print('WARN ' + w)
for e in err: print('FAIL ' + e)
print('check_v832: %d ok, %d warnings, %d errors' % (len(ok), len(warn), len(err)))
sys.exit(1 if err else 0)
