#!/bin/sh
# NPC bot plan v8, offline (no game, nothing installed): the generator reproduces both tables, the live
# designer-data check (check_v8.py), the engine-free harness O0 / O2 / ASan+UBSan with identical logs,
# check_v81 / check_v82 (v8.2: designer 69a3545 renumbering, islands, cold rooms), the sim again with the Animation Bot's
# 60-68 bound (v8.3), check_v83 (anim ids / frames vs anim-v25fix bc8586f, anchors, lighter pair), check_v832 (v8.3.2: c2b0a5b, A1 pad moves, M7_post1, loops b5d2935, lighter), the v8.4 sim with the reaction anims 69-75 bound (O0 / O2 / ASan, identical logs), check_v84 (68ffd40: ids, frames, loops, break windows, cues, lamp spots vs the live torch ray, hook seams), the v28 harnesses (test_sniper updated to v8) and the compile gate (mingw i686 + gcc -m32, -Werror).
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/bunker3_npc_v8_test}"
mkdir -p "$OUT"
python3 port/tools/bunker3_npc_v8/gen_npc_v8.py --check
python3 port/tools/bunker3_npc_v8/check_v8.py > "$OUT/check.log" || { cat "$OUT/check.log"; echo "FAIL: check_v8"; exit 1; }; cat "$OUT/check.log"
for MODE in O0 O2 san; do
  case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
  cc $F -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -I. -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -D_LANGUAGE_C \
    port/tools/bunker3_npc_v8/test_v8.c port/src/port_bunker3_npc_v8.c port/src/port_bunker3_npc.c port/src/port_bunker3_rules.c -lm -o "$OUT/test_v8_$MODE"
  ASAN_OPTIONS=detect_leaks=1 "$OUT/test_v8_$MODE" > "$OUT/test_v8_$MODE.log" 2>&1 || { cat "$OUT/test_v8_$MODE.log"; echo "FAIL: test_v8 $MODE"; exit 1; }
done
cmp "$OUT/test_v8_O0.log" "$OUT/test_v8_O2.log" && cmp "$OUT/test_v8_O0.log" "$OUT/test_v8_san.log"
cat "$OUT/test_v8_O0.log"
python3 port/tools/bunker3_npc_v8/gen_world.py > "$OUT/b3v8_world.h"
for MODE in O0 O2 san; do
  case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
  cc $F -std=gnu11 -fms-extensions -funsigned-char -Wall -Wextra -Werror -Wno-unused-parameter -Wno-builtin-declaration-mismatch -Wno-comment -DB3GD_TEST \
    -I"$OUT" -I. -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -D_LANGUAGE_C -DVERSION_US -DNONMATCHING -DAVOID_UB \
    port/tools/bunker3_npc_v8/test_sim.c port/src/port_bunker3_guards.c port/src/port_bunker3_npc_v8.c port/src/port_bunker3_npc.c port/src/port_bunker3_rules.c -lm -o "$OUT/test_sim_$MODE"
  ASAN_OPTIONS=detect_leaks=0 "$OUT/test_sim_$MODE" > "$OUT/test_sim_$MODE.log" 2>&1 || { cat "$OUT/test_sim_$MODE.log"; echo "FAIL: test_sim $MODE"; exit 1; }
done
cmp "$OUT/test_sim_O0.log" "$OUT/test_sim_O2.log" && cmp "$OUT/test_sim_O0.log" "$OUT/test_sim_san.log"
grep -v '^bunker3: guards' "$OUT/test_sim_O0.log"
# v8.3: the same sim with all Animation Bot ids 52-68 bound (Main's enum stops at 59 = the default run above), O0 + ASan
for MODE in O0 san; do
  case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
  cc $F -std=gnu11 -fms-extensions -funsigned-char -Wall -Wextra -Werror -Wno-unused-parameter -Wno-builtin-declaration-mismatch -Wno-comment -DB3GD_TEST -DB3GD_ANIM_COUNT=69 \
    -I"$OUT" -I. -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -D_LANGUAGE_C -DVERSION_US -DNONMATCHING -DAVOID_UB \
    port/tools/bunker3_npc_v8/test_sim.c port/src/port_bunker3_guards.c port/src/port_bunker3_npc_v8.c port/src/port_bunker3_npc.c port/src/port_bunker3_rules.c -lm -o "$OUT/test_sim_anim_$MODE"
  ASAN_OPTIONS=detect_leaks=0 "$OUT/test_sim_anim_$MODE" > "$OUT/test_sim_anim_$MODE.log" 2>&1 || { cat "$OUT/test_sim_anim_$MODE.log"; echo "FAIL: test_sim (anims 52-68) $MODE"; exit 1; }
done
cmp "$OUT/test_sim_anim_O0.log" "$OUT/test_sim_anim_san.log"
grep -E "^(sleeper|v8.3|sim:|LOOPUSE)" "$OUT/test_sim_anim_O0.log" | sed 's/^/anims 52-68: /'
# v28.3 (Main): the game build has -DB3GD_LOCKER_DOOR=1 (W1 locker door rotor + bay, check_locker.py): the same sim with it, O0 + ASan
for MODE in O0 san; do
  case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
  cc $F -std=gnu11 -fms-extensions -funsigned-char -Wall -Wextra -Werror -Wno-unused-parameter -Wno-builtin-declaration-mismatch -Wno-comment -DB3GD_TEST -DB3GD_ANIM_COUNT=69 -DB3GD_LOCKER_DOOR=1 \
    -I"$OUT" -I. -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -D_LANGUAGE_C -DVERSION_US -DNONMATCHING -DAVOID_UB \
    port/tools/bunker3_npc_v8/test_sim.c port/src/port_bunker3_guards.c port/src/port_bunker3_npc_v8.c port/src/port_bunker3_npc.c port/src/port_bunker3_rules.c -lm -o "$OUT/test_sim_locker_$MODE"
  ASAN_OPTIONS=detect_leaks=0 "$OUT/test_sim_locker_$MODE" > "$OUT/test_sim_locker_$MODE.log" 2>&1 || { cat "$OUT/test_sim_locker_$MODE.log"; echo "FAIL: test_sim (locker door) $MODE"; exit 1; }
done
cmp "$OUT/test_sim_locker_O0.log" "$OUT/test_sim_locker_san.log"
grep -E "^(v8.3 anchors|v28.3|sim:)" "$OUT/test_sim_locker_O0.log" | sed 's/^/locker door: /'
python3 port/tools/bunker3_npc_v8/check_v81.py > "$OUT/check_v81.log" || { cat "$OUT/check_v81.log"; echo "FAIL: check_v81"; exit 1; }; grep -v "^ALIAS-KEY" "$OUT/check_v81.log"
python3 port/tools/bunker3_npc_v8/check_v82.py > "$OUT/check_v82.log" || { cat "$OUT/check_v82.log"; echo "FAIL: check_v82"; exit 1; }; cat "$OUT/check_v82.log"
B3_ANIM_REV="${B3_ANIM_REV:-222399c}" python3 port/tools/bunker3_npc_v8/check_v83.py > "$OUT/check_v83.log" || { cat "$OUT/check_v83.log"; echo "FAIL: check_v83"; exit 1; }; cat "$OUT/check_v83.log"
# v8.3.2: designer c2b0a5b merge, exit gratings on the floor plane, runtime pad moves (A1), M7_post1 look, loop flags vs b5d2935 (LOOPUSE of the anim sim), lighter 67/68
B3_SIM_ANIM_LOG="$OUT/test_sim_anim_O0.log" python3 port/tools/bunker3_npc_v8/check_v832.py > "$OUT/check_v832.log" || { cat "$OUT/check_v832.log"; echo "FAIL: check_v832"; exit 1; }; cat "$OUT/check_v832.log"
# v8.4: the sim with the Animation Bot's reaction anims 69-75 bound (anim-v25fix 68ffd40, ANIM_COUNT 76), O0 / O2 / ASan
for MODE in O0 O2 san; do
  case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
  cc $F -std=gnu11 -fms-extensions -funsigned-char -Wall -Wextra -Werror -Wno-unused-parameter -Wno-builtin-declaration-mismatch -Wno-comment -DB3GD_TEST -DB3GD_ANIM_COUNT=76 \
    -I"$OUT" -I. -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -D_LANGUAGE_C -DVERSION_US -DNONMATCHING -DAVOID_UB \
    port/tools/bunker3_npc_v8/test_sim.c port/src/port_bunker3_guards.c port/src/port_bunker3_npc_v8.c port/src/port_bunker3_npc.c port/src/port_bunker3_rules.c -lm -o "$OUT/test_sim84_$MODE"
  ASAN_OPTIONS=detect_leaks=0 "$OUT/test_sim84_$MODE" > "$OUT/test_sim84_$MODE.log" 2>&1 || { cat "$OUT/test_sim84_$MODE.log"; echo "FAIL: test_sim (anims 69-75) $MODE"; exit 1; }
done
cmp "$OUT/test_sim84_O0.log" "$OUT/test_sim84_O2.log" && cmp "$OUT/test_sim84_O0.log" "$OUT/test_sim84_san.log"
grep -E "^(v8.4|sight|sim:|LOOPUSE)" "$OUT/test_sim84_O0.log" | sed 's/^/anims 52-75: /'
B3_SIM84_LOG="$OUT/test_sim84_O0.log" python3 port/tools/bunker3_npc_v8/check_v84.py > "$OUT/check_v84.log" || { cat "$OUT/check_v84.log"; echo "FAIL: check_v84"; exit 1; }; cat "$OUT/check_v84.log"
# v8.5: the sim with GUARD_SMOKE_LEAN 76 gated on (Animation Bot's anim not delivered: 999 = placeholder count, not the real one), O0 + ASan
for MODE in O0 san; do
  case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
  cc $F -std=gnu11 -fms-extensions -funsigned-char -Wall -Wextra -Werror -Wno-unused-parameter -Wno-builtin-declaration-mismatch -Wno-comment -DB3GD_TEST -DB3GD_ANIM_COUNT=77 -DB3GD_LOCKER_DOOR=1 -DB3GD_SMOKE_LEAN=1 -DB3GD_SMOKE_LEAN_FRAMES=999 \
    -I"$OUT" -I. -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -D_LANGUAGE_C -DVERSION_US -DNONMATCHING -DAVOID_UB \
    port/tools/bunker3_npc_v8/test_sim.c port/src/port_bunker3_guards.c port/src/port_bunker3_npc_v8.c port/src/port_bunker3_npc.c port/src/port_bunker3_rules.c -lm -o "$OUT/test_sim85_$MODE"
  ASAN_OPTIONS=detect_leaks=0 "$OUT/test_sim85_$MODE" > "$OUT/test_sim85_$MODE.log" 2>&1 || { cat "$OUT/test_sim85_$MODE.log"; echo "FAIL: test_sim (smoke lean 76) $MODE"; exit 1; }
done
cmp "$OUT/test_sim85_O0.log" "$OUT/test_sim85_san.log"
grep -E "^(v8.5|sim:)" "$OUT/test_sim85_O0.log" | sed 's/^/smoke lean: /'
grep -E "^v8.5" "$OUT/test_sim_O0.log" | sed 's/^/default: /'
# v8.6: the sim with the shift change gated on (77 / 78 not delivered: 90 / 110 = placeholder counts, not the real ones), O0 + ASan
for MODE in O0 san; do
  case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
  cc $F -std=gnu11 -fms-extensions -funsigned-char -Wall -Wextra -Werror -Wno-unused-parameter -Wno-builtin-declaration-mismatch -Wno-comment -DB3GD_TEST -DB3GD_ANIM_COUNT=79 -DB3GD_LOCKER_DOOR=1 -DB3GD_SHIFT_CHANGE=1 -DB3GD_ANIM_LIE_DOWN_FRAMES=90 -DB3GD_ANIM_WAKE_SLEEPER_FRAMES=110 \
    -I"$OUT" -I. -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -Isrc/game -Iport/include -D_LANGUAGE_C -DVERSION_US -DNONMATCHING -DAVOID_UB \
    port/tools/bunker3_npc_v8/test_sim.c port/src/port_bunker3_guards.c port/src/port_bunker3_npc_v8.c port/src/port_bunker3_npc.c port/src/port_bunker3_rules.c -lm -o "$OUT/test_sim86_$MODE"
  ASAN_OPTIONS=detect_leaks=0 "$OUT/test_sim86_$MODE" > "$OUT/test_sim86_$MODE.log" 2>&1 || { cat "$OUT/test_sim86_$MODE.log"; echo "FAIL: test_sim (shift change 77/78) $MODE"; exit 1; }
done
cmp "$OUT/test_sim86_O0.log" "$OUT/test_sim86_san.log"
grep -E "^(v8.6|sim:)" "$OUT/test_sim86_O0.log" | sed 's/^/shift change: /'
grep -E "^v8.6" "$OUT/test_sim_O0.log" | sed 's/^/default: /'
SKIP_ENGINE=1 sh port/tools/bunker3_v28/test.sh "$OUT/v28"
sh port/tools/bunker3_npc_v8/compile_check.sh
echo "bunker3_npc_v8 test.sh PASS"
