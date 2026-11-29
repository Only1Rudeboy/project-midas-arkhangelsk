/* Facility Finale package 3 (FINALE_SPEC 3.1 - 3.6): the glass room 62. Driven by the phase machine
 * (port_ark_finale_sm.c, FACEND_PHASE_GLASS_VOLLEY). Runtime only; the ROM and the stock setup are untouched.
 *   start      package 2: Alec has held cover in the tank hall with the KF7 Soviet for FACEND_P3_START_DELAY
 *              (BALCONY_AMBUSH -> GLASS_VOLLEY; the ambush phase falls back to it after its timeout too)
 *   squad      Ourumov's twelve (the v0.3.3 glass squad of port_ark_facend.c) march from the lab pads to their
 *              slots in front of panes 311 / 312, Ourumov behind them; "Fire!" when they are in place
 *   volley     the squad fires at the panes from inside; Alec, kneeling in his tank-hall cover, only AIMS his KF7 at
 *              the glass (TARGET_AIM_ONLY, 0 rounds): he opens fire once the first jumper has crossed the glass;
 *              every round leaves a bullet hole that persists until the pane shatters (port_ark_fin_decals.c)
 *   break      the timed break (15 s of fire), or at once in a What-If
 *   jump       FACEND_P3_JUMPERS soldiers run to the openings and jump through onto the hall floor (sprint,
 *              arc, roll, stand; the clip hook FACEND_P3_JUMP_ANIM), then fight; Alec drops FACEND_P3_ALEC_KILLS
 *              of them with FACEND_P3_HITS counted hits each (not all of them)
 *   handoff    package 4 (the decoder-door blast) takes over; until it is built the phase holds here safely
 * What-Ifs: Bond breaks 311 / 312 first -> the break happens now, the jump goes through his openings; Bond kills
 * the squad -> no jumpers left: the break and the handoff follow at once (no soft-lock); every wait has a timeout. */
#ifndef PORT_ARK_FIN_P3_H
#define PORT_ARK_FIN_P3_H
#include <ultra64.h>
#include "port_animext.h"
struct ChrRecord;

/* The jump clip (GM-9, FINALE_SPEC 3.4): the box-authored Blender 5.3 clip (ark/anim_pipeline/finale_anims): two
 * strides to the sill, step-vault through the opening, across the catwalk, hand on the railing, over it and down to
 * the hall floor (land, roll-free absorb, stand up into the idle pose). It plays in place; port_ark_fin_clip.c stamps
 * the pelvis along its path from the lane spot. -1 = the stock sprint / roll / stand of the exit helper. */
#define FACEND_P3_JUMP_ANIM        PORT_ANIMEXT_P3_GLASS_JUMP
#define FACEND_P3_JUMP_FRAMES      120
#define FACEND_P3_JUMP_SPEED       0.5f
#define FACEND_P3_LANE_PANE        1       /* every jumper goes through pane 311 (the opening the clip was checked on) */
#define FACEND_P3_LANE_IN          24.0f   /* lane spot: this far inside the pane plane (auth; the clip origin) */
#define FACEND_P3_LANE_OFFS        { -16.0f, 16.0f, -48.0f, 48.0f, -16.0f, 16.0f, -48.0f, 48.0f }   /* sideways along the glass (auth): 4 lanes per pane (GM-25: 311, then 312) */
#define FACEND_P3_CROSS_IN         (-4.0f) /* the pelvis this far beyond the pane plane: he has crossed the glass */

#define FACEND_P3_START_DELAY      20      /* GM-18 (5.7): ticks in cover with the KF7 before package 3 (was 90) */
#define FACEND_P3_FIRE_BEAT        40      /* GM-18 (5.7): package 3 start -> Ourumov's "Fire!" (the pre-staged squad is in place) */
#define FACEND_P3_JUMPERS          8       /* GM-25 (Rudi t918u): ALL the glass-room soldiers jump through the openings (PORT_ARK_FE_N_GLASS - 1) */
#define FACEND_P3_SLOTS            32      /* GM-28 (t1016u/t1017u): the first eight + the replacements that come out of the glass room */
#define FACEND_P3_RESPAWN_MAX      24      /* replacements per run at most (any kill of a jumper - Alec's or Bond's - sends one) */
#define FACEND_P3_ALEC_KILLS       3       /* of them Alec drops (some, not all) - GM-25: the others line up below and hold */
#define FACEND_P3_HITS             3       /* GM-28 #2: counted hits per kill - 3 or 4 like Bond's (FACEND_P3_NEED) */
#define FACEND_P3_NEED(i)          (FACEND_P3_HITS + ((i) & 1))
#define FACEND_P3_BURST_TICKS      150     /* Alec's KF7 burst at the glass (kneeling) ... */
#define FACEND_P3_PAUSE_TICKS      40      /* ... and the pause between bursts (he stays down) */
#define FACEND_P3_SQUAD_TIMEOUT    (60 * 60)   /* no "Fire!" after this long: the break happens anyway */
#define FACEND_P3_FIRE_TIMEOUT     (25 * 60)   /* the volley never runs longer */
#define FACEND_P3_FIGHT_TIMEOUT    (30 * 60)   /* jump + fight: the handoff after this at the latest */

#define FACEND_LINE_P3_GLASS  "Trevelyan: Down, James - they're coming!\n"

void facend_p3_reset(void);
void facend_p3_enter(void);
void facend_p3_tick(s32 dt);
void facend_p3_stamp(void);                                    /* the jump-clip drive: portArkFacendAlarmHold, after the action tick */
void facend_p3_alec_fired(struct ChrRecord *shooter);          /* chrlvFireWeaponRelated, via portArkFacendAlecOneShot */
void facend_p3_note_hit(struct ChrRecord *c, s32 byPlayer);    /* handles_shot_actors, via portArkFacendNoteHit */
s32  facend_p3_alec_pane(struct ChrRecord *self);              /* the pane (1 / 2) Alec's round aims at, -1 none */

enum { P3S_NONE, P3S_SQUAD, P3S_VOLLEY, P3S_BROKEN, P3S_JUMP, P3S_FIGHT, P3S_HANDOFF };
typedef struct FacendP3Info {
    s32 entered, stage, stT, fireOn, broken, breakWhy;   /* breakWhy 0 none, 1 timed, 2 Bond's glass, 3 squad down, 4 timeout */
    s32 squadSpawned, squadLive, alecGun, alecBursts, alecShots, alecHits, alecRounds;
    s32 holes[3], holesCaptured, holesCapped, holesCleared, holeAge;
    s32 jumpers, jumpStarted, jumpLanded, jumpDone, jumpStuck, jumpAssist;
    s32 alecKills, alecHitN, killedByBond, handoff, handoffRefused, line;
    s32 crossed, crossJumper, crossT, alecRoundsPreCross, alecRoundsPostCross, alecAimTicks, clipJumps, clipEnded;
    s32 whatIfGlass, whatIfSquad;
    s32 lined, lineFired;   /* GM-25: jumpers lined up below / rounds fired by a lined-up jumper */
    f32 landY[FACEND_P3_JUMPERS], landX[FACEND_P3_JUMPERS], landZ[FACEND_P3_JUMPERS];
    s32 landRoom[FACEND_P3_JUMPERS];
    s32 nJ0, respawns, respawnJumped, respawnLanded, jumperDeaths, deathsAlec, deathsBond, respawnByBond, glassT, respawnOwed, respawnDropped, respawnPending;   /* GM-28 t1016u / t1017u */
} FacendP3Info;
void facend_p3_info(FacendP3Info *o);
const char *facend_p3_stage_name(s32 st);
s32  facend_p3_test_bond_breaks(s32 k);        /* What-If test: Bond's round breaks pane k (1 = 311, 2 = 312) */
s32  facend_p3_test_bond_kills_squad(void);
s32  facend_p3_test_bond_kill_jumper(void);     /* GM-28 t1017u test: Bond kills one landed jumper */    /* What-If test: Bond kills every live squad soldier */
/* package 4 */
void facend_p3_tail(s32 dt);                    /* after the handoff: a jumper still in the air lands */
struct ChrRecord *facend_p3_jumper(s32 i);      /* landed live jumper i, else NULL (i < FACEND_P3_JUMPERS) */
s32  facend_p3_is_jumper(struct ChrRecord *c);
/* GM-26: the formation posts (port_ark_fin_squad.c): lane k's window spot (upper 1) or its landing below (upper 0) */
s32 facend_p3_post(s32 k, s32 upper, f32 *x, f32 *z);
s32 facend_p3_lanes(void);
/* GM-28 (t1016u / t1017u): the glass room keeps sending men - every jumper down (Alec's kill or Bond's) gets a
 * replacement that comes into room 62 (port_ark_fin_squad.c) and jumps; open from the break to Alec's surrender */
s32 facend_p3_respawn_on(void);
s32 facend_p3_adopt(struct ChrRecord *c);       /* a replacement is at his room-62 post: he runs to a lane and jumps (1 = taken) */
s32 facend_p3_num_jumper(s32 num);             /* 1 = chrnum belongs to a jumper (first eight or a replacement) */
s32 facend_p3_glass_t(void);                    /* p4 clock (facend_p4_abs_t) at the break, -1 before */
s32 facend_p3_fight_on(struct ChrRecord *a, s32 dt);   /* GM-28 #1: 1 = Alec fights the landed jumpers still up */
s32 facend_p3_fight_on_ticks(void);
#endif
