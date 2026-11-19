/* control_v16: "the air runs out" (Control, 007 only, on top of control_v14).
 *
 * control_v14 (port_controlpatch.c): once every ventilation unit is destroyed,
 * the air runs out 120 s later (state 3: "Oxygen depleted!", Bond's drain
 * outside the exit lift room). From that moment, as long as it lasts:
 *
 *  1. No chr spawns any more (chrSpawnAtCoord, the one path of every AI spawn,
 *     clone and the v9 third soldier, returns NULL; stock callers handle it).
 *  2. Every soldier in the level suffocates, seen or not (release: replaces
 *     the preview's "only in Bond's view" rule): the stock choking death
 *     (PTR_ANIM_death_neck: grabs his throat, sinks to his knees, falls; the
 *     stock StruckAnim values speed 0.5, thuds 87/203, played to its full
 *     length) through the stock death path (ACT_DIE -> fade -> removed),
 *     C16_CHOKES_PER_TICK a tick (all of them within a fraction of a second).
 *     Story characters are not soldiers: Natalya, Boris (below), Trevelyan
 *     (untouched).
 *  3. Natalya, when she exists, is alive, not yet safe (stock objective bit
 *     0x100000) and not in the exit lift room: she aborts her mission AT ONCE,
 *     whatever she does (at the PC, in a scripted animation or wait: her AI
 *     list is held and her action is replaced), says her line (Larec.46) and
 *     runs to the exit lift (stock exit pad 168, room 28) on the SHORTEST way
 *     through the level's waypoint graph (Dijkstra over the setup's path
 *     waypoints, XZ lengths; every step strictly closer to the lift), driven
 *     directly as the stock run action (ACT_GOPOS with this route; no stock
 *     re-planning, no AI). From that moment every mission objective reports
 *     FAILED (objective_status.c hook). The route is measured when she aborts:
 *     up to C16_BREATH authored units she makes it (safe in room 28, she
 *     waits there); further, she suffocates at the first blast door
 *     (PROP_VERTDOOR) her route passes through, or, when it passes none, where
 *     her breath runs out; 4 s without progress, she suffocates where she is.
 *  4. Boris, when he is alive and has not escaped: he breaks off at once
 *     (talking, held up, surrendering, at his computer), says "Boris: Phew,
 *     the air's getting thin in here, I'm out of here!" (Larec.47) and SPRINTS
 *     to the pad of his own stock escape (his escape AI list, found by content:
 *     guard_sprints_to_pad + guard_remove_fade), on the shortest way; there his
 *     stock list takes over again from its "escaped" step (objective bit,
 *     guard_remove_fade). Whether Bond hit him before makes no difference: his
 *     stock lists never look at it, so neither does v16. The monitor he stands
 *     at (nearest PROPDEF_MONITOR / MULTI_MONITOR object) blinks alarm red
 *     (runtime colour of its screen image; no ROM change).
 *
 * Fail closed with a log: no exit pad / waypoints / route -> Natalya untouched
 * (stock AI); no escape list / route -> Boris untouched; no monitor -> no blink.
 * Every other level and difficulty: inert (portControlAirOut() is 0).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/prop.h"
#include "game/chrai.h"
#include "game/loadobjectmodel.h"
extern void *memset(void *, int, size_t);
#include "game/chraction.h"
#include "game/chr.h"
#include "game/player.h"
#include "game/lv.h"
#include "game/bondview.h"
#include "game/model.h"
#include "game/initanitable.h"
#include "port_animext.h"   /* v17.1: 007 choke death anim + thuds (Animation Bot) */
#include "game/gun.h"
#include "game/propobj.h"
#include "game/language.h"
#include "game/stanintersection.h"
#include "snd.h"
#include "music.h"

extern s32 portControlAirOut(void);
extern s32 portControlSafeRoom(void);
extern s32 portControlExitPad(void);
extern s32 waypointFindRoute(waypoint *frompoint, waypoint *topoint, waypoint **arr, s32 arrlen);
extern waypoint *chrlvStanPathRelated(coord3d *arg0, StandTile *arg1);
extern void chrStopFiring(ChrRecord *self);
extern f32 get_room_data_float2(void);
extern s32 display_upper_text_window;

extern s32 chrIsNotDeadOrShot(ChrRecord *chr);
extern void chrlvActGoposSetTargetPosRelated(ChrRecord *self);
extern void chrlvActGoposRelated(ChrRecord *self, coord3d *target_point, StandTile **target_stan);
extern s32 chrlvStanRoomRelated(ChrRecord *self, coord3d *arg1, StandTile *tile);
extern void chrlvSetGoposSegDistTotal(ChrRecord *self, struct waydata *arg1, coord3d *arg2);
extern s32 chraiitemsize(u8 *AIList, s32 offset);
extern AIRecord *ailistFindById(s32 ID);
extern void hudmsgTopShow(char *text);

#define C16 "control_v16"
#define C16_NAT_TEXT 0x202E            /* Larec.46: Natalya's air-out line (EN portControlLang, DE port_lang_de.c) */
#define C16_BORIS_TEXT 0x202F          /* Larec.47: Boris's air-out line (free in EN and DE) */
#define C16_STAGEFLAG_NAT_SAFE 0x100000 /* stock: Natalya reached her lift and faded out */
#define C16_LINE_DELAY 60              /* the first line 1 s after "Oxygen depleted!" */
#define C16_LINE_GAP 180               /* the second line 3 s after the first */
#define C16_BREATH 1500.0f             /* authored units of route she can still run without air */
#define C16_DOOR_REACH 40.0f           /* authored: at the blast door (her centre to the crossing point) */
#define C16_STUCK_TICKS 240            /* 4 s without 10 units of progress: she cannot get on */
#define C16_STUCK_MOVE 10.0f           /* authored */
#define C16_ARRIVE 30.0f               /* authored: Boris at his escape pad */
#define C16_WP_MAX 1024                /* path waypoints handled (fail closed above) */
#define C16_PATH_MAX 256
#define C16_TIE 1.0f                   /* world units: equal-length alternatives are ties (deterministic choice) */
#define C16_CHOKES_PER_TICK 4          /* soldiers choked per tick */
#define C16_BLINK_TICKS 15             /* monitor: 4 colour changes a second */
/* the stock choking death: chr.c StruckAnim { PTR_ANIM_death_neck, flip, -1, 0.5, 0, 87, 203 } */
#define C16_NECK_SPEED 0.5f
#define C16_NECK_THUD1 87.0f
#define C16_NECK_THUD2 203.0f
#define C16_NECK_MERGE 16.0f           /* stock merge time of a death anim */
/* AI command bytes (bondaicommands.h) */
#define C16_AI_JUMP 0x05               /* jump_to_ai_list(chr, id) */
#define C16_AI_END 0x04
#define C16_AI_SPRINT 0x1F             /* guard_sprints_to_pad(pad) */
#define C16_AI_FADE 0x22               /* guard_remove_fade */
#define C16_AI_OBJBIT 0x9A             /* objective_bitfield_set_on */

enum { C16N_IDLE = 0, C16N_RUN, C16N_SAFE, C16N_DEAD, C16N_UNTOUCHED };
static const char *const kC16Nat[] = { "idle", "running", "safe", "suffocated", "untouched" };
enum { C16B_IDLE = 0, C16B_RUN, C16B_HANDED, C16B_GONE, C16B_UNTOUCHED };

/* a route through the waypoint graph (pathwaypoints indices), shortest first-to-last */
typedef struct { s32 n, wp[C16_PATH_MAX]; } C16Path;

/* one chr driven along a route (the stock run action, fed by v16) */
typedef struct {
    ChrRecord *c; s32 num; PadRecord *to; SPEED speed;
    C16Path path; s32 k;      /* next waypoint of path */
    s32 orders, replots;
} C16Run;

static struct {
    s32 armed;            /* air out seen this stage */
    s32 tick;             /* ticks since the air ran out */
    s32 spawnBlocked;
    s32 choked, rr;
    /* Natalya */
    C16Run nr; ChrRecord *nat; s32 natNum;
    s32 natState, natFar, lineShown, natHasDoor, aborted;
    f32 routeLen, doorAt, travelled;   /* authored units */
    coord3d doorPt, last, stuckPos;
    s32 stuckTick, lineTick;
    const char *natWhy;
    /* Boris */
    C16Run br; s32 borisState, borisLine, borisLineTick, borisPad, borisStuckTick;
    AIRecord *borisList; s32 borisHandOff; coord3d borisStuckPos;
    MonitorRecord *mon[4]; s32 nmon;
} S;
static s32 s_c16Level;    /* LEVELID_CONTROL this stage (portControl16Reset) */

static f32 c16Xz(const coord3d *a, const coord3d *b) { f32 x = a->x - b->x, z = a->z - b->z; return sqrtf(x * x + z * z); }
static f32 c16Abs(f32 x) { return x < 0 ? -x : x; }
static f32 c16Scale(void) { f32 s = get_room_data_float2(); return s > 0.0f ? s : 1.0f; }   /* world per authored unit */

/* stage start (lv.c via portControl16Tick level change): everything off */
/* route cache (c16Dijkstra): D[w] per goal; dropped on every reset so a new stage never reuses an old graph */
static f32 s_c16D[C16_WP_MAX]; static s32 s_c16Goal = -1; static const void *s_c16Setup;
static void c16Reset(void) { memset(&S, 0, sizeof S); S.natNum = -1; s_c16Goal = -1; s_c16Setup = NULL; }

static s32 c16IsStoryBody(s32 body)
{
    return body == BODY_Natalya_Skirt || body == BODY_Natalya_Jungle_Fatigues || body == BODY_Boris ||
           body == BODY_Trevelyan_Janus || body == BODY_Trevelyan_006;
}
static s32 c16IsNatalyaBody(s32 body) { return body == BODY_Natalya_Skirt || body == BODY_Natalya_Jungle_Fatigues; }
static s32 c16Alive(ChrRecord *c)
{
    return c && c->model && c->prop && !(c->hidden & CHRHIDDEN_REMOVE) && c->actiontype != ACT_DIE && c->actiontype != ACT_DEAD;
}
static ChrRecord *c16FindBody(s32 natalya)
{
    s32 k;
    if (!g_ChrSlots) return NULL;
    for (k = 0; k < g_NumChrSlots; k++)
        if (g_ChrSlots[k].model && g_ChrSlots[k].prop && (natalya ? c16IsNatalyaBody(g_ChrSlots[k].bodynum) : g_ChrSlots[k].bodynum == BODY_Boris))
            return &g_ChrSlots[k];
    return NULL;
}

/* ---------------------------------------------------------------- hooks */
/** chrSpawnAtCoord: 1 = refuse (the air is out) */
s32 portControl16BlockSpawn(void)
{
    if (!portControlAirOut()) return 0;
    if (S.spawnBlocked++ == 0) printf(C16 ": the air is out: chr spawn refused (no more reinforcements)\n");
    return 1;
}
/** ai(): 1 = skip this chr's AI list this tick (Natalya while she runs / waits in the lift; Boris while he sprints) */
s32 portControl16AiHold(ChrRecord *chr)
{
    if (!chr || !S.armed || !portControlAirOut()) return 0;
    if (chr == S.nat && (S.natState == C16N_RUN || S.natState == C16N_SAFE)) return 1;
    if (chr == S.br.c && S.borisState == C16B_RUN) return 1;
    return 0;
}
/** chraction.c chrlvTickGoPos: 1 = this chr runs v16's route (the stock 10-guards throttle does not stop it) */
s32 portControl16Driven(ChrRecord *chr)
{
    return chr && chr->actiontype == ACT_GOPOS && portControl16AiHold(chr) && !(chr == S.nat && S.natState == C16N_SAFE);
}
/** objective_status.c: 1 = every objective reports FAILED (Natalya aborted her mission) */
s32 portControl16ObjectivesFailed(void)
{
    return S.aborted && S.armed && lvlGetCurrentStageToLoad() == LEVELID_CONTROL;
}

/* ---------------------------------------------------------------- the stock choking death */
static s32 c16Choke(ChrRecord *c, const char *who)
{
    Model *m = c->model;
    if (!c16Alive(c) || !ptr_animation_table) return 0;
    c->damage = c->maxdamage;
    c->chrflags |= CHRFLAG_WAS_DAMAGED;
    chrStopFiring(c);
    c->actiontype = ACT_DIE;
    c->act_die.notifychrindex = 0;
    c->act_die.thudframe1 = portAnimChokeDeathThud1();   /* 007: choke_wild 96; else stock C16_NECK_THUD1 */
    c->act_die.thudframe2 = portAnimChokeDeathThud2();   /* 007: choke_wild 149; else stock C16_NECK_THUD2 */
    c->sleep = 0;
    c->act_die.timeextra = 0.0f;
    modelSetAnimationWithMerge(m, portAnimChokeDeathAnim(), (S.choked + c->chrnum) & 1, 0.0f,
                               C16_NECK_SPEED, C16_NECK_MERGE, TRUE);
    /* full length: no end frame (stock cuts 99 % of neck deaths at 241, the rest run to the end) */
    chrDropItems(c);
    increment_num_kills_display_text_in_MP();
    if (c->chrflags & CHRFLAG_COUNT_DEATH_AS_CIVILIAN) inc_cur_civilian_casualties();
    S.choked++;
    printf(C16 ": %s (chr %d, room %d) suffocates: stock choking death (death_neck, full length)\n", who, c->chrnum,
           c->prop && c->prop->stan ? (s32) c->prop->stan->room : -1);
    return 1;
}

/* ---------------------------------------------------------------- every soldier */
static void c16Soldiers(void)
{
    s32 n = g_NumChrSlots, k, done = 0;
    if (n <= 0 || !g_ChrSlots) return;
    for (k = 0; k < n && done < C16_CHOKES_PER_TICK; k++)
    {
        ChrRecord *c = &g_ChrSlots[(S.rr + k) % n];
        if (!c16Alive(c) || c16IsStoryBody(c->bodynum) || c->prop->type != PROP_TYPE_CHR) continue;
        if (c16Choke(c, (c->prop->flags & PROPFLAG_ONSCREEN) ? "soldier (on screen)" : "soldier (out of sight)")) done++;
    }
    S.rr = (S.rr + (k > 0 ? k : 1)) % n;
}

/* ---------------------------------------------------------------- shortest routes (waypoint graph) */
static s32 c16NumWp(void)
{
    s32 n = 0;
    if (!g_CurrentSetup.pathwaypoints) return 0;
    while (n <= C16_WP_MAX && g_CurrentSetup.pathwaypoints[n].padID >= 0) n++;
    return n;
}
static f32 c16WpXz(s32 a, s32 b)
{
    return c16Xz(&g_CurrentSetup.pads[g_CurrentSetup.pathwaypoints[a].padID].pos, &g_CurrentSetup.pads[g_CurrentSetup.pathwaypoints[b].padID].pos);
}
/* D[w] = shortest way (world, XZ) from waypoint w to the goal waypoint; cached per goal and setup (s_c16D, reset in c16Reset) */
static s32 c16Dijkstra(s32 goal, s32 nwp)
{
    static u8 done[C16_WP_MAX]; s32 i, it;
    if (goal == s_c16Goal && s_c16Setup == (const void *) g_CurrentSetup.pathwaypoints) return 1;
    for (i = 0; i < nwp; i++) { s_c16D[i] = 1e30f; done[i] = 0; }
    s_c16D[goal] = 0.0f;
    for (it = 0; it < nwp; it++)
    {
        s32 u = -1, v; f32 best = 1e30f;
        for (i = 0; i < nwp; i++) if (!done[i] && s_c16D[i] < best) { best = s_c16D[i]; u = i; }
        if (u < 0) break;
        done[u] = 1;
        for (v = 0; v < nwp; v++)
        {   /* every v with an edge v -> u (neighbour lists may be one-way) */
            s32 *nb = g_CurrentSetup.pathwaypoints[v].neighbours, j; f32 d;
            if (done[v] || !nb) continue;
            for (j = 0; nb[j] >= 0; j++) if (nb[j] == u) break;
            if (nb[j] != u) continue;
            d = s_c16D[u] + c16WpXz(v, u);
            if (d < s_c16D[v]) s_c16D[v] = d;
        }
    }
    s_c16Goal = goal; s_c16Setup = g_CurrentSetup.pathwaypoints;
    return 1;
}
/* shortest route from pos to pad `to`: first waypoint = the stock nearest one or a neighbour of it, whichever
 * makes the whole way shortest; then always the neighbour with the shortest remaining way (strictly less) */
static s32 c16PlanPath(coord3d *pos, StandTile *stan, PadRecord *to, C16Path *out, f32 *lenWorld)
{
    waypoint *a, *b, *base = g_CurrentSetup.pathwaypoints; s32 nwp = c16NumWp(), goal, cur, *nb, j; f32 best;
    out->n = 0;
    if (!stan || !to || !to->stan || nwp <= 0 || nwp > C16_WP_MAX) return 0;
    a = chrlvStanPathRelated(pos, stan);
    b = chrlvStanPathRelated(&to->pos, to->stan);
    if (!a || !b) return 0;
    goal = b - base;
    if (goal < 0 || goal >= nwp || !c16Dijkstra(goal, nwp)) return 0;
    cur = a - base; best = 1e30f;
    if (cur < 0 || cur >= nwp) return 0;
    if (s_c16D[cur] < 1e29f) best = c16Xz(pos, &g_CurrentSetup.pads[base[cur].padID].pos) + s_c16D[cur];
    for (nb = base[a - base].neighbours, j = 0; nb && nb[j] >= 0; j++)
    {
        f32 d;
        if (nb[j] >= nwp || s_c16D[nb[j]] >= 1e29f) continue;
        d = c16Xz(pos, &g_CurrentSetup.pads[base[nb[j]].padID].pos) + s_c16D[nb[j]];
        if (d < best - C16_TIE) { best = d; cur = nb[j]; }   /* ties: keep the stock nearest one (same on every compiler) */
    }
    if (best >= 1e29f) return 0;
    out->wp[out->n++] = cur;
    while (cur != goal)
    {
        s32 nx = -1; f32 bd = s_c16D[cur];
        for (nb = base[cur].neighbours, j = 0; nb && nb[j] >= 0; j++)
        {
            f32 d;
            if (nb[j] >= nwp || s_c16D[nb[j]] >= s_c16D[cur]) continue;   /* strictly closer to the goal */
            d = c16WpXz(cur, nb[j]) + s_c16D[nb[j]];
            if (d < bd + C16_TIE && (nx < 0 || d < c16WpXz(cur, nx) + s_c16D[nx] - C16_TIE)) nx = nb[j];   /* ties: first in the list */
        }
        if (nx < 0 || out->n >= C16_PATH_MAX) return 0;
        out->wp[out->n++] = cur = nx;
    }
    *lenWorld = best + c16Xz(&g_CurrentSetup.pads[base[goal].padID].pos, &to->pos);
    return 1;
}

/* segment a->b (XZ) crosses the door's width line (boundpad: x along up x look, y along up, z along look;
 * prop.c padGetCentre): 1 + the fraction on a->b */
static s32 c16CrossDoor(const coord3d *a, const coord3d *b, BoundPadRecord *bp, f32 *t, coord3d *pt)
{
    f32 nx = bp->up.y * bp->look.z - bp->up.z * bp->look.y, nz = bp->up.x * bp->look.y - bp->up.y * bp->look.x, nl = sqrtf(nx * nx + nz * nz);
    f32 xm = (bp->bbox.xmin + bp->bbox.xmax) * 0.5f, ox, oz, p0x, p0z, p1x, p1z, rx, rz, qx, qz, den, tt, uu;
    if (nl > 1e-4f) { nx /= nl; nz /= nl; } else { nx = nz = 0.0f; }
    ox = bp->pos.x + nx * xm; oz = bp->pos.z + nz * xm;
    p0x = ox + bp->up.x * bp->bbox.ymin; p0z = oz + bp->up.z * bp->bbox.ymin;
    p1x = ox + bp->up.x * bp->bbox.ymax; p1z = oz + bp->up.z * bp->bbox.ymax;
    rx = b->x - a->x; rz = b->z - a->z; qx = p1x - p0x; qz = p1z - p0z;
    den = rx * qz - rz * qx;
    if (c16Abs(den) < 1e-6f) return 0;
    tt = ((p0x - a->x) * qz - (p0z - a->z) * qx) / den;
    uu = ((p0x - a->x) * rz - (p0z - a->z) * rx) / den;
    if (tt < 0.0f || tt > 1.0f || uu < 0.0f || uu > 1.0f) return 0;
    *t = tt; pt->x = a->x + rx * tt; pt->y = a->y; pt->z = a->z + rz * tt;
    return 1;
}
/* the first blast door on a->b (fraction), any of the level's PROP_VERTDOOR records */
static s32 c16FirstBlastDoor(const coord3d *a, const coord3d *b, f32 *tbest, coord3d *ptbest)
{
    PropDefHeaderRecord *h; s32 found = 0;
    if (!g_CurrentSetup.propDefs || !g_CurrentSetup.boundpads) return 0;
    for (h = g_CurrentSetup.propDefs; h->type != PROPDEF_END; h = (PropDefHeaderRecord *) ((u32 *) h + sizepropdef(h)))
    {
        DoorRecord *d = (DoorRecord *) h; f32 t; coord3d pt;
        if (h->type != PROPDEF_DOOR || d->obj != PROP_VERTDOOR || d->pad < 0) continue;
        if (c16CrossDoor(a, b, &g_CurrentSetup.boundpads[d->pad], &t, &pt) && (!found || t < *tbest)) { *tbest = t; *ptbest = pt; found = 1; }
    }
    return found;
}
/** The exit route v16 runs her along (c16PlanPath: shortest through the waypoint graph), with its length and its
 * first blast door. 0 = no route (fail closed). Lengths in authored units. */
s32 portControl16Route(coord3d *from, StandTile *fromStan, PadRecord *to, f32 *len, s32 *hasDoor, f32 *doorAt, coord3d *doorPt, s32 *npts)
{
    static C16Path p; f32 L = 0.0f, sc = c16Scale(), w; coord3d prev = *from; s32 i;
    *hasDoor = 0; *len = 0.0f; *npts = 0;
    if (!c16PlanPath(from, fromStan, to, &p, &w)) return 0;
    for (i = 0; i <= p.n; i++)
    {
        coord3d *next = i < p.n ? &g_CurrentSetup.pads[g_CurrentSetup.pathwaypoints[p.wp[i]].padID].pos : &to->pos; f32 seg = c16Xz(&prev, next), t;
        if (!*hasDoor && c16FirstBlastDoor(&prev, next, &t, doorPt)) { *hasDoor = 1; *doorAt = (L + seg * t) / sc; }
        L += seg; prev = *next;
    }
    *len = L / sc; *npts = p.n;
    return 1;
}
/** test/diagnostics: the planned waypoint pads (shortest route), n returned */
s32 portControl16RoutePads(coord3d *from, StandTile *fromStan, PadRecord *to, s32 *pads, s32 max)
{
    static C16Path p; f32 w; s32 i;
    if (!c16PlanPath(from, fromStan, to, &p, &w)) return 0;
    for (i = 0; i < p.n && i < max; i++) pads[i] = g_CurrentSetup.pathwaypoints[p.wp[i]].padID;
    return i;
}

/* ---------------------------------------------------------------- the run action, fed with the route */
/* the route index to head for from pos: the first waypoint not yet passed (closest of the route) */
static s32 c16NearestOnPath(C16Run *r, coord3d *pos)
{
    s32 i, best = r->k; f32 bd = 1e30f;
    for (i = r->k > 0 ? r->k - 1 : 0; i < r->path.n; i++)
    {
        f32 d = c16Xz(pos, &g_CurrentSetup.pads[g_CurrentSetup.pathwaypoints[r->path.wp[i]].padID].pos);
        if (d < bd - C16_TIE) { bd = d; best = i; }
    }
    return best;
}
static void c16Window(C16Run *r)
{   /* the next waypoints of the route into the stock run action (it never re-plans: curindex stays < 3) */
    ChrRecord *c = r->c; s32 i;
    for (i = 0; i < MAX_CHRWAYPOINTS; i++)
        c->act_gopos.waypoints[i] = (i < 4 && r->k + i < r->path.n) ? &g_CurrentSetup.pathwaypoints[r->path.wp[r->k + i]] : NULL;
    c->act_gopos.curindex = 0;
}
/* start the run from where she/he stands: as plot_course_for_actor, with v16's route (no stock limits) */
static s32 c16RunStart(C16Run *r)
{
    ChrRecord *c = r->c; PropRecord *prop = c->prop; coord3d tp; StandTile *ts; f32 w;
    if (!c16PlanPath(&prop->pos, prop->stan, r->to, &r->path, &w)) return 0;
    r->k = 0;
    chrStopFiring(c);
    c->actiontype = ACT_GOPOS;
    c->act_gopos.targetpos = r->to->pos;
    c->act_gopos.target = r->to->stan;
    c->act_gopos.target_path = &g_CurrentSetup.pathwaypoints[r->path.wp[r->path.n - 1]];
    c->act_gopos.unk59 = r->speed;
    c->act_gopos.speed = 0.0f;
    c->act_gopos.waydata.age = 0;
    c->act_gopos.waydata.unk03 = 0;
    c->act_gopos.unk9c = -1;
    c16Window(r);
    chrlvActGoposSetTargetPosRelated(c);
    c->sleep = 0;
    chrlvActGoposRelated(c, &tp, &ts);
    if (!(prop->flags & 2) && chrlvStanRoomRelated(c, &tp, ts)) chrlvSetGoposSegDistTotal(c, &c->act_gopos.waydata, &tp);
    r->orders++;
    return 1;
}
/* every tick: follow the stock action's progress along the route; restart it when something else took over */
static void c16RunTick(C16Run *r)
{
    ChrRecord *c = r->c;
    if (c->actiontype == ACT_GOPOS)
    {
        s32 ci = c->act_gopos.curindex;
        waypoint *want = r->k + ci < r->path.n ? &g_CurrentSetup.pathwaypoints[r->path.wp[r->k + ci]] : NULL;
        if (c->act_gopos.waypoints[ci] != want)
        {   /* the stock action re-plotted its own route (chrlvTickGoPos after a blocked move): back onto v16's */
            r->k = c16NearestOnPath(r, &c->prop->pos);
            c16Window(r); chrlvActGoposSetTargetPosRelated(c);
            c->act_gopos.target_path = &g_CurrentSetup.pathwaypoints[r->path.wp[r->path.n - 1]];
            c->act_gopos.targetpos = r->to->pos; c->act_gopos.target = r->to->stan;
            r->replots++;
            return;
        }
        if (ci > 0) { r->k += ci; if (r->k > r->path.n) r->k = r->path.n; c16Window(r); }
        return;
    }
    if (!chrIsNotDeadOrShot(c)) return;   /* hit reaction / dying: the stock action finishes first */
    if (c->prop->stan && r->to->stan && c->prop->stan->room == r->to->stan->room && c16Xz(&c->prop->pos, &r->to->pos) / c16Scale() <= C16_ARRIVE) return;
    c16RunStart(r);
}

/* ---------------------------------------------------------------- Natalya */
static void c16NatStart(void)
{
    s32 exitPad = portControlExitPad(), safe = portControlSafeRoom(), npts = 0;
    ChrRecord *c = c16FindBody(1);
    S.natState = C16N_UNTOUCHED;
    if (!c || !c16Alive(c)) { S.natWhy = "not alive"; printf(C16 ": Natalya: not in the level / not alive: nothing to do\n"); return; }
    S.nat = c; S.natNum = c->chrnum;
    if (objectiveregisters1 & C16_STAGEFLAG_NAT_SAFE) { S.natWhy = "already safe"; printf(C16 ": Natalya is already safe (stock bit 0x100000): untouched\n"); return; }
    if (exitPad < 0 || safe < 0 || exitPad >= 0x2710) { S.natWhy = "no exit"; printf(C16 ": Natalya: no exit lift pad / room: fail closed, stock AI keeps her\n"); return; }
    if (c->prop->stan && c->prop->stan->room == safe) { S.natState = C16N_SAFE; S.natWhy = "in the lift"; printf(C16 ": Natalya is in the exit lift room %d: safe, she waits there\n", safe); return; }
    if (!portControl16Route(&c->prop->pos, c->prop->stan, &g_CurrentSetup.pads[exitPad], &S.routeLen, &S.natHasDoor, &S.doorAt, &S.doorPt, &npts))
    { S.natWhy = "no route"; printf(C16 ": Natalya: no route from room %d to the exit lift: fail closed, stock AI keeps her\n", c->prop->stan ? (s32) c->prop->stan->room : -1); return; }
    S.nr.c = c; S.nr.num = c->chrnum; S.nr.to = &g_CurrentSetup.pads[exitPad]; S.nr.speed = SPEED_RUN;
    printf(C16 ": Natalya aborts her mission (action %d, AI held): every objective failed; shortest route room %d -> exit lift pad %d (room %d) %.0f units over %d waypoints, breath %.0f: %s",
           c->actiontype, c->prop->stan ? (s32) c->prop->stan->room : -1, exitPad, safe, S.routeLen, npts, C16_BREATH, S.routeLen > C16_BREATH ? "too far" : "she makes it");
    S.natFar = S.routeLen > C16_BREATH;
    S.natState = C16N_RUN; S.aborted = 1; S.natWhy = S.natFar ? (S.natHasDoor ? "far: blast door" : "far: breath") : "close";
    if (S.natFar && S.natHasDoor) printf(", first blast door after %.0f units\n", S.doorAt);
    else if (S.natFar) printf(", no blast door on it: she collapses after %.0f units\n", C16_BREATH);
    else printf("\n");
    S.last = S.stuckPos = c->prop->pos; S.stuckTick = S.tick;
    if (!c16RunStart(&S.nr)) printf(C16 ": Natalya: run could not start this tick, retrying\n");
}
/* v25: end a v16 run in a real stand state. act_stand shares the action
 * union with act_gopos; setting only actiontype = ACT_STAND left the gopos
 * target/path words in prestand, face_entity, reaim and turning, so
 * chrlvTickStand kept the run anim playing and re-aimed subroty every tick
 * (head/body jitter in the lift). The stock chrlvMergeKneelToStand stops
 * firing, resets every stand word (wallcount, sleep too) and blends to idle;
 * 16 = the stock blend time. */
static void c16StandUp(ChrRecord *c, const char *who)
{
    if (c->actiontype != ACT_GOPOS && c->actiontype != ACT_RUNPOS && c->actiontype != ACT_STAND) return;
    if (c->actiontype == ACT_STAND && c->act_stand.prestand == 0 && c->act_stand.face_entitytype == 0
        && c->act_stand.reaim == 0) return;   /* already a clean stand */
    printf(C16 ": %s: stand state (was action %d; stand words before: prestand %d face %d reaim %s turning %s)\n",
           who, (int)c->actiontype, (int)c->act_stand.prestand, (int)c->act_stand.face_entitytype,
           c->act_stand.reaim ? "set" : "0", c->act_stand.turning ? "set" : "0");
    chrlvMergeKneelToStand(c, 16.0f);
}
static void c16NatTick(void)
{
    ChrRecord *c = S.nat; s32 safe = portControlSafeRoom(); f32 sc = c16Scale();
    if (S.natState != C16N_RUN && S.natState != C16N_SAFE) return;
    if (!c || c->chrnum != S.natNum || !c->model || !c->prop)
    { S.natState = C16N_DEAD; S.nat = NULL; printf(C16 ": Natalya is gone\n"); return; }
    if (c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD)
    { if (S.natState == C16N_RUN) printf(C16 ": Natalya died (not by the air)\n"); S.natState = C16N_DEAD; return; }
    if (S.natState == C16N_SAFE) return;   /* she waits in the lift (AI held) */
    S.travelled += c16Xz(&c->prop->pos, &S.last) / sc; S.last = c->prop->pos;
    if (c->prop->stan && c->prop->stan->room == safe)
    {
        S.natState = C16N_SAFE;
        c16StandUp(c, "Natalya");
        printf(C16 ": Natalya reached the exit lift room %d after %.0f units: safe\n", safe, S.travelled);
        return;
    }
    if (S.natFar)
    {
        s32 atDoor = S.natHasDoor && (c16Xz(&c->prop->pos, &S.doorPt) / sc <= C16_DOOR_REACH || S.travelled >= S.doorAt + C16_DOOR_REACH);
        s32 outOfBreath = !S.natHasDoor && S.travelled >= C16_BREATH;
        if (atDoor || outOfBreath)
        {
            if (c16Choke(c, atDoor ? "Natalya (at the first blast door on her route)" : "Natalya (out of breath on her route)")) S.natState = C16N_DEAD;
            return;
        }
    }
    if (c16Xz(&c->prop->pos, &S.stuckPos) / sc >= C16_STUCK_MOVE) { S.stuckPos = c->prop->pos; S.stuckTick = S.tick; }
    else if (S.tick - S.stuckTick >= C16_STUCK_TICKS)
    {   /* she cannot get on (a locked door, blocked): the air is out where she stands */
        printf(C16 ": Natalya is stuck in room %d for %d s (%.0f of %.0f units)\n", c->prop->stan ? (s32) c->prop->stan->room : -1,
               C16_STUCK_TICKS / 60, S.travelled, S.routeLen);
        if (c16Choke(c, "Natalya (stuck on her way to the lift)")) S.natState = C16N_DEAD;
        return;
    }
    c16RunTick(&S.nr);
}

/* ---------------------------------------------------------------- Boris */
/* his escape list, by content: guard_sprints_to_pad, later guard_remove_fade; searched from his current list
 * along its jump_to_ai_list(self) targets. *sprintAt / *handAt = offsets of the sprint / the next objective bit */
static AIRecord *c16BorisEscape(AIRecord *list, s32 depth, s32 *pad, s32 *handAt)
{
    u8 *b = (u8 *) list; s32 off = 0, sprint = -1, hand = -1, steps = 0;
    s32 jumps[8], nj = 0, i;
    if (!b || depth > 4) return NULL;
    while (b[off] != C16_AI_END && steps++ < 4096)
    {
        s32 sz = chraiitemsize(b, off);
        if (sz <= 0) return NULL;
        if (b[off] == C16_AI_SPRINT && sprint < 0) { sprint = off; *pad = (b[off + 1] << 8) | b[off + 2]; }
        else if (b[off] == C16_AI_OBJBIT && sprint >= 0 && hand < 0) hand = off;
        else if (b[off] == C16_AI_FADE && sprint >= 0 && hand >= 0) { *handAt = hand; return list; }
        else if (b[off] == C16_AI_JUMP && (b[off + 1] == 0xfd) && nj < 8) jumps[nj++] = (b[off + 2] << 8) | b[off + 3];
        off += sz;
    }
    for (i = 0; i < nj; i++)
    {
        AIRecord *t = ailistFindById(jumps[i]), *r;
        if (t && t != list && (r = c16BorisEscape(t, depth + 1, pad, handAt))) return r;
    }
    return NULL;
}
static void c16BorisMonitor(ChrRecord *c)
{
    PropDefHeaderRecord *h; f32 best = 250.0f * c16Scale(); MonitorRecord *bm = NULL; ObjectRecord *bo = NULL; s32 n = 0, i;
    if (!g_CurrentSetup.propDefs) return;
    for (h = g_CurrentSetup.propDefs; h->type != PROPDEF_END; h = (PropDefHeaderRecord *) ((u32 *) h + sizepropdef(h)))
    {
        ObjectRecord *o = (ObjectRecord *) h; f32 d;
        if ((h->type != PROPDEF_MONITOR && h->type != PROPDEF_MULTI_MONITOR) || !o->prop) continue;
        d = c16Xz(&o->prop->pos, &c->prop->pos);
        if (d < best) { best = d; bo = o; bm = h->type == PROPDEF_MONITOR ? &((MonitorObjRecord *) h)->Monitor : ((MultiMonitorObjRecord *) h)->Monitor; n = h->type == PROPDEF_MONITOR ? 1 : 4; }
    }
    if (!bo) { printf(C16 ": Boris: no monitor within 250 units: no blink\n"); return; }
    for (i = 0; i < n; i++) S.mon[i] = &bm[i];
    S.nmon = n;
    printf(C16 ": Boris's monitor (object 0x%x, %.0f units from him) blinks alarm red\n", bo->obj, best / c16Scale());
}
static void c16Blink(void)
{
    s32 i, on = (S.tick / C16_BLINK_TICKS) & 1;
    for (i = 0; i < S.nmon; i++)
    {
        MonitorRecord *m = S.mon[i]; u8 r = on ? 255 : 110, gb = on ? 24 : 0;
        m->red = m->redold = m->rednew = r;
        m->green = m->greenold = m->greennew = gb;
        m->blue = m->blueold = m->bluenew = gb;
        m->colinc = 0.0f; m->colfrac = 1.0f;
    }
}
static void c16BorisStart(void)
{
    ChrRecord *c = c16FindBody(0); s32 pad = -1, hand = -1;
    S.borisState = C16B_UNTOUCHED;
    if (!c || !c16Alive(c)) { printf(C16 ": Boris: not in the level / not alive (or escaped): nothing to do\n"); return; }
    S.borisList = c16BorisEscape(c->ailist, 0, &pad, &hand);
    if (!S.borisList || pad < 0 || pad >= 0x2710 || !g_CurrentSetup.pads[pad].stan)
    { printf(C16 ": Boris: no stock escape list (sprint + remove) found: fail closed, stock AI keeps him\n"); return; }
    S.borisHandOff = hand; S.borisPad = pad;
    S.br.c = c; S.br.num = c->chrnum; S.br.to = &g_CurrentSetup.pads[pad]; S.br.speed = SPEED_SPRINT;
    c16BorisMonitor(c);
    S.borisLine = 1;
    if (!c16RunStart(&S.br)) { printf(C16 ": Boris: no route to his escape pad %d: fail closed, stock AI keeps him\n", pad); S.borisLine = 0; S.nmon = 0; return; }
    S.borisState = C16B_RUN; S.borisStuckPos = c->prop->pos; S.borisStuckTick = S.tick;
    printf(C16 ": Boris breaks off (action %d, AI held) and sprints to his escape pad %d (room %d), %d waypoints\n", c->actiontype, pad,
           (s32) g_CurrentSetup.pads[pad].stan->room, S.br.path.n);
}
static void c16BorisHand(ChrRecord *c, s32 at, const char *why)
{   /* back to his stock escape list: the given step (the "escaped" bit + remove, or the sprint) */
    c->ailist = S.borisList; c->aioffset = (u16) at; c->sleep = 0;
    S.borisState = C16B_HANDED;
    printf(C16 ": Boris %s: his stock escape list takes over (offset %d)\n", why, at);
}
static void c16BorisTick(void)
{
    ChrRecord *c = S.br.c; f32 sc = c16Scale();
    if (S.borisState != C16B_RUN) return;
    if (!c || c->chrnum != S.br.num || !c16Alive(c)) { S.borisState = C16B_GONE; printf(C16 ": Boris is gone\n"); return; }
    if (c->prop->stan && c->prop->stan->room == S.br.to->stan->room && c16Xz(&c->prop->pos, &S.br.to->pos) / sc <= C16_ARRIVE)
    { c16StandUp(c, "Boris"); c16BorisHand(c, S.borisHandOff, "reached his escape pad"); return; }
    if (c16Xz(&c->prop->pos, &S.borisStuckPos) / sc >= C16_STUCK_MOVE) { S.borisStuckPos = c->prop->pos; S.borisStuckTick = S.tick; }
    else if (S.tick - S.borisStuckTick >= C16_STUCK_TICKS) { c16BorisHand(c, 0, "is stuck"); return; }
    c16RunTick(&S.br);
}

/* ---------------------------------------------------------------- lines */
static void c16Lines(void)
{
    if (display_upper_text_window >= 2) return;
    if (S.borisLine == 1 && S.tick >= C16_LINE_DELAY)
    { S.borisLine = 2; S.borisLineTick = S.tick; hudmsgTopShow((char *) langGet(C16_BORIS_TEXT)); printf(C16 ": Boris's line shown (Larec.47)\n"); return; }
    if (!S.lineShown && S.aborted && S.tick >= C16_LINE_DELAY && (S.borisLine != 1) && (S.borisLine != 2 || S.tick - S.borisLineTick >= C16_LINE_GAP))
    { S.lineShown = 1; hudmsgTopShow((char *) langGet(C16_NAT_TEXT)); printf(C16 ": Natalya's line shown (Larec.46)\n"); }
}

/* ---------------------------------------------------------------- tick (lv.c, after portControlTick) */
void portControl16Tick(void)
{
    if (lvlGetCurrentStageToLoad() != LEVELID_CONTROL) { if (s_c16Level) { s_c16Level = 0; c16Reset(); } return; }
    if (!s_c16Level) { s_c16Level = 1; c16Reset(); }
    if (!portControlAirOut())
    {
        if (S.armed) { printf(C16 ": air state left 'out' (restart/reset): v16 off\n"); c16Reset(); }
        return;
    }
    if (g_ClockTimer <= 0) return;   /* paused */
    if (!S.armed) { S.armed = 1; S.tick = 0; printf(C16 ": the air is out: every soldier suffocates, no more spawns\n"); c16NatStart(); c16BorisStart(); }
    else S.tick += g_ClockTimer;
    c16Soldiers();
    c16NatTick();
    c16BorisTick();
    c16Blink();
    c16Lines();
}
/* stage (re)start: lv.c calls this through portControl16Tick's level check; a restart in Control resets via the air state */
void portControl16Reset(void) { c16Reset(); }
/* test/diagnostics */
s32 portControl16Stats(s32 *choked, s32 *spawnBlocked, s32 *natState, f32 *routeLen, s32 *natFar, s32 *natHasDoor, f32 *doorAt, f32 *travelled)
{
    if (choked) *choked = S.choked;
    if (spawnBlocked) *spawnBlocked = S.spawnBlocked;
    if (natState) *natState = S.natState;
    if (routeLen) *routeLen = S.routeLen;
    if (natFar) *natFar = S.natFar;
    if (natHasDoor) *natHasDoor = S.natHasDoor;
    if (doorAt) *doorAt = S.doorAt;
    if (travelled) *travelled = S.travelled;
    return S.armed;
}
s32 portControl16Replots(void) { return S.nr.replots + S.br.replots; }
s32 portControl16BorisStats(s32 *state, s32 *pad, s32 *line, s32 *nmon)
{
    if (state) *state = S.borisState;
    if (pad) *pad = S.borisPad;
    if (line) *line = S.borisLine;
    if (nmon) *nmon = S.nmon;
    return S.br.orders;
}
const char *portControl16NatStateName(s32 st) { return st >= 0 && st <= C16N_UNTOUCHED ? kC16Nat[st] : "?"; }
