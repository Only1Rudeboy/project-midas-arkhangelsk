#!/usr/bin/env python3
"""v28.5 kessel (designer af45042) against the live data Main ships: b3_meta.json (warm_zones, steam_vents, fans
rotor:S3K_intake, smoker_spot), port_bunker3_geo.h (S3_smoker pad, stan, kB3Rotors), port_b3v28_meta.h (gen_meta).
Numbers come from the commit itself; the LD's handoff numbers are checked against them. Offline only."""
import json, math, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, '..', '..', '..')
sys.path.insert(0, os.path.join(HERE, '..', 'bunker3_npc_v8'))
import b3live as L, b3floor as F
M = json.load(open(os.path.join(ROOT, 'port/tools/bunker3/docs/b3_meta.json')))
MH = open(os.path.join(ROOT, 'port/src/port_b3v28_meta.h')).read()
fails = []
def ck(ok, msg):
    print(('PASS ' if ok else 'FAIL ') + msg)
    if not ok: fails.append(msg)
near = lambda a, b, e=0.05: all(abs(x - y) <= e for x, y in zip(a, b))
# A) the LD's handoff numbers (12.11.) = what af45042 carries
sv = M['steam_vents']; wz = M['warm_zones']; sm = M['smoker_spot']
fan = [f for f in M['fans'] if f.get('part') == 'rotor:S3K_intake']
ck(len(sv) == 1 and sv[0]['room'] == 'S3K' and near(sv[0]['pos'], (-1722, 457, 725)) and near(sv[0]['dir'], (0, 1, 0)) and sv[0]['radius'] == 10,
   'A steam chimney S3K (-1722,457,725) dir +Y r10')
ck(len(wz) == 1 and wz[0]['name'] == 'S3K_exhaust_warm' and near(wz[0]['center'], (-1756, 735)) and wz[0]['radius'] == 66 and near(wz[0]['y'], (340, 496)),
   'A warm zone S3K_exhaust_warm circle (-1756,735) r66 y340..496')
ck(len(fan) == 1 and near(fan[0]['center'], (-1900, 486, 851)) and fan[0]['axis'] == [0, 0, 1] and fan[0]['radius'] == 33 and fan[0]['blades'] == 5,
   'A fan rotor:S3K_intake (-1900,486,851) axis Z r33 5 blades')
c = sm['crate']; g = sm['guard']
ck(near(c['center'], (-1799.98, 362, 767.23), 0.005) and c['size'] == [34.0, 44.0, 34.0] and g['name'] == 'S3_smoker' and near(g['pos'], (-1790, 340, 740)),
   'A smoker crate centre (-1799.98,362,767.23) 34x44x34, S3_smoker (-1790,340,740)')
# B) gen_meta carried them into port_b3v28_meta.h
ck('{ "S3K_exhaust_warm", "S3K", {-1756.00f, 735.00f}, 66.00f, {340.00f, 496.00f} }' in MH, 'B meta.h kB3vWarm row')
ck('{ "S3K", {-1722.00f, 457.00f, 725.00f}, {0.00f, 1.00f, 0.00f}, 10.00f }' in MH, 'B meta.h kB3vSteamVents row')
ck('kB3vSmoker = { "S3K", "S3_smoker", {-1799.98f, 362.00f, 767.23f}' in MH and '#define B3V_NROTORFANS 1' in MH, 'B meta.h kB3vSmoker + rotor fan cross-check')
# C) rotor in geo.h: room S3K, axis z, vertices in the r33 disc about the centre, in a thin slab (blades)
G = L.G
rows = re.findall(r'\{(\d+),(\d+),(\d+),(\d+),(\d+),(\d+),(\d+),\{(-?[\d.]+)f,(-?[\d.]+)f,(-?[\d.]+)f\},(-?[\d.]+)f\}', G[G.index('kB3Rotors[B3_NROTORS]'):G.index('kB3RotorRest')])
rest = [tuple(map(int, t)) for t in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+)\}', G[G.index('kB3RotorRest[B3_NROTORVTX][3] = {'):])]
org = {int(m.group(4)): tuple(map(float, m.group(1, 2, 3))) for m in re.finditer(r'\{kB3Vtx_\w+,\d+,kB3Dl_\w+,\d+,\{(-?[\d.]+)f,(-?[\d.]+)f,(-?[\d.]+)f\},(\d+),', G)}
s3k = L.ROOMID['S3K']
R = [r for r in rows if int(r[0]) == s3k]
ok = len(R) == 1
if ok:
    r = R[0]; ax = int(r[1]); nv = int(r[5]); r0 = int(r[6]); cc = [float(x) for x in r[7:10]]
    V = rest[r0:r0 + nv]; o = org[s3k]
    world = [o[k] + cc[k] for k in range(3)]
    rad = max(math.hypot(v[0] - cc[0], v[1] - cc[1]) for v in V); dz = max(abs(v[2] - cc[2]) for v in V)
    ck(ax == 2 and int(r[3]) == 0 and near(world, (-1900, 486, 851), 0.5) and float(r[10]) > 0, 'C kB3Rotors S3K rotor: axis z, fan (pad 0), centre %s, %.0f deg/s' % (world, float(r[10])))
    ck(rad <= 33.5 and dz <= 6, 'C rotor %d vertices within r %.1f <= 33.5, slab |dz| %.1f <= 6' % (nv, rad, dz))
else: ck(False, 'C exactly one rotor in S3K (%d)' % len(R))
# D) smoker spot in the live level
p = L.info('S3_smoker')
ck(p is not None and p['roomkey'] == 'S3K' and near(p['p'], g['pos'], 0.5), 'D S3_smoker pad %s in S3K = meta guard pos' % (p and p['p'],))
lk = p['look']; ll = math.hypot(lk[0], lk[2]); dot = (lk[0] * g['look'][0] + lk[2] * g['look'][2]) / ll
ck(dot > 0.999, 'D S3_smoker look (%.3f, %.3f) = meta look (dot %.4f)' % (lk[0] / ll, lk[2] / ll, dot))
n = sm['lean_normal']; d = (g['pos'][0] - c['center'][0], g['pos'][2] - c['center'][2])
proj = d[0] * n[0] + d[1] * n[2]; side = abs(-d[0] * n[2] + d[1] * n[0])
ck(abs(proj - (c['size'][0] / 2 + sm['lean_gap'])) < 0.6 and side < c['size'][2] / 2, 'D crate face %.1f BG behind him (half 17 + gap 12), %.1f BG off its middle' % (proj - c['size'][0] / 2, side))
ck(sm['lean_gap'] >= F.CLR, 'D lean gap %.1f >= guard radius %.1f BG: the engine does not push him off the crate' % (sm['lean_gap'], F.CLR))
fl = F.floor(g['pos'][0], g['pos'][1] + 1, g['pos'][2], s3k)
ck(fl is not None and abs(fl['y'] - g['pos'][1]) < 1.5, 'D S3_smoker stands on stan (floor y %s)' % (fl and round(fl['y'], 1),))
if fl and fl['wall'] < F.CLR:
    print('WARN D: S3_smoker root %.1f BG from the nearest stan edge (the crate cut, %.1f BG bigger than the crate) < guard radius %.1f: '
          'standing on the pad is fine, a walk back to it stops ~%.1f BG short (LD: crate stan cut tighter or the pad %.1f BG out)'
          % (fl['wall'], sm['lean_gap'] - fl['wall'], F.CLR, F.CLR - fl['wall'], F.CLR - fl['wall']))
cr = [F.floor(x, c['center'][1], z, s3k) for x, z in [tuple(c['center'][::2])] + [tuple(q) for q in c['corners_xz']]]
inner = [F.floor(c['center'][0] + (q[0] - c['center'][0]) * 0.8, 345, c['center'][2] + (q[1] - c['center'][2]) * 0.8, s3k) for q in c['corners_xz']] + [F.floor(c['center'][0], 345, c['center'][2], s3k)]
ck(all(f is None for f in inner), 'D crate footprint (centre + 80 % corners) has no walkable stan: Bond / guards cannot stand in it')
# E) warm zone covers his spot (breath off), the stack, the thermos; the steam starts inside it
def warm(q):
    z = wz[0]; return math.hypot(q[0] - z['center'][0], q[2] - z['center'][1]) <= z['radius'] and z['y'][0] <= q[1] <= z['y'][1]
mouth = (g['pos'][0] + g['look'][0] * 5, g['pos'][1] + 83, g['pos'][2] + g['look'][2] * 5)   # b3vMouthPoint
ck(warm(g['pos']) and warm(mouth), 'E S3_smoker and his mouth point (y %.0f) in S3K_exhaust_warm: no breath puffs' % mouth[1])
ck(warm(sv[0]['pos']) and warm(sm['thermos']['pos']), 'E steam vent + thermos inside the warm zone')
hub = L.info('S3K_hub')
ck(not warm(hub['p']) if hub else False, 'E S3K_hub %s outside: guards walking the basin still breathe' % (hub and hub['p'],))
ck(math.dist(sv[0]['pos'], mouth) > 30, 'E steam starts %.0f BG from his face (not into it)' % math.dist(sv[0]['pos'], mouth))
# F) thermos prop (SMOKE_LEAN 76, b6d99c9): gen_meta found its vertex run; the anim's rest attach, put in the world with the
# live S3_smoker pad (right = (fz, -fx)), is the mesh thermos (base on the crate top) - what thermosTick moves from
import struct
m0 = re.search(r'#define B3V_THERMOS_V0 (\d+)', MH); m1 = re.search(r'#define B3V_THERMOS_NV (\d+)', MH)
t0, tn = int(m0.group(1)), int(m1.group(1))
ck(tn == sm['thermos'].get('sides', 6) * 7 and t0 > 0, 'F meta.h thermos run %d+%d' % (t0, tn))
mv = re.search(r'\{kB3Vtx_(\w+),\d+,kB3Dl_\w+,\d+,\{(-?[\d.]+)f,(-?[\d.]+)f,(-?[\d.]+)f\},%d,' % s3k, G)
vb = re.search(r'static const u8 kB3Vtx_%s\[\d+\] = \{(.*?)\};' % mv.group(1), G, re.S)
raw = bytes(int(x, 0) for x in re.findall(r'0x[0-9a-fA-F]+|\d+', vb.group(1)))
TV = [struct.unpack('>hhh', raw[i * 16:i * 16 + 6]) for i in range(t0, t0 + tn)]
oc = [float(mv.group(k)) for k in (2, 3, 4)]
mc = [oc[0] + sum(v[0] for v in TV) / tn, oc[1] + min(v[1] for v in TV), oc[2] + sum(v[2] for v in TV) / tn]
AS = open(os.path.join(ROOT, 'port/src/port_anim_guard_smoke_lean.c')).read()
ra = [float(x) for x in re.search(r'crate-top spot \((-?[\d.]+), (-?[\d.]+), (-?[\d.]+)\)', AS).groups()]
fx, fz = lk[0] / ll, lk[2] / ll; q = [x / 18.542 for x in ra]
aw = [p['p'][0] + q[0] * fz + q[2] * fx, p['p'][1] + q[1], p['p'][2] - q[0] * fx + q[2] * fz]
ck(math.hypot(aw[0] - mc[0], aw[2] - mc[2]) < 1.5 and abs(aw[1] - mc[1]) < 1.0,
   'F rest attach in the world %s ~ mesh thermos (centre, base) %s (%.2f BG)' % ([round(x, 1) for x in aw], [round(x, 1) for x in mc], math.hypot(aw[0] - mc[0], aw[2] - mc[2])))
ck(abs(mc[1] - (c['center'][1] + c['size'][1] / 2)) < 0.6, 'F thermos base y %.1f on the crate top %.1f' % (mc[1], c['center'][1] + c['size'][1] / 2))
print('check_kessel: %d FAIL' % len(fails))
sys.exit(1 if fails else 0)
