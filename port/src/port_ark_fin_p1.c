/* Facility Finale package 1 (FINALE_SPEC 1.2 - 1.5). Runtime only; the stock setup and the ROM are untouched.
 *
 *   ark_finale (HATCH_APPROACH): the stock Alec (chr 0x83, his stock place is the bottling room) is taken as role
 *     alec and put to sleep there (no tank-hall Alec in the film flow); the lab scientist of room 62 is bound as
 *     role scientist; the two stock guards standing on the hatch spot in room 60 (Facility chrs 0x0c / 0x15 on
 *     pads 283 / 292) are cleared - the film corridor is empty. The hatch is drawn closed.
 *   Alec waits in the shaft from ark_finale on (clip frame 0 held). Bond reaches room 60: the lid lifts and slides aside onto the next tile (stays open); Alec climbs out
 *     with FACEND_ALEC_CLIMB_ANIM (his ground held at the clip's origin under the floor), then gets his PP7.
 *   ALEC_LAB_SCIENTIST: Alec runs to door 61/62 (it opens ahead of him), runs into the doorway and fires at the
 *     scientist from his feet (GM-21, Rudi t902u: standing fire, never a kneel; his first round is lethal, no round in
 *     FACEND_P1_SHOT_WAIT ticks = forced), then runs on straight from the stand. What-If: the scientist already dead (Bond) ->
 *     "You beat me to it, James." and straight on. Every step has a timeout with a logged assist, so he never
 *     stalls on a door or corner.
 *   GM-21 (Rudi t903u): out of the shaft, the film exchange "For England, James." / "For England, Alec." on the top
 *     HUD line; the What-If line "You beat me to it" waits for it.
 *   WAIT_DECODER: Alec runs back to the decoder door 61/68 and waits beside it facing Bond. When the decoder door
 *     opens, package 2 (port_ark_fin_p2.c) takes him in (FINALE_SPEC 2.1). */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern char *getenv(const char *);
extern float atan2f(float, float);
extern float sqrtf(float);
extern float fabsf(float);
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
#include "port_animloop.h"
#include "port_ark_facend.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_hatch.h"
#include "port_ark_fin_p1.h"
#include "port_ark_fin_gun.h"
#include "port_ark_fin_p2.h"

extern f32 get_room_data_float2(void);
extern stagesetup g_CurrentSetup;
extern void chrDetectRooms(ChrRecord *self);
extern PropRecord *chrGiveWeapon(ChrRecord *self, s32 propId, ITEM_IDS item, s32 flags);
extern void modelSetAnimation(Model *model, ModelAnimation *anim, s32 flip, f32 start, f32 speed, f32 merge);
extern void setsubroty(Model *model, f32 angle);
extern void setsuboffset(Model *model, coord3d *offset);
extern f32 modelGetAnimFrame(Model *model);
extern f32 modelGetAnimEndFrame(Model *model);
extern ModelAnimation *objecthandlerGetModelAnim(Model *model);
extern s32 plot_course_for_actor(ChrRecord *self, coord3d *arg1, StandTile *stan, SPEED speed);
extern void chrStopFiring(ChrRecord *self);
extern f32 portArkFacendDoorOpenPos(void);

#define P1 "ark: facend: p1"
#define TPS 60
/* stock ids / spots (auth, measured 26.11.2026 from the live setup, GE_FINP1_DUMP) */
#define P1_ALEC_CHR       0x83                 /* stock Alec (Facility 0x43 + 0x40) */
#define P1_SCI_PAD        (367 + 293)          /* the room-62 scientist's pad */
#define P1_DOOR6162_X     1838.0f              /* door 61/62 (setup door near pads 100 / 101) */
#define P1_DOOR6162_Z     (-546.5f)
#define P1_DOOR61_X       1851.0f              /* room-61 side of it (pad 100) */
#define P1_DOOR61_Z       (-547.0f)
#define P1_DOOR62_X       1826.0f              /* in the doorway, room-62 side (pad 101) */
#define P1_DOOR62_Z       (-547.0f)
#define P1_WAIT_X         1888.0f              /* beside the decoder door 61/68 (centre 1910.2 -569.6), off Bond's spot */
#define P1_WAIT_Z         (-551.0f)

#define FE_T(x) ((u16)((((u16)(x) & 0xffu) << 8) | (((u16)(x) >> 8) & 0xffu)))
static const u8 kP1Sleep[] = { label(0x00) ai_sleep goto_first(0x00) ai_list_end };
extern bool actor_aim_at_actor(ChrRecord *self, s32 attack_type, s32 b);   /* chraction.c: the standing attack */
extern struct weapon_firing_animation_table pistol_firing_animation_group1[];

enum { AL_NONE, AL_PARKED, AL_CLIMB, AL_OUT, AL_RUN_DOOR, AL_OPEN_DOOR, AL_STEP_IN, AL_SHOOT, AL_RUN_WAIT, AL_WAIT, AL_HANDED };
static const char *const kStage[] = { "none", "parked", "climb", "out", "run_door", "open_door", "step_in", "shoot", "run_wait", "wait", "handed_back" };

static struct {
    s32 armed, guardsCleared, stage, stT, repath;
    AIRecord *alecAi0; s32 alecFlags0;
    s32 climbing, climbDone, climbTicks, climbDur, climbPlaced, climbRepins, held, heldTicks, heldRepins; f32 climbGround, climbFloor;   /* world */
    s32 sciByAlec, sciDeadLogged, sciByOther, beatLine, labAssist, labForced, doorOpened, pendingSkip;
    s32 waitReached, waitTicks, handedBack, firedCalls, firedOther;
    s32 kneelTicks, standShots, reactTicks, runOffTicks, shotAt, ranOff, shootT;   /* GM-21: lab shot from the stand */
    s32 engN, engT, engAt[2], beatPending, engShown[2];                     /* GM-21: "For England" */
    DoorRecord *door6162;
} Q;

static f32 sc(void) { f32 s = get_room_data_float2(); return s > 0.0001f ? s : 1.0f; }
static void setAi(ChrRecord *c, const u8 *ai)
{
    if (!c) return;
    c->ailist = (AIRecord *)ai; c->aioffset = 0; c->sleep = 0;
    c->chrflags |= CHRFLAG_00040000;   /* port AI governor: run the list every tick */
}
static void stage(s32 st, const char *why)
{
    printf(P1 ": alec %s -> %s (%s, %d ticks)\n", kStage[Q.stage], kStage[st], why ? why : "", Q.stT);
    Q.stage = st; Q.stT = 0; Q.repath = 0;
}
static ChrRecord *alecC(void) { return facend_role_chr(FACEND_ROLE_ALEC); }
static void authOf(ChrRecord *c, f32 *x, f32 *y, f32 *z) { f32 s = sc(); *x = c->prop->pos.x / s; *y = c->prop->pos.y / s; *z = c->prop->pos.z / s; }
static f32 distTo(ChrRecord *c, f32 x, f32 z) { f32 ax, ay, az; authOf(c, &ax, &ay, &az); return sqrtf((ax - x) * (ax - x) + (az - z) * (az - z)); }
static void faceXZ(ChrRecord *c, f32 x, f32 z)
{
    f32 ax, ay, az;
    if (!c || !c->model) return;
    authOf(c, &ax, &ay, &az);
    if ((x - ax) * (x - ax) + (z - az) * (z - az) > 1e-4f) setsubroty(c->model, atan2f(x - ax, z - az));
}
static StandTile *tileAt(f32 x, f32 yAuth, f32 z, f32 *fyWorld)
{
    coord3d q; f32 s = sc(), y = 0;
    StandTile *t;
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
    if (!t) { printf(P1 ": runTo %.0f %.0f: no floor\n", x, z); return 0; }
    to.x = x * sc(); to.y = fy; to.z = z * sc();
    return plot_course_for_actor(c, &to, t, sp);
}
/* place a chr on the floor at (x, z) (auth), same storey as yAuth */
static s32 placeChr(ChrRecord *c, f32 x, f32 yAuth, f32 z)
{
    f32 fy = 0, s = sc(); StandTile *t;
    if (!c || !c->prop) return 0;
    if (!(t = tileAt(x, yAuth, z, &fy))) return 0;
    c->prop->pos.x = x * s; c->prop->pos.y = fy + 22.0f * s; c->prop->pos.z = z * s;
    c->prop->stan = t;
    chrDetectRooms(c);
    if (c->model) setsuboffset(c->model, &c->prop->pos);
    c->chrflags |= CHRFLAG_INIT;   /* ground snaps, no slide from the old height */
    return 1;
}
static void standStill(ChrRecord *c)
{
    if (!c || !c->model) return;
    chrStopFiring(c);
    if (c->actiontype != ACT_STAND) chrlvMergeKneelToStand(c, 12.0f);
}
static s32 sciLive(void) { return facend_role_chr(FACEND_ROLE_SCIENTIST) != NULL; }

/* ------------------------------------------------------------------ GM-21: "For England" (Rudi t903u) */
/* the moment Alec is out of the shaft: his line, Bond's answer FACEND_P1_ENG_GAP ticks later. Each replaces whatever
 * is on the top line at once (like the package-2 talk). The What-If line waits until the exchange is done. */
static void topLine(const char *l)
{
    display_upper_text_window = 0;
    upper_text_window_timer = -1;
    hudmsgTopShow((char *)l);
}
/* is this line on the top HUD line right now (what the stock renderer draws: buffer upper_text_buffer_index) */
static s32 topShows(const char *l)
{
    extern char stringbuffer_top[2][0x97];   /* bondview2.c (LEFTOVERDEBUG build), BONDVIEW_HUD_MSG_TOP_BUFFER_LENGTH 0x97 */
    const char *cur = stringbuffer_top[upper_text_buffer_index & 1];
    s32 i;
    if (display_upper_text_window <= 0) return 0;
    for (i = 0; i < 0x96 && l[i]; i++) if (cur[i] != l[i]) return 0;
    return i >= 0x96 || cur[i] == l[i];
}
static void englandTick(s32 dt)
{
    if (Q.engN == 1 && topShows(FACEND_LINE_ENGLAND_A)) Q.engShown[0] += dt;
    if (Q.engN == 2 && topShows(FACEND_LINE_ENGLAND_B)) Q.engShown[1] += dt;
    if (Q.engN == 0 || Q.engN >= 3) return;
    Q.engT += dt;
    if (Q.engN == 1 && Q.engT >= FACEND_P1_ENG_GAP) {
        extern s32 g_GlobalTimer;
        topLine(FACEND_LINE_ENGLAND_B);
        Q.engAt[1] = g_GlobalTimer; Q.engN = 2; Q.engT = 0;
        printf(P1 ": england 2/2 (Bond answers, t %d): %s", g_GlobalTimer, FACEND_LINE_ENGLAND_B);
        return;
    }
    if (Q.engN == 2 && Q.engT >= FACEND_P1_ENG_HOLD) {
        Q.engN = 3;
        if (Q.beatPending) {
            Q.beatPending = 0; Q.beatLine = 1;
            topLine(FACEND_LINE_BEAT_ME);
            printf(P1 ": What-If line after the England exchange: %s", FACEND_LINE_BEAT_ME);
        }
    }
}
static void englandStart(const char *why)
{
    extern s32 g_GlobalTimer;
    if (Q.engN) return;
    topLine(FACEND_LINE_ENGLAND_A);
    Q.engAt[0] = g_GlobalTimer; Q.engN = 1; Q.engT = 0;
    printf(P1 ": england 1/2 (%s, t %d): %s", why, g_GlobalTimer, FACEND_LINE_ENGLAND_A);
}
/* GM-21 (Rudi t902u): a kneel anywhere in the lab beat counts (the kneel action, a kneeling attack) */
static s32 alecKneels(ChrRecord *a)
{
    if (!a) return 0;
    if (a->actiontype == ACT_KNEEL) return 1;
    return a->actiontype == ACT_ATTACK && a->act_attack.unk54 == 0;
}
/* the standing attack at the scientist; weaponIsOneHanded() does not see the PP7 given at runtime, so the stock
 * picks the rifle clip - swap in the one-handed standing fire while the pose is at its start */
static void standFire(ChrRecord *a, ChrRecord *sci)
{
    struct weapon_firing_animation_table *row = &pistol_firing_animation_group1[0];
    if (!a || !sci || !a->model) return;
    if (a->actiontype != ACT_ATTACK || a->act_attack.unk54 == 0 || (s32)(u16)a->act_attack.entityid != (s32)(u16)sci->chrnum) {
        chrStopFiring(a);
        actor_aim_at_actor(a, TARGET_CHR, (s32)sci->chrnum);
    }
    if (a->actiontype == ACT_ATTACK && a->act_attack.animfloats != row) {   /* the gun comes up from the run: in just before the shot frame */
        f32 st = row->shoot_start_frame - FACEND_P1_FIRE_LEAD;
        if (st < row->start_frame) st = row->start_frame;
        a->act_attack.animfloats = row;
        modelSetAnimation(a->model, (ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_fire_standing_one_handed_weapon], 0, st, FACEND_P1_FIRE_SPEED, 6.0f);
        if (row->end_frame >= 0.0f) modelSetAnimEndFrame(a->model, row->end_frame);
    }
}

/* ------------------------------------------------------------------ reset / arm */
void facend_p1_reset(void)
{
    memset(&Q, 0, sizeof Q);
    facend_hatch_reset();
}

static void clearHatchGuards(void)
{
    s32 i;
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        f32 x, y, z;
        if (!facend_chr_live(c) || !c->prop->stan || (s32)c->prop->stan->room != FACEND_ROOM_HATCH) continue;
        if ((s32)(u16)c->chrnum == P1_ALEC_CHR) continue;
        authOf(c, &x, &y, &z);
        c->hidden |= CHRHIDDEN_REMOVE;
        Q.guardsCleared++;
        printf(P1 ": stock chr 0x%x (body %d) on the hatch spot in room 60 at %.1f %.1f cleared for the film corridor\n", (u32)(u16)c->chrnum, c->bodynum, x, z);
    }
}
static void bindScientist(void)
{
    s32 i, best = -1; f32 bd = 1e30f, s = sc();
    PadRecord *pd = &g_CurrentSetup.pads[P1_SCI_PAD];
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        f32 dx, dz, d;
        if (!facend_chr_live(c) || !c->prop->stan || (s32)c->prop->stan->room != FACEND_ROOM(62)) continue;
        if (c->bodynum != 35 && c->bodynum != BODY_Scientist_1_Male && c->bodynum != BODY_Scientist_2_Female) continue;
        dx = c->prop->pos.x - pd->pos.x; dz = c->prop->pos.z - pd->pos.z; d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = i; }
    }
    if (best >= 0) facend_role_bind(FACEND_ROLE_SCIENTIST, &g_ChrSlots[best], "room-62 lab scientist");
    else printf(P1 ": no live scientist in room 62 - the lab beat will take the What-If path\n");
    (void)s;
}
static s32 parkInShaft(ChrRecord *a);
void facend_p1_arm(void)
{
    ChrRecord *a = chrFindByLiteralId(P1_ALEC_CHR);
    facend_hatch_arm();
    if (getenv("GE_FINP1_DUMP") && getenv("GE_FINP1_DUMP")[0] == '1') facend_p1_dump();
    clearHatchGuards();
    bindScientist();
    if (a && facend_role_bind(FACEND_ROLE_ALEC, a, "stock Alec, out of the tank hall")) {
        Q.alecAi0 = a->ailist; Q.alecFlags0 = (s32)a->chrflags;
        setAi(a, kP1Sleep);
        standStill(a);
        a->chrflags |= CHRFLAG_INVINCIBLE;
        facend_gun_set(a, FACEND_GUN_PP7SIL, 1, "ark_finale: Alec starts with the silenced PP7");   /* Rudi 26.11.: silenced PP7 until the room-65 kills */
        stage(AL_PARKED, "waiting in the room-60 vent shaft");
        parkInShaft(a);
    } else printf(P1 ": stock Alec 0x%x not live - no vent scene\n", P1_ALEC_CHR);
    Q.armed = 1;
    facend_p2_arm();   /* package 2: the room-65 guards nearsighted, the seal owned by the film flow */
}

/* ------------------------------------------------------------------ the climb */
f32 portArkFinaleChrGround(ChrRecord *chr, f32 ground)
{
    f32 drop = 0.0f;
    if (!(Q.climbing || Q.held) || !chr || !Q.armed) return ground;
    if (chr != facend_role_chr(FACEND_ROLE_ALEC)) return ground;
    /* while he waits under the closed grate he sits FACEND_ALEC_HOLD_DROP deeper (his raised PP7 stays under it);
     * the first FACEND_ALEC_HOLD_RAMP ticks of the climb ease him back onto the clip's origin (no pop) */
    if (Q.held) drop = FACEND_ALEC_HOLD_DROP;
    else if (Q.climbTicks < FACEND_ALEC_HOLD_RAMP) { f32 u = (f32)Q.climbTicks / FACEND_ALEC_HOLD_RAMP; drop = FACEND_ALEC_HOLD_DROP * (1.0f - u * u * (3.0f - 2.0f * u)); }
    return Q.climbGround - drop * sc();
}
static f32 animUnit(ChrRecord *c) { f32 u = c->model ? c->model->scale * c->model->anim_translation_scale : 0.0f; return u > 0.0f ? u : 0.1f; }
/* GM-6 (Rudi: "Alec soll bereits im Schacht gespawnt werden"): Alec waits in the shaft from ark_finale on, frozen
 * in the clip's first pose (head 6 cm under the closed grate, the shaft is not drawn while it is closed), so he
 * is there the instant the lid slides aside - no pop-in. The clip then plays from that same frame. */
static void setClipFrame0(ChrRecord *a, ModelAnimation *anim, f32 speed)
{
    chrStopFiring(a);
    modelSetAnimation(a->model, anim, 0, 0.0f, speed, 0.0f);
    portAnimExtStartLoop(a->model, anim);
    a->chrflags &= ~CHRFLAG_02000000;
    a->actiontype = ACT_ANIM;
    a->act_anim.unk02c = 0; a->act_anim.holdLastFrame = 1; a->act_anim.playSfx = 0; a->act_anim.idleOnEnd = 0; a->act_anim.noTranslate = 0;
    a->sleep = 0;
}
static s32 parkInShaft(ChrRecord *a)
{
    f32 cx, cy, cz, fy = 0;
    ModelAnimation *anim = portAnimExtAnim(FACEND_ALEC_CLIMB_ANIM);
    if (!a || !a->model || !facend_hatch_centre(&cx, &cy, &cz)) return 0;
    /* the shaft centre: the clip's palms reach the north / south rims, its knee and feet the west tile */
    if (!placeChr(a, cx, cy, cz)) { printf(P1 ": Alec could not be placed in the shaft (retry)\n"); return 0; }
    tileAt(cx, cy, cz, &fy);
    setsubroty(a->model, atan2f(-1.0f, 0.0f));   /* facing -x: room 61 / the lab */
    Q.climbGround = fy - FACEND_ALEC_CLIMB_LIFT_RAW * animUnit(a);
    Q.climbFloor = fy;
    Q.held = 1; Q.heldTicks = 0; Q.climbPlaced = 1;
    if (anim) setClipFrame0(a, anim, 0.0f);
    printf(P1 ": Alec waits in the shaft at %.1f %.1f (floor %.2f), clip %d frame 0 held, ground %.2f below the floor\n",
           cx, cz, cy, FACEND_ALEC_CLIMB_ANIM, (fy - Q.climbGround) / sc());
    return 1;
}
static void startClimb(ChrRecord *a)
{
    ModelAnimation *anim = portAnimExtAnim(FACEND_ALEC_CLIMB_ANIM);
    if (!Q.climbPlaced && !parkInShaft(a)) { printf(P1 ": no hatch floor - Alec climb skipped\n"); stage(AL_OUT, "no hatch"); Q.climbDone = 1; return; }
    Q.climbing = 1; Q.held = 0; Q.climbTicks = 0;
    if (anim) {
        setClipFrame0(a, anim, FACEND_ALEC_CLIMB_SPEED);   /* the same frame he was held in: no pop */
        Q.climbDur = (s32)((anim->unk04 - 1) / FACEND_ALEC_CLIMB_SPEED + 0.999f);
    } else Q.climbDur = 90;
    printf(P1 ": Alec climb anim %s (id %d, %d ticks) after %d ticks in the shaft, ground %.2f below the floor, prop y %.2f\n", anim ? "on" : "MISSING (lift only)",
           FACEND_ALEC_CLIMB_ANIM, Q.climbDur, Q.heldTicks, (Q.climbFloor - Q.climbGround) / sc(), a->prop->pos.y / sc());
    stage(AL_CLIMB, "hatch sliding clear");
}
static void endClimb(ChrRecord *a, const char *why)
{
    Q.climbing = 0; Q.climbDone = 1;
    if (a) {
        a->chrflags |= CHRFLAG_INIT;
        chrlvMergeKneelToStand(a, 10.0f);
        if (facend_gun_held(a) == FACEND_GUN_NONE) facend_gun_set(a, FACEND_GUN_PP7SIL, 1, "out of the vent: the silenced PP7");
        a->accuracyrating = 100;
    }
    printf(P1 ": Alec out of the vent (%s, %d ticks)\n", why, Q.climbTicks);
    englandStart("Alec out of the shaft");
    stage(AL_OUT, why);
}

void facend_p1_hatch_trigger(void)
{
    if (!Q.armed) return;
    facend_hatch_open("Bond in room 60");
}

void facend_p1_tick_hatch(s32 dt)
{
    ChrRecord *a;
    if (!Q.armed) return;
    facend_hatch_tick(dt);
    englandTick(dt);
    Q.stT += dt;
    a = alecC();
    switch (Q.stage) {
    case AL_PARKED:
        if (!a) {
            if (facend_hatch_state() >= 1 && facend_hatch_slide() >= FACEND_ALEC_CLIMB_START) { printf(P1 ": no live Alec at the hatch - straight on\n"); stage(AL_OUT, "no alec"); Q.climbDone = 1; }
            break;
        }
        if (!Q.climbPlaced) parkInShaft(a);
        else {
            ModelAnimation *an = portAnimExtAnim(FACEND_ALEC_CLIMB_ANIM);
            Q.heldTicks += dt;
            if (a->prop && fabsf(a->prop->pos.y - Q.climbFloor) > 120.0f * sc() && Q.heldRepins < 8) {   /* a stale model root: re-pin into the shaft */
                Q.heldRepins++;
                printf(P1 ": held t %d: Alec y %.2f is off the shaft (floor %.2f) - re-pinned (%d)\n", Q.heldTicks, a->prop->pos.y / sc(), Q.climbFloor / sc(), Q.heldRepins);
                a->prop->pos.y = Q.climbGround + 22.0f * sc();
                setsuboffset(a->model, &a->prop->pos);
                a->chrflags |= CHRFLAG_INIT;
            }
            if (an && a->model && (objecthandlerGetModelAnim(a->model) != an || a->actiontype != ACT_ANIM)) setClipFrame0(a, an, 0.0f);   /* something took him off the held pose */
        }
        if (Q.climbPlaced && facend_hatch_state() >= 1 && facend_hatch_slide() >= FACEND_ALEC_CLIMB_START) startClimb(a);
        break;
    case AL_CLIMB: {
        ModelAnimation *anim = portAnimExtAnim(FACEND_ALEC_CLIMB_ANIM);
        s32 on;
        Q.climbTicks += dt;
        if (!a) { Q.climbing = 0; Q.held = 0; stage(AL_OUT, "alec lost"); Q.climbDone = 1; break; }
        on = anim && a->model && objecthandlerGetModelAnim(a->model) == anim && a->actiontype == ACT_ANIM;
        if (a->prop && fabsf(a->prop->pos.y - Q.climbFloor) > 120.0f * sc() && Q.climbRepins < 4) {   /* a stale model root: re-pin into the shaft */
            Q.climbRepins++;
            printf(P1 ": climb t %d: Alec y %.2f is off the shaft (floor %.2f) - re-pinned (%d)\n", Q.climbTicks, a->prop->pos.y / sc(), Q.climbFloor / sc(), Q.climbRepins);
            a->prop->pos.y = Q.climbGround + 22.0f * sc();
            setsuboffset(a->model, &a->prop->pos);
            a->chrflags |= CHRFLAG_INIT;
        }
        if (Q.climbTicks % 30 < dt)
            printf(P1 ": climb t %d: act %d anim %d frame %.1f, prop y %.2f ground %.2f man %.2f want %.2f, flags %08x, room %d\n", Q.climbTicks, a->actiontype, on,
                   a->model ? modelGetAnimFrame(a->model) : -1.0f, a->prop->pos.y / sc(), a->ground / sc(), a->manground / sc(), Q.climbGround / sc(), (u32)a->chrflags, a->prop->stan ? (s32)a->prop->stan->room : -1);
        if (!anim) {   /* no clip: lift him out over 1.5 s */
            f32 fy = 0; tileAt(a->prop->pos.x / sc(), a->prop->pos.y / sc(), a->prop->pos.z / sc(), &fy);
            Q.climbGround = fy - (1.0f - (f32)Q.climbTicks / Q.climbDur) * 60.0f * sc();
            if (Q.climbTicks >= Q.climbDur) endClimb(a, "lift done");
        } else if (on && modelGetAnimFrame(a->model) >= modelGetAnimEndFrame(a->model) - 0.5f) endClimb(a, "climb clip done");
        else if (!on && Q.climbTicks > 8) endClimb(a, "clip replaced");
        else if (Q.climbTicks > Q.climbDur * 2 + 60) endClimb(a, "TIMEOUT assist");
        break; }
    case AL_OUT:
        if (Q.stT >= 1) facend_set_phase(FACEND_PHASE_ALEC_LAB_SCIENTIST, "Alec out of the vent");   /* GM-21: no beat, he runs */
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------ the lab scientist */
static DoorRecord *door6162(void)
{
    s32 i; f32 best = 1e30f, s = sc();
    if (Q.door6162) return Q.door6162;
    for (i = 0; i < 1400; i++) {
        ObjectRecord *o = setupGetPtrToCommandByIndex(i);
        f32 dx, dz;
        if (!o || o->type != PROPDEF_DOOR || !o->prop || o->prop < g_Props || o->prop >= g_Props + MAX_PROPS) continue;
        dx = o->prop->pos.x / s - P1_DOOR6162_X; dz = o->prop->pos.z / s - P1_DOOR6162_Z;
        if (dx * dx + dz * dz < best) { best = dx * dx + dz * dz; Q.door6162 = (DoorRecord *)o; }
    }
    if (best > 30.0f * 30.0f) Q.door6162 = NULL;
    printf(P1 ": door 61/62 %s (%.1f auth from the expected spot)\n", Q.door6162 ? "found" : "NOT found", sqrtf(best));
    return Q.door6162;
}
static void noteSciDeath(void)
{
    if (Q.sciDeadLogged) return;
    Q.sciDeadLogged = 1;
    if (!Q.sciByAlec) Q.sciByOther = 1;
    printf(P1 ": scientist dead (%s)\n", Q.sciByAlec ? "Alec" : "not Alec - Bond or someone else");
}
void facend_p1_alec_fired(ChrRecord *shooter)
{
    ChrRecord *sci, *a;
    coord3d dir;
    if (!Q.armed || facend_phase() != FACEND_PHASE_ALEC_LAB_SCIENTIST || !shooter) return;
    a = alecC();
    if (shooter != a || Q.stage != AL_SHOOT) return;
    Q.firedCalls++;
    if (!(sci = facend_role_chr(FACEND_ROLE_SCIENTIST))) return;
    if ((shooter->act_attack.attacktype & TARGET_CHR) == 0 || (s32)(u16)shooter->act_attack.entityid != (s32)(u16)sci->chrnum) {
        if (!Q.firedOther++) printf(P1 ": Alec fired at type 0x%x id 0x%x, not the scientist 0x%x\n", (u32)shooter->act_attack.attacktype, (u32)shooter->act_attack.entityid, (u32)(u16)sci->chrnum);
        return;
    }
    Q.sciByAlec = 1;
    if (shooter->actiontype == ACT_ATTACK && shooter->act_attack.unk54 != 0) Q.standShots++;
    if (sci->maxdamage < 1.0f) sci->maxdamage = 8.0f;
    sci->damage = sci->maxdamage;
    dir.x = sci->prop->pos.x - shooter->prop->pos.x; dir.y = 0.0f; dir.z = sci->prop->pos.z - shooter->prop->pos.z;
    printf(P1 ": Alec shoots the scientist (chr 0x%x)\n", (u32)(u16)sci->chrnum);
    handles_shot_actors(sci, HIT_CHEST, &dir, shooter->act_attack.attack_item ? shooter->act_attack.attack_item : ITEM_WPPK, 0);
}
static void beatMe(const char *why)
{
    if (!Q.beatLine && !Q.beatPending) {
        if (Q.engN == 1 || Q.engN == 2) {   /* GM-21: after "For England, Alec." */
            Q.beatPending = 1;
            printf(P1 ": What-If (%s): the line waits for the England exchange\n", why);
            return;
        }
        Q.beatLine = 1;
        topLine(FACEND_LINE_BEAT_ME);
        printf(P1 ": What-If (%s): %s", why, FACEND_LINE_BEAT_ME);
    }
}
void facend_p1_enter_lab(void)
{
    Q.pendingSkip = 0;
    if (!sciLive()) { noteSciDeath(); Q.pendingSkip = 1; }
}
void facend_p1_tick_lab(s32 dt)
{
    ChrRecord *a = alecC(), *sci;
    Q.stT += dt;
    englandTick(dt);
    if (alecKneels(a)) { if (!Q.kneelTicks) printf(P1 ": WARNING: Alec kneels in the lab beat (act %d, stage %s)\n", a->actiontype, kStage[Q.stage]); Q.kneelTicks += dt; }
    if (!sciLive() && !Q.sciDeadLogged) noteSciDeath();
    if (Q.pendingSkip || (Q.sciDeadLogged && !Q.sciByAlec && Q.stage < AL_SHOOT)) {   /* What-If 1: Bond was first */
        beatMe("the scientist was already dead");
        facend_set_phase(FACEND_PHASE_WAIT_DECODER, "what-if: scientist already dead");
        return;
    }
    if (!a) { facend_set_phase(FACEND_PHASE_WAIT_DECODER, "alec lost"); return; }
    if ((Q.stage == AL_STEP_IN || Q.stage == AL_SHOOT) && Q.door6162) {   /* the lab door stays open while he is in it */
        extern s32 g_GlobalTimer;
        if (Q.door6162->openPosition >= 0.99f) Q.door6162->openedTime = (u32)g_GlobalTimer;
        else if (Q.door6162->openstate != DOORSTATE_OPENING) doorActivate(Q.door6162, DOORSTATE_OPENING);
    }
    if (Q.stage == AL_SHOOT && Q.stT % 60 == 0)
        printf(P1 ": shoot t %d: alec act %d aioff %d fired %d (other %d), weapon %d\n", Q.stT, a->actiontype, a->aioffset, Q.firedCalls, Q.firedOther, chrGetEquippedWeaponProp(a, GUNRIGHT) != NULL);
    switch (Q.stage) {
    case AL_OUT:
        runTo(a, P1_DOOR61_X, P1_DOOR61_Z, SPEED_RUN);
        stage(AL_RUN_DOOR, "to door 61/62");
        break;
    case AL_RUN_DOOR: {
        DoorRecord *d = distTo(a, P1_DOOR61_X, P1_DOOR61_Z) < 60.0f ? door6162() : NULL;
        if (d && !Q.doorOpened && d->openstate != DOORSTATE_OPENING && d->openPosition < 0.99f) { doorActivate(d, DOORSTATE_OPENING); Q.doorOpened = 1; printf(P1 ": door 61/62 opens ahead of Alec (%.0f auth)\n", distTo(a, P1_DOOR61_X, P1_DOOR61_Z)); }
        if (distTo(a, P1_DOOR61_X, P1_DOOR61_Z) < 9.0f) {   /* GM-21: on through the open door at a run, no stop */
            if (d && d->openPosition < 0.6f) { standStill(a); faceXZ(a, P1_DOOR6162_X, P1_DOOR6162_Z); stage(AL_OPEN_DOOR, "at door 61/62"); break; }
            runTo(a, P1_DOOR62_X, P1_DOOR62_Z, SPEED_RUN); stage(AL_STEP_IN, "door open: on into the doorway"); break;
        }
        if (a->actiontype != ACT_GOPOS && (Q.repath += dt) > 45) { Q.repath = 0; runTo(a, P1_DOOR61_X, P1_DOOR61_Z, SPEED_RUN); }
        if (Q.stT > 15 * TPS) { Q.labAssist++; printf(P1 ": Alec did not reach door 61/62 in 15 s - placed there (assist)\n"); placeChr(a, P1_DOOR61_X, -6612.0f, P1_DOOR61_Z); standStill(a); stage(AL_OPEN_DOOR, "assist"); }
        break; }
    case AL_OPEN_DOOR: {
        DoorRecord *d = door6162();
        if (d && Q.stT < 3 && d->openstate != DOORSTATE_OPENING && d->openPosition < 0.99f) { doorActivate(d, DOORSTATE_OPENING); Q.doorOpened = 1; printf(P1 ": Alec opens door 61/62\n"); }
        if (!d || d->openPosition > 0.6f || Q.stT > 2 * TPS) { runTo(a, P1_DOOR62_X, P1_DOOR62_Z, SPEED_RUN); stage(AL_STEP_IN, d ? "door open" : "no door record"); }
        break; }
    case AL_STEP_IN:
        if (distTo(a, P1_DOOR62_X, P1_DOOR62_Z) < 8.0f || Q.stT > 3 * TPS) {
            if (Q.stT > 3 * TPS) { Q.labAssist++; printf(P1 ": Alec step into the doorway took > 3 s - placed (assist)\n"); placeChr(a, P1_DOOR62_X, -6612.0f, P1_DOOR62_Z); }
            if ((sci = facend_role_chr(FACEND_ROLE_SCIENTIST))) {   /* GM-21: fire from his feet at once, no kneel */
                f32 sx, sy, sz; authOf(sci, &sx, &sy, &sz); faceXZ(a, sx, sz);
                setAi(a, kP1Sleep);
                standFire(a, sci);
                printf(P1 ": Alec fires at the scientist from the stand (chr 0x%x, %.0f auth, act %d)\n", (u32)(u16)sci->chrnum, distTo(a, sx, sz), a->actiontype);
            } else standStill(a);
            stage(AL_SHOOT, "in the doorway");
        }
        break;
    case AL_SHOOT:
        if (!sciLive()) {
            setAi(a, kP1Sleep);
            if (!Q.shotAt) { Q.shotAt = 1; Q.reactTicks = Q.shootT; printf(P1 ": the scientist is down %d ticks after Alec reached the doorway (%s)\n", Q.shootT, Q.labForced ? "forced" : "a round from the stand"); }
            facend_set_phase(FACEND_PHASE_WAIT_DECODER, Q.sciByAlec ? "Alec shot the scientist" : "scientist down");
            return;
        }
        Q.shootT += dt;
        if ((sci = facend_role_chr(FACEND_ROLE_SCIENTIST))) { f32 sx, sy, sz; authOf(sci, &sx, &sy, &sz); if (a->actiontype != ACT_ATTACK) faceXZ(a, sx, sz); standFire(a, sci); }
        if (Q.stT > FACEND_P1_SHOT_WAIT) {   /* GM-21: no round from the stand in time: the shot is forced (logged) */
            sci = facend_role_chr(FACEND_ROLE_SCIENTIST);
            Q.labForced++;
            printf(P1 ": Alec had no round on the scientist in %d ticks - forced shot (fallback)\n", Q.shootT);
            if (sci) {
                coord3d dir; dir.x = sci->prop->pos.x - a->prop->pos.x; dir.y = 0; dir.z = sci->prop->pos.z - a->prop->pos.z;
                Q.sciByAlec = 1;
                if (sci->maxdamage < 1.0f) sci->maxdamage = 8.0f;
                sci->damage = sci->maxdamage;
                handles_shot_actors(sci, HIT_CHEST, &dir, ITEM_WPPK, 0);
            }
            Q.stT = FACEND_P1_SHOT_WAIT - 30;   /* re-check */
        }
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------ waiting at the decoder door */
void facend_p1_enter_wait(void)
{
    ChrRecord *a = alecC();
    if (!a) return;
    setAi(a, kP1Sleep);
    chrStopFiring(a);   /* GM-21: straight from the stand into the run - no kneel-to-stand merge */
    if (!runTo(a, P1_WAIT_X, P1_WAIT_Z, SPEED_RUN)) standStill(a);
    Q.ranOff = 0; Q.runOffTicks = 0;
    stage(AL_RUN_WAIT, "back to the decoder door 61/68");
}
void facend_p1_tick_wait(s32 dt)
{
    ChrRecord *a = alecC();
    Q.stT += dt;
    englandTick(dt);
    if (!a) return;
    if (Q.stage == AL_RUN_WAIT && !Q.ranOff) {   /* GM-21: how fast he is off after the shot, never via a kneel */
        if (alecKneels(a)) { if (!Q.kneelTicks) printf(P1 ": WARNING: Alec kneels after the lab shot (act %d)\n", a->actiontype); Q.kneelTicks += dt; }
        if (a->actiontype == ACT_GOPOS || a->actiontype == ACT_RUNPOS) { Q.ranOff = 1; printf(P1 ": Alec runs off %d ticks after the lab shot (act %d)\n", Q.runOffTicks, a->actiontype); }
        else Q.runOffTicks += dt;
    }
    if (Q.stage == AL_HANDED) { facend_p2_wait_tick(a, dt); return; }
    if (facend_p2_wait_tick(a, dt)) {   /* Bond opened the decoder door: package 2 takes Alec in (FINALE_SPEC 2.1) */
        if (Q.stage != AL_HANDED) { Q.handedBack = 1; stage(AL_HANDED, "decoder door open: package 2 drives Alec"); }
        return;
    }
    switch (Q.stage) {
    case AL_RUN_WAIT:
        if (distTo(a, P1_WAIT_X, P1_WAIT_Z) < 8.0f) { standStill(a); Q.waitReached = 1; stage(AL_WAIT, "at the decoder door"); break; }
        if (a->actiontype != ACT_GOPOS && (Q.repath += dt) > 45) { Q.repath = 0; runTo(a, P1_WAIT_X, P1_WAIT_Z, SPEED_RUN); }
        if (Q.stT > 15 * TPS) { Q.labAssist++; printf(P1 ": Alec did not reach the decoder door in 15 s - placed there (assist)\n"); placeChr(a, P1_WAIT_X, -6612.0f, P1_WAIT_Z); standStill(a); Q.waitReached = 1; stage(AL_WAIT, "assist"); }
        break;
    case AL_WAIT:
        Q.waitTicks += dt;
        if (g_CurrentPlayer && g_CurrentPlayer->prop) { f32 s = sc(); faceXZ(a, g_CurrentPlayer->prop->pos.x / s, g_CurrentPlayer->prop->pos.z / s); }
        if (Q.waitTicks % 60 < dt) printf(P1 ": wait t %d: alec act %d at %.1f %.1f, %.1f from the spot\n", Q.waitTicks, a->actiontype, a->prop->pos.x / sc(), a->prop->pos.z / sc(), distTo(a, P1_WAIT_X, P1_WAIT_Z));
        if (distTo(a, P1_WAIT_X, P1_WAIT_Z) > 10.0f) {   /* pushed / drifted off the door: back to it */
            printf(P1 ": Alec %.1f off the wait spot (act %d) - back to it\n", distTo(a, P1_WAIT_X, P1_WAIT_Z), a->actiontype);
            standStill(a); runTo(a, P1_WAIT_X, P1_WAIT_Z, SPEED_WALK);
            stage(AL_RUN_WAIT, "back to the wait spot");
            break;
        }
        if (a->actiontype != ACT_STAND && a->actiontype != ACT_ANIM) standStill(a);
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------ test / info */
s32 facend_p1_test_bond_kills_scientist(void)
{
    ChrRecord *sci = facend_role_chr(FACEND_ROLE_SCIENTIST);
    coord3d dir;
    dir.x = 1.0f; dir.y = 0.0f; dir.z = 0.0f;
    if (!sci) return 0;
    if (sci->maxdamage < 1.0f) sci->maxdamage = 8.0f;
    sci->damage = sci->maxdamage;
    printf(P1 ": TEST: the scientist is shot by Bond (player-attributed hit)\n");
    handles_shot_actors(sci, HIT_CHEST, &dir, ITEM_WPPK, 1);
    return 1;
}
void facend_p1_info(FacendP1Info *o)
{
    ChrRecord *a = alecC();
    if (!o) return;
    memset(o, 0, sizeof *o);
    o->armed = Q.armed; o->guardsCleared = Q.guardsCleared; o->alecStage = Q.stage; o->climbing = Q.climbing; o->climbDone = Q.climbDone; o->climbTicks = Q.climbTicks;
    o->sciBound = facend_role_chr(FACEND_ROLE_SCIENTIST) != NULL; o->sciDead = Q.sciDeadLogged; o->sciByAlec = Q.sciByAlec; o->sciByOther = Q.sciByOther;
    o->beatLine = Q.beatLine; o->labAssist = Q.labAssist; o->labForced = Q.labForced; o->doorOpened = Q.doorOpened;
    o->waitReached = Q.waitReached; o->waitTicks = Q.waitTicks; o->handedBack = Q.handedBack;
    o->kneelTicks = Q.kneelTicks; o->standShots = Q.standShots; o->reactTicks = Q.shotAt ? Q.reactTicks : -1; o->runOffTicks = Q.ranOff ? Q.runOffTicks : -1;
    o->engN = Q.engN; o->engAt[0] = Q.engAt[0]; o->engAt[1] = Q.engAt[1]; o->beatPending = Q.beatPending;
    o->engShown[0] = Q.engShown[0]; o->engShown[1] = Q.engShown[1];
    o->waitX = P1_WAIT_X; o->waitZ = P1_WAIT_Z; o->alecRoom = -1;
    if (a) { authOf(a, &o->alecX, &o->alecY, &o->alecZ); o->alecRoom = a->prop->stan ? (s32)a->prop->stan->room : -1; o->alecWaitDist = distTo(a, P1_WAIT_X, P1_WAIT_Z); }
}

static s32 listIdOf(const AIRecord *list)
{
    s32 i;
    if (!list || !g_CurrentSetup.ailists) return -1;
    for (i = 0; g_CurrentSetup.ailists[i].ailist; i++) if (g_CurrentSetup.ailists[i].ailist == list) return (s32)g_CurrentSetup.ailists[i].ID;
    return -1;
}
void facend_p1_dump(void)
{
    f32 s = sc();
    s32 i;
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        if (!c->model || !c->prop) continue;
        printf(P1 ": dump chr slot %d num 0x%x body %d head %d room %d pos %.1f %.1f %.1f ai 0x%x act %d dead %d\n", i, (u32)(u16)c->chrnum, c->bodynum, c->headnum,
               c->prop->stan ? (s32)c->prop->stan->room : -1, c->prop->pos.x / s, c->prop->pos.y / s, c->prop->pos.z / s, listIdOf(c->ailist), c->actiontype, chrIsDead(c));
    }
    for (i = 367; i < 367 + 311; i++) {
        PadRecord *pd = &g_CurrentSetup.pads[i];
        s32 r = pd->stan ? (s32)pd->stan->room : -1;
        if (r < FACEND_ROOM(54) || r > FACEND_ROOM(70)) continue;
        printf(P1 ": dump pad %d (stock %d) room %d (fac %d) pos %.1f %.1f %.1f\n", i, i - 367, r, r - 136, pd->pos.x / s, pd->pos.y / s, pd->pos.z / s);
    }
}
