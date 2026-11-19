/* egg_v19: the Control -> Jungle easter egg (007, solo only).
 *
 * Riding Control's start lift back up takes Bond to the last section of
 * Jungle; a corridor there holds an AR33 with 100 rounds.
 *
 * Control has no lift object: the start "lift" is a cabin room (the room of
 * the intro spawn pad) closed by ordinary doors. The egg arms once Bond has
 * been outside that room for E19_LEAVE_TICKS. When he is back inside, with
 * every door of the cabin closed, for E19_DWELL_TICKS, the lift "goes up":
 * a HUD line, a fade to black, then a stage change to Jungle through the
 * same path the front end uses (briefingpage / selected_stage to the
 * Jungle entry, bossSetLoadedStage). Until then nothing is touched: the
 * doors and the cabin stay stock.
 *
 * Jungle, only when that ride started the load: Bond starts at kE19Spawn
 * (no intro cinema / swirl), Natalya starts right behind him (her guard
 * record moved in a COPY of the setup), and an AR33 pickup (a copy of a
 * Jungle soldier's own AR33 record, unassigned) lies on kE19Gun. Picking
 * it up gives 100 rounds. Objectives stay stock (the whole level is
 * loaded, so the earlier drone guns can still be reached on foot); the run
 * never writes a best time, a completion or a cheat unlock.
 *
 * Every placement is checked by content (authored position, floor room,
 * template record contents); any mismatch leaves Jungle stock (normal
 * start) with a log line. Hooks:
 *   prop.c proplvreset2       portEgg19Setup        (after portCavernsSetup)
 *   lv.c tick                 portEgg19Tick         (after portGen19Tick)
 *   bondview_r.c intro        portEgg19StartPad     (after the intro walk)
 *   propobj.c weapon pickup   portEgg19PickupQty
 *   file.c debrief            portEgg19SuppressSave
 *   front.c run stage         portEgg19MenuStart    (a menu start drops a pending egg) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/loadobjectmodel.h"
#include "game/player.h"
#include "game/bondview.h"

#define E19 "egg_v19"
extern void *memset(void *, int, size_t);
extern void *memcpy(void *, const void *, size_t);
#define E19_LEAVE_TICKS 180    /* Bond must have been out of the cabin this long (3 s) ... */
#define E19_DWELL_TICKS 180    /* ... and back in it, doors closed, this long (3 s) */
#define E19_FADE_TICKS 60.0f   /* the ride: fade to black */
#define E19_GUN_ROUNDS 100     /* rounds the AR33 gives */
#define E19_NAT_RADIUS 40.0f   /* authored units: Natalya stands next to the stock spawn */
#define E19_MAX_DOORS 8

extern s32 lvlGetCurrentStageToLoad(void);
extern DIFFICULTY lvlGetSelectedDifficulty(void);
extern s32 getPlayerCount(void);
extern f32 get_room_data_float2(void);
extern s32 g_ClockTimer;
extern enum CAMERAMODE g_CameraMode;
extern struct player *g_CurrentPlayer;
extern stagesetup g_CurrentSetup;
extern s32 g_MainStageNum;
extern s32 selected_stage;
extern s32 briefingpage;
extern void bossSetLoadedStage(LEVELID stage);
extern void currentPlayerSetFadeColour(s32 r, s32 g, s32 b, f32 frac);
extern void currentPlayerSetFadeFrac(f32 maxfadetime, f32 frac);
extern bool currentPlayerIsFadeComplete(void);
extern void hudmsgBottomShow(char *string);
extern s32 get_is_ramrom_flag(void);
struct mission_folder_setup { void *string_ptr; u16 folder_text_preset; u16 icon_text_preset; s32 stage_id; s32 unknown; s32 type; s32 mission_num; void *briefing_name_ptr; };
extern struct mission_folder_setup mission_folder_setup_entries[];

/* authored units (setup UsetupjunZ); checked at setup against the live pad */
typedef struct { s32 pad; f32 pos[3]; s32 room; const char *what; } E19Place;
static const E19Place kE19Spawn = { 422, { 1070.0f, 90.0f, -1017.0f }, 25,
    "Bond: room 25, the narrow crossing from room 24 into the Xenia section (rooms 26-28), facing east (+x) towards it" };
static const E19Place kE19Nat = { 527, { 1057.0f, 90.0f, -1009.0f }, 25,
    "Natalya: room 25, just behind Bond" };
static const E19Place kE19Gun = { 438, { 1711.0f, 90.0f, -610.0f }, 34,
    "AR33: room 34, the narrow corridor between the clearing after Xenia (room 33) and the climb to the base (rooms 35-36)" };

enum { E19_P_OFF = 0, E19_P_START, E19_P_ARMED, E19_P_RIDE, E19_P_DONE };

static struct {
    /* Control */
    s32 ctl, phase, out, dwell, cabin, ndoors;
    DoorRecord *doors[E19_MAX_DOORS];
    /* the stage change */
    s32 pending;
    /* Jungle */
    s32 run;
    WeaponObjRecord *gun;
    GuardRecord *nat;
    s32 natChr, natFrom, gunTplChr, pickups;
    PadRecord spawn;
} E;

static s32 e19Is007Solo(void) { return lvlGetSelectedDifficulty() == DIFFICULTY_007 && getPlayerCount() == 1; }

/* the first non-demo spawn pad of the intro list (bondview_r.c's walk) */
static s32 e19IntroSpawnPad(void)
{
    s32 *rec = g_CurrentSetup.intro, n = 0;
    if (!rec) return -1;
    while (n++ < 4096)
    {
        s32 type = (s32)(((u32) rec[0]) >> 24), step;
        switch (type)
        {
            case INTROTYPE_SPAWN:
                if (((struct SetupIntroSpawn *) rec)->is_demo_playback == 0) return ((struct SetupIntroSpawn *) rec)->index;
                step = sizeof(struct SetupIntroSpawn); break;
            case INTROTYPE_ITEM: step = sizeof(struct SetupIntroItem); break;
            case INTROTYPE_AMMO: step = sizeof(struct SetupIntroAmmo); break;
            case INTROTYPE_SWIRL: step = sizeof(struct SetupIntroSwirl); break;
            case INTROTYPE_ANIM: step = sizeof(struct SetupIntroAnim); break;
            case INTROTYPE_CUFF: step = sizeof(struct SetupIntroCuff); break;
            case INTROTYPE_CAMERA: step = sizeof(struct SetupIntroCamera); break;
            case INTROTYPE_WATCH: step = sizeof(struct SetupIntroWatch); break;
            case INTROTYPE_CREDITS: step = sizeof(struct SetupIntroCredits); break;
            case INTROTYPE_END: return -1;
            default: step = sizeof(struct SetupIntroEmpty); break;
        }
        rec = (s32 *)((u8 *) rec + step);
    }
    return -1;
}

static s32 e19PadCount(void) { s32 n = 0; if (g_CurrentSetup.pads) while (g_CurrentSetup.pads[n].plink) n++; return n; }
static s32 e19BoundCount(void) { s32 n = 0; if (g_CurrentSetup.boundpads) while (g_CurrentSetup.boundpads[n].plink) n++; return n; }

/* ---------------------------------------------------------------- Control */
static void e19ControlSetup(void)
{
    s32 sp = e19IntroSpawnPad(), np = e19PadCount(), nb = e19BoundCount(), w = 0;
    PropDefHeaderRecord *h;
    if (!e19Is007Solo()) { printf(E19 ": Control not on 007 solo: the start lift stays stock, no egg\n"); return; }
    if (sp < 0 || sp >= np || !g_CurrentSetup.pads[sp].stan) { printf(E19 ": Control intro spawn pad not found (%d of %d pads); no egg\n", sp, np); return; }
    E.cabin = g_CurrentSetup.pads[sp].stan->room;
    if (g_CurrentSetup.propDefs)
        for (h = g_CurrentSetup.propDefs; h->type != PROPDEF_END && w < 0x8000; h = (PropDefHeaderRecord *)((u32 *) h + sizepropdef(h)))
        {
            s32 sz = sizepropdef(h);
            if (sz <= 0) { printf(E19 ": invalid Control setup record; no egg\n"); return; }
            w += sz;
            if (h->type == PROPDEF_DOOR)
            {
                DoorRecord *d = (DoorRecord *) h;
                if (d->pad < 0 || d->pad >= nb || !g_CurrentSetup.boundpads[d->pad].stan) continue;
                if (g_CurrentSetup.boundpads[d->pad].stan->room != E.cabin) continue;
                if (E.ndoors >= E19_MAX_DOORS) { printf(E19 ": more than %d doors in the start cabin (room %d); no egg\n", E19_MAX_DOORS, E.cabin); return; }
                E.doors[E.ndoors++] = d;
            }
        }
    if (E.ndoors == 0) { printf(E19 ": no door in the start cabin (room %d); no egg\n", E.cabin); return; }
    E.ctl = 1; E.phase = E19_P_START;
    printf(E19 ": Control 007: start lift = room %d (intro pad %d), %d door(s); armed once Bond has left it for %d ticks\n",
           E.cabin, sp, E.ndoors, E19_LEAVE_TICKS);
}

static s32 e19DoorsClosed(void)
{
    s32 i;
    for (i = 0; i < E.ndoors; i++)
    {
        DoorRecord *d = E.doors[i];
        if (!d->prop) return 0;   /* not spawned (should not happen): never ride */
        if (d->openstate != DOORSTATE_STATIONARY || d->openPosition > 0.0f) return 0;
    }
    return 1;
}

static s32 e19JungleEntry(void)
{
    s32 i, found = -1, n = 0;
    for (i = 0; mission_folder_setup_entries[i].folder_text_preset && i < 256; i++)
        if (mission_folder_setup_entries[i].stage_id == LEVELID_JUNGLE) { found = i; n++; }
    return n == 1 ? found : -1;
}

static void e19Go(void)
{
    s32 entry = e19JungleEntry();
    if (entry < 0 || g_MainStageNum >= 0)
    {
        printf(E19 ": the ride failed (Jungle mission entry %d, stage change pending %d); back to Control\n", entry, g_MainStageNum);
        currentPlayerSetFadeFrac(E19_FADE_TICKS, 0.0f);
        E.phase = E19_P_DONE;
        return;
    }
    briefingpage = entry;
    selected_stage = LEVELID_JUNGLE;
    E.pending = 1;
    E.phase = E19_P_DONE;
    printf(E19 ": the lift went up: loading Jungle (mission entry %d), last section\n", entry);
    bossSetLoadedStage(LEVELID_JUNGLE);
}

void portEgg19Tick(void)
{
    PropRecord *bp;
    s32 room, dt;
    if (!E.ctl || E.phase == E19_P_DONE || E.phase == E19_P_OFF) return;
    if (lvlGetCurrentStageToLoad() != LEVELID_CONTROL || !e19Is007Solo()) return;
    if (g_ClockTimer <= 0) return;   /* paused */
    dt = g_ClockTimer;
    if (!g_CurrentPlayer || !(bp = g_CurrentPlayer->prop) || !bp->stan) return;
    if (E.phase == E19_P_RIDE)
    {
        if (g_CurrentPlayer->bonddead) { printf(E19 ": Bond died during the ride; no egg\n"); E.phase = E19_P_DONE; return; }
        if (currentPlayerIsFadeComplete()) e19Go();
        return;
    }
    if (g_CurrentPlayer->bonddead || g_CameraMode != CAMERAMODE_FP || get_is_ramrom_flag()) { E.dwell = 0; return; }
    room = bp->stan->room;
    if (E.phase == E19_P_START)
    {
        if (room != E.cabin) { E.out += dt; if (E.out >= E19_LEAVE_TICKS) { E.phase = E19_P_ARMED; printf(E19 ": Bond left the start lift: the egg is armed\n"); } }
        else E.out = 0;
        return;
    }
    if (room == E.cabin && e19DoorsClosed())
    {
        E.dwell += dt;
        if (E.dwell >= E19_DWELL_TICKS)
        {
            static char msg[] = "The lift is going up...\n";
            E.phase = E19_P_RIDE;
            hudmsgBottomShow(msg);
            currentPlayerSetFadeColour(0, 0, 0, 0.0f);
            currentPlayerSetFadeFrac(E19_FADE_TICKS, 1.0f);
            printf(E19 ": Bond rode the start lift back up (doors closed %d ticks): fade, then Jungle\n", E.dwell);
        }
    }
    else E.dwell = 0;
}

/* ---------------------------------------------------------------- Jungle */
static u32 s_e19Defs[0x8000];
static u32 *s_e19Orig;

static PadRecord *e19Check(const E19Place *P, s32 np, f32 scale)
{
    PadRecord *pad;
    f32 dx, dy, dz;
    if (P->pad < 0 || P->pad >= np) { printf(E19 ": pad %d not in the setup (%d pads)\n", P->pad, np); return NULL; }
    pad = &g_CurrentSetup.pads[P->pad];
    dx = pad->pos.x / scale - P->pos[0]; dy = pad->pos.y / scale - P->pos[1]; dz = pad->pos.z / scale - P->pos[2];
    if (dx * dx + dy * dy + dz * dz > 0.25f || !pad->stan || pad->stan->room != P->room)
    {
        printf(E19 ": pad %d differs (%.1f %.1f %.1f room %d, expected %.0f %.0f %.0f room %d)\n", P->pad,
               pad->pos.x / scale, pad->pos.y / scale, pad->pos.z / scale, pad->stan ? (s32) pad->stan->room : -1,
               P->pos[0], P->pos[1], P->pos[2], P->room);
        return NULL;
    }
    return pad;
}

static s32 e19JungleSetup(void)
{
    u32 *pd = (u32 *) g_CurrentSetup.propDefs;
    PropDefHeaderRecord *h, *end = NULL;
    GuardRecord *nat = NULL; WeaponObjRecord *tpl = NULL;
    s32 np = e19PadCount(), w = 0, sz, sp, nnear = 0, natBody = 0, tplwords, endwords;
    f32 scale = get_room_data_float2(), best = 1e30f;
    PadRecord *spawnPad, *natPad, *gunPad, *stock;
    if (pd == s_e19Defs) pd = s_e19Orig;   /* never copy our own copy */
    if (!pd || !g_CurrentSetup.pads) { printf(E19 ": setup arrays missing\n"); return 0; }
    if (!(scale > 0.0f)) { printf(E19 ": no level scale\n"); return 0; }
    if (!(spawnPad = e19Check(&kE19Spawn, np, scale)) || !(natPad = e19Check(&kE19Nat, np, scale)) || !(gunPad = e19Check(&kE19Gun, np, scale))) return 0;
    sp = e19IntroSpawnPad();
    if (sp < 0 || sp >= np || !g_CurrentSetup.pads[sp].stan) { printf(E19 ": Jungle intro spawn pad not found\n"); return 0; }
    stock = &g_CurrentSetup.pads[sp];
    /* pass 1: our pads free; Natalya = the one guard next to the stock spawn
     * (same room, within E19_NAT_RADIUS) whose body no other guard uses; the
     * template = a soldier's own AR33 record (assigned, plain flags) */
    for (;;)
    {
        h = (PropDefHeaderRecord *)(pd + w);
        if (h->type == PROPDEF_END) { end = h; break; }
        sz = sizepropdef(h);
        if (sz <= 0 || w + sz >= 0x7000) { printf(E19 ": invalid setup record (size %d at word %d)\n", sz, w); return 0; }
        if (h->type == PROPDEF_GUARD)
        {
            GuardRecord *g = (GuardRecord *) h;
            if (g->PadID == (u16) kE19Spawn.pad || g->PadID == (u16) kE19Nat.pad || g->PadID == (u16) kE19Gun.pad)
            { printf(E19 ": pad %d is taken by guard %d\n", g->PadID, g->chrnum); return 0; }
            if (g->PadID < np && g_CurrentSetup.pads[g->PadID].stan && g_CurrentSetup.pads[g->PadID].stan->room == stock->stan->room)
            {
                PadRecord *q = &g_CurrentSetup.pads[g->PadID];
                f32 dx = (q->pos.x - stock->pos.x) / scale, dz = (q->pos.z - stock->pos.z) / scale, d = dx * dx + dz * dz;
                if (d <= E19_NAT_RADIUS * E19_NAT_RADIUS) { nnear++; if (d < best) { best = d; nat = g; } }
            }
        }
        else if (h->type != PROPDEF_COLLECTABLE || !(((WeaponObjRecord *) h)->flags & PROPFLAG_ASSIGNEDTOCHR))
        {
            if (h->type == PROPDEF_DOOR || h->type == PROPDEF_PROP || h->type == PROPDEF_COLLECTABLE || h->type == PROPDEF_AUTOGUN ||
                h->type == PROPDEF_ARMOUR || h->type == PROPDEF_AMMO || h->type == PROPDEF_KEY || h->type == PROPDEF_ALARM ||
                h->type == PROPDEF_CCTV || h->type == PROPDEF_MAGAZINE || h->type == PROPDEF_SAFE || h->type == PROPDEF_GAS_RELEASING)
            {
                ObjectRecord *o = (ObjectRecord *) h;
                if (o->pad == kE19Spawn.pad || o->pad == kE19Nat.pad || o->pad == kE19Gun.pad)
                { printf(E19 ": pad %d is taken by an object (type %d)\n", o->pad, h->type); return 0; }
            }
        }
        if (h->type == PROPDEF_COLLECTABLE && !tpl)
        {
            WeaponObjRecord *o = (WeaponObjRecord *) h;
            if (o->flags == PROPFLAG_ASSIGNEDTOCHR && o->flags2 == 0 && o->obj == PROP_CHRM16 && o->weaponnum == ITEM_M16) tpl = o;
        }
        w += sz;
    }
    if (nnear != 1 || !nat) { printf(E19 ": %d guards next to the Jungle spawn (pad %d), expected exactly Natalya\n", nnear, sp); return 0; }
    for (h = (PropDefHeaderRecord *) pd; h->type != PROPDEF_END; h = (PropDefHeaderRecord *)((u32 *) h + sizepropdef(h)))
        if (h->type == PROPDEF_GUARD && ((GuardRecord *) h)->BodyID == nat->BodyID) natBody++;
    if (natBody != 1) { printf(E19 ": guard %d next to the spawn shares body %d with %d other guard(s): not Natalya\n", nat->chrnum, nat->BodyID, natBody - 1); return 0; }
    if (!tpl) { printf(E19 ": no soldier AR33 record to copy\n"); return 0; }
    tplwords = sizepropdef((PropDefHeaderRecord *) tpl);
    endwords = sizepropdef(end);
    if (tplwords != (s32)(sizeof(*tpl) / 4) || endwords <= 0 || w + tplwords + endwords > (s32)(sizeof s_e19Defs / sizeof s_e19Defs[0]))
    { printf(E19 ": append rejected (weapon %d end %d words %d)\n", tplwords, endwords, w); return 0; }
    s_e19Orig = pd;
    memcpy(s_e19Defs, pd, w * 4);
    {
        WeaponObjRecord *o = (WeaponObjRecord *)(s_e19Defs + w);
        GuardRecord *n = (GuardRecord *)(s_e19Defs + ((u32 *) nat - pd));
        E.natFrom = n->PadID; E.natChr = n->chrnum; E.gunTplChr = tpl->pad;
        n->PadID = (u16) kE19Nat.pad;
        memcpy(o, tpl, tplwords * 4);
        o->flags = 0;                 /* a pickup lying on its pad, not a soldier's gun */
        o->pad = (s16) kE19Gun.pad;
        memcpy(s_e19Defs + w + tplwords, end, endwords * 4);
        E.gun = o; E.nat = n;
    }
    g_CurrentSetup.propDefs = (PropDefHeaderRecord *) s_e19Defs;
    E.spawn = *spawnPad;
    E.spawn.look.x = 1.0f; E.spawn.look.y = 0.0f; E.spawn.look.z = 0.0f;   /* east, towards the Xenia section */
    printf(E19 ": Jungle 007 egg run: %s; %s (chr %d moved from pad %d to pad %d); %s, pad %d (copy of soldier %d's AR33, %d rounds); "
           "no intro; objectives stock; no best time / completion / cheat\n",
           kE19Spawn.what, kE19Nat.what, E.natChr, E.natFrom, kE19Nat.pad, kE19Gun.what, kE19Gun.pad, E.gunTplChr, E19_GUN_ROUNDS);
    return 1;
}

/* prop.c proplvreset2, after portCavernsSetup: every stage load */
void portEgg19Setup(void)
{
    s32 stage = lvlGetCurrentStageToLoad(), pending = E.pending;
    memset(&E, 0, sizeof E);
    if (stage == LEVELID_CONTROL) { e19ControlSetup(); return; }
    if (stage != LEVELID_JUNGLE) return;
    if (!pending) return;
    if (!e19Is007Solo()) { printf(E19 ": Jungle egg pending but not 007 solo: stock Jungle\n"); return; }
    E.run = e19JungleSetup();
    if (!E.run) printf(E19 ": Jungle egg rejected: stock Jungle (normal start)\n");
}

/* bondview_r.c after the intro walk: 1 = Bond starts on our pad, no intro cinema / swirl */
s32 portEgg19StartPad(PadRecord **startpad, s32 count)
{
    if (!E.run || count <= 0 || !startpad || lvlGetCurrentStageToLoad() != LEVELID_JUNGLE || !e19Is007Solo()) return 0;
    *startpad = &E.spawn;
    printf(E19 ": Bond starts on pad %d (room %d), no intro\n", kE19Spawn.pad, E.spawn.stan ? (s32) E.spawn.stan->room : -1);
    return 1;
}

/* propobj.c: the ammo a weapon pickup gives */
s32 portEgg19PickupQty(WeaponObjRecord *wep, s32 qty)
{
    if (!E.run || wep != E.gun || !wep || wep->weaponnum != ITEM_M16 || lvlGetCurrentStageToLoad() != LEVELID_JUNGLE) return qty;
    E.pickups++;
    printf(E19 ": the corridor AR33: %d rounds (stock %d)\n", E19_GUN_ROUNDS, qty);
    return E19_GUN_ROUNDS;
}

/* file.c end_of_mission_briefing: 1 = write nothing (the egg run) */
s32 portEgg19SuppressSave(void)
{
    if (!E.run) return 0;
    printf(E19 ": egg run: no best time, completion or cheat written\n");
    return 1;
}

/* front.c init_menu0B_runstage: a stage started from the menu is never the egg */
void portEgg19MenuStart(void) { E.pending = 0; }

/* tests / diagnostics */
s32 portEgg19State(s32 *phase, s32 *cabin, s32 *ndoors, s32 *pending, s32 *run, s32 *dwell)
{
    if (phase) *phase = E.phase;
    if (cabin) *cabin = E.cabin;
    if (ndoors) *ndoors = E.ndoors;
    if (pending) *pending = E.pending;
    if (run) *run = E.run;
    if (dwell) *dwell = E.dwell;
    return E.ctl;
}
WeaponObjRecord *portEgg19Gun(void) { return E.gun; }
GuardRecord *portEgg19Natalya(void) { return E.nat; }
