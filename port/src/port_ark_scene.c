/* Arkhangelsk v0.2.7: in-engine Facility film scene.
 * Runtime hooks only; the ROM is not touched. Cart, barrel rack and fuse are
 * kitbashed from stock props. Ourumov uses the stock one-handed pistol
 * animations already played for him in Silo / Frigate / Depot / Train. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "game/stan.h"
#include "game/chrai.h"
#include "game/chr.h"
#include "game/model.h"
#include "game/player.h"
#include "game/bondview.h"
#include "game/bondinv.h"
#include "game/initanitable.h"
#include "game/chrobjdata.h"
#include "game/matrixmath.h"
#include "game/propobj.h"
#include "memp.h"
#include "port_animext.h"
#include "port_animloop.h"
#include "port_ark_scene.h"

extern s32 portArkLive(void);
extern s32 portArkPart(s32 room);
extern f32 get_room_data_float2(void);
extern s32 g_ClockTimer;
extern s32 modelLoad(s32 modelid);
extern void init_trigger_toxic_gas_effect(coord3d *source);
extern PropRecord *chrSpawnAtCoord(s32 bodynum, s32 headnum, coord3d *pos, StandTile *stan, f32 angle, AIListRecord *ailist, s32 spawnflags);
extern void chrDetectRooms(ChrRecord *self);
extern void chrStopFiring(ChrRecord *self);
extern void hudmsgTopShow(char *text);
extern s32 objIsHealthy(ObjectRecord *obj);
extern void modelSetScale(Model *model, f32 scale);
extern f32 modelGetAnimEndFrame(Model *model);
extern f32 modelGetAnimFrame(Model *model);
extern ModelAnimation *objecthandlerGetModelAnim(Model *model);

#define ARK "ge: ark scene"
#define TPS 60
#define SC() get_room_data_float2()

/* Hall floor (authored / host units), same space as arkcheck placeAt. */
#define HALL_Y     (-6725.6f)
#define CART_X     1920.0f
#define CART_Z     (-900.0f)
#define ALEC_X     1850.0f
#define ALEC_Z     (-1080.0f)
#define OURU_X     1850.0f
#define OURU_Z     (-1120.0f)
#define SHOOT_X    1900.0f
#define SHOOT_Z    (-1040.0f)
#define RACK_X     1780.0f
#define RACK_Z     (-1080.0f)
#define FUSE_Y     (-6580.0f)
#define DOOR_X     1835.7f
#define DOOR_Z     (-1269.3f)
#define BELT_X     1565.7f
#define BELT_Z     (-1269.0f)
#define COVER_R    90.0f

/* Stock Ourumov pistol set (Silo / Frigate / Depot / Train AI PlayAnimation).
 * Statue AI 1042 (body 10) is dialogue/walk and does not itself play these;
 * the one-handed officer set is what those scenes use for his pistol work. */
#define ANIM_OURU_STAND   ANIM_step_foward_and_hold_one_handed_weapon /* 105: dest/depo 0x6900 */
#define ANIM_OURU_AIM     ANIM_aim_one_handed_weapon_left_right       /* 100: train 0x6400 */
#define ANIM_OURU_SHOOT   ANIM_fire_standing_one_handed_weapon        /* 66 */
#define ANIM_OURU_DRAW    ANIM_draw_one_handed_weapon_and_look_around /* 98: silo 0x6200 */

enum {
    SC_OFF, SC_WAIT_MINES, SC_MINES_DONE, SC_CAUGHT, SC_ALEC_SHOT,
    SC_DETONATED, SC_FUSE, SC_LANDED, SC_DONE, SC_FAIL
};

static u8 kSceneAi[] = { label(0x00) ai_sleep goto_first(0x00) ai_list_end };

/* 12 gas tanks, plan positions (host). */
static const f32 kTank[ARKSC_NTANK][2] = {
    { 2061.4f,  -797.9f }, { 2135.8f,  -797.9f },
    { 2061.4f,  -871.9f }, { 2135.8f,  -871.9f },
    { 2061.4f,  -959.0f }, { 2135.8f,  -959.0f },
    { 2061.4f, -1032.8f }, { 2135.8f, -1032.8f },
    { 2061.4f, -1120.5f }, { 2135.8f, -1120.5f },
    { 2061.4f, -1195.5f }, { 2135.8f, -1195.5f }
};
static const f32 kRing[ARKSC_NRING][2] = {
    { 1780.0f, -1050.0f }, { 1920.0f, -1050.0f },
    { 1780.0f, -1140.0f }, { 1920.0f, -1140.0f }
};

static struct {
    s32 phase, ticks, ev, failed, inited, props, chrs, locked;
    s32 mined[ARKSC_NTANK], nMined, plantedViaTest;
    s32 hostile, fuseIgnored, countN;
    char fail[64];
    ChrRecord *ouru, *alec, *shooter, *ring[ARKSC_NRING];
    ObjectRecord *cart[6], *rack, *fuse, *barrel[ARKSC_NBARREL];
    f32 barrel0[ARKSC_NBARREL][3], barrel1[ARKSC_NBARREL][3];
    s32 barrelT;
} S;

static void evlog(s32 bit, const char *name)
{
    if (S.ev & bit) return;
    S.ev |= bit;
    printf(ARK ": ark_scene_%s\n", name);
}

static void fail(const char *name, const char *why)
{
    if (S.failed) return;
    S.failed = 1;
    S.phase = SC_FAIL;
    snprintf(S.fail, sizeof S.fail, "ark_scene_fail_%s", name);
    printf(ARK ": %s (%s)\n", S.fail, why ? why : "");
    hudmsgTopShow(S.fail);
}

/* event bits, same order as the plan's ark_scene_* list */
enum {
    EV_MINES_DONE = 1 << 0,
    EV_ALEC_CAUGHT = 1 << 1,
    EV_GUARD_SHOT = 1 << 2,
    EV_OURUMOV_KILLS = 1 << 3,
    EV_COUNTDOWN_START = 1 << 4,
    EV_COUNTDOWN_3 = 1 << 5,
    EV_COUNTDOWN_2 = 1 << 6,
    EV_COUNTDOWN_1 = 1 << 7,
    EV_ALEC_SHOT = 1 << 8,
    EV_MINE_DETONATED = 1 << 9,
    EV_GUARDS_LOOK = 1 << 10,
    EV_FUSE_HIT = 1 << 11,
    EV_BARRELS_LANDED = 1 << 12,
    EV_BELT_OPEN = 1 << 13,
    EV_DOOR_OPEN = 1 << 14,
    EV_GUARDS_HOSTILE = 1 << 15
};

static const struct { const char *n; s32 b; } kEv[] = {
    { "mines_done", EV_MINES_DONE },
    { "alec_caught", EV_ALEC_CAUGHT },
    { "guard_shot", EV_GUARD_SHOT },
    { "ourumov_kills_guard", EV_OURUMOV_KILLS },
    { "countdown_start", EV_COUNTDOWN_START },
    { "countdown_n", EV_COUNTDOWN_3 }, /* any of 3/2/1 */
    { "alec_shot", EV_ALEC_SHOT },
    { "mine_detonated", EV_MINE_DETONATED },
    { "guards_look_around", EV_GUARDS_LOOK },
    { "fuse_hit", EV_FUSE_HIT },
    { "barrels_landed", EV_BARRELS_LANDED },
    { "belt_open", EV_BELT_OPEN },
    { "door_open", EV_DOOR_OPEN },
    { "guards_hostile", EV_GUARDS_HOSTILE },
    { NULL, 0 }
};

s32 portArkSceneHasEvent(const char *name)
{
    s32 i;
    if (!name) return 0;
    if (!strcmp(name, "countdown_n"))
        return (S.ev & (EV_COUNTDOWN_3 | EV_COUNTDOWN_2 | EV_COUNTDOWN_1)) != 0;
    for (i = 0; kEv[i].n; i++) if (!strcmp(name, kEv[i].n)) return (S.ev & kEv[i].b) != 0;
    return 0;
}
s32 portArkSceneFailed(void) { return S.failed; }
const char *portArkSceneLastFail(void) { return S.failed ? S.fail : ""; }
s32 portArkSceneAlecCaught(void) { return (S.ev & EV_ALEC_CAUGHT) != 0; }
s32 portArkSceneDoorsLocked(void) { return S.locked; }
s32 portArkScenePhase(void) { return S.phase; }

static ModelAnimation *stockAnim(s32 id)
{
    /* After initanitable relocates the table, animation_table_ptrs1[id] is already
     * a ModelAnimation* (chraction.c, chr.c, front.c). It is not a byte offset. */
    if (id < 0 || id >= ANIM_MAX) return NULL;
    if (animation_table_ptrs1[id] == 0 || animation_table_ptrs1[id] == 1) return NULL;
    return (ModelAnimation *)animation_table_ptrs1[id];
}

static void playAnim(ChrRecord *c, s32 id, s32 loop, f32 speed)
{
    ModelAnimation *a;
    if (!c || !c->model) return;
    a = stockAnim(id);
    if (!a) return;
    chrStopFiring(c);
    modelSetAnimation(c->model, a, 0, 0.0f, speed, 16.0f);
    if (loop) portAnimExtStartLoop(c->model, a);
    c->chrflags &= ~CHRFLAG_02000000;
    c->actiontype = ACT_ANIM;
    c->act_anim.unk02c = 0;
    c->act_anim.holdLastFrame = loop ? 1 : 1;
    c->act_anim.playSfx = 0;
    c->act_anim.idleOnEnd = 0;
    c->act_anim.noTranslate = 1;
    c->sleep = 0;
}

static void faceYaw(ChrRecord *c, f32 yaw)
{
    if (c && c->model) setsubroty(c->model, yaw);
}

static void faceAt(ChrRecord *c, f32 x, f32 z)
{
    f32 s, dx, dz, yaw;
    if (!c || !c->prop) return;
    s = SC();
    dx = x - c->prop->pos.x / s;
    dz = z - c->prop->pos.z / s;
    yaw = atan2f(dx, dz);
    faceYaw(c, yaw);
}

static void bondAuth(f32 o[3])
{
    PropRecord *p = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    f32 s = SC();
    if (!p) { o[0] = o[1] = o[2] = 0; return; }
    o[0] = p->pos.x / s;
    o[1] = g_CurrentPlayer->field_70 / s;
    o[2] = p->pos.z / s;
}

static s32 nearXZ(f32 x, f32 z, f32 px, f32 pz, f32 r)
{
    f32 dx = x - px, dz = z - pz;
    return dx * dx + dz * dz <= r * r;
}

static StandTile *tileAt(f32 x, f32 y, f32 z, f32 *fy)
{
    coord3d q; f32 s = SC(), out = 0;
    q.x = x * s; q.y = y * s; q.z = z * s;
    return stanFindTileBelowPos(&q, NULL, fy ? fy : &out);
}

static ChrRecord *spawnChr(s32 body, s32 chrnum, f32 x, f32 z, f32 yaw, s32 pad)
{
    f32 s = SC(), fy = 0;
    StandTile *t;
    coord3d pos;
    PropRecord *np;
    ChrRecord *c;
    t = tileAt(x, HALL_Y + 40.0f, z, &fy);
    if (!t) {
        printf(ARK ": no floor for pad %d at %.0f %.0f\n", pad, x, z);
        return NULL;
    }
    pos.x = x * s;
    pos.y = fy;
    pos.z = z * s;
    np = chrSpawnAtCoord(body, -1, &pos, t, yaw, (AIListRecord *)kSceneAi, 0x10);
    if (!np || !np->chr) {
        printf(ARK ": chrSpawn pad %d body %d failed\n", pad, body);
        return NULL;
    }
    c = np->chr;
    c->chrnum = (s16)chrnum;
    chrDetectRooms(c);
    faceYaw(c, yaw);
    printf(ARK ": spawned body %d chr 0x%02x pad %d at %.0f %.0f room %d\n",
           body, chrnum, pad, x, z, t->room);
    return c;
}

static void armChr(ChrRecord *c, s32 propid, s32 item)
{
    if (!c) return;
    chrGiveWeapon(c, propid, item, 0);
}

static ObjectRecord *spawnObj(s32 propid, f32 x, f32 y, f32 z, f32 yaw, s32 pad, s32 shootable)
{
    ObjectRecord *obj;
    PropRecord *p;
    StandTile *t;
    coord3d pos;
    Mtxf mtx;
    f32 s = SC(), fy = 0;
    if (propid < 0 || propid >= 340) return NULL;
    modelLoad(propid);
    if (!PitemZ_entries[propid].header) {
        printf(ARK ": no model for prop %d (pad %d)\n", propid, pad);
        return NULL;
    }
    obj = (ObjectRecord *)mempAllocBytesInBank(sizeof(ObjectRecord), MEMPOOL_STAGE);
    if (!obj) return NULL;
    memset(obj, 0, sizeof *obj);
    obj->type = PROPDEF_PROP;
    obj->obj = (s16)propid;
    obj->pad = (s16)pad;
    obj->flags = PROPFLAG_00000100 | PROPFLAG_ENABLED;
    if (!shootable) obj->flags2 = PROPFLAG2_00000004; /* treat as not a normal pickup */
    obj->maxdamage = shootable ? 1.0f : 9999.0f;
    obj->damage = 0.0f;
    p = objInitWithAutoModel(obj);
    if (!p) {
        printf(ARK ": objInit failed prop %d pad %d\n", propid, pad);
        return NULL;
    }
    t = tileAt(x, HALL_Y + 80.0f, z, &fy);
    pos.x = x * s;
    pos.y = y * s;
    pos.z = z * s;
    if (!t) t = tileAt(x, HALL_Y + 40.0f, z, &fy);
    memset(&mtx, 0, sizeof mtx);
    matrix_4x4_set_identity(&mtx);
    matrix_4x4_set_rotation_around_y(yaw, &mtx);
    objChangeShading(obj, &pos, &mtx, t);
    chrpropActivateThisFrame(p);
    chrpropEnable(p);
    return obj;
}

static void moveObj(ObjectRecord *obj, f32 x, f32 y, f32 z)
{
    f32 s = SC();
    coord3d pos;
    Mtxf mtx;
    StandTile *t;
    f32 fy = 0;
    if (!obj || !obj->prop) return;
    pos.x = x * s; pos.y = y * s; pos.z = z * s;
    t = obj->prop->stan;
    if (!t) t = tileAt(x, y + 40.0f, z, &fy);
    memset(&mtx, 0, sizeof mtx);
    matrix_4x4_set_identity(&mtx);
    matrix_4x4_copy(&obj->mtx, &mtx);
    objChangeShading(obj, &pos, &mtx, t);
}

static void spawnProps(void)
{
    s32 i;
    if (S.props) return;
    S.props = 1;
    /* Cart: wooden table frame + gas barrels. */
    S.cart[0] = spawnObj(PROP_WOODEN_TABLE1, CART_X, HALL_Y + 8.0f, CART_Z, 0.0f, ARKSC_PAD_CART, 0);
    S.cart[1] = spawnObj(PROP_GASBARREL, CART_X - 12.0f, HALL_Y + 20.0f, CART_Z - 8.0f, 0.2f, ARKSC_PAD_CART, 0);
    S.cart[2] = spawnObj(PROP_GASBARREL, CART_X + 12.0f, HALL_Y + 20.0f, CART_Z - 8.0f, -0.2f, ARKSC_PAD_CART, 0);
    S.cart[3] = spawnObj(PROP_GASBARRELS, CART_X, HALL_Y + 20.0f, CART_Z + 14.0f, 1.57f, ARKSC_PAD_CART, 0);
    /* Rack: missile rack + oil drums that will fall. */
    S.rack = spawnObj(PROP_MISSILE_RACK, RACK_X, HALL_Y + 10.0f, RACK_Z, 1.57f, ARKSC_PAD_RACK, 0);
    for (i = 0; i < ARKSC_NBARREL; i++) {
        f32 x = RACK_X + (i % 2) * 18.0f - 9.0f;
        f32 y = HALL_Y + 80.0f + (i / 2) * 30.0f;
        f32 z = RACK_Z + (i / 2) * 16.0f - 8.0f;
        S.barrel[i] = spawnObj(PROP_OIL_DRUM1 + (i % 3), x, y, z, 0.1f * i, ARKSC_PAD_RACK, 0);
        S.barrel0[i][0] = x; S.barrel0[i][1] = y; S.barrel0[i][2] = z;
        /* land on the ring (short curve onto the guards) */
        S.barrel1[i][0] = kRing[i][0];
        S.barrel1[i][1] = HALL_Y + 12.0f;
        S.barrel1[i][2] = kRing[i][1];
    }
    /* Shootable fuse / bracket: a hatch bolt, own tag (pad 866), not a barrel. */
    S.fuse = spawnObj(PROP_HATCHBOLT, RACK_X, FUSE_Y, RACK_Z, 0.0f, ARKSC_PAD_FUSE, 1);
    if (S.fuse) {
        S.fuse->maxdamage = 1.0f;
        S.fuse->damage = 0.0f;
        S.fuse->flags2 &= ~PROPFLAG2_00000004;
        printf(ARK ": fuse/bracket tagged pad %d at %.0f %.0f %.0f\n", ARKSC_PAD_FUSE, RACK_X, FUSE_Y, RACK_Z);
    }
    printf(ARK ": kitbash cart + rack placed (stock table/barrels + rack/drums + hatch-bolt fuse)\n");
}

static void spawnCast(void)
{
    s32 i;
    f32 yawN = 0.0f; /* face +Z (north, toward the cart) */
    if (S.chrs) return;
    S.chrs = 1;
    S.ouru = spawnChr(BODY_Ourumov, ARKSC_CHR_OURUMOV, OURU_X, OURU_Z, yawN, ARKSC_PAD_OURUMOV);
    S.alec = spawnChr(BODY_Trevelyan_006, ARKSC_CHR_ALEC, ALEC_X, ALEC_Z, 3.14159f, ARKSC_PAD_ALEC); /* face Ourumov (south) */
    S.shooter = spawnChr(BODY_Russian_Infantry, ARKSC_CHR_SHOOTER, SHOOT_X, SHOOT_Z,
                         atan2f(CART_X - SHOOT_X, CART_Z - SHOOT_Z), ARKSC_PAD_SHOOTER);
    for (i = 0; i < ARKSC_NRING; i++) {
        f32 yaw = atan2f(OURU_X - kRing[i][0], OURU_Z - kRing[i][1]);
        S.ring[i] = spawnChr(i & 1 ? BODY_Russian_Soldier : BODY_Russian_Infantry,
                             ARKSC_CHR_RING0 + i, kRing[i][0], kRing[i][1], yaw, ARKSC_PAD_RING0 + i);
        if (S.ring[i]) playAnim(S.ring[i], ANIM_idle, 1, 0.5f);
    }
    armChr(S.ouru, PROP_CHRTT33, ITEM_TT33);
    armChr(S.shooter, PROP_CHRKALASH, ITEM_AK47);
    for (i = 0; i < ARKSC_NRING; i++) if (S.ring[i]) armChr(S.ring[i], PROP_CHRKALASH, ITEM_AK47);
    if (S.ouru) {
        playAnim(S.ouru, ANIM_OURU_DRAW, 0, 0.5f);
        faceAt(S.ouru, ALEC_X, ALEC_Z);
    }
    if (S.alec) playAnim(S.alec, ANIM_surrendering_armed, 1, 0.5f);
    if (S.shooter) playAnim(S.shooter, ANIM_idle, 1, 0.5f);
    printf(ARK ": cast on pads %d-%d (Ourumov, Alec, shooter, %d ring guards)\n",
           ARKSC_PAD_OURUMOV, ARKSC_PAD_RING0 + ARKSC_NRING - 1, ARKSC_NRING);
}

static void holdOurumovAim(void)
{
    if (S.ouru) {
        playAnim(S.ouru, ANIM_OURU_STAND, 1, 0.5f);
        faceAt(S.ouru, ALEC_X, ALEC_Z);
    }
}

static void killChr(ChrRecord *c, s32 anim)
{
    if (!c) return;
    playAnim(c, anim, 0, 0.5f);
    c->actiontype = ACT_DIE;
    c->damage = c->maxdamage;
    c->chrflags |= CHRFLAG_INVINCIBLE; /* body not re-killable */
}

static s32 chrHurt(ChrRecord *c)
{
    if (!c) return 0;
    if (c->chrflags & CHRFLAG_WAS_DAMAGED) return 1;
    if (c->maxdamage > 0.0f && c->damage >= c->maxdamage) return 1;
    if (c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD) return 1;
    return 0;
}

static void clearHurt(ChrRecord *c)
{
    if (c) c->chrflags &= ~CHRFLAG_WAS_DAMAGED;
}

static s32 countMines(void)
{
    PropRecord *p;
    s32 i, n = S.plantedViaTest;
    f32 s = SC();
    if (S.plantedViaTest >= ARKSC_MIN_MINES) return S.plantedViaTest;
    for (p = g_ActivePropsHead; p; p = p->next) {
        WeaponObjRecord *w;
        f32 x, z;
        if (!p->obj) continue;
        if (p->type != PROP_TYPE_WEAPON && p->type != PROP_TYPE_OBJ) continue;
        w = (WeaponObjRecord *)p->obj;
        if (w->weaponnum != ITEM_REMOTEMINE && w->weaponnum != ITEM_TIMEDMINE && w->weaponnum != ITEM_PROXIMITYMINE)
            continue;
        x = p->pos.x / s; z = p->pos.z / s;
        for (i = 0; i < ARKSC_NTANK; i++) {
            if (S.mined[i]) continue;
            if (nearXZ(x, z, kTank[i][0], kTank[i][1], 70.0f)) {
                if (w->weaponnum == ITEM_TIMEDMINE && S.phase < SC_ALEC_SHOT && S.phase >= SC_WAIT_MINES) {
                    /* a timed mine on a tank is the early-explosion fail once it goes */
                    if (w->timer >= 0 && w->timer < 20) fail("timed_mine", "timed mine on a tank expired early");
                }
                S.mined[i] = w->weaponnum;
                n++;
            }
        }
    }
    if (n > S.nMined) S.nMined = n;
    return S.nMined;
}

static void detonateMines(void)
{
    s32 i;
    coord3d src;
    f32 s = SC();
    evlog(EV_MINE_DETONATED, "mine_detonated");
    /* Release gas from the first mined tank (or tank 0). */
    for (i = 0; i < ARKSC_NTANK; i++) if (S.mined[i] || i == 0) {
        src.x = kTank[i][0] * s;
        src.y = HALL_Y * s;
        src.z = kTank[i][1] * s;
        init_trigger_toxic_gas_effect(&src);
        break;
    }
    S.ticks = 0;
    S.phase = SC_DETONATED;
}

static void hitFuse(void)
{
    evlog(EV_FUSE_HIT, "fuse_hit");
    S.ticks = 0;
    S.barrelT = 0;
    S.phase = SC_FUSE;
}

static void openExits(void)
{
    evlog(EV_BARRELS_LANDED, "barrels_landed");
    evlog(EV_BELT_OPEN, "belt_open");
    evlog(EV_DOOR_OPEN, "door_open");
    S.locked = 0;
    S.phase = SC_LANDED;
    hudmsgTopShow("The door and conveyor are open.");
}

static void startCaught(void)
{
    evlog(EV_ALEC_CAUGHT, "alec_caught");
    spawnCast();
    holdOurumovAim();
    S.locked = 1;
    S.ticks = 0;
    S.phase = SC_CAUGHT;
    hudmsgTopShow("Get to cover!");
    printf(ARK ": doors and belt locked until barrels_landed; Facility X requested at alec_caught\n");
}

static void tickBarrels(s32 dt)
{
    s32 i;
    f32 u, e;
    S.barrelT += dt;
    u = S.barrelT / (1.5f * TPS);
    if (u > 1.0f) u = 1.0f;
    e = u * u * (3.0f - 2.0f * u); /* smoothstep */
    for (i = 0; i < ARKSC_NBARREL; i++) {
        f32 x = S.barrel0[i][0] + (S.barrel1[i][0] - S.barrel0[i][0]) * e;
        f32 y = S.barrel0[i][1] + (S.barrel1[i][1] - S.barrel0[i][1]) * e;
        f32 z = S.barrel0[i][2] + (S.barrel1[i][2] - S.barrel0[i][2]) * e;
        /* slight drop arc */
        y += 40.0f * 4.0f * u * (1.0f - u);
        moveObj(S.barrel[i], x, y, z);
    }
    if (u >= 1.0f) {
        for (i = 0; i < ARKSC_NRING; i++) if (S.ring[i]) killChr(S.ring[i], ANIM_death_head);
        openExits();
    }
}

static void lockBeltAndCover(void)
{
    f32 b[3];
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop) return;
    bondAuth(b);
    /* Belt mouth: push back while locked. */
    if (S.locked && b[0] < 1680.0f && b[2] < -1240.0f) {
        f32 s = SC(), fy = 0;
        StandTile *t = tileAt(BELT_X + 20.0f, HALL_Y + 40.0f, -1220.0f, &fy);
        coord3d eye;
        if (t) {
            eye.x = (BELT_X + 20.0f) * s;
            eye.y = fy + g_CurrentPlayer->eyeheight;
            eye.z = (-1220.0f) * s;
            change_player_pos_to_target(&g_CurrentPlayer->field_488, &eye, t);
            g_CurrentPlayer->prop->pos = eye;
            g_CurrentPlayer->prop->stan = t;
            g_CurrentPlayer->field_70 = fy;
        }
    }
}

static void checkFails(void)
{
    s32 i;
    f32 b[3];
    if (S.failed || S.phase == SC_OFF || S.phase == SC_WAIT_MINES) return;
    if (S.phase < SC_ALEC_SHOT) {
        if (chrHurt(S.ouru) || chrHurt(S.alec)) fail("early_shot", "Ourumov or Alec was shot before alec_shot");
        if (S.shooter && chrHurt(S.shooter) && !(S.ev & EV_OURUMOV_KILLS))
            fail("kill_guard", "the designated guard was killed before Ourumov shot him");
    }
    if (S.phase == SC_CAUGHT && S.ticks > 3 * TPS && !S.failed) {
        static s32 wasIn;
        bondAuth(b);
        if (nearXZ(b[0], b[2], CART_X, CART_Z, COVER_R)) wasIn = 1;
        if (!wasIn) fail("miss_cover", "did not reach the cart in 3 seconds");
        else if (!nearXZ(b[0], b[2], CART_X, CART_Z, COVER_R + 15.0f))
            fail("leave_cover", "left cover before alec_shot");
    }
    if (g_CurrentPlayer && (g_CurrentPlayer->bonddead || g_CurrentPlayer->bondhealth <= 0.0f) && S.phase < SC_DONE)
        fail("player_death", "Bond died during the scene");
    (void)i;
}

static void tickCaught(s32 dt)
{
    f32 sec;
    static char buf[8];
    S.ticks += dt;
    sec = S.ticks / (f32)TPS;
    /* After draw finishes, hold the pistol on Alec. */
    if (S.ouru && S.ticks > 30 && S.ticks < 40) holdOurumovAim();
    if (sec >= 4.0f && !(S.ev & EV_GUARD_SHOT)) {
        evlog(EV_GUARD_SHOT, "guard_shot");
        if (S.shooter) {
            playAnim(S.shooter, ANIM_fire_standing, 0, 0.5f);
            faceAt(S.shooter, CART_X, CART_Z);
        }
    }
    if (sec >= 6.5f && !(S.ev & EV_OURUMOV_KILLS)) {
        evlog(EV_OURUMOV_KILLS, "ourumov_kills_guard");
        if (S.ouru) {
            playAnim(S.ouru, ANIM_OURU_SHOOT, 0, 0.5f);
            faceAt(S.ouru, SHOOT_X, SHOOT_Z);
        }
        if (S.shooter) killChr(S.shooter, ANIM_death_head);
    }
    if (sec >= 7.2f && S.ouru && !(S.ev & EV_COUNTDOWN_START)) {
        /* Aim back at Alec for the countdown (Train 0x6400 pose). */
        playAnim(S.ouru, ANIM_OURU_AIM, 1, 0.5f);
        faceAt(S.ouru, ALEC_X, ALEC_Z);
    }
    if (sec >= 8.5f && !(S.ev & EV_COUNTDOWN_START)) {
        evlog(EV_COUNTDOWN_START, "countdown_start");
        evlog(EV_COUNTDOWN_3, "countdown_n");
        S.countN = 3;
        hudmsgTopShow("3");
        printf(ARK ": ark_scene_countdown_n 3\n");
    }
    if (sec >= 9.5f && !(S.ev & EV_COUNTDOWN_2)) {
        evlog(EV_COUNTDOWN_2, "countdown_n");
        S.countN = 2;
        hudmsgTopShow("2");
        printf(ARK ": ark_scene_countdown_n 2\n");
    }
    if (sec >= 10.5f && !(S.ev & EV_COUNTDOWN_1)) {
        evlog(EV_COUNTDOWN_1, "countdown_n");
        S.countN = 1;
        hudmsgTopShow("1");
        printf(ARK ": ark_scene_countdown_n 1\n");
    }
    if (sec >= 12.0f && !(S.ev & EV_ALEC_SHOT)) {
        evlog(EV_ALEC_SHOT, "alec_shot");
        if (S.ouru) {
            playAnim(S.ouru, ANIM_OURU_SHOOT, 0, 0.5f);
            faceAt(S.ouru, ALEC_X, ALEC_Z);
        }
        if (S.alec) killChr(S.alec, ANIM_death_head);
        S.phase = SC_ALEC_SHOT;
        S.ticks = 0;
        /* Ourumov STAYS standing (Rudi): hold the pistol pose after the shot. */
        /* A short beat later we freeze him on the stand-and-hold anim. */
        hudmsgTopShow("");
        printf(ARK ": player control restored; Ourumov stays standing\n");
    }
    (void)buf;
}

void portArkSceneTick(void)
{
    s32 dt, n, i;
    s32 room;
    if (!portArkLive() || !g_CurrentPlayer || !g_CurrentPlayer->prop) return;
    dt = g_ClockTimer > 0 ? g_ClockTimer : 1;
    room = g_CurrentPlayer->prop->stan ? g_CurrentPlayer->prop->stan->room : 0;
    if (!S.inited) {
        S.inited = 1;
        S.phase = SC_WAIT_MINES;
        printf(ARK ": film scene armed (plant at least %d remote mines on the gas tanks; BODY_Ourumov=%d BODY_006=%d)\n",
               ARKSC_MIN_MINES, (s32)BODY_Ourumov, (s32)BODY_Trevelyan_006);
    }
    /* Kitbash as soon as Bond is in the Facility so the hall is dressed. */
    if (!S.props && portArkPart(room) == 2) spawnProps();

    n = countMines();
    if (S.phase == SC_WAIT_MINES && n >= ARKSC_MIN_MINES) {
        evlog(EV_MINES_DONE, "mines_done");
        S.phase = SC_MINES_DONE;
        printf(ARK ": %d tank(s) mined; capture starts when Bond is in the hall\n", n);
    }
    /* Start the capture once mines are done and Bond is in the gashall (F66-F68 = rooms 202-204). */
    if (S.phase == SC_MINES_DONE) {
        s32 r = room;
        s32 inHall = (r >= 202 && r <= 204) || portArkPart(r) == 2;
        f32 b[3];
        bondAuth(b);
        /* Facility hall band: z between door and north tanks, x around the hall. */
        if (inHall && b[2] < -700.0f && b[2] > -1400.0f && b[0] > 1500.0f && b[0] < 2300.0f)
            startCaught();
    }

    if (S.phase == SC_CAUGHT && !S.failed) tickCaught(dt);

    if (S.phase == SC_ALEC_SHOT && S.ouru && S.ticks < 30) {
        S.ticks += dt;
        if (S.ticks >= 20) {
            playAnim(S.ouru, ANIM_OURU_STAND, 1, 0.5f);
            faceAt(S.ouru, ALEC_X, ALEC_Z);
            if (S.ouru) S.ouru->chrflags |= CHRFLAG_INVINCIBLE; /* no longer a target */
        }
    }

    /* Early detonation (watch or a tank going up) before alec_shot is a fail. */
    if (S.phase > SC_WAIT_MINES && S.phase < SC_ALEC_SHOT) {
        extern s32 activate_gas_sound_timer;
        extern s32 portArkGasReleased(void);
        if (portArkGasReleased() || activate_gas_sound_timer)
            fail("early_detonate", "a mine or tank went off before alec_shot");
    }

    if (S.phase == SC_ALEC_SHOT) {
        /* Interactive: wait for detonation. Fuse shots are ignored until then. */
        if (S.fuse && !objIsHealthy(S.fuse) && !(S.ev & EV_MINE_DETONATED)) {
            if (!S.fuseIgnored) {
                S.fuseIgnored = 1;
                printf(ARK ": fuse shot ignored (mine not detonated yet)\n");
                if (S.fuse) { S.fuse->damage = 0.0f; }
            }
        }
    }

    if (S.phase == SC_DETONATED) {
        S.ticks += dt;
        if (S.ticks >= (s32)(1.5f * TPS) && !(S.ev & EV_GUARDS_LOOK)) {
            evlog(EV_GUARDS_LOOK, "guards_look_around");
            for (i = 0; i < ARKSC_NRING; i++) if (S.ring[i] && S.ring[i]->actiontype != ACT_DIE && S.ring[i]->actiontype != ACT_DEAD)
                playAnim(S.ring[i], ANIM_look_around, 1, 0.5f);
        }
        if (S.fuse && !objIsHealthy(S.fuse) && (S.ev & EV_GUARDS_LOOK)) hitFuse();
        if (S.ticks > 20 * TPS && !(S.ev & EV_GUARDS_HOSTILE) && !(S.ev & EV_FUSE_HIT)) {
            evlog(EV_GUARDS_HOSTILE, "guards_hostile");
            for (i = 0; i < ARKSC_NRING; i++) if (S.ring[i] && S.ring[i]->actiontype != ACT_DIE)
                playAnim(S.ring[i], ANIM_fire_standing, 1, 0.5f);
            printf(ARK ": guards hostile after a long fuse wait (still solvable)\n");
            hudmsgTopShow("The guards are onto you - shoot the fuse!");
        }
    }

    if (S.phase == SC_FUSE) tickBarrels(dt);

    lockBeltAndCover();
    checkFails();
    /* After alec_shot Ourumov is not a target; drop WAS_DAMAGED so it is ignored. */
    if (S.phase >= SC_ALEC_SHOT) {
        if (S.ouru) { S.ouru->chrflags |= CHRFLAG_INVINCIBLE; clearHurt(S.ouru); }
        if (S.alec) { S.alec->chrflags |= CHRFLAG_INVINCIBLE; clearHurt(S.alec); }
    }
}

void portArkSceneTestPlantMines(s32 n)
{
    s32 i;
    if (n < 0) n = 0;
    if (n > ARKSC_NTANK) n = ARKSC_NTANK;
    for (i = 0; i < n; i++) S.mined[i] = ITEM_REMOTEMINE;
    S.nMined = n;
    S.plantedViaTest = n;
    printf(ARK ": test planted %d remote mine(s)\n", n);
}

void portArkSceneTestDetonate(void)
{
    if (S.phase < SC_ALEC_SHOT) {
        fail("early_detonate", "test detonate before alec_shot");
        return;
    }
    if (!(S.ev & EV_MINE_DETONATED)) detonateMines();
}

void portArkSceneTestHitFuse(void)
{
    if (!(S.ev & EV_MINE_DETONATED)) {
        printf(ARK ": fuse shot ignored (mine not detonated yet)\n");
        S.fuseIgnored = 1;
        return;
    }
    if (!(S.ev & EV_FUSE_HIT)) {
        if (S.fuse) S.fuse->damage = S.fuse->maxdamage;
        hitFuse();
    }
}

void portArkSceneTestFail(const char *kind)
{
    if (!kind) return;
    fail(kind, "test hook");
}

void portArkSceneTestReset(void)
{
    /* Keep props; drop fail / event / phase back to mines_done so fail cases can re-arm. */
    S.failed = 0;
    S.fail[0] = 0;
    S.hostile = 0;
    S.fuseIgnored = 0;
    S.countN = 0;
    S.ticks = 0;
    S.locked = 0;
    S.ev = EV_MINES_DONE;
    S.phase = S.nMined >= ARKSC_MIN_MINES ? SC_MINES_DONE : SC_WAIT_MINES;
    printf(ARK ": test reset to phase %d\n", S.phase);
}
