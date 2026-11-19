/* port_b3v28: v28 Bunker 3 phase 1 runtime hooks, ENGINE-FREE part (tested offline:
 * port/tools/bunker3_v28/test.sh). The engine glue is port_b3v28_game.c. Data: the Level
 * Designer's b3_meta.json through the generated port_b3v28_meta.h (gen_meta.py), keyed by room
 * key and resolved to live room ids once per level (b3vInit). Units: BG (1 BG = 1.854 cm),
 * ticks of 1/60 s. Single player, Bunker 3 only; every hook is off unless the glue says live.
 * GoldenEye feel: vertex colours only (no new light sources, no bloom, no soft shadows), stock
 * SFX, no HUD. */
#ifndef PORT_B3V28_H
#define PORT_B3V28_H
#include <ultra64.h>

#define B3V_MAXROOM 140            /* engine room-array limit (firststaninroom[139]) */
#define B3V_TICKS 60
enum { B3V_MAT_STONE, B3V_MAT_METAL, B3V_MAT_SNOW, B3V_NMAT };

/* generated table rows (port_b3v28_meta.h) */
typedef struct { const char *name, *duct, *below; u8 wall; f32 c[3], n[3]; f32 bolt[4][3]; } B3VGrate;
typedef struct { u16 a, b; u16 q8; } B3VRange;                 /* vertices a..b x q8/256 */
typedef struct { const char *id, *room; f32 pos[3]; f32 radius; u16 r0, nr; } B3VLamp;
typedef struct { const char *room; u16 mul[3]; u16 str; f32 hz; } B3VTint;   /* Q10 */
typedef struct { const char *room; u8 mat, shaft; s16 s0, ns; } B3VFloor;
typedef struct { u8 mat, rect; f32 a[4]; } B3VSurf;
typedef struct { const char *room, *below; f32 c[3], axis[3], radius; const char *lamp; } B3VFan;
typedef struct { const char *name, *room; f32 c[2], radius, y[2]; } B3VWarm;          /* v28.5: circle x/z + y range (BG) */
typedef struct { const char *room; f32 pos[3], dir[3], radius; } B3VSteamVent;          /* v28.5: steam out of a stack */
typedef struct { const char *room, *guard; f32 crate[3], size[3], top, lean[3], gap, pos[3], look[3]; } B3VSmoker;   /* v28.5 */

/* ---- init: resolve the room keys (NULL resolver = the build ids of the meta, harness) ---- */
typedef s32 (*B3VRoomByKey)(const char *key);
s32  b3vInit(B3VRoomByKey resolve);          /* returns the number of unresolved keys */
s32  b3vRoomOfKey(const char *key);
const char *b3vKeyOfRoom(s32 room);
/* the plan-v3 NPC table names doors in the v27 numbering: the ef70147 name at the same spot (or the name itself) */
const char *b3vNpcName(const char *name);
s32  b3vNpcAliasCount(void);
s32  b3vMetaRoomCount(void);
f32  b3vMetaScale(void);                       /* world per BG (b3_meta.json) */

/* ---- 2) laser-only grate bolts ---- */
#define B3V_NBOLTS_MAX 96
#define B3V_BOLT_TOL_BG 8.0f
#define B3V_LASER_CAP_WORLD 300.0f   /* chrprop.c: weapon 23 (ITEM_WATCHLASER) hit depth cap */
s32  b3vBoltCount(void);
const char *b3vBoltName(s32 i, char *buf, s32 n);   /* "<grate>_bolt<k>" */
void b3vBoltPos(s32 i, f32 out[3]);
s32  b3vBoltMatch(const f32 posBg[3], f32 tolBg); /* table bolt within tol, -1 */
void b3vBoltsReset(void);                         /* registry empty (level start) */
s32  b3vBoltTag(const void *obj, s32 bolt);       /* tagging API: obj is bolt i; 0 = full / bad */
s32  b3vBoltOf(const void *obj);                  /* tagged bolt index or -1 */
s32  b3vBoltTagged(void);
/* the filter: 1 = the damage goes through. Untagged objects: always. Tagged bolts: only
 * ITEM_WATCHLASER (explosions, bullets, melee, everything else rejected). */
s32  b3vBoltDamagePasses(const void *obj, s32 item, s32 watchLaserItem);
f32  b3vLaserReachBg(f32 worldPerBg);             /* the hit cap in BG */

/* ---- 5) room light: lamps, alarm pulse, dark rooms ---- */
#define B3V_DARK_THRESHOLD 25
#define B3V_DARK_FLOOR 20
#define B3V_TINT_PERIOD 72            /* fallback period (ticks) when a row has no pulse_hz */
#define B3V_TINT_RATE 2               /* fade in / out, level units (0..1024) per tick / 32 */
s32  b3vLampCount(void);
s32  b3vLampsInRoom(s32 room);
s32  b3vLampShotCount(s32 room);
s32  b3vLampNearest(s32 room, const f32 posBg[3], f32 maxBg);   /* lamp index or -1 */
s32  b3vLampShoot(s32 lamp);              /* 1 = newly shot */
s32  b3vLampIsShot(s32 lamp);
s32  b3vLampRoom(s32 lamp);
s32  b3vLampByVertex(s32 room, s32 vtx);  /* lamp whose fixture vertices hold vtx, -1 */
void b3vLightReset(void);
/* room brightness 0..100 (100 all lamps on / no lamps, B3V_DARK_FLOOR all shot) */
s32  b3vRoomBrightness(s32 room);
s32  b3vRoomDark(s32 room);
f32  b3vVisionFactor(s32 room, s32 diff);  /* dark: Agent 0.4, SA / 00 0.5, 007 0.6; else 1 */
/* alarm pulse: call once per tick; level 0..1024 (fades, LIGHTOP-style sine 0.55..1.0) */
void b3vAlarmTick(s32 alarmOn, s32 dt);
s32  b3vAlarmLevel(void);
s32  b3vAlarmPulse(s32 room);            /* this room's pulse level now (0..1024), 0 = no tint */
/* per-vertex colour: orig RGB -> lamp factors (product, shot lamps), stock-darkened >> 2, red tint */
s32  b3vRoomVertexFactors(s32 room, s32 nvtx, u16 *q8out);   /* returns 1 when any factor < 256 */
void b3vTintRGB(const u8 *in, u8 *out, s32 room, s32 level);
s32  b3vRoomHasTint(s32 room);
void b3vFanFlicker(f32 bladeAngle, s32 on);   /* the fan lamp's core flickers with the blades */

/* ---- 6) acoustics over the portal graph ---- */
#define B3V_MAXPORTALS 256
#define B3V_SHAFT_MUFFLE 2.0f         /* path length inside a shaft counts double (muffled) */
#define B3V_GRATE_NEAR_BG 120.0f      /* the first 120 BG behind a grate are not muffled */
typedef struct { u8 r1, r2, grate; f32 c[3]; } B3VPortal;
void b3vAcuSetPortals(const B3VPortal *p, s32 n);
s32  b3vRoomIsShaft(s32 room);
s32  b3vGratePortal(s32 r1, s32 r2);         /* the portal between a grate's duct and the room below */
/* the listener's field (one Dijkstra per tick) */
void b3vAcuListen(s32 room, const f32 posBg[3]);
f32  b3vAcuDist(s32 room, const f32 posBg[3]);   /* effective distance BG, < 0 = no path */

/* ---- 7) footsteps ---- */
s32  b3vFloorMat(s32 room, f32 xBg, f32 zBg);
#define B3V_MAXSTEPANIMS 64
#define B3V_STEP_EXT 0x4000   /* v28.1: step-table key of PORT_ANIMEXT id k = B3V_STEP_EXT + k (stock = ANIM_ index) */
s32  b3vStepTableParse(const char *text);  /* "anim <extid|stock:name> <frame> [<L|R>] ..." per line; returns lines used */
void b3vStepTableStock(void);              /* fallback: stock walk / run anims, contacts at 1/4 and 3/4 */
s32  b3vStepRows(void);
s32  b3vStepFromFile(void);
/* 1 when a contact frame lies in (prev, cur] of anim id (looping, len frames) */
s32  b3vStepContact(s32 animId, f32 prev, f32 cur, f32 len);   /* 0 none, 1 contact, 2 left foot, 3 right foot */
#define B3V_BOND_STRIDE_BG 42.0f      /* ~78 cm per step at walk */
s32  b3vBondStride(f32 *acc, f32 movedBg, s32 grounded);   /* 1 = a step now */
/* volume 0..32767 for a step: material, speed (BG/tick), crouched */
s32  b3vStepVolume(s32 mat, f32 speed, s32 crouched);

/* ---- 8) snow + breath ---- */
#define B3V_NFLAKES 192
#define B3V_FLAKE_BOX_BG 420.0f
#define B3V_NPUFFS 48
typedef struct { f32 p[3]; f32 ph; u8 alive; } B3VFlake;
typedef struct { f32 p[3], v[3]; s16 age, life; f32 size; } B3VPuff;
s32  b3vRoomOutdoor(s32 room);             /* weatherproof flag off: snow falls */
s32  b3vRoomCold(s32 room);                /* breath visible */
void b3vSnowReset(u32 seed);
/* simulate around the camera; outdoorAt(x, y, z) decides if a flake may be shown there */
typedef s32 (*B3VOutdoorAt)(const f32 p[3]);
void b3vSnowTick(const f32 camBg[3], s32 dt, B3VOutdoorAt at);
const B3VFlake *b3vFlakes(void);
s32  b3vFlakesVisible(void);
void b3vBreathReset(void);
/* ---- v28.5 kessel (designer af45042, b3_meta warm_zones / steam_vents / smoker_spot) ---- */
s32  b3vWarmAt(s32 room, const f32 p[3]);  /* inside a warm zone (circle x/z, y range, room): no breath there */
s32  b3vWarmCount(void);
#define B3V_NSTEAM 40
#define B3V_STEAM_EVERY 9                  /* ticks between puffs per vent (~6.7 / s) */
#define B3V_STEAM_ALPHA 84                 /* peak alpha (33 %): white steam, thinner than the stock smoke */
void b3vSteamReset(void);
/* emit (only while active, i.e. the vent's room is drawn) and move the puffs; puffs already out keep rising */
void b3vSteamTick(s32 dt, s32 active);
const B3VPuff *b3vSteam(void);
s32  b3vSteamAlpha(const B3VPuff *p);
s32  b3vSteamVentCount(void);
const B3VSteamVent *b3vSteamVent(s32 i);
const B3VSmoker *b3vSmoker(void);          /* NULL without smoker_spot */
/* v28.5 thermos prop of SMOKE_LEAN 76 (portAnimExtThermosAttach: pad-local raw, +Z his facing, +X his right, 10 raw = 1 cm,
 * 18.542 raw per BG): the world offset (BG, rounded to the BG vertex grid) of the thermos from its crate-top rest for the
 * attach point a at this frame vs r0 at rest, the chr facing yaw (getsubroty: facing (sin, cos), right (cos, -sin)) */
#define B3V_ANIM_SMOKE_LEAN 76
#define B3V_RAW_PER_BG 18.542f
void b3vThermosOffset(const f32 a[3], const f32 r0[3], f32 yaw, s16 out[3]);
s32  b3vThermosVerts(s32 *v0, s32 *nv);
/* v28.5 surface preview (B3GD_PREVIEW_SURFACE_ONLY=1): the intro + the S3K Kessel surface are playable, the way down is
 * shut - the 4 bolts of the tower grate (S3T -> S3K, LD: the only way down from the Kessel) take no damage at all */
#define B3V_PREVIEW_GRATE "S3_grate_tower"
s32  b3vPreviewBoltLocked(s32 bolt);   /* 1 = a bolt of B3V_PREVIEW_GRATE (table index), -1 / others 0 */
   /* the thermos vertex run in the smoker room (gen_meta), 0 = none */
/* mouth point stub: chr floor pos + facing yaw -> mouth (Animation Bot replaces it with the head joint) */
void b3vMouthPoint(const f32 chrBg[3], f32 yaw, f32 out[3]);
void b3vBreathEmit(s32 chrIndex, const f32 mouthBg[3], f32 yaw, s32 now, s32 running);
void b3vBreathTick(s32 dt);
const B3VPuff *b3vPuffs(void);
s32  b3vPuffAlpha(const B3VPuff *p);       /* 0..255 */

/* ---- 9) fog / sky ---- */
enum { B3V_ENV_BUNKER, B3V_ENV_SURFACE };
s32  b3vEnvForRoom(s32 room);              /* layer-4 rooms (S3K, S3T): Surface fog + sky */

/* ---- intro camera, crouch, fan ---- */
#define B3V_INTRO_SHOTS 2
s32  b3vIntroShot(f32 t, f32 T);           /* 0 = B3_icam0 (Bond at the rope), 1 = B3_icam0b (tower grate) */
s32  b3vCrouchForced(s32 tileSpecial);     /* stan special low nibble 1 = crawl tile */
/* v28.2 Bond intro (swirl): ROPE_LAND 56 (Animation Bot c6c4178 / 8d8e262, rope foot ring z 1058, anchor
 * (-1900, 692, 1131) = designer S3_rope_top) starts with the chr on the rope, B3V_ROPE_BACK BG behind S3_start
 * (gen_b3bond.py start_z() - S3_start z), facing the rock, and walks/turns onto S3_start facing the tower grate.
 * b3vRopeStart: spawn xyz (S3_start) + spawn yaw -> chr start xyz + yaw; 0 = Bond does not face the tower
 * (yaw pi +- 0.1, world -Z) -> stock intro anim. Yaw convention: facing = (sin yaw, 0, cos yaw). */
#define B3V_ANIM_ROPE_LAND 56
#define B3V_ROPE_BACK 37.978f
s32  b3vRopeStart(const f32 spawn[3], f32 yaw, f32 out[3], f32 *outYaw);
#define B3V_FAN_DPS 300.0f
#define B3V_FAN_SPINDOWN_S 4.0f
f32  b3vFanStep(f32 *ang, f32 *speed, s32 on, f32 dt);   /* returns the angle (rad) */
const B3VFan *b3vFan(void);
/* v28.1 bunks (anims 52 BUNK_LIE / 53 BUNK_WAKE, Animation Bot f31527a): the anims fit only lower bunks whose
 * stand-up point lies on the guard's left, (head.z, 0, -head.x), 52 BG beside, the surface 32 BG over the floor */
#define B3V_BUNK_SIDE_BG 52.0f
#define B3V_BUNK_SURF_BG 32.0f
s32 b3vBunkFits(const f32 surf[3], const f32 head[3], const f32 standup[3]);
f32 b3vBunkYaw(const f32 head[3]);   /* the chr faces the foot end: atan2(-head.x, -head.z) */
/* v28.3 W1 locker door (Animation Bot 61 LOCKER_OPEN / 62 LOCKER_RUMMAGE, getter portAnimExtLockerDoorAngle): the door angle
 * (deg, 0 shut .. 95 open) for this tick. anim = 61 / 62 while a guard plays it (frame, animDeg = the getter), else 0:
 * no close anim exists (the right-hinged door cannot be shut from the handle side), so the door eases shut by itself
 * (>= 30 deg/s, about 1 s from 95). dt in seconds. */
#define B3V_ANIM_LOCKER_OPEN 61
#define B3V_ANIM_LOCKER_RUMMAGE 62
#define B3V_DOOR_GRIP_F 24.0f
#define B3V_DOOR_SHUT_MIN_DPS 30.0f
f32 b3vLockerDoorStep(f32 cur, s32 anim, f32 frame, f32 animDeg, f32 dt);
/* v28.5 W1 locker move exception (option a): the engine holds a chr's root motion off the blocked floor in front of the
 * locker (chr.c sub_GAME_7F01F614: stanTestVolume, chr radius 10.8 BG; the block = the stock box x -1543..-1509, z 807..841,
 * kept so Bond never stands in the door swing). The guard playing 61 / 62 must reach (-1527.8, 838.7) inside it. Exception,
 * only for that one chr, only inside the corridor round the 61 root track (x -1566..-1527.7, z 831.8..846.3, + margin):
 *  - tagged when a chr in W1 plays 61 / 62 with his root in the corridor; his last legal spot (src, on stan) is kept
 *  - root moves that stay in the corridor are taken without the stan test (prop->stan stays the legal tile, W1 floor flat)
 *  - a move out of the corridor gets the stock test FROM the legal spot (so the way out is a normal, legal move);
 *    held B3V_LK_HELD_MAX times in a row: he slides back toward the legal spot (never stuck in the corridor)
 *  - untagged as soon as his root is out of the corridor or he left W1; every other chr and Bond (bondwalk, not this
 *    function) keep the stock tests, so the blocked floor stays blocked for everyone else. */
#define B3V_LK_X0 (-1570.0f)
#define B3V_LK_X1 (-1525.5f)
#define B3V_LK_Z0 827.5f
#define B3V_LK_Z1 850.0f
#define B3V_LK_HELD_MAX 20
enum { B3V_LK_STOCK, B3V_LK_TAKE, B3V_LK_FROM_LEGAL };
typedef struct { s32 chr; s32 phase; f32 legal[2]; s32 held; s32 last; } B3VLockerEx;   /* chr -1 = nobody; phase 1 anim, 2 way out */
void b3vLockerExReset(B3VLockerEx *e);
s32  b3vLockerCorridor(f32 x, f32 z);
/* src / dst root x/z in BG; dst may be changed (slide back). Returns B3V_LK_STOCK / _TAKE / _FROM_LEGAL (e->legal) */
s32  b3vLockerExStep(B3VLockerEx *e, s32 chrnum, s32 inAnim, s32 inW1, const f32 src[2], f32 dst[2]);
void b3vLockerExResult(B3VLockerEx *e, s32 chrnum, s32 moved);   /* after a _FROM_LEGAL test: held or not */
/* ---- v28.4: Main's side of the NPC v8.4 seams (Animation Bot 69-75, anim-v25fix 68ffd40), engine-free parts ----
 * (engine glue: port_b3v28_v84.c; NPC side: port_bunker3_guards_v8.inc, port_bunker3_hooks_v8.h v8.4) */
#define B3V_ANIM_AIM_UP 69
#define B3V_ANIM_FLASHLIGHT_UP 70
#define B3V_ANIM_LIMP 71
#define B3V_ANIM_SHOULDER_HOLD 72
#define B3V_ANIM_RELOAD 73
#define B3V_ANIM_DUCK 74
#define B3V_ANIM_HEAD_TURN 75
/* 71 LIMP walks 12.3 raw/frame (stock walking 47, Animation Bot README): the offscreen travel factor */
#define B3V_LIMP_SPEED (12.3f / 47.0f)
f32  b3vWrapPi(f32 a);                      /* -> (-pi, pi] */
/* 75 HEAD_TURN: the stored root yaw is engine root motion (anim_converter rootmotion.py: heading += yaw[f]), so the engine
 * already turns the chr ~+90 (flipped ~-90) by f58. At the anim's exit Main makes the facing exactly start + sign x 90 deg
 * (B3V_HT_CLEAN_F = the Animation Bot's clean window f59-71, or its end): that is a pull of ~0 when the engine turned him and
 * the full +-90 if it did not; an earlier exit (hit / death, frame < 59) keeps what the engine did (0). A delta beyond 115 deg
 * means something else turned him: 0. Returns the yaw delta to add (rad). */
#define B3V_HT_CLEAN_F 59.0f
f32  b3vHeadTurnPull(f32 startYaw, s32 sign, f32 curYaw, f32 lastFrame);
/* 74 near miss: a bullet of Bond passing within B3V_NEAR_MISS_BG (60 cm) of the chr's body axis (B3V_BODY_LO..HI over his
 * floor) without hitting him; only the part of the shot before its end (wall / floor) counts */
#define B3V_NEAR_MISS_BG 32.4f
#define B3V_BODY_LO_BG 16.0f
#define B3V_BODY_HI_BG 97.0f
f32  b3vSegSegDist(const f32 a0[3], const f32 a1[3], const f32 b0[3], const f32 b1[3]);
s32  b3vNearMiss(const f32 gun[3], const f32 end[3], const f32 chrFloor[3]);   /* 1 = near miss (BG) */
/* NPC 7.11 b3gdOnShotThroughGrate: the shot segment p0 -> p1 (BG) crosses grate g's plane inside its opening (bolt square
 * + B3V_GRATE_EDGE_BG); g = kB3vGrates order (= b3_meta grates = the NPC's live grate index) */
#define B3V_GRATE_EDGE_BG 6.0f
s32  b3vGrateCount(void);
const char *b3vGrateName(s32 g);
const B3VGrate *b3vGrate(s32 g);   /* NULL outside 0..count-1 */
const char *b3vGrateDuct(s32 g);
s32  b3vShotCrossesGrate(s32 g, const f32 p0[3], const f32 p1[3]);
/* 69 shaft noise: Bond moving (> B3V_SHAFT_MOVE_BG per tick, 8-tick mean) on a crawl tile / in a shaft room, his position
 * inside the room's x/z bounds, at or over its ceiling (top vertex - B3V_SHAFT_TOL_BG) and at most B3V_SHAFT_ABOVE_BG above */
#define B3V_SHAFT_MOVE_BG 0.25f
#define B3V_SHAFT_TOL_BG 12.0f
#define B3V_SHAFT_ABOVE_BG 160.0f
s32  b3vShaftAbove(const f32 bond[3], const f32 roomMin[3], const f32 roomMax[3]);
/* 70 FLASHLIGHT_UP: portAnimExtLightRay is chr local raw (+Z facing, +X his right, y 0 = floor, 10 raw = 1 cm); s = BG per raw */
void b3vChrLocal(const f32 floorBg[3], f32 yaw, f32 s, const f32 local[3], f32 out[3]);
void b3vChrDir(f32 yaw, const f32 local[3], f32 out[3]);
/* the cone, N64 style: vertex colour only, translucent (no new light source, no texture): B3V_BEAM_SEG trapezoids turned to
 * the camera about the beam axis, alpha fading along the beam and when seen end-on, plus a lens glow (camera facing, glue) */
#define B3V_BEAM_SEG 3
#define B3V_BEAM_HALF_DEG 11.0f
#define B3V_BEAM_LEN_MIN_BG 60.0f
#define B3V_BEAM_LEN_MAX_BG 270.0f
#define B3V_BEAM_ALPHA 96
typedef struct { f32 p[4][3]; u8 a[4]; } B3VBeamQuad;
f32  b3vBeamLen(const f32 origin[3], const f32 target[3]);   /* to the target + 60 BG, clamped */
s32  b3vBeamQuads(const f32 origin[3], const f32 dir[3], f32 len, const f32 cam[3], B3VBeamQuad out[B3V_BEAM_SEG]);
s32  b3vBeamGlowAlpha(const f32 origin[3], const f32 dir[3], const f32 cam[3]);   /* 0..255, brighter end-on */
/* 73 / 72 cue frames -> stock sounds (B3V8_CUE_MAG_OUT 0 / MAG_IN 1 / MAG_SLAP 2; SHOT_1H 3 is a real stock shot, no sfx here):
 * mag out = EMPTY_GUN_FIRE (dry latch click), mag in = PICKUP_AMMO (clip seats), slap = GUN_RIFLECOCK; vol 0..32767 */
s32  b3vCueSfx(s32 cue, s32 *vol);
/* v28.5.1 security cameras: the stock CCTV test (propobj.c) is range + yaw +-45 deg + a 2D floor line, no height,
 * so a camera saw Bond through floors and ceilings - the W1 camera below the surface saw him on S3_start and
 * raised the alarm 300 ticks in (CCTV_ALARM_FRAMES). In Bunker 3 a camera sees Bond only on its own storey
 * (his prop y - the eye, ~86 BG above his floor - between its look floor - B3V_CCTV_BELOW_BG and its mount
 * + B3V_CCTV_ABOVE_BG, BG units; storeys are 420+ BG apart, mounts 145-187 BG above their floor) and never
 * while the intro runs (not first person). stock = the stock verdict; returns the Bunker 3 verdict. */
#define B3V_BOND_EYE_BG 86.0f
#define B3V_CCTV_ABOVE_BG 20.0f
#define B3V_CCTV_BELOW_BG 100.0f
s32  b3vCctvSees(f32 mountY, f32 lookY, f32 bondY, s32 introRunning, s32 stock);
#endif
