#!/bin/sh
# GM-13 (Facility Finale 5.3): regenerate every custom death through physpass.py
# (keyed deaths, the stock remixes, timber, Bunker 3 executed death). Not the game.
set -eu
cd "$(dirname "$0")/../../.."
python3 port/tools/anim_converter/gen_death_from_keys.py
for g in timber knee_collapse knee_faceplant headshot_knees slowmo_theatrical spin_flop; do
    python3 "port/tools/anim_converter/gen_death_$g.py"
done
python3 port/tools/anim_prisoner/gen_prisoner.py
echo "regen_physpass: done"
