#!/bin/sh
# egg_v19: the Control lift -> Jungle easter egg (port_egg19.c), offline (no game, no SDL).
# Usage: test.sh <stock z64 ROM> [outdir]
# Builds test_egg.c (O0 / O2 / ASan+UBSan) against the real stan.c, bg.c,
# initpathtablesomething.c, loadobjectmodel.c and the production ROM converters;
# runs Control (the ride) and Jungle (the egg run). Logs O0 = O2.
set -eu
cd "$(dirname "$0")/../../.."
OUT="${2:-/tmp/egg_v19_audit}"
mkdir -p "$OUT"
LEVELS="Control:LEVELID_CONTROL:arec:control Jungle:LEVELID_JUNGLE:jun:jun"
python3 port/tools/sight_v17/extract_levels.py "${1:?Supply stock ROM path}" "$OUT" arec:control jun:jun > "$OUT/rom_inputs.log"
# front.c's mission table (stage ids by enum name, header rows keep their preset)
python3 - "$OUT/missions.h" <<'PY'
import re,sys
src=open("src/game/front.c").read()
blk=src[src.index("struct mission_folder_setup mission_folder_setup_entries[] = {"):]
blk=blk[:blk.index("\n};")]
rows=[]
for line in blk.split("\n"):
    line=line.strip()
    if not line.startswith("{"): continue
    m=re.search(r'\b(LEVELID_\w+)\b',line)
    preset=0 if line.startswith("{NULL") else 1
    rows.append("{0,%d,0,%s,0,0,0,0}"%(preset,m.group(1)))
open(sys.argv[1],"w").write("struct mission_folder_setup mission_folder_setup_entries[]={%s};\n"%",\n".join(rows))
print("missions: %d rows"%len(rows))
PY
CF="-m32 -ffloat-store -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0 -DREFRESH_NTSC -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src -I$OUT"
SRC="port/tools/egg_v19/test_egg.c src/game/bg.c src/game/stan.c src/game/initpathtablesomething.c src/game/loadobjectmodel.c src/game/matrixmath.c src/game/math_atan2f.c src/game/math_asinfacosf.c src/game/math_asinacos.c port/src/romfile_stan.c port/src/romfile_bg.c port/src/romfile_setup.c"
LD="-Wl,--gc-sections -lm"
for MODE in O0 O2 san; do
  case "$MODE" in san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;; *) FLAGS="-$MODE" ;; esac
  : > "$OUT/stubs_$MODE.c"
  cc $FLAGS $CF $SRC "$OUT/stubs_$MODE.c" $LD -o "$OUT/e19_$MODE" 2> "$OUT/link_$MODE.log" || true
  grep -o "undefined reference to \`[^']*'" "$OUT/link_$MODE.log" | sed "s/.*\`//; s/'$//" | sort -u | python3 -c '
import sys
print("#include <stdlib.h>\n#include <stdio.h>")
for s in sys.stdin.read().split():
    if s.endswith(("_header","_entries","_details")) or s.startswith(("ai_","glist","D_")):
        print("char %s[4096] __attribute__((aligned(16)));" % s)
    else:
        print("void %s(void){fprintf(stderr,\"STUB %s called\\n\");abort();}" % (s, s))' > "$OUT/stubs_$MODE.c"
  cc $FLAGS $CF $SRC "$OUT/stubs_$MODE.c" $LD -o "$OUT/e19_$MODE" 2> "$OUT/link_$MODE.log" || { grep -E "error|undefined" "$OUT/link_$MODE.log" | head -20; echo "FAIL: build $MODE"; exit 1; }
  echo "== $MODE ($(grep -c abort "$OUT/stubs_$MODE.c") abort stubs)"
  for L in $LEVELS; do IFS=: read lab id b s <<X
$L
X
    scale=$(grep -E "\{$id, " src/game/bg.c | awk -F, '{gsub(/ /,"",$4); print $4}')
    ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$OUT/e19_$MODE" "$OUT/Tbg_${b}_all_p_stanZ.bin" "$OUT/bg_${b}_all_p.bin" "$OUT/Usetup${s}Z.bin" \
        "$id" "$scale" "Usetup${s}Z" "Tbg_${b}_all_p_stanZ" "bg/bg_${b}_all_p.seg" "$lab" > "$OUT/e19_${MODE}_$lab.log" 2>&1 || { tail -20 "$OUT/e19_${MODE}_$lab.log"; echo "FAIL: run $MODE $lab"; exit 1; }
    if grep -E "FAIL|runtime error|STUB" "$OUT/e19_${MODE}_$lab.log"; then echo "FAIL: error lines in $MODE $lab"; exit 1; fi
    grep -E "^PASS|^ALL" "$OUT/e19_${MODE}_$lab.log" | sed "s/^/[$MODE] /"
  done
done
for L in $LEVELS; do lab=${L%%:*}
  cmp -s "$OUT/e19_O0_$lab.log" "$OUT/e19_O2_$lab.log" || { diff "$OUT/e19_O0_$lab.log" "$OUT/e19_O2_$lab.log" | head; echo "FAIL: O0/O2 differ ($lab)"; exit 1; }
done
echo "O0 and O2 logs identical"
echo "egg_v19 test.sh PASS"
