/* port_bunker3_rules: v27 Bunker 3 mission rules, engine-free (harness: port/tools/bunker3_v27).
 * Objectives O1-O9 per difficulty, alarm latch, alarm squad timing, O7 prisoner escape
 * (surround plan, rescue window, state machine), timed-mine ballistics, grenade gate.
 * Difficulty: 0 Agent, 1 Secret Agent, 2 00 Agent, 3 007. Times in ticks (1/60 s). */
#ifndef PORT_BUNKER3_RULES_H
#define PORT_BUNKER3_RULES_H
#include <ultra64.h>

#define B3R_NOBJ 9                 /* O1..O9 = index 0..8 = watch menu 0..8 */
#define B3R_TICKS 60               /* ticks per second */

/* prisoner speed factor on the playback of anim 51 and of the stock sprint after it
 * (same factor on both: no speed jump, root motion scales with it, so no foot slide).
 * Tunable. Start value = max(1.10 x Bond sprint, Trevelyan's Caverns escape) / prisoner stock
 * sprint = max(1.10 x 8.671, 8.792) / 8.471 (engine units per tick, speeds.py). */
#define B3_PRISONER_SPEED_FACTOR 1.126f

/* surround: a narrow route pad gathers at the nearest wide pad within this path distance
 * (plan v3 4.3: 12 m, tunable), else (v28.1, plan v7) gather in place at its own pad. 1 m = 53.93 BG. */
#define B3_BG_PER_M 53.93f
#define B3_GATHER_MAX_M 12.0f
#define B3_NROUTE 33
#define B3_NAMB 3

/* alarm squad: from T4_spawn, 2 s apart, order Z1_alarm2, 3, 1, 4 */
#define B3_SQUAD_SPACING_TICKS (2 * B3R_TICKS)
#define B3_ALARM_RUN_TICKS 0               /* 0 = the engine alarm length (CHROBJ_GAS_TIMER) */
#define B3_MINE_FUSE_TICKS (2 * B3R_TICKS) /* timed mine: explodes 2 s after landing */
#define B3_MINE_GRAVITY 0.27777779f        /* propobj.c PROP_PROJECTILE_GRAVITY_MODIFIER, per tick^2 */
#define B3_MINE_HSPEED 13.333333f          /* stock throw horizontal speed (DROPTYPE_THROWGRENADE) */
#define B3_MINE_MIN_TICKS 12
#define B3_MINE_MAX_TICKS 75
#define B3_MINE_RANGE_M 15.0f              /* furthest throw; beyond it the mine lands as close to Bond as reachable */
#define B3_GRENADE_CIVILIAN_M 8.0f         /* no enemy grenade with a civilian this close to the guard or to Bond */

s32 b3rObjMinDiff(s32 o);                  /* lowest difficulty an objective exists on */
s32 b3rObjCount(s32 diff);                 /* 4 / 6 / 8 / 9 */
s32 b3rInRoom(s32 room, s32 want);          /* v28.1: room match; -1 (no stan / unresolved) never matches */
s32 b3rPrisonerFreeable(s32 diff);         /* O7 from Secret Agent up; Agent: he stays locked */
f32 b3rRescueWindowSec(s32 diff);          /* 2.0 / 1.5 / 1.0 / 0.7 */
s32 b3rRescueWindowTicks(s32 diff);
s32 b3rSquadSize(s32 diff);                /* alarm before the cell opens: 0 / 2 / 3 / 4 */
s32 b3rSquadAlarmPad(s32 i);               /* i-th squad member -> Z1_alarm number 1..4 (2, 3, 1, 4) */
s32 b3rSquadSpawnTick(s32 i);              /* ticks after the alarm: 0, 120, 240, 360 */
/* squad scheduler: member k spawns 2 s after member k-1 actually spawned (a refused spawn,
 * e.g. T4_spawn on screen or blocked, retries every tick and pushes the rest back) */
typedef struct { s32 n, spawned, nextTick; s32 tick[4]; } B3Squad;
void b3rSquadArm(B3Squad *q, s32 diff, s32 now);
s32 b3rSquadDue(const B3Squad *q, s32 now);      /* member index to spawn now, -1 none */
void b3rSquadSpawned(B3Squad *q, s32 now);

/* ---- alarm latch: the panel only stops the sound. The alarm counts as running from its first
 * tick for the engine alarm length, whatever the panel does; O3 is lost for good. */
typedef struct { s32 ever; s32 running; s32 until; s32 risingTick; } B3AlarmLatch;
void b3rAlarmReset(B3AlarmLatch *a);
/* engineActive = alarmIsActive(); returns 1 on the tick the alarm (re)starts */
s32 b3rAlarmStep(B3AlarmLatch *a, s32 now, s32 engineActive, s32 runTicks);

/* ---- surround plan (plan v3 4.3/4.3a) */
enum { B3_PLAN_RING = 0, B3_PLAN_GATHER = 1, B3_PLAN_PINCER = 2 };   /* v28.1: PINCER no longer planned (gather in place) */
typedef struct { s32 plan; s32 target; s32 front; s32 back; f32 dist_m; s32 amb; } B3Surround;
extern const u8 kB3RouteWide[B3_NROUTE];   /* LD9: 4/4 ring points free */
extern const s8 kB3RouteAmb[B3_NROUTE];    /* ambush kneel pad: 0 none, 1..3 */
/* pos: 33 route pads (x, y, z, BG). out[i] for route pad i (0-based). */
void b3rSurroundPlan(const f32 (*pos)[3], B3Surround *out);

/* ---- timed mine: ballistic velocity from the release point to the target (world units,
 * per tick), the engine integrator: x += vx, y += (v + v - g) / 2, v -= g. Target first clamped
 * to the throw range along the line. Returns flight ticks. */
s32 b3rMineVelocity(const f32 *from, const f32 *to, f32 rangeWorld, f32 *vel, f32 *landed);
/* fuse at release so the mine explodes B3_MINE_FUSE_TICKS after landing */
s32 b3rMineFuseAtRelease(s32 flightTicks);

/* ---- enemy grenades only with no civilian near (dist in m, <0 = none) */
s32 b3rGrenadeAllowed(f32 nearestCivToGuard_m, f32 nearestCivToBond_m);

/* ---- O7 prisoner state machine */
enum {
    B3P_NONE = 0,      /* not spawned yet */
    B3P_LOCKED,        /* in the cell (Agent: for good) */
    B3P_WAITING,       /* cell open, waits: alarm running or a guard has him in sight */
    B3P_STANDUP,       /* anim 51 (kneel/stand -> sprint) */
    B3P_ESCAPING,      /* sprinting the route to S1 */
    B3P_SURROUND,      /* guards spotted him: moving to the ring / gather points */
    B3P_KNEEL,         /* 4 guards surround him = seen: kneels (48 -> 49), rescue window runs */
    B3P_EXECUTED,      /* window ran out: shot (anim 50) + timed mine at Bond: mission failed */
    B3P_DEAD,          /* died otherwise (alarm during the escape, Bond, explosion): mission failed */
    B3P_SAFE           /* reached S1 alive: O7 complete */
};
typedef struct {
    s32 cellOpened;    /* Bond released him this tick */
    s32 alarmRunning;  /* latch running */
    s32 alarmRising;
    s32 inSight;       /* a hostile guard sees him outside the cell */
    s32 dead;          /* the chr is dead */
    s32 ringComplete;  /* 4 guards in place */
    s32 guardsLeft;    /* live guards of the surround (4 at the start of the window) */
    s32 guardKilled;   /* one of the 4 died this tick */
    s32 standupDone;
    s32 reachedExit;
    s32 now;
    s32 bondAway;      /* v28 (NPC plan v7 4.2): Bond is NOT at the view pad and has no line of sight
                        * to the ring. 0 = present (the v27 behaviour: the window starts at once). */
} B3PEvents;
/* v28: no 20 s limit; the ring holds him kneeling and waits. The rescue window (SA 1.5 / 00 1.0 /
 * 007 0.7 s) starts only when Bond is present (!bondAway); windowArmed 0 = still waiting. Once
 * running it runs on (a kill restarts it, as before); a kill before it runs arms it (Bond shot). */
typedef struct { s32 state; s32 windowEnd; s32 squadArmed; s32 o7failed; s32 why; s32 windowArmed; } B3Prisoner;
enum { B3_WHY_NONE = 0, B3_WHY_ALARM_ESCAPE, B3_WHY_EXECUTED, B3_WHY_KILLED };
void b3rPrisonerReset(B3Prisoner *p, s32 diff);
/* returns the new state; sets p->squadArmed when the alarm squad must come (alarm before the
 * cell opens, SA+ only), p->o7failed on any failure */
s32 b3rPrisonerStep(B3Prisoner *p, s32 diff, const B3PEvents *e);
const char *b3rPrisonerStateName(s32 s);

/* ---- objective status (OBJECTIVESTATUS values: 0 incomplete, 1 complete, 2 failed) */
typedef struct {
    s32 camsTotal, camsDestroyed, alarmsTotal, alarmsDestroyed;
    s32 alarmEver, ventOff, photo, data, prisonerState, b1Reached, bondInS1, civiliansKilled;
} B3ObjInput;
s32 b3rObjStatus(s32 o, s32 diff, const B3ObjInput *in);   /* O9 completes in S1 once all others are */
s32 b3rMissionFailed(s32 diff, const B3ObjInput *in);

/* v28.5.1: setup intro records on the PC. romfile_setup.c converts the type word of SPAWN natively and keeps
 * every other type word in N64 byte order (K8), so on a little-endian host it reads type << 24 - the engine's
 * walkers use INTRO_TYPE (bondview.h: word >> 24). v28.5 compared the raw word, stopped at the first CAMERA
 * record (0x06000000 "unknown") and added no start weapons; its raw END / ITEM / AMMO words would have been
 * read as SPAWN by the walkers. */
#define B3R_INTRO_SPAWN 0
#define B3R_INTRO_ITEM 1
#define B3R_INTRO_AMMO 2
#define B3R_INTRO_CREDITS 8
#define B3R_INTRO_END 9
s32 b3rIntroType(u32 word);                /* = INTRO_TYPE: word >> 24 */
u32 b3rIntroTypeWord(s32 type);            /* the word such a record carries: 0 for SPAWN, type << 24 else */
s32 b3rIntroWords(s32 type);               /* record length in 32-bit words (32-bit build), 0 = unknown / END */
/* copy the stock records up to END, append the ready-made records of `extra` (nextra words), then END.
 * Returns the words written including END, or -1 (unknown type, or cap too small: nothing usable in dst) */
s32 b3rIntroRebuild(const u32 *src, u32 *dst, s32 cap, const u32 *extra, s32 nextra);

/* v28.5.1: guard spawn. expand_09_characters places a chr only where getposstan finds its pad circle (radius 20,
 * objects / doors / chrs / Bond) free. Bunk, seat and tight post pads failed it (v28.5: 10 Bunker 3 guards "did not
 * spawn": K1 bunks 1/3/5, M1 seats 1/3/6, M6_seat1, Z2_seat1, G2_post1, S3_smoker). Our guards retry with these radii;
 * the last one (0) is the plain pad position on its stan tile, as the stock spawn of objects (prop.c). */
#define B3R_SPAWN_NRADII 3
f32 b3rSpawnFallbackRadius(s32 k);         /* 10, 5, 0; -1 past the end */
s32 b3rSpawnFallback(s32 (*fits)(void *ctx, f32 radius), void *ctx, f32 *used);   /* 1 = fits at *used */
#endif
