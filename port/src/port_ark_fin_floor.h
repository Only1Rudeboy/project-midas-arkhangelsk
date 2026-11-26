/* Facility Finale package 1.1: upper level floor (rooms 50..62) runtime retexture. See port_ark_fin_floor.c. */
#ifndef PORT_ARK_FIN_FLOOR_H
#define PORT_ARK_FIN_FLOOR_H
#include <ultra64.h>
s32 facend_floor_room_gdl(s32 room, u8 *dl, s32 len);   /* from portArkRoomGdl, before texLoadFromGdl */
s32 facend_floor_stats(s32 *rooms, s32 *batches, s32 *verts);
#endif
