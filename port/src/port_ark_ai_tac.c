#include <stdlib.h>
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
#include "port_ark_ai_env.h"
#include "port_ark_finale_sm.h"
#include "port_animext.h"
#include "game/lv.h"

extern f32 get_room_data_float2(void);
extern s32 g_GlobalTimer;
extern s32 g_ClockTimer;
extern ChrRecord *g_ChrSlots;
extern s32 g_NumChrSlots;
extern PropRecord *g_ActivePropsHead;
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
extern s32 portCav15Line3D(ChrRecord *self, PropRecord *bond, s32 mode);
extern s32 portCav15Line3DAt(ChrRecord *self, PropRecord *bond, s32 mode, f32 dyWorld);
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
#define NEAR_RAY         45.0f    /* Bond's round passing a guard closer than this: a near miss (M2: the crack / whiz of a round within ~half a metre) */
#define NEAR_IMPACT      40.0f
#define LOUD_HEAR_X      3.0f     /* M2: earshot of an unsilenced shot = stock radius x this (the inner half: he knows where) */
#define COMRADE_FIRE_R   450.0f   /* M2: guards this close hear a comrade's burst */
#define RELOAD_SPEED     0.9f     /* the 84-frame reload clip (stock clip speed 0.5) */
#define DUCK_SPEED       0.8f     /* the 50-frame duck / flinch clip */
/* ---- M2 ---- */
#define COOL_TIME        1500     /* ALERT_COOLING: 25 s sharp after a search / a serious stimulus */
#define COOL_T           0.6f     /* ... sees Bond this much sooner */
#define SECURE_HOLD      420      /* a warned guard covers the way in this long */
#define SECURE_SHORT     240.0f   /* ... from this far short of the alarm spot */
#define TOUCH_R          45.0f    /* body contact (auth): he feels Bond even if the eye line clips */
#define FOCUS_DEG        20.0f    /* straight ahead: quick */
#define PERIPH_CAP       0.95f    /* the corner of his eye alone never confirms: SUSP, he turns first */
#define STEP_RUN_V 1.3f     /* Bond auth per tick: a run (heard) */
#define IMPACT_NOTICE    90.0f    /* one of Bond's impacts this close: a flinch */
#define BODY_RANGE       600.0f
#define COMRADE_RANGE    700.0f
#define WARN_NEAR        600.0f   /* "Man down!" reaches the guards this close */
#define RADIO_RANGE      1000.0f  /* room to room */
#define GLASS_R          600.0f
#define CAMERA_R         700.0f
#define BOOM_R           1500.0f
#define TRACE_R          450.0f
#define DOOR_R           320.0f
#define EYE_UP           38.0f    /* pelvis -> eyes */
/* ---- M3 ---- */
#define M3_WOUND         0.5f     /* damage share: he falls back (once) */
#define M3_RETREAT_MIN   150.0f
#define M3_EVADE_R       55.0f    /* Bond this close in a fight: out of his reach */
#define M3_PUSH_FAR      260.0f   /* an SMG farther than this from Bond in view pushes up ... */
#define M3_PUSH_TO       170.0f   /* ... to about this */
#define M3_RIFLE_NEAR    110.0f   /* a rifle closer than this backs off */
#define M3_HIGH          90.0f    /* feet this far above Bond's: a high post (tower / gallery) */
#define M3_FLANK_DEG     65.0f
#define M3_GRENADE_R     220.0f
#define M3_MINE_R        150.0f
#define M3_FLEE_TO       230.0f
#define M3_HAZ_R         70.0f
#define M3_BLIND_SUPP    0.45f
#define M3_PURSUE        220.0f

typedef struct {
    s16 num; u8 used, st, act, look, walk, reloadPending, surprisedFrom, kneelAct;
    s32 lastT, stT, actT, lookT, perT, lostT, blockedT, sinceConfirm, lkT;
    f32 aware, supp, lkx, lky, lkz, sx, sy, sz, gx, gz; s32 hasLk, seeNow, blockKind, goalOn;
    s32 burstN, burstMax, magN, magMax, pauseT, lastRoundT;
    s32 stepCd, duckCd, spreadCd, ownAtkT, backT, comFireT, atkStallT, srProgT, doorN; u32 doorMask; f32 srPx, srPz, actD0;
    s32 arghs, nearFlagLast;
    struct patrol_path *path;
    s32 surpriseLen;
    /* stats */
    s32 rounds, roundsBlocked, roundsSurprise, bursts, maxBurst, reloads, ducks, spreads, sidesteps, searches, susps, confirms, surprises;
    f32 maxTurnSurprise; s32 surpriseTicks;
    /* M2 */
    s32 stimKind, stimPrio, evSeen, flinch, flinchT, coolT, cover, coverT, secT, smokeT, envT, bodyT, stepT, extT, turnFast, senseT, engageT;
    f32 cx, cz, lkvx, lkvz, lastTsee;
    s32 flinches, secures, roundsSmoke, bodies, alarms, periph, posture, partial, sightClear, fireClear;
    /* M3 */
    s32 doorT, doorRef, doorChecks, doorCloses, m3Moves, m3Last, m3Cover, retreated, pursued, evadeT, pushT, rangeT, flankT, flushT, threatT, hazT, holdT, ownT, m3Retry, highT, highNoRoute, sentToBond, backTurned, combatT0, burstRow, testCls, afterAct;
    f32 cfx, cfz, thx, thz;
    /* M4 */
    f32 m4Px, m4Pz; s32 m4Moves, m4Last, m4Retry, flankCd, flanks, cfT, cfAsked, cfGiven, cfRounds, markCd, pickCd, pickups, trackT, relayGen, marksRecv, backupRecv;
    s32 idleAct, idleT, idleLen, idleCd, idlePh, chatWith, chats, routines, yawT;
    f32 baseYaw, lookYaw, lastYaw, pkx, pkz;
} Tac;

static struct {
    s32 combat, debug;      /* -1 unknown */
    s32 envCombat, envDebug;
    Tac t[TSLOTS];
    s32 firstSeen[TSLOTS]; s16 firstNum[TSLOTS];
    ArkTacInfo st;
    s32 lastCallT, callT[ARK_CALL_N];
    s32 frameN, rawBypass, paused;
    s16 bodyNum[TSLOTS]; s32 radioT;
} G = { .combat = -1, .debug = -1, .envCombat = -2, .envDebug = -2 };

static s32 m3Blind(const Tac *t);
static s32 isHazardObj(s32 obj);
static const char *const kState[] = { "IDLE", "SUSP", "ALERT", "COMBAT", "ALERT", "COOLING", "SECURE" };
static const char *const kCall[ARK_CALL_N] = { "Contact!", "What was that?", "Reloading!", "Taking fire!", "Moving up!",
    "Flanking left!", "Flanking right!", "Lost him!", "Must have been nothing.", "There he is!",
    "Man down!", "He's under fire!", "Did you hear that glass?", "The camera's gone dead!", "Who left this door open?",
    "Footsteps!", "Where did that come from?", "Someone's been shooting here.", "Explosion! Check it out!",
    "Intruder! He's heading your way!", "Covering the door!", "I can't see him!", "Stay sharp.", "He's behind the glass!",
    "Cover me, reloading!", "I'm hit! Falling back!", "Grenade! Take cover!", "Mine! Stay back!", "He's flanking us!", "Pushing up!",
    "Fire in the hole!", "Holding the high ground!", "Get away from those barrels!", "He's running - after him!", "Checking the door.", "Taking the high ground!",
    "I've got you covered!", "Flank him!", "Need backup here!", "Sound the alarm!", "Alarm's on - all units!", "They got the officer!", "I'm taking command - regroup!",
    "Nothing here - check the next area!", "Eyes on him - marking his position!", "Got a weapon!", "Grenade out!", "Guards! Intruder!", "I've lost my gun!" };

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
static s32 s_tacDbg = -1;   /* GE_ARK_TACDBG=1: search / flight diagnostics */
static s32 tacDbgOn(void) { if (s_tacDbg < 0) { const char *e = getenv("GE_ARK_TACDBG"); s_tacDbg = e && e[0] == '1'; } return s_tacDbg; }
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
        t->used = 1; t->num = c->chrnum; t->burstMax = 0; t->smokeT = -100000; t->bodyT = -100000;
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
    if (p != FACEND_PHASE_IDLE && zone == 2 && !facend_auto_armed()) return 1;   /* the film finale owns the Facility from ark_finale on (package 1 .. the escape) */
    if (p >= FACEND_PHASE_SEAL_AND_SPRINT && zone == 2) return 1;   /* GM-28 #11: normal play keeps the Facility AI until the seal */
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
/* the line from the chr's eyes to Bond's: 1 = clear.
 * mode 0 (sight): walls / objects / doors - glass panes and AI-see-through grates do NOT block (M2 #26)
 * mode 1: chrs only
 * mode 2 (fire): walls / objects / doors / glass / grates - a round only goes where nothing is in the way
 * hmul: the height of the line (1 = eyes; < 1 = lower, the partial-cover test) */
static s32 lineToBondH(ChrRecord *c, s32 mode, f32 hmul)
{
    StandTile *st = c->prop->stan;
    PropRecord *bp = g_CurrentPlayer->prop;
    f32 h = (c->chrheight - 20.0f) * hmul;
    s32 ok, types = mode == 1 ? CDTYPE_CHRS : mode == 2 ? (CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER) : (CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_AIOPAQUE);
    if (!st || !bp->stan) return 0;
    if (mode != 1 && st == bp->stan) return 1;
    chrSetMoving(c, 0);
    bondviewUpdateGuardTankFlagsRelated(g_CurrentPlayer->prop, 0);
    ok = stanTestLineUnobstructed(&st, c->prop->pos.x, c->prop->pos.z, bp->pos.x, bp->pos.z, types, h, h, 0.0f, 1.0f) != 0;
    if (mode != 1) ok = ok && st == bp->stan;
    bondviewUpdateGuardTankFlagsRelated(g_CurrentPlayer->prop, 1);
    chrSetMoving(c, 1);
    return ok;
}
/* GM-27 fix (Rudi t961u-t963u): sight and fire go along the project's real 3D line (port_caverns15.c, the v17 3D sight:
 * eyes -> Bond's eyes / chest through the rooms, BG ray, props) - towers, stairs, galleries, slopes. The floor-tile line
 * (lineToBondH) is only the fallback where the 3D line cannot be traced. */
static s32 lineToBond(ChrRecord *c, s32 mode)
{
    if (mode != 1) {
        s32 r = portCav15Line3D(c, g_CurrentPlayer->prop, mode == 2 ? 2 : 1);
        if (r == 1) { G.st.line3d[1]++; return 1; }
        {   /* body contact (t962u point-blank ghosting): within TOUCH_R on his level he sees / hits Bond whatever the eye line
             * says - at 10-20 auth the 3D ray starts in the wall / door frame he brushes or inside Bond's own collision
             * (C15_BG / NOTREACHED), or is untraceable and the floor-tile fallback misses (before: only r == 0 was rescued) */
            f32 ax, ay, az, bx, by, bz;
            authOf(c, &ax, &ay, &az); bondFeet(&bx, &by, &bz);
            if (sqrtf((bx - ax) * (bx - ax) + (bz - az) * (bz - az)) < TOUCH_R && fabsf(by - (ay - 22.0f)) < 50.0f) { G.st.line3d[1]++; return 1; }
        }
        if (r == 0) { G.st.line3d[0]++; return 0; }
        G.st.line3d[2]++;
    }
    return lineToBondH(c, mode, 1.0f);
}
/* a body (another chr) on the line from his eyes to Bond's - the line of fire is not free because of a comrade */
static ChrRecord *s_lineMate; static f32 s_lineMateK, s_lineMateL;
static s32 comradeOnLine(ChrRecord *c)
{
    f32 ax, ay, az, bx, by, bz, dx, dy, dz, l, s = sc();
    s32 i;
    authOf(c, &ax, &ay, &az); ay += EYE_UP;
    bondFeet(&bx, &by, &bz); by = g_CurrentPlayer->prop->pos.y / s;
    dx = bx - ax; dy = by - ay; dz = bz - az; l = sqrtf(dx * dx + dy * dy + dz * dz);
    if (l < 1.0f) return 0;
    dx /= l; dy /= l; dz /= l;
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *o = &g_ChrSlots[i];
        f32 px, py, pz, k, qx, qy, qz;
        if (o == c || !o->model || !o->prop || dying(o) || (o->hidden & CHRHIDDEN_REMOVE) || o->chrnum < 0) continue;
        px = o->prop->pos.x / s - ax; py = o->prop->pos.y / s + 10.0f - ay; pz = o->prop->pos.z / s - az;
        k = px * dx + py * dy + pz * dz;
        if (k < 10.0f || k > l - 10.0f) continue;
        {   /* he must be nearer to Bond than the shooter (floor distance): two men side by side at point blank each saw the other "on the line" (eye vs feet heights) and side-stepped each other for seconds - m3s16 dam noise */
            f32 ox = o->prop->pos.x / s - bx, oz = o->prop->pos.z / s - bz, cx = ax - bx, cz = az - bz;
            if (ox * ox + oz * oz >= (sqrtf(cx * cx + cz * cz) - 10.0f) * (sqrtf(cx * cx + cz * cz) - 10.0f) && sqrtf(cx * cx + cz * cz) > 10.0f) continue;
        }
        qx = px - dx * k; qy = (py - dy * k) * 0.5f; qz = pz - dz * k;   /* a body is tall: vertical misses count half */
        if (qx * qx + qy * qy + qz * qz < 22.0f * 22.0f) { s_lineMate = o; s_lineMateK = k; s_lineMateL = l; return 1; }
    }
    return 0;
}
/* only head and shoulders show: the eye line is clear, the line to his waist is not (3D; floor line as the fallback) */
static s32 partialCover(ChrRecord *c)
{
    f32 dy = (g_CurrentPlayer->prop->pos.y - g_CurrentPlayer->field_70) * 0.55f;
    s32 r = portCav15Line3DAt(c, g_CurrentPlayer->prop, 1, dy);
    if (r >= 0) return r == 0;
    return !lineToBondH(c, 0, 0.45f);
}
static void eyeOf(const ChrRecord *c, f32 *x, f32 *y, f32 *z) { authOf(c, x, y, z); *y += EYE_UP; }
static f32 bondEyeY(void) { return g_CurrentPlayer->prop->pos.y / sc(); }
/* a smoke cloud between his eyes and Bond's (M2 #29) */
static s32 smokeToBond(ChrRecord *c)
{
    f32 ax, ay, az, bx, by, bz;
    eyeOf(c, &ax, &ay, &az); bondFeet(&bx, &by, &bz);
    return arkEnvSmokeBlocks(ax, ay, az, bx, bondEyeY(), bz);
}
/* his eyes -> a point (auth): no wall (BG ray) and no closed door on the floor line; 1 = he can see it */
static s32 seePoint(ChrRecord *c, f32 x, f32 y, f32 z)
{
    f32 ax, ay, az, s = sc(), l, dist = 0.0f, fy = 0.0f;
    coord3d o, d, q;
    s32 room = 0;
    StandTile *st, *dt;
    eyeOf(c, &ax, &ay, &az);
    d.x = (x - ax) * s; d.y = (y + 8.0f - ay) * s; d.z = (z - az) * s;
    l = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
    if (l < 1e-3f) return 1;
    d.x /= l; d.y /= l; d.z /= l;
    o.x = ax * s; o.y = ay * s; o.z = az * s;
    if (portCav15BgRay(&o, &d, l, &dist, &room) && dist < l - 15.0f * s) return 0;
    q.x = x * s; q.y = (y + 30.0f) * s; q.z = z * s;
    st = c->prop->stan;
    dt = stanFindTileBelowPos(&q, NULL, &fy);
    if (!st || !dt || st == dt) return 1;   /* a point on a wall / no floor under it: the ray decides */
    chrSetMoving(c, 0);
    l = stanTestLineUnobstructed(&st, c->prop->pos.x, c->prop->pos.z, q.x, q.z, CDTYPE_DOORS, c->chrheight - 20.0f, c->chrheight - 20.0f, 0.0f, 1.0f) != 0 ? 1.0f : 0.0f;
    chrSetMoving(c, 1);
    return l > 0.5f;
}
/* M2 #28: what Bond carries changes how fast he is noticed (T multiplier) */
static s32 s_testWeapon = -1;   /* tests: the weapon Bond is seen with (-1 = the one in hand) */
static s32 s_testQuiet;          /* tests: no alarm waves (a check of one soldier's own reaction) */
static f32 bondWeaponT(void)
{
    switch (s_testWeapon >= 0 ? s_testWeapon : getCurrentPlayerWeaponId(GUNRIGHT)) {
    case ITEM_ROCKETLAUNCH: case ITEM_GRENADELAUNCH: case ITEM_SNIPERRIFLE: case ITEM_AUTOSHOT: case ITEM_SHOTGUN: case ITEM_LASER: case ITEM_GOLDENGUN:
        return 0.65f;
    case ITEM_AK47: case ITEM_M16: case ITEM_FNP90: case ITEM_SPECTRE: case ITEM_UZI: case ITEM_MP5K: case ITEM_SKORPION:
        return 0.85f;
    case ITEM_WPPKSIL: case ITEM_MP5KSIL: return 1.1f;
    case ITEM_UNARMED: case ITEM_FIST: case ITEM_KNIFE: case ITEM_THROWKNIFE: case ITEM_WATCHLASER: case ITEM_DOORDECODER: case ITEM_BOMBCASE: case ITEM_PITONGUN:
        return 1.3f;
    default: return 1.0f;
    }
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
    snprintf(buf, sizeof buf, "%s: %s\n", k == ARK_CALL_SCI ? "Scientist" : "Soldier", kCall[k]);
    hudmsgBottomShow(buf);
    printf(TAC ": chr 0x%x calls \"%s\" (%.0f auth)\n", (u32)(u16)c->chrnum, kCall[k], d);
}

/* ------------------------------------------------------------------ state changes */
static s32 calm(const Tac *t);
static s32 m3High(ChrRecord *c, f32 yFeet);
static s32 m3Run(ChrRecord *c, f32 x, f32 z);
static void broadcast(ChrRecord *c, Tac *t, f32 x, f32 y, f32 z, s32 kind, const char *why);
static void setSt(ChrRecord *c, Tac *t, s32 st, const char *why)
{
    if (t->st == st) return;
    if (G.st.trans[st] < 0x7fffffff) G.st.trans[st]++;
    printf(TAC ": chr 0x%x %s -> %s (%s)\n", (u32)(u16)c->chrnum, kState[t->st], kState[st], why);
    if (st == ARK_TAC_COMBAT) t->combatT0 = g_GlobalTimer;   /* this fight started now (M3: role moves after his first round in it) */
    t->idleAct = 0;   /* M4: a routine look / pause / a chat ends with any change of state */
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
    if (!calm(t) && t->st != ARK_TAC_SUSP) return;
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
    if (arkTacM3On() && m3High(c, t->lky) && !reacting(c)) {   /* M3 #11 #47: from a high post he watches the spot, no run down */
        chrStopFiring(c); stand(c); t->cover = 2; t->coverT = 0;
        printf(TAC ": chr 0x%x on a high post - watches the spot from up there\n", (u32)(u16)c->chrnum);
        return;
    }
    if (!reacting(c)) {
        chrStopFiring(c);
        if (distTo(c, t->lkx, t->lkz) > 25.0f && plotTo(c, t->lkx, t->lky, t->lkz, SPEED_RUN)) { t->goalOn = 1; t->gx = t->lkx; t->gz = t->lkz; }
        else stand(c);
    }
}
static void noteSeen(Tac *t)
{
    bondFeet(&t->lkx, &t->lky, &t->lkz); t->hasLk = 1; t->lkT = g_GlobalTimer; t->lostT = 0; t->seeNow = 1;
    arkEnvBond(NULL, &t->lkvx, &t->lkvz);   /* his course as last seen (M2 #23) */
}
static void confirm(ChrRecord *c, Tac *t, s32 allowSurprise, const char *why)
{
    s32 prev = t->st;
    f32 d = distBond(c);
    noteSeen(t);
    chrlvSetTargetToPlayer(c);
    setSeenBondTimeToNow(c);
    chrlvAlertGuardToPlayerPosition(c);
    t->aware = 1.0f; t->confirms++; t->sinceConfirm = 0; t->pursued = 0;
    if (allowSurprise && (prev == ARK_TAC_IDLE || (prev == ARK_TAC_SUSP && t->stT < 40)) && d < SURPRISE_NEAR && !reacting(c) && c->actiontype != ACT_ANIM) {
        setSt(c, t, ARK_TAC_SURPRISE, why);
        t->surprises++; t->surpriseLen = rnd(20, 30); t->maxTurnSurprise = 0; t->surpriseTicks = 0;
        t->path = NULL;
        chrStopFiring(c);
        chrlvSpotBondAnimationRelated(c, 6.0f);   /* the stock spotting clip from frame 10 */
        c->actiontype = ACT_SURPRISED; c->sleep = 0;
        modelSetAnimEndFrame(c->model, 10.0f + (f32)t->surpriseLen);
        say(c, ARK_CALL_CONTACT);
        broadcast(c, t, t->lkx, t->lky, t->lkz, ARK_EV_RADIO, "contact");
        return;
    }
    enterCombat(c, t, why);
    say(c, prev == ARK_TAC_SEARCH ? ARK_CALL_THERE : ARK_CALL_CONTACT);
    broadcast(c, t, t->lkx, t->lky, t->lkz, ARK_EV_RADIO, "contact");   /* M2 #23 */
}

/* ------------------------------------------------------------------ perception (IDLE / SUSP / SEARCH) */
static s32 calm(const Tac *t) { return t->st == ARK_TAC_IDLE || t->st == ARK_TAC_COOL; }
/* seconds from nothing to a confirmed sighting right now; 0 = he cannot see Bond (M2 #20 #25 #26 #28 #29) */
static f32 seeT(ChrRecord *c, Tac *t, s32 *periph, s32 *posture, s32 *partial)
{
    f32 bx, by, bz, d, off, T, range2, fog2, dw2, v = 0.0f, s = sc();
    s32 cp;
    *periph = *posture = *partial = 0;
    if (!haveBond()) return 0.0f;
    bondFeet(&bx, &by, &bz);
    d = distBond(c);
    off = fabsf(offAngle(c, bx, bz)) * DEG;
    dw2 = (d * s) * (d * s);
    range2 = c->visionrange * c->visionrange * 10000.0f;
    fog2 = fogGetScaledFarFogIntensitySquared();
    if (!bondviewGetVisibleToGuardsFlag() || off > CONE_DEG || dw2 >= range2 || (fog2 > 0.0f && dw2 >= fog2) || !lineToBond(c, 0)) return 0.0f;
    if (smokeToBond(c)) { G.st.smokeLost++; return 0.0f; }
    T = 0.25f + d / 400.0f;
    if (off < FOCUS_DEG) T *= 0.7f;                  /* straight ahead */
    else if (off > SIDE_DEG) { T *= 2.5f; *periph = 1; }   /* the corner of his eye */
    cp = currentPlayerGetCrouchPos();
    if (cp == CROUCH_SQUAT) { T *= 2.2f; *posture = 1; }
    else if (cp == CROUCH_HALF) { T *= 1.5f; *posture = 1; }
    else { arkEnvBond(&v, NULL, NULL); if (v >= STEP_RUN_V) T *= 0.8f; }   /* running upright in the open */
    if (partialCover(c)) { T *= 1.8f; *partial = 1; }                     /* only his head and shoulders show */
    T *= bondWeaponT();
    if (t->idleAct == 3) T *= 1.35f;                 /* M4 #49: chatting with a comrade - a little slower to notice */
    if (t->st == ARK_TAC_COOL) T *= COOL_T;          /* still sharp */
    else if (t->st != ARK_TAC_IDLE) T *= 0.75f;      /* already looking for something */
    return T;
}
static void perceive(ChrRecord *c, Tac *t, s32 dt)
{
    f32 bx, by, bz, d, off, T;
    s32 pe, po, pa;
    if (!haveBond()) return;
    bondFeet(&bx, &by, &bz);
    T = seeT(c, t, &pe, &po, &pa);
    t->lastTsee = T; t->periph = pe; t->posture = po; t->partial = pa;
    if (T > 0.0f) {
        d = distBond(c);
        off = fabsf(offAngle(c, bx, bz)) * DEG;
        G.st.gateSee++;
        if (po) G.st.crouchSeen++;
        if (pa) G.st.partialCover++;
        if ((d < CONFIRM_NEAR && off < SIDE_DEG) || (d < 110.0f && off < FOCUS_DEG + 15.0f && t->st != ARK_TAC_IDLE)) t->aware = 1.0f;   /* right in front of him (t962u) */
        else t->aware += ((f32)dt / 60.0f) / T;
        if (pe && t->aware >= PERIPH_CAP) {   /* he has to turn and look first */
            t->aware = PERIPH_CAP; G.st.periphCapped++;
            if (!calm(t) && !reacting(c) && c->actiontype != ACT_ANIM && c->actiontype != ACT_SIDESTEP && c->actiontype != ACT_JUMPOUT)
                turnToward(c, bx, bz, TURN_SUSP * dt);   /* alerted (hit, in cover, searching): he really turns to the movement at the edge of his view - before, a kneeling / cover pose only turned to the guessed spot and he stayed at 60-90 deg (dam hide: 201 ticks unseen) */
        }
        if (t->st == ARK_TAC_SUSP) { t->sx = bx; t->sy = by; t->sz = bz; }
        if (t->aware >= 1.0f) { confirm(c, t, 1, "saw Bond"); return; }
        if (calm(t) && t->aware >= SUSP_AT) enterSusp(c, t, bx, by, bz, pe ? "something at the edge of his view" : "a glimpse");
    } else if (calm(t)) {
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
static s32 backOff(ChrRecord *c, Tac *t);
s32 portArkTacFireDbg(ChrRecord *c);
static void startSidestep(ChrRecord *c, Tac *t)
{
    f32 ax, ay, az, bx, by, bz, px, pz, l;
    s32 okL, okR;
    authOf(c, &ax, &ay, &az); bondFeet(&bx, &by, &bz);
    px = -(bz - az); pz = bx - ax; l = sqrtf(px * px + pz * pz);
    t->stepCd = t->blockKind == 2 ? STEP_CD / 3 : STEP_CD;   /* a comrade in the line: keep moving until the line is free */
    if (l < 1e-3f) return;
    px /= l; pz /= l;
    okL = arkAiCanStep(c, ax + px * 25.0f, az + pz * 25.0f);
    okR = arkAiCanStep(c, ax - px * 25.0f, az - pz * 25.0f);
    if (!okL && !okR) {   /* no room for the side-step clip (a corridor wall / crates beside him): walk aside, or back off */
        s32 k;
        for (k = 0; k < 4; k++) {
            f32 m = k < 2 ? 45.0f : 25.0f, sx = (k & 1) ? -1.0f : 1.0f, tx = ax + px * m * sx, tz = az + pz * m * sx;
            if (arkAiCanStep(c, tx, tz) && plotTo(c, tx, ay - 22.0f, tz, SPEED_RUN)) {
                t->act = ARK_TACT_SPREAD; t->actT = 0; t->gx = tx; t->gz = tz; t->goalOn = 1;
                t->sidesteps++; G.st.sidesteps++;
                printf(TAC ": chr 0x%x line of fire blocked (%s), no room for a side step - walks %.0f auth aside\n", (u32)(u16)c->chrnum, t->blockKind == 2 ? "a comrade" : "cover", m);
                return;
            }
        }
        if (t->blockKind == 2 && backOff(c, t)) return;
        printf(TAC ": chr 0x%x line of fire blocked (%s) - no room to step aside\n", (u32)(u16)c->chrnum, t->blockKind == 2 ? "a comrade" : "cover");
        return;
    }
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
/* too close to Bond to start an attack: back off along Bond -> him (the spread walk, ends facing Bond) */
static s32 backOff(ChrRecord *c, Tac *t)
{
    f32 ax, ay, az, bx, by, bz, dx, dz, l, tx, tz;
    s32 k;
    authOf(c, &ax, &ay, &az); bondFeet(&bx, &by, &bz);
    dx = ax - bx; dz = az - bz; l = sqrtf(dx * dx + dz * dz);
    if (l < 1.0f) { dx = sinf(getsubroty(c->model) + PI_F); dz = cosf(getsubroty(c->model) + PI_F); l = 1.0f; }
    dx /= l; dz /= l;
    if (t->backT > 0) return 0;   /* backed off a moment ago and still at arm's length (a wall / rail behind him): fire from here */
    for (k = 0; k < 5; k++) {   /* straight back, then 40 and 80 degrees to either side */
        f32 a = k == 0 ? 0.0f : (k == 1 ? 0.7f : (k == 2 ? -0.7f : (k == 3 ? 1.4f : -1.4f))), rx = dx * cosf(a) - dz * sinf(a), rz = dx * sinf(a) + dz * cosf(a);
        tx = bx + rx * 85.0f; tz = bz + rz * 85.0f;
        if (!arkAiCanStep(c, tx, tz) || !plotTo(c, tx, ay - 22.0f, tz, SPEED_RUN)) continue;
        t->act = ARK_TACT_SPREAD; t->actT = 0; t->gx = tx; t->gz = tz; t->goalOn = 1; t->spreadCd = 60; t->backT = 240;
        printf(TAC ": chr 0x%x is at arm's length (%.0f auth) - backs off to fire\n", (u32)(u16)c->chrnum, l);
        return 1;
    }
    return 0;
}
static void m3Arrive(ChrRecord *c, Tac *t, s32 act);
static void m4TickMove(ChrRecord *c, Tac *t, s32 dt);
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
            if (t->backT > 0) printf(TAC ": dbg chr 0x%x step back ends after %d ticks: %.0f auth from his goal, %.0f auth from Bond, moving %d, action %d\n", (u32)(u16)c->chrnum, t->actT, distTo(c, t->gx, t->gz), distBond(c), moving(c), c->actiontype);
            stand(c);
            bondFeet(&bx, &by, &bz);
            turnToward(c, bx, bz, PI_F);
            endAct(c, t);
        }
        break;
    case ARK_TACT_COVER: case ARK_TACT_RETREAT: case ARK_TACT_FLEE: case ARK_TACT_PUSH: case ARK_TACT_CLIMB:   /* M3 moves */
        if (tacDbgOn() && t->act == ARK_TACT_FLEE && (t->actT & 15) < dt + 1) printf(TAC ": dbg flee chr 0x%x actT %d action %d moving %d react %d goal %.0f retry %d\n", (u32)(u16)c->chrnum, t->actT, c->actiontype, moving(c), reacting(c), distTo(c, t->gx, t->gz), t->m3Retry);
        if (!moving(c) && t->actT > 15 && distTo(c, t->gx, t->gz) >= 15.0f && !t->m3Retry && t->actT < 60) {   /* the run did not take (a call / reaction in the way): once more */
            if (!reacting(c) && c->actiontype != ACT_ANIM) { t->m3Retry = 1; if (m3Run(c, t->gx, t->gz)) break; }   /* (in a reaction / clip: wait, try again next tick - up to 60 ticks) */
        }
        if (t->act == ARK_TACT_PUSH && (t->m3Last == 100 + 11 || t->m3Last == 100 + 33) && haveBond()) {   /* backing off / evading: once the run (the stock turns a blocked straight run into a waypoint route) leads back toward Bond, he stops and fights from the best range he had */
            f32 db = distBond(c);
            if (db > t->actD0) t->actD0 = db;
            if (t->actT > 30 && db < t->actD0 - 12.0f) {
                t->backTurned++;
                printf(TAC ": chr 0x%x the way back turns toward Bond (%.0f -> %.0f auth) - stops and fights\n", (u32)(u16)c->chrnum, t->actD0, db);
                stand(c); endAct(c, t);
                break;
            }
        }
        if (distTo(c, t->gx, t->gz) < 15.0f || t->actT > (t->act == ARK_TACT_PUSH ? 100 : t->act == ARK_TACT_CLIMB ? 420 : 220) || (!moving(c) && t->actT > 15 && (t->m3Retry || t->actT >= 60))) {
            s32 a = t->act;
            stand(c); endAct(c, t);
            m3Arrive(c, t, a);
        }
        break;
    case ARK_TACT_M4MOVE: m4TickMove(c, t, dt); break;
    default: t->act = ARK_TACT_NONE; break;
    }
}

/* ------------------------------------------------------------------ M2: stimuli, alarms, the radio, cover */
static s32 extOnce(ChrRecord *c, s32 id, f32 speed)
{
    if (reacting(c) || c->actiontype == ACT_ANIM) return 0;
    if (!playExt(c, id, speed)) return 0;
    G.st.extAnims++;
    return 1;
}
static void enterCool(ChrRecord *c, Tac *t, s32 call, const char *why)
{
    setSt(c, t, ARK_TAC_COOL, why);
    t->coolT = 0; t->act = ARK_TACT_NONE; t->cover = 0; t->flinch = 0; t->stimPrio = 0; t->stimKind = 0;
    if (t->aware < 0.35f) t->aware = 0.35f;
    G.st.coolEnter++;
    say(c, call >= 0 ? call : ARK_CALL_COOL);
    if (!reacting(c)) { stand(c); restorePatrol(c, t); }
}
/* a suspicious look at a spot (calm -> SUSP, or a new spot while suspicious) */
static void suspAt(ChrRecord *c, Tac *t, f32 x, f32 y, f32 z, s32 call, f32 aware, const char *why)
{
    if (t->st == ARK_TAC_SUSP) {
        f32 dx = x - t->sx, dz = z - t->sz;
        t->sx = x; t->sy = y; t->sz = z;
        if (dx * dx + dz * dz > 60.0f * 60.0f) { t->walk = 0; t->look = 0; t->stT = 31; t->goalOn = 0; }
        if (call >= 0) say(c, call);
    } else {
        if (c->actiontype == ACT_PATROL && !t->path) t->path = c->act_patrol.path;
        setSt(c, t, ARK_TAC_SUSP, why);
        t->sx = x; t->sy = y; t->sz = z;
        t->susps++;
        if (!reacting(c) && c->actiontype != ACT_ANIM) stand(c);
        say(c, call >= 0 ? call : ARK_CALL_WHAT);
    }
    if (t->aware < aware) t->aware = aware;
    if (t->aware > 0.95f) t->aware = 0.95f;
}
/* move up to a spot and search there (a new spot while searching) */
static void searchAt(ChrRecord *c, Tac *t, f32 x, f32 y, f32 z, s32 call, const char *why)
{
    t->lkx = x; t->lky = y; t->lkz = z; t->hasLk = 1; t->lkT = g_GlobalTimer; t->doorRef = 0; t->doorT = 0; t->doorMask = 0; t->doorN = 0;
    if (t->aware < 0.7f) t->aware = 0.7f;
    if (t->st == ARK_TAC_SEARCH) {
        t->look = 0; t->stT = 0; t->cover = 0; t->walk = 0;
        if (call >= 0) say(c, call);
        if (!reacting(c) && c->actiontype != ACT_ANIM && distTo(c, x, z) > 25.0f && plotTo(c, x, y, z, SPEED_RUN)) { t->goalOn = 1; t->gx = x; t->gz = z; }
        return;
    }
    if (c->actiontype == ACT_PATROL && !t->path) t->path = c->act_patrol.path;
    enterSearch(c, t, call, why);
}
/* a spot near him the threat cannot see (a wall between): 1 = found */
/* M3 #1: a solid object (not a drum / gas tank) 12..60 auth in front of the spot on the line to the threat, within 28 auth of the line */
static s32 m3ObjBetween(f32 fx, f32 fz, f32 x, f32 z)
{
    PropRecord *p; f32 s = sc(), dx = fx - x, dz = fz - z, l = sqrtf(dx * dx + dz * dz);
    if (l < 40.0f) return 0;
    dx /= l; dz /= l;
    for (p = g_ActivePropsHead; p; p = p->next) {
        f32 ox, oz, along, side;
        if (p->type != PROP_TYPE_OBJ || !p->obj || isHazardObj(p->obj->obj)) continue;
        ox = p->pos.x / s - x; oz = p->pos.z / s - z;
        along = ox * dx + oz * dz; side = fabsf(ox * dz - oz * dx);
        if (along > 12.0f && along < 60.0f && side < 28.0f) return 1;
    }
    return 0;
}
static s32 findCover(ChrRecord *c, f32 fx, f32 fy, f32 fz, f32 *cx, f32 *cz)
{
    static const f32 kr[3] = { 70.0f, 110.0f, 150.0f };
    f32 ax, ay, az, s = sc(), base;
    s32 i;
    authOf(c, &ax, &ay, &az);
    base = atan2f(ax - fx, az - fz);
    for (i = 0; i < 24; i++) {
        f32 a = base + (f32)((i % 8) - 4) * (PI_F / 4.0f), r = kr[i / 8], x = ax + r * sinf(a), z = az + r * cosf(a), l, dist = 0.0f;
        coord3d o, d;
        s32 room = 0;
        if (!arkAiCanStep(c, x, z)) continue;
        if (arkTacM3On() && arkTacHazardNear(x, z, M3_HAZ_R)) { G.st.hazardSkips++; continue; }   /* M3 #36: never cover beside a drum / gas tank */
        o.x = fx * s; o.y = (fy + 40.0f) * s; o.z = fz * s;
        d.x = (x - fx) * s; d.y = (ay - 22.0f + 40.0f - (fy + 40.0f)) * s; d.z = (z - fz) * s;
        l = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
        if (l < 1e-3f) continue;
        d.x /= l; d.y /= l; d.z /= l;
        if (portCav15BgRay(&o, &d, l, &dist, &room) && dist < l - 10.0f * s) { *cx = x; *cz = z; return 1; }
        if (arkTacM3On() && m3ObjBetween(fx, fz, x, z)) { *cx = x; *cz = z; G.st.objCovers++; return 1; }   /* M3 #1: a crate / pillar / machine (an object, not the BG) between him and the threat */
    }
    return 0;
}
static void startCover(ChrRecord *c, Tac *t, f32 fx, f32 fy, f32 fz)
{
    f32 ax, ay, az;
    G.st.covers++;
    t->coverT = 0;
    if (findCover(c, fx, fy, fz, &t->cx, &t->cz)) {
        authOf(c, &ax, &ay, &az);
        if (plotTo(c, t->cx, ay - 22.0f, t->cz, SPEED_RUN)) { t->cover = 1; t->goalOn = 1; t->gx = t->cx; t->gz = t->cz; printf(TAC ": chr 0x%x runs to cover %.0f auth away\n", (u32)(u16)c->chrnum, distTo(c, t->cx, t->cz)); return; }
    }
    printf(TAC ": chr 0x%x down in cover where he is\n", (u32)(u16)c->chrnum);
    t->cover = 2;   /* nothing near: down on one knee where he is */
    if (!reacting(c) && c->actiontype != ACT_ANIM) { chrStopFiring(c); if (!check_if_able_to_then_kneel(c)) stand(c); }
}
static Tac *tacAt(s32 j) { ChrRecord *o = &g_ChrSlots[j]; Tac *u = &G.t[j]; return (u->used && u->num == o->chrnum && arkAiIsTac(o) && !dying(o)) ? u : NULL; }
static void secure(ChrRecord *c, Tac *t, f32 x, f32 y, f32 z);
static s32 stim(ChrRecord *c, Tac *t, s32 kind, f32 x, f32 y, f32 z, const char *why);
/* M2 #4 #23: near guards are warned (they move up), the rooms around get Bond's last course (they cover the way in) */
static void broadcast(ChrRecord *c, Tac *t, f32 x, f32 y, f32 z, s32 kind, const char *why)
{
    s32 j, me = slotOf(c), far = 0, near = 0, now = g_GlobalTimer;
    f32 ax, ay, az, vx = 0.0f, vz = 0.0f, px = x, pz = z;
    (void)t;
    if (s_testQuiet) return;   /* tests: one soldier's reaction on its own */
    if (G.radioT && now - G.radioT < 240) return;   /* one alarm wave at a time */
    G.radioT = now ? now : 1;
    authOf(c, &ax, &ay, &az);
    if (kind == ARK_EV_RADIO) { arkEnvBond(NULL, &vx, &vz); px = x + vx * 150.0f; pz = z + vz * 150.0f; }   /* where he was heading */
    for (j = 0; j < g_NumChrSlots && j < TSLOTS; j++) {
        ChrRecord *o = &g_ChrSlots[j];
        Tac *u;
        f32 ox, oy, oz, d;
        if (j == me || !(u = tacAt(j))) continue;
        if (u->st == ARK_TAC_COMBAT || u->st == ARK_TAC_SURPRISE) continue;
        authOf(o, &ox, &oy, &oz);
        if (fabsf(oy - ay) > 200.0f) continue;
        d = sqrtf((ox - ax) * (ox - ax) + (oz - az) * (oz - az));
        if (d <= WARN_NEAR && (d < 300.0f || seePoint(o, ax, ay + 10.0f, az))) {
            if (stim(o, u, ARK_EV_RADIO, x, y, z, why)) { near++; G.st.radioRecv++; }
        } else if (d <= RADIO_RANGE && arkEnvPrio(ARK_EV_RADIO) >= u->stimPrio && u->st != ARK_TAC_SECURE) {
            secure(o, u, px, y, pz); far++; G.st.radioRecv++;
        }
    }
    if (near || far) { G.st.radioSent++; printf(TAC ": chr 0x%x raises the alarm (%s): %d nearby move up, %d in the rooms around cover the way in\n", (u32)(u16)c->chrnum, why, near, far); }
    if (far) say(c, ARK_CALL_RADIO);
}
/* M2 #23: a warned guard in a neighbouring room moves toward the alarm and covers the way in */
static void secure(ChrRecord *c, Tac *t, f32 x, f32 y, f32 z)
{
    f32 d;
    if (dying(c) || reacting(c)) return;
    if (c->actiontype == ACT_PATROL && !t->path) t->path = c->act_patrol.path;
    setSt(c, t, ARK_TAC_SECURE, "radio: an alarm next door");
    t->sx = x; t->sy = y; t->sz = z; t->stimKind = ARK_EV_RADIO; t->stimPrio = arkEnvPrio(ARK_EV_RADIO);
    t->secT = 0; t->secures++; G.st.secures++;
    if (t->aware < 0.6f) t->aware = 0.6f;
    t->extT = extOnce(c, PORT_ANIMEXT_GUARD_RADIO_EAR, 1.2f) ? 1 : 0;
    d = distTo(c, x, z);
    t->walk = d > SECURE_SHORT + 40.0f ? 0 : 2;
    say(c, ARK_CALL_SECURE);
}
/* M2 #4: a body / a comrade under fire in view: warn the others, alarm, cover first */
static void alarm(ChrRecord *c, Tac *t, s32 kind, f32 x, f32 y, f32 z, const char *why)
{
    if (c->actiontype == ACT_PATROL && !t->path) t->path = c->act_patrol.path;
    t->lkx = x; t->lky = y; t->lkz = z; t->hasLk = 1; t->lkT = g_GlobalTimer;
    if (t->aware < 0.8f) t->aware = 0.8f;
    if (t->st != ARK_TAC_SEARCH) enterSearch(c, t, -1, why); else { t->look = 0; t->stT = 0; }
    say(c, kind == ARK_EV_BODY ? ARK_CALL_DOWN : ARK_CALL_UNDER);
    t->alarms++;
    if (kind == ARK_EV_BODY) { t->bodies++; G.st.bodies++; } else G.st.comradeAlarms++;
    t->extT = (kind == ARK_EV_BODY && extOnce(c, PORT_ANIMEXT_GUARD_FIND_BODY, 1.4f)) ? 1 : 0;
    if (!t->extT) startCover(c, t, x, y, z);
    else t->cover = 3;   /* cover after the clip */
    broadcast(c, t, x, y, z, kind, why);
}
/* M2 #22 a flinch (impact close by) */
static void flinch(ChrRecord *c, Tac *t)
{
    if (t->flinch || reacting(c)) return;
    t->flinch = 1; t->flinchT = 0; t->flinches++; G.st.flinches++;
    if (!extOnce(c, PORT_ANIMEXT_GUARD_FLINCH_CHEST, 1.5f) && !extOnce(c, PORT_ANIMEXT_GUARD_DUCK, 1.6f)) chrlvActorLookFlustered(c);
}
/* t964u: hit from hiding - he knows where the round came from, not where Bond is: turn to the shot's direction, cover,
 * then move up carefully toward his guess; Bond only once he really sees him (or hears a loud shot close by) */
static void shotFrom(ChrRecord *c, Tac *t)
{
    f32 ax, ay, az, bx, by, bz, a, d, r;
    authOf(c, &ax, &ay, &az); bondFeet(&bx, &by, &bz);
    a = atan2f(bx - ax, bz - az) + (rnd(0, 1) ? 1.0f : -1.0f) * ((f32)rnd(6, 20) / 57.29578f);   /* 6..20 deg off: the direction of the round, never Bond's exact bearing */
    d = sqrtf((bx - ax) * (bx - ax) + (bz - az) * (bz - az));
    r = d * ((f32)(rnd(0, 1) ? rnd(60, 88) : rnd(112, 125)) / 100.0f);   /* never his exact distance */ if (r < 80.0f) r = 80.0f; if (r > 900.0f) r = 900.0f;
    G.st.hitsBlind++;
    printf(TAC ": chr 0x%x hit from hiding - turns to the shot (%.0f deg off Bond's bearing, guess %.0f of %.0f auth)\n", (u32)(u16)c->chrnum,
           fabsf(wrapPi(a - atan2f(bx - ax, bz - az))) * DEG, r, d);
    t->turnFast = 30;
    arkEnvPush(ARK_EV_COMRADE, ax, ay - 22.0f, az, c->chrnum);
    if (t->st == ARK_TAC_COMBAT) { t->lkx = ax + r * sinf(a); t->lkz = az + r * cosf(a); t->lky = by; t->hasLk = 1; return; }
    t->stimKind = ARK_EV_COMRADE; t->stimPrio = arkEnvPrio(ARK_EV_COMRADE);
    searchAt(c, t, ax + r * sinf(a), by, az + r * cosf(a), ARK_CALL_FIRE, "hit from hiding");
    t->cover = 2; t->coverT = 0;   /* he stays down a moment first (the hit clip ends kneeling / standing) */
    t->sx = t->lkx; t->sz = t->lkz;
}
/* every stimulus goes through here (M2 #48: a weaker one never overrides a stronger one) */
static s32 stim(ChrRecord *c, Tac *t, s32 kind, f32 x, f32 y, f32 z, const char *why)
{
    s32 pr = arkEnvPrio(kind);
    f32 d;
    if (dying(c) || t->st == ARK_TAC_COMBAT || t->st == ARK_TAC_SURPRISE) return 0;
    if ((t->st == ARK_TAC_SUSP || t->st == ARK_TAC_SEARCH || t->st == ARK_TAC_SECURE) && pr < t->stimPrio) {
        G.st.stimIgnored++;
        printf(TAC ": chr 0x%x ignores %s (busy with %s)\n", (u32)(u16)c->chrnum, arkEnvName(kind), arkEnvName(t->stimKind));
        return 0;
    }
    if (kind < 16) G.st.stims[kind]++;
    t->stimKind = kind; t->stimPrio = pr;
    printf(TAC ": chr 0x%x reacts to %s at %.0f %.0f (%s)\n", (u32)(u16)c->chrnum, arkEnvName(kind), x, z, why);
    switch (kind) {
    case ARK_EV_EXPLOSION: searchAt(c, t, x, y, z, ARK_CALL_BOOM, why); t->turnFast = 30; break;
    case ARK_EV_LOUD:      searchAt(c, t, x, y, z, ARK_CALL_MOVE, why); break;
    case ARK_EV_BODY: case ARK_EV_COMRADE: alarm(c, t, kind, x, y, z, why); break;
    case ARK_EV_RADIO:     searchAt(c, t, x, y, z, ARK_CALL_MOVE, why); break;
    case ARK_EV_GLASS:     suspAt(c, t, x, y, z, ARK_CALL_GLASS, 0.5f, why); break;
    case ARK_EV_CAMERA:    suspAt(c, t, x, y, z, ARK_CALL_CAMERA, 0.5f, why); break;
    case ARK_EV_IMPACT:    flinch(c, t); t->turnFast = 25; suspAt(c, t, x, y, z, ARK_CALL_IMPACT, 0.6f, why); break;
    case ARK_EV_TRACE:     suspAt(c, t, x, y, z, ARK_CALL_TRACE, 0.45f, why); break;
    case ARK_EV_DOOR:      suspAt(c, t, x, y, z, ARK_CALL_DOOR, 0.4f, why); break;
    case ARK_EV_STEP:
        d = distBond(c);
        if (d < 120.0f) t->turnFast = 20;   /* right behind him: a quick turn */
        suspAt(c, t, x, y, z, ARK_CALL_STEPS, d < 120.0f ? 0.6f : 0.35f, why);
        break;
    default:               suspAt(c, t, x, y, z, ARK_CALL_WHAT, 0.35f, why); break;
    }
    return 1;
}
/* M2 #18 #22 #27 #30 #48: the world events around him (every ~12 ticks) */
static void envScan(ChrRecord *c, Tac *t)
{
    s32 i, n = arkEnvCount(), now = g_GlobalTimer, best = -1, bestPr = -1, newest = t->evSeen, bestTrace = 0;
    f32 ax, ay, az, bestD = 1e9f;
    ArkEnvEv *be = NULL;
    authOf(c, &ax, &ay, &az);
    for (i = 0; i < n; i++) {
        const ArkEnvEv *e = arkEnvGet(i);
        s32 age = now - e->t, fresh = e->id > t->evSeen, cand = 0, asTrace = 0, pr;
        f32 dx = e->x - ax, dz = e->z - az, d = sqrtf(dx * dx + dz * dz), off;
        if (e->id > newest) newest = e->id;
        if (fabsf(e->y - (ay - 22.0f)) > 250.0f && e->kind != ARK_EV_EXPLOSION) continue;
        off = fabsf(offAngle(c, e->x, e->z)) * DEG;
        switch (e->kind) {
        case ARK_EV_EXPLOSION: cand = fresh && age < 90 && (d < 900.0f || (d < BOOM_R && seePoint(c, e->x, e->y + 30.0f, e->z))); break;   /* heard close, seen far */
        case ARK_EV_GLASS:
            if (fresh && age < 120) cand = d < GLASS_R && (d < 350.0f || seePoint(c, e->x, e->y, e->z));
            else if (!e->trace && age >= 120 && age < 3600 && d < TRACE_R && off < 70.0f && seePoint(c, e->x, e->y, e->z)) { cand = 1; asTrace = 1; }
            break;
        case ARK_EV_CAMERA: cand = fresh && age < 120 && d < CAMERA_R && (d < 400.0f || seePoint(c, e->x, e->y, e->z)); break;
        case ARK_EV_COMRADE: cand = fresh && age < 40 && e->ref != c->chrnum && d < COMRADE_RANGE && seePoint(c, e->x, e->y, e->z); break;
        case ARK_EV_TRACE: cand = !e->noticed && age >= 120 && age < 3600 && d < TRACE_R && off < 70.0f && seePoint(c, e->x, e->y, e->z); break;
        case ARK_EV_DOOR:
            if (!e->noticed && d < DOOR_R && off < 100.0f && arkEnvDoorOpen(e->ref, NULL, NULL, NULL)) {
                f32 k = d > 1.0f ? 40.0f / d : 0.0f;   /* the doorway seen from his side (the door's own point sits in the wall) */
                cand = seePoint(c, e->x - dx * k, ay + 10.0f, e->z - dz * k) || seePoint(c, e->x - dx * k, e->y, e->z - dz * k);
                if (!cand) printf(TAC ": chr 0x%x cannot see the open door %d (%.0f auth, %.0f deg)\n", (u32)(u16)c->chrnum, e->id, d, off);
            }
            break;
        default: break;
        }
        if (!cand) continue;
        pr = arkEnvPrio(asTrace ? ARK_EV_TRACE : e->kind);
        if (pr > bestPr || (pr == bestPr && d < bestD)) { best = i; bestPr = pr; bestD = d; bestTrace = asTrace; be = arkEnvById(e->id); }
    }
    t->evSeen = newest;
    if (best < 0 || !be) return;
    if (stim(c, t, bestTrace ? ARK_EV_TRACE : be->kind, be->x, be->y, be->z, bestTrace ? "broken glass" : arkEnvName(be->kind))) {
        if (bestTrace) be->trace = 1;
        if (be->kind == ARK_EV_TRACE || be->kind == ARK_EV_DOOR) be->noticed = 1;
    }
}
/* tests: why a witness does not see a body (0 = he would see it; else a reason code) + the numbers */
s32 arkTacTestBodyWhy(ChrRecord *c, ChrRecord *o, f32 *d, f32 *off, s32 *dead, s32 *already)
{
    f32 ax, ay, az, ox, oy, oz;
    if (!c || !o || !c->prop || !o->prop) return -1;
    authOf(c, &ax, &ay, &az); authOf(o, &ox, &oy, &oz);
    *d = sqrtf((ox - ax) * (ox - ax) + (oz - az) * (oz - az)); *off = fabsf(offAngle(c, ox, oz)) * DEG;
    *dead = chrIsDead(o) || o->actiontype == ACT_DEAD || o->actiontype == ACT_DIE;
    *already = o->chrnum >= 0 && g_NumChrSlots > 0 && (o - g_ChrSlots) >= 0 && (o - g_ChrSlots) < TSLOTS && G.bodyNum[o - g_ChrSlots] == o->chrnum + 1;
    if (!*dead) return 1;
    if (*already) return 2;
    if (fabsf(oy - ay) > 150.0f) return 3;
    if (*d > BODY_RANGE) return 4;
    if (*off > 75.0f) return 5;
    if (!seePoint(c, ox, oy, oz) && !seePoint(c, ox, oy + 20.0f, oz)) return 6;
    return 0;
}
/* M2 #4: a body in view (each body is found once) */
static void bodyScan(ChrRecord *c, Tac *t)
{
    s32 i;
    f32 ax, ay, az;
    authOf(c, &ax, &ay, &az);
    for (i = 0; i < g_NumChrSlots && i < TSLOTS; i++) {
        ChrRecord *o = &g_ChrSlots[i];
        f32 ox, oy, oz, d;
        if (o == c || !o->model || !o->prop || (o->hidden & CHRHIDDEN_REMOVE) || o->chrnum < 0) continue;
        if (!(chrIsDead(o) || o->actiontype == ACT_DEAD || o->actiontype == ACT_DIE)) continue;
        if (G.bodyNum[i] == o->chrnum + 1) continue;
        authOf(o, &ox, &oy, &oz);
        if (fabsf(oy - ay) > 150.0f) continue;
        d = sqrtf((ox - ax) * (ox - ax) + (oz - az) * (oz - az));
        if (d > BODY_RANGE || fabsf(offAngle(c, ox, oz)) * DEG > 75.0f) continue;
        if (!seePoint(c, ox, oy, oz) && !seePoint(c, ox, oy + 20.0f, oz)) continue;   /* the body on the floor: its middle or a bit above */
        G.bodyNum[i] = (s16)(o->chrnum + 1);
        stim(c, t, ARK_EV_BODY, ox, oy - 22.0f, oz, "found a body");
        return;
    }
}
/* the per-frame senses (t961u-t963u: live every other frame, also while he walks / runs to a noise) */
static void sense(ChrRecord *c, Tac *t, s32 dt)
{
    G.st.senseFrames++;
    if (t->st == ARK_TAC_COMBAT) {
        s32 a, f, sm = 0;
        a = lineToBond(c, 0);
        if (a && smokeToBond(c)) { a = 0; sm = 1; t->smokeT = g_GlobalTimer; G.st.smokeLost++; }
        f = a ? lineToBond(c, 2) : 0;
        if (a) { noteSeen(t); c->seen_bond_time = g_GlobalTimer; } else t->seeNow = 0;   /* the stock attack only fires at a target "seen recently" (chraction.c) - its own floor/2D check missed Bond over heights and at point blank: our 3D sight feeds it */
        t->sightClear = a; t->fireClear = f;
        if (!a) t->blockKind = 1;
        else if (comradeOnLine(c)) {   /* a comrade in the way: fan out */
            if (t->blockKind != 2 && s_lineMate)
                printf(TAC ": chr 0x%x: comrade chr 0x%x on the line (action %d, %.0f of %.0f auth along it, dead %d)\n", (u32)(u16)c->chrnum, (u32)(u16)s_lineMate->chrnum,
                       s_lineMate->actiontype, s_lineMateK, s_lineMateL, chrIsDead(s_lineMate) ? 1 : 0);
            t->blockKind = 2; t->fireClear = 0;
        }
        else if (!f) {   /* he sees Bond, the round would not get there: glass / a grate */
            if (t->blockKind != 3) say(c, ARK_CALL_BEHINDGLASS);
            t->blockKind = 3;
        } else t->blockKind = 0;
        if (sm && t->lostT < 10) say(c, ARK_CALL_SMOKE);
        return;
    }
    if (t->st == ARK_TAC_SURPRISE) return;
    perceive(c, t, dt);
    if (t->st == ARK_TAC_COMBAT || t->st == ARK_TAC_SURPRISE) return;
    if ((t->envT += dt) >= 12) { t->envT = 0; envScan(c, t); if (t->st == ARK_TAC_COMBAT) return; bodyScan(c, t); }
    /* no footstep hearing (Rudi 28.11.2026, t968u): as stock, Bond's steps - walking, running, crouched - are never heard; shots, explosions, alarms, calls and hits stay */
}

/* ------------------------------------------------------------------ the per-chr tick */
s32 portArkTacSkip(ChrRecord *c)
{
    Tac *t = tacOf(c);
    if (!t || dying(c)) return 0;
    if (t->act == ARK_TACT_FLEE) return 1;   /* M3 #10: running from a grenade / mine in any state - no patrol re-plan */
    if (t->idleAct && calm(t)) return 1;      /* M4 #12 #49 #50: a routine pause / look / a chat - the patrol script waits */
    if (t->st == ARK_TAC_SUSP || t->st == ARK_TAC_SURPRISE || t->st == ARK_TAC_SEARCH || t->st == ARK_TAC_SECURE) return 1;
    if (t->st == ARK_TAC_COMBAT && t->act != ARK_TACT_NONE) return 1;
    if (t->st == ARK_TAC_COMBAT && t->ownAtkT > 0 && t->seeNow) return 1;
    return 0;
}
/* a clip of the layer's still running: wait (1), or it ended (0, back to standing) */
/* ------------------------------------------------------------------ M3: combat, cover, tactics & movement (007 only) */
static s32 s_m3Env = -2;
static struct { f32 x, y, z; s32 mine, t; } s_testThreat;
s32 arkTacM3On(void)
{
    if (s_m3Env == -2) { const char *e = getenv("GE_ARK_TAC_M3"); s_m3Env = (e && e[0]) ? (e[0] != '0') : 1; }
    return s_m3Env && lvlGetSelectedDifficulty() == DIFFICULTY_007;   /* the lower difficulties keep the M2 behaviour for now */
}
static s32 m3Cls(ChrRecord *c, Tac *t) { s32 lo, hi, mag; if (t->testCls) return t->testCls; return gunClass(chrItem(c), &lo, &hi, &mag); }
static s32 m3High(ChrRecord *c, f32 yFeet) { f32 ax, ay, az; authOf(c, &ax, &ay, &az); return (ay - 22.0f) - yFeet > M3_HIGH; }
static s32 isHazardObj(s32 obj)
{
    switch (obj) {
    case PROP_OIL_DRUM1: case PROP_OIL_DRUM2: case PROP_OIL_DRUM3: case PROP_OIL_DRUM5: case PROP_OIL_DRUM6: case PROP_OIL_DRUM7:
    case PROP_GASBARREL: case PROP_GASBARRELS: case PROP_GASTANK: return 1;
    default: return 0;
    }
}
s32 arkTacHazardNear(f32 x, f32 z, f32 r)
{
    PropRecord *p; f32 s = sc();
    for (p = g_ActivePropsHead; p; p = p->next) {
        f32 dx, dz;
        if (p->type != PROP_TYPE_OBJ || !p->obj || !isHazardObj(p->obj->obj)) continue;
        dx = p->pos.x / s - x; dz = p->pos.z / s - z;
        if (dx * dx + dz * dz < r * r) return 1;
    }
    return 0;
}
/* a spot r0..r1 auth away from the point (fx, fz) on his side, walkable in a straight line, not next to a hazard */
static s32 m3SpotAway(ChrRecord *c, f32 fx, f32 fz, f32 r0, f32 r1, f32 *ox, f32 *oz)
{
    static const f32 ka[7] = { 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.5f, -1.5f };
    f32 ax, ay, az, base, d0;
    s32 i, k;
    authOf(c, &ax, &ay, &az);
    d0 = sqrtf((ax - fx) * (ax - fx) + (az - fz) * (az - fz));
    base = d0 > 1.0f ? atan2f(ax - fx, az - fz) : getsubroty(c->model) + PI_F;
    for (i = 0; i < 3; i++) {
        f32 r = r0 + (r1 - r0) * (f32)i * 0.5f;
        for (k = 0; k < 7; k++) {
            f32 x = ax + r * sinf(base + ka[k]), z = az + r * cosf(base + ka[k]);
            if ((x - fx) * (x - fx) + (z - fz) * (z - fz) < (d0 + r * 0.5f) * (d0 + r * 0.5f)) continue;   /* really away from it */
            if (!arkAiCanStep(c, x, z) || arkTacHazardNear(x, z, M3_HAZ_R)) continue;
            *ox = x; *oz = z; return 1;
        }
    }
    return 0;
}
/* #10: a live grenade (fuse running) or an armed mine he can see, close by */
static s32 m3Threat(ChrRecord *c, f32 *tx, f32 *tz, s32 *mine, s32 own)
{
    PropRecord *p; f32 s = sc(), ax, ay, az, best = 1e9f;
    s32 got = 0;
    authOf(c, &ax, &ay, &az);
    if (s_testThreat.t && g_GlobalTimer - s_testThreat.t < 120) {
        f32 d = sqrtf((s_testThreat.x - ax) * (s_testThreat.x - ax) + (s_testThreat.z - az) * (s_testThreat.z - az));
        if (d < (s_testThreat.mine ? M3_MINE_R : M3_GRENADE_R) && fabsf(s_testThreat.y - (ay - 22.0f)) < 150.0f) { *tx = s_testThreat.x; *tz = s_testThreat.z; *mine = s_testThreat.mine; best = d; got = 1; }
    }
    for (p = g_ActivePropsHead; p; p = p->next) {
        s32 w, isMine; f32 x, y, z, d;
        if (p->type != PROP_TYPE_WEAPON || !p->weapon || p->weapon->timer <= 0) continue;   /* a pickup lying about has no fuse running */
        w = p->weapon->weaponnum;
        if (w != ITEM_GRENADE && w != ITEM_TIMEDMINE && w != ITEM_PROXIMITYMINE && w != ITEM_REMOTEMINE) continue;
        isMine = w != ITEM_GRENADE;
        if (!isMine && own) continue;   /* his own grenade just thrown: he does not run from it */
        x = p->pos.x / s; y = p->pos.y / s; z = p->pos.z / s;
        if (fabsf(y - ay) > 150.0f) continue;
        d = sqrtf((x - ax) * (x - ax) + (z - az) * (z - az));
        if (d > (isMine ? M3_MINE_R : M3_GRENADE_R) || d >= best) continue;
        if (isMine ? !seePoint(c, x, y, z) : (d > 110.0f && !seePoint(c, x, y, z))) continue;   /* a grenade landing close by is heard */
        *tx = x; *tz = z; *mine = isMine; best = d; got = 1;
    }
    return got;
}
/* he has fired in this fight lately: the role moves (push / back-off / gun evasion) come after his first burst, not instead of it */
/* #47: a stock pad 120..320 auth off him, 50..250 auth higher, 80+ from Bond and not much farther from him; best = high and near */
static s32 m3HighSpot(ChrRecord *c, f32 bx, f32 bz, f32 d, f32 *ox, f32 *oy, f32 *oz)
{
    f32 s = sc(), ax, ay, az, best = -1e9f;
    s32 i, got = 0;
    if (!g_CurrentSetup.pads) return 0;
    authOf(c, &ax, &ay, &az);
    for (i = 0; i < 4096 && g_CurrentSetup.pads[i].plink; i++) {
        PadRecord *p = &g_CurrentSetup.pads[i];
        f32 x = p->pos.x / s, y = p->pos.y / s, z = p->pos.z / s, fy = 0, dh, dd, db, sc2;
        if (!tileAt(x, y, z, &fy) && !tileAt(x, y + 40.0f, z, &fy)) continue;
        dh = fy / s - (ay - 22.0f);
        if (dh < 50.0f || dh > 250.0f) continue;
        dd = sqrtf((x - ax) * (x - ax) + (z - az) * (z - az));
        if (dd < 120.0f || dd > 320.0f) continue;
        db = sqrtf((x - bx) * (x - bx) + (z - bz) * (z - bz));
        if (db < 80.0f || db > d + 150.0f || arkTacHazardNear(x, z, M3_HAZ_R)) continue;
        sc2 = dh - dd * 0.3f;
        if (sc2 > best) { best = sc2; *ox = x; *oy = fy / s; *oz = z; got = 1; }
    }
    return got;
}
s32 arkTacTestHighSpot(ChrRecord *c)
{
    f32 bx, by, bz, x, y, z;
    if (!c || !c->prop) return 0;
    bondFeet(&bx, &by, &bz);
    return m3HighSpot(c, bx, bz, distBond(c), &x, &y, &z);
}
static s32 m3Fired(Tac *t) { return t->lastRoundT && g_GlobalTimer - t->lastRoundT < 300; }
static s32 m3Melee(void) { s32 w = getCurrentPlayerWeaponId(GUNRIGHT); return w == ITEM_UNARMED || w == ITEM_KNIFE; }
static void m3Act(ChrRecord *c, Tac *t, s32 act, f32 x, f32 z)
{
    if (t->act != ARK_TACT_NONE) endAct(c, t);
    chrStopFiring(c);
    t->act = (u8)act; t->actT = 0; t->gx = x; t->gz = z; t->goalOn = 1;
    t->m3Moves++; t->m3Last = act; t->m3Retry = 0; t->actD0 = haveBond() ? distBond(c) : 0.0f;
}
static s32 m3Run(ChrRecord *c, f32 x, f32 z)
{   /* a short tactical move on open floor: straight (a waypoint route can lead past Bond); else the route */
    f32 ax, ay, az, fy = 0; coord3d to; StandTile *tl;
    authOf(c, &ax, &ay, &az);
    if (distTo(c, x, z) > 12.0f && arkAiCanStep(c, x, z) && (tl = tileAt(x, ay - 22.0f, z, &fy)) != NULL) { to.x = x * sc(); to.y = fy; to.z = z * sc(); sub_GAME_7F024CF8(c, &to); G.st.straightRuns++; if (moving(c)) return 1; if (tacDbgOn()) printf(TAC ": dbg chr 0x%x straight run did not start (action %d, sleep %d, hidden 0x%x, cflags 0x%x)\n", (u32)(u16)c->chrnum, c->actiontype, (s32)c->sleep, (u32)c->hidden, (u32)c->chrflags); }   /* the stock straight run did not take (m3s19: 0x43 stood on, 'runs clear' 4x): the waypoint route */
    return plotTo(c, x, ay - 22.0f, z, SPEED_RUN);
}
/* every state: grenades / mines first (runs, all timers) - 1 = the tick is his */
static s32 m3Pre(ChrRecord *c, Tac *t, s32 dt)
{
    f32 x, z, gx, gz; s32 mine;
    if (t->evadeT > 0) t->evadeT -= dt;
    if (t->pushT > 0) t->pushT -= dt;
    if (t->rangeT > 0) t->rangeT -= dt;
    if (t->flankT > 0) t->flankT -= dt;
    if (t->flushT > 0) t->flushT -= dt;
    if (t->threatT > 0) t->threatT -= dt;
    if (t->hazT > 0) t->hazT -= dt;
    if (t->holdT > 0) t->holdT -= dt;
    if (t->ownT > 0) t->ownT -= dt;
    if (t->highT > 0) t->highT -= dt;
    if (c->actiontype == ACT_THROWGRENADE) t->ownT = 300;
    if (t->act == ARK_TACT_FLEE) { if (t->st != ARK_TAC_COMBAT) { tickAct(c, t, dt); return 1; } return 0; }
    if (t->threatT > 0 || reacting(c) || c->actiontype == ACT_ANIM) return 0;
    if (((g_GlobalTimer + (s32)t->num) & 7) != 0 && !(s_testThreat.t && g_GlobalTimer - s_testThreat.t < 120)) return 0;
    if (!m3Threat(c, &x, &z, &mine, t->ownT > 0)) return 0;
    t->threatT = 90; G.st.threatsSeen++;
    t->thx = x; t->thz = z;
    if (m3SpotAway(c, x, z, M3_FLEE_TO * 0.6f, M3_FLEE_TO, &gx, &gz) && m3Run(c, gx, gz)) {
        m3Act(c, t, ARK_TACT_FLEE, gx, gz);
        G.st.flees++;
        say(c, mine ? ARK_CALL_MINE : ARK_CALL_GRENADE);
        printf(TAC ": chr 0x%x %s %.0f auth away - runs clear\n", (u32)(u16)c->chrnum, mine ? "sees a mine" : "a live grenade", distTo(c, x, z));
        return 1;
    }
    printf(TAC ": chr 0x%x %s close by - no room to run\n", (u32)(u16)c->chrnum, mine ? "a mine" : "a grenade");
    return 0;
}
/* an M3 move ended: what he does there */
static void m3Arrive(ChrRecord *c, Tac *t, s32 act)
{
    f32 bx, by, bz, ax, ay, az;
    bondFeet(&bx, &by, &bz); authOf(c, &ax, &ay, &az);
    switch (act) {
    case ARK_TACT_COVER:
        t->m3Cover = 1; t->cfx = bx; t->cfz = bz;
        turnToward(c, bx, bz, PI_F);
        if (t->afterAct && t->reloadPending) startReload(c, t);   /* down behind it, the reload */
        else { chrStopFiring(c); if (!check_if_able_to_then_kneel(c)) stand(c); }
        t->afterAct = 0;
        break;
    case ARK_TACT_RETREAT:
        t->m3Cover = 1; t->cfx = bx; t->cfz = bz; t->holdT = 300;   /* holds there, no push */
        turnToward(c, bx, bz, PI_F);
        chrStopFiring(c); if (!check_if_able_to_then_kneel(c)) stand(c);
        break;
    case ARK_TACT_FLEE:
        if (distTo(c, t->thx, t->thz) < M3_FLEE_TO * 0.6f) { t->threatT = 0; printf(TAC ": chr 0x%x flight ended short (%.0f auth, action %d, goal %.0f auth left) - looks again\n", (u32)(u16)c->chrnum, distTo(c, t->thx, t->thz), c->actiontype, distTo(c, t->gx, t->gz)); }   /* blocked on the way: if it is still live he runs on */
        turnToward(c, t->thx, t->thz, PI_F);
        if (calm(t) || t->st == ARK_TAC_SUSP) enterSusp(c, t, t->thx, ay - 22.0f, t->thz, "after the grenade / mine");
        break;
    case ARK_TACT_PUSH:
        turnToward(c, bx, bz, PI_F);
        if (t->seeNow) { actor_aim_at_actor(c, TARGET_BOND, 0); t->ownAtkT = 90; }
        break;
    case ARK_TACT_CLIMB:   /* up there: he holds the height and fights from it */
        turnToward(c, bx, bz, PI_F); t->holdT = 360;
        if (t->seeNow) { actor_aim_at_actor(c, TARGET_BOND, 0); t->ownAtkT = 90; }
        break;
    default: break;
    }
}
/* COMBAT: 1 = he started an M3 move */
static s32 m3Combat(ChrRecord *c, Tac *t, s32 dt)
{
    f32 d, ax, ay, az, bx, by, bz, gx, gz, cx, cz;
    s32 cls;
    (void)dt;
    if (t->act != ARK_TACT_NONE || reacting(c) || c->actiontype == ACT_ANIM) return 0;
    authOf(c, &ax, &ay, &az); bondFeet(&bx, &by, &bz);
    d = distBond(c); cls = m3Cls(c, t);
    if (t->m3Cover && moving(c)) t->m3Cover = 0;
    /* #19 wounded: falls back once, then holds there */
    if (!t->retreated && c->maxdamage > 0.0f && c->damage >= M3_WOUND * c->maxdamage) {
        t->retreated = 1; G.st.retreats++;
        say(c, ARK_CALL_HIT);
        if ((findCover(c, bx, by, bz, &gx, &gz) && (gx - bx) * (gx - bx) + (gz - bz) * (gz - bz) > d * d) || m3SpotAway(c, bx, bz, M3_RETREAT_MIN, M3_RETREAT_MIN + 120.0f, &gx, &gz)) {
            if (m3Run(c, gx, gz)) { m3Act(c, t, ARK_TACT_RETREAT, gx, gz); printf(TAC ": chr 0x%x wounded (%.1f of %.1f) - falls back %.0f auth\n", (u32)(u16)c->chrnum, c->damage, c->maxdamage, distTo(c, gx, gz)); return 1; }
        }
        printf(TAC ": chr 0x%x wounded - nowhere to fall back, goes down where he is\n", (u32)(u16)c->chrnum);
        t->m3Cover = 1; t->cfx = bx; t->cfz = bz; t->holdT = 300;
        chrStopFiring(c); if (!check_if_able_to_then_kneel(c)) stand(c);
        return 1;
    }
    /* #1 the reload behind cover (crates / pillars / door frames: anything the BG ray hits between him and Bond) */
    if (t->reloadPending && d > 90.0f && !t->m3Cover) {
        if (findCover(c, bx, by, bz, &cx, &cz) && m3Run(c, cx, cz)) {
            m3Act(c, t, ARK_TACT_COVER, cx, cz); t->afterAct = 1;
            G.st.coverReloads++; say(c, ARK_CALL_COVERME);
            printf(TAC ": chr 0x%x reloads behind cover %.0f auth away\n", (u32)(u16)c->chrnum, distTo(c, cx, cz));
            return 1;
        }
        G.st.coverNone++;
        return 0;   /* no cover near: the reload where he stands (as M2) */
    }
    /* #33 Bond in arm's reach: out of his reach first */
    if (d < M3_EVADE_R && t->evadeT <= 0 && (m3Melee() || m3Fired(t) || t->blockKind == 2)) {   /* gun: after a burst, or a comrade on his line; cover in the line = the M2 side step (no evasion instead of the round) */
        s32 w = getCurrentPlayerWeaponId(GUNRIGHT);
        t->evadeT = 200;
        if (m3SpotAway(c, bx, bz, 50.0f, 95.0f, &gx, &gz) && m3Run(c, gx, gz)) { m3Act(c, t, ARK_TACT_PUSH, gx, gz); t->m3Last = 100 + 33; G.st.evades++; printf(TAC ": chr 0x%x Bond in arm's reach (%s) - evades\n", (u32)(u16)c->chrnum, (w == ITEM_UNARMED || w == ITEM_KNIFE) ? "hand to hand" : "gun"); return 1; }
        if (c->actiontype != ACT_SIDESTEP) {
            t->act = ARK_TACT_SIDESTEP; t->actT = 0;
            chrlvSideStepAnimationRelated(c, (randomGetNext() & 1) ? GUNLEFT : GUNRIGHT);
            t->m3Moves++; t->m3Last = 100 + 33;
            G.st.evades++; printf(TAC ": chr 0x%x Bond in arm's reach - side step\n", (u32)(u16)c->chrnum);
            return 1;
        }
    }
    /* #31 flanked in cover: Bond came round it - new cover against his new side */
    if (t->m3Cover && t->seeNow && t->flankT <= 0) {
        f32 a1 = atan2f(t->cfx - ax, t->cfz - az), a2 = atan2f(bx - ax, bz - az);
        if (fabsf(wrapPi(a2 - a1)) * DEG > M3_FLANK_DEG) {
            t->flankT = 240; G.st.reCovers++;
            say(c, ARK_CALL_FLANKED);
            t->m3Cover = 0;
            if (findCover(c, bx, by, bz, &cx, &cz) && m3Run(c, cx, cz)) {
                m3Act(c, t, ARK_TACT_COVER, cx, cz); t->afterAct = 0;
                printf(TAC ": chr 0x%x flanked in cover (%.0f deg) - new cover\n", (u32)(u16)c->chrnum, fabsf(wrapPi(a2 - a1)) * DEG);
                return 1;
            }
            printf(TAC ": chr 0x%x flanked in cover (%.0f deg) - no new cover, turns to fight\n", (u32)(u16)c->chrnum, fabsf(wrapPi(a2 - a1)) * DEG);
            return 0;
        }
    }
    /* #11 weapon roles: an SMG pushes up, a rifle keeps the middle range; a high post never comes down to push */
    if (t->seeNow && !t->blockKind && t->holdT <= 0) {
        if (cls == 2 && d > M3_PUSH_FAR && t->pushT <= 0 && m3Fired(t) && !m3High(c, by)) {
            f32 st = d - M3_PUSH_TO, ux = (bx - ax) / d, uz = (bz - az) / d;
            if (st > 140.0f) st = 140.0f;
            t->pushT = 360;
            gx = ax + ux * st; gz = az + uz * st;
            if (arkAiCanStep(c, gx, gz) && !arkTacHazardNear(gx, gz, M3_HAZ_R) && m3Run(c, gx, gz)) {
                m3Act(c, t, ARK_TACT_PUSH, gx, gz); G.st.pushes++; say(c, ARK_CALL_PUSH);
                printf(TAC ": chr 0x%x SMG at %.0f auth - pushes up %.0f\n", (u32)(u16)c->chrnum, d, st);
                return 1;
            }
        }
        if ((cls == 3 || cls == 5) && d < M3_RIFLE_NEAR && t->rangeT <= 0 && m3Fired(t)) {
            t->rangeT = 300;
            if (m3SpotAway(c, bx, bz, 60.0f, 130.0f, &gx, &gz) && m3Run(c, gx, gz)) { m3Act(c, t, ARK_TACT_PUSH, gx, gz); t->m3Last = 100 + 11; G.st.rangeBacks++; printf(TAC ": chr 0x%x rifle at %.0f auth - keeps the middle range\n", (u32)(u16)c->chrnum, d); return 1; }
        }
    }
    /* #47 the high ground: a higher stock pad close by and not past Bond - he climbs there by route (then holds it) */
    if (t->highT <= 0 && t->seeNow && t->lastRoundT && t->lastRoundT >= t->combatT0 && !m3High(c, by) && (by - (ay - 22.0f)) < 40.0f && d > 120.0f) {   /* after his first round in this fight (not only within 5 s of it: a comrade on his line for long is a reason to go up), not instead of it */
        t->highT = 90;   /* no pad / no route from here: he looks again shortly (positions change in a fight) */
        f32 hy = 0;
        if (m3HighSpot(c, bx, bz, d, &gx, &hy, &gz)) {
            if (plotTo(c, gx, hy, gz, SPEED_RUN)) {
                t->highT = 900;
                m3Act(c, t, ARK_TACT_CLIMB, gx, gz); G.st.climbs++; say(c, ARK_CALL_CLIMB);
                printf(TAC ": chr 0x%x takes the high ground %.0f auth off, %.0f up\n", (u32)(u16)c->chrnum, distTo(c, gx, gz), hy - (ay - 22.0f));
                return 1;
            }
            t->highT = 300; t->highNoRoute++; printf(TAC ": chr 0x%x high pad %.0f auth off - no route up\n", (u32)(u16)c->chrnum, distTo(c, gx, gz));
        }
        G.st.climbNone++;
    }
    /* #36 standing at a drum / gas tank in a fight: away from it */
    if (t->seeNow && t->hazT <= 0 && arkTacHazardNear(ax, az, 60.0f)) {
        t->hazT = 300;
        if (findCover(c, bx, by, bz, &cx, &cz) && m3Run(c, cx, cz)) {
            m3Act(c, t, ARK_TACT_COVER, cx, cz); t->afterAct = 0; G.st.hazardMoves++; say(c, ARK_CALL_HAZARD);
            printf(TAC ": chr 0x%x next to an explosive object - moves off\n", (u32)(u16)c->chrnum);
            return 1;
        }
    }
    /* #34 Bond holed up out of sight close to his last known spot: a grenade to flush him (only a soldier the setup gave grenades) */
    if (!t->seeNow && t->hasLk && t->lostT > 30 && t->flushT <= 0 && c->grenadeprob > 0) {
        f32 dl = distTo(c, t->lkx, t->lkz), bl = sqrtf((bx - t->lkx) * (bx - t->lkx) + (bz - t->lkz) * (bz - t->lkz));
        if (dl > 150.0f && dl < 600.0f && bl < 150.0f) {
            u8 gp = c->grenadeprob;
            t->flushT = 900; c->grenadeprob = 255;
            if (actor_draws_throws_grenade_at_player_if_possible(c)) {
                c->grenadeprob = gp; G.st.flushes++; say(c, ARK_CALL_FLUSH);
                printf(TAC ": chr 0x%x flushes Bond out with a grenade (%.0f auth)\n", (u32)(u16)c->chrnum, dl);
                return 1;
            }
            c->grenadeprob = gp;
        }
    }
    return 0;
}
/* #43 calm: a door he opened himself and walked through is pulled shut behind him (not with Bond near it, not on a comrade) */
static void m3CloseBehind(ChrRecord *c, Tac *t)
{
    s32 i, n, ot, now = g_GlobalTimer;
    f32 ax, ay, az, bx, by, bz, s = sc();
    if (((now + (s32)t->num) & 15) != 0 || reacting(c)) return;
    authOf(c, &ax, &ay, &az); bondFeet(&bx, &by, &bz);
    n = arkEnvDoorCount();
    for (i = 0; i < n; i++) {
        f32 x, y, z, d; s32 j, busy = 0;
        if (arkEnvDoorOpener(i, &ot) != c->chrnum || now - ot < 45) continue;
        if (!arkEnvDoorAt(i, &x, &y, &z, NULL) || fabsf(y - (ay - 22.0f)) > 100.0f) continue;
        d = distTo(c, x, z);
        if (d < 30.0f || d > 75.0f) continue;
        if ((bx - x) * (bx - x) + (bz - z) * (bz - z) < 250.0f * 250.0f) continue;
        for (j = 0; j < g_NumChrSlots && !busy; j++) {
            ChrRecord *o = &g_ChrSlots[j]; f32 ox, oz;
            if (o == c || !o->model || !o->prop || chrIsDead(o)) continue;
            ox = o->prop->pos.x / s - x; oz = o->prop->pos.z / s - z;
            busy = ox * ox + oz * oz < 45.0f * 45.0f;
        }
        if (busy) continue;
        arkEnvDoorClose(i); t->doorCloses++; G.st.doorCloses++;
        printf(TAC ": chr 0x%x pulls the door shut behind him (%.0f auth)\n", (u32)(u16)c->chrnum, d);
        return;
    }
}
/* #17 a search route through a door: he stops at the frame (the door between him and the spot), looks it over, then goes in carefully */
static s32 m3Door(ChrRecord *c, Tac *t, s32 dt)
{
    s32 i, n;
    f32 ax, ay, az;
    if (t->doorT > 0) {
        t->doorT -= dt;
        turnToward(c, t->lkx, t->lkz, TURN_SUSP * dt);
        if (t->doorT > 0) return 1;
        if (plotTo(c, t->lkx, t->lky, t->lkz, SPEED_WALK)) { t->goalOn = 1; t->gx = t->lkx; t->gz = t->lkz; }
        t->stT = 0;
        return 1;
    }
    if (!moving(c) || reacting(c) || ((g_GlobalTimer + (s32)t->num) % 6) != 0) return 0;
    authOf(c, &ax, &ay, &az);
    n = arkEnvDoorCount();
    for (i = 0; i < n; i++) {
        f32 x, y, z, fr, dd, dl;
        if (t->doorRef == i + 1 || (i < 32 && (t->doorMask >> i) & 1u) || t->doorN >= 3 || !arkEnvDoorAt(i, &x, &y, &z, &fr)) continue;   /* each door once per search spot, at most 3 (two doors on a back-and-forth route checked in turn kept the search alive for ever) */
        if (fabsf(y - ay) > 120.0f) continue;
        dd = distTo(c, x, z);
        if (dd > 70.0f || dd < 20.0f) continue;
        dl = distTo(c, t->lkx, t->lkz);
        if (dl < dd + 40.0f || fabsf(offAngle(c, x, z)) * DEG > 60.0f) continue;   /* the spot lies beyond the door, the door ahead of him */
        t->doorRef = i + 1; t->doorT = 50; t->doorChecks++; G.st.doorChecks++; t->doorN++; if (i < 32) t->doorMask |= 1u << i;
        chrStopFiring(c); stand(c);
        say(c, ARK_CALL_DOORCHK);
        printf(TAC ": chr 0x%x door %d on the way (%.0f auth, open %.2f) - stops at the frame and checks it\n", (u32)(u16)c->chrnum, i, dd, fr);
        return 1;
    }
    return 0;
}
f32 portArkTacAccuracy(ChrRecord *c);
static s32 roleChr(const ChrRecord *c);
#include "port_ark_ai_tac_m4.inc"   /* M4: squad tactics, roles, alarms, routines */
static s32 extWait(ChrRecord *c, Tac *t, s32 dt)
{
    if (!t->extT) return 0;
    t->extT += dt;
    if (c->actiontype == ACT_ANIM && t->extT < 150) return 1;
    if (c->actiontype == ACT_ANIM) stand(c);
    t->extT = 0;
    return 0;
}
void portArkTacTick(ChrRecord *c)
{
    Tac *t = tacOf(c);
    s32 now = g_GlobalTimer, dt, near, hitNow = 0, seeNow;
    f32 bx, by, bz;
    if (!t || dying(c) || !haveBond()) return;
    dt = t->lastT ? now - t->lastT : 1;
    if (dt < 1) dt = 1;
    if (dt > 20) dt = 20;
    t->lastT = now;
    t->stT += dt; t->perT += dt; t->sinceConfirm += dt;
    if (t->stepCd > 0) t->stepCd -= dt;
    if (t->ownAtkT > 0 && (t->ownAtkT -= dt) < 0) t->ownAtkT = 0;
    if (t->backT > 0 && (t->backT -= dt) < 0) t->backT = 0;
    if (t->st != ARK_TAC_COMBAT) t->ownAtkT = 0;
    if (t->duckCd > 0) t->duckCd -= dt;
    if (t->spreadCd > 0) t->spreadCd -= dt;
    if (t->pauseT > 0) t->pauseT -= dt;
    if (t->turnFast > 0) t->turnFast -= dt;
    /* suppression: hits and the stock near-miss flag (Bond's rays are counted in portArkTacPlayerRound) */
    if (c->numarghs != t->arghs) {
        if (c->numarghs > t->arghs) { t->supp += 0.4f; G.st.hits++; hitNow = 1; }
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
    if (arkTacM4On()) m4Timers(c, t, dt);
    if (arkTacM3On() && m3Pre(c, t, dt)) return;   /* M3 #10: a grenade / mine first */
    if (arkTacM3On() && calm(t)) m3CloseBehind(c, t);   /* M3 #43 */

    /* t964u: hit without seeing Bond - the shot's direction, no X-ray (anything but a fight in view) */
    if (hitNow && t->st != ARK_TAC_SURPRISE && !(t->st == ARK_TAC_COMBAT && t->seeNow)) {
        seeNow = lineToBond(c, 0) && !smokeToBond(c) && fabsf(offAngle(c, bx, bz)) * DEG <= CONE_DEG;
        if (seeNow) { if (t->st != ARK_TAC_COMBAT) confirm(c, t, 0, "hit, Bond in view"); else noteSeen(t); }
        else shotFrom(c, t);
        if (t->st != ARK_TAC_COMBAT) return;
    }

    switch (t->st) {
    case ARK_TAC_IDLE:
    case ARK_TAC_COOL:
        if (c->actiontype == ACT_ATTACK || c->actiontype == ACT_ATTACKWALK || c->actiontype == ACT_ATTACKROLL || near) {
            /* the stock script went for Bond anyway (shot at / an alarm list): in the fight only with Bond in view */
            f32 bx, by, bz; s32 edge; bondFeet(&bx, &by, &bz);
            edge = fabsf(offAngle(c, bx, bz)) * DEG > SIDE_DEG && distBond(c) >= CONFIRM_NEAR && !hitNow;
            if (lineToBond(c, 0) && !edge) confirm(c, t, 0, "stock attack");
            else if (lineToBond(c, 0)) {   /* Bond only at the edge of his view: the stock script's alarm does not skip the turn (M2 #25) */
                chrStopFiring(c); stand(c); enterSusp(c, t, bx, by, bz, "stock alarm, Bond at the edge of his view - turns first");
            }
            else { chrStopFiring(c); stand(c); if (t->hasLk) searchAt(c, t, t->lkx, t->lky, t->lkz, ARK_CALL_MOVE, "stock alarm, no sight"); else shotFrom(c, t); }
            break;
        }
        if (t->st == ARK_TAC_COOL && (t->coolT += dt) > COOL_TIME) { G.st.coolExit++; t->relayGen = 0; enterIdle(c, t, -1, 0.1f, "cooled down"); break; }
        if (arkTacM4On()) m4Idle(c, t, dt);   /* M4 #12 #49 #50 */
        break;
    case ARK_TAC_SUSP: {
        f32 d;
        if (reacting(c)) break;
        if (t->flinch) {   /* M2 #22: the flinch, then the turn */
            t->flinchT += dt;
            if ((c->actiontype != ACT_ANIM && t->flinchT > 6) || t->flinchT > 40) { if (c->actiontype == ACT_ANIM) stand(c); t->flinch = 0; }
            else break;
        }
        if (c->actiontype == ACT_STAND || c->actiontype == ACT_KNEEL) turnToward(c, t->sx, t->sz, (t->turnFast > 0 ? TURN_SURPRISE : TURN_SUSP) * dt);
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
            stand(c);
            if (!extOnce(c, PORT_ANIMEXT_GUARD_LOOKAROUND, 1.0f)) chrlvActorLookFlustered(c);
            t->look = 1; t->lookT = 0;
        }
        if (t->look && (t->lookT += dt) > SUSP_LOOK) { if (t->stimPrio >= 3) enterCool(c, t, ARK_CALL_CLEAR, "nothing found"); else enterIdle(c, t, ARK_CALL_CLEAR, 0.15f, "nothing found"); break; }
        if (t->stT > SUSP_MAX) { if (t->stimPrio >= 3) enterCool(c, t, ARK_CALL_CLEAR, "gave up"); else enterIdle(c, t, ARK_CALL_CLEAR, 0.15f, "gave up"); }
        break;
    }
    case ARK_TAC_SURPRISE: {
        f32 step;
        t->surpriseTicks += dt;
        if (reacting(c)) { enterCombat(c, t, "hit while startled"); break; }
        step = turnToward(c, bx, bz, TURN_SURPRISE * dt) / (f32)dt * DEG;
        if (step > t->maxTurnSurprise) t->maxTurnSurprise = step;
        if (t->stT >= t->surpriseLen) {
            if (c->actiontype == ACT_SURPRISED) stand(c);
            noteSeen(t);
            enterCombat(c, t, "startle over");
        }
        break;
    }
    case ARK_TAC_COMBAT:
        if (!t->seeNow) t->lostT += dt;
        if (portArkTacFireDbg(c) && (now / 15) != ((now - dt) / 15))
            printf(TAC ": dbg chr 0x%x %.0f auth: action %d see %d block %d fire %d act %d own %d hidden 0x%x seen %d ago pause %d mag %d/%d\n", (u32)(u16)c->chrnum, distBond(c), c->actiontype,
                   t->seeNow, t->blockKind, t->fireClear, t->act, t->ownAtkT, (u32)c->hidden, now - c->seen_bond_time, t->pauseT, t->magN, t->magMax);
        t->blockedT = (t->blockKind && t->blockKind != 3 && t->lostT < LOST_SEARCH) ? t->blockedT + dt : 0;
        /* Bond in view with a free line but the stock script is not shooting (still walking a route / standing, or a tactical move): engage */
        if (t->seeNow && !t->blockKind && t->act == ARK_TACT_NONE && moving(c) && c->actiontype != ACT_ATTACKWALK && !reacting(c) && distBond(c) < 90.0f) {
            /* t962u: still walking his route to the noise with Bond in clear view close ahead - stop short and fight from there (not walk into him) */
            printf(TAC ": chr 0x%x stops %.0f auth short of Bond - fights from here\n", (u32)(u16)c->chrnum, distBond(c));
            chrStopFiring(c); actor_aim_at_actor(c, TARGET_BOND, 0); t->ownAtkT = 240; t->engageT = 0;   /* (4 s: the stock noise walk must not resume and walk him into Bond - m3s23/24 noise) */
            break;
        }
        if (t->seeNow && !t->blockKind && !reacting(c) && t->act < ARK_TACT_COVER && c->actiontype != ACT_ATTACK && c->actiontype != ACT_ATTACKWALK && c->actiontype != ACT_ATTACKROLL &&   /* M3 moves (cover / fall back / evade / push) run to the end, then he aims */
            c->actiontype != ACT_ANIM && c->actiontype != ACT_SIDESTEP && c->actiontype != ACT_JUMPOUT) {
            if ((t->engageT += dt) > (distBond(c) < 120.0f ? 12 : 40)) {   /* close: no long wait */
                t->engageT = 0;
                if (distBond(c) < 50.0f && backOff(c, t)) break;   /* walked right into Bond (a noise at his spot): no stock attack starts at arm's length - a step back, then fire */
                printf(TAC ": chr 0x%x sees Bond and is not shooting (action %d) - engages\n", (u32)(u16)c->chrnum, c->actiontype);
                chrStopFiring(c); actor_aim_at_actor(c, TARGET_BOND, 0); t->act = ARK_TACT_NONE;
                t->ownAtkT = 240;   /* the stock script kept walking him to the heard spot (into Bond, no round): it rests while he fights */
            }
        } else if (!t->seeNow || c->actiontype == ACT_ATTACK || c->actiontype == ACT_ATTACKWALK || c->actiontype == ACT_ATTACKROLL) t->engageT = 0;   /* a comrade / cover flickering across the line no longer restarts the count (he stood beside Bond without a round) */
        /* the stock attack stalls (aim held, no round) with Bond in sight and a free line: restart it (seen over heights / at close range on the Dam) */
        if (c->actiontype == ACT_ATTACK && t->seeNow && !t->blockKind && t->fireClear && t->act == ARK_TACT_NONE && t->pauseT <= 0 && !t->reloadPending && now - t->lastRoundT > (distBond(c) < 60.0f ? 45 : 75)) {
            if ((t->atkStallT += dt) > (distBond(c) < 60.0f ? 45 : 75)) {   /* at point blank the wait is shorter */
                t->atkStallT = 0;
                printf(TAC ": chr 0x%x attack stalled (no round in %d ticks, line clear) - re-aims\n", (u32)(u16)c->chrnum, t->lastRoundT ? now - t->lastRoundT : -1);
                if (distBond(c) < 70.0f && backOff(c, t)) break;   /* close in: the stock aim never releases at this range - a step back, then fire */
                if (distBond(c) < 70.0f && c->actiontype != ACT_SIDESTEP && t->stepCd <= 0) { startSidestep(c, t); t->blockedT = 0; break; }   /* no room behind him: a step aside changes the angle, then fire */
                chrStopFiring(c); actor_aim_at_actor(c, TARGET_BOND, 0); t->ownAtkT = 240;
                break;
            }
        } else if (c->actiontype != ACT_ATTACK || now - t->lastRoundT <= 75) t->atkStallT = 0;   /* (a comrade / cover flickering across the line only pauses the count: m3s20 dam noise, 0x1 stalled 240 ticks) */
        if (arkTacM4On() && m4Pre(c, t, dt)) break;      /* M4: cover fire, backup, marking, an empty hand */
        if (arkTacM3On() && m3Combat(c, t, dt)) break;   /* M3: cover, wounds, reach, flanks, roles, hazards, flushing */
        if (arkTacM4On() && m4Combat(c, t, dt)) break;   /* M4: flanking, the alarm, grenades */
        if (t->act != ARK_TACT_NONE) { tickAct(c, t, dt); break; }
        if (reacting(c) || c->actiontype == ACT_ANIM) break;
        if (t->reloadPending) startReload(c, t);
        else if (t->supp >= SUPP_DUCK && t->duckCd <= 0 && !m3Blind(t)) startDuck(c, t);   /* M3 #32: Bond just gone behind cover - blind fire first, the duck after */
        else if (t->lostT > LOST_SEARCH + (now - t->smokeT < 120 ? 120 : 0)) enterSearch(c, t, ARK_CALL_MOVE, "lost sight");
        else if (t->blockedT > BLOCK_STEP && t->stepCd <= 0) { startSidestep(c, t); t->blockedT = 0; }
        else if (t->spreadCd <= 0 && t->seeNow) trySpread(c, t, slotOf(c));
        break;
    case ARK_TAC_SEARCH:
        if (tacDbgOn() && (now / 30) != ((now - dt) / 30))
            printf(TAC ": dbg search chr 0x%x stT %d look %d walk %d goal %d cover %d door %d ext %d moving %d react %d action %d dist %.0f\n", (u32)(u16)c->chrnum, t->stT, t->look, t->walk, t->goalOn, t->cover, t->doorT, t->extT, moving(c), reacting(c), c->actiontype, distTo(c, t->lkx, t->lkz));
        if (reacting(c)) break;
        if (extWait(c, t, dt)) break;
        if (t->cover == 3) startCover(c, t, t->lkx, t->lky, t->lkz);
        if (t->cover == 1) {   /* running to cover */
            t->coverT += dt;
            if (distTo(c, t->cx, t->cz) < 15.0f || (!moving(c) && t->coverT > 20) || t->coverT > 180) {
                chrStopFiring(c); if (!check_if_able_to_then_kneel(c)) stand(c);
                t->cover = 2; t->coverT = 0;
            }
            break;
        }
        if (t->cover == 2) {   /* down in cover, watching the spot */
            t->coverT += dt;
            if (c->actiontype == ACT_STAND || c->actiontype == ACT_KNEEL) turnToward(c, t->lkx, t->lkz, (t->turnFast > 0 ? TURN_SURPRISE : TURN_SUSP) * dt);
            if (t->coverT < 150) break;
            if (arkTacM3On() && m3High(c, t->lky)) { G.st.holdsHigh++; say(c, ARK_CALL_HIGH); enterCool(c, t, -1, "held his high post"); break; }   /* M3 #11 #47: a tower / gallery guard keeps the height */
            t->cover = 0; t->stT = 0;
            stand(c);
            if (distTo(c, t->lkx, t->lkz) > 25.0f && plotTo(c, t->lkx, t->lky, t->lkz, SPEED_WALK)) { t->goalOn = 1; t->gx = t->lkx; t->gz = t->lkz; }   /* carefully */
            break;
        }
        if (moving(c) && !t->look && distTo(c, t->lkx, t->lkz) >= 30.0f) {   /* he "walks" but does not get anywhere (a body / an object in the way): re-plot once, then watch the spot */
            f32 ax, ay, az;
            authOf(c, &ax, &ay, &az);
            if (t->srProgT == 0) { t->srPx = ax; t->srPz = az; }
            if ((t->srProgT += dt) >= (t->walk < 8 ? 90 : 150)) {   /* the first stall only re-plots (90 ticks); watching the spot / giving up needs 150 (queues at doors, m3s22 arkai LKP) */
                if (sqrtf((ax - t->srPx) * (ax - t->srPx) + (az - t->srPz) * (az - t->srPz)) < 8.0f) {
                    printf(TAC ": chr 0x%x walks on the spot (search spot %.0f auth) - %s\n", (u32)(u16)c->chrnum, distTo(c, t->lkx, t->lkz), t->walk < 8 ? "tries another way" : t->walk >= 10 ? "gives up" : "watches it");
                    chrStopFiring(c); stand(c); t->goalOn = 0;
                    if (t->walk < 8) {   /* a body in the way (a comrade standing in the corridor / door): one step round it, then the route again */
                        f32 dx = t->lkx - ax, dz = t->lkz - az, l = sqrtf(dx * dx + dz * dz), px, pz; s32 k;
                        if (l > 1.0f) {
                            px = -dz / l; pz = dx / l;
                            for (k = 0; k < 2; k++) {
                                f32 sg = (((s32)t->num + k) & 1) ? 1.0f : -1.0f, sx = ax + px * 45.0f * sg, sz = az + pz * 45.0f * sg;
                                if (arkAiCanStep(c, sx, sz) && m3Run(c, sx, sz)) { printf(TAC ": chr 0x%x is stuck on the way - steps round it\n", (u32)(u16)c->chrnum); t->walk = 0; t->stT = 0; t->srProgT = 0; break; }
                            }
                            if (k < 2) break;
                        }
                    }
                    if (t->walk < 8) { if (arkAiCanStep(c, t->lkx, t->lkz)) { t->walk = 8; t->stT = 31; } else { t->walk = 0; t->stT = 11; } }   /* open floor to the spot: the straight run (below), else a new route */
                    else if (t->walk >= 10) { t->srProgT = 0; if (arkTacM4On()) m4Relay(c, t); enterCool(c, t, ARK_CALL_LOST, "search spot out of reach"); break; }   /* watched it once already: the search is over */
                    else { t->walk = 10; t->cover = 2; t->coverT = 0; t->srProgT = 0; break; }
                }
                t->srProgT = 0;
            }
        } else t->srProgT = 0;
        if (arkTacM3On() && m3Door(c, t, dt)) break;   /* M3 #17: a door on the way - stops at the frame, checks it, then in */
        if (!t->look && t->walk == 0 && t->stT > 10 && !moving(c) && distTo(c, t->lkx, t->lkz) >= 30.0f) {   /* the new spot came while he was in a clip (radio / side step): no route was plotted - plot it now, once */
            f32 fy = 0;
            t->walk = 8;
            if (tileAt(t->lkx, t->lky, t->lkz, &fy) || tileAt(t->lkx, t->lky + 40.0f, t->lkz, &fy)) {
                if (plotTo(c, t->lkx, t->lky, t->lkz, SPEED_RUN)) { t->goalOn = 1; t->gx = t->lkx; t->gz = t->lkz; printf(TAC ": chr 0x%x re-plots to the search spot (%.0f auth)\n", (u32)(u16)c->chrnum, distTo(c, t->lkx, t->lkz)); break; }
            }
            if (!arkAiCanStep(c, t->lkx, t->lkz)) {   /* no way over there: he holds and watches the spot (then tries again at a walk) */
                printf(TAC ": chr 0x%x no route to the search spot (%.0f auth) - watches it\n", (u32)(u16)c->chrnum, distTo(c, t->lkx, t->lkz));
                t->cover = 2; t->coverT = 0; break;
            }
        }
        if (!t->look && t->walk < 9 && t->stT > 30 && !moving(c) && distTo(c, t->lkx, t->lkz) >= 30.0f && arkAiCanStep(c, t->lkx, t->lkz)) {
            coord3d to; f32 fy = 0; StandTile *tl = tileAt(t->lkx, t->lky, t->lkz, &fy);   /* the waypoint route ended short: the last bit straight */
            t->walk = 9;
            if (tl) { to.x = t->lkx * sc(); to.y = fy; to.z = t->lkz * sc(); sub_GAME_7F024CF8(c, &to); G.st.straightRuns++; break; }
        }
        if (!t->look && (distTo(c, t->lkx, t->lkz) < 30.0f || (t->stT > 30 && !moving(c)))) {
            stand(c);
            if (!extOnce(c, PORT_ANIMEXT_GUARD_LOOKAROUND, 1.0f)) chrlvActorLookFlustered(c);
            t->look = 1; t->lookT = 0;
        }
        if (t->look && (t->lookT += dt) > SEARCH_LOOK) {
            f32 v = sqrtf(t->lkvx * t->lkvx + t->lkvz * t->lkvz);
            if (arkTacM3On() && !t->pursued && v > 0.4f) {   /* M3 #24: he was running - on along his course once more */
                f32 nx = t->lkx + t->lkvx / v * M3_PURSUE, nz = t->lkz + t->lkvz / v * M3_PURSUE;
                t->pursued = 1;
                if (tileAt(nx, t->lky, nz, NULL)) {
                    G.st.pursuits++;
                    printf(TAC ": chr 0x%x search over - pursues along Bond's course (%.0f auth on)\n", (u32)(u16)c->chrnum, M3_PURSUE);
                    searchAt(c, t, nx, t->lky, nz, ARK_CALL_PURSUE, "pursuit");
                    break;
                }
            }
            if (arkTacM4On()) m4Relay(c, t);   /* M4 #39 */
            enterCool(c, t, ARK_CALL_LOST, "search over"); break;
        }
        if (t->stT > SEARCH_MAX) { if (arkTacM4On()) m4Relay(c, t); enterCool(c, t, ARK_CALL_LOST, "search timed out"); }
        break;
    case ARK_TAC_SECURE: {   /* M2 #23 */
        f32 d;
        if (reacting(c)) break;
        if (extWait(c, t, dt)) break;
        t->secT += dt;
        d = distTo(c, t->sx, t->sz);
        if (!t->walk) {
            f32 ax, ay, az, k;
            authOf(c, &ax, &ay, &az);
            k = (d - SECURE_SHORT) / d;
            t->gx = ax + (t->sx - ax) * k; t->gz = az + (t->sz - az) * k;
            if (plotTo(c, t->gx, t->sy, t->gz, SPEED_RUN) || plotTo(c, t->sx, t->sy, t->sz, SPEED_RUN)) { t->walk = 1; t->goalOn = 1; } else t->walk = 2;
        }
        if (t->walk == 1 && (d < SECURE_SHORT || distTo(c, t->gx, t->gz) < 20.0f || seePoint(c, t->sx, t->sy, t->sz) || (!moving(c) && t->secT > 40))) {
            chrStopFiring(c); if (!check_if_able_to_then_kneel(c)) stand(c);
            t->walk = 2;
        }
        if (t->walk == 2 && (c->actiontype == ACT_STAND || c->actiontype == ACT_KNEEL)) turnToward(c, t->sx, t->sz, TURN_SUSP * dt);
        if (t->secT > SECURE_HOLD + 240) enterCool(c, t, -1, "covered the way in");
        break;
    }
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
    if (!playerSilenced()) radiusW *= LOUD_HEAR_X;   /* M2 #48: an unsilenced gun carries much further than the stock alert radius */
    if (distW >= radiusW) return 1;   /* out of earshot: nothing (as stock) */
    bondFeet(&bx, &by, &bz);
    if (t->st == ARK_TAC_COMBAT || t->st == ARK_TAC_SURPRISE) { if (!t->seeNow) { t->lkx = bx; t->lky = by; t->lkz = bz; t->hasLk = 1; } return 0; }
    if (!playerSilenced() && distW < 0.5f * radiusW) {   /* a loud shot close by: he knows where it came from */
        G.st.hearLoud++;
        if (stim(c, t, ARK_EV_LOUD, bx, by, bz, "a loud shot nearby")) chrlvAlertGuardToPlayerPosition(c);
        return 1;
    }
    if (t->st == ARK_TAC_SUSP && t->stT < 60) return 1;   /* a fresh suspicion: one spot, not a new jitter every field */
    G.st.hearQuiet++;
    d = distBond(c);
    j = d * 0.25f; if (j > 100.0f) j = 100.0f;
    bx += ((f32)(randomGetNext() % 2001) / 1000.0f - 1.0f) * j;
    bz += ((f32)(randomGetNext() % 2001) / 1000.0f - 1.0f) * j;
    if (calm(t) || t->st == ARK_TAC_SUSP || t->st == ARK_TAC_SECURE) stim(c, t, ARK_EV_QUIET, bx, by, bz, playerSilenced() ? "a silenced shot" : "a distant shot");
    return 1;
}
/* GE_ARK_TACDBG=1: fire diagnostics for layer chrs within 90 auth of Bond (dev only) */
s32 portArkTacFireDbg(ChrRecord *c)
{
    static s32 on = -1;
    if (on < 0) { const char *e = getenv("GE_ARK_TACDBG"); on = e && e[0] == '1'; }
    return on && tacOf(c) && distBond(c) < 260.0f;
}
static s32 m3Blind(const Tac *t)
{
    return arkTacM3On() && t->st == ARK_TAC_COMBAT && !t->seeNow && t->supp >= M3_BLIND_SUPP && t->hasLk && t->lostT < 60 && t->blockKind != 2 && t->blockKind != 3 && t->act == ARK_TACT_NONE; }
s32 portArkTacHoldFire(ChrRecord *c, s32 hand)
{
    Tac *t = tacOf(c);
    (void)hand;
    if (!t || dying(c)) return 0;
    switch (t->st) {
    case ARK_TAC_IDLE: case ARK_TAC_COOL: return 0;   /* flips to combat next tick (stock attack) */
    case ARK_TAC_COMBAT:
        if (t->act != ARK_TACT_NONE) { G.st.roundsHeldAct++; return 1; }
        if (!t->seeNow && t->hasLk && g_GlobalTimer - t->smokeT < 30 && t->lostT < 300) return 0;   /* M2 #29: rough fire into the smoke */
        if (t->blockKind == 3) { G.st.roundsHeldGlass++; return 1; }   /* M2 #26: glass / a grate - he sees him, the round waits */
        if (m3Blind(t)) return 0;   /* M3 #32: pinned down, Bond just gone behind cover: blind fire at the spot (never through a comrade) */
        if (!t->seeNow || t->blockKind) { G.st.roundsHeldLine++; return 1; }
        if (t->pauseT > 0 && !(t->cfT > 0 && arkTacM4On())) { G.st.roundsHeldBurst++; return 1; }   /* M4 #38: covering a comrade's reload - no rest */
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
    if (!t->seeNow && g_GlobalTimer - t->smokeT < 30) { t->roundsSmoke++; G.st.roundsSmoke++; }
    else if (m3Blind(t)) G.st.blindRounds++;
    else if (t->blockKind || !t->seeNow) { t->roundsBlocked++; G.st.roundsBlockedFired++; }
    if (t->lastRoundT && now - t->lastRoundT > 40) t->burstN = 0;   /* a natural gap ended the burst */
    if (t->burstN == 0 && !s_testQuiet) {   /* M2 #48: a comrade's burst is a loud noise for the guards around him (they move up and see for themselves) */
        f32 ax, ay, az; s32 j, me = slotOf(c);
        authOf(c, &ax, &ay, &az);
        for (j = 0; j < g_NumChrSlots && j < TSLOTS; j++) {
            ChrRecord *o = &g_ChrSlots[j]; Tac *u; f32 ox, oy, oz;
            if (j == me || !(u = tacAt(j)) || u->st == ARK_TAC_COMBAT || u->st == ARK_TAC_SURPRISE || dying(o)) continue;
            authOf(o, &ox, &oy, &oz);
            if (fabsf(oy - ay) > 200.0f || (ox - ax) * (ox - ax) + (oz - az) * (oz - az) > COMRADE_FIRE_R * COMRADE_FIRE_R) continue;
            if (u->comFireT && now - u->comFireT < 120) continue;   /* one comrade-gunfire cue per ~2 s: every burst re-planned his route and reset the search (he stood still) */
            {   /* where the comrade is shooting at (he sees the direction, not the man): Bond, roughly */
                f32 bx, by, bz, j = distBond(o) * 0.25f;
                if (j > 150.0f) j = 150.0f;
                bondFeet(&bx, &by, &bz);
                bx += ((f32)(randomGetNext() % 2001) / 1000.0f - 1.0f) * j;
                bz += ((f32)(randomGetNext() % 2001) / 1000.0f - 1.0f) * j;
                if ((u->st == ARK_TAC_SEARCH || u->st == ARK_TAC_SUSP) && u->hasLk &&
                    (bx - u->lkx) * (bx - u->lkx) + (bz - u->lkz) * (bz - u->lkz) < 300.0f * 300.0f) continue;   /* already moving up to that area: keep the route (only a clearly new spot replaces it) */
                if (stim(o, u, ARK_EV_LOUD, bx, by, bz, "a comrade's gunfire")) u->comFireT = now;
            }
        }
    }
    t->lastRoundT = now;
    if (!t->burstMax) armGun(t, c);
    t->burstN++; t->magN++;
    if (t->burstN > t->maxBurst) t->maxBurst = t->burstN;
    if (t->burstN > G.st.maxBurst) G.st.maxBurst = t->burstN;
    if (t->burstN >= t->burstMax) {
        t->bursts++; G.st.bursts++;
        t->burstN = 0; t->pauseT = rnd(22, 40);
        if (arkTacM3On()) {   /* M3 #35: deliberate pauses - far off he rests longer, every third burst a re-aim */
            if (distBond(c) > 350.0f) { t->pauseT += rnd(25, 45); G.st.fireRests++; }
            if (++t->burstRow >= 3) { t->burstRow = 0; t->pauseT += rnd(40, 70); G.st.fireRests++; }
        }
        if (arkTacM4On()) m4BurstRest(c, t);   /* M4 #6 #38: elites rest shorter, covering fire hardly at all */
        armGun(t, c);
    }
    if (t->cfT > 0) { t->cfRounds++; G.st.coverFireRounds++; }
    if (t->magN >= t->magMax) t->reloadPending = 1;
}
f32 portArkTacAccuracy(ChrRecord *c)
{
    Tac *t = tacOf(c);
    f32 m;
    if (!t || t->st != ARK_TAC_COMBAT) return 1.0f;
    m = 1.0f - 0.6f * t->supp;
    if (t->sinceConfirm < 45) m *= 0.6f;
    if (!t->seeNow && g_GlobalTimer - t->smokeT < 30) m *= 0.15f;   /* M2 #29: blind into the smoke */
    if (m3Blind(t)) m *= 0.2f;   /* M3 #32 */
    if (arkTacM4On()) m *= m4Aim(c, t);   /* M4: aim settles while he tracks Bond, roles, a squad without its officer */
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
    if (calm(t)) {
        if (t->hasLk && g_GlobalTimer - t->lkT < 60 * 30) { G.st.lkpRedirects++; *ret = plotTo(c, t->lkx, t->lky, t->lkz, speed); return 1; }
        bondFeet(&bx, &by, &bz);
        d = distBond(c); j = d * 0.25f; if (j > 100.0f) j = 100.0f;
        bx += ((f32)(randomGetNext() % 2001) / 1000.0f - 1.0f) * j;
        bz += ((f32)(randomGetNext() % 2001) / 1000.0f - 1.0f) * j;
        G.st.lkpRedirects++;
        t->sentToBond++;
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
    f32 l, dist = 0.0f, s = sc(), ix, iy, iz;
    s32 room = 0, i, hitBg;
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
    hitBg = portCav15BgRay(&w0, &dir, 6000.0f * s, &dist, &room) && dist < 6000.0f * s;
    if (!hitBg) dist = 6000.0f * s;
    ix = (w0.x + dir.x * dist) / s; iy = (w0.y + dir.y * dist) / s; iz = (w0.z + dir.z * dist) / s;
    if (hitBg) arkEnvTrace(ix, iy, iz);   /* M2 #30: a hole that stays */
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
        else if (!(hitBg && mi < IMPACT_NOTICE)) continue;
        if (t->supp > 1.0f) t->supp = 1.0f;
        if (t->st != ARK_TAC_COMBAT && t->st != ARK_TAC_SURPRISE) {
            f32 bx, by, bz, j;
            if (m < NEAR_RAY) {   /* a round cracking past: he knows roughly where from */
                bondFeet(&bx, &by, &bz);
                j = distBond(c) * 0.15f;
                bx += ((f32)(randomGetNext() % 2001) / 1000.0f - 1.0f) * j;
                bz += ((f32)(randomGetNext() % 2001) / 1000.0f - 1.0f) * j;
                stim(c, t, ARK_EV_IMPACT, bx, by, bz, "a round past him");
            } else stim(c, t, ARK_EV_IMPACT, ix, iy, iz, "an impact close by");   /* M2 #22: also silenced */
        }
        if (g_GlobalTimer - t->bodyT > 60) {   /* M2 #4: his comrades see him under fire */
            f32 ax, ay, az;
            t->bodyT = g_GlobalTimer;
            authOf(c, &ax, &ay, &az);
            arkEnvPush(ARK_EV_COMRADE, ax, ay - 22.0f, az, c->chrnum);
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
        if (t->st == ARK_TAC_SUSP || t->st == ARK_TAC_SEARCH || t->st == ARK_TAC_SURPRISE || t->st == ARK_TAC_SECURE || t->act != ARK_TACT_NONE || c->actiontype == ACT_ANIM) {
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
    arkEnvFrame();
    if (arkTacM4On()) m4Frame();   /* M4: officers, chatter pairs, scientists */
    for (i = 0; g_ChrSlots && i < g_NumChrSlots && i < TSLOTS; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        if (arkAiIsTac(c)) {
            Tac *t;
            if (dying(c)) { n++; continue; }
            if (finaleOwnsZone(zoneOf(c))) { releaseOne(c, &G.t[i], "the finale owns this zone"); continue; }
            n++;
            /* t961u-t963u: the senses run here every other frame for every enrolled soldier - also while he walks /
             * runs (the action tick can sleep through a whole walk) */
            if (((G.frameN + i) & 1) == 0 && haveBond() && (t = tacOf(c)) != NULL) {
                s32 dt = t->senseT ? g_GlobalTimer - t->senseT : 2;
                if (dt >= 1) { if (dt > 10) dt = 10; t->senseT = g_GlobalTimer; sense(c, t, dt); }
            }
            continue;
        }
        if (G.t[i].used && G.t[i].num == c->chrnum) memset(&G.t[i], 0, sizeof G.t[i]);   /* a scene took him */
        if ((G.frameN + i) % 15) continue;
        if (eligible(c, i) && arkAiTacEnroll(c)) {
            Tac *t = tacOf(c);
            if (t) { const ArkEnvEv *e = arkEnvGet(0); t->arghs = c->numarghs; armGun(t, c); t->lastT = g_GlobalTimer; t->evSeen = e ? e->id : 0; }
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
    G.t[0].smokeT = 0;
    m4Reset();
    arkEnvReset();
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
    o->stimKind = t->stimKind; o->stimPrio = t->stimPrio; o->flinches = t->flinches; o->coolT = t->coolT; o->cover = t->cover;
    o->secures = t->secures; o->sightClear = t->sightClear; o->fireClear = t->fireClear; o->smokeT = t->smokeT; o->roundsSmoke = t->roundsSmoke;
    o->bodies = t->bodies; o->alarms = t->alarms; o->lastT_see = t->lastTsee; o->periph = t->periph; o->posture = t->posture; o->partial = t->partial;
    o->inCover = t->m3Cover; o->retreated = t->retreated; o->pursued = t->pursued; o->gunCls = m3Cls((ChrRecord *)c, t); o->m3Moves = t->m3Moves; o->m3Last = t->m3Last; o->doorChecks = t->doorChecks; o->doorCloses = t->doorCloses; o->highNoRoute = t->highNoRoute; o->sentToBond = t->sentToBond; o->backTurned = t->backTurned;
    m4Info(c, t, o);
    return 1;
}
/* ---- M3 test hooks ---- */
s32 arkTacTestForceCombat(ChrRecord *c) { Tac *t = tacOf(c); if (!t || dying(c) || !haveBond()) return 0; if (t->st != ARK_TAC_COMBAT) confirm(c, t, 0, "test: has seen Bond"); else noteSeen(t); return 1; }
void arkTacTestWound(ChrRecord *c, f32 frac) { if (!c) return; if (c->maxdamage <= 0.0f) c->maxdamage = 4.0f; c->damage = frac * c->maxdamage; }
void arkTacTestSupp(ChrRecord *c, f32 supp, s32 lostT) { Tac *t = tacOf(c); if (!t) return; t->supp = supp; if (lostT >= 0) { t->lostT = lostT; t->seeNow = 0; } }
s32 arkTacTestThreat(f32 x, f32 y, f32 z, s32 mine) { s_testThreat.x = x; s_testThreat.y = y; s_testThreat.z = z; s_testThreat.mine = mine; s_testThreat.t = g_GlobalTimer ? g_GlobalTimer : 1; return 1; }
void arkTacTestGunClass(ChrRecord *c, s32 cls) { Tac *t = tacOf(c); if (t) t->testCls = cls; }
s32 arkTacTestHoldFire(ChrRecord *c) { return portArkTacHoldFire(c, 0); }
s32 arkTacTestSearch(ChrRecord *c, f32 x, f32 y, f32 z, f32 vx, f32 vz)
{
    Tac *t = tacOf(c);
    if (!t || dying(c)) return 0;
    t->lkvx = vx; t->lkvz = vz; t->pursued = 0;
    searchAt(c, t, x, y, z, -1, "test: search the spot");
    return 1;
}
s32 arkTacTestKill(ChrRecord *c)
{
    coord3d dir;
    if (!c || dying(c) || !haveBond()) return 0;
    c->chrflags &= ~CHRFLAG_INVINCIBLE;
    c->damage = c->maxdamage;
    dir.x = c->prop->pos.x - g_CurrentPlayer->prop->pos.x; dir.y = 0.0f; dir.z = c->prop->pos.z - g_CurrentPlayer->prop->pos.z;
    printf(TAC ": TEST: chr 0x%x is killed by a silenced player round\n", (u32)(u16)c->chrnum);
    handles_shot_actors(c, HIT_CHEST, &dir, ITEM_WPPKSIL, 1);
    return 1;
}
f32 arkTacSeeTime(ChrRecord *c, s32 *periph, s32 *posture, s32 *partial)
{
    Tac *t = tacOf(c), tmp;
    s32 a, b, d;
    if (!periph) periph = &a;
    if (!posture) posture = &b;
    if (!partial) partial = &d;
    if (!t) { memset(&tmp, 0, sizeof tmp); t = &tmp; }
    return seeT(c, t, periph, posture, partial);
}
void arkTacTestWeapon(s32 item) { s_testWeapon = item; }
/* tests: he stops his patrol walk (kept for later) and stands facing the point (the sight checks: not a walk-away) */
s32 arkTacTestHold(ChrRecord *c, f32 x, f32 z)
{
    Tac *t = tacOf(c);
    f32 ax, ay, az;
    if (!t || dying(c)) return 0;
    if (c->actiontype == ACT_PATROL && !t->path) t->path = c->act_patrol.path;
    stand(c);
    authOf(c, &ax, &ay, &az);
    if ((x - ax) * (x - ax) + (z - az) * (z - az) > 1e-4f) setsubroty(c->model, wrap2Pi(atan2f(x - ax, z - az)));
    return 1;
}
void arkTacTestQuiet(s32 on) { s_testQuiet = on; }
/* tests: why seeT says no - 0 = he sees, 1 = Bond invisible flag, 2 = out of the cone, 3 = beyond his vision range, 4 = fog,
 * 5 = no line, 6 = smoke */
/* test oracle: the stock-style floor-tile line (eyes height, objs/doors) without the 3D ray */
s32 arkTacFloorSee(ChrRecord *c) { return c && c->prop && haveBond() ? lineToBondH(c, 0, 1.0f) : -1; }
s32 arkTacSeeWhy(ChrRecord *c, f32 *offDeg, f32 *rangeAuth)
{
    f32 bx, by, bz, d, off, range2, fog2, dw2, s = sc();
    if (!c || !c->prop || !haveBond()) return 5;
    bondFeet(&bx, &by, &bz);
    d = distBond(c);
    off = fabsf(offAngle(c, bx, bz)) * DEG;
    dw2 = (d * s) * (d * s);
    range2 = c->visionrange * c->visionrange * 10000.0f;
    fog2 = fogGetScaledFarFogIntensitySquared();
    if (offDeg) *offDeg = off;
    if (rangeAuth) *rangeAuth = sqrtf(range2) / s;
    if (!bondviewGetVisibleToGuardsFlag()) return 1;
    if (off > CONE_DEG) return 2;
    if (dw2 >= range2) return 3;
    if (fog2 > 0.0f && dw2 >= fog2) return 4;
    if (!lineToBond(c, 0)) return 5;
    if (smokeToBond(c)) return 6;
    return 0;
}
s32 arkTacTestCalmAll(void)
{
    s32 i, n = 0;
    for (i = 0; g_ChrSlots && i < g_NumChrSlots && i < TSLOTS; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        Tac *t = tacAt(i);
        if (!t || dying(c)) continue;
        if (c->actiontype == ACT_ANIM) stand(c);
        chrStopFiring(c);
        t->act = ARK_TACT_NONE; t->extT = 0; t->hasLk = 0; t->stimKind = 0; t->stimPrio = 0; t->cover = 0; t->secT = 0;
        t->flinch = 0; t->smokeT = -100000; t->seeNow = 0; t->blockKind = 0; t->lostT = 0; t->turnFast = 0;
        if (t->idleAct == 1) restorePatrol(c, t);
        t->idleAct = 0; t->cfT = 0; t->relayGen = 0;
        if (t->st != ARK_TAC_IDLE) { enterIdle(c, t, -1, 0.0f, "test: everyone calm"); n++; }
        t->aware = 0.0f;
        { const ArkEnvEv *e = arkEnvGet(0); t->evSeen = e ? e->id : 0; }
    }
    G.radioT = 0;
    m4TestCooldowns();
    return n;
}
/* tests: a silenced player round in his chest (the stock bullet-hit path, no shot noise) */
s32 arkTacTestHit(ChrRecord *c)
{
    coord3d dir;
    if (!c || dying(c) || !haveBond()) return 0;
    dir.x = c->prop->pos.x - g_CurrentPlayer->prop->pos.x; dir.y = 0.0f; dir.z = c->prop->pos.z - g_CurrentPlayer->prop->pos.z;
    printf(TAC ": TEST: chr 0x%x is hit by a silenced player round\n", (u32)(u16)c->chrnum);
    handles_shot_actors(c, HIT_CHEST, &dir, ITEM_WPPKSIL, 1);
    return 1;
}
s32 arkTacTestFireLine(ChrRecord *c, s32 *sight)
{
    if (!c || !c->prop || !haveBond()) return 0;
    if (sight) *sight = lineToBond(c, 0);
    return lineToBond(c, 2);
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
            tg = t->st == ARK_TAC_COMBAT ? (t->seeNow ? (t->blockKind == 3 ? "glass" : "Bond") : (g_GlobalTimer - t->smokeT < 30 ? "smoke" : "LKP")) : t->st == ARK_TAC_SEARCH ? "LKP" :
                 t->st == ARK_TAC_SUSP ? "noise" : t->st == ARK_TAC_SURPRISE ? "Bond" : t->st == ARK_TAC_SECURE ? "door" : "-";
            col = t->st == ARK_TAC_COMBAT ? 0xff4040ff : t->st == ARK_TAC_IDLE ? 0x80ff80ff : t->st == ARK_TAC_COOL ? 0xffff40ff : 0xffb040ff;   /* COOLING yellow */
            snprintf(line, sizeof line, "%03x %-6s a%.2f s%.2f %s %.0f", (u32)(u16)c->chrnum, dispState(c, t), t->aware, t->supp, tg, dd[k]);
            if (t->st == ARK_TAC_COOL) G.st.hudCoolRows++;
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
