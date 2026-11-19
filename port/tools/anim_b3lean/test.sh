#!/bin/sh
# Bunker 3 S3_smoker lean loop (GUARD_SMOKE_LEAN 76): offline tests
# (Python on the stored C data + the anim_converter C harness at O0 / O2 /
# ASan+UBSan). NOT the game.
# Usage: test.sh [OUT]
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/anim_b3lean_audit}"
mkdir -p "$OUT"

echo "== regenerate and compare with the committed C data"
python3 port/tools/anim_b3lean/gen_b3lean.py >"$OUT/gen.log"
git diff --exit-code -- port/src/port_anim_guard_smoke_lean.c

echo "== Python on the stored data (contact, feet, sip, loop, getter table)"
python3 port/tools/anim_b3lean/test_b3lean_stored.py | tee "$OUT/stored.log"
grep -q 'test_b3lean_stored: PASS' "$OUT/stored.log"

echo "== Rare-style metrics vs the stock idle / smoke loop it is built on"
python3 port/tools/anim_converter/style_rare.py stock:idle port:guard_smoke_idle port:guard_smoke_lean \
    | tee "$OUT/style.log"

echo "== anim_converter C harness (O0 / O2 / ASan+UBSan, getters included)"
port/tools/anim_converter/test.sh "$OUT/anim_converter"

echo "anim_b3lean test.sh PASS"
