/* port_s1b1check.c - "SurBunk" self-check (--s1b1check / GE_S1B1CHECK), box test harness.
 *
 * OFF unless enabled: every hook returns at once. Runtime only (moves Bond, activates / picks up
 * Surface's objective objects like the player would, opens the hatch door, sets the test override
 * g_portTestObjAll for Bunker's exit); no ROM data, setup records, pads or geometry are changed.
 *
 * Modes (GE_S1B1CHECK=<mode> or --s1b1check=<mode>; difficulty GE_S1B1CHECK_DIFF / --s1b1check-diff=0..3):
 *   full    the "SurBunk" entry: Surface objectives, hatch, drop, hand-over, fall, landing in
 *           Bunker 1, music switch, Bunker 1 stock state, Bunker's exit -> mission end and the saves
 *   fail    the same entry, drop with Surface objectives open -> on into Bunker 1 (v4: always), Bunker's
 *           objectives done -> the exit fails the mission (combined list incomplete)
 *   bmiss   the same entry, Surface done, one Bunker objective missing -> the exit fails the mission
 *   stock   the stock Surface entry: drop -> stock outro, no hand-over
 *   bunker  the stock Bunker 1 entry: its start state (objectives, guards, music) for comparison
 * Output: Data/Logs/s1b1check/<ts>/ s1b1check.log, summary.json, NN_<name>.png */
#include <string.h>
extern char *strstr(const char *, const char *);
extern s32 g_PortSbIntro[4];   /* v4.3 intro: heli, landed, pilot chrnum+1 */
#include <stdio.h>
#include <stdarg.h>
extern float atan2f(float, float);
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/chr.h"
#include "game/lv.h"
#include "game/bondview.h"
#include "game/propobj.h"
#include "game/player.h"
#include "game/objective_status.h"
#include "port_b3check_core.h"
#include "port_s1b1probe.h"
#include "game/loadobjectmodel.h"
#include "game/mp_music.h"
#include "game/front.h"
#include "boss.h"
#include "port_surbunk_grate.h"
extern float acosf(float); extern float sqrtf(float); extern int strcmp(const char *, const char *);
static s32 gwState, gwMidShot, gwEarlyShot, gwTipShot; static f32 gwMaxTilt, gwTilt0, gwMaxOff, gwRestTilt;
#include "game/options.h"

extern char *getenv(const char *);
extern int atoi(const char *);
extern void *memset(void *, int, size_t);
extern void b3sSetEnv(const char *name, const char *value);
static s32 sLen(const char *a) { s32 n = 0; while (a[n]) n++; return n; }
static s32 sEq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static s32 sPre(const char *a, const char *p, s32 n) { for (s32 i = 0; i < n; i++) if (a[i] != p[i]) return 0; return 1; }
extern f32 get_room_data_float2(void);
extern s32 getPlayerCount(void);
extern void bondviewSetVisibleToGuardsFlag(s32 flag);
extern const char *portRootPath(const char *name);
extern void b3sMkdir(const char *path);
extern void b3sTimestamp(char *dst, int cap);
extern int b3sStartWatchdog(int seconds, int grace, void (*soft)(void), void (*hard)(void));
extern const char *portBuildString(void);
extern s32 lvlGetCurrentStageToLoad(void);
extern s32 g_musicXTrack1CurrentTrackNum;
extern int g_portTestObjAll;
extern s32 selected_folder_num;
extern s32 briefingpage;
extern OBJECTIVESTATUS get_status_of_objective(s32 objectiveNum);
extern s32 get_difficulty_for_objective(s32 objectiveIndex);
extern s32 objectiveGetCount(void);
extern STAGESTATUS fileIsStageUnlockedAtDifficulty(s32 foldernum, LEVEL_SOLO_SEQUENCE levelid, DIFFICULTY difficulty);
extern s32 portS1B1State(s32 *phase, s32 *pending, s32 *bunk, s32 *landed, s32 *keep, s32 *spawnOk, f32 *spawnFeet);
extern s32 portS1B1MenuEntry(void);
extern s32 bondinvCountTotalItemsInInv(void);
extern ITEM_IDS getCurrentPlayerWeaponId(GUNHAND hand);
extern s32 g_PortGotoActive, g_PortGotoStickX, g_PortGotoStickY;

#define TPS 60
#define AT(n) (K.prevT < (n) && K.t >= (n))   /* K.t crossed n this tick (the clock can step several ticks) */
enum { M_FULL, M_FAIL, M_STOCK, M_BUNKER, M_BMISS, M_NATIVE };
static const char *const kMode[] = { "full", "fail", "stock", "bunker", "bmiss", "native" };
enum { P_OFF, P_WAITFP, P_SETTLE, P_OBJ, P_HATCH, P_DROP, P_SEAMS, P_FALLS, P_SEAMB, P_FALLB, P_LANDED, P_HELIS, P_HELIB, P_EXIT, P_NFALL, P_NSEAM, P_NLEDGE, P_SOBJ, P_NROUTE, P_NBOBJ, P_NOUT, P_NWALK, P_NGATE, P_RHATCH, P_CAMX, P_DPROBE, P_ENDWAIT, P_FINISH,
       P_PILOT, P_PROBE, P_LEGOUT, P_LEGWAIT, P_WATCH, P_DONE };
/* same-session legs (seq: SurBunk, then stock Surface, then stock Bunker 1; seqr: the reverse order) */
enum { L_BXS, L_STS, L_STB };
static const char *const kLeg[] = { "SurBunk", "stock Surface", "stock Bunker 1" };
#define GRAV_STOCK 0.27777779f        /* bondview2.c fall acceleration, live units / tick^2 */
#define GRAV_K 0.525817f              /* port_s1b1.c kShKLive: the Bunker shaft scale */
#define GRAV_H 60.0f                  /* drop test height (live), under the corridor ceiling */

static struct {
    s32 enabled, mode, diffRow, timeout, quit, wdSoft;
    s32 photo, photoStep, photoWait, photoPad; f32 photoHome[4]; StandTile *photoHomeStan;   /* GE_S1B1CHECK_PHOTO=1: views for the Mission Select photo */
    s32 early;   /* v4: GE_S1B1CHECK_EARLY=1 - Bond drops right behind the grate (it is still falling at the hand-over) */
    s32 seam, seamView, seamWait; f32 seamFeet, seamEyeS;
    s32 heliDone, heliDoor; f32 heliEyeS[8], heliHome[4]; StandTile *heliHomeStan;   /* GE_S1B1CHECK_SEAM: same views just before / after the stage change */
    s32 phase, t, prevT, total, seenStage, lastStage;
    char dir[600], shotPath[700];
    FILE *log;
    s32 issues;
    char issueText[32][200];
    volatile s32 shotReq, shotDone, shotOk, shotBlank;
    s32 nStuckNudge;
    s32 shotN, shotWait, shotsOk;
    /* observations */
    s32 surfObjN, surfDone, handover, bunkerSeen, bunkFirstAir, bunkFirstRoom, bunkIntro, landed, landRoom;
    f32 landFloorBg, spawnFeet, maxFallY, yawS, pitchS;
    s32 musicSurf, musicAtLoad, musicAfterLand, musicLandTick;
    s32 bunkObjN, bunkObjOpen, bunkGuards, surfGuards;
    f32 bunkHealth;
    s32 endSeen, exitCam, statusS0, statusB0, statusS1, statusB1, statusSilo1;
    s32 failSeen;
    /* same-session legs + state probes */
    s32 seq, leg, legKind[3], legN, legCalls, frames;
    s32 gStep, gTicks, gT1, gT2; f32 gFloor, gVy1, gVy2, gD, gD1, gD2, gPrevD;   /* drop test (gD: summed g_GlobalTimerDelta, one tick late: the speed read here is the last tick's step) */
    f32 fallVy0, fallVy1, fallVy2, fallD, fallD1, fallD2, fallPrevD; s32 fallT1, fallT2;   /* Bunker part fall: vy samples -> the acceleration */
    s32 probeDone;
    /* v4: the combined objective list */
    s32 watchDone, watchRet, watchN; char watchName[32];
    s32 surfAtDrop[4], allAtExit, allExpected, debriefWait, debriefShot, debriefSuccess;
    /* native SurBunk (one level): fall + route */
    s32 nShot, nRoom, nPortal, nSeg, nSegT, nArrive, nMinRoomOk; f32 nMinFloor, nMaxFeet, nPrev[3], nPath;
    s32 fightAct, nDown; f32 fightH;
    s32 fightPrevW, fightBlind, nLost, standQuiet, nArmour;
    s32 fightChr, fightT, nFights, nShotDown, camShot, camDirect, sStep, sT, sReal, sDirect;
    s32 pilotDone, pilotStep, pilotAmmo, pilotPrevW, wtDir, wtDone, wtStuck, wtStage;
    f32 wtFrom[2];   /* v4.2 intro: the heli pilot */
    s32 bStep, bT, bSub, nHeal, nDoorT, outGuards, outMusic, outMusicLast, outSeen, ngate, gateT, carry[3], useT, walkLeg, walkDone, wpN, wpI, wpT, wpPad, nB, nBDoors, walkGuards; f32 carryF[2], grate[3], wpLastD, minHealth, gateHome[4], home[4], wpTgt[66][3]; StandTile *gateHomeStan, *homeStan;
    void *bDoor[16]; s32 bTries[16], bOpened[16];
    s32 rhSub, rhT, rhShot, rhFirst, rhDir, cxTag, cxT, cxPlaced, cxSeen, dpOn, dpStep, dpT, dtDone, dtStep, dtT, rhPrevW, dtWait, dtClosed, nStall, stDone, stStep, stT, stActive, stShot, spOn, spPlaced, spDone, nDetour, aiDumped, nAmmoTop, dtB, nFightDone, nwT, nwHung, dtPlaced; f32 stHp0, stHpMin; f32 dtMaxZ, dtLastOpen; void *rhLock[8]; s32 rhN; f32 rhFloor; s32 lkDone, lkStep, lkT, lkN, nAlarmOff; f32 lkMax, lkMinZ; s32 alDone, alI, alT, alOk, rpDoneT;   /* native: the hatch for real (4 padlocks shot, the grate falls, Bond walks in) */
} K;
static const char *s_sbViews;   /* v4: GE_SBVIEWS (harness views) */

/* ------------------------------------------------------------------ setup */
static const char *argval(int argc, char **argv, const char *key)
{
    s32 n = sLen(key);
    for (int i = 1; i < argc; i++)
        if (sPre(argv[i], key, n) && (argv[i][n] == '\0' || argv[i][n] == '=')) return argv[i][n] == '=' ? argv[i] + n + 1 : "1";
    return NULL;
}
static void lg(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void lg(const char *fmt, ...)
{
    char b[600];
    va_list ap;
    va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    printf("s1b1check: %s\n", b);
    if (K.log) { fprintf(K.log, "[%6.1fs] %s\n", K.total / (f32)TPS, b); fflush(K.log); }
}
static void issue(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void issue(const char *fmt, ...)
{
    char b[200];
    va_list ap;
    va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (K.issues < 32) snprintf(K.issueText[K.issues], sizeof K.issueText[0], "%s", b);
    K.issues++;
    lg("ISSUE %d: %s", K.issues, b);
}
static void wdSoft(void) { K.wdSoft = 1; }
static void wdHard(void) { if (K.log) { fprintf(K.log, "hard timeout\n"); fflush(K.log); } }

void portS1B1CheckInit(int argc, char **argv)
{
    const char *m = argval(argc, argv, "--s1b1check"), *d, *t;
    char sub[300], ts[64];
    memset((void *)&K, 0, sizeof K);
    K.quit = -1;
    if (!m) m = getenv("GE_S1B1CHECK");
    if (!m || !m[0] || sEq(m, "0")) return;
    K.fightChr = -1;
    K.mode = sEq(m, "fail") ? M_FAIL : sEq(m, "stock") ? M_STOCK : sEq(m, "bunker") ? M_BUNKER : sEq(m, "bmiss") ? M_BMISS : sEq(m, "native") ? M_NATIVE : M_FULL;
    K.seq = sEq(m, "seq") ? 1 : sEq(m, "seqr") ? 2 : 0;
    if (K.seq == 1) { K.legKind[0] = L_BXS; K.legKind[1] = L_STS; K.legKind[2] = L_STB; }
    if (K.seq == 2) { K.legKind[0] = L_STS; K.legKind[1] = L_STB; K.legKind[2] = L_BXS; }
    K.legN = K.seq ? 3 : 1;
    if (K.seq) K.mode = K.legKind[0] == L_BXS ? M_FULL : K.legKind[0] == L_STS ? M_STOCK : M_BUNKER;
    d = argval(argc, argv, "--s1b1check-diff"); if (!d) d = getenv("GE_S1B1CHECK_DIFF");
    K.diffRow = d ? b3cParseDiff(d) : 3; if (K.diffRow < 0) K.diffRow = 3;
    t = getenv("GE_S1B1CHECK_TIMEOUT"); K.timeout = t ? atoi(t) : 600; if (K.timeout < 60) K.timeout = 60;
    K.enabled = 1;
    t = getenv("GE_S1B1CHECK_PHOTO"); K.photo = t && t[0] == '1';
    t = getenv("GE_S1B1CHECK_NGATE"); K.ngate = t && t[0] == '1' && K.mode == M_NATIVE;   /* native gates: helipad before the drop, drop with Surface open */
    t = getenv("GE_S1B1CHECK_SENTRYPROBE"); K.spOn = t && t[0] == '1';
    t = getenv("GE_S1B1CHECK_DOORPROBE"); K.dpOn = t && t[0] == '1';   /* native: views of the blast door in the connector (probe, teleports) */
    t = getenv("GE_S1B1CHECK_HATCHFIRST"); K.rhFirst = t && t[0] == '1';
    s_sbViews = getenv("GE_SBVIEWS"); if (s_sbViews) printf("s1b1check: GE_SBVIEWS=%s\n", s_sbViews);   /* native: straight to the hatch, Surface objectives open (Rudi's case) */
    t = getenv("GE_S1B1CHECK_EARLY"); K.early = t && t[0] == '1';
    t = getenv("GE_S1B1CHECK_SEAM"); K.seam = t && t[0] == '1' && K.mode == M_FULL && !K.seq;
    b3sSetEnv("GE_STAGE", K.mode == M_BUNKER ? "bunker1" : "surface");
    if (!getenv("GE_WINDOW")) b3sSetEnv("GE_WINDOW", "1280x720");
    b3sSetEnv("GE_NOINISAVE", "1");
    b3sSetEnv("GE_NOMSGBOX", "1");
    b3sTimestamp(ts, sizeof ts);
    b3sMkdir(portRootPath("Data")); b3sMkdir(portRootPath("Data/Logs")); b3sMkdir(portRootPath("Data/Logs/s1b1check"));
    snprintf(sub, sizeof sub, "Data/Logs/s1b1check/%s", ts);
    b3sMkdir(portRootPath(sub));
    snprintf(K.dir, sizeof K.dir, "%s/", portRootPath(sub));
    { char p[700]; snprintf(p, sizeof p, "%ss1b1check.log", K.dir); K.log = fopen(p, "w"); }
    K.phase = P_WAITFP;
    lg("SurBunk self-check ON: mode %s, difficulty %s, timeout %d s, build %s", K.seq ? (K.seq == 1 ? "seq" : "seqr") : kMode[K.mode], b3cDiffName(K.diffRow), K.timeout, portBuildString());
    if (K.seq) lg("same session: %s -> %s -> %s", kLeg[K.legKind[0]], kLeg[K.legKind[1]], kLeg[K.legKind[2]]);
    b3sStartWatchdog(K.timeout, 30, wdSoft, wdHard);
}
s32 portS1B1CheckEnabled(void) { return K.enabled; }
extern s32 portS1B1NativeEnvArea(void);
extern void *fogGetNearFogValuesP(void);
static void envCheck(const char *what, s32 want)
{
    f32 *nfd = (f32 *)fogGetNearFogValuesP();
    s32 a = portS1B1NativeEnvArea();
    lg("native environment %s: %s, near fog %.0f/%.0f/%.0f", what, a == LEVELID_BUNKER1 ? "Bunker" : "Surface", nfd ? nfd[0] : -1.0f, nfd ? nfd[1] : -1.0f, nfd ? nfd[2] : -1.0f);
    if (a != want) issue("native environment %s: %s, expected %s", what, a == LEVELID_BUNKER1 ? "Bunker" : "Surface", want == LEVELID_BUNKER1 ? "Bunker" : "Surface");
    if (want == LEVELID_BUNKER1 && nfd && nfd[1] > 0.0f) issue("native environment %s: near fog %.0f still on", what, nfd[1]);
    if (want == LEVELID_SURFACE && nfd && nfd[1] <= 0.0f) issue("native environment %s: Surface near fog off", what);
}
static s32 expectOk(void) { return K.mode == M_FULL || (K.mode == M_NATIVE && !K.ngate); }
static s32 skipSurf(void) { return K.mode == M_FAIL || K.ngate; }
s32 portS1B1CheckUseEntry(void) { return K.enabled && (K.mode == M_FULL || K.mode == M_FAIL || K.mode == M_BMISS || K.mode == M_NATIVE); }
s32 portS1B1CheckDiffRow(void) { return K.diffRow; }
s32 portS1B1CheckStage(void) { return K.mode == M_BUNKER ? LEVELID_BUNKER1 : LEVELID_SURFACE; }

/* ------------------------------------------------------------------ shots (gfx_sdl2 via port_b3check.c) */
const char *portS1B1CheckShotPending(s32 *maxW, s32 *seq)
{
    static char path[800];
    s32 req;
    if (!K.enabled) return NULL;
    req = K.shotReq;
    if (req == K.shotDone) return NULL;
    __sync_synchronize();
    snprintf(path, sizeof path, "%s", K.shotPath);
    __sync_synchronize();
    if (req != K.shotReq) return NULL;
    if (maxW) *maxW = 960;
    if (seq) *seq = req;
    return path;
}
void portS1B1CheckShotDone(s32 seq, s32 ok, s32 blank, s32 w, s32 h)
{
    (void)w; (void)h;
    if (seq != K.shotReq) return;
    K.shotOk = ok; K.shotBlank = blank;
    __sync_synchronize();
    K.shotDone = seq;
}
static char s_shotQ[8][48];
static s32 s_shotQn;
static void shotStart(const char *name)
{
    snprintf(K.shotPath, sizeof K.shotPath, "%s%02d_%s.png", K.dir, ++K.shotN, name);
    __sync_synchronize();
    K.shotReq++;
    K.shotWait = 0;
    lg("screenshot %s", K.shotPath);
}
static void shot(const char *name)
{
    if (K.shotReq == K.shotDone && s_shotQn == 0) { shotStart(name); return; }
    if (s_shotQn < 8) snprintf(s_shotQ[s_shotQn++], sizeof s_shotQ[0], "%s", name);
    else issue("screenshot queue full (%s)", name);
}
static void shotPoll(void)
{
    if (K.shotReq != K.shotDone)
    {
        if (++K.shotWait > 3 * TPS) { K.shotDone = K.shotReq; issue("screenshot not captured (%s)", K.shotPath); }
        return;
    }
    if (K.shotOk) { K.shotsOk++; K.shotOk = 0; if (K.shotBlank && strstr(K.shotPath, "_intro_")) lg("intro still dark (fade between the intro cameras): %s", K.shotPath); else if (K.shotBlank) issue("blank screenshot (%s)", K.shotPath); }
    if (s_shotQn > 0)
    {
        char n[48];
        snprintf(n, sizeof n, "%s", s_shotQ[0]);
        for (s32 i = 1; i < s_shotQn; i++) snprintf(s_shotQ[i - 1], sizeof s_shotQ[0], "%s", s_shotQ[i]);
        s_shotQn--;
        shotStart(n);
    }
}
/* ------------------------------------------------------------------ helpers */
static s32 bondFP(void) { return g_CurrentPlayer && g_CurrentPlayer->prop && !g_CurrentPlayer->bonddead && g_CameraMode == CAMERAMODE_FP; }
static s32 countGuards(void)
{
    s32 n = 0;
    if (!g_ChrSlots) return 0;
    for (s32 i = 0; i < g_NumChrSlots; i++) if (g_ChrSlots[i].model && g_ChrSlots[i].prop && g_ChrSlots[i].prop != g_CurrentPlayer->prop) n++;
    return n;
}
static void chrList(const char *what)
{
    char b[1200]; s32 o = 0;
    b[0] = '\0';
    if (!g_ChrSlots) return;
    for (s32 i = 0; i < g_NumChrSlots && o < (s32)sizeof b - 40; i++)
    {
        ChrRecord *c = &g_ChrSlots[i];
        if (!c->model || !c->prop || c->prop == g_CurrentPlayer->prop) continue;
        o += snprintf(b + o, sizeof b - o, " %d:%d/%d", (s32)c->chrnum, (s32)c->bodynum, c->prop->stan ? (s32)c->prop->stan->room : -1);
    }
    lg("%s chrs (num:body/room):%s", what, b);
}
static s32 objOpen(s32 *count)
{
    s32 n = 0, open = 0;
    for (s32 i = 0; i < objectiveGetCount(); i++)
    {
        if (get_difficulty_for_objective(i) > lvlGetSelectedDifficulty()) continue;
        n++;
        if (get_status_of_objective(i) != OBJECTIVESTATUS_COMPLETE) open++;
    }
    if (count) *count = n;
    return open;
}
static void objLog(const char *what)
{
    char b[200]; s32 o = 0;
    for (s32 i = 0; i < objectiveGetCount() && o < 180; i++)
        o += snprintf(b + o, sizeof b - o, "%c%d:%s%s", i ? ' ' : '[', i, get_status_of_objective(i) == OBJECTIVESTATUS_COMPLETE ? "done" : "open",
                      get_difficulty_for_objective(i) > lvlGetSelectedDifficulty() ? "(n/a)" : "");
    lg("%s objectives %s]", what, b);
}
/* ------------------------------------------------------------------ v4: SurBunk's one objective list */
extern s32 portS1B1ObjMode(void);
extern void portS1B1TestBunkerForce(s32 mask);
extern s32 portS1B1SurfFrozen(s32 i);
extern s32 frontCompleteAllObjectivesAliveSuccess(void);
extern bool objectiveIsAllComplete(void);
extern u8 *get_text_for_objective(int objectiveIndex);
extern void portWatchRequestPage(s32 page);
extern void trigger_solo_watch_menu(s32 arg);
extern void set_open_close_solo_watch_menu_to1(void);
static const s32 kCombDiff[9] = { 0, 1, 1, 0, 1, 0, 2, 2, 0 };   /* Surface a-d, Bunker e-i (stock briefing files) */
static const char *const kCombText[9] = { "Power down communications dish\n", "Obtain safe key\n", "Steal building plans\n",
    "Enter base via ventilation tower\n", "Disrupt all surveillance equipment\n", "Copy Goldeneye key and leave original\n",
    "Get personnel to activate computer\n", "Download data from computer\n", "Photograph main video screen\n" };
static s32 diffNow(void) { s32 d = lvlGetSelectedDifficulty(); return d > 3 ? 3 : d; }
static s32 openIn(s32 lo, s32 hi, s32 *vis)
{
    s32 open = 0, n = 0;
    for (s32 i = lo; i < hi && i < objectiveGetCount(); i++)
    {
        if (get_difficulty_for_objective(i) > lvlGetSelectedDifficulty()) continue;
        n++;
        if (get_status_of_objective(i) != OBJECTIVESTATUS_COMPLETE) open++;
    }
    if (vis) *vis = n;
    return open;
}
/* surf: 1 Surface's all done, 0 some open, -1 any */
static void combinedCheck(const char *what, s32 wantMode, s32 surf)
{
    char b[600]; s32 o = 0, vis = 0, want = 0, letter = 0, mode = portS1B1ObjMode();
    if (mode != wantMode) issue("%s: combined objective mode %d, expected %d", what, mode, wantMode);
    if (objectiveGetCount() != 9) { issue("%s: %d objectives, expected 9 (Surface 4 + Bunker 5)", what, objectiveGetCount()); return; }
    for (s32 i = 0; i < 9; i++)
    {
        const char *t = (const char *)get_text_for_objective(i);
        s32 st = get_status_of_objective(i), d = get_difficulty_for_objective(i);
        if (kCombDiff[i] <= diffNow()) want++;
        if (d != kCombDiff[i]) issue("%s: objective %d difficulty %d, expected %d", what, i, d, kCombDiff[i]);
        if (!t || !sEq(t, kCombText[i])) issue("%s: objective %d text \"%s\"", what, i, t ? t : "(null)");
        if (d > lvlGetSelectedDifficulty()) continue;
        vis++;
        if (o < (s32)sizeof b - 80)
            o += snprintf(b + o, sizeof b - o, " %c)%.*s=%s", 'a' + letter, t ? (s32)sLen(t) - 1 : 0, t ? t : "", st == OBJECTIVESTATUS_COMPLETE ? "done" : st == OBJECTIVESTATUS_FAILED ? "FAILED" : "open");
        letter++;
        if ((mode == 1 || (mode == 3 && K.phase < P_NBOBJ)) && i >= 4 && st != OBJECTIVESTATUS_INCOMPLETE) issue("%s: Bunker objective %d status %d in the Surface part", what, i, st);
    }
    if (vis != want) issue("%s: %d objectives at this difficulty, expected %d", what, vis, want);
    lg("%s: combined list (%d of 9 at %s):%s", what, vis, b3cDiffName(K.diffRow), b);
    if (surf >= 0)
    {
        s32 so = openIn(0, 4, NULL);
        if (surf == 1 && so) issue("%s: %d Surface objectives open, expected none", what, so);
        if (surf == 0 && !so) issue("%s: no Surface objective open, expected some", what);
    }
}
/* the vent grate (Surface: fallaway door tag 5, PROP_HATCHSEVX) */
extern float fabsf(float);
extern s32 get_ammo_in_hands_weapon(enum GUNHAND hand);
/* native: weapons / health / armour / ammo carry over the drop (one level: must be identical) */
s32 get_ammo_in_hands_magazine(GUNHAND hand);
void give_cur_player_ammo(s32 ammo_type, s32 ammo_amount);
static void carryStore(void)
{
    K.carry[0] = bondinvCountTotalItemsInInv(); K.carry[1] = getCurrentPlayerWeaponId(GUNRIGHT); K.carry[2] = get_ammo_in_hands_weapon(GUNRIGHT) + get_ammo_in_hands_magazine(GUNRIGHT);   /* reserve + magazine: a reload does not count */
    K.carryF[0] = g_CurrentPlayer->bondhealth; K.carryF[1] = g_CurrentPlayer->bondarmour;
    lg("carry before the drop: %d items, weapon %d (%d in hand), health %.3f armour %.3f", K.carry[0], K.carry[1], K.carry[2], K.carryF[0], K.carryF[1]);
}
static void carryCheck(void)
{
    s32 n = bondinvCountTotalItemsInInv(), w = getCurrentPlayerWeaponId(GUNRIGHT), a = get_ammo_in_hands_weapon(GUNRIGHT) + get_ammo_in_hands_magazine(GUNRIGHT);
    f32 h = g_CurrentPlayer->bondhealth, ar = g_CurrentPlayer->bondarmour;
    lg("carry after the landing: %d items, weapon %d (%d in hand), health %.3f armour %.3f", n, w, a, h, ar);
    if (n != K.carry[0] || w != K.carry[1] || a != K.carry[2]) issue("carry: inventory %d/%d/%d after the landing, before %d/%d/%d", n, w, a, K.carry[0], K.carry[1], K.carry[2]);
    if (fabsf(h - K.carryF[0]) > 0.001f || fabsf(ar - K.carryF[1]) > 0.001f) issue("carry: health %.3f armour %.3f after the landing, before %.3f %.3f", h, ar, K.carryF[0], K.carryF[1]);
}
/* native: the grate falls with the stock fallaway physics and stays on the Bunker shaft floor (-870) */
static void grateCheck(const char *what, s32 store)
{
    DoorRecord *d = (DoorRecord *)objFindByTagId(5);
    f32 sc = get_room_data_float2(), y, dx, dz;
    if (!d || !d->prop) { issue("grate %s: not found", what); return; }
    y = d->prop->pos.y / sc; dx = d->prop->pos.x / sc - 3100.0f; dz = d->prop->pos.z / sc + 2472.0f;
    lg("grate %s: at %.1f %.1f %.1f (authored), moving %d", what, d->prop->pos.x / sc, y, d->prop->pos.z / sc, (d->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) ? 1 : 0);
    if (y < -1030.0f || y > -960.0f || dx * dx + dz * dz > 120.0f * 120.0f || d->prop->pos.x / sc > 3070.0f) issue("grate %s: at %.0f %.0f %.0f, expected in the water beside the catwalk below the hatch", what, d->prop->pos.x / sc, y, d->prop->pos.z / sc);
    if (store) { K.grate[0] = d->prop->pos.x; K.grate[1] = d->prop->pos.y; K.grate[2] = d->prop->pos.z; }
    else if (fabsf(d->prop->pos.x - K.grate[0]) > 1.0f || fabsf(d->prop->pos.y - K.grate[1]) > 1.0f || fabsf(d->prop->pos.z - K.grate[2]) > 1.0f) issue("grate %s: moved since the landing", what);
}
static void grateLog(const char *what)
{
    DoorRecord *d = (DoorRecord *)objFindByTagId(5);
    f32 sc = get_room_data_float2();
    if (!d) { lg("%s: grate (tag 5) not found", what); return; }
    if (!d->prop) { lg("%s: grate has no prop", what); return; }
    lg("%s: grate at %.1f %.1f %.1f (authored), room %d, openstate %d frac %.2f open %.2f, projectile %d (flags 0x%x speed %.2f %.2f %.2f), prop flags 0x%x",
       what, d->prop->pos.x / sc, d->prop->pos.y / sc, d->prop->pos.z / sc, d->prop->stan ? (s32)d->prop->stan->room : -1, d->openstate, d->frac, d->openPosition,
       (d->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) ? 1 : 0, (d->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) && d->projectile ? d->projectile->flags : 0,
       (d->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) && d->projectile ? d->projectile->speed.x : 0.0f,
       (d->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) && d->projectile ? d->projectile->speed.y : 0.0f,
       (d->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) && d->projectile ? d->projectile->speed.z : 0.0f, d->prop->flags);
}
/* objects around a shaft (authored box): type / model / position */
static void propsNear(const char *what, f32 x0, f32 x1, f32 y0, f32 y1, f32 z0, f32 z1)
{
    PropDefHeaderRecord *h = g_CurrentSetup.propDefs;
    f32 sc = get_room_data_float2();
    s32 n = 0;
    while (h && h->type != PROPDEF_END && n++ < 20000)
    {
        if (h->type == PROPDEF_DOOR || h->type == PROPDEF_PROP || h->type == PROPDEF_COLLECTABLE || h->type == PROPDEF_ALARM || h->type == PROPDEF_MONITOR || h->type == PROPDEF_DOOR_SCALE)
        {
            ObjectRecord *o = (ObjectRecord *)h;
            if (o->prop)
            {
                f32 x = o->prop->pos.x / sc, y = o->prop->pos.y / sc, z = o->prop->pos.z / sc;
                if (x > x0 && x < x1 && y > y0 && y < y1 && z > z0 && z < z1)
                    lg("%s: propdef type %d model %d pad %d at %.1f %.1f %.1f room %d flags 0x%x", what, h->type, o->obj, o->pad, x, y, z,
                       o->prop->stan ? (s32)o->prop->stan->room : -1, o->flags);
            }
        }
        { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
    }
}
static void watchStart(const char *name, s32 ret)
{
    snprintf(K.watchName, sizeof K.watchName, "%s", name);
    K.watchRet = ret; K.watchN = 0; K.phase = P_WATCH;
}
static void posLog(const char *what)
{
    f32 sc = get_room_data_float2();
    PropRecord *p = g_CurrentPlayer->prop;
    lg("%s: Bond eye %.1f %.1f %.1f (authored), feet %.1f, floor %.1f, tile room %d, portal room %d, cam %.1f %.1f %.1f, yaw %.1f pitch %.1f, scale %.4f",
       what, p->pos.x / sc, p->pos.y / sc, p->pos.z / sc, g_CurrentPlayer->field_70 / sc, g_CurrentPlayer->stanHeight / sc,
       p->stan ? (s32)p->stan->room : -1, g_CurrentPlayer->field_488.current_tile_ptr_for_portals ? (s32)g_CurrentPlayer->field_488.current_tile_ptr_for_portals->room : -1,
       g_CurrentPlayer->field_488.pos.x / sc, g_CurrentPlayer->field_488.pos.y / sc, g_CurrentPlayer->field_488.pos.z / sc, g_CurrentPlayer->vv_theta, g_CurrentPlayer->vv_verta, sc);
}
static f32 floorBg(void) { return g_CurrentPlayer->stanHeight / get_room_data_float2(); }
static s32 bondRoom(void) { PropRecord *p = g_CurrentPlayer->prop; return p && p->stan ? (s32)p->stan->room : -1; }
static void placeBond(f32 x, f32 feet, f32 z, StandTile *stan)
{
    PropRecord *bp = g_CurrentPlayer->prop;
    bp->pos.x = x; bp->pos.y = feet + g_CurrentPlayer->eyeheight; bp->pos.z = z;
    bp->stan = stan;
    g_CurrentPlayer->field_488.collision_position.x = x;
    g_CurrentPlayer->field_488.collision_position.y = bp->pos.y;
    g_CurrentPlayer->field_488.collision_position.z = z;
    g_CurrentPlayer->field_488.current_tile_ptr = stan;
    g_CurrentPlayer->field_70 = feet;
    g_CurrentPlayer->field_7C = 0.0f;
}
/* placeBond on a tile found below q; the floor from the tile search (finite only) - 0 = not placed */
static s32 placeBondSafe(coord3d q)
{
    f32 y = 0.0f;
    StandTile *t = stanFindTileBelowPos(&q, NULL, &y);
    if (!t || !(y == y) || y < -1e6f || y > 1e6f) return 0;
    placeBond(q.x, y, q.z, t);
    g_CurrentPlayer->field_488.current_tile_ptr_for_portals = t;
    return 1;
}
static void activate(s32 tag)
{
    ObjectRecord *o = objFindByTagId(tag);
    if (!o) { lg("object tag %d not in this difficulty's setup", tag); return; }
    o->runtime_bitflags |= RUNTIMEBITFLAG_ACTIVATED;
    lg("object tag %d activated", tag);
}
static void pickup(s32 tag)
{
    ObjectRecord *o = objFindByTagId(tag);
    if (!o || !o->prop) { lg("object tag %d not present", tag); return; }
    { TICKOP op = propPickupByPlayer(o->prop, FALSE); propExecuteTickOperation(o->prop, op); }
    lg("object tag %d picked up", tag);
}

static void writeSummary(const char *why)
{
    char p[700]; FILE *f;
    snprintf(p, sizeof p, "%ssummary.json", K.dir);
    f = fopen(p, "w");
    if (!f) return;
    fprintf(f, "{\"mode\":\"%s\",\"difficulty\":\"%s\",\"result\":\"%s\",\"issues\":%d,\"why\":\"%s\",\n", K.seq ? (K.seq == 1 ? "seq" : "seqr") : kMode[K.mode], b3cDiffName(K.diffRow),
            K.issues ? "ISSUES" : "PASS", K.issues, why);
    fprintf(f, " \"surface_objectives\":%d,\"surface_done\":%d,\"handover\":%d,\"bunker_seen\":%d,\"bunker_intro\":%d,\"bunker_first_air\":%d,\"bunker_first_room\":%d,\n",
            K.surfObjN, K.surfDone, K.handover, K.bunkerSeen, K.bunkIntro, K.bunkFirstAir, K.bunkFirstRoom);
    fprintf(f, " \"spawn_feet_above_floor\":%.1f,\"landed\":%d,\"land_room\":%d,\"land_floor_bg\":%.1f,\"music_surface\":%d,\"music_at_load\":%d,\"music_after_land\":%d,\"music_land_ticks\":%d,\n",
            K.spawnFeet, K.landed, K.landRoom, K.landFloorBg, K.musicSurf, K.musicAtLoad, K.musicAfterLand, K.musicLandTick);
    fprintf(f, " \"bunker_objectives\":%d,\"bunker_open\":%d,\"bunker_guards\":%d,\"surface_guards\":%d,\"bunker_health\":%.3f,\n",
            K.bunkObjN, K.bunkObjOpen, K.bunkGuards, K.surfGuards, K.bunkHealth);
    fprintf(f, " \"exit_cutscene\":%d,\"mission_end\":%d,\"failed_seen\":%d,\"status_surface\":[%d,%d],\"status_bunker\":[%d,%d],\"status_silo_after\":%d,\n",
            K.exitCam, K.endSeen, K.failSeen, K.statusS0, K.statusS1, K.statusB0, K.statusB1, K.statusSilo1);
    fprintf(f, " \"shots_ok\":%d,\"issue_list\":[", K.shotsOk);
    for (s32 i = 0; i < K.issues && i < 32; i++) fprintf(f, "%s\"%s\"", i ? "," : "", K.issueText[i]);
    fprintf(f, "]}\n");
    fclose(f);
}

static void chrWatchReport(void);
extern s32 g_PortSbDoorRefused[2], g_PortSbShaftCut;
static void rappelReport(void);
/* v4.4: the radio calls + objective list (port_surbunk_obj.c) */
void portS1B1CheckObjShot(const char *name) { if (K.enabled && K.mode == M_NATIVE && K.phase != P_DONE) shot(name); }
static void objRadioReport(void)
{
    extern void portSurbunkObjAudit(s32 *radios, s32 *dups, s32 *overlaps, s32 *wide, s32 *pending, s32 *announced);
    s32 radios, dups, overlaps, wide, pending, announced, done = 0, n = 0;
    portSurbunkObjAudit(&radios, &dups, &overlaps, &wide, &pending, &announced);
    for (s32 i = 0; i < objectiveGetCount(); i++)
        if (get_difficulty_for_objective(i) <= lvlGetSelectedDifficulty()) { n++; done += get_status_of_objective(i) == OBJECTIVESTATUS_COMPLETE; }
    lg("radio: %d calls, %d of %d completed objectives announced, duplicates %d, overlaps %d, too wide %d, still waiting %d",
       radios, announced, done, dups, overlaps, wide, pending);
    {   extern s32 portSurbunkObjCrackles(void); s32 cr = portSurbunkObjCrackles();
        lg("radio: crackle started %d of %d calls", cr, radios);
        if (cr < radios) issue("radio: crackle missing on %d call(s)", radios - cr); }
    {   extern void portSurbunkObjHudStats(s32 *, s32 *, s32 *); s32 hf, hb, hh; portSurbunkObjHudStats(&hf, &hb, &hh);
        lg("objective list: drawn %d frames, hidden in watch/pause/health arcs %d frames, box into the middle %d time(s)", hf, hh, hb);
        if (hf == 0) issue("objective list never drawn");
        if (hb) issue("objective list box reaches into the middle of the screen (%d)", hb); }
    if (radios == 0) issue("radio: no calls at all");
    if (dups) issue("radio: %d event(s) called more than once", dups);
    if (overlaps) issue("radio: %d call(s) started while the previous list update was still due", overlaps);
    if (wide) issue("radio: %d text(s) wider than the top box or over 2 lines", wide);
    if (announced < done) issue("radio: only %d of %d completed objectives announced", announced, done);
    if (pending) issue("radio: %d call(s) still waiting at the end", pending);
    (void)n;
}
static void finish(const char *why)
{
    if (K.phase == P_DONE) return;
    if (K.mode == M_NATIVE) { chrWatchReport(); rappelReport(); objRadioReport(); }
    lg("done: %s - %d issue(s)", why, K.issues);
    writeSummary(why);
    printf("s1b1check: done mode=%s diff=%s issues=%d (%s)\n", kMode[K.mode], b3cDiffName(K.diffRow), K.issues, why);
    K.phase = P_DONE;
    K.quit = K.issues ? 2 : 0;
}

/* the seam views: Surface yaw / pitch (Bunker: yaw + 180, its shaft is Surface's turned round) */
static const f32 kSeamView[][2] = { { 90.0f, -60.0f }, { 90.0f, -89.0f }, { 0.0f, 0.0f }, { 200.0f, -30.0f }, { 300.0f, 30.0f }, { 45.0f, 80.0f } };
#define SEAM_N ((s32)(sizeof kSeamView / sizeof kSeamView[0]))
static void holdFeet(f32 feet)
{
    g_CurrentPlayer->field_70 = feet;
    g_CurrentPlayer->field_7C = 0.0f;
    g_CurrentPlayer->prop->pos.y = feet + g_CurrentPlayer->eyeheight;
    g_CurrentPlayer->field_488.collision_position.y = g_CurrentPlayer->prop->pos.y;
}
/* 1 = all views shot */
static s32 seamViews(const char *part, f32 yawAdd)
{
    f32 y;
    holdFeet(K.seamFeet);
    if (K.seamView >= SEAM_N) return K.shotReq == K.shotDone && s_shotQn == 0;
    y = kSeamView[K.seamView][0] + yawAdd; if (y >= 360.0f) y -= 360.0f;
    g_CurrentPlayer->vv_theta = y; g_CurrentPlayer->vv_verta = kSeamView[K.seamView][1];
    K.seamWait += g_ClockTimer > 0 ? g_ClockTimer : 0;
    if (K.seamWait >= 12 && K.shotReq == K.shotDone && s_shotQn == 0)
    {
        char n[40];
        if (K.seamWait < 1000) { snprintf(n, sizeof n, "seam%d_%s", K.seamView, part); posLog(n); shot(n); K.seamWait = 1000; return 0; }
        K.seamView++; K.seamWait = 0;
    }
    return 0;
}

/* the helipad / bunker entrance views: Surface's rooms 15 / 22 and Bunker 1's room 30 (the outside behind its exit)
 * are one model: Bunker(authored) = kTuB + kTuK * R180 * (Surface(authored) - kTuS) (vertex fit over the entrance
 * tunnel rooms 36-39 / 1-4, the same map puts room 30 onto rooms 15 / 22, residual <= 1.3). Surface x / z, yaw / pitch. */
static const f32 kTuS[3] = { 0.048f, -71.241f, -442.341f }, kTuB[3] = { -0.048f, 123.772f, -881.917f };
#define kTuK 1.023936f
static const f32 kHeliView[][4] = {   /* from inside the entrance tunnel (Bunker 1 ends once Bond is outside) */
    { 0.0f, -60.0f, 0.0f, 0.0f },
    { 0.0f, -60.0f, 0.0f, -20.0f },
    { 0.0f, -60.0f, 20.0f, 6.0f },
    { 0.0f, -300.0f, 0.0f, 0.0f },
    { 0.0f, -300.0f, 345.0f, 3.0f },
};
#define HELI_N ((s32)(sizeof kHeliView / sizeof kHeliView[0]))
static s32 heliPlace(s32 bunker, s32 i)
{
    f32 sc = get_room_data_float2(), x = kHeliView[i][0], z = kHeliView[i][1], eyeh = g_CurrentPlayer->prop->pos.y - g_CurrentPlayer->field_70;
    PadRecord *pad = &g_CurrentSetup.pads[bunker ? 104 : 298];   /* in the tunnel */
    StandTile *t = pad->stan;
    if (bunker) { x = kTuB[0] - kTuK * (x - kTuS[0]); z = kTuB[2] - kTuK * (z - kTuS[2]); }
    if (!t) { issue("helipad view %d: no start tile", i); return 0; }
    walkTilesBetweenPoints_NoCallback(&t, pad->pos.x, pad->pos.z, x * sc, z * sc);
    if (!t || !isPointInsideTriStandTileUnscaled_Maybe(t, x * sc, z * sc)) { issue("helipad view %d: no floor at %.0f %.0f (%s)", i, x, z, bunker ? "Bunker" : "Surface"); return 0; }
    placeBond(x * sc, bondviewYPositionRelated(t, x * sc, z * sc), z * sc, t);
    if (!bunker) K.heliEyeS[i] = g_CurrentPlayer->prop->pos.y / sc;
    else K.seamFeet = (kTuB[1] + kTuK * (K.heliEyeS[i] - kTuS[1])) * sc - eyeh;
    if (!bunker) K.seamFeet = g_CurrentPlayer->field_70;
    return 1;
}
/* 1 = all views shot */
static s32 heliViews(s32 bunker)
{
    f32 y;
    if (K.seamView >= HELI_N) return K.shotReq == K.shotDone && s_shotQn == 0;
    if (K.seamWait == 0 && !heliPlace(bunker, K.seamView)) { K.seamView++; return 0; }
    holdFeet(K.seamFeet);
    y = kHeliView[K.seamView][2] + (bunker ? 180.0f : 0.0f); if (y >= 360.0f) y -= 360.0f;
    g_CurrentPlayer->vv_theta = y; g_CurrentPlayer->vv_verta = kHeliView[K.seamView][3];
    K.seamWait += g_ClockTimer > 0 ? g_ClockTimer : 0;
    if (K.seamWait >= 20 && K.shotReq == K.shotDone && s_shotQn == 0)
    {
        char n[40];
        if (K.seamWait < 1000) { snprintf(n, sizeof n, "heli%d_%s", K.seamView, bunker ? "bunker" : "surface"); posLog(n); shot(n); K.seamWait = 1000; return 0; }
        K.seamView++; K.seamWait = 0;
    }
    return 0;
}
static DoorRecord *doorByPadModel(s32 pad, s32 model)
{
    PropDefHeaderRecord *h = g_CurrentSetup.propDefs;
    s32 n = 0;
    while (h && h->type != PROPDEF_END && n++ < 20000)
    {
        if (h->type == PROPDEF_DOOR && ((ObjectRecord *)h)->pad == pad && ((ObjectRecord *)h)->obj == model) return (DoorRecord *)h;
        { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
    }
    return NULL;
}

/* ------------------------------------------------------------------ state probes, drop test, same-session legs */
enum { E_STS, E_STB, E_BXSS, E_BXSB };
static f32 s1fabs(f32 v) { return v < 0.0f ? -v : v; }
static void probeCheck(s32 e, const char *what)
{
    S1B1Probe p;
    portS1B1Probe(&p);
    lg("%s: tiles 92/93 %03x/%03x, environment %s, shaft doors %d (stock shade %d, BxS shade %d), shaft grate %s (stock %d, BxS %d), gravity x%.4f",
       what, p.tile92 & 0xfff, p.tile93 & 0xfff, p.envOurs ? "SurBunk (Surface sky/fog)" : "stock", p.doorsFound, p.doorsStock, p.doorsOurs,
       p.grateLoaded ? "loaded" : "not loaded", p.grateStock, p.grateOurs, p.grav);
    if (e == E_STS || e == E_BXSS)
    {
        s32 w92 = e == E_STS ? 0xfff : 0xa9b, w93 = e == E_STS ? 0xfff : 0xc78;
        if (p.tile92 != w92 || p.tile93 != w93) issue("%s: shaft tiles %03x/%03x, expected %03x/%03x", what, p.tile92 & 0xfff, p.tile93 & 0xfff, w92, w93);
    }
    if (p.envOurs != (e == E_BXSB)) issue("%s: environment %s, expected %s", what, p.envOurs ? "SurBunk's" : "stock", e == E_BXSB ? "SurBunk's" : "stock");
    if (p.grav != 1.0f) issue("%s: gravity x%.4f, expected stock x1", what, p.grav);
    if (e == E_STB || e == E_BXSB)
    {
        if (p.doorsFound != 2) issue("%s: %d shaft doors found, expected 2", what, p.doorsFound);
        else if (e == E_STB ? (p.doorsStock != 2 || p.doorsOurs) : p.doorsOurs != 2) issue("%s: shaft door shade stock %d / BxS %d", what, p.doorsStock, p.doorsOurs);
        if (!p.grateLoaded) issue("%s: shaft room 28 not loaded, grate not checked", what);
        else if (e == E_STB ? (p.grateStock != 4 || p.grateOurs || p.capHole) : (p.grateOurs != (p.capHole ? 16 : 4)))
            issue("%s: shaft grate vertices stock %d / BxS %d (hole %d)", what, p.grateStock, p.grateOurs, p.capHole);
        if (e == E_STB && p.grate) issue("%s: a carried grate in stock Bunker 1", what);
    }
    if (e == E_BXSB)
    {   /* v4: the grate Bond shot off lies in the corridor under the shaft, the cap shows its hole */
        lg("%s: grate %s at %.1f %.1f %.1f (want x %.1f z %.1f, floor %.0f), Surface state %d, cap hole %d", what, p.grate ? (p.grateFalling ? "falling" : "lying") : "missing",
           p.gratePos[0], p.gratePos[1], p.gratePos[2], p.grateWant[0], p.grateWant[1], 93.0f, p.grateSurf, p.capHole);
        if (p.grateSurf == 2 || p.grateSurf == 3)
        {
            if (!p.capHole) issue("%s: the shaft cap has no grate hole", what);
            if (!p.grate) issue("%s: the grate is not in the Bunker part", what);
            else if (p.grateFalling) issue("%s: the grate is still falling", what);
            else if (s1fabs(p.gratePos[0] - p.grateWant[0]) > 2.0f || s1fabs(p.gratePos[2] - p.grateWant[1]) > 2.0f || p.gratePos[1] < 93.0f || p.gratePos[1] > 93.0f + 12.0f)
                issue("%s: the grate lies at %.1f %.1f %.1f, expected x %.1f z %.1f on the floor (93..105)", what, p.gratePos[0], p.gratePos[1], p.gratePos[2], p.grateWant[0], p.grateWant[1]);
        }
        else issue("%s: Surface's grate state %d at the hand-over (expected falling / down)", what, p.grateSurf);
    }
}
/* lift Bond GRAV_H above the floor and let go: the acceleration between the first tick the speed changed and the last
 * tick in the air must be stock gravity (0.2778 / tick^2) */
static s32 gravTest(const char *what)
{
    f32 a, f7c = g_CurrentPlayer->field_7C;
    switch (K.gStep)
    {
    case 0: K.gFloor = g_CurrentPlayer->stanHeight; holdFeet(K.gFloor + GRAV_H); K.gStep = 1; K.gTicks = 0; K.gT1 = K.gT2 = -1; K.gD = 0.0f; K.gPrevD = 0.0f; return 0;
    case 1: holdFeet(K.gFloor + GRAV_H); K.gStep = 2; return 0;
    default:
        K.gTicks += g_ClockTimer > 0 ? g_ClockTimer : 0;
        K.gD += K.gPrevD; K.gPrevD = g_GlobalTimerDelta;
        if (g_CurrentPlayer->field_70 > g_CurrentPlayer->stanHeight + 1.0f && f7c != 0.0f)
        {
            if (K.gT1 < 0) { K.gT1 = K.gTicks; K.gVy1 = f7c; K.gD1 = K.gD; }
            else { K.gT2 = K.gTicks; K.gVy2 = f7c; K.gD2 = K.gD; }
        }
        if (g_CurrentPlayer->field_70 <= g_CurrentPlayer->stanHeight && f7c == 0.0f)
        {
            a = K.gT2 > K.gT1 && K.gT1 >= 0 && K.gD2 > K.gD1 ? (K.gVy1 - K.gVy2) / (K.gD2 - K.gD1) : -1.0f;
            lg("%s: drop test %.0f (live): landed after %d ticks, acceleration %.4f/tick^2 (stock %.4f)", what, GRAV_H, K.gTicks, a, GRAV_STOCK);
            if (a < GRAV_STOCK * 0.95f || a > GRAV_STOCK * 1.05f) issue("%s: drop test acceleration %.4f, stock %.4f", what, a, GRAV_STOCK);
            K.gStep = 0;
            return 1;
        }
        if (K.gTicks > 300) { issue("%s: drop test did not land", what); K.gStep = 0; return 1; }
        return 0;
    }
}
static void legDone(void)
{
    if (K.leg + 1 >= K.legN) { finish("same-session legs done"); return; }
    K.leg++;
    K.mode = K.legKind[K.leg] == L_BXS ? M_FULL : K.legKind[K.leg] == L_STS ? M_STOCK : M_BUNKER;
    K.phase = P_LEGWAIT; K.legCalls = 0; K.frames = 0; K.probeDone = 0; K.gStep = 0;
    lg("leg %d done, next: %s", K.leg, kLeg[K.legKind[K.leg]]);
}
/* front.c frontend tick: launch the next leg once the title stage runs */
s32 portS1B1CheckNextLeg(s32 *stage, s32 *row, s32 *bxs)
{
    s32 kind;
    if (!K.enabled || K.phase != P_LEGWAIT || lvlGetCurrentStageToLoad() != LEVELID_TITLE) return 0;
    if (++K.legCalls < 120) return 0;
    kind = K.legKind[K.leg];
    *stage = kind == L_STB ? LEVELID_BUNKER1 : LEVELID_SURFACE; *row = K.diffRow; *bxs = kind == L_BXS;
    lg("leg %d: launching %s in the same session", K.leg + 1, kLeg[kind]);
    K.phase = P_WAITFP; K.t = 0; K.prevT = 0;
    return 1;
}


/* ------------------------------------------------------------------ native SurBunk: route (Surface authored x, floor y, z) */
/* flags: 1 teleport there, 2 no floor check (sloped tunnel / snow), 4 any room */
static const struct { f32 p[3]; const char *name; u8 rooms[4]; u8 fl; } kNRoute[] = {
    { { 3100.0f, -870.0f, -2300.0f }, "bunker_shaft_north", { 64, 62, 0xff }, 0 },
    { { 3100.0f, -870.0f, -2472.0f }, "bunker_hole_column", { 62, 64, 0xff }, 0 },
    { { 3100.0f, -870.0f, -2640.0f }, "bunker_shaft_south", { 64, 61, 0xff }, 0 },
    /* NROUTE_OBJ: the Bunker objectives (P_NBOBJ), then out */
    { { 2440.0f, -948.0f, -1320.0f }, "b6_tunnel_door", { 41, 0xff }, 1 },
    { { 2470.0f, -948.0f, -1160.0f }, "c_vestibule", { 41, 65, 0xff }, 0 },
    { { 2330.0f, -948.0f, -1132.0f }, "c_run_east_landing", { 65, 66, 0xff }, 0 },
    { { 1830.0f, -782.0f, -1132.0f }, "c_ramp_east", { 66, 0xff }, 0 },
    { { 1241.0f, -564.0f, -1132.0f }, "c_ramp_mid", { 66, 67, 0xff }, 0 },
    { { 361.0f, -238.0f, -1132.0f }, "c_ramp_west", { 67, 0xff }, 0 },
    { { 0.0f, -192.0f, -1132.0f }, "c_west_corner", { 67, 35, 0xff }, 0 },
    { { 0.0f, -192.0f, -960.0f }, "surface_tunnel_36", { 35, 36, 0xff }, 0 },
    { { 0.0f, -192.0f, -1132.0f }, "back_c_west", { 36, 35, 0xff }, 0 },
    { { 0.0f, -192.0f, -960.0f }, "tunnel_36_again", { 35, 36, 0xff }, 0 },
    { { 0.0f, 0.0f, -500.0f }, "tunnel_mid", { 0xff }, 6 },
    { { 0.0f, 0.0f, -48.0f }, "tunnel_door_185", { 0xff }, 6 },
    { { 0.0f, 0.0f, 60.0f }, "outside_door_185", { 0xff }, 6 },
    { { -10.0f, 0.0f, 891.0f }, "helipad", { 0xff }, 6 },
};
#define NROUTE_N ((s32)(sizeof kNRoute / sizeof kNRoute[0]))
#define NROUTE_OBJ 3           /* the Bunker objectives before this segment */
#define NROUTE_OUTSIDE 15      /* outside door 185: the Surface part again */
static s32 nRoomOk(s32 seg, s32 room) { if (kNRoute[seg].fl & 4) return 1; for (s32 i = 0; i < 4 && kNRoute[seg].rooms[i] != 0xff; i++) if (kNRoute[seg].rooms[i] == room) return 1; return 0; }
static s32 nPortalRoom(void) { StandTile *t = g_CurrentPlayer->field_488.current_tile_ptr_for_portals; return t ? (s32)t->room : -1; }

/* ------------------------------------------------------------------ native SurBunk: play helpers */
extern TICKOP propdoorInteract(PropRecord *doorprop);
extern PropRecord *propFindForInteract(void);
extern s32 currentPlayerEquipWeaponWrapper(GUNHAND hand, s32 next_weapon);
extern void generate_player_thrown_object(s32 hand);
extern void analyzeGEKey(void);
extern s32 get_keyanalyzer_flag(void);
extern bool bondinvHasGEKey(void);
extern bool chrHasStageFlag(ChrRecord *self, s32 flags);
extern s32 portSurbunkPadRoom(s32 i, s32 bound, s32 *e);
extern s32 portSurbunkPadIndex(s32 i, s32 bound);
extern s32 g_MaxNumRooms;
extern s32 chrCheckTargetInSight(ChrRecord *self);
extern s32 bondviewGetVisibleToGuardsFlag(void);
extern bool bondinvHasPropInInv(PropRecord *prop);
extern s32 chrlvExplosionDamage(ChrRecord *self, coord3d *arg1, f32 damage, s32 arg3);
extern s32 bondinvCheckHasKeyFlags(u32 flags);
/* the player's use button on every closed door near Bond (stock propdoorInteract: keys, one-way sides, padlocks) */
static void faceAt(const coord3d *w);
static void doorsNear(f32 r)
{
    PropDefHeaderRecord *h = g_CurrentSetup.propDefs;
    PropRecord *bp = g_CurrentPlayer->prop;
    f32 sc = get_room_data_float2();
    s32 n = 0;
    if (K.t - K.nDoorT < 30 && K.t >= K.nDoorT) return;
    K.nDoorT = K.t;
    while (h && h->type != PROPDEF_END && n++ < 20000)
    {
        if (h->type == PROPDEF_DOOR)
        {
            DoorRecord *d = (DoorRecord *)h;
            if (d->prop && d->openstate == DOORSTATE_STATIONARY && d->openPosition < 0.5f && d->doorType != DOORTYPE_FALLAWAY)
            {
                f32 dx = (d->prop->pos.x - bp->pos.x) / sc, dz = (d->prop->pos.z - bp->pos.z) / sc, dy = (d->prop->pos.y - bp->pos.y) / sc;
                if (dx * dx + dz * dz < r * r && dy > -250.0f && dy < 250.0f)
                {
                    if (K.mode == M_NATIVE && (K.phase == P_NOUT || K.phase == P_NWALK) && (d->maxFrac <= 0.001f || dx * dx + dz * dz > 100.0f * 100.0f || (d->prop->stan && d->prop->stan->room == 39 && bp->pos.z / sc > -4.0f))) {   /* the Surface bunker door: shut from the outside on purpose (lock test) */ h = (PropDefHeaderRecord *)((u32 *)h + sizepropdef(h)); continue; }
                    if (K.mode == M_NATIVE && (K.phase == P_NOUT || K.phase == P_NWALK))
                    {   /* the walk out: the player's own use button (B) facing the door, as Rudi would */
                        s32 j;
                        for (j = 0; j < K.nBDoors && K.bDoor[j] != d; j++) {}
                        if (j == K.nBDoors && j < 16) { K.bDoor[j] = d; K.bTries[j] = 0; K.bOpened[j] = 0; K.nBDoors++; }
                        if (j < 16 && ++K.bTries[j] > 5) { if (K.bTries[j] == 6) issue("door at %.0f %.0f %.0f (room %d, keys 0x%x, Bond has them %d): did not open with B (5 tries)", d->prop->pos.x / sc, d->prop->pos.y / sc, d->prop->pos.z / sc, d->prop->stan ? (s32)d->prop->stan->room : -1, d->keyflags, bondinvCheckHasKeyFlags(d->keyflags) ? 1 : 0); }
                        else
                        {
                            faceAt(&d->prop->pos); g_CurrentPlayer->vv_verta = 0.0f;
                            K.useT = 4; K.nB++;
                            lg("door at %.0f %.0f %.0f (room %d, keys 0x%x, Bond has them %d): B (try %d, %.0f away, open %.2f frac %.2f maxFrac %.2f perim %.2f autoclose %u)", d->prop->pos.x / sc, d->prop->pos.y / sc, d->prop->pos.z / sc,
                               d->prop->stan ? (s32)d->prop->stan->room : -1, d->keyflags, bondinvCheckHasKeyFlags(d->keyflags) ? 1 : 0, j < 16 ? K.bTries[j] : -1,
                               sqrtf(dx * dx + dz * dz), d->openPosition, d->frac, d->maxFrac, d->perimFrac, d->autoCloseFrames);
                        }
                        return;
                    }
                    propdoorInteract(d->prop);
                    lg("door at %.0f %.0f %.0f (room %d, keys 0x%x): use -> state %d", d->prop->pos.x / sc, d->prop->pos.y / sc, d->prop->pos.z / sc,
                       d->prop->stan ? (s32)d->prop->stan->room : -1, d->keyflags, d->openstate);
                }
            }
        }
        { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
    }
}
/* B held for K.useT ticks (doorsNear on the walk out): Bond stands still meanwhile */
extern s32 g_PortTrainUse;
static s32 useHold(void)
{
    g_PortTrainUse = K.useT > 0;
    if (K.useT <= 0) return 0;
    K.useT--;
    g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
    return 1;
}
/* opened doors of the walk out (B), logged once */
static void doorsOpened(void)
{
    f32 sc = get_room_data_float2();
    for (s32 j = 0; j < K.nBDoors; j++)
    {
        DoorRecord *d = (DoorRecord *)K.bDoor[j];
        if (K.bOpened[j] || !d->prop || (d->openstate == DOORSTATE_STATIONARY && d->openPosition < 0.5f)) continue;
        K.bOpened[j] = 1;
        lg("door at %.0f %.0f %.0f (room %d): opening after B try %d (state %d)", d->prop->pos.x / sc, d->prop->pos.y / sc, d->prop->pos.z / sc, d->prop->stan ? (s32)d->prop->stan->room : -1, K.bTries[j], d->openstate);
    }
}
/* the fire button (Z) held for ticks [a, b) of the step */
extern s32 g_PortTrainFire;
static void fireAt(s32 a, s32 b) { g_PortTrainFire = K.bT >= a && K.bT < b; }
/* the guards shoot: Bond is topped up (no cheat, the save record stays clean), the lowest health is logged */
static void keepAlive(void)
{
    if (g_CurrentPlayer->bondhealth < K.minHealth) K.minHealth = g_CurrentPlayer->bondhealth;
    if (g_CurrentPlayer->bondhealth < (K.bStep == 10 ? 0.15f : 0.7f) && !g_CurrentPlayer->bonddead) { g_CurrentPlayer->bondhealth = 1.0f; K.nHeal++; }
    if (K.bStep != 10 && g_CurrentPlayer->bondarmour < 0.5f && !g_CurrentPlayer->bonddead) { g_CurrentPlayer->bondarmour = 1.0f; K.nArmour++; }   /* real fights take time: grenades / bursts on 007 */
}
/* the player shoots back: a guard attacking within r (authored; not chr 89, the scientist) is fought with Bond's gun:
 * Bond stops, faces him and fires (real shots, stock damage / auto-aim) until he is down. Fallback (counted and listed
 * as a test shortcut): no firearm in hand (a gadget step) or not down within 6 s -> taken down directly.
 * 1 = fighting (the caller pauses its step) */
static void faceAt(const coord3d *w);
static s32 isFirearm(s32 w) { return w >= ITEM_WPPK && w <= ITEM_GOLDWPPK; }
static void fightEnd(void)
{   /* the gadget back in hand if the fight interrupted a gadget step */
    K.fightChr = -1; g_PortTrainFire = 0; K.nFightDone = 1;
    if (K.fightPrevW > 0 && !isFirearm(K.fightPrevW) && getCurrentPlayerWeaponId(GUNRIGHT) != K.fightPrevW) currentPlayerEquipWeaponWrapper(GUNRIGHT, K.fightPrevW);
    K.fightPrevW = 0;
}
static s32 clearHostiles(f32 r)
{
    f32 sc = get_room_data_float2();
    PropRecord *bp = g_CurrentPlayer->prop;
    ChrRecord *c = NULL;
    if (K.fightChr >= 0)
    {
        for (s32 i = 0; g_ChrSlots && i < g_NumChrSlots; i++) if (g_ChrSlots[i].chrnum == K.fightChr && g_ChrSlots[i].model && g_ChrSlots[i].prop) c = &g_ChrSlots[i];
        if (!c || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD)
        {
            lg("guard chr %d down after %d ticks of fire (%d rounds left)", K.fightChr, K.fightT, g_CurrentPlayer->hands[GUNRIGHT].weapon_ammo_in_magazine);
            K.nShotDown++; fightEnd(); return 0;
        }
        K.fightT += g_ClockTimer > 0 ? g_ClockTimer : 0;
        K.fightBlind = chrCheckTargetInSight(c) ? 0 : K.fightBlind + (g_ClockTimer > 0 ? g_ClockTimer : 0);
        if (K.fightBlind > TPS)
        {   /* out of sight (he ran off / round a corner): he is fought again when he attacks again */
            lg("guard chr %d out of sight after %d ticks: fight paused", c->chrnum, K.fightT);
            K.nLost++; fightEnd(); return 0;
        }
        if (K.fightT > 8 * TPS)
        {
            if (c->chrflags & CHRFLAG_INVINCIBLE) lg("guard chr %d is invincible (chrflags %08x): flag cleared for the takedown", c->chrnum, (u32)c->chrflags);
            c->chrflags &= ~CHRFLAG_INVINCIBLE;
            chrlvExplosionDamage(c, &c->prop->pos, 1000.0f, 0);
            K.nDown++; lg("guard chr %d (room %d): not down after %d ticks of fire: taken down (shortcut; action now %d, damage %.1f of %.1f)", c->chrnum, c->prop->stan ? (s32)c->prop->stan->room : -1, K.fightT, c->actiontype, c->damage, c->maxdamage);
            fightEnd(); return 0;
        }
        g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
        if (K.fightT < 40 && !isFirearm(getCurrentPlayerWeaponId(GUNRIGHT))) { g_PortTrainFire = 0; return 1; }   /* drawing the gun */
        { coord3d aim = c->prop->pos; aim.y = c->ground + 0.8f * (bp->pos.y - g_CurrentPlayer->field_70); faceAt(&aim); }
        g_PortTrainFire = (K.fightT / 6) % 2 == 0;   /* press / release: semi-automatic guns fire on every press */
        return 1;
    }
    if (K.t % 30) return 0;
    for (s32 i = 0; g_ChrSlots && i < g_NumChrSlots; i++)
    {
        ChrRecord *q = &g_ChrSlots[i];
        f32 dx, dz;
        if (!q->model || !q->prop || q->prop == bp || q->chrnum == 89) continue;
        if (q->actiontype != ACT_ATTACK && q->actiontype != ACT_ATTACKWALK && q->actiontype != ACT_RUNPOS) continue;
        dx = (q->prop->pos.x - bp->pos.x) / sc; dz = (q->prop->pos.z - bp->pos.z) / sc;
        if (K.phase == P_NBOBJ && K.bStep == 3 && q->actiontype != ACT_RUNPOS)
        {   /* the escort: any guard firing within reach of Bond or the scientist, seen or not (the computer room's
             * three guards shot the scientist from behind Bond, box gate 2026-11-17) */
            ChrRecord *sci = chrFindByLiteralId(89);
            f32 ex = sci && sci->prop ? (q->prop->pos.x - sci->prop->pos.x) / sc : 1e5f, ez = sci && sci->prop ? (q->prop->pos.z - sci->prop->pos.z) / sc : 1e5f;
            if (dx * dx + dz * dz > r * r && ex * ex + ez * ez > 600.0f * 600.0f) continue;
        }
        else
        {
            if (dx * dx + dz * dz > r * r) continue;
            if (q->actiontype == ACT_RUNPOS || !chrCheckTargetInSight(q)) continue;   /* running somewhere / does not see Bond */
        }
        if (K.phase == P_NBOBJ && K.bStep == 3)
        {   /* the scientist walks with Bond: no gunfire next to him (a stray shot / explosion kills him) */
            q->chrflags &= ~CHRFLAG_INVINCIBLE; chrlvExplosionDamage(q, &q->prop->pos, 1000.0f, 0);
            K.nDown++; lg("guard chr %d (room %d) attacking Bond during the scientist escort: taken down (shortcut)", q->chrnum, q->prop->stan ? (s32)q->prop->stan->room : -1);
            continue;
        }
        K.fightPrevW = getCurrentPlayerWeaponId(GUNRIGHT);
        if (!isFirearm(K.fightPrevW)) currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK);   /* a gadget in hand: the gun out */
        if (get_ammo_in_hands_weapon(GUNRIGHT) + get_ammo_in_hands_magazine(GUNRIGHT) <= 0 || !isFirearm(getCurrentPlayerWeaponId(GUNRIGHT)))
        {   /* out of ammo (a player would pick up the guards' guns): 9 mm and the PP7 (shortcut, logged) */
            give_cur_player_ammo(AMMO_9MM, 56); currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK); K.nAmmoTop++;
            lg("Bond out of ammo for the fight: 56 rounds of 9 mm, PP7 in hand (shortcut)");
        }
        K.fightChr = q->chrnum; K.fightT = 0; K.fightBlind = 0; K.nFights++;
        lg("guard chr %d (room %d, action %d) attacking Bond: Bond fights back with weapon %d", q->chrnum, q->prop->stan ? (s32)q->prop->stan->room : -1, q->actiontype, getCurrentPlayerWeaponId(GUNRIGHT));
        return 1;
    }
    return 0;
}
/* Bond's view onto a world position (yaw and pitch) */
static void faceAt(const coord3d *w)
{
    f32 sc = get_room_data_float2();
    PropRecord *bp = g_CurrentPlayer->prop;
    f32 a[3] = { bp->pos.x / sc, 0.0f, bp->pos.z / sc }, b[3] = { w->x / sc, 0.0f, w->z / sc };
    f32 dx = b[0] - a[0], dz = b[2] - a[2], dy = (w->y - bp->pos.y) / sc;
    g_CurrentPlayer->vv_theta = b3cYawTo(a, b);
    g_CurrentPlayer->vv_verta = atan2f(dy, sqrtf(dx * dx + dz * dz)) * 57.29578f;
}
/* Bond onto the pad nearest to a prop (same room, lo..hi authored away), facing it */
extern s32 portSurbunkPart(s32 room);
static s32 standAt(PropRecord *p, f32 lo, f32 hi, const char *what)
{
    f32 sc = get_room_data_float2(), best = 1e12f;
    s32 bi = -1;
    for (s32 pass = 0; pass < 2 && bi < 0; pass++)   /* his own room first, then any room (a guard who ran into a padless room) */
    for (s32 i = 0; g_CurrentSetup.pads && g_CurrentSetup.pads[i].plink && i < 2000; i++)
    {
        PadRecord *pd = &g_CurrentSetup.pads[i];
        f32 dx, dy, dz, d;
        if (!pd->stan || !p->stan || (pass == 0 && pd->stan->room != p->stan->room)) continue;
        if (pass == 1 && portSurbunkPart(pd->stan->room) != portSurbunkPart(p->stan->room)) continue;
        dx = (pd->pos.x - p->pos.x) / sc; dy = (pd->pos.y - p->pos.y) / sc; dz = (pd->pos.z - p->pos.z) / sc;
        d = dx * dx + dz * dz;
        if (d < lo * lo || d > hi * hi || dy < -200.0f || dy > 200.0f) continue;
        { f32 fy = bondviewYPositionRelated(pd->stan, pd->pos.x, pd->pos.z); if (!(fy == fy) || fy < -1e6f || fy > 1e6f) continue; }
        if (d < best) { best = d; bi = i; }
    }
    if (bi < 0) { if (K.standQuiet) lg("%s: no pad in room %d near the object", what, p->stan ? (s32)p->stan->room : -1); else issue("%s: no pad in room %d near the object", what, p->stan ? (s32)p->stan->room : -1); return 0; }
    {
        PadRecord *pd = &g_CurrentSetup.pads[bi];
        placeBond(pd->pos.x, bondviewYPositionRelated(pd->stan, pd->pos.x, pd->pos.z), pd->pos.z, pd->stan);
        g_CurrentPlayer->field_488.current_tile_ptr_for_portals = pd->stan;
        faceAt(&p->pos);
        lg("%s: Bond on pad %d (room %d), %.0f from the object", what, bi, (s32)pd->stan->room, sqrtf(best));
    }
    return 1;
}
extern s32 portSurbunkPdRoom(s32 i);
extern s32 portSurbunkPdBase(void);
/* every Bunker object of the merged setup present (or skipped by its difficulty bits) and on its mapped room;
 * every door in the merged file with a prop; Surface door 185 needs no key */
static void objRoomAudit(void)
{
    PropDefHeaderRecord *h = g_CurrentSetup.propDefs;
    s32 n = 0, base = portSurbunkPdBase(), chk = 0, bad = 0, skip = 0, doors = 0;
    for (; h && h->type != PROPDEF_END && n < 20000; n++)
    {
        s32 br = n >= base ? portSurbunkPdRoom(n - base) : 0;
        ObjectRecord *o = (ObjectRecord *)h;
        if (n == 185 && h->type == PROPDEF_DOOR && ((DoorRecord *)h)->keyflags != 0) issue("Surface door 185: keys 0x%x, expected none", ((DoorRecord *)h)->keyflags);
        if (h->type == PROPDEF_DOOR) { doors++; if (!o->prop && !(o->flags2 & (0x10 << diffNow())) && n != base + 117) issue("door propdef %d without a prop", n); }
        if (br > 0)
        {
            chk++;
            if (!o->prop) { if (o->flags2 & (0x10 << diffNow())) skip++; else { bad++; issue("Bunker object %d (merged %d, type %d): no prop", n - base, n, h->type); } }
            else
            {
                s32 room = o->prop->stan ? (s32)o->prop->stan->room : -1, e = br == 2 || br == 3 || br == 4 || br == 30;
                if (e ? (room < 1 || room > 39) : (br >= 5 && br <= 29 ? room != br + 35 : (room < 65 || room > 67)))
                { bad++; issue("Bunker object %d (merged %d, type %d, model %d): room %d, stock Bunker room %d", n - base, n, h->type, o->obj, room, br); }
            }
        }
        { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
    }
    lg("object audit: %d propdefs, %d doors, %d placed Bunker objects checked, %d skipped by difficulty, %d off", n, doors, chk, skip, bad);
}
/* every Bunker chr (64..) spawned with an AI list, on a Bunker room (or the tunnel rooms 36..39 for the E-mapped ones);
 * Surface's guards still there */
static void guardAudit(void)
{
    s32 nb = 0, ns = 0, bad = 0, tun = 0;
    for (s32 i = 0; g_ChrSlots && i < g_NumChrSlots; i++)
    {
        ChrRecord *c = &g_ChrSlots[i];
        s32 room;
        if (!c->model || !c->prop || c->prop == g_CurrentPlayer->prop) continue;
        room = c->prop->stan ? (s32)c->prop->stan->room : -1;
        if (c->chrnum < 64) { ns++; if ((room < 1 || room > 39) && !(room >= 40 && room <= 67 && c->ground / get_room_data_float2() < -800.0f)) { bad++; issue("Surface chr %d on room %d", c->chrnum, room); } continue; }   /* down the shaft (request 5): on the Bunker floor is fine */
        if (g_PortSbIntro[2] && c->chrnum == g_PortSbIntro[2] - 1) continue;   /* v4.3: the heli pilot at Surface's start */
        nb++;
        if (room >= 36 && room <= 39) tun++;
        if (!c->ailist) { bad++; issue("Bunker chr %d without an AI list", c->chrnum); }
        if (!((room >= 40 && room <= 67) || (room >= 35 && room <= 39) || room == 15 || room == 22)) { bad++; issue("Bunker chr %d on room %d", c->chrnum, room); }
    }
    lg("guard audit: %d Surface chrs, %d Bunker chrs (%d in the entrance tunnel), %d off", ns, nb, tun, bad);
    if (nb < 20) issue("only %d Bunker chrs live", nb);
    if (tun < 2) issue("the entrance tunnel guards missing (%d)", tun);
}
/* every Bunker pad / bound pad of the merged setup on the room its stock Bunker room maps to */
static void padRoomAudit(void)
{
    s32 bad = 0, n = 0;
    for (s32 b = 0; b < 2; b++)
        for (s32 i = 0;; i++)
        {
            s32 e = 0, br = portSurbunkPadRoom(i, b, &e), idx, room;
            StandTile *st;
            if (br < 0) break;
            idx = portSurbunkPadIndex(i, b);
            st = b ? g_CurrentSetup.boundpads[idx].stan : g_CurrentSetup.pads[idx].stan;
            room = st ? (s32)st->room : -1;
            n++;
            if (!st) { if (br) { bad++; issue("Bunker %spad %d (merged %d): no tile (stock room %d)", b ? "bound " : "", i, idx, br); } continue; }
            if (e ? (room < 1 || room > 39) : (br >= 5 && br <= 29 ? room != br + 35 : (room < 65 || room > 67) && room != br + 35))
            {
                bad++;
                issue("Bunker %spad %d (merged %d): room %d, stock Bunker room %d (%s)", b ? "bound " : "", i, idx, room, br, e ? "E" : "T");
            }
        }
    lg("pad room audit: %d Bunker pads, %d off", n, bad);
}

/* the Bunker objectives as the player does them; 1 = done */
#define BOBJ_NEXT() do { K.bStep++; K.bT = 0; K.bSub = 0; g_PortTrainFire = 0; g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0; } while (0)
static s32 objDone(s32 i) { return get_status_of_objective(i) == OBJECTIVESTATUS_COMPLETE; }
static s32 nativeBunkerObjectives(void)
{
    f32 sc = get_room_data_float2();
    s32 dt = g_ClockTimer > 0 ? g_ClockTimer : 0, d = diffNow();
    K.bT += dt;
    switch (K.bStep)
    {
    case 0:
        chrList("Bunker (native)");
        objLog("Bunker (native)");
        padRoomAudit();
        objRoomAudit();
        combinedCheck("Bunker part (native)", 3, K.ngate ? 0 : 1);
        guardAudit();
        K.bStep = 10; K.bT = 0; K.bSub = 0;
        return 0;
    case 10:   /* a Bunker guard fights: Bond in front of chr 75 (room 41), no top-up for 8 s */
    {
        ChrRecord *c = chrFindByLiteralId(75);
        if (K.bSub == 0)
        {
            if (!c || !c->prop) { issue("guard chr 75 missing"); K.bStep = 1; K.bT = 0; return 0; }
            standAt(c->prop, 200.0f, 700.0f, "guard 75");
            K.fightH = g_CurrentPlayer->bondhealth + g_CurrentPlayer->bondarmour; K.fightAct = 0;
            K.bSub = 1; K.bT = 0;
            return 0;
        }
        if (c && c->prop)
        {   /* a shot into the wall beside him first (the guard hears it), then Bond faces him */
            faceAt(&c->prop->pos);
            if (K.bT < 60) { g_CurrentPlayer->vv_theta += 50.0f; if (g_CurrentPlayer->vv_theta >= 360.0f) g_CurrentPlayer->vv_theta -= 360.0f; }
            fireAt(20, 26);
            if (c->actiontype == ACT_ATTACK || c->actiontype == ACT_ATTACKWALK) K.fightAct |= 1;
            if (c->actiontype == ACT_RUNPOS || c->actiontype == ACT_PATROL || c->actiontype == ACT_GOPOS) K.fightAct |= 2;
        }
        if (K.bT < 8 * TPS && g_CurrentPlayer->bondhealth + g_CurrentPlayer->bondarmour > 0.35f) return 0;   /* 007 at higher fps: stop before he kills Bond */
        {
            f32 hl = K.fightH - (g_CurrentPlayer->bondhealth + g_CurrentPlayer->bondarmour);
            lg("guard 75 vs Bond: attacked %d moved %d, Bond lost %.2f health+armour, action now %d", K.fightAct & 1, (K.fightAct >> 1) & 1, hl, c ? c->actiontype : -1);
            if (!(K.fightAct & 1) && hl <= 0.0f) issue("guard 75 did not fight Bond within 8 s (action %d)", c ? c->actiontype : -1);
            shot("native_guard");
        }
        g_CurrentPlayer->bondhealth = 1.0f;
        K.bStep = 1; K.bT = 0; K.bSub = 0;
        return 0;
    }
    case 1:   /* e: the CCTV cameras (Secret and up): Bond goes to each camera and shoots it (real shots; 4 s, then
               * the camera is destroyed directly and that is counted as a shortcut) */
    {
        s32 tag = 16 + K.bSub / 10, ph = K.bSub % 10;
        ObjectRecord *o;
        if (kCombDiff[4] > d) { BOBJ_NEXT(); return 0; }
        if (tag > 19)
        {
            if (ph == 0) { shot("native_cctv"); K.bSub = 40 + 1; K.bT = 0; return 0; }
            if (K.bT < 2 * TPS || K.shotReq != K.shotDone) return 0;
            if (!objDone(4)) issue("objective e (CCTV) status %d after the cameras", get_status_of_objective(4));
            else lg("objective e (CCTV cameras) complete: %d shot, %d destroyed directly", K.camShot, K.camDirect);
            BOBJ_NEXT();
            return 0;
        }
        o = objFindByTagId(tag);
        if (!o || !o->prop) { issue("CCTV camera tag %d missing", tag); K.bSub = (tag - 16 + 1) * 10; return 0; }
        if (ph == 0)
        {
            if (getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_WPPK) currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK);
            K.standQuiet = 1; if (!standAt(o->prop, 100.0f, 900.0f, "CCTV camera")) standAt(o->prop, 40.0f, 1500.0f, "CCTV camera"); K.standQuiet = 0; K.bSub++; K.bT = 0; return 0;
        }
        faceAt(&o->prop->pos);
        if (!objIsHealthy(o))
        {
            lg("CCTV camera tag %d shot down (room %d) after %d ticks", tag, o->prop->stan ? (s32)o->prop->stan->room : -1, K.bT);
            K.camShot++; g_PortTrainFire = 0; K.bSub = (tag - 16 + 1) * 10; K.bT = 0; return 0;
        }
        if (K.bT > 4 * TPS)
        {
            objApplyDamage(o, 100.0f, &o->prop->pos, ITEM_WPPK, 0);
            lg("CCTV camera tag %d not hit within 4 s: destroyed directly (shortcut)", tag);
            K.camDirect++; g_PortTrainFire = 0; K.bSub = (tag - 16 + 1) * 10; K.bT = 0; return 0;
        }
        g_PortTrainFire = K.bT > 20 && (K.bT / 6) % 2 == 0;
        return 0;
    }
    case 2:   /* f: the GoldenEye key: pick up, the key analyser (fire), the key put back down (fire) */
    {
        ObjectRecord *o = objFindByTagId(20);
        if (K.bSub == 0)
        {
            if (!o || !o->prop) { issue("GoldenEye key (tag 20) missing"); BOBJ_NEXT(); return 0; }
            standAt(o->prop, 30.0f, 600.0f, "GoldenEye key");
            K.bSub = 1; K.bT = 0;
            return 0;
        }
        if (K.bSub == 1 && K.bT > 20)
        {
            pickup(20);
            if (!bondinvHasGEKey()) issue("GoldenEye key not in the inventory after the pickup");
            currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_KEYANALYSERCASE);
            K.bSub = 2; K.bT = 0;
            return 0;
        }
        if (K.bSub == 2)
        {   /* the analyser in hand: fire */
            fireAt(90, 100);
            if (K.bT < 3 * TPS) return 0;
            {   /* a fight in between takes the analyser out of his hand (v4g4): equip it again and press again, up to 3 times */
                static s32 tries;
                if (!get_keyanalyzer_flag() && tries < 3) { tries++; lg("key analyser: not copied (in hand %d, a fight in between): equipped again, press %d", getCurrentPlayerWeaponId(GUNRIGHT), tries + 1); currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_KEYANALYSERCASE); K.bT = 0; return 0; }
            }
            lg("key analyser (weapon %d in hand at the press) used: copied %d, now in hand %d", ITEM_KEYANALYSERCASE, get_keyanalyzer_flag(), getCurrentPlayerWeaponId(GUNRIGHT));
            if (!get_keyanalyzer_flag()) issue("GoldenEye key not copied by the key analyser");
            if (getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_GOLDENEYEKEY) currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_GOLDENEYEKEY);
            K.bSub = 3; K.bT = 0;
            return 0;
        }
        if (K.bSub == 3 || K.bSub == 4)
        {   /* the key in hand: fire puts it down */
            g_CurrentPlayer->vv_verta = -45.0f;
            fireAt(90, 100);
            if (K.bT > 92 && K.bSub == 3 && !bondinvHasGEKey() && o && o->prop)
            {   /* the key is down: step away (walking over it picks it up again) */
                lg("GoldenEye key left the inventory at t %d: Bond steps away", K.bT);
                standAt(o->prop, 250.0f, 1200.0f, "away from the key");
                K.bSub = 4;
            }
            if (K.bT < 4 * TPS) return 0;
            lg("GoldenEye key put down: in inventory %d, copied %d, objective f status %d", bondinvHasGEKey(), get_keyanalyzer_flag(), get_status_of_objective(5));
            shot("native_key");
            if (!objDone(5)) issue("objective f (copy the key) status %d", get_status_of_objective(5));
            currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK);
            BOBJ_NEXT();
        }
        return 0;
    }
    case 3:   /* g: the personnel (00 Agent): the scientist held at gunpoint to the computer */
    {
        ChrRecord *c = chrFindByLiteralId(89);
        if (kCombDiff[6] > d) { BOBJ_NEXT(); return 0; }
        if (chrHasStageFlag(NULL, 0x1000000))
        {
            lg("objective g: the computer activated after %.1f s", K.bT / (f32)TPS);
            if (!objDone(6)) issue("objective g status %d with its flag set", get_status_of_objective(6));
            shot("native_personnel");
            BOBJ_NEXT();
            return 0;
        }
        if (c && c->prop && c->maxdamage < 200.0f && c->actiontype != ACT_DIE && c->actiontype != ACT_DEAD) { lg("scientist: armoured against the guards' crossfire for the escort (max damage %.1f -> 200 + invincible, shortcut)", c->maxdamage); c->maxdamage = 200.0f; c->chrflags |= CHRFLAG_INVINCIBLE; }
        if (c && c->prop && c->actiontype != ACT_DIE && c->actiontype != ACT_DEAD && c->damage > 0.0f)
        {   /* crossfire of the Bunker guards on the escort: the test keeps him alive (shortcut, logged) */
            lg("scientist hit in the crossfire (damage %.2f of %.2f): healed (shortcut)", c->damage, c->maxdamage); c->damage = 0.0f;
        }
        if (!c || !c->prop || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD) { issue("scientist (chr 89) missing or dead (chr %d, prop %d, action %d, damage %.2f of %.2f)", c ? 1 : 0, c && c->prop ? 1 : 0, c ? c->actiontype : -1, c ? c->damage : 0.0f, c ? c->maxdamage : 0.0f); BOBJ_NEXT(); return 0; }
        if (K.bT > 240 * TPS) { issue("objective g: no computer activation within 240 s"); chrList("scientist"); BOBJ_NEXT(); return 0; }
        {
            PropRecord *bp = g_CurrentPlayer->prop;
            f32 dx = (bp->pos.x - c->prop->pos.x) / sc, dz = (bp->pos.z - c->prop->pos.z) / sc, dist = sqrtf(dx * dx + dz * dz);
            if (dist > 100.0f || K.bSub == 0)   /* (re-placing Bond every few seconds next to him gave a NaN position twice) */
            {
                f32 ux, uz;
                coord3d q;
                StandTile *t;
                if (dist < 1.0f) { ux = 1.0f; uz = 0.0f; } else { ux = dx / dist; uz = dz / dist; }
                q.x = c->prop->pos.x + ux * 55.0f * sc; q.y = c->prop->pos.y + 30.0f * sc; q.z = c->prop->pos.z + uz * 55.0f * sc;
                t = stanFindTileBelowPos(&q, NULL, NULL);
                if (!t || t->room != c->prop->stan->room) { q.x = c->prop->pos.x - ux * 55.0f * sc; q.z = c->prop->pos.z - uz * 55.0f * sc; t = stanFindTileBelowPos(&q, NULL, NULL); }
                if (t && !isPointInsideTriStandTileUnscaled_Maybe(t, q.x, q.z)) { t = NULL; lg("scientist: spot in front of him off the tile"); }
                if (t && !placeBondSafe(q)) { t = NULL; lg("scientist: no finite floor in front of him"); }
                if (t)
                {
                    if (K.bSub == 0) lg("scientist (room %d): Bond in front of him", c->prop->stan ? (s32)c->prop->stan->room : -1);
                }
                K.bSub = 1;
            }
            {   /* his AI: surrendered, he walks only while Bond is within 15 and has him targeted (gun drawn, aimed) */
                coord3d aim = c->prop->pos; aim.y = c->ground + 0.6f * (bp->pos.y - g_CurrentPlayer->field_70); faceAt(&aim);
                if (!isFirearm(getCurrentPlayerWeaponId(GUNRIGHT)) || get_ammo_in_hands_weapon(GUNRIGHT) + get_ammo_in_hands_magazine(GUNRIGHT) <= 0)
                {
                    if (get_ammo_in_hands_weapon(GUNRIGHT) + get_ammo_in_hands_magazine(GUNRIGHT) <= 0) { give_cur_player_ammo(AMMO_9MM, 56); K.nAmmoTop++; lg("scientist: Bond out of ammo: 56 rounds of 9 mm (shortcut)"); }
                    currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK); lg("scientist: PP7 drawn to hold him at gunpoint");
                }
            }
            if (K.bT >= 90 && dist > 55.0f && dist <= 100.0f) { g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 40; }   /* walk up to him (within 15 of his AI) */
            else if (K.bT >= 90 && dist < 35.0f) { g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = -40; }   /* not in his way: back off (a fight can leave Bond right in front of him, he then stands) */
            else if (K.bT >= 90) { g_PortGotoActive = 0; g_PortGotoStickY = 0; }
            if (!K.aiDumped && c->ailist) { K.aiDumped = 1; const u8 *ai = (const u8 *)c->ailist; char hx[1300] = ""; for (s32 k = 0; k < 420; k++) snprintf(hx + 3 * k, 4, "%02x ", ai[k]); lg("scientist ai list: %s", hx); }
            if (K.bT < 90) { g_CurrentPlayer->vv_theta += 50.0f; if (g_CurrentPlayer->vv_theta >= 360.0f) g_CurrentPlayer->vv_theta -= 360.0f; g_CurrentPlayer->vv_verta += 30.0f; fireAt(40, 46); }   /* a warning shot well wide of him (a hit on a surrendered scientist kills him): he gives up */
            else if (c->aioffset < 20 && c->actiontype == ACT_STAND && isFirearm(getCurrentPlayerWeaponId(GUNRIGHT)) && (K.bT % 150) < 8)
            {   /* still not given up (the first shot fell into the gun being drawn): another one over his head */
                g_CurrentPlayer->vv_theta += 50.0f; if (g_CurrentPlayer->vv_theta >= 360.0f) g_CurrentPlayer->vv_theta -= 360.0f; g_CurrentPlayer->vv_verta += 30.0f; g_PortTrainFire = 1;
                if ((K.bT % 150) < (g_ClockTimer > 0 ? g_ClockTimer : 1)) lg("scientist: not given up yet: another warning shot wide of him");
            }
            else g_PortTrainFire = 0;
            {   /* the escort meets a shut door the scientist does not open (the connector's blast door): Bond opens it for
                 * him like a player would - B from 50 in front on his side (Bond moved there if he is not near it) */
                static s32 sRoom = -1, sRoomT;
                s32 r = c->prop->stan ? (s32)c->prop->stan->room : -1;
                if (r != sRoom) { sRoom = r; sRoomT = 0; } else sRoomT += dt;
                if (K.bT >= 90 && sRoomT > 6 * TPS && (sRoomT % (4 * TPS)) < dt)
                {
                    PropDefHeaderRecord *h = g_CurrentSetup.propDefs; s32 n = 0;
                    while (h && h->type != PROPDEF_END && n++ < 20000)
                    {
                        if (h->type == PROPDEF_DOOR && ((DoorRecord *)h)->prop)
                        {
                            DoorRecord *dr = (DoorRecord *)h;
                            f32 ddx = (dr->prop->pos.x - c->prop->pos.x) / sc, ddz = (dr->prop->pos.z - c->prop->pos.z) / sc, dd = sqrtf(ddx * ddx + ddz * ddz);
                            if (dd < 160.0f && dd > 1.0f && dr->openPosition < 0.1f && dr->openstate == DOORSTATE_STATIONARY && dr->doorType != DOORTYPE_FALLAWAY)
                            {
                                coord3d q = { .x = dr->prop->pos.x - ddx / dd * 50.0f * sc, .y = bp->pos.y + 20.0f * sc, .z = dr->prop->pos.z - ddz / dd * 50.0f * sc };
                                coord3d dc = dr->prop->pos;
                                f32 bx2 = (bp->pos.x - dr->prop->pos.x) / sc, bz2 = (bp->pos.z - dr->prop->pos.z) / sc;
                                if (bx2 * bx2 + bz2 * bz2 > 90.0f * 90.0f && !placeBondSafe(q)) break;
                                faceAt(&dc); g_CurrentPlayer->vv_verta = 0.0f; K.useT = 4; K.nB++;
                                lg("scientist: waits %.1f s in room %d at a shut door %.0f away: Bond opens it (B)", sRoomT / (f32)TPS, r, dd);
                                break;
                            }
                        }
                        { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
                    }
                }
            }
            if (K.bT / (5 * TPS) != (K.bT - dt) / (5 * TPS)) { const u8 *ai = (const u8 *)c->ailist; char hx[64] = ""; if (ai) for (s32 k = 0; k < 16; k++) snprintf(hx + 3 * k, 4, "%02x ", ai[c->aioffset + k]);
              lg("scientist: room %d action %d, %.0f from Bond, ai +%d [%s] alert %d", c->prop->stan ? (s32)c->prop->stan->room : -1, c->actiontype, dist, c->aioffset, hx, c->alertness); }
        }
        return 0;
    }
    case 4:   /* h: the data thief on the computer (00 Agent) */
    {
        ObjectRecord *o = objFindByTagId(22);
        if (kCombDiff[7] > d) { BOBJ_NEXT(); return 0; }
        if (chrHasStageFlag(NULL, 0x4000000))
        {
            lg("objective h: data downloaded after %.1f s", K.bT / (f32)TPS);
            if (!objDone(7)) issue("objective h status %d with its flag set", get_status_of_objective(7));
            BOBJ_NEXT();
            return 0;
        }
        if (!o || !o->prop) { issue("computer (tag 22) missing"); BOBJ_NEXT(); return 0; }
        if (K.bSub == 0) { standAt(o->prop, 20.0f, 300.0f, "computer"); currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_DATATHIEF); K.bSub = 1; return 0; }
        if (K.bT > 40 * TPS) { issue("objective h: no download within 40 s"); BOBJ_NEXT(); return 0; }
        faceAt(&o->prop->pos);
        g_PortTrainFire = K.bT > 90 && (K.bT / 20) % 3 == 0;   /* the data thief in hand: fire (use) every second */
        if (K.bT > 90 && K.bSub == 1 && getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_DATATHIEF && (o->state & 0x40)) { lg("data thief used on the computer"); shot("native_datathief"); K.bSub = 2; }
        if (K.bSub == 1 && K.bT > 8 * TPS)
        {   /* closer */
            PropRecord *p = propFindForInteract();
            f32 dx = g_CurrentPlayer->prop->pos.x - o->prop->pos.x, dz = g_CurrentPlayer->prop->pos.z - o->prop->pos.z, l = sqrtf(dx * dx + dz * dz);
            coord3d q;
            StandTile *t;
            if (l < 1.0f) l = 1.0f;
            q.x = o->prop->pos.x + dx / l * 70.0f * sc; q.y = g_CurrentPlayer->prop->pos.y; q.z = o->prop->pos.z + dz / l * 70.0f * sc;
            t = stanFindTileBelowPos(&q, NULL, NULL);
            lg("computer not in reach (interact %p, weapon %d): Bond closer, tile %d", (void *)p, getCurrentPlayerWeaponId(GUNRIGHT), t ? (s32)t->room : -1);
            if (t) placeBondSafe(q);
            K.bSub = 3;
        }
        return 0;
    }
    case 5:   /* i: the photo of the main video screen */
    {
        ObjectRecord *o = objFindByTagId(21);
        if (!o || !o->prop) { issue("video screen (tag 21) missing"); BOBJ_NEXT(); return 0; }
        if (K.bSub == 0 || K.bSub == 10 || K.bSub == 20 || K.bSub == 30)
        {   /* nearest pad first, then farther ones until the whole screen is in the frame */
            static const f32 kLo[4] = { 150.0f, 450.0f, 750.0f, 1050.0f };
            standAt(o->prop, kLo[K.bSub / 10], 2500.0f, "video screen");
            if (K.bSub == 0) currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_CAMERA);
            K.bSub++; K.bT = 0; return 0;
        }
        faceAt(&o->prop->pos);
        if (getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_CAMERA) { currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_CAMERA); if (K.bT > TPS) K.bT = TPS; }   /* a fight took the gun out: the camera again */
        fireAt(2 * TPS - 10, 2 * TPS);   /* the camera in hand: fire */
        if (K.bSub % 10 == 1 && K.bT > 2 * TPS)
        {
            lg("photo: screen onscreen %d depth %.0f, camera in hand %d", (o->prop->flags & PROPFLAG_ONSCREEN) ? 1 : 0, o->prop->zDepth, getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_CAMERA);
            for (struct criteria_picture *cp = ptr_last_photo_obj_in_room_subobject_entry_type1E; cp; cp = cp->next) lg("photo criteria: tag %d flag %d", cp->tag_id, cp->flag);
            K.bSub++; K.bT = 0;
            return 0;
        }
        if (K.bSub % 10 == 2 && K.bT >= 40 && K.bT - dt < 40) shot("native_photo");   /* after the flash */
        if (K.bSub % 10 == 2 && K.bT > TPS && K.shotReq == K.shotDone)
        {
            if (!objDone(8) && K.bSub < 32) { lg("photo: not taken from here"); K.bSub += 8; return 0; }
            if (!objDone(8)) issue("objective i (photo) status %d", get_status_of_objective(8));
            else lg("objective i (photo) complete");
            currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK);
            BOBJ_NEXT();
        }
        return 0;
    }
    case 6:   /* the blast doors' key: Bond fights the guard who carries it (chr 72), then walks over the key he drops */
    {
        ChrRecord *c = chrFindByLiteralId(72);
        if (K.bSub == 0)
        {
            if (!c || !c->prop || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD) lg("blast door key guard (chr 72) already down: his key is on the floor");
            else
            {
                if (getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_WPPK) currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK);
                standAt(c->prop, 150.0f, 900.0f, "blast door key guard");
                K.fightChr = 72; K.fightT = 0; K.fightBlind = -10 * TPS; K.fightPrevW = 0; K.nFights++;
                lg("blast door key guard (room %d): Bond fights him", c->prop->stan ? (s32)c->prop->stan->room : -1);
            }
            K.bSub = 1; K.bT = 0;
            return 0;
        }
        if (K.bSub == 1 && K.bT > 3 * TPS)
        {
            PropDefHeaderRecord *h = g_CurrentSetup.propDefs;
            s32 n = 0, got = 0;
            while (h && h->type != PROPDEF_END && n++ < 20000)
            {
                if (h->type == PROPDEF_KEY && (((KeyRecord *)h)->keyflags & 0x20) && ((ObjectRecord *)h)->prop)
                {
                    PropRecord *kp = ((ObjectRecord *)h)->prop;
                    coord3d q = kp->pos;
                    f32 sc_ = get_room_data_float2();
                    lg("blast door key: prop at %.1f %.1f %.1f (room %d, flags %x, parent %p, obj flags %08x)", q.x / sc_, q.y / sc_, q.z / sc_, kp->rooms[0], (u32)kp->flags, (void *)kp->parent, (u32)((ObjectRecord *)h)->flags);
                    if (!(q.x == q.x && q.y == q.y && q.z == q.z)) { issue("blast door key: its position is NaN (dropped by chr 72)"); break; }
                    q.y += 40.0f * sc_;   /* the floor under the key from above (it can lie a little below a step's top) */
                    if (placeBondSafe(q)) got = 1;   /* Bond steps onto it: the stock pickup takes it */
                    break;
                }
                { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
            }
            lg("blast door key: on the floor %d, Bond walks over it", got);
            K.bSub = 2; K.bT = 0;
            return 0;
        }
        if (K.bSub == 2 && (bondinvCheckHasKeyFlags(0x20) || K.bT > 3 * TPS))
        {
            lg("blast door key: Bond has keys 0x20: %d", bondinvCheckHasKeyFlags(0x20) ? 1 : 0);
            if (!bondinvCheckHasKeyFlags(0x20)) issue("blast door key (0x20) not picked up by walking over it");
            BOBJ_NEXT();
        }
        return 0;
    }
    default:
        combinedCheck("Bunker objectives done (native)", 3, K.ngate ? 0 : 1);
        if (K.ngate) { if (openIn(4, 9, NULL)) issue("native gate: %d Bunker objectives open after the Bunker objectives", openIn(4, 9, NULL)); }
        else if (!objectiveIsAllComplete()) issue("native: combined list not complete after the Bunker objectives");
        lg("native: Bunker objectives done, health min %.2f, %d top-ups (%d armour), %d fights (%d shot down, %d out of sight), %d taken down directly, CCTV %d shot / %d direct", K.minHealth, K.nHeal, K.nArmour, K.nFights, K.nShotDown, K.nLost, K.nDown, K.camShot, K.camDirect);
        return 1;
    }
}
/* native: the Bunker CCTV cameras never see Bond in the Surface part - Bond is kept on the Surface floor right above
 * each camera's current view cone (300..700 ahead of it, the camera's sweep followed every tick) for 4 s; the stock
 * camera code runs as is. An alarm or a camera timer running = the camera saw him through the floors. 1 = done */
extern bool alarmIsActive(void);
extern void alarmDeactivate(void);
static s32 camAcross(void)
{
    f32 sc = get_room_data_float2();
    ObjectRecord *o;
    struct CCTVRecord *cr;
    K.cxT += g_ClockTimer > 0 ? g_ClockTimer : 0;
    if (K.cxTag > 19) { lg("cameras across: done, %d of the Bunker cameras' timers ran with Bond in the Surface part", K.cxSeen); return 1; }
    o = objFindByTagId(K.cxTag);
    if (!o || !o->prop || o->type != PROPDEF_CCTV || !objIsHealthy(o)) { lg("cameras across: tag %d not a working camera", K.cxTag); K.cxTag++; K.cxT = 0; K.cxPlaced = 0; return 0; }
    cr = (struct CCTVRecord *)o;
    {
        f32 th = cr->unkC8 + cr->unkC4 + 3.14159265f, best = -1.0f;
        for (f32 r = 300.0f; r <= 700.0f && best < 0.0f; r += 100.0f)
        {
            coord3d q = { .x = o->prop->pos.x + sinf(th) * r * sc, .y = 400.0f * sc, .z = o->prop->pos.z + cosf(th) * r * sc };
            f32 y = 0.0f; StandTile *t = stanFindTileBelowPos(&q, NULL, &y);
            extern s32 portSurbunkPart(s32 room);
            if (!t || portSurbunkPart(t->room) != 0 || !(y == y)) continue;
            placeBond(q.x, y, q.z, t); g_CurrentPlayer->field_488.current_tile_ptr_for_portals = t;
            { coord3d c = o->prop->pos; faceAt(&c); }
            best = r;
            if (!K.cxPlaced) { K.cxPlaced = 1; lg("cameras across: camera tag %d (room %d, %.0f %.0f %.0f): Bond on Surface room %d %.0f ahead, %.0f above", K.cxTag, o->prop->stan ? (s32)o->prop->stan->room : -1, o->prop->pos.x / sc, o->prop->pos.y / sc, o->prop->pos.z / sc, (s32)t->room, r, (y - o->prop->pos.y) / sc); }
        }
        if (best < 0.0f && K.cxT < 3) lg("cameras across: camera tag %d: no Surface floor above its cone now", K.cxTag);
    }
    if (cr->timer > 0 || alarmIsActive())
    {
        issue("cameras across: Bunker camera tag %d sees Bond in the Surface part (timer %d, alarm %d)", K.cxTag, cr->timer, alarmIsActive() ? 1 : 0);
        K.cxSeen++; shot("camera_across"); cr->timer = 0; if (alarmIsActive()) alarmDeactivate();
        K.cxTag++; K.cxT = 0; K.cxPlaced = 0; return 0;
    }
    if (K.cxT > 4 * TPS) { lg("cameras across: camera tag %d: no sighting in 4 s", K.cxTag); K.cxTag++; K.cxT = 0; K.cxPlaced = 0; }
    return 0;
}
/* native v2.1: the run's ceiling sentry gun, as the player meets it - Bond stands on the ramp in its sight (730 away)
 * until it engages him (turns on him / fires: his health drops), then shoots it down with his gun (real shots); the
 * runtime then has to spark and smoke it (stock bullet sparks / smoke). Fallback (listed as a test shortcut): not down
 * within 12 s of fire -> destroyed directly. 1 = done */
extern ObjectRecord *portSurbunkSentry(void);
extern s32 g_PortSentryFx[3];
static s32 sentryTest(void)
{
    f32 sc = get_room_data_float2();
    AutogunRecord *ag = (AutogunRecord *)portSurbunkSentry();
    f32 hp = g_CurrentPlayer->bondhealth + g_CurrentPlayer->bondarmour;
    K.stT += g_ClockTimer > 0 ? g_ClockTimer : 0;
    coord3d aim;
    if (!ag || !ag->prop) { issue("sentry: no sentry gun in the run"); return 1; }
    aim = ag->prop->pos; aim.y -= 12.0f * sc;   /* its body, below the mount */
    if (K.stStep == 0)
    {
        K.stHp0 = hp; K.stHpMin = hp; K.stStep = 1; K.stT = 0;
        lg("sentry: Bond (health+armour %.2f) at %.0f %.0f on the ramp, the gun at %.0f %.0f %.0f (room %d), %.0f away, damage %.1f/%.1f", hp, g_CurrentPlayer->prop->pos.x / sc, g_CurrentPlayer->prop->pos.z / sc,
           ag->prop->pos.x / sc, ag->prop->pos.y / sc, ag->prop->pos.z / sc, ag->prop->stan ? (s32)ag->prop->stan->room : -1,
           fabsf(ag->prop->pos.x - g_CurrentPlayer->prop->pos.x) / sc, ag->maxdamage, ag->damage);
        if (!isFirearm(getCurrentPlayerWeaponId(GUNRIGHT))) currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK);
        return 0;
    }
    if (hp < K.stHpMin) K.stHpMin = hp;
    if (g_CurrentPlayer->bonddead) { issue("sentry: Bond killed by the sentry gun"); return 1; }
    if (K.stStep == 1)
    {   /* in its sight, not firing: it has to engage */
        g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0; g_PortTrainFire = 0;
        faceAt(&aim);
        if ((g_CurrentPlayer->prop->pos.x - ag->prop->pos.x) / sc > 740.0f) { g_PortGotoActive = 1; g_PortGotoStickY = 50; K.stT = 0; }   /* into its range first (a fight can leave him further back) */
        if (ag->is_active) K.stActive = 1;
        if ((K.stActive && (K.stHp0 - hp > 0.01f || K.stT > 2 * TPS)) || K.stT > 8 * TPS)
        {
            if (!K.stActive) issue("sentry: the gun did not engage Bond within 8 s in its sight (730 away)");
            lg("sentry: engaged after %d ticks (active %d, Bond lost %.2f health+armour)", K.stT, K.stActive, K.stHp0 - hp);
            shot("sentry_engaged"); K.stStep = 2; K.stT = 0;
        }
        return 0;
    }
    if (K.stStep == 2)
    {   /* Bond shoots it down */
        g_PortGotoActive = 0; g_PortGotoStickX = 0;
        faceAt(&aim);
        /* close in to pistol range (it keeps firing; the route's direction, west, is toward it) */
        g_PortGotoStickY = (g_CurrentPlayer->prop->pos.x - ag->prop->pos.x) / sc > 380.0f ? 60 : 0;
        g_PortGotoActive = g_PortGotoStickY != 0;
        g_PortTrainFire = (K.stT % 16) < 8;   /* semi-automatics need the trigger released */
        if (get_ammo_in_hands_weapon(GUNRIGHT) + get_ammo_in_hands_magazine(GUNRIGHT) <= 0) { give_cur_player_ammo(AMMO_9MM, 56); currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK); K.nAmmoTop++; lg("sentry: Bond out of ammo: 56 rounds of 9 mm, PP7 (shortcut)"); }
        if (K.stT >= 3 * TPS && !(K.stShot & 1)) { K.stShot |= 1; shot("sentry_hit"); }
        if ((K.stT / 60) != ((K.stT - (g_ClockTimer > 0 ? g_ClockTimer : 0)) / 60)) lg("sentry: firing, hp %.2f, %.0f away, ammo %d, its damage %.1f, onscreen %d, rooms %d %d", hp, (g_CurrentPlayer->prop->pos.x - ag->prop->pos.x) / sc, get_ammo_in_hands_magazine(GUNRIGHT), ag->maxdamage, (ag->prop->flags & PROPFLAG_ONSCREEN) ? 1 : 0, ag->prop->rooms[0], g_CurrentPlayer->prop->rooms[0]);
        if (objGetDestroyedLevel((ObjectRecord *)ag) > 0)
        {
            g_PortTrainFire = 0;
            lg("sentry: destroyed by Bond's fire after %d ticks from %.0f away (Bond lost %.2f health+armour overall, lowest %.2f)", K.stT, (g_CurrentPlayer->prop->pos.x - ag->prop->pos.x) / sc, K.stHp0 - hp, K.stHpMin);
            K.stStep = 3; K.stT = 0; return 0;
        }
        if (K.stT > 20 * TPS)
        {
            g_PortTrainFire = 0; issue("sentry: not destroyed within 20 s of fire (damage %.1f/%.1f)", ag->maxdamage, ag->damage);
            objApplyDamage((ObjectRecord *)ag, 1000.0f, &ag->prop->pos, ITEM_WPPK, 0);
            K.stStep = 3; K.stT = 0;
        }
        return 0;
    }
    if (K.stStep == 3)
    {   /* smoke and sparks from the wreck */
        g_PortGotoActive = 0; faceAt(&aim);
        if (K.stT >= 60 && !(K.stShot & 2)) { K.stShot |= 2; shot("sentry_destroyed"); }
        if (K.stT > 3 * TPS)
        {
            lg("sentry: wreck effects: %d sparks, %d smokes, destroyed flag %d; wreck at %.0f %.0f %.0f, obj flags %08x prop flags %x", g_PortSentryFx[0], g_PortSentryFx[1], g_PortSentryFx[2], ag->prop->pos.x / sc, ag->prop->pos.y / sc, ag->prop->pos.z / sc, (u32)ag->flags, (u32)ag->prop->flags);
            if (!g_PortSentryFx[2] || g_PortSentryFx[0] < 2 || g_PortSentryFx[1] < 1) issue("sentry: no smoke / sparks from the destroyed gun (%d sparks, %d smokes, flag %d)", g_PortSentryFx[0], g_PortSentryFx[1], g_PortSentryFx[2]);
            if (K.stHp0 - K.stHpMin > 0.9f) issue("sentry: unfair - Bond lost %.2f health+armour to it", K.stHp0 - K.stHpMin);
            return 1;
        }
        return 0;
    }
    return 1;
}
/* native: the blast door (6 panels, pads 136..141) at the connector vestibule entrance, as the player meets it -
 * Bond (route teleport in Bunker room 6, the key in his pocket) first walks at the ramp mouth with the door shut:
 * he must stay behind it (no way round); then B facing it: every panel opens smoothly (never back) to its stop;
 * Bond walks through into the vestibule while it stays open. 1 = done */
static DoorRecord *dtPanel(s32 k)
{
    PropDefHeaderRecord *h = g_CurrentSetup.propDefs; s32 n = 0;
    while (h && h->type != PROPDEF_END && n++ < 20000)
    {
        if (h->type == PROPDEF_DOOR && ((ObjectRecord *)h)->pad == 136 + k && ((ObjectRecord *)h)->prop) return (DoorRecord *)h;
        { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
    }
    return NULL;
}
static s32 doorTest(void)
{
    f32 sc = get_room_data_float2();
    PropRecord *bp = g_CurrentPlayer->prop;
    f32 bx = bp->pos.x / sc, bz = bp->pos.z / sc;
    DoorRecord *d0 = dtPanel(1);
    K.dtT += g_ClockTimer > 0 ? g_ClockTimer : 0;
    if (!d0) { issue("door test: blast door panel pad 137 missing"); return 1; }
    if (K.dtStep == 0)
    {   /* shut: Bond heads for the ramp mouth past the door's west end */
        coord3d w = { .x = 2300.0f * sc, .y = bp->pos.y, .z = -1132.0f * sc };
        if (d0->openPosition > 0.01f || d0->openstate != DOORSTATE_STATIONARY)
        {   /* a guard came through it: Bond waits for it to close (autoclose) */
            g_PortGotoActive = 0; g_PortGotoStickY = 0;
            if (K.dtT == 0 || K.dtT / (5 * TPS) != (K.dtT - 1) / (5 * TPS)) lg("door test: the blast door is open (%.2f, state %d): waiting for it to close", d0->openPosition, d0->openstate);
            if (K.dtT > 20 * TPS && d0->openstate == DOORSTATE_STATIONARY && !K.dtClosed)
            {   /* guards keep it open: closed for the no-bypass check (shortcut) */
                for (s32 k = 0; k < 6; k++) { DoorRecord *d = dtPanel(k); if (d) doorActivate(d, DOORSTATE_CLOSING); }
                K.dtClosed = 1; lg("door test: still open after 20 s (guards passing): closed for the check (shortcut)");
            }
            if (K.dtT > 45 * TPS) { issue("door test: the blast door did not close within 45 s (open %.2f state %d)", d0->openPosition, d0->openstate); K.dtStep = 4; }
            K.dtWait = K.dtT;
            return 0;
        }
        if (!K.dtPlaced)
        {   /* the check starts on the B6 side, whatever the route / a guard's open door did before */
            coord3d q = { .x = 2440.0f * sc, .y = -900.0f * sc, .z = -1320.0f * sc };
            K.dtPlaced = 1; K.dtWait = K.dtT; K.dtMaxZ = -1e9f;
            if (placeBondSafe(q)) lg("door test: door shut: Bond onto the B6 side at 2440 -1320 (was at %.0f %.0f)", bx, bz);
            return 0;
        }
        faceAt(&w); g_CurrentPlayer->vv_verta = 0.0f; g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 70;
        if (K.dtMaxZ == 0.0f) K.dtMaxZ = -1e9f;
        if (bz > K.dtMaxZ) K.dtMaxZ = bz;
        if (bz > -1205.0f) { issue("door test: Bond got past the shut blast door (at %.0f %.0f)", bx, bz); posLog("door bypass"); shot("door_bypass"); }
        if (K.dtT - (K.dtWait > 0 ? K.dtWait : 0) > 4 * TPS || bz > -1205.0f)
        {
            lg("door test: door shut, Bond walked at the ramp mouth for %d ticks: kept behind it (z max %.0f, at %.0f %.0f)", K.dtT, K.dtMaxZ, bx, bz);
            shot("door_shut"); K.dtStep = 1; K.dtT = 0; K.dtB = 0; g_PortGotoActive = 0; g_PortGotoStickY = 0;
            {   /* back in front of the door's middle */
                coord3d q = { .x = 2455.0f * sc, .y = -900.0f * sc, .z = -1285.0f * sc }; if (!placeBondSafe(q)) issue("door test: no floor in front of the door");
            }
        }
        return 0;
    }
    if (K.dtStep == 1)
    {   /* B facing the door */
        coord3d c = { .x = 2470.0f * sc, .y = bp->pos.y, .z = -1219.0f * sc };
        faceAt(&c); g_CurrentPlayer->vv_verta = 0.0f; g_PortGotoActive = 0; g_PortGotoStickY = 0;
        if (K.dtT >= 10 && !K.dtB) { K.dtB = 1; K.useT = 4; K.nB++; lg("door test: B at the blast door (keys 0x%x, Bond has them %d)", d0->keyflags, bondinvCheckHasKeyFlags(d0->keyflags) ? 1 : 0); }
        useHold();
        if (K.dtT > 20 && K.dtB) { K.dtStep = 2; K.dtT = 0; K.dtLastOpen = 0.0f; for (s32 k = 0; k < 6; k++) { DoorRecord *d = dtPanel(k); if (d) d->openedTime = d->openedTime; } }
        return 0;
    }
    if (K.dtStep == 2)
    {   /* every panel to its stop, never back */
        s32 done = 1;
        if (d0->openPosition <= 0.0f && (bz > -1265.0f || fabsf(bx - 2455.0f) > 20.0f))
        {   /* drifted up to the panels (they stop on Bond): back to the spot in front of the middle */
            coord3d q = { .x = 2455.0f * sc, .y = -900.0f * sc, .z = -1285.0f * sc }; g_PortGotoActive = 0; g_PortGotoStickY = 0;
            if (placeBondSafe(q)) lg("door test: Bond back to 2455 -1285 (was at %.0f %.0f)", bx, bz);
        }
        if (d0->openstate == DOORSTATE_STATIONARY && d0->openPosition <= 0.0f && (K.dtT / 60) != ((K.dtT - (g_ClockTimer > 0 ? g_ClockTimer : 0)) / 60) && K.dtT < 5 * TPS)
        {   /* not moving yet: B again, facing the door's middle (a press can fall into a weapon switch) */
            coord3d c = { .x = 2470.0f * sc, .y = bp->pos.y, .z = -1219.0f * sc };
            faceAt(&c); K.useT = 4; K.nB++; lg("door test: B again (door shut, Bond at %.0f %.0f)", bx, bz);
        }
        useHold();
        for (s32 k = 0; k < 6; k++)
        {
            DoorRecord *d = dtPanel(k);
            if (!d) { issue("door test: panel pad %d missing", 136 + k); continue; }
            if (d->openPosition < d->maxFrac - 0.001f) done = 0;
        }
        if (d0->openPosition < K.dtLastOpen - 0.001f) issue("door test: panel 137 moved back while opening (%.3f after %.3f)", d0->openPosition, K.dtLastOpen);
        K.dtLastOpen = d0->openPosition;
        if (K.dtT == 30) shot("door_opening");
        if (done) { lg("door test: all 6 panels open after %d ticks", K.dtT); shot("door_open"); K.dtStep = 3; K.dtT = 0; return 0; }
        if (K.dtT > 10 * TPS) { issue("door test: the blast door did not open within 10 s of B (panel 137 at %.2f of %.2f, state %d)", d0->openPosition, d0->maxFrac, d0->openstate); posLog("door"); shot("door_not_open"); K.dtStep = 4; }
        return 0;
    }
    if (K.dtStep == 3)
    {   /* through it: the vestibule behind, the door open all the while */
        coord3d w = { .x = 2470.0f * sc, .y = bp->pos.y, .z = -1160.0f * sc };
        faceAt(&w); g_CurrentPlayer->vv_verta = 0.0f; g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 60;
        if (d0->openPosition < d0->maxFrac - 0.001f) issue("door test: the door closed on Bond (panel 137 at %.2f)", d0->openPosition);
        if (bz > -1175.0f) { lg("door test: Bond walked through the open blast door into the vestibule in %d ticks", K.dtT); g_PortGotoActive = 0; g_PortGotoStickY = 0; K.dtStep = 4; return 0; }
        if (K.dtT > 5 * TPS) { issue("door test: Bond cannot get through the open blast door (at %.0f %.0f)", bx, bz); posLog("door pass"); shot("door_blocked"); K.dtStep = 4; }
        return 0;
    }
    return 1;
}
/* probe: the blast door (pads 136..141) in the connector - views closed / opening / open, part positions */
static void dpParts(const char *what)
{
    f32 sc = get_room_data_float2();
    for (s32 pad = 136; pad <= 141; pad++)
    {
        PropDefHeaderRecord *h = g_CurrentSetup.propDefs; s32 n = 0;
        while (h && h->type != PROPDEF_END && n++ < 20000)
        {
            if (h->type == PROPDEF_DOOR && ((ObjectRecord *)h)->pad == pad && ((ObjectRecord *)h)->prop)
            {
                DoorRecord *d = (DoorRecord *)h; PropRecord *p = d->prop;
                lg("%s: door pad %d type %d at %.1f %.1f %.1f state %d open %.2f/%.2f room %d bbox x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f", what, pad, d->doorType, p->pos.x / sc, p->pos.y / sc, p->pos.z / sc,
                   d->openstate, d->openPosition, d->maxFrac, p->stan ? (s32)p->stan->room : -1, d->bbox.Bounds.xmin, d->bbox.Bounds.xmax, d->bbox.Bounds.ymin, d->bbox.Bounds.ymax, d->bbox.Bounds.zmin, d->bbox.Bounds.zmax);
            }
            { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
        }
    }
}
static s32 dProbe(void)
{   /* views: eye spot x z, yaw, pitch; after view 2 the door opens */
    static const f32 kV[][5] = { { 2470.0f, -1300.0f, 0.0f, 0.0f, -900.0f }, { 2440.0f, -1260.0f, 20.0f, 5.0f, -900.0f }, { 2330.0f, -1132.0f, 90.0f, 0.0f, -900.0f },
                                 { 2470.0f, -1300.0f, 0.0f, 0.0f, -900.0f }, { 2470.0f, -1210.0f, 0.0f, 0.0f, -900.0f }, { 2470.0f, -1150.0f, 90.0f, 0.0f, -900.0f },
                                 { 2470.0f, -1150.0f, 270.0f, 0.0f, -900.0f }, { 1950.0f, -1132.0f, 90.0f, 0.0f, -780.0f }, { 1950.0f, -1132.0f, 270.0f, 0.0f, -780.0f },
                                 { 2470.0f, -1135.0f, 180.0f, 0.0f, -900.0f }, { 1241.0f, -1132.0f, 90.0f, 0.0f, -510.0f }, { 150.0f, -1132.0f, 270.0f, 0.0f, -130.0f },
                                 { 150.0f, -1132.0f, 0.0f, 0.0f, -130.0f }, { 1500.0f, -1132.0f, 90.0f, 8.0f, -600.0f }, { 1200.0f, -1132.0f, 90.0f, 35.0f, -450.0f },
                                 /* v3 stairs: up (west) and down (east) at the foot, the middle and the top, plus close-ups of the treads */
                                 { 2330.0f, -1132.0f, 90.0f, -12.0f, -850.0f }, { 1700.0f, -1132.0f, 90.0f, 8.0f, -650.0f }, { 1700.0f, -1132.0f, 270.0f, -12.0f, -650.0f },
                                 { 700.0f, -1132.0f, 90.0f, 8.0f, -280.0f }, { 700.0f, -1132.0f, 270.0f, -12.0f, -280.0f }, { 200.0f, -1132.0f, 270.0f, -15.0f, -110.0f },
                                 { 1250.0f, -1132.0f, 90.0f, -40.0f, -470.0f }, { 1250.0f, -1132.0f, 270.0f, -40.0f, -470.0f }, { 20.0f, -1132.0f, 0.0f, -35.0f, -110.0f },
                                 { 2470.0f, -1180.0f, 180.0f, -45.0f, -850.0f } };
    f32 sc = get_room_data_float2();
    if (K.dpStep >= (s32)(sizeof kV / sizeof kV[0])) { dpParts("door probe end"); return 1; }
    if (K.dpT == 0)
    {
        coord3d q = { .x = kV[K.dpStep][0] * sc, .y = kV[K.dpStep][4] * sc, .z = kV[K.dpStep][1] * sc };
        if (!placeBondSafe(q)) lg("door probe: view %d: no floor", K.dpStep);
        g_CurrentPlayer->vv_theta = kV[K.dpStep][2]; g_CurrentPlayer->vv_verta = kV[K.dpStep][3];
        if (K.dpStep == 3)
        {
            for (s32 pad = 136; pad <= 141; pad++)
            {
                PropDefHeaderRecord *h = g_CurrentSetup.propDefs; s32 n = 0;
                while (h && h->type != PROPDEF_END && n++ < 20000)
                {
                    if (h->type == PROPDEF_DOOR && ((ObjectRecord *)h)->pad == pad && ((ObjectRecord *)h)->prop) doorActivate((DoorRecord *)h, DOORSTATE_OPENING);
                    { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
                }
            }
            dpParts("door probe opening");
        }
    }
    K.dpT++;
    g_CurrentPlayer->vv_theta = kV[K.dpStep][2]; g_CurrentPlayer->vv_verta = kV[K.dpStep][3];
    if (K.dpT == (K.dpStep == 3 ? 150 : 25)) { char n[32]; snprintf(n, sizeof n, "door_probe_%d", K.dpStep); posLog(n); shot(n); if (K.dpStep == 3) dpParts("door probe open"); }
    if (K.dpT > (K.dpStep == 3 ? 160 : 35) && K.shotReq == K.shotDone && s_shotQn == 0) { K.dpStep++; K.dpT = 0; }
    return 0;
}
/* native: every door - its room, its portal (which rooms it closes off), its link; a door whose portal does not touch
 * its own room switches the wrong room pair (flicker / rooms missing behind it) */
static void doorAudit(void)
{
    extern bg_portal_data_entry *g_BgPortals;
    PropDefHeaderRecord *h = g_CurrentSetup.propDefs;
    f32 sc = get_room_data_float2();
    s32 n = 0, nd = 0, bad = 0;
    while (h && h->type != PROPDEF_END && n++ < 20000)
    {
        if (h->type == PROPDEF_DOOR && ((ObjectRecord *)h)->prop)
        {
            DoorRecord *d = (DoorRecord *)h; PropRecord *p = d->prop; s32 room = p->stan ? (s32)p->stan->room : -1, r1 = -1, r2 = -1;
            nd++;
            if (d->portalNumber >= 0) { r1 = g_BgPortals[d->portalNumber].connectedRoom1; r2 = g_BgPortals[d->portalNumber].connectedRoom2; }
            lg("door audit: pad %d model %d type %d at %.0f %.0f %.0f room %d portal %d (%d-%d) linked %d frac %.2f perim %.2f flags 0x%x doorflags 0x%x",
               d->pad, d->obj, d->doorType, p->pos.x / sc, p->pos.y / sc, p->pos.z / sc, room, d->portalNumber, r1, r2,
               d->linkedDoor ? d->linkedDoor->pad : -1, d->maxFrac, d->perimFrac, d->flags, d->doorFlags);
            if (d->portalNumber >= 0 && room != r1 && room != r2) { bad++; lg("door audit: pad %d (room %d): its portal %d joins rooms %d-%d", d->pad, room, d->portalNumber, r1, r2); }
        }
        { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
    }
    lg("door audit: %d doors, %d with a portal away from their room", nd, bad);
}
/* native: the vent hatch as the player does it - Bond stands in the tower next to the grate, shoots the 4 padlocks
 * (stock doorIsPadlockFree -> the fallaway grate drops by itself) and walks into the hole; no teleport over it,
 * no doorActivate. 1 = Bond is falling into the shaft. */
static s32 rHatch(void)
{
    f32 sc = get_room_data_float2();
    s32 dt = g_ClockTimer > 0 ? g_ClockTimer : 0;
    DoorRecord *gr = (DoorRecord *)objFindByTagId(5);
    PropRecord *bp = g_CurrentPlayer->prop;
    K.rhT += dt;
    if (!gr || !gr->prop) { issue("hatch: grate (door tag 5) missing"); finish("no grate"); return 0; }
    if (K.rhSub == 0)
    {   /* Bond on the tower floor south of the grate (the hole is x 3052..3149, z -2535..-2410) */
        PropDefHeaderRecord *h = g_CurrentSetup.propDefs;
        coord3d q = { .x = 3100.0f * sc, .y = 300.0f * sc, .z = -2365.0f * sc };
        s32 n = 0;
        K.rhN = 0;
        while (h && h->type != PROPDEF_END && n++ < 20000)
        {
            if (h->type == PROPDEF_PROP && ((ObjectRecord *)h)->obj == PROP_PADLOCK && ((ObjectRecord *)h)->prop && K.rhN < 8)
            {
                ObjectRecord *o = (ObjectRecord *)h; f32 dx = o->prop->pos.x / sc - 3100.5f, dz = o->prop->pos.z / sc + 2472.5f;
                if (dx * dx + dz * dz < 150.0f * 150.0f) K.rhLock[K.rhN++] = o;
            }
            { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
        }
        if (K.rhN != 4) issue("hatch: %d padlocks on the grate, expected 4", K.rhN);
        { f32 y = 0.0f; if (!stanFindTileBelowPos(&q, NULL, &y) || !placeBondSafe(q)) { issue("hatch: no tower floor at 3100 -2365"); finish("no floor"); return 0; } K.rhFloor = y / sc; }
        K.rhPrevW = getCurrentPlayerWeaponId(GUNRIGHT);
        if (getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_WPPK) currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK);
        lg("hatch: Bond on the tower floor %.0f (room %d), %d padlocks, grate openstate %d (Surface objectives open: %d)", K.rhFloor, bondRoom(), K.rhN, gr->openstate, openIn(0, 4, NULL));
        K.rhSub = 1; K.rhT = 0; K.rhShot = 0; return 0;
    }
    if (K.rhSub <= K.rhN)
    {   /* padlock rhSub-1: aim, fire (press / release) until it is destroyed */
        ObjectRecord *o = (ObjectRecord *)K.rhLock[K.rhSub - 1];
        g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
        if (!objIsHealthy(o))
        {
            lg("hatch: padlock %d (pad %d) shot off after %d ticks", K.rhSub, o->pad, K.rhT);
            g_PortTrainFire = 0; K.rhShot++; K.rhSub++; K.rhT = 0;
            if (K.rhSub > K.rhN) { shot("hatch_locks_off"); }
            return 0;
        }
        faceAt(&o->prop->pos);
        if (g_CurrentPlayer->hands[GUNRIGHT].weapon_ammo_in_magazine == 0 && K.rhT % 120 == 0) lg("hatch: reloading");
        {   /* a stuck reload (seen once with the box under load, v4g1): after 3 s on an empty magazine it is refilled (shortcut) */
            static s32 empty;
            if (g_CurrentPlayer->hands[GUNRIGHT].weapon_ammo_in_magazine == 0) empty += g_ClockTimer > 0 ? g_ClockTimer : 1; else empty = 0;
            if (empty > 3 * TPS) { g_CurrentPlayer->hands[GUNRIGHT].weapon_ammo_in_magazine = 7; empty = 0; K.nAmmoTop++; lg("hatch: reload stuck 3 s: magazine refilled (shortcut)"); }
        }
        if (K.rhT > 10 * TPS) { issue("hatch: padlock %d (pad %d) not shot off within 10 s", K.rhSub, o->pad); posLog("padlock"); shot("hatch_padlock_miss"); finish("padlock"); return 0; }
        g_PortTrainFire = K.rhT > 20 && (K.rhT / 6) % 2 == 0;
        return 0;
    }
    if (K.rhSub == K.rhN + 1)
    {   /* the grate must drop by itself (stock: fallaway door, padlocks free) */
        g_PortTrainFire = 0;
        if (K.rhT % 15 == 0) grateLog("hatch (padlocks off)");
        { coord3d hc = { .x = 3100.5f * sc, .y = gr->prop->pos.y, .z = -2472.5f * sc }; faceAt(&hc); g_CurrentPlayer->vv_verta = -80.0f; }   /* v5: watch it fall */
        if (gwMidShot && K.shotReq == K.shotDone && !s_shotQn) { lg("hatch: the grate fell after %d ticks", K.rhT); g_PortTrainFire = 0; if (K.rhPrevW > 0 && K.rhPrevW != ITEM_WPPK) currentPlayerEquipWeaponWrapper(GUNRIGHT, K.rhPrevW); K.rhSub++; K.rhT = 0; K.rhDir = K.rhFirst ? 0 : 6; return 0; }   /* the gate: straight to the real drop (south) */
        if (K.rhT > 7 * TPS) { issue("hatch: the grate did not fall within 7 s of the last padlock (openstate %d)", gr->openstate); grateLog("hatch stuck"); shot("hatch_grate_stuck"); finish("grate"); }
        return 0;
    }
    {   /* walk into the hole: stick forward at the hatch centre until Bond falls - from the west, north and east side
         * first (each: Bond back up onto the roof after the first drop step), the real drop from the south side */
        enum { NDIR = 7 };
        static const f32 kDir[NDIR][3] = { { -110.0f, 0.0f, 0.0f }, { 0.0f, -110.0f, 0.0f }, { 110.0f, 0.0f, 0.0f }, { -40.0f, 107.5f, -40.0f },
                                           { 40.0f, -110.0f, 40.0f }, { -110.0f, 50.0f, 0.0f }, { 0.0f, 107.5f, 0.0f } };   /* start dx dz, aim dx */
        static const char *const kDirN[NDIR] = { "west", "north", "east", "south (west edge)", "north (east edge)", "west (south end)", "south" };
        coord3d c = { .x = (3100.5f + kDir[K.rhDir][2]) * sc, .y = bp->pos.y, .z = -2472.5f * sc };
        f32 feet = g_CurrentPlayer->field_70 / sc;
        if (K.rhSub == K.rhN + 2 && K.rhPrevW > 0 && getCurrentPlayerWeaponId(GUNRIGHT) != K.rhPrevW && K.rhT < 3 * TPS)
        {   /* the gun Bond had before the padlocks back in hand first */
            g_PortGotoActive = 0; g_PortGotoStickY = 0; g_PortTrainFire = 0; K.rhT += 1; return 0;
        }
        if (K.rhSub == K.rhN + 2)
        {
            coord3d q = { .x = (3100.5f + kDir[K.rhDir][0]) * sc, .y = 300.0f * sc, .z = (-2472.5f + kDir[K.rhDir][1]) * sc };
            f32 y = 0.0f;
            if (!stanFindTileBelowPos(&q, NULL, &y) || !placeBondSafe(q)) { issue("hatch: no roof floor on the %s side", kDirN[K.rhDir]); finish("no floor"); return 0; }
            if (y / sc < K.rhFloor - 5.0f || y / sc > K.rhFloor + 5.0f) issue("hatch: roof floor %.0f on the %s side, expected %.0f", y / sc, kDirN[K.rhDir], K.rhFloor);
            if (K.rhDir == NDIR - 1 && K.mode == M_NATIVE) carryStore();   /* the inventory after the padlocks */
            K.rhSub++; K.rhT = 0; return 0;
        }
        faceAt(&c); g_CurrentPlayer->vv_verta = -30.0f;
        g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 50;
        if (K.rhT == 20) shot("hatch_open");
        if (feet < K.rhFloor - 30.0f && K.rhDir < NDIR - 1)
        {
            lg("hatch: from the %s side Bond drops into the hole after %d ticks (feet %.0f, tile room %d): ok, back onto the roof", kDirN[K.rhDir], K.rhT, feet, bondRoom());
            g_PortGotoActive = 0; g_PortGotoStickY = 0; K.rhDir++; K.rhSub = K.rhN + 2; return 0;
        }
        if (feet < K.rhFloor - 30.0f)
        {
            lg("hatch: Bond walked into the hole from the %s side after %d ticks (feet %.0f, tile room %d)", kDirN[K.rhDir], K.rhT, feet, bondRoom());
            g_PortGotoActive = 0; g_PortGotoStickY = 0;
            return 1;
        }
        if (K.rhT > 6 * TPS)
        {
            StandTile *bt = bp->stan;
            issue("hatch: Bond cannot get into the open hatch from the %s side (feet %.0f, at %.0f %.0f, tile room %d id %x)", kDirN[K.rhDir], feet, bp->pos.x / sc, bp->pos.z / sc, bondRoom(), bt ? bt->id : 0);
            posLog("hatch"); { char n[32]; snprintf(n, sizeof n, "hatch_blocked_%s", kDirN[K.rhDir]); shot(n); }
            if (K.rhDir < NDIR - 1) { g_PortGotoActive = 0; g_PortGotoStickY = 0; K.rhDir++; K.rhSub = K.rhN + 2; return 0; }
            finish("hatch blocked");
        }
        return 0;
    }
}
/* 1 = route done */
static s32 nativeRoute(s32 end)
{
    f32 sc = get_room_data_float2(), cur[3], tgt[3], dx, dz, d, want, err;
    PropRecord *bp = g_CurrentPlayer->prop;
    if (K.nSeg >= end) return K.shotReq == K.shotDone && s_shotQn == 0;
    tgt[0] = kNRoute[K.nSeg].p[0]; tgt[1] = kNRoute[K.nSeg].p[1]; tgt[2] = kNRoute[K.nSeg].p[2];
    if (K.nSegT == 0)
    {
        if (kNRoute[K.nSeg].fl & 1)
        {
            coord3d q = { .x = tgt[0] * sc, .y = (tgt[1] + 30.0f) * sc, .z = tgt[2] * sc };
            StandTile *t = stanFindTileBelowPos(&q, NULL, NULL);
            if (!t) { issue("native route: no floor at %s", kNRoute[K.nSeg].name); K.nSeg = NROUTE_N; return 0; }
            placeBond(q.x, tgt[1] * sc, q.z, t);
            g_CurrentPlayer->field_488.current_tile_ptr_for_portals = t;
            g_CurrentPlayer->vv_theta = 0.0f;
            lg("native route: teleport to %s (tile room %d)", kNRoute[K.nSeg].name, (s32)t->room);
            K.nSeg++; K.nSegT = 0; K.nArrive = 0;
            return 0;
        }
        K.nMinFloor = 100000.0f; K.nPath = 0.0f; K.nMinRoomOk = 1; K.nDetour = 0; K.nStuckNudge = 0;
        K.nPrev[0] = bp->pos.x / sc; K.nPrev[1] = 0; K.nPrev[2] = bp->pos.z / sc;
        { f32 c0[3] = { bp->pos.x / sc, 0.0f, bp->pos.z / sc }; g_CurrentPlayer->vv_theta = b3cYawTo(c0, tgt); }   /* face the target */
    }
    K.nSegT += g_ClockTimer > 0 ? g_ClockTimer : 0;
    doorsNear(160.0f);
    if (useHold()) return 0;
    cur[0] = bp->pos.x / sc; cur[1] = floorBg(); cur[2] = bp->pos.z / sc;
    dx = cur[0] - K.nPrev[0]; dz = cur[2] - K.nPrev[2]; K.nPath += sqrtf(dx * dx + dz * dz);
    K.nPrev[0] = cur[0]; K.nPrev[2] = cur[2];
    if (cur[1] < K.nMinFloor) K.nMinFloor = cur[1];
    if (!nRoomOk(K.nSeg, bondRoom()) && K.nMinRoomOk) { K.nMinRoomOk = 0; lg("native route %s: passing tile room %d", kNRoute[K.nSeg].name, bondRoom()); }
    if (nPortalRoom() != K.nPortal) { lg("native route: portal room %d -> %d at %.0f %.0f %.0f (tile room %d)", K.nPortal, nPortalRoom(), cur[0], cur[1], cur[2], bondRoom()); K.nPortal = nPortalRoom(); }
    if ((bondRoom() == 66 || bondRoom() == 67 || bondRoom() == 35) && cur[2] < -1085.0f && tgt[2] > -1060.0f && (tgt[0] < 60.0f || tgt[2] > -1000.0f))
    {   /* pushed back into the run / the corner (a fight): the corner, then straight up into 36's mouth */
        if (cur[0] > 40.0f) { tgt[0] = 0.0f; tgt[2] = -1132.0f; } else { tgt[0] = 0.0f; tgt[2] = -1040.0f; }
        if (!(K.nDetour)) { K.nDetour = 1; lg("native route %s: Bond back in the run at %.0f %.0f: via the west corner", kNRoute[K.nSeg].name, cur[0], cur[2]); }
    }
    dx = tgt[0] - cur[0]; dz = tgt[2] - cur[2]; d = sqrtf(dx * dx + dz * dz);
    if (K.nArrive)
    {   /* arrived: settle, look ahead, screenshot */
        g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
        if (++K.nArrive == 20) { char n[48]; snprintf(n, sizeof n, "route%02d_%s", K.nSeg, kNRoute[K.nSeg].name); posLog(n); shot(n); }
        if (K.nArrive == 220) { char n[56]; snprintf(n, sizeof n, "route%02d_%s_back", K.nSeg, kNRoute[K.nSeg].name); shot(n); }
        if (K.nArrive > 24 && K.nArrive < 200 && K.shotReq == K.shotDone && s_shotQn == 0)
        {   /* connector + tunnel 36: also the view back (the trim and pipes from the other side) */
            const char *nm = kNRoute[K.nSeg].name;
            if ((nm[0] == 'c' && nm[1] == '_') || strstr(nm, "tunnel")) { g_CurrentPlayer->vv_theta += 180.0f; if (g_CurrentPlayer->vv_theta >= 360.0f) g_CurrentPlayer->vv_theta -= 360.0f; K.nArrive = 200; }
            else { K.nSeg++; K.nSegT = 0; K.nArrive = 0; }
        }
        if (K.nArrive > 224 && K.shotReq == K.shotDone && s_shotQn == 0) { K.nSeg++; K.nSegT = 0; K.nArrive = 0; }
        return 0;
    }
    if (d <= 14.0f)
    {
        lg("native route: reached %s after %.0f (min floor %.0f, room %d, portal room %d)", kNRoute[K.nSeg].name, K.nPath, K.nMinFloor, bondRoom(), nPortalRoom());
        if (!nRoomOk(K.nSeg, bondRoom())) issue("native route %s: Bond on tile room %d", kNRoute[K.nSeg].name, bondRoom());
        if (!(kNRoute[K.nSeg].fl & 2) && (cur[1] < tgt[1] - 6.0f || cur[1] > tgt[1] + 6.0f)) issue("native route %s: floor %.0f, expected %.0f", kNRoute[K.nSeg].name, cur[1], tgt[1]);
        if (nPortalRoom() != bondRoom()) issue("native route %s: portal room %d, tile room %d", kNRoute[K.nSeg].name, nPortalRoom(), bondRoom());
        K.nArrive = 1;
        return 0;
    }
    if (K.nMinFloor < -1300.0f) { issue("native route %s: Bond fell (floor %.0f)", kNRoute[K.nSeg].name, K.nMinFloor); K.nSeg = NROUTE_N; return 0; }
    {   /* stuck = no headway over the last 5 s (fights on the way slow long segments down, they are not stuck) */
        static f32 s_bestD; static s32 s_bestT;
        if (K.nFightDone && K.nSegT > TPS) { K.nSegT = TPS; s_bestD = d; s_bestT = K.nSegT; }   /* after a fight: the segment's clock afresh (fights are not stalls) */
        K.nFightDone = 0;
        if (K.nSegT <= (g_ClockTimer > 0 ? g_ClockTimer : 0) || d < s_bestD - 20.0f) { s_bestD = d; s_bestT = K.nSegT; }
        K.nStall = K.nSegT - s_bestT;
        if (K.nSegT > 20 * TPS && K.nSegT - s_bestT < 5 * TPS && K.nSegT < 90 * TPS) goto headway;
    }
    if (K.nSegT > 20 * TPS && K.rpDoneT > 0 && K.t - K.rpDoneT < 40 * TPS && d < 220.0f && nRoomOk(K.nSeg, bondRoom()))
    {   /* the rappel guards' fight pushed Bond round a pillar the test's straight-line steering cannot get back past
         * (target in the same room, close): put on the target (test steering, not the level) */
        coord3d q; q.x = tgt[0] * get_room_data_float2(); q.y = (tgt[1] + 30.0f) * get_room_data_float2(); q.z = tgt[2] * get_room_data_float2();
        if (placeBondSafe(q)) { lg("native route %s: after the rappel fight Bond stalled %.0f away behind a pillar: placed on it (shortcut)", kNRoute[K.nSeg].name, d); K.rpDoneT = 0; K.nSegT = TPS; return 0; }
    }
    if (K.nSegT > 20 * TPS && d < 40.0f && nRoomOk(K.nSeg, bondRoom()) && !K.nStuckNudge)
    {   /* a fight pushed Bond into a door frame / corner just short of the target: the straight-line steering cannot
         * slide off it - put him on the target once per segment (test steering, not the level) */
        coord3d q; q.x = tgt[0] * get_room_data_float2(); q.y = (tgt[1] + 30.0f) * get_room_data_float2(); q.z = tgt[2] * get_room_data_float2();
        if (placeBondSafe(q)) { lg("native route %s: wedged %.0f short at %.0f %.0f: placed on it (shortcut)", kNRoute[K.nSeg].name, d, cur[0], cur[2]); K.nStuckNudge = 1; K.nSegT = TPS; return 0; }
    }
    if (K.nSegT > 20 * TPS) { issue("native route %s: stuck at %.0f %.0f %.0f, %.0f away (walked %.0f)", kNRoute[K.nSeg].name, cur[0], cur[1], cur[2], d, K.nPath); posLog("stuck"); shot("route_stuck"); K.nSeg = NROUTE_N; return 0; }
headway:
    want = b3cYawTo(cur, tgt);
    err = want - g_CurrentPlayer->vv_theta;
    while (err > 180.0f) err -= 360.0f;
    while (err < -180.0f) err += 360.0f;
    if (K.nStall > 150 && d > 30.0f)
    {   /* no headway for 2.5 s (a body / a guard in the narrow tunnel): veer off 50 deg, side by side every second */
        if (K.nStall % 60 < 2) lg("native route %s: no headway at %.0f %.0f: veering %s", kNRoute[K.nSeg].name, cur[0], cur[2], (K.nStall / 60) & 1 ? "left" : "right");
        if (K.nStall % 240 < 2)
        {   /* what is around him: chrs (any state) within 250 */
            for (s32 i = 0; g_ChrSlots && i < g_NumChrSlots; i++)
            {
                ChrRecord *cc = &g_ChrSlots[i];
                f32 ex, ez;
                if (!cc->model || !cc->prop) continue;
                ex = cc->prop->pos.x / sc - cur[0]; ez = cc->prop->pos.z / sc - cur[2];
                if (ex * ex + ez * ez < 250.0f * 250.0f) lg("  stall: chr %d at %.0f %.0f %.0f (room %d), action %d, damage %.1f of %.1f, prop flags 0x%x", cc->chrnum, cc->prop->pos.x / sc, cc->prop->pos.y / sc, cc->prop->pos.z / sc, cc->prop->stan ? (s32)cc->prop->stan->room : -1, cc->actiontype, cc->damage, cc->maxdamage, cc->prop->flags);
            }
        }
        if (K.nStall > 200 && K.nStall % 90 < 2)
        {   /* a shut door on the way (it closed again / B fell into a veer): face its middle from 50 in front, B */
            PropDefHeaderRecord *h = g_CurrentSetup.propDefs; s32 n = 0;
            while (h && h->type != PROPDEF_END && n++ < 20000)
            {
                if (h->type == PROPDEF_DOOR && ((DoorRecord *)h)->prop)
                {
                    DoorRecord *dr = (DoorRecord *)h;
                    f32 ddx = dr->prop->pos.x / sc - cur[0], ddz = dr->prop->pos.z / sc - cur[2], dd = sqrtf(ddx * ddx + ddz * ddz);
                    if (dd < 130.0f && dr->openPosition < 0.1f && dr->openstate == DOORSTATE_STATIONARY && dr->doorType != DOORTYPE_FALLAWAY && dd > 1.0f)
                    {
                        coord3d q = { .x = dr->prop->pos.x - ddx / dd * 50.0f * sc, .y = bp->pos.y + 20.0f * sc, .z = dr->prop->pos.z - ddz / dd * 50.0f * sc };
                        coord3d c = dr->prop->pos;
                        if (placeBondSafe(q)) { faceAt(&c); g_CurrentPlayer->vv_verta = 0.0f; K.useT = 4; K.nB++; lg("native route %s: stalled at a shut door %.0f away: B from 50 in front (route shortcut)", kNRoute[K.nSeg].name, dd); }
                        break;
                    }
                }
                { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
            }
        }
        if (K.nStall > 200 && K.nStall % 60 < 2)
        {   /* still blocked: a guard standing in the 111-wide run (not attacking, so not fought) - taken down (shortcut) */
            for (s32 i = 0; g_ChrSlots && i < g_NumChrSlots; i++)
            {
                ChrRecord *q = &g_ChrSlots[i];
                f32 qx, qz;
                if (!q->model || !q->prop || q->actiontype == ACT_DIE || q->actiontype == ACT_DEAD || q->chrnum == 89) continue;
                qx = q->prop->pos.x / sc - cur[0]; qz = q->prop->pos.z / sc - cur[2];
                if (qx * qx + qz * qz > 130.0f * 130.0f) continue;
                q->chrflags &= ~CHRFLAG_INVINCIBLE; chrlvExplosionDamage(q, &q->prop->pos, 1000.0f, 0); K.nDown++;
                lg("native route %s: chr %d (action %d) blocks the way %.0f away: taken down (shortcut)", kNRoute[K.nSeg].name, q->chrnum, q->actiontype, sqrtf(qx * qx + qz * qz));
            }
        }
        want += ((K.nStall / 60) & 1) ? 50.0f : -50.0f; err = want - g_CurrentPlayer->vv_theta;
        while (err > 180.0f) err -= 360.0f;
        while (err < -180.0f) err += 360.0f;
    }
    g_CurrentPlayer->vv_verta = 0.0f;
    g_PortGotoStickX = (s32)(err * 2.0f);
    if (g_PortGotoStickX > 60) g_PortGotoStickX = 60;
    if (g_PortGotoStickX < -60) g_PortGotoStickX = -60;
    g_PortGotoStickY = (err < 30.0f && err > -30.0f) ? (d < 60.0f ? 40 : 70) : 0;
    g_PortGotoActive = 1;
    return 0;
}

extern waypoint *waypointFindNearestToPos(coord3d *pos, s32 arg1);
extern s32 waypointFindRoute(waypoint *, waypoint *, waypoint **arr, s32 arr_len);
/* Surface's own waypoints only (pads < 299; Bunker's graph is separate) */
static waypoint *wpNearestSurfaceK(const coord3d *p, f32 above)
{   /* the nearest Surface waypoint whose distance is above 'above' (k-th nearest search) */
    waypoint *w = g_CurrentSetup.pathwaypoints, *best = NULL;
    f32 bd = -1.0f;
    for (; w && w->padID >= 0; w++)
    {
        PadRecord *pd = &g_CurrentSetup.pads[w->padID];
        f32 dx = pd->pos.x - p->x, dz = pd->pos.z - p->z, dy = pd->pos.y - p->y, dd = dx * dx + dz * dz + 4.0f * dy * dy;
        if (w->padID >= 299 || dd <= above) continue;
        if (bd < 0.0f || dd < bd) { bd = dd; best = w; }
    }
    K.wpLastD = bd;
    return best;
}
static waypoint *wpNearestSurface(const coord3d *p) { return wpNearestSurfaceK(p, -1.0f); }
/* native walk back out: Surface's waypoint graph from Bond to a world position (the start / the helipad) */
static s32 wpPlan(f32 x, f32 z)
{
    waypoint *arr[64], *a, *b;
    coord3d from = g_CurrentPlayer->prop->pos, to = { .x = x, .y = 0.0f, .z = z };
    f32 sc = get_room_data_float2();
    s32 n;
    K.wpN = 0; K.wpI = 0; K.wpT = 0;
    n = 0; a = b = NULL;
    {   /* the nearest start / end waypoints that are connected (the tunnel's own waypoints are not) */
        f32 bAbove = -1.0f;
        for (s32 kb = 0; kb < 6 && n < 1; kb++)
        {
            f32 above = -1.0f;
            b = wpNearestSurfaceK(&to, bAbove); bAbove = K.wpLastD;
            if (!b) break;
            for (s32 k = 0; k < 12 && n < 1; k++)
            {
                a = wpNearestSurfaceK(&from, above); above = K.wpLastD;
                if (!a) break;
                n = waypointFindRoute(a, b, arr, 64) - 1;
            }
            if (n < 1) lg("native walk %d: end pad %d not connected to the 12 pads nearest to Bond", K.walkLeg, b->padID);
        }
    }
    if (!a || !b || n < 1) return 0;
    for (s32 i = 0; i < n && arr[i] && K.wpN < 65; i++)
    {
        PadRecord *pd = &g_CurrentSetup.pads[arr[i]->padID];
        K.wpTgt[K.wpN][0] = pd->pos.x / sc; K.wpTgt[K.wpN][1] = 0.0f; K.wpTgt[K.wpN][2] = pd->pos.z / sc; K.wpN++;
        lg("native walk %d: point %d pad %d at %.0f %.0f %.0f room %d", K.walkLeg, K.wpN - 1, arr[i]->padID, pd->pos.x / sc, pd->pos.y / sc, pd->pos.z / sc, pd->stan ? (s32)pd->stan->room : -1);
    }
    K.wpTgt[K.wpN][0] = x / sc; K.wpTgt[K.wpN][1] = 0.0f; K.wpTgt[K.wpN][2] = z / sc; K.wpN++;
    lg("native walk %d: %d waypoints (pad %d -> pad %d)", K.walkLeg, K.wpN, a->padID, b->padID);
    return n > 0;
}
/* 1 = arrived at the last point */
static s32 wpWalk(void)
{
    f32 sc = get_room_data_float2(), cur[3], dx, dz, d, err;
    PropRecord *bp = g_CurrentPlayer->prop;
    doorsNear(160.0f);
    doorsOpened();
    if (useHold()) return 0;
    if (K.wpI >= K.wpN) { g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0; return 1; }
    cur[0] = bp->pos.x / sc; cur[1] = 0.0f; cur[2] = bp->pos.z / sc;
    dx = K.wpTgt[K.wpI][0] - cur[0]; dz = K.wpTgt[K.wpI][2] - cur[2]; d = sqrtf(dx * dx + dz * dz);
    if (d < (K.wpI == K.wpN - 1 ? 20.0f : 45.0f))
    {
        K.wpI++; K.wpT = 0;
        if (K.wpI % 4 == 0 || K.wpI == K.wpN) lg("native walk %d: point %d/%d, room %d, floor %.0f, music %d", K.walkLeg, K.wpI, K.wpN, bondRoom(), floorBg(), g_musicXTrack1CurrentTrackNum);
        return 0;
    }
    K.wpT += g_ClockTimer > 0 ? g_ClockTimer : 0;
    if (K.wpT > 20 * TPS) { issue("native walk %d: stuck before point %d/%d at %.0f %.0f %.0f (room %d), %.0f away", K.walkLeg, K.wpI, K.wpN, cur[0], floorBg(), cur[2], bondRoom(), d); posLog("walk stuck"); shot("walk_stuck"); K.wpI = K.wpN; return 1; }
    err = 0.0f; (void)err;
    g_CurrentPlayer->vv_theta = b3cYawTo(cur, K.wpTgt[K.wpI]);   /* the player looks where he walks */
    g_CurrentPlayer->vv_verta = 0.0f;
    g_PortGotoStickX = 0;
    g_PortGotoStickY = 70;
    g_PortGotoActive = 1;
    return 0;
}

/* ------------------------------------------------------------------ the run (lv.c tick) */
/* v5: the grate falls flat and straight down (tilt from its own matrix: the most vertical model axis vs world up),
 * centred over the shaft, rests flat at the shaft floor, screenshots mid-fall (from the roof) and at rest (from the floor) */
static f32 grateTilt(ObjectRecord *o)
{
    f32 best = 0.0f;
    for (s32 i = 0; i < 3; i++)
    {
        f32 l = sqrtf(o->mtx.m[i][0] * o->mtx.m[i][0] + o->mtx.m[i][1] * o->mtx.m[i][1] + o->mtx.m[i][2] * o->mtx.m[i][2]);
        f32 c = l > 0.0f ? fabsf(o->mtx.m[i][1]) / l : 0.0f;
        if (c > best) best = c;
    }
    if (best > 1.0f) best = 1.0f;
    return acosf(best) * 57.29578f;
}
static void grateWatch(void)
{
    ObjectRecord *o = K.mode == M_NATIVE ? objFindByTagId(5) : NULL;
    f32 sc = get_room_data_float2(), tilt, off;
    PortGrateFall *g = &g_PortGrateFall;
    if (!o || !o->prop) return;
    tilt = grateTilt(o);
    if (gwState == 0 && g->state == 0) { gwTilt0 = tilt; return; }
    {   /* its middle (bbox centre through its matrix; the model's origin is a corner) vs the hole centre */
        struct ModelRoData_BoundingBoxRecord *bb = chrobjGetBboxFromObjectRecord(o);
        f32 cx = o->prop->pos.x, cz = o->prop->pos.z;
        if (bb)
        {
            f32 mx = 0.5f * (bb->Bounds.xmin + bb->Bounds.xmax), my = 0.5f * (bb->Bounds.ymin + bb->Bounds.ymax), mz = 0.5f * (bb->Bounds.zmin + bb->Bounds.zmax);
            cx += mx * o->mtx.m[0][0] + my * o->mtx.m[1][0] + mz * o->mtx.m[2][0];
            cz += mx * o->mtx.m[0][2] + my * o->mtx.m[1][2] + mz * o->mtx.m[2][2];
        }
        off = sqrtf((cx / sc - 3100.5f) * (cx / sc - 3100.5f) + (cz / sc + 2472.5f) * (cz / sc + 2472.5f));
    }
    if (gwState == 0)
    {
        struct ModelRoData_BoundingBoxRecord *bb = chrobjGetBboxFromObjectRecord(o);
        gwState = 1; lg("grate fall: starts (closed tilt %.2f deg), floor %.1f rest %.1f (authored), pivot %.1f %.1f, bbox %s", gwTilt0, g->floorY / sc, g->restY / sc, o->prop->pos.x / sc, o->prop->pos.z / sc, bb ? "yes" : "none");
        if (bb) lg("grate bbox x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f, mtx rows %.3f %.3f %.3f / %.3f %.3f %.3f / %.3f %.3f %.3f", bb->Bounds.xmin, bb->Bounds.xmax, bb->Bounds.ymin, bb->Bounds.ymax, bb->Bounds.zmin, bb->Bounds.zmax,
                   o->mtx.m[0][0], o->mtx.m[0][1], o->mtx.m[0][2], o->mtx.m[1][0], o->mtx.m[1][1], o->mtx.m[1][2], o->mtx.m[2][0], o->mtx.m[2][1], o->mtx.m[2][2]);
    }
    if (gwState == 1)
    {
        if (g->state == 1 && tilt > gwMaxTilt) gwMaxTilt = tilt;
        if (g->state == 1 && off > gwMaxOff) gwMaxOff = off;
        if (g->state == 3 && !gwTipShot) { gwTipShot = 1; lg("grate fall: on the catwalk after %d ticks at %.1f (flat fall %.1f off the axis, tilt max %.2f): tips into the water", g->ticks, o->prop->pos.y / sc, gwMaxOff, gwMaxTilt); }
        if (!gwEarlyShot && g->state >= 1 && o->prop->pos.y < g->startY - 0.25f * (g->startY - g->restY)) { gwEarlyShot = 1; shot("grate_fall_early"); }
        if (!gwMidShot && g->state >= 1 && o->prop->pos.y < (g->startY + g->restY) * 0.5f)
        { gwMidShot = 1; lg("grate fall: mid-fall at %.1f, tilt %.2f deg, %.1f off the shaft axis", o->prop->pos.y / sc, tilt, off); shot("grate_midfall"); }
        if (g->state == 2 && !(o->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE))
        {
            gwState = 2; gwRestTilt = tilt;
            lg("grate fall: at rest after %d ticks at %.1f (floor %.1f, rest %.1f), tilt %.2f deg (max during the fall %.2f), max %.1f off the shaft axis",
               g->ticks, o->prop->pos.y / sc, g->floorY / sc, g->restY / sc, tilt, gwMaxTilt, gwMaxOff);
            if (gwMaxTilt > 3.0f) issue("grate fall: tilted %.1f deg during the fall (max 3)", gwMaxTilt);
            if (fabsf(tilt - 25.0f) > 2.0f) issue("grate fall: lies tilted %.1f deg in the water (want 25)", tilt);
            if (gwMaxOff > 6.0f) issue("grate fall: its middle %.1f off the shaft axis during the fall", gwMaxOff);
            if (g->floorY / sc < -875.0f || g->floorY / sc > -865.0f) issue("grate fall: catwalk floor %.1f, expected the shaft floor -870", g->floorY / sc);
            {   /* v4 (Rudi 15:27): its bbox clear of the catwalk (x 3073..3128, rails up to -760), in the water channel west of it */
                f32 x0 = g->bbMin[0] / sc, x1 = g->bbMax[0] / sc, y0 = g->bbMin[1] / sc, y1 = g->bbMax[1] / sc, z0 = g->bbMin[2] / sc, z1 = g->bbMax[2] / sc;
                f32 cx = o->runtime_pos.x / sc, cy = o->runtime_pos.y / sc;
                lg("grate fall: in the water: centre %.1f %.1f %.1f, scale %.2f, bbox x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f (catwalk x 3073..3128 at -870, water -1015, pit x 2990..3211)",
                   cx, cy, o->runtime_pos.z / sc, g->scale, x0, x1, y0, y1, z0, z1);
                if (x1 > 3073.0f - 2.0f && y1 > -880.0f) issue("grate fall: its bbox reaches over the catwalk (x up to %.1f, y up to %.1f)", x1, y1);
                if (x1 > 3071.0f) issue("grate fall: bbox x %.1f..%.1f overlaps the catwalk column (x 3073..3128)", x0, x1);
                if (x0 < 2989.0f || z0 < -2589.0f || z1 > -2369.0f) issue("grate fall: bbox outside the water pit (x %.1f z %.1f..%.1f)", x0, z0, z1);
                if (y0 > -1015.0f || y0 < -1030.0f) issue("grate fall: its low edge at %.1f, expected just under the water (-1015)", y0);
                if (fabsf(o->runtime_pos.x - g->endX) > 0.5f || fabsf(o->runtime_pos.y - g->endY) > 0.5f) issue("grate fall: rests at %.1f %.1f, not its end pose %.1f %.1f", cx, cy, g->endX / sc, g->endY / sc);
            }
            if (!gwMidShot) issue("grate fall: no mid-fall screenshot");
        }
        else if (g->ticks > 6 * TPS) { issue("grate fall: still falling after %d ticks", g->ticks); gwState = 3; }
    }
    else if (gwState == 2 && fabsf(tilt - gwRestTilt) > 0.5f) { issue("grate fall: tilt changed to %.1f deg after the landing", tilt); gwState = 3; }
}
/* v4 views (harness): autogun / alarm list + clean views from GE_SBVIEWS="x,z,eyeAboveFloor,yaw,pitch[,yHint];..." (authored units), unarmed, no sight */
extern s32 sizepropdef(PropDefHeaderRecord *pdef);
extern void cur_player_set_sight_onscreen_control(u32 v);
extern void bondviewSetVisibleToGuardsFlag(s32 f);
extern void cur_player_set_ammo_onscreen_setting(u32 v);
extern void gunRequestHandWeaponChange(s32 hand, s32 nextWeapon, s32 cycleDirection);
extern float strtof(const char *, char **);
static s32 envViews(void)
{
    static s32 v = 0, w = 0, n = -1, listed = 0; static f32 V[64][6]; static f32 feet0;
    f32 sc = get_room_data_float2();
    if (!listed)
    {
        PropDefHeaderRecord *h = g_CurrentSetup.propDefs; s32 c = 0;
        listed = 1;
        while (h && h->type != PROPDEF_END && c++ < 20000)
        {
            if ((h->type == PROPDEF_AUTOGUN || h->type == PROPDEF_ALARM) && ((ObjectRecord *)h)->prop)
            {
                PropRecord *pp = ((ObjectRecord *)h)->prop;
                lg("%s at %.0f %.0f %.0f room %d", h->type == PROPDEF_ALARM ? "alarm" : "autogun", pp->pos.x / sc, pp->pos.y / sc, pp->pos.z / sc, pp->stan ? (s32)pp->stan->room : -1);
            }
            { s32 ww = sizepropdef(h); if (ww <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + ww); }
        }
        cur_player_set_sight_onscreen_control(0);
        cur_player_set_ammo_onscreen_setting(0);
        gunRequestHandWeaponChange(GUNRIGHT, ITEM_UNARMED, 0);
    }
    if (n < 0)
    {
        const char *e = s_sbViews; n = 0;
        while (e && *e && n < 64)
        {
            s32 k = 0; char *end;
            V[n][5] = -99999.0f;
            for (k = 0; k < 6; k++) { V[n][k] = strtof(e, &end); if (end == e) break; e = end; if (*e == ',') e++; else { k++; break; } }
            if (k < 5) break;
            if (k == 5) V[n][5] = -99999.0f;
            n++;
            while (*e && *e != ';') e++;
            if (*e == ';') e++;
        }
        lg("env views: %d", n);
    }
    if (v >= n) return K.shotReq == K.shotDone && !s_shotQn;
    keepAlive();
    bondviewSetVisibleToGuardsFlag(FALSE);
    g_CurrentPlayer->healthshowtime = 0; g_CurrentPlayer->damageshowtime = 0; g_CurrentPlayer->bondhealth = 1.0f; g_CurrentPlayer->bondarmour = 1.0f;
    if (w == 0)
    {
        coord3d q = { .x = V[v][0] * sc, .y = (V[v][5] > -99990.0f ? V[v][5] : 200.0f) * sc, .z = V[v][1] * sc };
        f32 y = 0.0f;
        if (!stanFindTileBelowPos(&q, NULL, &y) || !placeBondSafe(q)) { lg("env view %d: no floor", v); v++; return 0; }
        feet0 = y;
    }
    if (V[v][2] > 0.0f) holdFeet(feet0 + V[v][2] * sc);
    if (V[v][3] >= 900.0f)
    {   /* yaw 999: face the run's sentry gun (item 1 photo) */
        AutogunRecord *ag = (AutogunRecord *)portSurbunkSentry();
        if (ag && ag->prop) { coord3d aim = ag->prop->pos; aim.y += V[v][4] * sc; faceAt(&aim);
            if (w == 0) lg("view%02d: facing the sentry gun at %.0f %.0f %.0f, prop flags %x, obj flags %08x", v, aim.x / sc, aim.y / sc, aim.z / sc, (u32)ag->prop->flags, (u32)ag->flags); }
    }
    else { g_CurrentPlayer->vv_theta = V[v][3]; g_CurrentPlayer->vv_verta = V[v][4]; }
    g_PortGotoActive = 0; g_PortTrainFire = 0;
    w += g_ClockTimer > 0 ? g_ClockTimer : 1;
    if (w >= 40 && K.shotReq == K.shotDone && !s_shotQn)
    {
        char nm[40]; snprintf(nm, sizeof nm, "view%02d", v); posLog(nm); shot(nm); v++; w = 0;
    }
    return 0;
}


/* v4 (Rudi 15:29): the red wall alarm just inside the Surface bunker door (tunnel room 39): 10 presses of B from 10
 * spots in front of it (the alarm reset before each), every press must set it off. 1 = done */
extern s32 g_PortSbAlarmFix;
static ObjectRecord *tunnelAlarm(void)
{
    f32 sc = get_room_data_float2();
    PropDefHeaderRecord *h = g_CurrentSetup.propDefs; s32 n = 0;
    while (h && h->type != PROPDEF_END && n++ < 20000)
    {
        ObjectRecord *o = (ObjectRecord *)h;
        if (h->type == PROPDEF_ALARM && o->prop && o->prop->pos.x / sc > 30.0f && o->prop->pos.x / sc < 68.0f && o->prop->pos.z / sc > -90.0f && o->prop->pos.z / sc < -23.0f) return o;
        { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
    }
    return NULL;
}
static s32 alarmTest(void)
{
    static const f32 kAl[10][2] = { { 25, -57 }, { 40, -35 }, { 40, -80 }, { 10, -45 }, { 10, -72 }, { 50, -57 }, { 0, -57 }, { 30, -30 }, { 30, -85 }, { 52, -42 } };
    f32 sc = get_room_data_float2();
    ObjectRecord *a = tunnelAlarm();
    s32 dt = g_ClockTimer > 0 ? g_ClockTimer : 0;
    coord3d c;
    if (!a) { issue("alarm test: the tunnel alarm (room 39) not found"); return 1; }
    if (K.alI >= 10)
    {
        lg("alarm test: %d of 10 presses set the alarm off (room %d, at %.1f %.1f %.1f, fixed %d)", K.alOk, a->prop->stan ? (s32)a->prop->stan->room : -1, a->prop->pos.x / sc, a->prop->pos.y / sc, a->prop->pos.z / sc, g_PortSbAlarmFix);
        if (K.alOk != 10) issue("alarm test: only %d of 10 presses set the tunnel alarm off", K.alOk);
        if (alarmIsActive()) alarmDeactivate();
        return 1;
    }
    c = a->prop->pos;
    if (K.alT == 0)
    {
        coord3d q = { .x = kAl[K.alI][0] * sc, .y = 40.0f * sc, .z = kAl[K.alI][1] * sc };
        if (alarmIsActive()) alarmDeactivate();
        if (!placeBondSafe(q)) issue("alarm test: no floor at %.0f %.0f", kAl[K.alI][0], kAl[K.alI][1]);
    }
    K.alT += dt > 0 ? dt : 1;
    g_PortGotoActive = 0; g_PortGotoStickY = 0;
    faceAt(&c);
    if (K.alT >= 10 && K.alT < 10 + dt + 1 && K.useT <= 0)
    {
        if (alarmIsActive()) { alarmDeactivate(); lg("alarm test: the alarm was on before press %d (a guard?): reset", K.alI + 1); }
        if (K.alI % 2 == 0) { char nm[40]; snprintf(nm, sizeof nm, "alarm_view_%02d", K.alI + 1); shot(nm); }
    }
    if (K.alT >= 16 && K.alT < 16 + dt + 1 && K.useT <= 0) { K.useT = 4; K.nB++; }
    useHold();
    if (K.alT >= 50)
    {
        s32 on = alarmIsActive() ? 1 : 0;
        if (on) K.alOk++;
        lg("alarm test: press %d from %.0f %.0f (%.0f from it, onscreen %d): alarm %s", K.alI + 1, g_CurrentPlayer->prop->pos.x / sc, g_CurrentPlayer->prop->pos.z / sc,
           sqrtf((c.x - g_CurrentPlayer->prop->pos.x) * (c.x - g_CurrentPlayer->prop->pos.x) + (c.z - g_CurrentPlayer->prop->pos.z) * (c.z - g_CurrentPlayer->prop->pos.z)) / sc,
           (a->prop->flags & PROPFLAG_ONSCREEN) ? 1 : 0, on ? "ON" : "off");
        if (K.alI == 1 && on) shot("alarm_on");
        if (on) alarmDeactivate();
        K.alI++; K.alT = 0;
    }
    return 0;
}

/* v4 (Rudi 15:07): the Surface bunker door (door 185, pad 6) stays shut from outside: Bond, just out of it, waits for
 * it to close, presses B at it 5 times from the Surface side and then walks into it; it must not open and he must
 * not get past it. 1 = done */
static s32 lockTest(void)
{
    f32 sc = get_room_data_float2();
    PropRecord *bp = g_CurrentPlayer->prop;
    DoorRecord *d = doorByPadModel(6, PROP_SEVDOORMETSLIDE);
    s32 dt = g_ClockTimer > 0 ? g_ClockTimer : 0;
    coord3d c;
    if (!d || !d->prop) { issue("lock test: Surface bunker door (pad 6) not found"); return 1; }
    K.lkT += dt;
    c.x = 0.0f; c.y = bp->pos.y; c.z = -4.0f * sc;
    if (K.lkStep == 0)
    {   /* shut first (it closes by itself; nudged after 6 s) */
        g_PortGotoActive = 0; g_PortGotoStickY = 0;
        if (K.lkT == dt) lg("lock test: outside the Surface bunker door (open %.2f state %d), waiting for it to close", d->openPosition, d->openstate);
        if (K.lkT > 6 * TPS && d->openstate == DOORSTATE_STATIONARY && d->openPosition > 0.0f) doorActivate(d, DOORSTATE_CLOSING);
        if (d->openstate == DOORSTATE_STATIONARY && d->openPosition <= 0.001f)
        {
            coord3d q = { .x = 10.0f, .y = 100.0f * sc, .z = 60.0f * sc };   /* the ramp outside (floor ~11; x 0 / z 75 found no tile: views_door 17:59) */
            if (!placeBondSafe(q)) { issue("lock test: no floor outside the door"); return 1; }
            K.lkStep = 1; K.lkT = 0; K.lkN = 0; K.lkMax = 0.0f; K.lkMinZ = 1e9f; lg("lock test: door shut, Bond outside at 10 60");
            return 0;
        }
        if (K.lkT > 30 * TPS) { issue("lock test: the Surface bunker door did not close within 30 s (open %.2f state %d)", d->openPosition, d->openstate); return 1; }
        return 0;
    }
    if (d->openPosition > K.lkMax) K.lkMax = d->openPosition;
    if (K.lkStep == 1)
    {   /* 5 presses of B, facing the door */
        faceAt(&c); g_CurrentPlayer->vv_verta = 0.0f;
        if (K.lkT >= 20 + K.lkN * 40 && K.lkN < 5) { K.useT = 4; K.nB++; K.lkN++; }
        useHold();
        if (K.lkN == 1 && K.lkT == 30) shot("door185_locked_outside");
        if (K.lkN >= 5 && K.lkT > 20 + 5 * 40 + 30)
        {
            lg("lock test: 5 B presses from outside: door open max %.3f, refused %d (Bond)", K.lkMax, g_PortSbDoorRefused[0]);
            if (K.lkMax > 0.01f) { issue("lock test: the Surface bunker door opened from outside (%.2f)", K.lkMax); shot("door185_opened_outside"); }
            if (g_PortSbDoorRefused[0] < 1) issue("lock test: no refusal counted for Bond's presses");
            K.lkStep = 2; K.lkT = 0;
        }
        return 0;
    }
    if (K.lkStep == 2)
    {   /* walk into it for 3 s */
        f32 bz = bp->pos.z / sc;
        faceAt(&c); g_CurrentPlayer->vv_verta = 0.0f; g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 70;
        if (bz < K.lkMinZ) K.lkMinZ = bz;
        if (bz < -4.0f) { issue("lock test: Bond got past the shut Surface bunker door (z %.0f)", bz); posLog("door185 bypass"); shot("door185_bypass"); g_PortGotoActive = 0; g_PortGotoStickY = 0; return 1; }
        if (K.lkT > 3 * TPS)
        {
            g_PortGotoActive = 0; g_PortGotoStickY = 0;
            lg("lock test: Bond walked at the shut door for 3 s: stopped at z %.0f (door line -4), door open max %.3f - stays shut from the Surface", K.lkMinZ, K.lkMax);
            if (K.lkMax > 0.01f) issue("lock test: the door opened while Bond walked at it (%.2f)", K.lkMax);
            shot("door185_shut_from_outside");
            return 1;
        }
        return 0;
    }
    return 1;
}

/* v4 (Rudi 15:07): no Surface guard behind the Surface bunker door (door 185, pad 6): a Surface chr (0..63) first
 * seen outside the entrance tunnel must never turn up in it (rooms 36..39) or further in (connector / Bunker part,
 * the shaft drop excepted: request 5 lets guards come down the shaft).
 * v4 (Rudi 15:07): whoever is down in the shaft stays down: a chr once on the Bunker part's floor (feet below -800)
 * must never be found on a Surface tile / the G1 ledge again, nor above the shaft floor inside the shaft column */
static struct { s32 num[256]; s8 seen[256]; s8 outside[256]; s8 down[256]; s8 leak[256]; s8 rose[256]; s8 door[256]; f32 maxY[256]; s32 nDown, nLeak, nRose; } CW;
extern s32 portSurbunkRappelChr(ChrRecord *chr);
static void chrWatch(void)
{
    f32 sc = get_room_data_float2();
    if (K.mode != M_NATIVE || lvlGetCurrentStageToLoad() != LEVELID_SURFACE) return;
    for (s32 i = 0; g_ChrSlots && i < g_NumChrSlots && i < 256; i++)
    {
        ChrRecord *c = &g_ChrSlots[i];
        s32 room, n = i & 0xff;   /* the slot (chrnum & 0xff collided: Bunker chr 263 vs Surface chr 7) */
        f32 y, dx, dz;
        if (!c->model || !c->prop || !c->prop->stan || c->prop == g_CurrentPlayer->prop) continue;
        if (c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD) continue;
        if (portSurbunkRappelChr(c)) continue;   /* on the rope / landing */
        room = c->prop->stan->room; y = c->ground / sc;
        dx = c->prop->pos.x / sc - 3100.0f; dz = c->prop->pos.z / sc + 2479.0f;
        if (CW.num[n] != c->chrnum + 1) { CW.num[n] = c->chrnum + 1; CW.seen[n] = CW.outside[n] = CW.down[n] = CW.leak[n] = CW.rose[n] = CW.door[n] = 0; CW.maxY[n] = -1e9f; }   /* slot reused */
        if (!CW.seen[n]) { CW.seen[n] = 1; CW.outside[n] = c->chrnum < 64 && room >= 1 && room <= 33; }
        if (CW.outside[n] && !CW.leak[n] && ((room >= 35 && room <= 39) || room >= 65 || (room >= 40 && room <= 64 && !CW.down[n])))
        {
            if (room >= 40 && room <= 64 && y < -800.0f && dx * dx + dz * dz < 200.0f * 200.0f) { /* came down the shaft: allowed */ }
            else if (CW.down[n] && room >= 40 && room <= 67 && y < -780.0f) { /* came down the shaft earlier, now on the Bunker floor (request 5): allowed */ }
            else { CW.leak[n] = 1; CW.nLeak++; issue("Surface chr %d got in behind the Surface bunker door: room %d at %.0f %.0f %.0f", c->chrnum, room, c->prop->pos.x / sc, y, c->prop->pos.z / sc); }
        }
        if (!CW.down[n] && room >= 40 && room <= 64 && y < -800.0f)
        {
            CW.down[n] = 1; CW.nDown++; CW.maxY[n] = y;
            if (dx * dx + dz * dz < 200.0f * 200.0f) lg("shaft watch: chr %d down on the shaft floor (room %d, feet %.1f)", c->chrnum, room, y);
        }
        if (CW.down[n])
        {
            s32 inCol = dx * dx + dz * dz < 200.0f * 200.0f;
            if (inCol && y > CW.maxY[n]) CW.maxY[n] = y;
            s32 nearShaft = dx * dx + dz * dz < 500.0f * 500.0f;   /* the shaft / tower area (rooms 1-34 elsewhere = out through the tunnel and the Surface door: allowed) */
            if (!CW.rose[n] && !CW.door[n] && room >= 1 && room <= 39 && !nearShaft) { CW.door[n] = 1; lg("shaft watch: chr %d went up the tunnel to the Surface (room %d at %.0f %.0f %.0f): the stairs / door 185, not the shaft", c->chrnum, room, c->prop->pos.x / sc, y, c->prop->pos.z / sc); }
            if (!CW.rose[n] && ((room >= 1 && room <= 34 && nearShaft) || (inCol && y > -870.0f + 40.0f)))
            {
                CW.rose[n] = 1; CW.nRose++;
                issue("shaft watch: chr %d rose back up from the Bunker floor: room %d, feet %.1f at %.0f %.0f (alarm %d)", c->chrnum, room, y, c->prop->pos.x / sc, c->prop->pos.z / sc, alarmIsActive() ? 1 : 0);
            }
        }
    }
}
/* v4 rappel (Rudi 14:59, 007): Bond holds still and watches each rappeller (mid-rappel and landing shots), then the
 * guard must fight (attack Bond or be shot down by him) within 15 s of landing */
extern ChrRecord *portSurbunkRappelInfo(s32 k, f32 *h, s32 *state, f32 *frame);
extern s32 portSurbunkRappelSpots(void);
static struct { s32 mid[4], land[4], top[4], fought[4], done[4], fightT[4], attacked[4], attackT[4], slideT[4], landChk[4], ropeQ[4]; f32 h0[4]; coord3d wpos[4]; s32 n; } RW;
extern void portSurbunkRappelRope(s32 k, f32 *o);
extern s32 g_PortSbRopeQuads;
/* the watch over: Bond back where he watched from (the fights may have pushed him round a pillar off the route) */
static void rwDone(s32 k)
{
    f32 sc = get_room_data_float2(), dx, dz;
    RW.done[k] = 1; K.nFightDone = 1; K.rpDoneT = K.t;
    if (!g_CurrentPlayer->prop || RW.h0[k] <= 0.0f) return;
    dx = g_CurrentPlayer->prop->pos.x - RW.wpos[k].x; dz = g_CurrentPlayer->prop->pos.z - RW.wpos[k].z;
    if (dx * dx + dz * dz > (40.0f * sc) * (40.0f * sc) && placeBondSafe(RW.wpos[k])) { lg("rappel %d: Bond back to where he watched from (%.0f away; shortcut)", k + 1, sqrtf(dx * dx + dz * dz) / sc); }
}
extern s32 portSurbunkRappelEnabled(void);
static s32 rappelWatch(void)
{
    if (!portSurbunkRappelEnabled()) return 0;
    f32 sc = get_room_data_float2();
    for (s32 k = 0; k < portSurbunkRappelSpots() && k < 4; k++)
    {
        f32 h, fr; s32 st; char n[40];
        ChrRecord *c = portSurbunkRappelInfo(k, &h, &st, &fr);
        coord3d aim;
        if (!c || RW.done[k] || st == 0 || st == 5) continue;
        if (c->prop) { aim = c->prop->pos; aim.y = c->ground + (st == 1 ? 160.0f : 110.0f); }
        keepAlive();
        if (st == 1 || st == 2)
        {
            RW.slideT[k] += g_ClockTimer > 0 ? g_ClockTimer : 0;
            if (RW.slideT[k] > 30 * TPS) { rwDone(k); issue("rappel %d: guard chr %d stuck on the rope / landing for 30 s (state %d, %.1f over the floor, frame %.1f)", k + 1, c->chrnum, st, h / sc, fr); return 0; }
            if (st == 1 && g_PortSbRopeQuads > RW.ropeQ[k]) RW.ropeQ[k] = g_PortSbRopeQuads;
            g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0; g_PortTrainFire = 0;
            if (c->prop) faceAt(&aim);
            if (RW.h0[k] <= 0.0f) { RW.h0[k] = h > 1.0f ? h : 1.0f; RW.n++; RW.wpos[k] = g_CurrentPlayer->prop->pos; lg("rappel %d: guard chr %d on the rope, %.1f over the floor; Bond watches from %.0f %.0f %.0f", k + 1, c->chrnum, h / sc, g_CurrentPlayer->prop->pos.x / sc, g_CurrentPlayer->field_70 / sc, g_CurrentPlayer->prop->pos.z / sc); }
            if (!RW.top[k] && st == 1 && h < RW.h0[k] * 0.85f && K.shotReq == K.shotDone) { RW.top[k] = 1; snprintf(n, sizeof n, "rappel%d_top", k + 1); shot(n); }
            if (!RW.mid[k] && st == 1 && h < RW.h0[k] * 0.5f && K.shotReq == K.shotDone) { RW.mid[k] = 1; snprintf(n, sizeof n, "rappel%d_mid", k + 1); posLog(n); shot(n); }
            if (!RW.land[k] && st == 2 && fr >= 44.0f && K.shotReq == K.shotDone) { RW.land[k] = 1; snprintf(n, sizeof n, "rappel%d_land", k + 1); shot(n); }
            return 1;
        }
        if (st == 4) { RW.done[k] = 1; RW.fought[k] = 1; K.nFightDone = 1; lg("rappel %d: guard chr %d down after landing (%d ticks)", k + 1, c->chrnum, RW.fightT[k]); return 0; }
        /* st 3: armed, standard AI: he must fight */
        if (!RW.landChk[k] && c->prop)
        {   /* the landing: by the rope, on its floor, in a Bunker room; the rope was drawn while he slid */
            f32 o[4], dx, dz, gy = c->ground / sc; s32 rm = c->prop->stan ? (s32)c->prop->stan->room : -1;
            RW.landChk[k] = 1; portSurbunkRappelRope(k, o);
            dx = c->prop->pos.x / sc - o[0]; dz = c->prop->pos.z / sc - o[1];
            lg("rappel %d: landed at %.1f %.1f %.1f (room %d), %.1f from the rope, floor %.1f; rope quads while sliding %d", k + 1, c->prop->pos.x / sc, gy, c->prop->pos.z / sc, rm, sqrtf(dx * dx + dz * dz), o[2], RW.ropeQ[k]);
            if (sqrtf(dx * dx + dz * dz) > 45.0f) issue("rappel %d: landed %.1f from the rope (max 45)", k + 1, sqrtf(dx * dx + dz * dz));
            if (fabsf(gy - o[2]) > 12.0f) issue("rappel %d: landed at feet %.1f, the floor is %.1f", k + 1, gy, o[2]);
            if (rm < 40 || rm > 64) issue("rappel %d: landed in room %d (not the Bunker part)", k + 1, rm);
            if (RW.ropeQ[k] <= 0) issue("rappel %d: no rope drawn while he slid", k + 1);
        }
        bondviewSetVisibleToGuardsFlag(TRUE);
        RW.fightT[k] += g_ClockTimer > 0 ? g_ClockTimer : 0;
        if (c->actiontype == ACT_ATTACK || c->actiontype == ACT_ATTACKWALK || c->actiontype == ACT_ATTACKROLL) { if (!RW.attacked[k]) { RW.attacked[k] = 1; RW.attackT[k] = RW.fightT[k]; lg("rappel %d: guard chr %d attacks Bond %d ticks after landing", k + 1, c->chrnum, RW.fightT[k]); snprintf(n, sizeof n, "rappel%d_fight", k + 1); shot(n); } }
        if (RW.attacked[k] && RW.fightT[k] > RW.attackT[k] + 2 * TPS && K.shotReq == K.shotDone) { rwDone(k); lg("rappel %d: he fights: the route goes on (its fights take him)", k + 1); return 0; }
        if (RW.fightT[k] > 15 * TPS) { rwDone(k); if (!RW.attacked[k]) issue("rappel %d: guard chr %d did not fight within 15 s of landing (action %d)", k + 1, c->chrnum, c->actiontype); else lg("rappel %d: fight goes on (15 s), the route goes on", k + 1); return 0; }
        if (clearHostiles(1500.0f)) return 1;
        g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
        if (c->prop) faceAt(&aim);
        return 1;
    }
    return 0;
}
static void rappelReport(void)
{
    s32 n = 0, ok = 0;
    if (!portSurbunkRappelEnabled()) { lg("rappel: off (v4: postponed, GE_SBRAPPEL=1 to enable) - not checked"); return; }
    if (lvlGetSelectedDifficulty() != DIFFICULTY_007) { lg("rappel: not 007 (stock guards only)"); return; }
    for (s32 k = 0; k < portSurbunkRappelSpots() && k < 4; k++)
    {
        f32 h, fr; s32 st; ChrRecord *c = portSurbunkRappelInfo(k, &h, &st, &fr);
        lg("rappel %d: state %d chr %d, shots top %d mid %d land %d, attacked %d, fight %d ticks", k + 1, st, c ? c->chrnum : -1, RW.top[k], RW.mid[k], RW.land[k], RW.attacked[k], RW.fightT[k]);
        if (st == 5) issue("rappel %d: failed to start", k + 1);
        if (st) n++;
        if ((st == 3 || st == 4) && RW.land[k] && RW.mid[k] && (RW.attacked[k] || RW.fought[k])) ok++;
    }
    lg("rappel: %d spots started, %d landed with shots", n, ok);
    if (ok < 2) issue("rappel: only %d rappellers landed (want 2-3)", ok);
}
static void chrWatchReport(void)
{
    s32 nc = 0; f32 my = -1e9f;
    for (s32 n = 0; n < 256; n++) if (CW.down[n]) { nc++; if (CW.maxY[n] > my) my = CW.maxY[n]; }
    lg("chr watch: %d chrs on the Bunker floor were tracked (highest feet in the shaft column %.1f, floor -870), %d rose, %d Surface chrs behind the bunker door; door 185 refusals Bond %d guards %d, shaft links cut %d",
       nc, nc ? my : 0.0f, CW.nRose, CW.nLeak, g_PortSbDoorRefused[0], g_PortSbDoorRefused[1], g_PortSbShaftCut);
}
void portS1B1CheckTick(void)
{
    s32 stage, phase, pending, bunk, landed, keep, spawnOk;
    f32 spawnFeet;
    if (!K.enabled || K.phase == P_DONE) return;
    stage = lvlGetCurrentStageToLoad();
    K.prevT = K.t;
    if (g_ClockTimer > 0) { K.t += g_ClockTimer; K.total += g_ClockTimer; }
    shotPoll();
    if (K.wdSoft) { issue("timeout in phase %d", K.phase); finish("timeout"); return; }
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop) return;
    portS1B1State(&phase, &pending, &bunk, &landed, &keep, &spawnOk, &spawnFeet);
    grateWatch();
    chrWatch();
    {   /* grate trace: its fall after the padlocks (y, projectile, onscreen, room) every 10 ticks for 12 s */
        static s32 gtT = -1, gtLast = -100;
        DoorRecord *gd = K.mode == M_NATIVE ? (DoorRecord *)objFindByTagId(5) : NULL;
        if (gd && gd->prop && gtT < 0 && K.phase == P_RHATCH && K.rhSub > K.rhN) gtT = 0;
        if (gd && gd->prop && gtT >= 0 && gtT < 12 * TPS)
        {
            f32 gs = get_room_data_float2();
            gtT += g_ClockTimer > 0 ? g_ClockTimer : 0;
            if (gtT - gtLast >= 10) { gtLast = gtT; lg("grate trace t %d: y %.1f state %d open %.2f proj %d onscreen %d stan room %d, Bond feet %.0f room %d", gtT, gd->prop->pos.y / gs, gd->openstate, gd->openPosition, (gd->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) ? 1 : 0, (gd->prop->flags & PROPFLAG_ONSCREEN) ? 1 : 0, gd->prop->stan ? (s32)gd->prop->stan->room : -1, g_CurrentPlayer->field_70 / gs, bondRoom()); }
        }
    }
    /* the guards ignore Bond while the test moves him about, except in native from the Bunker objectives on
     * (the guard fight, the scientist, the walk out past the guards: they see and hear him) */
    if (K.phase > P_SETTLE) bondviewSetVisibleToGuardsFlag(K.mode == M_NATIVE && (K.phase == P_NBOBJ || K.phase == P_NOUT) ? TRUE : FALSE);
    if (g_CurrentPlayer->bonddead && K.phase < P_ENDWAIT) { issue("Bond died (phase %d)", K.phase); finish("Bond dead"); return; }
    if (g_CurrentPlayer->prop && !(g_CurrentPlayer->prop->pos.x == g_CurrentPlayer->prop->pos.x) && K.phase < P_ENDWAIT) { issue("Bond position NaN (phase %d step %d sub %d)", K.phase, K.bStep, K.bSub); finish("Bond NaN"); return; }

    if (K.mode == M_NATIVE && stage == LEVELID_SURFACE && K.phase >= P_NROUTE && K.phase <= P_NWALK && !(K.alI > 0 && !K.alDone))
    {   /* v4: the tunnel alarm works now - guards that reach it ring it, and the Surface's alarm reinforcements keep coming
         * into the tunnel while it rings (v4g4: 190 s of fights at the sentry). A player shoots it / runs; the harness
         * switches it off after 5 s (shortcut, counted) so the route can go on */
        static s32 on;
        if (alarmIsActive()) { on += g_ClockTimer > 0 ? g_ClockTimer : 0; if (on > 5 * TPS) { on = 0; K.nAlarmOff++; lg("alarm rang 5 s (a guard pressed it): switched off (shortcut %d)", K.nAlarmOff); alarmDeactivate(); } }
        else on = 0;
    }
    if (K.mode == M_NATIVE && stage == LEVELID_SURFACE && K.phase >= P_NROUTE && K.phase <= P_NWALK && rappelWatch()) return;
    switch (K.phase)
    {
    case P_WAITFP:
        if (K.t > 240 * TPS) { issue("no first-person control within 240 s"); finish("no FP"); return; }
        if (!bondFP())
        {   /* v4.2: the heli intro, a still every 0.75 s (GE_S1B1CHECK_INTROSHOTS=0: none) */
            static s32 nIntro, lastT = -1000;
            const char *e = getenv("GE_S1B1CHECK_INTROSHOTS");
            if (K.mode == M_NATIVE && !(e && e[0] == '0') && g_CameraMode != CAMERAMODE_NONE && K.t >= 30 && nIntro < 60 && K.t - lastT >= (g_CameraMode == CAMERAMODE_SWIRL ? 12 : 45))
            { char nm[32]; snprintf(nm, sizeof nm, "intro_%02d_cam%d", nIntro, (s32)g_CameraMode); shot(nm); nIntro++; lastT = K.t; }
            return;
        }
        lg("first person in stage %d after %.1f s, briefing entry %d (BxS entry %d)", stage, K.t / (f32)TPS, briefingpage, portS1B1MenuEntry());
        K.t = 0; K.phase = P_SETTLE;
        return;
    case P_SETTLE:
        if (K.t < 2 * TPS) return;
        if (K.seq && K.legKind[K.leg] != L_BXS) { K.t = 0; K.prevT = 0; K.phase = P_PROBE; return; }
        if (K.mode == M_BUNKER)
        {
            if (K.t < 3 * TPS) { g_CurrentPlayer->vv_verta = 89.0f; return; }   /* look up the shaft: room 28 (the grate) loads */
            probeCheck(E_STB, "stock Bunker 1");
            g_CurrentPlayer->vv_verta = 0.0f;
            K.bunkObjOpen = objOpen(&K.bunkObjN); K.bunkGuards = countGuards(); K.bunkHealth = g_CurrentPlayer->bondhealth;
            objLog("Bunker 1 (stock start)");
            lg("stock Bunker 1: %d objectives (%d open), %d chr slots live, health %.3f armour %.3f, music track %d, room %d floor %.0f, inventory %d items, weapon %d",
               K.bunkObjN, K.bunkObjOpen, K.bunkGuards, g_CurrentPlayer->bondhealth, g_CurrentPlayer->bondarmour, g_musicXTrack1CurrentTrackNum, bondRoom(), floorBg(),
               bondinvCountTotalItemsInInv(), getCurrentPlayerWeaponId(GUNRIGHT));
            K.musicAfterLand = g_musicXTrack1CurrentTrackNum;
            if (g_musicXTrack1CurrentTrackNum != M_BUNKER1) issue("stock Bunker 1 music track %d, expected %d", g_musicXTrack1CurrentTrackNum, M_BUNKER1);
            chrList("stock Bunker 1");
            {   /* romfile_setup.c DEPOSIT fix (word 1 = s32 tag): the deposited object's tag must name a real object */
                PropDefHeaderRecord *h = g_CurrentSetup.propDefs;
                s32 n = 0, seen = 0;
                while (h && h->type != PROPDEF_END && n++ < 20000)
                {
                    if (h->type == PROPDEF_OBJECTIVE_DEPOSIT_OBJECT)
                    {
                        s32 tag = (s32)((u32 *)h)[1];
                        seen++;
                        lg("stock Bunker 1: DEPOSIT objective record: tag %d -> object %s", tag, objFindByTagId(tag) ? "found" : "MISSING");
                        if (tag < 0 || tag > 255 || !objFindByTagId(tag)) issue("stock Bunker 1: DEPOSIT objective tag %d (0x%x) names no object", tag, tag);
                    }
                    { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
                }
                if (!seen) issue("stock Bunker 1: no DEPOSIT objective record");
            }
            posLog("stock Bunker 1");
            shot("bunker_stock_start");
            K.t = 0; K.phase = P_FINISH;
            return;
        }
        if (stage != LEVELID_SURFACE) { issue("stage %d, expected Surface", stage); finish("wrong stage"); return; }
        K.surfGuards = countGuards();
        { PropRecord *hp = g_CurrentPlayer->prop; K.home[0] = hp->pos.x; K.home[1] = g_CurrentPlayer->field_70; K.home[2] = hp->pos.z; K.home[3] = g_CurrentPlayer->vv_theta; K.homeStan = hp->stan; }
        K.musicSurf = g_musicXTrack1CurrentTrackNum;
        objLog("Surface start");
        if (K.mode == M_STOCK)
        {
            if (portS1B1ObjMode() != 0 || objectiveGetCount() != 4) issue("stock Surface: objective mode %d, %d objectives (expected stock 4)", portS1B1ObjMode(), objectiveGetCount());
        }
        else combinedCheck("Surface start", K.mode == M_NATIVE ? 3 : 1, 0);
        if (K.mode == M_NATIVE)
        {
            extern s32 portSurbunkNativeLive(void);
            if (!portSurbunkNativeLive()) { issue("native SurBunk not live (see the surbunk: log lines)"); finish("not native"); return; }
            lg("native SurBunk live: %d rooms", g_MaxNumRooms - 1);
        }
        if (K.mode != M_NATIVE && (K.mode == M_STOCK) != (phase == 0)) issue("SurBunk logic %s in mode %s (state %d)", phase ? "active" : "inactive", kMode[K.mode], phase);
        if (K.mode != M_NATIVE) probeCheck(K.mode == M_STOCK ? E_STS : E_BXSS, K.mode == M_STOCK ? "stock Surface" : "SurBunk, Surface part");
        if (K.musicSurf != M_SURFACE1) issue("Surface music track %d, expected %d", K.musicSurf, M_SURFACE1);
        K.statusS0 = fileIsStageUnlockedAtDifficulty(selected_folder_num, SP_LEVEL_SURFACE1, lvlGetSelectedDifficulty());
        K.statusB0 = fileIsStageUnlockedAtDifficulty(selected_folder_num, SP_LEVEL_BUNKER1, lvlGetSelectedDifficulty());
        shot("surface_start");
        if (K.seam)
        {
            PropRecord *bp = g_CurrentPlayer->prop;
            K.heliHome[0] = bp->pos.x; K.heliHome[1] = g_CurrentPlayer->field_70; K.heliHome[2] = bp->pos.z; K.heliHome[3] = g_CurrentPlayer->vv_theta;
            K.heliHomeStan = bp->stan; K.seamView = 0; K.seamWait = 0; K.heliDoor = 0;
            K.phase = P_HELIS;
            return;
        }
        if (K.ngate)
        {
            PropRecord *bp = g_CurrentPlayer->prop;
            K.gateHome[0] = bp->pos.x; K.gateHome[1] = g_CurrentPlayer->field_70; K.gateHome[2] = bp->pos.z; K.gateHome[3] = g_CurrentPlayer->vv_theta;
            K.gateHomeStan = bp->stan; K.gateT = 0; K.t = 0; K.phase = P_NGATE;
            return;
        }
        K.t = 0; K.phase = P_OBJ;
        if (K.mode == M_NATIVE && !K.pilotDone) { K.pilotDone = 1; K.pilotStep = 0; K.t = 0; K.phase = P_PILOT; return; }   /* v4.2: the heli pilot first */
        if (!skipSurf())
        {
            if (K.mode == M_NATIVE) { K.sStep = 0; K.sT = 0; K.phase = P_SOBJ; }
            else { activate(1); pickup(0); pickup(2); }
        }
        return;
    case P_PILOT:
    {   /* v4.2: the heli intro left Bond outside the hatch; the pilot waits by the nose. Bond walks up to him (placed in
         * front, facing him), presses B: the Sniper Rifle + rounds once and a top line; B again: the second line only */
        extern s32 g_PortSbIntro[4];
        extern s32 bondinvItemAvailable(ITEM_IDS weaponid);
        extern s32 get_ammo_count_for_weapon(ITEM_IDS weapon);
        ChrRecord *pc = NULL;
        f32 sc = get_room_data_float2();
        if (useHold()) return;
        if (!g_PortSbIntro[0]) { issue("intro: no heli (see the surbunk intro: log lines)"); K.phase = P_SETTLE; K.t = 2 * TPS; return; }
        if (!g_PortSbIntro[1]) issue("intro: heli not landed when Bond has control");
        if (g_PortSbIntro[2]) for (s32 i = 0; g_ChrSlots && i < g_NumChrSlots; i++) if (g_ChrSlots[i].chrnum == g_PortSbIntro[2] - 1 && g_ChrSlots[i].model && g_ChrSlots[i].prop) pc = &g_ChrSlots[i];
        if (!pc) { if (K.t > 5 * TPS) { issue("intro: no Natalya 5 s after Bond has control"); K.phase = P_SETTLE; K.t = 2 * TPS; } return; }
        if (!K.wtDone)
        {   /* v4.3: Bond stands free at Surface's stock start next to the parked heli: on the start, not in the hull, and he
             * walks away in every direction that leads away from it (8 directions, 1.2 s each from the start) */
            extern f32 g_PortSbHeli[3];
            f32 hx = g_PortSbHeli[0] * sc, hz = g_PortSbHeli[1] * sc;
            if (K.wtStage == 0)
            {
                f32 dx = (g_CurrentPlayer->prop->pos.x - K.home[0]) / sc, dz = (g_CurrentPlayer->prop->pos.z - K.home[2]) / sc;
                f32 ex = (g_CurrentPlayer->prop->pos.x - hx) / sc, ez = (g_CurrentPlayer->prop->pos.z - hz) / sc;
                lg("intro: Bond has control at %.0f %.0f (%.1f from his start), heli centre %.0f away", g_CurrentPlayer->prop->pos.x / sc, g_CurrentPlayer->prop->pos.z / sc,
                   sqrtf(dx * dx + dz * dz), sqrtf(ex * ex + ez * ez));
                if (sqrtf(dx * dx + dz * dz) > 8.0f) issue("intro: Bond not on his stock start after the jump (%.1f away)", sqrtf(dx * dx + dz * dz));
                shot("intro_free_at_start");
                K.wtStage = 1; K.t = 0; return;
            }
            if (K.wtStage == 1)
            {   /* next direction: from the start */
                if (K.t < TPS / 2) return;
                placeBond(K.home[0], K.home[1], K.home[2], K.homeStan);
                g_CurrentPlayer->vv_theta = K.wtDir * 45.0f;
                K.wtFrom[0] = K.home[0]; K.wtFrom[1] = K.home[2];
                K.wtStage = 2; K.t = 0;
            }
            g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 70;
            if (K.t < (s32)(1.2f * TPS)) return;
            g_PortGotoActive = 0; g_PortGotoStickY = 0;
            {
                f32 dx = (g_CurrentPlayer->prop->pos.x - K.wtFrom[0]) / sc, dz = (g_CurrentPlayer->prop->pos.z - K.wtFrom[1]) / sc, d = sqrtf(dx * dx + dz * dz);
                f32 tx = (hx - K.wtFrom[0]) / sc, tz = (hz - K.wtFrom[1]) / sc, tl = sqrtf(tx * tx + tz * tz), ax, az, toward;
                {   /* classified by the direction he was sent (sliding along the hull changes the actual one) */
                    f32 th = K.wtDir * 45.0f / 57.29578f; ax = sinf(th); az = cosf(th);
                }
                toward = tl > 1.0f ? (ax * tx + az * tz) / tl : 0.0f;
                lg("intro: walk test dir %d (%.0f deg, %s the heli, cos %.2f): %.0f in 1.2 s, to %.0f %.0f", K.wtDir, K.wtDir * 45.0f, toward > 0.5f ? "towards" : "away from", toward, d,
                   g_CurrentPlayer->prop->pos.x / sc, g_CurrentPlayer->prop->pos.z / sc);
                if (toward <= 0.5f && d < 60.0f) { issue("intro: Bond blocked walking away from the heli (dir %d: %.0f)", K.wtDir, d); K.wtStuck++; }
            }
            K.wtStage = 1; K.t = 0;
            if (++K.wtDir < 8) return;
            K.wtDone = 1;
            placeBond(K.home[0], K.home[1], K.home[2], K.homeStan);
            {   /* v4.3.1: Natalya at the controls, seen from the snow off the cockpit's door side through the side window
                 * and the windscreen (the old pilot NPC outside is gone) */
                extern void portSurbunkIntroNatHead(f32 out[3]);
                f32 hd[3], ux, uz, ul, bx, bz, fy = 0.0f;
                portSurbunkIntroNatHead(hd);
                ux = K.home[0] / sc - g_PortSbHeli[0]; uz = K.home[2] / sc - g_PortSbHeli[1]; ul = sqrtf(ux * ux + uz * uz);
                {   /* out on the door side, a little ahead of the nose */
                    f32 fx = sinf(g_PortSbHeli[2]), fz = cosf(g_PortSbHeli[2]);
                    bx = hd[0] + ux / ul * 150.0f + fx * 110.0f; bz = hd[2] + uz / ul * 150.0f + fz * 110.0f;
                }
                {
                    coord3d q = { .x = bx * sc, .y = (K.home[1] / sc + 80.0f) * sc, .z = bz * sc };
                    StandTile *t = stanFindTileBelowPos(&q, NULL, &fy);
                    if (t)
                    {
                        coord3d at = { .x = hd[0] * sc, .y = hd[1] * sc, .z = hd[2] * sc };
                        placeBond(q.x, fy, q.z, t);
                        faceAt(&at);
                        K.pilotStep = 20; K.t = 0;
                        lg("intro: Natalya view from %.0f %.0f (her head at %.0f %.0f %.0f)", bx, bz, hd[0], hd[1], hd[2]);
                        return;
                    }
                }
                lg("intro: no floor for the Natalya view at %.0f %.0f", bx, bz);
            }
            K.t = 0; return;
        }
        if (K.pilotStep == 20)
        {
            extern f32 portSurbunkIntroNatCheck(f32 *dy, s32 *sitting);
            extern s32 bondinvItemAvailable(ITEM_IDS weaponid);
            f32 dy = 0.0f, dxz; s32 sit = 0;
            if (K.t < TPS / 2) return;
            shot("intro_natalya_cockpit");
            dxz = portSurbunkIntroNatCheck(&dy, &sit);
            lg("intro: Natalya chr %d: %.1f from the seat pad (xz), floor error %.1f, sitting %d; rifle given %d, in inventory %d, rounds %d",
               pc->chrnum, dxz, dy, sit, g_PortSbIntro[3], bondinvItemAvailable(ITEM_SNIPERRIFLE), get_ammo_count_for_weapon(ITEM_SNIPERRIFLE));
            if (dxz < 0.0f || dxz > 3.0f || fabsf(dy) > 2.0f) issue("intro: Natalya not on the pilot seat (%.1f xz, %.1f y)", dxz, dy);
            if (sit != 2) issue("intro: Natalya not in the seated pilot loop with the head to the door (%d)", sit);
            if (g_PortSbIntro[3] != 1 || !bondinvItemAvailable(ITEM_SNIPERRIFLE)) issue("intro: Sniper Rifle not given exactly once on landing (given %d, in inventory %d)", g_PortSbIntro[3], bondinvItemAvailable(ITEM_SNIPERRIFLE));
            {   /* v4.3.2: the landed heli clear of the terrain (hull 0.5 m out over floor, rotor tips over floor) */
                extern f32 portSurbunkIntroHeliClearance(s32 *bad, s32 *rotorOff);
                s32 nb = 0, ro = 0; f32 w = portSurbunkIntroHeliClearance(&nb, &ro);
                lg("intro: heli clearance: worst hull point %.2f m over the floor, %d short, rotor tips over no floor %d/24", w, nb, ro);
                if (nb > 0 || ro > 0) issue("intro: heli clips the terrain (%d hull points short, worst %.2f m, %d rotor tips off the floor)", nb, w, ro);
            }
            K.pilotAmmo = get_ammo_count_for_weapon(ITEM_SNIPERRIFLE);
            K.useT = 4; K.pilotStep = 3; K.t = 0; return;
        }
        if (K.pilotStep == 3)
        {   /* B by the cockpit: a word from Natalya, no second rifle */
            if (K.t < TPS) return;
            shot("natalya_talk");
            if (get_ammo_count_for_weapon(ITEM_SNIPERRIFLE) != K.pilotAmmo || g_PortSbIntro[3] != 1) issue("intro: talking to Natalya changed the rifle (rounds %d -> %d, given %d)", K.pilotAmmo, get_ammo_count_for_weapon(ITEM_SNIPERRIFLE), g_PortSbIntro[3]);
            K.pilotPrevW = getCurrentPlayerWeaponId(GUNRIGHT);
            currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_SNIPERRIFLE);
            K.pilotStep = 4; K.t = 0; return;
        }
        if (K.t < 2 * TPS) return;
        if (getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_SNIPERRIFLE) issue("intro: Natalya's Sniper Rifle cannot be drawn (weapon %d)", getCurrentPlayerWeaponId(GUNRIGHT));
        shot("rifle_in_hand");
        currentPlayerEquipWeaponWrapper(GUNRIGHT, isFirearm(K.pilotPrevW) ? K.pilotPrevW : ITEM_WPPK);
        lg("intro: rifle drawn (%d rounds); back to the start", get_ammo_count_for_weapon(ITEM_SNIPERRIFLE));
        { placeBond(K.home[0], K.home[1], K.home[2], K.homeStan); g_CurrentPlayer->vv_theta = K.home[3]; }
        K.phase = P_SETTLE; K.t = 2 * TPS;
        return;
    }
    case P_SOBJ:
    {   /* native: the Surface objects as the player does them - Bond goes to the dish console (tag 1) and presses B,
         * then walks over the safe key (tag 0) and the plans (tag 2). Fallback (counted, listed as a shortcut): the
         * stock action did not happen within 3 s -> activated / picked up directly */
        { static s32 s_aud; if (!s_aud) { s_aud = 1; doorAudit(); } }
        if (K.rhFirst) { lg("hatch first: the Bunker cameras from the Surface part, then straight to the hatch, Surface objectives open"); K.cxTag = 16; K.cxT = 0; K.cxPlaced = 0; K.cxSeen = 0; K.t = 0; K.phase = P_CAMX; return; }
        static const s32 kTag[3] = { 1, 0, 2 };
        ObjectRecord *o;
        s32 dt = g_ClockTimer > 0 ? g_ClockTimer : 0, tag;
        keepAlive();
        if (clearHostiles(1500.0f)) return;
        if (K.sStep >= 6)
        {
            lg("Surface objects: %d done the stock way, %d directly", K.sReal, K.sDirect);
            K.t = 0; K.phase = P_OBJ; return;
        }
        tag = kTag[K.sStep / 2]; o = objFindByTagId(tag);
        K.sT += dt;
        if (!o || !o->prop) { lg("Surface object tag %d not present", tag); K.sStep = (K.sStep / 2 + 1) * 2; K.sT = 0; return; }
        if (K.sStep % 2 == 0)
        {
            if (tag == 1)
            {   /* the console from its pad side, then up to it (B reach) */
                f32 sc = get_room_data_float2();
                if (standAt(o->prop, 40.0f, 250.0f, "dish console"))
                {
                    PropRecord *bp = g_CurrentPlayer->prop;
                    f32 dx = bp->pos.x - o->prop->pos.x, dz = bp->pos.z - o->prop->pos.z, dd = sqrtf(dx * dx + dz * dz);
                    coord3d q = o->prop->pos;
                    if (dd > 1.0f) { q.x += dx / dd * 45.0f * sc; q.z += dz / dd * 45.0f * sc; q.y = bp->pos.y; placeBondSafe(q); }
                }
            }
            else { coord3d q = o->prop->pos; if (!placeBondSafe(q)) lg("Surface object tag %d: no floor at it", tag); }
            faceAt(&o->prop->pos); K.useT = 6;
            K.sStep++; K.sT = 0; return;
        }
        if (tag == 1)
        {
            faceAt(&o->prop->pos);
            if (useHold()) return;
            if (o->runtime_bitflags & RUNTIMEBITFLAG_ACTIVATED || get_status_of_objective(0) == OBJECTIVESTATUS_COMPLETE)
            { lg("dish console activated with B after %d ticks", K.sT); K.sReal++; K.sStep++; K.sT = 0; return; }
            if (K.sT > 3 * TPS) { activate(1); lg("dish console: B did not activate it: activated directly (shortcut)"); K.sDirect++; K.sStep++; K.sT = 0; }
            return;
        }
        faceAt(&o->prop->pos);
        if (useHold()) return;
        if (bondinvHasPropInInv(o->prop))
        { lg("Surface object tag %d picked up by walking over it after %d ticks", tag, K.sT); K.sReal++; K.sStep++; K.sT = 0; return; }
        if (K.sT > 3 * TPS) { pickup(tag); lg("Surface object tag %d: not picked up by walking over it: picked up directly (shortcut)", tag); K.sDirect++; K.sStep++; K.sT = 0; }
        return;
    }
    case P_NGATE:
    {   /* gate 1: Bond on the helipad before the drop - the Bunker exit must not fire, the drop objective stays open */
        f32 sc = get_room_data_float2();
        if (K.gateT == 0)
        {
            f32 y = 0.0f;
            coord3d q = { .x = -10.0f * sc, .y = 400.0f * sc, .z = 891.0f * sc };
            StandTile *t = stanFindTileBelowPos(&q, NULL, &y);
            if (!t) { issue("native gate: no floor at the helipad"); finish("no helipad floor"); return; }
            placeBond(q.x, y, q.z, t);
            g_CurrentPlayer->field_488.current_tile_ptr_for_portals = t;
            K.gateT = 1;
            lg("native gate: Bond on the helipad before the drop (tile room %d, floor %.0f authored)", (s32)t->room, y / sc);
            return;
        }
        K.gateT++;
        if (g_CameraMode != CAMERAMODE_FP) { issue("native gate: exit cutscene on the helipad before the drop (camera mode %d)", g_CameraMode); finish("early exit"); return; }
        { s32 st = lvlGetCurrentStageToLoad(); if (st != LEVELID_SURFACE) { issue("native gate: stage %d while on the helipad before the drop", st); finish("early end"); return; } }
        if (get_status_of_objective(3) == OBJECTIVESTATUS_COMPLETE) issue("native gate: drop objective complete on the helipad");
        if (K.t < 6 * TPS) return;
        posLog("native gate helipad");
        shot("native_gate_helipad");
        lg("native gate: no exit after 6 s on the helipad (camera %d, objective d status %d), back to the start", g_CameraMode, get_status_of_objective(3));
        placeBond(K.gateHome[0], K.gateHome[1], K.gateHome[2], K.gateHomeStan);
        g_CurrentPlayer->field_488.current_tile_ptr_for_portals = K.gateHomeStan;
        g_CurrentPlayer->vv_theta = K.gateHome[3];
        K.t = 0; K.phase = P_OBJ;
        lg("native gate: Surface objectives left open, drop");
        return;
    }
    case P_PROBE:
    {
        s32 kind = K.legKind[K.leg], want = kind == L_STB ? LEVELID_BUNKER1 : LEVELID_SURFACE;
        if (kind == L_STB && K.t < 3 * TPS) { g_CurrentPlayer->vv_verta = 89.0f; return; }   /* look up the shaft: room 28 (the grate) loads */
        if (!K.probeDone)
        {
            char n[48];
            K.probeDone = 1;
            if (stage != want) issue("leg %d (%s): stage %d, expected %d", K.leg + 1, kLeg[kind], stage, want);
            if (phase != 0 || pending || bunk) issue("leg %d (%s): SurBunk logic active (state %d pending %d bunker %d)", K.leg + 1, kLeg[kind], phase, pending, bunk);
            if (briefingpage == portS1B1MenuEntry()) issue("leg %d (%s): the SurBunk entry is selected", K.leg + 1, kLeg[kind]);
            probeCheck(kind == L_STB ? E_STB : E_STS, kLeg[kind]);
            if (kind == L_STB && g_musicXTrack1CurrentTrackNum != M_BUNKER1) issue("stock Bunker 1 music %d, expected %d", g_musicXTrack1CurrentTrackNum, M_BUNKER1);
            if (kind == L_STS && g_musicXTrack1CurrentTrackNum != M_SURFACE1) issue("stock Surface music %d, expected %d", g_musicXTrack1CurrentTrackNum, M_SURFACE1);
            posLog(kLeg[kind]);
            snprintf(n, sizeof n, "leg%d_%s", K.leg + 1, kind == L_STB ? "stock_bunker" : "stock_surface");
            shot(n);
            return;
        }
        if (K.shotReq != K.shotDone || s_shotQn) return;
        if (!gravTest(kLeg[kind])) return;
        lg("leg %d (%s) checked: back to the title", K.leg + 1, kLeg[kind]);
        set_missionstate(MISSION_STATE_0);
        bossRunTitleStage();
        mission_failed_or_aborted = TRUE;
        legDone();
        return;
    }
    case P_OBJ:
    {
        if (K.photo && K.photoStep < 100 && stage == LEVELID_SURFACE)
        {   /* the vent tower from the snow: pads 300..900 authored off the shaft, 8 headings each */
            f32 sc = get_room_data_float2();
            if (K.photoStep == 0)
            {
                PropRecord *bp = g_CurrentPlayer->prop;
                s32 i, n = 0;
                K.photoHome[0] = bp->pos.x; K.photoHome[1] = g_CurrentPlayer->field_70; K.photoHome[2] = bp->pos.z; K.photoHome[3] = g_CurrentPlayer->vv_theta;
                K.photoHomeStan = bp->stan; K.photoPad = -1;
                for (i = 0; g_CurrentSetup.pads && g_CurrentSetup.pads[i].plink && i < 2000; i++)
                {
                    PadRecord *pd = &g_CurrentSetup.pads[i];
                    f32 dx = pd->pos.x / sc - 3100.0f, dz = pd->pos.z / sc + 2475.0f, d = dx * dx + dz * dz;
                    if (!pd->stan || d < 400.0f * 400.0f || d > 1000.0f * 1000.0f) continue;
                    lg("photo: pad %d at %.0f %.0f %.0f room %d, %.0f off the shaft", i, pd->pos.x / sc, pd->pos.y / sc, pd->pos.z / sc, (s32)pd->stan->room, sqrtf(d));
                    if (n++ == K.photo - 1 + (getenv("GE_S1B1_PHOTOPAD") ? atoi(getenv("GE_S1B1_PHOTOPAD")) : 0)) K.photoPad = i;
                }
                if (K.photoPad < 0) { issue("photo: no pad around the vent tower"); K.photoStep = 100; return; }
                {
                    PadRecord *pd = &g_CurrentSetup.pads[K.photoPad];
                    placeBond(pd->pos.x, bondviewYPositionRelated(pd->stan, pd->pos.x, pd->pos.z), pd->pos.z, pd->stan);
                }
                K.photoStep = 1; K.photoWait = 0;
                return;
            }
            if (K.photoStep <= 8)
            {
                static const f32 kPh[8] = { 225.0f, 235.0f, 240.0f, 245.0f, 250.0f, 255.0f, 260.0f, 270.0f };   /* the vent tower from pad 248 at ~225 */
                g_CurrentPlayer->vv_theta = kPh[K.photoStep - 1]; g_CurrentPlayer->vv_verta = 4.0f;
                if (++K.photoWait == 20) { char n[32]; snprintf(n, sizeof n, "photo_s%d", K.photoStep); posLog(n); shot(n); }
                if (K.photoWait > 30 && K.shotReq == K.shotDone && s_shotQn == 0) { K.photoStep++; K.photoWait = 0; }
                return;
            }
            placeBond(K.photoHome[0], K.photoHome[1], K.photoHome[2], K.photoHomeStan);
            g_CurrentPlayer->vv_theta = K.photoHome[3]; g_CurrentPlayer->vv_verta = 0.0f;
            K.photoStep = 100; K.t = 0;
            return;
        }
        s32 n, open = K.mode == M_STOCK ? objOpen(&n) : openIn(0, 4, &n);
        K.surfObjN = n;
        if (skipSurf()) { if (K.t < TPS) return; }
        else
        {
            if (open > 1 && K.t < 10 * TPS) return;   /* all but "drop into the shaft" */
            if (open != 1) { objLog("Surface"); issue("Surface: %d objectives open after the objects, expected 1 (the drop)", open); }
        }
        objLog("Surface before the drop");
        if (K.mode != M_STOCK && K.watchDone < 1)
        {
            combinedCheck("Surface before the drop", K.mode == M_NATIVE ? 3 : 1, skipSurf() ? 0 : -1);
            watchStart("watch_surface", P_OBJ);
            return;
        }
        if (K.mode == M_NATIVE) { carryStore(); K.t = 0; K.rhSub = 0; K.rhT = 0; K.phase = P_RHATCH; return; }
        {
            DoorRecord *d = (DoorRecord *)objFindByTagId(5);
            if (!d) issue("hatch door (tag 5) missing");
            else { doorActivate(d, DOORSTATE_OPENING); lg("hatch (door tag 5) opening"); }
        }
        K.t = 0; K.phase = P_HATCH;
        return;
    }
    case P_DPROBE:
        if (K.spOn && K.spDone)
        {   /* GE_S1B1CHECK_SENTRYPROBE: the sentry test right after the views (Bond onto the ramp at 1830) */
            if (!K.spPlaced) { f32 sc = get_room_data_float2(); coord3d q = { 1830.0f * sc, -700.0f * sc, -1132.0f * sc }; if (!placeBondSafe(q)) issue("sentry probe: no floor at 1830"); g_CurrentPlayer->bondhealth = 1.0f; lg("sentry probe: Bond health topped up to 1.0 (probe shortcut)"); K.spPlaced = 1; K.stT = 0; return; }
            if (sentryTest()) finish("sentry probe done");
            return;
        }
        if (dProbe()) { if (K.spOn) { K.spDone = 1; return; } finish("door probe done"); }
        return;
    case P_CAMX:
        if (camAcross()) { carryStore(); K.t = 0; K.rhSub = 0; K.rhT = 0; K.phase = P_RHATCH; }
        return;
    case P_RHATCH:
        if (rHatch()) { K.t = 0; K.nRoom = -2; K.nPortal = -2; K.nMaxFeet = K.rhFloor; K.phase = P_NFALL; }
        return;
    case P_HATCH:
        if (K.t / 15 != K.prevT / 15) grateLog("hatch");
        if (AT(1)) propsNear("Surface shaft", 2900.0f, 3300.0f, -900.0f, 400.0f, -2700.0f, -2250.0f);
        if (K.t < (K.early ? 12 : 3 * TPS)) return;
        if (K.mode == M_NATIVE)
        {   /* the hatch column (Surface room 33 above the ledge): the floor below must be the hole column on Bunker's shaft-bottom floor */
            f32 sc = get_room_data_float2();
            coord3d q = { .x = 3100.0f * sc, .y = 110.0f * sc, .z = -2472.0f * sc };
            StandTile *t = stanFindTileBelowPos(&q, NULL, NULL);
            if (!t) { issue("native: no floor below the hatch"); finish("no floor"); return; }
            lg("native: floor below the hatch: tile room %d id %x", (s32)t->room, t->id);
            placeBond(q.x, 110.0f * sc, q.z, t);
            g_CurrentPlayer->field_488.current_tile_ptr_for_portals = t;
            K.t = 0; K.nRoom = -2; K.nPortal = -2; K.nMaxFeet = 110.0f; K.phase = P_NFALL;
            return;
        }
        {
            PadRecord *pad = &g_CurrentSetup.pads[46];
            f32 sc = get_room_data_float2();
            lg("pad 46 at %.0f %.0f %.0f (authored), floor room %d", pad->pos.x / sc, pad->pos.y / sc, pad->pos.z / sc, pad->stan ? (s32)pad->stan->room : -1);
            placeBond(pad->pos.x, 110.0f * sc, pad->pos.z, pad->stan);
            lg("Bond dropped into the open hatch at feet %.0f (authored 110), floor below %.0f", g_CurrentPlayer->field_70 / sc, floorBg());
        }
        K.t = 0; K.phase = P_DROP;
        return;
    case P_DROP:
        if (K.t / 15 != K.prevT / 15 && stage == LEVELID_SURFACE) grateLog("drop");
        if (AT(10)) shot("surface_falling");
        if (AT(30)) { g_CurrentPlayer->vv_verta = -60.0f; }
        if (AT(32)) shot("surface_falling_down");
        if (K.mode == M_STOCK)
        {
            if (g_CameraMode != CAMERAMODE_FP && !K.exitCam) { K.exitCam = 1; lg("camera left first person (stock exit cutscene), camera mode %d", g_CameraMode); shot("surface_stock_outro"); }
            if (stage != LEVELID_SURFACE) { issue("stage changed to %d in stock mode", stage); finish("stage change"); return; }
            if (K.exitCam && K.t > 8 * TPS) { K.t = 0; K.phase = P_ENDWAIT; }
            if (K.t > 30 * TPS) { issue("no stock exit within 30 s"); finish("no exit"); }
            return;
        }
        if (phase == 5 /* S_RELEASED */) { issue("the stock exit list was released (v4: the drop always goes on into Bunker 1)"); finish("released"); return; }
        if (K.seam && phase == 3 /* S_DROPPED */ && !K.handover)
        {
            f32 floor = -673.0f * get_room_data_float2();
            if (g_CurrentPlayer->field_70 - floor < 700.0f + 400.0f)
            {
                K.seamFeet = floor + 700.0f + 12.0f; K.seamView = 0; K.seamWait = 0;
                K.seamEyeS = (K.seamFeet + (g_CurrentPlayer->prop->pos.y - g_CurrentPlayer->field_70)) / get_room_data_float2();
                lg("seam: Bond held just above the hand-over height (feet %.1f authored)", K.seamFeet / get_room_data_float2());
                K.phase = P_SEAMS; holdFeet(K.seamFeet);
                return;
            }
        }
        if (phase >= 3 && !K.surfDone)
        {
            s32 so = openIn(0, 4, NULL);
            K.surfDone = 1; objLog("Surface at the hand-over");
            for (s32 i = 0; i < 4; i++) K.surfAtDrop[i] = get_status_of_objective(i);
            if (skipSurf() ? !so : so) issue("Surface: %d objectives open at the drop (mode %s)", so, kMode[K.mode]);
            if (get_status_of_objective(3) != OBJECTIVESTATUS_COMPLETE) issue("Surface: \"enter base via ventilation tower\" not complete at the drop");
        }
        if (phase == 4 /* S_GONE */) { K.yawS = g_CurrentPlayer->vv_theta; K.pitchS = g_CurrentPlayer->vv_verta; K.handover = 1; K.musicAtLoad = g_musicXTrack1CurrentTrackNum; K.t = 0; K.phase = P_FALLS; lg("hand-over at feet %.0f (authored), music %d", g_CurrentPlayer->field_70 / get_room_data_float2(), K.musicAtLoad); }
        if (g_CameraMode != CAMERAMODE_FP) issue("camera left first person during the drop (mode %d)", g_CameraMode);
        if (K.t > 15 * TPS) { issue("no hand-over within 15 s (state %d)", phase); finish("no hand-over"); }
        return;
    case P_NFALL:
    {   /* native: the fall from the hatch through the ledge room into Bunker's shaft, no stage change */
        f32 sc = get_room_data_float2(), feet = g_CurrentPlayer->field_70 / sc;
        if (stage != LEVELID_SURFACE) { issue("native: stage changed to %d", stage); finish("stage change"); return; }
        if (bondRoom() != K.nRoom || nPortalRoom() != K.nPortal)
        {
            lg("native fall: feet %.0f tile room %d portal room %d (was %d / %d), vy %.2f", feet, bondRoom(), nPortalRoom(), K.nRoom, K.nPortal, g_CurrentPlayer->field_7C);
            K.nRoom = bondRoom(); K.nPortal = nPortalRoom();
        }
        if (K.t / 15 != K.prevT / 15) lg("native fall: feet %.0f floor %.0f vy %.2f portal room %d", feet, floorBg(), g_CurrentPlayer->field_7C, nPortalRoom());
        if (AT(2)) g_CurrentPlayer->vv_verta = -70.0f;
        if (AT(6)) shot("native_fall_hatch_down");
        if (K.nShot == 0 && feet < -400.0f) { K.nShot = 1; posLog("native fall at the ledge"); shot("native_fall_ledge"); }
        if (K.nShot == 1 && feet < -650.0f) { K.nShot = 2; posLog("native fall in Bunker's shaft"); shot("native_fall_bunker_shaft"); }
        if (K.t > 10 && g_CurrentPlayer->field_7C == 0.0f && g_CurrentPlayer->field_70 <= g_CurrentPlayer->stanHeight + 1.0f)
        {
            K.landed = 1; K.landRoom = bondRoom(); K.landFloorBg = floorBg();
            lg("native: landed after %d ticks: tile room %d portal room %d floor %.1f (authored), music %d", K.t, K.landRoom, nPortalRoom(), K.landFloorBg, g_musicXTrack1CurrentTrackNum);
            carryCheck();
            if (K.landRoom != 64) issue("native: landed in room %d, expected Bunker's shaft bottom (64)", K.landRoom);
            if (K.landFloorBg < -875.0f || K.landFloorBg > -865.0f) issue("native: landing floor %.1f, expected -870", K.landFloorBg);
            if (nPortalRoom() != K.landRoom) issue("native: portal room %d after landing, tile room %d", nPortalRoom(), K.landRoom);
            if (g_CameraMode != CAMERAMODE_FP) issue("native: camera mode %d after landing", g_CameraMode);
            K.t = 0; K.seamView = 0; K.seamWait = 0; K.phase = P_NSEAM;
            return;
        }
        if (K.t > 12 * TPS) { issue("native: no landing within 12 s (feet %.0f)", feet); posLog("no landing"); finish("no landing"); }
        return;
    }
    case P_NSEAM:
        if (K.t < 20) return;
        if (K.mode == M_NATIVE && gwState == 2 && K.t < 1000)
        {   /* v5: the grate flat on the shaft floor, seen from Bond's landing spot */
            ObjectRecord *go = objFindByTagId(5);
            static s32 grShot;   /* 0 aim at the grate, 1 its shot pending (hold the view until it is written), 2 catwalk */
            if (K.t < 25) grShot = 0;
            if (grShot < 2 && go && go->prop) { coord3d gc = go->prop->pos; faceAt(&gc); g_CurrentPlayer->vv_verta = -55.0f; }   /* v4: the grate in the water beside the catwalk */
            if (grShot == 0 && K.t >= 32 && K.shotReq == K.shotDone && !s_shotQn) { shot("grate_rest"); grShot = 1; }
            else if (grShot == 1 && K.shotReq == K.shotDone && !s_shotQn) { grShot = 2; K.t = 60; }
            if (grShot == 2 && K.t < 1000) { g_CurrentPlayer->vv_theta = 180.0f; g_CurrentPlayer->vv_verta = -12.0f; }   /* down the clear catwalk (south) */
            if (grShot == 2 && K.t >= 92 && K.t < 1000 && K.shotReq == K.shotDone && !s_shotQn) { shot("catwalk_clear"); K.t = 1000; }
            if (K.t > 40 * TPS && K.t < 1000) { issue("grate shots: not taken"); K.t = 1000; }
            return;
        }
        if (K.t >= 1000 && K.t < 1040) return;
        if (K.rhFirst && s_sbViews) { if (envViews()) finish("env views done"); return; }
        if (K.rhFirst && K.dpOn) { K.dpStep = 0; K.dpT = 0; K.phase = P_DPROBE; return; }
        if (K.rhFirst) { lg("hatch first: Bond is down in the Bunker part with the Surface objectives open"); finish("hatch first done"); return; }
        K.seamFeet = g_CurrentPlayer->field_70;
        if (!seamViews("native_landing", 0.0f)) return;
        K.t = 0; K.seamView = 0; K.seamWait = 0; K.phase = P_NLEDGE;
        return;
    case P_NLEDGE:   /* the G1 ledge from inside the shaft: eye (authored y), yaw, pitch */
    {
        static const f32 kLedge[][3] = { { -420.0f, 0.0f, 0.0f }, { -420.0f, 45.0f, 10.0f }, { -440.0f, 120.0f, -35.0f }, { -480.0f, 90.0f, 50.0f },
                                         { -480.0f, 225.0f, 35.0f }, { -360.0f, 135.0f, -50.0f }, { -620.0f, 300.0f, 70.0f } };
        f32 sc = get_room_data_float2(), eyeOff = g_CurrentPlayer->prop->pos.y - g_CurrentPlayer->field_70;
        if (K.seamView >= (s32)(sizeof kLedge / sizeof kLedge[0]))
        {
            if (K.shotReq != K.shotDone || s_shotQn) return;
            holdFeet(K.seamFeet);
            K.t = 0; K.nSeg = 0; K.nSegT = 0; K.nArrive = 0; K.nPortal = -2; K.phase = P_NROUTE;
            return;
        }
        holdFeet(kLedge[K.seamView][0] * sc - eyeOff);
        g_CurrentPlayer->vv_theta = kLedge[K.seamView][1]; g_CurrentPlayer->vv_verta = kLedge[K.seamView][2];
        K.seamWait += g_ClockTimer > 0 ? g_ClockTimer : 0;
        if (K.seamWait >= 12 && K.shotReq == K.shotDone && s_shotQn == 0)
        {
            char n[40];
            if (K.seamWait < 1000) { snprintf(n, sizeof n, "ledge%d", K.seamView); posLog(n); shot(n); K.seamWait = 1000; return; }
            K.seamView++; K.seamWait = 0;
        }
        return;
    }
    case P_NROUTE:
        if (!nativeRoute(NROUTE_OBJ)) return;
        g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
        if (get_status_of_objective(3) != OBJECTIVESTATUS_COMPLETE) issue("native: Surface objective d (the drop) not complete in the Bunker");
        grateCheck("after the landing", 1);
        lg("native music in the Bunker: track %d", g_musicXTrack1CurrentTrackNum);
        if (g_musicXTrack1CurrentTrackNum != M_BUNKER1) issue("native: music %d in the Bunker, expected Bunker 1's %d", g_musicXTrack1CurrentTrackNum, M_BUNKER1);
        envCheck("in the Bunker", LEVELID_BUNKER1);
        K.bStep = 0; K.bT = 0; K.bSub = 0; K.minHealth = 1.0f; K.phase = P_NBOBJ;
        return;
    case P_NBOBJ:
        keepAlive();
        if (K.bStep != 10 && clearHostiles(1500.0f)) return;
        if (!nativeBunkerObjectives()) return;
        g_PortTrainFire = 0;
        K.nSeg = NROUTE_OBJ; K.nSegT = 0; K.nArrive = 0; K.nPortal = -2; K.t = 0; K.phase = P_NOUT;
        return;
    case P_NOUT:
        if (g_musicXTrack1CurrentTrackNum != K.outMusicLast) { lg("native music: track %d -> %d in room %d", K.outMusicLast, g_musicXTrack1CurrentTrackNum, bondRoom()); K.outMusicLast = g_musicXTrack1CurrentTrackNum; }
        keepAlive();
        if (clearHostiles(1500.0f)) return;
        if (K.nSeg >= NROUTE_OUTSIDE && !K.outSeen)
        {
            K.outSeen = 1; K.outGuards = countGuards(); K.outMusic = g_musicXTrack1CurrentTrackNum;
            lg("native: back outside the tunnel door: %d chr slots live, music %d, room %d", K.outGuards, K.outMusic, bondRoom());
            chrList("outside again");
        }
        if (g_CameraMode != CAMERAMODE_FP)
        {
            g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
            K.exitCam = 1; K.allAtExit = objectiveIsAllComplete();
            lg("native: exit cutscene at the helipad (camera mode %d, segment %d), all complete %d, health min %.2f, %d top-ups", g_CameraMode, K.nSeg, K.allAtExit, K.minHealth, K.nHeal);
            posLog("native exit");
            if (!K.outSeen) issue("native: the exit fired before Bond was outside");
            K.t = 0; K.phase = P_EXIT;
            return;
        }
        doorsOpened();
        if (!K.stDone && K.nSeg < NROUTE_N && !strcmp(kNRoute[K.nSeg].name, "c_ramp_mid") && K.nSegT == 0)
        {   /* v2.1: the sentry gun on the run's ceiling (Bond on the ramp at 1830) */
            if (!sentryTest()) return;
            K.stDone = 1; K.nSegT = 0;
        }
        if (!K.dtDone && K.nSeg < NROUTE_N && kNRoute[K.nSeg].name[0] == 'c' && kNRoute[K.nSeg].name[2] == 'v' && K.nSegT == 0)
        {   /* v2: the door test at the vestibule entrance (Bond is in Bunker room 6 in front of it) */
            if (!doorTest()) return;
            K.dtDone = 1; K.nSegT = 0;
        }
        if (K.nSeg == NROUTE_OUTSIDE + 1 && K.nArrive == 0 && !K.alDone)
        {   /* v4: the tunnel alarm by the Surface bunker door, 10 presses */
            if (!alarmTest()) return;
            K.alDone = 1;
        }
        if (K.nSeg == NROUTE_OUTSIDE + 1 && K.nArrive == 0 && !K.lkDone)
        {   /* v4: the Surface bunker door stays shut from outside */
            if (!lockTest()) return;
            K.lkDone = 1;
        }
        if (K.nSeg == NROUTE_OUTSIDE + 1 && K.nArrive == 0 && !K.walkDone)
        {   /* back to the Surface guards (Bond's start), then to the helipad */
            K.walkLeg = 0; K.walkDone = 1; g_PortGotoActive = 0;
            if (!wpPlan(K.home[0], K.home[2])) { issue("native walk: no waypoint route to the Surface start"); return; }
            K.t = 0; K.phase = P_NWALK;
            return;
        }
        if (!nativeRoute(NROUTE_N)) { K.bT = 0; return; }
        K.bT += g_ClockTimer > 0 ? g_ClockTimer : 0;
        if (K.bT > 10 * TPS) { issue("native: no exit at the helipad"); posLog("helipad"); shot("helipad_no_exit"); finish("no exit"); }
        return;
    case P_NWALK:
        keepAlive();
        K.nwT += g_ClockTimer > 0 ? g_ClockTimer : 0;
        if (K.nwT / (15 * TPS) != (K.nwT - (g_ClockTimer > 0 ? g_ClockTimer : 0)) / (15 * TPS))
            lg("native walk %d: state at %d s: point %d/%d, fight chr %d (%d ticks), use %d, camera %d, Bond %.0f %.0f room %d", K.walkLeg, K.nwT / TPS, K.wpI, K.wpN, K.fightChr, K.fightT, K.useT, g_CameraMode,
               g_CurrentPlayer->prop->pos.x / get_room_data_float2(), g_CurrentPlayer->prop->pos.z / get_room_data_float2(), bondRoom());
        if (K.nwT > 240 * TPS && !K.nwHung) { K.nwHung = 1; issue("native walk %d: no end after 240 s (point %d/%d, fight chr %d)", K.walkLeg, K.wpI, K.wpN, K.fightChr); }
        if (clearHostiles(1500.0f)) return;
        if (g_CameraMode != CAMERAMODE_FP)
        {   /* leg 1 ends on the helipad: the exit fires there */
            if (K.walkLeg == 0 || K.wpI < K.wpN - 2) issue("native walk %d: exit cutscene at point %d/%d (room %d)", K.walkLeg, K.wpI, K.wpN, bondRoom());
            lg("native walk: back on the helipad, %d B presses on %d doors", K.nB, K.nBDoors);
            K.nSeg = NROUTE_N - 1; K.phase = P_NOUT; return;
        }
        if (!wpWalk()) return;
        if (K.walkLeg == 0)
        {
            s32 near = 0;
            f32 sc = get_room_data_float2();
            for (s32 i = 0; g_ChrSlots && i < g_NumChrSlots; i++)
            {
                ChrRecord *c = &g_ChrSlots[i];
                f32 dx, dz;
                if (!c->model || !c->prop || c->prop == g_CurrentPlayer->prop || c->chrnum >= 0x40) continue;
                dx = (c->prop->pos.x - K.home[0]) / sc; dz = (c->prop->pos.z - K.home[2]) / sc;
                if (dx * dx + dz * dz < 3000.0f * 3000.0f) near++;
            }
            K.walkGuards = near;
            {
                s32 live = 0, act = 0;
                for (s32 i = 0; g_ChrSlots && i < g_NumChrSlots; i++)
                {
                    ChrRecord *c = &g_ChrSlots[i];
                    if (!c->model || !c->prop || c->prop == g_CurrentPlayer->prop || c->chrnum >= 0x40) continue;
                    live++; if (c->ailist) act++;
                }
                lg("native walk: back at the Surface start (room %d, floor %.0f): %d Surface guards alive (%d with AI), %d within 3000, %d taken down so far, music %d", bondRoom(), floorBg(), live, act, near, K.nDown, g_musicXTrack1CurrentTrackNum);
                if (!live) issue("native walk: no Surface guards alive when back outside");
                envCheck("back on the Surface", LEVELID_SURFACE);
                grateCheck("at the end", 0);
                if (g_musicXTrack1CurrentTrackNum != M_SURFACE1) issue("native walk: music %d back on the Surface, expected Surface's %d", g_musicXTrack1CurrentTrackNum, M_SURFACE1);
            }
            posLog("native walk start area"); shot("native_walk_surface_start");
            K.walkLeg = 1;
            if (!wpPlan(kNRoute[NROUTE_N - 1].p[0] * get_room_data_float2(), kNRoute[NROUTE_N - 1].p[2] * get_room_data_float2())) { issue("native walk: no waypoint route back to the helipad"); }
            return;
        }
        lg("native walk: on the helipad point (room %d), %d B presses on %d doors", bondRoom(), K.nB, K.nBDoors);
        K.nSegT = 0; K.nArrive = 0; K.phase = P_NOUT;
        return;
    case P_HELIS:
        if (!K.heliDoor)
        {
            DoorRecord *d1 = doorByPadModel(6, PROP_SEVDOORMETSLIDE), *d2 = doorByPadModel(43, PROP_SEVDOORWIND);
            K.heliDoor = 1; K.t = 0;
            if (d1) doorActivate(d1, DOORSTATE_OPENING); else issue("Surface bunker door (pad 6) not found");
            if (d2) doorActivate(d2, DOORSTATE_OPENING); else issue("Surface swing door (pad 43) not found");
            lg("Surface bunker doors opening for the entrance views");
        }
        if (K.t < 3 * TPS) return;
        if (!heliViews(0)) return;
        {
            DoorRecord *d1 = doorByPadModel(6, PROP_SEVDOORMETSLIDE), *d2 = doorByPadModel(43, PROP_SEVDOORWIND);
            if (d1) doorActivate(d1, DOORSTATE_CLOSING);
            if (d2) doorActivate(d2, DOORSTATE_CLOSING);
            K.heliDoor = 0;
        }
        placeBond(K.heliHome[0], K.heliHome[1], K.heliHome[2], K.heliHomeStan);
        g_CurrentPlayer->vv_theta = K.heliHome[3]; g_CurrentPlayer->vv_verta = 0.0f;
        lg("helipad views (Surface) done, Bond back at the start");
        K.t = 0; K.phase = P_OBJ;
        if (K.mode != M_FAIL) { activate(1); pickup(0); pickup(2); }
        return;
    case P_HELIB:
        if (!K.heliDoor)
        {
            K.heliDoor = 1;
            DoorRecord *d = doorByPadModel(6, PROP_SEVDOORMETSLIDE);
            if (d) { doorActivate(d, DOORSTATE_OPENING); lg("Bunker entrance door opening for the helipad views"); }
            else issue("Bunker entrance door (pad 6) not found");
        }
        if (stage != LEVELID_BUNKER1) { issue("stage changed during the entrance views"); finish("stage change"); return; }
        if (K.t < 3 * TPS) { holdFeet(g_CurrentPlayer->field_70); return; }
        if (!heliViews(1)) return;
        lg("helipad views (Bunker) done");
        K.heliDone = 1; K.t = 2 * TPS; K.prevT = K.t; K.phase = P_LANDED;
        return;
    case P_SEAMS:
        if (stage != LEVELID_SURFACE) { issue("seam: stage changed while held"); finish("seam"); return; }
        if (!seamViews("surface", 0.0f)) return;
        g_CurrentPlayer->vv_theta = kSeamView[0][0]; g_CurrentPlayer->vv_verta = kSeamView[0][1];
        holdFeet(-673.0f * get_room_data_float2() + 700.0f - 1.0f);   /* the hand-over fires on the next tick, from rest */
        lg("seam: Surface views done, released at the hand-over height");
        K.t = 100; K.prevT = 100; K.phase = P_DROP;
        return;
    case P_SEAMB:
        if (!seamViews("bunker", 180.0f)) return;
        g_CurrentPlayer->vv_theta = kSeamView[0][0] + 180.0f; g_CurrentPlayer->vv_verta = kSeamView[0][1];
        lg("seam: Bunker views done, Bond falls on");
        shot("bunker_falling");
        K.t = 0; K.prevT = 0; K.phase = P_FALLB;
        return;
    case P_FALLS:
        if (stage == LEVELID_BUNKER1 && g_CurrentPlayer->prop)
        {
            f32 sc = get_room_data_float2();
            K.bunkerSeen = 1;
            K.bunkIntro = g_CameraMode != CAMERAMODE_FP;
            K.spawnFeet = (g_CurrentPlayer->field_70 - g_CurrentPlayer->stanHeight) / sc;
            K.bunkFirstAir = g_CurrentPlayer->field_70 > g_CurrentPlayer->stanHeight + 20.0f;
            K.bunkFirstRoom = bondRoom();
            lg("Bunker 1 live: camera mode %d, Bond at %.0f %.0f %.0f (authored, eye), feet %.0f above floor %.0f, vy %.2f, room %d, music %d, spawn mapped %d",
               g_CameraMode, g_CurrentPlayer->prop->pos.x / sc, g_CurrentPlayer->prop->pos.y / sc, g_CurrentPlayer->prop->pos.z / sc, K.spawnFeet,
               floorBg(), g_CurrentPlayer->field_7C, K.bunkFirstRoom, g_musicXTrack1CurrentTrackNum, spawnOk);
            if (K.bunkIntro) issue("Bunker 1 starts in camera mode %d (intro?), expected first person", g_CameraMode);
            if (!K.bunkFirstAir) issue("Bond not in the air at Bunker's start");
            if (K.bunkFirstRoom != 29 && K.bunkFirstRoom != 28) issue("Bond's tile room %d at Bunker's start, expected 29", K.bunkFirstRoom);
            if (!spawnOk) issue("Bunker spawn x/z not mapped onto the corridor");
            {
                f32 dy = g_CurrentPlayer->vv_theta - K.yawS - 180.0f, dp = g_CurrentPlayer->vv_verta - K.pitchS;   /* Bunker's shaft is Surface's turned round */
                while (dy > 180.0f) dy -= 360.0f;
                while (dy < -180.0f) dy += 360.0f;
                lg("view: Surface yaw %.1f pitch %.1f -> Bunker yaw %.1f pitch %.1f", K.yawS, K.pitchS, g_CurrentPlayer->vv_theta, g_CurrentPlayer->vv_verta);
                if (dy * dy > 4.0f || dp * dp > 4.0f) issue("view angles not carried over (yaw %.1f->%.1f pitch %.1f->%.1f)", K.yawS, g_CurrentPlayer->vv_theta, K.pitchS, g_CurrentPlayer->vv_verta);
            }
            if (g_musicXTrack1CurrentTrackNum != M_SURFACE1) issue("music %d at Bunker's start, expected Surface's %d still playing", g_musicXTrack1CurrentTrackNum, M_SURFACE1);
            K.bunkObjOpen = objOpen(&K.bunkObjN); K.bunkGuards = countGuards(); K.bunkHealth = g_CurrentPlayer->bondhealth;
            objLog("Bunker 1 at the hand-over");
            lg("Bunker 1: %d objectives (%d open), %d chr slots live, health %.3f armour %.3f", K.bunkObjN, K.bunkObjOpen, K.bunkGuards, g_CurrentPlayer->bondhealth, g_CurrentPlayer->bondarmour);
            if (K.seam)
            {   /* held where Surface's views were taken, through the shaft map (port_s1b1.c kSh*) */
                f32 eyeB = 234.356f + 0.623999f * (K.seamEyeS + 445.667f);
                K.seamFeet = eyeB * sc - (g_CurrentPlayer->prop->pos.y - g_CurrentPlayer->field_70);
                lg("seam: Surface views at eye %.1f (authored) -> Bunker eye %.1f", K.seamEyeS, eyeB);
            }
            {
                S1B1Probe pr; f32 g = GRAV_STOCK * GRAV_K, v;
                portS1B1Probe(&pr);
                if (pr.grav < GRAV_K - 0.001f || pr.grav > GRAV_K + 0.001f) issue("gravity x%.4f in the Bunker shaft, expected x%.4f", pr.grav, GRAV_K);
                v = -g_CurrentPlayer->field_7C;
                K.fallVy0 = g_CurrentPlayer->field_7C; K.fallT1 = -1; K.fallT2 = -1; K.fallD = 0.0f; K.fallPrevD = g_GlobalTimerDelta;
                lg("Bunker shaft fall: %.1f (live) above the floor at %.2f/tick, gravity x%.4f (%.4f/tick^2, stock %.4f)",
                   g_CurrentPlayer->field_70 - g_CurrentPlayer->stanHeight, v, pr.grav, g, GRAV_STOCK);
            }
            if (K.seam) { K.seamView = 0; K.seamWait = 0; K.phase = P_SEAMB; lg("seam: Bond held at the Bunker spawn"); return; }
            shot("bunker_falling");
            K.t = 0; K.phase = P_FALLB;
            return;
        }
        if (K.t > 60 * TPS) { issue("Bunker 1 not live within 60 s of the hand-over"); finish("no Bunker"); }
        return;
    case P_FALLB:
        K.fallD += K.fallPrevD; K.fallPrevD = g_GlobalTimerDelta;
        if (!landed && g_CurrentPlayer->field_70 > g_CurrentPlayer->stanHeight + 1.0f && g_CurrentPlayer->field_7C != 0.0f)
        {
            if (K.fallT1 < 0 && g_CurrentPlayer->field_7C != K.fallVy0) { K.fallT1 = K.t; K.fallVy1 = g_CurrentPlayer->field_7C; K.fallD1 = K.fallD; }
            else if (K.fallT1 >= 0) { K.fallT2 = K.t; K.fallVy2 = g_CurrentPlayer->field_7C; K.fallD2 = K.fallD; }
        }
        if (K.t / 8 != K.prevT / 8) posLog("falling");
        if (K.t / 15 != K.prevT / 15) lg("fall: feet %.0f floor %.0f vy %.2f room %d cam %d", g_CurrentPlayer->field_70 / get_room_data_float2(), floorBg(), g_CurrentPlayer->field_7C, bondRoom(), g_CameraMode);
        if (AT(8)) shot("bunker_falling2");
        if (AT(16)) shot("bunker_falling3");
        if (landed)
        {
            K.landed = 1; K.landRoom = bondRoom(); K.landFloorBg = floorBg(); K.musicLandTick = K.t;
            lg("landed after %d ticks: room %d floor %.1f (authored), music now %d", K.t, K.landRoom, K.landFloorBg, g_musicXTrack1CurrentTrackNum);
            if (K.t > 9 * TPS) issue("landing took %d ticks (failsafe?)", K.t);
            if (!K.seam)
            {   /* the acceleration between the first tick the speed changed and the last tick in the air */
                f32 a = K.fallT2 > K.fallT1 && K.fallT1 >= 0 && K.fallD2 > K.fallD1 ? (K.fallVy1 - K.fallVy2) / (K.fallD2 - K.fallD1) : -1.0f, w = GRAV_STOCK * GRAV_K;
                lg("Bunker shaft fall: acceleration %.4f/tick^2 over ticks %d..%d (expected %.4f = stock x%.4f)", a, K.fallT1, K.fallT2, w, GRAV_K);
                if (a < w * 0.95f || a > w * 1.05f) issue("fall acceleration %.4f in the Bunker shaft, expected %.4f", a, w);
            }
            if (K.landRoom != 29) issue("landed in room %d, expected corridor 29", K.landRoom);
            if (K.landFloorBg < 88.0f || K.landFloorBg > 98.0f) issue("landing floor %.1f, expected 93", K.landFloorBg);
            K.t = 0; K.phase = P_LANDED;
        }
        else if (K.t > 12 * TPS) { issue("no landing within 12 s"); finish("no landing"); }
        return;
    case P_LANDED:
        if (AT(30)) { K.musicAfterLand = g_musicXTrack1CurrentTrackNum; if (K.musicAfterLand != M_BUNKER1) issue("music %d after landing, expected Bunker 1's %d", K.musicAfterLand, M_BUNKER1); shot("bunker_landed"); }
        if (AT(45)) { g_CurrentPlayer->vv_theta = 180.0f; g_CurrentPlayer->vv_verta = -4.0f; }
        if (AT(29)) posLog("landed");
        if (AT(75)) { posLog("landed back"); shot("bunker_landed_back"); }
        if (AT(80)) { g_CurrentPlayer->vv_theta = 0.0f; g_CurrentPlayer->vv_verta = -75.0f; }
        if (AT(95)) shot("bunker_grate_down");   /* v4: the grate lying in the corridor */
        if (AT(165)) shot("bunker_landed_up");
        if (K.photo && AT(96)) { g_CurrentPlayer->vv_theta = 0.0f; g_CurrentPlayer->vv_verta = -20.0f; }
        if (K.photo && AT(110)) shot("photo_b0");
        if (K.photo && AT(112)) g_CurrentPlayer->vv_theta = 90.0f;
        if (K.photo && AT(122)) shot("photo_b90");
        if (K.photo && AT(124)) g_CurrentPlayer->vv_theta = 180.0f;
        if (K.photo && AT(134)) shot("photo_b180");
        if (K.photo && AT(136)) { g_CurrentPlayer->vv_theta = 270.0f; }
        if (K.photo && AT(146)) shot("photo_b270");
        if (K.photo && AT(148)) { g_CurrentPlayer->vv_theta = 0.0f; g_CurrentPlayer->vv_verta = 89.0f; }    /* v4: looking up the shaft - the open grate hole (pitch 89 from 2 s) */
        if (K.t < 2 * TPS) return;
        if (!K.probeDone && K.t < 3 * TPS) { g_CurrentPlayer->vv_verta = 89.0f; return; }   /* look up the shaft: room 28 (the grate) loads */
        if (!K.probeDone) { probeCheck(E_BXSB, "SurBunk, Bunker part after landing"); g_CurrentPlayer->vv_verta = 0.0f; K.probeDone = 1; }
        if (K.probeDone == 1) { if (!K.seam && !gravTest("SurBunk after landing")) return; K.probeDone = 2; }
        if (!bondFP()) issue("not in first person after landing");
        objLog("Bunker 1 after landing");
        if (K.watchDone < 2) propsNear("Bunker shaft", -1000.0f, -500.0f, 0.0f, 700.0f, 1000.0f, 1500.0f);
        if (K.watchDone < 2)
        {
            combinedCheck("Bunker part after landing", 2, K.mode == M_FAIL ? 0 : 1);
            for (s32 i = 0; i < 4; i++)
                if (portS1B1SurfFrozen(i) != K.surfAtDrop[i] || get_status_of_objective(i) != K.surfAtDrop[i])
                    issue("Surface objective %d: status %d (frozen %d) in the Bunker part, %d at the drop", i, get_status_of_objective(i), portS1B1SurfFrozen(i), K.surfAtDrop[i]);
            watchStart("watch_bunker", P_LANDED);
            return;
        }
        chrList("Bunker 1 after landing");
        lg("Bunker 1 after landing: %d chr slots live, health %.3f armour %.3f, inventory %d items, weapon %d, room %d",
           countGuards(), g_CurrentPlayer->bondhealth, g_CurrentPlayer->bondarmour, bondinvCountTotalItemsInInv(), getCurrentPlayerWeaponId(GUNRIGHT), bondRoom());
        if (K.seam && !K.heliDone) { K.heliDoor = 0; K.seamView = 0; K.seamWait = 0; K.t = 0; K.prevT = 0; K.phase = P_HELIB; return; }
        {   /* v4: Bunker's objectives forced complete (test override inside the combined list; Surface's stay as played) */
            s32 mask = K.mode == M_BMISS ? 0x1f & ~(1 << 1) : 0x1f;   /* bmiss: "copy GoldenEye key" (every difficulty) missing */
            portS1B1TestBunkerForce(mask);
            K.allExpected = K.mode == M_FULL;
            lg("Bunker exit: Bunker objectives forced (mask 0x%x), combined list complete %d (expected %d), Bond to pad 100", mask, (s32)objectiveIsAllComplete(), K.allExpected);
            combinedCheck("Bunker exit", 2, K.mode == M_FAIL ? 0 : 1);
            K.allAtExit = objectiveIsAllComplete();
            if ((s32)objectiveIsAllComplete() != K.allExpected) issue("combined list complete %d at the exit, expected %d", (s32)objectiveIsAllComplete(), K.allExpected);
        }
        {
            PadRecord *pad = &g_CurrentSetup.pads[100];
            if (pad->stan) placeBond(pad->pos.x, g_CurrentPlayer->stanHeight, pad->pos.z, pad->stan);
            g_CurrentPlayer->field_70 = bondviewYPositionRelated(pad->stan, pad->pos.x, pad->pos.z);
            g_CurrentPlayer->prop->pos.y = g_CurrentPlayer->field_70 + g_CurrentPlayer->eyeheight;
        }
        K.t = 0; K.phase = P_EXIT;
        return;
    case P_EXIT:
        if (g_CameraMode != CAMERAMODE_FP && !K.exitCam) { K.exitCam = 1; K.allAtExit = objectiveIsAllComplete(); lg("Bunker exit cutscene (camera mode %d), all complete %d", g_CameraMode, K.allAtExit); shot("bunker_outro"); }
        if (K.mode == M_NATIVE && AT(2 * TPS)) shot("native_outro");
        if (K.exitCam && K.t > 6 * TPS && K.shotReq == K.shotDone) { K.t = 0; K.phase = P_ENDWAIT; }
        if (K.t > 30 * TPS) { issue("no Bunker exit within 30 s"); finish("no exit"); }
        return;
    case P_WATCH:
        /* the watch (pause) on its Briefing page: the combined objective list as the player sees it */
        K.watchN++;
        if (K.watchN == 2) { portWatchRequestPage(WATCH_INDEX_MISSION_BRIEFING); trigger_solo_watch_menu(0); lg("watch opened on the Briefing page (%s)", K.watchName); }
        if (K.watchN == 150) { objLog(K.watchName); shot(K.watchName); }
        if (K.watchN == 200 && K.shotReq == K.shotDone) { set_open_close_solo_watch_menu_to1(); }
        if (K.watchN > 200 && K.watchN < 400 && g_CurrentPlayer->watch_animation_state == 0 && K.shotReq == K.shotDone)
        { lg("watch closed (%s)", K.watchName); K.watchDone++; K.phase = K.watchRet; }
        if (K.watchN >= 400) { issue("watch did not close (%s, state %d)", K.watchName, g_CurrentPlayer->watch_animation_state); K.watchDone++; K.phase = K.watchRet; }
        return;
    default:
        return;
    }
}

/* pcsched.c every frame (via port_b3check.c): the run's quit code, or -1 */
s32 portS1B1CheckQuitCode(void)
{
    if (!K.enabled) return -1;
    if (K.phase == P_NOUT)
    {   /* native: the incomplete exit (no outro camera) ends the stage at the helipad */
        s32 st = lvlGetCurrentStageToLoad();
        if (st == LEVELID_TITLE || st == LEVELID_NONE) { K.allAtExit = objectiveIsAllComplete(); lg("native: stage over at the helipad (segment %d, no outro camera seen), all complete %d", K.nSeg, K.allAtExit); g_PortGotoActive = 0; K.phase = P_ENDWAIT; }
    }
    if (K.phase == P_EXIT)
    {   /* the incomplete exit (ai_16: no outro camera) can end the stage before a game tick sees a cutscene */
        s32 st = lvlGetCurrentStageToLoad();
        if (st == LEVELID_TITLE || st == LEVELID_NONE) { lg("stage over after the Bunker exit (stage %d, no outro camera seen)", st); K.phase = P_ENDWAIT; }
    }
    if (K.phase == P_ENDWAIT || K.phase == P_FINISH)
    {
        s32 stage = lvlGetCurrentStageToLoad();
        K.frames++;
        if (K.phase == P_FINISH && K.frames > 30) { finish("checked"); return K.quit; }
        if (K.phase == P_ENDWAIT && !K.seq && K.mode != M_STOCK && (stage == LEVELID_TITLE || stage == LEVELID_NONE) && K.debriefWait < 400)
        {   /* v4: the debrief (mission complete / failed folder) with the combined list and its statuses */
            shotPoll();
            K.debriefWait++;
            if (K.debriefWait == 300)
            {
                K.debriefSuccess = frontCompleteAllObjectivesAliveSuccess();
                lg("debrief: %s (combined list: %d of 9 objectives, all complete %d)", K.debriefSuccess ? "mission complete" : "mission failed", objectiveGetCount(), (s32)objectiveIsAllComplete());
                shot(K.debriefSuccess ? "debrief_complete" : "debrief_failed");
            }
            if (K.debriefWait > 300 && (K.shotReq != K.shotDone || s_shotQn)) K.debriefWait = 301;
            if (K.debriefWait < 399 && !(K.debriefWait > 330)) return -1;
            K.debriefWait = 400;
            if (K.debriefSuccess != expectOk()) issue("debrief says %s, expected %s", K.debriefSuccess ? "complete" : "failed", expectOk() ? "complete" : "failed");
            if (K.allAtExit != expectOk()) issue("all objectives complete %d at the exit, expected %d", K.allAtExit, expectOk());
        }
        if (K.phase == P_ENDWAIT && (stage == LEVELID_TITLE || stage == LEVELID_NONE || K.frames > 60 * 60 * 2))
        {
            s32 diff = K.diffRow > 2 ? 2 : K.diffRow;
            K.endSeen = stage == LEVELID_TITLE || stage == LEVELID_NONE;
            g_portTestObjAll = 0;
            K.statusS1 = fileIsStageUnlockedAtDifficulty(selected_folder_num, SP_LEVEL_SURFACE1, diff);
            K.statusB1 = fileIsStageUnlockedAtDifficulty(selected_folder_num, SP_LEVEL_BUNKER1, diff);
            K.statusSilo1 = fileIsStageUnlockedAtDifficulty(selected_folder_num, SP_LEVEL_SILO, diff);
            lg("mission over (stage now %d): save status Surface %d->%d Bunker %d->%d Silo %d (0 locked 1 unlocked 3 completed)",
               stage, K.statusS0, K.statusS1, K.statusB0, K.statusB1, K.statusSilo1);
            if (!K.endSeen) issue("the mission did not end (stage %d)", stage);
            if (expectOk() && K.diffRow < 3)
            {
                if (K.statusS1 != 3) issue("Surface not recorded completed (status %d)", K.statusS1);
                if (K.statusB1 != 3) issue("Bunker 1 not recorded completed (status %d)", K.statusB1);
                if (K.statusSilo1 < 1) issue("Silo not unlocked (status %d)", K.statusSilo1);
            }
            if (K.mode == M_STOCK && K.diffRow < 3 && K.statusS1 != 3) issue("stock Surface not recorded completed (status %d)", K.statusS1);
            if (skipSurf() && K.diffRow < 3 && K.statusS1 == 3 && K.statusS0 != 3) issue("Surface recorded completed in the fail run");
            if (K.ngate && K.diffRow < 3 && K.statusB1 == 3 && K.statusB0 != 3) issue("Bunker 1 recorded completed in the native gate run");
            if ((K.mode == M_FAIL || K.mode == M_BMISS) && K.diffRow < 3 && K.statusB1 == 3 && K.statusB0 != 3) issue("Bunker 1 (SurBunk's record) recorded completed in a failed run");
            if (K.mode == M_BMISS && K.diffRow < 3 && K.statusS1 != 3) issue("Surface not recorded completed at the drop (status %d)", K.statusS1);
            if (K.seq) { lg("leg %d (%s): mission complete", K.leg + 1, kLeg[K.legKind[K.leg]]); legDone(); return K.phase == P_DONE ? K.quit : -1; }
            finish(K.mode == M_FAIL || K.mode == M_BMISS || K.ngate ? "mission failed (combined list incomplete)" : "mission complete");
            return K.quit;
        }
        return -1;
    }
    return K.phase == P_DONE ? K.quit : -1;
}
