/* Arkhangelsk v0.1 (walkthrough): the runtime - layer (Dam / Facility / Runway) from Bond's height with its
 * fog, sky, visibility scale and music; the three connections as scripted rides (Bond held, controls locked):
 *   bungee   Bond enters Dam room 64 (stock bungee pad 330's room) -> falls to the platform at the dam foot,
 *            2 rebounds, set down beside the laser plate (Train's floor hatch, bolts cut with the watch laser)
 *   rappel   the hatch has fallen away and Bond stands over the hole -> ~8 s down shaft 1 into Facility's vent
 *   lift     Bond in the lift head behind room 69's far wall (Facility exit doors 57 / 58 held open) -> ~10 s
 *            freight lift down shaft 2 onto Runway's start (one-way: the shafts have no floor)
 * The ropes and the lift cage are untextured world quads (bg.c world pass). All no-ops unless portArkLive(). */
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

#define ARK "ge: ark"
enum { RT_WALK, RT_BUNGEE, RT_RAPPEL, RT_LIFT };
static const s32 kLayerLevel[4] = { 0, LEVELID_DAM, LEVELID_FACILITY, LEVELID_RUNWAY };
static const s32 kLayerMusic[4] = { 0, M_DAM, M_FACILITY, M_RUNWAY };
static struct {
    s32 on, st, layer, t, headT, rides, started, plateT, plateFallback;
    f32 a[3], b[3];            /* ride start / end (auth, feet) */
    f32 cur[3];                /* Bond's feet now (auth) */
    StandTile *last;
    s32 done[4];               /* rides completed: 1 bungee 2 rappel 3 lift */
} R;

static s32 s_doorsSkipped[4], s_doorPd[160], s_nDoorPd;
extern stagesetup g_CurrentSetup;
void portArkRtReset(void) { memset(&R, 0, sizeof R); memset(s_doorsSkipped, 0, sizeof s_doorsSkipped); s_nDoorPd = 0; }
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

#define BUNGEE_FALL 270    /* ticks @60 */
#define BUNGEE_BOUNCE 210
#define RAPPEL_T 480
#define LIFT_T 600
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
    setLayer(fy > ARK_Y_DAM_FAC ? 1 : fy > ARK_Y_FAC_RUN ? 2 : 3);
    {   /* Facility exit doors 57 / 58: held open (no objective needed) */
        for (s32 k = 0; k < 2; k++) { DoorRecord *d = door(kArksExitDoors[k]); if (d && d->prop && doorIsClosed(d)) doorActivate(d, DOORSTATE_OPENING); }
    }
    /* v0.1 walkthrough fallback: the laser plate's bolt cut is not reliable yet - if the hatch is still shut 20 s after
     * the bungee landing, it falls away by itself so the route never dead-ends at the plate */
    if (R.done[1] && !R.plateFallback && room == ARK_R_PLAT) {
        DoorRecord *h = door(ARKS_HATCH_PD);
        if (h && h->prop && doorIsClosed(h) && (R.plateT += dt) > 20 * 60) {
            doorActivate(h, DOORSTATE_OPENING); R.plateFallback = 1;
            printf(ARK ": laser plate: hatch opened by the walkthrough fallback (bolts not cut)\n");
        }
    }
    switch (R.st) {
    case RT_WALK:
        if (room == 64 && !R.done[1] && g_CameraMode == CAMERAMODE_FP) {
            f32 a[3] = { fx, fy, fz }, b[3] = { ARK_PLAT_X, ARK_PT, ARK_PLAT_Z - 40.0f };
            startRide(RT_BUNGEE, a, b, "bungee");
        } else if (hatchOpen() && !R.done[2] && fabsf(fx - ARK_PLAT_X) < ARK_HOLE_X - 2.0f && fabsf(fz - ARK_PLAT_Z) < ARK_HOLE_Z - 2.0f && fabsf(fy - ARK_PT) < 30.0f) {
            f32 a[3] = { ARK_PLAT_X, ARK_PT, ARK_PLAT_Z }, b[3] = { ARK_PLAT_X, ARK_VENT_FLOOR, ARK_PLAT_Z };
            startRide(RT_RAPPEL, a, b, "rappel");
        } else if (room == ARK_R_HEAD && !R.done[3]) {
            if ((R.headT += dt) > 40) {
                f32 a[3] = { (ARK_HX0 + ARK_HX1) * 0.5f, ARK_HFLOOR, (ARK_HZB + ARK_HZW) * 0.5f }, b[3] = { a[0], ARK_RFLOOR, a[2] };
                startRide(RT_LIFT, a, b, "freight lift");
            }
        } else R.headT = 0;
        break;
    case RT_BUNGEE: {
        static const u8 kRooms[] = { 64, 59, 17, ARK_R_PLAT, 0xff };   /* stanFindTileBelowPos reads at most 4 rooms */
        static const u8 kPlat[] = { ARK_R_PLAT, 0xff };
        f32 t = (R.t += dt), x, y, z, bot = ARK_PT + 60.0f;
        if (t < BUNGEE_FALL) {
            f32 u = t / BUNGEE_FALL, e = u * u * (1.6f - 0.6f * u);     /* accelerating, braking at the end of the stretch */
            x = R.a[0] + (R.b[0] - R.a[0]) * sm(u); z = R.a[2] + (R.b[2] - R.a[2]) * sm(u); y = R.a[1] + (bot - R.a[1]) * e;
        } else if (t < BUNGEE_FALL + BUNGEE_BOUNCE) {
            f32 u = (t - BUNGEE_FALL) / BUNGEE_BOUNCE, s = sinf(u * 6.2831853f);
            x = R.b[0]; z = R.b[2]; y = bot + (u < 0.5f ? 900.0f : 220.0f) * (s < 0 ? -s : s) * (1.0f - u) - 60.0f * sm(u);
        } else { land(R.b[0], R.b[1], R.b[2], kPlat, "bungee"); R.done[1] = 1; break; }
        { StandTile *tt = tileBelow(x, y + 5.0f, z, kRooms); hold(x, y, z, tt); }
        break; }
    case RT_RAPPEL: {
        static const u8 kRooms[] = { ARK_R_PLAT, 0xff };
        static const u8 kVent[] = { ARK_F_BASE + 13, 0xff };
        f32 u = (R.t += dt) / (f32)RAPPEL_T, y = R.a[1] + (R.b[1] - R.a[1]) * sm(u);
        StandTile *t = y > ARK_PT - 20.0f ? tileBelow(R.a[0], ARK_PT + 5.0f, R.a[2], kRooms) : y > ARK_CAPY ? portArkTile(4, ARK_T_S1) : tileBelow(R.a[0], ARK_CAPY - 1.0f, R.a[2], kVent);
        if (u >= 1.0f) { land(R.b[0], R.b[1], R.b[2], kVent, "rappel"); R.done[2] = 1; break; }
        hold(R.a[0], y, R.a[2], t);
        break; }
    case RT_LIFT: {
        static const u8 kRun[] = { ARK_R_BASE + 1, 0xff };
        f32 u = (R.t += dt) / (f32)LIFT_T, y = R.a[1] + (R.b[1] - R.a[1]) * sm(u);
        StandTile *t = y > ARK_HFLOOR - 20.0f ? portArkTile(4, ARK_T_HEAD) : y > ARK_RCEIL ? portArkTile(4, ARK_T_S2) : tileBelow(R.a[0], ARK_RCEIL - 1.0f, R.a[2], kRun);
        if (u >= 1.0f) { land(R.b[0], R.b[1], R.b[2], kRun, "freight lift"); R.done[3] = 1; break; }
        hold(R.a[0], y, R.a[2], t);
        break; }
    }
}

/* ------------------------------------------------------------------ v0.1.1: no doors
 * Every door record of the merged setup is skipped at spawn (setupDoor never runs): no prop, no collision, and the
 * portal behind it is never deactivated, so it stays open and rendered. Doors never touch the stan. Kept: the laser
 * plate's hatch (Train door 371) - the rappel / fallback need it. */
s32 portArkSkipDoor(s32 pdefIndex, struct DoorRecord *door)
{
    s32 L; f32 y;
    if (!portArkLive() || pdefIndex == ARKS_HATCH_PD) return 0;
    y = g_CurrentSetup.boundpads ? g_CurrentSetup.boundpads[door->pad].pos.f[1] / get_room_data_float2() : 0.0f;
    L = y > ARK_Y_DAM_FAC ? 1 : y > ARK_Y_FAC_RUN ? 2 : 3;
    s_doorsSkipped[L]++; s_doorsSkipped[0]++;
    if (s_nDoorPd < 160) s_doorPd[s_nDoorPd++] = pdefIndex;
    return 1;
}
s32 portArkDoorsSkipped(s32 layer) { return layer >= 0 && layer < 4 ? s_doorsSkipped[layer] : 0; }
s32 portArkDoorPd(s32 i) { return i >= 0 && i < s_nDoorPd ? s_doorPd[i] : -1; }
void portArkDoorsLog(void) { printf(ARK ": doors removed: %d (Dam %d, Facility %d, Runway %d), hatch kept\n", s_doorsSkipped[0], s_doorsSkipped[1], s_doorsSkipped[2], s_doorsSkipped[3]); }

/* ------------------------------------------------------------------ ropes + cage (world quads) */
#define FXS 2.0f
#define MAXQ 1400
static Vtx s_v[2][MAXQ * 4];
static s32 s_buf;
s32 g_PortArkQuads;
static void q4(Vtx *v, f32 P[4][3], const f32 o[3], u8 r, u8 g, u8 b)
{
    for (s32 q = 0; q < 4; q++) {
        for (s32 i = 0; i < 3; i++) { f32 c = (P[q][i] - o[i]) * FXS; if (c > 32000) c = 32000; if (c < -32000) c = -32000; v[q].v.ob[i] = (s16)c; }
        v[q].v.flag = 0; v[q].v.tc[0] = v[q].v.tc[1] = 0;
        v[q].v.cn[0] = r; v[q].v.cn[1] = g; v[q].v.cn[2] = b; v[q].v.cn[3] = 255;
    }
}
static s32 rope(Vtx *v, s32 nq, const f32 top[3], const f32 bot[3], const f32 o[3])
{
    static const f32 shade[4] = { 1.0f, 0.78f, 0.55f, 0.72f };
    f32 len = top[1] - bot[1]; s32 ns = (s32)(fabsf(len) / 40.0f) + 1;
    for (s32 s = 0; s < ns && nq + 4 <= MAXQ; s++) {
        f32 u0 = (f32)s / ns, u1 = (f32)(s + 1) / ns;
        f32 a[3] = { bot[0] + (top[0] - bot[0]) * u0, bot[1] + len * u0, bot[2] + (top[2] - bot[2]) * u0 };
        f32 b[3] = { bot[0] + (top[0] - bot[0]) * u1, bot[1] + len * u1, bot[2] + (top[2] - bot[2]) * u1 };
        for (s32 side = 0; side < 4; side++, nq++) {
            f32 h = 0.7f, dx0 = side == 0 ? h : side == 2 ? -h : 0, dz0 = side == 1 ? h : side == 3 ? -h : 0;
            f32 dx1 = side == 3 ? h : side == 1 ? -h : 0, dz1 = side == 0 ? h : side == 2 ? -h : 0;
            f32 P[4][3] = { { a[0] + dx0, a[1], a[2] + dz0 }, { a[0] + dx1, a[1], a[2] + dz1 }, { b[0] + dx1, b[1], b[2] + dz1 }, { b[0] + dx0, b[1], b[2] + dz0 } };
            q4(&v[nq * 4], P, o, (u8)(118 * shade[side]), (u8)(100 * shade[side]), (u8)(70 * shade[side]));
        }
    }
    return nq;
}
Gfx *portArkWorldDraw(Gfx *gdl)
{
    PropRecord *bp; s32 room, nq = 0; f32 o[3]; Vtx *v; Mtx *m; f32 mf[4][4];
    if (!portArkLive() || R.st == RT_WALK || !g_CurrentPlayer || !(bp = g_CurrentPlayer->prop) || !bp->stan) { g_PortArkQuads = 0; return gdl; }
    room = bp->stan->room;
    { coord3d *rp = getRoomPositionByIndex(room); if (!rp) return gdl; o[0] = rp->x; o[1] = rp->y; o[2] = rp->z; }
    v = s_v[s_buf]; s_buf ^= 1;
    if (R.st == RT_BUNGEE) {
        f32 top[3] = { R.a[0], R.a[1] + 40.0f, R.a[2] }, bot[3] = { R.cur[0] + 4.0f, R.cur[1] + 30.0f, R.cur[2] + 4.0f };
        if (fabsf(top[1] - o[1]) < 15000.0f && fabsf(bot[1] - o[1]) < 15000.0f) nq = rope(v, nq, top, bot, o);
    } else if (R.st == RT_RAPPEL) {
        f32 top[3] = { R.a[0] + 3.0f, ARK_PT + 40.0f, R.a[2] + 3.0f }, bot[3] = { R.cur[0] + 3.0f, R.cur[1] + 20.0f, R.cur[2] + 3.0f };
        if (fabsf(bot[1] - o[1]) < 15000.0f) { if (top[1] - o[1] > 15000.0f) top[1] = o[1] + 15000.0f; nq = rope(v, nq, top, bot, o); }
    } else if (R.st == RT_LIFT) {
        f32 x0 = ARK_HX0 + 3.0f, x1 = ARK_HX1 - 3.0f, z0 = ARK_HZB + 3.0f, z1 = ARK_HZW - 3.0f, y = R.cur[1] - 0.5f, yr = y + 16.0f;
        f32 F[4][3] = { { x0, y, z0 }, { x1, y, z0 }, { x1, y, z1 }, { x0, y, z1 } };
        q4(&v[nq++ * 4], F, o, 72, 68, 52);
        for (s32 k = 0; k < 4; k++) {   /* waist-high sides */
            f32 *pa = F[k], *pb = F[(k + 1) & 3];
            f32 W[4][3] = { { pa[0], y, pa[2] }, { pb[0], y, pb[2] }, { pb[0], yr, pb[2] }, { pa[0], yr, pa[2] } };
            q4(&v[nq++ * 4], W, o, 150, 122, 28);
        }
        for (s32 k = 0; k < 4; k++) {   /* the 4 cables up from the corners */
            f32 top[3] = { F[k][0], y + 400.0f, F[k][2] }, bot[3] = { F[k][0], yr, F[k][2] };
            nq = rope(v, nq, top, bot, o);
        }
    }
    g_PortArkQuads = nq;
    if (!nq || !(m = dynAllocateMatrix())) return gdl;
    for (s32 i = 0; i < 4; i++) for (s32 j = 0; j < 4; j++) mf[i][j] = 0.0f;
    mf[0][0] = mf[1][1] = mf[2][2] = 1.0f / FXS; mf[3][3] = 1.0f;
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4])m);
    {
        Mtx *id = dynAllocateMatrix(); f32 fi[4][4];
        if (!id) return gdl;
        for (s32 i = 0; i < 4; i++) for (s32 j = 0; j < 4; j++) fi[i][j] = 0.0f;
        fi[0][0] = fi[1][1] = fi[2][2] = fi[3][3] = 1.0f;
        matrix_4x4_f32_to_s32(fi, (s32 (*)[4])id);
        gSPMatrix(gdl++, osVirtualToPhysical(id), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
    }
    gdl = applyRoomMatrixToDisplayList(gdl, room);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_NOPUSH);
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_TEXTURE_GEN | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    for (s32 q = 0; q < nq; q += 4) {
        s32 mm = nq - q < 4 ? nq - q : 4;
        gSPVertex(gdl++, osVirtualToPhysical(&v[q * 4]), mm * 4, 0);
        for (s32 k = 0; k < mm; k++) gSP2Triangles(gdl++, k * 4, k * 4 + 1, k * 4 + 2, 0, k * 4, k * 4 + 2, k * 4 + 3, 0);
    }
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    gSPPopMatrix(gdl++, G_MTX_MODELVIEW);
    return gdl;
}
