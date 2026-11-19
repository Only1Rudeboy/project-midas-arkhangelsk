#!/bin/sh
# v27 Bunker 3 offline checks (no game): keys, speeds, rules harness O0 / O2 / ASan+UBSan (identical logs).
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/workspace/ge/bunker3_v27_test}"
mkdir -p "$OUT"
python3 port/tools/bunker3_v27/keys_check.py > "$OUT/keys.log"; tail -3 "$OUT/keys.log"
python3 port/tools/bunker3_v27/speeds.py > "$OUT/speeds.log" || { cat "$OUT/speeds.log"; exit 1; }; cat "$OUT/speeds.log"
python3 port/tools/bunker3_v27/prop_count.py > "$OUT/props.log" || { cat "$OUT/props.log"; exit 1; }; cat "$OUT/props.log"
python3 port/tools/bunker3_v27/gen_route.py > "$OUT/route_tbl.h"
for MODE in O0 O2 san; do
  case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
  cc $F -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -I"$OUT" -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -D_LANGUAGE_C \
    port/tools/bunker3_v27/test_rules.c port/src/port_bunker3_rules.c -lm -o "$OUT/rules_$MODE"
  ASAN_OPTIONS=detect_leaks=1 "$OUT/rules_$MODE" > "$OUT/rules_$MODE.log" 2>&1 || { cat "$OUT/rules_$MODE.log"; exit 1; }
done
cmp "$OUT/rules_O0.log" "$OUT/rules_O2.log" && cmp "$OUT/rules_O0.log" "$OUT/rules_san.log"
cat "$OUT/rules_O0.log"
echo "bunker3_v27 test.sh PASS (O0/O2/ASan logs identical)"
