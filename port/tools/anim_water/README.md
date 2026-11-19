# Guard water animations (Caverns flood, v26)

Guard-side only (no Bond hands, no AI, no buoyancy). The NPC bot plays
them through the existing getter API; they are never added to
hit-reaction lists. Main owns water depth and buoyancy. Offline only:
the game is never started and the ROM is not modified.

| Name | Getter id | Playback | When to play (d = water depth at the feet, world cm) |
|---|---|---|---|
| `guard_wade` | `PORT_ANIMEXT_GUARD_WATER_WADE` | loop | 15 ≤ d < 153 cm (NPC: slower from 100 cm). Character still walks on the flooded floor. ~2.0 engine units/frame. Preview water line is at ~125 cm (chest). |
| `guard_swim_surface` | `PORT_ANIMEXT_GUARD_WATER_SWIM` | loop | d ≥ 153 cm and the head has air. Breaststroke, head at the surface, ~2.5 engine units/frame (pulsed with the kick). |
| `guard_climb_out` | `PORT_ANIMEXT_GUARD_WATER_CLIMB_OUT` | one-shot, ends idle | Swimming, ledge at most 45 cm above the water. Hands plant, pull up, knee up, stand. Root Y performs the climb. |
| `guard_swim_struggle` | `PORT_ANIMEXT_GUARD_WATER_STRUGGLE` | loop | Head under water (`ground + chrheight − 10 < w`). Reaching up, no XZ travel, root Y neutral. Play for the 10 s air timer (`F20_GUARD_AIR` = 600 ticks). |
| `death_drown` | `PORT_ANIMEXT_GUARD_WATER_DROWN_DEATH` | one-shot, ends limp | After the air timer. Struggle weakens, body goes limp, face-up float pose. Root Y is neutral on every frame; Main's buoyancy sinks or floats the corpse. No ground contact. Not a hit-reaction death. |


These animations use the shared 16-joint `SKELETON(guard)` and the same
animation table as the olive and trev guards. Caverns scientists chr 73, 74
and 75 are body 35 (`techman`), which also uses `SKELETON(guard)` and scale
1.0, so the getters work for them without a second set of anims.

Call after `portAnimExtSync()`:

- `portAnimExtAnim(PORT_ANIMEXT_GUARD_*)` — RAM `ModelAnimation *`
- `portAnimExtGuardIndex(id)` — table-copy index when extras are live
  (`007 || portBunker3Active()`), else `-1`. In Bunker 3 that includes
  the water ids, the takedowns, the sit ids, and the death extras.
  Outside Bunker 3, off 007, everything stays stock / `-1`.
- For the three loops, also `modelSetAnimLooping`.

Root X, Z and yaw are stored as engine per-frame deltas (Y is absolute),
matching `model.c`. The XZ delta of frame *f* is rotated by the facing as
of frame *f-2*. Frame 0 of a one-shot is a zero step; travel loops use a
wrap-around step like stock walking; `guard_swim_struggle` wraps at 0.

Stored values are raw s16 anim units. The engine then multiplies
translation by `model->scale * anim_translation_scale`. Typical guards
use 0.1, so engine units = 0.1 * raw. Stock running is at most 12.6
engine units/frame.

**Root Y.** `death_drown` and `guard_swim_struggle` hold root Y at the
idle value (1083 raw) on every frame; Main's buoyancy owns world Y.
`guard_wade` and `guard_swim_surface` only bob around that height.
`guard_climb_out` is the exception: its authored scene has water at raw
Y=400 and a ledge at Y=850 (45 cm / 450 raw above the water). Root Y
starts at the surface and rises to a standing pose on the ledge. Main
should start that anim when the character is at a ledge at most 45 cm
above the water; do not add a second Y climb on top of the animation.

Generate and test with:

```
python3 port/tools/anim_water/gen_water.py
python3 port/tools/anim_converter/preview_anim.py --root . --out /workspace/anim_preview \
    --anim guard_wade --anim guard_swim_surface --anim guard_climb_out \
    --anim guard_swim_struggle --anim death_drown
port/tools/anim_water/test.sh
```

A clean Windows Debug build must stay at the baseline warning count (23).
