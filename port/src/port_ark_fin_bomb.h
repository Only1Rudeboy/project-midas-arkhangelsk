/* Facility Finale GM-19 (FINALE_SPEC 5.8): the film event from package 3 to package 4 around the 6-minute bomb.
 * Runtime only; the stock setup and the ROM are untouched. Owns:
 *   - the target: the rear-right bottling tank (the gas tank prop nearest FACEND_BOMB_TANK_X/Z, resolved live),
 *     the spot on its rear face where the bomb goes, and the stand spot in front of it;
 *   - the semi-transparent green bomb ghost on that spot (drawn from portArkWorldDraw), on ONLY after the glass
 *     is down and until the bomb sits there;
 *   - the placement gate for the bomb case (gunfire.c, the place animation never starts when blocked): from
 *     ark_finale on the bomb can only be set at the marked spot, never before the glass breaks (an English hint);
 *   - the plant: the 6-minute bomb seated on the tank (06.00) -> package 4 blows the decoder door at once;
 *   - the 3:00 switch (the plunger) allowed only from Ourumov's ten-second countdown on, with a HUD line;
 *   - the shared bomb timer for the runway (5.9): facend_bomb_timer();
 *   - the protections of the sequence: the gas tanks are never damaged / blown by anything but the bomb's own
 *     detonation while the finale runs; Bond takes no damage from the glass break until the storm comes in, and
 *     from the shot on Alec until Ourumov's last line (the jumpers / the brief volley / the nervous soldier);
 *   - the film lines of this event (a small queue, one line at a time) and their order log for arkcheck;
 *   - the nervous soldier's tank hit: sparks, impacts and a smoke wisp on one tank, the tank stays whole. */
#ifndef PORT_ARK_FIN_BOMB_H
#define PORT_ARK_FIN_BOMB_H
#include <ultra64.h>
struct WeaponObjRecord;
struct ObjectRecord;
struct PropRecord;
struct ChrRecord;

#define FACEND_BOMB_TANK_X      2061.4f    /* auth: the rear-right tank - the last tank of the row on the right as Bond faces the glass room (+z: +x is left) */
#define FACEND_BOMB_TANK_Z      (-1120.5f)
#define FACEND_BOMB_TANK_R      27.5f      /* auth: tank radius (the storm's tank circles, port_ark_fin_p4.c) */
f32 facend_bomb_tank_radius(void);   /* GM-28: measured from the tank's bbox (fallback FACEND_BOMB_TANK_R) */
s32 facend_bomb_tank_box(struct PropRecord *q, f32 *cx, f32 *cz, f32 *hx, f32 *hz, f32 *ylo, f32 *yhi);   /* GM-28: world box (auth) */
#define FACEND_BOMB_MARK_UP     36.0f      /* auth above the hall floor: the marker's centre on the tank face */
#define FACEND_BOMB_STAND       24.0f      /* auth from the tank face: where Bond stands to set it */
#define FACEND_BOMB_REACH       44.0f      /* auth from the tank face: farther than this the gate refuses */
#define FACEND_BOMB_FACE_COS    0.70f      /* Bond's view within ~45 deg of the marker */
#define FACEND_BOMB_PLANT_WAIT  45         /* ticks: a thrown bomb that has not stuck by then counts as set */

/* film line ids (order log) */
enum {
    FBL_CLOSING = 1, FBL_PINT, FBL_COMEOUT, FBL_ORIGINAL, FBL_DRAFT, FBL_ALECQ,
    FBL_ENGLAND, FBL_HOLD, FBL_LASTCHANCE, FBL_WAIT, FBL_CANTWIN, FBL_TIMER3, FBL_N
};

void facend_bomb_reset(void);
void facend_bomb_forget(void);                    /* stage unload: drop the prop pointers */
void facend_bomb_arm(void);                       /* ark_finale: the bomb in the inventory, gate + protections on */
void facend_bomb_tick(s32 dt);                    /* every finale tick (phase != IDLE) */
void facend_bomb_glass_down(void);                /* package 3: the glass is broken -> marker + lines */
s32  facend_bomb_active(void);                    /* 1 while the finale owns the bomb case */
s32  facend_bomb_marker_on(void);
s32  facend_bomb_planted(void);                   /* 1 once the bomb is set on the tank */
s32  facend_bomb_available(void);                 /* 1 if Bond can still set it (bomb case + ammo, the module on) */
s32  facend_bomb_place_gate(void);                /* gunfire.c: 1 = the bomb case may be placed now */
void facend_bomb_on_thrown(struct WeaponObjRecord *w);   /* port_bomb6m.c, a bomb case was placed (06.00) */
s32  facend_bomb_press_gate(struct WeaponObjRecord *w);  /* port_bomb6m.c: 1 = the plunger may be pressed now */
void facend_bomb_on_press(struct WeaponObjRecord *w, s32 before, s32 after);
s32  facend_bomb_tank_damage_allowed(struct ObjectRecord *o, s32 item);   /* propobj.c objApplyDamage */
s32  facend_bomb_bond_shield(void);               /* bondview2.c record_damage_kills: 1 = no damage now */
void facend_bomb_shield(s32 on, const char *why); /* package 4: the post-shot window */
void facend_bomb_say(s32 id, const char *line, s32 delay, const char *why);   /* queued film line */
s32  facend_bomb_said(s32 id);                    /* tick the line was shown (+1), 0 = not yet */
void facend_bomb_tank_hit(const struct ChrRecord *from, f32 tx, f32 tz, const char *why);   /* the nervous soldier's round */
s32  facend_bomb_countdown(s32 on);               /* package 4: the ten-second countdown is running (on 1/0); returns it */
/* shared with 5.9 (runway): the planted finale bomb's state. Returns 1 if a finale bomb is counting; *remain =
 * ticks to 00.00 (60 / s), *switched = 1 after the 3:00 plunger */
s32  facend_bomb_timer(s32 *remain, s32 *switched);
Gfx *facend_bomb_draw(Gfx *gdl);    /* portArkWorldDraw: the green ghost */

typedef struct FacendBombInfo {
    s32 active, armed, gaveBomb, haveBomb, ammo, markerOn, markerOnT, markerDraws, markerBeforeGlass;
    s32 surfOk, surfVerts; f32 surfR, surfX, surfZ, markGap;   /* GM-28 #3 (t1018u): the drawn surface, the marker's gap to it (want ~0) */
    s32 tankOk, tankRoom; f32 tankX, tankZ, markX, markY, markZ, nx, nz, standX, standZ;
    s32 gateBlockedEarly, gateBlockedSpot, gateAllowed, thrown, thrownT, planted, plantT, plantOnTank, plantParentTank; f32 plantDist;
    s32 remain, switched, switchT, switchDuringCountdown, pressBlocked, countdownOn;
    s32 tankHits, tankDamaged, tankDamagedIdx, tankFx, tanksLive, tanksStart, tanksBlocked, shieldHits;
    s32 fpOn, fpDone, fpT, fpPlacedT, fpPressT, fpPressed, fpBlocked, fpDraws, fpNoThrow, fpTries, fpStartT; f32 fpX1, fpZ1, fpTh1, fpVt1;   /* GM-25: the plant view */
    s32 tanksForced;   /* GM-25: tank bound pads that got their missing stand tile (007: the 10th tank) */
    s32 lineOrder[24], nLines, lineT[FBL_N];
    s32 snapped, useOk, useFar, shotDet, prompts, bombLive; f32 bombX, bombY, bombZ, bombAxisD, bombAboveFloor;   /* GM-26 */
} FacendBombInfo;
s32  facend_bomb_plant_view(void);     /* GM-25 (t919u): 1 while the locked plant view runs */
s32  facend_bomb_plant_view_t(void);   /* its tick (-1 = off) */
void facend_bomb_info(FacendBombInfo *o);
/* port_bomb6m.c: the finale bomb's use point (its visible case on the tank face; the prop origin sits ~33 auth deeper).
 * 1 = the x, y, z out-params (world) are set for this bomb */
s32  facend_bomb_use_point(struct WeaponObjRecord *w, f32 *x, f32 *y, f32 *z);
/* tests: Bond onto the stand spot facing the marker (1 = placed) */
s32  facend_bomb_test_stand(void);
f32  facend_bomb_test_stand_far(f32 back, f32 offDeg);   /* GM-26: the reach test */
s32  facend_bomb_test_shoot(void);                       /* GM-26: a PP7 round of Bond's on the planted bomb */
s32  facend_bomb_use_range(struct WeaponObjRecord *w);   /* GM-26: -1 not the finale bomb, else 1 = B reaches the 3:00 switch */
s32  facend_bomb_shot(struct WeaponObjRecord *w, s32 item);   /* GM-26: Bond's round hit it: 1 = it goes off now */
#endif
