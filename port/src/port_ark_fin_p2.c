/* Facility Finale package 2 (FINALE_SPEC 2.1 - 2.7). Runtime only; the stock setup and the ROM are untouched.
 * See port_ark_fin_p2.h for the flow. Coordinates are auth units (the Facility placement of port_ark_setup.c,
 * measured 26.11.2026 from the live setup and the room geometry, /workspace/ge/ark/plans):
 *   decoder door 61/68   centre 1910.2 / -569.6 (upper floor, y -32 stock); catwalk inside z -583 .. -639
 *   decoder stairs       flight 1 x 1892..1916 south from z -670 down to the landing z -726..-757 (y -257 stock),
 *                        U-turn, flight 2 x 1860..1885 north down to z -639..-670 (y -481), flight 3 x 1829..1854
 *                        south onto the bottling floor (y -577 stock = auth -6717.25) at z ~ -690
 *   green circle         stock 9850 / -4150 -> 1881.1 / -865.7 (bottling floor, room 68)
 *   south balcony        room 66, y 0 stock (auth -6605.5): x 1780..1904, z -1238.3 (railing, overlooks the hall)
 *                        .. -1269.3 (wall of room 65); prop 69 (door, pad 113 1841.8 / -1252) in that wall at
 *                        x 1826..1851; the balcony stairs go down west from x 1904 (z -1238..-1269) to the
 *                        landing x 1978..2010 (y -288 stock), U-turn, and back east to the hall at x ~1904, z -1200..-1232
 *   room-65 guards       stock chr 0x59 (1873.4 / -1333.9) and 0x5a (1821.5 / -1349.6), room 65 (runtime 201)
 *   tanks                2 columns x 2040.5 / 2114.9, 5 rows z -775.8 .. -1098.5 (radius 27.5); the rear third is
 *                        rows 4-5; Alec's cover spot is east of column 1 between rows 4 and 5 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern char *getenv(const char *);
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
#include "game/loadobjectmodel.h"
#include "game/model.h"
#include "game/initanitable.h"
#include "port_animext.h"
#include "port_ark_geo.h"
#include "port_ark_facend.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_p1.h"
#include "port_ark_fin_p2.h"
#include "port_ark_fin_gun.h"
#include "port_ark_fin_p3.h"
#include "port_ark_fin_clip.h"
#include "port_ark_fin_dec.h"

extern f32 get_room_data_float2(void);
extern stagesetup g_CurrentSetup;
extern s32 g_GlobalTimer;
extern void chrDetectRooms(ChrRecord *self);
extern void modelSetAnimation(Model *model, ModelAnimation *anim, s32 flip, f32 start, f32 speed, f32 merge);
extern void setsubroty(Model *model, f32 angle);
extern void setsuboffset(Model *model, coord3d *offset);
extern s32 plot_course_for_actor(ChrRecord *self, coord3d *arg1, StandTile *stan, SPEED speed);
extern void chrStopFiring(ChrRecord *self);
extern void sub_GAME_7F024CF8(ChrRecord *self, coord3d *pos);   /* chraction.c: ACT_RUNPOS, straight to a point, no waypoints */
extern f32 portArkFacendDoorOpenPos(void);
extern s32 portArkFacendRealDoor(f32 *cx, f32 *cy, f32 *cz, f32 *nx, f32 *nz, f32 *halfW, f32 *floorIn, f32 *floorOut, s32 *roomIn, s32 *roomOut);
extern s32 portArkFacendDoorLocked(void);
extern void portArkFacendP2Own(s32 on);
extern s32 portArkFacendP2Seal(const char *why);
extern void portArkFacendP2Alarm(const char *why);
extern s32 portArkFacendP2KeepOpen(void);
extern s32 portArkFacendP2CloseDoor(const char *why);
extern s32 portArkFacendP2HoldShut(void);
extern s32 portArkFacendIsDecoderDoor(ObjectRecord *o);
#include "game/bondview.h"   /* the top message window (talk lines replace each other at once) */

#define P2 "ark: facend: p2"
#define TPS 60
#define AUTHX(sx) ((f32)(ARK_AX + ARK_FA * ((sx) - ARK_FSX)))
#define AUTHZ(sz) ((f32)(ARK_AZ + ARK_FA * ((sz) - ARK_FSZ)))
#define P2_ALEC_CHR     0x83
#define P2_IN_X         1904.0f    /* Alec waits inside: the top of flight 1 */
#define P2_OFF_X        1891.5f    /* GM-25: just south of the room-68 plate spot on the catwalk (the first, short leg) */
#define P2_OFF_Z        (-600.0f)
#define P2_IN_Z         (-652.0f)
#define P2_PLACE_X      1902.0f    /* just inside the decoder door: the decoder goes on here */
#define P2_PLACE_Z      (-592.0f)
#define P2_LAND_X       1903.0f    /* the landing of the decoder stairs (first U-turn) */
#define P2_LAND_Z       (-742.0f)
#define P2_MID_X        1872.0f    /* foot of flight 2 (second U-turn) */
#define P2_MID_Z        (-655.0f)
#define P2_BOT_X        1842.0f    /* foot of flight 3, the bottling floor */
#define P2_BOT_Z        (-702.0f)
#define P2_FIRE_X       1881.0f    /* south of the circle, still in the main corridor: line to the balcony */
#define P2_FIRE_Z       (-960.0f)
#define P2_FIRE2_X      1893.0f
#define P2_FIRE2_Z      (-1000.0f)
/* GM-28 #16: Alec's run-and-gun lane on the hall floor below the balcony: 0 -> 1 -> 2, then 1 <-> 2 until both are down */
static const f32 kRfWp[3][2] = { { 1881.0f, -960.0f }, { 1893.0f, -1040.0f }, { 1874.0f, -1120.0f } };
#define P2_COVER_X      FACEND_ALEC_COVER_X   /* GM-28 #1: the front tank row (port_ark_fin_p2.h) */
#define P2_COVER_Z      FACEND_ALEC_COVER_Z
#define P2_GLASS_X      1665.0f    /* between panes 311 / 312 of room 62 (stock ~8720 / -2560) */
#define P2_GLASS_Z      (-558.0f)
#define P2_G1_X         1896.0f    /* top of the balcony stairs */
#define P2_G1_Z         (-1254.0f)
#define P2_G2_X         1836.0f    /* right against the railing */
#define P2_G2_Z         (-1243.0f)
#define P2_RAIL_Z       (-1238.3f) /* the balcony railing line */
#define P2_RAIL_LAND_Z  (-1214.0f) /* guard 2 lands here on the hall floor */
#define P2_STAIR_END_X  1986.0f    /* guard 1 ends on the balcony-stair landing */
#define P2_HALL_FLOOR   ((f32)ARK_DY)        /* -6717.25: bottling floor (y -577 stock) */
#define P2_BALC_FLOOR   ((f32)ARK_FY)        /* -6605.51: balcony / upper floor (y 0 stock) */
#define P2_DOOR69_X     1838.8f
#define P2_DOOR69_Z     (-1262.0f)
#define P2_SIGHT        60.0f      /* the nearsighted guards notice Bond only this close */
#define P2_STAIR_T      80
#define P2_RAIL_T       66

#define FE_T(x) ((u16)((((u16)(x) & 0xffu) << 8) | (((u16)(x) >> 8) & 0xffu)))
static const u8 kP2Sleep[] = { label(0x00) ai_sleep goto_first(0x00) ai_list_end };
/* kneel fire at Alec only (port_ark_facend.c kAiFight; kneel fire is the command that really fires). GM-21 (Rudi
 * t904u): the two room-65 guards fight Alec alone - never Bond, not even when Bond walks up to them or shoots them. */
static const u8 kP2Fight[] = {
    label(0x00)
    guard_try_fire_or_aim_at_target_kneel(FE_T(TARGET_CHR), FE_T(P2_ALEC_CHR), 0x03)
    ai_sleep
    goto_first(0x00)
    label(0x03)
    ai_sleep
    if_guard_is_firing(0x13)
    goto_first(0x00)
    label(0x13)
    goto_first(0x03)
    ai_list_end
};

enum { PS_NONE, PS_ENTER, PS_IN_WAIT, PS_TO_PLACE, PS_PLACE, PS_LAND, PS_MID, PS_BOT, PS_TRIG, PS_RUN, PS_FIRE, PS_RUN2, PS_COVER_RUN, PS_COVER, PS_PICK_RUN, PS_PICKUP, PS_RUNFIRE };
static const char *const kStage[] = { "none", "enter", "in_wait", "to_place", "place", "landing", "mid", "bottom", "to_circle", "run", "fire", "run2", "to_cover", "cover", "to_kf7", "pickup", "runfire" };

typedef struct P2Guard {
    ChrRecord *c; s16 num, bound;
    AIRecord *ai0; s32 flags0; f32 vis0, hear0;
    s32 blind, woke, out, arrived, outT, assist;
    s32 hits, forced, lastHitT, lastBy, killer, dead, boosted; f32 realMax;
    s32 rounds, spare;   /* GM-18: Alec's real rounds at him; 1 = his one round killed him, the stock hit is skipped */
    s32 aimBond, aimAlec, firedBond, firedAlec, bondHitsBlocked, retarget;   /* GM-21: ticks aiming at / rounds at Bond vs Alec */
    s32 fall, fallT, animSet; f32 x0, y0, z0, x1, y1, z1, yPeak;
    FacendClip clip; s32 gunDrop;   /* GM-9: the box-authored fall clip drives him (port_ark_fin_clip.c) */
} P2Guard;
static void tickGuards(s32 dt);
static void guardsOutEarly(void);

static struct {
    s32 armed, stage, stT, repath, legT;
    s32 doorSeen, doorAssist, alecIn, bondIn, calls, lastCall, waitTicks;
    s32 chrDoorBlocked;
    s32 sealed, placed, alarm, sprintTicks, sprintAssist, trigger, trigForced;
    s32 fireIdx, fireT, door69Opened, cover, coverTicks, line, ambushT, timeoutKill;
    s32 inOwn;
    s32 decGrab, decT;   /* t867u: Alec takes the decoder out of the room-61 plate (1 to the plate, 2 at it, 3 in hand) */
    s32 decApplied, decAppliedT, decRefused;   /* decRefused: GM-28 #11 'Wait for Alec.' */   /* GM-17: Bond applied the decoder (gunfire.c hook) - seated at once, g_GlobalTimer */
    s32 settle, talk, talkT, talkN, talkAt[FACEND_P2_TALK_N], plugT, fateTick, plugTick, doorShutT, plugAge, spotOk, toLeg; f32 spotX, spotZ, spotShift, spotErr, faceErr;   /* GM-17 */
    s32 pickup, pickT, pickCollected, pickGun, pickAssist, glassAsk; f32 pickX, pickZ;
    s32 frameOk; f32 dcx, dcz, dnx, dnz;
    s32 refireAt;   /* GM-28 */
    s32 alecRounds, extraRounds, strayRounds, stopFire, killOrder[2], killN, killT[2], coverT, prestaged, kill2GT, coverGT;   /* GM-18 */
    DoorRecord *door69;
    P2Guard g[2];
    /* GM-25: Alec's motion watch (t915u decoder glitch, t916u gallery smoothness / KF7 pickup) */
    s32 landTop, runOrderT, runStall, runMoved, runReissue, offLeg, runSlide; f32 runX0, runZ0;
    s32 monOn, monYawSnaps, monKneel, monActChg, monLastAct, monRuns; f32 monYaw, monYawMax; s32 monHave;
    s32 decMonOn, decYawSnaps, decActChg, decLastAct, decHave, decYawEased, monKneelFix; f32 decYaw, decYawMax;
    s32 gunSeen, gunRetarget; f32 gunX, gunZ, pickGunDist;
    /* GM-28 #16 (Rudi t1003u): Alec runs and guns the two room-65 guards - never stands still while engaging */
    s32 monYawEased, earlyOut, earlyOutT, rfOn, rfWp, rfNext, rfShots, rfShotsStill, rfStill, rfStillRun, rfStillMax, rfEngT, rfLoops, rfHave; f32 rfX, rfZ, rfSpeed;
} P;

static f32 sc(void) { f32 s = get_room_data_float2(); return s > 0.0001f ? s : 1.0f; }
static void setAi(ChrRecord *c, const u8 *ai) { if (!c) return; c->ailist = (AIRecord *)ai; c->aioffset = 0; c->sleep = 0; c->chrflags |= CHRFLAG_00040000; }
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
static s32 runTo(ChrRecord *c, f32 x, f32 z, SPEED sp)
{
    f32 fy = 0, ax, ay, az; coord3d to; StandTile *t;
    if (!facend_chr_live(c)) return 0;
    authOf(c, &ax, &ay, &az);
    t = tileAt(x, ay, z, &fy);
    if (!t) { printf(P2 ": runTo %.0f %.0f: no floor\n", x, z); return 0; }
    to.x = x * sc(); to.y = fy; to.z = z * sc();
    return plot_course_for_actor(c, &to, t, sp);
}
/* put a chr on the floor at (x, z), probing down from yAuth + 40 */
static s32 placeChr(ChrRecord *c, f32 x, f32 yAuth, f32 z)
{
    f32 fy = 0, s = sc(); StandTile *t;
    if (!c || !c->prop) return 0;
    if (!(t = tileAt(x, yAuth, z, &fy))) return 0;
    c->prop->pos.x = x * s; c->prop->pos.y = fy + 22.0f * s; c->prop->pos.z = z * s;
    c->prop->stan = t;
    chrDetectRooms(c);
    if (c->model) setsuboffset(c->model, &c->prop->pos);
    c->chrflags |= CHRFLAG_INIT;
    return 1;
}
/* assist: a run-speed step toward (x, z) on the floor under him (logged by the caller) */
static s32 glideStep(ChrRecord *c, f32 x, f32 z, f32 step)
{
    f32 ax, ay, az, dx, dz, d;
    if (!facend_chr_live(c)) return 0;
    authOf(c, &ax, &ay, &az);
    dx = x - ax; dz = z - az; d = sqrtf(dx * dx + dz * dz);
    if (d <= step) return placeChr(c, x, ay - 22.0f, z);
    faceXZ(c, x, z);
    return placeChr(c, ax + dx / d * step, ay - 22.0f, az + dz / d * step);
}
static void standStill(ChrRecord *c)
{
    if (!c || !c->model) return;
    chrStopFiring(c);
    if (c->actiontype != ACT_STAND) chrlvMergeKneelToStand(c, 12.0f);
}
/* GM-17: straight across the catwalk to (x, z) - the waypoint nav (GOPOS) routed him down the stairs and back */
static s32 straightTo(ChrRecord *c, f32 x, f32 z)
{
    f32 fy = 0.0f; coord3d to;
    if (!facend_chr_live(c) || !tileAt(x, P2_BALC_FLOOR, z, &fy)) return 0;
    to.x = x * sc(); to.y = fy; to.z = z * sc();
    sub_GAME_7F024CF8(c, &to);
    c->act_runpos.neardist = 1.5f * sc();   /* the stock 30 world units would stop him 7 auth short of the plate */
    return 1;
}
/* GM-17: a settle step that stays on the catwalk (probed from the upper floor, never the hall floor below it) */
static s32 catGlide(ChrRecord *c, f32 x, f32 z, f32 step)
{
    f32 ax, ay, az, dx, dz, d;
    if (!facend_chr_live(c)) return 0;
    authOf(c, &ax, &ay, &az);
    dx = x - ax; dz = z - az; d = sqrtf(dx * dx + dz * dz);
    if (d <= step) return placeChr(c, x, P2_BALC_FLOOR, z);
    return placeChr(c, ax + dx / d * step, P2_BALC_FLOOR, az + dz / d * step);
}
/* GM-25: a smooth turn toward (x, z), at most maxStep rad per call (never a snap) */
static void turnTo(ChrRecord *c, f32 x, f32 z, f32 maxStep)
{
    f32 ax, ay, az, h, want, e;
    if (!c || !c->model || !c->prop) return;
    authOf(c, &ax, &ay, &az);
    if ((x - ax) * (x - ax) + (z - az) * (z - az) < 1e-4f) return;
    h = getsubroty(c->model); want = atan2f(x - ax, z - az);
    e = want - h; while (e > 3.14159265f) e -= 6.2831853f; while (e < -3.14159265f) e += 6.2831853f;
    if (e > maxStep) e = maxStep; else if (e < -maxStep) e = -maxStep;
    setsubroty(c->model, h + e);
}
/* GM-25 (t915u): ACT_RUNPOS straight to (x, z) on the floor he stands on, arriving within near auth (no stop on the spot) */
static s32 straightRun(ChrRecord *c, f32 x, f32 z, f32 near)
{
    f32 fy = 0.0f, ax, ay, az; coord3d to;
    if (!facend_chr_live(c)) return 0;
    authOf(c, &ax, &ay, &az);
    if (!tileAt(x, ay - 22.0f, z, &fy)) return 0;
    to.x = x * sc(); to.y = fy; to.z = z * sc();
    sub_GAME_7F024CF8(c, &to);
    c->act_runpos.neardist = near * sc();
    return 1;
}
/* GM-25 (t916u): the standing one-handed PP7 fire at a chr (as the lab shot of package 1): the gun comes up just
 * before the clip's shoot frame, he never kneels; re-issued only when he is not already on that target */
extern bool actor_aim_at_actor(ChrRecord *self, s32 attack_type, s32 b);
extern struct weapon_firing_animation_table pistol_firing_animation_group1[];
static s32 clipOn;   /* GM-25: our standing clip is on this attack (GM-28: 0 = the next shot of the same attack) */
static void standFireAt(ChrRecord *a, ChrRecord *t)
{
    struct weapon_firing_animation_table *row = &pistol_firing_animation_group1[0];
    if (!a || !t || !a->model) return;
    if (a->actiontype != ACT_ATTACK || (s32)(u16)a->act_attack.entityid != (s32)(u16)t->chrnum) {
        if (a->actiontype == ACT_ATTACK) chrStopFiring(a);
        actor_aim_at_actor(a, TARGET_CHR, (s32)t->chrnum);
        clipOn = 0;
    }
    /* GM-25: the stock attack picks the kneeling variant at random (unk54 0) - he fires from his feet (the standing
     * variant at once, no re-issue loop), and our standing clip goes on even when the stock picked this very row */
    if (a->actiontype == ACT_ATTACK && a->act_attack.unk54 == 0) a->act_attack.unk54 = 1;
    if (a->actiontype == ACT_ATTACK && (a->act_attack.animfloats != row || !clipOn)) {
        clipOn = 1;
        f32 st = row->shoot_start_frame - FACEND_P2_FIRE_LEAD;
        if (st < row->start_frame) st = row->start_frame;
        a->act_attack.animfloats = row;
        modelSetAnimation(a->model, (ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_fire_standing_one_handed_weapon], 0, st, FACEND_P2_FIRE_SPEED, 10.0f);
        if (row->end_frame >= 0.0f) modelSetAnimEndFrame(a->model, row->end_frame);
    }
}
static ChrRecord *alecC(void) { return facend_role_chr(FACEND_ROLE_ALEC); }
static void stage(s32 st, const char *why)
{
    printf(P2 ": alec %s -> %s (%s, %d ticks)\n", kStage[P.stage], kStage[st], why ? why : "", P.stT);
    P.stage = st; P.stT = 0; P.repath = 0; P.legT = 0;
}
const char *facend_p2_stage_name(s32 st) { return (st >= 0 && st <= PS_PICKUP) ? kStage[st] : "?"; }
static s32 bondRoom(void) { return (g_CurrentPlayer && g_CurrentPlayer->prop && g_CurrentPlayer->prop->stan) ? (s32)g_CurrentPlayer->prop->stan->room : -1; }
static void bondAuthP(f32 *x, f32 *y, f32 *z) { f32 s = sc(); *x = g_CurrentPlayer->prop->pos.x / s; *y = g_CurrentPlayer->prop->pos.y / s; *z = g_CurrentPlayer->prop->pos.z / s; }
/* the decoder-door frame, taken at arm time while the door is shut (it slides when it opens) */
static s32 doorFrame(void)
{
    f32 cy;
    if (P.frameOk) return 1;
    if (portArkFacendDoorOpenPos() > 0.001f) return 0;
    if (!portArkFacendRealDoor(&P.dcx, &cy, &P.dcz, &P.dnx, &P.dnz, NULL, NULL, NULL, NULL, NULL)) return 0;
    P.frameOk = 1;
    printf(P2 ": decoder door frame %.1f %.1f, inside normal %.2f %.2f\n", P.dcx, P.dcz, P.dnx, P.dnz);
    return 1;
}
static f32 sideOf(f32 x, f32 z) { return (x - P.dcx) * P.dnx + (z - P.dcz) * P.dnz; }
static s32 bondInside(void)
{
    f32 x, y, z; s32 r = bondRoom();
    if (!P.frameOk || !g_CurrentPlayer || !g_CurrentPlayer->prop) return 0;
    bondAuthP(&x, &y, &z);
    return r != FACEND_ROOM(61) && r >= FACEND_ROOM(62) && r <= FACEND_ROOM(70) && sideOf(x, z) > 22.0f;
}
static s32 chrInside(ChrRecord *c)
{
    f32 x, y, z; s32 r;
    if (!P.frameOk || !facend_chr_live(c)) return 0;
    r = c->prop->stan ? (s32)c->prop->stan->room : -1;
    authOf(c, &x, &y, &z);
    return r != FACEND_ROOM(61) && sideOf(x, z) > 22.0f;
}
static void line(const char *l, const char *why)
{
    hudmsgTopShow((char *)l);
    printf(P2 ": line (%s): %s", why, l);
}
/* GM-17: a talk line shows at once, replacing what is on screen (the stock window would hold the old line
 * one more second and then show it late), stays 4 s unless the next one replaces it */
static void talkLine(s32 k, const char *why)
{
    static const char *const kTalk[FACEND_P2_TALK_N] = {
        FACEND_LINE_TOO_EASY, FACEND_LINE_HALF_LUCK, FACEND_LINE_OTHER_HALF, FACEND_LINE_FATE, FACEND_LINE_SET_TIMER, FACEND_LINE_SIX_OK };
    if (k < 0 || k >= FACEND_P2_TALK_N || P.talkN != k) return;
    display_upper_text_window = 0;
    upper_text_window_timer = -1;
    hudmsgTopShow((char *)kTalk[k]);
    P.talkAt[k] = g_GlobalTimer;   /* the spec checks the order and the gaps */
    P.talkN = k + 1;
    printf(P2 ": talk %d/%d (%s, t %d): %s", k + 1, FACEND_P2_TALK_N, why, g_GlobalTimer, kTalk[k]);
}
/* the two lines while Alec sprints off, counted from the plug (shared by the seal and the ambush tick) */
static void sprintTalk(void)
{
    if (!P.placed) return;
    if (P.talkN == 4 && P.plugAge >= FACEND_P2_TALK_SET_T) talkLine(4, "Alec sprints off down the stairs");
    if (P.talkN == 5 && P.plugAge >= FACEND_P2_TALK_SIX_T) talkLine(5, "Bond answers");
}

/* ------------------------------------------------------------------ guards: binding, the nearsighted watch, damage */
static ChrRecord *gC(s32 i)
{
    P2Guard *g = &P.g[i];
    if (!g->bound || !g->c || g->c->chrnum != g->num || !g->c->model || !g->c->prop) return NULL;
    return g->c;
}
ChrRecord *facend_p2_guard(s32 i) { return (i == 0 || i == 1) ? gC(i) : NULL; }
s32 facend_p2_guard_spot(s32 i, f32 *x, f32 *z) { if (i < 0 || i > 1) return 0; *x = i ? P2_G2_X : P2_G1_X; *z = i ? P2_G2_Z : P2_G1_Z; return 1; }
static s32 gDying(ChrRecord *c) { return !c || chrIsDead(c) || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD || c->actiontype == ACT_PREARGH || (c->hidden & CHRHIDDEN_REMOVE); }
static s32 gLive(s32 i) { ChrRecord *c = gC(i); return c && !gDying(c); }
static void bindGuards(void)
{
    s32 i, n = 0, idx[8];
    for (i = 0; i < g_NumChrSlots && n < 8; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        if (!facend_chr_live(c) || !c->prop->stan || (s32)c->prop->stan->room != FACEND_ROOM(65)) continue;
        if ((s32)(u16)c->chrnum == P2_ALEC_CHR) continue;
        idx[n++] = i;
    }
    if (n >= 2) {   /* guard 1 = the one nearer the balcony stairs (larger x, west), guard 2 the other */
        s32 a = idx[0], b = idx[1];
        if (g_ChrSlots[b].prop->pos.x > g_ChrSlots[a].prop->pos.x) { s32 t = a; a = b; b = t; }
        idx[0] = a; idx[1] = b;
    }
    for (i = 0; i < 2; i++) {
        P2Guard *g = &P.g[i];
        ChrRecord *c;
        if (i >= n) { printf(P2 ": room-65 guard %d missing (%d live chrs in room 65)\n", i + 1, n); continue; }
        c = &g_ChrSlots[idx[i]];
        if (!facend_role_bind(i ? FACEND_ROLE_R65_GUARD2 : FACEND_ROLE_R65_GUARD1, c, i ? "room-65 guard 2 (railing)" : "room-65 guard 1 (balcony stairs)")) continue;
        g->c = c; g->num = c->chrnum; g->bound = 1;
        g->ai0 = c->ailist; g->flags0 = (s32)c->chrflags; g->vis0 = c->visionrange; g->hear0 = c->hearingscale;
        g->realMax = c->maxdamage > 0.5f ? c->maxdamage : 4.0f;
        c->visionrange = g->vis0 * 0.02f; c->hearingscale = 0.0f;
        setAi(c, kP2Sleep);
        g->blind = 1;
        if (i == 1) facend_gun_set(c, FACEND_GUN_KF7, 1, "room-65 guard 2 carries the KF7 Soviet Alec takes from him");
        { f32 x, y, z; authOf(c, &x, &y, &z);
          printf(P2 ": room-65 guard %d = chr 0x%x at %.1f %.1f %.1f: nearsighted (vision %.2f -> %.2f, hearing %.2f -> 0, list held)\n", i + 1, (u32)(u16)c->chrnum, x, y, z, g->vis0, c->visionrange, g->hear0); }
    }
}
static void restoreSight(s32 i, const char *why)
{
    P2Guard *g = &P.g[i];
    ChrRecord *c = gC(i);
    if (!g->blind) return;
    g->blind = 0;
    if (!c) return;
    c->visionrange = g->vis0; c->hearingscale = g->hear0 > 0.0f ? g->hear0 : 1.0f;
    printf(P2 ": room-65 guard %d (chr 0x%x) back to normal sight / hearing (%s)\n", i + 1, (u32)(u16)g->num, why);
}
static void wake(s32 i, const char *why)
{
    P2Guard *g = &P.g[i];
    ChrRecord *c = gC(i);
    if (!g->blind) return;
    restoreSight(i, why);
    g->woke = 1;
    if (c && !gDying(c)) {   /* GM-21: not the stock list (it hunts Bond) - the Alec-only fight list, on his spot */
        setAi(c, kP2Fight);
        c->alertness = 255;
        printf(P2 ": room-65 guard %d (chr 0x%x) awake (%s): fights Alec only, never Bond\n", i + 1, (u32)(u16)g->num, why);
    }
}
static void boost(s32 i)
{
    P2Guard *g = &P.g[i]; ChrRecord *c = gC(i);
    if (!c || g->boosted) return;
    g->realMax = c->maxdamage > 0.5f ? c->maxdamage : g->realMax;
    c->maxdamage = 1000.0f; g->boosted = 1;
}
static void unboost(s32 i, s32 clamp)
{
    P2Guard *g = &P.g[i]; ChrRecord *c = gC(i);
    if (!c || !g->boosted) return;
    c->maxdamage = g->realMax; g->boosted = 0;
    if (clamp && c->damage > g->realMax * 0.75f) c->damage = g->realMax * 0.6f;
}
static s32 guardIdx(ChrRecord *c) { s32 i; for (i = 0; i < 2; i++) if (c && gC(i) == c) return i; return -1; }
void facend_p2_note_hit(ChrRecord *c, s32 byPlayer)
{
    s32 i;
    if (!P.armed || (i = guardIdx(c)) < 0) return;
    if (byPlayer) { unboost(i, 0); P.g[i].lastBy = 2; return; }
    if (P.inOwn) { P.g[i].lastBy = 1; return; }
    boost(i);               /* a stray round (Alec's stock round, another guard): never a kill - Alec's count decides */
    if (P.g[i].lastBy != 2) P.g[i].lastBy = 3;
}
static void ownHit(s32 i, s32 lethal, const char *why)
{
    ChrRecord *c = gC(i), *a = alecC();
    P2Guard *g = &P.g[i];
    coord3d dir;
    if (!c || gDying(c)) return;
    dir.x = a ? c->prop->pos.x - a->prop->pos.x : 0.0f; dir.y = 0.0f; dir.z = a ? c->prop->pos.z - a->prop->pos.z : 1.0f;
    c->chrflags &= ~CHRFLAG_INVINCIBLE;
    if (lethal) { unboost(i, 0); c->damage = g->realMax; }
    else { boost(i); }
    P.inOwn = 1;
    handles_shot_actors(c, HIT_CHEST, &dir, (a && a->act_attack.attack_item) ? a->act_attack.attack_item : ITEM_WPPK, 0);
    P.inOwn = 0;
    g->lastBy = 1;
    printf(P2 ": Alec hit %d/%d on guard %d (chr 0x%x)%s (%s)\n", g->hits, i ? FACEND_R65_HITS_G2 : FACEND_R65_HITS_G1, i + 1, (u32)(u16)g->num, lethal ? " - lethal" : "", why);
}
static void countHit(s32 i, const char *why)
{
    P2Guard *g = &P.g[i];
    s32 need = i ? FACEND_R65_HITS_G2 : FACEND_R65_HITS_G1;
    g->hits++; g->lastHitT = P.fireT;
    ownHit(i, g->hits >= need, why);
}
/* GM-18: the per-tick fire hook no longer counts anything - a call there is not a round (the stock code calls it on
 * every firing tick, the round itself only comes on the weapon's fire frames). Rounds are counted in
 * facend_p2_alec_round, from portArkAlecShot, which runs exactly once per real round. */
void facend_p2_alec_fired(ChrRecord *shooter) { (void)shooter; }
/* GM-18 (5.6): one of Alec's real rounds. In the ambush, at the guard he is firing at: the round flies straight at
 * that guard's chest, the hit is lethal at once (one shot, one hit, the fall), the stock hit on the dying guard is
 * spared and Alec stops firing right after the action tick (facend_p2_stamp) - no second round. */
PropRecord *facend_p2_alec_round(ChrRecord *self, f32 *from, f32 *dir)
{
    s32 i;
    ChrRecord *c;
    f32 d[3], l;
    if (!P.armed || facend_phase() != FACEND_PHASE_BALCONY_AMBUSH || !self || self != alecC() || !from || !dir) return NULL;
    P.alecRounds++;
    i = P.fireIdx;
    if ((P.stage != PS_FIRE && P.stage != PS_RUNFIRE) || i < 0 || i > 1 || !(c = gC(i))
        || (P.stage == PS_FIRE && ((self->act_attack.attacktype & TARGET_CHR) == 0 || (s32)(u16)self->act_attack.entityid != (s32)(u16)c->chrnum))) {
        P.strayRounds++;
        printf(P2 ": Alec round %d at nobody of the balcony (stage %s) - stray\n", P.alecRounds, kStage[P.stage]);
        return NULL;
    }
    if (gDying(c) || P.g[i].spare) {
        P.extraRounds++; P.stopFire = 1;
        printf(P2 ": Alec round %d at guard %d after the lethal hit - extra (stopped)\n", P.alecRounds, i + 1);
        return NULL;
    }
    d[0] = c->prop->pos.x - from[0]; d[1] = (c->prop->pos.y + 8.0f * sc()) - from[1]; d[2] = c->prop->pos.z - from[2];   /* chest height */
    l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (l > 1.0f) { dir[0] = d[0] / l; dir[1] = d[1] / l; dir[2] = d[2] / l; }
    P.g[i].rounds++;
    if (P.stage == PS_RUNFIRE && P.rfSpeed < FACEND_P2_RF_STILL) P.rfShotsStill++;   /* GM-28 #16: a round from a standing Alec */
    printf(P2 ": Alec round %d: round %d at guard %d (chr 0x%x), %.0f auth, straight at him%s\n", P.alecRounds, P.g[i].rounds, i + 1, (u32)(u16)c->chrnum, l / sc(),
           P.stage == PS_RUNFIRE ? (P.rfSpeed < FACEND_P2_RF_STILL ? " (run-and-gun: STANDING)" : " (run-and-gun: on the run)") : "");
    countHit(i, "Alec's round");
    if (P.g[i].hits >= (i ? FACEND_R65_HITS_G2 : FACEND_R65_HITS_G1)) { P.g[i].spare = 1; P.stopFire = 1; }   /* GM-28 #2: the lethal one */
    return c->prop;
}
s32 facend_p2_alec_spare(ChrRecord *self, ChrRecord *victim)
{
    s32 i;
    if (!P.armed || !self || self != alecC() || (i = guardIdx(victim)) < 0) return 0;
    return P.g[i].spare || gDying(victim);
}
s32 facend_p2_test_bond_kills(s32 i)
{
    ChrRecord *c = (i == 0 || i == 1) ? gC(i) : NULL;
    coord3d dir;
    if (!c || gDying(c)) return 0;
    unboost(i, 0);
    c->chrflags &= ~CHRFLAG_INVINCIBLE;
    c->damage = P.g[i].realMax;
    dir.x = c->prop->pos.x - g_CurrentPlayer->prop->pos.x; dir.y = 0.0f; dir.z = c->prop->pos.z - g_CurrentPlayer->prop->pos.z;
    printf(P2 ": TEST: room-65 guard %d (chr 0x%x) is shot by Bond (player-attributed hit)\n", i + 1, (u32)(u16)c->chrnum);
    handles_shot_actors(c, HIT_CHEST, &dir, ITEM_WPPK, 1);
    return 1;
}

/* ------------------------------------------------------------------ the two falls */
static ModelAnimation *fallAnim(s32 i)
{
    ModelAnimation *a = portAnimExtAnim(i ? FACEND_R65_RAIL_FALL_ANIM : FACEND_R65_STAIR_FALL_ANIM);
    if (!a) {   /* fallback: the stock backward fall (the relocated pointer table, see port_ark_facend.c) */
        s32 id = ANIM_death_backward_fall_face_up1;
        if (id >= 0 && id < ANIM_MAX && animation_table_ptrs1[id] != 0 && animation_table_ptrs1[id] != 1) a = (ModelAnimation *)animation_table_ptrs1[id];
    }
    return a;
}
static void startFall(s32 i)
{
    P2Guard *g = &P.g[i];
    ChrRecord *c = g->c;
    f32 fy = 0;
    if (g->fall || !c || !c->prop) return;
    g->fall = 1; g->fallT = 0; g->animSet = 0;
    authOf(c, &g->x0, &g->y0, &g->z0);
    if (i == 0) {   /* down the balcony stairs, west along the upper flight to the landing */
        g->x1 = P2_STAIR_END_X; g->z1 = g->z0 < -1266.0f ? -1266.0f : g->z0 > -1241.0f ? -1241.0f : g->z0;
        g->y1 = tileAt(g->x1, g->y0 - 22.0f, g->z1, &fy) ? fy / sc() + 22.0f : g->y0 - 55.0f;
    } else {        /* over the railing, onto the hall floor */
        g->x1 = g->x0; g->z1 = P2_RAIL_LAND_Z;
        g->y1 = tileAt(g->x1, P2_HALL_FLOOR + 15.0f, g->z1, &fy) ? fy / sc() + 22.0f : P2_HALL_FLOOR + 22.0f;
        g->yPeak = g->y0 + 18.0f;
    }
    if (c->actiontype == ACT_DIE) { c->act_die.timeextra = 0.0f; c->act_die.extraspeed.x = c->act_die.extraspeed.y = c->act_die.extraspeed.z = 0.0f; }
    printf(P2 ": guard %d (chr 0x%x) %s from %.1f %.1f %.1f to %.1f %.1f %.1f (killer %s)\n", i + 1, (u32)(u16)g->num,
           i ? "falls over the railing" : "tumbles down the balcony stairs", g->x0, g->y0, g->z0, g->x1, g->y1, g->z1,
           g->killer == 1 ? "Alec" : g->killer == 2 ? "Bond" : "other");
}
static s32 ownClip(s32 i, const short (**path)[3], s32 *n, f32 *ax, f32 *az, f32 *th)
{
    if ((i ? FACEND_R65_RAIL_FALL_ANIM : FACEND_R65_STAIR_FALL_ANIM) == (i ? PORT_ANIMEXT_R65_RAIL_FALL : PORT_ANIMEXT_R65_STAIR_FALL)) {
        if (i) { *path = port_anim_r65_rail_fall_path; *n = 96; *ax = FACEND_R65_G2_ANCHOR_X; *az = FACEND_R65_G2_ANCHOR_Z; *th = atan2f(0.0f, 1.0f); }
        else   { *path = port_anim_r65_stair_fall_path; *n = 96; *ax = FACEND_R65_G1_ANCHOR_X; *az = FACEND_R65_G1_ANCHOR_Z; *th = atan2f(-1.0f, 0.0f); }
        return 1;
    }
    return 0;
}
static void setFallAnim(s32 i)
{
    P2Guard *g = &P.g[i];
    ChrRecord *c = g->c;
    ModelAnimation *an;
    const short (*path)[3] = NULL; s32 n = 0; f32 ax = 0, az = 0, th = 0, fy = 0;
    if (g->animSet || !c || !c->model) return;
    if (c->actiontype == ACT_PREARGH) return;   /* the die action sets its own clip on entry: ours goes on after it */
    g->animSet = 1;
    an = fallAnim(i);
    if (c->actiontype == ACT_DIE) { c->act_die.timeextra = 0.0f; c->act_die.extraspeed.x = c->act_die.extraspeed.y = c->act_die.extraspeed.z = 0.0f; }
    if (an && an == portAnimExtAnim(i ? FACEND_R65_RAIL_FALL_ANIM : FACEND_R65_STAIR_FALL_ANIM) && ownClip(i, &path, &n, &ax, &az, &th)) {
        /* GM-9: the clip plays in place under the die action; the pelvis follows its path from the anchor */
        f32 floorA = tileAt(g->x0, g->y0 - 22.0f, g->z0, &fy) ? fy / sc() : P2_BALC_FLOOR;
        if (facend_clip_begin(&g->clip, c, an, path, n, ax, az, th, floorA, FACEND_R65_FALL_SPEED, 0.0f, 0, FACEND_R65_CLIP_BLEND)) {
            f32 ey = 0;
            facend_clip_point(&g->clip, facend_clip_end_frame(&g->clip), &g->x1, &ey, &g->z1);   /* where he will lie */
            printf(P2 ": guard %d fall clip %d on (in place, path-driven from %.1f %.1f, act %d)\n", i + 1, i ? FACEND_R65_RAIL_FALL_ANIM : FACEND_R65_STAIR_FALL_ANIM, ax, az, c->actiontype);
            return;
        }
    }
    if (an) {
        modelSetAnimation(c->model, an, 0, 0.0f, FACEND_R65_FALL_SPEED, 0.0f);
        /* guard 1 faces east (his back down the stairs: tumble back), guard 2 faces the hall (forward over the rail) */
        setsubroty(c->model, i ? atan2f(0.0f, 1.0f) : atan2f(-1.0f, 0.0f));
    }
    printf(P2 ": guard %d fall clip %s (id %d, act %d)\n", i + 1, an ? "on" : "MISSING", i ? FACEND_R65_RAIL_FALL_ANIM : FACEND_R65_STAIR_FALL_ANIM, c->actiontype);
}
static void putAt(ChrRecord *c, f32 x, f32 y, f32 z, f32 probeY)
{
    f32 s = sc(), fy = 0; StandTile *t = tileAt(x, probeY, z, &fy);
    c->prop->pos.x = x * s; c->prop->pos.y = y * s; c->prop->pos.z = z * s;
    if (t) c->prop->stan = t;
    chrDetectRooms(c);
    if (c->model) setsuboffset(c->model, &c->prop->pos);
}
void facend_p2_stamp(void)
{
    s32 i;
    if (!P.armed) return;
    if (P.stopFire) {   /* GM-18: his one round is out - the gun goes quiet after this action tick (no second round) */
        ChrRecord *a = alecC();
        P.stopFire = 0;
        if (a && facend_chr_live(a)) chrStopFiring(a);
    }
    for (i = 0; i < 2; i++) {
        P2Guard *g = &P.g[i];
        ChrRecord *c = g->c;
        f32 u, x, y, z, fy = 0, s = sc();
        if (!g->fall || !c || !c->prop || c->chrnum != g->num) continue;
        if (!g->animSet) setFallAnim(i);
        if (g->clip.on) {   /* GM-9: the clip drive (the corpse holds the clip's last frame where it ended) */
            facend_clip_stamp(&g->clip);
            if (i == 1 && !g->gunDrop && g->clip.frame >= FACEND_R65_G2_GUN_DROP_F) {
                g->gunDrop = 1;
                facend_gun_drop_held(c, "guard 2 hits the hall floor: his KF7 Soviet comes loose for Alec");
            }
            if (g->fall == 1 && g->clip.ended) {
                f32 fy2 = 0;
                g->fall = 2;
                g->x1 = g->clip.x; g->z1 = g->clip.z;
                g->y1 = tileAt(g->x1, g->clip.y - 10.0f, g->z1, &fy2) ? fy2 / s + 22.0f : g->clip.y;
                printf(P2 ": guard %d landed at %.1f %.1f %.1f room %d (pelvis y %.1f, from y %.1f, %d ticks, %d stamps)\n", i + 1, g->x1, g->y1, g->z1,
                       c->prop->stan ? (s32)c->prop->stan->room : -1, g->clip.y, g->y0, g->fallT, g->clip.stamps);
            }
            continue;
        }
        if (g->fall == 2) { putAt(c, g->x1, g->y1, g->z1, g->y1 - 22.0f); continue; }   /* the corpse stays where it landed */
        if (i == 0) {
            f32 e;
            u = (f32)g->fallT / P2_STAIR_T; if (u > 1.0f) u = 1.0f;
            e = u * (2.0f - u);   /* ease out: he rolls fast off the top step */
            x = g->x0 + (g->x1 - g->x0) * e; z = g->z0 + (g->z1 - g->z0) * e;
            { f32 cy = c->prop->pos.y / s - 22.0f; y = tileAt(x, cy, z, &fy) ? fy / s + 22.0f : c->prop->pos.y / s; }
            putAt(c, x, y, z, y - 22.0f);
        } else {
            u = (f32)g->fallT / P2_RAIL_T; if (u > 1.0f) u = 1.0f;
            if (u < 0.3f) {   /* tips forward up and over the railing */
                f32 k = u / 0.3f;
                z = g->z0 + ((P2_RAIL_Z + 4.0f) - g->z0) * k;
                y = g->y0 + (g->yPeak - g->y0) * sinf(k * 1.5707963f);
            } else {          /* drops clear of the balcony edge onto the hall floor */
                f32 k = (u - 0.3f) / 0.7f;
                z = (P2_RAIL_Z + 4.0f) + (g->z1 - (P2_RAIL_Z + 4.0f)) * (k < 0.6f ? k / 0.6f : 1.0f);
                y = g->yPeak - (g->yPeak - g->y1) * k * k;
            }
            x = g->x0;
            putAt(c, x, y, z, (u < 0.3f ? g->y0 - 22.0f : P2_HALL_FLOOR + 15.0f));
        }
        if (u >= 1.0f) {
            g->fall = 2;
            if (i == 0) g->y1 = c->prop->pos.y / s;
            putAt(c, g->x1, g->y1, g->z1, g->y1 - 22.0f);
            printf(P2 ": guard %d landed at %.1f %.1f %.1f room %d (from y %.1f, %d ticks)\n", i + 1, g->x1, g->y1, g->z1,
                   c->prop->stan ? (s32)c->prop->stan->room : -1, g->y0, g->fallT);
        }
    }
}

/* ------------------------------------------------------------------ reset / arm / every tick */
/* GM-28 #1 test: Alec fires continuously - the longest gap between his rounds while he has a live guard / jumper to
 * fight (the P2 standing shots, the P3 fight, the P3 fight-on in the bomb wait); the window opens with the target */
static s32 s_engRestarts, s_engNow, s_engLast = -1, s_engMaxGap, s_engTicks, s_engRounds, s_engFlag, s_engMaxAt;
void facend_alec_engaged(void) { s_engFlag = 1; }
void facend_alec_round_seen(ChrRecord *self)
{
    ChrRecord *a = alecC();
    if (!a || self != a || s_engLast < 0) return;
    s_engRounds++; s_engLast = s_engNow;
}
/* chraction.c, the gun-hand line test of a round: the finale's Alec kneels at the railing / cover, his muzzle past the
 * line - the stock test dropped his rounds for seconds (GM-28 #1: no round for 2.5 - 4.5 s with a live target).
 * The round starts from his own tile then (the flight to the target is the stock one). */
static s32 s_engLineFix;
s32 portArkFinAlecGunLine(ChrRecord *self, s32 ok)
{
    ChrRecord *a;
    if (ok || !self) return ok;
    a = alecC();
    if (!a || self != a) {
        extern s32 facend_p4_scripted_shooter(ChrRecord *c);
        if (facend_p4_scripted_shooter(self)) { if (s_engLineFix++ < 8) printf("ark: facend: p2: GM-28 #8/#10: chr 0x%x's gun line blocked (the railing) - his scripted round leaves from his tile\n", (u32)(u16)self->chrnum); return 1; }
        return ok;
    }
    if (s_engLineFix++ < 4) printf("ark: facend: p2: GM-28 #1: Alec's gun line blocked (phase %s) - the round leaves from his tile\n", facend_phase_name(facend_phase()));
    return 1;
}
void facend_alec_fire_track(s32 dt)
{
    s_engNow += dt;
    if (s_engFlag) {
        s_engTicks += dt;
        if (s_engLast < 0) s_engLast = s_engNow;
        else {
            s32 gap = s_engNow - s_engLast;
            ChrRecord *a = alecC();
            if (a && gap >= 80 && gap - dt < 80 && a->actiontype == ACT_ATTACK && !(a->act_attack.attacktype & TARGET_AIM_ONLY)) {
                /* GM-28 #1 (Rudi): Alec keeps shooting - a stock attack that went quiet (aimed, no round for 80 ticks) restarts */
                s32 ty = a->act_attack.attacktype, id = a->act_attack.entityid;
                chrStopFiring(a); actor_aim_at_actor(a, ty, id);
                s_engRestarts++;
            }
            if (a && gap > 110 && gap - dt <= 110)
                printf("ark: facend: p2: GM-28 #1 diag: Alec %d ticks without a round (phase %s, act %d, attack 0x%x on 0x%x, gun %d, sleep %d)\n", gap, facend_phase_name(facend_phase()),
                       a->actiontype, a->actiontype == ACT_ATTACK ? (u32)a->act_attack.attacktype : 0u, a->actiontype == ACT_ATTACK ? (u32)(u16)a->act_attack.entityid : 0u, facend_gun_held(a), (s32)a->sleep);
        }
        if (s_engLast >= 0 && s_engNow - s_engLast > s_engMaxGap) {
            ChrRecord *a = alecC();
            s_engMaxGap = s_engNow - s_engLast; s_engMaxAt = (s32)facend_phase();
            if (s_engMaxGap > 150 && (s_engMaxGap % 30) == 0 && a)
                printf("ark: facend: p2: GM-28 #1 diag: Alec %d ticks without a round (phase %s, act %d, attack 0x%x on 0x%x, gun %d)\n", s_engMaxGap, facend_phase_name(facend_phase()),
                       a->actiontype, a->actiontype == ACT_ATTACK ? (u32)a->act_attack.attacktype : 0u, a->actiontype == ACT_ATTACK ? (u32)(u16)a->act_attack.entityid : 0u, facend_gun_held(a));
        }
    } else s_engLast = -1;
    s_engFlag = 0;
}
void facend_alec_fire_info(s32 *ticks, s32 *rounds, s32 *maxGap, s32 *maxAt)
{
    if (ticks) *ticks = s_engTicks; if (rounds) *rounds = s_engRounds; if (maxGap) *maxGap = s_engMaxGap; if (maxAt) *maxAt = s_engMaxAt;
}
void facend_p2_reset(void) { s_engLineFix = 0; s_engLast = -1; s_engRestarts = 0; s_engMaxGap = s_engTicks = s_engRounds = s_engFlag = s_engMaxAt = 0; memset(&P, 0, sizeof P); P.fireIdx = -1; P.killOrder[0] = P.killOrder[1] = -1; facend_dec_reset("package 2 reset"); }
void facend_p2_arm(void)
{
    facend_p2_reset();
    portArkFacendP2Own(1);   /* the legacy seal / gallery / alarm hold stand down: package 2 owns them */
    doorFrame();
    bindGuards();
    P.armed = 1;
    printf(P2 ": armed (trigger circle stock %.0f / %.0f -> auth %.1f / %.1f, cover %.0f / %.0f)\n", FACEND_P2_TRIG_STOCK_X, FACEND_P2_TRIG_STOCK_Z,
           AUTHX(FACEND_P2_TRIG_STOCK_X), AUTHZ(FACEND_P2_TRIG_STOCK_Z), P2_COVER_X, P2_COVER_Z);
}
/* GM-25: Alec's motion watch - heading snaps (> FACEND_P2_SNAP rad in one tick), kneels and action changes in the
 * decoder beat (plug -> foot of flight 2) and in the gallery fight (ambush -> KF7 in hand) */
static void motionWatch(s32 dt)
{
    ChrRecord *a = alecC();
    FacendPhase ph = facend_phase();
    s32 dec = ph == FACEND_PHASE_SEAL_AND_SPRINT && P.placed && P.stage <= PS_MID;
    s32 gal = ph == FACEND_PHASE_BALCONY_AMBUSH && ((P.stage >= PS_RUN && P.stage <= PS_PICKUP) || P.stage == PS_RUNFIRE) && !P.pickup;
    f32 y, e;
    if (!a || !a->model || dt <= 0) { P.monHave = P.decHave = 0; return; }
    y = getsubroty(a->model);
    if (dec) {
        if (P.decHave) {
            f32 d = y - P.decYaw; while (d > 3.14159265f) d -= 6.2831853f; while (d < -3.14159265f) d += 6.2831853f; e = fabsf(d) / (f32)dt;
            if (e > FACEND_P2_SNAP && a->actiontype != ACT_ANIM && a->actiontype != ACT_DIE && a->actiontype != ACT_DEAD) {
                /* GM-25: a one-tick turn (the stock run's path corner, a stock stand turning him to someone close by -
                 * findec's photo puts Bond beside him) - the body eases round instead */
                f32 st = FACEND_P2_PRETURN_STEP * (f32)dt;
                y = P.decYaw + (d > 0.0f ? st : -st); while (y > 6.2831853f) y -= 6.2831853f; while (y < 0.0f) y += 6.2831853f;
                setsubroty(a->model, y); P.decYawEased++; e = st / (f32)dt;
                if (P.decYawEased < 6) printf(P2 ": GM-25 motion: a one-tick turn eased (%.2f rad, stage %s, act %d)\n", fabsf(d), kStage[P.stage], a->actiontype);
            }
            if (e > P.decYawMax) P.decYawMax = e;
            if (e > FACEND_P2_SNAP) { P.decYawSnaps++; printf(P2 ": GM-25 motion: heading snap %.2f rad/tick at sprint t %d, stage %s, act %d\n", e, P.sprintTicks, kStage[P.stage], a->actiontype); }
            if ((s32)a->actiontype != P.decLastAct) P.decActChg++;
        }
        P.decHave = 1; P.decYaw = y; P.decLastAct = a->actiontype; P.decMonOn = 1;
    } else P.decHave = 0;
    if (gal) {
        if (P.monHave) {
            e = y - P.monYaw; while (e > 3.14159265f) e -= 6.2831853f; while (e < -3.14159265f) e += 6.2831853f; e = fabsf(e) / (f32)dt;
            if (a->actiontype != ACT_GOPOS && a->actiontype != ACT_RUNPOS) {   /* the run's own turn is the stock path turn */
                if (e > FACEND_P2_SNAP && a->actiontype != ACT_ANIM && a->actiontype != ACT_DIE && a->actiontype != ACT_DEAD) {
                    /* GM-28 #16: a one-tick turn between two run orders (run and gun) / a stock stand turning him - eased as in the decoder beat */
                    f32 d = y - P.monYaw, st = FACEND_P2_PRETURN_STEP * (f32)dt;
                    while (d > 3.14159265f) d -= 6.2831853f; while (d < -3.14159265f) d += 6.2831853f;
                    y = P.monYaw + (d > 0.0f ? st : -st); while (y > 6.2831853f) y -= 6.2831853f; while (y < 0.0f) y += 6.2831853f;
                    setsubroty(a->model, y); e = st / (f32)dt;
                    if (P.monYawEased++ < 6) printf(P2 ": GM-28 motion: a one-tick turn in the gallery fight eased (%.2f rad, stage %s, act %d)\n", fabsf(d), kStage[P.stage], a->actiontype);
                }
                if (e > P.monYawMax) P.monYawMax = e;
                if (e > FACEND_P2_SNAP) P.monYawSnaps++;
            }
            if ((s32)a->actiontype != P.monLastAct) { P.monActChg++; if (a->actiontype == ACT_GOPOS || a->actiontype == ACT_RUNPOS) P.monRuns++; }
        }
        /* GM-25 (t916u): no kneel anywhere in the gallery fight - a stock attack he picks up on his own (after a kill,
         * on the way to the KF7) takes the standing variant at once (6 kneel ticks seen in finp4) */
        if (a->actiontype == ACT_ATTACK && a->act_attack.unk54 == 0) { a->act_attack.unk54 = 1; if (!P.monKneelFix++) printf(P2 ": GM-25: a kneeling attack in the gallery fight -> standing\n"); }
        /* the crouch over the KF7 (PS_PICKUP) is the one wanted kneel - not a kneeling shot */
        if ((a->actiontype == ACT_KNEEL && P.stage != PS_PICKUP) || (a->actiontype == ACT_ATTACK && a->act_attack.unk54 == 0)) P.monKneel += dt;
        P.monHave = 1; P.monYaw = y; P.monLastAct = a->actiontype; P.monOn = 1;
    } else P.monHave = 0;
}
void facend_p2_tick_any(s32 dt)
{
    s32 i;
    FacendPhase ph = facend_phase();
    if (!P.armed) return;
    motionWatch(dt);
    for (i = 0; i < 2; i++) {
        P2Guard *g = &P.g[i];
        ChrRecord *c = gC(i);
        if (!g->bound) continue;
        if (c && !g->dead && gDying(c)) {
            g->dead = 1; g->killer = g->lastBy ? g->lastBy : 2;
            if (P.killN < 2) P.killOrder[P.killN] = i;
            P.killN++; P.killT[i] = P.ambushT; if (P.killN == 2) P.kill2GT = g_GlobalTimer;
            printf(P2 ": room-65 guard %d (chr 0x%x) down (killer %s, Alec hits %d, phase %s)\n", i + 1, (u32)(u16)g->num,
                   g->killer == 1 ? "Alec" : g->killer == 2 ? "Bond" : "other", g->hits, facend_phase_name(ph));
            if (g->arrived) startFall(i);
        }
        if (!c && !g->dead) { g->dead = 1; g->killer = g->lastBy ? g->lastBy : 3; printf(P2 ": room-65 guard %d gone (slot reused / removed)\n", i + 1); }
        if (g->fall == 1) g->fallT += dt;
        if (c && !g->dead && g->boosted) unboost(i, 1);
        if (c && !g->dead && !gDying(c)) {   /* GM-21: who he aims at, every tick; a Bond target is taken off him at once */
            s32 atBond = 0, atAlec = 0;
            if (c->actiontype == ACT_ATTACK) {
                if (c->act_attack.attacktype & TARGET_BOND) atBond = 1;
                else if ((c->act_attack.attacktype & TARGET_CHR) && (s32)(u16)c->act_attack.entityid == P2_ALEC_CHR) atAlec = 1;
            } else if (c->actiontype == ACT_ATTACKWALK || c->actiontype == ACT_ATTACKROLL) atBond = 1;   /* the stock walk / roll attacks only go at Bond */
            if (atAlec) g->aimAlec += dt;
            if (atBond) {
                ChrRecord *al = alecC();
                if (!g->aimBond) printf(P2 ": WARNING: room-65 guard %d (chr 0x%x) turned on Bond (act %d, phase %s) - back onto Alec\n", i + 1, (u32)(u16)g->num, c->actiontype, facend_phase_name(ph));
                g->aimBond += dt; g->retarget++;
                chrStopFiring(c);
                if (ph >= FACEND_PHASE_BALCONY_AMBUSH && g->arrived && facend_chr_live(al)) { setAi(c, kP2Fight); actor_kneel_aim_at_actor(c, TARGET_CHR, (s32)al->chrnum); }
                else standStill(c);
            }
        }
        if (g->blind && c && !g->dead && ph < FACEND_PHASE_BALCONY_AMBUSH) {   /* the nearsighted watch */
            f32 gx, gy, gz, bx, by, bz, d;
            authOf(c, &gx, &gy, &gz); bondAuthP(&bx, &by, &bz);
            d = sqrtf((gx - bx) * (gx - bx) + (gy - by) * (gy - by) + (gz - bz) * (gz - bz));
            if (c->chrflags & CHRFLAG_WAS_HIT) wake(i, "shot at");
            else if (bondRoom() == FACEND_ROOM(65)) wake(i, "Bond in room 65");
            else if (d < P2_SIGHT) wake(i, "Bond right next to him");
            else if (c->actiontype != ACT_STAND && c->actiontype != ACT_ANIM && c->actiontype != ACT_DIE && c->actiontype != ACT_DEAD) standStill(c);
        }
    }
}

/* ------------------------------------------------------------------ WAIT_DECODER tail: in through the decoder door */
/* GM-17 (t886u): gunfire.c, the moment Bond applies a gadget to an object (the stock ACTIVATED bit ai_48 waits for).
 * The decoder on the decoder door sits in the room-61 plate at once - while ai_48's 3 s unlock still runs - not
 * only when the door starts to open. Bond on the bottling side (the What-If) gets none: Alec carries his own. */
void portArkFinDecoderApplied(ObjectRecord *obj, s32 item)
{
    if (item != ITEM_DOORDECODER || !P.armed || P.doorSeen || !obj) return;
    if (facend_phase() > FACEND_PHASE_WAIT_DECODER || !portArkFacendIsDecoderDoor(obj)) return;
    doorFrame();
    if (P.frameOk && bondInside()) { printf(P2 ": decoder applied from the bottling side - no room-61 plate decoder\n"); return; }
    if (facend_dec_state() == FACEND_DEC_SLOT61) return;
    if (facend_dec_plug_outside("Bond applied the decoder: in the room-61 plate while the door unlocks")) {
        P.decApplied = 1; P.decAppliedT = g_GlobalTimer;
        printf(P2 ": decoder applied to the door at t %d (door %.2f open) - seated in the room-61 plate at once\n", g_GlobalTimer, portArkFacendDoorOpenPos());
    }
}
/* GM-28 #11 (normal play): Bond lands next to the decoder door with the decoder. Before Alec waits there (the vent,
 * the lab, his run back) the decoder does not open it: "Wait for Alec." - and the vent opens now if it is still shut. */
s32 portArkFinDecoderAllowed(ObjectRecord *obj, s32 item)
{
    static s32 lastT = -1000;
    FacendPhase ph = facend_phase();
    if (item != ITEM_DOORDECODER || !P.armed || !obj || ph == FACEND_PHASE_IDLE || ph >= FACEND_PHASE_WAIT_DECODER) return 1;
    if (!portArkFacendIsDecoderDoor(obj)) return 1;
    P.decRefused++;
    if (g_GlobalTimer - lastT > 60 || g_GlobalTimer < lastT) { { extern void hudmsgBottomShow(char *text); hudmsgBottomShow((char *)"Wait for Alec."); } lastT = g_GlobalTimer; }
    printf(P2 ": decoder on the decoder door refused in %s - Alec is not at the door yet (%d)\n", facend_phase_name(ph), P.decRefused);
    facend_hatch_trigger_now("Bond tried the decoder on the door (normal play)");
    return 0;
}
/* GM-25 (chraction.c door-on-path hook): while Alec waits at the decoder door for Bond's decoder, a character
 * pathing past it does not swing it open - only the decoder (or package 2's door handling, P.doorSeen) opens it.
 * Seen 1 in ~40 finp2 legs: Alec's run back to his wait spot after Bond walked off brushed the door open. */
s32 facend_p2_chr_door_blocked(PropRecord *who, DoorRecord *door)
{
    extern s32 portArkFacendIsDecoderDoor(ObjectRecord *o);
    static s32 said;
    if (!door || !who || who == (g_CurrentPlayer ? g_CurrentPlayer->prop : NULL)) return 0;
    if (P.doorSeen || facend_phase() == FACEND_PHASE_IDLE || facend_phase() > FACEND_PHASE_WAIT_DECODER) return 0;   /* GM-28: from the arm on */
    if (door->openstate == DOORSTATE_OPENING || door->openPosition > 0.05f) return 0;
    if (!portArkFacendIsDecoderDoor((ObjectRecord *)door)) return 0;
    P.chrDoorBlocked++;
    if (said++ < 4) printf(P2 ": a character on its path did not open the decoder door (Bond's decoder opens it)\n");
    return 1;
}
s32 facend_p2_wait_tick(ChrRecord *a, s32 dt)
{
    if (!P.armed || !a) return 0;
    doorFrame();
    if (!P.doorSeen) {
        if (portArkFacendDoorOpenPos() > 0.05f) printf(P2 ": the decoder door is opening - Alec goes in, the door stays open until both are inside\n");
        else if (P.frameOk && bondInside()) { P.doorAssist = 1; printf(P2 ": What-If: Bond is already inside with the door shut - Alec opens it from his side\n"); }
        else return 0;
        P.doorSeen = 1;
        setAi(a, (const u8 *)kP2Sleep);
        a->chrflags |= CHRFLAG_INVINCIBLE | CHRFLAG_CAN_SHOOT_CHRS;
        standStill(a);
        /* t867u: Bond's decoder sits visibly in the room-61 reader plate; Alec pulls it out on his way in. The What-If
         * (Bond already inside, Alec opens it from his side) has no plate decoder: Alec carries his own in. */
        if (!P.doorAssist && (facend_dec_state() == FACEND_DEC_SLOT61 || facend_dec_plug_outside("the decoder door opens (no apply seen)"))) {
            f32 gx, gz; facend_dec_spot(0, &gx, &gz, NULL, NULL);
            P.decGrab = 1; P.decT = 0;
            runTo(a, gx, gz, SPEED_RUN);
        } else {
            P.decGrab = 3;
            facend_dec_alec_take(a, P.doorAssist ? "What-If: Alec opens it from his side" : "no plate decoder");
            runTo(a, P2_IN_X, P2_IN_Z, SPEED_RUN);
        }
        stage(PS_ENTER, "decoder door open");
    }
    portArkFacendP2KeepOpen();
    P.stT += dt; P.waitTicks += dt;
    P.bondIn = bondInside(); P.alecIn = chrInside(a);
    switch (P.stage) {
    case PS_ENTER:
        if (P.decGrab == 1 || P.decGrab == 2) {   /* t867u: to the room-61 plate, pull the decoder out, then in */
            f32 gx, gz, fx, fz;
            facend_dec_spot(0, &gx, &gz, &fx, &fz);
            P.decT += dt;
            if (P.decGrab == 1) {
                if (distTo(a, gx, gz) < 6.0f || P.decT > 4 * TPS) {
                    if (P.decT > 4 * TPS) { P.sprintAssist++; printf(P2 ": Alec slow to the room-61 plate (%.1f off) - takes the decoder from here\n", distTo(a, gx, gz)); }
                    standStill(a); faceXZ(a, fx, fz); P.decGrab = 2; P.decT = 0;
                    printf(P2 ": Alec at the room-61 plate, reaching for the decoder\n");
                } else if (a->actiontype != ACT_GOPOS && (P.repath += dt) > 30) { P.repath = 0; runTo(a, gx, gz, SPEED_RUN); }
                break;
            }
            faceXZ(a, fx, fz);
            if (P.decT >= 30) {
                facend_dec_note_ticks(P.decT, -1);
                facend_dec_alec_take(a, "pulled out of the room-61 plate");
                P.decGrab = 3;
                runTo(a, P2_IN_X, P2_IN_Z, SPEED_RUN);
                stage(PS_ENTER, "decoder in his hand: in through the door");
            }
            break;
        }
        if (distTo(a, P2_IN_X, P2_IN_Z) < 8.0f) { standStill(a); stage(PS_IN_WAIT, "inside, top of the stairs"); break; }
        if (a->actiontype != ACT_GOPOS && (P.repath += dt) > 45) { P.repath = 0; runTo(a, P2_IN_X, P2_IN_Z, SPEED_RUN); }
        if (P.stT > 8 * TPS) {   /* assist through the door frame, never straight through the wall: front -> inside -> top of the stairs */
            f32 ax, ay, az, sd, lat, tx, tz;
            authOf(a, &ax, &ay, &az);
            sd = sideOf(ax, az); lat = (ax - P.dcx) * -P.dnz + (az - P.dcz) * P.dnx;
            if (sd < 12.0f && fabsf(lat) > 5.0f) { tx = P.dcx - P.dnx * 14.0f; tz = P.dcz - P.dnz * 14.0f; }   /* line up in front */
            else if (sd < 12.0f) { tx = P.dcx + P.dnx * 18.0f; tz = P.dcz + P.dnz * 18.0f; }                    /* through the frame */
            else { tx = P2_IN_X; tz = P2_IN_Z; }
            P.sprintAssist++;
            if (P.stT % 60 < dt) printf(P2 ": Alec slow through the door (%.1f off, side %.1f lat %.1f) - assist step\n", distTo(a, P2_IN_X, P2_IN_Z), sd, lat);
            if (!glideStep(a, tx, tz, 2.0f) && P.stT % 60 < dt) printf(P2 ": assist step refused at %.1f %.1f\n", ax, az);
        }
        break;
    case PS_IN_WAIT: {
        f32 bx, by, bz;
        if (a->actiontype != ACT_STAND && a->actiontype != ACT_ANIM) standStill(a);
        bondAuthP(&bx, &by, &bz);
        if (P.bondIn) faceXZ(a, bx, bz); else faceXZ(a, P.dcx, P.dcz);
        if (distTo(a, P2_IN_X, P2_IN_Z) > 12.0f) { runTo(a, P2_IN_X, P2_IN_Z, SPEED_WALK); stage(PS_ENTER, "pushed off the stairs"); }
        break; }
    default: break;
    }
    if (!P.bondIn && P.stage == PS_IN_WAIT) {   /* What-If: Bond opened it and stays in room 61 */
        s32 due = P.calls ? 15 * TPS : 6 * TPS;   /* counted from the door opening, not from Alec's arrival */
        if (P.waitTicks - P.lastCall >= due) { P.calls++; P.lastCall = P.waitTicks; line(P.calls == 1 ? FACEND_LINE_GET_IN : FACEND_LINE_COME_ON, "Bond still outside"); }
    }
    if (P.waitTicks % 120 < dt) printf(P2 ": door wait t %d: bond in %d (room %d), alec in %d stage %s, door %.2f\n", P.waitTicks, P.bondIn, bondRoom(), P.alecIn, kStage[P.stage], portArkFacendDoorOpenPos());
    if (P.bondIn && P.alecIn && P.stage == PS_IN_WAIT) facend_set_phase(FACEND_PHASE_SEAL_AND_SPRINT, "Bond and Alec both inside the bottling room");
    return 1;
}

/* ------------------------------------------------------------------ SEAL_AND_SPRINT */
static s32 leg(ChrRecord *a, f32 x, f32 z, f32 arrive, s32 limit, s32 dt)
{
    if (distTo(a, x, z) < arrive) return 1;
    if (a->actiontype != ACT_GOPOS && a->actiontype != ACT_RUNPOS && (P.repath += dt) > 30) { P.repath = 0; runTo(a, x, z, SPEED_SPRINT); }
    if (P.stT > limit) {
        if (!P.legT++) { P.sprintAssist++; printf(P2 ": Alec stalled on the %s leg (%.1f off, act %d) - assist steps\n", kStage[P.stage], distTo(a, x, z), a->actiontype); }
        glideStep(a, x, z, 2.5f);
    }
    return 0;
}
/* GM-17: where Alec stands for the right-side (room-68) plate. Straight in front of it (FACEND_DEC_REACH out) is
 * past the catwalk edge (the plate sits on the wall beside the door, the catwalk only spans the doorway): the spot
 * slides along the wall toward the doorway until it has catwalk floor under it (within 8 auth of the floor at the
 * top of the stairs), then 2 auth further in so his collision radius stays on it. */
static void insideSpot(void)
{
    f32 gx, gz, fx, fz, fy = 0.0f, cy = 0.0f, ux, l, k, s = sc();
    if (P.spotOk) return;
    facend_dec_spot(1, &gx, &gz, &fx, &fz);
    P.spotX = gx; P.spotZ = gz; P.spotShift = 0.0f;
    if (!tileAt(P2_IN_X, P2_BALC_FLOOR, P2_IN_Z, &cy)) { P.spotOk = 1; printf(P2 ": room-68 plate spot: no catwalk probe, straight in front\n"); return; }
    ux = P.dcx - fx; l = fabsf(ux); if (l > 0.01f) ux /= l; else ux = 1.0f;   /* along the wall toward the doorway */
    {   f32 best = 1e9f, nz = (gz - fz) > 0.0f ? 1.0f : -1.0f, e;   /* nz: away from the wall, into the room */
        for (e = 0.0f; e <= 8.0f; e += 2.0f)
            for (k = 0.0f; k <= 24.0f; k += 1.0f) {
                f32 x = gx + ux * k, z = gz + nz * e;
                StandTile *t = tileAt(x, P2_BALC_FLOOR, z, &fy);
                if (t && fabsf(fy / s - cy / s) < 8.0f && k + e < best) {
                    best = k + e;
                    P.spotX = gx + ux * (k > 0.0f ? k + 2.0f : 0.0f);
                    P.spotZ = gz + nz * (e > 0.0f ? e + 2.0f : 0.0f);
                    P.spotShift = (k > 0.0f ? k + 2.0f : 0.0f) + (e > 0.0f ? e + 2.0f : 0.0f);
                }
            }
    }
    P.spotOk = 1;
    printf(P2 ": room-68 plate spot %.1f %.1f (plate %.1f %.1f, shifted %.1f off straight-in-front for catwalk floor)\n", P.spotX, P.spotZ, fx, fz, P.spotShift);
}
void facend_p2_enter_seal(void)
{
    ChrRecord *a = alecC();
    f32 gx, gz;
    /* t867u: the door only closes here; it locks (the seal) the moment Alec plugs the decoder into the room-68 plate */
    portArkFacendP2CloseDoor("package 2: Bond and Alec inside");
    if (!a) { portArkFacendP2Seal("package 2: no alec"); stage(PS_TRIG, "no alec"); return; }
    if (facend_dec_state() != FACEND_DEC_HAND) facend_dec_alec_take(a, "inside without the decoder in hand");
    insideSpot(); gx = P.spotX; gz = P.spotZ; (void)gx; (void)gz;
    P.toLeg = 0;
    P.settle = 0; P.talk = 0; P.talkT = 0; P.talkN = 0; P.doorShutT = 0; P.fateTick = P.plugTick = 0;
    if (!straightTo(a, P.spotX, P.spotZ)) runTo(a, P.spotX, P.spotZ, SPEED_WALK);
    stage(PS_TO_PLACE, "the door closes behind them: to the right-side (room-68) plate");
}
void facend_p2_tick_seal(s32 dt)
{
    ChrRecord *a = alecC();
    f32 tx = AUTHX(FACEND_P2_TRIG_STOCK_X), tz = AUTHZ(FACEND_P2_TRIG_STOCK_Z);
    P.stT += dt;
    if (P.placed) { P.sprintTicks += dt; P.plugAge += dt; }
    if (P.placed && !P.earlyOut && P.stage >= PS_MID && P.stage <= PS_TRIG) guardsOutEarly();   /* GM-28 #16 */
    if (P.earlyOut) tickGuards(dt);
    if (!P.sealed && portArkFacendDoorLocked()) { P.sealed = 1; printf(P2 ": decoder door shut and locked (%d ticks into the seal)\n", facend_phase_ticks()); }
    if (!a) { P.trigger = 1; P.trigForced = 1; facend_set_phase(FACEND_PHASE_BALCONY_AMBUSH, "alec lost: ambush anyway"); return; }
    switch (P.stage) {
    case PS_TO_PLACE: {   /* GM-17: right in front of the right-side plate, facing it, before anyone talks */
        f32 gx, gz, fx, fz, d;
        facend_dec_spot(1, NULL, NULL, &fx, &fz); insideSpot(); gx = P.spotX; gz = P.spotZ;
        portArkFacendP2HoldShut();
        d = distTo(a, gx, gz);
        if (P.stT % 60 < dt) { f32 ax, ay, az; authOf(a, &ax, &ay, &az); printf(P2 ": to the room-68 plate t %d leg %d: %.2f off at %.1f %.1f %.1f, act %d\n", P.stT, P.toLeg, d, ax, ay, az, a->actiontype); }
        if ((d > 3.0f || a->actiontype == ACT_RUNPOS) && P.stT <= 4 * TPS) {   /* straight strides across the catwalk, re-aimed if he stops short */
            if (a->actiontype != ACT_RUNPOS && a->actiontype != ACT_GOPOS && (P.repath += dt) > 20) { P.repath = 0; P.toLeg++; if (!straightTo(a, gx, gz)) runTo(a, gx, gz, SPEED_WALK); }
            break;
        }
        /* the last steps: a slow glide onto the spot (walk speed and below), never a jump */
        if (d > FACEND_P2_SPOT_TOL) {
            if (!P.settle) { standStill(a); printf(P2 ": Alec %.2f from the room-68 plate spot%s - settles onto it\n", d, P.stT > 4 * TPS ? " (walk timeout)" : ""); }
            P.settle++; P.sprintAssist += (d > 3.0f);
            catGlide(a, gx, gz, d > 3.0f ? 1.0f : 0.4f);
            if (P.settle < 6 * TPS) break;
            printf(P2 ": Alec could not settle on the plate spot (%.2f off) - placed\n", distTo(a, gx, gz));
            placeChr(a, gx, P2_BALC_FLOOR, gz);
        }
        standStill(a); faceXZ(a, fx, fz);
        stage(PS_PLACE, "at the right-side (room-68) plate, the decoder in his hand");
        break; }
    case PS_PLACE: {   /* GM-17: the talk, then he plugs it in on "Fate." */
        f32 gx, gz, fx, fz;
        facend_dec_spot(1, NULL, NULL, &fx, &fz); gx = P.spotX; gz = P.spotZ;
        if (a->actiontype != ACT_STAND && a->actiontype != ACT_ANIM) standStill(a);
        if (distTo(a, gx, gz) > FACEND_P2_SPOT_TOL) catGlide(a, gx, gz, 0.5f);   /* bumped: back onto the spot */
        if (!P.placed) faceXZ(a, fx, fz);
        else if (P.sprintTicks < FACEND_P2_TALK_RUN_T - FACEND_P2_PRETURN_T) turnTo(a, fx, fz, FACEND_P2_PRETURN_STEP * (f32)dt);   /* GM-25: after the plug (his hand-off clip may have turned him) eased back, no snap; not during the turn to the stairs */
        if (!P.placed) {
            s32 shut = portArkFacendP2HoldShut();
            if (!P.talk) {
                P.doorShutT += dt;
                if (!shut && P.doorShutT < 150) break;   /* the door finishes closing first (2.5 s at most) */
                P.talk = 1; P.talkT = 0;
                {   f32 ax, ay, az, h, want, e;
                    authOf(a, &ax, &ay, &az);
                    P.spotErr = distTo(a, gx, gz);
                    h = a->model ? getsubroty(a->model) : 0.0f; want = atan2f(fx - ax, fz - az);
                    e = h - want; while (e > 3.14159265f) e -= 6.2831853f; while (e < -3.14159265f) e += 6.2831853f;
                    P.faceErr = fabsf(e) * 57.29578f;
                    printf(P2 ": talk starts: door %s (%d ticks), Alec %.2f from the plate spot, %.1f deg off the plate, decoder %s, bond in %d\n",
                           shut ? "shut" : "not fully shut", P.doorShutT, P.spotErr, P.faceErr, facend_dec_state_name(facend_dec_state()), bondInside()); }
                talkLine(0, "the door is shut, Alec at the plate");
            } else P.talkT += dt;
            if (P.talkN == 1 && P.talkT >= FACEND_P2_TALK_LUCK_T) talkLine(1, "Alec, to the plate");
            if (P.talkN == 2 && P.talkT >= FACEND_P2_TALK_HALF_T) talkLine(2, "Bond");
            if (P.talkT >= FACEND_P2_TALK_REACH_T && !P.plugT) { P.plugT = 1; printf(P2 ": Alec plugs the door decoder into the right-side reader plate (bottling-room side)\n"); }
            if (P.talkN == 3 && P.talkT >= FACEND_P2_TALK_FATE_T) {   /* decoder in -> "Fate." + lock + alarm + beat, same tick */
                facend_dec_note_ticks(-1, P.talkT - FACEND_P2_TALK_REACH_T);
                facend_dec_alec_plug(a, "the right-side (room-68) plate, on \"Fate.\"");
                P.placed = 1; P.sprintTicks = 0; P.plugAge = 0;
                talkLine(3, "plugged in");
                P.plugTick = P.fateTick = g_GlobalTimer;
                portArkFacendP2Seal("package 2: Alec plugged the decoder in");
                if (!P.sealed && portArkFacendDoorLocked()) { P.sealed = 1; printf(P2 ": decoder door shut and locked (%d ticks into the seal)\n", facend_phase_ticks()); }
                if (!P.alarm) { P.alarm = 1; portArkFacendP2Alarm("decoder plugged in: bottling room sealed (package 2)"); }
                if (!P.prestaged) P.prestaged = portArkFacendP3Prestage("package 2: the alarm - Ourumov's squad moves on the glass room");   /* GM-18 (5.7) */
            }
            break;
        }
        if (P.sprintTicks >= FACEND_P2_TALK_RUN_T - FACEND_P2_PRETURN_T && P.sprintTicks < FACEND_P2_TALK_RUN_T) {
            /* GM-25 (t915u): he turns from the plate toward the stairs first (smooth, standing) - the run then starts
             * facing its way; a run order with the plate at his back flipped his heading in one tick */
            if (a->actiontype != ACT_STAND) {   /* the stand order keeps his heading (a stock stand may snap it) */
                f32 h0 = a->model ? getsubroty(a->model) : 0.0f;
                chrStopFiring(a); standStill(a);
                if (a->model) setsubroty(a->model, h0);
                printf(P2 ": GM-25: pre-turn: Alec was in action %d - back to stand, heading kept\n", a->actiontype);
            }
            turnTo(a, P2_IN_X, P2_IN_Z, FACEND_P2_PRETURN_STEP * (f32)dt);
        }
        if (P.sprintTicks >= FACEND_P2_TALK_RUN_T) {
            /* GM-25 (Rudi t915u): straight off the plate across the catwalk to the top of the stairs (ACT_RUNPOS) - the
             * waypoint route from the plate spot (GOPOS) held him on the spot ~3 s, twitching, before he ran */
            f32 ax, ay, az;
            authOf(a, &ax, &ay, &az);
            P.runX0 = ax; P.runZ0 = az; P.runOrderT = P.sprintTicks; P.runStall = -1; P.landTop = 0;
            {   /* the run starts only facing its way (PS_LAND finishes the turn otherwise) */
                f32 e = atan2f(P2_IN_X - ax, P2_IN_Z - az) - (a->model ? getsubroty(a->model) : 0.0f);
                while (e > 3.14159265f) e -= 6.2831853f; while (e < -3.14159265f) e += 6.2831853f;
                P.offLeg = 0; P.runReissue = 0;
                if (fabsf(e) < 0.5f) { P.runReissue = 1; if (!straightRun(a, P2_OFF_X, P2_OFF_Z, 3.0f)) runTo(a, P2_OFF_X, P2_OFF_Z, SPEED_SPRINT); }
            }
            stage(PS_LAND, P.sealed ? "decoder in, sealed: sprint (straight off the plate)" : "decoder in (door not reported locked yet): sprint (straight off the plate)");
        }
        break; }
    case PS_LAND:
        if (P.stT < 70 && getenv("GE_P2DBG")) { f32 ax, ay, az; ChrRecord *bp = NULL; f32 bx = 0, bz = 0; authOf(a, &ax, &ay, &az);
            if (g_CurrentPlayer && g_CurrentPlayer->prop) { bx = g_CurrentPlayer->prop->pos.x / sc(); bz = g_CurrentPlayer->prop->pos.z / sc(); } (void)bp;
            printf(P2 ": dbg sprint t %d: alec %.1f %.1f act %d yaw %.2f anim %p frame %.1f, bond %.1f %.1f (%.1f off)\n", P.stT, ax, az, a->actiontype, a->model ? getsubroty(a->model) : 0.0f,
                   a->model ? (void *)a->model->anim : NULL, a->model ? a->model->animframe1 : 0.0f, bx, bz, sqrtf((bx - ax) * (bx - ax) + (bz - az) * (bz - az))); }
        if (P.runStall < 0) {   /* GM-25 (t915u): ticks from the order until he is really off the plate (4 auth) */
            f32 ax, ay, az; authOf(a, &ax, &ay, &az);
            if ((ax - P.runX0) * (ax - P.runX0) + (az - P.runZ0) * (az - P.runZ0) >= 16.0f) { P.runStall = P.sprintTicks - P.runOrderT; printf(P2 ": Alec is off the plate %d ticks after the sprint order\n", P.runStall); }
            else if ((a->actiontype == ACT_RUNPOS || a->actiontype == ACT_GOPOS) && P.stT > 6) {
                /* running on the spot (the plate frame's collision holds him): the run carries him the first steps -
                 * the run clip plays, he moves at run speed toward the catwalk, his heading eases round (no snap) */
                f32 dx = P2_OFF_X - ax, dz = P2_OFF_Z - az, d = sqrtf(dx * dx + dz * dz), st = FACEND_P2_RUN_SLIDE * (f32)dt;
                if (d > 0.5f) { if (st > d) st = d; placeChr(a, ax + dx / d * st, ay - 22.0f, az + dz / d * st); turnTo(a, P2_OFF_X, P2_OFF_Z, FACEND_P2_PRETURN_STEP * (f32)dt); }
                if (!P.runSlide++) printf(P2 ": Alec runs on the spot off the plate - the run carries him (slide)\n");
            }
            else if (a->actiontype != ACT_RUNPOS && a->actiontype != ACT_GOPOS) {
                /* the plug's hand-off stands him again right after the order: turn smoothly toward the stairs and
                 * re-issue the run at once (no 20-tick repath wait, no glide that snaps his heading) */
                f32 e = atan2f(P2_IN_X - ax, P2_IN_Z - az) - (a->model ? getsubroty(a->model) : 0.0f);
                while (e > 3.14159265f) e -= 6.2831853f; while (e < -3.14159265f) e += 6.2831853f;
                turnTo(a, P2_IN_X, P2_IN_Z, FACEND_P2_PRETURN_STEP * (f32)dt);
                /* the straight line from the exact plate spot clips the plate's frame (the run order falls back to a
                 * stand): first a short straight leg to the catwalk just south of it, then on to the stairs */
                if (fabsf(e) < 0.5f) {
                    P.runReissue++;
                    if (P.runReissue <= 2) { if (!straightRun(a, P2_OFF_X, P2_OFF_Z, 3.0f)) runTo(a, P2_OFF_X, P2_OFF_Z, SPEED_SPRINT); }
                    else runTo(a, P2_OFF_X, P2_OFF_Z, SPEED_SPRINT);
                }
            }
        }
        if (!P.landTop && P.runStall >= 0 && !P.offLeg) { P.offLeg = 1; if (!straightRun(a, P2_IN_X, P2_IN_Z, 9.0f)) runTo(a, P2_IN_X, P2_IN_Z, SPEED_SPRINT); }
        if (!P.landTop) {
            if (distTo(a, P2_IN_X, P2_IN_Z) < 10.0f) { P.landTop = 1; runTo(a, P2_LAND_X, P2_LAND_Z, SPEED_SPRINT); break; }
            if (P.offLeg && a->actiontype != ACT_RUNPOS && a->actiontype != ACT_GOPOS && (P.repath += dt) > 20) { P.repath = 0; if (!straightRun(a, P2_IN_X, P2_IN_Z, 9.0f)) runTo(a, P2_IN_X, P2_IN_Z, SPEED_SPRINT); }
            if (P.stT > 3 * TPS) { if (!P.legT++) { P.sprintAssist++; printf(P2 ": Alec slow off the plate (%.1f off) - assist steps\n", distTo(a, P2_IN_X, P2_IN_Z)); } glideStep(a, P2_IN_X, P2_IN_Z, 2.5f); }
            break;
        }
        if (leg(a, P2_LAND_X, P2_LAND_Z, 10.0f, 5 * TPS, dt)) { runTo(a, P2_MID_X, P2_MID_Z, SPEED_SPRINT); stage(PS_MID, "U-turn on the landing"); }
        break;
    case PS_MID:
        if (leg(a, P2_MID_X, P2_MID_Z, 10.0f, 5 * TPS, dt)) { runTo(a, P2_BOT_X, P2_BOT_Z, SPEED_SPRINT); stage(PS_BOT, "U-turn at the foot of flight 2"); }
        break;
    case PS_BOT:
        if (leg(a, P2_BOT_X, P2_BOT_Z, 10.0f, 5 * TPS, dt)) { runTo(a, tx, tz, SPEED_SPRINT); stage(PS_TRIG, "bottling floor: straight south"); }
        break;
    case PS_TRIG: {
        f32 ax, ay, az; authOf(a, &ax, &ay, &az);
        if (distTo(a, tx, tz) < FACEND_P2_TRIG_RADIUS || (az < tz && ay < P2_HALL_FLOOR + 40.0f)) {
            P.trigger = 1;
            printf(P2 ": Alec at the green circle (%.1f %.1f, circle %.1f %.1f, %.1f off) after %d sprint ticks\n", ax, az, tx, tz, distTo(a, tx, tz), P.sprintTicks);
            facend_set_phase(FACEND_PHASE_BALCONY_AMBUSH, "Alec reached the green circle");
            return;
        }
        leg(a, tx, tz, 0.0f, 8 * TPS, dt);
        break; }
    default: break;
    }
    sprintTalk();
    if (P.stT % 60 < dt && P.stage >= PS_LAND) { f32 ax, ay, az; authOf(a, &ax, &ay, &az); printf(P2 ": sprint t %d: alec %s at %.1f %.1f %.1f room %d act %d\n", P.sprintTicks, kStage[P.stage], ax, ay, az, a->prop->stan ? (s32)a->prop->stan->room : -1, a->actiontype); }
}

/* ------------------------------------------------------------------ BALCONY_AMBUSH */
static DoorRecord *door69(void)
{
    s32 i; f32 best = 1e30f, s = sc();
    if (P.door69) return P.door69;
    for (i = 0; i < 1400; i++) {
        ObjectRecord *o = setupGetPtrToCommandByIndex(i);
        f32 dx, dz, dy;
        if (!o || o->type != PROPDEF_DOOR || !o->prop || o->prop < g_Props || o->prop >= g_Props + MAX_PROPS) continue;
        dy = o->prop->pos.y / s - (P2_BALC_FLOOR + 20.0f);
        if (fabsf(dy) > 50.0f) continue;   /* the runway door 58 sits right below it on the hall floor */
        dx = o->prop->pos.x / s - P2_DOOR69_X; dz = o->prop->pos.z / s - P2_DOOR69_Z;
        if (dx * dx + dz * dz < best) { best = dx * dx + dz * dz; P.door69 = (DoorRecord *)o; }
    }
    if (best > 30.0f * 30.0f) P.door69 = NULL;
    printf(P2 ": prop 69 (room-65 balcony door) %s (%.1f auth from the expected spot)\n", P.door69 ? "found" : "NOT found", sqrtf(best));
    return P.door69;
}
static void holdDoor69(void)
{
    DoorRecord *d = door69();
    if (!d) return;
    if (d->openPosition >= d->maxFrac - 0.01f || d->openPosition >= 0.99f) d->openedTime = (u32)g_GlobalTimer;   /* GM-28 #7: open = maxFrac */
    else if (d->openstate != DOORSTATE_OPENING) doorActivate(d, DOORSTATE_OPENING);
}
/* the room-65 guards each tick once they are out (the ambush, or GM-28 #16's early release during Alec's sprint) */
static void tickGuards(s32 dt)
{
    ChrRecord *a = alecC();
    s32 i;
    if ((P.g[0].out && !P.g[0].arrived && gLive(0)) || (P.g[1].out && !P.g[1].arrived && gLive(1))) holdDoor69();
    for (i = 0; i < 2; i++) {   /* the guards: out, to their spots, then fight (GM-28 #16: out early, they hold until the ambush) */
        P2Guard *g = &P.g[i];
        ChrRecord *c = gC(i);
        f32 sx = i ? P2_G2_X : P2_G1_X, sz = i ? P2_G2_Z : P2_G1_Z;
        if (!g->out || !c || gDying(c)) continue;
        g->outT += dt;
        if (!g->arrived) {
            if (distTo(c, sx, sz) < 8.0f) {
                g->arrived = 1; standStill(c);
                faceXZ(c, a ? a->prop->pos.x / sc() : 1881.0f, a ? a->prop->pos.z / sc() : -960.0f);
                if (facend_phase() < FACEND_PHASE_BALCONY_AMBUSH) {   /* GM-28 #16: out early - on his spot, gun down, until Alec reaches the circle */
                    printf(P2 ": room-65 guard %d on the balcony at %s after %d ticks%s - holds there until the ambush\n", i + 1, i ? "the railing" : "the stairs", g->outT, g->assist ? " (assisted)" : "");
                    continue;
                }
                setAi(c, kP2Fight);
                c->seen_bond_time = g_GlobalTimer;
                printf(P2 ": room-65 guard %d on the balcony at %s after %d ticks%s - fighting\n", i + 1, i ? "the railing" : "the stairs", g->outT, g->assist ? " (assisted)" : "");
            } else {
                if (c->actiontype != ACT_GOPOS && c->actiontype != ACT_RUNPOS && g->outT % 40 < dt) runTo(c, sx, sz, SPEED_RUN);
                if (g->outT > 5 * TPS) { if (!g->assist++) printf(P2 ": room-65 guard %d slow out of room 65 (%.1f off) - assist steps\n", i + 1, distTo(c, sx, sz)); glideStep(c, sx, sz, 2.0f); }
            }
        } else if (distTo(c, sx, sz) > 8.0f && (c->actiontype == ACT_GOPOS || c->actiontype == ACT_RUNPOS || c->actiontype == ACT_PATROL || c->actiontype == ACT_ATTACKWALK)) {
            standStill(c); placeChr(c, sx, P2_BALC_FLOOR, sz);   /* he holds his spot (stairs / railing) */
        }
    }
}
/* GM-28 #16 (Rudi t1003u): the two room-65 guards leave the gallery while Alec is still on the stairs, so they are on
 * their spots when he reaches the circle and he can take both on the run (no stop below the balcony) */
static void guardsOutEarly(void)
{
    s32 i;
    P.earlyOut = 1; P.earlyOutT = P.sprintTicks;
    if (door69()) { holdDoor69(); P.door69Opened = 1; printf(P2 ": prop 69 opens (GM-28 #16: the guards come out early)\n"); }
    for (i = 0; i < 2; i++) {
        P2Guard *g = &P.g[i];
        ChrRecord *c = gC(i);
        if (!c || gDying(c) || g->out) continue;
        restoreSight(i, "early out (GM-28 #16)");
        g->out = 1; g->outT = 0;
        setAi(c, kP2Sleep);
        standStill(c);
        runTo(c, i ? P2_G2_X : P2_G1_X, i ? P2_G2_Z : P2_G1_Z, SPEED_RUN);
        printf(P2 ": room-65 guard %d (chr 0x%x) leaves the gallery early (sprint t %d) through prop 69 to %s\n", i + 1, (u32)(u16)g->num, P.sprintTicks, i ? "the railing" : "the top of the balcony stairs");
    }
}
void facend_p2_enter_ambush(void)
{
    ChrRecord *a = alecC();
    s32 i;
    P.ambushT = 0;
    if (door69()) { holdDoor69(); P.door69Opened = 1; printf(P2 ": prop 69 opens\n"); }
    for (i = 0; i < 2; i++) {
        P2Guard *g = &P.g[i];
        ChrRecord *c = gC(i);
        restoreSight(i, "ambush: combat ready");
        if (!c || gDying(c)) { printf(P2 ": room-65 guard %d already down at the trigger (What-If)\n", i + 1); continue; }
        c->chrflags &= ~CHRFLAG_INVINCIBLE; c->chrflags |= CHRFLAG_CAN_SHOOT_CHRS;
        c->alertness = 255;
        if (g->out && g->arrived) {   /* GM-28 #16: out early and already on his spot - he fights now */
            setAi(c, kP2Fight); c->seen_bond_time = g_GlobalTimer;
            faceXZ(c, a ? a->prop->pos.x / sc() : 1881.0f, a ? a->prop->pos.z / sc() : -960.0f);
            printf(P2 ": room-65 guard %d (chr 0x%x) on his spot since the early release - fighting\n", i + 1, (u32)(u16)g->num);
            continue;
        }
        if (!g->out) { g->out = 1; g->outT = 0; }
        setAi(c, kP2Sleep);
        standStill(c);
        runTo(c, i ? P2_G2_X : P2_G1_X, i ? P2_G2_Z : P2_G1_Z, SPEED_RUN);
        printf(P2 ": room-65 guard %d (chr 0x%x) runs out through prop 69 to %s\n", i + 1, (u32)(u16)g->num, i ? "the railing" : "the top of the balcony stairs");
    }
    if (a) {   /* GM-28 #16 (Rudi t1003u): run and gun - he never stops below the balcony, both guards fall to rounds fired on the run */
        a->chrflags |= CHRFLAG_INVINCIBLE | CHRFLAG_CAN_SHOOT_CHRS; a->accuracyrating = 100;
        P.rfOn = 1; P.rfWp = 0; P.rfNext = 0; P.rfHave = 0; P.rfEngT = 0;
        runTo(a, kRfWp[0][0], kRfWp[0][1], SPEED_RUN);
    }
    stage(PS_RUNFIRE, "ambush: run and gun toward the balcony");
}
/* GM-18: the railing guard first (FACEND_R65_FIRST_GUARD), then the stairs guard - Alec waits for the first one to
 * reach his spot rather than taking them out of order (unless the first one is down / never came out) */
static s32 nextTarget(void)
{
    s32 k;
    for (k = 0; k < 2; k++) {
        s32 i = k ? 1 - FACEND_R65_FIRST_GUARD : FACEND_R65_FIRST_GUARD;
        if (!gLive(i) || !P.g[i].out) continue;
        if (P.g[i].arrived) return i;   /* GM-18: only on his spot - a one-shot kill on the way would skip his stair / railing fall
                                         * (a slow guard is glided there after 5 s, so this never stalls) */
        return -1;
    }
    return -1;
}
static s32 anyLive(void) { return gLive(0) || gLive(1); }
/* GM-25 (Rudi t916u): the KF7 guard 2 lost - the loose gun prop on the hall floor near his fall (railing line / body);
 * Alec's stand spot is FACEND_P2_GUN_STAND auth in front of it on his side, so the gun lies right at his feet */
static s32 gunFind(f32 *gx, f32 *gz)
{
    P2Guard *g = &P.g[1];
    f32 cx, cz, px, pz;
    if (!g->bound) return 0;
    cx = g->fall ? g->x1 : P2_G2_X; cz = g->fall ? g->z1 : P2_RAIL_LAND_Z;
    if (facend_gun_find_kf7(cx, P2_HALL_FLOOR + 22.0f, cz, 90.0f, 60.0f, &px, &pz)) { *gx = px; *gz = pz; return 1; }
    return 0;
}
static s32 gunSpot(f32 *x, f32 *z)
{
    ChrRecord *a = alecC();
    f32 gx, gz, ax, ay, az, ux, uz, l;
    s32 k;
    if (!gunFind(&gx, &gz)) return 0;
    if (!P.gunSeen || fabsf(gx - P.gunX) > 0.5f || fabsf(gz - P.gunZ) > 0.5f) { if (P.gunSeen) P.gunRetarget++; P.gunSeen = 1; P.gunX = gx; P.gunZ = gz; }
    if (a) authOf(a, &ax, &ay, &az); else { ax = gx; az = gz + 30.0f; }
    ux = ax - gx; uz = az - gz; l = sqrtf(ux * ux + uz * uz);
    if (l < 0.5f) { ux = 0.0f; uz = 1.0f; } else { ux /= l; uz /= l; }
    for (k = 0; k < 8; k++) {   /* his side first, then round the gun */
        f32 an = (k & 1 ? 1.0f : -1.0f) * (f32)((k + 1) / 2) * 0.785398f, c = cosf(an), sn = sinf(an);
        f32 vx = ux * c - uz * sn, vz = ux * sn + uz * c, fy = 0.0f;
        f32 tx = gx + vx * FACEND_P2_GUN_STAND, tz = gz + vz * FACEND_P2_GUN_STAND;
        if (tileAt(tx, P2_HALL_FLOOR + 15.0f, tz, &fy) && fabsf(fy / sc() - P2_HALL_FLOOR) < 6.0f) { *x = tx; *z = tz; return 1; }
    }
    return 0;
}
/* where Alec crouches for guard 2's gun: just north of the corpse (the side he comes from), on the hall floor */
static s32 pickSpot(f32 *x, f32 *z)
{
    P2Guard *g = &P.g[1];
    f32 gx, gy, gz;
    if (!g->bound) return 0;
    if (gunSpot(x, z)) return 1;   /* GM-25 (t916u): right at the dropped KF7 itself */
    if (g->fall) { gx = g->x1; gz = g->z1; }
    else if (g->c && g->c->chrnum == g->num && g->c->prop) authOf(g->c, &gx, &gy, &gz);
    else return 0;
    *x = gx; *z = gz + 16.0f;
    if (!tileAt(*x, P2_HALL_FLOOR + 15.0f, *z, NULL)) { *z = gz + 28.0f; if (!tileAt(*x, P2_HALL_FLOOR + 15.0f, *z, NULL)) return 0; }
    return 1;
}
static void bothDown(ChrRecord *a, const char *why)
{
    s32 byBond = (P.g[0].bound && P.g[0].killer == 2) + (P.g[1].bound && P.g[1].killer == 2);
    if (!P.line && byBond) { P.line = 1; line(byBond >= 2 ? FACEND_LINE_P2_QUICK : FACEND_LINE_P2_NICE, byBond >= 2 ? "Bond took both" : "Bond took one"); }
    if (a) { setAi(a, kP2Sleep); if (a->actiontype != ACT_RUNPOS && a->actiontype != ACT_GOPOS) standStill(a); }   /* GM-28 #16: a running Alec runs straight on */
    if (a && pickSpot(&P.pickX, &P.pickZ)) {   /* Rudi 26.11.: the KF7 Soviet of the guard who went over the railing */
        runTo(a, P.pickX, P.pickZ, SPEED_RUN);
        printf(P2 ": Alec goes for guard 2's KF7 Soviet at %.1f %.1f (%s)\n", P.pickX, P.pickZ, why);
        stage(PS_PICK_RUN, why);
        return;
    }
    if (a) {   /* no corpse to go to (guard 2 unbound / removed): he still ends up with the KF7 */
        facend_gun_set(a, FACEND_GUN_KF7, 1, "no guard-2 corpse: the KF7 Soviet anyway");
        P.pickGun = facend_gun_held(a);
        runTo(a, P2_COVER_X, P2_COVER_Z, SPEED_RUN);
    }
    stage(PS_COVER_RUN, why);
}
void facend_p2_tick_ambush(s32 dt)
{
    ChrRecord *a = alecC();
    s32 i;
    P.stT += dt; P.ambushT += dt;
    if (P.placed && P.talkN < FACEND_P2_TALK_N) { P.plugAge += dt; sprintTalk(); }   /* GM-17: the reply even if Alec reached the circle first */
    tickGuards(dt);
    if (P.ambushT > 45 * TPS && anyLive() && !P.timeoutKill) {   /* nobody can reach them: never stall the finale */
        P.timeoutKill = 1;
        printf(P2 ": ambush timeout: room-65 guard(s) still up after 45 s - they go down\n");
        for (i = 0; i < 2; i++) if (gLive(i)) { P.g[i].forced++; P.g[i].hits = (i ? FACEND_R65_HITS_G2 : FACEND_R65_HITS_G1) - 1; countHit(i, "timeout"); }
    }
    if (!a) return;
    if (P.stage == PS_FIRE) P.fireT += dt;
    switch (P.stage) {
    case PS_RUN: case PS_RUN2: {
        f32 fx = P.stage == PS_RUN ? P2_FIRE_X : P2_FIRE2_X, fz = P.stage == PS_RUN ? P2_FIRE_Z : P2_FIRE2_Z;
        s32 t = nextTarget();
        if (!anyLive() && (P.g[0].dead || !P.g[0].bound) && (P.g[1].dead || !P.g[1].bound)) { bothDown(a, "both room-65 guards down"); break; }
        if (t >= 0 && (P.stage == PS_RUN2 ? P.stT > 6 : P.stT > 20)) {   /* GM-25 (t916u): from his feet, one-handed - no kneel */
            ChrRecord *c = gC(t);
            P.fireIdx = t; P.fireT = 0;
            if (a->actiontype == ACT_GOPOS || a->actiontype == ACT_RUNPOS) chrStopFiring(a);
            standFireAt(a, c);
            stage(PS_FIRE, t ? "standing shot at guard 2" : "standing shot at guard 1");
            break;
        }
        if (P.stage == PS_RUN2) {   /* GM-25 (t916u): he holds his ground between the two kills - a smooth turn toward the next guard */
            ChrRecord *n = gC(1 - FACEND_R65_FIRST_GUARD);
            if (a->actiontype == ACT_GOPOS || a->actiontype == ACT_RUNPOS) standStill(a);
            if (a->actiontype == ACT_ATTACK) {   /* GM-25: his attack on the downed guard would loop on to stray rounds - the gun down, heading kept */
                f32 h0 = a->model ? getsubroty(a->model) : 0.0f;
                chrStopFiring(a); standStill(a);
                if (a->model) setsubroty(a->model, h0);
            }
            if (a->actiontype == ACT_STAND) { if (n && n->prop) turnTo(a, n->prop->pos.x / sc(), n->prop->pos.z / sc(), FACEND_P2_TURN_STEP); else turnTo(a, 1866.0f, -1250.0f, FACEND_P2_TURN_STEP); }
            break;
        }
        if (distTo(a, fx, fz) < 8.0f) { if (a->actiontype == ACT_GOPOS || a->actiontype == ACT_RUNPOS) standStill(a); if (a->actiontype == ACT_STAND) turnTo(a, 1866.0f, -1250.0f, FACEND_P2_TURN_STEP); }
        else if (a->actiontype != ACT_GOPOS && a->actiontype != ACT_RUNPOS && (P.repath += dt) > 30) { P.repath = 0; runTo(a, fx, fz, SPEED_SPRINT); }
        break; }
    case PS_FIRE: {
        s32 i2 = P.fireIdx;
        ChrRecord *c = gC(i2);
        if (c && !gDying(c)) facend_alec_engaged();
        if (!c || gDying(c)) {
            s32 t = nextTarget();
            if (t >= 0) { P.fireIdx = t; P.fireT = 0; standFireAt(a, gC(t)); stage(PS_FIRE, "guard down: straight on to the next from the same spot"); }
            else if (anyLive()) {
                if (a->actiontype == ACT_ATTACK) {   /* GM-25: the gun down at once - the attack on the downed guard would fire a stray round */
                    f32 h0 = a->model ? getsubroty(a->model) : 0.0f;
                    chrStopFiring(a); standStill(a);
                    if (a->model) setsubroty(a->model, h0);
                }
                stage(PS_RUN2, "guard down: he holds his ground for the next");
            }
            else bothDown(a, "both room-65 guards down");
            break;
        }
        if (P.g[i2].rounds == 0 || a->actiontype != ACT_ATTACK) standFireAt(a, c);   /* GM-28 #2: he keeps firing until the guard falls */
        if ((P.g[i2].rounds == 0 && P.fireT > FACEND_R65_ROUND_WAIT) || (P.g[i2].rounds > 0 && P.fireT - P.g[i2].lastHitT > FACEND_R65_ROUND_WAIT2)) {
            P.g[i2].forced++; P.g[i2].lastHitT = P.fireT; countHit(i2, "no round fired in 2 s: forced"); }
        break; }
    case PS_RUNFIRE: {   /* GM-28 #16 (Rudi t1003u): he runs the lane below the balcony and fires on the run - never a stop */
        s32 t = nextTarget(), hand;
        f32 ax, ay, az;
        authOf(a, &ax, &ay, &az);
        if (P.rfHave) {   /* how fast he is moving (auth per tick) */
            P.rfSpeed = sqrtf((ax - P.rfX) * (ax - P.rfX) + (az - P.rfZ) * (az - P.rfZ)) / (f32)(dt > 0 ? dt : 1);
            if (anyLive()) {
                P.rfEngT += dt;
                if (P.rfSpeed < FACEND_P2_RF_STILL) { P.rfStill += dt; P.rfStillRun++; if (P.rfStillRun > P.rfStillMax) P.rfStillMax = P.rfStillRun; }   /* GM-28 #16: the longest stop in frames (a slow box runs 2-3 ticks a frame - the hand-off is frames) */
                else P.rfStillRun = 0;
            }
        } else P.rfSpeed = 9.0f;
        P.rfHave = 1; P.rfX = ax; P.rfZ = az;
        if (!anyLive() && (P.g[0].dead || !P.g[0].bound) && (P.g[1].dead || !P.g[1].bound)) {
            printf(P2 ": GM-28 #16 run and gun: both down after %d engaged ticks, %d rounds fired on the run (%d standing), still ticks %d (longest %d), lane loops %d\n",
                   P.rfEngT, P.rfShots, P.rfShotsStill, P.rfStill, P.rfStillMax, P.rfLoops);
            bothDown(a, "both room-65 guards down (run and gun)"); break;
        }
        if (P.rfNext > 0 && P.ambushT >= P.rfNext - FACEND_P2_RF_GAP + 3) chrStopFiring(a);   /* the muzzle flash off after the round */
        /* the lane: on to the next waypoint the moment he gets there (a fresh run order, no stand in between) */
        if (distTo(a, kRfWp[P.rfWp][0], kRfWp[P.rfWp][1]) < 20.0f) {   /* the next order well before the run would brake */
            P.rfWp = P.rfWp == 2 ? 1 : P.rfWp + 1; if (P.rfWp == 1 && P.stT > 30) P.rfLoops++;
            runTo(a, kRfWp[P.rfWp][0], kRfWp[P.rfWp][1], SPEED_RUN);
        } else if (a->actiontype != ACT_GOPOS && a->actiontype != ACT_RUNPOS) {
            if (!runTo(a, kRfWp[P.rfWp][0], kRfWp[P.rfWp][1], SPEED_RUN)) glideStep(a, kRfWp[P.rfWp][0], kRfWp[P.rfWp][1], 1.6f);
        }
        if (t < 0) break;
        if (P.fireIdx != t) { P.fireIdx = t; P.fireT = 0; printf(P2 ": GM-28 #16: Alec engages guard %d on the run\n", t + 1); }
        P.fireT += dt;
        facend_alec_engaged();
        if (P.g[t].spare || gDying(gC(t))) break;
        hand = chrGetEquippedWeaponProp(a, GUNRIGHT) ? GUNRIGHT : (chrGetEquippedWeaponProp(a, GUNLEFT) ? GUNLEFT : -1);
        if (hand >= 0 && P.ambushT >= P.rfNext && P.rfSpeed >= FACEND_P2_RF_STILL && (a->actiontype == ACT_RUNPOS || a->actiontype == ACT_GOPOS)) {   /* only while he moves */
            a->seen_bond_time = g_GlobalTimer;   /* the stock fire gate of a non-attack action */
            a->hidden |= hand == GUNRIGHT ? CHRHIDDEN_FIRE_WEAPON_RIGHT : CHRHIDDEN_FIRE_WEAPON_LEFT;   /* chr.c fires it this frame (sound, flash, tracer) */
            P.rfNext = P.ambushT + FACEND_P2_RF_GAP; P.rfShots++;
        }
        if ((P.g[t].rounds == 0 && P.fireT > FACEND_R65_ROUND_WAIT) || (P.g[t].rounds > 0 && P.fireT - P.g[t].lastHitT > FACEND_R65_ROUND_WAIT2)) {
            P.g[t].forced++; P.g[t].lastHitT = P.fireT; countHit(t, "no round fired in 2 s: forced"); }
        break; }
    case PS_COVER_RUN:
        if (distTo(a, P2_COVER_X, P2_COVER_Z) < 8.0f) {
            standStill(a); turnTo(a, P2_GLASS_X, P2_GLASS_Z, FACEND_P2_TURN_STEP); P.cover = 1;
            if (!P.coverT) { P.coverT = P.ambushT; P.coverGT = g_GlobalTimer; }
            { f32 ax, ay, az; authOf(a, &ax, &ay, &az); printf(P2 ": Alec in cover at the front tank row at %.1f %.1f %.1f, facing the glass room 62 (ready for package 3)\n", ax, ay, az); }
            stage(PS_COVER, "in cover");
            break;
        }
        if (a->actiontype != ACT_GOPOS && a->actiontype != ACT_RUNPOS && (P.repath += dt) > 30) { P.repath = 0; runTo(a, P2_COVER_X, P2_COVER_Z, SPEED_SPRINT); }
        if (P.stT > 10 * TPS) { if (!P.legT++) { P.sprintAssist++; printf(P2 ": Alec slow to cover (%.1f off) - assist steps\n", distTo(a, P2_COVER_X, P2_COVER_Z)); } glideStep(a, P2_COVER_X, P2_COVER_Z, 2.0f); }
        break;
    case PS_PICK_RUN: {
        f32 gx = P.g[1].fall ? P.g[1].x1 : P.pickX, gz = P.g[1].fall ? P.g[1].z1 : P.pickZ - 16.0f, d;
        if (P.stT % 20 < dt && P.g[1].fall != 1) {   /* GM-25 (t916u): the gun may still slide after the drop - follow it */
            f32 nx, nz;
            if (gunSpot(&nx, &nz) && ((nx - P.pickX) * (nx - P.pickX) + (nz - P.pickZ) * (nz - P.pickZ) > 1.0f)) {
                printf(P2 ": the KF7 lies at %.1f %.1f - Alec's spot %.1f %.1f (was %.1f %.1f)\n", P.gunX, P.gunZ, nx, nz, P.pickX, P.pickZ);
                P.pickX = nx; P.pickZ = nz; if (a->actiontype == ACT_GOPOS || a->actiontype == ACT_RUNPOS) runTo(a, P.pickX, P.pickZ, SPEED_RUN);
            }
        }
        if (P.gunSeen) { gx = P.gunX; gz = P.gunZ; }
        d = distTo(a, P.pickX, P.pickZ);
        if (d < FACEND_P2_GUN_ARRIVE && P.g[1].fall != 1) {   /* right there, and guard 2 is down on the floor */
            if (a->actiontype != ACT_STAND) standStill(a);
            stage(PS_PICKUP, P.gunSeen ? "at the dropped KF7" : "at guard 2's body");
            break;
        }
        if (d < 12.0f && P.g[1].fall != 1) {   /* the last steps: a walk-speed glide onto the spot, facing the gun */
            if (a->actiontype == ACT_GOPOS || a->actiontype == ACT_RUNPOS) standStill(a);
            glideStep(a, P.pickX, P.pickZ, 0.9f); turnTo(a, gx, gz, FACEND_P2_TURN_STEP);
            break;
        }
        if (a->actiontype != ACT_GOPOS && a->actiontype != ACT_RUNPOS && (P.repath += dt) > 30) { P.repath = 0; runTo(a, P.pickX, P.pickZ, SPEED_RUN); }
        if (P.stT > 8 * TPS) { if (!P.legT++) { P.pickAssist++; printf(P2 ": Alec slow to the KF7 (%.1f off) - assist steps\n", distTo(a, P.pickX, P.pickZ)); } glideStep(a, P.pickX, P.pickZ, 2.0f); }
        if (P.stT > 16 * TPS) { placeChr(a, P.pickX, P2_HALL_FLOOR, P.pickZ); standStill(a); P.pickAssist++; stage(PS_PICKUP, "placed at the KF7 (timeout)"); }
        break; }
    case PS_PICKUP: {
        f32 gx = P.g[1].fall ? P.g[1].x1 : P.pickX, gz = P.g[1].fall ? P.g[1].z1 : P.pickZ - 16.0f;
        if (P.gunSeen) { gx = P.gunX; gz = P.gunZ; }
        P.pickT += dt;
        if (P.stT < 24 && a->actiontype == ACT_STAND) turnTo(a, gx, gz, FACEND_P2_TURN_STEP);   /* GM-25: he turns to the gun, then crouches over it */
        if (P.stT >= 8 && P.stT < 30 && a->actiontype == ACT_STAND) check_if_able_to_then_kneel(a);
        if (!P.pickup && P.stT >= 40) {
            ChrRecord *g2 = gC(1);
            f32 ax, ay, az;
            authOf(a, &ax, &ay, &az);
            P.pickGunDist = P.gunSeen ? sqrtf((ax - P.gunX) * (ax - P.gunX) + (az - P.gunZ) * (az - P.gunZ)) : -1.0f;
            printf(P2 ": Alec reaches for the KF7: the gun %.1f auth from his feet (gun %.1f %.1f, Alec %.1f %.1f, %d retarget(s))\n", P.pickGunDist, P.gunX, P.gunZ, ax, az, P.gunRetarget);
            if (P.gunSeen) P.pickCollected = facend_gun_collect_nearest_kf7(P.gunX, P2_HALL_FLOOR + 22.0f, P.gunZ, 12.0f, 60.0f, "Alec picks up the dropped KF7 right at his feet");
            /* his KF7: still in the corpse's hand, next to it on the hall floor, or where he was hit on the balcony
             * (the stock death drop lets go of the held gun before the fall) */
            if (!P.pickCollected) P.pickCollected = facend_gun_collect(gx, P2_HALL_FLOOR + 22.0f, gz, 60.0f, 80.0f, g2 ? g2 : (P.g[1].c && P.g[1].c->chrnum == P.g[1].num ? P.g[1].c : NULL), "Alec picks up guard 2's KF7 Soviet");
            if (!P.pickCollected && P.g[1].fall) P.pickCollected += facend_gun_collect_nearest_kf7(P.g[1].x0, P.g[1].y0, P.g[1].z0, 160.0f, 150.0f, "guard 2's KF7, dropped where he went over the railing");
            if (!P.pickCollected) P.pickCollected += facend_gun_collect_nearest_kf7(gx, P2_HALL_FLOOR + 22.0f, gz, 160.0f, 150.0f, "guard 2's KF7, near his body");
            facend_gun_set(a, FACEND_GUN_KF7, 1, "picked up from guard 2 (the railing fall)");
            P.pickup = 1; P.pickGun = facend_gun_held(a);
            printf(P2 ": Alec picked up the KF7 Soviet at %.1f %.1f %.1f (%d gun prop(s) taken from the floor / the body) - the PP7 is gone\n", ax, ay, az, P.pickCollected);
        }
        if (P.stT >= 70) { standStill(a); runTo(a, P2_COVER_X, P2_COVER_Z, SPEED_SPRINT); stage(PS_COVER_RUN, "KF7 in hand: to cover"); }   /* GM-18: a sprint, not a jog */
        break; }
    case PS_COVER:
        P.coverTicks += dt;
        if (!P.glassAsk && P.coverTicks >= FACEND_P3_START_DELAY && facend_gun_held(a) == FACEND_GUN_KF7) {   /* package 3: the glass room */
            P.glassAsk = 1;
            if (facend_set_phase(FACEND_PHASE_GLASS_VOLLEY, "Alec in cover with the KF7: the glass squad")) break;
        }
        {   f32 cd = distTo(a, P2_COVER_X, P2_COVER_Z);   /* GM-18: the sprint's last stride carries him past: a short glide back, no second run */
            if (cd > 24.0f) { runTo(a, P2_COVER_X, P2_COVER_Z, SPEED_RUN); stage(PS_COVER_RUN, "pushed out of cover"); break; }
            if (cd > 4.0f && (a->actiontype == ACT_STAND || a->actiontype == ACT_ANIM)) glideStep(a, P2_COVER_X, P2_COVER_Z, 0.8f); }
        if (a->actiontype != ACT_STAND && a->actiontype != ACT_ANIM) standStill(a);
        turnTo(a, P2_GLASS_X, P2_GLASS_Z, FACEND_P2_TURN_STEP);
        break;
    default: break;
    }
}

/* GM-21: chrlvFireWeaponRelated (via portArkFacendNoteFired) - a round of a room-65 guard, at whom */
void facend_p2_guard_fired(ChrRecord *c)
{
    s32 i;
    if (!P.armed || (i = guardIdx(c)) < 0) return;
    if (c->actiontype == ACT_ATTACK && (c->act_attack.attacktype & TARGET_CHR) && (s32)(u16)c->act_attack.entityid == P2_ALEC_CHR) P.g[i].firedAlec++;
    else {
        if (!P.g[i].firedBond) printf(P2 ": WARNING: room-65 guard %d fired at Bond / not at Alec (act %d type 0x%x id 0x%x)\n", i + 1, c->actiontype,
                                       c->actiontype == ACT_ATTACK ? (u32)c->act_attack.attacktype : 0u, c->actiontype == ACT_ATTACK ? (u32)c->act_attack.entityid : 0u);
        P.g[i].firedBond++;
    }
}
/* GM-21: chraction.c, the hit roll of a guard's round on Bond - a room-65 guard never hits Bond */
s32 facend_p2_spares_bond(ChrRecord *shooter)
{
    s32 i;
    if (!P.armed || (i = guardIdx(shooter)) < 0) return 0;
    if (!P.g[i].bondHitsBlocked++) printf(P2 ": room-65 guard %d: a hit roll on Bond blocked (he fights Alec only)\n", i + 1);
    return 1;
}

/* ------------------------------------------------------------------ info */
void facend_p2_info(FacendP2Info *o)
{
    ChrRecord *a = alecC();
    s32 i;
    if (!o) return;
    memset(o, 0, sizeof *o);
    o->armed = P.armed; o->doorSeen = P.doorSeen; o->alecIn = P.alecIn; o->bondIn = P.bondIn; o->calls = P.calls; o->waitTicks = P.waitTicks; o->doorAssist = P.doorAssist; o->chrDoorBlocked = P.chrDoorBlocked;
    o->sealed = P.sealed; o->placed = P.placed; o->alarm = P.alarm; o->stage = P.stage; o->sprintTicks = P.sprintTicks; o->sprintAssist = P.sprintAssist;
    o->trigger = P.trigger; o->trigForced = P.trigForced;
    o->g1Num = P.g[0].bound ? (s32)(u16)P.g[0].num : -1; o->g2Num = P.g[1].bound ? (s32)(u16)P.g[1].num : -1;
    for (i = 0; i < 2; i++) {
        P2Guard *g = &P.g[i];
        o->blind[i] = g->blind; o->woke[i] = g->woke; o->out[i] = g->out; o->arrived[i] = g->arrived; o->hits[i] = g->hits; o->forced[i] = g->forced;
        o->killer[i] = g->killer; o->dead[i] = g->dead; o->fall[i] = g->fall; o->fallY0[i] = g->y0; o->fallY1[i] = g->y1; o->fallX1[i] = g->x1; o->fallZ1[i] = g->z1;
        o->fallRoom[i] = (g->c && g->c->prop && g->c->prop->stan) ? (s32)g->c->prop->stan->room : -1;
        if (o->fallRoom[i] < 0 && g->fall == 2) { StandTile *t = tileAt(g->x1, g->y1 - 22.0f, g->z1, NULL); if (t) o->fallRoom[i] = (s32)t->room; }   /* corpse between two stamps: the floor he lies on */
    }
    o->pickup = P.pickup; o->pickCollected = P.pickCollected; o->pickGun = P.pickGun; o->pickAssist = P.pickAssist; o->pickX = P.pickX; o->pickZ = P.pickZ; o->alecGun = a ? facend_gun_held(a) : 0;
    o->door69 = P.door69Opened; o->cover = P.cover; o->coverTicks = P.coverTicks; o->line = P.line; o->ambushTicks = P.ambushT;
    o->trigX = AUTHX(FACEND_P2_TRIG_STOCK_X); o->trigZ = AUTHZ(FACEND_P2_TRIG_STOCK_Z); o->coverX = P2_COVER_X; o->coverZ = P2_COVER_Z; o->alecRoom = -1;
    o->decApplied = P.decApplied; o->decAppliedT = P.decAppliedT; o->talkN = P.talkN;
    for (i = 0; i < FACEND_P2_TALK_N; i++) o->talkAt[i] = P.talkAt[i];
    for (i = 0; i < 2; i++) { o->rounds[i] = P.g[i].rounds; o->killOrder[i] = P.killOrder[i]; o->killT[i] = P.killT[i]; }
    for (i = 0; i < 2; i++) { o->aimBond[i] = P.g[i].aimBond; o->aimAlec[i] = P.g[i].aimAlec; o->firedBond[i] = P.g[i].firedBond; o->firedAlec[i] = P.g[i].firedAlec; o->bondHitsBlocked[i] = P.g[i].bondHitsBlocked; }
    o->alecRounds = P.alecRounds; o->extraRounds = P.extraRounds; o->strayRounds = P.strayRounds; o->killN = P.killN;
    o->runStall = P.runStall; o->decYawSnaps = P.decYawSnaps; o->decYawMax = P.decYawMax; o->decActChg = P.decActChg;
    o->monYawSnaps = P.monYawSnaps; o->monYawMax = P.monYawMax; o->monKneel = P.monKneel; o->monActChg = P.monActChg; o->monRuns = P.monRuns;
    o->gunSeen = P.gunSeen; o->gunX = P.gunX; o->gunZ = P.gunZ; o->pickGunDist = P.pickGunDist; o->gunRetarget = P.gunRetarget;
    o->earlyOut = P.earlyOut; o->rfOn = P.rfOn; o->rfEngT = P.rfEngT; o->rfShots = P.rfShots; o->rfShotsStill = P.rfShotsStill; o->rfStill = P.rfStill; o->rfStillMax = P.rfStillMax; o->rfLoops = P.rfLoops;
    o->coverT = P.coverT; o->prestaged = P.prestaged; o->kill2GT = P.kill2GT; o->coverGT = P.coverGT;
    o->fateTick = P.fateTick; o->plugTick = P.plugTick; o->settle = P.settle; o->talkWaitShut = P.doorShutT; o->spotErr = P.spotErr; o->faceErr = P.faceErr;
    if (a) { authOf(a, &o->alecX, &o->alecY, &o->alecZ); o->alecRoom = a->prop->stan ? (s32)a->prop->stan->room : -1; o->coverDist = distTo(a, P2_COVER_X, P2_COVER_Z); }
}
