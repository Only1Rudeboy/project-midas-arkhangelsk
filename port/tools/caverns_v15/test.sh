#!/bin/sh
# caverns_v15: the extra Caverns 007 soldier, offline (no game, no SDL).
# Usage: test.sh <stock z64 ROM> [outdir]   (or CV15_INPUTS=<dir with extracted inputs>)
# O0 / O2 / ASan+UBSan builds of test_caverns.c against the real bg.c, chrprop.c,
# propobj.c, gun.c and the production ROM converters.
set -eu
cd "$(dirname "$0")/../../.."
OUT="${2:-/tmp/caverns_v15_audit}"
mkdir -p "$OUT"
if [ -n "${CV15_INPUTS:-}" ]; then IN="$CV15_INPUTS"; else
  IN="$OUT"; python3 port/tools/control_v14/extract_rom.py "${1:?Supply stock ROM path}" "$OUT" > "$OUT/rom_inputs.log"; fi
for f in Tbg_cave_all_p_stanZ.bin bg_cave_all_p.bin UsetupcaveZ.bin rooms_cave.pack; do [ -f "$IN/$f" ] || { echo "FAIL: input $IN/$f missing"; exit 1; }; done
CF="-m32 -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0 -DREFRESH_NTSC -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src"
SRC="port/tools/caverns_v15/test_caverns.c src/game/bg.c src/game/chrprop.c src/game/propobj.c src/game/gun.c src/game/matrixmath.c src/game/line_tri_intersect.c src/game/lightfixture.c src/game/stan.c src/game/stanintersection.c src/game/initpathtablesomething.c src/game/loadobjectmodel.c src/game/math_atan2f.c src/game/math_asinfacosf.c src/game/math_asinacos.c port/src/romfile_stan.c port/src/romfile_bg.c port/src/romfile_setup.c"
LD="-Wl,--gc-sections -Wl,--wrap=chrobjGetBboxFromObjectRecord -Wl,--wrap=chrobjMaybeDetonateObjectIfFlags -Wl,--wrap=roomGetProps -Wl,--wrap=modelGetNodeRwData -Wl,--wrap=sub_GAME_7F04DD68 -lm"
# v17: the hasHead values the harness mirrors (5th field of assets/obseg/chr/<body>/chrModelFileRecord.inc.c)
for b in natalya:1 boris:1 snowguard:1 camguard:0; do
  n=${b%%:*}; want=${b##*:}
  got=$(grep -v '^ *//' "assets/obseg/chr/$n/chrModelFileRecord.inc.c" | tr -d ' \n' | awk -F, '{print $6}'); got=$(printf '%d' "$got")
  [ "$got" = "$want" ] || { echo "FAIL: $n hasHead $got, harness assumes $want"; exit 1; }
done
echo "PASS v17 harness hasHead table matches the assets (natalya, boris, snowguard = 1, camguard = 0)"
for MODE in O0 O2 san; do
  case "$MODE" in san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;; *) FLAGS="-$MODE" ;; esac
  # game symbols the kept code references but the test never reaches: stubs that abort (data: zeroed blocks)
  : > "$OUT/stubs_$MODE.c"
  cc $FLAGS $CF $SRC "$OUT/stubs_$MODE.c" $LD -o "$OUT/cv15_$MODE" 2> "$OUT/link_$MODE.log" || true
  grep -o "undefined reference to \`[^']*'" "$OUT/link_$MODE.log" | sed "s/.*\`//; s/'$//" | sort -u | python3 -c '
import sys
print("#include <stdlib.h>\n#include <stdio.h>")
for s in sys.stdin.read().split():
    if s.endswith(("_header","_entries","_details")) or s in ("skeleton_door","skeleton_console_one_screen","skeleton_console_four_screen","g_PortFramesPumped","g_FogSkyIsEnabled","cartridge_header","cartblue_header"):
        print("char %s[4096] __attribute__((aligned(16)));" % s)
    else:
        print("void %s(void){fprintf(stderr,\"STUB %s called\\n\");abort();}" % (s, s))' > "$OUT/stubs_$MODE.c"
  cc $FLAGS $CF $SRC "$OUT/stubs_$MODE.c" $LD -o "$OUT/cv15_$MODE" 2> "$OUT/link_$MODE.log" || { grep -E "error|undefined" "$OUT/link_$MODE.log" | head -20; echo "FAIL: build $MODE"; exit 1; }
  echo "== $MODE ($(grep -c abort "$OUT/stubs_$MODE.c") abort stubs)"
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$OUT/cv15_$MODE" "$IN/Tbg_cave_all_p_stanZ.bin" "$IN/bg_cave_all_p.bin" "$IN/UsetupcaveZ.bin" "$IN/rooms_cave.pack" > "$OUT/cv15_$MODE.log" 2>&1 || { tail -30 "$OUT/cv15_$MODE.log"; echo "FAIL: run $MODE"; exit 1; }
  if awk '/EXPECTED-ERRORS-BEGIN/{x=1} !x{print} /EXPECTED-ERRORS-END/{x=0}' "$OUT/cv15_$MODE.log" | grep -E "FAIL|runtime error|PENETRATION|MISMATCH|no soldier|not traceable"; then echo "FAIL: error lines in $MODE log"; exit 1; fi
  grep -c '^PASS' "$OUT/cv15_$MODE.log" | sed 's/^/PASS lines: /'
  grep -E "^PASS (setup|sight|shots|reproduced|fixed|walls|gun-hand|object|fail)|^ALL" "$OUT/cv15_$MODE.log"
done
if [ -n "${CV15_SURVEY:-}" ]; then   # thorough analysis: every free pad of room 16, forked in parallel (O2)
  "$OUT/cv15_O2" "$IN/Tbg_cave_all_p_stanZ.bin" "$IN/bg_cave_all_p.bin" "$IN/UsetupcaveZ.bin" "$IN/rooms_cave.pack" survey "$(nproc)" > "$OUT/survey.log" 2>&1 || { grep -E "PENETRATION|MISMATCH|refused|failed" "$OUT/survey.log"; echo "FAIL: survey"; exit 1; }
  grep -E "^SURVEY (pad 240 pos|done)" "$OUT/survey.log"
fi
echo "caverns_v15 test.sh PASS"
