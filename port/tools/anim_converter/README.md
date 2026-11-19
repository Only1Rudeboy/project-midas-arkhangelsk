# Animation converter

Decode stock GoldenEye character animations (16-joint guard / player_gait
skeleton) to JSON, and encode that JSON back to the exact N64 byte format.

## Format (stock)

Two ROM segments, rebuilt here from `assets/animationtable_data.c` and
`assets/animationtable_entries.c` (byte-exact big-endian N64 images):

- `animation_data` (`0xE7E0`): 0x14-byte `ModelAnimation` header, four
  6-byte root-motion descriptors (`bitOffset`, `bitCount`, pad,
  `valueOffset`), and the root-motion bitstream (X/Y/Z/yaw).
- `animation_entries` (`0x169EC0`): per-frame joint bitstreams. Character
  anims are **68 bytes/frame** (15 unique joint starts × 3 Euler angles ×
  typically 12 bits, left-justified into a u16). Aircraft anims (5 B/frame)
  are out of scope.

Bit packing matches `src/game/model.c`:
`modelAnimReadRootMotionValue` and `modelAnimReadBitsAsU16Angle` (MSB-first
within each byte). Root values are sign-extended, then `valueOffset` is
added. Joint angles are stored in the high `angle_bits` of a u16.

The 16 joints and `mtxA`/`mtxB` flip pairs are those of
`assets/embedded/skeletons/guard.inc.c` and `player_gait_object.inc.c`.

## Tool

```
python3 port/tools/anim_converter/animfmt.py --root . decode death_neck -o death_neck.json
python3 port/tools/anim_converter/animfmt.py --root . encode death_neck.json -o /tmp/death_neck
python3 port/tools/anim_converter/animfmt.py --root . roundtrip death_neck idle walking
```

The same codec is also in `animfmt.c` / `animfmt.h` (used by the tests; a
later runtime hook can pack a new anim into a RAM `ModelAnimation` with
`address` bit `0x80000000` set so `loadAnimationFrame` does not `romCopy`
from the ROM entries segment).

## Runtime registration

`port/src/port_animext.c` can copy `animation_table_ptrs1` and append extra
animation pointers to that copy. The ROM table is never written.

The extra RAM-resident character deaths (address bit `0x80000000`) are
always active on 007: `portAnimExtSync()` appends one extra `StruckAnim`
entry per applicable animation to a **copy** of the matching per-hit-part
death lists in `g_HitReactionTable` (legs, head, chest, pelvis, arms).
There is no on/off switch; `portAnimExtSetEnabled` is a no-op. Stock
`StruckAnim` arrays are never written. Other body parts are unchanged.
The game's normal random pick among that part's animations may then
choose an extra. Non-007 restores the stock pointers. Sync is called
from the existing stage-load hook in `port/src/roc_hooks.c` (no `src/`
edits).

Six general (non-death) guard animations are also appended to the table
copy on 007, but they are **not** added to any death or hit list and do
not change NPC behavior. The NPC bot (or Main) can play them later via:

- `portAnimExtAnim(PORT_ANIMEXT_GUARD_*)` — RAM `ModelAnimation *`,
  valid after `portAnimExtSync()` on any difficulty (init always runs).
- `portAnimExtGuardIndex(id)` — the appended `animation_table` copy
  index, or `-1` if the id is not a general guard anim or the extras
  have not been registered yet (non-007, or install failed).
- `portAnimExtIsGuardAnim(id)` — 1 for the six general ids.

Stable ids (`PORT_ANIMEXT_GUARD_FIRST` .. `+ PORT_ANIMEXT_GUARD_COUNT`):
`GUARD_LOOKAROUND`, `GUARD_STRETCH`, `GUARD_CHECK_WATCH`,
`GUARD_SCRATCH_BORED`, `GUARD_FLINCH_CHEST`, `GUARD_FLINCH_LEG`.

## Tests

```
port/tools/anim_converter/test.sh [OUT]
```

Python round-trip of `death_neck`, `death_forward_face_down`, `idle`,
`walking`, then the C codec and the append skeleton at O0, O2, and
ASan+UBSan. The append tests also cover the extra deaths: on 007 each matching
per-hit-part list copy gains its extra entries (once); other parts and
the stock arrays stay unchanged; non-007 stays stock. There is no on/off
switch — extras are always active on 007.
Not the game. No ROM file is required (the compiled-in asset C arrays
are enough).

## Loop flag (`portAnimExtIsLoop`)

The stored animext anims carry no loop flag (`unk07 = 0`), so the engine
would hold a looping anim on its last frame. `s32 portAnimExtIsLoop(s32 id)`
returns 1 for the cycles (play frame 0 again after the last frame) and 0 for
one-shots and invalid ids. It is driven by the `s_anim_loop` table in
`port_animext.c`, which must list exactly the enum entries commented
`/* N loop */` (`test_loop_table.py`, run by `test.sh`). Loops (20):
35 BODY_DRAGGED, 36 DRAG_BODY, 38 WATER_WADE, 39 WATER_SWIM,
41 WATER_STRUGGLE, 43 SIT_IDLE, 44 SIT_DOZE, 49 SURRENDER_KNEEL_LOOP,
52 BUNK_LIE, 54 SMOKE_IDLE, 58 BOND_B3_VENT_CRAWL, 59 HEAVY_WALK,
60 WORKBENCH, 62 LOCKER_RUMMAGE, 63 COLD_CORNER, 64 MAPTABLE,
69 AIM_UP, 70 FLASHLIGHT_UP, 71 LIMP, 72 SHOULDER_HOLD.
Checked from the stored data (Python and `test_animext.c`): each loop's
last frame turns into f0 by no more than its own largest frame step + 3 deg
and at most 15 deg on any euler channel (max seen 12.3, WATER_STRUGGLE);
one-shots that do not end on their start pose differ by 80+ deg. The
one-shot idles that end on stock idle f0 (27-31, 37, 65-68) are not loops:
they hand back to the stock idle.

A clean Windows Debug build of the port (mingw-i686, `GE_VIDEO=ON`,
`GE_ROMDATA_FALLBACK=OFF`) must stay at the baseline warning count (23).
`port_animext.c` is picked up by the existing `port/src/*.c` glob; it is
not added to `ge_warncheck`.

## Preview (stick figure)

```
python3 port/tools/anim_converter/preview_anim.py --root . --out /workspace/anim_preview
```

Renders each named animation (default: the five new deaths) as a GIF
(side + front capsules, ground line) plus an 8-frame contact sheet into
`--out/<name>.gif` and `--out/<name>_sheet.png`. Use `--anim NAME` to
select one (repeatable). Joint origins and parenting come from the
oliveguard model tree; Euler and root motion use the same matrix path as
`model.c` / `matrixmath.c`. Playback is 30 fps (stock death speed 0.5 at 60 Hz).

## Golden Gun headshot stage 3

On 007, a Golden Gun / Golden PP7 headshot still uses `death_golden_headshot`
(not on the HIT_HEAD list) plus the stage-2 neck stump. Stage 3 replaces the
tinted grey dust billboards with generated flesh/skull gib meshes: they are
port-side physics particles with gravity, a floor bounce, a settle, and a
fade. A generated 32x32 blood texture (ROM untouched; source is
`gen_golden_s3.py`) is applied to the stump cut face, the flesh gibs, and a
floor pool under the body. The hanging shreds get a light gravity swing.
Hooks stay in `chrTick` / `chrRenderProp`. The insertion for Main in
`triggered_on_shot_hit` is unchanged.

