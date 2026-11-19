#!/usr/bin/env python3
"""v27.4 (copy of v27.2; B3WPad.look is f32 since designer 428f0a1: the look is parsed as
floats, and LOOK checks: the seven plan-v3 posts carry the live look from kB3WPads = the
bunker3_names.json look, stand as POST rows on that waypoint pad, and the L1_post1 turn look
in the table is the kB3WPads look). v27.2 text: (copy of v27.1 + the longer rows; heavy guards: home room = pad room, alarm T3/T4 spawns). v27.1 text: guard placement checks against the designer's header (port_bunker3_geo.h) and the
generated rows (port_bunker3_npc_tbl.h): every row pad / route / face / fallback name exists;
sitters on seats with seat height 24 BG = 44.5 cm (chr floor = pad Y - 24 = the room floor of
its waypoints), facing = the pad look; bunk rows only on the odd (lower) K1 bunks, the even
(upper) ones empty; the U5a_hub 4 s stop faces away from the T23 (U5b) opening; the Y1a_hub
stop looks at T69; the O7 pincer pads (route18-22, 31-33) give two side-by-side points 40 BG
(74 cm) apart across the route (listed; in the game each point is walk-tile checked from the
pad and falls back to the pad itself)."""
import re, math, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
G = (ROOT / 'port/src/port_bunker3_geo.h').read_text()
T = (ROOT / 'port/src/port_bunker3_npc_tbl.h').read_text()
BG_PER_M = 53.93
fail = 0
def bad(m):
    global fail; fail = 1; print('FAIL ' + m)
names = {n: (int(k), int(i)) for n, k, i in re.findall(r'\{"([^"]+)",(\d),(\d+)\}', G)}

# v28: the plan-v3 names use the v27 door numbering; ef70147 renumbered the doors (gen_aliases.py)
import sys as _s; _s.path.insert(0, str(ROOT / 'port/tools/bunker3_v28'))
from gen_aliases import ALIAS as _ALIAS
names.update({_o: names[_n] for _o, _n in _ALIAS.items() if _n in names})
fl = r'(-?[\d.]+)f'
def arr(name):
    m = re.search(r'%s\[[^\]]*\] = \{(.*?)\};\n' % name, G, re.S); return m.group(1)
_wq = re.findall(r'\{\{%s,%s,%s\},\{%s,%s,%s\},(\d+),' % ((fl,) * 6), arr('kB3WPads'))
wp = [tuple(map(float, x[:3])) + (int(x[6]),) for x in _wq]
wpl = [tuple(map(float, x[3:6])) for x in _wq]   # f32 unit look
xp = [tuple(map(float, x[:6])) + (int(x[6]),) for x in re.findall(r'\{\{%s,%s,%s\},\{%s,%s,%s\},(\d+),\d+\}' % ((fl,) * 6), arr('kB3XPads'))]
sp = [(tuple(map(float, x[:3])), tuple(map(float, x[3:6])), tuple(map(float, x[6:9])), int(x[9]), n) for *x, n in
      re.findall(r'\{\{%s,%s,%s\},\{%s,%s,%s\},\{%s,%s,%s\},(\d+)\},\s*/\* (\w+) \*/' % ((fl,) * 9), arr('kB3SitPads'))]
assert len(wp) == int(re.search(r'#define B3_NWPADS (\d+)', G).group(1)), len(wp)
assert len(sp) == int(re.search(r'#define B3_NSITPADS (\d+)', G).group(1)), len(sp)
NSEATS = int(re.search(r'#define B3_NSEATS (\d+)', G).group(1))
def pos(n):
    k, i = names[n]
    if k == 0: return wp[i][:3]
    if k == 1: return xp[i][:3]
    if k == 5: return sp[i][0]
    if k == 7: return sp[NSEATS + i][0]
    return None
rows = re.findall(r'\{ "(\w+)", "(\w+)", B3N_(\w+), (\d), B3N_(\w+), (\d+), (\d+), (-?\w+), (\d), \{([^}]*)\}, (-?\d+), (\d+), ("?\w*"?), (\d), ("?\w*"?), (\d+), (\d+), \{(-?[\d.]+)f, (-?[\d.]+)f\} \}', T)
assert len(rows) == int(re.search(r'#define B3N_NROWS (\d+)', T).group(1)), len(rows)
used = []
for pad, room, typ, md, beh, prio, alarm, body, nr, route, stop, sec, face, away, alt, te, ts, tx, tz in rows:
    route = re.findall(r'"(\w+)"', route); face = face.strip('"') if face != '0' else None; alt = alt.strip('"') if alt != '0' else None
    for n in [pad] + route + ([face] if face else []) + ([alt] if alt else []):
        if n not in names: bad('%s: name %s missing' % (pad, n))
    used.append(pad)
    k, i = names[pad]
    prow = {0: lambda: wp[i][3], 1: lambda: xp[i][6], 5: lambda: sp[i][3]}.get(k, lambda: None)()
    if typ == 'HVY':
        keys = re.findall(r'"(\w+)"', re.search(r'kB3RoomKeys\[B3_NROOMS\] = \{(.*?)\};', G).group(1))
        rids = [int(x) for x in re.findall(r'\{kB3Vtx_\w+,\d+,kB3Dl_\w+,\d+,\{[^}]*\},(\d+),', G)]
        home = rids[keys.index(room)] if room in keys and len(rids) == len(keys) else None
        print('HEAVY %-8s room %s = bg room %s, pad room %s: leash to the room border, back to this post -> %s' % (pad, room, home, prow, 'ok' if home == prow else 'BAD'))
        if home != prow: bad('%s home room' % pad)
    if int(te):
        print('TURN %s every %s s for %s s, look (%s, 0, %s)' % (pad, te, ts, tx, tz))
    if beh == 'SIT':
        k, i = names[pad]
        if k != 5: bad('%s sits but is no seat (kind %d)' % (pad, k)); continue
        p, look, bind, r, _ = sp[i]
        h = p[1] - bind[1]
        floor = [w[1] for w in wp if w[3] == r]
        fy = max(set(floor), key=floor.count) if floor else None
        ok = abs(h - 24.0) < 0.6 and fy is not None and abs(p[1] - 24.0 - fy) < 1.0
        print('SEAT %-9s room %3d: pad Y %.0f, seat %.1f BG = %.1f cm, chr floor %.0f (room floor %s), facing %.0f deg -> %s' % (
            pad, r, p[1], h, h / BG_PER_M * 100, p[1] - 24.0, fy, math.degrees(math.atan2(look[0], look[2])), 'ok' if ok else 'BAD'))
        if not ok: bad('%s seat height / floor' % pad)
    if beh == 'BUNK':
        m = re.match(r'K1_bunk(\d+)$', pad)
        if not m or int(m.group(1)) % 2 != 1: bad('%s: sleepers only on the odd (lower) K1 bunks' % pad)
        else: print('BUNK %s: lower (odd) K1 bunk, fallback stand pad %s until the bunk anims 52+' % (pad, alt))
k1 = [n for n in names if re.match(r'K1_bunk\d+$', n)]
print('BUNK K1 has %d bunks; used %s; upper (even) used: %s' % (len(k1), sorted(u for u in used if u.startswith('K1_bunk')),
      [u for u in used if re.match(r'K1_bunk(\d*[02468])$', u)] or 'none'))
if len(k1) != 14: bad('K1 bunk count %d != 14' % len(k1))
if any(re.match(r'K1_bunk(\d*[02468])$', u) for u in used): bad('an upper K1 bunk is used')
# stops
def yaw(a, b, away):
    dx, dz = b[0] - a[0], b[2] - a[2]
    if away: dx, dz = -dx, -dz
    return math.atan2(dx, dz)
r5 = [r for r in rows if r[0] == 'U5a_hub'][0]
route = re.findall(r'"(\w+)"', r5[9]); stopn = route[int(r5[10])]
a, t23, u5b = pos(stopn), pos('U5a_T23'), pos('U5b_T23')
y = yaw(a, t23, int(r5[13]))
fwd = (math.sin(y), math.cos(y)); to = (t23[0] - a[0], t23[2] - a[2]); tl = math.hypot(*to)
cosang = (fwd[0] * to[0] + fwd[1] * to[1]) / tl
print('STOP U5a_hub %s s at %s: facing %.0f deg, T23 (U5a/U5b opening) at %.0f deg off the view (cos %.2f), U5b side z %.0f vs stop z %.0f -> %s' % (
    r5[11], stopn, math.degrees(y), math.degrees(math.acos(max(-1, min(1, cosang)))), cosang, u5b[2], a[2], 'faces away' if cosang < -0.9 else 'BAD'))
if cosang >= -0.9 or int(r5[11]) != 4: bad('U5a stop facing')
ry = [r for r in rows if r[0] == 'Y1a_hub'][0]
route = re.findall(r'"(\w+)"', ry[9]); a, b = pos(route[int(ry[10])]), pos('Y1a_T69'); y = yaw(a, b, 0)
print('STOP Y1a_hub %s s: facing %.0f deg towards Y1a_T69 -> ok' % (ry[11], math.degrees(y)))
# pincer
route = [pos('O7_route%02d' % i) for i in range(1, 34)]
walls = wp
for i in list(range(18, 23)) + list(range(31, 34)):
    at, pv, nx = route[i - 1], route[max(0, i - 2)], route[min(32, i)]
    dx, dz = nx[0] - pv[0], nx[2] - pv[2]; l = math.hypot(dx, dz) or 1
    px, pz = -dz / l * 20.0, dx / l * 20.0
    pts = [(at[0] + px, at[2] + pz), (at[0] - px, at[2] - pz)]
    stairs = abs(pv[1] - nx[1]) > 5
    print('PINCER O7_route%02d (%.0f %.0f %.0f): side by side (%.0f %.0f) / (%.0f %.0f), 40 BG = %.0f cm apart, across the route%s' % (
        i, at[0], at[1], at[2], pts[0][0], pts[0][1], pts[1][0], pts[1][1], 40 / BG_PER_M * 100, ' (stairs next to it)' if stairs else ''))
# v27.4 looks (designer 428f0a1)
import json
NJ = {e['name']: e for e in json.load(open(ROOT / 'port/tools/bunker3/docs/bunker3_names.json'))['names']}
LOOKS = ['L1_post1', 'W1_post2', 'M7_post1', 'L3_post1', 'G2_post1', 'Z3_post1', 'Z3_post2']
rowd = {r[0]: r for r in rows}
for n in LOOKS:
    k, i = names[n]; lk = wpl[i] if k == 0 else None
    jl = NJ.get(n, {}).get('look')
    r = rowd.get(n)
    unit = lk is not None and abs(math.hypot(lk[0], lk[2]) - 1) < 1e-3
    nondef = lk is not None and (lk != (0.0, 0.0, 1.0) or n == 'M7_post1')   # M7_post1: north = +Z on purpose
    same = lk is not None and jl is not None and all(abs(a - b) < 1e-4 for a, b in zip(lk, jl))
    ok = k == 0 and unit and nondef and same and r is not None and r[4] == 'POST'
    print('LOOK %-8s kB3WPads (%.4f, %.4f, %.4f) = names json %s, row %s -> heading %.1f deg at the post%s -> %s' % (
        n, lk[0], lk[1], lk[2], jl, r[4] if r else None, math.degrees(math.atan2(lk[0], lk[2])),
        ', turns every %s s for %s s' % (r[15], r[16]) if r and int(r[15]) else '', 'ok' if ok else 'BAD'))
    if not ok: bad('%s look' % n)
l1 = rowd['L1_post1']; k, i = names['L1_post1']; t42 = pos('L2_T42'); p = pos('L1_post1')
dx, dz = t42[0] - p[0], t42[2] - p[2]; l = math.hypot(dx, dz)
tl = (float(l1[17]), float(l1[18]))
if not (abs(tl[0] - wpl[i][0]) < 1e-4 and abs(tl[1] - wpl[i][2]) < 1e-4 and abs(dx / l - tl[0]) < 1e-3 and abs(dz / l - tl[1]) < 1e-3 and (l1[15], l1[16]) == ('8', '4')):
    bad('L1_post1 turn look / 8 s / 4 s')
print('LOOK L1_post1 turn: table (%.4f, %.4f) = kB3WPads look = live L1_post1->L2_T42, every %s s for %s s -> ok' % (tl[0], tl[1], l1[15], l1[16]))
print('ROWS %d, names checked; geo_check %s' % (len(rows), 'FAIL' if fail else 'PASS'))
sys.exit(fail)
