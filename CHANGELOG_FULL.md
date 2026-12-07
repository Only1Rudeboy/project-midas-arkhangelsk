# 🎮 Project Midas – Rudeboy's mod: upstream 1.0.2b merge + complete changelog

> 📦 **Arkhangelsk v0.3.1.3 → v0.3.2**: upstream Project Midas **1.0.2b** merged in, with every mod feature kept.
> 📄 The full changelog is also in the branch as [`CHANGELOG_FULL.md`](https://github.com/Only1Rudeboy/project-midas-arkhangelsk/blob/main/CHANGELOG_FULL.md).
> 🛡️ Runtime hooks only. No ROM file was modified, and there is no ROM-derived data or executable in this branch. Single player only.
> 🔒 PR #1 (`facility_end/bottling`) is not touched and not included.

---

## ✨ Highlights

### 🏭 Arkhangelsk – Dam → Facility → Runway as one level
- **One continuous mission, no loading screens.** You bungee off the Dam, cut through the laser plate and drop down the shaft into the Facility vent. From there you fight through the gas hall, crawl along the conveyor belt to the Runway and escape in the plane.
- **Original contents (v0.3).** All three parts have their original guards, doors and objects, with 13 chained objectives. Test runs pass with 0 issues on every difficulty (d0–d3).
- **🔫 Piton Gun.** It replaces the watch laser in the start loadout and fires a film-accurate teal-green beam from the upper barrel. You use it to cut the 20 plate bolts. There is an optional "Piton Gun Gloves" setting.
- **🎬 Film moments.** The bungee jump has a soft landing, the plate matches the film design, and the shaft is watertight and seamless. There is an optional gas-hall film scene.
- **🎵 Dynamic music.** 12 music bridges switch tracks on the downbeat, crossfade, and change exactly when you drop down the shaft.
- **🧑‍✈️ Alec (006) fights properly.** He reacts faster and hits whenever he has a clear line. The arrest squad is topped up out of sight.

### 🚂 Train (v1 → v4ah)
- **Walkable heli wagon and locomotive** (007 only). The outside stays exactly as in the original game. The interiors are new: cab, engine room, gangway and hydraulic roof hatches.
- **A new 007 finale.** Trevelyan drops the heli wagon key. You cut the loco door hinges with the watch laser. Red alarm lamps come on at T-10, the wagons explode, and **Train X Extended v2** plays.
- **New intro camera** outside the moving train, smooth at any frame rate. The optional photoreal **HQ textures** can be switched live.

### 🏢 Control
- **New ventilation room (room 93).** It has a roof gun on a real lift with a two-leaf hatch, 3D fans, sounds, a rotating beacon and an alarm light.
- **3D sight and 3D shots** for all 7 roof guns. A new 007 objective, "destroy air ventilation units". Once it is done the **air runs out**: guards suffocate, and Natalya and Boris abort.
- A new generator in room 19 and a lamp you can shoot out.

### 🌊 Caverns · 🌴 Jungle
- **The pump hall floods** (007). The original cave water rises in stages, Bond swims, and guards wade, swim and flee.
- A yellow soldier with 3D sight. A **Control → Jungle easter egg** from the start lift.

### 🏔️ SurBunk – Surface 1 + Bunker 1 as one native level
- **One seamless level.** Bunker 1 sits under Surface at its original size, joined by a shaft and connector tunnel, with 9 combined objectives.
- **Helicopter intro** with a walk-in cabin, where the pilot hands you the sniper rifle. A **finale fight** with elite snipers on watchtowers, grenadiers and silenced stormers.

### 🧱 Bunker 3 (paused)
- **A complete new mission** built on Bunker 2: own setup, 69 guards on 007, objectives O1–O9, a prisoner, a briefing and its own Mission Select tile.

### 🤖 Game-wide gameplay
- **The new 007 difficulty level** (00 Agent base, tougher, smarter enemies). On 007, hostile guards everywhere get **3D sight and 3D shots** that follow Bond's bullet rules.
- **New animations:** death animations, a Golden Gun headshot, water animations, and Bond's left hand screwing the **silencer** on and off.

### 🎨 Graphics · 🔊 Audio · 🌐 Language
- **GRAPHICS page:** render scale, FXAA, sharpening (CAS), colour grade, bloom, VRR/G-Sync. MSAA up to 32x, FOV 60–110, HQ mode.
- **48 kHz audio output** with a resampler, kept on top of the new 1.0.2b audio engine.
- **German translation** with a live DE/EN switch and the Jost font. It is switched off on the installed PC (`language=en`).

---

## 🔀 1.0.2b merge (short)
- The fork had no shared git history with upstream. Its base was identified **by content** as v1.0.1, and the **7 upstream commits** up to 1.0.2b were cherry-picked with authorship kept.
- **New from upstream:** Weapon FOV, HUD Scale, Armor HUD, FPS counter, Fast Pause, Project64 save import, mute when unfocused. It also brings many high-FPS, audio and input fixes.
- **Conflicts resolved** in audio, input, options, video, front-end, gfx and console code. Every mod feature is kept: 48 kHz, silencer bind, MSAA 32x, FOV 60–110, language switch and the GRAPHICS page.
- **Tests (007/d3):** 13 of 14 runs PASS with 0 issues. The 14th is the known issue below.

## ⚠️ Known issues
- **Arkhangelsk arrest scene:** only 2 soldiers end up near Bond (stock minimum 5). The pre-merge build shows exactly the same result, and the scene will be rebuilt.
- Arkhangelsk has no briefing or cutscene for the Facility/Runway part yet, and Runway door 975 is missing.
- Bunker 3 is paused, the Control extension is deferred, and in Caverns guards move slowly in water.
- The Facility ending (PR #1) is separate work and not in this branch.

---

<details>
<summary><b>📜 Full detailed changelog (click to expand)</b></summary>

> **Ground rules that applied to every single change**
> - **Runtime hooks only.** No ROM file was ever modified. The release build uses `GE_ROMDATA_FALLBACK=OFF`;
>   all level, setup, model and text changes are applied at load time to the in-memory copy.
> - **No ROM-derived data or tool executables in the repository** (no extracted audio, textures, models or segments).
>   HD texture / font packs were shipped separately as data files and are not part of this repo.
> - **Single player only.** All new gameplay is gated to single player; multiplayer stays stock.
> - Most new gameplay is **007 difficulty only** (Agent / Secret Agent / 00 Agent stay original unless stated).
> - Every build was tested headless on the build box (Linux build of the same source, software OpenGL)
>   before it was installed; the game was never started by the bots on Rudeboy's PC.

<details>
<summary><b>🔀 1. Upstream 1.0.2b merge (Arkhangelsk v0.3.2, 22 Nov 2026)</b></summary>

**Branch `upstream_1_0_2b`, merge commit `a595586`, based on `arkhangelsk_v0313` (`23e6d50` = Arkhangelsk v0.3.1.3).**

### How it was merged
- This fork has no shared git history with upstream (its first commit is the recovered `arkhangelsk v0.1.1` snapshot).
  The fork base was identified **by content**: 14 files are byte-identical to upstream **v1.0.1** (`6be5920`).
- The 7 upstream commits between 1.0.1 and tag **1.0.2b** were cherry-picked in order, authorship kept
  (upstream `8f6b96e`, `a44126a`, `462e6f9`, `e744947`, `1d6ca96`, `7de0c0f`, `9062f9f`; on this branch `f663758` … `a595586`):
  credit all bundled third-party code + gzip COPYING; romdataTrim / osCreateMesgQueue / texlog rewrite; GCC 15 build fix;
  bondview2 zoom binds on N64-class slots; 32-bit ABI / macOS scoping notes; audio synth keeps running without a device;
  **Project Midas 1.0.2b** (`a595586`, its message contains the conflict notes). Upstream `a59581f` was skipped (duplicate of `1d6ca96`).
- No mod feature was dropped.

### What 1.0.2b brings (now in the mod)
- New: **Weapon FOV**, **HUD Scale**, **Armor pickup HUD**, setting-help box, **FPS counter**, mute when unfocused,
  controller input without focus, aim+down without crouch, look up/down in the KB/M menu, `watch_up`/`watch_down`
  binds, **Fast Pause**, Project64 save import (big-endian `.eep` converted on load).
- Fixes: auto-aim centring while aiming, Dam truck no longer gets stuck, Bond no longer snags on guards at high FPS,
  crackling / uneven gunshot sound, audio not starting on some systems, crosshair moving in coarse steps,
  zoom/aim judder at high FPS, debris/glass/screen animations at high FPS, wide HUD drift, Classic Mode
  (credits, N64 AA), level scripts after a skipped intro swirl, watch inventory skipping items, zoom/lean with
  N64 pads, target-time cheats with Unlock All, GCC 15, high memory use at start-up.

### Conflict resolutions (all mod features preserved)
| File | Resolution |
|---|---|
| `port/src/audio_pc.c` | Kept upstream's new 1.0.2b engine (field-locked frames, drift trim, `portAudioOpenAnyDriver`, stall re-open, `mute_unfocused`). Re-applied the mod on top: `g_PortAudioRate` (48000) / `g_PortAudioBuffer`, SDL_AudioStream resampler (22050 → device rate), `portAudioQueued()` measured in 22050-Hz source bytes (replaces every `SDL_GetQueuedAudioSize`), `portAudioQueue()` incl. Bunker-3 mute silence, stream freed in `portAudioClose`, Train PA mix after `portAcmdRun`, fallback to 22050 Hz if the device or stream cannot be opened. Device period auto = 256 samples scaled to the device rate, rounded down to a power of two (512 @ 48 kHz). |
| `input_pc` / `joy_port` | Silencer stays port action +21; upstream's `watch_up`/`watch_down` become +22/+23; `PM_PORT_LAST = FIRST + 23`. |
| `port_options` | Kept the mod's MSAA 1…32 and horizontal FOV 60…110; added upstream's HUD-scale and weapon-FOV text, a Weapon FOV row (Display) and a Show FPS row (Gameplay). |
| `video.c` | Kept the mod's `language` key next to upstream's `fast_pause`, `armor_hud`, `weapon_fov`, `setting_help`. AA: `vi = s_CfgN64Aa`, floor level = Classic VI ? 4 : 2, plus the mod's 16x/32x levels. |
| `front.c` | Kept the mod's GRAPHICS page rows (render scale, post AA, sharpen, colour grade, bloom, frames in flight, VRR, HQ mode …). |
| `gfx_pc.cpp` | Kept both NoOp tags (mod 0x48, upstream 0x58/0x59). |
| `port_console_env.h` | Kept both `GE_HUDTEST` (mod) and `GE_HUDSCALE` (upstream). |
| `bondview2.c` | Kept the Bunker 3 / SurBunk intro hooks and upstream's swirl logging. |
| `bondwalk2.c` | Mod had only converted CRLF → LF; took upstream's content with LF. |

### Tests (007 / d3, Linux build of the same commit)
- **PASS, 0 issues:** `ws_all`, `full_d3`, `walk_d3`, `restart5_d3`, `fails_walk_d3`, `scene_walk_d3`, `demo_fac_d3`,
  `spawn_full_d3`, `platewalk_d3`, `console_full_d3`, `laser_full` (SLOW flag only, software GL at 1280),
  `full_d3_intro` (SLOW once, re-run PASS).
- **`alec_d3`: 1 issue** – at the arrest only 2 soldiers are near Bond (stock minimum 5). The baseline v0.3.1.3
  build shows **exactly the same result**, so it is pre-existing and not caused by the merge (the scene will be rebuilt).
- Fresh `midas.ini`: all mod keys plus the new 1.0.2b keys are written; every key of an existing mod ini still parses.

### Install (Rudeboy's PC, 22 Nov 09:20)
- Installed as `ProjectMidas.exe` with full backup; `language=en` set in `midas.ini` (German deactivated on request).
- Not included in this branch: the other bot's Facility-ending work (PR #1, `facility_end/bottling`) – untouched.

</details>

<details>
<summary><b>🏭 2. Arkhangelsk – Dam → Facility → Runway as one level</b></summary>

A new single mission that chains **Dam, Facility and Runway** in one continuous level (no loading screen),
following the film's opening: bungee jump from the dam, laser through the plate, drop through the shaft into the
Facility vent, the gas hall / bottling scene with Alec, then out through the conveyor belt to the Runway and the plane.
Shipped first as a separate `ProjectMidas_Arkhangelsk.exe`, from v0.3.2 as the main exe.

### v0.1 – walkthrough (18 Nov 11:40)
- Route: Dam → bungee → platform → rappel into the Facility vent → Facility → exit 57/58 → cargo lift → Runway → plane.
- No guards / objectives yet; 007 walkthrough test PASS 0 issues. Laser plate: hatch opens by itself 20 s after landing.

### v0.1.1 – without doors (18 Nov 11:55)
- 70 of 71 doors removed (Dam 18, Facility 46, Runway 6) for free testing; only the laser-plate hatch kept.
- (Git history of this fork starts here: "recovered arkhangelsk v0.1.1".)

### v0.2 (19 Nov 18:35)
- Variant N: **shared door** – Facility rooms 57/58 = the Runway hut door; Runway unrotated; F69/F70 cut; threshold tiles.
- **Real laser cut**: aim at the drawn bolts, across the plate; fallback only after 20 s without a cut.
- **Conveyor belt joined**: Facility tunnel F70 lofted onto Runway room 2's belt, belt portal.
- Gas only after a destroyed gas tank (stock trigger).

### v0.2.1 – Option H (19 Nov 20:05)
- Dam stays original; Bond lands on the **original ledge** (Dam room 59); Facility + Runway shifted (0, +1210, −535.5);
  the steel plate is the laser plate. Layer-isolation visibility filter: 0 leaks, ledge views identical to stock.

### v0.2.2 – v0.2.3 (19 Nov)
- **Soft bungee jump** with analytic soft landing (1–2 bobs), per-room fog + blending, music crossfade 2.5 s.
- Belt tunnel: crouch-through collision tiles, red wall light / lamp gradient, interior crouch views.
- Shaft design options (env-only) + debug hold.

### v0.2.4 / v0.2.4b / v0.2.4c (19 Nov 22:36 – 23:16)
- Facility vent starts directly under the laser plate; plate lies flat on the ledge; push the plate aside with **use/B**.
- Inside-shaft look-down view; belt with red light + crouching.
- Command line `--ark-spawn-bungee` (spawn before the jump platform).

### v0.2.5 – v0.2.7b (19–20 Nov)
- v0.2.5: watertight shaft from the plate down to the Facility vent; smooth transition.
- v0.2.6/6b: flush plate, real shaft depth from the rim, open shaft into the vent; **dynamic music** with downbeat
  bridges (12 `bridge_*.bin` files from the sound designer, see Audio).
- v0.2.7/7b: first cut of the **Facility film scene** in the gas hall (stock Ourumov pistol anims), restaged for a readable
  6 m cover; `--ark-spawn-gashall`.

### v0.2.8 – v0.2.10 (20 Nov)
- v0.2.8: watertight Dam→Facility shaft (room matrix cache fix), laser plate + use/B push, music change only on the drop,
  console commands `ark_bungee` / `ark_gashall`; film scene **off by default** (`GE_ARK_FILMSCENE` / `--ark-film-scene`).
- v0.2.9: plate flush with the moss (bbox-seated, fills the hole), green-to-blue shaft tint, shaft = 6 whole tiles.
- v0.2.10: bolts seated flush on the plate rim, Dam sky visible through the open hole, plate flicker fixed (flicker harness).

### v0.2.11 – v0.2.14 (20 Nov) – Piton Gun
- **Piton Gun** (item 36, "Grapple Laser" with the watch-laser beam) replaces the watch laser in the start loadout (full charge);
  the 20 plate bolts can only be cut with it (or the watch laser with the All Weapons cheat).
- Option **"Piton Gun Gloves"** (`piton_gloves`, default Off) + main menu row.
- OBJ model loader with `vt`/MTL support (see Props).
- v0.2.12: bolts straddle the plate edge, **smooth native drop** (no camera reset), `ark_bungee`/`ark_gashall` walk at once,
  music never restarts. v0.2.12b: Facility vent drawn from the Dam whenever a sight line through the hole reaches it.
- v0.2.14 = combo of v0.2.13 (Piton Gun) + v0.2.12 + v0.2.12b.

### v0.3 – original contents (20 Nov 20:45)
- **Dam, Facility and Runway with their original guards, objects, doors and objectives (13 objectives)**, chained D → F → R,
  escape in the plane. All routes d0–d3: 0 issues. arkcheck full mode, guard review shots, Dam music.
- Combo with v0.2.14 (Piton Gun, smooth drop, shaft cone fix).

### v0.3.1 (21 Nov 01:55)
- **Film plate** (X cross / hub ring), Piton laser in the measured **film teal-green** (core 55,200,180 / glow 78,198,176)
  fired from the upper barrel, warm impact flare; Piton Gun v7 fully modelled.
- Fixes: crash on the 2nd Arkhangelsk start (model header restore before every load), weapon switch after the Piton Gun.
- New test flow: smoke + parallel matrix (31/31, 0 issues); `GE_ARK_PLATEWALK`.

### v0.3.1.2 (21 Nov 14:35)
- Fix: crash when starting Arkhangelsk from the menu after a Facility/Runway **attract demo** (foreign BG portals resolved
  with `BG_SEG_TO_PTR` + portal range check in `portArkBgReady`). New tests `demo_fac_d3`, `demo_run_d0`. Matrix 33/33.

### v0.3.1.3 – Alec (21 Nov 17:35)
- **Alec (006) fight boost:** faster reaction (aim 60 → 12 ticks), always hits with a clear line (also through railings, never
  through walls/doors, never Bond), kills freely, retargets visible Facility soldiers.
- **Arrest top-up:** dead squad soldiers are replaced out of Bond's view 11 s after Ourumov appears; Alec then holds fire.
- Pushed to GitHub as `23e6d50` on `arkhangelsk_v0313`.

### v0.3.2 (22 Nov 09:20)
- v0.3.1.3 + upstream **1.0.2b** (section 1). 12 bridge bins + Data\Models unchanged; `midas_ini_help.txt` new.

</details>

<details>
<summary><b>🚂 3. Train (v1 → v4ah)</b></summary>

Built 1 Nov → 8 Nov. Principle learned here: **the exterior stays ROM-original, interiors are designed to fit the existing shell.**
The heli wagon and loco/cab are only reachable on 007; on other difficulties the train behaves like the original.

### Train v1 (1 Nov) – walkable heli wagon
- Room 54 (heli wagon) becomes walkable. `GE_TRAINV1=0` switches all Train patches off.

### Train v2 (1 Nov)
- Room 54 rebuilt: ribbed green walls with rough rivets, rounded wall-to-roof transition, roof hatches that open at the start
  (old hatch triangles removed after verification).

### Train v3 / v3b (1–2 Nov)
- **Photoreal textures** for all 89 Train textures, generated from newly made material photos (no game data): wood grain,
  riveted painted steel with chipped paint, rust, leather/fabric; colour themes kept; floors tile in whole tiles; 2048 px.
- Option **"Train Textures" = Original | HQ** (`[display] train_textures`, env `GE_TRAINV3TEX`).
- Gameplay: countdown exactly as original (60 s on all difficulties, pre-roll rules); **Xenia** flees through door 348 after the
  first hit; **Trevelyan** is invulnerable, flees after 3 hits / 20 s and **drops the heli wagon key**; door 348 stays locked
  until the key is picked up, opening it starts the heli departure.

### Train v3c – Natalya stays at the PC
- Fixed the original AI script cases where Natalya abandoned the hack (Bond entering room 53, a destroyed computer, being
  pushed) – she now stays until Boris' location is found.

### Train v4 → v4c – the loco (room 55)
- v4: new walkable **locomotive** – gangway, vestibule, engine room with cabinets and cooler, cab with desk and windows;
  closed exterior; +1 MB room heap only on PC / Train / with loco (`GE_TRAINV4LOCO=0` = v3c).
- v4b: rebuilt 2TE10 hull dropped – **exterior is the ROM loco again** (pixel-identical free-cam shots); only the lower rear
  wall (door opening) and the invisible deck were adapted with ROM textures/UVs.
- v4c: exterior of rooms 53–55 always uses the original ROM textures, even with HQ on (alias texture numbers;
  test switches `GE_TRAINV4C_EXTROM`, `GE_TRAINV4C_FOGORIG`).

### Train v4d → v4h
- v4d: gangway heli wagon → loco widened (22 × 41) – Bond (radius 4.5) got stuck before.
- v4e: heli wagon interior in GoldenEye style – 4 hydraulic arms on the roof hatches (cylinder + rod follow the hatch angle per frame).
- v4f: **FOV 60–110** option (`hfov_wide`, horizontal), HQ texture switch live in pause & main menu, **new intro camera**
  outside the moving train, Train X Extended loop starts when Bond reaches Trevelyan, heli departure visible from outside,
  **new "007" difficulty** (see section 16), PORT cheats **Spark Shower** and **Regeneration**, German texts revised.
- v4g: train exterior back to original; HQ = pure Scale4x upscales of the ROM textures.
- v4h: on 007 the passage to the heli wagon and cab stays open regardless of how the Ourumov/Natalya scene plays out.

### Train v4i → v4p (sounds, console, finale fixes)
- v4i: original hatch/gate sounds back at T-30 / T-23 (all difficulties).
- v4j: **console test commands** `train_finale`, later `train_loco`, `train_t30`, `train_boss`.
- v4k/v4k2: roof hatch starts exactly 1.0 s after the loco door opens, eased motion (v4k2 fixed uninitialised renderer vertices).
- v4l: **all camera effects removed** (sway, bumps, tilt).
- v4m/v4n/v4o: door 348 and door 346 lock fixes after `train_finale` / after killing the guard.
- v4p: "Original" texture mode uses the new interior textures at ROM-like 32×32.

### Train v4p2 → v4p15 (intro)
- Static landscape, only the train moves east; one fixed side camera (v4p3), then one front camera like the outro (v4p4);
  full train length passes; guards/crates hidden only during the intro (v4p5).
- v4p6/v4p7/v4p9: frame jitter at tick rates ≠ 60 fixed (threaded renderer) – final solution: per-frame copy of the room
  vertices (4-slot ring), **no render waits, no input lag**; 9 units per 60-Hz field.
- v4p8: view distance in the intro 9000 instead of 2000. v4p10–v4p15: tunnel, star, bridge and mountains removed from the
  front camera, ROM rails from the outro used; wheels sit on the rail heads. Everything restored at intro end.

### Train v4q → v4aa (finale)
- v4q: at **T-10** all interiors glow red + ALARM3 siren once.
- v4r–v4t: **HQ Omega Seamaster Professional 300M** watch (see Props) on every level in HQ mode.
- v4u: real red warning lamps, new enemies, silencer, noise alarm. v4v: **cut the loco door hinges with the watch laser**
  (≈2.5 s per hinge), random positions, rank C–S. v4w: warning lamps only in Trevelyan's wagon (6, smaller, round).
- v4x: crash at T-10 fixed (lamp glow colour writes), armed extra enemies, loco door via laser.
- v4y/v4z: red light in Trevelyan's room → whole wagon red, 5 hinge pins, alarm stays, **14 wagon explosions**, real alarm lamps.
- v4aa: **loco cab door fully re-modelled** (steel frame, posts, lintel, rivets).

### Train v4ab → v4ah (bug hunts, music, paperclip)
- v4ab/v4ac: two thorough bug & optimisation passes over the train code and the general game code (explosions, collision, AI,
  doors, weapons, menus, room loading, timing, video/input, textures) – e.g. a stopped countdown no longer counts as T-0.
- v4ad/v4ae/v4af: **Train X Extended v2** (new arrangement) on 007; from v4af it starts exactly where the original Train X starts
  (entering the wagon) and loops instead of falling back.
- v4ag/v4ah: dossier **paperclip** moved and its inner wire now pinches the photo (HD texture only).

</details>

<details>
<summary><b>🏢 4. Control</b></summary>

Data: LEVELID 23. Extra rooms only via runtime hooks (`port/src/port_controlpatch.c`); live portal append, scale preserved
across the late stan reload, floor preflight, fail-closed.

### control v1 – v6 (8 Nov) – rejected
- v1 guard room (room 93) west of the start lift, v2 armoury (room 94), v3 four extra guards, v4 console `control_wachstube`,
  v5 activation with ROM data, v6 fix for the instant load crash (collision scale reset after the late stan reload).
- Rudeboy rejected the layout ("only the lift extended"); v7 removed rooms 93/94.

### control v7 (9 Nov 07:46) – ventilation room
- New **room 93 (ventilation room)** north of room 85, built from room 85's own geometry/textures; portal 85↔93; door (clone of a
  stock door); **roof sentry** at pad 233; guards on pads 231/232; ventilation machine with fans, panel, grilles and ducts.
  Rudeboy: "gefällt mir der Raum mega".

### control v8 (9 Nov 15:27)
- Control-style lamp, duct clamps, conduit, hazard stripe, wall grille; baked vertex lighting + contact shadows.
- Fans rotate with a hum; shooting the panel stops the ventilation + short alarm (007); body armour (007); a third guard comes
  in on alarm (007); the sentry starts **retracted in the ceiling** and drops on alarm.

### control v9 (9 Nov) – real lift and hatch
- Roof gun on a real **lift carriage** (guide rails + 3-stage telescopic ram), two-leaf steel **hatch** with bolts, hinges, hazard frame,
  red warning light; timed alarm sequence; real **3D fans** (5 twisted blades, 100°/s).

### control v10 / v11 (9 Nov) – 360° and 3D
- v10: the roof gun gets **360° awareness** and a **3D sight line** fallback (BG ray + prop blocking) – coverage of room 93 from 56 % to 73 %.
- v11: its **shots follow the 3D bullet line** (fixes the "invisible wall" next to the machine column) – 100 % of seen spots hit.

### control v12 (10 Nov)
- Hatch/lift **sounds** (bolt clack, hydraulic hiss, carriage motor with pitch), yellow **rotating beacon**, red pulsing alarm light,
  4 hydraulic cylinders, destroyed gun hangs crooked with sparks + smoke, per-yaw **barrel pitch limits** (barrel never in walls).

### control v13 (10 Nov) – new fans with smooth rotation.

### control v14 (10 Nov 19:03)
- 007: new objective **"destroy air ventilation units"** (panel needs 6 hits with sparks/flicker).
- **All 7 roof guns** of Control recognised by content: wreck with sparks/smoke on all difficulties; 007: 360°, 3D sight + 3D shots.
- **HQ mode** option (`[display] hq_mode`, replaces `train_textures`, compatible).

### control v16 (10 Nov 23:38) – air runs out
- 007: when all ventilation is destroyed, **air runs out**: all enemies suffocate (4 per frame), Natalya aborts (all objectives FAILED)
  and runs the shortest path (Dijkstra) to the lift, Boris says "Puh, die Luft wird dünn hier…" and escapes via his original pad,
  his monitor blinks red. Trevelyan unchanged.

### v18 (11 Nov 02:38) – room 19 generator
- Control **room 19: new generator** (level designer), crane, louder hum. Review fixes (sound bank off-by-one).

### v23 (11 Nov) – shootable lamp
- 007: shooting the ceiling lamp in room 93 darkens the room.

### Deferred
- Control extension (lab, security centre, rebuild) from the level designer – postponed to after Bunker 3 v28.6.

</details>

<details>
<summary><b>🌊 5. Caverns</b></summary>

### v15 (10 Nov 19:48) / v15.1 (20:48) – yellow soldier
- 007: one **yellow soldier** on pad 240 (spiral shaft, room 16) with 3D sight and bullets that follow Bond's bullet rules
  (door windows like Bond: shoot-through, 3 hits break them); console `caverns_soldat`.
- v15.1: soldier now also fires at the ramp edge (muzzle above the shaft broke the stock 2D floor line).

### v20 (11 Nov 04:39) – the pump hall floods
- 007 single player: after the first two pump controls are destroyed, the **pump hall floods**.

### v26 / v26.1 (11 Nov 18:04 / 18:27)
- Flood reworked; **water animations** from the Animation Bot: wading, swimming, treading water, climbing out;
  4 flood fixes (wade/swim never triggered, etc.).

### v27.5 – the real cave water rises
- No blue film any more: the **original cave water** (texture 1508, original gradient) rises itself, in stages
  (stage 1 = all 4 pump consoles destroyed …); Bond swims (no diving); doors 248/250/266/268 open fully and stay open;
  guards get buoyancy + water anims and flee to the top of the spiral.

</details>

<details>
<summary><b>🌴 6. Jungle easter egg (v19)</b></summary>

- v19 (11 Nov 03:34), 007 single player only: arriving in Control's **start lift car** (room 91) can take Bond to the **Jungle**;
  AR33 included. Explosion deaths read their tables via hooks (original tables no longer written).

</details>

<details>
<summary><b>🧱 7. Bunker 3 – new mission (v27 → v28.5.1)</b></summary>

A complete new mission built from Bunker 2's level, with its own setup, guards, objectives and briefing.

- **v27 (11 Nov 19:20):** "BUNKER 3" in Mission Select (unlocked with Bunker 2); Bunker 2 guards (37) and their 81 items removed;
  objectives **O1–O9** (Agent 4, SA 6, 00 8, 007 9); O7 prisoner kneels in a cell opened with B.
- **v27.1 (19:43):** guards per the NPC bot's plan v3 (Agent 20 / SA 34 / 00 48 / 007 69 incl. prisoner), O7 alarm squad,
  own **briefing (EN/DE)** with 4 pages, best times; MAX_PROPS 600.
- **v27.2 (19:52):** heavy guards stay in their room, sniper cones, G6 radio call, L1_post1 looks through T42, general reinforcements
  (00/007: 2 guards at the first alarm), Z1 alarm squad before the cell (Rudeboy's rule).
- **v27.3 (19:57):** heavy guards ignore the radio call; a radio call is not an alarm for prisoner/objectives.
- **v27.4:** real **"Bunker 3" tile** in Mission Select (5th row); level-designer merge (f32 look directions); **PORTMAX 200 → 255**.
- **v28 – v28.4:** first playable version (designer geometry + NPC guards v8), review fixes (missing-pad reads, grate bolts),
  W1 locker, M7 post.
- **v28.5 – surface preview:** boiler (designer), W1 locker door, NPC v8.5/v8.6, smoke-lean anim 76 (256 frames), rock pass.
- **v28.5.1 – fixes from Rudeboy's test:** crash while rappelling (null matrix in third-person intro, affected every level with that intro
  since v28), intro / start weapons (N64 byte order of intro record types on PC), keys at the start (v27 leftover), alarm at tick 300
  (stock CCTV test without height), guards not spawning (spawn clearance radius).
- Bunker 3 paused on 12 Nov (Rudeboy) in favour of SurBunk/Arkhangelsk. Not part of the current exe line.

</details>

<details>
<summary><b>🏔️ 8. SurBunk – Surface 1 + Bunker 1</b></summary>

- **Bunker X Surface (13 Nov 02:00):** new level in Mission Select; jump into the shaft completes the objective and Bunker 1 loads
  *during the fall*, landing in the start vent with Bunker 1 music. 16 test runs, 0 issues.
- **v3 (13 Nov 07:40):** shaft transition with coordinate conversion (factor 0.5258, 180°), Surface sky/fog in the Bunker part,
  shaft gravity, weapon/HUD kept.
- **SurBunk v4 (13 Nov 09:25):** one mission – combined objectives Surface 1 + Bunker 1 (Agent 4, SA 7, 00/007 9) in briefing,
  pause, HUD and debrief; the shot-off grate falls into the Bunker corridor; own Mission Select picture; English texts. 26/26 runs.
- **SurBunk native (17 Nov 02:50):** Surface 1 and Bunker 1 as **one native level** – Bunker at original size under Surface,
  seamless 12-sided shaft ledge, grate with physics, detailed connector tunnel, mission ends at the helipad, music/fog per area,
  weapons/health kept, 9 objectives; fallback to v4 (`GE_SBN=0`).
- **native v2 (17 Nov):** hatch after 4 locks, no camera alarm through walls (3D sight), armour door as airlock, tunnel stairs
  (102 steps), sentry gun in the tunnel (smokes/sparks), grate lies flat.
- **native v3:** tunnel beams follow the stair slope, corner pieces, interrupted light strip, world UVs.
- **native v4 (17 Nov 18:30):** sentry photo for Mission Select + dossier, clean steel paperclip, 4 briefing pages, bunker door 185
  locked from outside, shaft one-way for guards, grate falls into the water, decals, floor grid, alarm button fixed; rappel built (off).
- **v4.1:** rappelling guards on (3 spots), pipes bend into the wall, helipad hint.
- **v4.2 / v4.3 / v4.3.1 / v4.3.2 (17–18 Nov):** **helicopter intro** – new heli model with walk-in cabin, cockpit, sliding door,
  5-blade rotor, approach with banking, 5.5 s touchdown; pilot hands Bond the **sniper rifle**; Bond's own jump animation.
- **v4.4.2 / v4.4.3:** objectives one by one with M/Q radio, compact list, intro polish, music border exactly at bunker door 185,
  Surface 2 X from the first bunker exit to the helipad.
- **v4.5 (18 Nov 10:30) – finale fight:** alarm + radio, 3 elite snipers, 3 grenade launchers (arcing), RC-P90 / dual-D5K silenced
  stormers, MG post; Surface 2 X for the whole finale.
- **v4.6 (19 Nov):** one rope at the jump point, CCTV cones without sight through walls, Jack Wade radio sound for pop-ups,
  clean intro skip, skins Frost Wraith / Ember, pilot in the cockpit.
- **v4.7 (19 Nov 15:25):** elite snipers stand on watchtower copies on the 3 sniper plateaus and fire over the railing.

</details>

<details>
<summary><b>💧 9. Dam</b></summary>

- **HD Dam textures v1 / v2 (30 Oct):** 148 Dam textures fully re-authored as new materials (concrete with formwork and moss,
  painted steel, rock, wood, Cyrillic signage, hazard stripes), mean colour matched to the original, tiling and alpha preserved.
  Data pack only – not in this repo.
- Arkhangelsk uses the original Dam (Option H, section 2); upstream 1.0.2b fixes the Dam truck getting stuck.

</details>

<details>
<summary><b>🤖 10. Game-wide NPC / AI</b></summary>

- **v17 (10–11 Nov):** game-wide **3D sight and 3D shots** for hostile guards on 007 single player (all levels): original floor line
  first, then a true 3D line (BG + objects/doors/glass) with Bond's bullet rules; ±60° cone for unaware guards; civilians,
  invulnerable and story characters (Natalya, Boris …) keep original sight. Sentry guns use the same 3D line.
- Control roof guns (v10–v14), Caverns soldier (v15), SurBunk CCTV (native v2/v4.6) use the same approach.
- **Alec (Arkhangelsk v0.3.1.3):** faster reaction, clear-line hits, kills freely, arrest top-up.
- Bunker 3 guard behaviours (v27.x): heavies, snipers, radio calls, reinforcements, alarm squads.

</details>

<details>
<summary><b>🎞️ 11. Animations</b></summary>

- **v17.1 (11 Nov):** new **guard death animations** (random, 007 only) from the Animation Bot; explosion deaths kept original.
- **v21.1:** crash in the new death anims fixed (`loadAnimationFrame` kept the N64 RAM flag bit in the frame pointer of all 33 port
  animations); crash logs kept as `Data\Logs\crashes\crash_*.log`.
- **v25 / v25.1 / v25.2:** root motion (bodies no longer slide/clip/float), blood and gibs, **Golden Gun headshot** – clean cut,
  head really removed (render hook), feet no longer sink.
- **v26.1:** pelvis joint stored by the anim encoder (bodies no longer sink 30–100 cm), new golden-headshot fall (98 frames), water anims.
- **Silencer hand (v13–v15, 31 Oct):** screw the silencer on/off (V / R3), animated; from v14 **Bond's left hand** enters and twists it in 7 grips.
- Bunker 3: takedown anims 33–37, smoke-lean anim 76. SurBunk: Bond's heli jump.

</details>

<details>
<summary><b>🔫 12. Weapons, props and models</b></summary>

- **Silencer** as port action (+21), animated with the left hand (v13–v15).
- **HQ Omega Seamaster 300M** (Train v4r–v4t): own 3D model (~4000 triangles) in HQ mode on every level – raised arm, watch menu, laser watch.
- **Piton Gun** (Arkhangelsk v0.2.11 → v0.3.1): item 36, film-green beam from the upper barrel, v7 model, optional gloves.
- **OBJ model loader** with `vt`/MTL (`rom:NNNN` textures, own CI4/CI8 BMPs), header texture table and bounds.
- Props: Train lamps/hinges/loco door, Control machine/fans/hatch/lift/generator, SurBunk heli/grate/watchtowers, Ark plate and bolts.
- Paperclip on the dossier (Train v4ag/v4ah, SurBunk v4).

</details>

<details>
<summary><b>🎨 13. Graphics and options</b></summary>

- **HD logo / legal / font pack v1–v14 (30–31 Oct):** HD logos, legal screen, fonts, gun-barrel menu background, battered MI6
  dossier folders, 007/MI6 icons + Brosnan photo; switches `GE_NOHDFONT`, `GE_NOHDTEX`, `GE_NOMODELS` (data pack, not in repo).
- **v12 (31 Oct):** new **GRAPHICS** page – render scale 100–200 %, post AA (FXAA), sharpen (CAS), colour grade, bloom + strength,
  max frames in flight, **VRR/G-Sync**; `config_version=12` migration (anisotropy 16, `maxfps=auto`); texture load cache;
  48 kHz audio.
- **FOV 60–110** (Train v4f, `hfov_wide`), **MSAA up to 32x**, **HQ mode** (Control v14), Train textures option.
- v24: texture stutter on reload fixed (only changed textures discarded).
- 1.0.2b adds Weapon FOV, HUD Scale, FPS counter, Armor HUD.

</details>

<details>
<summary><b>🔊 14. Audio and music</b></summary>

- **48 kHz output** (`audio_rate`, `audio_buffer`) with resampler since v12; kept on top of the 1.0.2b engine.
- **Train X Extended** (v4f, v2 in v4ae/v4af) on 007.
- Control hum/alarm/hatch sounds (v8, v12); generator hum (v18).
- SurBunk music borders + Surface 2 X finale; Jack Wade radio sound.
- **Arkhangelsk dynamic music:** 12 bridge bins with downbeat transitions, crossfades, change on the drop. No ROM audio in the repo.

</details>

<details>
<summary><b>🌐 15. Language and text</b></summary>

- **v10 (31 Oct):** German translation of the whole game text, live **Deutsch/English** switch (`language=de|en`), **Jost** font.
- **v11:** broken letters on NVIDIA/Windows fixed (font buffers below 0x10000000 were read as N64 segment addresses); mission names English.
- **Translation v2 (9 Nov):** 486 texts rewritten in natural Bond-tone German. **v2.1:** "J" missing game-wide fixed in `port_font10.c`.
- Level names stay English. Own briefings for Bunker 3 and SurBunk.
- **22 Nov:** German deactivated on Rudeboy's PC (`language=en`); the feature itself stays in the code.

</details>

<details>
<summary><b>🎛️ 16. Difficulty, cheats, console commands, spawn flags</b></summary>

- **007 difficulty** (Train v4f): 00 Agent base + original 007 setup/objectives, enemy health ×1.6, damage to Bond ×1.5, accuracy ×1.35,
  reaction 0.35, ammo ×0.7, armour ×0.75, explosions ×1.25, sentries ×1.25.
- PORT cheats (single player): **Spark Shower**, **Regeneration**, unlock doors, enemy friendly fire.
- Console (^): `train_finale`, `train_loco`, `train_t30`, `train_boss`, `control_wachstube`, `caverns_soldat`, `ark_bungee`, `ark_gashall`.
- Command line / env: `--ark-spawn-bungee`, `--ark-spawn-gashall`, `--ark-film-scene` / `GE_ARK_FILMSCENE`, `GE_SBN`, `GE_SBRAPPEL`,
  `GE_TRAINV1`, `GE_TRAINV3TEX`, `GE_TRAINV4LOCO`, `GE_HUDTEST`.

</details>

<details>
<summary><b>🛠️ 17. Stability and engine fixes</b></summary>

- v12: stability + memory work (low-heap test like Windows).
- Train v4p6–v4p9: threaded-renderer jitter / input lag.
- v21: anim extras no longer leak into multiplayer after a 007 mission; v21.1: animation pointer crash; crash logs.
- v24: texture stutter. Bunker 3: PORTMAX 255, MAX_PROPS 600, rappel crash.
- Arkhangelsk: room matrix cache (v0.2.8), 2nd-start crash and weapon switch (v0.3.1), attract-demo crash (v0.3.1.2).

</details>

<details>
<summary><b>🧪 18. Tooling and tests</b></summary>

- Per-feature offline test scripts (`port/tools/<feature>/test.sh`), O0/O2/ASan builds with identical logs.
- `b3check` / `s1b1check` box gates, **arkcheck** matrix (`run_arkcheck_v031.sh`, d0–d3, walk/full/restart/demo/spawn/console/laser),
  `ge_imgcheck.py`, clearance generators, low-heap test, image comparisons.
- Linux 32-bit test build (gcc-14 -m32) + Windows i686 cross build (mingw, Large Address Aware).

</details>

<details>
<summary><b>⚠️ 19. Known issues / open items</b></summary>

- Arkhangelsk: arrest scene – only 2 soldiers near Bond (stock 4–6); same before the merge; the scene will be rebuilt.
- Arkhangelsk: no briefing/cut-scene for the Facility/Runway part yet; Runway door 975 missing.
- Bunker 3 paused; Control extension deferred; SurBunk rappelling optional.
- Caverns flood: guards slow in water.
- Dossier paperclip still not perfect.
- Facility ending (PR #1) is separate work, not in this branch.

</details>

<details>
<summary><b>🗓️ 20. Version timeline</b></summary>

| Date | Version | Content |
|---|---|---|
| 30 Oct | HD pack v1–v9, Dam v1/v2 | logos, fonts, dossiers, icons, Dam textures |
| 31 Oct | v10 / v11 | German + Jost font / font fix |
| 31 Oct | v12 | graphics page, 48 kHz |
| 31 Oct | v13 / v14 / v15 | silencer / left hand |
| 1 Nov | Train v1 – v3c | heli wagon, textures, finale |
| 2–8 Nov | Train v4 – v4ah | loco, intro, 007, finale, Seamaster |
| 8 Nov | control v1–v6 | rejected rooms |
| 9 Nov | control v7–v11 | ventilation room → 3D shots |
| 10 Nov | control v12–v16, caverns v15 | sounds, objective, air runs out |
| 11 Nov | v17 – v28.5.1 | 3D sight, anims, generator, egg, flood, Bunker 3 |
| 13 Nov | Bunker X Surface → SurBunk v4 | combined mission |
| 17–19 Nov | SurBunk native – v4.7 | one level, heli intro, finale |
| 18–21 Nov | Arkhangelsk v0.1 – v0.3.1.3 | combined level, Piton Gun, Alec |
| 22 Nov | Arkhangelsk v0.3.2 | + upstream 1.0.2b |

</details>

</details>
