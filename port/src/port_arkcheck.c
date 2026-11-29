/* port_arkcheck.c - Arkhangelsk v0.2 walkthrough check (--arkcheck / GE_ARKCHECK=1), box test harness.
 * OFF unless enabled. Runtime only: steers / places Bond, fires the watch laser like the player would.
 * Route: Dam start -> floor probes on Dam pads -> the crest beside the bungee pad 330, walk into room 64 -> the jump
 * (plain fall, real) -> platform: laser the bolts of the Train hatch, the hatch falls -> walk onto the hole -> shaft
 * drop (real) -> Facility vent -> floor probes on Facility pads, no gas (no tank shot) -> in front of the shared door (Facility 57 / 58
 * = Runway hut door, held open) -> walk through into the hut and out onto the Runway (gas OFF), shots from both sides
 * and from the runway back through the door -> walk back in (still no gas) -> laser a gas tank (gas ON) -> out (OFF)
 * -> back in (ON again) and out -> Runway floor
 * probes -> walk to the aircraft.
 * GE_ARK_POINT3=1: only the "point 3" renders (Runway rock vs the Facility hall), then quit; with GE_ARK_NOTRIM=1 the
 * rock is left untrimmed (no cap) for the comparison.
 * At every stop: Bond's room / layer / floor / fog environment / visibility scale against the expected layer.
 * Output: Data/Logs/arkcheck/<ts>/ arkcheck.log, summary.json, NN_<name>.png. Quit code 0 = no issues, 2 = issues. */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ultra64.h>
extern char *strstr(const char *, const char *);
extern s32 portArkHatchIsOpen(void);
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/objective_status.h"
#define ARKS3_PLANE_TAG (3 + 66)   /* Runway tag 3 (the plane, list 0x1008) + the R tag offset */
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
#include "port_ark_setup3.h"
extern s32 portArkFull(void);   /* v0.3: 1 = the full setup (guards, AI, objectives, doors) runs */
static s32 objLog(const char *when);   /* v0.3 full: log the objective list */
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
extern char *getenv(const char *);
extern double atof(const char *);
extern int atoi(const char *);
extern int strcmp(const char *, const char *); extern void *memset(void *, int, size_t);
#include "game/bondinv.h"
extern s32 check_cur_player_ammo_amount_in_inventory(AMMOTYPE type); extern s32 bondinvHasInvItem(ITEM_IDS item); /* v0.2.11 loadout check */
extern float atan2f(float, float); extern float sqrtf(float); extern float fabsf(float);
extern f32 get_room_data_float2(void);
extern vec3d g_ForceBondMoveOffset;
extern const char *portRootPath(const char *name);
extern void b3sMkdir(const char *path);
extern void b3sTimestamp(char *dst, int cap);
extern void b3sSetEnv(const char *name, const char *value);
extern int b3sStartWatchdog(int seconds, int grace, void (*soft)(void), void (*hard)(void));
extern const char *portBuildString(void);
extern s32 g_PortGotoActive, g_PortGotoStickX, g_PortGotoStickY, g_PortTrainFire;
extern s32 g_ClockTimer;
extern void currentPlayerAdjustCrouchPos(s32 value);
extern EnvironmentRecord *g_EnvironmentFoundp;
extern f32 bgGetLevelVisibilityScale(void);
extern s32 portArkLive(void);
#include "port_ark_scene.h"
#include "port_ark_facend.h"
#include "port_ark_fin_bomb.h"
#include "port_ark_fin_squad.h"
#include "port_ark_ai.h"
#include "port_ark_fin_esc.h"
extern s32 chrGetNumFree(void);
extern s32 portBomb6mDetonating(void);
extern s32 portArkPart(s32 room);
extern s32 portArkRtState(s32 *layer, s32 *done);
extern s32 g_PortArkQuads;
extern s32 portArkGasState(s32 *coughs, f32 *damage, s32 *entries);
extern s32 portArkGasReleased(void);
extern void mtx4TransformVecInPlace(Mtxf *, coord3d *);
extern Mtxf *currentPlayerGetViewToWorldMtxf(void);
extern s32 portArkNoTrim(void);
extern s32 portArkVtxFixed(void);
extern s32 bgCopyDrawnRoomsToList(s32 *rooms, s32 max);
extern s32 portArkDoorsSkipped(s32 layer); extern s32 portArkDoorPd(s32 i); extern void portArkDoorsLog(void);
extern bool doorIsClosed(DoorRecord *door);

#define TPS 60
enum { P_OFF, P_WAIT, P_DAM, P_CREST, P_FALL, P_LASER, P_HATCH, P_HOLE, P_DROP, P_FAC, P_DOOR, P_BACK, P_RUN, P_PLANE, P_P3, P_SV, P_SOPT, P_BSPAWN, P_AUDIT, P_SCENE, P_SCENEFAIL, P_STILLS, P_CON, P_FLICK, P_GSHOT, P_GUNSHOW, P_WSWITCH, P_RST, P_RSTWAIT, P_ALEC, P_FACEND, P_FINREAL, P_FIN59, P_FINP1, P_FINP2, P_FINBELT, P_FINCART, P_FINLASER, P_ARKAI, P_FINAUTO, P_DONE };
static struct {
    s32 full;   /* v0.3: the full setup runs (guards, AI, doors, objectives) */
    s32 tPrev;   /* K.t before this tick's clock step (KX crossing waits) */
    s32 enabled, phase, t, total, sub, quit, wdSoft, issues, nProbe, nProbeBad, shotN;
    char dir[600], shotPath[700]; FILE *log;
    volatile s32 shotReq, shotDone, shotOk, shotBlank;
    s32 shotWait, shotsOk, shotsBlank, midShot, bolt, nBolts, walkT, laserShots, laserFail;
    s32 dsPick[3], dsN, dsK, dsSub, dsT, dsShots, dsPass; f32 dsA[3], dsB[3];
    s32 aimLogged, lspot;
    s32 point3, p3, gasChecks, gasBad, c0, c1, doorBothSides, backIn, wp, tank, tankTry, spawnTest, audit, film, filmN, filmAt, sceneTest, sceneFail, sceneShot, sceneHold;
    char issueText[40][200];
    f32 tgt[3];
    s32 flick, fpose, fframe; FILE *fLog;
    s32 press, magenta, stills, approach; f32 lookV; s32 conTest, si, sj, gunTried, gunHit, plug, stillN, slideShots; f32 eyeY;
    FILE *stLog;
    s32 smooth, cwN, cwT, cwStuck, cwMt0, cwPh0; f32 walkVerta, cwP[3], cwD[4];   /* v0.2.12 */
    s32 wsw, t2, skipLogged, wsRound, wsIdx, wsN, wsList[64], wsFail0, wsChecked; f32 stA[2]; s32 gunShow, gsStep, plateWalk, pwLeg; f32 pwYmin, pwYmax, pwDev; s32 rstN, rstLeg, rstCalls, rstDiff0; f32 rstPad[3], rstBond[3]; s32 rstRooms, rstBolts;   /* v0.3.1 restart test */
    s32 demoFirst, demoDone, titleIdle;   /* v0.3.1.2 GE_ARK_DEMOFIRST */
    s32 facend;   /* GE_ARK_FACEND: package 1 spec (007) */
    f32 probe[8];
    s32 finMode;  /* v0.3.3: 1 GE_ARK_FINALECON (console ark_finale from the Dam start), 2 GE_ARK_SPAWN_FINALE (--ark-spawn-finale) */
    s32 galDrop;  /* case 4: the gallery-drop shot, separate from the kill check */
    s32 finReal;  /* v0.3.3c GE_ARK_FINALREAL: ark_finale + real pad input only, no GE_ARK_FACEND, no test hooks */
    f32 frLast[3], frErr, frPt[32][2]; s32 frSeal, frGal, frGlass, frN, frI, frShoot, frShot, frFreed, frMusBad, frBeatOk, frHostT, frHost;
    s32 fin59, f59Leg, f59Reset0;
    s32 findec, decPh, decPhT; f32 decPh6[6], decRet[4]; char decPhName[40];   /* GM-11 GE_ARK_FINDEC: decoder photo stops in the finp2 flow */
    s32 p2DecApp, p2TalkDone;   /* GM-17: decoder apply seen this leg, the talk checked */
    s32 finp2, p2Leg, p2Reset0, p2T0, p2Mark[16], p2Calls0, p2SealT, p2BeatOk, p2Shots, p2FallShot, p2Gal;   /* package 2 GE_ARK_FINP2 */
    s32 finp3, p3Shot, p3Hole[3], p3HoleMax, p3WhatIf, p3Gun0, p3T, p3Fire, p3Placed;   /* package 3 GE_ARK_FINP3 (runs on the finp2 spec) */
    s32 finp4, p4Step, p4StepT, p4UseT, p4Mus0, p4MusOk, p4WhatIf, p4Kills, p4LockBad, p4UnlT, p4OpenOk, p4ShutOk, p4Shots, p4T, p4RollB, p4RollBT, fpChecked, fpShot, p4HitHT;   /* package 4 GE_ARK_FINP4 (on the finp3 spec) */
    s32 finlaser, flV, flN, flT, flSub, flGap, flOn, flShots, flB0, flM0, flE0, flAmmo0, flBad, flCur, flWait, flSettle, flFld; f32 flView[6][7]; PropRecord *flDoor;   /* GM-22 GE_ARK_FINLASER: the Piton Gun's green beam, no bullet holes */
    s32 fincart, fcI, fcT, fcN; f32 fcView[8][6];   /* GM-24 GE_ARK_FINCART: the film cart + Rudi's canisters (views + model checks) */
    s32 finbelt, fbI, fbT, fbTot0, fbDraw0; f32 fbPhase;
    s32 bwT, bwStill, bwOff, bwBad, bwShots, bwFT0; f32 bwU, bwBestU, bwDevMax; s32 kneelShot;   /* GM-26: the walk along the belt */   /* GM-23 GE_ARK_FINBELT: the conveyor redesign (views + geometry checks) */
    s32 finauto, faLastPh;   /* GM-28 #11 GE_ARK_FINAUTO: the finale in normal play */
    s32 gm28LnSet, gm28LnMen; f32 gm28LnOff, gm28LnGap;
    s32 gm28Rogue, gm28RogueT, gm28VoidPre, p4NoSur, p4Armed, gm28Sur, gm28SurT, gm28KillT, gm28RailKills, gm28HostLines, gm28Done, gm28Wpn, gm28ReArm, gm28Holst, gm28StormChk;   /* GM-28 #10 test (voids before the rogue) */
    s32 arkai, arkaim2, arkaim3, arkaim4;   /* GM-27 GE_ARK_ARKAI: the tactical combat layer; GE_ARK_ARKAI_M2: batch M2 (perception, stealth, surroundings) */
    s32 finshot, shStep, shT, shDetK;   /* GM-26 GE_ARK_FINSHOT: Bond shoots the planted bomb (on the finp4 spec, leg 1) */
    s32 finesc, esStep, esStepT, esLetDie, esBad, esFireN, esSamp, esCart0, esRide0; f32 esF[8];   /* GM-20 (5.9) GE_ARK_FINESC: the escape (on the finp4 spec, leg 1) */
    s32 bkS, bkT, bkStep, bkStepT, bkEarly, bkSpot, bkPlantK, bkBlastK, bkDone, bkPath, bkLines, bkGlassK, bkMarkK, bkPress, bkPressT, p4Done, p4DoneT;   /* GM-19 (5.8): the bomb on the tank */
    s32 finp1, p1Leg, p1Reset0, p1T0, p1Mark[8], p1Held0;   /* package 1 GE_ARK_FINP1 */   /* phase 0.4 GE_ARK_FIN59: ark_finale room-59 spawn + the finale machine + one restart */
} K;
/* GM-27: a tick wait that fires once when K.t reaches n, even when the clock steps over n at low fps (K.t was reset since: tPrev > t) */
#define KX(n) (K.t >= (n) && (K.tPrev < (n) || K.tPrev > K.t))
extern s32 get_is_ramrom_flag(void);
s32 portArkMagentaProbe(void) { return K.enabled && K.magenta; }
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
extern s32 portArkHatchExtentY(f32 *lo, f32 *hi);
extern s32 portArkHatchSlideState(f32 *x, f32 *y, f32 *z, s32 *ticks);
static void issue(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void issue(const char *fmt, ...)
{
    char b[200]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (K.issues < 40) snprintf(K.issueText[K.issues], sizeof K.issueText[0], "%s", b);
    K.issues++; lg("ISSUE %d: %s", K.issues, b);
}
/* ---- 5.2 (GM-14) music-transition monitor, every finale spec. The dynamic score (port_ark_music.c) on the stock
 * players: the exact stock track on Track 1 for each settled phase (Dam / Facility / Facility X / Runway / Runway X),
 * the owning player's sequence must advance (no silent dead gap, no bridge that ends before its handoff), no cue
 * twice per life (double trigger), no Facility theme under the finale beat (double-play), the watch pause / resume
 * (finp2 flow, leg 1: synthetic sub_GAME_7F0C1310 / 1340 while the beat runs), the freeze on mission state 0
 * (every leg's abort) and a clean reset on every reload. */
#include "music.h"
extern s32 portArkMusicStats(s32 *o, s32 n);
extern s32 portArkMusicFreezeNow(void);
extern s32 portArkMusicBeatState(s32 *loops, s32 *sinceStart, s32 *xTick);
extern s32 g_musicXTrack1CurrentTrackNum, g_musicXTrack2CurrentTrackNum, g_musicXTrack3CurrentTrackNum;
extern s32 musicTrack1GetTicks(void), musicTrack3GetTicks(void);
extern void sub_GAME_7F0C1310(void), sub_GAME_7F0C1340(void);
extern MISSION_STATE_ID get_mission_state(void);
enum { MS_GEN, MS_FROZEN, MS_PAUSED, MS_ST, MS_PHASE, MS_QUEUED, MS_VOL, MS_NBEAT, MS_NFACX, MS_NRUN, MS_NRUNX, MS_NBRIDGE, MS_NBLOCKED, MS_NPAUSE, MS_NRESUME, MS_PVOL3, MS_NOBINS, MS_N };
static struct {
    s32 gen, lives, resetsOk, idBadT, idBad, gapT, gapMax, gapBad, dblBad, beatPlayT, beatPlayBad, owner, ownTicks, ownStillT;
    s32 sBeat, sFacX, sRun, sRunX, sBridge, sBlocked, aborts, abortOk;
    s32 pz, pzT, pzF, pzVol, pzT3, pzOk, pzBeatT0;
    s32 last[MS_N];
} MM;
static s32 mmVol(s32 tr) { return tr == 1 ? (s32)musicTrack1GetVolume() : tr == 2 ? (s32)musicTrack2GetVolume() : (s32)musicTrack3GetVolume(); }
static s32 mmOn(s32 tr) { s32 n = tr == 1 ? g_musicXTrack1CurrentTrackNum : tr == 2 ? g_musicXTrack2CurrentTrackNum : g_musicXTrack3CurrentTrackNum; return n != 0 && mmVol(tr) > 0; }
static void mmLifeSum(const s32 *S)
{   /* totals over all lives of the run */
    MM.sBeat += S[MS_NBEAT]; MM.sFacX += S[MS_NFACX]; MM.sRun += S[MS_NRUN]; MM.sRunX += S[MS_NRUNX]; MM.sBridge += S[MS_NBRIDGE]; MM.sBlocked += S[MS_NBLOCKED];
}
/* after every set_missionstate(0) (the watch's Abort of each leg): the score must be frozen with all three players stopped */
static void musAbortCheck(void)
{
    s32 fr;
    if (!portArkLive() || !portArkFull()) return;
    fr = portArkMusicFreezeNow(); MM.aborts++;
    if (!fr) issue("music: abort (mission state 0) did not freeze the dynamic score");
    else if (g_musicXTrack1CurrentTrackNum || g_musicXTrack2CurrentTrackNum || g_musicXTrack3CurrentTrackNum)
        issue("music: abort left a player running (track %d / %d / %d)", g_musicXTrack1CurrentTrackNum, g_musicXTrack2CurrentTrackNum, g_musicXTrack3CurrentTrackNum);
    else { MM.abortOk++; lg("music: abort: score frozen, all three players stopped"); }
}
static void musMon(void)
{
    s32 S[MS_N], dt = g_ClockTimer > 0 ? g_ClockTimer : 0, ms = (s32)get_mission_state(), want = 0, i;
    if (!portArkLive() || !portArkFull()) return;
    portArkMusicStats(S, MS_N);
    if (S[MS_GEN] != MM.gen) {   /* a (re)load: the machine must come up clean */
        if (MM.gen) mmLifeSum(MM.last);
        MM.gen = S[MS_GEN]; MM.lives++;
        MM.idBadT = MM.gapT = MM.beatPlayT = MM.ownStillT = 0; MM.owner = 0;
        if (S[MS_FROZEN] || S[MS_PAUSED] || S[MS_QUEUED] || S[MS_NBEAT] || S[MS_NFACX] || S[MS_NRUN] || S[MS_NRUNX] || S[MS_NBLOCKED] || S[MS_NPAUSE] || ms != MISSION_STATE_1 ||
            (g_musicXTrack3CurrentTrackNum && S[MS_ST] != 2))
            issue("music: life %d not reset clean (frozen %d paused %d queued %d beat %d X %d run %d runX %d blocked %d pause %d, mission state %d, track3 %d state %d)",
                  MM.lives, S[MS_FROZEN], S[MS_PAUSED], S[MS_QUEUED], S[MS_NBEAT], S[MS_NFACX], S[MS_NRUN], S[MS_NRUNX], S[MS_NBLOCKED], S[MS_NPAUSE], ms, g_musicXTrack3CurrentTrackNum, S[MS_ST]);
        else { MM.resetsOk++; lg("music: life %d: clean reset (gen %d, phase %d, state %d, track1 %d)", MM.lives, S[MS_GEN], S[MS_PHASE], S[MS_ST], g_musicXTrack1CurrentTrackNum); }
        memcpy(MM.last, S, sizeof MM.last);   /* the per-life counters start again at 0 */
    }
    for (i = MS_NBEAT; i <= MS_NBLOCKED; i++) if (S[i] != MM.last[i] && i != MS_NBLOCKED)
        lg("music: cue %s #%d (phase %d, state %d, track1 %d vol %d, track3 %d vol %d)", i == MS_NBEAT ? "beat" : i == MS_NFACX ? "Facility X" : i == MS_NRUN ? "Runway" : i == MS_NRUNX ? "Runway X" : "bridge",
           S[i], S[MS_PHASE], S[MS_ST], g_musicXTrack1CurrentTrackNum, mmVol(1), g_musicXTrack3CurrentTrackNum, mmVol(3));
    if (S[MS_NBLOCKED] != MM.last[MS_NBLOCKED]) lg("music: a double trigger was blocked (%d)", S[MS_NBLOCKED]);
    memcpy(MM.last, S, sizeof MM.last);
    if (!MM.dblBad && (S[MS_NBEAT] > 1 || S[MS_NFACX] > 1 || S[MS_NRUN] > 1 || S[MS_NRUNX] > 1)) {
        MM.dblBad = 1; issue("music: a cue started twice in one life (beat %d, Facility X %d, Runway %d, Runway X %d)", S[MS_NBEAT], S[MS_NFACX], S[MS_NRUN], S[MS_NRUNX]); }

    /* the watch pause / resume, once: finp2 flow, leg 1, the beat running for 3 s */
    if (K.finp2 && K.p2Leg == 0 && MM.pz < 3 && !S[MS_FROZEN] && !(getenv("GE_ARK_MUSPAUSETEST") && getenv("GE_ARK_MUSPAUSETEST")[0] == '0')) {
        s32 loops = 0, since = 0, xt = 0, mst = portArkMusicBeatState(&loops, &since, &xt);
        MM.pzF++;   /* frames since the last pause-test step */
        if (MM.pz == 0 && mst == 4 && since >= 3 * TPS && ms == MISSION_STATE_1) {
            MM.pzVol = mmVol(3); MM.pzT = K.total; MM.pzF = 0; MM.pz = 1;
            lg("music: pause test: the watch opens during the beat (beat %.1f s, track3 vol %d, track1 %d vol %d)", since / 60.0f, MM.pzVol, g_musicXTrack1CurrentTrackNum, mmVol(1));
            sub_GAME_7F0C1310();
        } else if (MM.pz == 1 && K.total - MM.pzT >= 45 && MM.pzF >= 45) {   /* 45 ticks and 45 frames: the fades step per frame (low fps runs stepped over them) */
            s32 ok = 1;
            if (mmVol(3) != 0) { ok = 0; issue("music: pause test: the beat still sounds under the watch (track3 vol %d)", mmVol(3)); }
            if (g_musicXTrack2CurrentTrackNum != M_WATCH) { ok = 0; issue("music: pause test: no watch music on Track 2 (track %d)", g_musicXTrack2CurrentTrackNum); }
            if (!S[MS_PAUSED] || mst != 4) { ok = 0; issue("music: pause test: the machine did not hold (paused %d, state %d)", S[MS_PAUSED], mst); }
            if (ok) lg("music: pause test: beat faded out with the watch, watch music on Track 2, machine holds (state %d)", mst);
            MM.pzT3 = musicTrack3GetTicks(); MM.pzOk = ok;
            sub_GAME_7F0C1340(); MM.pzT = K.total; MM.pzF = 0; MM.pz = 2;
        } else if (MM.pz == 2 && K.total - MM.pzT >= 90 && MM.pzF >= 90) {
            s32 ok = MM.pzOk, t3 = musicTrack3GetTicks();
            if (mmVol(3) * 10 < MM.pzVol * 9) { ok = 0; issue("music: pause test: the beat did not come back after the watch (vol %d of %d)", mmVol(3), MM.pzVol); }
            if (mmOn(1)) { ok = 0; issue("music: pause test: the Facility theme came back under the beat after the watch (track1 %d vol %d)", g_musicXTrack1CurrentTrackNum, mmVol(1)); }
            if (mmOn(2)) { ok = 0; issue("music: pause test: the watch music still sounds after the resume (track2 %d vol %d)", g_musicXTrack2CurrentTrackNum, mmVol(2)); }
            if (S[MS_PAUSED] || (mst != 4 && mst != 5)) { ok = 0; issue("music: pause test: the machine is not back on the beat (paused %d, state %d)", S[MS_PAUSED], mst); }
            if (t3 == MM.pzT3) { ok = 0; issue("music: pause test: the beat sequence does not advance after the resume (ticks %d)", t3); }
            lg("music: pause test %s: beat back at vol %d (of %d), Track 3 +%d ticks since the resume, track1 %s, state %d", ok ? "ok" : "FAILED", mmVol(3), MM.pzVol, t3 - MM.pzT3,
               mmOn(1) ? "audible" : "silent", mst);
            MM.pz = 3; MM.pzOk = ok;
        }
    }

    if (S[MS_FROZEN] || S[MS_PAUSED] || ms != MISSION_STATE_1) { MM.gapT = MM.idBadT = MM.beatPlayT = MM.ownStillT = 0; MM.owner = 0; return; }
    /* silent dead gap: no music player audible */
    if (!mmOn(1) && !mmOn(2) && !mmOn(3)) { MM.gapT += dt; if (MM.gapT > MM.gapMax) MM.gapMax = MM.gapT; }
    else MM.gapT = 0;
    if (MM.gapT > 45 && !MM.gapBad) { MM.gapBad = 1; issue("music: silent dead gap %.2f s (phase %d, state %d, tracks %d/%d/%d)", MM.gapT / 60.0f, S[MS_PHASE], S[MS_ST], g_musicXTrack1CurrentTrackNum, g_musicXTrack2CurrentTrackNum, g_musicXTrack3CurrentTrackNum); }
    /* the owning player's sequence must advance (a stopped / ended sequence at full volume is a silent gap too) */
    {   s32 own = (S[MS_ST] == 2 || S[MS_ST] == 4 || S[MS_ST] == 5) ? 3 : (S[MS_ST] == 6 ? 0 : 1);
        s32 tk = own == 3 ? musicTrack3GetTicks() : own == 1 ? musicTrack1GetTicks() : 0;
        if (own != MM.owner) { MM.owner = own; MM.ownTicks = tk; MM.ownStillT = 0; }
        else if (own && tk == MM.ownTicks) MM.ownStillT += dt;
        else { MM.ownTicks = tk; MM.ownStillT = 0; }
        if (own && MM.ownStillT > 45 && !MM.gapBad) { MM.gapBad = 1; issue("music: Track %d stuck %.2f s at ticks %d (phase %d, state %d) - a silent gap", own, MM.ownStillT / 60.0f, tk, S[MS_PHASE], S[MS_ST]); } }
    /* exact stock track per settled phase */
    if (S[MS_ST] == 0 && !S[MS_NOBINS]) {
        want = S[MS_PHASE] == 0 ? M_DAM : S[MS_PHASE] == 1 ? M_FACILITY : S[MS_PHASE] == 2 ? M_FACILITYX : (S[MS_NRUNX] ? M_RUNWAYX : M_RUNWAY);
        if (g_musicXTrack1CurrentTrackNum != want) MM.idBadT += dt; else MM.idBadT = 0;
        if (MM.idBadT > 20 && !MM.idBad) { MM.idBad = 1; issue("music: phase %d plays track %d on Track 1, want %d", S[MS_PHASE], g_musicXTrack1CurrentTrackNum, want); }
    } else MM.idBadT = 0;
    /* the beat owns the score: the Facility theme must be gone after its 1.5 s fade */
    {   s32 loops = 0, since = 0, xt = 0, mst = portArkMusicBeatState(&loops, &since, &xt);
        if ((mst == 4 || mst == 5) && since > 150 && mmOn(1)) MM.beatPlayT += dt; else MM.beatPlayT = 0;
        if (MM.beatPlayT > 30 && !MM.beatPlayBad) { MM.beatPlayBad = 1; issue("music: Track 1 (%d, vol %d) audible under the finale beat - double-play", g_musicXTrack1CurrentTrackNum, mmVol(1)); }
        if ((mst == 4 || mst == 5) && !g_musicXTrack3CurrentTrackNum) issue("music: beat state %d without a sequence on Track 3", mst); }
}
static void musSummary(void)
{
    s32 S[MS_N];
    if (!MM.gen) return;
    portArkMusicStats(S, MS_N);
    lg("music summary: lives %d (clean resets %d), cues: beat %d, Facility X %d, Runway %d, Runway X %d, bridges %d, double triggers blocked %d; aborts frozen %d/%d; longest silence %.2f s; pause test %s",
       MM.lives, MM.resetsOk, MM.sBeat + S[MS_NBEAT], MM.sFacX + S[MS_NFACX], MM.sRun + S[MS_NRUN], MM.sRunX + S[MS_NRUNX], MM.sBridge + S[MS_NBRIDGE], MM.sBlocked + S[MS_NBLOCKED],
       MM.abortOk, MM.aborts, MM.gapMax / 60.0f, MM.pz == 3 ? (MM.pzOk ? "ok" : "FAILED") : MM.pz ? "incomplete" : "not run");
    if (K.finp2 && MM.pz && MM.pz < 3) issue("music: the pause test did not complete (step %d)", MM.pz);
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
    /* GE_ARK_STOCKVIEW="name:x,feetY,z,lookX,lookY,lookZ;..." (+ GE_ARK_STOCKSTAGE, default facility): comparison
     * renders in the STOCK level (Arkhangelsk off), same camera as a v0.2 shot mapped back to the level's own units */
    if (getenv("GE_ARK_STOCKVIEW")) { const char *st = getenv("GE_ARK_STOCKSTAGE"); b3sSetEnv("GE_STAGE", st ? st : "facility"); }
    else if (getenv("GE_ARK_DEMOFIRST") && getenv("GE_ARK_DEMOFIRST")[0]) {
        /* v0.3.1.2 regression (Rudi 21.11. 12:49): attract demo first (loads the stock Facility / Runway bg as a real
         * stage), back at the title, idle, then Arkhangelsk from its Mission Select entry. No GE_ARK env: menu pick only. */
        b3sSetEnv("GE_DEMO", getenv("GE_ARK_DEMOFIRST")); K.demoFirst = 1;
    }
    else { b3sSetEnv("GE_ARK", "1"); b3sSetEnv("GE_STAGE", "dam"); }
    if (!getenv("GE_WINDOW")) b3sSetEnv("GE_WINDOW", "1280x720");
    b3sSetEnv("GE_NOINISAVE", "1"); b3sSetEnv("GE_NOMSGBOX", "1");
    b3sTimestamp(ts, sizeof ts);
    b3sMkdir(portRootPath("Data")); b3sMkdir(portRootPath("Data/Logs")); b3sMkdir(portRootPath("Data/Logs/arkcheck"));
    snprintf(sub, sizeof sub, "Data/Logs/arkcheck/%s", ts); b3sMkdir(portRootPath(sub));
    snprintf(K.dir, sizeof K.dir, "%s/", portRootPath(sub));
    { char p[700]; snprintf(p, sizeof p, "%sarkcheck.log", K.dir); K.log = fopen(p, "w"); }
    K.phase = K.demoFirst ? P_RSTWAIT : P_WAIT;
    { const char *ti = getenv("GE_ARK_TITLEIDLE"); K.titleIdle = ti ? atoi(ti) : 600; }
    if (K.demoFirst) lg("demo first: attract demo %s, then %d title ticks idle, then Arkhangelsk from Mission Select", getenv("GE_ARK_DEMOFIRST"), K.titleIdle);
    { const char *p3 = getenv("GE_ARK_POINT3"); K.point3 = p3 && p3[0] == '1'; }
    { const char *g = getenv("GE_ARK_WEAPONSWITCH"); K.wsw = (g && g[0] && g[0] != '0'); }   /* v0.3.1: weapon switch test */
    { const char *g = getenv("GE_ARK_PLATEWALK"); K.plateWalk = (g && g[0] && g[0] != '0'); }   /* v0.3.1: walk over the bolted plate */
    { const char *g = getenv("GE_ARK_GUNSHOTS"); K.gunShow = (g && g[0] && g[0] != '0'); }   /* v0.3.1: Piton Gun in-hand stills */
    { const char *r = getenv("GE_ARK_RESTARTS"); K.rstN = r ? atoi(r) : 0; { const char *d = getenv("GE_DIFF"); K.rstDiff0 = d ? d[0] - '0' : 0; } }
    { const char *s = getenv("GE_ARK_SPAWNTEST"); K.spawnTest = (s && s[0] && s[0] != '0'); }
    { const char *s = getenv("GE_ARK_AUDIT"); K.audit = (s && s[0] && s[0] != '0'); }
    { const char *s = getenv("GE_ARK_SCENETEST"); K.sceneTest = (s && s[0] && s[0] != '0'); }
    { const char *s = getenv("GE_ARK_SCENEFAILS"); K.sceneFail = (s && s[0] && s[0] != '0'); }
    for (int i = 1; i < argc; i++) {
        if (!argv[i]) continue;
        if (!strcmp(argv[i], "--ark-spawn-test")) K.spawnTest = 1;
        if (!strcmp(argv[i], "--ark-audit")) K.audit = 1;
        if (!strcmp(argv[i], "--ark-scene-test")) K.sceneTest = 1;
        if (!strcmp(argv[i], "--ark-scene-fails")) K.sceneFail = 1;
    }
    if (K.sceneTest || K.sceneFail) b3sSetEnv("GE_ARK_FILMSCENE", "1");   /* v0.2.8: the scene is off by default */
    { const char *s = getenv("GE_ARK_STILLS"); K.stills = (s && s[0] && s[0] != '0'); }
    { const char *s = getenv("GE_ARK_LOOKV"); K.lookV = s ? (f32)atof(s) : 0.0f; }   /* v0.2.12b: look pitch for the walk-in + drop film */
    { const char *s = getenv("GE_ARK_APPROACH"); K.approach = (s && s[0] && s[0] != '0'); if (K.approach) K.stills = 1; }   /* v0.2.12b */
    { const char *s = getenv("GE_ARK_FLICKER"); K.flick = (s && s[0] && s[0] != '0'); }
    { const char *s = getenv("GE_ARK_CONTEST"); K.conTest = (s && s[0] && s[0] != '0'); }
    { const char *s = getenv("GE_ARK_SMOOTHDROP"); K.smooth = (s && s[0] && s[0] != '0'); }   /* v0.2.12: player-like drop, per-frame trace */
    for (int i = 1; i < argc; i++) {
        if (argv[i] && !strcmp(argv[i], "--ark-shaft-stills")) K.stills = 1;
        if (argv[i] && !strcmp(argv[i], "--ark-console-test")) K.conTest = 1;
    }
    if (K.audit) { K.film = 1; K.spawnTest = 0; }
    { char p[700]; snprintf(p, sizeof p, "%sdroptrace.txt", K.dir); b3sSetEnv("GE_ARK_DROPTRACE", p); }
    if (K.stills || K.flick) b3sSetEnv("GE_ARK_SPAWN_BUNGEE", "1");   /* stills: bungee spawn + the real jump onto the ledge first */
    { const char *s = getenv("GE_ARK_FACEND"); K.facend = (s && s[0] && s[0] != '0'); }
    {   const char *s = getenv("GE_ARK_FINALECON"), *f = getenv("GE_ARK_SPAWN_FINALE");
        if (s && s[0] && s[0] != '0') { K.facend = 1; K.finMode = 1; }
        else if (K.facend && f && f[0] && f[0] != '0') K.finMode = 2;
        for (s32 i = 1; argv && i < argc; i++) if (argv[i] && !strcmp(argv[i], "--ark-spawn-finale") && K.facend && !K.finMode) K.finMode = 2; }
    {   const char *s = getenv("GE_ARK_FINALREAL"); K.finReal = (s && s[0] && s[0] != '0');
        if (K.finReal) {
            { const char *e = getenv("GE_ARK_FINREAL_SHOOT"); K.frShoot = (e && e[0] && e[0] != '0'); }
            if (K.facend) issue("finreal: GE_ARK_FACEND / GE_ARK_FINALECON must not be set for the real-input spec");
            K.facend = 0; K.finMode = 0;
            b3sSetEnv("GE_DIFF", "3"); b3sSetEnv("GE_ARK", "1"); b3sSetEnv("GE_STAGE", "dam");
            lg("finreal spec: difficulty 007, Dam start, console ark_finale, then pad input only (Z, stick) - no GE_ARK_FACEND, no invincibility, no teleports");
        } }
    {   const char *s = getenv("GE_ARK_FINAUTO"); K.finauto = (s && s[0] && s[0] != '0');
        if (K.finauto) {
            if (K.facend) issue("finauto: GE_ARK_FACEND / GE_ARK_FINALECON must not be set");
            K.facend = 0; K.finMode = 0; K.finReal = 0;
            b3sSetEnv("GE_DIFF", "3"); b3sSetEnv("GE_ARK", "1"); b3sSetEnv("GE_STAGE", "dam");
            lg("finauto spec (GM-28 #11): difficulty 007, Dam start, ark_gashall (arrival only), room 61, pad input only: the film finale arms itself without ark_finale, 'Wait for Alec.', vent, lab, door, seal");
        } }
    {   const char *s = getenv("GE_ARK_FIN59"); K.fin59 = (s && s[0] && s[0] != '0');
        if (K.fin59) {
            K.facend = 0; K.finMode = 0; K.finReal = 0;
            b3sSetEnv("GE_DIFF", "3"); b3sSetEnv("GE_ARK", "1"); b3sSetEnv("GE_STAGE", "dam");
            lg("fin59 spec: difficulty 007, Dam start, console ark_finale (room 59), walk into room 60, abort, restart, again");
        } }
    {   const char *s = getenv("GE_ARK_FINP1"); K.finp1 = (s && s[0] && s[0] != '0');
        if (K.finp1) {
            K.facend = 0; K.finMode = 0; K.finReal = 0; K.fin59 = 0;
            b3sSetEnv("GE_DIFF", "3"); b3sSetEnv("GE_ARK", "1"); b3sSetEnv("GE_STAGE", "dam");
            lg("finp1 spec: difficulty 007, ark_finale, room 60 vent opens, Alec climbs out, shoots the lab scientist, waits at the decoder door; abort, restart, What-If leg");
        } }
    {   const char *sc = getenv("GE_ARK_FINCART"); K.fincart = (sc && sc[0] && sc[0] != '0');
        if (K.fincart) { K.finp1 = 1; K.facend = 0; K.finMode = 0; K.finReal = 0; K.fin59 = 0; b3sSetEnv("GE_DIFF", "3"); b3sSetEnv("GE_ARK", "1"); b3sSetEnv("GE_STAGE", "dam"); lg("fincart spec (GM-24): difficulty 007, ark_finale, then the film roll-cage cart and Rudi's gas canisters from the player's eye (bottling room overview, cart close-ups, the canister rows, the bomb's tank, a Facility drum cluster, the Runway drums) + the model checks (cart model loaded / extent = hitbox / wheels on the floor, every gas tank / drum drawn with Rudi's canister, ground contact, the bomb marker on the canister wall, dyn gfx/vtx peak headroom)"); } }
    {   const char *sl = getenv("GE_ARK_FINLASER"); K.finlaser = (sl && sl[0] && sl[0] != '0');
        if (K.finlaser) { K.finp1 = 1; K.facend = 0; K.finMode = 0; K.finReal = 0; K.fin59 = 0; b3sSetEnv("GE_DIFF", "3"); b3sSetEnv("GE_ARK", "1"); b3sSetEnv("GE_STAGE", "dam"); lg("finlaser spec (GM-22): difficulty 007, ark_finale, then the Piton Gun held on a wall, the floor, a glass pane and a metal door: one steady green beam (no gap while the trigger is held, out at once on release / weapon switch), 0 bullet holes from it, the PP7 on the same spots still makes holes; dyn gfx/vtx peak, 0 overflows"); } }
    {   const char *sb = getenv("GE_ARK_FINBELT"); K.finbelt = (sb && sb[0] && sb[0] != '0');
        if (K.finbelt) { K.finp1 = 1; K.facend = 0; K.finMode = 0; K.finReal = 0; K.fin59 = 0; b3sSetEnv("GE_DIFF", "3"); b3sSetEnv("GE_ARK", "1"); b3sSetEnv("GE_STAGE", "dam"); lg("finbelt spec (GM-23): difficulty 007, ark_finale, then the conveyor in the bottling room from the player's eye (belt still / running, shutter shut / half / up, a ride view) + the geometry checks (stock belt masked out, one belt drawn, scroll only while running)"); } }
    {   const char *sa = getenv("GE_ARK_ARKAI"), *sm = getenv("GE_ARK_ARKAI_M2"); K.arkai = (sa && sa[0] && sa[0] != '0');
        K.arkaim2 = (sm && sm[0] && sm[0] != '0');
        { const char *s4 = getenv("GE_ARK_ARKAI_M4"); K.arkaim4 = (s4 && s4[0] && s4[0] != '0'); if (K.arkaim4) lg("arkai_m4 spec (GM-27 M4): roles / officer, cover fire, flank, marking, backup, officer down + promotion, weapon pickup, aim, alarm, relay search, scientist witness, idle routines / chatter"); }
        { const char *s3 = getenv("GE_ARK_ARKAI_M3"); K.arkaim3 = (s3 && s3[0] && s3[0] != '0') || K.arkaim4; if (K.arkaim3) { K.arkaim2 = 1; lg("arkai_m3 spec (GM-27 M3): cover reload, wounded fall-back + flank, arm's-length evasion, blind fire, grenade / mine flight, SMG push / rifle range, pursuit, the switch"); } } if (K.arkaim2) { K.arkai = 1; lg("arkai_m2 spec (GM-27 M2): 3D sight over heights, noise -> approach -> fight, a hit from hiding, body, glass / camera, crouch / partial cover / weapon / periphery, steps, impact, glass line, open door, traces, noise priority, smoke + COOLING + room warning, the switch"); }
        if (K.arkai) { extern void arkTacTestIdle(s32 on); arkTacTestIdle(K.arkaim4); }   /* GM-27 M4: routine looks / pauses / chatter off for the M1-M3 sight checks (they need a still guard); arkai_m4 checks them */
        if (K.arkai) { b3sSetEnv("GE_DIFF", "3"); b3sSetEnv("GE_ARK", "1"); b3sSetEnv("GE_STAGE", "dam"); lg("arkai spec (GM-27): difficulty 007, Dam start, the tactical combat layer per zone (Dam / Facility / Runway): Bond behind a soldier, a far sighting (SUSP -> COMBAT), the fight (bursts / pauses / reloads, no round into cover or a comrade), Bond's rounds beside him (suppression), Bond out of sight (search at the last known spot), a close pop-up (startle, smooth turn), two soldiers on one line (fan out); the switch ark_combat_ai 0 / 1, call-outs, the overlay"); } }
    {   const char *se = getenv("GE_ARK_FINESC"); K.finesc = (se && se[0] && se[0] != '0');
        if (K.finesc) { b3sSetEnv("GE_ARK_FINP4", "1"); lg("finesc spec (GM-20 / 5.9): the finp4 flow, leg 1, then the escape: the gas-tank cart pushed with real stick input toward the belt + the cover geometry + B grab / pull, the conveyor panel with a real use/B (belt, tunnel door - no shutter, the soldiers' distraction window, Ourumov's order), the hop onto the running belt by walking into it, the ride (turning and firing) and the drop onto the runway, the pursuit out of the Facility exits within the chr slot limits, the bomb clock on the HUD, 00:00 -> the Facility explodes, Bond dies (mission failed)"); } }
    {   const char *ss = getenv("GE_ARK_FINSHOT"); K.finshot = (ss && ss[0] && ss[0] != '0');
        if (K.finshot) { b3sSetEnv("GE_ARK_FINP4", "1"); lg("finshot spec (GM-26): the finp4 flow, leg 1, up to the 3:00 press, then a round of Bond's on the planted bomb: it goes off at once (the Facility explodes, Bond dies)"); } }
    {   const char *e1 = getenv("GE_ARK_P4NOSUR"), *e2 = getenv("GE_ARK_P4ARMED");
        K.p4NoSur = e1 && e1[0] == '1'; K.p4Armed = e2 && e2[0] == '1';
        if (K.p4NoSur) lg("GM-28 test mode P4NOSUR (t1017u): Bond kills landed jumpers - every kill of his gets a replacement from the glass room too");
        if (K.p4Armed) lg("GM-28 test mode P4ARMED: Bond keeps his weapon after the surrender - Alec is shot, mission failed"); }
    {   const char *s4 = getenv("GE_ARK_FINP4"); K.finp4 = (s4 && s4[0] && s4[0] != '0');
        if (K.finp4) { b3sSetEnv("GE_ARK_FINP3", "1"); lg("finp4 spec: the finp3 flow, then package 4: exits 57 / 58 + the tunnel door locked from ark_finale (real use/B checks; the conveyor mouth open, no shutter), the decoder-door blast, the storm, Ourumov immortal, the hostage countdown, Facility X, the shot on Alec, exits only unlocked (stay shut until use/B); legs: normal (+ Bond's hits on Ourumov / Alec in the storm), What-If (squad wiped before the break, Bond kills storm soldiers -> reinforcements, Bond in room 61, Bond camps in room 65, Bond hits Ourumov in the countdown), a restart between"); } }
    {   const char *sd = getenv("GE_ARK_FINDEC");
        K.findec = (sd && sd[0] && sd[0] != '0');
        if (K.findec) { b3sSetEnv("GE_ARK_FINP2", "1"); lg("findec spec: the finp2 flow, leg 1, with photo stops on the film door decoder: room-61 plate, Alec's hand, the room-68 plate, live HQ/LQ swap"); } }
    {   const char *s = getenv("GE_ARK_FINP2"), *s3 = getenv("GE_ARK_FINP3"); K.finp2 = (s && s[0] && s[0] != '0');
        K.finp3 = (s3 && s3[0] && s3[0] != '0');
        if (K.finp3) { K.finp2 = 1; lg("finp3 spec: the finp2 flow (Alec: silenced PP7 -> guard 2's KF7 Soviet), then package 3: glass squad, Fire!, Alec's KF7 bursts, persistent holes, the break, the jump, Alec's kills, the handoff; legs: normal, What-If (Bond breaks 311 first, Bond kills the squad mid-jump), What-If (Bond kills the squad before the break), each after a restart"); }
        if (K.finp2) {
            K.facend = 0; K.finMode = 0; K.finReal = 0; K.fin59 = 0; K.finp1 = 0;
            b3sSetEnv("GE_DIFF", "3"); b3sSetEnv("GE_ARK", "1"); b3sSetEnv("GE_STAGE", "dam");
            lg("finp2 spec: difficulty 007, ark_finale, package 1, decoder door (Z), both inside -> seal, alarm, beat, Alec's sprint, the green circle, room-65 guards on the balcony, Alec's bursts, stair tumble + railing fall, Alec in cover; abort, restart, What-If leg (Bond waits in 61, Bond kills the guards)");
        } }
    if (K.facend) {
        b3sSetEnv("GE_DIFF", "3");                 /* 007 */
        if (K.finMode == 1) {
            b3sSetEnv("GE_ARK", "1"); b3sSetEnv("GE_STAGE", "dam");
            lg("facend spec: difficulty 007, Dam start, then the console command ark_finale");
        } else {
            b3sSetEnv("GE_ARK_SPAWN_BOTTLING", "1");
            lg("facend spec: difficulty 007, spawn outside the bottling door-decoder door%s", K.finMode == 2 ? " (--ark-spawn-finale)" : "");
        }
    }
    if (K.spawnTest || K.audit || K.sceneTest || K.sceneFail || K.stills || K.flick || K.facend) { extern void portArkSpawnInit(int argc, char **argv); portArkSpawnInit(argc, argv); }
    lg("Arkhangelsk walkthrough check ON, build %s%s%s%s%s%s", portBuildString(), K.point3 ? " (point-3 renders only)" : "",
       K.spawnTest ? " (bungee spawn test)" : "", K.audit ? " (shaft audit + drop film)" : "",
       K.sceneTest ? " (film scene test)" : "", K.sceneFail ? " (film scene fail states)" : "");
    b3sStartWatchdog(900, 30, wdSoft, wdHard);
}
s32 portArkCheckEnabled(void) { return K.enabled; }
s32 portArkCheckDemoFirst(void) { return K.enabled && K.demoFirst; }
s32 portArkCheckStage(void)
{
    const char *st = getenv("GE_ARK_STOCKSTAGE");
    if (!getenv("GE_ARK_STOCKVIEW")) return LEVELID_DAM;
    if (st && !strcmp(st, "runway")) return LEVELID_RUNWAY;
    if (st && !strcmp(st, "dam")) return LEVELID_DAM;
    return LEVELID_FACILITY;
}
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
static void logDrawn(const char *what);
static void shot(const char *name)
{
    if (shotBusy()) return;
    snprintf(K.shotPath, sizeof K.shotPath, "%s%02d_%s.png", K.dir, ++K.shotN, name);
    __sync_synchronize(); K.shotReq++; K.shotWait = 0;
    lg("screenshot %s", K.shotPath);
}
static void shotPoll(void)
{
    if (shotBusy()) { if (++K.shotWait > 3 * TPS) { K.shotDone = K.shotReq; issue("screenshot not captured (%s)", K.shotPath); } return; }
    if (K.shotOk) { { const char *b = K.shotPath; for (const char *c = K.shotPath; *c; c++) if (*c == '/') b = c + 1; logDrawn(b); }   /* v0.2.1: the drawn rooms of every captured frame (+ layer isolation) */
                    K.shotsOk++; if (K.shotBlank) { K.shotsBlank++; issue("blank screenshot (%s)", K.shotPath); } K.shotOk = 0; }
}

/* ------------------------------------------------------------------ helpers */
static s32 isoCheck(const char *what, s32 verbose);
static void logDrawn(const char *what)
{    { extern s32 portBgDrawnRoomBox(s32 i, s32 *room, f32 box[4], s32 *order); s32 rm, od; f32 bx[4]; char t[400]; s32 o = 0;
      for (s32 k = 0; k < 12 && portBgDrawnRoomBox(k, &rm, bx, &od); k++) o += snprintf(t + o, sizeof t - o, "%d[%d L%d: %.0f,%.0f-%.0f,%.0f] ", rm, od & 255, od >> 8, bx[0], bx[1], bx[2], bx[3]);
      if (o) lg("%s: room boxes %s", what, t);
      { extern f32 fogGetScaledFarFogIntensity(void); extern f32 bgGetLevelVisibilityScale(void); extern void viGetZRange(f32 *z);
        f32 zr[2]; viGetZRange(zr); lg("%s: zrange %.1f %.1f vs %.3f scaledfar %.1f", what, zr[0], zr[1], bgGetLevelVisibilityScale(), fogGetScaledFarFogIntensity()); } }

    s32 r[300], n = bgCopyDrawnRoomsToList(r, 300); char b[1400]; s32 o = 0;
    for (s32 i = 0; i < n && o < 1300; i++) o += snprintf(b + o, sizeof b - o, "%d ", r[i]);
    b[o] = 0; lg("%s: %d rooms drawn: %s", what, n, b);
    if (g_CurrentPlayer && g_CurrentPlayer->prop) {
        f32 s = get_room_data_float2();
        lg("%s: render eye %.1f %.1f %.1f feetY %.1f room %d verta %.1f theta %.1f",
           what, g_CurrentPlayer->field_3C4 / s, g_CurrentPlayer->field_3C8 / s, g_CurrentPlayer->field_3CC / s,
           g_CurrentPlayer->field_70 / s, g_CurrentPlayer->prop->stan ? (s32)g_CurrentPlayer->prop->stan->room : -1,
           g_CurrentPlayer->vv_verta, g_CurrentPlayer->vv_theta);
    }
    if (portArkLive() && !getenv("GE_ARK_STOCKVIEW")) isoCheck(what, 1);
}

static f32 SC(void) { return get_room_data_float2(); }
/* v0.2.1 layer isolation monitor: the drawn list of every 6th tick, against the camera room's side */
extern s32 g_BgCurrentRoom; extern s32 portArkPart(s32 room); extern s32 portArkHatchOpen(void);
extern void portArkVisStats(s32 last[3], s32 total[3], s32 *frames, s32 *dropped, s32 *ndropped);
static struct { s32 samples[3], leaks, maxOther[3], phaseSeen; } ISO;
static s32 isoSide(s32 r) { s32 p = portArkPart(r); return p == 1 ? 0 : r == ARK_R_SHAFT1 || r == ARK_F_BASE + 13 ? 2 : 1; }
static s32 isoCheck(const char *what, s32 verbose)
{
    s32 r[300], n = bgCopyDrawnRoomsToList(r, 300), cam = g_BgCurrentRoom, cs = isoSide(cam), open = portArkHatchOpen(), bad = 0, other = 0;
    char b[600]; s32 o = 0;
    for (s32 i = 0; i < n; i++) {
        s32 rs = isoSide(r[i]), leak;
        /* v0.2.8: shaft 1 carries the ledge moss -> always allowed from the Dam; the vent only with the hatch open */
        if (cs == 0) leak = rs == 1 || (r[i] == ARK_F_BASE + 13 && !open);
        else if (cs == 1) leak = rs != 1;
        else leak = rs == 0 && !open;
        if (rs != cs) other++;
        if (leak) { bad++; if (o < 560) o += snprintf(b + o, sizeof b - o, "%d ", r[i]); }
    }
    ISO.samples[cs]++; if (other > ISO.maxOther[cs]) ISO.maxOther[cs] = other;
    if (bad) { ISO.leaks++; if (ISO.leaks <= 5) issue("visibility leak (%s): camera room %d (side %d, hatch %s) draws %d room(s) of the other side: %s", what, cam, cs, open ? "open" : "shut", bad, b); }
    if (verbose) {
        s32 last[3], tot[3], fr, dr[8], nd; char d[100]; s32 q = 0; portArkVisStats(last, tot, &fr, dr, &nd);
        for (s32 i = 0; i < nd; i++) q += snprintf(d + q, sizeof d - q, "%d ", dr[i]);
        d[q] = 0;
        lg("%s: iso camera room %d side %d hatch %s: %d drawn, %d of another side, %d leak(s); vis filter dropped this frame Dam %d / F+R %d / shaft %d [%s]",
           what, cam, cs, open ? "open" : "shut", n, other, bad, last[0], last[1], last[2], d);
    }
    return bad;
}
static s32 bondRoom(void) { PropRecord *p = g_CurrentPlayer->prop; return p && p->stan ? (s32)p->stan->room : -1; }
static void bondAuth(f32 o[3]) { PropRecord *p = g_CurrentPlayer->prop; f32 s = SC(); o[0] = p->pos.x / s; o[1] = g_CurrentPlayer->field_70 / s; o[2] = p->pos.z / s; }
static f32 s_lastPlace[3];
static s32 s_placeN;   /* GM-27 M2: placements by the harness (a jump without one is the game moving Bond) */
static void place(f32 x, f32 feet, f32 z, StandTile *t)
{
    s_placeN++; s_lastPlace[0] = x; s_lastPlace[1] = feet; s_lastPlace[2] = z;
    PropRecord *bp = g_CurrentPlayer->prop; f32 s = SC(); coord3d eye;
    eye.x = x * s; eye.y = feet * s + g_CurrentPlayer->eyeheight; eye.z = z * s;
    change_player_pos_to_target(&g_CurrentPlayer->field_488, &eye, t);
    g_CurrentPlayer->previous_collision_info = g_CurrentPlayer->field_488;
    bp->pos = eye; bp->stan = t;
    g_CurrentPlayer->bondprevpos = eye;
    g_CurrentPlayer->field_3B8.x = eye.x / 0.100000024f;
    g_CurrentPlayer->field_3B8.y = eye.y / 0.100000024f;
    g_CurrentPlayer->field_3B8.z = eye.z / 0.100000024f;
    g_CurrentPlayer->field_3C4 = eye.x;
    g_CurrentPlayer->field_3C8 = eye.y;
    g_CurrentPlayer->field_3CC = eye.z;
    g_CurrentPlayer->field_70 = feet * s; g_CurrentPlayer->field_7C = 0.0f;
    g_CurrentPlayer->speedforwards = 0.0f; g_CurrentPlayer->speedsideways = 0.0f;
    if (K.arkaim2) {   /* GM-27 M2: the engine's floor height + its lag too (as port_ark_rt.c hold): a stale one drops Bond through the floor */
        g_CurrentPlayer->stanHeight = feet * s; g_CurrentPlayer->field_6C = feet * s / 0.17000002f;
        g_CurrentPlayer->field_488.current_tile_ptr = t; g_CurrentPlayer->field_488.current_tile_ptr_for_portals = t;
        /* the stock-spawn movement reset of the console teleport (port_ark_rt.c conTeleport): fall speed, landing bounce,
         * the 'on a prop / lift' tile override (it put Bond back onto the tile of an old spot - a fall that no placement
         * stopped), every speed and push */
        g_CurrentPlayer->field_2A6C = 0; g_CurrentPlayer->field_2A70 = NULL;
        g_CurrentPlayer->field_8C = 0; g_CurrentPlayer->vertical_bounce_adjust = 0.0f;
        g_CurrentPlayer->speedstrafe = g_CurrentPlayer->speedboost = 0.0f;
        g_CurrentPlayer->speedtheta = g_CurrentPlayer->speedverta = 0.0f;
        g_CurrentPlayer->swaytarget = g_CurrentPlayer->swayoffset0 = g_CurrentPlayer->swayoffset2 = 0.0f;   /* no lean carried to the new spot */
        g_CurrentPlayer->bondshotspeed.f[0] = g_CurrentPlayer->bondshotspeed.f[1] = g_CurrentPlayer->bondshotspeed.f[2] = 0.0f;
        { extern vec3d g_ForceBondMoveOffset; g_ForceBondMoveOffset.f[0] = g_ForceBondMoveOffset.f[1] = g_ForceBondMoveOffset.f[2] = 0.0f; }
    }
}
/* Bond onto the floor found under (x, y, z) authored; 0 = no floor (a hole) */
static s32 placeAt(f32 x, f32 y, f32 z, f32 *floor)
{
    f32 s = SC(), fy = 0; coord3d q; StandTile *t;
    q.x = x * s; q.y = y * s; q.z = z * s;
    t = stanFindTileBelowPos(&q, NULL, &fy);
    if (!t || !(fy == fy) || fy < -1e8f || fy > 1e8f) return 0;
    if (!stanTestPointWithinTileBoundsMaybe(t, q.x, q.z)) return 0;   /* GM-27: a tile that does not hold the point (Bond would fall out of the level) */
    if (K.arkaim2 && (t->room == 64 || t->room == 59)) return 0;   /* GM-27 M2: never the bungee platform (room 64 starts the scripted jump ride) or the vent ledge (room 59, the shaft drop) */
    place(x, fy / s, z, t); if (floor) *floor = fy / s;
    return 1;
}
static void face(f32 x, f32 y, f32 z)
{
    f32 a[3], b[3] = { x, 0, z }, d; bondAuth(a); a[1] = 0;
    if (!(x == x) || !(z == z) || !(a[0] == a[0]) || !(a[2] == a[2])) return;
    g_CurrentPlayer->vv_theta = b3cYawTo(a, b);
    d = sqrtf((x - a[0]) * (x - a[0]) + (z - a[2]) * (z - a[2]));
    { f32 eye = g_CurrentPlayer->prop->pos.y / SC();
      if (eye == eye && d == d) g_CurrentPlayer->vv_verta = atan2f(y - eye, d > 1 ? d : 1) * 57.29578f; }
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
    {   /* v0.2.10: in shaft 1 / the F13 well under the open hole the environment is the Dam's (sky + dam wall through the hole) */
        extern s32 portArkHatchIsOpen(void);
        s32 we = (want == 2 && portArkHatchIsOpen() && (room == ARK_R_SHAFT1 || room == ARK_F_BASE + 13)) ? 1 : want;
        if (we != want) lg("%s: under the open hole - Dam environment expected", what);
        if (env != kLayerLv[we]) issue("%s: fog environment %d, expected %d (%s)", what, env, kLayerLv[we], kLayer[we]);
        if (fabsf(vis - kVis[we]) > 0.001f) issue("%s: visibility scale %.3f, expected %.3f", what, vis, kVis[we]);
    }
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
        if (want == 2 && portArkPart(bondRoom()) == 3 && z < ARK_DOOR_Z) { lg("%s: pad %d (%.0f %.0f %.0f) lies in the cut Facility room 69 (now the Runway hut) - skipped", what, i, x, y, z); n--; continue; }
        if (portArkPart(bondRoom()) != want) { issue("%s: pad %d floor in room %d (part %d)", what, i, bondRoom(), portArkPart(bondRoom())); bad++; }
        if (fl > y + 25.0f || fl < y - 400.0f) { issue("%s: pad %d floor %.1f vs pad y %.1f", what, i, fl, y); bad++; }
        if ((s32)pd->stan->room != bondRoom()) lg("%s: pad %d stan room %d, floor found in room %d", what, i, (s32)pd->stan->room, bondRoom());
    }
    K.nProbe += n; K.nProbeBad += bad;
    lg("%s: %d pad floor probes, %d bad", what, n, bad);
}
/* v0.3 full: a closed door just ahead on the way -> use/B once and wait while it moves (pressing B on a moving
 * door turns it round); walk on when it stands open. A locked door stays shut, as for a player. */
extern PropRecord g_Props[];
extern bool bondinvCheckHasKeyFlags(u32 wantkeyflags);
static s32 propOk(PropRecord *pr, void *rec) { return pr >= g_Props && pr < g_Props + MAX_PROPS && pr->voidp == rec; }   /* a live prop of this record */
/* one use/B press from tick `at` of the phase: held 4 ticks as before, but for at least one frame even when a slow
 * frame (low fps, several ticks per frame) jumps over the 4-tick window - otherwise the press is never seen */
static s32 s_pressSeen;
static s32 pressWin(s32 at) { if (K.t < at) { s_pressSeen = 0; return 0; } if (K.t < at + 4 || !s_pressSeen) { s_pressSeen = 1; return 1; } return 0; }
/* v0.3 full: who stands near Bond - guards within 1500 by source section (D < 0x40, F 0x40..0x8F, R 0x90..) */
static void guardCensus(const char *when)
{
    extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots;
    f32 sc = SC(), p[3]; s32 n[3] = { 0 }, dead = 0; bondAuth(p);
    for (s32 i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        if (!c->model || !c->prop) continue;
        f32 dx = c->prop->pos.f[0] / sc - p[0], dz = c->prop->pos.f[2] / sc - p[2];
        if (dx * dx + dz * dz > 1500.0f * 1500.0f) continue;
        if (c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD) { dead++; continue; }
        n[c->chrnum < 0x40 ? 0 : c->chrnum < 0x90 ? 1 : 2]++;
    }
    lg("guards near Bond (%s, within 1500): Dam %d, Facility %d, Runway %d alive, %d down", when, n[0], n[1], n[2], dead);
}
/* v0.3 full: a walk ran out of time - log what stands around Bond (guards, doors) so a stuck walk can be told apart */
static void fullStuck(const f32 p[3], f32 x, f32 z)
{
    extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots;
    f32 sc = SC(), best = 1e9f; s32 bi = -1, i;
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        if (!c->model || !c->prop) continue;
        f32 dx = c->prop->pos.f[0] / sc - p[0], dz = c->prop->pos.f[2] / sc - p[2], d = sqrtf(dx * dx + dz * dz);
        if (d < best) { best = d; bi = i; }
    }
    lg("stuck: Bond %.0f %.0f %.0f room %d -> target %.0f %.0f (%.0f away); nearest guard chr %d at %.0f (action %d)",
       p[0], p[1], p[2], bondRoom(), x, z, sqrtf((x - p[0]) * (x - p[0]) + (z - p[2]) * (z - p[2])),
       bi >= 0 ? g_ChrSlots[bi].chrnum : -1, bi >= 0 ? best : -1.0f, bi >= 0 ? (s32)g_ChrSlots[bi].actiontype : -1);
    for (i = 0; i < ARK_NPDX; i++) {
        DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(i);
        if (!d || d->type != PROPDEF_DOOR || !propOk(d->prop, d)) continue;
        f32 dx = d->prop->pos.f[0] / sc - p[0], dz = d->prop->pos.f[2] / sc - p[2], dd = sqrtf(dx * dx + dz * dz);
        if (dd < 90.0f) lg("stuck: door propdef %d at %.0f (%.0f %.0f, room %d), state %d, open %.2f/%.2f, keyflags %02x", i, dd, d->prop->pos.f[0] / sc, d->prop->pos.f[2] / sc,
                           d->prop->stan ? (s32)d->prop->stan->room : -1, d->openstate, d->openPosition, d->maxFrac, d->keyflags);
    }
}
static s32 fullDoors(const f32 p[3], f32 x, f32 z)
{   /* 1 = a door ahead decides this tick (wait / use), 0 = walk on */
    extern s32 g_PortTrainUse;
    static s32 lastUse = -1000;
    f32 sc = SC(), tx = x - p[0], tz = z - p[2], tl = sqrtf(tx * tx + tz * tz);
    g_PortTrainUse = 0;
    if (tl < 1.0f) return 0;
    for (s32 i = 0; i < ARK_NPDX; i++) {
        DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(i);
        if (!d || d->type != PROPDEF_DOOR || i == ARKS_HATCH_PD || !propOk(d->prop, d)) continue;   /* the laser plate is no door to walk through */
        f32 dx = d->prop->pos.f[0] / sc - p[0], dz = d->prop->pos.f[2] / sc - p[2], dist = sqrtf(dx * dx + dz * dz);
        if (dist > 70.0f || fabsf(d->prop->pos.f[1] / sc - p[1]) > 120.0f) continue;
        f32 ahead = (dx * tx + dz * tz) / (tl * (dist > 1.0f ? dist : 1.0f));
        if (ahead < (dist < 20.0f ? -0.2f : 0.3f)) continue;   /* not ahead (one Bond stands in counts unless it is behind him) */
        if (d->keyflags && !bondinvCheckHasKeyFlags(d->keyflags) && fabsf(d->openPosition) < 0.01f && d->openstate == 0) continue;   /* locked, no key: it stays shut - walk on, as a player bumps it */
        if (d->openstate == DOORSTATE_OPENING) {   /* opening: through once it is half open, else wait */
            static s32 jamPd = -1, jamT, backT; static f32 jamPos;
            if (d->openPosition >= 0.5f * d->maxFrac) continue;
            if (i != jamPd || fabsf(d->openPosition - jamPos) > 0.01f) { jamPd = i; jamPos = d->openPosition; jamT = 0; }
            else if ((jamT += g_ClockTimer) > 30 && backT <= 0) { backT = 40; jamT = 0; lg("door: propdef %d jammed opening at %.2f (Bond in its swing) - stepping back", i, d->openPosition); }
            if (backT > 0) {   /* a swing door opening onto Bond stops on him: step back out of its way, as a player does */
                backT -= g_ClockTimer;
                face(p[0] - dx, p[1] + 50.0f, p[2] - dz); g_PortGotoStickY = 60; return 1;
            }
            g_PortGotoStickY = 0; return 1;
        }
        if (d->openstate == DOORSTATE_CLOSING || fabsf(d->openPosition) < 0.01f) {
            /* shut, or closing on Bond: up to it (use range), look at it, use/B once in 45 ticks (B on a closing door turns it round) */
            if (d->openstate == DOORSTATE_CLOSING && dist > 50.0f) { g_PortGotoStickY = 0; return 1; }
            face(d->prop->pos.f[0] / sc, p[1] + 50.0f, d->prop->pos.f[2] / sc);
            g_PortGotoStickY = dist > 24.0f && d->openstate == 0 ? 40 : 0;
            if (K.total - lastUse > 45) { lastUse = K.total; lg("door: use/B at door propdef %d (layer %d, keyflags %02x, dist %.0f, %s)", i, arkPdLayer(i), d->keyflags, dist, d->openstate ? "closing" : "shut"); }
            if (K.total - lastUse < 3) g_PortTrainUse = 1;
            return 1;
        }
        if (d->openstate != 0) { g_PortGotoStickY = 0; return 1; }   /* other motion: wait */
    }
    return 0;
}
/* v0.3 full: guards are back and follow Bond - when the walk makes no headway for 0.75 s (a guard or a door edge in
 * the way), step round it: walk 0.5 s at 60 deg to the side, alternating sides */
static void fullNudge(const f32 p[3], f32 x, f32 z)
{
    static f32 lx, lz; static s32 still, side = 1, nudge, lastWalk;
    if (K.walkT < lastWalk || K.walkT <= g_ClockTimer) { lx = p[0]; lz = p[2]; still = nudge = 0; }
    lastWalk = K.walkT;
    if ((p[0] - lx) * (p[0] - lx) + (p[2] - lz) * (p[2] - lz) > 2.0f * 2.0f) { lx = p[0]; lz = p[2]; still = 0; }
    else if ((still += g_ClockTimer) > 45 && nudge <= 0) {
        nudge = 30; side = -side; still = 0;
        lg("stuck: no headway for 0.75 s at %.0f %.0f (room %d) - stepping %s", p[0], p[2], bondRoom(), side > 0 ? "left" : "right");
    }
    if (nudge > 0) {
        f32 tx = x - p[0], tz = z - p[2], tl = sqrtf(tx * tx + tz * tz);
        if (tl > 0.01f) { tx /= tl; tz /= tl; }
        face(p[0] + (tx * 0.5f - side * tz * 0.866f) * 30.0f, p[1] + 50.0f, p[2] + (tz * 0.5f + side * tx * 0.866f) * 30.0f);
        g_PortGotoStickY = 70; nudge -= g_ClockTimer;
    }
}
/* walk: stick forward, facing the target; 1 = arrived, -1 = timed out */
static s32 walk(f32 x, f32 z, f32 r, s32 maxT)
{
    f32 p[3]; bondAuth(p);
    if ((p[0] - x) * (p[0] - x) + (p[2] - z) * (p[2] - z) < r * r) { g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0; return 1; }
    if (K.full && K.walkT <= maxT && K.walkT + g_ClockTimer > maxT) fullStuck(p, x, z);
    if ((K.walkT += g_ClockTimer) > maxT) { g_PortGotoActive = 0; g_PortGotoStickY = 0; return -1; }
    face(x, p[1] + 50.0f, z); g_CurrentPlayer->vv_verta = K.walkVerta;
    g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 70;
    if (K.full && !fullDoors(p, x, z)) fullNudge(p, x, z);   /* v0.3: the stock doors are back - open them with use/B like a player; step round guards */
    return 0;
}
/* walk a waypoint path (x, z authored); 1 = at the last point, -1 = timed out */
static s32 walkPath(const f32 (*wp)[2], s32 n, s32 maxT)
{
    while (K.wp < n) {
        s32 w = walk(wp[K.wp][0], wp[K.wp][1], K.wp == n - 1 ? 6.0f : 10.0f, maxT);
        if (w < 0) return -1;
        if (w == 0) return 0;
        K.wp++;
    }
    return 1;
}
static const f32 kHutOut[][2] = { { 1836, -762 + ARK_V02_DZ }, { 1938, -788 + ARK_V02_DZ }, { 1943, -850 + ARK_V02_DZ }, { 1979, -905 + ARK_V02_DZ }, { 1979, -1010 + ARK_V02_DZ } };   /* shared door -> R4 -> R1 -> hut door 2 -> runway */
static const f32 kHutIn[][2] = { { 1979, -1010 + ARK_V02_DZ }, { 1979, -905 + ARK_V02_DZ }, { 1943, -850 + ARK_V02_DZ }, { 1938, -788 + ARK_V02_DZ }, { 1836, -762 + ARK_V02_DZ }, { 1836, -654 + ARK_V02_DZ } };
static s32 s_hitHatch, s_hitBolt, s_hitOther, s_hitBoltPen;
/* the drawn spot of objects offered to Bond's shots, taken in the shot itself (render matrix and camera of the
 * same frame; outside it the matrix buffer is stale) */
static struct { ObjectRecord *o; f32 w[3]; } s_drawn[64]; static s32 s_nDrawn;
void portArkObjDrawn(ObjectRecord *o, Model *m)
{
    s32 i; coord3d r; f32 s;
    if (!K.enabled || !m || !m->render_pos) return;
    for (i = 0; i < s_nDrawn && s_drawn[i].o != o; i++) ;
    if (i == s_nDrawn) { if (s_nDrawn >= 64) return; s_nDrawn++; }
    s = SC(); r.x = m->render_pos->pos.m[3][0]; r.y = m->render_pos->pos.m[3][1]; r.z = m->render_pos->pos.m[3][2];
    mtx4TransformVecInPlace(currentPlayerGetViewToWorldMtxf(), &r);
    s_drawn[i].o = o; s_drawn[i].w[0] = r.x / s; s_drawn[i].w[1] = r.y / s; s_drawn[i].w[2] = r.z / s;
}
static s32 drawnAt(ObjectRecord *o, f32 *w) { for (s32 i = 0; i < s_nDrawn; i++) if (s_drawn[i].o == o) { w[0] = s_drawn[i].w[0]; w[1] = s_drawn[i].w[1]; w[2] = s_drawn[i].w[2]; return 1; } return 0; }
void portArkObjHit(ObjectRecord *obj, s32 pen)
{
    if (!K.enabled) return;
    if (obj == (ObjectRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD)) { s_hitHatch++; return; }
    for (s32 k = 0; k < 20; k++) if (obj == (ObjectRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 1 + 2 * k)) { s_hitBolt++; if (pen) s_hitBoltPen++; return; }
    s_hitOther++;
}
static s32 boltsCutNow(void);
static s32 boltCount(void)
{   /* the hatch's lock props: (PROP, LOCK_DOOR) pairs after the hatch door */
    s32 n = 0;
    while (n < 32) {
        ObjectRecord *o = (ObjectRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 1 + 2 * n), *l = (ObjectRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 2 + 2 * n);
        if (!o || !l || o->type != PROPDEF_PROP || l->type != PROPDEF_LOCK_DOOR) break;
        n++;
    }
    return n;
}
static void writeSummary(const char *why)
{
    char p[700]; FILE *f; s32 done[4] = { 0 };
    portArkRtState(NULL, done);
    snprintf(p, sizeof p, "%ssummary.json", K.dir);
    if (!(f = fopen(p, "w"))) return;
    fprintf(f, "{\n  \"result\": \"%s\",\n  \"why\": \"%s\",\n  \"issues\": %d,\n  \"jump\": %d, \"shaft_drop\": %d, \"runway_reached\": %d, \"gas_checks\": %d, \"gas_bad\": %d, \"door_both_sides\": %d, \"back_in\": %d, \"notrim\": %d,\n  \"probes\": %d, \"probes_bad\": %d,\n  \"bolts\": %d, \"shots\": %d, \"shots_blank\": %d,\n  \"doors_removed\": [%d, %d, %d, %d], \"door_spots\": %d, \"door_passes\": %d,\n",
            K.issues ? "FAIL" : "PASS", why, K.issues, done[1], done[2], done[3], K.gasChecks, K.gasBad, K.doorBothSides, K.backIn, portArkNoTrim(), K.nProbe, K.nProbeBad, K.nBolts, K.shotsOk, K.shotsBlank, portArkDoorsSkipped(0), portArkDoorsSkipped(1), portArkDoorsSkipped(2), portArkDoorsSkipped(3), K.dsShots, K.dsPass);
    { s32 tot[3], fr; portArkVisStats(NULL, tot, &fr, NULL, NULL);
      fprintf(f, "  \"iso_samples\": [%d, %d, %d], \"iso_leaks\": %d, \"iso_max_other\": [%d, %d, %d], \"vis_filter_frames\": %d, \"vis_dropped_total\": [%d, %d, %d],\n  \"issue_list\": [",
              ISO.samples[0], ISO.samples[1], ISO.samples[2], ISO.leaks, ISO.maxOther[0], ISO.maxOther[1], ISO.maxOther[2], fr, tot[0], tot[1], tot[2]); }
    for (s32 i = 0; i < K.issues && i < 40; i++) fprintf(f, "%s\n    \"%s\"", i ? "," : "", K.issueText[i]);
    fprintf(f, "]\n}\n"); fclose(f);
}
static void gm28Tests(void);
static void finish(const char *why)
{
    if (K.phase == P_DONE) return;
    g_PortGotoActive = 0; g_PortTrainFire = 0;
    if (K.full) { objLog("end"); }
    musSummary();
    if (K.finReal || K.finMode == 1) {   /* GM-19: the legacy v0.3.3 finale path - the 5.8 bomb event stays out of it */
        FacendBombInfo bi; facend_bomb_info(&bi);
        lg("bomb 5.8 (legacy path): armed %d active %d marker %d draws %d, gate %d, bomb case %d ammo %d", bi.armed, bi.active, bi.markerOn, bi.markerDraws, facend_bomb_place_gate(), bi.haveBomb, bi.ammo);
        if (bi.armed || bi.active || bi.markerOn || bi.markerDraws) issue("legacy finale: the 5.8 bomb event leaked in (armed %d active %d marker %d draws %d)", bi.armed, bi.active, bi.markerOn, bi.markerDraws);
    }
    {   /* GM-21: the dyn gfx / vtx pools (dyn.c) - this stage's peak, the highest peak of any stage, no overflow */
        extern void portDynPeak(s32 *gfxPeak, s32 *gfxCap, s32 *vtxPeak, s32 *vtxCap, s32 *allGfx, s32 *allVtx, s32 *overflows, s32 *nearFull, s32 *maxPct10);
        s32 gp = 0, gc = 0, vp = 0, vc = 0, ag = 0, av = 0, ov = 0, nf = 0, mp = 0;
        portDynPeak(&gp, &gc, &vp, &vc, &ag, &av, &ov, &nf, &mp);
        lg("dyn pools: stage peak gfx %d / %d bytes (%.1f%%), vtx %d / %d bytes (%.1f%%); all stages peak gfx %d vtx %d bytes, max share %.1f%%, overflow frames %d, near-full frames %d",
           gp, gc, gc > 0 ? gp * 100.0f / gc : 0.0f, vp, vc, vc > 0 ? vp * 100.0f / vc : 0.0f, ag, av, mp / 10.0f, ov, nf);
        if (ov) issue("dyn pools: %d frame(s) overflowed the gfx / vtx pool", ov);
        if (nf) issue("dyn pools: %d frame(s) above 87.5%% of the gfx / vtx pool", nf);
        if (mp > 500) issue("dyn pools: a stage used %.1f%% of a dyn pool, want < 50%% (headroom)", mp / 10.0f);
    }
    {   /* GM-28 #2 / #7: every spec - Alec's kills took 3-4 of his hits (never one), no door restarted again and again */
        extern void portArkAlecKillHits(s32 *kills, s32 *minHits, s32 *maxHits, s32 *oneShots);
        extern s32 portArkDoorRestartMax(void);
        s32 kn = 0, kmin = 0, kmax = 0, k1 = 0;
        portArkAlecKillHits(&kn, &kmin, &kmax, &k1);
        lg("GM-28: Alec's counted kills %d, hits per kill %d..%d, one-shot kills %d; most (re)starts of one door within 1 s %d", kn, kmin, kmax, k1, portArkDoorRestartMax());
        if (k1) issue("GM-28 #2: %d of Alec's kills took a single hit, want 3-4 like Bond's", k1);
        if (kn && kmax > 4) issue("GM-28 #2: an Alec kill took %d hits, want 3-4", kmax);
        if (portArkDoorRestartMax() > 2) issue("GM-28 #7: a door was (re)started %d times within 1 s (the stuck opening sound)", portArkDoorRestartMax());
    }
    gm28Tests();
    lg("done: %s - %d issue(s)", why, K.issues);
    writeSummary(why);
    printf("arkcheck: done issues=%d (%s)\n", K.issues, why);
    K.phase = P_DONE; K.quit = K.issues ? 2 : 0;
    if (K.facend || K.finReal || K.fin59 || K.finp1 || K.finp2 || K.arkai) {
        /* One result, then leave. A later stage chain or title relaunch
         * otherwise starts the whole bottling run a second time. */
        extern void portRenderThreadShutdown(void);
        extern void exit(int);
        fflush(stdout);
        portRenderThreadShutdown();
        exit(K.quit);
    }
}
/* v0.3: the part's stock start loadout was credited on arrival (portArkArrived bit lv; items in the inventory) */
extern s32 portArkArrived(void);
extern s32 objectiveGetCount(void);
static void arrivalCheck(s32 lv)
{
    s32 n = 0, miss = 0;
    if (!K.full) return;
    if (!(portArkArrived() & (1 << lv))) { issue("arrival: the %s start loadout was not credited", lv == 2 ? "Facility" : "Runway"); return; }
    for (s32 i = 0; i < ARKS3_NARRIVE; i++) if (kArks3Arrive[i].lv == lv && kArks3Arrive[i].kind == 1) { n++; if (!bondinvItemAvailable((ITEM_IDS)kArks3Arrive[i].a)) { miss++; issue("arrival: %s item %d not in the inventory", lv == 2 ? "Facility" : "Runway", kArks3Arrive[i].a); } }
    lg("arrival: %s start loadout credited, %d item(s) checked, %d missing", lv == 2 ? "Facility" : "Runway", n, miss);
    { objLog(lv == 2 ? "Facility arrival" : "Runway arrival"); }
    if (lv == 2) {   /* Dam's bungee objective (index 3) counts once Bond is down on the ledge - the chained stock end */
        extern OBJECTIVESTATUS get_status_of_objective(s32 objectiveNum);
        if (get_status_of_objective(3) != OBJECTIVESTATUS_COMPLETE) issue("objectives: Dam bungee (3) not complete on arrival in the Facility");
    }
}
/* v0.3 full: the objective list as the watch shows it (status 0 open, 1 complete, 2 failed) */
static s32 objLog(const char *when)
{
    extern OBJECTIVESTATUS get_status_of_objective(s32 objectiveNum);
    extern u8 *get_text_for_objective(int objectiveIndex);
    s32 n = objectiveGetCount(), done = 0;
    for (s32 i = 0; i < n; i++) {
        s32 st = (s32)get_status_of_objective(i); u8 *t = get_text_for_objective(i); char b[64]; s32 k = 0;
        for (; t && t[k] && t[k] != '\n' && k < 63; k++) b[k] = (char)t[k];
        b[k] = 0; done += st == OBJECTIVESTATUS_COMPLETE;
        lg("objectives (%s): %2d %s  %s", when, i, st == OBJECTIVESTATUS_COMPLETE ? "done" : st == OBJECTIVESTATUS_FAILED ? "FAIL" : "open", b);
    }
    return done;
}
static void next(s32 ph) { if (K.full) { extern s32 g_PortTrainUse; g_PortTrainUse = 0; } g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0; K.phase = ph; K.t = 0; K.sub = 0; K.walkT = 0; K.midShot = 0; K.wp = 0; }
/* v0.1.1 former door spots: the widest removed doors of a layer (gates / blast doors first); Bond is put on one side,
 * the doorway is shot, then he walks straight through to the other side (no prop, no invisible collision) */
static s32 doorLayerPd(s32 pd) { return arkPdLayer(pd); }
static void doorSpotsBegin(s32 layer, s32 want)
{
    f32 w[3] = { -1, -1, -1 }; K.dsN = 0; K.dsK = 0; K.dsSub = 0; K.dsT = 0;
    for (s32 i = 0, pd; (pd = portArkDoorPd(i)) >= 0; i++) {
        DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(pd); BoundPadRecord *bp; f32 ww;
        if (!d) continue;
        bp = &g_CurrentSetup.boundpads[d->pad];
        if (doorLayerPd(pd) != layer) continue;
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
        static const f32 kOff[4] = { 70, 150, 260, 400 };   /* the Dam gates are wide and deep */
        for (s32 ax = 0; ax < 2 && !ok; ax++)   /* the pad's look, then across it (some Dam gates' look lies in the door plane) */
        for (s32 o = 0; o < 4 && !ok; o++)
            for (s32 side = 1; side >= -1 && !ok; side -= 2) {
                f32 fa_, fb_, ux = ax ? lz : lx, uz = ax ? -lx : lz;
                K.dsA[0] = x - side * ux * kOff[o]; K.dsA[2] = z - side * uz * kOff[o]; K.dsB[0] = x + side * ux * kOff[o]; K.dsB[2] = z + side * uz * kOff[o];
                ok = placeAt(K.dsB[0], y + 40 + kOff[o], K.dsB[2], &fb_) && placeAt(K.dsA[0], y + 40 + kOff[o], K.dsA[2], &fa_);
            }
        if (!ok) {   /* floor on one side only = a gate at the playable edge (stock: it never opens onto anything) */
            s32 one = 0; f32 f_;
            for (s32 ax = 0; ax < 2 && !one; ax++) for (s32 o = 0; o < 4 && !one; o++) for (s32 side = 1; side >= -1 && !one; side -= 2)
                one = placeAt(x + side * (ax ? lz : lx) * kOff[o], y + 40 + kOff[o], z + side * (ax ? -lx : lz) * kOff[o], &f_);
            if (one) { lg("KNOWN: %s door spot %d (propdef %d at %.0f %.0f %.0f): floor on one side only (edge gate) - not walkable through, as stock", layerName, K.dsK, K.dsPick[K.dsK], x, y, z); K.dsK++; return 0; }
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
extern s32 portArkStartTools(s32 *items, s32 max);
extern s32 portArkMusicPhase(void);
static void fullStart(void)
{   /* v0.3 full setup: the stock guards of all three parts, 13 objectives, the walkthrough's plate tool in the loadout;
     * Bond invincible for the route harness only (the guards fight back) */
    s32 n = 0, want = ARKS3_NGUARD_D + ARKS3_NGUARD_F + ARKS3_NGUARD_R, it[8], ni = portArkStartTools(it, 8);
    for (PropDefHeaderRecord *h = g_CurrentSetup.propDefs; h && h->type != PROPDEF_END && n < 5000; h = (PropDefHeaderRecord *)((u32 *)h + sizepropdef(h))) if (h->type == PROPDEF_GUARD) n++;
    lg("start: full setup, %d guard records (want %d: Dam %d, Facility %d, Runway %d), %d objectives, plate tool item(s) %d: %d %d",
       n, want, ARKS3_NGUARD_D, ARKS3_NGUARD_F, ARKS3_NGUARD_R, objectiveGetCount(), ni, ni > 0 ? it[0] : -1, ni > 1 ? it[1] : -1);
    if (n != want) issue("%d guard records in the full setup, %d expected", n, want);
    if (objectiveGetCount() != ARKS3_NOBJ) issue("%d objectives registered, %d expected", objectiveGetCount(), ARKS3_NOBJ);
    if (ni < 1) issue("full setup: no plate tool records");
    for (s32 i = 0; i < ni; i++) if (!bondinvItemAvailable((ITEM_IDS)it[i])) issue("full setup: plate tool item %d not in Bond's start inventory", it[i]);
    {   /* the doors round the shared door (Facility exit = Runway hut door): where they stand */
        f32 sc = SC();
        for (s32 i = 0; i < ARK_NPDX; i++) {
            DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(i);
            if (!d || d->type != PROPDEF_DOOR || !propOk(d->prop, d)) continue;
            f32 dx = d->prop->pos.f[0] / sc - kHutOut[0][0], dz = d->prop->pos.f[2] / sc - kHutOut[0][1];
            if (dx * dx + dz * dz < 150.0f * 150.0f)
                lg("start: door propdef %d (layer %d) at %.0f %.0f room %d, %.0f from the shared door, open %.2f/%.2f, state %d, keyflags %02x",
                   i, arkPdLayer(i), d->prop->pos.f[0] / sc, d->prop->pos.f[2] / sc, d->prop->stan ? (s32)d->prop->stan->room : -1,
                   sqrtf(dx * dx + dz * dz), d->openPosition, d->maxFrac, d->openstate, d->keyflags);
        }
    }
    extern s32 portArkSpawnGashall(void);
    if (!portArkSpawnGashall()) {   /* the stock AI's music slot 0 in the Dam part (Dam's bungee cinema is not in the level): must change nothing
                                    * (a gas-hall spawn starts in the Facility part: slot 0 is Facility X there, as it must be) */
        extern void musicPlaySlot(s32 slot, s32 min, s32 sec); extern s32 portArkMusicStockX(void);
        musicPlaySlot(0, 255, 255);
        if (portArkMusicStockX() || portArkMusicPhase() != 0) issue("music: stock slot 0 in the Dam changed the music (stockX %d, phase %d)", portArkMusicStockX(), portArkMusicPhase());
        else lg("music: stock slot 0 in the Dam ignored (as it must: no Dam X)");
    }
    g_PlayerInvincible = 1; K.full = 1;
}
static void doorsNear(const char *what, f32 r)
{   /* v0.3 full: the door props near Bond (state, lock, position) for a failed door walk */
    f32 p[3], sc = SC(); s32 n = 0; bondAuth(p);
    for (s32 i = 0; i < ARK_NPDX; i++) {
        DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(i);
        if (!d || d->type != PROPDEF_DOOR || !propOk(d->prop, d)) continue;
        f32 dx = d->prop->pos.f[0] / sc - p[0], dz = d->prop->pos.f[2] / sc - p[2];
        if (dx * dx + dz * dz > r * r) continue;
        n++;
        lg("%s: door propdef %d (layer %d) at %.0f %.0f %.0f dist %.0f: open %.2f/%.2f state %d keyflags %02x (Bond has them: %d) flags %08x",
           what, i, arkPdLayer(i), d->prop->pos.f[0] / sc, d->prop->pos.f[1] / sc, d->prop->pos.f[2] / sc, sqrtf(dx * dx + dz * dz),
           d->openPosition, d->frac, d->openstate, d->keyflags, (s32)bondinvCheckHasKeyFlags(d->keyflags), d->flags);
    }
    if (!n) lg("%s: no door prop within %.0f", what, r);
    n = 0;
    for (s32 i = 0; i < ARK_NPDX; i++) {   /* the other objects there (a crate / prop in the way?) */
        ObjectRecord *o = (ObjectRecord *)setupGetPtrToCommandByIndex(i);
        if (!o) continue;
        switch (o->type) {   /* object records only (the others have no prop field) */
        case PROPDEF_PROP: case PROPDEF_KEY: case PROPDEF_ALARM: case PROPDEF_CCTV: case PROPDEF_MAGAZINE: case PROPDEF_COLLECTABLE:
        case PROPDEF_MONITOR: case PROPDEF_MULTI_MONITOR: case PROPDEF_RACK: case PROPDEF_AUTOGUN: case PROPDEF_DEBRIS: case PROPDEF_SWITCH:
        case PROPDEF_AMMO: case PROPDEF_ARMOUR: case PROPDEF_GAS_RELEASING: case PROPDEF_VEHICHLE: case PROPDEF_AIRCRAFT: case PROPDEF_GLASS:
        case PROPDEF_SAFE: case PROPDEF_TANK: case PROPDEF_TINTED_GLASS: break;
        default: continue;
        }
        if (!propOk(o->prop, o)) continue;
        f32 dx = o->prop->pos.f[0] / sc - p[0], dz = o->prop->pos.f[2] / sc - p[2];
        if (dx * dx + dz * dz > r * r * 0.25f) continue;
        n++;
        lg("%s: object propdef %d (layer %d) type %d model %d at %.0f %.0f %.0f dist %.0f flags %08x", what, i, arkPdLayer(i), o->type, o->obj,
           o->prop->pos.f[0] / sc, o->prop->pos.f[1] / sc, o->prop->pos.f[2] / sc, sqrtf(dx * dx + dz * dz), o->flags);
    }
    lg("%s: Bond at %.0f %.0f %.0f room %d, %d object(s) within %.0f", what, p[0], p[1], p[2], bondRoom(), n, r * 0.5f);
}
static void doorPropsCheck(void)
{   /* walkthrough: no door prop may be spawned except the laser plate's hatch and the shared door;
     * v0.3 full: every stock door record that is not dropped (flags2 difficulty bits) must have its prop */
    s32 n = 0, alive = 0, miss = 0;
    for (s32 i = 0; i < ARK_NPDX; i++) {
        DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(i);
        if (!d || d->type != PROPDEF_DOOR) continue;
        n++;
        if (portArkFull()) {
            if (d->prop) alive++;
            else if (i == 975) lg("door propdef 975 (Runway door 124, bound pad 240 q20284a1): not spawned - known: its floor (Runway tile 425) is cut for the hatch block, getposstan finds no tile");
            else if (!(d->flags2 & 0xf0)) { miss++; issue("door propdef %d (layer %d) not spawned", i, arkPdLayer(i)); }
        } else if (d->prop && i != ARKS_HATCH_PD && i != kArksExitDoors[0] && i != kArksExitDoors[1]) { alive++; issue("door propdef %d still spawned", i); }
    }
    portArkDoorsLog();
    if (portArkFull()) lg("doors: %d door records, %d spawned, %d dropped by design or cut (975), %d missing, hatch %s", n, alive, n - alive - miss, miss,
                          ((DoorRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD))->prop ? "kept" : "MISSING");
    else lg("doors: %d door records, %d removed (Dam %d, Facility %d, Runway %d), %d still spawned, hatch %s", n, portArkDoorsSkipped(0), portArkDoorsSkipped(1), portArkDoorsSkipped(2), portArkDoorsSkipped(3), alive,
       ((DoorRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD))->prop ? "kept" : "MISSING");
    if (!((DoorRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD))->prop) issue("laser plate hatch missing");
}

static void filmTick(s32 every)
{
    char nm[24];
    static s32 gap;   /* v0.3: after each shot the film yields one tick, so a named shot waiting for the slot gets it
                       * (with guards on, a shot can outlast the 4-tick cadence and the film starved the vent shots) */
    static u32 frame, lastFrame;
    frame++;
    if (shotBusy()) { gap = 1; return; }
    if (gap) { gap = 0; return; }
    if (!K.film || every < 1) return;
    if (K.phase == P_DROP) {   /* v0.3: the film ends 20 ticks after the landing - the vent shots own the slot then */
        static s32 landAt; s32 L_, d_[4] = { 0 };
        portArkRtState(&L_, d_);
        if (!d_[2]) landAt = 0; else if (!landAt) landAt = K.total;
        if (K.sub >= 1 || (landAt && K.total - landAt > 20)) return;
    }
    if (K.total - K.filmAt < every) return;
    /* v0.2.12b: never on two frames in a row - on a loaded box (4 ticks per frame) a film shot every frame kept
     * shotBusy() true for good and the phases that wait for a free shot slot (P_DROP after the landing) hung */
    if (frame - lastFrame < 2) return;
    lastFrame = frame;
    snprintf(nm, sizeof nm, "film_%03d", K.filmN++);
    shot(nm); K.filmAt = K.total;
}


/* Shared film-scene walker (007 P_BACK subs 10-12, and --ark-scene-test).
 * K.sub: 10 plant + to cart, 11 scripted beats + shots, 12 detonate/fuse/door_open.
 * Returns 1 when door_open is reached and the last shot is free. */
static s32 filmSceneTick(void)
{
    extern void portArkSceneTestPlantMines(s32 n);
    extern void portArkSceneTestDetonate(void);
    extern void portArkSceneTestHitFuse(void);
    if (portArkSceneFailed()) {
        issue("film scene failed: %s", portArkSceneLastFail());
        return -1;
    }
    switch (K.sub) {
    case 10:
        if (!placeAt(2061.4f, ((f32)ARK_DY) + 40.0f, -1032.8f, NULL))
            placeAt(1920.0f, ((f32)ARK_DY) + 40.0f, -1220.0f, NULL);
        portArkSceneTestPlantMines(4);
        if (!portArkSceneHasEvent("mines_done")) {
            /* one tick for the scene driver to log mines_done */
            if (K.t > 2 * TPS) issue("film scene: mines_done not logged after planting 4 remotes");
            return 0;
        }
        lg("film scene: 4 remote mines planted (pads/tanks)");
        {
            f32 px, py, pz, lx, ly, lz;
            portArkSceneGetPeek(&px, &py, &pz);
            if (!placeAt(px, py, pz, NULL))
                issue("film scene: no floor at the peek/cover");
            portArkSceneGetLook(ARKSC_LOOK_GROUP, &lx, &ly, &lz);
            face(lx, ly, lz);
        }
        K.sub = 11; K.t = 0; K.sceneShot = 0; K.sceneHold = 0; return 0;
    case 11:
        if (shotBusy()) return 0;
        {
            f32 lx, ly, lz;
            portArkSceneGetLook(ARKSC_LOOK_GROUP, &lx, &ly, &lz);
            face(lx, ly, lz);
        }
        if (K.sceneHold > 0) { K.sceneHold -= 1; return 0; }
        if (portArkSceneHasEvent("alec_caught") && K.sceneShot == 0) { shot("scene_cover"); K.sceneShot = 1; return 0; }
        if (portArkSceneHasEvent("guard_shot") && K.sceneShot == 1) { shot("scene_guard_shot"); K.sceneShot = 2; return 0; }
        if (portArkSceneHasEvent("ourumov_kills_guard") && K.sceneShot == 2) { shot("scene_ourumov_kills"); K.sceneShot = 3; K.sceneHold = 10; return 0; }
        if (portArkSceneHasEvent("countdown_n") && K.sceneShot == 3) { K.sceneHold = 70; K.sceneShot = 30; return 0; }
        if (K.sceneShot == 30 && K.sceneHold <= 0) { shot("scene_countdown"); K.sceneShot = 4; return 0; }
        if (portArkSceneHasEvent("alec_shot") && K.sceneShot >= 4 && K.sceneShot != 30) { K.sub = 12; K.t = 0; K.sceneHold = 0; return 0; }
        if (K.t > 20 * TPS) { issue("film scene: did not reach alec_shot in 20 s (events 0x path, shot %d)", K.sceneShot); return -1; }
        return 0;
    case 12:
        if (shotBusy()) return 0;
        if (!portArkSceneHasEvent("mine_detonated")) { portArkSceneTestDetonate(); return 0; }
        if (portArkSceneHasEvent("guards_look_around") && !portArkSceneHasEvent("fuse_hit")) {
            f32 lx, ly, lz;
            portArkSceneGetLook(ARKSC_LOOK_GROUP, &lx, &ly, &lz);
            face(lx, ly, lz);
            /* Rack sits in the group look; keep that frame for before / fall / after. */
            if (K.sceneShot < 5) { shot("scene_barrels_before"); K.sceneShot = 5; K.sceneHold = 6; return 0; }
            if (K.sceneHold > 0) { K.sceneHold -= 1; return 0; }
            portArkSceneTestHitFuse();
            return 0;
        }
        if (portArkSceneHasEvent("fuse_hit") && !portArkSceneHasEvent("door_open")) {
            f32 lx, ly, lz, u = portArkSceneBarrelU();
            portArkSceneGetLook(ARKSC_LOOK_GROUP, &lx, &ly, &lz);
            face(lx, ly, lz);
            if (u >= 0.35f && u <= 0.80f && K.sceneShot < 6) {
                shot("scene_barrels_fall"); K.sceneShot = 6; return 0;
            }
            return 0;
        }
        if (portArkSceneHasEvent("door_open")) {
            f32 lx, ly, lz;
            portArkSceneGetLook(ARKSC_LOOK_GROUP, &lx, &ly, &lz);
            face(lx, ly, lz);
            if (K.sceneShot < 7) {
                if (K.sceneHold == 0) { K.sceneHold = 8; return 0; }
                K.sceneHold -= 1;
                if (K.sceneHold > 0) return 0;
                shot("scene_barrels_after"); K.sceneShot = 7; return 0;
            }
            lg("film scene: door_open reached");
            return 1;
        }
        if (K.t > 25 * TPS) { issue("film scene: did not reach door_open after detonation"); return -1; }
        return 0;
    default:
        K.sub = 10; K.t = 0; return 0;
    }
}

/* ---------------------------------------------------------------- v0.3.1 restart test (GE_ARK_RESTARTS=n)
 * Rudi: v0.3 crashed when Arkhangelsk was started a second time in the same session (restart after Abort / back to
 * Mission Select). Leg 1 is the normal start; each leg checks the level against leg 1 (pad / Bond start / room count /
 * bolts / plate), walks and fires for a few seconds, then aborts to the title exactly like the watch's Abort, and
 * front.c (portArkCheckNextLeg) starts Arkhangelsk again from its Mission Select entry, difficulty cycling d0..d3. */
#include "game/front.h"
extern void bossRunTitleStage(void);
extern void set_missionstate(s32 state);
extern s32 lvlGetCurrentStageToLoad(void);
extern s32 portArkHatchIsOpen(void);
static s32 rstRoomCount(void) { s32 n = 0; for (s32 r = 1; r < 400; r++) if (portArkPart(r)) n++; return n; }
static void rstLegStart(void)
{
    f32 b[3], s = SC(); PadRecord *pd = &g_CurrentSetup.pads[330]; s32 rooms = rstRoomCount(), bolts = boltCount();
    f32 pp[3] = { pd->pos.x / s, pd->pos.y / s, pd->pos.z / s };
    bondAuth(b);
    lg("restart test: leg %d of %d live, difficulty %d, full %d, Bond %.1f %.1f %.1f room %d, pad 330 %.1f %.1f %.1f, rooms %d, bolts %d, plate open %d, piton %d, objectives %d",
       K.rstLeg + 1, K.rstN + 1, (s32) lvlGetSelectedDifficulty(), portArkFull(), b[0], b[1], b[2], bondRoom(), pp[0], pp[1], pp[2], rooms, bolts, portArkHatchIsOpen(), bondinvItemAvailable(ITEM_PITONGUN), objectiveGetCount());
    if (K.rstLeg == 0) { memcpy(K.rstPad, pp, sizeof pp); memcpy(K.rstBond, b, sizeof b); K.rstRooms = rooms; K.rstBolts = bolts; }
    else {
        for (s32 k = 0; k < 3; k++) {
            if (fabsf(pp[k] - K.rstPad[k]) > 0.5f) issue("restart leg %d: pad 330 moved (axis %d: %.1f, leg 1 %.1f)", K.rstLeg + 1, k, pp[k], K.rstPad[k]);
            if (fabsf(b[k] - K.rstBond[k]) > 2.0f) issue("restart leg %d: Bond start differs (axis %d: %.1f, leg 1 %.1f)", K.rstLeg + 1, k, b[k], K.rstBond[k]);
        }
        if (rooms != K.rstRooms) issue("restart leg %d: %d rooms (leg 1 %d)", K.rstLeg + 1, rooms, K.rstRooms);
        if (bolts != K.rstBolts) issue("restart leg %d: %d bolts (leg 1 %d)", K.rstLeg + 1, bolts, K.rstBolts);
        if (portArkHatchIsOpen()) issue("restart leg %d: plate already open", K.rstLeg + 1);
    }
    if (!bondinvItemAvailable(ITEM_PITONGUN) && !portArkFull()) issue("restart leg %d: no Piton Gun", K.rstLeg + 1);
}
/* v0.3.1 GE_ARK_GUNSHOTS=1: the Piton Gun in the hand - standing (level / down / up), walking, walking while
 * firing, standing while firing (beam from the upper barrel). Bond's own start, his own loadout. */
extern const char *portModelVariant(const char *base);
static void gunShowTick(void)
{
    static const struct { s32 t; f32 verta; s32 walk, fire; const char *name; } S[] = {
        { 60, 0.0f, 0, 0, "gun_idle_level" }, { 110, -35.0f, 0, 0, "gun_idle_down" }, { 160, 25.0f, 0, 0, "gun_idle_up" },
        { 230, -5.0f, 1, 0, "gun_walk" }, { 300, -5.0f, 1, 1, "gun_walk_fire" }, { 370, -20.0f, 0, 1, "gun_fire_stand" },
        { 420, -20.0f, 0, 1, "gun_fire_stand_b" } };
    s32 n = (s32)(sizeof S / sizeof S[0]), i = K.gsStep;
    if (K.t < 6 && getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_PITONGUN) currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_PITONGUN);
    if (i >= n) { g_PortGotoActive = 0; g_PortTrainFire = 0; if (!shotBusy()) finish("gun shots complete"); return; }
    g_CurrentPlayer->vv_verta = S[i].verta; g_CurrentPlayer->speedverta = 0.0f;
    g_PortGotoActive = S[i].walk; g_PortGotoStickX = 0; g_PortGotoStickY = S[i].walk ? 60 : 0;
    g_PortTrainFire = S[i].fire;
    if (K.t >= S[i].t && !shotBusy()) {
        lg("gun shots: %s (weapon %d, glove variant %s, verta %.0f, walk %d, fire %d)", S[i].name, getCurrentPlayerWeaponId(GUNRIGHT),
           portModelVariant("pitongun") ? portModelVariant("pitongun") : "std", S[i].verta, S[i].walk, S[i].fire);
        if (getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_PITONGUN) issue("gun shots: weapon %d in hand, not the Piton Gun", getCurrentPlayerWeaponId(GUNRIGHT));
        shot(S[i].name); K.gsStep++;
    }
}
/* v0.3.1 GE_ARK_WEAPONSWITCH=1 (GE_ARK_ALLGUNS=1: + the All Weapons cheat): cycle the right hand through every carried
 * weapon 3 times - Piton Gun first, then each, back to the Piton Gun and the fist - and check that every hand model
 * has geometry (vertex count of the loaded header > 0) and no model failed to convert. Found: after the Piton Gun
 * the next weapon loaded with 0 verts (port_models header restore keyed by address only). */
static s32 nodeVerts(const ModelNode *n, s32 depth)
{
    s32 v = 0;
    for (; n != NULL && depth < 64; n = n->Next) {
        u16 op = n->Opcode & 0xff;
        if (n->Data != NULL && (op == MODELNODE_OPCODE_DL || op == MODELNODE_OPCODE_DLPRIMARY)) v += n->Data->DisplayList.numVertices;
        if (n->Data != NULL && op == MODELNODE_OPCODE_DLCOLLISION) v += n->Data->DisplayListCollisions.numVertices;
        if (n->Child) v += nodeVerts(n->Child, depth + 1);
    }
    return v;
}
static void wswTick(void)
{
    extern s32 portModelConvFailCount(void);
    extern char *gunGetFilename(ITEM_IDS item);
    if (K.sub == 0) {
        s32 id;
        if (getenv("GE_ARK_ALLGUNS")) { bondinvSetAllGunsFlag(1); lg("weapon switch: All Weapons cheat on"); }
        K.wsN = 0; K.wsList[K.wsN++] = ITEM_PITONGUN;
        for (id = ITEM_FIST; id < ITEM_PITONGUN && K.wsN < 62; id++) if (id == ITEM_FIST || bondinvItemAvailable(id)) K.wsList[K.wsN++] = id;
        K.wsList[K.wsN++] = ITEM_PITONGUN; K.wsList[K.wsN++] = ITEM_FIST;
        { char b[400]; s32 o = 0, i; for (i = 0; i < K.wsN && o < 380; i++) o += snprintf(b + o, sizeof b - o, "%d ", K.wsList[i]);
          lg("weapon switch: %d steps per round: %s", K.wsN, b); }
        K.wsFail0 = portModelConvFailCount(); K.wsRound = 0; K.wsIdx = 0; K.wsChecked = 0; K.sub = 1; K.t = 0; return;
    }
    if (K.wsRound >= 3) {
        s32 f = portModelConvFailCount() - K.wsFail0;
        if (f) issue("weapon switch: %d model conversion failure(s)", f);
        lg("weapon switch: %d hand models checked, %d conversion failures", K.wsChecked, f);
        finish("weapon switch complete"); return;
    }
    {
        s32 want = K.wsList[K.wsIdx], have = getCurrentPlayerWeaponId(GUNRIGHT);
        if (K.sub == 1) { currentPlayerEquipWeaponWrapper(GUNRIGHT, want); K.sub = 2; K.t = 0; K.t2 = -1; return; }
        /* the hand model is loaded on demand: wait until gun.c has loaded THIS item's model (hand_item = loaded item,
         * field_2A44 = -1 / pending none, hand_invisible >= 0 once loaded) and let it settle 10 ticks */
        if (have == want && g_CurrentPlayer->hand_item[GUNRIGHT] == want && g_CurrentPlayer->field_2A44[GUNRIGHT] == -1 && g_CurrentPlayer->hand_invisible[GUNRIGHT] >= 0) {
            if (K.t2 < 0) K.t2 = K.t;
            if (K.t - K.t2 < 10) return;
        } else if (K.t < 150) { K.t2 = -1; if (K.t >= 60 && K.t < 64) currentPlayerEquipWeaponWrapper(GUNRIGHT, want); return; }
        if (have != want || g_CurrentPlayer->hand_item[GUNRIGHT] != want || g_CurrentPlayer->field_2A44[GUNRIGHT] != -1)
            issue("weapon switch: round %d step %d: item %d not in hand after 2.5 s (have %d, hand_item %d, pending %d)", K.wsRound + 1, K.wsIdx, want, have, g_CurrentPlayer->hand_item[GUNRIGHT], g_CurrentPlayer->field_2A44[GUNRIGHT]);
        else {
            s32 v = g_CurrentPlayer->copy_of_body_obj_header[GUNRIGHT].RootNode ? nodeVerts(g_CurrentPlayer->copy_of_body_obj_header[GUNRIGHT].RootNode, 0) : 0;
            const char *fn = gunGetFilename(want);
            if (fn != NULL) {
                K.wsChecked++;
                if (v <= 0) issue("weapon switch: round %d: item %d (%s) hand model has %d vertices", K.wsRound + 1, want, fn, v);
                else lg("weapon switch: item %d (%s) %d verts", want, fn, v);
            }
        }
        K.sub = 1; K.t = 0; K.t2 = -1;
        if (++K.wsIdx >= K.wsN) { K.wsIdx = 0; K.wsRound++; lg("weapon switch: round %d done, conversion failures so far %d", K.wsRound, portModelConvFailCount() - K.wsFail0); }
    }
}
static s32 rstTick(void)
{
    if (K.t < 200) { g_PortGotoActive = 1; g_PortGotoStickX = 20; g_PortGotoStickY = 50; g_PortTrainFire = (K.t / 20) & 1; return 0; }
    g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0; g_PortTrainFire = 0;
    if (K.t < 260) return 0;
    if (K.rstLeg >= K.rstN) { finish("restart test complete"); return 0; }
    lg("restart test: leg %d done, abort to the title (as the watch's Abort)", K.rstLeg + 1);
    set_missionstate(0); musAbortCheck();
    bossRunTitleStage();
    mission_failed_or_aborted = TRUE;
    K.rstLeg++; K.rstCalls = 0;
    return 1;
}
/* front.c frontend tick: start the next leg from the Arkhangelsk Mission Select entry once the title runs */
s32 portArkCheckNextLeg(s32 *diff)
{
    if (!K.enabled || K.phase != P_RSTWAIT || lvlGetCurrentStageToLoad() != LEVELID_TITLE) return 0;
    if (K.demoFirst && !K.demoDone) {   /* v0.3.1.2: wait until the attract demo has played and faded back */
        extern s32 g_portDemoExits;
        if (!g_portDemoExits) return 0;
        K.demoDone = 1; K.rstCalls = 0; lg("demo first: demo ended, back at the title; idling %d ticks", K.titleIdle);
    }
    if (++K.rstCalls < (K.demoFirst && K.rstLeg == 0 ? K.titleIdle : 120)) return 0;
    *diff = (K.fin59 || K.finp1 || K.finp2) ? 3 : (K.rstDiff0 + K.rstLeg) & 3;   /* fin59: 007 on every leg */
    lg("restart test: leg %d: starting Arkhangelsk again (difficulty %d)", K.rstLeg + 1, *diff);
    next(P_WAIT);
    return 1;
}

/* v0.3.1.3 GE_ARK_ALEC=1 (+GE_ARK_ALECSTOCK=1 = boost off): Alec's fight measured. Bond (invincible, not firing) is put
 * beside Alec, the stock talk runs (~30 s), alarm, Ourumov + 5 soldiers, Alec's fight until the capture. Logged: his
 * rounds, hits, kills, head hits, reaction (soldier spawn -> first round, attack start -> first round, kill -> next round)
 * and the story beats (fight list 0x428 -> capture flags2 bit 1 -> list 0x429, Alec alive, stock speedrating back). */
typedef struct { s32 on, shots, hits, kills, head, straight, retargets, early, bondRay, ouruHits, otherShots;
    s32 spawnT, firstShotT, nAtt, attLat, nKillLat, killLat, t, stockSpeed, stockAcc, fightT, endT;
    s32 valid, validHits, rail, blockedWall, blockedDoor, blockedThick, blockedFriend;
    s32 spared, escortShots, squadKills, topups, topupInView, topupFail; } ArkAlecStatsV;
extern const ArkAlecStatsV *portArkAlecStats(void);
extern s32 portArkAlecChr(void);
extern ChrRecord *chrFindByLiteralId(s32 index);
extern s32 chrIsDead(ChrRecord *chr);
extern AIRecord *ailistFindById(s32 ID);
static s32 alecList(ChrRecord *a) { for (s32 id = 0x427; id <= 0x42a; id++) if (a->ailist == ailistFindById(id)) return id; return 0; }
static s32 facAlive(void) { extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots; s32 n = 0;
    for (s32 i = 0; i < g_NumChrSlots; i++) { ChrRecord *c = &g_ChrSlots[i]; if (c->model && c->prop && c->chrnum >= ARKS3_CHR_F && c->chrnum < ARKS3_CHR_R && !chrIsDead(c)) n++; } return n; }
/* soldiers around Alec at the arrest: alive Facility chrs (not Alec / Ourumov) within r of him; squad = of those, Ourumov's
 * arrest squad (Facility ai_41 spawns chrs 0x44..0x49 with him) */
#define ALEC_ARREST_R   400.0f   /* same floor (|dy| < 60): the walkway guards above are not around him */
#define ALEC_ARREST_MIN 5      /* stock: armed soldiers alive within 400 of Alec (same floor) 2 s after the arrest - measured 21.11.
                                * on 007: 5, 5, 6, 6 (stock Alec kills 0..1 squad members), minimum 5; see ark/alec/PROGRESS.md */
static s32 alecNear(ChrRecord *a, s32 *squad) { extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots; s32 n = 0, q = 0; f32 sc = SC(), r = ALEC_ARREST_R * sc;
    for (s32 i = 0; i < g_NumChrSlots; i++) { ChrRecord *c = &g_ChrSlots[i]; f32 dx, dz;
        if (!c->model || !c->prop || c == a || chrIsDead(c) || c->chrnum < ARKS3_CHR_F || c->chrnum >= ARKS3_CHR_R || c->chrnum == ARKS3_CHR_F + 0x4e) continue;
        dx = c->prop->pos.f[0] - a->prop->pos.f[0]; dz = c->prop->pos.f[2] - a->prop->pos.f[2];
        if (dx * dx + dz * dz < r * r && fabsf(c->prop->pos.f[1] - a->prop->pos.f[1]) < 60.0f * sc && (chrGetEquippedWeaponProp(c, 0) || chrGetEquippedWeaponProp(c, 1))) { n++; if (c->chrnum >= ARKS3_CHR_F + 0x44 && c->chrnum <= ARKS3_CHR_F + 0x49) q++;
            if (getenv("GE_ARK_ALECDBG")) {
                lg("alec: near chr 0x%x dist %.0f dy %.0f act %d flags %08x armed %d room %d", c->chrnum, sqrtf(dx * dx + dz * dz) / sc, (c->prop->pos.f[1] - a->prop->pos.f[1]) / sc, c->actiontype, (u32)c->chrflags,
                   chrGetEquippedWeaponProp(c, 0) || chrGetEquippedWeaponProp(c, 1), c->prop->stan ? (s32)c->prop->stan->room : -1); } } }
    for (s32 id = ARKS3_CHR_F + 0x44; id <= ARKS3_CHR_F + 0x49; id++) { ChrRecord *c = chrFindByLiteralId(id);
        if (!c || !c->model || !c->prop) { lg("alec: squad 0x%x: not there", id); continue; }
        lg("alec: squad 0x%x: dead %d act %d dist %.0f dy %.0f armed %d dmg %.1f/%.1f", id, chrIsDead(c), c->actiontype,
           sqrtf((c->prop->pos.f[0] - a->prop->pos.f[0]) * (c->prop->pos.f[0] - a->prop->pos.f[0]) + (c->prop->pos.f[2] - a->prop->pos.f[2]) * (c->prop->pos.f[2] - a->prop->pos.f[2])) / sc,
           (c->prop->pos.f[1] - a->prop->pos.f[1]) / sc, chrGetEquippedWeaponProp(c, 0) || chrGetEquippedWeaponProp(c, 1), c->damage, c->maxdamage); }
    if (squad) *squad = q; return n; }
static void alecTick(void)
{
    static s32 placedAt, alive0, lastList, sawFight, sawCapture, fightEndT, logT, nearArr = -1, squadArr = -1;
    ChrRecord *a = chrFindByLiteralId(portArkAlecChr()); const ArkAlecStatsV *S = portArkAlecStats(); f32 sc = SC();
    g_CurrentPlayer->bondhealth = 1.0f;   /* the harness Bond stays alive (soldiers fire at him), see P_WAIT */
    if (!a || !a->model || !a->prop) { if (K.t > 20 * TPS) { issue("alec: chr 0x%02x not found", portArkAlecChr()); finish("alec missing"); } return; }
    f32 ax = a->prop->pos.f[0] / sc, ay = a->prop->pos.f[1] / sc, az = a->prop->pos.f[2] / sc;
    s32 L = alecList(a);
    if (L != lastList) { lg("alec: list 0x%03x -> 0x%03x at t %d (flags2 %02x, act %d, Bond room %d)", lastList, L, K.total, a->flags2, a->actiontype, bondRoom()); lastList = L; }
    switch (K.sub) {
    case 0: {
        if (K.t < 4 * TPS) return;
        { PropRecord *w0 = a->weapons_held[0], *w1 = a->weapons_held[1];
          lg("alec: stock stats chr 0x%02x list 0x%03x speedrating %d accuracyrating %d damage %.1f/%.1f chrflags %08x flags2 %02x weapons %d/%d at %.0f %.0f %.0f room %d",
             a->chrnum, L, a->speedrating, a->accuracyrating, a->damage, a->maxdamage, (u32)a->chrflags, a->flags2,
             w0 && w0->weapon ? (s32)w0->weapon->weaponnum : -1, w1 && w1->weapon ? (s32)w1->weapon->weaponnum : -1, ax, ay, az, a->prop->stan ? (s32)a->prop->stan->room : -1); }
        { s32 ok = 0, j; f32 fl = 0;
          for (j = 0; j < 24 && !ok; j++) { extern f32 getsubroty(Model *); f32 ang = getsubroty(a->model) + (j % 8) * (M_TAU_F / 8), r = j < 8 ? 150.0f : j < 16 ? 220.0f : 110.0f;
              ok = placeAt(ax + r * sinf(ang), ay + 40.0f, az + r * cosf(ang), &fl) && fabsf(fl - ay) < 60.0f; }
          if (!ok) { issue("alec: no spot beside Alec"); finish("alec no spot"); return; }
          face(ax, ay + 20.0f, az); alive0 = facAlive(); placedAt = K.total;
          lg("alec: Bond put %.0f from Alec (spot %d), room %d, Facility chrs alive %d", 0.0f, j, bondRoom(), alive0); }
        shot("alec_meet"); K.sub = 1; return; }
    case 1:   /* talk until the fight list's alarm (stats: fight / soldier spawn) */
        face(ax, ay + 20.0f, az);
        if (S->spawnT >= 0 && S->fightT >= 0) { sawFight = 1; lg("alec: fight started (soldiers spawned at t %d, %d s after the meeting)", K.total, (K.total - placedAt) / TPS); K.sub = 2; K.t = 0; return; }
        if (K.t % (5 * TPS) < g_ClockTimer) { extern s32 alarm_timer; extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots; char b[200]; s32 q = 0; f32 bp[3]; bondAuth(bp);
            for (s32 i = 0; i < g_NumChrSlots && q < 180; i++) { ChrRecord *c = &g_ChrSlots[i]; if (c->model && c->chrnum >= 0x84 && c->chrnum <= 0x8f) q += snprintf(b + q, sizeof b - q, "%02x ", c->chrnum); } b[q] = 0;
            lg("alec: talk t+%d s list 0x%03x off %d act %d timer60 %d dist %.0f alarm %d chrs 0x84..8f [%s]", K.t / TPS, L, a->aioffset, a->actiontype, a->timer60, sqrtf((bp[0] - ax) * (bp[0] - ax) + (bp[2] - az) * (bp[2] - az)), alarm_timer, b); }
        if (L == 0x427 && K.t > 10 * TPS && K.t % (10 * TPS) < g_ClockTimer) { K.sub = 0; K.t = 4 * TPS; lg("alec: back in his idle list - Bond put again"); }
        if (K.t > 90 * TPS) { issue("alec: the fight did not start within 90 s of the meeting (list 0x%03x)", L); finish("alec no fight"); }
        return;
    case 2:   /* the fight until the capture */
        if (K.t < 3 * TPS) face(ax, ay + 20.0f, az);
        if (K.t > logT + 2 * TPS || K.t < logT) { logT = K.t; lg("alec: t+%d s rounds %d hits %d kills %d (boost %d, act %d, target 0x%x/%x)", K.t / TPS, S->shots, S->hits, S->kills, S->on, a->actiontype, a->actiontype == ACT_ATTACK ? a->act_attack.attacktype : 0, a->actiontype == ACT_ATTACK ? a->act_attack.entityid : 0); }
        if (KX(6 * TPS)) shot("alec_fight");
        { static s32 railShot; if (S->rail > 0 && !railShot && !shotBusy()) { railShot = 1; lg("alec: first round through a railing (rail %d, valid %d, hits %d)", S->rail, S->valid, S->validHits); shot("alec_railing"); } }
        if (a->flags2 & 1) { sawCapture = 1; fightEndT = K.t; lg("alec: captured by Ourumov after %.1f s of fight", K.t / (f32)TPS); K.sub = 3; K.t = 0; return; }
        if (K.t > 60 * TPS) { issue("alec: no capture within 60 s of the fight start (story beat)"); K.sub = 3; K.t = 0; }
        return;
    case 3: {
        if (KX(2 * TPS)) { nearArr = alecNear(a, &squadArr);
            lg("alec: arrest: %d armed soldier(s) alive within %.0f of Alec (same floor) (%d of Ourumov's squad 0x84..0x89)", nearArr, ALEC_ARREST_R, squadArr); shot("alec_captured"); }
        if (K.t < 8 * TPS) return;
        s32 stock = getenv("GE_ARK_ALECSTOCK") != NULL, aliveEnd = facAlive();
        f32 hr = S->shots ? 100.0f * S->hits / S->shots : 0;
        f32 react0 = S->firstShotT >= 0 ? (S->firstShotT - S->spawnT) / (f32)TPS : -1;
        f32 att = S->nAtt ? S->attLat / (f32)S->nAtt / TPS : -1, kl = S->nKillLat ? S->killLat / (f32)S->nKillLat / TPS : -1;
        lg("ALEC RESULT mode=%s%s shots=%d hits=%d hitrate=%.0f%% kills=%d head=%d straight=%d retargets=%d early_fire=%d react_spawn_first=%.2fs react_attack_shot=%.2fs(n%d) react_kill_next=%.2fs(n%d) fight=%.1fs bondRay=%d ouruHits=%d otherShots=%d facility_alive %d->%d",
           stock ? "stock" : "boost", "", S->shots, S->hits, hr, S->kills, S->head, S->straight, S->retargets, S->early, react0, att, S->nAtt, kl, S->nKillLat,
           fightEndT / (f32)TPS, S->bondRay, S->ouruHits, S->otherShots, alive0, aliveEnd);
        lg("ALEC LINE valid_shots=%d valid_hits=%d valid_hitrate=%.0f%% through_railing=%d blocked_wall=%d blocked_door=%d blocked_thick=%d blocked_friend=%d",
           S->valid, S->validHits, S->valid ? 100.0f * S->validHits / S->valid : 0, S->rail, S->blockedWall, S->blockedDoor, S->blockedThick, S->blockedFriend);
        lg("ALEC ARREST near=%d squad=%d (r %.0f, stock minimum %d) squad_kills=%d topups=%d topup_in_view=%d topup_no_pad=%d held_rounds=%d", nearArr, squadArr, ALEC_ARREST_R, ALEC_ARREST_MIN, S->squadKills, S->topups, S->topupInView, S->topupFail, S->spared);
        lg("alec: after the capture list 0x%03x flags2 %02x speedrating %d (stock %d) accuracyrating %d dead %d", L, a->flags2, a->speedrating, S->stockSpeed, a->accuracyrating, chrIsDead(a));
        { char p[700]; snprintf(p, sizeof p, "%salec.json", K.dir); FILE *f = fopen(p, "w");
          if (f) { fprintf(f, "{\"mode\":\"%s\",\"shots\":%d,\"hits\":%d,\"kills\":%d,\"head\":%d,\"straight\":%d,\"retargets\":%d,\"early\":%d,\"react_spawn_first_s\":%.2f,\"react_attack_shot_s\":%.2f,\"react_kill_next_s\":%.2f,\"fight_s\":%.1f,\"bondRay\":%d,\"ouruHits\":%d,\"alive0\":%d,\"aliveEnd\":%d,\"captured\":%d,\"valid\":%d,\"validHits\":%d,\"rail\":%d,\"blockedWall\":%d,\"blockedDoor\":%d,\"blockedThick\":%d,\"blockedFriend\":%d,\"arrestNear\":%d,\"arrestSquad\":%d,\"spared\":%d}\n",
                   stock ? "stock" : "boost", S->shots, S->hits, S->kills, S->head, S->straight, S->retargets, S->early, react0, att, kl, fightEndT / (f32)TPS, S->bondRay, S->ouruHits, alive0, aliveEnd, sawCapture, S->valid, S->validHits, S->rail, S->blockedWall, S->blockedDoor, S->blockedThick, S->blockedFriend, nearArr, squadArr, S->spared); fclose(f); } }
        if (!sawFight) issue("alec: no fight");
        if (!sawCapture) issue("alec: no capture (story beat)");
        if (L != 0x429 && L != 0x42a) issue("alec: not in his capture list after the capture (list 0x%03x)", L);
        if (chrIsDead(a)) issue("alec: dead before the Ourumov scene");
        if (S->bondRay) issue("alec: %d of his rounds reached Bond", S->bondRay);
        if (a->speedrating != S->stockSpeed) issue("alec: speedrating %d after the capture, stock %d not restored", a->speedrating, S->stockSpeed);
        if (S->shots < 1) issue("alec: fired no round in his fight");
        if (!stock) {
            if (S->ouruHits) issue("alec (boost): %d hit(s) on Ourumov", S->ouruHits);
            /* rounds without an open line (target behind a wall / door, Bond in the line, no target) are not
             * hits by design - the measure is the hit rate of rounds at a hittable target, plus kills */
            (void)hr;
            if (S->valid < 3) issue("alec (boost): only %d round(s) with an open line of fire (< 3) - hit rate not measurable", S->valid);
            if (S->valid >= 1 && S->validHits * 100 < 95 * S->valid) issue("alec (boost): %d of %d rounds with an open line of fire connected (< 95%%)", S->validHits, S->valid);
            if (S->rail < 1) issue("alec (boost): no round through a railing (railing case not exercised)");
            if (S->kills < 2) issue("alec (boost): %d kill(s) < 2", S->kills);
            if (nearArr < ALEC_ARREST_MIN) issue("alec (boost): %d soldier(s) around Alec at the arrest < stock %d (Rudi 21.11.: he is not arrested alone)", nearArr, ALEC_ARREST_MIN);
            if (S->topupInView) issue("alec (boost): %d arrest top-up soldier(s) spawned in Bond's view", S->topupInView);
        }
        finish("alec test complete"); return; }
    }
}

/* GE_ARKCHECK camera for the ending: stand on the bottling floor and look at
 * the gallery door, the glass squad, or the panes. One shot, then Bond stays there. */
static void facendLook(s32 which, const char *name)
{
    f32 x, y, z, lx, ly, lz;
    s32 i;
    static const f32 kBack[] = { 1.0f, 0.65f, 1.35f };
    if (!portArkFacendCam(which, &x, &y, &z, &lx, &ly, &lz)) {
        lg("facend: no camera spot for %s", name);
        return;
    }
    for (i = 0; i < 3; i++) {
        f32 px = lx + (x - lx) * kBack[i];
        f32 pz = lz + (z - lz) * kBack[i];
        if (!placeAt(px, y + 50.0f, pz, NULL)) continue;
        face(lx, ly, lz);
        g_CurrentPlayer->speedtheta = 0.0f;
        g_CurrentPlayer->speedverta = 0.0f;
        shot(name);
        lg("facend: camera %s at %.0f %.0f looking at %.0f %.0f %.0f", name, px, pz, lx, ly, lz);
        return;
    }
    lg("facend: camera %s had no floor", name);
}

/* v0.3.3 GE_ARK_FINALECON / --ark-spawn-finale: the finale start the player gets. ark_finale typed into the
 * console (mode 1) or the spawn (mode 2); then Bond outside the decoder door, the door decoder drawn, the
 * objectives up to Dr. Doak complete, and the stock ai_48 opening the door for the decoder (no test opening).
 * K.wp 0.. here; 100 hands over to the facend spec's own outside-the-door step. */
static void finaleStart(void)
{
    extern void portConsoleRunLine(const char *line);
    extern OBJECTIVESTATUS get_status_of_objective(s32 objectiveNum);
    extern f32 portArkFacendDoorOpenPos(void);
    f32 p[3], x, y, z, yaw = 0;
    if (shotBusy()) return;
    if (K.wp == 0) {
        if (K.t < 60) return;
        if (K.finMode == 1) { lg("finale: typed ark_finale_door into the console"); portConsoleRunLine("ark_finale_door"); }   /* phase 0.4: ark_finale is room 59 now */
        else lg("finale: --ark-spawn-finale start");
        K.wp = 1; K.t = 0; return;
    }
    if (K.wp == 1) {
        s32 i, bad = 0;
        if (K.t < 90) return;   /* teleport, then the draw animation */
        bondAuth(p);
        if (!portArkFacendOutsideAuth(&x, &y, &z, &yaw)) issue("finale: no outside spot at the decoder door");
        else {
            f32 d = sqrtf((p[0] - x) * (p[0] - x) + (p[2] - z) * (p[2] - z));
            lg("finale: Bond %.1f %.1f %.1f room %d, %.1f auth from the door spot (%.1f %.1f %.1f)", p[0], p[1], p[2], bondRoom(), d, x, y, z);
            /* the console puts him on the spot; after --ark-spawn-finale he has had ~1 s of level start since */
            if (d > (K.finMode == 1 ? 25.0f : 80.0f) || bondRoom() != 197) issue("finale: Bond %.1f auth from the decoder-door spot (room %d)", d, bondRoom());
        }
        if (getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_DOORDECODER)
            issue("finale: weapon in hand %d, want the door decoder (%d)", (s32)getCurrentPlayerWeaponId(GUNRIGHT), (s32)ITEM_DOORDECODER);
        else lg("finale: the door decoder is in Bond's hand");
        if (K.full) objLog("ark_finale");
        for (i = 3; i <= 5; i++) if (get_status_of_objective(i) != OBJECTIVESTATUS_COMPLETE) { bad++; issue("finale: objective %d not complete after ark_finale", i); }
        if (!bad) lg("finale: objectives 3 (bungee), 4 (lab area), 5 (Dr. Doak) complete");
        if (get_status_of_objective(6) == OBJECTIVESTATUS_COMPLETE) issue("finale: objective 6 (006) already complete before the meeting");
        {   f32 dx, dy, dz, lx, lz, a[3], b[3], want;
            if (portArkFacendDoorAuth(&dx, &dy, &dz, &lx, &lz)) {
                bondAuth(a); b[0] = dx; b[1] = 0; b[2] = dz; a[1] = 0;
                want = b3cYawTo(a, b);
                lg("finale: door pad %.1f %.1f %.1f, %.1f auth away, bearing %.1f, Bond theta %.1f",
                   dx, dy, dz, sqrtf((dx - a[0]) * (dx - a[0]) + (dz - a[2]) * (dz - a[2])), want, g_CurrentPlayer->vv_theta);
            } }
        shot("finale_start");
        {   extern s32 portArkFacendRealDoor(f32 *cx, f32 *cy, f32 *cz, f32 *nx, f32 *nz, f32 *halfW, f32 *floorIn, f32 *floorOut, s32 *roomIn, s32 *roomOut);
            f32 cx, cy, cz, nx, nz, hw, fi, fo; s32 ri, ro;
            if (portArkFacendRealDoor(&cx, &cy, &cz, &nx, &nz, &hw, &fi, &fo, &ri, &ro)) {
                lg("finale probe: real door centre %.1f %.1f %.1f normal %.2f %.2f half width %.1f, floor in %.1f room %d, out %.1f room %d",
                   cx, cy, cz, nx, nz, hw, fi, ri, fo, ro);
                K.probe[0] = cx; K.probe[1] = cy; K.probe[2] = cz; K.probe[3] = nx; K.probe[4] = nz; K.probe[5] = fi; K.probe[6] = fo;
                K.wp = 50; K.t = 0; return;
            }
        }
        K.wp = 2; K.t = 0; return;
    }
    if (K.wp >= 50 && K.wp < 54) {   /* probe stills: outside facing the door, inside facing out, then back */
        f32 cx = K.probe[0], cy = K.probe[1], cz = K.probe[2], nx = K.probe[3], nz = K.probe[4];
        static const f32 kd[3] = { -60, -50, -40 };   /* outside only: an inside step would start Alec's dialog */
        s32 k = K.wp - 50;
        if (K.t < 2) return;
        if (k < 3) {
            f32 fl = (kd[k] > 0 ? K.probe[5] : K.probe[6]);
            if (!placeAt(cx + nx * kd[k], fl + 40.0f, cz + nz * kd[k], NULL)) lg("finale probe: no floor at %.0f", kd[k]);
            face(cx, cy, cz);
            if (k == 0) shot("probe_door_outside");
            else { bondAuth(p); lg("finale probe: Bond back outside the real door at %.1f %.1f %.1f room %d", p[0], p[1], p[2], bondRoom()); }
            K.wp++; K.t = 0;
            if (K.wp == 53) K.wp = 2;
        }
        return;
    }
    if (K.wp == 2) {   /* the stock decoder (ai_48): fire it at the door (Z, as the player does), ~3 s, the door opens */
        extern s32 g_PortTrainFire;
        f32 op = portArkFacendDoorOpenPos();
        g_PortTrainFire = (K.t >= 10 && K.t < 22) || (K.t >= 400 && K.t < 412);
        if (KX(10)) lg("finale: fire (Z) the door decoder at the door");
        if (op > 0.05f) {
            g_PortTrainFire = 0;
            lg("finale: the decoder door opened by the stock decoder logic after %.2f s (open %.2f)", K.t / 60.0f, op);
            K.wp = 100; K.t = 0; return;
        }
        if (K.t > 25 * TPS) {
            g_PortTrainFire = 0;
            issue("finale: the decoder door did not open within 25 s with the decoder in hand");
            portArkFacendTestOpenDoor();
            K.wp = 100; K.t = 0;
        }
        return;
    }
}

/* finreal: pad steering like a player, lv.c portGotoTick convention. Returns the remaining distance. */
static f32 frSteer(f32 tx, f32 tz, s32 walk)
{   /* the player looks where he walks (mouse), stick forward; the pad's X strafes in Rudi's control style */
    f32 b[3], t[3], want, err, d;
    bondAuth(b); b[1] = 0; t[0] = tx; t[1] = 0; t[2] = tz;
    d = sqrtf((tx - b[0]) * (tx - b[0]) + (tz - b[2]) * (tz - b[2]));
    want = b3cYawTo(b, t);
    err = want - g_CurrentPlayer->vv_theta;
    while (err > 180.0f) err -= 360.0f;
    while (err < -180.0f) err += 360.0f;
    if (d > 1.0f) g_CurrentPlayer->vv_theta = want;
    g_CurrentPlayer->vv_verta = 0.0f;
    g_PortGotoStickX = 0;
    g_PortGotoStickY = walk ? (d < 15.0f ? 25 : 70) : 0;
    g_PortGotoActive = 1;
    K.frErr = 0.0f; (void)err;
    return d;
}
extern waypoint *waypointFindNearestToPos(coord3d *pos, s32 arg1);
extern s32 waypointFindRoute(waypoint *, waypoint *, waypoint **arr, s32 arr_len);
/* finreal: the stock waypoint graph from Bond to (x, z) auth, as a player would walk it */
static s32 frPlan(f32 x, f32 y, f32 z)
{
    waypoint *arr[64], *a, *b;
    f32 s = SC();
    coord3d from = g_CurrentPlayer->prop->pos, to; s32 n, i;
    to.x = x * s; to.y = y * s; to.z = z * s;
    K.frN = 0; K.frI = 0;
    a = waypointFindNearestToPos(&from, 0); b = waypointFindNearestToPos(&to, 0);
    if (!a || !b) { lg("finreal: no waypoint near Bond or the target"); }
    else {
        n = waypointFindRoute(a, b, arr, 64);
        for (i = 0; i < n && i < 30 && arr[i]; i++) {
            PadRecord *pd = &g_CurrentSetup.pads[arr[i]->padID];
            K.frPt[K.frN][0] = pd->pos.x / s; K.frPt[K.frN][1] = pd->pos.z / s; K.frN++;
            lg("finreal: route point %d pad %d at %.0f %.0f %.0f room %d", K.frN - 1, arr[i]->padID, pd->pos.x / s, pd->pos.y / s, pd->pos.z / s, pd->stan ? (s32)pd->stan->room : -1);
        }
    }
    K.frPt[K.frN][0] = x; K.frPt[K.frN][1] = z; K.frN++;
    return K.frN;
}
/* v0.3.3c GE_ARK_FINALREAL=1: what Rudi does. Dam start at 007, the console
 * command ark_finale, then only pad input: Z fires the decoder, the stick
 * walks Bond through the door. No GE_ARK_FACEND, no placeAt, no test door
 * opening, no invincibility. The finale must still seal the door, run the
 * gallery and break the glass. Lesson of 22.11.2026: the harness env must not
 * be what turns a feature on. */
static void finRealSpec(void)
{
    extern void portConsoleRunLine(const char *line);
    extern f32 portArkFacendDoorOpenPos(void);
    extern s32 g_PortTrainFire;
    char st[400];
    f32 p[3];
    s32 ph = portArkFacendPhase();
    if (g_PlayerInvincible) issue("finreal: g_PlayerInvincible is set (t %d)", K.t), g_PlayerInvincible = 0;
    if (K.t > 0 && (K.t % (10 * TPS)) < (g_ClockTimer > 0 ? g_ClockTimer : 1) && portArkFacendStateText(st, (s32)sizeof st))
        lg("%s", st);
    if (ph >= PORT_ARK_FE_SEALED && !K.frSeal) { K.frSeal = 1; lg("finreal: sealed at t %d", K.t); }
    if (ph >= PORT_ARK_FE_GALLERY && !K.frGal) { K.frGal = K.total > 0 ? K.total : 1; lg("finreal: gallery at t %d", K.t); }
    if (K.frGal && !K.frBeatOk && K.total - K.frGal > 4 * TPS && !K.frMusBad) { K.frMusBad = 1; issue("finreal music: no beat 4 s after the gallery start"); }
    if (ph >= PORT_ARK_FE_GLASS && !K.frGlass) { K.frGlass = 1; lg("finreal: glass phase at t %d", K.t); }
    /* 007 corridor guards shoot at him: health is topped up (not invincible - the stock AI and spawns see a normal Bond) */
    {   /* v0.3.3c music: no Facility X before the hostage moment; the beat runs and loops from the gallery on */
        extern s32 portArkMusicPhase(void);
        extern s32 portArkMusicBeatState(s32 *loops, s32 *sinceStart, s32 *xTick);
        s32 loops = 0, since = 0, xt = 0, mst = portArkMusicBeatState(&loops, &since, &xt);
        if (ph >= PORT_ARK_FE_GALLERY && !K.frHost && !K.frMusBad && (portArkMusicPhase() >= 2 || mst == 1 || mst == 2)) {
            K.frMusBad = 1; issue("finreal music: Facility X (or its bridge) before the hostage moment (music phase %d, state %d)", portArkMusicPhase(), mst);
        }
        if (ph >= PORT_ARK_FE_GALLERY && !K.frBeatOk && mst == 4) { K.frBeatOk = 1; lg("finreal music: beat running %.2f s after the gallery start", (K.total - K.frGal) / 60.0f); }
    }
    if (g_CurrentPlayer->bondhealth < 0.5f) { static s32 nlow; if (nlow++ < 5) lg("finreal: health %.2f topped up", g_CurrentPlayer->bondhealth); }
    g_CurrentPlayer->bondhealth = 1.0f;
    if (g_CurrentPlayer->bonddead) { issue("finreal: Bond died (phase %d, sub %d)", ph, K.sub); finish("finreal bond dead"); return; }
    switch (K.sub) {
    case 0:
        if (K.t < 60) return;
        {   /* a player has killed guards on the way and their corpses faded: those chr slots are free again and
             * the stock spawns reuse them (v0.3.3c: the gallery soldier in a reused slot was taken for a level chr) */
            s32 i, n = 0;
            for (i = 0; i < g_NumChrSlots && n < 12; i++) {
                ChrRecord *c = &g_ChrSlots[i];
                if (!c->model || !c->prop || !c->prop->stan || c->prop->stan->room > 136) continue;   /* Dam guards only */
                c->hidden |= CHRHIDDEN_REMOVE; n++;
            }
            K.frFreed = n;
            lg("finreal: %d Dam guard slots freed (as when their corpses fade)", n);
        }
        lg("finreal: typed ark_finale_door into the console");   /* phase 0.4: ark_finale is room 59 now */
        portConsoleRunLine("ark_finale_door");
        K.sub = 1; K.t = 0; return;
    case 1:
        if (K.t < 90) return;
        bondAuth(p);
        lg("finreal: Bond %.1f %.1f %.1f room %d theta %.1f, weapon %d (decoder %d), facend phase %d",
           p[0], p[1], p[2], bondRoom(), g_CurrentPlayer->vv_theta, (s32)getCurrentPlayerWeaponId(GUNRIGHT), (s32)ITEM_DOORDECODER, ph);
        if (ph != PORT_ARK_FE_IDLE) issue("finreal: facend phase %d before the door, want idle", ph);
        shot("finreal_start");
        K.sub = 2; K.t = 0; return;
    case 2:   /* Z at the door, as the player does: first back on the door axis and facing it */
        if (shotBusy()) return;
        {   f32 cx, cy, cz, nx, nz, hw, fi, fo; s32 ri, ro;
            extern s32 portArkFacendRealDoor(f32 *cx, f32 *cy, f32 *cz, f32 *nx, f32 *nz, f32 *halfW, f32 *floorIn, f32 *floorOut, s32 *roomIn, s32 *roomOut);
            if (!K.wp && portArkFacendRealDoor(&cx, &cy, &cz, &nx, &nz, &hw, &fi, &fo, &ri, &ro)) {
                f32 d = frSteer(cx - nx * 36.0f, cz - nz * 36.0f, 1);
                if (K.t % 20 == 0) { bondAuth(p); lg("finreal: back to the door t %d Bond %.1f %.1f theta %.1f err %.1f stick %d %d d %.1f", K.t, p[0], p[2], g_CurrentPlayer->vv_theta, K.frErr, g_PortGotoStickX, g_PortGotoStickY, d); }
                if (d < 2.5f) { g_PortGotoStickY = 0; frSteer(cx, cz, 0); if (K.frErr < 2.0f && K.frErr > -2.0f) { g_PortGotoActive = 0; g_PortGotoStickX = 0; K.wp = 1; K.t = 0; bondAuth(p); lg("finreal: in front of the door at %.1f %.1f, facing it", p[0], p[2]); } }
                if (K.t > 10 * TPS) { issue("finreal: could not walk back in front of the door"); finish("finreal door"); }
                return;
            }
        }
        g_PortTrainFire = K.t >= 10 && (K.t - 10) % 240 < 12;   /* a player presses Z again if nothing happens */
        if (portArkFacendDoorOpenPos() > 0.05f) {
            g_PortTrainFire = 0;
            lg("finreal: the decoder door opened after %.2f s", K.t / 60.0f);
            K.sub = 3; K.t = 0; K.wp = 0; return;
        }
        if (K.t > 25 * TPS) { g_PortTrainFire = 0; issue("finreal: the decoder door did not open within 25 s"); finish("finreal door"); }
        return;
    case 3:   /* stick forward through the doorway */
        {   f32 cx, cy, cz, nx, nz, hw, fi, fo; s32 ri, ro;
            extern s32 portArkFacendRealDoor(f32 *cx, f32 *cy, f32 *cz, f32 *nx, f32 *nz, f32 *halfW, f32 *floorIn, f32 *floorOut, s32 *roomIn, s32 *roomOut);
            if (portArkFacendRealDoor(&cx, &cy, &cz, &nx, &nz, &hw, &fi, &fo, &ri, &ro)) {
                f32 b[3], side, lat;
                bondAuth(b);
                side = (b[0] - cx) * nx + (b[2] - cz) * nz;
                lat = -(b[0] - cx) * nz + (b[2] - cz) * nx;
                if (portArkFacendDoorOpenPos() < 0.6f) { frSteer(cx, cz, 0); return; }   /* a player waits for the door */
                if (side < 4.0f && fabsf(lat) > 4.0f) {   /* off the axis (pushed while the door opened): back out onto it first */
                    if (!K.wp) { K.wp = 1; lg("finreal: Bond %.1f off the door axis (side %.1f), stepping back onto it", lat, side); }
                    frSteer(cx - nx * 30.0f, cz - nz * 30.0f, 1);
                }
                else frSteer(cx + nx * 200.0f, cz + nz * 200.0f, 1);
            }
        }
        if (K.t % 15 == 0 || K.t < 15) { bondAuth(p); lg("finreal: walk t %d Bond %.1f %.1f %.1f room %d door open %.2f phase %d theta %.1f err %.1f stick %d %d", K.t, p[0], p[1], p[2], bondRoom(), portArkFacendDoorOpenPos(), ph, g_CurrentPlayer->vv_theta, K.frErr, g_PortGotoStickX, g_PortGotoStickY); }
        bondAuth(p);
        if ((ph >= PORT_ARK_FE_SEALED && K.t > 50) || K.t > 8 * TPS) {
            g_PortGotoActive = 0; g_PortGotoStickY = 0;
            if (ph < PORT_ARK_FE_SEALED) {
                if (bondRoom() == 197) issue("finreal: the walk did not get Bond through the open decoder door (Bond %.1f %.1f %.1f room %d)", p[0], p[1], p[2], bondRoom());
                else issue("finreal: Bond walked through the decoder door, the finale did not seal it (Bond %.1f %.1f %.1f room %d)", p[0], p[1], p[2], bondRoom());
                finish("finreal seal"); return; }
            lg("finreal: inside at %.1f %.1f %.1f room %d, walking on toward Alec", p[0], p[1], p[2], bondRoom());
            K.sub = 6; K.t = 0; K.wp = 0;
        }
        return;
    case 4:   /* stand; Alec comes, talks, Fate, gallery, glass */
        if (K.frShoot && ph == PORT_ARK_FE_GALLERY) {   /* variant: Bond shoots the gallery soldiers himself */
            extern ChrRecord *portArkFacendGalleryChr(s32 i);
            extern s32 g_PortTrainA;
            ChrRecord *g = NULL; s32 gi;
            for (gi = 1; gi >= 0 && !g; gi--) { ChrRecord *c = portArkFacendGalleryChr(gi); if (c && c->prop && c->model && !chrIsDead(c)) g = c; }
            if (getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_DOORDECODER || getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_UNARMED) {
                g_PortTrainA = (K.t % 40) < 3; g_PortTrainFire = 0;   /* A: next weapon */
            } else {
                g_PortTrainA = 0;
                if (!K.frShot) { K.frShot = 1; lg("finreal: weapon %d drawn (A), shooting at the gallery", (s32)getCurrentPlayerWeaponId(GUNRIGHT)); }
                if (g) {
                    f32 s = SC();
                    face(g->prop->pos.x / s, g->prop->pos.y / s + 10.0f, g->prop->pos.z / s);
                    g_PortTrainFire = (K.t % 8) < 4;
                } else g_PortTrainFire = 0;
            }
        } else if (K.frShoot) { extern s32 g_PortTrainA; g_PortTrainA = 0; g_PortTrainFire = 0; }
        if (ph >= PORT_ARK_FE_BROKEN) { lg("finreal: glass broken at t %d", K.t); K.sub = 5; K.t = 0; return; }
        if (!K.frGal && K.t > 90 * TPS) { issue("finreal: no gallery wave 90 s after the seal (phase %d)", ph); finish("finreal gallery"); return; }
        if (K.t > 240 * TPS) { issue("finreal: glass not broken 240 s after the seal (phase %d)", ph); finish("finreal glass"); return; }
        return;
    case 5:   /* after the break: the hostage moment (package 3 stand-in) -> Facility X on the beat downbeat */
        {   extern s32 portArkMusicPhase(void);
            extern s32 portArkMusicBeatState(s32 *loops, s32 *sinceStart, s32 *xTick);
            extern s32 portArkFacendTestHostage(void);
            extern s32 portArkMusicTickNow(void);
            s32 loops = 0, since = 0, xt = 0, mst = portArkMusicBeatState(&loops, &since, &xt);
            if (KX(1)) {
                lg("finreal music: at the break the beat has looped %d time(s) in %.1f s (state %d)", loops, since / 60.0f, mst);
                if (loops < 2) issue("finreal music: the beat looped only %d time(s) before the break", loops);
            }
            if (K.t < 2 * TPS) return;
            if (!K.frHost) {
                if (portArkMusicPhase() >= 2) issue("finreal music: Facility X already on before the hostage moment");
                if (!portArkFacendTestHostage()) { issue("finreal: no glass-room Ourumov for the hostage moment"); finish("finreal hostage"); return; }
                K.frHost = 1; K.frHostT = portArkMusicTickNow(); return;
            }
            if (portArkMusicPhase() >= 2 && xt > 0) {
                f32 d = (xt - K.frHostT) / 60.0f;
                lg("finreal music: Facility X %.2f s after the hostage moment (on the beat downbeat, %d beat loops)", d, loops);
                if (d > 2.0f) issue("finreal music: Facility X %.2f s after the hostage moment (more than a bar at 135)", d);
                finish(K.issues ? "finreal music" : "finreal ok");
                return;
            }
            if (K.t > 2 * TPS + 4 * TPS) { issue("finreal music: no Facility X 4 s after the hostage moment (state %d)", mst); finish("finreal music"); }
        }
        return;
    case 6:   /* walk on to where a player meets Alec (the stock dialog needs him close), along the stock waypoints */
        {   f32 tx, ty, tz, yaw = 0, d;
            if (!K.wp) { if (!portArkFacendTalkSpot(&tx, &ty, &tz, &yaw)) { issue("finreal: no talk spot"); finish("finreal talk"); return; } frPlan(tx, ty, tz); K.wp = 1; }
            if (K.frI >= K.frN) d = 0;
            else {
                d = frSteer(K.frPt[K.frI][0], K.frPt[K.frI][1], 1);
                if (d < (K.frI == K.frN - 1 ? 10.0f : 12.0f)) K.frI++;
            }
            if (K.t % 30 == 0) { bondAuth(p); lg("finreal: to Alec t %d Bond %.1f %.1f %.1f room %d point %d/%d d %.1f", K.t, p[0], p[1], p[2], bondRoom(), K.frI, K.frN, d); }
            if (K.frI >= K.frN || K.t > 20 * TPS || ph >= PORT_ARK_FE_GALLERY) {
                g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
                bondAuth(p); lg("finreal: stopped at %.1f %.1f %.1f room %d (point %d/%d), waiting for Alec", p[0], p[1], p[2], bondRoom(), K.frI, K.frN);
                if (K.frI < K.frN) issue("finreal: could not walk to Alec (point %d/%d)", K.frI, K.frN);
                K.sub = 4; K.t = 0; K.wp = 0;
            }
        }
        return;
    }
}

/* GE_ARK_FACEND=1 (with --arkcheck): 007. Open the decoder door the way ai_48 does,
 * cross it, then wait out Alec's stock dialog. Checks the seal, the two original
 * gallery soldiers (a new chr only if one of them never appears) killed by Alec's
 * own shots or by the player, 13 newly spawned glass-room actors (Ourumov and 12 soldiers; existing Facility guards stay
 * where they were), exactly one living Ourumov (the glass-room chr, stock
 * countdown list attached), no extra stock ai_41 soldiers, the glass at
 * 15 s ± 0.5 s, and Alec back at pad 124. Screenshots look at the gallery
 * exit, the squad and the break; the run holds 2 s after the break. */
static void facendSpec(void)
{
    f32 x, y, z, lx, lz;
    char st[400];
    g_PlayerInvincible = 1;
    if (K.sub == 0 && K.t < 8 && lvlGetSelectedDifficulty() != DIFFICULTY_007)
        issue("facend: difficulty %d, want 007 (d3)", (s32)lvlGetSelectedDifficulty());
    if (K.t > 0 && (K.t % (10 * TPS)) < (g_ClockTimer > 0 ? g_ClockTimer : 1) && portArkFacendStateText(st, (s32)sizeof st))
        lg("%s", st);
    switch (K.sub) {
    case 0: /* corridor side, door opening, then one tick so watchDoor records "outside" */
        if (K.finMode && K.wp < 100) { finaleStart(); return; }
        if (!K.finMode) portArkFacendTestOpenDoor();
        if (K.wp == 0) {
            f32 yaw = 0;
            if (!portArkFacendOutsideAuth(&x, &y, &z, &yaw)) {
                issue("facend: no floor on the corridor side of the decoder door (spawn failed)");
                finish("facend spawn");
                return;
            }
            if (!placeAt(x, y + 40.0f, z, NULL)) {
                issue("facend: corridor spot %.0f %.0f %.0f has no floor (spawn failed)", x, y, z);
                finish("facend spawn");
                return;
            }
            g_CurrentPlayer->vv_theta = yaw * (360.0f / 6.28318530718f);
            lg("facend: Bond outside the decoder door at %.1f %.1f %.1f", x, y, z);
            K.wp = 1;
            return; /* watchDoor already ran this tick */
        }
        if (K.wp == 1) { K.wp = 2; return; } /* it has now seen the outside */
        K.sub = 1; K.t = 0; K.wp = 0;
        return;
    case 1: /* one step through the doorway, on the bottling side of the look */
        if (!K.wp) {
            s32 ok = 0;
            if (portArkFacendDoorAuth(&x, &y, &z, &lx, &lz)) {
                /* v0.3.3: the real door is on the catwalk level: a step onto the catwalk, not down to the floor */
                static const f32 kIn[3] = { 32.0f, 44.0f, 56.0f };
                for (s32 q = 0; q < 3 && !ok; q++) {
                    f32 bp3[3];
                    if (!placeAt(x + lx * kIn[q], y + 30.0f, z + lz * kIn[q], NULL)) continue;
                    bondAuth(bp3);
                    if (fabsf(bp3[1] - y) < 20.0f) ok = 1;
                }
            }
            if (!ok) issue("facend: no floor inside the decoder door");
            K.wp = 1;
        }
        if (!K.finMode && portArkFacendPhase() < PORT_ARK_FE_SEALED) portArkFacendTestOpenDoor();   /* keep it opening */
        if (portArkFacendPhase() >= PORT_ARK_FE_SEALED) {
            lg("facend: sealed, door_locked %d", portArkFacendDoorLocked());
            K.sub = 2; K.t = 0; K.wp = 0; return;
        }
        if (K.t % 30 == 1) {   /* v0.3.3 diagnostics for the crossing */
            extern f32 portArkFacendDoorOpenPos(void);
            f32 bp4[3]; bondAuth(bp4);
            lg("facend: crossing t %d Bond %.1f %.1f %.1f room %d, door open %.2f", K.t, bp4[0], bp4[1], bp4[2], bondRoom(), portArkFacendDoorOpenPos());
        }
        if (K.t > 5 * TPS) {
            issue("facend: crossing the decoder door did not seal it");
            finish("facend seal");
        }
        return;
    case 2: /* a player's spot: inside the room, on the way to Alec, then leave him there */
        if (!K.wp) {
            f32 yaw = 0;
            if (!portArkFacendTalkSpot(&x, &y, &z, &yaw) || !placeAt(x, y + 40.0f, z, NULL))
                issue("facend: no floor for Bond inside the bottling room");
            else {
                g_CurrentPlayer->vv_theta = yaw * (360.0f / 6.28318530718f);
                lg("facend: Bond inside at %.1f %.1f %.1f, facing Alec; he comes to Bond", x, y, z);
            }
            K.wp = 1;
            return; /* watchDoor / Alec's list already ran this tick */
        }
        K.sub = 3; K.t = 0; K.wp = 0;
        return;
    case 3: /* stock ai_19, then the gallery wave. Alec's list is not touched unless the test hook fires. */
        if (portArkFacendGallerySpawned() >= PORT_ARK_FE_N_GALLERY) {
            s32 st = portArkFacendGalleryStock(), nw = portArkFacendGalleryNew();
            if (st < 1)
                issue("facend: gallery spawn stock %d + new %d, want ai_41's soldiers (a new chr only if just one appears)", st, nw);
            else if (st + nw != PORT_ARK_FE_N_GALLERY)
                issue("facend: gallery spawn stock %d + new %d, want 2", st, nw);
            else if (!portArkFacendGalleryAllNew())
                issue("facend: a gallery soldier was a guard already in the level");
            else lg("facend: gallery spawn: stock %d + new %d", st, nw);
            facendLook(0, "facend_gallery_exit");
            K.sub = 4; K.t = 0; K.wp = 0; K.galDrop = 0; return;
        }
        if (!K.wp && K.t > 30 * TPS && portArkFacendPhase() < PORT_ARK_FE_GALLERY
            && portArkFacendSpeechCount() == 0) {
            char why[500];
            portArkFacendAlecWhy(why, (s32)sizeof why);
            lg("facend: no dialog text and no Fate after 30 s — %s", why);
            if (portArkFacendTestSkipToFate()) lg("facend: test hook moved Alec to the Fate label");
            K.wp = 1;
        }
        if (K.t > 240 * TPS) {
            char why[400];
            portArkFacendAlecWhy(why, (s32)sizeof why);
            issue("facend: gallery wave did not spawn (phase %d). %s", portArkFacendPhase(), why);
            finish("facend gallery");
        }
        return;
    case 4:
        if (!K.galDrop && !K.wp && K.t >= 45) { facendLook(0, "facend_gallery_drop"); K.galDrop = 1; }
        if (portArkFacendGalleryDown()) {
            s32 i, bad = 0;
            if (!K.wp) {
                if (portArkFacendGalleryPreempted()) {
                    lg("facend: both gallery soldiers killed before the upper door, fight skipped");
                } else {
                    for (i = 0; i < PORT_ARK_FE_N_GALLERY; i++) {
                        s32 k = portArkFacendGalleryKiller(i);
                        /* Alec is meant to shoot first. Whether the soldier got a shot
                         * off is recorded, and it does not fail the run. */
                        if (!portArkFacendGalleryFired(i)) lg("facend: gallery soldier %d did not fire", i);
                        else lg("facend: gallery soldier %d fired", i);
                        if (k == 1) lg("facend: gallery soldier %d killed by Alec", i);
                        else if (k == 2) lg("facend: gallery soldier %d killed by the player", i);
                        else { issue("facend: gallery soldier %d died with no recorded shot", i); bad = 1; }
                    }
                    if (!bad) lg("facend: both gallery soldiers down (Alec %d, player %d)",
                                 portArkFacendGalleryRealKills(), portArkFacendGalleryPlayerKills());
                }
                facendLook(3, "facend_railing_fall");
                lg("facend: holding 1.5 s on the railing fall");
                K.wp = 1; K.t2 = K.t; return;
            }
            if (K.t - K.t2 < 90) return;
            K.sub = 5; K.t = 0; K.wp = 0; return;
        }
        if (K.t > 45 * TPS) {
            issue("facend: a gallery soldier is still alive after 45 s (spawned %d)", portArkFacendGallerySpawned());
            finish("facend gallery kill");
        }
        return;
    case 5:
        if (portArkFacendGlassSpawned() < PORT_ARK_FE_N_GLASS
            || !portArkFacendGlassAllNew() || !portArkFacendOurumovStockReady()
            || portArkFacendStockExtras() != 0) {
            if (K.t > 22 * TPS) {
                if (portArkFacendGlassSpawned() >= PORT_ARK_FE_N_GLASS && !portArkFacendGlassAllNew())
                    issue("facend: glass squad reused a guard who was already in the level");
                else if (portArkFacendGlassSpawned() < PORT_ARK_FE_N_GLASS)
                    issue("facend: glass room has %d new actors, want %d", portArkFacendGlassSpawned(), PORT_ARK_FE_N_GLASS);
                if (portArkFacendOurumovAlive() != 1)
                    issue("facend: %d Ourumovs alive, want exactly 1 (glass chr 0xC0)", portArkFacendOurumovAlive());
                else if (!portArkFacendOurumovStockReady())
                    issue("facend: the glass Ourumov is not the stock countdown chr");
                if (portArkFacendStockExtras() != 0)
                    issue("facend: stock ai_41 added %d gallery soldiers", portArkFacendStockExtras());
                finish("facend glass count");
            }
            return;
        }
        if (!K.wp) {
            lg("facend: %d newly spawned glass-room actors, exactly one Ourumov, stock wave held", portArkFacendGlassSpawned());
            K.wp = 1;
        }
        /* Faced is everyone in and held on the pane yaw. Fire is the same
         * moment or the 35 s march limit. K.t is not that clock. */
        if (!portArkFacendGlassFaced() && !portArkFacendGlassMarchDone() && K.t < 40 * TPS) return;
        {
            s32 i, n = portArkFacendGlassArrived(), mx = portArkFacendGlassMaxArrive(), badFace = 0;
            char why[200];
            lg("facend: glass march arrived %d/%d, max %d ticks (%.2f s)",
               n, PORT_ARK_FE_N_GLASS, mx, mx / 60.0f);
            if (mx > 30 * TPS)
                issue("facend: glass march took %.2f s, want under 30", mx / 60.0f);
            for (i = 0; i < PORT_ARK_FE_N_GLASS; i++) {
                if (portArkFacendGlassStuck(i))
                    issue("facend: glass slot %d did not reach his slot", i);
                else if (!portArkFacendGlassFacing(i)) {
                    issue("facend: glass slot %d is not facing the panes", i);
                    badFace = 1;
                }
            }
            if (!badFace && n >= PORT_ARK_FE_N_GLASS)
                lg("facend: squad faces the panes");
            if (portArkFacendGlassAudit(why, (s32)sizeof why))
                issue("facend: glass formation: %s", why);
            else lg("facend: glass formation %s", why);
            facendLook(1, "facend_glass_squad");
            K.sub = 6; K.t = 0; K.wp = 0; return;
        }
    case 6: {
        s32 bt = portArkFacendBreakTicks();
        if (bt >= 0) {
            if (!K.wp) {
                if (bt < PORT_ARK_FE_GLASS_TICKS - 30 || bt > PORT_ARK_FE_GLASS_TICKS + 30)
                    issue("facend: glass broke at %d ticks (%.2f s), want %d ± 30", bt, bt / 60.0f, PORT_ARK_FE_GLASS_TICKS);
                else lg("facend: glass broke at %d ticks (%.2f s)", bt, bt / 60.0f);
                {   /* v0.3.3: the volley - real rounds on the glass, one decal each */
                    extern s32 portArkFacendVolley(s32 *shots, s32 *hits, s32 *paneHit, s32 *paneBrk, s32 *paneByShot, s32 *decals, s32 *missBg, s32 *safety);
                    s32 sh[PORT_ARK_FE_N_GLASS], hi[PORT_ARK_FE_N_GLASS], ph[3], pb[3], ps[3], dec = 0, mb = 0, sf = 0, tot = 0, th = 0, low = 0, i;
                    char b[256]; s32 k = 0;
                    portArkFacendVolley(sh, hi, ph, pb, ps, &dec, &mb, &sf);
                    for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) {
                        tot += sh[i]; th += hi[i];
                        if (hi[i] < 3) low++;
                        k += snprintf(b + k, sizeof b - (size_t)k, " %d:%d/%d", i, hi[i], sh[i]);
                    }
                    lg("facend volley: shots fired %d, glass hits %d, decals %d, wall stops %d; per soldier hits/shots%s", tot, th, dec, mb, b);
                    lg("facend volley: pane hits %d %d %d, broke at fire ticks %d %d %d (by a round %d %d %d), safety breaks %d",
                       ph[0], ph[1], ph[2], pb[0], pb[1], pb[2], ps[0], ps[1], ps[2], sf);
                    if (low) issue("facend volley: %d soldier(s) with under 3 glass hits", low);
                    if (dec < 60) issue("facend volley: only %d bullet-hole decals", dec);
                    {   extern s32 portArkFacendPaneShootable(s32 k);
                        for (i = 0; i < 3; i++) if (portArkFacendPaneShootable(i) && ph[i] < 5) issue("facend volley: pane %d took only %d hits", i, ph[i]); }
                    if (sf) issue("facend volley: %d pane(s) needed the safety break", sf);
                }
                if (!portArkFacendDoorLocked()) issue("facend: decoder door was not locked after the break");
                if (portArkFacendPhase() != PORT_ARK_FE_BROKEN) issue("facend: phase %d after the break, want broken", portArkFacendPhase());
                if (!portArkFacendGlassBroken()) issue("facend: break flag clear");
                if (portArkFacendOurumovAlive() != 1)
                    issue("facend: %d Ourumovs alive at the break, want exactly 1", portArkFacendOurumovAlive());
                if (portArkFacendStockExtras() != 0)
                    issue("facend: stock ai_41 added %d gallery soldiers by the break", portArkFacendStockExtras());
                facendLook(2, "facend_glass_break");
                lg("facend: holding 2 s on the break");
                K.wp = 1; K.t2 = K.t; return;
            }
            if (K.t - K.t2 < 2 * TPS) return;
            if (!portArkFacendAlecAtTalk())
                issue("facend: Alec is not at his pad (124) after the break");
            else lg("facend: Alec is at pad 124");
            finish(K.issues ? "facend failed" : "facend ok");
            return;
        }
        {   static s32 holes;   /* v0.3.3: the squad firing at 3 s, the holes at 10 s (once per run) */
            if (portArkFacendFireTicks() >= 3 * TPS && holes == 0) { facendLook(1, "facend_volley_squad"); holes = 1; }
            if (portArkFacendFireTicks() >= 10 * TPS && holes == 1) { facendLook(2, "facend_glass_holes"); holes = 2; } }
        if (K.t > 20 * TPS) {
            issue("facend: glass did not break (fire ticks %d)", portArkFacendFireTicks());
            finish("facend glass time");
        }
        return;
    }
    default:
        return;
    }
}

/* GE_ARK_MINE=1 (with --arkcheck): the timed-mine check (v0.3.2.1). Bond (invincible) holds still
 * at the start, a mine is armed at his feet the way a throw arms it, then the B shorten is pressed
 * three times. 007 solo (or GE_TIMEDMINE=1): 6:00 -> 3:00 -> 0:10, 3rd press ignored, beep curve
 * restarts at ~2 s and ends near 0.05 s, stock explosion 10 s after the 2nd press. Other
 * difficulties: the stock fuse (module not involved), stock explosion within a few seconds.
 * Returns 1 while it owns the run (the route is not walked). */
static s32 mineHarness(void)
{
    static s32 on = -1, t, phase, mod, rem0, firstBeepT = -1, t30;
    const char *e;
    extern void portTimedMineHarnessDrop(void);
    extern void portTimedMineHarnessPress(void);
    extern s32 portTimedMineHarnessRemain(void);
    extern s32 portTimedMineHarnessStep(void);
    extern s32 portTimedMineHarnessExploded(void);
    extern s32 portTimedMineHarnessBeeps(f32 *first, f32 *last);
    extern s32 portTimedMineHarnessTicks30(void);
    s32 r, st, n; f32 b1, bl;
    if (on < 0) { e = getenv("GE_ARK_MINE"); on = (e && e[0] && e[0] != '0') ? 1 : 0; }
    if (!on || K.facend) return 0;   /* the facility-ending spec owns the run */
    if (phase >= 9) return 1;
    g_PlayerInvincible = 1;
    if (g_ClockTimer > 0) t += g_ClockTimer;
    r = portTimedMineHarnessRemain(); st = portTimedMineHarnessStep();
    switch (phase) {
    case 0:
        if (t < 2 * TPS) return 1;
        e = getenv("GE_TIMEDMINE");
        mod = (e && e[0] == '1') || (!(e && e[0] == '0') && lvlGetSelectedDifficulty() == DIFFICULTY_007);
        portTimedMineHarnessDrop();
        r = portTimedMineHarnessRemain(); st = portTimedMineHarnessStep();
        lg("mine: drop (difficulty %d, feature %s) remain %d step %d", (s32)lvlGetSelectedDifficulty(), mod ? "on" : "off (stock fuse)", r, st);
        if (mod && (r < 6 * 60 * TPS - 2 || r > 6 * 60 * TPS || st != 0)) issue("mine: after the drop remain %d step %d, want 6:00 (%d) step 0", r, st, 6 * 60 * TPS);
        if (!mod && r != -1) issue("mine: feature off but the module armed the mine (remain %d)", r);
        phase = mod ? 1 : 8; t = 0; return 1;
    case 1:   /* let the 6:00 fuse run 3 s: it must count down and beep */
        if (t < 3 * TPS) return 1;
        /* t175u: on the new Timed Mine OBJ the countdown is 30 ticks over the
         * fuse (the first one 34.8 s into 6:00, 0.97 s into 0:10, the 30th =
         * the explosion); the stock model keeps the 2 s -> 0.05 s beep curve */
        t30 = portTimedMineHarnessTicks30();
        n = portTimedMineHarnessBeeps(&b1, &bl);
        lg("mine: 6:00 fuse after 3 s remain %d beeps %d first %.3f s (%s)", r, n, b1, t30 ? "new OBJ: 30-tick countdown" : "stock model: beep curve");
        if (r > 6 * 60 * TPS - 3 * TPS + 2 || r < 6 * 60 * TPS - 3 * TPS - 20) issue("mine: 6:00 fuse not counting (remain %d after 3 s)", r);
        if (!t30 && n != 1) issue("mine: 6:00 fuse %d beep(s) in the first 3 s, want 1 (first beep ~2 s after the throw)", n);
        if (t30 && n != 0) issue("mine: 6:00 fuse %d tick(s) in the first 3 s, want 0 (tick 1 at 34.8 s)", n);
        portTimedMineHarnessPress();
        r = portTimedMineHarnessRemain(); st = portTimedMineHarnessStep();
        lg("mine: press 1 remain %d step %d (want 3:00, step 1)", r, st);
        if (st != 1 || r < 3 * 60 * TPS - 2 || r > 3 * 60 * TPS) issue("mine: press 1 gave remain %d step %d, want 3:00 step 1", r, st);
        phase = 2; t = 0; return 1;
    case 2:
        if (t < TPS) return 1;
        portTimedMineHarnessPress();
        r = portTimedMineHarnessRemain(); st = portTimedMineHarnessStep();
        lg("mine: press 2 remain %d step %d (want 0:10, step 2)", r, st);
        if (st != 2 || r < 10 * TPS - 2 || r > 10 * TPS) issue("mine: press 2 gave remain %d step %d, want 0:10 step 2", r, st);
        phase = 3; t = 0; return 1;
    case 3:
        if (firstBeepT < 0 && portTimedMineHarnessBeeps(NULL, NULL) > 0) firstBeepT = t;
        if (t < TPS) return 1;
        rem0 = r;
        portTimedMineHarnessPress();
        r = portTimedMineHarnessRemain(); st = portTimedMineHarnessStep();
        lg("mine: press 3 remain %d step %d (want unchanged, ~%d)", r, st, rem0);
        if (st != 2 || r > rem0 || r < rem0 - 2) issue("mine: press 3 changed the fuse (remain %d -> %d, step %d)", rem0, r, st);
        phase = 4; return 1;
    case 4:   /* 0:10 from press 2 (t counts from press 2) */
        if (firstBeepT < 0 && portTimedMineHarnessBeeps(NULL, NULL) > 0) firstBeepT = t;
        if (portTimedMineHarnessExploded()) {
            n = portTimedMineHarnessBeeps(&b1, &bl);
            lg("mine: exploded %.2f s after press 2, 0:10 fuse beeps %d, first %.3f s, last %.3f s", t / (f32)TPS, n, b1, bl);
            if (t < 10 * TPS - 30 || t > 10 * TPS + 30) issue("mine: exploded %.2f s after press 2, want 10 s", t / (f32)TPS);
            if (t30) {
                lg("mine: first tick %.2f s after press 2 (want ~0.97 s: the 30-tick countdown restarts on the press)", firstBeepT / (f32)TPS);
                if (n != 30) issue("mine: %d ticks in the 0:10 fuse, want exactly 30 (one per ring segment)", n);
                if (firstBeepT < 58 - 6 || firstBeepT > 58 + 6) issue("mine: first tick %.2f s after press 2, want 0.97 s", firstBeepT / (f32)TPS);
            } else {
                if (n < 15) issue("mine: only %d beeps in the 0:10 fuse (want >= 15)", n);
                lg("mine: first beep %.2f s after press 2 (want ~2 s: the curve restarts on the press)", firstBeepT / (f32)TPS);
                if (firstBeepT < 2 * TPS - 6 || firstBeepT > 2 * TPS + 6) issue("mine: first beep %.2f s after press 2, want 2 s", firstBeepT / (f32)TPS);
            }
            if (bl > 0.12f) issue("mine: last beep interval %.3f s, want <= 0.12 s", bl);
            phase = 9; finish(K.issues ? "mine failed" : "mine ok"); return 1;
        }
        if (t > 14 * TPS) { issue("mine: no explosion 14 s after press 2 (remain %d)", r); phase = 9; finish("mine no explosion"); }
        return 1;
    case 8:   /* stock fuse: the module stays out, the stock timer explodes it */
        if (portTimedMineHarnessExploded()) { issue("mine: feature off but the module exploded the mine"); phase = 9; finish("mine failed"); return 1; }
        if (t > 8 * TPS) {
            extern s32 portTimedMineHarnessStockLeft(void);
            n = portTimedMineHarnessStockLeft();
            lg("mine: stock fuse, harness mine still armed after 8 s: %d", n);
            if (n) issue("mine: stock fuse mine still armed after 8 s");
            phase = 9; finish(K.issues ? "mine failed" : "mine ok (stock fuse)"); }
        return 1;
    }
    return 1;
}

/* phase 0.4 GE_ARK_FIN59=1: the film-finale foundation. Dam start at 007, console ark_finale: Bond in room 59
 * (runtime 195) on the stock spot, facing room 60 (yaw 90), decoder drawn, objectives 3..5 done, the machine in
 * HATCH_APPROACH, the legacy flow idle. Stick forward walks him into room 60: the hatch trigger zone is logged and
 * the machine holds (package 1 not built). The slot manager binds / validates / releases a live chr and refuses a
 * dead one. Then abort to the title and start again (007): the machine, roles and legacy state must come back idle. */
#include "port_ark_finale_sm.h"

/* GM-28 (Rudi t996u): the finale specs start the way a real run does - no ark_finale. ark_gashall stands in for the
 * Facility arrival (the arrival loadout / credit, as the vent drop gives it), then Bond is set at the room-59 spot of
 * the finale corridor facing the floor hatch: the film finale arms itself (normal play, port_ark_finale_sm.c autoArm).
 * GE_ARK_CONSOLEFIN=1 keeps the old console start (dev only). */
static s32 s_stPend, s_stT;
extern void portConsoleRunLine(const char *line);
static void finStart(const char *who)
{
    const char *e = getenv("GE_ARK_CONSOLEFIN");
    if (e && e[0] == '1') { lg("%s: console start ark_finale (GE_ARK_CONSOLEFIN)", who); portConsoleRunLine("ark_finale"); return; }
    lg("%s: story start (GM-28: no ark_finale): Facility arrival, then Bond walks into the finale corridor", who);
    K.gm28Sur = 0; K.gm28SurT = 0; K.gm28ReArm = 0; K.gm28Holst = 0; K.gm28StormChk = 0; K.gm28KillT = 0; K.gm28RailKills = 0; K.gm28HostLines = 0; K.gm28LnSet = 0; K.gm28Rogue = 0; K.gm28VoidPre = 0;   /* per leg (the rogue test runs in leg 1 only) */
    portConsoleRunLine("ark_gashall");
    s_stPend = 1; s_stT = K.total;
}
static s32 s_stUsed, s_stArmed, s_stArmPh;   /* GM-28 #11 test: story starts made / armed by themselves */
static void finStoryTick(void)
{
    if (s_stPend == 2 && K.total - s_stT >= 90) {
        s_stPend = 0;
        if (facend_phase() != FACEND_PHASE_IDLE) s_stArmed++; else issue("GM-28 #11: the story start did not arm the finale (machine still IDLE, no ark_finale)");
        s_stArmPh = (s32)facend_phase();
        return;
    }
    if (s_stPend != 1 || K.total - s_stT < 30) return;
    s_stPend = 2; s_stUsed++;
    if (!placeAt(2122.6f, -6612.0f + 20.0f, -446.8f, NULL)) { issue("story start: no floor at the room-59 spot"); return; }
    face(2040.5f, -6600.0f, -446.8f);
    g_CurrentPlayer->vv_verta = 0.0f;
    if (!bondinvItemAvailable(ITEM_DOORDECODER)) issue("story start: no door decoder after the Facility arrival");
    else currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_DOORDECODER);   /* the player switches to the decoder (as finauto) */
    lg("story start: Bond in the finale corridor (room %d), machine %s", bondRoom(), facend_phase_name(facend_phase()));
}
static void finStoryInfo(s32 *used, s32 *armed, s32 *ph) { *used = s_stUsed; *armed = s_stArmed; *ph = s_stArmPh; }
static void fin59Spec(void)
{
    extern void portConsoleRunLine(const char *line);
    extern OBJECTIVESTATUS get_status_of_objective(s32 objectiveNum);
    extern void set_missionstate(s32 state);
    extern void bossRunTitleStage(void);
    f32 p[3];
    if (g_CurrentPlayer->bondhealth < 1.0f) g_CurrentPlayer->bondhealth = 1.0f;   /* 007 corridor guards: health topped up, not invincible */
    switch (K.sub) {
    case 0:
        if (K.t < 60) return;
        lg("fin59: leg %d: before ark_finale: machine %s, roles %d, legacy phase %d, resets %d",
           K.f59Leg + 1, facend_phase_name(facend_phase()), facend_roles_held(), portArkFacendPhase(), facend_restart_count());
        if (facend_phase() != FACEND_PHASE_IDLE) issue("fin59: leg %d: machine %s at level start, want IDLE", K.f59Leg + 1, facend_phase_name(facend_phase()));
        if (facend_roles_held()) issue("fin59: leg %d: %d role binding(s) survived the load", K.f59Leg + 1, facend_roles_held());
        if (portArkFacendPhase() != PORT_ARK_FE_IDLE) issue("fin59: leg %d: legacy facend phase %d at level start", K.f59Leg + 1, portArkFacendPhase());
        if (K.f59Leg == 0) K.f59Reset0 = facend_restart_count();
        else if (facend_restart_count() <= K.f59Reset0) issue("fin59: leg %d: no reset since leg 1 (%d, leg 1 %d)", K.f59Leg + 1, facend_restart_count(), K.f59Reset0);
        lg("fin59: typed ark_finale into the console");
        portConsoleRunLine("ark_finale");
        K.sub = 1; K.t = 0; return;
    case 1: {
        f32 sx, sz, d, th; s32 i;
        if (K.t < 90) return;
        bondAuth(p);
        sx = (f32)(ARK_AX + ARK_FA * (FACEND_SPAWN_STOCK_X - ARK_FSX)); sz = (f32)(ARK_AZ + ARK_FA * (FACEND_SPAWN_STOCK_Z - ARK_FSZ));
        d = sqrtf((p[0] - sx) * (p[0] - sx) + (p[2] - sz) * (p[2] - sz));
        th = g_CurrentPlayer->vv_theta;
        lg("fin59: Bond %.1f %.1f %.1f room %d theta %.1f, %.1f auth from the room-59 spot (%.1f %.1f), weapon %d, machine %s",
           p[0], p[1], p[2], bondRoom(), th, d, sx, sz, (s32)getCurrentPlayerWeaponId(GUNRIGHT), facend_phase_name(facend_phase()));
        if (bondRoom() != FACEND_ROOM_SPAWN) issue("fin59: Bond in room %d, want %d (room 59)", bondRoom(), FACEND_ROOM_SPAWN);
        if (d > 6.0f) issue("fin59: Bond %.1f auth from the room-59 spot", d);
        if (fabsf(th - FACEND_SPAWN_YAW) > 3.0f) issue("fin59: theta %.1f, want %.0f (facing room 60)", th, FACEND_SPAWN_YAW);
        if (getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_DOORDECODER) issue("fin59: weapon %d in hand, want the door decoder", (s32)getCurrentPlayerWeaponId(GUNRIGHT));
        for (i = 3; i <= 5; i++) if (get_status_of_objective(i) != OBJECTIVESTATUS_COMPLETE) issue("fin59: objective %d not complete after ark_finale", i);
        if (facend_phase() != FACEND_PHASE_HATCH_APPROACH) issue("fin59: machine %s after ark_finale, want HATCH_APPROACH", facend_phase_name(facend_phase()));
        if (portArkFacendPhase() != PORT_ARK_FE_IDLE) issue("fin59: legacy facend phase %d after ark_finale", portArkFacendPhase());
        shot(K.f59Leg ? "fin59_start_leg2" : "fin59_start");
        K.sub = 2; K.t = 0; return; }
    case 2:   /* stick forward: west through portal 76 into room 60 */
        if (shotBusy()) return;
        g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 60;
        if (bondRoom() == FACEND_ROOM_HATCH && K.t > 20) {
            g_PortGotoActive = 0; g_PortGotoStickY = 0;
            bondAuth(p);
            lg("fin59: in room 60 after %d ticks at %.1f %.1f %.1f, hatch zone %d, machine %s", K.t, p[0], p[1], p[2], facend_hatch_zone_reached(), facend_phase_name(facend_phase()));
            K.sub = 3; K.t = 0; return;
        }
        if (K.t > 8 * TPS) { g_PortGotoActive = 0; bondAuth(p); issue("fin59: Bond did not reach room 60 in 8 s (room %d, %.1f %.1f)", bondRoom(), p[0], p[2]); K.sub = 3; K.t = 0; }
        return;
    case 3: {
        s32 i, bound = 0, slot, held0 = facend_roles_held();   /* package 1 holds alec + scientist from ark_finale on */
        if (K.t < 30) return;
        if (!facend_hatch_zone_reached()) issue("fin59: the hatch trigger zone was not reached");
        if (facend_phase() != FACEND_PHASE_HATCH_APPROACH) issue("fin59: machine %s after room 60, want HATCH_APPROACH (the vent scene runs)", facend_phase_name(facend_phase()));
        if (facend_set_phase((FacendPhase)FACEND_PHASE_COUNT, "fin59 out-of-range check (every package is built now)")) issue("fin59: the machine entered an out-of-range phase");
        for (i = 0; i < g_NumChrSlots && !bound; i++) {   /* slot manager: bind a live chr, read it back, refuse a second role, release */
            ChrRecord *c = &g_ChrSlots[i];
            if (!facend_chr_live(c)) continue;
            bound = 1;
            if (!facend_role_bind(FACEND_ROLE_STORM_0, c, "fin59 self-test")) issue("fin59: slots: bind of live chr 0x%x refused", (u32)(u16)c->chrnum);
            else {
                if (facend_role_chr(FACEND_ROLE_STORM_0) != c || facend_role_chrnum(FACEND_ROLE_STORM_0) != c->chrnum) issue("fin59: slots: role read-back wrong");
                if (facend_role_bind((FacendRole)(FACEND_ROLE_STORM_0 + 1), c, "fin59 double bind")) issue("fin59: slots: one chr bound to two roles");
                facend_role_release(FACEND_ROLE_STORM_0, "fin59 self-test");
                if (facend_role_chr(FACEND_ROLE_STORM_0)) issue("fin59: slots: released role still answers");
            }
        }
        for (i = 0; i < g_NumChrSlots; i++) {   /* a corpse / removed record must be refused */
            ChrRecord *c = &g_ChrSlots[i];
            if (c->model && c->prop && !facend_chr_live(c)) {
                if (facend_role_bind(FACEND_ROLE_STORM_LAST, c, "fin59 corpse check")) issue("fin59: slots: dead chr 0x%x was bound", (u32)(u16)c->chrnum);
                else lg("fin59: slots: dead chr 0x%x refused", (u32)(u16)c->chrnum);
                break;
            }
        }
        slot = facend_slot_claimable();
        lg("fin59: slots: live chr %s, first claimable slot %d of %d, roles held %d", bound ? "found" : "NONE", slot, g_NumChrSlots, facend_roles_held());
        if (!bound) issue("fin59: slots: no live chr to test with");
        if (facend_roles_held() != held0) issue("fin59: slots: %d role(s) held after the self-test, %d before", facend_roles_held(), held0);
        {   char b[400]; if (facend_state_text(b, (s32)sizeof b)) lg("%s", b); }
        if (K.f59Leg >= 1) { finish("fin59 ok"); return; }
        /* one bound role on purpose: the restart must clear it */
        for (i = 0; i < g_NumChrSlots; i++) if (facend_chr_live(&g_ChrSlots[i]) && facend_role_bind(FACEND_ROLE_ALEC, &g_ChrSlots[i], "fin59 restart probe")) break;
        lg("fin59: leg 1 done (machine %s, roles held %d), abort to the title (as the watch's Abort)", facend_phase_name(facend_phase()), facend_roles_held());
        set_missionstate(0); musAbortCheck();
        bossRunTitleStage();
        mission_failed_or_aborted = TRUE;
        K.f59Leg++; K.rstLeg++; K.rstCalls = 0;
        next(P_RSTWAIT);
        return; }
    }
}

/* Package 1 GE_ARK_FINP1=1 (FINALE_SPEC 1.6): 007, Dam start, ark_finale (room 59). Leg 1: walk into room 60, the
 * vent hatch opens, Alec climbs out, HATCH_APPROACH -> ALEC_LAB_SCIENTIST (he shoots the scientist) -> WAIT_DECODER
 * (he waits at the decoder door), Bond walks into room 61, abort to the title. Leg 2: full reset checked (IDLE, 0
 * roles, hatch closed + unarmed), ark_finale, the scientist dies to a player-attributed hit first (What-If 1), walk
 * into room 60: Alec's line, straight on to WAIT_DECODER, he reaches the door. Bond is not invincible (health topped). */
#include "port_ark_fin_hatch.h"
#include "port_ark_fin_p1.h"
static void p1Mark(s32 k, const char *what) { K.p1Mark[k] = K.total - K.p1T0; lg("finp1: leg %d: %s at %.2f s", K.p1Leg + 1, what, K.p1Mark[k] / (f32)TPS); }
static void finp1Spec(void)
{
    finStoryTick();
    extern void portConsoleRunLine(const char *line);
    extern void set_missionstate(s32 state);
    extern void bossRunTitleStage(void);
    FacendP1Info q;
    f32 p[3], cx, cy, cz;
    char st[480];
    if (g_CurrentPlayer->bondhealth < 1.0f) g_CurrentPlayer->bondhealth = 1.0f;
    facend_p1_info(&q);
    if (K.t > 0 && K.sub >= 2 && (K.t % (5 * TPS)) == 0 && facend_state_text(st, (s32)sizeof st))
        lg("finp1: t %d %s | alec stage %d room %d at %.1f %.1f %.1f, sci bound %d dead %d byAlec %d", K.t, st, q.alecStage, q.alecRoom, q.alecX, q.alecY, q.alecZ, q.sciBound, q.sciDead, q.sciByAlec);
    switch (K.sub) {
    case 0:
        if (K.t < 60) return;
        lg("finp1: leg %d: level start: machine %s, roles %d, hatch armed %d state %d open %.2f, legacy %d, resets %d", K.p1Leg + 1, facend_phase_name(facend_phase()),
           facend_roles_held(), facend_hatch_armed(), facend_hatch_state(), facend_hatch_open_frac(), portArkFacendPhase(), facend_restart_count());
        if (facend_phase() != FACEND_PHASE_IDLE) issue("finp1: leg %d: machine %s at level start, want IDLE", K.p1Leg + 1, facend_phase_name(facend_phase()));
        if (facend_roles_held()) issue("finp1: leg %d: %d role(s) survived the load", K.p1Leg + 1, facend_roles_held());
        if (facend_hatch_armed() || facend_hatch_state() != 0 || facend_hatch_open_frac() != 0.0f) issue("finp1: leg %d: hatch not reset (armed %d state %d open %.2f)", K.p1Leg + 1, facend_hatch_armed(), facend_hatch_state(), facend_hatch_open_frac());
        if (q.armed || q.alecStage) issue("finp1: leg %d: package-1 state survived the load (armed %d stage %d)", K.p1Leg + 1, q.armed, q.alecStage);
        if (K.p1Leg == 0) K.p1Reset0 = facend_restart_count();
        else if (facend_restart_count() <= K.p1Reset0) issue("finp1: leg %d: no reset since leg 1", K.p1Leg + 1);
        finStart("finp1");
        K.p1T0 = K.total;
        K.sub = 1; K.t = 0; return;
    case 1:
        if (K.t < 90) return;
        lg("finp1: after ark_finale: machine %s, roles %d (alec 0x%x sci 0x%x), hatch armed %d, guards cleared %d, Bond room %d",
           facend_phase_name(facend_phase()), facend_roles_held(), (u32)facend_role_chrnum(FACEND_ROLE_ALEC), (u32)facend_role_chrnum(FACEND_ROLE_SCIENTIST), facend_hatch_armed(), q.guardsCleared, bondRoom());
        if (facend_phase() != FACEND_PHASE_HATCH_APPROACH) issue("finp1: machine %s after ark_finale, want HATCH_APPROACH", facend_phase_name(facend_phase()));
        if (!facend_hatch_armed() || facend_hatch_state() != 0) issue("finp1: hatch not armed closed after ark_finale (armed %d state %d)", facend_hatch_armed(), facend_hatch_state());
        if (facend_role_chrnum(FACEND_ROLE_ALEC) < 0) issue("finp1: no Alec role after ark_finale");
        if (facend_role_chrnum(FACEND_ROLE_SCIENTIST) < 0) issue("finp1: no scientist role after ark_finale");
        {   /* GM-6: Alec already waits down in the room-60 shaft (frozen at the climb's first pose) while the grate is closed */
            f32 hx, hy, hz;
            if (q.alecRoom != FACEND_ROOM(60)) issue("finp1: Alec in room %d after ark_finale, want waiting in the room-60 shaft", q.alecRoom);
            else if (facend_hatch_centre(&hx, &hy, &hz) && (q.alecY > hy - 10.0f || fabsf(q.alecX - hx) > 2.0f || fabsf(q.alecZ - hz) > 2.0f))
                issue("finp1: Alec at %.1f %.1f %.1f, want down in the shaft under %.1f %.1f %.1f", q.alecX, q.alecY, q.alecZ, hx, hy, hz);
            else lg("finp1: Alec waits in the shaft at %.1f %.1f %.1f (floor %.1f, %.1f below)", q.alecX, q.alecY, q.alecZ, hy, hy - q.alecY);
        }
        if (K.p1Leg == 1) {   /* What-If 1: Bond was first */
            if (!facend_p1_test_bond_kills_scientist()) issue("finp1: What-If: no scientist to shoot");
            lg("finp1: What-If leg: the scientist is down before Alec is out (sci role %d)", facend_role_chrnum(FACEND_ROLE_SCIENTIST));
        }
        K.sub = 2; K.t = 0; return;
    case 2:   /* stick forward: west into room 60 */
        g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 60;
        if (bondRoom() == FACEND_ROOM_HATCH && K.t > 20) {
            g_PortGotoActive = 0; g_PortGotoStickY = 0;
            bondAuth(p); p1Mark(0, "Bond in room 60");
            lg("finp1: Bond in room 60 at %.1f %.1f %.1f", p[0], p[1], p[2]);
            K.sub = 3; K.t = 0; return;
        }
        if (K.t > 8 * TPS) { g_PortGotoActive = 0; issue("finp1: Bond did not reach room 60 in 8 s (room %d)", bondRoom()); K.sub = 3; K.t = 0; }
        return;
    case 3:   /* look down at the vent; the lift / slide; the climb (GE_ARK_RECVIEW: a flatter view down the corridor to room 61 for the clip) */
        if (facend_hatch_centre(&cx, &cy, &cz)) { static s32 rv = -1; if (rv < 0) rv = getenv("GE_ARK_RECVIEW") != NULL; if (rv) face(cx - 22.0f, cy + 2.0f, cz); else face(cx, cy - 6.0f, cz); }
        if (facend_hatch_state() >= 1 && !K.p1Mark[1]) p1Mark(1, "hatch opening");
        if (facend_hatch_state() == 2 && !K.p1Mark[2]) { p1Mark(2, "hatch open"); }
        if (q.climbing && !K.p1Mark[3]) p1Mark(3, "Alec climbing");
        if (q.climbing && K.p1Leg == 0 && !shotBusy() && K.midShot < 4 && q.climbTicks >= 50 + K.midShot * 50) { char nm[40]; snprintf(nm, sizeof nm, "finp1_climb_%d", q.climbTicks); K.midShot++; shot(nm);
            lg("finp1: climb t %d: Alec %.1f %.1f %.1f room %d", q.climbTicks, q.alecX, q.alecY, q.alecZ, q.alecRoom); }
        if (facend_phase() != FACEND_PHASE_HATCH_APPROACH) {
            { static s32 recHold; if (getenv("GE_ARK_RECVIEW") && K.p1Leg == 0 && recHold < 3 * TPS) { recHold++; return; } }   /* clip: Alec walks on down the corridor */
            p1Mark(4, facend_phase_name(facend_phase()));
            if (!K.p1Mark[2]) issue("finp1: left HATCH_APPROACH before the hatch was open");
            if (!q.climbDone) issue("finp1: left HATCH_APPROACH before Alec's climb was done");
            if (facend_hatch_state() != 2 || facend_hatch_slide() < 1.0f) issue("finp1: hatch state %d slide %.2f after the climb, want open (lid on the east tile)", facend_hatch_state(), facend_hatch_slide());
            K.sub = 4; K.t = 0; return;
        }
        if (K.t > 12 * TPS) { issue("finp1: still HATCH_APPROACH 12 s after room 60 (hatch %d %.2f, alec stage %d climb %d)", facend_hatch_state(), facend_hatch_open_frac(), q.alecStage, q.climbTicks); K.sub = 4; K.t = 0; }
        return;
    case 4:   /* ALEC_LAB_SCIENTIST -> WAIT_DECODER */
        if (shotBusy()) return;
        if (facend_phase() == FACEND_PHASE_WAIT_DECODER) {
            p1Mark(5, "WAIT_DECODER");
            lg("finp1: lab result: sci dead %d byAlec %d byOther %d, line %d, door opened %d, assists %d, forced %d", q.sciDead, q.sciByAlec, q.sciByOther, q.beatLine, q.doorOpened, q.labAssist, q.labForced);
            if (K.p1Leg == 0) {
                if (!q.sciByAlec) issue("finp1: the scientist was not shot by Alec");
                if (facend_role_chrnum(FACEND_ROLE_SCIENTIST) >= 0) issue("finp1: the scientist role is still live");
                if (q.beatLine) issue("finp1: the What-If line was shown in the normal leg");
                if (q.labForced) issue("finp1: the lab shot needed the forced fallback (no round from the stand)");
                /* GM-21 (t902u): the lab shot from the stand, quick, never a kneel */
                lg("finp1: GM-21 lab shot: doorway -> scientist down %d ticks (%.2f s), standing rounds %d, forced %d, kneel ticks %d", q.reactTicks, q.reactTicks / (f32)TPS, q.standShots, q.labForced, q.kneelTicks);
                if (q.kneelTicks) issue("finp1: Alec knelt for %d tick(s) in the lab beat, want the shot from the stand", q.kneelTicks);
                if (q.reactTicks < 0 || q.reactTicks > FACEND_P1_SHOT_WAIT + 12) issue("finp1: the lab shot took %d ticks from the doorway, want <= %d", q.reactTicks, FACEND_P1_SHOT_WAIT + 12);
                if (K.p1Mark[5] - K.p1Mark[4] > 5 * TPS) issue("finp1: ALEC_LAB_SCIENTIST took %.2f s, want <= 5 s (quick reaction)", (K.p1Mark[5] - K.p1Mark[4]) / (f32)TPS);
            } else {
                if (!q.beatLine && !q.beatPending) issue("finp1: What-If: Alec's line was neither shown nor queued");
                if (q.sciByAlec) issue("finp1: What-If: the scientist counted as Alec's");
                if (K.p1Mark[5] - K.p1Mark[4] > 2 * TPS) issue("finp1: What-If: ALEC_LAB_SCIENTIST held %.1f s, want straight on", (K.p1Mark[5] - K.p1Mark[4]) / (f32)TPS);
            }
            K.sub = 5; K.t = 0; return;
        }
        if (facend_phase() != FACEND_PHASE_ALEC_LAB_SCIENTIST) { issue("finp1: machine %s, want ALEC_LAB_SCIENTIST / WAIT_DECODER", facend_phase_name(facend_phase())); K.sub = 5; K.t = 0; return; }
        if (K.t > 50 * TPS) { issue("finp1: ALEC_LAB_SCIENTIST did not end in 50 s"); K.sub = 5; K.t = 0; }
        return;
    case 5:   /* Alec at the decoder door */
        if (q.waitReached) {
            p1Mark(6, "Alec at the decoder door");
            lg("finp1: Alec waits at %.1f %.1f %.1f room %d, %.1f auth from the wait spot", q.alecX, q.alecY, q.alecZ, q.alecRoom, q.alecWaitDist);
            if (q.alecWaitDist > 10.0f) issue("finp1: Alec %.1f auth from the wait spot", q.alecWaitDist);
            if (q.alecRoom != FACEND_ROOM(61)) issue("finp1: Alec waits in room %d, want room 61 (%d)", q.alecRoom, FACEND_ROOM(61));
            if (facend_role_chrnum(FACEND_ROLE_ALEC) < 0) issue("finp1: Alec role lost");
            if (K.p1Leg == 0) {   /* GM-21: off straight from the stand after the shot */
                lg("finp1: GM-21 run-off: %d ticks from the shot to the run, kneel ticks %d", q.runOffTicks, q.kneelTicks);
                if (q.runOffTicks < 0 || q.runOffTicks > 10) issue("finp1: Alec took %d ticks to run off after the lab shot, want <= 10 (straight from the stand)", q.runOffTicks);
                if (q.kneelTicks) issue("finp1: Alec knelt for %d tick(s) around the lab shot", q.kneelTicks);
            }
            frPlan(1928.0f, -6612.0f, -512.0f);
            K.sub = 6; K.t = 0; return;
        }
        if (K.t > 20 * TPS) { issue("finp1: Alec did not reach the decoder door in 20 s (stage %d, %.1f %.1f)", q.alecStage, q.alecX, q.alecZ); K.sub = 7; K.t = 0; }
        return;
    case 6: {   /* Bond walks into room 61 (waypoints), looks at Alec */
        f32 d = 0;
        if (K.frI < K.frN) {
            /* GM-6: Alec waits beside the decoder door, right on the stock route's last leg (pad 467 -> 466): pass him on the door side */
            f32 tx = K.frPt[K.frI][0], tz = K.frPt[K.frI][1], b[3], ux, uz, l, t, ex, ez;
            bondAuth(b); ux = tx - b[0]; uz = tz - b[2]; l = sqrtf(ux * ux + uz * uz);
            if (l > 1.0f && q.alecRoom == FACEND_ROOM(61)) {
                ux /= l; uz /= l; t = (q.alecX - b[0]) * ux + (q.alecZ - b[2]) * uz;
                ex = q.alecX - (b[0] + ux * t); ez = q.alecZ - (b[2] + uz * t);
                if (t > 0.0f && t < l && ex * ex + ez * ez < 12.0f * 12.0f) { tx = q.alecX; tz = q.alecZ + 17.0f; }   /* +z: the corridor side, away from the door wall */
            }
            d = frSteer(tx, tz, 1);
            if (tx == K.frPt[K.frI][0] && tz == K.frPt[K.frI][1] && d < (K.frI == K.frN - 1 ? 8.0f : 12.0f)) K.frI++;
        }
        if (K.frI >= K.frN || K.t > 15 * TPS) {
            g_PortGotoActive = 0; g_PortGotoStickY = 0;
            bondAuth(p); lg("finp1: Bond at %.1f %.1f room %d (point %d/%d)", p[0], p[2], bondRoom(), K.frI, K.frN);
            if (K.frI < K.frN) lg("finp1: note: Bond's walk to room 61 timed out (screenshot from where he stands)");
            K.sub = 7; K.t = 0;
        }
        return; }
    case 7:
        face(q.alecX, q.alecY + 12.0f, q.alecZ);
        if (KX(20) && K.p1Leg == 0) shot("finp1_alec_wait");
        if (K.t < 60 || shotBusy()) return;
        facend_p1_info(&q);
        if (q.alecWaitDist > 12.0f) {   /* he walks back when nudged off; give him 3 s */
            if (K.t < 60 + 3 * TPS) return;
            if (q.bState == 2 && K.t < 60 + 12 * TPS) return;   /* GM-25: the companion walks with Bond (Bond off the door) - he comes back with him */
            issue("finp1: Alec left the wait spot (%.1f auth)", q.alecWaitDist);
        }
        if (facend_phase() != FACEND_PHASE_WAIT_DECODER) issue("finp1: machine %s at the end, want WAIT_DECODER", facend_phase_name(facend_phase()));
        {   /* GM-21 (t903u): "For England, James." then "For England, Alec." as Alec comes out of the shaft */
            s32 gap = q.engAt[1] - q.engAt[0];
            lg("finp1: GM-21 England: lines %d, Alec's at t %d, Bond's at t %d (gap %d ticks), on screen %d / %d ticks, What-If line shown %d queued %d",
               q.engN, q.engAt[0], q.engAt[1], gap, q.engShown[0], q.engShown[1], q.beatLine, q.beatPending);
            if (q.engN != 3) issue("finp1: the England exchange did not finish (%d of 2 lines + hold)", q.engN);
            else {
                if (q.engAt[0] <= 0 || gap < FACEND_P1_ENG_GAP - 5 || gap > FACEND_P1_ENG_GAP + 15) issue("finp1: England lines out of order / timing (Alec t %d, Bond t %d, gap %d, want %d)", q.engAt[0], q.engAt[1], gap, FACEND_P1_ENG_GAP);
                if (q.engShown[0] < FACEND_P1_ENG_GAP - 10) issue("finp1: \"For England, James.\" was on screen only %d ticks (cut by another line?)", q.engShown[0]);
                if (q.engShown[1] < 90) issue("finp1: \"For England, Alec.\" was on screen only %d ticks (cut by another line?)", q.engShown[1]);
            }
            if (K.p1Leg == 1 && (!q.beatLine || q.beatPending)) issue("finp1: What-If: \"You beat me to it\" not shown after the England exchange (shown %d, still queued %d)", q.beatLine, q.beatPending);
            if (K.p1Leg == 0 && (q.beatLine || q.beatPending)) issue("finp1: the What-If line came up in the normal leg");
        }
        if (facend_state_text(st, (s32)sizeof st)) lg("%s", st);
        if (K.p1Leg >= 1) { finish("finp1 ok"); return; }
        if (!K.finbelt) { K.sub = 8; K.t = 0; K.p1Held0 = 0; return; }   /* GM-25: the companion check */
        /* fallthrough */
    case 8:
        if (K.sub == 8 && !K.finbelt) {   /* GM-25 (Rudi t914u): Alec engages a guard Bond brought along, says his line once, back to the door */
            static s32 bk0, bLure2, bDone, bEng0, bLureT, bRelures;
            face(q.alecX, q.alecY + 12.0f, q.alecZ);
            facend_p1_info(&q);
            if (!K.p1Held0) { K.p1Held0 = 1; bk0 = q.bKills; bLure2 = 0; bDone = 0; bEng0 = q.bEngages; bLureT = K.t; bRelures = 0; if (!facend_p1_test_buddy_lure(0)) issue("finp1: GM-25: no hostile soldier for the companion check"); }
            /* the guard stands where Alec has no line to him: Bond "brings him" a step further (the next spot) */
            if (q.bEngages == bEng0 && q.bState == 0 && K.t - bLureT > 40 && bRelures < 10) { bRelures++; bLureT = K.t; lg("finp1: GM-25 companion: no engagement 40 ticks after the lure - the guard comes to the next spot (%d)", bRelures); facend_p1_test_buddy_lure(bLure2 ? 1 : 0); }
            if (q.bEngages != bEng0 && bEng0 >= 0) { lg("finp1: GM-25 companion: Alec engages %.2f s after the guard came in view", (K.t - bLureT) / (f32)TPS); bEng0 = -1; bLureT = K.t; }
            if (!bLure2 && q.bKills > bk0) {
                lg("finp1: GM-25 companion: guard 1 down %.2f s after the lure: engages %d kills %d forced %d rounds %d straight %d lines %d", K.t / (f32)TPS, q.bEngages, q.bKills, q.bForced, q.bRounds, q.bHits, q.bLines);
                if (q.bLines != 1) issue("finp1: GM-25: Alec said %d companion line(s) on the first guard, want 1", q.bLines);
                if (q.bForced) issue("finp1: GM-25: the first companion kill needed the forced fallback");
                if (K.t - bLureT > 6 * TPS) issue("finp1: GM-25: the first companion kill took %.1f s from the engagement, want <= 6 s", (K.t - bLureT) / (f32)TPS);
                bLure2 = K.t; bEng0 = q.bEngages; bLureT = K.t; if (!facend_p1_test_buddy_lure(1)) issue("finp1: GM-25: no second hostile soldier");
                shot("finp1_buddy_kill1");
            }
            if (bLure2 && !bDone && q.bKills > bk0 + 1) {
                bDone = K.t;
                lg("finp1: GM-25 companion: guard 2 down %.2f s after his lure, lines %d (debounced), forced %d", (K.t - bLure2) / (f32)TPS, q.bLines, q.bForced);
                if (q.bLines != 1) issue("finp1: GM-25: %d companion lines for two guards in a row, want 1 (debounce)", q.bLines);
            }
            if (bDone && K.t - bDone > 30 && q.alecWaitDist < 12.0f && q.bState == 0) {
                lg("finp1: GM-25 companion: Alec back at the decoder door %.2f s after the second kill (%.1f off)", (K.t - bDone) / (f32)TPS, q.alecWaitDist);
                K.p1Held0 = 2;
            }
            if (K.p1Held0 != 2 && K.t < 40 * TPS) return;
            if (K.p1Held0 != 2) issue("finp1: GM-25: companion check incomplete after 40 s (kills %d of 2, lines %d, state %d, wait dist %.1f)", q.bKills - bk0, q.bLines, q.bState, q.alecWaitDist);
            if (facend_phase() != FACEND_PHASE_WAIT_DECODER) issue("finp1: GM-25: machine %s after the companion check, want WAIT_DECODER", facend_phase_name(facend_phase()));
        }
        lg("finp1: leg 1 done (machine %s, roles %d, hatch %d), abort to the title", facend_phase_name(facend_phase()), facend_roles_held(), facend_hatch_state());
        set_missionstate(0); musAbortCheck();
        bossRunTitleStage();
        mission_failed_or_aborted = TRUE;
        memset(K.p1Mark, 0, sizeof K.p1Mark);
        K.p1Leg++; K.rstLeg++; K.rstCalls = 0;
        next(P_RSTWAIT);
        return;
    }
}

/* Package 2 GE_ARK_FINP2=1 (FINALE_SPEC 2.8): 007, Dam start, ark_finale (room 59), package 1 as in finp1 (room 60, the
 * vent, the scientist, Alec at the decoder door). Then pad input like a player: Bond walks to the decoder door, fires the
 * decoder (Z), walks in. Leg 1: both inside -> SEAL_AND_SPRINT (door shut + locked, alarm, beat), Alec sprints the green
 * path (landing U-turn, foot of the stairs, south), BALCONY_AMBUSH at the green circle, prop 69, both room-65 guards out,
 * Alec's one round per guard (GM-18: railing guard 2 first, then stairs guard 1), guard 1 down the stairs, guard 2 over the railing onto the hall floor,
 * Alec in cover in the rear third of the tanks; abort to the title. Leg 2 (What-If): full reset checked, Bond opens the
 * door and waits in room 61 (Alec calls him, nothing seals), then walks in; Bond kills both guards himself once they are
 * out (player-attributed hits); zero stalls, Alec still in cover. Bond is not invincible (health topped). */
#include "port_ark_fin_p2.h"
#include "port_ark_fin_p3.h"
#include "port_ark_fin_p4.h"
#include "port_ark_fin_p4geo.h"
#include "port_ark_fin_gun.h"
#include "port_ark_fin_decals.h"
#include "port_ark_fin_dec.h"
/* GM-28 (Rudi t996u): one assertion line per Rudi point the spec exercised - "GM-28 TEST #n <what>: PASS | FAIL (...)";
 * a FAIL is an issue. Points the spec did not reach say "n/a". */
#define GM28_OURU_RUN_MIN 1.2f   /* auth per tick: Ourumov's mean speed on his way down (a walk is far below - set from the gm28 runs) */
#define GM28_ALEC_GAP_MAX 150   /* ticks (2.5 s): the longest pause between Alec's rounds while he has a live target */
static void gm28Line(s32 n, const char *what, s32 run, s32 ok, const char *fmt, ...)
{
    char b[256]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    lg("GM-28 TEST #%d %s: %s (%s)", n, what, !run ? "n/a" : ok ? "PASS" : "FAIL", b);
    if (run && !ok) issue("GM-28 TEST #%d %s FAILED (%s)", n, what, b);
}
/* a point left OPEN after the 2 fix loops (GM-28 rule): the line says FAIL (OPEN ISSUE) and is not counted */
static void gm28Open(s32 n, const char *what, s32 run, s32 ok, const char *fmt, ...)
{
    char b[256]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    lg("GM-28 TEST #%d %s: %s (%s)", n, what, !run ? "n/a" : ok ? "PASS" : "FAIL (OPEN ISSUE, not counted)", b);
}
/* GM-28 #16 (Rudi t1003u): Alec takes both room-65 guards on the run - never stationary while engaging them, every
 * round fired on the run, both dead before he reaches cover (3-4 hits each stays #2 / finp2) */
static void gm28RunGun(const FacendP2Info *r2)
{
    s32 kmx = r2->killT[0] > r2->killT[1] ? r2->killT[0] : r2->killT[1];
    gm28Line(16, "Alec shoots both room-65 guards on the run (no stop), both dead before cover", r2->rfOn && r2->killer[0] == 1 && r2->killer[1] == 1,
             r2->rfShotsStill == 0 && r2->rfStillMax <= FACEND_P2_RF_STILL_MAX && r2->rfShots > 0 && r2->dead[0] && r2->dead[1] && r2->coverT > 0 && kmx < r2->coverT,
             "early out %d, engaged %d ticks, rounds on the run %d (standing %d), still ticks %d (longest %d frames, limit %d), kills at %d / %d, cover at %d, lane loops %d",
             r2->earlyOut, r2->rfEngT, r2->rfShots - r2->rfShotsStill, r2->rfShotsStill, r2->rfStill, r2->rfStillMax, FACEND_P2_RF_STILL_MAX, r2->killT[0], r2->killT[1], r2->coverT, r2->rfLoops);
}
static void gm28Tests(void)
{
    extern void portArkAlecKillHits(s32 *kills, s32 *minHits, s32 *maxHits, s32 *oneShots);
    extern s32 portArkDoorRestartMax(void);
    s32 et = 0, er = 0, eg = 0, ep = 0, kn = 0, kmin = 0, kmax = 0, k1 = 0, su = 0, sa = 0, sp = 0, pre;
    FacendP4Info i; FacendSquadInfo sq;
    facend_alec_fire_info(&et, &er, &eg, &ep);
    portArkAlecKillHits(&kn, &kmin, &kmax, &k1);
    finStoryInfo(&su, &sa, &sp);
    facend_p4_info(&i); facend_squad_info(&sq);
    pre = K.gm28Rogue ? K.gm28VoidPre : i.gateVoided;
    gm28Open(1, "Alec fires continuously", et >= 60, eg <= GM28_ALEC_GAP_MAX, "engaged %d ticks, %d rounds, longest pause %d ticks (limit %d, phase %s)", et, er, eg, GM28_ALEC_GAP_MAX, facend_phase_name((FacendPhase)ep));
    gm28Line(2, "a guard takes 3-4 Alec hits", kn > 0, !k1 && kmax <= 4, "%d kills, hits %d..%d, one-shot kills %d", kn, kmin, kmax, k1);
    gm28Line(5, "line-up guards face Bond in the hold", i.offAimSamples > 0, i.offAimMax < 2, "%d samples, most looking away at once %d", i.offAimSamples, i.offAimMax);
    if (K.gm28LnSet) gm28Line(6, "catwalk men in one line", 1, K.gm28LnMen >= 6 && K.gm28LnOff <= 6.0f && (K.gm28LnMen < 2 || K.gm28LnGap >= 20.0f), "at DONE (before the button): %d men, worst offset %.1f, closest pair %.1f", K.gm28LnMen, K.gm28LnOff, K.gm28LnGap);
    else gm28Line(6, "catwalk men in one line", i.blasted && sq.lineZ != 0.0f && i.stage >= 4, sq.lineMen >= 6 && sq.lineOff <= 6.0f && (sq.lineMen < 2 || sq.lineMinGap >= 20.0f), "%d men, worst offset %.1f, closest pair %.1f", sq.lineMen, sq.lineOff, sq.lineMinGap);
    gm28Line(7, "doors open with one sound", 1, portArkDoorRestartMax() <= 2, "most (re)starts of one door within 1 s: %d", portArkDoorRestartMax());
    gm28Line(8, "nervous soldier fires, Ourumov turns smoothly, shoots, turns back", i.executed && (i.nervSaw || i.nervRounds > 0), i.nervRounds >= 1 && !i.nervHitTank && i.turnMaxStep <= FACEND_P4_TURN_STEP + 0.001f && i.backDone, "nervous rounds %d, hits on Bond %d, max step %.3f, back %d", i.nervRounds, i.nervBondHits, i.turnMaxStep, i.backDone);
    gm28Line(9, "nobody shoots Bond before the button (but the nervous soldier)", i.entered || facend_phase() >= FACEND_PHASE_SEAL_AND_SPRINT, i.voidRunMax <= 1 && !i.volley, "no round reached Bond: %d attempt(s) voided before the rogue test by %d soldier(s), most in a row %d (1 = locked at his first), volley %d", pre, i.voidChrs, i.voidRunMax, i.volley);
    gm28Line(10, "a rogue shooter is shot by Ourumov", K.gm28Rogue > 0 && (i.rogueSaw || i.gateVoided - pre > 0), i.exDone >= 1, "voids %d, executions %d", i.gateVoided - pre, i.exDone);
    gm28Line(12, "railing guns half on Alec, half on Bond (t997u Q2)", i.splitSamples > 0, i.splitBad * 10 <= i.splitSamples, "%d samples, %d off the split (<= 10%% allowed: men dying / stepping on)", i.splitSamples, i.splitBad);
    gm28Line(13, "Alec gives up when Ourumov is down in the hall (t1016u)", i.sur, i.surWhy == 3,
             "why %s, %d ticks after Ourumov started down, railing %d at the surrender", i.surWhy == 3 ? "Ourumov down" : i.surWhy == 4 ? "timeout" : "old trigger", i.ouruDownT ? i.ouruDownT - i.ouruRunStartT : -1, i.surRail);
    gm28Line(14, "countdown only once Ourumov is at Alec", i.hostage, i.ouruReach && i.hostAfterReach && K.gm28HostLines == 0, "reached %d (%.1f), lines before %d", i.ouruReach, i.ouruReachD, K.gm28HostLines);
    gm28Line(15, K.p4Armed ? "5 s weapon window: still armed -> Alec shot, mission failed (t1016u)" : "5 s weapon window: unarmed inside it -> the finale goes on (t1016u)", i.unarmStartT > 0,
             K.p4Armed ? (i.armedFail && i.bondKilled && i.armedFailT - i.unarmStartT >= FACEND_P4_UNARMED_GRACE - 2 && i.armedFailT - i.unarmStartT <= FACEND_P4_UNARMED_GRACE + 20)
                       : (!i.armedFail && i.unarmDoneT >= 0 && i.unarmDoneT < FACEND_P4_UNARMED_GRACE && (K.gm28ReArm || i.unarmTicks > 0)),
             "window from clock %d, unarmed at +%d, armed fail %d at +%d (limit %d), Bond dead %d, unarmed ticks %d, DONE reached %d", i.unarmStartT, i.unarmDoneT, i.armedFail,
             i.armedFail ? i.armedFailT - i.unarmStartT : -1, FACEND_P4_UNARMED_GRACE, i.bondKilled, i.unarmTicks, K.gm28ReArm);
    {   FacendP3Info o3; FacendBombInfo bb; f32 gate = 0.5f * TPS;
        facend_p3_info(&o3); facend_bomb_info(&bb);
        gm28Line(17, K.p4NoSur ? "the glass room keeps sending jumpers - Bond's kills too (t1016u / t1017u)" : "the glass room keeps sending jumpers on every kill (t1016u / t1017u)", o3.respawnOwed > 0,
                 o3.respawns >= 1 && o3.respawnJumped >= 1 && o3.respawns + o3.respawnDropped + o3.respawnPending == o3.respawnOwed && (!K.p4NoSur || o3.respawnByBond >= 1),
                 "jumper deaths %d (Alec %d, Bond %d), owed %d, replacements %d (for Bond's kills %d), jumped %d, landed %d, dropped at the surrender %d, pending %d",
                 o3.jumperDeaths, o3.deathsAlec, o3.deathsBond, o3.respawnOwed, o3.respawns, o3.respawnByBond, o3.respawnJumped, o3.respawnLanded, o3.respawnDropped, o3.respawnPending);
        gm28Line(18, "the decoder door blows 20 s after the glass broke (+-0.5 s, t1016u)", i.blasted && o3.glassT >= 0, i.blastByGlass && fabsf((f32)(i.blastGlassDt - FACEND_P4_GLASS_TO_BLAST)) <= gate,
                 "glass at clock %d, blast %d ticks (%.2f s) after it", o3.glassT, i.blastGlassDt, i.blastGlassDt / 60.0f);
        gm28Line(19, "Ourumov comes running down to Alec after the blast (t1016u)", i.stormOn && i.ouruRunStartT > 0, i.ouruReach && i.ouruMoveT > 0 && i.ouruAvgSpeed >= GM28_OURU_RUN_MIN && i.ouruRunStartT - i.blastT <= 60,
                 "started %d ticks after the blast, down in the hall at +%d, at Alec %d (%.1f), avg speed %.2f auth/tick over %d ticks (run >= %.2f), held %d ticks by the #10 execution beat", i.ouruRunStartT - i.blastT,
                 i.ouruDownT ? i.ouruDownT - i.ouruRunStartT : -1, i.ouruReach, i.ouruReachD, i.ouruAvgSpeed, i.ouruMoveT, GM28_OURU_RUN_MIN, i.ouruExHoldT);
        gm28Line(3, "the green marker sits on the tank's drawn surface (t1018u)", bb.tankOk && (bb.markerDraws > 0 || bb.markerOn || bb.planted), bb.surfOk && fabsf(bb.markGap) <= 0.5f,
                 "surface %d at %.2f from the axis (%d vertices), marker back face %.2f off it", bb.surfOk, bb.surfR, bb.surfVerts, bb.markGap);
    }
    { FacendP2Info r2; facend_p2_info(&r2); gm28RunGun(&r2); }
    gm28Line(11, "the finale starts in normal play (no ark_finale)", su > 0 || K.finauto, su == sa, "story starts %d, armed %d (%s)", su, sa, facend_phase_name((FacendPhase)sp));
}
extern s32 g_GlobalTimer;
/* GM-17: the bottling-room talk (Rudi t887u). part 0 at the plug: lines 1-4 in order, natural gaps, "Fate." on the
 * plug tick, Alec right in front of the right-side plate facing it; part 1 after the sprint start: lines 5 and 6 */
static void p2TalkCheck(const FacendP2Info *r, s32 part)
{
    static const s32 lo[FACEND_P2_TALK_N] = { 0, 120, 120, 90, 15, 120 }, hi[FACEND_P2_TALK_N] = { 0, 240, 240, 200, 90, 240 };
    s32 k, from = part ? 4 : 1, to = part ? FACEND_P2_TALK_N : 4;
    lg("finp2: leg %d: talk part %d: %d/%d lines, at %d %d %d %d %d %d, fate %d plug %d, spot err %.2f face err %.1f deg, settle %d, door wait %d", K.p2Leg + 1, part, r->talkN, FACEND_P2_TALK_N,
       r->talkAt[0], r->talkAt[1], r->talkAt[2], r->talkAt[3], r->talkAt[4], r->talkAt[5], r->fateTick, r->plugTick, r->spotErr, r->faceErr, r->settle, r->talkWaitShut);
    if (part) K.p2TalkDone = 1;
    if (r->talkN < to) { issue("finp2: talk: only %d of the lines up to %d shown", r->talkN, to); return; }
    for (k = from; k < to; k++) {
        s32 g = r->talkAt[k] - r->talkAt[k - 1];
        if (g < lo[k] || g > hi[k]) issue("finp2: talk: line %d came %d ticks after line %d, want %d..%d", k + 1, g, k, lo[k], hi[k]);
    }
    if (!part) {
        FacendDecInfo dd; facend_dec_info(&dd);
        if (r->fateTick != r->plugTick || r->talkAt[3] != r->plugTick) issue("finp2: talk: \"Fate.\" at %d, the plug at %d - want the same tick", r->talkAt[3], r->plugTick);
        if (dd.state != FACEND_DEC_SLOT68) issue("finp2: talk: decoder %s on \"Fate.\", want in the room-68 plate", facend_dec_state_name(dd.state));
        if (r->spotErr > FACEND_P2_SPOT_TOL + 0.05f) issue("finp2: talk: Alec %.2f from his spot in front of the right-side plate", r->spotErr);
        if (r->faceErr > 10.0f) issue("finp2: talk: Alec %.1f deg off facing the right-side plate", r->faceErr);
        if (r->talkWaitShut >= 150) issue("finp2: talk: started with the door not shut (%d ticks)", r->talkWaitShut);
    }
}
static void p2Mark(s32 k, const char *what) { K.p2Mark[k] = K.total - K.p2T0; lg("finp2: leg %d: %s at %.2f s", K.p2Leg + 1, what, K.p2Mark[k] / (f32)TPS); }
/* ---- package 3 (GE_ARK_FINP3): the glass room 62, after the finp2 flow. Leg 1 normal, leg 2 What-If (Bond breaks
 * pane 311 before Fire!, then Bond kills the squad while they jump), leg 3 What-If (Bond kills the squad before the
 * break). Every leg ends at the package-4 handoff, held 3 s (no soft-lock), then the abort / restart. */
#define P3_VIEW_X  2000.0f   /* Bond's view: behind Alec in the tank hall, toward glass room 62 */
#define P3_VIEW_Z  (-1125.0f)
/* ---- GM-19 (5.8): the 6-minute bomb on the rear-right tank. A real fire press with the bomb case in hand (the
 * gunfire.c gate), Bond teleported to the stand spot for the plant (facend_bomb_test_stand). */
static s32 bkHand(void)
{
    struct player *p = g_CurrentPlayer;
    return getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_BOMBCASE && p->hand_item[GUNRIGHT] == ITEM_BOMBCASE
        && p->field_2A44[GUNRIGHT] == -1 && p->hand_invisible[GUNRIGHT] >= 0;
}
static s32 bkFire(void)   /* 1 when one press is over */
{
    if (K.bkS == 0) { if (getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_BOMBCASE) currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_BOMBCASE); K.bkS = 1; K.bkT = 0; return 0; }
    K.bkT++;
    if (K.bkS == 1) { if (!bkHand() && K.bkT < 300) return 0; if (!bkHand()) issue("bomb: the bomb case never came up in Bond's hand (weapon %d)", getCurrentPlayerWeaponId(GUNRIGHT)); K.bkS = 2; K.bkT = 0; return 0; }
    g_PortTrainFire = K.bkT >= 6 && K.bkT < 16;
    if (K.bkT < 45) return 0;
    g_PortTrainFire = 0; K.bkS = 0;
    return 1;
}
static void bkFaceMark(void) { FacendBombInfo b; facend_bomb_info(&b); if (b.tankOk) face(b.markX, b.markY, b.markZ); }
/* the plant: 1 a press at the wrong spot (Bond where he is), 2 the stand spot, 3 the press there, 4 wait for it to sit */
static void bkPlantTick(void)
{
    FacendBombInfo b; facend_bomb_info(&b);
    switch (K.bkStep) {
    case 1:
        if (!bkFire()) return;
        lg("bomb: press away from the marker (%.0f from the tank): refused %d, thrown %d, ammo %d", sqrtf((g_CurrentPlayer->prop->pos.x / SC() - b.tankX) * (g_CurrentPlayer->prop->pos.x / SC() - b.tankX) + (g_CurrentPlayer->prop->pos.z / SC() - b.tankZ) * (g_CurrentPlayer->prop->pos.z / SC() - b.tankZ)),
           b.gateBlockedSpot, b.thrown, b.ammo);
        if (b.gateBlockedSpot <= K.bkSpot || b.thrown || b.ammo < 1) issue("bomb: placement away from the green marker was not refused (refused %d, thrown %d, ammo %d)", b.gateBlockedSpot, b.thrown, b.ammo);
        K.bkSpot = b.gateBlockedSpot;
        if (!facend_bomb_test_stand()) { issue("bomb: no stand spot at the target tank"); K.bkStep = 9; return; }
        K.bkStep = 2; K.bkStepT = K.t; return;
    case 2:
        bkFaceMark(); if (g_CurrentPlayer) g_CurrentPlayer->vv_verta = -6.0f;
        if (K.t - K.bkStepT < 20) return;
        { f32 a[3]; bondAuth(a); lg("bomb: Bond at the stand spot %.1f %.1f %.1f (tank %.1f %.1f, marker %.1f %.1f %.1f, face n %.2f %.2f)", a[0], g_CurrentPlayer->prop->pos.y / SC(), a[2], b.tankX, b.tankZ, b.markX, b.markY, b.markZ, b.nx, b.nz); }
        if (K.p2Leg == 0 && !shotBusy()) shot("bomb_marker");
        K.bkStep = 3; K.bkStepT = K.t; return;
    case 3:
        bkFaceMark(); g_CurrentPlayer->vv_verta = -6.0f;
        if (shotBusy() && K.bkS == 0) return;
        if (!bkFire()) return;
        K.bkStep = 4; K.bkStepT = K.t; return;
    case 4:
        if (!b.planted && K.t - K.bkStepT < 3 * TPS) return;
        lg("bomb: plant: planted %d on the tank %d (parent %d, %.1f from the marker), allowed %d, ammo %d, remain %d", b.planted, b.plantOnTank, b.plantParentTank, b.plantDist, b.gateAllowed, b.ammo, b.remain);
        if (!b.planted) issue("bomb: the bomb was not set at the green marker (allowed %d, thrown %d)", b.gateAllowed, b.thrown);
        else if (!b.plantOnTank || (!b.plantParentTank && !b.snapped)) issue("bomb: the bomb did not sit on the target tank (on %d parent %d snapped %d)", b.plantOnTank, b.plantParentTank, b.snapped);
        K.bkStep = 9; return;
    }
}
/* every finp3/finp4 tick: the marker / plant / blast milestones */
static void bkWatch(void)
{
    FacendBombInfo b; FacendP4Info i4;
    facend_bomb_info(&b); facend_p4_info(&i4);
    if (b.markerOn && !K.bkMarkK) K.bkMarkK = K.total;
    if (b.planted && !K.bkPlantK) { K.bkPlantK = K.total; lg("bomb: PLANTED (machine %s, p3 stage %d)", facend_phase_name(facend_phase()), K.sub); }
    if (i4.blasted && !K.bkBlastK) { K.bkBlastK = K.total; lg("bomb: the decoder door blows %d tick(s) after the plant (by bomb %d, fallback %d)", K.bkPlantK ? K.total - K.bkPlantK : -1, i4.blastByBomb, i4.blastFallback); }
    if (b.markerOn && !K.bkGlassK) { static s32 once; if (!once++) issue("bomb: the green marker is on before the glass is down"); }
    if (K.bkStep > 0 && K.bkStep < 9) bkPlantTick();
    if (K.p4NoSur && facend_p3_respawn_on() && K.gm28RailKills < 3 && K.total - K.gm28KillT > 3 * TPS) {   /* GM-28 t1017u: Bond's kills on the jumpers */
        FacendP3Info o3; facend_p3_info(&o3);
        if (o3.jumpLanded >= 2 && facend_p3_test_bond_kill_jumper()) { K.gm28RailKills++; K.gm28KillT = K.total; lg("GM-28 t1017u: Bond kills a landed jumper (%d)", K.gm28RailKills); }
    }
    /* GM-26 (Rudi t934u-t937u): no plant view / hand animation any more; the bomb sits on the rear tank's face, not on
     * the floor */
    if ((b.fpOn || b.fpDraws) && !(K.fpShot & 4)) { K.fpShot |= 4; issue("bomb: GM-26: a plant view ran (on %d, hand frames %d)", b.fpOn, b.fpDraws); }
    if (b.planted && K.bkPlantK && !K.fpChecked && K.total - K.bkPlantK >= 40) {
        K.fpChecked = 1;
        lg("bomb: GM-26 on the tank: live %d at %.1f %.1f %.1f, %.1f from the tank axis, %.1f above the hall floor, %.1f from the marker, on %d parent %d snapped %d, plant view frames %d",
           b.bombLive, b.bombX, b.bombY, b.bombZ, b.bombAxisD, b.bombAboveFloor, b.plantDist, b.plantOnTank, b.plantParentTank, b.snapped, b.fpDraws);
        if (!b.bombLive) issue("bomb: GM-26: no bomb prop after the plant");
        else {
            if (b.bombAboveFloor < 8.0f) issue("bomb: GM-26: the bomb lies on the floor (%.1f above it)", b.bombAboveFloor);
            if (b.bombAxisD > facend_bomb_tank_radius() + 12.0f) issue("bomb: GM-26: the bomb is %.1f from the tank axis - not on its face", b.bombAxisD);
            /* embedded (parent = the tank): the stock embed keeps the case's origin inside the tank (~30 behind the
             * face, the visible case on the marker - see bomb_on_tank.png); snapped: on the surface itself */
            if (b.snapped && b.plantDist > 6.0f) issue("bomb: GM-26: the snapped bomb is %.1f off the marker", b.plantDist);
            if (!b.snapped && !b.plantParentTank) issue("bomb: GM-26: the bomb is neither embedded in nor snapped onto the tank");
        }
        if (K.p2Leg == 0 && !shotBusy()) shot("bomb_on_tank");
    }
}
static s32 bkLineOk(const FacendBombInfo *b, s32 a, s32 c) { return b->lineT[a] > 0 && b->lineT[c] > 0 && b->lineT[a] < b->lineT[c]; }
/* after the plant: the blast at once, Bond's line, the beat, "Alec?", the storm. 1 = checked */
static s32 bkAfterPlant(void)
{
    FacendBombInfo b; FacendP4Info i4;
    facend_bomb_info(&b); facend_p4_info(&i4);
    if (!K.bkPlantK) return K.t > 5 * TPS ? -1 : 0;
    if (!i4.stormOn && K.total - K.bkPlantK < 25 * TPS) return 0;   /* GM-28 t1016u: the storm follows the blast at once (no "Alec?" beat) */
    lg("bomb: after the plant: blast +%d ticks (by bomb %d), DRAFT %d ALECQ %d (beat %d ticks), storm on %d at +%d, marker %d (draws %d, before glass %d, on %d ticks after the break)",
       K.bkBlastK ? K.bkBlastK - K.bkPlantK : -1, i4.blastByBomb, b.lineT[FBL_DRAFT], b.lineT[FBL_ALECQ], b.lineT[FBL_ALECQ] - b.lineT[FBL_DRAFT], i4.stormOn, i4.stormOnT,
       b.markerOn, b.markerDraws, b.markerBeforeGlass, K.bkMarkK && K.bkGlassK ? K.bkMarkK - K.bkGlassK : -1);
    lg("bomb: lines CLOSING %d PINT %d COMEOUT %d ORIGINAL %d DRAFT %d ALECQ %d | tanks %d/%d (hits blocked %d) | shield hits %d | gate early %d spot %d allowed %d",
       b.lineT[FBL_CLOSING], b.lineT[FBL_PINT], b.lineT[FBL_COMEOUT], b.lineT[FBL_ORIGINAL], b.lineT[FBL_DRAFT], b.lineT[FBL_ALECQ], b.tanksLive, b.tanksStart, b.tanksBlocked, b.shieldHits, b.gateBlockedEarly, b.gateBlockedSpot, b.gateAllowed);
    /* GM-28 (t1016u): the door blows 20 s after the glass, not on the plant (#18) */
    if (!i4.blastByGlass || i4.blastFallback) issue("bomb: the blast was not the 20-s-after-the-glass one (by glass %d, fallback %d)", i4.blastByGlass, i4.blastFallback);
    if (b.markerOn) issue("bomb: the green marker is still on after the plant");
    if (b.markerBeforeGlass || b.markerDraws < 1) issue("bomb: the green marker draws wrong (%d before the glass, %d in all)", b.markerBeforeGlass, b.markerDraws);
    if (!K.bkMarkK || !K.bkGlassK || K.bkMarkK - K.bkGlassK > 10) issue("bomb: the green marker did not come on with the glass break (marker %d, glass %d)", K.bkMarkK, K.bkGlassK);
    if (!bkLineOk(&b, FBL_CLOSING, FBL_PINT)) issue("bomb: Alec's line / Bond's reply missing or out of order (%d %d)", b.lineT[FBL_CLOSING], b.lineT[FBL_PINT]);
    if (!bkLineOk(&b, FBL_COMEOUT, FBL_ORIGINAL) || !bkLineOk(&b, FBL_PINT, FBL_COMEOUT)) issue("bomb: Ourumov's demand / Bond's retort missing or out of order (%d %d)", b.lineT[FBL_COMEOUT], b.lineT[FBL_ORIGINAL]);
    if (!b.lineT[FBL_DRAFT]) issue("bomb: Bond's \"draft\" line after the blast is missing");
    if (!i4.stormOn) issue("bomb: the storm did not come in after the blast");
    if (b.tanksLive != b.tanksStart) issue("bomb: gas tanks lost before the escape (%d of %d)", b.tanksLive, b.tanksStart);
    if (K.bkEarly == 2 && b.gateBlockedEarly < 1) issue("bomb: no refused placement before the glass was seen");
    if (K.bkEarly != 2) lg("bomb: note: the glass broke before a placement try (What-If leg)");
    return 1;
}
static s32 s_bkInitLeg = -1;   /* the leg the package-3 bomb state was last reset for */
static void finp3Cases(FacendP2Info *r)
{
    extern void set_missionstate(s32 state);
    extern void bossRunTitleStage(void);
    extern s32 portArkFacendDoorLocked(void);
    FacendP3Info o;
    s32 k, holes;
    char st[480];
    facend_p3_info(&o);
    K.p3T++;
    if (K.t > 0 && (K.t % (5 * TPS)) == 0)
        lg("finp3: t %d sub %d stage %s | fire %d broken %d why %d | squad %d/%d | alec %s sweeps %d rounds %d (pre-cross %d) shots %d hits %d crossed %d | holes %d %d %d (captured %d capped %d cleared %d age %d) | jumpers %d started %d landed %d stuck %d assist %d | kills %d hitN %d bond %d | handoff %d",
           K.t, K.sub, facend_p3_stage_name(o.stage), o.fireOn, o.broken, o.breakWhy, o.squadLive, o.squadSpawned, facend_gun_name(o.alecGun), o.alecBursts, o.alecRounds, o.alecRoundsPreCross, o.alecShots, o.alecHits, o.crossed,
           o.holes[0], o.holes[1], o.holes[2], o.holesCaptured, o.holesCapped, o.holesCleared, o.holeAge, o.jumpers, o.jumpStarted, o.jumpLanded, o.jumpStuck, o.jumpAssist, o.alecKills, o.alecHitN, o.killedByBond, o.handoff);
    if (o.entered && o.alecGun != FACEND_GUN_KF7) { static s32 once; if (!once++) issue("finp3: Alec holds %s in package 3, want the KF7 Soviet", facend_gun_name(o.alecGun)); }
    if (o.stage >= P3S_BROKEN && !K.bkGlassK) K.bkGlassK = K.total;
    bkWatch();
    switch (K.sub) {
    case 20:   /* package 2 hands over: GLASS_VOLLEY */
        if (s_bkInitLeg != K.rstLeg) {   /* GM-19: a fresh leg; the bomb may not go anywhere before the glass (once per leg - an exact KX(1) was skipped at low fps since K.t steps by the clock: leg 3 kept the leg-2 bomb state, suite s27 B) */
            s_bkInitLeg = K.rstLeg;
            FacendBombInfo b;
            K.bkS = K.bkT = K.bkStep = K.bkStepT = K.bkEarly = K.bkSpot = K.bkPlantK = K.bkBlastK = K.bkDone = K.bkPath = K.bkLines = K.bkGlassK = K.bkMarkK = K.bkPress = K.bkPressT = K.p4Done = K.p4DoneT = 0;
            facend_bomb_info(&b);
            lg("bomb: leg %d: armed %d active %d, bomb case %d ammo %d (given %d), tanks %d, gate now %d, marker %d", K.p2Leg + 1, b.armed, b.active, b.haveBomb, b.ammo, b.gaveBomb, b.tanksStart, facend_bomb_place_gate(), b.markerOn);
            if (!b.armed || !b.active || !b.haveBomb || b.ammo < 1) issue("bomb: the finale bomb is not ready (armed %d active %d case %d ammo %d)", b.armed, b.active, b.haveBomb, b.ammo);
            if (b.markerOn && o.stage < P3S_BROKEN) issue("bomb: the green marker is on before the glass");
            /* GM-25 (Rudi t917u): all ten tanks (2 rows of 5) stand in the bottling room on 007 too */
            lg("bomb: GM-25 tanks: %d live at the start, %d with a stand tile attached to their bound pad", b.tanksStart, b.tanksForced);
            if (b.tanksStart != 10) issue("bomb: GM-25: %d gas tanks in the bottling room, want all 10 (2 x 5)", b.tanksStart);
        }
        if (K.finp4 && KX(1)) {   /* 4.1: shut and locked since ark_finale */
            FacendP4Info i4; FacendEscInfo te; DoorRecord *d0 = (DoorRecord *)facend_p4_exit(0), *d1 = (DoorRecord *)facend_p4_exit(1);
            facend_p4_info(&i4); facend_esc_info(&te);
            lg("finp4: exits before package 3: mode %d, 57 locked %d open %.2f, 58 locked %d open %.2f, tunnel door found %d locked %d open %d (no shutter: drawn %d)", i4.exitMode, i4.exitLocked[0], i4.exitOpen[0], i4.exitLocked[1], i4.exitOpen[1], te.tunnelDoor, te.tunnelLocked, te.tunnelDoorOpen, facend_p4geo_draws(1));
            if (i4.exitMode != 1 || !d0 || !d1 || i4.exitLocked[0] != 1 || i4.exitLocked[1] != 1 || i4.exitClosed[0] != 1 || i4.exitClosed[1] != 1 || !te.tunnelDoor || te.tunnelLocked != 1 || te.tunnelDoorOpen)
                issue("finp4: the exits are not shut + locked during the finale (mode %d, locked %d/%d, closed %d/%d, tunnel door %d locked %d open %d)", i4.exitMode, i4.exitLocked[0], i4.exitLocked[1], i4.exitClosed[0], i4.exitClosed[1], te.tunnelDoor, te.tunnelLocked, te.tunnelDoorOpen);
            if (facend_p4geo_draws(1)) issue("finp4: a roller shutter was drawn - there is none any more");
        }
        if (facend_phase() == FACEND_PHASE_GLASS_VOLLEY && o.entered) {
            f32 fl = 0;
            lg("finp3: leg %d: GLASS_VOLLEY after %.2f s in cover, squad spawned %d", K.p2Leg + 1, K.t / 60.0f, o.squadSpawned);
            if (!placeAt(P3_VIEW_X, ARK_DY + 40.0f, P3_VIEW_Z, &fl)) issue("finp3: no floor for Bond's view spot");
            K.sub = 21; K.t = 0; return;
        }
        if (K.t > 12 * TPS) { issue("finp3: no GLASS_VOLLEY 12 s after the cover (machine %s)", facend_phase_name(facend_phase())); finish("finp3 start"); }
        return;
    case 21:   /* squad, Fire!, the volley, the persistent holes */
        face(1665.0f, -6650.0f, -558.0f);
        for (k = 0; k < 3; k++) {
            ObjectRecord *po = portArkFacendPaneObj(k);
            s32 up = po && !(po->state & PROPSTATE_DESTROYED);
            if (up && o.holes[k] < K.p3Hole[k]) issue("finp3: pane %d lost bullet holes while intact (%d -> %d)", k, K.p3Hole[k], o.holes[k]);
            K.p3Hole[k] = o.holes[k];
        }
        holes = o.holes[0] + o.holes[1] + o.holes[2];
        if (holes > K.p3HoleMax) K.p3HoleMax = holes;
        if (K.p2Leg == 1 && !K.p3WhatIf && o.stage == P3S_SQUAD && K.t > 2 * TPS) { K.p3WhatIf = 1; lg("finp3: What-If: Bond shoots pane 311 before Fire!"); if (!facend_p3_test_bond_breaks(1)) issue("finp3: What-If: pane 311 could not be broken"); }
        if (K.p2Leg == 2 && !K.p3WhatIf && o.stage <= P3S_VOLLEY && o.squadSpawned && K.t > 3 * TPS) { K.p3WhatIf = 1; lg("finp3: What-If: Bond kills the whole squad before the break"); facend_p3_test_bond_kills_squad(); }
        if (K.p2Leg == 0 && o.stage == P3S_VOLLEY && !K.p3Shot && holes >= 6 && !shotBusy()) { K.p3Shot = 1; shot("finp3_volley"); }
        if (K.p2Leg == 0 && K.bkEarly == 0 && o.stage >= P3S_SQUAD && o.stage < P3S_BROKEN && K.t > 2 * TPS) K.bkEarly = 1;   /* GM-19: Bond tries the bomb before the glass */
        if (K.bkEarly == 1 && o.stage < P3S_BROKEN && bkFire()) {
            FacendBombInfo b; facend_bomb_info(&b);
            K.bkEarly = 2;
            lg("bomb: press before the glass: refused %d, thrown %d, ammo %d", b.gateBlockedEarly, b.thrown, b.ammo);
            if (b.gateBlockedEarly < 1 || b.thrown || b.ammo < 1) issue("bomb: the bomb went down before the glass (refused %d thrown %d ammo %d)", b.gateBlockedEarly, b.thrown, b.ammo);
        }
        if (K.p2Leg == 0 && o.stage == P3S_VOLLEY && K.p3Shot == 1 && holes >= 40 && !shotBusy()) { K.p3Shot = 2; shot("finp3_holes"); }
        if (o.fireOn && !K.p3Fire) { K.p3Fire = 1; lg("finp3: Fire! - squad %d spawned, %d live", o.squadSpawned, o.squadLive);
            if (r->kill2GT > 0 && K.p2Leg == 0) {   /* GM-18 (5.7): the second room-65 kill -> "Fire!" */
                s32 k2 = g_GlobalTimer - r->kill2GT, cf = r->coverGT > 0 ? g_GlobalTimer - r->coverGT : -1;
                lg("finp3: GM-18 timing: second kill -> Fire! %d ticks (%.2f s), cover -> Fire! %d ticks (%.2f s), prestaged %d", k2, k2 / 60.0f, cf, cf / 60.0f, r->prestaged);
                if (!r->prestaged) issue("finp3: the glass squad was not pre-staged at the plug");
                if (k2 > 12 * TPS) issue("finp3: %.2f s from the second room-65 kill to Fire!, want <= 12 s", k2 / 60.0f);
                if (cf > 4 * TPS) issue("finp3: %.2f s from Alec's cover to Fire!, want <= 4 s", cf / 60.0f);
            } if (K.p2Leg != 2 && o.squadSpawned < PORT_ARK_FE_N_GLASS) issue("finp3: only %d glass squad chr(s) spawned", o.squadSpawned);
            if (K.p2Leg == 0) {   /* GM-25 (Rudi t913u / t914u): one straight, even line at the glass, all facing it */
                extern s32 portArkFacendGlassLine(f32 *cx, f32 *cz, f32 *tx, f32 *tz, f32 *ix, f32 *iz, f32 *sp, f32 *in);
                f32 cx, cz, tx, tz, ix, iz, sp, in, sc_ = get_room_data_float2(), dMax = 0, alongV[PORT_ARK_FE_N_GLASS], gapMin = 1e9f, gapMax = 0;
                s32 i, n = 0, faced = 0, a2, b2;
                if (!portArkFacendGlassLine(&cx, &cz, &tx, &tz, &ix, &iz, &sp, &in)) issue("finp3: GM-25: no straight glass line laid out");
                else {
                    for (i = 1; i < PORT_ARK_FE_N_GLASS; i++) {
                        ChrRecord *c = portArkFacendGlassChr(i); f32 x, z, d;
                        if (!c || !c->prop || !facend_chr_live(c)) continue;
                        x = c->prop->pos.x / sc_ - cx; z = c->prop->pos.z / sc_ - cz;
                        d = fabsf(x * ix + z * iz - in); if (d > dMax) dMax = d;
                        alongV[n++] = x * tx + z * tz;
                        faced += portArkFacendGlassFacing(i) != 0;
                    }
                    for (a2 = 0; a2 < n; a2++) for (b2 = a2 + 1; b2 < n; b2++) if (alongV[b2] < alongV[a2]) { f32 t = alongV[a2]; alongV[a2] = alongV[b2]; alongV[b2] = t; }
                    for (a2 = 1; a2 < n; a2++) { f32 g = alongV[a2] - alongV[a2 - 1]; if (g < gapMin) gapMin = g; if (g > gapMax) gapMax = g; }
                    lg("finp3: GM-25 glass line: %d men, off the line max %.1f auth, spacing %.1f..%.1f (want %.0f), %d facing the glass, %.0f auth inside the panes", n, dMax, n > 1 ? gapMin : 0.0f, gapMax, sp, faced, in);
                    if (n < PORT_ARK_FE_N_GLASS - 1) issue("finp3: GM-25: only %d of %d men in the glass line", n, PORT_ARK_FE_N_GLASS - 1);
                    if (dMax > 3.0f) issue("finp3: GM-25: a man stands %.1f auth off the straight line at the glass", dMax);
                    if (n > 1 && (gapMin < sp - 4.0f || gapMax > sp + 4.0f)) issue("finp3: GM-25: uneven spacing in the line (%.1f..%.1f, want %.0f)", gapMin, gapMax, sp);
                    if (faced < n) issue("finp3: GM-25: %d of %d men not facing the glass at Fire!", n - faced, n);
                }
            } }
        if (K.p2Leg != 0 && !K.bkEarly && o.stage < P3S_BROKEN) { K.bkEarly = 2; if (facend_bomb_place_gate()) issue("bomb: the gate allows the bomb before the glass"); }
        if (o.stage >= P3S_BROKEN) {
            if (K.bkEarly == 1) { K.bkEarly = 3; K.bkS = 0; g_PortTrainFire = 0; lg("bomb: the glass broke during the early press"); }
            lg("finp3: leg %d: glass down (why %d) after %.2f s: Alec aim sweeps %d shots %d hits %d, holes max %d (captured %d, capped %d, cleared %d, oldest %.1f s), squad live %d",
               K.p2Leg + 1, o.breakWhy, K.t / 60.0f, o.alecBursts, o.alecShots, o.alecHits, K.p3HoleMax, o.holesCaptured, o.holesCapped, o.holesCleared, o.holeAge / 60.0f, o.squadLive);
            if (K.p2Leg == 0) {
                if (o.breakWhy != 1) issue("finp3: the break was not the timed one (%d)", o.breakWhy);
                if (o.alecRounds > 0 || o.alecShots > 0) issue("finp3: Alec fired during the volley (rounds %d shots %d), want aim only until a jumper is across", o.alecRounds, o.alecShots);
                if (o.alecBursts < 1 || o.alecAimTicks < 60) issue("finp3: Alec did not aim at the glass during the volley (sweeps %d, %d ticks)", o.alecBursts, o.alecAimTicks);
                if (K.p3HoleMax < 30) issue("finp3: only %d persistent holes at most", K.p3HoleMax);
                if (o.holesCaptured <= 100) lg("finp3: note: %d holes captured (the stock ring would have kept them all)", o.holesCaptured);
            }
            if (K.p2Leg == 1 && o.breakWhy != 2) issue("finp3: What-If: Bond's glass did not trigger the break (%d)", o.breakWhy);
            if (K.p2Leg == 2 && o.breakWhy != 3) issue("finp3: What-If: the squad wipe did not trigger the break (%d)", o.breakWhy);
            K.sub = 22; K.t = 0; return;
        }
        if (K.t > 95 * TPS) { issue("finp3: the glass did not break in 95 s (stage %s, fire %d)", facend_p3_stage_name(o.stage), o.fireOn); finish("finp3 glass"); }
        return;
    case 22:   /* the jump, Alec's kills, the handoff */
        /* leg 1: Bond sets the bomb while Alec fights the jumpers - finp3: right after the first one lands (the plant ends
         * package 3 early: "the bomb is set"); finp4: once all are down on the floor and Alec has one */
        if (K.p2Leg == 0 && !K.bkStep && o.jumpers > 0 && o.stage < P3S_HANDOFF && (K.finp4 ? (o.jumpLanded == o.jumpers && o.alecKills >= 1) : o.jumpLanded >= 1)) {
            K.bkStep = 1; K.bkPath = 1; lg("finp3: leg 1: Bond goes for the tank during the fight (landed %d, Alec kills %d)", o.jumpLanded, o.alecKills); }
        if (K.bkStep > 0 && K.bkStep < 9) { /* Bond is busy with the bomb */ }
        else if (o.jumpers > 0 && K.t > 3 * TPS) face(0.5f * (1755.0f + o.landX[0]), -6625.0f, 0.5f * (-571.0f + o.landZ[0])); else face(1665.0f, -6650.0f, -558.0f);   /* pane 311 -> the first landing */
        if (o.holes[1] + o.holes[2] > 0 && o.broken) {
            ObjectRecord *p1 = portArkFacendPaneObj(1), *p2 = portArkFacendPaneObj(2);
            if ((p1 && (p1->state & PROPSTATE_DESTROYED) && o.holes[1]) || (p2 && (p2->state & PROPSTATE_DESTROYED) && o.holes[2])) { static s32 once; if (!once++ && K.t > 30) issue("finp3: holes left floating on a shattered pane (%d %d)", o.holes[1], o.holes[2]); }
        }
        if (K.p2Leg == 0 && K.p3Shot < 3 && o.jumpStarted > 0 && K.t > 40 && !shotBusy()) { K.p3Shot = 3; shot("finp3_jump"); }
        if (K.p2Leg == 0 && K.p3Shot == 3 && o.jumpLanded > 0 && !shotBusy()) { K.p3Shot = 4; shot("finp3_landed"); }
        if (K.p2Leg == 1 && K.p3WhatIf == 1 && o.jumpStarted > 0) { K.p3WhatIf = 2; lg("finp3: What-If: Bond kills the squad while they jump"); facend_p3_test_bond_kills_squad(); }
        if (o.stage == P3S_HANDOFF && o.handoff && !shotBusy()) {
            lg("finp3: leg %d: handoff after %.2f s: jumpers %d started %d landed %d done %d stuck %d assist %d | Alec kills %d (hits %d), Bond took %d | squad live %d | refused %d",
               K.p2Leg + 1, K.t / 60.0f, o.jumpers, o.jumpStarted, o.jumpLanded, o.jumpDone, o.jumpStuck, o.jumpAssist, o.alecKills, o.alecHitN, o.killedByBond, o.squadLive, o.handoffRefused);
            for (k = 0; k < o.jumpers; k++) lg("finp3: jumper %d landing %.1f %.1f %.1f room %d", k, o.landX[k], o.landY[k], o.landZ[k], o.landRoom[k]);
            lg("finp3: leg %d: aim / fire rule: crossed %d (jumper %d at %.2f s) | Alec rounds before %d, after %d | aim ticks %d | clip jumps %d ended %d",
               K.p2Leg + 1, o.crossed, o.crossJumper, o.crossT / 60.0f, o.alecRoundsPreCross, o.alecRoundsPostCross, o.alecAimTicks, o.clipJumps, o.clipEnded);
            if (o.alecRoundsPreCross) issue("finp3: Alec fired %d round(s) before the first jumper was across the glass", o.alecRoundsPreCross);
            if (K.p2Leg == 0 && K.bkPlantK) {   /* GM-19: the plant cut the fight short - the door blows, Alec's kills so far */
                lg("finp3: leg 1: the plant ended package 3: jumpers %d landed %d, Alec kills %d (hits %d), stuck %d", o.jumpers, o.jumpLanded, o.alecKills, o.alecHitN, o.jumpStuck);
                if (o.jumpers != FACEND_P3_JUMPERS) issue("finp3: %d jumpers, want %d", o.jumpers, FACEND_P3_JUMPERS);
                if (o.jumpStuck) issue("finp3: %d stuck / recovered jump(s)", o.jumpStuck);
                if (o.alecKills > FACEND_P3_ALEC_KILLS) issue("finp3: Alec killed %d jumpers, want at most %d", o.alecKills, FACEND_P3_ALEC_KILLS);
                if (o.alecRoundsPreCross) issue("finp3: Alec fired before a jumper was across (plant path)");
                lg("finp3: GM-25 jump (plant path): %d jumpers of %d glass men, %d lined up below so far, %d round(s) fired from the line", o.jumpers, PORT_ARK_FE_N_GLASS - 1, o.lined, o.lineFired);
                if (o.jumpers != PORT_ARK_FE_N_GLASS - 1) issue("finp3: GM-25: %d jumpers, want all %d glass men", o.jumpers, PORT_ARK_FE_N_GLASS - 1);
                if (o.lineFired) issue("finp3: GM-25: the lined-up jumpers fired %d time(s), want none", o.lineFired);
                if (!o.line) issue("finp3: Alec's glass line was not shown");
            } else if (K.p2Leg == 0) {
                if (o.jumpers != FACEND_P3_JUMPERS) issue("finp3: %d jumpers, want %d", o.jumpers, FACEND_P3_JUMPERS);
                if (o.jumpLanded != o.jumpers) issue("finp3: %d of %d jumpers landed", o.jumpLanded, o.jumpers);
                if (o.jumpStuck) issue("finp3: %d stuck / recovered jump(s)", o.jumpStuck);
                if (o.clipJumps != o.jumpers || o.clipEnded != o.jumpers) issue("finp3: %d clip jump(s), %d ended, of %d jumpers (want the GM-9 clip on all)", o.clipJumps, o.clipEnded, o.jumpers);
                if (!o.crossed) issue("finp3: no jumper crossed the glass");
                if (o.alecRoundsPostCross <= 0) issue("finp3: Alec never opened fire after the first jumper was across");
                for (k = 0; k < o.jumpers; k++) if (o.landY[k] > -6600.0f || o.landY[k] < -6720.0f) issue("finp3: jumper %d landed at y %.1f, off the floors", k, o.landY[k]);
                if (K.bkPlantK ? (o.alecKills < 1 || o.alecKills > FACEND_P3_ALEC_KILLS) : o.alecKills != FACEND_P3_ALEC_KILLS) issue("finp3: Alec killed %d jumpers, want %s%d", o.alecKills, K.bkPlantK ? "1.." : "", FACEND_P3_ALEC_KILLS);
                lg("finp3: handoff by %s (Alec kills %d)", K.bkPlantK ? "the bomb plant" : "Alec's kills", o.alecKills);
                if (o.alecHitN < FACEND_P3_ALEC_KILLS * 2) issue("finp3: a one-shot kill (%d hits for %d kills)", o.alecHitN, o.alecKills);
                if (o.squadLive < 1) issue("finp3: Alec / the flow killed every soldier (want some left)");
                /* GM-25 (Rudi t918u): ALL the glass men jump, line up below and hold (no fire) */
                lg("finp3: GM-25 jump: %d jumpers of %d glass men, %d lined up below, %d round(s) fired from the line", o.jumpers, PORT_ARK_FE_N_GLASS - 1, o.lined, o.lineFired);
                if (o.jumpers != PORT_ARK_FE_N_GLASS - 1) issue("finp3: GM-25: %d jumpers, want all %d glass men", o.jumpers, PORT_ARK_FE_N_GLASS - 1);
                if (o.lined != o.jumpLanded) issue("finp3: GM-25: %d of %d landed jumpers in the line", o.lined, o.jumpLanded);
                if (o.lineFired) issue("finp3: GM-25: the lined-up jumpers fired %d time(s), want none", o.lineFired);
                if (!o.line) issue("finp3: Alec's glass line was not shown");
            }
            if (!o.handoff || o.handoffRefused) issue("finp3: no handoff to package 4 (handoff %d refused %d)", o.handoff, o.handoffRefused);
            if (facend_phase() < FACEND_PHASE_DOOR_BLAST_STORM) issue("finp3: machine %s after the handoff, want DOOR_BLAST_STORM or later (package 4)", facend_phase_name(facend_phase()));
            {   FacendP4Info i4; facend_p4_info(&i4);
                if (!i4.blasted && !portArkFacendDoorLocked()) issue("finp3: the decoder door is not locked after the glass (before the package-4 blast)"); }
            if (K.p2Leg == 0) shot("finp3_handoff");
            K.sub = 23; K.t = 0; return;
        }
        if (K.t > 60 * TPS) { issue("finp3: no handoff 60 s after the break (stage %s, jumpers %d started %d landed %d, kills %d)", facend_p3_stage_name(o.stage), o.jumpers, o.jumpStarted, o.jumpLanded, o.alecKills); K.sub = 23; K.t = 0; }
        return;
    case 23:   /* hold: no soft-lock, nothing moves the machine on */
        if (K.t < 3 * TPS || shotBusy()) return;
        if (o.stage != P3S_HANDOFF) issue("finp3: stage %s after the hold, want handoff", facend_p3_stage_name(o.stage));
        if (facend_state_text(st, (s32)sizeof st)) lg("%s", st);
        K.sub = 24; K.t = 0; return;
    case 24:   /* GM-19: the plant (if it has not happened in the fight), the blast, "draft", the beat, "Alec?", the storm */
        if (!K.bkStep) {
            FacendP4Info i4; facend_p4_info(&i4);
            if (i4.blasted) lg("bomb: the decoder door is already down (20 s after the glass, t1016u) - Bond still sets the bomb");
            K.bkStep = 1; K.bkPath = 2; lg("finp3: leg %d: after the handoff, Bond goes for the tank (package 4 waits for the bomb)", K.p2Leg + 1);
        }
        if (K.bkStep < 9) { if (K.t > 30 * TPS) { issue("bomb: the plant routine hung (step %d)", K.bkStep); K.bkStep = 9; } return; }
        if (!K.bkDone) { s32 r2 = bkAfterPlant(); if (!r2) return; if (r2 < 0) issue("bomb: never planted"); K.bkDone = 1; if (K.p2Leg == 0 && !shotBusy()) shot("bomb_storm"); }
        if (shotBusy()) return;
        if (K.finp4) { K.sub = 30; K.t = 0; K.p4Step = 0; K.p4StepT = 0; K.p4UseT = 0; K.p4MusOk = 0; K.p4WhatIf = 0; K.p4Kills = 0; K.p4LockBad = 0; K.p4UnlT = 0; K.p4OpenOk = 0; K.p4ShutOk = 0; K.p4T = 0; K.p4RollB = 0; K.p4RollBT = 0; K.fpChecked = 0; K.fpShot = 0; K.p4HitHT = -1; lg("finp4: leg %d: package 4", K.p2Leg + 1); return; }
        if (K.p2Leg >= 2) { finish("finp3 ok"); return; }
        lg("finp3: leg %d done (machine %s, roles %d), abort to the title", K.p2Leg + 1, facend_phase_name(facend_phase()), facend_roles_held());
        set_missionstate(0); musAbortCheck();
        bossRunTitleStage();
        mission_failed_or_aborted = TRUE;
        memset(K.p2Mark, 0, sizeof K.p2Mark); K.p2Shots = 0; K.p2DecApp = 0; K.p2TalkDone = 0; K.p3Placed = 0;
        K.p2Leg++; K.rstLeg++; K.rstCalls = 0;
        next(P_RSTWAIT);
        return;
    }
    (void)r;
}
/* ---- package 4 (GE_ARK_FINP4): after the finp3 flow. Leg 1 normal: the exits shut + locked (a real use/B on door 57
 * changes nothing; the tunnel door locked with them, the conveyor mouth open - no shutter), the blast, the storm (Bond's hits on Ourumov / Alec: both stay up), the full
 * hostage countdown, Facility X, the shot, the exits only unlocked (shut for 5 s, then Bond opens door 57 with use/B). Leg 3 (after a restart, the finp3 squad-wipe leg): Bond kills storm soldiers (reinforcements),
 * goes back up into room 61, camps in room 65 and hits Ourumov during the countdown (the execution comes at once). */
#define P4_VIEW_X  2000.0f
#define P4_VIEW_Z  (-1125.0f)
static s32 p4Front(DoorRecord *d)
{   /* Bond in front of door d on the hall side (the floor spot nearest the hall), facing it; 1 = placed */
    static const f32 kOff[4][2] = { { 0, 15 }, { 0, -15 }, { 15, 0 }, { -15, 0 } };
    f32 s = SC(), dx, dy, dz, best = 1e30f, bx = 0, bz = 0, fl = 0;
    s32 k, ok = 0;
    if (!d || !d->prop) return 0;
    dx = d->prop->pos.f[0] / s; dy = d->prop->pos.f[1] / s; dz = d->prop->pos.f[2] / s;
    for (k = 0; k < 4; k++) {
        f32 x = dx + kOff[k][0], z = dz + kOff[k][1], fy = 0, h;
        coord3d q; StandTile *t;
        q.x = x * s; q.y = (ARK_DY + 40.0f) * s; q.z = z * s;
        if (!(t = stanFindTileBelowPos(&q, NULL, &fy)) || fabsf(fy / s - (f32)ARK_DY) > 8.0f) continue;
        h = (x - 1950.0f) * (x - 1950.0f) + (z + 1100.0f) * (z + 1100.0f);
        if (h < best) { best = h; bx = x; bz = z; ok = 1; }
    }
    if (!ok || !placeAt(bx, ARK_DY + 40.0f, bz, &fl)) return 0;
    face(dx, dy, dz);
    return 1;
}
static void finp4Cases(void)
{
    extern s32 g_PortTrainUse;
    extern void set_missionstate(s32 state);
    extern void bossRunTitleStage(void);
    extern s32 portArkMusicPhase(void);
    extern s32 portArkFacendHostage(void);
    FacendP4Info i;
    DoorRecord *d;
    f32 fl = 0;
    s32 st = K.t - K.p4StepT, p4Dt = g_ClockTimer > 0 ? g_ClockTimer : 1;
#define P4X(v, T) ((v) >= (T) && (v) - p4Dt < (T))   /* crossed T this tick (low fps steps the clock by more than 1) */
    char tx[480];
    FacendEscInfo tun;
    if (K.p4UseT > 0) { g_PortTrainUse = 1; K.p4UseT--; } else g_PortTrainUse = 0;
    if (g_CurrentPlayer->bondhealth < 1.0f && !K.esLetDie) g_CurrentPlayer->bondhealth = 1.0f;
    facend_p4_info(&i);
    facend_esc_info(&tun);
    K.p4T++;
    if (K.gm28StormChk > 0 && i.absT >= K.gm28StormChk) {
        K.gm28StormChk = -1;
        if (i.stormArrived < 1) issue("finp4: no storm soldier around Alec by the end of the 5 s window (live %d)", i.stormLive);
        else lg("finp4: %d storm soldier(s) around Alec by the end of the 5 s window", i.stormArrived);
    }
    /* GM-28 (t1016u): the 5 s window from the hostage moment - the unarmed legs switch 4 s in (inside the window) */
    if (!K.p4Armed && i.unarmStartT > 0 && !K.gm28Holst && i.absT - i.unarmStartT >= 4 * TPS) {
        K.gm28Holst = 1; K.gm28Sur = 1; K.gm28Wpn = (s32)getCurrentPlayerWeaponId(GUNRIGHT); currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_UNARMED);
        lg("finp4: GM-28: Bond holsters his weapon %d ticks into the 5 s window (the player's switch to unarmed)", i.absT - i.unarmStartT);
    }
    if (K.gm28Sur && !K.gm28ReArm && !K.p4Armed && facend_phase() == FACEND_PHASE_DONE) {   /* GM-28 (t1000u): the rule ends at DONE - he draws again */
        K.gm28ReArm = 1;
        if (i.armedFail) issue("GM-28 TEST unarmed: Bond was unarmed, but the armed fail ran");
        if (i.unarmTicks < 1) issue("GM-28 TEST unarmed: no unarmed ticks counted after the surrender");
        lg("finp4: GM-28 unarmed path: DONE reached unarmed (%d unarmed ticks, armed fail %d) - Bond draws weapon %d again", i.unarmTicks, i.armedFail, K.gm28Wpn);
        if (K.gm28Wpn > 0) currentPlayerEquipWeaponWrapper(GUNRIGHT, K.gm28Wpn);
    }
    if (K.t > 0 && (K.t % (5 * TPS)) == 0)
        lg("finp4: t %d sub %d stage %s (%d) | blast %d expl %d door %d slab %d/%d | storm surv %d spawned %d live %d arrived %d dead %d reinf %d assist %d engaged %d | ouru 0x%x inv %d arrived %d hits %d/%d | alec hits %d/%d dead %d | hostage %d t %d lines %d exec %d early %d | music %d phase %d | exits mode %d locked %d/%d closed %d/%d open %.2f/%.2f | tunnel door locked %d open %d | room61 %d room65 %d clamps %d",
           K.t, K.sub, facend_p4_stage_name(i.stage), i.stT, i.blasted, i.explosion, i.doorOpen, i.slab, i.slabLanded, i.stormSurvivors, i.stormSpawned, i.stormLive, i.stormArrived, i.stormDead, i.reinforcements, i.stormAssist, i.stormEngaged,
           (u32)i.ouruNum, i.ouruInvincible, i.ouruArrived, i.ouruHitsStorm, i.ouruHitsHostage, i.alecHitsStorm, i.alecHitsHostage, i.alecDead, i.hostage, i.hostageT, i.lines, i.executed, i.execEarly,
           i.music, portArkMusicPhase(), i.exitMode, i.exitLocked[0], i.exitLocked[1], i.exitClosed[0], i.exitClosed[1], i.exitOpen[0], i.exitOpen[1], tun.tunnelLocked, tun.tunnelDoorOpen,
           i.bondRoom61, i.bondRoom65, i.clampsBelt);
    /* 4.1 / 4.5: shut + locked until the shot */
    if (i.unlockT < 0 && (i.exitMode != 1 || i.exitLocked[0] != 1 || i.exitLocked[1] != 1 || i.exitClosed[0] != 1 || i.exitClosed[1] != 1 || !tun.tunnelDoor || (tun.tunnelLocked != 1 && !facend_bomb_planted()) || tun.tunnelDoorOpen)) {   /* GM-26: the tunnel door unlocks at the plant */
        if (!K.p4LockBad++) issue("finp4: an exit is not shut + locked before the shot (stage %s, mode %d, locked %d/%d, closed %d/%d open %.2f/%.2f, tunnel door %d locked %d open %d)",
                                  facend_p4_stage_name(i.stage), i.exitMode, i.exitLocked[0], i.exitLocked[1], i.exitClosed[0], i.exitClosed[1], i.exitOpen[0], i.exitOpen[1], tun.tunnelDoor, tun.tunnelLocked, tun.tunnelDoorOpen);
    }
    switch (K.sub) {
    case 30:   /* DOOR_BLAST_STORM: real use/B on the locked door 57; the conveyor mouth is open (no shutter) */
        if (K.p4Step == 0) {
            if (facend_phase() < FACEND_PHASE_DOOR_BLAST_STORM) { if (K.t > 5 * TPS) { issue("finp4: no DOOR_BLAST_STORM after the handoff (machine %s)", facend_phase_name(facend_phase())); finish("finp4 start"); } return; }
            d = (DoorRecord *)facend_p4_exit(0);
            if (!p4Front(d)) { issue("finp4: no spot in front of door 57"); K.p4Step = 3; K.p4StepT = K.t; return; }
            lg("finp4: leg %d: Bond in front of the locked door 57 - use/B", K.p2Leg + 1);
            K.p4Step = 1; K.p4StepT = K.t; return;
        }
        if (K.p4Step == 1) {
            d = (DoorRecord *)facend_p4_exit(0);
            if (d && d->prop) face(d->prop->pos.f[0] / SC(), d->prop->pos.f[1] / SC(), d->prop->pos.f[2] / SC());
            if (P4X(st, 10)) K.p4UseT = 3;
            if (P4X(st, 75)) {
                lg("finp4: door 57 after use/B: open %.2f, locked %d, state %d", i.exitOpen[0], i.exitLocked[0], d ? d->openstate : -1);
                if (i.exitOpen[0] > 0.01f || i.exitLocked[0] != 1) issue("finp4: the locked door 57 opened on use/B (open %.2f locked %d)", i.exitOpen[0], i.exitLocked[0]);
                lg("finp4: the conveyor mouth: open (shutter drawn %d frame(s)), the tunnel door locked %d", facend_p4geo_draws(1), tun.tunnelLocked);
                if (facend_p4geo_draws(1)) issue("finp4: a roller shutter was drawn - there is none any more");
                K.p4Step = 3; K.p4StepT = K.t;
            }
            return;
        }
        if (!placeAt(P4_VIEW_X, ARK_DY + 40.0f, P4_VIEW_Z, &fl)) issue("finp4: no floor for Bond's view spot");
        K.sub = 31; K.t = 0; K.p4Step = 0; K.p4StepT = 0; K.p4WhatIf = 0;
        return;
    case 31:   /* the blast, the storm */
        if (K.p4WhatIf < 2) face(1905.0f, ARK_FY + 20.0f, -590.0f);
        if (!i.blasted) { if (K.t > 25 * TPS) { issue("finp4: the decoder door did not blow in 25 s (stage %s, glass t %d, clock %d)", facend_p4_stage_name(i.stage), facend_p3_glass_t(), i.absT); finish("finp4 blast"); } return; }
        if (!K.p4Step) { K.p4Step = 1; K.p4StepT = K.t; lg("finp4: leg %d: BLAST at %.2f s", K.p2Leg + 1, K.t / 60.0f); }
        if (K.p4Step == 1 && P4X(st, 40)) {
            lg("finp4: blast: explosion %d, door open %d, slab %d, storm survivors %d spawned %d, ouru 0x%x (spawned %d, invincible %d)", i.explosion, i.doorOpen, i.slab, i.stormSurvivors, i.stormSpawned, (u32)i.ouruNum, i.ouruSpawned, i.ouruInvincible);
            if (!i.explosion) issue("finp4: no explosion at the decoder door");
            if (!i.doorOpen) issue("finp4: the decoder door is still in its frame after the blast");
            if (portArkFacendDoorLocked()) issue("finp4: the decoder door still reports locked after the blast");
            if (!i.slab) issue("finp4: no door slab flew");
            if (i.ouruNum < 0 || !i.ouruInvincible) issue("finp4: no immortal Ourumov in the storm (chr %d, invincible %d)", i.ouruNum, i.ouruInvincible);
            if (K.p2Leg == 0 && !shotBusy()) shot("finp4_blast");
            K.p4Step = 2; K.p4StepT = K.t;
        }
        if (K.p2Leg == 0 && K.p4Step == 2 && P4X(st, 4 * TPS)) {
            lg("finp4: What-If: Bond hits Ourumov and Alec during the storm");
            if (!facend_p4_test_bond_hits(0)) issue("finp4: What-If: no Ourumov to hit");
            if (!facend_p4_test_bond_hits(1)) issue("finp4: What-If: no Alec to hit");
        }
        if (K.p2Leg == 0 && K.p4Step == 2 && P4X(st, 4 * TPS + 30)) {
            ChrRecord *o = facend_p4_ourumov();
            lg("finp4: What-If storm hits: Ourumov %d (live %d invincible %d), Alec %d (alive %d)", i.ouruHitsStorm, o != NULL, i.ouruInvincible, i.alecHitsStorm, facend_role_chr(FACEND_ROLE_ALEC) != NULL);
            if (i.ouruHitsStorm < 1 || i.alecHitsStorm < 1) issue("finp4: What-If: Bond's storm hits not seen (Ourumov %d, Alec %d)", i.ouruHitsStorm, i.alecHitsStorm);
            if (!o || !i.ouruInvincible) issue("finp4: What-If: Ourumov did not stay up / immortal after Bond's hit");
            if (!facend_role_chr(FACEND_ROLE_ALEC)) issue("finp4: What-If: Alec went down from Bond's storm hit");
            K.p4Step = 3;
        }
        if (K.p2Leg != 0 && K.p4Step == 2) {
            if (!K.p4Kills && st >= 1 * TPS && i.stormLive >= 2) { K.p4Kills = facend_p4_test_bond_kills(2); lg("finp4: What-If: Bond kills %d storm soldier(s) fast", K.p4Kills); }
            if (K.p4WhatIf == 0 && st >= 2 * TPS) {   /* GM-28 t1016u: the storm is short now (Ourumov sprints) - the What-Ifs come sooner */
                K.p4WhatIf = 1;
                if (!placeAt(1950.0f, ARK_FY + 40.0f, -480.0f, &fl)) issue("finp4: What-If: no floor in room 61");
                else { face(1910.0f, ARK_FY + 20.0f, -570.0f); lg("finp4: What-If: Bond runs back up into room 61"); }
            }
            if (K.p4WhatIf == 1 && st >= 3 * TPS + 30) {
                K.p4WhatIf = 2;
                if (i.bondRoom61 < 1) issue("finp4: What-If: Bond in room 61 not seen (room %d)", bondRoom());
                if (!placeAt(1850.0f, ARK_FY + 40.0f, -1335.0f, &fl)) issue("finp4: What-If: no floor in room 65");
                else lg("finp4: What-If: Bond camps in room 65 (room %d)", bondRoom());
            }
            if (K.p4WhatIf == 2 && P4X(st, 4 * TPS + 30) && i.bondRoom65 < 1) issue("finp4: What-If: Bond in room 65 not seen (room %d)", bondRoom());
        }
        {   /* GM-28 v2 (t997u - t1000u): the railing, the surrender, Bond's weapon */
            if (i.sur && !K.gm28Sur) {
                K.gm28Sur = 1; K.gm28SurT = K.t;
                lg("finp4: GM-28 surrender (%s) at storm t %.2f s, %d ticks after Ourumov started down, Bond's jumper kills %d",
                   i.surWhy == 3 ? "Ourumov down in the hall" : i.surWhy == 4 ? "timeout" : "old trigger", K.t / 60.0f, i.absT - i.ouruRunStartT, K.gm28RailKills);
                if (K.p4Armed) K.esLetDie = 1;
            }

            if (K.p4Armed && i.sur) {
                if (i.armedFail && g_CurrentPlayer->bonddead) {
                    ChrRecord *al = facend_role_chr(FACEND_ROLE_ALEC);
                    lg("finp4: GM-28 armed path: Bond armed -> Alec shot (alive %d), Bond dead %d after %d ticks", al && facend_chr_live(al), i.bondKilled, K.t - K.gm28SurT);
                    if (al && facend_chr_live(al) && !(al->actiontype == ACT_DIE || al->actiontype == ACT_DEAD)) issue("GM-28 TEST armed: Alec still alive after Bond kept his weapon");
                    if (i.stage >= 4 && i.lines > 0 && !i.executed) issue("GM-28 TEST armed: the countdown ran on");
                    K.gm28Done = 1;
                    finish("finp4 armed: mission failed");
                    return;
                }
                if (K.t - K.gm28SurT > 20 * TPS) { issue("GM-28 TEST armed: Bond armed 20 s after the surrender - no fail (armedFail %d, Bond dead %d)", i.armedFail, g_CurrentPlayer->bonddead); finish("finp4 armed"); return; }
                K.esLetDie = 1;
                return;
            }
        }
        if (facend_phase() == FACEND_PHASE_HOSTAGE_FACILITY_X) {
            K.gm28HostLines = i.lines;
            lg("finp4: GM-28 hostage entry: surrender %d (%s), Ourumov at Alec %d (%.1f, %d ticks after), hostage lines so far %d, split samples %d bad %d (last %d Alec / %d Bond / %d other), railing max before %d",
               i.sur, i.surWhy == 1 ? "rail" : i.surWhy == 2 ? "ammo" : "-", i.ouruReach, i.ouruReachD, i.ouruReachT - i.surAt, i.lines, i.splitSamples, i.splitBad, i.splitA, i.splitB, i.splitO, i.railMaxPre);
            if (!i.sur) issue("GM-28 TEST surrender: the hostage moment came without Alec's surrender");
            if (!i.ouruReach) issue("GM-28 TEST countdown: the hostage moment came before Ourumov reached Alec");
            if (i.lines) issue("GM-28 TEST countdown: %d countdown line(s) before Ourumov reached Alec", i.lines);
            if (i.surWhy != 3) issue("GM-28 TEST surrender: Alec gave up by %s, want when Ourumov is down in the hall (t1016u)", i.surWhy == 4 ? "the timeout" : "an old trigger");
            lg("finp4: leg %d: HOSTAGE after %.2f s of storm: survivors %d spawned %d reinf %d live %d arrived %d dead %d assist %d engaged %d, Ourumov arrived %d, music flag %d hostage %d",
               K.p2Leg + 1, K.t / 60.0f, i.stormSurvivors, i.stormSpawned, i.reinforcements, i.stormLive, i.stormArrived, i.stormDead, i.stormAssist, i.stormEngaged, i.ouruArrived, i.music, portArkFacendHostage());
            if (i.stormSurvivors + i.stormSpawned < FACEND_P4_STORM_N) issue("finp4: only %d soldier(s) in the storm, want %d", i.stormSurvivors + i.stormSpawned, FACEND_P4_STORM_N);
            if (!i.ouruArrived) issue("finp4: Ourumov not behind Alec at the hostage moment");
            /* GM-28 t1016u: Ourumov sprints and is often first - his men must be around Alec by the end of the 5 s window */
            if (i.stormArrived < 1 && !K.p4NoSur && K.p2Leg == 0) { K.gm28StormChk = i.absT + FACEND_P4_UNARMED_GRACE; lg("finp4: Ourumov is at Alec before his men (arrived %d) - checked at the end of the 5 s window", i.stormArrived); }
            if (!i.music || !portArkFacendHostage()) issue("finp4: the Facility X cue is off at the hostage moment (flag %d, hook %d)", i.music, portArkFacendHostage());
            if (K.p2Leg != 0 && K.p4Kills > 0 && i.reinforcements < 1) issue("finp4: What-If: no reinforcement after Bond killed %d storm soldier(s)", K.p4Kills);
            /* GM-25 (t919u): a plant forces the tableau in the plant view - no storm phase to camp in. The room-61 /
             * room-65 What-Ifs stay for the storm path (no bomb to set: the timed blast) */
            if (K.p2Leg != 0 && !i.tableau && i.bondRoom65 < 1) issue("finp4: What-If: the room-65 camp was not seen");
            if (K.p2Leg != 0 && i.tableau) lg("finp4: What-If: the tableau was forced in the plant view - no storm phase (room 61 %d, room 65 %d)", i.bondRoom61, i.bondRoom65);
            if (i.slabLanded != 1) issue("finp4: the door slab did not come to rest");
            K.p4Mus0 = portArkMusicPhase(); K.p4MusOk = 0;
            if (K.p2Leg == 0) shot("finp4_hostage");
            K.sub = 32; K.t = 0; K.p4Step = 0; K.p4StepT = 0; return;
        }
        if (K.t > 100 * TPS) { issue("finp4: no hostage moment 100 s after the blast (stage %s, live %d arrived %d, Ourumov arrived %d)", facend_p4_stage_name(i.stage), i.stormLive, i.stormArrived, i.ouruArrived); finish("finp4 storm"); }
        return;
    case 32: {   /* the countdown */
        ChrRecord *o = facend_p4_ourumov();
        FacendBombInfo b; facend_bomb_info(&b);
        /* GM-26 (Rudi t934u): leg 1 - Bond walks back to the bomb; B from a generous distance (40 auth off the marker, the
         * view 30 deg off it) sets 3:00 at once - the countdown need not have started. A real B press (use key) */
        if (K.p2Leg == 0 && K.bkPress == 0 && K.t >= 30) {
            f32 d = facend_bomb_test_stand_far(40.0f, 30.0f);
            if (d <= 0.0f) { issue("bomb: no spot for the 3:00 reach test"); K.bkPress = 9; }
            else { K.bkPress = 1; K.bkPressT = K.t; lg("bomb: Bond back at the bomb, %.1f off it (hostage t %d, countdown %d, prompts so far %d)", d, i.hostageT, b.countdownOn, b.prompts); }
        }
        if (K.bkPress == 1 && P4X(K.t - K.bkPressT, 20)) K.p4UseT = 3;
        /* GM-26 (Rudi t939u): the kneel tableau on camera - Alec on his knees in front of Ourumov, after the 3:00 press */
        if (K.p2Leg == 0 && K.bkPress >= 2 && !K.kneelShot && i.surSt >= 3 && i.kneelX != 0.0f && !shotBusy()) {
            face((i.kneelX + i.ouruX) * 0.5f, (f32)ARK_DY + 18.0f, (i.kneelZ + i.ouruZ) * 0.5f); K.kneelShot = 1; shot("finp4_kneel"); }
        if (K.bkPress == 1 && !b.switched && K.t - K.bkPressT < 150 && (P4X(K.t - K.bkPressT, 50) || P4X(K.t - K.bkPressT, 80) || P4X(K.t - K.bkPressT, 110))) {
            lg("bomb: note: the press did not register yet - pressing again (t %d)", K.t - K.bkPressT); K.p4UseT = 4; }
        if (K.bkPress == 1 && ((b.switched && K.t - K.bkPressT >= 60) || P4X(K.t - K.bkPressT, 150))) {
            s32 rem = -1, sw = 0, on = facend_bomb_timer(&rem, &sw);
            lg("bomb: GM-26 3:00 press (hostage t %d, countdown %d): switched %d, in reach %d / out %d, prompts %d, remain %d (%d:%02d), shared timer %d remain %d switched %d",
               i.hostageT, b.countdownOn, b.switched, b.useOk, b.useFar, b.prompts, b.remain, b.remain / 3600, (b.remain / 60) % 60, on, rem, sw);
            if (!b.switched) issue("bomb: GM-26: B 40 auth off the bomb did not set 3:00 (in reach %d, out %d)", b.useOk, b.useFar);
            if (!on || !sw || rem > 3 * 60 * TPS || rem < 3 * 60 * TPS - 3 * TPS) issue("bomb: the shared timer is wrong after 3:00 (on %d remain %d switched %d)", on, rem, sw);
            if (!b.lineT[FBL_TIMER3]) issue("bomb: no \"Timer set to 3:00.\" record");
            if (b.prompts < 1) issue("bomb: GM-26: no \"Press B\" prompt near the bomb");
            if (!shotBusy()) shot("bomb_0300");
            K.bkPress = 4; }
        if (K.finshot && K.p2Leg == 0 && K.bkPress >= 4) {   /* GM-26 (t935u): shooting the bomb sets it off */
            FacendEscInfo e3; facend_esc_info(&e3);
            if (K.shStep == 0) { K.shStep = 1; K.shT = K.t; }
            if (K.shStep == 1 && K.t - K.shT >= 30) { K.esLetDie = 1; g_PlayerInvincible = 0; if (!facend_bomb_test_shoot()) issue("finshot: no planted bomb to shoot"); K.shStep = 2; K.shT = K.t; }
            if (K.shStep == 2 && portBomb6mDetonating() && !K.shDetK) K.shDetK = K.t - K.shT + 1;
            if (K.shStep == 2 && (K.shDetK || e3.exploded || K.t - K.shT > 6 * TPS)) {
                lg("finshot: %d tick(s) after Bond's round: shot detonations %d, the bomb's detonation chain at +%d, runway clock zero %d exploded %d",
                   K.t - K.shT, b.shotDet, K.shDetK - 1, e3.zero, e3.exploded);
                if (b.shotDet < 1) issue("finshot: the bomb did not register Bond's round");
                if (!K.shDetK && !e3.exploded) issue("finshot: the bomb did not go off within 6 s of the shot");
                else if (K.shDetK > 3 * TPS) issue("finshot: the blast came %d ticks after the shot, want at once", K.shDetK - 1);
                if (!shotBusy()) shot("finshot_blast");
                K.shStep = 3; K.shT = K.t;
            }
            if (K.shStep == 3 && (K.t - K.shT > 90 || g_CurrentPlayer->bonddead)) { if (!e3.bondDead && !g_CurrentPlayer->bonddead) issue("finshot: Bond survived the blast next to the bomb"); finish("finshot ok"); }
            return;
        }
        if (K.p2Leg == 0 && K.bkPress >= 4 && o && o->prop) face(o->prop->pos.f[0] / SC(), ARK_DY + 25.0f, o->prop->pos.f[2] / SC());
        if (!K.p4MusOk && portArkMusicPhase() == 2) { K.p4MusOk = 1; lg("finp4: Facility X plays %.2f s into the hostage moment", K.t / 60.0f); }
        if (K.p2Leg != 0 && P4X(K.t, 3 * TPS)) {
            K.p4HitHT = i.hostageT;
            lg("finp4: What-If: Bond (room %d) hits Ourumov during the countdown (hostage t %d)", bondRoom(), i.hostageT);
            if (!facend_p4_test_bond_hits(0)) issue("finp4: What-If: no Ourumov to hit in the countdown");
        }
        if (i.executed) {
            lg("finp4: leg %d: the shot after %.2f s of countdown: lines %d, early %d, Ourumov hits %d, Alec hits %d, music %s",
               K.p2Leg + 1, i.hostageT / 60.0f, i.lines, i.execEarly, i.ouruHitsHostage, i.alecHitsHostage, K.p4MusOk ? "Facility X" : "not yet X");
            if (K.p2Leg == 0) {
                if (i.execEarly) issue("finp4: the execution came early without a hit");
                if (i.lines < 12) issue("finp4: only %d hostage lines, want the full countdown (12)", i.lines);
                if (i.hostageT < 1400) issue("finp4: the countdown ran only %d ticks", i.hostageT);
                if (K.bkPress < 4) issue("bomb: the 3:00 switch test did not finish (step %d)", K.bkPress);
                if (!K.p4MusOk) issue("finp4: no Facility X during the countdown (music phase %d, was %d)", portArkMusicPhase(), K.p4Mus0);
                /* GM-25 (Rudi t918u / t919u): Ourumov in the middle aims at Alec; Alec gives up, walks to him and kneels */
                lg("finp4: GM-25 surrender: Ourumov %s at %.1f %.1f, Alec state %d (3 = kneeling) at hostage t %d, %.1f from Ourumov (kneel spot %.1f %.1f), assists %d, spawns before the blast %d",
                   i.ouruMid ? "in the middle" : "NOT in the middle", i.ouruX, i.ouruZ, i.surSt, i.kneelT, i.alecToOuru, i.kneelX, i.kneelZ, i.surAssist, i.spawnBeforeBlast);
                if (!i.ouruMid && !i.sur) issue("finp4: GM-25: Ourumov's spot is not the middle in front of the line");   /* GM-28 v2: with the surrender he stands behind Alec */
                if (i.surSt < 3) issue("finp4: GM-25: Alec did not kneel in front of Ourumov (state %d)", i.surSt);
                else if (i.kneelT > 900) issue("finp4: GM-25: Alec knelt only %d ticks into the countdown, want within 15 s", i.kneelT);
                if (i.surAssist) issue("finp4: GM-25: Alec's surrender walk needed %d assist(s)", i.surAssist);
                if (i.spawnBeforeBlast) issue("finp4: GM-25: %d reinforcement(s) spawned before the decoder door blew", i.spawnBeforeBlast);
                {   /* GM-26 (Rudi t933u-t939u): the AI rebuild - kneel distance, no running on the spot, no knots, the squad */
                    FacendSquadInfo sq; ArkAiInfo ai; s32 np = 0; f32 cp;
                    facend_squad_info(&sq); arkAiInfo(&ai);
                    cp = arkAiClosestPair(1480.0f, -1330.0f, 2300.0f, -380.0f, &np);
                    lg("finp4: GM-26: Alec kneels %.1f from Ourumov (original finale %.1f); AI dir %d comb %d comp %d, gotos %d arrivals %d, longest run on the spot %d ticks, stuck events %d (reroutes %d glides %d holds %d), sep pushes %d; closest pair now %.1f (%d live)",
                       i.alecToOuru, i.kneelD, ai.director, ai.combat, ai.companion, ai.gotos, ai.arrivals, ai.maxRunOnSpot, ai.stuckEvents, ai.stuckReroutes, ai.stuckGlides, ai.stuckHolds, ai.sepPushes, cp, np);
                    lg("finp4: GM-26 squad: posts upper %d glass %d lower %d, members %d live %d on post %d en route %d, deaths %d, replacements %d (arrived %d, upper %d lower %d, seen skips %d, fails %d), behave %d, nearest spawn to Bond %.1f, closest pair %.1f",
                       sq.posts[SQT_UPPER], sq.posts[SQT_GLASS], sq.posts[SQT_LOWER], sq.members, sq.live, sq.onPost, sq.enRoute, sq.deaths, sq.replSpawned, sq.replArrived, sq.replUpper, sq.replLower, sq.replSeenSkips, sq.replFails, sq.behave, sq.minSpawnDist, sq.minPairDist);
                    if (i.surSt >= 3 && i.kneelD > 0.0f && fabsf(i.alecToOuru - i.kneelD) > 10.0f) issue("finp4: GM-26: Alec kneels %.1f from Ourumov, the original finale has %.1f", i.alecToOuru, i.kneelD);
                    if (ai.maxRunOnSpot > 120) issue("finp4: GM-26: a chr ran on the spot %d ticks before the guard stepped in", ai.maxRunOnSpot);
                    if (np >= 2 && cp < 9.0f) { extern void arkAiClosestPairWho(s32 *a, s32 *b, f32 *x, f32 *z); s32 ca, cb; f32 cx, cz; arkAiClosestPairWho(&ca, &cb, &cx, &cz); issue("finp4: GM-26: two chrs stand %.1f apart (a knot: chr 0x%x and 0x%x at %.0f %.0f)", cp, (u32)ca, (u32)cb, cx, cz); }
                    if (sq.posts[SQT_UPPER] < 3) issue("finp4: GM-26: only %d walkway posts", sq.posts[SQT_UPPER]);
                    if (sq.replSpawned && sq.minSpawnDist < 100.0f) issue("finp4: GM-26: a replacement spawned %.1f from Bond", sq.minSpawnDist);
                }
            } else {
                if (!i.execEarly || i.ouruHitsHostage < 1) issue("finp4: What-If: Bond's countdown hit did not bring the execution (early %d, hits %d)", i.execEarly, i.ouruHitsHostage);
                if (K.p4HitHT < 0) issue("finp4: What-If: Bond's countdown hit was not made");
                else if (i.hostageT - K.p4HitHT > 30) issue("finp4: What-If: the execution came %d ticks after Bond's hit", i.hostageT - K.p4HitHT);
                else lg("finp4: What-If: the execution came %d ticks after Bond's hit", i.hostageT - K.p4HitHT);
            }
            K.sub = 33; K.t = 0; K.p4Step = 0; K.p4StepT = 0; K.p4UnlT = -1; K.p4Done = 0; return;
        }
        if (K.t > 40 * TPS) { issue("finp4: no shot 40 s into the hostage moment (t %d, lines %d)", i.hostageT, i.lines); finish("finp4 countdown"); }
        return; }
    case 33:   /* after the shot: unlocked, still shut; then Bond opens them */
        if (K.p4UnlT < 0 && i.unlockT >= 0) {
            K.p4UnlT = K.t;
            lg("finp4: exits unlocked %.2f s after the shot (Alec dead %d)", K.t / 60.0f, i.alecDead);
            if (K.p2Leg == 0 && !shotBusy()) shot("finp4_shot");
        }
        if (K.p4UnlT < 0) { if (K.t > 4 * TPS) { issue("finp4: the exits were not unlocked 4 s after the shot"); K.p4UnlT = K.t; } return; }
        if (K.p2Leg == 0 && i.rollAt >= 0 && P4X(i.seqT, i.rollAt + FACEND_P4_RL_TANKHIT + 20) && !shotBusy()) shot("bomb_nervous");
        /* GM-25 (t920u): leg 0 - after the cease fire Bond walks up to the cart and presses B (a real use): it rolls by
         * itself toward the conveyor; leg 1 never touches it (the fallback beat) */
        if (K.p2Leg == 0 && i.seq >= 3 && i.rollAt < 0 && !K.p4RollB) {
            if (i.seqT >= FACEND_P4_SQ_HOLD + 40) {
                if (!facend_esc_test_place_behind(4.0f)) { issue("finp4: GM-25: no floor behind the cart for the B press"); K.p4RollB = 1; }
                else { K.p4RollB = 1; K.p4RollBT = K.t; K.p4UseT = 3; lg("finp4: GM-25: Bond behind the gas-tank cart after the cease fire - B (t %d)", i.seqT); }
            }
        }
        if (K.p4RollB == 1 && K.t - K.p4RollBT > 2) {
            FacendEscInfo e2; facend_esc_info(&e2);
            if (K.t - K.p4RollBT == 30) lg("finp4: GM-25: roll %d (t %d), cart %.1f %.1f, Bond carried %d", e2.rollOn, e2.rollT, e2.cartX, e2.cartZ, e2.rollCarry);
            if (K.t - K.p4RollBT == 30 && !e2.rollStarts) issue("finp4: GM-25: B on the cart did not set it rolling");
        }
        if (K.t - K.p4UnlT <= 5 * TPS) {   /* Rudi: unlocked - they do not open by themselves */
            if (i.exitMode != 2 || i.exitLocked[0] != 0 || i.exitLocked[1] != 0 || i.exitClosed[0] != 1 || i.exitClosed[1] != 1 || (K.t - K.p4UnlT > 2 && tun.tunnelLocked != 0) || tun.tunnelDoorOpen) {   /* the tunnel door follows a tick later (the esc tick) */
                if (!K.p4LockBad++) issue("finp4: after the shot the exits must be unlocked AND still shut (mode %d, locked %d/%d, closed %d/%d open %.2f/%.2f, tunnel door locked %d open %d)",
                                          i.exitMode, i.exitLocked[0], i.exitLocked[1], i.exitClosed[0], i.exitClosed[1], i.exitOpen[0], i.exitOpen[1], tun.tunnelLocked, tun.tunnelDoorOpen);
            }
            if (P4X(K.t - K.p4UnlT, 5 * TPS)) {
                ChrRecord *o = facend_p4_ourumov();
                lg("finp4: 5 s after the unlock: doors open %.2f / %.2f (shut), tunnel door locked %d, machine %s, Alec dead %d, Ourumov %s (invincible %d)",
                   i.exitOpen[0], i.exitOpen[1], tun.tunnelLocked, facend_phase_name(facend_phase()), i.alecDead, o ? "up" : "down", i.ouruInvincible);
                if (!i.alecDead) issue("finp4: Alec is not down after the shot");
                K.p4Step = 0; K.p4StepT = K.t;
            }
            return;
        }
        if (!K.p4Done) {   /* GM-19: the film beat after the shot, then DONE */
            FacendBombInfo b; ChrRecord *o = facend_p4_ourumov();
            if (facend_phase() != FACEND_PHASE_DONE) { if (K.t > (K.p2Leg == 0 ? 16 : 32) * TPS) { issue("finp4: machine %s 16 / 32 s after the shot, want DONE", facend_phase_name(facend_phase())); K.p4Done = 1; } return; }
            K.p4Done = 1; K.p4DoneT = K.t;
            facend_bomb_info(&b);
            lg("finp4: DONE %.2f s after the shot: seq %d, volley %d, nervous chr 0x%x fired %d tank hit %d dead %d (by Ourumov %d, turned %d), Ourumov %s (invincible %d)",
               K.t / 60.0f, i.seq, i.volley, (u32)i.nervNum, i.nervFired, i.nervHitTank, i.nervDead, i.nervShotBy, i.ouruTurned, o ? "up" : "down", i.ouruInvincible);
            lg("bomb: post-shot lines ENGLAND %d HOLD %d LASTCHANCE %d WAIT %d CANTWIN %d | tank damaged %d (idx %d, fx %d, hits %d) | tanks %d/%d (blocked %d) | shield hits %d | timer remain %d switched %d",
               b.lineT[FBL_ENGLAND], b.lineT[FBL_HOLD], b.lineT[FBL_LASTCHANCE], b.lineT[FBL_WAIT], b.lineT[FBL_CANTWIN], b.tankDamaged, b.tankDamagedIdx, b.tankFx, b.tankHits, b.tanksLive, b.tanksStart, b.tanksBlocked, b.shieldHits, b.remain, b.switched);
            if (o && i.ouruInvincible) issue("finp4: Ourumov is still immortal after the film beat");
            if (!bkLineOk(&b, FBL_ENGLAND, FBL_HOLD) || !bkLineOk(&b, FBL_HOLD, FBL_LASTCHANCE) || !bkLineOk(&b, FBL_LASTCHANCE, FBL_WAIT) || !bkLineOk(&b, FBL_WAIT, FBL_CANTWIN))
                issue("bomb: the post-shot lines are missing or out of order (%d %d %d %d %d)", b.lineT[FBL_ENGLAND], b.lineT[FBL_HOLD], b.lineT[FBL_LASTCHANCE], b.lineT[FBL_WAIT], b.lineT[FBL_CANTWIN]);
            /* GM-28 #8 / #9 / #5 (Rudi t981u-t984u): no volley at Bond; the nervous soldier really fires at him (no tank clip);
             * Ourumov turns smoothly onto him, shoots him, slowly back onto Bond; every gun on Bond in the hold */
            lg("finp4: GM-28 beat: volley %d | nervous rounds %d, hits on Bond %d, tank hit %d | Ourumov's turn %d ticks, max step %.3f rad (limit %.3f), back on Bond %d | gate: held %d swept %d void %d | hold %d ticks, samples %d, looking away %d (max %d at once)",
               i.volley, i.nervRounds, i.nervBondHits, i.nervHitTank, i.turnMax, i.turnMaxStep, FACEND_P4_TURN_STEP, i.backDone, i.gateHeld, i.gateSwept, i.gateVoided, i.holdTicks, i.offAimSamples, i.offAim, i.offAimMax);
            if (i.volley) issue("finp4: GM-28 #9: %d soldier(s) fired the old brief volley at Bond", i.volley);
            if (!i.nervFired || (i.nervRounds < 1 && i.nervSaw)) issue("finp4: GM-28 #8: the nervous soldier did not really fire at Bond (fired %d, rounds %d)", i.nervFired, i.nervRounds);
            if (i.nervHitTank) issue("finp4: GM-28 #8: the nervous soldier's round was still scripted onto a tank");
            if (i.turnMaxStep > FACEND_P4_TURN_STEP + 0.001f) issue("finp4: GM-28 #8: Ourumov turned %.3f rad in one tick, want a smooth turn (<= %.3f)", i.turnMaxStep, FACEND_P4_TURN_STEP);
            if (!i.backDone) issue("finp4: GM-28 #8: Ourumov did not turn back onto Bond after the shot");
            if (i.voidRunMax > 1) issue("finp4: GM-28 #9: a soldier kept firing at Bond before the button (%d rounds in a row voided, %d voided in all, %d soldier(s))", i.voidRunMax, i.gateVoided, i.voidChrs);
            if (i.offAimMax >= 2) issue("finp4: GM-28 #5: %d soldier(s) at once looked away from Bond in the hold", i.offAimMax);
            {   FacendSquadInfo sq; facend_squad_info(&sq);   /* GM-28 #6 (Rudi t982u): many men on the catwalk, in one clean line */
                K.gm28LnSet = 1; K.gm28LnMen = sq.lineMen; K.gm28LnOff = sq.lineOff; K.gm28LnGap = sq.lineMinGap;   /* #6 is judged here (DONE, before the button) */
                lg("finp4: GM-28 catwalk line: z %.1f, %d upper posts, %d men on it (sent up %d, fails %d), worst offset %.2f, closest pair %.1f apart",
                   sq.lineZ, sq.posts[SQT_UPPER], sq.lineMen, sq.lineSpawned, sq.lineFails, sq.lineOff, sq.lineMinGap);
                if (sq.lineZ == 0.0f) issue("finp4: GM-28 #6: no catwalk line was laid out");
                else {
                    if (sq.lineMen < 6) issue("finp4: GM-28 #6: only %d men on the catwalk line, want >= 6", sq.lineMen);
                    if (sq.lineOff > 6.0f) issue("finp4: GM-28 #6: a catwalk man stands %.1f off the line (chr 0x%x post %d x %.1f, by the scene %d)", sq.lineOff, (u32)sq.lineWorstNum, sq.lineWorstPost, sq.lineWorstX, sq.lineWorstScene);
                    if (sq.lineMen >= 2 && sq.lineMinGap < 20.0f) issue("finp4: GM-28 #6: two catwalk men only %.1f apart", sq.lineMinGap);
                }
                if (!shotBusy()) shot("finp4_catwalk_line"); }
            if (b.tanksLive != b.tanksStart) issue("bomb: a gas tank blew in the finale (%d of %d left)", b.tanksLive, b.tanksStart);
            if (!i.ouruTurned || i.nervShotBy != 1 || !i.nervDead) issue("bomb: Ourumov did not shoot the nervous soldier (turned %d by %d dead %d)", i.ouruTurned, i.nervShotBy, i.nervDead);
            if (g_CurrentPlayer->bonddead) issue("bomb: Bond died in the film beat");
            {   FacendEscInfo e2; facend_esc_info(&e2);   /* GM-25 (t920u): cease fire at once, the hold, the cart roll beat */
                lg("finp4: GM-25: volley %d ticks (shot %d, hold %d), hold samples %d with fire after it %d | roll at %d by B %d fallback %d | cart rolled %.1f in %d ticks, speed %.2f .. %.2f, steered %d, Bond carried %d, done %d | nervous during the roll %d, execution during the roll %d",
                   FACEND_P4_SQ_HOLD - FACEND_P4_SQ_UNLOCK, FACEND_P4_SQ_SHOT, FACEND_P4_SQ_HOLD, i.holdChecks, i.holdFiredAfter, i.rollAt, i.rollByB, i.rollFallback,
                   e2.rollDist, e2.rollT, e2.rollMin, e2.rollMax, e2.rollSteer, e2.rollCarry, e2.rollDone, i.nervRoll, i.execRoll);
                if (i.holdFiredAfter) issue("finp4: GM-25: soldiers kept firing after Ourumov's cease fire (%d)", i.holdFiredAfter);
                if (K.p2Leg == 0) {
                    if (!i.rollByB || i.rollFallback) issue("finp4: GM-25: the beat did not key to the cart roll (by B %d fallback %d)", i.rollByB, i.rollFallback);
                    if (e2.rollDone != 1) issue("finp4: GM-25: the cart did not roll to the conveyor (done %d, %.1f rolled)", e2.rollDone, e2.rollDist);
                    if (e2.rollMax - e2.rollMin > 0.2f || e2.rollMin < FACEND_ESC_ROLL_SPEED * 0.7f) issue("finp4: GM-25: the cart did not roll evenly (%.2f .. %.2f per tick)", e2.rollMin, e2.rollMax);
                    if (e2.rollCarry < 60) issue("finp4: GM-25: Bond was not kept behind the rolling cart (%d ticks)", e2.rollCarry);
                    if (!i.nervRoll || !i.execRoll) issue("finp4: GM-25: the nervous shot / the execution did not come while the cart rolled (%d %d)", i.nervRoll, i.execRoll);
                } else if (e2.rollStarts || !i.rollFallback) issue("finp4: GM-25: leg 1 (no cart) did not take the fallback beat (roll starts %d fallback %d)", e2.rollStarts, i.rollFallback);
            }
            if (K.p2Leg == 0 ? (!b.switched) : (b.switched || b.remain <= 3 * 60 * TPS)) issue("bomb: timer for the runway wrong (switched %d remain %d)", b.switched, b.remain);
            K.p4Step = 0; K.p4StepT = K.t;
            if (K.p2Leg == 0 && !shotBusy()) shot("bomb_tank_hit");
            return;
        }
        if (K.finesc && K.p2Leg == 0) { K.sub = 40; K.t = 0; K.esStep = 0; K.esStepT = 0; K.esBad = 0; lg("finesc: the escape (5.9)"); return; }
        if (K.p2Leg != 0) { K.sub = 34; K.t = 0; return; }
        if (K.p4Step == 0 && K.gm28Rogue < 2) {   /* GM-28 #10: a glitched soldier fires at Bond before the button - Ourumov shoots him */
            FacendP4Info ri; facend_p4_info(&ri);
            if (!K.gm28Rogue) {
                if (facend_p4_test_rogue()) { FacendP4Info vp; facend_p4_info(&vp); K.gm28VoidPre = vp.gateVoided; K.gm28Rogue = 1; K.gm28RogueT = K.t; lg("finp4: GM-28 #10: a storm soldier goes rogue (real fire at Bond, before the button)"); return; }
                issue("finp4: GM-28 #10: no storm soldier for the rogue test"); K.gm28Rogue = 2; return;
            }
            if (ri.exDone < 1 && K.t - K.gm28RogueT < 8 * TPS) return;
            lg("finp4: GM-28 #10: rogue chr 0x%x: rounds voided %d, Ourumov's executions %d after %.2f s, Bond dead %d, fire gate %d, Ourumov's max turn step %.3f",
               (u32)ri.rogueNum, ri.gateVoided, ri.exDone, (K.t - K.gm28RogueT) / 60.0f, g_CurrentPlayer->bonddead, facend_fire_gate(), ri.turnMaxStep);
            if (!ri.rogueSaw && ri.gateVoided - K.gm28VoidPre <= 0) lg("finp4: GM-28 #10: n/a - the rogue had no line to Bond (Bond out of the hall)");
            else if (ri.gateVoided < 1) issue("finp4: GM-28 #10: the rogue's rounds were not voided (%d)", ri.gateVoided);
            if ((ri.rogueSaw || ri.gateVoided - K.gm28VoidPre > 0) && ri.exDone < 1) issue("finp4: GM-28 #10: Ourumov did not shoot the rogue soldier");
            if (ri.turnMaxStep > FACEND_P4_TURN_STEP + 0.001f) issue("finp4: GM-28 #10: Ourumov snapped round (%.3f rad in one tick)", ri.turnMaxStep);
            if (!shotBusy()) shot("finp4_rogue_shot");
            K.gm28Rogue = 2; return;
        }
        if (K.p4Step == 0) {
            if (!p4Front((DoorRecord *)facend_p4_exit(0))) { issue("finp4: no spot in front of door 57 (after the shot)"); K.sub = 34; K.t = 0; return; }
            lg("finp4: Bond opens the unlocked door 57 (use/B)");
            K.p4Step = 1; K.p4StepT = K.t; return;
        }
        if (K.p4Step == 1) {
            if (P4X(st, 10)) K.p4UseT = 3;
            if (P4X(st, 70)) {
                lg("finp4: door 57 after use/B: open %.2f, opened-after flag %d", i.exitOpen[0], i.exitOpenedAfter[0]);
                if (i.exitOpen[0] <= 0.05f && !i.exitOpenedAfter[0]) issue("finp4: the unlocked door 57 did not open on use/B (open %.2f)", i.exitOpen[0]);
                if (!shotBusy()) shot("finp4_door57_open");
                K.sub = 34; K.t = 0;
            }
        }
        return;
    case 40: {   /* GM-20: the gas-tank cart - pushed toward the belt with real stick input, the cover geometry, B grab / pull */
        extern s32 g_PortGotoActive, g_PortGotoStickX, g_PortGotoStickY;
        FacendEscInfo e; f32 p[3];
        s32 es = K.t - K.esStepT, dt = p4Dt;
        facend_esc_info(&e);
        if (K.esStep == 0) {
            if (K.t < 30 || shotBusy()) return;
            lg("finesc: cart on %d drawn %d pushable %d at %.1f %.1f (start %.1f %.1f), hint %d, Bond kept out %d",
               e.cartOn, e.cartDraws, e.pushable, e.cartX, e.cartZ, e.cartX0, e.cartZ0, e.hintCart, e.bondOut);
            if (!e.cartOn || e.cartDraws < 1) issue("finesc: the gas-tank cart is not in the hall (on %d, drawn %d)", e.cartOn, e.cartDraws);
            if (!e.pushable) issue("finesc: the cart is not pushable after the film beat");
            if (!facend_esc_test_place_behind(6.0f)) { issue("finesc: no floor behind the cart"); K.sub = 41; K.t = 0; K.esStep = 0; return; }
            K.esF[0] = e.cartX; K.esF[1] = e.cartZ; K.esCart0 = e.pushes;
            K.esStep = 1; K.esStepT = K.t; return;
        }
        if (K.esStep == 1) {   /* walk west into it for 4 s: the stick, nothing else */
            bondAuth(p);
            {   /* aim along the cart's line like a player would (the walk drifts a little sideways now and then) */
                f32 dth = 2.0f * (p[2] - e.cartZ);
                if (dth > 25.0f) dth = 25.0f;
                if (dth < -25.0f) dth = -25.0f;
                g_CurrentPlayer->vv_theta = 90.0f + dth;
            }
            g_CurrentPlayer->vv_verta = -6.0f;
            if (!e.rollStarts) { g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 70; }   /* GM-25: a rolled cart stands at the belt - no walk-in push */
            if (es == 50 && !shotBusy()) shot("finesc_cart_push");
            if (es % 10 == 0) lg("finesc: push t %d: Bond %.1f %.1f cart %.1f %.1f pushes %d out %d", es, p[0], p[2], e.cartX, e.cartZ, e.pushes, e.bondOut);
            if (es < 80 && !e.rollStarts) {
                f32 ex = fabsf(p[0] - e.cartX) - FACEND_ESC_CART_HX, ez = fabsf(p[2] - e.cartZ) - FACEND_ESC_CART_HZ;
                if (ex < -2.0f && ez < -2.0f && !K.esBad++) issue("finesc: Bond stands inside the cart (%.1f %.1f, cart %.1f %.1f)", p[0], p[2], e.cartX, e.cartZ);
                return;
            }
            g_PortGotoActive = 0; g_PortGotoStickY = 0;
            lg("finesc: after 80 ticks of pushing: cart %.1f %.1f (moved %.1f, %.1f toward the belt), pushes %d, push ticks %d, blocked %d, Bond %.1f %.1f, kept out %d",
               e.cartX, e.cartZ, e.cartMoved, K.esF[0] - e.cartX, e.pushes - K.esCart0, e.pushTicks, e.blocked, p[0], p[2], e.bondOut);
            if (e.rollStarts) {   /* GM-25: B already set it rolling in the film beat - it stands at the conveyor; walking into it moves nothing */
                lg("finesc: GM-25: the cart already rolled to the conveyor (B in the film beat: %.1f in %d ticks, done %d) - the walk-in push leaves it there (moved %.1f)", e.rollDist, e.rollT, e.rollDone, K.esF[0] - e.cartX);
                if (e.rollDone != 1 || e.cartX > FACEND_ESC_ROLL_END_X + 1.0f) issue("finesc: GM-25: the rolled cart is not at the conveyor (done %d, x %.1f)", e.rollDone, e.cartX);
            } else if (K.esF[0] - e.cartX < 60.0f || e.pushes - K.esCart0 < 1) issue("finesc: the cart did not roll toward the belt when Bond walked into it (moved %.1f, pushes %d)", K.esF[0] - e.cartX, e.pushes - K.esCart0);
            if (fabsf(e.cartZ - K.esF[1]) > 25.0f) lg("finesc: note: the push drifted the cart off its line (z %.1f from %.1f) - soldiers / bodies in the lane deflect Bond", e.cartZ, K.esF[1]);
            if (!facend_esc_test_place_behind(6.0f)) issue("finesc: no floor behind the cart after the push");
            bondAuth(p);
            {   /* the cover geometry with Bond right behind it: beyond the cart, behind Bond, off to the side */
                f32 bx = p[0], bz = p[2];
                s32 west = facend_esc_cover_ray(e.cartX - 220.0f, e.cartZ + 4.0f), behind = facend_esc_cover_ray(bx + 220.0f, bz), side = facend_esc_cover_ray(bx, bz + 260.0f);
                lg("finesc: cover: shooter beyond the cart %d (want 1), behind Bond %d (0), off to the side %d (0); live rounds stopped so far %d of %d", west, behind, side, e.coverBlocks, e.coverChecks);
                if (west != 1 || behind != 0 || side != 0) issue("finesc: the cart's cover is wrong (beyond %d behind %d side %d)", west, behind, side);
            }
            K.esF[2] = e.cartX; K.esStep = 2; K.esStepT = K.t; return;
        }
        if (K.esStep == 2) {   /* B: grab it, pull it back a little, let go */
            g_CurrentPlayer->vv_theta = 90.0f;
            if (P4X(es, 10)) K.p4UseT = 3;
            if (es > 30 && es < 100) { g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = -60; }
            else { g_PortGotoActive = 0; g_PortGotoStickY = 0; }
            if (P4X(es, 28)) { f32 q[3]; bondAuth(q); K.esF[3] = q[0]; K.esF[4] = q[2]; K.esF[5] = e.cartX; K.esF[6] = e.cartZ; K.esF[7] = (f32)e.blocked;
                               lg("finesc: B on the cart: grabbed %d (grabs %d)", e.grabbed, e.grabs); if (!e.grabbed) issue("finesc: B did not grab the cart"); }
            if (P4X(es, 108)) { f32 q[3]; bondAuth(q); K.esF[3] = q[0] - K.esF[3]; K.esF[4] = q[2] - K.esF[4]; K.esF[5] = e.cartX - K.esF[5]; K.esF[6] = e.cartZ - K.esF[6]; }   /* the moves while held */
            if (P4X(es, 110)) K.p4UseT = 3;
            if (P4X(es, 130)) {
                f32 bdx = K.esF[3], bdz = K.esF[4], cdx = K.esF[5], cdz = K.esF[6];
                lg("finesc: pulled with the grab: Bond moved %.1f %.1f, the cart %.1f %.1f (now at x %.1f), grabbed now %d", bdx, bdz, cdx, cdz, e.cartX, e.grabbed);
                if (bdx * bdx + bdz * bdz < 16.0f) issue("finesc: Bond did not move while holding the cart (%.1f %.1f)", bdx, bdz);
                else if ((bdx - cdx) * (bdx - cdx) + (bdz - cdz) * (bdz - cdz) > 12.0f * 12.0f) {
                    /* GM-25: after the film roll the cart stands at the conveyor - pulled back from there it slides along the
                     * belt frame (the cart's move is clipped across the pull, Bond drifts south past it); along the pull
                     * it follows and stays held */
                    if (e.rollStarts && fabsf(bdx - cdx) <= 12.0f && fabsf(bdz - cdz) <= 30.0f)
                        lg("finesc: GM-25: the pulled cart slid along the belt frame (blocked %d -> %d): it followed along the pull (x %.1f / %.1f), lagged across (z %.1f / %.1f)", (s32)K.esF[7], e.blocked, bdx, cdx, bdz, cdz);
                    else issue("finesc: the grabbed cart did not follow Bond (Bond %.1f %.1f, cart %.1f %.1f, blocked %d -> %d)", bdx, bdz, cdx, cdz, (s32)K.esF[7], e.blocked);
                }
                if (e.grabbed) issue("finesc: the second B did not let go of the cart");
                K.sub = 41; K.t = 0; K.esStep = 0; K.esStepT = 0; (void)dt;
            }
        }
        return; }
    case 41: {   /* the conveyor panel: a real use/B */
        FacendEscInfo e; s32 es = K.t - K.esStepT, f;
        facend_esc_info(&e);
        if (K.esStep == 0) {
            if (!placeAt(1600.0f, ARK_DY + 40.0f, -1225.0f, &fl)) { issue("finesc: no floor in front of the conveyor panel"); K.sub = 34; K.t = 0; return; }
            face(FACEND_ESC_BTN_X, ARK_DY + 40.0f, FACEND_ESC_BTN_Z);
            K.esStep = 5; K.esStepT = K.t; return;
        }
        if (K.esStep == 5) {   /* a look at the panel from a few steps back */
            face(FACEND_ESC_BTN_X, ARK_DY + 40.0f, FACEND_ESC_BTN_Z);
            if (es == 12 && !shotBusy()) shot("finesc_panel_view");
            if (es < 40 || shotBusy()) return;
            if (!placeAt(1600.0f, ARK_DY + 40.0f, -1241.0f, &fl)) { issue("finesc: no floor in front of the conveyor panel"); K.sub = 34; K.t = 0; return; }
            face(FACEND_ESC_BTN_X, ARK_DY + 38.0f, FACEND_ESC_BTN_Z);
            lg("finesc: Bond at the conveyor panel (drawn %d), tunnel door locked %d", e.btnDraws, e.tunnelLocked);
            {   FacendP4GeoInfo g; facend_p4geo_info(&g);   /* GM-23: one conveyor, still until the button */
                lg("finesc: conveyor: stock belt cut out %d / %d triangle(s), %d + %d quads drawn %d frame(s), running %d, travel %.1f", g.masked[0], g.masked[1], g.quads[0], g.quads[1], g.draws, g.running, g.travel);
                if (g.masked[0] < 1 || g.masked[1] < 1 || g.draws < 1) issue("finesc: the conveyor is not the rebuilt one (cut %d / %d, draws %d)", g.masked[0], g.masked[1], g.draws);
                if (g.running || g.travel != 0.0f) issue("finesc: the belt moves before the panel was pressed (running %d travel %.1f)", g.running, g.travel); }
            K.esStep = 1; K.esStepT = K.t; K.esFireN = 0; K.esSamp = 0; return;
        }
        if (K.esStep == 1) {
            face(FACEND_ESC_BTN_X, ARK_DY + 38.0f, FACEND_ESC_BTN_Z);
            if (P4X(es, 10)) K.p4UseT = 3;
            if (es < 24) return;
            lg("finesc: after use/B: pressed %d, belt %d, tunnel door %d (opening %d), distraction %d (%d soldier(s)), firing now %d",
               e.btnPressed, e.beltOn, e.tunnelDoor, e.tunnelDoorOpen, e.distractOn, e.distractN, facend_p4_firing());
            if (!e.btnPressed || !e.beltOn) issue("finesc: the conveyor button did not start the belt (pressed %d belt %d)", e.btnPressed, e.beltOn);
            if (facend_p4geo_draws(1)) issue("finesc: a roller shutter was drawn - there is none any more");
            if (!e.tunnelDoor) issue("finesc: the tunnel door behind the mouth was not found");
            if (!e.distractOn) issue("finesc: no distraction window on the button");
            {   FacendP4GeoInfo g; facend_p4geo_info(&g); K.esF[5] = g.travel; lg("finesc: conveyor after the button: running %d, travel %.1f", g.running, g.travel);
                if (!g.running) issue("finesc: the belt surface does not run after the button"); }
            if (!shotBusy()) shot("finesc_panel");
            K.esStep = 2; K.esStepT = K.t; return;
        }
        if (K.esStep == 2) {   /* the window: nobody fires; it ends after 2.5 - 3.5 s with Ourumov's order */
            face(FACEND_ESC_BELT_X, ARK_DY + 30.0f, -1262.0f);
            if (e.distractOn) { K.esSamp++; if (es > 12 && (f = facend_p4_firing()) > 0) K.esFireN++; return; }
            lg("finesc: distraction over after %d ticks: %d sample(s) with a soldier firing (of %d), order line %d, tunnel door open %d",
               e.distractT, K.esFireN, K.esSamp, e.orderLine, e.tunnelDoorOpen);
            if (e.distractT < 150 || e.distractT > 210) issue("finesc: the distraction window ran %d ticks, want 2.5 - 3.5 s", e.distractT);
            if (K.esFireN > 3) issue("finesc: soldiers fired during the distraction window (%d samples)", K.esFireN);
            if (!e.orderLine) issue("finesc: no order line after the distraction");
            if (!e.tunnelDoorOpen) issue("finesc: the tunnel door is not open after the window");
            K.sub = 42; K.t = 0; K.esStep = 0; K.esStepT = 0;
        }
        return; }
    case 42: {   /* onto the running belt by walking into it, the ride (turning, firing), the drop onto the runway */
        extern s32 g_PortGotoActive, g_PortGotoStickX, g_PortGotoStickY, g_PortTrainFire;
        FacendEscInfo e; f32 p[3]; s32 es = K.t - K.esStepT;
        facend_esc_info(&e); bondAuth(p);
        if (K.esStep == 0) {
            g_CurrentPlayer->vv_theta = 90.0f; g_CurrentPlayer->vv_verta = 0.0f;
            g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 60;
            if (e.hops > 0 || e.onBelt) {
                g_PortGotoActive = 0; g_PortGotoStickY = 0;
                lg("finesc: Bond hopped onto the belt %.2f s after walking at it (at %.1f %.1f, feet %+.1f)", es / 60.0f, p[0], p[2], p[1] - ARK_DY);
                K.esStep = 1; K.esStepT = K.t; K.esF[3] = p[2]; return;
            }
            if (es > 4 * TPS) { g_PortGotoActive = 0; g_PortGotoStickY = 0; issue("finesc: Bond did not get onto the running belt (at %.1f %.1f)", p[0], p[2]); K.sub = 34; K.t = 0; }
            return;
        }
        /* riding: no stick; he turns round and fires back at the hall */
        g_PortGotoActive = 0; g_PortGotoStickY = 0;
        g_CurrentPlayer->vv_theta = 270.0f + 40.0f * sinf(es * 0.03f);
        g_PortTrainFire = (es % 20) < 10 && es < 4 * TPS;
        if (es == 90 && !shotBusy()) shot("finesc_belt_ride");
        if (es == 60) { lg("finesc: 1 s on the belt: z %.1f (from %.1f), on belt %d, ride %d ticks", p[2], K.esF[3], e.onBelt, e.rideTicks); if (p[2] > K.esF[3] - 20.0f) issue("finesc: the belt does not carry Bond (z %.1f from %.1f)", p[2], K.esF[3]);
                       {   FacendP4GeoInfo g; facend_p4geo_info(&g); lg("finesc: conveyor on the ride: running %d, travel %.1f stock units since the button", g.running, g.travel - K.esF[5]);
                           if (!g.running || g.travel - K.esF[5] < 300.0f) issue("finesc: the belt surface does not scroll on the ride (running %d, %.1f)", g.running, g.travel - K.esF[5]); } }
        if (e.dropped && layerNow() == 3) {
            g_PortTrainFire = 0;
            lg("finesc: on the runway %.2f s after the hop: room %d at %.1f %.1f %.1f, ride %d ticks (z %.1f -> %.1f), runway by %d", es / 60.0f, bondRoom(), p[0], p[1], p[2], e.rideTicks, e.rideZ0, e.rideZ1, e.runwayBy);
            /* GM-23: no shutter - if Bond got onto the belt early (a soldier's bump during the window) he is out before
             * this check; judge the landing itself, not where he stands now */
            if (fabsf(e.landFeet - ((f32)ARK_DY - 46.7f)) > 6.0f) issue("finesc: Bond did not land on the runway ground after the drop (landing feet %.1f, now %.1f)", e.landFeet, p[1]);
            K.sub = 43; K.t = 0; K.esStep = 0; K.esStepT = 0; K.esF[4] = (f32)e.shadow; return;
        }
        if (es > 14 * TPS) { g_PortTrainFire = 0; issue("finesc: the belt did not bring Bond onto the runway in 14 s (z %.1f, room %d, dropped %d)", p[2], bondRoom(), e.dropped); K.sub = 34; K.t = 0; }
        return; }
    case 43: {   /* the runway: the pursuit out of the Facility exits, the bomb clock */
        FacendEscInfo e; s32 rem = -1, sw = 0, on;
        facend_esc_info(&e);
        on = facend_bomb_timer(&rem, &sw);
        if (KX(2 * TPS)) { extern s32 clock_drawn_flag; lg("finesc: runway +2 s: clock on %d shown %d (flag 0x%x) value %.0f shadow %d bomb remain %d (on %d switched %d), pursuit %d spawned %d", e.clockOn, e.clockShown, (u32)clock_drawn_flag, countdownTimerGetValue(), e.shadow, rem, on, sw, e.pursuitOn, e.spawned); }
        if (KX(6 * TPS) && !shotBusy()) shot("finesc_runway");
        if (K.t > 0 && K.t % (3 * TPS) == 0) lg("finesc: runway t %d: spawned %d live %d (max %d) out %d chasing %d approached %d engaged %d, slots min %d fails %d, clock %.0f shadow %d (bomb %d, stalls %d)",
                                                 K.t, e.spawned, e.live, e.liveMax, e.emerged, e.chased, e.approached, e.engaged, e.slotsMin, e.spawnFails, countdownTimerGetValue(), e.shadow, rem, e.stalls);
        if (K.t < 14 * TPS) return;
        /* GM-27: since GM-26 the first pursuers start deep in the back rooms out of Bond's view (8 - 19 legs out, the
         * first one is out after ~13 - 17 s); give the hunt up to 24 s instead of a hard 14 s */
        if ((e.emerged < 1 || e.chased < 1) && K.t < 24 * TPS) return;
        lg("finesc: runway after %.1f s: by %d, pursuit %d, spawned %d live %d (max %d), out on the runway %d, chasing %d, closed in %d, engaged %d, chr slots free min %d (now %d), clock shown %d %.0f / shadow %d (start %.0f), bomb remain %d stalls %d",
           K.t / 60.0f, e.runwayBy, e.pursuitOn, e.spawned, e.live, e.liveMax, e.emerged, e.chased, e.approached, e.engaged, e.slotsMin, chrGetNumFree(), e.clockShown, countdownTimerGetValue(), e.shadow, K.esF[4], rem, e.stalls);
        if (!e.runway || e.runwayBy != 1) issue("finesc: the runway entry was not seen as the conveyor escape (runway %d by %d)", e.runway, e.runwayBy);
        if (!e.pursuitOn || e.spawned < 4) issue("finesc: too few pursuers out of the Facility exits in %.1f s (%d)", K.t / 60.0f, e.spawned);
        if (e.emerged < 1) issue("finesc: no pursuer came out onto the runway");
        if (e.chased < 1 || (e.approached < 1 && e.engaged < 1)) issue("finesc: the pursuers do not hunt Bond (chasing %d, closed in %d, engaged %d)", e.chased, e.approached, e.engaged);
        if (e.liveMax > FACEND_ESC_PURSUE_MAX) issue("finesc: %d live pursuers, cap %d", e.liveMax, FACEND_ESC_PURSUE_MAX);
        if (e.slotsMin < 3) issue("finesc: chr slots ran low (%d free)", e.slotsMin);
        if (!e.clockOn || !e.clockShown) issue("finesc: the bomb clock is not on the HUD on the runway (on %d shown %d)", e.clockOn, e.clockShown);
        if (fabsf(countdownTimerGetValue() - (f32)e.shadow) > 2.0f) issue("finesc: the HUD clock (%.0f) is not the bomb's time (%d)", countdownTimerGetValue(), e.shadow);
        if (K.esF[4] - e.shadow < K.t - 90 || K.esF[4] - e.shadow > K.t + 90) issue("finesc: the clock ran %.0f ticks in %d ticks", K.esF[4] - e.shadow, K.t);
        if (e.shadow > 3 * 60 * TPS || e.shadow <= 0) issue("finesc: the clock on the runway is not within the 3:00 (%d)", e.shadow);
        K.sub = 44; K.t = 0; K.esStep = 0; return; }
    case 44: {   /* 00:00: the Facility goes up, Bond dies - mission failed */
        FacendEscInfo e;
        facend_esc_info(&e);
        if (K.esStep == 0) { K.esStep = 1; K.esStepT = K.t; K.esLetDie = 1; g_PlayerInvincible = 0; if (!facend_esc_test_set_remain(3 * TPS)) issue("finesc: no planted bomb to set to 00:03"); lg("finesc: the bomb clock to 00:03 (Bond on the runway, no health top-up from here)"); }
        if (KX(3 * TPS + 30) && !shotBusy()) shot("finesc_zero");
        if (!e.bondDead && K.t < 15 * TPS) return;
        lg("finesc: 00:00: zero %d, exploded %d, exit blasts %d, surround %d, bomb chain %d, Bond dead %d (%d ticks after 00:00, %.2f s after the set), Bond dead flag %d",
           e.zero, e.exploded, e.exitBlasts, e.surround, portBomb6mDetonating(), e.bondDead, e.bondDead ? e.bondDeadT - e.zeroT : -1, (K.t - K.esStepT) / 60.0f, g_CurrentPlayer->bonddead);
        if (!e.zero || !e.exploded) issue("finesc: no Facility explosion at 00:00");
        if (e.exitBlasts < 1) issue("finesc: no blasts out of the Facility exits seen from the runway");
        if (!e.bondDead || !g_CurrentPlayer->bonddead) issue("finesc: Bond survived 00:00 on the runway");
        finish("finesc ok");
        return; }
    case 34:   /* leg end */
        if (K.t < 40 || shotBusy()) return;
        if (facend_state_text(tx, (s32)sizeof tx)) lg("%s", tx);
        lg("finp4: belt connection drawn %d frame(s), shutter %d (none any more), slab %d; Bond kept off the belt %d time(s)", facend_p4geo_draws(0), facend_p4geo_draws(1), facend_p4geo_draws(2), i.clampsBelt);
        if (facend_p4geo_draws(0) < 1) issue("finp4: the belt connection was never drawn");
        if (K.p2Leg >= 2) { finish("finp4 ok"); return; }
        lg("GM-28 TESTS for finp4 leg %d:", K.p2Leg + 1); gm28Tests();
        lg("finp4: leg %d done (machine %s, roles %d), abort to the title", K.p2Leg + 1, facend_phase_name(facend_phase()), facend_roles_held());
        set_missionstate(0); musAbortCheck();
        bossRunTitleStage();
        mission_failed_or_aborted = TRUE;
        memset(K.p2Mark, 0, sizeof K.p2Mark); K.p2Shots = 0; K.p2DecApp = 0; K.p2TalkDone = 0; K.p3Placed = 0;
        K.p2Leg = 2; K.rstLeg++; K.rstCalls = 0;   /* leg 3: the finp3 squad-wipe leg + the package-4 What-Ifs */
        next(P_RSTWAIT);
        return;
    }
#undef P4X
}
/* GM-11 (t867u): the film door decoder - room-61 plate on the unlock, Alec's left hand, the room-68 plate with the
 * seal + alarm on the same tick, live HQ/LQ swap while seated, gone with the package-4 blast. */
/* GE_ARK_FINDEC photo stop: Bond to a viewpoint, look, shot; the finp2 script waits (the game runs on) */
static void decPhoto(f32 x, f32 z, f32 tx, f32 ty, f32 tz, const char *name)
{
    if (!K.findec || K.decPh) return;
    K.decPh = 1; K.decPhT = 0;
    K.decPh6[0] = x; K.decPh6[1] = z; K.decPh6[2] = tx; K.decPh6[3] = ty; K.decPh6[4] = tz;
    snprintf(K.decPhName, sizeof K.decPhName, "%s", name);
}
static s32 decPhotoTick(void)
{
    if (!K.decPh) return 0;
    g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
    K.decPhT++;
    if (K.decPh == 1) {   /* the catwalk / corridor floor, not the bottling floor below */
        f32 fl = 0;
        bondAuth(K.decRet); K.decRet[3] = g_CurrentPlayer->vv_theta;   /* GM-17: back here after the shot (the photo has no side effect on the walk) */
        if (!placeAt(K.decPh6[0], ARK_FY + 40.0f, K.decPh6[1], &fl) || fl < ARK_FY - 30.0f) issue("findec: no floor for the photo spot %.0f %.0f (%s, floor %.1f)", K.decPh6[0], K.decPh6[1], K.decPhName, fl);
        K.decPh = 2;
    }
    face(K.decPh6[2], K.decPh6[3], K.decPh6[4]);
    g_CurrentPlayer->speedtheta = 0.0f; g_CurrentPlayer->speedverta = 0.0f;
    if (K.decPh == 2 && K.decPhT >= 8 && !shotBusy()) { shot(K.decPhName); K.decPh = 3; return 1; }
    if (K.decPh == 3 && !shotBusy()) { FacendDecInfo d; facend_dec_info(&d); lg("findec: photo %s: decoder %s prop flags 0x%x rbits 0x%x flags2 0x%x regen %d, on screen %d ticks", K.decPhName, facend_dec_state_name(d.state), d.pflags, d.rbits, d.flags2, d.regen, d.onTicks);
        lg("findec: photo %s from %.0f %.0f at %.1f %.1f %.1f", K.decPhName, K.decPh6[0], K.decPh6[1], K.decPh6[2], K.decPh6[3], K.decPh6[4]); K.decPh = 0;
        placeAt(K.decRet[0], K.decRet[1] + 40.0f, K.decRet[2], NULL); g_CurrentPlayer->vv_theta = K.decRet[3];
        return 0; }
    if (K.decPhT > 4 * TPS) { issue("findec: photo %s stuck", K.decPhName); K.decPh = 0; }
    return 1;
}

static void finDecCheck(FacendP2Info *r)
{
    extern s32 portArkFacendDoorLocked(void);
    extern s32 portArkFacendPhase(void);
    extern s32 portHqMode(void);
    extern s32 portHqModeEnvFixed(void);
    extern f32 portArkFacendDoorOpenPos(void);
    extern s32 portSwitchOptionSet(const char *key, s32 value);
    static s32 lt[12], st0, hq0, prev, leg = -1;
    const char *nm0 = getenv("GE_NOMODELS");
    const s32 stock = nm0 && nm0[0] && nm0[0] != '0';   /* the ROM decoder model: no *_hq / low-poly OBJ to swap */
    FacendDecInfo d;
    char nm[48];
    facend_dec_info(&d);
    if (K.sub == 0 || leg != K.p2Leg) { memset(lt, 0, sizeof lt); st0 = 0; prev = d.state; leg = K.p2Leg; if (K.sub == 0 && d.state != FACEND_DEC_NONE) { issue("findec: leg %d: decoder state %s at level start", K.p2Leg + 1, facend_dec_state_name(d.state)); } return; }
    if (d.state != prev) {
        lg("findec: leg %d: %s -> %s (sub %d, objs %d, alive %d, p2 stage %s, sealed %d placed %d alarm %d, legacy %d)", K.p2Leg + 1, facend_dec_state_name(prev), facend_dec_state_name(d.state),
           K.sub, d.objs, d.alive, facend_p2_stage_name(r->stage), r->sealed, r->placed, r->alarm, portArkFacendPhase());
        if (d.state == FACEND_DEC_SLOT68 && (!r->placed || !r->alarm || portArkFacendPhase() < PORT_ARK_FE_SEALED)) issue("findec: plugged into the room-68 plate without the seal + alarm on the same tick (placed %d alarm %d legacy %d)", r->placed, r->alarm, portArkFacendPhase());
        if (d.state == FACEND_DEC_HAND && prev != FACEND_DEC_SLOT61) issue("findec: Alec took the decoder without it in the room-61 plate (was %s)", facend_dec_state_name(prev));
        if (d.state == FACEND_DEC_SLOT68 && prev != FACEND_DEC_HAND) issue("findec: room-68 plate without Alec's hand (was %s)", facend_dec_state_name(prev));
        if (d.state == FACEND_DEC_GONE && prev != FACEND_DEC_SLOT68) issue("findec: the blast found the decoder %s, want in the room-68 plate", facend_dec_state_name(prev));
        prev = d.state; st0 = K.total;
    }
    if (!lt[0] && (r->alarm || portArkFacendPhase() >= PORT_ARK_FE_SEALED) && d.state != FACEND_DEC_SLOT68 && d.state != FACEND_DEC_GONE) { lt[0] = 1; issue("findec: sealed / alarm before the decoder was plugged in (state %s)", facend_dec_state_name(d.state)); }
    if (!lt[1] && K.sub >= 7 && K.sub < 20 && portArkFacendDoorOpenPos() > 0.05f && d.state == FACEND_DEC_NONE) { lt[1] = 1; issue("findec: the decoder door is open with no decoder in the room-61 plate"); }
    switch (d.state) {
    case FACEND_DEC_SLOT61:
        if (!lt[2] && K.total - st0 >= 6) {
            lt[2] = 1;
            lg("findec: room-61 plate: prop flags 0x%x rooms %d %d %d %d", d.pflags, d.rooms[0], d.rooms[1], d.rooms[2], d.rooms[3]);
            lg("findec: room-61 plate: objs %d alive %d at %.1f %.1f %.1f, seat err %.2f face %.3f up %.3f, hq %d (mode %d)", d.objs, d.alive, d.x, d.y, d.z, d.seatErr, d.faceDot, d.upDot, d.hq, portHqMode());
            if (d.objs != 1 || !d.alive) issue("findec: room-61 plate: %d decoder object(s), alive %d, want 1", d.objs, d.alive);
            if (d.seatErr > 1.0f || d.faceDot < 0.95f || d.upDot < 0.95f) issue("findec: room-61 plate: seat err %.2f face %.3f up %.3f", d.seatErr, d.faceDot, d.upDot);
            if (d.hq != (stock ? -1 : portHqMode())) issue("findec: room-61 plate: mesh hq %d, mode %d%s", d.hq, portHqMode(), stock ? " (stock: want the ROM model)" : "");
            if (fabsf(d.x - FACEND_DEC_PLATE_X) > 3.0f || fabsf(d.z - FACEND_DEC_PLATE61_Z) > 4.0f) issue("findec: room-61 decoder at %.1f %.1f, want the plate %.1f %.1f", d.x, d.z, FACEND_DEC_PLATE_X, FACEND_DEC_PLATE61_Z);
            decPhoto(1872.0f, -560.0f, FACEND_DEC_PLATE_X, FACEND_DEC_PLATE_Y, FACEND_DEC_PLATE61_Z, "findec_slot61");
        }
        break;
    case FACEND_DEC_HAND:
        if (!lt[3] && K.total - st0 >= 12) {
            lt[3] = 1;
            lg("findec: in Alec's hand: alive %d attached %d hand node %d, world objs %d, took %d ticks at the plate", d.alive, d.attached, d.handNode, d.objs, d.takeT);
            if (!d.alive || !d.attached || !d.handNode) issue("findec: not in Alec's left hand (alive %d attached %d node %d)", d.alive, d.attached, d.handNode);
            if (d.objs != 0) issue("findec: %d decoder object(s) left in the world with it in Alec's hand", d.objs);
            if (d.takeT < 20) issue("findec: Alec pulled it out in %d ticks (no visible reach)", d.takeT);
        }
        if (!lt[4] && K.total - st0 >= 10) { lt[4] = 1; decPhoto(1924.0f, -543.0f, r->alecX, r->alecY + 4.0f, r->alecZ, "findec_hand"); }
        if (!lt[8] && facend_phase() >= FACEND_PHASE_SEAL_AND_SPRINT) { lt[8] = 1; decPhoto(1908.0f, -592.0f, r->alecX, r->alecY + 4.0f, r->alecZ, "findec_hand_inside"); }
        break;
    case FACEND_DEC_SLOT68:
        if (!lt[5] && K.total - st0 >= 6) {
            lt[5] = 1; hq0 = portHqMode();
            lg("findec: room-68 plate: prop flags 0x%x rooms %d %d %d %d", d.pflags, d.rooms[0], d.rooms[1], d.rooms[2], d.rooms[3]);
            lg("findec: room-68 plate: objs %d alive %d at %.1f %.1f %.1f, seat err %.2f face %.3f up %.3f, hq %d (mode %d), plug %d ticks, locked %d", d.objs, d.alive, d.x, d.y, d.z, d.seatErr, d.faceDot, d.upDot, d.hq, hq0, d.plugT, portArkFacendDoorLocked());
            if (d.objs != 1 || !d.alive) issue("findec: room-68 plate: %d decoder object(s), alive %d, want 1", d.objs, d.alive);
            if (d.seatErr > 1.0f || d.faceDot < 0.95f || d.upDot < 0.95f) issue("findec: room-68 plate: seat err %.2f face %.3f up %.3f", d.seatErr, d.faceDot, d.upDot);
            if (d.hq != (stock ? -1 : hq0)) issue("findec: room-68 plate: mesh hq %d, mode %d%s", d.hq, hq0, stock ? " (stock: want the ROM model)" : "");
            if (fabsf(d.x - FACEND_DEC_PLATE_X) > 3.0f || fabsf(d.z - FACEND_DEC_PLATE68_Z) > 4.0f) issue("findec: room-68 decoder at %.1f %.1f, want the plate %.1f %.1f", d.x, d.z, FACEND_DEC_PLATE_X, FACEND_DEC_PLATE68_Z);
            if (d.attached) issue("findec: still attached to Alec's hand after the plug");
            decPhoto(1908.0f, -592.0f, FACEND_DEC_PLATE_X, FACEND_DEC_PLATE_Y, FACEND_DEC_PLATE68_Z, "findec_slot68");
            if (K.p2Leg == 0 && !stock && !portHqModeEnvFixed()) { portSwitchOptionSet("hq_mode", !hq0); lt[6] = 1; }
        }
        if (lt[6] == 1 && K.total - st0 >= 66) {
            lt[6] = 2;
            facend_dec_info(&d);
            lg("findec: live swap: mode %d -> mesh hq %d, objs %d alive %d seat err %.2f", portHqMode(), d.hq, d.objs, d.alive, d.seatErr);
            if (d.hq != !hq0 || d.objs != 1 || !d.alive) issue("findec: live HQ/LQ swap on the plugged decoder: mesh hq %d, want %d (objs %d alive %d)", d.hq, !hq0, d.objs, d.alive);
            snprintf(nm, sizeof nm, "findec_slot68_%s", hq0 ? "lq" : "hq"); decPhoto(1908.0f, -592.0f, FACEND_DEC_PLATE_X, FACEND_DEC_PLATE_Y, FACEND_DEC_PLATE68_Z, nm);
            portSwitchOptionSet("hq_mode", hq0);
        }
        if (lt[6] == 2 && K.total - st0 >= 130) {
            lt[6] = 3;
            facend_dec_info(&d);
            if (d.hq != hq0) issue("findec: swap back: mesh hq %d, want %d", d.hq, hq0);
            else lg("findec: swap back to hq %d ok", hq0);
            if (K.findec) { lt[9] = 1; }
        }
        break;
    case FACEND_DEC_GONE:
        if (!lt[7] && K.total - st0 >= 6) {
            lt[7] = 1;
            lg("findec: after the blast: objs %d, plates 61 %d hand %d 68 %d gone %d", d.objs, d.n61, d.nHand, d.n68, d.nGone);
            if (d.objs != 0) issue("findec: %d decoder object(s) survived the door blast", d.objs);
            if (d.n61 != 1 || d.nHand != 1 || d.n68 != 1 || d.nGone != 1) issue("findec: transition counts 61 %d hand %d 68 %d gone %d, want 1 each", d.n61, d.nHand, d.n68, d.nGone);
        }
        break;
    }
}


/* GM-23 (Rudi t907u "designe das foerderband von grund auf neu sodass es wie aus einem Guss aussieht"): the conveyor of
 * the bottling room from the player's eye - views with the belt still and running, the open mouth (no shutter any
 * more, Rudi t923u / t924u) and the tunnel behind it, ride views - and the geometry checks: the stock belt pieces of rooms 66 / 67 masked out at DL load, the one new belt
 * drawn, its surface scrolls only while running (80 auth/s), Bond kept out of the corner footprint. Bond invincible. */
static const struct { f32 bx, bz, lx, ly, lz; s32 mode; const char *name; s32 inTunnel; } kFB[] = {
    { 1640.0f, -1060.0f, 1560.0f, 26.0f, -990.0f, 0, "finbelt_corner", 0 },
    { 1612.0f, -1250.0f, 1566.0f, 22.0f, -1040.0f, 0, "finbelt_along", 0 },
    { 1615.0f, -1185.0f, 1566.0f, 24.0f, -1269.0f, 0, "finbelt_mouth", 0 },
    { 1530.0f, -1110.0f, 1566.0f, 14.0f, -1170.0f, 0, "finbelt_west", 0 },
    { 1600.0f, -1000.0f, 1470.0f, 30.0f, -974.0f, 0, "finbelt_niche", 0 },
    { 1606.0f, -1130.0f, 1566.0f, 6.0f, -1150.0f, 0, "finbelt_frame", 0 },
    { 1612.0f, -1035.0f, 1566.0f, 8.0f, -1005.0f, 0, "finbelt_incline_low", 0 },
    { 1610.0f, -950.0f, 1560.0f, 22.0f, -990.0f, 0, "finbelt_curve", 0 },
    { 1594.0f, -1240.0f, 1566.0f, 12.0f, -1269.0f, 0, "finbelt_mouth_low", 0 },
    { 1565.7f, -1225.0f, 1566.0f, 22.0f, -1340.0f, 0, "finbelt_tunnel", 0 },
    { 1565.7f, -1285.0f, 1566.0f, 20.0f, -1360.0f, 0, "finbelt_tunnel_in", 1 },
    { 1565.7f, -1335.0f, 1566.0f, 24.0f, -1200.0f, 0, "finbelt_tunnel_back", 0 },
    { 1612.0f, -1250.0f, 1566.0f, 22.0f, -1040.0f, 2, "finbelt_along_run", 0 },
    { 1615.0f, -1185.0f, 1566.0f, 24.0f, -1269.0f, 2, "finbelt_mouth_run", 0 },
    { 1565.7f, -1120.0f, 1566.0f, 20.0f, -1300.0f, 3, "finbelt_ride", 0 },
    { 1565.7f, -1180.0f, 1566.0f, 26.0f, -1000.0f, 3, "finbelt_ride_back", 0 },
};
#define FB_N ((s32)(sizeof kFB / sizeof kFB[0]))
static void finbeltSpec(void)
{
    extern void portConsoleRunLine(const char *line);
    FacendP4GeoInfo g;
    f32 p[3], fl = 0;
    if (g_CurrentPlayer->bondhealth < 1.0f) g_CurrentPlayer->bondhealth = 1.0f;
    facend_p4geo_info(&g);
    switch (K.sub) {
    case 0:
        if (K.t < 60) return;
        portConsoleRunLine("ark_finale");
        K.sub = 1; K.t = 0; K.fbI = 0; K.fbT = 0; return;
    case 1:
        if (K.t < 90) return;
        lg("finbelt: belt on %d, stock tris masked room 66 %d / room 67 %d (of %d / %d belt tris found), quads %d / %d, draws %d",
           g.on, g.masked[0], g.masked[1], g.found[0], g.found[1], g.quads[0], g.quads[1], g.draws);
        if (!g.on) issue("finbelt: the belt is not drawn in this level");
        K.sub = 2; K.t = 0; return;
    case 2: {   /* one view: place, face, settle, shoot (counted in frames: K.t runs in ticks, 1..3 per frame) */
        s32 m;
        if (K.fbI >= FB_N) { K.sub = 4; K.t = 0; return; }
        m = kFB[K.fbI].mode;
        if (K.fbT == 0) {
            facend_p4geo_test_view(1, m >= 2);
            if (!placeAt(kFB[K.fbI].bx, ARK_DY + 40.0f, kFB[K.fbI].bz, &fl)) { issue("finbelt: no floor for view %s", kFB[K.fbI].name); K.fbI++; return; }
            bondAuth(p);
            lg("finbelt: view %s: Bond %.1f %.1f %.1f (feet %+.1f) room %d, mode %d", kFB[K.fbI].name, p[0], p[1], p[2], p[1] - ARK_DY, bondRoom(), m);
        }
        face(kFB[K.fbI].lx, ARK_DY + kFB[K.fbI].ly, kFB[K.fbI].lz);
        K.fbT++;
        if (K.fbT == 20) { K.fbPhase = g.travel; K.fbDraw0 = g.draws; K.fbTot0 = K.total; }
        if (K.fbT == 50) {
            f32 d = g.travel - K.fbPhase, want = m >= 2 ? (K.total - K.fbTot0) / 60.0f * FACEND_ESC_BELT_SPEED / (f32)ARK_FA : 0.0f;
            lg("finbelt: view %s: belt travel %.2f stock units in %d ticks (want %.2f, running %d), draws +%d in 30 frames (room draws 66 %d / 67 %d so far)", kFB[K.fbI].name, d, K.total - K.fbTot0, want, g.running, g.draws - K.fbDraw0, g.drawsR[0], g.drawsR[1]);
            if (m >= 2 && fabsf(d - want) > 0.1f * want + 8.0f) issue("finbelt: %s: the running belt moved %.1f stock units, want %.1f (80 auth/s)", kFB[K.fbI].name, d, want);
            if (m < 2 && fabsf(d) > 0.01f) issue("finbelt: %s: the belt moved %.2f while stopped", kFB[K.fbI].name, d);
            if (g.draws - K.fbDraw0 < 20 && !kFB[K.fbI].inTunnel) issue("finbelt: %s: the belt was drawn in only %d of 30 frames", kFB[K.fbI].name, g.draws - K.fbDraw0);
            shot(kFB[K.fbI].name);
        }
        if (K.fbT > 50 && !shotBusy()) { K.fbI++; K.fbT = 0; }
        return; }
    case 4:
        facend_p4geo_test_view(0, 0);
        if (facend_p4geo_draws(1)) issue("finbelt: a roller shutter was drawn (%d frames) - there is none any more", facend_p4geo_draws(1));
        lg("finbelt: %d views; belt quads %d / %d (max %d), stock tris masked %d / %d (room 66 / 67)", FB_N, g.quads[0], g.quads[1], g.quadMax, g.masked[0], g.masked[1]);
        if (g.masked[0] < 1 || g.masked[1] < 1) issue("finbelt: the stock belt is not cut out of both rooms (%d / %d)", g.masked[0], g.masked[1]);
        if (g.over) issue("finbelt: the conveyor quad buffer overflowed");
        K.sub = 5; K.t = 0; K.bwT = 0;
        return;
    case 5: {   /* GM-26 (Rudi t936u): the whole belt walkable - niche, curve, incline, tunnel - with real stick input */
        f32 x, y, z, sy = 0, su = -1, tx, ty, tz, feet;
        if (K.bwT == 0) {
            facend_esc_test_open_tunnel();
            facend_p4geo_test_view(1, 0);   /* the belt stands still, drawn */
            {   f32 u0;
                for (u0 = 30.0f; u0 <= 590.0f; u0 += 10.0f) { facend_p4geo_belt_point(u0, &x, &y, &z); if (facend_esc_test_put_on(x, y, z)) break; }
                if (u0 > 590.0f) { issue("finbelt: GM-26: no tile under the belt's niche end (%.1f %.1f %.1f, belt on %d)", x, y, z, facend_p4geo_belt_point(0.0f, NULL, NULL, NULL)); finish("finbelt ok"); return; }
                K.bwU = u0; K.bwBestU = u0;
                lg("finbelt: GM-26 walk: the first floor under the belt at %.0f stock units from the niche end (%.1f auth)", u0, u0 * (f32)ARK_FA);
                /* the niche (x 7532 .. 8080, inside the hall's west wall) is a recess with no stock floor tiles: walkable from the
                 * wall opening (u 548) on - Bond must get on within 20 units of it */
                if (u0 > 568.0f) issue("finbelt: GM-26: no floor under the belt %.1f auth past the niche opening", (u0 - 548.0f) * (f32)ARK_FA); } K.bwStill = K.bwOff = K.bwBad = K.bwShots = 0; K.bwDevMax = 0.0f; K.bwFT0 = facend_p4geo_belt_floor_ticks();
            lg("finbelt: GM-26 walk: Bond on the niche end at %.1f %.1f %.1f (belt %.0f stock units: curve %.0f..%.0f, incline from %.0f)", x, y, z, facend_p4geo_belt_len(3), facend_p4geo_belt_len(0), facend_p4geo_belt_len(1), facend_p4geo_belt_len(2));
        }
        K.bwT += g_ClockTimer > 0 ? g_ClockTimer : 1;
        bondAuth(p); feet = g_CurrentPlayer->prop->pos.y / SC() - g_CurrentPlayer->eyeheight / SC();
        if (facend_p4geo_belt_surface(p[0], p[2], &sy, &su)) {
            f32 dev = fabsf(feet - sy);
            if (K.bwT > 20 && dev > K.bwDevMax) K.bwDevMax = dev;
            if (K.bwT > 20 && dev > 6.0f) K.bwBad++;
            if (su > K.bwBestU + 2.0f) { K.bwBestU = su; K.bwStill = 0; } else K.bwStill += g_ClockTimer;
            K.bwU = su;
        } else { K.bwOff++; K.bwStill += g_ClockTimer; }
        facend_p4geo_belt_point(K.bwBestU + 160.0f, &tx, &ty, &tz);
        face(tx, ty + 30.0f, tz);
        g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 70;
        if (!shotBusy()) {
            if (!(K.bwShots & 1) && K.bwBestU > facend_p4geo_belt_len(0) * 0.5f) { K.bwShots |= 1; shot("belt_walk_niche"); }
            else if (!(K.bwShots & 2) && K.bwBestU > (facend_p4geo_belt_len(0) + facend_p4geo_belt_len(1)) * 0.5f) { K.bwShots |= 2; shot("belt_walk_curve"); }
            else if (!(K.bwShots & 4) && K.bwBestU > facend_p4geo_belt_len(2) + 150.0f) { K.bwShots |= 4; shot("belt_walk_incline"); }
            else if (!(K.bwShots & 8) && K.bwBestU > facend_p4geo_belt_len(3) - 450.0f) { K.bwShots |= 8; shot("belt_walk_tunnel"); }
        }
        if (K.bwBestU >= facend_p4geo_belt_len(3) - 300.0f || K.bwStill > 4 * TPS || K.bwT > 60 * TPS) {
            g_PortGotoActive = 0; g_PortGotoStickY = 0;
            lg("finbelt: GM-26 walk: %.0f of %.0f stock units in %.1f s (on the surface: max deviation %.1f auth, %d tick(s) > 6, %d tick(s) off the belt), Bond at %.1f %.1f %.1f, belt floor ticks %d",
               K.bwBestU, facend_p4geo_belt_len(3), K.bwT / 60.0f, K.bwDevMax, K.bwBad, K.bwOff, p[0], p[1], p[2], facend_p4geo_belt_floor_ticks() - K.bwFT0);
            if (K.bwBestU < facend_p4geo_belt_len(3) - 300.0f) issue("finbelt: GM-26: the walk along the belt stopped at %.0f of %.0f stock units (%s)", K.bwBestU, facend_p4geo_belt_len(3),
                                                                   K.bwBestU < facend_p4geo_belt_len(0) ? "the niche" : K.bwBestU < facend_p4geo_belt_len(1) ? "the curve" : K.bwBestU < facend_p4geo_belt_len(2) ? "before the incline" : "the incline / tunnel");
            if (K.bwBad > 10) issue("finbelt: GM-26: Bond's feet left the belt surface %d tick(s) (max %.1f auth)", K.bwBad, K.bwDevMax);
            if (K.bwOff > 30) issue("finbelt: GM-26: Bond was off the belt %d tick(s) on the walk", K.bwOff);
            facend_p4geo_test_view(0, 0);
            finish("finbelt ok");
        }
        return; }
    }
}

/* GM-24 (Rudi): the film roll-cage cart (port_ark_fin_esc.c, Data/Models/facend_cart.obj) and Rudi's gas canister on
 * every white canister of Facility + Runway (kHqObj ark 2: PgastankZ / PgasbarrelZ / PgasbarrelsZ ->
 * ge_canister_*.obj). Views from the player's eye + the model checks. Bond invincible; placeAt only frames the views. */
extern const char *portModelInstObj(Model *m);
extern void portDynPeak(s32 *gfxPeak, s32 *gfxCap, s32 *vtxPeak, s32 *vtxCap, s32 *allGfx, s32 *allVtx, s32 *overflows, s32 *nearFull, s32 *maxPct10);
static const char *fcKind(s32 o) { return o == PROP_GASTANK ? "gas tank" : o == PROP_GASBARREL ? "drum" : "drum cluster"; }
/* ------------------------------------------------------------------ GM-27 GE_ARK_ARKAI: the tactical combat layer
 * Per zone (Dam / Facility / Runway): an enrolled soldier with Bond behind him (no combat), a far sighting
 * (SUSP before COMBAT), the fight (bursts, pauses, reloads, no round into cover / a comrade), Bond's rounds beside
 * him (suppression / duck), Bond out of sight (search at the last known spot, no X-ray), a second soldier with Bond
 * popping up close (startle: no round, smooth turn), a third one put on the same line (fan out / side step); then the
 * switch (ark_combat_ai 0 -> every soldier back to the stock AI, 1 -> enrolled again), call-outs, the overlay.
 * The harness only puts Bond (and once a soldier) somewhere and looks - every reaction is the AI's own. */
#include "port_ark_ai_tac.h"
#include "port_ark_ai_env.h"
static struct {
    s32 z, step, k, g1, g2, g3, t0, suspT, combatT, searchT, surpT, rb0, fireOn, shotDone, zonesRun;
    f32 old[3], dmin, d0, suppMax, ang0, lk[2];
    s32 ducks0, spreads0, steps0;
    s32 behindBad, orderOk, orderBad, suppOk, lkpOk, surpOk, spreadOk, nSurp, lkMoved, lkMovedT, lkCoverT, marks0;
    s32 tried[64], nTried, zTries, hearBad, quietOk, see5, magSet;
} AQ = { .g1 = -1, .g2 = -1, .g3 = -1 };
static ChrRecord *aqChr(s32 i) { extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots; return (i >= 0 && i < g_NumChrSlots) ? &g_ChrSlots[i] : NULL; }
static s32 aqAlive(ChrRecord *c) { return c && c->model && c->prop && !chrIsDead(c) && c->actiontype != ACT_DIE && c->actiontype != ACT_DEAD; }
static s32 aqInfo(s32 i, ArkTacChrInfo *o) { ChrRecord *c = aqChr(i); if (!aqAlive(c)) { memset(o, 0, sizeof *o); return 0; } return arkTacChrInfo(c, o); }
static s32 aqPick(s32 zone, s32 ex1, s32 ex2, f32 minSep)
{
    extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots;
    f32 s = SC();
    for (s32 i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i]; ArkTacChrInfo o; s32 ok = 1;
        { s32 tr = 0; for (s32 q = 0; q < AQ.nTried; q++) tr |= AQ.tried[q] == i; if (tr) continue; }
        if (i == ex1 || i == ex2 || !aqAlive(c) || !arkTacChrInfo(c, &o) || o.zone != zone || o.st != ARK_TAC_IDLE) continue;
        if (c->actiontype == ACT_ANIM || c->actiontype == ACT_ARGH) continue;
        for (s32 e = 0; e < 2; e++) { ChrRecord *x = aqChr(e ? ex2 : ex1);
            if (aqAlive(x) && sqrtf(((x->prop->pos.x - c->prop->pos.x) / s) * ((x->prop->pos.x - c->prop->pos.x) / s) + ((x->prop->pos.z - c->prop->pos.z) / s) * ((x->prop->pos.z - c->prop->pos.z) / s)) < minSep) ok = 0; }
        if (ok) return i;
    }
    return -1;
}
/* Bond at r auth from the soldier at yaw offset off (rad, 0 = straight in front), facing him; 1 = placed */
static s32 aqPlaceRel(ChrRecord *c, f32 off, f32 r)
{
    extern f32 getsubroty(Model *);
    f32 s = SC(), gx = c->prop->pos.x / s, gy = c->prop->pos.y / s, gz = c->prop->pos.z / s, a = getsubroty(c->model) + off, fl = 0;
    if (!placeAt(gx + r * sinf(a), gy + 18.0f, gz + r * cosf(a), &fl) || fabsf(fl - (gy - 22.0f)) > 25.0f) return 0;
    face(gx, gy + 14.0f, gz);
    return 1;
}
static f32 aqOffDeg(ChrRecord *c)
{
    extern f32 getsubroty(Model *);
    f32 b[3], s = SC(), a; bondAuth(b);
    a = atan2f(b[0] - c->prop->pos.x / s, b[2] - c->prop->pos.z / s) - getsubroty(c->model);
    while (a > M_PI_F) a -= M_TAU_F;
    while (a < -M_PI_F) a += M_TAU_F;
    return fabsf(a) * 57.29578f;
}
static f32 aqDist2(ChrRecord *c, f32 x, f32 z) { f32 s = SC(), dx = c->prop->pos.x / s - x, dz = c->prop->pos.z / s - z; return sqrtf(dx * dx + dz * dz); }
static const char *aqZn(s32 z) { return z == 1 ? "dam" : z == 2 ? "facility" : "runway"; }
static void aqNextZone(void) { AQ.zTries = 0; AQ.z++; AQ.step = 0; AQ.k = 0; AQ.g1 = AQ.g2 = AQ.g3 = -1; K.t = 0; g_PortTrainFire = 0; }
static void arkaiSpec(void)
{
    extern void portConsoleRunLine(const char *line);
    ArkTacChrInfo o, o2;
    ArkTacInfo ti;
    ChrRecord *c;
    f32 s = SC(), b[3];
    g_PlayerInvincible = 1;
    if (g_CurrentPlayer->bondhealth < 1.0f) g_CurrentPlayer->bondhealth = 1.0f;
    if (AQ.z == 0) {   /* census */
        if (K.t < 4 * TPS) return;
        { extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots; s32 n[4] = { 0 }, all = 0;
          for (s32 i = 0; i < g_NumChrSlots; i++) { ArkTacChrInfo q; if (aqAlive(&g_ChrSlots[i])) { all++; if (arkTacChrInfo(&g_ChrSlots[i], &q) && q.zone >= 1 && q.zone <= 3) n[q.zone]++; } }
          arkTacInfo(&ti);
          lg("arkai: census - %d live chrs, tactical layer: dam %d facility %d runway %d (active %d, switch %d, overlay %d)", all, n[1], n[2], n[3], ti.active, arkTacCombatOn(), arkTacDebugOn());
          if (!ti.active) issue("arkai: the tactical layer is not active in Arkhangelsk (ark_combat_ai default 1)");
          for (s32 z = 1; z <= 3; z++) if (!n[z]) issue("arkai: no soldier of the %s enrolled in the tactical layer", aqZn(z)); }
        AQ.z = 1; AQ.step = 0; K.t = 0; return;
    }
    if (AQ.z >= 1 && AQ.z <= 3) {
        switch (AQ.step) {
        case 0:   /* pick the first soldier, Bond behind him */
            if (AQ.g1 < 0) { AQ.g1 = aqPick(AQ.z, -1, -1, 0); AQ.k = 0; if (AQ.g1 < 0) { issue("arkai %s: no idle soldier of the tactical layer to test", aqZn(AQ.z)); aqNextZone(); return; }
                if (!AQ.zTries) AQ.zonesRun++; c = aqChr(AQ.g1); lg("arkai %s: soldier 0x%x (body %d, item %d)", aqZn(AQ.z), (u32)(u16)c->chrnum, c->bodynum, c->weapons_held[0] && c->weapons_held[0]->weapon ? c->weapons_held[0]->weapon->weaponnum : -1); }
            c = aqChr(AQ.g1);
            if (!aqAlive(c)) { AQ.g1 = -1; return; }
            { static const f32 kr[4] = { 110, 140, 90, 170 }; s32 ok = 0;
              while (!ok && AQ.k < 12) { ok = aqPlaceRel(c, M_PI_F + ((AQ.k % 3) - 1) * 0.3f, kr[AQ.k / 3]); AQ.k++; }
              if (!ok) { lg("arkai %s: no spot behind the soldier - behind check skipped", aqZn(AQ.z)); AQ.step = 2; AQ.k = 0; K.t = 0; return; } }
            AQ.step = 1; K.t = 0; return;
        case 1:   /* behind: no combat */
            c = aqChr(AQ.g1);
            if (!aqInfo(AQ.g1, &o)) { AQ.g1 = -1; AQ.step = 0; return; }
            if ((o.st == ARK_TAC_COMBAT || o.st == ARK_TAC_SURPRISE) && aqOffDeg(c) > 115.0f && !AQ.behindBad) { AQ.behindBad = 1; issue("arkai %s: the soldier went into combat with Bond %.0f deg behind him (no noise)", aqZn(AQ.z), aqOffDeg(c)); }
            if (K.t < 2 * TPS) return;
            if (!AQ.fireOn) {
                lg("arkai %s: behind for 2 s: state %s, awareness %.2f, Bond %.0f deg off his facing", aqZn(AQ.z), arkTacStateName(o.st), o.aware, aqOffDeg(c));
                if (o.st != ARK_TAC_IDLE || getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_WPPKSIL) { AQ.step = 2; AQ.k = 0; K.t = 0; return; }
                arkTacInfo(&ti); AQ.fireOn = K.t; AQ.rb0 = ti.hearQuiet; AQ.ducks0 = ti.hearLoud;
            }
            {   /* two silenced rounds away from him: he may hear something (SUSP), never a straight alert */
                f32 b2[3]; bondAuth(b2);
                face(b2[0] + (b2[0] - c->prop->pos.x / s), b2[1] + 30.0f, b2[2] + (b2[2] - c->prop->pos.z / s));
                g_PortTrainFire = (K.t - AQ.fireOn) < 30 && ((K.t - AQ.fireOn) % 14) < 4;
                if ((o.st == ARK_TAC_SEARCH || o.st == ARK_TAC_COMBAT) && !o.confirms && o.stimKind != ARK_EV_RADIO) AQ.hearBad = o.st;   /* M2: a comrade's radio call is not the rounds */   /* M2: turning to the noise he may really see Bond (a confirm) */
                if (K.t - AQ.fireOn < 70) return;
                g_PortTrainFire = 0; AQ.fireOn = 0; arkTacInfo(&ti);
                lg("arkai %s: two silenced rounds behind him: state %s, heard quiet %d loud %d", aqZn(AQ.z), arkTacStateName(o.st), ti.hearQuiet - AQ.rb0, ti.hearLoud - AQ.ducks0);
                if (AQ.hearBad && ti.hearQuiet == AQ.rb0 && ti.hearLoud == AQ.ducks0) lg("arkai %s: he went to %s, but he heard none of the rounds (quiet 0, loud 0) - another cue (comrade / alarm), not judged", aqZn(AQ.z), arkTacStateName(AQ.hearBad));
                else if (AQ.hearBad) issue("arkai %s: silenced rounds behind an idle soldier sent him straight to %s", aqZn(AQ.z), arkTacStateName(AQ.hearBad));
                if (ti.hearQuiet > AQ.rb0) AQ.quietOk++;
                AQ.hearBad = 0;
            }
            AQ.step = 2; AQ.k = 0; K.t = 0; return;
        case 2: {   /* a far spot in clear view */
            static const f32 kr[5] = { 320, 260, 210, 170, 130 }; static const f32 ko[3] = { 0.0f, 0.35f, -0.35f };
            c = aqChr(AQ.g1);
            if (!aqInfo(AQ.g1, &o)) { AQ.g1 = -1; AQ.step = 0; return; }
            if (o.st != ARK_TAC_IDLE && o.st != ARK_TAC_SUSP) { lg("arkai %s: soldier not idle (%s) - wait", aqZn(AQ.z), arkTacStateName(o.st)); if (K.t > 12 * TPS) { AQ.step = 4; K.t = 0; } return; }
            if (AQ.k > 0 && K.t >= 3) {
                if (arkTacRawSee(c) && aqOffDeg(c) < 60.0f) { AQ.step = 3; K.t = 0; AQ.suspT = AQ.combatT = -1; bondAuth(b); lg("arkai %s: Bond in view at %.0f auth, %.0f deg off", aqZn(AQ.z), aqDist2(c, b[0], b[2]), aqOffDeg(c)); return; }
            }
            if (AQ.k == 0 || K.t >= 3) {
                if (AQ.k >= 15) {
                    if (AQ.nTried < 64) AQ.tried[AQ.nTried++] = AQ.g1;
                    if (++AQ.zTries < 20) { lg("arkai %s: soldier 0x%x has no far spot in clear view - the next one", aqZn(AQ.z), (u32)(u16)c->chrnum); AQ.g1 = -1; AQ.step = 0; K.t = 0; return; }
                    lg("arkai %s: no soldier with a far spot in clear view - perception order check skipped", aqZn(AQ.z)); AQ.step = 4; K.t = 0; return; }
                aqPlaceRel(c, ko[AQ.k % 3], kr[AQ.k / 3]); AQ.k++; K.t = 0;
            }
            return; }
        case 3:   /* perception: SUSP before COMBAT */
            c = aqChr(AQ.g1);
            if (!aqInfo(AQ.g1, &o)) { AQ.g1 = -1; AQ.step = 0; return; }
            if (o.st == ARK_TAC_SUSP && AQ.suspT < 0) AQ.suspT = K.t;
            if ((o.st == ARK_TAC_COMBAT || o.st == ARK_TAC_SURPRISE) && AQ.combatT < 0) {
                AQ.combatT = K.t;
                lg("arkai %s: SUSP at %d ticks, %s at %d ticks", aqZn(AQ.z), AQ.suspT, arkTacStateName(o.st), AQ.combatT);
                if (AQ.suspT >= 0 && AQ.combatT - AQ.suspT >= 6) AQ.orderOk++;
                else { AQ.orderBad++; issue("arkai %s: a far sighting went to combat without the suspicious stage (SUSP %d, combat %d ticks)", aqZn(AQ.z), AQ.suspT, AQ.combatT); }
                AQ.step = 4; K.t = 0; return;
            }
            if (K.t > 8 * TPS) { lg("arkai %s: no confirm within 8 s (state %s, awareness %.2f) - fight check from here", aqZn(AQ.z), arkTacStateName(o.st), o.aware); AQ.step = 4; K.t = 0; }
            return;
        case 4:   /* the fight: Bond stands in view (invincible) */
            c = aqChr(AQ.g1);
            if (!aqInfo(AQ.g1, &o)) { lg("arkai %s: the soldier died in the fight", aqZn(AQ.z)); AQ.step = 7; AQ.k = 0; K.t = 0; return; }
            if (K.t == 0 || K.t <= g_ClockTimer) AQ.rb0 = o.roundsBlocked;
            if (!AQ.magSet) { arkTacTestMagLeft(c, 4); AQ.magSet = 1; }   /* 4 rounds left: a reload inside the 10 s fight */
            if (K.t >= 70 && !AQ.shotDone) { char nm[48]; snprintf(nm, sizeof nm, "arkai_%s_fight", aqZn(AQ.z)); shot(nm); AQ.shotDone = 1; }
            if (K.t < 10 * TPS) return;
            lg("arkai %s: fight 10 s - state %s, rounds %d, bursts %d, longest burst %d (current roll %d), reloads %d, rounds blocked %d, side steps %d, suppression %.2f, call-outs %d",
               aqZn(AQ.z), arkTacStateName(o.st), o.rounds, o.bursts, o.maxBurst, o.burstMax, o.reloads, o.roundsBlocked, o.sidesteps, o.supp, (arkTacInfo(&ti), ti.callsTotal));
            if (o.maxBurst > 6) issue("arkai %s: a burst of %d rounds (max 6)", aqZn(AQ.z), o.maxBurst);
            AQ.shotDone = 0; AQ.step = 5; K.t = 0; AQ.suppMax = 0; AQ.ducks0 = o.ducks; AQ.see5 = 0; AQ.magSet = 0;
            add_ammo_to_weapon(getCurrentPlayerWeaponId(GUNRIGHT), 60);
            return;
        case 5: {   /* Bond's rounds close beside him */
            f32 gx, gy, gz, dx, dz, l;
            c = aqChr(AQ.g1);
            if (!aqInfo(AQ.g1, &o)) { g_PortTrainFire = 0; lg("arkai %s: the soldier died under fire", aqZn(AQ.z)); AQ.step = 7; AQ.k = 0; K.t = 0; return; }
            { extern s32 g_PortTrainA; s32 w = getCurrentPlayerWeaponId(GUNRIGHT);
              if (!AQ.fireOn) {   /* a gun in hand first (A = next weapon) */
                  if (w == ITEM_UNARMED || w == ITEM_FIST || w == ITEM_DOORDECODER || w == ITEM_PITONGUN || w == ITEM_BOMBCASE || w == ITEM_WATCHLASER) { g_PortTrainA = (K.t % 40) < 3; g_PortTrainFire = 0; if (K.t < 8 * TPS) return; }
                  g_PortTrainA = 0; AQ.fireOn = K.t > 0 ? K.t : 1; add_ammo_to_weapon((ITEM_IDS)w, 60);
                  arkTacInfo(&ti); AQ.rb0 = ti.playerRounds;
                  lg("arkai %s: Bond fires weapon %d beside the soldier (magazine %d)", aqZn(AQ.z), w, get_ammo_in_hands_magazine(GUNRIGHT));
              } }
            gx = c->prop->pos.x / s; gy = c->prop->pos.y / s; gz = c->prop->pos.z / s; bondAuth(b);
            dx = gx - b[0]; dz = gz - b[2]; l = sqrtf(dx * dx + dz * dz); if (l < 1) l = 1;
            face(gx + (-dz / l) * 16.0f, gy + 24.0f, gz + (dx / l) * 16.0f);
            g_PortTrainFire = (K.t % 10) < 4 && K.t - AQ.fireOn < 3 * TPS;
            if (o.supp > AQ.suppMax) AQ.suppMax = o.supp;
            if (arkTacRawSee(c)) AQ.see5++;
            if (K.t - AQ.fireOn < 4 * TPS) return;
            g_PortTrainFire = 0; AQ.fireOn = 0;
            arkTacInfo(&ti);
            lg("arkai %s: Bond's rounds beside him (%d rounds): suppression peak %.2f, ducks %d, near misses (ray %d, flag %d, impacts %d, hits %d), state %s",
               aqZn(AQ.z), ti.playerRounds - AQ.rb0, AQ.suppMax, o.ducks - AQ.ducks0, ti.nearMissRay, ti.nearMissFlag, ti.impactsNear, ti.hits, arkTacStateName(o.st));
            if (AQ.suppMax >= 0.4f || o.ducks > AQ.ducks0) AQ.suppOk++;
            else if (!AQ.see5) lg("arkai %s: no line between Bond and the soldier while firing - suppression check skipped", aqZn(AQ.z));
            else issue("arkai %s: Bond's near misses did not suppress the soldier (peak %.2f, ducks %d)", aqZn(AQ.z), AQ.suppMax, o.ducks - AQ.ducks0);
            AQ.step = 6; AQ.k = 0; K.t = 0; return; }
        case 6: {   /* Bond out of sight: search at the last known spot */
            c = aqChr(AQ.g1);
            if (!aqInfo(AQ.g1, &o)) { lg("arkai %s: the soldier is gone - LKP check skipped", aqZn(AQ.z)); AQ.step = 7; AQ.k = 0; K.t = 0; return; }
            if (AQ.k == 0) {
                AQ.marks0 = o.marksRecv;   /* marks received while he fights; later ones are a spotter's report */
                if (o.st != ARK_TAC_COMBAT) { if (K.t > 5 * TPS) { lg("arkai %s: soldier not in combat (%s) - LKP check skipped", aqZn(AQ.z), arkTacStateName(o.st)); AQ.step = 7; K.t = 0; } return; }
                bondAuth(AQ.old); AQ.k = 1; K.t = 0; AQ.rb0 = o.roundsBlocked;
            }
            if (AQ.k >= 1 && AQ.k < 40) {   /* find a hiding spot: a candidate, then 3 ticks to test the line */
                static const f32 kr[4] = { 160, 260, 360, 480 };
                if (AQ.k > 1 && K.t >= 3 && !arkTacRawSee(c)) { AQ.k = 100; K.t = 0; AQ.searchT = -1; AQ.lkMoved = 0; AQ.lkCoverT = 0; AQ.d0 = aqDist2(c, AQ.old[0], AQ.old[2]); AQ.dmin = AQ.d0;
                    bondAuth(b); lg("arkai %s: Bond hides at %.0f %.0f (old spot %.0f %.0f, the soldier %.0f auth from it)", aqZn(AQ.z), b[0], b[2], AQ.old[0], AQ.old[2], AQ.d0);
                    if (AQ.d0 >= 300.0f) { lg("arkai %s: the soldier is %.0f auth from the last seen spot (>= 300, no fair 7 s move-up) - LKP check skipped", aqZn(AQ.z), AQ.d0); AQ.step = 7; AQ.k = 0; K.t = 0; }
                    return; }
                if (AQ.k > 1 && K.t >= 3) bondAuth(AQ.old);   /* he could see Bond on this candidate: the last seen spot moves here */
                if (AQ.k == 1 || K.t >= 3) {
                    f32 a = (AQ.k % 8) * (M_TAU_F / 8), r = kr[(AQ.k / 8) % 4], fl = 0;
                    if (arkTacM3On() && aqDist2(c, AQ.old[0] + r * sinf(a), AQ.old[2] + r * cosf(a)) > 280.0f) { /* M3 soldiers move about: a hiding spot too far from him would push the last seen spot out of a fair move-up - next */ }
                    else if (!placeAt(AQ.old[0] + r * sinf(a), AQ.old[1] + 40.0f, AQ.old[2] + r * cosf(a), &fl) || fabsf(fl - AQ.old[1]) > 60.0f) { /* try next */ }
                    AQ.k++; K.t = 0;
                }
                if (AQ.k >= 40) { lg("arkai %s: no hiding spot - LKP check skipped", aqZn(AQ.z)); AQ.step = 7; AQ.k = 0; K.t = 0; }
                return;
            }
            if (o.st == ARK_TAC_SEARCH && AQ.searchT < 0) {
                AQ.searchT = K.t; AQ.lk[0] = o.lkx; AQ.lk[1] = o.lkz;
                if (o.marksRecv > AQ.marks0) {   /* GM-27 M4 #42: a comrade who really saw Bond marked his spot - the search spot is the spotter's sight, not X-ray; judged against it */
                    AQ.lkMoved = 1; AQ.lkMovedT = K.t; AQ.d0 = aqDist2(c, AQ.lk[0], AQ.lk[1]); AQ.dmin = AQ.d0;
                    lg("arkai %s: LKP: a spotter marked Bond's spot (comrade sight) - judged against the marked spot %.0f %.0f", aqZn(AQ.z), o.lkx, o.lkz);
                }
                lg("arkai %s: search after %d ticks, last known spot %.0f %.0f (%.0f auth from Bond's old spot)", aqZn(AQ.z), K.t, o.lkx, o.lkz, sqrtf((o.lkx - AQ.old[0]) * (o.lkx - AQ.old[0]) + (o.lkz - AQ.old[2]) * (o.lkz - AQ.old[2])));
            }
            if (AQ.searchT < 0 && o.seeNow) bondAuth(AQ.old);   /* he saw Bond in his hiding spot: that is the last seen spot now */
            if (AQ.searchT >= 0 && o.hasLk && (fabsf(o.lkx - AQ.lk[0]) > 1.0f || fabsf(o.lkz - AQ.lk[1]) > 1.0f)) {   /* a newer cue (comrade's gunfire, radio...) replaced his search spot: judge the move-up against the current one */
                f32 e = sqrtf((o.lkx - AQ.lk[0]) * (o.lkx - AQ.lk[0]) + (o.lkz - AQ.lk[1]) * (o.lkz - AQ.lk[1]));
                lg("arkai %s: LKP: his search spot moved %.0f auth (a newer cue) - measuring against the new spot %.0f %.0f", aqZn(AQ.z), e, o.lkx, o.lkz);
                if (o.pursued && AQ.dmin < 45.0f) {   /* GM-27 M3 #24: he reached the spot, then went on along Bond's course - the move-up is done */
                    lg("arkai %s: LKP: reached the spot (%.0f auth), then pursued along Bond's course", aqZn(AQ.z), AQ.dmin);
                    AQ.lk[0] = o.lkx; AQ.lk[1] = o.lkz; AQ.lkMoved = 1;
                } else {
                    AQ.lk[0] = o.lkx; AQ.lk[1] = o.lkz; AQ.d0 = aqDist2(c, AQ.lk[0], AQ.lk[1]); AQ.dmin = AQ.d0; AQ.lkMoved = 1; AQ.lkMovedT = K.t;
                }
            }
            if (AQ.searchT >= 0) { f32 d = aqDist2(c, AQ.lk[0], AQ.lk[1]); if (d < AQ.dmin) AQ.dmin = d; }
            if (AQ.searchT >= 0 && o.st == ARK_TAC_SEARCH && o.cover) AQ.lkCoverT++;   /* suppressed: he ran to cover / went down first (M2 search cover), the careful move-up comes after */
            if (K.t < 7 * TPS) return;
            bondAuth(b);
            lg("arkai %s: LKP: state %s, search at %d, soldier %.0f -> %.0f auth from the spot, %.0f auth from Bond now, rounds blocked %d",
               aqZn(AQ.z), arkTacStateName(o.st), AQ.searchT, AQ.d0, AQ.dmin, aqDist2(c, b[0], b[2]), o.roundsBlocked - AQ.rb0);
            if (o.roundsBlocked - AQ.rb0 > 0) issue("arkai %s: %d rounds fired with no line to Bond", aqZn(AQ.z), o.roundsBlocked - AQ.rb0);
            if (AQ.searchT < 0 && o.st != ARK_TAC_SEARCH && !(o.st == ARK_TAC_COMBAT && o.seeNow)) issue("arkai %s: the soldier did not search after losing Bond (state %s)", aqZn(AQ.z), arkTacStateName(o.st));
            else if (AQ.searchT >= 0) {
                f32 e = sqrtf((AQ.lk[0] - AQ.old[0]) * (AQ.lk[0] - AQ.old[0]) + (AQ.lk[1] - AQ.old[2]) * (AQ.lk[1] - AQ.old[2]));
                if (e > 40.0f && !AQ.lkMoved) issue("arkai %s: the last known spot is %.0f auth off Bond's last seen spot (X-ray?)", aqZn(AQ.z), e);
                else if (AQ.dmin < 40.0f || AQ.d0 - AQ.dmin > 20.0f || AQ.d0 < 40.0f) AQ.lkpOk++;
                else if (AQ.lkCoverT > 4 * TPS) lg("arkai %s: LKP: he spent %d frames of the search in cover (suppressed) - move-up not judged", aqZn(AQ.z), AQ.lkCoverT);
                else if (AQ.lkMoved && 7 * TPS - AQ.lkMovedT < 2 * TPS) lg("arkai %s: LKP: the newer search spot came %d ticks before the end - move-up not judged", aqZn(AQ.z), 7 * TPS - AQ.lkMovedT);
                else if (o.st == ARK_TAC_COMBAT && o.seeNow) { AQ.lkpOk++; lg("arkai %s: LKP: he found Bond again on the way (COMBAT, in sight) - moving up no longer needed", aqZn(AQ.z)); }
                else issue("arkai %s: the soldier did not move up to the last known spot (%.0f -> %.0f auth)", aqZn(AQ.z), AQ.d0, AQ.dmin);
            }
            AQ.step = 7; AQ.k = 0; K.t = 0; return; }
        case 7: {   /* the startle: a second soldier, Bond pops up close */
            static const f32 ko[6] = { 0.70f, -0.70f, 0.5f, -0.5f, 0.3f, -0.3f };
            if (AQ.g2 < 0) { AQ.g2 = aqPick(AQ.z, AQ.g1, -1, 250.0f); if (AQ.g2 < 0) AQ.g2 = aqPick(AQ.z, AQ.g1, -1, 0); if (AQ.g2 < 0) { lg("arkai %s: no second idle soldier - startle check skipped", aqZn(AQ.z)); AQ.step = 9; K.t = 0; return; } AQ.k = 0; }
            c = aqChr(AQ.g2);
            if (!aqInfo(AQ.g2, &o)) { AQ.g2 = -1; return; }
            if (AQ.k > 0 && K.t >= 2) {
                if (o.st == ARK_TAC_SURPRISE || o.st == ARK_TAC_COMBAT) { AQ.step = 8; K.t = 0; AQ.surpT = -1; return; }
                if (arkTacRawSee(c)) { AQ.step = 8; K.t = 0; AQ.surpT = -1; lg("arkai %s: Bond pops up %.0f deg off in front of soldier 0x%x", aqZn(AQ.z), aqOffDeg(c), (u32)(u16)c->chrnum); return; }
            }
            if (AQ.k == 0 || K.t >= 2) {
                if (AQ.k >= 12) { lg("arkai %s: no close spot in view of the second soldier - skipped", aqZn(AQ.z)); AQ.step = 9; K.t = 0; return; }
                aqPlaceRel(c, ko[AQ.k % 6], AQ.k < 6 ? 85.0f : 110.0f); AQ.k++; K.t = 0;
            }
            return; }
        case 8:
            c = aqChr(AQ.g2);
            if (!aqInfo(AQ.g2, &o)) { AQ.step = 9; K.t = 0; return; }
            if (o.st == ARK_TAC_SURPRISE && AQ.surpT < 0) AQ.surpT = K.t;
            if (o.st == ARK_TAC_COMBAT && K.t > 0) {
                lg("arkai %s: soldier 0x%x %s: startle %d ticks (start at %d), biggest turn step %.1f deg/tick, rounds while startled %d",
                   aqZn(AQ.z), (u32)(u16)c->chrnum, AQ.surpT >= 0 ? "startled" : "NOT startled", o.surpriseTicks, AQ.surpT, o.maxTurnSurprise, o.roundsSurprise);
                if (AQ.surpT >= 0) {
                    AQ.nSurp++;
                    if (o.surpriseTicks < 18) issue("arkai %s: startle only %d ticks (want >= 18 = 0.3 s)", aqZn(AQ.z), o.surpriseTicks);
                    else if (o.maxTurnSurprise > 25.0f) issue("arkai %s: a %.1f deg turn in one tick while startled (snap)", aqZn(AQ.z), o.maxTurnSurprise);
                    else if (o.roundsSurprise) issue("arkai %s: %d rounds while startled", aqZn(AQ.z), o.roundsSurprise);
                    else AQ.surpOk++;
                }
                AQ.step = 9; K.t = 0; return;
            }
            if (K.t > 5 * TPS) { lg("arkai %s: the second soldier did not engage within 5 s (state %s)", aqZn(AQ.z), arkTacStateName(o.st)); AQ.step = 9; K.t = 0; }
            return;
        case 9: {   /* the fan-out: a third soldier put right behind the second on Bond's line */
            ChrRecord *c2 = aqChr(AQ.g2), *c3;
            if (!aqInfo(AQ.g2, &o) || o.st != ARK_TAC_COMBAT) { lg("arkai %s: no fighting second soldier - fan-out check skipped", aqZn(AQ.z)); aqNextZone(); return; }
            if (AQ.g3 < 0) {
                f32 gx = c2->prop->pos.x / s, gy = c2->prop->pos.y / s, gz = c2->prop->pos.z / s, dx, dz, l;
                AQ.g3 = aqPick(AQ.z, AQ.g1, AQ.g2, 0);
                if (AQ.g3 < 0) { lg("arkai %s: no third soldier - fan-out check skipped", aqZn(AQ.z)); aqNextZone(); return; }
                c3 = aqChr(AQ.g3); bondAuth(b);
                dx = gx - b[0]; dz = gz - b[2]; l = sqrtf(dx * dx + dz * dz); if (l < 1) l = 1;
                if (!arkAiPlace(c3, gx + dx / l * 14.0f, gy - 22.0f, gz + dz / l * 14.0f) && !arkAiPlace(c3, gx + dx / l * 20.0f, gy - 22.0f, gz + dz / l * 20.0f)) { lg("arkai %s: the third soldier could not be put behind the second - skipped", aqZn(AQ.z)); aqNextZone(); return; }
                { extern void setsubroty(Model *, f32); setsubroty(c3->model, atan2f(b[0] - (gx + dx / l * 14.0f), b[2] - (gz + dz / l * 14.0f)) + (atan2f(b[0] - (gx + dx / l * 14.0f), b[2] - (gz + dz / l * 14.0f)) < 0 ? M_TAU_F : 0)); }
                aqInfo(AQ.g3, &o2); AQ.spreads0 = o.spreads + o2.spreads; AQ.steps0 = o.sidesteps + o2.sidesteps; AQ.rb0 = o.roundsBlocked + o2.roundsBlocked;
                lg("arkai %s: soldier 0x%x put 14 auth behind soldier 0x%x on Bond's line", aqZn(AQ.z), (u32)(u16)c3->chrnum, (u32)(u16)c2->chrnum);
                K.t = 0; return;
            }
            c3 = aqChr(AQ.g3);
            if (K.t < 7 * TPS) return;
            aqInfo(AQ.g3, &o2);
            { f32 ang2, ang3, sep, da; bondAuth(b);
              ang2 = atan2f(c2->prop->pos.x / s - b[0], c2->prop->pos.z / s - b[2]);
              ang3 = aqAlive(c3) ? atan2f(c3->prop->pos.x / s - b[0], c3->prop->pos.z / s - b[2]) : ang2;
              da = ang3 - ang2;
              while (da > M_PI_F) da -= M_TAU_F;
              while (da < -M_PI_F) da += M_TAU_F;
              da = fabsf(da) * 57.29578f;
              sep = aqAlive(c3) ? sqrtf(((c2->prop->pos.x - c3->prop->pos.x) / s) * ((c2->prop->pos.x - c3->prop->pos.x) / s) + ((c2->prop->pos.z - c3->prop->pos.z) / s) * ((c2->prop->pos.z - c3->prop->pos.z) / s)) : 0;
              lg("arkai %s: fan-out after 7 s: spreads %d, side steps %d, bearing gap %.0f deg, %.0f auth apart, states %s / %s, rounds blocked %d",
                 aqZn(AQ.z), o.spreads + o2.spreads - AQ.spreads0, o.sidesteps + o2.sidesteps - AQ.steps0, da, sep, arkTacStateName(o.st), arkTacStateName(o2.st), o.roundsBlocked + o2.roundsBlocked - AQ.rb0);
              if (o.roundsBlocked + o2.roundsBlocked - AQ.rb0 > 0) issue("arkai %s: %d rounds into a comrade / cover", aqZn(AQ.z), o.roundsBlocked + o2.roundsBlocked - AQ.rb0);
              if (o.spreads + o2.spreads - AQ.spreads0 > 0 || o.sidesteps + o2.sidesteps - AQ.steps0 > 0 || da > 10.0f || sep > 30.0f) AQ.spreadOk++;
              else if (aqAlive(c3) && aqAlive(c2) && o.st == ARK_TAC_COMBAT && o2.st == ARK_TAC_COMBAT) issue("arkai %s: two soldiers stayed on one line (gap %.0f deg, %.0f auth)", aqZn(AQ.z), da, sep);
              else lg("arkai %s: fan-out not judged - one of the two is not in the fight (states %s / %s)", aqZn(AQ.z), arkTacStateName(o.st), arkTacStateName(o2.st)); }
            aqNextZone(); return; }
        }
        return;
    }
    if (AQ.z == 4) {   /* the switch */
        if (AQ.step == 0) { lg("arkai: console ark_combat_ai 0"); portConsoleRunLine("ark_combat_ai 0"); AQ.step = 1; K.t = 0; return; }
        if (AQ.step == 1) {
            ArkAiInfo ai; extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots; s32 left = 0;
            if (K.t < 45) return;
            arkTacInfo(&ti); arkAiInfo(&ai);
            for (s32 i = 0; i < g_NumChrSlots; i++) left += arkAiIsTac(&g_ChrSlots[i]);
            lg("arkai: switch 0: tactical layer %d soldiers (records %d, flagged %d), active %d", ti.enrolled, ai.tac, left, ti.active);
            if (ti.enrolled || ai.tac || left || ti.active) issue("arkai: ark_combat_ai 0 left %d soldiers in the tactical layer", left);
            portConsoleRunLine("ark_combat_ai 1"); AQ.step = 2; K.t = 0; return;
        }
        if (AQ.step == 2) {
            if (K.t < 3 * TPS) return;
            arkTacInfo(&ti);
            lg("arkai: switch 1: %d soldiers enrolled again", ti.enrolled);
            if (!ti.enrolled) issue("arkai: ark_combat_ai 1 did not enrol the soldiers again");
            AQ.z = 5; K.t = 0; return;
        }
    }
    arkTacInfo(&ti);
    {   s32 types = 0; char cl[1200]; s32 o = 0; cl[0] = 0;
        for (s32 k = 0; k < ARK_CALL_N; k++) { if (ti.calls[k]) types++; if (o < (s32)sizeof cl - 1) o += snprintf(cl + o, sizeof cl - o, "%s%s %d/%d", k ? ", " : "", arkTacCallText(k), ti.calls[k], ti.callsHeld[k]); }
        lg("arkai: call-outs shown/held: %s; %d shown, closest gap %d ticks", cl, ti.callsTotal, ti.callMinGap);
        lg("arkai: totals - enrolled max %d (total %d), entries SUSP %d ALERT %d COMBAT %d SEARCH %d; rounds %d (held: line %d burst %d action %d startle %d), fired blind %d, bursts %d (longest %d), reloads %d, ducks %d, spreads %d, side steps %d, LKP redirects %d, hearing loud %d quiet %d, suppression peak %.2f, overlay frames %d (rows max %d)",
           ti.enrolledMax, ti.enrolTotal, ti.trans[ARK_TAC_SUSP], ti.trans[ARK_TAC_SURPRISE], ti.trans[ARK_TAC_COMBAT], ti.trans[ARK_TAC_SEARCH], ti.rounds, ti.roundsHeldLine, ti.roundsHeldBurst, ti.roundsHeldAct, ti.roundsHeldSurprise,
           ti.roundsBlockedFired, ti.bursts, ti.maxBurst, ti.reloads, ti.ducks, ti.spreads, ti.sidesteps, ti.lkpRedirects, ti.hearLoud, ti.hearQuiet, ti.suppMax, ti.hudFrames, ti.hudRowsMax);
        lg("arkai: longest reload %d ticks, longest duck %d ticks", ti.reloadTicksMax, ti.duckTicksMax);
        lg("arkai: silenced shots heard as quiet (SUSP, no alert) %d", AQ.quietOk);
        lg("arkai: zones %d, order ok %d bad %d, suppression ok %d, LKP ok %d, startles %d ok %d, fan-out ok %d", AQ.zonesRun, AQ.orderOk, AQ.orderBad, AQ.suppOk, AQ.lkpOk, AQ.nSurp, AQ.surpOk, AQ.spreadOk);
        if (types < 3) issue("arkai: only %d call-out types shown (want >= 3)", types);
        if (ti.callsTotal >= 2 && ti.callMinGap < 150) issue("arkai: two call-outs %d ticks apart (global cooldown 150)", ti.callMinGap);
        if (ti.roundsBlockedFired) issue("arkai: %d rounds fired without a clear line", ti.roundsBlockedFired);
        if (ti.maxBurst > 6) issue("arkai: longest burst %d rounds", ti.maxBurst);
        if (!ti.reloads) issue("arkai: no reload in the whole test");
        if (!ti.bursts) issue("arkai: no finished burst in the whole test");
        if (!AQ.orderOk) issue("arkai: the SUSP -> COMBAT order was never seen");
        if (!AQ.suppOk) issue("arkai: suppression never seen");
        if (!AQ.lkpOk) issue("arkai: the last-known-position search was never seen");
        if (!AQ.surpOk) issue("arkai: no clean startle");
        if (!AQ.spreadOk) issue("arkai: no fan-out / side step seen");
        if (arkTacDebugOn() && !ti.hudFrames) issue("arkai: the debug overlay was never drawn");
        if (ti.hudRowsMax > 8) issue("arkai: overlay rows %d (max 8)", ti.hudRowsMax);
    }
    finish("arkai complete");
}
#include "port_arkcheck_m2.inc"
#include "port_arkcheck_m3.inc"
#include "port_arkcheck_m4.inc"
#include "port_arkcheck_gm28.inc"

static void fincartSpec(void)
{
    finStoryTick();
    extern void portConsoleRunLine(const char *line);
    f32 p[3], fl = 0, s = SC();
    if (g_CurrentPlayer->bondhealth < 1.0f) g_CurrentPlayer->bondhealth = 1.0f;
    switch (K.sub) {
    case 0:
        if (K.t < 60) return;
        finStart("fincart");
        K.sub = 1; K.t = 0; return;
    case 1: {   /* the model checks */
        PropRecord *q; s32 ok = 0, tris = 0, n[3] = { 0, 0, 0 }, mine[3] = { 0, 0, 0 }, part[4] = { 0, 0, 0, 0 }, runDrum = -1, facDrum = -1, rroom = -1, k;
        f32 lo[3], hi[3], rx = 0, rz = 0, rx2 = 0, rz2 = 0, rfl = 0, fx = 0, fz = 0;
        FacendBombInfo b; FacendEscInfo e;
        if (K.t < 90) return;
        facend_esc_cart_model(&ok, &tris, lo, hi);
        facend_esc_info(&e);
        lg("fincart: cart model %d (%d tris), extent x %.2f .. %.2f y %.2f .. %.2f z %.2f .. %.2f, hitbox +-%.1f x +-%.1f, height %.1f; cart at %.1f %.1f drawn %d",
           ok, tris, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], FACEND_ESC_CART_HX, FACEND_ESC_CART_HZ, FACEND_ESC_CART_H, e.cartX, e.cartZ, e.cartDraws);
        if (!ok) issue("fincart: the film cart model is not loaded (Data/Models/facend_cart.obj)");
        else {
            if (fabsf(hi[0] - FACEND_ESC_CART_HX) > 0.3f || fabsf(-lo[0] - FACEND_ESC_CART_HX) > 0.3f || fabsf(hi[2] - FACEND_ESC_CART_HZ) > 0.3f || fabsf(-lo[2] - FACEND_ESC_CART_HZ) > 0.3f)
                issue("fincart: the cart model's extent (x %.2f .. %.2f, z %.2f .. %.2f) is not the hitbox (+-%.1f, +-%.1f)", lo[0], hi[0], lo[2], hi[2], FACEND_ESC_CART_HX, FACEND_ESC_CART_HZ);
            if (fabsf(lo[1]) > 0.05f) issue("fincart: the cart's wheels do not stand on the floor (lowest point %.2f)", lo[1]);
            if (hi[1] < 44.0f || fabsf(hi[1] - FACEND_ESC_CART_H) > 0.3f) issue("fincart: the cage is not man-high (top %.2f, want %.1f >= 44)", hi[1], FACEND_ESC_CART_H);
        }
        for (q = g_ActivePropsHead; q; q = q->next) {
            s32 o, kk, room, pt;
            const char *obj;
            if (q->type != PROP_TYPE_OBJ || !q->obj) continue;
            o = q->obj->obj;
            if (o != PROP_GASTANK && o != PROP_GASBARREL && o != PROP_GASBARRELS) continue;
            kk = o == PROP_GASTANK ? 0 : o == PROP_GASBARREL ? 1 : 2;
            room = q->stan ? (s32)q->stan->room : (s32)q->rooms[0]; pt = portArkPart(room);
            obj = portModelInstObj(q->obj->model);
            n[kk]++; if (pt >= 0 && pt < 4) part[pt]++;
            if (obj && strstr(obj, "ge_canister_")) mine[kk]++;
            {   coord3d c = q->pos; f32 fy = 0; StandTile *t; c.y += 30.0f * s;
                t = stanFindTileBelowPos(&c, NULL, &fy);
                lg("fincart: %s at %.1f %.1f %.1f room %d part %d, model scale %.4f, mesh %s, floor below %.1f",
                   fcKind(o), q->pos.x / s, q->pos.y / s, q->pos.z / s, room, pt, q->obj->model ? q->obj->model->scale : -1.0f, obj ? obj : "ROM", t ? fy / s : -1.0f); }
            if (o == PROP_GASTANK) { if (obj && strstr(obj, "ge_canister_")) issue("fincart: GM-28 #4: a gas tank (room %d, part %d) draws %s - the tanks are the stock model", room, pt, obj); }   /* Rudi t979u */
            else if (!obj || !strstr(obj, "ge_canister_")) issue("fincart: a %s (room %d, part %d) still draws the stock model", fcKind(o), room, pt);
            if (o == PROP_GASBARRELS && pt == 3 && runDrum > 0 && runDrum < 2) { runDrum = 2; rx2 = q->pos.x / s; rz2 = q->pos.z / s; }
            if (o == PROP_GASBARRELS && pt == 3 && runDrum < 0) { runDrum = 1; rx = rx2 = q->pos.x / s; rz = rz2 = q->pos.z / s; rroom = room; rfl = q->pos.y / s; }
            if (o != PROP_GASTANK && pt == 2 && facDrum < 0) { facDrum = 1; fx = q->pos.x / s; fz = q->pos.z / s; }
        }
        lg("fincart: canisters: gas tanks %d (Rudi's %d), drums %d (%d), drum clusters %d (%d); by part dam %d facility %d runway %d",
           n[0], mine[0], n[1], mine[1], n[2], mine[2], part[1], part[2], part[3]);
        if (n[0] != 10) issue("fincart: %d gas tanks in the level, want 10 (007)", n[0]);
        if (part[3] < 1) issue("fincart: no white canister on the Runway side");
        facend_bomb_info(&b);
        if (!b.tankOk) {   /* the bomb resolves its tank when the glass comes down - the same rule here (rear face, port_ark_fin_bomb.c) */
            b.tankX = FACEND_BOMB_TANK_X; b.tankZ = FACEND_BOMB_TANK_Z;
            b.markX = b.tankX; b.markZ = b.tankZ - (facend_bomb_tank_radius() + 0.6f); b.markY = ARK_DY + FACEND_BOMB_MARK_UP;
            b.standX = b.tankX; b.standZ = b.tankZ - (facend_bomb_tank_radius() + FACEND_BOMB_STAND);
            lg("fincart: the bomb's tank is resolved at the glass break - checking its rear face by the same rule");
        }
        {   /* the green marker / plant spot against the new canister wall */
            PropRecord *t = NULL; f32 bd = 1e9f, wall, dm;
            for (q = g_ActivePropsHead; q; q = q->next) {
                f32 dx, dz, d;
                if (q->type != PROP_TYPE_OBJ || !q->obj || q->obj->obj != PROP_GASTANK) continue;
                dx = q->pos.x / s - b.tankX; dz = q->pos.z / s - b.tankZ; d = dx * dx + dz * dz;
                if (d < bd) { bd = d; t = q; }
            }
            {   /* GM-28 #3/#4: the stock tank's own box (its model bbox through the matrix) - the marker sits on its rear face */
                f32 cx = 0, cz = 0, hx = 0, hz = 0, ylo = 0, yhi = 0;
                s32 okb = t && bd < 60.0f * 60.0f && facend_bomb_tank_box(t, &cx, &cz, &hx, &hz, &ylo, &yhi);
                if (okb && !b.tankOk) { b.tankX = cx; b.tankZ = cz; b.markX = cx; b.markZ = cz - (hz + 0.6f); b.standX = cx; b.standZ = cz - (hz + FACEND_BOMB_STAND);
                                        if (b.markY > yhi - 6.0f && yhi > ylo + 10.0f) b.markY = (ylo + yhi) * 0.5f; }
                wall = okb ? hz : -1.0f;
                dm = okb ? cz - b.markZ : -1.0f;
                lg("fincart: bomb tank box centre %.1f %.1f half %.1f x %.1f y %.1f..%.1f (origin %.1f %.1f): marker %.1f %.1f %.1f (%.2f off the rear face, %.1f from the centre line), stand spot %.1f %.1f",
                   cx, cz, hx, hz, ylo, yhi, t ? t->pos.x / s : 0.0f, t ? t->pos.z / s : 0.0f, b.markX, b.markY, b.markZ, dm - wall, fabsf(b.markX - cx), b.standX, b.standZ);
                if (!okb) issue("fincart: GM-28: the bomb's tank has no model box");
                else {
                    if (fabsf(dm - wall - 0.6f) > 0.5f) issue("fincart: the green marker is not on the tank's face (%.2f off, want 0.6)", dm - wall);
                    if (fabsf(b.markX - cx) > hx * 0.5f) issue("fincart: the green marker is %.1f beside the tank's centre (half width %.1f)", fabsf(b.markX - cx), hx);
                    if (b.markY < ylo + 4.0f || b.markY > yhi - 4.0f) issue("fincart: the green marker (y %.1f) is not on the tank's height %.1f..%.1f", b.markY, ylo, yhi);
                }
            }
            K.fcView[4][0] = b.standX; K.fcView[4][1] = b.standZ; K.fcView[4][2] = b.markX; K.fcView[4][3] = b.markY - ARK_DY; K.fcView[4][4] = b.markZ; K.fcView[4][5] = 1;
        }
        /* the views: bx, bz, look x, look y (above the hall floor), look z, valid */
        { static const f32 kV[4][6] = {
            { 1650.0f, -1110.0f, 1990.0f, 22.0f, -1150.0f, 1 },   /* overview: the cart, the platform, the tanks behind */
            { 1838.0f, -1150.0f, 1885.0f, 24.0f, -1190.0f, 1 },   /* the cart close, three quarters from the push end side */
            { 1885.0f, -1128.0f, 1885.0f, 20.0f, -1190.0f, 1 },   /* the cart side on: the lying canisters in the cage */
            { 1985.0f, -1150.0f, 2098.0f, 40.0f, -880.0f, 1 },    /* the canister rows */
          };
          for (k = 0; k < 4; k++) memcpy(K.fcView[k], kV[k], sizeof kV[k]); }
        if (facDrum > 0) { K.fcView[5][0] = fx - 55.0f; K.fcView[5][1] = fz + 30.0f; K.fcView[5][2] = fx; K.fcView[5][3] = 18.0f; K.fcView[5][4] = fz; K.fcView[5][5] = 1; }
        if (runDrum > 0) {   /* a spot in the drums' own room, behind the first cluster as seen from the second, both in view */
            f32 mx = (rx + rx2) * 0.5f, mz = (rz + rz2) * 0.5f, dx = rx - rx2, dz = rz - rz2, a0, l = sqrtf(dx * dx + dz * dz);
            s32 ai, di, got = 0; static const f32 kD[3] = { 85.0f, 65.0f, 50.0f };
            a0 = l > 1.0f ? atan2f(dz, dx) : 0.0f;
            for (di = 0; di < 3 && !got; di++) for (ai = 0; ai < 16 && !got; ai++) {
                f32 a = a0 + (ai & 1 ? 1.0f : -1.0f) * ((ai + 1) / 2) * 0.3927f, fy = 0;
                coord3d c; StandTile *t;
                c.x = (mx + cosf(a) * kD[di]) * s; c.y = (rfl + 30.0f) * s; c.z = (mz + sinf(a) * kD[di]) * s;
                t = stanFindTileBelowPos(&c, NULL, &fy);
                if (!t || (s32)t->room != rroom || fabsf(fy / s - rfl) > 20.0f) continue;
                K.fcView[6][0] = c.x / s; K.fcView[6][1] = c.z / s; got = 1;
            }
            if (!got) { K.fcView[6][0] = rx; K.fcView[6][1] = rz - 70.0f; lg("fincart: no open floor around the Runway drums in room %d - the fallback view", rroom); }
            K.fcView[6][2] = mx; K.fcView[6][3] = 4.0f; K.fcView[6][4] = mz; K.fcView[6][5] = 2; }
        K.fcN = 7; K.fcI = 0; K.fcT = 0; K.sub = 2; K.t = 0; return; }
    case 2: {   /* one view: place, face, settle, shoot */
        static const char *const kName[7] = { "fincart_overview", "fincart_cart", "fincart_cart_side", "fincart_tanks", "fincart_bomb_tank", "fincart_fac_drums", "fincart_runway_drums" };
        f32 *v;
        if (K.fcI >= K.fcN) { K.sub = 4; K.t = 0; return; }
        v = K.fcView[K.fcI];
        if (v[5] == 0) { lg("fincart: view %s skipped (not found)", kName[K.fcI]); K.fcI++; return; }
        if (K.fcT == 0) {
            f32 y = v[5] == 2 ? ARK_DY + 200.0f : ARK_DY + 40.0f;
            if (!placeAt(v[0], y, v[1], &fl)) { issue("fincart: no floor for view %s", kName[K.fcI]); K.fcI++; return; }
            bondAuth(p);
            lg("fincart: view %s: Bond %.1f %.1f %.1f (feet %+.1f) room %d", kName[K.fcI], p[0], p[1], p[2], p[1] - ARK_DY, bondRoom());
            if (v[5] == 2) v[3] += p[1] - ARK_DY + 12.0f;   /* the Runway ground: look at the drums from its own floor */
        }
        face(v[2], ARK_DY + v[3], v[4]);
        K.fcT++;
        if (K.fcT == 50) shot(kName[K.fcI]);
        if (K.fcT > 50 && !shotBusy()) { K.fcI++; K.fcT = 0; }
        return; }
    case 4: {
        s32 gp, gc, vp, vc, ag, av, ov, nf, pct; FacendEscInfo e;
        facend_esc_info(&e);
        portDynPeak(&gp, &gc, &vp, &vc, &ag, &av, &ov, &nf, &pct);
        lg("fincart: dyn peak this stage gfx %d of %d (%.1f%%) vtx %d of %d (%.1f%%), overflows %d, near-full %d; cart drawn %d frames",
           gp, gc, gc ? 100.0f * gp / gc : 0.0f, vp, vc, vc ? 100.0f * vp / vc : 0.0f, ov, nf, e.cartDraws);
        if (ov || nf) issue("fincart: dyn pool overflow %d / near-full %d frame(s)", ov, nf);
        if (gc && gp > gc / 4) issue("fincart: gfx peak %d is over a quarter of the pool (%d)", gp, gc);
        if (e.cartDraws < 30) issue("fincart: the cart was drawn in only %d frames", e.cartDraws);
        finish("fincart ok");
        return; }
    }
}
/* GM-22 GE_ARK_FINLASER=1: the Piton Gun (Grapple Laser) - a steady green beam from the muzzle to the hit point, no
 * bullet holes (port_pitongun.c portPitonImpactBlock), the PP7 on the same spots still makes them. Views from the
 * ark_finale spawn: a wall (a BG ray picks a heading with a wall 80..400 auth ahead and no chr in the way), the floor,
 * the nearest glass pane, the nearest door (metal); each: Piton Gun held 2 s (beam on every tick after the first
 * round, a still mid-beam), released (beam out within 1 tick), a still after, then the PP7 tapped 8 times (holes
 * made > 0, a still). Then: weapon switch with the trigger held (beam out at once), the dyn peak. */
extern s32 portCav15BgRay(const coord3d *from, const coord3d *dir, f32 len, f32 *dist, s32 *room);
extern void portPitonImpactStats(s32 *blocked, s32 *made, s32 *beamEnds, s32 *rounds, s32 *noHit);
extern s32 g_NumImpactEntries;
static s32 flChrNear(f32 yaw, f32 pitch, f32 maxd)
{   /* a chr (not Bond) within ~12 degrees of the aim before maxd (auth) */
    PropRecord *q; f32 s = SC(), e[3], dx, dz, dy, d, a, c;
    e[0] = g_CurrentPlayer->prop->pos.x / s; e[1] = g_CurrentPlayer->prop->pos.y / s; e[2] = g_CurrentPlayer->prop->pos.z / s;
    for (q = g_ActivePropsHead; q; q = q->next) {
        if (q->type != PROP_TYPE_CHR || q == g_CurrentPlayer->prop) continue;
        dx = q->pos.x / s - e[0]; dz = q->pos.z / s - e[2]; dy = q->pos.y / s - e[1]; d = sqrtf(dx * dx + dz * dz);
        if (d > maxd + 30.0f || d < 1.0f) continue;
        a = atan2f(dx, dz) * 57.29578f; c = a - yaw; while (c > 180.0f) c -= 360.0f; while (c < -180.0f) c += 360.0f; c = fabsf(c);
        (void)dy; (void)pitch;
        if (c < 12.0f) return 1;
    }
    return 0;
}
static f32 flBgDist(const f32 e[3], const f32 d[3], f32 len)
{   /* BG distance (auth) from eye e along unit d, len if clear */
    f32 s = SC(), dist = 0; s32 room = 0; coord3d a, dd;
    a.x = e[0] * s; a.y = e[1] * s; a.z = e[2] * s; dd.x = d[0]; dd.y = d[1]; dd.z = d[2];
    if (!portCav15BgRay(&a, &dd, len * s, &dist, &room) || room <= 0) return len;
    return dist / s;
}
static s32 flLoaded(s32 want)
{
    return getCurrentPlayerWeaponId(GUNRIGHT) == want && g_CurrentPlayer->hand_item[GUNRIGHT] == want && g_CurrentPlayer->field_2A44[GUNRIGHT] == -1 && g_CurrentPlayer->hand_invisible[GUNRIGHT] >= 0;
}
static s32 flBeamOn(void)
{
    BeamRecord *b = &g_CurrentPlayer->hands[GUNRIGHT].weapon_beam;
    return b->unk00 >= 0 && b->item_id == ITEM_PITONGUN;
}
static void finlaserSpec(void)
{
    extern void portConsoleRunLine(const char *line);
    extern s32 g_PortTrainFire;
    static const char *const kV[5] = { "wall", "floor", "glass", "metal", "far" };
    f32 s = SC(), e[3], fl = 0;
    s32 blk, made, ends, rnd, nohit;
    char nm[64];
    if (g_CurrentPlayer->bondhealth < 1.0f) g_CurrentPlayer->bondhealth = 1.0f;
    portPitonImpactStats(&blk, &made, &ends, &rnd, &nohit);
    if (K.flSub >= 1 && K.t % 15 == 0) {   /* a calm stage: the guards near Bond go (as faded corpses) - a soldier walking into the view or his grenade smoke is not the beam's fault */
        extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots;
        static s32 gone;
        s32 i, n = 0;
        for (i = 0; i < g_NumChrSlots; i++) {
            ChrRecord *c = &g_ChrSlots[i];
            f32 dx, dz;
            if (!c->model || !c->prop || (c->hidden & CHRHIDDEN_REMOVE)) continue;
            dx = c->prop->pos.x - g_CurrentPlayer->prop->pos.x; dz = c->prop->pos.z - g_CurrentPlayer->prop->pos.z;
            if (dx * dx + dz * dz > (2000.0f * s) * (2000.0f * s)) continue;
            c->hidden |= CHRHIDDEN_REMOVE; n++;
        }
        if (n) { gone += n; lg("finlaser: %d guard(s) near Bond removed (%d so far)", n, gone); }
    }
    switch (K.flSub) {
    case 0:
        if (K.t < 60) return;
        portConsoleRunLine("ark_finale");
        K.flSub = 1; K.t = 0; return;
    case 1: {   /* the loadout and the views: x, z (stand), tx, ty, tz (target, auth), valid, kind */
        f32 b[3], best = -1, by = 0, bd = 0, gx = 0, gy = 0, gz = 0, gd = 1e9f, dx = 0, dy = 0, dz = 0, dd = 1e9f;
        s32 k, a; PropRecord *q, *glass = NULL, *door = NULL;
        if (K.t < 90) return;
        if (!bondinvHasInvItem(ITEM_PITONGUN)) { bondinvAddInvItem(ITEM_PITONGUN); }
        give_cur_player_ammo(AMMO_PITON, 1000);
        if (!bondinvHasInvItem(ITEM_WPPK)) bondinvAddInvItem(ITEM_WPPK);
        give_cur_player_ammo(AMMO_9MM, 200);
        bondAuth(b); e[0] = b[0]; e[1] = g_CurrentPlayer->prop->pos.y / s; e[2] = b[2];
        lg("finlaser: Bond at %.1f %.1f %.1f (eye %.1f) room %d, piton charge %d, PP7 ammo %d", b[0], b[1], b[2], e[1], bondRoom(),
           check_cur_player_ammo_amount_in_inventory(AMMO_PITON), check_cur_player_ammo_amount_in_inventory(AMMO_9MM));
        for (a = 0; a < 24; a++) {   /* the wall: a heading with a wall 80..400 ahead, nearest 200, no chr in the way */
            f32 yaw = a * 15.0f, d[3] = { sinf(yaw / 57.29578f), 0.0f, cosf(yaw / 57.29578f) }, w = flBgDist(e, d, 600.0f);
            if (w < 80.0f || w > 400.0f || flChrNear(yaw, 0, w)) continue;
            if (best < 0 || fabsf(w - 200.0f) < fabsf(best - 200.0f)) { best = w; by = yaw; }
        }
        if (best > 0) { f32 d[3] = { sinf(by / 57.29578f), 0.0f, cosf(by / 57.29578f) };
            K.flView[0][0] = b[0]; K.flView[0][1] = b[2]; K.flView[0][2] = e[0] + d[0] * best; K.flView[0][3] = e[1] - 8.0f; K.flView[0][4] = e[2] + d[2] * best; K.flView[0][5] = 1;
            lg("finlaser: wall view heading %.0f, wall %.1f auth ahead", by, best); }
        else lg("finlaser: no wall heading found from the spawn");
        bd = best > 0 ? by : 0.0f;
        for (a = 0; a < 24; a++) {   /* the floor: 110 ahead on a heading without a chr */
            f32 yaw = bd + 180.0f + a * 15.0f;
            if (flChrNear(yaw, 0, 150.0f)) continue;
            {   /* the ray down to the floor point must reach it (no wall in between) */
                f32 fx = b[0] + sinf(yaw / 57.29578f) * 110.0f, fz = b[2] + cosf(yaw / 57.29578f) * 110.0f, d[3] = { fx - e[0], b[1] - e[1], fz - e[2] }, l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                d[0] /= l; d[1] /= l; d[2] /= l;
                if (fabsf(flBgDist(e, d, l + 30.0f) - l) > 10.0f) continue; }
            K.flView[1][0] = b[0]; K.flView[1][1] = b[2]; K.flView[1][2] = b[0] + sinf(yaw / 57.29578f) * 110.0f; K.flView[1][3] = b[1];
            K.flView[1][4] = b[2] + cosf(yaw / 57.29578f) * 110.0f; K.flView[1][5] = 1; break;
        }
        for (q = g_ActivePropsHead; q; q = q->next) {   /* the nearest glass pane and door */
            f32 x, y, z, d;
            if (!q->obj) continue;
            x = q->pos.x / s; y = q->pos.y / s; z = q->pos.z / s; d = sqrtf((x - b[0]) * (x - b[0]) + (z - b[2]) * (z - b[2])) + fabsf(y - e[1]) * 2.0f;
            if (q->type == PROP_TYPE_OBJ && q->obj->type == PROPDEF_TINTED_GLASS) d -= (q->obj->flags & PROPFLAG_INVINCIBLE) ? 20000.0f : 10000.0f;   /* the finale's bulletproof panes first */   /* a window pane first (the finale's tinted panes), loose glass only without one */
            if (q->type == PROP_TYPE_OBJ && (q->obj->type == PROPDEF_TINTED_GLASS || q->obj->type == PROPDEF_GLASS) && d < gd) { gd = d; glass = q; gx = x; gy = y; gz = z; }
            if (q->type == PROP_TYPE_DOOR && d < dd && d > 40.0f) { dd = d; door = q; dx = x; dy = y; dz = z; K.flDoor = q; }
        }
        for (k = 0; k < 2; k++) {   /* a stand spot 70..130 off the target on Bond's floor with a clear BG line */
            PropRecord *t = k ? door : glass; f32 tx = k ? dx : gx, ty = k ? dy : gy, tz = k ? dz : gz; s32 got = 0, ri, ai;
            if (!t) { lg("finlaser: no %s found", kV[2 + k]); continue; }
            if (k) { ty = b[1] + 45.0f; }   /* the door: chest height on Bond's floor */
            f32 nrm[2] = { 0, 0 }; s32 hasN = 0;
            if (!k) {   /* the pane's face normal: its thinnest local axis in the world (as port_ark_facend.c thinAxis) */
                struct ModelRoData_BoundingBoxRecord *bb = t->obj->model ? chrobjGetBboxFromObjectRecord(t->obj) : NULL;
                if (bb) { f32 ext[3], bw = 1e30f; s32 r, th = 0;
                    ext[0] = bb->Bounds.xmax - bb->Bounds.xmin; ext[1] = bb->Bounds.ymax - bb->Bounds.ymin; ext[2] = bb->Bounds.zmax - bb->Bounds.zmin;
                    for (r = 0; r < 3; r++) { f32 l2 = sqrtf(t->obj->mtx.m[r][0] * t->obj->mtx.m[r][0] + t->obj->mtx.m[r][1] * t->obj->mtx.m[r][1] + t->obj->mtx.m[r][2] * t->obj->mtx.m[r][2]) * fabsf(ext[r]);
                        if (l2 < bw) { bw = l2; th = r; } }
                    nrm[0] = t->obj->mtx.m[th][0]; nrm[1] = t->obj->mtx.m[th][2];
                    { f32 l2 = sqrtf(nrm[0] * nrm[0] + nrm[1] * nrm[1]); if (l2 > 1e-6f) { nrm[0] /= l2; nrm[1] /= l2; hasN = 1; } } }
                lg("finlaser: glass normal %s %.2f %.2f", hasN ? "found" : "NOT found", nrm[0], nrm[1]);
            }
            for (ri = 0; ri < 4 && !got; ri++) for (ai = 0; ai < 24 && !got; ai++) {
                f32 r = 70.0f + ri * 20.0f, ang = ai * 15.0f / 57.29578f, sx = tx + sinf(ang) * r, sz = tz + cosf(ang) * r, fy = 0, ey, d[3], l;
                if (hasN) { if (ai >= 2) break; sx = tx + nrm[0] * r * (ai ? -1.0f : 1.0f); sz = tz + nrm[1] * r * (ai ? -1.0f : 1.0f); }   /* face on, either side */
                coord3d c; StandTile *tt;
                c.x = sx * s; c.y = (b[1] + 40.0f) * s; c.z = sz * s;
                tt = stanFindTileBelowPos(&c, NULL, &fy);
                if (!tt || fabsf(fy / s - b[1]) > 25.0f) continue;
                ey = fy / s + (e[1] - b[1]);
                { f32 o[3] = { sx, ey, sz }; d[0] = tx - sx; d[1] = ty - ey; d[2] = tz - sz; l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                  if (l < 1.0f) continue; d[0] /= l; d[1] /= l; d[2] /= l;
                  if (flBgDist(o, d, l) < l - 12.0f) continue; }
                K.flView[2 + k][0] = sx; K.flView[2 + k][1] = sz; K.flView[2 + k][2] = tx; K.flView[2 + k][3] = ty; K.flView[2 + k][4] = tz; K.flView[2 + k][5] = 1; got = 1;
                lg("finlaser: %s (obj type %d) at %.1f %.1f %.1f room %d, stand %.1f %.1f (%.0f off)", kV[2 + k], (s32)t->obj->type, tx, ty, tz, t->rooms[0], sx, sz, r);
            }
            if (!got) lg("finlaser: no stand spot for the %s at %.1f %.1f %.1f", kV[2 + k], tx, ty, tz);
        }
        {   /* far: the longest clear heading (a long beam down a corridor) */
            f32 fb = 0, fy = 0;
            for (a = 0; a < 48; a++) {
                f32 yaw = a * 7.5f, d[3] = { sinf(yaw / 57.29578f), 0.0f, cosf(yaw / 57.29578f) }, w = flBgDist(e, d, 1500.0f);
                if (w >= 1499.0f || flChrNear(yaw, 0, w)) continue;
                if (w > fb) { fb = w; fy = yaw; }
            }
            if (fb > 250.0f) { K.flView[4][0] = b[0]; K.flView[4][1] = b[2]; K.flView[4][2] = e[0] + sinf(fy / 57.29578f) * fb; K.flView[4][3] = e[1] - 12.0f; K.flView[4][4] = e[2] + cosf(fy / 57.29578f) * fb; K.flView[4][5] = 1;
                lg("finlaser: far view heading %.1f, wall %.1f auth ahead", fy, fb); }
        }
        for (k = 0; k < 5; k++) K.flView[k][6] = b[1];
        K.flN = 5; K.flV = 0; K.flT = 0; K.flBad = 0; K.flSub = 2; K.t = 0; return; }
    case 2: {   /* one view */
        f32 *v; s32 w;
        if (K.flV >= K.flN) { g_PortTrainFire = 0; K.flSub = 3; K.flT = 0; K.t = 0; return; }
        { static const s32 kOrd[5] = { 3, 2, 0, 1, 4 }; K.flCur = kOrd[K.flV]; }   /* the door first, before the finale's guards walk through it */
        v = K.flView[K.flCur];
        if (v[5] == 0) { if (K.flCur == 4) lg("finlaser: view far skipped (no long clear heading from the spawn)"); else issue("finlaser: view %s not found", kV[K.flCur]); K.flV++; return; }
        K.flT++;
        if (K.flT == 1) { K.flWait = 0; K.flSettle = 0; }
        {   /* before the Piton Gun / PP7 legs: the hand model loaded and settled 15 ticks (max 3 s) */
            s32 w0 = K.flT - 1, want = w0 == 40 ? ITEM_PITONGUN : w0 == 260 ? ITEM_WPPK : 0;
            if (want) {
                if (flLoaded(want) && g_CurrentPlayer->hands[GUNRIGHT].weapon_action_state == GUN_ANIM_STATE_IDLE) K.flSettle++; else K.flSettle = 0;
                if (K.flSettle < 15 && K.flWait < 180) { K.flWait++; if (K.flWait % 60 == 30 && !flLoaded(want)) currentPlayerEquipWeaponWrapper(GUNRIGHT, want); K.flT--; face(v[2], v[3], v[4]); return; }
                K.flWait = 0; K.flSettle = 0;
            }
        }
        if (K.flT == 1) {
            if (!placeAt(v[0], v[6] + 40.0f, v[1], &fl)) { issue("finlaser: no floor for view %s", kV[K.flCur]); K.flV++; K.flT = 0; return; }
            currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_PITONGUN);
            { f32 p[3]; bondAuth(p); lg("finlaser: view %s: Bond %.1f %.1f %.1f room %d, target %.1f %.1f %.1f", kV[K.flCur], p[0], p[1], p[2], bondRoom(), v[2], v[3], v[4]); }
        }
        face(v[2], v[3], v[4]);
        w = K.flT - 1;
        if (w < 40) { if (w == 30 && !flLoaded(ITEM_PITONGUN)) currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_PITONGUN); return; }
        if (w == 40 && K.flCur == 3 && K.flDoor && K.flDoor->door) lg("finlaser: view metal: the door is %s", doorIsClosed(K.flDoor->door) ? "shut" : "OPEN");
        if (w == 40) {
            if (!flLoaded(ITEM_PITONGUN)) { issue("finlaser: view %s: the Piton Gun is not in hand (item %d)", kV[K.flCur], getCurrentPlayerWeaponId(GUNRIGHT)); }
            K.flB0 = blk; K.flM0 = made; K.flE0 = g_NumImpactEntries; K.flGap = 0; K.flOn = -1; K.flShots = 0; K.flAmmo0 = rnd; K.flBad = -1; K.flFld = 0;
            g_PortTrainFire = 1; return;
        }
        if (w < 160) {   /* held 2 s */
            g_PortTrainFire = 1;
            if (K.flBad >= 0 && g_ClockTimer > 0) K.flFld += g_ClockTimer;   /* fields since the first round (the rate) */
            if (K.flBad < 0 && rnd != K.flAmmo0) K.flBad = w;   /* the first round */
            if (flBeamOn()) { if (K.flOn < 0) K.flOn = w; } else if (K.flOn >= 0) K.flGap++;
            if (w == 100) {
                BeamRecord *bm = &g_CurrentPlayer->hands[GUNRIGHT].weapon_beam;
                f32 ex = g_CurrentPlayer->prop->pos.x / s, ey = g_CurrentPlayer->prop->pos.y / s, ez = g_CurrentPlayer->prop->pos.z / s;
                f32 td = sqrtf((v[2] - ex) * (v[2] - ex) + (v[3] - ey) * (v[3] - ey) + (v[4] - ez) * (v[4] - ez));
                f32 mx = bm->pos.x / s - ex, my = bm->pos.y / s - ey, mz = bm->pos.z / s - ez, md = sqrtf(mx * mx + my * my + mz * mz);
                lg("finlaser: view %s: beam from %.1f %.1f %.1f (%.1f off the eye), %.1f auth long, eye to the target %.1f", kV[K.flCur], bm->pos.x / s, bm->pos.y / s, bm->pos.z / s, md, bm->unk1c / s, td);
                if (bm->unk00 < 0) issue("finlaser: view %s: no beam at the still", kV[K.flCur]);
                else if (bm->unk1c / s + md < 0.6f * td || bm->unk1c / s + md > td + 25.0f) issue("finlaser: view %s: the beam (%.1f + %.1f) does not end on the target (%.1f)", kV[K.flCur], bm->unk1c / s, md, td);
                snprintf(nm, sizeof nm, "finlaser_%s_beam", kV[K.flCur]); shot(nm); }
            return;
        }
        if (w == 160) {
            g_PortTrainFire = 0;
            lg("finlaser: view %s: held 120 ticks: %d rounds (first at tick %d), first beam at tick %d, gap ticks %d, holes blocked %d, Piton holes made %d (ring head %d -> %d)",
               kV[K.flCur], rnd - K.flAmmo0, K.flBad - 40, K.flOn - 40, K.flGap, blk - K.flB0, made - K.flM0, K.flE0, g_NumImpactEntries);
            {   /* GM-22 t944u: 4x RPM = a round every 1.5 fields = 40 rounds/s (stock 6 fields, 10/s) */
                f32 rps = K.flFld > 0 ? (rnd - K.flAmmo0 - 1) * 60.0f / K.flFld : 0.0f;
                lg("finlaser: view %s: rate %.1f rounds/s (%.0f RPM) over %d fields, expected 40 (2400 RPM, 4x stock 600)", kV[K.flCur], rps, rps * 60.0f, K.flFld);
                if (rps < 36.0f || rps > 44.0f) issue("finlaser: view %s: Piton fire rate %.1f rounds/s, not 4x (40)", kV[K.flCur], rps);
            }
            if (K.flOn < 0) issue("finlaser: view %s: no beam while the trigger was held", kV[K.flCur]);
            if (rnd == K.flAmmo0) issue("finlaser: view %s: no Piton Gun round fired", kV[K.flCur]);
            if (K.flOn >= 0 && K.flBad >= 0 && K.flOn - K.flBad > 1) issue("finlaser: view %s: the beam came %d ticks after the first round", kV[K.flCur], K.flOn - K.flBad);
            if (K.flGap) issue("finlaser: view %s: the beam was out %d tick(s) while the trigger was held", kV[K.flCur], K.flGap);
            if (made != K.flM0) issue("finlaser: view %s: %d bullet hole(s) from the Piton Gun", kV[K.flCur], made - K.flM0);
            if (blk == K.flB0 && K.flCur < 2) issue("finlaser: view %s: the Piton Gun rounds hit no background (blocked 0)", kV[K.flCur]);
            K.flShots = 0; return;
        }
        if (w <= 166) {   /* released: out within 1 tick */
            if (w >= 162 && flBeamOn() && !K.flShots) { K.flShots = 1; issue("finlaser: view %s: the beam still on %d ticks after the release", kV[K.flCur], w - 160); }
            if (w == 166) lg("finlaser: view %s: beam after release: %s", kV[K.flCur], flBeamOn() ? "ON" : "out");
            return;
        }
        if (w == 190) { snprintf(nm, sizeof nm, "finlaser_%s_after", kV[K.flCur]); shot(nm); currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK); return; }
        if (w < 260) { if (w == 230 && !flLoaded(ITEM_WPPK)) currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK); return; }
        if (w == 260) { K.flM0 = made; K.flB0 = blk; if (!flLoaded(ITEM_WPPK)) issue("finlaser: view %s: the PP7 is not in hand (item %d)", kV[K.flCur], getCurrentPlayerWeaponId(GUNRIGHT)); }
        if (w < 360) { g_PortTrainFire = ((w - 260) % 12) < 3; return; }   /* 8 taps */
        if (w == 360) {
            g_PortTrainFire = 0;
            lg("finlaser: view %s: PP7 8 taps: holes made %d, blocked %d", kV[K.flCur], made - K.flM0, blk - K.flB0);
            if (made == K.flM0) issue("finlaser: view %s: the PP7 made no bullet hole", kV[K.flCur]);
            if (blk != K.flB0) issue("finlaser: view %s: PP7 holes were blocked (%d)", kV[K.flCur], blk - K.flB0);
            return;
        }
        if (w == 375) { snprintf(nm, sizeof nm, "finlaser_%s_pp7", kV[K.flCur]); shot(nm); return; }
        if (w > 380 && !shotBusy()) { K.flV++; K.flT = 0; }
        return; }
    case 3:   /* release + weapon switch on the same tick; then an empty charge with the trigger held */
        K.flT++;
        if (K.flT == 1) { f32 *v = K.flView[0]; if (v[5]) placeAt(v[0], v[6] + 40.0f, v[1], &fl); currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_PITONGUN); }
        if (K.flView[0][5]) face(K.flView[0][2], K.flView[0][3], K.flView[0][4]);
        if (K.flT < 60) return;
        if (K.flT < 120) { g_PortTrainFire = 1; return; }
        if (K.flT == 120) { K.flOn = flBeamOn(); g_PortTrainFire = 0; currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK); K.flGap = 0;
            lg("finlaser: switch: beam %s before the release + switch", K.flOn ? "on" : "OUT"); if (!K.flOn) issue("finlaser: switch: no beam before the switch"); return; }
        if (K.flT < 200) {   /* never back on while the gun goes down and the PP7 comes up */
            if (K.flT >= 122 && flBeamOn()) K.flGap++;
            if ((K.flT == 135 || K.flT == 150) && getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_PITONGUN && g_CurrentPlayer->hands[GUNRIGHT].weapon_action_state < GUN_ANIM_STATE_SWITCH_LOWER)
                currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_WPPK);   /* the stock drops a switch asked for in the last firing tick: ask again, as a player would */
            if (K.flT == 199) { lg("finlaser: switch: beam on %d tick(s) after the release + switch, item now %d", K.flGap, getCurrentPlayerWeaponId(GUNRIGHT));
                if (K.flGap) issue("finlaser: switch: the beam was on %d tick(s) after the release + switch", K.flGap);
                if (getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_WPPK) issue("finlaser: switch: the PP7 is not in hand (item %d)", getCurrentPlayerWeaponId(GUNRIGHT)); }
            return; }
        if (K.flT == 200) { currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_PITONGUN); return; }
        if (K.flT < 280) return;
        if (K.flT == 280) {   /* 6 rounds left, nothing held back: hold until it runs dry */
            g_CurrentPlayer->hands[GUNRIGHT].weapon_ammo_in_magazine = 6; g_CurrentPlayer->ammoheldarr[AMMO_PITON] = 0;
            K.flAmmo0 = rnd; K.flBad = -1; K.flGap = 0; K.flOn = -1; g_PortTrainFire = 1; return; }
        if (K.flT < 460) {
            static s32 lastR;
            g_PortTrainFire = 1;
            if (rnd != lastR) { lastR = rnd; K.flBad = K.flT; }   /* the last round's tick */
            if (flBeamOn()) K.flOn = K.flT;
            return; }
        if (K.flT == 460) { g_PortTrainFire = 0;
            lg("finlaser: empty: %d rounds from 6, last round tick %d, beam last on tick %d (%d after), item now %d", rnd - K.flAmmo0, K.flBad - 280, K.flOn - 280, K.flOn - K.flBad, getCurrentPlayerWeaponId(GUNRIGHT));
            if (K.flOn - K.flBad > 9) issue("finlaser: empty: the beam stayed %d ticks after the last round", K.flOn - K.flBad);
            give_cur_player_ammo(AMMO_PITON, 1000); return; }
        if (K.flT < 480) return;
        {   s32 gp, gc, vp, vc, ag, av, ov, nf, pct;
            portDynPeak(&gp, &gc, &vp, &vc, &ag, &av, &ov, &nf, &pct);
            lg("finlaser: dyn peak this stage gfx %d of %d (%.1f%%) vtx %d of %d (%.1f%%), overflows %d, near-full %d; Piton rounds %d (%d without a hit point), holes blocked %d, made by other rounds %d, beams ended %d",
               gp, gc, gc ? 100.0f * gp / gc : 0.0f, vp, vc, vc ? 100.0f * vp / vc : 0.0f, ov, nf, rnd, nohit, blk, made, ends);
            if (ov || nf) issue("finlaser: dyn pool overflow %d / near-full %d frame(s)", ov, nf); }
        finish("finlaser ok");
        return;
    }
}
static void finp2Spec(void)
{
    finStoryTick();
    extern void portConsoleRunLine(const char *line);
    extern void set_missionstate(s32 state);
    extern void bossRunTitleStage(void);
    extern f32 portArkFacendDoorOpenPos(void);
    extern s32 portArkFacendRealDoor(f32 *cx, f32 *cy, f32 *cz, f32 *nx, f32 *nz, f32 *halfW, f32 *floorIn, f32 *floorOut, s32 *roomIn, s32 *roomOut);
    extern s32 portArkFacendDoorLocked(void);
    extern s32 portArkFacendGallerySpawned(void);
    extern s32 portArkMusicBeatState(s32 *loops, s32 *sinceStart, s32 *xTick);
    extern s32 portArkMusicPhase(void);
    extern s32 g_PortTrainFire;
    extern s32 alarm_timer;
    FacendP1Info q;
    FacendP2Info r;
    f32 p[3], cx, cy, cz, nx = 0, nz = -1, hw, fi, fo;
    s32 ri, ro, i;
    char st[480];
    if (g_CurrentPlayer->bondhealth < 1.0f) g_CurrentPlayer->bondhealth = 1.0f;
    facend_p1_info(&q);
    facend_p2_info(&r);
    if (K.t > 0 && K.sub >= 2 && (K.t % (5 * TPS)) == 0 && facend_state_text(st, (s32)sizeof st))
        lg("finp2: t %d sub %d %s | p2 stage %s alec %.1f %.1f %.1f room %d | g1 0x%x out %d arr %d hits %d dead %d fall %d | g2 0x%x out %d arr %d hits %d dead %d fall %d | legacy %d",
           K.t, K.sub, st, facend_p2_stage_name(r.stage), r.alecX, r.alecY, r.alecZ, r.alecRoom, (u32)r.g1Num, r.out[0], r.arrived[0], r.hits[0], r.dead[0], r.fall[0],
           (u32)r.g2Num, r.out[1], r.arrived[1], r.hits[1], r.dead[1], r.fall[1], portArkFacendPhase());
    if (K.sub >= 1 && portArkFacendGallerySpawned() && !K.p2Gal) { K.p2Gal = 1; issue("finp2: the old gallery wave (pad 132 / door 104) spawned"); }
    if (K.sub >= 1 && portArkFacendPhase() > PORT_ARK_FE_SEALED && facend_phase() < FACEND_PHASE_GLASS_VOLLEY
        && !(portArkFacendPhase() == PORT_ARK_FE_GLASS && portArkFacendP3Prestaged() && portArkFacendP3FireHeld() && !portArkFacendFireOn())) {   /* GM-18: the pre-staged squad (Fire! held) is allowed */ issue("finp2: legacy facend phase %d (> sealed) in the film flow", portArkFacendPhase()); finish("finp2 legacy"); return; }
    if (K.finp3 && K.p2Leg == 1 && !K.p3WhatIf) {   /* GM-18: Fire! now comes 40 ticks after package 3 starts - Bond's glass What-If goes in on its first squad tick */
        FacendP3Info o3; facend_p3_info(&o3);
        if (o3.entered && o3.stage == P3S_SQUAD) { K.p3WhatIf = 1; lg("finp3: What-If: Bond shoots pane 311 before Fire!"); if (!facend_p3_test_bond_breaks(1)) issue("finp3: What-If: pane 311 could not be broken"); }
    }
    finDecCheck(&r);
    if (K.findec && K.p2Leg == 0) {
        static s32 doneT;
        if (decPhotoTick()) return;
        if (K.sub == 0) doneT = 0;
        if (facend_dec_state() == FACEND_DEC_SLOT68 && !K.decPh && ++doneT > 150) { finish("findec ok"); return; }
    }
    {   static s32 wokeLatch;
        if (K.sub == 0) wokeLatch = 0;
        if (K.sub >= 2 && !wokeLatch && facend_phase() < FACEND_PHASE_BALCONY_AMBUSH && (r.woke[0] || r.woke[1])) { wokeLatch = 1; issue("finp2: a nearsighted room-65 guard woke before the trigger (%d %d)", r.woke[0], r.woke[1]); } }
    switch (K.sub) {
    case 0:
        if (K.t < 60) return;
        lg("finp2: leg %d: level start: machine %s, roles %d, p2 armed %d, legacy %d, resets %d", K.p2Leg + 1, facend_phase_name(facend_phase()), facend_roles_held(), r.armed, portArkFacendPhase(), facend_restart_count());
        if (facend_phase() != FACEND_PHASE_IDLE) issue("finp2: leg %d: machine %s at level start, want IDLE", K.p2Leg + 1, facend_phase_name(facend_phase()));
        if (facend_roles_held()) issue("finp2: leg %d: %d role(s) survived the load", K.p2Leg + 1, facend_roles_held());
        if (r.armed || r.stage || r.sealed || r.trigger || r.cover) issue("finp2: leg %d: package-2 state survived the load (armed %d stage %d sealed %d trigger %d cover %d)", K.p2Leg + 1, r.armed, r.stage, r.sealed, r.trigger, r.cover);
        if (portArkFacendPhase() != PORT_ARK_FE_IDLE) issue("finp2: leg %d: legacy phase %d at level start", K.p2Leg + 1, portArkFacendPhase());
        if (K.p2Leg == 0) K.p2Reset0 = facend_restart_count();
        else if (facend_restart_count() <= K.p2Reset0) issue("finp2: leg %d: no reset since leg 1", K.p2Leg + 1);
        {   FacendP3Info t3; facend_p3_info(&t3);
            if (t3.entered || t3.stage || t3.jumpers || t3.holesCaptured || t3.handoff) issue("finp3: leg %d: package-3 state survived the load (entered %d stage %d jumpers %d holes %d handoff %d)", K.p2Leg + 1, t3.entered, t3.stage, t3.jumpers, t3.holesCaptured, t3.handoff);
            if (facend_decals_count(NULL)) issue("finp3: leg %d: %d persistent hole(s) survived the load", K.p2Leg + 1, facend_decals_count(NULL)); }
        {   FacendP4Info t4; facend_p4_info(&t4);
            if (t4.entered || t4.stage || t4.blasted || t4.hostage || t4.executed || t4.music || t4.unlockT >= 0 || t4.exitMode)
                issue("finp4: leg %d: package-4 state survived the load (entered %d stage %d blasted %d hostage %d executed %d music %d unlocked %d exit mode %d)",
                      K.p2Leg + 1, t4.entered, t4.stage, t4.blasted, t4.hostage, t4.executed, t4.music, t4.unlockT >= 0, t4.exitMode); }
        finStart("finp2");
        K.p2T0 = K.total; K.p2SealT = 0; K.p2BeatOk = 0; K.p2FallShot = 0; K.p2Gal = 0;
        K.sub = 1; K.t = 0; return;
    case 1:
        if (K.t < 90) return;
        lg("finp2: after ark_finale: machine %s, alec 0x%x, r65 guards 0x%x / 0x%x (blind %d %d)", facend_phase_name(facend_phase()), (u32)facend_role_chrnum(FACEND_ROLE_ALEC), (u32)r.g1Num, (u32)r.g2Num, r.blind[0], r.blind[1]);
        if (facend_phase() != FACEND_PHASE_HATCH_APPROACH) issue("finp2: machine %s after ark_finale, want HATCH_APPROACH", facend_phase_name(facend_phase()));
        if (!r.armed) issue("finp2: package 2 not armed after ark_finale");
        if (r.g1Num < 0 || r.g2Num < 0) issue("finp2: room-65 guards not bound (0x%x 0x%x)", (u32)r.g1Num, (u32)r.g2Num);
        if (!r.blind[0] || !r.blind[1]) issue("finp2: room-65 guards not nearsighted (%d %d)", r.blind[0], r.blind[1]);
        K.sub = 2; K.t = 0; return;
    case 2:   /* package 1: stick forward into room 60 */
        g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 60;
        if (bondRoom() == FACEND_ROOM_HATCH && K.t > 20) { g_PortGotoActive = 0; g_PortGotoStickY = 0; p2Mark(0, "Bond in room 60"); K.sub = 3; K.t = 0; return; }
        if (K.t > 8 * TPS) { g_PortGotoActive = 0; issue("finp2: Bond did not reach room 60 in 8 s"); K.sub = 3; K.t = 0; }
        return;
    case 3:   /* the vent, the scientist, Alec back at the decoder door */
        if (facend_hatch_centre(&cx, &cy, &cz) && facend_phase() == FACEND_PHASE_HATCH_APPROACH) face(cx, cy - 6.0f, cz);
        if (q.waitReached && facend_phase() == FACEND_PHASE_WAIT_DECODER) { p2Mark(1, "package 1 done: Alec at the decoder door"); frPlan(1928.0f, -6612.0f, -512.0f); K.sub = 4; K.t = 0; return; }
        if (K.t > 75 * TPS) { issue("finp2: package 1 did not reach Alec waiting at the decoder door in 75 s (machine %s, stage %d)", facend_phase_name(facend_phase()), q.alecStage); finish("finp2 p1"); }
        return;
    case 4: {   /* Bond walks into room 61 */
        f32 d = 0;
        if (K.frI < K.frN) {
            /* GM-6: Alec waits beside the decoder door, right on the stock route's last leg (pad 467 -> 466): pass him on the door side */
            f32 tx = K.frPt[K.frI][0], tz = K.frPt[K.frI][1], b[3], ux, uz, l, t, ex, ez;
            bondAuth(b); ux = tx - b[0]; uz = tz - b[2]; l = sqrtf(ux * ux + uz * uz);
            if (l > 1.0f && q.alecRoom == FACEND_ROOM(61)) {
                ux /= l; uz /= l; t = (q.alecX - b[0]) * ux + (q.alecZ - b[2]) * uz;
                ex = q.alecX - (b[0] + ux * t); ez = q.alecZ - (b[2] + uz * t);
                if (t > 0.0f && t < l && ex * ex + ez * ez < 12.0f * 12.0f) { tx = q.alecX; tz = q.alecZ + 17.0f; }   /* +z: the corridor side, away from the door wall */
            }
            d = frSteer(tx, tz, 1);
            if (tx == K.frPt[K.frI][0] && tz == K.frPt[K.frI][1] && d < (K.frI == K.frN - 1 ? 8.0f : 12.0f)) K.frI++;
        }
        if (K.frI >= K.frN || K.t > 15 * TPS) { g_PortGotoActive = 0; g_PortGotoStickY = 0; bondAuth(p); lg("finp2: Bond in room %d at %.1f %.1f", bondRoom(), p[0], p[2]); K.sub = 5; K.t = 0; K.wp = 0; }
        return; }
    case 5:   /* in front of the decoder door, on its axis, facing it (finreal) */
        if (!portArkFacendRealDoor(&cx, &cy, &cz, &nx, &nz, &hw, &fi, &fo, &ri, &ro)) { issue("finp2: no decoder door frame"); finish("finp2 door"); return; }
        {   /* GM-28 (gm28v2 finesc): Bond wedged next to Alec on his wait spot for 12 s - no progress in 2 s: a side step away from Alec, then on */
            static s32 chkT; static f32 lastD, sx, sz;
            f32 tx = cx - nx * 36.0f, tz = cz - nz * 36.0f, d;
            if (K.t < chkT || K.t <= 1) { chkT = 0; lastD = 1.0e9f; }
            if (K.wp > 0) { K.wp -= g_ClockTimer > 0 ? g_ClockTimer : 1; frSteer(sx, sz, 1); if (K.t > 16 * TPS) { issue("finp2: could not walk in front of the decoder door"); finish("finp2 door"); } return; }
            d = frSteer(tx, tz, 1);
            if (d < 2.5f) { g_PortGotoStickY = 0; frSteer(cx, cz, 0); g_PortGotoActive = 0; bondAuth(p); lg("finp2: in front of the decoder door at %.1f %.1f, facing it", p[0], p[2]); K.sub = 6; K.t = 0; return; }
            if (K.t - chkT >= 2 * TPS) {
                if (lastD - d < 3.0f && d > 6.0f) {
                    f32 b[3], ux, uz, l, px, pz;
                    bondAuth(b); ux = tx - b[0]; uz = tz - b[2]; l = sqrtf(ux * ux + uz * uz); if (l < 1.0f) l = 1.0f; ux /= l; uz /= l;
                    px = -uz; pz = ux;
                    if (px * (q.alecX - b[0]) + pz * (q.alecZ - b[2]) > 0.0f) { px = -px; pz = -pz; }
                    sx = b[0] + px * 24.0f + ux * 8.0f; sz = b[2] + pz * 24.0f + uz * 8.0f; K.wp = 50;
                    lg("finp2: stuck %.1f from the decoder door spot (Alec at %.1f %.1f) - a side step to %.1f %.1f", d, q.alecX, q.alecZ, sx, sz);
                }
                lastD = d; chkT = K.t;
            }
            if (K.t > 16 * TPS) { issue("finp2: could not walk in front of the decoder door"); finish("finp2 door"); } }
        return;
    case 6:   /* Z: the stock decoder opens the door */
        g_PortTrainFire = K.t >= 10 && (K.t - 10) % 240 < 12;
        if (r.decApplied && !K.p2DecApp) {   /* GM-17: seated in the room-61 plate the moment Bond applied it, the door still shut */
            FacendDecInfo dd; facend_dec_info(&dd); K.p2DecApp = 1;
            lg("finp2: leg %d: decoder applied at t %d: state %s, objs %d alive %d, door %.2f open", K.p2Leg + 1, r.decAppliedT, facend_dec_state_name(dd.state), dd.objs, dd.alive, portArkFacendDoorOpenPos());
            if (dd.state != FACEND_DEC_SLOT61 || dd.objs != 1 || !dd.alive) issue("finp2: decoder applied but not seated in the room-61 plate (state %s, objs %d, alive %d)", facend_dec_state_name(dd.state), dd.objs, dd.alive);
            if (portArkFacendDoorOpenPos() > 0.05f) issue("finp2: the decoder only showed with the door already open (%.2f)", portArkFacendDoorOpenPos());
        }
        if (portArkFacendDoorOpenPos() > 0.05f) {
            FacendDecInfo dd; facend_dec_info(&dd);
            g_PortTrainFire = 0; p2Mark(2, "decoder door opening");
            lg("finp2: leg %d: door opening: decoder %s, seated %d ticks before the door moved (applied hook %d, path openings held off %d)", K.p2Leg + 1, facend_dec_state_name(dd.state), dd.seat61T >= 0 ? g_GlobalTimer - dd.seat61T : -1, r.decApplied, r.chrDoorBlocked);
            if (!r.decApplied) issue("finp2: the decoder apply was not seen (gunfire.c hook) before the door opened");
            if (dd.state != FACEND_DEC_SLOT61) issue("finp2: the decoder door opens with the decoder %s, want in the room-61 plate", facend_dec_state_name(dd.state));
            else if (dd.seat61T < 0 || g_GlobalTimer - dd.seat61T < 90) issue("finp2: decoder seated only %d ticks before the door opened, want it there during the whole unlock (~180)", dd.seat61T >= 0 ? g_GlobalTimer - dd.seat61T : -1);
            K.sub = 7; K.t = 0; K.p2Calls0 = r.calls; return; }
        if (K.t > 25 * TPS) { g_PortTrainFire = 0; issue("finp2: the decoder door did not open within 25 s"); finish("finp2 door"); }
        return;
    case 7:   /* leg 2 What-If: Bond stays in room 61 for 14 s - Alec goes in and calls, nothing seals
               * (GM-13: since the decoder scene Alec first pulls the decoder at the room-61 plate and needs
               * ~8.6 s to the top of the stairs; his first call is due 6 s after the door opened, so 10 s raced it) */
        if (K.p2Leg == 1 && K.t < 14 * TPS) {
            static f32 hold[3];
            static s32 holdK = -1;   /* the sub's start (K.total - K.t): hold is taken on the first tick of this sub, whatever the clock step */
            if (portArkFacendRealDoor(&cx, &cy, &cz, &nx, &nz, &hw, &fi, &fo, &ri, &ro)) frSteer(cx, cz, 0);
            g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
            /* Bond stands still in room 61 (Alec running in past him must not shove him through the doorway) */
            if (holdK != K.total - K.t) { holdK = K.total - K.t; bondAuth(hold); }
            else { bondAuth(p); if ((p[0] - hold[0]) * (p[0] - hold[0]) + (p[2] - hold[2]) * (p[2] - hold[2]) > 4.0f) placeAt(hold[0], hold[1] + 40.0f, hold[2], NULL); }
            if (facend_phase() != FACEND_PHASE_WAIT_DECODER) { issue("finp2: What-If: machine %s while Bond is still in room 61, want WAIT_DECODER", facend_phase_name(facend_phase())); }
            if (portArkFacendDoorLocked() || portArkFacendPhase() >= PORT_ARK_FE_SEALED) { issue("finp2: What-If: the door sealed with Bond outside"); finish("finp2 sealed out"); return; }
            return;
        }
        if (K.p2Leg == 1) {
            lg("finp2: What-If: after 14 s in room 61: alec stage %s inside %d, calls %d, door %.2f", facend_p2_stage_name(r.stage), r.alecIn, r.calls, portArkFacendDoorOpenPos());
            if (r.calls < 1) issue("finp2: What-If: Alec did not call Bond in");
            if (!r.alecIn) issue("finp2: What-If: Alec did not go inside while Bond waited");
            if (portArkFacendDoorOpenPos() < 0.6f) issue("finp2: What-If: the decoder door was not held open (%.2f)", portArkFacendDoorOpenPos());
        }
        K.sub = 8; K.t = 0; K.wp = 0; return;
    case 8:   /* stick forward through the doorway, then a step west on the catwalk (out of Alec's way) */
        if (portArkFacendDoorOpenPos() < 0.6f && facend_phase() == FACEND_PHASE_WAIT_DECODER) { if (K.t > 6 * TPS) { issue("finp2: the decoder door closed before Bond went in"); finish("finp2 door"); } return; }
        if (portArkFacendRealDoor(&cx, &cy, &cz, &nx, &nz, &hw, &fi, &fo, &ri, &ro)) {
            static f32 tx, tz;
            f32 d;
            if (!K.wp) { tx = cx + nx * 40.0f + 25.0f; tz = cz + nz * 40.0f; K.wp = 1; }
            if (K.wp == 1) { d = frSteer(cx + nx * 34.0f, cz + nz * 34.0f, 1); if (d < 6.0f) K.wp = 2; }
            else { d = frSteer(tx, tz, 1); if (d < 5.0f) { g_PortGotoActive = 0; g_PortGotoStickY = 0; bondAuth(p); p2Mark(3, "Bond inside"); lg("finp2: Bond inside at %.1f %.1f %.1f room %d", p[0], p[1], p[2], bondRoom()); K.sub = 9; K.t = 0; return; } }
        }
        if (K.t > 10 * TPS) { g_PortGotoActive = 0; bondAuth(p); issue("finp2: Bond did not get inside in 10 s (%.1f %.1f room %d)", p[0], p[2], bondRoom()); K.sub = 9; K.t = 0; }
        return;
    case 9:   /* the seal: door shut + locked, decoder placed, alarm, beat */
        if (!r.bondIn && facend_phase() < FACEND_PHASE_SEAL_AND_SPRINT && K.t > 30) {   /* GM-28 (gm28e2): Alec walking in nudged Bond back to the door line - a few steps further in */
            f32 bp[3]; static s32 said;
            bondAuth(bp);
            if (frSteer(1931.0f, -626.0f, 1) < 3.0f) { g_PortGotoActive = 0; g_PortGotoStickY = 0; }
            if (!said++) lg("finp2: Bond is back on the door line (%.1f %.1f) - a few steps further in", bp[0], bp[2]);
        } else if (K.t > 30 && g_PortGotoActive) { g_PortGotoActive = 0; g_PortGotoStickY = 0; }
        if (r.stage >= 3) face(r.alecX, r.alecY + 10.0f, r.alecZ);
        if (facend_phase() >= FACEND_PHASE_SEAL_AND_SPRINT && !K.p2Mark[4]) p2Mark(4, "SEAL_AND_SPRINT");
        if (r.sealed && !K.p2Mark[5]) { p2Mark(5, "door shut + locked"); if (!portArkFacendDoorLocked()) issue("finp2: sealed but the door does not read locked"); }
        if (r.alarm && !K.p2Mark[6]) { p2Mark(6, "decoder placed, alarm + beat cue"); K.p2SealT = K.total; lg("finp2: alarm_timer %d, legacy phase %d", alarm_timer, portArkFacendPhase()); if (alarm_timer <= 0) issue("finp2: no alarm after the seal"); p2TalkCheck(&r, 0); }
        if (K.p2Mark[6]) { K.sub = 10; K.t = 0; return; }
        if (K.t > 22 * TPS) { issue("finp2: no seal 10 s after Bond went in (machine %s, sealed %d placed %d, p2 stage %s, bond in %d alec in %d)", facend_phase_name(facend_phase()), r.sealed, r.placed, facend_p2_stage_name(r.stage), r.bondIn, r.alecIn); finish("finp2 seal"); }
        return;
    case 10:  /* the sprint: landing, foot of the stairs, the green circle */
        face(r.alecX, r.alecY + 10.0f, r.alecZ);
        {   s32 loops = 0, since = 0, xt = 0, mst = portArkMusicBeatState(&loops, &since, &xt);
            if (!K.p2BeatOk && mst == 4) { K.p2BeatOk = 1; lg("finp2 music: beat running %.2f s after the alarm", (K.total - K.p2SealT) / 60.0f); }
            if (portArkMusicPhase() >= 2) issue("finp2 music: Facility X before the hostage moment"); }
        if (r.stage == 6 && !K.p2Mark[7]) {
            p2Mark(7, "Alec U-turn on the landing");
            /* GM-25 (Rudi t915u): after the plug he is straight off - no stand / twitch on the plate before the run */
            lg("finp2: GM-25 decoder run-off: off the plate %d ticks after the sprint order, heading snaps %d (max %.2f rad/tick), action changes %d", r.runStall, r.decYawSnaps, r.decYawMax, r.decActChg);
            if (r.runStall < 0 || r.runStall > 20) issue("finp2: GM-25: Alec took %d ticks to get off the plate after the plug, want <= 20 (no glitch)", r.runStall);
            if (r.decYawSnaps) issue("finp2: GM-25: %d heading snap(s) between the plug and flight 2 (max %.2f rad/tick)", r.decYawSnaps, r.decYawMax);
            if (r.decActChg > 8) issue("finp2: GM-25: %d action changes between the plug and flight 2, want a clean run (<= 8)", r.decActChg);
        }
        if (r.stage == 8 && !K.p2Mark[8]) { p2Mark(8, "Alec on the bottling floor, sprinting south"); }
        if (!K.p2TalkDone && (r.talkN >= FACEND_P2_TALK_N || K.total - K.p2SealT > 6 * TPS)) p2TalkCheck(&r, 1);
        if (K.p2Leg == 0 && r.stage >= 7 && r.stage <= 8 && !K.p2Shots && !shotBusy()) { K.p2Shots = 1; shot("finp2_alec_sprint"); lg("finp2: sprint shot: Alec %.1f %.1f %.1f room %d", r.alecX, r.alecY, r.alecZ, r.alecRoom); }
        if (facend_phase() == FACEND_PHASE_BALCONY_AMBUSH) {
            p2Mark(9, "BALCONY_AMBUSH (green circle)");
            lg("finp2: trigger: alec %.1f %.1f %.1f, circle %.1f %.1f, forced %d, sprint %d ticks, assists %d", r.alecX, r.alecY, r.alecZ, r.trigX, r.trigZ, r.trigForced, r.sprintTicks, r.sprintAssist);
            if (r.trigForced) issue("finp2: the trigger was forced (Alec never reached the circle)");
            if (fabsf(r.trigX - 1881.1f) > 0.5f || fabsf(r.trigZ + 865.7f) > 0.5f) issue("finp2: circle at %.1f %.1f, want 1881.1 -865.7", r.trigX, r.trigZ);
            if (!K.p2Mark[7] || !K.p2Mark[8]) issue("finp2: Alec skipped the green path (landing %d floor %d)", K.p2Mark[7], K.p2Mark[8]);
            if (!r.door69) issue("finp2: prop 69 did not open");
            {   ChrRecord *al = facend_role_chr(FACEND_ROLE_ALEC); K.p3Gun0 = al ? facend_gun_held(al) : -1;
                lg("finp2: Alec's gun at the ambush: %s", facend_gun_name(K.p3Gun0));
                if (K.p3Gun0 != FACEND_GUN_PP7SIL) issue("finp2: Alec holds %s at the ambush, want the silenced PP7", facend_gun_name(K.p3Gun0)); }
            K.sub = 11; K.t = 0; return;
        }
        if (K.t > 35 * TPS) { issue("finp2: no ambush 35 s after the seal (p2 stage %s at %.1f %.1f %.1f)", facend_p2_stage_name(r.stage), r.alecX, r.alecY, r.alecZ); finish("finp2 sprint"); }
        return;
    case 11:  /* the balcony: both out, Alec's bursts (leg 1) / Bond's kills (leg 2), the falls */
        {   f32 gx, gz; s32 k = (r.dead[0] || !r.arrived[0]) ? 1 : 0;
            facend_p2_guard_spot(K.p2FallShot ? (r.fall[1] ? 1 : 0) : k, &gx, &gz);
            face(gx, (K.p2FallShot && r.fall[1]) ? -6690.0f : -6585.0f, gz); }
        {   s32 loops = 0, since = 0, xt = 0, mst = portArkMusicBeatState(&loops, &since, &xt);
            if (!K.p2BeatOk && mst == 4) { K.p2BeatOk = 1; lg("finp2 music: beat running %.2f s after the alarm", (K.total - K.p2SealT) / 60.0f); } (void)loops; (void)since; (void)xt; }
        if (r.arrived[0] && r.arrived[1] && !K.p2Mark[10]) { p2Mark(10, "both room-65 guards on the balcony"); if (K.p2Leg == 0 && !shotBusy()) shot("finp2_balcony_guards"); }
        if (K.finp3 && !K.p3Placed && r.stage >= 14) { K.p3Placed = 1; placeAt(P3_VIEW_X, ARK_DY + 40.0f, P3_VIEW_Z, NULL); lg("finp3: Bond to the tank-hall view spot for the KF7 pickup"); }   /* PS_PICK_RUN */
        if (K.finp3 && K.p3Placed && r.stage >= 14) face(r.alecX, r.alecY - 10.0f, r.alecZ);
        if (K.p2Leg == 1) for (i = 0; i < 2; i++) if (r.arrived[i] && !r.dead[i]) { lg("finp2: What-If: Bond shoots room-65 guard %d", i + 1); facend_p2_test_bond_kills(i); }
        if (K.p2Leg == 0 && r.fall[1] == 1 && !K.p2FallShot && !shotBusy()) { K.p2FallShot = 1; }
        if (K.p2Leg == 0 && K.p2FallShot == 1 && r.fall[1] >= 1 && !shotBusy()) { static s32 w; if (++w >= 18) { w = 0; K.p2FallShot = 2; shot("finp2_railing_fall"); } }
        if (r.dead[0] && r.dead[1] && r.fall[0] != 1 && r.fall[1] != 1 && !shotBusy()) {
            p2Mark(11, "both room-65 guards down");
            lg("finp2: guards: g1 0x%x killer %d hits %d forced %d fall %d y %.1f -> %.1f at %.1f %.1f room %d | g2 0x%x killer %d hits %d forced %d fall %d y %.1f -> %.1f at %.1f %.1f room %d | line %d",
               (u32)r.g1Num, r.killer[0], r.hits[0], r.forced[0], r.fall[0], r.fallY0[0], r.fallY1[0], r.fallX1[0], r.fallZ1[0], r.fallRoom[0],
               (u32)r.g2Num, r.killer[1], r.hits[1], r.forced[1], r.fall[1], r.fallY0[1], r.fallY1[1], r.fallX1[1], r.fallZ1[1], r.fallRoom[1], r.line);
            /* GM-21 (t904u): both room-65 guards fight Alec alone - never aim at / fire at / hit Bond (both legs) */
            lg("finp2: GM-21 targets: g1 aim Alec %d / Bond %d ticks, fire ticks Alec %d / Bond %d, Bond hit rolls %d | g2 aim Alec %d / Bond %d ticks, fire ticks Alec %d / Bond %d, Bond hit rolls %d",
               r.aimAlec[0], r.aimBond[0], r.firedAlec[0], r.firedBond[0], r.bondHitsBlocked[0], r.aimAlec[1], r.aimBond[1], r.firedAlec[1], r.firedBond[1], r.bondHitsBlocked[1]);
            for (i = 0; i < 2; i++) {
                if (r.aimBond[i]) issue("finp2: room-65 guard %d aimed at Bond for %d tick(s), want Alec only", i + 1, r.aimBond[i]);
                if (r.firedBond[i]) issue("finp2: room-65 guard %d fired %d tick(s) not at Alec (Bond)", i + 1, r.firedBond[i]);
                if (r.bondHitsBlocked[i]) issue("finp2: room-65 guard %d rolled %d hit(s) on Bond", i + 1, r.bondHitsBlocked[i]);
            }
            if (K.p2Leg != 1 && r.aimAlec[0] + r.aimAlec[1] == 0) issue("finp2: neither room-65 guard ever aimed at Alec");
            if (K.p2Leg != 1) {
                if (r.killer[0] != 1 || r.killer[1] != 1) issue("finp2: killers %d %d, want Alec (1) for both", r.killer[0], r.killer[1]);
                if (r.hits[0] != FACEND_R65_HITS_G1 || r.hits[1] != FACEND_R65_HITS_G2) issue("finp2: Alec hits %d / %d, want %d / %d", r.hits[0], r.hits[1], FACEND_R65_HITS_G1, FACEND_R65_HITS_G2);
                /* GM-18 (5.6): exactly one real round per guard, it hits, no extra / stray round; railing guard first, then the stairs guard */
                lg("finp2: GM-28 rounds per guard: rounds g1 %d g2 %d, Alec rounds %d (extra %d, stray %d), forced %d, kill order %d then %d (guard %d then %d), kill ticks g1 %d g2 %d",
                   r.rounds[0], r.rounds[1], r.alecRounds, r.extraRounds, r.strayRounds, r.forced[0] + r.forced[1], r.killOrder[0], r.killOrder[1], r.killOrder[0] + 1, r.killOrder[1] + 1, r.killT[0], r.killT[1]);
                /* GM-28 #2 (Rudi t977u): 3 / 4 real rounds per guard (like Bond's), each one a hit, he keeps firing until the fall */
                if (r.rounds[0] != FACEND_R65_HITS_G1 || r.rounds[1] != FACEND_R65_HITS_G2) issue("finp2: Alec's rounds %d / %d at the guards, want %d / %d (GM-28: 3-4 hits like Bond's)", r.rounds[0], r.rounds[1], FACEND_R65_HITS_G1, FACEND_R65_HITS_G2);
                if (r.alecRounds > FACEND_R65_HITS_G1 + FACEND_R65_HITS_G2 + 2 || r.extraRounds > 2 || r.strayRounds) issue("finp2: Alec fired %d round(s) in the ambush (extra %d, stray %d), want %d", r.alecRounds, r.extraRounds, r.strayRounds, FACEND_R65_HITS_G1 + FACEND_R65_HITS_G2);
                if (r.forced[0] + r.forced[1] > 0) issue("finp2: %d forced kill(s) (no round fired in time)", r.forced[0] + r.forced[1]);
                if (r.killOrder[0] != FACEND_R65_FIRST_GUARD || r.killOrder[1] != 1 - FACEND_R65_FIRST_GUARD) issue("finp2: kill order guard %d then %d, want the railing guard (2) then the stairs guard (1)", r.killOrder[0] + 1, r.killOrder[1] + 1);
                /* GM-25 (Rudi t916u): the gallery kills flow - no kneel, no heading snap, no run between the kills */
                lg("finp2: GM-25 gallery motion: heading snaps %d (max %.2f rad/tick), kneel ticks %d, action changes %d, runs %d", r.monYawSnaps, r.monYawMax, r.monKneel, r.monActChg, r.monRuns);
                if (r.monKneel) issue("finp2: GM-25: Alec knelt %d tick(s) in the gallery fight, want standing shots", r.monKneel);
                if (r.monYawSnaps) issue("finp2: GM-25: %d heading snap(s) (> %.2f rad in one tick, max %.2f) in the gallery fight, want smooth turns", r.monYawSnaps, FACEND_P2_SNAP, r.monYawMax);
                if (r.monActChg > 12) issue("finp2: GM-25: %d action changes in the gallery fight, want a smooth flow (<= 12)", r.monActChg);
            } else {
                if (r.killer[0] != 2 || r.killer[1] != 2) issue("finp2: What-If: killers %d %d, want Bond (2) for both", r.killer[0], r.killer[1]);
                if (!r.line) issue("finp2: What-If: Alec's line for Bond's kills was not shown");
            }
            if (r.arrived[0]) {
                if (r.fall[0] != 2) issue("finp2: guard 1 stair tumble did not finish (%d)", r.fall[0]);
                if (r.fallY1[0] > r.fallY0[0] - 25.0f) issue("finp2: guard 1 did not go down the stairs (y %.1f -> %.1f)", r.fallY0[0], r.fallY1[0]);
                if (r.fallX1[0] < 1960.0f) issue("finp2: guard 1 ended at x %.1f, not on the stair landing", r.fallX1[0]);
            }
            if (r.arrived[1]) {
                if (r.fall[1] != 2) issue("finp2: guard 2 railing fall did not finish (%d)", r.fall[1]);
                if (r.fallY1[1] > -6680.0f || r.fallY1[1] < -6720.0f) issue("finp2: guard 2 ended at y %.1f, not on the hall floor", r.fallY1[1]);
                if (r.fallZ1[1] < -1236.0f) issue("finp2: guard 2 ended at z %.1f, inside the railing line", r.fallZ1[1]);
                if (r.fallRoom[1] != FACEND_ROOM(66)) issue("finp2: guard 2 corpse in room %d, want the hall (room 66 = %d)", r.fallRoom[1], FACEND_ROOM(66));
            }
            if (K.finp3 && !K.p3Placed && !placeAt(P3_VIEW_X, ARK_DY + 40.0f, P3_VIEW_Z, NULL)) issue("finp3: no floor for Bond's view spot");   /* the KF7 pickup + package 3 from the tank hall */
            K.sub = 12; K.t = 0; return;
        }
        if (K.t > 50 * TPS) { issue("finp2: the room-65 guards were not down 50 s after the ambush (dead %d %d, out %d %d, arrived %d %d)", r.dead[0], r.dead[1], r.out[0], r.out[1], r.arrived[0], r.arrived[1]); K.sub = 12; K.t = 0; }
        return;
    case 12:  /* Alec in cover in the rear third of the tanks */
        face(r.alecX, r.alecY + 10.0f, r.alecZ);
        if (r.cover && (r.coverTicks > 60 || (r.coverTicks >= FACEND_P3_START_DELAY && facend_phase() >= FACEND_PHASE_GLASS_VOLLEY))) {   /* GM-18: package 3 takes over after 20 ticks */
            p2Mark(12, "Alec in cover");
            lg("finp2: Alec in cover at %.1f %.1f %.1f room %d (%.1f from the spot), assists %d", r.alecX, r.alecY, r.alecZ, r.alecRoom, r.coverDist, r.sprintAssist);
            if (K.p2Leg != 1) gm28RunGun(&r);   /* GM-28 #16, per leg (the end-of-spec line sees only the last leg) */
            if (r.coverDist > 10.0f) issue("finp2: Alec %.1f from the cover spot", r.coverDist);
            if (r.alecZ < -900.0f) issue("finp2: GM-28 #1: Alec at z %.1f, not at the front tank row (the rear wall)", r.alecZ);
            if (!K.p2BeatOk) issue("finp2 music: the beat loop never ran");
            if (facend_phase() != FACEND_PHASE_BALCONY_AMBUSH && facend_phase() != FACEND_PHASE_GLASS_VOLLEY) issue("finp2: machine %s at the end, want BALCONY_AMBUSH / GLASS_VOLLEY", facend_phase_name(facend_phase()));
            lg("finp2: KF7 pickup: done %d at %.1f %.1f, %d prop(s) taken, assists %d, Alec's gun %s", r.pickup, r.pickX, r.pickZ, r.pickCollected, r.pickAssist, facend_gun_name(r.alecGun));
            if (r.g2Num >= 0 && !r.pickup) issue("finp2: Alec did not pick up guard 2's KF7");
            if (K.p2Leg == 0 && r.pickAssist) issue("finp2: the KF7 pickup needed %d assist(s) (glide / placed), want a clean run to the body", r.pickAssist);
            lg("finp2: GM-25 KF7: gun seen %d at %.1f %.1f (retargets %d), Alec's feet %.1f auth from it at the pickup", r.gunSeen, r.gunX, r.gunZ, r.gunRetarget, r.pickGunDist);
            if (r.g2Num >= 0 && r.pickup && (!r.gunSeen || r.pickGunDist < 0.0f || r.pickGunDist > FACEND_P2_GUN_STAND + 3.0f)) issue("finp2: GM-25: Alec picked up the KF7 %.1f auth from it (seen %d), want right at it (<= %.0f)", r.pickGunDist, r.gunSeen, FACEND_P2_GUN_STAND + 3.0f);
            if (r.kill2GT > 0 && r.coverGT > 0) lg("finp2: GM-18 timing: second kill -> cover %d ticks (%.2f s), ambush tick %d, prestaged %d", r.coverGT - r.kill2GT, (r.coverGT - r.kill2GT) / 60.0f, r.coverT, r.prestaged);
            if (r.alecGun != FACEND_GUN_KF7) issue("finp2: Alec holds %s in cover, want the KF7 Soviet", facend_gun_name(r.alecGun));
            if (r.g2Num >= 0 && r.pickCollected < 1) issue("finp2: guard 2's KF7 was not collected (a second gun stays on the floor)");
            if (!portArkFacendDoorLocked()) issue("finp2: the decoder door is not locked at the end");
            if (K.p2Leg == 0 && !shotBusy()) shot("finp2_alec_cover");
            K.sub = 13; K.t = 0; return;
        }
        if (K.t > 25 * TPS) { issue("finp2: Alec not in cover 25 s after the guards were down (stage %s, %.1f off)", facend_p2_stage_name(r.stage), r.coverDist); K.sub = 13; K.t = 0; }
        return;
    case 13:
        if (K.t < 40 || shotBusy()) return;
        if (facend_state_text(st, (s32)sizeof st)) lg("%s", st);
        if (K.finp3) { K.sub = 20; K.t = 0; K.p3T = 0; K.p3Shot = 0; K.p3Fire = 0; K.p3HoleMax = 0; memset(K.p3Hole, 0, sizeof K.p3Hole); if (K.p2Leg != 1) K.p3WhatIf = 0; lg("finp3: leg %d: package 3", K.p2Leg + 1); return; }
        if (K.p2Leg >= 1) { finish("finp2 ok"); return; }
        lg("finp2: leg 1 done (machine %s, roles %d), abort to the title", facend_phase_name(facend_phase()), facend_roles_held());
        set_missionstate(0); musAbortCheck();
        bossRunTitleStage();
        mission_failed_or_aborted = TRUE;
        memset(K.p2Mark, 0, sizeof K.p2Mark); K.p2Shots = 0; K.p2DecApp = 0; K.p2TalkDone = 0;
        K.p2Leg++; K.rstLeg++; K.rstCalls = 0;
        next(P_RSTWAIT);
        return;
    case 20: case 21: case 22: case 23: case 24:
        finp3Cases(&r);
        return;
    case 30: case 31: case 32: case 33: case 34:
    case 40: case 41: case 42: case 43: case 44:
        finp4Cases();
        return;
    }
}

void portArkCheckTick(void)
{
    s32 st, L, done[4] = { 0 };
    if (!K.enabled || K.phase == P_OFF || K.phase == P_DONE) return;
    if (K.demoFirst && (!K.demoDone || get_is_ramrom_flag())) return;   /* v0.3.1.2: the attract demo is not checked */
    K.tPrev = K.t;
    if (g_ClockTimer > 0) { K.t += g_ClockTimer; K.total += g_ClockTimer; }
    shotPoll();
    /* Film only the jump and the shaft drop. Laser/hatch named shots must own the
     * capture slot; a 10 fps film queue kept shotBusy() true and blocked the push. */
    if ((K.film && K.phase == P_FALL) || K.phase == P_DROP || (K.lookV < 0 && K.phase == P_HOLE && K.sub == 1)) {   /* v0.2.8: the drop is always filmed (every 4 ticks) */
        s32 f = K.film; K.film = 1; filmTick(K.phase == P_DROP || K.phase == P_HOLE ? (K.lookV < 0 ? 2 : 4) : 6); K.film = f; }
    if (K.wdSoft) { issue("watchdog: timed out in phase %d", K.phase); finish("timeout"); return; }
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop || !g_CurrentPlayer->prop->stan) return;
    if (mineHarness()) return;
    if ((K.arkai || K.arkaim2) && !K.esLetDie && !g_CurrentPlayer->bonddead && g_CurrentPlayer->bondhealth < 1.0f) {   /* AI checks: the harness Bond does not fight back - health topped up (the 007 guards do hit him now at point blank, t962u) */
        static s32 nlow; if (g_CurrentPlayer->bondhealth < 0.5f && nlow++ < 5) lg("arkai: Bond's health %.2f topped up", g_CurrentPlayer->bondhealth);
        g_CurrentPlayer->bondhealth = 1.0f;
    }
    if (g_CurrentPlayer->bonddead && !K.esLetDie) { issue("Bond died (phase %d)", K.phase); finish("bond dead"); return; }
    musMon();   /* 5.2 music-transition monitor */
    st = portArkRtState(&L, done);
    {   static s32 lastN = -1, lastT;   /* GM-27 M3: the arkai_m3 probe teleports Bond up to 12 times a frame - the drawn list of such a frame is not the camera room's (no route check for 12 ticks after a harness placement there) */
        if (s_placeN != lastN) { lastN = s_placeN; lastT = K.total; }
        if (!(K.arkaim3 && K.total - lastT < 12))
    if (portArkLive() && K.phase != P_WAIT && K.total % 6 < (g_ClockTimer > 0 ? g_ClockTimer : 1) && !getenv("GE_ARK_STOCKVIEW") && !getenv("GE_ARK_SHAFTSHOTS")) isoCheck("route", 0);
    }
    if (K.full) {   /* v0.3: log every objective status change (phase, tick, Bond) and the plane's state */
        extern OBJECTIVESTATUS get_status_of_objective(s32 objectiveNum);
        static s32 ost[16] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 }; static s32 pst = -1;
        s32 n = objectiveGetCount(); f32 p[3]; bondAuth(p);
        for (s32 i = 0; i < n && i < 16; i++) { s32 s2 = (s32)get_status_of_objective(i);
            if (ost[i] >= 0 && s2 != ost[i]) lg("objective %d: %d -> %d (phase %d, t %d, Bond %.0f %.0f %.0f room %d)", i, ost[i], s2, K.phase, K.total, p[0], p[1], p[2], bondRoom());
            ost[i] = s2; }
        { ObjectRecord *pl = objFindByTagId(ARKS3_PLANE_TAG); s32 s3 = !pl ? 9 : !pl->prop ? 8 : (s32)(pl->state & PROPSTATE_DESTROYED ? 1 : 0);
          if (s3 != pst) { lg("plane (tag %d): state %d (9 no obj, 8 no prop, 1 destroyed, 0 ok) damage %d/%d phase %d t %d Bond %.0f %.0f %.0f room %d", ARKS3_PLANE_TAG, s3, pl ? (s32)pl->damage : -1, pl ? (s32)pl->maxdamage : -1, K.phase, K.total, p[0], p[1], p[2], bondRoom()); if (s3 == 1) guardCensus("plane destroyed"); pst = s3; } }
    }
    switch (K.phase) {
    case P_WAIT:
        /* v0.3.1 GE_ARK_SKIPINTRO=1: pulse B during the intro camera (the stock skip), then the usual 90 FP ticks */
        if (getenv("GE_ARK_SKIPINTRO") && g_CameraMode == CAMERAMODE_INTRO) {
            extern s32 g_PortTrainUse; g_PortTrainUse = (K.t >= 30 && (K.t / 6) % 2 == 0);
            if (!K.skipLogged) { K.skipLogged = 1; lg("skip intro: B pulses during the intro camera"); }
            K.t2 = K.t; return;
        }
        if (getenv("GE_ARK_SKIPINTRO") && K.skipLogged) { extern s32 g_PortTrainUse; g_PortTrainUse = 0; if (g_CameraMode != CAMERAMODE_FP) K.t = 0; }
        if (g_CameraMode != CAMERAMODE_FP || K.t < 90) return;
        if (K.facend) { g_PlayerInvincible = 1; lg("facend spec: seal, gallery wave, glass at 15 s (007)"); next(P_FACEND); return; }
        if (K.finReal) { g_PlayerInvincible = 0; lg("finreal: start"); next(P_FINREAL); return; }
        if (K.finauto) { g_PlayerInvincible = 0; K.faLastPh = -1; lg("finauto: start"); next(P_FINAUTO); return; }
        if (K.fin59) { g_PlayerInvincible = 0; lg("fin59: leg %d start", K.f59Leg + 1); next(P_FIN59); return; }
        if (K.arkai) { g_PlayerInvincible = 1; lg("arkai: start"); next(P_ARKAI); return; }
        if (K.fincart) { g_PlayerInvincible = 1; lg("fincart: start"); next(P_FINCART); return; }
        if (K.finlaser) { g_PlayerInvincible = 1; lg("finlaser: start"); next(P_FINLASER); return; }
        if (K.finbelt) { g_PlayerInvincible = 1; lg("finbelt: start"); next(P_FINBELT); return; }
        if (K.finp1) { g_PlayerInvincible = 0; lg("finp1: leg %d start", K.p1Leg + 1); next(P_FINP1); return; }
        if (K.finp2) { g_PlayerInvincible = 0; lg("finp2: leg %d start", K.p2Leg + 1); next(P_FINP2); return; }
        if (getenv("GE_ARK_STOCKVIEW") || getenv("GE_ARK_V02VIEW")) { g_PlayerInvincible = 1; lg("stock view mode: %s", getenv("GE_ARK_STOCKVIEW"));
            { f32 b[3], s = SC(); extern f32 level_scale; bondAuth(b); lg("stock: Bond feet %.1f %.1f %.1f room %d, SC %.4f level_scale %.4f, pad 100 at %.1f %.1f %.1f", b[0], b[1], b[2], bondRoom(), s, level_scale,
                g_CurrentSetup.pads[100].pos.x / s, g_CurrentSetup.pads[100].pos.y / s, g_CurrentSetup.pads[100].pos.z / s); } next(P_SV); return; }
        if (!portArkLive()) { issue("Arkhangelsk not live (stock Dam loaded)"); finish("not live"); return; }
        if (K.wsw) { next(P_WSWITCH); return; }
        if (K.gunShow) { next(P_GUNSHOW); return; }
        if (K.rstN > 0) { rstLegStart(); next(P_RST); return; }
        if (portArkFull()) fullStart(); else   /* v0.3 full setup; the walkthrough checks below */
        { s32 n = 0; for (PropDefHeaderRecord *h = g_CurrentSetup.propDefs; h && h->type != PROPDEF_END && n < 5000; h = (PropDefHeaderRecord *)((u32 *)h + sizepropdef(h))) if (h->type == PROPDEF_GUARD) n++;
          lg("start: %d guard records in the setup (want 0), piton gun %d, watch laser %d", n, bondinvItemAvailable(ITEM_PITONGUN), bondinvItemAvailable(ITEM_WATCHLASER)); if (n) issue("%d guards in the walkthrough setup", n);
          if (!bondinvItemAvailable(ITEM_PITONGUN)) issue("no Piton Gun at the start");   /* v0.2.11: the Piton Gun replaces the watch laser */
          if (bondinvItemAvailable(ITEM_WATCHLASER)) issue("watch laser in the start inventory (v0.2.11: Piton Gun only)"); }
        if (getenv("GE_ARK_LASERONLY")) { placeAt(ARK_PLAT_X, ARK_PT + 20, ARK_PLAT_Z - 40, NULL); lg("laser-only test"); next(P_LASER); return; }
        if (getenv("GE_ARK_SHAFTSHOTS")) { g_PlayerInvincible = 1; lg("shaft option shots"); next(P_SOPT); return; }
        if (getenv("GE_ARK_DEPTHSHOTS")) {
            g_PlayerInvincible = 1;
            if (!placeAt(0.0f, ARK_PT + 20.0f, ARK_PLAT_Z + 22.0f, NULL))
                placeAt(ARK_LAND_X, ARK_PT + 20.0f, ARK_LAND_Z, NULL);
            lg("depth-shot mode: start on the ledge, hatch + drop frames only");
            next(P_HATCH); return;
        }
        if (K.stills) { g_PlayerInvincible = 1; if (K.approach) lg("approach stills: ledge -> hole, looking down the shaft"); lg("shaft stills: jump onto the ledge, then drop poses x angles, plate-edge sweep, vent (magenta gap probe)"); next(P_BSPAWN); return; }
        if (K.conTest) { g_PlayerInvincible = 1; lg("console test: ark_bungee / ark_gashall by scripted console input"); next(P_CON); return; }
        if (K.point3) { lg("point 3: rock %s", portArkNoTrim() ? "UNTRIMMED (GE_ARK_NOTRIM)" : "trimmed + cap"); next(P_P3); return; }
        if (K.audit) { lg("shaft audit: start at the bungee walkway, film + 360 stills"); next(P_BSPAWN); return; }
        if (K.spawnTest) { lg("bungee spawn test: already at the crest walkway"); next(P_BSPAWN); return; }
        if (K.sceneFail) { g_PlayerInvincible = 1; lg("film scene fail-state test: start in the gas hall"); next(P_SCENEFAIL); return; }
        if (K.sceneTest) { g_PlayerInvincible = 1; lg("film scene test: start in the gas hall"); next(P_SCENE); return; }
        if (portArkFull() && getenv("GE_ARK_ALEC")) { g_PlayerInvincible = 0;   /* NOT invincible: the stock AI skips the Ourumov / soldier spawn while Bond is (if_bond_damage_and_pickups_disabled); health is refilled per tick instead */
            lg("alec test: Bond beside Alec (006) in the Facility, talk -> alarm -> fight -> capture, boost %s", getenv("GE_ARK_ALECSTOCK") ? "OFF (stock)" : "ON"); next(P_ALEC); return; }
        if (portArkFull() && getenv("GE_ARK_GUARDSHOTS")) { g_PlayerInvincible = 1; lg("guard shots: 2 stock guards per section, Bond put in front of each"); next(P_GSHOT); return; }
        stopCheck("Dam start", 1); shot("dam_start"); next(P_DAM); return;
    case P_FACEND:
        facendSpec();
        return;
    case P_FINREAL:
        finRealSpec();
        return;
    case P_FINP1: finp1Spec(); return;
    case P_FINAUTO: finautoSpec(); return;
    case P_FINP2: finp2Spec(); return;
    case P_FINBELT: finbeltSpec(); return;
    case P_FINCART: fincartSpec(); return;
    case P_FINLASER: finlaserSpec(); return;
    case P_ARKAI: if (K.arkaim4) arkaiM4Spec(); else if (K.arkaim3) arkaiM3Spec(); else if (K.arkaim2) arkaiM2Spec(); else arkaiSpec(); return;
    case P_FIN59:
        fin59Spec();
        return;
    case P_GUNSHOW:
        gunShowTick();
        return;
    case P_ALEC:
        alecTick();
        return;
    case P_WSWITCH:
        wswTick();
        return;
    case P_RST:
        if (rstTick()) next(P_RSTWAIT);
        return;
    case P_RSTWAIT:
        return;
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
        if (st == 1) { lg("jump started after %d ticks of walking", K.walkT); next(P_FALL); return; }
        if (walk(x, z, 3.0f, 12 * TPS) < 0 || K.sub == 2) { if (K.sub == 1) { issue("crest: Bond did not walk into room 64 within 12 s (room %d): placed on pad 330", bondRoom()); placeAt(x, y + 40, z, NULL); K.sub = 2; } }
        if (K.t > 20 * TPS) { issue("jump did not start"); finish("jump"); }
        return; }
    case P_FALL:
        if (st == 1 && !shotBusy() && getenv("GE_ARK_JUMPSEQ")) {
            static const s32 kJumpAtFull[] = { 40, 100, 160, 220, 280, 340, 400, 450, 500, 540 };
            for (s32 i = 0; i < 10; i++) {
                if (K.t >= kJumpAtFull[i] && !(K.midShot & (1 << i))) {
                    char nm[24];
                    g_CurrentPlayer->vv_verta = (i == 0) ? -35.0f : (i >= 9 ? -5.0f : -20.0f);
                    sprintf(nm, "jump_%02d", i + 1); shot(nm); K.midShot |= (1 << i); break;
                }
            }
        }
        if (st == 1) { if (K.t > 15 * TPS) { issue("jump: still falling after 15 s"); finish("jump"); } return; }
        if (!done[1]) { issue("jump: fall ended without landing"); finish("jump"); return; }
        if (K.sub == 0) {
            f32 hp = g_CurrentPlayer->bondhealth;
            stopCheck("jump landing (stock ledge)", 1);
            if (bondRoom() != ARK_LEDGE_ROOM) issue("jump: landed in room %d, expected the stock ledge (Dam room %d)", bondRoom(), ARK_LEDGE_ROOM);
            { f32 s = SC(), lx = g_CurrentPlayer->prop->pos.x / s, lz = g_CurrentPlayer->prop->pos.z / s;
              if (fabsf(lx - ARK_LAND_X) > 2.0f || fabsf(lz - ARK_LAND_Z) > 2.0f) issue("jump: landed at %.1f %.1f, expected pad 366 (%.1f %.1f)", lx, lz, ARK_LAND_X, ARK_LAND_Z);
            }
            if (fabsf(g_CurrentPlayer->field_70 / SC() - ARK_PT) > 3.0f) issue("jump: feet %.1f, ledge top %.1f", g_CurrentPlayer->field_70 / SC(), ARK_PT);
            if (hp < 0.999f) issue("jump: Bond took damage on landing (health %.3f)", hp);
            lg("jump: landed, health %.3f", hp);
            g_CurrentPlayer->vv_verta = -10; K.sub = 1; K.t = 0; return;
        }
        if (K.sub == 1 && K.t > 20 && !shotBusy()) { shot("jump_landing"); K.sub = 2; return; }
        if (K.sub == 2 && !shotBusy()) {
            if (K.stills) { next(P_STILLS); return; }
            if (K.flick) { g_PlayerInvincible = 1; next(P_FLICK); return; }
            if (K.spawnTest && !K.audit) { finish("bungee spawn test complete"); return; }
            if (!placeAt(ARK_LAND_X, ARK_PT + 20.0f, ARK_LAND_Z, NULL))
                placeAt(ARK_LAND_X, ARK_PT + 20.0f, ARK_LAND_Z - 5.0f, NULL);
            g_CurrentPlayer->vv_verta = -10.0f;
            g_CurrentPlayer->vv_theta = 0.0f;
            face(ARK_PLAT_X, ARK_PT, ARK_PLAT_Z);
            next(P_LASER);
        }
        return;
    case P_LASER: {
        if (K.sub == 0) {
            if (K.t < 30) return;
            face(ARK_PLAT_X, ARK_PT, ARK_PLAT_Z);
            {   /* v0.2.9: bolted = flush: the plate top coplanar with the ledge moss */
                f32 lo, hi, px, py, pz; s32 seated = portArkHatchExtentY(&lo, &hi); portArkHatchSlideState(&px, &py, &pz, NULL);
                lg("plate: bolted top %.3f bottom %.3f (ledge %.1f), centre %.2f %.2f, seated %d", py + hi, py + lo, ARK_PT, px, pz, seated);
                if (!seated || fabsf(py + hi - ARK_PT) > 0.05f) issue("plate: bolted top %.3f, expected %.1f (flush with the moss)", py + hi, ARK_PT);
            }
            shot("plate_bolted"); K.sub = K.plateWalk ? 30 : 20; K.bolt = 0; K.t = 0; K.pwLeg = 0; return;
        }
        if (shotBusy()) return;
        if (K.sub == 30) {   /* v0.3.1 GE_ARK_PLATEWALK: walk over the bolted plate (N->S, W->E, diagonal) like a player: no snag, no bump */
            static const f32 L[3][4] = { { 0, 22, 0, -22 }, { -22, 0, 22, 0 }, { -17, 17, 17, -17 } };
            f32 p[3], ax, az, bx, bz, dx, dz, n, dev; s32 w;
            if (K.pwLeg >= 3) { lg("plate walk: done"); finish("plate walk complete"); return; }
            ax = ARK_PLAT_X + L[K.pwLeg][0]; az = ARK_PLAT_Z + L[K.pwLeg][1]; bx = ARK_PLAT_X + L[K.pwLeg][2]; bz = ARK_PLAT_Z + L[K.pwLeg][3];
            if (K.t < 6) { placeAt(ax, ARK_PT + 20.0f, az, NULL); K.walkT = 0; K.pwYmin = 1e9f; K.pwYmax = -1e9f; K.pwDev = 0; return; }
            if (K.t < 40) { face(bx, ARK_PT + 5.0f, bz); return; }
            bondAuth(p);
            {   f32 fy = p[1];   /* ground under Bond (field_70) */
                if (fabsf(p[0] - ARK_PLAT_X) < 11.0f && fabsf(p[2] - ARK_PLAT_Z) < 11.0f) { if (fy < K.pwYmin) K.pwYmin = fy; if (fy > K.pwYmax) K.pwYmax = fy; } }
            dx = bx - ax; dz = bz - az; n = sqrtf(dx * dx + dz * dz);
            dev = fabsf((p[0] - ax) * dz - (p[2] - az) * dx) / n; if (dev > K.pwDev) K.pwDev = dev;
            w = walk(bx, bz, 2.0f, 6 * TPS);
            if (w == 0) return;
            lg("plate walk %d: %s after %d ticks at %.2f %.2f, feet over the plate y %.3f .. %.3f (ledge %.1f), max side deviation %.2f",
               K.pwLeg, w > 0 ? "arrived" : "TIMED OUT", K.walkT, p[0], p[2], K.pwYmin, K.pwYmax, ARK_PT, K.pwDev);
            if (w < 0) issue("plate walk %d: Bond did not get across the bolted plate", K.pwLeg);
            if (K.pwYmax > -1e8f && (K.pwYmax - K.pwYmin > 0.6f)) issue("plate walk %d: feet bob %.2f over the plate", K.pwLeg, K.pwYmax - K.pwYmin);
            if (K.pwDev > 1.5f) issue("plate walk %d: pushed %.2f off the line", K.pwLeg, K.pwDev);
            K.pwLeg++; K.t = 0; return;
        }
        if (K.sub == 20) {   /* v0.2.8 negative test: use/B on the still-bolted plate must do nothing */
            extern s32 g_PortTrainUse; extern s32 portArkHatchSlideState(f32 *x, f32 *y, f32 *z, s32 *ticks);
            if (K.t < 6) { placeAt(ARK_PLAT_X, ARK_PT + 20.0f, ARK_PLAT_Z + 25.0f, NULL); face(ARK_PLAT_X, ARK_PT, ARK_PLAT_Z); }
            g_PortTrainUse = pressWin(10);
            if (K.t < 40) return;
            g_PortTrainUse = 0;
            if (portArkHatchSlideState(NULL, NULL, NULL, NULL) != 0) issue("plate: use/B moved the plate although no bolt was cut");
            else lg("plate: use/B with 20 bolts in place -> plate stays (as it must)");
            K.sub = 1; K.t = 0; return;
        }
        if (K.sub == 1) {   /* v0.2.11: Bond's loadout has the Piton Gun (36), not the watch laser (23); GE_ARK_LASERGUN=23 gives
                             * the watch laser like the All Weapons cheat would and cuts the bolts with it */
            s32 want = getenv("GE_ARK_LASERGUN") ? atoi(getenv("GE_ARK_LASERGUN")) : ITEM_PITONGUN;
            s32 has23 = bondinvHasInvItem(ITEM_WATCHLASER), has36 = bondinvHasInvItem(ITEM_PITONGUN);
            lg("loadout: piton gun %d (charge %d), watch laser %d (charge %d)", has36, check_cur_player_ammo_amount_in_inventory(AMMO_PITON), has23, check_cur_player_ammo_amount_in_inventory(AMMO_WATCH_LASER));
            if (has23) issue("loadout: the watch laser is in Bond's normal Arkhangelsk inventory");
            if (!has36 || check_cur_player_ammo_amount_in_inventory(AMMO_PITON) < 1000) issue("loadout: no Piton Gun with a full charge");
            if (want == ITEM_WATCHLASER && !has23) { bondinvAddInvItem(ITEM_WATCHLASER); give_cur_player_ammo(AMMO_WATCH_LASER, 1000); lg("loadout: watch laser given for the test (as with the All Weapons cheat)"); }
            else if (want != ITEM_PITONGUN && !bondinvHasInvItem(want)) { bondinvAddInvItem(want); set_max_ammo_for_cur_player(); lg("loadout: item %d given for the negative test (must not cut a bolt)", want); }
            currentPlayerEquipWeaponWrapper(GUNRIGHT, want); K.sub = 2; K.t = 0; lg("laser: %d bolts on the hatch, cutting with item %d", boltCount(), want); return; }
        if (K.bolt >= boltCount()) { g_PortTrainFire = 0; lg("laser: %d of %d bolts cut", K.nBolts, boltCount()); next(P_HATCH); return; }
        {
            ObjectRecord *o = (ObjectRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 1 + 2 * K.bolt);
            s32 t0 = K.t - g_ClockTimer;
            if (!o || o->type != PROPDEF_PROP) { issue("laser: bolt %d record missing", K.bolt); K.bolt++; return; }
            if (!o->prop || !objIsHealthy(o)) { s32 w = getCurrentPlayerWeaponId(GUNRIGHT);
                if (w != ITEM_WATCHLASER && w != ITEM_PITONGUN) { K.gunHit = 1; K.gunTried = 1; issue("gun: bolt %d cut with item %d (only the Piton Gun / watch laser may)", K.bolt, w); }
                lg("laser: bolt %d cut after %d ticks (spot %d, weapon %d)", K.bolt, K.t, K.lspot, w); K.aimLogged = 0; K.lspot = 0; K.nBolts++; K.bolt++; K.t = 0; K.sub = 2; g_PortTrainFire = 0; return; }
            if (K.sub == 2) {   /* stand beside the bolt, outside the plate, like a player would */
                f32 s = SC(), bx = o->prop->pos.x / s, bz = o->prop->pos.z / s, dx = bx - ARK_PLAT_X, dz = bz - ARK_PLAT_Z, n = sqrtf(dx * dx + dz * dz);
                if (n < 1) { dx = 0; dz = -1; n = 1; }
                /* across the plate: the bolts sit 3 below the platform top just inside the hole's edge, so from their
                 * own side the lip hides them - stand on the far side, just off the hole, like a player looking over it */
                {   /* spot 0/1: across at two distances, 2/3: the two sides at right angles */
                    static const f32 kSp[4][2] = { { -1, 6 }, { -1, 14 }, { 0, 8 }, { 0, -8 } };
                    f32 ux = kSp[K.lspot][0] ? -dx / n : -dz / n, uz = kSp[K.lspot][0] ? -dz / n : dx / n, d = kSp[K.lspot][1];
                    if (!kSp[K.lspot][0] && d < 0) { ux = -ux; uz = -uz; d = -d; }
                    placeAt(ARK_PLAT_X + ux * (ARK_HOLE_X + d), ARK_PT + 20, ARK_PLAT_Z + uz * (ARK_HOLE_Z + d), NULL);
                }
                K.sub = 3; K.t = 0; return;
            }
            {   /* if the soft-jump left collision state that NaN's xz, re-seat Bond on the spot before aiming */
                f32 s = SC(), px = g_CurrentPlayer->prop->pos.x / s, pz = g_CurrentPlayer->prop->pos.z / s;
                if (!(px == px) || !(pz == pz)) {
                    static const f32 kSp[4][2] = { { -1, 6 }, { -1, 14 }, { 0, 8 }, { 0, -8 } };
                    f32 bx = o->prop->pos.x / s, bz = o->prop->pos.z / s, dx = bx - ARK_PLAT_X, dz = bz - ARK_PLAT_Z, n = sqrtf(dx * dx + dz * dz);
                    if (n < 1) { dx = 0; dz = -1; n = 1; }
                    f32 ux = kSp[K.lspot][0] ? -dx / n : -dz / n, uz = kSp[K.lspot][0] ? -dz / n : dx / n, d = kSp[K.lspot][1];
                    if (!kSp[K.lspot][0] && d < 0) { ux = -ux; uz = -uz; d = -d; }
                    if ((K.t % 30) < g_ClockTimer) lg("laser: Bond xz NaN at bolt %d t=%d - re-seat", K.bolt, K.t);
                    placeAt(ARK_PLAT_X + ux * (ARK_HOLE_X + d), ARK_PT + 20, ARK_PLAT_Z + uz * (ARK_HOLE_Z + d), NULL);
                    g_CurrentPlayer->bondshotspeed.f[0] = g_CurrentPlayer->bondshotspeed.f[1] = g_CurrentPlayer->bondshotspeed.f[2] = 0.0f;
                    g_CurrentPlayer->speedforwards = g_CurrentPlayer->speedsideways = 0.0f;
                    g_ForceBondMoveOffset.f[0] = g_ForceBondMoveOffset.f[1] = g_ForceBondMoveOffset.f[2] = 0.0f;
                }
            }
            {   /* aim at the drawn bolt once a shot has seen it (its prop pos is the bound pad; the model root
                 * carries the offset), before that at the prop pos */
                f32 s = SC(), w[3], up = getenv("GE_ARK_AIMUP") ? (f32)atof(getenv("GE_ARK_AIMUP")) : 0.3f;
                if (drawnAt(o, w)) { if (!K.aimLogged) { K.aimLogged = 1; lg("laser: bolt %d drawn at %.1f %.1f %.1f (prop pos %.1f %.1f %.1f)", K.bolt, w[0], w[1], w[2], o->prop->pos.x / s, o->prop->pos.y / s, o->prop->pos.z / s); } face(w[0], w[1] + up, w[2]); }
                else face(o->prop->pos.x / s, o->prop->pos.y / s, o->prop->pos.z / s); }
            { s32 want = getenv("GE_ARK_LASERGUN") ? atoi(getenv("GE_ARK_LASERGUN")) : ITEM_PITONGUN;
              /* v0.2.8: the last bolt first with the PP7 - v0.2.11: negative test, the PP7 must NOT cut it (lasers only) */
              s32 gun = bondinvItemAvailable(ITEM_WPPKSIL) ? ITEM_WPPKSIL : bondinvItemAvailable(ITEM_WPPK) ? ITEM_WPPK : 0;
              if (K.bolt == boltCount() - 1 && gun && !K.gunTried) {
                  if (K.t > 4 * TPS) { K.gunTried = 1; lg("gun: bolt %d not cut by the PP7 (item %d) in 4 s, damage %.2f (as it must) - laser instead", K.bolt, gun, o->damage); K.t = 0; }
                  else want = gun;
              }
              if (getCurrentPlayerWeaponId(GUNRIGHT) != want && K.t % 60 < g_ClockTimer) currentPlayerEquipWeaponWrapper(GUNRIGHT, want); }
            g_PortTrainFire = K.t > 20 && (K.t / 6) % 2 == 0;
            if (K.bolt == 0 && t0 < 2 * TPS && K.t >= 2 * TPS && !shotBusy()) shot("laser_fire");
            if ((K.bolt == 0 || K.bolt == 7 || K.bolt == 12) && t0 < 30 && K.t >= 30 && !shotBusy() && getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_WPPK && getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_WPPKSIL) {
                char nm[32]; snprintf(nm, sizeof nm, "laser_beam_bolt%02d", K.bolt); shot(nm); }   /* v0.3.1: the beam from the upper barrel */
            if (t0 < 3 * TPS && K.t >= 3 * TPS) {
                DoorRecord *h = (DoorRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD); f32 s = SC(), p[3]; bondAuth(p);
                f32 dx = o->prop->pos.x / s - p[0], dy = o->prop->pos.y / s - (g_CurrentPlayer->prop->pos.y / s), dz = o->prop->pos.z / s - p[2];
                f32 edist = sqrtf(dx * dx + dy * dy + dz * dz);
                lg("laser: bolt %d diag: weapon %d (laser %d), bolt at %.1f %.1f %.1f (room %d), eye dist %.1f auth (eye %.1f above feet), bolt damage %.2f/%.2f flags %08x, hatch damage %.2f/%.2f, hatch y %.1f",
                   K.bolt, getCurrentPlayerWeaponId(GUNRIGHT), ITEM_WATCHLASER, o->prop->pos.x / s, o->prop->pos.y / s, o->prop->pos.z / s, o->prop->rooms[0], edist, (g_CurrentPlayer->prop->pos.y - g_CurrentPlayer->field_70) / s,
                   o->damage, o->maxdamage, o->flags, h ? h->damage : -1.0f, h ? h->maxdamage : -1.0f, h && h->prop ? h->prop->pos.y / s : 0.0f);
                if (!(edist == edist)) lg("laser: NaN eye dist - Bond auth %.3f %.3f %.3f prop %.3f %.3f %.3f theta %.3f verta %.3f",
                    p[0], p[1], p[2], g_CurrentPlayer->prop->pos.x / s, g_CurrentPlayer->prop->pos.y / s, g_CurrentPlayer->prop->pos.z / s,
                    g_CurrentPlayer->vv_theta, g_CurrentPlayer->vv_verta);
                lg("laser: object hits so far: hatch %d, bolts %d (penetrating %d), other %d; bolt state %08x flags2 %08x", s_hitHatch, s_hitBolt, s_hitBoltPen, s_hitOther, o->state, o->flags2);
            }
            if (K.t > 3 * TPS && o->damage <= 0.0f && K.lspot < 3 && !(K.bolt == boltCount() - 1 && !K.gunTried && K.t < 4 * TPS)) {   /* no hit from here: next spot */
                K.lspot++; g_PortTrainFire = 0; K.sub = 2; lg("laser: bolt %d not hit from spot %d - trying spot %d", K.bolt, K.lspot - 1, K.lspot); return; }
            if (K.t > 8 * TPS) {   /* v0.2.8: strict - no skip, no fallback */
                issue("laser: bolt %d not cut within 8 s (4 spots)", K.bolt);
                K.laserFail = 1; g_PortTrainFire = 0; K.bolt++; K.lspot = 0; K.sub = 2; K.t = 0; }
        }
        return; }
    case P_HATCH: {
        /* v0.2.8: real input - Bond stands north of the plate on the moss, looks at it and presses use/B
         * (g_PortTrainUse -> B_BUTTON in input_pc.c); the runtime decides reach / angle / bolts. */
        extern s32 g_PortTrainUse;
        extern s32 portArkHatchSlideState(f32 *x, f32 *y, f32 *z, s32 *ticks);
        f32 hx = 0, hy = 0, hz = 0; s32 ht = 0, hs = portArkHatchSlideState(&hx, &hy, &hz, &ht);
        if (K.sub == 0) {
            if (shotBusy()) return;
            if (K.t < 6) { if (!placeAt(ARK_PLAT_X, ARK_PT + 20.0f, ARK_PLAT_Z + 25.0f, NULL)) placeAt(ARK_LAND_X, ARK_PT + 20.0f, ARK_LAND_Z, NULL); }
            face(ARK_PLAT_X, ARK_PT, ARK_PLAT_Z);
            g_CurrentPlayer->speedverta = 0.0f;
            if (K.t < 45) return;
            lg("plate: before push: %d of %d bolts cut, plate %.2f %.2f %.2f state %d", boltsCutNow(), boltCount(), hx, hy, hz, hs);
            if (boltsCutNow() < boltCount()) issue("plate: only %d of %d bolts cut before the push", boltsCutNow(), boltCount());
            shot("plate_cut_before"); K.sub = 1; K.t = 0; K.press = 0; return;
        }
        if (K.sub == 1) {
            if (shotBusy()) return;
            face(ARK_PLAT_X, ARK_PT, ARK_PLAT_Z);
            g_PortTrainUse = pressWin(4);   /* one B press */
            if (hs >= 1) { g_PortTrainUse = 0; lg("plate: use/B press %d -> slide started (t %d)", K.press + 1, ht); K.sub = 2; K.t = 0; K.slideShots = 0; return; }
            if (K.t > 40) {
                g_PortTrainUse = 0;
                if (++K.press >= 3) { issue("plate: 3 use/B presses did not move the plate (state %d)", hs); finish("hatch"); return; }
                K.t = 0;
            }
            return;
        }
        if (K.sub == 2) {
            g_PortTrainUse = 0;
            if (hs == 1 && K.slideShots == 0 && ht >= 30 && !shotBusy()) { lg("plate: slide frame at t %d pos %.2f %.2f %.2f", ht, hx, hy, hz); shot("plate_slide_a"); K.slideShots = 1; }
            if (hs == 1 && K.slideShots == 1 && ht >= 66 && !shotBusy()) { lg("plate: slide frame at t %d pos %.2f %.2f %.2f", ht, hx, hy, hz); shot("plate_slide_b"); K.slideShots = 2; }
            if (hs == 2 && !shotBusy() && K.t > 20) {
                f32 off = sqrtf((hx - ARK_PLAT_X) * (hx - ARK_PLAT_X) + (hz - ARK_PLAT_Z) * (hz - ARK_PLAT_Z));
                lg("plate: at rest %.2f %.2f %.2f (%.1f off the hole centre, %d slide frames)", hx, hy, hz, off, K.slideShots);
                if (off < 26.0f) issue("plate: rests only %.1f from the hole centre (needs >= 26 to clear the hole)", off);
                { f32 lo, hi; portArkHatchExtentY(&lo, &hi);   /* v0.2.9: lying ON the moss: bottom = PT */
                  lg("plate: at rest bottom %.3f top %.3f (ledge %.1f)", hy + lo, hy + hi, ARK_PT);
                  if (fabsf(hy + lo - ARK_PT) > 0.05f) issue("plate: rest bottom %.3f, expected %.1f (lying flat on the moss)", hy + lo, ARK_PT); }
                if (!portArkHatchIsOpen()) issue("plate: at rest but the hole is not open");
                shot("plate_open_after"); K.sub = 3; K.t = 0; return;
            }
            if (K.t > 4 * TPS) { issue("plate: slide did not finish within 4 s (state %d, t %d)", hs, ht); finish("hatch"); }
            return;
        }
        if (K.sub == 3 && !shotBusy()) next(K.audit ? P_AUDIT : P_HOLE);
        return; }
    case P_HOLE:
        if (shotBusy() && !(K.lookV < 0 && K.sub == 1)) return;   /* v0.2.12b: the look film must not stop the walk */
        if (K.sub == 0) {
            /* north lip of the open hole (the plate was pushed south), looking down the Facility shaft */
            if (!placeAt(ARK_PLAT_X, ARK_PT + 20.0f, ARK_PLAT_Z + ARK_HOLE_Z + 3.0f, NULL))
                placeAt(ARK_LAND_X, ARK_PT + 20.0f, ARK_LAND_Z, NULL);
            face(ARK_PLAT_X, ARK_VENT_FLOOR, ARK_PLAT_Z);
            g_CurrentPlayer->speedverta = 0.0f;
            g_CurrentPlayer->vv_verta = K.smooth ? -35.0f : -72.0f;   /* v0.2.12 smooth: one constant look, as a player walks in */
            if (K.lookV < 0) g_CurrentPlayer->vv_verta = K.lookV;
            if (K.t < 50) return;
            {
                extern s32 portArkHatchIsOpen(void);
                extern s32 portArkHatchPos(f32 *x, f32 *y, f32 *z);
                extern s32 portArkHatchSlideState(f32 *x, f32 *y, f32 *z, s32 *ticks);
                f32 hx = 0, hy = 0, hz = 0; s32 hs = portArkHatchSlideState(&hx, &hy, &hz, NULL); (void)portArkHatchPos;
                if (!portArkHatchIsOpen() || hs != 2 || fabsf(hy - ARK_PT) > 8.0f || (fabsf(hx - ARK_PLAT_X) < 26.0f && fabsf(hz - ARK_PLAT_Z) < 26.0f))
                    issue("hatch: not on the ledge when the drop starts (state %d, pos %.1f %.1f %.1f)", hs, hx, hy, hz);
                else lg("hatch: on the ledge at %.1f %.1f %.1f - the hole is open", hx, hy, hz);
            }
            shot("shaft1_drop"); K.sub = 1; K.t = 0;
            if (K.smooth) { extern void portArkFrameTraceOn(s32 on, const char *tag); K.walkVerta = K.lookV < 0 ? K.lookV : -35.0f; portArkFrameTraceOn(1, "walk onto the hole"); lg("smooth drop: frame trace on, walking in at verta -35"); }
            return;
        }
        if (st == 2) { next(P_DROP); return; }
        if (walk(ARK_PLAT_X, ARK_PLAT_Z, 2.0f, 8 * TPS) < 0 && K.sub == 1) { issue("hole: Bond did not walk onto the hole within 8 s"); placeAt(ARK_PLAT_X, ARK_PT + 20, ARK_PLAT_Z, NULL); K.sub = 2; }
        if (K.t > 14 * TPS) { issue("shaft drop did not start"); finish("drop"); }
        return;
    case P_DROP:
        /* Late in the drop (~50 auth above the vent floor) a -80 look still
         * threads the well and shows the distant floor; earlier mid-height
         * looks at -72/-84 hit a side wall and filled the frame. */
        /* v0.2.8: a player's view during the drop - looking down and ahead (-35), the film runs every 4 ticks */
        if (st == 2) { g_CurrentPlayer->vv_verta = K.lookV < 0 ? K.lookV : -35.0f; g_CurrentPlayer->speedverta = 0.0f; g_CurrentPlayer->speedtheta = 0.0f; K.midShot = 2; }
        if (st == 2) { if (K.t > 10 * TPS) { issue("shaft drop: still falling after 10 s"); finish("drop"); } return; }
        if (!done[2]) { issue("shaft drop: ended without landing"); finish("drop"); return; }
        if (K.sub == 0 && K.smooth) {   /* v0.2.12: keep walking on along the vent duct (no shots), trace the first 4 s */
            extern void portArkFrameTraceOn(s32 on, const char *tag);
            if (K.t < 20) { g_PortGotoActive = 0; return; }   /* the landing dip first, hands off */
            if (!K.cwN) { f32 s = SC(), p[3], best = 0; s32 bd = 0; bondAuth(p);
                /* the duct direction: of 8 headings, the longest run of floor at the vent height */
                for (s32 dI = 0; dI < 8; dI++) {
                    f32 ang = dI * 0.785398f, dx = sinf(ang), dz = cosf(ang), L = 0;
                    f32 why = 0; s32 wr = -1;
                    for (f32 r = 4; r <= 200; r += 4) {
                        coord3d q; f32 fy = 0; StandTile *tt;
                        q.x = (p[0] + dx * r) * s; q.y = (p[1] + 100) * s; q.z = (p[2] + dz * r) * s;
                        tt = stanFindTileBelowPos(&q, NULL, &fy);
                        if (!tt || fabsf(fy / s - p[1]) > 12.0f) { why = tt ? fy / s : -1; wr = tt ? (s32)tt->room : -1; break; }
                        L = r;
                    }
                    lg("smooth drop: heading %d: %.0f of floor (then room %d floor %.1f)", dI, L, wr, why);
                    if (L > best) { best = L; bd = dI; }
                }
                K.tgt[0] = p[0] + sinf(bd * 0.785398f) * best; K.tgt[2] = p[2] + cosf(bd * 0.785398f) * best; K.cwN = 1; K.walkT = 0;
                lg("smooth drop: landed, walking on along the duct towards %.0f %.0f (heading %d, %.0f of floor)", K.tgt[0], K.tgt[2], bd, best); }
            if (K.t < 20 + 4 * TPS) {   /* like a player: the look comes up and turns gradually (no harness snap) */
                f32 p[3], want, dth; bondAuth(p);
                want = b3cYawTo(p, K.tgt);
                dth = want - g_CurrentPlayer->vv_theta; while (dth > 180) dth -= 360; while (dth < -180) dth += 360;
                if (dth > 2.5f * g_ClockTimer) dth = 2.5f * g_ClockTimer;
                if (dth < -2.5f * g_ClockTimer) dth = -2.5f * g_ClockTimer;
                g_CurrentPlayer->vv_theta += dth; if (g_CurrentPlayer->vv_theta < 0) g_CurrentPlayer->vv_theta += 360; if (g_CurrentPlayer->vv_theta >= 360) g_CurrentPlayer->vv_theta -= 360;
                if (g_CurrentPlayer->vv_verta < 0) { g_CurrentPlayer->vv_verta += 1.0f * g_ClockTimer; if (g_CurrentPlayer->vv_verta > 0) g_CurrentPlayer->vv_verta = 0; }
                g_CurrentPlayer->speedtheta = g_CurrentPlayer->speedverta = 0.0f;
                g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = (dth < 10 && dth > -10) ? 70 : 0;
                return; }
            g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
            portArkFrameTraceOn(0, "4 s after the landing"); K.smooth = 0; K.cwN = 0;
            { f32 p[3]; bondAuth(p); lg("smooth drop: trace off, Bond %.1f %.1f %.1f room %d", p[0], p[1], p[2], bondRoom()); }
            stopCheck("vent walk (Facility)", 2);
            finish("smooth drop trace complete"); return;
        }
        if (K.sub == 0) {
            if (K.midShot < 2 || shotBusy() || K.t < 42 + 20) return;
            stopCheck("vent (Facility)", 2);
            if (bondRoom() != ARK_F_BASE + 13) issue("shaft drop: landed in room %d, expected Facility vent %d", bondRoom(), ARK_F_BASE + 13);
            if (g_CurrentPlayer->bondhealth < 0.999f) issue("shaft drop: damage on landing (health %.3f)", g_CurrentPlayer->bondhealth);
            g_CurrentPlayer->vv_verta = 85; shot("shaft1_up"); K.sub = 1; return;
        }
        if (K.sub == 1 && !shotBusy()) { g_CurrentPlayer->vv_verta = 0; shot("vent"); K.sub = 2; return; }
        if (K.sub == 2 && !shotBusy()) {
            if (K.audit) { finish("shaft audit complete"); return; }
            next(P_FAC);
        }
        return;
    case P_FAC:
        if (shotBusy()) return;
        if (K.sub == 0) { arrivalCheck(2); probePads("Facility pads", ARKS_NP_D, ARKS_NP_D + ARKS_NP_F, 17, 2); K.sub = 1; K.t = 0;
            { PadRecord *pd = &g_CurrentSetup.pads[ARKS_NP_D + 100]; f32 s = SC(); placeAt(pd->pos.x / s, pd->pos.y / s + 20, pd->pos.z / s, NULL); } return; }
        if (K.sub == 1 && K.t > 40) { stopCheck("Facility (pad 100)", 2); shot("facility"); K.sub = 2; return; }
        if (K.sub == 2) { if (shotBusy()) return; doorSpotsBegin(2, 2); K.sub = 3; return; }
        if (K.sub == 3 && doorSpotsTick("facility")) next(P_DOOR);
        return;
    case P_DOOR: {   /* the shared door: Facility side (+z) -> hut (Runway room 4) -> out of the hut onto the runway */
        f32 cx = (ARK_DOOR_X0 + ARK_DOOR_X1) * 0.5f, dz = ARK_DOOR_Z, fl = ARK_DOOR_Y0;
        s32 coughs, ent; f32 dmg; s32 gas = portArkGasState(&coughs, &dmg, &ent);
        switch (K.sub) {
        case 0:
            if (!placeAt(cx, fl + 40, dz + 90.0f, NULL)) { issue("door: no floor in the hall in front of the shared door"); finish("door"); return; }
            K.c0 = coughs; K.sub = 1; K.t = 0;
            if (K.full) {   /* v0.3: the stock Facility AI (list 0x42b, Ourumov holds 006) plays music slot 0 -> Facility X */
                extern void musicPlaySlot(s32 slot, s32 min, s32 sec);
                musicPlaySlot(0, 255, 255); lg("music: stock slot 0 in the Facility (as list 0x42b does), phase %d", portArkMusicPhase());
            }
            return;
        case 1:
            face(cx, fl + 26, dz);
            if (K.t < 5 * TPS) return;   /* stand in the gas for 5 s */
            K.gasChecks++;
            if (gas || coughs != K.c0 || portArkGasReleased() || g_CurrentPlayer->bondhealth < 0.999f) { K.gasBad++; issue("gas: active in the Facility hall although no tank was shot (on %d, coughs %d -> %d, health %.3f)", gas, K.c0, coughs, g_CurrentPlayer->bondhealth); }
            else lg("gas: none in the hall without a destroyed tank (5 s, health %.3f) - as stock", g_CurrentPlayer->bondhealth);
            if (K.full) { extern s32 portArkMusicStockX(void), portArkMusicBusy(void);
                if (!portArkMusicStockX() || (!portArkMusicBusy() && portArkMusicPhase() < 2)) issue("music: stock slot 0 in the Facility did not start Facility X (stockX %d, busy %d, phase %d)", portArkMusicStockX(), portArkMusicBusy(), portArkMusicPhase());
                else lg("music: Facility X from the stock trigger (busy %d, phase %d)", portArkMusicBusy(), portArkMusicPhase()); }
            for (s32 k = 0; k < 2; k++) {
                DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(kArksExitDoors[k]);
                if (!d || !d->prop) issue("door: shared door wing %d (propdef %d) not spawned", 57 + k, kArksExitDoors[k]);
                else { lg("door: wing %d open %.2f / %.2f, state %d, flags %08x", 57 + k, d->openPosition, d->maxFrac, d->openstate, d->flags); if (d->openPosition < d->maxFrac - 0.02f) issue("door: wing %d not open (%.2f)", 57 + k, d->openPosition); }
            }
            stopCheck("shared door, Facility side", 2); shot("door_facility_side"); K.sub = 2; K.walkT = 0; return;
        case 2: {
            s32 w; if (shotBusy()) return;
            w = walkPath(kHutOut, K.full ? 2 : 1, 12 * TPS);   /* v0.3 full: on into R4 - the stock F door 103 in the doorway closes and pushes back whoever stands in it */
            if (w < 0) { issue("door: Bond did not get through the shared door within 12 s (room %d)", bondRoom()); placeAt(kHutOut[0][0], fl + 40, kHutOut[0][1], NULL); }
            if (w) { lg("door: walked through into room %d (%d ticks)", bondRoom(), K.walkT); K.sub = 3; K.t = 0; K.wp = 0; }
            return; }
        case 3:
            face(cx, fl + 26, dz + 200.0f);
            if (K.full && (K.t % 5) == 0) { f32 p[3]; bondAuth(p); lg("door trace t %d: Bond %.1f %.1f %.1f room %d", K.t, p[0], p[1], p[2], bondRoom()); }
            if (K.t < 40) return;
            stopCheck("shared door, Runway side (hut)", 3);
            if (bondRoom() != ARK_R_BASE + 4) issue("door: in room %d, expected the Runway hut (%d)", bondRoom(), ARK_R_BASE + 4);
            K.gasChecks++; if (gas) { K.gasBad++; issue("gas: still on in the Runway hut"); }
            K.doorBothSides = 1;
            shot("door_runway_side"); K.sub = 4; K.walkT = 0; return;
        case 4: {
            s32 w; if (shotBusy()) return;
            w = walkPath(kHutOut, 5, 25 * TPS);
            if (w < 0) { issue("door: Bond did not get out of the hut within 25 s (room %d, waypoint %d)", bondRoom(), K.wp); if (K.full) doorsNear("hut exit", 800.0f); placeAt(kHutOut[4][0], fl + 40, kHutOut[4][1], NULL); }
            if (w) { lg("door: out of the hut (room %d, %d ticks)", bondRoom(), K.walkT); K.sub = 5; K.t = 0; K.wp = 0; }
            return; }
        case 5:
            face(1950, fl + 30, -850 + ARK_V02_DZ);
            if (K.t < 40) return;
            stopCheck("runway, looking back at the hut door", 3);
            K.gasChecks++; if (gas) { K.gasBad++; issue("gas: on on the runway"); }
            shot("runway_hut"); K.sub = 6; return;
        case 6:   /* the view back through the open shared door from the Runway side */
            if (shotBusy()) return;
            placeAt(cx, fl + 40, dz - 66.0f, NULL); K.t = 0; K.sub = 7; return;
        case 7:
            face(cx, fl + 120, dz + 200.0f);
            if (K.t < 40) return;
            shot("runway_back_through_door"); K.sub = 8; return;
        case 8:
            if (shotBusy()) return;
            /* belt crouch-through both ways (Facility hall <-> Runway hut via F70 loft) + interior views */
            if (!placeAt(1566.0f, -6701.0f + ARK_V029_DY + 20.0f, -1220.0f, NULL)) { issue("belt: no floor at hall mouth"); next(P_BACK); return; }
            while (g_CurrentPlayer->crouchpos > 0) currentPlayerAdjustCrouchPos(-1);  /* CROUCH_SQUAT */
            K.walkT = 0; K.wp = 0; K.sub = 19; K.t = 0; lg("belt: crouched at hall mouth, room %d", bondRoom()); return;
        case 19:   /* hall mouth, looking into the tunnel */
            face(1572.0f, (-6668.0f + ARK_V029_DY), -1330.0f);
            if (K.t < 40) return;
            shot("belt_hall_mouth"); K.sub = 20; K.t = 0; return;
        case 20: { /* walk to mid-tunnel */
            static const f32 kMid[][2] = { {1566,-1280}, {1570,-1311} };
            s32 w;
            if (shotBusy()) return;
            w = walkPath(kMid, 2, 15 * TPS);
            if (w < 0) { issue("belt: did not reach mid-tunnel (room %d, wp %d)", bondRoom(), K.wp); placeAt(1570, -6701+ARK_V029_DY+20, -1311, NULL); w = 1; }
            if (!w) return;
            while (g_CurrentPlayer->crouchpos > 0) currentPlayerAdjustCrouchPos(-1);
            K.sub = 21; K.t = 0; K.wp = 0; return; }
        case 21:   /* mid-tunnel, looking toward the hut */
            face(1578.0f, (-6678.0f + ARK_V029_DY), -1345.0f);
            if (K.t < 40) return;
            shot("belt_mid_to_hut"); K.sub = 22; K.t = 0; return;
        case 22:   /* mid-tunnel, looking toward the hall */
            if (shotBusy()) return;
            face(1566.0f, (-6678.0f + ARK_V029_DY), -1278.0f);
            if (K.t < 40) return;
            shot("belt_mid_to_hall"); K.sub = 23; K.t = 0; K.walkT = 0; K.wp = 0; return;
        case 23: { /* through to the hut mouth, look back into the tunnel */
            static const f32 kOut[][2] = { {1574,-1335}, {1578,-1348} };
            s32 w;
            if (shotBusy()) return;
            w = walkPath(kOut, K.full ? 1 : 2, 15 * TPS);   /* v0.3 full: the stock door 128 stands in the hut mouth */
            if (w < 0) { issue("belt: did not reach hut mouth (room %d, wp %d)", bondRoom(), K.wp); placeAt(1578, -6702+ARK_V029_DY+20, -1348, NULL); w = 1; }
            if (!w) return;
            while (g_CurrentPlayer->crouchpos > 0) currentPlayerAdjustCrouchPos(-1);
            K.sub = 24; K.t = 0; return; }
        case 24:
            face(1566.0f, (-6678.0f + ARK_V029_DY), -1278.0f);
            if (K.t < 40) return;
            shot("belt_hut_mouth"); K.sub = 25; K.t = 0; K.walkT = 0; K.wp = 0; return;
        case 25: { /* finish Facility->hut */
            static const f32 kBeltOut[][2] = { {1605,-1370}, {1640,-1392} };
            s32 w;
            if (shotBusy()) return;
            if (K.full) {   /* v0.3: the hut end of the belt is the stock Runway door 128 - locked (key 0x80; Runway has no such key), as stock */
                DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(ARKS3_PD_R0 + 128);
                if (!d || d->type != PROPDEF_DOOR || !propOk(d->prop, d)) issue("belt: the stock Runway door 128 at the hut end is missing");
                else if (!d->keyflags || fabsf(d->openPosition) > 0.01f) issue("belt: the stock Runway door 128 is not shut and locked (keyflags %02x, open %.2f)", d->keyflags, d->openPosition);
                else lg("belt: hut end shut by the stock Runway door 128 (locked, keyflags %02x, Bond has the key: %d) - as stock; the crouch-through is a walkthrough-only route", d->keyflags, (s32)bondinvCheckHasKeyFlags(d->keyflags));
                K.sub = 27; K.t = 0; return;
            }
            w = walkPath(kBeltOut, 2, 15 * TPS);
            if (w < 0) { issue("belt: crouch-through Facility->hut failed (room %d, wp %d)", bondRoom(), K.wp); if (K.full) doorsNear("belt", 600.0f); placeAt(1640, fl+40, -1392, NULL); w = 1; }
            if (!w) return;
            lg("belt: Facility->hut OK room %d (%d ticks)", bondRoom(), K.walkT);
            K.sub = 26; K.t = 0; K.walkT = 0; K.wp = 0; return; }
        case 26: {
            static const f32 kBeltIn[][2] = { {1605,-1370}, {1577,-1345}, {1570,-1320}, {1566,-1280}, {1566,-1220} };
            s32 w;
            if (shotBusy()) return;
            while (g_CurrentPlayer->crouchpos > 0) currentPlayerAdjustCrouchPos(-1);
            w = walkPath(kBeltIn, 5, 25 * TPS);
            if (w < 0) { issue("belt: crouch-through hut->Facility failed (room %d, wp %d)", bondRoom(), K.wp); if (K.full) doorsNear("belt", 600.0f); placeAt(1566, -6701+ARK_V029_DY+20, -1220, NULL); }
            if (w) { lg("belt: hut->Facility OK room %d (%d ticks)", bondRoom(), K.walkT); K.sub = 27; K.t = 0; }
            return; }
        case 27:
            if (shotBusy()) return;
            while (g_CurrentPlayer->crouchpos < 2) currentPlayerAdjustCrouchPos(1);  /* stand */
            placeAt(kHutIn[0][0], fl + 40, kHutIn[0][1], NULL); next(P_BACK); return;
        }
        return; }
    case P_BACK: {   /* walk back into the Facility (gas again) and out */
        f32 cx = (ARK_DOOR_X0 + ARK_DOOR_X1) * 0.5f, dz = ARK_DOOR_Z, fl = ARK_DOOR_Y0;
        s32 coughs, ent; f32 dmg; s32 gas = portArkGasState(&coughs, &dmg, &ent), w;
        switch (K.sub) {
        case 0:
            w = walkPath(kHutIn, 6, 30 * TPS);
            if (w < 0) { issue("back: Bond did not walk back into the Facility within 30 s (room %d, waypoint %d)", bondRoom(), K.wp); placeAt(kHutIn[5][0], fl + 40, kHutIn[5][1], NULL); }
            if (w) { K.sub = 1; K.t = 0; K.c0 = coughs; K.wp = 0; lg("back: in room %d after %d ticks", bondRoom(), K.walkT); }
            return;
        case 1:
            if (K.t < 5 * TPS) return;
            stopCheck("back in the Facility", 2);
            K.gasChecks++;
            if (gas || coughs != K.c0) { K.gasBad++; issue("gas: active after walking back although no tank was shot (on %d, coughs %d -> %d)", gas, K.c0, coughs); }
            else lg("gas: still none back in the Facility (no tank shot)");
            if (!portArkSceneEnabled()) { lg("film scene: off by default in v0.2.8 (GE_ARK_FILMSCENE=1 / --ark-film-scene) - skipped, Facility stock"); K.sub = 13; K.t = 0; return; }
            K.sub = 10; K.tank = -1; K.tankTry = 0; K.t = 0; return;
        case 10:
        case 11:
        case 12: {
            s32 r = filmSceneTick();
            if (r < 0) { K.sub = 13; K.t = 0; return; }
            if (r > 0) { K.c0 = coughs; K.sub = 20; K.t = 0; return; }
            return; }
        case 20:
            if (shotBusy() || K.t < 5 * TPS) return;
            K.gasChecks++;
            if (!gas || coughs <= K.c0) { K.gasBad++; issue("gas: not active in the Facility after the mines detonated (on %d, coughs %d -> %d)", gas, K.c0, coughs); }
            else lg("gas: ON after the film scene, %d cough(s) in 5 s, damage %.3f, health %.3f, entry %d", coughs - K.c0, dmg, g_CurrentPlayer->bondhealth, ent);
            shot("facility_gas_haze"); K.sub = 13; return;
        case 13:
            if (shotBusy()) return;
            placeAt(kHutOut[0][0], fl + 40, kHutOut[0][1] + 20.0f, NULL); K.sub = 14; K.walkT = 0; K.wp = 0; return;
        case 14:
            w = walkPath(kHutOut, 5, 30 * TPS);
            if (w < 0) { issue("back: Bond did not get out (gas) within 30 s (room %d, waypoint %d)", bondRoom(), K.wp); placeAt(kHutOut[4][0], fl + 40, kHutOut[4][1], NULL); }
            if (w) { K.sub = 15; K.t = 0; K.wp = 0; }
            return;
        case 15:
            if (K.t < 60) return;
            K.gasChecks++; if (gas) { K.gasBad++; issue("gas: still on on the runway after the tank"); }
            else lg("gas: OFF on the runway (released gas stays in the Facility), health %.3f", g_CurrentPlayer->bondhealth);
            K.c1 = coughs; K.sub = 16; K.walkT = 0; K.wp = 0; return;
        case 16:
            w = walkPath(kHutIn, 6, 30 * TPS);
            if (w < 0) { issue("back: Bond did not walk back in (gas) within 30 s (room %d, waypoint %d)", bondRoom(), K.wp); placeAt(kHutIn[5][0], fl + 40, kHutIn[5][1], NULL); }
            if (w) { K.sub = 17; K.t = 0; K.wp = 0; }
            return;
        case 17:
            if (K.t < 5 * TPS) return;
            K.gasChecks++;
            if (!portArkSceneEnabled()) {   /* v0.2.8: no film scene, no mines - the Facility stays gas-free */
                if (gas || coughs != K.c1) { K.gasBad++; issue("gas: active after walking back although the film scene is off (on %d, coughs %d -> %d)", gas, K.c1, coughs); }
                else { K.backIn = 1; lg("gas: none back in the Facility (film scene off, stock Facility)"); }
            } else
            if (!gas || coughs <= K.c1 || ent < 2) { K.gasBad++; issue("gas: not on again after walking back (on %d, coughs %d -> %d, entries %d)", gas, K.c1, coughs, ent); }
            else { K.backIn = 1; lg("gas: ON again (entry %d), %d cough(s) in 5 s, health %.3f", ent, coughs - K.c1, g_CurrentPlayer->bondhealth); }
            face(cx, fl + 26, dz - 200.0f); shot("back_in_facility_gas"); K.sub = 2; K.walkT = 0; return;
        case 2:
            if (shotBusy()) return;
            w = walkPath(kHutOut, 5, 30 * TPS);
            if (w < 0) { issue("back: Bond did not get out again within 30 s (room %d, waypoint %d)", bondRoom(), K.wp); placeAt(kHutOut[4][0], fl + 40, kHutOut[4][1], NULL); }
            if (w) { K.sub = 3; K.t = 0; K.wp = 0; }
            return;
        case 3:
            if (K.t < 60) return;
            stopCheck("out on the runway again", 3);
            K.gasChecks++; if (gas) { K.gasBad++; issue("gas: still on after walking out again"); }
            lg("gas: OFF on the runway; %d coughs total, %.3f damage, health %.3f", coughs, dmg, g_CurrentPlayer->bondhealth);
            next(P_RUN); return;
        }
        return; }

    case P_SCENE: {
        s32 r;
        if (K.sub == 0) {
            if (!placeAt(1920.0f, ((f32)ARK_DY) + 40.0f, -1220.0f, NULL))
                issue("scene test: no floor in the gas hall");
            face(2061.4f, (-6700.0f + ARK_V029_DY), -1032.8f);
            stopCheck("gas hall (scene test)", 2);
            shot("scene_gashall"); K.sub = 10; K.t = 0; return;
        }
        r = filmSceneTick();
        if (r < 0) { finish("film scene failed"); return; }
        if (r > 0) { finish("film scene test complete"); return; }
        return; }
    case P_SCENEFAIL: {
        static const char *const kFails[] = {
            "early_shot", "early_detonate", "miss_cover", "leave_cover",
            "kill_guard", "player_death", "timed_mine"
        };
        if (K.sub == 0) {
            if (!placeAt(1920.0f, ((f32)ARK_DY) + 40.0f, -1220.0f, NULL))
                issue("scene fail test: no floor in the gas hall");
            portArkSceneTestPlantMines(4);
            K.sub = 1; K.t = 0; K.tank = 0; return;
        }
        if (K.sub == 1) {
            const char *kind;
            if (K.tank >= (s32)(sizeof kFails / sizeof kFails[0])) {
                lg("film scene: all %d fail states triggered", K.tank);
                finish("film scene fail-state test complete");
                return;
            }
            portArkSceneTestReset();
            portArkSceneTestPlantMines(4);
            kind = kFails[K.tank];
            portArkSceneTestFail(kind);
            if (!portArkSceneFailed() || !strstr(portArkSceneLastFail(), kind))
                issue("fail state %s was not logged (got '%s')", kind, portArkSceneLastFail());
            else lg("fail state ok: %s", portArkSceneLastFail());
            K.tank++;
            K.t = 0;
            return;
        }
        return; }

    case P_RUN: {
        if (shotBusy()) return;
        if (K.sub == 0) { arrivalCheck(3); probePads("Runway pads", ARKS_NP_D + ARKS_NP_F, ARKS_NPAD, 11, 3); doorSpotsBegin(3, 2); K.sub = 1; return; }
        if (!doorSpotsTick("runway")) return;
        if (shotBusy()) return;
        { PadRecord *pd = &g_CurrentSetup.pads[ARKS_NP_D + ARKS_NP_F + 53]; f32 s = SC(); placeAt(pd->pos.x / s, pd->pos.y / s + 20, pd->pos.z / s, NULL); }
        next(P_PLANE); return; }
    case P_PLANE: {
        BoundPadRecord *bp = &g_CurrentSetup.boundpads[ARKS_NB_D + ARKS_NB_F + 2]; f32 s = SC(), x = bp->pos.x / s, y = bp->pos.y / s, z = bp->pos.z / s;
        s32 w = K.sub ? 1 : walk(x, z, 120.0f, 40 * TPS);
        if (w < 0) { f32 p[3]; bondAuth(p); lg("aircraft: walk stopped %.0f away after 40 s (room %d): placed in front", sqrtf((p[0] - x) * (p[0] - x) + (p[2] - z) * (p[2] - z)), bondRoom()); placeAt(x, y + 30, z + 150, NULL); K.sub = 1; K.t = 0; return; }
        if (w > 0 && !K.sub) { lg("aircraft: reached after %d ticks of walking", K.walkT); if (K.full) guardCensus("at the plane"); K.sub = 1; K.t = 0; return; }
        if (K.sub == 1 && K.t > 30) { face(x, y + 10, z); stopCheck("aircraft", 3); shot("airplane"); K.sub = 2; return; }
        if (K.sub == 2 && !shotBusy()) finish("route complete");
        return; }

    case P_GSHOT: {   /* v0.3 review: the stock guards - Bond in front of 2 guards per section (D < 0x40, F 0x40..0x8F, R 0x90..);
                       * GE_ARK_GUARDSEC picks sections (d f r); candidate spots round each guard until it is on screen */
        extern ChrRecord *g_ChrSlots; extern s32 g_NumChrSlots;
        static s32 sel[6], nsel = -1; static const char *kSec[3] = { "dam", "facility", "runway" };
        static const f32 kR[3] = { 110.0f, 170.0f, 240.0f };
        f32 sc = SC();
        #define GSEC(c) ((c)->chrnum < 0x40 ? 0 : (c)->chrnum < 0x90 ? 1 : 2)
        if (nsel < 0) {
            const char *want = getenv("GE_ARK_GUARDSEC"); s32 cnt[3] = { 0 }, ord[3] = { 0 }; nsel = 0;
            for (s32 i = 0; i < g_NumChrSlots; i++) { ChrRecord *c = &g_ChrSlots[i];   /* spread: the guards at 1/3 and 2/3 of each section's list */
                if (c->model && c->prop && c->actiontype != ACT_DIE && c->actiontype != ACT_DEAD) cnt[GSEC(c)]++; }
            for (s32 i = 0; i < g_NumChrSlots && nsel < 6; i++) { ChrRecord *c = &g_ChrSlots[i]; s32 sec, o;
                if (!c->model || !c->prop || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD) continue;
                sec = GSEC(c); o = ord[sec]++;
                if (want) { s32 hit = 0; for (const char *w = want; *w; w++) hit |= *w == "dfr"[sec]; if (!hit) continue; }
                if (o == cnt[sec] / 3 || o == (2 * cnt[sec]) / 3) sel[nsel++] = i; }
            lg("guard shots: %d guards picked", nsel);
        }
        if (K.sub >= nsel) { finish("guard shots complete"); return; }
        { ChrRecord *c = &g_ChrSlots[sel[K.sub]];
          if (!c->prop) { lg("guard shot %d: chr gone", K.sub); K.sub++; K.t = 0; K.sj = 0; return; }
          f32 gx = c->prop->pos.f[0] / sc, gy = c->prop->pos.f[1] / sc, gz = c->prop->pos.f[2] / sc;
          if (!K.midShot) {
              if (K.t <= g_ClockTimer) {   /* next candidate spot */
                  s32 ok = 0;
                  while (!ok && K.sj < 24) { extern f32 getsubroty(Model *); f32 ang = getsubroty(c->model) + (K.sj % 8) * (M_TAU_F / 8), r = kR[K.sj / 8], fl = 0;   /* in front of the guard first */
                      ok = placeAt(gx + r * sinf(ang), gy + 40.0f, gz + r * cosf(ang), &fl) && fabsf(fl - gy) < 60.0f; K.sj++; }
                  if (!ok) { lg("guard shot %d: chr 0x%02x (%s) - no spot with the guard on screen", K.sub, c->chrnum, kSec[GSEC(c)]); K.sub++; K.t = 0; K.sj = 0; return; }
              }
              face(gx, gy + 20.0f, gz);
              if (K.t < 14) return;
              if (!(c->prop->flags & PROPFLAG_ONSCREEN) && K.sj < 24) { K.t = 0; return; }   /* behind a wall or a crate: next spot */
              lg("guard shot %d: chr 0x%02x (%s) at %.0f %.0f %.0f room %d, spot %d, %s", K.sub, c->chrnum, kSec[GSEC(c)], gx, gy, gz, bondRoom(), K.sj, c->prop->flags & PROPFLAG_ONSCREEN ? "on screen" : "NOT on screen");
              { char nm[48]; snprintf(nm, sizeof nm, "guard_%s_%d", kSec[GSEC(c)], K.sub); shot(nm); } K.midShot = 1; return;
          }
          face(gx, gy + 20.0f, gz);
          if (!shotBusy()) { K.sub++; K.t = 0; K.sj = 0; K.midShot = 0; }
        }
        #undef GSEC
        return; }

    case P_STILLS: {
        /* v0.2.8 gap probe. Each still: pose -> frame A (magenta clear instead of sky), plate put back over the
         * hole (render only) -> frame B. Eye under the plate: magenta in B = void. Eye above: magenta in A inside
         * the A/B difference (the hole on screen) = void. stills.txt lists pose + eye per frame for tools. */
        extern s32 portArkHatchPush(void);
        extern void portArkDropStill(s32 t, f32 ax, f32 az);
        extern void portArkPlateProbe(s32 on);
        static const s32 kT[] = { 0, 6, 12, 18, 24, 30, 36, 42, 48, 54, 60, 66, 71, 72 };
        static const f32 kAng[8][2] = { { 0, 0 }, { 90, 0 }, { 180, 0 }, { 270, 0 }, { 0, 89 }, { 0, -89 }, { 45, -45 }, { 225, 45 } };
        enum { NT = sizeof kT / sizeof kT[0], NA = 8, NE = 12, NEV = 3, NV = 6 };
        /* v0.2.12b approach (Rudi: looking down the open hole from the ledge, something odd is drawn in the shaft until
         * one comes really close): 8 directions x 12 distances on the ledge, eye at stand height, looking at the vent
         * floor centre; then over the hole looking straight down. Same A/B magenta frames as the stills. */
        static const f32 kApD[] = { 62, 56, 50, 44, 38, 33, 28, 24, 20, 17, 14, 11 };
        static const f32 kApDir[8][2] = { { 0, 1 }, { 0.7071f, 0.7071f }, { 1, 0 }, { 0.7071f, -0.7071f }, { 0, -1 }, { -0.7071f, -0.7071f }, { -1, 0 }, { -0.7071f, 0.7071f } };
        static const char *kApDirN[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
        enum { NAPD = sizeof kApD / sizeof kApD[0], NAPC = 19 };
        s32 total = K.approach ? 8 * NAPD * 3 + NAPC : NT * NA + NE * NEV + NV;
        { const char *sn = getenv("GE_ARK_STILLSN"); if (sn && atoi(sn) > 0 && atoi(sn) < total) total = atoi(sn); }   /* diag: first N poses only */
        if (K.sub == 0) {
            if (K.t < 6) { placeAt(ARK_PLAT_X, ARK_PT + 20.0f, ARK_PLAT_Z + 25.0f, NULL); }
            portArkHatchPush();
            if (!portArkHatchIsOpen()) { if (K.t > 6 * TPS) { issue("stills: plate did not open"); finish("stills"); } return; }
            { char p[700]; snprintf(p, sizeof p, "%sstills.txt", K.dir); K.stLog = fopen(p, "w"); }
            K.magenta = getenv("GE_ARK_NOMAGENTA") ? 0 : 1; K.si = (K.approach && getenv("GE_ARK_APOVER")) ? 8 * NAPD * 3 : 0; K.sj = 0; K.sub = 1; K.t = 0; return;
        }
        if (K.si >= total) {
            { extern void portArkDropStillH(f32 h); portArkDropStillH(0); }
            portArkDropStill(-1, 0, 0); portArkPlateProbe(0); K.magenta = 0;
            if (K.stLog) fclose(K.stLog);
            K.stLog = NULL;
            lg("stills: %d poses, %d frames", total, K.stillN); finish("shaft stills complete"); return;
        }
        {
            s32 i = K.si; f32 theta = 0, verta = 0; char nm[48];
            if (K.approach && i < 8 * NAPD * 3) {   /* dir-major: one direction walks in from far to near, 3 pitches each */
                s32 di = i / (NAPD * 3), dd = (i / 3) % NAPD, pk = i % 3;
                f32 x = ARK_PLAT_X + kApDir[di][0] * kApD[dd], z = ARK_PLAT_Z + kApDir[di][1] * kApD[dd];
                portArkDropStill(-1, 0, 0);
                if (K.sub == 1 && !K.sj && fabsf(x - ARK_PLAT_X) < ARK_HOLE_X + 1.0f && fabsf(z - ARK_PLAT_Z) < ARK_HOLE_Z + 1.0f) { lg("approach: %s d%02.0f over the hole - skipped (the over-hole poses below)", kApDirN[di], kApD[dd]); K.si += 3 - pk; return; }
                if (K.sub == 1 && !K.sj && !placeAt(x, ARK_PT + 20.0f, z, NULL)) { lg("approach: %s d%02.0f off the ledge - skipped", kApDirN[di], kApD[dd]); K.si += 3 - pk; return; }
                if (K.sub == 1 && !K.sj) { f32 fl = 0; placeAt(x, ARK_PT + 20.0f, z, &fl); if (fl < ARK_PT - 2.0f || fl > ARK_PT + 30.0f) { lg("approach: %s d%02.0f floor %.1f not the ledge - skipped", kApDirN[di], kApD[dd], fl); K.si += 3 - pk; return; } }
                {   /* pitch 0: at the plate centre (how one walks up), 2: at the vent floor centre, 1: half way */
                    f32 v0, v1;
                    face(ARK_PLAT_X, ARK_PT, ARK_PLAT_Z); v0 = g_CurrentPlayer->vv_verta; if (v0 > 180) v0 -= 360;
                    face(ARK_PLAT_X, ARK_VENT_FLOOR, ARK_PLAT_Z); v1 = g_CurrentPlayer->vv_verta; if (v1 > 180) v1 -= 360;
                    theta = g_CurrentPlayer->vv_theta; verta = pk == 0 ? v0 : pk == 2 ? v1 : 0.5f * (v0 + v1);
                }
                snprintf(nm, sizeof nm, "ap_%s_d%02.0f_k%d_p%+03.0f", kApDirN[di], kApD[dd], pk, verta);
            } else if (K.approach) {   /* over the hole: straight down, steep, and from the rim */
                s32 k = i - 8 * NAPD * 3;
                static const f32 kH[] = { 0, 0, 0, 300, 240, 180, 150, 130, 120, 110, 90, 60, 30, 300, 200, 130, 110, 90, 60 };
                extern void portArkDropStillH(f32 h);
                /* k >= 3: falling in from high above (bungee side) - straight down over the centre, then 30 north looking at the vent floor */
                f32 ox = 0, oz = k >= 13 ? 30.0f : 0.0f;
                portArkDropStillH(kH[k]);
                if (K.sub == 1 && !K.sj) portArkDropStill(0, ARK_PLAT_X + ox, k == 2 ? ARK_PLAT_Z + ARK_HOLE_Z - 1.0f : ARK_PLAT_Z + oz);
                theta = 180; verta = k == 0 ? -89.0f : k == 1 ? -70.0f : k == 2 ? -80.0f : -89.0f;
                if (k >= 13) verta = -(f32)(atan2f(kH[k] + 39.0f + (ARK_PT - ARK_VENT_FLOOR), oz) * 57.29578f);
                snprintf(nm, sizeof nm, "ap_over_%d_h%03.0f_p%+03.0f", k, kH[k], verta);
            } else if (i < NT * NA) {   /* drop poses: entered from the north edge, as in the route */
                s32 ti = i / NA, ai = i % NA;
                if (K.sub == 1 && !K.sj) portArkDropStill(kT[ti], ARK_PLAT_X, ARK_PLAT_Z + ARK_HOLE_Z - 1.0f);
                theta = kAng[ai][0]; verta = kAng[ai][1];
                snprintf(nm, sizeof nm, "st_t%02d_y%03.0f_p%+03.0f", kT[ti], theta, verta);
            } else if (i < NT * NA + NE * NEV) {   /* plate-edge sweep: 12 spots around the hole, 3 pitches */
                s32 k = i - NT * NA, e = k / NEV, v = k % NEV; f32 a = e * (M_TAU_F / NE), r = 17.0f;
                f32 x = ARK_PLAT_X + r * sinf(a), z = ARK_PLAT_Z + r * cosf(a);
                portArkDropStill(-1, 0, 0);
                if (K.sub == 1 && !K.sj) placeAt(x, ARK_PT + 20.0f, z, NULL);
                face(ARK_PLAT_X, ARK_PT, ARK_PLAT_Z); theta = g_CurrentPlayer->vv_theta;
                verta = v == 0 ? -30.0f : v == 1 ? -60.0f : -85.0f;
                snprintf(nm, sizeof nm, "edge_%02d_p%+03.0f", e, verta);
            } else {   /* vent: landed pose looking up / along; crawl duct looking back east */
                s32 k = i - NT * NA - NE * NEV;
                static const f32 kV[NV][2] = { { 0, 89 }, { 90, 30 }, { 270, 0 }, { 0, 0 }, { 180, 60 }, { 270, 89 } };
                if (k < 5) { if (K.sub == 1 && !K.sj) portArkDropStill(72, ARK_PLAT_X, ARK_PLAT_Z); }
                else { portArkDropStill(-1, 0, 0); if (K.sub == 1 && !K.sj) placeAt(ARK_PLAT_X - 30.0f, ARK_VENT_FLOOR + 10.0f, ARK_PLAT_Z, NULL); }
                theta = kV[k][0]; verta = kV[k][1];
                if (k == 5) { theta = 270; verta = 20; }
                snprintf(nm, sizeof nm, "vent_%d_y%03.0f_p%+03.0f", k, theta, verta);
            }
            g_CurrentPlayer->vv_theta = theta; g_CurrentPlayer->vv_verta = verta;
            g_CurrentPlayer->speedtheta = g_CurrentPlayer->speedverta = 0.0f;
            if (K.sub == 1 && !K.sj) { K.sj = 1; K.t = 0; portArkPlateProbe(2); return; }   /* A: plate out of the way */
            if (K.sub == 1) { if (K.t < (i == total - 1 ? 90 : 8) || shotBusy()) return;   /* duct pose: let the stock low-ceiling duck settle */
                { f32 sc = SC(); K.eyeY = g_CurrentPlayer->field_3C8 / sc;
                  if (K.stLog) { fprintf(K.stLog, "%02d_%s A eye %.2f %.2f %.2f theta %.1f verta %.1f room %d\n", K.shotN + 1, nm, g_CurrentPlayer->field_3C4 / sc, K.eyeY, g_CurrentPlayer->field_3CC / sc, theta, verta, bondRoom()); fflush(K.stLog); } }
                K.stA[0] = g_CurrentPlayer->prop->pos.x; K.stA[1] = g_CurrentPlayer->prop->pos.z;   /* v0.3.1: B is render-only - keep the A pose */
                { char n2[64]; snprintf(n2, sizeof n2, "%s_A", nm); shot(n2); } K.stillN++; K.sub = 2; K.t = 0; return; }
            if (K.sub == 2) { if (shotBusy()) return; portArkPlateProbe(1); K.sub = 3; K.t = 0; return; }
            if (K.sub == 3) {
                /* v0.3.1: the plate is put back over the hole for B while Bond's body crosses its plane; its collision
                 * (now the real mesh with the hub ring) must not shove him - B has to be the same pose as A */
                if (g_CurrentPlayer->prop->pos.x != K.stA[0] || g_CurrentPlayer->prop->pos.z != K.stA[1]) {
                    g_CurrentPlayer->prop->pos.x = K.stA[0]; g_CurrentPlayer->prop->pos.z = K.stA[1];
                    g_CurrentPlayer->speedforwards = g_CurrentPlayer->speedsideways = 0.0f;
                    g_ForceBondMoveOffset.f[0] = g_ForceBondMoveOffset.f[1] = g_ForceBondMoveOffset.f[2] = 0.0f; }
                if (K.t < 3 || shotBusy()) return;
                if (K.stLog) { f32 sc = SC(); fprintf(K.stLog, "%02d_%s B eye %.2f %.2f %.2f theta %.1f verta %.1f room %d\n", K.shotN + 1, nm, g_CurrentPlayer->field_3C4 / sc, g_CurrentPlayer->field_3C8 / sc, g_CurrentPlayer->field_3CC / sc, theta, verta, bondRoom()); fflush(K.stLog); }
                { char n2[64]; snprintf(n2, sizeof n2, "%s_B", nm); shot(n2); } K.stillN++; K.sub = 4; K.t = 0; return; }
            if (K.sub == 4) { if (shotBusy()) return; portArkPlateProbe(0); K.si++; K.sub = 1; K.sj = 0; K.t = 0; return; }
        }
        return; }
    case P_FLICK: {
        /* v0.2.10 flicker sequences: Bond on the ledge, eye at stand height, looking at the plate centre from 4
         * sides + 4 diagonals at 6 distances (steep 8 .. shallow 64 auth, the ledge ends there), each pose 8 frames while he strafes 0.08 auth per
         * frame across the view - z-fighting / texture swimming shows as frame-to-frame sparkle on the plate,
         * rim, bolts or floor edge (tools: flickcheck.py). Bolted plate first, then the plate resting on the ledge. */
        extern s32 portArkHatchPush(void);
        static const f32 kD[] = { 8, 15, 30, 45, 55, 64 };   /* the stock ledge is x -50..50, z -329..-242: 64 on the diagonal ~ 31 deg */
        static const f32 kDir[8][2] = { { 1, 0 }, { 0, 1 }, { 0, -1 }, { -1, 0 }, { 0.75f, 0.66f }, { 0.75f, -0.66f }, { -0.75f, 0.66f }, { -0.75f, -0.66f } };
        static const char *kDirN[8] = { "E", "N", "S", "W", "NE", "SE", "NW", "SW" };
        enum { ND = sizeof kD / sizeof kD[0], NF = 8 };
        s32 nb = ND * 8, nr = 3, nu = 7, n = nb + nr + nu;
        if (K.sub == 0) {
            char p[700]; snprintf(p, sizeof p, "%sflick.txt", K.dir); K.fLog = fopen(p, "w");
            K.fpose = getenv("GE_ARK_FLICKUP") ? nb : 0; K.fframe = 0; K.sub = 1; K.t = 0; return;
        }
        if (shotBusy()) return;
        if (K.fpose >= n) { K.magenta = 0; if (K.fLog) fclose(K.fLog); K.fLog = NULL; lg("flicker: %d poses x %d frames", n, NF); finish("flicker sequences complete"); return; }
        {
            s32 i = K.fpose, di, ri; f32 d, ux, uz, x, z, st; char nm[64];
            if (i < nb) { di = i % 8; ri = i / 8; d = kD[ri]; }
            else { /* plate at rest on the ledge (pushed aside): 3 poses around it */
                di = (i - nb) % 4; d = (i - nb) == 0 ? 12 : (i - nb) == 1 ? 30 : 80;
                if (K.sub == 1 && !portArkHatchIsOpen()) { portArkHatchPush(); if (K.t > 8 * TPS) { issue("flicker: plate did not open"); K.fpose = n; } return; }
            }
            if (i >= nb + nr) {   /* up views (plate open): ledge straight up; F13 vent floor straight up / steep, as Rudi's shot */
                static const f32 kU[7][4] = { { 20, ARK_PT + 20.0f, 0, 85 }, { 0, ARK_VENT_FLOOR + 10.0f, 178.3f, 85 }, { 0, ARK_VENT_FLOOR + 10.0f, 0, 88 },
                                              { 0, ARK_VENT_FLOOR + 10.0f, 0, 75 }, { 3, ARK_VENT_FLOOR + 10.0f, 90, 80 },
                                              { 0, ARK_CAPY + 10.0f, 0, 85 }, { 0, ARK_CAPY + 10.0f, 180, 70 } };   /* + shaft 1 ride tile (mid-shaft) */
                s32 u = i - nb - nr;
                st = (K.fframe - NF / 2) * 0.08f;
                placeAt(ARK_PLAT_X + kU[u][0] + st, kU[u][1], ARK_PLAT_Z, NULL);
                g_CurrentPlayer->vv_theta = kU[u][2]; g_CurrentPlayer->vv_verta = kU[u][3];
                g_CurrentPlayer->speedtheta = g_CurrentPlayer->speedverta = 0.0f;
                K.magenta = K.fframe >= NF - 2;   /* last 2 frames: magenta clear, no sky - what covers the hole is geometry */
                if (K.sub == 1) { K.sub = 2; K.t = 0; return; }
                if (K.t < (K.fframe == 0 ? 40 : 2)) return;
                snprintf(nm, sizeof nm, "fl_up_%s_d%03.0f_f%d", u == 0 ? "L" : u >= 5 ? "S" : "V", (f32)(u * 10 + (s32)kU[u][3] % 10), K.fframe);
                if (K.fLog) { f32 sc = SC(); fprintf(K.fLog, "%02d_%s eye %.3f %.3f %.3f theta %.2f verta %.2f room %d\n", K.shotN + 1, nm, g_CurrentPlayer->field_3C4 / sc, g_CurrentPlayer->field_3C8 / sc, g_CurrentPlayer->field_3CC / sc, g_CurrentPlayer->vv_theta, g_CurrentPlayer->vv_verta, bondRoom()); fflush(K.fLog); }
                if (K.fframe == 0 && u < 5) stopCheck(nm, u == 0 ? 1 : 2);
                shot(nm); K.sub = 2; K.t = 0;
                if (++K.fframe >= NF) { K.fframe = 0; K.fpose++; K.sub = 1; }
                return;
            }
            ux = kDir[di][0]; uz = kDir[di][1];
            if (i >= nb) {   /* resting plate: look at it from beyond it, away from the open hole (Bond must not fall in) */
                extern void portArkPlateRestXZ(f32 *x, f32 *z);
                f32 rx = ARK_PLAT_X, rz = ARK_PLAT_Z, l, a = ((i - nb) - 1) * 0.6f, vx, vz;
                portArkPlateRestXZ(&rx, &rz);
                vx = rx - ARK_PLAT_X; vz = rz - ARK_PLAT_Z; l = sqrtf(vx * vx + vz * vz); if (l < 1) { vx = 0; vz = 1; l = 1; }
                vx /= l; vz /= l;
                ux = vx * cosf(a) - vz * sinf(a); uz = vx * sinf(a) + vz * cosf(a);
                di = 0;
            }
            if (0) { K.fpose++; K.fframe = 0; K.sub = 1; K.t = 0; return; }   /* the ledge ends 50 west of the plate */
            st = (K.fframe - NF / 2) * 0.08f;
            {   f32 cx = ARK_PLAT_X, cz = ARK_PLAT_Z;
                if (i >= nb) { extern void portArkPlateRestXZ(f32 *x, f32 *z); portArkPlateRestXZ(&cx, &cz); }
                x = cx + ux * d - uz * st; z = cz + uz * d + ux * st;
                {   f32 fl = 0;
                    if (!placeAt(x, ARK_PT + 20.0f, z, &fl) || fabsf(fl - ARK_PT) > 1.0f) {   /* off the ledge: no such view */
                        if (K.fframe == 0) lg("flicker: pose %s %.0f off the ledge (floor %.1f) - skipped", i < nb ? kDirN[di] : "rest", d, fl);
                        K.fpose++; K.fframe = 0; K.sub = 1; K.t = 0; return; } }
                face(cx, ARK_PT, cz); }
            g_CurrentPlayer->speedtheta = g_CurrentPlayer->speedverta = 0.0f;
            if (K.sub == 1) { K.sub = 2; K.t = 0; return; }   /* settle one tick */
            if (K.t < (K.fframe == 0 ? 20 : 2)) return;
            snprintf(nm, sizeof nm, "fl_%s_%s_d%03.0f_f%d", i < nb ? "bolted" : "rest", i < nb ? kDirN[di] : (i - nb) == 0 ? "A" : (i - nb) == 1 ? "B" : "C", d, K.fframe);
            if (K.fLog) { f32 sc = SC(); fprintf(K.fLog, "%02d_%s eye %.3f %.3f %.3f theta %.2f verta %.2f\n", K.shotN + 1, nm, g_CurrentPlayer->field_3C4 / sc, g_CurrentPlayer->field_3C8 / sc, g_CurrentPlayer->field_3CC / sc, g_CurrentPlayer->vv_theta, g_CurrentPlayer->vv_verta); fflush(K.fLog); }
            shot(nm);
            K.sub = 2; K.t = 0;
            if (++K.fframe >= NF) { K.fframe = 0; K.fpose++; K.sub = 1; }
        }
        return; }
    case P_CON: {
        /* v0.2.8: tilde console teleports by scripted console input (same path as typed line + Enter).
         * v0.2.12 (Rudi: "bei ark_bungee hab ich am anfang lauf bugs und stucke fest ... die musik soll ganz normal
         * weiterlaufen, nicht resetten"): after every teleport a walk test (4 headings forward + 1 backwards, stuck
         * frames counted, feet vs. floor) and the music position across the teleport (Track-1 ticks must not go back).
         * Order: ark_bungee from the Dam start, ark_gashall, ark_bungee again, then the jump from there. */
        extern void portConsoleRunLine(const char *line);
        extern s32 portArkMusicPhase(void);
        extern s32 musicTrack1GetTicks(void);
        extern s32 portArkMusicBusy(void);
        static struct { s32 step, d, t, stuck, stuckRun, worstRun, m0, mPrev, mBack, mMin; f32 base, p0[3], prev[3], dist[5], hover; s32 hover2; } W;
        static const char *kCmd[3] = { "ark_bungee", "ark_gashall", "ark_bungee" };
        f32 p[3];
        if (shotBusy()) return;
        {   /* music position: every frame; a step back inside 3 s of a teleport is a reset */
            s32 m = musicTrack1GetTicks();
            if (W.mPrev > 0 && m + 4 < W.mPrev && K.sub >= 1 && K.sub <= 3 && W.t < 3 * TPS) { W.mBack++; lg("console %s: music ticks went back %d -> %d", kCmd[W.step], W.mPrev, m); }
            W.mPrev = m;
        }
        switch (K.sub) {
        case 0:
            if (K.t < 60) return;
            if (W.step == 0) portConsoleRunLine("help");
            W.m0 = musicTrack1GetTicks(); W.mBack = 0; W.t = 0;
            lg("console %s: typed, music phase %d ticks %d", kCmd[W.step], portArkMusicPhase(), W.m0);
            portConsoleRunLine(kCmd[W.step]); K.sub = 1; K.t = 0; return;
        case 1:   /* settle 0.5 s - deliberately short: Rudi walks at once */
            W.t += g_ClockTimer;
            if (K.t < 30) return;
            bondAuth(p);
            { s32 m = musicTrack1GetTicks();
              lg("console %s: Bond %.1f %.1f %.1f room %d, music phase %d, ticks %d -> %d (+%d in %d game ticks), theta %.1f",
                 kCmd[W.step], p[0], p[1], p[2], bondRoom(), portArkMusicPhase(), W.m0, m, m - W.m0, K.t, g_CurrentPlayer->vv_theta);
              if (m < W.m0 || W.mBack) issue("console %s: music position reset (ticks %d -> %d, %d step(s) back)", kCmd[W.step], W.m0, m, W.mBack);
              else if (m == W.m0 && !portArkMusicBusy()) issue("console %s: music position did not advance (ticks %d)", kCmd[W.step], m);
              else if (m == W.m0) lg("console %s: music: the Dam -> Facility bridge is playing (Track 3), the theme continues after it - no restart", kCmd[W.step]); }
            if (W.step == 1) {
                stopCheck("console ark_gashall", 2);
                if (p[0] > 1923.0f || p[0] < 1857.0f || fabsf(p[2] + 1220.0f) > 3.0f) issue("console ark_gashall: Bond at %.1f %.1f, expected 1860..1920 -1220", p[0], p[2]);
                shot("con_gashall");
            } else {
                stopCheck(W.step ? "console ark_bungee (2)" : "console ark_bungee", 1);
                if (bondRoom() == 64) issue("console ark_bungee: Bond already on the jump platform (room 64)");
                if (portArkMusicPhase() != 0 && W.step == 0) issue("console ark_bungee: music phase %d, expected Dam (0)", portArkMusicPhase());
                shot(W.step ? "con_bungee2" : "con_bungee");
            }
            W.base = g_CurrentPlayer->vv_theta; W.d = 0; W.t = 0; W.stuck = W.stuckRun = W.worstRun = W.hover2 = 0; W.hover = 0;
            K.sub = 2; K.t = 0; return;
        case 2: {   /* walk test: d 0..3 forward at base + 90 d, d 4 backwards at base; 36 ticks each, 12 still between */
            f32 sc = SC(), feetOff;
            s32 walkT = (W.step != 1 && W.d == 0) ? 18 : 36, rest = 24;   /* towards the jump only a short way (no jump yet) */
            bondAuth(p);
            if (W.t == 0) {
                g_CurrentPlayer->vv_theta = W.base + (W.d < 4 ? 90.0f * W.d : 180.0f); while (g_CurrentPlayer->vv_theta >= 360) g_CurrentPlayer->vv_theta -= 360;
                if (W.d == 4) g_CurrentPlayer->vv_theta = W.base;
                g_CurrentPlayer->speedtheta = 0; memcpy(W.p0, p, sizeof W.p0); memcpy(W.prev, p, sizeof W.prev);
            }
            W.t += g_ClockTimer > 0 ? g_ClockTimer : 1;
            feetOff = p[1] - g_CurrentPlayer->stanHeight / sc;   /* settled (end of the rest): feet on the floor */
            if (W.t + (g_ClockTimer > 0 ? g_ClockTimer : 1) >= walkT + rest && fabsf(feetOff) > fabsf(W.hover)) W.hover = feetOff;
            if (W.t <= walkT) {
                f32 dx = p[0] - W.prev[0], dz = p[2] - W.prev[2], v = sqrtf(dx * dx + dz * dz) / (g_ClockTimer > 0 ? g_ClockTimer : 1);
                g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = W.d == 4 ? -70 : 70;
                if (W.t > 8 && W.t <= (walkT < 20 ? walkT : 20)) {   /* the start (after the stock acceleration): a stall here is the bug; a stop later
                                                 * after walking freely is a wall / railing (logged with the distance) */
                    if (v < 0.15f) { W.stuck++; W.stuckRun++; if (W.stuckRun > W.worstRun) W.worstRun = W.stuckRun; }
                    else W.stuckRun = 0;
                } else if (W.t > 20 && v < 0.15f) W.hover2++;
            } else g_PortGotoActive = 0, g_PortGotoStickX = g_PortGotoStickY = 0;
            if (W.d == 0 && W.t <= 20) lg("console %s: walk d%d t%d: %.2f %.2f %.2f v %.2f speedfwd %.3f stan %.1f room %d rt %d clk %d",
               kCmd[W.step], W.d, W.t, p[0], p[1], p[2], sqrtf((p[0] - W.prev[0]) * (p[0] - W.prev[0]) + (p[2] - W.prev[2]) * (p[2] - W.prev[2])),
               g_CurrentPlayer->speedforwards, g_CurrentPlayer->stanHeight / sc, bondRoom(), portArkRtState(NULL, NULL), g_ClockTimer);
            memcpy(W.prev, p, sizeof W.prev);
            if (portArkRtState(NULL, NULL) == 1) { issue("console %s: the walk test (heading %d) walked onto the platform and jumped", kCmd[W.step], W.d); g_PortGotoActive = 0; K.sub = 5; K.t = 0; return; }
            if (W.t < walkT + rest) return;
            W.dist[W.d] = sqrtf((p[0] - W.p0[0]) * (p[0] - W.p0[0]) + (p[2] - W.p0[2]) * (p[2] - W.p0[2]));
            lg("console %s: walk %s %.0f: %.1f auth, start-stall frames %d (worst run %d), later stopped frames %d (wall), room %d, feet %.1f floor %.1f",
               kCmd[W.step], W.d == 4 ? "back" : "fwd", g_CurrentPlayer->vv_theta, W.dist[W.d], W.stuck, W.worstRun, W.hover2, bondRoom(), p[1], g_CurrentPlayer->stanHeight / sc);
            if (W.dist[W.d] < 12.0f) issue("console %s: walk %s at %.0f moved only %.1f auth", kCmd[W.step], W.d == 4 ? "back" : "fwd", g_CurrentPlayer->vv_theta, W.dist[W.d]);
            if (W.worstRun > 2) issue("console %s: walk %s at %.0f: stalled %d frames at the start", kCmd[W.step], W.d == 4 ? "back" : "fwd", g_CurrentPlayer->vv_theta, W.worstRun);
            W.stuck = W.stuckRun = W.worstRun = W.hover2 = 0; W.t = 0;
            if (++W.d < 5) return;
            if (fabsf(W.hover) > 1.0f) issue("console %s: feet off the floor by %.1f during the walk test", kCmd[W.step], W.hover);
            lg("console %s: walk test done, feet vs floor worst %.2f", kCmd[W.step], W.hover);
            if (++W.step < 3) { K.sub = 0; K.t = 0; return; }
            K.sub = 4; K.t = 0; return; }
        case 4:   /* and the jump still works from there */
            { PadRecord *pd = &g_CurrentSetup.pads[330]; f32 s = SC(); s32 st = portArkRtState(NULL, NULL);
              if (st == 1) { lg("console ark_bungee: walked onto the platform, jump started after %d ticks", K.t); K.sub = 5; K.t = 0; return; }
              walk(pd->pos.x / s, pd->pos.z / s, 3.0f, 12 * TPS);
              if (K.t > 14 * TPS) { issue("console ark_bungee: no jump within 14 s of walking"); finish("console"); } }
            return;
        case 5: { s32 d[4]; s32 st = portArkRtState(NULL, d); if (st == 1) return;
            if (!d[1]) issue("console ark_bungee: the jump after the teleport did not land");
            else lg("console ark_bungee: jump landed on the ledge, room %d", bondRoom());
            finish("console test complete"); return; }
        }
        return; }
    case P_AUDIT: {
        /* free-eye 360 audit: Bond is held on a safe tile, the render camera flies. */
        extern void portArkDebugHold(s32 on, f32 x, f32 y, f32 z);
        extern void portArkAuditEye(s32 on, f32 x, f32 y, f32 z, f32 lx, f32 ly, f32 lz);
        enum { AH_LEDGE, AH_SHAFT, AH_VENT };
        static const struct { const char *name; f32 ex, ey, ez, lx, ly, lz; s32 h; } A[] = {
            /* on / around the open hole */
            { "a_hole_down",      0.0f,  ARK_PT+22, -307.5f,   0.0f, ARK_PT,     ARK_PLAT_Z, AH_LEDGE },
            { "a_hole_from_x",   22.0f,  ARK_PT+16, ARK_PLAT_Z, 0.0f, ARK_PT-8,   ARK_PLAT_Z, AH_LEDGE },
            { "a_hole_from_nx", -22.0f,  ARK_PT+16, ARK_PLAT_Z, 0.0f, ARK_PT-8,   ARK_PLAT_Z, AH_LEDGE },
            { "a_hole_from_z",    0.0f,  ARK_PT+16, -260.0f,   0.0f, ARK_PT-8,   ARK_PLAT_Z, AH_LEDGE },
            { "a_hole_from_nz",   0.0f,  ARK_PT+16, -318.0f,   0.0f, ARK_PT-8,   ARK_PLAT_Z, AH_LEDGE },
            { "a_orbit_000",      0.0f,  ARK_PT+20, -245.0f,   0.0f, ARK_PT,     ARK_PLAT_Z, AH_LEDGE },
            { "a_orbit_045",     28.0f,  ARK_PT+20, -257.0f,   0.0f, ARK_PT,     ARK_PLAT_Z, AH_LEDGE },
            { "a_orbit_090",     40.0f,  ARK_PT+20, ARK_PLAT_Z, 0.0f, ARK_PT,    ARK_PLAT_Z, AH_LEDGE },
            { "a_orbit_135",     28.0f,  ARK_PT+20, -314.0f,   0.0f, ARK_PT,     ARK_PLAT_Z, AH_LEDGE },
            { "a_orbit_180",      0.0f,  ARK_PT+20, -326.0f,   0.0f, ARK_PT,     ARK_PLAT_Z, AH_LEDGE },
            { "a_orbit_225",    -28.0f,  ARK_PT+20, -314.0f,   0.0f, ARK_PT,     ARK_PLAT_Z, AH_LEDGE },
            { "a_orbit_270",    -40.0f,  ARK_PT+20, ARK_PLAT_Z, 0.0f, ARK_PT,    ARK_PLAT_Z, AH_LEDGE },
            { "a_orbit_315",    -28.0f,  ARK_PT+20, -257.0f,   0.0f, ARK_PT,     ARK_PLAT_Z, AH_LEDGE },
            /* from the dam / canyon / below the ledge */
            { "a_from_dam",     -25.0f,  ARK_PT+40, -200.0f,   0.0f, ARK_PT,     ARK_PLAT_Z, AH_LEDGE },
            { "a_from_canyon_e", 90.0f,  ARK_PT-30, ARK_PLAT_Z, 0.0f, ARK_PT-10, ARK_PLAT_Z, AH_LEDGE },
            { "a_from_canyon_w",-90.0f,  ARK_PT-30, ARK_PLAT_Z, 0.0f, ARK_PT-10, ARK_PLAT_Z, AH_LEDGE },
            { "a_from_canyon_s",  0.0f,  ARK_PT-40, -180.0f,   0.0f, ARK_PT-20,  ARK_PLAT_Z, AH_LEDGE },
            { "a_underside",      0.0f, -6450.0f,   ARK_PLAT_Z, 0.0f, ARK_PT,    ARK_PLAT_Z, AH_LEDGE },
            { "a_underside_oblique", 45.0f, -6480.0f, -240.0f, 0.0f, -6420.0f,   ARK_PLAT_Z, AH_LEDGE },
            { "a_below_far",      0.0f, -6550.0f,   -180.0f,   0.0f, -6420.0f,   ARK_PLAT_Z, AH_LEDGE },
            { "a_ledge_block_side", 60.0f, ARK_PT-80, -329.0f,  0.0f, ARK_PT-80, ARK_PLAT_Z, AH_LEDGE },
            /* inside the shaft, axial and through each wall */
            { "a_mid_down",       0.0f, ARK_CAPY+28, ARK_PLAT_Z, 0.0f, ARK_VENT_FLOOR, ARK_PLAT_Z, AH_SHAFT },
            { "a_mid_up",         0.0f, ARK_CAPY+28, ARK_PLAT_Z, 0.0f, ARK_PT+40,      ARK_PLAT_Z, AH_SHAFT },
            { "a_mid_px",         0.0f, ARK_CAPY+28, ARK_PLAT_Z, 40.0f, ARK_CAPY+28,   ARK_PLAT_Z, AH_SHAFT },
            { "a_mid_nx",         0.0f, ARK_CAPY+28, ARK_PLAT_Z,-40.0f, ARK_CAPY+28,   ARK_PLAT_Z, AH_SHAFT },
            { "a_mid_pz",         0.0f, ARK_CAPY+28, ARK_PLAT_Z,  0.0f, ARK_CAPY+28,  -240.0f,    AH_SHAFT },
            { "a_mid_nz",         0.0f, ARK_CAPY+28, ARK_PLAT_Z,  0.0f, ARK_CAPY+28,  -330.0f,    AH_SHAFT },
            { "a_out_px",        20.0f, ARK_CAPY+28, ARK_PLAT_Z,  0.0f, ARK_CAPY+28,   ARK_PLAT_Z, AH_SHAFT },
            { "a_out_nx",       -20.0f, ARK_CAPY+28, ARK_PLAT_Z,  0.0f, ARK_CAPY+28,   ARK_PLAT_Z, AH_SHAFT },
            { "a_out_pz",         0.0f, ARK_CAPY+28, -265.0f,     0.0f, ARK_CAPY+28,   ARK_PLAT_Z, AH_SHAFT },
            { "a_out_nz",         0.0f, ARK_CAPY+28, -306.0f,     0.0f, ARK_CAPY+28,   ARK_PLAT_Z, AH_SHAFT },
            { "a_top_down",       0.0f, ARK_PT-20,   ARK_PLAT_Z,  0.0f, ARK_VENT_FLOOR,ARK_PLAT_Z, AH_SHAFT },
            { "a_bot_up",         0.0f, ARK_CAPY+12, ARK_PLAT_Z,  0.0f, ARK_PT+20,     ARK_PLAT_Z, AH_SHAFT },
            { "a_sorb_000",      30.0f, ARK_CAPY+28, ARK_PLAT_Z,  0.0f, ARK_CAPY+28,   ARK_PLAT_Z, AH_SHAFT },
            { "a_sorb_090",       0.0f, ARK_CAPY+28, -255.0f,     0.0f, ARK_CAPY+28,   ARK_PLAT_Z, AH_SHAFT },
            { "a_sorb_180",     -30.0f, ARK_CAPY+28, ARK_PLAT_Z,  0.0f, ARK_CAPY+28,   ARK_PLAT_Z, AH_SHAFT },
            { "a_sorb_270",       0.0f, ARK_CAPY+28, -316.0f,     0.0f, ARK_CAPY+28,   ARK_PLAT_Z, AH_SHAFT },
            /* vent junction and into the Facility */
            { "a_vent_up",        0.0f, ARK_VENT_FLOOR+8, ARK_PLAT_Z, 0.0f, ARK_PT,    ARK_PLAT_Z, AH_VENT },
            { "a_vent_down",      0.0f, ARK_VENT_FLOOR+40,ARK_PLAT_Z, 0.0f, ARK_VENT_FLOOR, ARK_PLAT_Z, AH_VENT },
            { "a_vent_side",     30.0f, ARK_VENT_FLOOR+20,ARK_PLAT_Z, 0.0f, ARK_VENT_FLOOR+8, ARK_PLAT_Z, AH_VENT },
            { "a_vent_out",       0.0f, ARK_VENT_FLOOR+15,-250.0f,    0.0f, ARK_VENT_FLOOR, ARK_PLAT_Z, AH_VENT },
            { "a_fac_to_vent",   40.0f, ARK_VENT_FLOOR+25,-250.0f,    0.0f, ARK_VENT_FLOOR+5, ARK_PLAT_Z, AH_VENT },
        };
        const int NA = (int)(sizeof A / sizeof A[0]);
        int i;
        if (shotBusy()) return;
        if (K.sub == 0) { lg("shaft audit stills: %d viewpoints", NA); K.sub = 1; K.t = 0; return; }
        i = K.sub - 1;
        if (i >= NA) {
            portArkAuditEye(0, 0, 0, 0, 0, 0, 0);
            portArkDebugHold(0, 0, 0, 0);
            if (!placeAt(ARK_PLAT_X, ARK_PT + 20.0f, ARK_PLAT_Z, NULL))
                placeAt(ARK_PLAT_X, ARK_PT + 20.0f, ARK_PLAT_Z - 2.0f, NULL);
            face(ARK_PLAT_X, ARK_VENT_FLOOR, ARK_PLAT_Z);
            if (g_CurrentPlayer) { g_CurrentPlayer->vv_verta = -80.0f; g_CurrentPlayer->speedverta = 0.0f; g_CurrentPlayer->speedtheta = 0.0f; }
            lg("shaft audit stills done, dropping");
            next(P_DROP); return;
        }
        if (A[i].h == AH_SHAFT) portArkDebugHold(1, ARK_PLAT_X, ARK_CAPY + 28.0f, ARK_PLAT_Z);
        else if (A[i].h == AH_VENT) portArkDebugHold(1, ARK_PLAT_X, ARK_VENT_FLOOR + 5.0f, ARK_PLAT_Z);
        else portArkDebugHold(1, ARK_LAND_X, ARK_PT, ARK_LAND_Z);
        portArkAuditEye(1, A[i].ex, A[i].ey, A[i].ez, A[i].lx, A[i].ly, A[i].lz);
        if (K.t < 40) return;
        shot(A[i].name);
        K.sub++; K.t = 0; return;
    }
    case P_BSPAWN: {
        PadRecord *pd = &g_CurrentSetup.pads[330]; f32 s = SC(), x = pd->pos.x / s, y = pd->pos.y / s, z = pd->pos.z / s;
        f32 p[3]; bondAuth(p);
        if (K.sub == 0) {
            f32 dz = p[2] - z, dx = p[0] - x;
            if (dx * dx + dz * dz > 120.0f * 120.0f)
                issue("bungee spawn: Bond is %.0f auth from pad 330 (expected on the walkway just before it)", sqrtf(dx * dx + dz * dz));
            if (bondRoom() == 64) issue("bungee spawn: already on the platform (room 64) - wanted the walkway before it");
            if (fabsf(p[1] - y) > 40.0f) issue("bungee spawn: feet y %.1f, pad y %.1f - not on the crest floor", p[1], y);
            face(x, y + 20.0f, z);
            g_CurrentPlayer->speedverta = 0.0f;
            g_CurrentPlayer->vv_verta = -8.0f;
            if (K.t < 50) return;
            stopCheck("bungee spawn", 1);
            shot("bungee_spawn"); K.sub = 1; K.t = 0; return;
        }
        if (shotBusy()) return;
        if (K.sub == 1) {
            /* walk to the platform edge (pad 330), look in the jump direction */
            s32 w = walk(x, z, 3.0f, 8 * TPS);
            face(x + pd->look.x * 200.0f, y + 20.0f, z + pd->look.z * 200.0f);
            g_CurrentPlayer->speedverta = 0.0f;
            g_CurrentPlayer->vv_verta = -8.0f;
            if (w == 0 && K.t < 8 * TPS) return;
            stopCheck("bungee platform edge", 1);
            shot("bungee_edge"); K.sub = 2; K.t = 0; return;
        }
        if (K.sub == 2) {
            if (st == 1) { lg("jump started after %d ticks of walking from the spawn", K.walkT); next(P_FALL); return; }
            if (walk(x, z, 3.0f, 8 * TPS) < 0) { issue("bungee spawn test: Bond did not enter room 64; placing on pad 330"); placeAt(x, y + 40, z, NULL); }
            if (K.t > 16 * TPS) { issue("jump did not start from the bungee spawn"); finish("jump"); }
            return;
        }
        return; }
    case P_SOPT: {   /* in-game shaft design views (GE_ARK_SHAFTSHOTS): down, mid, up, top-fix */
        extern s32 portArkHatchFallState(f32 *y);
        extern void portArkDebugHold(s32 on, f32 x, f32 y, f32 z);
        f32 midy = ARK_CAPY + 28.0f, hy, upy = ARK_PT - 70.0f, venty = ARK_VENT_FLOOR + 5.0f;
        if (K.sub == 0) {
            { extern s32 portArkHatchPush(void); extern s32 portArkHatchIsOpen(void); if (!portArkHatchIsOpen()) portArkHatchPush(); }
            K.sub = 1; K.t = 0; return;
        }
        if (K.sub == 1) {
            s32 hs = portArkHatchFallState(&hy);
            if (hs < 2 && K.t < 8 * TPS) return;
            K.sub = 2; K.t = 0; return;
        }
        if (K.sub == 2) {  /* plate lying flat on the ledge, hole open beside it */
            portArkDebugHold(0, 0, 0, 0);
            if (!placeAt(8.0f, ARK_PT + 20.0f, ARK_PLAT_Z - 22.0f, NULL))
                placeAt(ARK_LAND_X, ARK_PT + 20.0f, ARK_LAND_Z, NULL);
            face(10.0f, ARK_PT, ARK_PLAT_Z);
            g_CurrentPlayer->vv_verta = -48.0f;
            if (K.t < 80) return;
            shot("shaftopt_plate"); K.sub = 3; K.t = 0; return;
        }
        if (K.sub == 3) {  /* looking down from the ledge, right at the open plate */
            if (shotBusy()) return;
            portArkDebugHold(0, 0, 0, 0);
            /* stand on the south lip of the hole, looking into the Facility vent */
            if (!placeAt(ARK_PLAT_X, ARK_PT + 20.0f, ARK_PLAT_Z - ARK_HOLE_Z - 3.0f, NULL))
                placeAt(ARK_LAND_X, ARK_PT + 20.0f, ARK_LAND_Z, NULL);
            face(ARK_PLAT_X, ARK_VENT_FLOOR, ARK_PLAT_Z);
            g_CurrentPlayer->vv_verta = -72.0f;
            if (K.t < 80) return;
            shot("shaftopt_down"); K.sub = 4; K.t = 0; return;
        }
        if (K.sub == 4) {
            if (shotBusy()) return;
            /* mid-shaft, offset to -X, looking at the +X ladder wall */
            /* along the well, looking down: close-up wall shots clip the tall faces,
             * but the axial view shows seams, ladder, lamps, grating (same as up/topfix). */
            /* mid-height, looking up the well (the proven axial recipe; downward mid views
             * only showed a postage-stamp hole). Same xz so face() yaw stays 0. */
            portArkDebugHold(1, ARK_PLAT_X, midy, ARK_PLAT_Z);
            g_CurrentPlayer->speedverta = 0.0f;
            face(ARK_PLAT_X, ARK_VENT_FLOOR, ARK_PLAT_Z);
            g_CurrentPlayer->vv_verta = -70.0f;   /* mid shaft 1, looking down into the Facility vent */
            if (KX(45)) { f32 b[3]; bondAuth(b); lg("shaftopt mid: feet %.1f %.1f %.1f eyeY %.1f room %d theta %.1f verta %.1f", b[0], b[1], b[2], g_CurrentPlayer->prop->pos.y / SC(), bondRoom(), g_CurrentPlayer->vv_theta, g_CurrentPlayer->vv_verta); }
            if (K.t < 80) return;
            shot("shaftopt_mid"); K.sub = 5; K.t = 0; return;
        }
        if (K.sub == 5) {
            if (shotBusy()) return;
            /* in the well, just above the vent floor, looking up the shaft */
            /* lower third of the well (above the vent floor, below mid) looking up */
            /* on the Facility 13 vent floor, looking up the original well into shaft 1 / Dam sky */
            portArkDebugHold(1, ARK_PLAT_X, venty, ARK_PLAT_Z);
            g_CurrentPlayer->speedverta = 0.0f;
            face(ARK_PLAT_X, ARK_PT + 80.0f, ARK_PLAT_Z);
            g_CurrentPlayer->vv_verta = 70.0f;
            g_CurrentPlayer->speedverta = 0.0f;
            if (KX(45)) { f32 b[3]; bondAuth(b); lg("shaftopt up: feet %.1f %.1f %.1f eyeY %.1f room %d theta %.1f verta %.1f", b[0], b[1], b[2], g_CurrentPlayer->prop->pos.y / SC(), bondRoom(), g_CurrentPlayer->vv_theta, g_CurrentPlayer->vv_verta); }
            if (K.t < 80) return;
            shot("shaftopt_up"); K.sub = 6; K.t = 0; return;
        }
        if (K.sub == 6) {
            if (shotBusy()) return;
            /* upper shaft, looking up at the plate rim and Dam sky */
            portArkDebugHold(1, ARK_PLAT_X, upy, ARK_PLAT_Z);
            g_CurrentPlayer->speedverta = 0.0f;
            face(ARK_PLAT_X, ARK_PT + 80.0f, ARK_PLAT_Z);
            g_CurrentPlayer->vv_verta = 68.0f;
            g_CurrentPlayer->speedverta = 0.0f;
            if (KX(45)) { f32 b[3]; bondAuth(b); lg("shaftopt topfix: feet %.1f %.1f %.1f eyeY %.1f room %d theta %.1f verta %.1f", b[0], b[1], b[2], g_CurrentPlayer->prop->pos.y / SC(), bondRoom(), g_CurrentPlayer->vv_theta, g_CurrentPlayer->vv_verta); }
            if (K.t < 80) return;
            shot("shaftopt_topfix"); K.sub = 7; K.t = 0; return;
        }
        if (K.sub == 7) {
            if (shotBusy()) return;
            portArkDebugHold(0, 0, 0, 0);
            lg("shaft option shots done");
            finish("shaftopt");
            return;
        }
        return; }
    case P_SV: {   /* stock comparison views */
        static char name[64]; static f32 v[6]; const char *s = getenv("GE_ARK_STOCKVIEW") ? getenv("GE_ARK_STOCKVIEW") : getenv("GE_ARK_V02VIEW"); s32 i = K.p3 / 3, ph = K.p3 % 3, k = 0;
        while (*s && k < i) { if (*s == ';') k++; s++; }
        if (!*s) { if (!shotBusy()) finish("stock views done"); return; }
        if (ph == 0) {
            const char *colon = (const char *)strchr((const unsigned char *)s, ':'); s32 n = colon ? (s32)(colon - s) : 0; if (n > 63) n = 63;
            memcpy(name, s, n); name[n] = 0;
            if (!colon || sscanf(colon + 1, "%f,%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) { issue("stock view %d: bad spec", i); K.p3 += 3; return; }
            if (shotBusy()) return;
            if (!placeAt(v[0], v[1] + 40.0f, v[2], NULL)) { issue("stock view %s: no floor", name); K.p3 += 3; return; }
            K.t = 0; K.p3++; return; }
        if (ph == 1) { f32 p[3]; face(v[3], v[4], v[5]); if (K.t < 240) return; bondAuth(p);
            lg("stock view %s: feet %.1f %.1f %.1f room %d, eye %.1f above feet", name, p[0], p[1], p[2], bondRoom(), (g_CurrentPlayer->prop->pos.y - g_CurrentPlayer->field_70) / SC());
            if (name[0] == '-') { K.p3 += 2; return; }
            shot(name); K.p3++; return; }
        if (!shotBusy()) K.p3++;
        return; }
    case P_P3: {   /* point-3 renders: Runway rock vs the Facility hall, from the same spots with / without the trim */
        static const struct { f32 at[3], look[3]; const char *name; s32 want; } S[] = {   /* Facility first: the real route enters the Runway from the hall */
            { { 1650, 0, -600 + ARK_V02_DZ }, { 1789, 268, -560 + ARK_V02_DZ }, "-warmup_hall", 2 },      /* '-': no shot (the first layer switch after a teleport from the Dam start renders late) */
            { { 1836, 0, -1180 + ARK_V02_DZ }, { 1836, 30, -734 + ARK_V02_DZ }, "-warmup_runway", 3 },
            { { 1650, 0, -600 + ARK_V02_DZ }, { 1789, 268, -560 + ARK_V02_DZ }, "p3_hall_ceiling", 2 },
            { { 1720, 0, -660 + ARK_V02_DZ }, { 1512, 160, -740 + ARK_V02_DZ }, "p3_hall_west", 2 },
            { { 1990, 0, -330 + ARK_V02_DZ }, { 1789, 268, -250 + ARK_V02_DZ }, "p3_hall_ceiling_n", 2 },
            { { 1836, 0, -330 + ARK_V02_DZ }, { 1836, 30, -734 + ARK_V02_DZ }, "p3_hall_to_door", 2 },
            { { 1640, 0, -560 + ARK_V02_DZ }, { 1836, 30, -734 + ARK_V02_DZ }, "p3_hall_to_door_diag", 2 },
            { { 1740, 0, -1150 + ARK_V02_DZ }, { 1836, 40, -734 + ARK_V02_DZ }, "p3_runway_door", 3 },
            { { 1795, 0, -915 + ARK_V02_DZ }, { 1836, 50, -734 + ARK_V02_DZ }, "p3_runway_door_near", 3 },
            { { 1836, 0, -800 + ARK_V02_DZ }, { 1836, 120, -600 + ARK_V02_DZ }, "p3_hut_door_up", 3 },
            { { 1836, 0, -1500 + ARK_V02_DZ }, { 1836, 250, -760 + ARK_V02_DZ }, "p3_runway_rock", 3 },
            { { 1836, 0, -1180 + ARK_V02_DZ }, { 2400, 30, -4400 + ARK_V02_DZ }, "p3_runway_away", 3 },
        };
        s32 i = K.p3 / 3, ph = K.p3 % 3; f32 fl = ARK_DOOR_Y0;
        if (i >= (s32)(sizeof S / sizeof S[0])) { if (!shotBusy()) finish("point 3 renders done"); return; }
        if (ph == 0) { if (shotBusy()) return; if (!placeAt(S[i].at[0], fl + 40, S[i].at[2], NULL)) { issue("point 3: no floor at spot %s", S[i].name); K.p3 += 3; return; } K.t = 0; K.p3++; return; }
        if (ph == 1) { face(S[i].look[0], fl + S[i].look[1], S[i].look[2]); if (K.t < (getenv("GE_ARK_P3WAIT") ? 240 : 45)) return; if (S[i].name[0] == '-') { K.p3++; return; } stopCheck(S[i].name, S[i].want); logDrawn(S[i].name); lg("%s: eye %.1f above feet, yaw %.2f pitch %.2f", S[i].name, (g_CurrentPlayer->prop->pos.y - g_CurrentPlayer->field_70) / SC(), g_CurrentPlayer->vv_theta, g_CurrentPlayer->vv_verta); shot(S[i].name); K.p3++; return; }
        if (!shotBusy()) K.p3++;
        return; }
    }
}

static s32 boltsCutNow(void)
{
    s32 n = 0, b, nb = boltCount();
    for (b = 0; b < nb; b++) { ObjectRecord *o = (ObjectRecord *)setupGetPtrToCommandByIndex(ARKS_HATCH_PD + 1 + 2 * b); if (o && (!o->prop || !objIsHealthy(o))) n++; }
    return n;
}
