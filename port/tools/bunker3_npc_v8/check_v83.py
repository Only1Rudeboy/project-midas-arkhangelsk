#!/usr/bin/env python3
"""NPC bot v8.3 (after Main's v28.2 c962a51): live checks for the Animation Bot anims 60-68 (anim-v25fix bc8586f) and
the v8.3 wiring. Nothing hard-coded: ids, names and frame counts come from the Animation Bot's committed
port_animext.h / port_anim_*.c (git show, read only), Main's enum from this tree, anchors / cold rooms from b3_meta.json,
positions from port_bunker3_geo.h (b3live), the offsets from gen_b3idle.py.
 A every B3GD_ANIM_* literal (guards.c) = the Animation Bot's enum id + name; every extFr(id, frames) and the sim's
   kSimFrames = the committed frame count; 54/55/52/53 bound by name and in Main's enum with the same id
 B ext() never gets a bare number; ids >= Main's PORT_ANIMEXT_ANIM_COUNT are only reached through ext() (fail-closed)
 C anchor rows (v8 table) = b3_meta idle_anchors (name, room, idle kind), B1_maptable is the CLIPBOARD row
 D locker: B3V8_LOCKER_BACK_BG = |LK_OFF| of gen_b3idle.py, locker anchor gated off (B3GD_LOCKER_DOOR 0) until Main's door
 E smoke idle rows never have coldBreak (S3_smoker stands at the warm exhaust chimney; COLD_CORNER only at W2_coldcorner)
 F lighter pair 67/68: the fitted taker distance (|LT_REL| / BG) vs every guard pair in one room facing each other
 G radio guard B3V8_RADIO_PAD: an all-difficulty POST row
SKIP (warning, exit 0) for A/D/F if the Animation Bot tree or commit is missing."""
import sys, os, re, math, json, subprocess, io, contextlib
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
with contextlib.redirect_stdout(io.StringIO()):
    import b3live as L, verteilung_v8 as V
ROOT = str(L.ROOT)
rd = lambda p: open(os.path.join(ROOT, p)).read()
ANIM_REPO = os.environ.get('B3_ANIM_REPO', '/workspace/anim_v25fix_wt'); ANIM_REV = os.environ.get('B3_ANIM_REV', 'bc8586f')
err, warn, ok = [], [], []
E, W, O = err.append, warn.append, ok.append
def ashow(p):
    try: return subprocess.run(['git', '-C', ANIM_REPO, 'show', '%s:%s' % (ANIM_REV, p)], capture_output=True, text=True, check=True).stdout
    except Exception: return None
def enum(txt):
    blk = txt[:txt.index('PORT_ANIMEXT_ANIM_COUNT')]; blk = blk[blk.rindex('{') + 1:]
    blk = re.sub(r'/\*.*?\*/', '', blk, flags=re.S); blk = re.sub(r'//[^\n]*', '', blk)
    ids, i = {}, 0
    for tok in [t.strip() for t in blk.split(',') if t.strip()]:
        n, _, v = tok.partition('=')
        if v.strip(): i = int(v.strip(), 0)
        ids[n.strip()] = i; i += 1
    return ids, i
GD, INC, SIM = rd('port/src/port_bunker3_guards.c'), rd('port/src/port_bunker3_guards_v8.inc'), rd('port/tools/bunker3_npc_v8/test_sim.c')
MAIN, MCOUNT = enum(rd('port/src/port_animext.h'))
DEF = {n: (int(v), c) for n, v, c in re.findall(r'#define (B3GD_ANIM_\w+) (\d+)\s*/\* GUARD_(\w+)', GD)}
# ------------------------------------------------ A
AH = ashow('port/src/port_animext.h'); AC = ashow('port/src/port_animext.c')
FR = {}
if AH is None or AC is None: W('A: Animation Bot tree %s @ %s not readable -> SKIP A/D/F' % (ANIM_REPO, ANIM_REV))
else:
    AIDS, ACOUNT = enum(AH)
    for n, sym in re.findall(r'case (PORT_ANIMEXT_\w+):\s*return &(port_anim_\w+);', AC):
        src = ashow('port/src/%s.c' % sym)
        m = src and re.search(r'%s_frames_count = (\d+);' % sym, src)
        if m and n in AIDS: FR[AIDS[n]] = int(m.group(1))
    for d, (i, nm) in sorted(DEF.items(), key=lambda x: x[1][0]):
        full = 'PORT_ANIMEXT_GUARD_' + nm
        if AIDS.get(full) != i: E('A: %s %d says GUARD_%s, the Animation Bot has id %s' % (d, i, nm, AIDS.get(full)))
        else: O('A: %s = %d = %s (%s f)' % (d, i, full, FR.get(i)))
    lit = {d: i for d, (i, _) in DEF.items()}
    for d, f in re.findall(r'extFr\((B3GD_ANIM_\w+), (\d+)\)', INC):
        i = lit.get(d)
        if i is None: E('A: extFr(%s) without a literal define' % d)
        elif FR.get(i) != int(f): E('A: extFr(%s, %s): the committed anim %d has %s frames' % (d, f, i, FR.get(i)))
    for i, f in re.findall(r'\{(\d+), (\d+)\}', SIM[SIM.index('kSimFrames'):SIM.index('kSimFrames') + 400]):
        if int(i) >= 69: continue   # 69-75 (68ffd40) are checked by check_v84
        if FR.get(int(i)) != int(f): E('A: sim kSimFrames %s = %s f, committed %s' % (i, f, FR.get(int(i))))
    for nm in ('BUNK_LIE', 'BUNK_WAKE', 'SMOKE_IDLE', 'GRATE_REACT', 'HEAVY_WALK'):
        full = 'PORT_ANIMEXT_GUARD_' + nm
        if MAIN.get(full) != AIDS.get(full): E('A: %s Main %s vs Animation Bot %s' % (full, MAIN.get(full), AIDS.get(full)))
    for full in ('PORT_ANIMEXT_GUARD_SMOKE_IDLE', 'PORT_ANIMEXT_GUARD_GRATE_REACT', 'PORT_ANIMEXT_GUARD_BUNK_LIE', 'PORT_ANIMEXT_GUARD_BUNK_WAKE'):
        if full not in GD + INC: E('A: %s not bound by name' % full)
    for n, i in MAIN.items():
        if AIDS.get(n) != i: E('A: Main enum %s = %d, Animation Bot %s' % (n, i, AIDS.get(n)))
    miss = sorted(i for n, i in AIDS.items() if n not in MAIN)
    O('A: Main enum %d entries (ANIM_COUNT %d), Animation Bot %d; not yet in Main: %s' % (len(MAIN), MCOUNT, ACOUNT, ' '.join(map(str, miss)) or '-'))
# ------------------------------------------------ B
bare = re.findall(r'\bext(?:Fr)?\((\d+)', GD + INC)
if bare: E('B: ext() with bare ids %s' % bare)
if not re.search(r'static ModelAnimation \*ext\(s32 id\) \{ return id >= 0 && id < B3GD_ANIM_COUNT \? portAnimExtAnim\(id\) : NULL; \}', GD): E('B: ext() bound changed')
if not re.search(r'#define B3GD_ANIM_COUNT PORT_ANIMEXT_ANIM_COUNT', GD): E('B: B3GD_ANIM_COUNT default is not the compiled enum')
over = sorted(i for i, _ in DEF.values() if i >= MCOUNT)
O('B: ids >= Main ANIM_COUNT %d (inert in the game until Main adds them): %s' % (MCOUNT, ' '.join(map(str, over)) or '-'))
# ------------------------------------------------ C
META = json.load(open(os.path.join(ROOT, 'port/tools/bunker3/docs/b3_meta.json')))
AN = {a['name']: a for a in META['idle_anchors']}
KIND = {'LOCKER': 'locker', 'COLD': 'cold_corner', 'WORKBENCH': 'workbench', 'K1FRONT': 'k1_front'}
T8 = rd('port/src/port_bunker3_npc_v8_tbl.h')
for node, a, kd in re.findall(r'\{"(\w+)", "(\w+)", B3V8_IDLE_(\w+)\}', T8):
    m = AN.get(a); inf = L.info(a) if a in L.NAMES else None
    if not m: E('C: anchor %s not in b3_meta idle_anchors' % a); continue
    if KIND.get(kd) != m['idle']: E('C: anchor %s kind %s vs meta %s' % (a, kd, m['idle']))
    if not inf or inf['room'] != m['room_id']: E('C: anchor %s room %s vs meta %s' % (a, inf and inf['room'], m['room_id']))
    if inf and math.dist(inf['p'], m['pos']) > 0.5: E('C: anchor %s pad %s vs meta %s' % (a, inf['p'], m['pos']))
    O('C: %s -> %s (%s, room %s)' % (node, a, kd, m['room']))
mt = [r for r in V.ROWS if r['pad'] == 'B1_maptable']
if not mt or AN.get('B1_maptable', {}).get('idle') != 'maptable' or not re.search(r'\{ "B1_maptable", B3V8_IDLE_CLIPBOARD,', T8): E('C: B1_maptable row / anchor')
# ------------------------------------------------ D
GI = ashow('port/tools/anim_b3idle/gen_b3idle.py')
if GI:
    lk = re.search(r'LK_OFF = \(([-\d.]+), ([-\d.]+)\)', GI); bk = re.search(r'#define B3V8_LOCKER_BACK_BG ([\d.]+)f?', INC)
    if not lk or not bk or abs(math.hypot(float(lk.group(1)), float(lk.group(2))) - float(bk.group(1))) > 1e-3: E('D: LK_OFF %s vs B3V8_LOCKER_BACK_BG %s' % (lk and lk.groups(), bk and bk.group(1)))
    else: O('D: locker root %s BG behind W1_locker (LK_OFF %s)' % (bk.group(1), lk.groups()))
if not re.search(r'#ifndef B3GD_LOCKER_DOOR\s*\n#define B3GD_LOCKER_DOOR 0', GD): E('D: LOCKER not gated off by default')
# ------------------------------------------------ E
# v8.3.1: no smoker (and no other row) may have coldBreak. COLD_CORNER 63 stays only at the W2_coldcorner anchor.
smokes = 0
for pad, idle, cb in re.findall(r'\{ "(\w+)", B3V8_IDLE_(\w+),(?:[^{}]|\{[^}]*\}|\{\{[^}]*\}(?:, \{[^}]*\})*\})*?, (\d) \},', T8):
    if cb == '1': E('E: %s has coldBreak (smokers never get a COLD_CORNER break; only W2_coldcorner uses 63)' % pad)
    if idle == 'SMOKE':
        smokes += 1
        if cb != '1': O('E: %s smoke idle, no coldBreak' % pad)
if not smokes: E('E: no smoke idle row (expected S3_smoker)')
# ------------------------------------------------ F
lt = GI and re.search(r'LT_REL = np.array\(\[([-\d.]+), ([-\d.]+), ([-\d.]+)\]\)', GI)
bg = GI and re.search(r'^BG = ([\d.]+)', ashow('port/tools/anim_b3idle/idlekit.py') or '', re.M)
if GI and not (lt and bg): E('F: LT_REL / BG not found in the Animation Bot tools at %s' % ANIM_REV)
if lt and bg:
    want = math.hypot(float(lt.group(1)), float(lt.group(3))) / float(bg.group(1))
    best = []
    rows = [r for r in V.ROWS if r['beh'] in ('POST', 'SIT') and r['type'] != 'ZIV']
    for i, a in enumerate(rows):
        for b in rows[i + 1:]:
            if a['room'] != b['room']: continue
            pa, pb = L.info(a['pad']), L.info(b['pad']); d = math.dist(pa['p'][::2], pb['p'][::2])
            v = (pb['p'][0] - pa['p'][0], pb['p'][2] - pa['p'][2]); n = math.hypot(*v) or 1
            fa = (pa['look'][0] * v[0] + pa['look'][2] * v[1]) / n; fb = -(pb['look'][0] * v[0] + pb['look'][2] * v[1]) / n
            best.append((abs(d - want), d, a['pad'], b['pad'], fa, fb))
    best.sort(); fit = [x for x in best if x[0] <= 3.0 and x[4] > 0.7 and x[5] > 0.7]
    use = re.search(r'B3GD_ANIM_LIGHTER_(GIVE|TAKE)', INC)
    # v8.3.2: the taker walks to a fitted spot pad (designer c2b0a5b W1_lightgive_taker); the pair = giver pad + spot pad
    LT = re.findall(r'\{ "(\w+)", "(\w+)", "(\w+)", \d \},', T8.split('kB3V8Lighter')[1].split('};')[0]) if 'kB3V8Lighter' in T8 else []
    for gv, tk, sp in LT:
        pg, ps = L.info(gv), L.info(sp); lg = pg['look']; ox, oz = float(lt.group(1)) / float(bg.group(1)), float(lt.group(3)) / float(bg.group(1))
        n = math.hypot(lg[0], lg[2]); fx, fz = lg[0] / n, lg[2] / n   # local +z = look, local +x = (look.z, -look.x) (setupgen c2b0a5b)
        wx, wz = pg['p'][0] + ox * fz + oz * fx, pg['p'][2] - ox * fx + oz * fz
        dpos = math.dist((wx, wz), (ps['p'][0], ps['p'][2])); dlook = ps['look'][0] * -fx + ps['look'][2] * -fz
        (O if dpos <= 0.5 and dlook > 0.999 and ps['room'] == pg['room'] else E)('F: lighter %s -> %s on %s: spot %.2f BG from the fitted root (LT_REL %.2f/%.2f BG), look . -giver look %.3f' % (gv, tk, sp, dpos, ox, oz, dlook))
        fit.append((0, math.dist(pg['p'][::2], ps['p'][::2]), gv, sp, 1, 1))
    if fit and not use: W('F: lighter pair possible: %s' % ', '.join('%s/%s %.1f BG' % (x[2], x[3], x[1]) for x in fit))
    if use and not fit: E('F: 67/68 wired without a fitting pair')
    if best and not LT: O('F: taker at %.2f BG; closest guard pair %s/%s %.1f BG (facing %.2f/%.2f) -> %s' % (want, best[0][2], best[0][3], best[0][1], best[0][4], best[0][5], 'pair' if fit else 'no pair, 67/68 unused'))
# ------------------------------------------------ G
rp = re.search(r'#define B3V8_RADIO_PAD "(\w+)"', T8).group(1); r = next((x for x in V.ROWS if x['pad'] == rp), None)
if not r or r['beh'] != 'POST' or r['diff'] != 0: E('G: radio pad %s row %s' % (rp, r and (r['beh'], r['diff'])))
else: O('G: radio guard %s POST, all difficulties' % rp)
for o in ok: print('ok  ' + o)
for w in warn: print('WARN ' + w)
for e in err: print('FAIL ' + e)
print('check_v83: %d ok, %d warnings, %d errors' % (len(ok), len(warn), len(err)))
sys.exit(1 if err else 0)
