#!/bin/sh
# Bunker 3 furniture / gesture idles (ids 60+): offline tests (Python on the
# stored C data + footsteps + the anim_converter C harness at O0 / O2 /
# ASan+UBSan). NOT the game.
# Usage: test.sh [OUT]
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/anim_b3idle_audit}"
mkdir -p "$OUT"
OUTS=$(python3 -c "import sys; sys.path.insert(0, 'port/tools/anim_b3idle'); import gen_b3idle as G; print(' '.join('port/src/' + s['out'] for s in G.SPECS.values()))")

echo "== regenerate and compare with the C data in the tree"
mkdir -p "$OUT/prev"
for f in $OUTS; do cp "$f" "$OUT/prev/"; done
python3 port/tools/anim_b3idle/gen_b3idle.py >"$OUT/gen.log"
for f in $OUTS; do cmp "$f" "$OUT/prev/$(basename "$f")" || { echo "FAIL: $f is stale"; exit 1; }; done
git diff --exit-code -- $OUTS

echo "== Python on the stored data (joints, seam, feet, furniture, contacts, break frames, K1 fit)"
python3 port/tools/anim_b3idle/test_b3idle_stored.py | tee "$OUT/stored.log"
grep -q 'test_b3idle_stored: PASS' "$OUT/stored.log"

echo "== Rare-style metrics vs the stock anims they are built on"
python3 port/tools/anim_converter/style_rare.py stock:idle port:guard_workbench port:guard_cold_corner \
    stock:extending_left_hand port:guard_locker_open port:guard_locker_rummage port:guard_maptable \
    port:guard_beckon stock:coughing_standing port:guard_radio_ear \
    port:guard_smoke_idle port:guard_lighter_give port:guard_lighter_take | tee "$OUT/style.log"

echo "== footstep contacts (b3_footsteps.txt current)"
port/tools/anim_footsteps/test.sh | tee "$OUT/footsteps.log"

echo "== anim_converter C harness (O0 / O2 / ASan+UBSan, getters included)"
port/tools/anim_converter/test.sh "$OUT/anim_converter"

echo "anim_b3idle test.sh PASS"
