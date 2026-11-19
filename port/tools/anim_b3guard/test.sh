#!/bin/sh
# Bunker 3 guard anims (SMOKE_IDLE 54, GRATE_REACT 55): offline tests
# (Python on the stored C data + the anim_converter C harness at O0 / O2 /
# ASan+UBSan). NOT the game.
# Usage: test.sh [OUT]
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/anim_b3guard_audit}"
mkdir -p "$OUT"

echo "== regenerate and compare with the committed C data"
python3 port/tools/anim_b3guard/gen_b3guard.py >"$OUT/gen.log"
git diff --exit-code -- port/src/port_anim_guard_smoke_idle.c port/src/port_anim_guard_grate_react.c

echo "== Python on the stored data (stock frames, lips, extent, feet, joint speed)"
python3 port/tools/anim_b3guard/test_b3guard_stored.py | tee "$OUT/stored.log"
grep -q 'test_b3guard_stored: PASS' "$OUT/stored.log"

echo "== Rare-style metrics vs the stock anims they are built on"
python3 port/tools/anim_converter/style_rare.py stock:idle port:guard_smoke_idle \
    stock:look_around stock:hit_left_shoulder port:guard_grate_react | tee "$OUT/style.log"

echo "== anim_converter C harness (O0 / O2 / ASan+UBSan, getters included)"
port/tools/anim_converter/test.sh "$OUT/anim_converter"

echo "anim_b3guard test.sh PASS"
