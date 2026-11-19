#!/bin/sh
# v28 Bunker 3 phase 1 runtime hooks, offline (no game): every engine-free harness O0 / O2 /
# ASan+UBSan with identical logs, then the engine harnesses (test_props.sh, test_glue.sh).
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/workspace/ge/v28_build/test}"
mkdir -p "$OUT"
python3 port/tools/bunker3_v28/check_rope.py > "$OUT/check_rope.log" || { cat "$OUT/check_rope.log"; echo "FAIL: check_rope"; exit 1; }; tail -1 "$OUT/check_rope.log"
python3 port/tools/bunker3_v28/check_loops.py > "$OUT/check_loops.log" || { cat "$OUT/check_loops.log"; echo "FAIL: check_loops"; exit 1; }; tail -1 "$OUT/check_loops.log"
python3 port/tools/bunker3_v28/check_locker.py > "$OUT/check_locker.log" || { cat "$OUT/check_locker.log"; echo "FAIL: check_locker"; exit 1; }; tail -1 "$OUT/check_locker.log"
python3 port/tools/bunker3_v28/check_kessel.py > "$OUT/check_kessel.log" || { cat "$OUT/check_kessel.log"; echo "FAIL: check_kessel"; exit 1; }; tail -1 "$OUT/check_kessel.log"
# v28.5.1: no keys at Bond's start (the a07a97f setup code must fail the check)
python3 port/tools/bunker3_v28/check_v2851_keys.py > "$OUT/check_v2851_keys.log" || { cat "$OUT/check_v2851_keys.log"; echo "FAIL: check_v2851_keys"; exit 1; }; tail -1 "$OUT/check_v2851_keys.log"
git show a07a97f:port/src/port_bunker3_game.c > "$OUT/port_bunker3_game_v28_5.c"
if python3 port/tools/bunker3_v28/check_v2851_keys.py "$OUT/port_bunker3_game_v28_5.c" > "$OUT/check_v2851_keys_v28_5.log"; then echo "FAIL: the v28.5 start keys passed check_v2851_keys"; exit 1; fi
grep -m1 "^FAIL" "$OUT/check_v2851_keys_v28_5.log" | sed 's/^/v28.5 start keys (expected): /'
SRCS="port/src/port_bunker3_npc.c port/src/port_bunker3_rules.c"
[ -f port/src/port_b3v28.c ] && SRCS="$SRCS port/src/port_b3v28.c"
TESTS="${TESTS:-test_sniper test_rescue test_b3v28 test_bunk test_v2851}"
for N in $TESTS; do
  for MODE in O0 O2 san; do
    case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
    cc $F -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -I. -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -D_LANGUAGE_C \
      port/tools/bunker3_v28/$N.c $SRCS -lm -o "$OUT/${N}_$MODE"
    ASAN_OPTIONS=detect_leaks=1 "$OUT/${N}_$MODE" > "$OUT/${N}_$MODE.log" 2>&1 || { cat "$OUT/${N}_$MODE.log"; echo "FAIL: $N $MODE"; exit 1; }
  done
  cmp "$OUT/${N}_O0.log" "$OUT/${N}_O2.log" && cmp "$OUT/${N}_O0.log" "$OUT/${N}_san.log"
  cat "$OUT/${N}_O0.log"
done
[ -n "${SKIP_ENGINE:-}" ] || {
  sh port/tools/bunker3_v28/test_props.sh "$OUT/props"
  [ -f port/tools/bunker3_v28/test_glue.sh ] && sh port/tools/bunker3_v28/test_glue.sh "$OUT/glue"
}
echo "bunker3_v28 test.sh PASS (O0/O2/ASan logs identical)"
