/* Facility Finale package 4: runtime geometry (stock ROM textures through texSelect, nothing copied, no ROM data).
 *   - the conveyor connection (Rudi 26.11.2026: "verbinde bitte das foerderband miteinander"): the E-W belt of
 *     room 67 runs on east past its end roller and turns south into the N-S belt of room 66 - one belt from the
 *     tank hall into the conveyor tunnel (room 70). Belt surface 677, frame / rails 915, like the stock belts.
 *   - the roller shutter over the conveyor tunnel mouth (portal 97, room 66 <-> 70): stock prop 70 is a monitor,
 *     not a door, so "Rolltor 70" is drawn here; it rolls up only when Bond opens it (unlocked by package 4).
 *   - the decoder-door slab blown out of the 61 / 68 frame (flies onto the catwalk and stays there).
 * None of it has collision: package 4 keeps Bond out of the belt footprint and out of the closed tunnel mouth. */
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
void facend_p4geo_set_shutter(s32 drawn, f32 open01);      /* drawn: armed finale; open01 0 closed .. 1 rolled up */
/* the door slab: on = drawn; centre (auth), its half width / half height (auth), yaw = atan2 of the wall normal,
 * tilt 0 upright .. pi/2 flat; roomDraw = runtime room whose pre-draw draws it */
void facend_p4geo_slab(s32 on, f32 x, f32 y, f32 z, f32 halfW, f32 halfH, f32 yaw, f32 tilt, f32 spin, s32 roomDraw);
Gfx *facend_p4geo_draw(Gfx *gdl, s32 room);                /* from portArkRoomPreDraw (port_ark_fin_hatch.c) */
s32  facend_p4geo_draws(s32 what);                         /* frames drawn: 0 belt, 1 shutter, 2 slab */
s32  facend_p4geo_belt_on(void);                           /* the belt connection is drawn in this level */
/* 1 if the auth point (x, z) at foot height y lies in the belt footprint (+ margin); out = nearest point outside */
s32  facend_p4geo_belt_block(f32 x, f32 y, f32 z, f32 margin, f32 *ox, f32 *oz);
#endif
