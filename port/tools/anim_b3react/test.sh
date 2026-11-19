#!/bin/sh
# Hit reactions (ids 71-75): offline tests (Python on the stored C data +
# footsteps + the anim_converter C harness at O0 / O2 / ASan+UBSan). NOT the game.
# Usage: test.sh [OUT]
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/anim_b3react_audit}"
mkdir -p "$OUT/prev"
OUTS=$(python3 -c "import sys; sys.path.insert(0, 'port/tools/anim_b3react'); import gen_b3react as G; print(' '.join('port/src/' + s['out'] for s in G.SPECS.values()))")

echo "== regenerate and compare with the C data in the tree"
for f in $OUTS; do cp "$f" "$OUT/prev/"; done
python3 port/tools/anim_b3react/gen_b3react.py >"$OUT/gen.log"
for f in $OUTS; do cmp "$f" "$OUT/prev/$(basename "$f")" || { echo "FAIL: $f is stale"; exit 1; }; done

echo "== Python on the stored data (joints, seams, feet, skid, penetrations, behaviour, break frames)"
python3 port/tools/anim_b3react/test_b3react_stored.py | tee "$OUT/stored.log"
grep -q 'test_b3react_stored: PASS' "$OUT/stored.log"

echo "== Rare-style metrics vs the stock anims they are built on"
python3 port/tools/anim_converter/style_rare.py stock:walking port:guard_limp stock:hit_left_arm port:guard_shoulder_hold \
    stock:idle port:guard_reload stock:hit_neck port:guard_duck stock:look_around port:guard_head_turn | tee "$OUT/style.log"

echo "== footstep contacts (b3_footsteps.txt current)"
port/tools/anim_footsteps/test.sh | tee "$OUT/footsteps.log"

echo "== anim_converter C harness (O0 / O2 / ASan+UBSan, getters included)"
port/tools/anim_converter/test.sh "$OUT/anim_converter"

echo "anim_b3react test.sh PASS"
