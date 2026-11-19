#!/bin/sh
# v27.2 Bunker 3 guards, offline (no game). Supersedes bunker3_v27_1/test.sh (the table has the
# v27.2 turn fields now): rows from the plan (gen_npc v27.2), names / seats / bunks / stops /
# pincer / heavy home rooms (geo_check v27.2), umlauts (v27.1 font_check), prop budget with the
# reinforcement and the 007 limit 548 (prop_count v27.2), harnesses O0 / O2 / ASan+UBSan:
# test_npc (v27.1 copy, sniper base vision) and test_v27_2 (leash, cone, radio, turn,
# reinforcement, alarm before the cell opened along the plan paths).
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/workspace/ge/bunker3_v27_2_test}"
mkdir -p "$OUT"
cp port/src/port_bunker3_npc_tbl.h "$OUT/tbl_committed.h"
python3 port/tools/bunker3_v27_2/gen_npc.py > "$OUT/gen.log"
cmp "$OUT/tbl_committed.h" port/src/port_bunker3_npc_tbl.h || { echo "FAIL: port_bunker3_npc_tbl.h differs from the plan"; exit 1; }
echo "gen_npc: table matches the plan v3 rows"; cat "$OUT/gen.log"
python3 port/tools/bunker3_v27_2/gen_paths.py > "$OUT/paths_tbl.h"
python3 port/tools/bunker3_v27_2/geo_check.py > "$OUT/geo.log" || { cat "$OUT/geo.log"; exit 1; }; cat "$OUT/geo.log"
python3 port/tools/bunker3_v27_1/font_check.py > "$OUT/font.log" || { cat "$OUT/font.log"; exit 1; }; tail -n 1 "$OUT/font.log"
python3 port/tools/bunker3_v27_2/prop_count.py > "$OUT/props.log" || { cat "$OUT/props.log"; exit 1; }; cat "$OUT/props.log"
for T in test_npc test_v27_2; do
  for MODE in O0 O2 san; do
    case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
    cc $F -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -I"$OUT" -I. -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -D_LANGUAGE_C \
      port/tools/bunker3_v27_2/$T.c port/src/port_bunker3_npc.c port/src/port_bunker3_rules.c -lm -o "$OUT/${T}_$MODE"
    ASAN_OPTIONS=detect_leaks=1 "$OUT/${T}_$MODE" > "$OUT/${T}_$MODE.log" 2>&1 || { cat "$OUT/${T}_$MODE.log"; exit 1; }
  done
  cmp "$OUT/${T}_O0.log" "$OUT/${T}_O2.log" && cmp "$OUT/${T}_O0.log" "$OUT/${T}_san.log"
  cat "$OUT/${T}_O0.log"
done
echo "bunker3_v27_2 test.sh PASS (O0/O2/ASan logs identical)"
