/*
 * SurBunk native v4 (Rudi 14:59): guards rappel down on a rope in the Bunker part (007 only).
 *
 * The rope landing anim exists: ROPE_LAND 56 (Animation Bot, Bunker 3 intro; universal humanoid skeleton,
 * 100 frames, frame 0 hangs on the rope with the root raised 2299 raw, the last 80 cm, drop, thud f42,
 * land, turn 180 deg in four steps, ends in stock idle_unarmed f0 with the root at 1110 raw). Missing for a
 * long rappel is only the slide itself: frame 0 (the hanging pose) is held while the chr's ground height is
 * lowered along the rope (chr.c ground hook), then 56 plays from frame 0. The rope is drawn here (world quads
 * after the room pass, as the Bunker 3 world fx): a 4-sided twisted line from the ceiling anchor to the floor.
 * The guard is spawned unarmed with a sleeping AI list (no fire on the rope), facing away from Bond; the
 * 180 deg turn of 56 brings him round to face Bond; at the end of 56 he gets his gun and the stock standard
 * guard AI (GAILIST_STANDARD_GUARD) and fights as any other guard. Shot on the rope: the override stops,
 * the stock fall takes him down (manground falls to the ground).
 */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/chrai.h"
#include "game/chr.h"
#include "game/model.h"
#include "game/player.h"
#include "game/dyn.h"
#include "game/bgroomtrans.h"
#include "game/matrixmath.h"
#include "game/initanitable.h"
#include "port_animext.h"
#include "port_animloop.h"

/* explicit: math.h here declares none of them, and an implicit (int) float function leaks an x87 register per
 * call (i386 ABI: f32 comes back in st0) -> after 8 the x87 stack overflows and later matrices go NaN: props and
 * chrs vanished from the frame (box views 16:20-16:55) */
extern float fabsf(float);
extern float atan2f(float, float);
extern float sinf(float);
extern float cosf(float);
extern s32 lvlGetCurrentStageToLoad(void);
extern DIFFICULTY lvlGetSelectedDifficulty(void);
extern f32 get_room_data_float2(void);
extern s32 getPlayerCount(void);
extern s32 g_ClockTimer;
extern ChrRecord *g_ChrSlots;
extern s32 g_NumChrSlots;
extern s32 portSurbunkNativeLive(void);
extern s32 portSurbunkPart(s32 room);
extern PropRecord *chrSpawnAtCoord(s32 bodynum, s32 headnum, coord3d *pos, StandTile *stan, f32 angle, AIListRecord *ailist, s32 spawnflags);
extern PropRecord *chrGiveWeapon(ChrRecord *self, s32 PropID, ITEM_IDS ItemID, s32 flags);
extern void chrlvMergeKneelToStand(ChrRecord *self, f32 mergetime);
extern void chrStopFiring(ChrRecord *self);
extern s32 chrGetNumFree(void);
extern s32 dynGetFreeGfx2(Gfx *gdl);

#define SB "surbunk"
#define RP_N 3
#define RP_ANIM 56
#define RP_ROOT0 2299.0f      /* raw root height of 56 f0 (hanging) */
#define RP_ROOT1 1110.0f      /* raw root height of 56's last frame (stock idle) */
#define RP_TOP 3500.0f        /* raw: the hands on the rope over the floor at f0 (head ~3000) */
#define RP_SPEED 190.0f       /* world units per second down the rope */
#define RP_HALF 1.3f          /* rope half width (authored) */

/* authored Surface coordinates: rope x z, anchor y (just under the ceiling / the shaft ledge), floor y hint,
 * trigger rooms (Bond), what */
static const struct { f32 x, z, top, floor; u8 rooms[3]; const char *name; } kSpot[RP_N] = {
    { 3330.0f, -2410.0f, -652.0f, -870.0f, { 62, 0xff, 0xff }, "room 62 (shaft north hall)" },
    { 3100.0f, -2445.0f, -458.0f, -870.0f, { 61, 64, 0xff }, "the shaft (G1 ledge to the catwalk)" },
    { 2300.0f, -1560.0f, -700.0f, -948.0f, { 41, 0xff, 0xff }, "room 41 (the hall at the tunnel door)" },
};
enum { RS_OFF, RS_SLIDE, RS_LAND, RS_FIGHT, RS_DEAD, RS_FAIL };
typedef struct {
    s32 state, chrnum, wprop, witem, t, tries, retryT;
    f32 rx, rz, top, floor, h, h0, yaw;   /* world */
    ChrRecord *c;
} RpGuard;
static RpGuard R[RP_N];
static s32 s_rpInit, s_rpLanded, s_rpBondT;
s32 g_PortSbRappel[RP_N];   /* state per spot (box test) */
s32 g_PortSbRopeQuads;      /* rope quads drawn in the last frame (box test) */

/* v4.1 (Rudi 18:41): on by default on 007, GE_SBRAPPEL=0 turns it off */
s32 portSurbunkRappelEnabled(void)
{
    static s32 en = -1;
    if (en < 0) { const char *e = getenv("GE_SBRAPPEL"); en = !(e && e[0] == '0'); }
    return en;
}
static s32 rpOn(void)
{
    return portSurbunkRappelEnabled() && portSurbunkNativeLive() && lvlGetCurrentStageToLoad() == LEVELID_SURFACE && getPlayerCount() == 1 && lvlGetSelectedDifficulty() == DIFFICULTY_007
        && RP_ANIM < PORT_ANIMEXT_ANIM_COUNT && portAnimExtAnim(RP_ANIM) != NULL;
}
static s32 alive(ChrRecord *c) { return c && c->prop && c->model && c->actiontype != ACT_DIE && c->actiontype != ACT_DEAD; }
static f32 mscale(ChrRecord *c) { return c->model && c->model->scale > 0.0f ? c->model->scale : 0.1f; }

void portSurbunkRappelReset(void)
{
    { u8 *p = (u8 *)R; for (u32 i = 0; i < sizeof R; i++) p[i] = 0; }
    for (u32 i = 0; i < sizeof g_PortSbRappel / sizeof g_PortSbRappel[0]; i++) g_PortSbRappel[i] = 0;
    s_rpInit = 0; s_rpLanded = 0; s_rpBondT = 0;
}

static u8 kRpIdleAi[] = { label(0x00) ai_sleep goto_first(0x00) ai_list_end };

/* a Bunker guard as the template: body, head, gun */
static s32 rpTemplate(s32 *body, s32 *head, s32 *wprop, s32 *witem)
{
    ChrRecord *best = NULL;
    for (s32 i = 0; g_ChrSlots && i < g_NumChrSlots; i++)
    {
        ChrRecord *c = &g_ChrSlots[i];
        if (!alive(c) || !c->prop->stan || c->prop == g_CurrentPlayer->prop) continue;
        if (portSurbunkPart(c->prop->stan->room) != 1 || !c->weapons_held[0] || !c->weapons_held[0]->weapon) continue;
        best = c; break;
    }
    if (!best) return 0;
    *body = best->bodynum; *head = best->headnum;
    *wprop = best->weapons_held[0]->weapon->obj; *witem = best->weapons_held[0]->weapon->weaponnum;
    return 1;
}

static void rpStart(s32 k)
{
    RpGuard *g = &R[k];
    f32 sc = get_room_data_float2(), fy = 0.0f, s, d, yaw;
    coord3d q, pos;
    StandTile *t;
    PropRecord *np, *bp = g_CurrentPlayer->prop;
    ModelAnimation *a = portAnimExtAnim(RP_ANIM);
    s32 body, head;
    ChrRecord *c;
    g->state = RS_FAIL; g_PortSbRappel[k] = RS_FAIL;
    if (chrGetNumFree() <= 0) { printf(SB ": rappel %d (%s): no free chr slot\n", k + 1, kSpot[k].name); return; }
    if (!rpTemplate(&body, &head, &g->wprop, &g->witem)) { printf(SB ": rappel %d: no Bunker guard as template\n", k + 1); return; }
    g->rx = kSpot[k].x * sc; g->rz = kSpot[k].z * sc;
    /* facing away from Bond: 56 turns him round onto Bond */
    yaw = atan2f(g->rx - bp->pos.x, g->rz - bp->pos.z);
    g->yaw = yaw;
    /* 14 BG of 129 BG root height between the root and the rope line (Animation Bot) */
    s = 0.1f;
    { const char *e = getenv("GE_SBROPEOFF"); d = e ? (f32)atof(e) : 14.0f / 129.0f * RP_ROOT0 * s; }
    pos.x = g->rx - sinf(yaw) * d; pos.z = g->rz - cosf(yaw) * d;   /* the rope runs in front of his chest, through his hands */
    q.x = pos.x; q.y = (kSpot[k].floor + 40.0f) * sc; q.z = pos.z;
    t = stanFindTileBelowPos(&q, NULL, &fy);
    if (!t || fabsf(fy / sc - kSpot[k].floor) > 30.0f) { printf(SB ": rappel %d (%s): no floor under the rope (%p %.1f)\n", k + 1, kSpot[k].name, (void *)t, t ? fy / sc : 0.0f); return; }
    pos.y = fy;
    np = chrSpawnAtCoord(body, head, &pos, t, yaw, (AIListRecord *)kRpIdleAi, 0);
    if (!np || !np->chr || !np->chr->model)
    {   /* the spot taken (a chr / Bond in the way): tried again every second, 20 times */
        if (++g->tries < 20) { g->state = RS_OFF; g_PortSbRappel[k] = RS_OFF; g->retryT = 60; }
        printf(SB ": rappel %d (%s): spawn failed (try %d)\n", k + 1, kSpot[k].name, g->tries);
        return;
    }
    c = np->chr; g->c = c; g->chrnum = c->chrnum;
    c->padpreset1 = -1; c->chrpreset1 = -1;
    s = mscale(c);
    g->floor = fy; g->top = kSpot[k].top * sc;
    g->h0 = g->top - g->floor - RP_TOP * s;   /* the hands just under the anchor */
    if (g->h0 < 0.0f) g->h0 = 0.0f;
    g->h = g->h0;
    chrStopFiring(c);
    /* f0 held (speed 0; StartLoop / the end frame come with the landing below) */
    modelSetAnimation(c->model, a, 0, 0.0f, 0.0f, 0.0f);
    setsubroty(c->model, yaw);
    c->chrflags &= ~CHRFLAG_02000000;
    c->actiontype = ACT_ANIM;
    c->act_anim.unk02c = 0; c->act_anim.holdLastFrame = 1; c->act_anim.playSfx = 0; c->act_anim.idleOnEnd = 0; c->act_anim.noTranslate = 0;
    c->sleep = 0;
    c->chrflags |= CHRFLAG_INIT;   /* the first ground pass takes the rope height at once (no fall) */
    g->state = RS_SLIDE; g->t = 0; g_PortSbRappel[k] = RS_SLIDE;
    printf(SB ": rappel %d (%s): guard chr %d (body %d head %d, gun %d/%d, model scale %.4f) on the rope at %.1f %.1f, anchor %.1f, floor %.1f, slide %.1f, root %.1f in front of the rope\n",
           k + 1, kSpot[k].name, c->chrnum, body, head, g->wprop, g->witem, s, g->rx / sc, g->rz / sc, g->top / sc, g->floor / sc, g->h0 / sc, d / sc);
}

/* chr.c ground hook: the guard's ground on the rope */
f32 portSurbunkChrGround(ChrRecord *chr, f32 ground)
{
    for (s32 k = 0; k < RP_N; k++)
        if (R[k].state == RS_SLIDE && R[k].c == chr && alive(chr)) return R[k].floor + R[k].h;
    { extern f32 portSurbunkIntroChrGround(ChrRecord *chr, f32 ground); ground = portSurbunkIntroChrGround(chr, ground); }   /* v4.2: Bond on the heli deck */
    return ground;
}
s32 portSurbunkRappelChr(ChrRecord *chr)
{
    for (s32 k = 0; k < RP_N; k++) if (R[k].c == chr && (R[k].state == RS_SLIDE || R[k].state == RS_LAND)) return k + 1;
    return 0;
}
/* box test: spot k -> chr, its height over the floor (world), state */
ChrRecord *portSurbunkRappelInfo(s32 k, f32 *h, s32 *state, f32 *frame)
{
    if (k < 0 || k >= RP_N) return NULL;
    if (h) *h = R[k].h; if (state) *state = R[k].state;
    if (frame) *frame = R[k].c && R[k].c->chrnum == R[k].chrnum && R[k].c->model ? modelGetAnimFrame(R[k].c->model) : 0.0f;
    return R[k].c && R[k].c->chrnum == R[k].chrnum ? R[k].c : NULL;
}
s32 portSurbunkRappelSpots(void) { return RP_N; }
/* box test: the rope of spot k (authored x z, floor, anchor) */
void portSurbunkRappelRope(s32 k, f32 *o)
{
    f32 sc = get_room_data_float2();
    if (k < 0 || k >= RP_N) return;
    o[0] = kSpot[k].x; o[1] = kSpot[k].z; o[2] = R[k].floor != 0.0f ? R[k].floor / sc : kSpot[k].floor; o[3] = kSpot[k].top;
}

void portSurbunkRappelTick(void)
{
    PropRecord *bp;
    s32 dt = g_ClockTimer > 0 ? g_ClockTimer : 0, room;
    f32 sc;
    if (!rpOn() || !g_CurrentPlayer || !(bp = g_CurrentPlayer->prop) || !bp->stan) return;
    sc = get_room_data_float2();
    room = bp->stan->room;
    if (!s_rpLanded) { if (portSurbunkPart(room) == 1 && g_CurrentPlayer->field_70 / sc < -800.0f) s_rpLanded = 1; else return; }
    s_rpBondT += dt;
    for (s32 k = 0; k < RP_N; k++)
    {
        RpGuard *g = &R[k];
        ChrRecord *c = g->c;
        if (c && (c->chrnum != g->chrnum || !c->prop)) { g->c = c = NULL; }   /* his slot freed / reused by another chr: not ours any more */
        if (g->state == RS_OFF)
        {
            s32 in = 0;
            for (s32 r = 0; r < 3 && kSpot[k].rooms[r] != 0xff; r++) if (kSpot[k].rooms[r] == room) in = 1;
            if (g->retryT > 0) { g->retryT -= dt; continue; }
            if (in && s_rpBondT > 3 * 60 && (k == 0 || R[k - 1].state != RS_SLIDE)) rpStart(k);
            continue;
        }
        if (g->state == RS_SLIDE || g->state == RS_LAND)
        {
            if (!c || !alive(c) || c->chrnum != g->chrnum)
            {
                printf(SB ": rappel %d: guard chr %d down %s (%.1f over the floor)\n", k + 1, g->chrnum, g->state == RS_SLIDE ? "on the rope" : "landing", g->h / sc);
                g->state = RS_DEAD; g_PortSbRappel[k] = RS_DEAD; continue;
            }
        }
        {   /* trace (GE_SBRPDBG) */
            static s32 dbg = -1;
            if (dbg < 0) dbg = getenv("GE_SBRPDBG") != NULL;
            if (dbg && c && c->prop && c->model && (g->t % 20) < dt)
            {
                coord3d o; getsuboffset(c->model, &o);
                printf(SB ": rappel %d trace t %d: state %d act %d pos %.1f %.1f %.1f ground %.1f man %.1f model %.1f %.1f %.1f frame %.1f onscreen %d rooms %d %d hidden %x flags %x\n", k + 1, g->t, g->state, c->actiontype,
                       c->prop->pos.x / sc, c->prop->pos.y / sc, c->prop->pos.z / sc, c->ground / sc, c->manground / sc, o.x / sc, o.y / sc, o.z / sc, modelGetAnimFrame(c->model),
                       (c->prop->flags & PROPFLAG_ONSCREEN) ? 1 : 0, c->prop->rooms[0], c->prop->rooms[1], (u32)c->hidden, (u32)c->chrflags);
            }
        }
        if (g->state == RS_SLIDE)
        {
            f32 v = RP_SPEED * dt / 60.0f, e = 60.0f * sc;   /* brakes over the last 60 authored */
            if (g->h < e) v *= 0.35f + 0.65f * g->h / e;
            g->h -= v; g->t += dt;
            if (c->actiontype != ACT_ANIM) { c->actiontype = ACT_ANIM; c->act_anim.holdLastFrame = 1; }
            if (g->h <= 0.0f)
            {
                g->h = 0.0f;
                {   /* the landing: 56 from f0 as a one-shot that ends on its last frame */
                    ModelAnimation *la = portAnimExtAnim(RP_ANIM);
                    modelSetAnimation(c->model, la, 0, 0.0f, 0.5f, 0.0f);
                    portAnimExtStartLoop(c->model, la);
                    modelSetAnimEndFrame(c->model, (f32)la->unk04);
                }
                g->state = RS_LAND; g_PortSbRappel[k] = RS_LAND;
                printf(SB ": rappel %d: guard chr %d off the rope after %d ticks: lands (anim 56)\n", k + 1, c->chrnum, g->t);
            }
        }
        else if (g->state == RS_LAND)
        {
            ModelAnimation *a = portAnimExtAnim(RP_ANIM);
            g->t += dt;
            if (objecthandlerGetModelAnim(c->model) != a || modelGetAnimFrame(c->model) >= (f32)a->unk04 - 1.5f || g->t > 30 * 60)
            {
                f32 gy = c->ground / sc;
                if (g->wprop > 0) chrGiveWeapon(c, g->wprop, (ITEM_IDS)g->witem, 0);
                chrlvMergeKneelToStand(c, 16.0f);   /* ACT_STAND + the idle anim for his gun */
                c->aireturnlist = GAILIST_STANDARD_GUARD; c->ailist = ailistFindById(GAILIST_RUN_TO_BOND); c->aioffset = 0; c->sleep = 0;   /* he came down for Bond: runs at him, then the standard guard AI */
                g->state = RS_FIGHT; g_PortSbRappel[k] = RS_FIGHT;
                printf(SB ": rappel %d: guard chr %d landed at %.1f %.1f %.1f (room %d), armed, standard guard AI\n", k + 1, c->chrnum, c->prop->pos.x / sc, gy, c->prop->pos.z / sc, c->prop->stan ? (s32)c->prop->stan->room : -1);
            }
        }
    }
}

/* ------------------------------------------------------------------ the rope */
#define FXS 4.0f
#define RP_SEG 6.0f
#define RP_MAXQ 1200
static Vtx s_rv[2][RP_MAXQ * 4];
static s32 s_rvBuf;
/* sin / cos by a Taylor series (cheap, no libm) */
static f32 rpSin(f32 a)
{
    f32 x2, r;
    while (a > 3.14159265f) a -= 6.28318531f;
    while (a < -3.14159265f) a += 6.28318531f;
    if (a > 1.57079633f) a = 3.14159265f - a; else if (a < -1.57079633f) a = -3.14159265f - a;
    x2 = a * a; r = a * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f * (1.0f - x2 / 42.0f * (1.0f - x2 / 72.0f))));
    return r;
}
static f32 rpCos(f32 a) { return rpSin(a + 1.57079633f); }
Gfx *portSurbunkRopeDraw(Gfx *gdl)
{
    PropRecord *bp;
    s32 room, nq = 0;
    f32 o[3], sc;
    Vtx *v;
    Mtx *m; f32 mf[4][4];
    { static s32 lg0; if (getenv("GE_SBRPDBG") && lg0++ % 120 == 0) printf(SB ": rope draw entry: on %d states %d %d %d\n", rpOn(), R[0].state, R[1].state, R[2].state); }
    if (!rpOn() || !g_CurrentPlayer || !(bp = g_CurrentPlayer->prop) || !bp->stan) return gdl;
    for (s32 k = 0; k < RP_N; k++) if (R[k].state != RS_OFF && R[k].state != RS_FAIL) nq = 1;
    if (!nq) { g_PortSbRopeQuads = 0; return gdl; }
    nq = 0;
    sc = get_room_data_float2();
    room = bp->stan->room;
    { coord3d *rp = getRoomPositionByIndex(room); if (!rp) return gdl; o[0] = rp->x; o[1] = rp->y; o[2] = rp->z; }
    v = s_rv[s_rvBuf]; s_rvBuf ^= 1;
    for (s32 k = 0; k < RP_N; k++)
    {
        RpGuard *g = &R[k];
        f32 x = g->rx / sc - o[0], z = g->rz / sc - o[2], y0 = g->floor / sc, y1 = g->top / sc, len = y1 - y0;
        s32 ns; f32 gap0, gap1;
        if (g->state == RS_OFF || g->state == RS_FAIL || len <= 1.0f) continue;
        if (fabsf(x) > 7000.0f || fabsf(z) > 7000.0f || fabsf(y1 - o[1]) > 7000.0f || fabsf(y0 - o[1]) > 7000.0f) continue;
        ns = (s32)(len / RP_SEG) + 1;
        gap0 = gap1 = 0.0f;
        if (g->c && g->c->chrnum == g->chrnum && g->c->prop && g->c->model && (g->state == RS_SLIDE || (g->state == RS_LAND && modelGetAnimFrame(g->c->model) < 46.0f)))
        {
            /* around the drawn body: the root (prop y, as the chr was last processed) from the feet to the hands */
            f32 ry = g->c->prop->pos.y / sc, ms = mscale(g->c) / sc;
            gap0 = (g->state == RS_LAND) ? y0 - 1.0f : ry - (RP_ROOT0 + 60.0f) * ms;   /* root is RP_ROOT0 above the feet at f0 */ gap1 = ry + (RP_TOP - RP_ROOT0 - 150.0f) * ms;
            if (g->state == RS_LAND) gap1 -= 300.0f * ms;
            { static s32 lgg; if (getenv("GE_SBRPDBG") && lgg++ % 30 == 0) printf(SB ": rope gap k%d st %d ry %.1f ms %.4f gap %.1f..%.1f rope %.1f..%.1f ground %.1f\n", k, g->state, ry, ms, gap0, gap1, y0, y1, g->c->ground / sc); }
        }
        if (gap1 <= gap0 && g->c && g->c->chrnum == g->chrnum && alive(g->c) && g->c->prop && g->c->model)
        {   /* armed and standing at the rope after the landing: the stretch along his body is left out too */
            f32 ex = g->c->prop->pos.x / sc - g->rx / sc, ez = g->c->prop->pos.z / sc - g->rz / sc, ms = mscale(g->c) / sc;
            if (ex * ex + ez * ez < 30.0f * 30.0f) { gap0 = g->c->ground / sc - 1.0f; gap1 = g->c->ground / sc + 2250.0f * ms; }
        }
        for (s32 s = 0; s < ns && nq + 4 <= RP_MAXQ; s++)
        {
            f32 ya = y0 + len * s / ns - o[1], yb = y0 + len * (s + 1) / ns - o[1];
            /* the stretch along his body is left out (the BG pass's depth does not sort against the chr pass: the
             * rope would show through him); it runs through his hands at the top of the gap */
            if (gap1 > gap0 && yb + o[1] > gap0 && ya + o[1] < gap1) continue;
            for (s32 side = 0; side < 4; side++, nq++)
            {
                /* square cross-section turned 45 deg per 4 segments (a slow twist), light from above-left */
                static const f32 shade[4] = { 1.0f, 0.78f, 0.55f, 0.72f };
                f32 a0 = (side + 0.5f) * 1.5707963f + s * 0.39f, a1 = a0 + 1.5707963f, a0b = a0 + 0.39f, a1b = a1 + 0.39f;
                f32 c0, s0, c1, s1, c0b, s0b, c1b, s1b;
                { c0 = rpCos(a0); s0 = rpSin(a0); c1 = rpCos(a1); s1 = rpSin(a1); c0b = rpCos(a0b); s0b = rpSin(a0b); c1b = rpCos(a1b); s1b = rpSin(a1b); }
                f32 P[4][3] = {
                    { x + c0 * RP_HALF, ya, z + s0 * RP_HALF }, { x + c1 * RP_HALF, ya, z + s1 * RP_HALF },
                    { x + c1b * RP_HALF, yb, z + s1b * RP_HALF }, { x + c0b * RP_HALF, yb, z + s0b * RP_HALF } };
                f32 band = ((s + side) & 1) ? 0.86f : 1.0f;
                for (s32 q = 0; q < 4; q++)
                {
                    Vtx *w = &v[nq * 4 + q];
                    for (s32 i = 0; i < 3; i++) w->v.ob[i] = (s16)(P[q][i] * FXS);
                    w->v.flag = 0; w->v.tc[0] = w->v.tc[1] = 0;
                    w->v.cn[0] = (u8)(118 * shade[side] * band); w->v.cn[1] = (u8)(100 * shade[side] * band); w->v.cn[2] = (u8)(70 * shade[side] * band); w->v.cn[3] = 255;
                }
            }
        }
    }
    { static s32 lg; if (getenv("GE_SBRPDBG") && lg++ % 60 == 0) printf(SB ": rope draw: %d quads, room %d org %.1f %.1f %.1f, free gfx %d\n", nq, room, o[0], o[1], o[2], dynGetFreeGfx2(gdl)); }
    g_PortSbRopeQuads = nq;
    if (!nq) return gdl;
    m = dynAllocateMatrix();
    if (!m) return gdl;
    for (s32 i = 0; i < 4; i++) for (s32 j = 0; j < 4; j++) mf[i][j] = 0.0f;
    mf[0][0] = mf[1][1] = mf[2][2] = 1.0f / FXS; mf[3][3] = 1.0f;
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4])m);
    {   /* keep the modelview as the passes after this hook left it: push it (identity MUL), load the room on top */
        Mtx *id = dynAllocateMatrix(); f32 fi[4][4];
        if (!id) return gdl;
        for (s32 i = 0; i < 4; i++) for (s32 j = 0; j < 4; j++) fi[i][j] = 0.0f; fi[0][0] = fi[1][1] = fi[2][2] = fi[3][3] = 1.0f;
        matrix_4x4_f32_to_s32(fi, (s32 (*)[4])id);
        gSPMatrix(gdl++, osVirtualToPhysical(id), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
    }
    gdl = applyRoomMatrixToDisplayList(gdl, room);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_NOPUSH);
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_TEXTURE_GEN | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    for (s32 q = 0; q < nq; q += 4)
    {
        s32 mm = nq - q < 4 ? nq - q : 4;
        gSPVertex(gdl++, osVirtualToPhysical(&v[q * 4]), mm * 4, 0);
        for (s32 k = 0; k < mm; k++) gSP2Triangles(gdl++, k * 4, k * 4 + 1, k * 4 + 2, 0, k * 4, k * 4 + 2, k * 4 + 3, 0);
    }
    gDPPipeSync(gdl++);
    {   /* the state the passes after this hook expect (texture on: the prop models' cutout combiners read texel alpha) */
        gSPTexture(gdl++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    }
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    gSPPopMatrix(gdl++, G_MTX_MODELVIEW);
    return gdl;
}
