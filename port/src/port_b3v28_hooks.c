/* port_b3v28_hooks.c - Main's side of the NPC v8 guard hooks (port_bunker3_hooks_v8.h), built with -DB3V8_MAIN_HOOKS.
 * Runtime only (no ROM data touched). Real: dark rooms, grenade / mine on the floor, door open against rest, Bond aims
 * at a chr (auto-aim target). v28.4 (B3V8_MAIN_HOOKS_V84): torch cone, near miss, head turn, cues, shaft noise in
 * port_b3v28_v84.c. Not yet: wet footprints. */
#include <stdio.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bondview.h"
#include "game/chr.h"
#include "game/player.h"
#include "port_bunker3_hooks_v8.h"
/* v28.1 door openers: doorActivate (propobj.c) reports every state change; inside bond_interact_object (chrprop.c,
 * Bond's B press: doors, switches and their linked doors) the opener is Bond. Open-addressed by DoorRecord pointer,
 * reset per level (portB3vHooksReset from portB3vSetup). */
#define B3H_NDOORS 512
static const void *s_doorKey[B3H_NDOORS];
static u8 s_doorBy[B3H_NDOORS];   /* 0 unknown, 1 Bond, 2 other (guard / AI script / auto) */
static s32 s_bondUse;
static s32 doorSlot(const void *d, s32 add) {
    u32 h = (u32)(((size_t)d >> 4) * 2654435761u) & (B3H_NDOORS - 1);
    for (s32 i = 0; i < B3H_NDOORS; i++, h = (h + 1) & (B3H_NDOORS - 1)) {
        if (s_doorKey[h] == d) return (s32)h;
        if (!s_doorKey[h]) { if (!add) return -1; s_doorKey[h] = d; s_doorBy[h] = 0; return (s32)h; }
    }
    return -1;
}
void portB3vHooksReset(void) { for (s32 i = 0; i < B3H_NDOORS; i++) { s_doorKey[i] = NULL; s_doorBy[i] = 0; } s_bondUse = 0; }
void portB3vBondUse(s32 on) { s_bondUse = on; }
void portB3vDoorActivated(DoorRecord *door, s32 state) {
    s32 k;
    if (!door || state != DOORSTATE_OPENING || (k = doorSlot(door, 1)) < 0) return;
    s_doorBy[k] = s_bondUse ? 1 : 2;
}
s32 portB3vDoorOpener(const void *door) { s32 k = doorSlot(door, 0); return k < 0 ? 0 : s_doorBy[k]; }
#ifdef B3V8_MAIN_HOOKS
extern s32 portB3vRoomDark(s32 room);
static u32 s_logged;
static void once(s32 bit, const char *what) { if (!(s_logged & (1u << bit))) { s_logged |= 1u << bit; printf("bunker3 v28: v8 hook %s\n", what); } }
static s32 inRoom(PropRecord *p, s32 room) { return p && p->stan && p->stan->room == room; }


#ifndef B3V8_MAIN_HOOKS_V84   /* v28.4: the torch cone, the near miss and the v8.4 seams are real in port_b3v28_v84.c */
void b3hFlashlight(s32 chrnum, const f32 *target, s32 ticks) { (void)chrnum; (void)target; (void)ticks; once(0, "flashlight: cone not drawn (open item)"); }
void b3hFlashlightOff(s32 chrnum) { (void)chrnum; }
s32 b3hNearMiss(s32 chrnum) { (void)chrnum; return 0; /* only without B3V8_MAIN_HOOKS_V84 */ }
#endif
void b3hRadioText(s32 kind, const char *post) { printf("bunker3: v8 radio check: %s %s\n", kind == 1 ? "no answer from" : kind == 2 ? "all quiet," : "asks", post ? post : "-"); }
s32 b3hRoomDark(s32 room) { return portB3vRoomDark(room); }   /* all lamps of the room shot (b3vRoomDark) */
s32 b3hFootprints(s32 room) { (void)room; once(2, "wet footprints: none yet (open item)"); return 0; }
s32 b3hBondAimsAt(s32 chrnum) {
    ChrRecord *c = chrFindByLiteralId(chrnum);
    if (!g_CurrentPlayer || !c || !c->prop) return 0;
    return g_CurrentPlayer->autoaim_target_x == c->prop || g_CurrentPlayer->autoaim_target_y == c->prop;
}
s32 b3hDanger(s32 room, f32 *pos) {
    for (s32 i = 0; i < MAX_PROPS; i++) {
        PropRecord *p = &g_Props[i]; WeaponObjRecord *w;
        if ((p->type != PROP_TYPE_WEAPON && p->type != PROP_TYPE_OBJ) || !p->weapon || !inRoom(p, room)) continue;
        w = p->weapon;
        if (w->type != PROPDEF_COLLECTABLE) continue;
        if (w->weaponnum != ITEM_GRENADE && w->weaponnum != ITEM_TIMEDMINE && w->weaponnum != ITEM_PROXIMITYMINE && w->weaponnum != ITEM_REMOTEMINE) continue;
        if (w->timer < 0) continue;   /* v28.1: unarmed pickup (timer -1), not a live grenade / mine */
        if (pos) { pos[0] = p->pos.x; pos[1] = p->pos.y; pos[2] = p->pos.z; }
        return 1;
    }
    return 0;
}
s32 b3hDoorOffRest(s32 room) {   /* Bunker 3 doors rest closed; grates (hatchsevx) are not doors here; v28.1: only doors Bond opened */
    for (s32 i = 0; i < MAX_PROPS; i++) {
        PropRecord *p = &g_Props[i];
        if (p->type != PROP_TYPE_DOOR || !p->door || !inRoom(p, room) || p->door->obj == PROP_HATCHSEVX) continue;
        if (p->door->openPosition > 0.25f * p->door->maxFrac && portB3vDoorOpener(p->door) == 1) return 1;
    }
    return 0;
}
#endif
