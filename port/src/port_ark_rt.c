/* Arkhangelsk v0.2 (walkthrough, ground level): the runtime - layer (Dam / Facility / Runway) from the room Bond
 * stands in (fog, sky, visibility scale, music), the two scripted drops, the shared door and the Facility gas:
 *   jump     Bond enters Dam room 64 (stock bungee pad 330's room) -> a plain free fall (no rope, no cutscene, no
 *            fade, no damage) onto the stock ledge of Dam room 59 (v0.2.1; pad 366), beside the laser plate (Train's floor hatch)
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
static struct { s32 state, ticks; f32 rot[3][3], x, z, vy, restY; StandTile *floor; } HF;   /* the hatch's fall (v0.2.1) */
void portArkRtReset(void) { memset(&R, 0, sizeof R); memset(&HF, 0, sizeof HF); memset(s_doorsSkipped, 0, sizeof s_doorsSkipped); s_nDoorPd = 0; }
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

#define FALL_T 275          /* ticks @60: the free fall from the dam crown onto the stock ledge (6255 auth, same g as v0.2) */
#define DROP_T 72           /* the drop down shaft 1 */
static s32 layerOf(s32 room)
{
    s32 p = portArkPart(room);
    if (p == 1) return 1;
    if (p == 2) return 2;
    if (p == 3) return 3;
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
    if (R.done[1] && !R.plateFallback && room == ARK_LEDGE_ROOM && fabsf(fy - ARK_PT) < 30.0f) {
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
            f32 a[3] = { fx, fy, fz }, b[3] = { ARK_LAND_X, ARK_PT, ARK_LAND_Z };   /* stock pad 366 on the ledge */
            startRide(RT_FALL, a, b, "jump");
        } else if (hatchOpen() && !R.done[2] && fabsf(fx - ARK_PLAT_X) < ARK_HOLE_X - 2.0f && fabsf(fz - ARK_PLAT_Z) < ARK_HOLE_Z - 2.0f && fabsf(fy - ARK_PT) < 30.0f) {
            f32 a[3] = { ARK_PLAT_X, ARK_PT, ARK_PLAT_Z }, b[3] = { ARK_PLAT_X, ARK_VENT_FLOOR, ARK_PLAT_Z };
            startRide(RT_DROP, a, b, "shaft drop");
        }
        break;
    case RT_FALL: {   /* free fall: y = a + (b - a) u^2 (constant acceleration), drifting out over the dam foot */
        static const u8 kRooms[] = { 64, 51, ARK_LEDGE_ROOM, 0xff };   /* the stock bungee ramp (64 -> 51) and the ledge; stanFindTileBelowPos reads at most 4 rooms */
        static const u8 kPlat[] = { ARK_LEDGE_ROOM, 0xff };
        f32 u = (R.t += dt) / (f32)FALL_T, x, y, z;
        if (u >= 1.0f) { land(R.b[0], R.b[1], R.b[2], kPlat, "jump"); R.done[1] = 1; break; }
        x = R.a[0] + (R.b[0] - R.a[0]) * sm(u * 1.15f); z = R.a[2] + (R.b[2] - R.a[2]) * sm(u * 1.15f); y = R.a[1] + (R.b[1] - R.a[1]) * u * u;
        { StandTile *tt = tileBelow(x, y + 5.0f, z, kRooms); hold(x, y, z, tt); }
        break; }
    case RT_DROP: {
        static const u8 kRooms[] = { ARK_LEDGE_ROOM, 0xff };
        static const u8 kVent[] = { ARK_F_BASE + 13, 0xff };
        f32 u = (R.t += dt) / (f32)DROP_T, y = R.a[1] + (R.b[1] - R.a[1]) * u * u;
        StandTile *t = y > ARK_RECESS_Y ? tileBelow(R.a[0], ARK_PT + 5.0f, R.a[2], kRooms) : y > ARK_CAPY ? portArkTile(4, ARK_T_S1) : tileBelow(R.a[0], ARK_CAPY - 1.0f, R.a[2], kVent);
        if (u >= 1.0f) { land(R.b[0], R.b[1], R.b[2], kVent, "shaft drop"); R.done[2] = 1; break; }
        hold(R.a[0], y, R.a[2], t);
        break; }
    }
    gasTick(room, dt);
}

/* ------------------------------------------------------------------ the hatch's fall (v0.2.1)
 * Stock: the cut hatch (a fallaway door) becomes a projectile that drops onto the stan tile under it - on the ledge
 * that is the stock plate tile, so it came to rest in the stock recess and plugged the hole (v0.2: the same in the
 * platform's hole). Now, like the SurBunk grate: it falls flat and straight down shaft 1 with the stock prop gravity,
 * colliding with nothing, and lies on the vent floor (Facility 13) under the shaft. Driven from objTick's projectile
 * branch (propobj.c, next to portSurbunkGrateFlight). */
extern struct ModelRoData_BoundingBoxRecord *chrobjGetBboxFromObjectRecord(ObjectRecord *obj);
extern void projectileFree(Projectile *projectile);
extern f32 g_GlobalTimerDelta;
s32 portArkHatchFlight(ObjectRecord *obj)
{
    PropRecord *p;
    f32 sc, dt, v1, y;
    if (!portArkLive() || !obj || obj != setupGetPtrToCommandByIndex(ARKS_HATCH_PD) || HF.state == 2) return 0;
    if (!(p = obj->prop) || !(obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) || !obj->projectile) return 0;
    sc = get_room_data_float2();
    if (HF.state == 0) {
        static const u8 kVent[] = { ARK_F_BASE + 13, 0xff };
        struct ModelRoData_BoundingBoxRecord *bb = chrobjGetBboxFromObjectRecord(obj);
        coord3d q; f32 fy = 0.0f, mn = 1e30f;
        for (s32 i = 0; i < 3; i++) for (s32 j = 0; j < 3; j++) HF.rot[i][j] = obj->mtx.m[i][j];
        HF.x = obj->runtime_pos.x; HF.z = obj->runtime_pos.z;
        q.x = HF.x; q.z = HF.z; q.y = (ARK_CAPY - 1.0f) * sc;
        HF.floor = stanFindTileBelowPos(&q, (u8 *)kVent, &fy);
        if (!HF.floor || !bb) { printf(ARK ": hatch fall: no vent floor under the shaft / no bbox - stock fall\n"); HF.state = 2; return 0; }
        for (s32 k = 0; k < 8; k++) {   /* the model's lowest point under its (flat) matrix */
            f32 c[3] = { (k & 1) ? bb->Bounds.xmax : bb->Bounds.xmin, (k & 2) ? bb->Bounds.ymax : bb->Bounds.ymin, (k & 4) ? bb->Bounds.zmax : bb->Bounds.zmin };
            f32 w = c[0] * HF.rot[0][1] + c[1] * HF.rot[1][1] + c[2] * HF.rot[2][1];
            if (w < mn) mn = w;
        }
        HF.restY = fy - mn + 0.3f * sc; HF.vy = 0.0f; HF.ticks = 0; HF.state = 1;
        printf(ARK ": hatch fall: flat down shaft 1 from %.1f to the vent floor %.1f (room %d), at %.1f %.1f\n", obj->runtime_pos.y / sc, fy / sc, (s32)HF.floor->room, HF.x / sc, HF.z / sc);
    }
    obj->projectile->age = 0;
    obj->projectile->speed.x = obj->projectile->speed.y = obj->projectile->speed.z = 0.0f;
    dt = g_GlobalTimerDelta > 0.0f ? g_GlobalTimerDelta : 1.0f;
    HF.ticks++;
    v1 = HF.vy - 0.27777779f * dt;                          /* stock PROP_PROJECTILE_GRAVITY_MODIFIER */
    y = obj->runtime_pos.y + dt * (HF.vy + v1) * 0.5f;
    HF.vy = v1;
    if (y <= HF.restY) y = HF.restY;
    for (s32 i = 0; i < 3; i++) for (s32 j = 0; j < 3; j++) obj->mtx.m[i][j] = HF.rot[i][j];
    p->pos.x = obj->runtime_pos.x = HF.x; p->pos.z = obj->runtime_pos.z = HF.z; p->pos.y = obj->runtime_pos.y = y;
    {   /* its tile: the ledge's while in the recess, the shaft's, then the vent floor */
        f32 yy = y / sc;
        p->stan = yy > ARK_RECESS_Y ? p->stan : yy > ARK_CAPY ? portArkTile(4, ARK_T_S1) : HF.floor;
    }
    if (y <= HF.restY) {
        p->stan = HF.floor;
        projectileFree(obj->projectile); obj->projectile = NULL;
        obj->runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE;
        HF.state = 2;
        printf(ARK ": hatch fall: on the vent floor after %d ticks (%.1f)\n", HF.ticks, y / sc);
    }
    return 1;
}
s32 portArkHatchFallState(f32 *y) { if (y) { ObjectRecord *o = setupGetPtrToCommandByIndex(ARKS_HATCH_PD); *y = o && o->prop ? o->prop->pos.y / get_room_data_float2() : 0.0f; } return HF.state; }

/* ------------------------------------------------------------------ visibility (v0.2.1)
 * Called from bgDetermineVisibleRooms after the portal walk with the drawn list. The layers overlap in host space
 * (Facility + Runway sit inside the canyon under the ledge), so a room of the other side must never be drawn:
 *  - camera on the Dam side: Dam rooms only; with the hatch open also shaft 1 and the vent (Facility 13), and only
 *    when the walk really went through the recess portal (59 -> shaft 1);
 *  - camera in shaft 1 / the vent with the hatch open: their own side plus the Dam rooms the walk reached up the shaft;
 *  - camera anywhere else in Facility / Runway / F70 loft / rock: no Dam room, no shaft 1.
 * Counts of dropped rooms per side are kept for the harness (portArkVisStats). */
static s32 s_visDrop[3], s_visDropTotal[3], s_visFrames, s_visLast[8], s_visNLast;
static s32 sideOf(s32 room)
{
    s32 p = portArkPart(room);
    if (p == 1) return 0;                                       /* Dam */
    if (room == ARK_R_SHAFT1) return 2;                         /* the shaft (between) */
    return 1;                                                   /* Facility, Runway, loft, rock */
}
s32 portArkVisFilter(s32 cam, const s32 *rooms, s32 n, u8 *keep)
{
    s32 open, cs, k, via = 0, anyDrop = 0;
    const s32 vent = ARK_F_BASE + 13;
    static s32 off = -1;
    if (off < 0) off = getenv("GE_ARK_NOVISFILTER") != NULL;
    if (!portArkLive() || off) return 0;
    open = hatchOpen();
    cs = sideOf(cam);
    for (k = 0; k < n; k++) if (rooms[k] == ARK_R_SHAFT1) via = 1;
    s_visDrop[0] = s_visDrop[1] = s_visDrop[2] = 0; s_visNLast = 0;
    for (k = 0; k < n; k++) {
        s32 r = rooms[k], rs = sideOf(r), ok;
        if (cs == 0) ok = rs == 0 || (open && via && (r == ARK_R_SHAFT1 || r == vent));
        else if (cs == 2 || cam == vent) ok = rs != 0 || open;
        else ok = rs == 1;
        if (cs == 1 && cam != vent && r == ARK_R_SHAFT1) ok = 0;
        keep[k] = (u8)ok;
        if (!ok) { s_visDrop[rs]++; s_visDropTotal[rs]++; anyDrop = 1; if (s_visNLast < 8) s_visLast[s_visNLast++] = r; }
    }
    s_visFrames++;
    return anyDrop;
}
void portArkVisStats(s32 last[3], s32 total[3], s32 *frames, s32 *dropped, s32 *ndropped)
{
    for (s32 i = 0; i < 3; i++) { if (last) last[i] = s_visDrop[i]; if (total) total[i] = s_visDropTotal[i]; }
    if (frames) *frames = s_visFrames;
    if (dropped) for (s32 i = 0; i < s_visNLast; i++) dropped[i] = s_visLast[i];
    if (ndropped) *ndropped = s_visNLast;
}
s32 portArkHatchOpen(void) { return portArkLive() && hatchOpen(); }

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
