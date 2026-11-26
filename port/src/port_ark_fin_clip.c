/* Facility Finale GM-9: the clip drive (see port_ark_fin_clip.h). Runtime only; the ROM is untouched. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern float sinf(float);
extern float cosf(float);
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/chr.h"
#include "game/stan.h"
#include "game/model.h"
#include "port_animext.h"
#include "port_animloop.h"
#include "port_ark_fin_clip.h"

extern f32 get_room_data_float2(void);
extern f32 g_GlobalTimerDelta;
extern void chrDetectRooms(ChrRecord *self);
extern void modelSetAnimation(Model *model, ModelAnimation *anim, s32 flip, f32 start, f32 speed, f32 merge);
extern void setsubroty(Model *model, f32 angle);
extern void setsuboffset(Model *model, coord3d *offset);
extern f32 modelGetAnimFrame(Model *model);
extern void chrStopFiring(ChrRecord *self);

static f32 sc(void) { f32 s = get_room_data_float2(); return s > 0.0001f ? s : 1.0f; }
static f32 unitOf(ChrRecord *c) { f32 u = c && c->model ? c->model->scale * c->model->anim_translation_scale : 0.0f; return u > 0.0f ? u : 0.1f; }
static f32 smooth01(f32 t) { if (t <= 0.0f) return 0.0f; if (t >= 1.0f) return 1.0f; return t * t * (3.0f - 2.0f * t); }

s32 facend_clip_live(const FacendClip *d)
{
    return d && d->on && d->c && d->c->chrnum == d->num && d->c->prop && d->c->model;
}
f32 facend_clip_end_frame(const FacendClip *d) { return d && d->n > 0 ? (f32)(d->n - 1) : 0.0f; }

/* the path at a (fractional) clip frame: auth XZ around the anchor, Y above the start floor (auth) */
void facend_clip_point(const FacendClip *d, f32 frame, f32 *x, f32 *y, f32 *z)
{
    s32 i0; f32 t, px, py, pz, k, cs, sn, w;
    if (frame < 0.0f) frame = 0.0f;
    if (frame > (f32)(d->n - 1)) frame = (f32)(d->n - 1);
    i0 = (s32)frame; if (i0 > d->n - 2) i0 = d->n - 2; if (i0 < 0) i0 = 0;
    t = frame - (f32)i0; if (d->n < 2) t = 0.0f;
    px = d->path[i0][0] + (d->path[i0 + (d->n > 1)][0] - d->path[i0][0]) * t;
    py = d->path[i0][1] + (d->path[i0 + (d->n > 1)][1] - d->path[i0][1]) * t;
    pz = d->path[i0][2] + (d->path[i0 + (d->n > 1)][2] - d->path[i0][2]) * t;
    k = unitOf(d->c) / sc();                 /* auth per raw mm (the clip's own root-Y unit: no X/Z vs Y mismatch) */
    cs = cosf(d->th); sn = sinf(d->th);
    w = 1.0f - smooth01(frame / (d->blendF > 0.5f ? d->blendF : 0.5f));
    if (x) *x = d->ax + (px * cs + pz * sn) * k + d->offX * w;
    if (z) *z = d->az + (-px * sn + pz * cs) * k + d->offZ * w;
    if (y) *y = py * k;
}

s32 facend_clip_begin(FacendClip *d, ChrRecord *c, ModelAnimation *anim, const short (*path)[3], s32 n,
                      f32 ax, f32 az, f32 th, f32 floorAuth, f32 speed, f32 merge, s32 asAnimAction, f32 blendF)
{
    f32 s = sc();
    memset(d, 0, sizeof *d);
    if (!c || !c->prop || !c->model || !anim || !path || n < 2) return 0;
    d->c = c; d->num = c->chrnum; d->anim = anim; d->path = path; d->n = n;
    d->ax = ax; d->az = az; d->th = th; d->floorW = floorAuth * s; d->blendF = blendF;
    d->offX = c->prop->pos.x / s - ax; d->offZ = c->prop->pos.z / s - az;
    if (asAnimAction) {
        chrStopFiring(c);
        modelSetAnimation(c->model, anim, 0, 0.0f, speed, merge);
        portAnimExtStartLoop(c->model, anim);
        c->chrflags &= ~CHRFLAG_02000000;
        c->actiontype = ACT_ANIM;
        c->act_anim.unk02c = 0; c->act_anim.holdLastFrame = 1; c->act_anim.playSfx = 0; c->act_anim.idleOnEnd = 0; c->act_anim.noTranslate = 0;   /* through chrUpdateAnim: the ground callback, rooms */
        c->sleep = 0;
    } else {
        modelSetAnimation(c->model, anim, 0, 0.0f, speed, merge);
        portAnimExtStartLoop(c->model, anim);
    }
    setsubroty(c->model, th);
    d->on = 1;
    printf("ark: facend: clip: chr 0x%x on %d frames, anchor %.1f %.1f heading %.2f floor %.2f, start off %.1f %.1f (auth/mm %.5f)\n",
           (u32)(u16)c->chrnum, n, ax, az, th, floorAuth, d->offX, d->offZ, unitOf(c) / s);
    facend_clip_stamp(d);
    return 1;
}

void facend_clip_stamp(FacendClip *d)
{
    ChrRecord *c;
    f32 s = sc(), f, x, y, z, fy = 0.0f, dt;
    coord3d p, q;
    StandTile *t;
    if (!facend_clip_live(d)) return;
    c = d->c;
    if (c->model->anim == d->anim) {
        f = modelGetAnimFrame(c->model) + 0.5f;   /* the next action tick advances the clip half a frame */
        if (f > (f32)(d->n - 1)) { f = (f32)(d->n - 1); d->ended = 1; }
    } else { f = (f32)(d->n - 1); d->ended = 1; }   /* the clip was replaced (dead / corpse logic): hold the end */
    facend_clip_point(d, f, &x, &y, &z);
    d->frame = f; d->x = x; d->z = z; d->y = d->floorW / s + y;
    p.x = x * s; p.y = d->floorW + y * s; p.z = z * s;
    /* the real floor under the pelvis: stand tile + collision / room ground */
    q.x = p.x; q.y = p.y + 6.0f * s; q.z = p.z;
    t = stanFindTileBelowPos(&q, NULL, &fy);
    if (t) { c->prop->stan = t; c->ground = fy; }
    else if (c->ground > p.y - 10.0f) c->ground = p.y - 40.0f;
    c->prop->pos = p;
    /* rendered ground = the start floor: the next callback (sub_GAME_7F01FC10) sees manground > ground and takes
     * one gravity step from fallspeed 0 (-0.1389 dt^2); start it that much higher so the step lands on the floor */
    dt = g_GlobalTimerDelta > 0.0f ? g_GlobalTimerDelta : 1.0f;
    c->chrflags &= ~CHRFLAG_INIT;
    c->fallspeed.x = c->fallspeed.y = c->fallspeed.z = 0.0f;
    c->manground = d->floorW + 0.1388889f * dt * dt;
    c->sumground = c->manground / 0.1f;
    if (c->actiontype == ACT_DIE) { c->act_die.timeextra = 0.0f; c->act_die.extraspeed.x = c->act_die.extraspeed.y = c->act_die.extraspeed.z = 0.0f; }
    setsuboffset(c->model, &p);
    setsubroty(c->model, d->th);
    chrDetectRooms(c);
    d->stamps++;
}

void facend_clip_release(FacendClip *d, f32 floorAuth)
{
    ChrRecord *c;
    if (!facend_clip_live(d)) { if (d) d->on = 0; return; }
    c = d->c;
    c->ground = floorAuth * sc();
    c->manground = c->ground; c->sumground = c->ground / 0.1f;
    c->fallspeed.x = c->fallspeed.y = c->fallspeed.z = 0.0f;
    c->chrflags |= CHRFLAG_INIT;
    d->on = 0;
}
