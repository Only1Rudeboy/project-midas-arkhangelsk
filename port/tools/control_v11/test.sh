#!/bin/sh
# control_v11 = control_v9 geometry/generator (unchanged) + v10 roof-gun sight + v11 roof-gun shot tests.
# Offline only: no game/SDL. Supply legally obtained z64 ROM as first argument.
set -eu
cd "$(dirname "$0")/../../.."
ROM="${1:?Supply stock ROM path}"
OUT="${2:-/tmp/control_v11_audit}"
mkdir -p "$OUT"
python3 port/tools/control_v9/extract_rom.py "$ROM" "$OUT" > "$OUT/rom_inputs.log"
# room-85 input streams of the generator must be byte-identical to the ROM's room 85
python3 - "$OUT/bg_arec_all_p.bin" <<'PY'
import sys, zlib
from pathlib import Path
rom = Path(sys.argv[1]).read_bytes()
here = Path('port/tools/control_v9')
for name in ('point_table_binary_85.bin', 'pri_mapping_binary_85.bin'):
    want = (here/name).read_bytes(); found = False
    for i in range(len(rom) - 2):
        if rom[i] == 0x11 and rom[i+1] == 0x72:
            try:
                if zlib.decompressobj(-15).decompress(rom[i+2:i+2+len(want)*2+64]) [:len(want)] == want: found = True; break
            except zlib.error: pass
    assert found, name + ' not found in ROM BG'
    print('ROM room 85 stream matches:', name)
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
    port/tools/control_v11/test_runtime.c src/game/stan.c src/game/stanintersection.c src/game/line_tri_intersect.c src/game/initpathtablesomething.c src/game/loadobjectmodel.c port/src/romfile_stan.c port/src/romfile_bg.c port/src/romfile_setup.c \
    -Wl,--gc-sections -lm -o "$OUT/control_v11_$MODE"
  echo "== $MODE"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$OUT/control_v11_$MODE" "$OUT/Tbg_arec_all_p_stanZ.bin" "$OUT/bg_arec_all_p.bin" "$OUT/UsetupcontrolZ.bin" > "$OUT/control_v11_$MODE.log" 2>&1 || { cat "$OUT/control_v11_$MODE.log"; exit 1; }
  if awk '/EXPECTED-ERRORS-BEGIN/{x=1} !x{print} /EXPECTED-ERRORS-END/{x=0}' "$OUT/control_v11_$MODE.log" | grep -E "EXCEPTION|FAIL|no floor|runtime error|rejected|mismatch"; then echo "FAIL: error lines in $MODE log"; exit 1; fi
  grep -c "EXPECTED-ERRORS-END" "$OUT/control_v11_$MODE.log" | grep -qx 2 || { echo "FAIL: fail-closed blocks missing (stan/BG + v9 runtime)"; exit 1; }
  grep -E "^(PASS|ALL|  )" "$OUT/control_v11_$MODE.log" | head -140
done
echo "control_v11 test.sh PASS"
