#!/bin/sh
# Stealth-takedown guard anims: offline tests (Python + the anim_converter
# C harness at O0 / O2 / ASan+UBSan). NOT the game.
# Usage: test.sh [OUT]
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/anim_takedown_audit}"
mkdir -p "$OUT"

echo "== Python root-path reconstruction"
python3 port/tools/anim_takedown/test_root_path.py | tee "$OUT/root_path.log"
grep -q 'test_root_path: PASS' "$OUT/root_path.log"

echo "== Python plausibility (ground, joints, endings, loop seams)"
python3 port/tools/anim_takedown/test_plausible.py | tee "$OUT/plausible.log"
grep -q 'test_plausible: PASS' "$OUT/plausible.log"

echo "== anim_converter C harness (O0 / O2 / ASan+UBSan, getters included)"
port/tools/anim_converter/test.sh "$OUT/anim_converter"

echo "anim_takedown test.sh PASS"
