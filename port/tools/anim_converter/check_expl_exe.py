#!/usr/bin/env python3
"""Historical offline check of D_8002E648 immediates in a linked exe.

The immediate/4KB-scan patch has been replaced by a source hook
(portAnimExplEntry in chrlvExplosionDamage). This script is not part of
the host tests and does not start the game; it can still describe an
older binary's field immediates.

Usage: check_expl_exe.py ProjectMidas.exe
"""
import re, struct, subprocess, sys
E = sys.argv[1]
run = lambda *a: subprocess.run(a, capture_output=True, text=True, check=True).stdout
sym = {p[2]: int(p[0], 16) for p in (l.split() for l in run('i686-w64-mingw32-nm', E).splitlines()) if len(p) == 3}
D, F, G = sym['_D_8002E648'], sym['_chrlvExplosionDamage'], sym['_get_ptrpreset_in_table_matching_tile']
end = G if F < G <= F + 8192 else F + 4096          # same window as expl_scan_end()
for l in run('i686-w64-mingw32-objdump', '-h', E).splitlines():
    p = l.split()
    if len(p) >= 7 and p[1] == '.text':
        vma, off = int(p[3], 16), int(p[5], 16)
data = open(E, 'rb').read()
# entries: count by content (terminator = first entry with anonymous_0 == 0)
def va2off(va):
    for l in run('i686-w64-mingw32-objdump', '-h', E).splitlines():
        p = l.split()
        if len(p) >= 7 and p[1].startswith('.') and int(p[3], 16) <= va < int(p[3], 16) + int(p[2], 16):
            return int(p[5], 16) + va - int(p[3], 16)
n, o = 0, va2off(D)
while struct.unpack('<i', data[o + 28 * n:o + 28 * n + 4])[0] != 0: n += 1
lim = (n + 1) * 28
exact = inner = 0
for i in range(off + F - vma, off + end - vma - 3):
    v = struct.unpack('<I', data[i:i + 4])[0]
    if v == D: exact += 1
    elif 0 < v - D < lim: inner += 1
print(f"stock entries {n}; scan window {end - F} bytes ({'next symbol' if end == G else 'fallback 4096: next symbol not after the function'}); "
      f"base immediates {exact}, base+offset immediates {inner}")
print("verdict: explosion extras OFF (stock groups kept)" if inner else "verdict: redirect complete" if exact else "verdict: no reference found -> OFF")
