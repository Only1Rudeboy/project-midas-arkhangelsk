# anim_bunk: Bunker 3 lower-bunk guard anims (v25fix stage 3)

| id | enum | getter | frames | loop |
|---|---|---|---|---|
| 52 | `PORT_ANIMEXT_GUARD_BUNK_LIE` | `portAnimExtAnim(PORT_ANIMEXT_GUARD_BUNK_LIE)` | 160 | yes |
| 53 | `PORT_ANIMEXT_GUARD_BUNK_WAKE` | `portAnimExtAnim(PORT_ANIMEXT_GUARD_BUNK_WAKE)` | 115 | no |

Geometry (designer-bunker3, geom.py `f_bunks`, 1 BG = 1.8542 cm):
lying surface 32 BG = 59.3 cm, upper bunk underside 80 BG = 148.3 cm
(89 cm head clearance), bunk 62 x 134 BG, stand-up pad 52 BG = 96.4 cm to
the side on the floor.

## Placement (Main)
- chr ground = the bunk's floor (pad y - 32 BG); root X/Z = bunk pad X/Z.
- chr facing the FOOT end (= -head; heading `atan2(-h.x, -h.z)`).
- Only bunks with `standup_side == (h.z, 0, -h.x)` (stand-up on the
  guard's left): K1_bunk1/3/5/7. Mirrored bunks do not fit.
- BUNK_WAKE starts on BUNK_LIE f0, turns the root -90 deg and travels to
  the stand-up pad; it ends in stock idle there, facing standup_side.

## Files
- `gen_bunk.py`: generator (writes `port/src/port_anim_guard_bunk_*.c`).
- `solve_keys.py wake`: offline per-frame IK of the sit-up (head under the
  upper bunk, hands beside the hips, legs over the edge); writes
  `bunk_wake_track.json` (~40 s). gen_bunk crossfades it onto the edge
  perch and smooths it per joint on rotations.
- `test_bunk_stored.py`: checks on the stored C data (platform/upper bunk
  penetration, mattress contact, perch, end pad and feet, joint speed
  <= 25 deg/frame and engine euler-lerp error <= 5 deg).
- `test.sh`: all of the above plus the anim_converter C harness.
