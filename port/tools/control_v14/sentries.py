#!/usr/bin/env python3
"""control_v14 Part B: barrel range + wreck droop of every stock Control roof gun,
proven against the gun's REAL surroundings (unmodified ROM BG via romrooms.py)
with the v12 method (control_v13/reach.py: same model, sampling and margins).

Inputs (control_v13/extract_rom.py output dir): bg_arec_all_p.bin and the
decompressed stock setup UsetupcontrolZ.bin. Gun records are found by content
(PROPDEF_AUTOGUN header word 0x0100000d + model 98), pads from the setup's own pad
table: no count is assumed. The runtime matches its live records against this
table by pad AND authored position and fails closed per gun (stock) on any
mismatch. A gun whose range cannot be proven at some yaw gets ok=0 (stock).

usage: sentries.py <extract dir> [--check]   writes/compares port/src/port_controlpatch_sentry.h"""
import sys, math, struct, hashlib
from pathlib import Path
import numpy as np
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(HERE.parent/'control_v13'))
import romrooms, reach as RE, clearance as CL
OUT = HERE.parents[1]/'src'/'port_controlpatch_sentry.h'
WRECK_PITCH, NOSE, ROLL = -0.35, 0.30, 0.14         # = port_controlpatch.c CP_WRECK_PITCH/NOSE/ROLL
BOX = 85.0                                           # authored units around the yaw axis (gun reach < 70 + margins)
def setup_guns(D):
    pads_off, defs_off = struct.unpack_from('>I', D, 0x18)[0], struct.unpack_from('>I', D, 0x0c)[0]
    guns = []
    for o in range(defs_off, len(D) - 8, 4):
        if struct.unpack_from('>I', D, o)[0] == 0x0100000d and struct.unpack_from('>H', D, o + 4)[0] == 98:
            pad = struct.unpack_from('>H', D, o + 6)[0]
            flags2 = struct.unpack_from('>I', D, o + 12)[0]
            p = struct.unpack_from('>9f', D, pads_off + 44*pad)
            guns.append(dict(pad=pad, pos=p[0:3], up=p[3:6], flags2=flags2))
    return guns
def env_tris(T, g):
    x, y, z = g['pos']; out = []; rooms = set()
    for r, layer, t in T:
        xs = [q[0] for q in t]; ys = [q[1] for q in t]; zs = [q[2] for q in t]
        if max(xs) < x - BOX or min(xs) > x + BOX or max(zs) < z - BOX or min(zs) > z + BOX: continue
        if max(ys) < y - BOX or min(ys) > y + 20: continue
        out.append(t); rooms.add(r)
    return out, sorted(rooms)
def floor_room(T, g):
    """room of the highest floor-like triangle under the pad (the gun's stan room)"""
    x, _, z = g['pos']; best = None
    for r, layer, t in T:
        a, b, c = [np.array(q, float) for q in t]
        n = np.cross(b - a, c - a)
        if abs(n[1]) < 0.7*np.linalg.norm(n): continue
        d = (b[2]-c[2])*(a[0]-c[0]) + (c[0]-b[0])*(a[2]-c[2])
        if abs(d) < 1e-9: continue
        w1 = ((b[2]-c[2])*(x-c[0]) + (c[0]-b[0])*(z-c[2]))/d; w2 = ((c[2]-a[2])*(x-c[0]) + (a[0]-c[0])*(z-c[2]))/d; w3 = 1 - w1 - w2
        if min(w1, w2, w3) < -1e-6: continue
        h = w1*a[1] + w2*b[1] + w3*c[1]
        if h < g['pos'][1] - 60 and (best is None or h > best[0]): best = (h, r)
    return best
def ceiling_at(T, g):
    x, _, z = g['pos']; hs = []
    for r, layer, t in T:
        a, b, c = [np.array(q, float) for q in t]
        d = (b[2]-c[2])*(a[0]-c[0]) + (c[0]-b[0])*(a[2]-c[2])
        if abs(d) < 1e-9: continue
        w1 = ((b[2]-c[2])*(x-c[0]) + (c[0]-b[0])*(z-c[2]))/d; w2 = ((c[2]-a[2])*(x-c[0]) + (a[0]-c[0])*(z-c[2]))/d; w3 = 1 - w1 - w2
        if min(w1, w2, w3) < -1e-6: continue
        hs.append(w1*a[1] + w2*b[1] + w3*c[1])
    up = [h for h in hs if h > g['pos'][1] - 30]
    return min(up) if up else None
def intervals(vox, loc, yj, axis):
    """per 0.5-deg yaw sample: the clear pitch interval (lo, hi) - the longest run of
    clear sampled pitches (both laterals) - or None. Unlike room 93's gun (clear from its
    limit all the way down), a gun hung 3 units under a low ceiling also has a LOWER
    bound: pitched far down, the rear of its body swings up into the ceiling."""
    P = RE.pitches(); out = []
    for k in range(int(360/RE.YSTEP)):
        yaw = math.radians(k*RE.YSTEP)
        clear = [not any(vox.hit(RE.pose_pts(loc[l], yj, axis, yaw, p)) for l in (1, -1)) for p in P]
        best = None; i = 0
        while i < len(P):
            if not clear[i]: i += 1; continue
            j = i
            while j + 1 < len(P) and clear[j + 1]: j += 1
            if best is None or (j - i) > (best[1] - best[0]): best = (i, j)
            i = j + 1
        out.append(None if best is None else (P[best[1]], P[best[0]]))   # P runs top -> bottom
    return out
def itable(iv):
    """node i = intersection of the sampled intervals at i-0.5, i, i+0.5 deg, rounded inwards to
    0.01 rad; the runtime intersects nodes i and i+1 for a yaw in [i, i+1) (same proof as reach.table)."""
    n = len(iv); per = int(round(1/RE.YSTEP)); LO = []; HI = []
    for i in range(360):
        vals = [iv[(i*per + d) % n] for d in (-1, 0, 1)]
        if any(v is None for v in vals): raise SystemExit('yaw %d deg: no clear pitch at all' % i)
        lo = max(v[0] for v in vals); hi = min(v[1] for v in vals)
        lo = math.ceil(lo/RE.PSTEP - 1e-9)*RE.PSTEP; hi = math.floor(hi/RE.PSTEP + 1e-9)*RE.PSTEP
        if lo > hi + 1e-9: raise SystemExit('yaw %d deg: clear pitch intervals of neighbouring yaws do not overlap' % i)
        LO.append(lo); HI.append(hi)
    for i in range(360):
        j = (i + 1) % 360
        if max(LO[i], LO[j]) > min(HI[i], HI[j]) + 1e-9: raise SystemExit('yaw %d-%d deg: nodes do not overlap' % (i, j))
    return LO, HI
NO_SAG = 9.0
def wreck(vox, loc, yj, jt, axis, LO, HI):
    """droop per 1-deg interval: highest pitch <= min(wreck droop, hi(i), hi(i+1)) and >= max(lo(i), lo(i+1)) at
    which the whole sag k 0..1 stays clear (reach.wreck_table's sampling); NO_SAG = no sag at that yaw."""
    R = RE.radius(loc, yj, jt); gap_yaw = math.radians(RE.YSTEP/2)*R
    kstep = 2*(RE.THR - RE.CLEAR - gap_yaw)/((NOSE + ROLL)*R)
    nk = int(math.ceil(1.0/kstep)); ks = [i/nk for i in range(nk + 1)]; W = []
    for i in range(360):
        j = (i + 1) % 360; lo = max(LO[i], LO[j]); hi = min(HI[i], HI[j])
        p = math.floor(min(WRECK_PITCH, hi)/RE.PSTEP + 1e-9)*RE.PSTEP; got = NO_SAG
        while p >= lo - 1e-9:
            ok = True
            for lat in (1, -1):
                for k in ks:
                    Q = RE.local_pose(loc[lat], yj, p, jt, NOSE*k, ROLL*k)
                    for yd in (i, i + 0.5, i + 1 - 1e-6):
                        if vox.hit(RE.place(Q, axis, math.radians(yd))): ok = False; break
                    if not ok: break
                if not ok: break
            if ok: got = p; break
            p -= RE.PSTEP
        W.append(got)
    return W
EXTRA = {49: [((-1405, -1292), (0, 302), (140, 147))]}   # pad 49 (room 85): v8 blast door leaf, closed..raised (x, y, z boxes)
def box_tris(b):
    (x0, x1), (y0, y1), (z0, z1) = b
    P = [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
    F = [(0, 1, 3, 2), (4, 5, 7, 6), (0, 1, 5, 4), (2, 3, 7, 6), (0, 2, 6, 4), (1, 3, 7, 5)]
    out = []
    for a, b_, c, d in F: out += [(P[a], P[b_], P[c]), (P[a], P[c], P[d])]
    return out
def analyse(T, g):
    tris, rooms = env_tris(T, g)
    for b in EXTRA.get(g['pad'], []): tris = tris + box_tris(b)
    axis = (g['pos'][0], g['pos'][2]); pad_y = g['pos'][1]
    env = CL.sample(tris, 0.8)
    loc, yj = RE.gun_local(axis, pad_y)
    jt = pad_y - 10.0          # CP_WRECK_JOINT_DY
    R, gap = RE.margin_ok(loc, yj, jt)
    lo = (axis[0] - BOX, pad_y - BOX, axis[1] - BOX); hi = (axis[0] + BOX, pad_y + 20, axis[1] + BOX)
    vox = RE.Vox(env, lo, hi)
    res = dict(rooms=rooms, ntris=len(tris), env=len(env), ceiling=ceiling_at(T, g), R=R)
    rest_bad = [k for k in range(0, 360, 1) if any(vox.hit(RE.pose_pts(loc[l], yj, axis, math.radians(k), 0.0)) for l in (1, -1))]
    res['rest_clip_deg'] = len(rest_bad)
    try:
        iv = intervals(vox, loc, yj, axis); LO, HI = itable(iv)
        W = wreck(vox, loc, yj, jt, axis, LO, HI)
        res.update(ok=1, LO=LO, HI=HI, W=W, limited=sum(1 for v in HI if v < 0.4999), lowered=sum(1 for v in LO if v > RE.P_BOT + 1e-6),
                   strict=min(HI), maxlo=max(LO), nosag=sum(1 for v in W if v > 1))
    except SystemExit as e:
        res.update(ok=0, why=str(e))
    return res
_T = None
def _job(g):
    t0 = __import__('time').time(); r = analyse(_T, g)
    print('  pad %d analysed in %.0f s' % (g['pad'], __import__('time').time() - t0), flush=True)
    return r
def main():
    src = Path(sys.argv[1]); check = '--check' in sys.argv
    bg = src/'bg_arec_all_p.bin'; D = (src/'UsetupcontrolZ.bin').read_bytes()
    _, T = romrooms.load(bg)
    guns = setup_guns(D)
    assert guns, 'no roof guns found'
    lines = ['/* GENERATED by port/tools/control_v14/sentries.py from the unmodified ROM BG/setup - do not edit.',
             ' * control_v14 Part B: every stock Control roof gun (PROPDEF_AUTOGUN, model 98), its pad and authored',
             ' * position (runtime match key), stan room under it, BG rooms around its sweep, and the v12-method',
             ' * barrel range (highest pitch per degree of yaw, rad) + wreck droop, proven clear of the real room. */',
             '#define CP_NSENTRY %d' % len(guns),
             'typedef struct { s16 pad, room, ok, nrooms; s16 rooms[6]; f32 pos[3]; f32 pitchMax[360]; f32 pitchMin[360]; f32 droop[360]; } CpSentryGeo;',
             '#define CP_SEN_NO_SAG %.1ff   /* droop entry: no sag proven at that yaw */' % NO_SAG,
             'static const CpSentryGeo kCpSentry[CP_NSENTRY]={']
    report = []
    import multiprocessing as mp
    global _T; _T = T
    with mp.get_context('fork').Pool(min(4, len(guns))) as pool:
        results = pool.map(_job, guns)
    for g, res in zip(guns, results):
        fr = floor_room(T, g)
        assert fr, 'gun on pad %d: no floor under it' % g['pad']
        assert len(res['rooms']) <= 6
        rr = res['rooms'] + [-1]*(6 - len(res['rooms']))
        Tt = res.get('HI', [0.0]*360); Lt = res.get('LO', [0.0]*360); W = res.get('W', [NO_SAG]*360)
        f = lambda v: ('%.2ff' % v)
        lines.append('  {%d,%d,%d,%d,{%s},{%.1ff,%.1ff,%.1ff},' % (g['pad'], fr[1], res['ok'], len(res['rooms']), ','.join(map(str, rr)), *g['pos']))
        lines.append('   {' + ','.join(f(v) for v in Tt) + '},')
        lines.append('   {' + ','.join(f(v) for v in Lt) + '},')
        lines.append('   {' + ','.join(f(v) for v in W) + '}},')
        report.append('pad %d pos %s room %d floor %.1f ceiling %s near rooms %s tris %d: rest-pose clip at %d deg; %s' % (
            g['pad'], g['pos'], fr[1], fr[0], None if res['ceiling'] is None else round(res['ceiling'], 1), res['rooms'], res['ntris'], res['rest_clip_deg'],
            ('range proven: top limited at %d deg (strictest %.2f rad), bottom limited at %d deg (highest %.2f rad); sag proven at %d of 360 deg' % (res['limited'], res['strict'], res['lowered'], res['maxlo'], 360 - res['nosag'])) if res['ok'] else 'NOT proven: ' + res['why']))
        print(report[-1], flush=True)
    lines.append('};')
    for r in report: lines.append('/* ' + r + ' */')
    text = '\n'.join(lines) + '\n'
    if check:
        if OUT.read_text() != text: raise SystemExit('sentries: %s differs from a fresh generation' % OUT)
        print('sentries: header reproduces (sha256 %s)' % hashlib.sha256(text.encode()).hexdigest()[:16])
    else:
        OUT.write_text(text); print('wrote', OUT)
if __name__ == '__main__': main()
