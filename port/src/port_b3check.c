/* port_b3check.c - Bunker 3 self-check, the game side (see port_b3check.h for the flow).
 *
 * OFF unless --b3check / GE_B3CHECK is given: portB3CheckEnabled() is 0 and every hook returns at once.
 * Runtime only: it moves Bond (the same teleport as port_trainpatch.c tpTeleBond / control_wachstube),
 * turns his view, drives slot 0's stick for the walk test (lv.c GE_GOTO globals), holds the
 * invisible-to-guards flag (lv.c GE_INVIS) and invincibility unless --b3check-visible, and reads the
 * live setup / chr slots. No ROM data, setup records, pads or geometry are changed.
 *
 * Output folder Data/Logs/b3check/<YYYY-MM-DD_HH-MM-SS>/:
 *   b3check.log    readable log (the same lines go to ge_direct.log with "b3check:")
 *   stops.jsonl    one JSON object per stop, flushed at once (survives a crash)
 *   summary.json   the end result (also written on crash, stall and timeout)
 *   NNN_<pad>_vK.png  K-th view of stop NNN; 000_intro_tSS_v0.png during the intro */
#include <stdio.h>
#include <stdarg.h>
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
#include "game/loadobjectmodel.h"
#include "port_bunker3.h"
#include "port_b3check.h"
#include "port_b3check_core.h"

extern float sqrtf(float), fabsf(float);
extern void *memset(void *, int, size_t);
extern char *getenv(const char *);
extern f32 get_room_data_float2(void);
extern s32 getPlayerCount(void);
extern bool chrAdjustPosForSpawn(coord3d *pos, StandTile **stan, f32 facing, bool allowonscreen);
extern bool chrIsNotDeadOrShot(ChrRecord *self);
extern void cheatButtonHandleCheatsTurnedOn(s32 cheat_id);
extern void bondviewSetVisibleToGuardsFlag(s32 flag);
extern const char *portRootPath(const char *name);
extern s32 portBunker3GameAlarm(void);
extern s32 g_PortGotoActive, g_PortGotoStickX, g_PortGotoStickY;
extern s32 g_GlobalTimer;
/* port_bunker3.c read-only table views */
extern s32 portBunker3CheckRoomCount(void);
extern s32 portBunker3CheckRoom(s32 i, const char **key, const char **name, s32 *bgroom, f32 org[3], f32 probe[3]);
extern s32 portBunker3CheckWaypointCount(void);
extern s32 portBunker3CheckWaypoint(s32 n, f32 p[3], s32 *bgroom, s32 *role, s32 *nb0, s32 *nnb);
extern s32 portBunker3CheckWayNb(s32 k);
extern const char *portBunker3CheckWaypointName(s32 n);
extern const char *portBunker3CheckPadName(s32 pad);
extern s32 portBunker3CheckPadIsSit(s32 pad);
/* port_b3check_sys.c */
extern void b3sSetEnv(const char *name, const char *value);
extern int b3sHasEnv(const char *name);
extern void b3sMkdir(const char *path);
extern void b3sTimestamp(char *dst, int cap);
extern void b3sIsoNow(char *dst, int cap);
extern unsigned long long b3sNowMs(void);
extern void b3sExitNow(int code);
extern int b3sStartWatchdog(int seconds, int grace, void (*soft)(void), void (*hard)(void));
extern const char *portBuildString(void);

#define TPS          60      /* game ticks per second (lv.c tick) */
#define LAUNCH_MAX   (40 * TPS)    /* launch -> Bunker 3 live */
#define INTRO_MAX    (150 * TPS)   /* intro must hand over to first person */
#define SETTLE_START (3 * TPS)     /* after the intro, before the first stop (cheat HUD text fades) */
#define SETTLE_STOP  24            /* after a teleport */
#define SETTLE_VIEW  8             /* after a view turn, before the shot request */
#define SHOT_WAIT    (2 * TPS)     /* render thread must deliver a shot */
#define WALK_MAX     (4 * TPS)
#define FALL_BG      120.0f        /* BG units below the stop floor = fell */
#define ARRIVE_BG    30.0f
#define OVERLAP_BG   12.0f
#define MAX_ISSUES   400
#define MAX_ALARMS   32
#define MAX_MISSING  128

enum { PH_OFF, PH_BOOT, PH_WAITLIVE, PH_INTRO, PH_SETTLE, PH_STOP_TELE, PH_STOP_SETTLE, PH_VIEW_TURN, PH_VIEW_SHOT,
       PH_WALK, PH_NEXT, PH_FINISH, PH_DONE };

typedef struct {
    s32 tableIdx, bgroom, wp, padId;
    const char *key, *roomName, *padName;
    f32 p[3], org[3];
} Stop;

static B3cConfig C;
static struct {
    s32 phase, tick, phaseTick, quitCode, finished, crashed, endCode;
    char dir[700], tsName[32], startIso[40];
    FILE *log, *jsonl;
    unsigned long long t0, tIntroEnd, tRouteEnd;
    Stop stops[B3C_MAX_STOPS];
    s32 nStops, unknownRooms, cur, view, introTicks, introEnded, introShots;
    f32 s, inv;
    /* per stop */
    s32 bondCode, walkCode, stopShotsOk, stopShotsBlank;
    f32 bondY, wantY, walkD0, walkD1, walkPath, walkMinY, walkStartY, walkTargetY, walkPrev[3], walkTarget[3];
    s32 walkWp;
    /* shots: game thread writes path then bumps req; render thread fills result then sets done = req */
    char shotPath[800];
    volatile s32 shotReq, shotDone, shotOk, shotBlank, shotW, shotH;
    s32 shotsOk, shotsBlank, shotsFailed, shotWaitTicks;
    /* checks */
    s32 alarmWas, nAlarms, alarmIntro;
    struct { s32 stop; s32 tick; s32 intro; } alarms[MAX_ALARMS];
    s32 guardRecs, guardSpawned, nMissing;
    struct { s32 chrnum, pad; } missing[MAX_MISSING];
    char issues[MAX_ISSUES][224];
    s32 nIssues, issuesDropped;
    s32 cnt[16];   /* issue counts by type, see kIssueType */
    s16 reported[512][2];   /* (chrnum, type) already reported */
    s32 nReported;
    s32 bondDead;
    volatile s32 wdSoft;
    s32 summaryWritten;
} S;

enum { IT_BOND_NO_TILE, IT_BOND_WRONG_ROOM, IT_BOND_FELL, IT_TELE_REFUSED, IT_WALK_STUCK, IT_WALK_FELL, IT_GUARD_MISSING,
       IT_GUARD_NO_FLOOR, IT_GUARD_IN_GEOMETRY, IT_GUARD_OVERLAP, IT_ALARM, IT_MISSING_PAD, IT_SHOT_BLANK, IT_SHOT_FAILED,
       IT_BOND_DEAD, IT_COUNT };
static const char *const kIssueType[IT_COUNT] = {
    "bond_no_floor_tile", "bond_wrong_room", "bond_fell", "teleport_refused", "walk_stuck", "walk_fell", "guard_not_spawned",
    "guard_no_floor", "guard_in_geometry", "guard_overlap", "alarm", "missing_pad", "shot_blank", "shot_failed", "bond_dead" };

static const char *envGet(const char *n) { return getenv(n); }
s32 portB3CheckEnabled(void) { return C.enabled; }
s32 portB3CheckDiffRow(void) { return C.diffRow; }
extern s32 portS1B1CheckEnabled(void);
extern s32 portS1B1CheckQuitCode(void);
extern const char *portS1B1CheckShotPending(s32 *maxW, s32 *seq);
extern void portS1B1CheckShotDone(s32 seq, s32 ok, s32 blank, s32 w, s32 h);
extern s32 portArkCheckEnabled(void);
extern s32 portArkCheckQuitCode(void);
s32 portB3CheckMuted(void) { return C.enabled || portS1B1CheckEnabled() || portArkCheckEnabled(); }
s32 portB3CheckQuitCode(void) { return C.enabled ? S.quitCode : portArkCheckEnabled() ? portArkCheckQuitCode() : portS1B1CheckQuitCode(); }   /* s1b1 self-check shares the quit / shot paths */

/* ------------------------------------------------------------------ output */
static void lg(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void lg(const char *fmt, ...)
{
    char line[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    printf("b3check: %s\n", line);
    if (S.log) { fprintf(S.log, "[%6.1fs] %s\n", (double)(b3sNowMs() - S.t0) / 1000.0, line); fflush(S.log); }
}
static const char *outPath(const char *name)
{
    static char p[900];
    snprintf(p, sizeof(p), "%s%s", S.dir, name);
    return p;
}
static void esc(char *d, s32 cap, const char *s) { b3cJsonEsc(d, cap, s ? s : ""); }

static void issue(s32 type, s32 stop, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void issue(s32 type, s32 stop, const char *fmt, ...)
{
    char detail[160], e[200], key[24];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(detail, sizeof(detail), fmt, ap);
    va_end(ap);
    if (type >= 0 && type < IT_COUNT) S.cnt[type]++;
    lg("ISSUE %s stop %d: %s", kIssueType[type], stop >= 0 ? stop + 1 : 0, detail);
    if (S.nIssues >= MAX_ISSUES) { S.issuesDropped++; return; }
    esc(e, sizeof(e), detail);
    esc(key, sizeof(key), stop >= 0 && stop < S.nStops ? S.stops[stop].key : (stop < 0 ? "intro" : "-"));
    snprintf(S.issues[S.nIssues++], sizeof(S.issues[0]), "{\"type\":\"%s\",\"stop\":%d,\"room\":\"%s\",\"detail\":\"%s\"}",
             kIssueType[type], stop >= 0 ? stop + 1 : 0, key, e);
}
static s32 firstReport(s32 chrnum, s32 type)
{
    for (s32 i = 0; i < S.nReported; i++) if (S.reported[i][0] == chrnum && S.reported[i][1] == type) return 0;
    if (S.nReported < 512) { S.reported[S.nReported][0] = (s16)chrnum; S.reported[S.nReported][1] = (s16)type; S.nReported++; }
    return 1;
}

static const char *resultText(void)
{
    s32 n = 0;
    if (S.crashed) return "crash";
    if (S.wdSoft || S.endCode == 4) return "timeout";
    if (S.endCode == 3) return "aborted";
    if (S.phase != PH_DONE) return "running";
    for (s32 i = 0; i < IT_COUNT; i++) if (i != IT_SHOT_BLANK) n += S.cnt[i];
    return n ? "issues" : "ok";
}

static void writeSummary(const char *why)
{
    FILE *f;
    char e[200];
    s32 i;
    if (!C.enabled || S.dir[0] == '\0') return;
    f = fopen(outPath("summary.json"), "w");
    if (!f) { lg("cannot write summary.json"); return; }
    S.summaryWritten = 1;
    fprintf(f, "{\n  \"tool\": \"b3check\",\n  \"build\": \"");
    esc(e, sizeof(e), portBuildString()); fprintf(f, "%s\",\n", e);
    fprintf(f, "  \"result\": \"%s\",\n  \"reason\": \"", resultText());
    esc(e, sizeof(e), why); fprintf(f, "%s\",\n", e);
    fprintf(f, "  \"started\": \"%s\",\n  \"duration_sec\": %.1f,\n", S.startIso, (double)(b3sNowMs() - S.t0) / 1000.0);
    fprintf(f, "  \"difficulty\": \"%s\",\n  \"config\": {\"views\": %d, \"shot_max_w\": %d, \"timeout_sec\": %d, \"visible\": %d, \"walk\": %d, \"rooms\": \"",
            b3cDiffName(C.diffRow), C.views, C.shotMaxW, C.timeoutSec, C.visible, C.walk);
    esc(e, sizeof(e), C.rooms); fprintf(f, "%s\"},\n", e);
    fprintf(f, "  \"intro\": {\"ended\": %d, \"seconds\": %.1f, \"alarm_during_intro\": %d},\n",
            S.introEnded, (double)S.introTicks / TPS, S.alarmIntro);
    fprintf(f, "  \"rooms_total\": %d,\n  \"rooms_unknown_in_filter\": %d,\n  \"stops_planned\": %d,\n  \"stops_done\": %d,\n",
            portBunker3CheckRoomCount(), S.unknownRooms, S.nStops, S.cur < S.nStops ? S.cur : S.nStops);
    if (S.crashed || (S.cur < S.nStops && S.phase != PH_DONE && S.phase != PH_FINISH)) {
        esc(e, sizeof(e), S.cur >= 0 && S.cur < S.nStops ? S.stops[S.cur].padName : "");
        fprintf(f, "  \"last_stop\": {\"stop\": %d, \"pad\": \"%s\", \"phase\": %d},\n", S.cur + 1, e, S.phase);
    }
    fprintf(f, "  \"route_seconds\": %.1f,\n", S.tIntroEnd && S.tRouteEnd ? (double)(S.tRouteEnd - S.tIntroEnd) / 1000.0 : 0.0);
    fprintf(f, "  \"shots\": {\"ok\": %d, \"blank\": %d, \"failed\": %d},\n", S.shotsOk, S.shotsBlank, S.shotsFailed);
    fprintf(f, "  \"guards\": {\"records\": %d, \"spawned\": %d, \"not_spawned\": [", S.guardRecs, S.guardSpawned);
    for (i = 0; i < S.nMissing; i++) {
        const char *pn = portBunker3CheckPadName(S.missing[i].pad);
        esc(e, sizeof(e), pn ? pn : "");
        fprintf(f, "%s{\"chrnum\": %d, \"pad\": %d, \"pad_name\": \"%s\"}", i ? ", " : "", S.missing[i].chrnum, S.missing[i].pad, e);
    }
    fprintf(f, "]},\n  \"alarms\": [");
    for (i = 0; i < S.nAlarms; i++) {
        const char *k = S.alarms[i].stop >= 0 && S.alarms[i].stop < S.nStops ? S.stops[S.alarms[i].stop].padName : "";
        esc(e, sizeof(e), k);
        fprintf(f, "%s{\"stop\": %d, \"pad\": \"%s\", \"tick\": %d, \"intro\": %d}", i ? ", " : "", S.alarms[i].stop >= 0 ? S.alarms[i].stop + 1 : 0, e, S.alarms[i].tick, S.alarms[i].intro);
    }
    fprintf(f, "],\n  \"bond_dead\": %d,\n  \"issue_counts\": {", S.bondDead);
    for (i = 0; i < IT_COUNT; i++) fprintf(f, "%s\"%s\": %d", i ? ", " : "", kIssueType[i], S.cnt[i]);
    fprintf(f, "},\n  \"issues_dropped\": %d,\n  \"issues\": [\n", S.issuesDropped);
    for (i = 0; i < S.nIssues; i++) fprintf(f, "    %s%s\n", S.issues[i], i + 1 < S.nIssues ? "," : "");
    fprintf(f, "  ]\n}\n");
    fclose(f);
}

/* ------------------------------------------------------------------ init (main thread) */
static void wdSoft(void) { S.wdSoft = 1; }
static void wdHard(void)
{
    if (S.log) fprintf(S.log, "hard timeout: the game did not quit after the soft timeout\n");
    writeSummary("hard timeout (the game loop did not finish in time)");
}

void portB3CheckInit(int argc, char **argv)
{
    char sub[300];
    memset(&S, 0, sizeof(S));
    S.quitCode = -1;
    S.cur = -1;
    if (!b3cParseConfig(&C, argc, argv, envGet)) return;
    S.t0 = b3sNowMs();
    /* harness-safe window: never written back to midas.ini, no message boxes, no focus steal */
    if (!b3sHasEnv("GE_WINDOW")) b3sSetEnv("GE_WINDOW", "1280x720");
    b3sSetEnv("GE_NOINISAVE", "1");
    b3sSetEnv("GE_NOMSGBOX", "1");
    b3sSetEnv("SDL_WINDOW_NO_ACTIVATION_WHEN_SHOWN", "1");
    b3sSetEnv("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "0");
    b3sTimestamp(S.tsName, sizeof(S.tsName));
    b3sIsoNow(S.startIso, sizeof(S.startIso));
    b3sMkdir(portRootPath("Data"));
    b3sMkdir(portRootPath("Data/Logs"));
    b3sMkdir(portRootPath("Data/Logs/b3check"));
    snprintf(sub, sizeof(sub), "Data/Logs/b3check/%s", S.tsName);
    b3sMkdir(portRootPath(sub));
    snprintf(S.dir, sizeof(S.dir), "%s/", portRootPath(sub));
    S.log = fopen(outPath("b3check.log"), "w");
    S.jsonl = fopen(outPath("stops.jsonl"), "w");
    S.phase = PH_BOOT;
    lg("Bunker 3 self-check ON: difficulty %s, %d views/stop, shots <= %d px, walk test %s, guards %s, timeout %d s, rooms '%s'",
       b3cDiffName(C.diffRow), C.views, C.shotMaxW, C.walk ? "on" : "off", C.visible ? "see Bond" : "do not see Bond (invisible+invincible)",
       C.timeoutSec, C.rooms[0] ? C.rooms : "all");
    lg("output: %s", S.dir);
    if (!b3sStartWatchdog(C.timeoutSec, 30, wdSoft, wdHard)) lg("WARNING: watchdog thread not started");
    writeSummary("running");   /* a summary exists from the first second on */
}

/* ------------------------------------------------------------------ crash (any thread) */
void portB3CheckOnCrash(unsigned long code, const char *what)
{
    static s32 once;
    if (!C.enabled || once) return;
    once = 1;
    S.crashed = 1;
    if (S.log) { fprintf(S.log, "CRASH %s code 0x%08lx at stop %d phase %d\n", what ? what : "", code, S.cur, S.phase); fflush(S.log); }
    {
        char why[96];
        snprintf(why, sizeof(why), "%s 0x%08lx", what ? what : "crash", code);
        writeSummary(why);
    }
}

/* ------------------------------------------------------------------ launch (front.c) */
void portB3CheckLaunched(void)
{
    if (!C.enabled) return;
    lg("launch: Bunker 3 (Mission Select entry), %s", b3cDiffName(C.diffRow));
    S.phase = PH_WAITLIVE;
    S.phaseTick = 0;
}

/* ------------------------------------------------------------------ shots */
const char *portB3CheckShotPending(s32 *maxW, s32 *seq)
{
    static char path[800];   /* render thread's own copy: the game thread may move on to the next request */
    s32 req;
    if (!C.enabled) { extern s32 portArkCheckEnabled(void); extern const char *portArkCheckShotPending(s32 *, s32 *); return portArkCheckEnabled() ? portArkCheckShotPending(maxW, seq) : portS1B1CheckShotPending(maxW, seq); }
    req = S.shotReq;
    if (req == S.shotDone) return NULL;
    __sync_synchronize();
    snprintf(path, sizeof(path), "%s", S.shotPath);
    __sync_synchronize();
    if (req != S.shotReq) return NULL;   /* changed while copying: next frame */
    if (maxW) *maxW = C.shotMaxW;
    if (seq) *seq = req;
    return path;
}
void portB3CheckShotDone(s32 seq, s32 ok, s32 blank, s32 w, s32 h)
{
    if (!C.enabled) { extern s32 portArkCheckEnabled(void); extern void portArkCheckShotDone(s32, s32, s32, s32, s32); if (portArkCheckEnabled()) portArkCheckShotDone(seq, ok, blank, w, h); else portS1B1CheckShotDone(seq, ok, blank, w, h); return; }
    if (seq != S.shotReq) return;   /* the game thread gave up on it already */
    S.shotOk = ok; S.shotBlank = blank; S.shotW = w; S.shotH = h;
    __sync_synchronize();
    S.shotDone = seq;
}
static void shotRequest(s32 stop, const char *name, s32 view)
{
    char file[96];
    b3cShotName(file, sizeof(file), stop, name, view);
    snprintf(S.shotPath, sizeof(S.shotPath), "%s%s", S.dir, file);
    __sync_synchronize();
    S.shotReq++;
    S.shotWaitTicks = 0;
}
/* 1 = finished (ok or not), 0 = still waiting */
static s32 shotPoll(s32 stop)
{
    if (S.shotDone != S.shotReq) {
        if (++S.shotWaitTicks < SHOT_WAIT) return 0;
        S.shotDone = S.shotReq;   /* give up on this one; the render thread skips a stale request */
        S.shotsFailed++;
        issue(IT_SHOT_FAILED, stop, "no frame captured within %d ticks (%s)", SHOT_WAIT, S.shotPath);
        return 1;
    }
    if (!S.shotOk) { S.shotsFailed++; issue(IT_SHOT_FAILED, stop, "capture/PNG write failed (%s)", S.shotPath); return 1; }
    S.shotsOk++;
    if (S.shotBlank) { S.shotsBlank++; S.stopShotsBlank++; issue(IT_SHOT_BLANK, stop, "flat single-colour image %dx%d (window minimised or covered?)", S.shotW, S.shotH); }
    else S.stopShotsOk++;
    return 1;
}

/* ------------------------------------------------------------------ route */
static void buildRoute(void)
{
    s32 nr = portBunker3CheckRoomCount(), nw = portBunker3CheckWaypointCount(), i, n;
    static const char *keys[B3C_MAX_STOPS];
    static f32 orgY[B3C_MAX_STOPS];
    static B3cCand cand[1024];
    static s32 order[B3C_MAX_STOPS];
    if (nr > B3C_MAX_STOPS) nr = B3C_MAX_STOPS;
    if (nw > 1024) nw = 1024;
    for (i = 0; i < nr; i++) { f32 org[3]; portBunker3CheckRoom(i, &keys[i], NULL, NULL, org, NULL); orgY[i] = org[1]; }
    for (i = 0; i < nw; i++) { s32 nb0, nnb; portBunker3CheckWaypoint(i, cand[i].p, &cand[i].room, &cand[i].role, &nb0, &nnb); }
    n = b3cOrderRooms(keys, orgY, nr, C.rooms, order, B3C_MAX_STOPS, &S.unknownRooms);
    if (S.unknownRooms) lg("WARNING: %d room key(s) in the room filter do not exist in this build", S.unknownRooms);
    S.nStops = 0;
    for (i = 0; i < n; i++) {
        Stop *st = &S.stops[S.nStops];
        f32 probe[3];
        memset(st, 0, sizeof(*st));
        st->tableIdx = order[i];
        portBunker3CheckRoom(order[i], &st->key, &st->roomName, &st->bgroom, st->org, probe);
        st->wp = b3cPickStop(st->bgroom, st->org, cand, nw);
        if (st->wp >= 0) {
            st->padId = portBunker3WaypointPad(st->wp);
            st->padName = portBunker3CheckWaypointName(st->wp);
            for (s32 k = 0; k < 3; k++) st->p[k] = cand[st->wp].p[k];
            if (st->padId < 0) issue(IT_MISSING_PAD, S.nStops, "room %s: waypoint %d has no live pad", st->key, st->wp);
        } else {
            st->padId = -1;
            st->padName = NULL;
            for (s32 k = 0; k < 3; k++) st->p[k] = probe[k];
        }
        if (!st->padName) st->padName = st->key;   /* the probe point or an unnamed waypoint: the room key */
        S.nStops++;
    }
    lg("route: %d stops over %d rooms (%d waypoints), first %s, last %s", S.nStops, nr, nw,
       S.nStops ? S.stops[0].key : "-", S.nStops ? S.stops[S.nStops - 1].key : "-");
}

static s32 bondReady(void)
{
    return g_CurrentPlayer && g_CurrentPlayer->prop && !g_CurrentPlayer->bonddead && g_CameraMode == CAMERAMODE_FP;
}
static PropRecord *bondProp(void) { return g_CurrentPlayer ? g_CurrentPlayer->prop : NULL; }

/* teleport Bond to the stop (live space); 0 = no free spot */
static s32 teleport(Stop *st)
{
    PropRecord *bp = bondProp();
    coord3d pos;
    StandTile *stan = NULL;
    if (!bp) return 0;
    if (st->padId >= 0 && g_CurrentSetup.pads) {
        PadRecord *pad = &g_CurrentSetup.pads[st->padId];
        pos = pad->pos;
        stan = pad->stan;
    } else {
        u8 rooms[2] = { (u8)st->bgroom, 0xff };
        f32 y;
        pos.x = st->p[0] * S.s; pos.y = st->p[1] * S.s; pos.z = st->p[2] * S.s;
        stan = stanFindTileBelowPos(&pos, rooms, &y);
    }
    if (!stan) return 0;
    if (!chrAdjustPosForSpawn(&pos, &stan, 0.0f, TRUE) || !stan) return 0;
    bp->pos = pos;
    bp->stan = stan;
    g_CurrentPlayer->field_488.collision_position.x = pos.x;
    g_CurrentPlayer->field_488.collision_position.y = pos.y;
    g_CurrentPlayer->field_488.collision_position.z = pos.z;
    g_CurrentPlayer->field_488.current_tile_ptr = stan;
    return 1;
}

/* floor height (BG) under a live position in its own room; 0 = no tile */
static s32 floorBg(const coord3d *pos, StandTile *hint, f32 *yBg, s32 *room)
{
    coord3d p = *pos;
    u8 rooms[2] = { hint ? hint->room : 0xff, 0xff };
    f32 y = 0.0f;
    StandTile *t;
    if (!hint) return 0;
    t = stanFindTileBelowPos(&p, rooms, &y);
    if (!t) return 0;
    *yBg = y * S.inv;
    if (room) *room = t->room;
    return 1;
}

/* ------------------------------------------------------------------ guards */
static void guardSpawnCheck(s32 stop)
{
    PropDefHeaderRecord *h = g_CurrentSetup.propDefs;
    s32 n = 0;
    S.guardRecs = S.guardSpawned = 0;
    S.nMissing = 0;
    if (!h) return;
    while (h->type != PROPDEF_END && n++ < 20000) {
        if (h->type == PROPDEF_GUARD && !portBunker3SkipGuardRec(h)) {
            GuardRecord *g = (GuardRecord *)h;
            S.guardRecs++;
            if (g->Data) S.guardSpawned++;
            else {
                const char *pn = portBunker3CheckPadName(g->PadID);
                if (S.nMissing < MAX_MISSING) { S.missing[S.nMissing].chrnum = (s16)g->chrnum; S.missing[S.nMissing].pad = g->PadID; S.nMissing++; }
                if (firstReport((s16)g->chrnum, IT_GUARD_MISSING))
                    issue(IT_GUARD_MISSING, stop, "chrnum %d on pad %d (%s) did not spawn", (s16)g->chrnum, g->PadID, pn ? pn : "?");
            }
        }
        {
            s32 w = sizepropdef(h);
            if (w <= 0) break;
            h = (PropDefHeaderRecord *)((u32 *)h + w);
        }
    }
}
static s32 guardPad(ChrRecord *c)
{
    PropDefHeaderRecord *h = g_CurrentSetup.propDefs;
    s32 n = 0;
    while (h && h->type != PROPDEF_END && n++ < 20000) {
        if (h->type == PROPDEF_GUARD && ((GuardRecord *)h)->Data == c) return ((GuardRecord *)h)->PadID;
        { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
    }
    return -1;
}
/* every live guard in `room` (-1 = all rooms): floor, walls/objects, overlap with another guard */
static void guardGeoCheck(s32 stop, s32 room)
{
    s32 i, j;
    if (!g_ChrSlots) return;
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        PropRecord *p = c->prop;
        s32 pad, sit;
        const char *pn;
        f32 fy;
        if (!c->model || !p || !chrIsNotDeadOrShot(c)) continue;
        if (p == bondProp()) continue;
        if (room >= 0 && (!p->stan || p->stan->room != room)) continue;
        pad = guardPad(c);
        sit = pad >= 0 && portBunker3CheckPadIsSit(pad);
        pn = pad >= 0 ? portBunker3CheckPadName(pad) : NULL;
        if (!p->stan || !floorBg(&p->pos, p->stan, &fy, NULL)) {
            if (firstReport(c->chrnum, IT_GUARD_NO_FLOOR))
                issue(IT_GUARD_NO_FLOOR, stop, "chrnum %d (pad %s) at (%.0f %.0f %.0f) has no floor tile", c->chrnum, pn ? pn : "?",
                      p->pos.x * S.inv, p->pos.y * S.inv, p->pos.z * S.inv);
            continue;
        }
        if (!sit) {   /* guards on seat / bunk pads sit or lie inside furniture on purpose */
            StandTile *t = p->stan;
            if (stanTestVolume(&t, p->pos.x, p->pos.z, 14.0f, CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER, 0.0f, 1.0f) >= 0 &&
                firstReport(c->chrnum, IT_GUARD_IN_GEOMETRY))
                issue(IT_GUARD_IN_GEOMETRY, stop, "chrnum %d (pad %s) room %d at (%.0f %.0f %.0f) intersects a wall/object", c->chrnum,
                      pn ? pn : "?", p->stan->room, p->pos.x * S.inv, p->pos.y * S.inv, p->pos.z * S.inv);
        }
        for (j = i + 1; j < g_NumChrSlots; j++) {
            ChrRecord *d = &g_ChrSlots[j];
            f32 a[3], b[3];
            if (!d->model || !d->prop || !chrIsNotDeadOrShot(d) || d->prop == bondProp()) continue;
            a[0] = p->pos.x * S.inv; a[1] = p->pos.y * S.inv; a[2] = p->pos.z * S.inv;
            b[0] = d->prop->pos.x * S.inv; b[1] = d->prop->pos.y * S.inv; b[2] = d->prop->pos.z * S.inv;
            if (b3cOverlap(a, b, OVERLAP_BG) && firstReport(c->chrnum, IT_GUARD_OVERLAP))
                issue(IT_GUARD_OVERLAP, stop, "chrnum %d (pad %s) and chrnum %d stand inside each other at (%.0f %.0f %.0f)%s", c->chrnum,
                      pn ? pn : "?", d->chrnum, a[0], a[1], a[2], sit ? " [seat/bunk pad]" : "");
        }
    }
}

static void alarmCheck(s32 stop, s32 intro)
{
    s32 on = alarmIsActive() || portBunker3GameAlarm();
    if (on && !S.alarmWas) {
        if (S.nAlarms < MAX_ALARMS) { S.alarms[S.nAlarms].stop = stop; S.alarms[S.nAlarms].tick = S.tick; S.alarms[S.nAlarms].intro = intro; S.nAlarms++; }
        if (intro) S.alarmIntro = 1;
        issue(IT_ALARM, stop, "alarm went off %s (tick %d)%s", intro ? "during the intro" : "at this stop", S.tick,
              C.visible ? "" : " - Bond was invisible to guards and cameras");
    }
    S.alarmWas = on;
}

/* ------------------------------------------------------------------ per stop */
static void stopBegin(void)
{
    Stop *st = &S.stops[S.cur];
    S.bondCode = B3C_BOND_OK; S.walkCode = B3C_WALK_SKIPPED;
    S.stopShotsOk = S.stopShotsBlank = 0;
    S.walkWp = -1;
    if (!teleport(st)) {
        S.bondCode = B3C_BOND_REFUSED;
        issue(IT_TELE_REFUSED, S.cur, "room %s pad %s (%.0f %.0f %.0f): no free floor spot", st->key, st->padName, st->p[0], st->p[1], st->p[2]);
    }
    {   /* face the room centre (or the first neighbour when standing on it) */
        f32 yaw = b3cYawTo(st->p, st->org);
        g_CurrentPlayer->vv_theta = yaw;
        g_CurrentPlayer->vv_verta = 0.0f;
    }
}
static void stopBondCheck(void)
{
    Stop *st = &S.stops[S.cur];
    PropRecord *bp = bondProp();
    s32 room = -1, have = 0;
    f32 y = 0.0f;
    if (S.bondCode == B3C_BOND_REFUSED) return;
    if (bp && bp->stan) have = floorBg(&bp->pos, bp->stan, &y, &room);
    S.bondY = y; S.wantY = st->p[1];
    S.bondCode = b3cClassifyBond(have, room, st->bgroom, y, st->p[1], FALL_BG);
    if (S.bondCode == B3C_BOND_NO_TILE) issue(IT_BOND_NO_TILE, S.cur, "room %s pad %s: no floor tile under Bond", st->key, st->padName);
    else if (S.bondCode == B3C_BOND_FELL) issue(IT_BOND_FELL, S.cur, "room %s pad %s: floor %.0f, Bond at %.0f", st->key, st->padName, st->p[1], y);
    else if (S.bondCode == B3C_BOND_WRONG_ROOM) issue(IT_BOND_WRONG_ROOM, S.cur, "room %s (bg %d) pad %s: Bond stands in bg room %d", st->key, st->bgroom, st->padName, room);
}
static void walkBegin(void)
{
    Stop *st = &S.stops[S.cur];
    PropRecord *bp = bondProp();
    s32 nb0, nnb, role, r, best = -1;
    f32 p[3];
    S.walkCode = B3C_WALK_SKIPPED;
    if (!C.walk || st->wp < 0 || S.bondCode != B3C_BOND_OK || !bp) return;
    if (!portBunker3CheckWaypoint(st->wp, p, &r, &role, &nb0, &nnb)) return;
    for (s32 pass = 0; pass < 2 && best < 0; pass++)   /* a neighbour in the same room first, else any */
        for (s32 k = 0; k < nnb && best < 0; k++) {
            s32 w = portBunker3CheckWayNb(nb0 + k), wr, wrole, a, b;
            f32 q[3];
            if (w < 0 || !portBunker3CheckWaypoint(w, q, &wr, &wrole, &a, &b)) continue;
            if (pass == 0 && wr != st->bgroom) continue;
            best = w;
            for (s32 m = 0; m < 3; m++) S.walkTarget[m] = q[m];
        }
    if (best < 0) return;
    S.walkWp = best;
    S.walkStartY = S.bondY;
    S.walkTargetY = S.walkTarget[1];
    S.walkMinY = S.bondY;
    S.walkPrev[0] = bp->pos.x * S.inv; S.walkPrev[1] = bp->pos.y * S.inv; S.walkPrev[2] = bp->pos.z * S.inv;
    {
        f32 dx = S.walkTarget[0] - S.walkPrev[0], dz = S.walkTarget[2] - S.walkPrev[2];
        S.walkD0 = sqrtf(dx * dx + dz * dz);
    }
    S.walkPath = 0.0f;
    S.walkCode = B3C_WALK_PARTIAL;
}
/* one steering tick; 1 = walk finished */
static s32 walkTick(void)
{
    PropRecord *bp = bondProp();
    f32 cur[3], dx, dz, d, want, err, fy;
    s32 room;
    if (!bp) return 1;
    cur[0] = bp->pos.x * S.inv; cur[1] = bp->pos.y * S.inv; cur[2] = bp->pos.z * S.inv;
    dx = cur[0] - S.walkPrev[0]; dz = cur[2] - S.walkPrev[2];
    S.walkPath += sqrtf(dx * dx + dz * dz);
    S.walkPrev[0] = cur[0]; S.walkPrev[1] = cur[1]; S.walkPrev[2] = cur[2];
    if (bp->stan && floorBg(&bp->pos, bp->stan, &fy, &room)) { if (fy < S.walkMinY) S.walkMinY = fy; }
    else S.walkMinY = -100000.0f;   /* off the mesh */
    dx = S.walkTarget[0] - cur[0]; dz = S.walkTarget[2] - cur[2];
    d = sqrtf(dx * dx + dz * dz);
    S.walkD1 = d;
    if (d <= ARRIVE_BG || S.phaseTick >= WALK_MAX || S.walkMinY < -50000.0f) return 1;
    want = b3cYawTo(cur, S.walkTarget);
    err = want - g_CurrentPlayer->vv_theta;
    while (err > 180.0f) err -= 360.0f;
    while (err < -180.0f) err += 360.0f;
    g_PortGotoStickX = (s32)(err * 2.0f);
    if (g_PortGotoStickX > 60) g_PortGotoStickX = 60;
    if (g_PortGotoStickX < -60) g_PortGotoStickX = -60;
    g_PortGotoStickY = (err < 30.0f && err > -30.0f) ? 70 : 0;
    g_PortGotoActive = 1;
    return 0;
}
static void walkEnd(void)
{
    Stop *st = &S.stops[S.cur];
    g_PortGotoActive = 0; g_PortGotoStickX = 0; g_PortGotoStickY = 0;
    if (S.walkCode == B3C_WALK_SKIPPED) return;
    S.walkCode = b3cClassifyWalk(S.walkD0, S.walkD1, S.walkPath, S.walkMinY, S.walkStartY, S.walkTargetY, ARRIVE_BG, FALL_BG);
    if (S.walkCode == B3C_WALK_STUCK)
        issue(IT_WALK_STUCK, S.cur, "room %s: from %s towards waypoint %d (%.0f %.0f %.0f) Bond moved %.0f, still %.0f away", st->key, st->padName,
              S.walkWp, S.walkTarget[0], S.walkTarget[1], S.walkTarget[2], S.walkPath, S.walkD1);
    else if (S.walkCode == B3C_WALK_FELL)
        issue(IT_WALK_FELL, S.cur, "room %s: walking from %s Bond dropped to %.0f (floors %.0f / %.0f)", st->key, st->padName, S.walkMinY,
              S.walkStartY, S.walkTargetY);
}
static void stopEnd(void)
{
    Stop *st = &S.stops[S.cur];
    char pn[64], rn[96], key[16];
    PropRecord *bp = bondProp();
    if (!S.jsonl) return;
    esc(pn, sizeof(pn), st->padName); esc(rn, sizeof(rn), st->roomName); esc(key, sizeof(key), st->key);
    fprintf(S.jsonl, "{\"stop\":%d,\"room\":\"%s\",\"bg_room\":%d,\"room_name\":\"%s\",\"pad\":\"%s\",\"pad_id\":%d,\"waypoint\":%d,"
            "\"target_bg\":[%.0f,%.0f,%.0f],\"bond\":\"%s\",\"bond_bg\":[%.0f,%.0f,%.0f],\"walk\":\"%s\",\"walk_moved\":%.0f,\"walk_left\":%.0f,"
            "\"shots\":%d,\"blank_shots\":%d,\"alarm\":%d,\"t\":%.1f}\n",
            S.cur + 1, key, st->bgroom, rn, pn, st->padId, st->wp, st->p[0], st->p[1], st->p[2], b3cBondText(S.bondCode),
            bp ? bp->pos.x * S.inv : 0.0f, bp ? bp->pos.y * S.inv : 0.0f, bp ? bp->pos.z * S.inv : 0.0f,
            b3cWalkText(S.walkCode), S.walkPath, S.walkD1, S.stopShotsOk, S.stopShotsBlank, S.alarmWas,
            (double)(b3sNowMs() - S.t0) / 1000.0);
    fflush(S.jsonl);
    lg("stop %d/%d %s (%s) pad %s: bond %s, walk %s, %d shots", S.cur + 1, S.nStops, st->key, st->roomName, st->padName,
       b3cBondText(S.bondCode), b3cWalkText(S.walkCode), S.stopShotsOk + S.stopShotsBlank);
}

static void finish(const char *why, s32 code)
{
    g_PortGotoActive = 0; g_PortGotoStickX = 0; g_PortGotoStickY = 0;
    if (!S.tRouteEnd) S.tRouteEnd = b3sNowMs();
    S.endCode = code;
    if (code == 0) S.finished = 1;
    if (code == 0 && S.phase != PH_DONE) guardSpawnCheck(S.nStops);   /* late spawns: the final count */
    S.phase = PH_DONE;
    writeSummary(why);
    if (code == 0) {
        const char *r = resultText();
        code = (r[0] == 'o') ? 0 : 2;
    }
    lg("done: %s - result %s, %d/%d stops, %d shots (%d blank, %d failed), %d issues, %.0f s; exit code %d",
       why, resultText(), S.cur < S.nStops ? S.cur : S.nStops, S.nStops, S.shotsOk, S.shotsBlank, S.shotsFailed, S.nIssues,
       (double)(b3sNowMs() - S.t0) / 1000.0, code);
    if (S.log) fflush(S.log);
    if (S.jsonl) fflush(S.jsonl);
    S.quitCode = code;
}

/* ------------------------------------------------------------------ tick (game thread, lv.c) */
void portB3CheckTick(void)
{
    if (!C.enabled || S.phase == PH_OFF || S.phase == PH_DONE) return;
    S.tick++;
    S.phaseTick++;
    if (S.wdSoft) { finish("soft timeout reached", 4); return; }
    if (S.phase == PH_BOOT || S.phase == PH_WAITLIVE) {
        if (lvlGetCurrentStageToLoad() == LEVELID_BUNKER2 && portBunker3Active() && portBunker3Live() && portBunker3SetupLive() &&
            g_CurrentPlayer && g_CurrentPlayer->prop) {
            S.s = get_room_data_float2();
            S.inv = S.s != 0.0f ? 1.0f / S.s : 1.0f;
            lg("Bunker 3 is live (scale %.6f), players %d; intro running", S.s, getPlayerCount());
            buildRoute();
            S.phase = PH_INTRO; S.phaseTick = 0;
        } else if (S.phase == PH_WAITLIVE && S.phaseTick > LAUNCH_MAX) {
            lg("Bunker 3 did not go live (stage %d, active %d, live %d, setup %d)", lvlGetCurrentStageToLoad(), portBunker3Active(),
               portBunker3Live(), portBunker3SetupLive());
            finish("Bunker 3 did not go live after the launch", 3);
        }
        return;
    }
    alarmCheck(S.phase == PH_INTRO ? -1 : S.cur, S.phase == PH_INTRO);
    if (S.phase != PH_INTRO && g_CurrentPlayer && g_CurrentPlayer->bonddead && !S.bondDead) {
        S.bondDead = 1;
        issue(IT_BOND_DEAD, S.cur, "Bond died");
        finish("Bond died", 2);
        return;
    }
    if (S.phase > PH_INTRO && !C.visible) bondviewSetVisibleToGuardsFlag(FALSE);

    switch (S.phase) {
    case PH_INTRO:
        S.introTicks++;
        if (S.introShots) {   /* an intro shot is out: wait for it (shotPoll counts it) */
            if (shotPoll(-1)) S.introShots = 0;
        } else if (C.introShots > 0 && S.phaseTick % (C.introShots * TPS) == 0) {
            char nm[24];
            snprintf(nm, sizeof(nm), "intro_t%02d", S.phaseTick / TPS);
            shotRequest(0, nm, 0);
            S.introShots = 1;
        }
        if (bondReady()) {
            S.introEnded = 1;
            S.tIntroEnd = b3sNowMs();
            lg("intro ended after %.1f s; first person", (double)S.introTicks / TPS);
            if (!C.visible) { cheatButtonHandleCheatsTurnedOn(CHEAT_INVINCIBILITY); bondviewSetVisibleToGuardsFlag(FALSE); }
            S.phase = PH_SETTLE; S.phaseTick = 0;
        } else if (S.phaseTick > INTRO_MAX) {
            finish("the intro did not hand over to first person in time", 3);
        }
        return;
    case PH_SETTLE:
        if (S.phaseTick < SETTLE_START) return;
        guardSpawnCheck(-1);
        lg("guards: %d records, %d spawned, %d not spawned", S.guardRecs, S.guardSpawned, S.nMissing);
        guardGeoCheck(-1, -1);
        if (S.nStops == 0) { finish("no stops (room filter empty?)", 0); return; }
        S.cur = 0;
        S.phase = PH_STOP_TELE; S.phaseTick = 0;
        return;
    case PH_STOP_TELE:
        if (!bondReady()) { if (S.phaseTick > 10 * TPS) finish("Bond is not controllable (cutscene or dead)", 3); return; }
        stopBegin();
        S.phase = PH_STOP_SETTLE; S.phaseTick = 0;
        return;
    case PH_STOP_SETTLE:
        if (S.phaseTick < SETTLE_STOP) return;
        stopBondCheck();
        guardGeoCheck(S.cur, S.stops[S.cur].bgroom);
        S.view = 0;
        /* Bond is still in the previous room: no shots under this room's name */
        S.phase = S.bondCode == B3C_BOND_REFUSED ? PH_NEXT : PH_VIEW_TURN; S.phaseTick = 0;
        return;
    case PH_VIEW_TURN:
        if (S.phaseTick == 1) {
            Stop *st = &S.stops[S.cur];
            g_CurrentPlayer->vv_theta = b3cViewYaw(b3cYawTo(st->p, st->org), S.view, C.views);
            g_CurrentPlayer->vv_verta = 0.0f;
        }
        if (S.phaseTick < SETTLE_VIEW) return;
        if (S.introShots) { if (!shotPoll(-1)) return; S.introShots = 0; }   /* the last intro shot still out */
        shotRequest(S.cur + 1, S.stops[S.cur].padName, S.view);
        S.phase = PH_VIEW_SHOT; S.phaseTick = 0;
        return;
    case PH_VIEW_SHOT:
        if (!shotPoll(S.cur)) return;
        if (++S.view < C.views) { S.phase = PH_VIEW_TURN; S.phaseTick = 0; return; }
        walkBegin();
        S.phase = S.walkCode == B3C_WALK_SKIPPED ? PH_NEXT : PH_WALK; S.phaseTick = 0;
        return;
    case PH_WALK:
        if (!walkTick()) return;
        walkEnd();
        S.phase = PH_NEXT; S.phaseTick = 0;
        return;
    case PH_NEXT:
        stopEnd();
        if (++S.cur >= S.nStops) { finish("route complete", 0); return; }
        S.phase = PH_STOP_TELE; S.phaseTick = 0;
        return;
    default:
        return;
    }
}
