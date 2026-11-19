#!/bin/sh
# v27.4 guards after the designer merge 428f0a1 (B3WPad.look f32), offline (no game):
# gen_npc v27.4 (L1_post1 look from kB3WPads) reproduces the table, gen_paths / geo_check v27.4
# (f32 look parser + LOOK checks), v27.1 font check, v27.2 prop count, the v27.2 / v27.3
# harnesses and the v27.4 look harness, O0 / O2 / ASan+UBSan with identical logs.
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/workspace/ge/bunker3_v27_4_test/guards}"
mkdir -p "$OUT"
cp port/src/port_bunker3_npc_tbl.h "$OUT/tbl_committed.h"
python3 port/tools/bunker3_v27_4/gen_npc.py > "$OUT/gen.log"
cmp "$OUT/tbl_committed.h" port/src/port_bunker3_npc_tbl.h || { echo "FAIL: port_bunker3_npc_tbl.h differs from the plan"; exit 1; }
echo "gen_npc v27.4: table matches the plan v3 rows"; cat "$OUT/gen.log"
python3 port/tools/bunker3_v27_4/gen_paths.py > "$OUT/paths_tbl.h"
python3 port/tools/bunker3_v27_4/gen_looks.py > "$OUT/looks_tbl.h"
python3 port/tools/bunker3_v27_4/geo_check.py > "$OUT/geo.log" || { cat "$OUT/geo.log"; exit 1; }; cat "$OUT/geo.log"
python3 port/tools/bunker3_v27_1/font_check.py > "$OUT/font.log" || { cat "$OUT/font.log"; exit 1; }; tail -n 1 "$OUT/font.log"
python3 port/tools/bunker3_v27_2/prop_count.py > "$OUT/props.log" || { cat "$OUT/props.log"; exit 1; }; cat "$OUT/props.log"
for T in bunker3_v27_2/test_npc bunker3_v27_2/test_v27_2 bunker3_v27_3/test_v27_3 bunker3_v27_4/test_look; do
  N=$(basename $T)
  for MODE in O0 O2 san; do
    case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
    cc $F -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -I"$OUT" -I. -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -D_LANGUAGE_C \
      port/tools/$T.c port/src/port_bunker3_npc.c port/src/port_bunker3_rules.c -lm -o "$OUT/${N}_$MODE"
    ASAN_OPTIONS=detect_leaks=1 "$OUT/${N}_$MODE" > "$OUT/${N}_$MODE.log" 2>&1 || { cat "$OUT/${N}_$MODE.log"; exit 1; }
  done
  cmp "$OUT/${N}_O0.log" "$OUT/${N}_O2.log" && cmp "$OUT/${N}_O0.log" "$OUT/${N}_san.log"
  cat "$OUT/${N}_O0.log"
done
echo "bunker3_v27_4 test_guards.sh PASS (O0/O2/ASan logs identical)"
