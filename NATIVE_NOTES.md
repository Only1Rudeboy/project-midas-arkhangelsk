# SurBunk native – work notes (resume here)
Worktree /workspace/ge/sbn_wt, branch surbunk_native (from s1b1_merge a3129d1). Local only, no push. Plan: NATIVE_PLAN.md.
Rudi decisions (19:21): Bunker original size; shaft with ledge; mission ends at the helipad; walking back out allowed,
Surface music returns outside; build it.

## P0 tooling (done) – port/tools/surbunk
- ROM is authoritative: asset C of Bunker's stan is an older variant (1065 tiles, 380 bad links); ROM stan 1066 tiles, all
  links reciprocal; asset portal order differs from ROM. sbrom.py reads rom.z64 (stan tile: n = tail>>12, link = (off+0x80)/8).
- Map (sbmap.py): s = 0.842657, Bunker room 28 origin (-748,*,1250) -> Surface room 33 origin (3100,*,-2479), R180,
  Bunker y 590 (shaft rim) -> Y_LEDGE -451. Bunker kept rooms 5..29 -> ids 40..64; generated from 65 (or reuse 34/35 slots).
- Shaft structure is identical: S33 = B28 (upper shaft), S34 = B29 (bottom chamber, floor S -673 / B 93, doors), S35 = B25 (pit).
  Corrected design vs plan: keep S33 (124..-391), G1 = reducer/ledge -391..-451 with 190x190 hole, then B28 (cap+roof removed)
  -> B29 -> B25. Landing floor -870 S auth; fall hatch -> floor 994 auth = 2187 live (plan said ~1640).
- Check results (p0_report.txt): 0 issues. No transformed Bunker vertex inside any kept Surface room; max local 460 (s16 ok);
  Bunker extent x 1735..3640 y -1017..-392 z -3522..-941; grate hole x 3052..3149 z -2535..-2410 inside Bunker shaft
  inner x 3006..3195 z -2574..-2384.
- Seams: Surface stan 14->34 4 edges + portal 95 (33-34, y -391); Bunker stan 6->1 2 edges + portal 4 (1-6, z -231).
- Connector C: start = Bunker portal 4 moved (x 2414..2525, y -948..-834, z -1231, facing +z), end = Surface 36 inner end
  (z -1077, x -68..68, y -192..-60, facing +z). dx 2470 auth (5434 live), rise 756 auth (1664 live) = 17 deg straight ->
  route: corner E, west ramp (with landing), corner W, stub into S36. Openings nearly equal in live size (S36 inner 233x249
  live, B portal 4 245x250 live) -> almost no taper.
- Pads in dropped rooms: Surface pad 46 (S34); Bunker pads 18,19,96,97,99-101,103,104, pad3d 0-6, 23 (tunnel/outside;
  pad3d 6 = door 116) -> P3 drops/relocates their props.
- Counts: rooms 37+25+~6, portals 101+29+~10, tiles 2555+~1000+gen, pads 406, pad3d 192.
Next: P1 geometry generator (G1, C rooms+stan+portals; cap removal B28; S36 end wall opening), fly-cam check on box.

## P1 - geometry generator (commit 13ba6a2)
- port/tools/surbunk: sbrom (ROM reader), sbdata, sbmap (T, ids), sbgen (G1/CE/R1/R2/CW meshes, G tiles, stan edits,
  portals, cap mask), sbasm, sbverify, sbemit -> port/src/port_surbunk_geo.h. Run order: sbgen, sbverify, sbemit.
- Verifier: ISSUES 0; hatch -> H reachable; from H every needed room reachable.

## P2 - runtime (port/src/port_surbunk.c, commit 0303601)
- Activation: Surface + our Mission Select entry + 1 player + no ramrom + GE_SBN != "0". Fail closed: any mismatch ->
  stock Surface + v4 path (checked: forced preflight failure -> v4 full run 0 issues).
- LevelBegin: Bunker 1 bg (served, romfileBgConvert) + stan (_fileNameLoadToBank); combined stan built in C exactly
  like sbasm.py, FNV checked against SB_STAN_FNV (matches: 319e2730, 3308 tiles).
- BgReady: stan swap + floor preflight of every generated tile, room table (Surface 1..39, Bunker 40..64 with Bunker's
  offsets + moved origins + csizes from Bunker's table, G rooms 34/35/65..67), portals: Surface 101 (96 -> G1-B28),
  Bunker 26 moved (4 dropped), 4 new = 131. g_MaxNumRooms 68.
- Room hooks (bg.c): portSurbunkRoomFile (Bunker rooms stream from bg_sev), RoomVtx (T on host vertices), RoomSecGdl
  (B28 cap/roof: 4 TRI4 slots zeroed after len+FNV check), RoomData (G rooms). boss.c: +3 MB mema. port_s1b1.c: no
  v4 hand-over while native is live.
- FINDING: the engine's floor test (stanFindTileBelowPos / walk) rejects points outside the tile's header triangle
  (2 units slack). Stock Surface: 2528/2555 tiles are triangles. All generated quads are now split along a diagonal
  (sbgen triangle split; sbverify checks every point lies inside its header triangle). 14 -> 28 G tiles.
- Box toolchain: the box lost gcc-multilib/make again (restart); reinstalled from the Debian snapshot over https
  (http mirror answers 500). Build dir /workspace/ge/sbn_build/linux (Ninja, GE_VIDEO=ON, SDL2_LINUX_ROOT).
- s1b1check mode "native": Surface objectives as full, hatch drop at (3100,110,-2472) -> fall (no stage change),
  landing tile room 64 floor -870, seam views, then a walked route: shaft bottom N/S (rooms 62/61), teleport into B6
  (Bunker doors are P3), B6 -> CE -> ramp -> CW -> Surface tunnel 36, and back to B6. Checks floor, tile room,
  portal room = tile room at every stop.
- P2 box runs (sbn_build/linux, commit 0303601): native Agent + 007: 0 issues (fall 131 ticks, landing room 64 at -870,
  route both ways). Regression: stock Surface 007 0, stock Bunker 1 007 0, v4 full 007 with GE_SBN=0: 0 issues.
- Next P3: setup merge (Bunker pads/pad3d/paths via T, props with remapped tags, AI remap, 9 objectives, Surface blast
  doors / door 185 openable, pads in dropped rooms, helipad end).

## P3 (in progress, 2026-11-16 21:1x)
- Merged setup (sbsetup.py -> port_surbunk_setup.h/.c): Surface whole + Bunker 1 appended (pads +299 via T/E, bound
  pads +136, waypoints +251, groups +25, paths +16, tags +16, objectives +4, chrs +0x40, flags <<16, keys <<4, AI ids
  remapped). Offline verifier: 0 issues. Runtime: built at LevelBegin, FNV checked, handed out in prop.c.
- Item "pads/paths" DONE: box pad-room audit 159 Bunker pads, 0 off; walked route shaft -> CE -> ramp -> tunnel ->
  door 185 -> outside -> helipad, floor/room/portal checks clean.
- Surface 0x1009 rewritten (22 bytes): objective d ("drop") set when Bond reaches the shaft bottom (pad 401).
- Native Surface record: once in the Bunker with Surface objectives done (as v4 at the drop).
- FINDING/FIX romfile_setup.c: OBJECTIVE_DEPOSIT_OBJECT word 1 was converted as K16 (tag 4 -> 0x40000) - the kinds
  table took it from Bunker's broken compiled-in record. Forced K32. Stock Bunker 1 ROM path had this latent too.
- s1b1check native: Bunker objectives played via input (fire Z: key analyser, key put down, camera, data thief),
  CCTV shot (objApplyDamage), scientist held at gunpoint (00), key guard taken down for the blast-door key, doors
  used via propdoorInteract, health top-up (no cheat). Agent run: all 9 complete at the helipad, Surface + Bunker 1
  recorded completed, Silo unlocked. Open: debrief read after the stage (fix: frozen statuses, mode 4) - rerun pending.
- Item debrief fix DONE (21:16): native Agent run box_2026-11-16_21-13-55_native_0: 0 issues; debrief 'mission complete' (4/4 at Agent), exit at the helipad (H on screen in the outro shot), save Surface 3 / Bunker 1 3 / Silo unlocked.
- Item objects/doors/door 185 DONE (21:20): object audit (native Secret, box_2026-11-16_21-17-47_native_1): 453 propdefs, 33 doors, 78 placed Bunker objects on their mapped rooms, 2 skipped by difficulty, 0 off; doors used on the walk: shaft doors 109/110, B-room door, blast doors (key 0x20 from the key guard), Surface door 185 (no key). Run 0 issues, debrief complete.
- Item guards+AI DONE (21:52): native 00 run box_2026-11-16_21-48-44_native_2: 0 issues. Guard audit 9 Surface + 24 Bunker chrs (2 tunnel guards on Surface 36..39) all with AI, 0 off. Guard 75 hears a shot and attacks (Bond -0.32). Scientist: surrenders at gunpoint, walks rooms 41->40->50->45->44->52 to the computer, activates it after ~48 s (alarm + flag, objective g); data thief download 6 s (h). Reinforcements (chrs 90..92) spawn. Test change: guards see Bond from the Bunker objectives on (were invisible to the test); attacking guards within 1500 are taken down (player shooting back), Bond topped up below 0.7 (none needed).

- P3 item "9 objectives, all difficulties" DONE: scientist escort needs Bond <15 dm (=150 world) + targeted; test now places Bond 50 authored in front (re-place if >100). Runs 0 issues, debrief 9/9 complete: Agent 21-58-49, Secret 22-01-52, 00 22-19-12, 007 22-16-06. Test shortcuts: CCTV/guards via direct damage, doors via propdoorInteract, health top-up.
- P3 item "Surface gates" DONE (22:50): s1b1check native + GE_S1B1CHECK_NGATE=1: (1) Bond on the helipad before the drop for 6 s -> no exit, stage stays, objective d open; (2) drop with Surface a/c/d open -> d set at the shaft bottom only, Bunker 5/5 done, helipad exit ends the stage as failed, no Surface/Bunker record. Agent 22-32-57 + 007 22-35-03: 0 issues (expected "mission failed"). Control native Agent 22-45-18: 0 issues, complete. Seen: music outside after the Bunker stays 57 (Bunker) -> Phase 4 music item.
- P3 item "Surface doors on the walk back out" DONE (00:14): s1b1check native now opens doors on the walk out with the real B button (g_PortTrainUse, facing the door, <100 away, 5 tries max -> issue) and walks Surface's waypoint graph tunnel door -> Bond's start (room 18) -> helipad (exit fires there). Doors used: Bunker blast door (seg maxFrac 0.8; the maxFrac-0 frame segments never move, as stock Bunker 1 - test skips them) and door 185, both on the 1st B. No door/gate between helipad and Surface start; no stuck point. Surface guards alive with AI when back (9 Agent / 13 Secret+). Runs 0 issues, debrief complete: Agent 23-36-43, Secret 23-42-02, 00 00-05-34, 007 23-53-01. Test fix: scientist/computer placement used bondviewYPositionRelated outside the tile -> NaN (00 run 23-49-02); now floor from stanFindTileBelowPos + NaN guard. Music outside stays Bunker (Phase 4).
- Resilience: bg_run.sh (setsid nohup, runs/bg_<tag>.result), PROGRESS.md. Box not restarted (up since 01:03).
- P3 item "regressions" DONE (00:2x): stock Surface Agent 00-14-23 / 007 00-14-54: 0 issues, mission complete; stock Bunker 1 Agent 00-17-31 / 007 00-17-49: 0 issues, DEPOSIT objective record now tag 4 -> object found (K32 fix; was 0x40000 before); v4 full 007 with GE_SBN=0 00-16-13: 0 issues, mission complete. (Bunker mode = stage-start checks, objectives not played.)
- P4 item "music switch" DONE (00:46): port_s1b1.c s1NativeMusic: Bond's portal room 40..67 (Bunker + connector) -> Bunker 1 track (15), else Surface (57, wind); 1 s settle + 1 s fade, then the stock stage music init (sub_GAME_7F0C11FC); not during cutscenes. Switches during the fall (Bunker shaft) and at the connector/Surface tunnel boundary (room 35). Runs 0 issues: Agent 00-18-11, Secret 00-26-14, 00 00-31-38, 007 00-37-58 (test: Bunker track in the Bunker, Surface track back at Surface start).

## Phase 4: visibility/fog per area, grate physics, weapons/health carry-over (done)
- Fog: s1NativeEnv reloads env on area change (settle 15 ticks); portS1B1NativeEnvFilter in Bunker area (rooms 40..67): far fog/blend scaled to Bunker scale, Nfd (near-fog prop fade) off, like stock Bunker 1 (fogless). Surface keeps stock near fog 4444/5555/800.
- Grate: check rest pos y -875..-855 within 120 of (3100,-2472), unmoved at end (-865.2).
- Carry: items/weapon/ammo/health/armour stored at hatch open, compared at shaft landing: identical (e.g. 8 items, weapon 5, 93 rounds, health 1.0).
- Box tests 0 issues: Agent 00-44-25, Secret 00-49-43, 00 00-31-38, 007 00-37-58.

## Phase 4: 007 fps drop (done) - box software rendering, no real cost
- Probe (g_portRoomsDrawn/g_portFramesDrawn per 3 s): 1-5 rooms/frame in Bunker+connector, max 12.8 on Surface -> merged portals do not leak (no Surface rooms drawn from the Bunker).
- Sky pass off (GE_SBN_NOSKY=1, bg_p0) vs on (bg_p1): same fps (Bunker 20-26) -> sky not a cost.
- Stock on the box: Surface 007 15-16 fps (gl 54-71 ms), Bunker 1 21-24 fps (gl 35-40 ms); native: Surface 16-21, Bunker 20-26 -> native >= stock.
- Bunker room 41: 1 room, ~36 draws, gl 40 ms -> fill-bound llvmpipe (1280x720 msaa 4).
- Proof: 007 with LP_NUM_THREADS 8 instead of 4: avg 20.6 -> 33.0 fps (min 13 -> 24). Real GPU: no issue.
- Side find: at higher fps guard 75 killed Bond on 007 in the 8 s test fight (test-side; fight step now stops at health+armour <= 0.35). 007 rerun 01-08-31: 0 issues.
- Box runs now default to LP_NUM_THREADS=8.

## Phase 4: seamless shaft ledge (done)
- Cause of the visible gap: G1 was a square box (bbox of the 12-sided shaft) with a square inner hole; the B28 opening is 12-sided -> corner wedges with nothing behind them (clear colour showed around the grate), square corners outside S33's walls.
- sbgen.py G1 now: S33's 12 wall panels continued -391 -> -451 (same faces, texture rows continued with S33's t rate, S33's vertex light, foot darkened 0.8), then a 12-sided ledge ring from that wall foot to B28's top ring (same 12-gon shape; outer colours = S33 foot, inner = B28 top). 48 tris. No stan change (Bond falls through H).
- New test views (P_NLEDGE, ledge0..6: inside G1, from below, from above). Box 007 run 01-21-14: 0 issues; views show a continuous ribbed shaft, no gap/seam.
- Rudi 01:20: test only on 007 from now; final gate = full 007 playthrough 0 issues + Windows build.

## Phase 4: detailed connector tunnel (done)
- sbtunnel.py + sbgen.py: Surface 36's tunnel profile (kick plate, lit bevel, wall panel, lamp chamfer) swept along both connector walls (CE east, north/south run walls, CW) with mitred inside/outside corners and end caps; texture coords + vertex light fitted from the stock 36 section (z -987..-720), panel ceiling (tex 257), floor as before.
- 3D detail: support frames every 190 units on the ramp (wall plates + ceiling beam), 3 pipes (2 high on the north side, 1 low on the south) with brackets, leaving/entering the wall near the ends; ceiling vents (259) every 380 units. Geometry clipped to the rooms at x EX0 / RX_MID / WX1.
- Collision unchanged (stan identical, fnv 319e2730): all detail inside the 15-unit wall inset or above head height.
- Size: CE 130 / CW 184 / R1 1029 / R2 1032 tris, 83 KB room data; no room-load failure in the runs.
- Found + fixed: the 4-unit strip x 64..68 in the CW->36 portal showed the sky (36's south end is 128 wide); a jamb facing CW closes it.
- New test views: every connector / tunnel-36 route point is also shot looking back. 007 runs 01-27-12, 01-34-22, 01-42-42: 0 issues.

## Phase 4: debug cleanup (done)
- Removed: rooms-drawn perf probe (bg.c / lv.c hooks reverted, only bgfog.c's env filter hook stays), GE_SBN_NOSKY knob, test perf lines, guard 75 per-second AI dump, key put-down / inventory dumps, doorDump.
- Native no longer runs the v4 shaft-tile relight (tiles 92/93 are replaced by the hole column) -> no "shaft tile not found" warnings. Native game.log now has 6 s1b1 lines (mode, Surface recorded, env x2, music x2).
- Not ours: "ge: difficulty 007 mode=..." is printed every frame by lvlSetMultipliersForDifficulty (Train v4f code, also in stock runs) - left alone.
- Phase 5 (02:47): gate g9 (007) 0 issues @baccb47; stage /workspace/ge/stage_surbunk_native

## v2-v4 recap (2026-11-17; rewritten 12:05 - the s1b1 copy of these notes was overwritten by mistake, this is a summary)
- v2: hatch = 4 real padlock shots + real drop; alarm/sight only with real line of sight between parts (portSurbunkSightFallback,
  GE_SBN_SIGHTFIX=0 = stock); guards in the other part do not hear Bond (portSurbunkHearBlocked); grate set down on the shaft floor.
- v2: connector redesign, armored blast door (6 panels, pads 136..141) at the CE corner as a real lock; door test (B, pass, no bypass).
- v2.1: tunnel/shaft detail (chevrons, junction boxes, conduit, hazard band); sentry autogun (last PROPDEF_AUTOGUN, pad 1100 -406
  -1132, aim 20, capacity 700, damage taken x0.33) with stock sparks/smoke (sentryFx); test sentryTest / GE_S1B1CHECK_SENTRYPROBE.
- v3/v4: ramps -> real stairs (sbgen.py: NST steps, RISE, treads/risers per step, grid UVs grid_st, whole tiles, kick plates);
  test harness hardening (escort, route stalls, blocker takedowns, door retries, ammo top-ups).

## v5 (2026-11-17 12:00): the hatch grate falls flat (Rudi 11:51)
- Stock fallaway tumble replaced for the Surface hatch grate (tag 5) only: `portSurbunkGrateFlight()` (port_surbunk.c) is called
  from objTick's projectile branch (propobj.c, after RocketCurrent init; `goto port_grate_moved` -> stock room/collision update).
- Closed hatch captured every frame (`grateCapture`: rotation 3x3 + pos while stationary/closed). Fall: x/z fixed, rotation fixed,
  y with stock prop gravity (0.2778/tick², trapezoid), no collision; floor = highest stan tile >500 below the hatch (shaft, room 64,
  -870); rest y = floor - rotated bbox bottom + 4 (stock rest formula) = -865.2; then projectile freed, `s_grateDone` set (stays).
- Test `grateWatch` (port_s1b1check.c): tilt (most vertical model axis vs world up) max during/after <= 3 deg, bbox middle within 6
  of the hole centre (3100.5, -2472.5), floor -870 +-5, rest = restY; shots grate_fall_early / grate_midfall (Bond on the roof looking
  down) / grate_rest (from the landing spot). v5hf: tilt 0.16 deg, 43 ticks, rest -865.2.

## Analysis 2026-11-17 14:05: support frames on the stairs (Rudi: "Träger nicht sauber") - NO change made
- Geometry: sbgen.py l.180-186 (SUP frames every 190 from x 208: posts CB.box 10x5 at the walls from floor+22 to ceil-12,
  ceiling beam CB.box 10x6x(109) at ceil-2.5), boxes from sbtunnel.Builder.box (axis-aligned, UV = face-centre + 16, dens 0.7).
- Design faults (all frames, worse on the 20.3 deg stairs):
  1. axis-aligned boxes on a sloped floor/ceiling: at x 1158 the ceiling drops 3.8 across the 10-wide beam -> beam pokes 2.4
     through the ceiling on the downhill half and hangs 1.4 below it uphill (looks slanted / detached); post top/bottom flat
     against the sloped lamp chamfer / bevel (corner in, corner gap).
  2. the corner does not connect: the post stops at ceil-12 (lower edge of the lamp chamfer), the beam runs to 1 from the wall
     at ceil-5.5..+0.5 and so cuts through the lamp chamfer / light strip (inset 6 at beam bottom): visible as dark diagonal
     trapezoid beam ends inside the light strips, light strip between post top and beam.
  3. box UVs per face centred (+16) at 0.7 texel/unit: narrow faces show a 4-7 texel slice of tex 296 -> smeared look
     (bilinear filtering makes it worse, but the mapping is the cause).
- Evidence: s1b1/runs/beam_analysis/ (crops), probe runs box_2026-11-17_13-59-44 / 14-01-26 (scratch probe build from
  worktree /workspace/ge/sbn_probe, GE_S1B1CHECK_BEAMVIEW, not on the branch).
- Fix proposal: sheared frame pieces following floor/ceiling per vertex x; beam ends at the chamfer's inner edge + a diagonal
  knee piece along the chamfer joining post and beam (light strip interrupted at each frame with an end cap); world-anchored
  box UVs at the stock metal density. ~1-1.5 h geometry + regen/verify + probe shots both ways; +gate/Win build/stage ~1 h.

## v6 (2026-11-17 14:10): support frames fixed (Rudi approved the 14:05 proposal) - commit d8b2aaa
- sbtunnel.Builder.frame(): pieces extruded along x with per-vertex y (floor / ceiling at the cap's own x) -> sloped on
  the stairs, vertical edges vertical; caps + visible strips only (faces against wall / ceiling left out).
- Frame per SUP x (10 wide): post inset 0..5 from the bevel (f+22 / f+18.33) to c-13.95, knee under the lamp slope
  (lamp slope offset 5: (5,-13.95)->(12.29,-6)), beam wall to wall c-6..c. sweep(cuts=...) leaves the lamp slope out
  at every frame (flat sections too): the light strip ends cleanly at the frame.
- World-aligned UVs: caps (z, -y), strips (along-slope x, profile length), boxes (two world axes across the normal) at
  0.52 texel/unit = median of stock Surface tex 296; pipe brackets sheared with the pipe slope.
- Probe before/after (scratch worktree /workspace/ge/sbn_probe): runs box_2026-11-17_14-01-26 / 14-09-25, compares in
  s1b1/runs/beam_analysis/cmp_*.png.

## v4 items 1-9 (2026-11-17 14:53-18:xx, Rudi's v4 list)
1. Mission Select + dossier photo: one box shot of the tunnel's ceiling sentry gun above the stairs (views run, yaw 999 =
   face the gun; src port/tools/surbunk/src_sentry.png), port/tools/surbunk/make_sentry_photo.py -> s1b1_photo.inc
   (68x44 I8, rows stored bottom-up) + s1b1_brief.inc (124x124 4-bit levels, Floyd-Steinberg, inside the stock frame of
   tex 2564/2565). No single spot shows two sentry guns (Surface's stock autogun is in room 12, ours in room 67).
   Paperclip: HD pack t01014.bmp is a rusty clip whose inner wire was alpha-cut (dangling J hook, orange segments);
   replaced by a compiled-in clean steel clip (port/tools/surbunk/make_clip.py -> s1b1_clip.inc, port_textures.c
   override of 1014 only when t01014.bmp exists; GE_S1B1CLIP=0 off).
2. Briefing: kS1B1Folder (port_s1b1.c) 4 own pages, the watch too.
3. Rappel guards (007, Bunker part): port_surbunk_rappel.c. 3 spots (room 62 north hall, the shaft G1 ledge -> catwalk,
   room 41 tunnel-door hall), triggered when Bond is in a trigger room. Guard spawned (template body of a Bunker guard)
   held on ROPE_LAND (anim 56) f0 while sliding down (chr.c ground hook portSurbunkChrGround: floor + h), anim 56 plays
   from h = 0 (thud f42), then gun + chrlvMergeKneelToStand + standard guard AI. Rope drawn by us (bg.c world fx hook:
   4-sided twisted prism, room matrix), the body span is left out (BG depth does not sort against chrs).
   Pitfall found: implicit fabsf/atan2f (i386: int return) leak an x87 register per call -> NaN matrices after 8 calls
   (props/chrs vanished). Always declare float externs; check with -Wimplicit-function-declaration.
4. Surface bunker door 185: locked from outside (propobj/chraction hooks, portSurbunkDoorLocked), opens from inside.
5. Shaft one-way: the stan link up is cut after the landing; harness Y check on every chr (chrWatch, by slot).
6. Grate: scaled 0.82, tips into the water pit beside the catwalk, bbox x 2993..3068 (catwalk clear).
7. Markings / hazard ring: coplanar ZMODE_DEC decals drawn after their floor (no z-fight).
8. Floor grid: Surface 36 / 37's stock tunnel floor (tex 901, 30 vertices) re-UVed at load onto the connector's grid
   (sbgen FLOORFIX -> kSbFloorFix, portSurbunkRoomVtx; checks stock s/t + one common offset, else stock kept); vertex
   colours (36's dark band) untouched. Grid lines now run on from CW into 36/37 up to 38's ramp foot; 36/37 are
   106 wide between the kick plates = 5.3 tiles (the connector grid is fixed by the 124 whole tiles of the stairs run),
   so a 0.3-tile column runs along 36/37's east kick plate.
9. Alarm: registered in room 15 but sitting in room 39 (no press from most spots) + wall-plane z-fight -> room 39 and
   1.5 off the wall; harness alarmTest 10 presses from 10 spots.
- 18:2x: rappel postponed by Rudi (17:50): off by default, GE_SBRAPPEL=1 on; not gated. Gate v4g6 (c7b1c02) 0 issues,
  mission complete. Harness additions: lock test outside spot (10,60), scientist invincible during the escort, key
  analyser re-press after a fight, padlock stuck-reload refill, guard-rung tunnel alarm switched off after 5 s
  (the working alarm now brings the Surface reinforcements into the tunnel - stock behaviour, a gameplay note for Rudi).

## v4.1 (17.11. 18:41-19:50) - rappel on, pipes, exit hint
- Rappel on by default (GE_SBRAPPEL=0 off), 3 spots (shaft 61/64, room 62, room 41); spawn retry 20x; guard pointer
  dropped when his slot is freed/reused (two spots had pointed at one chr); rope left out along a guard standing at it;
  after landing GAILIST_RUN_TO_BOND (return list standard guard); no implicit memset (string.h shadowed in this build).
- Pipes: sbgen pipe_path ends in rounded elbows (3 legs) into the wall; CE end 30/34 off the blast door frame;
  sbtunnel pipe joints mitred (r tan(bend/2)).
- Exit hint (port_surbunk.c sbExitHint): top line on coming back up into rooms 36..39 (objectives open/failed/complete,
  extraction at the helipad), every 45 s on the Surface.
- Gate fixes (harness only): Bunker audit room 35; key walk-over placed from 40 above (NaN when the key lay at a floor
  step); Bond back to the rappel watch spot / placed on a close target after a rappel fight behind the room-62 pillar;
  landing floor tolerance 12 (56 steps him ~42 off the rope); walk-out ignores the outside-locked door 185; Bond backs
  off when a fight left him in the scientist's path; Surface guards down the shaft allowed on Bunker rooms.
- Never run two gates at once: 100-240 ms frames -> one-tick damage killed Bond (v41g).
- Gate v41h box_2026-11-17_19-37-16_native_3 at afe8935: 0 issues, mission complete. Win exe sha256
  77a5a051c2c8616f35045b82b74d3fe30f0a5f1671a399bc434ee9dbb45cd60e, stage /workspace/ge/stage_surbunk_native_v4_1.
