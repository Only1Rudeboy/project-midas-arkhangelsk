#!/usr/bin/env python3
"""Offline test of the runtime core (port/src/port_gen19_core.h, the code
port_gen19.c runs) against motion.py and the stock room 19 data. Builds
test_gen19.c with the host gcc, no game, nothing installed.
  1. pose: angle / offset / lamp state of every part at many times = motion.py,
     and the fixed-point matrices move every tail vertex where motion.py puts it
  2. fail-closed paths of the DL patch, tail check and snapshot (in the C test)
  3. end to end: the snapshot slot the C core built, walked like the renderer
     (G_MTX push/mul, G_VTX, G_TRI4) = the posed generator of motion.py"""
import os, sys, struct, subprocess, tempfile, pickle, math, types
from pathlib import Path
import numpy as np
HERE = Path(__file__).resolve().parent; sys.path.insert(0, str(HERE))
import bgroom as B, motion
FAILS = []; N = [0]
def ok(c, m): N[0] += 1; print(('PASS ' if c else 'FAIL ') + m); (None if c else FAILS.append(m))

W = Path(tempfile.mkdtemp(prefix='gen19t_'))
exe = W/'test_gen19'
subprocess.run(['gcc', '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Wno-unused-function', '-Werror', '-o', str(exe), str(HERE/'test_gen19.c'), '-lm'], check=True)
pk = W/'g.pkl'
subprocess.run([sys.executable, str(HERE/'generate.py')], check=True, stdout=subprocess.DEVNULL, env=dict(os.environ, G19_PKL=str(pk), G19_OUT_H=str(W/'h.h')))
D = pickle.load(open(pk, 'rb')); GV = D['gv']; PR = D['part_range']; PARTS = D['parts']; MOV = D['info']['moving']; LAMPS = D['info']['lamps']
INFO = types.SimpleNamespace(moving=MOV, lamps=LAMPS)
assert open(W/'h.h', 'rb').read() == (HERE.parents[1]/'src'/'port_gen19_geo.h').read_bytes(), 'header in the tree is not the generated one'
R = B.decode(19); ORG = np.array(R['origin'], float); K = 16
def pivot(p): return np.array((-1290.0, 90.0, -1334.0) if p == 'static' or MOV[p]['kind'] == 'blink' else MOV[p]['pivot'], float)

# ---------------------------------------------------------------- inputs for the C test
dl = B.inflate(B.array_bytes('pri_mapping_binary_19')); (W/'stock_dl.bin').write_bytes(dl)
vr = B.inflate(B.array_bytes('point_table_binary_19'))[:R['nvtx']*16]
host = bytearray()
for i in range(0, len(vr), 16):   # as the game holds them on the PC: s16/u16 fields host order, colours as is
    host += struct.pack('<hhhHhh', *struct.unpack_from('>hhhHhh', vr, i)) + vr[i+12:i+16]
(W/'stock_vtx_host.bin').write_bytes(bytes(host))

# ---------------------------------------------------------------- 1. pose = motion.py
def f2l(w):
    m = np.zeros((4, 4))
    for i in range(4):
        for j in range(0, 4, 2):
            hi, lo = w[i*2 + j//2], w[8 + i*2 + j//2]
            a = ((hi >> 16) << 16) | (lo >> 16); b = ((hi & 0xffff) << 16) | (lo & 0xffff)
            m[i][j] = struct.unpack('<i', struct.pack('<I', a))[0]/65536.0; m[i][j+1] = struct.unpack('<i', struct.pack('<I', b))[0]/65536.0
    return m
times = [0.0, 0.001, 0.37, 1.0, 1.2345, 2.0, 3.999, 7.5, 59.9, 600.25, 3600.0 + 1/7]
out = subprocess.run([str(exe), 'pose'] + ['%.17g' % t for t in times], check=True, capture_output=True, text=True).stdout.split('\n')
dang = doff = 0.0; lamp_bad = 0; pos_err = 0.0; ex_err = 0.0; nv = 0
for line in out:
    if not line.strip(): continue
    f = line.split(); t = float(f[0]); k = int(f[1]); part = PARTS[k]; ang = float(f[2]); off = float(f[3]); lamp = int(f[4])
    w = [int(x) for x in f[5:21]]; mx = np.array([float(x) for x in f[21:37]]).reshape(4, 4)
    mv = MOV.get(part)
    if mv and mv['kind'] in ('rotate', 'rotate_osc', 'rotate_linked'):
        e = motion.angle_deg(mv, t, INFO); d = abs(ang - e); d = min(d, 360 - d) if mv['kind'] == 'rotate' else d; dang = max(dang, d)
    if mv and mv['kind'] == 'translate': doff = max(doff, abs(off - motion.offset(mv, t)))
    if mv and mv['kind'] == 'blink': lamp_bad += int(bool(lamp) != motion.lamp_on(mv, t))
    v0, n = PR[part]; Q = np.array([g[:3] for g in GV[v0:v0+n]], float); piv = pivot(part)
    exp = []
    for q in Q:
        p = q/K + piv
        if mv: p = motion.apply(mv, INFO, part, p, None, t)[0]
        exp.append(np.asarray(p, float) - ORG)
    exp = np.array(exp); H = np.c_[Q, np.ones(len(Q))]
    pos_err = max(pos_err, np.abs((H @ f2l(w))[:, :3] - exp).max()); ex_err = max(ex_err, np.abs((H @ mx)[:, :3] - exp).max()); nv += len(Q)
ok(dang < 1e-9, 'pose: angles of all rotating parts = motion.py at %d times (max diff %.2e deg)' % (len(times), dang))
ok(doff < 1e-12, 'pose: piston offset = motion.py (max diff %.2e)' % doff)
ok(lamp_bad == 0, 'pose: lamp on/off = motion.py (%d mismatches)' % lamp_bad)
ok(ex_err < 1e-6, 'pose: f64 matrices move every tail vertex where motion.py puts it (%d vertex poses, max %.2e units)' % (nv, ex_err))
ok(pos_err < 0.05, 'pose: the fixed-point G_MTX words (cpMtxF2L layout, decoded) too: max %.4f units (16.16 rounding)' % pos_err)

# ---------------------------------------------------------------- 2. C test (patch, fail closed, snapshot, bytes per frame)
r = subprocess.run([str(exe), 'run', str(W)], capture_output=True, text=True); print(r.stdout.rstrip())
ok(r.returncode == 0, 'C core test (fail-closed paths, snapshot ring, bytes per frame)')

# ---------------------------------------------------------------- 3. end to end: walk the slot like the renderer
def walk(slot, t):
    words = lambda o: struct.unpack_from('<II', slot, o)
    TOFF = R['nvtx']*16 + len(GV)*16 + len(PARTS)*64; VOFF = R['nvtx']*16
    o = TOFF; stack = [np.eye(4)]; loaded = None; tris = 0; err = 0.0; seen = set()
    while True:
        w0, w1 = words(o); op = w0 >> 24; o += 8
        if op == 0xb8: break
        if op == 0x01:
            w = struct.unpack_from('<16I', slot, w1 & 0xffffff); stack.append(f2l(w) @ stack[-1])
        elif op == 0xbd: stack.pop()
        elif op == 0x04:
            n = ((w0 >> 20) & 15) + 1; off = w1 & 0xffffff; idx0 = (off - VOFF)//16
            pts = np.array([struct.unpack_from('<hhh', slot, off + 16*i) for i in range(n)], float)
            loaded = (np.c_[pts, np.ones(n)] @ stack[-1])[:, :3]
            for i in range(n):
                j = idx0 + i; part = PARTS[max(k for k, p in enumerate(PARTS) if PR[p][0] <= j)]
                mv = MOV.get(part); p = np.array(GV[j][:3], float)/K + pivot(part)
                if mv: p = motion.apply(mv, INFO, part, p, None, t)[0]
                err = max(err, np.abs(loaded[i] - (np.asarray(p) - ORG)).max()); seen.add(j)
        elif op == 0xb1:
            for kk in range(4):
                a, b, c = (w1 >> (kk*8 + 4)) & 15, (w1 >> (kk*8)) & 15, (w0 >> (kk*4)) & 15
                if a == b == c == 0: continue
                tris += 1
    return tris, err, len(seen), len(stack)
for fn, t in (('slot_t1.2345.bin', 1.2345), ('slot0_again_t1.2345.bin', 1.2345)):
    slot = (W/fn).read_bytes()
    tris, err, nseen, depth = walk(slot, t)
    ok(tris == 11779 and nseen == len(GV) and depth == 1 and err < 0.05,
       'end to end (%s): renderer walk of the snapshot draws %d tris / %d vertices, matrix stack balanced, every vertex where motion.py puts it at t=%.4f (max %.4f)' % (fn, tris, nseen, t, err))
    # lamps in the slot
    gvo = R['nvtx']*16; lb = 0
    for part, L in LAMPS.items():
        v0, n = PR[part]; on = motion.lamp_on(MOV[part], t)
        for j in range(v0, v0 + n):
            rgb = tuple(slot[gvo + j*16 + 12: gvo + j*16 + 15]); want = tuple(GV[j][5:8]) if on else tuple(L['rgb_off'])
            lb += rgb != want
    ok(lb == 0, 'end to end (%s): lamp colours in the slot = motion.py (%d mismatches)' % (fn, lb))
print('%d PASS, %d FAIL' % (N[0] - len(FAILS), len(FAILS)))
sys.exit(1 if FAILS else 0)
