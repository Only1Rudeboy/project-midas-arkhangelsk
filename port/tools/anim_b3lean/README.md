# anim_b3lean: GUARD_SMOKE_LEAN (76)

| id | enum | getter | frames | loop | built on |
|---|---|---|---|---|---|
| 76 | `PORT_ANIMEXT_GUARD_SMOKE_LEAN` | `portAnimExtAnim(76)` | 256 | yes | stock `idle` (legs / right arm), set-54 cigarette keys, crate lean |

S3_smoker (LD f4f42dc, approved). Play on the pad, facing its look. The
anim is registered but unwired: Main hooks the smoker when he wants 76
instead of 54. Gate unchanged (`007 || portBunker3Active()`).

- Lean: shoulder blades on the crate front plane (12 BG behind the root,
  within 1.5 BG, no penetration). Feet planted (FOOT_TOL -20 raw).
- Smoke: lift / drag / exhale like 54 (puff f52-66).
- Warm-hands break toward the chimney, then back.
- Thermos sip: turns left ~90 deg, left hand on the thermos (within 2 BG),
  lifts to the mouth (joint 3 + (0,-20,135)), puts it back on the same
  spot. Puff f208-224. Prop: `portAnimExtThermosAttach(id, frame, out_pos)`.
- Break frames: f0-16, f66-80, f124-132, f250-255 (lean rest).
- 10 raw = 1 cm; 1 world BG = 18.542 raw (idlekit).

`test.sh` regenerates the C data, runs `test_b3lean_stored.py` and the
anim_converter harness. Preview: `preview_lean.py`.
