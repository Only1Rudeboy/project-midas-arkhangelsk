#!/bin/sh
# anim_footsteps: regenerate b3_footsteps.txt from the stored data (must be
# unchanged = committed file is current) and parse/range-check it.
set -e
cd "$(dirname "$0")"
cp b3_footsteps.txt /tmp/b3_footsteps.prev
python3 gen_footsteps.py > /dev/null
cmp b3_footsteps.txt /tmp/b3_footsteps.prev || { echo "FAIL: b3_footsteps.txt is stale"; exit 1; }
python3 test_footsteps.py
