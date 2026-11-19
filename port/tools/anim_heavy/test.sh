#!/bin/sh
# HEAVY_WALK (59): offline tests (Python on the stored C data + the
# anim_converter C harness at O0 / O2 / ASan+UBSan). NOT the game.
# Usage: test.sh [OUT]
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/anim_heavy_audit}"
mkdir -p "$OUT/before"
C=port/src/port_anim_guard_heavy_walk.c

echo "== regenerate (deterministic) and compare with the stored C data"
cp "$C" "$OUT/before/"
python3 port/tools/anim_heavy/gen_heavy.py >"$OUT/gen.log"
cmp "$C" "$OUT/before/$(basename "$C")"

echo "== Python on the stored data (joint speed over the seam, floor, skid, travel)"
python3 port/tools/anim_heavy/test_heavy_stored.py | tee "$OUT/stored.log"
grep -q 'test_heavy_stored: PASS' "$OUT/stored.log"

echo "== Rare-style metrics vs the stock walks"
python3 port/tools/anim_converter/style_rare.py stock:walking stock:fire_walking port:guard_heavy_walk | tee "$OUT/style.log"

echo "== anim_converter C harness (O0 / O2 / ASan+UBSan, getters included)"
port/tools/anim_converter/test.sh "$OUT/anim_converter"

echo "anim_heavy test.sh PASS"
