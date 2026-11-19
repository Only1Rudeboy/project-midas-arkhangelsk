#!/bin/sh
# death_v21_1: frame reads of every port-made animation through the real
# src/game/model.c (loadAnimationFrame .. process_02_position), offline.
# Usage: test.sh [outdir]
# 1) repro: the same harness against the v21 model.c (94f0c10) must crash
#    reading frame data at <port frames> | 0x80000000 (the Rudi crash).
# 2) fixed: O0 / O2 / ASan+UBSan, all PASS, logs identical.
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/death_v21_1}"
mkdir -p "$OUT"
CF="-m32 -ffloat-store -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0 -DREFRESH_NTSC -iquote src/game -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src"
ANIMS=$(ls port/src/port_anim_*.c | sort)
COMMON="port/tools/death_v21_1/test_deathread.c port/src/port_animext.c port/tools/anim_converter/b3_switch_test.c $ANIMS src/game/matrixmath.c src/game/quaternion.c src/game/math_asinfacosf.c src/game/math_asinacos.c src/game/math_atan2f.c port/src/model_audit.c"
LD="-no-pie -rdynamic -Wl,--gc-sections -lm"

build() { # $1 = model.c path, $2 = flags, $3 = exe
  : > "$3.stubs.c"
  cc $2 $CF $COMMON "$1" "$3.stubs.c" $LD -o "$3" 2> "$3.link.log" || true
  grep -o "undefined reference to \`[^']*'" "$3.link.log" | sed "s/.*\`//; s/'$//" | sort -u | python3 -c '
import sys
print("#include <stdlib.h>\n#include <stdio.h>")
for s in sys.stdin.read().split():
    if s.startswith(("D_", "g_", "ptr_", "s_")) or s.endswith(("_header","_entries","_details","Table","table")):
        print("char %s[65536] __attribute__((aligned(16)));" % s)
    else:
        print("void %s(void){fprintf(stderr,\"STUB %s called\\n\");abort();}" % (s, s))' > "$3.stubs.c"
  cc $2 $CF $COMMON "$1" "$3.stubs.c" $LD -o "$3" 2> "$3.link.log" || { grep -E "error|undefined" "$3.link.log" | head -20; echo "FAIL: build $3"; exit 1; }
}

# 1) reproduction on the v21 model.c
git show 94f0c10:src/game/model.c > "$OUT/model_v21.c"
build "$OUT/model_v21.c" "-O0 -g" "$OUT/repro_v21"
set +e
D21_REPRO=1 "$OUT/repro_v21" > "$OUT/repro_v21.log" 2>&1
rc=$?
set -e
if [ $rc -eq 0 ]; then echo "FAIL: v21 model.c did not crash (rc 0) - repro lost"; exit 1; fi
echo "== repro v21 model.c: rc=$rc (expected crash)"
grep -E "^REPRO|^SEGV" "$OUT/repro_v21.log" | tail -2
grep -q "modelAnimReadBitsAsU16Angle" "$OUT/repro_v21.log" || { echo "FAIL: repro did not fault in modelAnimReadBitsAsU16Angle"; exit 1; }
python3 - "$OUT/repro_v21.log" <<'PY' || { echo "FAIL: fault address is not the tagged frame pointer"; exit 1; }
import re, sys
t = open(sys.argv[1]).read()
tag = int(re.findall(r"tagged 0x([0-9a-f]+)", t)[-1], 16)
seg = int(re.search(r"SEGV READ 0x([0-9a-f]+)", t).group(1), 16)
print("repro: fault 0x%08x = frame data 0x%08x | 0x80000000" % (seg, tag & 0x7fffffff))
sys.exit(0 if seg == tag else 1)
PY

# 2) fixed model.c
for MODE in O0 O2 san; do
  case "$MODE" in san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;; *) FLAGS="-$MODE" ;; esac
  build src/game/model.c "$FLAGS" "$OUT/d21_$MODE"
  echo "== $MODE ($(grep -c abort "$OUT/d21_$MODE.stubs.c") abort stubs)"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$OUT/d21_$MODE" > "$OUT/d21_$MODE.log" 2>&1 || { tail -30 "$OUT/d21_$MODE.log"; echo "FAIL: run $MODE"; exit 1; }
  if grep -E "^FAIL|runtime error|STUB|AddressSanitizer" "$OUT/d21_$MODE.log"; then echo "FAIL: error lines in $MODE"; exit 1; fi
  tail -1 "$OUT/d21_$MODE.log"
done
cmp -s "$OUT/d21_O0.log" "$OUT/d21_O2.log" || { diff "$OUT/d21_O0.log" "$OUT/d21_O2.log" | head; echo "FAIL: O0/O2 differ"; exit 1; }
cmp -s "$OUT/d21_O0.log" "$OUT/d21_san.log" || { diff "$OUT/d21_O0.log" "$OUT/d21_san.log" | head; echo "FAIL: O0/ASan differ"; exit 1; }
grep "^INFO" "$OUT/d21_O0.log"
echo "O0, O2 and ASan logs identical"
echo "death_v21_1 test.sh PASS"
