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
 * Alec killing the two soldiers: they come out of the upper room (propdef 104,
 * pad 132, the door in the back wall of the catwalk above the bottling exit)
 * onto that landing. Alec kneel-fires there. There is no drop to the bottling
 * floor and no scripted kill. They can shoot back. The first to die uses a
 * stock death on the landing. The second falls over the railing only when Alec
 * kills him. The exit helper stays for package 3's jump through the glass.
 * The two are ai_41's first soldiers (stock chr 0x44 and 0x45). A new chr is
 * spawned only for a slot that soldier never fills. The glass squad is Ourumov
 * behind 12 new soldiers. Nobody already in the level is moved.
 *
 * Stock ai_41 (merged 0x1008) also spawns an Ourumov and six soldiers when the
 * Fate bit is set. Once the door is sealed those spawns are skipped, so the
 * only Ourumov is the glass-room chr 0xC0. His return list is the stock
 * hostage countdown (ai_22, merged 0x42b) and a lookup of the stock id
 * (merged 0x8e) finds him, which is what package 3 runs after the door blast.
 * The later ai_41 spawns (chr 0x25.. on runtime bit PORT_ARK_FE_HOSTAGE_BIT) are not touched.
 *
 * v0.3.3: after "Fire!" the twelve really shoot the panes (portArkFacendSquadShot:
 * real rounds, the player's glass decal / sound, stock damage). The panes are
 * invincible until Fire and then take hits without breaking until the 15 s mark
 * (g_ClockTimer, 60 Hz); from there the next round on each pane breaks it, a
 * pane no round reached 1 s later breaks anyway. Package 3 owns what the squad does after PORT_ARK_FE_BROKEN.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "port_ark_finale_sm.h"   /* GM-25: the door-stall diagnostic names Alec */
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern char *getenv(const char *);
extern float fabsf(float);
extern float atan2f(float, float);
extern float cosf(float);
extern float sinf(float);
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
#include "game/bondinv.h"
#include "port_ark_facend.h"
#include "game/initanitable.h"

extern void modelSetAnimation(Model *model, ModelAnimation *anim, s32 flip, f32 start, f32 speed, f32 merge);
extern void modelSetAnimLooping(Model *model, f32 loopframe, f32 loopmerge);
extern void setsubroty(Model *model, f32 angle);
extern f32 getsubroty(Model *model);
extern void setsuboffset(Model *model, coord3d *offset);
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
 * We walk them out of the upper door (propdef 104, pad 132) onto the catwalk.
 * The other four stock spawns stay suppressed. Alec's aim list names these two. */
#define FE_GAL_CHR0 FE_CHR(0x44)
#define FE_GAL_CHR1 FE_CHR(0x45)
#define FE_GLASS_CHR0 0xC0
/* Package 3's jump through the glass: sprint, arc, roll, stand. */
#define FE_EXIT_N 24
#define FE_EXIT_SPRINT 20
#define FE_EXIT_ARC 40
#define FE_EXIT_ROLL 28
#define FE_EXIT_STAND 22
/* Runtime subtitles. English, not a text bank. Wording lives in these constants. */
static const char FE_LINE_NICE[] = "Trevelyan: Nice shot, James.\n";
static const char FE_LINE_QUICK[] = "Trevelyan: You are quick, James, respect!\n";
static const char FE_LINE_SAW[] = "Trevelyan: How did you see that coming, James!?\n";
static const char FE_LINE_FIRE[] = "Ourumov: Fire!\n";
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
/* v0.3.3 (Rudeboy: "die soldaten sollen auf die scheibe schiessen ... jede kugel zaehlt"): the volley at the
 * glass. TARGET_PAD (attacktype bit 0 clear) fires without seeing Bond and never runs the Bond-hit roll;
 * every round's line is set in portArkFacendSquadShot. The pad (bytes 5-6) is patched per soldier in
 * cueFire to his pane's pad. Front rank kneels, back rank stands. */
static const u8 kAiFireGlassK[] = {
    label(0x00)
    guard_try_fire_or_aim_at_target_kneel(FE_T(TARGET_PAD), 0, 0x02)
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
static const u8 kAiFireGlassS[] = {
    label(0x00)
    guard_try_fire_or_aim_at_target(FE_T(TARGET_PAD), 0, 0x02)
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
static u8 s_aiGlass[PORT_ARK_FE_N_GLASS][sizeof kAiFireGlassK > sizeof kAiFireGlassS ? sizeof kAiFireGlassK : sizeof kAiFireGlassS];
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

/* Two ranks of 6. +along is into the room (away from the glass), so a positive
 * pull stands the rank toward the panes. The back rank is shifted half a
 * spacing toward the wider side of the floor (s_layStag is +0.5 or -0.5).
 * Ourumov (slot 0) is not on that line: pad 159 is a lab bench, so he is
 * placed behind the back rank by seatOurumov. */
static f32 s_layStag;
static f32 s_ouruAcross, s_ouruAlong;
static void glassSlot(s32 i, f32 spacing, f32 gap, f32 pull, f32 *across, f32 *along)
{
    if (i <= 0) { *across = s_ouruAcross; *along = s_ouruAlong; return; }
    if (i <= 6) {
        *across = ((f32)(i - 1) - 2.5f) * spacing;
        *along = -pull;
        return;
    }
    *across = ((f32)(i - 7) - 2.5f) * spacing + s_layStag * spacing;
    *along = -pull + gap;
}

static struct {
    s32 phase, holdDoor, holdStock, msg, near, hadSide;
    s32 logOuru, logSol;
    f32 prevSide;
    s32 galT, galN, galStock, galNew, galLogged, galDead, galByAlec, galByPlayer, galPraised;
    s32 galKilled[2], galReal[2], galLand[2], galAim[2], galLos[2], galHit[2], galOne[2];
    s32 galPinOk[2], galPinLog[2], galStepStop[2], galSteps[2], galFired[2], galBoost[2];
    s32 galPlaced[2]; /* placeInside runs once per soldier */
    s32 galSkip, galDeathN, galDoor, galCase;
    coord3d galPin[2];
    s32 alarmOff;
    ChrRecord *gal[2];
    ChrRecord *level[384];   /* chrs already in the level before we spawn any */
    s16 levelNum[384];       /* v0.3.3c: their chrnum - a freed slot (a corpse that faded) is reused by later spawns */
    s32 nLevel, snapped;
    s32 galVoid[2], galWhy[2], galTimeout;
    ChrRecord *glass[PORT_ARK_FE_N_GLASS];
    coord3d glassPos[PORT_ARK_FE_N_GLASS]; /* the slot he is walking to */
    s32 glassPad[PORT_ARK_FE_N_GLASS];     /* stock pad he was released on */
    s32 glassArr[PORT_ARK_FE_N_GLASS];     /* 1 once he is within 25 auth of it */
    s32 glassArrT[PORT_ARK_FE_N_GLASS];
    s32 glassGoal[PORT_ARK_FE_N_GLASS];    /* slot he is walking to, or -1 */
    s32 slotOwner[PORT_ARK_FE_N_GLASS];    /* chr index, or -1 */
    s32 glassStuck[PORT_ARK_FE_N_GLASS];   /* ticks with no progress toward the slot */
    f32 glassBest[PORT_ARK_FE_N_GLASS];    /* closest he has been, auth */
    s32 marchT, lastSpawnT, glassPlan, faceHold;
    s32 nGlass, fireOn, fireTicks, breakTicks, broken;
    s32 fallHold, fallHoldT; /* GE_ARKCHECK: keep the gallery camera through the railing fall */
    s32 absT, sawDialog, nSpeech;
    ObjectRecord *pane[3];
    /* v0.3.3 volley: real rounds at the panes */
    s32 shotN[PORT_ARK_FE_N_GLASS], hitN[PORT_ARK_FE_N_GLASS], paneHit[3], decals, missBg, missNone;
    s32 paneBrkT[3], paneByShot[3], safetyN, armBreak, paneTurn[PORT_ARK_FE_N_GLASS];
    f32 farBest[PORT_ARK_FE_N_GLASS]; s32 farStuck[PORT_ARK_FE_N_GLASS], farRescue[PORT_ARK_FE_N_GLASS];
    s32 p2own, p2alarm;   /* finale package 2 (port_ark_fin_p2.c) owns the seal, the alarm and the beat cue; no gallery */
    s32 p3own, alecShots, alecHits;
    s32 keepOpenActs;   /* GM-28 #7: doorActivate calls of the keep-open hold */
    s32 fireHold, prestaged, hurry;   /* GM-18 (5.7): the glass squad pre-staged at the plug - marches in, "Fire!" held until package 3 lets go */   /* finale package 3 (port_ark_fin_p3.c) owns Alec in the glass phase; his KF7 rounds on the panes */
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

/* Setup commands share a type byte. Only an object record has a PropRecord
 * at offset 0x10, and only one that lives in g_Props. Objective, link and
 * rename commands leave garbage there. */
static s32 propInPool(PropRecord *p)
{
    return p >= g_Props && p < g_Props + MAX_PROPS;
}

static DoorRecord *decoderDoor(void)
{
    ObjectRecord *o = objFindByTagId(FE_TAG(PORT_ARK_FE_TAG_DOOR));
    PadRecord *pd;
    f32 best = 1.0e30f, s = sc();
    DoorRecord *near = NULL;
    s32 i;
    if (o && o->type == PROPDEF_DOOR && propInPool(o->prop)) return (DoorRecord *)o;
    pd = padAt(PORT_ARK_FE_PAD_DOOR);
    if (!pd) return NULL;
    for (i = 0; i < 1200; i++) {
        ObjectRecord *d = (ObjectRecord *)setupGetPtrToCommandByIndex(i);
        f32 dx, dz, dd;
        if (!d || d->type != PROPDEF_DOOR || !propInPool(d->prop)) continue;
        dx = d->prop->pos.x - pd->pos.x;
        dz = d->prop->pos.z - pd->pos.z;
        dd = dx * dx + dz * dz;
        if (dd < best) { best = dd; near = (DoorRecord *)d; }
    }
    if (near && best < (80.0f * s) * (80.0f * s)) return near;
    return NULL;
}

/* v0.3.3: the decoder door's own frame (auth): box centre, floor, the horizontal normal of its thin axis toward
 * Alec's pad (the bottling side). Stock pad 121 sits on the bottling floor ~460 auth from the door (the door is
 * on the catwalk level); the seal, the corridor spot and the harness step use this frame. */
s32 portArkFacendRealDoor(f32 *cx, f32 *cy, f32 *cz, f32 *nx, f32 *nz, f32 *halfW, f32 *floorIn, f32 *floorOut, s32 *roomIn, s32 *roomOut);
static struct { s32 ok; f32 x, fy, z, nx, nz; } s_doorF;   /* taken while the door is shut (it slides when it opens) */
static s32 doorFrame(f32 *x, f32 *floorY, f32 *z, f32 *nx, f32 *nz)
{
    if (!s_doorF.ok) {
        DoorRecord *d = decoderDoor();
        f32 cx, cy, cz, n0, n2, fo = 0, fi = 0; s32 ri = -1, ro = -1;
        if (!d || d->openPosition > 0.001f) return 0;
        if (!portArkFacendRealDoor(&cx, &cy, &cz, &n0, &n2, NULL, &fi, &fo, &ri, &ro)) return 0;
        s_doorF.x = cx; s_doorF.z = cz; s_doorF.nx = n0; s_doorF.nz = n2;
        s_doorF.fy = (ro >= 0) ? fo : (ri >= 0 ? fi : cy - 32.0f);
        s_doorF.ok = 1;
        printf(FE ": decoder door frame: centre %.1f %.1f, floor %.1f, normal to the bottling side %.2f %.2f\n", cx, cz, s_doorF.fy, n0, n2);
    }
    if (x) *x = s_doorF.x;
    if (floorY) *floorY = s_doorF.fy;
    if (z) *z = s_doorF.z;
    if (nx) *nx = s_doorF.nx;
    if (nz) *nz = s_doorF.nz;
    return 1;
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
    f32 s, lx, lz, into, doorX, doorY, doorZ;
    f32 bestX = 0, bestZ = 0, bestF = 0;
    s32 pass, di, si, sideHit = 0, clear = 0, room = -1;
    /* 36 auth is past watchDoor's 20-auth threshold; 96 is inside its 220-auth near test. */
    static const f32 kDist[] = { 36, 48, 64, 28, 80, 20, 96, 14 };
    static const f32 kSide[] = { 0, 12, -12, 24, -24, 36, -36 };
    if (!door) return 0;
    s = sc();
    if (s < 0.01f) return 0;
    /* v0.3.3: the real decoder door (catwalk level), its normal already points to the bottling side */
    if (!doorFrame(&doorX, &doorY, &doorZ, &lx, &lz)) return 0;
    into = 1.0f;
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

/* chrUpdateAnim copies getsuboffset(model) back onto prop->pos. Writing the
 * prop alone is undone on the next anim tick (the gallery soldiers snapped
 * back to ~9300/-430). The model has to be moved too. */
static void pinModel(ChrRecord *c)
{
    if (c && c->model && c->prop) setsuboffset(c->model, &c->prop->pos);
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
    pinModel(c);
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
        if (g_ChrSlots[i].model) { S.levelNum[S.nLevel] = g_ChrSlots[i].chrnum; S.level[S.nLevel++] = &g_ChrSlots[i]; }
}

static s32 wasHere(ChrRecord *c)
{
    s32 i;
    for (i = 0; i < S.nLevel; i++) if (S.level[i] == c && S.levelNum[i] == c->chrnum) return 1;
    return 0;
}

/* One line for the pair, once we know which case it was. */
static void galleryLine(const char *line, const char *which)
{
    if (S.galPraised || !line) return;
    S.galPraised = 1;
    S.galCase = 1;
    hudmsgTopShow((char *)line);
    printf(FE ": tick %d gallery case %s — %s", S.absT, which, line);
}

/* Alec's first bullet at each gallery soldier. Called from the shot itself
 * (chrlvFireWeaponRelated), so the miss roll and the floor-tile trace never
 * get a say. Damage is set to the kill line before the normal hit path runs,
 * which still plays the stock death; the second Alec kill then takes the
 * railing fall. */
void portArkFacendAlecOneShot(ChrRecord *shooter)
{
    s32 i, id;
    coord3d dir;
    ChrRecord *c;
    { extern void facend_p1_alec_fired(ChrRecord *s); facend_p1_alec_fired(shooter); }   /* finale package 1: the lab scientist */
    { extern void facend_p2_alec_fired(ChrRecord *s); facend_p2_alec_fired(shooter); }   /* finale package 2: the room-65 guards */
    { extern void facend_p3_alec_fired(ChrRecord *s); facend_p3_alec_fired(shooter); }   /* finale package 3: the glass jumpers */
    if (!shooter || !shooter->prop || S.phase != PORT_ARK_FE_GALLERY) return;
    if (shooter->chrnum != (s16)FE_CHR(PORT_ARK_FE_CHR_ALEC)) return;
    if ((shooter->act_attack.attacktype & TARGET_CHR) == 0) return;
    id = (s32)shooter->act_attack.entityid;
    for (i = 0; i < 2; i++) {
        c = S.gal[i];
        if (!c || !c->prop || (s32)c->chrnum != id) continue;
        if (S.galOne[i] || S.galKilled[i] || !S.galLand[i] || chrIsDead(c)) return;
        if (c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD || c->actiontype == ACT_PREARGH) return;
        S.galOne[i] = 1;
        c->chrflags &= ~CHRFLAG_INVINCIBLE;
        /* Lethal before hit-location and armour scaling. A zero-damage part
         * still leaves him on the kill line. */
        if (c->maxdamage < 1.0f) c->maxdamage = 8.0f;
        c->damage = c->maxdamage;
        dir.x = c->prop->pos.x - shooter->prop->pos.x;
        dir.y = 0.0f;
        dir.z = c->prop->pos.z - shooter->prop->pos.z;
        printf(FE ": tick %d Alec one-shot soldier %d\n", S.absT, i);
        handles_shot_actors(c, HIT_CHEST, &dir,
            shooter->act_attack.attack_item ? shooter->act_attack.attack_item : ITEM_WPPK, 0);
        return;
    }
}

void portArkFacendNoteHit(ChrRecord *c, s32 byPlayer)
{
    s32 i;
    { extern void facend_p2_note_hit(ChrRecord *c, s32 byPlayer); facend_p2_note_hit(c, byPlayer); }   /* finale package 2 */
    { extern void facend_p3_note_hit(ChrRecord *c, s32 byPlayer); facend_p3_note_hit(c, byPlayer); }   /* finale package 3 */
    { extern void facend_p4_note_hit(ChrRecord *c, s32 byPlayer); facend_p4_note_hit(c, byPlayer); }   /* finale package 4 */
    if (!c || S.phase != PORT_ARK_FE_GALLERY) return;
    for (i = 0; i < 2; i++) {
        s32 num = i ? FE_GAL_CHR1 : FE_GAL_CHR0;
        if (S.gal[i] != c && (s32)c->chrnum != num) continue;
        if (S.galHit[i]) continue;
        S.galHit[i] = byPlayer ? 2 : 1;
    }
}

void portArkFacendNoteFired(ChrRecord *c)
{
    s32 i;
    if (!c) return;
    { extern void facend_p2_guard_fired(ChrRecord *g); facend_p2_guard_fired(c); }   /* GM-21: the room-65 guards' rounds, at whom */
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

/* package 3: a finished jumper goes back to his own actions (the slot stops pinning him to the landing) */
void portArkFacendExitRelease(ChrRecord *chr)
{
    s32 i = exitFind(chr, 0);
    if (i >= 0) s_exit[i].c = NULL;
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
        if (c->ground > c->prop->pos.y - 10.0f) c->ground = c->prop->pos.y - 40.0f;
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
    /* chrDetectRooms boxes from c->ground to pos.y: below the old floor that box is empty and the chr is not drawn */
    if (c->ground > c->prop->pos.y - 10.0f) c->ground = c->prop->pos.y - 40.0f;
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

/* Merged Facility room. F68 is the bottling room (stan 68 -> 136+68). The long
 * walk off the landing was ending in F59 (merged 195). */
#define FE_ROOM_BOTTLE (136 + 68)

/* Upper floor of the bottling room only. Same storey as the gallery door. */
static s32 upperBottle(f32 xAuth, f32 zAuth, f32 yDoor, f32 *feetAuth, s32 *roomOut)
{
    f32 feet = 0;
    s32 room = -1;
    if (!floorNear(xAuth, zAuth, yDoor, &feet, &room)) return 0;
    if (room != FE_ROOM_BOTTLE) return 0;
    if (feetAuth) *feetAuth = feet;
    if (roomOut) *roomOut = room;
    return 1;
}

/* Horizontal direction from the upper door out onto the landing, in auth.
 * A few steps, still in room 204. Not the long path toward Alec: that stays
 * on an upper floor and walks out into room 195. */
static void landingDir(f32 *dx, f32 *dz)
{
    PadRecord *g = padAt(PORT_ARK_FE_PAD_GALLERY);
    ChrRecord *a = alec();
    f32 s, lx, lz, len, ax = 0, az = 0, y, best = -1.0e9f, bx = 0, bz = -1;
    s32 sign, found = 0;
    if (!g) { *dx = 0.0f; *dz = -1.0f; return; }
    s = sc();
    y = g->pos.y / s;
    lx = g->look.x; lz = g->look.z;
    len = sqrtf(lx * lx + lz * lz);
    if (len < 0.001f) { lx = 0.0f; lz = 1.0f; len = 1.0f; }
    lx /= len; lz /= len;
    if (a && a->prop) { ax = a->prop->pos.x / s - g->pos.x / s; az = a->prop->pos.z / s - g->pos.z / s; }
    for (sign = -1; sign <= 1; sign += 2) {
        f32 vx = lx * (f32)sign, vz = lz * (f32)sign, score;
        if (!upperBottle(g->pos.x / s + vx * 40.0f, g->pos.z / s + vz * 40.0f, y, NULL, NULL))
            continue;
        /* Prefer the side that reaches the railing quickly, and that faces
         * down into the room (toward Alec) rather than back into the door. */
        score = (upperBottle(g->pos.x / s + vx * 160.0f, g->pos.z / s + vz * 160.0f, y, NULL, NULL) ? 0.0f : 20.0f);
        score += vx * ax + vz * az;
        if (!found || score > best) { best = score; bx = vx; bz = vz; found = 1; }
    }
    if (!found) {
        len = sqrtf(ax * ax + az * az);
        if (len > 1.0f) { bx = ax / len; bz = az / len; }
    }
    *dx = bx; *dz = bz;
}

/* From the landing toward Alec, used only for the railing fall. */
static void towardAlec(f32 *dx, f32 *dz)
{
    ChrRecord *a = alec();
    PadRecord *g = padAt(PORT_ARK_FE_PAD_GALLERY);
    f32 s = sc(), len;
    if (!a || !a->prop || !g) { *dx = 0.0f; *dz = -1.0f; return; }
    *dx = a->prop->pos.x / s - g->pos.x / s;
    *dz = a->prop->pos.z / s - g->pos.z / s;
    len = sqrtf((*dx) * (*dx) + (*dz) * (*dz));
    if (len < 1.0f) { *dx = 0.0f; *dz = -1.0f; return; }
    *dx /= len; *dz /= len;
}

static DoorRecord *galleryDoor(void)
{
    ObjectRecord *o = (ObjectRecord *)setupGetPtrToCommandByIndex(FE_PD(104));
    PadRecord *pd;
    f32 best = 1.0e30f, s = sc();
    DoorRecord *near = NULL;
    s32 i;
    if (o && o->type == PROPDEF_DOOR && propInPool(o->prop)) return (DoorRecord *)o;
    pd = padAt(PORT_ARK_FE_PAD_GALLERY);
    if (!pd) return NULL;
    for (i = 0; i < 1200; i++) {
        ObjectRecord *d = (ObjectRecord *)setupGetPtrToCommandByIndex(i);
        f32 dx, dz, dd;
        if (!d || d->type != PROPDEF_DOOR || !propInPool(d->prop)) continue;
        dx = d->prop->pos.x - pd->pos.x;
        dz = d->prop->pos.z - pd->pos.z;
        dd = dx * dx + dz * dz;
        if (dd < best) { best = dd; near = (DoorRecord *)d; }
    }
    if (near && best < (120.0f * s) * (120.0f * s)) return near;
    return NULL;
}

static void openGalleryDoor(void)
{
    DoorRecord *d = galleryDoor();
    DoorRecord *s;
    if (!d) {
        if (!S.galDoor) printf(FE ": gallery door propdef 104 (pad %d) not found\n", PORT_ARK_FE_PAD_GALLERY);
        S.galDoor = -1;
        return;
    }
    s = d;
    do {
        s->keyflags &= ~(u32)PORT_ARK_FE_LOCK_BIT;
        s->flags2 &= ~PROPFLAG2_20000000;
        s = s->linkedDoor;
    } while (s && s != d);
    if (d->openstate != DOORSTATE_OPENING && d->openPosition < 0.85f && d->openPosition < d->maxFrac - 0.01f)   /* GM-28 #7 */
        doorActivate(d, DOORSTATE_OPENING);
    if (!S.galDoor) {
        PadRecord *g = padAt(PORT_ARK_FE_PAD_GALLERY);
        s32 room = -1;
        S.galDoor = 1;
        if (g) floorNear(g->pos.x / sc(), g->pos.z / sc(), g->pos.y / sc(), NULL, &room);
        printf(FE ": tick %d gallery door open (propdef 104, pad %d, world %.0f %.0f %.0f, pad room %d, bottling is %d)\n",
               S.absT, PORT_ARK_FE_PAD_GALLERY,
               d->prop ? d->prop->pos.x : 0.0f, d->prop ? d->prop->pos.y : 0.0f,
               d->prop ? d->prop->pos.z : 0.0f, room, FE_ROOM_BOTTLE);
    }
}

/* Catwalk only: the tile has to be a real room and the same storey as the door.
 * A miss falls through to the bottling floor and comes back as room -1. */
static s32 placeCatwalk(ChrRecord *c, f32 xAuth, f32 zAuth, s32 *roomOut)
{
    PadRecord *g = padAt(PORT_ARK_FE_PAD_GALLERY);
    f32 s, fy = 0, yAuth;
    StandTile *t;
    s32 room;
    if (!g || !alive(c)) return 0;
    s = sc();
    yAuth = g->pos.y / s;
    t = floorAt(xAuth, yAuth, zAuth, &fy);
    if (!t || !(fy == fy)) return 0;
    /* fy and the pad are both world. 80 world is this door's own tile, not
     * the 80-auth storey test in floorNear (that one would still reject the
     * bottling floor, ~450 world below). */
    if (fabsf(fy - g->pos.y) > 80.0f) return 0;
    room = (s32)t->room;
    if (room <= 0) return 0;
    c->prop->pos.x = xAuth * s;
    c->prop->pos.y = fy + 22.0f * s;
    c->prop->pos.z = zAuth * s;
    c->prop->stan = t;
    chrDetectRooms(c);
    pinModel(c);
    room = c->prop->stan ? (s32)c->prop->stan->room : room;
    if (room <= 0) return 0;
    if (roomOut) *roomOut = room;
    return 1;
}

/* Just inside the door, on the catwalk, in a real room. Offsets are auth
 * (pad world / sc). Called once from claimGal. A later tick must not place
 * again: the stock walk used to overwrite this, and re-placing kept them
 * in the doorway. */
static s32 placeInside(ChrRecord *c, s32 i)
{
    PadRecord *g = padAt(PORT_ARK_FE_PAD_GALLERY);
    f32 dx, dz, px, pz, s, side;
    s32 k, room = -1, bestRoom = -1;
    static const f32 kBack[4] = { 40.0f, 20.0f, 0.0f, 60.0f };
    if (!g || !c || S.galPlaced[i]) return S.galPlaced[i];
    landingDir(&dx, &dz);
    px = -dz; pz = dx;
    s = sc();
    side = i ? 28.0f : -28.0f;
    for (k = 0; k < 4; k++) {
        f32 x = g->pos.x / s - dx * kBack[k] + px * side;
        f32 z = g->pos.z / s - dz * kBack[k] + pz * side;
        if (!placeCatwalk(c, x, z, &room)) continue;
        bestRoom = room;
        if (room == FE_ROOM_BOTTLE) break;
    }
    S.galPlaced[i] = 1;
    printf(FE ": tick %d soldier %d placed at the door, room %d world %.1f %.1f %.1f\n",
           S.absT, i, bestRoom, c->prop->pos.x, c->prop->pos.y, c->prop->pos.z);
    return bestRoom > 0;
}

/* A few steps out of the door onto the room-204 landing, then stop at the
 * railing. The old loop kept stepping while any upper floor existed and
 * walked them into room 195. */
/* Horizontal distance from the gallery door pad, in auth. Pad and prop
 * positions are world, so divide by sc(). 28 auth to the side is ~120 world
 * at the Facility scale; comparing that raw world length to 120 rejected
 * the placement on the same tick it was made. */
static f32 distToDoor(ChrRecord *c)
{
    PadRecord *g = padAt(PORT_ARK_FE_PAD_GALLERY);
    f32 dx, dz, s;
    if (!c || !c->prop || !g) return 1.0e9f;
    s = sc();
    if (s < 0.01f) s = 1.0f;
    dx = (c->prop->pos.x - g->pos.x) / s;
    dz = (c->prop->pos.z - g->pos.z) / s;
    return sqrtf(dx * dx + dz * dz);
}

static s32 markLanded(ChrRecord *c, s32 i, f32 faceX, f32 faceZ, const char *why)
{
    s32 room = c->prop->stan ? (s32)c->prop->stan->room : -1;
    f32 dist = distToDoor(c);
    /* Room 194 is the stock route. A landing is room 204 and within 120 auth of the door. */
    if (room != FE_ROOM_BOTTLE || dist > 120.0f) {
        printf(FE ": tick %d soldier %d not on the landing (%s) world %.1f %.1f %.1f room %d dist %.0f auth\n",
               S.absT, i, why, c->prop->pos.x, c->prop->pos.y, c->prop->pos.z, room, dist);
        return 0;
    }
    S.galLand[i] = S.galT ? S.galT : 1;
    S.galPin[i] = c->prop->pos;
    S.galPinOk[i] = 1;
    if (c->model) setsubroty(c->model, atan2f(faceX, faceZ));
    printf(FE ": tick %d soldier %d on the landing (%s) world %.1f %.1f %.1f room %d dist %.0f auth\n",
           S.absT, i, why, c->prop->pos.x, c->prop->pos.y, c->prop->pos.z, room, dist);
    return 1;
}

static s32 stepOntoLanding(ChrRecord *c, s32 i)
{
    PadRecord *g = padAt(PORT_ARK_FE_PAD_GALLERY);
    f32 s, dx, dz, x, z, ox, dist;
    DoorRecord *d;
    if (!c || !c->prop || !g || S.galLand[i]) return S.galLand[i] ? 1 : 0;
    d = galleryDoor();
    if (d && d->openPosition < 0.2f && S.galT < 90) return 0;
    /* The stock list left them in ACT_GOPOS. That walk survives setAi and
     * overwrites the door placement, so hold them still every tick. */
    if (c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS || c->actiontype == ACT_PATROL)
        c->actiontype = ACT_STAND;
    /* placeInside ran once in claimGal. Do not snap them back to the door. */
    landingDir(&dx, &dz);
    s = sc();
    /* 24 world units is 24/sc auth, a short step that stays inside 120 auth. */
    ox = 24.0f / s;
    x = c->prop->pos.x / s + dx * ox;
    z = c->prop->pos.z / s + dz * ox;
    dist = distToDoor(c);
    if (dist > 70.0f || S.galSteps[i] >= 4) {
        if (markLanded(c, i, dx, dz, "short step")) return 1;
        return 0;
    }
    if (placeCatwalk(c, x, z, NULL)) {
        if (c->model) setsubroty(c->model, atan2f(dx, dz));
        S.galSteps[i]++;
        if ((c->prop->stan && (s32)c->prop->stan->room == FE_ROOM_BOTTLE) && distToDoor(c) >= 36.0f)
            return markLanded(c, i, dx, dz, "railing");
        return 0;
    }
    if (markLanded(c, i, dx, dz, "railing")) return 1;
    return 0;
}

/* Put a gallery soldier inside the upper room. He walks out himself.
 * isNew is 0 for a stock ai_41 spawn and 1 for a filler. */
static void claimGal(ChrRecord *c, s32 i, s32 isNew)
{
    if (!c || !c->prop || S.gal[i]) return;
    c->chrflags |= CHRFLAG_CAN_SHOOT_CHRS;
    c->chrflags &= ~CHRFLAG_INVINCIBLE;
    c->speedrating = 80;
    c->maxdamage = 8.0f;
    c->alertness = 255;
    arm(c, PROP_CHRWPPK, ITEM_WPPK);
    /* Stop the stock ACT_GOPOS before the placement, or the next action tick
     * walks them off the door along ai_41's route (room 194). */
    c->actiontype = ACT_STAND;
    c->sleep = 0;
    setAi(c, kAiSleep);
    placeInside(c, i);
    S.gal[i] = c;
    S.galN++;
    if (isNew) S.galNew++; else S.galStock++;
    printf(FE ": tick %d gallery %s soldier %d chr 0x%02x inside the upper room world %.1f %.1f %.1f\n",
           S.absT, isNew ? "new" : "stock", i, (s32)c->chrnum,
           c->prop->pos.x, c->prop->pos.y, c->prop->pos.z);
}

/* No stock clip is an over-railing fall. death_backward_fall_face_up1 is the
 * fall, and the arc carries him off the catwalk onto the bottling floor. */
static struct {
    ChrRecord *c;
    s32 t, done, started;
    f32 x0, y0, z0, x1, z1, yFloor;
} s_fall;

/* Bottling-room floor under the catwalk: room 204 and the decoder door's height. */
static s32 bottleFloorAt(f32 xWorld, f32 zWorld, f32 *fyWorld, s32 *roomOut)
{
    PadRecord *d = padAt(PORT_ARK_FE_PAD_DOOR);
    f32 s, fy = 0, yAuth;
    StandTile *t;
    s32 room;
    if (!d) return 0;
    s = sc();
    yAuth = d->pos.y / s;
    t = floorAt(xWorld / s, yAuth, zWorld / s, &fy);
    if (!t || !(fy == fy)) return 0;
    room = (s32)t->room;
    if (room != FE_ROOM_BOTTLE) return 0;
    /* fy and the decoder pad are both world. 80 auth is the same storey
     * window as floorNear, so a pad that sits a little off the mesh still
     * counts, and the catwalk (~450 world up) does not. */
    if (fabsf(fy - d->pos.y) > 80.0f * s) return 0;
    if (fyWorld) *fyWorld = fy;
    if (roomOut) *roomOut = room;
    return 1;
}

static void startRailingFall(ChrRecord *c, s32 slot)
{
    PadRecord *floorDoor = padAt(PORT_ARK_FE_PAD_DOOR);
    f32 s, dx, dz, fy = 0;
    s32 step, room = -1, found = 0;
    if (!c || !c->prop || s_fall.c) return;
    towardAlec(&dx, &dz);
    s = sc();
    s_fall.c = c;
    s_fall.t = 0;
    s_fall.done = 0;
    s_fall.started = 1;
    s_fall.x0 = c->prop->pos.x;
    s_fall.y0 = c->prop->pos.y;
    s_fall.z0 = c->prop->pos.z;
    s_fall.x1 = s_fall.x0 + dx * 80.0f * s;
    s_fall.z1 = s_fall.z0 + dz * 80.0f * s;
    s_fall.yFloor = floorDoor ? floorDoor->pos.y : s_fall.y0;
    for (step = 2; step <= 14; step++) {
        f32 x = s_fall.x0 + dx * (40.0f * (f32)step);
        f32 z = s_fall.z0 + dz * (40.0f * (f32)step);
        if (!bottleFloorAt(x, z, &fy, &room)) continue;
        s_fall.x1 = x;
        s_fall.z1 = z;
        s_fall.yFloor = fy;
        found = 1;
        break;
    }
    if (!found && floorDoor) s_fall.yFloor = floorDoor->pos.y;
    if (c->actiontype == ACT_DIE) {
        c->act_die.timeextra = 0.0f;
        c->act_die.extraspeed.x = c->act_die.extraspeed.y = c->act_die.extraspeed.z = 0.0f;
    }
    /* This path does not walk setup commands. The clip has to be the relocated
     * pointer (animation_table_ptrs1), not a byte offset into the raw table:
     * modelSetAnimation faults on that offset. No clip still runs the arc. */
    if (c->model) {
        s32 id = ANIM_death_backward_fall_face_up1;
        ModelAnimation *anim = NULL;
        if (id >= 0 && id < ANIM_MAX
            && animation_table_ptrs1[id] != 0 && animation_table_ptrs1[id] != 1)
            anim = (ModelAnimation *)animation_table_ptrs1[id];
        if (anim) {
            modelSetAnimation(c->model, anim, 0, 0.0f, 0.5f, 0.0f);
            setsubroty(c->model, atan2f(-dx, -dz));
        }
    }
    printf(FE ": tick %d gallery death 2 slot %d (alec): railing fall, anim death_backward_fall_face_up1\n",
           S.absT, slot);
}

static void stampRailingFall(void)
{
    ChrRecord *c = s_fall.c;
    f32 u, horiz, vert, x, y, z, s, fy = 0, yAuth;
    PadRecord *floorDoor;
    StandTile *t;
    if (!c || !c->prop || s_fall.done) return;
    u = s_fall.t / 70.0f;
    if (u < 0.0f) u = 0.0f;
    if (u > 1.0f) u = 1.0f;
    horiz = u < 0.40f ? u / 0.40f : 1.0f;
    vert = u < 0.28f ? 0.0f : (u - 0.28f) / 0.72f;
    if (vert > 1.0f) vert = 1.0f;
    x = s_fall.x0 + (s_fall.x1 - s_fall.x0) * horiz;
    z = s_fall.z0 + (s_fall.z1 - s_fall.z0) * horiz;
    s = sc();
    y = s_fall.y0 + (s_fall.yFloor + 22.0f * s - s_fall.y0) * vert;
    floorDoor = padAt(PORT_ARK_FE_PAD_DOOR);
    yAuth = floorDoor ? floorDoor->pos.y / s : y / s;
    /* Probe from above the sample so a high arc does not catch the catwalk
     * underside and stop in mid air. Once he is low, the bottling floor wins. */
    t = floorAt(x / s, (vert < 0.5f ? s_fall.y0 / s : yAuth), z / s, &fy);
    if (t && (fy == fy) && y < fy + 22.0f * s) y = fy + 22.0f * s;
    c->prop->pos.x = x;
    c->prop->pos.y = y;
    c->prop->pos.z = z;
    if (t) c->prop->stan = t;
    chrDetectRooms(c);
    if ((u >= 1.0f || vert > 0.9f) && bottleFloorAt(x, z, &fy, NULL)) {
        s_fall.done = 1;
        c->prop->pos.y = fy + 22.0f * s;
        if (c->prop->stan == NULL && t) c->prop->stan = t;
        chrDetectRooms(c);
        pinModel(c);
        s_fall.x0 = c->prop->pos.x;
        s_fall.y0 = c->prop->pos.y;
        s_fall.z0 = c->prop->pos.z;
        printf(FE ": tick %d gallery soldier 2 floor world %.1f %.1f %.1f room %d\n",
               S.absT, c->prop->pos.x, c->prop->pos.y, c->prop->pos.z,
               c->prop->stan ? (s32)c->prop->stan->room : -1);
        return;
    }
    pinModel(c);
    if (u >= 1.0f && floorDoor) {
        /* The sample missed room 204. Drop him on the decoder-door floor,
         * which is the bottling room, rather than a high tile. */
        f32 fx = floorDoor->pos.x, fz = floorDoor->pos.z;
        if (bottleFloorAt(s_fall.x1, s_fall.z1, &fy, NULL) || bottleFloorAt(fx, fz, &fy, NULL)) {
            c->prop->pos.x = bottleFloorAt(s_fall.x1, s_fall.z1, &fy, NULL) ? s_fall.x1 : fx;
            c->prop->pos.z = bottleFloorAt(s_fall.x1, s_fall.z1, &fy, NULL) ? s_fall.z1 : fz;
            c->prop->pos.y = fy + 22.0f * s;
            chrDetectRooms(c);
        }
        s_fall.done = 1;
        pinModel(c);
        s_fall.x0 = c->prop->pos.x;
        s_fall.y0 = c->prop->pos.y;
        s_fall.z0 = c->prop->pos.z;
        printf(FE ": tick %d gallery soldier 2 floor world %.1f %.1f %.1f room %d\n",
               S.absT, c->prop->pos.x, c->prop->pos.y, c->prop->pos.z,
               c->prop->stan ? (s32)c->prop->stan->room : -1);
        return;
    }
}

static void holdRailingCorpse(void)
{
    if (!s_fall.c || !s_fall.c->prop || !s_fall.done) return;
    s_fall.c->prop->pos.x = s_fall.x0;
    s_fall.c->prop->pos.y = s_fall.y0;
    s_fall.c->prop->pos.z = s_fall.z0;
    pinModel(s_fall.c);
}

/* the pane closest to his line of sight along the room's glass direction */
static s32 paneLive(s32 k);
static s32 glassPaneFor(ChrRecord *c)
{
    s32 k, best = -1; f32 bd = 1e30f;
    if (!c || !c->prop) return -1;
    for (k = 0; k < 3; k++) {
        ObjectRecord *o = S.pane[k]; f32 dx, dz, d;
        if (!paneLive(k)) continue;
        dx = o->runtime_pos.x - c->prop->pos.x; dz = o->runtime_pos.z - c->prop->pos.z;
        d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = k; }
    }
    return best;
}

static ObjectRecord *paneAt(s32 stockPd);

/* Wall center from the two panes that face the bottling room, and the
 * direction from that wall into the room (toward pad 159). */
static void glassBasis(f32 *wx, f32 *wz, f32 *ix, f32 *iz, f32 *rx, f32 *rz, f32 *yAuth)
{
    PadRecord *pd = padAt(PORT_ARK_FE_PAD_GLASS);
    ObjectRecord *b = paneAt(PORT_ARK_FE_GLASS_B);
    ObjectRecord *c = paneAt(PORT_ARK_FE_GLASS_C);
    f32 s = sc(), px, pz, len;
    /* Every output is written before any return. -O2 -Werror=uninitialized
     * does not treat the later pad check as covering this. */
    *wx = *wz = *ix = *iz = *rx = *rz = *yAuth = 0.0f;
    *iz = 1.0f;
    *rx = -1.0f;
    if (!pd) return;
    *yAuth = pd->pos.y / s;
    if (b && b->prop && c && c->prop) {
        *wx = (b->prop->pos.x + c->prop->pos.x) * 0.5f / s;
        *wz = (b->prop->pos.z + c->prop->pos.z) * 0.5f / s;
    } else {
        *wx = pd->pos.x / s;
        *wz = pd->pos.z / s;
    }
    px = pd->pos.x / s - *wx;
    pz = pd->pos.z / s - *wz;
    len = sqrtf(px * px + pz * pz);
    if (len < 1.0f) { px = 0.0f; pz = 1.0f; len = 1.0f; }
    *ix = px / len; *iz = pz / len;
    *rx = -*iz; *rz = *ix;
}

/* Same tile as pad 159: that room, that floor height. A lower hit is the
 * bottling floor and is rejected. No slide toward a different spot. */
static s32 onGlassFloor(f32 xAuth, f32 zAuth, f32 yAuth, s32 wantRoom, f32 wantFloor, f32 *feet)
{
    f32 fy = 0;
    StandTile *t = floorAt(xAuth, yAuth, zAuth, &fy);
    if (!t || !(fy == fy) || wantRoom <= 0) return 0;
    if ((s32)t->room != wantRoom) return 0;
    if (fabsf(fy - wantFloor) > 40.0f) return 0;
    if (feet) *feet = fy / sc();
    return 1;
}

/* Type first, then the prop. These are the records that actually embed an
 * ObjectRecord (prop at 0x10): desks, consoles, monitors, the tank. Link,
 * switch, objective and rename do not, and their bytes at that offset are
 * not a pointer. */
static s32 furnitureType(u8 type)
{
    switch (type) {
    case PROPDEF_PROP:
    case PROPDEF_ALARM:
    case PROPDEF_CCTV:
    case PROPDEF_MAGAZINE:
    case PROPDEF_COLLECTABLE:
    case PROPDEF_MONITOR:
    case PROPDEF_MULTI_MONITOR:
    case PROPDEF_RACK:
    case PROPDEF_AUTOGUN:
    case PROPDEF_AMMO:
    case PROPDEF_ARMOUR:
    case PROPDEF_VEHICHLE:
    case PROPDEF_AIRCRAFT:
    case PROPDEF_GLASS:
    case PROPDEF_SAFE:
    case PROPDEF_TANK:
        return 1;
    default:
        return 0;
    }
}

/* Oriented footprint of a prop, in world units. The lab bench on pad 159 is
 * long and narrow; a circle around its centre reaches Ourumov when he is
 * already off the bench. Columns shorter than 2 are a unit rotation and the
 * model scale is applied. Longer columns already include it. */
static s32 propBoxHits(ObjectRecord *o, f32 xAuth, f32 zAuth, f32 floorWorld)
{
    ModelRoData_BoundingBoxRecord *bb;
    f32 s = sc(), scale, alen, zlen, mx, mz;
    f32 ax, az, zx, zz, xmin, xmax, zmin, zmax;
    f32 cx, cz, hx, hz, px, pz, lx, lz, ul, vl;
    if (!o || !o->model || !o->model->obj || !o->prop) return 0;
    if (fabsf(o->prop->pos.y - floorWorld) > 180.0f) return 0;
    bb = chrobjGetBboxFromObjectRecord(o);
    if (!bb) return 0;
    scale = o->model->scale;
    if (!(scale == scale) || scale < 0.01f) scale = 1.0f;
    ax = o->mtx.m[0][0];
    az = o->mtx.m[0][2];
    zx = o->mtx.m[2][0];
    zz = o->mtx.m[2][2];
    alen = sqrtf(ax * ax + az * az);
    zlen = sqrtf(zx * zx + zz * zz);
    if (alen < 0.05f || zlen < 0.05f) return 0;
    mx = (alen < 2.0f) ? scale / alen : 1.0f;
    mz = (zlen < 2.0f) ? scale / zlen : 1.0f;
    ax *= mx;
    az *= mx;
    zx *= mz;
    zz *= mz;
    xmin = bb->Bounds.xmin;
    xmax = bb->Bounds.xmax;
    zmin = bb->Bounds.zmin;
    zmax = bb->Bounds.zmax;
    cx = o->prop->pos.x + ax * (xmin + xmax) * 0.5f + zx * (zmin + zmax) * 0.5f;
    cz = o->prop->pos.z + az * (xmin + xmax) * 0.5f + zz * (zmin + zmax) * 0.5f;
    ul = sqrtf(ax * ax + az * az);
    vl = sqrtf(zx * zx + zz * zz);
    if (ul < 0.001f || vl < 0.001f) return 0;
    hx = fabsf(xmax - xmin) * 0.5f * ul + 8.0f * s;
    hz = fabsf(zmax - zmin) * 0.5f * vl + 8.0f * s;
    px = xAuth * s - cx;
    pz = zAuth * s - cz;
    lx = (px * ax + pz * az) / ul;
    lz = (px * zx + pz * zz) / vl;
    return fabsf(lx) <= hx && fabsf(lz) <= hz;
}

static s32 furnitureAt(f32 xAuth, f32 zAuth, f32 floorWorld)
{
    s32 i;
    for (i = 0; i < 900; i++) {
        PropDefHeaderRecord *h = (PropDefHeaderRecord *)setupGetPtrToCommandByIndex(i);
        if (!h || !furnitureType(h->type)) continue;
        if (propBoxHits((ObjectRecord *)h, xAuth, zAuth, floorWorld)) return 1;
    }
    return 0;
}

/* Room 198's floor edge is rotated from the pane-to-pad axis, and it is only
 * about 150 auth wide. s_layRot turns `across` onto that edge. s_laySide
 * slides the whole block. A nudge is per slot and must not stack two slots. */
static s32 s_layReady, s_layOk, s_layDesk, s_layNudge;
static ObjectRecord *s_bench[2];
static s32 s_benchIdx[2];
static f32 s_benchAlong[2];
static f32 s_laySp, s_layGap, s_layPull, s_laySide, s_layRot;
static f32 s_layWx, s_layWz, s_layIx, s_layIz, s_layRx, s_layRz, s_layY, s_layFloor;
static f32 s_layPx, s_layPz;
static f32 s_nudgeAcross[PORT_ARK_FE_N_GLASS];
static f32 s_nudgeAlong[PORT_ARK_FE_N_GLASS];
static s32 s_laySkip[PORT_ARK_FE_N_GLASS];
static StandTile *s_slotStan[PORT_ARK_FE_N_GLASS];
static s32 s_layRoom;
static s32 s_settle[PORT_ARK_FE_N_GLASS];   /* 1 stepping onto the exact slot, 2 on it */
static s32 s_assist[PORT_ARK_FE_N_GLASS];   /* walked straight in past a blocked lane */
#define FE_GLASS_MIN 20.0f

/* GM-25 (Rudi t913u): the squad stands in ONE straight, even line along the glass (panes 311 and 312), a short step
 * inside the pane plane, all facing the glass square on; Ourumov a few steps behind the middle. The old two ranks were
 * laid out on the pane-to-pad-159 axis, which runs at ~65 deg to the glass: the "ranks" were columns into the room. */
static s32 s_lineOk;
static f32 s_lnCx, s_lnCz, s_lnTx, s_lnTz, s_lnIx, s_lnIz, s_lnSp, s_lnIn, s_lnOx, s_lnOz;
static void lineSlotAt(s32 i, f32 *x, f32 *z)
{
    f32 a;
    if (i <= 0) { *x = s_lnOx; *z = s_lnOz; return; }
    a = ((f32)(i - 1) - 0.5f * (f32)(PORT_ARK_FE_N_GLASS - 2)) * s_lnSp;
    *x = s_lnCx + s_lnTx * a + s_lnIx * s_lnIn;
    *z = s_lnCz + s_lnTz * a + s_lnIz * s_lnIn;
}
f32 portArkFacendGlassYaw(void)
{
    return s_lineOk ? atan2f(-s_lnIx, -s_lnIz) : atan2f(-s_layIx, -s_layIz);
}
s32 portArkFacendGlassLine(f32 *cx, f32 *cz, f32 *tx, f32 *tz, f32 *ix, f32 *iz, f32 *sp, f32 *in)
{
    if (!s_lineOk) return 0;
    if (cx) *cx = s_lnCx; if (cz) *cz = s_lnCz; if (tx) *tx = s_lnTx; if (tz) *tz = s_lnTz;
    if (ix) *ix = s_lnIx; if (iz) *iz = s_lnIz; if (sp) *sp = s_lnSp; if (in) *in = s_lnIn;
    return 1;
}

static void slotAt(s32 i, f32 *x, f32 *z)
{
    f32 across = 0, along = 0;
    if (s_lineOk) { lineSlotAt(i, x, z); return; }
    glassSlot(i, s_laySp, s_layGap, s_layPull, &across, &along);
    across += s_laySide + s_nudgeAcross[i];
    along += s_nudgeAlong[i];
    *x = s_layPx + s_layRx * across + s_layIx * along;
    *z = s_layPz + s_layRz * across + s_layIz * along;
}

static f32 roomRun(f32 dx, f32 dz)
{
    s32 step;
    f32 best = 0.0f;
    for (step = 1; step <= 45; step++) {
        f32 d = (f32)step * 4.0f;
        if (!onGlassFloor(s_layPx + dx * d, s_layPz + dz * d, s_layY, s_layRoom, s_layFloor, NULL))
            break;
        best = d;
    }
    return best;
}

/* Widest run of glass-room floor at this depth. lo/hi are across offsets. */
static s32 spanAt(f32 along, f32 *lo, f32 *hi)
{
    f32 a, runLo = 0.0f, bestLo = 0.0f, bestHi = 0.0f, best = -1.0f;
    s32 in = 0;
    for (a = -180.0f; a <= 184.0f; a += 4.0f) {
        f32 x = s_layPx + s_layRx * a + s_layIx * along;
        f32 z = s_layPz + s_layRz * a + s_layIz * along;
        s32 on = a <= 180.0f && onGlassFloor(x, z, s_layY, s_layRoom, s_layFloor, NULL);
        if (on && !in) { runLo = a; in = 1; }
        if (!on && in) {
            f32 w = (a - 4.0f) - runLo;
            if (w > best) { best = w; bestLo = runLo; bestHi = a - 4.0f; }
            in = 0;
        }
    }
    if (best < 30.0f) return 0;
    *lo = bestLo;
    *hi = bestHi;
    return 1;
}

static f32 edgeSlope(const f32 *along, const f32 *edge, s32 n)
{
    f32 nn = 0, sx = 0, sy = 0, sxx = 0, sxy = 0, den;
    s32 i;
    for (i = 0; i < n; i++) {
        nn += 1.0f;
        sx += along[i];
        sy += edge[i];
        sxx += along[i] * along[i];
        sxy += along[i] * edge[i];
    }
    den = nn * sxx - sx * sx;
    if (fabsf(den) < 1.0f) return 0.0f;
    return (nn * sxy - sx * sy) / den;
}

/* The side walls are not perpendicular to the pane-to-pad line. Sampling how
 * far `across` the floor reaches at several depths, then fitting those edges,
 * turns `along` onto the wall. Comparing two lateral runs from the pad does
 * not: that picked rot 15 while the edge still drifted ~120 auth. */
static void alignFloorAxis(void)
{
    f32 alongS[16], loS[16], hiS[16];
    f32 oix, oiz, orx, orz, mL, mR, m, vx, vz, len, plus, minus;
    f32 r0, drift;
    s32 n = 0;
    f32 along;
    s_layRot = 0.0f;
    s_layStag = 0.5f;
    for (along = -140.0f; along <= 140.0f && n < 16; along += 20.0f) {
        f32 lo, hi;
        if (!spanAt(along, &lo, &hi)) continue;
        alongS[n] = along;
        loS[n] = lo;
        hiS[n] = hi;
        n++;
    }
    oix = s_layIx; oiz = s_layIz; orx = s_layRx; orz = s_layRz;
    if (n >= 3) {
        mL = edgeSlope(alongS, loS, n);
        mR = edgeSlope(alongS, hiS, n);
        m = 0.5f * (mL + mR);
        if (fabsf(m) > 4.0f) m = 0.0f;
        vx = oix + m * orx;
        vz = oiz + m * orz;
        len = sqrtf(vx * vx + vz * vz);
        if (len > 0.001f) {
            s_layIx = vx / len;
            s_layIz = vz / len;
            s_layRx = -s_layIz;
            s_layRz = s_layIx;
            if (s_layRx * orx + s_layRz * orz < 0.0f) {
                s_layRx = -s_layRx;
                s_layRz = -s_layRz;
            }
            s_layRot = atan2f(m, 1.0f) * 57.2957795f;
        }
        printf(FE ": glass edge fit samples %d slope %.3f/%.3f rot %.1f deg\n",
               n, mL, mR, s_layRot);
    } else {
        printf(FE ": glass edge fit only %d samples, axis unchanged\n", n);
    }
    plus = roomRun(s_layRx, s_layRz);
    minus = roomRun(-s_layRx, -s_layRz);
    s_layStag = (plus >= minus) ? 0.5f : -0.5f;
    r0 = 0.0f;
    drift = 0.0f;
    {
        f32 lo, hi;
        s32 got = 0;
        if (spanAt(0.0f, &lo, &hi)) { r0 = lo; got = 1; }
        if (got && spanAt(80.0f, &lo, &hi)) drift = lo - r0;
    }
    printf(FE ": glass floor axis rot %.1f deg across +%.0f/-%.0f stagger %+.1f edge drift %.0f auth over 80 along\n",
           s_layRot, plus, minus, s_layStag, drift);
}

static s32 nearOtherSlot(s32 i, f32 x, f32 z);
static s32 seatOurumov(void);
static s32 ranksFit(void);
static s32 ranksInGap(void);

static s32 layoutFits(s32 desk)
{
    s32 i;
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
        f32 x, z;
        slotAt(i, &x, &z);
        if (!onGlassFloor(x, z, s_layY, s_layRoom, s_layFloor, NULL)) return 0;
        if (desk && furnitureAt(x, z, s_layFloor)) return 0;
        if (nearOtherSlot(i, x, z)) return 0;
    }
    return 1;
}

static void logGlassSlot(s32 i)
{
    f32 x, z, fy = 0;
    StandTile *t;
    s32 room = -1;
    slotAt(i, &x, &z);
    t = floorAt(x, s_layY, z, &fy);
    if (t) room = (s32)t->room;
    printf(FE ": glass slot %d auth %.1f %.1f onGlassFloor room %d height %.1f (pad floor %.1f) %s\n",
           i, x, z, room, fy, s_layFloor,
           onGlassFloor(x, z, s_layY, s_layRoom, s_layFloor, NULL) ? "ok" : "miss");
}

static s32 nearOtherSlot(s32 i, f32 x, f32 z)
{
    s32 j;
    for (j = 0; j < PORT_ARK_FE_N_GLASS; j++) {
        f32 ox, oz, dx, dz;
        if (j == i || s_laySkip[j]) continue;
        slotAt(j, &ox, &oz);
        if (!onGlassFloor(ox, oz, s_layY, s_layRoom, s_layFloor, NULL)) continue;
        dx = x - ox;
        dz = z - oz;
        if (dx * dx + dz * dz < FE_GLASS_MIN * FE_GLASS_MIN) return 1;
    }
    return 0;
}

static s32 tryLayout(f32 sp, f32 gap, f32 pull, f32 side)
{
    s32 i;
    s_laySp = sp;
    s_layGap = gap;
    s_layPull = pull;
    s_laySide = side;
    s_layDesk = 1;
    s_layNudge = 0;
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
        s_nudgeAcross[i] = 0.0f;
        s_nudgeAlong[i] = 0.0f;
        s_laySkip[i] = 0;
    }
    if (!ranksFit()) return 0;
    if (!seatOurumov()) return 0;
    if (!layoutFits(1)) return 0;
    return 1;
}

/* Behind bench 522 (along 0). In front of it is negative along. */
static s32 seatOurumov(void)
{
    static const f32 kAlong[] = { 50.0f, 55.0f, 60.0f, 70.0f, 80.0f };
    static const f32 kSide[] = { 0.0f, 60.0f, -60.0f, 70.0f, -70.0f, 40.0f, -40.0f, 90.0f, -90.0f };
    s32 a, b;
    for (a = 0; a < 5; a++) {
        for (b = 0; b < 9; b++) {
            f32 along = kAlong[a];
            f32 across = kSide[b];
            f32 x = s_layPx + s_layRx * (across + s_laySide) + s_layIx * along;
            f32 z = s_layPz + s_layRz * (across + s_laySide) + s_layIz * along;
            if (along < 50.0f) continue;
            if (!onGlassFloor(x, z, s_layY, s_layRoom, s_layFloor, NULL)) continue;
            if (furnitureAt(x, z, s_layFloor)) continue;
            if (nearOtherSlot(0, x, z)) continue;
            s_ouruAcross = across;
            s_ouruAlong = along;
            return 1;
        }
    }
    s_ouruAcross = 0.0f;
    s_ouruAlong = 50.0f;
    return 0;
}

/* The two nearest lab benches. [0] is the one further from the panes. */
static void findBenches(void)
{
    ObjectRecord *best[2] = { NULL, NULL };
    s32 bestIdx[2] = { 522, 523 };
    f32 bestD[2] = { 1.0e30f, 1.0e30f };
    f32 s = sc();
    s32 i;
    s_bench[0] = s_bench[1] = NULL;
    s_benchIdx[0] = 522;
    s_benchIdx[1] = 523;
    s_benchAlong[0] = s_benchAlong[1] = 0.0f;
    for (i = 0; i < 900; i++) {
        ObjectRecord *o = (ObjectRecord *)setupGetPtrToCommandByIndex(i);
        f32 dx, dz, d;
        if (!o || o->type != PROPDEF_PROP || !propInPool(o->prop)) continue;
        if (o->obj != PROP_LABBENCH && i != 522 && i != 523) continue;
        if (fabsf(o->prop->pos.y - s_layFloor) > 180.0f) continue;
        dx = o->prop->pos.x / s - s_layPx;
        dz = o->prop->pos.z / s - s_layPz;
        d = dx * dx + dz * dz;
        if (d < bestD[0]) {
            bestD[1] = bestD[0];
            best[1] = best[0];
            bestIdx[1] = bestIdx[0];
            bestD[0] = d;
            best[0] = o;
            bestIdx[0] = i;
        } else if (d < bestD[1]) {
            bestD[1] = d;
            best[1] = o;
            bestIdx[1] = i;
        }
    }
    s_bench[0] = best[0];
    s_bench[1] = best[1];
    s_benchIdx[0] = bestIdx[0];
    s_benchIdx[1] = bestIdx[1];
}

static void measureBenches(void)
{
    s32 i;
    f32 s = sc();
    for (i = 0; i < 2; i++) {
        if (!s_bench[i] || !s_bench[i]->prop) continue;
        s_benchAlong[i] = (s_bench[i]->prop->pos.x / s - s_layPx) * s_layIx
                        + (s_bench[i]->prop->pos.z / s - s_layPz) * s_layIz;
    }
    if (s_bench[0] && s_bench[1] && s_benchAlong[0] < s_benchAlong[1]) {
        ObjectRecord *o = s_bench[0];
        s32 idx = s_benchIdx[0];
        f32 a = s_benchAlong[0];
        s_bench[0] = s_bench[1];
        s_benchIdx[0] = s_benchIdx[1];
        s_benchAlong[0] = s_benchAlong[1];
        s_bench[1] = o;
        s_benchIdx[1] = idx;
        s_benchAlong[1] = a;
    }
    for (i = 0; i < 2; i++) {
        if (!s_bench[i] || !s_bench[i]->prop) {
            printf(FE ": glass bench %s not found\n", i == 0 ? "back" : "front");
            continue;
        }
        printf(FE ": glass bench %d auth %.1f %.1f along %.1f (%s)\n",
               s_benchIdx[i], s_bench[i]->prop->pos.x / s, s_bench[i]->prop->pos.z / s,
               s_benchAlong[i], i == 0 ? "back" : "front");
    }
}

static f32 slotAlong(s32 i)
{
    f32 x, z;
    slotAt(i, &x, &z);
    return (x - s_layPx) * s_layIx + (z - s_layPz) * s_layIz;
}

/* Half the bench along the rank's depth, in auth, with no extra margin. */
static f32 benchHalfAlong(ObjectRecord *o)
{
    ModelRoData_BoundingBoxRecord *bb;
    f32 s = sc(), scale, alen, zlen, mx, mz, ul, vl, hx, hz, proj;
    f32 ax, az, zx, zz, xmin, xmax, zmin, zmax;
    if (!o || !o->model || !o->model->obj) return 24.0f;
    bb = chrobjGetBboxFromObjectRecord(o);
    if (!bb) return 24.0f;
    scale = o->model->scale;
    if (!(scale == scale) || scale < 0.01f) scale = 1.0f;
    ax = o->mtx.m[0][0];
    az = o->mtx.m[0][2];
    zx = o->mtx.m[2][0];
    zz = o->mtx.m[2][2];
    alen = sqrtf(ax * ax + az * az);
    zlen = sqrtf(zx * zx + zz * zz);
    if (alen < 0.05f || zlen < 0.05f) return 24.0f;
    mx = (alen < 2.0f) ? scale / alen : 1.0f;
    mz = (zlen < 2.0f) ? scale / zlen : 1.0f;
    ax *= mx; az *= mx; zx *= mz; zz *= mz;
    xmin = bb->Bounds.xmin; xmax = bb->Bounds.xmax;
    zmin = bb->Bounds.zmin; zmax = bb->Bounds.zmax;
    ul = sqrtf(ax * ax + az * az);
    vl = sqrtf(zx * zx + zz * zz);
    if (ul < 0.001f || vl < 0.001f) return 24.0f;
    hx = fabsf(xmax - xmin) * 0.5f * ul;
    hz = fabsf(zmax - zmin) * 0.5f * vl;
    proj = fabsf(ax * s_layIx + az * s_layIz) / ul * hx
         + fabsf(zx * s_layIx + zz * s_layIz) / vl * hz;
    return proj / s;
}

static f32 s_gapLo, s_gapHi, s_halfBack, s_halfFront;

/* Ranks sit between the benches: each face, then another 8 auth. */
static void benchGap(void)
{
    s_halfBack = s_bench[0] ? benchHalfAlong(s_bench[0]) : 24.0f;
    s_halfFront = s_bench[1] ? benchHalfAlong(s_bench[1]) : 24.0f;
    s_gapHi = s_benchAlong[0] - s_halfBack - 8.0f;
    s_gapLo = s_benchAlong[1] + s_halfFront + 8.0f;
    printf(FE ": glass bench gap lo %.1f hi %.1f span %.1f (half %.1f/%.1f, margin 8)\n",
           s_gapLo, s_gapHi, s_gapHi - s_gapLo, s_halfBack, s_halfFront);
}

static s32 ranksFit(void)
{
    s32 i;
    for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) {
        f32 x, z;
        slotAt(i, &x, &z);
        if (!onGlassFloor(x, z, s_layY, s_layRoom, s_layFloor, NULL)) return 0;
        if (furnitureAt(x, z, s_layFloor)) return 0;
        if (nearOtherSlot(i, x, z)) return 0;
    }
    return 1;
}

static s32 ranksInGap(void)
{
    s32 i;
    if (s_gapHi - s_gapLo < FE_GLASS_MIN) return 0;
    for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) {
        f32 a = slotAlong(i);
        if (a < s_gapLo || a > s_gapHi) return 0;
    }
    return 1;
}

static void logDesks(void)
{
    s32 b, i;
    for (b = 0; b < 2; b++) {
        s32 hit = 0;
        if (!s_bench[b]) {
            printf(FE ": glass bench %d not found\n", s_benchIdx[b]);
            continue;
        }
        for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
            f32 x, z;
            if (s_laySkip[i]) continue;
            slotAt(i, &x, &z);
            if (propBoxHits(s_bench[b], x, z, s_layFloor)) hit = 1;
        }
        printf(FE ": glass desk %s %d\n", hit ? "HIT" : "ok", s_benchIdx[b]);
    }
}

static s32 lineSpotOk(f32 x, f32 z)
{
    return onGlassFloor(x, z, s_layY, s_layRoom, s_layFloor, NULL) && !furnitureAt(x, z, s_layFloor);
}
static void chooseGlassLine(void)
{
    ObjectRecord *b = paneAt(PORT_ARK_FE_GLASS_B), *c = paneAt(PORT_ARK_FE_GLASS_C);
    f32 s = sc(), ax, az, bx, bz, l, in, sp, sh;
    s32 i, ok = 0;
    s_lineOk = 0;
    if (!b || !b->prop || !c || !c->prop) { printf(FE ": GM-25 glass line: panes 311/312 missing - the old ranks\n"); return; }
    /* the pane's drawn plane (runtime_pos, as the volley aims at it) - prop->pos sits 18 auth into the room */
    if (b->runtime_pos.x != 0.0f || b->runtime_pos.z != 0.0f) { ax = b->runtime_pos.x / s; az = b->runtime_pos.z / s; } else { ax = b->prop->pos.x / s; az = b->prop->pos.z / s; }
    if (c->runtime_pos.x != 0.0f || c->runtime_pos.z != 0.0f) { bx = c->runtime_pos.x / s; bz = c->runtime_pos.z / s; } else { bx = c->prop->pos.x / s; bz = c->prop->pos.z / s; }
    l = sqrtf((bx - ax) * (bx - ax) + (bz - az) * (bz - az));
    if (l < 1.0f) return;
    s_lnTx = (bx - ax) / l; s_lnTz = (bz - az) / l;
    s_lnIx = -s_lnTz; s_lnIz = s_lnTx;
    if ((s_layPx - 0.5f * (ax + bx)) * s_lnIx + (s_layPz - 0.5f * (az + bz)) * s_lnIz < 0.0f) { s_lnIx = -s_lnIx; s_lnIz = -s_lnIz; }
    for (in = PORT_ARK_FE_LINE_IN; in <= PORT_ARK_FE_LINE_IN + 30.0f && !ok; in += 2.0f) {
        for (sp = PORT_ARK_FE_LINE_SP; sp >= 20.0f && !ok; sp -= 2.0f) {
            s32 si;
            for (si = 0; si <= 40 && !ok; si++) {   /* 0, +4, -4, +8, -8 ... along the glass */
                sh = (f32)((si + 1) / 2) * 4.0f * ((si & 1) ? 1.0f : -1.0f);
                s_lnCx = 0.5f * (ax + bx) + s_lnTx * sh; s_lnCz = 0.5f * (az + bz) + s_lnTz * sh;
                s_lnSp = sp; s_lnIn = in;
                ok = 1;
                for (i = 1; i < PORT_ARK_FE_N_GLASS && ok; i++) { f32 x, z; lineSlotAt(i, &x, &z); if (!lineSpotOk(x, z)) ok = 0; }
            }
        }
    }
    if (!ok) { printf(FE ": GM-25 glass line: no clear strip along the glass - the old ranks\n"); return; }
    {   /* Ourumov: behind the middle of the line, clear of the benches */
        f32 d;
        s32 got = 0, ki;
        for (d = 30.0f; d <= 90.0f && !got; d += 4.0f)
            for (ki = 0; ki <= 12 && !got; ki++) {
                f32 k = (f32)((ki + 1) / 2) * 8.0f * ((ki & 1) ? 1.0f : -1.0f);
                f32 x = s_lnCx + s_lnIx * (s_lnIn + d) + s_lnTx * k, z = s_lnCz + s_lnIz * (s_lnIn + d) + s_lnTz * k;
                if (lineSpotOk(x, z)) { s_lnOx = x; s_lnOz = z; got = 1; }
            }
        if (!got) { f32 x, z; slotAt(0, &x, &z); s_lnOx = x; s_lnOz = z; }
    }
    s_lineOk = 1;
    printf(FE ": GM-25 glass line: %d soldiers, spacing %.0f, %.0f auth inside the panes, centre %.1f %.1f (along %.3f %.3f, into the room %.3f %.3f), Ourumov %.1f %.1f, facing yaw %.2f\n",
           PORT_ARK_FE_N_GLASS - 1, s_lnSp, s_lnIn, s_lnCx, s_lnCz, s_lnTx, s_lnTz, s_lnIx, s_lnIz, s_lnOx, s_lnOz, portArkFacendGlassYaw());
}

static void chooseGlassLayout(void)
{
    static const f32 kSp[] = { 28.0f, 24.0f, 20.0f };
    static const f32 kGap[] = { 24.0f, 20.0f, 22.0f };
    static const f32 kPull[] = {
        70.0f, 60.0f, 50.0f, 80.0f, 40.0f, 90.0f, 30.0f, 20.0f, 10.0f, 0.0f, 100.0f
    };
    static const f32 kSide[] = {
        0.0f, 15.0f, -15.0f, 30.0f, -30.0f, 45.0f, -45.0f,
        60.0f, -60.0f, 80.0f, -80.0f, 100.0f, -100.0f
    };
    s32 si, gi, pi, sd, n;
    PadRecord *pd = padAt(PORT_ARK_FE_PAD_GLASS);
    StandTile *ref;
    f32 s;
    if (s_layReady || !pd) return;
    s_layReady = 1;
    s_lineOk = 0;
    s = sc();
    glassBasis(&s_layWx, &s_layWz, &s_layIx, &s_layIz, &s_layRx, &s_layRz, &s_layY);
    s_layPx = pd->pos.x / s;
    s_layPz = pd->pos.z / s;
    s_layFloor = 0;
    ref = floorAt(s_layPx, s_layY, s_layPz, &s_layFloor);
    s_layRoom = ref ? (s32)ref->room : -1;
    printf(FE ": glass basis auth wall %.1f %.1f dir %.3f %.3f across %.3f %.3f pad 159 world %.1f %.1f %.1f auth %.1f %.1f room %d floor %.1f\n",
           s_layWx, s_layWz, s_layIx, s_layIz, s_layRx, s_layRz,
           pd->pos.x, pd->pos.y, pd->pos.z, s_layPx, s_layPz, s_layRoom, s_layFloor);
    alignFloorAxis();
    findBenches();
    measureBenches();
    benchGap();
    s_ouruAcross = 0.0f;
    s_ouruAlong = 50.0f;
    /* Both ranks inside the bench gap when it is at least 20 auth deep.
     * Otherwise a deterministic sweep of the open floor. Dropping a slot
     * is a hard error: every index still gets a destination. */
    if (s_gapHi - s_gapLo >= FE_GLASS_MIN) {
        /* Keep several auth off both benches. The old shift toward 522
         * left the back rank on that bench. */
        f32 span = s_gapHi - s_gapLo;
        f32 gap = (span >= 40.0f) ? 24.0f : 22.0f;
        f32 front = s_gapHi - 6.0f - gap;
        f32 pull, loA, hiA, loB, hiB, spanLo, spanHi, width, sp, side;
        if (front < s_gapLo + 4.0f) {
            gap = 20.0f;
            front = s_gapHi - 4.0f - gap;
        }
        if (front < s_gapLo + 1.0f) front = s_gapLo + 1.0f;
        pull = -front;
        printf(FE ": glass front rank along %.1f (%.1f auth inside the bench-523 limit)\n",
               front, front - s_gapLo);
        if (spanAt(front, &loA, &hiA) && spanAt(front + gap, &loB, &hiB)) {
            spanLo = loA > loB ? loA : loB;
            spanHi = hiA < hiB ? hiA : hiB;
            width = spanHi - spanLo;
            side = (spanLo + spanHi) * 0.5f;
            sp = 28.0f;
            while (sp > 20.0f && 5.5f * sp + 4.0f > width) sp -= 2.0f;
            if (tryLayout(sp, gap, pull, side) && ranksInGap()) s_layOk = 1;
            else if (tryLayout(sp, gap, pull, 0.0f) && ranksInGap()) s_layOk = 1;
            else if (tryLayout(20.0f, 20.0f, pull, side) && ranksInGap()) s_layOk = 1;
        }
        if (!s_layOk)
            printf(FE ": glass gap %.1f auth did not hold two ranks, searching the open floor\n",
                   s_gapHi - s_gapLo);
    } else {
        printf(FE ": glass gap %.1f auth between the benches is under 20 (lo %.1f hi %.1f), searching the open floor\n",
               s_gapHi - s_gapLo, s_gapLo, s_gapHi);
    }
    for (si = 0; si < 3 && !s_layOk; si++) {
        for (pi = 0; pi < 8 && !s_layOk; pi++) {
            for (gi = 0; gi < 2 && !s_layOk; gi++) {
                for (sd = 0; sd < 9 && !s_layOk; sd++) {
                    if (tryLayout(kSp[si], kGap[gi], kPull[pi], kSide[sd]))
                        s_layOk = 1;
                }
            }
        }
    }
    if (!s_layOk) {
        s32 i;
        printf(FE ": glass layout HARD ERROR: no floor for every slot (nudge is not allowed to drop one)\n");
        s_layNudge = 1;
        s_laySp = 20.0f;
        s_layGap = 20.0f;
        s_layPull = 40.0f;
        s_laySide = 0.0f;
        for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
            s_nudgeAcross[i] = 0.0f;
            s_nudgeAlong[i] = 0.0f;
            s_laySkip[i] = 0;
        }
        if (!seatOurumov()) {
            s_ouruAcross = 0.0f;
            s_ouruAlong = 50.0f;
        }
        for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) {
            s32 step;
            for (step = 0; step < 24; step++) {
                f32 x, z, ac = 0, al = 0;
                slotAt(i, &x, &z);
                if (onGlassFloor(x, z, s_layY, s_layRoom, s_layFloor, NULL)
                    && !furnitureAt(x, z, s_layFloor) && !nearOtherSlot(i, x, z))
                    break;
                glassSlot(i, s_laySp, s_layGap, s_layPull, &ac, &al);
                ac += s_laySide + s_nudgeAcross[i];
                if (ac > 1.0f) s_nudgeAcross[i] -= 4.0f;
                else if (ac < -1.0f) s_nudgeAcross[i] += 4.0f;
                else s_nudgeAlong[i] += 4.0f;
            }
        }
    }
    printf(FE ": glass layout %s spacing %.0f gap %.0f pull %.0f side %.0f rot %.1f%s\n",
           s_layOk ? "fits" : "HARD ERROR", s_laySp, s_layGap, s_layPull, s_laySide, s_layRot,
           s_layNudge ? " nudge-dropped-forbidden" : "");
    printf(FE ": glass Ourumov spot across %.0f along %.0f\n", s_ouruAcross, s_ouruAlong);
    chooseGlassLine();
    logDesks();
    for (n = 0; n < PORT_ARK_FE_N_GLASS; n++) logGlassSlot(n);
}

/* Destination only. The chr is still on his lab pad until releaseGlass. */
static s32 recordSlot(s32 i)
{
    f32 s, x = 0, z = 0, floorW = 0;
    s32 room = -1;
    if (i < 0 || i >= PORT_ARK_FE_N_GLASS) return 0;
    s = sc();
    slotAt(i, &x, &z);
    if (s_laySkip[i] || !onGlassFloor(x, z, s_layY, s_layRoom, s_layFloor, NULL) || nearOtherSlot(i, x, z)) {
        printf(FE ": tick %d glass slot %d HARD ERROR (off the floor, stacked, or skipped) room %d — still assigned\n",
               S.absT, i, s_layRoom);
        s_layNudge = 1;
        s_laySkip[i] = 0;
    }
    floorW = s_layFloor;
    S.glassPos[i].x = x * s;
    S.glassPos[i].y = floorW + 22.0f * s;
    S.glassPos[i].z = z * s;
    s_slotStan[i] = floorAt(x, s_layY, z, &floorW);
    room = s_slotStan[i] ? (s32)s_slotStan[i]->room : s_layRoom;
    if (i == 0)
        printf(FE ": tick %d Ourumov slot world %.1f %.1f %.1f room %d (he walks there)\n",
               S.absT, S.glassPos[i].x, S.glassPos[i].y, S.glassPos[i].z, room);
    else
        printf(FE ": tick %d glass soldier %d slot world %.1f %.1f %.1f room %d (he walks there)\n",
               S.absT, i, S.glassPos[i].x, S.glassPos[i].y, S.glassPos[i].z, room);
    return 1;
}

s32 portArkFacendGlassAudit(char *why, s32 cap)
{
    s32 i, j;
    f32 s = sc();
    if (!why || cap < 8) return 1;
    if (!s_bench[0] || !s_bench[1]) {
        snprintf(why, (size_t)cap, "bench not found (spacing %.0f pull %.0f side %.0f rot %.0f)",
                 s_laySp, s_layPull, s_laySide, s_layRot);
        return 1;
    }
    snprintf(why, (size_t)cap,
             "spacing %.0f gap %.0f pull %.0f side %.0f rot %.0f %s desk ok",
             s_laySp, s_layGap, s_layPull, s_laySide, s_layRot,
             s_layNudge ? "nudge" : (s_layOk ? "rigid" : "none"));
    if (s_layNudge) return 1;
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
        f32 ax, az;
        if (!S.glass[i] || !S.glass[i]->prop) continue;
        ax = S.glass[i]->prop->pos.x / s;
        az = S.glass[i]->prop->pos.z / s;
        if (furnitureAt(ax, az, s_layFloor)) {
            snprintf(why, (size_t)cap, "slot %d overlaps a prop (spacing %.0f pull %.0f side %.0f rot %.0f)",
                     i, s_laySp, s_layPull, s_laySide, s_layRot);
            return 1;
        }
        for (j = i + 1; j < PORT_ARK_FE_N_GLASS; j++) {
            f32 dx, dz, d;
            if (!S.glass[j] || !S.glass[j]->prop) continue;
            dx = ax - S.glass[j]->prop->pos.x / s;
            dz = az - S.glass[j]->prop->pos.z / s;
            d = sqrtf(dx * dx + dz * dz);
            if (d < FE_GLASS_MIN) {
                snprintf(why, (size_t)cap, "slots %d and %d are %.0f auth apart (min %.0f)",
                         i, j, d, FE_GLASS_MIN);
                return 1;
            }
        }
    }
    return 0;
}

/* Hidden lab pads only. 293 and 294 are in room 198, the glass room itself,
 * and show through the panes. The six below are body-35 scientists on
 * ailist 1037 = ai_12 (id 0x040d), chrs 60-65, rooms 192/193.
 *   296 chr 60, 297 chr 61, 298 chr 62, 299 chr 63, 300 chr 64, 301 chr 65
 * Thirteen people, so a pad is used again after the previous chr has
 * stepped off it. Slots are not reserved at spawn: the first soldier
 * into the room takes the deepest free one. */
#define FE_N_LAB 6
#define FE_SPAWN_GAP 6
#define FE_PAD_CLEAR 16.0f
static const s32 kLabPad[FE_N_LAB] = { 296, 297, 298, 299, 300, 301 };
static const u16 kLabList[FE_N_LAB] = {
    0x040d, 0x040d, 0x040d, 0x040d, 0x040d, 0x040d
};
static const char *kLabName[FE_N_LAB] = {
    "ai_12", "ai_12", "ai_12", "ai_12", "ai_12", "ai_12"
};
/* Soldiers first, Ourumov last, so he is not standing in the doorway. */
static const s32 kSpawnOrder[PORT_ARK_FE_N_GLASS] = {
    1, 2, 3, 4, 5, 6, 7, 8, 0
};
static s32 s_entrySign; /* +1 if the squad enters from +across */

static s32 bondRoom(void)
{
    PropRecord *p = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    return p && p->stan ? (s32)p->stan->room : -1;
}

static s32 stockPadRoom(s32 pad)
{
    PadRecord *pd = padAt(pad);
    return pd && pd->stan ? (s32)pd->stan->room : -1;
}

static s32 padFree(s32 pad)
{
    PadRecord *pd = padAt(pad);
    f32 s = sc();
    s32 i;
    if (!pd) return 0;
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
        ChrRecord *c = S.glass[i];
        f32 dx, dz;
        if (!c || !c->prop || S.glassPad[i] != pad) continue;
        dx = (c->prop->pos.x - pd->pos.x) / s;
        dz = (c->prop->pos.z - pd->pos.z) / s;
        if (dx * dx + dz * dz < FE_PAD_CLEAR * FE_PAD_CLEAR) return 0;
    }
    return 1;
}

static s32 labIndex(s32 pad)
{
    s32 k;
    for (k = 0; k < FE_N_LAB; k++) if (kLabPad[k] == pad) return k;
    return 0;
}

static void claimGlass(ChrRecord *c, s32 i, s32 pad)
{
    s32 idx = labIndex(pad);
    s32 room = stockPadRoom(pad);
    s32 proom = bondRoom();
    if (!c) return;
    arm(c, c->bodynum == BODY_Ourumov ? PROP_CHRWPPK : PROP_CHRKALASH,
        c->bodynum == BODY_Ourumov ? ITEM_TT33 : ITEM_AK47);
    c->chrflags |= CHRFLAG_CAN_SHOOT_CHRS;
    c->chrflags &= ~CHRFLAG_INVINCIBLE;
    setAi(c, kAiSleep);
    S.glass[i] = c;
    S.glassPad[i] = pad;
    S.nGlass++;
    S.lastSpawnT = S.marchT;
    printf(FE ": glass %s %d spawn stock pad %d room %d (player room %d, list 0x%04x %s)%s\n",
           i == 0 ? "Ourumov" : "soldier", i, pad, room, proom,
           (unsigned)kLabList[idx], kLabName[idx],
           room == proom ? " SAME ROOM" : (i >= FE_N_LAB ? " reuse" : ""));
    if (i == 0) {
        c->aireturnlist = FE_AI_OURU;
        printf(FE ": Ourumov chr 0x%02x is the only one (stock lookup 0x%02x, return list 0x%03x)\n",
               (s32)c->chrnum, FE_CHR_OURU, FE_AI_OURU);
    }
}

static void releaseGlass(void)
{
    s32 k, slot, pad, nOut;
    ChrRecord *c;
    if (S.nGlass >= PORT_ARK_FE_N_GLASS) return;
    if (S.nGlass > 0 && S.marchT - S.lastSpawnT < FE_SPAWN_GAP) return;
    nOut = 0;
    for (k = 0; k < PORT_ARK_FE_N_GLASS; k++) if (S.glass[kSpawnOrder[k]]) nOut++;
    for (k = 0; k < PORT_ARK_FE_N_GLASS; k++) if (!S.glass[kSpawnOrder[k]]) break;
    if (k >= PORT_ARK_FE_N_GLASS) return;
    slot = kSpawnOrder[k];
    pad = kLabPad[nOut % FE_N_LAB];
    if (!padFree(pad)) return;
    c = spawnBody(slot == 0 ? BODY_Ourumov : BODY_Russian_Soldier, FE_GLASS_CHR0 + slot, pad, kAiSleep);
    if (!c) {
        printf(FE ": glass spawn slot %d failed on stock pad %d (free chr slots %d)\n",
               slot, pad, chrGetNumFree());
        return;
    }
    claimGlass(c, slot, pad);
    S.glassGoal[slot] = (slot == 0) ? 0 : -1;
    S.glassBest[slot] = 1.0e30f;
    S.glassStuck[slot] = 0;
    if (slot == 0) S.slotOwner[0] = 0;
    printf(FE ": tick %d glass release %d of %d chr %d pad %d (march %d)\n",
           S.absT, nOut + 1, PORT_ARK_FE_N_GLASS, slot, pad, S.marchT);
}

static void fillGlass(void)
{
    s32 i, ok = 0;
    chooseGlassLayout();
    printf(FE ": glass lab pads: 296 297 298 299 300 301 list 0x040d ai_12 "
           "(chrs 60-65, body 35, rooms 192/193). Pads 293 and 294 are room 198 "
           "and are not used. Slots are claimed on the way in, deepest first.\n");
    s_entrySign = 0;
    for (i = 0; i < FE_N_LAB; i++) {
        PadRecord *pd = padAt(kLabPad[i]);
        if (pd) printf(FE ": glass lab pad %d auth %.0f %.0f room %d, layout centre %.0f %.0f\n", kLabPad[i],
                       pd->pos.x / sc(), pd->pos.z / sc(), stockPadRoom(kLabPad[i]), s_layPx, s_layPz);
    }
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
        S.glassPad[i] = kLabPad[i % FE_N_LAB];
        s_settle[i] = 0;
        s_assist[i] = 0;
        S.glassGoal[i] = -1;
        S.slotOwner[i] = -1;
        S.glassStuck[i] = 0;
        S.glassBest[i] = 1.0e30f;
        if (recordSlot(i)) ok++;
    }
    S.glassPlan = 1;
    printf(FE ": tick %d glass destinations %d/%d on the lab pads\n",
           S.absT, ok, PORT_ARK_FE_N_GLASS);
}

/* Ourumov calls it, then the twelve open fire. The 15 s break counts from here. */
static void cueFire(void)
{
    s32 i;
    hudmsgTopShow((char *)FE_LINE_FIRE);
    printf(FE ": tick %d Fire!\n", S.absT);
    for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) {
        ChrRecord *c = S.glass[i];
        s32 slot = S.glassGoal[i] > 0 ? S.glassGoal[i] : i, k = glassPaneFor(c), pad;
        const u8 *t = (slot <= 6 || s_lineOk) ? kAiFireGlassK : kAiFireGlassS;   /* GM-25: the whole line fires (the standing aim never does) */
        size_t n = (slot <= 6 || s_lineOk) ? sizeof kAiFireGlassK : sizeof kAiFireGlassS;
        if (!c) continue;
        pad = (k >= 0 && S.pane[k]) ? (s32)S.pane[k]->pad : -1;
        if (pad < 0) { setAi(c, kAiFireBond); continue; }
        memcpy(s_aiGlass[i], t, n);
        s_aiGlass[i][5] = (u8)((pad >> 8) & 0xff);   /* FE_T order: high byte first */
        s_aiGlass[i][6] = (u8)(pad & 0xff);
        S.paneTurn[i] = k;
        setAi(c, s_aiGlass[i]);
    }
    if (S.glass[0]) setAi(S.glass[0], kAiSleep);
    for (i = 0; i < 3; i++) if (S.pane[i] && S.pane[i]->prop)
        printf(FE ": tick %d pane %d at %.1f %.1f %.1f room %d\n", S.absT, i, S.pane[i]->runtime_pos.x / sc(), S.pane[i]->runtime_pos.y / sc(),
               S.pane[i]->runtime_pos.z / sc(), S.pane[i]->prop->stan ? (s32)S.pane[i]->prop->stan->room : -1);
    for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) if (S.glass[i] && S.glass[i]->prop && S.glass[i]->model)
        printf(FE ": tick %d volley soldier %d at %.1f %.1f yaw %.2f pane %d\n", S.absT, i, S.glass[i]->prop->pos.x / sc(), S.glass[i]->prop->pos.z / sc(),
               getsubroty(S.glass[i]->model), S.paneTurn[i]);
    /* the panes take real rounds from here: mortal, but no round breaks them before the 15 s mark */
    for (i = 0; i < 3; i++) {
        ObjectRecord *o = S.pane[i];
        if (!o || !o->prop || (o->state & PROPSTATE_DESTROYED)) continue;
        o->flags &= ~PROPFLAG_INVINCIBLE;
        o->damage = o->maxdamage + 1.0e12f;
    }
    S.fireOn = 1;
    S.fireTicks = 0;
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

/* after the glass: the squad goes back to the stock fire at Bond */
static void afterBreak(void)
{
    s32 i;
    for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) if (alive(S.glass[i])) setAi(S.glass[i], kAiFireBond);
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
    afterBreak();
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
    s = sc();
    {   /* v0.3.3: the door's own frame - Bond walking through the real decoder door seals it */
        f32 cx, cz, fy, nx, nz;
        if (!doorFrame(&cx, &fy, &cz, &nx, &nz)) return;
        (void)pd; (void)len;
        lx = nx; lz = nz;
        dx = bp->pos.x - cx * s;
        dz = bp->pos.z - cz * s;
        side = dx * lx + dz * lz;
        dist = sqrtf(dx * dx + dz * dz);
        th = 20.0f * s;
        nearR = 220.0f * s;
        wasNear = S.near;
        S.near = dist < nearR && fabsf(g_CurrentPlayer->field_70 / s - fy) < 60.0f
              && fabsf(-dx * lz + dz * lx) < 80.0f * s;   /* the door's storey, in front of the doorway */
    }
    /* v0.3.3c: hadSide latches "seen on the corridor side". prevSide used to be the
     * previous tick's side, so a real walk (2-3 auth a tick) never jumped from
     * < -20 to > +20 in one tick; only the harness teleport step did. */
    (void)wasNear;
    if (S.near && side < -th) { S.hadSide = 1; S.prevSide = side; }
    if (S.near && S.hadSide && side > th
        && (d->openstate == DOORSTATE_OPENING || d->openPosition > 0.05f))
        seal(d);
    if (!S.near) S.hadSide = 0;
}

static s32 galLos(ChrRecord *a, ChrRecord *b)
{
    if (!a || !b || !b->prop) return 0;
    return lineClear(a, b->prop->pos.x, b->prop->pos.z);
}

/* One step toward Alec, in world units, and only onto the bottling floor.
 * Probing from the soldier's own height finds the gallery floor and leaves
 * him there. Abort instead of taking that step. */
/* Both dead, and neither has reached the landing. The player case skips the
 * fight and uses the "see that coming" line. */
static void noteBothBeforeDoor(void)
{
    s32 i, player = 0;
    if (S.galSkip || S.galLand[0] || S.galLand[1]) return;
    if (!S.galKilled[0] || !S.galKilled[1]) return;
    S.galSkip = 1;
    for (i = 0; i < 2; i++) if (S.galHit[i] == 2 || S.galHit[i] == 0) player++;
    if (player == 2) {
        galleryLine(FE_LINE_SAW, "pre-event both player");
        printf(FE ": tick %d gallery case pre-event: both dead before the upper door, fight skipped\n", S.absT);
    } else {
        printf(FE ": tick %d gallery case both dead before the landing (not both by the player), no railing fall\n", S.absT);
    }
}

static void noteGalleryDeath(ChrRecord *c, s32 i)
{
    const char *who = "unrecorded";
    s32 order;
    if (S.galKilled[i]) return;
    S.galKilled[i] = 1;
    if (S.galHit[i] == 2) { S.galByPlayer++; who = "player"; }
    else if (S.galHit[i] == 1) { S.galReal[i] = 1; S.galByAlec++; who = "alec"; }
    else { S.galByPlayer++; S.galHit[i] = 2; who = "player"; }
    S.galDeathN++;
    order = S.galDeathN;
    printf(FE ": tick %d gallery kill %s: soldier %d (chr 0x%02x) death %d\n",
           S.absT, who, i, (s32)c->chrnum, order);
    if (!S.galLand[0] && !S.galLand[1]) {
        printf(FE ": tick %d gallery death %d slot %d (%s): stock death before the landing\n",
               S.absT, order, i, who);
        return;
    }
    if (order == 1 || S.galHit[i] != 1 || !S.galLand[i]) {
        printf(FE ": tick %d gallery death %d slot %d (%s): stock on the landing\n",
               S.absT, order, i, who);
        return;
    }
    startRailingFall(c, i);
}

static void noteGalleryCase(void)
{
    if (S.galCase || S.galSkip) return;
    if (S.galDeathN < 2) return;
    if (S.galByPlayer >= 2)
        galleryLine(FE_LINE_QUICK, "both player");
    else if (S.galByPlayer == 1)
        galleryLine(FE_LINE_NICE, "single player kill");
    else
        printf(FE ": tick %d gallery case both alec (soldier 2 railing fall if he had reached the landing)\n", S.absT);
    S.galCase = 1;
}

static s32 facendCheck(void)
{
    const char *c = getenv("GE_ARKCHECK");
    const char *f = getenv("GE_ARK_FACEND");
    return c && c[0] && c[0] != '0' && f && f[0] && f[0] != '0';
}

static void tickGallery(s32 dt)
{
    ChrRecord *a = alec();
    s32 i, dead = 0, aimed = -1;
    S.galT += dt;
    openGalleryDoor();
    /* The harness sets g_PlayerInvincible. That must not hide Bond: an
     * automatic weapon only shoots him if he was seen recently. */
    { extern void bondviewSetVisibleToGuardsFlag(s32); bondviewSetVisibleToGuardsFlag(1); }
    if (a) {
        a->chrflags |= CHRFLAG_INVINCIBLE | CHRFLAG_CAN_SHOOT_CHRS;
        a->accuracyrating = 100;
        /* His stock walk to pad 124 is still running as ACT_GOPOS. Hold him
         * and kneel. A floor-tile trace cannot see the catwalk. */
        if (a->actiontype == ACT_GOPOS || a->actiontype == ACT_RUNPOS || a->actiontype == ACT_ATTACKWALK)
            a->actiontype = ACT_STAND;
    }
    for (i = 0; i < 2; i++) {
        ChrRecord *c = S.gal[i];
        if (!c && S.galT < 300 && !S.galSkip) {
            s32 num = i ? FE_GAL_CHR1 : FE_GAL_CHR0;
            ChrRecord *s = chrFindByLiteralId(num);
            /* ai_41 sleeps once per soldier. The spec's invincible Bond used to
             * skip those spawns entirely; portArkFacendIgnoreInvincibleSpawn
             * lets them through until both are claimed. */
            if (s && s->model && !wasHere(s) && !chrIsDead(s)) claimGal(s, i, 0);
            else if (s && s->model && !wasHere(s) && chrIsDead(s)) {
                S.gal[i] = s;
                S.galN++;
                S.galStock++;
                noteGalleryDeath(s, i);
            } else if (!s && S.galT >= 180) {
                ChrRecord *n;
                printf(FE ": tick %d stock gallery chr 0x%02x never spawned, adding one\n", S.absT, num);
                n = spawnBody(BODY_Russian_Soldier, num, PORT_ARK_FE_PAD_GALLERY, kAiSleep);
                if (n) claimGal(n, i, 1);
                else printf(FE ": gallery filler %d did not spawn (free slots %d)\n", i, chrGetNumFree());
            } else if (s && !s->model && S.galT == 180)
                printf(FE ": tick %d gallery chr 0x%02x exists but has no model yet\n", S.absT, num);
            else if (s && s->model && wasHere(s) && !S.galWhy[i]) {
                S.galWhy[i] = 1;
                printf(FE ": tick %d gallery chr 0x%02x counts as a level chr (slot and id already there before the event)\n", S.absT, num);
            }
            c = S.gal[i];
        }
        if (!c && !S.galVoid[i] && !S.galSkip && S.galT >= 300) {
            /* v0.3.3c: never let a missing gallery soldier stall the finale */
            S.galVoid[i] = 1;
            S.galKilled[i] = 1;
            S.galHit[i] = -1;   /* nobody's kill: no praise line */
            S.galN++;
            S.galDeathN++;
            printf(FE ": tick %d gallery soldier %d never claimed (chr 0x%02x %s), counted as done\n", S.absT, i,
                   (s32)(i ? FE_GAL_CHR1 : FE_GAL_CHR0), chrFindByLiteralId(i ? FE_GAL_CHR1 : FE_GAL_CHR0) ? "present" : "absent");
        }
        if (!c) { if (S.galVoid[i]) dead++; continue; }
        if (!S.galKilled[i] && alive(c) && !S.galSkip && S.galT >= 45 * 60) {
            /* v0.3.3c: a soldier nobody can reach (stuck off the landing, out of every line of fire) */
            coord3d dir; dir.x = 0; dir.y = 0; dir.z = 1;
            if (!S.galTimeout) printf(FE ": tick %d gallery timeout: soldier %d still alive after 45 s, he falls\n", S.absT, i);
            S.galTimeout = 1;
            c->chrflags &= ~CHRFLAG_INVINCIBLE;
            if (c->maxdamage < 1.0f) c->maxdamage = 8.0f;
            c->damage = c->maxdamage;
            if (c->actiontype != ACT_DIE && c->actiontype != ACT_DEAD && c->actiontype != ACT_PREARGH)
                handles_shot_actors(c, HIT_CHEST, &dir, ITEM_WPPK, 0);
        }
        if (!S.galKilled[i] && alive(c) && !S.galSkip) {
            c->chrflags &= ~CHRFLAG_INVINCIBLE;
            c->chrflags |= CHRFLAG_CAN_SHOOT_CHRS;
            if (!S.galLand[i]) stepOntoLanding(c, i);
            if (S.galLand[i]) {
                if (c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS || c->actiontype == ACT_PATROL) {
                    c->actiontype = ACT_STAND;
                    c->prop->pos = S.galPin[i];
                }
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
                     * kneel while the pose is still at the start. */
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
                /* Floor-tile LOS never reaches a target on the catwalk. Kneel
                 * once he is on the landing; the attack does its own checks. */
                if (a && aimed < 0) {
                    aimed = i;
                    if (!S.galAim[i] || a->actiontype != ACT_ATTACK) {
                        actor_kneel_aim_at_actor(a, TARGET_CHR, (s32)c->chrnum);
                        if (!S.galAim[i])
                            printf(FE ": tick %d Alec kneel-fire at soldier %d chr 0x%02x (on the landing)\n",
                                   S.absT, i, (s32)c->chrnum);
                        S.galAim[i] = 1;
                    }
                }
            }
        } else if (!S.galKilled[i] && chrIsDead(c)) {
            noteGalleryDeath(c, i);
        }
        if (chrIsDead(c) || S.galKilled[i]) dead++;
    }
    noteBothBeforeDoor();
    noteGalleryCase();
    if (!S.galLogged && S.galN >= PORT_ARK_FE_N_GALLERY) {
        S.galLogged = 1;
        printf(FE ": tick %d gallery spawn: stock %d + new %d\n", S.absT, S.galStock, S.galNew);
    }
    S.galDead = dead;
    if (S.galN >= PORT_ARK_FE_N_GALLERY && dead >= PORT_ARK_FE_N_GALLERY && S.phase == PORT_ARK_FE_GALLERY) {
        /* The harness camera was cutting to the glass room on this same tick,
         * before the railing fall could be shot. Hold the gallery 1.5 s. */
        if (facendCheck()) {
            if (!S.fallHold) S.fallHold = 1;
            if (S.fallHoldT < 90) { S.fallHoldT += dt; return; }
        }
        S.phase = PORT_ARK_FE_GLASS;
        if (a) a->chrflags &= ~CHRFLAG_INVINCIBLE;
        fillGlass();
        armPanes();
        if (a) {
            setAi(a, kAiSleep);
            chrGoToPad(a, FE_PAD(PORT_ARK_FE_PAD_ALEC), SPEED_RUN);
        }
        printf(FE ": tick %d glass squad spawning on the lab scientist pads, Fire waits until they arrive\n",
               S.absT);
    }
}

extern s32 plot_course_for_actor(ChrRecord *self, coord3d *pos, StandTile *stan, SPEED speed);
extern void sub_GAME_7F024CF8(ChrRecord *self, coord3d *pos);

#define FE_MARCH_ARRIVE 25.0f
#define FE_MARCH_LIMIT  (35 * 60)

static void orderRun(ChrRecord *c, s32 i)
{
    coord3d *goal = &S.glassPos[i];
    if (s_slotStan[i] && plot_course_for_actor(c, goal, s_slotStan[i], SPEED_RUN)) return;
    sub_GAME_7F024CF8(c, goal);
}

static void orderRally(ChrRecord *c)
{
    f32 s = sc(), fy = 0;
    f32 along = s_gapHi + 10.0f;
    f32 x = s_layPx + s_layIx * along;
    f32 z = s_layPz + s_layIz * along;
    coord3d goal;
    StandTile *t = floorAt(x, s_layY, z, &fy);
    goal.x = x * s;
    goal.y = (t ? fy : s_layFloor) + 22.0f * s;
    goal.z = z * s;
    /* v0.3.3: sprint the long lab route (stock chrGoToPad sprint, as the alarm AI does) */
    if (t && plot_course_for_actor(c, &goal, t, SPEED_SPRINT)) return;
    sub_GAME_7F024CF8(c, &goal);
}

static void slotAuth(s32 slot, f32 *x, f32 *z)
{
    slotAt(slot, x, z);
}

/* An arrived man standing on the straight line makes that slot a trap. */
static s32 laneBlocked(s32 chr, s32 slot)
{
    ChrRecord *c = S.glass[chr];
    f32 s = sc(), sx, sz, cx, cz;
    s32 j;
    if (!c || !c->prop) return 1;
    slotAuth(slot, &sx, &sz);
    cx = c->prop->pos.x / s;
    cz = c->prop->pos.z / s;
    for (j = 0; j < PORT_ARK_FE_N_GLASS; j++) {
        f32 ax, az, dx, dz, len2, t, px, pz;
        if (j == chr || !S.glassArr[j] || !S.glass[j] || !S.glass[j]->prop) continue;
        ax = S.glass[j]->prop->pos.x / s;
        az = S.glass[j]->prop->pos.z / s;
        dx = sx - cx;
        dz = sz - cz;
        len2 = dx * dx + dz * dz;
        if (len2 < 4.0f) continue;
        t = ((ax - cx) * dx + (az - cz) * dz) / len2;
        if (t < 0.2f || t > 0.92f) continue;
        px = cx + t * dx;
        pz = cz + t * dz;
        if ((ax - px) * (ax - px) + (az - pz) * (az - pz) < 14.0f * 14.0f) return 1;
    }
    return 0;
}

static s32 claimBest(s32 chr, s32 nearestOnly)
{
    ChrRecord *c = S.glass[chr];
    f32 s = sc(), cx, cz, bestScore = -1.0e30f, bestD = 1.0e30f;
    s32 slot, best = -1, old;
    if (!c || !c->prop || chr == 0) return 0;
    cx = c->prop->pos.x / s;
    cz = c->prop->pos.z / s;
    old = S.glassGoal[chr];
    if (old > 0 && S.slotOwner[old] == chr) S.slotOwner[old] = -1;
    S.glassGoal[chr] = -1;
    for (slot = 1; slot < PORT_ARK_FE_N_GLASS; slot++) {
        f32 x, z, along, across, score, d;
        if (S.slotOwner[slot] >= 0) continue;
        if (nearestOnly && slot == old) continue;
        slotAuth(slot, &x, &z);
        d = (x - cx) * (x - cx) + (z - cz) * (z - cz);
        if (nearestOnly) {
            if (d < bestD) { bestD = d; best = slot; }
            continue;
        }
        if (laneBlocked(chr, slot)) continue;
        along = (x - s_layPx) * s_layIx + (z - s_layPz) * s_layIz;
        across = (x - s_layPx) * s_layRx + (z - s_layPz) * s_layRz;
        /* v0.3.3: the far end from the door first, column by column (the staggered
         * ranks alternate back/front), each man nearer the door than all before him,
         * so nobody has to get past a man who is already standing. Rank first left
         * the back rank to be walked along between the front rank and bench 522. */
        score = -across * (f32)s_entrySign * 100.0f - along;
        if (score > bestScore) { bestScore = score; best = slot; }
    }
    if (best < 0 && !nearestOnly) {
        for (slot = 1; slot < PORT_ARK_FE_N_GLASS; slot++) {
            f32 x, z, d;
            if (S.slotOwner[slot] >= 0) continue;
            slotAuth(slot, &x, &z);
            d = (x - cx) * (x - cx) + (z - cz) * (z - cz);
            if (d < bestD) { bestD = d; best = slot; }
        }
    }
    if (best < 0) {
        if (old > 0) { S.slotOwner[old] = chr; S.glassGoal[chr] = old; }
        return 0;
    }
    S.slotOwner[best] = chr;
    S.glassGoal[chr] = best;
    S.glassBest[chr] = 1.0e30f;
    S.glassStuck[chr] = 0;
    c->actiontype = ACT_STAND;
    orderRun(c, best);
    printf(FE ": tick %d glass chr %d takes slot %d (%s, entry %c)\n",
           S.absT, chr, best, nearestOnly ? "nearest, he was stuck" : "deepest open",
           s_entrySign < 0 ? '-' : '+');
    return 1;
}

static s32 onApproach(s32 chr)
{
    ChrRecord *c = S.glass[chr];
    PadRecord *pd;
    f32 s, dx, dz;
    s32 room;
    if (!c || !c->prop) return 0;
    room = c->prop->stan ? (s32)c->prop->stan->room : -1;
    if (room == s_layRoom) return 1;
    /* v0.3.3: claim only inside the glass room. The 90-auth circle reached into the
     * room-197 doorway, where the men jam and pass each other after claiming. */
    if (s_layRoom >= 0) return 0;
    s = sc();
    pd = padAt(S.glassPad[chr]);
    if (pd) {
        dx = (c->prop->pos.x - pd->pos.x) / s;
        dz = (c->prop->pos.z - pd->pos.z) / s;
        if (dx * dx + dz * dz < 24.0f * 24.0f) return 0;
    }
    dx = c->prop->pos.x / s - s_layPx;
    dz = c->prop->pos.z / s - s_layPz;
    return dx * dx + dz * dz < 90.0f * 90.0f;
}

/* The man closest to the formation claims first, so the lead soldier gets
 * the slot nearest the panes and the last man stays by the door. */
static void assignSlots(void)
{
    s32 ord[PORT_ARK_FE_N_GLASS], n = 0, i, a, b;
    f32 s = sc();
    /* v0.3.3: the entry side is where the first man actually comes in, locked for the
     * whole march. It was the mean across of the men still on the lab route, which
     * flipped mid-march (+ then -), so the first men filled the slots by the door and
     * everyone after them had to get past. */
    for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) {
        if (!S.glass[i] || S.glassArr[i] || S.glassGoal[i] >= 0) continue;
        if (!onApproach(i)) continue;
        ord[n++] = i;
    }
    if (n && !s_entrySign) {
        ChrRecord *c = S.glass[ord[0]];
        f32 bd = 1.0e30f, across = 0;
        for (a = 0; a < n; a++) {
            f32 x = S.glass[ord[a]]->prop->pos.x / s - s_layPx, z = S.glass[ord[a]]->prop->pos.z / s - s_layPz;
            if (x * x + z * z < bd) { bd = x * x + z * z; c = S.glass[ord[a]]; }
        }
        across = (c->prop->pos.x / s - s_layPx) * s_layRx + (c->prop->pos.z / s - s_layPz) * s_layRz;
        s_entrySign = across >= 0.0f ? 1 : -1;
        printf(FE ": tick %d glass entry side %c (first man in at across %.0f), far end fills first\n",
               S.absT, s_entrySign < 0 ? '-' : '+', across);
    }
    n = 0;
    for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) {
        if (!S.glass[i] || S.glassArr[i] || S.glassGoal[i] >= 0) continue;
        if (!onApproach(i)) continue;
        ord[n++] = i;
    }
    for (a = 0; a < n; a++) {
        for (b = a + 1; b < n; b++) {
            f32 da, db, ax, az, bx, bz;
            ax = S.glass[ord[a]]->prop->pos.x / s - s_layPx;
            az = S.glass[ord[a]]->prop->pos.z / s - s_layPz;
            bx = S.glass[ord[b]]->prop->pos.x / s - s_layPx;
            bz = S.glass[ord[b]]->prop->pos.z / s - s_layPz;
            da = ax * ax + az * az;
            db = bx * bx + bz * bz;
            if (db < da) { s32 t = ord[a]; ord[a] = ord[b]; ord[b] = t; }
        }
    }
    for (a = 0; a < n; a++) claimBest(ord[a], 0);
}

/* v0.3.3: an arrived man stands up to 25 auth short of his slot, mostly on the
 * entry side - in the lane of the next man (11-13 auth spacing, men stuck behind
 * him). He now steps the rest of the way onto the exact slot (s_settle 1 -> 2),
 * and Fire waits for that. A man with no progress for 3 s and no other free slot
 * is walked straight in (s_assist), past whoever blocks the lane. */
#define FE_SETTLE_STEP 1.5f   /* auth per tick, about a walk */
#define FE_ASSIST_STEP 1.6f   /* auth per tick, about a run */
#define FE_ASSIST_RANGE 250.0f

/* Move c up to step*dt auth straight toward slot goal on the floor. Returns the distance left. */
static f32 glideToSlot(ChrRecord *c, s32 goal, f32 step, s32 dt)
{
    f32 s = sc(), cx, cz, gx, gz, dx, dz, d, m;
    if (!alive(c) || goal < 0) return 0.0f;
    cx = c->prop->pos.x / s; cz = c->prop->pos.z / s;
    gx = S.glassPos[goal].x / s; gz = S.glassPos[goal].z / s;
    dx = gx - cx; dz = gz - cz;
    d = sqrtf(dx * dx + dz * dz);
    if (d < 0.5f) {
        if (d > 0.0f) moveChrAuth(c, gx, s_layY, gz);
        return 0.0f;
    }
    m = step * (f32)(dt > 0 ? dt : 1);
    if (m >= d) { if (moveChrAuth(c, gx, s_layY, gz)) return 0.0f; return d; }
    if (!moveChrAuth(c, cx + dx * (m / d), s_layY, cz + dz * (m / d))) return d;
    return d - m;
}

static s32 glassSettled(void)
{
    s32 i;
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++)
        if (alive(S.glass[i]) && S.glassArr[i] && s_settle[i] != 2) return 0;
    return 1;
}

/* Walk from the lab pads. Fire waits until they are in the slots, or 35 s. */
extern s32 facend_p4_owns_glass(void);   /* port_ark_fin_p4.c */
static void marchGlass(s32 dt)
{
    s32 i, n = 0, live = 0, mx = 0, q;
    f32 s = sc();
    if (S.fireOn || !S.glassPlan) return;
    if (facend_p4_owns_glass()) return;   /* package 4: the storm drives the glass room's men now */
    /* GM-18 (5.7): the pre-staged march helps its stragglers twice as early, four times once package 3 wants "Fire!" */
    q = S.prestaged ? (S.fireHold ? 2 : 4) : 1;
    S.marchT += dt;
    releaseGlass();
    assignSlots();
    {   /* GE_ARK_FE_TRACE=1: once a second, where every glass man is (diagnostics only) */
        static s32 tr = -1, lastT = -1000;
        if (tr < 0) { const char *e = getenv("GE_ARK_FE_TRACE"); tr = e && e[0] == '1'; }
        if (tr && S.marchT - lastT >= 60) {
            lastT = S.marchT;
            for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
                ChrRecord *c = S.glass[i];
                if (!alive(c)) continue;
                printf(FE ": trace t %d chr %d auth %.0f %.0f room %d act %d goal %d arr %d\n", S.marchT, i,
                       c->prop->pos.x / s, c->prop->pos.z / s, c->prop->stan ? (s32)c->prop->stan->room : -1,
                       (s32)c->actiontype, S.glassGoal[i], S.glassArr[i]);
            }
        }
    }
    if (S.prestaged && !S.fireHold && !S.hurry && S.nGlass >= PORT_ARK_FE_N_GLASS) {
        /* GM-18 (5.7): package 3 wants "Fire!" - every man still on the lab route goes to the rally point (out of the
         * bottling room's view) and all who are not in place yet walk straight in to a slot at run speed */
        s32 nh = 0;
        S.hurry = 1;
        for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
            ChrRecord *c = S.glass[i];
            f32 along = s_gapHi + 10.0f;
            if (!alive(c) || S.glassArr[i]) continue;
            if (!(c->prop->stan && (s32)c->prop->stan->room == s_layRoom)
                && moveChrAuth(c, s_layPx + s_layIx * along, s_layY, s_layPz + s_layIz * along)) {
                c->actiontype = ACT_STAND; S.farRescue[i] = 2; S.farBest[i] = 0.0f; S.farStuck[i] = 0;
            }
            if (i != 0 && S.glassGoal[i] < 0) claimBest(i, 0);
            S.glassStuck[i] = 0; S.glassBest[i] = 1e9f;
            s_assist[i] = 1; nh++;
        }
        printf(FE ": tick %d Fire! wanted: %d glass man / men not in place yet walk straight in (march %d ticks)\n", S.absT, nh, S.marchT);
    }
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
        ChrRecord *c = S.glass[i];
        s32 goal;
        f32 dx, dz, dist;
        if (!alive(c)) continue;
        live++;
        goal = S.glassGoal[i];
        if (i != 0 && !S.glassArr[i]) {
            /* v0.3.3: a man who has made no headway toward the glass room for 4 s on the lab route gets a fresh
             * route; after 8 s he is put at the room's rally point (out of the bottling room's view). */
            f32 rx = c->prop->pos.x / s - s_layPx, rz = c->prop->pos.z / s - s_layPz, rd = sqrtf(rx * rx + rz * rz);
            s32 inRoom = c->prop->stan && (s32)c->prop->stan->room == s_layRoom;
            if (S.farBest[i] <= 0.0f || rd + 8.0f < S.farBest[i]) { S.farBest[i] = rd; S.farStuck[i] = 0; }
            else if (!inRoom) S.farStuck[i] += dt;
            if (!inRoom && S.farStuck[i] > 4 * 60 / q && S.farRescue[i] == 0) {
                S.farRescue[i] = 1;
                printf(FE ": tick %d glass chr %d no headway for %d ticks at %.0f %.0f (room %d), new route\n", S.absT, i,
                       S.farStuck[i], c->prop->pos.x / s, c->prop->pos.z / s, c->prop->stan ? (s32)c->prop->stan->room : -1);
                orderRally(c);
            } else if (!inRoom && S.farStuck[i] > 8 * 60 / q && S.farRescue[i] == 1) {
                f32 along = s_gapHi + 10.0f;
                S.farRescue[i] = 2;
                if (moveChrAuth(c, s_layPx + s_layIx * along, s_layY, s_layPz + s_layIz * along)) {
                    printf(FE ": tick %d glass chr %d stuck on the route %d ticks, placed at the rally point\n", S.absT, i, S.farStuck[i]);
                    S.farBest[i] = 0.0f; S.farStuck[i] = 0; S.glassStuck[i] = 0; S.glassBest[i] = 1e9f;
                    c->actiontype = ACT_STAND;
                }
            }
        }
        if (i != 0 && goal < 0) {
            if (c->actiontype != ACT_GOPOS && c->actiontype != ACT_RUNPOS)
                orderRally(c);
            continue;
        }
        if (goal < 0) goal = i;
        dx = (c->prop->pos.x - S.glassPos[goal].x) / s;
        dz = (c->prop->pos.z - S.glassPos[goal].z) / s;
        dist = sqrtf(dx * dx + dz * dz);
        if (S.glassArr[i] || dist <= FE_MARCH_ARRIVE) {
            if (!S.glassArr[i]) {
                S.glassArr[i] = 1;
                S.glassArrT[i] = S.marchT;
                c->actiontype = ACT_STAND;
                if (c->model) setsubroty(c->model, portArkFacendGlassYaw());
                pinModel(c);
                printf(FE ": tick %d glass chr %d arrived slot %d facing the panes, %.0f auth, %d ticks (%.2f s)\n",
                       S.absT, i, goal, dist, S.marchT, S.marchT / 60.0f);
            }
            if (s_settle[i] != 2) {
                if (!s_settle[i]) s_settle[i] = 1;
                if (glideToSlot(c, goal, FE_SETTLE_STEP, dt) <= 0.0f) {
                    s_settle[i] = 2;
                    S.glassArrT[i] = S.marchT;   /* the march ends on the exact slot */
                    printf(FE ": tick %d glass chr %d settled on slot %d, %d ticks (%.2f s)\n",
                           S.absT, i, goal, S.marchT, S.marchT / 60.0f);
                }
            }
            if (S.glassArrT[i] > mx) mx = S.glassArrT[i];
            n++;
            continue;
        }
        if (s_assist[i]) {
            glideToSlot(c, goal, FE_ASSIST_STEP, dt);
            if (c->actiontype != ACT_GOPOS && c->actiontype != ACT_RUNPOS) orderRun(c, goal);
            continue;
        }
        if (dist + 8.0f < S.glassBest[i]) {
            S.glassBest[i] = dist;
            S.glassStuck[i] = 0;
        } else {
            S.glassStuck[i] += dt;
        }
        /* v0.3.3: close to his slot and pinned on a bench corner or a neighbour for 1.5 s:
         * walk him the last few steps straight in instead of sending him elsewhere. */
        if (i != 0 && S.glassStuck[i] > 90 / q && dist < (s_lineOk ? FE_ASSIST_RANGE : 60.0f) && c->prop->stan && (s32)c->prop->stan->room == s_layRoom) {   /* GM-25: in the glass room the line slot is straight ahead: walk in, no slot swapping */
            s_assist[i] = 1;
            S.glassStuck[i] = 0;
            printf(FE ": tick %d glass chr %d walked straight in to slot %d (%.0f auth, pinned close to it)\n",
                   S.absT, i, goal, dist);
            continue;
        }
        if (i != 0 && S.glassStuck[i] > 3 * 60 / q) {
            printf(FE ": tick %d glass chr %d stuck %d ticks on slot %d, retargeting\n",
                   S.absT, i, S.glassStuck[i], goal);
            S.glassStuck[i] = 0;
            if (!claimBest(i, 1) && dist < FE_ASSIST_RANGE && c->prop->stan && (s32)c->prop->stan->room == s_layRoom) {
                s_assist[i] = 1;
                printf(FE ": tick %d glass chr %d walked straight in to slot %d (%.0f auth, lane blocked)\n",
                       S.absT, i, goal, dist);
            }
            continue;
        }
        if (c->actiontype != ACT_GOPOS && c->actiontype != ACT_RUNPOS)
            orderRun(c, goal);
    }
    if (S.nGlass >= PORT_ARK_FE_N_GLASS && live > 0 && n >= live) {
        if (S.faceHold == 0 && glassSettled())
            printf(FE ": tick %d glass squad in position, max %d ticks (%.2f s)\n",
                   S.absT, mx, mx / 60.0f);
        if (glassSettled()) S.faceHold += dt;
        /* Everyone on his exact slot, the pane facing held long enough for the squad shot, then Fire. */
        if (S.faceHold >= 30 && !S.fireHold) cueFire();
    } else if (S.marchT >= FE_MARCH_LIMIT && !S.fireHold) {
        printf(FE ": tick %d glass march timeout, %d/%d in position\n", S.absT, n, live);
        cueFire();
    }
}

/* The arrival tick sets the yaw once. The run anim puts it back on the
 * next chr tick, which left the right-hand file looking along their path.
 * Re-apply it every tick until Fire has been on long enough for the shot. */
static void facePanes(void)
{
    f32 yaw;
    s32 i;
    if (!S.glassPlan) return;
    if (S.fireOn && S.fireTicks > 45) return;
    yaw = portArkFacendGlassYaw();
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
        ChrRecord *c = S.glass[i];
        if (!alive(c) || !S.glassArr[i] || !c->model) continue;
        if (!S.fireOn && (c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS
                          || c->actiontype == ACT_ATTACKWALK || c->actiontype == ACT_STAND)) {
            c->actiontype = ACT_STAND;
            c->act_stand.face_entitytype = 0;
            c->act_stand.reaim = 0;
            c->act_stand.prestand = 0;
        }
        setsubroty(c->model, yaw);
    }
}

static void tickGlass(s32 dt)
{
    ChrRecord *a = alec();
    marchGlass(dt);
    if (a && alive(a) && !S.p3own) {   /* package 3 keeps Alec in his tank-hall cover (port_ark_fin_p3.c) */
        if (a->ailist != (AIRecord *)kAiSleep) setAi(a, kAiSleep);
        if (a->actiontype != ACT_GOPOS && a->actiontype != ACT_RUNPOS)
            chrGoToPad(a, FE_PAD(PORT_ARK_FE_PAD_ALEC), SPEED_RUN);
    }
    if (S.fireOn && !S.broken) {
        s32 k, left = 0;
        S.fireTicks += dt;
        /* 15 s: the next round on each pane breaks it (stock objApplyDamage: damage <= maxdamage) */
        if (S.fireTicks >= PORT_ARK_FE_GLASS_TICKS && !S.armBreak) {
            S.armBreak = 1;
            for (k = 0; k < 3; k++) {
                ObjectRecord *o = S.pane[k];
                if (o && o->prop && !(o->state & PROPSTATE_DESTROYED)) o->damage = o->maxdamage + 1.0f;
            }
            printf(FE ": tick %d fire tick %d: panes armed, the next round on each breaks it\n", S.absT, S.fireTicks);
        }
        for (k = 0; k < 3; k++) {
            ObjectRecord *o = S.pane[k];
            if (!o || !o->prop) continue;
            if (o->state & PROPSTATE_DESTROYED) {
                if (S.paneBrkT[k] <= 0) {
                    S.paneBrkT[k] = S.fireTicks;
                    printf(FE ": tick %d pane %d broke at fire tick %d (%.2f s) by %s, %d hits on it\n", S.absT, k,
                           S.fireTicks, S.fireTicks / 60.0f, S.paneByShot[k] ? "a squad round" : "other damage", S.paneHit[k]);
                }
                continue;
            }
            if (paneLive(k)) left++;
        }
        if (!left) breakPanes();   /* the shot panes are down: the corridor window goes with them */
        else if (S.fireTicks >= PORT_ARK_FE_GLASS_TICKS + PORT_ARK_FE_GLASS_SAFETY) {
            S.safetyN = left;
            printf(FE ": tick %d safety break: %d pane(s) not hit within %d ticks of the mark\n", S.absT, left, PORT_ARK_FE_GLASS_SAFETY);
            breakPanes();
        }
    }
    facePanes();
}

static void pinGlass(void)
{
    s32 i;
    if (S.phase != PORT_ARK_FE_GLASS || S.fireOn) return;
    if (facend_p4_owns_glass()) return;   /* package 4: the storm drives the glass room's men now */
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
        ChrRecord *c = S.glass[i];
        if (!alive(c) || !S.glassArr[i]) continue;
        if (c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS || c->actiontype == ACT_ATTACKWALK)
            c->actiontype = ACT_STAND;
        if (c->model) setsubroty(c->model, portArkFacendGlassYaw());
        pinModel(c);
    }
}

void portArkFacendReset(void)
{
    memset(&S, 0, sizeof S);
    memset(&s_doorF, 0, sizeof s_doorF);
    memset(s_exit, 0, sizeof s_exit);
    memset(&s_fall, 0, sizeof s_fall);
    S.breakTicks = -1;
}

void portArkFacendReleaseDoor(void)
{
    S.holdDoor = 0;
}

/* ---- finale package 2 (port_ark_fin_p2.c): the film flow owns the seal. Set at ark_finale (cleared with S on
 * every level load). The legacy door watch, the Fate gallery (the two soldiers of pad 132 / door 104, ai_24/25)
 * and the alarm hold stand down; the seal itself and the beat cue reuse this module's helpers. */
void portArkFacendP2Own(s32 on)
{
    S.p2own = on ? 1 : 0;
    printf(FE ": package 2 %s the seal (legacy door watch / gallery wave / alarm hold %s)\n", on ? "owns" : "released", on ? "off" : "on");
}
s32 portArkFacendP2KeepOpen(void)
{
    extern s32 g_GlobalTimer;
    DoorRecord *d = decoderDoor();
    if (!d || S.phase >= PORT_ARK_FE_SEALED) return 0;
    /* GM-28 #7 (Rudi t980u: the door sound "100x pro Sekunde"): a door stops at its maxFrac, which can be below 0.99 -
     * then it was STATIONARY there and doorActivate(OPENING) ran again every tick, restarting the opening sound.
     * Open = at maxFrac; only a door that is shut / closing / stopped short is started again (once). */
    if (d->openPosition >= d->maxFrac - 0.01f || d->openPosition >= 0.99f) d->openedTime = (u32)g_GlobalTimer;
    else if (d->openstate != DOORSTATE_OPENING) { doorActivate(d, DOORSTATE_OPENING); S.keepOpenActs++; if (S.keepOpenActs <= 8) printf(FE ": keep-open: decoder door (re)started at %.2f of %.2f (#%d)\n", d->openPosition, d->maxFrac, S.keepOpenActs); }
    return 1;
}
/* GM-17: is o the decoder door (or a door linked to it)? The decoder hook in gunfire.c asks before it seats it */
s32 portArkFacendIsDecoderDoor(ObjectRecord *o)
{
    DoorRecord *d = decoderDoor(), *s;
    s32 n = 0;
    if (!d || !o) return 0;
    s = d;
    do { if ((ObjectRecord *)s == o) return 1; s = s->linkedDoor; } while (s && s != d && ++n < 8);
    return 0;
}
static s32 s_holdShutT = -100, s_holdBlocked;   /* GM-28 #7 */
/* GM-17: the dialogue before the seal runs with the door shut but not yet locked: Bond reopening it is undone
 * (stock speed, no lock bit). Returns 1 while the door is fully shut. */
s32 portArkFacendP2HoldShut(void)
{
    DoorRecord *d = decoderDoor();
    static f32 lastPos = -1.0f; static s32 stall, said, lastT;
    if (!d || S.phase >= PORT_ARK_FE_SEALED) return 0;
    s_holdShutT = S.absT;   /* GM-28 #7: open requests are refused while this runs (portArkDoorActivated) */
    /* GM-25 diagnostic: the close stalls (something in the door's way) - who stands near it (rare, ~1 in 60 legs) */
    if (S.absT != lastT) {
        if (S.absT - lastT > 30) { stall = 0; said = 0; }
        lastT = S.absT;
        if (d->openPosition > 0.001f && lastPos >= 0.0f && d->openPosition >= lastPos - 0.0001f) stall++; else stall = 0;
        lastPos = d->openPosition;
        if (stall == 20 && said++ < 3) {
            f32 s = sc(), dx = d->prop->pos.x / s, dz = d->prop->pos.z / s;
            ChrRecord *a = facend_role_chr(FACEND_ROLE_ALEC);
            PropRecord *b = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
            printf(FE ": tick %d GM-25: the decoder door's close stalls at %.3f (state %d) - Bond %.1f, Alec %.1f (act %d) from the door at %.1f %.1f\n",
                   S.absT, d->openPosition, d->openstate, b ? sqrtf((b->pos.x / s - dx) * (b->pos.x / s - dx) + (b->pos.z / s - dz) * (b->pos.z / s - dz)) : -1.0f,
                   a && a->prop ? sqrtf((a->prop->pos.x / s - dx) * (a->prop->pos.x / s - dx) + (a->prop->pos.z / s - dz) * (a->prop->pos.z / s - dz)) : -1.0f, a ? a->actiontype : -1, dx, dz);
        }
    }
    if (d->openstate == DOORSTATE_OPENING || (d->openstate != DOORSTATE_CLOSING && d->openPosition > 0.001f)) doorActivate(d, DOORSTATE_CLOSING);
    return d->openPosition <= 0.001f;
}
/* t867u: both inside - the door only closes (not locked); the seal comes when Alec plugs the decoder in */
s32 portArkFacendP2CloseDoor(const char *why)
{
    DoorRecord *d = decoderDoor();
    if (!d || S.phase >= PORT_ARK_FE_SEALED) return 0;
    if (d->openstate == DOORSTATE_OPENING || (d->openstate != DOORSTATE_CLOSING && d->openPosition > 0.001f)) doorActivate(d, DOORSTATE_CLOSING);
    printf(FE ": tick %d package 2: the decoder door closes, not locked yet (%s)\n", S.absT, why ? why : "");
    return 1;
}
s32 portArkFacendP2Seal(const char *why)
{
    DoorRecord *d = decoderDoor();
    if (!d) { printf(FE ": package 2 seal (%s): no decoder door record\n", why ? why : ""); return 0; }
    if (S.phase >= PORT_ARK_FE_SEALED) return 1;
    seal(d);   /* close + lock (0x80, guards cannot use it), SEALED, stock ai_41 spawns held, "Sealing Bottling Room" */
    printf(FE ": tick %d package 2 seal (%s)\n", S.absT, why ? why : "");
    return 1;
}
/* ---- finale package 3 (port_ark_fin_p3.c): the film flow drives the glass phase. The squad march, Ourumov's "Fire!",
 * the volley and the timed break are this module's v0.3.3 machinery; package 3 owns Alec (cover, KF7 bursts), the
 * persistent holes, the jump and the handoff. Cleared with S on every level load. */
/* GM-18 (5.7, Rudi t884u): the squad's march from the lab pads takes ~21 s; started at package 3 it left dead air
 * after the room-65 kills. Package 2 pre-stages it the moment Alec plugs the decoder in (the alarm): the twelve and
 * Ourumov march into glass room 62 behind the bulletproof panes while Alec sprints, fights and takes cover, and
 * "Fire!" is held until package 3 releases it (portArkFacendP3Release). */
s32 portArkFacendP3Prestage(const char *why)
{
    if (S.phase >= PORT_ARK_FE_GLASS || S.phase < PORT_ARK_FE_SEALED) return 0;
    S.p3own = 1;
    S.fireHold = 1;
    S.prestaged = 1;
    S.phase = PORT_ARK_FE_GLASS;
    fillGlass();
    armPanes();
    printf(FE ": tick %d glass squad pre-staged (%s): marching in from the lab pads, Fire! held for package 3\n", S.absT, why ? why : "");
    return 1;
}
void portArkFacendP3Release(const char *why)
{
    if (!S.fireHold) return;
    S.fireHold = 0;
    printf(FE ": tick %d Fire! hold released (%s, march %d ticks, faceHold %d)\n", S.absT, why ? why : "", S.marchT, S.faceHold);
}
s32 portArkFacendP3Prestaged(void) { return S.prestaged; }
s32 portArkFacendP3FireHeld(void) { return S.fireHold; }
s32 portArkFacendP3Begin(const char *why)
{
    if (S.phase >= PORT_ARK_FE_GLASS) { S.p3own = 1; return 0; }
    S.p3own = 1;
    S.phase = PORT_ARK_FE_GLASS;
    fillGlass();
    armPanes();
    printf(FE ": tick %d package 3 starts the glass squad (%s): spawning on the lab pads, Fire waits until they arrive\n", S.absT, why ? why : "");
    return 1;
}
void portArkFacendP3ForceBreak(const char *why)
{
    s32 k;
    if (S.phase != PORT_ARK_FE_GLASS || S.broken) return;
    for (k = 0; k < 3; k++) if (!S.pane[k]) { armPanes(); break; }
    printf(FE ": tick %d package 3 breaks the glass now (%s)\n", S.absT, why ? why : "");
    breakPanes();
}
ObjectRecord *portArkFacendPaneObj(s32 k) { return (k >= 0 && k < 3) ? S.pane[k] : NULL; }
ChrRecord *portArkFacendGlassChr(s32 i) { return (i >= 0 && i < PORT_ARK_FE_N_GLASS) ? S.glass[i] : NULL; }
s32 portArkFacendGlassArr(s32 i) { return (i >= 0 && i < PORT_ARK_FE_N_GLASS) ? S.glassArr[i] : 0; }
s32 portArkFacendFireOn(void) { return S.fireOn; }
s32 portArkFacendGlassLayout(f32 *px, f32 *pz, f32 *ix, f32 *iz, f32 *y, s32 *room)
{
    if (!S.glassPlan) return 0;
    if (px) *px = s_layPx;
    if (pz) *pz = s_layPz;
    if (ix) *ix = s_layIx;
    if (iz) *iz = s_layIz;
    if (y) *y = s_layY;
    if (room) *room = s_layRoom;
    return 1;
}
s32 portArkFacendAlecVolley(s32 *shots, s32 *hits) { if (shots) *shots = S.alecShots; if (hits) *hits = S.alecHits; return S.p3own; }

void portArkFacendP2Alarm(const char *why)
{
    S.p2alarm = 1;
    S.alarmOff = 1;
    alarmActivate();
    printf(FE ": tick %d package 2: alarm on + beat cue (%s)\n", S.absT, why ? why : "");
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
    if (s_fall.c && !s_fall.done) s_fall.t += dt;
    bitCheck();
    advanceExits(dt);
    snapLevel();
    if (S.phase >= PORT_ARK_FE_SEALED) noteAlecDialog();
    d = decoderDoor();
    if (S.holdDoor && S.phase >= PORT_ARK_FE_SEALED) forceShut(d);
    if (S.phase == PORT_ARK_FE_IDLE && !S.p2own) watchDoor();   /* package 2 seals only with both inside */
    a = alec();
    if (S.phase == PORT_ARK_FE_SEALED && !S.p2own && chrHasStageFlag(NULL, PORT_ARK_FE_FATE_BIT)) {   /* package 2: no gallery wave (pad 132 / door 104) */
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
    { extern void facend_p2_stamp(void); facend_p2_stamp(); }   /* finale package 2: the stair tumble / railing fall, after the action tick */
    { extern void facend_p3_stamp(void); facend_p3_stamp(); }   /* finale package 3: the glass-jump clip drive, after the action tick */
    pinGlass();
    stampExits(); /* after the action tick, so the arc wins over root motion */
    stampRailingFall();
    holdRailingCorpse();
    if (!portArkLive() || !portArkFull()) return;
    if (chrHasStageFlag(NULL, PORT_ARK_FE_FATE_BIT)) {
        noteFate(S.phase == PORT_ARK_FE_SEALED ? "while sealed" : "after the phase tick");
        return;
    }
    if (S.phase != PORT_ARK_FE_SEALED || S.p2own) return;   /* package 2 raises the alarm itself at the seal */
    alarmDeactivate();
}

s32 portArkFacendPhase(void) { return S.phase; }
/* v0.3.3c: the bottling room's exits (shared door 57/58 to the Runway) stay shut from the seal until the glass is down */
ChrRecord *portArkFacendGalleryChr(s32 i) { return (i >= 0 && i < 2) ? S.gal[i] : NULL; }
/* v0.3.3c music (Rudi 22.11. 14:03): no Facility X until Ourumov takes Alec hostage; the dynamic beat
 * (ark_wait_loop) loops from the alarm / gallery until then. Hold = the finale owns the score. */
s32 portArkFacendMusicHold(void)
{
    return portArkLive() && portArkFull();   /* v0.3.3c: the whole finale level - Facility X only at the hostage moment */
}
/* the finale owns the score from here on: the gallery has started */
s32 portArkFacendMusicCue(void)
{
    return portArkLive() && portArkFull() && (S.phase >= PORT_ARK_FE_GALLERY || S.p2alarm);
}
/* the hostage moment: the glass-room Ourumov is on (or returned to) the stock hostage countdown ai_22 */
s32 portArkFacendHostage(void)
{
    ChrRecord *c = S.nGlass > 0 ? S.glass[0] : NULL;
    { extern s32 facend_p4_hostage_music(void); if (portArkLive() && facend_p4_hostage_music()) return 1; }   /* package 4: Ourumov has Alec */
    if (!portArkLive() || !c || !c->model || chrIsDead(c) || c->bodynum != BODY_Ourumov) return 0;
    return listId(c->ailist) == FE_AI_OURU;
}
/* package 3 is not built yet: the harness stands in for its "Ourumov grabs Alec" by putting him on ai_22 */
s32 portArkFacendTestHostage(void)
{
    ChrRecord *c = S.nGlass > 0 ? S.glass[0] : NULL;
    AIRecord *l = ailistFindById(FE_AI_OURU);
    if (!c || !c->model || chrIsDead(c) || !l) return 0;
    c->ailist = l; c->aioffset = 0; c->sleep = 0;
    printf(FE ": tick %d TEST ONLY (package 3 stand-in): Ourumov chr 0x%02x on the hostage list 0x%03x\n", S.absT, (s32)c->chrnum, FE_AI_OURU);
    return 1;
}
s32 portArkFacendHoldExits(void)
{
    /* package 3: the exits stay shut past the glass break - package 4 (the hostage moment) opens them */
    return portArkLive() && portArkFull() && S.phase >= PORT_ARK_FE_SEALED && (S.phase < PORT_ARK_FE_BROKEN || S.p3own);
}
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
s32 portArkFacendGalleryPreempted(void) { return S.galSkip; }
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
    if (!c || S.phase != PORT_ARK_FE_GLASS || S.p3own) return 0;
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
    if (which == 3) {
        /* Railing fall. Look at the landing in room 204 and stand on the
         * bottling floor so the drop sits in the middle of the frame. */
        PadRecord *door = padAt(PORT_ARK_FE_PAD_DOOR);
        if (!gal) return 0;
        lookX = gal->pos.x / s;
        lookY = gal->pos.y / s;
        lookZ = gal->pos.z / s;
        if (S.galPinOk[0] || S.galPinOk[1]) {
            lookX = lookY = lookZ = 0;
            for (i = 0; i < 2; i++) if (S.galPinOk[i]) {
                lookX += S.galPin[i].x; lookY += S.galPin[i].y; lookZ += S.galPin[i].z; saw++;
            }
            lookX = (lookX / (f32)saw) / s;
            lookY = (lookY / (f32)saw) / s;
            lookZ = (lookZ / (f32)saw) / s;
        }
        if (door) {
            /* Beside the landing, not down the stair line toward the decoder
             * door. lookY stays on the catwalk so the drop is centred. */
            dx = door->pos.x / s - lookX;
            dz = door->pos.z / s - lookZ;
            len = sqrtf(dx * dx + dz * dz);
            if (len < 1.0f) { dx = 1.0f; dz = 0.0f; len = 1.0f; }
            dx /= len; dz /= len;
            sx = lookX - dz * 100.0f + dx * 35.0f;
            sz = lookZ + dx * 100.0f + dz * 35.0f;
            if (feet) *feet = door->pos.y / s;
        } else {
            sx = lookX;
            sz = lookZ + 140.0f;
            if (feet) *feet = lookY;
        }
    } else if (which != 0) {
        ObjectRecord *pane = NULL;
        ObjectRecord *rb = S.pane[1];
        ObjectRecord *rc = S.pane[2];
        if (!gl) return 0;
        /* The left pane is black. The right clear one is whichever of 311/312
         * sits further along the rank. */
        if (rb && rb->prop && rc && rc->prop) {
            f32 sb = (rb->prop->pos.x / s) * s_layRx + (rb->prop->pos.z / s) * s_layRz;
            f32 scv = (rc->prop->pos.x / s) * s_layRx + (rc->prop->pos.z / s) * s_layRz;
            pane = (scv >= sb) ? rc : rb;
        } else if (rc && rc->prop) pane = rc;
        else if (rb && rb->prop) pane = rb;
        /* which 1 frames the formation through that pane. which 2 frames the panes. */
        if (which == 1 && S.glassPlan) {
            lookX = lookY = lookZ = 0;
            for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) {
                if (S.glassPos[i].x == 0.0f && S.glassPos[i].z == 0.0f) continue;
                lookX += S.glassPos[i].x; lookY += S.glassPos[i].y; lookZ += S.glassPos[i].z; saw++;
            }
            if (saw > 0) {
                lookX = (lookX / (f32)saw) / s;
                lookY = (lookY / (f32)saw) / s + 20.0f;
                lookZ = (lookZ / (f32)saw) / s;
            }
        }
        if (which != 1 || saw == 0) {
            lookX = pane ? pane->prop->pos.x / s : gl->pos.x / s;
            lookZ = pane ? pane->prop->pos.z / s : gl->pos.z / s;
            lookY = gl->pos.y / s + (which == 2 ? 35.0f : 20.0f);
        }
        if (which == 1 && pane && pane->prop) {
            /* Inside the glass room, short of the clear pane. The bottling
             * floor under the old stand point has no tile at this height. */
            f32 px = pane->prop->pos.x / s;
            f32 pz = pane->prop->pos.z / s;
            sx = lookX + (px - lookX) * 0.40f;
            sz = lookZ + (pz - lookZ) * 0.40f;
        } else {
            dx = fl ? fl->pos.x / s - lookX : -1.0f;
            dz = fl ? fl->pos.z / s - lookZ : 0.0f;
            len = sqrtf(dx * dx + dz * dz);
            if (len < 1.0f) { dx = -1.0f; dz = 0.0f; len = 1.0f; }
            dx /= len; dz /= len;
            back = 160.0f;
            sx = lookX + dx * back;
            sz = lookZ + dz * back;
        }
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
s32 portArkFacendGlassArrived(void)
{
    s32 i, n = 0;
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) if (S.glassArr[i]) n++;
    return n;
}
s32 portArkFacendGlassMaxArrive(void)
{
    s32 i, mx = 0;
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) if (S.glassArr[i] && S.glassArrT[i] > mx) mx = S.glassArrT[i];
    return mx;
}
s32 portArkFacendGlassStuck(s32 i)
{
    if (i < 0 || i >= PORT_ARK_FE_N_GLASS) return 0;
    if (!S.glass[i]) return S.fireOn;
    return !S.glassArr[i];
}
s32 portArkFacendGlassMarchDone(void) { return S.fireOn; }
s32 portArkFacendGlassFaced(void)
{
    return S.faceHold >= 15 && portArkFacendGlassArrived() >= PORT_ARK_FE_N_GLASS;
}
s32 portArkFacendGlassFacing(s32 i)
{
    ChrRecord *c;
    f32 want, got, d;
    if (i < 0 || i >= PORT_ARK_FE_N_GLASS) return 0;
    c = S.glass[i];
    if (!alive(c) || !c->model || !S.glassArr[i]) return 0;
    want = portArkFacendGlassYaw();
    got = getsubroty(c->model);
    d = got - want;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    return fabsf(d) < 0.55f;
}
s32 portArkFacendGlassAllNew(void)
{
    s32 i;
    if (S.nGlass < PORT_ARK_FE_N_GLASS) return 0;
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++)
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
    if (!S.holdStock && !S.p2own) return 0;
    ouru = (body == 7 && ailistid == FE_AI_OURU_INIT);
    /* Keep ai_24 and ai_25 (the gallery-door pair). Hold the other four. Package 2: hold the pair too. */
    sol = (body == 2 && ailistid >= (S.p2own ? FE_AI_SOL0 : FE_AI_SOL2) && ailistid <= FE_AI_SOL5);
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
s32 portArkFacendKeepOpenActs(void) { return S.keepOpenActs; }   /* GM-28 #7 test */
/* GM-28 #7: propobj.c doorActivate - every OPENING start of a door in Arkhangelsk; the most starts of one door within
 * one second (60 ticks) are kept for the test (a stuck-sounding door restarts every tick) */
static struct { DoorRecord *d; s32 t0, n; } s_dact[8];
static s32 s_dactMax, s_dactWarn, s_dactOther;
s32 portArkDoorActivated(DoorRecord *door, s32 state)
{
    extern s32 g_GlobalTimer;
    s32 i, k = -1;
    if (!door || state != DOORSTATE_OPENING || !portArkLive()) return 0;
    /* GM-28 #7: while the dialogue holds the decoder door shut (portArkFacendP2HoldShut ran this tick or the last),
     * an open request (Alec / a guard / Bond's use) is refused here - it used to start the door and its sound,
     * and the hold closed it again on the next tick, over and over */
    if (S.absT >= s_holdShutT && S.absT - s_holdShutT <= 2 && S.phase < PORT_ARK_FE_SEALED) {
        DoorRecord *d = decoderDoor(), *l = d; s32 n = 0, mine = 0;
        while (l && n++ < 8) { if (l == door) { mine = 1; break; } l = l->linkedDoor; if (l == d) break; }
        if (mine) { if (s_holdBlocked++ < 4) printf(FE ": tick %d GM-28: an open request on the held-shut decoder door refused (#%d)\n", S.absT, s_holdBlocked); return 1; }
    }
    if (door->openstate != DOORSTATE_STATIONARY && door->openstate != DOORSTATE_WAITING) return 0;   /* opening / closing: doorSetOpenState plays no new start sound (only a start from rest does) */
    for (i = 0; i < 8; i++) if (s_dact[i].d == door) { k = i; break; }
    if (k < 0) { k = (s32)((u32)g_GlobalTimer % 8u); s_dact[k].d = door; s_dact[k].t0 = g_GlobalTimer; s_dact[k].n = 0; }
    if (g_GlobalTimer - s_dact[k].t0 > 60 || g_GlobalTimer < s_dact[k].t0) { s_dact[k].t0 = g_GlobalTimer; s_dact[k].n = 0; }
    s_dact[k].n++;
    if (door == decoderDoor()) { static s32 said; if (said++ < 3) printf(FE ": decoder door start #%d: at %.2f, maxFrac %.2f, state %d\n", said, door->openPosition, door->maxFrac, (s32)door->openstate); }
    {   /* GM-28 #7 (t1007u: finale-only suite): the test judges the finale's doors (finale corridor + bottling hall, rooms 59-70,
         * and the decoder door); a door elsewhere in the Facility bouncing on a guard the NPC layer parks in its frame is
         * logged for the NPC bot, not counted here */
        s32 rm = (door->prop && door->prop->stan) ? (s32)door->prop->stan->room : -1;
        s32 fin = door == decoderDoor() || rm < 0 || (rm >= 136 + 59 && rm <= 136 + 70);
        if (fin) { if (s_dact[k].n > s_dactMax) s_dactMax = s_dact[k].n; }
        else if (s_dact[k].n > s_dactOther) { s_dactOther = s_dact[k].n; if (s_dactOther == 4) printf(FE ": GM-28 #7: a door outside the finale (room %d) restarted %d times within 1 s - NPC layer (not the finale test)\n", rm, s_dactOther); }
    }
    if (s_dact[k].n == 4 && s_dactWarn++ < 6) printf(FE ": WARNING: door %p restarted %d times within 1 s (%s) at raw %.0f %.0f %.0f, phase %d\n", (void *)door, s_dact[k].n, door == decoderDoor() ? "the decoder door" : "a door", door->prop ? door->prop->pos.x : 0.0f, door->prop ? door->prop->pos.y : 0.0f, door->prop ? door->prop->pos.z : 0.0f, (s32)S.phase);
    return 0;
}
s32 portArkDoorHoldBlocked(void) { return s_holdBlocked; }
s32 portArkDoorRestartMax(void) { return s_dactMax; }
void portArkDoorRestartReset(void) { s_dactMax = 0; s_dactOther = 0; s_dactWarn = 0; s_holdBlocked = 0; s_holdShutT = -100; memset(s_dact, 0, sizeof s_dact); }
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
    {   /* v0.3.3: the real door: centre, its floor, the normal into the bottling room */
        f32 cx, fy, cz, nx, nz;
        if (doorFrame(&cx, &fy, &cz, &nx, &nz)) {
            if (x) *x = cx;
            if (y) *y = fy;
            if (z) *z = cz;
            if (lx) *lx = nx;
            if (lz) *lz = nz;
            return 1;
        }
    }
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

/* ------------------------------------------------------------------ v0.3.3 the volley at the glass
 * chraction.c chrlvFireWeaponRelated, after the stock line test: a round of a glass-squad soldier while the
 * volley runs. Every round is the soldier's own (stock fire anim, flash, sound, firing rate): its line goes to
 * a jittered point on one of the three panes (rotating per round), the nearest pane box on that line is the hit
 * (walls in between keep the stock end), and the hit does what a player round does on bulletproof glass
 * (propobj.c objHit): the glass-hit sound and a glass bullet-hole decal on the pane (explosionCreateBulletImpact
 * in the pane's model space), the spark, and the stock damage (chrobjMaybeDetonateObjectIfFlags via
 * stanSavedColl_posData). The line ignores chrs: the squad shoots past each other; Bond and Alec are behind
 * the glass (TARGET_PAD never runs the Bond-hit roll). 1 = the round was set here. */
extern s32 portCav15ObjRay(const coord3d *a, const coord3d *d, f32 len, ObjectRecord *obj, f32 *tin);
extern s32 portCav15BgRay(const coord3d *from, const coord3d *dir, f32 len, f32 *dist, s32 *room);
extern struct ModelRoData_BoundingBoxRecord *chrobjGetBboxFromObjectRecord(ObjectRecord *obj);
extern void explosionCreateBulletImpact(struct coord3d *pos, struct coord3d *arg1, s16 impact_type, s16 room, PropRecord *prop, s8 model_render_pos_index, s8 room_clear_flag);
extern void sub_GAME_7F064720(coord3d *pos);
extern PropRecord *stanSavedColl_posData;
#include "random.h"

/* pane matrix: world_r = sum_c m[c][r] * local_c + pos_r; inverse rows I / det */
static s32 paneBasis(ObjectRecord *o, f32 A[3][3], f32 I[3][3], f32 *det, f32 mn[3], f32 mx[3])
{
    struct ModelRoData_BoundingBoxRecord *bb;
    s32 r, c;
    if (!o || !o->model || !(bb = chrobjGetBboxFromObjectRecord(o))) return 0;
    for (r = 0; r < 3; r++) for (c = 0; c < 3; c++) A[r][c] = o->mtx.m[c][r];
    I[0][0] = A[1][1] * A[2][2] - A[1][2] * A[2][1]; I[0][1] = A[0][2] * A[2][1] - A[0][1] * A[2][2]; I[0][2] = A[0][1] * A[1][2] - A[0][2] * A[1][1];
    I[1][0] = A[1][2] * A[2][0] - A[1][0] * A[2][2]; I[1][1] = A[0][0] * A[2][2] - A[0][2] * A[2][0]; I[1][2] = A[0][2] * A[1][0] - A[0][0] * A[1][2];
    I[2][0] = A[1][0] * A[2][1] - A[1][1] * A[2][0]; I[2][1] = A[0][1] * A[2][0] - A[0][0] * A[2][1]; I[2][2] = A[0][0] * A[1][1] - A[0][1] * A[1][0];
    *det = A[0][0] * I[0][0] + A[0][1] * I[1][0] + A[0][2] * I[2][0];
    if (!(*det > 1e-12f || *det < -1e-12f)) return 0;
    mn[0] = bb->Bounds.xmin; mx[0] = bb->Bounds.xmax; mn[1] = bb->Bounds.ymin; mx[1] = bb->Bounds.ymax;
    mn[2] = bb->Bounds.zmin; mx[2] = bb->Bounds.zmax;
    for (r = 0; r < 3; r++) if (mn[r] > mx[r]) { f32 t = mn[r]; mn[r] = mx[r]; mx[r] = t; }
    return 1;
}
static s32 thinAxis(const f32 A[3][3], const f32 mn[3], const f32 mx[3])
{   /* the axis with the smallest world extent */
    s32 r, best = 0; f32 bw = 1e30f;
    for (r = 0; r < 3; r++) {
        f32 l = sqrtf(A[0][r] * A[0][r] + A[1][r] * A[1][r] + A[2][r] * A[2][r]) * (mx[r] - mn[r]);
        if (l < bw) { bw = l; best = r; }
    }
    return best;
}
static f32 frand(void) { return (f32)(randomGetNext() % 10001u) / 10000.0f; }   /* 0..1 */

/* a pane the volley shoots: intact and in the glass room's wall toward the bottling room (the window into
 * the corridor behind the squad, room 197, is left to break with the others) */
static s32 paneLive(s32 k)
{
    ObjectRecord *o = (k >= 0 && k < 3) ? S.pane[k] : NULL;
    if (!o || !o->prop || (o->state & PROPSTATE_DESTROYED)) return 0;
    return !o->prop->stan || (s32)o->prop->stan->room == s_layRoom;
}

s32 portArkFacendSquadShot(ChrRecord *self, coord3d *from, coord3d *dir, coord3d *end, StandTile **endstan, s32 item)
{
    s32 i, k, n, best = -1, thin, a0, a1, bgRoom = 0;
    f32 A[3][3], I[3][3], det, mn[3], mx[3], loc[3], tin, bt = 1e30f, len, bgd;
    coord3d aim, d, hit, lp, ln;
    ObjectRecord *o;
    s32 alecK = -1;
    (void)item;
    if (!self || !from || !dir || !end || !S.fireOn || S.broken) return 0;
    for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) if (S.glass[i] == self) break;
    if (i >= PORT_ARK_FE_N_GLASS) {   /* package 3: Alec's KF7 bursts from the tank hall land on the panes like the squad's */
        extern s32 facend_p3_alec_pane(ChrRecord *self);
        if (!S.p3own || (alecK = facend_p3_alec_pane(self)) < 0 || alecK > 2) return 0;
        i = -1;
    }
    if (i >= 0) S.shotN[i]++; else S.alecShots++;
    /* the pane for this round: his own pane two rounds in three, the others in turn */
    /* his own pane every other round, the other two in turn; once the panes are armed (15 s) the rounds
     * spread over the panes still standing so each takes its breaking round within a few ticks */
    k = -1;
    for (n = 0; n < 3; n++) {
        s32 c;
        if (i < 0) c = n == 0 ? alecK : n == 1 ? (alecK == 1 ? 2 : 1) : 0;   /* Alec: his pane, the other big pane, the corridor window */
        else {
            c = S.armBreak ? (s32)(randomGetNext() % 3u)
              : (S.shotN[i] & 1) ? S.paneTurn[i] : (S.paneTurn[i] + 1 + ((S.shotN[i] >> 1) & 1)) % 3;
            c = (c + n) % 3;
        }
        if (paneLive(c)) { k = c; break; }
    }
    if (k < 0 || !paneBasis(S.pane[k], A, I, &det, mn, mx)) { S.missNone++; return 0; }
    o = S.pane[k];
    thin = thinAxis(A, mn, mx);
    a0 = (thin + 1) % 3; a1 = (thin + 2) % 3;
    loc[thin] = 0.5f * (mn[thin] + mx[thin]);
    loc[a0] = mn[a0] + (mx[a0] - mn[a0]) * (0.075f + 0.85f * frand());
    loc[a1] = mn[a1] + (mx[a1] - mn[a1]) * (0.075f + 0.85f * frand());
    aim.x = A[0][0] * loc[0] + A[0][1] * loc[1] + A[0][2] * loc[2] + o->runtime_pos.x;
    aim.y = A[1][0] * loc[0] + A[1][1] * loc[1] + A[1][2] * loc[2] + o->runtime_pos.y;
    aim.z = A[2][0] * loc[0] + A[2][1] * loc[1] + A[2][2] * loc[2] + o->runtime_pos.z;
    d.x = aim.x - from->x; d.y = aim.y - from->y; d.z = aim.z - from->z;
    len = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
    if (len < 1.0f) { S.missNone++; return 0; }
    d.x /= len; d.y /= len; d.z /= len;
    *dir = d;
    /* nearest intact pane on the line (a round for pane 2 can meet pane 1 first) */
    for (n = 0; n < 3; n++) {
        ObjectRecord *q = S.pane[n];
        if (!paneLive(n)) continue;
        if (portCav15ObjRay(from, &d, len * 1.5f + 100.0f, q, &tin) == 1 && tin < bt) { bt = tin; best = n; }
    }
    if (best < 0) {   /* the box test missed (edge): the stock end along the new line */
        S.missNone++;
        end->x = from->x + d.x * len; end->y = from->y + d.y * len; end->z = from->z + d.z * len;
        return 1;
    }
    if (portCav15BgRay(from, &d, bt, &bgd, &bgRoom) && bgRoom > 0 && bgd < bt - 1.0f) {
        /* a wall / bench edge first: the round ends there like any other */
        S.missBg++;
        end->x = from->x + d.x * (bgd - 26.0f); end->y = from->y + d.y * (bgd - 26.0f); end->z = from->z + d.z * (bgd - 26.0f);
        stanSavedColl_posData = NULL;
        return 1;
    }
    o = S.pane[best];
    if (!paneBasis(o, A, I, &det, mn, mx)) return 0;
    thin = thinAxis(A, mn, mx);
    hit.x = from->x + d.x * bt; hit.y = from->y + d.y * bt; hit.z = from->z + d.z * bt;
    {   /* hit and normal in the pane's model space (node 0, as objHit's render_pos index) */
        f32 w[3] = { hit.x - o->runtime_pos.x, hit.y - o->runtime_pos.y, hit.z - o->runtime_pos.z };
        f32 v[3] = { d.x, d.y, d.z }, l[3], ld[3]; s32 r;
        for (r = 0; r < 3; r++) {
            l[r] = (I[r][0] * w[0] + I[r][1] * w[1] + I[r][2] * w[2]) / det;
            ld[r] = (I[r][0] * v[0] + I[r][1] * v[1] + I[r][2] * v[2]) / det;
        }
        lp.x = l[0]; lp.y = l[1]; lp.z = l[2];
        ln.x = ln.y = ln.z = 0.0f;
        ln.f[thin] = ld[thin] > 0 ? -1.0f : 1.0f;   /* the face toward the shooter */
    }
    explosionCreateBulletImpact(&lp, &ln, (s16)(0x11 + randomGetNext() % 3), 1, o->prop, 0, 0);
    sub_GAME_7F064720(&o->prop->pos);
    S.decals++;
    if (i >= 0) S.hitN[i]++; else S.alecHits++;
    S.paneHit[best]++;
    if (S.armBreak && !S.paneByShot[best]) S.paneByShot[best] = 1;
    end->x = hit.x - 26.0f * d.x; end->y = hit.y - 26.0f * d.y; end->z = hit.z - 26.0f * d.z;
    if (endstan && self->prop) *endstan = self->prop->stan;
    stanSavedColl_posData = o->prop;
    return 1;
}

/* arkcheck: the volley counters */
s32 portArkFacendVolley(s32 *shots, s32 *hits, s32 *paneHit, s32 *paneBrk, s32 *paneByShot, s32 *decals, s32 *missBg, s32 *safety)
{
    s32 i;
    for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) { if (shots) shots[i] = S.shotN[i]; if (hits) hits[i] = S.hitN[i]; }
    for (i = 0; i < 3; i++) { if (paneHit) paneHit[i] = S.paneHit[i]; if (paneBrk) paneBrk[i] = S.paneBrkT[i]; if (paneByShot) paneByShot[i] = S.paneByShot[i]; }
    if (decals) *decals = S.decals;
    if (missBg) *missBg = S.missBg;
    if (safety) *safety = S.safetyN;
    return S.fireOn;
}

/* ------------------------------------------------------------------ v0.3.3 ark_finale / --ark-spawn-finale
 * The state of a player who has come through the Facility to the bottling-room door: the objectives before it
 * done the stock way (their own conditions satisfied: the Dam bungee, the lab area entered, Dr. Doak contacted -
 * his stage flag set and the door decoder he hands over collected from wherever it is), the decoder drawn.
 * Everything after the door (seal, Fate., the wave, the glass squad, the mine) then runs as in play.
 * The objectives are found by their stock conditions, not by text, and only these three are touched. */
extern struct objective_entry *objective_ptrs[OBJECTIVES_MAX];
extern TICKOP propPickupByPlayer(PropRecord *prop, bool showstring);
extern void propExecuteTickOperation(PropRecord *prop, TICKOP op);
extern s32 currentPlayerEquipWeaponWrapper(GUNHAND hand, s32 next_weapon);
extern s32 bondinvHasPropInInv(PropRecord *prop);
static s32 s_finaleObj[3] = { 3, 4, 5 };   /* Dam bungee, Facility lab area, double agent (the 13-entry list) */
s32 portArkFacendFinaleStateEx(const char *why, s32 faceDoor);
s32 portArkFacendFinaleState(const char *why) { return portArkFacendFinaleStateEx(why, 1); }
/* faceDoor 0 (phase 0.4 ark_finale, room 59): the same objectives / decoder, Bond keeps the facing of his spawn */
s32 portArkFacendFinaleStateEx(const char *why, s32 faceDoor)
{
    s32 j, gave = 0, flags = 0, rooms = 0, done = 0;
    for (j = 0; j < 3; j++) {
        s32 n = s_finaleObj[j];
        MissionObjectiveRecord *o;
        if (n >= objectiveGetCount() || !objective_ptrs[n]) { printf(FE ": %s: objective %d not registered\n", why, n); continue; }
        for (o = (MissionObjectiveRecord *)&objective_ptrs[n]->id; o->type != PROPDEF_OBJECTIVE_END;
             o = (MissionObjectiveRecord *)(sizepropdef((PropDefHeaderRecord *)o) + (PropDefHeaderRecord *)o)) {
            switch (o->type) {
            case PROPDEF_OBJECTIVE_COMPLETE_CONDITION:
                chrSetStageFlags(NULL, o->ObjRefID); flags++;
                printf(FE ": %s: objective %d stage flag %08x set\n", why, n, (u32)o->ObjRefID);
                break;
            case PROPDEF_OBJECTIVE_ENTER_ROOM:
                o->TextID = 1; rooms++;
                printf(FE ": %s: objective %d room %d entered\n", why, n, (s32)o->ObjRefID);
                break;
            case PROPDEF_OBJECTIVE_COLLECT_OBJECT: {
                ObjectRecord *ob = objFindByTagId(o->ObjRefID);
                if (ob && ob->prop && !bondinvHasPropInInv(ob->prop)) {
                    if (ob->prop->parent) objDetach(ob->prop);
                    propExecuteTickOperation(ob->prop, propPickupByPlayer(ob->prop, FALSE));
                    gave++;
                }
                printf(FE ": %s: objective %d collect tag %d: %s\n", why, n, (s32)o->ObjRefID,
                       ob && ob->prop && bondinvHasPropInInv(ob->prop) ? "in Bond's inventory" : "NOT collected");
                break; }
            default:
                printf(FE ": %s: objective %d condition type %d ref %d left as it is\n", why, n, (s32)o->type, (s32)o->ObjRefID);
                break;
            }
        }
        done += get_status_of_objective(n) == OBJECTIVESTATUS_COMPLETE;
    }
    if (!bondinvItemAvailable(ITEM_DOORDECODER)) { bondinvAddInvItem(ITEM_DOORDECODER); gave++; }
    currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_DOORDECODER);
    {   /* face the decoder door itself (its prop, not the pad), level, so the decoder can be used on it at once */
        DoorRecord *d = faceDoor ? decoderDoor() : NULL;
        if (d && d->prop && g_CurrentPlayer && g_CurrentPlayer->prop) {
            f32 dx = d->prop->pos.x - g_CurrentPlayer->prop->pos.x, dz = d->prop->pos.z - g_CurrentPlayer->prop->pos.z, y;
            if (dx * dx + dz * dz > 1e-6f) {
                y = 360.0f - atan2f(dx, dz) * 360.0f / 6.2831855f;
                while (y >= 360.0f) y -= 360.0f;
                while (y < 0.0f) y += 360.0f;
                g_CurrentPlayer->vv_theta = y;
                g_CurrentPlayer->vv_verta = 0.0f;
                printf(FE ": %s: facing the decoder door (theta %.1f, %.1f auth)\n", why, y, sqrtf(dx * dx + dz * dz) / sc());
                {   PadRecord *pd = padAt(PORT_ARK_FE_PAD_DOOR), *al = padAt(PORT_ARK_FE_PAD_ALEC); f32 q = sc();
                    printf(FE ": %s: geometry: door prop %.1f %.1f %.1f room %d, pad %.1f %.1f %.1f look %.2f %.2f, Alec pad %.1f %.1f %.1f, Bond %.1f %.1f %.1f room %d\n", why,
                           d->prop->pos.x / q, d->prop->pos.y / q, d->prop->pos.z / q, d->prop->stan ? (s32)d->prop->stan->room : -1,
                           pd ? pd->pos.x / q : 0, pd ? pd->pos.y / q : 0, pd ? pd->pos.z / q : 0, pd ? pd->look.x : 0, pd ? pd->look.z : 0,
                           al ? al->pos.x / q : 0, al ? al->pos.y / q : 0, al ? al->pos.z / q : 0,
                           g_CurrentPlayer->prop->pos.x / q, g_CurrentPlayer->field_70 / q, g_CurrentPlayer->prop->pos.z / q,
                           g_CurrentPlayer->prop->stan ? (s32)g_CurrentPlayer->prop->stan->room : -1);
                    }
            }
        }
    }
    printf(FE ": %s: finale state: %d/3 objectives complete (%d flags, %d rooms, %d items), door decoder %s, drawn\n",
           why, done, flags, rooms, gave, bondinvItemAvailable(ITEM_DOORDECODER) ? "in the inventory" : "MISSING");
    return done;
}
/* arkcheck: how far open the decoder door is (0 shut .. 1 open) */
f32 portArkFacendDoorOpenPos(void)
{
    DoorRecord *d = decoderDoor();
    return d ? d->openPosition : -1.0f;
}
/* v0.3.3 probe: the real decoder door (the tag door ai_48 opens): its box centre, the horizontal normal of its
 * thin axis (pointing toward Alec's pad), half width, and the floor on each side 24 auth out. Auth units. */
s32 portArkFacendRealDoor(f32 *cx, f32 *cy, f32 *cz, f32 *nx, f32 *nz, f32 *halfW, f32 *floorIn, f32 *floorOut, s32 *roomIn, s32 *roomOut)
{
    DoorRecord *d = decoderDoor();
    ObjectRecord *o = (ObjectRecord *)d;
    PadRecord *al = padAt(PORT_ARK_FE_PAD_ALEC);
    f32 A[3][3], I[3][3], det, mn[3], mx[3], c[3], w[3], q = sc(), n0, n2, l, best = 0;
    s32 thin, r, wide = 0;
    if (!d || !d->prop || !paneBasis(o, A, I, &det, mn, mx)) return 0;
    for (r = 0; r < 3; r++) c[r] = 0.5f * (mn[r] + mx[r]);
    for (r = 0; r < 3; r++) w[r] = A[r][0] * c[0] + A[r][1] * c[1] + A[r][2] * c[2];
    w[0] += o->runtime_pos.x; w[1] += o->runtime_pos.y; w[2] += o->runtime_pos.z;
    thin = thinAxis(A, mn, mx);
    n0 = A[0][thin]; n2 = A[2][thin]; l = sqrtf(n0 * n0 + n2 * n2);
    if (l < 1e-6f) return 0;
    n0 /= l; n2 /= l;
    if (al && ((al->pos.x - w[0]) * n0 + (al->pos.z - w[2]) * n2) < 0) { n0 = -n0; n2 = -n2; }
    for (r = 0; r < 3; r++) if (r != thin) {
        f32 e = sqrtf(A[0][r] * A[0][r] + A[2][r] * A[2][r]) * (mx[r] - mn[r]);
        if (e > best) { best = e; wide = r; }
    }
    (void)wide;
    if (cx) *cx = w[0] / q;
    if (cy) *cy = w[1] / q;
    if (cz) *cz = w[2] / q;
    if (nx) *nx = n0;
    if (nz) *nz = n2;
    if (halfW) *halfW = 0.5f * best / q;
    if (floorIn) { f32 f = 0; s32 rm = -1; floorNear(w[0] / q + n0 * 24.0f, w[2] / q + n2 * 24.0f, w[1] / q, &f, &rm); *floorIn = f; if (roomIn) *roomIn = rm; }
    if (floorOut) { f32 f = 0; s32 rm = -1; floorNear(w[0] / q - n0 * 24.0f, w[2] / q - n2 * 24.0f, w[1] / q, &f, &rm); *floorOut = f; if (roomOut) *roomOut = rm; }
    return 1;
}
s32 portArkFacendPaneShootable(s32 k) { return k >= 0 && k < 3 && S.pane[k] && S.pane[k]->prop && (!S.pane[k]->prop->stan || (s32)S.pane[k]->prop->stan->room == s_layRoom); }

/* ---- finale package 4 (port_ark_fin_p4.c) ---- */
/* a storm soldier (or Ourumov) for package 4: spawned on a free lab pad (rooms 56 / 57, out of sight) with the
 * sleep list and a KF7 Soviet; package 4 moves him to the rooms behind the decoder door at once */
ChrRecord *portArkFacendSpawnSoldier(s32 body, s32 chrnum)
{
    static s32 rot;
    s32 k, pad;
    ChrRecord *c;
    for (k = 0; k < FE_N_LAB; k++) {
        pad = kLabPad[(rot + k) % FE_N_LAB];
        if (!padFree(pad)) continue;
        rot = (rot + k + 1) % FE_N_LAB;
        c = spawnBody(body, chrnum, pad, kAiSleep);
        if (!c) return NULL;
        arm(c, PROP_CHRKALASH, ITEM_AK47);
        c->alertness = 255;
        return c;
    }
    return NULL;
}
/* the decoder door is blown out of its frame: the seal hold ends, the lock bit goes, the door stands open for good
 * (the stock instant open of AI_DoorOpenInstant: portal on, bbox, no swing). first = 0 only puts it back open if
 * anything moved it (Bond cannot close a door that is not there any more). Returns 1 if the door was found. */
s32 portArkFacendDoorBlown(s32 first)
{
    extern s32 g_GlobalTimer;
    DoorRecord *d = decoderDoor(), *s;
    if (!d || !d->prop) return 0;
    if (first) portArkFacendReleaseDoor();
    else if (d->openstate == DOORSTATE_STATIONARY && d->openPosition >= d->maxFrac - 0.001f) return 1;
    s = d;
    do {
        s->keyflags &= ~(u32)PORT_ARK_FE_LOCK_BIT;
        s->flags |= PROPFLAG_DOOR_KEEPOPEN;
        s->speed = 0;
        s->openPosition = s->maxFrac;
        s->openedTime = g_GlobalTimer;
        s->openstate = DOORSTATE_STATIONARY;
        doorUpdateBbox(s);
        doorActivatePortal(s);
        door7F053B10(s);
        s = s->linkedDoor;
    } while (s && s != d);
    if (first) printf(FE ": tick %d decoder door blown open (package 4): lock bit cleared, open for good\n", S.absT);
    return 1;
}
/* GM-26 (Rudi t938u): a stock Facility pad (plan pad number) in auth - the original finale's spots (pad 122 Alec,
 * pad 123 Ourumov) give the hostage distance. 1 = found */
s32 portArkFacendStockPadAuth(s32 stock, f32 *x, f32 *y, f32 *z)
{
    PadRecord *p = padAt(stock);
    f32 s = sc();
    if (!p) return 0;
    if (x) *x = p->pos.x / s;
    if (y) *y = p->pos.y / s;
    if (z) *z = p->pos.z / s;
    return 1;
}
