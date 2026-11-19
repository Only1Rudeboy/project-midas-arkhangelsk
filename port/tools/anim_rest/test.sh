#!/bin/sh
# Bunker 3 sit/doze guard anims: offline tests (Python + the anim_converter
# C harness at O0 / O2 / ASan+UBSan). NOT the game.
# Usage: test.sh [OUT]
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/anim_rest_audit}"
mkdir -p "$OUT"

echo "== Python root-path reconstruction"
python3 port/tools/anim_rest/test_root_path.py | tee "$OUT/root_path.log"
grep -q 'test_root_path: PASS' "$OUT/root_path.log"

echo "== Python plausibility (seat, joints, endings, loop seams)"
python3 port/tools/anim_rest/test_plausible.py | tee "$OUT/plausible.log"
grep -q 'test_plausible: PASS' "$OUT/plausible.log"

echo "== Bunker 3 seat fit on the stored C data (44.5 cm seat, 32 cm clear floor)"
python3 port/tools/anim_rest/test_seat_stored.py | tee "$OUT/seat_stored.log"
grep -q 'test_seat_stored: PASS' "$OUT/seat_stored.log"

echo "== anim_converter C harness (O0 / O2 / ASan+UBSan, getters included)"
port/tools/anim_converter/test.sh "$OUT/anim_converter"

echo "anim_rest test.sh PASS"
