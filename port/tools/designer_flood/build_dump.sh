#!/bin/sh
# designer_flood: build + run the read-only Caverns geometry dump (no game, no SDL).
# Usage: build_dump.sh <stock z64 ROM> [outdir]   -> <outdir>/cave_geo.json
# Same inputs and build as port/tools/flood_v20/test.sh (ROM is only read).
set -eu
cd "$(dirname "$0")/../../.."
OUT="${2:-/tmp/designer_flood}"
mkdir -p "$OUT"
python3 port/tools/sight_v17/extract_levels.py "${1:?Supply stock ROM path}" "$OUT" cave:cave > "$OUT/rom_inputs.log"
CF="-m32 -O1 -ffloat-store -std=gnu11 -fms-extensions -fno-strict-aliasing -fwrapv -funsigned-char -fcommon -ffreestanding -ffunction-sections -fdata-sections -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -D_LANGUAGE_C -DVERSION_US -DLANG_US -DNONMATCHING -DAVOID_UB -DLEFTOVERDEBUG -DLEFTOVERSPECTRUM -DBUGFIX_R0 -DREFRESH_NTSC -I. -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -Iport/src -I$OUT"
SRC="port/tools/designer_flood/dump_cave.c src/game/bg.c src/game/matrixmath.c src/game/line_tri_intersect.c src/game/stan.c src/game/stanintersection.c src/game/initpathtablesomething.c src/game/loadobjectmodel.c src/game/math_atan2f.c src/game/math_asinfacosf.c src/game/math_asinacos.c port/src/romfile_stan.c port/src/romfile_bg.c port/src/romfile_setup.c"
LD="-Wl,--gc-sections -lm"
scale=$(grep -E "\{LEVELID_CAVERNS, " src/game/bg.c | awk -F, '{gsub(/ /,"",$4); print $4}')
vis=$(grep -E "\{LEVELID_CAVERNS, " src/game/bg.c | awk -F, '{gsub(/ /,"",$5); print $5}')
: > "$OUT/stubs.c"
cc $CF $SRC "$OUT/stubs.c" $LD -o "$OUT/dump_cave" 2> "$OUT/link.log" || true
grep -o "undefined reference to \`[^']*'" "$OUT/link.log" | sed "s/.*\`//; s/'$//" | sort -u | python3 -c '
import sys
print("#include <stdlib.h>\n#include <stdio.h>")
for s in sys.stdin.read().split():
    if s.endswith(("_header","_entries","_details")) or s.startswith(("ai_","glist","D_")):
        print("char %s[4096] __attribute__((aligned(16)));" % s)
    else:
        print("void %s(void){fprintf(stderr,\"STUB %s called\\n\");abort();}" % (s, s))' > "$OUT/stubs.c"
cc $CF $SRC "$OUT/stubs.c" $LD -o "$OUT/dump_cave" 2> "$OUT/link.log" || { grep -E "error|undefined" "$OUT/link.log" | head -20; echo "FAIL: build"; exit 1; }
ARGS="$OUT/Tbg_cave_all_p_stanZ.bin $OUT/bg_cave_all_p.bin $OUT/UsetupcaveZ.bin $OUT/rooms_cave.pack $scale UsetupcaveZ Tbg_cave_all_p_stanZ bg/bg_cave_all_p.seg $vis"
echo "$ARGS" > "$OUT/dump_args.txt"
"$OUT/dump_cave" $ARGS > "$OUT/dump_raw.txt" 2> "$OUT/dump.log" || { tail "$OUT/dump.log"; echo "FAIL: dump"; exit 1; }
grep "^flood_v20:" "$OUT/dump_raw.txt" > "$OUT/v20_setup.log" || true
grep -v "^flood_v20:" "$OUT/dump_raw.txt" > "$OUT/cave_geo.json"
python3 -c "import json,sys;d=json.load(open(sys.argv[1]));print('dump ok: %d portals, %d room slots, %d tiles, %d pads, %d bound pads, %d doors, spawn pad %d room %d'%(d['portal_count'],d['room_slots'],len(d['tiles']),d['pad_count'],d['bound_pad_count'],len(d['doors']),d['spawn_pad'],d['spawn_room']))" "$OUT/cave_geo.json"
