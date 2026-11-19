# anim_b3bond — Bond's Bunker 3 intro (third person), ids 56-58

Bond's B3 body: snowbond + headbrosnansnow (`bondkit.py`: posekit on the
snowbond bones, upper-arm seam vertices via `anim_b3guard/meshsplit.py`).
The engine multiplies a Bond anim's root translation by his pov 1.0438
(chr_b.c `modelSetAnimTranslationScale`), so the generator authors in true
model units and stores root / 1.0438. Hide the held weapon for all three.
Pads re-checked against the committed Bunker 3 geometry **9f7280a**
(designer-b3-standalone on ef70147: `docs/bunker3_names.json`,
`docs/b3_meta.json`, `layout.py`): the rope anchor now sits on the crown rim
(-1900, 692, 1131), so the drawn rope (foot ring z 1058) leans 73 BG toward
the rock over its 352 BG; the rope_land hands follow that line, the body
slides back with it and the IK keeps every limb >= 4 cm off the rock face
(23 cm behind the rope at pelvis height). The S3_rope_foot pad is z 1055
(3 BG off the drawn foot ring); S3_start and S3_grate_tower are unchanged.

| id | enum | frames | built on (stock, read-only ROM data) |
|----|------|--------|--------------------------------------|
| 56 | `PORT_ANIMEXT_BOND_B3_ROPE_LAND` | 100 | idle_unarmed f0 (end pose), draw_one_handed_weapon_and_stand_up f0 (absorb depth), surface_vent_jump (drop/landing timing), walking_unarmed (step cadence of the turn) |
| 57 | `PORT_ANIMEXT_BOND_B3_GRATE_CROUCH` | 48 | the stand-up of draw_one_handed_weapon_and_stand_up (f65-96) played backwards, ends on its f0; starts on idle_unarmed f0 |
| 58 | `PORT_ANIMEXT_BOND_B3_VENT_CRAWL` | 40 loop | no stock crawl: walking_unarmed cadence (2-beat diagonal gait, eased swing beats, planted stance), posture keyed from one solved key, stiff, no secondary motion |

* `gen_b3bond.py` — generator (deterministic; IK per frame with scipy).
* `test_b3bond_stored.py` — checks on the stored C data with Bond's mesh.
* `preview_bond.py` — stick + silhouette previews (`/workspace/anim_preview/`).
* `test.sh` — regenerate + compare, stored checks, style metrics, C harness.
