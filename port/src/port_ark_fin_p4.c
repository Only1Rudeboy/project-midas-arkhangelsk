/* Facility Finale package 4 (FINALE_SPEC 4.1 - 4.6): the decoder-door blast, the storm, the hostage moment, the
 * exits. See port_ark_fin_p4.h. Runtime only; the stock setup and the ROM are untouched.
 * Coordinates are auth units (the Facility placement of port_ark_setup.c). The storm runs package 2's measured
 * green path (port_ark_fin_p2.c header): room 61 -> the decoder door's frame -> the catwalk -> flight 1, the
 * landing, flight 2, flight 3 -> the bottling floor -> south into the tank hall; a soldier who stalls on a leg is
 * walked along it (the legs are open floor and stairs, never through a wall). */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern float atan2f(float, float);
extern float sqrtf(float);
extern float fabsf(float);
extern float sinf(float);
extern float cosf(float);
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "game/chr.h"
#include "game/chrai.h"
#include "game/chraction.h"
#include "game/player.h"
#include "game/bondview.h"
#include "game/propobj.h"
#include "game/stan.h"
#include "game/explosion.h"
#include "port_ark_geo.h"
#include "port_ark_facend.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_gun.h"
#include "port_ark_fin_p3.h"
#include "port_ark_fin_p4.h"
#include "port_ark_fin_p4geo.h"
#include "port_ark_fin_dec.h"
#include "port_ark_fin_bomb.h"
#include "port_ark_fin_esc.h"
#include "port_ark_fin_squad.h"
#include "port_ark_ai.h"
#include "game/initanitable.h"
#include "game/model.h"
#include "game/gun.h"
extern void facend_alec_engaged(void);

extern f32 get_room_data_float2(void);
extern s32 g_GlobalTimer;
extern s32 portArkLive(void);
extern s32 portArkFull(void);
extern s32 getPlayerCount(void);
extern void chrDetectRooms(ChrRecord *self);
extern void setsubroty(Model *model, f32 angle);
extern f32 getsubroty(Model *model);
extern void setsuboffset(Model *model, coord3d *offset);
extern s32 plot_course_for_actor(ChrRecord *self, coord3d *arg1, StandTile *stan, SPEED speed);
extern void chrStopFiring(ChrRecord *self);
extern u16 joyGetButtonsPressedThisFrame(s8 contpadnum, u16 mask);
extern s32 lvlGetControlsLockedFlag(void);
extern s32 get_cur_playernum(void);
extern s32 portArkFacendRealDoor(f32 *cx, f32 *cy, f32 *cz, f32 *nx, f32 *nz, f32 *halfW, f32 *floorIn, f32 *floorOut, s32 *roomIn, s32 *roomOut);
extern s32 portArkFacendDoorBlown(s32 first);
extern ChrRecord *portArkFacendSpawnSoldier(s32 body, s32 chrnum);

extern u16 joyGetButtonsPressedThisFrame(s8 contpadnum, u16 mask);
extern s32 lvlGetControlsLockedFlag(void);
#define P4 "ark: facend: p4"
#define TPS 60
#define P4_HALL_FLOOR   ((f32)ARK_DY)
#define P4_UPPER_FLOOR  ((f32)ARK_FY)
#define P4_COVER_X      FACEND_ALEC_COVER_X   /* GM-28 #1: the front tank row (port_ark_fin_p2.h) */
#define P4_COVER_Z      FACEND_ALEC_COVER_Z
#define P4_CHR_STORM    0xD0       /* storm chrnums 0xD0 .. ; Ourumov stand-in 0xCF */
#define P4_CHR_OURU     0xCF
#define P4_LOCK_BIT     0x80u
#define P4_MAXS         (FACEND_P4_STORM_SPAWNS + 13)
#define P4_SHUT_X       1565.7f    /* the tunnel mouth centre (portal 97), hall side */
#define P4_SHUT_Z       (-1262.0f)

#define FE_T(x) ((u16)((((u16)(x) & 0xffu) << 8) | (((u16)(x) >> 8) & 0xffu)))
static const u8 kP4Sleep[] = { label(0x00) ai_sleep goto_first(0x00) ai_list_end };
/* kneel fire at Bond only (Alec is the hostage now) */
static const u8 kP4Fight[] = {
    label(0x00)
    guard_try_fire_or_aim_at_target_kneel(FE_T(TARGET_BOND), 0, 0x02)
    label(0x01)
    ai_sleep
    goto_first(0x00)
    label(0x02)
    ai_sleep
    if_guard_is_firing(0x12)
    goto_first(0x01)
    label(0x12)
    goto_first(0x02)
    ai_list_end
};

static const char *const kStage[] = { "none", "blast_wait", "storm", "hostage", "shot", "done" };
enum { SS_RUN, SS_ENGAGE, SS_HOLD, SS_DEAD };
enum { SRC_GLASS, SRC_SPAWN, SRC_OURU };
#define P4_MAXLEG 12
typedef struct P4Storm {
    ChrRecord *c; s16 num; s32 src, st, leg, nLeg, t, legT, assist, arrived, engT, slot, hostageHold;
    f32 lx[P4_MAXLEG], lz[P4_MAXLEG];
    f32 bestD; s32 noProgT, snaps, drifts;   /* GM-14 QA: stall watchdog of the assist steps (GM-28 #6: drifts off the catwalk post) */
} P4Storm;

/* the hostage lines: stock LarkE text, stock order; the stock ai_22 timing shifted by Alec's line */
typedef struct { s32 t; const char *txt; } P4Line;
static const P4Line kLines[] = {
    { 0,    "Ourumov: Throw down your weapons...\n              You are surrounded!\n" },
    { 100,  "Trevelyan: Finish the job, James!\n" },
    { 220,  "Ourumov: You have ten seconds...\n" },
    { 460,  "Ourumov: Nine\n" },
    { 580,  "Ourumov: Eight\n" },
    { 700,  "Ourumov: Seven\n" },
    { 820,  "Ourumov: Six\n" },
    { 940,  "Ourumov: Five\n" },
    { 1060, "Ourumov: Four\n" },
    { 1180, "Ourumov: Three\n" },
    { 1300, "Ourumov: Two\n" },
};
#define P4_NLINES ((s32)(sizeof kLines / sizeof kLines[0]))
#define P4_KILL_T 1420
static const char *const kKillLine = "Ourumov: One... Kill him!\n";

static struct {
    s32 entered, stage, stT, absT;
    /* exits */
    s32 unlocked, unlockT, keySaved[2]; u32 key0[2]; struct DoorRecord *door[2]; s32 openedAfter[2], useLocked, lastB;
    /* the blast */
    s32 frameOk, blasted, blastT, explosion, slabOn, slabLanded, slabT;
    f32 dcx, dcy, dcz, dnx, dnz, dhw, dfi, dfo; s32 dri, dro;
    /* the storm */
    P4Storm s[P4_MAXS]; s32 nS, survivors, spawned, reinf, lastSpawnT, nextNum, stormAssist, engaged;
    s32 ouruIdx, ouruSpawned, ouruArrived; f32 hx, hz;    /* Ourumov's spot (GM-25: the middle, in front of the line) */
    f32 kneelD;   /* GM-26: the original finale's hostage distance */
    s32 kneelPins, ouruPins, keepOpen[2];
    s32 ouruMid, kneelSet, surSt, surT, surAssist, kneelT, firstSpawnT, spawnBeforeBlast; f32 kx, kz;   /* GM-25: Alec's surrender walk + kneel */
    s32 jumpersFight;
    /* hits */
    ChrRecord *arghO, *arghA; s8 ouruArgh, alecArgh; s32 ouruHitsStorm, ouruHitsHostage, alecHitsStorm, alecHitsHostage;
    /* the hostage */
    s32 hostage, hT, lineIdx, lines, executed, execEarly, execT, alecHitDone, alecDead, alecDeadT, music;
    /* What-Ifs / clamps */
    s32 bondRoom61, bondRoom65, clampsBelt, lastRoom, clampPush, beltHops, beltOnT;   /* GM-26: the walkable belt */
    /* GM-19 (5.8): the bomb-triggered blast, the storm on Bond's "Alec?", the post-shot film beat */
    s32 tableau, tableauT, tableauOnLock;   /* GM-25 (t919u): the plant view's tableau */
    s32 rollAt, rollByB, rollFallback, holdFiredAfter, holdChecks, nervRoll, execRoll;   /* GM-25 (t920u): the beat after the cease fire keyed to the cart roll */
    s32 blastByGlass, blastGlassDt, ouruRunStartT, ouruDownT, ouruRunMax, ouruWalkTicks, unarmStartT, unarmDoneT, hostStartT;   /* GM-28 t1016u */
    f32 ouruDist, ouruLx, ouruLz; s32 ouruMoveT, ouruMeasOn, ouruExHoldT, ouruResume, ouLeg, ouNoProgT; f32 ouBestD;
    s32 draftT, blastByBomb, blastFallback, stormOn, stormOnT, shotT, seq, seqT, nervIdx, nervNum, nervFired, nervHitTank, nervDead, nervShotBy, ouruTurned, volley;
    /* GM-28 #8 / #9 / #10 / #5 */
    s32 gateWas, gateHeld, gateSwept, gateVoided, gateOpenT, nervRounds, nervBondHits, nervHitsLeft, turnSt, turnT, turnMax, alignT, backT, backDone;
    s32 offDiag, holdFaced, nervSaw, rogueSaw, exNum, exSt, exT, exDone, exVoidNum, offAim, offAimMax, offAimSamples, holdTicks, rogueNum, rogueT;
    f32 turnMaxStep;
    /* GM-28 v2 */
    s32 sur, surWhy, surAt, surRail, railMax, railMaxPre, ouruReach, ouruReachT, hostAfterReach, splitSamples, splitBad, splitA, splitB, splitO;
    s32 unarmOn, unarmGrace, unarmTicks, armedFail, armedFailT, bondKilled, alecStormTicks, failMsg, splitPrevBad, voidLast, voidRun, voidRunMax, voidChrs; f32 ouruReachD;
} R;

static f32 sc(void) { f32 s = get_room_data_float2(); return s > 0.0001f ? s : 1.0f; }
/* GM-26: the scene's sleep list = the DIRECTOR mode of the Arkhangelsk AI layer (no stock script at all), the fight
 * list = COMBAT (the stock fight script with the stuck guard + separation) */
s32 facend_fire_gate(void);
static void setAi(ChrRecord *c, const u8 *ai)
{
    s32 held = 0;
    if (!c) return;
    if (ai == kP4Fight && facend_fire_gate()) { ai = kP4Sleep; held = 1; R.gateHeld++; }   /* GM-28 #9: nobody fires at Bond before the button */
    c->ailist = (AIRecord *)ai; c->aioffset = 0; c->sleep = 0; c->chrflags |= CHRFLAG_00040000;
    arkAiSetMode(c, ai == kP4Fight ? ARK_AI_COMBAT : ARK_AI_DIRECTOR, ai == kP4Fight ? "p4: fight" : held ? "p4: fire gate (aim only)" : "p4: scene");
    if (held) arkAiDirAim(c, TARGET_BOND, 0, 0);
}
static void authOf(ChrRecord *c, f32 *x, f32 *y, f32 *z) { f32 s = sc(); *x = c->prop->pos.x / s; *y = c->prop->pos.y / s; *z = c->prop->pos.z / s; }
static f32 distTo(ChrRecord *c, f32 x, f32 z) { f32 ax, ay, az; authOf(c, &ax, &ay, &az); return sqrtf((ax - x) * (ax - x) + (az - z) * (az - z)); }
static void faceXZ(ChrRecord *c, f32 x, f32 z)
{
    f32 ax, ay, az;
    if (!c || !c->model || !c->prop) return;
    authOf(c, &ax, &ay, &az);
    if ((x - ax) * (x - ax) + (z - az) * (z - az) > 1e-4f) setsubroty(c->model, atan2f(x - ax, z - az));
}
static StandTile *tileAt(f32 x, f32 yAuth, f32 z, f32 *fyWorld)
{
    coord3d q; f32 s = sc(), y = 0; StandTile *t;
    q.x = x * s; q.y = (yAuth + 40.0f) * s; q.z = z * s;
    t = stanFindTileBelowPos(&q, NULL, &y);
    if (fyWorld) *fyWorld = y;
    return t;
}
static s32 dying(ChrRecord *c) { return !c || chrIsDead(c) || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD || c->actiontype == ACT_PREARGH || (c->hidden & CHRHIDDEN_REMOVE); }
static s32 liveChr(ChrRecord *c) { return facend_chr_live(c) && !dying(c); }
static s32 runTo(ChrRecord *c, f32 x, f32 z, SPEED sp)
{
    f32 fy = 0, ax, ay, az; coord3d to; StandTile *t;
    if (!liveChr(c)) return 0;
    if (arkAiMode(c) == ARK_AI_DIRECTOR) return arkAiDirGoto(c, x, z, sp, 4.0f);   /* GM-26: the director move (stuck guard) */
    authOf(c, &ax, &ay, &az);
    t = tileAt(x, ay, z, &fy);
    if (!t) t = tileAt(x, ay + 40.0f, z, &fy);
    if (!t) return 0;
    to.x = x * sc(); to.y = fy; to.z = z * sc();
    return plot_course_for_actor(c, &to, t, sp);
}
static s32 placeChr(ChrRecord *c, f32 x, f32 yAuth, f32 z)
{
    f32 fy = 0, s = sc(); StandTile *t;
    if (!c || !c->prop) return 0;
    if (!(t = tileAt(x, yAuth, z, &fy))) return 0;
    c->prop->pos.x = x * s; c->prop->pos.y = fy + 22.0f * s; c->prop->pos.z = z * s;
    c->prop->stan = t;
    c->ground = fy;
    chrDetectRooms(c);
    if (c->model) setsuboffset(c->model, &c->prop->pos);
    c->chrflags |= CHRFLAG_INIT;
    return 1;
}
static s32 glideStep(ChrRecord *c, f32 x, f32 z, f32 step)
{
    f32 ax, ay, az, dx, dz, d;
    if (!liveChr(c)) return 0;
    authOf(c, &ax, &ay, &az);
    dx = x - ax; dz = z - az; d = sqrtf(dx * dx + dz * dz);
    if (d <= step) return placeChr(c, x, ay - 22.0f, z);
    faceXZ(c, x, z);
    return placeChr(c, ax + dx / d * step, ay - 22.0f, az + dz / d * step);
}
static void standStill(ChrRecord *c)
{
    if (!c || !c->model) return;
    if (arkAiMode(c) == ARK_AI_DIRECTOR) arkAiDirHold(c);   /* GM-26: the director move ends here */
    chrStopFiring(c);
    if (c->actiontype != ACT_STAND) chrlvMergeKneelToStand(c, 12.0f);
}
static void line(const char *l, const char *why) { hudmsgTopShow((char *)l); printf(P4 ": line (%s): %s", why, l); R.lines++; }
static ChrRecord *alecC(void) { return facend_role_chr(FACEND_ROLE_ALEC); }
static ChrRecord *ouruC(void) { return R.ouruIdx >= 0 && R.ouruIdx < R.nS && R.s[R.ouruIdx].c && R.s[R.ouruIdx].c->chrnum == R.s[R.ouruIdx].num && facend_chr_live(R.s[R.ouruIdx].c) ? R.s[R.ouruIdx].c : NULL; }
static s32 bondAuth(f32 *x, f32 *y, f32 *z)
{
    f32 s = sc();
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop) { *x = P4_COVER_X; *y = P4_HALL_FLOOR; *z = -1150.0f; return 0; }
    *x = g_CurrentPlayer->prop->pos.x / s; *y = g_CurrentPlayer->prop->pos.y / s; *z = g_CurrentPlayer->prop->pos.z / s;
    return 1;
}
static s32 bondRoom(void) { return (g_CurrentPlayer && g_CurrentPlayer->prop && g_CurrentPlayer->prop->stan) ? (s32)g_CurrentPlayer->prop->stan->room : -1; }
static s32 live(void) { return portArkLive() && portArkFull() && getPlayerCount() == 1; }
static void stage(s32 st, const char *why)
{
    printf(P4 ": %s -> %s (%s, %d ticks)\n", kStage[R.stage], kStage[st], why ? why : "", R.stT);
    R.stage = st; R.stT = 0;
}
const char *facend_p4_stage_name(s32 st) { return (st >= 0 && st <= P4S_DONE) ? kStage[st] : "?"; }

void facend_p4_reset(void)
{
    memset(&R, 0, sizeof R);
    R.ouruIdx = -1; R.lastRoom = -1; R.nervIdx = -1; R.nervNum = -1; R.rollAt = -1; R.exNum = -1; R.rogueNum = -1; R.voidLast = -1;
    facend_p4geo_reset();
}

/* ------------------------------------------------------------------ 4.1 the exits */
s32 facend_p4_exit_mode(void)
{
    if (!live() || facend_phase() == FACEND_PHASE_IDLE) return 0;
    return R.unlocked ? 2 : 1;
}
s32 facend_p4_exit_door(struct DoorRecord *dr, s32 k)
{
    DoorRecord *d = (DoorRecord *)dr, *s;
    s32 m = facend_p4_exit_mode();
    if (!m || !d || k < 0 || k > 1) return 0;
    if (!R.keySaved[k]) { R.key0[k] = d->keyflags & ~P4_LOCK_BIT; R.keySaved[k] = 1; printf(P4 ": exit door %d: stock keyflags 0x%02x - locked from the finale start\n", 57 + k, (u32)R.key0[k]); }
    R.door[k] = dr;
    if (m == 2 && R.keepOpen[k]) return 1;   /* GM-26: the runway pursuers came through - it stays open for them */
    s = d;
    do {
        if (m == 1) s->keyflags |= P4_LOCK_BIT;
        else s->keyflags = (s->keyflags & ~P4_LOCK_BIT) | R.key0[k];
        s->flags2 |= PROPFLAG2_20000000;          /* guards never operate them: only Bond opens them */
        s->flags &= ~PROPFLAG_DOOR_KEEPOPEN;       /* nothing holds them open, nothing opens them */
        s = s->linkedDoor;
    } while (s && s != d);
    if (m == 1 && (d->openstate == DOORSTATE_OPENING || (d->openstate != DOORSTATE_CLOSING && d->openPosition > 0.001f)))
        doorActivate(d, DOORSTATE_CLOSING);
    if (m == 2 && !R.openedAfter[k] && (d->openstate == DOORSTATE_OPENING || d->openPosition > 0.02f)) {
        R.openedAfter[k] = 1;
        printf(P4 ": exit door %d opens %d ticks after the unlock (use/B on an unlocked door)\n", 57 + k, R.absT - R.unlockT);
    }
    return 1;
}
struct DoorRecord *facend_p4_exit(s32 k) { return (k >= 0 && k < 2) ? R.door[k] : NULL; }
void facend_p4_exit_keep_open(s32 k) { if (k >= 0 && k < 2 && R.unlocked) R.keepOpen[k] = 1; }
static void unlockExits(const char *why)
{
    if (R.unlocked) return;
    R.unlocked = 1; R.unlockT = R.absT;
    printf(P4 ": exits UNLOCKED (%s): doors 57 / 58 stay shut until Bond opens them\n", why);
}

/* ------------------------------------------------------------------ the conveyor mouth (room 70) */
/* GM-23 (Rudi t923u / t924u): no roller shutter over the mouth any more - the belt runs out through the open
 * passage like the film; the tunnel's far end keeps its stock Runway door (locked during the finale, opened by the
 * conveyor panel, port_ark_fin_esc.c). The mouth centre is still the point the soldiers look at. */
s32 facend_p4_mouth_centre(f32 *x, f32 *y, f32 *z) { if (x) *x = P4_SHUT_X; if (y) *y = P4_HALL_FLOOR; if (z) *z = P4_SHUT_Z; return 1; }
/* Bond stays out of the conveyor's curve / incline footprint (the runtime geometry has no collision there) - the
 * same push-back as the stock-belt lock of port_ark_scene.c */
static void moveBond(f32 x, f32 z)
{
    f32 s = sc(), fy = 0, bx, by, bz;
    StandTile *t;
    coord3d eye;
    bondAuth(&bx, &by, &bz);
    if (!(t = tileAt(x, by - 30.0f, z, &fy))) return;
    eye.x = x * s; eye.y = fy + g_CurrentPlayer->eyeheight; eye.z = z * s;
    change_player_pos_to_target(&g_CurrentPlayer->field_488, &eye, t);
    g_CurrentPlayer->prop->pos = eye;
    g_CurrentPlayer->prop->stan = t;
    g_CurrentPlayer->field_70 = fy;
}
/* GM-26 (Rudi t936u): the whole belt is walkable - on its surface (niche, curve, incline, N-S run) Bond stands on it
 * (portArkBeltFloor); from the floor beside it he gets up by walking into its side for a moment (or B next to it),
 * like the N-S run's hop (port_ark_fin_esc.c). Only at floor level the side keeps him out of the body. */
static void hopOnBelt(f32 bx, f32 bz, const char *how)
{
    f32 x, y, z, s = sc(), fy = 0;
    StandTile *t;
    coord3d eye;
    if (!facend_p4geo_belt_nearest(bx, bz, 30.0f, 3.0f, &x, &y, &z)) return;
    if (!(t = tileAt(x, y - 10.0f, z, &fy)) && !(t = tileAt(x, P4_HALL_FLOOR, z, &fy))) return;
    eye.x = x * s; eye.y = y * s + g_CurrentPlayer->eyeheight; eye.z = z * s;
    change_player_pos_to_target(&g_CurrentPlayer->field_488, &eye, t);
    g_CurrentPlayer->prop->pos = eye;
    g_CurrentPlayer->prop->stan = t;
    g_CurrentPlayer->field_70 = y * s;
    R.beltHops++;
    printf(P4 ": Bond climbs onto the conveyor at %.1f %.1f (surface %+.1f over the floor, %s)\n", x, z, y - P4_HALL_FLOOR, how);
}
static void clamps(void)
{
    f32 bx, by, bz, ox, oz, feet, sy = 0;
    s32 b;
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop || !bondAuth(&bx, &by, &bz)) return;
    feet = g_CurrentPlayer->field_70 / sc();
    if (facend_p4geo_belt_surface(bx, bz, &sy, NULL) && feet >= sy - 8.0f) { R.beltOnT++; R.clampPush = 0; return; }   /* on the belt */
    b = !lvlGetControlsLockedFlag() && joyGetButtonsPressedThisFrame(0, B_BUTTON);
    if (facend_p4geo_belt_block(bx, feet, bz, 3.0f, &ox, &oz)) {
        R.clampPush += 1;
        if (R.clampPush >= 8 || b) { R.clampPush = 0; hopOnBelt(bx, bz, b ? "B" : "walked into its side"); return; }
        if (R.clampsBelt++ < 3) printf(P4 ": Bond kept off the belt body at floor level (%.1f %.1f -> %.1f %.1f)\n", bx, bz, ox, oz);
        moveBond(ox, oz);
        return;
    }
    if (R.clampPush > 0) R.clampPush--;
    if (b && feet < P4_HALL_FLOOR + 6.0f && facend_p4geo_belt_nearest(bx, bz, 10.0f, 3.0f, &ox, &sy, &oz) && sy > feet + 10.0f
        && facend_phase() >= FACEND_PHASE_GLASS_VOLLEY) hopOnBelt(bx, bz, "B beside it");
}

/* ------------------------------------------------------------------ the slab */
static void slabTick(s32 dt)
{
    f32 u, x, y, z, yaw;
    if (!R.slabOn) return;
    R.slabT += dt;
    u = R.slabT / 50.0f; if (u > 1.0f) u = 1.0f;
    yaw = atan2f(R.dnx, R.dnz);
    x = R.dcx + R.dnx * 34.0f * u;
    z = R.dcz + R.dnz * 34.0f * u;
    y = (R.dcy) + ((R.dfi + 0.7f) - R.dcy) * u + 10.0f * sinf(3.14159265f * u);
    facend_p4geo_slab(1, x, y, z, R.dhw, 24.0f, yaw, 1.5708f * u, 0.35f * u, FACEND_ROOM(68));
    if (u >= 1.0f && !R.slabLanded) { R.slabLanded = 1; printf(P4 ": the door slab lies on the catwalk at %.1f %.1f %.1f\n", x, y, z); }
}

/* ------------------------------------------------------------------ 4.2 the blast */
static void captureFrame(void)
{
    f32 cx, cy, cz, nx, nz, hw = 12.5f, fi = 0, fo = 0; s32 ri = -1, ro = -1;
    if (R.frameOk) return;
    if (!portArkFacendRealDoor(&cx, &cy, &cz, &nx, &nz, &hw, &fi, &fo, &ri, &ro)) {
        /* fallback: the measured frame (portal 80) */
        cx = 1910.2f; cz = -569.6f; cy = P4_UPPER_FLOOR + 25.0f; nx = 0.0f; nz = -1.0f; hw = 12.5f; fi = fo = P4_UPPER_FLOOR; ri = FACEND_ROOM(68); ro = FACEND_ROOM(61);
        printf(P4 ": decoder door frame not found - the measured one\n");
    }
    R.dcx = cx; R.dcy = cy; R.dcz = cz; R.dnx = nx; R.dnz = nz; R.dhw = hw > 4.0f && hw < 30.0f ? hw : 12.5f;
    R.dfi = fi; R.dfo = fo; R.dri = ri; R.dro = ro; R.frameOk = 1;
    printf(P4 ": decoder door frame %.1f %.1f %.1f, into the bottling room %.2f %.2f, half width %.1f, floors %.1f / %.1f, rooms %d / %d\n",
           cx, cy, cz, nx, nz, R.dhw, fi, fo, ri, ro);
}
static void blast(void)
{
    coord3d pos; StandTile *t; f32 fy = 0, s = sc(); u8 rooms[3];
    if (R.blasted) return;
    R.blasted = 1; R.blastT = R.absT;
    captureFrame();
    if (!portArkFacendDoorBlown(1)) printf(P4 ": WARNING: the decoder door was not found for the blast\n");
    facend_dec_blast("package 4: the decoder door is blown");   /* t867u: the plugged-in decoder goes with the door */
    t = tileAt(R.dcx - R.dnx * 6.0f, R.dfo, R.dcz - R.dnz * 6.0f, &fy);
    pos.x = (R.dcx - R.dnx * 3.0f) * s; pos.y = (R.dfo + 12.0f) * s; pos.z = (R.dcz - R.dnz * 3.0f) * s;
    rooms[0] = (u8)(R.dro >= 0 ? R.dro : FACEND_ROOM(61)); rooms[1] = (u8)(R.dri >= 0 ? R.dri : FACEND_ROOM(68)); rooms[2] = 0xFF;
    if (t) {
        explosionCreate(NULL, &pos, t, EXPLOSION_DEF_STANDARD, 0, get_cur_playernum(), rooms, 0);
        R.explosion = 1;
    } else printf(P4 ": WARNING: no floor tile at the door for the explosion\n");
    R.slabOn = 1; R.slabT = 0;
    printf(P4 ": BLAST: the decoder door 61 / 68 is blown (explosion %d at %.1f %.1f %.1f, rooms %d / %d)\n", R.explosion, pos.x / s, pos.y / s, pos.z / s, rooms[0], rooms[1]);
}

/* ------------------------------------------------------------------ 4.3 the storm */
static const f32 kTanksX[2] = { 2040.5f, 2114.9f };
static s32 inTank(f32 x, f32 z, f32 r)
{
    s32 c, w;
    for (c = 0; c < 2; c++) for (w = 0; w < 5; w++) {
        f32 tz = -775.8f + (-1098.5f + 775.8f) * w / 4.0f, dx = x - kTanksX[c], dz = z - tz;
        if (dx * dx + dz * dz < (27.5f + r) * (27.5f + r)) return 1;
    }
    return 0;
}
static s32 hallSpot(f32 x, f32 z)
{
    f32 fy = 0; StandTile *t;
    if (inTank(x, z, 6.0f)) return 0;
    if (facend_p4geo_belt_block(x, P4_HALL_FLOOR, z, 6.0f, NULL, NULL)) return 0;
    if (!(t = tileAt(x, P4_HALL_FLOOR, z, &fy))) return 0;
    return fabsf(fy / sc() - P4_HALL_FLOOR) < 6.0f;
}
static void alecPos(f32 *x, f32 *z)
{
    ChrRecord *a = alecC(); f32 y;
    if (a) authOf(a, x, &y, z); else { *x = P4_COVER_X; *z = P4_COVER_Z; }
}
/* a slot on a half ring around Alec, opening toward Bond, kept apart from the others */
static s32 slotTaken(f32 x, f32 z, s32 self)
{
    s32 i;
    for (i = 0; i < R.nS; i++) {
        P4Storm *m = &R.s[i];
        if (i == self || m->st == SS_DEAD || m->slot != 1) continue;
        if ((m->lx[m->nLeg - 1] - x) * (m->lx[m->nLeg - 1] - x) + (m->lz[m->nLeg - 1] - z) * (m->lz[m->nLeg - 1] - z) < 15.0f * 15.0f) return 1;
    }
    if ((x - R.hx) * (x - R.hx) + (z - R.hz) * (z - R.hz) < 12.0f * 12.0f) return 1;
    return 0;
}
static void pickSlot(s32 i, f32 *ox, f32 *oz)
{
    static const f32 kAng[] = { 0.55f, -0.55f, 1.05f, -1.05f, 1.55f, -1.55f, 2.1f, -2.1f, 0.25f, -0.25f, 2.6f, -2.6f };
    f32 ax, az, bx, by, bz, base, r;
    s32 k, ring;
    alecPos(&ax, &az);
    bondAuth(&bx, &by, &bz);
    base = atan2f(bx - ax, bz - az);
    for (ring = 0; ring < 3; ring++) {
        r = 36.0f + 12.0f * ring;
        for (k = 0; k < (s32)(sizeof kAng / sizeof kAng[0]); k++) {
            f32 x = ax + sinf(base + kAng[k]) * r, z = az + cosf(base + kAng[k]) * r;
            if (hallSpot(x, z) && !slotTaken(x, z, i)) { *ox = x; *oz = z; return; }
        }
    }
    *ox = ax - 40.0f; *oz = az + (i % 5 - 2) * 14.0f;   /* the open corridor west of the tanks */
}
/* GM-25 (Rudi t918u): Ourumov's spot - in the middle, in front of his men's line below the glass, facing Alec;
 * Alec gives up, walks to him and kneels in front of him (alecSurrender) */
static void ouruSpot(void)
{
    f32 ax, az, mx = 0, mz = 0, dx, dz, l;
    s32 i, n = 0, k;
    alecPos(&ax, &az);
    for (i = 0; i < FACEND_P3_SLOTS; i++) { ChrRecord *c = facend_p3_jumper(i); f32 x, y, z; if (!liveChr(c)) continue; authOf(c, &x, &y, &z); mx += x; mz += z; n++; }
    if (n) { mx /= (f32)n; mz /= (f32)n; } else { mx = P4_OURU_LINE_X; mz = P4_OURU_LINE_Z; }
    dx = ax - mx; dz = az - mz; l = sqrtf(dx * dx + dz * dz);
    if (l < 1.0f) { dx = 0.0f; dz = -1.0f; l = 1.0f; }
    dx /= l; dz /= l;
    for (k = 0; k < 12; k++) {
        f32 d = P4_OURU_FRONT + 6.0f * (f32)(k / 3), side = (f32)((k % 3) == 1 ? 10 : ((k % 3) == 2 ? -10 : 0));
        f32 x = mx + dx * d - dz * side, z = mz + dz * d + dx * side;
        if (hallSpot(x, z)) { R.hx = x; R.hz = z; R.ouruMid = 1; printf(P4 ": Ourumov's spot %.1f %.1f: the middle, %.0f in front of the line (%d men, centre %.1f %.1f)\n", x, z, d, n, mx, mz); return; }
    }
    R.hx = mx + dx * P4_OURU_FRONT; R.hz = mz + dz * P4_OURU_FRONT;
    printf(P4 ": Ourumov's spot %.1f %.1f (no clear floor found - straight in front of the line)\n", R.hx, R.hz);
}
static void alecHold(ChrRecord *a);
static void ouruSpotAlec(void);
static void splitAim(ChrRecord *c, s32 idx);
static s32 adoptSquad(void);
/* GM-26 (Rudi t938u): Alec kneels in front of Ourumov as far from him as in the original Facility finale - the stock
 * setup's hostage pads (ai_20: Alec to pad 122, ai_22: Ourumov to pad 123), measured on the runtime pads */
static f32 kneelFront(void)
{
    f32 ax, ay, az, ox, oy, oz, d;
    if (R.kneelD > 0.0f) return R.kneelD;
    if (portArkFacendStockPadAuth(122, &ax, &ay, &az) && portArkFacendStockPadAuth(123, &ox, &oy, &oz)) {
        d = sqrtf((ax - ox) * (ax - ox) + (az - oz) * (az - oz));
        if (d > 15.0f && d < 80.0f) { R.kneelD = d; printf(P4 ": the hostage distance of the original finale: pads 122 / 123 %.1f apart\n", d); return d; }
        printf(P4 ": WARNING: pads 122 / 123 %.1f apart - the measured stock distance\n", d);
    }
    R.kneelD = P4_KNEEL_STOCK;
    return R.kneelD;
}
/* GM-25: Alec puts his gun down, walks to Ourumov and kneels in front of him, facing away (Bond's way) */
static void alecSurrender(ChrRecord *a, s32 dt)
{
    ChrRecord *o = ouruC();
    f32 ox, oy, oz, bx, by, bz, kx, kz, dx, dz, l;
    if (!a) return;
    a->chrflags |= CHRFLAG_INVINCIBLE;
    if (!o) { alecHold(a); return; }
    authOf(o, &ox, &oy, &oz);
    bondAuth(&bx, &by, &bz);
    dx = bx - ox; dz = bz - oz; l = sqrtf(dx * dx + dz * dz); if (l < 1.0f) { dx = 0; dz = -1; l = 1; }
    if (!R.kneelSet) {
        f32 kf = kneelFront(), k2;
        kx = ox + dx / l * kf; kz = oz + dz / l * kf;
        for (k2 = kf - 3.0f; !hallSpot(kx, kz) && k2 >= kf - 9.0f; k2 -= 3.0f) { kx = ox + dx / l * k2; kz = oz + dz / l * k2; }
        R.kx = kx; R.kz = kz; R.kneelSet = 1;
        printf(P4 ": Alec gives up: walks to Ourumov, kneels at %.1f %.1f (%.1f from him - the original finale's pads 122 / 123)\n", R.kx, R.kz, sqrtf((kx - ox) * (kx - ox) + (kz - oz) * (kz - oz)));
    }
    R.surT += dt;
    if (R.surSt == 0) {   /* gun down, a beat */
        if (a->actiontype == ACT_ATTACK || a->actiontype == ACT_ATTACKWALK) chrStopFiring(a);
        if (a->actiontype != ACT_STAND && a->actiontype != ACT_GOPOS && a->actiontype != ACT_RUNPOS) standStill(a);
        if (R.surT >= P4_SURRENDER_BEAT) { R.surSt = 1; R.surT = 0; runTo(a, R.kx, R.kz, SPEED_WALK); }
        return;
    }
    if (R.surSt == 1) {   /* the walk */
        if (distTo(a, R.kx, R.kz) < 4.0f || R.surT > 10 * TPS) {
            if (distTo(a, R.kx, R.kz) >= 4.0f) { R.surAssist++; placeChr(a, R.kx, P4_HALL_FLOOR, R.kz); }
            standStill(a); faceXZ(a, a->prop->pos.x / sc() + dx, a->prop->pos.z / sc() + dz);
            R.surSt = 2; R.surT = 0;
            return;
        }
        if (a->actiontype != ACT_GOPOS && a->actiontype != ACT_RUNPOS && R.surT % 30 < dt) runTo(a, R.kx, R.kz, SPEED_WALK);
        if (R.surT > 5 * TPS) glideStep(a, R.kx, R.kz, 1.0f);
        return;
    }
    if (R.surSt == 2) {   /* down on his knees */
        arkAiDirStance(a, ARK_STANCE_KNEEL);   /* GM-26: the director lets him kneel (and keeps him down) */
        if (a->actiontype == ACT_STAND) check_if_able_to_then_kneel(a);
        if (a->actiontype == ACT_KNEEL) { R.surSt = 3; R.kneelT = R.hT; printf(P4 ": Alec kneels in front of Ourumov (%.1f from him)\n", distTo(a, ox, oz)); }
        else if (R.surT > 40) { R.surSt = 3; R.kneelT = R.hT; R.surAssist++; printf(P4 ": Alec could not kneel (act %d) - stays down as he is\n", a->actiontype); }
        return;
    }
    if (a->actiontype != ACT_KNEEL && a->actiontype != ACT_DIE && a->actiontype != ACT_DEAD && a->actiontype == ACT_STAND) check_if_able_to_then_kneel(a);
    /* GM-26 (t938u): the hostage stays on his kneel spot - the original finale's distance to Ourumov. Rounds, the
     * crowd and the kneel clip's root motion shoved him 8-12 auth off it: back onto it (not while he dies) */
    arkAiAnchor(a, 1);
    if (R.ouruArrived && distTo(o, R.hx, R.hz) > 2.0f) {   /* and Ourumov over him stays on his spot in the middle */
        arkAiAnchor(o, 1);
        if (R.ouruPins++ < 4) printf(P4 ": Ourumov drifted %.1f off his spot - back onto it\n", distTo(o, R.hx, R.hz));
        placeChr(o, R.hx, P4_HALL_FLOOR, R.hz);
    }
    if (a->actiontype != ACT_DIE && a->actiontype != ACT_DEAD && distTo(a, R.kx, R.kz) > 2.0f) {
        if (R.kneelPins++ < 4) printf(P4 ": Alec drifted %.1f off his kneel spot - back onto it\n", distTo(a, R.kx, R.kz));
        placeChr(a, R.kx, P4_HALL_FLOOR, R.kz);
    }
}
static void addLeg(P4Storm *m, f32 x, f32 z) { if (m->nLeg < P4_MAXLEG) { m->lx[m->nLeg] = x; m->lz[m->nLeg] = z; m->nLeg++; } }
/* the route from where he is to the bottling floor; the hall slot is added on the way */
static void route(P4Storm *m, s32 fromRoom60)
{
    m->nLeg = 0; m->leg = 0; m->legT = 0; m->slot = 0;
    if (fromRoom60) { addLeg(m, 1985.0f, -447.0f); addLeg(m, 1950.0f, -520.0f); }
    else addLeg(m, 1848.0f, -547.0f);                                   /* room 62 -> room 61 through portal 79 */
    addLeg(m, R.dcx - R.dnx * 13.0f, R.dcz - R.dnz * 13.0f);           /* in front of the blown frame */
    addLeg(m, R.dcx + R.dnx * 18.0f, R.dcz + R.dnz * 18.0f);           /* through it onto the catwalk */
    addLeg(m, 1904.0f, -652.0f);                                       /* the top of flight 1 */
    addLeg(m, 1903.0f, -742.0f);                                       /* the landing */
    addLeg(m, 1872.0f, -655.0f);                                       /* the foot of flight 2 */
    addLeg(m, 1842.0f, -702.0f);                                       /* flight 3: the bottling floor */
    addLeg(m, 1874.0f, -840.0f);                                       /* south past the green circle */
}
static s32 claimNum(void)
{
    s32 n;
    for (n = 0; n < 40; n++) {
        s32 num = P4_CHR_STORM + R.nextNum++, i, used = 0;
        for (i = 0; i < g_NumChrSlots; i++) if (g_ChrSlots[i].model && g_ChrSlots[i].chrnum == num) { used = 1; break; }
        if (!used) return num;
    }
    return P4_CHR_STORM + 0x20;
}
static s32 addMember(ChrRecord *c, s32 src, s32 fromRoom60)
{
    P4Storm *m;
    if (!c || R.nS >= P4_MAXS) return -1;
    m = &R.s[R.nS];
    memset(m, 0, sizeof *m);
    m->c = c; m->num = c->chrnum; m->src = src; m->st = SS_RUN;
    route(m, fromRoom60);
    if (src != SRC_OURU) {   /* GM-26: his post in the film formation - the catwalk (every second man) or the line below the glass */
        f32 px, pz;
        s32 tier = (R.nS & 1) ? SQT_UPPER : SQT_LOWER, upTo = (fromRoom60 ? 2 : 1) + 1;
        if (facend_squad_join(c, tier, tier == SQT_UPPER ? R.dcx : 1700.0f, tier == SQT_UPPER ? R.dcz - 60.0f : -760.0f, &px, &pz, 1, "the storm")) {
            if (facend_squad_tier(c) == SQT_UPPER) m->nLeg = upTo + 1;   /* off the route on the catwalk */
            addLeg(m, px, pz); m->slot = 1;
        }
    }
    standStill(c); setAi(c, kP4Sleep);
    c->alertness = 255;
    c->chrflags &= ~CHRFLAG_CAN_SHOOT_CHRS;   /* they shoot at Bond only */
    if (src == SRC_OURU) c->chrflags |= CHRFLAG_INVINCIBLE;
    runTo(c, m->lx[0], m->lz[0], SPEED_SPRINT);
    return R.nS++;
}
/* a spawned soldier starts behind the blown door: room 60 (east, out of the hall's sight) or the back of room 62 */
static ChrRecord *spawnOne(s32 body, s32 num, s32 *fromRoom60)
{
    ChrRecord *c = portArkFacendSpawnSoldier(body, num);
    f32 bx, by, bz, d60, d62;
    if (!c) return NULL;
    bondAuth(&bx, &by, &bz);
    d60 = (bx - 2012.0f) * (bx - 2012.0f) + (bz + 447.0f) * (bz + 447.0f);
    d62 = (bx - 1600.0f) * (bx - 1600.0f) + (bz + 470.0f) * (bz + 470.0f);
    *fromRoom60 = d60 >= d62;
    if (arkAiPointSeen(*fromRoom60 ? 2012.0f : 1600.0f, P4_UPPER_FLOOR + 30.0f, *fromRoom60 ? -447.0f : -470.0f)) *fromRoom60 = !*fromRoom60;   /* GM-26: never in Bond's view */
    if (!placeChr(c, *fromRoom60 ? 2012.0f : 1600.0f, P4_UPPER_FLOOR, *fromRoom60 ? -447.0f : -470.0f)) {
        *fromRoom60 = !*fromRoom60;
        placeChr(c, *fromRoom60 ? 2012.0f : 1600.0f, P4_UPPER_FLOOR, *fromRoom60 ? -447.0f : -470.0f);
    }
    return c;
}
static s32 stormLive(void) { s32 i, n = 0; for (i = 0; i < R.nS; i++) if (i != R.ouruIdx && R.s[i].st != SS_DEAD) n++; return n; }
static s32 stormArrived(void) { s32 i, n = 0; for (i = 0; i < R.nS; i++) if (i != R.ouruIdx && R.s[i].st != SS_DEAD && R.s[i].arrived) n++; return n; }
static s32 stormDead(void) { s32 i, n = 0; for (i = 0; i < R.nS; i++) if (i != R.ouruIdx && R.s[i].st == SS_DEAD) n++; return n; }
static void stormStart(void)
{
    s32 i, from;
    ChrRecord *o = portArkFacendGlassChr(0);
    /* Ourumov: the glass room's, else a stand-in from the rooms behind */
    if (liveChr(o) && o->bodynum == BODY_Ourumov) R.ouruIdx = addMember(o, SRC_OURU, 0);
    else if ((o = spawnOne(BODY_Ourumov, P4_CHR_OURU, &from))) { R.ouruSpawned = 1; R.ouruIdx = addMember(o, SRC_OURU, from); }
    if (R.ouruIdx >= 0) { facend_role_bind(FACEND_ROLE_OURUMOV, R.s[R.ouruIdx].c, "package 4: Ourumov leads the storm"); printf(P4 ": Ourumov chr 0x%x (%s) leads the storm - immortal until the shot\n", (u32)(u16)R.s[R.ouruIdx].num, R.ouruSpawned ? "stand-in" : "the glass room's"); }
    else printf(P4 ": WARNING: no Ourumov for the storm\n");
    /* the glass squad's survivors in room 62 (not the jumpers: they are in the hall already) */
    for (i = 1; i < PORT_ARK_FE_N_GLASS && stormLive() < FACEND_P4_STORM_N; i++) {
        ChrRecord *c = portArkFacendGlassChr(i);
        f32 x, y, z;
        if (!liveChr(c) || facend_p3_is_jumper(c)) continue;
        authOf(c, &x, &y, &z);
        if (y < P4_UPPER_FLOOR - 40.0f) continue;   /* only the ones still up in the glass room */
        if (addMember(c, SRC_GLASS, 0) >= 0) { R.survivors++; facend_role_bind((FacendRole)(FACEND_ROLE_GLASS_0 + i - 1), c, "package 4: storm"); }
    }
    R.lastSpawnT = -1000;
    printf(P4 ": the storm: %d glass survivor(s), %d more come from the rooms behind\n", R.survivors, FACEND_P4_STORM_N - R.survivors);
}
static void reinforce(void)
{
    s32 from, idx, r;
    ChrRecord *c;
    if (R.stage != P4S_STORM || stormLive() >= FACEND_P4_STORM_N || R.spawned >= FACEND_P4_STORM_SPAWNS) return;
    if (R.spawned + R.survivors >= FACEND_P4_STORM_N) return;   /* GM-26: the first fill only - the fallen are replaced by the squad (port_ark_fin_squad.c) */
    if (R.absT - R.lastSpawnT < FACEND_P4_REINF_GAP) return;
    if (facend_slot_claimable() < 0) return;
    R.lastSpawnT = R.absT;
    if (!(c = spawnOne(BODY_Russian_Soldier, claimNum(), &from))) return;
    R.spawned++;
    if (!R.firstSpawnT) R.firstSpawnT = R.absT;
    if (!R.blasted) R.spawnBeforeBlast++;   /* GM-25 (t918u): reinforcements only through the blown door */
    if (stormDead() > 0) R.reinf++;
    idx = addMember(c, SRC_SPAWN, from);
    for (r = FACEND_ROLE_STORM_0; r <= FACEND_ROLE_STORM_LAST; r++) if (!facend_role_chr((FacendRole)r)) { facend_role_bind((FacendRole)r, c, "package 4: storm reinforcement"); break; }
    printf(P4 ": storm soldier %d (chr 0x%x) from %s%s\n", idx, (u32)(u16)c->chrnum, from ? "room 60" : "room 62", stormDead() ? " - reinforcement" : "");
}
static void arrive(P4Storm *m, s32 i)
{
    ChrRecord *c = m->c;
    f32 bx, by, bz;
    m->arrived = 1; m->st = SS_HOLD;
    standStill(c);
    bondAuth(&bx, &by, &bz);
    if (i == R.ouruIdx) {
        ChrRecord *a = alecC();
        R.ouruArrived = 1;
        if (a) faceXZ(c, a->prop->pos.x / sc(), a->prop->pos.z / sc());
        printf(P4 ": Ourumov in place behind Alec (%.1f %.1f) after %d ticks\n", R.hx, R.hz, m->t);
        return;
    }
    faceXZ(c, bx, bz);
    if (R.stage == P4S_STORM) splitAim(c, i);   /* GM-28 v2: aim only - half on Alec, half on Bond */
    printf(P4 ": storm soldier %d in place (%.1f %.1f) after %d ticks\n", i, m->lx[m->nLeg - 1], m->lz[m->nLeg - 1], m->t);
}
static void tickMember(P4Storm *m, s32 i, s32 dt)
{
    ChrRecord *c = m->c;
    f32 x, z, bx, by, bz, cx, cy, cz;
    if (m->st == SS_DEAD) return;
    if (!c || c->chrnum != m->num || !liveChr(c)) { m->st = SS_DEAD; printf(P4 ": storm %s %d (chr 0x%x) down\n", i == R.ouruIdx ? "Ourumov" : "soldier", i, (u32)(u16)m->num); return; }
    m->t += dt;
    if (i == R.ouruIdx) c->chrflags |= CHRFLAG_INVINCIBLE;
    if (i == R.ouruIdx && R.stormOn && !R.ouruReach) {   /* GM-28 t1016u: how fast he comes down (run, not walk) */
        f32 ox, oy, oz; authOf(c, &ox, &oy, &oz);
        if (R.ouruMeasOn && m->st == SS_RUN && !R.exSt) { f32 dd = sqrtf((ox - R.ouruLx) * (ox - R.ouruLx) + (oz - R.ouruLz) * (oz - R.ouruLz)); if (dd < 20.0f) { R.ouruDist += dd; R.ouruMoveT += dt; } }
        R.ouruLx = ox; R.ouruLz = oz; R.ouruMeasOn = 1;
    }
    /* GM-28 t1016u: his #10 execution beat (a man fired at Bond) holds the run; it goes on after the turn back */
    if (i == R.ouruIdx && R.exSt && m->st == SS_RUN) { R.ouruExHoldT += dt; R.ouruResume = 1; return; }
    if (i == R.ouruIdx && R.ouruResume && m->st == SS_RUN) { R.ouruResume = 0; runTo(c, m->lx[m->leg], m->lz[m->leg], SPEED_SPRINT); }
    if (m->st == SS_HOLD) {
        /* GM-28 #6: a storm man on a catwalk post keeps his place in the line (pushed / knocked off it: back onto it) */
        if (i != R.ouruIdx && i != R.nervIdx && m->arrived && m->nLeg > 0 && facend_squad_tier(c) == SQT_UPPER
            && (R.rogueNum < 0 || (s32)(u16)c->chrnum != R.rogueNum) && (s32)(u16)c->chrnum != R.exNum) {
            f32 pd = distTo(c, m->lx[m->nLeg - 1], m->lz[m->nLeg - 1]);
            arkAiAnchor(c, 1);
            if (pd > 2.5f && pd <= 16.0f && c->actiontype != ACT_GOPOS && c->actiontype != ACT_RUNPOS) {   /* a small creep: slid back, the aim goes on */
                f32 ax, ay, az, st = 0.5f * (f32)dt;
                authOf(c, &ax, &ay, &az);
                if (st > pd - 1.0f) st = pd - 1.0f;
                placeChr(c, ax + (m->lx[m->nLeg - 1] - ax) / pd * st, ay - 22.0f, az + (m->lz[m->nLeg - 1] - az) / pd * st);
            } else if (pd > 16.0f && c->actiontype != ACT_GOPOS && c->actiontype != ACT_RUNPOS) {
                if (m->drifts++ < 3) printf(P4 ": GM-28 #6: storm soldier %d %.1f off his catwalk post - back onto it\n", i, distTo(c, m->lx[m->nLeg - 1], m->lz[m->nLeg - 1]));
                m->st = SS_RUN; m->leg = m->nLeg - 1; m->legT = 0; m->assist = 0; m->bestD = 0; m->noProgT = 0;
                runTo(c, m->lx[m->leg], m->lz[m->leg], SPEED_WALK);
            }
        }
        return;
    }
    bondAuth(&bx, &by, &bz); authOf(c, &cx, &cy, &cz);
    /* What-If: Bond meets them on the way (room 61, the stairs): they stop and fight him there; Ourumov carries on */
    if (i != R.ouruIdx && R.stage == P4S_STORM) {
        f32 d2 = (bx - cx) * (bx - cx) + (bz - cz) * (bz - cz);
        if (m->st == SS_RUN && d2 < 55.0f * 55.0f && fabsf(by - cy) < 40.0f) {
            m->st = SS_ENGAGE; m->engT = 0; R.engaged++;
            standStill(c); setAi(c, kP4Fight); c->seen_bond_time = g_GlobalTimer;
            printf(P4 ": storm soldier %d meets Bond on the way (room %d, %.0f off) - fights him there\n", i, bondRoom(), sqrtf(d2));
            return;
        }
        if (m->st == SS_ENGAGE) {
            m->engT += dt;
            if (m->engT > 4 * TPS && d2 > 110.0f * 110.0f) { m->st = SS_RUN; setAi(c, kP4Sleep); standStill(c); runTo(c, m->lx[m->leg], m->lz[m->leg], SPEED_SPRINT); }
            return;
        }
    }
    if (m->st == SS_ENGAGE) { m->st = SS_RUN; setAi(c, kP4Sleep); }
    /* the hall slot is chosen when he gets to the bottling floor (Bond's position then) */
    if (m->leg == m->nLeg - 1 && !m->slot) {
        if (i == R.ouruIdx) { ouruSpotAlec(); addLeg(m, R.hx, R.hz); }   /* GM-28 t1016u: he runs straight to Alec */
        else { f32 sx, sz; pickSlot(i, &sx, &sz); addLeg(m, sx, sz); }
        m->slot = 1;
    }
    x = m->lx[m->leg]; z = m->lz[m->leg];
    /* GM-28 #12: a soldier standing on his catwalk post (route finder gave up a few auth short): he is there - aim */
    if (i != R.ouruIdx && m->leg == m->nLeg - 1 && m->slot && c->actiontype != ACT_GOPOS && c->actiontype != ACT_RUNPOS
        && arkAiDirState(c) != ARK_DIR_MOVING && distTo(c, x, z) <= 10.0f) { arrive(m, i); return; }
    /* GM-28 t1016u: Ourumov sprints his legs - a looser waypoint (the stock go-pos stops ~12 short) and a fast assist */
    if (distTo(c, x, z) < (m->leg == m->nLeg - 1 && m->slot ? 6.0f : i == R.ouruIdx ? 14.0f : 10.0f)) {
        if (m->leg == m->nLeg - 1 && m->slot) { arrive(m, i); return; }
        m->leg++; m->legT = 0; m->assist = 0; m->bestD = 0; m->noProgT = 0;
        runTo(c, m->lx[m->leg], m->lz[m->leg], SPEED_SPRINT);
        return;
    }
    m->legT += dt;
    if (c->actiontype != ACT_GOPOS && c->actiontype != ACT_RUNPOS && (m->legT % 30) < dt) runTo(c, x, z, SPEED_SPRINT);
    if (i == R.ouruIdx) {   /* GM-28 t1016u: no progress on his leg for 1/3 s (the route finder gave up / runs on the spot): the glide */
        f32 d0 = distTo(c, x, z);
        if (m->leg != R.ouLeg || d0 < R.ouBestD - 0.5f) { R.ouLeg = m->leg; R.ouBestD = d0; R.ouNoProgT = 0; } else R.ouNoProgT += dt;
    }
    if (m->legT > 5 * TPS || (i == R.ouruIdx && (m->assist || (m->legT > 20 && R.ouNoProgT > 20)))) {   /* stalled on this leg: walk him along it */
        f32 d = distTo(c, x, z);
        s32 moved;
        if (!m->assist++) { R.stormAssist++; printf(P4 ": storm %d slow on leg %d (%.1f off, act %d) - assist steps\n", i, m->leg, d, c->actiontype); }
        moved = glideStep(c, x, z, 2.5f);
        /* GM-14 QA (finp4 leg 1, 3 of 3 runs): the glide only steps onto floor; at the room-62 glass wall the straight
         * step has no tile, so Ourumov stood 34 auth short of portal 79 for the whole storm (60 s timeout, hostage
         * without his men). No floor on the step or no progress for 2 s: set him on the leg's own point (on the
         * route, so it has floor), else go on to the next leg. */
        if (m->bestD <= 0.0f || d < m->bestD - 1.0f) { m->bestD = d; m->noProgT = 0; } else m->noProgT += dt;
        if (!moved || m->noProgT > 2 * TPS) {
            f32 ax, ay, az;
            authOf(c, &ax, &ay, &az);
            m->snaps++; m->noProgT = 0; m->bestD = 0;
            if (placeChr(c, x, ay - 22.0f, z) || placeChr(c, x, P4_UPPER_FLOOR, z))
                printf(P4 ": storm %s %d stuck on leg %d (%.1f off, %s) - set on the leg point\n", i == R.ouruIdx ? "Ourumov" : "soldier", i, m->leg, d, moved ? "no progress 2 s" : "no floor on the step");
            else if (m->leg < m->nLeg - 1) {
                printf(P4 ": storm %s %d stuck on leg %d (%.1f off) - no floor at the leg point, next leg\n", i == R.ouruIdx ? "Ourumov" : "soldier", i, m->leg, d);
                m->leg++; m->legT = 0; m->assist = 0;
                runTo(c, m->lx[m->leg], m->lz[m->leg], SPEED_SPRINT);
            }
        }
    }
}
static void alecHold(ChrRecord *a)
{
    f32 bx, by, bz;
    if (!a) return;
    a->chrflags |= CHRFLAG_INVINCIBLE;
    if (a->actiontype == ACT_ATTACK || a->actiontype == ACT_ATTACKWALK) chrStopFiring(a);
    if (a->actiontype != ACT_STAND && a->actiontype != ACT_GOPOS && a->actiontype != ACT_RUNPOS) standStill(a);
    bondAuth(&bx, &by, &bz);
    if (a->actiontype == ACT_STAND) faceXZ(a, bx, bz);
}
/* GM-25 (Rudi t918u): the landed jumpers stay in their line below the glass and keep their guns on Alec - aim only,
 * no fire - until the brief volley after the shot (shotBeat); was: they fought Bond from the storm on */
static void jumpersToBond(void)
{
    s32 i, n = 0;
    ChrRecord *a = alecC();
    for (i = 0; i < FACEND_P3_SLOTS; i++) {
        ChrRecord *c = facend_p3_jumper(i);
        if (!liveChr(c)) continue;
        if (c->ailist != (AIRecord *)kP4Sleep) { setAi(c, kP4Sleep); n++; }
        if (c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS) continue;
        if (a) arkAiDirAim(c, TARGET_CHR, a->chrnum, 0);   /* GM-26: the director keeps the aim */
    }
    if (n) { R.jumpersFight += n; printf(P4 ": %d landed jumper(s) hold their line, guns on Alec (aim only)\n", n); }
}
/* hold: every soldier of the storm (and the landed jumpers) keeps his gun on Bond, aim only */
static void holdAim(ChrRecord *c)
{
    if (!liveChr(c)) return;
    if (R.rogueNum >= 0 && (s32)(u16)c->chrnum == R.rogueNum) return;   /* GM-28 #10: the test's rogue fires on */
    if (c->ailist != (AIRecord *)kP4Sleep) setAi(c, kP4Sleep);
    if (c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS) return;
    arkAiDirAim(c, TARGET_BOND, 0, 0);   /* GM-26: the director keeps the aim (after a hit reaction too) */
}
static void allFight(void)
{
    s32 i;
    for (i = 0; i < R.nS; i++) {
        ChrRecord *c = R.s[i].c;
        if (R.s[i].st == SS_DEAD || !liveChr(c) || c->chrnum != R.s[i].num) continue;
        chrStopFiring(c);
        if (R.s[i].st == SS_RUN) R.s[i].st = SS_HOLD;
        setAi(c, kP4Fight); c->seen_bond_time = g_GlobalTimer;
    }
    for (i = 0; i < FACEND_P3_SLOTS; i++) { ChrRecord *c = facend_p3_jumper(i); if (c) { chrStopFiring(c); setAi(c, kP4Fight); c->seen_bond_time = g_GlobalTimer; } }
}

/* ------------------------------------------------------------------ GM-28 #9 / #10: the fire gate */
/* Rudi t984u: from the seal on nobody fires at Bond until he presses the conveyor button (and the soldiers' look round
 * at the noise is over) - the nervous soldier of the film beat is the one scripted exception. */
s32 facend_fire_gate(void)
{
    FacendPhase ph = facend_phase();
    if (!live() || ph < FACEND_PHASE_SEAL_AND_SPRINT || ph > FACEND_PHASE_DONE) return 0;
    if (R.armedFail) return 0;   /* GM-28 (t1000u): Bond drew his weapon - fire free */
    return !facend_esc_fire_free();
}
static s32 nervAllowed(ChrRecord *c)
{
    return c && R.stage == P4S_SHOT && R.seq >= 6 && R.seq < 8 && R.nervFired && (s32)(u16)c->chrnum == (s32)(u16)R.nervNum;
}
static s32 isOuru(ChrRecord *c) { return c && c == facend_role_chr(FACEND_ROLE_OURUMOV); }
/* a heading step toward x/z, at most maxStep rad; 1 = on it (within 0.06 rad) */
static s32 turnStep(ChrRecord *c, f32 x, f32 z, f32 maxStep)
{
    f32 ax, ay, az, want, cur, d;
    if (!c || !c->model || !c->prop) return 1;
    authOf(c, &ax, &ay, &az);
    if ((x - ax) * (x - ax) + (z - az) * (z - az) < 1e-4f) return 1;
    want = atan2f(x - ax, z - az); cur = getsubroty(c->model);
    d = want - cur;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    if (fabsf(d) <= 0.06f) { setsubroty(c->model, want); return 1; }
    if (d > maxStep) d = maxStep; else if (d < -maxStep) d = -maxStep;
    if (fabsf(d) > R.turnMaxStep) R.turnMaxStep = fabsf(d);
    setsubroty(c->model, cur + d);
    return 0;
}
/* GM-28 #5: a hold soldier whose stock aim does not turn him (seen: aim only on Bond, 1.57 rad off for seconds) - a
 * smooth heading step onto Bond (not counted as Ourumov's turn) */
static void holdFace(ChrRecord *c, f32 x, f32 z, s32 dt)
{
    f32 ax, ay, az, want, cur, d, mx = 0.07f * (f32)(dt > 0 ? dt : 1);
    if (!liveChr(c) || !c->model || !c->prop || dying(c)) return;
    if (c->actiontype != ACT_ATTACK && c->actiontype != ACT_STAND) return;
    authOf(c, &ax, &ay, &az);
    if ((x - ax) * (x - ax) + (z - az) * (z - az) < 1.0f) return;
    want = atan2f(x - ax, z - az); cur = getsubroty(c->model);
    d = want - chrlvGetSubrotySideback(c);   /* the gun's heading (the firing anim's angle offset: some stances stand side-on) */
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    if (fabsf(d) <= 0.35f) return;   /* the stock aim does the rest */
    if (d > mx) d = mx; else if (d < -mx) d = -mx;
    setsubroty(c->model, cur + d);
    R.holdFaced++;
}
static void ouruTurnPrep(ChrRecord *o)
{
    if (!o) return;
    if (o->actiontype == ACT_ATTACK || o->actiontype == ACT_ATTACKWALK) chrStopFiring(o);
    if (o->actiontype != ACT_STAND) standStill(o);
}
/* chraction.c: every real round of a chr (the hit roll is next). 1 = the round is void. While the gate holds, a round at
 * Bond from anybody but the scripted nervous soldier is void - and Ourumov (when he is in the hall) shoots that man. */
static s32 s_rsNum = -1, s_rsT = -1;
extern void facend_alec_round_seen(ChrRecord *self);
s32 portArkFinRoundVoid(ChrRecord *self)
{
    if (!self || !live() || self->prop == NULL || self->prop->type == PROP_TYPE_VIEWER) return 0;
    facend_alec_round_seen(self);
    if (self->actiontype != ACT_ATTACK && self->actiontype != ACT_ATTACKWALK) return 0;
    if (!(self->act_attack.attacktype & TARGET_BOND)) return 0;
    s_rsNum = (s32)(u16)self->chrnum; s_rsT = g_GlobalTimer;
    if (nervAllowed(self)) { R.nervRounds++; return 0; }   /* (counted with the gate open too - the What-If leg) */
    if (!facend_fire_gate()) return 0;
    R.gateVoided++;
    if (R.gateVoided <= 8) printf(P4 ": GM-28 safety net: chr 0x%x fired at Bond before the button (phase %s) - the round is void\n", (u32)(u16)self->chrnum, facend_phase_name(facend_phase()));
    self->act_attack.attacktype |= TARGET_AIM_ONLY;
    if ((s32)(u16)self->chrnum == R.voidLast) R.voidRun++; else { R.voidLast = (s32)(u16)self->chrnum; R.voidRun = 1; R.voidChrs++; }
    if ((s32)(u16)self->chrnum != R.rogueNum && R.voidRun > R.voidRunMax) R.voidRunMax = R.voidRun;
    if (!isOuru(self) && (s32)(u16)self->chrnum != R.rogueNum) {   /* GM-28: the burst ends at once, his AI is locked (aim only) */
        chrStopFiring(self); setAi(self, kP4Sleep);
        actor_aim_at_actor(self, TARGET_BOND | TARGET_AIM_ONLY, 0);
        arkAiDirAim(self, TARGET_BOND, 0, 0);
    }
    if ((s32)(u16)self->chrnum == R.rogueNum && R.voidRun == 1)
        printf(P4 ": GM-28 #10 diag: rogue void - exSt %d stage %s ouru %d turnSt %d\n", R.exSt, kStage[R.stage], liveChr(ouruC()), R.turnSt);
    if (!isOuru(self) && !R.exSt && R.stage >= P4S_STORM && liveChr(ouruC()) && R.turnSt != 1 && R.turnSt != 2 && R.turnSt != 3) {
        R.exNum = (s32)(u16)self->chrnum; R.exSt = 1; R.exT = 0;
        printf(P4 ": GM-28 safety net: Ourumov turns on chr 0x%x (he fired at Bond)\n", (u32)(u16)self->chrnum);
    } else if (!isOuru(self) && !R.exSt) R.exVoidNum++;
    return 1;
}
/* port_ark_fin_bomb.c facend_bomb_bond_shield: 1 = this hit on Bond goes through the shield (the nervous soldier's
 * real burst of the film beat, at most FACEND_P4_NERV_HITS hits) */
s32 facend_p4_bond_hit_through(void)
{
    if (s_rsT != g_GlobalTimer || s_rsNum != (s32)(u16)R.nervNum || R.nervNum < 0) return 0;
    if (!(R.stage == P4S_SHOT && R.seq >= 6 && R.seq < 8) || R.nervHitsLeft <= 0) return 0;
    R.nervHitsLeft--; R.nervBondHits++;
    printf(P4 ": the nervous soldier's round hits Bond (%d)\n", R.nervBondHits);
    return 1;
}
/* GM-28 #12: 1 = a storm soldier still on his way (not yet on his post) - the squad does not count him on the railing line */
s32 facend_p4_storm_in_transit(ChrRecord *c)
{
    s32 i;
    if (!c) return 0;
    for (i = 0; i < R.nS; i++) if (i != R.ouruIdx && R.s[i].c == c && R.s[i].num == c->chrnum) return R.s[i].st != SS_DEAD && !R.s[i].arrived;
    return 0;
}
static ChrRecord *chrByNum(s32 num)
{
    s32 i;
    for (i = 0; i < g_NumChrSlots; i++) if (g_ChrSlots[i].model && (s32)(u16)g_ChrSlots[i].chrnum == num) return &g_ChrSlots[i];
    return NULL;
}
/* GM-28 #10: Ourumov's execution of a man who fired at Bond: a smooth turn, his round, a slow turn back to Bond */
static void exTick(s32 dt)
{
    ChrRecord *o = ouruC(), *v = R.exNum >= 0 ? chrByNum(R.exNum) : NULL;
    f32 bx, by, bz;
    if (!R.exSt) return;
    R.exT += dt;
    if (!liveChr(o)) { R.exSt = 0; return; }
    if (R.exSt == 1) {
        if (!liveChr(v)) { R.exSt = 4; R.exT = 0; return; }
        ouruTurnPrep(o);
        if (turnStep(o, v->prop->pos.x / sc(), v->prop->pos.z / sc(), FACEND_P4_TURN_STEP) || R.exT > 90) {
            o->chrflags |= CHRFLAG_CAN_SHOOT_CHRS;
            actor_aim_at_actor(o, TARGET_CHR, v->chrnum); R.exSt = 2; R.exT = 0;
        }
        return;
    }
    if (R.exSt == 2) {
        if (R.exT >= 14 || !liveChr(v)) {
            if (liveChr(v)) {
                coord3d dir;
                dir.x = v->prop->pos.x - o->prop->pos.x; dir.y = 0.0f; dir.z = v->prop->pos.z - o->prop->pos.z;
                v->chrflags &= ~CHRFLAG_INVINCIBLE;
                if (v->maxdamage < 1.0f) v->maxdamage = 4.0f;
                v->damage = v->maxdamage;
                handles_shot_actors(v, HIT_CHEST, &dir, ITEM_WPPK, 0);
                R.exDone++;
                printf(P4 ": GM-28 safety net: Ourumov's round drops chr 0x%x\n", (u32)(u16)R.exNum);
            }
            R.exSt = 3; R.exT = 0;
        }
        return;
    }
    if (R.exSt == 3) { if (R.exT >= 20) { ouruTurnPrep(o); o->chrflags &= ~CHRFLAG_CAN_SHOOT_CHRS; R.exSt = 4; R.exT = 0; } return; }
    if (R.exSt == 4) {
        bondAuth(&bx, &by, &bz);
        ouruTurnPrep(o);
        if (turnStep(o, bx, bz, FACEND_P4_TURN_BACK) || R.exT > 150) {
            actor_aim_at_actor(o, TARGET_BOND | TARGET_AIM_ONLY, 0);
            R.exSt = 0; R.exNum = -1;
        }
    }
}
/* every tick: anybody attacking Bond while the gate holds aims only (the finale's own men get their scene list), and
 * the hold of the film beat keeps every gun on Bond (#5); a sampled count of soldiers looking away */
static void gateTick(s32 dt)
{
    s32 g = facend_fire_gate(), i;
    if (R.gateWas && !g) {
        R.gateOpenT = R.absT;
        printf(P4 ": GM-28: the fire gate opens (the button is pressed, the distraction over) - stage %s seq %d\n", kStage[R.stage], R.seq);
        if (R.stage == P4S_STORM || R.stage == P4S_DONE || (R.stage == P4S_SHOT && R.seq >= 11)) allFight();
    }
    if (!R.gateWas && g) printf(P4 ": GM-28: the fire gate holds - nobody fires at Bond until the conveyor button\n");
    R.gateWas = g;
    if (!g) return;
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        if (!c->model || !c->prop || c->prop->type == PROP_TYPE_VIEWER || !liveChr(c)) continue;
        if (c->actiontype != ACT_ATTACK && c->actiontype != ACT_ATTACKWALK) continue;
        if (!(c->act_attack.attacktype & TARGET_BOND) || (c->act_attack.attacktype & TARGET_AIM_ONLY)) continue;
        if (nervAllowed(c) || (s32)(u16)c->chrnum == R.rogueNum) continue;   /* (the #10 test's rogue fires on) */
        c->act_attack.attacktype |= TARGET_AIM_ONLY;
        /* GM-28 (Rudi t996u): his own AI is locked until the button - the scene list, gun on Bond (aim only) */
        chrStopFiring(c); setAi(c, kP4Sleep); arkAiDirAim(c, TARGET_BOND, 0, 0);
        if (R.gateSwept++ < 12) printf(P4 ": GM-28 fire gate: chr 0x%x attacked Bond - his AI is locked (aim only)\n", (u32)(u16)c->chrnum);
    }
}
/* GM-28 #10 test: an arrived storm soldier (not the nervous one) opens real fire on Bond against the gate - a glitched
 * man; the round hook voids it and Ourumov shoots him. 1 = started */
s32 facend_p4_test_rogue(void)
{
    s32 i, pass;
    static s32 s_adopt;
    for (pass = 0; pass < 2; pass++) for (i = 0; i < R.nS; i++) {   /* GM-28 #10: one who sees Bond (a burst that can reach him) */
        ChrRecord *c = R.s[i].c;
        if (i == R.ouruIdx || i == R.nervIdx || R.s[i].st == SS_DEAD || !liveChr(c) || c->chrnum != R.s[i].num || !R.s[i].arrived) continue;
        if (pass == 0 && !chrCanSeeBond(c)) continue;
        if (pass == 1 && !s_adopt) { s_adopt = 1; if (adoptSquad() >= 0) { s32 r = facend_p4_test_rogue(); s_adopt = 0; return r; } }
        R.rogueNum = (s32)(u16)c->chrnum; R.rogueT = R.absT; R.rogueSaw = chrCanSeeBond(c);
        c->ailist = (AIRecord *)kP4Sleep; c->aioffset = 0; c->sleep = 0;
        arkAiSetMode(c, ARK_AI_DIRECTOR, "p4: TEST rogue");
        chrStopFiring(c); arkAiDirAim(c, TARGET_BOND, 0, 1);
        printf(P4 ": TEST: storm soldier %d (chr 0x%x) goes rogue - real fire at Bond before the button\n", i, (u32)(u16)c->chrnum);
        s_adopt = 0;
        return 1;
    }
    s_adopt = 0;
    if (adoptSquad() >= 0) return facend_p4_test_rogue();
    return 0;
}
/* ------------------------------------------------------------------ hits (4.6) */
/* Ourumov and Alec are invincible here: the stock hit path counts the argh (numarghs) and returns before any
 * damage, so their hits are read from that counter; only Bond fires at them (the storm aims at Bond only) */
static void watchArghs(void)
{
    ChrRecord *o = ouruC(), *a = alecC();
    s32 dO = 0, dA = 0;
    if (o != R.arghO) { R.arghO = o; R.ouruArgh = o ? o->numarghs : 0; }   /* a newly bound chr starts from his count */
    else if (o) { dO = (u8)(o->numarghs - R.ouruArgh); R.ouruArgh = o->numarghs; }
    if (a != R.arghA) { R.arghA = a; R.alecArgh = a ? a->numarghs : 0; }
    else if (a) { dA = (u8)(a->numarghs - R.alecArgh); R.alecArgh = a->numarghs; }
    if (dO > 8) dO = 0;
    if (dA > 8) dA = 0;
    if (!dO && !dA) return;
    if (R.stage == P4S_HOSTAGE) {
        R.ouruHitsHostage += dO; R.alecHitsHostage += dA;
        printf(P4 ": What-If: Bond hits %s during the countdown - Ourumov executes Alec at once\n", dO ? "Ourumov" : "Alec");
        if (!R.executed) { R.execEarly = 1; }
    } else if (R.stage == P4S_STORM || R.stage == P4S_BLAST_WAIT) {
        R.ouruHitsStorm += dO; R.alecHitsStorm += dA;
        printf(P4 ": What-If: Bond hits %s during the storm - %s\n", dO ? "Ourumov" : "Alec", dO ? "he is immortal until the shot, the storm carries on" : "Alec stays up");
    }
}
void facend_p4_note_hit(ChrRecord *c, s32 byPlayer) { (void)c; (void)byPlayer; }   /* the storm soldiers take stock hits */
s32 facend_p4_test_bond_hits(s32 who)
{
    ChrRecord *c = who == 0 ? ouruC() : alecC();
    coord3d dir;
    if (!liveChr(c)) return 0;
    dir.x = 0.0f; dir.y = 0.0f; dir.z = 1.0f;
    if (g_CurrentPlayer && g_CurrentPlayer->prop) { dir.x = c->prop->pos.x - g_CurrentPlayer->prop->pos.x; dir.z = c->prop->pos.z - g_CurrentPlayer->prop->pos.z; }
    printf(P4 ": TEST: Bond's round hits %s\n", who == 0 ? "Ourumov" : "Alec");
    handles_shot_actors(c, HIT_CHEST, &dir, ITEM_WPPK, 1);
    return 1;
}
ChrRecord *facend_p4_ourumov(void) { return ouruC(); }
s32 facend_p4_test_bond_kills(s32 n)
{
    s32 i, k = 0;
    for (i = 0; i < R.nS && k < n; i++) {
        ChrRecord *c = R.s[i].c;
        coord3d dir;
        if (i == R.ouruIdx || R.s[i].st == SS_DEAD || !liveChr(c) || c->chrnum != R.s[i].num) continue;
        c->chrflags &= ~CHRFLAG_INVINCIBLE;
        c->damage = c->maxdamage > 0.5f ? c->maxdamage : 4.0f;
        dir.x = 0.0f; dir.y = 0.0f; dir.z = 1.0f;
        if (g_CurrentPlayer && g_CurrentPlayer->prop) { dir.x = c->prop->pos.x - g_CurrentPlayer->prop->pos.x; dir.z = c->prop->pos.z - g_CurrentPlayer->prop->pos.z; }
        handles_shot_actors(c, HIT_CHEST, &dir, ITEM_WPPK, 1);
        k++;
    }
    printf(P4 ": TEST: Bond kills %d storm soldier(s)\n", k);
    return k;
}

/* ------------------------------------------------------------------ GM-28 v2 (Rudi t997u - t1000u) */
/* the storm on the railing: half the guns on Alec, half on Bond (Q2); Alec fights on until >= 5 live men stand on
 * the railing at once (t997u / t998u) or, 60 s after the blast, he is out of ammo (t999u); then hands up, he waits,
 * Ourumov walks up to him, and only then the countdown. From the surrender to DONE Bond must be unarmed - the Statue
 * Park rule (stock ai if_bond_has_item_equipped(ITEM_UNARMED)): armed -> Ourumov shoots Alec, mission failed. */
static void shootAlec(void);
static ModelAnimation *p4StockAnim(s32 id)
{
    if (id < 0 || id >= ANIM_MAX) return NULL;
    if (animation_table_ptrs1[id] == 0 || animation_table_ptrs1[id] == 1) return NULL;
    return (ModelAnimation *)animation_table_ptrs1[id];
}
static void splitAim(ChrRecord *c, s32 idx)
{
    ChrRecord *a = alecC();
    if (!liveChr(c)) return;
    if (R.rogueNum >= 0 && (s32)(u16)c->chrnum == R.rogueNum) return;   /* GM-28 #10: the test's rogue fires on */
    if (c->ailist != (AIRecord *)kP4Sleep) setAi(c, kP4Sleep);
    if (c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS) return;
    if (arkAiDirState(c) == ARK_DIR_MOVING || arkAiDirState(c) == ARK_DIR_BLOCKED) arkAiDirHold(c);   /* GM-28 #12: a blocked walk too (seen: dir 3, standing, aim never taken); Q2: a finished walk still marked moving kept his aim off (seen: railing men aiming nowhere) */
    if (a && liveChr(a) && !R.alecHitDone && facend_squad_split_alec(c, idx)) arkAiDirAim(c, TARGET_CHR, a->chrnum, 0);
    else arkAiDirAim(c, TARGET_BOND, 0, 0);
}
static void handsUp(ChrRecord *a)
{
    ModelAnimation *an = p4StockAnim(ANIM_surrendering_armed);
    f32 end;
    if (!a || !a->model || !an) return;
    chrStopFiring(a);
    modelSetAnimation(a->model, an, 0, 0.0f, 0.5f, 16.0f);
    end = modelGetAnimEndFrame(a->model);
    modelSetAnimation(a->model, an, 0, end * 0.45f, 0.0f, 0.0f);   /* the hands-up pose held (as port_ark_scene.c) */
    a->chrflags &= ~CHRFLAG_02000000;
    a->actiontype = ACT_ANIM;
    a->act_anim.unk02c = 0; a->act_anim.holdLastFrame = 1; a->act_anim.playSfx = 0; a->act_anim.idleOnEnd = 0; a->act_anim.noTranslate = 1;
    a->sleep = 0;
}
/* Ourumov's spot: behind Alec as Bond sees him, the original finale's hostage distance */
static void ouruSpotAlec(void)
{
    ChrRecord *a = alecC();
    f32 ax, ay, az, bx, by, bz, dx, dz, l, kf = kneelFront();
    s32 k;
    if (!a) return;
    authOf(a, &ax, &ay, &az); bondAuth(&bx, &by, &bz);
    dx = ax - bx; dz = az - bz; l = sqrtf(dx * dx + dz * dz); if (l < 1.0f) { dx = 0; dz = -1; l = 1; }
    dx /= l; dz /= l;
    for (k = 0; k < 15; k++) {
        f32 d = kf + (f32)((k / 5) * 4), side = (f32)((k % 5) - 2) * 8.0f;
        f32 x = ax + dx * d - dz * side, z = az + dz * d + dx * side;
        if (hallSpot(x, z)) { R.hx = x; R.hz = z; R.ouruMid = 0; printf(P4 ": GM-28: Ourumov's spot %.1f %.1f - behind Alec, %.1f from him\n", x, z, sqrtf((x - ax) * (x - ax) + (z - az) * (z - az))); return; }
    }
    R.hx = ax + dx * kf; R.hz = az + dz * kf;
    printf(P4 ": GM-28: Ourumov's spot %.1f %.1f (no clear floor found - straight behind Alec)\n", R.hx, R.hz);
}
static void surrender(ChrRecord *a, s32 why, s32 rail)
{
    ChrRecord *o = ouruC();
    R.sur = 1; R.surWhy = why; R.surAt = R.stT; R.surRail = rail; R.railMaxPre = R.railMax;
    if (a) { setAi(a, kP4Sleep); a->chrflags |= CHRFLAG_INVINCIBLE; handsUp(a); }
    hudmsgTopShow(why == 3 ? "Ourumov: Drop it, Alec!\n" : "Alec: I'm out!\n");
    printf(P4 ": GM-28 SURRENDER (%s): %d men on the railing (most at once before %d), %d ticks after the blast - Alec's hands up\n",
           why == 3 ? "Ourumov is down in the hall (t1016u)" : why == 4 ? "Ourumov late - timeout" : why == 1 ? ">= 5 on the railing" : "out of ammo", rail, R.railMax, R.absT - R.blastT);
    ouruSpotAlec();
    if (o && R.ouruIdx >= 0) {
        P4Storm *m = &R.s[R.ouruIdx];
        if (!m->slot) { addLeg(m, R.hx, R.hz); m->slot = 1; }
        else { m->lx[m->nLeg - 1] = R.hx; m->lz[m->nLeg - 1] = R.hz; }
        R.ouruArrived = 0; m->arrived = 0;
        if (m->st == SS_HOLD) { m->st = SS_RUN; m->leg = m->nLeg - 1; m->legT = 0; m->bestD = 0; m->noProgT = 0; }
        runTo(o, m->lx[m->leg], m->lz[m->leg], SPEED_SPRINT);   /* GM-28 t1016u: he comes running */
        printf(P4 ": GM-28: Ourumov runs up to Alec (leg %d of %d)\n", m->leg, m->nLeg);
    }
}
static ChrRecord *stormTarget(ChrRecord *a)
{
    s32 i; ChrRecord *best = NULL, *o = ouruC(); f32 bd = 1e30f, ax, ay, az;
    authOf(a, &ax, &ay, &az);
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i]; f32 x, y, z, d;
        if (!c->model || !c->prop || c == a || c == o || !liveChr(c) || !facend_squad_member(c)) continue;
        authOf(c, &x, &y, &z); d = (x - ax) * (x - ax) + (z - az) * (z - az);
        if (facend_squad_tier(c) == SQT_UPPER) d += 1e8f;   /* GM-28 (t998u): the men coming down / on the floor first - the railing fills (Bond decides) */
        if (d < bd) { bd = d; best = c; }
    }
    return best;
}
/* Alec in the storm (before / instead of the surrender): he fights on - the landed jumpers first, then the squad */
static void alecStormTick(ChrRecord *a, s32 dt)
{
    s32 rail;
    if (!a) return;
    a->chrflags |= CHRFLAG_INVINCIBLE;
    rail = facend_squad_rail();
    if (!R.sur) {
        if (rail > R.railMax) R.railMax = rail;
        /* GM-28 (Rudi t1016u): Alec gives up when Ourumov is down in the hall (he ran down the stairs after the blast);
         * the old railing count (t997u) / 60 s ammo (t999u) triggers are gone */
        if (R.stormOn && R.ouruIdx >= 0 && ouruC()) {
            P4Storm *om = &R.s[R.ouruIdx];
            f32 ox, oy, oz; authOf(ouruC(), &ox, &oy, &oz);
            if (oy < P4_HALL_FLOOR + 30.0f && om->leg >= 4) { if (!R.ouruDownT) R.ouruDownT = R.absT; surrender(a, 3, rail); return; }
        }
        if (R.stormOn && R.absT - R.ouruRunStartT >= FACEND_P4_OURU_DOWN_WAIT) { surrender(a, 4, rail); return; }
        R.alecStormTicks += dt;
        if (facend_p3_fight_on(a, dt)) return;
        {   ChrRecord *t = stormTarget(a);
            if (!t) { alecHold(a); return; }
            if (facend_gun_held(a) != FACEND_GUN_KF7) facend_gun_set(a, FACEND_GUN_KF7, 1, "GM-28: Alec fights the storm with the KF7");
            if (a->actiontype != ACT_ATTACK || (a->act_attack.attacktype & TARGET_AIM_ONLY) || (s32)(u16)a->act_attack.entityid != (s32)(u16)t->chrnum) {
                if (a->actiontype == ACT_ATTACK) chrStopFiring(a);
                actor_kneel_aim_at_actor(a, TARGET_CHR, (s32)t->chrnum);
            }
            facend_alec_engaged();
        }
        return;
    }
    if (a->actiontype != ACT_ANIM) handsUp(a);   /* he keeps his hands up until Ourumov is there */
}
/* chraction.c gun-line test (via port_ark_fin_p2.c): the scripted shooters of the beat - the nervous soldier in his
 * burst, the #10 test's rogue, Ourumov's execution round - fire from the railing too */
s32 facend_p4_scripted_shooter(ChrRecord *c)
{
    if (!c || !live()) return 0;
    if (nervAllowed(c)) return 1;
    if (R.rogueNum >= 0 && (s32)(u16)c->chrnum == R.rogueNum) return 1;
    if (isOuru(c) && (R.exSt == 2 || R.turnSt == 2)) return 1;
    return 0;
}
s32 facend_p4_unarmed_rule(void) { return live() && R.unarmOn && !R.armedFail && facend_phase() != FACEND_PHASE_DONE; }
static void unarmedTick(s32 dt)
{
    s32 armed;
    if (!R.unarmOn || R.armedFail) return;
    if (facend_phase() == FACEND_PHASE_DONE || R.stage == P4S_DONE) { R.unarmOn = 0; printf(P4 ": GM-28: the unarmed rule ends (DONE) after %d unarmed ticks\n", R.unarmTicks); return; }
    armed = getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_UNARMED || getCurrentPlayerWeaponId(GUNLEFT) != ITEM_UNARMED;   /* the Statue Park test */
    if (!armed) {
        if (R.unarmDoneT < 0) { R.unarmDoneT = R.absT - R.unarmStartT; printf(P4 ": GM-28: Bond is unarmed %d ticks (%.2f s) into the 5 s window\n", R.unarmDoneT, R.unarmDoneT / 60.0f); }
        R.unarmTicks += dt; R.unarmGrace = FACEND_P4_UNARMED_GRACE; return;   /* once holstered, no second grace */
    }
    R.unarmGrace += dt;
    if (R.unarmGrace <= FACEND_P4_UNARMED_GRACE) return;
    R.armedFail = 1; R.armedFailT = R.absT;
    printf(P4 ": GM-28: the 5 s window ran out %d ticks (%.2f s) after it opened\n", R.absT - R.unarmStartT, (R.absT - R.unarmStartT) / 60.0f);
    printf(P4 ": GM-28: Bond is armed (weapon %d / %d) after the surrender - Ourumov shoots Alec, MISSION FAILED\n", (s32)getCurrentPlayerWeaponId(GUNRIGHT), (s32)getCurrentPlayerWeaponId(GUNLEFT));
    hudmsgTopShow("Ourumov: I warned you, James.\n");
    {   ChrRecord *o = ouruC(), *a = alecC();
        if (o && a) { chrStopFiring(o); actor_aim_at_actor(o, TARGET_CHR, a->chrnum); }
        shootAlec(); }
}
static void armedFailTick(s32 dt)
{
    s32 t = R.absT - R.armedFailT;
    (void)dt;
    if (t >= 40 && !R.failMsg) { R.failMsg = 1; HUDMESSAGEBOTTOM("Alec has been executed. Mission failed."); facend_bomb_shield(0, "GM-28: Bond armed"); allFight(); }
    if (t >= 40 && (t % 60) < dt) allFight();
    if (t >= 180 && g_CurrentPlayer && !g_CurrentPlayer->bonddead && (t % 10) < dt) bondviewCallRecordDamageKills(2.0f, 0.0f, -1, 1);   /* the squad's volley finishes him (stock death: mission failed) */
    if (g_CurrentPlayer && g_CurrentPlayer->bonddead && !R.bondKilled) { R.bondKilled = 1; printf(P4 ": GM-28: Bond is dead %d ticks after he drew his weapon - MISSION FAILED\n", t); }
}

/* GM-28 (t997u Q2): a sample of the railing guns for the #12 test every 30 ticks - in the storm and (t1016u: the storm
 * is short now) in the hostage moment until Alec is hit */
static void splitSample(s32 t, s32 dt)
{
    s32 na = 0, nb = 0, no = 0;
    if (t % 30 >= dt || facend_squad_rail() < 2 || R.alecHitDone) return;
    facend_squad_rail_aims(&na, &nb, &no);
    R.splitSamples++; R.splitA = na; R.splitB = nb; R.splitO = no;
    if (na - nb > 1 || nb - na > 1 || no > 0) R.splitPrevBad++; else R.splitPrevBad = 0;
    if (R.splitPrevBad >= 2) { R.splitBad++;   /* off the split two samples running (not a man just turning) */ if (R.splitBad <= 4) { printf(P4 ": GM-28: railing aims off the split: %d on Alec, %d on Bond, %d elsewhere\n", na, nb, no); if (no) facend_squad_rail_other_diag(); } }
}
/* ------------------------------------------------------------------ phases */
void facend_p4_enter_blast(void)
{
    ChrRecord *a = alecC();
    R.entered = 1;
    captureFrame();
    if (a) { chrStopFiring(a); standStill(a); setAi(a, kP4Sleep); }
    stage(P4S_BLAST_WAIT, "package 3 handed over: the decoder door is about to blow");
}
void facend_p4_tick_blast(s32 dt)
{
    s32 i, ready;
    ChrRecord *a = alecC(), *o;
    if (!R.entered) facend_p4_enter_blast();
    R.stT += dt;
    facend_p3_tail(dt);
    if (R.armedFail) return;
    if (R.stage == P4S_BLAST_WAIT) { if (!facend_p3_fight_on(a, dt)) alecHold(a); }   /* GM-28 #1: he fights on while Bond sets the bomb */
    else if (R.stage == P4S_STORM) alecStormTick(a, dt);   /* GM-28 v2: on until the railing is full / his ammo is out */
    else alecHold(a);
    if (R.stage == P4S_BLAST_WAIT) {
        /* GM-19 (5.8): the 6-minute bomb set on the rear-right tank blows the decoder door - at once. Without a bomb
         * to set (the module off / none left) the old timed blast keeps the finale from holding. */
        /* GM-28 (Rudi t1016u): the door blows 20 s after the glass broke - the bomb is no longer the trigger (it stays
         * Bond's objective on the green marker). No glass time (a What-If without the break): the old timed blast. */
        s32 gt = facend_p3_glass_t();
        if (gt >= 0 && R.absT - gt >= FACEND_P4_GLASS_TO_BLAST) { R.blastByGlass = 1; R.blastByBomb = facend_bomb_planted(); }
        else if (gt < 0 && R.stT >= FACEND_P4_BLAST_DELAY) { R.blastFallback = 1; printf(P4 ": no glass time - the timed blast\n"); }
        else {
            if (R.stT % (20 * TPS) < dt && R.stT > 0 && !facend_bomb_planted()) { HUDMESSAGEBOTTOM("Set the bomb on the green marker."); printf(P4 ": waiting for the 20 s after the glass (%d s to go)\n", gt >= 0 ? (FACEND_P4_GLASS_TO_BLAST - (R.absT - gt)) / TPS : -1); }
            return;
        }
        blast();
        R.blastGlassDt = gt >= 0 ? R.absT - gt : -1;
        printf(P4 ": GM-28: the decoder door blows %d ticks (%.2f s) after the glass broke (bomb planted %d)\n", R.blastGlassDt, R.blastGlassDt / 60.0f, facend_bomb_planted());
        facend_bomb_say(FBL_DRAFT, NULL, 0, "the door blast");
        stage(P4S_STORM, R.blastByGlass ? "20 s after the glass: the door is down" : "the door is down (timed)");
        return;
    }
    if (R.stage != P4S_STORM) return;
    if (!R.stormOn) {   /* a beat of silence, then "Alec?" - and Ourumov's men come in */
        /* GM-28 (t1016u): "die Tuere explodiert und Ourumov kommt nach unten gerannt" - at once, no beat */
        if (R.stT < FACEND_P4_STORM_AFTER_BLAST) return;
        R.draftT = R.stT;
        R.stormOn = 1; R.stormOnT = R.stT;
        facend_bomb_say(FBL_ALECQ, NULL, 0, "the storm comes in");
        facend_bomb_shield(0, "the storm comes in");
        stormStart();
        jumpersToBond();
        R.ouruRunStartT = R.absT;
        printf(P4 ": the storm comes in %d ticks after the blast - Ourumov runs down to Alec\n", R.stT);
        return;
    }
    portArkFacendDoorBlown(0);
    reinforce();
    for (i = 0; i < R.nS; i++) tickMember(&R.s[i], i, dt);
    jumpersToBond();
    /* Ourumov lost (cannot die, but a removed chr): a stand-in comes */
    if (R.ouruIdx < 0 || !ouruC()) {
        s32 from;
        if (R.stT % 120 < dt && (o = spawnOne(BODY_Ourumov, P4_CHR_OURU, &from))) { R.ouruSpawned++; R.ouruIdx = addMember(o, SRC_OURU, from); facend_role_bind(FACEND_ROLE_OURUMOV, o, "package 4: Ourumov stand-in"); }
    }
    if (R.stT % 300 < dt) printf(P4 ": storm t %d: live %d arrived %d dead %d spawned %d reinf %d, ourumov %s (leg %d), bond room %d\n",
                                  R.stT, stormLive(), stormArrived(), stormDead(), R.spawned, R.reinf, R.ouruArrived ? "in place" : "on the way",
                                  R.ouruIdx >= 0 ? R.s[R.ouruIdx].leg : -1, bondRoom());
    {   /* GM-28 v2: the guns - half on Alec, half on Bond (Q2); a sample for the test every 30 ticks */
        for (i = 0; i < R.nS; i++) if (i != R.ouruIdx && R.s[i].st == SS_HOLD && R.s[i].arrived && R.s[i].c && R.s[i].c->chrnum == R.s[i].num && (R.stT % 20) < dt) splitAim(R.s[i].c, i);
        splitSample(R.stT, dt);
    }
    /* the hostage moment: only after the surrender, once Ourumov is at Alec (t997u) */
    ready = 0;
    if (R.sur && (o = ouruC()) && a) {
        f32 d = distTo(o, a->prop->pos.x / sc(), a->prop->pos.z / sc());
        if (R.ouruArrived && d <= kneelFront() + 8.0f) ready = 1;
        else if (R.stT - R.surAt > FACEND_P4_OURU_REACH * TPS) {
            printf(P4 ": GM-28: Ourumov still %.1f from Alec %d s after the surrender - set beside him\n", d, FACEND_P4_OURU_REACH);
            placeChr(o, R.hx, P4_HALL_FLOOR, R.hz); R.ouruArrived = 1; R.stormAssist++; ready = 1;
        }
        if (ready) {
            R.ouruReach = 1; R.ouruReachT = R.stT; R.ouruReachD = distTo(o, a->prop->pos.x / sc(), a->prop->pos.z / sc());
            printf(P4 ": GM-28: Ourumov is at Alec (%.1f, %d ticks after the surrender) - the countdown may start\n", R.ouruReachD, R.stT - R.surAt);
            facend_set_phase(FACEND_PHASE_HOSTAGE_FACILITY_X, "Ourumov is at the surrendered Alec");
        }
    }
}
void facend_p4_enter_hostage(void)
{
    ChrRecord *o = ouruC(), *a = alecC();
    s32 i;
    if (!R.entered) { R.entered = 1; captureFrame(); }
    if (!R.blasted) { blast(); stormStart(); }
    if (!R.stormOn) { R.stormOn = 1; R.stormOnT = R.stT; }
    R.hostage = 1; R.music = 1; R.hT = 0; R.lineIdx = 0;
    stage(P4S_HOSTAGE, "Ourumov takes Alec hostage");
    if (o) {
        P4Storm *m = &R.s[R.ouruIdx];
        if (!m->slot) ouruSpot();
        if (distTo(o, R.hx, R.hz) > 3.0f) {
            f32 ox, oy, oz; authOf(o, &ox, &oy, &oz);
            if (oy > P4_HALL_FLOOR + 60.0f || distTo(o, R.hx, R.hz) > 60.0f) printf(P4 ": Ourumov is not down in the hall (%.1f %.1f %.1f) - placed behind Alec\n", ox, oy, oz);
            placeChr(o, R.hx, P4_HALL_FLOOR, R.hz);
        }
        m->st = SS_HOLD; m->arrived = 1; R.ouruArrived = 1;
        standStill(o); setAi(o, kP4Sleep);
        o->chrflags |= CHRFLAG_INVINCIBLE;
        if (a) actor_aim_at_actor(o, TARGET_CHR | TARGET_AIM_ONLY, a->chrnum);
    }
    /* GM-28 #12 (t1016u: Ourumov is often there first): the men in place split their guns; the ones still on their way
     * run on (an aim order stopped them mid-route, standing on the catwalk aimed at Bond, never 'arrived') */
    for (i = 0; i < R.nS; i++) if (i != R.ouruIdx && R.s[i].st != SS_DEAD) { R.s[i].hostageHold = 1; if (R.s[i].arrived) splitAim(R.s[i].c, i); }
    jumpersToBond();
    if (!R.tableau) { R.surSt = 0; R.surT = 0; R.kneelSet = 0; }   /* GM-25: the plant view's tableau keeps Alec down */
    if (R.sur && a && !R.tableau) {   /* GM-28 v2: Ourumov came to him - Alec kneels where he stands (hands down) */
        R.kx = a->prop->pos.x / sc(); R.kz = a->prop->pos.z / sc(); R.kneelSet = 1; R.surSt = 2; R.surT = 0;
        standStill(a);
    }
    R.hostAfterReach = R.ouruReach;
    if (!R.armedFail && !R.unarmOn) {   /* GM-28 (Rudi t1016u): the hostage moment - 5 s to switch to unarmed, else Alec is shot */
        R.unarmOn = 1; R.unarmGrace = 0; R.unarmStartT = R.absT; R.hostStartT = R.absT; R.unarmDoneT = -1;
        hudmsgTopShow("Ourumov: Drop your weapon, James - or he dies!\n");
        HUDMESSAGEBOTTOM("Holster your weapon (5 seconds).");
        printf(P4 ": GM-28: the 5 s weapon window opens (Bond weapon %d / %d)\n", (s32)getCurrentPlayerWeaponId(GUNRIGHT), (s32)getCurrentPlayerWeaponId(GUNLEFT));
    }
    printf(P4 ": HOSTAGE: Ourumov holds Alec at gunpoint (storm in place %d of %d live), Facility X\n", stormArrived(), stormLive());
}
static void execute(const char *why)
{
    ChrRecord *o = ouruC(), *a = alecC();
    if (R.executed) return;
    R.executed = 1; R.execT = R.hT;
    line(kKillLine, why);
    if (o && a) { chrStopFiring(o); actor_aim_at_actor(o, TARGET_CHR, a->chrnum); }
    stage(P4S_SHOT, why);
}
static void shootAlec(void)
{
    ChrRecord *a = alecC(), *o = ouruC();
    coord3d dir;
    if (R.alecHitDone) return;
    R.alecHitDone = 1;
    if (!a) { printf(P4 ": Alec is gone before the shot\n"); return; }
    dir.x = o ? a->prop->pos.x - o->prop->pos.x : 0.0f; dir.y = 0.0f; dir.z = o ? a->prop->pos.z - o->prop->pos.z : 1.0f;
    a->chrflags &= ~CHRFLAG_INVINCIBLE;
    if (a->maxdamage < 1.0f) a->maxdamage = 4.0f;
    a->damage = a->maxdamage;
    handles_shot_actors(a, HIT_CHEST, &dir, ITEM_WPPK, 0);
    printf(P4 ": the shot: Ourumov shoots Alec (stock death)\n");
}
/* GM-19 (5.8): after the execution order - Alec's last line, the shot, the brief volley, "cease fire" (the tanks),
 * the last warning, "Wait!", one nervous soldier fires anyway (his round clips a tank: damaged, never blown), Ourumov
 * turns and shoots him, his last line, then everyone fights. Bond is shielded from the shot to the last line. */
/* GM-28 (t998u What-If): Bond shot every storm man - a squad man (a replacement on his post) stands in for the beat */
static s32 adoptSquad(void)
{
    s32 i, k, pass; ChrRecord *o = ouruC(), *a = alecC();
    if (R.nS >= P4_MAXS) return -1;
    for (pass = 0; pass < 3; pass++) for (i = 0; i < g_NumChrSlots; i++) {   /* GM-28: a man on his post who sees Bond first */
        ChrRecord *c = &g_ChrSlots[i]; P4Storm *m;
        if (!c->model || !c->prop || c == o || c == a || !liveChr(c) || !facend_squad_member(c)) continue;
        if (pass == 0 && !chrCanSeeBond(c)) continue;
        for (k = 0; k < R.nS; k++) if (R.s[k].c == c && R.s[k].num == c->chrnum) break;
        if (k < R.nS) continue;
        if (!facend_squad_scene_take(c, pass < 2)) continue;
        m = &R.s[R.nS]; memset(m, 0, sizeof *m);
        m->c = c; m->num = c->chrnum; m->src = SRC_SPAWN; m->st = SS_HOLD; m->arrived = 1; m->slot = 1;
        printf(P4 ": GM-28: squad chr 0x%x stands in for the storm (member %d)\n", (u32)(u16)c->chrnum, R.nS);
        return R.nS++;
    }
    return -1;
}
static s32 pickNervous(void)
{
    s32 i, best = -1; f32 bd = 1e30f, bx, by, bz;
    bondAuth(&bx, &by, &bz);
    for (i = 0; i < R.nS; i++) {
        ChrRecord *c = R.s[i].c; f32 d;
        if (i == R.ouruIdx || R.s[i].st == SS_DEAD || !liveChr(c) || c->chrnum != R.s[i].num) continue;
        d = distTo(c, bx, bz) + (R.s[i].arrived ? 0.0f : 500.0f) + (chrCanSeeBond(c) ? 0.0f : 2000.0f);   /* an arrived one who sees Bond, the one nearest him (GM-28: a burst that can reach him) */
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) best = adoptSquad();
    return best;
}
static ChrRecord *nervC(void) { return (R.nervIdx >= 0 && R.nervIdx < R.nS && R.s[R.nervIdx].c && R.s[R.nervIdx].c->chrnum == R.s[R.nervIdx].num) ? R.s[R.nervIdx].c : NULL; }
static s32 crossed(s32 at, s32 dt) { return R.seqT >= at && R.seqT - dt < at; }
static void shotBeat(s32 dt)
{
    ChrRecord *a = alecC(), *o = ouruC(), *n;
    s32 i;
    R.seqT = R.stT;
    if (crossed(FACEND_P4_SQ_ENGLAND, dt) || (R.seqT >= FACEND_P4_SQ_ENGLAND && !facend_bomb_said(FBL_ENGLAND) && R.seq < 1)) { R.seq = 1; facend_bomb_say(FBL_ENGLAND, NULL, 0, "Alec, right before the shot"); }
    if (R.seqT >= FACEND_P4_SQ_SHOT && !R.alecHitDone) { shootAlec(); R.shotT = R.stT; facend_bomb_shield(1, "the shot on Alec: the volley / the nervous soldier never hit Bond"); facend_bomb_countdown(0); }
    if (R.alecHitDone && !R.alecDead && (!a || dying(a))) { R.alecDead = 1; R.alecDeadT = R.stT; printf(P4 ": Alec is down (%d ticks after the shot)\n", R.stT - R.shotT); }
    if (R.seqT >= FACEND_P4_SQ_UNLOCK && !R.unlocked) unlockExits("the shot on Alec");
    if (R.alecHitDone && R.stT - R.shotT >= 60 && a && !dying(a) && R.stT % 60 < dt) { printf(P4 ": WARNING: Alec still up %d ticks after the shot - lethal hit again\n", R.stT - R.shotT); R.alecHitDone = 0; shootAlec(); }
    if (o) o->chrflags |= CHRFLAG_INVINCIBLE;
    /* GM-28 #9 (Rudi t984u): no volley at Bond after the shot - they keep their guns on him (was: a brief volley) */
    if (R.seq < 2 && R.seqT >= FACEND_P4_SQ_UNLOCK) {
        R.seq = 2; R.volley = 0;
        for (i = 0; i < R.nS; i++) if (i != R.ouruIdx && R.s[i].st != SS_DEAD) holdAim(R.s[i].c);
        for (i = 0; i < FACEND_P3_SLOTS; i++) holdAim(facend_p3_jumper(i));
        printf(P4 ": after the shot: guns on Bond, nobody fires (GM-28: no volley)\n");
    }
    if (R.seq < 3 && R.seqT >= FACEND_P4_SQ_HOLD) {
        R.seq = 3;
        facend_bomb_say(FBL_HOLD, NULL, 0, "Ourumov stops the volley (the gas tanks)");
        for (i = 0; i < R.nS; i++) if (i != R.ouruIdx && R.s[i].st != SS_DEAD) holdAim(R.s[i].c);
        for (i = 0; i < FACEND_P3_SLOTS; i++) holdAim(facend_p3_jumper(i));
        if (o) { chrStopFiring(o); actor_aim_at_actor(o, TARGET_BOND | TARGET_AIM_ONLY, 0); }
        printf(P4 ": cease fire - everyone holds his aim on Bond\n");
    }
    /* GM-25 (Rudi t920u): from the cease fire on the beat waits for Bond: B on the gas-tank cart sets it rolling, and the
     * nervous soldier's shot, Ourumov's execution of him and his last line come while it rolls (a fallback if Bond never
     * sets it rolling: FACEND_P4_ROLL_WAIT ticks after the cease fire). */
    if (R.seq >= 3 && R.rollAt < 0) {
        s32 rt = 0;
        if (facend_esc_cart_roll(&rt)) { R.rollAt = R.seqT - rt; R.rollByB = 1; printf(P4 ": the cart rolls (B, %d ticks after the cease fire) - the nervous soldier's beat runs with it\n", R.rollAt - FACEND_P4_SQ_HOLD); }
        else if (R.seqT >= FACEND_P4_SQ_HOLD + FACEND_P4_ROLL_WAIT) { R.rollAt = R.seqT; R.rollFallback = 1; printf(P4 ": no cart roll %d s after the cease fire - the beat goes on without it\n", FACEND_P4_ROLL_WAIT / TPS); }
    }
    if (R.seq >= 3 && R.seq < 6 && R.seqT % 10 < dt) {   /* the hold: nobody fires (sampled) */
        s32 f = 0;
        for (i = 0; i < R.nS; i++) { ChrRecord *c = R.s[i].c; if (R.s[i].st != SS_DEAD && liveChr(c) && c->chrnum == R.s[i].num && (c->actiontype == ACT_ATTACK || c->actiontype == ACT_ATTACKWALK) && !(c->act_attack.attacktype & TARGET_AIM_ONLY)) f++; }
        for (i = 0; i < FACEND_P3_SLOTS; i++) { ChrRecord *c = facend_p3_jumper(i); if (liveChr(c) && (c->actiontype == ACT_ATTACK || c->actiontype == ACT_ATTACKWALK) && !(c->act_attack.attacktype & TARGET_AIM_ONLY)) f++; }
        if (o && liveChr(o) && o->actiontype == ACT_ATTACK && !(o->act_attack.attacktype & TARGET_AIM_ONLY)) f++;
        R.holdChecks++;
        if (f && R.seqT > FACEND_P4_SQ_HOLD + 10) { if (!R.holdFiredAfter++) printf(P4 ": WARNING: %d soldier(s) still firing in the hold (t %d)\n", f, R.seqT); }
    }
    if (R.seq >= 2 && R.seq < 11) {   /* GM-28 #5 (Rudi t981u): every tick of the hold - every gun stays on Bond (the nervous soldier: his own beat) */
        for (i = 0; i < R.nS; i++) if (i != R.ouruIdx && i != (R.seq >= 5 ? R.nervIdx : -1) && R.s[i].st != SS_DEAD) holdAim(R.s[i].c);
        for (i = 0; i < FACEND_P3_SLOTS; i++) holdAim(facend_p3_jumper(i));
        {   f32 hx, hy, hz; bondAuth(&hx, &hy, &hz);
            for (i = 0; i < R.nS; i++) if (i != R.ouruIdx && i != R.nervIdx && R.s[i].st != SS_DEAD && R.s[i].arrived && R.s[i].c && R.s[i].c->chrnum == R.s[i].num
                                           && (R.rogueNum < 0 || (s32)(u16)R.s[i].c->chrnum != R.rogueNum) && (s32)(u16)R.s[i].c->chrnum != R.exNum) holdFace(R.s[i].c, hx, hz, dt); }
        R.holdTicks += dt;
        if (R.seq >= 3 && R.seqT % 10 < dt) {   /* sampled: soldiers whose heading is more than 50 deg off Bond */
            f32 bx, by, bz; s32 off = 0;
            bondAuth(&bx, &by, &bz);
            for (i = 0; i < R.nS; i++) {
                ChrRecord *c = R.s[i].c; f32 cx, cy, cz, d;
                if (i == R.ouruIdx || i == R.nervIdx || R.s[i].st == SS_DEAD || !liveChr(c) || c->chrnum != R.s[i].num || !c->model || !R.s[i].arrived) continue;
                if (c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS) continue;
                authOf(c, &cx, &cy, &cz);
                d = atan2f(bx - cx, bz - cz) - chrlvGetSubrotySideback(c);   /* GM-28 #5: the gun's heading, not the body's (side-on firing stances) */
                while (d > 3.14159265f) d -= 6.2831853f;
                while (d < -3.14159265f) d += 6.2831853f;
                if (fabsf(d) > 0.87f) {
                    off++;
                    if (R.offDiag++ < 6) printf(P4 ": GM-28 #5 diag: storm %d chr 0x%x looks %.2f rad off Bond (act %d, attack 0x%x on 0x%x, src %d, st %d, seq %d)\n", i, (u32)(u16)c->chrnum, d, c->actiontype,
                                                c->actiontype == ACT_ATTACK ? (u32)c->act_attack.attacktype : 0u, c->actiontype == ACT_ATTACK ? (u32)(u16)c->act_attack.entityid : 0u, R.s[i].src, R.s[i].st, R.seq);
                }
            }
            R.offAimSamples++; R.offAim += off; if (off > R.offAimMax) R.offAimMax = off;
            if (off && R.offAim == off) printf(P4 ": WARNING: %d soldier(s) look away from Bond in the hold (seq %d)\n", off, R.seq);
        }
    }
    if (R.seq < 4 && (R.seqT >= FACEND_P4_SQ_LAST || R.rollAt >= 0)) { R.seq = 4; facend_bomb_say(FBL_LASTCHANCE, NULL, 0, "the last warning - guns up"); R.nervIdx = pickNervous(); R.nervNum = (n = nervC()) ? n->chrnum : -1; }
    if (R.seq < 5 && R.seq >= 4 && R.rollAt >= 0 && R.seqT >= R.rollAt + FACEND_P4_RL_WAIT) { R.seq = 5; facend_bomb_say(FBL_WAIT, NULL, 0, "Ourumov"); }
    n = nervC();
    if (R.seq < 6 && R.seq >= 5 && R.seqT >= R.rollAt + FACEND_P4_RL_NERVOUS) {
        R.seq = 6;
        if (n && liveChr(n)) {
            f32 bx, by, bz;
            chrStopFiring(n); setAi(n, kP4Sleep); arkAiDirAim(n, TARGET_BOND, 0, 1); R.nervFired = 1; R.nervSaw = chrCanSeeBond(n); R.nervHitsLeft = FACEND_P4_NERV_HITS; R.nervRoll = facend_esc_cart_roll(NULL) == 1;
            bondAuth(&bx, &by, &bz);
            printf(P4 ": the nervous soldier %d (chr 0x%x) fires at Bond anyway - real rounds (%.1f away)\n", R.nervIdx, (u32)(u16)n->chrnum, distTo(n, bx, bz));
        } else printf(P4 ": WARNING: no soldier left for the nervous shot\n");
    }
    if (R.seq < 7 && R.seq >= 6 && R.seqT >= R.rollAt + FACEND_P4_RL_TANKHIT) {
        f32 bx, by, bz;
        R.seq = 7;
        bondAuth(&bx, &by, &bz);
        (void)bx; (void)bz;   /* GM-28 #8: his rounds fly at Bond for real - no scripted tank clip any more */
    }
    if (R.seq < 8 && R.seq >= 7 && R.seqT >= R.rollAt + FACEND_P4_RL_EXECUTE && (R.nervRounds >= 2 || !liveChr(n) || R.seqT >= R.rollAt + FACEND_P4_RL_EXECUTE + (R.nervRounds > 0 ? 120 : 40))) {   /* GM-28: no round yet (no line from where he stands): Ourumov does not wait the whole 2 s - the turn still comes while the cart rolls */   /* Ourumov turns on him (GM-28: after his real burst) */
        R.seq = 8;
        if (n) { chrStopFiring(n); actor_aim_at_actor(n, TARGET_BOND | TARGET_AIM_ONLY, 0); }
        if (o && n && liveChr(n)) {
            R.exSt = 0;   /* (a safety-net turn gives way to the scene) */
            ouruTurnPrep(o); R.turnSt = 1; R.turnT = 0;
            printf(P4 ": Ourumov turns on the nervous soldier (chr 0x%x) - a smooth turn\n", (u32)(u16)n->chrnum);
        }
    }
    if (R.seq >= 8 && R.turnSt == 1) {   /* GM-28 #8: the smooth turn, then his gun on the man */
        R.turnT += dt;
        if (!o || !n || !liveChr(n)) R.turnSt = 2;
        else {
            ouruTurnPrep(o);
            if (turnStep(o, n->prop->pos.x / sc(), n->prop->pos.z / sc(), FACEND_P4_TURN_STEP) || R.turnT > 90) {
                o->chrflags |= CHRFLAG_CAN_SHOOT_CHRS;
                actor_aim_at_actor(o, TARGET_CHR, n->chrnum); R.ouruTurned = 1; R.execRoll = facend_esc_cart_roll(NULL) == 1;
                R.turnSt = 2; R.alignT = R.seqT; if (R.turnT > R.turnMax) R.turnMax = R.turnT;
                printf(P4 ": Ourumov is on the nervous soldier after %d ticks - he shoots him\n", R.turnT);
            }
        }
    }
    if (R.seq < 9 && R.seq >= 8 && R.turnSt >= 2 && R.seqT >= R.rollAt + FACEND_P4_RL_EXEC_HIT && R.seqT >= R.alignT + 14) {   /* his round: lethal (the stock death) */
        R.seq = 9;
        if (n && liveChr(n)) {
            coord3d dir;
            dir.x = o ? n->prop->pos.x - o->prop->pos.x : 0.0f; dir.y = 0.0f; dir.z = o ? n->prop->pos.z - o->prop->pos.z : 1.0f;
            n->chrflags &= ~CHRFLAG_INVINCIBLE;
            if (n->maxdamage < 1.0f) n->maxdamage = 4.0f;
            n->damage = n->maxdamage;
            handles_shot_actors(n, HIT_CHEST, &dir, ITEM_WPPK, 0);
            R.nervShotBy = 1; R.backT = R.seqT;
            printf(P4 ": Ourumov's round drops the nervous soldier\n");
        } else if (!n || dying(n)) R.nervShotBy = R.nervShotBy ? R.nervShotBy : 2;
    }
    if (R.seq >= 9 && !R.nervDead && (!n || dying(n))) { R.nervDead = 1; printf(P4 ": the nervous soldier is down (%d ticks after Ourumov turned)\n", R.seqT - (R.rollAt + FACEND_P4_RL_EXECUTE)); }
    if (R.seq >= 9 && R.turnSt == 2 && o && R.seqT >= (R.backT ? R.backT : R.rollAt + FACEND_P4_RL_EXEC_HIT) + 20) {   /* GM-28 #8: slowly back onto Bond */
        ouruTurnPrep(o); o->chrflags &= ~CHRFLAG_CAN_SHOOT_CHRS; R.turnSt = 3; R.turnT = 0;
    }
    if (R.turnSt == 3 && o) {
        f32 bx, by, bz;
        R.turnT += dt;
        bondAuth(&bx, &by, &bz);
        ouruTurnPrep(o);
        if (turnStep(o, bx, bz, FACEND_P4_TURN_BACK) || R.turnT > 150) {
            actor_aim_at_actor(o, TARGET_BOND | TARGET_AIM_ONLY, 0); R.turnSt = 4; R.backDone = 1;
            printf(P4 ": Ourumov's gun is back on Bond (%d ticks, slow turn)\n", R.turnT);
        }
    }
    if (R.seq < 10 && R.seq >= 9 && R.seqT >= R.rollAt + FACEND_P4_RL_CANTWIN) { R.seq = 10; facend_bomb_say(FBL_CANTWIN, NULL, 0, "Ourumov to Bond"); }
    if (R.seq < 11 && R.seq >= 10 && R.seqT >= R.rollAt + FACEND_P4_RL_FIGHT && (facend_bomb_said(FBL_CANTWIN) || R.seqT >= R.rollAt + FACEND_P4_RL_FIGHT + 6 * TPS)
        && (facend_esc_cart_roll(NULL) != 1 || R.seqT >= R.rollAt + FACEND_P4_RL_FIGHT + 10 * TPS)
        && (R.turnSt < 1 || R.turnSt > 3 || R.seqT >= R.rollAt + FACEND_P4_RL_FIGHT + 8 * TPS)) {   /* GM-28 #8: Ourumov's slow turn back first */   /* his last line is on screen, the cart at the belt */
        R.seq = 11;
        facend_bomb_shield(0, "the film beat is over: the escape");
        if (o) { o->chrflags &= ~CHRFLAG_INVINCIBLE; printf(P4 ": Ourumov is mortal now\n"); }
        if (!facend_fire_gate()) allFight();   /* GM-28 #9: before the button they keep aiming - the gate opens the fight */
        else printf(P4 ": GM-28: the beat is over - guns stay on Bond until he presses the conveyor button\n");
        facend_set_phase(FACEND_PHASE_DONE, "the hostage moment is over");
    }
}
void facend_p4_tick_hostage(s32 dt)
{
    s32 i;
    ChrRecord *o = ouruC(), *a = alecC();
    R.stT += dt;
    if (R.armedFail) return;   /* GM-28: Bond drew his weapon - the scene is over (armedFailTick) */
    facend_p3_tail(dt);
    portArkFacendDoorBlown(0);
    if (R.stage == P4S_HOSTAGE) {
        R.hT += dt;
        while (R.lineIdx < P4_NLINES && R.hT >= kLines[R.lineIdx].t) { line(kLines[R.lineIdx].txt, "the hostage countdown"); R.lineIdx++; }
        if (R.lineIdx >= 3) facend_bomb_countdown(1);   /* "ten seconds": Bond may switch the bomb to 3:00 now */
        alecSurrender(a, dt);
        if (o) {
            o->chrflags |= CHRFLAG_INVINCIBLE;
            if (a && !R.exSt && R.hT % 20 < dt && (o->actiontype != ACT_ATTACK || !(o->act_attack.attacktype & TARGET_AIM_ONLY))) { chrStopFiring(o); actor_aim_at_actor(o, TARGET_CHR | TARGET_AIM_ONLY, a->chrnum); }
        }
        for (i = 0; i < R.nS; i++) if (i != R.ouruIdx) tickMember(&R.s[i], i, dt);   /* the late ones still come in (GM-28 #6: the catwalk men keep their posts) */
        if (R.hT % 20 < dt) {
            for (i = 0; i < R.nS; i++) if (i != R.ouruIdx && R.s[i].st != SS_DEAD && R.s[i].arrived && R.s[i].c && R.s[i].c->chrnum == R.s[i].num) splitAim(R.s[i].c, i);   /* GM-28 Q2 */
            jumpersToBond();   /* GM-25: the line keeps its guns on Alec */
        }
        if (!R.exSt) splitSample(R.hT, dt);
        if (R.execEarly) { execute("What-If: Bond fired at Ourumov / Alec during the countdown"); return; }
        if (R.hT >= P4_KILL_T) execute("the countdown ran out");
        return;
    }
    if (R.stage == P4S_SHOT) {
        shotBeat(dt);
        for (i = 0; i < R.nS; i++) if (i != R.ouruIdx && R.s[i].arrived) tickMember(&R.s[i], i, dt);   /* GM-28 #6: the catwalk men keep their posts */
    }
}
void facend_p4_enter_done(void)
{
    if (!R.entered) return;   /* (never reached without package 4) */
    if (!R.unlocked) unlockExits("phase DONE");
    if (ouruC()) ouruC()->chrflags &= ~CHRFLAG_INVINCIBLE;
    stage(P4S_DONE, "the finale is over: Bond opens the way out himself");
}
void facend_p4_tick_done(s32 dt)
{
    R.stT += dt;
    if (R.entered) { facend_p3_tail(dt); portArkFacendDoorBlown(0); }
    if (R.entered && facend_fire_gate()) { s32 i; for (i = 0; i < R.nS; i++) if (i != R.ouruIdx && R.s[i].arrived) tickMember(&R.s[i], i, dt); }   /* GM-28 #6: posts kept until the button */
}
void facend_p4_tick_any(s32 dt)
{
    s32 r;
    if (!live() || dt <= 0) return;
    R.absT += dt;
    if (facend_phase() == FACEND_PHASE_IDLE) return;
    gateTick(dt);   /* GM-28 #9 / #10 */
    unarmedTick(dt);   /* GM-28 (t1000u) */
    if (R.armedFail) armedFailTick(dt);
    exTick(dt);
    if (R.entered) watchArghs();
    slabTick(dt);
    clamps();
    r = bondRoom();
    if (r != R.lastRoom) {
        if (R.entered && r == FACEND_ROOM(61)) { R.bondRoom61++; printf(P4 ": What-If: Bond is back up in room 61 (stage %s)\n", kStage[R.stage]); }
        if (R.entered && r == FACEND_ROOM(65)) { R.bondRoom65++; printf(P4 ": What-If: Bond is in room 65 (stage %s)\n", kStage[R.stage]); }
        R.lastRoom = r;
    }
}
s32 facend_p4_hostage_music(void) { return R.music; }
s32 facend_p4_owns_glass(void) { return R.stage >= P4S_STORM; }


/* ------------------------------------------------------------------ GM-20 (5.9) hooks for port_ark_fin_esc.c */
/* the cart may be pushed: from Ourumov's cease fire after the shot on Alec (and in DONE) */
s32 facend_p4_cart_free(void)
{
    if (!R.entered) return facend_phase() == FACEND_PHASE_DONE;
    return (R.stage == P4S_SHOT && R.seq >= 3) || R.stage == P4S_DONE;
}
/* the conveyor's noise: on = every soldier in the hall (the storm, the landed jumpers, Ourumov) stops firing and looks
 * at (x, z); off = they all fight Bond again. Returns the number of soldiers turned. */
s32 facend_p4_distract(s32 on, f32 x, f32 z)
{
    s32 i, n = 0;
    if (!on) { allFight(); return R.nS; }
    for (i = 0; i < R.nS; i++) {
        ChrRecord *c = R.s[i].c;
        if (R.s[i].st == SS_DEAD || !liveChr(c) || c->chrnum != R.s[i].num) continue;
        if (R.s[i].st == SS_RUN) R.s[i].st = SS_HOLD;
        chrStopFiring(c); setAi(c, kP4Sleep);
        if (c->actiontype != ACT_STAND) chrlvMergeKneelToStand(c, 8.0f);
        arkAiDirHold(c); arkAiDirFace(c, x, z);
        faceXZ(c, x, z); n++;
    }
    for (i = 0; i < FACEND_P3_SLOTS; i++) {
        ChrRecord *c = facend_p3_jumper(i);
        if (!liveChr(c)) continue;
        chrStopFiring(c); setAi(c, kP4Sleep);
        if (c->actiontype != ACT_STAND) chrlvMergeKneelToStand(c, 8.0f);
        arkAiDirHold(c); arkAiDirFace(c, x, z);
        faceXZ(c, x, z); n++;
    }
    return n;
}
/* soldiers of the hall still firing at Bond right now (the distraction check) */
s32 facend_p4_firing(void)
{
    s32 i, n = 0;
    for (i = 0; i < R.nS; i++) {
        ChrRecord *c = R.s[i].c;
        if (R.s[i].st == SS_DEAD || !liveChr(c) || c->chrnum != R.s[i].num) continue;
        if ((c->actiontype == ACT_ATTACK || c->actiontype == ACT_ATTACKWALK) && !(c->act_attack.attacktype & TARGET_AIM_ONLY)) n++;
    }
    for (i = 0; i < FACEND_P3_SLOTS; i++) {
        ChrRecord *c = facend_p3_jumper(i);
        if (liveChr(c) && (c->actiontype == ACT_ATTACK || c->actiontype == ACT_ATTACKWALK) && !(c->act_attack.attacktype & TARGET_AIM_ONLY)) n++;
    }
    return n;
}

/* ------------------------------------------------------------------ info */
void facend_p4_info(FacendP4Info *o)
{
    s32 k;
    ChrRecord *ou = ouruC();
    if (!o) return;
    memset(o, 0, sizeof *o);
    o->entered = R.entered; o->stage = R.stage; o->stT = R.stT; o->blasted = R.blasted; o->blastT = R.blastT; o->explosion = R.explosion;
    o->slab = R.slabOn; o->slabLanded = R.slabLanded;
    { extern f32 portArkFacendDoorOpenPos(void); o->doorOpen = portArkFacendDoorOpenPos() > 0.9f; }
    o->stormSurvivors = R.survivors; o->stormSpawned = R.spawned; o->stormLive = stormLive(); o->stormArrived = stormArrived(); o->stormDead = stormDead();
    { FacendSquadInfo sq; facend_squad_info(&sq); o->reinforcements = R.reinf + sq.replSpawned; }   /* GM-26: the squad's replacements */ o->stormAssist = R.stormAssist; o->stormEngaged = R.engaged;
    o->ouruNum = ou ? ou->chrnum : -1; o->ouruSpawned = R.ouruSpawned; o->ouruArrived = R.ouruArrived; o->ouruInvincible = ou ? (ou->chrflags & CHRFLAG_INVINCIBLE) != 0 : 0;
    o->ouruHitsStorm = R.ouruHitsStorm; o->ouruHitsHostage = R.ouruHitsHostage; o->alecHitsStorm = R.alecHitsStorm; o->alecHitsHostage = R.alecHitsHostage;
    o->hostage = R.hostage; o->hostageT = R.hT; o->lines = R.lines; o->lastLine = R.lineIdx; o->executed = R.executed; o->execEarly = R.execEarly; o->execT = R.execT;
    o->alecDead = R.alecDead; o->alecDeadT = R.alecDeadT; o->music = R.music;
    o->exitMode = facend_p4_exit_mode(); o->unlockT = R.unlocked ? R.absT - R.unlockT : -1; o->exitUseLocked = R.useLocked;
    for (k = 0; k < 2; k++) {
        DoorRecord *d = (DoorRecord *)R.door[k];
        o->exitLocked[k] = d ? (d->keyflags & P4_LOCK_BIT) != 0 : -1;
        o->exitOpen[k] = d ? d->openPosition : -1.0f;
        o->exitClosed[k] = d ? (d->openPosition <= 0.01f && d->openstate != DOORSTATE_OPENING) : -1;
        o->exitOpenedAfter[k] = R.openedAfter[k];
    }
    o->bondRoom61 = R.bondRoom61; o->bondRoom65 = R.bondRoom65; o->clampsBelt = R.clampsBelt;
    o->jumpersFight = R.jumpersFight;
    o->ouruMid = R.ouruMid; o->surSt = R.surSt; o->surAssist = R.surAssist; o->kneelT = R.kneelT; o->firstSpawnT = R.firstSpawnT; o->spawnBeforeBlast = R.spawnBeforeBlast;
    o->ouruX = R.hx; o->ouruZ = R.hz; o->kneelX = R.kx; o->kneelZ = R.kz;
    o->kneelD = R.kneelD;
    { ChrRecord *a = alecC(), *ou = ouruC(); o->alecToOuru = (a && ou) ? distTo(a, ou->prop->pos.x / sc(), ou->prop->pos.z / sc()) : -1.0f; }
    o->blastByBomb = R.blastByBomb; o->blastFallback = R.blastFallback; o->stormOn = R.stormOn; o->stormOnT = R.stormOnT; o->shotT = R.shotT;
    o->seq = R.seq; o->seqT = R.seqT; o->nervNum = R.nervNum; o->nervFired = R.nervFired; o->nervHitTank = R.nervHitTank; o->nervDead = R.nervDead;
    o->nervShotBy = R.nervShotBy; o->ouruTurned = R.ouruTurned; o->volley = R.volley;
    o->gateHeld = R.gateHeld; o->gateSwept = R.gateSwept; o->gateVoided = R.gateVoided; o->gateOpenT = R.gateOpenT; o->nervRounds = R.nervRounds; o->nervSaw = R.nervSaw; o->rogueSaw = R.rogueSaw; o->nervBondHits = R.nervBondHits;
    o->turnMax = R.turnMax; o->backDone = R.backDone; o->exDone = R.exDone; o->exVoidNum = R.exVoidNum; o->offAim = R.offAim; o->offAimMax = R.offAimMax; o->offAimSamples = R.offAimSamples;
    o->holdTicks = R.holdTicks; o->rogueNum = R.rogueNum; o->turnMaxStep = R.turnMaxStep;
    o->sur = R.sur; o->surWhy = R.surWhy; o->surAt = R.surAt; o->surRail = R.surRail; o->railMax = R.railMax; o->railMaxPre = R.railMaxPre;
    o->ouruReach = R.ouruReach; o->ouruReachT = R.ouruReachT; o->ouruReachD = R.ouruReachD; o->hostAfterReach = R.hostAfterReach;
    o->splitSamples = R.splitSamples; o->splitBad = R.splitBad; o->splitA = R.splitA; o->splitB = R.splitB; o->splitO = R.splitO;
    o->blastByGlass = R.blastByGlass; o->blastGlassDt = R.blastGlassDt; o->ouruRunStartT = R.ouruRunStartT; o->ouruDownT = R.ouruDownT; o->unarmStartT = R.unarmStartT; o->unarmDoneT = R.unarmDoneT; o->hostStartT = R.hostStartT;
    o->ouruAvgSpeed = R.ouruMoveT > 0 ? R.ouruDist / (f32)R.ouruMoveT : 0.0f; o->ouruMoveT = R.ouruMoveT; o->ouruExHoldT = R.ouruExHoldT; o->absT = R.absT;
    o->unarmOn = R.unarmOn; o->unarmGrace = R.unarmGrace; o->unarmTicks = R.unarmTicks; o->armedFail = R.armedFail; o->armedFailT = R.armedFailT; o->bondKilled = R.bondKilled; o->alecStormTicks = R.alecStormTicks; o->voidRunMax = R.voidRunMax; o->voidChrs = R.voidChrs;
    o->tableau = R.tableau; o->tableauT = R.tableauT; o->tableauOnLock = R.tableauOnLock;
    o->rollAt = R.rollAt; o->rollByB = R.rollByB; o->rollFallback = R.rollFallback; o->holdFiredAfter = R.holdFiredAfter; o->holdChecks = R.holdChecks; o->nervRoll = R.nervRoll; o->execRoll = R.execRoll;
}

/* ------------------------------------------------------------------ GM-26 hooks for the squad */
s32 facend_p4_blasted(void) { return R.blasted; }
s32 facend_p4_abs_t(void) { return R.absT; }
s32 facend_p4_surrendered(void) { return R.sur; }
s32 facend_p4_route_down(f32 legs[][2], s32 max, s32 toFloor)
{
    P4Storm m;
    s32 k, n = 0, from;
    memset(&m, 0, sizeof m);
    captureFrame();
    route(&m, 0);
    from = 1;   /* skip the room-62 leg: the squad's own legs end in room 61 */
    for (k = from; k < m.nLeg && n < max; k++) {
        if (!toFloor && k > from + 1) break;   /* the catwalk: just through the frame */
        legs[n][0] = m.lx[k]; legs[n][1] = m.lz[k]; n++;
    }
    return n;
}
static s32 squadBehave(void);
s32 facend_p4_squad_behave(void)
{
    s32 b = squadBehave();
    if (b == SQB_FIGHT && facend_fire_gate()) b = SQB_AIM_BOND;   /* GM-28 #9: guns on Bond until the button */
    return b;
}
static s32 squadBehave(void)
{
    if (!R.entered) return SQB_FIGHT;                              /* package 3: the glass room's men fight */
    if (facend_esc_distracting()) return SQB_LOOK;
    switch (R.stage) {
    case P4S_BLAST_WAIT: return SQB_FIGHT;
    case P4S_STORM: return R.armedFail ? SQB_FIGHT : SQB_SPLIT;   /* GM-28 Q2: half on Alec, half on Bond */
    case P4S_HOSTAGE: return R.armedFail ? SQB_FIGHT : SQB_SPLIT;
    case P4S_SHOT: return R.armedFail || R.seq >= 11 ? SQB_FIGHT : R.alecHitDone ? SQB_AIM_BOND : SQB_SPLIT;
    default: return SQB_FIGHT;
    }
}
