/* Facility Finale package 1 (FINALE_SPEC 1.2 - 1.5): Alec out of the room-60 floor vent, the lab scientist in
 * room 62, Alec waiting at the decoder door 61/68. Driven by the phase machine (port_ark_finale_sm.c). */
#ifndef PORT_ARK_FIN_P1_H
#define PORT_ARK_FIN_P1_H
#include <ultra64.h>
struct ChrRecord;

/* Alec's climb out of the vent. The approved Blender climb replaces this one line (its id in port_animext.h). */
#define FACEND_ALEC_CLIMB_ANIM      PORT_ANIMEXT_GUARD_WATER_CLIMB_OUT
#define FACEND_ALEC_CLIMB_LIFT_RAW  850.0f   /* the clip's ledge above its origin (raw model units) */
#define FACEND_ALEC_CLIMB_SPEED     0.5f     /* stock speed for the ext anims */

/* Alec's English lines (runtime subtitles, not a text bank) */
#define FACEND_LINE_BEAT_ME   "Trevelyan: You beat me to it, James.\n"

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
    f32 alecX, alecY, alecZ, waitX, waitZ, alecWaitDist;
} FacendP1Info;
void facend_p1_info(FacendP1Info *o);
s32  facend_p1_test_bond_kills_scientist(void);   /* What-If test: the scientist dies to a player-attributed shot */
#endif
