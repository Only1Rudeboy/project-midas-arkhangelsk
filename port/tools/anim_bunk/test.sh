#!/bin/sh
# Bunker 3 lower-bunk anims (BUNK_LIE 52, BUNK_WAKE 53): offline tests
# (Python on the stored C data + the anim_converter C harness at O0 / O2 /
# ASan+UBSan). NOT the game.
# Usage: test.sh [OUT]
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/anim_bunk_audit}"
mkdir -p "$OUT"

echo "== regenerate and compare with the committed C data"
python3 port/tools/anim_bunk/gen_bunk.py >"$OUT/gen.log"
git diff --exit-code -- port/src/port_anim_guard_bunk_lie.c port/src/port_anim_guard_bunk_wake.c

echo "== Python on the stored data (bunk contact, clearance, pad, joint speed)"
python3 port/tools/anim_bunk/test_bunk_stored.py | tee "$OUT/stored.log"
grep -q 'test_bunk_stored: PASS' "$OUT/stored.log"

echo "== anim_converter C harness (O0 / O2 / ASan+UBSan, getters included)"
port/tools/anim_converter/test.sh "$OUT/anim_converter"

echo "anim_bunk test.sh PASS"
