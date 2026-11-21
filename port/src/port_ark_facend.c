/* Facility ending, package 1. Runtime hooks only: the stock setup, Alec's
 * dialog list (ai_19) and the ROM are not modified.
 *
 * Ids (stock Facility, UsetuparkZ.c; full v0.3 adds the offsets in the header):
 *   decoder door  propdef 102, pad 121 (8065,-510,-4016), tag 38, model 158.
 *     ai_48 (0x1007) opens it with door_open(0x26) after the decoder.
 *   gas lockdown  ai_46: door_close + door_set_lock(tag, 0x80). Same lock bit here.
 *   Alec          chr 0x43, propdef 382, pad 131, body Trevelyan 006, list 0x413.
 *     Dialog is ai_19 (0x414). "Fate." is text 0x0f. The same block sets
 *     objective bit 0x02000000 and guard_runs_to_pad(124). That bit is the
 *     cue (chrHasStageFlag / objectiveregisters1). Stock also calls alarm_on
 *     one 1800-tick wait before the line; while the door is sealed and the
 *     bit is still clear, portArkFacendAlarmHold drops that alarm after AI
 *     and before handle_alarm starts the sound, then the bit raises it.
 *   gallery door  propdef 104, pad 132 (9021, 55, -2841), the upper door.
 *   glass         tinted panes 293 / 311 / 312 (pads 10122, 10129, 10130).
 *     311 and 312 sit at z=-2535, y=207. The floor in front of them (the
 *     glass room, opposite the tanks) is around pad 159.
 *
 * Alec killing the two soldiers: they are invulnerable until he is ordered
 * to shoot, so the stock wave and Bond cannot drop them. handles_shot_actors
 * then applies his PP7 from his position. His AI is also aimed at them, but
 * the gallery is ~15 m above the bottling floor, so line of sight is not
 * relied on. That is the uncertain part of package 1.
 *
 * The glass breaks on a 15 s tick count (g_ClockTimer, 60 Hz), not on damage.
 * The three panes are marked invincible until that count so Bond cannot pop
 * them early. Package 3 owns what the squad does after PORT_ARK_FE_BROKEN.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern int snprintf(char *str, size_t size, const char *format, ...);
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "game/chrai.h"
#include "game/chr.h"
#include "game/chraction.h"
#include "game/player.h"
#include "game/bondview.h"
#include "game/propobj.h"
#include "game/loadobjectmodel.h"
#include "game/objective_status.h"
#include "port_ark_facend.h"

extern s32 portArkLive(void);
extern s32 portArkFull(void);
extern f32 get_room_data_float2(void);
extern s32 getPlayerCount(void);
extern stagesetup g_CurrentSetup;
extern StandTile *stanFindTileBelowPos(coord3d *pos, u8 *rooms, f32 *outY);
extern void chrDetectRooms(ChrRecord *self);
extern PropRecord *chrGiveWeapon(ChrRecord *self, s32 propId, ITEM_IDS item, s32 flags);
extern s32 chrGetNumFree(void);
extern void alarmDeactivate(void);
extern void sub_GAME_7F04DCB4(ObjectRecord *obj);

#define FE "ark: facend"
#define FE_PAD(n) (PORT_ARK_FE_PAD_BASE + (n))
#define FE_PD(n)  (PORT_ARK_FE_PD_BASE + (n))
#define FE_CHR(n) ((n) + PORT_ARK_FE_CHR_BASE)
#define FE_TAG(n) ((n) + PORT_ARK_FE_TAG_BASE)

/* 0xD0/0xD1 sit above the merged runway chrs (0x90..0xB6) and below the
 * special ids (0xF0+). Alec's aim list names them directly. */
#define FE_GAL_CHR0 0xD0
#define FE_GAL_CHR1 0xD1
#define FE_GAL_KILL0 (3 * 60)
#define FE_GAL_KILL1 (5 * 60)

static const u8 kAiSleep[] = {
    label(0x00)
    ai_sleep
    goto_first(0x00)
    ai_list_end
};
static const u8 kAiFireBond[] = {
    label(0x00)
    guard_try_fire_or_aim_at_target(TARGET_BOND, 0, 0x01)
    label(0x01)
    ai_sleep
    goto_first(0x00)
    ai_list_end
};
static const u8 kAiFireGal0[] = {
    label(0x00)
    guard_try_fire_or_aim_at_target(TARGET_CHR, FE_GAL_CHR0, 0x01)
    label(0x01)
    ai_sleep
    goto_first(0x00)
    ai_list_end
};
static const u8 kAiFireGal1[] = {
    label(0x00)
    guard_try_fire_or_aim_at_target(TARGET_CHR, FE_GAL_CHR1, 0x01)
    label(0x01)
    ai_sleep
    goto_first(0x00)
    ai_list_end
};

/* auth offsets from the glass-room floor pad, 70 auth apart */
static const s8 kGrid[PORT_ARK_FE_N_GLASS][2] = {
    { 0, 0 }, { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 },
    { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 },
    { 2, 0 }, { -2, 0 }, { 2, 1 }, { 2, -1 }, { -2, 1 },
    { -2, -1 }, { 0, 2 }, { 0, -2 }, { 1, 2 }, { -1, 2 },
    { 2, 2 }, { -2, 2 }
};

static struct {
    s32 phase, holdDoor, msg, near, hadSide;
    f32 prevSide;
    s32 galT, galN, galDead, galByAlec, galKilled[2];
    ChrRecord *gal[2];
    ChrRecord *base[192];
    s32 nBase;
    ChrRecord *glass[PORT_ARK_FE_N_GLASS];
    coord3d glassPos[PORT_ARK_FE_N_GLASS];
    s32 nGlass, fireOn, fireTicks, breakTicks, broken;
    ObjectRecord *pane[3];
} S;

static const char *phaseName(s32 p)
{
    static const char *const n[] = {
        "idle", "sealed", "gallery", "glass", "broken",
        "mines", "timer", "door_blast", "surrender", "level_boom"
    };
    if (p < 0 || p >= (s32)(sizeof n / sizeof n[0])) return "?";
    return n[p];
}

static f32 sc(void)
{
    f32 s = get_room_data_float2();
    return s > 0.01f ? s : 1.0f;
}

static PadRecord *padAt(s32 stock)
{
    s32 i = FE_PAD(stock);
    if (!g_CurrentSetup.pads || i < 0) return NULL;
    return &g_CurrentSetup.pads[i];
}

static s32 alive(ChrRecord *c)
{
    return c && c->model && c->prop && !chrIsDead(c);
}

static ChrRecord *alec(void)
{
    return chrFindById(NULL, FE_CHR(PORT_ARK_FE_CHR_ALEC));
}

static void setAi(ChrRecord *c, const u8 *ai)
{
    if (!c) return;
    c->ailist = (AIRecord *)ai;
    c->aioffset = 0;
    c->sleep = 0;
    c->chrflags |= CHRFLAG_00040000; /* port AI governor: run the list every tick */
}

static DoorRecord *decoderDoor(void)
{
    ObjectRecord *o = objFindByTagId(FE_TAG(PORT_ARK_FE_TAG_DOOR));
    PadRecord *pd;
    f32 best = 1.0e30f, s = sc();
    DoorRecord *near = NULL;
    s32 i;
    if (o && o->type == PROPDEF_DOOR && o->prop) return (DoorRecord *)o;
    pd = padAt(PORT_ARK_FE_PAD_DOOR);
    if (!pd) return NULL;
    for (i = 0; i < 1200; i++) {
        ObjectRecord *d = (ObjectRecord *)setupGetPtrToCommandByIndex(i);
        f32 dx, dz, dd;
        if (!d || d->type != PROPDEF_DOOR || !d->prop) continue;
        dx = d->prop->pos.x - pd->pos.x;
        dz = d->prop->pos.z - pd->pos.z;
        dd = dx * dx + dz * dz;
        if (dd < best) { best = dd; near = (DoorRecord *)d; }
    }
    if (near && best < (80.0f * s) * (80.0f * s)) return near;
    return NULL;
}

static void forceShut(DoorRecord *d)
{
    DoorRecord *s;
    if (!d) return;
    s = d;
    do {
        s->keyflags |= PORT_ARK_FE_LOCK_BIT;
        s->flags2 |= PROPFLAG2_20000000; /* guards cannot operate it */
        s = s->linkedDoor;
    } while (s && s != d);
    if (d->openstate == DOORSTATE_OPENING
        || (d->openstate != DOORSTATE_CLOSING && d->openPosition > 0.001f))
        doorActivate(d, DOORSTATE_CLOSING);
}

static void seal(DoorRecord *d)
{
    forceShut(d);
    S.phase = PORT_ARK_FE_SEALED;
    S.holdDoor = 1;
    if (!S.msg) {
        S.msg = 1;
        hudmsgBottomShow("Sealing Bottling Room");
    }
    printf(FE ": door sealed (tag %d, lock 0x%02x)\n", FE_TAG(PORT_ARK_FE_TAG_DOOR), PORT_ARK_FE_LOCK_BIT);
}

static StandTile *floorAt(f32 xAuth, f32 yAuth, f32 zAuth, f32 *fyWorld)
{
    coord3d q;
    f32 s = sc(), out = 0;
    q.x = xAuth * s;
    q.y = (yAuth + 80.0f) * s;
    q.z = zAuth * s;
    return stanFindTileBelowPos(&q, NULL, fyWorld ? fyWorld : &out);
}

static s32 moveChrAuth(ChrRecord *c, f32 x, f32 y, f32 z)
{
    f32 fy = 0, s = sc();
    StandTile *t;
    if (!alive(c)) return 0;
    t = floorAt(x, y, z, &fy);
    if (!t) return 0;
    c->prop->pos.x = x * s;
    c->prop->pos.y = fy + 22.0f * s;
    c->prop->pos.z = z * s;
    c->prop->stan = t;
    chrDetectRooms(c);
    return 1;
}

static ChrRecord *spawnBody(s32 body, s32 chrnum, s32 stockPad, const u8 *ai)
{
    PadRecord *pd = padAt(stockPad);
    PropRecord *np;
    ChrRecord *c;
    if (!pd || !pd->stan) {
        printf(FE ": pad %d has no floor, spawn skipped\n", stockPad);
        return NULL;
    }
    if (chrGetNumFree() < 3) return NULL;
    np = chrSpawnAtPad(NULL, body, -1, FE_PAD(stockPad), (AIListRecord *)ai, 0);
    if (!np || !np->chr) return NULL;
    c = np->chr;
    if (chrnum) c->chrnum = (s16)chrnum;
    chrDetectRooms(c);
    printf(FE ": spawned body %d chr 0x%02x on pad %d (merged %d)\n",
           body, (s32)c->chrnum, stockPad, FE_PAD(stockPad));
    return c;
}

static void arm(ChrRecord *c, s32 propId, ITEM_IDS item)
{
    if (!c) return;
    if (!chrGetEquippedWeaponProp(c, GUNRIGHT)) chrGiveWeapon(c, propId, item, 0);
    c->accuracyrating = 80;
}

static s32 remembered(ChrRecord *c)
{
    s32 i;
    for (i = 0; i < S.nBase; i++) if (S.base[i] == c) return 1;
    return 0;
}

static void remember(ChrRecord *c)
{
    s32 i;
    if (!c || remembered(c) || S.nBase >= (s32)(sizeof S.base / sizeof S.base[0])) return;
    for (i = 0; i < g_NumChrSlots; i++) {
        if (&g_ChrSlots[i] == c && g_ChrSlots[i].model) {
            S.base[S.nBase++] = c;
            return;
        }
    }
}

static void snapshot(void)
{
    s32 i;
    S.nBase = 0;
    for (i = 0; i < g_NumChrSlots; i++)
        if (g_ChrSlots[i].model) remember(&g_ChrSlots[i]);
}

static void alecKill(ChrRecord *a, ChrRecord *sol, s32 which)
{
    coord3d from;
    if (!alive(a) || !alive(sol) || S.galKilled[which]) return;
    sol->chrflags &= ~CHRFLAG_INVINCIBLE;
    sol->maxdamage = 1.0f;
    sol->damage = 0.0f;
    sol->lastshooter = a->chrnum;
    from = a->prop->pos;
    handles_shot_actors(sol, HIT_CHEST, &from, ITEM_WPPK, FALSE);
    if (!chrIsDead(sol)) {
        sol->damage = sol->maxdamage;
        handles_shot_actors(sol, HIT_CHEST, &from, ITEM_WPPK, FALSE);
    }
    if (!chrIsDead(sol)) sol->actiontype = ACT_DEAD;
    chrSetFiring(a, GUNRIGHT, TRUE);
    S.galKilled[which] = 1;
    S.galByAlec++;
    printf(FE ": Alec (0x%02x) shoots gallery soldier %d (chr 0x%02x)\n",
           (s32)a->chrnum, which, (s32)sol->chrnum);
}

static void beginGallery(void)
{
    ChrRecord *a = alec();
    s32 i;
    S.phase = PORT_ARK_FE_GALLERY;
    S.galT = 0;
    snapshot();
    alarmActivate();
    printf(FE ": \"Fate.\" bit 0x%08x set, alarm on\n", PORT_ARK_FE_FATE_BIT);
    if (!a) printf(FE ": Alec chr 0x%02x missing\n", FE_CHR(PORT_ARK_FE_CHR_ALEC));
    else {
        a->chrflags |= CHRFLAG_INVINCIBLE | CHRFLAG_CAN_SHOOT_CHRS;
        arm(a, PROP_CHRWPPK, ITEM_WPPK);
        setAi(a, kAiFireGal0);
    }
    for (i = 0; i < 2; i++) {
        s32 num = i ? FE_GAL_CHR1 : FE_GAL_CHR0;
        ChrRecord *c = spawnBody(BODY_Russian_Soldier, num, PORT_ARK_FE_PAD_GALLERY, kAiSleep);
        if (!c) { printf(FE ": gallery soldier %d did not spawn (free slots %d)\n", i, chrGetNumFree()); continue; }
        if (i) {
            PadRecord *pd = padAt(PORT_ARK_FE_PAD_GALLERY);
            if (pd) moveChrAuth(c, pd->pos.x / sc() + 55.0f, pd->pos.y / sc(), pd->pos.z / sc());
        }
        c->chrflags |= CHRFLAG_INVINCIBLE | CHRFLAG_CAN_SHOOT_CHRS;
        c->speedrating = 80;
        c->maxdamage = 1.0f;
        arm(c, PROP_CHRKALASH, ITEM_AK47);
        setAi(c, kAiSleep); /* a fire list would replace the walk into the room */
        S.gal[i] = c;
        S.galN++;
        remember(c);
        /* walk in along -Z (the door faces +Z, the tanks are the other way) */
        chrGoToPad(c, FE_PAD(102), SPEED_RUN);
    }
    printf(FE ": gallery wave %d/%d\n", S.galN, PORT_ARK_FE_N_GALLERY);
}

static s32 inGlass(ChrRecord *c)
{
    s32 i;
    for (i = 0; i < S.nGlass; i++) if (S.glass[i] == c) return 1;
    return 0;
}

static s32 takeable(ChrRecord *c)
{
    ChrRecord *a;
    if (!alive(c) || inGlass(c)) return 0;
    a = alec();
    if (c == a || c == S.gal[0] || c == S.gal[1]) return 0;
    return 1;
}

static s32 soldierBody(s32 b)
{
    return b == BODY_Russian_Soldier || b == BODY_Russian_Infantry || b == BODY_Janus_Special_Forces;
}

static void slotPut(ChrRecord *c, s32 i)
{
    PadRecord *pd = padAt(PORT_ARK_FE_PAD_GLASS);
    f32 x, y, z, s = sc();
    if (!pd || !c || i < 0 || i >= PORT_ARK_FE_N_GLASS) return;
    x = pd->pos.x / s + (f32)kGrid[i][0] * 70.0f;
    z = pd->pos.z / s + (f32)kGrid[i][1] * 70.0f;
    y = pd->pos.y / s;
    if (!moveChrAuth(c, x, y, z)) moveChrAuth(c, pd->pos.x / s, y, pd->pos.z / s);
    arm(c, c->bodynum == BODY_Ourumov ? PROP_CHRWPPK : PROP_CHRKALASH,
        c->bodynum == BODY_Ourumov ? ITEM_TT33 : ITEM_AK47);
    c->chrflags |= CHRFLAG_CAN_SHOOT_CHRS;
    c->chrflags &= ~CHRFLAG_INVINCIBLE;
    setAi(c, kAiFireBond);
    S.glass[i] = c;
    S.glassPos[i] = c->prop->pos;
}

static void fillGlass(void)
{
    s32 i, pass, haveO = 0;
    ChrRecord *a = alec();
    /* Ourumov first (stock ai_41 spawns him on the Fate bit; if that missed, spawn him). */
    for (i = 0; i < g_NumChrSlots; i++)
        if (takeable(&g_ChrSlots[i]) && g_ChrSlots[i].bodynum == BODY_Ourumov) haveO = 1;
    if (!haveO) {
        ChrRecord *c = spawnBody(BODY_Ourumov, FE_CHR(0x4e), PORT_ARK_FE_PAD_GLASS, kAiFireBond);
        if (c) { slotPut(c, 0); S.nGlass = 1; }
    }
    /* then soldiers spawned for the stock wave, then guards already in the Facility. */
    for (pass = 0; pass < 4 && S.nGlass < PORT_ARK_FE_N_GLASS; pass++) {
        for (i = 0; i < g_NumChrSlots && S.nGlass < PORT_ARK_FE_N_GLASS; i++) {
            ChrRecord *c = &g_ChrSlots[i];
            s32 fresh;
            if (!takeable(c)) continue;
            fresh = !remembered(c);
            if (pass == 0 && c->bodynum != BODY_Ourumov) continue;
            if (pass == 1 && !(fresh && soldierBody(c->bodynum))) continue;
            if (pass == 2 && !(soldierBody(c->bodynum) && c->chrnum >= 0x40 && c->chrnum < 0xF0)) continue;
            if (pass == 3 && c == a) continue;
            slotPut(c, S.nGlass);
            S.nGlass++;
        }
    }
    while (S.nGlass < PORT_ARK_FE_N_GLASS && chrGetNumFree() >= 3) {
        ChrRecord *c = spawnBody(BODY_Russian_Soldier, 0xC0 + S.nGlass, PORT_ARK_FE_PAD_GLASS, kAiFireBond);
        if (!c) break;
        slotPut(c, S.nGlass);
        S.nGlass++;
    }
    printf(FE ": glass room %d/%d (Ourumov %s, free slots %d)\n",
           S.nGlass, PORT_ARK_FE_N_GLASS,
           (S.nGlass > 0 && S.glass[0] && S.glass[0]->bodynum == BODY_Ourumov) ? "yes" : "no",
           chrGetNumFree());
}

static ObjectRecord *paneAt(s32 stockPd)
{
    ObjectRecord *o = (ObjectRecord *)setupGetPtrToCommandByIndex(FE_PD(stockPd));
    if (o && o->type == PROPDEF_TINTED_GLASS) return o;
    printf(FE ": propdef %d is not tinted glass (type %d)\n", FE_PD(stockPd), o ? (s32)o->type : -1);
    return NULL;
}

static void armPanes(void)
{
    s32 i, pd[3] = { PORT_ARK_FE_GLASS_A, PORT_ARK_FE_GLASS_B, PORT_ARK_FE_GLASS_C };
    for (i = 0; i < 3; i++) {
        S.pane[i] = paneAt(pd[i]);
        if (!S.pane[i]) continue;
        S.pane[i]->flags |= PROPFLAG_INVINCIBLE;
        S.pane[i]->flags2 |= PROPFLAG2_00100000; /* bulletproof until the timer */
    }
}

static void breakPanes(void)
{
    s32 i, n = 0;
    for (i = 0; i < 3; i++) {
        ObjectRecord *o = S.pane[i];
        if (!o || !o->prop) continue;
        if (o->state & PROPSTATE_DESTROYED) { n++; continue; }
        o->flags &= ~PROPFLAG_INVINCIBLE;
        sub_GAME_7F04DCB4(o);
        n++;
    }
    S.broken = 1;
    S.breakTicks = S.fireTicks;
    S.phase = PORT_ARK_FE_BROKEN;
    printf(FE ": glass broken at %d ticks (%.2f s), %d panes, phase %s (package 3)\n",
           S.breakTicks, S.breakTicks / 60.0f, n, phaseName(S.phase));
}

static void watchDoor(void)
{
    DoorRecord *d = decoderDoor();
    PadRecord *pd;
    PropRecord *bp;
    f32 s, lx, lz, len, dx, dz, side, dist, th, nearR;
    s32 wasNear;
    if (S.phase != PORT_ARK_FE_IDLE || !d || !g_CurrentPlayer || !(bp = g_CurrentPlayer->prop)) return;
    pd = padAt(PORT_ARK_FE_PAD_DOOR);
    if (!pd) return;
    s = sc();
    lx = pd->look.x; lz = pd->look.z;
    len = sqrtf(lx * lx + lz * lz);
    if (len < 0.001f) { lx = 1.0f; lz = 0.0f; len = 1.0f; }
    lx /= len; lz /= len;
    dx = bp->pos.x - pd->pos.x;
    dz = bp->pos.z - pd->pos.z;
    side = dx * lx + dz * lz;
    dist = sqrtf(dx * dx + dz * dz);
    th = 20.0f * s;
    nearR = 220.0f * s;
    wasNear = S.near;
    S.near = dist < nearR;
    if (wasNear && S.hadSide && S.prevSide < -th && side > th
        && (d->openstate == DOORSTATE_OPENING || d->openPosition > 0.05f))
        seal(d);
    if (S.near) { S.prevSide = side; S.hadSide = 1; }
    else S.hadSide = 0;
}

static void tickGallery(s32 dt)
{
    ChrRecord *a = alec();
    const u8 *aim;
    s32 i, dead = 0;
    S.galT += dt;
    if (a) {
        a->chrflags |= CHRFLAG_INVINCIBLE | CHRFLAG_CAN_SHOOT_CHRS;
        aim = (S.gal[0] && !chrIsDead(S.gal[0])) ? kAiFireGal0 : kAiFireGal1;
        if (a->ailist != (AIRecord *)aim) setAi(a, aim);
    }
    for (i = 0; i < 2; i++) {
        ChrRecord *c = S.gal[i];
        if (!c && S.galT < 90) {
            s32 num = i ? FE_GAL_CHR1 : FE_GAL_CHR0;
            c = spawnBody(BODY_Russian_Soldier, num, PORT_ARK_FE_PAD_GALLERY, kAiSleep);
            if (c) {
                c->chrflags |= CHRFLAG_INVINCIBLE | CHRFLAG_CAN_SHOOT_CHRS;
                c->speedrating = 80;
                c->maxdamage = 1.0f;
        arm(c, PROP_CHRKALASH, ITEM_AK47);
        setAi(c, kAiSleep); /* a fire list would replace the walk in */
        S.gal[i] = c;
                S.galN++;
                remember(c);
            }
        }
        if (!c) continue;
        if (!S.galKilled[i] && alive(c)) {
            c->chrflags |= CHRFLAG_INVINCIBLE;
            if (S.galT < (i ? FE_GAL_KILL1 : FE_GAL_KILL0) && c->actiontype != ACT_GOPOS)
                chrGoToPad(c, FE_PAD(102), SPEED_RUN);
        }
        if (S.galT >= (i ? FE_GAL_KILL1 : FE_GAL_KILL0)) alecKill(a, c, i);
        if (chrIsDead(c) || S.galKilled[i]) dead++;
    }
    S.galDead = dead;
    if (S.galN >= PORT_ARK_FE_N_GALLERY && dead >= PORT_ARK_FE_N_GALLERY) {
        S.phase = PORT_ARK_FE_GLASS;
        if (a) a->chrflags &= ~CHRFLAG_INVINCIBLE;
        fillGlass();
        armPanes();
        if (a) {
            setAi(a, kAiSleep);
            chrGoToPad(a, FE_PAD(PORT_ARK_FE_PAD_ALEC), SPEED_RUN);
        }
        S.fireOn = 1;
        S.fireTicks = 0;
        printf(FE ": squad firing, Alec to pad %d, glass in %d ticks\n",
               PORT_ARK_FE_PAD_ALEC, PORT_ARK_FE_GLASS_TICKS);
    }
}

static void tickGlass(s32 dt)
{
    ChrRecord *a = alec();
    if (a && alive(a)) {
        if (a->ailist != (AIRecord *)kAiSleep) setAi(a, kAiSleep);
        if (a->actiontype != ACT_GOPOS && a->actiontype != ACT_RUNPOS)
            chrGoToPad(a, FE_PAD(PORT_ARK_FE_PAD_ALEC), SPEED_RUN);
    }
    if (!S.fireOn) return;
    S.fireTicks += dt;
    if (S.fireTicks >= PORT_ARK_FE_GLASS_TICKS) breakPanes();
}

static void pinGlass(void)
{
    s32 i;
    if (S.phase != PORT_ARK_FE_GLASS) return;
    for (i = 0; i < S.nGlass; i++) {
        ChrRecord *c = S.glass[i];
        if (!alive(c)) continue;
        c->prop->pos.x = S.glassPos[i].x;
        c->prop->pos.y = S.glassPos[i].y;
        c->prop->pos.z = S.glassPos[i].z;
        if (c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS || c->actiontype == ACT_ATTACKWALK)
            c->actiontype = ACT_STAND;
    }
}

void portArkFacendReset(void)
{
    memset(&S, 0, sizeof S);
    S.breakTicks = -1;
}

void portArkFacendReleaseDoor(void)
{
    S.holdDoor = 0;
}

void portArkFacendTick(s32 dt)
{
    DoorRecord *d;
    ChrRecord *a;
    if (!portArkLive() || !portArkFull() || getPlayerCount() != 1) return;
    if (dt < 0) dt = 0;
    d = decoderDoor();
    if (S.holdDoor && S.phase >= PORT_ARK_FE_SEALED) forceShut(d);
    if (S.phase == PORT_ARK_FE_IDLE) watchDoor();
    a = alec();
    if (S.phase == PORT_ARK_FE_SEALED && chrHasStageFlag(NULL, PORT_ARK_FE_FATE_BIT)) {
        if (a && !chrIsDead(a)) beginGallery();
        else printf(FE ": Fate bit set but Alec is dead; gallery wave not started\n");
    }
    if (S.phase == PORT_ARK_FE_GALLERY) tickGallery(dt);
    else if (S.phase == PORT_ARK_FE_GLASS) tickGlass(dt);
}

void portArkFacendAlarmHold(void)
{
    pinGlass();
    if (!portArkLive() || S.phase != PORT_ARK_FE_SEALED) return;
    if (chrHasStageFlag(NULL, PORT_ARK_FE_FATE_BIT)) return;
    alarmDeactivate();
}

s32 portArkFacendPhase(void) { return S.phase; }
s32 portArkFacendDoorLocked(void)
{
    DoorRecord *d = decoderDoor();
    if (!d || S.phase < PORT_ARK_FE_SEALED) return 0;
    return (d->keyflags & PORT_ARK_FE_LOCK_BIT) != 0
        && d->openstate != DOORSTATE_OPENING
        && d->openPosition <= 0.05f;
}
s32 portArkFacendGallerySpawned(void) { return S.galN; }
s32 portArkFacendGalleryDeadByAlec(void)
{
    return S.galN >= PORT_ARK_FE_N_GALLERY && S.galByAlec >= PORT_ARK_FE_N_GALLERY
        && S.galDead >= PORT_ARK_FE_N_GALLERY;
}
s32 portArkFacendGlassSpawned(void) { return S.nGlass; }
s32 portArkFacendGlassBroken(void) { return S.broken; }
s32 portArkFacendFireTicks(void) { return S.fireTicks; }
s32 portArkFacendBreakTicks(void) { return S.broken ? S.breakTicks : -1; }

s32 portArkFacendTestOpenDoor(void)
{
    DoorRecord *d = decoderDoor();
    if (!d) return 0;
    if (d->openstate == DOORSTATE_STATIONARY && d->openPosition < 0.2f)
        doorActivate(d, DOORSTATE_OPENING);
    return 1;
}

s32 portArkFacendDoorAuth(f32 *x, f32 *y, f32 *z, f32 *lx, f32 *lz)
{
    PadRecord *pd = padAt(PORT_ARK_FE_PAD_DOOR);
    f32 s, len;
    if (!pd) return 0;
    s = sc();
    if (x) *x = pd->pos.x / s;
    if (y) *y = pd->pos.y / s;
    if (z) *z = pd->pos.z / s;
    len = sqrtf(pd->look.x * pd->look.x + pd->look.z * pd->look.z);
    if (len < 0.001f) len = 1.0f;
    if (lx) *lx = pd->look.x / len;
    if (lz) *lz = pd->look.z / len;
    return 1;
}

s32 portArkFacendStateText(char *buf, s32 cap)
{
    if (!buf || cap < 8) return 0;
    snprintf(buf, (size_t)cap,
             "facend phase=%s ticks gal=%d fire=%d break=%d sealed=%d door_locked=%d gallery=%d/%d dead_by_alec=%d glass=%d/%d alarm_hold=%d",
             phaseName(S.phase), S.galT, S.fireTicks, S.broken ? S.breakTicks : -1,
             S.phase >= PORT_ARK_FE_SEALED, portArkFacendDoorLocked(),
             S.galN, S.galDead, S.galByAlec, S.nGlass, PORT_ARK_FE_N_GLASS,
             S.phase == PORT_ARK_FE_SEALED && !chrHasStageFlag(NULL, PORT_ARK_FE_FATE_BIT));
    return 1;
}
