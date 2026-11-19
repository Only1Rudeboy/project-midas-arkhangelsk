#!/bin/sh
# v27.4 Mission Select (menu layout / navigation / unlock visibility), offline (no game):
# walletbond geometry (gen_menu.py), the menu harness O0 / O2 / ASan+UBSan (identical logs),
# the A / Start / Z branch and the two Bunker 3 entry lines unchanged against v27.3 (69bd6fe),
# and the mock render of the new layout (render_menu.py, PNG).
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/workspace/ge/bunker3_v27_4_test/menu}"
mkdir -p "$OUT"
python3 port/tools/bunker3_v27_4/gen_menu.py > "$OUT/menu_tbl.h"
for MODE in O0 O2 san; do
  case "$MODE" in san) F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" ;; *) F="-$MODE" ;; esac
  cc $F -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -I"$OUT" -I. -Iport/src -Iinclude -Iinclude/ultra64 -Iinclude/PR -Isrc -D_LANGUAGE_C \
    port/tools/bunker3_v27_4/test_menu.c port/src/port_b3menu.c -lm -o "$OUT/menu_$MODE"
  ASAN_OPTIONS=detect_leaks=1 "$OUT/menu_$MODE" > "$OUT/menu_$MODE.log" 2>&1 || { cat "$OUT/menu_$MODE.log"; exit 1; }
done
cmp "$OUT/menu_O0.log" "$OUT/menu_O2.log" && cmp "$OUT/menu_O0.log" "$OUT/menu_san.log"
cat "$OUT/menu_O0.log"
# behaviour kept: A / Start / Z opens the Bunker 3 briefing (then difficulty), entry = 3rd Severnaya part
git show 69bd6fe:src/game/front.c | awk '/else if \(port_b3_menu_hi && portBunker3MenuEntry\(\) >= 0\)/{f=1} f{print} f&&/^#endif/{exit}' > "$OUT/press_v27_3.txt"
awk '/else if \(port_b3_menu_hi && portBunker3MenuEntry\(\) >= 0\)/{f=1} f{print} f&&/^#endif/{exit}' src/game/front.c > "$OUT/press_v27_4.txt"
[ -s "$OUT/press_v27_4.txt" ] && cmp "$OUT/press_v27_3.txt" "$OUT/press_v27_4.txt" || { echo "FAIL: A/Start/Z branch changed"; exit 1; }
git show 69bd6fe:src/game/front.c | grep -F 'LEVELID_BUNKER2,        1, MISSION_PART,             8, "UbriefsevbZ"' > "$OUT/entry_v27_3.txt"
grep -F 'LEVELID_BUNKER2,        1, MISSION_PART,             8, "UbriefsevbZ"' src/game/front.c > "$OUT/entry_v27_4.txt"
cmp "$OUT/entry_v27_3.txt" "$OUT/entry_v27_4.txt" || { echo "FAIL: Bunker 3 entry changed"; exit 1; }
echo "A/Start/Z branch and the Bunker 3 entry (3rd Severnaya part, mission_num 8) unchanged vs v27.3"
grep '^LAYOUT ' "$OUT/menu_O0.log" | sed 's/^LAYOUT //' > "$OUT/layout.json"
python3 port/tools/bunker3_v27_4/render_menu.py "$OUT/menu_tbl.h" "$OUT/layout.json" "$OUT/mission_select_v27_4.png"
echo "bunker3_v27_4 test_menu.sh PASS (O0/O2/ASan logs identical)"
