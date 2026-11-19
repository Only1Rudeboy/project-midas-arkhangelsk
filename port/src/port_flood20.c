/*
 * port_flood20.c - flood_v20: the Caverns pump hall floods (007, solo only).
 *
 * Trigger: the FIRST TWO pump controls Bond meets on his way from the start
 * (the destroy-objective targets whose room is nearest to the spawn room on
 * the portal graph; exactly two must share that room) are both destroyed.
 * Then water rises from the lowest point: first the pump hall (the rooms of
 * that objective's targets), then it spills over the doorway sill into the
 * spiral shaft (the first room beyond the hall, away from the start, whose
 * floor spans a large height), then hall + shaft rise together until just
 * below the top end of the shaft (its highest floor, never above the lowest
 * opening to a room that is not flooded). The start side stays dry: the
 * hall door towards the start closes and locks once Bond is inside (not
 * while he is still on the dry side, so he can never be shut out of the
 * rest of the level). The doors between hall and shaft are held open.
 *
 * Everything is found by CONTENT at stage setup (setup objectives, tags,
 * pads, the BG portal table) and at the first tick after the objects exist
 * (doors by their portal); nothing is a fixed record, pad or room number.
 * Anything that does not fit: no flood, stock Caverns, a flood_v20: line.
 *
 * Rise (world units = cm; constants below): hall 20 cm/s up to the sill,
 * the spill into the shaft pit 50 cm/s, then hall + shaft together 25 cm/s.
 * Caverns real geometry (flood harness): hall 4.7 m in ~23 s, the low
 * doorway is under water after ~35 s, the hall ceiling after ~44 s, the
 * water is at its top after ~2 min 40 s (the exact seconds are logged).
 *
 * Bond (bondview2.c hooks):
 *   buoyancy  his floor height is raised to the water surface minus his eye
 *             height plus F20_EYE_ABOVE (head out of the water) wherever the
 *             geometry above leaves room for his head (a vertical ray through
 *             the rooms, port_ray3d.h); the stock eye-height lag makes the
 *             rise smooth. Where the ceiling is lower he is held under it.
 *   descent   water physics, not a wall: from the shaft Bond can never step
 *             onto a floor spot where his head would be under water with no
 *             air above (blocked like a wall, the move is undone). So he can
 *             swim along the surface but never back down; from the hall or
 *             its doorway (no air) he can always move, to get out.
 *   drowning  head under water: F20_AIR_TICKS of breath, then gas-style
 *             damage (armour not used) every second with a cough; blue
 *             underwater screen tint, darker as the air runs out; HUD
 *             warnings (EN/DE); a splash when he falls into the water.
 * Guards: they cannot swim. A guard whose head is under water for
 *   F20_GUARD_AIR drowns (three stock hit reactions one second apart, the
 *   last is the stock death). Sight, hearing, aim: stock / v17 (the water
 *   does not block sight). Objectives: stock.
 * Water surface: a translucent animated grid per flooded room, drawn in the
 *   room's own translucent pass (bg.c: same scissor / portal visibility, the
 *   room's fog, sorted with the room's glass), clipped at the portals
 *   between flooded rooms so no spot is drawn twice.
 * Test: console "caverns_flut" (Bond next to the trigger pumps),
 *   "caverns_flut start" (flood now), "caverns_flut vor" (+30 s),
 *   "caverns_flut status".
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
#include "bondaicommands.h"
#include "game/player.h"
#include "game/lv.h"
#include "game/bondview.h"
#include "snd.h"
#include "music.h"

extern bool bgTestBulletHitBackground(coord3d *from, coord3d *to, s32 roomnum, struct HitThing *hit);
extern void roomGetProps(s32 *rooms);
extern s16 *ptr_list_object_lookup_indices;
extern PropRecord g_Props[];
extern void chraiGetCollisionBounds(PropRecord *p, struct rect4f **poly, s32 *edges, f32 *top, f32 *bot);
extern s32 doSegmentsIntersect(f32, f32, f32, f32, f32, f32, f32, f32);
extern f32 calculateSegmentIntersectionFraction(coord2d *, coord2d *, coord2d *, coord2d *);
extern s32 lvlGetCurrentStageToLoad(void);
extern DIFFICULTY lvlGetSelectedDifficulty(void);
extern s32 lvlGetControlsLockedFlag(void);
extern f32 get_room_data_float2(void);
extern s32 g_MaxNumRooms;
extern s32 g_GlobalTimer;
extern s32 g_ClockTimer;
extern enum CAMERAMODE g_CameraMode;
extern struct player *g_CurrentPlayer;
extern stagesetup g_CurrentSetup;
extern s32 getPlayerCount(void);
extern ChrRecord *g_ChrSlots;
extern s32 g_NumChrSlots;
extern bool g_PlayerInvincible;
extern s32 g_FogSkyIsEnabled;
extern void *memset(void *, int, size_t);
extern void *memcpy(void *, const void *, size_t);
extern int strcmp(const char *, const char *);
extern f32 atan2f(f32 y, f32 x);
extern ObjectRecord *objFindByTagId(s32 TagID);
extern bool objIsHealthy(ObjectRecord *self);
extern void doorActivate(DoorRecord *door, DOORSTATE State);
extern bool handles_shot_actors(ChrRecord *self, s32 hitpart, coord3d *vector, s32 weaponid, bool isPlayer);
extern void record_damage_kills(f32 damage_amount, f32 vectorx, f32 vectorz, s32 playerid, s32 affects_armor);
extern f32 bondviewGetPlayerDuckingHeightRelated(struct player *player);
extern void hudmsgTopShow(char *string);
extern s32 display_upper_text_window;
extern s32 portLangCfg(void);
extern void portConPrintf(s32 showmsg, const char *fmt, ...);
extern bool chrAdjustPosForSpawn(coord3d *pos, StandTile **stan, f32 radius, bool allowonscreen);
extern f32 gunItemGetDestructionAmount(ITEM_IDS item);
extern Vtx *dynAllocateVertices(s32 count);
extern Gfx *applyRoomMatrixToDisplayList(Gfx *DL, s32 index);
extern s16 viGetViewLeft(void);
extern s16 viGetViewTop(void);
extern s16 viGetViewWidth(void);
extern s16 viGetViewHeight(void);
#include "port_ray3d.h"

#define F20 "flood_v20"
/* rise, world units (cm) per second */
#define F20_RATE_HALL 20.0f      /* the hall up to the doorway sill */
#define F20_RATE_SPILL 50.0f     /* over the sill into the shaft pit */
#define F20_RATE_JOINT 25.0f     /* hall + shaft together */
#define F20_TOP_MARGIN 15.0f     /* authored units the water stays below the top end of the shaft (~56 cm) */
#define F20_SHAFT_SPAN 300.0f    /* authored: a room whose pad floors span this much height is the shaft */
#define F20_SEARCH_DEPTH 4       /* rooms between the hall and the shaft at most */
/* Bond */
#define F20_EYE_ABOVE 6.0f       /* world: eye above the surface while floating */
#define F20_HEAD 14.0f           /* world: room above the eye a ceiling must leave */
#define F20_CEIL_SCAN 2500.0f    /* world: how far up the air test looks */
#define F20_AIR_TICKS (15 * 60)  /* breath */
#define F20_DROWN_PERIOD 60      /* one damage step per second ... */
#define F20_DROWN_DAMAGE 0.125f  /* ... 1/8 of full health (stock gas step) */
#define F20_SPLASH_SPEED 2.0f    /* fall speed (field_7C) for a splash */
/* guards */
#define F20_GUARD_AIR (10 * 60)
#define F20_GUARD_PERIOD 60
#define F20_GUARD_STEPS 3
#define F20_GUARD_TABLE 64       /* guards under water at the same time (more: logged, they wait) */
/* the surface */
#define F20_GRID 7               /* cells per side (8 x 8 vertices: two rows fit one 16-vertex load) */
#define F20_ALPHA 140            /* of 255 */
#define F20_MAX_ROOMS 256

enum { F20_IDLE = 0, F20_RUN };
enum { F20_ROLE_NONE = 0, F20_ROLE_HALL, F20_ROLE_CONN, F20_ROLE_SHAFT };
enum { F20_MSG_START = 0, F20_MSG_AIR10, F20_MSG_AIR5, F20_MSG_DROWN, F20_MSG_LOCKED, F20_MSG_N };
static const char *const kF20Msg[F20_MSG_N][2] = {
    { "Inlet pump controls destroyed!\nThe pump hall is flooding - get out!\n",
      "Zulaufpumpen zerst\366rt!\nDie Pumpenhalle l\344uft voll - raus hier!\n" },
    { "Air: 10 seconds left!\n", "Luft: noch 10 Sekunden!\n" },
    { "Air: 5 seconds left!\n", "Luft: noch 5 Sekunden!\n" },
    { "You are drowning, 007!\n", "Sie ertrinken, 007!\n" },
    { "The hall door has sealed behind you.\n", "Die Hallent\374r hat sich hinter Ihnen verriegelt.\n" },
};

typedef struct { ChrRecord *c; s32 under, steps, next; } F20Guard;
typedef struct { DoorRecord *d; u32 orig, ours; } F20Lock;

static struct {
    s32 level, armed;
    /* found at setup */
    s32 spawnRoom, objIdx, trigTag[2], trigRoom, nTargets;
    u8 role[F20_MAX_ROOMS];
    s32 hall[8], nHall, conn[F20_SEARCH_DEPTH], nConn, shaft;
    s32 damPortal[4], nDamPortal, pathPortal[F20_SEARCH_DEPTH + 1], nPath;
    f32 hallFloor, sill, shaftFloor, top;          /* world */
    f32 t1, t2, t3;                                 /* ticks of the three phases */
    /* runtime */
    s32 phase, forced, logged;
    f32 ticks, wHall, wShaft;
    s32 doorsDone, nDam, nOpen, damLocked;
    DoorRecord *dam[4], *open[4];
    u32 lockBit;
    s32 msgN; s32 msgPend[4];
    /* Bond */
    f32 air; s32 under, drownNext, drains, wasIn, splashes, airMsg;
    StandTile *gTile; f32 gx, gz; s32 gateBlocks, gateLogTick, ceilUnknown, ceilLogTick;
    StandTile *cTile; f32 cx, cz, cVal; s32 cOk, cValid;
    f32 floatAdds;
    /* guards */
    F20Guard g[F20_GUARD_TABLE]; s32 drowned, guardFull;
    /* surface: per-room rectangle (BG units) */
    u8 bbOk[F20_MAX_ROOMS];
    f32 bb[F20_MAX_ROOMS][6];                      /* xmin xmax ymin ymax zmin zmax */
    s32 drawn, drawLogTick;
    /* console */
    s32 cmd;
} F;
static F20Lock s_f20Locks[4]; static s32 s_f20NLocks;   /* survives the reset: a restart without a reload gets the door back */

static s32 f20Is007Solo(void) { return lvlGetSelectedDifficulty() == DIFFICULTY_007 && getPlayerCount() == 1; }
static f32 f20Sc(void) { return get_room_data_float2(); }        /* authored -> world */
static f32 f20Bg(void) { return room_data_float1; }               /* world -> BG */

/* ---------------------------------------------------------------- setup */
static s32 f20PadCount(void) { s32 n = 0; if (g_CurrentSetup.pads) while (g_CurrentSetup.pads[n].plink) n++; return n; }
static s32 f20BoundCount(void) { s32 n = 0; if (g_CurrentSetup.boundpads) while (g_CurrentSetup.boundpads[n].plink) n++; return n; }
/* a setup pad number (>= 10000: bound pad) -> record; NULL = not in the setup */
static PadRecord *f20Pad(s32 pad)
{
    if (pad >= 10000) { s32 b = pad - 10000; return b < f20BoundCount() ? (PadRecord *) &g_CurrentSetup.boundpads[b] : NULL; }
    return pad >= 0 && pad < f20PadCount() ? &g_CurrentSetup.pads[pad] : NULL;
}
static s32 f20IntroSpawnPad(void)
{
    s32 *rec = g_CurrentSetup.intro, n = 0;
    if (!rec) return -1;
    while (n++ < 4096)
    {
        s32 type = (s32)(((u32) rec[0]) >> 24), step;
        switch (type)
        {
            case INTROTYPE_SPAWN:
                if (((struct SetupIntroSpawn *) rec)->is_demo_playback == 0) return ((struct SetupIntroSpawn *) rec)->index;
                step = sizeof(struct SetupIntroSpawn); break;
            case INTROTYPE_ITEM: step = sizeof(struct SetupIntroItem); break;
            case INTROTYPE_AMMO: step = sizeof(struct SetupIntroAmmo); break;
            case INTROTYPE_SWIRL: step = sizeof(struct SetupIntroSwirl); break;
            case INTROTYPE_ANIM: step = sizeof(struct SetupIntroAnim); break;
            case INTROTYPE_CUFF: step = sizeof(struct SetupIntroCuff); break;
            case INTROTYPE_CAMERA: step = sizeof(struct SetupIntroCamera); break;
            case INTROTYPE_WATCH: step = sizeof(struct SetupIntroWatch); break;
            case INTROTYPE_CREDITS: step = sizeof(struct SetupIntroCredits); break;
            case INTROTYPE_END: return -1;
            default: step = sizeof(struct SetupIntroEmpty); break;
        }
        rec = (s32 *)((u8 *) rec + step);
    }
    return -1;
}
static PropDefHeaderRecord *f20Next(PropDefHeaderRecord *h) { s32 sz = sizepropdef(h); return sz > 0 ? (PropDefHeaderRecord *)((u32 *) h + sz) : NULL; }
/* the object a tag names (setup records, TAG -> OffsetToObj records on) */
static ObjectRecord *f20TagObject(s32 tag)
{
    PropDefHeaderRecord *h; s32 n = 0;
    for (h = g_CurrentSetup.propDefs; h && h->type != PROPDEF_END && n < 0x4000; h = f20Next(h), n++)
        if (h->type == PROPDEF_TAG && ((TagObjectRecord *) h)->ID == (u16) tag)
        {
            s32 k = ((TagObjectRecord *) h)->OffsetToObj; PropDefHeaderRecord *o = h;
            if (k <= 0 || k > 8) return NULL;
            while (k-- > 0 && o && o->type != PROPDEF_END) o = f20Next(o);
            return o && o->type != PROPDEF_END ? (ObjectRecord *) o : NULL;
        }
    return NULL;
}
/* pad floor height (world) */
static s32 f20PadFloor(PadRecord *p, f32 *y)
{
    if (!p || !p->stan) return 0;
    *y = stanGetPositionYValue(p->stan, p->pos.x, p->pos.z);
    return 1;
}
static s32 f20PortalCount(void) { s32 n = 0; if (g_BgPortals) while (g_BgPortals[n].offset_portal) n++; return n; }
static s32 f20PortalOther(s32 p, s32 r)
{
    if (g_BgPortals[p].connectedRoom1 == r) return g_BgPortals[p].connectedRoom2;
    if (g_BgPortals[p].connectedRoom2 == r) return g_BgPortals[p].connectedRoom1;
    return -1;
}
/* portal polygon: lowest / highest point (BG units) and centroid */
static s32 f20PortalBox(s32 p, f32 *ymin, f32 *ymax, coord3d *c)
{
    bg_portal_entry *pe = g_BgPortals[p].offset_portal; s32 n = pe->numPoints, i;
    coord3d *P = &pe->point;
    if (n < 3 || n > 32) return 0;
    *ymin = 1e30f; *ymax = -1e30f; c->x = c->y = c->z = 0.0f;
    for (i = 0; i < n; i++)
    {
        if (P[i].y < *ymin) *ymin = P[i].y;
        if (P[i].y > *ymax) *ymax = P[i].y;
        c->x += P[i].x / n; c->y += P[i].y / n; c->z += P[i].z / n;
    }
    return 1;
}
static s32 f20InList(const s32 *l, s32 n, s32 v) { s32 i; for (i = 0; i < n; i++) if (l[i] == v) return 1; return 0; }

static s32 f20Analyse(void)
{
    s32 np = f20PortalCount(), nrooms = g_MaxNumRooms, sp, i, k, p, r;
    static s32 dist[F20_MAX_ROOMS], par[F20_MAX_ROOMS], parPortal[F20_MAX_ROOMS], q[F20_MAX_ROOMS];
    s32 tags[16], objs[16], rooms[16], nt = 0, cur = -1, bestRoom = -1, bestD = 1 << 30, inRoom = 0, objOfBest = -1;
    PropDefHeaderRecord *h; s32 n = 0;
    f32 sc = f20Sc(), bgw = f20Bg(), y;
    if (!g_CurrentSetup.propDefs || !g_CurrentSetup.pads || np <= 0 || nrooms < 2 || nrooms > F20_MAX_ROOMS || !(sc > 0.0f) || !(bgw > 0.0f))
    { printf(F20 ": setup / portal table / level scale missing (portals %d, rooms %d); no flood\n", np, nrooms); return 0; }
    sp = f20IntroSpawnPad();
    if (sp < 0 || sp >= f20PadCount() || !g_CurrentSetup.pads[sp].stan) { printf(F20 ": intro spawn pad not found; no flood\n"); return 0; }
    F.spawnRoom = g_CurrentSetup.pads[sp].stan->room;
    /* portal distance from the spawn room */
    for (r = 0; r < F20_MAX_ROOMS; r++) { dist[r] = -1; par[r] = -1; parPortal[r] = -1; }
    { s32 qh = 0, qt = 0; dist[F.spawnRoom] = 0; q[qt++] = F.spawnRoom;
      while (qh < qt) { s32 a = q[qh++];
        for (p = 0; p < np; p++) { s32 b = f20PortalOther(p, a);
          if (b <= 0 || b >= nrooms || dist[b] >= 0) continue;
          dist[b] = dist[a] + 1; par[b] = a; parPortal[b] = p; q[qt++] = b; } } }
    /* destroy-objective targets */
    for (h = g_CurrentSetup.propDefs; h && h->type != PROPDEF_END && n < 0x4000; h = f20Next(h), n++)
    {
        if (h->type == PROPDEF_OBJECTIVE_START) cur++;
        if (h->type == PROPDEF_OBJECTIVE_DESTROY_OBJECT && cur >= 0)
        {
            ObjectRecord *o = f20TagObject(((MissionObjectiveRecord *) h)->ObjRefID); PadRecord *pd;
            if (nt >= 16) { printf(F20 ": more than 16 destroy targets; no flood\n"); return 0; }
            if (!o || !(pd = f20Pad(o->pad)) || !pd->stan) continue;
            tags[nt] = ((MissionObjectiveRecord *) h)->ObjRefID; objs[nt] = cur; rooms[nt] = pd->stan->room; nt++;
        }
    }
    if (!h) { printf(F20 ": invalid setup record; no flood\n"); return 0; }
    for (i = 0; i < nt; i++)
        if (rooms[i] > 0 && rooms[i] < nrooms && dist[rooms[i]] >= 0 && dist[rooms[i]] < bestD) { bestD = dist[rooms[i]]; bestRoom = rooms[i]; }
    if (bestRoom < 0) { printf(F20 ": no destroy target reachable from the spawn room %d; no flood\n", F.spawnRoom); return 0; }
    for (i = 0; i < nt; i++) if (rooms[i] == bestRoom) { if (inRoom < 2) F.trigTag[inRoom] = tags[i]; inRoom++; objOfBest = objs[i]; }
    for (i = 0; i < nt; i++) if (rooms[i] == bestRoom && objs[i] != objOfBest) objOfBest = -2;
    if (inRoom != 2 || objOfBest < 0)
    { printf(F20 ": the targets nearest to the start (room %d) are %d (want 2 of one objective); no flood\n", bestRoom, inRoom); return 0; }
    F.trigRoom = bestRoom; F.objIdx = objOfBest;
    /* the hall: every room of that objective's targets, connected */
    F.nHall = 0;
    for (i = 0; i < nt; i++) if (objs[i] == objOfBest && !f20InList(F.hall, F.nHall, rooms[i]))
    { if (F.nHall >= 8) { printf(F20 ": hall over 8 rooms; no flood\n"); return 0; } F.hall[F.nHall++] = rooms[i]; }
    F.nTargets = 0; for (i = 0; i < nt; i++) if (objs[i] == objOfBest) F.nTargets++;
    for (i = 0; i < F.nHall; i++)
    {
        s32 ok = F.nHall == 1;
        for (k = 0; k < F.nHall && !ok; k++) if (k != i) for (p = 0; p < np; p++) if (f20PortalOther(p, F.hall[i]) == F.hall[k]) ok = 1;
        if (!ok) { printf(F20 ": hall room %d not next to the other hall rooms; no flood\n", F.hall[i]); return 0; }
    }
    for (i = 0; i < F.nHall; i++) F.role[F.hall[i]] = F20_ROLE_HALL;
    /* dam: portals from the hall to the start side (rooms nearer the spawn than the trigger room) */
    F.nDamPortal = 0;
    for (p = 0; p < np; p++)
        for (i = 0; i < F.nHall; i++)
        {
            s32 b = f20PortalOther(p, F.hall[i]);
            if (b <= 0 || F.role[b] == F20_ROLE_HALL || dist[b] < 0 || dist[b] >= bestD) continue;
            if (F.nDamPortal >= 4) { printf(F20 ": more than 4 openings to the start side; no flood\n"); return 0; }
            F.damPortal[F.nDamPortal++] = p;
        }
    if (F.nDamPortal == 0) { printf(F20 ": no hall opening towards the start; no flood\n"); return 0; }
    /* the shaft: breadth first from the hall, never back to the start side */
    {
        static s32 d2[F20_MAX_ROOMS], par2[F20_MAX_ROOMS], pp2[F20_MAX_ROOMS];
        s32 qh = 0, qt = 0;
        F.shaft = -1;
        for (r = 0; r < F20_MAX_ROOMS; r++) { d2[r] = -1; par2[r] = -1; pp2[r] = -1; }
        for (i = 0; i < F.nHall; i++) { d2[F.hall[i]] = 0; q[qt++] = F.hall[i]; }
        while (qh < qt && F.shaft < 0)
        {
            s32 a = q[qh++];
            if (d2[a] > F20_SEARCH_DEPTH) break;
            for (p = 0; p < np && F.shaft < 0; p++)
            {
                s32 b = f20PortalOther(p, a), j; f32 lo = 1e30f, hi = -1e30f; s32 npads = 0;
                if (b <= 0 || b >= nrooms || d2[b] >= 0 || (dist[b] >= 0 && dist[b] < bestD)) continue;
                d2[b] = d2[a] + 1; par2[b] = a; pp2[b] = p; q[qt++] = b;
                for (j = 0; j < f20PadCount(); j++)
                    if (g_CurrentSetup.pads[j].stan && g_CurrentSetup.pads[j].stan->room == b && f20PadFloor(&g_CurrentSetup.pads[j], &y))
                    { if (y < lo) lo = y; if (y > hi) hi = y; npads++; }
                if (npads >= 2 && (hi - lo) / sc >= F20_SHAFT_SPAN) { F.shaft = b; F.shaftFloor = lo; F.top = hi; }
            }
        }
        if (F.shaft < 0) { printf(F20 ": no shaft within %d rooms of the hall; no flood\n", F20_SEARCH_DEPTH); return 0; }
        /* the rooms between hall and shaft, and the portals of that path */
        F.nConn = 0; F.nPath = 0;
        for (r = F.shaft; r >= 0 && F.role[r] != F20_ROLE_HALL; r = par2[r])
        {
            if (F.nPath > F20_SEARCH_DEPTH) { printf(F20 ": hall-shaft path too long; no flood\n"); return 0; }
            F.pathPortal[F.nPath++] = pp2[r];
            if (r != F.shaft) { if (F.nConn >= F20_SEARCH_DEPTH) return 0; F.conn[F.nConn++] = r; }
        }
        if (r < 0) { printf(F20 ": hall-shaft path broken; no flood\n"); return 0; }
    }
    F.role[F.shaft] = F20_ROLE_SHAFT;
    for (i = 0; i < F.nConn; i++) F.role[F.conn[i]] = F20_ROLE_CONN;
    /* heights: hall floor (lowest hall pad), sill (the highest doorway bottom on the path), top */
    F.hallFloor = 1e30f;
    for (i = 0; i < f20PadCount(); i++)
        if (g_CurrentSetup.pads[i].stan && F.role[g_CurrentSetup.pads[i].stan->room] == F20_ROLE_HALL && f20PadFloor(&g_CurrentSetup.pads[i], &y) && y < F.hallFloor) F.hallFloor = y;
    for (i = 0; i < nt; i++) if (objs[i] == objOfBest)
    {   /* the pump controls stand on the hall floor */
        PadRecord *pd = f20Pad(f20TagObject(tags[i])->pad);
        if (f20PadFloor(pd, &y) && y < F.hallFloor) F.hallFloor = y;
    }
    F.sill = -1e30f;
    for (i = 0; i < F.nPath; i++)
    {
        f32 lo, hi; coord3d c;
        if (!f20PortalBox(F.pathPortal[i], &lo, &hi, &c)) { printf(F20 ": degenerate portal %d; no flood\n", F.pathPortal[i]); return 0; }
        if (lo / bgw > F.sill) F.sill = lo / bgw;
    }
    {   /* never above the lowest opening of the shaft to a dry room */
        f32 lim = F.top;
        for (p = 0; p < np; p++)
        {
            s32 b = f20PortalOther(p, F.shaft); f32 lo, hi; coord3d c;
            if (b <= 0 || F.role[b] != F20_ROLE_NONE) continue;
            if (!f20PortalBox(p, &lo, &hi, &c)) { printf(F20 ": degenerate portal %d; no flood\n", p); return 0; }
            if (lo / bgw < lim) lim = lo / bgw;
        }
        F.top = lim - F20_TOP_MARGIN * sc;
    }
    if (!(F.hallFloor < F.sill && F.sill < F.top && F.shaftFloor < F.top && F.top - F.sill > 100.0f * sc))
    {
        printf(F20 ": heights do not fit (hall floor %.0f, sill %.0f, shaft floor %.0f, top %.0f authored); no flood\n",
               F.hallFloor / sc, F.sill / sc, F.shaftFloor / sc, F.top / sc);
        return 0;
    }
    F.t1 = (F.sill - F.hallFloor) / F20_RATE_HALL * 60.0f;
    F.t2 = F.sill > F.shaftFloor ? (F.sill - F.shaftFloor) / F20_RATE_SPILL * 60.0f : 0.0f;
    F.t3 = (F.top - F.sill) / F20_RATE_JOINT * 60.0f;
    return 1;
}

void portFlood20Setup(void)
{
    s32 i;
    if (lvlGetCurrentStageToLoad() == LEVELID_CAVERNS)
        for (i = 0; i < s_f20NLocks; i++)   /* a restart without a reload: give the hall door its keys back */
            if (s_f20Locks[i].d && s_f20Locks[i].d->keyflags == s_f20Locks[i].ours) s_f20Locks[i].d->keyflags = s_f20Locks[i].orig;
    s_f20NLocks = 0;
    memset(&F, 0, sizeof F);
    F.air = F20_AIR_TICKS; F.shaft = -1;
    if (lvlGetCurrentStageToLoad() != LEVELID_CAVERNS) return;
    F.level = 1;
    if (!f20Is007Solo()) { printf(F20 ": Caverns not on 007 solo: no flood (stock)\n"); return; }
    F.armed = f20Analyse();
    if (!F.armed) { memset(F.role, 0, sizeof F.role); return; }
    {
        f32 sc = f20Sc(); char hall[64], conn[64]; s32 o = 0, o2 = 0;
        hall[0] = conn[0] = 0;
        for (i = 0; i < F.nHall; i++) o += snprintf(hall + o, sizeof hall - o, "%s%d", i ? "," : "", F.hall[i]);
        for (i = 0; i < F.nConn; i++) o2 += snprintf(conn + o2, sizeof conn - o2, "%s%d", i ? "," : "", F.conn[i]);
        printf(F20 ": armed: trigger = objective %d targets tag %d + %d (room %d, nearest to the start room %d; %d targets in all); "
               "hall rooms %s, doorway rooms %s, shaft room %d; %d opening(s) to the start side\n",
               F.objIdx, F.trigTag[0], F.trigTag[1], F.trigRoom, F.spawnRoom, F.nTargets, hall, conn[0] ? conn : "-", F.shaft, F.nDamPortal);
        printf(F20 ": heights (authored): hall floor %.0f, sill %.0f, shaft floor %.0f, water top %.0f; rise %.0f/%.0f/%.0f cm/s: "
               "hall to sill %.1f s, spill %.1f s, together %.1f s, total %.1f s\n",
               F.hallFloor / sc, F.sill / sc, F.shaftFloor / sc, F.top / sc, F20_RATE_HALL, F20_RATE_SPILL, F20_RATE_JOINT,
               F.t1 / 60.0f, F.t2 / 60.0f, F.t3 / 60.0f, (F.t1 + F.t2 + F.t3) / 60.0f);
    }
}

/* ---------------------------------------------------------------- water level */
static void f20Levels(void)
{
    f32 t = F.ticks;
    if (t <= F.t1) { F.wHall = F.hallFloor + (F.sill - F.hallFloor) * (F.t1 > 0 ? t / F.t1 : 1.0f); F.wShaft = F.shaftFloor; return; }
    t -= F.t1;
    if (t <= F.t2) { F.wHall = F.sill; F.wShaft = F.shaftFloor + (F.sill - F.shaftFloor) * (F.t2 > 0 ? t / F.t2 : 1.0f); if (F.wShaft < F.shaftFloor) F.wShaft = F.shaftFloor; return; }
    t -= F.t2;
    if (t > F.t3) t = F.t3;
    F.wHall = F.wShaft = F.sill + (F.top - F.sill) * (F.t3 > 0 ? t / F.t3 : 1.0f);
}
/* world water height in a room; -1e30 = no water there */
static f32 f20LevelW(s32 room)
{
    if (!F.armed || F.phase != F20_RUN || room <= 0 || room >= F20_MAX_ROOMS) return -1e30f;
    switch (F.role[room])
    {
        case F20_ROLE_HALL: case F20_ROLE_CONN: return F.wHall;
        case F20_ROLE_SHAFT: return F.wShaft > F.shaftFloor ? F.wShaft : -1e30f;
        default: return -1e30f;
    }
}

/* ---------------------------------------------------------------- air above a floor spot */
/* 1 = known (*ceil world, 1e30 = nothing above within the scan), 0 = rooms not loaded / walk failed */
static s32 f20Ceiling(StandTile *t, f32 x, f32 z, f32 floorY, f32 *ceil)
{
    coord3d a, b; R3dWalk w; f32 f;
    if (!t) return 0;
    a.x = b.x = x; a.z = b.z = z; a.y = floorY + 5.0f; b.y = a.y + F20_CEIL_SCAN;
    r3dWalk(t->room, &a, &b, &w);
    if (w.bad || !r3dAllReady(&w)) return 0;
    f = r3dBgFirst(&a, &b, &w, NULL);
    *ceil = f <= 1.0f ? a.y + f * F20_CEIL_SCAN : 1e30f;
    return 1;
}
/* Bond's eye height at a floor spot with water w: floating / pressed under the ceiling / standing */
static f32 f20EyeAt(f32 floorY, f32 eyeh, f32 w, s32 ceilOk, f32 ceil, f32 *feet)
{
    f32 fl = w + F20_EYE_ABOVE - eyeh, ft = floorY;
    if (fl > ft)
    {
        ft = fl;
        if (ceilOk && ft + eyeh + F20_HEAD > ceil) ft = ceil - F20_HEAD - eyeh;
        if (ft < floorY) ft = floorY;
    }
    if (feet) *feet = ft;
    return ft + eyeh;
}
static s32 f20HasAir(StandTile *t, f32 x, f32 z, f32 eyeh, s32 *known)
{
    f32 fy, w, c = 1e30f; s32 ok;
    *known = 1;
    if (!t) { *known = 0; return 1; }
    w = f20LevelW(t->room);
    if (w < -1e29f) return 1;
    fy = stanGetPositionYValue(t, x, z);
    if (fy + eyeh >= w) return 1;           /* shallow: the head is out standing */
    ok = f20Ceiling(t, x, z, fy, &c);
    if (!ok) { *known = 0; return 1; }
    return f20EyeAt(fy, eyeh, w, 1, c, NULL) >= w;
}

static s32 f20BondOk(void)
{
    return F.armed && F.phase == F20_RUN && g_CurrentPlayer && g_CurrentPlayer->prop && g_CurrentPlayer->field_488.current_tile_ptr &&
           lvlGetCurrentStageToLoad() == LEVELID_CAVERNS && f20Is007Solo();
}

/** bondview2.c bondviewUpdatePlayerY (normal walk): the floor height under
 *  Bond -> the height his feet are held at (water surface, buoyancy). */
f32 portFlood20Floor(f32 floorY)
{
    StandTile *t; f32 w, eyeh, x, z, c = 1e30f, feet; s32 ok;
    if (!f20BondOk()) return floorY;
    t = g_CurrentPlayer->field_488.current_tile_ptr;
    w = f20LevelW(t->room);
    if (w < -1e29f) return floorY;
    eyeh = bondviewGetPlayerDuckingHeightRelated(g_CurrentPlayer);
    if (w + F20_EYE_ABOVE - eyeh <= floorY) return floorY;
    x = g_CurrentPlayer->field_488.collision_position.x; z = g_CurrentPlayer->field_488.collision_position.z;
    if (F.cValid && F.cTile == t && r3dAbs(F.cx - x) < 4.0f && r3dAbs(F.cz - z) < 4.0f) { ok = F.cOk; c = F.cVal; }
    else
    {
        ok = f20Ceiling(t, x, z, floorY, &c);
        F.cValid = 1; F.cTile = t; F.cx = x; F.cz = z; F.cOk = ok; F.cVal = c;
        if (!ok)
        {
            F.ceilUnknown++;
            if (g_GlobalTimer - F.ceilLogTick >= 300 || g_GlobalTimer < F.ceilLogTick)
            { F.ceilLogTick = g_GlobalTimer; printf(F20 ": air test unavailable at (%.0f %.0f) room %d (rooms not loaded): Bond floats without the ceiling check (%d)\n", x, z, (s32) t->room, F.ceilUnknown); }
        }
    }
    f20EyeAt(floorY, eyeh, w, ok, c, &feet);
    if (feet > floorY) F.floatAdds++;
    return feet;
}

/** bondview2.c bondviewMoveBond, before the height update: a step from the
 *  shaft onto a spot with no air is undone (the water holds him at the top). */
void portFlood20Gate(void)
{
    StandTile *t; f32 x, z, eyeh; s32 knownNew = 1, knownOld = 1;
    if (!f20BondOk() || g_CurrentPlayer->bonddead) { F.gTile = NULL; return; }
    t = g_CurrentPlayer->field_488.current_tile_ptr;
    x = g_CurrentPlayer->field_488.collision_position.x; z = g_CurrentPlayer->field_488.collision_position.z;
    if (F.gTile && t != F.gTile && F.role[F.gTile->room] == F20_ROLE_SHAFT && F.role[t->room] != F20_ROLE_NONE)
    {
        eyeh = bondviewGetPlayerDuckingHeightRelated(g_CurrentPlayer);
        if (!f20HasAir(t, x, z, eyeh, &knownNew) && knownNew && f20HasAir(F.gTile, F.gx, F.gz, eyeh, &knownOld))
        {
            g_CurrentPlayer->field_488.current_tile_ptr = F.gTile;
            g_CurrentPlayer->field_488.collision_position.x = F.gx;
            g_CurrentPlayer->field_488.collision_position.z = F.gz;
            F.gateBlocks++;
            if (F.gateBlocks == 1 || g_GlobalTimer - F.gateLogTick >= 300 || g_GlobalTimer < F.gateLogTick)
            {
                F.gateLogTick = g_GlobalTimer;
                printf(F20 ": no way down: step from room %d to (%.0f %.0f) room %d (no air there) undone (%d)\n",
                       (s32) F.gTile->room, x / f20Sc(), z / f20Sc(), (s32) t->room, F.gateBlocks);
            }
            return;
        }
    }
    F.gTile = t; F.gx = x; F.gz = z;
}

/* ---------------------------------------------------------------- tick */
static void f20Msg(s32 m)
{
    if (m < 0 || m >= F20_MSG_N) return;
    if (F.msgN < 4) F.msgPend[F.msgN++] = m;
    printf(F20 ": top text \"%s\"\n", kF20Msg[m][0]);
}
static void f20MsgTick(void)
{
    s32 k;
    while (F.msgN > 0 && display_upper_text_window < 2)
    {
        hudmsgTopShow((char *) kF20Msg[F.msgPend[0]][portLangCfg() ? 1 : 0]);
        for (k = 1; k < F.msgN; k++) F.msgPend[k - 1] = F.msgPend[k];
        F.msgN--;
    }
}
static s32 f20TrigDown(void)
{
    s32 i, dead = 0;
    for (i = 0; i < 2; i++)
    {
        ObjectRecord *o = objFindByTagId(F.trigTag[i]);
        if (!o || !o->prop || !objIsHealthy(o)) dead++;
    }
    return dead == 2;
}
static void f20Start(s32 forced)
{
    F.phase = F20_RUN; F.forced = forced; F.ticks = 0.0f; f20Levels();
    printf(F20 ": %s: the pump hall floods (water top in %.1f s)\n", forced ? "started from the console" : "both trigger pump controls destroyed",
           (F.t1 + F.t2 + F.t3) / 60.0f);
    f20Msg(F20_MSG_START);
}
/* the hall's doors: by their portal (prop.c door->portalNumber), once the doors exist */
static void f20Doors(void)
{
    PropDefHeaderRecord *h; s32 n = 0, i; u32 used = 0;
    if (F.doorsDone) return;
    F.doorsDone = 1;
    for (h = g_CurrentSetup.propDefs; h && h->type != PROPDEF_END && n < 0x4000; h = f20Next(h), n++)
    {
        if (h->type == PROPDEF_KEY) used |= ((KeyRecord *) h)->keyflags;
        if (h->type != PROPDEF_DOOR) continue;
        used |= ((DoorRecord *) h)->keyflags;
        if (!((DoorRecord *) h)->prop) continue;
        for (i = 0; i < F.nDamPortal; i++) if (((DoorRecord *) h)->portalNumber == F.damPortal[i] && F.nDam < 4) F.dam[F.nDam++] = (DoorRecord *) h;
        for (i = 0; i < F.nPath; i++) if (((DoorRecord *) h)->portalNumber == F.pathPortal[i] && F.nOpen < 4) F.open[F.nOpen++] = (DoorRecord *) h;
    }
    for (i = 31; i >= 0; i--) if (!(used & (1u << i))) { F.lockBit = 1u << i; break; }
    printf(F20 ": doors: %d on the opening(s) to the start side (closed and locked once Bond is inside), %d between hall and shaft (held open); lock key bit 0x%08x\n",
           F.nDam, F.nOpen, F.lockBit);
}
static s32 f20BondRole(void)
{
    StandTile *t = g_CurrentPlayer && g_CurrentPlayer->prop ? g_CurrentPlayer->field_488.current_tile_ptr : NULL;
    return t ? F.role[t->room] : F20_ROLE_NONE;
}
static void f20DoorTick(void)
{
    s32 i;
    f20Doors();
    if (!F.damLocked && g_CurrentPlayer && !g_CurrentPlayer->bonddead && f20BondRole() != F20_ROLE_NONE)
    {
        F.damLocked = 1;
        for (i = 0; i < F.nDam && s_f20NLocks < 4; i++)
        {
            if (F.lockBit && !(F.dam[i]->keyflags & F.lockBit))
            {
                s_f20Locks[s_f20NLocks].d = F.dam[i]; s_f20Locks[s_f20NLocks].orig = F.dam[i]->keyflags;
                F.dam[i]->keyflags |= F.lockBit; s_f20Locks[s_f20NLocks].ours = F.dam[i]->keyflags; s_f20NLocks++;
            }
        }
        printf(F20 ": Bond is in the flooded part (room %d): %d hall door(s) to the start side closed and locked\n",
               (s32) g_CurrentPlayer->field_488.current_tile_ptr->room, F.nDam);
        if (F.nDam) f20Msg(F20_MSG_LOCKED);
    }
    if (F.damLocked)
        for (i = 0; i < F.nDam; i++)
            if (F.dam[i]->prop && !(F.dam[i]->openstate == DOORSTATE_CLOSING || (F.dam[i]->openstate == DOORSTATE_STATIONARY && F.dam[i]->openPosition <= 0.0f)))
                doorActivate(F.dam[i], DOORSTATE_CLOSING);
    for (i = 0; i < F.nOpen; i++)
        if (F.open[i]->prop && (F.open[i]->openstate == DOORSTATE_CLOSING || (F.open[i]->openstate == DOORSTATE_STATIONARY && F.open[i]->openPosition < F.open[i]->frac)))
            doorActivate(F.open[i], DOORSTATE_OPENING);
}
static void f20BondTick(s32 dt)
{
    StandTile *t; f32 w, eye; s32 under, blocked;
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop || !(t = g_CurrentPlayer->field_488.current_tile_ptr)) return;
    w = f20LevelW(t->room);
    eye = g_CurrentPlayer->field_488.collision_position.y;
    blocked = g_CurrentPlayer->bonddead || lvlGetControlsLockedFlag() || g_CameraMode != CAMERAMODE_FP;
    {   /* splash: falling into the water */
        s32 in = w > -1e29f && g_CurrentPlayer->field_70 < w;
        if (in && !F.wasIn && g_CurrentPlayer->field_7C < -F20_SPLASH_SPEED)
        { sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, HIT_BULLET_WATER_SFX, NULL); F.splashes++; }
        F.wasIn = in;
    }
    under = w > -1e29f && eye < w && !g_CurrentPlayer->bonddead;
    if (under != F.under)
    {
        F.under = under;
        printf(F20 ": Bond %s (room %d, eye %.0f, water %.0f authored, air %.1f s)\n", under ? "under water" : "surfaced",
               (s32) t->room, eye / f20Sc(), w / f20Sc(), F.air / 60.0f);
        if (!under && F.air < F20_AIR_TICKS - 300) sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, COUGH_SFX, NULL);   /* gasp */
        F.airMsg = 0;
    }
    if (!under) { F.air += dt * 4.0f; if (F.air > F20_AIR_TICKS) F.air = F20_AIR_TICKS; F.drownNext = 0; return; }
    if (blocked) return;
    F.air -= dt;
    if (F.air <= 600 && F.airMsg < 1) { F.airMsg = 1; f20Msg(F20_MSG_AIR10); }
    if (F.air <= 300 && F.airMsg < 2) { F.airMsg = 2; f20Msg(F20_MSG_AIR5); }
    if (F.air > 0) return;
    F.air = 0;
    if (F.airMsg < 3) { F.airMsg = 3; f20Msg(F20_MSG_DROWN); }
    F.drownNext -= dt;
    if (F.drownNext > 0) return;
    F.drownNext = F20_DROWN_PERIOD;
    if (g_PlayerInvincible || g_CurrentPlayer->cheatBondInvincible) return;
    sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, COUGH_SFX, NULL);
    record_damage_kills(F20_DROWN_DAMAGE, 0.0f, 0.0f, -1, 0);
    F.drains++;
    printf(F20 ": Bond drowning: -%.3f health (step %d)\n", F20_DROWN_DAMAGE, F.drains);
}
static F20Guard *f20GuardSlot(ChrRecord *c, s32 make)
{
    s32 i; F20Guard *free_ = NULL;
    for (i = 0; i < F20_GUARD_TABLE; i++) { if (F.g[i].c == c) return &F.g[i]; if (!F.g[i].c && !free_) free_ = &F.g[i]; }
    if (!make) return NULL;
    if (!free_) { if (!F.guardFull++) printf(F20 ": more than %d guards under water at once: the rest wait\n", F20_GUARD_TABLE); return NULL; }
    memset(free_, 0, sizeof *free_); free_->c = c;
    return free_;
}
static void f20GuardTick(s32 dt)
{
    s32 i;
    if (!g_ChrSlots || g_NumChrSlots <= 0) return;
    for (i = 0; i < F20_GUARD_TABLE; i++)   /* drop slots of chrs that left or died */
    {
        ChrRecord *c = F.g[i].c;
        if (c && (!c->prop || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD)) F.g[i].c = NULL;
    }
    for (i = 0; i < g_NumChrSlots; i++)
    {
        ChrRecord *c = &g_ChrSlots[i]; PropRecord *p = c->prop; F20Guard *g; f32 w; coord3d v;
        if (!p || p->type != PROP_TYPE_CHR || !p->stan || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD) continue;
        w = f20LevelW(p->stan->room);
        if (w < -1e29f || c->ground + c->chrheight - 10.0f >= w) { g = f20GuardSlot(c, 0); if (g) g->c = NULL; continue; }
        g = f20GuardSlot(c, 1);
        if (!g) continue;
        g->under += dt;
        if (g->under < F20_GUARD_AIR) continue;
        g->next -= dt;
        if (g->next > 0) continue;
        g->next = F20_GUARD_PERIOD;
        g->steps++;
        if (c->chrflags & CHRFLAG_INVINCIBLE) continue;
        {   /* one third of his health per step; the stock chest-hit reaction (the last one: the stock death) */
            f32 add = c->maxdamage / F20_GUARD_STEPS - 2.0f * gunItemGetDestructionAmount(ITEM_UNARMED);
            if (add > 0.0f) c->damage += add;
        }
        v = p->pos; v.y += 30.0f;
        handles_shot_actors(c, HIT_CHEST, &v, ITEM_UNARMED, FALSE);
        if (c->actiontype == ACT_DIE || c->damage >= c->maxdamage)
        {
            F.drowned++;
            printf(F20 ": guard chr %d drowned in room %d (%d so far)\n", (s32) c->chrnum, (s32) p->stan->room, F.drowned);
            g->c = NULL;
        }
    }
}
static void f20ConTick(void);
void portFlood20Tick(void)
{
    s32 dt;
    if (!F.armed || lvlGetCurrentStageToLoad() != LEVELID_CAVERNS) { F.cmd = 0; return; }
    f20ConTick();
    if (g_ClockTimer <= 0) return;   /* paused */
    dt = g_ClockTimer;
    if (F.phase == F20_IDLE)
    {
        if (f20TrigDown()) f20Start(0);
        f20MsgTick();
        return;
    }
    {
        f32 sc = f20Sc(), oh = F.wHall, os = F.wShaft;
        F.ticks += dt;
        f20Levels();
        if (oh < F.sill && F.wHall >= F.sill) printf(F20 ": %.1f s: the hall water reaches the doorway sill (%.0f authored)\n", F.ticks / 60.0f, F.sill / sc);
        if (os < F.sill && F.wShaft >= F.sill && F.t2 > 0) printf(F20 ": %.1f s: the shaft pit is full, hall and shaft rise together\n", F.ticks / 60.0f);
        if (oh < F.top && F.wHall >= F.top) printf(F20 ": %.1f s: the water is at its top (%.0f authored), it stops\n", F.ticks / 60.0f, F.top / sc);
    }
    f20DoorTick();
    f20BondTick(dt);
    f20GuardTick(dt);
    f20MsgTick();
}

/* ---------------------------------------------------------------- screen tint (bondview2.c, after the gun) */
Gfx *portFlood20ScreenTint(Gfx *gdl)
{
    f32 k; s32 a;
    if (!F.armed || F.phase != F20_RUN || !F.under || !g_CurrentPlayer) return gdl;
    k = 1.0f - F.air / F20_AIR_TICKS;
    a = (s32)(100.0f + 80.0f * k);
    gDPPipeSync(gdl++);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetColorDither(gdl++, G_CD_DISABLE);
    gDPSetTexturePersp(gdl++, G_TP_NONE);
    gDPSetAlphaCompare(gdl++, G_AC_NONE);
    gDPSetRenderMode(gdl++, G_RM_CLD_SURF, G_RM_CLD_SURF2);
    gDPSetCombineMode(gdl++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPSetPrimColor(gdl++, 0, 0, (s32)(20 - 12 * k), (s32)(80 - 40 * k), (s32)(110 - 50 * k), a);
    gDPFillRectangle(gdl++, viGetViewLeft(), viGetViewTop(), viGetViewLeft() + viGetViewWidth(), viGetViewTop() + viGetViewHeight());
    gDPPipeSync(gdl++);
    gDPSetColorDither(gdl++, G_CD_BAYER);
    gDPSetTexturePersp(gdl++, G_TP_PERSP);
    return gdl;
}

/* ---------------------------------------------------------------- the surface (bg.c translucent room pass) */
/* the room's rectangle (BG units) from its vertex batch bounds, cut at the
 * portals to other flooded rooms (each spot of water drawn once) */
static s32 f20RoomRect(s32 room)
{
    s_room_info *ri; s32 i, p, np; f32 *b = F.bb[room];
    if (F.bbOk[room]) return F.bbOk[room] == 1;
    ri = &g_BgRoomInfo[room];
    if (!ri->vtx_batch_bounds || ri->num_vtx_batch_bounds <= 0) return 0;   /* not loaded yet: try again later */
    b[0] = b[2] = b[4] = 1e30f; b[1] = b[3] = b[5] = -1e30f;
    for (i = 0; i < ri->num_vtx_batch_bounds; i++)
    {
        RoomVtxBatchBounds *v = &ri->vtx_batch_bounds[i]; s32 k;
        for (k = 0; k < 3; k++) { if (v->min[k] < b[k * 2]) b[k * 2] = v->min[k]; if (v->max[k] > b[k * 2 + 1]) b[k * 2 + 1] = v->max[k]; }
    }
    np = f20PortalCount();
    for (p = 0; p < np; p++)
    {
        s32 o = f20PortalOther(p, room); f32 lo, hi, cx, cz, rx, rz; coord3d c;
        if (o <= 0 || o >= F20_MAX_ROOMS || F.role[o] == F20_ROLE_NONE || !f20PortalBox(p, &lo, &hi, &c)) continue;
        {   /* the portal's horizontal axis: its x or z extent is the smaller one */
            bg_portal_entry *pe = g_BgPortals[p].offset_portal; coord3d *P = &pe->point; f32 x0 = 1e30f, x1 = -1e30f, z0 = 1e30f, z1 = -1e30f; s32 k;
            for (k = 0; k < pe->numPoints; k++) { if (P[k].x < x0) x0 = P[k].x; if (P[k].x > x1) x1 = P[k].x; if (P[k].z < z0) z0 = P[k].z; if (P[k].z > z1) z1 = P[k].z; }
            cx = c.x; cz = c.z; rx = (b[0] + b[1]) * 0.5f; rz = (b[4] + b[5]) * 0.5f;
            if (x1 - x0 <= z1 - z0) { if (rx < cx) { if (b[1] > cx) b[1] = cx; } else if (b[0] < cx) b[0] = cx; }
            else { if (rz < cz) { if (b[5] > cz) b[5] = cz; } else if (b[4] < cz) b[4] = cz; }
        }
    }
    F.bbOk[room] = (b[1] > b[0] + 1.0f && b[5] > b[4] + 1.0f) ? 1 : 2;
    if (F.bbOk[room] == 2) printf(F20 ": room %d has no surface rectangle; its water is not drawn\n", room);
    return F.bbOk[room] == 1;
}
Gfx *portFlood20RoomWater(Gfx *gdl, s32 room)
{
    f32 w, wb, *b, ox, oy, oz, ph; Vtx *v; s32 i, j, nv = (F20_GRID + 1) * (F20_GRID + 1);
    if (!F.armed || F.phase != F20_RUN || room <= 0 || room >= F20_MAX_ROOMS || F.role[room] == F20_ROLE_NONE) return gdl;
    w = f20LevelW(room);
    if (w < -1e29f || !f20RoomRect(room)) return gdl;
    b = F.bb[room]; wb = w * f20Bg();
    if (wb <= b[2] + 0.5f || wb >= b[3]) return gdl;   /* below the floor or above the ceiling of this room */
    v = dynAllocateVertices(nv);
    if (!v) return gdl;
    ox = ptr_bgdata_room_fileposition_list[room].pos.x; oy = ptr_bgdata_room_fileposition_list[room].pos.y; oz = ptr_bgdata_room_fileposition_list[room].pos.z;
    ph = (f32)(g_GlobalTimer % 3600) * (6.2831853f / 240.0f);
    for (j = 0; j <= F20_GRID; j++)
        for (i = 0; i <= F20_GRID; i++)
        {
            Vtx *q = &v[j * (F20_GRID + 1) + i];
            f32 x = b[0] + (b[1] - b[0]) * i / F20_GRID, z = b[4] + (b[5] - b[4]) * j / F20_GRID;
            f32 s1 = sinf(x * 0.045f + ph) , s2 = sinf(z * 0.06f - ph * 1.3f), s3 = sinf((x + z) * 0.03f + ph * 0.7f);
            f32 y = wb + 0.6f * (s1 + s2) + 0.4f * s3, l = 0.5f * (s1 * s2 + s3);
            q->v.ob[0] = (s16)(x - ox); q->v.ob[1] = (s16)(y - oy); q->v.ob[2] = (s16)(z - oz);
            q->v.flag = 0; q->v.tc[0] = q->v.tc[1] = 0;
            q->v.cn[0] = (u8)(40 + 22 * l); q->v.cn[1] = (u8)(105 + 28 * l); q->v.cn[2] = (u8)(125 + 30 * l); q->v.cn[3] = 0xff;
        }
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_TEXTURE_GEN | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    if (g_FogSkyIsEnabled)
    {   /* the room's fog (bg.c set the colour and G_FOG for this room): fog in cycle 1, then translucent */
        gDPSetCycleType(gdl++, G_CYC_2CYCLE);
        gDPSetRenderMode(gdl++, G_RM_FOG_SHADE_A, G_RM_AA_ZB_XLU_SURF2);
        gDPSetCombineLERP(gdl++, 0, 0, 0, SHADE, 0, 0, 0, PRIMITIVE, 0, 0, 0, COMBINED, 0, 0, 0, COMBINED);
    }
    else
    {
        gDPSetCycleType(gdl++, G_CYC_1CYCLE);
        gDPSetRenderMode(gdl++, G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);
        gDPSetCombineLERP(gdl++, 0, 0, 0, SHADE, 0, 0, 0, PRIMITIVE, 0, 0, 0, SHADE, 0, 0, 0, PRIMITIVE);
    }
    gDPSetPrimColor(gdl++, 0, 0, 255, 255, 255, F20_ALPHA);
    gdl = applyRoomMatrixToDisplayList(gdl, room);
    for (j = 0; j < F20_GRID; j++)
    {   /* rows j and j+1: 2 x 8 vertices in one load */
        gSPVertex(gdl++, osVirtualToPhysical(&v[j * (F20_GRID + 1)]), 2 * (F20_GRID + 1), 0);
        for (i = 0; i < F20_GRID; i++)
            gSP2Triangles(gdl++, i, i + 1, i + F20_GRID + 2, 0, i, i + F20_GRID + 2, i + F20_GRID + 1, 0);
    }
    gDPPipeSync(gdl++);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    F.drawn++;
    return gdl;
}

/* ---------------------------------------------------------------- console */
/* 1 to, 2 start, 3 +30 s, 4 status */
s32 portFlood20ConCmd(const char *arg)
{
    if (!F.level || lvlGetCurrentStageToLoad() != LEVELID_CAVERNS) return 0;
    if (!F.armed) { portConPrintf(1, "caverns_flut: the flood exists on 007 solo only (or the setup did not fit: see the flood_v20 log)"); return 1; }
    if (!arg || !arg[0]) F.cmd = 1;
    else if (!strcmp(arg, "start")) F.cmd = 2;
    else if (!strcmp(arg, "vor")) F.cmd = 3;
    else if (!strcmp(arg, "status")) F.cmd = 4;
    else { portConPrintf(1, "caverns_flut [start|vor|status]"); return 1; }
    return 1;
}
static void f20ConTick(void)
{
    s32 c = F.cmd; f32 sc = f20Sc();
    F.cmd = 0;
    if (!c) return;
    if (c == 4)
    {
        portConPrintf(1, "caverns_flut: %s, %.0f s, hall %.0f / shaft %.0f (top %.0f) authored, air %.0f s, %d guards drowned",
                      F.phase == F20_RUN ? "flooding" : "dry (shoot the first two pump controls)", F.ticks / 60.0f,
                      F.phase == F20_RUN ? F.wHall / sc : F.hallFloor / sc, F.phase == F20_RUN ? F.wShaft / sc : F.shaftFloor / sc, F.top / sc, F.air / 60.0f, F.drowned);
        return;
    }
    if (c == 2) { if (F.phase == F20_RUN) portConPrintf(1, "caverns_flut: already flooding"); else { f20Start(1); portConPrintf(1, "caverns_flut: the pump hall floods now"); } return; }
    if (c == 3)
    {
        if (F.phase != F20_RUN) { portConPrintf(1, "caverns_flut: not flooding yet (caverns_flut start)"); return; }
        F.ticks += 30 * 60; f20Levels();
        printf(F20 ": console: +30 s -> %.1f s\n", F.ticks / 60.0f);
        portConPrintf(1, "caverns_flut: +30 s (%.0f s)", F.ticks / 60.0f);
        return;
    }
    {   /* Bond to the trigger pumps: between them and the middle of their room, facing them */
        ObjectRecord *o[2]; coord3d m, pos, d; StandTile *stan; u8 rooms[2]; f32 y, len, th; s32 i;
        PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
        if (!bp || g_CurrentPlayer->bonddead || g_CameraMode != CAMERAMODE_FP) { portConPrintf(1, "caverns_flut: not now (Bond dead or a cutscene)"); return; }
        for (i = 0; i < 2; i++) { o[i] = objFindByTagId(F.trigTag[i]); if (!o[i] || !o[i]->prop) { portConPrintf(1, "caverns_flut: the pump controls are gone"); return; } }
        m.x = (o[0]->prop->pos.x + o[1]->prop->pos.x) * 0.5f; m.z = (o[0]->prop->pos.z + o[1]->prop->pos.z) * 0.5f; m.y = 0;
        {   /* towards the room's middle (its batch bounds; the room is loaded once the pumps are) */
            f32 cx = m.x, cz = m.z;
            if (f20RoomRect(F.trigRoom)) { cx = (F.bb[F.trigRoom][0] + F.bb[F.trigRoom][1]) * 0.5f / f20Bg(); cz = (F.bb[F.trigRoom][4] + F.bb[F.trigRoom][5]) * 0.5f / f20Bg(); }
            d.x = cx - m.x; d.z = cz - m.z; len = sqrtf(d.x * d.x + d.z * d.z);
            if (len < 1.0f) { d.x = 1.0f; d.z = 0.0f; len = 1.0f; }
        }
        pos.x = m.x + d.x / len * 90.0f * sc; pos.z = m.z + d.z / len * 90.0f * sc; pos.y = 0.0f;
        rooms[0] = (u8) F.trigRoom; rooms[1] = 0xff;
        stan = stanFindTileBelowPos(&pos, rooms, &y);
        if (!stan || !chrAdjustPosForSpawn(&pos, &stan, 0.0f, TRUE) || !stan || F.role[stan->room] != F20_ROLE_HALL)
        { portConPrintf(1, "caverns_flut: no free spot at the pumps - Bond stays"); printf(F20 ": console: no free spot\n"); return; }
        bp->pos = pos; bp->stan = stan;
        g_CurrentPlayer->field_488.collision_position.x = pos.x;
        g_CurrentPlayer->field_488.collision_position.y = pos.y;
        g_CurrentPlayer->field_488.collision_position.z = pos.z;
        g_CurrentPlayer->field_488.current_tile_ptr = stan;
        F.gTile = NULL; F.cValid = 0;
        th = atan2f(-(m.x - pos.x), m.z - pos.z) * (180.0f / 3.14159265f);
        if (th < 0.0f) th += 360.0f;
        g_CurrentPlayer->vv_theta = th; g_CurrentPlayer->vv_verta = 0.0f;
        printf(F20 ": console: Bond at (%.0f %.0f) room %d facing the trigger pumps\n", pos.x / sc, pos.z / sc, (s32) stan->room);
        portConPrintf(1, "caverns_flut: Bond at the first two pump controls (room %d) - shoot both, or: caverns_flut start", (s32) stan->room);
    }
}

/* ---------------------------------------------------------------- tests */
s32 portFlood20Stats(f32 *wHall, f32 *wShaft, s32 *phase, s32 *gateBlocks, s32 *drains, s32 *drowned)
{
    if (wHall) *wHall = F.wHall;
    if (wShaft) *wShaft = F.wShaft;
    if (phase) *phase = F.phase;
    if (gateBlocks) *gateBlocks = F.gateBlocks;
    if (drains) *drains = F.drains;
    if (drowned) *drowned = F.drowned;
    return F.armed;
}
