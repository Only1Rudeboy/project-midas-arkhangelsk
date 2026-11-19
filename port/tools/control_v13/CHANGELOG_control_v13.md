# control_v13 (room 93 fans: finer 3D mesh, real duct, wobble-free spin)

Builds on control_v12 (6883c13). Rudi's wish (2026-11-10): the two spinning fans in
room 93 get a finer mesh, turn without shaking/imbalance, and show real depth (a real
duct, not a 2D texture). Runtime only (port_controlpatch.c + the portControlVtxSeg hook
in src/game/bg.c), all difficulties like the room itself; stock ROM untouched.
This directory supersedes control_v12/: use control_v13/test.sh.

## Fans
- fan13.py: round bezel (collar, chamfer, rolled lip, 32 segments), a real round duct
  r 20, 50 units deep into the unit, baked darkening toward the back, stator struts,
  motor can, dark back plate; fine guard grille (5 round wires, 16 spokes, centre badge);
  rotor = spinner + hub + 7 twisted, cambered blades with thickness (48 -> 24 deg pitch).
- Per fan 1298 static + 532 rotor triangles (3660 in the tail, both fans).

## Wobble cause and fix
- Cause (v9..v12): the rotor vertices were rotated and re-rounded to whole BG units
  every tick (up to 0.7 units error at r 18.5), the angle only stepped on whole 60 Hz
  fields, and the draw could race the in-place vertex writes.
- Fix: fans live in a matrix tail of room 93's DL (after G_ENDDL, invisible to BG
  walkers), vertices 16x finer around each fan centre, drawn under a per-frame G_MTX;
  the rotor turns rigidly about the exact hub axis. Room 93's vertex segment points at a
  per-frame snapshot (portControlVtxSeg). Fan angle on the fractional tick delta.

## Release
- test.sh with the real ROM: generated header reproducible, fan geometry check
  (clearances, no room geometry in the ducts), O0 / O2 / ASan+UBSan all PASS incl. all
  v7..v12 tests; turret coverage unchanged (93 standing 1698/2312, crouched 1590/2312,
  85 door open 161/874); fan rotor error max 0.0032 units, centroid drift 0.
- Windows build (build_win, Debug, mingw-i686, GE_VIDEO=ON, GE_ROMDATA_FALLBACK=OFF).
- No preview images (Rudi checks in-game).
