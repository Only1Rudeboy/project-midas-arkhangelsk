# control_v12 (points 1-5)

Builds on control_v11 (c7481f2). All runtime extras for room 93 / the roof gun only,
all difficulties, through port/src/port_controlpatch.c; GE_ROMDATA_FALLBACK=OFF.
This directory supersedes control_v9/ (generator) and control_v11/ (tests): their
test.sh regenerate the v9 header and no longer match; use control_v12/test.sh.

## Point 1: hatch / lift sounds (branch v12-sound, merged)
- Worked on branch v12-sound (da9978d), merged into train-v1 in 55364f2 (clean
  auto-merge); details in port/tools/control_v12_sound/CHANGELOG_control_v12_sound.md.
- Bolt clack DOOR_LOCK_SFX 222 at t30, hydraulic hiss GAS_LEAK_SFX 193 t30..t234,
  carriage motor CAMERA_ZOOM_LOOP_SFX 255 t114..t234 (pitch 0.45..0.70), positional,
  game sfx volume applies; off outside rooms 93/85, paused, dead, fail-closed.
- The sound tests now run in the v12 suite (59ffc64): test.sh extracts sfx.ctl from
  the ROM and passes it to test_runtime.

## Release
- Full suite port/tools/control_v12/test.sh with the real ROM: O0 / O2 / ASan+UBSan,
  128 PASS lines each + "ALL control_v12 runtime tests PASS"; generated header
  reproducible; clearance 34 checks + barrel range + destroyed-gun poses all clear.
- Windows build (build_win, Debug, mingw-i686, GE_ROMDATA_FALLBACK=OFF): first real
  compile of the propobj.c hooks (portControlGunAim / GunTilt), no fix needed, 0 warnings.

## Point 3: hatch-leaf hydraulic cylinders (done)
- generate.py: four single-stage cylinders (yellow body, steel gland, chrome rod),
  one at each end of each leaf, in the 5-unit end gaps between leaf ends and the
  shaft's south/north walls. Body pivots on a wall lug A (-1246.5, 303.5) (east:
  mirrored about the seam), rod eye on a pin on a lug at the leaf end, 8.5 units
  from the hinge, 1 unit under the leaf top. Planar mechanism, all pivots parallel
  to the hinge axis. Length 18.17 closed -> 26.44 open (stroke 8.27; the first
  ~10 deg pass a flat dead centre, at most 0.19 shorter). Body 15.8 long, rod 14.6
  (>= 3.9 inside the body when extended, rear end clear of the pivot when retracted).
- Sills cut back to x -1243..-1203 so the cylinders lie in open slots and can be
  seen from the room ("so one understands the mechanics").
- New animation groups 9-12 (cyl_w_body, cyl_w_rod, cyl_e_body, cyl_e_rod); lug +
  pin ride with the leaf groups. Header: kCpCyl[2][5] = {A, B0, L0} per side.
- Clearance proof extended: 18 new checks on the rounded runtime vertices
  (every 2 ticks of the swing + closed/open): bodies, rods and rod eyes vs shaft
  (except own wall lug), own leaf (except own pin), other leaf, carriage/ram/bolts/
  beacon, other cylinders, rod eye vs own body; stowed gun (both laterals) and the
  deployed gun at any yaw vs all cylinders. 31 checks total, all clear.
- Runtime: cpCylPose (vector maths, cos/sin/sqrtf) per side per pose, cpPoseVtx
  poses body (turn about A) and rod (slide by the length change, turn about A).
- Event points for the sound/light extras: cpSeqEvent(ev) fires once per run per
  event, in tick order: bolts start/stop, east leaf start, west leaf start, east
  leaf stop, west leaf stop, lift start/stop (kCpSeq ticks 0/30/30/48/96/114/114/234).
  Log: "control_v12: hatch <event> (tick N)".
- Tests (test_runtime.c = v11 + v12): pose check includes the cylinders
  (independent double kinematics), runtime float pose = double kinematics every
  tick, rigidity (body about A, rod about the leaf pin; max 0.656 = rounding),
  rods extend > 8 units, events exactly once on their tick.

## Point 2: lights (done)
- Yellow rotating beacon under the carriage's south-east corner (the parked
  barrel points south-west, so it stays visible from the room): socket on the
  carriage, an 8-sided lens (r 4, 7 high, lamp texture, yellow) as its own group
  13 `carr_beacon`, riding with the carriage. On only while the carriage travels
  (lift phase, ticks 114..234): a bright sector sweeps round the lens at
  1.5 rev/s (cos^2 lobe, 20..100 %); dim amber (15 %) otherwise. Emitter: no
  baked shading, no alarm tint. 50 units from the gun axis; clearance: deployed
  gun at any yaw (10 deg steps, both laterals) clear of the lens, and the lens is
  part of every carriage-vs-shaft/leaves/cylinders check.
- Red alarm light in room 93 while the alarm runs: vertex-colour tint of every
  room-93 vertex (static and moving parts; the two lenses excluded), integer
  transform R*(320+L)/320, G*(1024-18L)/1024, B*(1024-19L)/1024, level L 0..32.
  The level swells 55..100 % once per 1.2 s (0.83 Hz) with faint irregular
  flicker dips (8 %, 12 Hz steps), fades in/out at <= 3 levels per tick; never
  dark, never a strobe (test: 0.8 bright/dark cycles per second).
- cpLightApply replaces cpPanelApply: base colour = generated (panel lamps
  2/5 once the ventilation is shot off) then the tint; self-heals after a room
  reload; only colour bytes are written, only while every static vertex is
  still at its generated place (else: light off, no writes). When the alarm ends
  every colour is restored byte-exact. Also off while the v9 animation is
  fail-closed.
- Logs: "control_v12: alarm: room 93 red alarm light on",
  "control_v12: alarm over: room 93 light restored".
- Tests: exact colours of all static and moving vertices every 7 ticks over 10 s,
  level range / step / swing rate, beacon on exactly during travel and the
  bright lens vertex follows the sweep (cos >= 0.9), reload mid-alarm,
  byte-exact restore, no writes afterwards, 007 panel lamps under the light,
  fail-closed on a foreign static vertex, beacon rides the carriage down.
- Fix during point 2: the beacon group moves with the carriage in runtime,
  tests and renderer.

## Point 4: destroyed roof gun (sparks, smoke, hangs crooked on the carriage)

- Stock destruction is kept unchanged (objExplode: explosion, deformed model,
  PROPSTATE_DESTROYED, no ammo, no more turning). Only OUR gun (s_cpGunRec, once
  active) gets the extras; every other autogun is drawn and ticked stock.
- Never floats, never falls: PROPFLAG2_NOFALL is set the moment it is destroyed
  (its pad flags already never fall); the prop position and yaw stay where the
  carriage put it. The hatch/carriage BG does not move afterwards.
- Pose: the barrel first settles from its last aim to a fixed droop
  (CP_WRECK_PITCH -0.35 rad, 12 ticks), then turn/body/barrel sag about the torn
  turret mount: barrel ~17 deg further down (nose 0.30 rad) and rolled 8 deg
  (0.14 rad, about the level barrel line). Sag k = 1-(1+t/tau)e^(-t/tau),
  tau 6 ticks: critically damped, monotonic, never past the checked final pose
  (the earlier overshoot idea clipped the carriage and was dropped).
- Render hook: one call in the stock PROPDEF_AUTOGUN draw (propobj.c, after the
  yaw node is placed at its joint) -> portControlGunTilt(obj, &mtxs[1]): rotates
  the 3 basis rows only, joint position untouched; no-op for any other object.
  Bullet holes on the gun use the model's node matrices, so they stay on the
  tilted parts (stock); the carriage is BG and no longer moves.
- Effects (stock, only while room 93 or a neighbour is drawn), at the torn mount
  (10 units under the pad), deterministic xorshift seeded at destruction:
  spark bursts = flash (bullet_spark_create type 4, size 16-26) + 4-7 falling
  sparks (bullet_moving_spark_create type 3, size 4-9, cut at floor 0);
  every 0.3-1.5 s in the first 20 s, then every 2-6 s. Smoke puff
  (explosionCreateSmoke type 2) every 2.5 s, then every 5 s.
- Log: "control_v12: roof gun destroyed: hangs crooked on the carriage, sparks
  and smoke (yaw Y, pitch P)".
- Clearance (generate.py check 8, constants read from port_controlpatch.c):
  pitch blend 0/-0.1/-0.2/-0.35 at k 0 and droop + sag k 0.25/0.5/0.75/1.0,
  every 15 deg of yaw, both laterals, gun (non-root) >= 0.9 from deployed
  carriage + beacon + ram, open leaves, cylinders, hatch/mechanism.
- Tests (test_runtime.c wreckTests): detection + NOFALL, pitch blend exact,
  k = formula (2e-3), monotonic, <= 1, fully sagged by 3.3 s, position/yaw fixed
  200 ticks, drawn yaw node = independent double Rodrigues (1e-4), rigid,
  joint fixed, barrel tips down, live gun and other autoguns untouched, effect
  types/sizes/speeds/room/floor/position, rates busy and late, none while room 93
  is not drawn, cleared on level reset.
- Previews 22-25 (sag sequence, final pose at 6 yaws, section live vs destroyed,
  spark paths + smoke position schematic).

## Point 5: barrel range (no barrel in the north/east walls, shaft, mechanism)

- The gun hangs 42-52 units from the north (z 446) and east (x -1162) walls.
  Stock aim is free in pitch: level or upward aims to the N/NE/E put the
  barrel (and, pitched far down, the top front of the body) into the walls.
- kCpGunPitchMax[360] (generated, generate.py check 8 / reach.py): per 1 deg
  of yaw the highest pitch at which the gun, and every pitch below it down to
  straight down, keeps >= 0.9 from everything around it: room-93 walls, shaft,
  hatch frame, deployed carriage + beacon + ram, open leaves + bolts, cylinders
  (moving parts posed and rounded like the runtime), both lateral handednesses.
  Conservative proof: voxel prefilter + exact sample distances at 1.6 =
  0.9 + 0.7 margin; samples every 0.5 deg yaw / 0.01 rad pitch, so any pose
  in between moves no point more than 0.53. A yaw in [i, i+1) uses
  min(node i, node i+1).
- Result: 224 of 360 deg of yaw limited (N/NE/E/SE and NW); strictest -0.90 rad
  (52 deg down) at 24 deg; S/SW/W free (up to +0.5 rad).
- Runtime (our gun only, once active, not destroyed): portControlGunAim(obj),
  one hook call in the stock autogun tick right after the yaw/pitch speed is
  applied, clamps the pitch to the limit (stock [0, 2pi) angle convention) and
  stops upward pitch speed. Sight: a Bond the barrel cannot point at (stock aim
  point, same atan2f) is not seen ("control_v10: roof gun lost Bond (outside the
  barrel range)"), so sight, aim and the v11 shot line (along the drawn barrel)
  stay the same line. 360 deg awareness unchanged.
- Coverage change: none. Room 93 standing 1698/2312 and crouched 1590/2312
  spots seen, identical to v11 (0 lost); room 85 door open 161/874, identical;
  the v10 named spots 12/12. Every floor spot needs a steep enough pitch.
- Destroyed gun (point 4) under the limit: droop kCpWreckDroop[360] =
  min(-0.35, limit), lowered where the sag needs it (2 deg of yaw); sag k 0..1
  proven clear vs the same environment at every yaw (63465 poses). Fix found on
  the way: the stock pitch is kept in [0, 2pi) (down = 2pi - x); the wreck
  blend now goes the short way (before: from 5.5 rad towards -0.35 through an
  upward swing). The test now starts from a stock-convention pitch.
- Logs: "control_v12: roof gun barrel range on (224 of 360 deg of yaw limited,
  strictest pitch -0.90 rad at 24 deg)", "control_v12: roof gun barrel held
  clear of the wall (yaw D deg: pitch limit P rad)" (at most every 2 s).
- Tests: table range, limit = min of neighbours for any yaw (negative, > 2pi,
  NaN), hook on 125670 poses (exact clamp, legal poses bit-identical, other guns
  and stowed gun untouched), a stock-like turn round past the walls, coverage
  v11 vs v12, wreck droop under the limit both ways round.
- Previews 26-29 (v11 vs v12 views and section, plan, limit curve).
