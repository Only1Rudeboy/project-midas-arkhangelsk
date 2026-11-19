#ifndef PORT_CONTROLPATCH_H
#define PORT_CONTROLPATCH_H
#include <ultra64.h>
/* control_v1 is deliberately independent of the Train patch and its switches. */
void portControlLevelBegin(s32 levelid, void *stanfile);
void portControlBgReady(void);
void portControlSetup(void);
s32 portControlMemaExtra(s32 stage);
/* 0 = stock path; 1 = supplied buffer; -1 = insufficient room allocation. */
s32 portControlRoomData(s32 room, s32 kind, u8 *dst, s32 len, s32 *size);
/* control_v4: console "control_wachstube" (queued; run on the game thread).
 * 1 = queued (Control live, Bond exists), 0 = not in Control. */
s32 portControlConCmd(const char *cmd, const char *arg);
void portControlTick(void);
/* control_v8: bullet hit BG (chrprop.c); room 93 control panel. */
void portControlBgHit(struct coord3d *pos, s32 texnum, s32 room);
/* control_v10: called from the autogun sight test (propobj.c). Returns stockLos
 * unchanged for every gun except Control's room-93 roof gun once it is active;
 * for that one it adds a 3D sight line (BG ray + object/door blocking). */
struct ObjectRecord; struct PropRecord;
s32 portControlGunSight(struct ObjectRecord *obj, struct PropRecord *gunprop, struct PropRecord *player, s32 yawOk, s32 stockLos);
/* control_v11: after the stock shot line (propobj.c autogun fire). For the same
 * roof gun only, replaces the floor-walk end point by the end of a 3D bullet
 * line from the gun's pivot along its aim; every other gun: untouched. */
struct coord3d; struct StandTile;
void portControlGunShot(struct ObjectRecord *obj, struct PropRecord *gunprop, struct coord3d *muzzle, struct coord3d *dir, struct coord3d *end, struct StandTile **hitTile);
/* control_v12: destroyed roof gun hangs crooked on its carriage. Called from
 * the autogun render (propobj.c) right after the yaw node matrix (mtxs[1]) is
 * built, before scale/camera: tilts that node about its own joint for Control's
 * room-93 roof gun once destroyed; every other gun: untouched. */
void portControlGunTilt(struct ObjectRecord *obj, void *yawNode);   /* yawNode: Mtxf * (anonymous union typedef, no tag to forward-declare) */
/* control_v12: barrel range. Called from the autogun tick (propobj.c) right
 * after the stock turn (yaw/pitch speed applied): clamps the Control roof
 * gun's pitch to the proven per-yaw limit; every other gun: untouched. */
void portControlGunAim(struct ObjectRecord *obj);
#endif
