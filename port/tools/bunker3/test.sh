#!/bin/sh
# Bunker 3 offline real-ROM regression (no game, no SDL). Supply a legally obtained z64 ROM.
set -eu
cd "$(dirname "$0")/../../.."
ROM="${1:?Supply stock ROM path}"
OUT="${2:-/tmp/bunker3_audit}"
mkdir -p "$OUT"
python3 port/tools/bunker3/extract_rom.py "$ROM" "$OUT" > "$OUT/rom_inputs.log"
# the stock setup the generator reads (sevb_setup.json) must be what the production converter makes of this ROM
cc -O0 -m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration \
  -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include \
  port/tools/bunker3/harness/dump_setup.c src/game/loadobjectmodel.c port/src/romfile_setup.c -Wl,--gc-sections -o "$OUT/dump_setup"
"$OUT/dump_setup" "$OUT/UsetupsevbZ.bin" > "$OUT/sevb_setup.json"
python3 -c "import json,sys; a=json.load(open(sys.argv[1])); b=json.load(open(sys.argv[2])); sys.exit(0 if a==b else 1)" "$OUT/sevb_setup.json" port/tools/bunker3/sevb_setup.json \
  || { echo "FAIL: ROM setup dump differs from port/tools/bunker3/sevb_setup.json"; exit 1; }
echo "ROM setup dump matches sevb_setup.json"
H0=$(sha256sum port/src/port_bunker3_geo.h | cut -d' ' -f1)
(cd port/tools/bunker3 && python3 build.py > "$OUT/build.log" && python3 setupgen.py > "$OUT/setupgen.log" && python3 emit.py > "$OUT/emit.log" && python3 checks.py > "$OUT/checks.log") || { tail -20 "$OUT/checks.log"; exit 1; }
H1=$(sha256sum port/src/port_bunker3_geo.h | cut -d' ' -f1)
[ "$H0" = "$H1" ] || { echo "FAIL: generator output differs from the checked-in header"; exit 1; }
echo "generated header reproducible: $H1"
tail -1 "$OUT/checks.log"
grep -q "^FAILS: 0" "$OUT/checks.log"
port/tools/bunker3/compile_check.sh
for MODE in O0 O2 san; do
  case "$MODE" in
    san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;;
    *) FLAGS="-$MODE" ;;
  esac
  cc $FLAGS -m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration \
    -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB \
    -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include \
    port/tools/bunker3/harness/test_runtime.c src/game/stan.c src/game/stanintersection.c src/game/line_tri_intersect.c src/game/initpathtablesomething.c src/game/initpathtablelinks.c src/game/padhalllv.c src/game/loadobjectmodel.c src/game/math_atan2f.c src/game/math_asinfacosf.c src/game/math_asinacos.c port/src/romfile_stan.c port/src/romfile_bg.c port/src/romfile_setup.c \
    -Wl,--gc-sections -lm -o "$OUT/bunker3_$MODE"
  echo "== $MODE"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 timeout 600 "$OUT/bunker3_$MODE" "$OUT/Tbg_sevb_all_p_stanZ.bin" "$OUT/bg_sevb_all_p.bin" "$OUT/UsetupsevbZ.bin" "$OUT/rooms_sevb.pack" > "$OUT/bunker3_$MODE.log" 2>&1 || { tail -30 "$OUT/bunker3_$MODE.log"; exit 1; }
  if awk '/EXPECTED-ERRORS-BEGIN/{x=1} !x{print} /EXPECTED-ERRORS-END/{x=0}' "$OUT/bunker3_$MODE.log" | grep -E "FAIL|runtime error|rejected|mismatch|not as expected|stopped"; then echo "FAIL: error lines in $MODE log"; exit 1; fi
  grep -c '^PASS' "$OUT/bunker3_$MODE.log" | sed 's/^/PASS lines: /'
  grep -E "^ALL" "$OUT/bunker3_$MODE.log"
done
echo "bunker3 test.sh PASS"
