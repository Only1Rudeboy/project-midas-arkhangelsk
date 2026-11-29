/* GM-26: the Arkhangelsk NPC mode layer - see port_ark_ai.h. Runtime only; the ROM and the stock setup are untouched.
 * Coordinates are auth units (world / get_room_data_float2()). Per-chr state lives in a side table indexed by the
 * chr's slot in g_ChrSlots (ChrRecord's layout must not grow); a reused slot (other chrnum) starts clean. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern char *getenv(const char *);
extern float atan2f(float, float);
extern float sqrtf(float);
extern float fabsf(float);
extern float sinf(float);
extern float cosf(float);
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "game/chr.h"
#include "game/chraction.h"
#include "game/player.h"
#include "game/stan.h"
#include "game/bg.h"
#include "port_ark_ai.h"
#include "port_ark_ai_tac.h"

extern f32 get_room_data_float2(void);
extern s32 g_GlobalTimer;
extern s32 g_ClockTimer;
extern ChrRecord *g_ChrSlots;
extern s32 g_NumChrSlots;
extern s32 portArkLive(void);
extern s32 getPlayerCount(void);
extern void chrDetectRooms(ChrRecord *self);
extern void setsubroty(Model *model, f32 angle);
extern void setsuboffset(Model *model, coord3d *offset);
extern s32 plot_course_for_actor(ChrRecord *self, coord3d *arg1, StandTile *stan, SPEED speed);
extern void chrStopFiring(ChrRecord *self);
extern void chrSetMoving(ChrRecord *chr, s32 moving);

#define AI "ark: ai"
#define AI_SLOTS 512
#define SEP_DIST      17.0f    /* auth: two chrs closer than this (centre to centre) on one floor get pushed apart */
#define SEP_STEP      0.55f    /* auth per tick at most */
#define STUCK_TICKS   40       /* a chr told to move that gains < STUCK_GAIN over this long is stuck */
#define STUCK_GAIN    1.2f
#define REPLOT_GAP    24       /* ticks between two re-plots of one director move */

typedef struct {
    s16 num; u8 used, mode, tac;   /* GM-27: tac = an ordinary soldier enrolled into the tactical combat layer */
    /* director */
    u8 dir, stance, glide, faceOn, anchor; s32 speed, dirT, replotT, tries, stuckN; f32 gx, gz, arriveR, fx, fz, best;
    s32 aimType, aimId, aimFire, aimOn;
    /* stuck guard (all modes) */
    f32 lx, lz; s32 still, stillMax, stuckLog;
    /* companion */
    s32 compT;
} ArkAiChr;

static struct {
    s32 on;            /* -1 unknown */
    ArkAiChr c[AI_SLOTS];
    ArkAiSource src[ARK_AI_MAX_SRC]; s32 nSrc;
    ArkAiInfo st;
    s32 lastFrameT, frameN;
} A = { .on = -1 };

static f32 sc(void) { f32 s = get_room_data_float2(); return s > 0.0001f ? s : 1.0f; }
static s32 slotOf(const ChrRecord *c)
{
    u32 d;
    if (!c || !g_ChrSlots || g_NumChrSlots <= 0) return -1;
    d = (u32)((const u8 *)c - (const u8 *)g_ChrSlots);
    if (d % sizeof(ChrRecord)) return -1;
    d /= sizeof(ChrRecord);
    return (d < (u32)g_NumChrSlots && d < AI_SLOTS) ? (s32)d : -1;
}
static ArkAiChr *rec(const ChrRecord *c, s32 make)
{
    s32 i = slotOf(c);
    ArkAiChr *r;
    if (i < 0) return NULL;
    r = &A.c[i];
    if (r->used && r->num != c->chrnum) { memset(r, 0, sizeof *r); }   /* the slot holds someone else now */
    if (!r->used) { if (!make) return NULL; memset(r, 0, sizeof *r); r->used = 1; r->num = c->chrnum; r->best = 1e30f; }
    return r;
}
static s32 dying(const ChrRecord *c)
{
    return !c || !c->model || !c->prop || chrIsDead((ChrRecord *)c) || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD ||
           c->actiontype == ACT_PREARGH || (c->hidden & CHRHIDDEN_REMOVE);
}
static void authOf(const ChrRecord *c, f32 *x, f32 *y, f32 *z) { f32 s = sc(); *x = c->prop->pos.x / s; *y = c->prop->pos.y / s; *z = c->prop->pos.z / s; }
static s32 moving(const ChrRecord *c) { return c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS || c->actiontype == ACT_PATROL || c->actiontype == ACT_ATTACKWALK; }
static s32 reacting(const ChrRecord *c) { return c->actiontype == ACT_ARGH || c->actiontype == ACT_PREARGH || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD || c->actiontype == ACT_ANIM; }

s32 arkAiOn(void)
{
    if (A.on < 0) { const char *e = getenv("GE_ARK_AI"); A.on = !(e && e[0] == '0'); }
    return A.on && portArkLive() && getPlayerCount() == 1;
}
const char *arkAiModeName(ArkAiMode m)
{
    static const char *const k[] = { "stock", "director", "companion", "combat" };
    return (m >= 0 && m < ARK_AI_MODES) ? k[m] : "?";
}
ArkAiMode arkAiMode(const ChrRecord *c)
{
    ArkAiChr *r;
    if (!arkAiOn() || !(r = rec(c, 0))) return ARK_AI_STOCK;
    return (ArkAiMode)r->mode;
}
void arkAiSetMode(ChrRecord *c, ArkAiMode m, const char *why)
{
    ArkAiChr *r;
    if (!arkAiOn() || !c || m < 0 || m >= ARK_AI_MODES || !(r = rec(c, 1))) return;
    if (r->tac) {   /* GM-27: a scene claims an enrolled soldier - the scene owns him from now on */
        r->tac = 0;
        portArkTacForget(slotOf(c));
        printf(AI ": chr 0x%x leaves the tactical layer (%s)\n", (u32)(u16)c->chrnum, why ? why : "");
    }
    if (r->mode == (u8)m) return;
    if (m != ARK_AI_DIRECTOR) { r->dir = ARK_DIR_IDLE; r->aimOn = 0; r->faceOn = 0; r->stance = ARK_STANCE_ANY; r->glide = 0; }
    printf(AI ": chr 0x%x %s -> %s (%s)\n", (u32)(u16)c->chrnum, arkAiModeName((ArkAiMode)r->mode), arkAiModeName(m), why ? why : "");
    r->mode = (u8)m;
    r->still = 0;
}

/* ------------------------------------------------------------------ motion helpers */
static StandTile *tileAt(f32 x, f32 yAuth, f32 z, f32 *fyWorld)
{
    coord3d q; f32 s = sc(), y = 0; StandTile *t;
    q.x = x * s; q.y = (yAuth + 40.0f) * s; q.z = z * s;
    t = stanFindTileBelowPos(&q, NULL, &y);
    if (fyWorld) *fyWorld = y;
    return t;
}
s32 arkAiCanStep(ChrRecord *c, f32 x, f32 z)
{
    StandTile *st; f32 w = 0, h = 0, lo = 0, s = sc(), fy = 0, ax, ay, az; s32 ok;
    if (!c || !c->prop || !c->prop->stan) return 0;
    authOf(c, &ax, &ay, &az);
    if (!tileAt(x, ay - 22.0f + 8.0f, z, &fy) || fabsf(fy / s - (ay - 22.0f)) > 9.0f) return 0;   /* floor there, about our height */
    st = c->prop->stan;
    chrGetChrWidthHeight(c->prop, &w, &h, &lo);
    chrSetMoving(c, 0);
    stanResetHits();
    ok = stanTestLineUnobstructed(&st, c->prop->pos.x, c->prop->pos.z, x * s, z * s, CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER | CDTYPE_PLAYERS, h, lo, 0.0f, 1.0f) != 0;
    chrSetMoving(c, 1);
    return ok;
}
s32 arkAiPlace(ChrRecord *c, f32 x, f32 yAuth, f32 z)
{
    f32 fy = 0, s = sc(); StandTile *t;
    if (!c || !c->prop) return 0;
    if (!(t = tileAt(x, yAuth, z, &fy))) return 0;
    c->prop->pos.x = x * s; c->prop->pos.y = fy + 22.0f * s; c->prop->pos.z = z * s;
    c->prop->stan = t;
    c->ground = fy;
    chrDetectRooms(c);
    if (c->model) setsuboffset(c->model, &c->prop->pos);
    return 1;
}
static void faceTo(ChrRecord *c, f32 x, f32 z)
{
    f32 ax, ay, az;
    if (!c || !c->model || !c->prop) return;
    authOf(c, &ax, &ay, &az);
    if ((x - ax) * (x - ax) + (z - az) * (z - az) > 1e-4f) setsubroty(c->model, atan2f(x - ax, z - az));
}
static void stand(ChrRecord *c)
{
    if (!c || !c->model) return;
    chrStopFiring(c);
    if (c->actiontype != ACT_STAND) chrlvMergeKneelToStand(c, 12.0f);
}
static s32 plotTo(ChrRecord *c, f32 x, f32 z, s32 speed)
{
    f32 fy = 0, ax, ay, az; coord3d to; StandTile *t;
    authOf(c, &ax, &ay, &az);
    t = tileAt(x, ay, z, &fy);
    if (!t) t = tileAt(x, ay + 40.0f, z, &fy);
    if (!t) return 0;
    to.x = x * sc(); to.y = fy; to.z = z * sc();
    return plot_course_for_actor(c, &to, t, (SPEED)speed);
}

/* ------------------------------------------------------------------ director commands */
static ArkAiChr *dirRec(ChrRecord *c)
{
    ArkAiChr *r;
    if (!arkAiOn() || !c || dying(c) || !(r = rec(c, 1))) return NULL;
    if (r->mode != ARK_AI_DIRECTOR) arkAiSetMode(c, ARK_AI_DIRECTOR, "director command");
    return r;
}
void arkAiDirHold(ChrRecord *c)
{
    ArkAiChr *r = dirRec(c);
    if (!r) return;
    r->dir = ARK_DIR_IDLE; r->glide = 0; r->aimOn = 0;
    if (moving(c) || c->actiontype == ACT_ATTACK) stand(c);
}
s32 arkAiDirGoto(ChrRecord *c, f32 x, f32 z, s32 speed, f32 arriveR)
{
    ArkAiChr *r = dirRec(c);
    s32 ok;
    if (!r) return 0;
    if (arriveR < 2.0f) arriveR = 2.0f;
    if ((r->dir == ARK_DIR_MOVING || r->dir == ARK_DIR_BLOCKED) && fabsf(r->gx - x) < 0.5f && fabsf(r->gz - z) < 0.5f) {
        r->speed = speed; r->arriveR = arriveR;
        return r->dir == ARK_DIR_MOVING;   /* the same goal: keep going (the tick re-plots when needed) */
    }
    r->gx = x; r->gz = z; r->speed = speed; r->arriveR = arriveR;
    r->dir = ARK_DIR_MOVING; r->dirT = 0; r->replotT = 0; r->tries = 0; r->stuckN = 0; r->glide = 0; r->best = 1e30f; r->aimOn = 0; r->still = 0;
    if (c->actiontype == ACT_KNEEL) chrlvMergeKneelToStand(c, 8.0f);
    ok = plotTo(c, x, z, speed);
    if (!ok) { r->glide = 1; A.st.stuckGlides++; }
    A.st.gotos++;
    return 1;
}
s32 arkAiDirState(const ChrRecord *c) { ArkAiChr *r = rec(c, 0); return r ? r->dir : ARK_DIR_IDLE; }
s32 arkAiDirStuckEvents(const ChrRecord *c) { ArkAiChr *r = rec(c, 0); return r ? r->stuckN : 0; }
void arkAiDirFace(ChrRecord *c, f32 x, f32 z)
{
    ArkAiChr *r = dirRec(c);
    if (!r) return;
    r->fx = x; r->fz = z; r->faceOn = 1;
    if (r->dir != ARK_DIR_MOVING && c->actiontype == ACT_STAND) faceTo(c, x, z);
}
/* GM-26: an anchored chr (the hostage, Ourumov over him) is never shoved by the separation - the others step round */
void arkAiAnchor(ChrRecord *c, s32 on)
{
    ArkAiChr *r = rec(c, on);
    if (r) r->anchor = on ? 1 : 0;
}
void arkAiDirStance(ChrRecord *c, s32 stance)
{
    ArkAiChr *r = dirRec(c);
    if (!r) return;
    r->stance = (u8)stance;
    if (stance == ARK_STANCE_KNEEL && c->actiontype == ACT_STAND) check_if_able_to_then_kneel(c);
    if (stance == ARK_STANCE_STAND && c->actiontype == ACT_KNEEL) chrlvMergeKneelToStand(c, 10.0f);
}
void arkAiDirAim(ChrRecord *c, s32 targetType, s32 targetId, s32 fire)
{
    ArkAiChr *r = dirRec(c);
    if (!r) return;
    r->aimType = targetType; r->aimId = targetId; r->aimFire = fire; r->aimOn = 1;
    if (r->dir == ARK_DIR_MOVING) return;   /* aims once he is there */
    /* GM-28 #5: a new target re-aims too - an aim-only attack on Alec (dead after the shot) used to stay on him when
     * the scene asked for Bond, so the soldiers looked away at the body during Ourumov's last warning */
    if (c->actiontype != ACT_ATTACK || (!fire) != !!(c->act_attack.attacktype & TARGET_AIM_ONLY)
        || ((targetType & TARGET_BOND) && !(c->act_attack.attacktype & TARGET_BOND))
        || ((targetType & TARGET_CHR) && (!(c->act_attack.attacktype & TARGET_CHR) || (s32)(u16)c->act_attack.entityid != (s32)(u16)targetId))) {
        chrStopFiring(c);
        actor_aim_at_actor(c, targetType | (fire ? 0 : TARGET_AIM_ONLY), targetId);
    }
}

/* ------------------------------------------------------------------ engine hooks */
s32 portArkAiSkipScript(ChrRecord *c)
{
    ArkAiChr *r;
    if (arkAiOn() && portArkTacSciSkip(c)) return 1;   /* GM-27 M4 #41: a scientist running from Bond */
    if (!arkAiOn() || !(r = rec(c, 0))) return 0;
    if (r->tac) return portArkTacSkip(c);   /* GM-27: suspicious / startled / searching / a combat action */
    if (r->mode != ARK_AI_DIRECTOR) return 0;
    if (dying(c)) return 0;   /* death / removal stays stock */
    A.st.scriptSkips++;
    return 1;
}
/* a director move: arrival, re-plot, the stuck ladder (re-plot -> checked straight walk -> hold facing the goal) */
static void dirMove(ChrRecord *c, ArkAiChr *r, s32 dt)
{
    f32 ax, ay, az, dx, dz, d;
    authOf(c, &ax, &ay, &az);
    dx = r->gx - ax; dz = r->gz - az; d = sqrtf(dx * dx + dz * dz);
    r->dirT += dt;
    if (d <= r->arriveR) {
        r->dir = ARK_DIR_ARRIVED; r->glide = 0; A.st.arrivals++;
        if (moving(c)) stand(c);
        if (r->faceOn) faceTo(c, r->fx, r->fz);
        if (r->aimOn) { r->aimOn = 0; arkAiDirAim(c, r->aimType, r->aimId, r->aimFire); }
        return;
    }
    if (reacting(c)) return;   /* a hit reaction: the move goes on after it */
    if (d < r->best - STUCK_GAIN) { r->best = d; r->still = 0; } else r->still += dt;
    if (r->glide) {
        f32 step = (r->speed == SPEED_SPRINT ? 2.3f : r->speed == SPEED_RUN ? 1.8f : 0.9f) * dt, k = step < d ? step / d : 1.0f;
        f32 nx = ax + dx * k, nz = az + dz * k;
        if (arkAiCanStep(c, nx, nz)) {
            faceTo(c, r->gx, r->gz);
            arkAiPlace(c, nx, ay - 22.0f, nz);
            if (!moving(c)) plotTo(c, r->gx, r->gz, r->speed);   /* the walk animation */
            r->still = 0;
            return;
        }
        /* blocked straight on: a detour to one side, else hold facing the goal - never run on the spot */
        {
            f32 px = -dz / d, pz = dx / d; s32 sgn;
            for (sgn = -1; sgn <= 1; sgn += 2) {
                f32 tx = ax + (dx / d) * step * 0.5f + px * sgn * step, tz = az + (dz / d) * step * 0.5f + pz * sgn * step;
                if (arkAiCanStep(c, tx, tz)) { faceTo(c, tx, tz); arkAiPlace(c, tx, ay - 22.0f, tz); return; }
            }
        }
        if (r->still > STUCK_TICKS) {
            r->dir = ARK_DIR_BLOCKED; r->glide = 0; A.st.stuckHolds++;
            stand(c); faceTo(c, r->gx, r->gz);
            printf(AI ": chr 0x%x: no way to %.1f %.1f (%.1f off) - holds facing it (no running on the spot)\n", (u32)(u16)c->chrnum, r->gx, r->gz, d);
        }
        return;
    }
    r->replotT += dt;
    if (!moving(c) && r->replotT >= REPLOT_GAP) {   /* the stock walk ended short of the goal */
        r->replotT = 0;
        if (!plotTo(c, r->gx, r->gz, r->speed)) { r->glide = 1; A.st.stuckGlides++; }
        return;
    }
    if (r->still > STUCK_TICKS) {
        if (r->still > r->stillMax) r->stillMax = r->still;
        r->stuckN++; A.st.stuckEvents++;
        if (r->still > A.st.maxRunOnSpot) A.st.maxRunOnSpot = r->still;
        r->still = 0; r->best = d;
        if (r->stuckN == 1) {
            A.st.stuckReroutes++;
            stand(c);
            printf(AI ": chr 0x%x stuck on his way to %.1f %.1f (%.1f off, act %d) - stop + new route\n", (u32)(u16)c->chrnum, r->gx, r->gz, d, c->actiontype);
            if (!plotTo(c, r->gx, r->gz, r->speed)) r->glide = 1;
        } else {
            A.st.stuckGlides++;
            stand(c);
            r->glide = 1;
            printf(AI ": chr 0x%x stuck again (%.1f off) - a checked straight walk\n", (u32)(u16)c->chrnum, d);
        }
    }
}
/* the rules every director chr keeps while he is not moving */
static void dirKeep(ChrRecord *c, ArkAiChr *r)
{
    switch (c->actiontype) {
    case ACT_SIDESTEP: case ACT_JUMPOUT: case ACT_ATTACKROLL: case ACT_SURPRISED: case ACT_STARTALARM: case ACT_THROWGRENADE: case ACT_SURRENDER: case ACT_ATTACKWALK:
        A.st.actBlocked++;
        stand(c);
        if (r->dir == ARK_DIR_MOVING) plotTo(c, r->gx, r->gz, r->speed);
        return;
    default: break;
    }
    if (r->dir == ARK_DIR_MOVING) return;
    if (c->actiontype == ACT_KNEEL && r->stance != ARK_STANCE_KNEEL) { A.st.kneelBlocked++; chrlvMergeKneelToStand(c, 10.0f); return; }
    if (r->stance == ARK_STANCE_KNEEL && c->actiontype == ACT_STAND) { check_if_able_to_then_kneel(c); return; }
    if (c->actiontype == ACT_STAND) {
        if (r->aimOn) { actor_aim_at_actor(c, r->aimType | (r->aimFire ? 0 : TARGET_AIM_ONLY), r->aimId); return; }
        if (r->faceOn) faceTo(c, r->fx, r->fz);
    }
}
/* the companion: keep out of Bond's way (he walks into me -> I step aside), out of doorways while Bond is near */
static void companionTick(ChrRecord *c, ArkAiChr *r, s32 dt)
{
    f32 s = sc(), ax, ay, az, bx, bz, dx, dz, d;
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop || moving(c) || reacting(c)) return;
    authOf(c, &ax, &ay, &az);
    bx = g_CurrentPlayer->prop->pos.x / s; bz = g_CurrentPlayer->prop->pos.z / s;
    dx = ax - bx; dz = az - bz; d = sqrtf(dx * dx + dz * dz);
    if (fabsf(g_CurrentPlayer->prop->pos.y / s - ay) > 40.0f) return;
    r->compT += dt;
    if (d < 14.0f && d > 0.01f) {   /* Bond is on me: one step aside (away from him, to his side) */
        f32 k = (14.5f - d) < 1.4f * dt ? (14.5f - d) : 1.4f * dt, nx = ax + dx / d * k, nz = az + dz / d * k;
        if (arkAiCanStep(c, nx, nz)) { arkAiPlace(c, nx, ay - 22.0f, nz); A.st.companionSteps++; }
    }
}
/* the stuck guard for chrs moving on their own script (combat / companion in Arkhangelsk) */
static void ownStuck(ChrRecord *c, ArkAiChr *r, s32 dt)
{
    f32 ax, ay, az, m;
    authOf(c, &ax, &ay, &az);
    m = sqrtf((ax - r->lx) * (ax - r->lx) + (az - r->lz) * (az - r->lz));
    if (!moving(c) || reacting(c)) { r->still = 0; r->lx = ax; r->lz = az; return; }
    if (m >= STUCK_GAIN) { r->still = 0; r->lx = ax; r->lz = az; return; }
    r->still += dt;
    if (r->still > STUCK_TICKS + 20) {
        if (r->still > A.st.maxRunOnSpot) A.st.maxRunOnSpot = r->still;
        A.st.stuckEvents++; A.st.stuckStops++;
        if (r->stuckLog++ < 3) printf(AI ": chr 0x%x (%s) ran on the spot %d ticks (act %d) - stopped, the script picks anew\n", (u32)(u16)c->chrnum, arkAiModeName((ArkAiMode)r->mode), r->still, c->actiontype);
        r->still = 0; r->lx = ax; r->lz = az;
        stand(c);
    }
}
void portArkAiAfterAction(ChrRecord *c)
{
    ArkAiChr *r;
    s32 dt = g_ClockTimer > 0 ? g_ClockTimer : 1;
    if (!arkAiOn() || !(r = rec(c, 0)) || dying(c)) return;
    switch (r->mode) {
    case ARK_AI_DIRECTOR:
        if (r->dir == ARK_DIR_MOVING) dirMove(c, r, dt);
        else ownStuck(c, r, dt);   /* a scene's own move order (plot / clip): no running on the spot either */
        dirKeep(c, r);
        break;
    case ARK_AI_COMPANION:
        companionTick(c, r, dt);
        ownStuck(c, r, dt);
        break;
    case ARK_AI_COMBAT:
        if (r->tac) { portArkTacTick(c); break; }   /* GM-27: the tactical layer leaves stock patrols / moves alone (no stuck stops) */
        ownStuck(c, r, dt);
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------ separation (once per frame) */
static s32 sepCandidate(const ChrRecord *c)
{
    if (dying(c) || !c->prop->stan) return 0;
    if (c->actiontype == ACT_ANIM || c->actiontype == ACT_ARGH) return 0;   /* clips / hit reactions keep their pelvis */
    return 1;
}
static s32 pushable(const ChrRecord *c, const ArkAiChr *r)
{
    if (!r) return 0;   /* stock chrs are never moved */
    if (r->mode == ARK_AI_DIRECTOR && r->dir == ARK_DIR_MOVING && !r->glide) return 0;   /* on his route: the walk sorts it out */
    if (r->anchor || (r->mode == ARK_AI_DIRECTOR && r->stance == ARK_STANCE_KNEEL)) return 0;   /* a kneeling hostage keeps his spot (others step round him) */
    return c->actiontype == ACT_STAND || c->actiontype == ACT_ATTACK || c->actiontype == ACT_KNEEL || c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS;
}
static void separation(s32 dt)
{
    s32 i, j, pairs = 0;
    f32 s = sc();
    if (!g_ChrSlots) return;
    for (i = 0; i < g_NumChrSlots && i < AI_SLOTS; i++) {
        ChrRecord *a = &g_ChrSlots[i];
        ArkAiChr *ra;
        if (!sepCandidate(a)) continue;
        ra = A.c[i].used && A.c[i].num == a->chrnum ? &A.c[i] : NULL;
        for (j = i + 1; j < g_NumChrSlots && j < AI_SLOTS; j++) {
            ChrRecord *b = &g_ChrSlots[j];
            ArkAiChr *rb;
            f32 dx, dz, dy, d, push;
            s32 pa, pb;
            if (!sepCandidate(b)) continue;
            dy = (a->prop->pos.y - b->prop->pos.y) / s;
            if (fabsf(dy) > 20.0f) continue;
            dx = (a->prop->pos.x - b->prop->pos.x) / s; dz = (a->prop->pos.z - b->prop->pos.z) / s;
            d = sqrtf(dx * dx + dz * dz);
            if (d >= SEP_DIST) continue;
            rb = A.c[j].used && A.c[j].num == b->chrnum ? &A.c[j] : NULL;
            pa = pushable(a, ra); pb = pushable(b, rb);
            if (!pa && !pb) continue;
            pairs++;
            if (d < 0.05f) { dx = (f32)((i * 7 + j) % 5) - 2.0f; dz = 1.0f; d = sqrtf(dx * dx + dz * dz); }   /* exactly on top: any direction */
            push = (SEP_DIST - d) * 0.5f;
            if (push > SEP_STEP * dt) push = SEP_STEP * dt;
            if (pa) {
                f32 ax, ay, az; authOf(a, &ax, &ay, &az);
                f32 k = pb ? push : push * 2.0f; if (k > SEP_STEP * dt) k = SEP_STEP * dt;
                if (arkAiCanStep(a, ax + dx / d * k, az + dz / d * k)) { arkAiPlace(a, ax + dx / d * k, ay - 22.0f, az + dz / d * k); A.st.sepPushes++; }
            }
            if (pb) {
                f32 bx, by, bz; authOf(b, &bx, &by, &bz);
                f32 k = pa ? push : push * 2.0f; if (k > SEP_STEP * dt) k = SEP_STEP * dt;
                if (arkAiCanStep(b, bx - dx / d * k, bz - dz / d * k)) { arkAiPlace(b, bx - dx / d * k, by - 22.0f, bz - dz / d * k); A.st.sepPushes++; }
            }
        }
    }
    if (pairs > A.st.sepPairsMax) A.st.sepPairsMax = pairs;
}
static s32 s_cpA = -1, s_cpB = -1; static f32 s_cpX, s_cpZ;
void arkAiClosestPairWho(s32 *a, s32 *b, f32 *x, f32 *z) { if (a) *a = s_cpA; if (b) *b = s_cpB; if (x) *x = s_cpX; if (z) *z = s_cpZ; }
f32 arkAiClosestPair(f32 x0, f32 z0, f32 x1, f32 z1, s32 *n)
{
    s32 i, j, k = 0; f32 best = 1e9f, s = sc();
    if (n) *n = 0;
    if (!g_ChrSlots) return best;
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *a = &g_ChrSlots[i]; f32 ax, az;
        if (dying(a)) continue;
        ax = a->prop->pos.x / s; az = a->prop->pos.z / s;
        if (ax < x0 || ax > x1 || az < z0 || az > z1) continue;
        k++;
        for (j = i + 1; j < g_NumChrSlots; j++) {
            ChrRecord *b = &g_ChrSlots[j]; f32 bx, bz, d;
            if (dying(b)) continue;
            bx = b->prop->pos.x / s; bz = b->prop->pos.z / s;
            if (bx < x0 || bx > x1 || bz < z0 || bz > z1) continue;
            if (fabsf((a->prop->pos.y - b->prop->pos.y) / s) > 20.0f) continue;
            d = sqrtf((ax - bx) * (ax - bx) + (az - bz) * (az - bz));
            if (d < best) { best = d; s_cpA = (s32)(u16)a->chrnum; s_cpB = (s32)(u16)b->chrnum; s_cpX = ax; s_cpZ = az; }
        }
    }
    if (n) *n = k;
    return best;
}
void portArkAiFrame(void)
{
    s32 i, dt = g_ClockTimer > 0 ? g_ClockTimer : 0, nd = 0, nc = 0, nb = 0, nt = 0;
    if (!arkAiOn() || dt <= 0) return;
    A.frameN++;
    portArkTacFrame();   /* GM-27: enrolment / release of the tactical layer */
    separation(dt);
    for (i = 0; i < AI_SLOTS && g_ChrSlots && i < g_NumChrSlots; i++) {
        ArkAiChr *r = &A.c[i];
        if (!r->used) continue;
        if (r->num != g_ChrSlots[i].chrnum || !g_ChrSlots[i].model) { if (r->tac) portArkTacForget(i); memset(r, 0, sizeof *r); continue; }
        if (r->tac) { nt++; continue; }   /* GM-27: counted apart - st.combat stays the scenes' fighters */
        if (r->mode == ARK_AI_DIRECTOR) nd++; else if (r->mode == ARK_AI_COMPANION) nc++; else if (r->mode == ARK_AI_COMBAT) nb++;
    }
    A.st.director = nd; A.st.companion = nc; A.st.combat = nb; A.st.tac = nt;
}
static ChrRecord *bad[8]; static s32 nbad;   /* chrs refused as Bond doubles (cleared per level) */
void portArkAiReset(const char *why)
{
    nbad = 0;
    s32 on = A.on;
    memset(&A, 0, sizeof A);
    A.on = on;
    portArkTacReset();
    printf(AI ": reset (%s): every chr back to stock\n", why ? why : "");
}

/* ------------------------------------------------------------------ spawn sources */
void arkAiSourcesClear(void) { A.nSrc = 0; }
s32 arkAiSourceAdd(const ArkAiSource *s)
{
    if (!s || A.nSrc >= ARK_AI_MAX_SRC) return -1;
    A.src[A.nSrc] = *s;
    if (A.src[A.nSrc].nLeg > ARK_AI_MAX_LEGS) A.src[A.nSrc].nLeg = ARK_AI_MAX_LEGS;
    A.st.sources = A.nSrc + 1;
    return A.nSrc++;
}
const ArkAiSource *arkAiSource(s32 i) { return (i >= 0 && i < A.nSrc) ? &A.src[i] : NULL; }
s32 arkAiPointSeen(f32 x, f32 y, f32 z)
{
    s32 drawn[96], nd, k;
    StandTile *t = tileAt(x, y, z, NULL);
    if (!t) return 0;
    nd = bgCopyDrawnRoomsToList(drawn, 96);
    for (k = 0; k < nd; k++) if (drawn[k] == (s32)t->room) return 1;
    return 0;
}
s32 arkAiSourcePick(u32 zoneMask, f32 minDist, s32 *seenSkips)
{
    s32 i, best = -1, seen = 0; f32 bd = -1.0f, s = sc(), bx = 0, by = 0, bz = 0;
    if (g_CurrentPlayer && g_CurrentPlayer->prop) { bx = g_CurrentPlayer->prop->pos.x / s; by = g_CurrentPlayer->prop->pos.y / s; bz = g_CurrentPlayer->prop->pos.z / s; }
    (void)by;
    for (i = 0; i < A.nSrc; i++) {
        const ArkAiSource *q = &A.src[i]; f32 d;
        if (!(zoneMask & (1u << q->zone))) continue;
        d = sqrtf((q->x - bx) * (q->x - bx) + (q->z - bz) * (q->z - bz));
        if (d < minDist) continue;
        if (arkAiPointSeen(q->x, q->y, q->z)) { seen++; continue; }
        if (d > bd) { bd = d; best = i; }
    }
    A.st.pickSeenSkips += seen;
    if (seenSkips) *seenSkips = seen;
    if (best >= 0) A.st.picks++; else A.st.pickFails++;
    return best;
}
void arkAiInfo(ArkAiInfo *o)
{
    if (!o) return;
    *o = A.st;
    o->on = arkAiOn();
}

/* ------------------------------------------------------------------ GM-27: the tactical layer's records */
s32 arkAiSlot(const ChrRecord *c) { return slotOf(c); }
s32 arkAiIsTac(const ChrRecord *c)
{
    ArkAiChr *r;
    if (!arkAiOn() || !c || !(r = rec(c, 0))) return 0;
    return r->tac && r->mode == ARK_AI_COMBAT;
}
s32 arkAiTacEnroll(ChrRecord *c)
{
    ArkAiChr *r;
    if (!arkAiOn() || !c || dying(c)) return 0;
    if ((r = rec(c, 0)) && (r->mode != ARK_AI_STOCK || r->tac)) return 0;   /* somebody owns him already */
    { s32 k;   /* once refused, refused for good (Bond walks away from the double) */
      for (k = 0; k < nbad; k++) if (bad[k] == c) return 0;
      if (c->chrnum >= 5000 && g_CurrentPlayer && g_CurrentPlayer->prop) {
        f32 dx0 = (g_CurrentPlayer->prop->pos.x - c->prop->pos.x) / sc(), dz0 = (g_CurrentPlayer->prop->pos.z - c->prop->pos.z) / sc();
        if (dx0 * dx0 + dz0 * dz0 < 30.0f * 30.0f && nbad < 8) bad[nbad++] = c;
      }
    }
    if (c->chrnum >= 5000 && g_CurrentPlayer && g_CurrentPlayer->prop) {   /* a chr the level script spawned right on Bond (the Dam intro's Bond double, CboilerbondZ + silenced PPK, chr 0x13f5 at 0 auth): not a guard - never in the layer */
        f32 dx = (g_CurrentPlayer->prop->pos.x - c->prop->pos.x) / sc(), dz = (g_CurrentPlayer->prop->pos.z - c->prop->pos.z) / sc();
        if (dx * dx + dz * dz < 30.0f * 30.0f) {
            static s32 nlog; if (nlog++ < 4) printf(AI ": chr 0x%x spawned on Bond's spot (body %d, %.0f auth) - not enrolled (not a guard)\n", (u32)(u16)c->chrnum, c->bodynum, sqrtf(dx * dx + dz * dz));
            return 0;
        }
    }
    if (!(r = rec(c, 1))) return 0;
    r->mode = ARK_AI_COMBAT; r->tac = 1; r->still = 0;
    r->lx = c->prop->pos.x / sc(); r->lz = c->prop->pos.z / sc();
    {   f32 dx = 0, dz = 0;
        if (g_CurrentPlayer && g_CurrentPlayer->prop) { dx = (g_CurrentPlayer->prop->pos.x - c->prop->pos.x) / sc(); dz = (g_CurrentPlayer->prop->pos.z - c->prop->pos.z) / sc(); }
        printf(AI ": chr 0x%x stock -> combat (tactical layer) at %.0f %.0f, %.0f auth from Bond%s\n", (u32)(u16)c->chrnum, c->prop->pos.x / sc(), c->prop->pos.z / sc(), sqrtf(dx * dx + dz * dz), c->chrnum >= 5000 ? " (spawned)" : ""); }
    return 1;
}
void arkAiTacRelease(ChrRecord *c, const char *why)
{
    ArkAiChr *r;
    if (!c || !(r = rec(c, 0)) || !r->tac) return;
    printf(AI ": chr 0x%x combat -> stock (%s)\n", (u32)(u16)c->chrnum, why ? why : "");
    memset(r, 0, sizeof *r);
}
