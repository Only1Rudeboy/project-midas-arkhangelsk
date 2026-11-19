# anim_b3guard: Bunker 3 guard anims (v25fix stage 4)

| id | enum | getter | frames | loop | built on (stock, ROM read-only) |
|---|---|---|---|---|---|
| 54 | `PORT_ANIMEXT_GUARD_SMOKE_IDLE` | `portAnimExtAnim(PORT_ANIMEXT_GUARD_SMOKE_IDLE)` | 163 | yes | `idle` frame for frame (body, legs, right arm + rifle exact); left-hand gesture timed on `coughing_standing` / `yawning` |
| 55 | `PORT_ANIMEXT_GUARD_GRATE_REACT` | `portAnimExtAnim(PORT_ANIMEXT_GUARD_GRATE_REACT)` | 32 | no | starts on `idle` f0, head snap timed on `look_around` (f18-26), startle on `hit_left_shoulder`, ends ON `look_around` f17 |

## SMOKE_IDLE (S3_smoker, 00 Agent + 007)
Root fixed on the pad (X/Z/yaw deltas 0 every frame, root Y = stock idle).
Timeline: rest f0-19, lift to the lips f20-30, drag f30-44 (chest rises),
lower f44-54, head back + exhale f52-70 (smoke puff), ash flick f104-112.
Mesh extent from the root (local +X = his right, +Z = facing), BG:
X -16.3..+19.1, forward 21.6, behind -9.3 over the whole loop (stock idle:
-15.6..+19.1, 21.3, -7.5). No cigarette model exists in the stock props.

## GRATE_REACT (fighters in the room of a fallen grate; not the smoker)
f0 = stock idle f0; f0-5 head-only glance up (neck only, f0-8), f8-11
startle (knees dip 3.5 cm), half step back f10-18 (RT then LF, 4 cm lift)
into the look_around stance, rifle pitched 32 deg up at f16, settle, f29-31
= stock look_around f17. Chain: `modelSetAnimation(look_around, flip, 17,
0.6, 0)` (the stock chrlvActorLookFlustered search entry).

## Files
- `gen_b3guard.py` generator; `b3keys.py` key helpers; `posekit.py` FK/IK.
- `solve_smoke.py`, `solve_grate.py` offline key solves -> `*_keys.json`.
- `test_b3guard_stored.py` checks on the stored C data; `test.sh` all + the
  anim_converter C harness. `../anim_converter/style_rare.py` Rare-style
  metrics vs the stock anims.
