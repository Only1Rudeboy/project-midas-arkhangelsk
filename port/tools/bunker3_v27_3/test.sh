#!/bin/sh
# v27.3 Bunker 3 guards, offline (no game): the v27.2 suite (port_bunker3_npc.c/h changed, its
# direct dependent) and the v27.3 harness O0 / O2 / ASan+UBSan (radio: heavy hold + leash,
# radio is no alarm for the prisoner / O3 / O7).
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/workspace/ge/bunker3_v27_3_test}"
mkdir -p "$OUT"
sh port/tools/bunker3_v27_2/test.sh "$OUT/v27_2" > "$OUT/v27_2.log" 2>&1 || { cat "$OUT/v27_2.log"; exit 1; }
tail -n 1 "$OUT/v27_2.log"
for MODE in O0 O2 san; do
  case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
  cc $F -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -I. -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -D_LANGUAGE_C \
    port/tools/bunker3_v27_3/test_v27_3.c port/src/port_bunker3_npc.c port/src/port_bunker3_rules.c -lm -o "$OUT/t_$MODE"
  ASAN_OPTIONS=detect_leaks=1 "$OUT/t_$MODE" > "$OUT/t_$MODE.log" 2>&1 || { cat "$OUT/t_$MODE.log"; exit 1; }
done
cmp "$OUT/t_O0.log" "$OUT/t_O2.log" && cmp "$OUT/t_O0.log" "$OUT/t_san.log"
cat "$OUT/t_O0.log"
echo "bunker3_v27_3 test.sh PASS (O0/O2/ASan logs identical)"
