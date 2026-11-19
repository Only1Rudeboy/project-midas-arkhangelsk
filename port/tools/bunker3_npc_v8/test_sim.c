/* NPC bot plan v8: engine-stub harness of the v8 guard runtime (the real port_bunker3_guards.c + guards_v8.inc,
 * port_bunker3_npc*.c, port_bunker3_rules.c) on the live pad world of the designer data (gen_world.py).
 * The engine calls are small fakes: straight-line walking (3 / 6 BG per tick), anims as frame counters, no stock
 * AI interpreter (stock lists do nothing here; the v8 code must bring every guard back by itself).
 * Offline, no game, nothing installed. Scenarios: calm run per difficulty, grate open, body + colleague, body +
 * siren run (00), radio check (SA), Bond seen mid-search, dark room, danger, 007 cover / dodge, partner gone. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <stdint.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "port_bunker3_npc.h"
#include "port_bunker3_npc_v8.h"
#include "port_bunker3_guards.h"
#include "port_bunker3_hooks_v8.h"
#include "port_animext.h"
#include "game/bondview.h"
#include "b3v8_world.h"
extern int strcmp(const char *, const char *); extern int strncmp(const char *, const char *, unsigned long);
extern float fabsf(float);
s32 b3gdTestState(s32 chrnum, s32 *sub, s32 *goal, s32 *prev);
extern void *memset(void *, int, size_t);
extern void *memcpy(void *, const void *, size_t);

/* ---------------- fake engine */
#define NS 80
typedef struct { ChrRecord c; PropRecord p; Model m; StandTile st; int on, goPad, goChr; float spd, frame, end; int loop, hold, sight, heard, sawdeath, t; void *anim; float yaw; int flip, turnDone, moveAnim, moveFlip; coord3d goPos; } Sim;
static Sim S[NS];
static PadRecord P[W_NPADS]; static BoundPadRecord BP[W_NALARMS];
stagesetup g_CurrentSetup; s32 g_ClockTimer = 1; struct player *g_CurrentPlayer;
static PropRecord bond; static int g_alarm, nflash, nradio[3], ndodge, darkRoom = -1, doorRoom = -1, dangerRoom = -1, aimAt = -1; static float dangerPos[3];
static char lists[0x400];
static void dump(const char *what, Sim *s) { s32 a = 0, b = 0, c = 0, st = b3gdTestState(s->c.chrnum, &a, &b, &c); printf("  dump %s chr %d: state %d sub %d goal %d prev %d act %d room %d\n", what, s->c.chrnum, st, a, b, c, s->c.actiontype, s->st.room); }
static Sim *simOf(ChrRecord *c) { return (Sim *)((char *)c - offsetof(Sim, c)); }
static Sim *simOfM(Model *m) { return (Sim *)((char *)m - offsetof(Sim, m)); }
static PadRecord *pad(s32 id) { return id < 10000 ? &P[id] : (PadRecord *)&BP[id - 10000]; }
ChrRecord *chrFindByLiteralId(s32 n) { int i = n - B3GD_CHRNUM0; return i >= 0 && i < NS && S[i].on ? &S[i].c : NULL; }
/* v8.4: Main's move-anim hook asks the NPC getter at every walk start (LIMP 71 while a leg is hit) */
static void simMove(ChrRecord *c, s32 sp) { Sim *s = simOf(c); int f = 0; s->moveAnim = b3gdMoveAnim(c, sp, &f); s->moveFlip = f; }
bool chrGoToPad(ChrRecord *c, s32 p, SPEED sp) { Sim *s = simOf(c); s->goPad = p; s->goChr = -1; s->spd = sp == SPEED_WALK ? 3.0f : 6.0f; c->actiontype = ACT_GOPOS; simMove(c, sp); return 1; }
/* v8.4: a course to a floor point (lamp spot under a grate) */
static int courseBlocked;
s32 plot_course_for_actor(ChrRecord *c, coord3d *q, StandTile *t, SPEED sp) { Sim *s = simOf(c); if (courseBlocked) return 0; s->goPad = -2; s->goChr = -1; s->goPos = *q; s->spd = 3.0f; c->actiontype = ACT_GOPOS; simMove(c, sp); return 1; }
bool chrGoToChr(ChrRecord *c, s32 n, SPEED sp) { Sim *s = simOf(c); s->goChr = n; s->goPad = -1; s->spd = sp == SPEED_WALK ? 3.0f : 6.0f; c->actiontype = ACT_GOPOS; simMove(c, sp); return 1; }
bool chrHasStoppedOrPatroling(ChrRecord *c) { return c->actiontype == ACT_STAND || c->actiontype == ACT_KNEEL; }
static void anim(ChrRecord *c, int id, float end, int hold) { Sim *s = simOf(c); c->actiontype = ACT_ANIM; s->frame = 0; s->end = end; s->loop = 0; s->hold = hold; s->anim = (void *)(intptr_t)(id + 1); }
s32 check_if_able_to_then_perform_animation(ChrRecord *c, s32 id, s32 a, s32 b, u8 bits, s32 e) { if (c->actiontype == ACT_DEAD) return 0; anim(c, id, 40, !(bits & ANIM_IDLE_POSE_WHEN_COMPLETE)); return 1; }
bool check_if_able_to_then_kneel(ChrRecord *c) { c->actiontype = ACT_KNEEL; return 1; }
bool chrTrySurprisedLookAround(ChrRecord *c) { anim(c, 9999, 50, 0); return 1; }
void chrlvIdleAnimationRelated(ChrRecord *c, f32 d) { c->actiontype = ACT_STAND; simOf(c)->loop = 0; }
bool chrTryStartAlarm(ChrRecord *c, s32 p) { Sim *s = simOf(c); c->actiontype = ACT_STARTALARM; s->frame = 0; s->end = 90; return 1; }
/* v8.3.2: which animext ids were started, and how often looped (check_v832 compares with portAnimExtIsLoop, b5d2935) */
static int simStarts[96], simLoops[96], simPending = -1;
static int simAnimId(const void *a);
s32 portAnimExtIsLoop(s32 id); void modelSetAnimLooping(Model *m, f32 a, f32 b);
void modelSetAnimation(Model *m, ModelAnimation *a, s32 f, f32 st, f32 sp, f32 mg) { Sim *s = simOfM(m); s->anim = a; simPending = simAnimId(a); if (simPending >= 0) simStarts[simPending]++; s->frame = st; s->end = a && a->unk04 ? a->unk04 - 1 : 40; s->loop = 0; s->flip = f; s->turnDone = 0;
    /* v8.4: ids past this tree's enum (69-75 of 68ffd40, the 76 build) are invisible to port_animloop.h's id lookup here; Main's
     * v28.4 header has them, so the sim plays Main's central start loop for them (no NPC-side loop) */
    if (simPending >= PORT_ANIMEXT_ANIM_COUNT && portAnimExtIsLoop(simPending)) modelSetAnimLooping(m, 0.0f, 16.0f); }
void modelSetAnimLooping(Model *m, f32 a, f32 b) { simOfM(m)->loop = 1; if (simPending >= 0 && simAnimId(simOfM(m)->anim) == simPending) simLoops[simPending]++; simPending = -1; }
ModelAnimation *objecthandlerGetModelAnim(Model *m) { return simOfM(m)->anim; }
f32 modelGetAnimFrame(Model *m) { return simOfM(m)->frame; }
f32 modelGetAnimEndFrame(Model *m) { return simOfM(m)->end; }
void setsubroty(Model *m, f32 y) { simOfM(m)->yaw = y; }
f32 getsubroty(Model *m) { return simOfM(m)->yaw; }
void chrStopFiring(ChrRecord *c) {}
void chrSetMaxDamage(ChrRecord *c, f32 h) {}
void chrAddHealth(ChrRecord *c, f32 h) {}
bool chrTrySurrender(ChrRecord *c) { c->actiontype = ACT_SURRENDER; return 1; }
bool actor_steps_sideways(ChrRecord *c) { c->actiontype = ACT_SIDESTEP; simOf(c)->t = 30; ndodge++; return 1; }
bool actor_rolls_fires_crouched(ChrRecord *c) { c->actiontype = ACT_SIDESTEP; simOf(c)->t = 30; ndodge++; return 1; }
bool alarmIsActive(void) { return g_alarm; }
s32 chrCheckTargetInSight(ChrRecord *c) { return simOf(c)->sight; }
s32 chrHeardTargetRecently(ChrRecord *c) { return simOf(c)->heard; }
s32 chrSawTargetRecently(ChrRecord *c) { return 0; }
bool chrSawDeath(ChrRecord *c) { return simOf(c)->sawdeath; }
AIRecord *ailistFindById(s32 id) { return (AIRecord *)&lists[id & 0x3FF]; }
#ifndef B3GD_ANIM_COUNT
#define B3GD_ANIM_COUNT PORT_ANIMEXT_ANIM_COUNT
#endif
/* v8.3: one ModelAnimation per animext id; the -DB3GD_ANIM_COUNT=69 build has all Animation Bot ids up to bc8586f.
 * 54 and 60-68 carry their delivered frame counts (anim-v25fix f5daf31 / aaddfbf / 44b3263 / bc8586f, unk04 = frames), the
 * runtime's extFr() checks them; ids 0-59 keep the old 40-frame stand-in (unk04 0). */
#define B3V8_LOCKER_BACK_BG 6.2f   /* = port_bunker3_guards_v8.inc (check_v83 D checks it against gen_b3idle LK_OFF) */
#ifndef B3GD_LOCKER_DOOR
#define B3GD_LOCKER_DOOR 0   /* v28.3: the game build sets 1 (CMakeLists, Main's W1 locker door + bay); test.sh runs the sim both ways */
#endif
#define NANIM 80
#ifndef B3GD_SHIFT_CHANGE
#define B3GD_SHIFT_CHANGE 0   /* v8.6: test.sh runs one sim with 1 and placeholder counts */
#endif
#ifndef B3GD_SMOKE_LEAN
#define B3GD_SMOKE_LEAN 0   /* v8.5: test.sh runs one sim with 1 and a placeholder frame count (not the real 76 count) */
#endif
static ModelAnimation simAnim[NANIM];
static const int kSimFrames[][2] = { {54, 163}, {60, 163}, {61, 72}, {62, 120}, {63, 163}, {64, 163}, {65, 66}, {66, 111}, {67, 112}, {68, 112},
                                     {69, 163}, {70, 163}, {71, 60}, {72, 60}, {73, 84}, {74, 50}, {75, 72} };   /* v8.4: bacf6ff / 9793cb7 */
static void *A(int id) { return (void *)&simAnim[id]; }
static int simAnimId(const void *a) { const ModelAnimation *p = a; return p >= simAnim && p < simAnim + NANIM ? (int)(p - simAnim) : -1; }
s32 portAnimExtIsLoop(s32 id) { switch (id) { case 35: case 36: case 38: case 39: case 41: case 43: case 44: case 49: case 52: case 54: case 58: case 59: case 60: case 62: case 63: case 64: case 69: case 70: case 71: case 72: case 76: return 1; default: return 0; } }   /* v28.3: = port_animext.c s_anim_loop (Animation Bot b5d2935; check_loops.py compares); v28.4: + 69-72 of 68ffd40 (20 loops); v28.5: + 76 SMOKE_LEAN (b6d99c9, 21 loops; builds without 76 never start it: portAnimExtAnim NULL) */
struct ModelAnimation *portAnimExtAnim(s32 id) { return id >= 0 && id < B3GD_ANIM_COUNT && id < NANIM ? &simAnim[id] : NULL; }
/* v8.3 fit: floor steps (stepTo) - free unless the test blocks them; arrivals can stop short like the stock walk */
static int fitBlocked; static float shortStop;
void sub_GAME_7F03D058(PropRecord *p, bool unset) {}
s32 stanTestVolume(StandTile **t, f32 x, f32 z, f32 r, s32 cd, f32 a, f32 b) { return fitBlocked ? 0 : -1; }
/* v28.5.1 spawn fallback: getposstan as loadobjectmodel.c, the circle is free only up to spawnFreeR (a bunk / seat pad) */
static float spawnFreeR = 99.0f; static int spawnTests;
s32 getposstan(coord3d *pos, StandTile *stan, f32 r, coord3d *out, StandTile **outStan) {
    spawnTests++; *out = *pos; *outStan = stan;
    if (!stan) return 0;
    return !(r > 0.0f && r > spawnFreeR);
}
void setsuboffset(Model *m, coord3d *o) {}
void chrDetectRooms(ChrRecord *c) {}
s32 sizepropdef(struct PropDefHeaderRecord *p) { return (s32)(sizeof(GuardRecord) / 4); }
f32 get_room_data_float2(void) { return 1.0f; }
/* v8.3.2 pad moves (port_bunker3_guards.c padMoves): the floor tile of the room below a point - here a tile of rooms[0]
 * unless the test blocks the floor */
static int floorMissing; static StandTile simTile;
StandTile *stanFindTileBelowPos(coord3d *pos, u8 *rooms, f32 *yRtn) { if (floorMissing || !rooms) return NULL; simTile.room = rooms[0]; return &simTile; }
extern char *strstr(const char *, const char *);
extern float atan2f(float, float); extern float remainderf(float, float); extern float sinf(float); extern float cosf(float);
/* v28.1 (Main): K1 bunk pads fit the anims; the chr faces the foot end (-look) */
s32 portBunker3BunkPose(s32 pad, f32 *yaw) {
    if (pad < 0 || pad >= W_NPADS || !strstr(kWPads[pad].name, "_bunk")) return 0;
    if (yaw) *yaw = atan2f(-kWPads[pad].look[0], -kWPads[pad].look[2]);
    return 1;
}
s32 portBunker3PadByName(const char *n) { for (int i = 0; n && i < W_NPADS; i++) if (!strcmp(kWPads[i].name, n)) return i; return -1; }
s32 portBunker3RoomByKey(const char *k) { for (int i = 0; k && i < W_NROOMS; i++) if (!strcmp(kWRooms[i].key, k)) return kWRooms[i].room; return -1; }
s32 portBunker3AlarmPad(s32 i) { return i >= 0 && i < W_NALARMS ? 10000 + i : -1; }
static int nwords;
s32 portBunker3AppendDefs(const u32 *w, s32 n) {
    const GuardRecord *g = (const GuardRecord *)w; int i = g->chrnum - B3GD_CHRNUM0;
    if (i < 0 || i >= NS) return -1;
    Sim *s = &S[i]; PadRecord *pr = pad(g->PadID);
    memset(s, 0, sizeof *s);
    s->on = 1; s->c.chrnum = g->chrnum; s->c.prop = &s->p; s->c.model = &s->m; s->p.stan = &s->st; s->goPad = s->goChr = -1;
    s->p.pos = pr->pos; s->st.room = (u8)kWPads[g->PadID < 10000 ? g->PadID : 0].room; s->c.actiontype = ACT_STAND;
    s->c.ailist = ailistFindById(g->AIListID);
    s32 r = nwords; nwords += n; return r;
}
/* hooks (B3V8_MAIN_HOOKS side, test-controlled) */
static int lampChr = -1;
void b3hFlashlight(s32 chrnum, const f32 *t, s32 ticks) { nflash++; lampChr = chrnum; }
void b3hFlashlightOff(s32 chrnum) {}
void b3hRadioText(s32 kind, const char *post) { nradio[kind]++; if (kind == 1) printf("  radio: no answer from %s\n", post); }
s32 b3hRoomDark(s32 room) { return room == darkRoom; }
s32 b3hFootprints(s32 room) { return 0; }
s32 b3hBondAimsAt(s32 chrnum) { return chrnum == aimAt; }
s32 b3hDanger(s32 room, f32 *pos) { if (room != dangerRoom) return 0; pos[0] = dangerPos[0]; pos[1] = dangerPos[1]; pos[2] = dangerPos[2]; return 1; }
s32 b3hDoorOffRest(s32 room) { return room == doorRoom; }
static int shaftRoom = -1, headTurns, headSign, cueLog[64], ncue; static float shaftPos[3];
static int nearMissChr;
s32 b3hNearMiss(s32 chrnum) { return chrnum == nearMissChr; }   /* one tick (run() clears it) */
/* v8.4 hooks */
void b3hHeadTurn(s32 chrnum, s32 sign) { headTurns++; headSign = sign; }
void b3hAnimCue(s32 chrnum, s32 anim, s32 cue) { if (ncue < 64) cueLog[ncue++] = anim * 100 + cue; }
s32 b3hShaftNoise(s32 room, f32 *pos) { if (room != shaftRoom) return 0; pos[0] = shaftPos[0]; pos[1] = shaftPos[1]; pos[2] = shaftPos[2]; return 1; }
/* Main 9a19aba: v2Tick scales calm / alert vision via portB3vVisionFactor (port_b3v28_game.c); here the same
 * factors as b3vVisionFactor on the sim's dark room, so the v8 dark test sees Main's and v8's scaling together */
static int simDiff;
f32 portB3vVisionFactor(void *chr) { static const f32 k[4] = { 0.4f, 0.5f, 0.5f, 0.6f }; ChrRecord *c = chr; return c && simOf(c)->st.room == darkRoom ? k[simDiff < 0 ? 0 : simDiff > 3 ? 3 : simDiff] : 1.0f; }

static int roomAt(const coord3d *p) {
    int best = -1; float bd = 0;
    for (int i = 0; i < W_NPADS; i++) {
        float dx = kWPads[i].p[0] - p->x, dy = kWPads[i].p[1] - p->y, dz = kWPads[i].p[2] - p->z, d = dx * dx + dz * dz + 4 * dy * dy;
        if (best < 0 || d < bd) { best = i; bd = d; }
    }
    return kWPads[best].room;
}
static void simStep(int now) {
    for (int i = 0; i < NS; i++) {
        Sim *s = &S[i]; ChrRecord *c = &s->c;
        if (!s->on) continue;
        s->sawdeath = 0;
        /* the stock SIMPLE list (only what matters here): on sight / hearing it becomes the attack list */
        if ((s->sight || s->heard) && c->ailist == ailistFindById(GAILIST_SIMPLE_GUARD) && c->actiontype != ACT_DEAD) c->ailist = ailistFindById(GAILIST_STANDARD_GUARD);
        switch (c->actiontype) {
        case ACT_GOPOS: {
            coord3d t;
            if (s->goPad >= 0) t = pad(s->goPad)->pos;
            else if (s->goPad == -2) t = s->goPos;   /* v8.4 course to a point */
            else { ChrRecord *o = chrFindByLiteralId(s->goChr); if (!o) { c->actiontype = ACT_STAND; break; } t = o->prop->pos; }
            float dx = t.x - s->p.pos.x, dy = t.y - s->p.pos.y, dz = t.z - s->p.pos.z, d = sqrtf(dx * dx + dz * dz);
            if (s->goPad >= 0 && shortStop > 0 && d <= shortStop) { c->actiontype = ACT_STAND; }   /* v8.3: the stock walk stops short */
            else if (d <= s->spd + (s->goChr >= 0 ? 30.0f : 0.0f)) { if (s->goPad >= 0 || s->goPad == -2) s->p.pos = t; c->actiontype = ACT_STAND; }
            else { s->p.pos.x += dx / d * s->spd; s->p.pos.z += dz / d * s->spd; s->p.pos.y += dy * 0.1f; }
            if ((now + i) % 15 == 0 || c->actiontype == ACT_STAND) s->st.room = (u8)roomAt(&s->p.pos);
            break; }
        case ACT_ANIM:
            if (!s->loop) { s->frame += 1.0f; if (s->frame >= s->end) { s->frame = s->end;
                    /* v8.4 = Main v28.4: HEAD_TURN 75 ends with root yaw +90 (flipped -90); Main pulls the facing once, centrally */
                    if (s->anim == A(75) && !s->turnDone) { s->turnDone = 1; s->yaw += (s->flip ? -1.0f : 1.0f) * 1.5707963f; }
                    if (!s->hold && !c->act_anim.holdLastFrame) c->actiontype = ACT_STAND; } }
            else s->frame = s->frame + 1.0f >= s->end ? 0.0f : s->frame + 1.0f;
            break;
        case ACT_STARTALARM:
            s->frame += 1.0f; if (s->frame >= 60) g_alarm = 1; if (s->frame >= s->end) c->actiontype = ACT_STAND;
            break;
        case ACT_SIDESTEP: if (--s->t <= 0) c->actiontype = ACT_STAND; break;
        default: break;
        }
    }
}
/* ---------------- harness */
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int T;
static int walker(int r) {   /* = v8Walker: may leave its pad */
    const B3NpcRow *w = &g_b3NpcRows[r]; int t = b3nLiveType(w), b = b3nLiveBeh(w);
    return t != B3N_ZIV && t != B3N_HVY && t != B3N_BOS && b != B3N_CIV && b != B3N_FLEE && b != B3N_AMBUSH && b != B3N_BUNK && !b3v8Row(r)->hold && !b3v8Row(r)->farWp;
}
static int rowOf(const char *p) { for (int i = 0; i < g_b3NpcNRows; i++) if (!strcmp(g_b3NpcRows[i].pad, p)) return i; return -1; }
static Sim *byPad(const char *p) { int r = rowOf(p); return r >= 0 && S[r].on ? &S[r] : NULL; }
static AIRecord *L(int id) { return ailistFindById(id); }
static AIRecord *IDLE(void) { return NULL; }   /* kGdIdle is static in guards.c: "not a stock list" below */
static int isStock(ChrRecord *c) { return (char *)c->ailist >= lists && (char *)c->ailist < lists + sizeof lists; }
static int calmList(Sim *s) { return s->c.ailist == L(GAILIST_SIMPLE_GUARD) || s->c.ailist == L(GAILIST_SIMPLE_GUARD_ALARM_RAISER); }
static int nearMissChr = -1;
static void run(int n) { for (int k = 0; k < n; k++) { T++; simStep(T); b3gdTick(T); nearMissChr = -1; } }   /* v8.4: a near miss lasts one tick */
static int inV8(Sim *s) { return b3gdTestState(s->c.chrnum, NULL, NULL, NULL) == 10; }   /* S_V8 */
static int busy(void) { int n = 0; for (int i = 0; i < NS; i++) if (S[i].on && S[i].c.actiontype != ACT_DEAD && inV8(&S[i])) n++; return n; }
static int searching(void) {   /* in a v8 search / body / flee / cover (not the routine idles, stops, anchors, walk home) */
    int n = 0;
    for (int i = 0; i < NS; i++) {
        s32 sub = 0, goal = 0;
        if (!S[i].on || S[i].c.actiontype == ACT_DEAD || b3gdTestState(S[i].c.chrnum, &sub, &goal, NULL) != 10) continue;
        n += (sub >= 3 && sub <= 10) || sub == 12 || (sub == 2 && goal != 5);
    }
    return n;
}
static void kill(Sim *s) { s->c.actiontype = ACT_DEAD; for (int i = 0; i < NS; i++) if (S[i].on && &S[i] != s && S[i].st.room == s->st.room) S[i].sawdeath = 0; }
static float dist(Sim *a, const char *p) { int i = portBunker3PadByName(p); float dx = a->p.pos.x - P[i].pos.x, dz = a->p.pos.z - P[i].pos.z; return sqrtf(dx * dx + dz * dz); }
static void level(int diff) {
    simDiff = diff;
    memset(S, 0, sizeof S); courseBlocked = 0; nearMissChr = shaftRoom = -1; headTurns = headSign = ncue = 0; lampChr = -1; fitBlocked = 0; shortStop = 0; g_alarm = 0; nflash = 0; nradio[0] = nradio[1] = nradio[2] = 0; ndodge = 0; darkRoom = doorRoom = dangerRoom = aimAt = -1; T = 0; nwords = 0;
    bond.pos.x = 99999; bond.pos.y = 0; bond.pos.z = 99999;
    static u32 tpl[64]; b3gdReset(diff); b3gdAppend(tpl, NULL, NULL);
}
int main(void) {
    static const char *const dn[4] = { "Agent", "Secret Agent", "00 Agent", "007" };
    for (int i = 0; i < W_NPADS; i++) { P[i].pos.x = kWPads[i].p[0]; P[i].pos.y = kWPads[i].p[1]; P[i].pos.z = kWPads[i].p[2]; P[i].look.x = kWPads[i].look[0]; P[i].look.y = kWPads[i].look[1]; P[i].look.z = kWPads[i].look[2]; }
    for (int i = 0; i < W_NALARMS; i++) { BP[i].pos.x = kWAlarms[i].p[0]; BP[i].pos.y = kWAlarms[i].p[1]; BP[i].pos.z = kWAlarms[i].p[2]; }
    g_CurrentSetup.pads = P; g_CurrentSetup.boundpads = BP;
    g_CurrentPlayer = calloc(1, sizeof *g_CurrentPlayer); g_CurrentPlayer->prop = &bond;
    (void)IDLE;
    for (unsigned k = 0; k < sizeof kSimFrames / sizeof kSimFrames[0]; k++) simAnim[kSimFrames[k][0]].unk04 = (u16)kSimFrames[k][1];
#if B3GD_SMOKE_LEAN
    simAnim[76].unk04 = (u16)B3GD_SMOKE_LEAN_FRAMES;   /* placeholder from test.sh */
#endif
#if B3GD_SHIFT_CHANGE   /* v8.6: placeholder counts from test.sh (not the real 77 / 78 counts) */
    simAnim[77].unk04 = (u16)B3GD_ANIM_LIE_DOWN_FRAMES; simAnim[78].unk04 = (u16)B3GD_ANIM_WAKE_SLEEPER_FRAMES;
#endif
    /* 1 calm run, 4 min, every difficulty: nobody alerts, nobody stuck, idles / stops happen */
    for (int d = 0; d < 4; d++) {
        level(d);
        int maxBusy = 0, stuck = 0, nfig = 0, talk = 0, wstops = 0;
        run(5);
        for (int i = 0; i < NS; i++) nfig += S[i].on;
        Sim *w = byPad("W1_round1");
        for (int k = 0; k < 240 * 60; k++) {
            run(1);
            int b = busy(); if (b > maxBusy) maxBusy = b;
            if (w && w->c.actiontype == ACT_STAND && !isStock(&w->c)) wstops++;
            if (k == 60 * 60) { Sim *t1 = byPad("W1_talk1"); talk = t1 && t1->c.actiontype == ACT_ANIM && S[rowOf("W1_talk1")].loop; }
        }
        int off = 0;
        for (int i = 0; i < NS; i++) {
            if (!S[i].on) continue;
            if (!isStock(&S[i].c) && S[i].c.actiontype == ACT_GOPOS && inV8(&S[i])) { s32 sub = 0, goal = 0; b3gdTestState(S[i].c.chrnum, &sub, &goal, NULL); if (goal != 5 && sub != 11) stuck++; }
            if (b3gdTestState(S[i].c.chrnum, NULL, NULL, NULL) == 11 || (B3GD_SHIFT_CHANGE && !strcmp(g_b3NpcRows[i].pad, "K1_guard1") && S[i].anim == A(52))) continue;   /* v8.6: in / after the shift change (rows swapped) */
            if (b3nLiveBeh(&g_b3NpcRows[i]) == B3N_POST && !inV8(&S[i]) && dist(&S[i], g_b3NpcRows[i].pad) > 41) { off++; printf("  off its pad: %s %.0f BG\n", g_b3NpcRows[i].pad, (double)dist(&S[i], g_b3NpcRows[i].pad)); }
        }
        CHECK(off == 0, "%s: every calm post on its pad", dn[d]);
        int alert = 0; for (int i = 0; i < NS; i++) alert += S[i].on && S[i].c.ailist == L(GAILIST_STANDARD_GUARD);
        printf("calm %-12s %2d figures, 240 s: max %d guards in a v8 walk / anim at once, %d alerted, alarm %d, W1 talk loop %d, radio asks %d / missing %d / quiet %d\n",
               dn[d], nfig, maxBusy, alert, g_alarm, talk, nradio[0], nradio[1], nradio[2]);
        CHECK(!alert && !g_alarm, "%s: a calm level stays calm", dn[d]);
        CHECK(talk, "%s: W1 talk loop runs", dn[d]);
        CHECK(stuck == 0, "%s: %d guards still walking a v8 path after 240 s", dn[d], stuck);
        CHECK(nradio[0] >= 1 && nradio[2] >= 1, "%s: radio check period (v8.1: Agent too)", dn[d]);
    }
    /* 2 grate open in W1 (Agent): W1 guards react, one lamp, no alarm, all calm again */
    {
        level(0); run(60);
        int g = -1; for (int i = 0; i < g_b3v8NGrates; i++) if (!strcmp(g_b3v8Grates[i].name, "W1_grate_obs")) g = i;
        b3gdOnGrateOpen(g); b3gdOnGrateOpen(g);
        int t1 = isStock(&byPad("W1_talk1")->c), t2 = isStock(&byPad("W1_talk2")->c);
        run(2);
        int react = !isStock(&byPad("W1_talk1")->c) + !isStock(&byPad("W1_talk2")->c);
        run(25 * 60);
        int back = isStock(&byPad("W1_talk1")->c) && isStock(&byPad("W1_talk2")->c) && calmList(byPad("W1_talk1"));
        printf("grate W1_grate_obs (Agent): %d of the W1 posts react (lists before %d/%d), lamp calls %d, alarm %d, back calm after 25 s %d, W1_talk1 %.0f BG from its pad\n",
               react, t1, t2, nflash, g_alarm, back, (double)dist(byPad("W1_talk1"), "W1_talk1"));
        CHECK(react == 2 && nflash == 1 && !g_alarm && back && dist(byPad("W1_talk1"), "W1_talk1") < 41, "grate: react, one lamp, no alarm, back on the pad");
    }
    /* 2b SA: the W1 pair splits (7.6): one checks (lamp), one secures at its post */
    {
        level(1); run(60);
        int g = -1; for (int i = 0; i < g_b3v8NGrates; i++) if (!strcmp(g_b3v8Grates[i].name, "W1_grate_obs")) g = i;
        Sim *a1 = byPad("W1_talk1"), *a2 = byPad("W1_talk2"); float m1 = 0, m2 = 0;
        b3gdOnGrateOpen(g);
        for (int t = 0; t < 20 * 60; t++) { run(1); if (dist(a1, "W1_talk1") > m1) m1 = dist(a1, "W1_talk1"); if (dist(a2, "W1_talk2") > m2) m2 = dist(a2, "W1_talk2"); }
        printf("grate W1 (SA): W1_talk1 max %.0f BG off its pad, W1_talk2 max %.0f BG (one secures)\n", (double)m1, (double)m2);
        CHECK((m1 < 1) != (m2 < 1), "7.6: exactly one of the pair stays");
    }
    /* 3 body + colleague (Agent): W1_talk2 dies, W1_talk1 finds him, fetches W1_round1, all calm again */
    {
        level(0); run(60);
        Sim *v = byPad("W1_talk2"); kill(v);
        run(40);
        Sim *f = byPad("W1_talk1"); int finds = !isStock(&f->c);
        run(40 * 60);
        if (!isStock(&f->c)) dump("finder", f);
        printf("body W1_talk2 (Agent): finder W1_talk1 busy %d, alarm %d, finder back calm %d, W1_round1 calm list %d\n", finds, g_alarm, isStock(&f->c) && calmList(f), calmList(byPad("W1_round1")));
        CHECK(finds && !g_alarm && isStock(&f->c) && calmList(f), "body: found, no siren on Agent, back calm");
    }
    /* 4 body + nobody near (00): the finder runs to the alarm */
    {
        int done = 0;
        for (int r = 0; r < g_b3NpcNRows && !done; r++) {
            level(2); run(60);
            if (!S[r].on || b3nLiveBeh(&g_b3NpcRows[r]) != B3N_POST || !walker(r) || g_b3NpcRows[r].alarm) continue;
            int other = 0, vict = -1;
            for (int k = 0; k < NS; k++) {
                if (!S[k].on || k == r) continue;
                float dx = S[k].p.pos.x - S[r].p.pos.x, dz = S[k].p.pos.z - S[r].p.pos.z;
                if (sqrtf(dx * dx + dz * dz) < 16 * 53.93f && (S[k].p.pos.y - S[r].p.pos.y) * (S[k].p.pos.y - S[r].p.pos.y) < 120 * 120) other += walker(k) || b3nLiveBeh(&g_b3NpcRows[k]) == B3N_PATROL;
                else if (vict < 0 && !walker(k) && b3nLiveType(&g_b3NpcRows[k]) != B3N_ZIV) vict = k;
            }
            if (other || vict < 0) continue;
            kill(&S[vict]); S[vict].p.pos = S[r].p.pos; S[vict].p.pos.x += 100; S[vict].st.room = S[r].st.room;   /* the body lies 2 m from it */
            run(60 * 60);
            printf("body (00): finder %s alone (body of %s carried next to it) -> alarm %d\n", g_b3NpcRows[r].pad, g_b3NpcRows[vict].pad, g_alarm);
            CHECK(g_alarm, "00: lonely finder runs to the alarm");
            done = 1;
        }
        CHECK(done, "00 siren scenario found a lonely post");
    }
    /* 5 radio check (SA): a far post dies unseen; after the round someone goes to look */
    {
        level(1); run(60);
        int vr = -1;
        for (int r = 0; r < g_b3NpcNRows; r++) if (S[r].on && b3v8Row(r)->radioAsk && strcmp(g_b3NpcRows[r].room, "M7") && strcmp(g_b3NpcRows[r].room, "W1")) { vr = r; break; }
        Sim *v = &S[vr]; kill(v);
        v->p.pos.y += 5000; v->st.room = 0;   /* nobody sees it: lifted out of every room */
        int sent = 0;
        for (int k = 0; k < 260 * 60; k++) { run(1); for (int i = 0; i < NS; i++) if (S[i].on && i != vr && S[i].c.actiontype != ACT_DEAD && dist(&S[i], g_b3NpcRows[vr].pad) < 100) sent = 1; }
        printf("radio (SA): %s dead unseen -> no-answer %d, a guard went to its post %d, alarm %d\n", g_b3NpcRows[vr].pad, nradio[1], sent > 0, g_alarm);
        CHECK(nradio[1] == 1 && !g_alarm, "radio: one no-answer, no alarm");
        run(60 * 60);
        CHECK(sent && searching() == 0, "radio: someone looked, everybody calm again (searching %d)", searching());
    }
    /* 6 Bond seen mid-search: alert at once */
    {
        level(3); run(60);
        int g = -1; for (int i = 0; i < g_b3v8NGrates; i++) if (!strcmp(g_b3v8Grates[i].name, "W1_grate_obs")) g = i;
        b3gdOnGrateOpen(g); run(30);
        Sim *s = byPad("W1_talk2"); s->sight = 1; run(2);
        printf("sight mid-search (007): W1_talk2 stock list %d (STANDARD %d)\n", isStock(&s->c), s->c.ailist == L(GAILIST_STANDARD_GUARD));
        /* v8.4 (-DB3GD_ANIM_COUNT=76): W1_talk2 secures the grate with HEAD_TURN 75 (the grate fell to his side); a sight breaks
         * it only at its next clean frame (f59..71), then the fight - the Animation Bot's break rule */
        int ht = s->anim == A(75) && s->c.actiontype == ACT_ANIM; float hf = s->frame; int waited = 0;
        while (ht && s->c.ailist != L(GAILIST_STANDARD_GUARD) && waited < 120) { run(1); hf = s->frame; waited++; }   /* the frame of the breaking tick */
        if (ht) printf("sight mid-search (007, HEAD_TURN 75 running): STANDARD after %d ticks, broke at f%.0f\n", waited, (double)hf);
        CHECK(s->c.ailist == L(GAILIST_STANDARD_GUARD) && (!ht || hf >= 59.0f), "sight: STANDARD_GUARD at once (v8.4: at the next clean frame of 75)");
        Sim *t = byPad("W1_talk1"); t->sight = 1; run(2);
        CHECK(t->c.ailist == L(GAILIST_SIMPLE_GUARD_ALARM_RAISER), "sight: the Melder raises its alarm");
    }
    /* 7 dark room (00): vision drops, comes back */
    {
        level(2); run(60);
        Sim *s = byPad("W1_round1"); float v0 = s->c.visionrange;
        darkRoom = s->st.room; run(31); float v1 = s->c.visionrange;
        darkRoom = -1; run(40 * 60); float v2 = s->c.visionrange;
        printf("dark (00): W1_round1 vision %.0f -> %.0f -> %.0f\n", (double)v0, (double)v1, (double)v2);
        CHECK(v1 < v0 && v2 == v0, "dark: vision x0.5 and back");
    }
    /* 8 danger: a grenade at the feet of W1_talk2 -> runs off, comes back */
    {
        level(0); run(60);
        Sim *s = byPad("W1_talk2"); dangerRoom = s->st.room; dangerPos[0] = s->p.pos.x; dangerPos[1] = s->p.pos.y; dangerPos[2] = s->p.pos.z + 10;
        run(31); float away = dist(s, "W1_talk2"); int fl = inV8(s);
        if (!fl) dump("danger", s);
        dangerRoom = -1; run(30 * 60);
        printf("danger (Agent): W1_talk2 flees %d, back on its pad %d\n", fl, dist(s, "W1_talk2") < 41);
        CHECK(fl && dist(s, "W1_talk2") < 41, "danger: flee and back (%.0f)", (double)away);
    }
    /* 9 007 cover + dodge: alerted guards, Bond aims; at most 2 dodges, covers only once each */
    {
        level(3); run(60);
        Sim *s = byPad("W1_talk2"); s->sight = 1; run(2); s->sight = 0;
        aimAt = s->c.chrnum; bond.pos = s->p.pos; bond.pos.z += 300;
        run(60 * 60);
        printf("007 dodge: W1_talk2 dodged %d times in 60 s of aiming (max 2)\n", ndodge);
        CHECK(ndodge <= 2, "dodge max 2");
        int covers = 0, starts = 0, fought = 1;
        for (int cv = 0; cv < g_b3v8NCovers; cv++) for (int k = 0; k < 6; k++) {
            level(3); run(60 + k * 7);
            int cp = portBunker3PadByName(g_b3v8Covers[cv].pad), seen = 0, kneel[NS] = { 0 };
            bond.pos = P[cp].pos; bond.pos.x += P[cp].look.x * 400; bond.pos.z += P[cp].look.z * 400;
            for (int i = 0; i < NS; i++) if (S[i].on) S[i].sight = 1;
            run(2); for (int i = 0; i < NS; i++) S[i].sight = 0;
            starts++;
            for (int t = 0; t < 12 * 60; t++) { run(1); for (int i = 0; i < NS; i++) if (S[i].on && S[i].c.actiontype == ACT_KNEEL) { kneel[i] = 1; seen = 1; } }
            for (int i = 0; i < NS; i++) if (kneel[i]) { covers++; fought &= S[i].c.ailist == L(GAILIST_STANDARD_GUARD) || S[i].c.ailist == L(GAILIST_SIMPLE_GUARD_ALARM_RAISER); }
            (void)seen;
        }
        printf("007 cover: %d guards took a cover over %d alerted starts (7 covers x 6), all back on the stock fight list %d\n", covers, starts, fought);
        CHECK(covers > 0 && covers <= starts * g_b3v8NCovers && fought, "007 cover: happens, each cover once per level, ends in the fight");
        level(2); run(60); for (int i = 0; i < NS; i++) if (S[i].on) S[i].sight = 1; run(2); for (int i = 0; i < NS; i++) S[i].sight = 0; run(10 * 60);
        int c2 = 0; for (int i = 0; i < NS; i++) c2 += S[i].on && S[i].c.actiontype == ACT_KNEEL;
        CHECK(c2 == 0, "no cover below 007");
    }
    /* 9b v8.4 (designer 245c390): B3_cover_A1 moved behind the crate stack (406, 645), ~164 BG off A1_mg2's runtime spot. 007, Bond at
     * A1_grate_exit (in front of the cover): who runs there, gets there on the pad, the heavy keeps 2 guard widths to the runner */
    {
        int g = -1; for (int i = 0; i < g_b3v8NGrates; i++) if (!strcmp(g_b3v8Grates[i].name, "A1_grate_exit")) g = i;
        int cp = portBunker3PadByName("B3_cover_A1");
        int runs = 0, onPad = 0, hvyCover = 0; float minMg = 1e9f;
        for (int k = 0; k < 12 && g >= 0 && cp >= 0; k++) {
            level(3); run(60 + k * 7); Sim *mg = byPad("A1_mg2");
            bond.pos.x = g_b3v8Grates[g].c[0]; bond.pos.y = -420.0f; bond.pos.z = g_b3v8Grates[g].c[2];
            for (int i = 0; i < NS; i++) if (S[i].on && !strncmp(g_b3NpcRows[i].pad, "A1_", 3)) S[i].sight = 1;
            run(2); for (int i = 0; i < NS; i++) S[i].sight = 0;
            int ran[NS] = { 0 };
            for (int t = 0; t < 40 * 60; t++) {
                if (t % 60 == 0) for (int i = 0; i < NS; i++) S[i].sight = S[i].on && S[i].st.room == portBunker3RoomByKey("A1");   /* Bond stays in view of A1 */
                run(1);
                for (int i = 0; i < NS; i++) if (S[i].on) {
                    float dx = S[i].p.pos.x - P[cp].pos.x, dz = S[i].p.pos.z - P[cp].pos.z, dc = sqrtf(dx * dx + dz * dz);
                    if (S[i].c.actiontype == ACT_KNEEL && dc < 30.0f) {
                        if (!ran[i]) { ran[i] = 1; runs++; onPad += dc <= 1.0f; hvyCover += &S[i] == mg; }
                    }
                    if (ran[i] && mg && mg->on && &S[i] != mg) { float ex = S[i].p.pos.x - mg->p.pos.x, ez = S[i].p.pos.z - mg->p.pos.z, d = sqrtf(ex * ex + ez * ez); if (d < minMg) minMg = d; }
                }
            }
        }
        for (int i = 0; i < NS; i++) S[i].sight = 0;
        printf("v8.4 cover A1 (007, Bond at A1_grate_exit, 12 starts, 40 s): %d runs to B3_cover_A1, %d kneel on the pad, heavy took it %d, runner to A1_mg2 min %.1f BG\n",
               runs, onPad, hvyCover, (double)(runs ? minMg : 0.0f));
        /* A1's own 007 rows: A1_post1 is the Melder (runs to its alarm, no cover), A1_mg2 HVY (stays at the MG): the cover is only for
         * guards that come into A1 hostile. The pick itself: a walker at A1_hub, Bond at the grate -> B3_cover_A1 */
        int ka = -1; for (int i = 0; i < g_b3v8NCovers; i++) if (!strcmp(g_b3v8Covers[i].pad, "B3_cover_A1")) ka = i;
        int hub = portBunker3PadByName("A1_hub"), room = portBunker3RoomByKey("A1");
        s32 cr[16]; f32 cpos[16][3], clk[16][3]; u8 used[16] = { 0 }; int nc = g_b3v8NCovers < 16 ? g_b3v8NCovers : 16;
        for (int i = 0; i < nc; i++) { int pp = portBunker3PadByName(g_b3v8Covers[i].pad); cr[i] = portBunker3RoomByKey(g_b3v8Covers[i].room);
            cpos[i][0] = P[pp].pos.x; cpos[i][1] = P[pp].pos.y; cpos[i][2] = P[pp].pos.z; clk[i][0] = P[pp].look.x; clk[i][1] = 0; clk[i][2] = P[pp].look.z; }
        f32 gpos[3] = { P[hub].pos.x, P[hub].pos.y, P[hub].pos.z }, bpos[3] = { g_b3v8Grates[g].c[0], -420.0f, g_b3v8Grates[g].c[2] };
        s32 pick = b3v8CoverPick(3, room, cr, gpos, bpos, (const f32 (*)[3])cpos, (const f32 (*)[3])clk, used, nc, 0.0f);
        float mx = 570.0f - P[cp].pos.x, mz = 640.0f - P[cp].pos.z, dmg = sqrtf(mx * mx + mz * mz);   /* A1_mg2 runtime spot (PAD_MOVES) */
        printf("v8.4 cover A1 pick: walker at A1_hub, Bond at A1_grate_exit -> %s, cover to A1_mg2's runtime spot %.0f BG\n", pick >= 0 ? g_b3v8Covers[pick].pad : "none", (double)dmg);
        CHECK(!hvyCover && onPad == runs && (!runs || minMg >= 2.0f * 10.786f) && pick == ka && ka >= 0 && dmg >= 2.0f * 10.786f,
              "v8.4: B3_cover_A1 (245c390) picked from A1_hub with Bond at the grate, %.0f BG from the heavy, never the heavy's", (double)dmg);
    }
    /* 10 partner gone (SA): B1 pair? use the first live pair on SA */
    {
        level(2); run(60);
        int a = -1;
        for (int r = 0; r < g_b3NpcNRows; r++) if (S[r].on && b3v8Row(r)->pair >= 0 && b3v8Row(r)->pairFrom == 2 && S[b3v8Row(r)->pair].on && walker(r)) { a = r; break; }
        if (a >= 0) {
            int p = b3v8Row(a)->pair; kill(&S[p]); S[p].p.pos.y += 5000; S[p].st.room = 0;
            int went = 0; for (int t = 0; t < 25 * 60; t++) { run(1); went |= dist(&S[a], g_b3NpcRows[a].pad) > 41; }
            run(40 * 60);
            printf("partner (00): %s misses %s -> goes looking %d, back calm %d\n", g_b3NpcRows[a].pad, g_b3NpcRows[p].pad, went, isStock(&S[a].c));
            CHECK(went && isStock(&S[a].c), "partner: looks, then calm");
        } else printf("partner (00): no pair from SA outside W1\n");
    }
    /* 11 S3_smoker (00): the tower grate opens above it -> it smokes on (plan 3.4.1); it never leaves S3K */
    {
        level(2); run(60);
        int g = -1; for (int i = 0; i < g_b3v8NGrates; i++) if (!strcmp(g_b3v8Grates[i].name, "S3_grate_tower")) g = i;
        Sim *sm = byPad("S3_smoker"); b3gdOnGrateOpen(g); run(5); int r1 = inV8(sm);
        sm->sight = 1; run(2); sm->sight = 0; sm->p.pos = P[portBunker3PadByName("W2_T01")].pos; sm->st.room = (u8)kWPads[portBunker3PadByName("W2_T01")].room;
        run(40 * 60);
        printf("smoker (00): reacts to the tower grate %d, pushed out of S3K -> back home %d\n", r1, dist(sm, "S3_smoker") < 41);
        CHECK(!r1 && dist(sm, "S3_smoker") < 41, "smoker: ignores the tower grate, leash back into S3K");
    }
    /* 12 v8.1 K1 sleepers: with the bunk anims 52/53 (Animation Bot) they lie on the bunk pad and wake through BUNK_WAKE;
     * without them (Main's enum today) they stand at K1_sleeperN and fight at once */
    {
        level(0); run(60);
        int r = rowOf("K1_bunk1"); Sim *k = r >= 0 && S[r].on ? &S[r] : NULL;
        CHECK(k != NULL, "K1_bunk1 placed on Agent");
        if (k) {
            int lie = B3GD_ANIM_COUNT > 53;
            float dBunk = dist(k, "K1_bunk1"), dAlt = dist(k, g_b3NpcRows[r].alt);
            void *a0 = k->anim; int st0 = b3gdTestState(k->c.chrnum, NULL, NULL, NULL);
            k->heard = 1; run(2); k->heard = 0;
            int st1 = b3gdTestState(k->c.chrnum, NULL, NULL, NULL); void *a1 = k->anim;
            run(7 * 60);
            int st2 = b3gdTestState(k->c.chrnum, NULL, NULL, NULL);
            printf("sleeper (Agent, bunk anims %s): K1_bunk1 %.0f BG from its bunk pad, %.0f BG from %s; lie anim %d, heard -> state %d (wake anim %d) -> state %d\n",
                   lie ? "live" : "not merged", (double)dBunk, (double)dAlt, g_b3NpcRows[r].alt, a0 == A(52), st1, a1 == A(53), st2);
            if (lie) CHECK(dBunk < 1 && a0 == A(52) && st0 == 1 && st1 == 4 && a1 == A(53) && st2 == 5, "sleeper: lies in the bunk, BUNK_WAKE, then fights");
            else CHECK(dAlt < 1 && a0 != A(52) && st1 == 5, "sleeper fallback: stands at its K1_sleeper pad, fights at once");
        }
    }
    /* 13 v8.1 door trace (00): a door a colleague just used is no trace; the same open door after a quiet spell is */
    {
        level(2); run(20 * 60);
        Sim *s = byPad("W1_talk2"), *o = byPad("W1_round1");
        if (s && o) {
            int room = s->st.room, keep = o->st.room;
            o->st.room = (u8)(room == 1 ? 2 : 1); run(1); o->st.room = (u8)room; run(1);   /* a colleague crosses into the room */
            doorRoom = room; int early = 0;
            for (int t = 0; t < 10 * 60; t++) { run(1); early |= inV8(s) && dist(s, "W1_talk2") > 41; }
            /* v8.3: W1_round1 now really walks into W2 for its W2_coldcorner anchor (the walk ends on the pad), so it uses the
             * W1/W2 door about every 15 s and W1 is never quiet for 15 s: it leaves the level here (lifted out, unseen) */
            kill(o); o->p.pos.y += 5000; o->st.room = 0; keep = 0;
            int late = 0;   /* from the crossing on: quiet after 15 s, the scan may come at the next free calm tick */
            for (int t = 0; t < 50 * 60; t++) { run(1); late |= searching() > 0; }   /* idles (up to 45 s apart) may hold the scan */
            doorRoom = -1; o->st.room = (u8)keep; run(40 * 60);
            printf("door trace (00): door used by a colleague -> W1_talk2 searches %d; still open after %d s quiet -> a search %d\n", early, B3V8_DOOR_QUIET_SEC, late);
            CHECK(!early && late, "door trace: colleague's door ignored, the quiet open door is searched");
        }
    }
    /* ---------------- v8.3 */
    const int live = B3GD_ANIM_COUNT > 68;   /* the Animation Bot's 60-68 in the enum (the -DB3GD_ANIM_COUNT=69 build) */
    /* 14 one-shots at the own pad do not hold their last frame (CHECK_WATCH 29 via actAnim held: the post never idled again) */
    {
        level(3); run(5);
        int idles[NS] = { 0 }, prev[NS] = { 0 };
        for (int t = 0; t < 300 * 60; t++) {
            run(1);
            for (int i = 0; i < NS; i++) { s32 sub = 0; if (!S[i].on) continue; int st = b3gdTestState(S[i].c.chrnum, &sub, NULL, NULL); int on = st == 10 && sub == 1; idles[i] += on && !prev[i]; prev[i] = on; }
        }
        int held = 0, bored = 0, again = 0;
        for (int i = 0; i < NS; i++) {
            if (!S[i].on) continue;
            int st = b3gdTestState(S[i].c.chrnum, NULL, NULL, NULL);
            if (st == 1 && S[i].c.actiontype == ACT_ANIM && !S[i].loop && S[i].frame >= S[i].end) { held++; printf("  held last frame: %s\n", g_b3NpcRows[i].pad); }
            if (b3v8Row(i)->idle == B3V8_IDLE_BORED && b3nLiveBeh(&g_b3NpcRows[i]) == B3N_POST && !g_b3NpcRows[i].turnEvery) { bored++; again += idles[i] >= 3; }
        }
        printf("v8.3 own-pad idles (007, 300 s): %d calm posts hold a finished one-shot, %d of %d bored posts idled 3+ times\n", held, again, bored);
        CHECK(held == 0 && again == bored, "v8.3: one-shot idles end on the stock idle, every bored post keeps idling");
    }
    /* 15 anchors: the walk ends on the anchor pad, the guard shuffles the last 12 BG (stock walk stops short), then the
     * fitted anim (60 WORKBENCH G9 on 007, 63 COLD_CORNER W2 from W1_round1); LOCKER stays stock (Main's door prop) */
    for (int blocked = 0; blocked < 2; blocked++) {
        level(3); run(5); shortStop = 12.0f; fitBlocked = blocked;
        int n = 0, bad = 0, wb = 0, cold = 0, lock = 0, rum = 0, rumLoop = 0, prevSub[NS] = { 0 }, inA[NS] = { 0 }, maxA = 0;
        for (int t = 0; t < 900 * 60; t++) {
            run(1);
            for (int i = 0; i < NS; i++) {
                s32 sub = 0; if (!S[i].on) continue;
                int st = b3gdTestState(S[i].c.chrnum, &sub, NULL, NULL);
                if (st == 10 && sub == 14 && prevSub[i] != 14) {
                    n++;
                    const B3V8Row *x = b3v8Row(i); float best = 1e9f; int kind = 0;
                    for (int a = 0; a < x->nanchor; a++) { float dd = dist(&S[i], x->anchor[a].anchor); if (dd < best) { best = dd; kind = x->anchor[a].idle; } }
                    int fitted = S[i].c.actiontype == ACT_ANIM && (S[i].anim == A(60) || S[i].anim == A(63) || S[i].anim == A(61) || S[i].anim == A(28));
                    /* v28.3 (Main): LOCKER_OPEN plays with the root B3V8_LOCKER_BACK_BG behind W1_locker (gen_b3idle LK_OFF) */
                    float off = S[i].anim == A(61) ? best - B3V8_LOCKER_BACK_BG : best; if (off < 0.0f) off = -off;
                    if (fitted && off > 1.0f) { bad++; printf("  fitted anchor anim %.1f BG off the pad (%s)\n", (double)best, g_b3NpcRows[i].pad); }
                    wb += S[i].anim == A(60); cold += S[i].anim == A(63); lock += S[i].anim == A(61);
                    if (kind == B3V8_IDLE_WORKBENCH && S[i].anim == A(60) && !S[i].loop) bad++;
                }
                if (S[i].anim == A(62) && S[i].c.actiontype == ACT_ANIM) { rum++; rumLoop += S[i].loop != 0; }   /* v28.3: RUMMAGE, looped */
                prevSub[i] = st == 10 ? sub : 0;
                inA[i] = st == 10 && (sub == 14 || sub == 15) ? inA[i] + 1 : 0; if (inA[i] > maxA) maxA = inA[i];
            }
        }
        int stuck = maxA > 11 * 60 ? 100 : 0;   /* an anchor (fit + anim) never runs longer than its 10 s cap */
        printf("v8.3 anchors (007, 15 min, stock walk 12 BG short, floor %s): %d anchor stops, %d fitted anims off the spot, WORKBENCH %d, COLD_CORNER %d, LOCKER %d, longest anchor %.1f s\n",
               blocked ? "blocked" : "free", n, bad, wb, cold, lock, maxA / 60.0);
        if (B3GD_LOCKER_DOOR) printf("v28.3 locker (B3GD_LOCKER_DOOR 1): LOCKER_OPEN %d, RUMMAGE ticks %d (looped %d)\n", lock, rum, rumLoop);
        if (!blocked) CHECK(n > 0 && !bad && (live ? wb > 0 && cold > 0 : !wb && !cold) && (B3GD_LOCKER_DOOR && live ? lock > 0 && rum > 0 && rumLoop == rum : !lock) && stuck < 100,
                            "v8.3: anchors on the fitted spot, 60/63 %s, LOCKER %s", live ? "played" : "stock", B3GD_LOCKER_DOOR && live ? "OPEN -> RUMMAGE (looped), Main's door" : "off");
        else CHECK(n > 0 && !wb && !cold && !lock && stuck < 100, "v8.3: fit blocked -> stock pose, the round goes on");
    }
    /* 16 S3_smoker (00): SMOKE_IDLE 54 loops, no COLD_CORNER break (warm exhaust chimney), stays on its pad */
    {
        level(2); run(5);
        Sim *sm = byPad("S3_smoker"); int seq[8], ns = 0; void *last = NULL;
        for (int t = 0; t < 60 * 60 && sm; t++) { run(1); if (sm->anim != last && sm->c.actiontype == ACT_ANIM) { last = sm->anim; if (ns < 8) seq[ns++] = last == A(54) || (B3GD_SMOKE_LEAN && last == A(76)) ? 54 : last == A(63) ? 63 : -1;   /* v8.5: the lean 76 counts as smoking */ } }
        int ok54 = ns > 0 && seq[0] == 54, cold = 0;
        for (int k = 0; k < ns; k++) cold += seq[k] == 63;
        printf("v8.3 smoker (00, 60 s): anim sequence");
        for (int k = 0; k < ns; k++) printf(" %d", seq[k]);
        printf(" (cold breaks %d), %.0f BG from its pad\n", cold, sm ? (double)dist(sm, "S3_smoker") : -1.0);
        CHECK(ok54 && cold == 0 && dist(sm, "S3_smoker") < 1, "v8.3.1: smoker smokes (54 loops, no COLD_CORNER break)");
    }
    /* 16b v8.5 SMOKE_LEAN 76 (gated): on -> S3_smoker leans (76, looped, on its pad, live look); wrong frame count -> 54 */
    {
        int loops76 = simLoops[76]; level(2); run(5);
        Sim *sm = byPad("S3_smoker"); int got = -1;
        for (int t = 0; t < 20 * 60 && sm && got < 0; t++) { run(1); if (sm->c.actiontype == ACT_ANIM) got = sm->anim == A(76) ? 76 : sm->anim == A(54) ? 54 : -1; }
        if (sm && sm->anim == A(76) && sm->c.actiontype == ACT_ANIM) for (int t = 0; t < 30 * 60; t++) run(1);   /* still leaning after 30 s, no freeze */
        int still = sm && sm->anim == A(76) && sm->c.actiontype == ACT_ANIM;
        u16 keep = simAnim[76].unk04; simAnim[76].unk04 = (u16)(keep + 1);
        level(2); run(5); sm = byPad("S3_smoker"); int got2 = -1;
        for (int t = 0; t < 20 * 60 && sm && got2 < 0; t++) { run(1); if (sm->c.actiontype == ACT_ANIM) got2 = sm->anim == A(76) ? 76 : sm->anim == A(54) ? 54 : -1; }
        simAnim[76].unk04 = keep;
        printf("v8.5 smoke lean (B3GD_SMOKE_LEAN %d): first anim %d (looped %d), with a wrong frame count %d, %.0f BG from its pad\n", B3GD_SMOKE_LEAN, got, simLoops[76] - loops76, got2, sm ? (double)dist(sm, "S3_smoker") : -1.0);
        if (B3GD_SMOKE_LEAN && B3GD_ANIM_COUNT > 76) CHECK(got == 76 && still && simLoops[76] > loops76 && got2 == 54 && dist(sm, "S3_smoker") < 1, "v8.5: smoker leans on the crate (76 looped), fail closed on another frame count");
        else CHECK(got == 54 && got2 == 54, "v8.5: SMOKE_LEAN off -> 54 as before");
    }
    /* 17 B1_maptable (00): MAPTABLE 64 loop on its pad */
    {
        level(2); run(5 * 60);
        Sim *m = byPad("B1_maptable");
        int on = m && m->anim == A(64) && m->c.actiontype == ACT_ANIM && m->loop;
        printf("v8.3 B1_maptable (00): MAPTABLE loop %d (%.0f BG from its pad)\n", on, m ? (double)dist(m, "B1_maptable") : -1.0);
        CHECK(m && (live ? on : !on), "v8.3: B1_maptable %s", live ? "studies the map (64)" : "stock idles (64 not live)");
    }
    /* 18 radio check (SA): M7_post1 puts the hand to the earpiece (66) and is back on the stock idle afterwards */
    {
        level(1); run(5);
        Sim *rm = byPad("M7_post1"); int ear = 0, t0 = -1, backStand = 0;
        for (int t = 0; t < 200 * 60 && rm; t++) {
            run(1);
            if (!ear && rm->anim == A(66) && rm->c.actiontype == ACT_ANIM) { ear = 1; t0 = t; }
            if (ear && t == t0 + 10 * 60) backStand = rm->c.actiontype == ACT_STAND && b3gdTestState(rm->c.chrnum, NULL, NULL, NULL) == 1;
        }
        printf("v8.3 radio (SA): asks %d, M7_post1 RADIO_EAR %d, back on the stock idle 10 s later %d\n", nradio[0], ear, backStand);
        CHECK(nradio[0] >= 1 && (live ? ear && backStand : !ear), "v8.3: radio ear %s", live ? "at the round start, then stock idle" : "off (66 not live)");
    }
    /* 19 body: a finder whose nearest colleague (within 15 m, same floor) is in the next room - so he did not see the
     * body himself - runs over and waves him over (BECKON 65); the colleague stops, waits for the wave, then goes */
    {
        int found = 0;
        for (int d = 0; d < 4 && !found; d++) for (int f = 0; f < g_b3NpcNRows && !found; f++) {
            level(d); run(60);
            if (!S[f].on || !walker(f) || b3nLiveBeh(&g_b3NpcRows[f]) != B3N_POST) continue;
            int v = -1, m = -1; float bm = 15 * 53.93f;
            for (int k = 0; k < NS; k++) {
                if (!S[k].on || k == f || b3nLiveType(&g_b3NpcRows[k]) == B3N_ZIV) continue;
                float dx = S[k].p.pos.x - S[f].p.pos.x, dz = S[k].p.pos.z - S[f].p.pos.z, dd = sqrtf(dx * dx + dz * dz), dy = S[k].p.pos.y - S[f].p.pos.y;
                if (S[k].st.room == S[f].st.room) { if (v < 0 && dd < 8 * 53.93f) v = k; else if (dd < 10 * 53.93f) { v = -2; break; } }   /* only the victim in the finder's room */
                else if (walker(k) && b3nLiveBeh(&g_b3NpcRows[k]) == B3N_POST && dy * dy < 100 * 100 && dd < bm) { bm = dd; m = k; }
            }
            if (v < 0 || m < 0) continue;
            found = 1;
            Sim *fs = &S[f], *ms = &S[m]; kill(&S[v]);
            int beck = 0, tb = -1, fetched = 0; coord3d mp = { 0 }; float moved = 0, later = 0;
            for (int t = 0; t < 40 * 60; t++) {
                run(1);
                if (!beck && fs->anim == A(65) && fs->c.actiontype == ACT_ANIM) { beck = 1; tb = t; mp = ms->p.pos; }
                if (beck && t == tb + 80) moved = sqrtf((ms->p.pos.x - mp.x) * (ms->p.pos.x - mp.x) + (ms->p.pos.z - mp.z) * (ms->p.pos.z - mp.z));
                if (beck && t == tb + 6 * 60) later = sqrtf((ms->p.pos.x - mp.x) * (ms->p.pos.x - mp.x) + (ms->p.pos.z - mp.z) * (ms->p.pos.z - mp.z));
                fetched |= inV8(ms) && dist(ms, g_b3NpcRows[m].pad) > 20;
            }
            run(40 * 60);
            printf("v8.3 body (%s): %s finds %s, colleague %s next door (%.1f m): BECKON %d, colleague moved %.0f BG during the wave, %.0f BG after 6 s, went %d, alarm %d, both calm %d\n",
                   dn[d], g_b3NpcRows[f].pad, g_b3NpcRows[v].pad, g_b3NpcRows[m].pad, (double)(bm / 53.93f), beck, (double)moved, (double)later, fetched, g_alarm, isStock(&fs->c) && isStock(&ms->c));
            CHECK(fetched && (live ? beck && moved < 1 && later > 30 : !beck) && isStock(&fs->c) && isStock(&ms->c), "v8.3: %s", live ? "beckon, the colleague waits, then goes" : "no beckon (65 not live), colleague fetched as v8.2");
        }
        CHECK(found, "v8.3: fetch scenario found");
    }
    /* 20 sitters sit again only on their seat: fit free -> sits on the seat; fit blocked (stock walk 12 BG short) -> stands */
    {
        int done = 0;
        for (int blocked = 0; blocked < 2; blocked++) for (int r = 0; r < g_b3NpcNRows && done <= blocked; r++) {
            if (b3nLiveBeh(&g_b3NpcRows[r]) != B3N_SIT) continue;
            int g = -1; for (int i = 0; i < g_b3v8NGrates; i++) if (!strcmp(g_b3v8Grates[i].room, g_b3NpcRows[r].room) && g_b3v8Grates[i].searchWp) g = i;
            if (g < 0) continue;
            level(3); run(60); if (!S[r].on) continue;
            shortStop = 12.0f; fitBlocked = blocked;
            b3gdOnGrateOpen(g);
            int left = 0; for (int t = 0; t < 40 * 60; t++) { run(1); left |= dist(&S[r], g_b3NpcRows[r].pad) > 20; }
            int st = b3gdTestState(S[r].c.chrnum, NULL, NULL, NULL); float dd = dist(&S[r], g_b3NpcRows[r].pad);
            printf("v8.3 sitter %s (007, grate %s, floor %s): left the seat %d, now state %d, %.1f BG from the seat\n", g_b3NpcRows[r].pad, g_b3v8Grates[g].name, blocked ? "blocked" : "free", left, st, (double)dd);
            if (!left) continue;
            if (!blocked) CHECK(st == 3 && dd <= 1.0f, "v8.3: sitter back on the seat, sits");
            else CHECK(st == 1 && dd > 1.0f, "v8.3: sitter cannot reach the seat: stands, no sitting in the air");
            done++;
        }
        CHECK(done == 2, "v8.3: sitter scenario found (%d)", done);
    }
    /* 21 v8.3.2 pad moves (Main order): A1_mg2 (00+) spawns on (570, 640), not on the designer spot (558.4, 631.9); the leash
     * brings him back there; >= 165 BG floor distance to A1_grate_exit; A1_guard1 (no row) moved too; restart = no double move */
    {
        int mg = portBunker3PadByName("A1_mg2"), g1 = portBunker3PadByName("A1_guard1"), ge = -1;
        for (int i = 0; i < g_b3v8NGrates; i++) if (!strcmp(g_b3v8Grates[i].name, "A1_grate_exit")) ge = i;
        level(2); run(5);
        Sim *h = byPad("A1_mg2");
        float ex = ge >= 0 ? g_b3v8Grates[ge].c[0] : 0, ez = ge >= 0 ? g_b3v8Grates[ge].c[2] : 0;
        float hd = h ? sqrtf((h->p.pos.x - ex) * (h->p.pos.x - ex) + (h->p.pos.z - ez) * (h->p.pos.z - ez)) : 0;
        float gd = sqrtf((P[g1].pos.x - ex) * (P[g1].pos.x - ex) + (P[g1].pos.z - ez) * (P[g1].pos.z - ez));
        printf("v8.3.2 pad moves (00): A1_mg2 spawns at (%.1f, %.1f), %.1f BG (floor) from A1_grate_exit; A1_guard1 pad (%.1f, %.1f) %.1f BG\n",
               h ? (double)h->p.pos.x : -1.0, h ? (double)h->p.pos.z : -1.0, (double)hd, (double)P[g1].pos.x, (double)P[g1].pos.z, (double)gd);
        CHECK(h && fabsf(h->p.pos.x - 570.0f) < 0.01f && fabsf(h->p.pos.z - 640.0f) < 0.01f && fabsf(P[mg].pos.x - 570.0f) < 0.01f && hd >= 165.0f && gd >= 165.0f && ge >= 0,
              "v8.3.2: A1_mg2 / A1_guard1 on their new spots, >= 165 BG from the A1 exit");
        /* the heavy leaves its MG (stock alert) and is leashed home: home = the moved pad */
        if (h) {
            h->c.ailist = L(GAILIST_STANDARD_GUARD); b3gdTick(T);
            h->p.pos.x = 820.0f; h->p.pos.z = 640.0f; h->st.room = (u8)roomAt(&h->p.pos);   /* out in A2 (lamps L115/L116) */
            int back = 0, room0 = h->st.room; for (int t = 0; t < 60 * 60; t++) { run(1); if (dist(h, "A1_mg2") < 1.0f) back = 1; }
            printf("v8.3.2 pad moves: A1_mg2 out in room %d, leashed back onto (570, 640): %d\n", room0, back);
            CHECK(back, "v8.3.2: the heavy's home is the moved pad");
        }
        level(2); run(5); h = byPad("A1_mg2");
        CHECK(h && fabsf(h->p.pos.x - 570.0f) < 0.01f, "v8.3.2: second level start keeps the moved spot (no double move)");
    }
    /* 22 v8.3.2 lighter pair W1_talk1 (giver, 67) / W1_talk2 (taker, 68), every difficulty: the taker walks to
     * W1_lightgive_taker (stock walk 12 BG short -> shuffle), faces -Z, both start in the same tick, both back calm on their pads */
    for (int d = 0; d < 4; d++) {
        level(d); shortStop = 12.0f;
        Sim *gv = byPad("W1_talk1"), *tk = byPad("W1_talk2");
        int sp = portBunker3PadByName("W1_lightgive_taker");
        int tg = -1, tt = -1, onSpot = 0, gOn = 0, ended = 0; float tkd = 99, gyaw = 9, tyaw = 9;
        for (int t = 0; t < 160 * 60 && gv && tk; t++) {
            run(1);
            if (tg < 0 && gv->anim == A(67) && gv->c.actiontype == ACT_ANIM) { tg = t; gOn = dist(gv, "W1_talk1") < 1.0f; gyaw = gv->yaw; }
            if (tt < 0 && tk->anim == A(68) && tk->c.actiontype == ACT_ANIM) {
                tt = t; tkd = dist(tk, "W1_lightgive_taker"); onSpot = tkd <= 1.0f; tyaw = tk->yaw;
            }
            if (tt >= 0 && t == tt + 30 * 60) ended = isStock(&gv->c) && isStock(&tk->c) && dist(gv, "W1_talk1") < 1.0f && dist(tk, "W1_talk2") < 41.0f;
        }
        (void)sp;
        printf("v8.3.2 lighter (%s): GIVE 67 at %.1f s, TAKE 68 at %.1f s, taker %.1f BG from the spot, yaw giver %.2f taker %.2f, both calm on their pads after %d\n",
               dn[d], tg / 60.0, tt / 60.0, (double)tkd, (double)gyaw, (double)tyaw, ended);
        if (live) CHECK(tg >= 0 && tg == tt && gOn && onSpot && fabsf(gyaw) < 0.01f && fabsf(fabsf(tyaw) - 3.14159f) < 0.01f && ended && !g_alarm,
                        "v8.3.2 %s: lighter pair in sync on the fitted spot, then calm", dn[d]);
        else CHECK(tg < 0 && tt < 0 && dist(tk, "W1_talk2") < 1.0f, "v8.3.2 %s: lighter inert without 67/68 (taker stays)", dn[d]);
        shortStop = 0;
    }
    /* 23 v8.3.2 lighter break-offs (007): Bond seen by the taker on the way / during the anim, a body in W1, the alarm, the spot
     * blocked: the pair stops at once, no stuck guard, the other one back calm (or fighting when it noticed too) */
    if (live) {
        static const char *const why[5] = { "taker sees Bond on the way", "giver sees Bond during the anim", "body in W1", "alarm", "spot blocked" };
        for (int k = 0; k < 5; k++) {
            level(3);
            Sim *gv = byPad("W1_talk1"), *tk = byPad("W1_talk2"), *rd = byPad("W1_round1");
            if (k == 4) shortStop = 12.0f;
            int started = 0, played = 0, hit = 0;
            for (int t = 0; t < 150 * 60 && !hit; t++) {
                run(1);
                if (!started && inV8(tk) && dist(tk, "W1_talk2") > 3.0f) started = t;
                if (tk->anim == A(68) && tk->c.actiontype == ACT_ANIM) played = 1;
                if (k == 0 && started && t == started + 20) { tk->sight = 1; hit = 1; }
                if (k == 1 && played) { gv->sight = 1; hit = 1; }
                if (k == 2 && started && t == started + 20 && rd) { kill(rd); rd->p.pos = gv->p.pos; rd->p.pos.x += 100; rd->st = gv->st; hit = 1; }
                if (k == 3 && started && t == started + 20) { g_alarm = 1; hit = 1; }
                if (k == 4 && started) { fitBlocked = 1; hit = 1; }
            }
            int sawPlay = 0;
            for (int t = 0; t < 40 * 60; t++) { run(1); if (tk->anim == A(68) && tk->c.actiontype == ACT_ANIM && k != 1) sawPlay = 1; }
            tk->sight = gv->sight = 0; fitBlocked = 0; shortStop = 0;
            int gs = b3gdTestState(gv->c.chrnum, NULL, NULL, NULL), ts = b3gdTestState(tk->c.chrnum, NULL, NULL, NULL), sub = -1, sub2 = -1;
            b3gdTestState(gv->c.chrnum, &sub, NULL, NULL); b3gdTestState(tk->c.chrnum, &sub2, NULL, NULL);
            int noLight = sub < 17 && sub2 < 17;   /* V8_LWAIT = 17 */
            printf("v8.3.2 lighter break-off (%s): started %d, then 68 played %d, giver state %d/%d, taker state %d/%d, alarm %d\n", why[k], started > 0, sawPlay, gs, sub, ts, sub2, g_alarm);
            CHECK(started && noLight && (k == 1 || !sawPlay) && (k == 0 ? ts == 5 : 1) && (k == 1 ? gs == 5 : 1) &&
                  (k == 2 || k == 4 ? dist(tk, "W1_talk2") < 41.0f || ts == 10 : 1), "v8.3.2: lighter stops (%s)", why[k]);
        }
    }
    /* ---------------- v8.4: Animation Bot 69-75 (bound in the -DB3GD_ANIM_COUNT=76 build; inert below) */
    const int live84 = B3GD_ANIM_COUNT > 75;
    if (!live84) {   /* inert: none of 69..75 was ever started, the limp getter says "Main's choice" */
        int any = 0; for (int i = 69; i <= 75; i++) any += simStarts[i];
        level(1); run(5); Sim *w = byPad("W1_round1"); b3gdOnChrHit(&w->c, HIT_LEFT_LEG); int f = 9;
        printf("v8.4 inert (ids < 76): starts of 69..75 %d, limp getter %d\n", any, b3gdMoveAnim(&w->c, 0, &f));
        CHECK(!any && b3gdMoveAnim(&w->c, 0, &f) == -1 && f == 0, "v8.4: 69..75 inert until they are in Main's enum");
    }
    /* 24 FLASHLIGHT_UP 70: grate open (every difficulty, W1 / M7 / A1): the lamp guard walks from the search point to the
     * grate's lamp spot, plays 70 (loop) with the cone, one pass, then the old search (look, suspicious, back); no alarm */
    for (int d = 0; live84 && d < 4; d++) {
        static const char *const gn[4] = { "W1_grate_obs", "M7_grate_exit", "A1_grate_exit", "G5_grate_exit" };   /* v8.5: + G5 (lamp spot over the waynet G5_T58 -> G5_A10) */
        for (int k = 0; k < 4; k++) {
            int g = -1; for (int i = 0; i < g_b3v8NGrates; i++) if (!strcmp(g_b3v8Grates[i].name, gn[k])) g = i;
            level(d); run(60);
            b3gdOnGrateOpen(g);
            Sim *lg = NULL; float spotd = 999, yawErr = 9; int t70 = -1, loops = 0, n70 = 0;
            for (int t = 0; t < 40 * 60; t++) {
                run(1);
                for (int i = 0; i < NS; i++) if (S[i].on && S[i].anim == A(70) && S[i].c.actiontype == ACT_ANIM) {
                    if (!lg) { lg = &S[i]; t70 = t; loops = S[i].loop;
                        float dx = lg->p.pos.x - g_b3v8Grates[g].lamp[0], dz = lg->p.pos.z - g_b3v8Grates[g].lamp[2]; spotd = sqrtf(dx * dx + dz * dz);
                        float want = g_b3v8Grates[g].lampYaw; yawErr = fabsf(remainderf(lg->yaw - want, 6.2831853f)); }
                    if (&S[i] != lg) n70++;
                }
            }
            s32 lsub = -1; if (lg) b3gdTestState(lg->c.chrnum, &lsub, NULL, NULL);
            int calm = lg && isStock(&lg->c) && (!inV8(lg) || lsub == 1);   /* or his own calm idle (M7_post1: RADIO_EAR 66 on SA) */
            if (lg && !calm) dump("lamp guard not calm", lg);
            printf("v8.4 lamp-up %-13s (%s): chr %d plays 70 at %.1f s, %.1f BG from the lamp spot, yaw off %.3f, loop %d, others %d, back calm %d, alarm %d\n",
                   gn[k], dn[d], lg ? lg->c.chrnum : -1, t70 / 60.0, (double)spotd, (double)yawErr, loops, n70, calm, g_alarm);
            if (!lg) { CHECK(k > 0, "v8.4 %s: the W1 lamp guard plays FLASHLIGHT_UP", dn[d]); continue; }   /* M7 / A1: not every difficulty has a searcher */
            CHECK(spotd <= 1.0f && yawErr < 0.01f && loops && !n70 && calm && !g_alarm && lampChr == lg->c.chrnum, "v8.4 %s %s: 70 on the lamp spot, generated facing (beam through the grate), one guard, then calm", dn[d], gn[k]);
        }
    }
    /* 24b 70 break: Bond seen mid-70 -> the fight at once (any frame is clean); course blocked -> the stock lamp as before */
    if (live84) {
        int g = -1; for (int i = 0; i < g_b3v8NGrates; i++) if (!strcmp(g_b3v8Grates[i].name, "M7_grate_exit")) g = i;
        level(3); run(60); b3gdOnGrateOpen(g);
        Sim *lg = NULL; int tb = -1, ta = -1;
        for (int t = 0; t < 30 * 60 && ta < 0; t++) {
            run(1);
            for (int i = 0; !lg && i < NS; i++) if (S[i].on && S[i].anim == A(70) && S[i].c.actiontype == ACT_ANIM) lg = &S[i];
            if (lg && tb < 0 && lg->frame >= 77) { tb = t; lg->sight = 1; }
            if (tb >= 0 && b3gdTestState(lg->c.chrnum, NULL, NULL, NULL) != 10) ta = t;   /* out of the reaction: the stock alert (Melder: alarm run) */
        }
        printf("v8.4 lamp-up break (007, M7): Bond seen at f77 -> STANDARD after %d ticks\n", ta - tb);
        CHECK(lg && ta >= 0 && ta - tb <= 2, "v8.4: 70 breaks at once on sight (any frame)");
        level(3); run(60); courseBlocked = 1; b3gdOnGrateOpen(g);
        int any70 = 0; for (int t = 0; t < 30 * 60; t++) { run(1); for (int i = 0; i < NS; i++) any70 |= S[i].on && S[i].anim == A(70); }
        printf("v8.4 lamp-up, course blocked (007, M7): 70 played %d, stock lamp calls %d\n", any70, nflash);
        CHECK(!any70 && nflash == 1, "v8.4: no course -> the stock lamp from the search point");
        courseBlocked = 0;
    }
    /* 25 AIM_UP 69: Bond crawls in the shaft above W1 (Main's b3hShaftNoise): the nearest quiet W1 guard aims up for one
     * loop, then suspicious and back; one per room per 20 s; Bond seen mid-aim -> the fight at once */
    for (int k = 0; live84 && k < 2; k++) {
        level(1); run(60);
        Sim *t1 = byPad("W1_talk1");
        shaftRoom = t1->st.room; shaftPos[0] = t1->p.pos.x + 20; shaftPos[1] = t1->p.pos.y + 180; shaftPos[2] = t1->p.pos.z;
        Sim *ag = NULL; int n69 = 0, back = -1, tb = -1, ta = -1, again = 0;
        for (int t = 0; t < 30 * 60; t++) {
            run(1);
            for (int i = 0; i < NS; i++) if (S[i].on && S[i].anim == A(69) && S[i].c.actiontype == ACT_ANIM) { if (!ag) ag = &S[i]; else if (&S[i] != ag) n69++; }
            if (k == 1 && ag && tb < 0 && ag->frame >= 40) { tb = t; ag->sight = 1; }
            if (tb >= 0 && ta < 0 && b3gdTestState(ag->c.chrnum, NULL, NULL, NULL) != 10) ta = t;
            if (ag && back < 0 && !inV8(ag) && isStock(&ag->c)) back = t;
            if (ag && back >= 0 && t < 19 * 60 && ag->anim == A(69) && ag->c.actiontype == ACT_ANIM) again = 1;
        }
        shaftRoom = -1;
        if (!k) {
            printf("v8.4 aim-up (SA, W1): chr %d (%s) aims up, others %d, back calm at %.1f s, again within 20 s %d, alarm %d\n",
                   ag ? ag->c.chrnum : -1, ag ? g_b3NpcRows[ag - S].pad : "-", n69, back / 60.0, again, g_alarm);
            CHECK(ag && !n69 && back > 0 && !again && !g_alarm && ag->loop, "v8.4: AIM_UP one guard, one loop, then calm");
        } else {
            printf("v8.4 aim-up break (SA): Bond seen at f40 -> STANDARD after %d ticks\n", ta - tb);
            CHECK(ag && ta >= 0 && ta - tb <= 2, "v8.4: 69 breaks at once on sight (any frame)");
        }
    }
    /* 26 LIMP 71: leg hits -> Main's move hook gets 71, flipped for the left leg; arm / chest -> Main's choice */
    if (live84) {
        static const int hp[4] = { HIT_LEFT_THIGH, HIT_RIGHT_FOOT, HIT_LEFT_ARM, HIT_CHEST };
        static const int wantA[4] = { 71, 71, -1, -1 }, wantF[4] = { 1, 0, 0, 0 };
        for (int k = 0; k < 4; k++) {
            level(1); run(60);
            Sim *w = byPad("W1_round1");
            b3gdOnChrHit(&w->c, hp[k]);
            int g = -1; for (int i = 0; i < g_b3v8NGrates; i++) if (!strcmp(g_b3v8Grates[i].name, "W1_grate_obs")) g = i;
            w->moveAnim = -9; b3gdOnGrateOpen(g); for (int t = 0; t < 10 * 60 && w->moveAnim == -9; t++) run(1);
            if (w->moveAnim == -9) { w->moveAnim = b3gdMoveAnim(&w->c, 0, &w->moveFlip); }
            printf("v8.4 limp: hit part %d -> walk anim %d flip %d\n", hp[k], w->moveAnim, w->moveFlip);
            CHECK(w->moveAnim == wantA[k] && w->moveFlip == wantF[k], "v8.4: limp by hit part %d", hp[k]);
        }
    }
    /* 27 SHOULDER_HOLD 72: left arm hit in the fight -> after the hit reaction, 2 loops, 3 one-handed shot cues per loop, then
     * the stock fight; right arm -> nothing; Bond comes close at f8 -> breaks only in the window f14-25 */
    for (int k = 0; live84 && k < 3; k++) {
        level(1); run(60);
        Sim *s = byPad("W1_talk1");
        s->c.ailist = L(GAILIST_STANDARD_GUARD); run(2);
        s->c.actiontype = ACT_ARGH; b3gdOnChrHit(&s->c, k == 1 ? HIT_RIGHT_ARM : HIT_LEFT_SHOULDER); run(20);
        int early = s->anim == A(72) && s->c.actiontype == ACT_ANIM;
        s->c.actiontype = ACT_STAND; ncue = 0;
        int started = 0, endT = -1, t0 = -1; float endF = -1;
        for (int t = 0; t < 10 * 60 && endT < 0; t++) {
            run(1);
            if (s->anim == A(72) && s->c.actiontype == ACT_ANIM) { if (!started) t0 = t; started = 1; }
            if (k == 2 && started && s->frame >= 8 && bond.pos.x > 9999) { bond.pos = s->p.pos; bond.pos.x += 50; }
            if (started && endT < 0 && s->c.ailist == L(GAILIST_STANDARD_GUARD)) { endT = t; endF = s->frame; }
        }
        int shots = 0; for (int i = 0; i < ncue; i++) shots += cueLog[i] == 7200 + B3V8_CUE_SHOT_1H;
        printf("v8.4 shoulder (%s): during the hit reaction %d, 72 played %d, %.1f s, shot cues %d, back to STANDARD at f%.0f\n",
               k == 1 ? "right arm" : k == 2 ? "left, Bond close at f8" : "left shoulder", early, started, (endT - t0) / 60.0, shots, (double)endF);
        if (k == 0) CHECK(!early && started && shots == 6 && endT >= 0, "v8.4: 72 after a left arm hit, 2 loops, 6 one-handed shots, then the fight");
        if (k == 1) CHECK(!started, "v8.4: right arm hit -> no 72 (stock)");
        if (k == 2) CHECK(started && endF >= 14 && endF <= 25.99f, "v8.4: 72 breaks only in its window f14-25");
        bond.pos.x = 99999;
    }
    /* 28 RELOAD 73: 120+ firing ticks, out of sight, Bond far: cues f14 / f43 / f49 in order, then the fight, counter reset;
     * in sight: stock; Bond seen at f20 -> goes on to f61; hit at f20 -> at once */
    for (int k = 0; live84 && k < 4; k++) {
        level(1); run(60);
        Sim *s = byPad("W1_talk1");
        s->c.ailist = L(GAILIST_STANDARD_GUARD); run(2);
        if (k == 1) s->sight = 1;
        s->c.actiontype = ACT_STAND;   /* fighting, not in the talk loop any more */
        s->c.firecount[0] = (u8)(s->c.firecount[0] + 70); s->c.firecount[1] = (u8)(s->c.firecount[1] + 60); ncue = 0;
        int started = 0, endT = -1, again = 0; float endF = -1;
        for (int t = 0; t < 8 * 60; t++) {
            run(1);
            int on = s->anim == A(73) && s->c.actiontype == ACT_ANIM;
            if (on) { started = 1; }
            if (k == 2 && on && s->frame >= 20 && !s->sight) s->sight = 1;
            if (k == 3 && on && s->frame >= 20) s->c.actiontype = ACT_ARGH;
            if (started && endT < 0 && s->c.ailist == L(GAILIST_STANDARD_GUARD)) { endT = t; endF = s->frame; }
            if (endT >= 0 && t > endT + 5 && on) again = 1;
        }
        s->sight = 0;
        printf("v8.4 reload (%s): 73 played %d, cues", k == 0 ? "out of sight" : k == 1 ? "in sight" : k == 2 ? "Bond seen at f20" : "hit at f20", started);
        for (int i = 0; i < ncue; i++) printf(" %d", cueLog[i]); printf(", back to STANDARD at f%.0f, reloaded again %d\n", (double)endF, again);
        if (k == 0) CHECK(started && ncue == 3 && cueLog[0] == 7300 + B3V8_CUE_MAG_OUT && cueLog[1] == 7300 + B3V8_CUE_MAG_IN && cueLog[2] == 7300 + B3V8_CUE_MAG_SLAP && endT >= 0 && !again,
                          "v8.4: reload out of sight with the 3 sound cues in order, then the fight, magazine full");
        if (k == 1) CHECK(!started, "v8.4: in sight no reload (stock fight)");
        if (k == 2) CHECK(started && endF >= 61 && ncue == 3, "v8.4: Bond seen at f20 -> 73 runs on to its window f61");
        if (k == 3) CHECK(started && endF >= 20 && endF < 22 && ncue == 1, "v8.4: hit at f20 -> 73 stops at once");
    }
    /* 29 DUCK 74: a near miss on a calm guard -> duck, then the stock alert; second near miss within 5 s -> none, after -> duck;
     * a hit at f10 -> at once */
    if (live84) {
        level(0); run(60);
        Sim *s = byPad("W1_talk1");
        nearMissChr = s->c.chrnum; run(1);
        int d1 = s->anim == A(74) && s->c.actiontype == ACT_ANIM;
        run(80); int alertA = s->c.ailist == L(GAILIST_STANDARD_GUARD) || s->c.ailist == L(GAILIST_SIMPLE_GUARD_ALARM_RAISER);
        int st = b3gdTestState(s->c.chrnum, NULL, NULL, NULL);
        nearMissChr = s->c.chrnum; run(1); int d2 = s->anim == A(74) && s->c.actiontype == ACT_ANIM && s->frame < 3;
        run(5 * 60); s->c.ailist = L(GAILIST_STANDARD_GUARD); run(2);
        nearMissChr = s->c.chrnum; run(1); int d3 = s->anim == A(74) && s->c.actiontype == ACT_ANIM;
        run(9); s->c.actiontype = ACT_ARGH; run(1); int sub = -1; int st2 = b3gdTestState(s->c.chrnum, &sub, NULL, NULL);
        printf("v8.4 duck (Agent): first near miss %d, then alerted %d (state %d), again at 1.4 s %d, after 6 s %d, hit at f10 -> state %d sub %d\n", d1, alertA, st, d2, d3, st2, sub);
        CHECK(d1 && alertA && !d2 && d3 && st2 == 5, "v8.4: duck on a near miss, 5 s cooldown, hit breaks at once");
    }
    /* 30 HEAD_TURN 75: a noise to his right -> 75, b3hHeadTurn +1, Main pulls +90 once (no double turn); left -> flipped, -1,
     * -90; in front -> no 75 (suspicious only); Bond seen at f20 -> breaks at f59+ */
    for (int k = 0; live84 && k < 4; k++) {
        level(0); run(60);
        Sim *s = NULL;
        for (int r = 0; r < g_b3NpcNRows && !s; r++)
            if (S[r].on && b3nLiveBeh(&g_b3NpcRows[r]) == B3N_POST && walker(r) && S[r].c.actiontype == ACT_STAND && !inV8(&S[r])) s = &S[r];
        if (!s) { CHECK(0, "v8.4: head-turn post found"); break; }
        float y0 = s->yaw, ang = k == 1 ? -1.5707963f : k == 2 ? 0.0f : 1.5707963f;   /* noise at +90 (right) / -90 / 0 deg */
        f32 np[3] = { s->p.pos.x + 150.0f * sinf(y0 + ang), s->p.pos.y, s->p.pos.z + 150.0f * cosf(y0 + ang) };
        headTurns = 0; headSign = 0;
        b3gdOnNoise(np, s->st.room);
        int on = s->anim == A(75) && s->c.actiontype == ACT_ANIM, fl = s->flip, endT = -1; float yEnd = 0, bf = -1;
        for (int t = 0; t < 4 * 60 && on; t++) {
            if (k == 3 && s->frame >= 20 && !s->sight) s->sight = 1;
            run(1);
            if (endT < 0 && (s->anim != A(75) || s->c.actiontype != ACT_ANIM || s->frame >= 71)) { endT = t; yEnd = s->yaw; bf = s->frame; }
        }
        if (k != 3) run(10);
        float dy = remainderf(s->yaw - y0, 6.2831853f); (void)yEnd;   /* yaw 10 ticks after the end = Main's pull, nothing of the NPC on top */
        s->sight = 0;
        printf("v8.4 head turn (noise %s): 75 %d flipped %d, b3hHeadTurn %d x sign %d, yaw %+.3f rad after the turn (+-1.571 = Main's +-90)%s\n",
               k == 0 ? "right" : k == 1 ? "left" : k == 2 ? "in front" : "right, Bond seen at f20", on, fl, headTurns, headSign, (double)dy,
               k == 3 ? "" : "");
        if (k == 0) CHECK(on && !fl && headTurns == 1 && headSign == 1 && fabsf(dy - 1.5707963f) < 0.01f, "v8.4: noise right -> 75, +90 once");
        if (k == 1) CHECK(on && fl && headTurns == 1 && headSign == -1 && fabsf(dy + 1.5707963f) < 0.01f, "v8.4: noise left -> 75 flipped, -90 once");
        if (k == 2) CHECK(!on && !headTurns && fabsf(dy) < 0.01f, "v8.4: noise in front -> no head turn");
        if (k == 3) { printf("v8.4 head turn break: last frame before STANDARD f%.0f\n", (double)bf); CHECK(on && bf >= 59.0f && b3gdTestState(s->c.chrnum, NULL, NULL, NULL) == 5, "v8.4: 75 breaks only at f59+, then alerted"); }
    }
    for (int i = 0; i < NANIM; i++) if (simStarts[i]) printf("LOOPUSE %d starts %d looped %d\n", i, simStarts[i], simLoops[i]);
    /* 31 v8.5 playability stress, every difficulty: a quiet takedown every 20 s (fixed order, calm walkers first),
     * 8 min, then 4 min quiet: nobody hangs in one v8 search step longer than 90 s, every search ends, no state
     * outside the enum, the siren only from a body (never on its own) */
    for (int d = 0; d < 4; d++) {
        level(d); run(60);
        int same[NS], lastSub[NS], worst = 0, kills = 0, bad = 0, sirenNoBody = 0, worstI = -1;
        for (int i = 0; i < NS; i++) { same[i] = 0; lastSub[i] = -1; }
        for (int t = 0; t < 12 * 60 * 60; t++) {
            if (t < 8 * 60 * 60 && t % (20 * 60) == 0) {
                for (int i = 0; i < NS; i++) {
                    int k = (i * 7 + kills * 13) % NS;
                    if (S[k].on && S[k].c.actiontype != ACT_DEAD && S[k].c.actiontype != ACT_DIE && !inV8(&S[k])) { kill(&S[k]); kills++; break; }
                }
            }
            int before = g_alarm; run(1);
            if (!before && g_alarm && kills == 0) sirenNoBody++;
            for (int i = 0; i < NS; i++) {
                s32 sub = 0, goal = 0, st;
                if (!S[i].on || S[i].c.actiontype == ACT_DEAD) continue;
                st = b3gdTestState(S[i].c.chrnum, &sub, &goal, NULL);
                if (st < 0 || st > 11) bad++;   /* v8.6: + S_SHIFT 11 */
                int srch = st == 10 && ((sub >= 3 && sub <= 10) || sub == 12 || (sub == 2 && goal != 5));
                int key = srch ? sub * 16 + goal : -1;
                if (key >= 0 && key == lastSub[i]) { if (++same[i] > worst) { worst = same[i]; worstI = i; } } else same[i] = 0;
                lastSub[i] = key;
            }
        }
        int left = searching();
        printf("v8.5 stress (%s): %d takedowns, longest single search step %.1f s (chr %d), still searching after 4 min quiet %d, bad states %d, siren without a body %d, alarm %d\n",
               dn[d], kills, worst / 60.0, worstI >= 0 ? S[worstI].c.chrnum : -1, left, bad, sirenNoBody, g_alarm);
        if (worst >= 90 * 60 && worstI >= 0) dump("hangs in one search step", &S[worstI]);
        CHECK(kills > 10 && worst < 90 * 60 && left == 0 && !bad && !sirenNoBody, "v8.5 %s: takedown stress, no hang, every search ends, no siren on its own", dn[d]);
    }
    /* 32 v8.6 shift change (7.5): K1_guard1 from SA only; gate off -> he stands guard on his pad; gate on -> walks to a
     * lying sleeper, 78 + 53 in one tick, the woken one ends on K1_guard1, the relief guard lies (77 -> 52 looped) on the
     * bunk pad and wakes like a sleeper; edge cases: alarm on the way / during the wake, kill on the way, sleeper dead,
     * body in K1, no relief guard on Agent */
    {
        int live = B3GD_SHIFT_CHANGE && B3GD_ANIM_COUNT > 78;
        level(0); run(5);
        CHECK(!byPad("K1_guard1"), "v8.6 Agent: no relief guard K1_guard1");
        for (int sc = 0; sc < (live ? 8 : 1); sc++) {
            g_alarm = 0; level(sc == 6 ? 3 : 1); run(5);
            Sim *g = byPad("K1_guard1"); Sim *sl[3] = { byPad("K1_bunk1"), byPad("K1_bunk3"), byPad("K1_bunk5") };
            if (!g) { CHECK(0, "v8.6 SA: K1_guard1 spawned"); break; }
            if (sc == 4) { for (int k = 0; k < 3; k++) if (sl[k]) kill(sl[k]); }            /* all sleepers dead */
            if (sc == 5) { Sim *h = byPad("K1_hub"); if (h) { kill(h); h->p.pos = g->p.pos; h->st.room = g->st.room; } }   /* body in K1 */
            int t78 = -1, t53 = -1, sync = 0, lie = -1; Sim *w = NULL; int g0 = g_alarm, ta = -1;
            for (int t = 0; t < 8 * 60 * 60; t++) {
                run(1);
                if (t78 < 0 && g->anim == A(78) && g->c.actiontype == ACT_ANIM) {
                    t78 = t; for (int k = 0; k < 3; k++) if (sl[k] && sl[k]->anim == A(53)) { w = sl[k]; t53 = t; }
                    sync = t53 == t78;
                    if (sc == 2) { g_alarm = 1; }                                              /* alarm during the wake */
                }
                if (sc == 1 && t78 < 0 && dist(g, "K1_guard1") > 60 && g->c.actiontype == ACT_GOPOS) { g_alarm = 1; }   /* alarm on the way */
                if (sc == 3 && t78 < 0 && dist(g, "K1_guard1") > 60 && g->c.actiontype == ACT_GOPOS) kill(g);  /* takedown on the way */
                if (sc == 7 && t78 < 0 && ta < 0 && dist(g, "K1_guard1") > 60 && g->c.actiontype == ACT_GOPOS) { for (int k = 0; k < 3; k++) if (sl[k] && sl[k]->anim == A(52)) kill(sl[k]); ta = t; }   /* sleeper killed while he walks */
                if (lie < 0 && g->anim == A(52) && g->c.actiontype == ACT_ANIM) lie = t;
                if ((g_alarm != g0 || (sc == 3 && g->c.actiontype == ACT_DEAD)) && ta < 0) ta = t;
                if (ta >= 0 && t > ta + 30 * 60) break;
                if (lie >= 0 && t > lie + 20 * 60) break;
            }
            s32 gst = b3gdTestState(g->c.chrnum, NULL, NULL, NULL), wst = w ? b3gdTestState(w->c.chrnum, NULL, NULL, NULL) : -1;
            if (!live) {
                printf("v8.6 shift (gate off, SA): K1_guard1 %.0f BG from his pad, anim 78 %d, state %d\n", (double)dist(g, "K1_guard1"), t78, gst);
                CHECK(t78 < 0 && dist(g, "K1_guard1") < 41 && g->c.actiontype != ACT_DEAD, "v8.6 gate off: K1_guard1 stands guard on his post, no shift change");
                break;
            }
            float bunkD = 999; for (int k = 0; k < 3; k++) if (w == sl[k]) bunkD = dist(g, k == 0 ? "K1_bunk1" : k == 1 ? "K1_bunk3" : "K1_bunk5");
            printf("v8.6 shift sc%d: 78 at %.1f s, 53 in sync %d, woken chr %d %.0f BG from K1_guard1 (state %d), relief lies (52) at %.1f s %.1f BG from the bunk pad (state %d), alarm %d\n",
                   sc, t78 / 60.0, sync, w ? w->c.chrnum : -1, w ? (double)dist(w, "K1_guard1") : -1.0, wst, lie / 60.0, (double)bunkD, gst, g_alarm);
            if (sc == 0) {
                CHECK(t78 >= 0 && sync && w && dist(w, "K1_guard1") < 41 && wst == 1 && lie >= 0 && bunkD < 1.0f && gst == 1 && !g_alarm,
                      "v8.6 calm: wake in sync, woken one on K1_guard1 (calm), relief guard lying on the bunk pad (calm sleeper)");
                g->heard = 1; run(2); g->heard = 0; run(1);
                int wk = g->anim == A(53); s32 st2 = b3gdTestState(g->c.chrnum, NULL, NULL, NULL);
                for (int t = 0; t < 8 * 60 && b3gdTestState(g->c.chrnum, NULL, NULL, NULL) != 5; t++) run(1);
                printf("v8.6 shift sc0: relief guard hears Bond -> 53 %d (state %d) -> state %d\n", wk, st2, b3gdTestState(g->c.chrnum, NULL, NULL, NULL));
                CHECK(wk && st2 == 4 && b3gdTestState(g->c.chrnum, NULL, NULL, NULL) == 5, "v8.6: the relief guard wakes like a sleeper (53 -> alert)");
            }
            if (sc == 1) CHECK(t78 < 0 && gst == 5 && g->c.actiontype != ACT_ANIM, "v8.6 alarm on the way: relief guard alerted, no wake");
            if (sc == 2) CHECK(t78 >= 0 && gst == 5 && wst == 5 && lie < 0, "v8.6 alarm during the wake: both alerted, nobody lies down");
            if (sc == 3) { int still = 0; for (int k = 0; k < 3; k++) if (sl[k] && sl[k]->anim == A(52)) still++;
                           CHECK(ta >= 0 && t78 < 0 && still >= 1 && !g_alarm, "v8.6 takedown on the way: the sleepers sleep on, no alarm"); }
            if (sc == 4) CHECK(t78 < 0 && dist(g, "K1_guard1") < 41 && gst != 11, "v8.6 all sleepers dead: no shift change, he keeps his post");
            if (sc == 5) CHECK(t78 < 0 && gst != 11, "v8.6 body in K1: no shift change");
            if (sc == 6) CHECK(t78 >= 0 && lie >= 0, "v8.6 007: shift change runs too");
            if (sc == 7) CHECK(t78 < 0 && lie < 0 && gst != 11 && g->c.actiontype != ACT_DEAD, "v8.6 sleeper killed on the way: relief guard leaves the shift change (back to his post / body search)");
            g_alarm = 0;
        }
    }
    {   /* v28.5.1: the stock radius-20 spawn test failed for bunk / seat / post pads (v28.5: 10 guards never spawned) */
        level(3);
        s32 row0 = -1; for (int i = 0; i < NS && row0 < 0; i++) if (S[i].on) row0 = i;
        static GuardRecord g; static PadRecord pd; static StandTile st; coord3d out; StandTile *os = NULL;
        g.chrnum = (u16)(B3GD_CHRNUM0 + row0); g.PadID = 5; pd.pos.x = 11; pd.pos.y = 22; pd.pos.z = 33; pd.stan = &st;
        spawnFreeR = 6.0f; spawnTests = 0;   /* radius 20 and 10 blocked, 5 free */
        s32 ok = b3gdSpawnFallback(&g, &pd, &out, &os);
        CHECK(row0 >= 0 && ok && spawnTests == 2 && out.x == 11 && out.z == 33 && os == &st, "v28.5.1 spawn: our guard placed with radius 5 (10 blocked)");
        spawnFreeR = -1.0f; spawnTests = 0;   /* everything with a radius blocked: the plain pad (radius 0) */
        CHECK(b3gdSpawnFallback(&g, &pd, &out, &os) && spawnTests == 3, "v28.5.1 spawn: fully blocked circle -> radius 0 on the pad");
        pd.stan = NULL;
        CHECK(!b3gdSpawnFallback(&g, &pd, &out, &os), "v28.5.1 spawn: no stan tile: stock (not placed)");
        pd.stan = &st; g.chrnum = 5;
        CHECK(!b3gdSpawnFallback(&g, &pd, &out, &os), "v28.5.1 spawn: not one of ours: stock");
        g.chrnum = (u16)(B3GD_CHRNUM0 + row0); run(2);   /* the tick binds the chr: placed guards are not placed twice */
        CHECK(!b3gdSpawnFallback(&g, &pd, &out, &os), "v28.5.1 spawn: already spawned: stock");
        printf("v28.5.1 spawn fallback: radius 20 blocked -> 10 / 5 / 0, ours only, needs a stan tile\n");
        spawnFreeR = 99.0f;
    }
    printf("sim: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
