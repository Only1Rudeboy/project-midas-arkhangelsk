# Bunker 3 break-room sit animations

Guard-side only (no Bond hands, no AI). The NPC bot plays them through
the existing getter API; they are never added to hit-reaction lists.
Stock has no sitting or sleeping guard anims (only `ANIM_yawning` and
the keyboard set). Offline only: the game is never started and the ROM
is not modified.

| Name | Getter id | Playback |
|---|---|---|
| `guard_sit_idle` | `PORT_ANIMEXT_GUARD_SIT_IDLE` | loop, relaxed sit, small weight shifts, gun on the lap |
| `guard_sit_doze` | `PORT_ANIMEXT_GUARD_SIT_DOZE` | loop, slumped sleep, deep breathing, two nod-offs and a jerk |
| `guard_sit_wake_alert` | `PORT_ANIMEXT_GUARD_SIT_WAKE_ALERT` | one-shot, stand from sit_idle, +32 cm forward, ends in stock idle |
| `guard_sit_doze_wake` | `PORT_ANIMEXT_GUARD_SIT_DOZE_WAKE` | one-shot, startled wake from doze frame 0, same +32 cm stand, ends in stock idle |
| `guard_sit_down` | `PORT_ANIMEXT_GUARD_SIT_DOWN` | one-shot, stand 32 cm in front to seated, ends on `guard_sit_idle` frame 0 |

Ids continue after the water set: 43–47. `PORT_ANIMEXT_GUARD_COUNT` is 21.
`PORT_ANIMEXT_GUARD_SIT_DOWN` stays id 46; `PORT_ANIMEXT_GUARD_SIT_DOZE_WAKE` is id 47.

## Seat, facing, pad placement

The chair is a flat seat with no armrests. Seat height is **45 cm =
45 engine units = 450 raw** above the floor (`Y=0`). Seated anims
author root Y at 450 so the pelvis sits on the seat.

The guard faces **+Z**, the same forward axis as stock walking. The
chair back is behind the guard, in **−Z**. Place the **pad on the
seat**, at that floor-relative height, facing away from the back.

Idle and doze play on the pad (root XZ stays 0). `guard_sit_wake_alert`
and `guard_sit_doze_wake` start on the pad and travel **+Z by 320 raw
= 32 cm** (inside the 30–35 cm range) during the rise, ending in stock
idle 32 cm in front of the seat. `guard_sit_down` is the reverse: start
the standing chr **32 cm in front of the pad** (or play it after a
wake), and the anim steps −Z onto the seat. Root motion is relative
per-frame deltas under the stock run cap; there is no teleport. Do not
add a second XZ offset on top of the authored travel.

Call after `portAnimExtSync()`:

- `portAnimExtAnim(PORT_ANIMEXT_GUARD_*)` — RAM `ModelAnimation *`
- `portAnimExtGuardIndex(id)` — table-copy index when extras are live
  (`007 || portBunker3Active()`), else `-1`. In Bunker 3 that includes
  the sit ids, the water ids, the takedowns, and the death extras.
  Outside Bunker 3, off 007, everything stays stock / `-1`.
- For the two loops, also `modelSetAnimLooping`.

`guard_sit_wake_alert` starts on `guard_sit_idle` frame 0 and ends in
the stock idle pose 32 cm in front of the pad so stock AI can continue.
`guard_sit_doze_wake` starts on `guard_sit_doze` frame 0 (head snap,
grab the gun) and uses the same forward stand-up; use it when cutting
from the doze loop so the start pose does not pop. `guard_sit_down`
ends on `guard_sit_idle` frame 0 so the loop can start immediately.

Root X, Z and yaw are stored as engine per-frame deltas (Y is absolute).
The XZ delta of frame *f* is rotated by the facing as of frame *f-2*.
Frame 0 of a one-shot is a zero step; the sit loops wrap at 0 (no travel).

Generate and test with:

```
python3 port/tools/anim_rest/gen_rest.py
python3 port/tools/anim_converter/preview_anim.py --root . --out /workspace/anim_preview \
    --anim guard_sit_idle --anim guard_sit_doze \
    --anim guard_sit_wake_alert --anim guard_sit_doze_wake --anim guard_sit_down
port/tools/anim_rest/test.sh
```

The preview draws a chair outline (flat seat, back at −Z, no armrests)
in both panes. A clean Windows Debug build must stay at the baseline
warning count (23).

## v25fix (on v26.1): fitted to the Bunker 3 seats
Level Designer 30b8d99 (`/workspace/ge/bunker3/bunker3_names.json`, seats):
all 32 normal seats are 44.5 cm (24 BG), no backrest, pad at the seat centre,
32 cm clear floor ahead of the front edge (bench half depth 18.5 cm, stool 26 cm).
- Before: the pelvis JOINT sat at 45 cm, the buttocks mesh was 21 cm inside
  the seat; seated feet 4.6 cm under the floor, rising feet up to 8.4 cm.
- Now (stored data, `test_seat_stored.py`): seated root Y 656, buttocks mesh
  on the 44.5 cm surface (440..445 raw), foot mesh on the floor (>= -2 cm).
- Stand-off 25 cm (was 32): the stock idle toes are 23.5 cm ahead of the
  root, so the feet stay within 48.8 cm of the pad (limit: bench edge 18.5 +
  32 = 50.5 cm). Feet are planted by IK (ankle + toe) while rising / sitting,
  with one short shuffle into / out of the idle stance.
- Chr ground = the FLOOR (the pad Y is the seat surface: Main subtracts the
  seat height or uses the pad's floor Y), root X/Z = the pad, facing `look`.
- Not fitted: the flagged bunk/cot edges (59.3 / 74.2 cm) - sitting there
  needs its own root height.
