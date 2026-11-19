/* Arkhangelsk v0.2 (walkthrough, ground level): the runtime - layer (Dam / Facility / Runway) from the room Bond
 * stands in (fog, sky, visibility scale, music), the two scripted drops, the shared door and the Facility gas:
 *   jump     Bond enters Dam room 64 (stock bungee pad 330's room) -> a plain free fall (no rope, no cutscene, no
 *            fade, no damage) onto the platform at the dam foot, beside the laser plate (Train's floor hatch)
 *   drop     the hatch has fallen away and Bond stands over the hole -> ~1.2 s drop down shaft 1 (the stock vent
 *            length) into Facility's vent
 *   door     Facility exit doors 57 / 58 ARE the Runway hut door (one portal); held open for good (KEEPOPEN, a
 *            closing door is re-opened at once) - Bond can walk back into the Facility any time
 *   gas      like stock Facility: nothing until a gas tank (PROPDEF_GAS_RELEASING, the bottling room tanks) is
 *            destroyed - the stock trigger (init_trigger_toxic_gas_effect) still fires, but the stock level-wide
 *            handle_gas_damage is skipped here (propobj.c). Once released: while Bond is in a Facility room, stock
 *            gas haze (fogSwitchToSolosky2) + hiss at the tank + cough every 225 ticks with ARK_GAS_DMG damage;
 *            off at once on the Runway / Dam, on again when he walks back in
 * All no-ops unless portArkLive(). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/player.h"
#include "game/dyn.h"
#include "game/bgroomtrans.h"
#include "game/matrixmath.h"
#include "game/lv.h"
#include "game/bondview.h"
#include "music.h"
#include "port_ark_geo.h"
#include "port_ark_setup.h"
extern float fabsf(float);
extern void *memset(void *, int, size_t); extern void *memcpy(void *, const void *, size_t);
extern float sinf(float);
extern float cosf(float);
extern s32 portArkLive(void);
extern StandTile *portArkTile(s32 src, s32 idx);
extern struct ObjectRecord *setupGetPtrToCommandByIndex(s32 index);
extern bool doorIsClosed(DoorRecord *door);
extern void doorActivate(DoorRecord *door, DOORSTATE State);
extern void fogLoadLevelEnvironment(s32 level_id, s32 arg1);
extern void portBgSetVisibilityForLevel(s32 levelid);
extern s32 g_ClockTimer;
extern Mtx *dynAllocateMatrix(void);
extern s32 portArkPart(s32 room);
extern void fogSwitchToSolosky2(f32 arg0);
extern void record_damage_kills(f32, f32, f32, s32, s32);
#include "snd.h"
extern bool g_PlayerInvincible;
extern bool objIsHealthy(struct ObjectRecord *obj);
extern f32 toxic_gas_sound_timer;
extern s32 activate_gas_sound_timer;
extern coord3d gasLeakSource;
extern void chrobjSndCreatePostEventDefault(ALSoundState *, coord3d *);
#define ARK_GAS_LEAK 3600        /* stock: the tank hisses for 60 s after it is destroyed */
#define ARK_GAS_DMG 0.018f       /* per cough (225 ticks = 3.75 s): full health 1.0 lasts 55.6 coughs = 208 s = 3:28 (handicap 1) */
#define ARK_GAS_PERIOD 225
#define ARK_GAS_HAZE 0.35f       /* fraction of the way to Facility's gas fog record */
#define ARK_GAS_RAMP 120         /* ticks to full haze */

#define ARK "ge: ark"
enum { RT_WALK, RT_FALL, RT_DROP };
static const s32 kLayerLevel[4] = { 0, LEVELID_DAM, LEVELID_FACILITY, LEVELID_RUNWAY };
static const s32 kLayerMusic[4] = { 0, M_DAM, M_FACILITY, M_RUNWAY };
static struct {
    s32 on, st, layer, t, rides, started, plateT, plateFallback, boltsCut;
    s32 gasOn, gasT, gasDmgT, gasCoughs, gasEntries, gasReleased, gasLeakT; f32 gasDamage;
    ALSoundState *gasHiss;
    f32 a[3], b[3];            /* ride start / end (auth, feet) */
    f32 cur[3];                /* Bond's feet now (auth) */
    StandTile *last;
    s32 done[4];               /* 1 jump done, 2 shaft drop done, 3 Runway reached */
} R;

static s32 s_doorsSkipped[4], s_doorPd[160], s_nDoorPd;
extern stagesetup g_CurrentSetup;
void portArkRtReset(void) { memset(&R, 0, sizeof R); memset(s_doorsSkipped, 0, sizeof s_doorsSkipped); s_nDoorPd = 0; }
s32 portArkGasState(s32 *coughs, f32 *damage, s32 *entries) { if (coughs) *coughs = R.gasCoughs; if (damage) *damage = R.gasDamage; if (entries) *entries = R.gasEntries; return R.gasOn; }
s32 portArkGasReleased(void) { return R.gasReleased; }
s32 portArkRtState(s32 *layer, s32 *done) { if (layer) *layer = R.layer; if (done) for (s32 i = 0; i < 4; i++) done[i] = R.done[i]; return R.st; }
s32 portArkEnvLevel(s32 level) { return portArkLive() && R.layer >= 1 && R.layer <= 3 ? kLayerLevel[R.layer] : level; }

static f32 sm(f32 t) { if (t <= 0) return 0; if (t >= 1) return 1; return t * t * (3 - 2 * t); }
static StandTile *tileBelow(f32 x, f32 y, f32 z, const u8 *rooms)
{
    f32 sc = get_room_data_float2(); coord3d q; q.x = x * sc; q.y = y * sc; q.z = z * sc;
    return stanFindTileBelowPos(&q, (u8 *)rooms, NULL);
}
static void hold(f32 x, f32 feet, f32 z, StandTile *t)
{
    f32 sc = get_room_data_float2();
    PropRecord *bp = g_CurrentPlayer->prop;
    if (!t) t = R.last;
    if (!t) return;
    R.last = t; R.cur[0] = x; R.cur[1] = feet; R.cur[2] = z;
    bp->pos.x = x * sc; bp->pos.y = feet * sc + g_CurrentPlayer->eyeheight; bp->pos.z = z * sc;
    bp->stan = t;
    g_CurrentPlayer->field_488.collision_position.x = bp->pos.x;
    g_CurrentPlayer->field_488.collision_position.y = bp->pos.y;
    g_CurrentPlayer->field_488.collision_position.z = bp->pos.z;
    g_CurrentPlayer->field_488.current_tile_ptr = t;
    g_CurrentPlayer->field_488.current_tile_ptr_for_portals = t;
    g_CurrentPlayer->field_70 = feet * sc;
    g_CurrentPlayer->field_7C = 0.0f;
}
static s32 land(f32 x, f32 y, f32 z, const u8 *rooms, const char *what)
{
    StandTile *t = tileBelow(x, y + 30.0f, z, rooms);
    f32 sc = get_room_data_float2();
    /* stanFindTileBelowPos rejects a point that sits exactly on a shared tile edge / vertex (the vent's and the Runway
     * panel's centres are both): nudge the landing spot a few units off it */
    static const s8 kNudge[8][2] = { {4, -4}, {-4, 4}, {4, 4}, {-4, -4}, {6, 0}, {0, 6}, {-6, 0}, {0, -6} };
    for (s32 k = 0; !t && k < 8; k++) {
        t = tileBelow(x + kNudge[k][0], y + 30.0f, z + kNudge[k][1], rooms);
        if (t) { x += kNudge[k][0]; z += kNudge[k][1]; }
    }
    if (!t) {
        static s32 once; StandTile *any = tileBelow(x, y + 30.0f, z, NULL);
        if (!once++) printf(ARK ": %s: no floor at %.0f %.0f %.0f in the wanted rooms; any room: %d (id %x, y %.1f)\n", what, x, y, z,
                            any ? (s32)any->room : -1, any ? any->id : 0, any ? bondviewYPositionRelated(any, x * get_room_data_float2(), z * get_room_data_float2()) / get_room_data_float2() : 0.0f);
        return 0; }
    hold(x, bondviewYPositionRelated(t, x * sc, z * sc) / sc, z, t);
    R.st = RT_WALK; R.rides++;
    printf(ARK ": %s: Bond set down at %.1f %.1f %.1f (room %d)\n", what, x, R.cur[1], z, (s32)t->room);
    return 1;
}
static void setLayer(s32 L)
{
    if (L == R.layer) return;
    printf(ARK ": layer %d -> %d (%s)\n", R.layer, L, L == 1 ? "Dam" : L == 2 ? "Facility" : "Runway");
    R.layer = L;
    portBgSetVisibilityForLevel(kLayerLevel[L]);
    fogLoadLevelEnvironment(LEVELID_DAM, 0);   /* portArkEnvLevel maps it to the layer's record */
    if (R.started) { musicTrack1Stop(); musicTrack1Play(kLayerMusic[L]); }
    R.started = 1;
}
static DoorRecord *door(s32 pd) { return pd >= 0 ? (DoorRecord *)setupGetPtrToCommandByIndex(pd) : NULL; }
static s32 hatchOpen(void) { DoorRecord *d = door(ARKS_HATCH_PD); return d && d->prop && !doorIsClosed(d); }

static void startRide(s32 st, const f32 a[3], const f32 b[3], const char *what)
{
    R.st = st; R.t = 0; memcpy(R.a, a, sizeof R.a); memcpy(R.b, b, sizeof R.b);
    /* no lvlSetControlsLockedFlag: it zeroes g_ClockTimer and would freeze the ride; hold() overrides Bond every tick */
    printf(ARK ": %s: %.0f %.0f %.0f -> %.0f %.0f %.0f\n", what, a[0], a[1], a[2], b[0], b[1], b[2]);
}

#define FALL_T 300          /* ticks @60: the free fall from the dam crown */
#define DROP_T 72           /* the drop down shaft 1 */
static s32 layerOf(s32 room)
{
    s32 p = portArkPart(room);
    if (p == 1) return 1;
    if (p == 2) return 2;
    if (p == 3) return 3;
    if (room == ARK_R_PLAT) return 1;
    if (room == ARK_R_ROCK) return 3;
    return 2;                                  /* shaft 1, F70 panel */
}
static void gasTick(s32 room, s32 dt)
{
    s32 in;
    if (!R.gasReleased && (activate_gas_sound_timer || toxic_gas_sound_timer > 0.0f)) {
        R.gasReleased = 1;
        printf(ARK ": gas released - a gas tank was destroyed (at %.0f %.0f %.0f)\n", gasLeakSource.x / get_room_data_float2(), gasLeakSource.y / get_room_data_float2(), gasLeakSource.z / get_room_data_float2());
    }
    if (R.gasReleased && R.gasLeakT < ARK_GAS_LEAK) R.gasLeakT += dt;
    in = R.gasReleased && R.st == RT_WALK && portArkPart(room) == 2 && !g_PlayerInvincible;
    /* the hiss at the destroyed tank (stock: 60 s), only heard inside the Facility */
    if (in && R.gasLeakT < ARK_GAS_LEAK) {
        if (!R.gasHiss) sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, GAS_HISS_SFX, &R.gasHiss);
        if (R.gasHiss) chrobjSndCreatePostEventDefault(R.gasHiss, &gasLeakSource);
    } else if (R.gasHiss) {
        if (sndGetPlayingState(R.gasHiss) != AL_STOPPED) sndDeactivate(R.gasHiss);
        R.gasHiss = NULL;
    }
    if (in) {
        if (!R.gasOn) { R.gasOn = 1; R.gasEntries++; R.gasT = 0; R.gasDmgT = 0; printf(ARK ": gas ON (Facility room %d)\n", room - ARK_F_BASE); }
        R.gasT += dt;
        fogSwitchToSolosky2(ARK_GAS_HAZE * (R.gasT >= ARK_GAS_RAMP ? 1.0f : (f32)R.gasT / ARK_GAS_RAMP));
        if ((R.gasDmgT += dt) >= ARK_GAS_PERIOD) {
            R.gasDmgT -= ARK_GAS_PERIOD;
            sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, COUGH_SFX, NULL);
            record_damage_kills(ARK_GAS_DMG, 0.0f, 0.0f, -1, 0);
            R.gasCoughs++; R.gasDamage += ARK_GAS_DMG;
        }
    } else if (R.gasOn) {
        R.gasOn = 0;
        printf(ARK ": gas OFF (room %d, layer %d) after %d coughs\n", room, R.layer, R.gasCoughs);
        fogLoadLevelEnvironment(LEVELID_DAM, 0);   /* the layer's own record again, no haze */
    }
}
void portArkRtTick(void)
{
    PropRecord *bp;
    f32 sc, fx, fy, fz;
    s32 dt, room;
    if (!portArkLive() || !g_CurrentPlayer || !(bp = g_CurrentPlayer->prop) || !bp->stan) return;
    if (g_ClockTimer <= 0) return;
    dt = g_ClockTimer;
    sc = get_room_data_float2();
    fx = bp->pos.x / sc; fy = g_CurrentPlayer->field_70 / sc; fz = bp->pos.z / sc;
    if (R.st != RT_WALK) fy = R.cur[1];   /* riding: the scripted feet, not the stan floor the engine re-snaps to */
    room = bp->stan->room;
    setLayer(R.st == RT_FALL ? 1 : layerOf(room));
    if (R.layer == 3 && !R.done[3]) { R.done[3] = 1; printf(ARK ": Runway reached through the shared door\n"); }
    {   /* the shared door: Facility exit doors 57 / 58 stay open for good */
        for (s32 k = 0; k < 2; k++) {
            DoorRecord *d = door(kArksExitDoors[k]);
            if (!d || !d->prop) continue;
            d->flags |= PROPFLAG_DOOR_KEEPOPEN;
            if (d->openstate == DOORSTATE_CLOSING || (d->openstate == DOORSTATE_STATIONARY && d->openPosition < d->maxFrac - 0.001f)) doorActivate(d, DOORSTATE_OPENING);
        }
    }
    /* walkthrough fallback: if the laser plate's hatch is still shut 20 s after the landing, it falls away by itself
     * so the route never dead-ends at the plate */
    if (R.done[1] && !R.plateFallback && room == ARK_R_PLAT) {
        DoorRecord *h = door(ARKS_HATCH_PD);
        s32 cut = 0;   /* a bolt cut restarts the clock: the fallback never cuts in on a player who is lasering */
        for (s32 b = 0; b < 20; b++) { struct ObjectRecord *o = setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 1 + 2 * b); if (o && ((PropDefHeaderRecord *)o)->type == PROPDEF_PROP && !objIsHealthy(o)) cut++; }
        if (cut != R.boltsCut) { R.boltsCut = cut; R.plateT = 0; }
        if (h && h->prop && doorIsClosed(h) && (R.plateT += dt) > 20 * 60) {
            doorActivate(h, DOORSTATE_OPENING); R.plateFallback = 1;
            printf(ARK ": laser plate: hatch opened by the walkthrough fallback (%d of 20 bolts cut, none for 20 s)\n", R.boltsCut);
        }
    }
    switch (R.st) {
    case RT_WALK:
        if (room == 64 && !R.done[1] && g_CameraMode == CAMERAMODE_FP) {
            f32 a[3] = { fx, fy, fz }, b[3] = { ARK_PLAT_X, ARK_PT, ARK_PLAT_Z - 40.0f };
            startRide(RT_FALL, a, b, "jump");
        } else if (hatchOpen() && !R.done[2] && fabsf(fx - ARK_PLAT_X) < ARK_HOLE_X - 2.0f && fabsf(fz - ARK_PLAT_Z) < ARK_HOLE_Z - 2.0f && fabsf(fy - ARK_PT) < 30.0f) {
            f32 a[3] = { ARK_PLAT_X, ARK_PT, ARK_PLAT_Z }, b[3] = { ARK_PLAT_X, ARK_VENT_FLOOR, ARK_PLAT_Z };
            startRide(RT_DROP, a, b, "shaft drop");
        }
        break;
    case RT_FALL: {   /* free fall: y = a + (b - a) u^2 (constant acceleration), drifting out over the dam foot */
        static const u8 kRooms[] = { 64, 59, 17, ARK_R_PLAT, 0xff };   /* stanFindTileBelowPos reads at most 4 rooms */
        static const u8 kPlat[] = { ARK_R_PLAT, 0xff };
        f32 u = (R.t += dt) / (f32)FALL_T, x, y, z;
        if (u >= 1.0f) { land(R.b[0], R.b[1], R.b[2], kPlat, "jump"); R.done[1] = 1; break; }
        x = R.a[0] + (R.b[0] - R.a[0]) * sm(u * 1.15f); z = R.a[2] + (R.b[2] - R.a[2]) * sm(u * 1.15f); y = R.a[1] + (R.b[1] - R.a[1]) * u * u;
        { StandTile *tt = tileBelow(x, y + 5.0f, z, kRooms); hold(x, y, z, tt); }
        break; }
    case RT_DROP: {
        static const u8 kRooms[] = { ARK_R_PLAT, 0xff };
        static const u8 kVent[] = { ARK_F_BASE + 13, 0xff };
        f32 u = (R.t += dt) / (f32)DROP_T, y = R.a[1] + (R.b[1] - R.a[1]) * u * u;
        StandTile *t = y > ARK_PT - 20.0f ? tileBelow(R.a[0], ARK_PT + 5.0f, R.a[2], kRooms) : y > ARK_CAPY ? portArkTile(4, ARK_T_S1) : tileBelow(R.a[0], ARK_CAPY - 1.0f, R.a[2], kVent);
        if (u >= 1.0f) { land(R.b[0], R.b[1], R.b[2], kVent, "shaft drop"); R.done[2] = 1; break; }
        hold(R.a[0], y, R.a[2], t);
        break; }
    }
    gasTick(room, dt);
}

/* ------------------------------------------------------------------ doors
 * Every door record of the merged setup is skipped at spawn (setupDoor never runs): no prop, no collision, and the
 * portal behind it is never deactivated, so it stays open and rendered. Kept: the laser plate's hatch (Train door
 * 371) and the shared door (Facility 57 / 58; Runway's hut wings 121 / 122 are skipped like the rest). */
s32 portArkSkipDoor(s32 pdefIndex, struct DoorRecord *door)
{
    s32 L;
    (void)door;
    if (!portArkLive() || pdefIndex == ARKS_HATCH_PD || pdefIndex == kArksExitDoors[0] || pdefIndex == kArksExitDoors[1]) return 0;
    L = pdefIndex >= 0 && pdefIndex < ARKS_NPD ? (kArksPd[pdefIndex].src == 1 ? 2 : kArksPd[pdefIndex].src == 2 ? 3 : 1) : 0;
    s_doorsSkipped[L]++; s_doorsSkipped[0]++;
    if (s_nDoorPd < 160) s_doorPd[s_nDoorPd++] = pdefIndex;
    return 1;
}
s32 portArkDoorsSkipped(s32 layer) { return layer >= 0 && layer < 4 ? s_doorsSkipped[layer] : 0; }
s32 portArkDoorPd(s32 i) { return i >= 0 && i < s_nDoorPd ? s_doorPd[i] : -1; }
void portArkDoorsLog(void) { printf(ARK ": doors removed: %d (Dam %d, Facility %d, Runway %d), hatch + shared door 57/58 kept\n", s_doorsSkipped[0], s_doorsSkipped[1], s_doorsSkipped[2], s_doorsSkipped[3]); }

/* ------------------------------------------------------------------ world quads (none in v0.2) */
s32 g_PortArkQuads;
Gfx *portArkWorldDraw(Gfx *gdl)
{   /* v0.2: no ropes / cage any more (plain fall, plain drop) */
    g_PortArkQuads = 0;
    return gdl;
}
