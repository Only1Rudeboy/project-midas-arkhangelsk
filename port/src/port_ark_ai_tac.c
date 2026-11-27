/* GM-27: the tactical combat layer of ARK_AI_COMBAT (Arkhangelsk) - see port_ark_ai_tac.h. Runtime only.
 * Units: auth (world / get_room_data_float2()); a chr's prop y is his pelvis (feet + 22), Bond's prop y is his eye,
 * g_CurrentPlayer->field_70 his feet. Ticks are 60 Hz fields (g_GlobalTimer). */
#include <stdio.h>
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
#include "game/bgfog.h"
#include "game/gun.h"
#include "game/matrixmath.h"
#include "game/textrelated.h"
#include "port_ark_ai.h"
#include "port_ark_ai_tac.h"
#include "port_ark_finale_sm.h"
#include "port_animext.h"

extern f32 get_room_data_float2(void);
extern s32 g_GlobalTimer;
extern s32 g_ClockTimer;
extern ChrRecord *g_ChrSlots;
extern s32 g_NumChrSlots;
extern s32 display_statusbar;
extern void hudmsgBottomShow(char *string);
extern s32 bondviewGetVisibleToGuardsFlag(void);
extern void bondviewUpdateGuardTankFlagsRelated(PropRecord *prop, s32 flag);
extern Mtxf *currentPlayerGetViewToWorldMtxf(void);
extern s32 portArkPart(s32 room);
extern int portSwitch(const char *key);
extern u32 randomGetNext(void);
extern f32 getsubroty(Model *model);
extern void setsubroty(Model *model, f32 angle);
extern s32 plot_course_for_actor(ChrRecord *self, coord3d *arg1, StandTile *stan, SPEED speed);
extern void sub_GAME_7F024CF8(ChrRecord *self, coord3d *pos);   /* chraction.c: the stock straight run to a point (ACT_RUNPOS) */
extern void chrStopFiring(ChrRecord *self);
extern void chrSetMoving(ChrRecord *chr, s32 moving);
extern void chrlvSetTargetToPlayer(ChrRecord *self);
extern void setSeenBondTimeToNow(ChrRecord *self);
extern void chrlvSpotBondAnimationRelated(ChrRecord *self, f32 arg1);
extern void chrlvActorLookFlustered(ChrRecord *self);
extern void chrlvSideStepAnimationRelated(ChrRecord *self, GUNHAND side);
extern void chrlvPerformAnimationForActor(ChrRecord *self, s32 animID, s32 startframe, s32 endframe, u8 bitfield, s32 interpol_time60);
extern void set_actor_on_path(ChrRecord *self, struct patrol_path *path);
extern void modelSetAnimation(Model *model, struct ModelAnimation *anim, s32 flip, f32 startframe, f32 speed, f32 merge);
extern void modelSetAnimEndFrame(Model *model, f32 frame);
extern s32 currentPlayerGetCrouchPos(void);
extern void bullet_path_from_screen_center(coord3d *arg0, coord3d *arg1, s32 arg2);
extern s32 portCav15BgRay(const coord3d *from, const coord3d *dir, f32 len, f32 *dist, s32 *room);
extern s16 viGetViewLeft(void);
extern s16 viGetViewTop(void);
extern s16 viGetViewWidth(void);
extern s16 viGetX(void);
extern s16 viGetY(void);

#define TAC "ark: tac"
#define TSLOTS 512
#define PI_F 3.14159265f
#define DEG  57.29578f

/* ---- tuning (auth / ticks at 60 Hz) ---- */
#define SUSP_AT          0.30f    /* awareness: suspicious */
#define CONFIRM_NEAR     45.0f    /* closer than this in clear view: confirmed at once */
#define SURPRISE_NEAR    150.0f   /* a confirm closer than this on an unaware guard: the startle */
#define CONE_DEG         110.0f   /* the view cone (half angle) - the stock one */
#define SIDE_DEG         50.0f    /* off this angle: peripheral vision (slower) */
#define TURN_SURPRISE    0.085f   /* rad per tick at most while startled (~290 deg/s) */
#define TURN_SUSP        0.060f
#define LOST_SEARCH      70       /* ticks without sight in combat -> search the last known spot */
#define SEARCH_LOOK      150      /* ticks looking round at the spot */
#define SEARCH_MAX       900
#define SUSP_MAX         600
#define SUSP_LOOK        140
#define SUSP_SHORT       35.0f    /* a suspicious walk stops this short of the spot */
#define BLOCK_STEP       20       /* ticks blocked -> side step */
#define STEP_CD          120
#define SUPP_DUCK        0.55f
#define SUPP_DECAY       0.35f    /* per second */
#define DUCK_CD          200
#define SPREAD_CD        240
#define SPREAD_NEAR      45.0f
#define SPREAD_DEG       18.0f
#define SPREAD_STEP      42.0f
#define CALL_GAP         150      /* global: ticks between two shown call-outs */
#define CALL_SAME        480      /* one line again */
#define CALL_RANGE       900.0f
#define NEAR_RAY         28.0f    /* Bond's round passing a guard closer than this: a near miss */
#define NEAR_IMPACT      40.0f
#define RELOAD_SPEED     0.9f     /* the 84-frame reload clip (stock clip speed 0.5) */
#define DUCK_SPEED       0.8f     /* the 50-frame duck / flinch clip */

typedef struct {
    s16 num; u8 used, st, act, look, walk, reloadPending, surprisedFrom, kneelAct;
    s32 lastT, stT, actT, lookT, perT, lostT, blockedT, sinceConfirm, lkT;
    f32 aware, supp, lkx, lky, lkz, sx, sy, sz, gx, gz; s32 hasLk, seeNow, blockKind, goalOn;
    s32 burstN, burstMax, magN, magMax, pauseT, lastRoundT;
    s32 stepCd, duckCd, spreadCd;
    s32 arghs, nearFlagLast;
    struct patrol_path *path;
    s32 surpriseLen;
    /* stats */
    s32 rounds, roundsBlocked, roundsSurprise, bursts, maxBurst, reloads, ducks, spreads, sidesteps, searches, susps, confirms, surprises;
    f32 maxTurnSurprise; s32 surpriseTicks;
} Tac;

static struct {
    s32 combat, debug;      /* -1 unknown */
    s32 envCombat, envDebug;
    Tac t[TSLOTS];
    s32 firstSeen[TSLOTS]; s16 firstNum[TSLOTS];
    ArkTacInfo st;
    s32 lastCallT, callT[ARK_CALL_N];
    s32 frameN, rawBypass, paused;
} G = { .combat = -1, .debug = -1, .envCombat = -2, .envDebug = -2 };

static const char *const kState[] = { "IDLE", "SUSP", "ALERT", "COMBAT", "ALERT" };
static const char *const kCall[ARK_CALL_N] = { "Contact!", "What was that?", "Reloading!", "Taking fire!", "Moving up!",
    "Flanking left!", "Flanking right!", "Lost him!", "Must have been nothing.", "There he is!" };

static f32 sc(void) { f32 s = get_room_data_float2(); return s > 0.0001f ? s : 1.0f; }
static s32 rnd(s32 lo, s32 hi) { return hi <= lo ? lo : lo + (s32)(randomGetNext() % (u32)(hi - lo + 1)); }
static f32 wrapPi(f32 a) { while (a > PI_F) a -= 2.0f * PI_F; while (a < -PI_F) a += 2.0f * PI_F; return a; }
static f32 wrap2Pi(f32 a) { while (a >= 2.0f * PI_F) a -= 2.0f * PI_F; while (a < 0.0f) a += 2.0f * PI_F; return a; }
static s32 dying(const ChrRecord *c)
{
    return !c || !c->model || !c->prop || chrIsDead((ChrRecord *)c) || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD ||
           c->actiontype == ACT_PREARGH || (c->hidden & CHRHIDDEN_REMOVE);
}
static s32 reacting(const ChrRecord *c) { return c->actiontype == ACT_ARGH || c->actiontype == ACT_PREARGH || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD; }
static s32 moving(const ChrRecord *c) { return c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS || c->actiontype == ACT_PATROL || c->actiontype == ACT_ATTACKWALK; }
static void authOf(const ChrRecord *c, f32 *x, f32 *y, f32 *z) { f32 s = sc(); *x = c->prop->pos.x / s; *y = c->prop->pos.y / s; *z = c->prop->pos.z / s; }
static void bondFeet(f32 *x, f32 *y, f32 *z)
{
    f32 s = sc();
    *x = g_CurrentPlayer->prop->pos.x / s; *y = g_CurrentPlayer->field_70 / s; *z = g_CurrentPlayer->prop->pos.z / s;
}
static s32 haveBond(void) { return g_CurrentPlayer && g_CurrentPlayer->prop && !g_CurrentPlayer->bonddead; }
static s32 slotOf(const ChrRecord *c) { s32 i = arkAiSlot(c); return (i >= 0 && i < TSLOTS) ? i : -1; }
static Tac *tacOf(const ChrRecord *c)
{
    s32 i;
    Tac *t;
    if (!c || !arkAiIsTac(c) || (i = slotOf(c)) < 0) return NULL;
    t = &G.t[i];
    if (!t->used || t->num != c->chrnum) {
        memset(t, 0, sizeof *t);
        t->used = 1; t->num = c->chrnum; t->burstMax = 0;
    }
    return t;
}

/* ------------------------------------------------------------------ switches */
static s32 envVal(const char *k)
{
    const char *e = getenv(k);
    if (!e || !e[0]) return -1;
    return e[0] != '0';
}
s32 arkTacCombatOn(void)
{
    if (G.combat < 0) {
        G.envCombat = envVal("GE_ARK_COMBAT_AI");
        G.combat = G.envCombat >= 0 ? G.envCombat : (portSwitch("ark_combat_ai") != 0);
        printf(TAC ": ark_combat_ai = %d (%s)\n", G.combat, G.envCombat >= 0 ? "env GE_ARK_COMBAT_AI" : "midas.ini");
    }
    return G.combat;
}
void arkTacSetCombat(s32 on)
{
    on = on != 0;
    (void)arkTacCombatOn();
    if (G.combat == on) return;
    G.combat = on;
    printf(TAC ": ark_combat_ai -> %d (%s)\n", on, on ? "the new combat AI" : "the original N64 AI");
    /* the next portArkTacFrame (game thread) enrols / releases - the console may call this from its own thread */
}
s32 arkTacDebugOn(void)
{
    if (G.debug < 0) {
        G.envDebug = envVal("GE_ARK_AI_DEBUG");
        G.debug = G.envDebug >= 0 ? G.envDebug : (portSwitch("ark_ai_debug") != 0);
    }
    return G.debug;
}
void arkTacSetDebug(s32 on) { (void)arkTacDebugOn(); G.debug = on != 0; }
static s32 finaleOwnsZone(s32 zone)
{
    FacendPhase p = facend_phase();
    if (p >= FACEND_PHASE_SEAL_AND_SPRINT && p < FACEND_PHASE_DONE) return 1;   /* bottling room .. hostage: Phase-1 scenes */
    if (p != FACEND_PHASE_IDLE && zone == 2) return 1;   /* the film finale owns the Facility from ark_finale on (package 1 .. the escape) */
    return 0;
}
s32 arkTacActive(void) { return arkAiOn() && arkTacCombatOn() && !(facend_phase() >= FACEND_PHASE_SEAL_AND_SPRINT && facend_phase() < FACEND_PHASE_DONE); }
const char *arkTacStateName(s32 st) { return (st >= 0 && st < ARK_TAC_STATES) ? kState[st] : "?"; }
const char *arkTacCallText(s32 k) { return (k >= 0 && k < ARK_CALL_N) ? kCall[k] : "?"; }
static s32 zoneOf(const ChrRecord *c) { return (c && c->prop) ? portArkPart(c->prop->rooms[0]) : 0; }

/* ------------------------------------------------------------------ weapons */
static s32 chrItem(const ChrRecord *c)
{
    s32 h;
    for (h = 0; h < 2; h++) {
        PropRecord *p = c->weapons_held[h];
        if (p && p->weapon) return p->weapon->weaponnum;
    }
    return -1;
}
/* burst range and magazine by the chr's gun; 0 = not a gun this layer fights with */
static s32 gunClass(s32 item, s32 *bLo, s32 *bHi, s32 *mag)
{
    switch (item) {
    case ITEM_WPPK: case ITEM_WPPKSIL: case ITEM_TT33: case ITEM_RUGER: case ITEM_GOLDWPPK: case ITEM_SILVERWPPK:
        *bLo = 2; *bHi = 3; *mag = (item == ITEM_RUGER) ? 6 : 7; return 1;
    case ITEM_SKORPION: case ITEM_UZI: case ITEM_MP5K: case ITEM_MP5KSIL: case ITEM_SPECTRE: case ITEM_FNP90:
        *bLo = 4; *bHi = 6; *mag = (item == ITEM_FNP90) ? 50 : (item == ITEM_SPECTRE ? 50 : 30); return 2;
    case ITEM_AK47: case ITEM_M16:
        *bLo = 3; *bHi = 5; *mag = 30; return 3;
    case ITEM_SHOTGUN: case ITEM_AUTOSHOT:
        *bLo = 1; *bHi = 2; *mag = 5; return 4;
    case ITEM_SNIPERRIFLE:
        *bLo = 1; *bHi = 1; *mag = 8; return 5;
    default: return 0;
    }
}
static s32 bodyOk(s32 b)
{
    switch (b) {
    case BODY_Jungle_Commando: case BODY_St_Petersburg_Guard: case BODY_Russian_Soldier: case BODY_Russian_Infantry:
    case BODY_Janus_Special_Forces: case BODY_Janus_Marine: case BODY_Russian_Commandant: case BODY_Naval_Officer:
    case BODY_Siberian_Special_Forces: case BODY_Special_Operations_Uniform: case BODY_Siberian_Guard_2:
    case BODY_Arctic_Commando: case BODY_Moonraker_Elite_1_Male: case BODY_Moonraker_Elite_2_Female:
        return 1;
    default: return 0;
    }
}
static s32 playerSilenced(void)
{
    s32 w = getCurrentPlayerWeaponId(GUNRIGHT);
    return w == ITEM_WPPKSIL || w == ITEM_MP5KSIL;
}

/* ------------------------------------------------------------------ geometry */
/* the line from the chr's eyes to Bond's: 1 = clear. mask 0: walls / objects / doors (no chrs), 1: chrs only */
static s32 lineToBond(ChrRecord *c, s32 chrsOnly)
{
    StandTile *st = c->prop->stan;
    PropRecord *bp = g_CurrentPlayer->prop;
    f32 h = c->chrheight - 20.0f;
    s32 ok, types = chrsOnly ? CDTYPE_CHRS : (CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER | CDTYPE_AIOPAQUE);
    if (!st || !bp->stan) return 0;
    if (!chrsOnly && st == bp->stan) return 1;
    chrSetMoving(c, 0);
    bondviewUpdateGuardTankFlagsRelated(g_CurrentPlayer->prop, 0);
    ok = stanTestLineUnobstructed(&st, c->prop->pos.x, c->prop->pos.z, bp->pos.x, bp->pos.z, types, h, h, 0.0f, 1.0f) != 0;
    if (!chrsOnly) ok = ok && st == bp->stan;
    bondviewUpdateGuardTankFlagsRelated(g_CurrentPlayer->prop, 1);
    chrSetMoving(c, 1);
    return ok;
}
s32 arkTacRawSee(ChrRecord *c) { return c && c->prop && haveBond() && lineToBond(c, 0); }
/* yaw offset (rad, signed) between the chr's facing and the point */
static f32 offAngle(ChrRecord *c, f32 x, f32 z)
{
    f32 ax, ay, az;
    authOf(c, &ax, &ay, &az);
    return wrapPi(atan2f(x - ax, z - az) - getsubroty(c->model));
}
/* turn toward a point by at most maxStep rad; returns the step taken (rad, absolute) */
static f32 turnToward(ChrRecord *c, f32 x, f32 z, f32 maxStep)
{
    f32 d = offAngle(c, x, z), cur = getsubroty(c->model), step = d;
    if (step > maxStep) step = maxStep;
    if (step < -maxStep) step = -maxStep;
    if (fabsf(step) > 1e-5f) setsubroty(c->model, wrap2Pi(cur + step));
    return fabsf(step);
}
static StandTile *tileAt(f32 x, f32 yAuth, f32 z, f32 *fyWorld)
{
    coord3d q; f32 s = sc(), y = 0; StandTile *t;
    q.x = x * s; q.y = (yAuth + 40.0f) * s; q.z = z * s;
    t = stanFindTileBelowPos(&q, NULL, &y);
    if (fyWorld) *fyWorld = y;
    return t;
}
static f32 distTo(ChrRecord *c, f32 x, f32 z);
static s32 plotTo(ChrRecord *c, f32 x, f32 yFeet, f32 z, s32 speed)
{
    f32 fy = 0; coord3d to; StandTile *t;
    t = tileAt(x, yFeet, z, &fy);
    if (!t) t = tileAt(x, yFeet + 40.0f, z, &fy);
    if (!t) return 0;
    to.x = x * sc(); to.y = fy; to.z = z * sc();
    if (plot_course_for_actor(c, &to, t, (SPEED)speed)) return 1;
    /* no waypoint route (both ends on one waypoint, or none): the stock straight run, if the line is open floor */
    if (distTo(c, x, z) > 12.0f && arkAiCanStep(c, x, z)) { sub_GAME_7F024CF8(c, &to); G.st.straightRuns++; return 1; }
    return 0;
}
static void stand(ChrRecord *c)
{
    if (!c || !c->model) return;
    chrStopFiring(c);
    if (c->actiontype != ACT_STAND) chrlvMergeKneelToStand(c, 12.0f);
}
static f32 distTo(ChrRecord *c, f32 x, f32 z) { f32 ax, ay, az; authOf(c, &ax, &ay, &az); return sqrtf((x - ax) * (x - ax) + (z - az) * (z - az)); }
static f32 distBond(ChrRecord *c)
{
    f32 ax, ay, az, bx, by, bz;
    authOf(c, &ax, &ay, &az); bondFeet(&bx, &by, &bz);
    ay -= 22.0f;
    return sqrtf((bx - ax) * (bx - ax) + (bz - az) * (bz - az) + (by - ay) * (by - ay));
}

/* ------------------------------------------------------------------ call-outs */
static void say(ChrRecord *c, s32 k)
{
    char buf[64];
    s32 now = g_GlobalTimer;
    f32 d, ax, ay, az;
    if (k < 0 || k >= ARK_CALL_N || !c || !haveBond()) return;
    d = distBond(c);
    authOf(c, &ax, &ay, &az);
    if (d > CALL_RANGE || (d > 300.0f && !arkAiPointSeen(ax, ay - 22.0f, az))) { G.st.callsHeld[k]++; return; }
    if ((G.lastCallT && now - G.lastCallT < CALL_GAP) || (G.callT[k] && now - G.callT[k] < CALL_SAME) || display_statusbar >= 2) { G.st.callsHeld[k]++; return; }
    if (G.lastCallT && (G.st.callMinGap == 0 || now - G.lastCallT < G.st.callMinGap)) G.st.callMinGap = now - G.lastCallT;
    G.lastCallT = now; G.callT[k] = now;
    G.st.calls[k]++; G.st.callsTotal++;
    snprintf(buf, sizeof buf, "Soldier: %s\n", kCall[k]);
    hudmsgBottomShow(buf);
    printf(TAC ": chr 0x%x calls \"%s\" (%.0f auth)\n", (u32)(u16)c->chrnum, kCall[k], d);
}

/* ------------------------------------------------------------------ state changes */
static void setSt(ChrRecord *c, Tac *t, s32 st, const char *why)
{
    if (t->st == st) return;
    if (G.st.trans[st] < 0x7fffffff) G.st.trans[st]++;
    printf(TAC ": chr 0x%x %s -> %s (%s)\n", (u32)(u16)c->chrnum, kState[t->st], kState[st], why);
    t->st = (u8)st; t->stT = 0; t->look = 0; t->lookT = 0; t->walk = 0; t->goalOn = 0;
}
static void armGun(Tac *t, ChrRecord *c)
{
    s32 lo = 3, hi = 5, mag = 30;
    if (!gunClass(chrItem(c), &lo, &hi, &mag)) { lo = 3; hi = 5; mag = 30; }
    t->burstMax = rnd(lo, hi);
    if (!t->magMax) t->magMax = mag;
}
static void restorePatrol(ChrRecord *c, Tac *t)
{
    if (t->path && !dying(c)) set_actor_on_path(c, t->path);
    t->path = NULL;
}
static void enterIdle(ChrRecord *c, Tac *t, s32 call, f32 aware, const char *why)
{
    setSt(c, t, ARK_TAC_IDLE, why);
    t->aware = aware; t->act = ARK_TACT_NONE;
    if (call >= 0) say(c, call);
    if (!reacting(c)) { stand(c); restorePatrol(c, t); }
}
static void enterCombat(ChrRecord *c, Tac *t, const char *why)
{
    setSt(c, t, ARK_TAC_COMBAT, why);
    t->act = ARK_TACT_NONE; t->lostT = 0; t->blockedT = 0; t->burstN = 0; t->pauseT = 0;
    armGun(t, c);
    t->path = NULL;
}
static void enterSusp(ChrRecord *c, Tac *t, f32 x, f32 y, f32 z, const char *why)
{
    if (t->st != ARK_TAC_IDLE && t->st != ARK_TAC_SUSP) return;
    t->sx = x; t->sy = y; t->sz = z;
    if (t->st == ARK_TAC_SUSP) return;   /* a fresh stimulus: just the new spot */
    if (c->actiontype == ACT_PATROL && !t->path) t->path = c->act_patrol.path;
    setSt(c, t, ARK_TAC_SUSP, why);
    t->susps++; G.st.searches += 0;
    if (t->aware < SUSP_AT) t->aware = SUSP_AT;
    if (!reacting(c)) stand(c);
    say(c, ARK_CALL_WHAT);
}
static void enterSearch(ChrRecord *c, Tac *t, s32 call, const char *why)
{
    f32 ax, ay, az;
    authOf(c, &ax, &ay, &az);
    if (!t->hasLk) { bondFeet(&t->lkx, &t->lky, &t->lkz); t->hasLk = 1; }
    setSt(c, t, ARK_TAC_SEARCH, why);
    t->act = ARK_TACT_NONE; t->searches++; G.st.searches++;
    if (call >= 0) say(c, call);
    if (!reacting(c)) {
        chrStopFiring(c);
        if (distTo(c, t->lkx, t->lkz) > 25.0f && plotTo(c, t->lkx, t->lky, t->lkz, SPEED_RUN)) { t->goalOn = 1; t->gx = t->lkx; t->gz = t->lkz; }
        else stand(c);
    }
}
static void noteSeen(Tac *t)
{
    bondFeet(&t->lkx, &t->lky, &t->lkz); t->hasLk = 1; t->lkT = g_GlobalTimer; t->lostT = 0; t->seeNow = 1;
}
static void confirm(ChrRecord *c, Tac *t, s32 allowSurprise, const char *why)
{
    s32 prev = t->st;
    f32 d = distBond(c);
    noteSeen(t);
    chrlvSetTargetToPlayer(c);
    setSeenBondTimeToNow(c);
    chrlvAlertGuardToPlayerPosition(c);
    t->aware = 1.0f; t->confirms++; t->sinceConfirm = 0;
    if (allowSurprise && (prev == ARK_TAC_IDLE || (prev == ARK_TAC_SUSP && t->stT < 40)) && d < SURPRISE_NEAR && !reacting(c) && c->actiontype != ACT_ANIM) {
        setSt(c, t, ARK_TAC_SURPRISE, why);
        t->surprises++; t->surpriseLen = rnd(20, 30); t->maxTurnSurprise = 0; t->surpriseTicks = 0;
        t->path = NULL;
        chrStopFiring(c);
        chrlvSpotBondAnimationRelated(c, 6.0f);   /* the stock spotting clip from frame 10 */
        c->actiontype = ACT_SURPRISED; c->sleep = 0;
        modelSetAnimEndFrame(c->model, 10.0f + (f32)t->surpriseLen);
        say(c, ARK_CALL_CONTACT);
        return;
    }
    enterCombat(c, t, why);
    say(c, prev == ARK_TAC_SEARCH ? ARK_CALL_THERE : ARK_CALL_CONTACT);
}

/* ------------------------------------------------------------------ perception (IDLE / SUSP / SEARCH) */
static void perceive(ChrRecord *c, Tac *t, s32 dt)
{
    f32 bx, by, bz, d, off, T, range2, fog2, dw2, s = sc();
    s32 see;
    if (!haveBond()) return;
    bondFeet(&bx, &by, &bz);
    d = distBond(c);
    off = fabsf(offAngle(c, bx, bz)) * DEG;
    dw2 = (d * s) * (d * s);
    range2 = c->visionrange * c->visionrange * 10000.0f;
    fog2 = fogGetScaledFarFogIntensitySquared();
    see = bondviewGetVisibleToGuardsFlag() && off <= CONE_DEG && dw2 < range2 && (fog2 <= 0.0f || dw2 < fog2) && lineToBond(c, 0);
    if (see) {
        G.st.gateSee++;
        T = 0.25f + d / 400.0f;                            /* seconds from nothing to a confirmed sighting */
        if (off > SIDE_DEG) T *= 2.5f;                     /* the corner of his eye */
        if (currentPlayerGetCrouchPos() == 0) T *= 1.6f;   /* 0 = squatting */
        if (t->st != ARK_TAC_IDLE) T *= 0.75f;             /* already looking for something */
        if (d < CONFIRM_NEAR && off < SIDE_DEG) t->aware = 1.0f;
        else t->aware += ((f32)dt / 60.0f) / T;
        if (t->st == ARK_TAC_SUSP) { t->sx = bx; t->sy = by; t->sz = bz; }
        if (t->aware >= 1.0f) { confirm(c, t, 1, "saw Bond"); return; }
        if (t->st == ARK_TAC_IDLE && t->aware >= SUSP_AT) enterSusp(c, t, bx, by, bz, "a glimpse");
    } else if (t->st == ARK_TAC_IDLE) {
        t->aware -= 0.2f * (f32)dt / 60.0f;
        if (t->aware < 0.0f) t->aware = 0.0f;
    }
}

/* ------------------------------------------------------------------ actions inside combat */
/* one of the port's extra guard clips (the animext table, live on 007 solo) as the stock ACT_ANIM; 0 = not available */
static s32 playExt(ChrRecord *c, s32 id, f32 speed)
{
    struct ModelAnimation *a;
    if (portAnimExtGuardIndex(id) < 0 || !(a = portAnimExtAnim(id))) return 0;
    chrStopFiring(c);
    modelSetAnimation(c->model, a, 0, 0.0f, speed, 8.0f);
    c->chrflags &= ~CHRFLAG_02000000;
    c->actiontype = ACT_ANIM;
    c->act_anim.unk02c = 0; c->act_anim.holdLastFrame = 0; c->act_anim.playSfx = 0; c->act_anim.idleOnEnd = 0; c->act_anim.noTranslate = 0;
    c->sleep = 0;
    return 1;
}
static void startReload(ChrRecord *c, Tac *t)
{
    t->act = ARK_TACT_RELOAD; t->actT = 0;
    t->kneelAct = !playExt(c, PORT_ANIMEXT_GUARD_RELOAD, RELOAD_SPEED);
    if (t->kneelAct) { chrStopFiring(c); if (!check_if_able_to_then_kneel(c)) stand(c); }
    t->reloads++; G.st.reloads++;
    say(c, ARK_CALL_RELOAD);
}
static void startDuck(ChrRecord *c, Tac *t)
{
    t->act = ARK_TACT_DUCK; t->actT = 0; t->duckCd = DUCK_CD;
    t->kneelAct = !playExt(c, PORT_ANIMEXT_GUARD_DUCK, DUCK_SPEED);
    if (t->kneelAct) { chrStopFiring(c); if (!check_if_able_to_then_kneel(c)) stand(c); }
    t->ducks++; G.st.ducks++;
    t->supp *= 0.7f;
    say(c, ARK_CALL_FIRE);
}
static void startSidestep(ChrRecord *c, Tac *t)
{
    f32 ax, ay, az, bx, by, bz, px, pz, l;
    s32 okL, okR;
    authOf(c, &ax, &ay, &az); bondFeet(&bx, &by, &bz);
    px = -(bz - az); pz = bx - ax; l = sqrtf(px * px + pz * pz);
    t->stepCd = STEP_CD;
    if (l < 1e-3f) return;
    px /= l; pz /= l;
    okL = arkAiCanStep(c, ax + px * 25.0f, az + pz * 25.0f);
    okR = arkAiCanStep(c, ax - px * 25.0f, az - pz * 25.0f);
    if (!okL && !okR) return;
    t->act = ARK_TACT_SIDESTEP; t->actT = 0;
    chrlvSideStepAnimationRelated(c, (okL && (!okR || (randomGetNext() & 1))) ? GUNLEFT : GUNRIGHT);
    t->sidesteps++; G.st.sidesteps++;
    printf(TAC ": chr 0x%x line of fire blocked (%s) - side step\n", (u32)(u16)c->chrnum, t->blockKind == 2 ? "a comrade" : "cover");
}
static void trySpread(ChrRecord *c, Tac *t, s32 me)
{
    s32 j;
    f32 ax, ay, az, bx, by, bz, aAng;
    authOf(c, &ax, &ay, &az); bondFeet(&bx, &by, &bz);
    aAng = atan2f(ax - bx, az - bz);
    t->spreadCd = 30;
    for (j = 0; j < g_NumChrSlots && j < TSLOTS; j++) {
        ChrRecord *o = &g_ChrSlots[j];
        Tac *u = &G.t[j];
        f32 ox, oy, oz, dd, px, pz, l, side, tx, tz, cr;
        if (j == me || !u->used || u->num != o->chrnum || u->st != ARK_TAC_COMBAT || dying(o) || !arkAiIsTac(o)) continue;
        authOf(o, &ox, &oy, &oz);
        if (fabsf(oy - ay) > 20.0f) continue;
        dd = sqrtf((ox - ax) * (ox - ax) + (oz - az) * (oz - az));
        if (dd > SPREAD_NEAR) continue;
        if (fabsf(wrapPi(atan2f(ox - bx, oz - bz) - aAng)) * DEG > SPREAD_DEG) continue;
        if (me < j) { t->spreadCd = 60; return; }   /* the other one moves */
        px = -(az - bz); pz = ax - bx; l = sqrtf(px * px + pz * pz);
        if (l < 1e-3f) return;
        px /= l; pz /= l;
        side = (px * (ax - ox) + pz * (az - oz)) >= 0.0f ? 1.0f : -1.0f;
        tx = ax + px * side * SPREAD_STEP; tz = az + pz * side * SPREAD_STEP;
        if (!arkAiCanStep(c, tx, tz)) { side = -side; tx = ax + px * side * SPREAD_STEP; tz = az + pz * side * SPREAD_STEP; if (!arkAiCanStep(c, tx, tz)) return; }
        if (!plotTo(c, tx, ay - 22.0f, tz, SPEED_RUN)) return;
        t->act = ARK_TACT_SPREAD; t->actT = 0; t->gx = tx; t->gz = tz; t->goalOn = 1; t->spreadCd = SPREAD_CD;
        t->spreads++; G.st.spreads++;
        cr = (bx - ax) * (tz - az) - (bz - az) * (tx - ax);   /* the side as the guard faces Bond */
        printf(TAC ": chr 0x%x on one line with chr 0x%x (%.0f auth) - fans out %.0f auth\n", (u32)(u16)c->chrnum, (u32)(u16)o->chrnum, dd, SPREAD_STEP);
        say(c, cr > 0.0f ? ARK_CALL_FLANKL : ARK_CALL_FLANKR);
        return;
    }
}
static void endAct(ChrRecord *c, Tac *t)
{
    if (t->act == ARK_TACT_RELOAD) { t->magN = 0; t->reloadPending = 0; t->pauseT = 8; }
    if (t->kneelAct && c->actiontype == ACT_KNEEL) chrlvMergeKneelToStand(c, 10.0f);
    t->act = ARK_TACT_NONE; t->kneelAct = 0; t->goalOn = 0;
}
static void tickAct(ChrRecord *c, Tac *t, s32 dt)
{
    f32 bx, by, bz;
    t->actT += dt;
    if (reacting(c) && t->act != ARK_TACT_RELOAD) { endAct(c, t); return; }   /* a hit: the stock reaction takes over */
    switch (t->act) {
    case ARK_TACT_RELOAD:
        if (t->kneelAct ? t->actT >= 80 : ((c->actiontype != ACT_ANIM && t->actT > 6) || t->actT > 120)) {
            if (!t->kneelAct && c->actiontype == ACT_ANIM) stand(c);
            if (t->actT > G.st.reloadTicksMax) G.st.reloadTicksMax = t->actT;
            endAct(c, t);
        }
        break;
    case ARK_TACT_DUCK:
        if (t->kneelAct ? t->actT >= 45 : ((c->actiontype != ACT_ANIM && t->actT > 6) || t->actT > 80)) {
            if (!t->kneelAct && c->actiontype == ACT_ANIM) stand(c);
            if (t->actT > G.st.duckTicksMax) G.st.duckTicksMax = t->actT;
            endAct(c, t);
        }
        break;
    case ARK_TACT_SIDESTEP:
        if ((c->actiontype != ACT_SIDESTEP && t->actT > 4) || t->actT > 60) endAct(c, t);
        break;
    case ARK_TACT_SPREAD:
        if (distTo(c, t->gx, t->gz) < 8.0f || t->actT > 100 || (!moving(c) && t->actT > 10)) {
            stand(c);
            bondFeet(&bx, &by, &bz);
            turnToward(c, bx, bz, PI_F);
            endAct(c, t);
        }
        break;
    default: t->act = ARK_TACT_NONE; break;
    }
}

/* ------------------------------------------------------------------ the per-chr tick */
s32 portArkTacSkip(ChrRecord *c)
{
    Tac *t = tacOf(c);
    if (!t || dying(c)) return 0;
    if (t->st == ARK_TAC_SUSP || t->st == ARK_TAC_SURPRISE || t->st == ARK_TAC_SEARCH) return 1;
    if (t->st == ARK_TAC_COMBAT && t->act != ARK_TACT_NONE) return 1;
    return 0;
}
void portArkTacTick(ChrRecord *c)
{
    Tac *t = tacOf(c);
    s32 now = g_GlobalTimer, dt, near;
    f32 bx, by, bz;
    if (!t || dying(c) || !haveBond()) return;
    dt = t->lastT ? now - t->lastT : 1;
    if (dt < 1) dt = 1;
    if (dt > 20) dt = 20;
    t->lastT = now;
    t->stT += dt; t->perT += dt; t->sinceConfirm += dt;
    if (t->stepCd > 0) t->stepCd -= dt;
    if (t->duckCd > 0) t->duckCd -= dt;
    if (t->spreadCd > 0) t->spreadCd -= dt;
    if (t->pauseT > 0) t->pauseT -= dt;
    /* suppression: hits and the stock near-miss flag (Bond's rays are counted in portArkTacPlayerRound) */
    if (c->numarghs != t->arghs) {
        if (c->numarghs > t->arghs) { t->supp += 0.4f; G.st.hits++; }
        t->arghs = c->numarghs;
    }
    near = (c->chrflags & CHRFLAG_NEAR_MISS) != 0;
    if (near && !t->nearFlagLast) { t->supp += 0.25f; G.st.nearMissFlag++; }
    t->nearFlagLast = near;
    t->supp -= SUPP_DECAY * (f32)dt / 60.0f;
    if (t->supp < 0.0f) t->supp = 0.0f;
    if (t->supp > 1.0f) t->supp = 1.0f;
    if (t->supp > G.st.suppMax) G.st.suppMax = t->supp;
    bondFeet(&bx, &by, &bz);

    switch (t->st) {
    case ARK_TAC_IDLE:
        if (c->actiontype == ACT_ATTACK || c->actiontype == ACT_ATTACKWALK || c->actiontype == ACT_ATTACKROLL || near || c->numarghs) {
            /* the stock script went for Bond anyway (shot at / hit / an alarm list): he is in the fight */
            if (lineToBond(c, 0)) confirm(c, t, 0, "stock attack"); else { enterCombat(c, t, "stock attack, no sight"); t->lostT = LOST_SEARCH / 2; }
            break;
        }
        if (t->perT >= 4) { perceive(c, t, t->perT); t->perT = 0; }
        break;
    case ARK_TAC_SUSP: {
        f32 d;
        if (t->perT >= 4) { perceive(c, t, t->perT); t->perT = 0; if (t->st != ARK_TAC_SUSP) break; }
        if (reacting(c)) break;
        if (c->actiontype == ACT_STAND || c->actiontype == ACT_KNEEL) turnToward(c, t->sx, t->sz, TURN_SUSP * dt);
        d = distTo(c, t->sx, t->sz);
        if (!t->walk && t->stT > 30) {
            if (d > 60.0f && d < 800.0f) {   /* walk over, but stop short of the spot (never onto whatever made the noise) */
                f32 ax, ay, az, k;
                authOf(c, &ax, &ay, &az);
                k = (d - SUSP_SHORT) / d;
                t->gx = ax + (t->sx - ax) * k; t->gz = az + (t->sz - az) * k;
                if (plotTo(c, t->gx, t->sy, t->gz, SPEED_WALK)) { t->walk = 1; t->goalOn = 1; } else t->walk = 2;
            } else t->walk = 2;
        }
        if (!t->look && ((t->walk == 1 && (distTo(c, t->gx, t->gz) < 20.0f || d < SUSP_SHORT + 10.0f || (!moving(c) && t->stT > 60))) || (t->walk == 2 && t->stT > 70))) {
            stand(c); chrlvActorLookFlustered(c); t->look = 1; t->lookT = 0;
        }
        if (t->look && (t->lookT += dt) > SUSP_LOOK) { enterIdle(c, t, ARK_CALL_CLEAR, 0.15f, "nothing found"); break; }
        if (t->stT > SUSP_MAX) enterIdle(c, t, ARK_CALL_CLEAR, 0.15f, "gave up");
        break;
    }
    case ARK_TAC_SURPRISE: {
        f32 step;
        t->surpriseTicks += dt;
        if (reacting(c) || (c->numarghs > 0 && t->arghs != c->numarghs)) { enterCombat(c, t, "hit while startled"); break; }
        step = turnToward(c, bx, bz, TURN_SURPRISE * dt) / (f32)dt * DEG;
        if (step > t->maxTurnSurprise) t->maxTurnSurprise = step;
        if (t->stT >= t->surpriseLen) {
            if (c->actiontype == ACT_SURPRISED) stand(c);
            noteSeen(t);
            enterCombat(c, t, "startle over");
        }
        break;
    }
    case ARK_TAC_COMBAT: {
        s32 a, b;
        if (t->perT >= 3) {
            t->perT = 0;
            a = lineToBond(c, 0);
            b = a ? lineToBond(c, 1) : 0;
            if (a) noteSeen(t); else t->seeNow = 0;
            t->blockKind = !a ? 1 : (!b ? 2 : 0);
        }
        if (!t->seeNow) t->lostT += dt;
        t->blockedT = (t->blockKind && t->lostT < LOST_SEARCH) ? t->blockedT + dt : 0;
        if (t->act != ARK_TACT_NONE) { tickAct(c, t, dt); break; }
        if (reacting(c) || c->actiontype == ACT_ANIM) break;
        if (t->reloadPending) startReload(c, t);
        else if (t->supp >= SUPP_DUCK && t->duckCd <= 0) startDuck(c, t);
        else if (t->lostT > LOST_SEARCH) enterSearch(c, t, ARK_CALL_MOVE, "lost sight");
        else if (t->blockedT > BLOCK_STEP && t->stepCd <= 0) { startSidestep(c, t); t->blockedT = 0; }
        else if (t->spreadCd <= 0 && t->seeNow) trySpread(c, t, slotOf(c));
        break;
    }
    case ARK_TAC_SEARCH:
        if (t->perT >= 4) { perceive(c, t, t->perT); t->perT = 0; if (t->st != ARK_TAC_SEARCH) break; }
        if (reacting(c)) break;
        if (!t->look && (distTo(c, t->lkx, t->lkz) < 30.0f || (t->stT > 30 && !moving(c)))) {
            stand(c); chrlvActorLookFlustered(c); t->look = 1; t->lookT = 0;
        }
        if (t->look && (t->lookT += dt) > SEARCH_LOOK) { enterIdle(c, t, ARK_CALL_LOST, 0.45f, "search over"); break; }
        if (t->stT > SEARCH_MAX) enterIdle(c, t, ARK_CALL_LOST, 0.45f, "search timed out");
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------ engine hooks */
void arkTacTestMagLeft(ChrRecord *c, s32 left)
{
    Tac *t = tacOf(c);
    if (!t) return;
    if (!t->magMax) { s32 lo, hi, mag; t->magMax = gunClass(chrItem(c), &lo, &hi, &mag) ? mag : 30; }
    t->magN = t->magMax - left; if (t->magN < 0) t->magN = 0;
}
s32 portArkTacSeeGate(ChrRecord *c, s32 stock)
{
    Tac *t;
    if (G.rawBypass || !(t = tacOf(c)) || dying(c)) return stock;
    if (t->st == ARK_TAC_COMBAT) return stock;
    return 0;   /* unaware / suspicious / startled / searching: only the layer's own perception sees Bond */
}
s32 portArkTacHeard(ChrRecord *c, f32 noise, f32 distW, f32 radiusW)
{
    Tac *t = tacOf(c);
    f32 bx, by, bz, d, j;
    (void)noise;
    if (!t || dying(c) || !haveBond()) return 0;
    if (distW >= radiusW) return 1;   /* out of earshot: nothing (as stock) */
    bondFeet(&bx, &by, &bz);
    if (t->st == ARK_TAC_COMBAT || t->st == ARK_TAC_SURPRISE) { if (!t->seeNow) { t->lkx = bx; t->lky = by; t->lkz = bz; t->hasLk = 1; } return 0; }
    if (!playerSilenced() && distW < 0.6f * radiusW) {
        G.st.hearLoud++;
        chrlvAlertGuardToPlayerPosition(c);
        t->lkx = bx; t->lky = by; t->lkz = bz; t->hasLk = 1; t->aware = 0.8f;
        if (t->st != ARK_TAC_SEARCH) { t->hasLk = 1; enterSearch(c, t, ARK_CALL_MOVE, "a loud shot nearby"); }
        else if (plotTo(c, bx, by, bz, SPEED_RUN)) { t->look = 0; t->stT = 0; }
        return 1;
    }
    if (t->st == ARK_TAC_SUSP && t->stT < 60) return 1;   /* a fresh suspicion: one spot, not a new jitter every field */
    G.st.hearQuiet++;
    d = distBond(c);
    j = d * 0.25f; if (j > 100.0f) j = 100.0f;
    bx += ((f32)(randomGetNext() % 2001) / 1000.0f - 1.0f) * j;
    bz += ((f32)(randomGetNext() % 2001) / 1000.0f - 1.0f) * j;
    if (t->st == ARK_TAC_IDLE || t->st == ARK_TAC_SUSP) enterSusp(c, t, bx, by, bz, playerSilenced() ? "a silenced shot" : "a distant shot");
    return 1;
}
s32 portArkTacHoldFire(ChrRecord *c, s32 hand)
{
    Tac *t = tacOf(c);
    (void)hand;
    if (!t || dying(c)) return 0;
    switch (t->st) {
    case ARK_TAC_IDLE: return 0;   /* flips to combat next tick (stock attack) */
    case ARK_TAC_COMBAT:
        if (t->act != ARK_TACT_NONE) { G.st.roundsHeldAct++; return 1; }
        if (!t->seeNow || t->blockKind) { G.st.roundsHeldLine++; return 1; }
        if (t->pauseT > 0) { G.st.roundsHeldBurst++; return 1; }
        return 0;
    case ARK_TAC_SURPRISE: G.st.roundsHeldSurprise++; return 1;
    default: G.st.roundsHeldAct++; return 1;
    }
}
void portArkTacRound(ChrRecord *c, s32 hand, s32 fired)
{
    Tac *t = tacOf(c);
    s32 now = g_GlobalTimer;
    (void)hand;
    if (!t || !fired) return;
    t->rounds++; G.st.rounds++;
    if (t->st == ARK_TAC_SURPRISE) t->roundsSurprise++;
    if (t->blockKind || !t->seeNow) { t->roundsBlocked++; G.st.roundsBlockedFired++; }
    if (t->lastRoundT && now - t->lastRoundT > 40) t->burstN = 0;   /* a natural gap ended the burst */
    t->lastRoundT = now;
    if (!t->burstMax) armGun(t, c);
    t->burstN++; t->magN++;
    if (t->burstN > t->maxBurst) t->maxBurst = t->burstN;
    if (t->burstN > G.st.maxBurst) G.st.maxBurst = t->burstN;
    if (t->burstN >= t->burstMax) {
        t->bursts++; G.st.bursts++;
        t->burstN = 0; t->pauseT = rnd(22, 40);
        armGun(t, c);
    }
    if (t->magN >= t->magMax) t->reloadPending = 1;
}
f32 portArkTacAccuracy(ChrRecord *c)
{
    Tac *t = tacOf(c);
    f32 m;
    if (!t || t->st != ARK_TAC_COMBAT) return 1.0f;
    m = 1.0f - 0.6f * t->supp;
    if (t->sinceConfirm < 45) m *= 0.6f;
    return m;
}
s32 portArkTacGoToBond(ChrRecord *c, s32 speed, s32 *ret)
{
    Tac *t = tacOf(c);
    f32 bx, by, bz, d, j;
    if (!t || dying(c) || !haveBond()) return 0;
    if (t->st == ARK_TAC_COMBAT) {
        if (t->seeNow) return 0;
        G.st.lkpRedirects++;
        *ret = plotTo(c, t->lkx, t->lky, t->lkz, speed);
        return 1;
    }
    if (t->st == ARK_TAC_IDLE) {
        if (t->hasLk && g_GlobalTimer - t->lkT < 60 * 30) { G.st.lkpRedirects++; *ret = plotTo(c, t->lkx, t->lky, t->lkz, speed); return 1; }
        bondFeet(&bx, &by, &bz);
        d = distBond(c); j = d * 0.25f; if (j > 100.0f) j = 100.0f;
        bx += ((f32)(randomGetNext() % 2001) / 1000.0f - 1.0f) * j;
        bz += ((f32)(randomGetNext() % 2001) / 1000.0f - 1.0f) * j;
        G.st.lkpRedirects++;
        enterSusp(c, t, bx, by, bz, "sent toward Bond (no sight)");
        *ret = 1;
        return 1;
    }
    *ret = 1;   /* suspicious / searching / startled: the layer walks him */
    return 1;
}
void portArkTacPlayerRound(s32 hand, s32 item)
{
    coord3d o, d, w0, w1, dir;
    f32 l, dist = 0.0f, s = sc();
    s32 room = 0, i;
    (void)item;
    if (!arkTacActive() || !haveBond() || !G.st.enrolled) return;
    G.st.playerRounds++;
    bullet_path_from_screen_center(&o, &d, hand & 1);
    w0 = o; w1.x = o.x + d.x * 100.0f; w1.y = o.y + d.y * 100.0f; w1.z = o.z + d.z * 100.0f;
    mtx4TransformVecInPlace(currentPlayerGetViewToWorldMtxf(), &w0);
    mtx4TransformVecInPlace(currentPlayerGetViewToWorldMtxf(), &w1);
    dir.x = w1.x - w0.x; dir.y = w1.y - w0.y; dir.z = w1.z - w0.z;
    l = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (l < 1e-6f) return;
    dir.x /= l; dir.y /= l; dir.z /= l;
    if (!portCav15BgRay(&w0, &dir, 6000.0f * s, &dist, &room)) dist = 6000.0f * s;
    for (i = 0; i < g_NumChrSlots && i < TSLOTS; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        Tac *t = &G.t[i];
        f32 px, py, pz, k, qx, qy, qz, m, ex, ey, ez, mi;
        if (!t->used || t->num != c->chrnum || dying(c) || !arkAiIsTac(c)) continue;
        px = c->prop->pos.x - w0.x; py = c->prop->pos.y + 12.0f * s - w0.y; pz = c->prop->pos.z - w0.z;
        k = px * dir.x + py * dir.y + pz * dir.z;
        if (k < 0.0f || k > dist + NEAR_RAY * s) continue;
        qx = px - dir.x * k; qy = py - dir.y * k; qz = pz - dir.z * k;
        m = sqrtf(qx * qx + qy * qy + qz * qz) / s;
        ex = w0.x + dir.x * dist - c->prop->pos.x; ey = w0.y + dir.y * dist - c->prop->pos.y; ez = w0.z + dir.z * dist - c->prop->pos.z;
        mi = sqrtf(ex * ex + ey * ey + ez * ez) / s;
        if (m < NEAR_RAY) { t->supp += 0.30f; G.st.nearMissRay++; }
        else if (mi < NEAR_IMPACT) { t->supp += 0.20f; G.st.impactsNear++; }
        else continue;
        if (t->supp > 1.0f) t->supp = 1.0f;
        if (t->st == ARK_TAC_IDLE || t->st == ARK_TAC_SUSP) {   /* a round cracking past: he knows something is up */
            f32 bx, by, bz; bondFeet(&bx, &by, &bz);
            t->aware += 0.5f;
            enterSusp(c, t, bx, by, bz, "a round past him");
        }
    }
}

/* ------------------------------------------------------------------ enrolment / pause */
static s32 roleChr(const ChrRecord *c)
{
    s32 r;
    for (r = 0; r < FACEND_ROLE_COUNT; r++) if (facend_role_chr((FacendRole)r) == c) return 1;
    return 0;
}
static s32 eligible(ChrRecord *c, s32 i)
{
    s32 lo, hi, mag, z;
    if (dying(c) || !c->prop->stan) return 0;
    if (G.firstNum[i] != c->chrnum || !G.firstSeen[i]) { G.firstNum[i] = c->chrnum; G.firstSeen[i] = g_GlobalTimer; return 0; }
    if (g_GlobalTimer - G.firstSeen[i] < 60) return 0;   /* a fresh spawn: the scenes claim theirs first */
    if (c->chrflags & CHRFLAG_CAN_SHOOT_CHRS) return 0;
    if (!bodyOk(c->bodynum)) return 0;
    if (!gunClass(chrItem(c), &lo, &hi, &mag)) return 0;
    if (arkAiMode(c) != ARK_AI_STOCK) return 0;
    z = zoneOf(c);
    if (z < 1 || z > 3 || finaleOwnsZone(z)) return 0;
    if (roleChr(c)) return 0;
    return 1;
}
static void releaseOne(ChrRecord *c, Tac *t, const char *why)
{
    if (!dying(c) && t->used) {
        if (t->st == ARK_TAC_SUSP || t->st == ARK_TAC_SEARCH || t->st == ARK_TAC_SURPRISE || t->act != ARK_TACT_NONE) {
            if (!reacting(c)) stand(c);
            restorePatrol(c, t);
        }
    }
    memset(t, 0, sizeof *t);
    arkAiTacRelease(c, why);
    G.st.releases++;
}
static void releaseAll(const char *why)
{
    s32 i, n = 0;
    for (i = 0; g_ChrSlots && i < g_NumChrSlots && i < TSLOTS; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        if (!arkAiIsTac(c)) { G.t[i].used = 0; continue; }
        releaseOne(c, &G.t[i], why); n++;
    }
    if (n) { G.st.pauses++; printf(TAC ": %d soldiers back to the original N64 AI (%s)\n", n, why); }
    G.st.enrolled = 0;
}
void portArkTacFrame(void)
{
    s32 i, n = 0;
    G.frameN++;
    G.st.active = arkTacActive();
    if (!arkAiOn()) return;
    if (!arkTacCombatOn()) { releaseAll("ark_combat_ai 0"); return; }
    if (!G.st.active) { releaseAll("the Facility finale runs"); return; }
    for (i = 0; g_ChrSlots && i < g_NumChrSlots && i < TSLOTS; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        if (arkAiIsTac(c)) {
            if (dying(c)) { n++; continue; }
            if (finaleOwnsZone(zoneOf(c))) { releaseOne(c, &G.t[i], "the finale owns this zone"); continue; }
            n++;
            continue;
        }
        if (G.t[i].used && G.t[i].num == c->chrnum) memset(&G.t[i], 0, sizeof G.t[i]);   /* a scene took him */
        if ((G.frameN + i) % 15) continue;
        if (eligible(c, i) && arkAiTacEnroll(c)) {
            Tac *t = tacOf(c);
            if (t) { t->arghs = c->numarghs; armGun(t, c); t->lastT = g_GlobalTimer; }
            G.st.enrolTotal++; n++;
        }
    }
    G.st.enrolled = n;
    if (n > G.st.enrolledMax) G.st.enrolledMax = n;
}
void portArkTacForget(s32 slot)
{
    if (slot >= 0 && slot < TSLOTS) memset(&G.t[slot], 0, sizeof G.t[slot]);
}
void portArkTacReset(void)
{
    s32 c = G.combat, d = G.debug, ec = G.envCombat, ed = G.envDebug;
    memset(&G, 0, sizeof G);
    G.combat = c; G.debug = d; G.envCombat = ec; G.envDebug = ed;
}

/* ------------------------------------------------------------------ info */
s32 arkTacChrInfo(const ChrRecord *c, ArkTacChrInfo *o)
{
    Tac *t;
    if (!o) return 0;
    memset(o, 0, sizeof *o);
    if (!(t = tacOf(c))) return 0;
    o->tac = 1; o->st = t->st; o->act = t->act; o->zone = zoneOf(c);
    o->aware = t->aware; o->supp = t->supp; o->lkx = t->lkx; o->lky = t->lky; o->lkz = t->lkz; o->hasLk = t->hasLk;
    o->lostT = t->lostT; o->seeNow = t->seeNow; o->blockKind = t->blockKind; o->sx = t->sx; o->sz = t->sz;
    o->burstN = t->burstN; o->burstMax = t->burstMax; o->magN = t->magN; o->magMax = t->magMax; o->pauseT = t->pauseT;
    o->rounds = t->rounds; o->roundsBlocked = t->roundsBlocked; o->roundsSurprise = t->roundsSurprise; o->bursts = t->bursts;
    o->maxBurst = t->maxBurst; o->reloads = t->reloads; o->ducks = t->ducks; o->spreads = t->spreads; o->sidesteps = t->sidesteps;
    o->searches = t->searches; o->susps = t->susps; o->confirms = t->confirms; o->surprises = t->surprises;
    o->maxTurnSurprise = t->maxTurnSurprise; o->surpriseTicks = t->surpriseTicks;
    o->gx = t->gx; o->gz = t->gz; o->goalOn = t->goalOn; o->stT = t->stT;
    return 1;
}
void arkTacInfo(ArkTacInfo *o) { if (o) { *o = G.st; o->active = arkTacActive(); } }

/* ------------------------------------------------------------------ the debug overlay (#54) */
static const char *dispState(const ChrRecord *c, const Tac *t)
{
    if (!t) {
        ArkAiMode m = arkAiMode(c);
        return m == ARK_AI_DIRECTOR ? "DIRECT" : m == ARK_AI_COMPANION ? "COMPAN" : m == ARK_AI_COMBAT ? "SCENE" : "STOCK";
    }
    if (t->st == ARK_TAC_COMBAT) {
        if (t->act == ARK_TACT_RELOAD) return "RELOAD";
        if (t->act == ARK_TACT_DUCK || t->supp >= 0.4f) return "SUPP";
    }
    return kState[t->st];
}
Gfx *portArkTacDebugHud(Gfx *gdl)
{
    s32 idx[8], n = 0, i, k, x, y, w, h;
    f32 dd[8];
    char line[96];
    if (!arkTacDebugOn() || !arkAiOn() || !haveBond() || !g_ChrSlots || g_CurrentPlayer->pausing_flag || g_CurrentPlayer->mpmenuon) return gdl;
    for (i = 0; i < g_NumChrSlots && i < TSLOTS; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        f32 d;
        if (dying(c) || c->chrnum < 0) continue;
        d = distBond(c);
        if (d > 1500.0f) continue;
        for (k = n; k > 0 && dd[k - 1] > d; k--) if (k < 8) { dd[k] = dd[k - 1]; idx[k] = idx[k - 1]; }
        if (k < 8) { dd[k] = d; idx[k] = i; if (n < 8) n++; }
    }
    gdl = microcode_constructor(gdl);
    portTextScale(0.75f);
    x = viGetViewLeft() + 14; y = viGetViewTop() + 40;
    snprintf(line, sizeof line, "AI %s  tac %d", arkTacCombatOn() ? (arkTacActive() ? "COMBAT" : "PAUSED") : "STOCK", G.st.enrolled);
    textMeasure(&h, &w, line, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    gdl = textRender(gdl, &x, &y, line, ptrFontZurichBoldChars, ptrFontZurichBold, 0xffff00ff, viGetX(), viGetY(), 0, 0);
    for (k = 0; k < n; k++) {
        ChrRecord *c = &g_ChrSlots[idx[k]];
        Tac *t = (G.t[idx[k]].used && G.t[idx[k]].num == c->chrnum && arkAiIsTac(c)) ? &G.t[idx[k]] : NULL;
        const char *tg = "-";
        u32 col = 0xc0c0c0ff;
        if (t) {
            tg = t->st == ARK_TAC_COMBAT ? (t->seeNow ? "Bond" : "LKP") : t->st == ARK_TAC_SEARCH ? "LKP" : t->st == ARK_TAC_SUSP ? "noise" : t->st == ARK_TAC_SURPRISE ? "Bond" : "-";
            col = t->st == ARK_TAC_COMBAT ? 0xff4040ff : t->st == ARK_TAC_IDLE ? 0x80ff80ff : 0xffb040ff;
            snprintf(line, sizeof line, "%03x %-6s a%.2f s%.2f %s %.0f", (u32)(u16)c->chrnum, dispState(c, t), t->aware, t->supp, tg, dd[k]);
        } else snprintf(line, sizeof line, "%03x %-6s %.0f", (u32)(u16)c->chrnum, dispState(c, NULL), dd[k]);
        x = viGetViewLeft() + 14; y = viGetViewTop() + 40 + (k + 1) * 11;
        gdl = textRender(gdl, &x, &y, line, ptrFontZurichBoldChars, ptrFontZurichBold, col, viGetX(), viGetY(), 0, 0);
    }
    portTextScale(1.0f);
    gdl = combiner_bayer_lod_perspective(gdl);
    G.st.hudFrames++; G.st.hudRows += n;
    if (n > G.st.hudRowsMax) G.st.hudRowsMax = n;
    (void)w; (void)h;
    return gdl;
}
