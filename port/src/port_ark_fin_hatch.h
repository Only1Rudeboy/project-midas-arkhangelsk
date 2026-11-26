/* Facility Finale package 1.2: the room-60 floor vent hatch and its shaft opening (runtime geometry, no ROM data).
 * Kept in its own module so the prop / 3D design work can replace the look without touching the state machine. */
#ifndef PORT_ARK_FIN_HATCH_H
#define PORT_ARK_FIN_HATCH_H
#include <ultra64.h>

#define FACEND_HATCH_HALF      10.0f   /* auth: opening 20 x 20 (~0.86 m, 100 auth ~ 4.3 m) */
#define FACEND_HATCH_FRAME      1.6f   /* auth: frame width around the opening */
#define FACEND_HATCH_DEPTH     46.0f   /* auth: visible shaft depth (~2 m) before it turns into the duct */
#define FACEND_HATCH_OPEN_TICKS  42    /* the lid swings open in 0.7 s */
#define FACEND_HATCH_OPEN_DEG  104.0f  /* and rests leaning back past vertical (stays open) */

void facend_hatch_reset(void);                 /* closed, nothing cached (every level load / ark_finale) */
void facend_hatch_arm(void);                   /* ark_finale: the hatch is drawn (closed) */
void facend_hatch_open(const char *why);       /* starts the swing; it stays open for good */
void facend_hatch_tick(s32 dt);
s32  facend_hatch_armed(void);
s32  facend_hatch_state(void);                 /* 0 closed, 1 opening, 2 open */
f32  facend_hatch_angle(void);                 /* degrees */
s32  facend_hatch_centre(f32 *x, f32 *floorY, f32 *z);   /* auth; 0 until the floor was found */
s32  facend_hatch_draws(void);                 /* frames drawn (diagnostics) */
#endif
