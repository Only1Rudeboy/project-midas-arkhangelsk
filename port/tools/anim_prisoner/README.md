# Bunker 3 prisoner surrender and execution

Guard-skeleton anims for the Bunker 3 prisoner (O7). Guard-side only
(no Bond hands, no AI). The NPC bot plays them through the existing
getter API; they are never added to hit-reaction lists. The execution
death is triggered by Main / NPC, not by the hit-reaction picker.
Stock has no surrender-kneel or execution-from-kneel anims. Offline
only: the game is never started and the ROM is not modified.

Same gate as the other extras: `007 || portBunker3Active()`.

| Name | Getter id | Playback |
|---|---|---|
| `guard_surrender_kneel` | `PORT_ANIMEXT_GUARD_SURRENDER_KNEEL` (48) | one-shot, run-stop, hands up, down to both knees, holds |
| `guard_surrender_kneel_loop` | `PORT_ANIMEXT_GUARD_SURRENDER_KNEEL_LOOP` (49) | loop, kneeling, fearful breathing, looks between guards |
| `guard_death_executed` | `PORT_ANIMEXT_GUARD_DEATH_EXECUTED` (50) | one-shot, shot hits then a sideways/forward slump to the floor |
| `guard_surrender_rescue_run` | `PORT_ANIMEXT_GUARD_SURRENDER_RESCUE_RUN` (51) | one-shot, from the kneel-loop pose, hands down, look around, push off and sprint; ends on running[18] |

Ids continue after the sit set. `PORT_ANIMEXT_GUARD_COUNT` is 25.

## Pad placement and root travel

The prisoner faces **+Z**. `guard_surrender_kneel` starts in a stock
running-cycle pose (running frame 18, right-foot support) with forward
momentum. Frame 0 is a zero step; the next 24 frames decelerate over
two steps. Root travels **+Z by 1400 raw = 140 cm**, under the stock
run cap (max step 117 raw / 11.7 engine units/frame; cap 126 / 12.6).
The last frames hold the kneel: both knees and both ankles on the
floor, hands behind the head, root Y 588 raw.

Place the fleeing chr so that after the 140 cm stop he is where the
surround should happen. `guard_surrender_kneel_loop` plays in place
on that pose (root XZ 0). `guard_death_executed` starts exactly on
loop frame 0 and adds **+X 280 raw (28 cm)** and **+Z 420 raw (42 cm)**
as the body slumps. It ends lying on the floor; root Y is at the
ground (pelvis ~257 raw) and no joint sinks below the floor (Y=70).
`guard_surrender_rescue_run` starts exactly on loop frame 0 (hands
behind the head, kneeling), brings the hands down, looks around,
pushes up off one knee and sprints +Z. The mid-sprint 2x-cadence
step is 25.62 engine units/frame, faster than Bond's max forward run
(25.44 eu/frame from 1.08 * SPEED_RUN_MAX * sprint speedMultiplier).
The last frame is exact stock running[18] (right-foot support,
dX=4, dZ=112 raw, root Y 1057) so the engine run takes over with no
slide. Frame 0 is a zero step. Feet stay planted (no skating); the
lowest foot-mesh point stays at or above FOOT_TOL (-20 raw) in every
frame of all four prisoner anims.
Do not add a second XZ offset on top of the authored travel.

Call after `portAnimExtSync()`:

- `portAnimExtAnim(PORT_ANIMEXT_GUARD_*)` — RAM `ModelAnimation *`
- `portAnimExtGuardIndex(id)` — table-copy index when extras are live
  (`007 || portBunker3Active()`), else `-1`.
- For the kneel loop, also `modelSetAnimLooping`.

Generate and test with:

```
python3 port/tools/anim_prisoner/gen_prisoner.py
python3 port/tools/anim_converter/preview_anim.py --root . --out /workspace/anim_preview \
    --anim guard_surrender_kneel --anim guard_surrender_kneel_loop \
    --anim guard_death_executed --anim guard_surrender_rescue_run
port/tools/anim_prisoner/test.sh
```

A clean Windows Debug build must stay at the baseline warning count (23).

## v25fix port (anim-v25fix, on v26.1)

- Emitted with the engine root (`emitted_frames()` = `root_motion.authored_to_deltas`,
  `root_space="engine"`); `FLOOR` (all Y 0) for `check_stored.py`.
- `guard_death_executed`: `DEATH_ROLL_DEG` 15 -> 0 (the rolled end pose left
  the left upper arm 9.4 cm under the floor in the stored mesh; the stock
  face-down rest lies on it, torso -0.1 cm), plus `_lift_body_mesh` (eased
  root-Y lift, never lowered) where a body mesh vertex went under -1.5 cm
  mid-fall (was -6.4 cm at f52). Stored body/foot min -1.56 cm.
- `guard_surrender_rescue_run` is in `check_stored.TRAVEL_OK` (it ends in
  the stock run handoff step, dZ 112 raw). Verified on the stored C data:
  peak 25.62 eu/frame > Bond 25.44, last frame joints identical to stock
  running f18 (0.0 deg), last root step (4, 112) = stock f18.
