#!/usr/bin/env python3
"""NPC bot v8.4 (Animation Bot anim-v25fix bacf6ff 69/70, 9793cb7 71-75, 68ffd40): live checks of the new reactions.
Ids, names, frames, loop flags, break windows, cue frames and the torch ray come from the Animation Bot's repo (git show,
read only, SKIP if it is missing); positions / tiles from the designer header; nothing guessed.
 A ids 69-75: enum names / order of port_animext.h @68ffd40, frame counts of the port_anim_guard_*.c, the NPC's literal
   B3GD_ANIM_* defines and b3v8AnimFrames() table
 B loops: portAnimExtIsLoop (s_anim_loop @68ffd40, 20 ids) == b3v8AnimLoop for 69-75; every animext id the v8.4 sim
   (-DB3GD_ANIM_COUNT=76) started was looped exactly when the table says so (LOOPUSE); no own loop table in the NPC code
 C break windows and cue frames (b3v8BreakOk / g_b3v8Cues) == README anim_b3react / anim_b3aim (Animation Bot)
 D FLASHLIGHT_UP lamp spots: ceiling grates only, floor tile of the room below, no crawl tile, wall clearance >= 1.5 guard
   widths, straight line over floor from the search waypoint; the LIVE f0 torch ray (port_anim_guard_flashlight_up_ray)
   from the spot, facing the grate, hits the grate opening (within half its size)
 E hook seams: header / stubs (own switch B3V8_MAIN_HOOKS_V84), HEAD_TURN: sign / flip passed to Main, no own yaw turn on
   the 75 path (Main pulls +-90); limp getter for Main's move hook
 F engine facts (honest): the hit part (bondaicommands.h HIT_*, own left / right) only exists inside handles_shot_actors
   (not stored in ChrRecord) -> Main must call b3gdOnChrHit there; ChrRecord has no ammo / magazine (firecount only) ->
   RELOAD uses the replacement rule; near miss / shaft noise: Main's hooks are stubs today
 G kept: smoker never coldBreak (also: b3_meta warm_zones -> no cold idle / anchor inside, f4f42dc), lighter pair 67/68 row, A1 pad moves,
   locker gate default 0"""
import sys, os, re, math, json, io, contextlib, subprocess
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
with contextlib.redirect_stdout(io.StringIO()):
    import b3live as L, verteilung_v8 as V, b3floor as F
ROOT = str(L.ROOT)
rd = lambda p: open(os.path.join(ROOT, p)).read()
ANIM_REPO = os.environ.get('B3_ANIM_REPO', '/workspace/anim_v25fix_wt'); REV = os.environ.get('B3_ANIM_REV', '68ffd40')
SIMLOG = os.environ.get('B3_SIM84_LOG', '/tmp/bunker3_npc_v8_test/test_sim84_O0.log')
err, warn, ok = [], [], []
E, W, O = err.append, warn.append, ok.append
def ashow(p):
    try: return subprocess.run(['git', '-C', ANIM_REPO, 'show', '%s:%s' % (REV, p)], capture_output=True, text=True, check=True).stdout
    except Exception: return None
INC, GD, NV = rd('port/src/port_bunker3_guards_v8.inc'), rd('port/src/port_bunker3_guards.c'), rd('port/src/port_bunker3_npc_v8.c')
HH, HC, NH = rd('port/src/port_bunker3_hooks_v8.h'), rd('port/src/port_bunker3_hooks_v8.c'), rd('port/src/port_bunker3_npc_v8.h')
T8 = rd('port/src/port_bunker3_npc_v8_tbl.h')
WANT = {69: 'AIM_UP', 70: 'FLASHLIGHT_UP', 71: 'LIMP', 72: 'SHOULDER_HOLD', 73: 'RELOAD', 74: 'DUCK', 75: 'HEAD_TURN'}
# ------------------------------------------------ A ids / frames
AH = ashow('port/src/port_animext.h')
frames = {}
if AH is None: W('A: anim repo %s @%s not readable -> SKIP' % (ANIM_REPO, REV))
else:
    en = re.search(r'enum\s*\{(.*?)PORT_ANIMEXT_ANIM_COUNT', AH, re.S).group(1)
    names = re.findall(r'PORT_ANIMEXT_(\w+)\s*(?:=\s*0)?\s*,', en)
    bad = []
    for i, n in WANT.items():
        if i >= len(names) or names[i] != 'GUARD_' + n: bad.append('%d %s (enum: %s)' % (i, n, names[i] if i < len(names) else '-'))
        src = ashow('port/src/port_anim_guard_%s.c' % n.lower())
        m = src and re.search(r'port_anim_guard_%s_frames_count = (\d+);' % n.lower(), src)
        frames[i] = int(m.group(1)) if m else None
    (E if bad else O)('A: enum @%s ids 69-75 = %s%s (ANIM_COUNT %d)' % (REV, ', '.join('%d %s' % kv for kv in WANT.items()), ' WRONG ' + str(bad) if bad else '', len(names)))
    nf = {int(a): int(b) for a, b in re.findall(r'\{ (\d+), (\d+), [01], \d, ', NV)}
    df = {int(v): k for k, v in re.findall(r'#define B3GD_ANIM_(\w+) (\d+)', INC)}
    bad = [i for i in WANT if frames.get(i) is None or nf.get(i) != frames[i] or df.get(i) != WANT[i]]
    (E if bad else O)('A: frames %s; NPC b3v8AnimFrames + B3GD_ANIM_* defines match%s' % (', '.join('%d:%s' % (i, frames.get(i)) for i in WANT), ' NOT for %s' % bad if bad else ''))
# ------------------------------------------------ B loops
AC = ashow('port/src/port_animext.c')
if AC is None: W('B: anim repo port_animext.c not readable -> SKIP')
else:
    tab = re.search(r's_anim_loop\[PORT_ANIMEXT_ANIM_COUNT\] = \{(.*?)\};', AC, re.S).group(1)
    loops = sorted(int(x) for x in re.findall(r'= 1,\s*/\* (\d+) \*/', tab))
    nl = {int(a): int(b) for a, b in re.findall(r'\{ (\d+), \d+, ([01]), \d, ', NV)}
    bad = [i for i in WANT if nl.get(i) != (1 if i in loops else 0)]
    (E if bad else O)('B: portAnimExtIsLoop @%s: %d loops %s; b3v8AnimLoop 69-75 %s' % (REV, len(loops), loops, 'matches' if not bad else 'WRONG for %s' % bad))
    if os.path.exists(SIMLOG):
        use = [(int(a), int(b), int(c)) for a, b, c in re.findall(r'^LOOPUSE (\d+) starts (\d+) looped (\d+)', open(SIMLOG).read(), re.M)]
        bad = [u for u in use if (u[0] in loops) != (u[2] == u[1]) or (u[0] not in loops and u[2])]
        (E if bad else O)('B: v8.4 sim started %d animext ids (%s), loop use == table%s' % (len(use), ' '.join(str(u[0]) for u in use), ' NOT: %s' % bad if bad else ''))
        miss = [i for i in (69, 70, 72, 73, 74, 75) if i not in [u[0] for u in use]]
        (E if miss else O)('B: the v8.4 sim plays every NPC-started reaction (69 70 72 73 74 75; 71 is Main\'s move hook)%s' % (' - missing %s' % miss if miss else ''))
    else: W('B: v8.4 sim log %s missing -> loop use SKIP' % SIMLOG)
    code = re.sub(r'/\*.*?\*/', '', INC + GD, flags=re.S)
    hand = [l for l in (INC + GD).splitlines() if 'modelSetAnimLooping(' in l and 'stock talk' not in l and not l.lstrip().startswith(('*', '/*'))]
    xa = re.search(r'static void v8ActAnimF\([^;]*?\) \{.*?\n\}', INC, re.S)
    (E if re.search(r'kLoop|s_anim_loop', code) or hand or not xa or 'portAnimExtStartLoop' not in xa.group(0) else O)(
        'B: no own loop table / no loop by hand in the NPC code: the flipped start goes through Main\'s portAnimExtStartLoop, the reactions only read portAnimExtIsLoop (wrap count / one pass)')
# ------------------------------------------------ C windows / cues
RR, RA = ashow('port/tools/anim_b3react/README.md'), ashow('port/tools/anim_b3aim/README.md')
if not RR or not RA: W('C: Animation Bot READMEs not readable -> SKIP')
else:
    bw = {}
    for n, line in re.findall(r'^- (\w+): (.*?)(?=^- |\n## |\Z)', RR.split('## Break frames')[1], re.S | re.M): bw[n] = [tuple(map(int, p)) for p in re.findall(r'f(\d+)-(\d+)', line)]
    nb = {int(m.group(1)): [tuple(map(int, p)) for p in re.findall(r'\{(\d+), (\d+)\}', m.group(3))] if int(m.group(2)) else []
          for m in re.finditer(r'\{ (\d+), \d+, [01], (\d), \{(.*?)\} \},', NV)}
    want = {72: bw.get('SHOULDER_HOLD'), 73: bw.get('RELOAD'), 74: bw.get('DUCK'), 75: bw.get('HEAD_TURN')}
    bad = [i for i, w in want.items() if nb.get(i) != w]
    anyf = 'Any frame' in RA.split('## Break frames')[1] and 'any frame' in RR.split('## Break frames')[1].split('- SHOULDER')[0]
    (E if bad or not anyf or nb.get(69) or nb.get(70) or nb.get(71) else O)('C: break windows 72 %s, 73 %s, 74 %s, 75 %s = README; 69 / 70 / 71 any frame%s' % (nb.get(72), nb.get(73), nb.get(74), nb.get(75), ' WRONG %s' % bad if bad else ''))
    rc = [int(x) for x in re.findall(r'\(sound\s+cue f(\d+)\)|seats it \(f(\d+)\)|slaps it \(f(\d+)\)', RR) for x in x if x]
    sc = [int(x) for x in re.findall(r'f(\d+)', re.search(r'fired at ((?:f\d+,? ?)+)', RR).group(1))]
    nc = [(int(a), int(b), c) for a, b, c in re.findall(r'\{ (7[23]), (\d+), B3V8_CUE_(\w+) \}', NV)]
    got73 = [b for a, b, c in nc if a == 73]; got72 = [b for a, b, c in nc if a == 72]
    (E if got73 != rc or got72 != sc else O)('C: cues RELOAD %s (README %s: mag out / in / slap), SHOULDER_HOLD one-handed shots %s (README %s)' % (got73, rc, got72, sc))
# ------------------------------------------------ D lamp spots
SRC = ashow('port/src/port_anim_guard_flashlight_up.c')
ray = None
if SRC:
    m = re.search(r'port_anim_guard_flashlight_up_ray\[163\]\[6\] = \{\s*\{(-?\d+), (-?\d+), (-?\d+), (-?\d+), (-?\d+), (-?\d+)\}', SRC)
    if m: ray = [int(v) for v in m.groups()]
if not ray: W('D: live ray table not readable -> verteilung LAMP_UP only')
META = json.load(open(os.path.join(ROOT, 'port/tools/bunker3/docs/b3_meta.json')))
gl = re.findall(r'\{ "(\w+)", "(\w+)", (?:"(\w+)"|0), \{([-\d.]+)f, ([-\d.]+)f, ([-\d.]+)f\}, \d, \{([-\d.]+)f, ([-\d.]+)f, ([-\d.]+)f\}, ([-\d.]+)f, ([01]) \}', T8)
if len(gl) != len(META['grates']): E('D: grate table rows %d != b3_meta %d' % (len(gl), len(META['grates'])))
k = V.LAMP_UP['bg_per_m'] / 100.0
lens = [v / 10.0 * k for v in ray[:3]] if ray else [v * k for v in V.LAMP_UP['lens_cm']]
dr = [v / 16384.0 for v in ray[3:]] if ray else list(V.LAMP_UP['dir'])
if ray and max(abs(a / 10.0 - b) for a, b in zip(ray[:3], V.LAMP_UP['lens_cm'])) > 0.05: E('D: verteilung LAMP_UP lens %s != live ray f0 %s' % (V.LAMP_UP['lens_cm'], ray[:3]))
nlamp, worst = 0, 0.0
for (name, room, sw, cx, cy, cz, lx, ly, lz, lyaw, okf), m in zip(gl, META['grates']):
    cx, cy, cz, lx, ly, lz, lyaw, okf = float(cx), float(cy), float(cz), float(lx), float(ly), float(lz), float(lyaw), int(okf)
    if m['kind'] != 'ceil':
        if okf: E('D: %s is a %s grate but has a lamp spot' % (name, m['kind']))
        continue
    if not okf: W('D: ceiling grate %s without a lamp spot (stock lamp)' % name); continue
    nlamp += 1; rid = m['room_below_id']
    f = F.floor(lx, ly + 1.0, lz, rid)
    if not f or f['crawl'] or f['wall'] < 1.5 * F.CLR: E('D: %s lamp spot (%.1f, %.1f): floor %s' % (name, lx, lz, f)); continue
    w = L.info(sw)
    via = F.lamp_course(sw, lx, lz, ly + 1.0, rid)   # v8.5: straight from sw, or waynet sw -> via + straight
    if via is None: E('D: %s: no course from %s to the lamp spot (straight or waynet + straight)' % (name, sw))
    elif via: O('D: %s lamp spot (%.1f, %.1f) over the waynet %s -> %s + straight (%.0f BG)' % (name, lx, lz, sw, via, math.dist(L.info(via)['p'][::2], (lx, lz))))
    # the f0 ray in the world: root at the spot with the generated facing, +X his right = (cos, -sin)
    yaw = lyaw; fw = (math.sin(yaw), math.cos(yaw)); rt = (math.cos(yaw), -math.sin(yaw))
    o = (lx + lens[0] * rt[0] + lens[2] * fw[0], ly + lens[1], lz + lens[0] * rt[1] + lens[2] * fw[1])
    dv = (dr[0] * rt[0] + dr[2] * fw[0], dr[1], dr[0] * rt[1] + dr[2] * fw[1])
    t = (cy - o[1]) / dv[1]; hx, hz = o[0] + dv[0] * t, o[2] + dv[2] * t
    miss = math.hypot(hx - cx, hz - cz); half = min(m['size']) / 2.0; worst = max(worst, miss / half)
    if miss > 0.25 * half: E('D: %s: the f0 torch ray hits the ceiling %.1f BG off the grate centre (quarter size %.1f)' % (name, miss, 0.25 * half))
(E if nlamp == 0 else O)('D: %d ceiling grates with a lamp spot (floor, clearance, course from the search point); generated facing: the live f0 torch ray goes through every opening (worst %.0f%% of the half size)%s' % (
    nlamp, worst * 100, '' if ray else ' [verteilung constants]'))
# ------------------------------------------------ E seams
for fn in ('b3gdOnChrHit', 'b3gdOnNoise', 'b3gdMoveAnim', 'b3hHeadTurn', 'b3hAnimCue', 'b3hShaftNoise'):
    if not re.search(r'\b%s\(' % fn, HH): E('E: %s not declared in port_bunker3_hooks_v8.h' % fn)
v84 = HC.split('#ifndef B3V8_MAIN_HOOKS_V84')
(E if len(v84) != 2 or not all(f in v84[1] for f in ('b3hHeadTurn', 'b3hAnimCue', 'b3hShaftNoise')) else O)('E: v8.4 stubs under their own switch B3V8_MAIN_HOOKS_V84 (Main\'s B3V8_MAIN_HOOKS build still links)')
st = re.search(r'static s32 v8SideTurn\([^;]*?\) \{.*?\n\}', INC, re.S).group(0)
(E if not ('b3hHeadTurn(c->chrnum, side)' in st and 'side < 0' in st and 'face(' not in st and 'v8FaceTo' not in st) else O)('E: HEAD_TURN passes the side to Main (b3hHeadTurn +1 right / -1 left = flipped) and does not face him itself')
xe = re.search(r'static void v8XEnd\([^;]*?\) \{.*?\n\}', INC, re.S).group(0)
tc = re.search(r'case V8_TURN:.*?return;', INC, re.S).group(0)
(E if 'XT_TURNHOLD: v8Begin(d, V8_TURN)' not in xe or 'Face' in tc or 'face(' in tc else O)('E: after 75 the NPC only waits (V8_TURN), no own +-90: no double turn')
(E if 'b3gdMoveAnim' not in INC or '*flip = d->v.hurtLeg == 2' not in INC else O)('E: limp getter b3gdMoveAnim: 71, flip for the left leg (Main\'s move hook has to use it)')
# ------------------------------------------------ F engine facts
BA, BT, CA = rd('src/bondaicommands.h'), rd('src/bondtypes.h'), rd('src/game/chraction.c')
hit = re.search(r'typedef enum HITTARGET\s*\{(.*?)\}', BA, re.S).group(1)
hn = re.findall(r'^\s*(HIT_\w+)', hit, re.M)
order = {n: i for i, n in enumerate(hn)}
legs = [order.get(n) for n in ('HIT_LEFT_FOOT', 'HIT_LEFT_LEG', 'HIT_LEFT_THIGH', 'HIT_RIGHT_FOOT', 'HIT_RIGHT_LEG', 'HIT_RIGHT_THIGH', 'HIT_LEFT_HAND', 'HIT_LEFT_ARM', 'HIT_LEFT_SHOULDER')]
(E if legs != [1, 2, 3, 4, 5, 6, 9, 10, 11] else O)('F: HIT_* order (bondaicommands.h) L foot/leg/thigh 1-3, R 4-6, L hand/arm/shoulder 9-11 = b3v8HitLeg / b3v8HitLeftArm')
chr_ = re.search(r'typedef struct ChrRecord\s*\{(.*?)\}\s*ChrRecord;', BT, re.S)
cf = chr_.group(1) if chr_ else ''
stored = bool(re.search(r'\bhitpart\b|\blasthit', cf))
hs = re.search(r'bool handles_shot_actors\(.*?\n\}', CA, re.S).group(0)
called = 'b3gdOnChrHit' in hs
O('F: hit part: %s in ChrRecord; known in handles_shot_actors (act_preargh.unk03c only on the PREARGH path) -> Main calls b3gdOnChrHit there: %s' % (
    'stored' if stored else 'NOT stored', 'yes' if called else 'NOT YET (71 / 72 stay off until then)'))
if not called: W('F: Main: one line b3gdOnChrHit(self, hitpart) in chraction.c handles_shot_actors after numarghs++ (hit side for 71 / 72)')
ammo = re.findall(r'\b(\w*(?:ammo|clip|magazine)\w*)\b', cf, re.I)
O('F: ChrRecord ammo / magazine fields: %s; firecount[2] %s -> RELOAD replacement rule %d firing ticks' % (ammo or 'none', 'present' if 'firecount' in cf else 'MISSING', int(re.search(r'#define B3V8_MAG_TICKS (\d+)', NH).group(1))))
if 'firecount' not in cf: E('F: firecount missing in ChrRecord')
hk = rd('port/src/port_b3v28_hooks.c') if os.path.exists(os.path.join(ROOT, 'port/src/port_b3v28_hooks.c')) else ''
if re.search(r's32 b3hNearMiss\(s32 chrnum\) \{ \(void\)chrnum; return 0; \}', hk): W('F: Main\'s b3hNearMiss is still a stub (DUCK 74 stays off in the game)')
# ------------------------------------------------ G kept
rows = re.findall(r'\{ "(\w+)", B3V8_IDLE_(\w+), .*?, (\d) \},', T8)
smk = [r for r in rows if r[1] == 'SMOKE']
(E if any(r[2] != '0' for r in smk) or not smk else O)('G: smoker rows %s without coldBreak' % [r[0] for r in smk])
(E if not re.search(r'kB3V8Lighter\[B3V8_NLIGHTER \+ 1\] = \{\n  \{ "W1_talk1", "W1_talk2", "W1_lightgive_taker"', T8) else O)('G: lighter pair W1_talk1 -> W1_talk2 on W1_lightgive_taker kept')
(E if V.PAD_MOVES != {'A1_mg2': (570.0, 640.0), 'A1_guard1': (281.0, 555.0)} else O)('G: A1 pad moves kept %s' % V.PAD_MOVES)
(E if not re.search(r'#ifndef B3GD_LOCKER_DOOR\n#define B3GD_LOCKER_DOOR 0', GD) else O)('G: locker gate default 0 (stays 0 in the game until the Animation Bot refits 61 / 62; Main\'s third sim build runs it with 1)')
for x in ok: print('ok   ' + x)
for x in warn: print('WARN ' + x)
for x in err: print('FAIL ' + x)
print('check_v84: %d ok, %d warnings, %d errors' % (len(ok), len(warn), len(err)))
sys.exit(1 if err else 0)
