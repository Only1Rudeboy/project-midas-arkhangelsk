/* Facility Finale GM-20 (FINALE_SPEC 5.9): the film escape after the hostage beat. Runtime only; the stock setup and
 * the ROM are untouched (own runtime geometry with the stock ROM texture 915 through texSelect, nothing copied).
 *   - the gas-tank cart: a pushable trolley with six gas cylinders in the tank hall (room 66), on the way to the
 *     conveyor. Solid for Bond from ark_finale on; from Alec's shot / "cease fire" on Bond pushes it by walking into
 *     it (or grabs / lets go with B and moves it both ways). It only rolls on the hall floor (never onto the belt,
 *     a tank, the platform or through a wall); a blocked cart pushes Bond aside, so nobody gets stuck on it. Real
 *     cover: a guard round whose line to Bond crosses the cart (Bond close behind it) is stopped by the cart
 *     (chraction.c, the guard -> Bond hit roll), with sparks / ricochets on the cylinders.
 *   - the conveyor controls: a wall panel right of the conveyor mouth (hall side) with a big red button, B to press.
 *     Dead until the exits unlock (Alec's shot). Pressed (GM-23: no roller shutter any more): the belt runs out through
 *     the open mouth toward the runway, the tunnel door at the far end opens (locked with the exits until then), the hall soldiers look round at the noise for
 *     FACEND_ESC_DISTRACT ticks (no fire), then Ourumov sends them after Bond and they open up again.
 *   - the belt ride: Bond hops onto the running belt when he walks into its side (or presses B next to it); the
 *     belt carries him south through the mouth and the tunnel (he still turns, aims and fires freely) and drops him
 *     onto the runway at its end.
 *   - the runway: once Bond is on the Runway (by the belt or the doors 57 / 58), fresh soldiers come running out of
 *     the Facility exits (past the doors 57 / 58 and out of the hut doors) and hunt him, topped up continuously
 *     within the chr slot limits; the planted bomb's remaining time (facend_bomb_timer, 3:00 after the plunger)
 *     shows as the stock HUD countdown; at 00:00 the Facility goes up (the bomb's own chain, blasts out of the
 *     Facility exits for Bond on the runway, explosions round Bond) - Bond dies, the mission is failed. */
#ifndef PORT_ARK_FIN_ESC_H
#define PORT_ARK_FIN_ESC_H
#include <ultra64.h>
struct ChrRecord;

/* auth units (the Facility placement of port_ark_setup.c) */
#define FACEND_ESC_CART_X        1885.0f    /* cart start: hall (room 66), clear of the tanks, the platform and the storm */
#define FACEND_ESC_CART_Z        (-1190.0f)
#define FACEND_ESC_CART_HX       20.6f      /* half length (x, the push axis) - GM-24: the film roll-cage cart, handles included */
#define FACEND_ESC_CART_HZ       10.3f      /* half width (the cage's side bars) */
#define FACEND_ESC_CART_H        46.5f      /* GM-24: cage top above the floor - man-high, Bond (eye 38.5) fully behind it */
#define FACEND_ESC_BOND_R        8.0f       /* Bond's radius against the cart */
#define FACEND_ESC_CART_STEP     2.6f       /* auth per tick at most (a heavy cart) */
#define FACEND_ESC_COVER_R       42.0f      /* Bond within this of the cart counts as behind it */
#define FACEND_ESC_BTN_X         1600.0f    /* the panel: right of the conveyor mouth */
#define FACEND_ESC_BTN_Z         (-1257.0f)   /* a free-standing control pedestal in front of the south wall */
#define FACEND_ESC_BTN_REACH     36.0f
#define FACEND_ESC_BELT_X        1565.7f    /* belt axis (stock x 8221) */
#define FACEND_ESC_BELT_HW       12.4f      /* half width of the surface */
#define FACEND_ESC_BELT_Z0       (-1056.0f) /* the hall part starts south of the stock end roller */
#define FACEND_ESC_BELT_END      (-1468.0f) /* the belt ends: the drop onto the runway */
#define FACEND_ESC_BELT_SPEED    80.0f      /* auth per second */
#define FACEND_ESC_ROLL_SPEED    1.2f       /* GM-25 (t920u): auth per tick, the cart rolling by itself after B */
#define FACEND_ESC_ROLL_END_X    (FACEND_ESC_BELT_X + FACEND_ESC_BELT_HW + 6.0f + FACEND_ESC_CART_HX + 2.0f)   /* it stops just short of the belt */
#define FACEND_ESC_DISTRACT      180        /* ticks: the soldiers look round at the conveyor mouth */
#define FACEND_ESC_PURSUE_MAX    6          /* live pursuers at most */
#define FACEND_ESC_PURSUE_GAP    150        /* ticks between two fresh pursuers (after the first burst) */
#define FACEND_ESC_FREE_SLOTS    6          /* chr slots always left free */

void facend_esc_reset(void);
void facend_esc_tick(s32 dt);                         /* every finale tick (phase != IDLE) */
s32  facend_esc_owns_use(void);                       /* 1 = this B press is the panel's / the cart's (the cart skips it) */
s32  facend_esc_cover_blocks(struct ChrRecord *shooter);   /* chraction.c: 1 = the cart stops this round */
s32  facend_esc_cover_ray(f32 sx, f32 sz);            /* the cover geometry for a shooter at (sx, sz) auth (tests) */
Gfx *facend_esc_draw(Gfx *gdl, s32 room);             /* portArkRoomPreDraw */
/* tests */
s32  facend_esc_test_place_behind(f32 back);          /* Bond back auth east of the cart, facing west (1 = placed) */
s32  facend_esc_test_set_remain(s32 ticks);
s32  facend_esc_test_put_on(f32 x, f32 y, f32 z);   /* GM-26 */
void facend_esc_test_open_tunnel(void);
s32  facend_esc_cart_roll(s32 *ticks);                 /* GM-25: 0 = not set rolling, 1 = rolling (ticks since B), 2 = done */           /* the bomb (and the shadow clock) to ticks left */

typedef struct FacendEscInfo {
    s32 rollOn, rollT, rollDone, rollStarts, rollCarry, rollSteer; f32 rollMin, rollMax, rollDist;   /* GM-25: the B roll */
    s32 cartOn, cartDraws, pushable, pushes, pushTicks, grabbed, grabs, blocked, bondOut, hintCart;
    f32 cartX, cartZ, cartX0, cartZ0, cartMoved;
    s32 coverChecks, coverBlocks, coverPass, coverFx;
    s32 btnDraws, btnPressed, btnPressT, btnLocked, tunnelLocked, beltOn, beltOnT, tunnelDoor, tunnelDoorOpen;
    s32 distractOn, distractT, distractN, distractEnd, orderLine;
    s32 onBelt, hops, rideTicks, dropped, dropT; f32 rideZ0, rideZ1, landFeet;   /* landFeet: auth feet where the drop ended */
    s32 runway, runwayT, runwayBy, pursuitOn, spawned, live, liveMax, emerged, approached, engaged, slotsMin, spawnFails, chased;
    s32 clockOn, clockShown, remain, shadow, stalls, zero, zeroT, exploded, exitBlasts, surround, bondDead, bondDeadT;
} FacendEscInfo;
void facend_esc_info(FacendEscInfo *o);
s32  facend_esc_riding(void);        /* GM-26: Bond on the belt / dropped / on the runway */
s32  facend_esc_fire_free(void);    /* GM-28 #9: the button is pressed and the distraction over */
s32  facend_esc_btn_pressed(void);
s32  facend_esc_distracting(void);   /* GM-26: the conveyor's distraction runs */
void facend_esc_cart_model(s32 *ok, s32 *tris, f32 lo[3], f32 hi[3]);   /* GM-24: the optional cart model (Data/Models/facend_cart.obj; nogescan: none shipped -> ok 0, procedural cart): loaded?, tris, extent (auth) */
#endif
