/* Facility ending, package 1 (runtime only). Driven from portArkRtTick.
 * Package 3 starts when the phase is PORT_ARK_FE_BROKEN (the glass is down,
 * the squad is still behind it, the decoder door is still held shut).
 * The glass-room Ourumov (chr 0xC0) is the only one. His return list is the
 * stock hostage countdown, merged ai_22 (0x42b); set his ailist to that, or
 * Return, to start it. chrFindByLiteralId of the stock id (merged 0x8e) is him.
 * Package 2 is not implemented: the ten stock main tanks stay the targets
 * (Facility propdefs 106,108..124, merged index 328+n, merged tags 21..30)
 * and the mines are timed mines (ITEM_TIMEDMINE), not the old film-scene grid. */
#ifndef PORT_ARK_FACEND_H
#define PORT_ARK_FACEND_H

#include <ultra64.h>

typedef enum PortArkFacendPhase {
    PORT_ARK_FE_IDLE = 0,
    PORT_ARK_FE_SEALED,       /* decoder door shut, Alec's stock dialog plays */
    PORT_ARK_FE_GALLERY,      /* after "Fate.": alarm, two soldiers, Alec invulnerable */
    PORT_ARK_FE_GLASS,        /* Ourumov behind 12 guards; Alec walks to pad 124 */
    PORT_ARK_FE_BROKEN,       /* glass down; package 3 hooks here */
    PORT_ARK_FE_MINES,        /* package 2 reserved */
    PORT_ARK_FE_TIMER,        /* package 2 reserved: 6-minute countdown */
    PORT_ARK_FE_DOOR_BLAST,   /* package 3 reserved */
    PORT_ARK_FE_SURRENDER,    /* package 3 reserved */
    PORT_ARK_FE_LEVEL_BOOM    /* package 4 reserved */
} PortArkFacendPhase;

/* Stock Facility ids. The full v0.3 setup remaps pads +367, propdefs +328,
 * chrs +0x40, tags +20 (port_ark_setup.h ARKS_NP_D, port_ark_setup3.h). */
#define PORT_ARK_FE_PAD_BASE     367
#define PORT_ARK_FE_PD_BASE      328
#define PORT_ARK_FE_CHR_BASE     0x40
#define PORT_ARK_FE_TAG_BASE     20
#define PORT_ARK_FE_PAD_DOOR     121   /* decoder door, UsetuparkZ.c propdef 102 */
#define PORT_ARK_FE_PAD_ALEC     124   /* ai_18 walks here, then ai_19 runs here after "Fate." */
#define PORT_ARK_FE_PAD_ALEC_HOME 131  /* where Alec is placed; he walks to pad 124 before he can see Bond */
#define PORT_ARK_FE_AI_DIALOG    0x0414 /* ai_19; merged 0x0428. ai_18 jumps here on if_guard_sees_bond */
#define PORT_ARK_FE_PAD_GALLERY  132   /* upper door, propdef 104, y 55 */
#define PORT_ARK_FE_PAD_GLASS    159   /* glass-room floor, in front of panes 311/312 */
#define PORT_ARK_FE_TAG_DOOR     38    /* ai_48 door_open(0x26); merged tag 58 */
#define PORT_ARK_FE_CHR_ALEC     0x43  /* guard propdef 382; merged 0x83 */
/* ai_41 (merged 0x1008) spawns Ourumov onto ai_23, which sets chr 0x4e and
 * jumps to ai_22. ai_22 is the hostage countdown (merged list 0x42b). The
 * six stock gallery soldiers are ai_24..ai_29 (merged 0x42d..0x432), chrs
 * 0x44..0x49. The remap is 0x401+i -> 0x415+i and chrs +0x40. */
#define PORT_ARK_FE_AI_OFS       0x14
#define PORT_ARK_FE_AI_OURU      0x0417 /* ai_22; merged 0x042b */
#define PORT_ARK_FE_AI_OURU_INIT 0x0418 /* ai_23; merged 0x042c */
#define PORT_ARK_FE_AI_SOL0      0x0419 /* ai_24; merged 0x042d */
#define PORT_ARK_FE_AI_SOL5      0x041e /* ai_29; merged 0x0432 */
#define PORT_ARK_FE_CHR_OURU     0x4e   /* merged 0x8e */
#define PORT_ARK_FE_CHR_SOL0     0x44   /* merged 0x84 */
#define PORT_ARK_FE_CHR_SOL5     0x49   /* merged 0x89 */
/* UsetuparkZ.c writes objective bits with CharArrayFrom32Rev, so the literal
 * in the setup source is the byte-reverse of the value chrSetStageFlags stores.
 * 0x02000000 in the file is runtime 0x00000002 (gdb, 8e8561b). */
#define PORT_ARK_FE_BIT(lit) ( \
    ((((u32)(lit)) & 0x000000FFu) << 24) | \
    ((((u32)(lit)) & 0x0000FF00u) << 8)  | \
    ((((u32)(lit)) & 0x00FF0000u) >> 8)  | \
    ((((u32)(lit)) >> 24) & 0x000000FFu))
#define PORT_ARK_FE_FATE_BIT      PORT_ARK_FE_BIT(0x02000000u) /* "Fate." runtime 0x00000002 */
#define PORT_ARK_FE_TALK_BIT      PORT_ARK_FE_BIT(0x00010000u) /* mid-dialog, runtime 0x00000100 */
#define PORT_ARK_FE_LEFT_ROOM_BIT PORT_ARK_FE_BIT(0x10000000u) /* ai_19 abort, runtime 0x00000010 */
#define PORT_ARK_FE_SURRENDER_BIT PORT_ARK_FE_BIT(0x20000000u) /* ai_20, runtime 0x00000020 */
#define PORT_ARK_FE_SHOT_BIT      PORT_ARK_FE_BIT(0x04000000u) /* runtime 0x00000004 */
#define PORT_ARK_FE_HOSTAGE_BIT   PORT_ARK_FE_BIT(0x08000000u) /* ai_41's later wave, runtime 0x00000008 */
#define PORT_ARK_FE_GAS_BIT       PORT_ARK_FE_BIT(0x40000000u) /* ai_42, runtime 0x00000040 */
#define PORT_ARK_FE_LOCK_BIT      0x80  /* one byte on the door, not a stage word; runtime confirmed 0x80 */
#define PORT_ARK_FE_GLASS_A      293
#define PORT_ARK_FE_GLASS_B      311
#define PORT_ARK_FE_GLASS_C      312
#define PORT_ARK_FE_N_GALLERY    2
#define PORT_ARK_FE_N_GLASS      9     /* GM-25: Ourumov behind 8 soldiers in one straight line along the glass (was 12 in two ranks) */
#define PORT_ARK_FE_LINE_IN      14.0f /* GM-25: the line stands this far inside the pane plane (auth) */
#define PORT_ARK_FE_LINE_SP      24.0f /* GM-25: even spacing along the glass (auth; 20 at the least) */
#define PORT_ARK_FE_N_TANKS      10    /* package 2: stock main tanks, not the film grid */
#define PORT_ARK_FE_GLASS_TICKS  (15 * 60)
#define PORT_ARK_FE_GLASS_SAFETY 60    /* v0.3.3: a pane no round hit by 1 s after the mark breaks anyway */

void portArkFacendReset(void);
void portArkFacendTick(s32 dt);
void portArkFacendAlarmHold(void);   /* after AI, before the alarm sound is started */
/* Opening exit for a chr: sprint, arc down, roll, stand. Positions are world
 * units. Package 3 uses it for the jump through the broken glass. The gallery
 * pair walks out of the upper door instead. Returns 0 if every slot is busy. */
s32 portArkFacendExitBegin(struct ChrRecord *chr, f32 x0, f32 y0, f32 z0, f32 x1, f32 y1, f32 z1);
s32 portArkFacendExitLanded(struct ChrRecord *chr); /* 1 once the roll has started */
s32 portArkFacendExitDone(struct ChrRecord *chr);   /* 1 once the stand has finished */
void portArkFacendExitRelease(struct ChrRecord *chr); /* package 3: free the slot (he moves again) */
/* 1 while the facend spec's invincible Bond must not hide ai_41's spawns. */
s32 portArkFacendIgnoreInvincibleSpawn(void);
/* 1 for Alec while he is walking to pad 124 and the glass squad can see Bond. */
s32 portArkFacendDriven(struct ChrRecord *chr);
/* GE_ARKCHECK camera. which 0 the gallery soldiers, 1 the squad, 2 the panes. Auth units.
 * x,feet,z is where to stand; lx,ly,lz is what to look at. */
s32 portArkFacendCam(s32 which, f32 *x, f32 *feet, f32 *z, f32 *lx, f32 *ly, f32 *lz);
s32 portArkFacendGalleryRealKills(void);
s32 portArkFacendGalleryDown(void);       /* both gallery soldiers are dead */
s32 portArkFacendGalleryKiller(s32 i);    /* 1 Alec, 2 player, 0 none recorded */
s32 portArkFacendGalleryFired(s32 i);     /* 1 once that soldier's gun has fired */
s32 portArkFacendGalleryPreempted(void); /* 1 if the player killed both before they left the door */
void portArkFacendNoteFired(struct ChrRecord *chr);
s32 portArkFacendGalleryPlayerKills(void);
void portArkFacendNoteHit(struct ChrRecord *chr, s32 byPlayer);
s32 portArkFacendWantEnglish(void);
void portArkFacendReleaseDoor(void); /* package 3: stop forcing the decoder door shut */

s32 portArkFacendPhase(void);
/* ark_finale_door (faceDoor 1) / ark_finale room 59 (faceDoor 0): objectives up to Dr. Doak, decoder drawn */
s32 portArkFacendFinaleState(const char *why);
s32 portArkFacendFinaleStateEx(const char *why, s32 faceDoor);
s32 portArkFacendStateText(char *buf, s32 cap);

/* arkcheck queries. Difficulty for those specs is 007. */
s32 portArkFacendDoorLocked(void);
s32 portArkFacendGallerySpawned(void);
s32 portArkFacendGalleryStock(void);    /* of the pair, how many are ai_41's own soldiers */
s32 portArkFacendGalleryNew(void);      /* fillers added because a stock soldier did not appear */
s32 portArkFacendGalleryAllNew(void);   /* neither was a guard already in the level */
s32 portArkFacendGalleryDeadByAlec(void);
s32 portArkFacendGlassSpawned(void);
s32 portArkFacendGlassArrived(void);    /* how many have reached their slot */
s32 portArkFacendGlassMaxArrive(void);  /* ticks from the spawn to the slowest arrival */
s32 portArkFacendGlassStuck(s32 i);     /* 1 if that slot was spawned and has not arrived */
s32 portArkFacendGlassMarchDone(void);  /* 1 once Fire is called (everyone in, or the 35 s march limit) */
s32 portArkFacendGlassFaced(void);      /* 1 once every slot has arrived and been held facing the panes */
s32 portArkFacendGlassFacing(s32 i);    /* 1 if that arrived chr is turned toward the panes */
/* 1 when the squad is nudged, two slots are under 20 auth apart, or a slot
 * stands in a prop. why always describes spacing, side, pull and rotation. */
s32 portArkFacendGlassAudit(char *why, s32 cap);
s32 portArkFacendGlassAllNew(void);     /* all 13 were spawned, none were already in the level */
s32 portArkFacendGlassBroken(void);
s32 portArkFacendOurumovAlive(void);    /* living Ourumov bodies; the event wants 1 */
s32 portArkFacendOurumovStockReady(void); /* that one is glass chr 0xC0, and stock id 0x8e / list 0x42b find him */
s32 portArkFacendStockExtras(void);     /* living stock ai_41 soldiers (merged chr 0x84..0x89) spawned after load */
s32 portArkFacendSuppressSpawn(u8 body, u16 ailistid); /* chrai.c: skip ai_41's Ourumov and six soldiers */
s32 portArkFacendFireTicks(void);    /* ticks since the squad was ordered to fire */
s32 portArkFacendBreakTicks(void);   /* fire-ticks when the glass broke, or -1 */
s32 portArkFacendTestOpenDoor(void); /* arkcheck: the decoder's door_open, so Bond can walk in */
s32 portArkFacendDoorAuth(f32 *x, f32 *y, f32 *z, f32 *lx, f32 *lz);
/* Auth spot on the corridor side of the decoder door (the side away from Alec),
 * and a yaw in radians facing the door. 0 = no floor there. */
s32 portArkFacendOutsideAuth(f32 *x, f32 *feet, f32 *z, f32 *yaw);
/* 1 when Alec is at his talk pad (124), so Bond can stand in front of him
 * without blocking the walk from pad 131. */
s32 portArkFacendAlecAtTalk(void);
/* Floor in front of pad 124's look, off his walk from pad 131. Yaw faces him. */
s32 portArkFacendInFrontOfAlec(f32 *x, f32 *feet, f32 *z, f32 *yaw);
/* One line: list id, position, nearest pad, distance to Bond, line of sight. */
s32 portArkFacendAlecWhy(char *buf, s32 cap);
/* GE_ARKCHECK and GE_ARK_FACEND only. Points Alec at ai_19. Normal play never calls it. */
s32 portArkFacendTestJumpDialog(void);
/* Floor inside the room, on the way from the decoder door toward Alec. */
s32 portArkFacendTalkSpot(f32 *x, f32 *feet, f32 *z, f32 *yaw);
s32 portArkFacendSpeechCount(void);
/* GE_ARKCHECK + GE_ARK_FACEND only: move Alec to ai_19's Fate label. */
s32 portArkFacendTestSkipToFate(void);

/* finale package 2 (port_ark_fin_p2.c) */
void portArkFacendP2Own(s32 on);
s32  portArkFacendP2KeepOpen(void);
s32  portArkFacendP2Seal(const char *why);
void portArkFacendP2Alarm(const char *why);

/* finale package 3 (port_ark_fin_p3.c) */
struct ObjectRecord;
s32  portArkFacendP3Begin(const char *why);        /* the glass squad (march, Fire, volley); package 3 owns Alec from here */
s32  portArkFacendP3Prestage(const char *why);     /* GM-18: package 2 starts the squad's march at the plug, Fire! held */
void portArkFacendP3Release(const char *why);      /* GM-18: package 3 lets Ourumov call Fire! */
s32  portArkFacendP3Prestaged(void);
s32  portArkFacendP3FireHeld(void);
void portArkFacendP3ForceBreak(const char *why);   /* What-If / safety: the panes break now (-> PORT_ARK_FE_BROKEN) */
struct ObjectRecord *portArkFacendPaneObj(s32 k);  /* 0 pane 293 (corridor window), 1 pane 311, 2 pane 312 */
s32 portArkFacendStockPadAuth(s32 stock, f32 *x, f32 *y, f32 *z);   /* GM-26: a stock Facility pad in auth */
struct ChrRecord *portArkFacendGlassChr(s32 i);    /* 0 Ourumov, 1..12 the squad */
s32  portArkFacendGlassArr(s32 i);
s32  portArkFacendFireOn(void);
s32  portArkFacendGlassLayout(f32 *px, f32 *pz, f32 *ix, f32 *iz, f32 *y, s32 *room);   /* auth; i = into the room */
s32  portArkFacendAlecVolley(s32 *shots, s32 *hits);

#endif
