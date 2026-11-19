# anim_heavy — HEAVY_WALK (id 59), Bunker 3 heavy MG guards

`PORT_ANIMEXT_GUARD_HEAVY_WALK` (loop, 56 frames = 1.87 s per two steps at
30 fps). Built on the stock `walking` cycle (37 f; ROM data read-only):
resampled to 1.5x the cycle time, stride 0.85x, trunk 7 deg forward, head
up 6 deg, knees 5 deg softer, elbows bent 12 deg, arm swing halved, bob
1.35x with the pelvis 3 cm lower. Same key poses and the stock's own
timing shape, so the Rare style metrics stay those of the stock walks
(jerk 0.24 vs walking 0.18 / walking_unarmed 0.23, no held frames like the
stock). Stance feet are locked by leg IK (sole on the floor, heel-toe
roll), root travels +Z 21.2 raw/frame (1188 raw / cycle; the stock walk
47 raw/frame). Play it like the stock walk; Main sets the chr move speed
from the root travel.

* `gen_heavy.py` — generator (deterministic). Uses `anim_b3guard/posekit.py`.
* `test_heavy_stored.py`, `test.sh` — checks on the stored C data + C harness.
