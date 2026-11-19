# anim_footsteps (v25fix)

`b3_footsteps.txt`: foot contact frames for footstep sounds / snow prints,
one line per contact: `anim <id> <frame> <L|R>`.

* `<id>`: `PORT_ANIMEXT_*` value (decimal, `portAnimExtAnim(id)`), or
  `stock:<name>` for stock anims (anim table name: walking, running,
  sprinting).
* `<frame>`: 0-based frame of the anim's own frames (30 fps at speed 0.5).
* `L` = chr's left foot (joints 13/15), `R` = right (12/14).

Derived from the stored data by `gen_footsteps.py` (sole lowest vertex
near the foot's floor level + ankle horizontal speed ~0 after a lift; see
its docstring for thresholds). Id 58 (Bond VENT_CRAWL) lists the KNEE
contacts. WATER_* anims are not listed. Furniture idles (60+): LOCKER_OPEN (61)
lists its seven steps (approach, aside, to the bay), COLD_CORNER (63) its two stamps. Reactions: LIMP
(71, 60 f loop) f1 R (hurt leg, light) and f26 L; HEAD_TURN (75) its three
turning steps f31 R, f47 L, f58 R. AIM_UP / FLASHLIGHT_UP (69-70),
SHOULDER_HOLD (72), RELOAD (73), FLINCH (74): feet planted, none. `./test.sh` regenerates
(file must be unchanged) and parse/range-checks it.

Mouth point (exhale puffs, Main): joint 3 (head) + offset in the joint
frame: guard headjoe (0, -20, 135) raw; Bond headbrosnansnow (0, -22, 120)
raw. Exhale frames: SMOKE_IDLE (54, 163 f loop) smoke exhale f52-70,
breath puffs f0 and f81; stock idle f30 and f111; search (look_around
chained from f17) f20, f107, f176.
COLD_CORNER (63, 163 f loop) breath puffs f24-30, f72-84 (into the cupped
hand), f110-116.
