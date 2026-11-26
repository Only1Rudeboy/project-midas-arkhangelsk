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
#include "game/lv.h"
#include <stdlib.h>
#include "port_timedmine.h"
#include "port_mineprops.h"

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
    s32 ticks;      /* countdown ticks done on the current fuse (0..TIMEDMINE_TICKS) */
} Mine;

static Mine s_mine[MINE_N];
static s32 s_exploded;
static s32 s_beepN;      /* harness: beeps since the last fuse change */
static f32 s_beepFirst, s_beepLast;   /* mines this module brought to the stock explosion since the stage loaded */

/* v0.3.2.1: the timed mine fuse is a 007 single-player feature. Everywhere else
 * (Agent..00 Agent, multiplayer) gun.c keeps the stock few-second timer.
 * GE_TIMEDMINE=0 turns it off, GE_TIMEDMINE=1 forces it on every difficulty (tests). */
static s32 mineModOn(void)
{
    const char *e = getenv("GE_TIMEDMINE");
    if (getPlayerCount() != 1) return 0;
    if (e && e[0] == '0') return 0;
    if (e && e[0] == '1') return 1;
    return lvlGetSelectedDifficulty() == DIFFICULTY_007;
}

/* A slot is live only while its prop still holds this armed mine; a mine shot or
 * blown up early by something else frees the object and the slot goes stale. */
static s32 mineLive(Mine *m)
{
    PropRecord *p;
    if (!m->w || m->exploded) return 0;
    p = m->prop ? m->prop : m->w->prop;
    if (!p || p->type != PROP_TYPE_WEAPON || p->weapon != m->w) return 0;
    return m->w->weaponnum == ITEM_TIMEDMINE && m->w->timer >= 0;
}

/* Stage load (lv.c): every slot's object belongs to the old stage. */
void portTimedMineReset(void)
{
    s32 i;
    for (i = 0; i < MINE_N; i++) {
        if (s_mine[i].beep) sndDeactivate(s_mine[i].beep);
        s_mine[i].w = NULL; s_mine[i].prop = NULL; s_mine[i].beep = NULL;
    }
    s_exploded = 0;
}

static Mine *findMine(WeaponObjRecord *w, s32 make)
{
    s32 i, free = -1;
    for (i = 0; i < MINE_N; i++) {
        if (s_mine[i].w == w) return &s_mine[i];
        if ((!s_mine[i].w || (make && !mineLive(&s_mine[i]))) && free < 0) free = i;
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
    s_mine[free].ticks = 0;
    return &s_mine[free];
}

/* Geometric over whatever fuse is running now: 2 s at the start, 0.05 s at
 * zero. A press sets fuse and remain to the new time, so u goes back to 0
 * and the next beep is slow again. The 0:10 fuse uses the same 2 s start. */
static f32 beepSeconds(s32 fuse, s32 remain)
{
    f32 u;
    if (fuse <= 0) return 0.05f;
    u = 1.0f - (f32)remain / (f32)fuse;
    if (u < 0.0f) u = 0.0f;
    if (u > 1.0f) u = 1.0f;
    return 2.0f * powf(0.05f / 2.0f, u);
}

/* the 30-tick countdown (t175u): elapsed fraction of the fuse at tick k,
 * geometric gaps from TM_GAP_RATIO x the last one down to the last one */
#define TM_GAP_RATIO 16.0f
static f32 s_tickAt[TIMEDMINE_TICKS + 1];

static void tickTable(void)
{
    static s32 done;
    f32 r, rn;
    s32 k;
    if (done) return;
    r = powf(1.0f / TM_GAP_RATIO, 1.0f / (f32)(TIMEDMINE_TICKS - 1));
    rn = powf(r, (f32)TIMEDMINE_TICKS);
    for (k = 0; k <= TIMEDMINE_TICKS; k++)
        s_tickAt[k] = (1.0f - powf(r, (f32)k)) / (1.0f - rn);
    s_tickAt[0] = 0.0f;
    s_tickAt[TIMEDMINE_TICKS] = 1.0f;
    done = 1;
}

s32 portTimedMineTicksDone(s32 fuse, s32 remain)
{
    s32 el, k = 0;
    if (fuse <= 0 || remain <= 0) return TIMEDMINE_TICKS;   /* tick 30: the explosion */
    el = fuse - remain;
    if (el <= 0) return 0;
    tickTable();
    /* ticks 1..29 on the first 60 Hz tick at or past their fraction */
    while (k < TIMEDMINE_TICKS - 1 && el >= (s32)(s_tickAt[k + 1] * (f32)fuse + 0.5f)) k++;
    return k;
}

f32 portTimedMineTickGap(s32 fuse, s32 k)
{
    if (k < 1) k = 1;
    if (k > TIMEDMINE_TICKS) k = TIMEDMINE_TICKS;
    tickTable();
    return (s_tickAt[k] - s_tickAt[k - 1]) * (f32)fuse / (f32)MINE_SEC;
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
    if (portMinePropsTimedOwns(m->w)) {
        /* the new mine OBJ (t175u): one tick per countdown segment, 30 over
         * the fuse; the ring (port_mineprops.c) reads the same count */
        s32 k = portTimedMineTicksDone(m->fuse, m->remain);
        if (k <= m->ticks) return;
        /* never two at once: on a slow frame (several 60 Hz ticks) the late,
         * close ticks follow one per frame, so the ring always steps by one */
        if (k > m->ticks + 1)
            printf("mine: countdown %d ticks behind, catching up one per frame\n", k - m->ticks);
        k = ++m->ticks;
        sec = portTimedMineTickGap(m->fuse, k);
        beepStop(m);
        portMinePropsTimedTick(m->w, m->remain, sec, k);
        printf("mine: tick %d/%d ring %d/%d remain %.2f s gap %.3f s\n", k, TIMEDMINE_TICKS,
               TIMEDMINE_TICKS - k, TIMEDMINE_TICKS, (f32)m->remain / (f32)MINE_SEC, sec);
        if (s_beepN == 0) s_beepFirst = sec;
        s_beepLast = sec; s_beepN++;
        return;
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
    /* stock model / models off: the stock beep on the old curve */
    m->beep = sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, BEEP_SFX, NULL);
    printf("mine: beep interval %.3f s\n", sec);
    if (s_beepN == 0) s_beepFirst = sec;
    s_beepLast = sec; s_beepN++;
}

s32 portTimedMineInfo(const WeaponObjRecord *w, s32 *remain, s32 *fuse, s32 *step)
{
    s32 i;
    if (!w) return 0;
    for (i = 0; i < MINE_N; i++) {
        Mine *m = &s_mine[i];
        if (m->w != w || !mineLive(m)) continue;
        if (remain) *remain = m->remain;
        if (fuse) *fuse = m->fuse;
        if (step) *step = m->step;
        return 1;
    }
    return 0;
}

s32 portTimedMineTicks(const WeaponObjRecord *w)
{
    s32 i;
    if (!w) return -1;
    for (i = 0; i < MINE_N; i++)
        if (s_mine[i].w == w && mineLive(&s_mine[i])) return s_mine[i].ticks;
    return -1;
}

s32 portTimedMineOnThrown(WeaponObjRecord *w)
{
    Mine *m;
    if (!w || !mineModOn()) return 0;
    m = findMine(w, 1);
    if (!m) { printf("mine: no free slot, stock fuse\n"); return 0; }
    w->timer = kFuseTicks[0];
    if (m->beep) beepStop(m);
    m->prop = w->prop;
    m->fuse = kFuseTicks[0];
    m->remain = kFuseTicks[0];
    m->step = 0;
    m->exploded = 0;
    m->ticks = 0;
    m->beepWait = (s32)(beepSeconds(m->fuse, m->remain) * (f32)MINE_SEC);
    printf("mine: fuse start variant %s (%d ticks)\n", kFuseName[0], m->remain);
    s_beepN = 0;
    return 1;
}

s32 portTimedMineAdvance(PropRecord *prop, WeaponObjRecord *w)
{
    Mine *m;
    s32 dt;
    if (!w || w->weaponnum != ITEM_TIMEDMINE) return 0;
    m = findMine(w, 0);
    if (!m || m->exploded) return 0;   /* not thrown under this module: stock fuse */
    if (!m->prop) m->prop = prop;
    /* Rudi (t168u): shot (or caught in a blast). propobj.c objApplyDamage
     * zeroes the weapon timer of a damaged mine; this module rewrites the
     * timer from its own fuse every tick, which used to undo that - so a
     * zeroed timer while the fuse still runs means: go off now. */
    if (w->timer == 0 && m->remain > 0) {
        beepStop(m);
        printf("mine: damaged (shot / blast) with %d ticks left -> explodes\n", m->remain);
        m->remain = 0;
        m->exploded = 1; m->w = NULL; m->prop = NULL;
        s_exploded++;
        return 0;
    }
    dt = g_ClockTimer > 0 ? g_ClockTimer : 0;
    m->remain -= dt;
    if (m->remain < 0) m->remain = 0;
    beepTick(m, dt);
    if (m->remain > 0) {
        w->timer = m->remain;
        return 1;
    }
    if (m->ticks < TIMEDMINE_TICKS && portMinePropsTimedOwns(m->w)) {
        /* t175u: the 30th tick and the explosion share one frame; hold the
         * last frame(s) until the catch-up ticks have all been played */
        w->timer = 1;
        return 1;
    }
    beepStop(m);
    printf("mine: explosion variant %s\n", kFuseName[m->step]);
    m->exploded = 1; m->w = NULL; m->prop = NULL;   /* stock propExplode frees the object */
    s_exploded++;
    w->timer = 0;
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
        if (!mineLive(m)) continue;
        p = m->prop ? m->prop : m->w->prop;
        if (!inUseRange(p, checkAim)) continue;
        dx = p->pos.x - player->pos.x;
        dz = p->pos.z - player->pos.z;
        d = dx * dx + dz * dz;
        if (d < bestD) { bestD = d; best = m; }
    }
    return best;
}

static s32 stepMine(Mine *m, const char *how)
{
    if (!m || m->exploded) return 0;
    if (m->step >= 2) {
        printf("mine: %s ignored, remain %s (%d ticks)\n", how, kFuseName[m->step], m->remain);
        return 0;
    }
    m->step++;
    m->fuse = kFuseTicks[m->step];
    m->remain = kFuseTicks[m->step];
    if (m->w) m->w->timer = m->remain;
    m->ticks = 0;   /* t175u: the ring starts full again, 30 ticks over the new fuse */
    m->beepWait = (s32)(beepSeconds(m->fuse, m->remain) * (f32)MINE_SEC);
    beepStop(m);
    printf("mine: %s -> %s remain %d ticks\n", how, kFuseName[m->step], m->remain);
    s_beepN = 0;
    return 1;
}

s32 portTimedMineTryUse(void)
{
    Mine *m;
    if (!mineModOn()) return 0;
    m = nearestMine(1);
    /* the 3rd and later presses do nothing to the mine, and B still opens doors etc. */
    return m ? stepMine(m, "press") : 0;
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

static WeaponObjRecord *s_harnessW;
static PropRecord *s_harnessP;
s32 portTimedMineHarnessStockLeft(void);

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
    if (!portTimedMineOnThrown(w)) { w->timer = 300; printf("mine: harness drop has the stock fuse (%d ticks)\n", w->timer); }
    gunInitProjectileObject((ObjectRecord *)w, &pos, player ? player->stan : w->prop->stan,
        &ident, &vel, &ident, player);
    s_harnessW = w; s_harnessP = w->prop;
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
    return s_exploded;
}

s32 portTimedMineHarnessSetRemain(const WeaponObjRecord *w, s32 remain)
{
    Mine *m = findMine((WeaponObjRecord *)w, 0);
    if (!m || !mineLive(m) || remain < 1 || remain > m->fuse) return 0;
    m->remain = remain;
    m->w->timer = remain;
    m->ticks = portTimedMineTicksDone(m->fuse, remain);   /* no catch-up ticks */
    printf("mine: harness set remain %d ticks -> %d/%d ticks done\n", remain, m->ticks, TIMEDMINE_TICKS);
    return 1;
}

s32 portTimedMineHarnessBeeps(f32 *first, f32 *last)
{
    if (first) *first = s_beepFirst;
    if (last) *last = s_beepLast;
    return s_beepN;
}

/* 1 while the harness mine shows the new Timed Mine OBJ: its countdown runs
 * the 30-tick schedule (t175u) instead of the stock-model beep curve. */
s32 portTimedMineHarnessTicks30(void)
{
    return portTimedMineHarnessStockLeft() && portMinePropsTimedOwns(s_harnessW);
}

/* 1 while the harness mine is still an armed timed mine (stock-fuse check). */
s32 portTimedMineHarnessStockLeft(void)
{
    PropRecord *p = s_harnessP;
    if (!p || !s_harnessW) return 0;
    return p->type == PROP_TYPE_WEAPON && p->weapon == s_harnessW && s_harnessW->weaponnum == ITEM_TIMEDMINE && s_harnessW->timer >= 0;
}
