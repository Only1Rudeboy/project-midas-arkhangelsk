# anim_b3idle (v25fix): Bunker 3 furniture and gesture idles (ids 60+)

Rare GoldenEye style: every anim is built on stock GoldenEye anims (legs,
weight shift, timing and poses taken from them; no Perfect Dark assets),
guard body/head = the stock B3 guard (headjoe). Gate as all extras: 007 solo
or `portBunker3Active()` (`animext_live`). Anchors = Level Designer
`designer-b3-standalone` 69a3545 (the fix commit on 9f7280a; `port/tools/bunker3/docs/b3_meta.json`
idle_anchors / setupgen (G); geometry in `idlekit.ANCHORS`, world BG).

Chr local frame: +Z facing, +X = the chr's RIGHT, floor Y 0; 10 raw = 1 cm,
1 BG = 18.542 raw, 30 fps. Loops are authored N+1 (wrap copy); `/* N loop */`
in the enum.

| id | enum | frames | kind | stock bases |
|---|---|---|---|---|
| 60 | GUARD_WORKBENCH | 163 | loop | idle (legs frame for frame), keyboard_* (surface work timing), cock_one_handed_weapon_and_turn_around (bolt beat), look_around (glance) |
| 61 | GUARD_LOCKER_OPEN | 72 | one-shot, root travels | idle, step_forward_and_hold_one_handed_weapon f0 (rifle lowered), extending_left_hand (reach), side_step_left / walking (steps) |
| 62 | GUARD_LOCKER_RUMMAGE | 120 | loop | LOCKER_OPEN end pose, extending_left_hand / keyboard_left_hand (reach, small searching loops) |
| 63 | GUARD_COLD_CORNER | 163 | loop | idle (legs, rifle), coughing_standing / yawning (hand-to-face timing), idle step (stamps) |
| 64 | GUARD_MAPTABLE | 163 | loop | idle (legs, right arm, rifle frame for frame; f0 = end = idle f0), extending_left_hand (point), coughing_standing / yawning (hand to the chin), look_around (glance up) |
| 65 | GUARD_BECKON | 66 | one-shot, idle f0 -> idle f0 | idle (legs, right arm, rifle), extending_left_hand (raised hand) |
| 66 | GUARD_RADIO_EAR | 111 | one-shot, idle f0 -> idle f0 | idle (legs, right arm, rifle), coughing_standing / yawning (hand-to-head timing), conversation_listener (head tilt, nod) |
| 67 | GUARD_LIGHTER_GIVE | 112 | one-shot pair, idle f0 -> idle f0 | idle (legs, right arm, rifle), extending_left_hand (reach), coughing_standing (hand to the chest pocket timing) |
| 68 | GUARD_LIGHTER_TAKE | 112 | one-shot pair, idle f0 -> idle f0 | idle (legs, right arm, rifle), SMOKE_IDLE 54 lips pose / coughing_standing hand-to-mouth, smoke exhale |

## Placement (anchor fits)

* **G9_workbench** (-837.5, -840, 1726) look +Z: on the pad. Bench top
  55 BG (1020 raw), front 24 BG ahead. Rifle laid on the top (fist
  0.55-0.7 cm above it), no vertex in the bench (closest 0.55 cm).
* **W1_locker** (-1559.8, 93, 831.8) look +X: **refit to Main's W1 door**
  (v25fix) - play LOCKER_OPEN with the chr root 6.2 BG behind the pad
  (x -1566.0, z 831.8). RUMMAGE plays where OPEN ended: root (-1527.8,
  838.7), yaw +20 (toward the hinge); spec offset -6.9 BG right / 32.0 BG
  forward of the pad.
  * Door (Main): hinge x -1510, z 808.5, y 93..218, on the chr's right;
    leaf 34 x 2 BG, opens toward -X swinging south, 0..95 deg; recessed
    handle centre (-1510, 155, 839.5), 2.5 BG from the free edge.
  * The root never enters the leaf sweep (>= 35.0 BG from the hinge).
    No body part touches the leaf at any frame (min 0.64 BG), except the
    gripping hand f18-39, which sits <= 0.78 BG deep in the handle recess
    (the hand box is >= 2.6 BG half-size, so a <= 2 BG grip has to).
  * Bay boxes in `idlekit.py` assume a 34 BG deep recessed compartment
    (back x -1476..-1466, lintel y 125..140); wall_s z 600..808, wall_n
    z 842..874.
  * No close anim: a right-hinged outward door cannot be closed from the
    handle side without the rifle hand; the door stays at 95 deg.
* **W2_coldcorner** (-1903.5, 93, 844.5) look +X: on the pad; 12.9 BG to
  the north wall.
* **B1_maptable** (581.5, -1260, 552.3) look (-0.5, 0.87), final in 69a3545
  (no move vs 9f7280a; only the B1 exit grating moved to (215, 600), a
  ceiling grating 370 BG away): played on the pad. Geometry from geo.h
  kB3Vtx_B1: table x 415..635, z 580..720, top 50 BG (layout.py's comment
  says z 530..670 / centre 600 - the mesh is 50 BG further north), plus two
  56 BG boxes SE of it (x 607..663 / 667..723, z 542..598). The pad is
  51.4 cm off the edge (nearest point 30 deg right of the look, 59.3 cm
  straight ahead): a hand on the map is 20-29 cm out of reach even at a
  38 deg lean, and 4 BG closer the stock idle body clears the table by
  only 6 cm. So the guard studies the map from the pad and points (no
  contact): body >= 9.1 cm, rifle >= 10.1 cm from the table and boxes.
* **K1_front** (K4 (-1580, -420, 340), look (-0.32, 0.95)): nothing built.
  The existing GUARD_STRETCH (28, 89 f) and stock yawning (194 f) fit: mesh
  within X -20.1..+22.7 BG, forward <= 34.0 BG, top 98.5 BG (ceiling 190),
  closest box (K4 north wall east of T35) 44.8 BG, no penetration.

Re-check against 69a3545 (LD fix commit): the five idle anchors are
unchanged (b3_meta idle_anchors and geo.h kB3XPads 216 / 311-314 identical
to 9f7280a), and the W1, W2, G9, K4, K1 room vertex data is byte-identical,
so 60-63 and the K1 fit stand as built. The anchor's door T33 is now the
K4-K1 double door at (-1600, 400) in TUEREN (was listed as T35 before the
renumber). Only the B1 / G5 / D5c / D7c rooms changed (exit gratings).

## Frames, contacts, safe break frames

Break = frames where cutting to another anim (blend) is safe: hands out
of contact, no foot in the air.

* WORKBENCH: wipes f10-22-34 / f40-52-64, rifle lifted f78-92, bolt pulls
  f100/104/107/111, lowered f116-132, glance f138-160. Break: 0-9, 35-39,
  65-77, 135-162.
* LOCKER_OPEN: rifle lowered f6-20, steps LF 4-11 / RT 8-16 / LF 14-20
  (up to the grip spot outside the sweep), LF 25-33 / RT 30-38 (aside, in
  front of the opening leaf), LF 50-59 / RT 57-66 (to the bay, yaw +20);
  grip f24 (hand 1.63 BG from the handle centre), pull 0 -> 28 deg f24-38
  (<= 1.64 BG), the hand lets go in the leaf's frame, door swings free to
  95 deg by f58. Break: 0-17, 43-71 (after f42 the door swings on by
  itself; keep advancing the prop with the getter).
* LOCKER_RUMMAGE: top shelf f12, middle f36, low f60 (lean), takes an item
  out and looks at it f88-104, back to f0 pose f120. Break (hand > 1 BG
  in front of the door face): 0-2, 80-119.
* COLD_CORNER: rubs f10-52 (4 strokes) and f98-122 (2), blows into the
  cupped left hand f68-84 (hand 8.4-8.5 cm from the mouth), stamps RT
  f126-133 / LF f137-144, shiver f148-158. Breath puffs (mouth point:
  joint 3 + (0, -20, 135) raw) f72-84, f24-30, f110-116. Break: 0-54,
  99-123, 147-162.

* MAPTABLE: head down f0-14, left hand off the fore-end f28, points at
  map spot A f42-50 (taps f43-49), sweeps to B f66-72 (taps f67-71) and C
  f84, hand to the chin f96-112 (small nods), on the fore-end again f126,
  glance up at the north screens f128-152, idle f0 pose at f162. No
  contacts, so every frame is interruptible; preferred (left hand on the
  rifle): 0-29, 124-162.

* BECKON (anywhere): left hand up f6-18 in front of the left shoulder,
  three "come here" curls f20-44 (elbow 39-79 deg), back on the fore-end
  f46-56, idle f0 pose from f54 (exact at f65). Break (hand on the rifle):
  0-9, 54-65; no contacts, so a cut anywhere only blends the arm.
* RADIO_EAR (anywhere): left hand to the left ear f8-27 (hand centre
  6.2 cm outside the ear, never in the head mesh), listens f27-84 (head
  tilted toward the hand, eyes down-left), nod f60-68, answers f70-80
  (hand a little toward the mouth), back on the fore-end f84-100, idle f0
  at f110. Break: 0-11, 98-110 (no contacts).

* LIGHTER pair (start both on the same frame; 112 f each). Relative
  offset: TAKER root = GIVER root + (-120, 0, 620) raw = (-6.47, 0,
  33.44) BG in the giver's frame (+X his right, +Z his facing), taker
  yaw = giver yaw + 180 deg; by symmetry the giver is at (-120, 0, 620)
  in the taker's frame too. Main: place the taker there (or the giver
  relative to the taker) and play both. Bodies never touch (closest
  1.8 cm, the two hands at the flame), rifles >= 13.1 cm apart.
  * GIVE: lighter out of the breast pocket f8-24, hand under the
    cigarette f24-38, strike f38-41, flame f41-68 (hand top 4.4-4.7 cm
    under the cigarette tip, centred on it: the flame point is the tip),
    shut f70, back in the pocket f84, on the fore-end f100, idle f0 f111.
    Flame/spark FX: spark f39, flame f41-68 at the cigarette tip
    (taker joint 3 + (0, -24, 215) raw, in the taker's head frame).
  * TAKE: cigarette to the lips f6-22 (fist 9.3 cm from the mouth point,
    1.8 raw into the head mesh at most), leans in f22-36, draws f46-64
    (ember glow), straightens f66-78, cigarette off the lips f78-90,
    exhale f84-100 (mouth point: joint 3 + (0, -20, 135) raw), on the
    fore-end f100, idle f0 f111.
  * Break: GIVE 0-10, 98-111; TAKE 0-9, 97-111 (hands on the rifle).
    Mid-gesture break both together (no contact between the two chrs).

Footstep contacts are in `port/tools/anim_footsteps/b3_footsteps.txt`
(61: f11 L, f16 R, f20 L, f33 L, f38 R, f62 L, f66 R; 63: f133 R, f144 L).

## Getter

`f32 portAnimExtLockerDoorAngle(s32 id, f32 frame)`: the locker door angle
(deg, 0 closed .. 95) for LOCKER_OPEN at that frame (clamped, linear), 95
for LOCKER_RUMMAGE, 0 otherwise. Table
`port_anim_guard_locker_open_door_cdeg[72]` (centidegrees, end of
`port_anim_guard_locker_open.c`, generated from the stored hand during the
pull): f24 0, f28 3.9, f31 10.6, f34 18.6, f38 28.1, f44 51.3, f48 69.0,
f52 84.3, f56 93.7, f58 95.

## Files

* `gen_b3idle.py` - builds and emits every anim (`python3 gen_b3idle.py
  [name ...]`); `idlekit.py` - anchors/boxes, body mesh, IK/pin helpers;
  `stored.py` - stored C data readers; `test_b3idle_stored.py` - checks;
  `preview_idle.py` - 3-view GIF/PNG (`--set OUT.gif` for one combined GIF).
* `./test.sh` - regenerate == committed, stored tests, style metrics,
  footsteps, anim_converter C harness (O0 / O2 / ASan+UBSan).
