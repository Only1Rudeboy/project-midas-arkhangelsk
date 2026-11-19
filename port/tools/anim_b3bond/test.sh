#!/bin/sh
# Bunker 3 Bond intro anims (ROPE_LAND 56, GRATE_CROUCH 57, VENT_CRAWL 58):
# offline tests (Python on the stored C data + the anim_converter C harness
# at O0 / O2 / ASan+UBSan). NOT the game.
# Usage: test.sh [OUT]
set -eu
cd "$(dirname "$0")/../../.."
OUT="${1:-/tmp/anim_b3bond_audit}"
mkdir -p "$OUT/before"
C="port/src/port_anim_bond_b3_rope_land.c port/src/port_anim_bond_b3_grate_crouch.c port/src/port_anim_bond_b3_vent_crawl.c"

echo "== regenerate (deterministic) and compare with the stored C data"
cp $C "$OUT/before/"
python3 port/tools/anim_b3bond/gen_b3bond.py >"$OUT/gen.log"
for f in $C; do cmp "$f" "$OUT/before/$(basename "$f")"; done

echo "== Python on the stored data (Bond mesh: floor, rope, end pad, stock poses, standoff, vent clearance)"
python3 port/tools/anim_b3bond/test_b3bond_stored.py | tee "$OUT/stored.log"
grep -q 'test_b3bond_stored: PASS' "$OUT/stored.log"

echo "== Rare-style metrics vs the stock anims they are built on"
python3 port/tools/anim_converter/style_rare.py stock:idle_unarmed stock:draw_one_handed_weapon_and_stand_up \
    stock:walking_unarmed stock:surface_vent_jump port:bond_b3_rope_land port:bond_b3_grate_crouch \
    port:bond_b3_vent_crawl | tee "$OUT/style.log"

echo "== anim_converter C harness (O0 / O2 / ASan+UBSan, getters included)"
port/tools/anim_converter/test.sh "$OUT/anim_converter"

echo "anim_b3bond test.sh PASS"
