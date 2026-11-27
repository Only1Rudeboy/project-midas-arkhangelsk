/* Facility Finale package 1 (FINALE_SPEC 1.2 - 1.5): Alec out of the room-60 floor vent, the lab scientist in
 * room 62, Alec waiting at the decoder door 61/68. Driven by the phase machine (port_ark_finale_sm.c). */
#ifndef PORT_ARK_FIN_P1_H
#define PORT_ARK_FIN_P1_H
#include <ultra64.h>
struct ChrRecord;

/* Alec's climb out of the vent: the box-authored clip (ark/anim_pipeline/src_anims/gen_alec_vent_climb.py,
 * Blender 5.3 round trip): rise in the shaft, palms on the north / south rim, push up, right knee onto the west
 * tile, left leg out, stand at the stock idle (pelvis 1083). Origin = the shaft bottom, the rim 1300 raw above. */
#define FACEND_ALEC_CLIMB_ANIM      PORT_ANIMEXT_ALEC_VENT_CLIMB
#define FACEND_ALEC_CLIMB_LIFT_RAW  1300.0f  /* the clip's rim (room-60 floor) above its origin (raw model units) */
#define FACEND_ALEC_CLIMB_START     0.60f    /* hatch slide progress at which Alec starts up (his head clears the floor ~8 ticks later, the lid is clear by then) */
#define FACEND_ALEC_HOLD_DROP       7.0f     /* auth: extra depth while he waits under the closed grate (gun muzzle below it) */
#define FACEND_ALEC_HOLD_RAMP       16       /* ticks: eased back to the clip origin at the climb start */
#define FACEND_ALEC_CLIMB_SPEED     0.5f     /* stock speed for the ext anims */

/* Alec's English lines (runtime subtitles, not a text bank) */
#define FACEND_LINE_BEAT_ME   "Trevelyan: You beat me to it, James.\n"
#define FACEND_LINE_ENGLAND_A "Trevelyan: For England, James.\n"   /* GM-21 (t903u): out of the shaft */
#define FACEND_LINE_ENGLAND_B "Bond: For England, Alec.\n"
#define FACEND_P1_ENG_GAP     110   /* ticks: Alec's line -> Bond's answer */
#define FACEND_P1_ENG_HOLD    150   /* ticks Bond's answer stays before a waiting What-If line */
#define FACEND_P1_SHOT_WAIT   48    /* ticks in the doorway before an unfired lab shot is forced (was 5 s) */
#define FACEND_P1_FIRE_SPEED  0.75f /* the standing one-handed fire clip (stock 0.5): he is quick on the trigger */
#define FACEND_P1_FIRE_LEAD   8.0f  /* clip frames before its shoot frame he comes in at (gun already up from the run) */
/* GM-25 (Rudi t914u): Alec the companion before the bottling room (like Natalya in Jungle) */
#define FACEND_BUDDY_NLINES      3
#define FACEND_LINE_BUDDY_A   "Trevelyan: Thought you cleared the area, James?\n"
#define FACEND_LINE_BUDDY_B   "Trevelyan: You missed one, James.\n"
#define FACEND_LINE_BUDDY_C   "Trevelyan: More company, James!\n"
#define FACEND_BUDDY_RANGE    500.0f  /* auth: a hostile guard this close with an open line of fire is engaged */
#define FACEND_BUDDY_DY       60.0f   /* auth: same storey */
#define FACEND_BUDDY_SCAN     10      /* ticks between two looks around */
#define FACEND_BUDDY_LINE_GAP (20 * 60) /* ticks: his line at most once in this long */
#define FACEND_BUDDY_MISS_EVERY 5     /* every 5th round flies the stock way (a near miss) */
#define FACEND_BUDDY_FORCE_T  (6 * 60)  /* ticks on one guard without a kill: the kill is forced (logged) */
#define FACEND_BUDDY_LEASH    900.0f  /* auth from the decoder door: Bond farther away -> Alec goes back to the door */
#define FACEND_BUDDY_FOLLOW_ON  220.0f  /* Bond this far from the door: Alec follows him */
#define FACEND_BUDDY_FOLLOW_OFF 150.0f  /* Bond back this close: Alec goes back to the door */
#define FACEND_BUDDY_KEEP     55.0f   /* auth: Alec keeps this far behind Bond while following */

void facend_p1_reset(void);
void facend_p1_arm(void);                 /* ark_finale (HATCH_APPROACH entered) */
void facend_p1_hatch_trigger(void);       /* Bond reached room 60 */
void facend_p1_tick_hatch(s32 dt);        /* HATCH_APPROACH */
void facend_p1_enter_lab(void);           /* ALEC_LAB_SCIENTIST */
void facend_p1_tick_lab(s32 dt);
void facend_p1_enter_wait(void);          /* WAIT_DECODER */
void facend_p1_tick_wait(s32 dt);
void facend_p1_alec_fired(struct ChrRecord *shooter);   /* chrlvFireWeaponRelated, via portArkFacendAlecOneShot */
void facend_p1_dump(void);

/* read-only state for the smoke spec / console */
typedef struct FacendP1Info {
    s32 armed, guardsCleared, alecStage, climbing, climbDone, climbTicks;
    s32 sciBound, sciDead, sciByAlec, sciByOther, beatLine, labAssist, labForced, doorOpened;
    s32 waitReached, waitTicks, handedBack, alecRoom;
    s32 kneelTicks, standShots, reactTicks, runOffTicks;   /* GM-21: the lab shot from the stand */
    s32 engN, engAt[2], beatPending, engShown[2];          /* GM-21: "For England" (global timer of each line, ticks each was on screen) */
    s32 bEngages, bKills, bForced, bLines, bRounds, bHits, bFollows, bFollowT, bState;   /* GM-25: the companion */
    f32 alecX, alecY, alecZ, waitX, waitZ, alecWaitDist;
} FacendP1Info;
void facend_p1_info(FacendP1Info *o);
s32  facend_p1_test_bond_kills_scientist(void);   /* What-If test: the scientist dies to a player-attributed shot */
s32  facend_p1_test_buddy_lure(s32 k);            /* GM-25 test: a hostile soldier comes up the corridor toward Alec (k = spot) */
struct PropRecord *facend_p1_buddy_round(struct ChrRecord *self, f32 *from, f32 *dir);
#endif
