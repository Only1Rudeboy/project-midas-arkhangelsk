#!/bin/sh
# AIM_UP / FLASHLIGHT_UP (ids 69-70): offline tests (Python on the stored C
# data + footsteps + the anim_converter C harness at O0 / O2 / ASan+UBSan,
# light-ray getter included). NOT the game.
# Usage: test.sh [OUT]
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/anim_b3aim_audit}"
mkdir -p "$OUT/prev"
OUTS="port/src/port_anim_guard_aim_up.c port/src/port_anim_guard_flashlight_up.c"

echo "== regenerate and compare with the C data in the tree"
for f in $OUTS; do cp "$f" "$OUT/prev/"; done
python3 port/tools/anim_b3aim/gen_b3aim.py >"$OUT/gen.log"
for f in $OUTS; do cmp "$f" "$OUT/prev/$(basename "$f")" || { echo "FAIL: $f is stale"; exit 1; }; done

echo "== Python on the stored data (joints, seam, gun, hands, shared bend, ray table)"
python3 port/tools/anim_b3aim/test_b3aim_stored.py | tee "$OUT/stored.log"
grep -q 'test_b3aim_stored: PASS' "$OUT/stored.log"

echo "== Rare-style metrics vs the stock anims they are built on"
python3 port/tools/anim_converter/style_rare.py stock:fire_standing_aiming_down_sights stock:idle \
    port:guard_aim_up port:guard_flashlight_up | tee "$OUT/style.log"

echo "== footstep contacts (b3_footsteps.txt current)"
port/tools/anim_footsteps/test.sh | tee "$OUT/footsteps.log"

echo "== anim_converter C harness (O0 / O2 / ASan+UBSan, getters included)"
port/tools/anim_converter/test.sh "$OUT/anim_converter"

echo "anim_b3aim test.sh PASS"
