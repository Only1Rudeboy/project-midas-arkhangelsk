/* GM-27 (Arkhangelsk AI rebuild, phase 2 slice M1 "KI-Vorgeschmack v1"): the tactical combat layer of ARK_AI_COMBAT.
 * Runtime only; the ROM, the stock setup and the stock ai() lists are untouched.
 *
 * Who: the ordinary armed soldiers of Arkhangelsk (Dam, Facility, Runway) that nobody else owns. They are enrolled into
 * ARK_AI_COMBAT with the "tac" flag (port_ark_ai.c). A scene's own fighters (squad / p3 / p4 / pursuers: arkAiSetMode
 * from a scene), the director and the companion are never touched; a scene that claims an enrolled chr takes him over
 * at once (the tac state is dropped). Outside Arkhangelsk nothing changes (every hook answers "stock").
 * The whole layer pauses (every enrolled chr back to plain stock) while the Facility finale runs (bottling room seal up
 * to the escape) - the Phase-1 director / companion scenes stay exactly as they are.
 *
 * Switch: midas.ini [display] ark_combat_ai=1 (default) / 0 = the original N64 AI for every chr (1:1); env
 * GE_ARK_COMBAT_AI wins; console cl_ark_combat_ai 0|1 (live, saved). Debug overlay: ark_ai_debug=0 (default) / 1, env
 * GE_ARK_AI_DEBUG, console cl_ark_ai_debug 0|1.
 *
 * The 8 building blocks (each one in port_ark_ai_tac.c):
 *   perception   IDLE -> SUSPICIOUS -> (ALERT) -> COMBAT: a meter per chr (distance, view cone, Bond crouching);
 *                a glimpse / a quiet sound -> SUSP (turns, walks over, looks round, gives up); a confirmed sight or a
 *                loud shot nearby -> ALERT / COMBAT. Silenced guns only make guards suspicious.
 *   last known   no X-ray: a fighter who loses sight keeps Bond's last seen spot, moves up to it and searches there;
 *                the stock "go to Bond" order goes to that spot, not to Bond.
 *   surprise     Bond pops up close in front of an unaware guard: a short startle (~0.3-0.5 s, the stock spotting
 *                clip) with a smooth turn instead of a one-frame snap shot; no round in that time.
 *   line of fire no round into a wall / crate / a comrade: the shot waits; blocked for a moment -> a side step.
 *   bursts       bursts of 2-3 (pistols) / 4-6 (SMG, rifles) with re-aim pauses; a magazine -> "Reloading!" + the
 *                reload clip (or a kneel), no endless fire.
 *   suppression  Bond's near misses (his rounds past a guard, impacts close by, hits) raise a value: the guard ducks
 *                (duck clip / kneel) and his aim gets worse.
 *   spread       two fighters on (nearly) one line from Bond: one moves out to the side (crossfire, no knot); the
 *                phase-1 separation keeps them apart.
 *   call-outs    short English lines ("Contact!", "What was that?", "Reloading!", "Taking fire!", "Moving up!", ...)
 *                with a global and a per-line cooldown, only from guards near Bond. */
#ifndef PORT_ARK_AI_TAC_H
#define PORT_ARK_AI_TAC_H
#include <ultra64.h>
struct ChrRecord;

enum { ARK_TAC_IDLE = 0, ARK_TAC_SUSP, ARK_TAC_SURPRISE, ARK_TAC_COMBAT, ARK_TAC_SEARCH, ARK_TAC_STATES };
enum { ARK_TACT_NONE = 0, ARK_TACT_RELOAD, ARK_TACT_DUCK, ARK_TACT_SPREAD, ARK_TACT_SIDESTEP, ARK_TACT_LOOK, ARK_TACT_N };
enum { ARK_CALL_CONTACT = 0, ARK_CALL_WHAT, ARK_CALL_RELOAD, ARK_CALL_FIRE, ARK_CALL_MOVE, ARK_CALL_FLANKL, ARK_CALL_FLANKR,
       ARK_CALL_LOST, ARK_CALL_CLEAR, ARK_CALL_THERE, ARK_CALL_N };

/* ---- switches ---- */
s32  arkTacCombatOn(void);            /* the switch (ark_combat_ai), regardless of the level */
void arkTacSetCombat(s32 on);         /* live switch (console); 0 releases every enrolled chr at once */
s32  arkTacDebugOn(void);
void arkTacSetDebug(s32 on);
s32  arkTacActive(void);              /* Arkhangelsk solo + switch on + not paused by the finale */

/* ---- engine hooks (all of them answer "stock" for any chr that is not enrolled) ---- */
s32  portArkTacSkip(struct ChrRecord *c);                    /* port_ark_ai.c portArkAiSkipScript: 1 = no ai() */
void portArkTacTick(struct ChrRecord *c);                    /* port_ark_ai.c portArkAiAfterAction (enrolled chrs) */
void portArkTacFrame(void);                                  /* port_ark_ai.c portArkAiFrame: enrolment, pause */
void portArkTacReset(void);                                  /* level load */
void portArkTacForget(s32 slot);                             /* port_ark_ai.c: a scene took the chr / record cleared */
s32  portArkTacSeeGate(struct ChrRecord *c, s32 stock);      /* chrCanSeeBond / chrCheckTargetInSight */
s32  portArkTacHeard(struct ChrRecord *c, f32 noise, f32 distW, f32 radiusW);   /* chrCheckGuardsHeardSound: 1 = handled */
s32  portArkTacHoldFire(struct ChrRecord *c, s32 hand);      /* chrlvFireWeaponRelated: 1 = no round now */
void portArkTacRound(struct ChrRecord *c, s32 hand, s32 fired);
f32  portArkTacAccuracy(struct ChrRecord *c);                /* chrlvUpdateShotbondsum multiplier (1 = stock) */
s32  portArkTacGoToBond(struct ChrRecord *c, s32 speed, s32 *ret);   /* chrGoToBond: 1 = handled (*ret = result) */
void portArkTacPlayerRound(s32 hand, s32 item);              /* chrprop.c: after each round of Bond's */
Gfx *portArkTacDebugHud(Gfx *gdl);                           /* bondview2.c HUD */

/* ---- tests / overlay ---- */
typedef struct ArkTacChrInfo {
    s32 tac, st, act, zone;
    f32 aware, supp, lkx, lky, lkz; s32 hasLk, lostT, seeNow, blockKind;
    f32 sx, sz;
    s32 burstN, burstMax, magN, magMax, pauseT;
    s32 rounds, roundsBlocked, roundsSurprise, bursts, maxBurst, reloads, ducks, spreads, sidesteps, searches, susps, confirms, surprises;
    f32 maxTurnSurprise;   /* deg per tick, the biggest turn step while startled */
    s32 surpriseTicks;     /* the last startle's length */
    f32 gx, gz; s32 goalOn;   /* where he is walking to (SUSP / SEARCH / SPREAD) */
    s32 stT;
} ArkTacChrInfo;
s32 arkTacChrInfo(const struct ChrRecord *c, ArkTacChrInfo *o);    /* 0 = not enrolled */
typedef struct ArkTacInfo {
    s32 active, enrolled, enrolledMax, enrolTotal, releases, pauses;
    s32 trans[ARK_TAC_STATES];             /* entries into each state */
    s32 calls[ARK_CALL_N], callsHeld[ARK_CALL_N], callsTotal, callMinGap;   /* ticks between two shown call-outs */
    s32 rounds, roundsHeldLine, roundsHeldBurst, roundsHeldAct, roundsHeldSurprise, roundsBlockedFired;
    s32 bursts, reloads, ducks, spreads, sidesteps, searches, lkpRedirects, nearMissRay, nearMissFlag, impactsNear, hits;
    s32 hearLoud, hearQuiet, gateSee, hudFrames, hudRows, hudRowsMax, maxBurst;
    f32 suppMax;
    s32 reloadTicksMax, duckTicksMax;   /* the longest reload / duck (ticks) */
    s32 playerRounds;                   /* Bond's rounds seen by the layer */
    s32 straightRuns;                   /* moves without a waypoint route (stock straight run) */
} ArkTacInfo;
void arkTacInfo(ArkTacInfo *o);
const char *arkTacStateName(s32 st);
const char *arkTacCallText(s32 k);
s32  arkTacRawSee(struct ChrRecord *c);   /* the layer's own sight line (no cone / range), tests */
void arkTacTestMagLeft(struct ChrRecord *c, s32 left);   /* tests: rounds left in his magazine (a reload comes sooner) */
#endif
