/* port_bunker3: Bunker 3 = stock Bunker 2 (LEVELID_BUNKER2) + a large extension
 * built only sideways and downwards (67 new BG rooms 70..136, 4 layers).
 * Runtime hooks only; ROM files are never modified. See
 * port/tools/bunker3/INTEGRATION.md for the call sites Main has to add. */
#ifndef PORT_BUNKER3_H
#define PORT_BUNKER3_H
#include <ultra64.h>
/* Bunker 3 is its own mission (Mission Select slot "Bunker 3") on the Bunker 2 stage files.
 * Every hook below does nothing unless the flag is on. Main calls portBunker3SetActive(1) when
 * the mission is started from the new slot and portBunker3SetActive(0) for every other start
 * (default 0 = Bunker 2 stays byte-identical stock). Other modules (animation bot, NPC bot)
 * only read portBunker3Active(). */
int  portBunker3Active(void);
void portBunker3SetActive(int on);
/* bg.c load_bg_file, right after portControlLevelBegin(levelid, gptr_stan) */
void portBunker3LevelBegin(s32 levelid, void *stanfile);
/* boss.c, next to portControlMemaExtra */
s32 portBunker3MemaExtra(s32 stage);
/* bg.c, right after portControlBgReady() (before initializeRoomData) */
void portBunker3BgReady(void);
/* bg.c bgLoadRoomVtxData / bgLoadRoomPrimaryGdl pre-hook, chained like
 * portControlRoomData (same contract: 1 = served, *size < 0 = refuse). */
s32 portBunker3RoomData(s32 room, s32 kind, u8 *dst, s32 len, s32 *size);
/* bg.c post-decompress hooks, chained after portTrainRoomVtx/Gdl/SecGdl */
s32 portBunker3RoomVtx(s32 roomnum, u8 *dst, s32 len, s32 result);
s32 portBunker3RoomGdl(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded);
s32 portBunker3RoomSecGdl(s32 roomnum, u8 *dst, s32 expanded);
/* lv.c, next to portControlTick() */
void portBunker3Tick(void);
/* 1 while the extension is live (for other port modules / the NPC bot) */
s32 portBunker3Live(void);
/* prop.c proplvreset2, right after portControlSetup(): a stock double door in every new door
 * frame, waypoint pads + path graph through every door (all difficulties); single player only:
 * cameras, alarms, vent gratings. Fail closed: any mismatch keeps the stock setup. */
void portBunker3Setup(void);
s32 portBunker3SetupLive(void);
/* number of PROPDEF_CCTV / PROPDEF_ALARM records Bunker 3 placed, read live from the setup;
 * *destroyed = how many of those are destroyed right now (objectives). 0 when not live. */
s32 portBunker3StealthCount(s32 type, s32 *destroyed);
/* Lookup for the NPC bot (names: port/tools/bunker3/docs/bunker3_names.json, e.g. "B1_post1",
 * "O2_gallery1", "L3_objective1", "A10", "C16", "G07"; the old pads.json names "bunker3_*" work too).
 * All return live ids (stock counts read at setup time) or -1 when Bunker 3 / the setup hook is not live
 * (cameras, alarms, gratings: also -1 outside single player).
 *   PadByName: pad id as used in setup records (waypoints / plain pads: pad index; cameras, alarms,
 *              gratings: 10000 + bound pad index);  WaypointByName: waypoint id (waypoints only).
 *   WaypointPad/WaypointId(n): Bunker-3 waypoint index n -> pad id / waypoint id.
 *   CamPad/AlarmPad/GratePad(i): i-th camera / alarm / grating (C01 = 0, A01 = 0, G01 = 0) -> 10000 + bound pad. */
s32 portBunker3PadByName(const char *name);
s32 portBunker3WaypointByName(const char *name);
s32 portBunker3WaypointPad(s32 n);
s32 portBunker3WaypointId(s32 n);
s32 portBunker3CamPad(s32 i);
s32 portBunker3CamHeights(s32 pad, f32 *mountY, f32 *lookY);   /* v28.5.1: -1 = not a Bunker 3 camera */
s32 portBunker3AlarmPad(s32 i);
s32 portBunker3GratePad(s32 i);
s32 portBunker3BoltPad(s32 i);   /* bolt plain pad (names kind 8), -1 when not live */
/* HiddenPad(i): i-th hidden wall (H01 = 0) -> 10000 + bound pad.  SitPad(i): seats (i < B3_NSEATS, names *_seatN)
 * then bunks (names *_bunkN) -> pad id; pad on the seat / lying surface, look = facing / head direction.
 * RoomByKey("S1"): bg room id of a Bunker 3 room (O7 room test), -1 when not live. */
s32 portBunker3HiddenPad(s32 i);
s32 portBunker3SitPad(s32 i);
s32 portBunker3BunkFrame(s32 pad, f32 surf[3], f32 head[3], f32 standup[3]);   /* v28.1, BG; 0 = not a bunk */
s32 portBunker3BunkPose(s32 pad, f32 *yaw);   /* v28.1 (port_b3v28_game.c): 1 = anims 52/53 fit this bunk, yaw = facing */
s32 portBunker3RoomByKey(const char *key);
const u8 *portBunker3RoomOrigVtx(s32 room, s32 *nvtx, s32 *nStatic);   /* v28 */
s32 portBunker3RoomOrg(s32 room, f32 out[3]);                          /* v28 */
/* v27 Main: append propdef records (keys, armour, objectives) before END in the live setup copy */
s32 portBunker3AppendDefs(const u32 *words, s32 n);
u32 *portBunker3DefAt(s32 word);
/* ---- v27 Main game layer (port_bunker3_game.c) */
void portBunker3GameSelectStage(s32 stage);          /* boss.c before the MEMA hooks: SetActive(1) only for the Bunker 3 entry */
void portBunker3GameSetup(void);                     /* prop.c right after portBunker3Setup() */
void portBunker3GameTick(void);                      /* lv.c right after portBunker3Tick() */
s32  portBunker3SkipGuardRec(const void *rec);      /* v27.1 prop.c: per record, only the stock ones (before the plan v3 guards) */
s32  portBunker3SkipGuards(void);                    /* prop.c: stock PROPDEF_GUARD records not expanded */
s32  portBunker3ObjectiveStatus(s32 n, s32 *status); /* objective_status.c get_status_of_objective */
const char *portBunker3Lang(s32 slot);               /* language.c langGet */
s32  portBunker3GrenadeBlocked(void *chr);           /* chraction.c actor_draws_throws_grenade_at_player_if_possible */
f32  portBunker3MoveFactor(void *chr);               /* chraction.c chrlvModelScaleAnimationRelated (offscreen travel) */
void portBunker3ThrowRelease(void *prop, void *owner, f32 *speed);   /* propobj.c objDrop DROPTYPE_THROWGRENADE */
void portBunker3PhotoTaken(void);                    /* chrprop.c ITEM_CAMERA */
s32  portBunker3MenuEntry(void);                     /* front.c: mission_folder_setup_entries index of Bunker 3 */
void portBunker3PatchBriefing(u16 *brief, u16 *objPairs, s32 nobj);   /* v27.1 front.c: after the briefing load */
s32  portBunker3BestTime(s32 folder, s32 row);      /* v27.1 file.c: Data/Saves/bunker3_times.bin, row 0..2 difficulty, 3 007, 4 custom */
s32  portBunker3TimeRow(s32 difficulty);
s32  portBunker3SuppressSave(void);                  /* file.c end_of_mission_briefing */
/* v28.3: hinged door rotors (W1 locker): angle in rad about +y through the hinge; the tick writes the vertices */
void portBunker3DoorSet(s32 rotor, f32 rad);
f32  portBunker3DoorGet(s32 rotor);
void portBunker3DoorsReset(void);
s32  portBunker3LockerDoorRotor(void);   /* -1 = none in the generated level */
s32  portBunker3RoomDoorVtx(s32 room, s32 *v0, s32 *nv);   /* a door rotor's vertices in the room, 0 = none */
#endif
