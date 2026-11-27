/* Facility Finale: Alec's film weapon progression (see port_ark_fin_gun.h). Runtime only. */
#include <stdio.h>
#include <string.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern float sqrtf(float);
extern float fabsf(float);
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/chr.h"
#include "game/chrai.h"
#include "game/chraction.h"
#include "game/propobj.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_gun.h"

extern PropRecord *chrGiveWeapon(ChrRecord *self, s32 propId, ITEM_IDS item, s32 flags);
extern f32 get_room_data_float2(void);

#define GN "ark: facend: gun"

static struct { s32 switches, last; } G;

static f32 sc(void) { f32 s = get_room_data_float2(); return s > 0.0001f ? s : 1.0f; }
void facend_gun_reset(void) { memset(&G, 0, sizeof G); }
s32  facend_gun_switches(void) { return G.switches; }
const char *facend_gun_name(s32 gun)
{
    switch (gun) { case FACEND_GUN_PP7SIL: return "PP7 (silenced)"; case FACEND_GUN_KF7: return "KF7 Soviet"; default: return "none"; }
}
static s32 gunItem(s32 gun) { return gun == FACEND_GUN_PP7SIL ? ITEM_WPPKSIL : gun == FACEND_GUN_KF7 ? ITEM_AK47 : -1; }
static s32 gunProp(s32 gun) { return gun == FACEND_GUN_PP7SIL ? PROP_CHRWPPKSIL : gun == FACEND_GUN_KF7 ? PROP_CHRKALASH : -1; }
static s32 propItem(PropRecord *p) { return (p && p->weapon) ? (s32)p->weapon->weaponnum : -1; }

s32 facend_gun_item(ChrRecord *c) { return c ? propItem(c->weapons_held[GUNRIGHT]) : -1; }
s32 facend_gun_held(ChrRecord *c)
{
    s32 it = facend_gun_item(c);
    return it == ITEM_WPPKSIL ? FACEND_GUN_PP7SIL : it == ITEM_AK47 ? FACEND_GUN_KF7 : FACEND_GUN_NONE;
}

s32 facend_gun_set(ChrRecord *c, s32 gun, s32 keep, const char *why)
{
    PropRecord *p;
    s32 h, old, freed = 0, item = gunItem(gun);
    if (!c || !c->prop || !c->model || item < 0) return 0;
    old = facend_gun_item(c);
    if (old == item && !c->weapons_held[GUNLEFT]) {
        if (keep && c->weapons_held[GUNRIGHT]->obj) c->weapons_held[GUNRIGHT]->obj->flags |= PROPFLAG_AIUNDROPPABLE;
        return 1;
    }
    chrSetFiring(c, GUNRIGHT, FALSE); chrSetFiring(c, GUNLEFT, FALSE);
    for (h = 0; h < 2; h++) {   /* the old gun(s) go: freed, never left floating at the hand */
        if (!(p = c->weapons_held[h]) || !p->obj) continue;
        objFreePermanently(p->obj, TRUE);
        c->weapons_held[h] = NULL;
        freed++;
    }
    p = chrGiveWeapon(c, gunProp(gun), (ITEM_IDS)item, 0);
    if (p && p->obj && keep) p->obj->flags |= PROPFLAG_AIUNDROPPABLE;
    if ((s32)(u16)c->chrnum == facend_role_chrnum(FACEND_ROLE_ALEC) || c == facend_role_chr(FACEND_ROLE_ALEC)) { G.switches++; G.last = gun; }
    printf(GN ": chr 0x%x now holds the %s (item %d -> %d, %d old prop(s) freed%s, %s)%s\n", (u32)(u16)c->chrnum, facend_gun_name(gun), old, item, freed,
           keep ? ", undroppable" : "", why ? why : "", p ? "" : " - GIVE FAILED");
    return p != NULL;
}

s32 facend_gun_drop_held(ChrRecord *c, const char *why)
{
    s32 h, n = 0;
    if (!c || !c->prop) return 0;
    for (h = 0; h < 2; h++) {
        PropRecord *p = c->weapons_held[h];
        if (!p || !p->obj) continue;
        p->obj->flags &= ~PROPFLAG_AIUNDROPPABLE;
        propobjSetDropped(p, 1);
        n++;
    }
    if (n) c->hidden |= CHRHIDDEN_DROP_HELD_ITEMS;   /* the stock drop runs on his next chr tick */
    printf(GN ": chr 0x%x lets go of %d held gun(s) (%s)\n", (u32)(u16)c->chrnum, n, why ? why : "");
    return n;
}

s32 facend_gun_collect_nearest_kf7(f32 x, f32 yAuth, f32 z, f32 r, f32 dy, const char *why)
{
    PropRecord *p, *best = NULL;
    f32 s = sc(), bd = r * r;
    for (p = g_ActivePropsHead; p; p = p->next) {
        f32 px, py, pz, d;
        if (p->type != PROP_TYPE_WEAPON || !p->obj || p->parent || propItem(p) != ITEM_AK47) continue;
        px = p->pos.x / s; py = p->pos.y / s; pz = p->pos.z / s;
        d = (px - x) * (px - x) + (pz - z) * (pz - z);
        if (d > bd || fabsf(py - yAuth) > dy) continue;
        bd = d; best = p;
    }
    if (!best) return 0;
    printf(GN ": collected the loose KF7 at %.1f %.1f %.1f, %.1f from %.1f %.1f (%s)\n", best->pos.x / s, best->pos.y / s, best->pos.z / s, sqrtf(bd), x, z, why ? why : "");
    objFreePermanently(best->obj, TRUE);
    return 1;
}

/* GM-25: where the loose KF7 nearest (x, z) lies (auth), without taking it */
s32 facend_gun_find_kf7(f32 x, f32 yAuth, f32 z, f32 r, f32 dy, f32 *ox, f32 *oz)
{
    PropRecord *p, *best = NULL;
    f32 s = sc(), bd = r * r;
    for (p = g_ActivePropsHead; p; p = p->next) {
        f32 px, py, pz, d;
        if (p->type != PROP_TYPE_WEAPON || !p->obj || p->parent || propItem(p) != ITEM_AK47) continue;
        px = p->pos.x / s; py = p->pos.y / s; pz = p->pos.z / s;
        d = (px - x) * (px - x) + (pz - z) * (pz - z);
        if (d > bd || fabsf(py - yAuth) > dy) continue;
        bd = d; best = p;
    }
    if (!best) return 0;
    *ox = best->pos.x / s; *oz = best->pos.z / s;
    return 1;
}

s32 facend_gun_collect(f32 x, f32 yAuth, f32 z, f32 r, f32 dy, ChrRecord *owner, const char *why)
{
    PropRecord *p, *take[16];
    s32 n = 0, i, h;
    f32 s = sc();
    if (owner && owner->prop) for (h = 0; h < 2 && n < 16; h++) if (owner->weapons_held[h] && owner->weapons_held[h]->obj) take[n++] = owner->weapons_held[h];
    for (p = g_ActivePropsHead; p && n < 16; p = p->next) {
        f32 px, py, pz;
        if (p->type != PROP_TYPE_WEAPON || !p->obj || p->parent) continue;
        if (propItem(p) != ITEM_AK47 && propItem(p) != ITEM_WPPK && propItem(p) != ITEM_MP5K) continue;   /* the guns a Facility guard drops */
        px = p->pos.x / s; py = p->pos.y / s; pz = p->pos.z / s;
        if ((px - x) * (px - x) + (pz - z) * (pz - z) > r * r || fabsf(py - yAuth) > dy) continue;
        take[n++] = p;
    }
    for (i = 0; i < n; i++) {
        printf(GN ": collected item %d at %.1f %.1f %.1f%s (%s)\n", propItem(take[i]), take[i]->pos.x / s, take[i]->pos.y / s, take[i]->pos.z / s,
               take[i]->parent ? " (still in the corpse's hand)" : "", why ? why : "");
        if (owner) for (h = 0; h < 2; h++) if (owner->weapons_held[h] == take[i]) owner->weapons_held[h] = NULL;
        objFreePermanently(take[i]->obj, TRUE);
    }
    return n;
}
