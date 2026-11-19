/* port_b3v28_v84.c - v28.4: Main's side of the NPC v8.4 seams (port_bunker3_hooks_v8.h "v8.4"; Animation Bot 69-75,
 * anim-v25fix 68ffd40). Runtime only, Bunker 3 single player (every entry point is inert otherwise); no ROM data touched.
 * NOT tested in game (offline harness port/tools/bunker3_v28/test_v84.sh only).
 *   chraction.c handles_shot_actors   portB3vOnChrHit      -> b3gdOnChrHit(self, hitpart)        71 LIMP / 72 SHOULDER_HOLD
 *   chrprop.c Bond's bullet           portB3vBondShot      -> b3hNearMiss (74 DUCK), b3gdOnShotThroughGrate (7.11, 69)
 *   port_b3v28_game.c tick            portB3vV84Tick       shaft noise (69), head turn facing (75), one-handed shots (72)
 *   port_b3v28_game.c world fx        portB3vV84Light      the torch cone of 70 (portAnimExtLightRay)
 *   NPC -> Main                       b3hHeadTurn, b3hAnimCue, b3hShaftNoise, b3hNearMiss, b3hFlashlight(Off) */
#include <stdio.h>
#include <string.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/chr.h"
#include "game/chraction.h"
#include "game/model.h"
#include "game/gun.h"
#include "game/player.h"
#include "snd.h"
#include "music.h"
#include "port_bunker3.h"
#include "port_b3v28.h"
#include "port_bunker3_npc_v8.h"
#include "port_bunker3_hooks_v8.h"
#include "port_animext.h"

extern s32 portBunker3GameOn(void);
extern s32 getPlayerCount(void);
extern f32 get_room_data_float2(void);
extern void portSndApplyPan(ALSoundState *st, coord3d *pos);
extern s32 sub_GAME_7F053894(coord3d *pos, f32 low, f32 high);
extern void b3gdOnShotThroughGrate(s32 grate);
extern float sqrtf(float);
extern void *memset(void *, int, size_t);

typedef char b3v84_cue_ids[B3V8_CUE_MAG_OUT == 0 && B3V8_CUE_MAG_IN == 1 && B3V8_CUE_MAG_SLAP == 2 && B3V8_CUE_SHOT_1H == 3 ? 1 : -1];   /* b3vCueSfx */
typedef char b3v84_ids[B3V_ANIM_HEAD_TURN == PORT_ANIMEXT_GUARD_HEAD_TURN && B3V_ANIM_LIMP == PORT_ANIMEXT_GUARD_LIMP
                       && B3V_ANIM_FLASHLIGHT_UP == PORT_ANIMEXT_GUARD_FLASHLIGHT_UP && B3V_ANIM_SHOULDER_HOLD == PORT_ANIMEXT_GUARD_SHOULDER_HOLD ? 1 : -1];

#define V84_N 8
static struct {
    s32 on, now;
    f32 s, inv;                                     /* world per BG, BG per world */
    struct { s32 chrnum, t; } nm[V84_N];             /* 74: near misses (tick) */
    struct { s32 chrnum, sign, t, seen; f32 start, last; } ht[V84_N];   /* 75 */
    struct { s32 chrnum, hand, tries, wait; u8 fc; } fire[V84_N];       /* 72 one-handed shots */
    struct { s32 chrnum, ticks; f32 tgt[3]; } light[V84_N];              /* 70 torch (b3hFlashlight) */
    f32 bondPrev[3], move; s32 bondRoom, inShaft, havePrev;             /* 69 */
    s8 rbOk[B3V_MAXROOM]; f32 rbMin[B3V_MAXROOM][3], rbMax[B3V_MAXROOM][3];
    u32 logged;
} W;
static s32 on(void) { return W.on && portBunker3GameOn() && getPlayerCount() == 1; }
static void once(s32 bit, const char *what) { if (!(W.logged & (1u << bit))) { W.logged |= 1u << bit; printf("bunker3 v28.4: %s\n", what); } }
static void toBg(const coord3d *w, f32 o[3]) { o[0] = w->x * W.inv; o[1] = w->y * W.inv; o[2] = w->z * W.inv; }
static s32 alive(ChrRecord *c) { return c && c->prop && c->model && c->actiontype != ACT_DIE && c->actiontype != ACT_DEAD; }
static s32 plays(ChrRecord *c, s32 id) { struct ModelAnimation *a = portAnimExtAnim(id); return a && alive(c) && objecthandlerGetModelAnim(c->model) == a; }

void portB3vV84Reset(void) {
    memset(&W, 0, sizeof W);
    for (s32 i = 0; i < V84_N; i++) { W.nm[i].chrnum = W.ht[i].chrnum = W.fire[i].chrnum = W.light[i].chrnum = -1; }
    if (!portBunker3GameOn() || getPlayerCount() != 1) return;
    W.s = get_room_data_float2(); W.inv = W.s != 0.0f ? 1.0f / W.s : 1.0f;
    for (s32 r = 0; r < B3V_MAXROOM; r++) W.rbOk[r] = -1;
    W.on = 1;
}

/* ---------------------------------------------------------------- 71 / 72: the hit zone (chraction.c after numarghs++) */
void portB3vOnChrHit(ChrRecord *self, s32 hitpart) {
    if (!on() || !self) return;
    b3gdOnChrHit(self, hitpart);
}

/* ---------------------------------------------------------------- 74 near miss, 7.11 shot through a grate (chrprop.c) */
void portB3vBondShot(const coord3d *gun, const coord3d *end, PropRecord *const *hit, s32 nhit) {
    f32 g[3], e[3];
    if (!on() || !gun || !end) return;
    toBg(gun, g); toBg(end, e);
    for (s32 i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i]; f32 fl[3]; s32 k, was = 0;
        if (!alive(c) || c->prop == (g_CurrentPlayer ? g_CurrentPlayer->prop : NULL)) continue;
        for (k = 0; k < nhit; k++) if (hit[k] == c->prop) was = 1;
        if (was) continue;
        fl[0] = c->prop->pos.x * W.inv; fl[1] = c->ground * W.inv; fl[2] = c->prop->pos.z * W.inv;
        if (!b3vNearMiss(g, e, fl)) continue;
        for (k = 0; k < V84_N && W.nm[k].chrnum != c->chrnum && W.nm[k].chrnum >= 0; k++) {}
        if (k == V84_N) for (k = 0; k < V84_N - 1 && W.nm[k].t >= W.nm[k + 1].t; k++) {}   /* full: the oldest */
        W.nm[k].chrnum = c->chrnum; W.nm[k].t = W.now;
        printf("bunker3 v28.4: near miss chr %d\n", c->chrnum);
    }
    if (g_CurrentPlayer && g_CurrentPlayer->prop && g_CurrentPlayer->prop->stan) {
        s32 br = g_CurrentPlayer->prop->stan->room;
        for (s32 gi = 0; gi < b3vGrateCount(); gi++)
            if (b3vRoomOfKey(b3vGrateDuct(gi)) == br && b3vShotCrossesGrate(gi, g, e)) {   /* from the shaft through its grate */
                printf("bunker3 v28.4: shot through grate %s\n", b3vGrateName(gi));
                b3gdOnShotThroughGrate(gi);
            }
    }
}
s32 b3hNearMiss(s32 chrnum) {   /* 1 once, within 2 ticks of the shot */
    if (!on()) return 0;
    for (s32 k = 0; k < V84_N; k++)
        if (W.nm[k].chrnum == chrnum && chrnum >= 0) {
            s32 ok = W.now - W.nm[k].t <= 2;
            W.nm[k].chrnum = -1;
            return ok;
        }
    return 0;
}

/* ---------------------------------------------------------------- 69 shaft noise */
static s32 roomBounds(s32 r, f32 mn[3], f32 mx[3]) {
    if (r <= 0 || r >= B3V_MAXROOM) return 0;
    if (W.rbOk[r] < 0) {
        s32 nv, ns; f32 o[3]; const u8 *v = portBunker3RoomOrigVtx(r, &nv, &ns);
        W.rbOk[r] = 0;
        if (v && ns > 0 && portBunker3RoomOrg(r, o)) {
            for (s32 k = 0; k < 3; k++) { W.rbMin[r][k] = 1e9f; W.rbMax[r][k] = -1e9f; }
            for (s32 i = 0; i < ns; i++) for (s32 k = 0; k < 3; k++) {
                f32 x = (s16)((v[i * 16 + k * 2] << 8) | v[i * 16 + k * 2 + 1]) + o[k];
                if (x < W.rbMin[r][k]) W.rbMin[r][k] = x;
                if (x > W.rbMax[r][k]) W.rbMax[r][k] = x;
            }
            W.rbOk[r] = 1;
        }
    }
    if (W.rbOk[r] != 1) return 0;
    for (s32 k = 0; k < 3; k++) { mn[k] = W.rbMin[r][k]; mx[k] = W.rbMax[r][k]; }
    return 1;
}
static void shaftTick(void) {
    PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL; f32 b[3];
    if (!bp || !bp->stan) { W.havePrev = 0; W.move = 0.0f; return; }
    toBg(&bp->pos, b);
    if (W.havePrev) {
        f32 dx = b[0] - W.bondPrev[0], dz = b[2] - W.bondPrev[2], m = sqrtf(dx * dx + dz * dz);
        if (m > 40.0f) m = 0.0f;   /* a teleport / respawn, not a step */
        W.move += (m - W.move) * (1.0f / 8.0f);
    }
    W.bondPrev[0] = b[0]; W.bondPrev[1] = b[1]; W.bondPrev[2] = b[2]; W.havePrev = 1;
    W.bondRoom = bp->stan->room;
    W.inShaft = b3vRoomIsShaft(W.bondRoom) || b3vCrouchForced(bp->stan->mid.half);
}
s32 b3hShaftNoise(s32 room, f32 *pos) {
    f32 mn[3], mx[3];
    if (!on() || !W.inShaft || W.move < B3V_SHAFT_MOVE_BG || room == W.bondRoom || !g_CurrentPlayer || !g_CurrentPlayer->prop) return 0;
    if (!roomBounds(room, mn, mx) || !b3vShaftAbove(W.bondPrev, mn, mx)) return 0;
    if (pos) { pos[0] = g_CurrentPlayer->prop->pos.x; pos[1] = g_CurrentPlayer->prop->pos.y; pos[2] = g_CurrentPlayer->prop->pos.z; }
    return 1;
}

/* ---------------------------------------------------------------- 75 head turn: the facing at the end */
void b3hHeadTurn(s32 chrnum, s32 sign) {
    ChrRecord *c; s32 k;
    if (!on() || (sign != 1 && sign != -1) || !(c = chrFindByLiteralId(chrnum)) || !alive(c)) return;
    for (k = 0; k < V84_N && W.ht[k].chrnum >= 0 && W.ht[k].chrnum != chrnum; k++) {}
    if (k == V84_N) { once(0, "head turn table full (8)"); return; }
    W.ht[k].chrnum = chrnum; W.ht[k].sign = sign; W.ht[k].t = W.now; W.ht[k].seen = 0;
    W.ht[k].start = getsubroty(c->model); W.ht[k].last = 0.0f;
}
static void headTick(void) {
    for (s32 k = 0; k < V84_N; k++) {
        ChrRecord *c; f32 f, d;
        if (W.ht[k].chrnum < 0) continue;
        c = chrFindByLiteralId(W.ht[k].chrnum);
        if (!alive(c)) { W.ht[k].chrnum = -1; continue; }
        if (plays(c, B3V_ANIM_HEAD_TURN)) {
            W.ht[k].seen = 1; W.ht[k].last = modelGetAnimFrame(c->model);
            if (W.ht[k].last < 71.0f) continue;   /* the end (holds f71) */
        } else if (!W.ht[k].seen) {
            if (W.now - W.ht[k].t > 3) W.ht[k].chrnum = -1;   /* 75 never started */
            continue;
        }
        f = W.ht[k].last; d = b3vHeadTurnPull(W.ht[k].start, W.ht[k].sign, getsubroty(c->model), f);
        {
            f32 turned = b3vWrapPi(getsubroty(c->model) - W.ht[k].start);
            printf("bunker3 v28.4: head turn chr %d (%s) ends f%.0f: engine turned %+.1f deg, pull %+.1f deg\n", W.ht[k].chrnum,
                   W.ht[k].sign > 0 ? "right" : "left, flipped", (double)f, (double)(turned * 57.29578f), (double)(d * 57.29578f));
        }
        if (d != 0.0f) setsubroty(c->model, b3vWrapPi(getsubroty(c->model) + d) < 0.0f ? b3vWrapPi(getsubroty(c->model) + d) + 6.2831853f : b3vWrapPi(getsubroty(c->model) + d));
        W.ht[k].chrnum = -1;
    }
}

/* ---------------------------------------------------------------- 73 reload sounds, 72 one-handed shots */
static void cueSound(ChrRecord *c, s32 sfx, s32 vol) {
    ALSoundState *st = sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, (s16)sfx, NULL);
    if (!st) return;
    sndCreatePostEvent(st, AL_SNDP_VOL_EVT, (s32)((f32)sub_GAME_7F053894(&c->prop->pos, 300.0f, 1100.0f) * vol / 32767.0f));
    portSndApplyPan(st, &c->prop->pos);
}
void b3hAnimCue(s32 chrnum, s32 anim, s32 cue) {
    ChrRecord *c; s32 vol, sfx, k;
    if (!on() || !(c = chrFindByLiteralId(chrnum)) || !alive(c)) return;
    if (anim == B3V_ANIM_RELOAD && cue >= B3V8_CUE_MAG_OUT && cue <= B3V8_CUE_MAG_SLAP) {
        if ((sfx = b3vCueSfx(cue, &vol)) >= 0) cueSound(c, sfx, vol);
        return;
    }
    if (anim != B3V_ANIM_SHOULDER_HOLD || cue != B3V8_CUE_SHOT_1H) return;
    {   /* the rifle hangs on the right hand (Animation Bot): the right gun, else whatever he holds */
        s32 hand = chrGetEquippedWeaponProp(c, GUNRIGHT) ? GUNRIGHT : chrGetEquippedWeaponProp(c, GUNLEFT) ? GUNLEFT : -1;
        if (hand < 0) return;
        for (k = 0; k < V84_N && W.fire[k].chrnum >= 0 && W.fire[k].chrnum != chrnum; k++) {}
        if (k == V84_N) return;
        W.fire[k].chrnum = chrnum; W.fire[k].hand = hand; W.fire[k].tries = 0; W.fire[k].wait = 0;
        W.fire[k].fc = c->firecount[hand];
        c->hidden |= hand == GUNRIGHT ? CHRHIDDEN_FIRE_WEAPON_RIGHT : CHRHIDDEN_FIRE_WEAPON_LEFT;   /* chr.c: chrlvTriggerFireWeapon */
    }
}
/* the stock fire (chrlvFireWeaponRelated) shoots only every 'automatic rate' firecounts and only at a Bond he saw recently:
 * re-arm until one shot is out (firecount % rate == 0), at most 6 ticks; muzzle flash off the tick after */
static void fireTick(void) {
    for (s32 k = 0; k < V84_N; k++) {
        ChrRecord *c; u32 bit; PropRecord *wp; s32 rate;
        if (W.fire[k].chrnum < 0) continue;
        c = chrFindByLiteralId(W.fire[k].chrnum);
        bit = W.fire[k].hand == GUNRIGHT ? CHRHIDDEN_FIRE_WEAPON_RIGHT : CHRHIDDEN_FIRE_WEAPON_LEFT;
        if (!plays(c, B3V_ANIM_SHOULDER_HOLD)) { if (c) { c->hidden &= ~bit; chrSetFiring(c, W.fire[k].hand, FALSE); } W.fire[k].chrnum = -1; continue; }
        if (c->hidden & bit) { if (++W.fire[k].wait > 3) { c->hidden &= ~bit; W.fire[k].chrnum = -1; } continue; }   /* not drawn: not fired */
        chrSetFiring(c, W.fire[k].hand, FALSE);
        wp = chrGetEquippedWeaponProp(c, W.fire[k].hand);
        rate = wp && wp->weapon ? bondwalkItemGetAutomaticFiringRate(wp->weapon->weaponnum) : -1;
        if (c->firecount[W.fire[k].hand] == W.fire[k].fc || rate <= 1 || (c->firecount[W.fire[k].hand] % rate) == 0 || ++W.fire[k].tries >= 6) {
            W.fire[k].chrnum = -1; continue;   /* no shot possible (not seen / blocked), or the shot is out */
        }
        W.fire[k].fc = c->firecount[W.fire[k].hand]; W.fire[k].wait = 0;
        c->hidden |= bit;
    }
}

/* ---------------------------------------------------------------- 70 torch cone */
void b3hFlashlight(s32 chrnum, const f32 *target, s32 ticks) {
    s32 k;
    if (!on()) return;
    for (k = 0; k < V84_N && W.light[k].chrnum >= 0 && W.light[k].chrnum != chrnum; k++) {}
    if (k == V84_N) { once(1, "flashlight table full (8)"); return; }
    W.light[k].chrnum = chrnum; W.light[k].ticks = ticks > 0 ? ticks : 1;
    for (s32 i = 0; i < 3; i++) W.light[k].tgt[i] = target ? target[i] : 0.0f;   /* world */
}
void b3hFlashlightOff(s32 chrnum) { for (s32 k = 0; k < V84_N; k++) if (W.light[k].chrnum == chrnum) W.light[k].chrnum = -1; }
/* light i: origin / dir (BG) and the cone length while the chr plays FLASHLIGHT_UP 70; the stock lamp pose (no 70) has no
 * torch in the hand: nothing drawn (as before) */
s32 portB3vV84Light(s32 i, f32 o[3], f32 d[3], f32 *len) {
    ChrRecord *c; f32 lo[3], ld[3], fl[3], t[3], sc;
    if (!on() || i < 0 || i >= V84_N || W.light[i].chrnum < 0) return 0;
    c = chrFindByLiteralId(W.light[i].chrnum);
    if (!plays(c, B3V_ANIM_FLASHLIGHT_UP)) { once(2, "flashlight without FLASHLIGHT_UP 70 (stock lamp pose): no cone"); return 0; }
    if (!portAnimExtLightRay(B3V_ANIM_FLASHLIGHT_UP, modelGetAnimFrame(c->model), lo, ld)) return 0;
    sc = (c->model->scale > 0.0f ? c->model->scale : 0.1f) * W.inv;   /* raw -> world (model scale) -> BG */
    fl[0] = c->prop->pos.x * W.inv; fl[1] = c->ground * W.inv; fl[2] = c->prop->pos.z * W.inv;
    b3vChrLocal(fl, getsubroty(c->model), sc, lo, o);
    b3vChrDir(getsubroty(c->model), ld, d);
    t[0] = W.light[i].tgt[0] * W.inv; t[1] = W.light[i].tgt[1] * W.inv; t[2] = W.light[i].tgt[2] * W.inv;
    *len = b3vBeamLen(o, t);
    return 1;
}
s32 portB3vV84LightMax(void) { return V84_N; }

void portB3vV84Tick(s32 dt) {
    if (!on()) return;
    W.now += dt > 0 ? dt : 1;
    shaftTick();
    headTick();
    fireTick();
    for (s32 k = 0; k < V84_N; k++) if (W.light[k].chrnum >= 0 && (W.light[k].ticks -= dt > 0 ? dt : 1) <= 0) W.light[k].chrnum = -1;
}
