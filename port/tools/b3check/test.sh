#!/bin/sh
# Bunker 3 self-check tests: core unit test (host), engine glue harness (off + on) at O0 / O2 / ASan+UBSan,
# JSON checks on the glue run's output (summary.json, stops.jsonl), then the strict mingw/-m32 -Werror gate.
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/workspace/ge/b3_selftest_build/test}"
rm -rf "$OUT"; mkdir -p "$OUT"
gcc -O2 -Wall -Wextra -Werror -DB3C_HOST_TEST port/tools/b3check/test_b3check.c port/src/port_b3check_core.c -lm -o "$OUT/core"
"$OUT/core"
gcc -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -DB3C_HOST_TEST port/tools/b3check/test_b3check.c port/src/port_b3check_core.c -lm -o "$OUT/core_san"
"$OUT/core_san" > /dev/null
CF="-m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -DBUGFIX_R0 -DREFRESH_NTSC -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src"
SRC="port/tools/b3check/test_b3check_glue.c port/src/port_b3check.c port/src/port_b3check_core.c port/src/port_b3check_sys.c"
for MODE in O0 O2 san; do
  case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
  cc $F $CF $SRC -lm -lpthread -o "$OUT/glue_$MODE"
  for M in off on crash; do
    D="$OUT/run_${MODE}_$M"; mkdir -p "$D"
    ASAN_OPTIONS=detect_leaks=0 "$OUT/glue_$MODE" $M "$D" > "$OUT/glue_${MODE}_$M.log" 2>&1 || { cat "$OUT/glue_${MODE}_$M.log"; echo "FAIL: glue $MODE $M"; exit 1; }
    grep -v -E 'output: |^b3check: done:' "$OUT/glue_${MODE}_$M.log" > "$OUT/glue_${MODE}_$M.cmp"
  done
  [ -z "$(ls -A "$OUT/run_${MODE}_off")" ] || { echo "FAIL: off run created files"; ls -R "$OUT/run_${MODE}_off"; exit 1; }
done
for M in off on crash; do cmp "$OUT/glue_O0_$M.cmp" "$OUT/glue_O2_$M.cmp"; cmp "$OUT/glue_O0_$M.cmp" "$OUT/glue_san_$M.cmp"; done
cat "$OUT/glue_O0_off.log" "$OUT/glue_O0_on.log"
python3 port/tools/b3check/check_output.py "$OUT/run_O0_on"
python3 port/tools/b3check/check_output.py --crash "$OUT/run_O0_crash"
sh port/tools/b3check/gate.sh
echo "b3check test.sh PASS"
