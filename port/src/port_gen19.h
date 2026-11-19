/* port_gen19.h - Control room 19 generator set (designer draft, see
 * /workspace/ge/control/generator19/INTEGRATION_GENERATOR19.md). */
#ifndef PORT_GEN19_H
#define PORT_GEN19_H
#include <ultra64.h>
/* bg.c bgLoadRoomPrimaryGdl, right after portTrainRoomGdl(): returns the new size */
s32 portGen19RoomGdl(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded);
/* bg.c both gSPSegment(SPSEGMENT_BG_VTX) sites, chained inside portControlVtxSeg() */
void *portGen19VtxSeg(s32 room, void *vtx);
/* lv.c, next to portControlTick(): pose clock, impacts, sound */
void portGen19Tick(void);
/* lightfixture.c / roc_hooks.c portRoomCacheRoomFreed(): a room's vertices were edited */
void portGen19RoomEdited(s32 room);
/* lv.c stage load (optional: the hooks also notice a new stage themselves) */
void portGen19LevelReset(void);
#endif
