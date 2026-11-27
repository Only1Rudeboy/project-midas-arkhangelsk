/* port_bomb6m.h - the Facility 6-minute bomb (Arkhangelsk, single player).
 *
 * The film charge Bond sets on a bottling tank: a red 7-segment MM.SS timer
 * counting down from 06.00, a red plunger on top that cuts it to 03.00, and
 * at 00.00 the Facility goes up. Host item: the stock bomb case
 * (ITEM_BOMBCASE, placed like the mines). Its models are drawn from
 * Data/Models/chrbomb6m[_hq].obj (world) and bomb6m[_hq].obj (held,
 * port_pitongun.c kHqObj, live HQ Mode swap). Everything lives in
 * port_bomb6m.c; the engine files only call the hooks below. */
#ifndef PORT_BOMB6M_H
#define PORT_BOMB6M_H

#include <ultra64.h>

struct PropRecord;
struct WeaponObjRecord;

#define BOMB6M_SEC   60                    /* weapon timer / g_ClockTimer ticks per second */
#define BOMB6M_FUSE  (6 * 60 * BOMB6M_SEC) /* 06.00 */
#define BOMB6M_SHORT (3 * 60 * BOMB6M_SEC) /* 03.00 after the plunger */

/* 1 = the bomb case is the 6-minute bomb right now: Arkhangelsk is live,
 * single player, GE_BOMB6M is not 0 */
s32 portBomb6mOn(void);

/* gun.c, a bomb case was placed: 1 = armed with 06.00 (the module owns the
 * timer), 0 = stock bomb case fuse */
s32 portBomb6mOnThrown(struct WeaponObjRecord *w);

/* propobj.c weapon tick of a bomb case with timer >= 0: 1 = still counting
 * (skip the stock fuse), 0 = stock code runs (it explodes, MASSIVE) */
s32 portBomb6mAdvance(struct PropRecord *prop, struct WeaponObjRecord *w);

/* chrprop.c bond_interact_object: the action button in use range of a placed
 * bomb presses the plunger (06.00 -> 03.00, click). 1 = used. */
s32 portBomb6mTryUse(void);

/* propobj.c, right after a prop (or a prop's child) was drawn: the lit
 * MM.SS digits and the plunger cap over the chrbomb6m OBJ. opaque as
 * portMinePropsDraw. */
Gfx *portBomb6mDraw(struct PropRecord *prop, Gfx *gdl, s32 opaque);

/* propobj.c, once per game frame: the Facility arrival loadout
 * (GE_BOMB6M_FACILITY=0 off), the detonation chain, the dev check
 * (GE_BOMB6M_CHECK=1, MIDAS_DEV_HARNESS builds only). */
void portBomb6mTick(void);

/* gunfire.c, the fire button on a held bomb case: 1 = it may be placed (the Facility finale's gate, GM-19) */
s32 portBomb6mPlaceAllowed(void);
/* the finale (GM-19): a placed bomb's countdown; 1 if w is a live 6-minute bomb */
s32 portBomb6mInfo(const struct WeaponObjRecord *w, s32 *remain, s32 *state, s32 *presses);
s32 portBomb6mDetonating(void);   /* 1 while the 00.00 chain runs */

/* lv.c stage load: the slots hold the old stage's objects */
void portBomb6mReset(void);

#endif
