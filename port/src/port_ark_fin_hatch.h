/* Facility Finale package 1.2: the room-60 floor vent hatch and its shaft opening (runtime geometry, no ROM data).
 * Kept in its own module so the prop / 3D design work can replace the look without touching the state machine. */
#ifndef PORT_ARK_FIN_HATCH_H
#define PORT_ARK_FIN_HATCH_H
#include <ultra64.h>

/* The opening replaces exactly the middle film tile of room 60 (FINALE_SPEC 1.1): room 60's corridor is
 * 320 fac wide (z -2147 .. -1827), three tiles of 106.667 fac = 20.656 auth; the hatch centre (10673, -1987)
 * is the middle tile's centre. */
#define FACEND_HATCH_TILE      20.6564f   /* auth: one film tile (= FACEND_FLOOR tile of room 60) */
#define FACEND_HATCH_HALF      (FACEND_HATCH_TILE * 0.5f)   /* auth: the opening = the tile, flush with its grout */
#define FACEND_HATCH_DEPTH     30.37f     /* auth: shaft depth = Alec's clip origin (1300 raw) */
/* the lid moves like the Dam -> Facility plate (port_ark_rt.c HS_*): lift, slide aside, settle; it stays open */
#define FACEND_HATCH_LIFT_TICKS    15     /* 0.25 s */
#define FACEND_HATCH_LIFT          5.0f   /* auth */
#define FACEND_HATCH_SLIDE_TICKS   34     /* 0.57 s: east by one tile, onto the next film tile */
#define FACEND_HATCH_SETTLE_TICKS   8
#define FACEND_HATCH_OPEN_TICKS    (FACEND_HATCH_LIFT_TICKS + FACEND_HATCH_SLIDE_TICKS + FACEND_HATCH_SETTLE_TICKS)

void facend_hatch_reset(void);                 /* closed, nothing cached (every level load / ark_finale) */
void facend_hatch_arm(void);                   /* ark_finale: the hatch is drawn (closed) */
void facend_hatch_open(const char *why);       /* starts lift / slide / settle; it stays open for good */
void facend_hatch_tick(s32 dt);
s32  facend_hatch_armed(void);
s32  facend_hatch_state(void);                 /* 0 closed, 1 opening, 2 open */
f32  facend_hatch_open_frac(void);             /* 0 closed .. 1 lid resting on the east tile (lift 0-0.26, slide -0.86, settle -1) */
f32  facend_hatch_slide(void);                 /* 0..1 of the sideways slide (the opening is clear at 1) */
s32  facend_hatch_centre(f32 *x, f32 *floorY, f32 *z);   /* auth; 0 until the floor was found */
s32  facend_hatch_draws(void);                 /* frames drawn (diagnostics) */
#endif
