/* GM-26 (Arkhangelsk AI rebuild, phase 1): one master mode per NPC, decided in the engine's own action tick
 * (chraction.c chrlvActionTick). Runtime only; the ROM and the stock setup are untouched.
 *
 *   ARK_AI_STOCK      the stock behaviour (every level outside Arkhangelsk always, and every chr nobody claimed)
 *   ARK_AI_DIRECTOR   exclusive scene control: the stock ai() script is NOT run for the chr, so nothing decides on
 *                     its own (no kneeling, no turning away, no sidestep / roll / surrender, no door camping). The chr
 *                     only does what the director commands: hold, go to a point (route + stuck guard), face a point
 *                     or a chr, a stance (stand / kneel), aim or fire at a target. Hit reactions and death stay stock.
 *   ARK_AI_COMPANION  a friendly follower (Alec): his own script runs, plus the companion rules - keep a clean
 *                     distance from Bond, step out of doorways / narrow spots Bond needs, never run on the spot.
 *   ARK_AI_COMBAT     a fighter on a combat script (the scenes' fight lists today; the phase-2 combat AI goes here)
 *
 * Shared by every non-stock chr in Arkhangelsk (stock chrs elsewhere are never touched):
 *   - separation: chrs standing on (nearly) the same spot are pushed apart a little each tick (floor + line checked)
 *   - stuck guard: a chr told to move that makes no real progress (glass, wall, shut door) is stopped and re-routed
 *     instead of running on the spot; a director move falls back to a checked straight walk, then holds facing the goal
 *   - spawn sources: points deep in the rooms behind; a pick is never in a room Bond can see this frame
 *   - the squad: chrs on posts (a formation); a squad member who dies is replaced by a fresh soldier from the
 *     deepest unseen spawn source, who walks his route to the free post (the scene supplies routes / behaviour). */
#ifndef PORT_ARK_AI_H
#define PORT_ARK_AI_H
#include <ultra64.h>
struct ChrRecord;

typedef enum ArkAiMode { ARK_AI_STOCK = 0, ARK_AI_DIRECTOR, ARK_AI_COMPANION, ARK_AI_COMBAT, ARK_AI_MODES } ArkAiMode;
enum { ARK_DIR_IDLE = 0, ARK_DIR_MOVING, ARK_DIR_ARRIVED, ARK_DIR_BLOCKED };
enum { ARK_STANCE_ANY = 0, ARK_STANCE_STAND, ARK_STANCE_KNEEL };

/* engine hooks (chraction.c) */
s32  portArkAiSkipScript(struct ChrRecord *c);      /* 1 = do not run the stock ai() script this action tick */
void portArkAiAfterAction(struct ChrRecord *c);     /* after the action handler of an action tick */
void portArkAiFrame(void);                          /* once per frame, after all chrs ticked (chrlvAllChrTick) */
void portArkAiReset(const char *why);               /* every level load / restart (portArkRtReset) */

s32         arkAiOn(void);                          /* Arkhangelsk, single player, the module on (GE_ARK_AI != 0) */
ArkAiMode   arkAiMode(const struct ChrRecord *c);
const char *arkAiModeName(ArkAiMode m);
void        arkAiSetMode(struct ChrRecord *c, ArkAiMode m, const char *why);

/* ---- director commands (auth units). All of them put the chr into ARK_AI_DIRECTOR. ---- */
void arkAiDirHold(struct ChrRecord *c);                                  /* stop where he is (stand), hold */
s32  arkAiDirGoto(struct ChrRecord *c, f32 x, f32 z, s32 speed, f32 arriveR);   /* 1 = on his way; same goal again = no-op */
s32  arkAiDirState(const struct ChrRecord *c);                           /* ARK_DIR_* of the last move */
void arkAiDirFace(struct ChrRecord *c, f32 x, f32 z);                    /* turn to a point (now, and while holding) */
void arkAiAnchor(struct ChrRecord *c, s32 on);   /* GM-26: never shoved by the separation */
void arkAiDirStance(struct ChrRecord *c, s32 stance);                    /* ARK_STANCE_*: KNEEL kneels him, STAND keeps him up */
void arkAiDirAim(struct ChrRecord *c, s32 targetType, s32 targetId, s32 fire);   /* stock TARGET_* type; fire 0 = aim only */
s32  arkAiDirStuckEvents(const struct ChrRecord *c);                     /* stuck guard interventions on this chr */

/* ---- motion helpers shared with the scenes ---- */
s32  arkAiCanStep(struct ChrRecord *c, f32 x, f32 z);                    /* 1 = the straight line to (x, z) is open floor */
s32  arkAiPlace(struct ChrRecord *c, f32 x, f32 yAuth, f32 z);           /* set him on the floor at (x, z) (1 = done) */

/* ---- spawn sources ---- */
#define ARK_AI_MAX_SRC   12
#define ARK_AI_MAX_LEGS  14
typedef struct ArkAiSource { const char *name; f32 x, y, z; s32 nLeg; f32 leg[ARK_AI_MAX_LEGS][2]; s32 zone; } ArkAiSource;
void arkAiSourcesClear(void);
s32  arkAiSourceAdd(const ArkAiSource *s);
/* the source of zone (zone mask, bit per zone) farthest from Bond whose spot is not in a drawn room and at least
 * minDist auth from Bond; -1 = none. *seenSkips = sources skipped because Bond could see them */
s32  arkAiSourcePick(u32 zoneMask, f32 minDist, s32 *seenSkips);
const ArkAiSource *arkAiSource(s32 i);
s32  arkAiPointSeen(f32 x, f32 y, f32 z);                                /* 1 = the point is in a room drawn this frame */

/* ---- stats (tests, logs) ---- */
typedef struct ArkAiInfo {
    s32 on, director, companion, combat, scriptSkips, kneelBlocked, actBlocked;
    s32 sepPushes, sepPairsMax, stuckEvents, stuckStops, stuckReroutes, stuckGlides, stuckHolds, gotos, arrivals;
    s32 maxRunOnSpot;           /* ticks: the longest a chr told to move stood still before the guard stepped in */
    s32 companionSteps, companionDoor;
    s32 sources, picks, pickSeenSkips, pickFails;
    s32 tac;                    /* GM-27: soldiers in the tactical layer (not in combat) */
} ArkAiInfo;
void arkAiInfo(ArkAiInfo *o);
/* the closest two live chrs (auth) on one floor right now (tests: the "knot" check) */
f32  arkAiClosestPair(f32 x0, f32 z0, f32 x1, f32 z1, s32 *n);
/* ---- GM-27: the tactical combat layer's records (port_ark_ai_tac.c). An enrolled soldier is ARK_AI_COMBAT + tac; a
 * scene's arkAiSetMode takes him over (tac dropped); a release clears his record (plain stock again). ---- */
s32  arkAiSlot(const struct ChrRecord *c);
s32  arkAiIsTac(const struct ChrRecord *c);
s32  arkAiTacEnroll(struct ChrRecord *c);       /* 1 = enrolled (only a chr nobody owns) */
void arkAiTacRelease(struct ChrRecord *c, const char *why);
#endif
