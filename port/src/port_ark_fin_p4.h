/* Facility Finale package 4 (FINALE_SPEC 4.1 - 4.6): the decoder-door blast, the storm, the hostage moment.
 * Runtime only; the stock setup and the ROM are untouched.
 *   4.1  exits: the runway doors 57 / 58 (full-setup propdefs 385 / 386) and (GM-23: no roller shutter over the
 *        conveyor mouth any more - Rudi t923u / t924u; the tunnel's stock Runway door is locked by
 *        port_ark_fin_esc.c) are shut and locked from the finale's start (ark_finale arms package 1) - stock door lock (keyflags 0x80, the stock
 *        "locked" message on use/B), guards cannot operate them.
 *   4.2  DOOR_BLAST_STORM: shortly after package 3's handoff the decoder door 61 / 68 blows: a stock explosion
 *        (FX, sound, damage) in its frame, the door is gone from the frame (opened for good, Bond cannot close it)
 *        and its slab flies onto the catwalk.
 *   4.3  the storm: up to FACEND_P4_STORM_N soldiers (the glass squad's survivors in room 62, topped up from the
 *        rooms behind - fast reinforcements while Bond kills them) and Ourumov (immortal until the shot) run the
 *        green path down into the tank hall and close in around Alec.
 *   4.4  HOSTAGE_FACILITY_X: Ourumov behind Alec, his gun on him; Facility X takes over from the finale beat.
 *   4.5  the stock hostage lines (LarkE: "Throw down your weapons... You are surrounded!", Alec's "Finish the job,
 *        James!", "You have ten seconds...", Nine .. Two, "One... Kill him!"), then the apparent shot on Alec.
 *        After the shot the exits are only UNLOCKED (Rudi 26.11.2026: "die oeffnen nicht von selber oder gehen auf,
 *        sondern sind einfach unlocked") - they stay shut until Bond opens them with use/B.
 *   4.6  What-Ifs: Bond's hits on Ourumov / Alec during the storm (both stay up, logged), Bond's hit on either
 *        during the countdown (the execution comes at once, like the stock list), Bond back up in room 61 (the
 *        storm engages him there, Ourumov carries on), Bond camping in room 65 (the countdown runs out). */
#ifndef PORT_ARK_FIN_P4_H
#define PORT_ARK_FIN_P4_H
#include <ultra64.h>
struct ChrRecord;
struct DoorRecord;

#define FACEND_P4_BLAST_DELAY      150        /* ticks after the handoff: the decoder door blows */
#define FACEND_P4_STORM_N          5          /* soldiers in the storm */
#define FACEND_P4_STORM_SPAWNS     10         /* spawned soldiers at most (survivors + reinforcements) */
#define FACEND_P4_REINF_GAP        75         /* ticks between two reinforcements */
#define FACEND_P4_STORM_READY      3          /* soldiers in place (with Ourumov) for the hostage moment */
#define FACEND_P4_STORM_TIMEOUT    (60 * 60)  /* fallback: the hostage moment comes anyway */
#define FACEND_P4_SHOT_TO_DONE     150        /* (legacy) after the shot: phase DONE - GM-19: the film beat below ends it */
/* GM-19 (5.8): the bomb blast, the storm on "Alec?", the post-shot beat (ticks from the execution) */
#define P4_OURU_LINE_X             1674.0f    /* GM-25: the jumpers' line centre (below panes 311/312) if none is left */
#define P4_OURU_LINE_Z             (-713.0f)
#define P4_OURU_FRONT              40.0f      /* GM-25: Ourumov this far in front of the line, toward Alec */
#define P4_KNEEL_STOCK             34.7f      /* GM-26 (t938u): Alec kneels this far in front of Ourumov - the original finale's
                                                 * pads 122 / 123 (179 stock units), measured on the runtime pads when they are there */
#define P4_SURRENDER_BEAT          40         /* GM-25: gun down, then the walk */
#define FACEND_P4_RAIL_SURRENDER   5          /* GM-28 (t997u): live men on the railing at once -> Alec gives up */
#define FACEND_P4_AMMO_OUT         (60 * 60)  /* GM-28 (t999u): 60 s after the blast Alec is out of ammo -> he gives up */
#define FACEND_P4_UNARMED_GRACE    300        /* GM-28 (t1016u): from the hostage moment Bond has 5 s to go unarmed, else Alec is shot */
#define FACEND_P4_GLASS_TO_BLAST   (20 * 60)  /* GM-28 (t1016u): the decoder door blows 20 s after the glass breaks (not the bomb) */
#define FACEND_P4_STORM_AFTER_BLAST 20        /* GM-28 (t1016u): ticks blast -> Ourumov runs down (with the storm) */
#define FACEND_P4_OURU_DOWN_WAIT   (25 * 60)  /* GM-28 (t1016u): Ourumov not down in the hall this long after the storm start: Alec gives up anyway */
#define FACEND_P4_OURU_REACH       25         /* GM-28: s - Ourumov still not at Alec: set beside him (assist) */
#define FACEND_P4_ALEC_BEAT        120        /* blast -> "Alec?" + the storm comes in */
#define FACEND_P4_SQ_ENGLAND       10         /* Alec's last line */
#define FACEND_P4_SQ_SHOT          70         /* Ourumov shoots Alec */
#define FACEND_P4_SQ_UNLOCK        90         /* exits unlocked (still shut); the brief volley at Bond */
#define FACEND_P4_SQ_HOLD          116        /* Ourumov: cease fire (the tanks) - GM-25: at once, a brief volley */
#define FACEND_P4_SQ_LAST          290        /* Ourumov: last warning - guns up (at once when the cart rolls earlier) */
/* GM-25 (Rudi t920u): the rest keyed to the cart roll (B on the cart; ticks after it starts) */
#define FACEND_P4_ROLL_WAIT        (20 * 60)  /* no roll this long after the cease fire: the beat goes on without it */
#define FACEND_P4_RL_WAIT          24         /* Ourumov: Wait! */
#define FACEND_P4_RL_NERVOUS       60         /* one soldier fires at Bond anyway (his round clips a tank) */
#define FACEND_P4_RL_TANKHIT       72
#define FACEND_P4_RL_EXECUTE       100        /* Ourumov turns and shoots him */
#define FACEND_P4_RL_EXEC_HIT      116
#define FACEND_P4_RL_CANTWIN       180
/* GM-28 #8 (Rudi t983u): Ourumov's turns are smooth - onto the nervous soldier, then slowly back onto Bond */
#define FACEND_P4_TURN_STEP        0.07f      /* rad per tick onto the man he shoots (~4 deg) */
#define FACEND_P4_TURN_BACK        0.035f     /* rad per tick back onto Bond (slow) */
#define FACEND_P4_NERV_HITS        2          /* the nervous soldier's burst: at most this many real hits on Bond */
#define FACEND_P4_RL_FIGHT         240        /* everyone fights, Ourumov mortal, phase DONE (once the cart is at the belt) */

void facend_p4_reset(void);
void facend_p4_enter_blast(void);
void facend_p4_tick_blast(s32 dt);
void facend_p4_enter_hostage(void);
void facend_p4_tick_hostage(s32 dt);
void facend_p4_enter_done(void);
void facend_p4_tick_done(s32 dt);
void facend_p4_tick_any(s32 dt);                            /* every finale tick (phase != IDLE): exits, slab, clamps */
void facend_p4_note_hit(struct ChrRecord *c, s32 byPlayer);  /* handles_shot_actors, via portArkFacendNoteHit */
s32  facend_p4_hostage_music(void);                          /* 1 from the hostage moment on: Facility X */
s32  facend_p4_owns_glass(void);                             /* 1 from the storm on: the legacy glass march / pin stand down */
/* the exit doors 57 / 58 (port_ark_rt.c): 0 = not the finale (legacy handling), 1 = handled here */
s32  facend_p4_exit_door(struct DoorRecord *d, s32 k);
s32  facend_p4_exit_mode(void);                              /* 0 legacy, 1 locked, 2 unlocked */

enum { P4S_NONE, P4S_BLAST_WAIT, P4S_STORM, P4S_HOSTAGE, P4S_SHOT, P4S_DONE };
typedef struct FacendP4Info {
    s32 entered, stage, stT, blasted, blastT, doorOpen, explosion, slab, slabLanded;
    s32 stormSurvivors, stormSpawned, stormLive, stormArrived, stormDead, reinforcements, stormAssist, stormEngaged;
    s32 ouruNum, ouruSpawned, ouruArrived, ouruInvincible, ouruHitsStorm, ouruHitsHostage, alecHitsStorm, alecHitsHostage;
    s32 hostage, hostageT, lines, lastLine, executed, execEarly, execT, alecDead, alecDeadT, music;
    s32 exitMode, exitLocked[2], exitClosed[2], exitOpenedAfter[2], exitUseLocked, unlockT;
    f32 exitOpen[2];
    s32 bondRoom61, bondRoom65, clampsBelt;
    s32 jumpersFight;
    /* GM-19 (5.8) */
    s32 tableau, tableauT, tableauOnLock;   /* GM-25: the plant view's tableau */
    s32 rollAt, rollByB, rollFallback, holdFiredAfter, holdChecks, nervRoll, execRoll;   /* GM-25: the cart-roll beat */
    s32 blastByGlass, blastGlassDt, ouruRunStartT, ouruDownT, ouruRunMax, ouruWalkTicks, unarmStartT, unarmDoneT, hostStartT, ouruMoveT, ouruExHoldT, absT; f32 ouruAvgSpeed;   /* GM-28 t1016u */
    s32 blastByBomb, blastFallback, stormOn, stormOnT, shotT, seq, seqT, nervNum, nervFired, nervHitTank, nervDead, nervShotBy, ouruTurned, volley;
    s32 gateHeld, gateSwept, gateVoided, gateOpenT, nervRounds, nervBondHits, turnMax, backDone, exDone, exVoidNum, offAim, offAimMax, offAimSamples, holdTicks, rogueNum;   /* GM-28 */
    f32 turnMaxStep;
    /* GM-28 v2 (t997u-t1000u): the railing, Alec's surrender, Bond unarmed */
    s32 nervSaw, rogueSaw;   /* GM-28 #8: the nervous soldier saw Bond when he fired (a What-If leg can have Bond out of the hall) */
    s32 sur, surWhy, surAt, surRail, railMax, railMaxPre, ouruReach, ouruReachT, hostAfterReach, splitSamples, splitBad, splitA, splitB, splitO;
    s32 unarmOn, unarmGrace, unarmTicks, armedFail, armedFailT, bondKilled, alecStormTicks, voidRunMax, voidChrs; f32 ouruReachD;
    /* GM-25 */
    s32 ouruMid, surSt, surAssist, kneelT, firstSpawnT, spawnBeforeBlast; f32 ouruX, ouruZ, kneelX, kneelZ, alecToOuru, kneelD;
} FacendP4Info;
void facend_p4_info(FacendP4Info *o);
const char *facend_p4_stage_name(s32 st);
/* tests (What-Ifs): a player hit on Ourumov / Alec (through handles_shot_actors, as Bond's round) */
s32 facend_p4_test_bond_hits(s32 who);                       /* 0 Ourumov, 1 Alec; 1 if a live chr was hit */
struct ChrRecord *facend_p4_ourumov(void);
s32 facend_p4_test_bond_kills(s32 n);                        /* What-If: Bond kills up to n live storm soldiers */
struct DoorRecord *facend_p4_exit(s32 k);
void facend_p4_exit_keep_open(s32 k);   /* GM-26: the runway pursuers hold an unlocked exit open */                    /* door 57 (k 0) / 58 (k 1) as last seen, NULL before */
s32 facend_p4_mouth_centre(f32 *x, f32 *y, f32 *z);           /* auth: the conveyor mouth centre on the hall floor side */
/* GM-20 (5.9, port_ark_fin_esc.c) */
s32 facend_p4_cart_free(void);                                 /* 1 from the cease fire after the shot on */
s32 facend_p4_distract(s32 on, f32 x, f32 z);                  /* the hall soldiers look round at (x, z) / fight again */
s32 facend_p4_firing(void);
/* GM-26: the squad (port_ark_fin_squad.c) */
s32 facend_p4_blasted(void);   /* 1 once the decoder door is blown */
s32 facend_p4_abs_t(void);   /* GM-28: the finale clock (ticks, every phase != IDLE) */
s32 facend_p4_storm_in_transit(struct ChrRecord *c);   /* GM-28 #12: a storm man still on his way */
s32 facend_p4_surrendered(void);                                /* GM-28: 1 once Alec has given up */
s32 facend_p4_route_down(f32 legs[][2], s32 max, s32 toFloor);   /* room 61 -> through the blown frame (-> the stairs down) */
s32 facend_fire_gate(void);              /* GM-28 #9: 1 = nobody may fire at Bond (seal .. the conveyor button) */
s32 facend_p4_unarmed_rule(void);       /* GM-28 (t1000u): 1 = Bond must be unarmed now (surrender .. DONE) */
s32 facend_p4_test_rogue(void);          /* GM-28 #10 test: a storm soldier fires at Bond against the gate */
s32 facend_p4_squad_behave(void);                                /* SQB_*: what the squad does now */                                    /* hall soldiers firing at Bond right now */
#endif
