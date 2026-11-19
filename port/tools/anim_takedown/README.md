# Stealth-takedown guard animations

Guard-side only (no Bond hands, no AI). The NPC bot plays them through the
existing getter API; they are never added to hit-reaction lists.

| Name | Getter id | Playback |
|---|---|---|
| `takedown_neck_victim` | `PORT_ANIMEXT_GUARD_TAKEDOWN_NECK` | one-shot, ends lying |
| `takedown_choke_victim` | `PORT_ANIMEXT_GUARD_TAKEDOWN_CHOKE` | one-shot, ends lying |
| `body_dragged` | `PORT_ANIMEXT_GUARD_BODY_DRAGGED` | loop, limp corpse |
| `guard_drag_body` | `PORT_ANIMEXT_GUARD_DRAG_BODY` | loop, bent-over backward walk |
| `guard_find_body` | `PORT_ANIMEXT_GUARD_FIND_BODY` | one-shot, ends in idle |

Call after `portAnimExtSync()`:

- `portAnimExtAnim(PORT_ANIMEXT_GUARD_*)` — RAM `ModelAnimation *`
- `portAnimExtGuardIndex(id)` — table-copy index when extras are live
  (`007 || portBunker3Active()`), else `-1`. In Bunker 3 that includes
  every general guard id (takedowns, water, sit) and the death extras
  (hit-reaction appends, explosions, choke, golden headshot, Bond
  deaths). Outside Bunker 3, off 007, everything stays stock / `-1`.
- For the two loops, also `modelSetAnimLooping`.

Detection is `portBunker3Active()`, not a stage id (Bunker 3 reuses
the Bunker 2 stage). This module only queries the flag. Main wires
`portBunker3SetActive` to the new Mission Select slot and must set it
before the existing `portAnimExtSync()` call in
`portPartCacheStageLoaded` (`port/src/roc_hooks.c`), or call Sync
again after. Until designer `port_bunker3.c` / `.h` land, a removable
stub (`port/src/port_bunker3_stub.c` and a minimal `port_bunker3.h`,
default 0) keeps the build linking; delete both on integration
(replaced by designer `port_bunker3`).

Root X, Z and yaw are stored as engine per-frame deltas (Y is absolute),
matching `model.c`. The XZ delta of frame *f* is rotated by the facing as
of frame *f-2* (`modelSetAnimFrame2WithChrStuff` / `modelTickAnim` at
speed <= 1). Frame 0 of a one-shot is a zero step; looping anims use a
wrap-around step like stock walking.

Stored values are raw s16 anim units. The engine then multiplies
translation by `model->scale * anim_translation_scale`. Typical guards
use 0.1, so engine units = 0.1 * raw. That is the unit Main's
`rootmotion_v25` harness checks. Stock running is at most 12.6 engine
units/frame; the two drag loops are authored at 30 raw = 3.0 engine
units/frame. Generate with:

```
python3 port/tools/anim_takedown/gen_takedown.py
python3 port/tools/anim_converter/preview_anim.py --root . --out /workspace/anim_preview \
    --anim takedown_neck_victim --anim takedown_choke_victim \
    --anim body_dragged --anim guard_drag_body --anim guard_find_body
port/tools/anim_takedown/test.sh
```

Offline only. The game is never started. The ROM is not modified.

## v25fix (on v26-flood)
- Encoded with the BASE-fixed encoder; root stored as engine per-frame
  deltas (`emitted_frames`, `root_space="engine"`), checked on the STORED C
  data by `anim_converter/check_stored.py` (FLOOR = 0 for all five).
- Root Y jump fixed: `takedown_neck` f64 and `takedown_choke` f92 keys used
  pin "none" (root snapped back to the idle key height: 64 cm at f65, 57 cm
  at f93); they now use pin "floor" (max |dY| 7.2 / 4.1 cm per frame).
- LIE_BACK arms rest on the floor (right upper arm was 17.5 cm under it,
  left hand 33 cm above it).
- Foot mesh on the floor every frame: `_lift_feet_mesh` (victims go up onto
  the toes while grabbed, eased root lift) then `plant_floor` (ankle turn).

## v25fix review: guard_drag_body feet

The feet skated with the pelvis (the planted ankle slid up to 46 raw/frame,
the right foot never touched the floor, the shins lay on the floor with
the pelvis at 46-56 cm). The legs are now re-solved by IK onto a
foot-locked backward shuffle (`_drag_feet_locked`): pelvis 30 cm higher
(81-83 cm, 1 cm step bob), the trunk / arms re-reach so the hands keep the
authored grip points (minus the old 10 cm bob), each foot steps twice per
32 f cycle (48 cm per step at the unchanged 30 raw/frame), 8 f planted,
8 f swing. Footstep contacts f0 R, f8 L, f16 R, f24 L. Root path, speed
and loop length unchanged; body_dragged unchanged.
