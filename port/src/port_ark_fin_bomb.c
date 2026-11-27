/* Facility Finale GM-19 (FINALE_SPEC 5.8): the 6-minute bomb event between package 3 and package 4. See
 * port_ark_fin_bomb.h. Runtime only; the stock setup and the ROM are untouched. Coordinates are auth units (the
 * Facility placement of port_ark_setup.c, world = auth * get_room_data_float2()). The target tank and its faces are
 * read from the live gas-tank props and probed on the live floor (never hard-coded beyond the search point). */
#include <stdio.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern float atan2f(float, float);
extern float sqrtf(float);
extern float fabsf(float);
extern float sinf(float);
extern float cosf(float);
#include "bondtypes.h"
#include "bondconstants.h"
#include "snd.h"
#include "game/chr.h"
#include "game/chrai.h"
#include "game/player.h"
#include "game/bondview.h"
#include "game/propobj.h"
#include "game/stan.h"
#include "game/bg.h"
#include "game/dyn.h"
#include "game/gun.h"
#include "game/bgroomtrans.h"
#include "game/matrixmath.h"
#include "game/explosion.h"
#include "game/glass.h"
#include "port_ark_geo.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_bomb.h"
#include "port_bomb6m.h"

extern f32 get_room_data_float2(void);
extern s32 portArkLive(void);
extern s32 portArkFull(void);
extern s32 getPlayerCount(void);
extern s32 lvlGetControlsLockedFlag(void);
extern int bondinvAddInvItem(ITEM_IDS item);
extern int bondinvHasInvItem(ITEM_IDS item);
extern void give_cur_player_ammo(s32, s32);
extern ALBank *g_musicSfxBufferPtr;
extern s32 g_GlobalTimer;
extern Mtx *dynAllocateMatrix(void);
extern void matrix_4x4_f32_to_s32(f32 mf[4][4], s32 ms[4][4]);
extern void weaponLoadProjectileModels(s32 item);
extern s32 portBomb6mInfo(const struct WeaponObjRecord *w, s32 *remain, s32 *state, s32 *presses);
extern s32 portBomb6mDetonating(void);

#define FB "ark: facend: bomb"
#define TPS 60
#define FB_HALL ((f32)ARK_DY)
#define FB_FXS 8.0f

/* the film beats of this event, in Rudi's order (t888u-t891u). Own wording for every beat (not the film's script
 * text); edit here. */
static const char *const kLine[FBL_N] = {
    "",
    "Trevelyan: That's our cue, James - the party's starting!\n",            /* FBL_CLOSING  the glass is down */
    "Bond: Save me a seat at the bar!\n",                                      /* FBL_PINT */
    "Ourumov: Colonel Ourumov speaking! Drop your weapons and come out!\n",    /* FBL_COMEOUT  Bond on his way to the tank */
    "Bond: Never heard that one before.\n",                                    /* FBL_ORIGINAL */
    "Bond: Alec, mind the door - it's getting breezy in here!\n",              /* FBL_DRAFT    the door blast */
    "Bond: Alec?\n",                                                           /* FBL_ALECQ    the storm comes in */
    "Trevelyan: Don't hold back, James!\n",                                    /* FBL_ENGLAND  right before the shot */
    "Ourumov: Cease fire! One stray round and the tanks go up!\n",             /* FBL_HOLD */
    "Ourumov: Final warning! Step out with your hands where I can see them...\n", /* FBL_LASTCHANCE */
    "Ourumov: Wait!\n",                                                        /* FBL_WAIT */
    "Ourumov: There is no way out for you.\n",                                 /* FBL_CANTWIN  after the execution */
    "",                                                                        /* FBL_TIMER3   (HUD bottom) */
};

#define FB_QN 8
#define FB_GAP 110   /* ticks between two queued lines */
static struct {
    s32 armed, gaveBomb, absT;
    /* the target */
    PropRecord *tank; s32 tankOk, tankRoom, tankTry; f32 tx, tz, mx, my, mz, nx, nz, sx, sz;
    s32 markerOn, markerOnT, markerDraws, markerBeforeGlass, glassDown, glassT;
    /* the gate */
    s32 blockEarly, blockSpot, allowed, lastHintT;
    /* the plant */
    struct WeaponObjRecord *w; s32 thrown, thrownT, planted, plantT, onTank, parentTank; f32 plantDist;
    s32 comeOutDone;
    /* the timer */
    s32 remain, switched, switchT, switchCd, pressBlocked, countdown;
    /* protections */
    s32 shield, shieldHits, tankBlocked, tanksStart, cdSeen;
    /* the nervous soldier's hit */
    PropRecord *hitTank; s32 tankHits, tankFx, tankFxT, tankIdx; f32 hx, hy, hz, hnx, hnz;
    /* lines */
    s32 qId[FB_QN], qDelay[FB_QN], qN, lastLineT; const char *qTxt[FB_QN];
    s32 order[24], nOrder, saidT[FBL_N];
} B;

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
static s32 propListed(PropRecord *p)
{
    PropRecord *q;
    if (!p) return 0;
    for (q = g_ActivePropsHead; q; q = q->next) if (q == p) return 1;
    return 0;
}
static s32 isTank(PropRecord *p) { return p && p->type == PROP_TYPE_OBJ && p->obj && p->obj->obj == PROP_GASTANK; }
static s32 countTanks(void)
{
    PropRecord *q; s32 n = 0;
    for (q = g_ActivePropsHead; q; q = q->next) if (isTank(q) && !(q->obj->state & PROPSTATE_DESTROYED)) n++;
    return n;
}

/* ------------------------------------------------------------------ lines */
void facend_bomb_say(s32 id, const char *line, s32 delay, const char *why)
{
    if (B.qN >= FB_QN) { printf(FB ": line queue full - %s dropped\n", line ? line : "?"); return; }
    B.qId[B.qN] = id; B.qTxt[B.qN] = line ? line : (id > 0 && id < FBL_N ? kLine[id] : ""); B.qDelay[B.qN] = delay; B.qN++;
    printf(FB ": line %d queued (%s, in %d ticks)\n", id, why ? why : "", delay);
}
static void sayNow(s32 id, const char *txt, const char *why)
{
    hudmsgTopShow((char *)txt);
    if (id > 0 && id < FBL_N && !B.saidT[id]) B.saidT[id] = B.absT + 1;
    if (B.nOrder < 24) B.order[B.nOrder++] = id;
    B.lastLineT = B.absT;
    printf(FB ": film line %d (%s): %s", id, why ? why : "", txt);
}
static void tickLines(s32 dt)
{
    s32 k;
    if (!B.qN) return;
    if (B.qDelay[0] > 0) B.qDelay[0] -= dt;   /* the head's own delay; every line keeps FB_GAP to the one before */
    if (B.qDelay[0] > 0 || (B.lastLineT && B.absT - B.lastLineT < FB_GAP)) return;
    sayNow(B.qId[0], B.qTxt[0], "queue");
    for (k = 1; k < B.qN; k++) { B.qId[k - 1] = B.qId[k]; B.qTxt[k - 1] = B.qTxt[k]; B.qDelay[k - 1] = B.qDelay[k]; }
    B.qN--;
}
s32 facend_bomb_said(s32 id) { return (id > 0 && id < FBL_N) ? B.saidT[id] : 0; }

/* ------------------------------------------------------------------ the target */
static void resolveTank(void)
{
    PropRecord *q, *best = NULL;
    f32 bd = 1e30f, s = sc();
    static const f32 kN[4][2] = { { 0.0f, -1.0f }, { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f } };   /* rear (south) face first */
    s32 k;
    if (B.tankOk || B.tankTry > 3) return;
    B.tankTry++;
    if (B.tankTry == 1) for (q = g_ActivePropsHead; q; q = q->next) if (isTank(q)) printf(FB ": gas tank at %.1f %.1f %.1f (room %d)%s\n", q->pos.x / s, q->pos.y / s, q->pos.z / s, q->stan ? (s32)q->stan->room : -1, (q->obj->state & PROPSTATE_DESTROYED) ? " destroyed" : "");
    for (q = g_ActivePropsHead; q; q = q->next) {
        f32 dx, dz, d;
        if (!isTank(q) || (q->obj->state & PROPSTATE_DESTROYED)) continue;
        dx = q->pos.x / s - FACEND_BOMB_TANK_X; dz = q->pos.z / s - FACEND_BOMB_TANK_Z; d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = q; }
    }
    if (!best || bd > 60.0f * 60.0f) { printf(FB ": no gas tank near the rear-right spot %.1f %.1f (best %.1f off) - try %d\n", FACEND_BOMB_TANK_X, FACEND_BOMB_TANK_Z, best ? sqrtf(bd) : -1.0f, B.tankTry); return; }
    B.tank = best; B.tx = best->pos.x / s; B.tz = best->pos.z / s;
    B.tankRoom = best->stan ? (s32)best->stan->room : (s32)best->rooms[0];
    for (k = 0; k < 4; k++) {   /* the first face with open floor for Bond in front of it */
        f32 nx = kN[k][0], nz = kN[k][1], fx = B.tx + nx * (FACEND_BOMB_TANK_R + FACEND_BOMB_STAND), fz = B.tz + nz * (FACEND_BOMB_TANK_R + FACEND_BOMB_STAND), fy = 0;
        StandTile *t = tileAt(fx, FB_HALL, fz, &fy);
        if (!t || fabsf(fy / s - FB_HALL) > 6.0f) continue;
        B.nx = nx; B.nz = nz; B.sx = fx; B.sz = fz;
        B.mx = B.tx + nx * (FACEND_BOMB_TANK_R + 0.6f); B.mz = B.tz + nz * (FACEND_BOMB_TANK_R + 0.6f); B.my = fy / s + FACEND_BOMB_MARK_UP;
        B.tankOk = 1;
        printf(FB ": target = the rear-right gas tank at %.1f %.1f (room %d, %.1f from the search point), face %s: marker %.1f %.1f %.1f, stand %.1f %.1f\n",
               B.tx, B.tz, B.tankRoom, sqrtf(bd), k == 0 ? "rear (south)" : k == 1 ? "east" : k == 2 ? "west" : "north", B.mx, B.my, B.mz, B.sx, B.sz);
        return;
    }
    printf(FB ": the rear-right tank has no open face - try %d\n", B.tankTry);
}

/* ------------------------------------------------------------------ state */
/* GM-25 (Rudi t917u): prop.c, before the stock propdef load. In Arkhangelsk the bottling room has ten gas tanks
 * (PROPDEF_GAS_RELEASING, model PROP_GASTANK, 2 rows of 5); the bound pad of one of them (2135.8/-1120.5, next to the
 * bomb's target tank) has no stand tile, so the stock load dropped that tank and the rear row had a gap. The tile
 * right below the pad is attached; the difficulty bits are not touched (all ten load on 007 already). */
static s32 s_fixedTanks;
extern s32 portArkSelected(void);
extern stagesetup g_CurrentSetup;
extern f32 get_room_data_float2(void);
void portArkPropdefFixTankPad(ObjectRecord *o)
{
    BoundPadRecord *bp;
    if (!o || !portArkSelected()) return;
    if (o->type != PROPDEF_GAS_RELEASING || o->obj != PROP_GASTANK) return;
    if (o->pad < 10000 || !g_CurrentSetup.boundpads) return;
    bp = &g_CurrentSetup.boundpads[getBoundPadNum(o->pad)];
    if (!bp->stan) {
        coord3d q = bp->pos; f32 fy = 0, k = get_room_data_float2(); StandTile *t;
        q.y += 40.0f * k;
        t = stanFindTileBelowPos(&q, NULL, &fy);
        printf(FB ": gas tank propdef pad %d: its bound pad at %.1f %.1f %.1f has no stand tile - %s\n", (s32)o->pad, bp->pos.x / k, bp->pos.y / k,
               bp->pos.z / k, t ? "tile found below it, attached (all ten tanks stand)" : "no tile below it either");
        if (t) { bp->stan = t; s_fixedTanks++; }
    }
}
void facend_bomb_reset(void)
{
    memset(&B, 0, sizeof B);
}
void facend_bomb_forget(void) { B.tank = NULL; B.w = NULL; B.hitTank = NULL; B.tankOk = 0; }
s32 facend_bomb_active(void) { return B.armed && live() && portBomb6mOn() && facend_phase() != FACEND_PHASE_IDLE; }
s32 facend_bomb_marker_on(void) { return B.markerOn; }
s32 facend_bomb_planted(void) { return B.planted; }
static s32 bombCount(void)   /* the reserve + the one loaded in Bond's hand */
{
    s32 n = get_ammo_count_for_weapon(ITEM_BOMBCASE);
    if (g_CurrentPlayer && getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_BOMBCASE && g_CurrentPlayer->hands[GUNRIGHT].weapon_ammo_in_magazine > 0)
        n += g_CurrentPlayer->hands[GUNRIGHT].weapon_ammo_in_magazine;
    return n;
}
s32 facend_bomb_available(void)
{
    if (!portBomb6mOn()) return 0;
    if (B.thrown || B.planted) return 1;
    return bondinvHasInvItem(ITEM_BOMBCASE) && bombCount() > 0;
}
void facend_bomb_arm(void)
{
    facend_bomb_reset();
    B.armed = 1;
    if (!live() || !portBomb6mOn()) { printf(FB ": armed, but the 6-minute bomb is off (stock bomb case)\n"); return; }
    weaponLoadProjectileModels(ITEM_BOMBCASE);
    if (!bondinvHasInvItem(ITEM_BOMBCASE)) bondinvAddInvItem(ITEM_BOMBCASE);
    if (bombCount() < 1) { give_cur_player_ammo(AMMO_BOMBCASE, 1); B.gaveBomb = 1; }
    B.tanksStart = countTanks();
    printf(FB ": armed (ark_finale): the 6-minute bomb in the inventory (ammo %d%s), placement locked until the glass is down, %d gas tank(s) protected\n",
           get_ammo_count_for_weapon(ITEM_BOMBCASE), B.gaveBomb ? ", given" : "", B.tanksStart);
}
void facend_bomb_glass_down(void)
{
    if (B.glassDown) return;
    B.glassDown = 1; B.glassT = B.absT;
    resolveTank();
    if (B.tankOk && !B.planted) { B.markerOn = 1; B.markerOnT = B.absT; printf(FB ": the glass is down - green marker on the rear-right tank\n"); }
    B.shield = 1;
    printf(FB ": Bond shielded from the glass break until the storm (the jumpers never hit him)\n");
    facend_bomb_say(FBL_CLOSING, NULL, 0, "the glass is down");
    facend_bomb_say(FBL_PINT, NULL, 0, "Bond's reply");
}
void facend_bomb_shield(s32 on, const char *why)
{
    if (B.shield == on) return;
    B.shield = on;
    printf(FB ": Bond's shield %s (%s)\n", on ? "ON" : "off", why ? why : "");
}
s32 facend_bomb_bond_shield(void)
{
    if (!B.armed || !B.shield || !live() || facend_phase() == FACEND_PHASE_IDLE) return 0;
    if (B.shieldHits++ < 6) printf(FB ": a hit on Bond during the film beat - no damage (%d)\n", B.shieldHits);
    return 1;
}
s32 facend_bomb_countdown(s32 on)
{
    if (on > 0) B.cdSeen = 1;   /* once Ourumov counts, the 3:00 switch stays open (a late press still works) */
    if (on >= 0 && B.countdown != on) { B.countdown = on; printf(FB ": countdown %s - the 3:00 switch is %s\n", on ? "running" : "over", on ? "open" : "still open"); }
    return B.countdown;
}

/* ------------------------------------------------------------------ the gate */
static s32 atMarker(f32 *dOut, f32 *cosOut)
{
    f32 bx, by, bz, dx, dz, d, along, yaw, lx, lz, mx, mz, md, c;
    if (!B.tankOk || !bondAuth(&bx, &by, &bz)) return 0;
    dx = bx - B.tx; dz = bz - B.tz; d = sqrtf(dx * dx + dz * dz);
    along = d > 0.01f ? (dx * B.nx + dz * B.nz) / d : 0.0f;
    mx = B.mx - bx; mz = B.mz - bz; md = sqrtf(mx * mx + mz * mz);
    yaw = g_CurrentPlayer->vv_theta * (M_TAU_F / 360.0f);
    lx = -sinf(yaw); lz = cosf(yaw);
    c = md > 0.01f ? (mx * lx + mz * lz) / md : 1.0f;
    if (dOut) *dOut = d - FACEND_BOMB_TANK_R;
    if (cosOut) *cosOut = c;
    if (fabsf(by - (B.my - FACEND_BOMB_MARK_UP + 22.0f)) > 50.0f) return 0;   /* the hall floor */
    return d - FACEND_BOMB_TANK_R <= FACEND_BOMB_REACH && along >= 0.6f && c >= FACEND_BOMB_FACE_COS;
}
static void hint(const char *txt)
{
    if (B.lastHintT && B.absT - B.lastHintT < 90) return;
    B.lastHintT = B.absT;
    HUDMESSAGEBOTTOM((char *)txt);
}
s32 facend_bomb_place_gate(void)
{
    f32 d = 0, c = 0;
    if (!facend_bomb_active()) return 1;
    if (B.planted || B.thrown) { hint("The bomb is already set."); return 0; }
    if (!B.markerOn) {
        B.blockEarly++;
        printf(FB ": gate: bomb placement refused - the glass is not down yet (%d)\n", B.blockEarly);
        hint("Not yet - keep the bomb for the tanks.");
        return 0;
    }
    if (!atMarker(&d, &c)) {
        B.blockSpot++;
        printf(FB ": gate: bomb placement refused - not at the green marker (%.1f from the tank face, facing cos %.2f) (%d)\n", d, c, B.blockSpot);
        hint("Set the bomb on the green marker.");
        return 0;
    }
    B.allowed++;
    printf(FB ": gate: Bond at the green marker (%.1f from the tank face, facing cos %.2f) - the bomb goes on\n", d, c);
    return 1;
}
void facend_bomb_on_thrown(struct WeaponObjRecord *w)
{
    if (!facend_bomb_active() || !w || B.thrown) return;
    B.w = w; B.thrown = 1; B.thrownT = B.absT;
    printf(FB ": the 6-minute bomb leaves Bond's hand toward the marker (06.00)\n");
}
s32 facend_bomb_use_point(struct WeaponObjRecord *w, f32 *x, f32 *y, f32 *z)
{
    f32 s = sc();
    if (!facend_bomb_active() || !w || w != B.w || !B.tankOk || !B.onTank) return 0;
    *x = B.mx * s; *y = B.my * s; *z = B.mz * s;
    return 1;
}
s32 facend_bomb_press_gate(struct WeaponObjRecord *w)
{
    if (!facend_bomb_active() || !w || w != B.w) return 1;
    if (B.countdown || B.cdSeen || B.switchT) return 1;
    if (B.pressBlocked++ < 4) printf(FB ": plunger before the countdown - not yet\n");
    return 0;
}
void facend_bomb_on_press(struct WeaponObjRecord *w, s32 before, s32 after)
{
    if (!facend_bomb_active() || !w || w != B.w || B.switched) return;
    if (after < before) {
        B.switched = 1; B.switchT = B.absT; B.switchCd = B.countdown;
        B.remain = after;
        HUDMESSAGEBOTTOM("Timer set to 3:00.");
        if (B.nOrder < 24) B.order[B.nOrder++] = FBL_TIMER3;
        if (!B.saidT[FBL_TIMER3]) B.saidT[FBL_TIMER3] = B.absT + 1;
        printf(FB ": Bond sets the bomb to 03.00 (%d -> %d ticks)%s\n", before, after, B.countdown ? " during Ourumov's countdown" : "");
    }
}
s32 facend_bomb_test_set_remain(s32 ticks)   /* GM-20 tests: the planted bomb to ticks left */
{
    extern s32 portBomb6mSetRemain(const struct WeaponObjRecord *w, s32 ticks);
    if (!B.planted || !B.w) return 0;
    B.remain = ticks;
    return portBomb6mSetRemain(B.w, ticks);
}
s32 facend_bomb_timer(s32 *remain, s32 *switched)
{
    if (remain) *remain = B.planted ? B.remain : -1;
    if (switched) *switched = B.switched;
    return B.planted && B.remain > 0;
}

/* ------------------------------------------------------------------ protections */
s32 facend_bomb_tank_damage_allowed(struct ObjectRecord *o, s32 item)
{
    (void)item;
    if (!o || o->obj != PROP_GASTANK || !B.armed || !live() || facend_phase() == FACEND_PHASE_IDLE) return 1;
    if (portBomb6mDetonating()) return 1;   /* 00.00: the bomb's own chain takes them */
    if (B.tankBlocked++ < 6) printf(FB ": a gas tank took a hit (item %d) - protected during the finale, no damage\n", item);
    return 0;
}

/* the nervous soldier's round clips a tank: sparks, impacts, smoke - it never blows */
void facend_bomb_tank_hit(const struct ChrRecord *from, f32 tx, f32 tz, const char *why)
{
    PropRecord *q, *best = NULL;
    f32 s = sc(), bd = 1e30f, fx = tx, fz = tz, dx, dz, l;
    s32 idx = 0, i = 0;
    if (from && from->prop) { fx = from->prop->pos.x / s; fz = from->prop->pos.z / s; }
    for (q = g_ActivePropsHead; q; q = q->next, i++) {   /* the tank nearest the line soldier -> target */
        f32 px, pz, vx, vz, ll, u, cx, cz, d;
        if (!isTank(q) || (q->obj->state & PROPSTATE_DESTROYED)) continue;
        px = q->pos.x / s; pz = q->pos.z / s;
        vx = tx - fx; vz = tz - fz; ll = vx * vx + vz * vz;
        u = ll > 1.0f ? ((px - fx) * vx + (pz - fz) * vz) / ll : 1.0f;
        u = u < 0.0f ? 0.0f : u > 1.0f ? 1.0f : u;
        cx = fx + vx * u; cz = fz + vz * u;
        d = (px - cx) * (px - cx) + (pz - cz) * (pz - cz);
        if (d < bd) { bd = d; best = q; idx = i; }
    }
    if (!best) { printf(FB ": the nervous soldier's round: no tank found\n"); return; }
    B.hitTank = best; B.tankIdx = idx; B.tankHits++;
    dx = fx - best->pos.x / s; dz = fz - best->pos.z / s; l = sqrtf(dx * dx + dz * dz);
    if (l < 0.01f) { dx = 0; dz = 1; l = 1; }
    B.hnx = dx / l; B.hnz = dz / l;
    B.hx = best->pos.x / s + B.hnx * (FACEND_BOMB_TANK_R + 0.3f); B.hz = best->pos.z / s + B.hnz * (FACEND_BOMB_TANK_R + 0.3f);
    B.hy = FB_HALL + 30.0f;
    B.tankFx = 1; B.tankFxT = 0;
    printf(FB ": the nervous soldier's round clips the gas tank at %.1f %.1f (%.1f off his line, %s) - damaged, it does NOT blow\n",
           best->pos.x / s, best->pos.z / s, sqrtf(bd), why ? why : "");
}
static void tankFxTick(s32 dt)
{
    coord3d p, n; s32 room; f32 s = sc();
    if (!B.tankFx || !B.hitTank || !propListed(B.hitTank)) return;
    room = B.hitTank->stan ? (s32)B.hitTank->stan->room : (s32)B.hitTank->rooms[0];
    if (B.tankFxT == 0 || (B.tankFxT < 30 && (B.tankFxT / 8) != ((B.tankFxT + dt) / 8))) {   /* the burst: three impacts and sparks */
        s32 k = B.tankFx - 1;
        f32 ox = -B.hnz * (k - 1) * 2.2f, oz = B.hnx * (k - 1) * 2.2f;
        if (B.tankFx <= 3) {
            p.x = (B.hx + ox) * s; p.y = (B.hy + 1.5f * k) * s; p.z = (B.hz + oz) * s;
            n.x = B.hnx; n.y = 0.0f; n.z = B.hnz;
            explosionCreateBulletImpact(&p, &n, 0, (s16)room, NULL, -1, 0);
            bullet_spark_create(&p, 3, 26.0f, (s16)room);
            if (g_musicSfxBufferPtr) sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, (s16)RICO_12_GBU_A_SFX, NULL);
            B.tankFx++;
        }
    }
    if ((B.tankFxT % 50) < dt && B.tankFxT < 8 * TPS && B.hitTank->stan) {   /* a thin smoke wisp from the dent */
        p.x = B.hx * s; p.y = (B.hy + 2.0f) * s; p.z = B.hz * s;
        explosionCreateSmoke(&p, B.hitTank->stan, 2, B.hitTank->rooms, 0);
    }
    B.tankFxT += dt;
}

/* ------------------------------------------------------------------ tick */
static s32 bombOnTarget(PropRecord *bp, f32 *dist)
{
    f32 s = sc(), dx, dy, dz;
    PropRecord *p = bp;
    if (!bp) return 0;
    dx = bp->pos.x / s - B.mx; dy = bp->pos.y / s - B.my; dz = bp->pos.z / s - B.mz;
    if (dist) *dist = sqrtf(dx * dx + dy * dy + dz * dz);
    for (; p; p = p->parent) if (p == B.tank) return 1;
    return 0;
}
void facend_bomb_tick(s32 dt)
{
    if (!B.armed || dt <= 0) return;
    B.absT += dt;
    tickLines(dt);
    tankFxTick(dt);
    if (!B.tankOk && B.glassDown) resolveTank();
    if (B.tank && !propListed(B.tank)) { printf(FB ": the target tank left the prop list\n"); B.tank = NULL; B.tankOk = 0; B.markerOn = 0; }
    if (B.glassDown && B.tankOk && !B.planted && !B.thrown && !B.markerOn) { B.markerOn = 1; B.markerOnT = B.absT; }
    /* Ourumov's demand while Bond goes to the tank (or a few seconds after Bond's reply) */
    if (B.markerOn && !B.comeOutDone && !B.planted && B.saidT[FBL_PINT]) {
        f32 bx, by, bz, d = 1e9f;
        if (bondAuth(&bx, &by, &bz)) d = sqrtf((bx - B.sx) * (bx - B.sx) + (bz - B.sz) * (bz - B.sz));
        if (d < 120.0f || B.absT - B.saidT[FBL_PINT] > 6 * TPS) {
            B.comeOutDone = 1;
            facend_bomb_say(FBL_COMEOUT, NULL, 0, d < 120.0f ? "Bond heads for the tank" : "Bond takes his time");
            facend_bomb_say(FBL_ORIGINAL, NULL, 0, "Bond's retort");
        }
    }
    if (B.thrown && !B.planted) {
        PropRecord *bp = B.w ? B.w->prop : NULL;
        s32 stuck = bp && (bp->parent != NULL || (B.w->runtime_bitflags & RUNTIMEBITFLAG_EMBEDDED) || !(B.w->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE));
        if (stuck || B.absT - B.thrownT >= FACEND_BOMB_PLANT_WAIT) {
            B.planted = 1; B.plantT = B.absT; B.markerOn = 0;
            B.onTank = bombOnTarget(bp, &B.plantDist);
            B.parentTank = bp && bp->parent == B.tank;
            if (!portBomb6mInfo(B.w, &B.remain, NULL, NULL)) B.remain = BOMB6M_FUSE;
            if (bp) printf(FB ": the bomb at %.1f %.1f %.1f (tank centre %.1f %.1f: %.1f off the axis, %.1f above the floor), marker %.1f %.1f %.1f\n", bp->pos.x / sc(), bp->pos.y / sc(), bp->pos.z / sc(), B.tx, B.tz,
                           sqrtf((bp->pos.x / sc() - B.tx) * (bp->pos.x / sc() - B.tx) + (bp->pos.z / sc() - B.tz) * (bp->pos.z / sc() - B.tz)), bp->pos.y / sc() - (B.my - FACEND_BOMB_MARK_UP), B.mx, B.my, B.mz);
            printf(FB ": PLANTED: the 6-minute bomb sits %s (%.1f from the marker, %d ticks after the throw, parent %s), counting from 06.00 - the decoder door blows\n",
                   B.onTank ? "on the rear-right tank" : "NOT on the target tank", B.plantDist, B.absT - B.thrownT,
                   bp && bp->parent ? (isTank(bp->parent) ? "a gas tank" : "a prop") : "none");
            /* Ourumov never got to his demand: the beat is skipped (the blast is now) */
            B.comeOutDone = 1;
        }
    }
    if (B.planted && B.w) {
        s32 r = 0, st = 0;
        if (portBomb6mInfo(B.w, &r, &st, NULL)) B.remain = r;
        else if (B.remain > 0) { B.remain -= dt; if (B.remain < 0) B.remain = 0; }
    }
}

/* ------------------------------------------------------------------ the green ghost (world pass) */
/* a bomb-case-sized box (auth 9 x 7 x 3.6) on the tank face, its handle on top, semi-transparent green,
 * pulsing softly; drawn after the opaque room / prop pass (portArkWorldDraw), z-tested, no z write */
Gfx *facend_bomb_draw(Gfx *gdl)
{
    static Vtx sv[2][64];
    static s32 buf;
    Vtx *v;
    f32 s = sc(), o[3], rx, rz, hw = 1.3f, hh = 1.9f, dep = 1.2f, k, mf[4][4], cx, cy, cz;
    s32 nv = 0, a, i, j;
    coord3d *rp;
    Mtx *m;
    if (!B.markerOn || !B.tankOk || !B.tank || !gdl || !live()) return gdl;
    if (B.tankRoom < 0 || !getROOMID_isRendered(B.tankRoom)) return gdl;
    if (!(rp = getRoomPositionByIndex(B.tankRoom))) return gdl;
    k = s * get_room_data_float1();   /* auth -> room space (as port_ark_fin_p4geo.c) */
    o[0] = rp->x; o[1] = rp->y; o[2] = rp->z;
    rx = -B.nz; rz = B.nx;
    buf ^= 1; v = sv[buf];
    a = 110 + (s32)(50.0f * sinf((f32)B.absT * 0.08f));
    cx = B.mx; cy = B.my; cz = B.mz;
    {   /* 2 boxes: the case and the handle; each 8 corners, 6 faces as quads (24 vertices) */
        static const s32 kF[6][4] = { { 0, 1, 3, 2 }, { 4, 6, 7, 5 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 5, 7, 3 } };
        f32 box[2][4] = { { hw, hh, dep, 0.0f }, { 0.5f, 0.3f, 0.5f, hh + 0.3f } };   /* half width, half height, depth, lift: ~1.6x the 6-minute bomb as it sits on the tank */
        s32 b;
        for (b = 0; b < 2; b++) {
            f32 c8[8][3];
            for (i = 0; i < 8; i++) {
                f32 sx = (i & 1) ? box[b][0] : -box[b][0], sy = ((i & 2) ? box[b][1] : -box[b][1]) + box[b][3], sd = (i & 4) ? box[b][2] : 0.2f;
                c8[i][0] = cx + rx * sx + B.nx * sd; c8[i][1] = cy + sy; c8[i][2] = cz + rz * sx + B.nz * sd;
            }
            for (j = 0; j < 6; j++) for (i = 0; i < 4; i++) {
                Vtx *q = &v[nv++];
                const f32 *c = c8[kF[j][i]];
                s32 e;
                for (e = 0; e < 3; e++) { f32 w = (c[e] * k - o[e]) * FB_FXS; if (w > 32767.0f) w = 32767.0f; if (w < -32768.0f) w = -32768.0f; q->v.ob[e] = (s16)w; }
                q->v.flag = 0; q->v.tc[0] = q->v.tc[1] = 0;
                q->v.cn[0] = j == 1 ? 120 : 40; q->v.cn[1] = 255; q->v.cn[2] = j == 1 ? 140 : 70; q->v.cn[3] = (u8)(j == 1 ? a + 20 : a);
            }
        }
    }
    if (!(m = dynAllocateMatrix())) return gdl;
    memset(mf, 0, sizeof mf);
    mf[0][0] = mf[1][1] = mf[2][2] = 1.0f / FB_FXS; mf[3][3] = 1.0f;
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4])m);
    gdl = applyRoomMatrixToDisplayList(gdl, B.tankRoom);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_TEXTURE_GEN | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(gdl++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);
    for (i = 0; i < nv; i += 16) {
        s32 n = nv - i < 16 ? nv - i : 16, q;
        gSPVertex(gdl++, osVirtualToPhysical(&v[i]), n, 0);
        for (q = 0; q + 3 < n; q += 4) gSP2Triangles(gdl++, q, q + 1, q + 2, 0, q, q + 2, q + 3, 0);
    }
    gDPPipeSync(gdl++);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    gSPPopMatrix(gdl++, G_MTX_MODELVIEW);
    if (!B.markerDraws++) printf(FB ": green marker first drawn (room %d, %d vertices, alpha %d)\n", B.tankRoom, nv, a);
    if (!B.glassDown) B.markerBeforeGlass++;
    return gdl;
}

/* ------------------------------------------------------------------ info / tests */
void facend_bomb_info(FacendBombInfo *o)
{
    s32 i;
    if (!o) return;
    memset(o, 0, sizeof *o);
    o->active = facend_bomb_active(); o->armed = B.armed; o->gaveBomb = B.gaveBomb;
    o->haveBomb = bondinvHasInvItem(ITEM_BOMBCASE); o->ammo = bombCount();
    o->markerOn = B.markerOn; o->markerOnT = B.markerOn || B.markerOnT ? B.markerOnT : -1; o->markerDraws = B.markerDraws; o->markerBeforeGlass = B.markerBeforeGlass;
    o->tankOk = B.tankOk; o->tankRoom = B.tankRoom; o->tankX = B.tx; o->tankZ = B.tz; o->markX = B.mx; o->markY = B.my; o->markZ = B.mz; o->nx = B.nx; o->nz = B.nz;
    o->standX = B.sx; o->standZ = B.sz;
    o->gateBlockedEarly = B.blockEarly; o->gateBlockedSpot = B.blockSpot; o->gateAllowed = B.allowed;
    o->thrown = B.thrown; o->thrownT = B.thrownT; o->planted = B.planted; o->plantT = B.plantT; o->plantOnTank = B.onTank; o->plantParentTank = B.parentTank; o->plantDist = B.plantDist;
    o->remain = B.planted ? B.remain : -1; o->switched = B.switched; o->switchT = B.switchT; o->switchDuringCountdown = B.switchCd; o->pressBlocked = B.pressBlocked; o->countdownOn = B.countdown;
    o->tankHits = B.tankHits; o->tankDamaged = B.hitTank != NULL; o->tankDamagedIdx = B.tankIdx; o->tankFx = B.tankFx > 1 ? B.tankFx - 1 : 0;
    o->tanksLive = countTanks(); o->tanksStart = B.tanksStart; o->tanksForced = s_fixedTanks; o->tanksBlocked = B.tankBlocked; o->shieldHits = B.shieldHits;
    o->nLines = B.nOrder;
    for (i = 0; i < B.nOrder && i < 24; i++) o->lineOrder[i] = B.order[i];
    for (i = 0; i < FBL_N; i++) o->lineT[i] = B.saidT[i];
}
s32 facend_bomb_test_stand(void)
{
    f32 s = sc(), fy = 0;
    StandTile *t;
    coord3d eye;
    if (!B.tankOk || !g_CurrentPlayer || !g_CurrentPlayer->prop) return 0;
    if (!(t = tileAt(B.sx, FB_HALL, B.sz, &fy))) return 0;
    eye.x = B.sx * s; eye.y = fy + g_CurrentPlayer->eyeheight; eye.z = B.sz * s;
    change_player_pos_to_target(&g_CurrentPlayer->field_488, &eye, t);
    g_CurrentPlayer->prop->pos = eye;
    g_CurrentPlayer->prop->stan = t;
    g_CurrentPlayer->field_70 = fy;
    g_CurrentPlayer->vv_theta = atan2f(-(B.mx - B.sx), B.mz - B.sz) * (360.0f / M_TAU_F);
    if (g_CurrentPlayer->vv_theta < 0.0f) g_CurrentPlayer->vv_theta += 360.0f;
    g_CurrentPlayer->vv_verta = -6.0f;
    printf(FB ": TEST: Bond on the stand spot %.1f %.1f, facing the marker (theta %.1f)\n", B.sx, B.sz, g_CurrentPlayer->vv_theta);
    return 1;
}
