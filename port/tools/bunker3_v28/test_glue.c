/* v28 engine glue harness: port_b3v28_game.c + port_b3v28.c against fake engine state (real
 * types from the headers): bolt tagging + the damage filter, lamp shot -> vertex colours with
 * the witness and the stock-dark >> 2, the red alarm tint, portal acoustics through the
 * g_Props position, crouch tiles, the intro camera pads, the world fx display list,
 * v28.5.1 the CCTV storey hook (portB3vCctvSees). */
#include <stdio.h>
#include <stdlib.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/chrai.h"
#include "game/chr.h"
#include "game/bgfog.h"
#include "game/player.h"
#include "game/initanitable.h"
#include "port_b3v28.h"
#include "game/model.h"
#include "port_bunker3_npc.h"
#define B3N_HVY_TEST B3N_HVY
extern void *memset(void *, int, size_t);
extern void *memcpy(void *, const void *, size_t);
static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { fails++; printf("FAIL: %s\n", m); } } while (0)
/* ---- fake engine */
PropRecord g_Props[MAX_PROPS];
s_room_info g_BgRoomInfo[150];

s32 g_MaxNumRooms = 109;
bg_portal_data_entry *g_BgPortals;
ChrRecord *g_ChrSlots; s32 g_NumChrSlots;
s32 g_ClockTimer = 1;
enum CAMERAMODE g_CameraMode = CAMERAMODE_FP;
stagesetup g_CurrentSetup;
EnvironmentRecord fog_tables[3];
EnvironmentRecord *g_EnvironmentFoundp, *g_EnvironmentMainp, *g_EnvironmentAltp;
s32 animation_table_ptrs1[ANIM_MAX];
struct animation_table_data *ptr_animation_table;
ALBank *g_musicSfxBufferPtr;
static struct player s_pl; struct player *g_CurrentPlayer = &s_pl;
static int s_alarm, s_vent, s_fogLoads, s_sounds, s_freed;
s32 portBunker3GameOn(void) { return 1; }
/* v28.5.1: one Bunker 3 camera on bound pad 10005 (W1: mount y 238, look floor 93 BG) */
s32 portBunker3CamHeights(s32 pad, f32 *mountY, f32 *lookY) { if (pad != 10005) return -1; *mountY = 238.0f; *lookY = 93.0f; return 0; }
s32 portB3vCctvSees(PropRecord *cam, PropRecord *player, s32 stock);
s32 portBunker3GameVentOff(void) { return s_vent; }
s32 portBunker3GameAlarm(void) { return s_alarm; }
s32 portBunker3GameDiff(void) { return 3; }
s32 portBunker3GameNow(void) { return 0; }
f32 get_room_data_float2(void) { return 1.854206f; }
s32 getPlayerCount(void) { return 1; }
s32 lvlGetControlsLockedFlag(void) { return 0; }
static u8 s_darkV[8];
s32 portLightDarkenedInRoom(s32 room, u8 *mark, s32 n) { memset(mark, 0, n); if (room != 1) return 0; for (int i = 0; i < 8 && i < n; i++) mark[i] = s_darkV[i]; return 1; }
void portRoomCacheRoomFreed(s32 room) { (void)room; s_freed++; }
void portSndApplyPan(ALSoundState *st, coord3d *pos) { (void)st; (void)pos; }
s32 sub_GAME_7F053894(coord3d *pos, f32 low, f32 high) { (void)pos; (void)low; (void)high; return 20000; }
void fogLoadCurrentEnvironment(EnvironmentRecord *e) { (void)e; s_fogLoads++; }
ALSoundState *sndPlaySfx(struct ALBankAlt_s *b, s16 id, ALSoundState *st) { (void)b; (void)id; (void)st; s_sounds++; return NULL; }
void sndCreatePostEvent(ALSoundState *st, s16 e, s32 a) { (void)st; (void)e; (void)a; }
/* v28.2: Bond intro (anim 56) + heavy walk (59): fake animext / model calls, recorded */
static struct ModelAnimation s_ext56 = { .unk04 = 100 }, s_ext59 = { .unk04 = 56 }, s_ext61 = { .unk04 = 72 }, s_ext62 = { .unk04 = 120 }, *s_curAnim;
/* v28.4: 70 FLASHLIGHT_UP, 71 LIMP, 75 HEAD_TURN (fake), the NPC getters / engine calls of port_b3v28_v84.c */
static struct ModelAnimation s_ext70 = { .unk04 = 163 }, s_ext71 = { .unk04 = 60 }, s_ext73 = { .unk04 = 84 }, s_ext75 = { .unk04 = 72 };
static int s_flip = -1, s_moveId = -1, s_moveFlip, s_hits[4], s_grateShot = -1; static f32 s_subRotY;
/* v28.3 W1 locker door: rotor 5, the angle the glue sets, the frame the fake model reports */
static s32 s_doorRotor = 5, s_doorSets; static f32 s_doorRad = -1, s_frame;
s32 portBunker3LockerDoorRotor(void) { return s_doorRotor; }
void portBunker3DoorSet(s32 r, f32 rad) { if (r == 5) { s_doorRad = rad; s_doorSets++; } }
s32 portBunker3RoomDoorVtx(s32 room, s32 *v0, s32 *nv) { (void)room; (void)v0; (void)nv; return 0; }
f32 portAnimExtLockerDoorAngle(s32 id, f32 f) { return id == 62 ? 95.0f : id == 61 ? (f < 24 ? 0.0f : f > 58 ? 95.0f : (f - 24) * 95.0f / 34.0f) : 0.0f; }
static int s_loopSet, s_liveType = -1; static f32 s_endFrame = -2, s_roty = -9, s_yaw;
static coord3d s_subOff;
s32 portAnimExtIsLoop(s32 id) { switch (id) { case 35: case 36: case 38: case 39: case 41: case 43: case 44: case 49: case 52: case 54: case 58: case 59: case 60: case 62: case 63: case 64: case 69: case 70: case 71: case 72: case 76: return 1; default: return 0; } }   /* v28.4: + 69-72 (68ffd40, 20 loops); v28.3: = port_animext.c s_anim_loop (Animation Bot b5d2935; check_loops.py compares) */
struct ModelAnimation *portAnimExtAnim(s32 id) { return id == 56 ? &s_ext56 : id == 59 ? &s_ext59 : id == 61 ? &s_ext61 : id == 62 ? &s_ext62 : id == 70 ? &s_ext70 : id == 71 ? &s_ext71 : id == 73 ? &s_ext73 : id == 75 ? &s_ext75 : NULL; }
s32 b3gdMoveAnim(void *chr, s32 speed, s32 *flip) { (void)chr; (void)speed; if (flip) *flip = s_moveFlip; return s_moveId; }
void b3gdOnChrHit(void *chr, s32 hitpart) { (void)chr; s_hits[0]++; s_hits[1] = hitpart; }
void b3gdOnShotThroughGrate(s32 g) { s_grateShot = g; }
ChrRecord *chrFindByLiteralId(s32 n) { for (s32 i = 0; i < g_NumChrSlots; i++) if (g_ChrSlots[i].chrnum == n) return &g_ChrSlots[i]; return NULL; }
s32 portAnimExtLightRay(s32 id, f32 frame, f32 *o, f32 *d) { (void)frame; if (id != 70) return 0; o[0] = 60; o[1] = 1500; o[2] = 400; d[0] = 0; d[1] = 0.8f; d[2] = 0.6f; return 1; }
static coord3d s_eye; coord3d *bondviewGetCurrentPlayersPosition(void) { return &s_eye; }
void modelSetAnimation(Model *m, struct ModelAnimation *a, s32 flip, f32 start, f32 speed, f32 merge) { (void)m; s_flip = flip; (void)start; (void)speed; (void)merge; s_curAnim = a; s_loopSet = 0; s_endFrame = -1; }
void modelSetAnimLooping(Model *m, f32 f, f32 merge) { (void)m; (void)f; (void)merge; s_loopSet = 1; }
void modelSetAnimEndFrame(Model *m, f32 f) { (void)m; s_endFrame = f >= s_curAnim->unk04 - 1 ? -1 : f; }
void getsuboffset(Model *m, coord3d *o) { (void)m; *o = s_subOff; }
void setsuboffset(Model *m, coord3d *o) { (void)m; s_subOff = *o; }
void setsubroty(Model *m, f32 a) { (void)m; s_roty = a; s_subRotY = a; }
f32 bondviewGetPlayerYawRadians(void) { return s_yaw; }
s32 b3gdLiveType(void *chr) { (void)chr; return s_liveType; }
struct ModelAnimation *objecthandlerGetModelAnim(struct Model *m) { (void)m; return s_curAnim; }
f32 modelGetAnimFrame(Model *m) { (void)m; return s_frame; }
f32 modelGetAnimEndFrame(Model *m) { (void)m; return 1; }
f32 getsubroty(Model *m) { (void)m; return s_subRotY; }
static u8 s_rendered[150];
u8 getROOMID_isRendered(int r) { return r >= 0 && r < 150 ? s_rendered[r] : 0; }
extern const char *b3vKeyOfRoom(s32 room);
s32 portBunker3RoomByKey(const char *k) { for (int i = 1; i <= b3vMetaRoomCount(); i++) { (void)k; } extern s32 b3vTestKey(const char *); return b3vTestKey(k); }
static s32 s_padIcam[2] = { 3, 4 };
s32 portBunker3PadByName(const char *n) { extern unsigned long strlen(const char *); return n[strlen(n) - 1] == 'b' ? s_padIcam[1] : s_padIcam[0]; }
/* room 1 (W1): 479 static vertices, our "generated" data = live data */
static u8 s_orig[480 * 16];
static u8 s_live[480 * 16];
/* room 4 (S3K): two corner vertices, -600..600 around Bond, open to the sky */
static const u8 s_s3k[32] = { 0xFD, 0xA8, 0xFF, 0x38, 0xFD, 0xA8, 0,0,0,0,0,0, 0,0,0,0,  0x02, 0x58, 0x01, 0x90, 0x02, 0x58, 0,0,0,0,0,0, 0,0,0,0 };
const u8 *portBunker3RoomOrigVtx(s32 room, s32 *nv, s32 *ns) { if (room == 4) { *nv = *ns = 2; return s_s3k; } if (room != 1) return NULL; *nv = 479; *ns = 479; return s_orig; }
s32 portBunker3RoomOrg(s32 room, f32 o[3]) { o[0] = room == 1 || room == 4 ? -1640.0f : 0; o[1] = 93.0f; o[2] = 740.0f; return 1; }
static coord3d s_rp = { { { -1640.0f, 93.0f, 740.0f } } };
coord3d *getRoomPositionByIndex(s32 r) { (void)r; return &s_rp; }
static Mtxf s_cam;
Mtxf *camGetWorldToScreenMtxf(void) { return &s_cam; }
static Mtx s_mtx[4]; static int s_nm;
Mtx *dynAllocateMatrix(void) { return &s_mtx[s_nm++ & 3]; }
void matrix_4x4_f32_to_s32(f32 mf[4][4], s32 ms[4][4]) { (void)mf; (void)ms; }
Gfx *applyRoomMatrixToDisplayList(Gfx *g, s32 r) { (void)r; gSPNoOp(g++); return g; }
u32 osVirtualToPhysical(void *p) { return (u32)(size_t)p; }
s32 portBunker3BunkFrame(s32 pad, f32 surf[3], f32 head[3], f32 standup[3]) {   /* pad 7 = K1_bunk1, 8 = K1_bunk9 (mirrored) */
    if (pad != 7 && pad != 8) return 0;
    surf[0] = -1869; surf[1] = -388; surf[2] = pad == 7 ? 833 : 467; head[0] = 0; head[1] = 0; head[2] = pad == 7 ? 1 : -1;
    standup[0] = -1817; standup[1] = -420; standup[2] = surf[2]; return 1;
}
static ObjectRecord *s_destroyed[8]; static int s_nDestroyed, s_grateOpened = -1, s_grateEvents;
s32 objGetDestroyedLevel(ObjectRecord *o) { for (int i = 0; i < s_nDestroyed; i++) if (s_destroyed[i] == o) return 1; return 0; }
void b3gdOnGrateOpen(s32 g) { s_grateOpened = g; s_grateEvents++; }
/* ---- hooks under test */
extern void portB3vSetup(void);
extern void portB3vTick(void);
extern s32 portB3vObjDamageAllowed(ObjectRecord *obj, s32 item);
extern void portB3vBgHit(coord3d *pos, s32 room);
extern f32 portB3vSoundDistance(coord3d *pos, PropRecord *listener, f32 d);
extern s32 portB3vForceCrouch(StandTile *t);
extern s32 portBunker3IntroCam(f32 t, f32 T, coord3d *pos, coord3d *pos2, StandTile **stan, coord3d *at);
extern Gfx *portB3vWorldFxDraw(Gfx *g);
extern f32 portB3vVisionFactor(void *chr);
extern s32 portB3vRoomDark(s32 room);
extern s32 portBunker3BunkPose(s32 pad, f32 *yaw);
extern float fabsf(float);
static const char *const kKeys[] = { "W1", "A3", "D2c", "S3K" };
s32 b3vTestKey(const char *k) { extern int strcmp(const char *, const char *); for (int i = 0; i < 4; i++) if (!strcmp(kKeys[i], k)) return i + 1; return 100 + (k[0] & 15) + (k[1] & 15) * 0; }
int main(void) {
    static ObjectRecord bolts[96], other;
    static StandTile tiles[4];
    static PadRecord pads[8];
    static bg_portal_entry pe[2][4]; static bg_portal_data_entry pd[3];
    static ChrRecord chr;
    float s = 1.854206f;
    /* map: W1 = room 1, A3 = 2, D2c = 3, S3K = 4, others somewhere >= 100 (unused) */
    for (int i = 0; i < 4; i++) { tiles[i].room = (u8)(i + 1); }
    for (int i = 0; i < 480 * 16; i += 16) { s16 x = (s16)(i / 16); s_orig[i] = (u8)(x >> 8); s_orig[i + 1] = (u8)x; s_orig[i + 12] = 200; s_orig[i + 13] = 180; s_orig[i + 14] = 160; }
    memcpy(s_live, s_orig, sizeof s_live);
    for (int i = 0; i < 480 * 16; i += 16) { u8 t = s_live[i]; s_live[i] = s_live[i + 1]; s_live[i + 1] = t; }   /* served: host order */
    g_BgRoomInfo[1].vertices = (Vtx *)s_live; g_BgRoomInfo[1].model_bin_loaded = 1; g_BgRoomInfo[1].usize_point_index_binary = sizeof s_live;
    s_rendered[1] = 1;
    fog_tables[0].Id = LEVELID_BUNKER2; fog_tables[1].Id = LEVELID_SURFACE; fog_tables[2].Id = 0;
    /* props: Bond in W1; 96 bolts at the table positions; one ordinary object */
    PropRecord *bp = &g_Props[0]; bp->type = PROP_TYPE_VIEWER; bp->stan = &tiles[0]; bp->pos.x = -1640 * s; bp->pos.y = 100 * s; bp->pos.z = 740 * s;
    s_pl.prop = bp; s_pl.crouchpos = CROUCH_STAND; s_pl.autocrouchpos = CROUCH_STAND;
    portB3vSetup();
    for (int i = 0; i < 96; i++) {
        PropRecord *p = &g_Props[10 + i]; float b[3]; b3vBoltPos(i, b);
        p->type = PROP_TYPE_OBJ; p->obj = &bolts[i]; bolts[i].prop = p; bolts[i].obj = PROP_HATCHBOLT;
        p->pos.x = (b[0] + 2.0f) * s; p->pos.y = b[1] * s; p->pos.z = b[2] * s;   /* 2 BG off: still tagged */
    }
    g_Props[200].type = PROP_TYPE_OBJ; g_Props[200].obj = &other; other.prop = &g_Props[200]; other.obj = PROP_HATCHBOLT; g_Props[200].pos.x = 99999;
    /* portals: W1 - A3 (door), A3 - D2c (fake grate portal is not in the meta: normal) */
    pe[0][0].numPoints = 1; pe[0][0].point.x = -1600; pe[0][0].point.y = 100; pe[0][0].point.z = 740;
    pe[1][0].numPoints = 1; pe[1][0].point.x = -150; pe[1][0].point.y = -156; pe[1][0].point.z = -307;
    pd[0].offset_portal = &pe[0][0]; pd[0].connectedRoom1 = 1; pd[0].connectedRoom2 = 2;
    pd[1].offset_portal = &pe[1][0]; pd[1].connectedRoom1 = 2; pd[1].connectedRoom2 = 3;
    pd[2].offset_portal = NULL; g_BgPortals = pd;
    g_ChrSlots = &chr; g_NumChrSlots = 0;
    portB3vTick();
    /* 2) */
    int rej = 0, pass = 0;
    for (int i = 0; i < 96; i++) { rej += !portB3vObjDamageAllowed(&bolts[i], ITEM_ROCKETROUND); pass += portB3vObjDamageAllowed(&bolts[i], ITEM_WATCHLASER); }
#ifndef B3GD_PREVIEW_SURFACE_ONLY
#define B3GD_PREVIEW_SURFACE_ONLY 0
#endif
    CHECK(rej == 96 && pass == 96 - 4 * B3GD_PREVIEW_SURFACE_ONLY, "96 bolts tagged: rocket rejected, watch laser passes (surface preview: not on the tower grate)");
#if B3GD_PREVIEW_SURFACE_ONLY
    {   /* v28.5 surface preview: tower grate (table grate 0, bolts 0..3) holds against everything; tag or no tag */
        int held = 0; ObjectRecord loose; PropRecord lp; float b[3];
        for (int i = 0; i < 4; i++) held += !portB3vObjDamageAllowed(&bolts[i], ITEM_WATCHLASER) && !portB3vObjDamageAllowed(&bolts[i], ITEM_AK47);
        CHECK(!strcmp(b3vGrateName(0), "S3_grate_tower") && held == 4, "preview: 4 tower grate bolts take no damage (laser, AK)");
        CHECK(portB3vObjDamageAllowed(&bolts[4], ITEM_WATCHLASER) && portB3vObjDamageAllowed(&bolts[95], ITEM_WATCHLASER), "preview: other grates still open by laser");
        memset(&loose, 0, sizeof loose); memset(&lp, 0, sizeof lp); b3vBoltPos(2, b);
        loose.prop = &lp; loose.obj = PROP_HATCHBOLT; lp.pos.x = b[0] * s; lp.pos.y = b[1] * s; lp.pos.z = b[2] * s;
        CHECK(!portB3vObjDamageAllowed(&loose, ITEM_WATCHLASER), "preview: an untagged hatchbolt at a tower bolt holds too (fail closed)");
        CHECK(portB3vObjDamageAllowed(&other, ITEM_AK47), "preview: a hatchbolt away from the table is untouched");
    }
#endif
    CHECK(portB3vObjDamageAllowed(&other, ITEM_ROCKETROUND) && portB3vObjDamageAllowed(&other, ITEM_AK47), "a hatchbolt away from the table is untouched");
    printf("glue: bolts: %d rejected (rocket), %d passed (watch laser)\n", rej, pass);
    /* grate 2 (bolts 8..11): three gone - nothing; the fourth - b3gdOnGrateOpen(2) once */
    for (int k = 0; k < 3; k++) s_destroyed[s_nDestroyed++] = &bolts[8 + k];
    portB3vTick();
    CHECK(s_grateEvents == 0, "3 of 4 bolts gone: the grate stays shut for the guards");
    s_destroyed[s_nDestroyed++] = &bolts[11];
    portB3vTick(); portB3vTick();
    CHECK(s_grateEvents == 1 && s_grateOpened == 2, "4 of 4 bolts gone: b3gdOnGrateOpen(2) exactly once");
    {   /* v28.1 bunks */
        f32 yaw = 0;
        CHECK(portBunker3BunkPose(7, &yaw) && fabsf(fabsf(yaw) - 3.14159265f) < 1e-4f && !portBunker3BunkPose(8, NULL) && !portBunker3BunkPose(3, NULL), "bunk pose: K1_bunk1 fits facing -z, mirrored / no bunk do not");
    }
    /* 5) a lamp shot: W1 L001 at (-1640, 246, 737) BG */
    coord3d hit; hit.x = -1640 * s; hit.y = 240 * s; hit.z = 737 * s;
    s_darkV[2] = 1;
    int f0 = s_freed;
    portB3vBgHit(&hit, 1);
    portB3vTick();
    CHECK(s_freed > f0, "room cache freed after the colour write");
    CHECK(s_live[208 * 16 + 12] == 200 * 38 / 256 && s_live[20 * 16 + 12] == 200 * 90 / 256 && s_live[0 * 16 + 12] == 200 * 154 / 256, "W1: fixture 0.15, core 0.35, ring 0.6");
    CHECK(s_live[2 * 16 + 12] == (200 * 154 / 256) >> 2 || s_live[2 * 16 + 12] == (200 * 90 / 256) >> 2, "stock-darkened vertex keeps >> 2");
    CHECK(s_live[1 * 16] == s_orig[1 * 16 + 1] && s_live[1 * 16 + 1] == s_orig[1 * 16], "positions untouched");
    chr.prop = bp; CHECK(portB3vVisionFactor(&chr) == 0.6f, "W1 dark on 007: vision x0.6");
    CHECK(portB3vRoomDark(1) && !portB3vRoomDark(-1), "b3hRoomDark getter: W1 dark, no room not");
    printf("glue: lamp shot: vertex 208 %d, 20 %d, 0 %d, stock-dark 2 %d; vision x%.1f\n", s_live[208 * 16 + 12], s_live[20 * 16 + 12], s_live[12], s_live[2 * 16 + 12], portB3vVisionFactor(&chr));
    /* alarm tint: red rises over the frames */
    s_alarm = 1; int r0 = s_live[100 * 16 + 12], g0 = s_live[100 * 16 + 13];
    for (int t = 0; t < 120; t++) portB3vTick();
    CHECK(s_live[100 * 16 + 13] < g0 && s_live[100 * 16 + 12] >= r0, "alarm: red tint on W1");
    printf("glue: alarm: vertex 100 (%d,%d) -> (%d,%d)\n", r0, g0, s_live[100 * 16 + 12], s_live[100 * 16 + 13]);
    s_alarm = 0; for (int t = 0; t < 200; t++) portB3vTick();
    CHECK(s_live[100 * 16 + 13] == g0, "alarm over: colours back");
    /* witness: someone else rewrites a position -> light off in that room, no write */
    s_live[3 * 16] ^= 0x7f; s_alarm = 1; int w = s_live[50 * 16 + 13];
    for (int t = 0; t < 60; t++) portB3vTick();
    CHECK(s_live[50 * 16 + 13] == w, "foreign vertices: fail closed (no colour writes)");
    s_alarm = 0;
    /* 6) acoustics via a g_Props position: guard prop in D2c (room 3) */
    PropRecord *gp = &g_Props[300]; gp->stan = &tiles[2]; gp->pos.x = -150 * s; gp->pos.y = -150 * s; gp->pos.z = -400 * s;
    f32 straight = 100.0f, d = portB3vSoundDistance(&gp->pos, bp, straight);
    coord3d loose = gp->pos;
    CHECK(d > straight && portB3vSoundDistance(&loose, bp, straight) == straight && portB3vSoundDistance(&gp->pos, gp, straight) == straight, "prop source routed; loose position / other listener stock");
    printf("glue: acoustics: shaft guard straight %.0f -> routed %.0f world\n", straight, d);
    /* crouch */
    tiles[3].mid.half = (s16)0x1231; CHECK(portB3vForceCrouch(&tiles[3]) && !portB3vForceCrouch(&tiles[0]) && !portB3vForceCrouch(NULL), "crawl tile forces the squat");
    /* intro camera */
    pads[3].pos.x = 1; pads[3].look.x = 1; pads[3].stan = &tiles[3]; pads[4].pos.x = 2; pads[4].look.z = -1; pads[4].stan = &tiles[3];
    g_CurrentSetup.pads = pads;
    coord3d pos, pos2, at; StandTile *st = NULL;
    CHECK(portBunker3IntroCam(10, 300, &pos, &pos2, &st, &at) && pos.x == 1 && pos2.x == 2 && st == &tiles[3], "intro shot 1: B3_icam0");
    CHECK(portBunker3IntroCam(200, 300, &pos, &pos2, &st, &at) && pos.x == 2 && pos2.z == -1, "intro shot 2: B3_icam0b");
    pads[4].stan = NULL; st = NULL;
    CHECK(portBunker3IntroCam(200, 300, &pos, &pos2, &st, &at) && pos.x == 2 && st == &tiles[3], "camera pad in the air: S3_start's tile");
    pads[4].stan = &tiles[3];
    {   /* the intro camera sits in S3K (room 4): Surface sky/fog, not the reloaded Bunker 2 night */
        int f0 = s_fogLoads; g_CameraMode = CAMERAMODE_INTRO; g_EnvironmentMainp = &fog_tables[0];
        portB3vTick();
        CHECK(s_fogLoads == f0 + 1 && g_EnvironmentMainp == &fog_tables[1], "intro: Surface environment for the camera room");
        g_CameraMode = CAMERAMODE_FP; portB3vTick();
        CHECK(g_EnvironmentMainp == &fog_tables[0], "first person in W1: bunker interior again");
    }
    /* world fx: camera axes identity; S3K rendered -> snow in the list; bounded */
    s_cam.m[0][0] = s_cam.m[1][1] = s_cam.m[2][2] = s_cam.m[3][3] = 1;
    { int s0 = s_sounds; for (int t = 0; t < 100; t++) { bp->pos.x += 2.2f * s; portB3vTick(); } bp->pos.x = -1640 * s;
      CHECK(s_sounds - s0 >= 4 && s_sounds - s0 <= 6, "Bond walks 220 BG: a step every 42 BG"); printf("glue: Bond steps over 220 BG: %d\n", s_sounds - s0); }
    s_rendered[4] = 1; for (int t = 0; t < 30; t++) portB3vTick();
    static Gfx gl[4096]; Gfx *e = portB3vWorldFxDraw(gl);
    CHECK(e > gl && e - gl < 4096, "world fx display list written, bounded");
    printf("glue: world fx: %d display list words, %d fog loads, %d step sounds\n", (int)(e - gl), s_fogLoads, s_sounds);
    {   /* v28.1: door openers (b3hDoorOffRest only for doors Bond opened) and live grenades (timer >= 0) */
        extern void portB3vBondUse(s32 on); extern void portB3vDoorActivated(DoorRecord *door, s32 state);
        extern s32 b3hDoorOffRest(s32 room); extern s32 b3hDanger(s32 room, f32 *pos);
        static StandTile tile; static DoorRecord dg, db; static WeaponObjRecord gr;
        PropRecord *pg = &g_Props[MAX_PROPS - 3], *pb = &g_Props[MAX_PROPS - 2], *pw = &g_Props[MAX_PROPS - 1];
        f32 dp[3] = { 0, 0, 0 };
        tile.room = 77;
        pg->type = pb->type = PROP_TYPE_DOOR; pg->door = &dg; pb->door = &db; pg->stan = pb->stan = &tile;
        dg.obj = db.obj = 1; dg.maxFrac = db.maxFrac = 1.0f;
        portB3vBondUse(0); portB3vDoorActivated(&dg, DOORSTATE_OPENING); dg.openPosition = 1.0f;   /* a guard opened it */
        CHECK(!b3hDoorOffRest(77), "door a guard opened is no trace");
        portB3vBondUse(1); portB3vDoorActivated(&db, DOORSTATE_OPENING); portB3vBondUse(0);
        CHECK(!b3hDoorOffRest(77), "Bond's door still closed: no trace");
        db.openPosition = 0.8f;
        CHECK(b3hDoorOffRest(77) && !b3hDoorOffRest(78), "door Bond opened stands open: trace in its room only");
        portB3vDoorActivated(&db, DOORSTATE_OPENING);   /* a guard re-opens it */
        CHECK(!b3hDoorOffRest(77), "last opener a guard: no trace");
        pw->type = PROP_TYPE_WEAPON; pw->weapon = &gr; pw->stan = &tile; pw->pos.x = 5; pw->pos.y = 6; pw->pos.z = 7;
        gr.type = PROPDEF_COLLECTABLE; gr.weaponnum = ITEM_GRENADE; gr.timer = -1;
        CHECK(!b3hDanger(77, dp), "unarmed grenade pickup (timer -1) is no danger");
        gr.timer = 40;
        CHECK(b3hDanger(77, dp) && dp[0] == 5 && dp[2] == 7 && !b3hDanger(78, dp), "live grenade: danger with its position");
        pg->type = pb->type = pw->type = 0;
    }
    {   /* v28.2: Bond intro swirl - ROPE_LAND 56 from the rope to S3_start, weapon hidden, spawn put back */
        extern s32 portB3vIntroHideWeapon(void); extern s32 portB3vIntroBond(void); extern void portB3vIntroBondEnd(void);
        static Model body; static StandTile spawnTile;
        coord3d keep = bp->pos; StandTile *keepSt = bp->stan;
        bp->pos.x = -1900 * s; bp->pos.y = 340 * s; bp->pos.z = 1035 * s; bp->stan = &spawnTile;
        s_pl.bodyModel = &body; s_subOff = bp->pos; s_yaw = 3.14159265f;
        CHECK(portB3vIntroHideWeapon(), "intro: anim 56 in the enum -> weapon hidden");
        CHECK(portB3vIntroBond() && s_curAnim == &s_ext56 && s_endFrame == -1 && !s_loopSet, "intro: ROPE_LAND set, plays to its last frame (no loop)");
        CHECK(fabsf(s_subOff.x / s + 1900) < 0.01f && fabsf(s_subOff.z / s - 1072.978f) < 0.01f && s_subOff.y == bp->pos.y && fabsf(s_roty) < 1e-4f,
              "intro: body starts on the rope (z 1072.98 BG = gen_b3bond start_z), facing the rock (+Z), height as stock");
        bp->pos.z = 1066 * s; bp->stan = NULL;   /* the prop follows the body during the swirl (chrUpdateAnim) */
        portB3vIntroBondEnd();
        CHECK(fabsf(bp->pos.z / s - 1035) < 0.01f && fabsf(bp->pos.x / s + 1900) < 0.01f && bp->stan == &spawnTile, "intro end (also a skip mid-descent): S3_start and its tile back");
        bp->pos.z = 1066 * s; portB3vIntroBondEnd();
        CHECK(fabsf(bp->pos.z / s - 1066) < 0.01f, "intro end twice: no second restore");
        s_curAnim = NULL; s_yaw = 0.0f; bp->pos.z = 1035 * s;
        CHECK(!portB3vIntroBond() && s_curAnim == NULL, "intro: Bond not facing the tower -> stock intro anim kept");
        portB3vIntroBondEnd(); CHECK(fabsf(bp->pos.z / s - 1035) < 0.01f, "stock intro: no restore");
        bp->pos = keep; bp->stan = keepSt; s_pl.bodyModel = NULL;
    }
    {   /* v28.2: heavy MG guard walk 59, looped, offscreen pace */
        extern s32 portB3vMoveAnimSet(ChrRecord *self, s32 speed, s32 flip); extern f32 portB3vMoveFactor(void *chr);
        static Model gm; static ChrRecord hg; hg.model = &gm; s_curAnim = NULL;
        s_liveType = B3N_HVY_TEST;
        CHECK(portB3vMoveAnimSet(&hg, 0, 0) && s_curAnim == &s_ext59 && s_loopSet, "heavy guard walk: anim 59 with the model loop set (animext has no loop flag)");
        CHECK(fabsf(portB3vMoveFactor(&hg) - 0.85f / 1.5f) < 1e-5f, "heavy walk: offscreen travel at 0.85 / 1.5 of the stock walk");
        s_curAnim = NULL;
        CHECK(!portB3vMoveAnimSet(&hg, 1, 0) && s_curAnim == NULL, "heavy guard running: stock run");
        s_liveType = 0;
        CHECK(!portB3vMoveAnimSet(&hg, 0, 0) && portB3vMoveFactor(&hg) == 1.0f, "ordinary guard: stock walk, stock pace");
        s_liveType = -1; s_curAnim = NULL;
    }
    {   /* v28.3: the W1 locker door follows the guard playing 61 / 62 and eases shut afterwards */
        static Model dm; static PropRecord dp; static ChrRecord dc; ChrRecord *keepSlots = g_ChrSlots; s32 keepN = g_NumChrSlots;
        dc.model = &dm; dc.prop = &dp; dc.actiontype = ACT_ANIM; g_ChrSlots = &dc; g_NumChrSlots = 1;
        s_doorSets = 0; s_curAnim = &s_ext61; s_frame = 10; portB3vTick();
        CHECK(s_doorSets == 0, "locker door: shut before the grip (no vertex work)");
        s_frame = 41; portB3vTick();
        CHECK(fabsf(s_doorRad - 47.5f * 3.14159265f / 180.0f) < 1e-4f, "locker door: LOCKER_OPEN f41 -> the getter's 47.5 deg (rad to the rotor)");
        s_curAnim = &s_ext62; s_frame = 3; portB3vTick();
        CHECK(fabsf(s_doorRad - 95.0f * 3.14159265f / 180.0f) < 1e-4f, "locker door: RUMMAGE -> 95 deg");
        s_curAnim = NULL; for (int t = 0; t < 120; t++) portB3vTick();
        CHECK(s_doorRad == 0.0f, "locker door: nobody at it -> shut within 2 s");
        dc.actiontype = ACT_DEAD; s_curAnim = &s_ext62; s_doorSets = 0; portB3vTick();
        CHECK(s_doorSets == 0, "locker door: a dead guard's frozen RUMMAGE does not hold it open");
        s_doorRotor = -1; dc.actiontype = ACT_ANIM; portB3vTick();
        CHECK(s_doorSets == 0, "locker door: no door rotor in the level -> nothing");
        s_doorRotor = 5; s_curAnim = NULL; g_ChrSlots = keepSlots; g_NumChrSlots = keepN;
    }
    {   /* v28.4 NPC v8.4 seams (port_b3v28_v84.c) */
        extern s32 portB3vMoveAnimSet(ChrRecord *self, s32 speed, s32 flip); extern f32 portB3vMoveFactor(void *chr);
        extern void portB3vOnChrHit(ChrRecord *self, s32 hitpart); extern void portB3vBondShot(const coord3d *gun, const coord3d *end, PropRecord *const *hit, s32 nhit);
        extern void b3hHeadTurn(s32 chrnum, s32 sign); extern s32 b3hNearMiss(s32 chrnum); extern void b3hAnimCue(s32 chrnum, s32 anim, s32 cue);
        extern void b3hFlashlight(s32 chrnum, const f32 *target, s32 ticks); extern void b3hFlashlightOff(s32 chrnum); extern s32 b3hShaftNoise(s32 room, f32 *pos);
        static Model gm; static PropRecord gp2, gun2; static ChrRecord g2[1]; ChrRecord *keepSlots = g_ChrSlots; s32 keepN = g_NumChrSlots;
        const f32 s = 1.854206f;
        g2[0].model = &gm; g2[0].prop = &gp2; g2[0].chrnum = 42; g2[0].actiontype = ACT_STAND; gm.scale = 0.1f;
        gp2.pos.x = -1600 * s; gp2.pos.y = 93 * s; gp2.pos.z = 900 * s; g2[0].ground = 93 * s;
        g_ChrSlots = g2; g_NumChrSlots = 1;
        /* 71 LIMP: every pace, mirrored by the hurt leg, loop, offscreen 12.3 / 47 */
        s_moveId = 71; s_moveFlip = 1; s_curAnim = NULL; s_liveType = 0;
        CHECK(portB3vMoveAnimSet(&g2[0], 1, 0) && s_curAnim == &s_ext71 && s_flip == 1 && s_loopSet, "71: a left-leg hit runs as LIMP, mirrored, looped");
        CHECK(fabsf(portB3vMoveFactor(&g2[0]) - 12.3f / 47.0f) < 1e-5f, "71: offscreen pace 0.26");
        s_flip = -1; CHECK(portB3vMoveAnimSet(&g2[0], 0, 0) && s_flip == -1, "71: already limping: the cycle is kept (no restart)");
        s_moveId = 74; s_curAnim = NULL; CHECK(!portB3vMoveAnimSet(&g2[0], 0, 0), "move anim: an id Main does not know -> stock (fail closed)");
        s_moveId = -1; s_curAnim = NULL;
        /* hit part -> NPC */
        portB3vOnChrHit(&g2[0], 5); CHECK(s_hits[0] == 1 && s_hits[1] == 5, "hit part reaches b3gdOnChrHit");
        /* 74 near miss: once, only the chr that was not hit */
        {
            coord3d gpos, end; PropRecord *none[1];
            gpos.x = -1600 * s; gpos.y = 150 * s; gpos.z = 600 * s; end.x = -1590 * s; end.y = 150 * s; end.z = 1200 * s;
            portB3vBondShot(&gpos, &end, none, 0);
            CHECK(b3hNearMiss(42) && !b3hNearMiss(42), "74: a shot 10 BG beside him: near miss once");
            PropRecord *hit[1] = { &gp2 }; portB3vBondShot(&gpos, &end, hit, 1);
            CHECK(!b3hNearMiss(42), "74: he was hit: no near miss");
            end.x = -1500 * s; portB3vBondShot(&gpos, &end, none, 0);
            CHECK(!b3hNearMiss(42), "74: 50 BG off at his distance: no");
            portB3vBondShot(&gpos, &end, none, 0); portB3vBondShot(&gpos, &gpos, none, 0);
            end.x = -1595 * s; portB3vBondShot(&gpos, &end, none, 0); portB3vTick(); portB3vTick(); portB3vTick();
            CHECK(!b3hNearMiss(42), "74: older than 2 ticks: gone");
            (void)gun2;
        }
        /* 75 HEAD_TURN: flipped (left), the engine did not turn him: Main pulls the facing to -90 at the end */
        s_subRotY = 0.5f; b3hHeadTurn(42, -1);
        g2[0].actiontype = ACT_ANIM; s_curAnim = &s_ext75; s_frame = 30; portB3vTick();
        CHECK(fabsf(s_subRotY - 0.5f) < 1e-5f, "75: mid-anim: facing untouched");
        s_frame = 71; portB3vTick();
        CHECK(fabsf(s_subRotY - (0.5f - 1.5707963f + 6.2831853f)) < 1e-4f, "75: left: facing start - 90 (wrapped 0..2pi)");
        s_subRotY = 1.0f; b3hHeadTurn(42, 1); s_frame = 10; portB3vTick(); s_subRotY = 1.0f + 1.5707963f; s_frame = 71; portB3vTick();
        CHECK(fabsf(s_subRotY - (1.0f + 1.5707963f)) < 1e-4f, "75: right, engine root yaw turned +90: no extra turn");
        s_subRotY = 0.0f; b3hHeadTurn(42, 1); s_curAnim = NULL; for (int t = 0; t < 6; t++) portB3vTick();
        s_curAnim = &s_ext75; s_frame = 71; portB3vTick();
        CHECK(s_subRotY == 0.0f, "75: the anim never started (3 ticks): forgotten, no turn later");
        /* 73 reload cues: one sound each */
        { int s0 = s_sounds; s_curAnim = &s_ext73; b3hAnimCue(42, 73, 0); b3hAnimCue(42, 73, 1); b3hAnimCue(42, 73, 2); b3hAnimCue(42, 73, 3); b3hAnimCue(42, 74, 0); b3hAnimCue(7, 73, 0);
          CHECK(s_sounds - s0 == 3, "73: mag out / in / slap: 3 stock sounds at the chr; not for other anims / chrs"); }
        /* 70 torch cone: drawn only while he plays FLASHLIGHT_UP */
        {
            static Gfx a[4096], b[4096]; f32 tgt[3] = { -1600 * s, 300 * s, 900 * s };
            s_eye.x = -1640 * s; s_eye.y = 150 * s; s_eye.z = 700 * s; s_rendered[4] = 0;
            s_curAnim = NULL; Gfx *ea = portB3vWorldFxDraw(a);
            b3hFlashlight(42, tgt, 100); s_curAnim = &s_ext70; s_frame = 20; Gfx *eb = portB3vWorldFxDraw(b);
            CHECK(eb - b > ea - a && eb - b < 4096, "70: torch cone + lens glow added to the world fx list");
            s_curAnim = &s_ext71; Gfx *ec = portB3vWorldFxDraw(b);
            CHECK(ec - b == ea - a, "70: lamp request without FLASHLIGHT_UP (stock lamp pose): no cone");
            s_curAnim = &s_ext70; b3hFlashlightOff(42); ec = portB3vWorldFxDraw(b);
            CHECK(ec - b == ea - a, "70: b3hFlashlightOff: cone gone");
            b3hFlashlight(42, tgt, 2); portB3vTick(); portB3vTick(); portB3vTick(); ec = portB3vWorldFxDraw(b);
            CHECK(ec - b == ea - a, "70: the cone times out with its ticks");
        }
        /* 69 shaft noise: Bond not in a shaft: nothing */
        { f32 np[3]; CHECK(!b3hShaftNoise(1, np), "69: Bond on the floor (no shaft / crawl tile): no shaft noise"); }
        g2[0].actiontype = ACT_STAND; s_curAnim = NULL; s_frame = 0; s_subRotY = 0.0f;
        g_ChrSlots = keepSlots; g_NumChrSlots = keepN;
    }
    {   /* v28.5 W1 locker move exception (option a): chr.c sub_GAME_7F01F614 asks portB3vLockerMove first */
        extern s32 portB3vLockerMove(ChrRecord *c, StandTile *stan, coord3d **src, coord3d *dst, StandTile **ret);
        extern void portB3vLockerMoveDone(ChrRecord *c, s32 moved); extern s32 portB3vLockerTagged(void);
        static Model lm[2]; static PropRecord lp[2]; static ChrRecord lc[2]; static StandTile lt[2];
        ChrRecord *keepSlots = g_ChrSlots; s32 keepN = g_NumChrSlots;
        const f32 s = 1.854206f;
        coord3d a, b, *ps; StandTile *rt;
        s32 w1 = b3vRoomOfKey("W1"), r, ok = 1;
#define LKP(c, X_, Z_) ((c).x = (X_) * s, (c).y = 93 * s, (c).z = (Z_) * s)
        lt[0].room = (u8)w1; lt[1].room = (u8)(w1 + 1);
        for (int i = 0; i < 2; i++) { lc[i].model = &lm[i]; lc[i].prop = &lp[i]; lc[i].chrnum = 7 + i; lc[i].actiontype = ACT_ANIM; lp[i].stan = &lt[0]; }
        g_ChrSlots = lc; g_NumChrSlots = 2;
        s_curAnim = &s_ext61;
        LKP(a, -1566.0f, 831.8f); LKP(b, -1560.4f, 834.1f); ps = &a; rt = NULL;
        r = portB3vLockerMove(&lc[0], &lt[0], &ps, &b, &rt);
        CHECK(r == 1 && rt == &lt[0] && portB3vLockerTagged() == 7, "locker: 61 at the anchor (legal): tagged, the move is taken, stan = his legal tile");
        LKP(a, -1536.1f, 844.0f); LKP(b, -1527.7f, 838.7f); ps = &a;
        CHECK(portB3vLockerMove(&lc[0], &lt[0], &ps, &b, &rt) == 1 && fabsf(b.x / s + 1527.7f) < 1e-3f, "locker: 61 into the blocked floor (inside the corridor): taken unchanged");
        LKP(a, -1536.1f, 844.0f); LKP(b, -1530.1f, 839.0f); ps = &a;
        CHECK(portB3vLockerMove(&lc[1], &lt[0], &ps, &b, &rt) == 0, "locker: a second chr playing 61 on the same spot: stock test (blocked as before)");
        lc[1].actiontype = ACT_GOPOS; s_curAnim = NULL; LKP(a, -1545.0f, 839.0f); LKP(b, -1540.0f, 839.0f); ps = &a;
        CHECK(portB3vLockerMove(&lc[1], &lt[0], &ps, &b, &rt) == 0, "locker: another chr walking into the corridor: stock test");
        s_curAnim = &s_ext62; LKP(a, -1527.8f, 838.7f); b = a; ps = &a;
        CHECK(portB3vLockerMove(&lc[0], &lt[0], &ps, &b, &rt) == 1, "locker: 62 at (-1527.8, 838.7): taken");
        LKP(a, -1527.8f, 838.7f); LKP(b, -1522.0f, 838.7f); ps = &a;
        r = portB3vLockerMove(&lc[0], &lt[0], &ps, &b, &rt);
        CHECK(r == 2 && ps != &a && fabsf(ps->x / s + 1566.0f) < 1e-3f && fabsf(ps->z / s - 831.8f) < 1e-3f && rt == &lt[0], "locker: toward the wall (out of the corridor): stock test from his legal spot");
        for (int i = 0; i < B3V_LK_HELD_MAX; i++) { ps = &a; LKP(b, -1522.0f, 838.7f); if (portB3vLockerMove(&lc[0], &lt[0], &ps, &b, &rt) != 2) ok = 0; portB3vLockerMoveDone(&lc[0], 0); }
        ps = &a; LKP(b, -1522.0f, 838.7f);
        r = portB3vLockerMove(&lc[0], &lt[0], &ps, &b, &rt);
        CHECK(ok && r == 1 && b.x / s < -1527.8f && b3vLockerCorridor(b.x / s, b.z / s), "locker: held 20 times: slides back toward the legal spot, still in the corridor");
        lc[0].actiontype = ACT_GOPOS; s_curAnim = NULL; LKP(a, -1540.0f, 840.0f); LKP(b, -1546.0f, 839.0f); ps = &a;
        CHECK(portB3vLockerMove(&lc[0], &lt[0], &ps, &b, &rt) == 1, "locker: the way out after 62 (walk, inside the corridor): taken");
        LKP(a, -1569.0f, 835.0f); LKP(b, -1573.0f, 835.0f); ps = &a;
        CHECK(portB3vLockerMove(&lc[0], &lt[0], &ps, &b, &rt) == 2, "locker: the step out of the corridor: stock test from the legal spot");
        portB3vLockerMoveDone(&lc[0], 1);
        LKP(a, -1573.0f, 835.0f); LKP(b, -1578.0f, 835.0f); ps = &a;
        CHECK(portB3vLockerMove(&lc[0], &lt[0], &ps, &b, &rt) == 0 && portB3vLockerTagged() == -1 && ps == &a, "locker: out of the corridor: untagged, stock");
        lc[0].actiontype = ACT_ANIM; s_curAnim = &s_ext61; LKP(a, -1560.0f, 834.0f); LKP(b, -1555.0f, 836.0f); ps = &a;
        CHECK(portB3vLockerMove(&lc[0], &lt[1], &ps, &b, &rt) == 0 && portB3vLockerTagged() == -1, "locker: 61 outside W1: stock");
        CHECK(portB3vLockerMove(&lc[0], &lt[0], &ps, &b, &rt) == 1 && portB3vLockerTagged() == 7, "locker: tagged again for the next round");
        lc[0].actiontype = ACT_DEAD; lc[1].actiontype = ACT_ANIM; LKP(a, -1560.0f, 834.0f); LKP(b, -1555.0f, 836.0f); ps = &a;
        CHECK(portB3vLockerMove(&lc[1], &lt[0], &ps, &b, &rt) == 1 && portB3vLockerTagged() == 8, "locker: the tagged guard is dead: the next locker guard gets it");
        lc[1].actiontype = ACT_ANIM; s_curAnim = &s_ext59; LKP(a, -1560.0f, 834.0f); LKP(b, -1530.0f, 838.0f); ps = &a;
        { ChrRecord x = lc[1]; x.chrnum = 9; CHECK(portB3vLockerMove(&x, &lt[0], &ps, &b, &rt) == 0, "locker: any other anim of any other chr: stock"); }
        printf("glue: W1 locker exception: tag on 61/62 in the corridor x %.1f..%.1f z %.1f..%.1f, way out from the legal spot, slide back after %d holds\n",
               B3V_LK_X0, B3V_LK_X1, B3V_LK_Z0, B3V_LK_Z1, B3V_LK_HELD_MAX);
        s_curAnim = NULL; g_ChrSlots = keepSlots; g_NumChrSlots = keepN;
        portB3vSetup();
        CHECK(portB3vLockerTagged() == -1, "locker: level setup clears the tag");
#undef LKP
    }
    {   /* v28.5.1: the CCTV hook (propobj.c) - own storey only, blind during the intro, other cameras stock */
        static ObjectRecord camObj; static PropRecord camProp, pl;
        camProp.obj = &camObj; camObj.pad = 10005; pl.pos.x = -1900 * s; pl.pos.z = 1035 * s;
        enum CAMERAMODE keep = g_CameraMode; g_CameraMode = CAMERAMODE_FP;
        pl.pos.y = (347.0f + B3V_BOND_EYE_BG) * s;   /* S3_start on the surface, above the W1 camera */
        CHECK(portB3vCctvSees(&camProp, &pl, 1) == 0, "cctv: Bond on the surface: the W1 camera below does not see him");
        pl.pos.y = (93.0f + B3V_BOND_EYE_BG) * s;
        CHECK(portB3vCctvSees(&camProp, &pl, 1) == 1 && portB3vCctvSees(&camProp, &pl, 0) == 0, "cctv: Bond in W1: the stock verdict holds");
        g_CameraMode = CAMERAMODE_INTRO;
        CHECK(portB3vCctvSees(&camProp, &pl, 1) == 0, "cctv: intro camera: blind");
        g_CameraMode = CAMERAMODE_SWIRL;
        CHECK(portB3vCctvSees(&camProp, &pl, 1) == 0, "cctv: intro swirl: blind");
        g_CameraMode = CAMERAMODE_FP; camObj.pad = 3; pl.pos.y = 426.0f * s;
        CHECK(portB3vCctvSees(&camProp, &pl, 1) == 1 && portB3vCctvSees(&camProp, &pl, 0) == 0, "cctv: not a Bunker 3 camera: stock");
        g_CameraMode = keep;
        printf("glue: CCTV hook: own storey only (W1 camera vs Bond on S3_start), blind in the intro / swirl, other cameras stock\n");
    }
    printf("glue: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
