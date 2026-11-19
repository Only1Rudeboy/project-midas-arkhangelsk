#!/bin/sh
# flood_v20: the Caverns pump hall flood, offline on the real level (no game, no SDL).
# Usage: test.sh <stock z64 ROM> [outdir]
# Builds test_flood.c (O0 / O2 / ASan+UBSan) against the real bg.c, stan.c,
# the production ROM converters and every Caverns room (rooms_cave.pack),
# and runs port_flood20.c through setup, trigger, rise, buoyancy, the
# no-way-down gate, drowning, guards, the surface and the console.
set -eu
cd "$(dirname "$0")/../../.."
OUT="${2:-/tmp/flood_v20_audit}"
mkdir -p "$OUT"
python3 port/tools/sight_v17/extract_levels.py "${1:?Supply stock ROM path}" "$OUT" cave:cave > "$OUT/rom_inputs.log"
CF="-m32 -ffloat-store -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0 -DREFRESH_NTSC -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src -I$OUT"
SRC="port/tools/flood_v20/test_flood.c src/game/bg.c src/game/matrixmath.c src/game/line_tri_intersect.c src/game/stan.c src/game/stanintersection.c src/game/initpathtablesomething.c src/game/loadobjectmodel.c src/game/math_atan2f.c src/game/math_asinfacosf.c src/game/math_asinacos.c port/src/romfile_stan.c port/src/romfile_bg.c port/src/romfile_setup.c"
LD="-Wl,--gc-sections -lm"
scale=$(grep -E "\{LEVELID_CAVERNS, " src/game/bg.c | awk -F, '{gsub(/ /,"",$4); print $4}')
vis=$(grep -E "\{LEVELID_CAVERNS, " src/game/bg.c | awk -F, '{gsub(/ /,"",$5); print $5}')
for MODE in O0 O2 san; do
  case "$MODE" in san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;; *) FLAGS="-$MODE" ;; esac
  : > "$OUT/stubs_$MODE.c"
  cc $FLAGS $CF $SRC "$OUT/stubs_$MODE.c" $LD -o "$OUT/f20_$MODE" 2> "$OUT/link_$MODE.log" || true
  grep -o "undefined reference to \`[^']*'" "$OUT/link_$MODE.log" | sed "s/.*\`//; s/'$//" | sort -u | python3 -c '
import sys
print("#include <stdlib.h>\n#include <stdio.h>")
for s in sys.stdin.read().split():
    if s.endswith(("_header","_entries","_details")) or s.startswith(("ai_","glist","D_")):
        print("char %s[4096] __attribute__((aligned(16)));" % s)
    else:
        print("void %s(void){fprintf(stderr,\"STUB %s called\\n\");abort();}" % (s, s))' > "$OUT/stubs_$MODE.c"
  cc $FLAGS $CF $SRC "$OUT/stubs_$MODE.c" $LD -o "$OUT/f20_$MODE" 2> "$OUT/link_$MODE.log" || { grep -E "error|undefined" "$OUT/link_$MODE.log" | head -20; echo "FAIL: build $MODE"; exit 1; }
  echo "== $MODE ($(grep -c abort "$OUT/stubs_$MODE.c") abort stubs)"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$OUT/f20_$MODE" "$OUT/Tbg_cave_all_p_stanZ.bin" "$OUT/bg_cave_all_p.bin" "$OUT/UsetupcaveZ.bin" "$OUT/rooms_cave.pack" \
      "$scale" "UsetupcaveZ" "Tbg_cave_all_p_stanZ" "bg/bg_cave_all_p.seg" "$vis" > "$OUT/f20_$MODE.log" 2>&1 || { tail -30 "$OUT/f20_$MODE.log"; echo "FAIL: run $MODE"; exit 1; }
  if grep -E "^FAIL|runtime error|STUB" "$OUT/f20_$MODE.log"; then echo "FAIL: error lines in $MODE"; exit 1; fi
  grep -c "^PASS" "$OUT/f20_$MODE.log" | sed "s/^/[$MODE] PASS lines: /"
done
cmp -s "$OUT/f20_O0.log" "$OUT/f20_O2.log" || { diff "$OUT/f20_O0.log" "$OUT/f20_O2.log" | head; echo "FAIL: O0/O2 differ"; exit 1; }
cmp -s "$OUT/f20_O0.log" "$OUT/f20_san.log" || { diff "$OUT/f20_O0.log" "$OUT/f20_san.log" | head; echo "FAIL: O0/ASan differ"; exit 1; }
grep "^PASS" "$OUT/f20_O0.log"
echo "O0, O2 and ASan logs identical"
echo "flood_v20 test.sh PASS"
