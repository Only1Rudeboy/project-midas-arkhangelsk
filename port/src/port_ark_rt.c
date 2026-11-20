/* Arkhangelsk v0.2.2 (walkthrough): the runtime - layer (Dam / Facility / Runway), soft bungee jump, per-room fog,
 * the two scripted drops, the shared door and the Facility gas:
 *   jump     Bond enters Dam room 64 (stock bungee pad 330) -> stock gravity fall + Z-drift (ai_24 locked vel), then a
 *            soft spring-damped bob (1-2) onto the stock ledge (room 59, pad 366); no rope, no cutscene, no fade, no damage
 *   drop     after the bolts are lasered Bond pushes the plate aside (use/B); it slides onto the ledge and the
 *            Facility vent is open under the hole -> ~1.2 s drop down the vent
 *   door     Facility exit doors 57 / 58 ARE the Runway hut door (one portal); held open (KEEPOPEN) except during
 *            the film scene from alec_caught until barrels_landed, when they stay shut with the belt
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
#ifndef M_TAU_F
#define M_TAU_F 6.283185307179586f
#endif
#include <ultra64.h>
#include "joy.h"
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
extern void musicTrack1FadeOut(f32);
extern void musicTrack1FadeIn(f32, u16);
extern void musicTrack2Play(s32);
extern void musicTrack2Stop(void);
extern void musicTrack2FadeOut(f32);
extern void musicTrack2FadeIn(f32, u16);
extern u16 musicTrack1GetVolume(void);
extern u16 musicTrack2GetVolume(void);
extern void musicTrack2ApplySeqpVol(u16);
#include "port_ark_geo.h"
#include "port_ark_setup.h"
#include "port_ark_scene.h"
#include "bgfog.h"
extern vec3d g_ForceBondMoveOffset;
extern CurrentEnvironmentRecord g_CurrentEnvironment;
extern float fabsf(float);
extern float atan2f(float, float);
extern s32 portArkSelected(void);
extern u16 joyGetButtonsPressedThisFrame(s8 contpadnum, u16 mask);
extern s32 lvlGetControlsLockedFlag(void);
extern void doorActivatePortal(DoorRecord *door);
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
    f32 jvy;                   /* unused (kept for struct layout); was spring vy */
    s32 jphase;                /* unused (kept for struct layout) */
    s32 envFrom, envTo, envT;  /* soft fog blend between layers */
    s32 musFrom, musTo, musT;  /* music crossfade ticks remaining */
    s32 musDoor;               /* Facility bleed under the open door from Runway */
    StandTile *last;
    s32 done[4];               /* 1 jump done, 2 shaft drop done, 3 Runway reached */
} R;

static s32 s_doorsSkipped[4], s_doorPd[160], s_nDoorPd;
extern stagesetup g_CurrentSetup;
static struct { s32 state, ticks, cleared; f32 rot[3][3], x0, z0, y0, x1, z1, y1; StandTile *floor; } HF;   /* 0 idle, 1 sliding aside, 2 at rest on the ledge */
static s32 s_hatchSeated;
void portArkRtReset(void) { memset(&R, 0, sizeof R); memset(&HF, 0, sizeof HF); memset(s_doorsSkipped, 0, sizeof s_doorsSkipped); s_nDoorPd = 0; s_hatchSeated = 0; portArkMusicReset(); }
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
    f32 ex, ey, ez;
    if (!t) t = R.last;
    if (!t) return;
    R.last = t; R.cur[0] = x; R.cur[1] = feet; R.cur[2] = z;
    ex = x * sc; ey = feet * sc + g_CurrentPlayer->eyeheight; ez = z * sc;
    bp->pos.x = ex; bp->pos.y = ey; bp->pos.z = ez; bp->stan = t;
    /* keep collision434.pos/pos3/collision_position and bondprevpos in lockstep during the scripted ride */
    g_CurrentPlayer->field_488.collision_position.x = g_CurrentPlayer->field_488.pos.x = g_CurrentPlayer->field_488.pos3.x = ex;
    g_CurrentPlayer->field_488.collision_position.y = g_CurrentPlayer->field_488.pos.y = g_CurrentPlayer->field_488.pos3.y = ey;
    g_CurrentPlayer->field_488.collision_position.z = g_CurrentPlayer->field_488.pos.z = g_CurrentPlayer->field_488.pos3.z = ez;
    g_CurrentPlayer->field_488.current_tile_ptr = t;
    g_CurrentPlayer->field_488.current_tile_ptr_for_portals = t;
    g_CurrentPlayer->bondprevpos.x = ex; g_CurrentPlayer->bondprevpos.y = ey; g_CurrentPlayer->bondprevpos.z = ez;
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
    R.st = RT_WALK; R.rides++; R.jvy = 0; R.jphase = 0;
    { coord3d eye = g_CurrentPlayer->prop->pos;
      change_player_pos_to_target(&g_CurrentPlayer->field_488, &eye, t);
      g_CurrentPlayer->previous_collision_info = g_CurrentPlayer->field_488;
      g_CurrentPlayer->bondprevpos = eye;
      /* spawn-style reset of the lag-smoothed eye (field_3B8); a NaN here after the spring
       * re-infects prop xz every tick via field_3C4/3CC and survives ordinary placeAt */
      g_CurrentPlayer->field_3B8.x = eye.x / 0.100000024f;
      g_CurrentPlayer->field_3B8.y = eye.y / 0.100000024f;
      g_CurrentPlayer->field_3B8.z = eye.z / 0.100000024f;
      g_CurrentPlayer->field_3C4 = eye.x;
      g_CurrentPlayer->field_3C8 = eye.y;
      g_CurrentPlayer->field_3CC = eye.z;
    }
    g_CurrentPlayer->field_7C = 0.0f;
    g_CurrentPlayer->speedforwards = 0.0f;
    g_CurrentPlayer->speedsideways = 0.0f;
    g_CurrentPlayer->speedstrafe = 0.0f;
    g_CurrentPlayer->speedtheta = 0.0f;
    g_CurrentPlayer->speedverta = 0.0f;
    g_CurrentPlayer->speedboost = 0.0f;
    g_CurrentPlayer->bondshotspeed.f[0] = g_CurrentPlayer->bondshotspeed.f[1] = g_CurrentPlayer->bondshotspeed.f[2] = 0.0f;
    g_ForceBondMoveOffset.f[0] = g_ForceBondMoveOffset.f[1] = g_ForceBondMoveOffset.f[2] = 0.0f;
    if (g_CurrentPlayer->vv_verta != g_CurrentPlayer->vv_verta || g_CurrentPlayer->vv_verta > 89.0f || g_CurrentPlayer->vv_verta < -89.0f)
        g_CurrentPlayer->vv_verta = -10.0f;
    if (g_CurrentPlayer->vv_theta != g_CurrentPlayer->vv_theta)
        g_CurrentPlayer->vv_theta = 0.0f;
    printf(ARK ": %s: Bond set down at %.1f %.1f %.1f (room %d)\n", what, x, R.cur[1], z, (s32)t->room);
    return 1;
}
#define ARK_ENV_BLEND 90    /* ~1.5 s soft fog / visibility blend at door and ledge transitions */
static EnvironmentRecord *envRec(s32 id)
{
    extern EnvironmentRecord fog_tables[];
    for (EnvironmentRecord *e = fog_tables; e->Id != 0; e++) if ((s32)e->Id == id) return e;
    return NULL;
}
static void envApplyLerp(s32 fromL, s32 toL, f32 u)
{
    EnvironmentRecord *A = envRec(kLayerLevel[fromL > 0 ? fromL : toL]);
    EnvironmentRecord *B = envRec(kLayerLevel[toL]);
    static EnvironmentRecord E;
    if (!A || !B) { fogLoadLevelEnvironment(LEVELID_DAM, 0); return; }
    if (u < 0) u = 0; if (u > 1) u = 1;
    E = *B;
    E.Visibility.BlendMultiplier = A->Visibility.BlendMultiplier + u * (B->Visibility.BlendMultiplier - A->Visibility.BlendMultiplier);
    E.Visibility.FarFog = A->Visibility.FarFog + u * (B->Visibility.FarFog - A->Visibility.FarFog);
    E.Fog.DifferenceFromFarIntensity = (s32)(A->Fog.DifferenceFromFarIntensity + u * (B->Fog.DifferenceFromFarIntensity - A->Fog.DifferenceFromFarIntensity));
    E.Fog.FarIntensity = (s32)(A->Fog.FarIntensity + u * (B->Fog.FarIntensity - A->Fog.FarIntensity));
    E.Sky.Red = (u8)(A->Sky.Red + u * (B->Sky.Red - A->Sky.Red)) & 0xf8;
    E.Sky.Green = (u8)(A->Sky.Green + u * (B->Sky.Green - A->Sky.Green)) & 0xf8;
    E.Sky.Blue = (u8)(A->Sky.Blue + u * (B->Sky.Blue - A->Sky.Blue)) & 0xf8;
    { extern void fogLoadCurrentEnvironment(EnvironmentRecord *e); extern EnvironmentRecord *g_EnvironmentFoundp;
      fogLoadCurrentEnvironment(&E); g_EnvironmentFoundp = B; }
    portBgSetVisibilityForLevel(kLayerLevel[toL]);   /* scale snaps with the target; fog colour lerps */
}
extern void portArkMusicReset(void);
extern s32 portArkMusicBusy(void);
extern void portArkMusicNotifyLayer(s32 layer);
extern void portArkMusicTick(s32 dt, s32 room, s32 hatchOpen, s32 falling);
static void setLayer(s32 L)
{
    if (L == R.layer && R.envT <= 0) return;
    if (L != R.layer) {
        printf(ARK ": layer %d -> %d (%s)\n", R.layer, L, L == 1 ? "Dam" : L == 2 ? "Facility" : "Runway");
        R.envFrom = R.layer >= 1 ? R.layer : L;
        R.envTo = L;
        R.envT = ARK_ENV_BLEND;
        R.layer = L;
        if (R.started) {
            /* Dam->Facility->Facility X->Runway: quantized 8-bar bridges on Track 3
             * (port_ark_music.c). The old 2.5 s Track1/Track2 crossfade is only a fallback. */
            portArkMusicNotifyLayer(L);
            R.musFrom = R.musTo; R.musTo = L;
            if (!portArkMusicBusy() && R.musT <= 0 && R.musFrom != L) {
                musicTrack1FadeOut(2.5f);
                musicTrack2Stop();
                musicTrack2Play(kLayerMusic[L]);
                musicTrack2ApplySeqpVol(0);
                musicTrack2FadeIn(2.5f, VOLUME_MAX);
                R.musT = (s32)(2.5f * 60.0f);
                printf(ARK ": music crossfade %s -> %s (2.5 s, fallback)\n",
                       R.musFrom==1?"Dam":R.musFrom==2?"Facility":R.musFrom==3?"Runway":"?",
                       L==1?"Dam":L==2?"Facility":"Runway");
            }
        } else {
            musicTrack1Play(kLayerMusic[L]);
            R.musTo = L; R.musFrom = L;
        }

        R.started = 1;
    }
    if (R.envT > 0) {
        f32 u = 1.0f - (f32)R.envT / (f32)ARK_ENV_BLEND;
        envApplyLerp(R.envFrom, R.envTo, u);
    } else {
        portBgSetVisibilityForLevel(kLayerLevel[L]);
        fogLoadLevelEnvironment(LEVELID_DAM, 0);
    }
}
static DoorRecord *door(s32 pd) { return pd >= 0 ? (DoorRecord *)setupGetPtrToCommandByIndex(pd) : NULL; }
static s32 boltsCut(void)
{
    s32 cut = 0;
    for (s32 b = 0; b < 20; b++) {
        struct ObjectRecord *o = setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 1 + 2 * b);
        if (o && ((PropDefHeaderRecord *)o)->type == PROPDEF_PROP && !objIsHealthy(o)) cut++;
    }
    return cut;
}
static s32 platePortalIndex(void)
{
    static s32 idx = -2;
    s32 i;
    if (idx != -2) return idx;
    idx = -1;
    if (!g_BgPortals) return -1;
    for (i = 0; g_BgPortals[i].offset_portal; i++) {
        s32 a = g_BgPortals[i].connectedRoom1, b = g_BgPortals[i].connectedRoom2;
        if ((a == ARK_LEDGE_ROOM && b == ARK_R_SHAFT1) || (a == ARK_R_SHAFT1 && b == ARK_LEDGE_ROOM)) { idx = i; break; }
    }
    return idx;
}
static void platePortalSet(s32 open)
{
    s32 i = platePortalIndex();
    if (i < 0) return;
    if (open) g_BgPortals[i].controlbytes1 &= (u8)~1;
    else      g_BgPortals[i].controlbytes1 |= 1;
}
static void hatchPlace(DoorRecord *h, f32 x, f32 y, f32 z)
{
    PropRecord *p = h->prop;
    h->runtime_pos.x = x; h->runtime_pos.y = y; h->runtime_pos.z = z;
    if (p) { p->pos.x = x; p->pos.y = y; p->pos.z = z; }
    for (s32 i = 0; i < 3; i++) for (s32 j = 0; j < 3; j++) h->mtx.m[i][j] = HF.rot[i][j];
}
static void hatchClearHole(DoorRecord *h)
{
    struct collision_data *col = h->ptr_allocated_collisiondata_block;
    h->flags |= PROPFLAG_CANNOT_ACTIVATE;
    h->perimFrac = 0;
    if (col) col->edges = 0;
    h->flags &= ~PROPFLAG_00000100;
    doorActivatePortal(h);
    platePortalSet(1);
    HF.cleared = 1;
    printf(ARK ": laser plate: portal 59|231 idx %d (door portal %d, flags 0x%x)\n", platePortalIndex(), h->portalNumber, (unsigned)h->flags);
    for (s32 b = 0; b < 20; b++) {   /* leftover un-cut bolts would still ring the hole */
        struct ObjectRecord *o = setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 1 + 2 * b);
        if (o && o->prop) o->prop->flags &= ~PROPFLAG_ENABLED;
    }
    printf(ARK ": laser plate: hole is clear, plate sliding onto the ledge\n");
}

/* The Train hatch's origin sits ~4.5 below PT (the old recess). With the recess
 * masked, that leaves the plate sunk in the hole and a rim gap that z-fights
 * with the steel lip / Dam sky. Seat it on the moss from the start, covering
 * the hole; the slide then only moves +X, same height. */
static void hatchSeatFlush(void)
{
    DoorRecord *h = door(ARKS_HATCH_PD);
    f32 sc, ty, dy;
    if (s_hatchSeated || !h || !h->prop || HF.state != 0) return;
    sc = get_room_data_float2();
    ty = (ARK_PT + 1.5f) * sc;
    dy = ty - h->runtime_pos.y;
    for (s32 i = 0; i < 3; i++) for (s32 j = 0; j < 3; j++) HF.rot[i][j] = h->mtx.m[i][j];
    hatchPlace(h, h->runtime_pos.x, ty, h->runtime_pos.z);
    for (s32 b = 0; b < 20; b++) {
        struct ObjectRecord *o = setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 1 + 2 * b);
        if (o && o->prop) o->prop->pos.y += dy;
    }
    s_hatchSeated = 1;
    printf(ARK ": laser plate: seated flush on the ledge (y %.1f, lifted %.1f)\n", ty / sc, dy / sc);
}
static void hatchStartSlide(const char *why)
{
    DoorRecord *h = door(ARKS_HATCH_PD);
    f32 sc;
    if (!h || !h->prop || HF.state != 0) return;
    sc = get_room_data_float2();
    for (s32 i = 0; i < 3; i++) for (s32 j = 0; j < 3; j++) HF.rot[i][j] = h->mtx.m[i][j];
    HF.x0 = h->runtime_pos.x; HF.y0 = h->runtime_pos.y; HF.z0 = h->runtime_pos.z;
    /* +X, fully off the hole (plate is 20 auth wide), still on the ledge (x .. 50) and clear of pad 366 at x -25.
     * Lift onto the moss: in the hole the origin sits ~4.5 below PT (flush with the recess); the same y on the
     * solid ledge buries the plate in the floor, so it must rise to rest flat on top. */
    HF.x1 = (ARK_PLAT_X + 24.0f) * sc; HF.z1 = ARK_PLAT_Z * sc;
    HF.y1 = (ARK_PT + 1.5f) * sc;
    HF.ticks = 0; HF.cleared = 0; HF.state = 1;
    printf(ARK ": laser plate: push (%s) - slides aside onto the ledge\n", why);
}
static void hatchSlideTick(s32 dt)
{
    DoorRecord *h = door(ARKS_HATCH_PD);
    f32 u, sc, x, z;
    if (HF.state != 1 || !h || !h->prop) return;
    HF.ticks += dt > 0 ? dt : 1;
    u = HF.ticks / 80.0f; if (u > 1.0f) u = 1.0f;
    u = u * u * (3.0f - 2.0f * u);   /* smoothstep */
    x = HF.x0 + (HF.x1 - HF.x0) * u;
    z = HF.z0 + (HF.z1 - HF.z0) * u;
    { f32 y = HF.y0 + (HF.y1 - HF.y0) * u; hatchPlace(h, x, y, z); }
    sc = get_room_data_float2();
    if (!HF.cleared && fabsf((x / sc) - ARK_PLAT_X) > 12.0f) hatchClearHole(h);
    if (HF.ticks >= 80) {
        hatchPlace(h, HF.x1, HF.y1, HF.z1);
        if (!HF.cleared) hatchClearHole(h);
        HF.state = 2;
        printf(ARK ": laser plate: at rest on the ledge (%.1f %.1f %.1f)\n", HF.x1 / sc, HF.y1 / sc, HF.z1 / sc);
    }
}
static s32 hatchOpen(void) { return HF.state == 2; }
s32 portArkBlockHatchAutoOpen(DoorRecord *d) { return portArkLive() && d && d == door(ARKS_HATCH_PD); }
s32 portArkHatchActivate(DoorRecord *d, s32 state)
{
    if (!portArkLive() || !d || d != door(ARKS_HATCH_PD)) return 0;
    if (state == DOORSTATE_OPENING && HF.state == 0 && boltsCut() >= 20) hatchStartSlide("use");
    return 1;   /* never let the stock fallaway open / throw the plate down the vent */
}
s32 portArkHatchPush(void)
{
    if (!portArkLive()) return 0;
    if (HF.state == 0) hatchStartSlide("scripted");
    return HF.state;
}
s32 portArkHatchIsOpen(void) { return portArkLive() && hatchOpen(); }

static void startRide(s32 st, const f32 a[3], const f32 b[3], const char *what)
{
    R.st = st; R.t = 0; R.jvy = 0; R.jphase = 0;
    memcpy(R.a, a, sizeof R.a); memcpy(R.b, b, sizeof R.b); memcpy(R.cur, a, sizeof R.cur);
    /* no lvlSetControlsLockedFlag: it zeroes g_ClockTimer and would freeze the ride; hold() overrides Bond every tick */
    printf(ARK ": %s: %.0f %.0f %.0f -> %.0f %.0f %.0f\n", what, a[0], a[1], a[2], b[0], b[1], b[2]);
}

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
static s32 s_dbgHold; static f32 s_dbgH[3];
static s32 s_auditOn; static f32 s_ae[3], s_al[3];
static s32 s_auditKeepLedge;   /* hold stan on room 59 so the moss rim and plate still draw */
static void snapEye(StandTile *tt)
{
    /* hold() sets feet/prop, but the rendered eye lags on field_3B8 / 3C4-3CC */
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop || !tt) return;
    {
        coord3d eye = g_CurrentPlayer->prop->pos;
        change_player_pos_to_target(&g_CurrentPlayer->field_488, &eye, tt);
        g_CurrentPlayer->previous_collision_info = g_CurrentPlayer->field_488;
        g_CurrentPlayer->bondprevpos = eye;
        g_CurrentPlayer->field_3B8.x = eye.x / 0.100000024f;
        g_CurrentPlayer->field_3B8.y = eye.y / 0.100000024f;
        g_CurrentPlayer->field_3B8.z = eye.z / 0.100000024f;
        g_CurrentPlayer->field_3C4 = eye.x;
        g_CurrentPlayer->field_3C8 = eye.y;
        g_CurrentPlayer->field_3CC = eye.z;
    }
}
void portArkDebugHold(s32 on, f32 x, f32 y, f32 z)
{
    s_dbgHold = on;
    s_dbgH[0] = x; s_dbgH[1] = y; s_dbgH[2] = z;
    if (!on) { s_auditOn = 0; s_auditKeepLedge = 0; }
}
static void applyAuditLook(void)
{
    f32 dx, dy, dz, dhz;
    if (!s_auditOn || !g_CurrentPlayer) return;
    dx = s_al[0] - s_ae[0]; dy = s_al[1] - s_ae[1]; dz = s_al[2] - s_ae[2];
    dhz = sqrtf(dx * dx + dz * dz);
    g_CurrentPlayer->vv_theta = (M_TAU_F - atan2f(dx, dz)) * (360.0f / M_TAU_F);
    if (g_CurrentPlayer->vv_theta >= 360.0f) g_CurrentPlayer->vv_theta -= 360.0f;
    if (g_CurrentPlayer->vv_theta < 0.0f) g_CurrentPlayer->vv_theta += 360.0f;
    g_CurrentPlayer->vv_verta = atan2f(dy, dhz > 0.05f ? dhz : 0.05f) * 57.29578f;
    if (g_CurrentPlayer->vv_verta > 89.0f) g_CurrentPlayer->vv_verta = 89.0f;
    if (g_CurrentPlayer->vv_verta < -89.0f) g_CurrentPlayer->vv_verta = -89.0f;
    /* A look target below the eye must pitch down: force-draw of shaft 1 / F13
     * and the depth-acceptance cameras key off verta < -20. */
    if (s_al[1] < s_ae[1] - 1.0f && g_CurrentPlayer->vv_verta > -20.0f)
        g_CurrentPlayer->vv_verta = -89.0f;
    g_CurrentPlayer->speedtheta = 0.0f;
    g_CurrentPlayer->speedverta = 0.0f;
}
void portArkAuditEye(s32 on, f32 x, f32 y, f32 z, f32 lx, f32 ly, f32 lz)
{
    s_auditOn = on;
    if (!on) s_auditKeepLedge = 0;
    s_ae[0] = x; s_ae[1] = y; s_ae[2] = z;
    s_al[0] = lx; s_al[1] = ly; s_al[2] = lz;
    applyAuditLook();
}
/* Same scripted eye, but stan stays on the ledge (room 59) so Dam moss and the
 * pushed plate remain in the drawn set while the camera leans over the hole. */
void portArkAuditEyeLedge(s32 on, f32 x, f32 y, f32 z, f32 lx, f32 ly, f32 lz)
{
    s_auditKeepLedge = on ? 1 : 0;
    portArkAuditEye(on, x, y, z, lx, ly, lz);
}
/* Re-apply the scripted eye after bondviewMovePlayerUpdateViewport, which otherwise
 * rebuilds field_3B8/3C4 from collision and can leave the render camera on the ledge
 * (or at the last photo pose) while stan already says shaft 1. */
void portArkAfterViewport(void)
{
    StandTile *tt;
    if (!portArkLive() || !g_CurrentPlayer || !g_CurrentPlayer->prop) return;
    if (s_dbgHold || s_auditOn) {
        f32 hx = s_dbgH[0], hy = s_dbgH[1], hz = s_dbgH[2];
        if (s_auditOn) {
            f32 sc = get_room_data_float2();
            f32 eh = sc > 0.01f ? (g_CurrentPlayer->eyeheight / sc) : 39.1f;
            hx = s_ae[0]; hy = s_ae[1] - eh; hz = s_ae[2];
        }
        if (s_auditKeepLedge) {
            static const u8 kLedgeHold[] = { ARK_LEDGE_ROOM, 0xff };
            tt = tileBelow(ARK_PLAT_X, ARK_PT + 20.0f, ARK_PLAT_Z + ARK_HOLE_Z + 4.0f, kLedgeHold);
            if (!tt) tt = tileBelow(ARK_LAND_X, ARK_PT + 20.0f, ARK_LAND_Z, kLedgeHold);
        } else if (hy > ARK_VENT_FLOOR + 6.0f)
            tt = portArkTile(4, ARK_T_S1);
        else {
            static const u8 kVentHold[] = { ARK_F_BASE + 13, 0xff };
            tt = tileBelow(hx, ARK_VENT_FLOOR + 30.0f, hz, kVentHold);
        }
        if (!tt) tt = R.last;
        if (tt) {
            hold(hx, hy, hz, tt);
            snapEye(tt);
        }
        if (s_auditOn) applyAuditLook();
    }
    if (R.st == RT_DROP && R.last && !s_dbgHold && !s_auditOn) {
        f32 sc = get_room_data_float2();
        f32 eh = sc > 0.01f ? (g_CurrentPlayer->eyeheight / sc) : 39.1f;
        f32 ey = R.cur[1] + eh;
        hold(R.cur[0], R.cur[1], R.cur[2], R.last);
        snapEye(R.last);
        /* The default eye sits 39 auth above the feet, so for the first metres of
         * the drop the camera is still above the plate while stan is already in
         * shaft 1 - with a tight portal that is an empty fog frame. Keep the
         * render eye just under the lip until the normal height fits inside. */
        if (R.cur[1] < ARK_PT - 0.5f && ey > ARK_PT - 1.5f) {
            f32 ty = (ARK_PT - 1.5f) * sc;
            g_CurrentPlayer->field_3C8 = ty;
            g_CurrentPlayer->field_3B8.y = ty / 0.100000024f;
            g_CurrentPlayer->prop->pos.y = ty;
        }
    }
}
void portArkRtTick(void)
{

    PropRecord *bp;
    f32 sc, fx, fy, fz;
    s32 dt, room;
    if (!portArkLive() || !g_CurrentPlayer || !(bp = g_CurrentPlayer->prop) || !bp->stan) return;
    hatchSeatFlush();
    if (g_ClockTimer <= 0) return;
    dt = g_ClockTimer;
    sc = get_room_data_float2();
    fx = bp->pos.x / sc; fy = g_CurrentPlayer->field_70 / sc; fz = bp->pos.z / sc;
    if (R.st != RT_WALK) fy = R.cur[1];   /* riding: the scripted feet, not the stan floor the engine re-snaps to */
    room = bp->stan->room;
    setLayer(R.st == RT_FALL ? 1 : layerOf(room));
    portArkMusicTick(dt, room, hatchOpen(), R.st == RT_FALL || R.st == RT_DROP);
    portArkSceneTick();
    if (R.envT > 0) { R.envT -= dt; if (R.envT < 0) R.envT = 0; if (R.envT == 0) envApplyLerp(R.envTo, R.envTo, 1.0f); }
    if (R.musT > 0) {
        R.musT -= dt;
        if (R.musT < 0) R.musT = 0;
        if ((R.musT % 30) == 0 || R.musT == 0) printf(ARK ": music vol track1=%u track2=%u (xfade %d left)\n",
            (unsigned)musicTrack1GetVolume(), (unsigned)musicTrack2GetVolume(), R.musT);
        if (R.musT == 0) {
            musicTrack1Stop();
            /* Track2 holds the new area; fold it onto Track1 so the next crossfade has a clean source */
            musicTrack1Play(kLayerMusic[R.musTo]);
            musicTrack2Stop();
            printf(ARK ": music crossfade done -> %s (vol1=%u)\n",
                   R.musTo==1?"Dam":R.musTo==2?"Facility":"Runway", (unsigned)musicTrack1GetVolume());
        }
    }
    /* Facility ambience faintly audible from the Runway side near the open shared door */
    {
        f32 dx = fx - (ARK_DOOR_X0 + ARK_DOOR_X1) * 0.5f, dz = fz - ARK_DOOR_Z;
        s32 near = (R.layer == 3 && dx * dx + dz * dz < 120.0f * 120.0f);
        if (near && !R.musDoor && R.musT <= 0 && !portArkMusicBusy()) {
            musicTrack2Play(M_FACILITY);
            musicTrack2ApplySeqpVol(musicTrack1GetVolume() / 5);   /* ~20 % */
            R.musDoor = 1;
            printf(ARK ": music door-bleed: Facility at 20%% under Runway\n");
        } else if (!near && R.musDoor && R.musT <= 0) {
            musicTrack2FadeOut(1.0f);
            R.musDoor = 0;
            printf(ARK ": music door-bleed: off\n");
        }
    }
    if (R.layer == 3 && !R.done[3]) { R.done[3] = 1; printf(ARK ": Runway reached through the shared door\n"); }
    {   /* shared door 57/58: KEEPOPEN, except locked from alec_caught until barrels_landed */
        s32 lock = portArkSceneDoorsLocked();
        for (s32 k = 0; k < 2; k++) {
            DoorRecord *d = door(kArksExitDoors[k]);
            if (!d || !d->prop) continue;
            if (lock) {
                d->flags &= ~PROPFLAG_DOOR_KEEPOPEN;
                if (d->openstate == DOORSTATE_OPENING || (d->openstate == DOORSTATE_STATIONARY && d->openPosition > 0.001f))
                    doorActivate(d, DOORSTATE_CLOSING);
            } else {
                d->flags |= PROPFLAG_DOOR_KEEPOPEN;
                if (d->openstate == DOORSTATE_CLOSING || (d->openstate == DOORSTATE_STATIONARY && d->openPosition < d->maxFrac - 0.001f)) doorActivate(d, DOORSTATE_OPENING);
            }
        }
    }
    /* after the 20 bolts are cut, Bond pushes the plate aside with use/B; it slides onto the ledge. A 20 s
     * fallback on the ledge (only if all bolts are already cut) starts the same slide so a missed B never dead-ends. */
    if (R.done[1] && room == ARK_LEDGE_ROOM && fabsf(fy - ARK_PT) < 30.0f) {
        s32 cut = boltsCut();
        f32 dx = fx - ARK_PLAT_X, dz = fz - ARK_PLAT_Z;
        if (cut != R.boltsCut) { R.boltsCut = cut; R.plateT = 0; }
        if (HF.state == 0 && cut >= 20 && dx * dx + dz * dz < 40.0f * 40.0f
            && !lvlGetControlsLockedFlag() && joyGetButtonsPressedThisFrame(0, B_BUTTON))
            hatchStartSlide("use");
        if (HF.state == 0 && cut >= 20 && !R.plateFallback && (R.plateT += dt) > 20 * 60) {
            hatchStartSlide("fallback"); R.plateFallback = 1;
        }
    }
    platePortalSet(HF.cleared || HF.state == 2);
    if (HF.state == 1) hatchSlideTick(dt);
    switch (R.st) {
    case RT_WALK:
        if (room == 64 && !R.done[1] && g_CameraMode == CAMERAMODE_FP) {
            f32 a[3] = { fx, fy, fz }, b[3] = { ARK_LAND_X, ARK_PT, ARK_LAND_Z };   /* stock pad 366 on the ledge */
            startRide(RT_FALL, a, b, "jump");
        } else if (!s_dbgHold && !s_auditOn && hatchOpen() && !R.done[2] && fabsf(fx - ARK_PLAT_X) < ARK_HOLE_X - 2.0f && fabsf(fz - ARK_PLAT_Z) < ARK_HOLE_Z - 2.0f && fabsf(fy - ARK_PT) < 30.0f) {
            f32 a[3] = { ARK_PLAT_X, ARK_PT, ARK_PLAT_Z }, b[3] = { ARK_PLAT_X, ARK_VENT_FLOOR, ARK_PLAT_Z };
            startRide(RT_DROP, a, b, "shaft drop");
        }
        break;
    case RT_FALL: {   /* free-fall with stock g + Z-drift, then an analytic soft land (1-2 bobs, no feedback spring) */
        static const u8 kRooms[] = { 64, 51, ARK_LEDGE_ROOM, 0xff };
        static const u8 kPlat[] = { ARK_LEDGE_ROOM, 0xff };
        /* total ~ stock FALL_T; last SOFT_T ticks: ease onto the ledge with a decaying sin bob */
        enum { FALL_TOTAL = 320, SOFT_T = 70 };
        f32 u, x, y, z, soft;
        R.t += dt;
        if (R.t >= FALL_TOTAL) { land(R.b[0], R.b[1], R.b[2], kPlat, "jump"); R.done[1] = 1; break; }
        u = R.t / (f32)FALL_TOTAL;
        x = R.a[0] + (R.b[0] - R.a[0]) * sm(u * 1.12f);
        z = R.a[2] + (R.b[2] - R.a[2]) * sm(u * 1.12f);
        /* quadratic free-fall until the soft window, then settle with 2 small bobs (~amp 18 auth, decays) */
        if (R.t < FALL_TOTAL - SOFT_T) {
            f32 uf = R.t / (f32)(FALL_TOTAL - SOFT_T);
            y = R.a[1] + (R.b[1] + 22.0f - R.a[1]) * uf * uf;   /* arrive a little above the ledge */
        } else {
            soft = (R.t - (FALL_TOTAL - SOFT_T)) / (f32)SOFT_T;   /* 0..1 */
            { f32 e = 1.0f - soft; f32 bob = 18.0f * e * e * sinf(soft * 6.2831853f * 2.0f); /* 2 bobs, amp→0 */
              y = R.b[1] + 22.0f * (1.0f - sm(soft)) + bob; }
            x = x + (R.b[0] - x) * sm(soft);
            z = z + (R.b[2] - z) * sm(soft);
        }
        { StandTile *tt = tileBelow(x, y + 5.0f, z, kRooms); hold(x, y, z, tt); }
        break; }
    case RT_DROP: {
        static const u8 kRooms[] = { ARK_LEDGE_ROOM, 0xff };
        static const u8 kVent[] = { ARK_F_BASE + 13, 0xff };
        f32 u = (R.t += dt) / (f32)DROP_T, y = R.a[1] + (R.b[1] - R.a[1]) * u * u;
        /* v0.2.4: no recess - shaft 1 starts at the plate */
        StandTile *t = y > ARK_PT - 4.0f ? tileBelow(R.a[0], ARK_PT + 5.0f, R.a[2], kRooms) : y > ARK_CAPY ? portArkTile(4, ARK_T_S1) : tileBelow(R.a[0], ARK_CAPY - 1.0f, R.a[2], kVent);
        if (u >= 1.0f) { land(R.b[0], R.b[1], R.b[2], kVent, "shaft drop"); R.done[2] = 1; break; }
        hold(R.a[0], y, R.a[2], t);
        snapEye(t);
        break; }
    }
    if (s_dbgHold) {
        StandTile *tt;
        if (s_dbgH[1] > ARK_VENT_FLOOR + 6.0f)
            tt = portArkTile(4, ARK_T_S1);   /* well is shaft 1; tileBelow would fall through to the vent */
        else {
            static const u8 kVentHold[] = { ARK_F_BASE + 13, 0xff };
            tt = tileBelow(s_dbgH[0], ARK_VENT_FLOOR + 30.0f, s_dbgH[2], kVentHold);
        }
        if (!tt) tt = R.last;
        hold(s_dbgH[0], s_dbgH[1], s_dbgH[2], tt);
        snapEye(tt);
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
    /* v0.2.4: if the stock fallaway still turns the plate into a projectile, freeze it and run the slide instead. */
    if (!portArkLive() || !obj || obj != setupGetPtrToCommandByIndex(ARKS_HATCH_PD)) return 0;
    if (!(obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) || !obj->projectile) return 0;
    obj->projectile->age = 0;
    obj->projectile->speed.x = obj->projectile->speed.y = obj->projectile->speed.z = 0.0f;
    if (HF.state == 0) hatchStartSlide("projectile");
    if (HF.state == 1) hatchSlideTick(g_ClockTimer > 0 ? g_ClockTimer : 1);
    if (HF.state == 2) {
        projectileFree(obj->projectile); obj->projectile = NULL;
        obj->runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE;
    }
    return 1;
}
s32 portArkHatchFallState(f32 *y)
{
    if (y) {
        DoorRecord *h = door(ARKS_HATCH_PD);
        f32 sc = get_room_data_float2();
        *y = h && h->prop ? h->prop->pos.y / sc : 0.0f;
    }
    return HF.state;
}
s32 portArkHatchPos(f32 *x, f32 *y, f32 *z)
{
    DoorRecord *h = door(ARKS_HATCH_PD);
    f32 sc = get_room_data_float2();
    if (!h || !h->prop) return 0;
    if (x) *x = h->prop->pos.x / sc;
    if (y) *y = h->prop->pos.y / sc;
    if (z) *z = h->prop->pos.z / sc;
    return HF.state;
}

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

/* ------------------------------------------------------------------ per-room fog (v0.2.2)
 * The global environment follows Bond (with a soft blend at layer changes). Each drawn room also gets its own
 * layer's fog colour / intensity so Facility stays green when seen from the Runway (and vice versa). Hooked from
 * bg.c just before fogSetRenderFogColor. Shaft / loft use Facility's record; Dam rooms use Dam's. With gas on,
 * Facility rooms use the ALT (toxic) green. */
void portArkRoomFogApply(s32 room)
{
    EnvironmentRecord *e, *ed, *ef;
    s32 L, id, vent = ARK_F_BASE + 13;
    f32 ey, u;
    if (!portArkLive() || room <= 0) return;
    L = sideOf(room) == 0 ? 1 : (room == ARK_R_SHAFT1 ? 2 : layerOf(room));
    if (L < 1 || L > 3) L = 2;
    id = kLayerLevel[L];
    if (L == 2 && R.gasReleased && R.gasOn) id = LEVELID_FACILITY + ENVIRONMENTDATA_ALT;
    e = envRec(id);
    if (!e) return;
    g_CurrentEnvironment.Red = e->Sky.Red;
    g_CurrentEnvironment.Green = e->Sky.Green;
    g_CurrentEnvironment.Blue = e->Sky.Blue;
    g_CurrentEnvironment.DifferenceFromFarIntensity = e->Fog.DifferenceFromFarIntensity;
    g_CurrentEnvironment.FarIntensity = e->Fog.FarIntensity;
    /* in the well, lerp Dam -> Facility fog by eye height so the cap is not a look/fog pop */
    if (g_CurrentPlayer && (room == ARK_R_SHAFT1 || room == vent)) {
        ey = g_CurrentPlayer->field_3C8 / get_room_data_float2();
        if (ey > ARK_VENT_FLOOR - 20.0f && ey < ARK_PT + 80.0f) {
            u = (ARK_PT - ey) / (ARK_PT - ARK_CAPY);
            if (u < 0.0f) u = 0.0f;
            if (u > 1.0f) u = 1.0f;
            ed = envRec(kLayerLevel[1]);
            ef = envRec((R.gasReleased && R.gasOn) ? LEVELID_FACILITY + ENVIRONMENTDATA_ALT : kLayerLevel[2]);
            if (ed && ef) {
                g_CurrentEnvironment.Red = ed->Sky.Red + (s32)((ef->Sky.Red - ed->Sky.Red) * u);
                g_CurrentEnvironment.Green = ed->Sky.Green + (s32)((ef->Sky.Green - ed->Sky.Green) * u);
                g_CurrentEnvironment.Blue = ed->Sky.Blue + (s32)((ef->Sky.Blue - ed->Sky.Blue) * u);
                g_CurrentEnvironment.FarIntensity = ed->Fog.FarIntensity + (s32)((ef->Fog.FarIntensity - ed->Fog.FarIntensity) * u);
                g_CurrentEnvironment.DifferenceFromFarIntensity = ed->Fog.DifferenceFromFarIntensity
                    + (s32)((ef->Fog.DifferenceFromFarIntensity - ed->Fog.DifferenceFromFarIntensity) * u);
            }
        }
    }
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
        else if (cs == 2 || cam == vent) {
            ok = rs != 0 || open;
            /* looking down the well: Dam rooms through the plate portal (slack) would
             * composite the ledge into a void-like exterior view. Looking up still shows Dam sky. */
            if (ok && g_CurrentPlayer && g_CurrentPlayer->vv_verta < -20.0f)
                ok = (r == ARK_R_SHAFT1 || r == vent);
        }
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

/* Pull shaft 1 and the Facility vent into the drawn set when looking down the
 * open hole (from the ledge or from inside the well). Portal slack alone missed
 * F13 at shallow ledge angles and mid-fall, leaving a vanishing-point / sky void. */
void portArkForceShaftRooms(void)
{
    extern s32 sub_GAME_7F0B39BC(s32 curroom, s32 unk1, void *screensize, s32 next);
    extern s32 g_BgCurrentRoom;
    const s32 vent = ARK_F_BASE + 13;
    s32 cam, lookdown, inwell, onledge;
    if (!portArkLive() || !hatchOpen() || !g_CurrentPlayer) return;
    cam = g_BgCurrentRoom;
    lookdown = g_CurrentPlayer->vv_verta < -20.0f;
    inwell = (cam == ARK_R_SHAFT1 || cam == vent);
    onledge = lookdown && sideOf(cam) == 0;
    if (!inwell && !onledge) return;
    sub_GAME_7F0B39BC(ARK_R_SHAFT1, 0, &g_CurrentPlayer->screensize, 1);
    sub_GAME_7F0B39BC(vent, 0, &g_CurrentPlayer->screensize, 1);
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

/* --ark-spawn-bungee: place Bond on the walkway a few steps behind stock pad 330, on the floor, facing the jump. */
void portArkBungeeSpawn(struct coord3d *pos, StandTile **stan, f32 *stanh, f32 *look)
{
    extern stagesetup g_CurrentSetup;
    extern f32 bondviewYPositionRelated(StandTile *tile, f32 x, f32 z);
    extern s32 portArkSpawnBungee(void);
    extern s32 portArkSpawnGashall(void);
    PadRecord *pd;
    f32 sc, lx, lz, len, ax, ay, az, feet;
    StandTile *t = NULL;
    s32 d;
    if ((!portArkSpawnBungee() && !portArkSpawnGashall()) || !portArkSelected() || !pos || !stan) return;
    if (portArkSpawnGashall()) {
        /* Hall south of the tanks, facing north, before mines are placed. */
        f32 x = 1920.0f, y = -6725.6f + 40.0f, z = -1220.0f, fl;
        sc = get_room_data_float2();
        t = tileBelow(x, y, z, NULL);
        if (!t) {
            printf(ARK ": gashall spawn: no floor at %.0f %.0f %.0f; keeping the normal start\n", x, y, z);
            return;
        }
        fl = bondviewYPositionRelated(t, x * sc, z * sc) / sc;
        pos->x = x * sc; pos->z = z * sc;
        *stan = t;
        *stanh = fl * sc;
        pos->y = g_CurrentPlayer->eyeheight + *stanh;
        g_CurrentPlayer->field_70 = *stanh;
        *look = 0.0f; /* face +Z / north, toward the tanks and the cart */
        g_CurrentPlayer->vv_verta = 0.0f;
        printf(ARK ": gashall spawn: Bond at %.1f %.1f %.1f (room %d), facing the tanks\n", x, fl, z, (s32)t->room);
        return;
    }
    if (!g_CurrentSetup.pads || 330 >= ARKS_NP_D) return;
    pd = &g_CurrentSetup.pads[330];
    sc = get_room_data_float2();
    if (sc < 0.01f) return;
    lx = pd->look.x; lz = pd->look.z;
    len = sqrtf(lx * lx + lz * lz);
    if (len < 0.001f) { lx = 0.0f; lz = 1.0f; len = 1.0f; }
    lx /= len; lz /= len;
    /* farthest solid floor behind the pad that is not already room 64 (the platform) */
    for (d = 80; d >= 20 && !t; d -= 10) {
        f32 x = (pd->pos.x - lx * (f32)d * sc) / sc, z = (pd->pos.z - lz * (f32)d * sc) / sc;
        f32 y = pd->pos.y / sc + 30.0f;
        StandTile *c = tileBelow(x, y, z, NULL);
        f32 fl;
        if (!c) continue;
        fl = bondviewYPositionRelated(c, x * sc, z * sc) / sc;
        if (!(fl == fl) || fabsf(fl - pd->pos.y / sc) > 40.0f) continue;
        if ((s32)c->room == 64) continue;
        t = c; ax = x; ay = fl; az = z; feet = fl;
    }
    if (!t) {
        printf(ARK ": bungee spawn: no floor behind pad 330; keeping the normal Dam start\n");
        return;
    }
    pos->x = ax * sc; pos->z = az * sc;
    *stan = t;
    *stanh = feet * sc;
    pos->y = g_CurrentPlayer->eyeheight + *stanh;
    g_CurrentPlayer->field_70 = *stanh;
    *look = M_TAU_F - atan2f(lx, lz);
    if (*look >= M_TAU_F) *look -= M_TAU_F;
    g_CurrentPlayer->vv_verta = -8.0f;
    printf(ARK ": bungee spawn: Bond at %.1f %.1f %.1f (room %d), facing the jump, %.0f auth before pad 330\n",
           ax, feet, az, (s32)t->room, sqrtf((ax - pd->pos.x / sc) * (ax - pd->pos.x / sc) + (az - pd->pos.z / sc) * (az - pd->pos.z / sc)));
}
