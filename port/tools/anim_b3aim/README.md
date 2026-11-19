# Bunker 3 aim-up pair (ids 69-70)

Offline only, not tested in game. `gen_b3aim.py` writes
`port/src/port_anim_guard_aim_up.c` / `port_anim_guard_flashlight_up.c`;
`test.sh` regenerates and compares them, runs `test_b3aim_stored.py` on the
stored data, the style metrics, the footstep check and the anim_converter
C harness (O0 / O2 / ASan+UBSan). Gate: the existing animext rule
(extras live = 007 || portBunker3Active(), solo): `portAnimExtGuardIndex()`
is -1 otherwise; `portAnimExtAnim()` always returns the data.

| id | enum | frames | loop | stock bases |
|----|------|--------|------|-------------|
| 69 | `PORT_ANIMEXT_GUARD_AIM_UP` | 163 (5.4 s) | yes | fire_standing_aiming_down_sights f60 (stance + two-hand hold), idle (trunk breathing, loop length), look_around (held-extreme scan) |
| 70 | `PORT_ANIMEXT_GUARD_FLASHLIGHT_UP` | 163 (5.4 s) | yes | same as 69 (same back bend), left hand holds a torch |

Both: trunk arched back (BACK -13 deg over the ADS stance), head up
(NECK -34), gun ~55 deg up (51.9-58.0 AIM_UP, 50.9-59.0 FLASHLIGHT_UP with
the slow scan; FLASHLIGHT_UP scans wider: +-15 deg yaw). Root fixed, feet
static in the ADS stance (no footstep contacts). One shared bend: BACK /
NECK pitch identical every frame in both (tested).

AIM_UP: the ADS hold rides the trunk and turns up about a point 30% from the
rear (left) hand toward the forward (right) hand, 14 cm to his left, 4 cm
down, 14 cm forward; the left hand stays rigid to the gun (slid 11 cm up the
gun so it does not sink into the chest). FLASHLIGHT_UP: right hand holds
the rifle as in AIM_UP, the left fist holds a torch beside the fore-end
(16 cm to his left of the barrel, 33 cm behind the right hand, beam
parallel to the barrel). At 55 deg, straight "under" the barrel points into
the chest, so the torch sits beside the barrel instead.

## Getter

`s32 portAnimExtLightRay(s32 id, f32 frame, f32 *origin, f32 *dir)`:
for `PORT_ANIMEXT_GUARD_FLASHLIGHT_UP` it fills the torch lens origin (chr
local raw: +Z facing, +X his right, floor y 0; 10 raw = 1 cm) and the unit
beam direction (chr local) at `frame` and returns 1. Because it's a loop the
frame is wrapped (163 = f0, -1 = f162), linear between frames, and the last
frame blends into f0. Any other id: zeros, returns 0. Either pointer may be
NULL. Table: `port_anim_guard_flashlight_up_ray[163][6]` (origin xyz,
dir xyz * 16384), computed from the stored data as the game decodes it.
At f0: origin (-248, 1464, 163), dir (-0.002, 0.819, 0.573). To place it
in the world, transform with the chr's model matrix like a bone position.

## Break frames

Any frame. The only contacts are the gun and torch held in the hands; the
loop seam is a normal frame step (last -> f0 2.2 deg). f0 / f162
(scan centred) blend most cleanly into idle or fire.

## Loop flag

Both are loops: `portAnimExtIsLoop()` returns 1 (loop table + `/* N loop */`
enum comments).
