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
extern void *memset(void *, int, size_t);   /* include/string.h (port stub) has no memset / strcmp */
extern int strcmp(const char *, const char *);
extern void portArkMusicReset(void);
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
#include "port_ark_setup3.h"
extern s32 portArkFull(void);   /* v0.3: 1 = the full setup (guards, AI, objectives, doors) runs */
/* v0.3: the walkthrough names resolve to the full setup's indices while it runs, so the v0.2 lines stay as they are */
enum { ARKS_HATCH_PD_WT = ARKS_HATCH_PD };
#undef ARKS_HATCH_PD
#define ARKS_HATCH_PD (portArkFull() ? ARKS3_HATCH_PD : ARKS_HATCH_PD_WT)
static const s16 *const kArksExitDoorsWT = kArksExitDoors;
#define kArksExitDoors (portArkFull() ? kArks3ExitDoors : kArksExitDoorsWT)
#define ARK_NPDX (portArkFull() ? ARKS3_NPD : ARKS_NPD)
/* propdef index -> layer 1 Dam, 2 Facility, 3 Runway (the Train hatch block counts as Dam) */
static inline s32 arkPdLayer(s32 pd)
{
    if (pd < 0 || pd >= ARK_NPDX) return 0;
    if (portArkFull()) return pd < ARKS3_PD_F0 ? 1 : pd < ARKS3_PD_R0 ? 2 : pd < ARKS3_PD_T0 ? 3 : 1;
    return kArksPd[pd].src == 1 ? 2 : kArksPd[pd].src == 2 ? 3 : 1;
}
#include "port_ark_scene.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_dec.h"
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
extern void chrobjCollisionRelated(ObjectRecord *obj);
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
    s32 envL;                  /* v0.2.10: the environment's layer (= layer, but Dam in the open shaft / F13 well) */
    s32 musFrom, musTo, musT;  /* music crossfade ticks remaining */
    s32 musDoor;               /* Facility bleed under the open door from Runway */
    s32 musDropLogged;
    s32 landT;                 /* v0.2.8 landing dip ticks */
    StandTile *last;
    s32 done[4];               /* 1 jump done, 2 shaft drop done, 3 Runway reached */
    f32 v0[2];                 /* v0.2.12: Bond's walking velocity (auth / tick, xz) when the drop starts */
} R;

static s32 s_doorsSkipped[4], s_doorPd[160], s_nDoorPd;
extern stagesetup g_CurrentSetup;
static s32 s_arrived;   /* v0.3: bit 2 / 3 = the Facility / Runway start loadout credited */
static struct { s32 state, ticks, cleared; f32 rot[3][3], x0, z0, y0, x1, z1, y1; StandTile *floor; f32 ylo, yhi; } HF;   /* ylo / yhi: model bottom / top below / above the origin (live) */   /* 0 idle, 1 sliding aside, 2 at rest on the ledge */
static s32 s_hatchSeated;
static s32 s_finaleSpawnDone, s_finaleSpawnWait;   /* --ark-spawn-finale: once per level load (were function statics that survived a restart) */
extern void portArkAiReset(const char *why);   /* GM-26: the Arkhangelsk AI layer (port_ark_ai.c) */
void portArkRtReset(void) { memset(&R, 0, sizeof R); memset(&HF, 0, sizeof HF); memset(s_doorsSkipped, 0, sizeof s_doorsSkipped); s_nDoorPd = 0; s_arrived = 0; s_hatchSeated = 0; s_finaleSpawnDone = 0; s_finaleSpawnWait = 0; portArkMusicReset(); facend_dec_forget("level load"); facend_reset_all("level load"); portArkAiReset("level load"); }   /* phase 0.4: the finale machine, its roles and the legacy facend state, on every load / restart */
s32 portArkGasState(s32 *coughs, f32 *damage, s32 *entries) { if (coughs) *coughs = R.gasCoughs; if (damage) *damage = R.gasDamage; if (entries) *entries = R.gasEntries; return R.gasOn; }
s32 portArkGasReleased(void) { return R.gasReleased; }
/* v0.3 full: Bond arrives in the Facility (lv 2) / on the Runway (lv 3) -> that part's stock start loadout (its
 * intro ITEM / AMMO records) is credited once, as if the part had been started on its own */
extern int bondinvAddInvItem(ITEM_IDS item);
extern int bondinvAddDoublesInvItem(ITEM_IDS right, ITEM_IDS left);
extern void give_cur_player_ammo(s32, s32);
extern void weaponLoadProjectileModels(s32 item);
static void arkArrive(s32 lv)
{
    s32 n = 0;
    if (!portArkFull() || (s_arrived & (1 << lv))) return;
    s_arrived |= 1 << lv;
    for (s32 i = 0; i < ARKS3_NARRIVE; i++) {
        const Arks3Arrive *A = &kArks3Arrive[i];
        if (A->lv != lv) continue;
        if (A->kind == 1) {
            weaponLoadProjectileModels(A->a);
            if (A->b >= 0) { weaponLoadProjectileModels(A->b); bondinvAddDoublesInvItem((ITEM_IDS)A->a, (ITEM_IDS)A->b); }
            else bondinvAddInvItem((ITEM_IDS)A->a);
        } else give_cur_player_ammo(A->a, A->b);
        n++;
    }
    printf(ARK ": arrival in the %s: its stock start loadout credited (%d intro records)\n", lv == 2 ? "Facility" : "Runway", n);
}
s32 portArkArrived(void) { return s_arrived; }
s32 portArkRtState(s32 *layer, s32 *done) { if (layer) *layer = R.layer; if (done) for (s32 i = 0; i < 4; i++) done[i] = R.done[i]; return R.st; }
s32 portArkEnvLevel(s32 level) { s32 L = R.envL ? R.envL : R.layer; return portArkLive() && L >= 1 && L <= 3 ? kLayerLevel[L] : level; }

static f32 expRough(f32 x) { f32 y = 1.0f + x / 256.0f; if (y < 0) y = 0; for (s32 i = 0; i < 8; i++) y *= y; return y; }   /* (1 + x/256)^256; no libm expf here */
static f32 sm(f32 t) { if (t <= 0) return 0; if (t >= 1) return 1; return t * t * (3 - 2 * t); }
static StandTile *tileBelow(f32 x, f32 y, f32 z, const u8 *rooms)
{
    f32 sc = get_room_data_float2(); coord3d q; q.x = x * sc; q.y = y * sc; q.z = z * sc;
    return stanFindTileBelowPos(&q, (u8 *)rooms, NULL);
}
/* v0.2.12 (Rudi: the drop into the Facility felt like a camera reset): change_player_pos_to_target resets the view
 * vectors (applied_view = +X, up = +Y, theta_transform = +Z). MoveBond rebuilds them from theta / verta every frame,
 * but every re-pose AFTER MoveBond (snapEye in portArkAfterViewport, each tick of the drop) left the reset ones in
 * place for the render: the whole drop was drawn looking level along +X, then the player's view came back at the
 * landing. Every re-pose here keeps the view vectors. */
static s32 s_stockEye = 1;   /* off for the scripted audit / still / debug cameras (they place the eye exactly) */
/* v0.2.12: the stock eye over the feet (bondviewUpdatePlayerCollisionPositionFields): collision eye = feet + eye
 * height (+ head / duck offset, at least 30), the drawn eye a little lower when looking down (field_29C0). The
 * scripted rides used feet + eyeheight for both, so the camera jumped at every ride start / end (~0.6 up / down). */
static f32 stockEyeAbove(void)
{
    f32 phi = g_CurrentPlayer->eyeheight + (g_CurrentPlayer->field_88 + g_CurrentPlayer->ducking_height_offset) * g_playerPerm->player_perspective_height;
    return phi < 30.0f ? 30.0f : phi;
}
static f32 stockLookDrop(void)
{
    return g_CurrentPlayer->vv_verta < 0.0f ? -(1.0f - g_CurrentPlayer->vv_cosverta) * g_CurrentPlayer->field_29C0 : 0.0f;
}
static void repose(coord3d *eye, StandTile *t)
{
    struct coord3d v1 = g_CurrentPlayer->field_488.applied_view, v2 = g_CurrentPlayer->field_488.applied_view2, tt = g_CurrentPlayer->field_488.theta_transform;
    change_player_pos_to_target(&g_CurrentPlayer->field_488, eye, t);
    g_CurrentPlayer->field_488.applied_view = v1; g_CurrentPlayer->field_488.applied_view2 = v2; g_CurrentPlayer->field_488.theta_transform = tt;
    if (s_stockEye) g_CurrentPlayer->field_488.pos.y = eye->y + stockLookDrop();
}
static void hold(f32 x, f32 feet, f32 z, StandTile *t)
{
    f32 sc = get_room_data_float2();
    PropRecord *bp = g_CurrentPlayer->prop;
    f32 ex, ey, ez;
    if (!t) t = R.last;
    if (!t) return;
    R.last = t; R.cur[0] = x; R.cur[1] = feet; R.cur[2] = z;
    ex = x * sc; ey = feet * sc + (s_stockEye ? stockEyeAbove() : g_CurrentPlayer->eyeheight); ez = z * sc;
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
    /* v0.2.12: the engine's floor height + its lag too, as the stock spawn does (bondview2.c). Left at the old
     * floor, bondviewUpdatePlayerY kept the OLD height whenever a tile edge was within reach (walls, railings) -
     * after ark_bungee Bond hung at the previous floor height / was wedged until he got away from the edge. */
    g_CurrentPlayer->stanHeight = feet * sc;
    g_CurrentPlayer->field_6C = feet * sc / 0.17000002f;
    if (s_stockEye) g_CurrentPlayer->field_488.pos.y = ey + stockLookDrop();   /* the drawn eye, as stock */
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
      repose(&eye, t);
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
    if (u < 0) u = 0;
    if (u > 1) u = 1;
    E = *B;
    /* v0.2.8: the visibility distances snap with the target (like the visibility scale below). Blending them
     * mixed Dam's distances into Facility's scale for ~1.5 s after every Dam <-> Facility switch: the far
     * clip fell inside the well and the whole shaft vanished to the clear colour (blue / empty frames
     * right after the drop passed under the plate, and on the way back up). */
    E.Visibility = B->Visibility;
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
extern void portArkMusicTick(s32 dt, s32 room, s32 hatchOpen, s32 dropping);
extern s32 portArkMusicFallback(void);
extern s32 portArkMusicPhase(void);
extern void portArkMusicStartIn(s32 layer);
extern s32 portArkMusicFrozen(void);
extern s32 portArkMusicRunX(void);
extern s32 g_musicXTrack2CurrentTrackNum;
/* 5.2: music hooks for port_ark_music.c */
s32 portArkMusicBondDead(void) { return g_CurrentPlayer && g_CurrentPlayer->bonddead; }
/* after the watch: the stock resume faded the watch music out of Track 2, which held the door bleed -> re-arm it */
void portArkRtMusicResume(void) { if (R.musDoor) { R.musDoor = 0; printf(ARK ": music door-bleed: re-armed after the watch\n"); } }
/* v0.2.10 (Rudi: looking up from the vent the open hole showed only a dark rock square): with the plate pushed
 * aside, Bond in shaft 1 or the F13 well sees the Dam through the hole - the Dam environment (sky, Dam
 * visibility scale and far clip) is used there, so the dam wall and the sky are drawn like a real opening.
 * Only the environment follows; the layer (music, gas, scene) stays Facility. */
static s32 s_envRoom;
static s32 envLayerFor(s32 L)
{
    if (L == 2 && HF.cleared && (s_envRoom == ARK_R_SHAFT1 || s_envRoom == ARK_F_BASE + 13)) return 1;
    return L;
}
static void setLayer(s32 L)
{
    s32 E = envLayerFor(L);
    if (E != R.envL) {
        printf(ARK ": environment %d -> %d (%s%s)\n", R.envL, E, E == 1 ? "Dam" : E == 2 ? "Facility" : "Runway", E != L ? ", open hole above" : "");
        R.envFrom = R.envL >= 1 ? R.envL : E;
        R.envTo = E;
        R.envT = ARK_ENV_BLEND;
        R.envL = E;
    }
    if (L == R.layer && R.envT <= 0) return;
    if (L != R.layer) {
        printf(ARK ": layer %d -> %d (%s)\n", R.layer, L, L == 1 ? "Dam" : L == 2 ? "Facility" : "Runway");
        R.layer = L;
        if (R.started) {
            /* Dam->Facility->Facility X->Runway: quantized 8-bar bridges on Track 3
             * (port_ark_music.c). The old 2.5 s Track1/Track2 crossfade is only a fallback. */
            portArkMusicNotifyLayer(L);
            R.musFrom = R.musTo; R.musTo = L;
            /* v0.2.8: only without the bridge .bins. With them this crossfade restarted Track 1
             * under the running bridge (Facility at ~0 volume, Runway theme at the door before
             * Facility X) - the 'music does not change over dynamically' bug. */
            if (portArkMusicFallback() && !portArkMusicBusy() && R.musT <= 0 && R.musFrom != L) {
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
            portArkMusicStartIn(L);
        }

        R.started = 1;
    }
    if (R.envT > 0) {
        f32 u = 1.0f - (f32)R.envT / (f32)ARK_ENV_BLEND;
        envApplyLerp(R.envFrom, R.envTo, u);
    } else {
        portBgSetVisibilityForLevel(kLayerLevel[R.envL]);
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

/* v0.2.9 (Rudi): the plate's TOP lies coplanar with the ledge moss (y = PT) and it fills the hole exactly (the
 * hatch is scaled to the F13 well section, no overlap onto the moss), so bolted it is flush - no pit, no lip.
 * The model's own vertical extent (bbox through its matrix) gives the origin height; the slide then lifts it by
 * its thickness so it comes to rest lying ON the moss (bottom = PT). */
extern struct ModelRoData_BoundingBoxRecord *chrobjGetBboxFromObjectRecord(ObjectRecord *obj);
static const s32 s_boltDbg = 1;
static void hatchExtent(DoorRecord *h, f32 lo[3], f32 hi[3])
{   /* world-space offsets of the model bbox from the origin (row vectors: world = pos + sum_i local[i] * m[i]) */
    struct ModelRoData_BoundingBoxRecord *bb = chrobjGetBboxFromObjectRecord((ObjectRecord *)h);
    f32 b[2][3];
    lo[0] = lo[1] = lo[2] = 1e30f; hi[0] = hi[1] = hi[2] = -1e30f;
    if (!bb) { lo[0] = lo[1] = lo[2] = hi[0] = hi[1] = hi[2] = 0; return; }
    b[0][0] = bb->Bounds.xmin; b[1][0] = bb->Bounds.xmax; b[0][1] = bb->Bounds.ymin; b[1][1] = bb->Bounds.ymax; b[0][2] = bb->Bounds.zmin; b[1][2] = bb->Bounds.zmax;
    for (s32 c = 0; c < 8; c++) {
        f32 l[3] = { b[c & 1][0], b[(c >> 1) & 1][1], b[(c >> 2) & 1][2] };
        for (s32 k = 0; k < 3; k++) {
            f32 w = l[0] * h->mtx.m[0][k] + l[1] * h->mtx.m[1][k] + l[2] * h->mtx.m[2][k];
            if (w < lo[k]) lo[k] = w;
            if (w > hi[k]) hi[k] = w;
        }
    }
}
static s32 s_boltEdge[20]; static f32 s_boltAlong[20];
#define ARK_BOLT_GAP 4.6f   /* v0.2.12: spacing of the 5 bars along an edge (auth) */
/* v0.2.12: second pass of hatchSeatFlush - each edge's bars ranked along the edge, then centred on the edge line */
static void boltsStraddle(DoorRecord *h, const f32 lo[3], const f32 hi[3])
{
    f32 sc = get_room_data_float2();
    f32 pcx = h->runtime_pos.x + 0.5f * (lo[0] + hi[0]), pcz = h->runtime_pos.z + 0.5f * (lo[2] + hi[2]);
    f32 hx = 0.5f * (hi[0] - lo[0]), hz = 0.5f * (hi[2] - lo[2]);
    for (s32 b = 0; b < 20; b++) {
        struct ObjectRecord *o = setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 1 + 2 * b);
        f32 bl[3], bh[3], bx, bz, tx, tz, mx, mz;
        s32 n = 0, rank = 0;
        if (!o || !o->prop) continue;
        for (s32 c = 0; c < 20; c++) if (s_boltEdge[c] == s_boltEdge[b]) { n++; if (s_boltAlong[c] < s_boltAlong[b] || (s_boltAlong[c] == s_boltAlong[b] && c < b)) rank++; }
        hatchExtent((DoorRecord *)o, bl, bh);
        bx = o->runtime_pos.x + 0.5f * (bl[0] + bh[0]); bz = o->runtime_pos.z + 0.5f * (bl[2] + bh[2]);
        {   f32 along = (rank - 0.5f * (n - 1)) * ARK_BOLT_GAP * sc;
            switch (s_boltEdge[b]) {
            case 0: tx = pcx - hx; tz = pcz + along; break;
            case 1: tx = pcx + hx; tz = pcz + along; break;
            case 2: tx = pcx + along; tz = pcz - hz; break;
            default: tx = pcx + along; tz = pcz + hz; break;
            } }
        mx = tx - bx; mz = tz - bz;
        o->prop->pos.x += mx; o->runtime_pos.x += mx;
        o->prop->pos.z += mz; o->runtime_pos.z += mz;
        if (o->ptr_allocated_collisiondata_block) chrobjCollisionRelated(o);
        if (s_boltDbg) printf(ARK ": bolt %d straddles edge %c (%d of %d): box x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f, centre %.2f %.2f (plate x %.2f..%.2f z %.2f..%.2f)\n", b,
                              "WESN"[s_boltEdge[b]], rank + 1, n, (o->runtime_pos.x + bl[0]) / sc, (o->runtime_pos.x + bh[0]) / sc, (o->runtime_pos.y + bl[1]) / sc, (o->runtime_pos.y + bh[1]) / sc,
                              (o->runtime_pos.z + bl[2]) / sc, (o->runtime_pos.z + bh[2]) / sc, tx / sc, tz / sc, (pcx - hx) / sc, (pcx + hx) / sc, (pcz - hz) / sc, (pcz + hz) / sc);
    }
}
static void hatchSeatFlush(void)
{
    DoorRecord *h = door(ARKS_HATCH_PD);
    f32 sc, ty, dy, lo[3], hi[3];
    if (s_hatchSeated || !h || !h->prop || HF.state != 0) return;
    sc = get_room_data_float2();
    hatchExtent(h, lo, hi);
    HF.ylo = lo[1]; HF.yhi = hi[1];
    ty = ARK_PT * sc - hi[1];   /* top = PT: coplanar with the moss */
    dy = ty - h->runtime_pos.y;
    printf(ARK ": laser plate: model extent x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f (auth, from the origin), size %.2f x %.2f, thick %.2f (hole %.2f x %.2f)\n",
           lo[0] / sc, hi[0] / sc, lo[1] / sc, hi[1] / sc, lo[2] / sc, hi[2] / sc, (hi[0] - lo[0]) / sc, (hi[2] - lo[2]) / sc, (hi[1] - lo[1]) / sc,
           2.0f * ARK_HOLE_X, 2.0f * ARK_HOLE_Z);
    {   /* the plate footprint against the hole (centre and size) */
        f32 cx = (h->runtime_pos.x + 0.5f * (lo[0] + hi[0])) / sc, cz = (h->runtime_pos.z + 0.5f * (lo[2] + hi[2])) / sc;
        printf(ARK ": laser plate: footprint centre %.2f %.2f (hole %.2f %.2f)\n", cx, cz, ARK_PLAT_X, ARK_PLAT_Z);
    }
    for (s32 i = 0; i < 3; i++) for (s32 j = 0; j < 3; j++) HF.rot[i][j] = h->mtx.m[i][j];
    hatchPlace(h, h->runtime_pos.x, ty, h->runtime_pos.z);
    for (s32 b = 0; b < 20; b++) {
        struct ObjectRecord *o = setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 1 + 2 * b);
        /* v0.2.8: move the bolt's object too - render and hit tests use runtime_pos, not prop->pos.
         * Before, only prop->pos rose: the bolts stayed drawn 6 units low, inside the lifted plate,
         * so every laser ray hit the plate and no bolt could ever be cut. */
        if (o && o->prop) {
            o->prop->pos.y += dy; o->runtime_pos.y += dy;
            /* v0.2.8: a bolt is placed off its pad by its bound-pad box (rotated, uniform Train scale - the bolt
             * model must not stretch), while the hatch and the pads were stretched per axis to the F13 well
             * (TRA_SX / TRA_SZ). Stretch that placement offset the same way, or the bolt ring sits shrunk and
             * shifted on the plate (west / south bolts over the edge, east / north ones inside the plate). */
            {
                f32 kx = (f32)(ARK_TRA_SX / ARK_TRA_S) - 1.0f, kz = (f32)(ARK_TRA_SZ / ARK_TRA_S) - 1.0f;
                f32 ddx = kx * (o->runtime_pos.x - o->prop->pos.x), ddz = kz * (o->runtime_pos.z - o->prop->pos.z);
                o->prop->pos.x += ddx; o->runtime_pos.x += ddx;
                o->prop->pos.z += ddz; o->runtime_pos.z += ddz;
                if (s_boltDbg) printf(ARK ": bolt %d placed at %.1f %.1f (ring stretched %+.1f %+.1f)\n", b, o->runtime_pos.x / sc, o->runtime_pos.z / sc, ddx / sc, ddz / sc);
            }
            {   /* v0.2.12 (Rudi: a bolt that is lasered away must hold the plate TO the floor - half on the plate,
                 * half on the moss): every bar (it lies across its edge, 4.38 x 2.19) is centred exactly ON its plate
                 * edge line, so it bridges the seam; the 5 bars of each edge are spaced evenly along it. Bottom on
                 * PT - plate top and moss are coplanar there, so both halves sit flush (no float, no pit). */
                f32 bl[3], bh[3], pcx = h->runtime_pos.x + 0.5f * (lo[0] + hi[0]), pcz = h->runtime_pos.z + 0.5f * (lo[2] + hi[2]);
                f32 hx = 0.5f * (hi[0] - lo[0]), hz = 0.5f * (hi[2] - lo[2]), bx, bz, d[4], my;
                s32 e = 0, k;
                hatchExtent((DoorRecord *)o, bl, bh);
                bx = o->runtime_pos.x + 0.5f * (bl[0] + bh[0]); bz = o->runtime_pos.z + 0.5f * (bl[2] + bh[2]);
                d[0] = fabsf(bx - (pcx - hx)); d[1] = fabsf(bx - (pcx + hx)); d[2] = fabsf(bz - (pcz - hz)); d[3] = fabsf(bz - (pcz + hz));
                for (k = 1; k < 4; k++) if (d[k] < d[e]) e = k;
                s_boltEdge[b] = e; s_boltAlong[b] = e < 2 ? bz - pcz : bx - pcx;
                my = ARK_PT * sc - (o->runtime_pos.y + bl[1]);
                o->prop->pos.y += my; o->runtime_pos.y += my;
            }
            if (o->ptr_allocated_collisiondata_block) chrobjCollisionRelated(o);
        }
    }
    boltsStraddle(h, lo, hi);
    /* v0.2.8: no door collision prism for the floor plate - the ledge stan carries Bond over it. The prism (now
     * 26.4 wide, ~3 high) pushed Bond sideways while he stood next to / on it and turned his xz into NaN every
     * frame (seen at the bolt spots). Laser / bullet hits test the model, not this prism. */
    if (h->ptr_allocated_collisiondata_block) h->ptr_allocated_collisiondata_block->edges = 0;
    s_hatchSeated = 1;
    printf(ARK ": laser plate: seated flush, top at %.2f (ledge %.1f), origin y %.2f, moved %+.2f, no collision prism\n", (ty + HF.yhi) / sc, ARK_PT, ty / sc, dy / sc);
    { extern void portArkSetupTagCheck(void); portArkSetupTagCheck(); }
}
/* v0.2.8 plate push: the plate (26.4 square, = the F13 well + 0.8 per edge) is unlatched (small lift, catch
 * sound), slides away from Bond along the dominant axis (heavy slide sound), settles on the moss (thud). */
#define HS_LIFT_T 14
#define HS_SLIDE_T 84
#define HS_SETTLE_T 10
#define HS_LIFT 0.9f
#define HS_OFF 27.5f
static coord3d s_hsPos;
static void hatchSfx(s32 id)
{
    ALSoundState *st = NULL;
    DoorRecord *h = door(ARKS_HATCH_PD);
    if (!h) return;
    s_hsPos = h->runtime_pos;
    sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, id, (ALSoundState *)&st);
    if (st) chrobjSndCreatePostEventDefault(st, &s_hsPos);
}
static void hatchStartSlide(const char *why)
{
    DoorRecord *h = door(ARKS_HATCH_PD);
    f32 sc, bx = ARK_PLAT_X - 30.0f, bz = ARK_PLAT_Z, dx, dz, ox = 0, oz = 0;
    if (!h || !h->prop || HF.state != 0) return;
    sc = get_room_data_float2();
    if (g_CurrentPlayer && g_CurrentPlayer->prop) { bx = g_CurrentPlayer->prop->pos.x / sc; bz = g_CurrentPlayer->prop->pos.z / sc; }
    if (!(bx == bx) || !(bz == bz)) { bx = ARK_PLAT_X - 30.0f; bz = ARK_PLAT_Z; }
    dx = ARK_PLAT_X - bx; dz = ARK_PLAT_Z - bz;   /* from Bond towards the plate = push direction */
    /* the ledge is 100 (x) by 87 (z) around the plate: both axes leave the plate fully on the moss */
    if (fabsf(dx) >= fabsf(dz)) ox = dx >= 0 ? HS_OFF : -HS_OFF; else oz = dz >= 0 ? HS_OFF : -HS_OFF;
    if (ARK_PLAT_Z + oz > ARK_LEDGE_Z1 - 14.5f || ARK_PLAT_Z + oz < ARK_LEDGE_Z0 + 14.5f) { oz = 0; ox = bx <= ARK_PLAT_X ? HS_OFF : -HS_OFF; }
    for (s32 i = 0; i < 3; i++) for (s32 j = 0; j < 3; j++) HF.rot[i][j] = h->mtx.m[i][j];
    HF.x0 = h->runtime_pos.x; HF.y0 = h->runtime_pos.y; HF.z0 = h->runtime_pos.z;
    HF.x1 = HF.x0 + ox * sc; HF.z1 = HF.z0 + oz * sc;   /* relative: the door origin is the hinge edge, not the centre */
    HF.y1 = ARK_PT * sc - HF.ylo;   /* v0.2.9: at rest lying on the moss (bottom = PT) */
    HF.ticks = 0; HF.cleared = 0; HF.state = 1;
    hatchSfx(TRAIN_SLIDE_DOOR_CATCH_SFX);
    printf(ARK ": laser plate: push (%s) from Bond %.1f %.1f - unlatch, slide %+.1f %+.1f onto the ledge\n", why, bx, bz, ox, oz);
}
static void hatchSlideTick(s32 dt)
{
    DoorRecord *h = door(ARKS_HATCH_PD);
    f32 u, sc, x, z, y, lift;
    s32 t0;
    if (HF.state != 1 || !h || !h->prop) return;
    t0 = HF.ticks;
    HF.ticks += dt > 0 ? dt : 1;
    sc = get_room_data_float2();
    if (t0 < HS_LIFT_T && HF.ticks >= HS_LIFT_T) hatchSfx(HEAVY_SLIDE_OPEN_SFX);
    if (t0 < HS_LIFT_T + HS_SLIDE_T && HF.ticks >= HS_LIFT_T + HS_SLIDE_T) hatchSfx(HEAVY_SLIDE_CLOSE_SFX);
    if (HF.ticks < HS_LIFT_T) { u = 0; lift = sm(HF.ticks / (f32)HS_LIFT_T); }
    else if (HF.ticks < HS_LIFT_T + HS_SLIDE_T) { u = sm((HF.ticks - HS_LIFT_T) / (f32)HS_SLIDE_T); lift = 1; }
    else { u = 1; lift = 1.0f - sm((HF.ticks - HS_LIFT_T - HS_SLIDE_T) / (f32)HS_SETTLE_T); }
    x = HF.x0 + (HF.x1 - HF.x0) * u;
    z = HF.z0 + (HF.z1 - HF.z0) * u;
    /* v0.2.9: unlatch = lift out of the hole to above the moss, slide over it, settle onto it (bottom = PT) */
    y = HF.y0 + (HF.y1 - HF.y0) * (HF.ticks < HS_LIFT_T ? lift : 1.0f) + HS_LIFT * sc * lift;
    hatchPlace(h, x, y, z);
    if ((HF.ticks / 8) != (t0 / 8)) printf(ARK ": plate slide t=%d pos %.2f %.2f %.2f\n", HF.ticks, x / sc, y / sc, z / sc);
    /* the hole counts as open (portal, drop) once the plate is half off it */
    if (!HF.cleared && (fabsf(x - HF.x0) / sc > ARK_HOLE_X || fabsf(z - HF.z0) / sc > ARK_HOLE_Z)) hatchClearHole(h);
    if (HF.ticks >= HS_LIFT_T + HS_SLIDE_T + HS_SETTLE_T) {
        hatchPlace(h, HF.x1, HF.y1, HF.z1);
        if (!HF.cleared) hatchClearHole(h);
        HF.state = 2;
        printf(ARK ": laser plate: at rest on the ledge (%.1f %.1f %.1f)\n", HF.x1 / sc, HF.y1 / sc, HF.z1 / sc);
    }
}
s32 portArkHatchSlideState(f32 *x, f32 *y, f32 *z, s32 *ticks)
{
    DoorRecord *h = door(ARKS_HATCH_PD);
    f32 sc = get_room_data_float2();
    if (h && x) {   /* plate CENTRE (seat = hole centre; origin is the hinge edge) */
        f32 ox = HF.state ? HF.x0 : h->runtime_pos.x, oz = HF.state ? HF.z0 : h->runtime_pos.z;
        *x = ARK_PLAT_X + (h->runtime_pos.x - ox) / sc; *y = h->runtime_pos.y / sc; *z = ARK_PLAT_Z + (h->runtime_pos.z - oz) / sc; }
    if (ticks) *ticks = HF.ticks;
    return HF.state;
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
/* v0.2.9: the plate model's bottom / top relative to its origin (auth), for the test's flush checks */
s32 portArkHatchExtentY(f32 *lo, f32 *hi) { f32 sc = get_room_data_float2(); if (lo) *lo = HF.ylo / sc; if (hi) *hi = HF.yhi / sc; return s_hatchSeated; }
s32 portArkHatchIsOpen(void) { return portArkLive() && hatchOpen(); }
void portArkPlateRestXZ(f32 *x, f32 *z)   /* harness: the plate's current footprint centre (auth) */
{
    DoorRecord *h = door(ARKS_HATCH_PD); f32 lo[3], hi[3], sc = get_room_data_float2();
    if (!h) return;
    hatchExtent(h, lo, hi);
    *x = (h->runtime_pos.x + 0.5f * (lo[0] + hi[0])) / sc; *z = (h->runtime_pos.z + 0.5f * (lo[2] + hi[2])) / sc;
}
/* v0.2.10 (Rudi: the plate shimmered like the SurBunk hazard ring did): the floor plate and its bolt bars get the
 * SurBunk decal technique - every vertex pulled toward the eye by a fixed world distance, depth only (propobj.c
 * scales the prop's view-space matrices about the eye, so nothing moves on screen): plate a little, bolts more, so
 * moss / plate top / bolts always resolve the same way. Geometry is not moved: the plate stays flush.
 * Returns the pull in world units, 0 = none. GE_ARK_NOPULL=1 turns it off (comparison frames). */
#define ARK_PULL_PLATE 0.25f   /* auth */
#define ARK_PULL_BOLT  0.60f
f32 portArkDepthPull(PropRecord *prop)
{
    static s32 off = -1;
    ObjectRecord *o;
    f32 a = 0;
    s32 b;
    if (off < 0) off = getenv("GE_ARK_NOPULL") != NULL;
    if (off || !prop || (prop->type != PROP_TYPE_DOOR && prop->type != PROP_TYPE_OBJ) || !portArkLive()) return 0;
    o = prop->obj;
    if (!o) return 0;
    if (o == (ObjectRecord *)door(ARKS_HATCH_PD)) a = ARK_PULL_PLATE;
    else for (b = 0; b < 20; b++) if (o == setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 1 + 2 * b)) { a = ARK_PULL_BOLT; break; }
    return a * get_room_data_float2();
}

static void startRide(s32 st, const f32 a[3], const f32 b[3], const char *what)
{
    R.st = st; R.t = 0; R.jvy = 0; R.jphase = 0;
    memcpy(R.a, a, sizeof R.a); memcpy(R.b, b, sizeof R.b); memcpy(R.cur, a, sizeof R.cur);
    /* no lvlSetControlsLockedFlag: it zeroes g_ClockTimer and would freeze the ride; hold() overrides Bond every tick */
    printf(ARK ": %s: %.0f %.0f %.0f -> %.0f %.0f %.0f\n", what, a[0], a[1], a[2], b[0], b[1], b[2]);
}

#define DROP_T 72           /* the drop down shaft 1 */
#define LAND_T 40           /* v0.2.12: knee dip ticks (was 18 and only moved the lag eye, not the camera) */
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
        if (!R.gasHiss) sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, GAS_HISS_SFX, (ALSoundState *)&R.gasHiss);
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
static void conTeleport(s32 kind);
static volatile s32 s_conReq;   /* console teleport: 1 ark_bungee, 2 ark_gashall, 3 ark_bottling, 4 ark_finale (room 59), 5 ark_finale_door */
extern void portArkMusicJumpTo(s32 layer);
static s32 s_auditOn; static f32 s_ae[3], s_al[3];
static s32 s_auditKeepLedge;   /* hold stan on room 59 so the moss rim and plate still draw */
static void snapEye(StandTile *tt)
{
    /* hold() sets feet/prop, but the rendered eye lags on field_3B8 / 3C4-3CC */
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop || !tt) return;
    {
        coord3d eye = g_CurrentPlayer->prop->pos;
        repose(&eye, tt);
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
/* v0.2.8: NaN guard. A NaN in Bond's xz (seen on the ledge after the soft landing / laser
 * shots) froze every interaction there: no laser hit, no plate push, empty frames. Trace the
 * first bad field, then restore the last good position so the player can never get stuck. */
static struct { s32 ok, nBad, frame; f32 pos[3], feet; StandTile *stan; } s_good;
static s32 nanf3(const f32 *v) { return !(v[0] == v[0]) || !(v[1] == v[1]) || !(v[2] == v[2]); }
s32 portArkNanCount(void) { return s_good.nBad; }
static void nanGuard(const char *where)
{
    PropRecord *bp;
    s32 bad = 0;
    if (!g_CurrentPlayer || !(bp = g_CurrentPlayer->prop)) return;
    s_good.frame++;
    bad |= nanf3(&bp->pos.x) ? 1 : 0;
    bad |= nanf3(g_CurrentPlayer->field_488.pos.f) ? 2 : 0;
    bad |= nanf3(g_CurrentPlayer->field_3B8.f) ? 4 : 0;
    bad |= nanf3(&g_CurrentPlayer->bondprevpos.x) ? 8 : 0;
    bad |= !(g_CurrentPlayer->field_3C4 == g_CurrentPlayer->field_3C4) || !(g_CurrentPlayer->field_3CC == g_CurrentPlayer->field_3CC) ? 16 : 0;
    bad |= nanf3(g_ForceBondMoveOffset.f) ? 32 : 0;
    bad |= nanf3(g_CurrentPlayer->bondshotspeed.f) ? 64 : 0;
    bad |= !(g_CurrentPlayer->speedforwards == g_CurrentPlayer->speedforwards) || !(g_CurrentPlayer->speedsideways == g_CurrentPlayer->speedsideways) ? 128 : 0;
    bad |= !(g_CurrentPlayer->field_70 == g_CurrentPlayer->field_70) ? 256 : 0;
    bad |= nanf3(g_CurrentPlayer->previous_collision_info.pos.f) ? 512 : 0;
    /* GM-27 M2: the lean / sway offsets are integrated every frame and feed Bond's xz move offset (bondview2.c) - one
     * NaN there stayed for good: every restore below was undone by the next move and Bond was pinned for the rest of
     * the level (seen after a placement burst in the arkai_m2 check). Same for the floor height / its lag. */
    bad |= !(g_CurrentPlayer->swaytarget == g_CurrentPlayer->swaytarget) || !(g_CurrentPlayer->swayoffset0 == g_CurrentPlayer->swayoffset0) || !(g_CurrentPlayer->swayoffset2 == g_CurrentPlayer->swayoffset2) ? 1024 : 0;
    bad |= !(g_CurrentPlayer->stanHeight == g_CurrentPlayer->stanHeight) || !(g_CurrentPlayer->field_6C == g_CurrentPlayer->field_6C) ? 2048 : 0;
    if (!bad) {
        if (bp->stan) { s_good.ok = 1; s_good.pos[0] = bp->pos.x; s_good.pos[1] = bp->pos.y; s_good.pos[2] = bp->pos.z; s_good.feet = g_CurrentPlayer->field_70; s_good.stan = bp->stan; }
        return;
    }
    if (s_good.nBad++ < 8)
        printf(ARK ": NaN guard (%s, frame %d): mask 0x%x prop %.2f %.2f %.2f c488 %.2f %.2f %.2f 3B8 %.2f %.2f %.2f prev %.2f %.2f %.2f force %.2f %.2f %.2f shot %.2f %.2f %.2f spd %.2f %.2f st %d room %d - restoring the last good spot\n",
               where, s_good.frame, bad, bp->pos.x, bp->pos.y, bp->pos.z, g_CurrentPlayer->field_488.pos.x, g_CurrentPlayer->field_488.pos.y, g_CurrentPlayer->field_488.pos.z,
               g_CurrentPlayer->field_3B8.x, g_CurrentPlayer->field_3B8.y, g_CurrentPlayer->field_3B8.z, g_CurrentPlayer->bondprevpos.x, g_CurrentPlayer->bondprevpos.y, g_CurrentPlayer->bondprevpos.z,
               g_ForceBondMoveOffset.f[0], g_ForceBondMoveOffset.f[1], g_ForceBondMoveOffset.f[2], g_CurrentPlayer->bondshotspeed.f[0], g_CurrentPlayer->bondshotspeed.f[1], g_CurrentPlayer->bondshotspeed.f[2],
               g_CurrentPlayer->speedforwards, g_CurrentPlayer->speedsideways, R.st, bp->stan ? (s32)bp->stan->room : -1);
    if (!s_good.ok) return;
    {
        f32 sc = get_room_data_float2();
        coord3d eye; eye.x = s_good.pos[0]; eye.y = s_good.pos[1]; eye.z = s_good.pos[2];
        bp->pos = eye; bp->stan = s_good.stan;
        g_CurrentPlayer->field_70 = s_good.feet;
        g_CurrentPlayer->field_488.collision_position = g_CurrentPlayer->field_488.pos = g_CurrentPlayer->field_488.pos3 = eye;
        g_CurrentPlayer->field_488.current_tile_ptr = g_CurrentPlayer->field_488.current_tile_ptr_for_portals = s_good.stan;
        repose(&eye, s_good.stan);
        g_CurrentPlayer->previous_collision_info = g_CurrentPlayer->field_488;
        g_CurrentPlayer->bondprevpos = eye;
        g_CurrentPlayer->field_3B8.x = eye.x / 0.100000024f; g_CurrentPlayer->field_3B8.y = eye.y / 0.100000024f; g_CurrentPlayer->field_3B8.z = eye.z / 0.100000024f;
        g_CurrentPlayer->field_3C4 = eye.x; g_CurrentPlayer->field_3C8 = eye.y; g_CurrentPlayer->field_3CC = eye.z;
        g_CurrentPlayer->speedforwards = g_CurrentPlayer->speedsideways = g_CurrentPlayer->speedstrafe = g_CurrentPlayer->speedboost = 0.0f;
        g_CurrentPlayer->field_7C = 0.0f;
        g_CurrentPlayer->bondshotspeed.f[0] = g_CurrentPlayer->bondshotspeed.f[1] = g_CurrentPlayer->bondshotspeed.f[2] = 0.0f;
        g_ForceBondMoveOffset.f[0] = g_ForceBondMoveOffset.f[1] = g_ForceBondMoveOffset.f[2] = 0.0f;
        g_CurrentPlayer->swaytarget = g_CurrentPlayer->swayoffset0 = g_CurrentPlayer->swayoffset2 = 0.0f;
        g_CurrentPlayer->stanHeight = s_good.feet; g_CurrentPlayer->field_6C = s_good.feet / 0.17000002f;
        g_CurrentPlayer->vertical_bounce_adjust = 0.0f;
        (void)sc;
    }
}
/* v0.2.8 drop pose at tick t (also used by the verification stills, same path): feet fall y = PT - D*u^2,
 * xz eases from where Bond stepped in to the well centre in the first DROP_EASE ticks; the stan tile (= the
 * camera room) follows the EYE: ledge while the eye is above the plate, shaft 1 in the well, F13 below the cap */
#define DROP_EASE 30
static StandTile *dropPose(s32 t, f32 p[3])
{
    static const u8 kRooms[] = { ARK_LEDGE_ROOM, 0xff };
    static const u8 kVent[] = { ARK_F_BASE + 13, 0xff };
    f32 sc = get_room_data_float2(), eh = (g_CurrentPlayer && sc > 0.01f) ? g_CurrentPlayer->eyeheight / sc : 39.1f;
    f32 u = t / (f32)DROP_T, e = sm(t / (f32)DROP_EASE), ey;
    StandTile *tt;
    if (u > 1.0f) u = 1.0f;
    /* v0.2.12: cubic Hermite from where Bond stepped in WITH his walking velocity to the well centre at rest - no
     * velocity step at the edge (before: he stopped dead and eased in from zero) */
    {   f32 q = t >= DROP_EASE ? 1.0f : t / (f32)DROP_EASE, q2 = q * q, q3 = q2 * q;
        f32 h00 = 2 * q3 - 3 * q2 + 1, h10 = q3 - 2 * q2 + q, h01 = -2 * q3 + 3 * q2;
        p[0] = h00 * R.a[0] + h10 * DROP_EASE * R.v0[0] + h01 * R.b[0];
        p[2] = h00 * R.a[2] + h10 * DROP_EASE * R.v0[1] + h01 * R.b[2];
        (void)e; }
    p[1] = R.a[1] + (R.b[1] - R.a[1]) * u * u;
    ey = p[1] + eh;
    if (ey > ARK_PT - 2.0f) tt = tileBelow(p[0], ARK_PT + 5.0f, p[2], kRooms);
    else if (ey > ARK_CAPY) tt = portArkTile(4, ARK_T_S1);
    else tt = tileBelow(ARK_PLAT_X, ARK_CAPY - 1.0f, ARK_PLAT_Z, kVent);
    return tt ? tt : R.last;
}
static FILE *s_dropTr;
static void dropTrace(const char *what, f32 x, f32 y, f32 z)
{
    if (!getenv("GE_ARK_DROPTRACE")) return;
    if (!s_dropTr) s_dropTr = fopen(getenv("GE_ARK_DROPTRACE"), "w");
    if (!s_dropTr) return;
    {
        f32 sc = get_room_data_float2();
        s32 room = g_CurrentPlayer && g_CurrentPlayer->prop && g_CurrentPlayer->prop->stan ? g_CurrentPlayer->prop->stan->room : -1;
        fprintf(s_dropTr, "%s t=%d clock=%d feet %.3f %.3f %.3f eye %.3f %.3f %.3f room %d verta %.1f theta %.1f music %d\n", what, R.t, g_ClockTimer,
                x, y, z, g_CurrentPlayer ? g_CurrentPlayer->field_3C4 / sc : 0, g_CurrentPlayer ? g_CurrentPlayer->field_3C8 / sc : 0,
                g_CurrentPlayer ? g_CurrentPlayer->field_3CC / sc : 0, room, g_CurrentPlayer ? g_CurrentPlayer->vv_verta : 0,
                g_CurrentPlayer ? g_CurrentPlayer->vv_theta : 0, portArkMusicPhase());
        fflush(s_dropTr);
    }
}
/* verification still: hold the RT_DROP pose of tick t (t < 0: off). Bond stays frozen there, camera free (verta /
 * theta set by the caller); runs the identical pose / stan code as the live drop. */
static s32 s_still = -1;
static f32 s_stillH;   /* v0.2.12b diag: still pose this far above the plate (feet), t must be 0 */
void portArkDropStillH(f32 h) { s_stillH = h; }
void portArkDropStill(s32 t, f32 ax, f32 az)
{
    s_still = t;
    if (t >= 0) { R.a[0] = ax; R.a[1] = ARK_PT + (t == 0 ? s_stillH : 0.0f); R.a[2] = az; R.b[0] = ARK_PLAT_X; R.b[1] = ARK_VENT_FLOOR; R.b[2] = ARK_PLAT_Z; R.v0[0] = R.v0[1] = 0; }
}
static void dropStillApply(void)
{
    f32 p[3]; StandTile *t;
    if (s_still < 0 || !g_CurrentPlayer || !g_CurrentPlayer->prop) return;
    t = dropPose(s_still, p);
    hold(p[0], p[1], p[2], t); snapEye(t); memcpy(R.cur, p, sizeof R.cur);
    g_CurrentPlayer->speedtheta = 0.0f; g_CurrentPlayer->speedverta = 0.0f;
}
/* v0.2.12 per-frame trace (GE_ARK_FRAMETRACE=file; the harness switches it on / off with portArkFrameTraceOn):
 * one line per game frame with the state the renderer uses this frame - camera (field_488.pos), look / up vectors,
 * angles, feet, eye height, rooms, view scale, z range, fog, environment / layer blend, the frame's wall time and
 * the loading events in it (rooms, models, tex, shaders, uploads - hitchlog.c), music phase / Track-1 ticks. */
static FILE *s_ftr; static s32 s_ftrOn, s_ftrN; static unsigned long long s_ftrLast;
void portArkFrameTraceOn(s32 on, const char *tag)
{
    const char *fn = getenv("GE_ARK_FRAMETRACE");
    if (!fn) return;
    if (!s_ftr) { s_ftr = fopen(fn, "w"); if (s_ftr) fprintf(s_ftr, "# f us clk st t room camroom feet camx camy camz lookx looky lookz upx upy upz verta theta eyeh x29c0 vis zn zf fogd fogf envL layer envT rooms models tex shaders uploads evus mphase mticks speedf speeds eye3c8\n"); }
    if (s_ftr && on != s_ftrOn) { fprintf(s_ftr, "# trace %s %s\n", on ? "on" : "off", tag ? tag : ""); fflush(s_ftr); }
    s_ftrOn = on;
}
static void frameTrace(void)
{
    extern unsigned long long portProfNow(void);
    extern void portHitchTraceTake(unsigned int n[5], unsigned long long us[5]);
    extern void viGetZRange(f32 *z);
    extern s32 musicTrack1GetTicks(void);
    extern s32 g_BgCurrentRoom;
    unsigned int n[5]; unsigned long long us[5], now = portProfNow(), ev;
    f32 sc = get_room_data_float2(), zr[2];
    struct collision434 *c;
    if (!s_ftr || !s_ftrOn || !g_CurrentPlayer || !g_CurrentPlayer->prop) { s_ftrLast = now; portHitchTraceTake(n, us); return; }
    portHitchTraceTake(n, us); ev = us[0] + us[1] + us[2] + us[3] + us[4];
    viGetZRange(zr);
    c = &g_CurrentPlayer->field_488;
    fprintf(s_ftr, "%d %llu %d %d %d %d %d %.3f %.3f %.3f %.3f %.4f %.4f %.4f %.4f %.4f %.4f %.2f %.2f %.3f %.2f %.4f %.1f %.1f %d %d %d %d %d %u %u %u %u %u %llu %d %d %.3f %.3f %.3f\n",
            s_ftrN++, s_ftrLast ? now - s_ftrLast : 0ull, g_ClockTimer, R.st, R.t, g_CurrentPlayer->prop->stan ? (s32)g_CurrentPlayer->prop->stan->room : -1, g_BgCurrentRoom,
            g_CurrentPlayer->field_70 / sc, c->pos.x / sc, c->pos.y / sc, c->pos.z / sc,
            c->applied_view.x, c->applied_view.y, c->applied_view.z, c->applied_view2.x, c->applied_view2.y, c->applied_view2.z,
            g_CurrentPlayer->vv_verta, g_CurrentPlayer->vv_theta, g_CurrentPlayer->eyeheight / sc, g_CurrentPlayer->field_29C0,
            bgGetLevelVisibilityScale(), zr[0], zr[1], (s32)g_CurrentEnvironment.DifferenceFromFarIntensity, (s32)g_CurrentEnvironment.FarIntensity,
            R.envL, R.layer, R.envT, n[0], n[1], n[2], n[3], n[4], ev, portArkMusicPhase(), musicTrack1GetTicks(),
            g_CurrentPlayer->speedforwards, g_CurrentPlayer->speedsideways, g_CurrentPlayer->field_3C8 / sc);
    fflush(s_ftr);
    s_ftrLast = now;
}
void portArkAfterViewport(void)
{
    { extern void portArkFacendAlarmHold(void); portArkFacendAlarmHold(); }
    s_stockEye = !(s_auditOn || s_dbgHold || s_still >= 0);
    if (portArkLive()) nanGuard("after viewport");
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
    {   /* v0.2.12: Bond's walking velocity (drawn position per tick) and the drop start. It used to start in
         * portArkRtTick, BEFORE MoveBond, from the position of the frame before: the first drop frame threw away
         * that frame's step (a hitch / ~1 auth jump back) and the walk speed stopped dead at the edge. */
        static f32 px, pz; static s32 have;
        PropRecord *bp = g_CurrentPlayer->prop;
        f32 sc = get_room_data_float2(), fx = g_CurrentPlayer->field_488.collision_position.x / sc, fz = g_CurrentPlayer->field_488.collision_position.z / sc;
        f32 fy = g_CurrentPlayer->field_70 / sc;
        s32 clk = g_ClockTimer > 0 ? g_ClockTimer : 0;
        if (R.st == RT_WALK && clk > 0) {
            if (have) { f32 vx = (fx - px) / clk, vz = (fz - pz) / clk;
                        if (vx == vx && vz == vz && vx * vx + vz * vz < 25.0f) { R.v0[0] = vx; R.v0[1] = vz; } }
            px = fx; pz = fz; have = 1;
        } else if (R.st != RT_WALK) have = 0;
        if (R.st == RT_WALK && bp->stan && !s_dbgHold && !s_auditOn && s_still < 0 && hatchOpen() && !R.done[2]
            && fabsf(fx - ARK_PLAT_X) < ARK_HOLE_X - 1.0f && fabsf(fz - ARK_PLAT_Z) < ARK_HOLE_Z - 1.0f && fabsf(fy - ARK_PT) < 30.0f) {
            f32 a[3] = { fx, ARK_PT, fz }, b[3] = { ARK_PLAT_X, ARK_VENT_FLOOR, ARK_PLAT_Z }, v = sqrtf(R.v0[0] * R.v0[0] + R.v0[1] * R.v0[1]);
            if (!(v == v)) { R.v0[0] = R.v0[1] = 0; v = 0; }
            if (v > 2.0f) { R.v0[0] *= 2.0f / v; R.v0[1] *= 2.0f / v; }
            startRide(RT_DROP, a, b, "shaft drop");
            printf(ARK ": shaft drop: carried walk velocity %.2f %.2f auth/tick\n", R.v0[0], R.v0[1]);
            if (!R.last) R.last = bp->stan;
        }
    }
    if (R.st == RT_DROP && R.last && !s_dbgHold && !s_auditOn && s_still < 0) {
        /* re-apply the pose after the viewport update (no lip clamp any more: the camera room follows the eye) */
        f32 p[3]; StandTile *t = dropPose(R.t, p);
        hold(p[0], p[1], p[2], t);
        snapEye(t);
    }
    dropStillApply();
    if (R.landT > 0 && R.st == RT_WALK && !s_dbgHold && !s_auditOn) {
        /* soft landing: the eye dips ~5 auth and comes back over LAND_T ticks (knees), no hard stop */
        /* v0.2.12: knee dip on the DRAWN eye (field_488.pos; before only the lag eye moved, so the camera stopped
         * dead from ~8 auth/tick): d(t) = A (t/tau) e^(1 - t/tau) - it starts with the fall's downward motion, peaks
         * at tau and settles back without overshoot */
        f32 sc = get_room_data_float2(), q = R.landT / 5.0f, dip = 4.0f * q * expRough(1.0f - q);
        g_CurrentPlayer->field_488.pos.y -= dip * sc;
        g_CurrentPlayer->field_3C8 -= dip * sc;
        g_CurrentPlayer->field_3B8.y = g_CurrentPlayer->field_3C8 / 0.100000024f;
    }
    frameTrace();
}
void portArkRtTick(void)
{

    PropRecord *bp;
    f32 sc, fx, fy, fz;
    s32 dt, room;
    if (!portArkLive() || !g_CurrentPlayer || !(bp = g_CurrentPlayer->prop) || !bp->stan) return;
    nanGuard("rt tick");
    s_stockEye = !(s_auditOn || s_dbgHold || s_still >= 0);
    hatchSeatFlush();
    if (s_conReq) { s32 k = s_conReq; s_conReq = 0; conTeleport(k); }
    {   /* v0.3.3 --ark-spawn-finale: the finale state once, on the first live tick after the bottling-door spawn */
        extern s32 portArkSpawnFinale(void);
        /* after the intro (first-person view, 30 ticks): the level start's own weapon draw is over by then */
        if (portArkSpawnFinale() && !s_finaleSpawnDone && g_CameraMode == CAMERAMODE_FP && ++s_finaleSpawnWait >= 30) {
            s_finaleSpawnDone = 1;
            conTeleport(5);   /* the same as typing ark_finale_door: the decoder-door spot, loadout, layer, music, the finale state */
        }
    }
    if (g_ClockTimer <= 0) return;
    dt = g_ClockTimer;
    { extern void portArkFacendTick(s32 dt); portArkFacendTick(dt); }
    facend_tick(dt);   /* phase 0.4: the film finale state machine */
    sc = get_room_data_float2();
    fx = bp->pos.x / sc; fy = g_CurrentPlayer->field_70 / sc; fz = bp->pos.z / sc;
    if (R.st != RT_WALK) fy = R.cur[1];   /* riding: the scripted feet, not the stan floor the engine re-snaps to */
    room = bp->stan->room;
    s_envRoom = room;
    setLayer(R.st == RT_FALL ? 1 : layerOf(room));
    {   /* v0.2.8: Dam -> Facility music only once Bond really drops: scripted drop running and
         * his eye already below the plate opening (feet more than one eye height under PT) */
        f32 eh = sc > 0.01f ? g_CurrentPlayer->eyeheight / sc : 39.1f;
        s32 dropping = R.st == RT_DROP && R.cur[1] < ARK_PT - eh;
        if (dropping && !R.musDropLogged) {
            R.musDropLogged = 1;
            printf(ARK ": music trigger: drop t=%d ticks, Bond feet %.1f %.1f %.1f (%.1f below the plate), room %d\n",
                   R.t, R.cur[0], R.cur[1], R.cur[2], ARK_PT - R.cur[1], room);
        }
        portArkMusicTick(dt, room, hatchOpen(), dropping);
    }
    portArkSceneTick();
    if (R.envT > 0) { R.envT -= dt; if (R.envT < 0) R.envT = 0; if (R.envT == 0) envApplyLerp(R.envTo, R.envTo, 1.0f); }
    if (R.musT > 0) {
        R.musT -= dt;
        if (R.musT < 0) R.musT = 0;
        if ((R.musT % 30) == 0 || R.musT == 0) printf(ARK ": music vol track1=%u track2=%u (xfade %d left)\n",
            (unsigned)musicTrack1GetVolume(), (unsigned)musicTrack2GetVolume(), R.musT);
        if (R.musT == 0 && portArkMusicFrozen()) {
            printf(ARK ": music crossfade to %s dropped - death / abort froze the score\n", R.musTo==1?"Dam":R.musTo==2?"Facility":"Runway");
        } else if (R.musT == 0) {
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
        near = near && portArkMusicPhase() == 3;   /* v0.2.8: only once the Runway theme really plays */
        near = near && !portArkMusicFrozen() && !portArkMusicRunX();   /* 5.2: not over the death jingle / under Runway X */
        if (R.musDoor && (portArkMusicFrozen() || portArkMusicRunX())) {
            if (!portArkMusicFrozen()) musicTrack2FadeOut(0.5f);
            R.musDoor = 0;
            printf(ARK ": music door-bleed: off (%s)\n", portArkMusicFrozen() ? "death / abort" : "Runway X");
        } else if (near && !R.musDoor && R.musT <= 0 && !portArkMusicBusy() && g_musicXTrack2Fade == MUSIC_FADESTATE_UNSET &&
            (!g_musicXTrack2CurrentTrackNum || musicTrack2GetVolume() == 0)) {   /* 5.2: never cut the watch music's resume fade */
            u16 bv = musicTrack1GetVolume() / 5;   /* ~20 % */
            musicTrack2Play(M_FACILITY);
            musicTrack2ApplySeqpVol(0);
            musicTrack2FadeIn(1.0f, bv);           /* 5.2: 1 s fade-in, no 20 % pop */
            R.musDoor = 1;
            printf(ARK ": music door-bleed: Facility fades in to 20%% (%u) under Runway over 1.0 s\n", (unsigned)bv);
        } else if (!near && R.musDoor && R.musT <= 0) {
            musicTrack2FadeOut(1.0f);
            R.musDoor = 0;
            printf(ARK ": music door-bleed: off\n");
        }
    }
    if (R.layer >= 2 && R.st == RT_WALK) arkArrive(2);   /* also a start / teleport inside the Facility */
    if (R.layer == 3 && !R.done[3]) { R.done[3] = 1; printf(ARK ": Runway reached through the shared door\n"); arkArrive(2); arkArrive(3); }
    {   /* shared door 57/58: KEEPOPEN, except locked from alec_caught until barrels_landed */
        extern s32 portArkFacendHoldExits(void);
        s32 lock = portArkSceneDoorsLocked() || portArkFacendHoldExits();
        for (s32 k = 0; k < 2; k++) {
            DoorRecord *d = door(kArksExitDoors[k]);
            if (!d || !d->prop) continue;
            {   /* finale package 4 (4.1 / 4.5): locked from ark_finale, after the hostage shot only unlocked - never opened here */
                extern s32 facend_p4_exit_door(struct DoorRecord *d, s32 k);
                if (facend_p4_exit_door(d, k)) continue;
            }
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
    if (room == ARK_LEDGE_ROOM && fabsf(fy - ARK_PT) < 30.0f) {
        s32 cut = boltsCut();
        f32 dx = fx - ARK_PLAT_X, dz = fz - ARK_PLAT_Z;
        if (cut != R.boltsCut) { R.boltsCut = cut; R.plateT = 0; }
        if (HF.state == 0 && !lvlGetControlsLockedFlag() && joyGetButtonsPressedThisFrame(0, B_BUTTON)) {
            /* v0.2.8: use/B within reach of the plate (centre within 48, i.e. ~21 from its edge) and roughly facing
             * it (within 75 deg of the view yaw; no angle test standing on / right next to it) */
            f32 d = sqrtf(dx * dx + dz * dz), yaw = g_CurrentPlayer->vv_theta * (M_TAU_F / 360.0f);
            f32 lx = -sinf(yaw), lz = cosf(yaw), cang = d > 0.01f ? (-dx * lx - dz * lz) / d : 1.0f;
            s32 ok = cut >= 20 && d < 48.0f && (d < 15.0f || cang > 0.2588f);
            printf(ARK ": laser plate: use/B at %.1f from the plate centre, facing cos %.2f, bolts %d/20 -> %s\n", d, cang, cut,
                   ok ? "push" : cut < 20 ? "still bolted" : "out of reach");
            if (ok) hatchStartSlide("use");
        }
        if (HF.state == 0 && cut >= 20 && !R.plateFallback && (R.plateT += dt) > 20 * 60) {
            hatchStartSlide("fallback"); R.plateFallback = 1;
        }
    }
    if (R.landT > 0 && (R.landT += dt) > LAND_T) R.landT = 0;
    platePortalSet(HF.cleared || HF.state == 2);
    if (HF.state == 1) hatchSlideTick(dt);
    switch (R.st) {
    case RT_WALK:
        if (room == 64 && !R.done[1] && g_CameraMode == CAMERAMODE_FP) {
            f32 a[3] = { fx, fy, fz }, b[3] = { ARK_LAND_X, ARK_PT, ARK_LAND_Z };   /* stock pad 366 on the ledge */
            startRide(RT_FALL, a, b, "jump");
        }   /* v0.2.12: the shaft drop starts in portArkAfterViewport (after MoveBond, from the drawn position) */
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
        R.t += dt;
        if (R.t >= DROP_T) {
            static const u8 kVent[] = { ARK_F_BASE + 13, 0xff };
            land(R.b[0], R.b[1], R.b[2], kVent, "shaft drop"); R.done[2] = 1; R.landT = 1; arkArrive(2);
            dropTrace("land", R.b[0], R.b[1], R.b[2]);
            break;
        }
        { f32 p[3]; StandTile *t = dropPose(R.t, p); hold(p[0], p[1], p[2], t); snapEye(t); memcpy(R.cur, p, sizeof R.cur); dropTrace("tick", p[0], p[1], p[2]); }
        break; }
    }
    dropStillApply();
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

/* v0.2.10: the sky is drawn before the rooms, with g_CurrentEnvironment's colours - which the per-room fog below
 * leaves at the LAST room drawn the frame before. In the Facility well that is a Facility room, so the Dam sky seen
 * through the open hole came out Facility dark green. Before the sky, the environment's own colours are restored
 * (the same blend as envApplyLerp). */
void portArkSkyEnv(void)
{
    EnvironmentRecord *A, *B;
    f32 u = 1.0f;
    s32 L = R.envL ? R.envL : R.layer;
    if (!portArkLive() || L < 1 || L > 3) return;
    B = envRec(kLayerLevel[L]);
    A = envRec(kLayerLevel[R.envT > 0 && R.envFrom >= 1 && R.envFrom <= 3 ? R.envFrom : L]);
    if (!B) return;
    if (!A) A = B;
    if (R.envT > 0) u = 1.0f - (f32)R.envT / (f32)ARK_ENV_BLEND;
    if (u < 0) u = 0;
    if (u > 1) u = 1;
    g_CurrentEnvironment.Red = (u8)(A->Sky.Red + u * (B->Sky.Red - A->Sky.Red)) & 0xf8;
    g_CurrentEnvironment.Green = (u8)(A->Sky.Green + u * (B->Sky.Green - A->Sky.Green)) & 0xf8;
    g_CurrentEnvironment.Blue = (u8)(A->Sky.Blue + u * (B->Sky.Blue - A->Sky.Blue)) & 0xf8;
    g_CurrentEnvironment.DifferenceFromFarIntensity = (s32)(A->Fog.DifferenceFromFarIntensity + u * (B->Fog.DifferenceFromFarIntensity - A->Fog.DifferenceFromFarIntensity));
    g_CurrentEnvironment.FarIntensity = (s32)(A->Fog.FarIntensity + u * (B->Fog.FarIntensity - A->Fog.FarIntensity));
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
    { static s32 nf = -1; if (nf < 0) nf = getenv("GE_ARK_NOROOMFOG") != NULL; if (nf) return; }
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
        {   /* v0.2.8: at any eye height - above the plate u = 0 (Dam fog on the moss / well seen from the ledge) */
            u = (ARK_PT - ey) / (ARK_PT - ARK_CAPY);
            if (u < 0.0f) u = 0.0f;
            if (u > 1.0f) u = 1.0f;
            ed = envRec(kLayerLevel[1]);
            ef = envRec((R.gasReleased && R.gasOn) ? LEVELID_FACILITY + ENVIRONMENTDATA_ALT : kLayerLevel[2]);
            if (ed && ef) {
                g_CurrentEnvironment.Red = ed->Sky.Red + (s32)((ef->Sky.Red - ed->Sky.Red) * u);
                g_CurrentEnvironment.Green = ed->Sky.Green + (s32)((ef->Sky.Green - ed->Sky.Green) * u);
                g_CurrentEnvironment.Blue = ed->Sky.Blue + (s32)((ef->Sky.Blue - ed->Sky.Blue) * u);
                /* v0.2.8: only the colour is blended. The fog distances must match the visibility scale that is
                 * active (the camera layer's): a Dam/Facility mix of them under Facility's scale pushed the near
                 * fog past the walls at some heights - the whole well faded out to the clear colour (empty
                 * blue / magenta frames mid-drop). */
                {
                    s32 EL = R.envL ? R.envL : R.layer;   /* v0.2.10: the active environment's distances */
                    EnvironmentRecord *el = envRec((EL == 2 && R.gasReleased && R.gasOn) ? LEVELID_FACILITY + ENVIRONMENTDATA_ALT
                                                   : kLayerLevel[EL >= 1 && EL <= 3 ? EL : 1]);
                    if (el) {
                        g_CurrentEnvironment.FarIntensity = el->Fog.FarIntensity;
                        g_CurrentEnvironment.DifferenceFromFarIntensity = el->Fog.DifferenceFromFarIntensity;
                    }
                }
            }
        }
    }
    if (getenv("GE_ARK_FOGDBG") && (room == ARK_R_SHAFT1 || room == ARK_F_BASE + 13)) {
        static s32 lastClock = -1; extern s32 g_GlobalTimer;
        if (g_GlobalTimer != lastClock) { lastClock = g_GlobalTimer;
            printf(ARK ": fogdbg room %d eye %.1f layer %d col %d %d %d diff %d far %d vis %.3f\n", room,
                   g_CurrentPlayer ? g_CurrentPlayer->field_3C8 / get_room_data_float2() : 0.0f, R.layer,
                   g_CurrentEnvironment.Red, g_CurrentEnvironment.Green, g_CurrentEnvironment.Blue,
                   (s32)g_CurrentEnvironment.DifferenceFromFarIntensity, (s32)g_CurrentEnvironment.FarIntensity, bgGetLevelVisibilityScale()); }
    }
}

static s32 s_ventFromDam;   /* set by portArkForceShaftRooms: eye over the open hole */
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
        /* v0.2.8: shaft 1 also carries the ledge moss around the (bigger) hole, so it is drawn with the Dam;
         * no pitch-dependent rules any more (they popped rooms in and out at verta -20) */
        (void)via;
        if (cs == 0) ok = rs == 0 || r == ARK_R_SHAFT1 || (open && r == vent && s_ventFromDam);
        else if (cs == 2 || cam == vent) ok = rs != 0 || open;
        else ok = rs == 1;
        if (cs == 1 && cam != vent && r == ARK_R_SHAFT1) ok = 0;
        {   /* diag: GE_ARK_SKIPROOMS=a,b,.. never draws those rooms (find what covers a pixel) */
            static s32 nsk = -1, sk[16];
            if (nsk < 0) { const char *e = getenv("GE_ARK_SKIPROOMS"); nsk = 0;
                while (e && *e && nsk < 16) { sk[nsk++] = atoi(e); while (*e && *e != ',') e++; if (*e == ',') e++; } }
            for (s32 q = 0; q < nsk; q++) if (sk[q] == r) ok = 0;
        }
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
    /* v0.2.8: shaft 1 holds the ledge moss around the hole -> drawn whenever Dam room 59 is drawn (plate shut or
     * not). The Facility vent is drawn from the Dam only with the eye over the open hole (inside the well column
     * plus a margin): from there the ledge hides the rest of F13's crawl duct, which runs out under the ledge.
     * From inside the well (shaft 1 / F13 camera) both are always drawn. */
    extern s32 sub_GAME_7F0B39BC(s32 curroom, s32 unk1, void *screensize, s32 next);
    extern s32 g_BgCurrentRoom;
    const s32 vent = ARK_F_BASE + 13;
    s32 cam, inwell;
    f32 sc, ex, ey, ez;
    s_ventFromDam = 0;
    if (!portArkLive() || !g_CurrentPlayer) return;
    cam = g_BgCurrentRoom;
    inwell = (cam == ARK_R_SHAFT1 || cam == vent);
    sc = get_room_data_float2();
    ex = g_CurrentPlayer->field_3C4 / sc; ey = g_CurrentPlayer->field_3C8 / sc; ez = g_CurrentPlayer->field_3CC / sc;
    /* v0.2.12b: F13 whenever a line of sight through the open hole can reach below the seam (CAPY), at ANY eye
     * height. Before, the eye had to be within 120 of the plate: falling / looking down from higher up drew shaft 1
     * without F13, so the well ended in a clear-colour (sky) patch at the seam that vanished only on the way in.
     * From eye height h above the plate at horizontal offset d from the hole centre, the deepest point seen on the
     * far wall is h * 2 * HOLE / (d - HOLE) below the plate -> F13 can show while d < HOLE + 2 * HOLE * h / (PT - CAPY)
     * (per axis, + 4 margin). Inside that cone the ledge still hides F13's crawl duct (it runs out under the ledge). */
    if (sideOf(cam) == 0 && hatchOpen() && ey > ARK_PT - 2.0f) {
        f32 h = ey - ARK_PT, D = ARK_PT - ARK_CAPY;
        if (h < 0.0f) h = 0.0f;
        if (fabsf(ex - ARK_PLAT_X) < ARK_HOLE_X + 2.0f * ARK_HOLE_X * h / D + 4.0f
            && fabsf(ez - ARK_PLAT_Z) < ARK_HOLE_Z + 2.0f * ARK_HOLE_Z * h / D + 4.0f)
            s_ventFromDam = 1;
    }
    if (inwell || (sideOf(cam) == 0 && g_BgRoomInfo[ARK_LEDGE_ROOM].room_rendered)) {
        /* always (not only when missing): the portal walk adds shaft 1 clipped to the hole's screen rect, which
         * would cut the moss ring outside it; this widens the rect to the full view (bgRectOutersect) */
        sub_GAME_7F0B39BC(ARK_R_SHAFT1, 0, &g_CurrentPlayer->screensize, 1);
    }
    if (inwell || (s_ventFromDam && g_BgRoomInfo[ARK_LEDGE_ROOM].room_rendered)) {
        if (!g_BgRoomInfo[vent].room_rendered) sub_GAME_7F0B39BC(vent, 0, &g_CurrentPlayer->screensize, 1);
    }
}

/* ------------------------------------------------------------------ doors
 * Every door record of the merged setup is skipped at spawn (setupDoor never runs): no prop, no collision, and the
 * portal behind it is never deactivated, so it stays open and rendered. Kept: the laser plate's hatch (Train door
 * 371) and the shared door (Facility 57 / 58; Runway's hut wings 121 / 122 are skipped like the rest). */
s32 portArkSkipDoor(s32 pdefIndex, struct DoorRecord *door)
{
    s32 L;
    (void)door;
    if (!portArkLive() || portArkFull() || pdefIndex == ARKS_HATCH_PD || pdefIndex == kArksExitDoors[0] || pdefIndex == kArksExitDoors[1]) return 0;   /* v0.3 full: every door as stock */
    L = arkPdLayer(pdefIndex);
    s_doorsSkipped[L]++; s_doorsSkipped[0]++;
    if (s_nDoorPd < 160) s_doorPd[s_nDoorPd++] = pdefIndex;
    return 1;
}
s32 portArkDoorsSkipped(s32 layer) { return layer >= 0 && layer < 4 ? s_doorsSkipped[layer] : 0; }
s32 portArkDoorPd(s32 i) { return i >= 0 && i < s_nDoorPd ? s_doorPd[i] : -1; }
void portArkDoorsLog(void) { if (portArkFull()) { printf(ARK ": doors: all stock doors of the full setup spawned (none removed)\n"); return; } printf(ARK ": doors removed: %d (Dam %d, Facility %d, Runway %d), hatch + shared door 57/58 kept\n", s_doorsSkipped[0], s_doorsSkipped[1], s_doorsSkipped[2], s_doorsSkipped[3]); }

/* ------------------------------------------------------------------ world quads (none in v0.2) */
s32 g_PortArkQuads;
Gfx *portArkWorldDraw(Gfx *gdl)
{   /* v0.2: no ropes / cage any more (plain fall, plain drop) */
    extern Gfx *facend_bomb_draw(Gfx *gdl);
    extern s32 portDynFreeBytes(Gfx *gdl, s32 *vtxFree);
    s32 vf = 0;
    g_PortArkQuads = 0;
    if (portDynFreeBytes(gdl, &vf) < 64 * 1024 || vf < 128 * 1024) return gdl;   /* GM-21: never into the last margin of the dyn pools */
    return facend_bomb_draw(gdl);   /* GM-19: the green bomb ghost on the rear-right tank */
}

/* --ark-spawn-bungee: place Bond on the walkway a few steps behind stock pad 330, on the floor, facing the jump. */
static void spawnSpot(s32 gas, struct coord3d *pos, StandTile **stan, f32 *stanh, f32 *look);
void portArkBungeeSpawn(struct coord3d *pos, StandTile **stan, f32 *stanh, f32 *look)
{
    extern s32 portArkSpawnBungee(void);
    extern s32 portArkSpawnGashall(void);
    extern s32 portArkSpawnBottling(void);
    s32 mode;
    if (!portArkSpawnBungee() || !portArkSelected() || !pos || !stan) return;
    mode = portArkSpawnBottling() ? 2 : portArkSpawnGashall() ? 1 : 0;
    spawnSpot(mode, pos, stan, stanh, look);
}
/* v0.2.12 (Rudi: after ark_bungee Bond "walked oddly and got stuck at first"): the bungee spot was only checked for a
 * floor tile, not for Bond's collision circle - it sat 9 live units from the walkway's back edge (radius ~ 30), an
 * illegal stance: every move was refused until the port's wedge escape pushed him ~6 auth after ~6 ticks (a stall,
 * then a lurch). A spot must now hold the whole collision circle (+ a margin), as bondviewTryMoveToStan tests it. */
static s32 spotClear(StandTile *t, f32 x, f32 z)
{
    f32 sc = get_room_data_float2(), r = 0, h = 0, a = 0;
    StandTile *tt = t;
    f32 fl0, ra;
    if (!t) return 0;
    /* 1) the stan ring (works at level start too, before Bond's prop / collision exist): 8 points on the circle
     *    (collision radius + 2 auth) must have floor at the same height (no tile edge / wall / drop inside it) */
    if (g_CurrentPlayer && g_CurrentPlayer->prop) bondviewGetCollisionRadius(g_CurrentPlayer->prop, &r, &h, &a);
    if (r <= 0) r = 30.0f;   /* collision434 default (live) */
    ra = r / sc + 2.0f;
    fl0 = bondviewYPositionRelated(t, x * sc, z * sc) / sc;
    for (s32 k = 0; k < 8; k++) {
        f32 px = x + ra * sinf(k * 0.785398f), pz = z + ra * cosf(k * 0.785398f), fl;
        StandTile *c = tileBelow(px, fl0 + 30.0f, pz, NULL);
        if (!c) return 0;
        fl = bondviewYPositionRelated(c, px * sc, pz * sc) / sc;
        if (!(fl == fl) || fabsf(fl - fl0) > 3.0f) return 0;
    }
    /* 2) props / doors in the circle, once Bond's prop is set up (as bondviewTryMoveToStan tests it) */
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop || h <= 0) return 1;
    return stanTestVolume(&tt, x * sc, z * sc, r + 4.0f * sc, CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER, h, a) < 0;
}
/* the spot of --ark-spawn-bungee / --ark-spawn-gashall / --ark-spawn-bottling
 * (also the console teleports). mode 0 bungee, 1 gas hall, 2 bottling door, 3 finale room 59 (ark_finale). */
static void spawnSpot(s32 gas, struct coord3d *pos, StandTile **stan, f32 *stanh, f32 *look)
{
    extern stagesetup g_CurrentSetup;
    extern f32 bondviewYPositionRelated(StandTile *tile, f32 x, f32 z);
    PadRecord *pd;
    f32 sc, lx, lz, len, ax, az, feet;
    StandTile *t = NULL;
    s32 d;
    if (gas == 3) {
        /* phase 0.4 ark_finale: room 59 (runtime FACEND_ROOM_SPAWN), on the axis of portal 76, facing west into room 60
         * where the floor hatch is. The stock spot is converted with the Facility placement (port_ark_setup.c). If it has
         * no room-59 floor, nearby spots along the corridor are tried; each must hold an 8 auth ring of level floor. */
        static const f32 kOff[7][2] = { { 0, 0 }, { 40, 0 }, { -40, 0 }, { 0, 40 }, { 0, -40 }, { 80, 0 }, { 0, 80 } };
        s32 k;
        sc = get_room_data_float2();
        for (k = 0; k < 7 && !t; k++) {
            f32 sx = FACEND_SPAWN_STOCK_X + kOff[k][0], sz = FACEND_SPAWN_STOCK_Z + kOff[k][1], fl;
            s32 ok = 1;
            StandTile *c;
            ax = (f32)(ARK_AX + ARK_FA * (sx - ARK_FSX));
            az = (f32)(ARK_AZ + ARK_FA * (sz - ARK_FSZ));
            feet = (f32)(ARK_FY + ARK_FA * FACEND_SPAWN_STOCK_Y);
            c = tileBelow(ax, feet + 40.0f, az, NULL);
            if (!c || (s32)c->room != FACEND_ROOM_SPAWN) continue;
            fl = bondviewYPositionRelated(c, ax * sc, az * sc) / sc;
            if (!(fl == fl) || fabsf(fl - feet) > 10.0f) continue;
            for (s32 q = 0; q < 8 && ok; q++) {
                f32 px = ax + 8.0f * sinf(q * 0.785398f), pz = az + 8.0f * cosf(q * 0.785398f), f2;
                StandTile *e = tileBelow(px, fl + 30.0f, pz, NULL);
                if (!e) { ok = 0; break; }
                f2 = bondviewYPositionRelated(e, px * sc, pz * sc) / sc;
                if (!(f2 == f2) || fabsf(f2 - fl) > 3.0f) ok = 0;
            }
            if (!ok) continue;
            t = c; feet = fl;
            if (k) printf(ARK ": finale spawn: room-59 spot %d used (offset %.0f %.0f stock)\n", k, kOff[k][0], kOff[k][1]);
        }
        if (!t) {
            printf(ARK ": finale spawn: no room-59 floor near stock %.0f %.0f; keeping Bond where he is\n", FACEND_SPAWN_STOCK_X, FACEND_SPAWN_STOCK_Z);
            return;
        }
        pos->x = ax * sc; pos->z = az * sc;
        *stan = t;
        *stanh = feet * sc;
        pos->y = g_CurrentPlayer->eyeheight + *stanh;
        g_CurrentPlayer->field_70 = *stanh;
        *look = FACEND_SPAWN_YAW * (M_TAU_F / 360.0f);
        g_CurrentPlayer->vv_verta = 0.0f;
        printf(ARK ": finale spawn: Bond at %.1f %.1f %.1f (room %d), yaw %.0f, facing room 60 / the floor hatch (%.1f %.1f, %.1f auth ahead)\n",
               ax, feet, az, (s32)t->room, FACEND_SPAWN_YAW,
               (f32)(ARK_AX + ARK_FA * (FACEND_HATCH_STOCK_X - ARK_FSX)), (f32)(ARK_AZ + ARK_FA * (FACEND_HATCH_STOCK_Z - ARK_FSZ)),
               ax - (f32)(ARK_AX + ARK_FA * (FACEND_HATCH_STOCK_X - ARK_FSX)));
        return;
    }
    if (gas == 2) {
        /* Corridor side of Facility pad 121. The side is whichever way is away
         * from Alec, and the spot only has to hold a ~7 auth circle (spotClear's
         * radius is ~130 auth and rejects the whole corridor). */
        extern s32 portArkFacendOutsideAuth(f32 *x, f32 *feet, f32 *z, f32 *yaw);
        f32 yaw = 0;
        if (!portArkFacendOutsideAuth(&ax, &feet, &az, &yaw)) {
            printf(ARK ": bottling spawn: no floor outside pad %d; keeping the normal start\n", 367 + 121);
            return;
        }
        sc = get_room_data_float2();
        t = tileBelow(ax, feet + 40.0f, az, NULL);
        if (!t) {
            printf(ARK ": bottling spawn: corridor spot %.1f %.1f %.1f lost its floor; keeping the normal start\n", ax, feet, az);
            return;
        }
        pos->x = ax * sc; pos->z = az * sc;
        *stan = t;
        *stanh = feet * sc;
        pos->y = g_CurrentPlayer->eyeheight + *stanh;
        g_CurrentPlayer->field_70 = *stanh;
        *look = yaw;
        g_CurrentPlayer->vv_verta = 0.0f;
        printf(ARK ": bottling spawn: Bond at %.1f %.1f %.1f (room %d), facing the door-decoder door\n",
               ax, feet, az, (s32)t->room);
        return;
    }
    if (gas) {
        /* Hall south of the tanks, facing north, before mines are placed. */
        f32 x = 1920.0f, y = ((f32)ARK_DY) + 40.0f, z = -1220.0f, fl;
        sc = get_room_data_float2();
        t = tileBelow(x, y, z, NULL);
        /* v0.2.12: 1920 / -1220 is on the stair landing (12 above the hall floor) with a railing post 12 auth ahead:
         * the first step north ran into it. Take the first spot west of it whose circle is clear and whose way north
         * (30 auth) is open; the old spot stays the fallback. */
        {   static const f32 kDx[5] = { 0, -15, -30, -45, -60 };
            for (s32 k = 0; k < 5; k++) {
                f32 cx = 1920.0f + kDx[k], r = 0, hh = 0, aa = 0;
                StandTile *c = tileBelow(cx, y, z, NULL), *lt;
                if (!c || !spotClear(c, cx, z)) continue;
                bondviewGetCollisionRadius(g_CurrentPlayer->prop, &r, &hh, &aa);
                lt = c;
                if (!stanTestLineUnobstructed(&lt, cx * sc, z * sc, cx * sc, (z + 30.0f) * sc, CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER, hh, aa, 0.0f, 1.0f)) continue;
                lt = c;
                if (!stanTestLineUnobstructed(&lt, (cx - 20.0f) * sc, z * sc, (cx - 20.0f) * sc, (z + 30.0f) * sc, CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER, hh, aa, 0.0f, 1.0f)) continue;
                lt = c;
                if (!stanTestLineUnobstructed(&lt, (cx + 20.0f) * sc, z * sc, (cx + 20.0f) * sc, (z + 30.0f) * sc, CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER, hh, aa, 0.0f, 1.0f)) continue;
                x = cx; t = c; break;
            } }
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
    for (s32 pass = 0; pass < 2 && !t; pass++)   /* pass 0: the collision circle must be clear; 1: floor only (old rule) */
    for (d = 80; d >= 20 && !t; d -= 10)
    for (s32 sI = 0; sI < 5 && !t; sI++) {   /* straight behind the pad, then 8 / 16 auth to either side */
        static const f32 kSide[5] = { 0, 8, -8, 16, -16 };
        f32 x = (pd->pos.x - lx * (f32)d * sc) / sc + lz * kSide[sI], z = (pd->pos.z - lz * (f32)d * sc) / sc - lx * kSide[sI];
        f32 y = pd->pos.y / sc + 30.0f;
        StandTile *c = tileBelow(x, y, z, NULL);
        f32 fl;
        if (!c) continue;
        fl = bondviewYPositionRelated(c, x * sc, z * sc) / sc;
        if (!(fl == fl) || fabsf(fl - pd->pos.y / sc) > 40.0f) continue;
        if ((s32)c->room == 64) continue;
        if (pass == 0 && !spotClear(c, x, z)) continue;
        t = c; ax = x; az = z; feet = fl;
        if (pass) printf(ARK ": bungee spawn: no spot with a clear collision circle - using a floor-only spot\n");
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

/* ------------------------------------------------------------------ v0.2.8 console teleports
 * tilde console 'ark_bungee' / 'ark_gashall' (port_console.c, console thread) queue a request; the game thread
 * runs it here at the start of portArkRtTick: Bond to the same spot as --ark-spawn-bungee / --ark-spawn-gashall,
 * any ride stopped, layer / vis / fog set at once (no blend), the music jumps to that section's theme, and for
 * the gas hall the film scene goes back to "before mines". */
s32 portArkConCmd(const char *cmd)
{
    if (!portArkLive()) return 0;
    s_conReq = !strcmp(cmd, "ark_finale_door") ? 5 : !strcmp(cmd, "ark_finale") ? 4 : !strcmp(cmd, "ark_bottling") ? 3 : !strcmp(cmd, "ark_gashall") ? 2 : 1;
    return 1;
}
static const char *conKindName(s32 kind)
{
    return kind == 5 ? "ark_finale_door" : kind == 4 ? "ark_finale" : kind == 3 ? "ark_bottling" : kind == 2 ? "ark_gashall" : "ark_bungee";
}
static void conTeleport(s32 kind)
{
    coord3d pos; StandTile *t = NULL; f32 h = 0, look = 0, sc = get_room_data_float2();
    s32 L;
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop) return;
    pos = g_CurrentPlayer->prop->pos;
    spawnSpot(kind == 4 ? 3 : kind >= 3 ? 2 : kind == 2, &pos, &t, &h, &look);
    if (!t) { printf(ARK ": console %s: no spawn floor found - Bond not moved\n", conKindName(kind)); return; }
    s_dbgHold = 0; s_auditOn = 0; s_auditKeepLedge = 0; s_still = -1;
    /* v0.2.12: no music reset here any more - a running fallback crossfade (R.musT) finishes normally; only the
     * Runway door bleed (Track 2) is faded out because Bond leaves the door */
    if (R.musDoor) { musicTrack2FadeOut(1.0f); R.musDoor = 0; }
    R.st = RT_WALK; R.t = 0; R.landT = 0; R.musDropLogged = 0; R.plateT = 0; R.v0[0] = R.v0[1] = 0;
    /* v0.2.12 (Rudi: after ark_bungee Bond walked oddly and got stuck): a full stock-spawn reset of the movement
     * state - fall speed, landing bounce, the 'on a prop / lift' tile override (field_2A6C / 2A70, which put Bond
     * back on a tile of the OLD place), all speeds, any shot / forced push */
    g_CurrentPlayer->field_2A6C = 0; g_CurrentPlayer->field_2A70 = NULL;
    g_CurrentPlayer->field_8C = 0; g_CurrentPlayer->vertical_bounce_adjust = 0.0f;
    g_CurrentPlayer->speedstrafe = g_CurrentPlayer->speedboost = 0.0f;
    if (kind >= 2) { R.done[1] = 1; R.done[2] = 1; } else { R.done[1] = 0; R.done[2] = 0; R.musDropLogged = 0; }
    R.done[3] = 0;
    hold(pos.x / sc, h / sc, pos.z / sc, t);
    snapEye(t);
    if (kind >= 2) arkArrive(2);   /* Facility arrival loadout (gas hall, or the bottling door) */
    g_CurrentPlayer->vv_theta = look * (360.0f / M_TAU_F);
    g_CurrentPlayer->speedtheta = g_CurrentPlayer->speedverta = 0.0f;
    g_CurrentPlayer->speedforwards = g_CurrentPlayer->speedsideways = 0.0f;
    g_CurrentPlayer->bondshotspeed.f[0] = g_CurrentPlayer->bondshotspeed.f[1] = g_CurrentPlayer->bondshotspeed.f[2] = 0.0f;
    g_ForceBondMoveOffset.f[0] = g_ForceBondMoveOffset.f[1] = g_ForceBondMoveOffset.f[2] = 0.0f;
    L = layerOf(t->room);
    s_envRoom = t->room;
    setLayer(L);
    R.envT = 0; envApplyLerp(R.envL, R.envL, 1.0f);
    portArkMusicJumpTo(L == 2 ? 2 : 1);
    if (kind == 2) portArkSceneConsoleReset();
    if (kind == 5) {   /* v0.3.3: Doak met, the decoder handed over and drawn, the earlier objectives done; facing the decoder door */
        extern s32 portArkFacendFinaleStateEx(const char *why, s32 faceDoor);
        portArkFacendFinaleStateEx("console ark_finale_door", 1);
        facend_no_auto("console ark_finale_door");   /* GM-28 #11: the legacy v0.3.3 test start stays legacy */
    }
    if (kind == 4) {   /* phase 0.4: the same state, but Bond in room 59 facing room 60 (the floor hatch); package 1 armed */
        extern s32 portArkFacendFinaleStateEx(const char *why, s32 faceDoor);
        facend_reset_all("console ark_finale");   /* nothing of an earlier run in this level survives */
        portArkFacendFinaleStateEx("console ark_finale", 0);
        g_CurrentPlayer->vv_theta = look * (360.0f / M_TAU_F);
        g_CurrentPlayer->vv_verta = 0.0f;
        facend_arm_finale("console ark_finale");
    }
    printf(ARK ": console %s: Bond at %.1f %.1f %.1f (room %d, layer %d, yaw %.0f)\n", conKindName(kind),
           pos.x / sc, h / sc, pos.z / sc, (s32)t->room, R.layer, g_CurrentPlayer->vv_theta);
}

/* v0.2.8 verification: put the plate back over the hole (render only - portal, collision and state stay open)
 * for the second frame of each gap-probe still: from below it hides the legit sky behind the hole, from above
 * it marks where the hole is on screen. */
void portArkPlateProbe(s32 on)
{
    static s32 saved; static coord3d keep;
    DoorRecord *h = door(ARKS_HATCH_PD);
    f32 sc = get_room_data_float2();
    if (!h || !h->prop || HF.state != 2) return;
    /* on 1: back over the hole; 2: far away (out of every view); 0: back where it rests */
    if (on && !saved) { keep = h->runtime_pos; saved = 1; }
    if (on == 1) hatchPlace(h, HF.x0, HF.y0, HF.z0);
    else if (on == 2) hatchPlace(h, HF.x0 + 20000.0f * sc, HF.y0, HF.z0);
    else if (saved) { saved = 0; hatchPlace(h, keep.x, keep.y, keep.z); }
}

/* v0.2.11 (Rudi): the 20 plate bolts are cut by the lasers only - the Piton Gun ("Grapple Laser", item 36, Bond's
 * Arkhangelsk loadout) and the watch laser (item 23, e.g. with the All Weapons cheat); bullets, explosions and
 * other weapons leave them whole. propobj.c objApplyDamage; 1 = the damage goes through. Not a bolt: always. */
s32 portArkBoltDamageAllowed(struct ObjectRecord *obj, s32 item)
{
    extern s32 facend_bomb_tank_damage_allowed(struct ObjectRecord *o, s32 item);
    if (!obj || !portArkLive()) return 1;
    if (!facend_bomb_tank_damage_allowed(obj, item)) return 0;   /* GM-19: the gas tanks stay whole during the finale */
    for (s32 b = 0; b < 20; b++)
        if (obj == setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 1 + 2 * b))
            return item == ITEM_PITONGUN || item == ITEM_WATCHLASER;
    return 1;
}
