#!/bin/sh
# v27.4 PORTMAX 255: the designer's real-ROM harness (copy) plus the limit cases - a Bunker 3
# portal set up to the new PORTMAX goes live, one above fails closed (port_bunker3.c check
# unchanged). Needs the extracted ROM inputs of port/tools/bunker3/test.sh in $1.
set -eu
cd "$(dirname "$0")/../../.."
IN="${1:?designer test.sh OUT dir (extracted ROM inputs)}"
OUT="${2:-/workspace/ge/bunker3_v27_4_test/portmax}"
mkdir -p "$OUT"
for MODE in O0 O2 san; do
  case "$MODE" in san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;; *) FLAGS="-$MODE" ;; esac
  cc $FLAGS -m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration \
    -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/tools/bunker3/harness \
    port/tools/bunker3_v27_4/test_runtime_portmax.c src/game/stan.c src/game/stanintersection.c src/game/line_tri_intersect.c src/game/initpathtablesomething.c src/game/initpathtablelinks.c src/game/padhalllv.c src/game/loadobjectmodel.c src/game/math_atan2f.c src/game/math_asinfacosf.c src/game/math_asinacos.c port/src/romfile_stan.c port/src/romfile_bg.c port/src/romfile_setup.c \
    -Wl,--gc-sections -lm -o "$OUT/portmax_$MODE"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 timeout 600 "$OUT/portmax_$MODE" "$IN/Tbg_sevb_all_p_stanZ.bin" "$IN/bg_sevb_all_p.bin" "$IN/UsetupsevbZ.bin" "$IN/rooms_sevb.pack" > "$OUT/portmax_$MODE.log" 2>&1 || { tail -30 "$OUT/portmax_$MODE.log"; exit 1; }
  if awk '/EXPECTED-ERRORS-BEGIN/{x=1} !x{print} /EXPECTED-ERRORS-END/{x=0}' "$OUT/portmax_$MODE.log" | grep -E "FAIL|runtime error|rejected|mismatch|not as expected|stopped"; then echo "FAIL: error lines in $MODE log"; exit 1; fi
  echo "== $MODE"; grep -E "^PORTMAX|^PASS (flag 0|portals|fail-closed)|^ALL" "$OUT/portmax_$MODE.log"
done
echo "bunker3_v27_4 test_portmax.sh PASS"
