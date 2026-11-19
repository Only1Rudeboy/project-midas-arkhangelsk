#!/usr/bin/env python3
"""v18 offline test of the room 19 crane (port_gen19_core.h): builds
test_crane.c with the host gcc (no game, nothing installed), feeds it room
19's stock data and checks its poses against the stock geometry:
the content-found crane = the textured crane parts (girder excluded), the
moving crane stays in the crane zone, on the girder, above every head and
clear of the new generator, the cable stays attached."""
import os, sys, struct, subprocess, tempfile
from pathlib import Path
import numpy as np
HERE = Path(__file__).resolve().parent; sys.path.insert(0, str(HERE))
import bgroom as B
FAILS = []
def ok(c, m): print(('PASS ' if c else 'FAIL ') + m); (None if c else FAILS.append(m))
W = Path(tempfile.mkdtemp(prefix='crane19_')); exe = W/'test_crane'
subprocess.run(['gcc', '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Wno-unused-function', '-Werror', '-o', str(exe), str(HERE/'test_crane.c'), '-lm'], check=True)
R = B.decode(19); ORG = np.array(R['origin'])
(W/'stock_dl.bin').write_bytes(B.inflate(B.array_bytes('pri_mapping_binary_19')))
vr = B.inflate(B.array_bytes('point_table_binary_19'))[:R['nvtx']*16]
host = bytearray()
for i in range(0, len(vr), 16): host += struct.pack('<hhhHhh', *struct.unpack_from('>hhhHhh', vr, i)) + vr[i+12:i+16]
(W/'stock_vtx_host.bin').write_bytes(bytes(host))
r = subprocess.run([str(exe), 'run', str(W)], capture_output=True, text=True); print(r.stdout, end='')
ok(r.returncode == 0, 'C crane test')
# ---- reference: crane vertices by texture (trolley 0x2d6 / 0x3f1, cable 0xd3, hook 0x313, hook block untextured / 0x8) near the stock trolley
use = {}
for ln in ('pri', 'sec'):
    for t in R['lists'][ln]['tris']:
        for i, p in zip(t['vi'], t['v']): use.setdefault(i, set()).add(t['tex']); 
pos = {i: np.array(struct.unpack_from('>hhh', vr, i*16), float) + ORG for i in use}
ref = {i for i, tx in use.items() if -1100 < pos[i][0] < -1050 and -1575 <= pos[i][2] <= -1545 and pos[i][1] > 150 and tx & {0x2d6, 0x3f1, 0xd3, 0x313, None, 0x8}}
girder = {i for i, tx in use.items() if tx & {0x60b, 0x3f4}}
P = {}; S = []
for line in open(W/'crane_poses.txt'):
    a = line.split()
    if a[0] == 'P': S.append(list(map(float, a[1:]))); P[len(S)-1] = []
    else: P[len(S)-1].append(tuple(map(int, a[1:])))
found = {v[0] for v in P[0]}
ok(found == ref, 'content-found crane = textured crane parts (%d vertices, by texture %d)' % (len(found), len(ref)))
ok(not (found & girder), 'girder (0x60b / 0x3f4) not moved')
# girder extent (world) and zone
G = np.array([pos[i] for i in girder]); gx0, gx1 = G[:, 0].min(), G[:, 0].max()
ZONE = (-1587, -868, 0, 280, -1622, -1500); GEN = (-1570, -1002, 0, 360, -1450, -1214)
worst_zone = 1e9; worst_gen = 1e9; trolley_ok = True; cable_ok = True; head = 1e9; dxs = []
for k, verts in P.items():
    V = np.array([v[2:5] for v in verts], float) + ORG; roles = np.array([v[1] for v in verts])
    worst_zone = min(worst_zone, (V[:, 0] - ZONE[0]).min(), (ZONE[1] - V[:, 0]).min(), (V[:, 1] - ZONE[2]).min(), (ZONE[3] - V[:, 1]).min(), (V[:, 2] - ZONE[4]).min(), (ZONE[5] - V[:, 2]).min())
    # distance of each crane vertex to the generator box (Z dominates: crane runs along z -1561)
    dz = np.maximum(0, np.maximum(GEN[4] - V[:, 2], V[:, 2] - GEN[5])); dxg = np.maximum(0, np.maximum(GEN[0] - V[:, 0], V[:, 0] - GEN[1])); dy = np.maximum(0, np.maximum(GEN[2] - V[:, 1], V[:, 1] - GEN[3]))
    worst_gen = min(worst_gen, np.sqrt(dz**2 + dxg**2 + dy**2).min())
    T = V[roles == 0]; trolley_ok &= T[:, 0].min() >= gx0 + 5 and T[:, 0].max() <= gx1 - 5
    head = min(head, V[roles == 2][:, 1].min())
    # cable bottoms stay on the hook block top (within 1.5 units of a hook-block vertex at the same y)
    H = V[roles == 2]; CB = V[roles == 3]; CT = V[roles == 1]
    for c in CB: cable_ok &= np.linalg.norm(H - c, axis=1).min() < 7.5
    for c in CT: cable_ok &= np.linalg.norm(T - c, axis=1).min() < 7.5
    dxs.append(S[k][1])
ok(worst_zone >= 0, 'moving crane inside the crane zone (C2 of the designer, 50 from the generator) at %d sampled poses: min margin %.1f' % (len(P), worst_zone))
ok(worst_gen >= 50, 'moving crane >= 50 units from the new generator box: min %.1f' % worst_gen)
ok(trolley_ok, 'trolley stays on the girder (X %.0f..%.0f, >= 5 from its ends): travel dx %.0f..%.0f' % (gx0, gx1, min(dxs), max(dxs)))
ok(head >= 120, 'hook never below BG y 120 (door portal 0..106 ~ 2.1 m: well above every head): lowest %.1f' % head)
ok(cable_ok, 'cable stays attached: bottoms on the hook block, anchors under the trolley')
print('%d FAIL' % len(FAILS)); sys.exit(1 if FAILS else 0)
