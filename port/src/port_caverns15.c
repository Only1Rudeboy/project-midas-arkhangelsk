/*
 * port_caverns15.c - caverns_v15: ONE extra soldier in Caverns, 007 only.
 *
 * Placement (see PLACE below; found by CONTENT at stage setup, never by
 * record or pad counts): one free pad of the big spiral shaft (room 16).
 * The soldier is a copy of the nearest stock AI-list-2 shaft guard's record
 * (same body, head, outfit, health, reaction, AI list) and of that guard's
 * one assigned weapon record, appended after every stock record with the
 * first chr id >= 256 no record uses (AI lists address chrs with one byte,
 * so no stock AI command can ever reach him). Everything below is active
 * for that one chr only:
 *
 *   sight  chraction.c chrCanSeeBond: a real 3D line from his eye
 *          (ground + chrheight - 20, the stock eye) to Bond's eye and chest
 *          through the rooms between them (live portal graph, port_ray3d.h);
 *          walls / floors / ceilings = the level geometry the player's
 *          bullets hit (bg.c, chrprop.c chrpropFindClosestBgHitRoom); objects,
 *          doors and other guards block, glass does not. Seen if one line is
 *          clear. The stock tests before it (field of view, Bond visible to
 *          guards) stay stock.
 *   aim    chraction.c chrlvAttackRelated7F0292A8 (the firing check, target
 *          Bond): a player-rules bullet from his gun hand reaches Bond.
 *   gun    chraction.c chrlvFireWeaponRelated, the gun-hand test (v15.1):
 *          stock is a 2D floor line from his feet to the muzzle, which cancels
 *          the shot whenever the muzzle is out over a floor edge - on the shaft
 *          ramp, aiming across the shaft from the edge, every shot (he only
 *          aimed). Now a player-rules bullet from his body to the muzzle: level
 *          geometry, solid objects, doors, guards stop it; open air does not.
 *   shots  chraction.c chrlvFireWeaponRelated: the bullet along his stock
 *          aim direction (stock pitch/yaw: up and down) is traced with the
 *          player's rules: chrpropFindClosestBgHitRoom (the player's bullet
 *          BG search: every loaded room, primary list - glass panes, grilles
 *          and other secondary-list BG are passed exactly as by Bond's
 *          bullets), then every object / door / guard on the line through
 *          chrpropAddBulletHit (the player's hit bookkeeping: the weapon's
 *          shoot-through limit, bulletproof glass) with the player's
 *          per-object rules (propobj.c propobjBullet*: shared with Bond's
 *          shot). Glass he shoots through takes the stock damage. Accuracy
 *          (chrlvUpdateShotbondsum), Bond damage, reaction and cadence: stock.
 *   look   a per-instance yellow shade tint (chr.c G_NOOP 0x48 markers,
 *          gfx_pc.cpp): same model, same lighting, nothing else tinted.
 *
 * v17 (game-wide, 007 only, solo): the same sight / aim / gun / shot rules
 * for every HOSTILE guard in EVERY level (allies, civilians, scientists,
 * story characters, invincible or unarmed chrs: stock; see c17NotHostile) (portSight17*: c15Applies), plus a real
 * forward field of view while a guard has not noticed Bond yet (never saw
 * him in this life, did not hear him in the stock 10 s window, not in an
 * attack action): Bond outside +-C17_FOV_HALF degrees of his facing is not
 * seen, whatever the stock cone said. Hearing, alarms, AI lists, accuracy,
 * damage, cadence: stock. Per-chr sight cache sized from g_NumChrSlots (no
 * fixed count); fail closed per query (stock answer) as above. Agent /
 * Secret Agent / 00 Agent and multiplayer: stock. The yellow tint stays on
 * the Caverns soldier only.
 *
 * Everything else - other difficulties, multiplayer - is stock.
 * Fail closed with a log line: setup that does not match -> no soldier;
 * a room on the line not loaded, a failed portal walk -> the stock answer
 * for that one query.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/prop.h"
#include "game/chrai.h"
#include "game/loadobjectmodel.h"
#include "game/chraction.h"
#include "game/player.h"
#include "game/lv.h"
#include "game/bondview.h"

extern bool bgTestBulletHitBackground(coord3d *from, coord3d *to, s32 roomnum, struct HitThing *hit);
extern s32 chrpropFindClosestBgHitRoom(s32 unused, coord3d *from, coord3d *to, coord3d *dir, coord3d *scaledDir, u8 *visited, struct HitThing *besthit);
extern void chrpropAddBulletHit(struct ShotData *shotdata, PropRecord *prop, f32 dist, s32 hitpart, ModelNode *node, struct HitThing *hitthing, s32 room, s32 unk44, Model *model, bool countsAsPenetration, s32 blocksFurtherHits);
extern u8 bondwalkItemGetObjectsShootThrough(ITEM_IDS item);
extern bool propobjBulletTestable(ObjectRecord *obj);
extern bool propobjBulletCountsAsPenetration(ObjectRecord *obj, ModelNode *hitnode, bool nodeknown);
extern bool propobjBulletBlocksFurther(ObjectRecord *obj);
extern struct ModelRoData_BoundingBoxRecord *chrobjGetBboxFromObjectRecord(ObjectRecord *obj);
extern void chrobjMaybeDetonateObjectIfFlags(ObjectRecord *obj, f32 amount, coord3d *pos, ITEM_IDS item, s32 playernum);
extern f32 gunItemGetDestructionAmount(ITEM_IDS item);
extern s32 get_cur_playernum(void);
extern void roomGetProps(s32 *rooms);
extern s16 *ptr_list_object_lookup_indices;
extern PropRecord g_Props[];
extern void chraiGetCollisionBounds(PropRecord *p, struct rect4f **poly, s32 *edges, f32 *top, f32 *bot);
extern s32 lvlGetCurrentStageToLoad(void);
extern DIFFICULTY lvlGetSelectedDifficulty(void);
extern f32 get_room_data_float1(void);
extern f32 get_room_data_float2(void);
extern f32 bgGetLevelVisibilityScale(void);
extern s32 getMaxNumRooms(void);
extern s32 g_MaxNumRooms;
extern s32 g_GlobalTimer;
extern struct player *g_CurrentPlayer;
extern PropRecord *stanSavedColl_posData;
extern int strcmp(const char *, const char *);
extern void *memset(void *, int, size_t);
extern f32 atan2f(f32 y, f32 x);
extern s32 doSegmentsIntersect(f32, f32, f32, f32, f32, f32, f32, f32);
extern f32 calculateSegmentIntersectionFraction(coord2d *, coord2d *, coord2d *, coord2d *);
#include "port_ray3d.h"

#define C15 "caverns_v15"
#define C15_SIGHT_TICKS 6      /* a sight answer is reused this long ... */
#define C15_SIGHT_MOVE 20.0f   /* ... unless Bond or he moved more than this (world) */
#define C15_EYE_DROP 20.0f     /* stock chrCanSeeBond: chrheight - 20 */
#define C15_CHEST_DY 20.0f     /* Bond's chest below his eye (as control_v14 CP_SIGHT_CHEST_DY) */
#define C15_BACKOFF 26.0f      /* stock: a shot's end is pulled back 26 along the shot */
#define C15_BOND_R 20.0f       /* the bullet gets to Bond's body (his collision radius) */
#define C15_SHOT_LEN 65535.0f  /* stock: gun + dir * 65535 (M_U16_MAX_VALUE_F) */
#define C15_FIRST_ID 256       /* first chr id no one-byte AI argument can name */
#define C15_MAX_ROOMS 256      /* the player's shot uses u8 visited[256] */
#define C17 "sight_v17"
#define C17_FOV_HALF 60.0f     /* v17: an unalerted guard sees +-60 deg of his facing (120 deg cone) */
#define C17_LOG_GAP 120        /* v17: at most one generic log line per this many ticks */

/* The placement, authored units (setup UsetupcaveZ). Chosen offline by
 * port/tools/caverns_v15/test_caverns.c (survey over every free pad of the
 * shaft room; see PRUEFBERICHT). Checked by content at setup: the pad's
 * authored position (0.5) and its floor room. */
typedef struct { s32 pad; f32 pos[3]; s32 room; const char *where; } C15Place;
static const C15Place kC15Place = { 240, { 735.0f, -375.0f, 161.0f }, 16,
    "big spiral shaft (room 16), mid ramp: ~430 above the shaft floor, between the stock guards at the bottom and the top" };
static const C15Place *s_c15Place = &kC15Place;   /* the harness surveys other pads through this */

enum { C15_OK = 0, C15_NOROOM, C15_WALK, C15_NOTREACHED, C15_UNLOADED, C15_BG, C15_PROP, C15_DEGEN, C15_NOBG };
static const char *const kC15Why[] = { "clear", "room unknown", "portal walk failed", "line leaves through a wall",
                                       "rooms not loaded", "level geometry", "object/door/guard", "too close", "BG search unavailable" };

static struct {
    s32 level, armed;              /* Caverns setup seen / soldier appended (007) */
    GuardRecord *rec;              /* our record in the published copy */
    u16 chrnum; s32 tplChr, tplPad;
    ITEM_IDS weapon;
    s32 sightTick, sightRes, sightWhy, sightLast, logTick; f32 bx, by, bz, gx, gy, gz;
    s32 seenStock, seen3d, lost3d, rays, failStock, aims, aimsClear, shots, shotsStock, shotsBg, shotsProp, shotsOpen, glassHits, windowHits, shotLast, shotLogTick;
    s32 gunTests, gunClear, gunFixed, gunBlocked, gunStock, gunLast, gunLogTick;   /* v15.1 gun-hand test */
} S;

/* v17: every chr (007, solo). Sight cache per chr slot. */
typedef struct { ChrRecord *c; s32 tick, res, why, last, cls; f32 bx, by, bz, gx, gy, gz; } C17Sight;
static struct {
    s32 armed, forced;             /* armed at setup (007, solo); forced: tests (-1 off, 1 on, 0 = setup decides) */
    C17Sight *cache; s32 ncache;   /* sized from g_NumChrSlots */
    u16 bodyCount[HEAD_START];     /* guard records per body in this setup (unique = story character) */
    s32 rays, gunRays, seen3d, lost3d, failStock, fovBlocked, notHostile, aims, aimsClear, gunTests, gunFixed, gunBlocked, shots, shotsBg, shotsProp, shotsOpen, logTick;
} V;
extern ChrRecord *g_ChrSlots;
extern s32 g_NumChrSlots;
extern s32 getPlayerCount(void);
extern s32 chrSawTargetRecently(ChrRecord *);
extern s32 chrHeardTargetRecently(ChrRecord *);
extern f32 getsubroty(Model *objinst);
extern struct ChrModelFileRecord c_item_entries[];

static s32 c15Is007(void) { return lvlGetSelectedDifficulty() == DIFFICULTY_007; }

/* ---------------------------------------------------------------- setup */
/* prop.c proplvreset2, after portControlSetup: pads scaled and bound, before
 * any chr / model is counted or spawned. Only a copy of the setup is edited. */
static u32 s_c15Defs[0x8000];
static u32 *s_c15Orig;   /* the setup we copied (a restart without a reload hands us our copy back) */
static s32 c15SetupWith(const C15Place *P)
{
    PropDefHeaderRecord *h; u32 *pd = (u32 *) g_CurrentSetup.propDefs;
    GuardRecord *tpl = NULL; WeaponObjRecord *tplWeapon = NULL; f32 scale, best = 1e30f;
    s32 w = 0, sz, np = 0, nweap, guardwords, weaponwords, endwords, id; PadRecord *pad;
    if (pd == s_c15Defs) pd = s_c15Orig;   /* never copy our own copy (no second soldier) */
    if (!pd || !g_CurrentSetup.pads) { printf(C15 ": setup arrays missing; no soldier\n"); return 0; }
    scale = get_room_data_float2();
    if (!(scale > 0.0f)) { printf(C15 ": no level scale; no soldier\n"); return 0; }
    while (g_CurrentSetup.pads[np].plink) np++;      /* the live pad count, no assumption */
    if (P->pad < 0 || P->pad >= np) { printf(C15 ": pad %d not in the setup (%d pads); no soldier\n", P->pad, np); return 0; }
    pad = &g_CurrentSetup.pads[P->pad];
    {
        f32 dx = pad->pos.x / scale - P->pos[0], dy = pad->pos.y / scale - P->pos[1], dz = pad->pos.z / scale - P->pos[2];
        if (dx * dx + dy * dy + dz * dz > 0.25f || !pad->stan || pad->stan->room != P->room)
        {
            printf(C15 ": pad %d differs (%.1f %.1f %.1f room %d, expected %.0f %.0f %.0f room %d); no soldier\n", P->pad,
                   pad->pos.x / scale, pad->pos.y / scale, pad->pos.z / scale, pad->stan ? (s32) pad->stan->room : -1,
                   P->pos[0], P->pos[1], P->pos[2], P->room);
            return 0;
        }
    }
    /* pass 1: the pad must be free; the template = the nearest AI-list-2 guard
     * standing in the same room */
    for (;;)
    {
        h = (PropDefHeaderRecord *)(pd + w);
        if (h->type == PROPDEF_END) break;
        sz = sizepropdef(h);
        if (sz <= 0 || w + sz >= 0x7000) { printf(C15 ": invalid setup record (size %d at word %d); no soldier\n", sz, w); return 0; }
        if (h->type == PROPDEF_GUARD)
        {
            GuardRecord *g = (GuardRecord *) h;
            if (g->PadID == (u16) P->pad) { printf(C15 ": pad %d is taken by guard %d; no soldier\n", P->pad, g->chrnum); return 0; }
            if (g->AIListID == 2 && g->Data == NULL && g->PadID < np && g->bitflags == 0 &&
                g_CurrentSetup.pads[g->PadID].stan && g_CurrentSetup.pads[g->PadID].stan->room == P->room)
            {
                PadRecord *q = &g_CurrentSetup.pads[g->PadID];
                f32 dx = q->pos.x - pad->pos.x, dy = q->pos.y - pad->pos.y, dz = q->pos.z - pad->pos.z, d = dx * dx + dy * dy + dz * dz;
                if (d < best) { best = d; tpl = g; }
            }
        }
        w += sz;
    }
    if (!tpl) { printf(C15 ": no AI-list-2 guard in room %d to copy; no soldier\n", P->room); return 0; }
    /* pass 2: the template's weapon (exactly one, single-handed record) and the new id */
    nweap = 0;
    for (h = (PropDefHeaderRecord *) pd; h->type != PROPDEF_END; h = (PropDefHeaderRecord *)((u32 *) h + sizepropdef(h)))
        if (h->type == PROPDEF_COLLECTABLE && (((WeaponObjRecord *) h)->flags & PROPFLAG_ASSIGNEDTOCHR) &&
            (s32)((WeaponObjRecord *) h)->pad == (s32) tpl->chrnum) { nweap++; tplWeapon = (WeaponObjRecord *) h; }
    if (nweap != 1 || tplWeapon->flags != PROPFLAG_ASSIGNEDTOCHR)
    {
        printf(C15 ": template guard %d has %d weapon records (flags 0x%x); no soldier\n", tpl->chrnum, nweap, nweap ? (u32) tplWeapon->flags : 0u);
        return 0;
    }
    for (id = C15_FIRST_ID; id < 0x7000; id++)
    {
        s32 used = 0;
        for (h = (PropDefHeaderRecord *) pd; h->type != PROPDEF_END && !used; h = (PropDefHeaderRecord *)((u32 *) h + sizepropdef(h)))
        {
            if (h->type == PROPDEF_GUARD && ((GuardRecord *) h)->chrnum == (u16) id) used = 1;
            if (h->type == PROPDEF_COLLECTABLE && (((WeaponObjRecord *) h)->flags & PROPFLAG_ASSIGNEDTOCHR) && (s32)((WeaponObjRecord *) h)->pad == id) used = 1;
        }
        if (!used) break;
    }
    guardwords = sizepropdef((PropDefHeaderRecord *) tpl);
    weaponwords = sizepropdef((PropDefHeaderRecord *) tplWeapon);
    endwords = sizepropdef(h);
    if (guardwords != (s32)(sizeof(*tpl) / 4) || weaponwords != (s32)(sizeof(*tplWeapon) / 4) || endwords <= 0 || id >= 0x7000 ||
        w + guardwords + weaponwords + endwords > (s32)(sizeof s_c15Defs / sizeof s_c15Defs[0]))
    {
        printf(C15 ": append rejected (guard %d weapon %d end %d words %d id %d); no soldier\n", guardwords, weaponwords, endwords, w, id);
        return 0;
    }
    s_c15Orig = pd;
    memcpy(s_c15Defs, pd, w * 4);
    {
        GuardRecord *g = (GuardRecord *)(s_c15Defs + w);
        WeaponObjRecord *o;
        memcpy(g, tpl, guardwords * 4); g->chrnum = (u16) id; g->PadID = (u16) P->pad; g->Data = NULL; w += guardwords;
        o = (WeaponObjRecord *)(s_c15Defs + w);
        memcpy(o, tplWeapon, weaponwords * 4); o->pad = id; w += weaponwords;
        memcpy(s_c15Defs + w, h, endwords * 4);
        S.rec = g; S.chrnum = (u16) id; S.tplChr = tpl->chrnum; S.tplPad = tpl->PadID; S.weapon = (ITEM_IDS) tplWeapon->weaponnum;
    }
    g_CurrentSetup.propDefs = (PropDefHeaderRecord *) s_c15Defs;
    printf(C15 ": soldier chr %d on pad %d (%.0f %.0f %.0f, room %d: %s); copy of guard %d (pad %d, body %d, head %d, AI %d, item %d), "
           "007: 3D sight + player-rules bullets, yellow tint\n", id, P->pad, P->pos[0], P->pos[1], P->pos[2], P->room, P->where,
           S.tplChr, S.tplPad, tpl->BodyID, tpl->HeadID, tpl->AIListID, (s32) S.weapon);
    return 1;
}

static void c17Setup(void)
{
    s32 forced = V.forced;
    C17Sight *cache = V.cache; s32 ncache = V.ncache;
    memset(&V, 0, sizeof V);
    V.forced = forced; V.cache = cache; V.ncache = ncache;
    V.armed = forced > 0 || (forced == 0 && c15Is007() && getPlayerCount() == 1);
    if (!V.armed) { printf(C17 ": stock sight (not 007 / not solo)\n"); return; }
    if (V.cache && V.ncache > 0) memset(V.cache, 0, (size_t) V.ncache * sizeof *V.cache);
    if (g_CurrentSetup.propDefs)
    {   /* how often each body is placed in this level's setup */
        PropDefHeaderRecord *h; s32 n = 0;
        for (h = g_CurrentSetup.propDefs; h->type != PROPDEF_END && n < 0x2000; h = (PropDefHeaderRecord *)((u32 *) h + sizepropdef(h)), n++)
        {
            if (sizepropdef(h) <= 0) break;
            if (h->type == PROPDEF_GUARD && ((GuardRecord *) h)->BodyID < HEAD_START) V.bodyCount[((GuardRecord *) h)->BodyID]++;
        }
    }
    printf(C17 ": 007: every hostile guard sees in 3D (player bullet rules, door windows, glass), shoots with the player's bullet rules, "
           "unalerted guards see +-%.0f deg ahead; allies, civilians, story characters: stock\n", C17_FOV_HALF);
}

void portSight17Force(s32 on) { V.forced = on; }

void portCavernsSetup(void)
{
    memset(&S, 0, sizeof S);
    S.sightLast = -1; S.shotLast = -1; S.gunLast = -1;
    c17Setup();
    if (lvlGetCurrentStageToLoad() != LEVELID_CAVERNS) return;
    S.level = 1;
    if (!c15Is007()) { printf(C15 ": Caverns not on 007: no extra soldier (stock)\n"); return; }
    if (getPlayerCount() != 1) { printf(C15 ": Caverns with %d players (multiplayer): no extra soldier (stock)\n", getPlayerCount()); return; }
    S.armed = c15SetupWith(s_c15Place);
}

/* our soldier, alive, on Caverns 007 */
static s32 c15Ours(ChrRecord *self)
{
    if (!S.armed || !S.rec || !self || !self->prop || S.rec->Data != self || (u16) self->chrnum != S.chrnum) return 0;
    if (!c15Is007() || lvlGetCurrentStageToLoad() != LEVELID_CAVERNS) return 0;
    if (self->actiontype == ACT_DIE || self->actiontype == ACT_DEAD) return 0;
    return 1;
}

/* v17: only hostile guards. GE has no team field, so "hostile" is decided
 * from the chr's own stock state; anything not clearly a hostile guard keeps
 * the stock sight (fail closed):
 *   - CHRFLAG_COUNT_DEATH_AS_CIVILIAN: civilians, scientists, hostages
 *   - CHRFLAG_INVINCIBLE: scripted / protected characters
 *   - a body with its own head (c_item_entries[body].hasHead) placed at
 *     most once in the level's setup: the named story characters (Natalya,
 *     Boris, Trevelyan, Valentin, Xenia, ...); masked guard bodies with a
 *     built-in head (snow guards) are placed many times and stay hostile;
 *     a body id outside the body range (no table entry): unsure -> stock
 *   - no weapon in either hand (weapons_held): unarmed chrs
 * 0 = hostile guard, else the reason (C17N_*). */
enum { C17N_HOSTILE = 0, C17N_CIVILIAN, C17N_INVINCIBLE, C17N_STORYBODY, C17N_BODYRANGE, C17N_UNARMED };
static const char *const kC17Not[] = { "hostile guard", "counted as a civilian", "invincible (scripted)", "story character (unique body with its own head)",
                                       "body id outside the body table", "unarmed" };
static s32 c17NotHostile(ChrRecord *self)
{
    s32 body = self->bodynum;
    if (self->chrflags & CHRFLAG_COUNT_DEATH_AS_CIVILIAN) return C17N_CIVILIAN;
    if (self->chrflags & CHRFLAG_INVINCIBLE) return C17N_INVINCIBLE;
    if (body < 0 || body >= HEAD_START) return C17N_BODYRANGE;
    if (c_item_entries[body].hasHead && V.bodyCount[body] <= 1) return C17N_STORYBODY;   /* a body with its own head placed once: a named character */
    if (!self->weapons_held[0] && !self->weapons_held[1]) return C17N_UNARMED;
    return C17N_HOSTILE;
}
static C17Sight *c17Slot(ChrRecord *self);
/* v17: any live hostile guard (007, solo) - or our soldier */
static s32 c15Applies(ChrRecord *self)
{
    s32 why; C17Sight *c;
    if (c15Ours(self)) return 1;
    if (!V.armed || !self || !self->prop || !g_CurrentPlayer || self->prop == g_CurrentPlayer->prop) return 0;
    if (V.forced <= 0 && (!c15Is007() || getPlayerCount() != 1)) return 0;
    if (self->actiontype == ACT_DIE || self->actiontype == ACT_DEAD) return 0;
    why = c17NotHostile(self);
    c = c17Slot(self);
    if (c && c->cls != why + 1)
    {   /* one log line per chr and classification change */
        c->cls = why + 1;
        printf(C17 ": chr %d (body %d): %s%s\n", (s32) self->chrnum, (s32) self->bodynum, kC17Not[why],
               why ? ": stock sight" : ": 3D sight + field of view");
    }
    if (why) { V.notHostile++; return 0; }
    return 1;
}
static s32 c17LogOk(void)
{
    if (V.logTick && g_GlobalTimer - V.logTick < C17_LOG_GAP && g_GlobalTimer >= V.logTick) return 0;
    V.logTick = g_GlobalTimer ? g_GlobalTimer : 1; return 1;
}

static C17Sight *c17Slot(ChrRecord *self)
{
    s32 i, n = g_NumChrSlots;
    if (!g_ChrSlots || n < 1 || n > 0x10000 || self < g_ChrSlots || self >= g_ChrSlots + n) return NULL;
    if (V.ncache < n)
    {   /* sized from the live slot count (no fixed count) */
        C17Sight *c = (C17Sight *) realloc(V.cache, (size_t) n * sizeof *c);
        if (!c) { if (c17LogOk()) printf(C17 ": no memory for %d chr slots: stock sight\n", n); return NULL; }
        memset(c + V.ncache, 0, (size_t)(n - V.ncache) * sizeof *c);
        V.cache = c; V.ncache = n;
    }
    i = (s32)(self - g_ChrSlots);
    if (V.cache[i].c != self) { memset(&V.cache[i], 0, sizeof V.cache[i]); V.cache[i].c = self; V.cache[i].last = -1; }
    return &V.cache[i];
}
/* the weapon of his current attack (the shoot-through limit); a pistol when unknown */
static ITEM_IDS c17Weapon(ChrRecord *self)
{
    s32 it = 0;
    if (c15Ours(self)) return S.weapon;
    if (self->actiontype == ACT_ATTACK || self->actiontype == ACT_ATTACKWALK || self->actiontype == ACT_ATTACKROLL) it = self->act_attack.attack_item;
    return it > 0 ? (ITEM_IDS) it : ITEM_WPPK;
}
/* has he noticed Bond (stock state only): saw him in this life, heard him
 * recently, or is attacking */
static s32 c17Noticed(ChrRecord *self)
{
    if (self->lastseetarget60 > 0 || chrHeardTargetRecently(self)) return 1;
    return self->actiontype == ACT_ATTACK || self->actiontype == ACT_ATTACKWALK || self->actiontype == ACT_ATTACKROLL;
}
/* Bond within +-C17_FOV_HALF of his facing (stock angle convention of chrCheckTargetInSight) */
static s32 c17InFov(ChrRecord *self, PropRecord *bond)
{
    f32 dx = bond->pos.x - self->prop->pos.x, dz = bond->pos.z - self->prop->pos.z, a, d;
    if (!self->model) return 1;
    if (dx * dx + dz * dz < 1.0f) return 1;
    a = atan2f(dx, dz);
    d = a - getsubroty(self->model);
    while (d > 3.14159265f) d -= 6.28318531f;
    while (d < -3.14159265f) d += 6.28318531f;
    if (d < 0.0f) d = -d;
    return d <= C17_FOV_HALF * (3.14159265f / 180.0f);
}
/* ---------------------------------------------------------------- geometry */
static f32 c15Len(const coord3d *v) { return sqrtf(v->x * v->x + v->y * v->y + v->z * v->z); }

/* the room a point above a floor tile is in (walk up from the tile's room) */
static s32 c15RoomAt(StandTile *stan, const coord3d *xz, const coord3d *pt)
{
    coord3d f;
    if (!stan) return -1;
    f.x = xz->x; f.z = xz->z; f.y = stanGetPositionYValue(stan, xz->x, xz->z) + 1.0f;
    return r3dRoomAbove(stan->room, &f, pt);
}

/* The player's BG bullet search on from -> from + dir * len (chrprop.c):
 * the closest hit of every loaded room's primary list. *dist = world distance
 * along dir (len = none), *room = the hit room (0 = none), *hit = BG units. */
static s32 c15Bg(const coord3d *from, const coord3d *dir, f32 len, f32 *dist, s32 *room, HitThing *hitOut)
{
    u8 visited[C15_MAX_ROOMS]; coord3d a = *from, to, hitdir, scaled; HitThing hit; f32 ds; s32 r;
    if (getMaxNumRooms() > C15_MAX_ROOMS || getMaxNumRooms() < 2) return 0;
    memset(visited, 0, sizeof visited); memset(&hit, 0, sizeof hit);
    to.x = a.x + dir->x * len; to.y = a.y + dir->y * len; to.z = a.z + dir->z * len;
    hitdir.x = to.x - a.x; hitdir.y = to.y - a.y; hitdir.z = to.z - a.z;
    /* v17: room bounds are in world * room_data_float1 (bg.c, probed on Dam /
     * Archives / Cradle). The player's call folds in the visibility scale too
     * (chrprop.c distscale) - harmless there because levels with portals take
     * the connected-rooms search, and only Dam / Surface have a scale != 1;
     * here it would start the room-bounds ray at 0.2x the position on Dam and
     * skip walls (found by the multi-level harness). */
    ds = get_room_data_float1();
    scaled.x = a.x * ds; scaled.y = a.y * ds; scaled.z = a.z * ds;
    r = chrpropFindClosestBgHitRoom(0, &a, &to, &hitdir, &scaled, visited, &hit);
    *dist = len; *room = 0;
    if (r > 0)
    {
        f32 sc = get_room_data_float2(), d;
        d = (hit.hitpos.x * sc - a.x) * dir->x + (hit.hitpos.y * sc - a.y) * dir->y + (hit.hitpos.z * sc - a.z) * dir->z;
        if (d < 0.0f) d = 0.0f;
        if (d <= len) { *dist = d; *room = r; }
    }
    if (hitOut) *hitOut = hit;
    return 1;
}

/* segment a + d t, t in [0, len] (d unit) vs a convex prism (xz polygon, y in
 * (bot, top)); 1 + entry distance */
static s32 c15SegPrism(const coord3d *a, const coord3d *d, f32 len, const struct rect4f *poly, s32 n, f32 bot, f32 top, f32 *tin)
{
    f32 t0 = 0.0f, t1 = len, area = 0.0f, sgn; s32 i;
    if (d->y > -1e-6f && d->y < 1e-6f) { if (a->y <= bot || a->y >= top) return 0; }
    else
    {
        f32 ta = (bot - a->y) / d->y, tb = (top - a->y) / d->y;
        if (ta > tb) { f32 x = ta; ta = tb; tb = x; }
        if (ta > t0) t0 = ta;
        if (tb < t1) t1 = tb;
        if (t0 > t1) return 0;
    }
    if (n == 2)
    {   /* a thin wall: crossing of the xz segment */
        f32 px = poly->points[0].f[0], pz = poly->points[0].f[1], ex = poly->points[1].f[0] - px, ez = poly->points[1].f[1] - pz;
        f32 den = d->x * ez - d->z * ex, t, u;
        if (den > -1e-9f && den < 1e-9f) return 0;
        t = ((px - a->x) * ez - (pz - a->z) * ex) / den;
        u = ((px - a->x) * d->z - (pz - a->z) * d->x) / den;
        if (u < 0.0f || u > 1.0f || t < t0 || t > t1) return 0;
        *tin = t; return 1;
    }
    if (n < 3) return 0;
    for (i = 0; i < n; i++)
    {
        const coord2d *p = &poly->points[i], *q = &poly->points[(i + 1) % n];
        area += p->f[0] * q->f[1] - q->f[0] * p->f[1];
    }
    if (area > -1e-6f && area < 1e-6f) return 0;
    sgn = area > 0.0f ? 1.0f : -1.0f;
    for (i = 0; i < n; i++)
    {   /* inside = the same side of every edge as the polygon's interior */
        const coord2d *p = &poly->points[i], *q = &poly->points[(i + 1) % n];
        f32 ex = q->f[0] - p->f[0], ez = q->f[1] - p->f[1];
        f32 c0 = (ex * (a->z - p->f[1]) - ez * (a->x - p->f[0])) * sgn, c1 = (ex * d->z - ez * d->x) * sgn;
        if (c1 > -1e-9f && c1 < 1e-9f) { if (c0 < 0.0f) return 0; continue; }
        {
            f32 tt = -c0 / c1;
            if (c1 > 0.0f) { if (tt > t0) t0 = tt; }
            else if (tt < t1) t1 = tt;
        }
        if (t0 > t1) return 0;
    }
    *tin = t0; return 1;
}

/* segment vs a model-space box in a model->world matrix (row vectors, m[3] =
 * position: the convention of sub_GAME_7F03ECC0). 1 + entry distance;
 * -1 = singular matrix */
static s32 c15SegBox(const coord3d *a, const coord3d *d, f32 len, const struct bbox *bb, const Mtxf *m, f32 *tin)
{
    f32 A[3][3], I[3][3], det, o[3], v[3], lo[3], ld[3], mn[3], mx[3], t0 = 0.0f, t1 = len;
    s32 r, c;
    for (r = 0; r < 3; r++) for (c = 0; c < 3; c++) A[r][c] = m->m[c][r];   /* world_r = sum_c m[c][r] * local_c */
    I[0][0] = A[1][1] * A[2][2] - A[1][2] * A[2][1]; I[0][1] = A[0][2] * A[2][1] - A[0][1] * A[2][2]; I[0][2] = A[0][1] * A[1][2] - A[0][2] * A[1][1];
    I[1][0] = A[1][2] * A[2][0] - A[1][0] * A[2][2]; I[1][1] = A[0][0] * A[2][2] - A[0][2] * A[2][0]; I[1][2] = A[0][2] * A[1][0] - A[0][0] * A[1][2];
    I[2][0] = A[1][0] * A[2][1] - A[1][1] * A[2][0]; I[2][1] = A[0][1] * A[2][0] - A[0][0] * A[2][1]; I[2][2] = A[0][0] * A[1][1] - A[0][1] * A[1][0];
    det = A[0][0] * I[0][0] + A[0][1] * I[1][0] + A[0][2] * I[2][0];
    if (!(det > 1e-12f || det < -1e-12f) || det != det) return -1;
    o[0] = a->x - m->m[3][0]; o[1] = a->y - m->m[3][1]; o[2] = a->z - m->m[3][2];
    v[0] = d->x; v[1] = d->y; v[2] = d->z;
    for (r = 0; r < 3; r++)
    {
        lo[r] = (I[r][0] * o[0] + I[r][1] * o[1] + I[r][2] * o[2]) / det;
        ld[r] = (I[r][0] * v[0] + I[r][1] * v[1] + I[r][2] * v[2]) / det;
    }
    mn[0] = bb->xmin; mx[0] = bb->xmax; mn[1] = bb->ymin; mx[1] = bb->ymax; mn[2] = bb->zmin; mx[2] = bb->zmax;
    for (r = 0; r < 3; r++)
    {
        if (mn[r] > mx[r]) { f32 x = mn[r]; mn[r] = mx[r]; mx[r] = x; }
        if (ld[r] > -1e-12f && ld[r] < 1e-12f) { if (lo[r] < mn[r] || lo[r] > mx[r]) return 0; continue; }
        {
            f32 ta = (mn[r] - lo[r]) / ld[r], tb = (mx[r] - lo[r]) / ld[r];
            if (ta > tb) { f32 x = ta; ta = tb; tb = x; }
            if (ta > t0) t0 = ta;
            if (tb < t1) t1 = tb;
            if (t0 > t1) return 0;
        }
    }
    *tin = t0; return 1;
}

/* segment vs an object's model box in its world transform (obj->mtx +
 * runtime_pos: exactly what chrobjCollisionRelated projects to the stock
 * collision prism, here in 3D). 1 + entry distance; -1 = no usable box */
static s32 c15SegObb(const coord3d *a, const coord3d *d, f32 len, ObjectRecord *obj, f32 *tin)
{
    struct ModelRoData_BoundingBoxRecord *bb; Mtxf m;
    if (!obj->model) return -1;
    bb = chrobjGetBboxFromObjectRecord(obj);
    if (!bb) return -1;
    m = obj->mtx;
    m.m[3][0] = obj->runtime_pos.x; m.m[3][1] = obj->runtime_pos.y; m.m[3][2] = obj->runtime_pos.z;
    return c15SegBox(a, d, len, &bb->Bounds, &m, tin);
}

/* v0.3.3 Arkhangelsk facility finale (port_ark_facend.c): the glass squad's rounds use the same
 * object-box ray and BG ray as the Caverns player-rules bullets */
s32 portCav15ObjRay(const coord3d *a, const coord3d *d, f32 len, ObjectRecord *obj, f32 *tin) { return obj ? c15SegObb(a, d, len, obj, tin) : -1; }
s32 portCav15BgRay(const coord3d *from, const coord3d *dir, f32 len, f32 *dist, s32 *room) { return c15Bg(from, dir, len, dist, room, NULL); }

/* The door window (Bond: propobj.c sub_GAME_7F04E720, a hit on node
 * Switches[3] of a skeleton_door model passes; objHit counts it, three hits
 * break it: sub_GAME_7F04DD68 hides switch Switches[1]). The window's region is
 * the model box Switches[2] in the door's matrix (door7F0526EC) - the box the
 * stock break code itself uses. -1 = no window door, 0 = the line misses the
 * window, 1 = through the intact window (*tw), 2 = through the broken one */
extern void door7F0526EC(DoorRecord *door, Mtxf *rhs);
extern void sub_GAME_7F04DD68(DoorRecord *door);
extern union ModelRwData *modelGetNodeRwData(Model *model, ModelNode *node);
extern struct ModelSkeleton skeleton_door;
static s32 c15DoorWindow(ObjectRecord *obj, const coord3d *a, const coord3d *d, f32 len, f32 *tw)
{
    ModelFileHeader *h; Mtxf m; union ModelRwData *rw; s32 r;
    if (!obj->model || !(h = obj->model->obj) || h->Skeleton != &skeleton_door || !h->Switches ||
        !h->Switches[1] || !h->Switches[2] || !h->Switches[2]->Data || !h->Switches[3]) return -1;
    door7F0526EC((DoorRecord *) obj, &m);
    r = c15SegBox(a, d, len, &((struct ModelRoData_BoundingBoxRecord *) h->Switches[2]->Data)->Bounds, &m, tw);
    if (r <= 0) return r < 0 ? -1 : 0;
    rw = modelGetNodeRwData(obj->model, h->Switches[1]);
    return (rw && !rw->Switch.visible) ? 2 : 1;
}

/* entry distance of the segment into a prop (objects: 3D model box, doors and
 * chrs: their stock collision prism). 1 = hit */
static s32 c15PropHit(PropRecord *pr, const coord3d *a, const coord3d *d, f32 len, f32 *t)
{
    if (pr->type == PROP_TYPE_OBJ || pr->type == PROP_TYPE_WEAPON)
    {
        s32 r = c15SegObb(a, d, len, pr->obj, t);
        if (r >= 0) return r;
    }
    if (pr->type == PROP_TYPE_OBJ || pr->type == PROP_TYPE_DOOR || pr->type == PROP_TYPE_CHR)
    {
        struct rect4f *poly = NULL; s32 n = 0; f32 top = 0.0f, bot = 0.0f;
        chraiGetCollisionBounds(pr, &poly, &n, &top, &bot);
        if (!poly || n <= 0) return 0;
        if (n > 4) n = 4;   /* rect4f holds 4 corners */
        return c15SegPrism(a, d, len, poly, n, bot, top, t);
    }
    return 0;
}

/* the props of the walked rooms (stock room prop lists) */
static void c15RoomProps(const R3dWalk *w)
{
    s32 rooms[R3D_MAX + 1], i;
    for (i = 0; i < w->n; i++) rooms[i] = w->room[i];
    rooms[w->n] = -1;
    roomGetProps(rooms);
}

/* ---------------------------------------------------------------- the bullet */
typedef struct {
    f32 stop;                /* world distance the bullet travels */
    f32 bgDist; s32 bgRoom;  /* BG hit (room 0 = none within len) */
    PropRecord *stopProp;    /* the prop that stops it (NULL: BG or nothing) */
    ShotData shot;           /* chrpropAddBulletHit's bookkeeping, world distances */
    s32 why;                 /* 0 BG / 1 prop / 2 open */
} C15Bullet;

/* One bullet with the player's rules from `from` along unit `dir`, at most
 * len. 0 = could not be traced (fail closed: caller keeps the stock result). */
static s32 c15BulletTrace(ChrRecord *self, const coord3d *from, const coord3d *dir, f32 len, ITEM_IDS weapon, C15Bullet *B)
{
    PropRecord *me = self->prop, *bond = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL; R3dWalk w; coord3d e; s32 ra, k, ncount, limit;
    s16 *ip; f32 far, block = -1.0f; PropRecord *blockProp = NULL;
    memset(B, 0, sizeof *B);
    ra = c15RoomAt(me->stan, &me->pos, from);
    if (ra < 0) return 0;
    if (!c15Bg(from, dir, len, &B->bgDist, &B->bgRoom, NULL)) return 0;
    e.x = from->x + dir->x * B->bgDist; e.y = from->y + dir->y * B->bgDist; e.z = from->z + dir->z * B->bgDist;
    r3dWalk(ra, from, &e, &w);
    if (w.bad || !r3dAllReady(&w)) return 0;   /* a room before the hit not loaded: its walls are unknown */
    B->shot.weapon = weapon;
    B->shot.maxdist = B->bgDist;
    if (weapon == 23 && B->shot.maxdist > 300.0f) B->shot.maxdist = 300.0f;   /* chraiDefaultWeaponFireHandler: the same item cap */
    B->shot.gunpos = *from; B->shot.dir = *dir;
    c15RoomProps(&w);
    for (ip = ptr_list_object_lookup_indices; ip && *ip >= 0; ip++)
    {
        PropRecord *pr = &g_Props[*ip]; f32 t; HitThing hit; bool pen = TRUE; s32 blocks = 0, unk44 = 0;
        if (pr == me || pr == bond) continue;
        if (pr->type == PROP_TYPE_CHR)
        {
            if (!pr->chr || pr->chr->actiontype == ACT_DEAD) continue;   /* chrTestHit */
            pen = TRUE;
        }
        else if (pr->type == PROP_TYPE_OBJ || pr->type == PROP_TYPE_WEAPON || pr->type == PROP_TYPE_DOOR)
        {
            if (!pr->obj || !propobjBulletTestable(pr->obj)) continue;   /* sub_GAME_7F04E9BC */
            blocks = propobjBulletBlocksFurther(pr->obj);
        }
        else continue;
        if (!c15PropHit(pr, from, dir, B->shot.maxdist, &t) || t > B->shot.maxdist) continue;
        if (pr->type != PROP_TYPE_CHR)
        {
            ModelNode *node = NULL; f32 tw; s32 win = pr->type == PROP_TYPE_DOOR ? c15DoorWindow(pr->obj, from, dir, B->shot.maxdist, &tw) : -1;
            if (win == 2) continue;                  /* broken window: Bond's ray finds no door geometry there either */
            if (win == 1) { node = pr->obj->model->obj->Switches[3]; t = tw; }
            pen = propobjBulletCountsAsPenetration(pr->obj, node, win >= 0);   /* Bond's rule, with the node when known */
            unk44 = (s32) node;                      /* as Bond's hit: the hit node (objHit's window test) */
        }
        memset(&hit, 0, sizeof hit);
        hit.hitpos.x = from->x + dir->x * t; hit.hitpos.y = from->y + dir->y * t; hit.hitpos.z = from->z + dir->z * t;
        chrpropAddBulletHit(&B->shot, pr, t, 0, NULL, &hit, pr->stan ? pr->stan->room : -1, unk44, NULL, pen, blocks);
    }
    /* where it stops (chraiDefaultWeaponFireHandler): the shoot-through limit
     * reached -> at the furthest counted hit; bulletproof glass -> there;
     * else on through every recorded hit to the BG / nothing */
    limit = bondwalkItemGetObjectsShootThrough(weapon);
    ncount = 0; far = -1.0f;
    for (k = 0; k < (s32) ARRAYCOUNT(B->shot.hits); k++)
    {
        BulletHit *h = &B->shot.hits[k];
        if (!h->prop) continue;
        if (h->countsAsPenetration) { ncount++; if (h->dist > far) { far = h->dist; B->stopProp = h->prop; } }
        if (h->prop->type != PROP_TYPE_CHR && h->prop->obj && propobjBulletBlocksFurther(h->prop->obj) &&
            weapon != ITEM_RUGER && weapon != ITEM_SILVERWPPK && (block < 0.0f || h->dist < block)) { block = h->dist; blockProp = h->prop; }
    }
    if (ncount > 0 && ncount >= limit) { B->stop = far; B->why = 1; }
    else { B->stopProp = NULL; B->stop = B->bgDist; B->why = B->bgRoom > 0 ? 0 : 2; }
    if (blockProp && block <= B->stop) { B->stop = block; B->stopProp = blockProp; B->why = 1; }
    return 1;
}

/* ---------------------------------------------------------------- sight */
/* a sight line eye -> target (Bond above his tile): the same level geometry
 * as the bullets, every non-glass object, door or guard blocks */
s32 g_PortCav15LastWhy;   /* GM-27 test diagnostics: the last tactical line's reason (kC15Why) */
static s32 s_c15TacMode;   /* GM-27: 0 = the v17 line as always; 1 = tactical sight (glass + AI-see-through grates pass); 2 = tactical line of fire (everything solid) */
__attribute__((noipa)) static s32 c15SightLineFrom(PropRecord *me, const coord3d *eye, PropRecord *bond, const coord3d *target, s32 *nrooms);
static s32 c15SightLine(ChrRecord *self, const coord3d *eye, PropRecord *bond, const coord3d *target, s32 *nrooms)
{
    return c15SightLineFrom(self->prop, eye, bond, target, nrooms);
}
/* the same line from any prop standing on / hanging above a tile (v17: autoguns).
 * noipa: with GCC 14.2 -O2 IPA value-range propagation the head-then-chest
 * callers lost the chest answer in ~0.2% of the Archives / Facility / Dam
 * samples (O0, O1+ASan/UBSan, -fno-ipa-vrp and noipa all agree; found by the
 * sight_v17 harness). Costs one plain call per sight ray. */
__attribute__((noipa)) static s32 c15SightLineFrom(PropRecord *me, const coord3d *eye, PropRecord *bond, const coord3d *target, s32 *nrooms)
{
    R3dWalk w; coord3d d; f32 L, bg; s32 ra, rb, room; s16 *ip;
    d.x = target->x - eye->x; d.y = target->y - eye->y; d.z = target->z - eye->z; L = c15Len(&d);
    if (L < 1.0f) return C15_DEGEN;
    d.x /= L; d.y /= L; d.z /= L;
    if (!bond->stan) return C15_NOROOM;
    ra = c15RoomAt(me->stan, &me->pos, eye); rb = c15RoomAt(bond->stan, &bond->pos, target);
    if (ra < 0 || rb < 0) return C15_WALK;
    r3dWalk(ra, eye, target, &w);
    if (w.bad) return C15_WALK;
    if (w.endRoom != rb) return C15_NOTREACHED;
    if (!r3dAllReady(&w)) return C15_UNLOADED;
    if (nrooms) *nrooms = w.n;
    if (!c15Bg(eye, &d, L, &bg, &room, NULL)) return C15_NOBG;
    if (room > 0 && bg < L - 0.5f) return C15_BG;
    c15RoomProps(&w);
    for (ip = ptr_list_object_lookup_indices; ip && *ip >= 0; ip++)
    {
        PropRecord *pr = &g_Props[*ip]; f32 t;
        if (pr == me || pr == bond) continue;
        if (pr->type == PROP_TYPE_CHR) { if (!pr->chr || pr->chr->actiontype == ACT_DEAD) continue; }
        else if (pr->type == PROP_TYPE_OBJ || pr->type == PROP_TYPE_WEAPON || pr->type == PROP_TYPE_DOOR)
        {   /* glass is see-through, everything else solid */
            if (!pr->obj) continue;
            if (s_c15TacMode == 1 && (pr->obj->flags & PROPFLAG_04000000)) continue;   /* GM-27: grates / AI-see-through */
            if (s_c15TacMode != 2 && !propobjBulletCountsAsPenetration(pr->obj, NULL, FALSE)) continue;
        }
        else continue;
        if (c15PropHit(pr, eye, &d, L, &t) && t < L)
        {
            f32 tw; s32 win = pr->type == PROP_TYPE_DOOR ? c15DoorWindow(pr->obj, eye, &d, L, &tw) : -1;
            if (win == 2 || (win == 1 && s_c15TacMode != 2 && !propobjBulletCountsAsPenetration(pr->obj, pr->obj->model->obj->Switches[3], TRUE))) continue;   /* through the door window */
            return C15_PROP;
        }
    }
    return C15_OK;
}

static s32 c15LogOk(void)
{
    if (S.sightLast >= 0 && g_GlobalTimer - S.logTick < 30 && g_GlobalTimer >= S.logTick) return 0;
    S.logTick = g_GlobalTimer; return 1;
}

/* GM-27 (Arkhangelsk tactical layer, port_ark_ai_tac.c): the same 3D line (eyes -> Bond's eyes, then his chest) with
 * no field of view and no cache. mode 1 = sight (glass panes and AI-see-through grates pass), 2 = line of fire (they
 * block). 1 = clear, 0 = blocked, -1 = not traceable here (the caller keeps its floor-line answer). */
s32 portCav15Line3D(ChrRecord *self, PropRecord *bond, s32 mode)
{
    coord3d eye, chest; s32 why, why2, n = 0;
    if (!self || !self->prop || !self->prop->stan || !bond) return -1;
    eye.x = self->prop->pos.x; eye.z = self->prop->pos.z; eye.y = self->ground + self->chrheight - C15_EYE_DROP;
    chest = bond->pos; chest.y -= C15_CHEST_DY;
    s_c15TacMode = mode;
    why = c15SightLine(self, &eye, bond, &bond->pos, &n);
    if (why != C15_OK && why != C15_UNLOADED && why != C15_WALK && why != C15_NOBG)
    {
        why2 = c15SightLine(self, &eye, bond, &chest, &n);
        if (why2 == C15_OK || why2 == C15_UNLOADED || why2 == C15_WALK || why2 == C15_NOBG) why = why2;
    }
    s_c15TacMode = 0;
    g_PortCav15LastWhy = why;
    if (why == C15_OK) return 1;
    return (why == C15_BG || why == C15_PROP || why == C15_NOTREACHED) ? 0 : -1;
}

/* GM-27: one target only, dyWorld below Bond's eyes (the partial-cover test): 1 clear, 0 blocked, -1 not traceable */
s32 portCav15Line3DAt(ChrRecord *self, PropRecord *bond, s32 mode, f32 dyWorld)
{
    coord3d eye, tgt; s32 why, n = 0;
    if (!self || !self->prop || !self->prop->stan || !bond) return -1;
    eye.x = self->prop->pos.x; eye.z = self->prop->pos.z; eye.y = self->ground + self->chrheight - C15_EYE_DROP;
    tgt = bond->pos; tgt.y -= dyWorld;
    s_c15TacMode = mode;
    why = c15SightLine(self, &eye, bond, &tgt, &n);
    s_c15TacMode = 0;
    if (why == C15_OK) return 1;
    return (why == C15_BG || why == C15_PROP || why == C15_NOTREACHED) ? 0 : -1;
}

/* v17: the 3D sight answer for any chr, cached per chr slot like the soldier's */
static s32 c17Sees(ChrRecord *self, PropRecord *bond, s32 stock)
{
    PropRecord *me = self->prop; C17Sight *c = c17Slot(self); f32 mx, my, mz, gx, gy, gz;
    if (!c) { V.failStock++; return stock; }
    mx = bond->pos.x - c->bx; my = bond->pos.y - c->by; mz = bond->pos.z - c->bz;
    gx = me->pos.x - c->gx; gy = me->pos.y - c->gy; gz = me->pos.z - c->gz;
    if (c->tick == 0 || g_GlobalTimer - c->tick >= C15_SIGHT_TICKS || g_GlobalTimer < c->tick ||
        mx * mx + my * my + mz * mz > C15_SIGHT_MOVE * C15_SIGHT_MOVE || gx * gx + gy * gy + gz * gz > C15_SIGHT_MOVE * C15_SIGHT_MOVE)
    {
        coord3d eye, chest; s32 why, why2, n = 0;
        eye.x = me->pos.x; eye.z = me->pos.z; eye.y = self->ground + self->chrheight - C15_EYE_DROP;
        chest = bond->pos; chest.y -= C15_CHEST_DY;
        why = c15SightLine(self, &eye, bond, &bond->pos, &n);
        if (why != C15_OK && why != C15_UNLOADED && why != C15_WALK && why != C15_NOBG)
        {
            why2 = c15SightLine(self, &eye, bond, &chest, &n);
            if (why2 == C15_OK || why2 == C15_UNLOADED || why2 == C15_WALK || why2 == C15_NOBG) why = why2;
        }
        V.rays++;
        c->tick = g_GlobalTimer ? g_GlobalTimer : 1;
        c->bx = bond->pos.x; c->by = bond->pos.y; c->bz = bond->pos.z; c->gx = me->pos.x; c->gy = me->pos.y; c->gz = me->pos.z;
        c->why = why;
        c->res = why == C15_OK ? 1 : (why == C15_UNLOADED || why == C15_WALK || why == C15_NOBG) ? -1 : 0;
        if (c->res != c->last)
        {
            if (c->res != (stock != 0) && c17LogOk())
                printf(C17 ": chr %d %s (3D: %s; stock floor line: %s)\n", (s32) self->chrnum,
                       c->res > 0 ? "sees Bond" : c->res == 0 ? "does not see Bond" : "sight not traceable",
                       kC15Why[why], stock ? "seen" : "not seen");
            c->last = c->res;
        }
    }
    if (c->res < 0) { extern s32 portSurbunkSightFallback(PropRecord *, PropRecord *, s32); V.failStock++; return portSurbunkSightFallback(me, bond, stock); }
    if (c->res) V.seen3d++; else V.lost3d++;
    return c->res;
}

/** chrCanSeeBond's line test. stock = the stock floor-line result; every chr
 * but our soldier gets it back unchanged. */
s32 portCav15Sees(ChrRecord *self, PropRecord *bond, s32 stock)
{
    PropRecord *me; f32 mx, my, mz, gx, gy, gz;
    if (!bond || !c15Applies(self)) return stock;
    if (V.armed && !c17Noticed(self) && !c17InFov(self, bond))
    {   /* v17 stealth: an unalerted guard does not see behind / beside him */
        V.fovBlocked++;
        return 0;
    }
    if (!c15Ours(self)) return c17Sees(self, bond, stock);
    me = self->prop;
    mx = bond->pos.x - S.bx; my = bond->pos.y - S.by; mz = bond->pos.z - S.bz;
    gx = me->pos.x - S.gx; gy = me->pos.y - S.gy; gz = me->pos.z - S.gz;
    if (S.sightTick == 0 || g_GlobalTimer - S.sightTick >= C15_SIGHT_TICKS || g_GlobalTimer < S.sightTick ||
        mx * mx + my * my + mz * mz > C15_SIGHT_MOVE * C15_SIGHT_MOVE || gx * gx + gy * gy + gz * gz > C15_SIGHT_MOVE * C15_SIGHT_MOVE)
    {
        coord3d eye, chest; s32 why, why2, n = 0;
        eye.x = me->pos.x; eye.z = me->pos.z; eye.y = self->ground + self->chrheight - C15_EYE_DROP;
        chest = bond->pos; chest.y -= C15_CHEST_DY;
        why = c15SightLine(self, &eye, bond, &bond->pos, &n);
        if (why != C15_OK && why != C15_UNLOADED && why != C15_WALK && why != C15_NOBG)
        {
            why2 = c15SightLine(self, &eye, bond, &chest, &n);
            if (why2 == C15_OK || why2 == C15_UNLOADED || why2 == C15_WALK || why2 == C15_NOBG) why = why2;
        }
        S.rays++;
        S.sightTick = g_GlobalTimer ? g_GlobalTimer : 1;
        S.bx = bond->pos.x; S.by = bond->pos.y; S.bz = bond->pos.z; S.gx = me->pos.x; S.gy = me->pos.y; S.gz = me->pos.z;
        S.sightWhy = why;
        S.sightRes = why == C15_OK ? 1 : (why == C15_UNLOADED || why == C15_WALK || why == C15_NOBG) ? -1 : 0;   /* -1: stock */
        if (S.sightRes == 1 && S.sightLast != 1 && c15LogOk())
        {
            S.sightLast = 1;
            printf(C15 ": soldier sees Bond (3D, Bond's room %d, %d rooms, height %+.0f)\n", bond->stan ? (s32) bond->stan->room : -1, n,
                   (eye.y - bond->pos.y) / get_room_data_float2());
        }
        else if (S.sightRes == 0 && S.sightLast != 0 && c15LogOk())
        {
            S.sightLast = 0;
            printf(C15 ": soldier lost Bond (%s)\n", kC15Why[why]);
        }
        else if (S.sightRes < 0 && S.sightLast != 2 && c15LogOk())
        {
            S.sightLast = 2;
            printf(C15 ": sight line not traceable (%s): stock floor-line answer\n", kC15Why[why]);
        }
    }
    if (S.sightRes < 0) { S.failStock++; if (stock) S.seenStock++; return stock; }
    if (S.sightRes) S.seen3d++; else S.lost3d++;
    return S.sightRes;
}

/** the firing check (chrlvAttackRelated7F0292A8, target Bond): would a
 * player-rules bullet from the gun hand get to Bond's body. stock = the stock
 * result, returned for every other chr and when the line cannot be traced. */
s32 portCav15FireLine(ChrRecord *self, coord3d *from, s32 stock)
{
    PropRecord *bond = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL; s32 k, traced = 0;
    ITEM_IDS weapon;
    if (!bond || !from || !c15Applies(self)) return stock;
    weapon = c17Weapon(self);
    if (c15Ours(self)) S.aims++; else V.aims++;
    for (k = 0; k < 2; k++)
    {
        coord3d t = bond->pos, d; f32 L; C15Bullet B;
        if (k) t.y -= C15_CHEST_DY;
        d.x = t.x - from->x; d.y = t.y - from->y; d.z = t.z - from->z; L = c15Len(&d);
        if (L < 1.0f) { if (c15Ours(self)) S.aimsClear++; else V.aimsClear++; return 1; }
        d.x /= L; d.y /= L; d.z /= L;
        if (!c15BulletTrace(self, from, &d, L + 2.0f * C15_BOND_R, weapon, &B)) continue;
        traced = 1;
        if (B.stop >= L - C15_BOND_R) { if (c15Ours(self)) S.aimsClear++; else V.aimsClear++; return 1; }
    }
    return traced ? 0 : stock;
}

/* v17: the v15.1 gun-hand test for any chr (quiet: counters, rare log) */
static s32 c17GunLine(ChrRecord *self, coord3d *muzzle, s32 stock)
{
    coord3d from, d; f32 L; C15Bullet B;
    from.x = self->prop->pos.x; from.y = muzzle->y; from.z = self->prop->pos.z;
    d.x = muzzle->x - from.x; d.y = 0.0f; d.z = muzzle->z - from.z; L = c15Len(&d);
    V.gunTests++;
    if (L < 1.0f) return 1;
    d.x /= L; d.z /= L;
    if (!c15BulletTrace(self, &from, &d, L, c17Weapon(self), &B)) return stock;
    if (B.stop >= L - 0.5f)
    {
        if (!stock) { V.gunFixed++; if (c17LogOk()) printf(C17 ": chr %d: muzzle over open air (stock floor test would cancel the shot): fires\n", (s32) self->chrnum); }
        return 1;
    }
    V.gunBlocked++;
    if (stock && c17LogOk()) printf(C17 ": chr %d: muzzle behind %s: no shot\n", (s32) self->chrnum, B.why == 1 ? "an object/door/guard" : "level geometry");
    return 0;
}

/** caverns_v15.1: the gun-hand test of chrlvFireWeaponRelated (stock: a 2D
 * floor line from his feet to the gun's muzzle, CDTYPE_DOORS; it fails as
 * soon as the muzzle is out over a floor edge). On the shaft ramp the stock
 * walk/run-and-fire attacks carry him to the ramp edge; aiming across the
 * shaft his muzzle (40+ in front of him) is then above the open shaft, the
 * stock test cancels every shot (firecount--, no muzzle flash) and he only
 * aims. For our soldier: a player-rules bullet from his body (his position,
 * at the muzzle's height) to the muzzle: level geometry, solid objects,
 * doors and guards between them stop it (the gun never pokes through a
 * wall); open air does not. stock = the stock result, returned for every
 * other chr and when the line cannot be traced (fail closed). */
s32 portCav15GunLine(ChrRecord *self, coord3d *muzzle, s32 stock)
{
    coord3d from, d; f32 L; C15Bullet B;
    if (!muzzle || !c15Applies(self)) return stock;
    if (!c15Ours(self)) return c17GunLine(self, muzzle, stock);
    from.x = self->prop->pos.x; from.y = muzzle->y; from.z = self->prop->pos.z;
    d.x = muzzle->x - from.x; d.y = 0.0f; d.z = muzzle->z - from.z; L = c15Len(&d);
    S.gunTests++;
    if (L < 1.0f) { S.gunClear++; return 1; }
    d.x /= L; d.z /= L;
    if (!c15BulletTrace(self, &from, &d, L, S.weapon, &B))
    {
        S.gunStock++;
        if (S.gunLast != 3) { S.gunLast = 3; printf(C15 ": gun-hand line not traceable: stock floor line\n"); }
        return stock;
    }
    if (B.stop >= L - 0.5f)
    {
        S.gunClear++;
        if (!stock) S.gunFixed++;
        if (!stock && S.gunLast != 1 && (g_GlobalTimer - S.gunLogTick >= 120 || g_GlobalTimer < S.gunLogTick))
        {
            S.gunLogTick = g_GlobalTimer; S.gunLast = 1;
            printf(C15 ": muzzle %.0f in front of him over open air (stock floor test would cancel the shot): fires\n", L / get_room_data_float2());
        }
        return 1;
    }
    S.gunBlocked++;
    if (S.gunLast != 0 && (g_GlobalTimer - S.gunLogTick >= 120 || g_GlobalTimer < S.gunLogTick))
    {
        S.gunLogTick = g_GlobalTimer; S.gunLast = 0;
        printf(C15 ": muzzle behind %s %.0f in front of him: no shot\n", B.why == 1 ? "an object/door/guard" : "level geometry", B.stop / get_room_data_float2());
    }
    return 0;
}

/** the bullet (chrlvFireWeaponRelated, after the stock floor trace): replaces
 * *end / *endstan / stanSavedColl_posData with the player-rules bullet along
 * the stock aim. 0 = not ours / not traceable: stock kept. */
s32 portCav15ShotEnd(ChrRecord *self, coord3d *from, coord3d *dir, coord3d *end, StandTile **endstan, s32 item)
{
    C15Bullet B; f32 l2, back; s32 k;
    s32 ours;
    if (!from || !dir || !end || !c15Applies(self)) return 0;
    ours = c15Ours(self);
    if (ours) S.shots++; else V.shots++;
    l2 = dir->x * dir->x + dir->y * dir->y + dir->z * dir->z;
    if (item == ITEM_ROCKETLAUNCH || item == ITEM_GRENADELAUNCH || l2 < 0.81f || l2 > 1.21f ||
        !c15BulletTrace(self, from, dir, C15_SHOT_LEN, (ITEM_IDS) item, &B))
    {
        if (!ours) return 0;
        S.shotsStock++;
        if (S.shotLast != 3) { S.shotLast = 3; printf(C15 ": shot not traceable (item %d): stock floor line\n", item); }
        return 0;
    }
    /* glass and other passed objects before the stop take the stock shot damage */
    for (k = 0; k < (s32) ARRAYCOUNT(B.shot.hits); k++)
    {
        BulletHit *h = &B.shot.hits[k];
        if (!h->prop || h->prop == B.stopProp || h->dist > B.stop) continue;
        if ((h->prop->type == PROP_TYPE_OBJ || h->prop->type == PROP_TYPE_WEAPON) && h->prop->obj)
        {
            chrobjMaybeDetonateObjectIfFlags(h->prop->obj, gunItemGetDestructionAmount((ITEM_IDS) item), &h->hit.hitpos, (ITEM_IDS) item, get_cur_playernum());
            if (ours) S.glassHits++;
        }
        else if (h->prop->type == PROP_TYPE_DOOR && h->prop->obj && h->unk44 && !h->countsAsPenetration &&
                 h->unk44 == h->prop->obj->model->obj->Switches[3])
        {   /* objHit: a door window hit, three break it (sub_GAME_7F04DD68) */
            DoorRecord *door = (DoorRecord *) h->prop->obj;
            chrobjMaybeDetonateObjectIfFlags(h->prop->obj, gunItemGetDestructionAmount((ITEM_IDS) item), &h->hit.hitpos, (ITEM_IDS) item, get_cur_playernum());
            door->unkbd++;
            if (door->unkbd >= 3) sub_GAME_7F04DD68(door);
            if (ours) S.windowHits++;
        }
    }
    back = B.stop - C15_BACKOFF;
    if (back < 0.0f) back = 0.0f;
    end->x = from->x + dir->x * back; end->y = from->y + dir->y * back; end->z = from->z + dir->z * back;
    stanSavedColl_posData = B.stopProp;
    if (endstan)
    {
        if (B.why == 1) *endstan = B.stopProp->stan;
        else if (B.why == 0 && B.bgRoom > 0 && B.bgRoom < (s32)(sizeof firststaninroom / sizeof firststaninroom[0]) &&
                 firststaninroom[B.bgRoom] && firststaninroom[B.bgRoom]->room == B.bgRoom) *endstan = firststaninroom[B.bgRoom];
        else *endstan = NULL;   /* nothing hit: no spark (stock: sp254 NULL) */
    }
    if (!ours)
    {
        if (B.why == 0) V.shotsBg++; else if (B.why == 1) V.shotsProp++; else V.shotsOpen++;
        return 1;
    }
    if (B.why == 0) S.shotsBg++; else if (B.why == 1) S.shotsProp++; else S.shotsOpen++;
    if (B.why != S.shotLast && (g_GlobalTimer - S.shotLogTick >= 120 || g_GlobalTimer < S.shotLogTick))
    {
        S.shotLogTick = g_GlobalTimer; S.shotLast = B.why;
        printf(C15 ": soldier's bullet %s %.0f (pitch %+.2f)\n", B.why == 0 ? "hits level geometry at" : B.why == 1 ? "stops in an object/door/guard at" : "flies clear for",
               B.stop / get_room_data_float2(), dir->y);
    }
    return 1;
}

/** chr.c: 1 = draw this chr with the yellow tint */
s32 portCav15Tint(ChrRecord *chr)
{
    return c15Ours(chr);
}

/* ---------------------------------------------------------------- console */
/* caverns_soldat: Bond to the lower ramp of the shaft (at pad 232, about 225
 * below the soldier and across the shaft; test_caverns.c: seen in 3D from
 * there), facing him. Queued by the
 * console, run by portCavernsTick on the game thread (lv.c). Only Bond's
 * position / tile / view change. */
static const f32 kC15Spot[3] = { 231.0f, 0.0f, 664.0f };   /* authored x, -, z; room PLACE.room */
static s32 s_c15Cmd;
extern void portConPrintf(s32 showmsg, const char *fmt, ...);
extern bool chrAdjustPosForSpawn(coord3d *pos, StandTile **stan, f32 radius, bool allowonscreen);
s32 portCavernsConCmd(const char *cmd)
{
    if (!cmd || strcmp(cmd, "caverns_soldat") != 0 || !S.level || lvlGetCurrentStageToLoad() != LEVELID_CAVERNS) return 0;
    if (!S.armed) { portConPrintf(1, "caverns_soldat: Caverns is loaded, but the extra soldier is only there on 007."); return 1; }
    s_c15Cmd = 1;
    return 1;
}
void portCavernsTick(void)
{
    f32 s = get_room_data_float2(), y, dx, dz, th; PropRecord *bp; coord3d pos; StandTile *stan; u8 rooms[2];
    ChrRecord *c = S.rec ? S.rec->Data : NULL;
    if (!s_c15Cmd) return;
    s_c15Cmd = 0;
    if (!S.armed || !g_CurrentPlayer || !g_CurrentPlayer->prop || lvlGetCurrentStageToLoad() != LEVELID_CAVERNS) return;
    if (g_CurrentPlayer->bonddead || g_CameraMode != CAMERAMODE_FP)
    {
        portConPrintf(1, "caverns_soldat: geht gerade nicht (Bond tot oder Zwischensequenz)");
        return;
    }
    bp = g_CurrentPlayer->prop;
    rooms[0] = (u8) s_c15Place->room; rooms[1] = 0xff;
    pos.x = kC15Spot[0] * s; pos.y = 0.0f; pos.z = kC15Spot[2] * s;
    stan = stanFindTileBelowPos(&pos, rooms, &y);
    if (!stan || stan->room != s_c15Place->room || !chrAdjustPosForSpawn(&pos, &stan, 0.0f, TRUE) || !stan || stan->room != s_c15Place->room)
    {
        portConPrintf(1, "caverns_soldat: kein freier Platz im Schacht - Bond bleibt wo er ist");
        printf(C15 ": caverns_soldat: no free spot\n");
        return;
    }
    bp->pos = pos; bp->stan = stan;
    g_CurrentPlayer->field_488.collision_position.x = pos.x;
    g_CurrentPlayer->field_488.collision_position.y = pos.y;
    g_CurrentPlayer->field_488.collision_position.z = pos.z;
    g_CurrentPlayer->field_488.current_tile_ptr = stan;
    if (c && c->prop) { dx = c->prop->pos.x - pos.x; dz = c->prop->pos.z - pos.z; }
    else { dx = g_CurrentSetup.pads[s_c15Place->pad].pos.x - pos.x; dz = g_CurrentSetup.pads[s_c15Place->pad].pos.z - pos.z; }
    th = atan2f(-dx, dz) * (180.0f / 3.14159265f);   /* view (-sin, cos): bondview2.c */
    if (th < 0.0f) th += 360.0f;
    g_CurrentPlayer->vv_theta = th; g_CurrentPlayer->vv_verta = 0.0f;
    printf(C15 ": caverns_soldat: Bond at (%.0f %.0f) room %d, facing the soldier (theta %.0f)\n", pos.x / s, pos.z / s, (s32) stan->room, th);
    portConPrintf(1, "caverns_soldat: Bond auf der unteren Schachtrampe (room %d), Blick hoch zum gelben Soldaten", (s32) stan->room);
}

/* tests: counters */
s32 portCav15Stats(s32 *chrnum, s32 *armed, s32 *seenStock, s32 *seen3d, s32 *shots)
{
    if (chrnum) *chrnum = S.chrnum;
    if (armed) *armed = S.armed;
    if (seenStock) *seenStock = S.seenStock;
    if (seen3d) *seen3d = S.seen3d;
    if (shots) *shots = S.shots;
    return 1;
}

/* v17 tests / console: counters */
s32 portSight17NotHostile(ChrRecord *c) { return c ? c17NotHostile(c) : -1; }
s32 portSight17Stats(s32 *armed, s32 *rays, s32 *seen3d, s32 *lost3d, s32 *fovBlocked, s32 *shots, s32 *gunFixed, s32 *failStock)
{
    if (armed) *armed = V.armed;
    if (rays) *rays = V.rays;
    if (seen3d) *seen3d = V.seen3d;
    if (lost3d) *lost3d = V.lost3d;
    if (fovBlocked) *fovBlocked = V.fovBlocked;
    if (shots) *shots = V.shots;
    if (gunFixed) *gunFixed = V.gunFixed;
    if (failStock) *failStock = V.failStock;
    return 1;
}

/* ---------------------------------------------------------------- v17 autoguns */
/* propobj.c autogun sight (via portControlGunSight for every gun that is not
 * a Control v10/v14 roof gun): parity with the v17 guard rule. Same 3D line
 * (portals, the player's BG bullet search, glass passes, objects / doors /
 * guards block, door windows like Bond) from the gun's position to Bond's
 * eye or chest, inside the stock yaw window (yawOk; the stock aim distance
 * and the +-70 deg tracking cone were already passed by the caller). A gun
 * has no field-of-view cone of its own beyond the stock one. Cached per gun
 * like a guard's answer; not traceable / cache full -> the stock answer. */
#define C17_GUNS 64
static struct { ObjectRecord *obj; s32 tick, res; f32 bx, by, bz; } s_c17Gun[C17_GUNS];
static s32 s_c17GunLevel = -1;
s32 portSight17GunSight(ObjectRecord *obj, PropRecord *gunprop, PropRecord *player, s32 yawOk, s32 stockLos)
{
    s32 i, k = -1, why, why2; coord3d chest; f32 mx, my, mz;
    if (!V.armed || !obj || !gunprop || !player || gunprop->obj != obj || !gunprop->stan || !player->stan) return stockLos;
    if (V.forced <= 0 && (!c15Is007() || getPlayerCount() != 1)) return stockLos;
    if (!yawOk) return 0;   /* stock: outside the yaw window the floor test is not even run */
    if (s_c17GunLevel != lvlGetCurrentStageToLoad()) { memset(s_c17Gun, 0, sizeof s_c17Gun); s_c17GunLevel = lvlGetCurrentStageToLoad(); }
    for (i = 0; i < C17_GUNS; i++)
    {
        if (s_c17Gun[i].obj == obj) { k = i; break; }
        if (!s_c17Gun[i].obj && k < 0) k = i;
    }
    if (k < 0) return stockLos;   /* more guns than the cache: stock (logged once) */
    if (s_c17Gun[k].obj != obj) { memset(&s_c17Gun[k], 0, sizeof s_c17Gun[k]); s_c17Gun[k].obj = obj; }
    mx = player->pos.x - s_c17Gun[k].bx; my = player->pos.y - s_c17Gun[k].by; mz = player->pos.z - s_c17Gun[k].bz;
    if (s_c17Gun[k].tick == 0 || g_GlobalTimer - s_c17Gun[k].tick >= C15_SIGHT_TICKS || g_GlobalTimer < s_c17Gun[k].tick ||
        mx * mx + my * my + mz * mz > C15_SIGHT_MOVE * C15_SIGHT_MOVE)
    {
        chest = player->pos; chest.y -= C15_CHEST_DY;
        why = c15SightLineFrom(gunprop, &gunprop->pos, player, &player->pos, NULL);
        if (why != C15_OK && why != C15_UNLOADED && why != C15_WALK && why != C15_NOBG)
        {
            why2 = c15SightLineFrom(gunprop, &gunprop->pos, player, &chest, NULL);
            if (why2 == C15_OK || why2 == C15_UNLOADED || why2 == C15_WALK || why2 == C15_NOBG) why = why2;
        }
        V.gunRays++;
        s_c17Gun[k].tick = g_GlobalTimer ? g_GlobalTimer : 1;
        s_c17Gun[k].bx = player->pos.x; s_c17Gun[k].by = player->pos.y; s_c17Gun[k].bz = player->pos.z;
        s_c17Gun[k].res = why == C15_OK ? 1 : (why == C15_UNLOADED || why == C15_WALK || why == C15_NOBG) ? -1 : 0;
        if ((s_c17Gun[k].res > 0) != (stockLos != 0) && s_c17Gun[k].res >= 0 && c17LogOk())
            printf(C17 ": autogun %s Bond (3D: %s; stock floor line: %s)\n", s_c17Gun[k].res ? "sees" : "does not see", kC15Why[why], stockLos ? "seen" : "not seen");
    }
    if (s_c17Gun[k].res < 0) return stockLos;
    return s_c17Gun[k].res;
}

/** SurBunk native (007, one player): a CCTV camera sees Bond only on a real 3D line from its lens (the stock test is a
 * 2D floor line, which in the merged level runs through the other part lying below / above). Inside the stock cone
 * and range only (stock != 0); cached per camera like a gun. Not traceable -> stock, but never across the parts. */
#define C17_CAMS 32
static struct { ObjectRecord *obj; s32 tick, res; f32 bx, by, bz; } s_c17Cam[C17_CAMS];
static s32 s_c17CamLevel = -1;
s32 portSight17CctvSight(PropRecord *cam, PropRecord *player, s32 stock)
{
    extern s32 portSurbunkNativeLive(void);
    extern s32 portSurbunkSightFallback(PropRecord *, PropRecord *, s32);
    ObjectRecord *obj; s32 i, k = -1, why, why2; coord3d chest; f32 mx, my, mz;
    if (!stock || !cam || !player || !(obj = (ObjectRecord *)cam->obj) || !cam->stan || !player->stan) return stock;
    { static s32 on = -1; if (on < 0) { const char *v = getenv("GE_SBN_SIGHTFIX"); on = !(v && v[0] == '0'); } if (!on) return stock; }   /* A/B: 0 = stock */
    if (!portSurbunkNativeLive() || lvlGetCurrentStageToLoad() != LEVELID_SURFACE || !c15Is007() || getPlayerCount() != 1) return stock;
    if (s_c17CamLevel != lvlGetCurrentStageToLoad() || g_GlobalTimer < 30) { memset(s_c17Cam, 0, sizeof s_c17Cam); s_c17CamLevel = lvlGetCurrentStageToLoad(); }
    for (i = 0; i < C17_CAMS; i++)
    {
        if (s_c17Cam[i].obj == obj) { k = i; break; }
        if (!s_c17Cam[i].obj && k < 0) k = i;
    }
    if (k < 0) return portSurbunkSightFallback(cam, player, stock);
    if (s_c17Cam[k].obj != obj) { memset(&s_c17Cam[k], 0, sizeof s_c17Cam[k]); s_c17Cam[k].obj = obj; }
    mx = player->pos.x - s_c17Cam[k].bx; my = player->pos.y - s_c17Cam[k].by; mz = player->pos.z - s_c17Cam[k].bz;
    if (s_c17Cam[k].tick == 0 || g_GlobalTimer - s_c17Cam[k].tick >= C15_SIGHT_TICKS || g_GlobalTimer < s_c17Cam[k].tick ||
        mx * mx + my * my + mz * mz > C15_SIGHT_MOVE * C15_SIGHT_MOVE)
    {
        chest = player->pos; chest.y -= C15_CHEST_DY;
        why = c15SightLineFrom(cam, &cam->pos, player, &player->pos, NULL);
        if (why != C15_OK && why != C15_UNLOADED && why != C15_WALK && why != C15_NOBG)
        {
            why2 = c15SightLineFrom(cam, &cam->pos, player, &chest, NULL);
            if (why2 == C15_OK || why2 == C15_UNLOADED || why2 == C15_WALK || why2 == C15_NOBG) why = why2;
        }
        s_c17Cam[k].tick = g_GlobalTimer ? g_GlobalTimer : 1;
        s_c17Cam[k].bx = player->pos.x; s_c17Cam[k].by = player->pos.y; s_c17Cam[k].bz = player->pos.z;
        s_c17Cam[k].res = why == C15_OK ? 1 : (why == C15_UNLOADED || why == C15_WALK || why == C15_NOBG) ? -1 : 0;
        if (s_c17Cam[k].res == 0 && c17LogOk())
            printf(C17 ": camera (pad %d, room %d) does not see Bond in room %d (3D: %s; stock floor line: seen)\n", obj->pad, (s32)cam->stan->room, (s32)player->stan->room, kC15Why[why]);
    }
    if (s_c17Cam[k].res < 0) return portSurbunkSightFallback(cam, player, stock);
    return s_c17Cam[k].res;
}

