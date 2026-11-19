/* b3check engine glue harness: port_b3check.c + core + sys against a fake engine (real types from the
 * headers). Mode "off": no flag -> every hook inert, no output folder. Mode "on": --b3check drives the
 * whole run on a 4-room fake level and must report exactly the planted faults:
 *   S3K  hub S3_start, a guard inside a wall, a second guard inside the first, alarm during the intro
 *   W1   Bond cannot walk (the fake engine holds him) -> walk_stuck
 *   K1   no waypoint, the probe point has no floor   -> teleport_refused
 *   G5   the waypoint's tile belongs to another room -> bond_wrong_room
 *   plus one guard record that never spawned, one blank screenshot. */
#include <stdio.h>
#include <stdlib.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/chr.h"
#include "game/player.h"
#include "game/bondview.h"
#include "port_b3check.h"
extern void *memset(void *, int, size_t);
extern int strcmp(const char *, const char *);
extern float sinf(float), cosf(float);
static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { fails++; printf("FAIL: %s (line %d)\n", m, __LINE__); } } while (0)

/* ---- fake engine state */
static struct player s_pl; struct player *g_CurrentPlayer = &s_pl;
static PropRecord s_bondProp;
enum CAMERAMODE g_CameraMode = CAMERAMODE_INTRO;
stagesetup g_CurrentSetup;
ChrRecord *g_ChrSlots; s32 g_NumChrSlots;
s32 g_PortGotoActive, g_PortGotoStickX, g_PortGotoStickY;
s32 g_GlobalTimer;
static StandTile s_tiles[150];
static PadRecord s_pads[8];
static ChrRecord s_chrs[2];
static PropRecord s_chrProps[2];
static char s_fakeModel[64];
static struct { GuardRecord g[3]; PropDefHeaderRecord end; } s_defs;
static s32 s_alarm, s_stage, s_live, s_cheatInv, s_invisCalls;
static char s_root[512];

f32 get_room_data_float2(void) { return 2.0f; }   /* live = BG * 2 */
s32 getPlayerCount(void) { return 1; }
bool chrAdjustPosForSpawn(coord3d *pos, StandTile **stan, f32 facing, bool on) { (void)pos; (void)facing; (void)on; return *stan != NULL; }
bool chrIsNotDeadOrShot(ChrRecord *c) { return c->model != NULL; }
void cheatButtonHandleCheatsTurnedOn(s32 id) { if (id == CHEAT_INVINCIBILITY) s_cheatInv++; }
void bondviewSetVisibleToGuardsFlag(s32 f) { if (!f) s_invisCalls++; }
const char *portRootPath(const char *name) { static char p[1200]; snprintf(p, sizeof(p), "%s%s", s_root, name); return p; }
const char *portBuildString(void) { return "test-build"; }
s32 portBunker3GameAlarm(void) { return s_alarm; }
bool alarmIsActive(void) { return 0; }
s32 lvlGetCurrentStageToLoad(void) { return s_stage; }
int portBunker3Active(void) { return s_live; }
s32 portBunker3Live(void) { return s_live; }
s32 portBunker3SetupLive(void) { return s_live; }
s32 portBunker3SkipGuardRec(const void *rec) { (void)rec; return 0; }
s32 portBunker3WaypointPad(s32 n) { return n; }
s32 sizepropdef(PropDefHeaderRecord *h) { return h->type == PROPDEF_GUARD ? (s32)(sizeof(GuardRecord) / 4) : 1; }
StandTile *stanFindTileBelowPos(coord3d *pos, u8 *rooms, f32 *y) {
    if (rooms[0] == 19 || rooms[0] == 0xff) return NULL;   /* K1: no floor */
    if (y) *y = pos->y;
    return &s_tiles[rooms[0]];
}
s32 stanTestVolume(StandTile **t, f32 x, f32 z, f32 r, s32 cd, f32 a, f32 b) {
    (void)t; (void)z; (void)r; (void)cd; (void)a; (void)b;
    return (x > 2 * -1610.0f - 1 && x < 2 * -1610.0f + 1) ? 1 : -1;   /* guard 0 stands in the wall */
}
/* ---- fake generated tables (port_bunker3.c views), BG units */
static const char *kKeys[4] = { "W1", "S3K", "K1", "G5" };
static const char *kNames[4] = { "West Guard Post", "Snow Basin", "Barracks", "Computer Room" };
static const s32 kRooms[4] = { 1, 65, 19, 46 };
static const f32 kOrg[4][3] = { { -1640, 93, 740 }, { -1910, 340, 850 }, { -1560, -420, 650 }, { -850, -840, 2050 } };
static const struct { f32 p[3]; s32 room, role, nb0, nnb; const char *name; } kWp[5] = {
    { { -1900, 340, 840 }, 65, 3, 0, 1, "S3_start" }, { { -1960, 340, 840 }, 65, 2, 1, 1, NULL },
    { { -1640, 93, 740 }, 1, 3, 2, 1, "W1_hub" }, { { -1600, 93, 740 }, 1, 2, 3, 1, NULL },
    { { -850, -840, 2050 }, 46, 3, 4, 0, "G5_hub" } };
static const s32 kNb[4] = { 1, 0, 3, 2 };
s32 portBunker3CheckRoomCount(void) { return 4; }
s32 portBunker3CheckRoom(s32 i, const char **key, const char **name, s32 *bgroom, f32 org[3], f32 probe[3]) {
    if (i < 0 || i >= 4) return 0;
    if (key) *key = kKeys[i];
    if (name) *name = kNames[i];
    if (bgroom) *bgroom = kRooms[i];
    for (int k = 0; k < 3; k++) { if (org) org[k] = kOrg[i][k]; if (probe) probe[k] = kOrg[i][k]; }
    return 1;
}
s32 portBunker3CheckWaypointCount(void) { return 5; }
s32 portBunker3CheckWaypoint(s32 n, f32 p[3], s32 *room, s32 *role, s32 *nb0, s32 *nnb) {
    if (n < 0 || n >= 5) return 0;
    for (int k = 0; k < 3; k++) p[k] = kWp[n].p[k];
    *room = kWp[n].room; *role = kWp[n].role; *nb0 = kWp[n].nb0; *nnb = kWp[n].nnb;
    return 1;
}
s32 portBunker3CheckWayNb(s32 k) { return k >= 0 && k < 4 ? kNb[k] : -1; }
const char *portBunker3CheckWaypointName(s32 n) { return n >= 0 && n < 5 ? kWp[n].name : NULL; }
const char *portBunker3CheckPadName(s32 pad) { return pad == 7 ? "K1_guard_missing" : pad >= 0 && pad < 5 ? kWp[pad].name : NULL; }
s32 portBunker3CheckPadIsSit(s32 pad) { (void)pad; return 0; }

static void setupLevel(void)
{
    for (int i = 0; i < 150; i++) s_tiles[i].room = (u8)i;
    for (int n = 0; n < 5; n++) {
        s_pads[n].pos.x = kWp[n].p[0] * 2; s_pads[n].pos.y = kWp[n].p[1] * 2; s_pads[n].pos.z = kWp[n].p[2] * 2;
        s_pads[n].stan = &s_tiles[n == 4 ? 47 : kWp[n].room];   /* G5's pad tile is in room 47 */
    }
    g_CurrentSetup.pads = s_pads;
    /* guards: 0 in the S3K wall, 1 inside 0, record 2 never spawned */
    for (int i = 0; i < 2; i++) {
        s_chrs[i].chrnum = (s16)(10 + i); s_chrs[i].model = (Model *)s_fakeModel; s_chrs[i].prop = &s_chrProps[i];
        s_chrProps[i].pos.x = (-1610.0f + i * 4.0f) * 2; s_chrProps[i].pos.y = 340 * 2; s_chrProps[i].pos.z = 860 * 2;
        s_chrProps[i].stan = &s_tiles[65];
    }
    g_ChrSlots = s_chrs; g_NumChrSlots = 2;
    for (int i = 0; i < 3; i++) {
        s_defs.g[i].type = PROPDEF_GUARD; s_defs.g[i].chrnum = (u16)(10 + i); s_defs.g[i].PadID = (u16)(i == 2 ? 7 : i);
        s_defs.g[i].Data = i < 2 ? &s_chrs[i] : NULL;
    }
    s_defs.end.type = PROPDEF_END;
    g_CurrentSetup.propDefs = (PropDefHeaderRecord *)&s_defs;
    s_bondProp.stan = &s_tiles[65];
    s_pl.prop = &s_bondProp;
}

/* fake engine step: turn by the stick, walk forward along vv_theta (W1 holds Bond: stuck) */
static void engineStep(void)
{
    if (!g_PortGotoActive) return;
    s_pl.vv_theta += g_PortGotoStickX * 0.5f;
    if (g_PortGotoStickY > 0 && s_bondProp.stan && s_bondProp.stan->room != 1) {
        f32 r = s_pl.vv_theta * 6.2831855f / 360.0f;
        s_bondProp.pos.x += -sinf(r) * 3.0f * 2; s_bondProp.pos.z += cosf(r) * 3.0f * 2;
    }
}
static int s_shots, s_blankDone;
static void renderStep(void)
{
    s32 maxW = 0, seq = 0;
    const char *p = portB3CheckShotPending(&maxW, &seq);
    if (!p) return;
    FILE *f = fopen(p, "wb");
    if (f) { fputs("png", f); fclose(f); }
    s_shots++;
    portB3CheckShotDone(seq, f != NULL, (s_shots == 6 && !s_blankDone) ? (s_blankDone = 1) : 0, 8, 8);
}

int main(int argc, char **argv)
{
    int on = argc > 2 && (!strcmp(argv[1], "on") || !strcmp(argv[1], "crash"));
    snprintf(s_root, sizeof(s_root), "%s/", argc > 2 ? argv[2] : "/tmp");
    setupLevel();
    if (!on) {
        char *av[] = { "ProjectMidas.exe", "--rom-file=x.z64", NULL };
        unsetenv("GE_B3CHECK");
        portB3CheckInit(2, av);
        CHECK(!portB3CheckEnabled() && portB3CheckQuitCode() < 0 && !portB3CheckMuted(), "off: inert");
        s_stage = LEVELID_BUNKER2; s_live = 1; g_CameraMode = CAMERAMODE_FP;
        f32 x0 = s_bondProp.pos.x, th0 = s_pl.vv_theta;
        for (int t = 0; t < 5000; t++) { portB3CheckTick(); renderStep(); }
        CHECK(s_shots == 0 && portB3CheckShotPending(NULL, NULL) == NULL, "off: no shots");
        CHECK(s_bondProp.pos.x == x0 && s_pl.vv_theta == th0 && !g_PortGotoActive && !s_cheatInv && !s_invisCalls, "off: Bond, input, cheats untouched");
        CHECK(portB3CheckQuitCode() < 0, "off: never quits");
        portB3CheckOnCrash(5, "test");   /* no-op */
        printf("b3check glue off: %d checks, %d failed\n", checks, fails);
        return fails ? 1 : 0;
    }
    if (!strcmp(argv[1], "crash")) {   /* a crash mid-route leaves a summary saying so, with the stop */
        char *av[] = { "ProjectMidas.exe", "--b3check=agent", NULL };
        portB3CheckInit(2, av);
        portB3CheckLaunched();
        s_stage = LEVELID_BUNKER2; s_live = 1; g_CameraMode = CAMERAMODE_FP;
        for (int t = 0; t < 400; t++) { portB3CheckTick(); engineStep(); renderStep(); }
        portB3CheckOnCrash(0xc0000005ul, "exception");
        portB3CheckOnCrash(1, "again");   /* only the first one counts */
        CHECK(portB3CheckQuitCode() < 0, "crash: no quit request (the crash handler ends the process)");
        printf("b3check glue crash: %d checks, %d failed\n", checks, fails);
        return fails ? 1 : 0;
    }
    {
        char *av[] = { "ProjectMidas.exe", "--b3check", "--b3check-views=2", "--b3check-timeout=600", NULL };
        unsetenv("GE_WINDOW");
        portB3CheckInit(4, av);
    }
    CHECK(portB3CheckEnabled() && portB3CheckDiffRow() == 3 && portB3CheckMuted(), "on: 007, muted");
    CHECK(getenv("GE_NOINISAVE") && getenv("GE_WINDOW") && !strcmp(getenv("GE_WINDOW"), "1280x720"), "on: harness env (window, no ini save)");
    portB3CheckLaunched();
    int t, introAt = -1;
    for (t = 0; t < 40000 && portB3CheckQuitCode() < 0; t++) {
        if (t == 100) { s_stage = LEVELID_BUNKER2; s_live = 1; }
        if (t == 160) s_alarm = 1;   /* alarm during the intro */
        if (t == 200) s_alarm = 0;
        if (t == 700) { g_CameraMode = CAMERAMODE_FP; introAt = t; }
        portB3CheckTick();
        engineStep();
        renderStep();
    }
    printf("run: %d ticks, intro handed over at %d, %d shots\n", t, introAt, s_shots);
    CHECK(portB3CheckQuitCode() == 2, "on: finished with issues -> exit code 2");
    CHECK(s_cheatInv == 1 && s_invisCalls > 100, "on: invincible + invisible after the intro");
    CHECK(!g_PortGotoActive, "on: stick released at the end");
    /* 1 + 2 intro shots (t 240, 480 of the intro phase... every 4 s) + 3 stops x 2 views (K1 refused still shoots) */
    CHECK(s_shots >= 2 * 4, "on: shots for every stop");
    printf("b3check glue on: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
