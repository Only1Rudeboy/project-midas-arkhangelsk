/* Facility Finale package 4: runtime geometry (stock ROM textures through texSelect, nothing copied, no ROM data).
 *   - the conveyor (Rudi 26.11.2026 "verbinde bitte das foerderband miteinander"; GM-23 27.11.2026 t907u "von
 *     grund auf neu ... wie aus einem Guss"): the stock belt pieces of rooms 66 / 67 are cut out of the room DLs at
 *     load (RAM only) and one conveyor is drawn instead - out of the niche of room 67, a 90-degree curve, an incline
 *     and the N-S run to the open tunnel mouth, where it hands over to the tunnel's belt (ARK_R_F70CAP), one profile, one belt (677) and steel (915) throughout, legs
 *     on the floor, drums at both ends; the belt scrolls while the 5.9 conveyor runs.
 *   - GM-23 (Rudi t923u / t924u): NO roller shutter over the conveyor tunnel mouth any more (portal 97, room
 *     66 <-> 70) - the belt runs out through the open passage, like the film; the tunnel's stock Runway door stays.
 *   - the decoder-door slab blown out of the 61 / 68 frame (flies onto the catwalk and stays there).
 * The new pieces have no collision of their own: the niche run and the N-S run keep the stock collision (same
 * footprint, same belt height), package 4 keeps Bond out of the curve / incline footprint. */
#ifndef PORT_ARK_FIN_P4GEO_H
#define PORT_ARK_FIN_P4GEO_H
#include <ultra64.h>

/* stock -> auth (the Facility placement of port_ark_setup.c) */
#define FACEND_P4G_AX(sx) ((f32)(ARK_AX + ARK_FA * ((sx) - ARK_FSX)))
#define FACEND_P4G_AZ(sz) ((f32)(ARK_AZ + ARK_FA * ((sz) - ARK_FSZ)))
#define FACEND_P4G_AY(sy) ((f32)(ARK_FY + ARK_FA * (sy)))

/* the tunnel mouth (portal 97): stock x 8141 .. 8301, y -497 .. -272, z -6234 */
#define FACEND_P4G_MOUTH_X0   8141.0f
#define FACEND_P4G_MOUTH_X1   8301.0f
#define FACEND_P4G_MOUTH_Z    (-6234.0f)

void facend_p4geo_reset(void);
/* the door slab: on = drawn; centre (auth), its half width / half height (auth), yaw = atan2 of the wall normal,
 * tilt 0 upright .. pi/2 flat; roomDraw = runtime room whose pre-draw draws it */
void facend_p4geo_slab(s32 on, f32 x, f32 y, f32 z, f32 halfW, f32 halfH, f32 yaw, f32 tilt, f32 spin, s32 roomDraw);
Gfx *facend_p4geo_draw(Gfx *gdl, s32 room);                /* from portArkRoomPreDraw (port_ark_fin_hatch.c) */
s32  facend_p4geo_draws(s32 what);                         /* frames drawn: 0 belt, 1 (the old shutter: always 0), 2 slab */
s32  facend_p4geo_belt_on(void);                           /* the belt connection is drawn in this level */
/* 1 if the auth point (x, z) at foot height y lies in the belt footprint (+ margin); out = nearest point outside */
s32  facend_p4geo_belt_block(f32 x, f32 y, f32 z, f32 margin, f32 *ox, f32 *oz);
/* GM-23: bg.c room DL load (portArkRoomGdl): cut the stock belt triangles out of rooms 66 / 67; returns len */
s32  facend_p4geo_room_gdl(s32 room, u8 *dl, s32 len);
void facend_p4geo_belt_run(s32 on, s32 dt);                 /* the 5.9 escape tick: on = the belt runs */
void facend_p4geo_test_view(s32 on, s32 run);               /* arkcheck finbelt: belt motion override (on = 0 off) */
typedef struct FacendP4GeoInfo {
    s32 on, masked[2], found[2], loads[2], quads[2], drawsR[2], quadMax, over, draws, running, runTicks;
    f32 phase, travel, pathLen;                             /* stock units */
} FacendP4GeoInfo;                                          /* [0] room 66, [1] room 67 */
void facend_p4geo_info(FacendP4GeoInfo *o);
/* GM-26 (t936u): the walkable belt - surface under (x, z) auth, the nearest centre-strip point, Bond's floor hook */
s32 facend_p4geo_belt_surface(f32 x, f32 z, f32 *y, f32 *u);
s32 facend_p4geo_belt_nearest(f32 x, f32 z, f32 reach, f32 inset, f32 *ox, f32 *oy, f32 *oz);
s32 facend_p4geo_belt_floor_ticks(void);
s32 facend_p4geo_belt_point(f32 u, f32 *x, f32 *y, f32 *z);   /* GM-26 tests */
f32 facend_p4geo_belt_len(s32 part);   /* 0 niche end, 1 curve end, 2 incline foot, 3 the whole belt (stock units) */
#endif
