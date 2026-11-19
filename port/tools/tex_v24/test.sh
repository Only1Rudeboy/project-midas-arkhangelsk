#!/bin/sh
# tex_v24 "texture reload stutters": offline harness (O0 / O2 / ASan+UBSan) +
# static checks. NOT the game. Usage: test.sh [OUT]
# A: real port_textures.c with BMPs in a temp Data/Textures tree, run with
#    hd_texture_keep_mb = 0 (= v23 behaviour), 3 and 128 (default).
# B: the renderer's range delete, extracted verbatim from gfx_pc.cpp.
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/tex_v24_audit}"
rm -rf "$OUT"; mkdir -p "$OUT"
python3 - <<'PY'
import re
t = open('port/src/port_textures.c').read()
assert 'gfx_texture_cache_clear_c()' not in t, 'port_textures.c must not clear the whole texture cache any more'
for f in ('void portTexContextSet(', 's32 portTexTrainLive(', 'void portTexCrosshairRefresh('):
    i = re.search(re.escape(f) + r'[^;{]*\)\s*\{', t).start(); j = t.index('\n}\n', i)
    assert 'gfx_texture_cache_delete_range_c(' in t[i:j], f + ' drops its ranges'
s = open('port/src/port_switches.c').read()
assert re.search(r'\{ "hd_texture_keep_mb", 128, 128,\s+NULL \}', s), 'ini switch hd_texture_keep_mb (default 128)'
h = open('port/src/headless_stubs.c').read()
assert 'void gfx_texture_cache_delete_range_c(' in h, 'headless stub'
g = open('port/fast3d/gfx_pc.cpp').read()
assert 'gfx_async_pending_ranges.clear();' in g and 'gfx_texture_cache_delete_ranges_now(ranges);' in g, 'async path defers ranges, a clear subsumes them'
print('static checks PASS')
PY
OUTF="$OUT/cache_fn.inl" python3 - <<'PY'
import os
g = open('port/fast3d/gfx_pc.cpp').read()
d = 'static void gfx_texture_cache_delete_ranges_now(std::vector<std::pair<const uint8_t*, const uint8_t*>>& ranges) {'
i = g.index(d); j = g.index('/* v24: C entry', i)
open(os.environ['OUTF'], 'w').write(g[i:j])
PY
# BMPs: 24-bit, distinct patterns per number and context
python3 - "$OUT/root" <<'PY'
import os, struct, sys
root = sys.argv[1]
def bmp(path, w, h, seed):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    row = (w * 3 + 3) & ~3
    data = bytearray()
    for y in range(h):
        r = bytearray()
        for x in range(w):
            r += bytes(((x * 3 + seed * 17) & 255, (y * 5 + seed * 29) & 255, ((x ^ y) + seed * 41) & 255))
        r += b'\0' * (row - w * 3)
        data += r
    hdr = struct.pack('<2sIHHI', b'BM', 54 + len(data), 0, 0, 54) + struct.pack('<IiiHHIIiiII', 40, w, h, 1, 24, 0, len(data), 2835, 2835, 0, 0)
    open(path, 'wb').write(hdr + data)
B = root + '/Data/Textures/Base/t%05d.bmp'; O = root + '/Data/Textures/Options/t%05d.bmp'
for n in range(100, 112): bmp(B % n, 512, 512, n)
bmp(O % 105, 512, 512, 999)
bmp(B % 120, 500, 500, 120)
bmp(O % 130, 512, 512, 130)
bmp(B % 140, 960, 960, 140)
PY
echo "BMPs: $(ls "$OUT"/root/Data/Textures/*/ | grep -c bmp)"
CF="-m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -Wall -Wno-misleading-indentation -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -Wno-pointer-sign -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src"
for MODE in O0 O2 san; do
  case "$MODE" in
    san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;;
    *) FLAGS="-$MODE" ;;
  esac
  D="$OUT/$MODE"; mkdir -p "$D"
  cc $FLAGS $CF -c port/tools/tex_v24/test_tex.c -o "$D/test_tex.o" 2> "$D/warn.txt" || { cat "$D/warn.txt"; exit 1; }
  if grep -E "(port_textures.c|test_tex.c):[0-9]+:[0-9]+: warning" "$D/warn.txt"; then echo "FAIL: warnings"; exit 1; fi
  : > "$D/stubs.c"
  cc $FLAGS -m32 "$D/test_tex.o" "$D/stubs.c" -lm -o "$D/t" 2> "$D/link.log" || true
  grep -o "undefined reference to \`[^']*'" "$D/link.log" | sed "s/.*\`//; s/'$//" | sort -u > "$D/undef.txt" || true
  python3 - "$D/undef.txt" "$D/stubs.c" <<'PY'
import sys
names = open(sys.argv[1]).read().split()
with open(sys.argv[2], 'w') as o:
    o.write('#include <stdio.h>\n#include <stdlib.h>\n')
    for x in names:
        if x.startswith(('g_', 'ptr', 's_')):
            o.write('char %s[4096] __attribute__((aligned(16)));\n' % x)
        else:
            o.write('void %s(void){fprintf(stderr,"STUB %s called\\n");abort();}\n' % (x, x))
PY
  cc $FLAGS -m32 -c "$D/stubs.c" -o "$D/stubs.o"
  cc $FLAGS -m32 "$D/test_tex.o" "$D/stubs.o" -lm -o "$D/t"
  echo "== $MODE ($(wc -l < "$D/undef.txt") stubs: $(tr '\n' ' ' < "$D/undef.txt"))"
  for KEEP in 0 3 128; do
    L="$OUT/tex_${MODE}_$KEEP"
    ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 "$D/t" "$OUT/root" $KEEP > "$L.log" 2> "$L.err" || { grep -E "^FAIL" "$L.log"; tail -20 "$L.err"; echo "FAIL: $MODE keep $KEEP"; exit 1; }
    if grep -E "^FAIL|STUB|runtime error|AddressSanitizer|not HD" "$L.log" "$L.err"; then echo "FAIL: error lines ($MODE keep $KEEP)"; exit 1; fi
    echo "keep $KEEP MB: PASS lines $(grep -c '^PASS' "$L.log"); $(grep '^pass 2/3' "$L.log")"
    grep "^timing" "$L.err" | sed 's/^/  /'
    grep "^px" "$L.log" > "$L.px"
  done
  cmp "$OUT/tex_${MODE}_0.px" "$OUT/tex_${MODE}_128.px" && cmp "$OUT/tex_${MODE}_0.px" "$OUT/tex_${MODE}_3.px" || { echo "FAIL: pixels differ between budgets"; exit 1; }
  echo "pixels identical for keep 0 / 3 / 128 ($(wc -l < "$OUT/tex_${MODE}_0.px") uploads)"
  c++ $FLAGS -m32 -std=c++20 -Wall -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -I"$OUT" -Iinclude/ultra64 -Iport/fast3d -Iinclude -Iinclude/PR -Iport/include -Iport/src port/tools/tex_v24/test_cache.cpp -o "$D/c" 2> "$D/cwarn.txt" || { cat "$D/cwarn.txt"; exit 1; }
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$D/c" > "$OUT/cache_$MODE.log" 2>&1 || { cat "$OUT/cache_$MODE.log"; echo "FAIL: cache $MODE"; exit 1; }
  if grep -E "^FAIL|runtime error|AddressSanitizer" "$OUT/cache_$MODE.log"; then exit 1; fi
  echo "cache: PASS lines $(grep -c '^PASS' "$OUT/cache_$MODE.log")"
done
for KEEP in 0 3 128; do
  cmp "$OUT/tex_O0_$KEEP.log" "$OUT/tex_O2_$KEEP.log" || { echo "FAIL: O0 and O2 logs differ (keep $KEEP)"; exit 1; }
done
cmp "$OUT/cache_O0.log" "$OUT/cache_O2.log" || { echo "FAIL: cache O0/O2 differ"; exit 1; }
echo "O0 and O2 logs identical"
grep -E "^PASS (menu|range)" "$OUT/cache_O2.log"
grep -E "^PASS (keep|to Options|3 MB)" "$OUT/tex_O2_0.log" "$OUT/tex_O2_3.log" "$OUT/tex_O2_128.log" | sed 's/^[^:]*://'
echo "tex_v24 test.sh PASS"
