#!/bin/sh
# control_v14 = all v7-v13 checks (generator reproducibility, fan geometry, every
# runtime test) + v14 part A (ventilation units, objective, warnings, air),
# part B (every stock roof gun: match, 3D sight/shots with 0 wall penetration,
# barrel range, wreck, fail closed) + part C (HQ Mode switch, legacy ini).
# Offline only: no game/SDL. Supply a legally obtained z64 ROM as first argument.
# CV14_SENTRY_CHECK=0 skips the (about 1 h) re-generation check of the sentry header.
set -eu
cd "$(dirname "$0")/../../.."
ROM="${1:?Supply stock ROM path}"
OUT="${2:-/tmp/control_v14_audit}"
mkdir -p "$OUT"
python3 port/tools/control_v14/extract_rom.py "$ROM" "$OUT" > "$OUT/rom_inputs.log"
python3 port/tools/control_v13/extract_rom.py "$ROM" "$OUT/v13" > "$OUT/rom_inputs_v13.log"
cmp "$OUT/bg_arec_all_p.bin" "$OUT/v13/bg_arec_all_p.bin" && cmp "$OUT/UsetupcontrolZ.bin" "$OUT/v13/UsetupcontrolZ.bin" && cmp "$OUT/Tbg_arec_all_p_stanZ.bin" "$OUT/v13/Tbg_arec_all_p_stanZ.bin"
echo "v13 and v14 ROM extraction agree"
# v13: room-85 input streams of the generator byte-identical to the ROM's room 85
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
                if zlib.decompressobj(-15).decompress(rom[i+2:i+2+len(want)*2+64])[:len(want)] == want: found = True; break
            except zlib.error: pass
    assert found, name + ' not found in ROM BG'
    print('ROM room 85 stream matches:', name)
PY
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
[ "$H0" = "$H1" ] || { echo "FAIL: v13 generator output differs from the checked-in header"; exit 1; }
echo "v13 generated header reproducible: $H1"
CP13_GEO_PKL="$OUT/cv13_geo.pkl" python3 port/tools/control_v13/fangeom.py > "$OUT/fangeom.log" || { cat "$OUT/fangeom.log"; echo "FAIL: fan geometry"; exit 1; }
tail -3 "$OUT/fangeom.log"
# v14 part B: the sentry table must come out of the unmodified ROM again
if [ "${CV14_SENTRY_CHECK:-1}" != 0 ]; then
  (cd port/tools/control_v14 && python3 sentries.py "$OUT" --check) > "$OUT/sentries.log" 2>&1 || { cat "$OUT/sentries.log"; echo "FAIL: sentry header"; exit 1; }
  tail -9 "$OUT/sentries.log"
else
  echo "sentry header re-generation skipped (CV14_SENTRY_CHECK=0)"
fi
# v14 part C: one accessor for every HD path
if grep -n 'GE_TRAINV3TEX\|"train_textures"' port/src/*.c src/game/*.c | grep -v 'port/src/port_hqmode.c\|port/src/port_switches.c\|port/src/port_options.c' | grep -v '^\S*:\s*[0-9]*:\s*\(/\*\|\*\)' | grep 'getenv\|portSwitch('; then
  echo "FAIL: an HD path bypasses portHqMode()"; exit 1; fi
echo "HQ Mode: every HD path asks portHqMode()"
cc -O2 -Wall -D_LANGUAGE_C -idirafter include port/tools/control_v14/test_hqmode.c -o "$OUT/test_hqmode"
"$OUT/test_hqmode" > "$OUT/test_hqmode.log" 2>&1 || { cat "$OUT/test_hqmode.log"; exit 1; }
grep -c '^PASS' "$OUT/test_hqmode.log" | sed 's/^/HQ Mode checks PASS: /'
tail -1 "$OUT/test_hqmode.log"
for MODE in O0 O2 san; do
  case "$MODE" in
    san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;;
    *) FLAGS="-$MODE" ;;
  esac
  cc $FLAGS -m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration \
    -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB \
    -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include \
    port/tools/control_v14/test_runtime.c src/game/stan.c src/game/stanintersection.c src/game/line_tri_intersect.c src/game/initpathtablesomething.c src/game/loadobjectmodel.c src/game/math_atan2f.c src/game/math_asinfacosf.c src/game/math_asinacos.c port/src/romfile_stan.c port/src/romfile_bg.c port/src/romfile_setup.c \
    -Wl,--gc-sections -lm -o "$OUT/control_v14_$MODE"
  echo "== $MODE"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$OUT/control_v14_$MODE" "$OUT/Tbg_arec_all_p_stanZ.bin" "$OUT/bg_arec_all_p.bin" "$OUT/UsetupcontrolZ.bin" "$OUT/sfx.ctl" "$OUT/rooms_arec.pack" > "$OUT/control_v14_$MODE.log" 2>&1 || { tail -40 "$OUT/control_v14_$MODE.log"; exit 1; }
  if awk '/EXPECTED-ERRORS-BEGIN/{x=1} !x{print} /EXPECTED-ERRORS-END/{x=0}' "$OUT/control_v14_$MODE.log" | grep -E "EXCEPTION|FAIL|no floor|runtime error|rejected|mismatch|PENETRATION"; then echo "FAIL: error lines in $MODE log"; exit 1; fi
  grep -c "EXPECTED-ERRORS-END" "$OUT/control_v14_$MODE.log" | grep -qx 5 || { echo "FAIL: fail-closed blocks missing (stan/BG + v9 runtime + v12 sound + v13 fans + v14 sentries)"; exit 1; }
  # room-93 coverage must not drop below the v13 baseline
  python3 - "$OUT/control_v14_$MODE.log" <<'PY'
import re, sys
t = open(sys.argv[1], encoding='latin-1').read()
st = int(re.search(r'standing, eye 160\): 2312 spots, .*?v10 sees (\d+)', t).group(1))
cr = int(re.search(r'crouched, eye 60\): 2312 spots, .*?v10 sees (\d+)', t).group(1))
d85 = int(re.search(r'v11 door open: room 85 spots seen (\d+)', t).group(1))
assert st >= 1698 and cr >= 1590 and d85 >= 161, (st, cr, d85)
print('room-93 coverage: standing %d/2312 (>= 1698), crouched %d/2312 (>= 1590), room 85 door open %d (>= 161)' % (st, cr, d85))
PY
  grep -c '^PASS' "$OUT/control_v14_$MODE.log" | sed 's/^/PASS lines: /'
  grep -E "^PASS (v14|sentr|ROM room)|^ALL" "$OUT/control_v14_$MODE.log"
done
echo "control_v14 test.sh PASS"
