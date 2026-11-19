/* port_b3v28_game.c - v28 Bunker 3 phase 1: the engine glue of port_b3v28.c.
 * Live only while Bunker 3 runs its own setup in single player (portBunker3GameOn); every hook
 * returns the stock value otherwise. NOT tested in game (offline build + harnesses only).
 *   propobj.c objApplyDamage      portB3vObjDamageAllowed   laser-only grate bolts
 *   chrprop.c bg shot              portB3vBgHit              a shot lamp darkens its room
 *   propobj.c sub_GAME_7F053894    portB3vSoundDistance      portal-routed attenuation
 *   bondview2.c autocrouch         portB3vForceCrouch        crawl tiles (stan special 1)
 *   bondview2.c intro camera       portBunker3IntroCam       B3_icam0 -> B3_icam0b
 *   bg.c after the opaque pass     portB3vWorldFxDraw        snow, breath, the D2c fan wheel
 *   port_bunker3_game.c tick       portB3vTick               light, alarm tint, footsteps, fog
 *   (NPC v8 guards: dark-room vision via b3hRoomDark in port_b3v28_hooks.c; portB3vVisionFactor stays a getter) */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/chrai.h"
#include "game/chr.h"
#include "game/lv.h"
#include "game/model.h"
#include "game/dyn.h"
#include "game/matrixmath.h"
#include "game/bondview.h"
#include "game/bgroomtrans.h"
#include "game/initanitable.h"
#include "game/bgfog.h"
#include "game/propobj.h"
#include "game/player.h"
#include "snd.h"
#include "music.h"
#include "port_bunker3.h"
#include "port_b3v28.h"
#include "port_b3v28_steps.h"
#include "port_bunker3_npc.h"
#include "port_animext.h"
#include "port_animloop.h"   /* v28.3: loops from portAnimExtIsLoop */

extern s32 portBunker3GameOn(void);
extern s32 portBunker3GameVentOff(void);
extern s32 portBunker3GameAlarm(void);
extern s32 portBunker3GameDiff(void);
extern s32 portBunker3GameNow(void);
extern f32 get_room_data_float2(void);
extern s32 getPlayerCount(void);
extern s32 portLightDarkenedInRoom(s32 room, u8 *mark, s32 n);
extern void portRoomCacheRoomFreed(s32 room);
extern void portSndApplyPan(ALSoundState *st, coord3d *pos);
extern s32 sub_GAME_7F053894(coord3d *pos, f32 low, f32 high);
extern EnvironmentRecord fog_tables[];
extern EnvironmentRecord *g_EnvironmentFoundp, *g_EnvironmentMainp, *g_EnvironmentAltp;
extern s32 animation_table_ptrs1[];
extern void *memset(void *, int, size_t);
extern float fabsf(float);
extern float sqrtf(float);
extern float sinf(float);
extern float cosf(float);
void fogLoadCurrentEnvironment(EnvironmentRecord *arg0);

static struct {
    s32 on, tagged, portals, env, envWarned, nAnim;
    f32 s, inv;                              /* world per BG, BG per world */
    f32 bondPrev[3], stride;
    f32 fanAng, fanSpeed;
    f32 doorDeg; s32 doorLog;   /* v28.3 W1 locker door */
    s32 lkLog, pvLog;                  /* v28.5 locker move exception */
    s32 stepPrevAnim[128]; f32 stepPrevFrame[128];
    s16 animOff[ANIM_MAX];
} V;
static s32 vOn(void) { return V.on && portBunker3GameOn() && getPlayerCount() == 1; }
static PropRecord *bond(void) { return g_CurrentPlayer ? g_CurrentPlayer->prop : NULL; }
static void toBg(const coord3d *w, f32 o[3]) { o[0] = w->x * V.inv; o[1] = w->y * V.inv; o[2] = w->z * V.inv; }

/* ------------------------------------------------------------------ 2) bolts */
#define B3V_MAXBOLTS 128
static ObjectRecord *s_boltObj[B3V_MAXBOLTS];   /* tagged bolt objects, by table index (grate = index / 4) */
static u32 s_grateOpen;                          /* grates whose 4 bolts are destroyed (b3gdOnGrateOpen sent) */
static void tagBolts(void) {
    s32 n = 0, far = 0;
    for (s32 i = 0; i < MAX_PROPS; i++) {
        PropRecord *p = &g_Props[i];
        f32 bg[3]; s32 b;
        if (p->type != PROP_TYPE_OBJ || !p->obj || p->obj->prop != p || p->obj->obj != PROP_HATCHBOLT) continue;
        toBg(&p->pos, bg);
        b = b3vBoltMatch(bg, B3V_BOLT_TOL_BG);
        if (b < 0) { far++; continue; }
        if (b3vBoltTag(p->obj, b)) { n++; if (b < B3V_MAXBOLTS) s_boltObj[b] = p->obj; }
    }
    V.tagged = 1;
    printf("bunker3 v28: bolts: %d of %d PROP_HATCHBOLT tagged laser-only (%d not at a table bolt); laser hit cap %.1f BG\n", n, b3vBoltCount(), far, b3vLaserReachBg(V.s));
}
/* all 4 bolts of a grate destroyed: the grate is free - tell the guards once (NPC v8 7.3 / 7.10) */
extern void b3gdOnGrateOpen(s32 grate);
static void grateTick(void) {
    s32 nb = b3vBoltCount(), ng = nb / 4;
    for (s32 g = 0; g < ng && g < 32; g++) {
        s32 gone = 0;
        if (s_grateOpen & (1u << g)) continue;
        for (s32 k = 0; k < 4 && g * 4 + k < B3V_MAXBOLTS; k++) { ObjectRecord *o = s_boltObj[g * 4 + k]; gone += o && objGetDestroyedLevel(o) != 0; }
        if (gone == 4) { s_grateOpen |= 1u << g; printf("bunker3 v28: grate %d: all 4 bolts gone\n", g); b3gdOnGrateOpen(g); }
    }
}
s32 portB3vGrateOpen(s32 g) { return g >= 0 && g < 32 && (s_grateOpen >> g) & 1; }
#ifndef B3GD_PREVIEW_SURFACE_ONLY
#define B3GD_PREVIEW_SURFACE_ONLY 0
#endif
s32 portB3vObjDamageAllowed(ObjectRecord *obj, s32 item) {
#if B3GD_PREVIEW_SURFACE_ONLY
    /* v28.5 surface preview: the tower grate stays shut - its bolts take no damage (laser, guns, explosions). Found by the
     * tag, else (tagging not done / failed) by position against the table, so it fails closed; Bunker 3 only. */
    if (obj && portBunker3GameOn()) {
        s32 b = b3vBoltOf(obj);
        if (b < 0 && obj->obj == PROP_HATCHBOLT && obj->prop) {
            f32 sc = get_room_data_float2(), bg[3];
            if (sc != 0.0f) { bg[0] = obj->prop->pos.x / sc; bg[1] = obj->prop->pos.y / sc; bg[2] = obj->prop->pos.z / sc; b = b3vBoltMatch(bg, B3V_BOLT_TOL_BG); }
        }
        if (b3vPreviewBoltLocked(b)) {
            if (!V.pvLog) { V.pvLog = 1; printf("bunker3 v28.5: surface preview: tower grate bolt %d holds (B3GD_PREVIEW_SURFACE_ONLY)\n", b); }
            return 0;
        }
    }
#endif
    if (!V.on || !V.tagged || !vOn()) return 1;
    if (b3vBoltDamagePasses(obj, item, ITEM_WATCHLASER)) return 1;
    return 0;
}

/* ------------------------------------------------------------------ 5) light */
s32 portB3vVisionRoomFactor(s32 room, f32 *f) { if (!vOn()) { *f = 1.0f; return 0; } *f = b3vVisionFactor(room, portBunker3GameDiff()); return *f != 1.0f; }
f32 portB3vVisionFactor(void *chr) {
    ChrRecord *c = chr; f32 f = 1.0f;
    if (c && c->prop && c->prop->stan) portB3vVisionRoomFactor(c->prop->stan->room, &f);
    return f;
}
/* v28.1 move-anim hook (chraction.c walk starts): heavy MG guards walk with anim 59 HEAVY_WALK (Animation Bot
 * ec0d7d2, released 12.11.). v28.2: ON (build with -DB3V_HEAVY_WALK=0 to switch it off). */
#ifndef B3V_HEAVY_WALK
#define B3V_HEAVY_WALK 1
#endif
#define B3V_ANIM_HEAVY_WALK 59
extern s32 b3gdLiveType(void *chr);
extern s32 b3gdMoveAnim(void *chr, s32 speed, s32 *flip);
/* v28.4: NPC v8.4 move anim first (71 LIMP while a leg is hit, flip = left leg; b3gdMoveAnim), else the heavy walk 59 */
static struct ModelAnimation *npcMoveAnim(ChrRecord *self, s32 speed, s32 *flip) {
    s32 id, f = 0;
    if (!self || !vOn()) return NULL;
    id = b3gdMoveAnim(self, speed, &f);
    if (id != B3V_ANIM_LIMP || id >= PORT_ANIMEXT_ANIM_COUNT) return NULL;   /* only the id Main knows (fail closed) */
    if (flip) *flip = f != 0;
    return portAnimExtAnim(id);
}
struct ModelAnimation *portB3vMoveAnim(ChrRecord *self, s32 speed) {
    struct ModelAnimation *l = npcMoveAnim(self, speed, NULL);
    if (l) return l;
    if (!B3V_HEAVY_WALK || B3V_ANIM_HEAVY_WALK >= PORT_ANIMEXT_ANIM_COUNT || speed != 0 || !self || !vOn()) return NULL;
    if (b3gdLiveType(self) != B3N_HVY) return NULL;
    return portAnimExtAnim(B3V_ANIM_HEAVY_WALK);
}
/* v28.2: the walk start itself. Animext data carry no loop flag (unk07 0), so the loop is set on the model as for
 * every other animext loop (modelSetAnimLooping after modelSetAnimation); v28.1 only set the anim, a heavy guard
 * would have frozen on the last frame after one cycle (1.87 s). 1 = set, 0 = stock walk. */
s32 portB3vMoveAnimSet(ChrRecord *self, s32 speed, s32 flip) {
    s32 lf = 0;
    struct ModelAnimation *pa = npcMoveAnim(self, speed, &lf);
    if (pa) {   /* v28.4: LIMP 71 at every pace (a leg hit: no run / sprint), mirrored for the left leg (not the stock foot alternation) */
        if (!self->model) return 0;
        if (objecthandlerGetModelAnim(self->model) == pa) return 1;   /* already limping: keep the cycle */
        modelSetAnimation(self->model, pa, lf, 0.0f, 0.5f, 16.0f);
        portAnimExtStartLoop(self->model, pa);   /* 71 is a loop (68ffd40 table) */
        return 1;
    }
    pa = portB3vMoveAnim(self, speed);
    if (!pa || !self->model) return 0;
    modelSetAnimation(self->model, pa, flip, 0.0f, 0.5f, 16.0f);
    portAnimExtStartLoop(self->model, pa);   /* v28.3: 59 is a loop per portAnimExtIsLoop (was a hard-coded modelSetAnimLooping) */
    return 1;
}
/* v28.2: offscreen ("magic") travel of a guard in 59 at its own pace: HEAVY_WALK is the stock walk at 0.85x stride
 * over 1.5x the cycle time (Animation Bot ec0d7d2), chrlvModelScaleAnimationRelated knows only stock anims */
#define B3V_HEAVY_SPEED (0.85f / 1.5f)
f32 portB3vMoveFactor(void *chr) {
    ChrRecord *c = chr;
    if (!c || !c->model || !vOn()) return 1.0f;
    if (B3V_ANIM_LIMP < PORT_ANIMEXT_ANIM_COUNT && objecthandlerGetModelAnim(c->model) == portAnimExtAnim(B3V_ANIM_LIMP)) return B3V_LIMP_SPEED;   /* v28.4: 12.3 / 47 */
    if (!B3V_HEAVY_WALK || B3V_ANIM_HEAVY_WALK >= PORT_ANIMEXT_ANIM_COUNT) return 1.0f;
    return objecthandlerGetModelAnim(c->model) == portAnimExtAnim(B3V_ANIM_HEAVY_WALK) ? B3V_HEAVY_SPEED : 1.0f;
}
/* v28.1: anims 52/53 fit this bunk pad (designer frame, b3vBunkFits); yaw = facing the foot end */
s32 portBunker3BunkPose(s32 pad, f32 *yaw) {
    f32 p[3], h[3], u[3];
    if (!portBunker3BunkFrame(pad, p, h, u) || !b3vBunkFits(p, h, u)) return 0;
    if (yaw) *yaw = b3vBunkYaw(h);
    return 1;
}
s32 portB3vRoomBrightness(s32 room) { return vOn() ? b3vRoomBrightness(room) : 100; }   /* NPC AI getter */
s32 portB3vRoomDark(s32 room) { return vOn() && room >= 0 && b3vRoomDark(room); }   /* NPC v8 b3hRoomDark */
void portB3vBgHit(coord3d *pos, s32 room) {
    f32 bg[3]; s32 l;
    if (!vOn() || !pos) return;
    toBg(pos, bg);
    l = b3vLampNearest(room, bg, 24.0f);
    if (l >= 0 && b3vLampShoot(l)) printf("bunker3 v28: lamp %d shot in room %s: brightness %d%s\n", l, b3vKeyOfRoom(room), b3vRoomBrightness(room), b3vRoomDark(room) ? " (dark)" : "");
}
#define V_MAXVTX 4096
static u16 s_q[V_MAXVTX];
static u8 s_dark[V_MAXVTX];
static struct { const void *buf; s32 key, bad; } s_rl[B3V_MAXROOM];
static void lightRoom(s32 room, s32 pulseQ) {
    s_room_info *ri = &g_BgRoomInfo[room];
    u8 *vb = (u8 *)ri->vertices;
    s32 nv, ns, i, any, key, ndark, tint = b3vRoomHasTint(room) ? pulseQ : 0;
    const u8 *orig;
    if (!vb || !ri->model_bin_loaded || s_rl[room].bad) { s_rl[room].buf = NULL; return; }
    orig = portBunker3RoomOrigVtx(room, &nv, &ns);
    if (!orig || ns > V_MAXVTX || nv * 16 > ri->usize_point_index_binary) return;
    any = b3vRoomVertexFactors(room, ns, s_q);
    ndark = portLightDarkenedInRoom(room, s_dark, ns);
    key = (any ? 1 : 0) | (b3vLampShotCount(room) << 1) | (ndark << 9) | (tint << 20);
    if (any) for (i = 0; i < ns; i += 97) key += s_q[i] * (i + 1);   /* the fan flicker changes factors only */
    if (s_rl[room].buf == vb && s_rl[room].key == key) return;
    if (!any && !tint && s_rl[room].buf != vb) { s_rl[room].buf = vb; s_rl[room].key = key; return; }   /* fresh load, nothing to do */
    for (i = 0; i < ns && i < 8; i++) {   /* witness: our generated positions (fail closed) */
        const s16 *h = (const s16 *)(vb + i * 16);
        const u8 *o = orig + i * 16;
        if (h[0] != (s16)((o[0] << 8) | o[1]) || h[1] != (s16)((o[2] << 8) | o[3]) || h[2] != (s16)((o[4] << 8) | o[5])) {
            s_rl[room].bad = 1; printf("bunker3 v28: room %s vertices not ours; light off there\n", b3vKeyOfRoom(room)); return;
        }
    }
    for (i = 0; i < ns; i++) {
        u8 *v = vb + i * 16 + 12, want[3];
        const u8 *o = orig + i * 16 + 12;
        for (s32 k = 0; k < 3; k++) want[k] = (u8)(o[k] * s_q[i] >> 8);
        if (ndark && s_dark[i]) { want[0] >>= 2; want[1] >>= 2; want[2] >>= 2; }   /* = darken_vertex_in_room */
        if (tint) b3vTintRGB(want, want, room, tint);
        v[0] = want[0]; v[1] = want[1]; v[2] = want[2];
    }
    {   /* v28.3: the W1 locker door (a rotor, after the static vertices: no lamp ranges of its own) dims with its room -
         * the factor most of the room's vertices get, darkened when most of them are */
        s32 d0, dn;
        if (portBunker3RoomDoorVtx(room, &d0, &dn) && d0 >= ns && d0 + dn <= nv && ns > 0) {
            u16 val[4] = { 0 }; s32 cnt[4] = { 0 }, nd = 0, best = 0, k;
            for (i = 0; i < ns; i++) {
                for (k = 0; k < 4 && cnt[k] && val[k] != s_q[i]; k++) {}
                if (k < 4) { val[k] = s_q[i]; cnt[k]++; }
                if (ndark && s_dark[i]) nd++;
            }
            for (k = 1; k < 4; k++) if (cnt[k] > cnt[best]) best = k;
            for (i = d0; i < d0 + dn; i++) {
                u8 *v = vb + i * 16 + 12, want[3];
                const u8 *o = orig + i * 16 + 12;
                for (k = 0; k < 3; k++) want[k] = (u8)(o[k] * val[best] >> 8);
                if (nd * 2 > ns) { want[0] >>= 2; want[1] >>= 2; want[2] >>= 2; }
                if (tint) b3vTintRGB(want, want, room, tint);
                v[0] = want[0]; v[1] = want[1]; v[2] = want[2];
            }
        }
    }
    s_rl[room].buf = vb; s_rl[room].key = key;
    portRoomCacheRoomFreed(room);
}
static void lightTick(void) {
    s32 lvl, pq;
    b3vAlarmTick(portBunker3GameAlarm(), g_ClockTimer > 0 ? g_ClockTimer : 1);
    lvl = b3vAlarmLevel();
    for (s32 r = 1; r < B3V_MAXROOM && r < g_MaxNumRooms; r++) {
        pq = lvl ? (b3vAlarmPulse(r) + 32) >> 6 << 6 : 0;   /* 16 steps: fewer rewrites, still smooth (vertex light) */
        lightRoom(r, pq);
    }
}

/* ------------------------------------------------------------------ 6) acoustics */
static void portalsLoad(void) {
    static B3VPortal p[B3V_MAXPORTALS];
    s32 n = 0, g = 0;
    for (s32 i = 0; g_BgPortals && g_BgPortals[i].offset_portal && n < B3V_MAXPORTALS; i++) {
        bg_portal_entry *e = g_BgPortals[i].offset_portal;
        coord3d *pt = &e->point;
        f32 c[3] = { 0, 0, 0 };
        s32 np = e->numPoints;
        if (np <= 0) continue;
        for (s32 k = 0; k < np; k++) { c[0] += pt[k].x; c[1] += pt[k].y; c[2] += pt[k].z; }
        p[n].r1 = g_BgPortals[i].connectedRoom1; p[n].r2 = g_BgPortals[i].connectedRoom2;
        p[n].c[0] = c[0] / np; p[n].c[1] = c[1] / np; p[n].c[2] = c[2] / np;
        p[n].grate = (u8)b3vGratePortal(p[n].r1, p[n].r2); g += p[n].grate;
        n++;
    }
    b3vAcuSetPortals(p, n);
    V.portals = 1;
    printf("bunker3 v28: acoustics: %d portals (%d grate portals)\n", n, g);
}
f32 portB3vSoundDistance(coord3d *pos, PropRecord *listener, f32 d) {
    PropRecord *src;
    f32 bg[3], a;
    if (!V.on || !V.portals || !vOn() || !pos || listener != bond()) return d;
    if ((u8 *)pos < (u8 *)g_Props || (u8 *)pos >= (u8 *)&g_Props[MAX_PROPS]) return d;   /* only prop positions have a room */
    src = &g_Props[((u8 *)pos - (u8 *)g_Props) / sizeof(PropRecord)];
    if (&src->pos != pos || !src->stan) return d;
    toBg(pos, bg);
    a = b3vAcuDist(src->stan->room, bg);
    if (a < 0.0f) return d;
    a *= V.s;
    return a > d ? a : d;   /* never louder than the straight line */
}

/* ------------------------------------------------------------------ 7) footsteps */
static s32 animId(ModelAnimation *a) {
    if (!a) return -1;
    for (s32 i = 0; i < ANIM_MAX; i++) if ((u8 *)&ptr_animation_table->data[animation_table_ptrs1[i]] == (u8 *)a) return i;
    for (s32 k = 0; k < PORT_ANIMEXT_ANIM_COUNT; k++) if (portAnimExtAnim(k) == a) return B3V_STEP_EXT + k;   /* v28.1: animext rows */
    return -1;
}
static void stepSound(coord3d *pos, s32 mat, s32 vol) {
    static const s16 sfx[B3V_NMAT] = { BODY_FALL_C2_SFX, HIT_METAL_OBJECT1_SFX, HIT_BULLET_SNOW_SFX };   /* stock placeholders */
    ALSoundState *st = sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, sfx[mat], NULL);
    if (!st) return;
    sndCreatePostEvent(st, AL_SNDP_VOL_EVT, (s32)((f32)sub_GAME_7F053894(pos, 300.0f, 1100.0f) * vol / 32767.0f));
    portSndApplyPan(st, pos);
}
static void stepsTick(void) {
    PropRecord *bp = bond();
    f32 bg[3], dx, dz;
    if (!bp || !bp->stan || lvlGetControlsLockedFlag()) return;
    toBg(&bp->pos, bg);
    dx = bg[0] - V.bondPrev[0]; dz = bg[2] - V.bondPrev[2];
    if (V.bondPrev[1] != 0.0f || V.bondPrev[0] != 0.0f) {
        f32 m = sqrtf(dx * dx + dz * dz);
        s32 crouch = g_CurrentPlayer->crouchpos < CROUCH_STAND || g_CurrentPlayer->autocrouchpos < CROUCH_STAND;
        if (m < 40.0f && b3vBondStride(&V.stride, m, 1)) {
            s32 mat = b3vFloorMat(bp->stan->room, bg[0], bg[2]);
            stepSound(&bp->pos, mat, b3vStepVolume(mat, m, crouch) / 2);   /* Bond: half (first person, subtle) */
        }
    }
    V.bondPrev[0] = bg[0]; V.bondPrev[1] = bg[1]; V.bondPrev[2] = bg[2];
    for (s32 i = 0; i < g_NumChrSlots && i < 128; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        s32 id; f32 fr, len;
        if (!c->prop || !c->model || !c->prop->stan || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD) { V.stepPrevAnim[i] = -1; continue; }
        if (fabsf(c->prop->pos.x - bp->pos.x) > 1100.0f * V.s || fabsf(c->prop->pos.z - bp->pos.z) > 1100.0f * V.s) { V.stepPrevAnim[i] = -1; continue; }
        id = animId(objecthandlerGetModelAnim(c->model));
        fr = modelGetAnimFrame(c->model); len = modelGetAnimEndFrame(c->model);
        if (id >= 0 && id == V.stepPrevAnim[i] && b3vStepContact(id, V.stepPrevFrame[i], fr, len)) {
            f32 cb[3]; toBg(&c->prop->pos, cb);
            s32 mat = b3vFloorMat(c->prop->stan->room, cb[0], cb[2]);
            stepSound(&c->prop->pos, mat, b3vStepVolume(mat, 4.0f, 0));
        }
        V.stepPrevAnim[i] = id; V.stepPrevFrame[i] = fr;
        if (b3vRoomCold(c->prop->stan->room)) {   /* 8) breath; v28.5: not in a warm zone (S3K exhaust) */
            f32 cb[3], m[3], yaw = getsubroty(c->model);
            toBg(&c->prop->pos, cb);
            cb[1] = c->ground * V.inv;
            b3vMouthPoint(cb, yaw, m);
            if (!b3vWarmAt(c->prop->stan->room, cb)) b3vBreathEmit(i, m, yaw, portBunker3GameNow(), id == ANIM_running || id == ANIM_sprinting);
        }
    }
}

/* ------------------------------------------------------------------ 9) fog / sky */
static EnvironmentRecord *envRec(s32 id) { for (EnvironmentRecord *e = fog_tables; e->Id != 0; e++) if ((s32)e->Id == id) return e; return NULL; }
static s32 s_introRoom = -1;   /* room of the active B3 intro camera pad (portBunker3IntroCam) */
static s32 s_icamPad[3] = { -2, -2, -2 };   /* B3_icam0 / B3_icam0b / S3_start, looked up once per level */
static void fogTick(void) {
    PropRecord *bp = bond();
    s32 want, room; EnvironmentRecord *e;
    /* first person: Bond's room; the B3 intro: the camera pad's room (S3K / S3T - outdoors, not the
     * Bunker 2 night bondviewSetCameraMode reloads); anything else (swirl, death cams): stock */
    if (g_CameraMode == CAMERAMODE_FP && bp && bp->stan) room = bp->stan->room;
    else if (g_CameraMode == CAMERAMODE_INTRO && s_introRoom > 0) room = s_introRoom;
    else { V.env = -1; return; }
    want = b3vEnvForRoom(room);
    if (want == V.env && g_EnvironmentMainp == envRec(want == B3V_ENV_SURFACE ? LEVELID_SURFACE : LEVELID_BUNKER2)) return;
    e = envRec(want == B3V_ENV_SURFACE ? LEVELID_SURFACE : LEVELID_BUNKER2);
    if (!e) { if (!V.envWarned++) printf("bunker3 v28: fog: environment row missing\n"); return; }
    g_EnvironmentFoundp = g_EnvironmentMainp = e; g_EnvironmentAltp = e + 1;
    fogLoadCurrentEnvironment(e);
    if (V.env != want) printf("bunker3 v28: fog/sky: %s (room %s)\n", want == B3V_ENV_SURFACE ? "Surface 1 day sky + fog" : "bunker interior", b3vKeyOfRoom(room));
    V.env = want;
}

/* ------------------------------------------------------------------ tick */
static f32 s_s3kMin[3], s_s3kMax[3]; static s32 s_s3kOk = -1;
static s32 outdoorAt(const f32 p[3]) {   /* inside S3K's vertex bounds (open sky: S3K has no roof) */
    if (s_s3kOk < 0) {
        s32 r = b3vRoomOfKey("S3K"), nv, ns; f32 o[3]; const u8 *v;
        s_s3kOk = 0;
        if (r > 0 && (v = portBunker3RoomOrigVtx(r, &nv, &ns)) && portBunker3RoomOrg(r, o) && ns > 0) {
            for (s32 k = 0; k < 3; k++) { s_s3kMin[k] = 1e9f; s_s3kMax[k] = -1e9f; }
            for (s32 i = 0; i < ns; i++) for (s32 k = 0; k < 3; k++) {
                f32 x = (s16)((v[i * 16 + k * 2] << 8) | v[i * 16 + k * 2 + 1]) + o[k];
                if (x < s_s3kMin[k]) s_s3kMin[k] = x;
                if (x > s_s3kMax[k]) s_s3kMax[k] = x;
            }
            s_s3kOk = 1;
            printf("bunker3 v28: snow: S3K bounds x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f\n", s_s3kMin[0], s_s3kMax[0], s_s3kMin[1], s_s3kMax[1], s_s3kMin[2], s_s3kMax[2]);
        }
    }
    return s_s3kOk && p[0] > s_s3kMin[0] && p[0] < s_s3kMax[0] && p[2] > s_s3kMin[2] && p[2] < s_s3kMax[2] && p[1] > s_s3kMin[1];
}
/* v28.3: the W1 locker door (geom.py locker_bay rotor, Animation Bot 61/62): follows the guard playing LOCKER_OPEN /
 * LOCKER_RUMMAGE (portAnimExtLockerDoorAngle at his frame), eases shut when nobody does (no close anim). Fail closed:
 * no door rotor in the generated level = nothing. */
static void doorTick(s32 dt) {
    s32 r = portBunker3LockerDoorRotor(), anim = 0;
    struct ModelAnimation *ao = portAnimExtAnim(B3V_ANIM_LOCKER_OPEN), *ar = portAnimExtAnim(B3V_ANIM_LOCKER_RUMMAGE);
    f32 fr = 0.0f, deg;
    if (r < 0 || !ao || !ar) return;
    for (s32 i = 0; i < g_NumChrSlots && !anim; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        struct ModelAnimation *a;
        if (!c->prop || !c->model || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD) continue;
        a = objecthandlerGetModelAnim(c->model);
        if (a == ao) anim = B3V_ANIM_LOCKER_OPEN; else if (a == ar) anim = B3V_ANIM_LOCKER_RUMMAGE; else continue;
        fr = modelGetAnimFrame(c->model);
    }
    deg = b3vLockerDoorStep(V.doorDeg, anim, fr, anim ? portAnimExtLockerDoorAngle(anim, fr) : 0.0f, dt / 60.0f);
    if (deg != V.doorDeg) {
        if (!V.doorLog && deg > 1.0f) { V.doorLog = 1; printf("bunker3 v28: W1 locker door opens (anim %d f%.0f, %.0f deg)\n", anim, fr, deg); }
        V.doorDeg = deg;
        portBunker3DoorSet(r, deg * (3.14159265f / 180.0f));
    }
}
/* v28.5: the W1 locker move exception (option a, port_b3v28.h B3V_LK_*), called first thing in chr.c sub_GAME_7F01F614.
 * Only with B3GD_LOCKER_DOOR (the game build); 0 = the stock test. 1 = take dst (ret = the legal tile), 2 = run the stock
 * test from the legal spot (src / stan replaced). */
static B3VLockerEx s_lk = { -1, 0, { 0, 0 }, 0, 0 };
static coord3d s_lkSrc;
static StandTile *s_lkTile;
s32 portB3vLockerMove(ChrRecord *c, StandTile *stan, coord3d **src, coord3d *dst, StandTile **ret) {
#if defined(B3GD_LOCKER_DOOR) && B3GD_LOCKER_DOOR
    struct ModelAnimation *a, *ao, *ar;
    f32 s2[2], d2[2];
    s32 w1, r, inAnim;
    if (!vOn() || !c || !c->prop || !c->model || !stan || V.s <= 0.0f) return 0;
    if (s_lk.chr >= 0 && s_lk.chr != c->chrnum) {   /* the tagged chr is gone / dead: free the exception */
        ChrRecord *t = chrFindByLiteralId(s_lk.chr);
        if (!t || !t->prop || t->actiontype == ACT_DEAD) b3vLockerExReset(&s_lk);
        else return 0;
    }
    ao = portAnimExtAnim(B3V_ANIM_LOCKER_OPEN); ar = portAnimExtAnim(B3V_ANIM_LOCKER_RUMMAGE);
    if (!ao || !ar) return 0;
    a = objecthandlerGetModelAnim(c->model);
    inAnim = c->actiontype == ACT_ANIM && (a == ao || a == ar);
    if (s_lk.chr < 0 && !inAnim) return 0;   /* the common case: nobody tagged, not 61 / 62 (cheap) */
    w1 = b3vRoomOfKey("W1");
    s2[0] = (*src)->x * V.inv; s2[1] = (*src)->z * V.inv; d2[0] = dst->x * V.inv; d2[1] = dst->z * V.inv;
    if (s_lk.chr < 0 && inAnim && stan->room == w1) { s_lkTile = stan; }   /* tag: his tile is the legal one */
    r = b3vLockerExStep(&s_lk, c->chrnum, inAnim, w1 > 0 && stan->room == w1, s2, d2);
    if (r == B3V_LK_STOCK) return 0;
    if (!V.lkLog) { V.lkLog = 1; printf("bunker3 v28: W1 locker: chr %d root through the locker corridor (anim %s)\n", c->chrnum, a == ao ? "61" : a == ar ? "62" : "other"); }
    if (r == B3V_LK_TAKE) { dst->x = d2[0] * V.s; dst->z = d2[1] * V.s; *ret = s_lkTile; return 1; }
    s_lkSrc = **src; s_lkSrc.x = s_lk.legal[0] * V.s; s_lkSrc.z = s_lk.legal[1] * V.s;
    *src = &s_lkSrc; *ret = s_lkTile;
    return 2;
#else
    (void)c; (void)stan; (void)src; (void)dst; (void)ret;
    return 0;
#endif
}
void portB3vLockerMoveDone(ChrRecord *c, s32 moved) {
    if (c) b3vLockerExResult(&s_lk, c->chrnum, moved);
}
s32 portB3vLockerTagged(void) { return s_lk.chr; }   /* harness */
/* v28.5: the thermos on the smoker crate follows SMOKE_LEAN 76 (portAnimExtThermosAttach): while a chr plays 76 its
 * vertices (gen_meta B3V_THERMOS_*) get the attach offset from the crate-top rest, turned with his facing; otherwise
 * the rest. Fail closed: the vertices must be the generated ones (or what we wrote), else the prop stays put for good. */
static struct { u8 *buf; s16 off[3]; s32 bad, bounds; f32 reach; } s_th;
static void thermosTick(void) {
    s32 v0, nv, room, nvAll, ns, i, k, reload;
    s_room_info *ri; u8 *vb; const u8 *orig;
    struct ModelAnimation *ln = portAnimExtAnim(B3V_ANIM_SMOKE_LEAN);
    s16 off[3] = { 0, 0, 0 };
    if (s_th.bad || !b3vThermosVerts(&v0, &nv) || (room = b3vRoomOfKey("S3K")) <= 0) return;
    ri = &g_BgRoomInfo[room]; vb = (u8 *)ri->vertices;
    if (!vb || !ri->model_bin_loaded) { s_th.buf = NULL; return; }
    orig = portBunker3RoomOrigVtx(room, &nvAll, &ns);
    if (!orig || v0 + nv > ns || nvAll * 16 > ri->usize_point_index_binary) { s_th.bad = 1; printf("bunker3 v28: thermos: vertex run %d+%d not in S3K; prop off\n", v0, nv); return; }
    if (ln) for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        f32 a[3], r0[3];
        if (!c->prop || !c->model || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD || objecthandlerGetModelAnim(c->model) != ln) continue;
        if (portAnimExtThermosAttach(B3V_ANIM_SMOKE_LEAN, modelGetAnimFrame(c->model), a) && portAnimExtThermosAttach(B3V_ANIM_SMOKE_LEAN, 0.0f, r0))
            b3vThermosOffset(a, r0, getsubroty(c->model), off);
        break;
    }
    reload = vb != s_th.buf;
    if (reload) { s_th.off[0] = s_th.off[1] = s_th.off[2] = 0; s_th.bounds = 0; }   /* a fresh load holds the rest */
    if (!s_th.bounds && ln) {   /* the batch bounds once per load: the whole reach of the sip */
        f32 c[3] = { 0, 0, 0 }, r0[3], a[3], m = 0;
        for (i = 0; i < nv; i++) for (k = 0; k < 3; k++) c[k] += (s16)((orig[(v0 + i) * 16 + 2 * k] << 8) | orig[(v0 + i) * 16 + 2 * k + 1]) / (f32)nv;
        if (s_th.reach <= 0.0f && portAnimExtThermosAttach(B3V_ANIM_SMOKE_LEAN, 0.0f, r0)) {
            for (f32 f = 0; f < 256.0f; f += 1.0f) if (portAnimExtThermosAttach(B3V_ANIM_SMOKE_LEAN, f, a)) {
                f32 d = sqrtf((a[0] - r0[0]) * (a[0] - r0[0]) + (a[1] - r0[1]) * (a[1] - r0[1]) + (a[2] - r0[2]) * (a[2] - r0[2])) / B3V_RAW_PER_BG;
                if (d > m) m = d;
            }
            s_th.reach = m + 10.0f;   /* + the thermos itself (r 3.2, h 13) */
        }
        { extern s32 portBunker3VtxBounds(s32 room, s32 v0, s32 nv, const f32 c[3], f32 rad); s_th.bounds = portBunker3VtxBounds(room, v0, nv, c, s_th.reach); }
    }
    if (!reload && off[0] == s_th.off[0] && off[1] == s_th.off[1] && off[2] == s_th.off[2]) return;
    for (i = 0; i < nv; i++) {   /* witness: rest + what we wrote */
        const s16 *h = (const s16 *)(vb + (v0 + i) * 16);
        for (k = 0; k < 3; k++) if (h[k] != (s16)((s16)((orig[(v0 + i) * 16 + 2 * k] << 8) | orig[(v0 + i) * 16 + 2 * k + 1]) + s_th.off[k])) break;
        if (k < 3) { s_th.bad = 1; printf("bunker3 v28: thermos vertex %d changed by someone else; prop off\n", v0 + i); return; }
    }
    for (i = 0; i < nv; i++) {
        s16 *h = (s16 *)(vb + (v0 + i) * 16);
        for (k = 0; k < 3; k++) h[k] = (s16)((s16)((orig[(v0 + i) * 16 + 2 * k] << 8) | orig[(v0 + i) * 16 + 2 * k + 1]) + off[k]);
    }
    s_th.off[0] = off[0]; s_th.off[1] = off[1]; s_th.off[2] = off[2]; s_th.buf = vb;
    portRoomCacheRoomFreed(room);
}
void portB3vTick(void) {
    PropRecord *bp;
    s32 dt = g_ClockTimer > 0 ? g_ClockTimer : 1;
    if (!vOn()) return;
    if (!V.tagged) tagBolts();
    grateTick();
    if (!V.portals) portalsLoad();
    bp = bond();
    if (bp && bp->stan) { f32 bg[3]; toBg(&bp->pos, bg); b3vAcuListen(bp->stan->room, bg); }
    {   /* fan: spins down when the ventilation is shut off (O4); its lamp flickers with the blades */
        f32 a = b3vFanStep(&V.fanAng, &V.fanSpeed, !portBunker3GameVentOff(), dt / 60.0f);
        b3vFanFlicker(a, V.fanSpeed > 1.0f);
    }
    lightTick();
    stepsTick();
    fogTick();
    if (bp && getROOMID_isRendered(b3vRoomOfKey("S3K"))) { f32 cam[3]; toBg(&bp->pos, cam); b3vSnowTick(cam, dt, outdoorAt); }
    b3vBreathTick(dt);
    {   /* v28.5: steam out of the kessel exhaust stack while S3K is drawn */
        const B3VSteamVent *sv = b3vSteamVent(0);
        s32 vr = sv ? b3vRoomOfKey(sv->room) : -1;
        b3vSteamTick(dt, vr > 0 && getROOMID_isRendered(vr));
    }
    doorTick(dt);
    thermosTick();   /* v28.5: SMOKE_LEAN 76 sip */
    { extern void portB3vV84Tick(s32 dt); portB3vV84Tick(dt); }   /* v28.4: shaft noise 69, head turn 75, one-handed shots 72, torch timers 70 */
}

/* ------------------------------------------------------------------ crouch, intro */
s32 portB3vForceCrouch(StandTile *t) { return vOn() && t && b3vCrouchForced(t->mid.half); }
static PadRecord *padRecV(s32 id) { return isNotBoundPad(id) ? &g_CurrentSetup.pads[id] : (PadRecord *)&g_CurrentSetup.boundpads[getBoundPadNum(id)]; }
s32 portBunker3IntroCam(f32 t, f32 T, coord3d *pos, coord3d *pos2, StandTile **stan, coord3d *at) {
    s32 *pads = s_icamPad, k;
    static s32 logged = -1;
    PadRecord *p;
    if (!V.on || !portBunker3GameOn()) return 0;
    if (pads[0] == -2) { pads[0] = portBunker3PadByName("B3_icam0"); pads[1] = portBunker3PadByName("B3_icam0b"); pads[2] = portBunker3PadByName("S3_start"); }
    k = b3vIntroShot(t, T);
    if (pads[k] < 0) return 0;
    p = padRecV(pads[k]);
    *pos = p->pos;
    pos2->x = pos->x + p->look.x; pos2->y = pos->y + p->look.y; pos2->z = pos->z + p->look.z;
    if (!p->stan && s_icamPad[2] >= 0) p = padRecV(s_icamPad[2]);   /* camera pad in the air without a tile: S3_start's (same basin) */
    if (p->stan) { *stan = p->stan; *at = p->pos; s_introRoom = p->stan->room; }   /* the camera tile is ours (stock intro pads have no B3 stan) */
    if (logged != k) { logged = k; printf("bunker3 v28: intro camera %s\n", k ? "B3_icam0b (tower grate)" : "B3_icam0 (Bond at the rope)"); }
    return 1;
}

/* ---- v28.5.1 security cameras (propobj.c CCTV hook): own storey only, blind during the intro ---- */
s32 portB3vCctvSees(PropRecord *cam, PropRecord *player, s32 stock) {
    f32 mountY, lookY;
    if (!vOn() || !cam || !cam->obj || !player) return stock;
    if (portBunker3CamHeights(((ObjectRecord *)cam->obj)->pad, &mountY, &lookY) < 0) return stock;
    return b3vCctvSees(mountY, lookY, player->pos.f[1] * V.inv, g_CameraMode != CAMERAMODE_FP, stock);
}

/* v28.2 Bond intro swirl: ROPE_LAND 56 on Bond's third-person body (bondview2.c CAMERAMODE_SWIRL start, after the
 * stock intro anim is set). The body chr's root motion (chr.c chrUpdateAnim) carries it from the rope to S3_start;
 * the player's prop follows the body during the swirl, so the spawn position / tile are put back when the swirl ends
 * (also on a skip mid-descent). Weapon hidden (the anim is unarmed). Stock intro when 56 is missing or Bond does not
 * face the tower. */
static struct { s32 on; coord3d pos; StandTile *stan; } s_rope;
s32 portB3vIntroHideWeapon(void) {
    return vOn() && B3V_ANIM_ROPE_LAND < PORT_ANIMEXT_ANIM_COUNT && portAnimExtAnim(B3V_ANIM_ROPE_LAND) != NULL;
}
s32 portB3vIntroBond(void) {
    Model *m; ModelAnimation *a; coord3d o; f32 sp[3], st[3], yaw, sy;
    s_rope.on = 0;
    if (!portB3vIntroHideWeapon() || !g_CurrentPlayer || !g_CurrentPlayer->prop || !(m = g_CurrentPlayer->bodyModel)) return 0;
    a = portAnimExtAnim(B3V_ANIM_ROPE_LAND);
    yaw = bondviewGetPlayerYawRadians();
    toBg(&g_CurrentPlayer->prop->pos, sp);
    if (!b3vRopeStart(sp, yaw, st, &sy)) { printf("bunker3 v28: intro: Bond faces %.2f rad, not the tower; stock intro anim\n", yaw); return 0; }
    s_rope.pos = g_CurrentPlayer->prop->pos; s_rope.stan = g_CurrentPlayer->prop->stan; s_rope.on = 1;
    modelSetAnimation(m, a, 0, 0.0f, 0.5f, 0.0f);
    portAnimExtStartLoop(m, a);   /* v28.3: 56 is a one-shot: no loop (the same call as every extra start) */
    modelSetAnimEndFrame(m, (f32)a->unk04);   /* >= last frame: no end frame, freezes on the last (stock idle_unarmed f0) */
    getsuboffset(m, &o);   /* height as the stock intro sets it; only x / z go to the rope */
    o.x = st[0] * V.s; o.z = st[2] * V.s;
    setsuboffset(m, &o);
    setsubroty(m, sy);
    printf("bunker3 v28: intro: rope landing (anim 56) from (%.1f, %.1f) to S3_start\n", st[0], st[2]);
    return 1;
}
void portB3vIntroBondEnd(void) {
    if (!s_rope.on) return;
    s_rope.on = 0;
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop) return;
    g_CurrentPlayer->prop->pos = s_rope.pos;
    g_CurrentPlayer->prop->stan = s_rope.stan;
}

/* ------------------------------------------------------------------ world fx draw */
#define FX_SCALE 4.0f
static Vtx s_fxv[2][(B3V_NFLAKES + B3V_NPUFFS + B3V_NSTEAM) * 4 + 32 + 8 * (B3V_BEAM_SEG + 1) * 4];   /* v28.4: + 8 torch cones (3 segments + lens glow); v28.5: + steam */
static s32 s_fxBuf;
static void fxQuad(Vtx *v, const f32 c[3], const f32 r[3], const f32 u[3], f32 sz, u8 g, u8 a) {
    static const s8 sx[4] = { -1, 1, 1, -1 }, sy[4] = { -1, -1, 1, 1 };
    for (s32 k = 0; k < 4; k++) {
        v[k].v.ob[0] = (s16)((c[0] + (sx[k] * r[0] + sy[k] * u[0]) * sz) * FX_SCALE);
        v[k].v.ob[1] = (s16)((c[1] + (sx[k] * r[1] + sy[k] * u[1]) * sz) * FX_SCALE);
        v[k].v.ob[2] = (s16)((c[2] + (sx[k] * r[2] + sy[k] * u[2]) * sz) * FX_SCALE);
        v[k].v.flag = 0; v[k].v.tc[0] = v[k].v.tc[1] = 0;
        v[k].v.cn[0] = v[k].v.cn[1] = v[k].v.cn[2] = g; v[k].v.cn[3] = a;
    }
}
static Gfx *fxFlush(Gfx *gdl, Vtx *v, s32 nq) {
    for (s32 q = 0; q < nq; q += 4) {
        s32 m = nq - q < 4 ? nq - q : 4;
        gSPVertex(gdl++, osVirtualToPhysical(&v[q * 4]), m * 4, 0);
        for (s32 k = 0; k < m; k++) gSP2Triangles(gdl++, k * 4, k * 4 + 1, k * 4 + 2, 0, k * 4, k * 4 + 2, k * 4 + 3, 0);
    }
    return gdl;
}
Gfx *portB3vWorldFxDraw(Gfx *gdl) {
    PropRecord *bp = bond();
    Mtxf *cm;
    f32 r[3], u[3], o[3], l;
    s32 room, nq = 0, i;
    Vtx *v;
    Mtx *m; f32 mf[4][4];
    if (!vOn() || !bp || !bp->stan) return gdl;
    room = bp->stan->room;
    if (!portBunker3RoomOrg(room, o)) return gdl;
    { coord3d *rp = getRoomPositionByIndex(room); o[0] = rp->x; o[1] = rp->y; o[2] = rp->z; }
    cm = camGetWorldToScreenMtxf();
    if (!cm) return gdl;
    r[0] = cm->m[0][0]; r[1] = cm->m[1][0]; r[2] = cm->m[2][0]; l = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]); if (l < 1e-6f) return gdl;
    for (i = 0; i < 3; i++) r[i] /= l;
    u[0] = cm->m[0][1]; u[1] = cm->m[1][1]; u[2] = cm->m[2][1]; l = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]); if (l < 1e-6f) return gdl;
    for (i = 0; i < 3; i++) u[i] /= l;
    s_fxBuf ^= 1; v = s_fxv[s_fxBuf];
    if (getROOMID_isRendered(b3vRoomOfKey("S3K")))
        for (i = 0; i < B3V_NFLAKES; i++) {
            const B3VFlake *f = &b3vFlakes()[i];
            f32 c[3] = { f->p[0] - o[0], f->p[1] - o[1], f->p[2] - o[2] };
            if (f->alive != 1 || fabsf(c[0]) > 8000.0f || fabsf(c[1]) > 8000.0f || fabsf(c[2]) > 8000.0f) continue;
            fxQuad(&v[nq * 4], c, r, u, 0.8f, 235, 200); nq++;   /* own simple flake: 3 cm, near white */
        }
    for (i = 0; i < B3V_NPUFFS; i++) {
        const B3VPuff *p = &b3vPuffs()[i];
        s32 a = b3vPuffAlpha(p);
        f32 c[3] = { p->p[0] - o[0], p->p[1] - o[1], p->p[2] - o[2] };
        if (!a || fabsf(c[0]) > 8000.0f || fabsf(c[1]) > 8000.0f || fabsf(c[2]) > 8000.0f) continue;
        fxQuad(&v[nq * 4], c, r, u, p->size, 220, (u8)a); nq++;
    }
    for (i = 0; i < B3V_NSTEAM; i++) {   /* v28.5: kessel exhaust steam (vertex colour, translucent, camera facing) */
        const B3VPuff *p = &b3vSteam()[i];
        s32 a = b3vSteamAlpha(p);
        f32 c[3] = { p->p[0] - o[0], p->p[1] - o[1], p->p[2] - o[2] };
        if (!a || fabsf(c[0]) > 8000.0f || fabsf(c[1]) > 8000.0f || fabsf(c[2]) > 8000.0f) continue;
        fxQuad(&v[nq * 4], c, r, u, p->size, 232, (u8)a); nq++;
    }
    {   /* the D2c fan wheel: 4 dark blades on the collar (vertex colour only) */
        const B3VFan *F = b3vFan();
        s32 fr = b3vRoomOfKey(F->room), br = b3vRoomOfKey(F->below);
        if ((fr > 0 && getROOMID_isRendered(fr)) || (br > 0 && getROOMID_isRendered(br))) {
            for (s32 b = 0; b < 4 && nq < (s32)(sizeof s_fxv[0] / sizeof(Vtx)) / 4; b++) {
                f32 a = V.fanAng + b * 1.5707963f, ca = cosf(a), sa = sinf(a);
                f32 c[3] = { F->c[0] - o[0] + ca * F->radius * 0.5f, F->c[1] - o[1], F->c[2] - o[2] + sa * F->radius * 0.5f };
                f32 ra[3] = { ca, 0, sa }, ua[3] = { -sa * 0.3f, 0, ca * 0.3f };   /* flat blade, 30 % wide */
                fxQuad(&v[nq * 4], c, ra, ua, F->radius * 0.5f, 40, 255); nq++;
            }
        }
    }
    {   /* v28.4: the torch cone of FLASHLIGHT_UP 70 (portAnimExtLightRay, port_b3v28_v84.c): vertex colour only, translucent,
         * turned to the camera about the beam axis, plus a camera-facing lens glow; warm white like the stock lamps */
        extern s32 portB3vV84Light(s32 i, f32 o[3], f32 d[3], f32 *len);
        extern s32 portB3vV84LightMax(void);
        coord3d *cp = bondviewGetCurrentPlayersPosition();
        const s32 cap = (s32)(sizeof s_fxv[0] / sizeof(Vtx)) / 4;
        f32 cam[3];
        if (cp) { cam[0] = cp->x * V.inv; cam[1] = cp->y * V.inv; cam[2] = cp->z * V.inv; }
        for (i = 0; cp && i < portB3vV84LightMax(); i++) {
            f32 lo[3], ld[3], len; B3VBeamQuad bq[B3V_BEAM_SEG]; s32 n, ga;
            if (!portB3vV84Light(i, lo, ld, &len) || nq + B3V_BEAM_SEG + 1 > cap) continue;
            n = b3vBeamQuads(lo, ld, len, cam, bq);
            for (s32 q = 0; q < n; q++, nq++)
                for (s32 k = 0; k < 4; k++) {
                    Vtx *w = &v[nq * 4 + k];
                    for (s32 a = 0; a < 3; a++) w->v.ob[a] = (s16)((bq[q].p[k][a] - o[a]) * FX_SCALE);
                    w->v.flag = 0; w->v.tc[0] = w->v.tc[1] = 0;
                    w->v.cn[0] = 255; w->v.cn[1] = 244; w->v.cn[2] = 205; w->v.cn[3] = bq[q].a[k];
                }
            ga = b3vBeamGlowAlpha(lo, ld, cam);
            if (ga > 0) {
                f32 c[3] = { lo[0] - o[0], lo[1] - o[1], lo[2] - o[2] };
                if (fabsf(c[0]) < 8000.0f && fabsf(c[1]) < 8000.0f && fabsf(c[2]) < 8000.0f) {
                    fxQuad(&v[nq * 4], c, r, u, 2.2f, 250, (u8)(ga > 255 ? 255 : ga));
                    for (s32 k = 0; k < 4; k++) v[nq * 4 + k].v.cn[2] = 210;   /* warm */
                    nq++;
                }
            }
        }
    }
    if (!nq) return gdl;
    m = dynAllocateMatrix();
    if (!m) return gdl;
    memset(mf, 0, sizeof mf);
    mf[0][0] = mf[1][1] = mf[2][2] = 1.0f / FX_SCALE; mf[3][3] = 1.0f;
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4])m);
    gdl = applyRoomMatrixToDisplayList(gdl, room);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_TEXTURE_GEN | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(gdl++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);
    gdl = fxFlush(gdl, v, nq);
    gDPPipeSync(gdl++);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    gSPPopMatrix(gdl++, G_MTX_MODELVIEW);
    return gdl;
}

/* ------------------------------------------------------------------ setup */
void portB3vSetup(void) {
    s32 bad;
    memset(&V, 0, sizeof V);
    memset(s_boltObj, 0, sizeof s_boltObj); s_grateOpen = 0;
    { extern void portB3vHooksReset(void); portB3vHooksReset(); }   /* v28.1 door openers */
    { extern void portB3vV84Reset(void); portB3vV84Reset(); }     /* v28.4 seams (inert outside Bunker 3 single player) */
    s_introRoom = -1; s_icamPad[0] = s_icamPad[1] = s_icamPad[2] = -2;
    b3vLockerExReset(&s_lk); s_lkTile = NULL;
    memset(&s_th, 0, sizeof s_th);
    memset(&s_rope, 0, sizeof s_rope);
    if (!portBunker3GameOn() || getPlayerCount() != 1) return;
    V.s = get_room_data_float2(); V.inv = 1.0f / V.s;
    bad = b3vInit(portBunker3RoomByKey);
    printf("bunker3 v28: footsteps: %d of %d embedded lines (anim-footsteps 56f8b52)\n", b3vStepTableParse(kB3vStepsTxt), B3V_STEPS_LINES);
    {   /* optional override next to the exe (same format) */
        static char buf[8192];
        FILE *f = fopen("b3_footsteps.txt", "rb");
        if (f) { size_t n = fread(buf, 1, sizeof buf - 1, f); fclose(f); buf[n] = 0; printf("bunker3 v28: footsteps: %d lines from b3_footsteps.txt\n", b3vStepTableParse(buf)); }
    }
    b3vSnowReset(0x5EB3u);
    V.env = -1; V.on = 1; s_s3kOk = -1;
    memset(s_rl, 0, sizeof s_rl);
    printf("bunker3 v28: hooks on (%d room keys unresolved, scale %.4f, meta %.4f), %d lamps, %d bolts in the table\n", bad, V.s, b3vMetaScale(), b3vLampCount(), b3vBoltCount());
}

