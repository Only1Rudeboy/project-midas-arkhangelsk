/* port_bunker3_hooks_v8.h - NPC bot plan v8: the seams between the Bunker 3 guard AI (port_bunker3_guards.c,
 * block "v8") and the engine hooks Main builds. NOTHING here is engine code of Main: the defaults in
 * port_bunker3_hooks_v8.c are safe stubs (log once / "no"), compiled out as soon as Main defines
 * B3V8_MAIN_HOOKS and provides the real functions. All rooms are bg room ids (portBunker3RoomByKey),
 * positions are world units (pad->pos), ticks 60 per s. Plan sections in brackets.
 *
 * A) Main -> NPC: events Main calls (implemented by the NPC bot in port_bunker3_guards.c)
 *    b3gdOnGrateOpen(g)        the 4 bolts of grate g are gone and the grate opened / fell (7.3, 7.10).
 *                              g = live grate index (kB3Names kind 4 = kB3Grates order = b3_meta "grates").
 *                              Laser-only bolts (objApplyDamage, ITEM_WATCHLASER, 160 BG) stay Main's hook.
 *    b3gdOnShotThroughGrate(g) a bullet of Bond crossed the opening of grate g (open or closed) (7.11).
 * B) NPC -> Main: requests (Main draws / shows)
 *    b3hFlashlight             light cone from the guard's hand to 'target' for 'ticks' (7.3: 4 s), also visible
 *                              from above through the grate; stops early on b3hFlashlightOff.
 *    b3hRadioText              optional short mission text of the M7 radio check (7.2): kind 0 "post asked",
 *                              1 "no answer", 2 "all quiet"; post = row pad name. No voice, no PD quips.
 * C) NPC asks Main: queries (stubs answer "no" -> the behaviour stays off)
 *    b3hRoomDark(room)         1 while the room's brightness is below the dark threshold (shot lamps, 7.15)
 *    b3hFootprints(room)       1 while Bond's wet footprints (30 s) lie in the room (7.14)
 *    b3hBondAimsAt(chrnum)     1 while Bond aims at that chr (gun up, aim ray near the chr) (7.16, 007 only)
 *    b3hDanger(room, pos)      1 + pos of a live grenade / mine lying on the floor of the room (7.18)
 *    b3hDoorOffRest(room)      1 if a door of the room stands open against its rest state (7.10, 00/007)
 *    b3hNearMiss(chrnum)       1 if a shot of Bond hit close to the chr without hitting it (7.13 duck, TODO anim)
 * v8.4 (Animation Bot 69-75; new seams, stubs in port_bunker3_hooks_v8.c until Main builds with B3V8_MAIN_HOOKS_V84):
 * A) Main -> NPC (implemented in port_bunker3_guards_v8.inc)
 *    b3gdOnChrHit(chr, hitpart) call from chraction.c handles_shot_actors() right after 'self->numarghs++' (the hit part is
 *                              known only there and is NOT stored in the chr; act_preargh.unk03c keeps it only on the
 *                              PREARGH path). Leg -> LIMP 71 (left = flipped), left arm/shoulder/hand -> SHOULDER_HOLD 72,
 *                              and any running NPC reaction anim stops at once (hit = immediate break).
 *    b3gdOnNoise(pos, room)    a small noise Bond made at pos (world units, bg room): bolt / ricochet / dropped item ...
 *                              -> HEAD_TURN 75 of a calm guard that has it to his side.
 *    b3gdMoveAnim(chr, speed, &flip)  getter for Main's move-anim hook (portB3vMoveAnim / portB3vMoveAnimSet): the animext
 *                              id to walk with (71 LIMP while a leg is hit, flip = 1 for the left leg) or -1 = Main's
 *                              choice (heavy walk 59 / stock). LIMP root speed is 12.3 raw/f vs stock walking 47
 *                              (Animation Bot): Main's offscreen factor portB3vMoveFactor wants ~0.26 for it.
 * B) NPC -> Main
 *    b3hHeadTurn(chrnum, sign) HEAD_TURN 75 started: sign +1 = to his RIGHT (unflipped, the anim ends with root yaw +90),
 *                              -1 = to his LEFT (played flipped: Main must pull the facing to yaw -90). The NPC code
 *                              never turns him itself (no double turn); it only reads the yaw afterwards.
 *    b3hAnimCue(chrnum, anim, cue)  a cue frame of g_b3v8Cues was crossed: RELOAD 73 f14 mag out / f43 mag in / f49 slap
 *                              (B3V8_CUE_MAG_*) -> Main plays the sound at the chr; SHOULDER_HOLD 72 f6 / f26 / f44
 *                              (B3V8_CUE_SHOT_1H) -> Main fires one stock shot of the chr's gun (one-handed).
 *                              FLASHLIGHT_UP 70: b3hFlashlight as before; while the chr plays 70 Main takes origin / dir
 *                              of the cone from portAnimExtLightRay(70, frame, ...) (chr local -> model matrix).
 * C) NPC asks Main
 *    b3hShaftNoise(room, pos)  1 + pos (world) while Bond moves in a vent / crawl tile right above 'room' (crawl 58
 *                              context; Main knows the crawl tiles, portB3vForceCrouch) -> AIM_UP 69. Stub 0.
 *    b3hNearMiss(chrnum)       (v8) now used: 1 in the tick a shot of Bond passed close by without hitting -> DUCK 74.
 * D) Still Main only (no NPC seam needed): rescue window without limit (done v28 b1357de), bunk anims 52/53 into
 *    the Bunker 3 enum + bunkLieAnim(), smoke 54 / grate react 55 into the enum, room brightness + vertex dimming,
 *    reload gap on 007 (7.13), finer hit dispatch / limp (7.12, needs anims). */
#ifndef PORT_BUNKER3_HOOKS_V8_H
#define PORT_BUNKER3_HOOKS_V8_H
#include <ultra64.h>
/* A) implemented in port_bunker3_guards.c */
void b3gdOnGrateOpen(s32 grate);
void b3gdOnShotThroughGrate(s32 grate);
/* B) */
void b3hFlashlight(s32 chrnum, const f32 *target, s32 ticks);
void b3hFlashlightOff(s32 chrnum);
void b3hRadioText(s32 kind, const char *post);
/* C) */
s32 b3hRoomDark(s32 room);
s32 b3hFootprints(s32 room);
s32 b3hBondAimsAt(s32 chrnum);
s32 b3hDanger(s32 room, f32 *pos);
s32 b3hDoorOffRest(s32 room);
s32 b3hNearMiss(s32 chrnum);
/* v8.4 */
void b3gdOnChrHit(void *chr, s32 hitpart);
void b3gdOnNoise(const f32 *pos, s32 room);
s32 b3gdMoveAnim(void *chr, s32 speed, s32 *flip);
void b3hHeadTurn(s32 chrnum, s32 sign);
void b3hAnimCue(s32 chrnum, s32 anim, s32 cue);
s32 b3hShaftNoise(s32 room, f32 *pos);
#endif
