#!/bin/sh
# control_v12 sound = control_v11 runtime suite (unchanged) + v12 hatch/lift sound tests (mock sound player with
# the engine's back-pointer/dispose contract, real ROM sfx bank entries). Also reruns the v9/v10/v11 suites.
# Offline only: no game/SDL. Supply legally obtained z64 ROM as first argument.
set -eu
cd "$(dirname "$0")/../../.."
ROM="${1:?Supply stock ROM path}"
OUT="${2:-/tmp/control_v12_sound_audit}"
PRIOR="${PRIOR:-1}"
mkdir -p "$OUT"
python3 port/tools/control_v9/extract_rom.py "$ROM" "$OUT" > "$OUT/rom_inputs.log"
# sfx.ctl straight from the ROM (romseg_list.h: 0x2EBDE0, 0x5BC0)
python3 - "$ROM" "$OUT/sfx.ctl" <<'PY'
import sys
d = open(sys.argv[1], 'rb').read()
assert d[:4] == b'\x80\x37\x12\x40', 'z64 ROM expected'
c = d[0x2EBDE0:0x2EBDE0 + 0x5BC0]
assert c[:2] == b'B1', 'sfx.ctl header'
open(sys.argv[2], 'wb').write(c)
print('sfx.ctl from ROM: %d bytes' % len(c))
PY
H0=$(sha256sum port/src/port_controlpatch_geo.h | cut -d' ' -f1)
python3 port/tools/control_v9/generate.py > "$OUT/generate.log"
H1=$(sha256sum port/src/port_controlpatch_geo.h | cut -d' ' -f1)
[ "$H0" = "$H1" ] || { echo "FAIL: generator output differs from the checked-in header"; exit 1; }
echo "generated header reproducible: $H1"
for MODE in O0 O2 san; do
  case "$MODE" in
    san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;;
    *) FLAGS="-$MODE" ;;
  esac
  cc $FLAGS -m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration \
    -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB \
    -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include \
    port/tools/control_v12_sound/test_runtime.c src/game/stan.c src/game/stanintersection.c src/game/line_tri_intersect.c src/game/initpathtablesomething.c src/game/loadobjectmodel.c port/src/romfile_stan.c port/src/romfile_bg.c port/src/romfile_setup.c \
    -Wl,--gc-sections -lm -o "$OUT/control_v12s_$MODE"
  echo "== $MODE"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$OUT/control_v12s_$MODE" "$OUT/Tbg_arec_all_p_stanZ.bin" "$OUT/bg_arec_all_p.bin" "$OUT/UsetupcontrolZ.bin" "$OUT/sfx.ctl" > "$OUT/control_v12s_$MODE.log" 2>&1 || { cat "$OUT/control_v12s_$MODE.log"; exit 1; }
  if awk '/EXPECTED-ERRORS-BEGIN/{x=1} !x{print} /EXPECTED-ERRORS-END/{x=0}' "$OUT/control_v12s_$MODE.log" | grep -E "EXCEPTION|FAIL|no floor|runtime error|rejected|mismatch"; then echo "FAIL: error lines in $MODE log"; exit 1; fi
  grep -c "EXPECTED-ERRORS-END" "$OUT/control_v12s_$MODE.log" | grep -qx 3 || { echo "FAIL: fail-closed blocks missing (stan/BG + v9 runtime + v12 sound)"; exit 1; }
  echo "$(grep -c '^PASS' "$OUT/control_v12s_$MODE.log") PASS lines"
  grep -E "^(PASS v12|v12 run|ALL)" "$OUT/control_v12s_$MODE.log"
done
if [ "$PRIOR" = 1 ]; then
  for V in 9 10 11; do
    sh port/tools/control_v$V/test.sh "$ROM" "$OUT/prior_v$V" > "$OUT/prior_v$V.log" 2>&1 || { tail -20 "$OUT/prior_v$V.log"; echo "FAIL: control_v$V suite"; exit 1; }
    tail -1 "$OUT/prior_v$V.log"
  done
fi
echo "control_v12 sound test.sh PASS"
