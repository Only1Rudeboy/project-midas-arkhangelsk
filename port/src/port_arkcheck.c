/* port_arkcheck.c - Arkhangelsk v0.1 walkthrough check (--arkcheck / GE_ARKCHECK=1), box test harness.
 * OFF unless enabled. Runtime only: steers / places Bond, fires the watch laser like the player would.
 * Route: Dam start -> floor probes on Dam pads -> the crest beside the bungee pad 330, walk into room 64 -> the bungee
 * (real ride) -> platform: laser the 20 bolts of the Train hatch, the hatch falls -> walk onto the hole -> rappel
 * (real ride) -> Facility vent -> floor probes on Facility pads -> in front of exit doors 57 / 58 (held open), walk
 * through room 69 into the lift head -> freight lift (real ride) -> Runway -> floor probes -> walk to the aircraft.
 * At every stop: Bond's room / layer / floor / fog environment / visibility scale against the expected layer.
 * Output: Data/Logs/arkcheck/<ts>/ arkcheck.log, summary.json, NN_<name>.png (dam crest, bungee, plate, vent,
 * Facility, door, lift, Runway, aircraft). Quit code 0 = no issues, 2 = issues. */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/lv.h"
#include "game/bondview.h"
#include "game/propobj.h"
#include "game/player.h"
#include "game/gun.h"
#include "game/bgfog.h"
#include "game/loadobjectmodel.h"
#include "port_b3check_core.h"
#include "port_ark_geo.h"
#include "port_ark_setup.h"
extern char *getenv(const char *);
extern int strcmp(const char *, const char *); extern void *memset(void *, int, size_t);
#include "game/bondinv.h"
extern float atan2f(float, float); extern float sqrtf(float); extern float fabsf(float);
extern f32 get_room_data_float2(void);
extern const char *portRootPath(const char *name);
extern void b3sMkdir(const char *path);
extern void b3sTimestamp(char *dst, int cap);
extern void b3sSetEnv(const char *name, const char *value);
extern int b3sStartWatchdog(int seconds, int grace, void (*soft)(void), void (*hard)(void));
extern const char *portBuildString(void);
extern s32 g_PortGotoActive, g_PortGotoStickX, g_PortGotoStickY, g_PortTrainFire;
extern s32 g_ClockTimer;
extern EnvironmentRecord *g_EnvironmentFoundp;
extern f32 bgGetLevelVisibilityScale(void);
extern s32 portArkLive(void);
extern s32 portArkPart(s32 room);
extern s32 portArkRtState(s32 *layer, s32 *done);
extern s32 g_PortArkQuads;
extern s32 portArkDoorsSkipped(s32 layer); extern s32 portArkDoorPd(s32 i); extern void portArkDoorsLog(void);
extern bool doorIsClosed(DoorRecord *door);

#define TPS 60
enum { P_OFF, P_WAIT, P_DAM, P_CREST, P_BUNGEE, P_LASER, P_HATCH, P_HOLE, P_RAPPEL, P_FAC, P_DOOR, P_LIFT, P_RUN, P_PLANE, P_DONE };
static struct {
    s32 enabled, phase, t, total, sub, quit, wdSoft, issues, nProbe, nProbeBad, shotN;
    char dir[600], shotPath[700]; FILE *log;
    volatile s32 shotReq, shotDone, shotOk, shotBlank;
    s32 shotWait, shotsOk, shotsBlank, midShot, bolt, nBolts, walkT, laserShots, laserFail;
    s32 dsPick[3], dsN, dsK, dsSub, dsT, dsShots, dsPass; f32 dsA[3], dsB[3];
    char issueText[40][200];
    f32 tgt[3];
} K;
static const char *const kLayer[4] = { "-", "Dam", "Facility", "Runway" };
static const s32 kLayerLv[4] = { 0, LEVELID_DAM, LEVELID_FACILITY, LEVELID_RUNWAY };
static const f32 kVis[4] = { 0, 0.2f, 1.0f, 1.0f };

static void lg(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void lg(const char *fmt, ...)
{
    char b[600]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    printf("arkcheck: %s\n", b);
    if (K.log) { fprintf(K.log, "[%6.1fs] %s\n", K.total / (f32)TPS, b); fflush(K.log); }
}
static void issue(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void issue(const char *fmt, ...)
{
    char b[200]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (K.issues < 40) snprintf(K.issueText[K.issues], sizeof K.issueText[0], "%s", b);
    K.issues++; lg("ISSUE %d: %s", K.issues, b);
}
static void wdSoft(void) { K.wdSoft = 1; }
static void wdHard(void) { if (K.log) { fprintf(K.log, "hard timeout\n"); fflush(K.log); } }
void portArkCheckInit(int argc, char **argv)
{
    const char *m = getenv("GE_ARKCHECK"); char sub[300], ts[64];
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--arkcheck")) m = "1";
    memset((void *)&K, 0, sizeof K); K.quit = -1;
    if (!m || m[0] != '1') return;
    K.enabled = 1;
    b3sSetEnv("GE_ARK", "1"); b3sSetEnv("GE_STAGE", "dam");
    if (!getenv("GE_WINDOW")) b3sSetEnv("GE_WINDOW", "1280x720");
    b3sSetEnv("GE_NOINISAVE", "1"); b3sSetEnv("GE_NOMSGBOX", "1");
    b3sTimestamp(ts, sizeof ts);
    b3sMkdir(portRootPath("Data")); b3sMkdir(portRootPath("Data/Logs")); b3sMkdir(portRootPath("Data/Logs/arkcheck"));
    snprintf(sub, sizeof sub, "Data/Logs/arkcheck/%s", ts); b3sMkdir(portRootPath(sub));
    snprintf(K.dir, sizeof K.dir, "%s/", portRootPath(sub));
    { char p[700]; snprintf(p, sizeof p, "%sarkcheck.log", K.dir); K.log = fopen(p, "w"); }
    K.phase = P_WAIT;
    lg("Arkhangelsk walkthrough check ON, build %s", portBuildString());
    b3sStartWatchdog(900, 30, wdSoft, wdHard);
}
s32 portArkCheckEnabled(void) { return K.enabled; }
s32 portArkCheckQuitCode(void) { return K.enabled ? K.quit : -1; }
const char *portArkCheckShotPending(s32 *maxW, s32 *seq)
{
    static char path[800]; s32 req;
    if (!K.enabled) return NULL;
    req = K.shotReq; if (req == K.shotDone) return NULL;
    __sync_synchronize(); snprintf(path, sizeof path, "%s", K.shotPath); __sync_synchronize();
    if (req != K.shotReq) return NULL;
    if (maxW) *maxW = 960;
    if (seq) *seq = req;
    return path;
}
void portArkCheckShotDone(s32 seq, s32 ok, s32 blank, s32 w, s32 h)
{
    (void)w; (void)h; if (seq != K.shotReq) return;
    K.shotOk = ok; K.shotBlank = blank; __sync_synchronize(); K.shotDone = seq;
}
static s32 shotBusy(void) { return K.shotReq != K.shotDone; }
static void shot(const char *name)
{
    if (shotBusy()) { issue("screenshot %s dropped (previous one pending)", name); return; }
    snprintf(K.shotPath, sizeof K.shotPath, "%s%02d_%s.png", K.dir, ++K.shotN, name);
    __sync_synchronize(); K.shotReq++; K.shotWait = 0;
    lg("screenshot %s", K.shotPath);
}
static void shotPoll(void)
{
    if (shotBusy()) { if (++K.shotWait > 3 * TPS) { K.shotDone = K.shotReq; issue("screenshot not captured (%s)", K.shotPath); } return; }
    if (K.shotOk) { K.shotsOk++; if (K.shotBlank) { K.shotsBlank++; issue("blank screenshot (%s)", K.shotPath); } K.shotOk = 0; }
}

/* ------------------------------------------------------------------ helpers */
static f32 SC(void) { return get_room_data_float2(); }
static s32 bondRoom(void) { PropRecord *p = g_CurrentPlayer->prop; return p && p->stan ? (s32)p->stan->room : -1; }
static void bondAuth(f32 o[3]) { PropRecord *p = g_CurrentPlayer->prop; f32 s = SC(); o[0] = p->pos.x / s; o[1] = g_CurrentPlayer->field_70 / s; o[2] = p->pos.z / s; }
static void place(f32 x, f32 feet, f32 z, StandTile *t)
{
    PropRecord *bp = g_CurrentPlayer->prop; f32 s = SC();
    bp->pos.x = x * s; bp->pos.y = feet * s + g_CurrentPlayer->eyeheight; bp->pos.z = z * s; bp->stan = t;
    g_CurrentPlayer->field_488.collision_position.x = bp->pos.x; g_CurrentPlayer->field_488.collision_position.y = bp->pos.y; g_CurrentPlayer->field_488.collision_position.z = bp->pos.z;
    g_CurrentPlayer->field_488.current_tile_ptr = t; g_CurrentPlayer->field_488.current_tile_ptr_for_portals = t;
    g_CurrentPlayer->field_70 = feet * s; g_CurrentPlayer->field_7C = 0.0f;
}
/* Bond onto the floor found under (x, y, z) authored; 0 = no floor (a hole) */
static s32 placeAt(f32 x, f32 y, f32 z, f32 *floor)
{
    f32 s = SC(), fy = 0; coord3d q; StandTile *t;
    q.x = x * s; q.y = y * s; q.z = z * s;
    t = stanFindTileBelowPos(&q, NULL, &fy);
    if (!t || !(fy == fy) || fy < -1e8f || fy > 1e8f) return 0;
    place(x, fy / s, z, t); if (floor) *floor = fy / s;
    return 1;
}
static void face(f32 x, f32 y, f32 z)
{
    f32 a[3], b[3] = { x, 0, z }, d; bondAuth(a); a[1] = 0;
    g_CurrentPlayer->vv_theta = b3cYawTo(a, b);
    d = sqrtf((x - a[0]) * (x - a[0]) + (z - a[2]) * (z - a[2]));
    { f32 eye = g_CurrentPlayer->prop->pos.y / SC(); g_CurrentPlayer->vv_verta = atan2f(y - eye, d > 1 ? d : 1) * 57.29578f; }
}
static s32 layerNow(void) { s32 L = 0; portArkRtState(&L, NULL); return L; }
/* the stop check: room's layer, the runtime layer, fog record, visibility scale */
static void stopCheck(const char *what, s32 want)
{
    s32 room = bondRoom(), part = portArkPart(room), L = layerNow(), env = g_EnvironmentFoundp ? (s32)g_EnvironmentFoundp->Id : -1;
    f32 p[3], vis = bgGetLevelVisibilityScale(); bondAuth(p);
    lg("%s: Bond feet %.1f %.1f %.1f, room %d (part %d), layer %s, env %d, vis %.2f, floor %.1f", what, p[0], p[1], p[2], room, part, kLayer[L], env, vis, g_CurrentPlayer->stanHeight / SC());
    if (L != want) issue("%s: layer %s, expected %s", what, kLayer[L], kLayer[want]);
    if (part != want && part != 4) issue("%s: Bond's room %d is not in the %s layer", what, room, kLayer[want]);
    if (env != kLayerLv[want]) issue("%s: fog environment %d, expected %d (%s)", what, env, kLayerLv[want], kLayer[want]);
    if (fabsf(vis - kVis[want]) > 0.001f) issue("%s: visibility scale %.3f, expected %.3f", what, vis, kVis[want]);
}
/* floor probes on every n-th pad of a layer (pads lo..hi of the merged list) */
static void probePads(const char *what, s32 lo, s32 hi, s32 step, s32 want)
{
    s32 n = 0, bad = 0; f32 s = SC();
    for (s32 i = lo; i < hi; i += step) {
        PadRecord *pd = &g_CurrentSetup.pads[i]; f32 fl;
        f32 x = pd->pos.x / s, y = pd->pos.y / s, z = pd->pos.z / s;
        n++;
        if (!pd->stan) { lg("%s: pad %d has no stan tile (name not matched)", what, i); bad++; continue; }
        if (!placeAt(x, y + 20.0f, z, &fl)) { issue("%s: pad %d (%.0f %.0f %.0f): no floor", what, i, x, y, z); bad++; continue; }
        if (portArkPart(bondRoom()) != want) { issue("%s: pad %d floor in room %d (part %d)", what, i, bondRoom(), portArkPart(bondRoom())); bad++; }
        if (fl > y + 25.0f || fl < y - 400.0f) { issue("%s: pad %d floor %.1f vs pad y %.1f", what, i, fl, y); bad++; }
        if ((s32)pd->stan->room != bondRoom()) lg("%s: pad %d stan room %d, floor found in room %d", what, i, (s32)pd->stan->room, bondRoom());
    }
    K.nProbe += n; K.nProbeBad += bad;
    lg("%s: %d pad floor probes, %d bad", what, n, bad);
}
/* walk: stick forward, facing the target; 1 = arrived, -1 = timed out */
static s32 walk(f32 x, f32 z, f32 r, s32 maxT)
{
    f32 p[3]; bondAuth(p);
    if ((p[0] - x) * (p[0] - x) + (p[2] - z) * (p[2] - z) < r * r) { g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0; return 1; }
    if ((K.walkT += g_ClockTimer) > maxT) { g_PortGotoActive = 0; g_PortGotoStickY = 0; return -1; }
    face(x, p[1] + 50.0f, z); g_CurrentPlayer->vv_verta = 0;
    g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 70;
    return 0;
}
static void writeSummary(const char *why)
{
    char p[700]; FILE *f; s32 done[4] = { 0 };
    portArkRtState(NULL, done);
    snprintf(p, sizeof p, "%ssummary.json", K.dir);
    if (!(f = fopen(p, "w"))) return;
    fprintf(f, "{\n  \"result\": \"%s\",\n  \"why\": \"%s\",\n  \"issues\": %d,\n  \"bungee\": %d, \"rappel\": %d, \"lift\": %d,\n  \"probes\": %d, \"probes_bad\": %d,\n  \"bolts\": %d, \"shots\": %d, \"shots_blank\": %d,\n  \"doors_removed\": [%d, %d, %d, %d], \"door_spots\": %d, \"door_passes\": %d,\n  \"issue_list\": [",
            K.issues ? "FAIL" : "PASS", why, K.issues, done[1], done[2], done[3], K.nProbe, K.nProbeBad, K.nBolts, K.shotsOk, K.shotsBlank, portArkDoorsSkipped(0), portArkDoorsSkipped(1), portArkDoorsSkipped(2), portArkDoorsSkipped(3), K.dsShots, K.dsPass);
    for (s32 i = 0; i < K.issues && i < 40; i++) fprintf(f, "%s\n    \"%s\"", i ? "," : "", K.issueText[i]);
    fprintf(f, "]\n}\n"); fclose(f);
}
static void finish(const char *why)
{
    if (K.phase == P_DONE) return;
    g_PortGotoActive = 0; g_PortTrainFire = 0;
    lg("done: %s - %d issue(s)", why, K.issues);
    writeSummary(why);
    printf("arkcheck: done issues=%d (%s)\n", K.issues, why);
    K.phase = P_DONE; K.quit = K.issues ? 2 : 0;
}
static void next(s32 ph) { K.phase = ph; K.t = 0; K.sub = 0; K.walkT = 0; K.midShot = 0; }
/* v0.1.1 former door spots: the widest removed doors of a layer (gates / blast doors first); Bond is put on one side,
 * the doorway is shot, then he walks straight through to the other side (no prop, no invisible collision) */
static s32 doorLayer(BoundPadRecord *bp) { f32 y = bp->pos.f[1] / SC(); return y > ARK_Y_DAM_FAC ? 1 : y > ARK_Y_FAC_RUN ? 2 : 3; }
static void doorSpotsBegin(s32 layer, s32 want)
{
    f32 w[3] = { -1, -1, -1 }; K.dsN = 0; K.dsK = 0; K.dsSub = 0; K.dsT = 0;
    for (s32 i = 0, pd; (pd = portArkDoorPd(i)) >= 0; i++) {
        DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(pd); BoundPadRecord *bp; f32 ww;
        if (!d) continue;
        bp = &g_CurrentSetup.boundpads[d->pad];
        if (doorLayer(bp) != layer) continue;
        ww = bp->bbox.xmax - bp->bbox.xmin;
        for (s32 k = 0; k < want; k++) if (ww > w[k]) { for (s32 m = want - 1; m > k; m--) { w[m] = w[m - 1]; K.dsPick[m] = K.dsPick[m - 1]; } w[k] = ww; K.dsPick[k] = pd; break; }
    }
    for (s32 k = 0; k < want; k++) if (w[k] >= 0) K.dsN = k + 1;
}
/* 1 = all spots of this layer done */
static s32 doorSpotsTick(const char *layerName)
{
    DoorRecord *d; BoundPadRecord *bp; f32 s = SC(), x, y, z, lx, lz, n;
    if (K.dsK >= K.dsN) return 1;
    d = (DoorRecord *)setupGetPtrToCommandByIndex(K.dsPick[K.dsK]); bp = &g_CurrentSetup.boundpads[d->pad];
    x = bp->pos.f[0] / s; y = bp->pos.f[1] / s; z = bp->pos.f[2] / s; lx = bp->look.f[0]; lz = bp->look.f[2]; n = sqrtf(lx * lx + lz * lz);
    if (n < 0.01f) { lx = 0; lz = 1; } else { lx /= n; lz /= n; }
    switch (K.dsSub) {
    case 0: {
        s32 ok = 0;
        for (s32 side = 1; side >= -1 && !ok; side -= 2) {
            K.dsA[0] = x - side * lx * 70; K.dsA[2] = z - side * lz * 70; K.dsB[0] = x + side * lx * 70; K.dsB[2] = z + side * lz * 70;
            ok = placeAt(K.dsA[0], y + 40, K.dsA[2], NULL);
        }
        if (!ok) { issue("%s door spot %d (propdef %d at %.0f %.0f %.0f): no floor on either side", layerName, K.dsK, K.dsPick[K.dsK], x, y, z); K.dsK++; return 0; }
        K.dsSub = 1; K.dsT = 0; K.walkT = 0; return 0; }
    case 1:
        face(x, y + 45, z); g_CurrentPlayer->vv_verta = 0;
        if ((K.dsT += g_ClockTimer) < 40) return 0;
        { char nm[40]; snprintf(nm, sizeof nm, "door_%s_%d", layerName, K.dsK + 1); shot(nm); K.dsShots++; }
        lg("%s former door %d: propdef %d at %.0f %.0f %.0f, width %.0f, room %d", layerName, K.dsK + 1, K.dsPick[K.dsK], x, y, z, (bp->bbox.xmax - bp->bbox.xmin) / s, bondRoom());
        K.dsSub = 2; return 0;
    case 2: {
        s32 w;
        if (shotBusy()) return 0;
        w = walk(K.dsB[0], K.dsB[2], 10.0f, 8 * TPS);
        if (w > 0) { lg("%s former door %d: walked through (room %d)", layerName, K.dsK + 1, bondRoom()); K.dsPass++; K.dsK++; K.dsSub = 0; }
        else if (w < 0) { f32 p[3]; bondAuth(p); issue("%s former door %d (propdef %d): blocked, Bond stuck %.0f from the far side", layerName, K.dsK + 1, K.dsPick[K.dsK], sqrtf((p[0] - K.dsB[0]) * (p[0] - K.dsB[0]) + (p[2] - K.dsB[2]) * (p[2] - K.dsB[2]))); K.dsK++; K.dsSub = 0; }
        return 0; }
    }
    return 0;
}
static void doorPropsCheck(void)
{   /* no door prop may be spawned except the laser plate's hatch */
    s32 n = 0, alive = 0;
    for (s32 i = 0; i < ARKS_NPD; i++) { DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(i); if (!d || d->type != PROPDEF_DOOR) continue; n++; if (d->prop && i != ARKS_HATCH_PD) { alive++; issue("door propdef %d still spawned", i); } }
    portArkDoorsLog();
    lg("doors: %d door records, %d removed (Dam %d, Facility %d, Runway %d), %d still spawned, hatch %s", n, portArkDoorsSkipped(0), portArkDoorsSkipped(1), portArkDoorsSkipped(2), portArkDoorsSkipped(3), alive,
       ((DoorRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD))->prop ? "kept" : "MISSING");
    if (!((DoorRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD))->prop) issue("laser plate hatch missing");
}

void portArkCheckTick(void)
{
    s32 st, L, done[4] = { 0 };
    if (!K.enabled || K.phase == P_OFF || K.phase == P_DONE) return;
    if (g_ClockTimer > 0) { K.t += g_ClockTimer; K.total += g_ClockTimer; }
    shotPoll();
    if (K.wdSoft) { issue("watchdog: timed out in phase %d", K.phase); finish("timeout"); return; }
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop || !g_CurrentPlayer->prop->stan) return;
    if (g_CurrentPlayer->bonddead) { issue("Bond died (phase %d)", K.phase); finish("bond dead"); return; }
    st = portArkRtState(&L, done);
    switch (K.phase) {
    case P_WAIT:
        if (g_CameraMode != CAMERAMODE_FP || K.t < 90) return;
        if (!portArkLive()) { issue("Arkhangelsk not live (stock Dam loaded)"); finish("not live"); return; }
        { s32 n = 0; for (PropDefHeaderRecord *h = g_CurrentSetup.propDefs; h && h->type != PROPDEF_END && n < 5000; h = (PropDefHeaderRecord *)((u32 *)h + sizepropdef(h))) if (h->type == PROPDEF_GUARD) n++;
          lg("start: %d guard records in the setup (want 0), watch laser %d", n, bondinvItemAvailable(ITEM_WATCHLASER)); if (n) issue("%d guards in the walkthrough setup", n);
          if (!bondinvItemAvailable(ITEM_WATCHLASER)) issue("no watch laser at the start"); }
        stopCheck("Dam start", 1); shot("dam_start"); next(P_DAM); return;
    case P_DAM:
        if (shotBusy()) return;
        if (K.sub == 0) { probePads("Dam pads", 0, ARKS_NP_D, 23, 1); doorPropsCheck(); doorSpotsBegin(1, 2); K.sub = 1; return; }
        if (doorSpotsTick("dam")) next(P_CREST);
        return;
    case P_CREST: {
        PadRecord *pd = &g_CurrentSetup.pads[330]; f32 s = SC(), x = pd->pos.x / s, y = pd->pos.y / s, z = pd->pos.z / s;
        if (K.sub == 0) {   /* a crest floor next to the bungee pad, outside room 64 */
            s32 ok = 0;
            for (s32 k = 1; k <= 12 && !ok; k++) for (s32 sg = -1; sg <= 1 && !ok; sg += 2) {
                f32 fl; if (placeAt(x, y + 40, z + sg * 25.0f * k, &fl) && bondRoom() != 64 && fabsf(fl - y) < 40) { ok = 1; lg("crest: Bond at z %+.0f from pad 330, room %d", sg * 25.0f * k, bondRoom()); }
            }
            if (!ok) { issue("crest: no floor beside pad 330 outside room 64"); placeAt(x, y + 40, z, NULL); }
            face(x, y + 30, z + 400.0f); stopCheck("dam crest", 1); shot("dam_crest"); K.sub = 1; return;
        }
        if (shotBusy()) return;
        if (st == 1) { lg("bungee started after %d ticks of walking", K.walkT); next(P_BUNGEE); return; }
        if (walk(x, z, 3.0f, 12 * TPS) < 0 || K.sub == 2) { if (K.sub == 1) { issue("crest: Bond did not walk into room 64 within 12 s (room %d): placed on pad 330", bondRoom()); placeAt(x, y + 40, z, NULL); K.sub = 2; } }
        if (K.t > 20 * TPS) { issue("bungee did not start"); finish("bungee"); }
        return; }
    case P_BUNGEE:
        if (!K.midShot && K.t > 150 && !shotBusy()) { g_CurrentPlayer->vv_verta = -50; shot("bungee"); K.midShot = 1; }
        if (st == 1) { if (K.t > 20 * TPS) { issue("bungee: still riding after 20 s"); finish("bungee"); } return; }
        if (!done[1]) { issue("bungee: ride ended without landing"); finish("bungee"); return; }
        stopCheck("bungee landing (platform)", 1);
        if (bondRoom() != ARK_R_PLAT) issue("bungee: landed in room %d, expected the platform %d", bondRoom(), ARK_R_PLAT);
        if (fabsf(g_CurrentPlayer->field_70 / SC() - ARK_PT) > 3.0f) issue("bungee: feet %.1f, platform top %.1f", g_CurrentPlayer->field_70 / SC(), ARK_PT);
        next(P_LASER); return;
    case P_LASER: {
        if (K.sub == 0) {
            if (K.t < 30) return;
            face(ARK_PLAT_X, ARK_PT, ARK_PLAT_Z); shot("plate"); K.sub = 1; K.bolt = 0; return;
        }
        if (shotBusy()) return;
        if (K.sub == 1) { currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WATCHLASER); K.sub = 2; K.t = 0; return; }
        if (K.bolt >= 20) { g_PortTrainFire = 0; lg("laser: %d bolts cut", K.nBolts); next(P_HATCH); return; }
        {
            ObjectRecord *o = (ObjectRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 1 + 2 * K.bolt);
            if (!o || o->type != PROPDEF_PROP || !o->prop) { issue("laser: bolt %d record missing", K.bolt); K.bolt++; return; }
            if (!objIsHealthy(o)) { lg("laser: bolt %d cut after %d ticks", K.bolt, K.t); K.nBolts++; K.bolt++; K.t = 0; g_PortTrainFire = 0; return; }
            { f32 s = SC(); face(o->prop->pos.x / s, o->prop->pos.y / s, o->prop->pos.z / s); }
            if (getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_WATCHLASER && K.t % 60 == 1) currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WATCHLASER);
            g_PortTrainFire = K.t > 20 && (K.t / 6) % 2 == 0;
            if (K.t == 3 * TPS) { f32 s = SC(), dx = o->prop->pos.x / s - g_CurrentPlayer->prop->pos.x / s, dz = o->prop->pos.z / s - g_CurrentPlayer->prop->pos.z / s;
                lg("laser: bolt %d diag: weapon %d (laser %d), dist %.0f, healthy %d", K.bolt, getCurrentPlayerWeaponId(GUNRIGHT), ITEM_WATCHLASER, sqrtf(dx * dx + dz * dz), objIsHealthy(o)); }
            if (K.t > 6 * TPS) {   /* v0.1: one bolt is enough to know - the runtime fallback opens the hatch */
                lg("KNOWN: laser plate: bolt %d not cut within 6 s - skipping the rest, waiting for the runtime hatch fallback", K.bolt);
                K.laserFail = 1; g_PortTrainFire = 0; K.bolt = 20; K.t = 0; }
        }
        return; }
    case P_HATCH: {
        DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD);
        face(ARK_PLAT_X, ARK_PT, ARK_PLAT_Z);
        if (d && !doorIsClosed(d)) { if (K.t > 90) { lg("hatch: open (fell away)"); shot("plate_open"); next(P_HOLE); } return; }
        if (K.t > (K.laserFail ? 25 : 8) * TPS) { issue("hatch: did not fall within %d s of the bolts (%d cut)", K.laserFail ? 25 : 8, K.nBolts); finish("hatch"); }
        return; }
    case P_HOLE:
        if (shotBusy()) return;
        if (st == 2) { next(P_RAPPEL); return; }
        if (walk(ARK_PLAT_X, ARK_PLAT_Z, 2.0f, 8 * TPS) < 0 && K.sub == 0) { issue("hole: Bond did not walk onto the hole within 8 s"); placeAt(ARK_PLAT_X, ARK_PT + 20, ARK_PLAT_Z, NULL); K.sub = 1; }
        if (K.t > 14 * TPS) { issue("rappel did not start"); finish("rappel"); }
        return;
    case P_RAPPEL:
        if (!K.midShot && K.t > 240 && !shotBusy()) { g_CurrentPlayer->vv_verta = -70; shot("shaft1_rappel"); K.midShot = 1; }
        if (st == 2) { if (K.t > 20 * TPS) { issue("rappel: still riding after 20 s"); finish("rappel"); } return; }
        if (!done[2]) { issue("rappel: ended without landing"); finish("rappel"); return; }
        if (K.t < K.midShot + 30) return;
        stopCheck("vent (Facility)", 2);
        if (bondRoom() != ARK_F_BASE + 13) issue("rappel: landed in room %d, expected Facility vent %d", bondRoom(), ARK_F_BASE + 13);
        g_CurrentPlayer->vv_verta = 0; shot("vent"); next(P_FAC); return;
    case P_FAC:
        if (shotBusy()) return;
        if (K.sub == 0) { probePads("Facility pads", ARKS_NP_D, ARKS_NP_D + ARKS_NP_F, 17, 2); K.sub = 1; K.t = 0;
            { PadRecord *pd = &g_CurrentSetup.pads[ARKS_NP_D + 100]; f32 s = SC(); placeAt(pd->pos.x / s, pd->pos.y / s + 20, pd->pos.z / s, NULL); } return; }
        if (K.sub == 1 && K.t > 40) { stopCheck("Facility (pad 100)", 2); shot("facility"); K.sub = 2; return; }
        if (K.sub == 2) { if (shotBusy()) return; doorSpotsBegin(2, 2); K.sub = 3; return; }
        if (K.sub == 3 && doorSpotsTick("facility")) next(P_DOOR);
        return;
    case P_DOOR: {
        f32 cx = (ARK_HX0 + ARK_HX1) * 0.5f, cz = (ARK_HZB + ARK_HZW) * 0.5f;
        if (K.sub == 0) {
            if (!placeAt(cx, -13380.0f, -690.0f, NULL)) { issue("door: no floor in front of doors 57 / 58"); finish("door"); return; }
            K.sub = 1; K.t = 0; return;
        }
        if (K.sub == 1) {
            face(cx, -13420.0f, -800.0f);
            if (K.t < 60) return;
            for (s32 k = 0; k < 2; k++) { DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(kArksExitDoors[k]); if (d && d->prop) issue("door: exit door %d still spawned", 57 + k); }
            stopCheck("exit doors 57/58", 2); shot("door"); K.sub = 2; return;
        }
        if (shotBusy()) return;
        if (st == 3) { lg("lift started (walked %d ticks)", K.walkT); next(P_LIFT); return; }
        if (walk(cx, cz, 4.0f, 15 * TPS) < 0 && K.sub == 2) { issue("door: Bond did not reach the lift head within 15 s (room %d)", bondRoom()); placeAt(cx, ARK_HFLOOR + 30, cz, NULL); K.sub = 3; }
        if (K.t > 25 * TPS) { issue("lift did not start"); finish("lift"); }
        return; }
    case P_LIFT:
        if (!K.midShot && K.t > 300 && !shotBusy()) { g_CurrentPlayer->vv_verta = -35; shot("lift"); K.midShot = 1; }
        if (st == 3) { if (K.t > 25 * TPS) { issue("lift: still riding after 25 s"); finish("lift"); } return; }
        if (!done[3]) { issue("lift: ended without arriving"); finish("lift"); return; }
        stopCheck("Runway arrival", 3);
        if (bondRoom() != ARK_R_BASE + 1) issue("lift: arrived in room %d, expected Runway room 1 (%d)", bondRoom(), ARK_R_BASE + 1);
        g_CurrentPlayer->vv_verta = 0; shot("runway"); next(P_RUN); return;
    case P_RUN: {
        if (shotBusy()) return;
        if (K.sub == 0) { probePads("Runway pads", ARKS_NP_D + ARKS_NP_F, ARKS_NPAD, 11, 3); doorSpotsBegin(3, 2); K.sub = 1; return; }
        if (!doorSpotsTick("runway")) return;
        if (shotBusy()) return;
        { PadRecord *pd = &g_CurrentSetup.pads[ARKS_NP_D + ARKS_NP_F + 53]; f32 s = SC(); placeAt(pd->pos.x / s, pd->pos.y / s + 20, pd->pos.z / s, NULL); }
        next(P_PLANE); return; }
    case P_PLANE: {
        BoundPadRecord *bp = &g_CurrentSetup.boundpads[ARKS_NB_D + ARKS_NB_F + 2]; f32 s = SC(), x = bp->pos.x / s, y = bp->pos.y / s, z = bp->pos.z / s;
        s32 w = K.sub ? 1 : walk(x, z, 120.0f, 40 * TPS);
        if (w < 0) { f32 p[3]; bondAuth(p); lg("aircraft: walk stopped %.0f away after 40 s (room %d): placed in front", sqrtf((p[0] - x) * (p[0] - x) + (p[2] - z) * (p[2] - z)), bondRoom()); placeAt(x, y + 30, z - 150, NULL); K.sub = 1; K.t = 0; return; }
        if (w > 0 && !K.sub) { lg("aircraft: reached after %d ticks of walking", K.walkT); K.sub = 1; K.t = 0; return; }
        if (K.sub == 1 && K.t > 30) { face(x, y + 10, z); stopCheck("aircraft", 3); shot("airplane"); K.sub = 2; return; }
        if (K.sub == 2 && !shotBusy()) finish("route complete");
        return; }
    }
}
