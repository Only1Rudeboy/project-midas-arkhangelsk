/* Timed mine fuse, beep and the two shorten-presses. The explosion is the
 * stock one: on the last frame this leaves weapon->timer at 0 and returns 0
 * so propobj.c's existing propExplode runs. */
#include <math.h>
#include <stdio.h>
#include "ultra64.h"
#include "bondtypes.h"
#include "bondconstants.h"
#include "snd.h"
#include "game/player.h"
#include "game/bondview.h"
#include "game/propobj.h"
#include "game/chrai.h"
#include "port_timedmine.h"

extern ALBank *g_musicSfxBufferPtr;
extern s32 g_ClockTimer;
extern f32 atan2f(f32, f32);
extern f32 powf(f32, f32);

#define MINE_N 16
#define MINE_SEC 60          /* g_ClockTimer units in one second */
#define MINE_USE_XZ2 (200.0f * 200.0f)
#define MINE_USE_Y 200.0f
#define MINE_USE_ANG 0.3926991f /* the stock object use cone */

/* 6:00, then the two presses: 3:00, 0:10. */
static const s32 kFuseTicks[3] = {
    6 * 60 * MINE_SEC,
    3 * 60 * MINE_SEC,
    10 * MINE_SEC
};
static const char *const kFuseName[3] = { "6:00", "3:00", "0:10" };

typedef struct {
    WeaponObjRecord *w;
    PropRecord *prop;
    s32 fuse;
    s32 remain;
    s32 step;
    s32 beepWait;
    s32 beepHold;
    ALSoundState *beep;
    s32 exploded;
} Mine;

static Mine s_mine[MINE_N];

static Mine *findMine(WeaponObjRecord *w, s32 make)
{
    s32 i, free = -1;
    for (i = 0; i < MINE_N; i++) {
        if (s_mine[i].w == w) return &s_mine[i];
        if (!s_mine[i].w && free < 0) free = i;
    }
    if (!make || free < 0) return NULL;
    s_mine[free].w = w;
    s_mine[free].prop = w->prop;
    s_mine[free].fuse = kFuseTicks[0];
    s_mine[free].remain = kFuseTicks[0];
    s_mine[free].step = 0;
    s_mine[free].beepWait = 0;
    s_mine[free].beepHold = 0;
    s_mine[free].beep = NULL;
    s_mine[free].exploded = 0;
    return &s_mine[free];
}

/* Geometric: 2 s at the start of a 6:00 fuse, 0.05 s at the end.
 * Shorter fuses scale the opening gap by fuse/6:00 and keep 0.05 s at the end,
 * so a press re-scales the curve to the new remaining time. */
static f32 beepSeconds(s32 fuse, s32 remain)
{
    f32 start, u;
    if (fuse <= 0) return 0.05f;
    start = 2.0f * ((f32)fuse / (f32)kFuseTicks[0]);
    if (start < 0.05f) start = 0.05f;
    u = 1.0f - (f32)remain / (f32)fuse;
    if (u < 0.0f) u = 0.0f;
    if (u > 1.0f) u = 1.0f;
    return start * powf(0.05f / start, u);
}

static void beepStop(Mine *m)
{
    if (!m->beep) return;
    sndDeactivate(m->beep);
    m->beep = NULL;
}

static void beepTick(Mine *m, s32 dt)
{
    f32 sec;
    s32 ticks;
    if (m->beepHold > 0) {
        m->beepHold -= dt;
        if (m->beepHold <= 0) beepStop(m);
    }
    m->beepWait -= dt;
    if (m->beepWait > 0) return;
    sec = beepSeconds(m->fuse, m->remain);
    ticks = (s32)(sec * (f32)MINE_SEC);
    if (ticks < 1) ticks = 1;
    m->beepWait = ticks;
    /* The beep is cut when the next one is due, so it shortens with the gap. */
    m->beepHold = ticks;
    beepStop(m);
    m->beep = sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, BEEP_SFX, NULL);
    printf("mine: beep interval %.3f s\n", sec);
}

void portTimedMineOnThrown(WeaponObjRecord *w)
{
    Mine *m;
    if (!w) return;
    w->timer = kFuseTicks[0];
    m = findMine(w, 1);
    if (!m) return;
    m->fuse = kFuseTicks[0];
    m->remain = kFuseTicks[0];
    m->step = 0;
    m->exploded = 0;
    m->beepWait = (s32)(beepSeconds(m->fuse, m->remain) * (f32)MINE_SEC);
    printf("mine: fuse start variant %s (%d ticks)\n", kFuseName[0], m->remain);
}

s32 portTimedMineAdvance(PropRecord *prop, WeaponObjRecord *w)
{
    Mine *m;
    s32 dt;
    if (!w || w->weaponnum != ITEM_TIMEDMINE) return 0;
    m = findMine(w, 1);
    if (!m) return 0;
    if (!m->prop) m->prop = prop;
    if (m->exploded) return 1;
    if (m->remain == kFuseTicks[0] && m->step == 0 && m->beepWait == 0 && m->fuse == kFuseTicks[0]) {
        /* Seen first in the smoke tick (a placed mine this module did not throw). */
        printf("mine: fuse start variant %s (%d ticks)\n", kFuseName[0], m->remain);
        m->beepWait = (s32)(beepSeconds(m->fuse, m->remain) * (f32)MINE_SEC);
    }
    dt = g_ClockTimer > 0 ? g_ClockTimer : 0;
    m->remain -= dt;
    if (m->remain < 0) m->remain = 0;
    beepTick(m, dt);
    if (m->remain > 0) {
        w->timer = m->remain;
        return 1;
    }
    beepStop(m);
    m->exploded = 1;
    w->timer = 0;
    printf("mine: explosion variant %s\n", kFuseName[m->step]);
    return 0;
}

static s32 inUseRange(PropRecord *p, s32 checkAim)
{
    PropRecord *player;
    f32 dx, dy, dz, ang, yaw, diff;
    if (!p || !g_CurrentPlayer || !(player = g_CurrentPlayer->prop)) return 0;
    dx = p->pos.x - player->pos.x;
    dy = p->pos.y - player->pos.y;
    dz = p->pos.z - player->pos.z;
    if (dx * dx + dz * dz >= MINE_USE_XZ2) return 0;
    if (dy > MINE_USE_Y || dy < -MINE_USE_Y) return 0;
    if (!checkAim) return 1;
    ang = atan2f(dx, dz);
    yaw = bondviewGetPlayerYawRadians();
    diff = ang - yaw;
    if (ang < yaw) diff += 6.28318530718f;
    if (diff > 3.14159265359f) diff = 6.28318530718f - diff;
    return diff <= MINE_USE_ANG;
}

static Mine *nearestMine(s32 checkAim)
{
    s32 i;
    Mine *best = NULL;
    f32 bestD = 1.0e30f;
    PropRecord *player = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    if (!player) return NULL;
    for (i = 0; i < MINE_N; i++) {
        Mine *m = &s_mine[i];
        PropRecord *p;
        f32 dx, dz, d;
        if (!m->w || m->exploded) continue;
        p = m->prop ? m->prop : m->w->prop;
        if (!p || !inUseRange(p, checkAim)) continue;
        dx = p->pos.x - player->pos.x;
        dz = p->pos.z - player->pos.z;
        d = dx * dx + dz * dz;
        if (d < bestD) { bestD = d; best = m; }
    }
    return best;
}

static void stepMine(Mine *m, const char *how)
{
    if (!m || m->exploded) return;
    if (m->step >= 2) {
        printf("mine: %s ignored, remain %s (%d ticks)\n", how, kFuseName[m->step], m->remain);
        return;
    }
    m->step++;
    m->fuse = kFuseTicks[m->step];
    m->remain = kFuseTicks[m->step];
    if (m->w) m->w->timer = m->remain;
    m->beepWait = (s32)(beepSeconds(m->fuse, m->remain) * (f32)MINE_SEC);
    beepStop(m);
    printf("mine: %s -> %s remain %d ticks\n", how, kFuseName[m->step], m->remain);
}

s32 portTimedMineTryUse(void)
{
    Mine *m = nearestMine(1);
    if (!m) return 0;
    stepMine(m, "press");
    return 1;
}

/* Same arming as gun.c's throw: the prop stays PROP_TYPE_WEAPON (objTick ->
 * chrobjWeaponTick). Type 8 on the object is PROPDEF_COLLECTABLE, which is
 * the branch that mine timer lives in. PROP_TYPE_SMOKE is the same number
 * on the prop, and that routes to the smoke tick instead, so the fuse
 * never runs. */
extern void gunInitProjectileObject(ObjectRecord *obj, coord3d *pos, StandTile *stan,
    Mtxf *matrix, coord3d *velocity, Mtxf *arg5, PropRecord *owner);
extern void matrix_4x4_set_identity(Mtxf *m);
extern s32 get_cur_playernum(void);

void portTimedMineHarnessDrop(void)
{
    WeaponObjRecord *w;
    PropRecord *player;
    Mtxf ident;
    coord3d pos, vel;
    w = (WeaponObjRecord *)create_new_item_instance_of_model(PROP_CHRTIMEDMINE, ITEM_TIMEDMINE);
    if (!w || !w->prop) {
        printf("mine: harness drop failed\n");
        return;
    }
    player = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    pos.x = pos.y = pos.z = 0.0f;
    vel.x = vel.y = vel.z = 0.0f;
    if (player) {
        pos = player->pos;
        w->prop->stan = player->stan;
    }
    w->runtime_bitflags &= ~(RUNTIMEBITFLAG_OWNER);
    w->runtime_bitflags |= (u32)get_cur_playernum() << RUNTIMEBITSHIFT_OWNER;
    matrix_4x4_set_identity(&ident);
    portTimedMineOnThrown(w);
    gunInitProjectileObject((ObjectRecord *)w, &pos, player ? player->stan : w->prop->stan,
        &ident, &vel, &ident, player);
    printf("mine: harness dropped a mine at the player (prop type %d, obj type %d)\n",
           (s32)w->prop->type, (s32)w->type);
}

void portTimedMineHarnessPress(void)
{
    Mine *m = nearestMine(0);
    if (!m) {
        printf("mine: harness press, no mine in range\n");
        return;
    }
    stepMine(m, "harness press");
}

s32 portTimedMineHarnessRemain(void)
{
    Mine *m = nearestMine(0);
    return m ? m->remain : -1;
}

s32 portTimedMineHarnessStep(void)
{
    Mine *m = nearestMine(0);
    return m ? m->step : -1;
}

s32 portTimedMineHarnessExploded(void)
{
    s32 i, n = 0;
    for (i = 0; i < MINE_N; i++) if (s_mine[i].w && s_mine[i].exploded) n++;
    return n;
}
