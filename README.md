# 🔥 ARKHANGELSK 🔥

A GoldenEye 007 mod by **Rudeboy**.

*Built on [Project Midas](https://github.com/murkantor/Project-Midas), the GoldenEye 007 PC port.*

**What if Dam, Facility and Runway were never three missions, but ONE?**

Arkhangelsk turns the opening of GoldenEye 007 into a single, seamless story mission running natively in the
decompiled PC port. No loading screens between the levels, no cuts. Just you, a Walther and a whole lot of Soviet soldiers.

## ✨ Features

### One mission, three places
- 🗺️ **Dam, Facility and Runway as ONE level.** All three areas are loaded together with their original guards, objects, doors and objectives – walk from the dam crest to the airstrip without a single loading screen.
- 🪂 **The bungee jump is playable.** Jump off the dam, land at the dam foot, cut the laser plate's bolts with the watch laser and drop straight into the Facility vent.
- 🚪 **One door, two worlds.** The Facility exit doors open straight into the Runway hut – walk through and you're out on the airstrip.
- 🧭 **Own Mission Select entry** with its own briefing pages and the Dam, Facility and Runway objectives combined.

### The Facility
- ☠️ **Gas only when you cause it.** The gas is released only once a gas tank is destroyed, and it only hurts you inside the Facility rooms.
- 🤝 **Alec Trevelyan fights by your side.** 006 aims, reacts and hits much better than in the original – until Ourumov shows up.
- 🧠 **Smarter enemy AI.** Squad tactics: soldiers take cover, flank, fan out, keep away from gas tanks and drums, check doors and react to what they see and hear – fair, but much tougher on 007.

### A film-style finale in the Bottling Room
- 🎬 Alec taken hostage, Ourumov's countdown and warnings ("Cease fire! One stray round and the tanks go up!", "Wait!"), the bomb planted with its 6:00 clock.
- 🛒 **A gas-cylinder cart as cover** (a built-in cart model), the conveyor panel, the belt ride out of the hall – and a pursuit across the runway to the plane while the Facility timer runs down.

### Music
- 🎵 **Dynamic original GoldenEye music.** A beat loop while the alarm runs, **Facility X** at the hostage moment, and smooth 8-bar bridges from Dam to Facility to Runway with the original instruments.

### Mines and models
- 💣 **All three mines remade.** Remote, timed and proximity mines with brand-new HD and low-detail models, blinking LEDs, a countdown ring and the real remote-mine beep.
- 🖼️ **HD props** (mines, door decoder, the 6-minute bomb) with HQ / LQ versions you can switch live (`hq_mode`).

## 📸 Screenshots

<table>
<tr>
<td><img src="docs/images/ark_glass_volley.jpg" alt="Ourumov's glass squad opens fire on the bottling room windows" width="400"></td>
<td><img src="docs/images/ark_door_blast.jpg" alt="The decoder door is blown open" width="400"></td>
</tr>
<tr>
<td align="center"><sub>"Fire!" – Ourumov's squad shoots out the glass</sub></td>
<td align="center"><sub>The decoder door goes up</sub></td>
</tr>
<tr>
<td><img src="docs/images/ark_cease_fire_cart.jpg" alt="Cease fire! Bond pushes the gas-cylinder cart" width="400"></td>
<td><img src="docs/images/ark_conveyor.jpg" alt="The rebuilt conveyor and its control panel" width="400"></td>
</tr>
<tr>
<td align="center"><sub>"Cease fire!" – the gas-cylinder cart as cover</sub></td>
<td align="center"><sub>The rebuilt conveyor and its panel – the way out</sub></td>
</tr>
</table>

<sub>Raw frames from automated test runs of this exact code (software rendering at 640×360, no post effects).</sub>

## 📋 What's inside: full mod list

Everything below is checked against the code in this repository. Single-player only – multiplayer stays as in the
original port. "007" means the 007 difficulty. Options live in `midas.ini` under `[display]` unless noted; most of them
can also be changed in the in-game Port Options.

### 🗺️ The level: Dam → Facility → Runway
- **One mission, no loading screens.** Dam, Facility and Runway are loaded together with their original guards, objects, doors and 13 combined objectives.
- **Own Mission Select entry** (appears once the Dam is unlocked) with its own briefing pages.
- **Original Dam, playable bungee jump** with a soft landing on the original ledge at the dam foot.
- **The laser plate:** 20 bolts you cut with a laser, then you push the plate aside (use/B) and drop down a seamless shaft into the Facility vent.
- **Piton Gun ("Grapple Laser")** replaces the watch laser in your starting kit: a steady green beam from the muzzle to the hit point, no bullet holes, 4× the watch laser's fire rate. (The watch laser still works on the bolts if you have it, e.g. with the All Weapons cheat.)
- **Dam sky and vent visible through the open hole**, watertight shaft walls, no gaps at the seams.
- **Shared door:** the Facility exit doors open straight into the Runway hut.
- **Conveyor joined to the Runway:** the Facility belt tunnel runs on into the Runway's belt.
- **Gas only when you cause it:** the gas comes only after a gas tank is destroyed, and it only hurts you inside the Facility rooms (haze, hiss, coughing).
- **One-way shafts:** whatever you leave undone in the Dam or the Facility stays undone.

### 🎬 The Facility finale (Bottling Room)
- **Film-style lab floor:** light tiles on a grid matched to the corridors, and a floor vent hatch in room 60 that lifts and slides open.
- **Alec climbs out of the vent** with his own climb animation ("For England, James." – "For England, Alec.").
- **Alec clears the lab:** he shoots the scientist – or, if you are quicker, says "You beat me to it, James."
- **The door decoder scene:** the decoder seats visibly in the reader when you use it, Alec pulls it out, carries it in his left hand and plugs it into the inside reader – "Sealing Bottling Room", alarm, music change.
- **Alec as your companion** after the decoder: he follows you and fights armed guards with a clear line, with his own lines ("Thought you cleared the area, James?", "You missed one, James.", "More company, James!").
- **Balcony ambush in room 65:** the two guards come out on the balcony, Alec takes them on the run – one tumbles down the stairs, one falls over the railing (both with new animations).
- **Alec's weapons change:** silenced PP7 first, then he picks up the fallen guard's KF7 Soviet.
- **Ourumov's glass squad:** they line up behind the bottling room windows, "Fire!" – every bullet hole stays visible on the glass until it breaks.
- **Jump through the glass:** soldiers jump through the broken window into the hall with their own jump animation; every jumper killed is replaced by a new one from the back of the lab (up to a limit).
- **The decoder door blows** 20 s after the glass breaks – a real explosion, the door blade flies out onto the catwalk.
- **The storm:** Ourumov's men come down into the hall, Ourumov sprints down behind them; reinforcements come from the back rooms, never spawning in your view.
- **The original hostage scene:** Ourumov behind Alec, "Throw down your weapons... You are surrounded!", "Finish the job, James!", the countdown, "One... Kill him!" – Facility X starts. Shoot Ourumov or Alec during the countdown and Ourumov executes Alec at once.
- **The 6-minute bomb:** a new bomb with a red 7-segment timer. Plant it on the green marker on the rear-right tank ("Timer set: 06:00"); press B at the planted bomb to cut the time to 3:00 ("Timer set to 3:00."). Shooting the bomb sets it off.
- **Cease fire:** "Cease fire! One stray round and the tanks go up!", "Final warning!", "Wait!" – a nervous soldier clips a tank, Ourumov shoots him: "There is no way out for you."
- **Gas tanks are protected** during the finale – only the bomb can take them.
- **The gas-cylinder cart:** walk into it to push it, press B to grab and pull it; use it as cover.
- **The conveyor, rebuilt in one piece:** a new continuous belt with a curve and an incline into the tunnel, an open mouth like in the film (no roller shutter), and a control panel – "Conveyor started."
- **The escape:** ride the belt out (you can turn and shoot), drop onto the Runway, soldiers chase you out of the Facility ("He's on the belt – after him!"). HUD warnings at one minute, 30 s and 10 s – at 00:00 the Facility goes up, so be on the plane in time.

### 🧠 Enemy AI (Arkhangelsk only)
Switch: `ark_combat_ai=1` (default; `0` = the original N64 AI, applies at once). Debug overlay: `ark_ai_debug=1`.
Console: `ark_combat_ai 0|1`, `ark_ai_debug 0|1`.
- **Three-stage awareness:** calm → suspicious ("What was that?", turns and checks) → combat; noticing takes longer outside the field of view and when you crouch.
- **Real 3D sight and line of fire:** guards see and fight you above and below them (stairs, catwalks, towers); glass and see-through grates let sight through but stop bullets.
- **No X-ray, no footstep hearing:** guards react to what they really see and to shots, explosions, alarms, calls and hits – stealth still pays off.
- **Last known position and search** ("Lost him!", "Must have been nothing."), surprise reactions at close range.
- **Line-of-fire check:** no shooting through cover or comrades – they side-step instead.
- **Bursts per weapon class with magazine reloads** ("Reloading!"), suppression from your near misses ("Taking fire!"), crossfire fan-out ("Flanking left/right!").
- **World events:** explosions, broken glass, doors left open, dead cameras, bodies and smoke are noticed; radio and alarms wake neighbouring rooms; unsilenced shots carry much further than silenced ones; smoke blocks sight.
- **Spoken call-outs** in English on screen ("Soldier: Contact!", "There he is!" …).
- **On 007 – combat tactics:** reload behind cover ("Cover me, reloading!"), wounded fall-back ("I'm hit! Falling back!"), blind fire under pressure, weapon roles (SMGs push, rifles hold range), running from live grenades and armed mines ("Grenade! Take cover!", "Mine! Stay back!"), never taking cover next to drums or gas tanks, grenade flush, door checks ("Checking the door."), taking the high ground.
- **On 007 – squad tactics:** an officer per area (if he falls: "They got the officer!", a short chaos, then "I'm taking command – regroup!"), flanking ("Flank him!"), cover fire on reloads, backup calls ("Need backup here!"), alarm runs ("Alarm's on – all units!"), marking your position, relay searches, scientists shouting "Guards! Intruder!" and running, picking up dropped weapons ("Got a weapon!").
- **Fair aim on 007:** accuracy ramps up only while a guard keeps you in view.

### 🤝 Alec (006)
- **Fights properly:** much faster reaction (aims in 12 ticks instead of 60), hits whenever he has a clear line (also through railings, never through walls, doors or Bond) and switches to visible Facility soldiers.
- **Film timing in the finale:** standing shots in the gallery fight, smooth turns, no stray rounds between kills, waits at the decoder door for you.

### 💣 Mines, bomb and props
- **All three mines remade** – Remote, Timed and Proximity Mine with new HD and low-detail models, made for Project Midas by Rudeboy.
- **Remote Mine:** six LEDs chase around it, real recorded beep (`Data/Sounds/remote_mine_beep.wav`).
- **Timed Mine:** a 30-segment countdown ring (green → yellow → red). On 007 it starts at 6:00; pressing use on it cuts it to 3:00, then to 0:10. Other difficulties keep the original fuse.
- **Proximity Mine:** amber sensor windows blink while arming, then a red sweep and a flashing dome when armed.
- **Facility kit:** on arrival in the Facility you get 5 Timed Mines, 5 Proximity Mines and the door decoder.
- **New models for the door decoder and the 6-minute bomb**, both with HQ / LQ versions.
- **Live HQ / LQ switch:** `hq_mode=1|0` swaps the prop models in-game. `hd_models=0` brings back the original N64 models.
- **Stock gas tanks, drums and drum clusters**, and a cart built in code – no third-party models.

### 🎞️ Animations
- **New guard death animations** (random, on 007): a set of new deaths plus a Golden Gun headshot, with root motion so bodies no longer slide, sink or float. Switch: `anim_extras=1|0`.
- **New finale clips:** Alec's vent climb, the stair tumble, the railing fall and the jump through the glass.

### 🎵 Music and sound
- **Music follows the action:** Dam → Facility on the drop down the shaft, an alarm beat in the Bottling Room, **Facility X** at the hostage moment, then the Runway theme. The music never restarts and pauses cleanly with the watch.
- **Composed 8-bar bridges and the alarm beat loop** play when their `.bin` files are next to the exe. They are **not** in this repository; without them the music crossfades instead.
- **48 kHz audio output** with a resampler (`audio_rate`, `audio_buffer`).

### 🎮 Difficulty, options and controls
- **New 007 difficulty preset:** tougher enemies (health ×1.6, accuracy ×1.35, faster reactions), Bond takes more damage (×1.5), fewer ammo and armour pickups. The old 007 sliders are still there as **Custom**.
- **Detachable silencer:** a bindable Silencer key screws the PP7 / D5K silencer on and off, animated with Bond's left hand (`silencer_removable`).
- **GRAPHICS page:** render scale, post AA (FXAA), sharpening, colour grading, bloom and bloom strength, frames in flight, VRR.
- **MSAA up to 32×** (as far as your GPU allows) and **field of view 60–110** (`hfov_wide`).
- **Language:** `language=en|de` – a German translation with a live switch. Note: a fresh `midas.ini` of this build starts in German; set `language=en` for English.
- **HQ Mode extras:** a high-detail Omega Seamaster watch model (`hq_mode`).
- **Console** (`^`): `ark_bungee`, `ark_gashall`, `ark_bottling`, `ark_finale` jump to a point of the mission. Command line: `--ark-spawn-bungee`, `--ark-spawn-gashall`, `--ark-spawn-bottling`, `--ark-spawn-finale`.
- Everything from upstream Project Midas 1.0.2b is kept (Weapon FOV, HUD Scale, FPS counter, Fast Pause and more – see [CHANGELOG.md](CHANGELOG.md)).

### 🛠️ Fixes and stability
- Crash on the second Arkhangelsk start fixed (model headers restored before every load).
- Crash when starting Arkhangelsk after a Facility or Runway attract demo fixed.
- Weapon switch after using the Piton Gun fixed.
- Graphics crash in the finale fixed: bigger per-frame display list pools, overflow guards, glass bullet holes drawn in groups.
- Custom death animations no longer leak into multiplayer; animation pointer crash fixed; crash logs kept in `Data/Logs/crashes`.
- Texture stutter on reload fixed (only changed textures are reloaded).

📜 The full history of every change is in [CHANGELOG_FULL.md](CHANGELOG_FULL.md).

## 🎮 How to play

📖 Two ways to install:
- **[INSTALL.md](INSTALL.md)** – the step-by-step guide (folders, ROM, options, how to check it works, uninstall, troubleshooting, build from source)
- **[AI_INSTALL_PROMPT.md](AI_INSTALL_PROMPT.md)** – a copy-paste prompt you give your AI agent (Grok Bot, Claude Code…) and it sets everything up for you

**Requirements**
- Your own legally dumped **GoldenEye 007 (USA)** ROM – nothing from the ROM is in this repo.
- **No third-party assets:** this repository contains no GoldenEye: Source (GE:S) assets, not even in its history. The gas tanks, drums and drum clusters use the stock game models, and the finale cart is built in code.
- **Single-player story mode only.**

## 🧩 Bonus for modders

The mine models and textures (Remote, Timed, Proximity Mine) were made for Project Midas by Rudeboy and are free for
everyone: use them, change them, drop them into your own mods – no permission or credit required. The standalone
mines-only mod for the original game: [project-midas-mines](https://github.com/Only1Rudeboy/project-midas-mines). Details: [port/assets/custom_props/README.md](port/assets/custom_props/README.md)

---

Made by **Rudeboy** 🎮 &nbsp; #Arkhangelsk #GoldenEye007 #N64 #PCPort
