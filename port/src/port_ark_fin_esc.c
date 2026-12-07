/* Facility Finale GM-20 (FINALE_SPEC 5.9): the film escape - the gas-tank cart, the conveyor panel, the belt ride,
 * the runway pursuit and the bomb clock. See port_ark_fin_esc.h. Runtime only; the stock setup and the ROM are
 * untouched. Coordinates are auth units (the Facility placement of port_ark_setup.c); measured live 27.11.2026
 * (arkcheck GE_ARK_ESCPROBE): hall floor ARK_DY in room 66 for x 1530 .. 2020, z -1050 .. -1262 (holes = the tanks,
 * the platform at x 1910 .. 2010 / z -1210 .. -1262 is higher); the N-S belt surface x 1553 .. 1578 at hall + 25.3
 * (room 66), the tunnel past the mouth (z -1269) at hall + 16 (room 232, the tunnel door at z -1351), the Runway
 * rooms 215 / 216 at hall + 23.3 to z -1470, then the runway ground (room 227) at hall - 46.7. The Facility exit
 * doors 57 / 58 (x 1823 / 1848, z -1270) open into the Runway hut (rooms 214 .. 217), its doors to the runway at
 * x 1752 / 1944, z -1466. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern int strncmp(const char *, const char *, size_t);
extern float atan2f(float, float);
extern float sqrtf(float);
extern float fabsf(float);
extern float sinf(float);
extern float cosf(float);
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "snd.h"
#include "game/chr.h"
#include "game/chrai.h"
#include "game/chraction.h"
#include "game/player.h"
#include "game/bondview.h"
#include "game/propobj.h"
#include "game/stan.h"
#include "game/bg.h"
#include "game/dyn.h"
#include "game/bgroomtrans.h"
#include "game/matrixmath.h"
#include "game/image.h"
#include "game/explosion.h"
#include "game/glass.h"
#include "game/othermodemicrocode.h"
#include "port_ark_geo.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_p4.h"
#include "port_ark_fin_bomb.h"
#include "port_ark_fin_esc.h"
#include "port_ark_fin_p4geo.h"
#include "port_ark_ai.h"

extern f32 get_room_data_float2(void);
extern Mtx *dynAllocateMatrix(void);
extern s32 portArkLive(void);
extern s32 portArkFull(void);
extern s32 portArkPart(s32 room);
extern s32 getPlayerCount(void);
extern s32 lvlGetControlsLockedFlag(void);
extern u16 joyGetButtonsPressedThisFrame(s8 contpadnum, u16 mask);
extern void chrDetectRooms(ChrRecord *self);
extern void setsubroty(Model *model, f32 angle);
extern void setsuboffset(Model *model, coord3d *offset);
extern s32 plot_course_for_actor(ChrRecord *self, coord3d *arg1, StandTile *stan, SPEED speed);
extern void chrStopFiring(ChrRecord *self);
extern s32 chrGetNumFree(void);
extern ChrRecord *portArkFacendSpawnSoldier(s32 body, s32 chrnum);
extern s32 portBomb6mDetonating(void);
extern s32 facend_bomb_test_set_remain(s32 ticks);
extern s32 clock_drawn_flag;
extern ALBank *g_musicSfxBufferPtr;
extern s32 g_GlobalTimer;

extern void bondviewCallRecordDamageKills(f32 arg0, f32 rad, s32 arg2, s32 arg3);
#define FE "ark: facend: esc"
#define TPS 60
#define HALL ((f32)ARK_DY)
#define ES_FXS 8.0f
#define ES_CHR0 0x140          /* pursuer chrnums 0x140 .. 0x17f (the storm uses 0xd0 ..) */
#define ES_MAXP 16

static const char *const kOrder = "Ourumov: After him! Move! Move it!\n";

/* kneel and fire at Bond (the pursuers once they have him in range) */
#define FE_T(x) ((u16)((((u16)(x) & 0xffu) << 8) | (((u16)(x) >> 8) & 0xffu)))
static const u8 kEsSleep[] = { label(0x00) ai_sleep goto_first(0x00) ai_list_end };
static const u8 kEsFight[] = {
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

static const f32 kHutDoor[2][2] = { { 1752.3f, -1466.2f }, { 1943.8f, -1466.1f } };
static const f32 kTunnelDoor[2] = { 1577.5f, -1351.4f };

enum { PS_NONE, PS_LEG, PS_CHASE, PS_ENGAGE, PS_DEAD };
#define ES_MAXLEG 22
typedef struct { ChrRecord *c; s16 num; s32 st, src, leg, t, stuckT, lastRun, emerged, nLeg, doorK; f32 bestD, bestLeg, d0, lx[ES_MAXLEG], lz[ES_MAXLEG]; } EsPur;
/* GM-26 (Rudi t939u): the pursuers start deep in the Facility's back rooms (never at the exits / the transition) and
 * run the whole way out: the lab rooms behind the decoder door (59 / 60 east, the back of 62 west) or the bottling
 * hall's north end, down the stairs, south through the hall, out through exit doors 57 / 58 onto the runway. A spot
 * Bond can see (its room drawn this frame) is skipped. */
typedef struct { const char *name; f32 x, y, z; s32 nLeg; f32 leg[4][2]; s32 down; } EsBack;
static const EsBack kBack[] = {
    { "lab room 59 (east, deep)", 2150.0f, 1, -447.0f, 4, { { 2012.0f, -447.0f }, { 1985.0f, -447.0f }, { 1950.0f, -520.0f }, { 1905.0f, -547.0f } }, 1 },
    { "lab room 60 (east)",       2012.0f, 1, -447.0f, 3, { { 1985.0f, -447.0f }, { 1950.0f, -520.0f }, { 1905.0f, -547.0f } }, 1 },
    { "lab room 62 (west, back)", 1600.0f, 1, -470.0f, 1, { { 1848.0f, -547.0f } }, 1 },
    { "the hall's north end",     1842.0f, 0, -702.0f, 0, { { 0 } }, 0 },
};
static const f32 kHallOut[][2] = { { 1874.0f, -840.0f }, { 1860.0f, -1000.0f }, { 1850.0f, -1180.0f }, { 1836.0f, -1292.0f } };
static const f32 kExitOut[][2] = { { 1938.0f, -1323.5f }, { 1943.0f, -1385.5f }, { 1979.0f, -1440.5f }, { 1979.0f, -1545.5f } };

static struct {
    s32 absT, armedLog;
    /* the cart */
    s32 cartOn; f32 cx, cz, cx0, cz0, lbx, lbz; s32 haveLast, pushes, pushTicks, grabbed, grabs, blocked, blockT, bondOut, hint, pushLog;
    s32 coverChecks, coverBlocks, coverPass, coverFx, lastFxT;
    s32 cartDraws, btnDraws;
    s32 rollOn, rollT, rollDone, rollDoneT, rollStuckT, rollCarry, rollSteer, rollStarts, rollBy; f32 rollX0, rollMin, rollMax, rollLastD;   /* GM-25 (t920u): the B roll */
    /* the panel, the belt */
    s32 btnPressed, btnPressT, btnLocked, lastLockMsgT, useOwned, useOwnedT, beltOn, beltOnT;
    DoorRecord *tunnelDoor; s32 tunnelDoorOpen, tunnelKey0, tunnelKeySaved, tunnelLocked, tunnelDoorsOpened;
    s32 distractOn, distractT, distractN, distractEnd, orderLine;
    s32 qLog, qFullLog, forced, hopWalkT, haveMv; f32 mpx, mdx;
    s32 onBelt, hopNow, hops, rideTicks, drop, dropT, dropped; f32 rideZ0, rideZ1, dropX, dropZ0, dropZ1, dropF0, dropF1, landF; StandTile *dropTile;
    /* the runway */
    s32 runway, runwayT, runwayBy, pursuitOn, pursuitT, lastSpawnT, nextNum, spawned, liveMax, emerged, approached, engaged, slotsMin, spawnFails, chased, srcRot;
    EsPur p[ES_MAXP]; s32 nP; s32 hutOpened; s32 srcBad[8], exitHeld[2], prePursuit, seenSkips, seenLog, exitOpens, legSnaps; f32 minSpawnD;   /* GM-26 */
    /* the clock */
    s32 clockOn, clockShown, shadow, lastRemain, stalls, zero, zeroT, exploded, exitBlasts, surround, bondDead, bondDeadT, warn;
} E;

static f32 sc(void) { f32 s = get_room_data_float2(); return s > 0.0001f ? s : 1.0f; }
static s32 live(void) { return portArkLive() && portArkFull() && getPlayerCount() == 1; }
static StandTile *tileAt(f32 x, f32 yAuth, f32 z, f32 *fyWorld)
{
    coord3d q; f32 s = sc(), y = 0; StandTile *t;
    q.x = x * s; q.y = (yAuth + 40.0f) * s; q.z = z * s;
    t = stanFindTileBelowPos(&q, NULL, &y);
    if (fyWorld) *fyWorld = y;
    return t;
}
static s32 bondAuth(f32 *x, f32 *y, f32 *z)
{
    f32 s = sc();
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop) return 0;
    *x = g_CurrentPlayer->prop->pos.x / s; *y = g_CurrentPlayer->prop->pos.y / s; *z = g_CurrentPlayer->prop->pos.z / s;
    return 1;
}
static f32 bondFeet(void) { return g_CurrentPlayer ? g_CurrentPlayer->field_70 / sc() : HALL; }
static s32 bondRoom(void) { return (g_CurrentPlayer && g_CurrentPlayer->prop && g_CurrentPlayer->prop->stan) ? (s32)g_CurrentPlayer->prop->stan->room : -1; }
static s32 onRunway(void) { s32 r = bondRoom(); return r > 0 && portArkPart(r) == 3; }
/* Bond onto the floor (feet fy world) at (x, z) auth on tile t */
static void putBond(f32 x, f32 fy, f32 z, StandTile *t)
{
    f32 s = sc();
    coord3d eye;
    if (!t || !g_CurrentPlayer || !g_CurrentPlayer->prop) return;
    eye.x = x * s; eye.y = fy + g_CurrentPlayer->eyeheight; eye.z = z * s;
    change_player_pos_to_target(&g_CurrentPlayer->field_488, &eye, t);
    g_CurrentPlayer->prop->pos = eye;
    g_CurrentPlayer->prop->stan = t;
    g_CurrentPlayer->field_70 = fy;
}
/* Bond to (x, z) on the floor found from his feet + 20 down; 0 = no floor there */
static s32 moveBond(f32 x, f32 z)
{
    f32 fy = 0; StandTile *t = tileAt(x, bondFeet() - 20.0f, z, &fy);
    if (!t || fabsf(fy / sc() - bondFeet()) > 12.0f) return 0;
    putBond(x, fy, z, t);
    return 1;
}
static void authOf(ChrRecord *c, f32 *x, f32 *y, f32 *z) { f32 s = sc(); *x = c->prop->pos.x / s; *y = c->prop->pos.y / s; *z = c->prop->pos.z / s; }
static s32 dying(ChrRecord *c) { return !c || chrIsDead(c) || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD || c->actiontype == ACT_PREARGH || (c->hidden & CHRHIDDEN_REMOVE); }
static s32 liveChr(ChrRecord *c) { return facend_chr_live(c) && !dying(c); }
static void setAi(ChrRecord *c, const u8 *ai) { if (!c) return; c->ailist = (AIRecord *)ai; c->aioffset = 0; c->sleep = 0; c->chrflags |= CHRFLAG_00040000; }
static void faceXZ(ChrRecord *c, f32 x, f32 z)
{
    f32 ax, ay, az;
    if (!c || !c->model || !c->prop) return;
    authOf(c, &ax, &ay, &az);
    if ((x - ax) * (x - ax) + (z - az) * (z - az) > 1e-4f) setsubroty(c->model, atan2f(x - ax, z - az));
}
static s32 placeChr(ChrRecord *c, f32 x, f32 yAuth, f32 z)
{
    f32 fy = 0, s = sc(); StandTile *t;
    if (!c || !c->prop) return 0;
    if (!(t = tileAt(x, yAuth, z, &fy))) return 0;
    c->prop->pos.x = x * s; c->prop->pos.y = fy + 22.0f * s; c->prop->pos.z = z * s;
    c->prop->stan = t;
    c->ground = fy;
    chrDetectRooms(c);
    if (c->model) setsuboffset(c->model, &c->prop->pos);
    c->chrflags |= CHRFLAG_INIT;
    return 1;
}
static s32 runTo(ChrRecord *c, f32 x, f32 z, SPEED sp)
{
    f32 fy = 0, ax, ay, az; coord3d to; StandTile *t;
    if (!liveChr(c)) return 0;
    authOf(c, &ax, &ay, &az);
    t = tileAt(x, ay, z, &fy);
    if (!t) t = tileAt(x, ay + 40.0f, z, &fy);
    if (!t) return 0;
    to.x = x * sc(); to.y = fy; to.z = z * sc();
    return plot_course_for_actor(c, &to, t, sp);
}
/* a straight step on the floor (the legs out of the hut, open runway ground); 0 = no floor on the step */
static s32 glideStep(ChrRecord *c, f32 x, f32 z, f32 step)
{
    f32 ax, ay, az, dx, dz, d, nx, nz, fy = 0; StandTile *t;
    if (!liveChr(c)) return 0;
    authOf(c, &ax, &ay, &az);
    dx = x - ax; dz = z - az; d = sqrtf(dx * dx + dz * dz);
    if (d < 0.01f) return 1;
    nx = d <= step ? x : ax + dx / d * step; nz = d <= step ? z : az + dz / d * step;
    if (!(t = tileAt(nx, ay - 22.0f, nz, &fy)) || fabsf(fy / sc() - (ay - 22.0f)) > 30.0f) return 0;
    faceXZ(c, x, z);
    return placeChr(c, nx, ay - 22.0f, nz);
}
static f32 distBond(ChrRecord *c) { f32 x, y, z, bx, by, bz; authOf(c, &x, &y, &z); bondAuth(&bx, &by, &bz); return sqrtf((x - bx) * (x - bx) + (z - bz) * (z - bz)); }
static DoorRecord *doorNear(f32 x, f32 z, f32 r)
{
    PropRecord *q; DoorRecord *best = NULL; f32 s = sc(), bd = r * r;
    for (q = g_ActivePropsHead; q; q = q->next) {
        f32 dx, dz, d;
        if (q->type != PROP_TYPE_DOOR || !q->door) continue;
        dx = q->pos.x / s - x; dz = q->pos.z / s - z; d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = q->door; }
    }
    return best;
}
static void openDoor(DoorRecord *d, const char *what)
{
    DoorRecord *s = d;
    if (!d) return;
    do {
        s->keyflags = 0;
        s->flags |= PROPFLAG_DOOR_KEEPOPEN;
        if (s->openstate != DOORSTATE_OPENING && s->openPosition < s->maxFrac - 0.001f) doorActivate(s, DOORSTATE_OPENING);
        s = s->linkedDoor;
    } while (s && s != d);
    printf(FE ": %s opens (and stays open)\n", what);
}

/* ------------------------------------------------------------------ reset */
void facend_esc_reset(void)
{
    memset(&E, 0, sizeof E);
    E.cx = E.cx0 = FACEND_ESC_CART_X; E.cz = E.cz0 = FACEND_ESC_CART_Z;
    E.slotsMin = 999; E.shadow = -1; E.lastRemain = -1; E.bondDeadT = -1; E.zeroT = -1;
}

/* ------------------------------------------------------------------ the cart */
static const f32 kTankR = 27.5f;
/* the cart may stand at (x, z): hall floor under its whole footprint, clear of the belt */
static s32 cartFits(f32 x, f32 z)
{
    static const f32 kU[3] = { -1.0f, 0.0f, 1.0f };
    s32 i, j;
    if (x - FACEND_ESC_CART_HX < FACEND_ESC_BELT_X + FACEND_ESC_BELT_HW + 6.0f && z < -1040.0f) return 0;   /* never onto the belt */
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) {
        f32 fy = 0, px = x + kU[i] * (FACEND_ESC_CART_HX + 1.0f), pz = z + kU[j] * (FACEND_ESC_CART_HZ + 1.0f);
        StandTile *t = tileAt(px, HALL, pz, &fy);
        s32 r;
        if (!t || fabsf(fy / sc() - HALL) > 3.0f) return 0;
        if (facend_p4geo_belt_block(px, HALL, pz, 4.0f, NULL, NULL)) return 0;   /* GM-23: nor into the conveyor's curve / incline */
        r = (s32)t->room;
        if (r < FACEND_ROOM(64) || r > FACEND_ROOM(70)) return 0;
    }
    {   /* the control pedestal */
        f32 ex = fabsf(FACEND_ESC_BTN_X - x) - FACEND_ESC_CART_HX, ez = fabsf(FACEND_ESC_BTN_Z - z) - FACEND_ESC_CART_HZ;
        if (ex < 8.0f && ez < 6.0f) return 0;
    }
    {   /* the living: the cart does not roll through a soldier (the dead are pushed over) */
        s32 c;
        for (c = 0; c < g_NumChrSlots; c++) {
            ChrRecord *ch = &g_ChrSlots[c]; f32 ax, ay, az, ex, ez;
            if (!ch->model || !ch->prop || !liveChr(ch)) continue;
            authOf(ch, &ax, &ay, &az);
            if (ay < HALL - 20.0f || ay > HALL + 60.0f) continue;
            ex = fabsf(ax - x) - FACEND_ESC_CART_HX; ez = fabsf(az - z) - FACEND_ESC_CART_HZ;
            if (ex < 7.0f && ez < 7.0f) {   /* GM-28 diag (gm28v4 finesc: the cart stuck at its start) - who stands in the way */
                static s32 s_blockN; static s16 s_blockLast = -1;
                if (E.rollOn && ch->chrnum != s_blockLast && s_blockN++ < 6) { s_blockLast = ch->chrnum; printf(FE ": ROLL: chr 0x%x (body %d, act %d) at %.1f %.1f %.1f is in the cart's way\n", (u32)(u16)ch->chrnum, (s32)ch->bodynum, ch->actiontype, ax, ay, az); }
                return 0;
            }
        }
    }
    { PropRecord *q; f32 s = sc();   /* the tanks (their stan holes are a little smaller than the drawn tank) */
      for (q = g_ActivePropsHead; q; q = q->next) {
          f32 tx, tz, ex, ez;
          if (q->type != PROP_TYPE_OBJ || !q->obj || q->obj->obj != PROP_GASTANK) continue;
          tx = q->pos.x / s; tz = q->pos.z / s;
          ex = fabsf(tx - x) - FACEND_ESC_CART_HX; ez = fabsf(tz - z) - FACEND_ESC_CART_HZ;
          if (ex < 0) ex = 0;
          if (ez < 0) ez = 0;
          if (ex * ex + ez * ez < kTankR * kTankR) return 0;
      } }
    return 1;
}
static s32 cartTry(f32 dx, f32 dz)
{
    f32 l = sqrtf(dx * dx + dz * dz);
    if (l < 1e-4f) return 1;
    if (l > FACEND_ESC_CART_STEP) { dx *= FACEND_ESC_CART_STEP / l; dz *= FACEND_ESC_CART_STEP / l; }
    if (cartFits(E.cx + dx, E.cz + dz)) { E.cx += dx; E.cz += dz; return 1; }
    if (fabsf(dx) > 0.01f && cartFits(E.cx + dx, E.cz)) { E.cx += dx; return 1; }   /* slide along a wall */
    if (fabsf(dz) > 0.01f && cartFits(E.cx, E.cz + dz)) { E.cz += dz; return 1; }
    return 0;
}
/* the B press is on the cart: Bond close to it, facing it */
static s32 cartAimed(f32 bx, f32 bz)
{
    f32 ex = fabsf(bx - E.cx) - FACEND_ESC_CART_HX, ez = fabsf(bz - E.cz) - FACEND_ESC_CART_HZ, d, yaw, lx, lz, cang, vx, vz;
    if (ex < 0) ex = 0;
    if (ez < 0) ez = 0;
    d = sqrtf(ex * ex + ez * ez);
    if (d > FACEND_ESC_BOND_R + 12.0f) return 0;
    yaw = g_CurrentPlayer->vv_theta * (M_TAU_F / 360.0f);
    lx = -sinf(yaw); lz = cosf(yaw);
    vx = E.cx - bx; vz = E.cz - bz; d = sqrtf(vx * vx + vz * vz);
    cang = d > 0.01f ? (vx * lx + vz * lz) / d : 1.0f;
    return cang > 0.35f;
}
/* GM-25 (Rudi t920u): B on the cart (from the cease fire on) sets it rolling by itself toward the conveyor at an even
 * FACEND_ESC_ROLL_SPEED; Bond close behind it is carried along (his cover stays: the cover ray is the cart's box),
 * he may step away. A soldier / body in the lane: it steers round (z), a stall ends the roll (logged). */
static void rollStart(const char *by)
{
    E.rollOn = 1; E.rollT = 0; E.rollStuckT = 0; E.rollX0 = E.cx; E.rollStarts++; E.rollMin = 1e9f; E.rollMax = 0.0f; E.rollLastD = -1.0f;
    E.grabbed = 0;
    HUDMESSAGEBOTTOM("The cart rolls toward the conveyor.");
    printf(FE ": ROLL: %s - the cart rolls by itself from %.1f %.1f toward the conveyor (to x %.1f, %.2f auth/tick)\n", by, E.cx, E.cz, FACEND_ESC_ROLL_END_X, FACEND_ESC_ROLL_SPEED);
}
static void rollTick(s32 dt)
{
    f32 bx, by, bz, ox = E.cx, oz = E.cz, step, dz, moved, ex, ez;
    s32 k, carry;
    if (!E.rollOn) return;
    E.rollT += dt;
    carry = 0;
    if (bondAuth(&bx, &by, &bz) && bondFeet() < HALL + 8.0f && bondFeet() > HALL - 8.0f) {
        ex = fabsf(bx - E.cx) - FACEND_ESC_CART_HX; ez = fabsf(bz - E.cz) - FACEND_ESC_CART_HZ;
        if (ex < 0) ex = 0;
        if (ez < 0) ez = 0;
        carry = bx > E.cx && ex * ex + ez * ez <= (FACEND_ESC_BOND_R + 14.0f) * (FACEND_ESC_BOND_R + 14.0f);   /* close behind it (east) */
    }
    for (k = 0; k < dt; k++) {
        step = FACEND_ESC_ROLL_SPEED;
        if (E.cx - step < FACEND_ESC_ROLL_END_X) step = E.cx - FACEND_ESC_ROLL_END_X;
        if (step <= 0.001f) break;
        dz = (E.cz0 - E.cz) * 0.05f;   /* back onto its line after a steer */
        if (dz > 0.6f) dz = 0.6f;
        if (dz < -0.6f) dz = -0.6f;
        if (cartFits(E.cx - step, E.cz + dz)) { E.cx -= step; E.cz += dz; continue; }
        if (cartFits(E.cx - step, E.cz + 0.9f)) { E.cx -= step; E.cz += 0.9f; E.rollSteer++; continue; }
        if (cartFits(E.cx - step, E.cz - 0.9f)) { E.cx -= step; E.cz -= 0.9f; E.rollSteer++; continue; }
        break;
    }
    moved = sqrtf((E.cx - ox) * (E.cx - ox) + (E.cz - oz) * (E.cz - oz));
    if (E.rollT > dt && moved > 0.001f && E.cx > FACEND_ESC_ROLL_END_X + 0.01f) { f32 v = moved / (f32)dt;   /* (the last, shortened step not counted) */ if (v < E.rollMin) E.rollMin = v; if (v > E.rollMax) E.rollMax = v; }
    if (carry && moved > 0.001f) { if (!moveBond(bx + (E.cx - ox), bz + (E.cz - oz))) carry = 0; else E.rollCarry += dt; }
    if (E.cx <= FACEND_ESC_ROLL_END_X + 0.01f) {
        E.rollOn = 0; E.rollDone = 1; E.rollDoneT = E.absT;
        printf(FE ": ROLL: the cart is at the conveyor (%.1f %.1f) after %d ticks (%.1f auth, speed %.2f .. %.2f, steered %d, Bond carried %d ticks)\n",
               E.cx, E.cz, E.rollT, E.rollX0 - E.cx, E.rollMin < 1e8f ? E.rollMin : 0.0f, E.rollMax, E.rollSteer, E.rollCarry);
        return;
    }
    if (moved < 0.001f) {
        if ((E.rollStuckT += dt) > 90) {
            E.rollOn = 0; E.rollDone = 2; E.rollDoneT = E.absT;
            printf(FE ": ROLL: WARNING: the cart is stuck at %.1f %.1f after %d ticks - the roll ends there\n", E.cx, E.cz, E.rollT);
        }
    } else E.rollStuckT = 0;
}
s32 facend_esc_cart_roll(s32 *ticks)
{
    if (ticks) *ticks = E.rollT;
    return E.rollOn ? 1 : E.rollDone ? 2 : 0;
}
static void cartTick(s32 dt, s32 bPress)
{
    f32 bx, by, bz, dx, dz, px, pz, sx, sz, rx = FACEND_ESC_CART_HX + FACEND_ESC_BOND_R, rz = FACEND_ESC_CART_HZ + FACEND_ESC_BOND_R;
    s32 freeNow = facend_p4_cart_free();
    if (!E.cartOn) { E.cartOn = 1; printf(FE ": the gas-tank cart stands in the hall at %.1f %.1f (solid for Bond; pushable from the cease fire on)\n", E.cx, E.cz); }
    if (!bondAuth(&bx, &by, &bz)) return;
    dx = E.haveLast ? bx - E.lbx : 0.0f; dz = E.haveLast ? bz - E.lbz : 0.0f;
    if (dx * dx + dz * dz > 30.0f * 30.0f) dx = dz = 0.0f;   /* a teleport, not a step */
    if (bondFeet() > HALL + 8.0f || bondFeet() < HALL - 8.0f) { E.haveLast = 1; E.lbx = bx; E.lbz = bz; if (E.grabbed) { E.grabbed = 0; printf(FE ": Bond leaves the cart (off the hall floor)\n"); } return; }
    if (freeNow && !E.hint) {
        f32 ex = fabsf(bx - E.cx) - FACEND_ESC_CART_HX, ez = fabsf(bz - E.cz) - FACEND_ESC_CART_HZ;
        if (ex < 0) ex = 0;
        if (ez < 0) ez = 0;
        if (ex * ex + ez * ez < 90.0f * 90.0f) { E.hint = 1; HUDMESSAGEBOTTOM("Push the cart: walk into it or press B."); printf(FE ": hint: push the cart\n"); }
    }
    /* B: grab / let go */
    if (bPress && freeNow && !E.rollOn && !E.rollDone && cartAimed(bx, bz)) { E.useOwned = 1; rollStart("B on the cart"); bPress = 0; }
    if (E.rollOn) {   /* rolling by itself (rollTick): Bond only kept out of it (no pushes / grabs) */
        dx = dz = 0.0f;
        freeNow = 0;
    }
    if (bPress && freeNow && (E.grabbed || cartAimed(bx, bz))) {
        E.grabbed = !E.grabbed; E.useOwned = 1;
        if (E.grabbed) { E.grabs++; HUDMESSAGEBOTTOM("You grab the cart."); } else HUDMESSAGEBOTTOM("You let go of the cart.");
        printf(FE ": B: Bond %s the cart at %.1f %.1f\n", E.grabbed ? "grabs" : "lets go of", E.cx, E.cz);
    }
    if (E.grabbed) {
        f32 ex = fabsf(bx - E.cx) - FACEND_ESC_CART_HX, ez = fabsf(bz - E.cz) - FACEND_ESC_CART_HZ;
        if (ex < 0) ex = 0;
        if (ez < 0) ez = 0;
        if (!freeNow || ex * ex + ez * ez > (FACEND_ESC_BOND_R + 22.0f) * (FACEND_ESC_BOND_R + 22.0f)) { E.grabbed = 0; printf(FE ": Bond let go of the cart (too far)\n"); }
        else if (dx * dx + dz * dz > 0.0004f) {
            if (cartTry(dx, dz)) { E.pushTicks += dt; E.blockT = 0; }
            else if ((E.blockT += dt) > 40) { E.grabbed = 0; E.blocked++; HUDMESSAGEBOTTOM("The cart is stuck."); printf(FE ": the grabbed cart is stuck at %.1f %.1f - let go\n", E.cx, E.cz); }
        }
    }
    /* contact: Bond inside the cart's box (+ his radius) */
    px = rx - fabsf(bx - E.cx); pz = rz - fabsf(bz - E.cz);
    if (px > 0.0f && pz > 0.0f) {
        s32 xAxis;
        sx = bx >= E.cx ? 1.0f : -1.0f; sz = bz >= E.cz ? 1.0f : -1.0f;
        {   /* which face did he come through: the one he was outside of last tick (else the shallower one) */
            f32 ppx = E.haveLast ? rx - fabsf(E.lbx - E.cx) : px, ppz = E.haveLast ? rz - fabsf(E.lbz - E.cz) : pz;
            if (ppx <= 0.0f && ppz > 0.0f) xAxis = 1;
            else if (ppz <= 0.0f && ppx > 0.0f) xAxis = 0;
            else xAxis = px <= pz;
            if (xAxis && E.haveLast && ppx <= 0.0f) sx = E.lbx >= E.cx ? 1.0f : -1.0f;
            if (!xAxis && E.haveLast && ppz <= 0.0f) sz = E.lbz >= E.cz ? 1.0f : -1.0f;
        }
        if (xAxis) {
            if (freeNow && dx * -sx > 0.02f) {   /* walking into it along x: push */
                f32 before = E.cx;
                if (cartTry(-sx * px, fabsf(dz) < fabsf(dx) ? dz : 0.0f) && fabsf(E.cx - before) > 0.001f) {   /* a slanted push steers the cart with him */
                    E.pushTicks += dt;
                    if (!E.pushes++ || !(E.pushLog++ % 120)) printf(FE ": Bond pushes the cart (%.1f %.1f)\n", E.cx, E.cz);
                } else E.blocked++;
            }
            px = rx - fabsf(bx - E.cx);
            if (px > 0.0f && pz > 0.0f && !moveBond(E.cx + sx * (rx + 0.05f), bz)) {
                if (!moveBond(bx, E.cz + sz * (rz + 0.05f)) && !moveBond(bx, E.cz - sz * (rz + 0.05f))) moveBond(E.cx - sx * (rx + 0.05f), bz);
                E.bondOut++;
            } else if (px > 0.0f && pz > 0.0f) E.bondOut++;
        } else {
            if (freeNow && dz * -sz > 0.02f) {
                f32 before = E.cz;
                if (cartTry(fabsf(dx) < fabsf(dz) ? dx : 0.0f, -sz * pz) && fabsf(E.cz - before) > 0.001f) {
                    E.pushTicks += dt;
                    if (!E.pushes++ || !(E.pushLog++ % 120)) printf(FE ": Bond pushes the cart (%.1f %.1f)\n", E.cx, E.cz);
                } else E.blocked++;
            }
            pz = rz - fabsf(bz - E.cz);
            if (px > 0.0f && pz > 0.0f && !moveBond(bx, E.cz + sz * (rz + 0.05f))) {
                if (!moveBond(E.cx + sx * (rx + 0.05f), bz) && !moveBond(E.cx - sx * (rx + 0.05f), bz)) moveBond(bx, E.cz - sz * (rz + 0.05f));
                E.bondOut++;
            } else if (px > 0.0f && pz > 0.0f) E.bondOut++;
        }
    }
    bondAuth(&bx, &by, &bz);
    E.haveLast = 1; E.lbx = bx; E.lbz = bz;
}
/* the cover geometry: the segment shooter -> Bond crosses the cart's box (+1), Bond close behind it */
s32 facend_esc_cover_ray(f32 sx, f32 sz)
{
    f32 bx, by, bz, ex, ez, dx, dz, t0 = 0.0f, t1 = 1.0f, lo[2], hi[2], o[2], d[2];
    s32 k;
    if (!E.cartOn || !bondAuth(&bx, &by, &bz)) return 0;
    if (bondFeet() > HALL + 8.0f || bondFeet() < HALL - 8.0f) return 0;   /* on the belt / elsewhere: no cover */
    ex = fabsf(bx - E.cx) - FACEND_ESC_CART_HX; ez = fabsf(bz - E.cz) - FACEND_ESC_CART_HZ;
    if (ex < 0) ex = 0;
    if (ez < 0) ez = 0;
    if (ex * ex + ez * ez > FACEND_ESC_COVER_R * FACEND_ESC_COVER_R) return 0;
    dx = bx - sx; dz = bz - sz;
    lo[0] = E.cx - FACEND_ESC_CART_HX - 1.0f; hi[0] = E.cx + FACEND_ESC_CART_HX + 1.0f;
    lo[1] = E.cz - FACEND_ESC_CART_HZ - 1.0f; hi[1] = E.cz + FACEND_ESC_CART_HZ + 1.0f;
    o[0] = sx; o[1] = sz; d[0] = dx; d[1] = dz;
    for (k = 0; k < 2; k++) {
        if (fabsf(d[k]) < 1e-5f) { if (o[k] < lo[k] || o[k] > hi[k]) return 0; continue; }
        { f32 a = (lo[k] - o[k]) / d[k], b = (hi[k] - o[k]) / d[k];
          if (a > b) { f32 tmp = a; a = b; b = tmp; }
          if (a > t0) t0 = a;
          if (b < t1) t1 = b;
          if (t0 > t1) return 0; }
    }
    return t0 > 0.0f && t0 < 1.0f;   /* the shooter is outside the box and the line enters it before Bond */
}
s32 facend_esc_cover_blocks(struct ChrRecord *shooter)
{
    f32 x, y, z, bx, by, bz;
    if (!live() || facend_phase() == FACEND_PHASE_IDLE || !E.cartOn || !shooter || !shooter->prop) return 0;
    authOf(shooter, &x, &y, &z);
    E.coverChecks++;
    if (!facend_esc_cover_ray(x, z)) { E.coverPass++; return 0; }
    E.coverBlocks++;
    if (E.coverBlocks <= 3 || !(E.coverBlocks % 25)) printf(FE ": the cart stops a round from chr 0x%x (%d stopped)\n", (u32)(u16)shooter->chrnum, E.coverBlocks);
    if (E.absT - E.lastFxT >= 6 && bondAuth(&bx, &by, &bz)) {   /* sparks / a ricochet on the cylinders, shooter side */
        f32 s = sc(), dx = x - E.cx, dz = z - E.cz, l = sqrtf(dx * dx + dz * dz), hx, hz;
        coord3d p, n; StandTile *t = tileAt(E.cx, HALL, E.cz, NULL);
        if (l < 0.01f) { dx = 1.0f; dz = 0.0f; l = 1.0f; }
        dx /= l; dz /= l;
        hx = E.cx + dx * (fabsf(dx) * FACEND_ESC_CART_HX + fabsf(dz) * FACEND_ESC_CART_HZ * 0.8f);
        hz = E.cz + dz * (fabsf(dx) * FACEND_ESC_CART_HX * 0.8f + fabsf(dz) * FACEND_ESC_CART_HZ);
        p.x = hx * s; p.y = (HALL + 12.0f + (E.coverFx % 4) * 8.0f) * s;   /* GM-24: anywhere up the man-high cage */ p.z = hz * s;
        n.x = dx; n.y = 0.0f; n.z = dz;
        if (t) {
            explosionCreateBulletImpact(&p, &n, 0, (s16)t->room, NULL, -1, 0);
            bullet_spark_create(&p, 3, 22.0f, (s16)t->room);
        }
        if (g_musicSfxBufferPtr) sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, (s16)RICO_12_GBU_A_SFX, NULL);
        E.coverFx++; E.lastFxT = E.absT;
    }
    return 1;
}

/* ------------------------------------------------------------------ the panel, the belt */
static s32 btnAimed(f32 bx, f32 by, f32 bz)
{
    f32 dx = bx - FACEND_ESC_BTN_X, dz = bz - FACEND_ESC_BTN_Z, d = sqrtf(dx * dx + dz * dz), yaw, lx, lz, cang;
    (void)by;
    if (d > FACEND_ESC_BTN_REACH || bondFeet() > HALL + 8.0f) return 0;
    yaw = g_CurrentPlayer->vv_theta * (M_TAU_F / 360.0f);
    lx = -sinf(yaw); lz = cosf(yaw);
    cang = d > 0.01f ? (-dx * lx - dz * lz) / d : 1.0f;
    return d < 10.0f || cang > 0.5f;
}
/* GM-23 (Rudi t924u): the stock Runway door at the tunnel's far end stays as it is - no shutter in front of it any
 * more, so it carries the finale lock itself (the stock door lock bit, as package 4 does for 57 / 58): locked until
 * the exits unlock, then its stock keyflags again; the conveyor panel opens it for the ride. */
/* GM-26 (t936u): every door along the belt's tunnel (mouth to the runway end) opens and stays unlocked */
static void tunnelDoorsOpen(const char *why)
{
    PropRecord *q; f32 s = sc();
    s32 n = 0;
    for (q = g_ActivePropsHead; q; q = q->next) {
        f32 x, z;
        if (q->type != PROP_TYPE_DOOR || !q->door) continue;
        x = q->pos.x / s; z = q->pos.z / s;
        if (fabsf(x - FACEND_ESC_BELT_X) > 45.0f || z > FACEND_ESC_BTN_Z + 10.0f || z < FACEND_ESC_BELT_END - 30.0f) continue;
        if (q->door->openPosition >= q->door->maxFrac - 0.01f && !q->door->keyflags) continue;
        openDoor(q->door, "a door in the belt tunnel"); n++;
    }
    E.tunnelDoorsOpened += n;
    printf(FE ": belt tunnel: %d more door(s) opened (%s)\n", n, why);
}
static void tunnelLock(void)
{
    DoorRecord *d, *s;
    s32 m = facend_p4_exit_mode();
    if (!E.tunnelDoor) E.tunnelDoor = doorNear(kTunnelDoor[0], kTunnelDoor[1], 30.0f);
    d = E.tunnelDoor;
    if (!d || !m || E.tunnelDoorOpen) return;
    if (m == 1 && facend_bomb_planted()) m = 2;   /* GM-26: from the plant on Bond may open it himself (no key needed) */
    if (!E.tunnelKeySaved) { E.tunnelKeySaved = 1; E.tunnelKey0 = d->keyflags & ~0x80u; printf(FE ": the tunnel door (stock keyflags 0x%02x) locked with the exits\n", (u32)E.tunnelKey0); }
    s = d;
    do {
        if (m == 1) s->keyflags |= 0x80u;
        else s->keyflags = 0;   /* GM-26: unlocked = no lock at all (the stock door wanted a key on the Runway side) */
        s->flags2 |= PROPFLAG2_20000000;          /* guards never operate it */
        s = s->linkedDoor;
    } while (s && s != d);
    if (m == 1 && (d->openstate == DOORSTATE_OPENING || (d->openstate != DOORSTATE_CLOSING && d->openPosition > 0.001f)))
        doorActivate(d, DOORSTATE_CLOSING);
    if ((m == 1) != E.tunnelLocked) { E.tunnelLocked = m == 1; printf(FE ": the tunnel door %s\n", m == 1 ? "is locked" : "is unlocked (stock keyflags)"); }
}
static void panelPress(void)
{
    f32 sx, sy, sz;
    /* GM-26 (Rudi t936u): the button works whenever the finale runs from the glass room on (was: only after the shot on
     * Alec - "The conveyor controls are dead." in every earlier try); the soldiers' distraction stays the film beat's */
    /* GM-28 (Rudi t997u Q3): the button stays dead until the event is DONE (R1 / R5 of the storyboard) */
    if (facend_phase() != FACEND_PHASE_DONE) {
        E.btnLocked++;
        if (E.absT - E.lastLockMsgT > 40) { HUDMESSAGEBOTTOM("The conveyor controls are dead."); E.lastLockMsgT = E.absT; }
        printf(FE ": B on the conveyor panel: dead (GM-28 Q3: only once the finale event is DONE)\n");
        return;
    }
    if (E.btnPressed) { HUDMESSAGEBOTTOM("The conveyor is running."); return; }
    E.btnPressed = 1; E.btnPressT = E.absT;
    E.beltOn = 1; E.beltOnT = E.absT;
    HUDMESSAGEBOTTOM("Conveyor started.");
    if (g_musicSfxBufferPtr) sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, (s16)ALARM_SWITCH_SFX, NULL);
    if (!E.tunnelDoor) E.tunnelDoor = doorNear(kTunnelDoor[0], kTunnelDoor[1], 30.0f);
    if (E.tunnelDoor) { openDoor(E.tunnelDoor, "the tunnel door behind the conveyor mouth"); E.tunnelDoorOpen = 1; }
    else printf(FE ": WARNING: no tunnel door near %.1f %.1f\n", kTunnelDoor[0], kTunnelDoor[1]);
    tunnelDoorsOpen("the conveyor panel");
    facend_p4_mouth_centre(&sx, &sy, &sz);
    if (facend_p4_cart_free() || facend_phase() == FACEND_PHASE_DONE) {   /* the film beat: they look round at the noise */
        E.distractN = facend_p4_distract(1, sx, sz);
        E.distractOn = 1; E.distractT = 0;
    } else E.distractN = 0;
    if (!E.clockOn) { s32 r = -1; if (facend_bomb_timer(&r, NULL)) { E.clockOn = 1; E.shadow = r; } }
    printf(FE ": PANEL: Bond presses the conveyor button - the belt runs out through the open mouth, %d soldier(s) look round at the noise (%d ticks)\n", E.distractN, FACEND_ESC_DISTRACT);
}
static s32 onBeltZone(f32 x, f32 z, f32 feet)
{
    return fabsf(x - FACEND_ESC_BELT_X) <= FACEND_ESC_BELT_HW + 4.0f && z <= FACEND_ESC_BELT_Z0 + 2.0f && z >= FACEND_ESC_BELT_END - 4.0f && feet > HALL + 8.0f && feet < HALL + 34.0f;
}
static void beltTick(s32 dt, s32 bPress)
{
    f32 bx, by, bz, feet = bondFeet(), dx;
    if (!bondAuth(&bx, &by, &bz)) return;
    if (E.drop) {   /* the drop off the belt's end onto the runway ground */
        f32 u, f;
        E.dropT += dt; u = E.dropT / 16.0f; if (u > 1.0f) u = 1.0f;
        f = E.dropF0 + (E.dropF1 - E.dropF0) * u * u;
        putBond(E.dropX, f * sc(), E.dropZ0 + (E.dropZ1 - E.dropZ0) * u, E.dropTile);
        if (u >= 1.0f) { E.drop = 0; E.dropped = 1; E.landF = f; printf(FE ": Bond lands on the runway (%.1f %.1f, room %d) after a ride of %d ticks\n", E.dropX, E.dropZ1, bondRoom(), E.rideTicks); }
        return;
    }
    if (!E.beltOn) return;
    {   s32 was = E.onBelt;
        E.onBelt = onBeltZone(bx, bz, feet) && !(E.dropped && bz < -1400.0f);   /* not back up its tail from the runway */
        if (E.onBelt && !was && !E.hopNow) { E.hops++; printf(FE ": Bond steps up onto the running belt at z %.1f\n", bz); }
        E.hopNow = 0;
    }
    if (!E.onBelt) {   /* hop on: walking into its side (or B right next to it) */
        f32 off = bx - FACEND_ESC_BELT_X;
        s32 into;
        dx = E.haveMv ? E.mdx : 0.0f;   /* his own step this tick (before any of our push-outs) */
        into = (off > 0 && dx < -0.8f * dt) || (off < 0 && dx > 0.8f * dt);   /* really walking at it, not a nudge */
        E.hopWalkT = into ? E.hopWalkT + dt : 0;
        if (feet < HALL + 6.0f && feet > HALL - 6.0f && bz < FACEND_ESC_BELT_Z0 - 2.0f && bz > -1258.0f && fabsf(off) < 40.0f && fabsf(off) > 4.0f &&
            ((E.hopWalkT >= 6 && fabsf(off) < 28.0f) || bPress)) {
            f32 tx = FACEND_ESC_BELT_X + (off > 0 ? 6.0f : -6.0f), fy = 0;
            StandTile *t = tileAt(tx, HALL + 10.0f, bz, &fy);
            if (t && fy / sc() > HALL + 15.0f) {
                putBond(tx, fy, bz, t); E.hops++; E.hopNow = 1; E.useOwned |= bPress;
                if (!E.rideZ0) E.rideZ0 = bz;
                printf(FE ": Bond hops onto the running belt at z %.1f (%s)\n", bz, bPress ? "B" : "walked into it");
            }
        }
        return;
    }
    /* the ride: south along the belt, gently centred, straight through the open mouth (no shutter - GM-23) */
    {
        f32 step = FACEND_ESC_BELT_SPEED * dt / TPS, nz = bz - step, nx = bx + (FACEND_ESC_BELT_X - bx) * (0.12f * dt > 1.0f ? 1.0f : 0.12f * dt);
        if (!E.rideZ0) E.rideZ0 = bz;
        E.rideTicks += dt; E.rideZ1 = nz;
        if (nz <= FACEND_ESC_BELT_END) {   /* off the end, onto the runway ground (the drop point on the belt's axis: a support stands beside it) */
            static const f32 kLandZ[3] = { -1497.0f, -1505.0f, -1514.0f };
            f32 fy = 0; StandTile *t = NULL; s32 k;
            nx = FACEND_ESC_BELT_X;
            for (k = 0; k < 3; k++) { t = tileAt(nx, HALL - 60.0f, kLandZ[k], &fy); if (t && fy / sc() < HALL - 25.0f && portArkPart(t->room) == 3) { E.dropZ1 = kLandZ[k]; break; } t = NULL; }
            if (t) { E.drop = 1; E.dropT = 0; E.dropX = nx; E.dropZ0 = bz; E.dropF0 = feet; E.dropF1 = fy / sc(); E.dropTile = t; printf(FE ": the belt ends - Bond drops onto the runway (%.1f below)\n", feet - fy / sc()); return; }
        }
        if (!moveBond(nx, nz)) { f32 fy = 0; StandTile *t = tileAt(nx, feet - 20.0f, nz, &fy); if (t) putBond(nx, fy, nz, t); }
        if (!(E.rideTicks % 60 < dt)) return;
        printf(FE ": riding the belt: z %.1f room %d feet %+.1f\n", nz, bondRoom(), bondFeet() - HALL);
    }
}

/* ------------------------------------------------------------------ the runway */
static s32 pLive(void) { s32 i, n = 0; for (i = 0; i < E.nP; i++) if (E.p[i].st != PS_DEAD && E.p[i].st != PS_NONE) n++; return n; }
static s32 claimNum(void)
{
    s32 n;
    for (n = 0; n < 64; n++) {
        s32 num = ES_CHR0 + (E.nextNum++ & 0x3f), i, used = 0;
        for (i = 0; i < g_NumChrSlots; i++) if (g_ChrSlots[i].model && g_ChrSlots[i].chrnum == num) { used = 1; break; }
        if (!used) return num;
    }
    return ES_CHR0 + 0x3f;
}
static s32 spawnPursuer(void)
{
    s32 k, i, slot = -1, free = chrGetNumFree(), nb = (s32)(sizeof kBack / sizeof kBack[0]), pick = -1, seen = 0;
    f32 bx = 0, by = 0, bz = 0, bd = -1.0f;
    ChrRecord *c;
    EsPur *m;
    if (free < E.slotsMin) E.slotsMin = free;
    if (free < FACEND_ESC_FREE_SLOTS) { E.spawnFails++; return 0; }
    for (i = 0; i < ES_MAXP; i++) if (i >= E.nP || E.p[i].st == PS_DEAD || E.p[i].st == PS_NONE) { slot = i; break; }
    if (slot < 0) return 0;
    bondAuth(&bx, &by, &bz);
    c = NULL;
    for (k = 0; k < nb; k++) {   /* the next one in turn that Bond cannot see (the rotation spreads them); a spot without
                                  * floor is dropped for good */
        const EsBack *q = &kBack[(E.srcRot + k) % nb];
        f32 y = q->y ? (f32)ARK_FY : HALL;
        if (E.srcBad[(E.srcRot + k) % nb]) continue;
        if (arkAiPointSeen(q->x, y + 20.0f, q->z)) { seen++; continue; }
        if (!c && !(c = portArkFacendSpawnSoldier(BODY_Russian_Soldier, claimNum()))) { E.spawnFails++; return 0; }
        if (!arkAiPlace(c, q->x, y, q->z)) { E.srcBad[(E.srcRot + k) % nb] = 1; printf(FE ": WARNING: no floor at %s for a pursuer - that spot is dropped\n", q->name); continue; }
        pick = (E.srcRot + k) % nb; bd = sqrtf((q->x - bx) * (q->x - bx) + (q->z - bz) * (q->z - bz));
        break;
    }
    E.seenSkips += seen;
    if (pick < 0) {
        if (c) c->hidden |= CHRHIDDEN_REMOVE;
        E.spawnFails++; if (E.seenLog++ < 3) printf(FE ": pursuer waits - every back-room spot is in Bond's view\n"); return 0;
    }
    {
        const EsBack *q = &kBack[pick];
        f32 down[12][2];
        s32 n;
        m = &E.p[slot];
        memset(m, 0, sizeof *m);
        m->c = c; m->num = c->chrnum; m->st = PS_LEG; m->src = pick; m->bestD = 1e9f; m->bestLeg = 1e9f; m->doorK = -1;
        for (k = 0; k < q->nLeg; k++) { m->lx[m->nLeg] = q->leg[k][0]; m->lz[m->nLeg] = q->leg[k][1]; m->nLeg++; }
        if (q->down) { n = facend_p4_route_down(down, 12, 1); for (k = 0; k < n && m->nLeg < ES_MAXLEG - 8; k++) { m->lx[m->nLeg] = down[k][0]; m->lz[m->nLeg] = down[k][1]; m->nLeg++; } }
        for (k = 0; k < 4; k++) { m->lx[m->nLeg] = kHallOut[k][0]; m->lz[m->nLeg] = kHallOut[k][1]; m->nLeg++; }
        for (k = 0; k < 4; k++) { m->lx[m->nLeg] = kExitOut[k][0]; m->lz[m->nLeg] = kExitOut[k][1]; m->nLeg++; }
        m->d0 = distBond(c);
        if (slot >= E.nP) E.nP = slot + 1;
        E.srcRot = (pick + 1) % nb;
        c->accuracyrating = 40; c->alertness = 255;
        setAi(c, kEsSleep);
        arkAiDirGoto(c, m->lx[0], m->lz[0], SPEED_SPRINT, 8.0f);
        E.spawned++;
        if (bd < E.minSpawnD || E.spawned == 1) E.minSpawnD = bd;
        if (pLive() > E.liveMax) E.liveMax = pLive();
        printf(FE ": pursuer %d (chr 0x%x) starts in %s (%.0f from Bond, out of his view) - %d legs out through the hall to the runway, %d live, %d chr slots free\n",
               slot, (u32)(u16)c->chrnum, q->name, m->d0, m->nLeg, pLive(), chrGetNumFree());
    }
    return 1;
}
static void tickPursuer(EsPur *m, s32 i, s32 dt)
{
    ChrRecord *c = m->c;
    f32 x, y, z, d;
    if (m->st == PS_DEAD || m->st == PS_NONE) return;
    if (!c || c->chrnum != m->num || !liveChr(c)) { m->st = PS_DEAD; printf(FE ": pursuer %d (chr 0x%x) down\n", i, (u32)(u16)m->num); return; }
    m->t += dt;
    authOf(c, &x, &y, &z);
    d = distBond(c);
    if (d < m->bestD) m->bestD = d;
    if (!m->emerged && z < -1478.0f) { m->emerged = 1; E.emerged++; printf(FE ": pursuer %d is out on the runway (%d ticks after the spawn, %.0f from Bond)\n", i, m->t, d); }
    if (m->bestD < m->d0 - 60.0f && !(m->st & 0x100)) { m->st |= 0x100; E.approached++; }
    switch (m->st & 0xff) {
    case PS_LEG: {
        f32 lx = m->lx[m->leg], lz = m->lz[m->leg], dl = sqrtf((x - lx) * (x - lx) + (z - lz) * (z - lz));
        s32 k;
        for (k = 0; k < 2; k++) {   /* exit doors 57 / 58: they open for him as he comes (only Bond opens them otherwise) */
            DoorRecord *dr = (DoorRecord *)facend_p4_exit(k);
            f32 s = sc();
            if (dr && dr->prop && !E.exitHeld[k] && sqrtf((dr->prop->pos.x / s - x) * (dr->prop->pos.x / s - x) + (dr->prop->pos.z / s - z) * (dr->prop->pos.z / s - z)) < 55.0f) {
                m->doorK = k; E.exitHeld[k] = 1; facend_p4_exit_keep_open(k);
                openDoor(dr, k ? "exit door 58 (a pursuer comes through)" : "exit door 57 (a pursuer comes through)"); E.exitOpens++;
            }
        }
        if (dl < 10.0f || arkAiDirState(c) == ARK_DIR_ARRIVED) {
            m->leg++; m->bestLeg = 1e9f; m->stuckT = 0;
            if (m->leg >= m->nLeg) { m->st = (m->st & 0x100) | PS_CHASE; m->lastRun = -1000; E.chased++; setAi(c, kEsSleep); arkAiSetMode(c, ARK_AI_COMBAT, "pursuer: on the runway"); return; }
            arkAiDirGoto(c, m->lx[m->leg], m->lz[m->leg], SPEED_SPRINT, 8.0f);
            return;
        }
        if (arkAiDirState(c) == ARK_DIR_BLOCKED) {   /* the stuck guard gave up on this leg: set him on its point (open floor on the route) */
            m->stuckT = 0; E.legSnaps++;
            if (!arkAiPlace(c, lx, y - 22.0f, lz) && !arkAiPlace(c, lx, HALL, lz)) arkAiPlace(c, lx, (f32)ARK_FY, lz);
            arkAiDirGoto(c, lx + 0.01f, lz, SPEED_SPRINT, 8.0f);
        }
        if (arkAiDirState(c) != ARK_DIR_MOVING && arkAiDirState(c) != ARK_DIR_BLOCKED) arkAiDirGoto(c, lx, lz, SPEED_SPRINT, 8.0f);
        return; }
    case PS_CHASE: {
        f32 bx, by, bz;
        bondAuth(&bx, &by, &bz);
        if (d <= 230.0f) {
            m->st = (m->st & 0x100) | PS_ENGAGE; E.engaged++;
            chrStopFiring(c); setAi(c, kEsFight); c->seen_bond_time = g_GlobalTimer;
            return;
        }
        if (d < m->bestLeg - 0.5f) { m->bestLeg = d; m->stuckT = 0; } else m->stuckT += dt;
        if (m->t - m->lastRun >= 90 || (c->actiontype != ACT_GOPOS && c->actiontype != ACT_RUNPOS)) {
            if (m->t - m->lastRun >= 30) { m->lastRun = m->t; if (!runTo(c, bx, bz, SPEED_SPRINT)) m->stuckT += 30; }
        }
        if (m->stuckT > 120) glideStep(c, bx, bz, 2.0f * dt);   /* no route: straight at him over open ground */
        return; }
    case PS_ENGAGE:
        if (d > 330.0f) {
            m->st = (m->st & 0x100) | PS_CHASE; m->lastRun = -1000; m->bestLeg = 1e9f; m->stuckT = 0;
            chrStopFiring(c); setAi(c, kEsSleep);
        }
        return;
    }
}
static void runwayTick(s32 dt)
{
    s32 i;
    if (!E.runway) {
        s32 beatOver = facend_phase() == FACEND_PHASE_DONE || facend_p4_cart_free();
        /* GM-26 (t939u): the pursuers come out of the Facility's back rooms - they set off the moment Bond rides the
         * belt out (the hall is behind him then), so the first are at the exits as he lands on the runway */
        if (!E.prePursuit && beatOver && E.btnPressed && (E.onBelt || E.drop || E.dropped)) {
            E.prePursuit = 1; E.pursuitOn = 1; E.pursuitT = 0; E.lastSpawnT = -1000; E.srcRot = 3;   /* the nearest back spot first */
            printf(FE ": Bond rides out - the pursuers set off from the back rooms\n");
        }
        if (!onRunway() || !beatOver) { if (!E.prePursuit) return; goto pursue; }   /* only after the hostage beat */
        E.runway = 1; E.runwayT = E.absT; E.runwayBy = E.btnPressed && (E.hops || E.dropped) ? 1 : 2;
        if (!E.clockOn) { s32 r = -1; if (facend_bomb_timer(&r, NULL)) { E.clockOn = 1; E.shadow = r; } }
        if (!E.prePursuit) { E.pursuitOn = 1; E.pursuitT = 0; E.lastSpawnT = -1000; E.srcRot = 3; }
        printf(FE ": RUNWAY: Bond is out (%s, room %d) - the pursuit starts%s\n", E.runwayBy == 1 ? "by the conveyor" : "by the exit doors", bondRoom(), E.clockOn ? ", the bomb clock runs on" : " (no bomb counting)");
        if (E.clockOn) {
            static char msg[80];
            s32 sec = (E.shadow + TPS - 1) / TPS;
            sprintf(msg, "The Facility blows in %d:%02d - get to the plane!", sec / 60, sec % 60);
            HUDMESSAGEBOTTOM(msg);
        }
    }
    if (!E.hutOpened) {
        DoorRecord *d0 = doorNear(kHutDoor[0][0], kHutDoor[0][1], 30.0f), *d1 = doorNear(kHutDoor[1][0], kHutDoor[1][1], 30.0f);
        E.hutOpened = 1;
        if (d0) openDoor(d0, "hut door 1 (the pursuers' way out)");
        if (d1) openDoor(d1, "hut door 2 (the pursuers' way out)");
    }
pursue:
    E.pursuitT += dt;
    if (E.zero) return;
    /* fresh pursuers: a burst of three, then one every FACEND_ESC_PURSUE_GAP ticks up to the live cap */
    if ((onRunway() || E.prePursuit) && !g_CurrentPlayer->bonddead && pLive() < FACEND_ESC_PURSUE_MAX) {
        s32 gap = E.spawned < 3 ? 30 : FACEND_ESC_PURSUE_GAP;
        if (E.absT - E.lastSpawnT >= gap) { E.lastSpawnT = E.absT; spawnPursuer(); }
    }
    for (i = 0; i < E.nP; i++) tickPursuer(&E.p[i], i, dt);
    if (E.pursuitT % 300 < dt) printf(FE ": pursuit t %d: spawned %d live %d (max %d) out %d chasing %d engaged %d, chr slots free %d (min %d), bond room %d\n",
                                       E.pursuitT, E.spawned, pLive(), E.liveMax, E.emerged, E.chased, E.engaged, chrGetNumFree(), E.slotsMin, bondRoom());
}

/* ------------------------------------------------------------------ the clock, 00:00 */
static void exitBlast(f32 x, f32 y, f32 z)
{
    f32 s = sc(), fy = 0; StandTile *t = tileAt(x, y, z, &fy); coord3d p; u8 rooms[2];
    if (!t) return;
    p.x = x * s; p.y = fy + 20.0f * s; p.z = z * s;
    rooms[0] = (u8)t->room; rooms[1] = 0xff;   /* explosionCreate walks the room list: never NULL */
    explosionCreate(NULL, &p, t, EXPLOSION_DEF_MASSIVE, 0, 0, rooms, 0);
    E.exitBlasts++;
}
static void clockTick(s32 dt)
{
    s32 r = -1, on;
    if (!E.clockOn) return;
    on = facend_bomb_timer(&r, NULL);
    /* the bomb's own clock may stand still while its prop is out of the ticked set: the shadow runs on in real time */
    if (E.shadow > 0) E.shadow -= dt;
    if (E.shadow < 0) E.shadow = 0;
    if (on && r >= 0 && r < E.shadow) E.shadow = r;
    if (on && r == E.lastRemain) E.stalls++;
    E.lastRemain = r;
    if (!E.clockShown) { E.clockShown = 1; printf(FE ": the bomb clock is on the HUD: %d:%02d\n", E.shadow / 3600, (E.shadow / 60) % 60); }
    countdownTimerSetRunning(FALSE);
    countdownTimerSetValue((f32)E.shadow);
    countdownTimerSetVisible(1, TRUE);
    if (!E.zero) {
        static const s32 kWarn[3] = { 60, 30, 10 };
        static const char *const kWarnTxt[3] = { "One minute to the blast!", "Thirty seconds!", "Ten seconds!" };
        s32 k;
        for (k = 0; k < 3; k++) if (!(E.warn & (1 << k)) && E.shadow <= kWarn[k] * TPS && E.shadow > 0 && E.runway) { E.warn |= 1 << k; HUDMESSAGEBOTTOM((char *)kWarnTxt[k]); }
    }
    if (E.shadow > 0 || E.zero) {
        if (E.zero) {
            s32 tz = E.absT - E.zeroT;
            if (onRunway() && tz <= 50 && (tz % 15) < dt) {   /* the Facility goes up: blasts out of its exits */
                exitBlast(1752.0f, HALL, -1480.0f); exitBlast(1944.0f, HALL, -1480.0f); exitBlast(FACEND_ESC_BELT_X, HALL, -1480.0f);
            }
            if (!E.surround && tz >= 40 && !g_CurrentPlayer->bonddead) {
                E.surround = 1;
                if (!portBomb6mDetonating()) { SurroundWithExplosions(0); printf(FE ": 00:00 - the bomb's own chain is not running here: explosions all round Bond\n"); }
                else printf(FE ": 00:00 - the bomb's chain runs (explosions all round Bond)\n");
            }
            if (tz >= 120 && !g_CurrentPlayer->bonddead && (tz % 10) < dt) {   /* nobody outlives the Facility: the blast wave finishes him */
                if (!E.forced++) printf(FE ": 00:00 + %d ticks - Bond still standing (health %.2f): the blast wave takes him\n", tz, g_CurrentPlayer->bondhealth);
                bondviewCallRecordDamageKills(2.0f, 0.0f, -1, 1);
            }
            if (g_CurrentPlayer->bonddead && !E.bondDead) { E.bondDead = 1; E.bondDeadT = E.absT; printf(FE ": Bond is dead %d ticks after 00:00 - MISSION FAILED\n", tz); }
        }
        return;
    }
    E.zero = 1; E.zeroT = E.absT; E.exploded = 1;
    HUDMESSAGEBOTTOM("The Facility is going up!");
    currentPlayerSetFadeColour(255, 236, 200, 0.85f);
    currentPlayerAdjustFade(90.0f, 255, 120, 40, 0.0f);
    printf(FE ": 00:00 - THE FACILITY EXPLODES (Bond %s, room %d, bomb chain %s)\n", onRunway() ? "on the runway" : "not on the runway", bondRoom(), portBomb6mDetonating() ? "running" : "not yet");
}

/* ------------------------------------------------------------------ tick */
s32 facend_esc_owns_use(void) { return E.useOwned && E.useOwnedT == E.absT; }
void facend_esc_tick(s32 dt)
{
    s32 bPress = 0;
    f32 bx, by, bz;
    if (!live() || dt <= 0 || facend_phase() == FACEND_PHASE_IDLE) return;
    E.absT += dt;
    if (!E.armedLog) { E.armedLog = 1; printf(FE ": armed (cart %.1f %.1f, panel %.1f %.1f, belt x %.1f to z %.1f)\n", E.cx, E.cz, FACEND_ESC_BTN_X, FACEND_ESC_BTN_Z, FACEND_ESC_BELT_X, FACEND_ESC_BELT_END); }
    E.useOwned = 0; E.useOwnedT = E.absT;
    if (!lvlGetControlsLockedFlag() && joyGetButtonsPressedThisFrame(0, B_BUTTON)) bPress = 1;
    if (bPress && bondAuth(&bx, &by, &bz) && btnAimed(bx, by, bz)) { E.useOwned = 1; panelPress(); bPress = 0; }
    if (bondAuth(&bx, &by, &bz)) { E.mdx = E.haveMv ? bx - E.mpx : 0.0f; if (fabsf(E.mdx) > 30.0f) E.mdx = 0.0f; }
    rollTick(dt);
    cartTick(dt, bPress && !E.useOwned);
    if (bondAuth(&bx, &by, &bz) && bondFeet() < HALL + 8.0f && bondFeet() > HALL - 8.0f) {   /* the pedestal is solid (Bond slides off it) */
        f32 rx = 6.5f + FACEND_ESC_BOND_R, rz = 4.0f + FACEND_ESC_BOND_R, px = rx - fabsf(bx - FACEND_ESC_BTN_X), pz = rz - fabsf(bz - (FACEND_ESC_BTN_Z - 0.5f));
        if (px > 0.0f && pz > 0.0f) {
            if (px < pz) moveBond(FACEND_ESC_BTN_X + (bx >= FACEND_ESC_BTN_X ? rx : -rx), bz);
            else if (!moveBond(bx, FACEND_ESC_BTN_Z - 0.5f + (bz >= FACEND_ESC_BTN_Z - 0.5f ? rz : -rz))) moveBond(FACEND_ESC_BTN_X + (bx >= FACEND_ESC_BTN_X ? rx : -rx), bz);
        }
    }
    if (E.useOwned) bPress = 0;
    tunnelLock();
    beltTick(dt, bPress);
    facend_p4geo_belt_run(E.beltOn, dt);   /* GM-23: the belt surface scrolls while it runs */
    if (bondAuth(&bx, &by, &bz)) { E.mpx = bx; E.haveMv = 1; }
    if (E.distractOn) {
        E.distractT += dt;
        if (E.distractT >= FACEND_ESC_DISTRACT) {
            ChrRecord *o = facend_p4_ourumov();
            E.distractOn = 0; E.distractEnd = E.absT;
            facend_p4_distract(0, 0.0f, 0.0f);
            hudmsgTopShow(o ? (char *)kOrder : (char *)"Soldier: He's on the belt - after him!\n");
            E.orderLine = E.absT;
            printf(FE ": the distraction ends after %d ticks - %s sends them after Bond, everyone opens up again\n", E.distractT, o ? "Ourumov" : "a soldier");
        } else if (E.distractT % 20 < dt) {   /* keep them looking */
            f32 sx, sy, sz; facend_p4_mouth_centre(&sx, &sy, &sz); facend_p4_distract(1, sx, sz);
        }
    }
    runwayTick(dt);
    clockTick(dt);
}

/* ------------------------------------------------------------------ tests */
s32 facend_esc_test_place_behind(f32 back)
{
    f32 x = E.cx + FACEND_ESC_CART_HX + FACEND_ESC_BOND_R + back, z = E.cz, fy = 0;
    StandTile *t = tileAt(x, HALL, z, &fy);
    if (!t || fabsf(fy / sc() - HALL) > 3.0f) return 0;
    putBond(x, fy, z, t);
    g_CurrentPlayer->vv_theta = 90.0f;   /* facing -x (west, toward the belt) */
    E.haveLast = 0;
    return 1;
}
/* GM-26 (finbelt walk test): Bond on the belt at (x, y surface, z) auth - the tile below + his feet on the surface */
s32 facend_esc_test_put_on(f32 x, f32 y, f32 z)
{
    f32 fy = 0; StandTile *t = tileAt(x, y + 5.0f, z, &fy);
    if (!t) return 0;
    putBond(x, y * sc(), z, t);
    return 1;
}
void facend_esc_test_open_tunnel(void)
{
    if (!E.tunnelDoor) E.tunnelDoor = doorNear(kTunnelDoor[0], kTunnelDoor[1], 30.0f);
    if (E.tunnelDoor) { openDoor(E.tunnelDoor, "the tunnel door (TEST)"); E.tunnelDoorOpen = 1; }
    tunnelDoorsOpen("TEST");
}
s32 facend_esc_test_set_remain(s32 ticks)
{
    s32 ok = facend_bomb_test_set_remain(ticks);
    if (E.clockOn) E.shadow = ticks;
    printf(FE ": TEST: the bomb clock to %d ticks (bomb %s)\n", ticks, ok ? "set" : "not found");
    return ok;
}
void facend_esc_info(FacendEscInfo *o)
{
    if (!o) return;
    memset(o, 0, sizeof *o);
    o->cartOn = E.cartOn; o->cartDraws = E.cartDraws; o->pushable = facend_p4_cart_free(); o->pushes = E.pushes; o->pushTicks = E.pushTicks;
    o->grabbed = E.grabbed; o->grabs = E.grabs; o->blocked = E.blocked; o->bondOut = E.bondOut; o->hintCart = E.hint;
    o->rollOn = E.rollOn; o->rollT = E.rollT; o->rollDone = E.rollDone; o->rollStarts = E.rollStarts; o->rollCarry = E.rollCarry; o->rollSteer = E.rollSteer;
    o->rollMin = E.rollMin < 1e8f ? E.rollMin : 0.0f; o->rollMax = E.rollMax; o->rollDist = E.rollStarts ? E.rollX0 - E.cx : 0.0f;
    o->cartX = E.cx; o->cartZ = E.cz; o->cartX0 = E.cx0; o->cartZ0 = E.cz0; o->cartMoved = sqrtf((E.cx - E.cx0) * (E.cx - E.cx0) + (E.cz - E.cz0) * (E.cz - E.cz0));
    o->coverChecks = E.coverChecks; o->coverBlocks = E.coverBlocks; o->coverPass = E.coverPass; o->coverFx = E.coverFx;
    o->btnDraws = E.btnDraws; o->btnPressed = E.btnPressed; o->btnPressT = E.btnPressT; o->btnLocked = E.btnLocked; o->tunnelLocked = E.tunnelDoor && (E.tunnelDoor->keyflags & 0x80u) != 0;
    o->beltOn = E.beltOn; o->beltOnT = E.beltOnT; o->tunnelDoor = E.tunnelDoor != NULL; o->tunnelDoorOpen = E.tunnelDoor ? E.tunnelDoor->openPosition > 0.3f : 0;
    o->distractOn = E.distractOn; o->distractT = E.distractT; o->distractN = E.distractN; o->distractEnd = E.distractEnd; o->orderLine = E.orderLine;
    o->onBelt = E.onBelt; o->hops = E.hops; o->rideTicks = E.rideTicks; o->dropped = E.dropped; o->dropT = E.dropT; o->rideZ0 = E.rideZ0; o->rideZ1 = E.rideZ1; o->landFeet = E.landF;
    o->runway = E.runway; o->runwayT = E.runwayT; o->runwayBy = E.runwayBy; o->pursuitOn = E.pursuitOn; o->spawned = E.spawned; o->live = pLive(); o->liveMax = E.liveMax;
    o->emerged = E.emerged; o->approached = E.approached; o->engaged = E.engaged; o->slotsMin = E.slotsMin; o->spawnFails = E.spawnFails; o->chased = E.chased;
    o->clockOn = E.clockOn; o->clockShown = E.clockShown && (clock_drawn_flag & ~(4 | 8)) == 0;   /* the stock damage flash (8) and the pause watch (4) hide it for a moment */ o->remain = E.lastRemain; o->shadow = E.shadow; o->stalls = E.stalls;
    o->zero = E.zero; o->zeroT = E.zeroT; o->exploded = E.exploded; o->exitBlasts = E.exitBlasts; o->surround = E.surround; o->bondDead = E.bondDead; o->bondDeadT = E.bondDeadT;
}

/* ------------------------------------------------------------------ drawing (own quads, stock texture 915) */
enum { EM_SHADE, EM_STEEL, EM_N };
static sImageTableEntry s_tex[EM_N];
static s32 s_texLod[EM_N];
#define ES_MAXQ 1200
typedef struct { f32 p[4][3]; f32 st[4][2]; u8 c[4][3]; u8 mat; } EsQuad;
static EsQuad s_q[ES_MAXQ];
static s32 s_nq;
static void q4c(const f32 a[3], const f32 b[3], const f32 c[3], const f32 d[3], const u8 col[3], s32 mat, f32 su, f32 tv)
{
    EsQuad *q; s32 v;
    f32 ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = d[0] - a[0], vy = d[1] - a[1], vz = d[2] - a[2];
    f32 nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx, l = sqrtf(nx * nx + ny * ny + nz * nz), k;
    if (s_nq >= ES_MAXQ) return;
    q = &s_q[s_nq++];
    memcpy(q->p[0], a, 12); memcpy(q->p[1], b, 12); memcpy(q->p[2], c, 12); memcpy(q->p[3], d, 12);
    /* a soft fixed light: tops bright, faces by their facing (double sided: |n|) */
    if (l < 1e-6f) l = 1.0f;
    k = 0.55f + 0.45f * fabsf(ny / l) * (ny >= 0 ? 1.0f : 0.5f) + 0.18f * fabsf(nx / l) - 0.08f * fabsf(nz / l);
    if (k > 1.0f) k = 1.0f;
    for (v = 0; v < 4; v++) { q->c[v][0] = (u8)(col[0] * k); q->c[v][1] = (u8)(col[1] * k); q->c[v][2] = (u8)(col[2] * k); }
    q->st[0][0] = 0; q->st[0][1] = 0; q->st[1][0] = su; q->st[1][1] = 0; q->st[2][0] = su; q->st[2][1] = tv; q->st[3][0] = 0; q->st[3][1] = tv;
    q->mat = (u8)mat;
}
/* an axis box (auth): x0..x1, y0..y1, z0..z1 (5 faces: no bottom) */
static void box(f32 x0, f32 x1, f32 y0, f32 y1, f32 z0, f32 z1, const u8 col[3], s32 mat)
{
    f32 a[3], b[3], c[3], d[3];
#define P(v, X, Y, Z) (v[0] = X, v[1] = Y, v[2] = Z)
    P(a, x0, y1, z0); P(b, x1, y1, z0); P(c, x1, y1, z1); P(d, x0, y1, z1); q4c(a, b, c, d, col, mat, (x1 - x0) * 1.5f, (z1 - z0) * 1.5f);
    P(a, x0, y1, z0); P(b, x1, y1, z0); P(c, x1, y0, z0); P(d, x0, y0, z0); q4c(a, b, c, d, col, mat, (x1 - x0) * 1.5f, (y1 - y0) * 1.5f);
    P(a, x0, y1, z1); P(b, x1, y1, z1); P(c, x1, y0, z1); P(d, x0, y0, z1); q4c(a, b, c, d, col, mat, (x1 - x0) * 1.5f, (y1 - y0) * 1.5f);
    P(a, x0, y1, z0); P(b, x0, y1, z1); P(c, x0, y0, z1); P(d, x0, y0, z0); q4c(a, b, c, d, col, mat, (z1 - z0) * 1.5f, (y1 - y0) * 1.5f);
    P(a, x1, y1, z0); P(b, x1, y1, z1); P(c, x1, y0, z1); P(d, x1, y0, z0); q4c(a, b, c, d, col, mat, (z1 - z0) * 1.5f, (y1 - y0) * 1.5f);
#undef P
}
/* an upright cylinder (8 sides) with a domed top (an octagon) */
static void cyl(f32 x, f32 z, f32 r, f32 y0, f32 y1, const u8 col[3], s32 mat)
{
    f32 a[3], b[3], c[3], d[3], px[8], pz[8];
    s32 i;
    for (i = 0; i < 8; i++) { f32 t = i * 0.785398f + 0.3927f; px[i] = x + cosf(t) * r; pz[i] = z + sinf(t) * r; }
    for (i = 0; i < 8; i++) {
        s32 j = (i + 1) & 7;
        a[0] = px[i]; a[1] = y1; a[2] = pz[i]; b[0] = px[j]; b[1] = y1; b[2] = pz[j];
        c[0] = px[j]; c[1] = y0; c[2] = pz[j]; d[0] = px[i]; d[1] = y0; d[2] = pz[i];
        q4c(a, b, c, d, col, mat, r * 1.2f, (y1 - y0) * 1.5f);
    }
    {   /* the shoulder: a smaller octagon a little higher, joined to the rim */
        f32 qx[8], qz[8], ys = y1 + r * 0.45f;
        for (i = 0; i < 8; i++) { f32 t = i * 0.785398f + 0.3927f; qx[i] = x + cosf(t) * r * 0.45f; qz[i] = z + sinf(t) * r * 0.45f; }
        for (i = 0; i < 8; i++) {
            s32 j = (i + 1) & 7;
            a[0] = px[i]; a[1] = y1; a[2] = pz[i]; b[0] = px[j]; b[1] = y1; b[2] = pz[j];
            c[0] = qx[j]; c[1] = ys; c[2] = qz[j]; d[0] = qx[i]; d[1] = ys; d[2] = qz[i];
            q4c(a, b, c, d, col, mat, r, r);
        }
        a[0] = qx[0]; a[1] = ys; a[2] = qz[0]; b[0] = qx[1]; b[1] = ys; b[2] = qz[1]; c[0] = qx[2]; c[1] = ys; c[2] = qz[2]; d[0] = qx[3]; d[1] = ys; d[2] = qz[3];
        q4c(a, b, c, d, col, mat, r, r);
        a[0] = qx[0]; a[2] = qz[0]; b[0] = qx[3]; b[2] = qz[3]; c[0] = qx[4]; c[2] = qz[4]; d[0] = qx[7]; d[2] = qz[7];
        q4c(a, b, c, d, col, mat, r, r);
        a[0] = qx[4]; a[2] = qz[4]; b[0] = qx[5]; b[2] = qz[5]; c[0] = qx[6]; c[2] = qz[6]; d[0] = qx[7]; d[2] = qz[7];
        q4c(a, b, c, d, col, mat, r, r);
    }
}
static void buildCart(void)
{
    static const u8 cFrame[3] = { 92, 98, 104 }, cBed[3] = { 120, 112, 96 }, cWheel[3] = { 34, 34, 36 }, cHandle[3] = { 150, 40, 30 };
    static const u8 cCyl[2][3] = { { 92, 128, 112 }, { 104, 120, 150 } }, cValve[3] = { 196, 176, 90 }, cBand[3] = { 210, 210, 200 };
    f32 x = E.cx, z = E.cz, hx = FACEND_ESC_CART_HX, hz = FACEND_ESC_CART_HZ, fy = HALL;
    s32 i, j;
    /* wheels (castors), the chassis rails, the bed */
    for (i = 0; i < 4; i++) {
        f32 wx = x + ((i & 1) ? hx - 4.0f : -hx + 4.0f), wz = z + ((i & 2) ? hz - 2.5f : -hz + 2.5f);
        box(wx - 2.6f, wx + 2.6f, fy, fy + 5.0f, wz - 1.2f, wz + 1.2f, cWheel, EM_SHADE);
        box(wx - 1.0f, wx + 1.0f, fy + 5.0f, fy + 7.0f, wz - 1.0f, wz + 1.0f, cFrame, EM_STEEL);
    }
    box(x - hx, x + hx, fy + 7.0f, fy + 9.0f, z - hz, z + hz, cFrame, EM_STEEL);
    box(x - hx + 0.5f, x + hx - 0.5f, fy + 9.0f, fy + 10.0f, z - hz + 0.5f, z + hz - 0.5f, cBed, EM_STEEL);
    /* the low side rails that hold the cylinders */
    box(x - hx, x + hx, fy + 10.0f, fy + 18.0f, z - hz, z - hz + 1.2f, cFrame, EM_STEEL);
    box(x - hx, x + hx, fy + 10.0f, fy + 18.0f, z + hz - 1.2f, z + hz, cFrame, EM_STEEL);
    box(x - hx, x - hx + 1.2f, fy + 10.0f, fy + 18.0f, z - hz, z + hz, cFrame, EM_STEEL);
    /* the push handle at the east end (the side Bond pushes from) */
    box(x + hx - 1.5f, x + hx, fy + 10.0f, fy + 30.0f, z - hz, z - hz + 1.5f, cFrame, EM_STEEL);
    box(x + hx - 1.5f, x + hx, fy + 10.0f, fy + 30.0f, z + hz - 1.5f, z + hz, cFrame, EM_STEEL);
    box(x + hx - 0.5f, x + hx + 2.5f, fy + 28.0f, fy + 31.0f, z - hz, z + hz, cHandle, EM_SHADE);
    /* six gas cylinders, two rows of three, banded, brass valves */
    for (i = 0; i < 3; i++) for (j = 0; j < 2; j++) {
        f32 px = x - hx + 7.0f + i * 10.5f, pz = z + (j ? 4.8f : -4.8f);
        const u8 *cc = cCyl[(i + j) & 1];
        cyl(px, pz, 4.4f, fy + 10.0f, fy + 32.0f, cc, EM_STEEL);
        cyl(px, pz, 4.5f, fy + 24.0f, fy + 25.5f, cBand, EM_SHADE);
        box(px - 0.9f, px + 0.9f, fy + 33.5f, fy + 36.5f, pz - 0.9f, pz + 0.9f, cValve, EM_SHADE);
        box(px - 2.0f, px + 2.0f, fy + 36.5f, fy + 37.3f, pz - 0.5f, pz + 0.5f, cValve, EM_SHADE);
    }
    /* the strap across the cylinders */
    box(x - hx + 1.0f, x + hx - 2.0f, fy + 21.0f, fy + 22.6f, z - hz + 0.2f, z - hz + 0.8f, cHandle, EM_SHADE);
    box(x - hx + 1.0f, x + hx - 2.0f, fy + 21.0f, fy + 22.6f, z + hz - 0.8f, z + hz - 0.2f, cHandle, EM_SHADE);
}
static void buildPanel(void)
{   /* a free-standing control pedestal (the south wall's tiles stand proud of the floor's edge): post, console, face north */
    static const u8 cBox[3] = { 120, 124, 120 }, cDark[3] = { 40, 40, 44 }, cYel[3] = { 220, 180, 30 }, cRed[3] = { 210, 30, 24 }, cGrn[3] = { 40, 200, 60 }, cLamp0[3] = { 70, 30, 20 };
    f32 x = FACEND_ESC_BTN_X, zc = FACEND_ESC_BTN_Z, fy = HALL, zb = zc - 4.0f, zf = zc + 3.0f;
    u8 lamp[3]; s32 on = E.btnPressed, blink = !on && facend_p4_exit_mode() == 2 && ((E.absT / 20) & 1);
    box(x - 7.5f, x + 7.5f, fy, fy + 1.5f, zb - 1.0f, zf + 1.0f, cDark, EM_SHADE);                    /* the foot plate */
    box(x - 2.5f, x + 2.5f, fy + 1.5f, fy + 28.0f, zc - 2.5f, zc + 1.5f, cBox, EM_STEEL);              /* the post */
    box(x - 6.5f, x + 6.5f, fy + 28.0f, fy + 43.0f, zb, zf, cBox, EM_STEEL);                           /* the console */
    box(x - 5.5f, x + 5.5f, fy + 29.0f, fy + 42.0f, zf, zf + 0.3f, cYel, EM_SHADE);                    /* the yellow face */
    box(x - 3.8f, x + 3.8f, fy + 31.0f, fy + 39.0f, zf + 0.3f, zf + 0.6f, cDark, EM_SHADE);            /* the black ring */
    box(x - 2.6f, x + 2.6f, fy + 32.2f, fy + 37.8f, zf + 0.6f, zf + (on ? 1.0f : 2.4f), on ? cGrn : cRed, EM_SHADE);   /* the mushroom button (pressed in) */
    memcpy(lamp, on ? cGrn : blink ? cRed : cLamp0, 3);
    box(x - 1.4f, x + 1.4f, fy + 43.0f, fy + 45.4f, zc - 1.4f, zc + 1.4f, lamp, EM_SHADE);             /* the status lamp on top */
    box(x - 0.8f, x + 0.8f, fy + 1.5f, fy + 28.0f, zb - 0.6f, zb + 1.0f, cDark, EM_SHADE);            /* the cable conduit */
}
static s16 s16c(f32 v) { if (v > 32767.0f) v = 32767.0f; if (v < -32768.0f) v = -32768.0f; return (s16)(v + (v >= 0 ? 0.5f : -0.5f)); }
static Gfx *emit(Gfx *gdl, const f32 o[3], f32 k, s32 mat)
{
    s32 i = 0;
    while (i < s_nq) {
        s32 idx[4], n = 0, j, v, m;
        Vtx *vt;
        for (; i < s_nq && n < 4; i++) if (s_q[i].mat == mat) idx[n++] = i;
        if (!n) break;
        if (!(vt = dynAllocateVertices(n * 4))) break;
        for (j = 0; j < n; j++) for (v = 0; v < 4; v++) {
            Vtx *q = &vt[j * 4 + v];
            const EsQuad *s = &s_q[idx[j]];
            s32 a;
            for (a = 0; a < 3; a++) q->v.ob[a] = s16c((s->p[v][a] * k - o[a]) * ES_FXS);
            q->v.flag = 0;
            q->v.tc[0] = s16c(s->st[v][0] * 32.0f); q->v.tc[1] = s16c(s->st[v][1] * 32.0f);
            q->v.cn[0] = s->c[v][0]; q->v.cn[1] = s->c[v][1]; q->v.cn[2] = s->c[v][2]; q->v.cn[3] = 0xff;
        }
        gSPVertex(gdl++, osVirtualToPhysical(vt), n * 4, 0);
        for (m = 0; m < n; m++) gSP2Triangles(gdl++, m * 4, m * 4 + 1, m * 4 + 2, 0, m * 4, m * 4 + 2, m * 4 + 3, 0);
    }
    return gdl;
}
/* ------------------------------------------------------------------ GM-24: the film roll-cage cart model */
/* Optional Data/Models/facend_cart.obj (deck, castors, push handles, a bar cage up to FACEND_ESC_CART_H and the
 * cargo; materials cart_base / canister_side / canister_caps). nogescan: this branch ships NO such model (the old
 * one was built from a GoldenEye: Source prop), so the procedural cart (buildCart: own geometry, six banded gas
 * cylinders, stock texture 915) is the cart; an own OBJ dropped in later is picked up here. AUTH units around the
 * footprint centre on the floor, +x = the push end. Built ONCE into static display lists in host memory (one per
 * material, 16-vertex batches); a frame costs one matrix plus the state and four gSPDisplayList calls of the dyn pool,
 * however dense the mesh. Textures: own BMPs (port_modeltex.c, CI4/CI8 inside TMEM), loaded into the model pool.
 * No file -> the procedural quad cart below (buildCart). */
#define CM_MATS 4
#define CM_FX   16.0f      /* Vtx = auth x 16 */
#define CM_LIFT 0.04f      /* the castors' lowest faces just clear the floor plane (no z-fight, no visible gap) */
static const char *const kCmTex[CM_MATS] = { "cart_base", "canister_side", "canister_caps", NULL };
static struct {
    s32 tried, ok, tris, verts, loads, texNum[CM_MATS], texW[CM_MATS], texH[CM_MATS], matTris[CM_MATS], texLog, drawLog;
    Gfx *dl[CM_MATS]; sImageTableEntry img[CM_MATS]; f32 lo[3], hi[3];
} CM;
extern void *portAllocHigh(u32 size);
extern const char *portRootPath(const char *name);
extern s32 portModelTexBmp(const char *name, s32 fmt, s32 *w, s32 *h);
extern struct texpool *portModelTexPool(void);
extern void *malloc(size_t);
extern void free(void *);
extern double strtod(const char *, char **);
extern long strtol(const char *, char **, int);
static s16 s16c(f32 v);
static void cmLoad(void)
{
    FILE *f;
    char line[256];
    f32 *v = NULL, *vt = NULL; s32 *fc = NULL;   /* fc: per triangle mat, v0 t0 v1 t1 v2 t2 */
    s32 nv = 0, nt = 0, nf = 0, capv = 16384, capt = 16384, capf = 16384, mat = 3, m, i;
    CM.tried = 1;
    f = fopen(portRootPath("Data/Models/facend_cart.obj"), "r");
    if (!f) { printf(FE ": cart model: no Data/Models/facend_cart.obj - the procedural cart (built in)\n"); return; }
    v = (f32 *)malloc(sizeof(f32) * 6 * capv); vt = (f32 *)malloc(sizeof(f32) * 2 * capt); fc = (s32 *)malloc(sizeof(s32) * 7 * capf);
    for (i = 0; i < 3; i++) { CM.lo[i] = 1e9f; CM.hi[i] = -1e9f; }
    while (v && vt && fc && fgets(line, sizeof line, f)) {
        char *q = line, *e;
        if (q[0] == 'v' && q[1] == ' ') {
            if (nv >= capv) break;
            q += 2;
            for (i = 0; i < 6; i++) { f32 x = (f32)strtod(q, &e); if (e == q) x = 1.0f; v[nv * 6 + i] = x; q = e; }
            for (i = 0; i < 3; i++) { if (v[nv * 6 + i] < CM.lo[i]) CM.lo[i] = v[nv * 6 + i]; if (v[nv * 6 + i] > CM.hi[i]) CM.hi[i] = v[nv * 6 + i]; }
            nv++;
        } else if (q[0] == 'v' && q[1] == 't') {
            if (nt >= capt) break;
            q += 3; vt[nt * 2] = (f32)strtod(q, &e); q = e; vt[nt * 2 + 1] = (f32)strtod(q, &e); nt++;
        } else if (!strncmp(q, "usemtl ", 7)) {
            q += 7; mat = 3;
            for (m = 0; m < CM_MATS - 1; m++) { size_t l = strlen((const void *)kCmTex[m]); if (!strncmp(q, kCmTex[m], l) && (q[l] <= ' ')) mat = m; }
        } else if (q[0] == 'f' && q[1] == ' ') {
            s32 k;
            if (nf >= capf) break;
            q += 2; fc[nf * 7] = mat;
            for (k = 0; k < 3; k++) {
                s32 a = (s32)strtol(q, &e, 10), t = 0;
                if (e == q) break;
                q = e;
                if (*q == '/') { q++; t = (s32)strtol(q, &e, 10); q = e; }
                while (*q && *q != ' ' && *q != '\t' && *q != '\n' && *q != '\r') q++;
                fc[nf * 7 + 1 + k * 2] = a - 1; fc[nf * 7 + 2 + k * 2] = t - 1;
            }
            if (k == 3) nf++;
        }
    }
    fclose(f);
    if (!v || !vt || !fc || nv == 0 || nf == 0 || nv >= capv || nt >= capt || nf >= capf) {
        printf(FE ": cart model: unreadable (%d verts, %d tris) - the procedural cart\n", nv, nf);
        free(v); free(vt); free(fc); return;
    }
    for (m = 0; m < CM_MATS; m++) {
        s32 own = 0, nb = 0, cap, t;
        Vtx *vb; Gfx *g;
        for (t = 0; t < nf; t++) own += fc[t * 7] == m;
        CM.matTris[m] = own;
        if (!own) continue;
        if (kCmTex[m]) {
            CM.texNum[m] = portModelTexBmp(kCmTex[m], 0, &CM.texW[m], &CM.texH[m]);
            if (!CM.texNum[m]) printf(FE ": cart model: %s.bmp unavailable - untextured\n", kCmTex[m]);
        }
        vb = (Vtx *)portAllocHigh((u32)(own * 3 + 16) * sizeof(Vtx));
        cap = own * 2 + 8;
        g = (Gfx *)portAllocHigh((u32)cap * sizeof(Gfx));
        if (!vb || !g) { printf(FE ": cart model: out of memory\n"); free(v); free(vt); free(fc); return; }
        CM.dl[m] = g;
        t = 0;
        while (t < nf) {   /* one batch: up to 16 distinct corners, then its triangles */
            s32 key[16][2], nk = 0, first = t, last, k, j;
            Vtx *batch = vb + nb;
            for (; t < nf; t++) {
                s32 need = 0;
                if (fc[t * 7] != m) continue;
                for (j = 0; j < 3; j++) {
                    for (k = 0; k < nk; k++) if (key[k][0] == fc[t * 7 + 1 + j * 2] && key[k][1] == fc[t * 7 + 2 + j * 2]) break;
                    if (k == nk) need++;
                }
                if (nk + need > 16) break;
                for (j = 0; j < 3; j++) {
                    s32 a = fc[t * 7 + 1 + j * 2], b = fc[t * 7 + 2 + j * 2], c;
                    Vtx *o;
                    const f32 *p;
                    for (k = 0; k < nk; k++) if (key[k][0] == a && key[k][1] == b) break;
                    if (k < nk) continue;
                    o = &vb[nb + nk]; p = &v[a * 6];
                    o->v.ob[0] = s16c(p[0] * CM_FX); o->v.ob[1] = s16c((p[1] + CM_LIFT) * CM_FX); o->v.ob[2] = s16c(p[2] * CM_FX);
                    o->v.flag = 0;
                    if (b >= 0 && b < nt && CM.texNum[m]) {
                        o->v.tc[0] = s16c(vt[b * 2] * CM.texW[m] * 32.0f); o->v.tc[1] = s16c((1.0f - vt[b * 2 + 1]) * CM.texH[m] * 32.0f);
                    } else { o->v.tc[0] = 0; o->v.tc[1] = 0; }
                    for (c = 0; c < 3; c++) { f32 x = p[3 + c] * 255.0f; o->v.cn[c] = (u8)(x < 0 ? 0 : x > 255 ? 255 : x + 0.5f); }
                    o->v.cn[3] = 0xff;
                    key[nk][0] = a; key[nk][1] = b; nk++;
                }
            }
            last = t;
            if (!nk) break;
            gSPVertex(g++, batch, nk, 0); CM.loads++;
            for (k = first; k < last; k++) {
                s32 idx[3];
                if (fc[k * 7] != m) continue;
                for (j = 0; j < 3; j++) {
                    s32 a = fc[k * 7 + 1 + j * 2], b = fc[k * 7 + 2 + j * 2], c;
                    for (c = 0; c < nk; c++) if (key[c][0] == a && key[c][1] == b) break;
                    idx[j] = c;
                }
                gSP1Triangle(g++, idx[0], idx[1], idx[2], 0); CM.tris++;
            }
            nb += nk;
        }
        gSPEndDisplayList(g++);
        CM.verts += nb;
        if (g - CM.dl[m] > cap) printf(FE ": cart model: WARNING: display list overrun (%d > %d)\n", (s32)(g - CM.dl[m]), cap);
    }
    free(v); free(vt); free(fc);
    CM.ok = CM.tris > 0;
    printf(FE ": cart model: Data/Models/facend_cart.obj - %d tris, %d vertices, %d loads (base %d, canister wall %d, lids %d, cage %d), "
           "extent x %.2f .. %.2f, y %.2f .. %.2f, z %.2f .. %.2f auth (hitbox %.1f x %.1f, height %.1f)\n",
           CM.tris, CM.verts, CM.loads, CM.matTris[0], CM.matTris[1], CM.matTris[2], CM.matTris[3], CM.lo[0], CM.hi[0], CM.lo[1], CM.hi[1], CM.lo[2], CM.hi[2],
           FACEND_ESC_CART_HX * 2.0f, FACEND_ESC_CART_HZ * 2.0f, FACEND_ESC_CART_H);
}
/* the texture of material m in the model pool (loaded on first use, again after a pool reset); 0 = untextured */
static s32 cmTex(s32 m)
{
    struct texpool *pool = portModelTexPool();
    struct tex *t;
    if (!CM.texNum[m] || !pool) return 0;
    t = texFindInPool(CM.texNum[m], pool);
    if (!t) { s32 w = CM.texNum[m]; texLoad(&w, pool); t = texFindInPool(CM.texNum[m], pool); }
    if (!t) { if (!(CM.texLog & (1 << m))) { CM.texLog |= 1 << m; printf(FE ": cart model: texture %#x not in the model pool - untextured\n", CM.texNum[m]); } return 0; }
    memset(&CM.img[m], 0, sizeof CM.img[m]);
    CM.img[m].index = osVirtualToPhysical(t->data);
    CM.img[m].width = t->width; CM.img[m].height = t->height; CM.img[m].format = t->gbiformat; CM.img[m].depth = t->depth;
    CM.img[m].flagsS = m == 1 ? G_TX_WRAP : G_TX_CLAMP; CM.img[m].flagsT = G_TX_CLAMP;
    return 1;
}
/* the cart at (E.cx, floor, E.cz) in room `room`: o = the room's position, k = world per auth */
static Gfx *cmDraw(Gfx *gdl, s32 room, const f32 o[3], f32 k)
{
    f32 mf[4][4], fy = 0, floorA = HALL;
    Mtx *mt;
    s32 i, j, m;
    StandTile *t = tileAt(E.cx, HALL, E.cz, &fy);
    if (t && fabsf(fy / sc() - HALL) < 4.0f) floorA = fy / sc();
    if (!(mt = dynAllocateMatrix())) return gdl;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) mf[i][j] = i == j ? 1.0f : 0.0f;
    mf[0][0] = mf[1][1] = mf[2][2] = k / CM_FX;
    mf[3][0] = E.cx * k - o[0]; mf[3][1] = floorA * k - o[1]; mf[3][2] = E.cz * k - o[2];
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4])mt);
    if (!CM.drawLog) { CM.drawLog = 1; printf(FE ": cart model drawn: room %d, floor %.2f auth (hall %.2f), wheels at %.2f\n", room, floorA, HALL, floorA + CM.lo[1] + CM_LIFT); }
    gdl = applyRoomMatrixToDisplayList(gdl, room);
    gSPMatrix(gdl++, osVirtualToPhysical(mt), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_NOPUSH);
    for (m = 0; m < CM_MATS; m++) {
        if (!CM.dl[m]) continue;
        gDPPipeSync(gdl++);
        if (cmTex(m)) {
            texSelect(&gdl, &CM.img[m], 1, 1, 0);
            gDPSetCombineLERP(gdl++, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE);
            gDPSetTextureFilter(gdl++, G_TF_BILERP);
            gDPSetTexturePersp(gdl++, G_TP_PERSP);
        } else {
            gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
            gDPSetCombineLERP(gdl++, 0, 0, 0, SHADE, 0, 0, 0, SHADE, 0, 0, 0, SHADE, 0, 0, 0, SHADE);
        }
        gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
        gSPClearGeometryMode(gdl++, G_LIGHTING | G_TEXTURE_GEN | G_CULL_BOTH | G_FOG);
        gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER | G_CULL_BACK);
        gSPDisplayList(gdl++, CM.dl[m]);
    }
    return gdl;
}
/* the cart's state for the checks */
void facend_esc_cart_model(s32 *ok, s32 *tris, f32 lo[3], f32 hi[3])
{
    s32 i;
    if (!CM.tried) cmLoad();
    if (ok) *ok = CM.ok;
    if (tris) *tris = CM.tris;
    for (i = 0; i < 3; i++) { if (lo) lo[i] = CM.lo[i]; if (hi) hi[i] = CM.hi[i]; }
}
Gfx *facend_esc_draw(Gfx *gdl, s32 room)
{
    f32 o[3], k, mf[4][4];
    s32 i, j, mat, cart = 0, panel = 0, cartRoom = FACEND_ROOM(66);
    Mtx *m;
    if (!live() || facend_phase() == FACEND_PHASE_IDLE) return gdl;
    { StandTile *t = tileAt(E.cx, HALL, E.cz, NULL); if (t) cartRoom = t->room; }
    if (room != cartRoom && room != FACEND_ROOM(66)) return gdl;
    k = get_room_data_float2() * get_room_data_float1();
    if (k <= 0.0f) return gdl;
    s_nq = 0;
    if (!CM.tried) cmLoad();
    if (room == cartRoom) { if (!CM.ok) buildCart(); cart = 1; }   /* GM-24: the model cart, else the procedural one */
    if (room == FACEND_ROOM(66)) { buildPanel(); panel = 1; }
    if (s_nq >= ES_MAXQ && !E.qFullLog) { E.qFullLog = 1; printf(FE ": WARNING: the quad buffer is full (%d)\n", s_nq); }
    if (cart && !E.qLog) { E.qLog = 1; printf(FE ": draw: %d quads (cart%s)\n", s_nq, panel ? " + panel" : ""); }
    if (!s_nq && !(cart && CM.ok)) return gdl;
    if (!s_tex[EM_STEEL].index) { s_tex[EM_STEEL].index = 915; s_tex[EM_STEEL].width = s_tex[EM_STEEL].height = 64; s_tex[EM_STEEL].format = G_IM_FMT_RGBA; s_tex[EM_STEEL].depth = G_IM_SIZ_16b; s_texLod[EM_STEEL] = 0; }
    o[0] = ptr_bgdata_room_fileposition_list[room].pos.x; o[1] = ptr_bgdata_room_fileposition_list[room].pos.y; o[2] = ptr_bgdata_room_fileposition_list[room].pos.z;
    if (!(m = dynAllocateMatrix())) return gdl;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) mf[i][j] = i == j ? 1.0f : 0.0f;
    mf[0][0] = mf[1][1] = mf[2][2] = 1.0f / ES_FXS;
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4])m);
    gdl = bgScissorCurrentPlayerViewDefault(gdl);
    gdl = applyRoomMatrixToDisplayList(gdl, room);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_NOPUSH);
    for (mat = EM_N - 1; mat >= 0; mat--) {
        for (i = 0; i < s_nq; i++) if (s_q[i].mat == mat) break;
        if (i >= s_nq) continue;
        gDPPipeSync(gdl++);
        if (mat == EM_STEEL) {
            if (!s_texLod[mat]) {
                struct tex *t;
                texLoad((s32 *)&s_tex[mat], NULL);
                t = texFindInPool(915, NULL);
                if (t) { s_tex[mat].width = t->width; s_tex[mat].height = t->height; s_tex[mat].format = t->gbiformat; s_tex[mat].depth = t->depth; if (t->maxlod > 1) s_tex[mat].level = (u8)t->maxlod; }
                s_texLod[mat] = 1;
                printf(FE ": texture 915 %s\n", t ? "in the stage pool" : "NOT in the pool");
            }
            texSelect(&gdl, &s_tex[mat], 1, 1, 0);
            gDPSetCombineLERP(gdl++, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE);
            gDPSetTextureFilter(gdl++, G_TF_BILERP);
            gDPSetTexturePersp(gdl++, G_TP_PERSP);
        } else {
            gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
            gDPSetCombineLERP(gdl++, 0, 0, 0, SHADE, 0, 0, 0, SHADE, 0, 0, 0, SHADE, 0, 0, 0, SHADE);
        }
        gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
        gSPClearGeometryMode(gdl++, G_LIGHTING | G_TEXTURE_GEN | G_CULL_BOTH | G_FOG);
        gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
        gdl = emit(gdl, o, k, mat);
    }
    if (cart && CM.ok) gdl = cmDraw(gdl, room, o, k);
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    if (cart) E.cartDraws++;
    if (panel) E.btnDraws++;
    return gdl;
}

/* GM-26: the squad's hooks */
s32 facend_esc_riding(void) { return E.onBelt || E.drop || E.dropped || E.runway; }
s32 facend_esc_distracting(void) { return E.distractOn; }
/* GM-28 #9: Bond pressed the conveyor button and the soldiers' look round at the noise is over */
s32 facend_esc_fire_free(void) { return E.btnPressed && !E.distractOn; }
s32 facend_esc_btn_pressed(void) { return E.btnPressed; }
