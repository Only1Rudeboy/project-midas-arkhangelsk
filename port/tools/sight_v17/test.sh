#!/bin/sh
# sight_v17: the v17 enemy sight on several real levels, offline (no game, no SDL).
# Usage: test.sh <stock z64 ROM> [outdir]
# Builds test_levels.c (O0 / O2 for every level, ASan+UBSan on Control) against
# the real bg.c, chrprop.c, propobj.c, gun.c, stan.c, chrai.c (AI item sizes),
# chraidata.c (global AI lists) and the production ROM converters.
set -eu
cd "$(dirname "$0")/../../.."
OUT="${2:-/tmp/sight_v17_audit}"
mkdir -p "$OUT"
# label levelid(enum name) bg setup scale(bg.c levelinfotable)
LEVELS="Facility:LEVELID_FACILITY:ark:ark Dam:LEVELID_DAM:dam:dam Archives:LEVELID_ARCHIVES:arch:arch Bunker1:LEVELID_BUNKER1:sev:sevbunker Control:LEVELID_CONTROL:arec:control Caverns:LEVELID_CAVERNS:cave:cave Silo:LEVELID_SILO:silo:silo Aztec:LEVELID_AZTEC:azt:azt Jungle:LEVELID_JUNGLE:jun:jun"
ARGS=""; for L in $LEVELS; do IFS=: read lab id b s <<X
$L
X
ARGS="$ARGS $b:$s"; done
python3 port/tools/sight_v17/extract_levels.py "${1:?Supply stock ROM path}" "$OUT" $ARGS > "$OUT/rom_inputs.log"
# the real hasHead table (6th field of each body's record, in the order of chrModelFileRecords.inc.c)
python3 - "$OUT/hashead.h" <<'PY'
import re,sys
out=[]
for line in open("assets/obseg/chr/chrModelFileRecords.inc.c"):
    m=re.search(r'#include <(assets/obseg/chr/[^>]+)>',line)
    if not m: continue
    t=re.sub(r'//[^\n]*','',open(m.group(1)).read()).replace(' ','').replace('\n','')
    f=t[t.index('{')+1:t.index('}')].split(',')
    out.append(int(f[5],0))
open(sys.argv[1],'w').write("static const u8 kHasHead[]={%s};\n"%",".join(map(str,out)))
print("hasHead table: %d entries, %d with their own head"%(len(out),sum(out)))
PY
CF="-m32 ${S17_FP:--ffloat-store} -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0 -DREFRESH_NTSC -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src -I$OUT"
SRC="port/tools/sight_v17/test_levels.c src/game/bg.c src/game/chrprop.c src/game/propobj.c src/game/gun.c src/game/matrixmath.c src/game/line_tri_intersect.c src/game/lightfixture.c src/game/stan.c src/game/stanintersection.c src/game/initpathtablesomething.c src/game/loadobjectmodel.c src/game/math_atan2f.c src/game/math_asinfacosf.c src/game/math_asinacos.c src/game/chrai.c src/game/chraidata.c port/src/romfile_stan.c port/src/romfile_bg.c port/src/romfile_setup.c"
LD="-Wl,--gc-sections -Wl,--wrap=chrobjGetBboxFromObjectRecord -Wl,--wrap=chrobjMaybeDetonateObjectIfFlags -Wl,--wrap=roomGetProps -Wl,--wrap=modelGetNodeRwData -Wl,--wrap=sub_GAME_7F04DD68 -lm"
for MODE in O0 O2 san; do
  case "$MODE" in san) FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;; *) FLAGS="-$MODE" ;; esac
  : > "$OUT/stubs_$MODE.c"
  cc $FLAGS $CF $SRC "$OUT/stubs_$MODE.c" $LD -o "$OUT/s17_$MODE" 2> "$OUT/link_$MODE.log" || true
  grep -o "undefined reference to \`[^']*'" "$OUT/link_$MODE.log" | sed "s/.*\`//; s/'$//" | sort -u | python3 -c '
import sys
print("#include <stdlib.h>\n#include <stdio.h>")
for s in sys.stdin.read().split():
    if s.endswith(("_header","_entries","_details")) or s.startswith(("ai_","glist","D_")) or s in ("skeleton_door","skeleton_console_one_screen","skeleton_console_four_screen","cartridge_header","cartblue_header"):
        print("char %s[4096] __attribute__((aligned(16)));" % s)
    else:
        print("void %s(void){fprintf(stderr,\"STUB %s called\\n\");abort();}" % (s, s))' > "$OUT/stubs_$MODE.c"
  cc $FLAGS $CF $SRC "$OUT/stubs_$MODE.c" $LD -o "$OUT/s17_$MODE" 2> "$OUT/link_$MODE.log" || { grep -E "error|undefined" "$OUT/link_$MODE.log" | head -20; echo "FAIL: build $MODE"; exit 1; }
  echo "== $MODE ($(grep -c abort "$OUT/stubs_$MODE.c") abort stubs)"
  for L in $LEVELS; do IFS=: read lab id b s <<X
$L
X
    [ "$MODE" = san ] && [ -z "${S17_SAN_ALL:-}" ] && [ "$lab" != Control ] && continue
    scale=$(grep -E "\{$id, " src/game/bg.c | awk -F, '{gsub(/ /,"",$4); print $4}')
    vis=$(grep -E "\{$id, " src/game/bg.c | awk -F, '{gsub(/ /,"",$5); print $5}')
    ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$OUT/s17_$MODE" "$OUT/Tbg_${b}_all_p_stanZ.bin" "$OUT/bg_${b}_all_p.bin" "$OUT/Usetup${s}Z.bin" "$OUT/rooms_$b.pack" \
        "$id" "$scale" "Usetup${s}Z" "Tbg_${b}_all_p_stanZ" "bg/bg_${b}_all_p.seg" "$lab" "$vis" > "$OUT/s17_${MODE}_$lab.log" 2>&1 || { tail -20 "$OUT/s17_${MODE}_$lab.log"; echo "FAIL: run $MODE $lab"; exit 1; }
    if grep -E "FAIL|runtime error|PENETRATION|MISMATCH" "$OUT/s17_${MODE}_$lab.log"; then echo "FAIL: error lines in $MODE $lab"; exit 1; fi
    grep -E "^PASS $lab:|^PERF" "$OUT/s17_${MODE}_$lab.log" | sed "s/^/[$MODE] /"
  done
done
for L in $LEVELS; do lab=${L%%:*}
  grep -v "^PERF\|us, max\|mean" "$OUT/s17_O0_$lab.log" > "$OUT/a" ; grep -v "^PERF\|us, max\|mean" "$OUT/s17_O2_$lab.log" > "$OUT/b"
  cmp -s "$OUT/a" "$OUT/b" || { diff "$OUT/a" "$OUT/b" | head; echo "FAIL: O0/O2 differ ($lab)"; exit 1; }
done
echo "O0 and O2 logs identical (timings excluded)"
echo "sight_v17 test.sh PASS"
