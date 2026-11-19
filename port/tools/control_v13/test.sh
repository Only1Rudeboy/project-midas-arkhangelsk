#!/bin/sh
# control_v13 = control_v13 generator (v12 geometry + 3D fans in a matrix tail, checked-in header must reproduce)
# + all v7-v12 runtime tests + v13 fan tests. Supersedes control_v12 test.sh.
# Offline only: no game/SDL. Supply legally obtained z64 ROM as first argument.
set -eu
cd "$(dirname "$0")/../../.."
ROM="${1:?Supply stock ROM path}"
OUT="${2:-/tmp/control_v13_audit}"
mkdir -p "$OUT"
python3 port/tools/control_v13/extract_rom.py "$ROM" "$OUT" > "$OUT/rom_inputs.log"
# room-85 input streams of the generator must be byte-identical to the ROM's room 85
python3 - "$OUT/bg_arec_all_p.bin" <<'PY'
import sys, zlib
from pathlib import Path
rom = Path(sys.argv[1]).read_bytes()
here = Path('port/tools/control_v13')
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
# v12 point 1 (sounds): sfx.ctl straight from the ROM (romseg_list.h: 0x2EBDE0, 0x5BC0)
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
CP13_GEO_PKL="$OUT/cv13_geo.pkl" python3 port/tools/control_v13/generate.py > "$OUT/generate.log"
H1=$(sha256sum port/src/port_controlpatch_geo.h | cut -d' ' -f1)
[ "$H0" = "$H1" ] || { echo "FAIL: generator output differs from the checked-in header"; exit 1; }
echo "generated header reproducible: $H1"
CP13_GEO_PKL="$OUT/cv13_geo.pkl" python3 port/tools/control_v13/fangeom.py > "$OUT/fangeom.log" || { cat "$OUT/fangeom.log"; echo "FAIL: fan geometry"; exit 1; }
cat "$OUT/fangeom.log"
for MODE in O0 O2 san; do
  case "$MODE" in
    san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;;
    *) FLAGS="-$MODE" ;;
  esac
  cc $FLAGS -m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration \
    -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB \
    -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include \
    port/tools/control_v13/test_runtime.c src/game/stan.c src/game/stanintersection.c src/game/line_tri_intersect.c src/game/initpathtablesomething.c src/game/loadobjectmodel.c src/game/math_atan2f.c src/game/math_asinfacosf.c src/game/math_asinacos.c port/src/romfile_stan.c port/src/romfile_bg.c port/src/romfile_setup.c \
    -Wl,--gc-sections -lm -o "$OUT/control_v13_$MODE"
  echo "== $MODE"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$OUT/control_v13_$MODE" "$OUT/Tbg_arec_all_p_stanZ.bin" "$OUT/bg_arec_all_p.bin" "$OUT/UsetupcontrolZ.bin" "$OUT/sfx.ctl" > "$OUT/control_v13_$MODE.log" 2>&1 || { cat "$OUT/control_v13_$MODE.log"; exit 1; }
  if awk '/EXPECTED-ERRORS-BEGIN/{x=1} !x{print} /EXPECTED-ERRORS-END/{x=0}' "$OUT/control_v13_$MODE.log" | grep -E "EXCEPTION|FAIL|no floor|runtime error|rejected|mismatch"; then echo "FAIL: error lines in $MODE log"; exit 1; fi
  grep -c "EXPECTED-ERRORS-END" "$OUT/control_v13_$MODE.log" | grep -qx 4 || { echo "FAIL: fail-closed blocks missing (stan/BG + v9 runtime + v12 sound + v13 fans)"; exit 1; }
  grep -E "^(PASS|ALL|  )" "$OUT/control_v13_$MODE.log" | head -200
done
echo "control_v13 test.sh PASS"
