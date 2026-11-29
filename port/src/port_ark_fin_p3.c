/* Facility Finale package 3 (FINALE_SPEC 3.1 - 3.6): the glass room 62. See port_ark_fin_p3.h for the flow.
 * Runtime only; the stock setup and the ROM are untouched. The squad (spawn, march, "Fire!", their volley, the
 * timed break) is the v0.3.3 machinery of port_ark_facend.c, started and watched from here; this module owns
 * Alec (KF7 bursts from his tank-hall cover), the persistent holes, the jump, the fight and the handoff.
 * Coordinates are auth units: the panes come from the live props, the "into the room" axis from the legacy
 * glass layout; the landing spots are probed on the live floor geometry (never hard-coded). */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern float atan2f(float, float);
extern float sqrtf(float);
extern float fabsf(float);
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "game/chr.h"
#include "game/chrai.h"
#include "game/chraction.h"
#include "game/player.h"
#include "game/bondview.h"
#include "game/propobj.h"
#include "game/stan.h"
#include "game/model.h"
#include "port_animext.h"
#include "port_ark_geo.h"
#include "port_ark_facend.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_gun.h"
#include "port_ark_fin_decals.h"
#include "port_ark_fin_p3.h"
#include "port_ark_fin_squad.h"
#include "port_ark_ai.h"
#include "port_ark_fin_clip.h"
#include "port_ark_fin_bomb.h"
#include "port_ark_fin_p4.h"

extern f32 get_room_data_float2(void);
extern s32 g_GlobalTimer;
extern void chrDetectRooms(ChrRecord *self);
extern void modelSetAnimation(Model *model, ModelAnimation *anim, s32 flip, f32 start, f32 speed, f32 merge);
extern void setsubroty(Model *model, f32 angle);
extern void setsuboffset(Model *model, coord3d *offset);
extern s32 plot_course_for_actor(ChrRecord *self, coord3d *arg1, StandTile *stan, SPEED speed);
extern void chrStopFiring(ChrRecord *self);
extern void sub_GAME_7F04DCB4(ObjectRecord *obj);

#define P3 "ark: facend: p3"
#define TPS 60
#define P3_ALEC_CHR     0x83
#define P3_COVER_X      FACEND_ALEC_COVER_X   /* GM-28 #1: the front tank row (port_ark_fin_p2.h) */
#define P3_COVER_Z      FACEND_ALEC_COVER_Z
#define P3_HALL_FLOOR   ((f32)ARK_DY)
#define P3_UPPER_FLOOR  ((f32)ARK_FY)
#define P3_STAGGER      25         /* ticks between two jumpers */

#define FE_T(x) ((u16)((((u16)(x) & 0xffu) << 8) | (((u16)(x) >> 8) & 0xffu)))
static const u8 kP3Sleep[] = { label(0x00) ai_sleep goto_first(0x00) ai_list_end };
/* the landed jumpers: kneel fire at Bond, then at Alec */
static const u8 kP3Fight[] __attribute__((unused)) = {
    label(0x00)
    guard_try_fire_or_aim_at_target_kneel(FE_T(TARGET_BOND), 0, 0x02)
    label(0x01)
    guard_try_fire_or_aim_at_target_kneel(FE_T(TARGET_CHR), FE_T(P3_ALEC_CHR), 0x03)
    ai_sleep
    goto_first(0x00)
    label(0x02)
    ai_sleep
    if_guard_is_firing(0x12)
    goto_first(0x01)
    label(0x12)
    goto_first(0x02)
    label(0x03)
    ai_sleep
    if_guard_is_firing(0x13)
    goto_first(0x00)
    label(0x13)
    goto_first(0x03)
    ai_list_end
};

/* GM-19 (5.8): until the bomb is set the landed jumpers fight Alec only - Bond (in the rear, at the tank) is not
 * their target, and the gas tanks are protected (port_ark_fin_bomb.c) */
static const u8 kP3FightAlec[] __attribute__((unused)) = {
    label(0x00)
    guard_try_fire_or_aim_at_target_kneel(FE_T(TARGET_CHR), FE_T(P3_ALEC_CHR), 0x02)
    ai_sleep
    goto_first(0x00)
    label(0x02)
    ai_sleep
    if_guard_is_firing(0x12)
    goto_first(0x00)
    label(0x12)
    goto_first(0x02)
    ai_list_end
};
static const char *const kStage[] = { "none", "squad", "volley", "broken", "jump", "fight", "handoff" };
enum { JS_NONE, JS_TO_WINDOW, JS_AIR, JS_DONE, JS_DEAD };

typedef struct P3Jumper {
    ChrRecord *c; s16 num; s32 slot, pane, st, t, assist, stuck, hits, lastHitT, killTarget, dead, boosted, landed, lane, repl, killedBy;   /* killedBy 1 Alec 2 Bond (t1017u) */
    f32 realMax, wx, wy, wz, lx, ly, lz;
    FacendClip clip; s32 useClip, crossed;   /* GM-9: the box-authored jump clip drives him (port_ark_fin_clip.c) */
} P3Jumper;

static struct {
    s32 entered, stage, stT, abT, fireT, breakWhy, line;
    s32 burst, burstT, alecPane, bursts, decalPanes;
    s32 nJ, nextJumpT, kills, fightIdx, fightT, handoff, handoffRefused, killedByBond;
    s32 whatIfGlass, whatIfSquad, inOwn, coverPush, alecRounds, alecRoundsLogged;
    s32 crossed, crossJumper, crossT, alecRoundsPreCross, alecAimTicks, aimPane, suppressIdx, clipJumps, clipEnded;
    f32 laneIx, laneIz;   /* the glass wall's inside normal the lanes were laid out on */
    s32 lined, lineFired;   /* GM-25: jumpers in the line below / rounds a lined-up jumper fired (want 0) */
    P3Jumper j[FACEND_P3_SLOTS];
    s32 fightOn, fightOnTicks;   /* GM-28 #1: Alec fights on in the bomb wait */
    s32 nJ0, glassT, respawns, respawnJumped, respawnLanded, jumperDeaths, deathsAlec, deathsBond, respawnByBond, spawnFails, laneRr, nextNum;   /* GM-28 t1016u / t1017u */
    s32 owedT[FACEND_P3_RESPAWN_MAX], owedBond[FACEND_P3_RESPAWN_MAX], nOwed, owedTotal, owedDropped;
} Q;

static f32 sc(void) { f32 s = get_room_data_float2(); return s > 0.0001f ? s : 1.0f; }
static ChrRecord *alecC(void);
/* GM-26: the scene's sleep list = DIRECTOR on the Arkhangelsk AI layer for the squad (Alec keeps his tuned stock beats
 * in package 3: his cover, the kneel attacks) */
static void setAi(ChrRecord *c, const u8 *ai)
{
    if (!c) return;
    c->ailist = (AIRecord *)ai; c->aioffset = 0; c->sleep = 0; c->chrflags |= CHRFLAG_00040000;
    if (ai == kP3Sleep && c != alecC()) arkAiSetMode(c, ARK_AI_DIRECTOR, "p3: scene");
    else if (ai != kP3Sleep && c != alecC()) arkAiSetMode(c, ARK_AI_COMBAT, "p3: fight");
}
static void authOf(ChrRecord *c, f32 *x, f32 *y, f32 *z) { f32 s = sc(); *x = c->prop->pos.x / s; *y = c->prop->pos.y / s; *z = c->prop->pos.z / s; }
static f32 distTo(ChrRecord *c, f32 x, f32 z) { f32 ax, ay, az; authOf(c, &ax, &ay, &az); return sqrtf((ax - x) * (ax - x) + (az - z) * (az - z)); }
static void faceXZ(ChrRecord *c, f32 x, f32 z)
{
    f32 ax, ay, az;
    if (!c || !c->model || !c->prop) return;
    authOf(c, &ax, &ay, &az);
    if ((x - ax) * (x - ax) + (z - az) * (z - az) > 1e-4f) setsubroty(c->model, atan2f(x - ax, z - az));
}
static StandTile *tileAt(f32 x, f32 yAuth, f32 z, f32 *fyWorld)
{
    coord3d q; f32 s = sc(), y = 0; StandTile *t;
    q.x = x * s; q.y = (yAuth + 40.0f) * s; q.z = z * s;
    t = stanFindTileBelowPos(&q, NULL, &y);
    if (fyWorld) *fyWorld = y;
    return t;
}
static s32 runTo(ChrRecord *c, f32 x, f32 z, SPEED sp)
{
    f32 fy = 0, ax, ay, az; coord3d to; StandTile *t;
    if (!facend_chr_live(c)) return 0;
    authOf(c, &ax, &ay, &az);
    t = tileAt(x, ay, z, &fy);
    if (!t) { printf(P3 ": runTo %.0f %.0f: no floor\n", x, z); return 0; }
    to.x = x * sc(); to.y = fy; to.z = z * sc();
    return plot_course_for_actor(c, &to, t, sp);
}
static s32 placeChr(ChrRecord *c, f32 x, f32 yAuth, f32 z)
{
    f32 fy = 0, s = sc(); StandTile *t;
    if (!c || !c->prop) return 0;
    if (!(t = tileAt(x, yAuth, z, &fy))) return 0;
    c->prop->pos.x = x * s; c->prop->pos.y = fy + 22.0f * s; c->prop->pos.z = z * s;
    c->prop->stan = t;
    c->ground = fy;   /* chrDetectRooms boxes from ground to pos.y: a stale (upper floor) ground drops him from every room */
    chrDetectRooms(c);
    if (c->model) setsuboffset(c->model, &c->prop->pos);
    c->chrflags |= CHRFLAG_INIT;
    return 1;
}
static s32 glideStep(ChrRecord *c, f32 x, f32 z, f32 step)
{
    f32 ax, ay, az, dx, dz, d;
    if (!facend_chr_live(c)) return 0;
    authOf(c, &ax, &ay, &az);
    dx = x - ax; dz = z - az; d = sqrtf(dx * dx + dz * dz);
    if (d <= step) return placeChr(c, x, ay - 22.0f, z);
    faceXZ(c, x, z);
    return placeChr(c, ax + dx / d * step, ay - 22.0f, az + dz / d * step);
}
static void standStill(ChrRecord *c)
{
    if (!c || !c->model) return;
    chrStopFiring(c);
    if (c->actiontype != ACT_STAND) chrlvMergeKneelToStand(c, 12.0f);
}
static ChrRecord *alecC(void) { return facend_role_chr(FACEND_ROLE_ALEC); }
static s32 dying(ChrRecord *c) { return !c || chrIsDead(c) || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD || c->actiontype == ACT_PREARGH || (c->hidden & CHRHIDDEN_REMOVE); }
static s32 liveChr(ChrRecord *c) { return facend_chr_live(c) && !dying(c); }
static void handoff(ChrRecord *a);
static void stage(s32 st, const char *why)
{
    printf(P3 ": %s -> %s (%s, %d ticks)\n", kStage[Q.stage], kStage[st], why ? why : "", Q.stT);
    Q.stage = st; Q.stT = 0;
    if (st == P3S_HANDOFF) handoff(alecC());
}
const char *facend_p3_stage_name(s32 st) { return (st >= 0 && st <= P3S_HANDOFF) ? kStage[st] : "?"; }

/* ------------------------------------------------------------------ the panes */
static s32 paneUp(s32 k)
{
    ObjectRecord *o = portArkFacendPaneObj(k);
    return o && o->prop && !(o->state & PROPSTATE_DESTROYED);
}
static s32 paneAuth(s32 k, f32 *x, f32 *y, f32 *z)
{
    ObjectRecord *o = portArkFacendPaneObj(k);
    f32 s = sc();
    if (!o) return 0;
    *x = o->runtime_pos.x / s; *y = o->runtime_pos.y / s; *z = o->runtime_pos.z / s;
    return 1;
}
static s32 squadLive(void)
{
    s32 i, n = 0;
    for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) if (liveChr(portArkFacendGlassChr(i))) n++;
    return n;
}
static void watchPanes(void)
{
    s32 k;
    for (k = 0; k < 3; k++) { ObjectRecord *o = portArkFacendPaneObj(k); if (o && o->prop && !(Q.decalPanes & (1 << k)) && facend_decals_watch(o->prop)) Q.decalPanes |= 1 << k; }
}
/* the glass wall's inside normal (auth XZ): perpendicular to the line pane 311 -> pane 312, pointing to the squad's
 * layout centre (the room side); the hall is on the other side */
static s32 insideNormal(f32 *nx, f32 *nz)
{
    f32 ax, ay, az, bx, by, bz, wx, wz, l, cx = 0, cz = 0;
    if (!paneAuth(1, &ax, &ay, &az) || !paneAuth(2, &bx, &by, &bz) || !portArkFacendGlassLayout(&cx, &cz, NULL, NULL, NULL, NULL)) return 0;
    wx = bx - ax; wz = bz - az; l = sqrtf(wx * wx + wz * wz);
    if (l < 1.0f) return 0;
    *nx = -wz / l; *nz = wx / l;
    if ((cx - 0.5f * (ax + bx)) * *nx + (cz - 0.5f * (az + bz)) * *nz < 0.0f) { *nx = -*nx; *nz = -*nz; }
    return 1;
}
static void forceBreak(s32 why, const char *txt)
{
    if (portArkFacendGlassBroken()) return;
    Q.breakWhy = why;
    portArkFacendP3ForceBreak(txt);
}

/* ------------------------------------------------------------------ Alec */
s32 facend_p3_alec_pane(ChrRecord *self)
{
    if (!Q.entered || Q.stage != P3S_VOLLEY || !self || self != alecC()) return -1;
    return Q.alecPane;
}
static void faceGlass(ChrRecord *a)
{
    f32 ax, ay, az, bx, by, bz;
    if (a && a->actiontype == ACT_STAND && paneAuth(1, &ax, &ay, &az) && paneAuth(2, &bx, &by, &bz)) faceXZ(a, 0.5f * (ax + bx), 0.5f * (az + bz));
}
static void alecCover(ChrRecord *a, s32 dt)
{
    /* firing from cover: the kneel / fire clips must not walk him out into the hall */
    if ((a->actiontype == ACT_ATTACK || a->actiontype == ACT_ATTACKWALK || a->actiontype == ACT_KNEEL) && distTo(a, P3_COVER_X, P3_COVER_Z) > 4.0f) {
        f32 ax, ay, az; authOf(a, &ax, &ay, &az);
        if (a->actiontype == ACT_ATTACKWALK) { chrStopFiring(a); standStill(a); }
        placeChr(a, P3_COVER_X, ay - 22.0f, P3_COVER_Z);
        return;
    }
    if (distTo(a, P3_COVER_X, P3_COVER_Z) > 14.0f) {
        if (a->actiontype != ACT_GOPOS && a->actiontype != ACT_RUNPOS && (Q.coverPush += dt) > 30) { Q.coverPush = 0; runTo(a, P3_COVER_X, P3_COVER_Z, SPEED_RUN); }
        return;
    }
    Q.coverPush = 0;
}
static void alecVolley(ChrRecord *a, s32 dt)
{
    ObjectRecord *o;
    if (facend_gun_held(a) != FACEND_GUN_KF7) facend_gun_set(a, FACEND_GUN_KF7, 1, "package 3: Alec fights with the KF7 Soviet");
    Q.burstT += dt;
    if (!Q.burst) {
        if (Q.burstT < FACEND_P3_PAUSE_TICKS && Q.bursts) { faceGlass(a); return; }
        Q.alecPane = (Q.bursts & 1) ? 2 : 1;
        if (!paneUp(Q.alecPane)) Q.alecPane = 3 - Q.alecPane;
        if (!paneUp(Q.alecPane) || !(o = portArkFacendPaneObj(Q.alecPane))) return;
        Q.burst = 1; Q.burstT = 0; Q.bursts++;
        chrStopFiring(a);
        actor_kneel_aim_at_actor(a, TARGET_PAD | TARGET_AIM_ONLY, (s32)o->pad);   /* he only aims: no round until a jumper is across */
        printf(P3 ": Alec aims his KF7 at pane %d (pad %d, aim only, sweep %d)\n", Q.alecPane == 1 ? 311 : 312, (s32)o->pad, Q.bursts);
        return;
    }
    Q.alecAimTicks += dt;
    if (Q.burstT >= FACEND_P3_BURST_TICKS || !paneUp(Q.alecPane)) { Q.burst = 0; Q.burstT = 0; return; }   /* the next sweep re-aims (he stays down) */
    if ((a->actiontype != ACT_ATTACK || !(a->act_attack.attacktype & TARGET_AIM_ONLY)) && (o = portArkFacendPaneObj(Q.alecPane))) actor_kneel_aim_at_actor(a, TARGET_PAD | TARGET_AIM_ONLY, (s32)o->pad);
}
/* the glass is down but nobody is across yet: he keeps his KF7 on the opening (aim only) */
static void alecAimOpening(ChrRecord *a, s32 dt)
{
    ObjectRecord *o = portArkFacendPaneObj(FACEND_P3_LANE_PANE);
    if (!o) o = portArkFacendPaneObj(3 - FACEND_P3_LANE_PANE);
    Q.alecAimTicks += dt;
    if (!o) { faceGlass(a); return; }
    if (a->actiontype != ACT_ATTACK || !(a->act_attack.attacktype & TARGET_AIM_ONLY) || (s32)a->act_attack.entityid != (s32)o->pad) {
        if (a->actiontype == ACT_ATTACK) chrStopFiring(a);
        actor_kneel_aim_at_actor(a, TARGET_PAD | TARGET_AIM_ONLY, (s32)o->pad);
        if (Q.aimPane != (s32)o->pad + 1) { Q.aimPane = (s32)o->pad + 1; printf(P3 ": Alec holds his KF7 on the opening (pad %d, aim only) until the first jumper is across\n", (s32)o->pad); }
    }
}

/* ------------------------------------------------------------------ the jumpers */
static s32 jIdx(ChrRecord *c) { s32 i; for (i = 0; i < Q.nJ; i++) if (c && Q.j[i].c == c && c->chrnum == Q.j[i].num) return i; return -1; }
static s32 landingFor(s32 i, s32 pane, f32 *lx, f32 *ly, f32 *lz)
{
    f32 px, py, pz, ix = 0, iz = 0, ox, oz, rx, rz, d, fy = 0, s = sc(), side;
    f32 *lyp = ly;
    s32 hallRoom;
    if (!paneAuth(pane, &px, &py, &pz) || !insideNormal(&ix, &iz)) return 0;
    ox = -ix; oz = -iz;                      /* out of the room, toward the hall */
    rx = -oz; rz = ox;
    side = (i & 2) ? 16.0f : -16.0f;          /* two per opening, side by side */
    {   /* the open tank hall is the room of Alec's cover: the floor right under the glass is a closed room below 62 */
        f32 cy = 0;
        StandTile *ct = tileAt(P3_COVER_X, P3_HALL_FLOOR + 15.0f, P3_COVER_Z, &cy);
        hallRoom = ct ? (s32)ct->room : -1;
    }
    for (d = 40.0f; d <= 700.0f; d += 8.0f) {
        f32 x = px + ox * d + rx * side, z = pz + oz * d + rz * side, uy = 0;
        StandTile *hall = tileAt(x, P3_HALL_FLOOR + 15.0f, z, &fy);
        if (!hall || fy / s > P3_HALL_FLOOR + 30.0f) continue;
        if (hallRoom >= 0 && (s32)hall->room != hallRoom) continue;
        if (tileAt(x, P3_UPPER_FLOOR + 15.0f, z, &uy) && uy / s > P3_HALL_FLOOR + 40.0f) continue;   /* catwalk overhead: further out */
        *lx = x; *lz = z; *lyp = fy / s + 22.0f;
        return 1;
    }
    for (d = 30.0f; d <= 80.0f; d += 10.0f) {   /* fallback: the catwalk strip in front of the glass */
        f32 x = px + ox * d + rx * side, z = pz + oz * d + rz * side;
        if (!tileAt(x, P3_UPPER_FLOOR + 15.0f, z, &fy)) continue;
        *lx = x; *lz = z; *lyp = fy / s + 22.0f;
        printf(P3 ": jumper %d: no open hall floor beyond pane %d - lands on the catwalk\n", i, pane == 1 ? 311 : 312);
        return 1;
    }
    return 0;
}
static void pickJumpers(void)
{
    s32 i, k, used[PORT_ARK_FE_N_GLASS];
    f32 ix = 0, iz = 1.0f, ly = P3_UPPER_FLOOR, s = sc();
    memset(used, 0, sizeof used);
    if (!insideNormal(&ix, &iz)) printf(P3 ": no pane line - inside normal defaults to +z\n");
    printf(P3 ": glass wall inside normal %.2f %.2f (the hall is the other side)\n", ix, iz);
    Q.nJ = 0;
    Q.laneIx = ix; Q.laneIz = iz;
    for (k = 0; k < FACEND_P3_JUMPERS; k++) {
        static const f32 kOff[FACEND_P3_JUMPERS] = FACEND_P3_LANE_OFFS;
        s32 pane = (FACEND_P3_JUMP_ANIM >= 0) ? (k < 4 ? FACEND_P3_LANE_PANE : 3 - FACEND_P3_LANE_PANE) : ((k & 1) ? 2 : 1), best = -1;   /* GM-25: 4 lanes per pane */
        f32 px, py, pz, bd = 1e30f;
        if (!portArkFacendPaneObj(pane)) pane = 3 - pane;
        if (!paneAuth(pane, &px, &py, &pz)) continue;
        if (FACEND_P3_JUMP_ANIM >= 0) { px += -iz * kOff[k]; pz += ix * kOff[k]; }   /* this jumper's lane along the glass */
        for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) {
            ChrRecord *c = portArkFacendGlassChr(i);
            f32 d;
            if (used[i] || !liveChr(c)) continue;
            d = distTo(c, px, pz);
            if (d < bd) { bd = d; best = i; }
        }
        if (best < 0) break;
        used[best] = 1;
        {
            P3Jumper *j = &Q.j[Q.nJ];
            ChrRecord *c = portArkFacendGlassChr(best);
            memset(j, 0, sizeof *j);
            j->c = c; j->num = c->chrnum; j->slot = best; j->pane = pane; j->st = JS_NONE;
            j->wx = px + ix * FACEND_P3_LANE_IN; j->wz = pz + iz * FACEND_P3_LANE_IN; j->wy = ly;
            j->useClip = FACEND_P3_JUMP_ANIM >= 0 && portAnimExtAnim(FACEND_P3_JUMP_ANIM) != NULL;
            j->realMax = c->maxdamage > 0.5f ? c->maxdamage : 4.0f;
            j->killTarget = Q.nJ < FACEND_P3_ALEC_KILLS;
            if (j->useClip) {   /* the clip's own end: lane spot + R(heading) * path(end), on the hall floor */
                FacendClip t; f32 cy = 0, fy = 0;
                memset(&t, 0, sizeof t);
                t.c = c; t.path = port_anim_p3_glass_jump_path; t.n = FACEND_P3_JUMP_FRAMES; t.ax = j->wx; t.az = j->wz; t.th = atan2f(-ix, -iz); t.blendF = 1.0f;
                facend_clip_point(&t, (f32)(FACEND_P3_JUMP_FRAMES - 1), &j->lx, &cy, &j->lz);
                if (tileAt(j->lx, P3_HALL_FLOOR + 15.0f, j->lz, &fy)) j->ly = fy / s + 22.0f;
                else { j->useClip = 0; printf(P3 ": jumper %d: no hall floor at the clip's end %.1f %.1f - the stock exit\n", Q.nJ, j->lx, j->lz); }
            }
            if (!j->useClip && !landingFor(Q.nJ, pane, &j->lx, &j->ly, &j->lz)) { j->lx = j->wx; j->lz = j->wz; j->ly = ly + 22.0f; printf(P3 ": jumper %d: no landing found - stays at the opening\n", Q.nJ); }
            printf(P3 ": jumper %d = squad %d (chr 0x%x) through pane %d: window %.1f %.1f -> landing %.1f %.1f %.1f%s\n", Q.nJ, best, (u32)(u16)c->chrnum,
                   pane == 1 ? 311 : 312, j->wx, j->wz, j->lx, j->ly, j->lz, j->killTarget ? " (Alec's target)" : "");
            j->lane = Q.nJ;
            Q.nJ++;
        }
    }
    Q.nJ0 = Q.nJ;
    Q.nextJumpT = 0;
}
static void jumpBegin(P3Jumper *j, s32 i)
{
    ChrRecord *c = j->c;
    f32 s = sc();
    if (!liveChr(c)) return;
    chrStopFiring(c);
    setAi(c, kP3Sleep);
    c->chrflags |= CHRFLAG_INVINCIBLE;   /* the jump is a stunt: nobody drops him mid-air */
    if (j->useClip) {
        f32 fy = 0, ax, ay, az;
        authOf(c, &ax, &ay, &az);
        if (!tileAt(ax, ay - 22.0f, az, &fy)) fy = (j->wy) * s;
        if (facend_clip_begin(&j->clip, c, portAnimExtAnim(FACEND_P3_JUMP_ANIM), port_anim_p3_glass_jump_path, FACEND_P3_JUMP_FRAMES,
                              j->wx, j->wz, atan2f(-Q.laneIx, -Q.laneIz), fy / s, FACEND_P3_JUMP_SPEED, 6.0f, 1, 8.0f)) {
            j->st = JS_AIR; j->t = 0; if (j->repl) Q.respawnJumped++; else Q.clipJumps++;
            printf(P3 ": jumper %d (chr 0x%x) jumps through pane %d (clip %d, lane %.1f %.1f -> %.1f %.1f)\n", i, (u32)(u16)j->num, j->pane == 1 ? 311 : 312,
                   FACEND_P3_JUMP_ANIM, j->wx, j->wz, j->lx, j->lz);
            return;
        }
        j->useClip = 0;
        printf(P3 ": jumper %d: the clip did not start - the stock exit\n", i);
    }
    if (!portArkFacendExitBegin(c, c->prop->pos.x, c->prop->pos.y, c->prop->pos.z, j->lx * s, j->ly * s, j->lz * s)) {
        placeChr(c, j->lx, j->ly - 22.0f + 30.0f, j->lz);
        j->st = JS_DONE; j->stuck++;
        printf(P3 ": jumper %d: no exit slot - placed on the landing\n", i);
        return;
    }
    if (FACEND_P3_JUMP_ANIM >= 0 && c->model) {   /* the approved clip hook: plays through the sprint and the arc */
        ModelAnimation *an = portAnimExtAnim(FACEND_P3_JUMP_ANIM);
        if (an) modelSetAnimation(c->model, an, 0, 0.0f, 0.5f, 0.0f);
    }
    j->st = JS_AIR; j->t = 0; if (j->repl) Q.respawnJumped++;
    printf(P3 ": jumper %d (chr 0x%x) jumps through pane %d\n", i, (u32)(u16)j->num, j->pane == 1 ? 311 : 312);
}
/* GM-25 (Rudi t918u): a landed jumper lines up on his landing spot (the lanes put the eight in one row along the
 * glass, below it) and holds his gun on Alec - he does NOT fire (the stock "original" line-up) */
static void holdLine(ChrRecord *c)
{
    ChrRecord *a = alecC();
    if (!liveChr(c) || !a) return;
    if (c->ailist != (AIRecord *)kP3Sleep) setAi(c, kP3Sleep);
    if (c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS || c->actiontype == ACT_ANIM) return;
    if (c->actiontype != ACT_ATTACK || !(c->act_attack.attacktype & TARGET_AIM_ONLY) || (s32)(u16)c->act_attack.entityid != (s32)(u16)a->chrnum) {
        chrStopFiring(c); actor_aim_at_actor(c, TARGET_CHR | TARGET_AIM_ONLY, a->chrnum);
    }
}
static void jumpLand(P3Jumper *j, s32 i)
{
    ChrRecord *c = j->c;
    ChrRecord *a = alecC();
    f32 x, y, z;
    if (j->useClip) {
        if (j->clip.on) { j->lx = j->clip.x; j->lz = j->clip.z; }   /* no pop: where the clip put him */
        facend_clip_release(&j->clip, j->ly - 22.0f);
        if (c->actiontype == ACT_ANIM) { c->actiontype = ACT_STAND; chrlvMergeKneelToStand(c, 12.0f); }   /* the clip ends in the idle pose */
    } else portArkFacendExitRelease(c);
    authOf(c, &x, &y, &z);
    if (!placeChr(c, j->lx, j->ly - 22.0f + 15.0f, j->lz)) placeChr(c, x, y, z);
    c->chrflags &= ~CHRFLAG_INVINCIBLE;
    c->chrflags |= CHRFLAG_CAN_SHOOT_CHRS;
    c->alertness = 255;
    if (a) faceXZ(c, a->prop->pos.x / sc(), a->prop->pos.z / sc());
    c->seen_bond_time = g_GlobalTimer;
    j->st = JS_DONE; j->landed = 1;
    if (j->repl) Q.respawnLanded++;
    holdLine(c);   /* GM-25: lines up and holds - no fire (was kP3Fight / kP3FightAlec) */
    if (!j->repl) Q.lined++;   /* (the first eight - the replacements are counted in respawnLanded) */
    facend_squad_join(c, SQT_LOWER, j->lx, j->lz, NULL, NULL, 1, "a jumper landed: his post in the line below the glass");   /* GM-26 */
    printf(P3 ": jumper %d landed at %.1f %.1f %.1f room %d (%d ticks) - in the line below the glass, aim only at Alec\n", i, j->lx, c->prop->pos.y / sc(), j->lz,
           c->prop->stan ? (s32)c->prop->stan->room : -1, j->t);
}
/* GM-28 (Rudi t1016u / t1017u): "es sollen immer guards aus dem glasraum kommen und runterspringen" - every jumper
 * down (Alec's kill or Bond's) owes a replacement: FACEND_P3_RESPAWN_DELAY later a soldier appears at the back of
 * room 62 and takes a free lane (its first man is down) - the run to the opening, the jump, the line below */
#define FACEND_P3_RESPAWN_DELAY 45
extern s32 facend_p4_abs_t(void);
extern s32 facend_p4_surrendered(void);
extern ChrRecord *portArkFacendSpawnSoldier(s32 body, s32 chrnum);
extern s32 chrGetNumFree(void);
s32 facend_p3_respawn_on(void)
{
    FacendPhase ph = facend_phase();
    return Q.entered && Q.nJ0 > 0 && portArkFacendGlassBroken() && !facend_p4_surrendered()
        && ph >= FACEND_PHASE_GLASS_VOLLEY && ph <= FACEND_PHASE_DOOR_BLAST_STORM;
}
s32 facend_p3_glass_t(void) { return Q.entered && Q.glassT > 0 ? Q.glassT - 1 : -1; }
static void oweReplacement(s32 byBond, s32 i)
{
    if (!facend_p3_respawn_on()) return;
    if (Q.owedTotal >= FACEND_P3_RESPAWN_MAX) { printf(P3 ": jumper %d down - the replacement cap (%d) is reached\n", i, FACEND_P3_RESPAWN_MAX); return; }
    Q.owedT[Q.nOwed] = Q.stT + FACEND_P3_RESPAWN_DELAY; Q.owedBond[Q.nOwed] = byBond; Q.nOwed++; Q.owedTotal++;
    printf(P3 ": GM-28: jumper %d down (%s) - the glass room sends a replacement (%d owed)\n", i, byBond ? "Bond's kill" : "Alec's kill", Q.nOwed);
}
static s32 freeLane(void)
{
    s32 k, i, n = Q.nJ0;
    for (k = 0; k < n; k++) {
        s32 L = (Q.laneRr + k) % n, busy = 0;
        for (i = 0; i < Q.nJ; i++) if (Q.j[i].lane == L && Q.j[i].st != JS_DEAD) { busy = 1; break; }
        if (!busy) { Q.laneRr = (L + 1) % n; return L; }
    }
    return -1;
}
static s32 claimNum3(void)
{
    s32 n;
    for (n = 0; n < 64; n++) {
        s32 num = 0x1C0 + (Q.nextNum++ & 0x3f), i, used = 0;   /* replacement jumpers 0x1c0 .. 0x1ff (squad 0x180.., pursuers 0x140.., storm 0xd0..) */
        for (i = 0; i < g_NumChrSlots; i++) if (g_ChrSlots[i].model && g_ChrSlots[i].chrnum == num) { used = 1; break; }
        if (!used) return num;
    }
    return 0x1ff;
}
static void respawnTick(void)
{
    s32 k, L;
    ChrRecord *c;
    P3Jumper *j, *src;
    if (!Q.nOwed) return;
    if (!facend_p3_respawn_on()) { printf(P3 ": GM-28: the glass room stops sending men (%d owed dropped)\n", Q.nOwed); Q.owedDropped += Q.nOwed; Q.nOwed = 0; return; }
    if (Q.stT < Q.owedT[0] || Q.nJ >= FACEND_P3_SLOTS) return;
    if ((L = freeLane()) < 0) return;
    if (chrGetNumFree() < 2 || facend_slot_claimable() < 0) { Q.spawnFails++; Q.owedT[0] = Q.stT + 30; return; }
    if (!(c = portArkFacendSpawnSoldier(BODY_Russian_Soldier, claimNum3()))) { Q.spawnFails++; Q.owedT[0] = Q.stT + 30; return; }
    src = &Q.j[L];
    {   /* he comes in at the back of room 62, behind his lane (out of the line of the panes) */
        f32 x = src->wx + Q.laneIx * 70.0f, z = src->wz + Q.laneIz * 70.0f;
        if (!placeChr(c, x, P3_UPPER_FLOOR, z) && !placeChr(c, src->wx + Q.laneIx * 40.0f, P3_UPPER_FLOOR, src->wz + Q.laneIz * 40.0f) && !placeChr(c, 1600.0f, P3_UPPER_FLOOR, -470.0f)) {
            c->hidden |= CHRHIDDEN_REMOVE; Q.spawnFails++; Q.owedT[0] = Q.stT + 30;
            printf(P3 ": GM-28: no floor in room 62 for a replacement\n");
            return;
        }
    }
    j = &Q.j[Q.nJ];
    memset(j, 0, sizeof *j);
    j->c = c; j->num = c->chrnum; j->slot = -1; j->pane = src->pane; j->st = JS_NONE; j->lane = L; j->repl = 1;
    j->wx = src->wx; j->wz = src->wz; j->wy = src->wy; j->lx = src->lx; j->ly = src->ly; j->lz = src->lz;
    j->useClip = src->useClip;
    j->realMax = c->maxdamage > 0.5f ? c->maxdamage : 4.0f;
    j->killTarget = 1;
    c->alertness = 255;
    setAi(c, kP3Sleep);
    Q.respawns++; if (Q.owedBond[0]) Q.respawnByBond++;
    printf(P3 ": GM-28: REPLACEMENT %d (jumper %d, chr 0x%x, for %s) comes into room 62 - lane %d, pane %d\n", Q.respawns, Q.nJ, (u32)(u16)c->chrnum,
           Q.owedBond[0] ? "Bond's kill" : "Alec's kill", L, j->pane == 1 ? 311 : 312);
    Q.nJ++;
    for (k = 1; k < Q.nOwed; k++) { Q.owedT[k - 1] = Q.owedT[k]; Q.owedBond[k - 1] = Q.owedBond[k]; }
    Q.nOwed--;
}
static void tickJumpers(s32 dt)
{
    s32 i;
    Q.nextJumpT -= dt;
    respawnTick();
    for (i = 0; i < Q.nJ; i++) {
        P3Jumper *j = &Q.j[i];
        ChrRecord *c = j->c;
        if (j->st == JS_DEAD) continue;
        if (!c || c->chrnum != j->num || !facend_chr_live(c) || dying(c)) {
            if (j->st == JS_AIR && !j->useClip) portArkFacendExitRelease(c);
            if (j->st == JS_AIR && j->useClip && j->clip.on) {   /* down mid-jump: the engine takes him on the floor below */
                f32 fy = 0;
                facend_clip_release(&j->clip, tileAt(j->clip.x, j->clip.y, j->clip.z, &fy) ? fy / sc() : P3_HALL_FLOOR);
            }
            if (!j->dead) {
                j->killedBy = (j->hits >= FACEND_P3_NEED(i)) ? 1 : 2;   /* Alec's counted kill, else Bond's (or a stray) */
                Q.jumperDeaths++; if (j->killedBy == 1) Q.deathsAlec++; else Q.deathsBond++;
                printf(P3 ": jumper %d (chr 0x%x) down (%s, killed by %s)\n", i, (u32)(u16)j->num, j->st == JS_DONE ? "after landing" : "before the jump", j->killedBy == 1 ? "Alec" : "Bond");
                oweReplacement(j->killedBy == 2, i);
            }
            j->dead = 1; j->st = JS_DEAD;
            continue;
        }
        j->t += dt;
        if (j->boosted && !Q.inOwn) { c->maxdamage = j->realMax; j->boosted = 0; if (c->damage > j->realMax * 0.75f) c->damage = j->realMax * 0.6f; }
        switch (j->st) {
        case JS_NONE:
            if (Q.nextJumpT > 0) break;
            Q.nextJumpT = P3_STAGGER;
            standStill(c); setAi(c, kP3Sleep);
            c->chrflags |= CHRFLAG_INVINCIBLE;   /* the short sprint to the opening is part of the stunt (stray KF7 rounds through the hole) */
            runTo(c, j->wx, j->wz, SPEED_SPRINT);
            j->st = JS_TO_WINDOW; j->t = 0;
            break;
        case JS_TO_WINDOW:
            if (distTo(c, j->wx, j->wz) < 12.0f || j->t > 9 * TPS) {
                if (j->t > 9 * TPS) { j->stuck++; placeChr(c, j->wx, j->wy, j->wz); printf(P3 ": jumper %d slow to the opening - placed there\n", i); }
                jumpBegin(j, i);
                break;
            }
            if (c->actiontype != ACT_GOPOS && c->actiontype != ACT_RUNPOS && j->t % 30 < dt) runTo(c, j->wx, j->wz, SPEED_SPRINT);
            if (j->t > 4 * TPS) { if (!j->assist++) printf(P3 ": jumper %d slow to the opening (%.1f off) - assist steps\n", i, distTo(c, j->wx, j->wz)); glideStep(c, j->wx, j->wz, 2.5f); }
            break;
        case JS_DONE:
            if (j->t % 20 < dt && !facend_p4_owns_glass()) holdLine(c);
            if (c->actiontype == ACT_ATTACK && !(c->act_attack.attacktype & TARGET_AIM_ONLY)) { Q.lineFired++; holdLine(c); }
            if (getenv("GE_P3DBG") && (j->t % 60) < dt) {
                extern void chraiGetPropRoomIds(PropRecord *self, s32 *roomids);
                extern u8 getROOMID_isRendered(int roomID);
                s32 rr[8], k;
                chraiGetPropRoomIds(c->prop, rr);
                printf(P3 ": dbg jumper %d pos %.0f %.0f %.0f ground %.0f fade %d hidden 0x%x flags 0x%x act %d rooms:", i, c->prop->pos.x, c->prop->pos.y, c->prop->pos.z, c->ground, (s32)c->fadealpha, (u32)c->hidden, (u32)c->chrflags, (s32)c->actiontype);
                for (k = 0; k < 8 && rr[k] >= 0; k++) printf(" %d%s", rr[k], getROOMID_isRendered(rr[k]) ? "R" : "-");
                printf("\n");
            }
            break;
        case JS_AIR:
            if (j->useClip) {
                if (j->clip.ended) { if (!j->repl) Q.clipEnded++; jumpLand(j, i); }
                else if (j->t > 8 * TPS) { j->stuck++; printf(P3 ": jumper %d: the clip did not end in 8 s (frame %.1f) - landed\n", i, j->clip.frame); jumpLand(j, i); }
                break;
            }
            if (portArkFacendExitDone(c) || j->t > 4 * TPS) { if (j->t > 4 * TPS) j->stuck++; jumpLand(j, i); }
            break;
        default: break;
        }
    }
}
static s32 jumpersResolved(void)
{
    s32 i;
    for (i = 0; i < Q.nJ0; i++) if (Q.j[i].st != JS_DONE && Q.j[i].st != JS_DEAD) return 0;
    return 1;
}

/* ------------------------------------------------------------------ Alec's counted hits on the landed jumpers */
static void ownHit(s32 i, const char *why)
{
    P3Jumper *j = &Q.j[i];
    ChrRecord *c = j->c, *a = alecC();
    coord3d dir;
    s32 lethal;
    if (!liveChr(c) || j->st != JS_DONE) return;   /* only a landed jumper takes counted hits (mid-jump he is a stunt) */
    j->hits++; j->lastHitT = Q.fightT;
    lethal = j->hits >= FACEND_P3_NEED(i);
    dir.x = a ? c->prop->pos.x - a->prop->pos.x : 0.0f; dir.y = 0.0f; dir.z = a ? c->prop->pos.z - a->prop->pos.z : 1.0f;
    c->chrflags &= ~CHRFLAG_INVINCIBLE;
    if (lethal) { c->maxdamage = j->realMax; j->boosted = 0; c->damage = j->realMax; }
    else if (!j->boosted) { j->realMax = c->maxdamage > 0.5f ? c->maxdamage : j->realMax; c->maxdamage = 1000.0f; j->boosted = 1; }
    Q.inOwn = 1;
    handles_shot_actors(c, HIT_CHEST, &dir, ITEM_AK47, 0);
    Q.inOwn = 0;
    printf(P3 ": Alec hit %d/%d on jumper %d (chr 0x%x)%s (%s)\n", j->hits, FACEND_P3_NEED(i), i, (u32)(u16)j->num, lethal ? " - lethal" : "", why);
    if (lethal) Q.kills++;
}
void facend_p3_alec_fired(ChrRecord *shooter)
{
    s32 i = Q.fightIdx;
    if (!Q.entered || !shooter || shooter != alecC()) return;
    Q.alecRounds++;
    if (!Q.crossed && Q.alecRoundsLogged < 6) { Q.alecRoundsLogged++; printf(P3 ": WARNING: Alec fired a round before any jumper was across (stage %s)\n", kStage[Q.stage]); }
    if (Q.stage == P3S_VOLLEY && Q.alecRoundsLogged < 3) { Q.alecRoundsLogged++; printf(P3 ": Alec KF7 round %d at the glass (attack type 0x%x id %d)\n", Q.alecRounds, (u32)shooter->act_attack.attacktype, (s32)shooter->act_attack.entityid); }
    if (i < 0 || i >= Q.nJ) return;
    if (Q.stage != P3S_JUMP && Q.stage != P3S_FIGHT) return;
    if (Q.j[i].st != JS_DONE || (shooter->act_attack.attacktype & TARGET_CHR) == 0 || (s32)(u16)shooter->act_attack.entityid != (s32)(u16)Q.j[i].num) return;
    if (Q.j[i].hits > 0 && Q.fightT - Q.j[i].lastHitT < 10) return;
    ownHit(i, "Alec's KF7 round");
}
void facend_p3_note_hit(ChrRecord *c, s32 byPlayer)
{
    s32 i;
    P3Jumper *j;
    if (!Q.entered || (i = jIdx(c)) < 0) return;
    j = &Q.j[i];
    if (byPlayer) { if (j->boosted) { c->maxdamage = j->realMax; j->boosted = 0; } return; }
    if (Q.inOwn || !j->killTarget) return;
    if (!j->boosted) { j->realMax = c->maxdamage > 0.5f ? c->maxdamage : j->realMax; c->maxdamage = 1000.0f; j->boosted = 1; }   /* a stray round: Alec's count decides */
}
/* GM-28 #1 (Rudi t976u): after the handoff (the bomb wait) Alec does not stand idle - he fights on against every
 * landed jumper still up (facend_p3_fight_on, port_ark_fin_p4.c); package 3 itself keeps its kill count */
static s32 p3Cap(void) { return Q.fightOn ? 100000 : FACEND_P3_ALEC_KILLS; }   /* GM-28 t1016u: in the fight-on the glass room keeps sending men - no cap */
extern void facend_alec_engaged(void);
static void alecFight(ChrRecord *a, s32 dt);
s32 facend_p3_fight_on(ChrRecord *a, s32 dt)
{
    s32 k, live = 0;
    if (!Q.entered || !a || !facend_chr_live(a)) return 0;
    for (k = 0; k < Q.nJ; k++) if (Q.j[k].st == JS_DONE && liveChr(Q.j[k].c)) live++;
    if (!live) { if (Q.fightOn == 1) { Q.fightOn = 2; printf(P3 ": GM-28: Alec fought on - no landed jumper left (%d kills)\n", Q.kills); } return 0; }
    if (!Q.fightOn) { Q.fightOn = 1; Q.fightIdx = -1; printf(P3 ": GM-28: the bomb wait - Alec fights on against the %d landed jumper(s) still up\n", live); }
    if (Q.fightOn == 2) Q.fightOn = 1;
    for (k = 0; k < Q.nJ; k++) if (Q.j[k].st == JS_DONE && liveChr(Q.j[k].c)) Q.j[k].killTarget = 1;
    a->chrflags |= CHRFLAG_INVINCIBLE;
    Q.fightOnTicks += dt;
    alecFight(a, dt);
    return 1;
}
s32 facend_p3_fight_on_ticks(void) { return Q.fightOnTicks; }
static void alecFight(ChrRecord *a, s32 dt)
{
    s32 i = Q.fightIdx;
    if (facend_gun_held(a) != FACEND_GUN_KF7) facend_gun_set(a, FACEND_GUN_KF7, 1, "package 3: Alec fights with the KF7 Soviet");
    if (Q.kills >= p3Cap()) { if (a->actiontype == ACT_ATTACK) standStill(a); faceGlass(a); return; }
    if (!Q.crossed) { alecAimOpening(a, dt); return; }   /* FINALE_SPEC 3.3: aim only until the first jumper is across */
    if (i < 0 || i >= Q.nJ || Q.j[i].st != JS_DONE || !liveChr(Q.j[i].c)) {
        s32 k;
        if (i >= 0 && i < Q.nJ && Q.j[i].killTarget && Q.j[i].st == JS_DEAD && Q.j[i].hits < FACEND_P3_NEED(i)) {
            Q.killedByBond++; Q.j[i].killTarget = 0;
        }
        Q.fightIdx = -1;
        for (k = 0; k < Q.nJ; k++) if (Q.j[k].killTarget && Q.j[k].st == JS_DONE && liveChr(Q.j[k].c)) { Q.fightIdx = k; break; }
        if (Q.fightIdx < 0)   /* a target went to Bond: the next landed jumper takes his place, never more than the kill count */
            for (k = 0; k < Q.nJ; k++) if (!Q.j[k].killTarget && Q.j[k].st == JS_DONE && liveChr(Q.j[k].c) && Q.kills < p3Cap()) { Q.j[k].killTarget = 1; Q.fightIdx = k; break; }
        if (Q.fightIdx < 0) {   /* nobody landed yet: he opens up on the jumper who is across (a stunt: the rounds only flinch him) */
            s32 sIdx = -1;
            for (k = 0; k < Q.nJ; k++) if (Q.j[k].crossed && Q.j[k].st == JS_AIR && facend_chr_live(Q.j[k].c)) { sIdx = k; break; }
            if (sIdx < 0) { if (a->actiontype == ACT_ATTACK && !(a->act_attack.attacktype & TARGET_AIM_ONLY)) standStill(a); if (a->actiontype != ACT_ATTACK) faceGlass(a); return; }
            if (a->actiontype != ACT_ATTACK || (a->act_attack.attacktype & TARGET_AIM_ONLY) || (s32)(u16)a->act_attack.entityid != (s32)(u16)Q.j[sIdx].num) {
                if (a->actiontype == ACT_ATTACK) chrStopFiring(a);
                actor_kneel_aim_at_actor(a, TARGET_CHR, (s32)Q.j[sIdx].num);
                if (Q.suppressIdx != sIdx + 1) { Q.suppressIdx = sIdx + 1; printf(P3 ": Alec opens fire on jumper %d (chr 0x%x) - across the glass\n", sIdx, (u32)(u16)Q.j[sIdx].num); }
            }
            return;
        }
        Q.fightT = 0;
        chrStopFiring(a);
        actor_kneel_aim_at_actor(a, TARGET_CHR, (s32)Q.j[Q.fightIdx].num);
        printf(P3 ": Alec KF7 at jumper %d (chr 0x%x)\n", Q.fightIdx, (u32)(u16)Q.j[Q.fightIdx].num);
        return;
    }
    facend_alec_engaged();
    Q.fightT += dt;
    if (a->actiontype != ACT_ATTACK || (s32)(u16)a->act_attack.entityid != (s32)(u16)Q.j[i].num) actor_kneel_aim_at_actor(a, TARGET_CHR, (s32)Q.j[i].num);
    if (Q.fightT - Q.j[i].lastHitT > 75 && Q.fightT > 75) ownHit(i, "no round landed in 1.25 s: forced");
}

/* ------------------------------------------------------------------ the clip drive (after the action tick) */
void facend_p3_stamp(void)
{
    s32 i;
    f32 px, py, pz;
    if (!Q.entered || Q.stage < P3S_JUMP) return;
    if (!paneAuth(FACEND_P3_LANE_PANE, &px, &py, &pz)) return;
    for (i = 0; i < Q.nJ; i++) {
        P3Jumper *j = &Q.j[i];
        if (!j->useClip || j->st != JS_AIR || !j->clip.on) continue;
        if (!j->c || j->c->chrnum != j->num || dying(j->c)) continue;
        facend_clip_stamp(&j->clip);
        if (!j->crossed && (j->clip.x - px) * Q.laneIx + (j->clip.z - pz) * Q.laneIz < FACEND_P3_CROSS_IN) {
            j->crossed = 1;
            if (!Q.crossed) {
                Q.crossed = 1; Q.crossJumper = i; Q.crossT = Q.abT; Q.alecRoundsPreCross = Q.alecRounds;
                printf(P3 ": jumper %d (chr 0x%x) is across the glass (clip frame %.1f, pelvis %.1f %.1f %.1f) - Alec may fire now (%d round(s) before)\n",
                       i, (u32)(u16)j->num, j->clip.frame, j->clip.x, j->clip.y, j->clip.z, Q.alecRounds);
            }
        }
    }
}

/* ------------------------------------------------------------------ reset / enter / tick */
void facend_p3_reset(void)
{
    memset(&Q, 0, sizeof Q);
    Q.fightIdx = -1;
    facend_decals_reset();
}
void facend_p3_enter(void)
{
    ChrRecord *a = alecC();
    facend_p3_reset();
    Q.entered = 1;
    portArkFacendP3Begin("package 3: the glass room");
    watchPanes();
    if (a) {
        a->chrflags |= CHRFLAG_INVINCIBLE | CHRFLAG_CAN_SHOOT_CHRS;
        a->accuracyrating = 100;
        setAi(a, kP3Sleep);
        if (facend_gun_held(a) != FACEND_GUN_KF7) facend_gun_set(a, FACEND_GUN_KF7, 1, "package 3 start: the KF7 Soviet");
    }
    stage(P3S_SQUAD, "Ourumov's squad comes into the glass room");
}
static void ourumovSafe(void)
{
    ChrRecord *o = portArkFacendGlassChr(0);
    s32 i;
    if (liveChr(o)) o->chrflags |= CHRFLAG_INVINCIBLE;   /* package 4 needs him */
    /* GM-26 (Rudi t933u): from the broken glass on Ourumov does not storm the glass wall any more (his stock attack ran
     * him on the spot into it): DIRECTOR, he holds in the glass room and keeps his gun on Bond (aim only) until
     * package 4 sends him down; the glass room's other men fight on the stock script with the stuck guard (COMBAT) */
    if (!portArkFacendGlassBroken() || facend_p4_owns_glass()) return;
    if (liveChr(o) && arkAiMode(o) != ARK_AI_DIRECTOR) {
        chrStopFiring(o);
        arkAiDirHold(o);
        arkAiDirAim(o, TARGET_BOND, 0, 0);
        printf(P3 ": Ourumov (chr 0x%x) holds in the glass room behind the broken panes, gun on Bond (director)\n", (u32)(u16)o->chrnum);
    }
    for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) {
        ChrRecord *c = portArkFacendGlassChr(i);
        if (liveChr(c) && !facend_p3_is_jumper(c) && arkAiMode(c) == ARK_AI_STOCK) arkAiSetMode(c, ARK_AI_COMBAT, "p3: glass room, after the break");
    }
}
static void whatIfs(void)
{
    if (portArkFacendGlassBroken()) return;
    if (Q.stage == P3S_SQUAD && ((portArkFacendPaneObj(1) && !paneUp(1)) || (portArkFacendPaneObj(2) && !paneUp(2)))) {   /* during the volley the squad's own rounds break them */
        Q.whatIfGlass = 1;
        printf(P3 ": What-If: pane %s broken before the squad's break - the break happens now\n", !paneUp(1) ? "311" : "312");
        forceBreak(2, "What-If: Bond broke the glass first");
        return;
    }
    if (portArkFacendGlassSpawned() > 0 && squadLive() == 0) {
        Q.whatIfSquad = 1;
        printf(P3 ": What-If: the whole squad is down before the break - break + handoff, no jump\n");
        forceBreak(3, "What-If: the squad is down");
    }
}
static void handoff(ChrRecord *a)
{
    if (Q.handoff) return;
    Q.handoff = 1;
    if (a) { chrStopFiring(a); standStill(a); }
    if (!facend_set_phase(FACEND_PHASE_DOOR_BLAST_STORM, "package 3 done: the decoder-door blast")) {
        Q.handoffRefused = 1;
        printf(P3 ": handoff to package 4 (DOOR_BLAST_STORM) - not built yet: the finale holds here (Alec in cover, the survivors fight)\n");
    }
}
void facend_p3_tick(s32 dt)
{
    ChrRecord *a = alecC();
    if (!Q.entered) facend_p3_enter();
    Q.stT += dt; Q.abT += dt;
    watchPanes();
    if (!Q.glassT && portArkFacendGlassBroken()) { Q.glassT = facend_p4_abs_t() + 1; printf(P3 ": GM-28: the glass is down at clock %d - the decoder door blows at +%d s\n", Q.glassT - 1, FACEND_P4_GLASS_TO_BLAST / TPS); }
    facend_decals_tick();
    ourumovSafe();
    if (a) alecCover(a, dt);
    if (Q.glassT && Q.stage >= P3S_BROKEN && Q.stage < P3S_HANDOFF && facend_p4_abs_t() - (Q.glassT - 1) >= FACEND_P4_GLASS_TO_BLAST - 2) {   /* GM-28 t1016u */
        printf(P3 ": GM-28: 20 s since the glass broke during %s (kills %d) - handoff: the decoder door blows\n", kStage[Q.stage], Q.kills);
        stage(P3S_HANDOFF, "20 s after the glass");
    }
    if (facend_bomb_planted() && Q.stage >= P3S_BROKEN && Q.stage < P3S_HANDOFF) {   /* GM-19: the bomb is set - the door blows now */
        printf(P3 ": the 6-minute bomb is set during %s (kills %d) - handoff: the decoder door blows\n", kStage[Q.stage], Q.kills);
        stage(P3S_HANDOFF, "the bomb is set");
    }
    switch (Q.stage) {
    case P3S_SQUAD:
        if (Q.stT >= FACEND_P3_FIRE_BEAT) portArkFacendP3Release("package 3: Alec in cover, the beat is over");   /* GM-18: the pre-staged squad's Fire! */
        whatIfs();
        if (portArkFacendGlassBroken()) { stage(P3S_BROKEN, "glass down"); break; }
        if (portArkFacendFireOn()) { Q.fireT = 0; stage(P3S_VOLLEY, "Fire!"); break; }
        if (Q.stT > FACEND_P3_SQUAD_TIMEOUT) { printf(P3 ": the squad never got to Fire! in %d s - the break happens anyway\n", FACEND_P3_SQUAD_TIMEOUT / TPS); forceBreak(4, "squad timeout"); }
        if (a && a->actiontype != ACT_STAND && a->actiontype != ACT_GOPOS && a->actiontype != ACT_RUNPOS) standStill(a);
        faceGlass(a);
        break;
    case P3S_VOLLEY:
        Q.fireT += dt;
        whatIfs();
        if (portArkFacendGlassBroken()) { if (!Q.breakWhy) Q.breakWhy = 1; if (a) { chrStopFiring(a); standStill(a); } Q.burst = 0; stage(P3S_BROKEN, "glass down"); break; }
        if (a) alecVolley(a, dt);
        if (Q.fireT > FACEND_P3_FIRE_TIMEOUT) { printf(P3 ": volley ran %d s - the break happens now\n", FACEND_P3_FIRE_TIMEOUT / TPS); forceBreak(4, "volley timeout"); }
        break;
    case P3S_BROKEN:
        if (a) alecAimOpening(a, dt);
        if (!Q.line) { Q.line = 1; facend_bomb_glass_down(); }   /* GM-19: the film lines + the green marker on the rear-right tank */
        pickJumpers();
        if (!Q.nJ) { stage(P3S_HANDOFF, "nobody left to jump"); break; }
        stage(P3S_JUMP, "through the openings");
        break;
    case P3S_JUMP:
        tickJumpers(dt);
        if (a) alecFight(a, dt);
        if (jumpersResolved()) stage(P3S_FIGHT, "all jumpers down or landed");
        else if (Q.stT > FACEND_P3_FIGHT_TIMEOUT) stage(P3S_HANDOFF, "jump timeout");
        break;
    case P3S_FIGHT:
        tickJumpers(dt);
        if (a) alecFight(a, dt);
        if (Q.kills >= FACEND_P3_ALEC_KILLS || Q.fightIdx < 0 || Q.stT > FACEND_P3_FIGHT_TIMEOUT)
            stage(P3S_HANDOFF, Q.kills >= FACEND_P3_ALEC_KILLS ? "Alec's kills done" : Q.fightIdx < 0 ? "no target left" : "fight timeout");
        break;
    case P3S_HANDOFF:
        tickJumpers(dt);
        handoff(a);
        if (a && a->actiontype == ACT_ATTACK) standStill(a);
        faceGlass(a);
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------ info / tests */
void facend_p3_info(FacendP3Info *o)
{
    s32 i, k, shots = 0, hits = 0;
    ChrRecord *a = alecC();
    if (!o) return;
    memset(o, 0, sizeof *o);
    o->entered = Q.entered; o->stage = Q.stage; o->stT = Q.stT; o->fireOn = portArkFacendFireOn(); o->broken = portArkFacendGlassBroken(); o->breakWhy = Q.breakWhy;
    o->squadSpawned = portArkFacendGlassSpawned(); o->squadLive = Q.entered ? squadLive() : 0; o->alecGun = a ? facend_gun_held(a) : 0; o->alecBursts = Q.bursts; o->alecRounds = Q.alecRounds;
    portArkFacendAlecVolley(&shots, &hits); o->alecShots = shots; o->alecHits = hits;
    for (k = 0; k < 3; k++) { ObjectRecord *p = portArkFacendPaneObj(k); o->holes[k] = p ? facend_decals_count(p->prop) : 0; }
    o->holesCaptured = facend_decals_captured(); o->holesCapped = facend_decals_capped(); o->holesCleared = facend_decals_cleared(); o->holeAge = facend_decals_oldest_age();
    o->jumpers = Q.nJ0;
    o->nJ0 = Q.nJ0; o->respawns = Q.respawns; o->respawnJumped = Q.respawnJumped; o->respawnLanded = Q.respawnLanded; o->jumperDeaths = Q.jumperDeaths;
    o->deathsAlec = Q.deathsAlec; o->deathsBond = Q.deathsBond; o->respawnByBond = Q.respawnByBond; o->respawnOwed = Q.owedTotal; o->respawnDropped = Q.owedDropped; o->respawnPending = Q.nOwed; o->glassT = facend_p3_glass_t();
    for (i = 0; i < Q.nJ0; i++) {
        P3Jumper *j = &Q.j[i];
        if (j->st >= JS_AIR) o->jumpStarted++;
        if (j->landed) o->jumpLanded++;
        if (j->st == JS_DONE) o->jumpDone++;
        o->jumpStuck += j->stuck; o->jumpAssist += j->assist;
        o->landX[i] = j->lx; o->landY[i] = j->ly; o->landZ[i] = j->lz;
        o->landRoom[i] = (j->c && j->c->chrnum == j->num && j->c->prop && j->c->prop->stan) ? (s32)j->c->prop->stan->room : -1;
    }
    o->alecKills = Q.kills; o->killedByBond = Q.killedByBond; o->handoff = Q.handoff; o->handoffRefused = Q.handoffRefused; o->line = Q.line;
    for (i = 0; i < Q.nJ0; i++) o->alecHitN += Q.j[i].hits;
    o->whatIfGlass = Q.whatIfGlass; o->whatIfSquad = Q.whatIfSquad;
    o->lined = Q.lined; o->lineFired = Q.lineFired;
    o->crossed = Q.crossed; o->crossJumper = Q.crossed ? Q.crossJumper : -1; o->crossT = Q.crossT;
    o->alecRoundsPreCross = Q.crossed ? Q.alecRoundsPreCross : Q.alecRounds;
    o->alecRoundsPostCross = Q.crossed ? Q.alecRounds - Q.alecRoundsPreCross : 0;
    o->alecAimTicks = Q.alecAimTicks; o->clipJumps = Q.clipJumps; o->clipEnded = Q.clipEnded;
}
s32 facend_p3_test_bond_breaks(s32 k)
{
    ObjectRecord *o = portArkFacendPaneObj(k);
    if (!o || !o->prop || (o->state & PROPSTATE_DESTROYED)) return 0;
    printf(P3 ": TEST: Bond's round breaks pane %d\n", k == 1 ? 311 : k == 2 ? 312 : 293);
    o->flags &= ~PROPFLAG_INVINCIBLE;
    sub_GAME_7F04DCB4(o);
    return 1;
}
/* GM-28 (t1017u) test: Bond kills one landed jumper (a real player kill through the stock hit path) - 1 = done */
s32 facend_p3_test_bond_kill_jumper(void)
{
    s32 i;
    for (i = Q.nJ - 1; i >= 0; i--) {
        P3Jumper *j = &Q.j[i];
        ChrRecord *c = j->c;
        coord3d dir;
        if (j->st != JS_DONE || !liveChr(c) || i == Q.fightIdx) continue;
        c->chrflags &= ~CHRFLAG_INVINCIBLE;
        if (j->boosted) { c->maxdamage = j->realMax; j->boosted = 0; }
        c->damage = c->maxdamage > 0.5f ? c->maxdamage : 4.0f;
        dir.x = 0.0f; dir.y = 0.0f; dir.z = 1.0f;
        if (g_CurrentPlayer && g_CurrentPlayer->prop) { dir.x = c->prop->pos.x - g_CurrentPlayer->prop->pos.x; dir.z = c->prop->pos.z - g_CurrentPlayer->prop->pos.z; }
        handles_shot_actors(c, HIT_CHEST, &dir, ITEM_WPPK, 1);
        printf(P3 ": TEST: Bond kills landed jumper %d (chr 0x%x)\n", i, (u32)(u16)j->num);
        return 1;
    }
    return 0;
}
s32 facend_p3_test_bond_kills_squad(void)
{
    s32 i, n = 0;
    for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) {
        ChrRecord *c = portArkFacendGlassChr(i);
        coord3d dir;
        if (!liveChr(c)) continue;
        c->chrflags &= ~CHRFLAG_INVINCIBLE;
        c->damage = c->maxdamage > 0.5f ? c->maxdamage : 4.0f;
        dir.x = 0.0f; dir.y = 0.0f; dir.z = 1.0f;
        if (g_CurrentPlayer && g_CurrentPlayer->prop) { dir.x = c->prop->pos.x - g_CurrentPlayer->prop->pos.x; dir.z = c->prop->pos.z - g_CurrentPlayer->prop->pos.z; }
        handles_shot_actors(c, HIT_CHEST, &dir, ITEM_WPPK, 1);
        n++;
    }
    printf(P3 ": TEST: Bond kills %d squad soldier(s)\n", n);
    return n;
}

/* ------------------------------------------------------------------ package 4 */
/* after the handoff package 3's tick stops; package 4 calls this every tick: a jumper still in the air lands, the
 * landed ones keep fighting (package 4 changes their list) */
void facend_p3_tail(s32 dt)
{
    if (!Q.entered) return;
    Q.stT += dt;
    tickJumpers(dt);
}
/* jumper i if he is landed and alive, else NULL */
ChrRecord *facend_p3_jumper(s32 i)
{
    P3Jumper *j;
    if (!Q.entered || i < 0 || i >= Q.nJ) return NULL;
    j = &Q.j[i];
    if (j->st != JS_DONE || !j->c || j->c->chrnum != j->num || !liveChr(j->c)) return NULL;
    return j->c;
}
s32 facend_p3_is_jumper(ChrRecord *c)
{
    s32 i;
    if (!c) return 0;
    for (i = 0; i < Q.nJ; i++) if (Q.j[i].c == c && Q.j[i].num == c->chrnum) return 1;
    return 0;
}
/* GM-26: the bottling-room formation (port_ark_fin_squad.c) - lane k's window spot (upper = room 62 behind the glass)
 * or its landing (lower = the line below the glass). The jumpers' lanes when they were picked, else the same rule
 * from the panes (upper) / the line centre (lower). 1 = set */
s32 facend_p3_post(s32 k, s32 upper, f32 *x, f32 *z)
{
    static const f32 kOff[FACEND_P3_JUMPERS] = FACEND_P3_LANE_OFFS;
    f32 ix = 0.0f, iz = 1.0f, px, py, pz;
    s32 pane;
    if (k < 0 || k >= FACEND_P3_JUMPERS) return 0;
    if (k < Q.nJ0) { *x = upper ? Q.j[k].wx : Q.j[k].lx; *z = upper ? Q.j[k].wz : Q.j[k].lz; return 1; }
    if (!insideNormal(&ix, &iz)) { ix = 0.0f; iz = 1.0f; }
    pane = k < 4 ? FACEND_P3_LANE_PANE : 3 - FACEND_P3_LANE_PANE;
    if (!portArkFacendPaneObj(pane)) pane = 3 - pane;
    if (!paneAuth(pane, &px, &py, &pz)) return 0;
    if (upper) { *x = px - iz * kOff[k] + ix * FACEND_P3_LANE_IN; *z = pz + ix * kOff[k] + iz * FACEND_P3_LANE_IN; return 1; }
    {   /* below the glass: as far out as the jumpers landed (their mean), else 60 */
        f32 dsum = 0.0f; s32 i, n = 0;
        for (i = 0; i < Q.nJ0; i++) { dsum += -(Q.j[i].lx - Q.j[i].wx) * ix - (Q.j[i].lz - Q.j[i].wz) * iz - FACEND_P3_LANE_IN; n++; }
        dsum = n ? dsum / (f32)n : 60.0f;
        if (dsum < 30.0f || dsum > 200.0f) dsum = 60.0f;
        *x = px - iz * kOff[k] - ix * dsum; *z = pz + ix * kOff[k] - iz * dsum;
    }
    return 1;
}
s32 facend_p3_lanes(void) { return Q.nJ0; }
s32 facend_p3_num_jumper(s32 num) { s32 i; for (i = 0; i < Q.nJ; i++) if ((s32)(u16)Q.j[i].num == (s32)(u16)num) return 1; return 0; }
