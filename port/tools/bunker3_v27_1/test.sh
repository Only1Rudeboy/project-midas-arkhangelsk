#!/bin/sh
# v27.1 Bunker 3 guards, offline (no game): rows generated from the plan, names / seats / bunks /
# stops / pincer (geo_check), umlauts in font10 (font_check), prop budget per difficulty with the
# 007 runtime peak vs 580 (prop_count), the npc harness O0 / O2 / ASan+UBSan (identical logs).
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/workspace/ge/bunker3_v27_1_test}"
mkdir -p "$OUT"
cp port/src/port_bunker3_npc_tbl.h "$OUT/tbl_committed.h"
python3 port/tools/bunker3_v27_1/gen_npc.py > "$OUT/gen.log"
cmp "$OUT/tbl_committed.h" port/src/port_bunker3_npc_tbl.h || { echo "FAIL: port_bunker3_npc_tbl.h differs from the plan"; exit 1; }
echo "gen_npc: table matches the plan v3 rows ($(cat "$OUT/gen.log"))"
python3 port/tools/bunker3_v27_1/geo_check.py > "$OUT/geo.log" || { cat "$OUT/geo.log"; exit 1; }; cat "$OUT/geo.log"
python3 port/tools/bunker3_v27_1/font_check.py > "$OUT/font.log" || { cat "$OUT/font.log"; exit 1; }; cat "$OUT/font.log"
python3 port/tools/bunker3_v27_1/prop_count.py > "$OUT/props.log" || { cat "$OUT/props.log"; exit 1; }; cat "$OUT/props.log"
for MODE in O0 O2 san; do
  case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
  cc $F -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -I. -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -D_LANGUAGE_C \
    port/tools/bunker3_v27_1/test_npc.c port/src/port_bunker3_npc.c port/src/port_bunker3_rules.c -lm -o "$OUT/npc_$MODE"
  ASAN_OPTIONS=detect_leaks=1 "$OUT/npc_$MODE" > "$OUT/npc_$MODE.log" 2>&1 || { cat "$OUT/npc_$MODE.log"; exit 1; }
done
cmp "$OUT/npc_O0.log" "$OUT/npc_O2.log" && cmp "$OUT/npc_O0.log" "$OUT/npc_san.log"
cat "$OUT/npc_O0.log"
echo "bunker3_v27_1 test.sh PASS (O0/O2/ASan logs identical)"
