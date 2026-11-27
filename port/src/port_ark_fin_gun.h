/* Facility Finale: Alec's film weapon progression (Rudi 26.11.2026: "alec hat eine schallgedaempfte pp7 am anfang
 * ... dannach nimmt er die kf7 soviet vom gegner hoch der vom gelaender runtergefallen ist"). Runtime only.
 *   ark_finale -> the room-65 kills   the silenced PP7 (stock PROP_CHRWPPKSIL / ITEM_WPPKSIL: silenced shot + cadence)
 *   after guard 2's railing fall      Alec picks up guard 2's dropped KF7 Soviet (PROP_CHRKALASH / ITEM_AK47)
 *   cover + package 3 and beyond      the KF7 Soviet
 * The swap frees the old held gun (no stray prop) and gives the new one through the stock chrGiveWeapon. */
#ifndef PORT_ARK_FIN_GUN_H
#define PORT_ARK_FIN_GUN_H
#include <ultra64.h>
struct ChrRecord;

enum { FACEND_GUN_NONE = 0, FACEND_GUN_PP7SIL, FACEND_GUN_KF7, FACEND_GUN_COUNT };

void        facend_gun_reset(void);
const char *facend_gun_name(s32 gun);
/* Replace whatever c holds with gun (keep = the prop is AI-undroppable: it stays in his hand through a death clip).
 * Returns 1 on success. Logged. */
s32  facend_gun_set(struct ChrRecord *c, s32 gun, s32 keep, const char *why);
/* The film gun c holds in his right hand (FACEND_GUN_*), FACEND_GUN_NONE for none / another item. */
s32  facend_gun_held(struct ChrRecord *c);
s32  facend_gun_item(struct ChrRecord *c);           /* raw ITEM_* in the right hand, -1 none */
/* A corpse lets go of his held guns now (the stock drop: propobjSetDropped + CHRHIDDEN_DROP_HELD_ITEMS). */
s32  facend_gun_drop_held(struct ChrRecord *c, const char *why);
/* Collect (free) the loose gun props lying within r (auth, XZ) of x / z and within dy of yAuth, plus any still in
 * owner's hands. Returns how many were taken. */
s32  facend_gun_collect(f32 x, f32 yAuth, f32 z, f32 r, f32 dy, struct ChrRecord *owner, const char *why);
/* The one loose KF7 Soviet nearest to x / z (within r XZ and dy of yAuth): freed. 1 if one was taken. */
s32  facend_gun_collect_nearest_kf7(f32 x, f32 yAuth, f32 z, f32 r, f32 dy, const char *why);
s32  facend_gun_find_kf7(f32 x, f32 yAuth, f32 z, f32 r, f32 dy, f32 *ox, f32 *oz);   /* GM-25: the loose KF7's spot */
s32  facend_gun_switches(void);                       /* Alec's swaps since the reset (diagnostics) */
#endif
