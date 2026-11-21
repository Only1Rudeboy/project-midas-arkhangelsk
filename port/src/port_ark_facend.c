/* Facility ending, package 1. Runtime hooks only: the stock setup, Alec's
 * dialog list (ai_19) and the ROM are not modified.
 *
 * Ids (stock Facility, UsetuparkZ.c; full v0.3 adds the offsets in the header):
 *   decoder door  propdef 102, pad 121 (8065,-510,-4016), tag 38, model 158.
 *     ai_48 (0x1007) opens it with door_open(0x26) after the decoder.
 *   gas lockdown  ai_46: door_close + door_set_lock(tag, 0x80). Same lock bit here.
 *   Alec          chr 0x43, propdef 382, pad 131, body Trevelyan 006, list 0x413.
 *     Dialog is ai_19 (0x414). "Fate." is text 0x0f. The same block sets
 *     objective bit. The setup source writes 0x02000000; CharArrayFrom32Rev
 *     stores it as runtime 0x00000002 (PORT_ARK_FE_FATE_BIT). That bit is the
 *     cue (chrHasStageFlag / objectiveregisters1). Stock also calls alarm_on
 *     one 1800-tick wait before the line; while the door is sealed and the
 *     bit is still clear, portArkFacendAlarmHold drops that alarm after AI
 *     and before handle_alarm starts the sound, then the bit raises it.
 *   gallery door  propdef 104, pad 132 (9021, 55, -2841), the upper door.
 *   glass         tinted panes 293 / 311 / 312 (pads 10122, 10129, 10130).
 *     311 and 312 sit at z=-2535, y=207. The floor in front of them (the
 *     glass room, opposite the tanks) is around pad 159.
 *
 * Alec killing the two soldiers: each one leaves the upper door on a scripted
 * arc (sprint, drop, roll, stand). Once he can see one he kneel-fires his PP7
 * at once. There is no scripted kill. After they stand they shoot Bond like
 * any other guard. A player kill is valid and Alec says so. The same exit call
 * is what package 3 uses for the jump through the broken glass.
 * The two are ai_41's first soldiers (stock chr 0x44 and 0x45), who come through
 * the gallery door. A new chr is spawned only for a slot that soldier never
 * fills. The glass squad is Ourumov plus 20 new guards. Nobody already in the
 * level is moved.
 *
 * Stock ai_41 (merged 0x1008) also spawns an Ourumov and six soldiers when the
 * Fate bit is set. Once the door is sealed those spawns are skipped, so the
 * only Ourumov is the glass-room chr 0xC0. His return list is the stock
 * hostage countdown (ai_22, merged 0x42b) and a lookup of the stock id
 * (merged 0x8e) finds him, which is what package 3 runs after the door blast.
 * The later ai_41 spawns (chr 0x25.. on runtime bit PORT_ARK_FE_HOSTAGE_BIT) are not touched.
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
extern char *getenv(const char *);
extern float fabsf(float);
extern float atan2f(float, float);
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
#include "game/initanitable.h"

extern void modelSetAnimation(Model *model, ModelAnimation *anim, s32 flip, f32 start, f32 speed, f32 merge);
extern void modelSetAnimLooping(Model *model, f32 loopframe, f32 loopmerge);
extern void setsubroty(Model *model, f32 angle);
extern s32 objectiveregisters1;
/* Fails the build if PORT_ARK_FE_BIT stops matching the values gdb saw. */
typedef char port_ark_fe_bit_check[(
    PORT_ARK_FE_FATE_BIT == 0x00000002u &&
    PORT_ARK_FE_TALK_BIT == 0x00000100u &&
    PORT_ARK_FE_LEFT_ROOM_BIT == 0x00000010u &&
    PORT_ARK_FE_SURRENDER_BIT == 0x00000020u &&
    PORT_ARK_FE_SHOT_BIT == 0x00000004u &&
    PORT_ARK_FE_HOSTAGE_BIT == 0x00000008u &&
    PORT_ARK_FE_GAS_BIT == 0x00000040u &&
    PORT_ARK_FE_LOCK_BIT == 0x80) ? 1 : -1];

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
extern s32 stanTestLineUnobstructed(StandTile **pTile, f32 p_x, f32 p_z, f32 dest_x, f32 dest_z, int cdtypes, f32 unkHeight, f32 unkA, f32 unkB, f32 unkC);
extern f32 modelGetAnimFrame(Model *model);
extern void modelSetAnimEndFrame(Model *model, f32 endframe);

#define FE "ark: facend"
#define FE_PAD(n) (PORT_ARK_FE_PAD_BASE + (n))
#define FE_PD(n)  (PORT_ARK_FE_PD_BASE + (n))
#define FE_CHR(n) ((n) + PORT_ARK_FE_CHR_BASE)
#define FE_TAG(n) ((n) + PORT_ARK_FE_TAG_BASE)

/* ai_41's first two soldiers (stock chr 0x44 and 0x45, merged 0x84 and 0x85).
 * They spawn on the upper catwalk and their floor pads (115, 116) sit under the
 * gallery door, so they are the pair that comes through propdef 104. The other
 * four stock spawns stay suppressed. Alec's aim list names these two. */
#define FE_GAL_CHR0 FE_CHR(0x44)
#define FE_GAL_CHR1 FE_CHR(0x45)
#define FE_GLASS_CHR0 0xC0
/* Sprint along the sill, arc down, roll, stand. Then they fight like any guard. */
#define FE_EXIT_N 24
#define FE_EXIT_SPRINT 20
#define FE_EXIT_ARC 40
#define FE_EXIT_ROLL 28
#define FE_EXIT_STAND 22
/* Merged ids of the stock wave ai_41 would spawn. */
#define FE_AI_DIALOG    (PORT_ARK_FE_AI_DIALOG + PORT_ARK_FE_AI_OFS) /* merged ai_19, 0x428 */
#define FE_AI_OURU      (PORT_ARK_FE_AI_OURU + PORT_ARK_FE_AI_OFS)
#define FE_AI_OURU_INIT (PORT_ARK_FE_AI_OURU_INIT + PORT_ARK_FE_AI_OFS)
#define FE_AI_SOL0      (PORT_ARK_FE_AI_SOL0 + PORT_ARK_FE_AI_OFS) /* ai_24, chr 0x84 */
#define FE_AI_SOL2      ((PORT_ARK_FE_AI_SOL0 + 2) + PORT_ARK_FE_AI_OFS) /* ai_26, first extra */
#define FE_AI_SOL5      (PORT_ARK_FE_AI_SOL5 + PORT_ARK_FE_AI_OFS)
#define FE_CHR_OURU     (PORT_ARK_FE_CHR_OURU + PORT_ARK_FE_CHR_BASE)
#define FE_CHR_SOL0     (PORT_ARK_FE_CHR_SOL0 + PORT_ARK_FE_CHR_BASE)
#define FE_CHR_SOL5     (PORT_ARK_FE_CHR_SOL5 + PORT_ARK_FE_CHR_BASE)

static const u8 kAiSleep[] = {
    label(0x00)
    ai_sleep
    goto_first(0x00)
    ai_list_end
};
/* CharArrayFrom16Rev stores the low byte first and CharArrayTo16 reads the
 * first byte as the high one. The value passed to the macro is the swap of
 * the runtime id: 0x0004 (TARGET_CHR) is written 0x0400, chr 0x84 is 0x8400.
 * Passing the runtime id makes him aim at chr 0x8400, which is nobody. */
#define FE_T(x) ((u16)((((u16)(x) & 0xffu) << 8) | (((u16)(x) >> 8) & 0xffu)))
/* chraiGoToLabel only searches forward. if_guard_is_firing(0x02) from inside
 * label 0x02 misses it and restarts the list at 0, so the kneel is reissued
 * every tick and the anim never leaves frame 0. The hold label sits below. */
static const u8 kAiFireBond[] = {
    label(0x00)
    guard_try_fire_or_aim_at_target_kneel(FE_T(TARGET_BOND), 0, 0x02)
    label(0x01)
    ai_sleep
    goto_first(0x00)
    label(0x02)
    ai_sleep
    if_guard_is_firing(0x12)
    goto_first(0x01)
    label(0x12)
    goto_first(0x02)
    ai_list_end
};
/* Kneel-fire is the command that actually calls chrlvFireWeaponRelated.
 * Bond, then Alec, then Bond again. The standing aim command never fires. */
static const u8 kAiFight[] = {
    label(0x00)
    guard_try_fire_or_aim_at_target_kneel(FE_T(TARGET_BOND), 0, 0x02)
    label(0x01)
    guard_try_fire_or_aim_at_target_kneel(FE_T(TARGET_CHR), FE_T(FE_CHR(PORT_ARK_FE_CHR_ALEC)), 0x03)
    ai_sleep
    goto_first(0x00)
    label(0x02)
    ai_sleep
    if_guard_is_firing(0x12)
    goto_first(0x01)
    label(0x12)
    goto_first(0x02)
    label(0x03)
    ai_sleep
    if_guard_is_firing(0x13)
    goto_first(0x00)
    label(0x13)
    goto_first(0x03)
    ai_list_end
};

/* Three loose rows behind the panes, seven across. Ourumov is the middle
 * of the middle row. Units are steps, not the old 70-auth knot on the table. */
static const s8 kGrid[PORT_ARK_FE_N_GLASS][2] = {
    { -3, 0 }, { -2, 0 }, { -1, 0 }, { 0, 0 }, { 1, 0 }, { 2, 0 }, { 3, 0 },
    { -3, 1 }, { -2, 1 }, { -1, 1 }, { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 },
    { -3, 2 }, { -2, 2 }, { -1, 2 }, { 0, 2 }, { 1, 2 }, { 2, 2 }, { 3, 2 }
};

static struct {
    s32 phase, holdDoor, holdStock, msg, near, hadSide;
    s32 logOuru, logSol;
    f32 prevSide;
    s32 galT, galN, galStock, galNew, galLogged, galDead, galByAlec, galByPlayer, galPraised;
    s32 galKilled[2], galReal[2], galLand[2], galAim[2], galLos[2], galHit[2];
    s32 galPinOk[2], galPinLog[2], galStepStop[2], galSteps[2], galFired[2], galBoost[2];
    coord3d galPin[2];
    s32 alarmOff;
    ChrRecord *gal[2];
    ChrRecord *level[384];   /* chrs already in the level before we spawn any */
    s32 nLevel, snapped;
    ChrRecord *glass[PORT_ARK_FE_N_GLASS];
    coord3d glassPos[PORT_ARK_FE_N_GLASS];
    s32 nGlass, fireOn, fireTicks, breakTicks, broken;
    s32 absT, sawDialog, nSpeech;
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
    S.holdStock = 1; /* ai_41's Ourumov and six soldiers stay unspawned from here on */
    if (!S.msg) {
        S.msg = 1;
        hudmsgBottomShow("Sealing Bottling Room");
    }
    printf(FE ": tick %d seal: door sealed (tag %d, lock 0x%02x)\n", S.absT, FE_TAG(PORT_ARK_FE_TAG_DOOR), PORT_ARK_FE_LOCK_BIT);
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

/* Same storey as the door: a tile whose floor is within 80 auth of the pad. */
static s32 floorNear(f32 x, f32 z, f32 yAuth, f32 *feet, s32 *room)
{
    f32 fy = 0, s = sc();
    StandTile *t = floorAt(x, yAuth, z, &fy);
    if (!t || !(fy == fy)) return 0;
    if (fabsf(fy / s - yAuth) > 80.0f) return 0;
    if (feet) *feet = fy / s;
    if (room) *room = (s32)t->room;
    return 1;
}

/* Bond's collision circle is ~7 auth. The old bottling search used spotClear,
 * which treats the 30-world-unit radius as auth/scale (~130 auth) and rejects
 * every corridor tile. Four points at 5 auth is the circle that has to fit. */
static s32 circleOk(f32 x, f32 z, f32 feet)
{
    static const f32 k[4][2] = { { 5, 0 }, { -5, 0 }, { 0, 5 }, { 0, -5 } };
    s32 i;
    for (i = 0; i < 4; i++) {
        f32 f2 = 0;
        if (!floorNear(x + k[i][0], z + k[i][1], feet, &f2, NULL)) return 0;
        if (fabsf(f2 - feet) > 4.0f) return 0;
    }
    return 1;
}

s32 portArkFacendOutsideAuth(f32 *ox, f32 *oy, f32 *oz, f32 *yaw)
{
    PadRecord *door = padAt(PORT_ARK_FE_PAD_DOOR);
    PadRecord *al = padAt(PORT_ARK_FE_PAD_ALEC);
    f32 s, lx, lz, len, into, doorX, doorY, doorZ;
    f32 bestX = 0, bestZ = 0, bestF = 0;
    s32 pass, di, si, sideHit = 0, clear = 0, room = -1;
    /* 36 auth is past watchDoor's 20-auth threshold; 96 is inside its 220-auth near test. */
    static const f32 kDist[] = { 36, 48, 64, 28, 80, 20, 96, 14 };
    static const f32 kSide[] = { 0, 12, -12, 24, -24, 36, -36 };
    if (!door) return 0;
    s = sc();
    if (s < 0.01f) return 0;
    doorX = door->pos.x / s;
    doorY = door->pos.y / s;
    doorZ = door->pos.z / s;
    lx = door->look.x;
    lz = door->look.z;
    len = sqrtf(lx * lx + lz * lz);
    if (len < 0.001f) { lx = 1.0f; lz = 0.0f; len = 1.0f; }
    lx /= len;
    lz /= len;
    /* Alec's pad is in the bottling room. The corridor is the other way, whichever
     * way the door look actually points. */
    if (al) {
        f32 dx = al->pos.x / s - doorX, dz = al->pos.z / s - doorZ;
        into = dx * lx + dz * lz;
    } else into = 1.0f;
    for (pass = 0; pass < 2 && !sideHit; pass++) {
        /* pass 0 is away from Alec (the corridor). pass 1 only if that side has no floor. */
        f32 sgn = (pass == 0 ? -1.0f : 1.0f) * (into >= 0.0f ? 1.0f : -1.0f);
        for (di = 0; di < 8 && !clear; di++)
        for (si = 0; si < 7 && !clear; si++) {
            f32 x = doorX + lx * sgn * kDist[di] + lz * kSide[si];
            f32 z = doorZ + lz * sgn * kDist[di] - lx * kSide[si];
            f32 feet;
            s32 rm;
            if (!floorNear(x, z, doorY, &feet, &rm)) continue;
            if (!sideHit) { bestX = x; bestZ = z; bestF = feet; room = rm; sideHit = 1; }
            if (circleOk(x, z, feet)) {
                bestX = x; bestZ = z; bestF = feet; room = rm;
                clear = 1;
            }
        }
    }
    if (!sideHit) {
        printf(FE ": no corridor floor by door pad %d (auth %.1f %.1f %.1f, look %.2f %.2f, Alec is %s the look)\n",
               FE_PAD(PORT_ARK_FE_PAD_DOOR), doorX, doorY, doorZ, lx, lz, into >= 0.0f ? "along" : "against");
        return 0;
    }
    if (ox) *ox = bestX;
    if (oy) *oy = bestF;
    if (oz) *oz = bestZ;
    if (yaw) {
        f32 fx = into >= 0.0f ? lx : -lx, fz = into >= 0.0f ? lz : -lz;
        f32 yw = 6.28318530718f - atan2f(fx, fz);
        if (yw >= 6.28318530718f) yw -= 6.28318530718f;
        *yaw = yw;
    }
    printf(FE ": corridor spot %.1f %.1f %.1f room %d (%s), %.0f auth %s the door, Alec %s the look\n",
           bestX, bestF, bestZ, room, clear ? "clear" : "floor only",
           fabsf((bestX - doorX) * lx + (bestZ - doorZ) * lz),
           ((bestX - doorX) * lx + (bestZ - doorZ) * lz) * (into >= 0.0f ? 1.0f : -1.0f) < 0.0f ? "outside" : "inside",
           into >= 0.0f ? "along" : "against");
    return 1;
}

/* Alec's list id in the merged setup, or -1 if the pointer is not one of those lists. */
static s32 listId(const AIRecord *list)
{
    s32 i;
    if (!list || !g_CurrentSetup.ailists) return -1;
    for (i = 0; g_CurrentSetup.ailists[i].ailist; i++)
        if (g_CurrentSetup.ailists[i].ailist == list) return (s32)g_CurrentSetup.ailists[i].ID;
    return -1;
}

static s32 alecAuth(f32 *x, f32 *y, f32 *z)
{
    ChrRecord *a = alec();
    f32 s = sc();
    if (!alive(a)) return 0;
    if (x) *x = a->prop->pos.x / s;
    if (y) *y = a->prop->pos.y / s;
    if (z) *z = a->prop->pos.z / s;
    return 1;
}

s32 portArkFacendAlecAtTalk(void)
{
    PadRecord *pd = padAt(PORT_ARK_FE_PAD_ALEC);
    f32 ax, ay, az, s, dx, dz;
    if (!pd || !alecAuth(&ax, &ay, &az)) return 0;
    s = sc();
    dx = ax - pd->pos.x / s;
    dz = az - pd->pos.z / s;
    return dx * dx + dz * dz < 18.0f * 18.0f;
}

s32 portArkFacendInFrontOfAlec(f32 *ox, f32 *oy, f32 *oz, f32 *yaw)
{
    PadRecord *talk = padAt(PORT_ARK_FE_PAD_ALEC);
    f32 s, lx, lz, len, ax, ay, az, bestX = 0, bestZ = 0, bestF = 0;
    s32 di, si, hit = 0, clear = 0, room = -1;
    /* Along the pad look (the way he faces once he arrives), then to either side.
     * Not on the pad, and not on the line he walks from pad 131. */
    static const f32 kDist[] = { 40.0f, 55.0f, 28.0f, 70.0f };
    static const f32 kSide[] = { 0.0f, 18.0f, -18.0f, 32.0f, -32.0f };
    if (!talk) return 0;
    s = sc();
    ax = talk->pos.x / s;
    ay = talk->pos.y / s;
    az = talk->pos.z / s;
    lx = talk->look.x;
    lz = talk->look.z;
    len = sqrtf(lx * lx + lz * lz);
    if (len < 0.001f) { lx = 0.0f; lz = -1.0f; len = 1.0f; }
    lx /= len;
    lz /= len;
    for (di = 0; di < 4 && !clear; di++)
    for (si = 0; si < 5 && !clear; si++) {
        f32 x = ax + lx * kDist[di] + lz * kSide[si];
        f32 z = az + lz * kDist[di] - lx * kSide[si];
        f32 feet;
        s32 rm;
        if (!floorNear(x, z, ay, &feet, &rm)) continue;
        if (!hit) { bestX = x; bestZ = z; bestF = feet; room = rm; hit = 1; }
        if (circleOk(x, z, feet)) {
            bestX = x; bestZ = z; bestF = feet; room = rm;
            clear = 1;
        }
    }
    if (!hit) {
        printf(FE ": no floor in front of Alec's pad %d (auth %.1f %.1f %.1f look %.2f %.2f)\n",
               FE_PAD(PORT_ARK_FE_PAD_ALEC), ax, ay, az, lx, lz);
        return 0;
    }
    if (ox) *ox = bestX;
    if (oy) *oy = bestF;
    if (oz) *oz = bestZ;
    if (yaw) {
        f32 yw = 6.28318530718f - atan2f(-lx, -lz);
        if (yw >= 6.28318530718f) yw -= 6.28318530718f;
        *yaw = yw;
    }
    printf(FE ": in front of Alec %.1f %.1f %.1f room %d (%s), %.0f auth along his look\n",
           bestX, bestF, bestZ, room, clear ? "clear" : "floor only",
           fabsf((bestX - ax) * lx + (bestZ - az) * lz));
    return 1;
}

static void noteAlecDialog(void)
{
    ChrRecord *a = alec();
    s32 id;
    if (S.sawDialog || !a) return;
    id = listId(a->ailist);
    if (id != FE_AI_DIALOG) return;
    S.sawDialog = 1;
    printf(FE ": tick %d alec dialog start (list 0x%03x)\n", S.absT, id);
}

s32 portArkFacendAlecWhy(char *buf, s32 cap)
{
    ChrRecord *a = alec();
    PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    f32 s = sc(), ax, ay, az, bx = 0, by = 0, bz = 0, best = 1.0e30f, dist = -1;
    s32 i, id = -1, pad = -1, los = 0;
    if (!buf || cap < 8) return 0;
    if (!alive(a)) {
        snprintf(buf, (size_t)cap, "Alec chr 0x%02x missing", FE_CHR(PORT_ARK_FE_CHR_ALEC));
        return 1;
    }
    id = listId(a->ailist);
    ax = a->prop->pos.x / s; ay = a->prop->pos.y / s; az = a->prop->pos.z / s;
    if (g_CurrentSetup.pads)
        for (i = 0; g_CurrentSetup.pads[i].plink && i < 2000; i++) {
            f32 dx = g_CurrentSetup.pads[i].pos.x / s - ax;
            f32 dz = g_CurrentSetup.pads[i].pos.z / s - az;
            f32 d2 = dx * dx + dz * dz;
            if (d2 < best) { best = d2; pad = i; }
        }
    if (bp) {
        bx = bp->pos.x / s; by = bp->pos.y / s; bz = bp->pos.z / s;
        dist = sqrtf((ax - bx) * (ax - bx) + (az - bz) * (az - bz));
    }
    los = chrCanSeeBond(a) ? 1 : 0;
    {
        /* 0x1900 in ai_19 is bytes 00 19: 0x19 decimetres * 10 = 250 world units (2.5 m).
         * chrGetDistanceToBond is the 3D world distance, y included. "stopped" is only
         * ACT_STAND / a finished ACT_ANIM / ACT_PATROL, so ACT_ATTACK (8) never takes that exit. */
        extern s32 g_SeenBondRecentlyGuardCount;
        static const char *actn[] = {
            "init", "stand", "kneel", "anim", "die", "dead", "argh", "preargh",
            "attack", "attackwalk", "attackroll", "sidestep", "jumpout", "runpos", "patrol", "gopos"
        };
        s32 act = (s32)a->actiontype;
        f32 dw = chrGetDistanceToBond(a);
        const char *an = (act >= 0 && act < (s32)(sizeof actn / sizeof actn[0])) ? actn[act] : "?";
        snprintf(buf, (size_t)cap,
                 "Alec list %s0x%x pos %.0f %.0f %.0f nearest pad %d (%.0f auth) act %s (%d), Bond %.0f %.0f %.0f dist %.0f auth / %.0f world (talk < 250) dy %.0f world seen %d texts %d LOS %s",
                 id < 0 ? "unlisted " : "", id < 0 ? 0 : id, ax, ay, az, pad,
                 best < 1.0e29f ? sqrtf(best) : -1.0f, an, act, bx, by, bz, dist, dw,
                 bp ? (a->prop->pos.y - bp->pos.y) : 0.0f, g_SeenBondRecentlyGuardCount, S.nSpeech,
                 los ? "yes" : "no");
    }
    return 1;
}

void portArkFacendNoteSpeech(ChrRecord *chr, s32 textId)
{
    if (!chr || chr->chrnum != (s16)FE_CHR(PORT_ARK_FE_CHR_ALEC)) return;
    S.nSpeech++;
    printf(FE ": tick %d alec text 0x%04x\n", S.absT, textId);
}

s32 portArkFacendSpeechCount(void) { return S.nSpeech; }

/* Inside the bottling room, on the way from the decoder door toward Alec, far
 * enough that he can stop in front of Bond (his collision circle is ~30 world
 * units, about 130 auth) and inside ai_19's 250-world-unit talk range. */
s32 portArkFacendTalkSpot(f32 *ox, f32 *oy, f32 *oz, f32 *yaw)
{
    PadRecord *door = padAt(PORT_ARK_FE_PAD_DOOR);
    PadRecord *talk = padAt(PORT_ARK_FE_PAD_ALEC);
    f32 s, lx, lz, len, into, dx, dz, doorX, doorY, doorZ;
    f32 bestX = 0, bestZ = 0, bestF = 0;
    s32 di, si, hit = 0, clear = 0, room = -1;
    static const f32 kDist[] = { 150.0f, 190.0f, 110.0f, 230.0f };
    static const f32 kSide[] = { 0.0f, 20.0f, -20.0f, 36.0f, -36.0f };
    if (!door) return 0;
    s = sc();
    doorX = door->pos.x / s; doorY = door->pos.y / s; doorZ = door->pos.z / s;
    lx = door->look.x; lz = door->look.z;
    len = sqrtf(lx * lx + lz * lz);
    if (len < 0.001f) { lx = 1.0f; lz = 0.0f; len = 1.0f; }
    lx /= len; lz /= len;
    if (talk) {
        dx = talk->pos.x / s - doorX; dz = talk->pos.z / s - doorZ;
        into = dx * lx + dz * lz;
    } else into = 1.0f;
    if (into < 0.0f) { lx = -lx; lz = -lz; }
    for (di = 0; di < 4 && !clear; di++)
    for (si = 0; si < 5 && !clear; si++) {
        f32 x = doorX + lx * kDist[di] + lz * kSide[si];
        f32 z = doorZ + lz * kDist[di] - lx * kSide[si];
        f32 feet; s32 rm;
        if (!floorNear(x, z, doorY, &feet, &rm)) continue;
        if (!hit) { bestX = x; bestZ = z; bestF = feet; room = rm; hit = 1; }
        if (circleOk(x, z, feet)) { bestX = x; bestZ = z; bestF = feet; room = rm; clear = 1; }
    }
    if (!hit) {
        printf(FE ": no floor inside the bottling room along the door look\n");
        return 0;
    }
    if (ox) *ox = bestX;
    if (oy) *oy = bestF;
    if (oz) *oz = bestZ;
    if (yaw) {
        f32 yw = 6.28318530718f - atan2f(-lx, -lz);
        if (yw >= 6.28318530718f) yw -= 6.28318530718f;
        *yaw = yw;
    }
    printf(FE ": talk spot %.1f %.1f %.1f room %d (%s), %.0f auth inside the door\n",
           bestX, bestF, bestZ, room, clear ? "clear" : "floor only",
           fabsf((bestX - doorX) * lx + (bestZ - doorZ) * lz));
    return 1;
}

s32 portArkFacendTestSkipToFate(void)
{
    const char *c = getenv("GE_ARKCHECK");
    const char *f = getenv("GE_ARK_FACEND");
    ChrRecord *a = alec();
    u8 *p;
    s32 off, n, sz;
    if (!c || !c[0] || c[0] == '0' || !f || !f[0] || f[0] == '0') return 0;
    if (!alive(a)) return 0;
    if (listId(a->ailist) != FE_AI_DIALOG) {
        AIRecord *list = ailistFindById(FE_AI_DIALOG);
        if (!list) return 0;
        a->ailist = list;
        a->aioffset = 0;
        a->sleep = 0;
    }
    p = (u8 *)a->ailist;
    off = 0;
    for (n = 0; n < 400; n++) {
        sz = chraiitemsize(p, off);
        if (sz <= 0) return 0;
        if (p[off] == 0x02 && p[off + 1] == 0x07) {
            a->aioffset = off;
            a->sleep = 0;
            printf(FE ": tick %d TEST ONLY (GE_ARKCHECK): Alec skipped to ai_19 label 0x07 (Fate)\n", S.absT);
            return 1;
        }
        if (p[off] == 0x04) return 0; /* end of list, no Fate label */
        off += sz;
    }
    return 0;
}

s32 portArkFacendTestJumpDialog(void)
{
    const char *c = getenv("GE_ARKCHECK");
    const char *f = getenv("GE_ARK_FACEND");
    ChrRecord *a = alec();
    AIRecord *list;
    if (!c || !c[0] || c[0] == '0' || !f || !f[0] || f[0] == '0') return 0;
    list = ailistFindById(FE_AI_DIALOG);
    if (!alive(a) || !list || a->ailist == list) return 0;
    /* The stock jump: his list becomes ai_19. No governor flag, so this is not a combat override. */
    a->ailist = list;
    a->aioffset = 0;
    a->sleep = 0;
    printf(FE ": tick %d TEST ONLY (GE_ARKCHECK): Alec jumped to dialog list 0x%03x\n", S.absT, FE_AI_DIALOG);
    return 1;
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

/* Chrs that were already alive before this event spawned anyone. */
static void snapLevel(void)
{
    s32 i;
    if (S.snapped) return;
    S.snapped = 1;
    S.nLevel = 0;
    for (i = 0; i < g_NumChrSlots && S.nLevel < (s32)(sizeof S.level / sizeof S.level[0]); i++)
        if (g_ChrSlots[i].model) S.level[S.nLevel++] = &g_ChrSlots[i];
}

static s32 wasHere(ChrRecord *c)
{
    s32 i;
    for (i = 0; i < S.nLevel; i++) if (S.level[i] == c) return 1;
    return 0;
}

/* No stock caption fits "nice shot". This is a runtime subtitle, English, not a text bank. */
static void alecPraise(void)
{
    if (S.galPraised) return;
    S.galPraised = 1;
    hudmsgTopShow("Trevelyan: Nice shot, James.\n");
    printf(FE ": tick %d alec text (runtime) Nice shot, James.\n", S.absT);
}

void portArkFacendNoteHit(ChrRecord *c, s32 byPlayer)
{
    s32 i;
    if (!c || S.phase != PORT_ARK_FE_GALLERY) return;
    for (i = 0; i < 2; i++) {
        if (S.gal[i] != c || S.galKilled[i]) continue;
        S.galHit[i] = byPlayer ? 2 : 1;
    }
}

void portArkFacendNoteFired(ChrRecord *c)
{
    s32 i;
    if (!c) return;
    for (i = 0; i < 2; i++) {
        if (S.gal[i] != c || S.galFired[i]) continue;
        S.galFired[i] = 1;
        printf(FE ": tick %d gallery soldier %d fired\n", S.absT, i);
    }
}

s32 portArkFacendGalleryFired(s32 i)
{
    if (i < 0 || i > 1) return 0;
    return S.galFired[i];
}

s32 portArkFacendWantEnglish(void)
{
    static s32 spec = -1;
    const char *e;
    if (spec < 0) {
        e = getenv("GE_ARK_FACEND");
        spec = (e && e[0] && e[0] != '0') ? 1 : 0;
    }
    /* The box default is Deutsch, which turned "Fate." into "Schicksal.".
     * The ending's own lines stay the English ROM text. */
    if (spec) return 1;
    return portArkLive() && S.phase >= PORT_ARK_FE_SEALED;
}

static void beginGallery(void)
{
    ChrRecord *a = alec();
    S.phase = PORT_ARK_FE_GALLERY;
    S.galT = 0;
    alarmActivate();
    printf(FE ": tick %d fate: bit 0x%08x set, alarm on\n", S.absT, PORT_ARK_FE_FATE_BIT);
    if (!a) printf(FE ": Alec chr 0x%02x missing\n", FE_CHR(PORT_ARK_FE_CHR_ALEC));
    else {
        a->chrflags |= CHRFLAG_INVINCIBLE | CHRFLAG_CAN_SHOOT_CHRS;
        arm(a, PROP_CHRWPPK, ITEM_WPPK);
        a->accuracyrating = 100; /* arm() leaves this at 80; he should actually hit */
        setAi(a, kAiSleep); /* the kneel-fire call owns the attack; a fire list would restart it */
    }
}

/* Opening exit. The prop is moved by hand; the clips are stock and play with
 * root motion off, so the same helper covers the gallery drop and (package 3)
 * the jump out of the glass room. Slots are not tied to a phase. */
static struct {
    ChrRecord *c;
    s32 t, stage, anim;
    coord3d a, b;
} s_exit[FE_EXIT_N];

static void playExitAnim(ChrRecord *c, s32 which)
{
    static const s32 kPtr[3] = {
        PTR_ANIM_sprinting_one_handed_weapon,
        PTR_ANIM_fire_roll_left,
        PTR_ANIM_standing_up
    };
    if (!c || !c->model || !ptr_animation_table || which < 0 || which > 2) return;
    modelSetAnimation(c->model, (ModelAnimation *)&ptr_animation_table->data[kPtr[which]],
                      0, 0.0f, 0.5f, 0.0f);
    if (which == 0) modelSetAnimLooping(c->model, 0.0f, 0.0f);
    c->actiontype = ACT_ANIM;
    c->act_anim.unk02c = 0;
    c->act_anim.holdLastFrame = 1; /* tick anim kneels when this is 0 and the clip ends */
    c->act_anim.playSfx = 0;
    c->act_anim.idleOnEnd = 0;
    c->act_anim.noTranslate = 1;
    c->sleep = 0;
}

static s32 exitFind(ChrRecord *c, s32 make)
{
    s32 i, free = -1;
    for (i = 0; i < FE_EXIT_N; i++) {
        if (s_exit[i].c == c) return i;
        if (!s_exit[i].c && free < 0) free = i;
    }
    if (!make || free < 0) return -1;
    memset(&s_exit[free], 0, sizeof s_exit[free]);
    s_exit[free].c = c;
    s_exit[free].anim = -1;
    return free;
}

s32 portArkFacendExitBegin(ChrRecord *chr, f32 x0, f32 y0, f32 z0, f32 x1, f32 y1, f32 z1)
{
    s32 i;
    if (!chr || !chr->prop) return 0;
    i = exitFind(chr, 1);
    if (i < 0) {
        printf(FE ": opening exit has no free slot\n");
        return 0;
    }
    s_exit[i].a.x = x0; s_exit[i].a.y = y0; s_exit[i].a.z = z0;
    s_exit[i].b.x = x1; s_exit[i].b.y = y1; s_exit[i].b.z = z1;
    s_exit[i].t = 0;
    s_exit[i].stage = 0;
    s_exit[i].anim = 0;
    chr->prop->pos = s_exit[i].a;
    if (chr->model) setsubroty(chr->model, atan2f(x1 - x0, z1 - z0));
    playExitAnim(chr, 0);
    printf(FE ": tick %d opening exit chr 0x%02x (%.0f,%.0f,%.0f) -> (%.0f,%.0f,%.0f)\n",
           S.absT, (s32)chr->chrnum, x0, y0, z0, x1, y1, z1);
    return 1;
}

s32 portArkFacendExitLanded(ChrRecord *chr)
{
    s32 i = exitFind(chr, 0);
    return i >= 0 && s_exit[i].stage >= 2;
}

s32 portArkFacendExitDone(ChrRecord *chr)
{
    s32 i = exitFind(chr, 0);
    return i >= 0 && s_exit[i].stage >= 4;
}

static void stampExit(s32 i)
{
    ChrRecord *c = s_exit[i].c;
    s32 t, stage, local, dur, anim;
    f32 u, y, lift;
    if (!c || !c->prop || chrIsDead(c)) { s_exit[i].c = NULL; return; }
    t = s_exit[i].t;
    if (t < FE_EXIT_SPRINT) {
        stage = 0; local = t; dur = FE_EXIT_SPRINT; anim = 0;
    } else if (t < FE_EXIT_SPRINT + FE_EXIT_ARC) {
        stage = 1; local = t - FE_EXIT_SPRINT; dur = FE_EXIT_ARC; anim = 0;
    } else if (t < FE_EXIT_SPRINT + FE_EXIT_ARC + FE_EXIT_ROLL) {
        stage = 2; local = t - FE_EXIT_SPRINT - FE_EXIT_ARC; dur = FE_EXIT_ROLL; anim = 1;
    } else if (t < FE_EXIT_SPRINT + FE_EXIT_ARC + FE_EXIT_ROLL + FE_EXIT_STAND) {
        stage = 3; local = t - FE_EXIT_SPRINT - FE_EXIT_ARC - FE_EXIT_ROLL; dur = FE_EXIT_STAND; anim = 2;
    } else {
        /* A large dt can skip the last stand frame. Leave them on the landing,
         * not wherever the previous sample happened to be. */
        s_exit[i].stage = 4;
        c->prop->pos = s_exit[i].b;
        chrDetectRooms(c);
        return;
    }
    s_exit[i].stage = stage;
    if (s_exit[i].anim != anim) {
        playExitAnim(c, anim);
        s_exit[i].anim = anim;
    }
    u = dur > 0 ? (f32)local / (f32)dur : 1.0f;
    if (u < 0.0f) u = 0.0f;
    if (u > 1.0f) u = 1.0f;
    if (stage == 0) {
        f32 h = u * 0.35f;
        c->prop->pos.x = s_exit[i].a.x + (s_exit[i].b.x - s_exit[i].a.x) * h;
        c->prop->pos.z = s_exit[i].a.z + (s_exit[i].b.z - s_exit[i].a.z) * h;
        c->prop->pos.y = s_exit[i].a.y;
    } else if (stage == 1) {
        f32 h = 0.35f + u * 0.65f;
        c->prop->pos.x = s_exit[i].a.x + (s_exit[i].b.x - s_exit[i].a.x) * h;
        c->prop->pos.z = s_exit[i].a.z + (s_exit[i].b.z - s_exit[i].a.z) * h;
        y = s_exit[i].a.y + (s_exit[i].b.y - s_exit[i].a.y) * u;
        lift = s_exit[i].a.y - s_exit[i].b.y;
        if (lift < 0.0f) lift = -lift;
        c->prop->pos.y = y + lift * 0.12f * 4.0f * u * (1.0f - u);
    } else {
        c->prop->pos = s_exit[i].b;
    }
    chrDetectRooms(c);
}

static void advanceExits(s32 dt)
{
    s32 i;
    if (dt < 0) dt = 0;
    for (i = 0; i < FE_EXIT_N; i++) {
        if (s_exit[i].c && s_exit[i].stage < 4) s_exit[i].t += dt;
    }
}

static void stampExits(void)
{
    s32 i;
    for (i = 0; i < FE_EXIT_N; i++) if (s_exit[i].c) stampExit(i);
}

/* Setup literals are byte-reversed at runtime. Log the mapping once and shout
 * if a future edit of PORT_ARK_FE_BIT stops matching the gdb'd values. */
static void bitCheck(void)
{
    static s32 once;
    u32 fate = PORT_ARK_FE_FATE_BIT, talk = PORT_ARK_FE_TALK_BIT, left = PORT_ARK_FE_LEFT_ROOM_BIT;
    u32 surrender = PORT_ARK_FE_SURRENDER_BIT, shot = PORT_ARK_FE_SHOT_BIT;
    u32 hostage = PORT_ARK_FE_HOSTAGE_BIT, gas = PORT_ARK_FE_GAS_BIT;
    if (once) return;
    once = 1;
    if (fate != 0x00000002u || talk != 0x00000100u || left != 0x00000010u
        || surrender != 0x00000020u || shot != 0x00000004u
        || hostage != 0x00000008u || gas != 0x00000040u
        || PORT_ARK_FE_LOCK_BIT != 0x80)
        printf(FE ": BIT SWAP SELF-CHECK FAILED fate %08x talk %08x left %08x surrender %08x shot %08x hostage %08x gas %08x lock %02x\n",
               fate, talk, left, surrender, shot, hostage, gas, PORT_ARK_FE_LOCK_BIT);
    else
        printf(FE ": stage bits: fate setup 0x02000000 -> runtime 0x%08x; talk 0x%08x left 0x%08x surrender 0x%08x shot 0x%08x hostage 0x%08x gas 0x%08x; door lock byte 0x%02x\n",
               fate, talk, left, surrender, shot, hostage, gas, PORT_ARK_FE_LOCK_BIT);
}

/* Chest-height line from Alec to a world point. Same test galLos uses. */
static s32 lineClear(ChrRecord *a, f32 xWorld, f32 zWorld)
{
    StandTile *st;
    f32 h;
    if (!a || !a->prop || !a->prop->stan) return 0;
    st = a->prop->stan;
    h = a->chrheight > 20.0f ? a->chrheight - 20.0f : 40.0f;
    return stanTestLineUnobstructed(&st, a->prop->pos.x, a->prop->pos.z, xWorld, zWorld,
        CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER | CDTYPE_AIOPAQUE,
        h, h, 0.0f, 1.0f) ? 1 : 0;
}

/* Farthest bottling-floor point toward the gallery door that Alec can still see.
 * The old landing was 80 auth out of the door, behind the wall. */
static s32 pickLanding(s32 i, f32 *ox, f32 *oz, f32 *fyWorld)
{
    ChrRecord *a = alec();
    PadRecord *door = padAt(PORT_ARK_FE_PAD_DOOR);
    PadRecord *gal = padAt(PORT_ARK_FE_PAD_GALLERY);
    f32 s, ax, az, gx, gz, y, dx, dz, len, bestX = 0, bestZ = 0, bestD = -1, fy = 0;
    s32 step;
    if (!a || !a->prop || !door) return 0;
    s = sc();
    ax = a->prop->pos.x / s;
    az = a->prop->pos.z / s;
    y = door->pos.y / s;
    gx = gal ? gal->pos.x / s : ax;
    gz = gal ? gal->pos.z / s : az;
    dx = gx - ax;
    dz = gz - az;
    len = sqrtf(dx * dx + dz * dz);
    if (len < 1.0f) { dx = 0.0f; dz = -1.0f; len = 1.0f; }
    dx /= len; dz /= len;
    for (step = 0; step < 36; step++) {
        f32 dist = 80.0f + (f32)step * 30.0f;
        f32 side = i ? 50.0f : -50.0f;
        f32 x = ax + dx * dist - dz * side;
        f32 z = az + dz * dist + dx * side;
        f32 floorY = 0;
        StandTile *t;
        if (dist > len - 40.0f) break;
        t = floorAt(x, y, z, &floorY);
        if (!t || !(floorY == floorY) || fabsf(floorY / s - y) > 80.0f) continue;
        if (!lineClear(a, x * s, z * s)) continue;
        bestD = dist; bestX = x; bestZ = z; fy = floorY;
    }
    if (bestD < 0) {
        bestX = ax + dx * 90.0f - dz * (i ? 40.0f : -40.0f);
        bestZ = az + dz * 90.0f + dx * (i ? 40.0f : -40.0f);
        if (!floorAt(bestX, y, bestZ, &fy) || !(fy == fy)) fy = a->prop->pos.y;
    }
    if (ox) *ox = bestX;
    if (oz) *oz = bestZ;
    if (fyWorld) *fyWorld = fy;
    printf(FE ": landing %d auth %.0f %.0f, %.0f from Alec, LOS %s\n",
           i, bestX, bestZ, bestD, lineClear(a, bestX * s, bestZ * s) ? "yes" : "no");
    return 1;
}

/* Put a gallery soldier on the upper door and drop him into the room. isNew is 0
 * for a stock ai_41 spawn (chr 0x84 / 0x85) and 1 for a filler we had to add. */
static void claimGal(ChrRecord *c, s32 i, s32 isNew)
{
    PadRecord *pd = padAt(PORT_ARK_FE_PAD_GALLERY);
    f32 s = sc(), ex = 0, ez = 0, fy = 0;
    if (!c || !c->prop || S.gal[i]) return;
    if (pd) moveChrAuth(c, pd->pos.x / s + (i ? 55.0f : 0.0f), pd->pos.y / s, pd->pos.z / s);
    c->chrflags |= CHRFLAG_INVINCIBLE | CHRFLAG_CAN_SHOOT_CHRS;
    c->speedrating = 80;
    c->maxdamage = 8.0f;
    c->alertness = 255;
    /* One-handed: the crouched rifle clip's shot frames sit past the pose
     * Alec kills them in. The pistol kneel reaches its shot. */
    arm(c, PROP_CHRWPPK, ITEM_WPPK);
    setAi(c, kAiSleep); /* the exit owns him until he is on the floor */
    S.gal[i] = c;
    S.galN++;
    if (isNew) S.galNew++; else S.galStock++;
    if (!pickLanding(i, &ex, &ez, &fy)) {
        ex = c->prop->pos.x / s;
        ez = c->prop->pos.z / s;
        fy = c->prop->pos.y;
    }
    S.galPin[i].x = ex * s;
    S.galPin[i].y = fy;
    S.galPin[i].z = ez * s;
    S.galPinOk[i] = 1;
    portArkFacendExitBegin(c, c->prop->pos.x, c->prop->pos.y, c->prop->pos.z,
                           S.galPin[i].x, S.galPin[i].y, S.galPin[i].z);
    printf(FE ": tick %d gallery %s soldier %d chr 0x%02x landing world %.1f %.1f %.1f\n",
           S.absT, isNew ? "new" : "stock", i, (s32)c->chrnum,
           S.galPin[i].x, S.galPin[i].y, S.galPin[i].z);
}

/* Hold him on the bottling floor at the landing. The combat list must not
 * path him back up to the gallery, and a step that probes from gallery
 * height finds the gallery floor and leaves him there. */
static void pinSoldier(ChrRecord *c, s32 i)
{
    PadRecord *door = padAt(PORT_ARK_FE_PAD_DOOR);
    f32 s, fy = 0, yAuth;
    StandTile *t;
    if (!c || !c->prop || !S.galPinOk[i] || !door) return;
    s = sc();
    yAuth = door->pos.y / s;
    t = floorAt(S.galPin[i].x / s, yAuth, S.galPin[i].z / s, &fy);
    if (!t || !(fy == fy) || fabsf((fy - door->pos.y) / s) > 60.0f) {
        if (!S.galPinLog[i])
            printf(FE ": pin soldier %d rejected floor y %.1f (door y %.1f)\n",
                   i, fy, door->pos.y);
        return;
    }
    c->prop->pos.x = S.galPin[i].x;
    c->prop->pos.y = fy + 22.0f * s;
    c->prop->pos.z = S.galPin[i].z;
    c->prop->stan = t;
    chrDetectRooms(c);
    if (!S.galPinLog[i]) {
        S.galPinLog[i] = 1;
        printf(FE ": pinned soldier %d world %.1f %.1f %.1f (landing %.1f %.1f %.1f, room %d)\n",
               i, c->prop->pos.x, c->prop->pos.y, c->prop->pos.z,
               S.galPin[i].x, fy, S.galPin[i].z, (s32)t->room);
    }
}

static void slotPut(ChrRecord *c, s32 i)
{
    PadRecord *pd = padAt(PORT_ARK_FE_PAD_GLASS);
    PadRecord *door = padAt(PORT_ARK_FE_PAD_DOOR);
    f32 x, y, z, s = sc(), ox, oz, ix, iz, len;
    s32 k;
    static const f32 kTry[3] = { 1.0f, 0.65f, 1.3f };
    if (!pd || !c || i < 0 || i >= PORT_ARK_FE_N_GLASS) return;
    s = sc();
    y = pd->pos.y / s;
    /* Into the room, away from the bottling door, so the rows sit behind the panes. */
    ix = door ? pd->pos.x - door->pos.x : 0.0f;
    iz = door ? pd->pos.z - door->pos.z : 1.0f;
    len = sqrtf(ix * ix + iz * iz);
    if (len < 1.0f) { ix = 0.0f; iz = 1.0f; len = 1.0f; }
    ix /= len; iz /= len;
    ox = (f32)kGrid[i][0] * 130.0f;
    oz = (f32)kGrid[i][1] * 160.0f;
    x = pd->pos.x / s + (-iz) * ox + ix * oz;
    z = pd->pos.z / s + ix * ox + iz * oz;
    for (k = 0; k < 3; k++) {
        if (moveChrAuth(c, pd->pos.x / s + (x - pd->pos.x / s) * kTry[k], y,
                        pd->pos.z / s + (z - pd->pos.z / s) * kTry[k]))
            break;
    }
    if (k == 3) moveChrAuth(c, pd->pos.x / s, y, pd->pos.z / s);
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
    s32 i;
    /* Ourumov plus 20 new soldiers. Nobody who was already in the level is moved. */
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
        s32 body = (i == 0) ? BODY_Ourumov : BODY_Russian_Soldier;
        ChrRecord *c = spawnBody(body, FE_GLASS_CHR0 + i, PORT_ARK_FE_PAD_GLASS, kAiFireBond);
        if (!c) {
            printf(FE ": glass spawn %d failed (free chr slots %d)\n", i, chrGetNumFree());
            break;
        }
        slotPut(c, i);
        if (i == 0) {
            /* Package 3 points this chr at ai_22 (or Returns). Until then he stays on the fire list. */
            c->aireturnlist = FE_AI_OURU;
            printf(FE ": Ourumov chr 0x%02x is the only one (stock lookup 0x%02x, return list 0x%03x)\n",
                   (s32)c->chrnum, FE_CHR_OURU, FE_AI_OURU);
        }
        S.nGlass++;
    }
    printf(FE ": tick %d glass squad: %d/%d new (Ourumov %s, free chr slots %d)\n",
           S.absT, S.nGlass, PORT_ARK_FE_N_GLASS,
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
    printf(FE ": tick %d glass break: fire tick %d (%.2f s), %d panes, phase %s (package 3)\n",
           S.absT, S.breakTicks, S.breakTicks / 60.0f, n, phaseName(S.phase));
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

static s32 galLos(ChrRecord *a, ChrRecord *b)
{
    if (!a || !b || !b->prop) return 0;
    return lineClear(a, b->prop->pos.x, b->prop->pos.z);
}

/* One step toward Alec, in world units, and only onto the bottling floor.
 * Probing from the soldier's own height finds the gallery floor and leaves
 * him there. Abort instead of taking that step. */
static s32 galIntoSight(ChrRecord *a, ChrRecord *c, s32 i)
{
    PadRecord *door = padAt(PORT_ARK_FE_PAD_DOOR);
    f32 s, dx, dz, len, stepW, nx, nz, fy = 0, yAuth;
    StandTile *t;
    if (galLos(a, c)) {
        if (S.galLos[i] != -1)
            printf(FE ": tick %d soldier %d in Alec's line of sight\n", S.absT, i);
        S.galLos[i] = -1;
        return 1;
    }
    if (S.galStepStop[i] || !a || !a->prop || !c || !c->prop || !door || !S.galPinOk[i]) return 0;
    if (S.galSteps[i] >= 12) {
        S.galStepStop[i] = 1;
        printf(FE ": tick %d soldier %d step abort (12 steps, still no line)\n", S.absT, i);
        return 0;
    }
    s = sc();
    dx = a->prop->pos.x - S.galPin[i].x;
    dz = a->prop->pos.z - S.galPin[i].z;
    len = sqrtf(dx * dx + dz * dz);
    stepW = 40.0f * s;
    if (len < stepW * 1.5f) {
        S.galStepStop[i] = 1;
        printf(FE ": tick %d soldier %d step abort (%.0f world from Alec, no line)\n", S.absT, i, len);
        return 0;
    }
    dx /= len; dz /= len;
    nx = S.galPin[i].x + dx * stepW;
    nz = S.galPin[i].z + dz * stepW;
    /* Past Alec: the step would overshoot. */
    if ((nx - a->prop->pos.x) * dx + (nz - a->prop->pos.z) * dz > 0.0f) {
        S.galStepStop[i] = 1;
        printf(FE ": tick %d soldier %d step abort (would pass Alec)\n", S.absT, i);
        return 0;
    }
    yAuth = door->pos.y / s;
    t = floorAt(nx / s, yAuth, nz / s, &fy);
    if (!t || !(fy == fy) || fabsf((fy - door->pos.y) / s) > 60.0f) {
        S.galStepStop[i] = 1;
        printf(FE ": tick %d soldier %d step abort (no bottling floor at %.0f %.0f, y %.1f)\n",
               S.absT, i, nx, nz, fy);
        return 0;
    }
    if (!lineClear(a, nx, nz)) {
        S.galSteps[i]++;
        if (S.galSteps[i] == 1)
            printf(FE ": tick %d soldier %d has no line to Alec, stepping on the bottling floor\n", S.absT, i);
        S.galPin[i].x = nx;
        S.galPin[i].z = nz;
        S.galPin[i].y = fy;
        pinSoldier(c, i);
        return 0;
    }
    S.galPin[i].x = nx;
    S.galPin[i].z = nz;
    S.galPin[i].y = fy;
    pinSoldier(c, i);
    if (c->model) setsubroty(c->model, atan2f(dx, dz));
    printf(FE ": tick %d soldier %d stepped to Alec's line of sight, world %.1f %.1f %.1f\n",
           S.absT, i, c->prop->pos.x, c->prop->pos.y, c->prop->pos.z);
    S.galLos[i] = -1;
    return 1;
}

static void tickGallery(s32 dt)
{
    ChrRecord *a = alec();
    s32 i, dead = 0, aimed = -1;
    S.galT += dt;
    /* The harness sets g_PlayerInvincible. That must not hide Bond: an
     * automatic weapon only shoots him if he was seen recently. */
    { extern void bondviewSetVisibleToGuardsFlag(s32); bondviewSetVisibleToGuardsFlag(1); }
    if (a) {
        a->chrflags |= CHRFLAG_INVINCIBLE | CHRFLAG_CAN_SHOOT_CHRS;
        a->accuracyrating = 100;
    }
    for (i = 0; i < 2; i++) {
        ChrRecord *c = S.gal[i];
        if (!c && S.galT < 300) {
            s32 num = i ? FE_GAL_CHR1 : FE_GAL_CHR0;
            ChrRecord *s = chrFindByLiteralId(num);
            /* ai_41 sleeps once per soldier. The spec's invincible Bond used to
             * skip those spawns entirely; portArkFacendIgnoreInvincibleSpawn
             * lets them through until both are claimed. */
            if (s && s->model && !wasHere(s) && !chrIsDead(s)) claimGal(s, i, 0);
            else if (!s && S.galT >= 180) {
                ChrRecord *n;
                printf(FE ": tick %d stock gallery chr 0x%02x never spawned, adding one\n", S.absT, num);
                n = spawnBody(BODY_Russian_Soldier, num, PORT_ARK_FE_PAD_GALLERY, kAiSleep);
                if (n) claimGal(n, i, 1);
                else printf(FE ": gallery filler %d did not spawn (free slots %d)\n", i, chrGetNumFree());
            } else if (s && !s->model && S.galT == 180)
                printf(FE ": tick %d gallery chr 0x%02x exists but has no model yet\n", S.absT, num);
            c = S.gal[i];
        }
        if (!c) continue;
        if (!S.galKilled[i] && alive(c)) {
            if (!portArkFacendExitLanded(c)) c->chrflags |= CHRFLAG_INVINCIBLE;
            else {
                s32 los;
                c->chrflags &= ~CHRFLAG_INVINCIBLE;
                c->chrflags |= CHRFLAG_CAN_SHOOT_CHRS;
                if (!S.galLand[i]) S.galLand[i] = S.galT ? S.galT : 1;
                if (!portArkFacendExitDone(c)) continue;
                pinSoldier(c, i);
                /* seen_bond_time shares a union with lastshooter. Set it
                 * before this frame's shots. The harness invincible flag
                 * must not hide Bond from this check. */
                { extern s32 g_GlobalTimer; c->seen_bond_time = g_GlobalTimer; }
                if (c->ailist != (AIRecord *)kAiFight) {
                    c->alertness = 255;
                    setAi(c, kAiFight);
                    printf(FE ": tick %d soldier %d chr 0x%02x combat list (Bond and Alec) world %.1f %.1f %.1f\n",
                           S.absT, i, (s32)c->chrnum, c->prop->pos.x, c->prop->pos.y, c->prop->pos.z);
                }
                if (c->actiontype == ACT_ATTACK && c->model && modelGetAnimFrame(c->model) < 20.0f) {
                    /* weaponIsOneHanded() does not see a PPK given at runtime,
                     * so the kneel picks the rifle clip. Swap in the pistol
                     * kneel while the pose is still at the start, so the shot
                     * frames the list now reaches are the pistol's. */
                    extern struct weapon_firing_animation_table crouched_pistol_firing_animation_group1[];
                    struct weapon_firing_animation_table *row = &crouched_pistol_firing_animation_group1[0];
                    if (c->act_attack.animfloats != row) {
                        c->act_attack.animfloats = row;
                        modelSetAnimation(c->model,
                            (ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_fire_kneel_forward_one_handed_weapon_slow],
                            0, row->start_frame, 0.5f, 0.0f);
                        if (row->end_frame >= 0.0f) modelSetAnimEndFrame(c->model, row->end_frame);
                    }
                }
                los = galIntoSight(a, c, i);
                /* About 1.5 s after he lands, so his own burst can start first. */
                if (a && aimed < 0 && los && S.galT - S.galLand[i] >= 90) {
                    aimed = i;
                    if (!S.galAim[i] || a->actiontype != ACT_ATTACK) {
                        actor_kneel_aim_at_actor(a, TARGET_CHR, (s32)c->chrnum);
                        if (!S.galAim[i])
                            printf(FE ": tick %d Alec firing at soldier %d chr 0x%02x LOS yes\n",
                                   S.absT, i, (s32)c->chrnum);
                        S.galAim[i] = 1;
                    }
                }
            }
        } else if (!S.galKilled[i] && chrIsDead(c)) {
            const char *who = "unrecorded";
            S.galKilled[i] = 1;
            if (S.galHit[i] == 2) {
                S.galByPlayer++;
                who = "player";
                alecPraise();
            } else if (S.galHit[i] == 1) {
                S.galReal[i] = 1;
                S.galByAlec++;
                who = "alec";
            }
            printf(FE ": tick %d gallery kill %s: soldier %d (chr 0x%02x)\n",
                   S.absT, who, i, (s32)c->chrnum);
        }
        if (chrIsDead(c) || S.galKilled[i]) dead++;
    }
    if (!S.galLogged && S.galN >= PORT_ARK_FE_N_GALLERY) {
        S.galLogged = 1;
        printf(FE ": tick %d gallery spawn: stock %d + new %d\n", S.absT, S.galStock, S.galNew);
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
        printf(FE ": tick %d firing start (fire tick 0), Alec to pad %d, glass in %d ticks\n",
               S.absT, PORT_ARK_FE_PAD_ALEC, PORT_ARK_FE_GLASS_TICKS);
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
    memset(s_exit, 0, sizeof s_exit);
    S.breakTicks = -1;
}

void portArkFacendReleaseDoor(void)
{
    S.holdDoor = 0;
}

static void noteFate(const char *where)
{
    if (S.alarmOff || !chrHasStageFlag(NULL, PORT_ARK_FE_FATE_BIT)) return;
    S.alarmOff = 1;
    alarmActivate();
    printf(FE ": tick %d alarm hold released (%s, fate runtime 0x%08x, register 0x%08x)\n",
           S.absT, where ? where : "", PORT_ARK_FE_FATE_BIT, (u32)objectiveregisters1);
}

void portArkFacendTick(s32 dt)
{
    DoorRecord *d;
    ChrRecord *a;
    if (!portArkLive() || !portArkFull() || getPlayerCount() != 1) return;
    if (dt < 0) dt = 0;
    S.absT += dt;
    bitCheck();
    advanceExits(dt);
    snapLevel();
    if (S.phase >= PORT_ARK_FE_SEALED) noteAlecDialog();
    d = decoderDoor();
    if (S.holdDoor && S.phase >= PORT_ARK_FE_SEALED) forceShut(d);
    if (S.phase == PORT_ARK_FE_IDLE) watchDoor();
    a = alec();
    if (S.phase == PORT_ARK_FE_SEALED && chrHasStageFlag(NULL, PORT_ARK_FE_FATE_BIT)) {
        /* This tick sees the bit before AlarmHold does: the viewport hold
         * runs after beginGallery has already left SEALED. Log here. */
        noteFate("seen by the phase tick");
        if (a && !chrIsDead(a)) beginGallery();
        else printf(FE ": Fate bit set but Alec is dead; gallery wave not started\n");
    }
    if (S.phase == PORT_ARK_FE_GALLERY) tickGallery(dt);
    else if (S.phase == PORT_ARK_FE_GLASS) tickGlass(dt);
}

void portArkFacendAlarmHold(void)
{
    s32 i;
    pinGlass();
    stampExits(); /* after the action tick, so the arc wins over root motion */
    /* After the arc, the pin wins over pathing so they cannot climb back. */
    if (S.phase == PORT_ARK_FE_GALLERY) {
        for (i = 0; i < 2; i++) {
            ChrRecord *c = S.gal[i];
            if (c && alive(c) && portArkFacendExitDone(c)) pinSoldier(c, i);
        }
    }
    if (!portArkLive() || !portArkFull()) return;
    if (chrHasStageFlag(NULL, PORT_ARK_FE_FATE_BIT)) {
        noteFate(S.phase == PORT_ARK_FE_SEALED ? "while sealed" : "after the phase tick");
        return;
    }
    if (S.phase != PORT_ARK_FE_SEALED) return;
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
s32 portArkFacendGalleryStock(void) { return S.galStock; }
s32 portArkFacendGalleryNew(void) { return S.galNew; }
s32 portArkFacendGalleryAllNew(void)
{
    s32 i;
    if (S.galN < PORT_ARK_FE_N_GALLERY) return 0;
    for (i = 0; i < PORT_ARK_FE_N_GALLERY; i++)
        if (!S.gal[i] || wasHere(S.gal[i])) return 0;
    return 1;
}
s32 portArkFacendGalleryDeadByAlec(void)
{
    return S.galN >= PORT_ARK_FE_N_GALLERY && S.galByAlec >= PORT_ARK_FE_N_GALLERY
        && S.galDead >= PORT_ARK_FE_N_GALLERY;
}
s32 portArkFacendGalleryRealKills(void) { return (S.galReal[0] ? 1 : 0) + (S.galReal[1] ? 1 : 0); }
s32 portArkFacendGalleryDown(void)
{
    return S.galN >= PORT_ARK_FE_N_GALLERY && S.galDead >= PORT_ARK_FE_N_GALLERY;
}
s32 portArkFacendGalleryKiller(s32 i)
{
    if (i < 0 || i > 1 || !S.galKilled[i]) return 0;
    return S.galHit[i]; /* 1 Alec, 2 player, 0 no shot recorded */
}
s32 portArkFacendGalleryPlayerKills(void) { return S.galByPlayer; }
s32 portArkFacendIgnoreInvincibleSpawn(void)
{
    /* ai_41 skips its spawns while g_PlayerInvincible is set. The spec keeps
     * Bond invincible the whole run, so without this both gallery slots are fillers. */
    return portArkLive() && S.phase == PORT_ARK_FE_GALLERY
        && S.galN < PORT_ARK_FE_N_GALLERY && S.galT < 240;
}
s32 portArkFacendDriven(ChrRecord *c)
{
    if (!c || S.phase != PORT_ARK_FE_GLASS) return 0;
    if (c->chrnum != (s16)FE_CHR(PORT_ARK_FE_CHR_ALEC)) return 0;
    return !portArkFacendAlecAtTalk();
}
s32 portArkFacendCam(s32 which, f32 *x, f32 *feet, f32 *z, f32 *lx, f32 *ly, f32 *lz)
{
    PadRecord *gal = padAt(PORT_ARK_FE_PAD_GALLERY);
    PadRecord *fl = padAt(PORT_ARK_FE_PAD_DOOR);
    PadRecord *gl = padAt(PORT_ARK_FE_PAD_GLASS);
    f32 s = sc(), dx, dz, len, sx, sz, lookX, lookY, lookZ, back;
    s32 i, saw = 0;
    /* The glass room is the upper floor (pad 159, y 50). Standing on the
     * bottling floor (y -510) and looking up at it frames the gallery slab. */
    if (which != 0) {
        ObjectRecord *pane = NULL;
        if (!gl) return 0;
        for (i = 0; i < 3; i++) if (S.pane[i] && S.pane[i]->prop) { pane = S.pane[i]; break; }
        lookX = pane ? pane->prop->pos.x / s : gl->pos.x / s;
        lookZ = pane ? pane->prop->pos.z / s : gl->pos.z / s;
        lookY = gl->pos.y / s + (which == 2 ? 35.0f : 20.0f);
        dx = fl ? fl->pos.x / s - lookX : -1.0f;
        dz = fl ? fl->pos.z / s - lookZ : 0.0f;
        len = sqrtf(dx * dx + dz * dz);
        if (len < 1.0f) { dx = -1.0f; dz = 0.0f; len = 1.0f; }
        dx /= len; dz /= len;
        back = 160.0f;
        sx = lookX + dx * back;
        sz = lookZ + dz * back;
        if (feet) *feet = gl->pos.y / s;
    } else {
        /* Pad 124 is on the bottling floor. Stand and look are both world/s
         * (auth). A soldier still up at the door must not donate his world
         * height into this; that produced a look target in neither unit. */
        PadRecord *talk = padAt(PORT_ARK_FE_PAD_ALEC);
        if (!talk || !gal) return 0;
        sx = talk->pos.x / s;
        sz = talk->pos.z / s;
        if (feet) *feet = talk->pos.y / s;
        if (S.galPinOk[0] || S.galPinOk[1]) {
            lookX = lookY = lookZ = 0;
            for (i = 0; i < 2; i++) if (S.galPinOk[i]) {
                lookX += S.galPin[i].x; lookY += S.galPin[i].y; lookZ += S.galPin[i].z; saw++;
            }
            lookX = (lookX / (f32)saw) / s;
            lookY = (lookY / (f32)saw) / s + 20.0f;
            lookZ = (lookZ / (f32)saw) / s;
        } else {
            lookX = gal->pos.x / s;
            lookY = gal->pos.y / s;
            lookZ = gal->pos.z / s;
        }
    }
    if (x) *x = sx;
    if (z) *z = sz;
    if (lx) *lx = lookX;
    if (ly) *ly = lookY;
    if (lz) *lz = lookZ;
    return 1;
}
s32 portArkFacendGlassSpawned(void) { return S.nGlass; }
s32 portArkFacendGlassAllNew(void)
{
    s32 i;
    if (S.nGlass < PORT_ARK_FE_N_GLASS) return 0;
    for (i = 0; i < S.nGlass; i++)
        if (!S.glass[i] || wasHere(S.glass[i])) return 0;
    return 1;
}
s32 portArkFacendGlassBroken(void) { return S.broken; }

s32 portArkFacendOurumovAlive(void)
{
    s32 i, n = 0;
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        if (c->model && c->bodynum == BODY_Ourumov && !chrIsDead(c)) n++;
    }
    return n;
}

ChrRecord *portArkFacendOurumovByStockId(s32 id)
{
    ChrRecord *c = S.nGlass > 0 ? S.glass[0] : NULL;
    if (id != FE_CHR_OURU || !c || !c->model || c->chrnum != FE_GLASS_CHR0) return NULL;
    return c;
}

s32 portArkFacendOurumovStockReady(void)
{
    ChrRecord *c = S.nGlass > 0 ? S.glass[0] : NULL;
    if (!c || !c->model || chrIsDead(c)) return 0;
    if (c->bodynum != BODY_Ourumov || c->chrnum != FE_GLASS_CHR0) return 0;
    if ((u16)c->aireturnlist != FE_AI_OURU) return 0;
    if (portArkFacendOurumovAlive() != 1) return 0;
    return chrFindByLiteralId(FE_CHR_OURU) == c;
}

s32 portArkFacendStockExtras(void)
{
    s32 i, n = 0;
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        /* 0x84 and 0x85 are the gallery pair. 0x86..0x89 are the extra ai_41 soldiers. */
        if (!c->model || c->chrnum < FE_CHR(0x46) || c->chrnum > FE_CHR_SOL5) continue;
        if (!wasHere(c)) n++;
    }
    return n;
}

s32 portArkFacendSuppressSpawn(u8 body, u16 ailistid)
{
    s32 ouru, sol;
    if (!S.holdStock) return 0;
    ouru = (body == 7 && ailistid == FE_AI_OURU_INIT);
    /* Keep ai_24 and ai_25 (the gallery-door pair). Hold the other four. */
    sol = (body == 2 && ailistid >= FE_AI_SOL2 && ailistid <= FE_AI_SOL5);
    if (!ouru && !sol) return 0;
    if (ouru && !S.logOuru) {
        S.logOuru = 1;
        printf(FE ": held stock ai_41 Ourumov spawn (list 0x%03x)\n", ailistid);
    }
    if (sol && !S.logSol) {
        S.logSol = 1;
        printf(FE ": held extra ai_41 soldiers (lists 0x%03x..0x%03x); keeping 0x%03x and 0x%03x\n",
               FE_AI_SOL2, FE_AI_SOL5, FE_AI_SOL0, FE_AI_SOL0 + 1);
    }
    return 1;
}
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
             "facend phase=%s ticks gal=%d fire=%d break=%d sealed=%d door_locked=%d gallery=%d/%d dead_by_alec=%d glass=%d/%d ouru=%d extras=%d stock_held=%d alarm_hold=%d",
             phaseName(S.phase), S.galT, S.fireTicks, S.broken ? S.breakTicks : -1,
             S.phase >= PORT_ARK_FE_SEALED, portArkFacendDoorLocked(),
             S.galN, S.galDead, S.galByAlec, S.nGlass, PORT_ARK_FE_N_GLASS,
             portArkFacendOurumovAlive(), portArkFacendStockExtras(), S.holdStock,
             S.phase == PORT_ARK_FE_SEALED && !chrHasStageFlag(NULL, PORT_ARK_FE_FATE_BIT));
    return 1;
}
