# Hit reactions (ids 71-75)

Offline only, not tested in game. `gen_b3react.py` writes
`port/src/port_anim_guard_{limp,shoulder_hold,reload,duck,head_turn}.c`;
`test.sh` regenerates and compares them, runs `test_b3react_stored.py` on the
stored data, the style metrics, the footstep check and the anim_converter
C harness (O0 / O2 / ASan+UBSan). Gate: the existing animext rule (extras
live = 007 || portBunker3Active(), solo): `portAnimExtGuardIndex()` is -1
otherwise. None of them is placed on a hit list: Main picks them.

| id | enum | frames | loop | stock bases |
|----|------|--------|------|-------------|
| 71 | `PORT_ANIMEXT_GUARD_LIMP` | 60 (2.0 s) | yes | walking (re-timed, hurt-leg stance half 42% of the cycle, stiff right knee, short right swing), heavy-walk foot locking |
| 72 | `PORT_ANIMEXT_GUARD_SHOULDER_HOLD` | 60 (2.0 s) | yes | hit_left_arm f73 (stance, trunk, cradled left arm), idle (trunk breathing) |
| 73 | `PORT_ANIMEXT_GUARD_RELOAD` | 84 (2.8 s) | no | idle (start / end, legs frame for frame), extending_left_hand (left-arm reach timing); no stock rifle reload exists (only pistol cocking) |
| 74 | `PORT_ANIMEXT_GUARD_DUCK` | 50 (1.67 s) | no | hit_neck (timing: ~10 cm down in 6-9 f, BACK +14, hold, up by ~f45), idle (start / end, arms + rifle) |
| 75 | `PORT_ANIMEXT_GUARD_HEAD_TURN` | 72 (2.4 s) | no | look_around / startled_and_looking_around (head leads the trunk), idle (arms + rifle, start / end) |

LIMP: right leg hurt; for a left leg hit play it flipped (the stock anim
flip). Root travels +Z ~12.3 raw/frame (735 raw per 60 f cycle; stock
walking 47 raw/frame), stance feet locked (skid <= 13.5 raw/frame, stock
walking 92). Single support right 11 f vs left 18 f, right knee range 38
deg vs left 59 (stiff), trunk lurches over the hurt leg in its stance.
Footsteps: f1 R, f26 L.

SHOULDER_HOLD: after a LEFT arm / shoulder hit. The rifle hangs on the
right hand in GE, so a right-arm hit has no one-handed fire (flipping
would move the gun into the cradled hand); use stock there. Left arm =
stock hit_left_arm f73 cradle; rifle one-handed at the shoulder, level,
fired at f6, f26, f44 (muzzle up to 11 deg, 3 cm back, settles in 8 f).

RELOAD: the right hand cants the rifle (35 deg roll, 12 deg muzzle down),
the left hand drops the mag at the receiver (sound cue f14), takes a fresh
one from the left belt pouch (f28-32), seats it (f43), slaps it (f49) and
goes back on the gun (f64). Starts and ends on stock idle f0.

DUCK: near miss. Drops 11 cm by f7, trunk +18, head ducked and turned away
from his right, holds, back up by f40. Feet planted. Starts and ends on
idle f0.

HEAD_TURN: noise to his RIGHT (left: play flipped). The head reaches 45 deg
at f9, the trunk at f30, the pelvis / root at f37. Three steps (R f20-32,
L f33-47, R f48-58; contacts f31 R, f47 L, f58 R). Ends on stock idle f0
with root yaw +90 (the engine root motion turns the chr; Main's facing
must follow).

## Break frames

- LIMP: any frame; cleanest in double support f0-11, f23-39, f58-59.
- SHOULDER_HOLD: between kicks f0-5, f14-25, f34-43, f52-59.
- RELOAD: f0-8 and f61-83 (left hand on the gun). Breaking in between
  leaves the left hand off the gun / the mag half done.
- DUCK: f0-3, f35-49 (root within 1.5 cm of idle height).
- HEAD_TURN: f0-3 (before the head moves), f59-71 (feet planted facing
  the noise, root yaw 90).

## Loop flag

LIMP and SHOULDER_HOLD are loops (`portAnimExtIsLoop()` 1); the others 0.
