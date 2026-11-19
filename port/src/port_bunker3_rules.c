/* port_bunker3_rules.c - v27 Bunker 3 mission rules (engine-free; see the header). */
#include <math.h>
#include "port_bunker3_rules.h"
extern float fabsf(float);   /* the port's <math.h> is the minimal libultra one */
extern float ceilf(float);

/* objectives (STEALTH_BUNKER3.md "Ziele"): O1 SA+, O2 00+, O3 007, O4 all, O5 00+, O6 all,
 * O7 SA+, O8 all, O9 all -> Agent 4, Secret Agent 6, 00 Agent 8, 007 9 */
static const s8 kObjMin[B3R_NOBJ] = { 1, 2, 3, 0, 2, 0, 1, 0, 0 };
s32 b3rObjMinDiff(s32 o) { return o >= 0 && o < B3R_NOBJ ? kObjMin[o] : 99; }
s32 b3rObjCount(s32 diff) { s32 n = 0; for (s32 o = 0; o < B3R_NOBJ; o++) n += kObjMin[o] <= diff; return n; }
s32 b3rPrisonerFreeable(s32 diff) { return diff >= kObjMin[6]; }
s32 b3rInRoom(s32 room, s32 want) { return room >= 0 && room == want; }

static s32 clampDiff(s32 d) { return d < 0 ? 0 : d > 3 ? 3 : d; }
static const f32 kRescue[4] = { 2.0f, 1.5f, 1.0f, 0.7f };
f32 b3rRescueWindowSec(s32 diff) { return kRescue[clampDiff(diff)]; }
s32 b3rRescueWindowTicks(s32 diff) { return (s32)(kRescue[clampDiff(diff)] * B3R_TICKS + 0.5f); }
static const s8 kSquad[4] = { 0, 2, 3, 4 };
s32 b3rSquadSize(s32 diff) { return kSquad[clampDiff(diff)]; }
static const s8 kSquadPad[4] = { 2, 3, 1, 4 };   /* plan v3 4.4: alarm2 -> alarm3 -> alarm1 -> alarm4 */
s32 b3rSquadAlarmPad(s32 i) { return i >= 0 && i < 4 ? kSquadPad[i] : -1; }
s32 b3rSquadSpawnTick(s32 i) { return i * B3_SQUAD_SPACING_TICKS; }
void b3rSquadArm(B3Squad *q, s32 diff, s32 now) {
    q->n = b3rSquadSize(diff); q->spawned = 0; q->nextTick = now;
    for (s32 i = 0; i < 4; i++) q->tick[i] = -1;
}
s32 b3rSquadDue(const B3Squad *q, s32 now) { return q->spawned < q->n && now >= q->nextTick ? q->spawned : -1; }
void b3rSquadSpawned(B3Squad *q, s32 now) {
    if (q->spawned >= q->n) return;
    q->tick[q->spawned++] = now; q->nextTick = now + B3_SQUAD_SPACING_TICKS;
}

void b3rAlarmReset(B3AlarmLatch *a) { a->ever = 0; a->running = 0; a->until = 0; a->risingTick = -1; }
s32 b3rAlarmStep(B3AlarmLatch *a, s32 now, s32 engineActive, s32 runTicks) {
    s32 rising = 0;
    if (a->running && now >= a->until) a->running = 0;
    /* a fresh engine alarm while ours is not running (the panel switched the engine alarm off
     * and on again, or it expired): a new alarm */
    if (engineActive && !a->running) {
        a->running = 1; a->ever = 1; a->until = now + runTicks; a->risingTick = now; rising = 1;
    }
    return rising;
}

/* LD9 (plan v3 4.3): wide pads 02 03 04 07 12 13 14 24 25 26 27, ambush kneel pads 03 / 13 / 26 */
const u8 kB3RouteWide[B3_NROUTE] = { 0,1,1,1,0,0,1,0,0,0, 0,1,1,1,0,0,0,0,0,0, 0,0,0,1,1,1,1,0,0,0, 0,0,0 };
const s8 kB3RouteAmb[B3_NROUTE]  = { 0,0,1,0,0,0,0,0,0,0, 0,0,2,0,0,0,0,0,0,0, 0,0,0,0,0,3,0,0,0,0, 0,0,0 };
static f32 seg(const f32 *a, const f32 *b) {
    f32 dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}
void b3rSurroundPlan(const f32 (*pos)[3], B3Surround *out) {
    f32 cum[B3_NROUTE];
    cum[0] = 0.0f;
    for (s32 i = 1; i < B3_NROUTE; i++) cum[i] = cum[i - 1] + seg(pos[i - 1], pos[i]);
    for (s32 i = 0; i < B3_NROUTE; i++) {
        B3Surround *o = &out[i];
        o->amb = kB3RouteAmb[i]; o->front = o->back = -1; o->dist_m = 0.0f;
        if (kB3RouteWide[i]) { o->plan = B3_PLAN_RING; o->target = i; continue; }
        s32 best = -1; f32 bd = 0.0f;
        for (s32 j = 0; j < B3_NROUTE; j++) {
            if (!kB3RouteWide[j]) continue;
            f32 d = fabsf(cum[j] - cum[i]) / B3_BG_PER_M;
            if (d <= B3_GATHER_MAX_M && (best < 0 || d < bd)) { best = j; bd = d; }
        }
        if (best >= 0) { o->plan = B3_PLAN_GATHER; o->target = best; o->dist_m = bd; continue; }
        /* v28.1 (plan v7 4.3, Rudi 11.11.: gather instead of the pincer): no wide pad within 12 m (T1 stairs,
         * U6b/U5a, S1) - the 4 gather around him at his own pad, along / across the route as the floor allows */
        o->plan = B3_PLAN_GATHER; o->target = i; o->dist_m = 0.0f;
    }
}

s32 b3rMineVelocity(const f32 *from, const f32 *to, f32 rangeWorld, f32 *vel, f32 *landed) {
    f32 dx = to[0] - from[0], dz = to[2] - from[2], d = sqrtf(dx * dx + dz * dz);
    f32 tx = to[0], tz = to[2];
    if (d > rangeWorld && d > 0.0f) {   /* as close to Bond as the throw reaches */
        tx = from[0] + dx * rangeWorld / d; tz = from[2] + dz * rangeWorld / d; d = rangeWorld;
    }
    s32 n = (s32)ceilf(d / B3_MINE_HSPEED);
    if (n < B3_MINE_MIN_TICKS) n = B3_MINE_MIN_TICKS;
    if (n > B3_MINE_MAX_TICKS) n = B3_MINE_MAX_TICKS;
    vel[0] = (tx - from[0]) / n;
    vel[2] = (tz - from[2]) / n;
    vel[1] = (to[1] - from[1]) / n + 0.5f * B3_MINE_GRAVITY * n;   /* y(n) = y0 + vy n - g n^2 / 2 */
    if (landed) { landed[0] = tx; landed[1] = to[1]; landed[2] = tz; }
    return n;
}
s32 b3rMineFuseAtRelease(s32 flightTicks) { return flightTicks + B3_MINE_FUSE_TICKS; }

s32 b3rGrenadeAllowed(f32 g, f32 b) {
    return !((g >= 0.0f && g < B3_GRENADE_CIVILIAN_M) || (b >= 0.0f && b < B3_GRENADE_CIVILIAN_M));
}

void b3rPrisonerReset(B3Prisoner *p, s32 diff) {
    (void)diff;
    p->state = B3P_NONE; p->windowEnd = 0; p->windowArmed = 0; p->squadArmed = 0; p->o7failed = 0; p->why = B3_WHY_NONE;
}
static s32 fail(B3Prisoner *p, s32 st, s32 why) { p->state = st; p->o7failed = 1; p->why = why; return st; }
s32 b3rPrisonerStep(B3Prisoner *p, s32 diff, const B3PEvents *e) {
    s32 freeable = b3rPrisonerFreeable(diff);
    switch (p->state) {
    case B3P_NONE: p->state = B3P_LOCKED; /* fall through */
    case B3P_LOCKED:
        if (!freeable) return p->state;                    /* Agent: scenery, no consequences */
        if (e->dead) return fail(p, B3P_DEAD, B3_WHY_KILLED);
        if (e->alarmRising && b3rSquadSize(diff) > 0) p->squadArmed = 1;   /* before the cell opens */
        if (e->cellOpened) p->state = (e->alarmRunning || e->inSight) ? B3P_WAITING : B3P_STANDUP;
        return p->state;
    case B3P_WAITING:
        if (e->dead) return fail(p, B3P_DEAD, B3_WHY_KILLED);
        if (e->alarmRising && b3rSquadSize(diff) > 0) p->squadArmed = 1;   /* still in the cell */
        if (!e->alarmRunning && !e->inSight) p->state = B3P_STANDUP;    /* only unseen, no alarm */
        return p->state;
    case B3P_STANDUP:
    case B3P_ESCAPING:
    case B3P_SURROUND:
        if (e->dead) return fail(p, B3P_DEAD, B3_WHY_KILLED);
        if (e->alarmRising || e->alarmRunning) return fail(p, B3P_DEAD, B3_WHY_ALARM_ESCAPE);   /* Rudi */
        if (e->reachedExit && p->state != B3P_STANDUP) { p->state = B3P_SAFE; return p->state; }
        if (p->state == B3P_STANDUP) { if (e->standupDone) p->state = B3P_ESCAPING; return p->state; }
        if (p->state == B3P_ESCAPING && e->inSight) p->state = B3P_SURROUND;
        if (p->state == B3P_SURROUND) {
            if (e->ringComplete) {
                p->state = B3P_KNEEL; p->windowArmed = !e->bondAway;   /* v28: waits for Bond */
                p->windowEnd = p->windowArmed ? e->now + b3rRescueWindowTicks(diff) : 0;
            }
            else if (!e->inSight && e->guardsLeft == 0) p->state = B3P_ESCAPING;   /* nobody left to surround him */
        }
        return p->state;
    case B3P_KNEEL:
        if (e->dead) return fail(p, B3P_DEAD, B3_WHY_KILLED);
        if (e->alarmRising) return fail(p, B3P_DEAD, B3_WHY_ALARM_ESCAPE);
        if (e->guardsLeft == 0) { p->state = B3P_STANDUP; return p->state; }      /* all 4 down: anim 51, on */
        if (e->guardKilled || (!p->windowArmed && !e->bondAway)) {   /* the window per kill; v28: or Bond arrives */
            p->windowArmed = 1; p->windowEnd = e->now + b3rRescueWindowTicks(diff);
        }
        if (p->windowArmed && e->now >= p->windowEnd) return fail(p, B3P_EXECUTED, B3_WHY_EXECUTED);
        return p->state;
    default:
        return p->state;
    }
}
const char *b3rPrisonerStateName(s32 s) {
    static const char *const n[] = { "none", "locked", "waiting", "standup", "escaping", "surround", "kneel", "executed", "dead", "safe" };
    return s >= 0 && s <= B3P_SAFE ? n[s] : "?";
}

s32 b3rObjStatus(s32 o, s32 diff, const B3ObjInput *in) {
    switch (o) {
    case 0: return in->camsTotal > 0 && in->camsDestroyed >= in->camsTotal ? 1 : 0;
    case 1: return in->alarmsTotal > 0 && in->alarmsDestroyed >= in->alarmsTotal ? 1 : 0;
    case 2: return in->alarmEver ? 2 : 1;
    case 3: return in->ventOff ? 1 : 0;
    case 4: return in->photo ? 1 : 0;
    case 5: return in->data ? 1 : 0;
    case 6: return in->prisonerState == B3P_SAFE ? 1 : (in->prisonerState == B3P_EXECUTED || in->prisonerState == B3P_DEAD) ? 2 : 0;
    case 7: return in->b1Reached ? 1 : 0;
    case 8:
        if (!in->bondInS1 || !in->b1Reached) return 0;
        for (s32 k = 0; k < 8; k++)
            if (b3rObjMinDiff(k) <= diff && b3rObjStatus(k, diff, in) != 1) return 0;
        return 1;
    }
    return 0;
}
s32 b3rMissionFailed(s32 diff, const B3ObjInput *in) {
    if (in->civiliansKilled > 0) return 1;   /* civilian deaths fail the mission */
    if (b3rPrisonerFreeable(diff) && (in->prisonerState == B3P_EXECUTED || in->prisonerState == B3P_DEAD)) return 1;
    return 0;
}

/* ---- v28.5.1 intro records (see the header) */
s32 b3rIntroType(u32 w) { return (s32)(w >> 24); }
u32 b3rIntroTypeWord(s32 type) { return type == B3R_INTRO_SPAWN ? 0u : (u32)type << 24; }
/* SPAWN 3, ITEM 4, AMMO 4, SWIRL 8, ANIM 2, CUFF 2, CAMERA 10, WATCH 3, CREDITS 2 (bondtypes.h, 4-byte pointers;
 * port_bunker3_game.c asserts these against sizeof) */
static const s8 kIntroWords[B3R_INTRO_END] = { 3, 4, 4, 8, 2, 2, 10, 3, 2 };
s32 b3rIntroWords(s32 type) { return type >= 0 && type < B3R_INTRO_END ? kIntroWords[type] : 0; }
s32 b3rIntroRebuild(const u32 *src, u32 *dst, s32 cap, const u32 *extra, s32 nextra) {
    s32 o = 0, n, t;
    if (!src || !dst || nextra < 0) return -1;
    while ((t = b3rIntroType(src[o])) != B3R_INTRO_END) {
        if ((n = b3rIntroWords(t)) <= 0 || o + n + nextra + 1 > cap) return -1;
        o += n;
    }
    if (o + nextra + 1 > cap) return -1;
    for (s32 i = 0; i < o; i++) dst[i] = src[i];
    for (s32 i = 0; i < nextra; i++) dst[o + i] = extra[i];
    o += nextra;
    dst[o++] = b3rIntroTypeWord(B3R_INTRO_END);
    return o;
}

/* ---- v28.5.1 guard spawn fallback radii (see the header) */
static const f32 kSpawnRadii[B3R_SPAWN_NRADII] = { 10.0f, 5.0f, 0.0f };
f32 b3rSpawnFallbackRadius(s32 k) { return k >= 0 && k < B3R_SPAWN_NRADII ? kSpawnRadii[k] : -1.0f; }
s32 b3rSpawnFallback(s32 (*fits)(void *ctx, f32 radius), void *ctx, f32 *used) {
    for (s32 k = 0; fits && k < B3R_SPAWN_NRADII; k++) if (fits(ctx, kSpawnRadii[k])) { if (used) *used = kSpawnRadii[k]; return 1; }
    return 0;
}
