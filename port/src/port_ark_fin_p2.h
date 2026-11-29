/* Facility Finale package 2 (FINALE_SPEC 2.1 - 2.7): the bottling-room seal, Alec's sprint down the green path,
 * the two room-65 guards on the south balcony. Driven by the phase machine (port_ark_finale_sm.c):
 *   WAIT_DECODER (tail)  Bond opens the decoder door 61/68: Alec walks in and waits at the top of the stairs; the
 *                        door is held open until BOTH are inside (What-If: Bond stays in room 61 -> Alec calls him,
 *                        never seals him out). Both inside -> SEAL_AND_SPRINT.
 *   SEAL_AND_SPRINT      the door closes + locks, Alec places the decoder on the inside, alarm + beat loop, Alec
 *                        sprints down the stairs (U-turn on the landing) and south through 68 -> 67 -> 66. At the
 *                        green circle (stock plan 9850 / -4150) -> BALCONY_AMBUSH.
 *   BALCONY_AMBUSH       prop 69 opens, guard 1 runs to the top of the balcony stairs, guard 2 to the railing; Alec
 *                        drops each with exactly one PP7 round (GM-18): guard 2 first, over the railing onto the
 *                        hall floor, then guard 1, down the stairs; he takes the KF7 and cover in the
 *                        rear third of the tanks facing the glass room 62 (ready for package 3). */
#ifndef PORT_ARK_FIN_P2_H
#define PORT_ARK_FIN_P2_H
#include <ultra64.h>
#include "port_animext.h"
struct ChrRecord;

/* The death clips (GM-9, FINALE_SPEC 2.6): box-authored Blender 5.3 clips (ark/anim_pipeline/finale_anims). They play
 * in place; port_ark_fin_clip.c stamps the pelvis along their path tables from these anchors (auth, the clip origin
 * the BG contact checks were run on) and headings. Another id here (a stock / older clip) falls back to the old
 * eased stamp. */
#define FACEND_R65_STAIR_FALL_ANIM  PORT_ANIMEXT_R65_STAIR_FALL     /* guard 1: recoil, heel off the top step, tumbles down the stairs */
#define FACEND_R65_RAIL_FALL_ANIM   PORT_ANIMEXT_R65_RAIL_FALL      /* guard 2: clutches the hit, over the railing, flat on the hall floor */
#define FACEND_R65_FALL_SPEED       0.5f
#define FACEND_R65_G1_ANCHOR_X      1892.0f    /* 14 auth before the top step edge (x 1904), the stair centre line */
#define FACEND_R65_G1_ANCHOR_Z      (-1253.8f)
#define FACEND_R65_G2_ANCHOR_X      1836.0f    /* 9.2 auth (0.39 m) behind the railing panel (z -1238.3) */
#define FACEND_R65_G2_ANCHOR_Z      (-1247.5f)
#define FACEND_R65_CLIP_BLEND       12.0f      /* clip frames over which his real start blends onto the anchor */
#define FACEND_R65_G2_GUN_DROP_F    60.0f      /* guard 2's KF7 is knocked loose by the landing (clip frame) */

/* GM-18 (5.6, Rudi t884u): Alec's PP7 drops each room-65 guard with exactly ONE round - one shot, one clean hit,
 * the death / fall at once, no second round. Order: the railing guard (guard 2) first, over the railing; then the
 * stairs guard (guard 1), down the stairs. The round is aimed straight at the guard (port_ark_alec.c hook), the
 * kill lands on it, the stock bullet ends on him (spark) and is spared so the dying guard is not hit twice. */
/* GM-28 #2 (Rudi t977u): Alec's rounds hurt like Bond's - a guard takes 3-4 hits, not one. He keeps firing until
 * the guard falls; the fall clip comes on the lethal hit. */
#define FACEND_R65_HITS_G1          3
#define FACEND_R65_HITS_G2          4
#define FACEND_R65_ROUND_WAIT2      200        /* GM-28: between two of his rounds at the same guard (the PP7 cycle is ~140 ticks) */
#define FACEND_R65_FIRST_GUARD      1          /* guard index Alec shoots first: guard 2, the railing fall */
#define FACEND_R65_ROUND_WAIT       120        /* no round in this long at the target: a forced (logged) kill */
/* GM-28 #16 (Rudi t1003u): Alec takes both room-65 guards on the run - he never stops below the balcony. The guards
 * leave the gallery while he is still on the stairs (early release), he runs a lane on the hall floor and fires a
 * real PP7 round every FACEND_P2_RF_GAP ticks while running; still = under FACEND_P2_RF_STILL auth per tick */
#define FACEND_P2_RF_GAP            24
#define FACEND_P2_RF_STILL          0.5f
#define FACEND_P2_RF_STILL_MAX      4          /* the test: longest run of still ticks while engaging (a run-order hand-off) */

/* The green trigger circle, stock plan coordinates (FINALE_SPEC 2.5). auth = ARK_AX + ARK_FA * (x - ARK_FSX),
 * ARK_AZ + ARK_FA * (z - ARK_FSZ) -> x 1881.1, z -865.7 (bottling floor, room 68, the main corridor). */
#define FACEND_P2_TRIG_STOCK_X      9850.0f
#define FACEND_P2_TRIG_STOCK_Z      (-4150.0f)
#define FACEND_P2_TRIG_RADIUS       30.0f

/* Alec's English lines (runtime subtitles) */
#define FACEND_LINE_GET_IN    "Trevelyan: James, get in here! I'll seal the door.\n"
#define FACEND_LINE_COME_ON   "Trevelyan: Come on, James, we don't have all day!\n"
#define FACEND_LINE_P2_QUICK  "Trevelyan: You are quick, James, respect!\n"
#define FACEND_LINE_P2_NICE   "Trevelyan: Nice shot, James.\n"

/* GM-17 (Rudi t879u / t886u / t887u): the bottling-room talk, English in-game text as Rudi gave it. Lines 1-3
 * once the door is shut and Alec stands at the right-side (room-68) plate with the decoder in his hand; line 4
 * on the very tick he plugs it in (seal + alarm + beat); 5 and 6 while he sprints off down the stairs.
 * Times in ticks (60 Hz): 1-4 from the talk start, 5-6 from the plug. */
#define FACEND_P2_TALK_N        6
#define FACEND_LINE_TOO_EASY    "Bond: It's too easy, Alec.\n"
#define FACEND_LINE_HALF_LUCK   "Trevelyan: Half of everything is luck, James.\n"
#define FACEND_LINE_OTHER_HALF  "Bond: And the other half?\n"
#define FACEND_LINE_FATE        "Trevelyan: Fate.\n"
#define FACEND_LINE_SET_TIMER   "Trevelyan: Set timer to six minutes.\n"
#define FACEND_LINE_SIX_OK      "Bond: Six minutes, okay.\n"
#define FACEND_P2_TALK_LUCK_T   165     /* 2.75 s after "too easy" */
#define FACEND_P2_TALK_HALF_T   345     /* 3.0 s for the longer line */
#define FACEND_P2_TALK_REACH_T  435     /* 1.5 s: Alec lifts the decoder to the plate */
#define FACEND_P2_TALK_FATE_T   470     /* plugged in: "Fate." + seal + alarm + beat, same tick */
#define FACEND_P2_TALK_RUN_T    24      /* from the plug: he lets go and sprints */
#define FACEND_P2_TALK_SET_T    30      /* from the plug: first strides toward the stairs */
#define FACEND_P2_TALK_SIX_T    180     /* from the plug: Bond answers 2.5 s later */
#define FACEND_P2_SPOT_TOL      0.75f   /* Alec stands this close (auth) to his spot in front of the plate */
/* GM-25 (Rudi t915u / t916u) */
#define FACEND_P2_FIRE_SPEED    0.75f   /* the standing one-handed PP7 clip at the gallery guards */
#define FACEND_P2_FIRE_LEAD     10.0f   /* clip frames before the shoot frame he comes in at */
#define FACEND_P2_TURN_STEP     0.16f   /* rad per tick: his smooth turns (~9 deg) */
#define FACEND_P2_SNAP          0.45f   /* rad in one tick: a heading snap (the watch counts them) */
#define FACEND_P2_PRETURN_T 16       /* GM-25: ticks before the run order he turns from the plate to the stairs */
#define FACEND_P2_PRETURN_STEP 0.22f /* GM-25: rad per tick of that turn (180 deg in ~14 ticks) */
#define FACEND_P2_RUN_SLIDE 1.6f     /* GM-25: auth per tick the run carries him off the plate if he runs on the spot */
#define FACEND_P2_GUN_STAND     5.0f    /* auth: his stand spot in front of the dropped KF7 (the gun at his feet) */
#define FACEND_P2_GUN_ARRIVE    1.6f    /* auth: on the spot */

void facend_p2_reset(void);
void facend_p2_arm(void);                         /* ark_finale: bind + blind the room-65 guards, take over the legacy seal */
s32  facend_p2_wait_tick(struct ChrRecord *alec, s32 dt);   /* WAIT_DECODER, from the package-1 tick: 1 = package 2 drives Alec */
void facend_p2_enter_seal(void);                  /* SEAL_AND_SPRINT */
void facend_p2_tick_seal(s32 dt);
void facend_p2_enter_ambush(void);                /* BALCONY_AMBUSH */
void facend_p2_tick_ambush(s32 dt);
void facend_p2_tick_any(s32 dt);                  /* every phase from HATCH_APPROACH on: the nearsighted guards */
void facend_p2_stamp(void);                       /* after the action tick: the two falls (position) */
void facend_p2_alec_fired(struct ChrRecord *shooter);        /* chrlvFireWeaponRelated, via portArkFacendAlecOneShot */
void facend_p2_note_hit(struct ChrRecord *c, s32 byPlayer);  /* handles_shot_actors, via portArkFacendNoteHit */
struct PropRecord;
struct PropRecord *facend_p2_alec_round(struct ChrRecord *self, f32 *from, f32 *dir);   /* GM-18: each real round (portArkAlecShot) */
s32  facend_p2_alec_spare(struct ChrRecord *self, struct ChrRecord *victim);          /* GM-18: 1 = the stock hit is skipped (killed by the round already) */

void facend_alec_engaged(void);                        /* GM-28 #1: Alec has a live target this tick */
void facend_alec_round_seen(struct ChrRecord *self);   /* GM-28 #1: a round left a gun (chraction.c, via the P4 void hook) */
void facend_alec_fire_track(s32 dt);
void facend_alec_fire_info(s32 *ticks, s32 *rounds, s32 *maxGap, s32 *maxAt);
/* read-only state for the smoke spec / console */
typedef struct FacendP2Info {
    s32 armed, doorSeen, alecIn, bondIn, calls, waitTicks, doorAssist, chrDoorBlocked;
    s32 sealed, placed, alarm, stage, sprintTicks, sprintAssist, trigger, trigForced;
    s32 g1Num, g2Num, blind[2], woke[2], out[2], arrived[2], hits[2], forced[2], killer[2], dead[2];
    s32 fall[2];               /* 0 none, 1 running, 2 landed */
    f32 fallY0[2], fallY1[2], fallX1[2], fallZ1[2]; s32 fallRoom[2];
    s32 door69, cover, coverTicks, line, ambushTicks;
    s32 pickup, pickCollected, pickGun, pickAssist, alecGun; f32 pickX, pickZ;   /* the KF7 pickup at guard 2's body */
    f32 alecX, alecY, alecZ, trigX, trigZ, coverX, coverZ, coverDist; s32 alecRoom;
    /* GM-17 */
    s32 decApplied, decAppliedT;               /* Bond applied the decoder to the door (g_GlobalTimer), seated at once */
    s32 talkN, talkAt[FACEND_P2_TALK_N];       /* talk lines shown (g_GlobalTimer of each) */
    s32 fateTick, plugTick, settle, talkWaitShut; /* "Fate." and the plug (g_GlobalTimer), settle steps, ticks waited for the door */
    f32 spotErr, faceErr;                      /* at the talk start: Alec to his plate spot (auth), heading off the plate (deg) */
    /* GM-18 */
    s32 rounds[2], alecRounds, extraRounds, strayRounds;   /* Alec's real PP7 rounds: at each guard, all in the ambush, at a dying guard, at nobody */
    s32 killOrder[2], killN, killT[2];          /* guard index of the 1st / 2nd kill, ambush tick of each guard's death */
    s32 coverT, prestaged;                      /* ambush tick Alec first reached cover; glass squad pre-staged at the plug */
    s32 kill2GT, coverGT;                       /* g_GlobalTimer of the second kill / the first cover (the P3 timing) */
    /* GM-21 (t904u): the room-65 guards fight Alec only */
    s32 aimBond[2], aimAlec[2], firedBond[2], firedAlec[2], bondHitsBlocked[2];   /* ticks aiming at Bond / Alec, rounds at each, hit rolls on Bond blocked */
    /* GM-25 (t915u / t916u): Alec's motion */
    s32 runStall, decYawSnaps, decActChg; f32 decYawMax;   /* sprint order -> off the plate (ticks), heading snaps / action changes plug -> flight 2 */
    s32 monYawSnaps, monKneel, monActChg, monRuns; f32 monYawMax;   /* the gallery fight: heading snaps, kneel ticks, action changes, runs */
    s32 gunSeen, gunRetarget; f32 gunX, gunZ, pickGunDist;   /* the dropped KF7, his feet to it at the pickup */
    s32 earlyOut, rfOn, rfEngT, rfShots, rfShotsStill, rfStill, rfStillMax, rfLoops;   /* GM-28 #16: run and gun */
} FacendP2Info;
void facend_p2_info(FacendP2Info *o);
void facend_p2_guard_fired(struct ChrRecord *c);      /* GM-21: a room-65 guard's round (chrlvFireWeaponRelated) */
s32  facend_p2_spares_bond(struct ChrRecord *shooter); /* GM-21: 1 = a room-65 guard - his hit roll on Bond never lands */
const char *facend_p2_stage_name(s32 st);
s32  facend_p2_test_bond_kills(s32 i);            /* What-If test: guard i dies to a player-attributed hit */
struct ChrRecord *facend_p2_guard(s32 i);
s32  facend_p2_guard_spot(s32 i, f32 *x, f32 *z);
#endif
