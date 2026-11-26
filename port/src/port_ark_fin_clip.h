/* Facility Finale GM-9: the "clip drive" for the box-authored in-place clips (port_anim_r65_stair_fall.c,
 * port_anim_r65_rail_fall.c, port_anim_p3_glass_jump.c). Each clip plays in place (its root X / Z / yaw are 0);
 * its pelvis X / Z per clip frame is a path table (raw mm, clip space: x = his left, z = forward), and its root Y
 * is the pelvis above the floor he started on. Every tick after the action tick facend_clip_stamp puts the chr on
 * anchor + R(heading) * path(frame) (one source of translation: no double move), keeps his rendered ground on the
 * start floor (render pelvis = start floor + clip root Y) and his collision / room ground on the real floor under
 * the pelvis (so chrDetectRooms keeps him in the rooms he is in, never an empty box). Runtime only. */
#ifndef PORT_ARK_FIN_CLIP_H
#define PORT_ARK_FIN_CLIP_H
#include <ultra64.h>
struct ChrRecord;
struct ModelAnimation;

typedef struct FacendClip {
    struct ChrRecord *c; s16 num; s32 on, ended, stamps;
    struct ModelAnimation *anim; const short (*path)[3]; s32 n;
    f32 ax, az, th;             /* anchor (auth, clip origin) and heading (setsubroty) */
    f32 floorW;                 /* the start floor (world y) */
    f32 offX, offZ, blendF;     /* his real start minus the anchor (auth), blended out over blendF clip frames */
    f32 frame, x, y, z;         /* last stamp: clip frame, pelvis (auth) */
} FacendClip;

/* starts the clip on c. asAnimAction: 1 = ACT_ANIM (a live chr: the AI / action ticks leave it alone, the last frame
 * holds), 0 = keep his action (a dying chr: ACT_DIE plays on under our clip). merge: modelSetAnimation merge ticks. */
s32  facend_clip_begin(FacendClip *d, struct ChrRecord *c, struct ModelAnimation *anim, const short (*path)[3], s32 n,
                       f32 ax, f32 az, f32 th, f32 floorAuth, f32 speed, f32 merge, s32 asAnimAction, f32 blendF);
void facend_clip_stamp(FacendClip *d);                 /* every tick after the action tick */
s32  facend_clip_live(const FacendClip *d);            /* the chr is still the one the clip started on */
f32  facend_clip_end_frame(const FacendClip *d);
void facend_clip_point(const FacendClip *d, f32 frame, f32 *x, f32 *yAboveStart, f32 *z);   /* path at a frame, auth */
void facend_clip_release(FacendClip *d, f32 floorAuth);   /* back to the engine: ground = that floor, now */
#endif
