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
 *                with a global and a per-line cooldown, only from guards near Bond.
 *
 * Batch M2 (perception, stealth & surroundings; world events in port_ark_ai_env.c):
 *   #4  a body / a comrade under fire in view: "Man down!" / "He's under fire!", nearby guards warned, cover, alarm
 *   #18 a shot camera / breaking glass nearby: heard, a guard goes to look
 *   #20 crouching / partly covered: seen much later      #25 the corner of the eye: slow, only SUSPICIOUS
 *   #21 footsteps: running is heard (behind him too), sneaking / crouching is silent
 *   #22 an impact close to him (silenced too): flinch, turn, on edge
 *   #23 room to room: an alarm sends Bond's last course to the neighbouring rooms - they cover the way in (SECURE)
 *   #26 glass / grates: seen through, never shot through (the round waits for broken glass / a free line)
 *   #27 a door Bond left open: a passing patrol looks in   #28 a heavy gun is noticed sooner than a pistol / bare hands
 *   #29 smoke: sight lost, only rough fire at the last spot  #30 fresh bullet holes / broken glass: a patrol gets wary
 *   #48 noise priority: explosion > loud shot > comrade > glass / camera > impact > door > footsteps (lure them away)
 *   #53 after a fruitless search: ALERT_COOLING (yellow in the overlay) for a while, then calm. */
#ifndef PORT_ARK_AI_TAC_H
#define PORT_ARK_AI_TAC_H
#include <ultra64.h>
struct ChrRecord;

/* M2: COOL = ALERT_COOLING (yellow): after a search / a serious stimulus the guard patrols on but stays sharp for a
 * while; SECURE = a radio warning from a neighbouring room: he moves toward the alarm and covers the way in */
enum { ARK_TAC_IDLE = 0, ARK_TAC_SUSP, ARK_TAC_SURPRISE, ARK_TAC_COMBAT, ARK_TAC_SEARCH, ARK_TAC_COOL, ARK_TAC_SECURE, ARK_TAC_STATES };
enum { ARK_TACT_NONE = 0, ARK_TACT_RELOAD, ARK_TACT_DUCK, ARK_TACT_SPREAD, ARK_TACT_SIDESTEP, ARK_TACT_LOOK,
       ARK_TACT_COVER, ARK_TACT_RETREAT, ARK_TACT_FLEE, ARK_TACT_PUSH,   /* M3: run to cover (then reload), fall back wounded, away from a grenade / mine, push up (SMG) */
       ARK_TACT_CLIMB,   /* M3 #47: up to a higher spot (route) */
       ARK_TACT_M4MOVE,  /* M4: a flank run (#2), the sprint to an alarm (#9), the way to a gun on the floor (#51) */
       ARK_TACT_N };
/* M4 roles (#6 #14) and moves */
enum { ARK_ROLE_TROOPER = 0, ARK_ROLE_ELITE, ARK_ROLE_OFFICER };
enum { ARK_M4_FLANK = 2, ARK_M4_ALARM = 9, ARK_M4_PICK = 51 };
enum { ARK_CALL_CONTACT = 0, ARK_CALL_WHAT, ARK_CALL_RELOAD, ARK_CALL_FIRE, ARK_CALL_MOVE, ARK_CALL_FLANKL, ARK_CALL_FLANKR,
       ARK_CALL_LOST, ARK_CALL_CLEAR, ARK_CALL_THERE,
       /* M2 */
       ARK_CALL_DOWN, ARK_CALL_UNDER, ARK_CALL_GLASS, ARK_CALL_CAMERA, ARK_CALL_DOOR, ARK_CALL_STEPS, ARK_CALL_IMPACT,
       ARK_CALL_TRACE, ARK_CALL_BOOM, ARK_CALL_RADIO, ARK_CALL_SECURE, ARK_CALL_SMOKE, ARK_CALL_COOL, ARK_CALL_BEHINDGLASS,
       /* M3 */
       ARK_CALL_COVERME, ARK_CALL_HIT, ARK_CALL_GRENADE, ARK_CALL_MINE, ARK_CALL_FLANKED, ARK_CALL_PUSH, ARK_CALL_FLUSH, ARK_CALL_HIGH, ARK_CALL_HAZARD, ARK_CALL_PURSUE, ARK_CALL_DOORCHK, ARK_CALL_CLIMB,
       /* M4 */
       ARK_CALL_COVERING, ARK_CALL_FLANKHIM, ARK_CALL_BACKUP, ARK_CALL_ALARM, ARK_CALL_ALARMON, ARK_CALL_OFFDOWN, ARK_CALL_COMMAND,
       ARK_CALL_RELAY, ARK_CALL_MARK, ARK_CALL_GUN, ARK_CALL_NADE, ARK_CALL_SCI, ARK_CALL_UNARMED,
       ARK_CALL_N };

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
    /* M2 */
    s32 stimKind, stimPrio, flinches, coolT, cover, secures, sightClear, fireClear, smokeT, roundsSmoke, bodies, alarms;
    f32 lastT_see;   /* T (s) of the last perception step: 0 = no sight */
    s32 periph, posture, partial;   /* the last perception step: 1 = peripheral / Bond crouching / partly covered */
    /* M3 */
    s32 inCover, retreated, pursued, gunCls, m3Moves, m3Last, doorChecks, doorCloses, highNoRoute, sentToBond, backTurned;
    /* M4 */
    s32 role, m4Moves, m4Last, flanks, cfGiven, cfT, cfRounds, idleAct, routines, chats, pickups, trackT, relayGen, marksRecv, backupRecv, armed;   /* sentToBond: stock "go to Bond" orders turned into a walk (SUSP); highNoRoute: #47 pad found, no route up; m3Last: the last M3 move (ARK_TACT_*, 133 = an evasion, 111 = a rifle back-off) */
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
    /* M2 */
    s32 stims[16], stimIgnored, flinches, bodies, comradeAlarms, radioSent, radioRecv, secures, covers, coolEnter, coolExit;
    s32 stepsHeard, stepsSilent, roundsHeldGlass, roundsSmoke, smokeLost, periphCapped, partialCover, crouchSeen, extAnims;
    s32 line3d[3];   /* the 3D sight / fire line: blocked, clear, not traceable (floor-line fallback) */
    s32 hitsBlind, senseFrames, hudCoolRows;   /* hudCoolRows: overlay rows drawn in the yellow COOLING state */
    /* M3 */
    s32 coverReloads, coverNone, retreats, evades, blindRounds, fireRests, pushes, rangeBacks, holdsHigh, reCovers, pursuits;
    s32 flees, threatsSeen, flushes, hazardSkips, hazardMoves, objCovers, doorChecks, doorCloses, climbs, climbNone;
    /* M4 */
    s32 flanks, flankNone, flankOrders, coverFires, coverFireRounds, backups, backupSent, alarmProps, alarmRuns, alarmsRaised, alarmNone;
    s32 marks, markRecv, relays, routinePauses, routineLooks, chats, chatLines, chatPairs, chatBroken, witnesses, witnessWarned, sciFlees;
    s32 pickups, pickNone, pickRuns, m4Grenades, officerDowns, promotions, chaosTicks, officers, elites, m4Moves;
} ArkTacInfo;
void arkTacInfo(ArkTacInfo *o);
const char *arkTacStateName(s32 st);
const char *arkTacCallText(s32 k);
s32  arkTacRawSee(struct ChrRecord *c);   /* the layer's own sight line (no cone / range), tests */
void arkTacTestMagLeft(struct ChrRecord *c, s32 left);   /* tests: rounds left in his magazine (a reload comes sooner) */
s32  arkTacTestKill(struct ChrRecord *c);
s32  arkTacTestBodyWhy(struct ChrRecord *c, struct ChrRecord *o, f32 *d, f32 *off, s32 *dead, s32 *already);   /* tests: 0 he would find the body, else why not (1 alive 2 found before 3 height 4 range 5 angle 6 no sight) */
s32  arkTacTestHit(struct ChrRecord *c);                 /* tests: a silenced player round in his chest (no shot noise) */                /* tests: a silenced player-attributed kill (no noise) */
f32  arkTacSeeTime(struct ChrRecord *c, s32 *periph, s32 *posture, s32 *partial);   /* tests: T (s) to confirm now, 0 = no sight */
s32  arkTacTestFireLine(struct ChrRecord *c, s32 *sight);
void arkTacTestWeapon(s32 item);
s32  arkTacTestHold(struct ChrRecord *c, f32 x, f32 z);    /* tests: stop the patrol walk, stand facing the point */
void arkTacTestQuiet(s32 on);                            /* tests: no alarm waves while one soldier's own reaction is checked */
s32  arkTacFloorSee(struct ChrRecord *c);   /* tests: the floor-tile line only (oracle) */
s32  arkTacSeeWhy(struct ChrRecord *c, f32 *offDeg, f32 *rangeAuth);   /* tests: 0 = sees, 1 invisible, 2 cone, 3 range, 4 fog, 5 line, 6 smoke */                         /* tests: the weapon Bond is seen with (-1 = the one in hand) */
s32  arkTacTestCalmAll(void);                            /* tests: every soldier of the layer back to IDLE (between checks) */   /* tests: 1 = a free line of fire (glass / grates block it) */
/* ---- M3 (combat, cover, tactics, movement; 007 only, env GE_ARK_TAC_M3=0 = M2 behaviour) ---- */
s32  arkTacM3On(void);
s32  arkTacTestForceCombat(struct ChrRecord *c);            /* tests: he has seen Bond (COMBAT, last known spot = Bond) */
void arkTacTestWound(struct ChrRecord *c, f32 frac);         /* tests: damage = frac x maxdamage */
void arkTacTestSupp(struct ChrRecord *c, f32 supp, s32 lostT);   /* tests: suppression + ticks without sight */
s32  arkTacTestThreat(f32 x, f32 y, f32 z, s32 mine);         /* tests: a live grenade (0) / a mine he can see (1) at the point, read like a scanned one */
void arkTacTestGunClass(struct ChrRecord *c, s32 cls);       /* tests: treat his gun as class cls (2 SMG, 3 rifle; 0 = his own) */
s32  arkTacTestHoldFire(struct ChrRecord *c);                /* tests: the layer's fire hold now (1 = no round) */
s32  arkTacTestSearch(struct ChrRecord *c, f32 x, f32 y, f32 z, f32 vx, f32 vz);   /* tests: search the spot, Bond last seen moving (vx, vz) auth/tick */
s32  arkTacTestHighSpot(struct ChrRecord *c);               /* tests: a higher spot he would climb to against Bond now (1 = yes) */
s32  arkTacHazardNear(f32 x, f32 z, f32 r);                   /* an explosive object (drums / gas tanks) this close */
/* ---- M4 (squad tactics, roles, alarms, routines; 007 only, env GE_ARK_TAC_M4=0 = M3 behaviour) ---- */
s32  arkTacM4On(void);
s32  portArkTacSciSkip(struct ChrRecord *c);                 /* port_ark_ai.c: 1 = a fleeing witness (#41), no ai() for now */
void arkTacTestIdle(s32 on);                                  /* tests: 0 = no routine looks / patrol pauses / chatter (sight checks need a still guard) */
s32  arkTacTestDisarm(struct ChrRecord *c);                   /* tests: he lets go of his gun (as when it is shot out of his hand) */
f32  arkTacTestAccuracy(struct ChrRecord *c);                 /* tests: the layer's aim multiplier now */
s32  arkTacTestLeader(s32 zone);                              /* tests: the officer's slot in the zone (-1 none) */
s32  arkTacTestScientist(s32 slot);                           /* tests: 1 = a scientist the layer watches (witness #41) */
s32  arkTacTestSciState(s32 slot);                            /* tests: 0 calm, 1 saw Bond / fleeing, 2 done */
#endif
