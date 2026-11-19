/* port_surbunk.c - SurBunk NATIVE: Surface 1 and Bunker 1 as ONE level, no stage change, no loading.
 *
 * On the Surface stage (our Mission Select entry, single player) the level is rebuilt at load time from the
 * two stock levels read from the ROM (nothing is written back, the ROM files stay untouched):
 *  - Surface 1: all stock rooms except the lower vent shaft (rooms 34 / 35), stock portals, stock stan;
 *  - Bunker 1: rooms 5..29 moved rigidly into Surface's space (live size 1:1, turned 180 degrees, its shaft right
 *    under Surface's vent tower: port/tools/surbunk/sbmap.py), new room ids 40..64. The entrance tunnel and the
 *    outside (rooms 1-4, 30) are dropped - Surface has the real ones. Their geometry streams from Bunker's own bg
 *    file (room table entries keep Bunker's offsets), vertices are moved at load;
 *  - generated (port_surbunk_geo.h): G1 = the ledge where Surface's wide shaft meets Bunker's narrow one (room 34),
 *    the connector tunnel C from Bunker's tunnel door to Surface's tunnel (rooms 35, 65..67), the hole column H
 *    under Surface's hatch on Bunker's shaft-bottom floor, the stan links between the parts.
 * Lifecycle: LevelBegin (bg.c, stan loaded) builds the combined stan image (exact replica of sbasm.py, checked by
 * FNV-1a), BgReady swaps room table / portals / stan after a floor preflight; RoomFile / RoomVtx / RoomSecGdl /
 * RoomData serve the rooms. Any mismatch: stock Surface stays (fail closed), logged with "surbunk:". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/player.h"
#include "port_surbunk_geo.h"
#include "port_surbunk_grate.h"
extern void *memset(void *, int, size_t);
extern void *memcpy(void *, const void *, size_t);
extern double floor(double);
extern char *getenv(const char *);

struct StanPrefixRecord { s32 stanfile; StandTile *ptr_firstroom; };
extern u8 list_of_tilesizes[];
extern void *portAllocHigh(u32 size);
extern s32 g_portStanFromRom;
extern struct StanPrefixRecord *portStanPackForProbe(struct StanPrefixRecord *file);
extern void stanDetermineEOF(struct StanPrefixRecord *file, s32 origBase, u8 *newBase);
extern void stanLoadFile(struct StanPrefixRecord *file);
extern void setLevelScale(f32 scale);
extern f32 level_scale;
extern struct StanPrefixRecord *stan_prefix;
extern f32 get_room_data_float2(void);
extern s32 getPlayerCount(void);
extern s32 get_is_ramrom_flag(void);
extern s32 portS1B1EntrySelected(void);
extern void *_fileNameLoadToBank(char *filename, s32 loadMethod, s32 size, u8 bank);
extern u8 *obGetBGFileData(u8 *bgname);
extern s32 fileGetIndex(u8 *resname);
extern s32 romdataFileServed(s32 index);
extern s32 romfileBgConvert(u8 *data, u32 size, const char *name);
extern u32 obGetFileRomSize(s32 index);
extern s32 *dword_CODE_bss_8007FF90;

#define SB "surbunk"
static const char kBunkBg[] = "bg/bg_sev_all_p.seg";
static const char kBunkStan[] = "Tbg_sev_all_p_stanZ";
#define SB_MAXTILES (SB_S_TILES + SB_B_TILES + SB_NGTILES)

static struct {
    s32 level, prepared, live, failed;
    u8 *bbg;                         /* Bunker bg file (host front matter) */
    bg_room_data *bRooms;            /* Bunker room table (index 0 = null record, 1..30, 31 = end record) */
    bg_portal_data_entry *bPortals;
    StandTile *sT[SB_S_TILES], *bT[SB_B_TILES];
    s32 nS, nB;
    f32 bOrg[SB_B_ROOMS + 2][3];     /* Bunker room origins (Bunker authored) */
    f32 nOrg[SB_MAXROOM + 2][3];     /* new origins of the Bunker rooms (Surface authored, integral) */
} N;
static u8 *s_stan; static u32 s_stanCap, s_firstOff;
static bg_room_data s_rooms[SB_MAXROOM + 3];
static bg_portal_data_entry s_portals[PORTMAX + 1];
static struct { u8 n, pad[3]; f32 p[8][3]; } s_portal[PORTMAX];

s32 portSurbunkNativeLive(void) { return N.live; }
s32 portSurbunkNativeLevel(void) { return N.level; }
/* native: which part a room is in - 0 Surface (1..33, 36..39), 1 Bunker (40..64), 2 the joints (G1 34, CW 35, CE / R1 / R2 65..67) */
s32 portSurbunkPart(s32 room)
{
    if (room == 34 || room == 35 || room >= 65) return 2;
    return room >= 40 ? 1 : 0;
}
/* sight / camera answer where no 3D line can be traced: the stock floor line is 2D and runs through the other part's
 * tiles (Bunker lies under Surface), so a guard / camera in one part never sees Bond in the other one on it */
extern s32 lvlGetCurrentStageToLoad(void);
s32 portSurbunkSightFallback(PropRecord *me, PropRecord *bond, s32 stock)
{
    s32 a, b;
    if (!stock || !N.live || lvlGetCurrentStageToLoad() != LEVELID_SURFACE || !me || !bond || !me->stan || !bond->stan) return stock;
    { static s32 on = -1; if (on < 0) { const char *v = getenv("GE_SBN_SIGHTFIX"); on = !(v && v[0] == '0'); } if (!on) return stock; }   /* A/B: 0 = stock */
    a = portSurbunkPart(me->stan->room); b = portSurbunkPart(bond->stan->room);
    return (a != 2 && b != 2 && a != b) ? 0 : stock;
}

/* the Surface hatch grate (the only fallaway door) falls through the hole column into the Bunker shaft: a player who
 * drops right behind it had it land on his head and hang in mid-air over the shaft floor (box gate 2026-11-17) */
s32 portSurbunkGrateNoBond(ObjectRecord *obj)
{
    return N.live && obj && obj->type == PROPDEF_DOOR && ((DoorRecord *)obj)->doorType == DOORTYPE_FALLAWAY
        && lvlGetCurrentStageToLoad() == LEVELID_SURFACE;
}

/* ... and when its fall ends on something above the shaft floor (the ray from its corner pivot meets the shaft's wall
 * geometry, how high depends on the tumble), it is set down on the floor below: 4.8 above it, as a free fall ends */
static void *s_grateDone;   /* reset at every level start */
void portSurbunkGrateSettle(ObjectRecord *obj)
{
    f32 sc, y = 0.0f, dy, k;
    coord3d q;
    StandTile *t;
    if (!portSurbunkGrateNoBond(obj) || !obj->prop || s_grateDone == (void *)obj) return;
    sc = get_room_data_float2();
    q = obj->prop->pos;                                   /* world units (runtime_pos is unscaled) */
    if (q.y > -500.0f * sc) return;                       /* still on the roof / not yet down the hole column */
    t = stanFindTileBelowPos(&q, obj->prop->rooms, &y);
    if (!t && obj->prop->stan) { extern f32 bondviewYPositionRelated(StandTile *, f32, f32); t = obj->prop->stan; y = bondviewYPositionRelated(t, q.x, q.z); }   /* its own tile (room 64, the hole column) */
    if (!t || !(y == y) || q.y - y < 10.0f * sc || q.y - y > 400.0f * sc) return;
    s_grateDone = (void *)obj;
    dy = y + 4.8f * sc - q.y;
    k = obj->runtime_pos.y != 0.0f ? q.y / obj->runtime_pos.y : 1.0f;
    printf("surbunk: hatch grate came to rest at %.1f, %.1f above the shaft floor: set down on it\n", q.y / sc, (q.y - y) / sc);
    obj->prop->pos.y += dy;
    obj->runtime_pos.y += k != 0.0f ? dy / k : dy;
    obj->prop->stan = t;
}

/* v5 (Rudi 11:51): the shot-off grate falls FLAT and straight down the shaft - a deterministic fall instead of the
 * stock fallaway tumble (which snagged on the ledge / hole rim and came to rest slanted): it keeps the closed hatch's
 * horizontal orientation, stays centred over the shaft (the closed hatch's x/z), falls with the stock prop gravity,
 * collides with nothing on the way. Driven from objTick's projectile branch (propobj.c).
 * v4 (Rudi 15:27): it lay across the catwalk at the shaft bottom (97 x 125, the catwalk is 55 wide). Now it shrinks
 * to 0.82 on the way down (out of sight below the G1 ledge; 80 x 102, it fits the water channel beside the catwalk),
 * touches the catwalk flat and tips off its west edge into the water pit (Bunker room 25: surface -1015, x 2990..3073
 * west of the catwalk): a fixed 0.75 s curve (falling, sliding west, rolling 25 deg east side down), then it lies in
 * the water against the pit wall, its bottom edge just under the surface, clear of the catwalk (x < 3068) */
extern struct ModelRoData_BoundingBoxRecord *chrobjGetBboxFromObjectRecord(ObjectRecord *obj);
extern f32 chrpropSumMatrixPosY(struct ModelRoData_BoundingBoxRecord *bbox, Mtxf *m);
extern void projectileFree(Projectile *projectile);
extern f32 g_GlobalTimerDelta;
PortGrateFall g_PortGrateFall;
static f32 s_gfRot[3][3]; static coord3d s_gfPos0; static s32 s_gfHave;
#define SB_GRATE_SCALE 0.82f
#define SB_GRATE_ROLL (-25.0f * 0.017453293f)     /* about world z: the east side (by the catwalk) down */
#define SB_GRATE_TIP_TICKS 45.0f
#define SB_WATER_Y (-1015.0f)
static void grateCapture(ObjectRecord *obj)
{   /* the closed hatch: its flat orientation and centre */
    DoorRecord *d = (DoorRecord *)obj;
    if (g_PortGrateFall.state || !obj->prop || (obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE)) return;
    if (d->openstate != DOORSTATE_STATIONARY || d->openPosition != 0.0f) return;
    for (s32 i = 0; i < 3; i++) for (s32 j = 0; j < 3; j++) s_gfRot[i][j] = obj->mtx.m[i][j];
    if (!s_gfHave) printf("surbunk: grate closed: prop pos %.1f %.1f %.1f, model pos %.1f %.1f %.1f (world)\n", obj->prop->pos.x, obj->prop->pos.y, obj->prop->pos.z, obj->runtime_pos.x, obj->runtime_pos.y, obj->runtime_pos.z);
    s_gfPos0 = obj->runtime_pos; s_gfHave = 1;   /* the model's position (prop->pos is the pad's: the stock flight starts from runtime_pos) */
}
/* the grate's matrix: the closed hatch's, scaled by k, rolled by a about world z */
static void grateMtx(f32 out[3][3], f32 k, f32 a)
{
    f32 c = cosf(a), s = sinf(a);
    for (s32 i = 0; i < 3; i++)
    {
        f32 x = s_gfRot[i][0] * k, y = s_gfRot[i][1] * k, z = s_gfRot[i][2] * k;
        out[i][0] = x * c - y * s; out[i][1] = x * s + y * c; out[i][2] = z;
    }
}
static void grateBox(struct ModelRoData_BoundingBoxRecord *bb, f32 m[3][3], f32 mn[3], f32 mx[3])
{   /* world-axis extents of the model bbox under m (relative to the model origin) */
    for (s32 j = 0; j < 3; j++) { mn[j] = 1e30f; mx[j] = -1e30f; }
    for (s32 k = 0; k < 8; k++)
    {
        f32 c[3] = { (k & 1) ? bb->Bounds.xmax : bb->Bounds.xmin, (k & 2) ? bb->Bounds.ymax : bb->Bounds.ymin, (k & 4) ? bb->Bounds.zmax : bb->Bounds.zmin };
        for (s32 j = 0; j < 3; j++)
        {
            f32 w = c[0] * m[0][j] + c[1] * m[1][j] + c[2] * m[2][j];
            if (w < mn[j]) mn[j] = w;
            if (w > mx[j]) mx[j] = w;
        }
    }
}
static f32 smooth01(f32 t) { t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t; return t * t * (3.0f - 2.0f * t); }
s32 portSurbunkGrateFlight(ObjectRecord *obj)
{
    PortGrateFall *g = &g_PortGrateFall;
    PropRecord *p;
    f32 dt, v1, y, sc, k, m3[3][3];
    StandTile *t;
    struct ModelRoData_BoundingBoxRecord *bb;
    if (!portSurbunkGrateNoBond(obj) || !(p = obj->prop) || !(obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) || !obj->projectile) return 0;
    if (!s_gfHave || g->state == 2) return 0;   /* never saw it closed: stock */
    sc = get_room_data_float2();
    bb = chrobjGetBboxFromObjectRecord(obj);
    if (g->state == 0)
    {   /* the fall starts: the shaft floor below the hatch centre (the highest tile well below the hole column) */
        coord3d q = s_gfPos0; f32 fy = 0.0f, mn[3], mx[3];
        printf("surbunk: grate fall: prop pos %.1f %.1f %.1f, model pos %.1f %.1f %.1f at the start\n", p->pos.x, p->pos.y, p->pos.z, obj->runtime_pos.x, obj->runtime_pos.y, obj->runtime_pos.z);
        {   /* under the G1 ledge, above the Bunker shaft floor (-870 authored): at its middle, else around it */
            static const f32 kOff[9][2] = { { 0, 0 }, { 20, 0 }, { -20, 0 }, { 0, 20 }, { 0, -20 }, { 40, 40 }, { -40, 40 }, { 40, -40 }, { -40, -40 } };
            t = NULL;
            for (s32 i = 0; i < 9 && !t; i++)
            {
                q.x = s_gfPos0.x + kOff[i][0] * sc; q.z = s_gfPos0.z + kOff[i][1] * sc; q.y = -800.0f * sc;
                t = stanFindTileBelowPos(&q, NULL, &fy);
                if (t && (fy / sc < -900.0f || fy / sc > -840.0f)) t = NULL;
            }
            if (!t) { q = p->pos; q.y = -800.0f * sc; t = stanFindTileBelowPos(&q, NULL, &fy); }
        }
        if (!t || !bb) { printf("surbunk: grate fall: no shaft floor below the hatch / no bbox: stock fall\n"); s_gfHave = 0; return 0; }
        g->scale = SB_GRATE_SCALE;
        grateMtx(m3, g->scale, 0.0f); grateBox(bb, m3, mn, mx);
        g->floorY = fy; g->floorTile = (void *)t;
        g->restY = fy - mn[1] + 4.0f;                          /* flat on the catwalk: where the tip starts */
        grateMtx(m3, g->scale, SB_GRATE_ROLL); grateBox(bb, m3, mn, mx);
        g->endX = (2992.0f + 1.5f) * sc - mn[0];               /* its west edge against the pit wall (x 2990) */
        g->endY = (SB_WATER_Y - 4.0f) * sc - mn[1];            /* its low (east) edge 4 under the water surface */
        g->endRoll = SB_GRATE_ROLL;
        for (s32 j = 0; j < 3; j++) { g->bbMin[j] = mn[j]; g->bbMax[j] = mx[j]; }
        g->bbMin[0] += g->endX; g->bbMax[0] += g->endX; g->bbMin[1] += g->endY; g->bbMax[1] += g->endY; g->bbMin[2] += s_gfPos0.z; g->bbMax[2] += s_gfPos0.z;
        g->startY = s_gfPos0.y; g->vy = 0.0f; g->ticks = 0; g->tipT = 0.0f; g->state = 1;
        printf("surbunk: grate fall: flat from %.1f to the catwalk %.1f (touch %.1f, room %d), centred at %.1f %.1f; then into the water: centre %.1f %.1f, roll %.0f deg, bbox x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f\n",
               s_gfPos0.y / sc, fy / sc, g->restY / sc, (s32)t->room, s_gfPos0.x / sc, s_gfPos0.z / sc, g->endX / sc, g->endY / sc, g->endRoll * 57.29578f,
               g->bbMin[0] / sc, g->bbMax[0] / sc, g->bbMin[1] / sc, g->bbMax[1] / sc, g->bbMin[2] / sc, g->bbMax[2] / sc);
    }
    obj->projectile->age = 0;
    obj->projectile->speed.x = obj->projectile->speed.y = obj->projectile->speed.z = 0.0f;
    dt = g_GlobalTimerDelta > 0.0f ? g_GlobalTimerDelta : 1.0f;
    g->ticks++;
    if (g->state == 1)
    {   /* flat, straight down; the scale goes from 1 to 0.82 between the hatch and the G1 ledge (-451) */
        v1 = g->vy - 0.27777779f * dt;                      /* stock PROP_PROJECTILE_GRAVITY_MODIFIER, trapezoidal like stock */
        y = obj->runtime_pos.y + dt * (g->vy + v1) * 0.5f;
        g->vy = v1;
        if (y <= g->restY) { y = g->restY; g->state = 3; g->tipT = 0.0f; printf("surbunk: grate fall: on the catwalk after %d ticks: tips into the water\n", g->ticks); }
        k = 1.0f + (g->scale - 1.0f) * smooth01((g->startY - y) / (g->startY + 451.0f * sc > 1.0f ? g->startY + 451.0f * sc : 1.0f));
        grateMtx(m3, k, 0.0f);
        for (s32 i = 0; i < 3; i++) for (s32 j = 0; j < 3; j++) obj->mtx.m[i][j] = m3[i][j];
        p->pos.x = obj->runtime_pos.x = s_gfPos0.x;
        p->pos.z = obj->runtime_pos.z = s_gfPos0.z;
        p->pos.y = obj->runtime_pos.y = y;
    }
    else
    {   /* the tip: off the catwalk's west edge, down into the water, rolling */
        f32 u, sx, fy;
        g->tipT += dt / SB_GRATE_TIP_TICKS; if (g->tipT > 1.0f) g->tipT = 1.0f;
        u = g->tipT;
        sx = smooth01(u * 1.4f);                            /* slides off first, */
        fy = u * u;                                         /* drops like a stone, */
        grateMtx(m3, g->scale, g->endRoll * smooth01(u * 1.2f));   /* rolls as it goes over the edge */
        for (s32 i = 0; i < 3; i++) for (s32 j = 0; j < 3; j++) obj->mtx.m[i][j] = m3[i][j];
        p->pos.x = obj->runtime_pos.x = s_gfPos0.x + (g->endX - s_gfPos0.x) * sx;
        p->pos.z = obj->runtime_pos.z = s_gfPos0.z;
        p->pos.y = obj->runtime_pos.y = g->restY + (g->endY - g->restY) * fy;
        y = p->pos.y;
    }
    {   /* its tile: the one under it (the hole column, the ledge room, the shaft) */
        coord3d q = p->pos;
        q.y += 2.0f;
        t = stanFindTileBelowPos(&q, NULL, NULL);
        if (t && g->state == 1) p->stan = t;
    }
    if (g->state == 3 && g->tipT >= 1.0f)
    {   /* in the water: stays (drawn with the shaft room) */
        p->stan = (StandTile *)g->floorTile;
        projectileFree(obj->projectile);
        obj->projectile = NULL;
        obj->runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE;
        g->state = 2; s_grateDone = (void *)obj;
        printf("surbunk: grate fall: in the water after %d ticks at %.1f %.1f (water %.0f), bbox x %.1f..%.1f (catwalk 3073..3128)\n", g->ticks, p->pos.x / sc, y / sc, SB_WATER_Y, g->bbMin[0] / sc, g->bbMax[0] / sc);
    }
    return 1;
}

/* gunfire: a guard hears Bond by distance alone; in the merged level the Bunker lies under the Surface, so the
 * padlock shots on the tower roof alerted the Bunker shaft guards through the ground (box gate 2026-11-17).
 * A guard in the other part (the connector / shaft joints count as both) does not hear him */
s32 portSurbunkHearBlocked(PropRecord *chrprop, PropRecord *bond)
{
    return !portSurbunkSightFallback(chrprop, bond, 1);
}

extern ObjectRecord *objFindByTagId(s32 tag);
/* v2.1: the connector's sentry gun (the merged level's only autogun) - hit, it sparks and smokes a little; destroyed
 * (stock explosion), it keeps smoking and sparking for a while. Stock smoke types / bullet sparks only */
extern s32 g_ClockTimer;
extern stagesetup g_CurrentSetup;
extern s32 sizepropdef(PropDefHeaderRecord *pdef);
extern s32 objGetDestroyedLevel(ObjectRecord *obj);
extern void explosionCreateSmoke(coord3d *pos, StandTile *stan, s16 smoke_type, u8 *rooms, s32 flags);
extern void *bullet_spark_create(coord3d *pos, s32 a, f32 size, s16 room);
static ObjectRecord *s_sentry; static s32 s_sentryScan, s_sentryT, s_sentryDeadT;
s32 g_PortSentryFx[3];   /* sparks, smokes, destroyed (for the box test) */
ObjectRecord *portSurbunkSentry(void) { return s_sentry; }
static void sentryFx(void)
{
    s32 dt = g_ClockTimer > 0 ? g_ClockTimer : 1, dead, hit;
    PropRecord *p;
    if (!s_sentryScan)
    {
        PropDefHeaderRecord *h = g_CurrentSetup.propDefs; s32 n = 0;
        s_sentryScan = 1;
        while (h && h->type != PROPDEF_END && n++ < 20000)
        {
            if (h->type == PROPDEF_AUTOGUN && ((ObjectRecord *)h)->prop) s_sentry = (ObjectRecord *)h;   /* the last one: ours (Surface has a stock one too) */
            { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
        }
        if (s_sentry) printf("surbunk: sentry gun at %.0f %.0f %.0f (room %d)\n", s_sentry->prop->pos.x / get_room_data_float2(), s_sentry->prop->pos.y / get_room_data_float2(), s_sentry->prop->pos.z / get_room_data_float2(), s_sentry->prop->stan ? (s32)s_sentry->prop->stan->room : -1);
    }
    if (!s_sentry || !(p = s_sentry->prop) || !p->stan) return;
    dead = objGetDestroyedLevel(s_sentry) > 0;
    hit = s_sentry->maxdamage > 0.0f;   /* NB: maxdamage = damage taken, damage = capacity */
    if (!dead && !hit) return;
    if (dead && !g_PortSentryFx[2]) { g_PortSentryFx[2] = 1; s_sentryDeadT = 0; printf("surbunk: sentry gun destroyed\n"); }
    if (dead) { s_sentryDeadT += dt; if (s_sentryDeadT > 25 * 60) return; }   /* 25 s after it went */
    s_sentryT += dt;
    {
        coord3d q = p->pos;
        q.y -= 8.0f * get_room_data_float2();                     /* under the ceiling mount */
        if (s_sentryT % (dead ? 17 : 41) < dt) { bullet_spark_create(&q, 1, 26.0f, (s16)p->stan->room); g_PortSentryFx[0]++; }
        if (s_sentryT % (dead ? 40 : 90) < dt) { explosionCreateSmoke(&q, p->stan, dead ? 2 : 7, p->rooms, 0); g_PortSentryFx[1]++; }
    }
}

/* v4 (Rudi 15:07): the Surface-side bunker door (Surface's sliding bunker door, pad 6, door 185, at the outer end of
 * the entrance tunnel) is locked from outside, as in Surface 1, and opens only from inside (the tunnel side, z below
 * the door line: the way out of the Bunker). Bond and guards alike: a guard outside does not open it either, so no
 * Surface guard walks into the tunnel / Bunker through it */
extern stagesetup g_CurrentSetup;
s32 g_PortSbDoorRefused[2];   /* Bond, guards (for the box test) */
static s32 sbIsBunkerDoor(DoorRecord *door, f32 *padz)
{
    BoundPadRecord *bp; s32 pad;
    if (!N.live || !door || lvlGetCurrentStageToLoad() != LEVELID_SURFACE || !g_CurrentSetup.boundpads) return 0;
    pad = ((ObjectRecord *)door)->pad;
    if (pad != 6 || ((ObjectRecord *)door)->obj != PROP_SEVDOORMETSLIDE) return 0;
    bp = &g_CurrentSetup.boundpads[pad];
    *padz = bp->pos.z; return 1;
}
s32 portSurbunkDoorLocked(PropRecord *who, DoorRecord *door)
{
    f32 pz;
    if (!who || !sbIsBunkerDoor(door, &pz)) return 0;
    if (who->pos.z <= pz) return 0;                       /* inside (the tunnel): opens as before */
    g_PortSbDoorRefused[who == g_CurrentPlayer->prop ? 0 : 1]++;
    return 1;
}

/* v4 (Rudi 15:07): whoever comes down the shaft stays down. The hole column H (room 64, the shaft floor under the
 * hatch) links to the Surface hatch funnel tiles on its outer edges (so Bond steps into the hole from any side,
 * sbgen.py), and the funnel slopes from the shaft floor up to the tower rim: a guard on the shaft floor who walked
 * off H was carried up that slope back to the Surface. Once Bond is down, H's links to the funnel go (one-way:
 * funnel -> H stays, so guards may still drop in); the waypoint graph has no shaft links at all */
static s32 s_shaftOneWay;
s32 g_PortSbShaftCut;
static void sbShaftOneWay(void)
{
    f32 sc = get_room_data_float2(), y = 0.0f;
    PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    if (s_shaftOneWay || !bp || !bp->stan || portSurbunkPart(bp->stan->room) != 1 || g_CurrentPlayer->field_70 / sc > -800.0f || !standTileStart) return;
    s_shaftOneWay = 1;
    for (s32 k = 0; k < 2; k++)
    {
        static const f32 kz[2] = { -2440.0f, -2505.0f };
        coord3d q = { .x = 3100.0f * sc, .y = -860.0f * sc, .z = kz[k] * sc };
        StandTile *t = stanFindTileBelowPos(&q, NULL, &y), *L;
        s32 c;
        if (!t || (t->id & 0xffff00) != 0x5b0000 || t->room != 64) { printf(SB ": shaft one-way: hole column tile %d not found (%p id %x)\n", k, (void *)t, t ? (u32)t->id : 0u); continue; }
        c = STAN_PTCOUNT(t->tail.half);
        for (s32 e = 0; e < c; e++)
        {
            if (!(t->points[e].link >> 4)) continue;
            L = (StandTile *)((u8 *)standTileStart + (t->points[e].link << 3));
            if (L->room == 64) continue;
            t->points[e].link = 0; g_PortSbShaftCut++;
        }
    }
    printf(SB ": shaft one-way: Bond is down, %d hole column links to the Surface funnel cut\n", g_PortSbShaftCut);
}


/* v4 (Rudi 15:29): the red wall alarm just inside the Surface bunker door (stock Surface alarm, authored 66 68 -57)
 * sits in the entrance tunnel (room 39, wall x 68) but is set in room 15 (outside): it was drawn - and could be
 * pressed (objTestForInteract needs it on screen) - only while room 15 was in view through the open door, about half
 * the time, and its back lay in the wall plane (z-fight by view angle). It goes into room 39, its back 1.5 off the wall */
s32 g_PortSbAlarmFix;
static s32 s_alarmFixed;
extern void chrpropDeregisterRooms(PropRecord *prop);
extern void chrpropRegisterRooms(PropRecord *prop);
static void sbAlarmFix(void)
{
    f32 sc = get_room_data_float2();
    PropDefHeaderRecord *h = g_CurrentSetup.propDefs; s32 n = 0;
    if (s_alarmFixed) return;
    s_alarmFixed = 1;
    while (h && h->type != PROPDEF_END && n++ < 20000)
    {
        ObjectRecord *o = (ObjectRecord *)h;
        if (h->type == PROPDEF_ALARM && o->prop)
        {
            PropRecord *p = o->prop;
            f32 ax = p->pos.x / sc, az = p->pos.z / sc, mx = -1e9f, dx = 0.0f, y = 0.0f;
            struct ModelRoData_BoundingBoxRecord *bb = chrobjGetBboxFromObjectRecord(o);
            if (ax > 30.0f && ax < 68.0f && az > -90.0f && az < -23.0f)
            {
                coord3d q = p->pos; StandTile *t;
                s32 r0 = p->stan ? p->stan->room : -1;
                if (bb)
                    for (s32 k = 0; k < 8; k++)
                    {
                        f32 c[3] = { (k & 1) ? bb->Bounds.xmax : bb->Bounds.xmin, (k & 2) ? bb->Bounds.ymax : bb->Bounds.ymin, (k & 4) ? bb->Bounds.zmax : bb->Bounds.zmin };
                        f32 wx = o->runtime_pos.x + c[0] * o->mtx.m[0][0] + c[1] * o->mtx.m[1][0] + c[2] * o->mtx.m[2][0];
                        if (wx / sc > mx) mx = wx / sc;
                    }
                if (mx > -1e8f && mx > 68.0f - 1.5f) dx = (68.0f - 1.5f - mx) * sc;
                p->pos.x += dx; o->runtime_pos.x += dx;
                q = p->pos; q.y = p->pos.y + 10.0f * sc;
                t = stanFindTileBelowPos(&q, NULL, &y);
                if (t && t->room == 39)
                {
                    chrpropDeregisterRooms(p);
                    p->stan = t; p->rooms[0] = 39; p->rooms[1] = 0xff;
                    chrpropRegisterRooms(p);
                }
                g_PortSbAlarmFix++;
                printf(SB ": tunnel alarm at %.1f %.1f %.1f: room %d -> %d, wall side %.2f -> %.2f (wall 68)\n", ax, p->pos.y / sc, az, r0, p->stan ? (s32)p->stan->room : -1, mx, mx + dx / sc);
            }
        }
        { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
    }
}

/* v4.1 (Rudi 19:05, could not finish v4): the way out is told on screen. Once Bond has been down in the Bunker part
 * and comes back up into the entrance tunnel (rooms 36..39), a top line says where the extraction is (the helipad)
 * or that objectives are still open (the exit there would fail the mission). Shown again after 45 s on the Surface. */
extern void hudmsgTopShow(char *text);
extern s32 objectiveGetCount(void);
extern s32 get_status_of_objective(s32 n);
extern s32 get_difficulty_for_objective(s32 n);
extern s32 lvlGetSelectedDifficulty(void);
static s32 s_exDown, s_exShownT, s_exClock;
static void sbExitHint(void)
{
    PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    s32 room, open = 0, n, i;
    static char msg[96];
    if (!bp || !bp->stan) return;
    s_exClock += g_ClockTimer > 0 ? g_ClockTimer : 0;
    room = bp->stan->room;
    if (room >= 40 && room <= 67) { s_exDown = 1; s_exShownT = 0; return; }
    if (!s_exDown || !(room >= 36 && room <= 39 || room < 34)) return;
    if (s_exShownT && s_exClock - s_exShownT < 45 * 60) return;
    if (!s_exShownT && !(room >= 36 && room <= 39)) return;
    n = objectiveGetCount();
    { s32 failed = 0;
    for (i = 0; i < n && i < 10; i++) if (get_difficulty_for_objective(i) <= lvlGetSelectedDifficulty() && get_status_of_objective(i) != OBJECTIVESTATUS_COMPLETE) { open++; if (get_status_of_objective(i) == OBJECTIVESTATUS_FAILED) failed++; }
    if (failed) snprintf(msg, sizeof msg, "Objective failed - mission cannot succeed. Extraction: the helipad.");
    else if (open) snprintf(msg, sizeof msg, "%d objective%s still open. Extraction: the helipad.", open, open == 1 ? "" : "s");
    else snprintf(msg, sizeof msg, "All objectives complete. Extraction: the helipad."); }
    hudmsgTopShow(msg); s_exShownT = s_exClock ? s_exClock : 1;
    printf("surbunk: exit hint: %s\n", msg);
}

void portSurbunkFrame(void)
{
    ObjectRecord *g;
    if (!N.live || lvlGetCurrentStageToLoad() != LEVELID_SURFACE) return;
    sentryFx();
    sbShaftOneWay();
    sbAlarmFix();
    sbExitHint();
    { extern void portSurbunkObjTick(void); portSurbunkObjTick(); }   /* v4.4: objectives one by one + radio */
    { extern void portSurbunkRappelTick(void); portSurbunkRappelTick(); }
    { extern void portSurbunkIntroTick(void); portSurbunkIntroTick(); }   /* v4.2: hatch, jump, pilot */
    g = objFindByTagId(5);
    if (g && g->type == PROPDEF_DOOR) grateCapture(g);
    if (s_grateDone) return;
    if (g && g->type == PROPDEF_DOOR && !(g->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE)) portSurbunkGrateSettle(g);
}

static s32 sbWanted(s32 levelid)
{
    const char *e = getenv("GE_SBN");
    if (e && e[0] == '0') return 0;
    return levelid == LEVELID_SURFACE && portS1B1EntrySelected() && getPlayerCount() == 1 && !get_is_ramrom_flag();
}
static s32 sbFail(const char *why) { printf(SB ": %s; stock Surface kept (SurBunk v4 path)\n", why); N.failed = 1; return 0; }

/* T: Bunker authored -> Surface authored (sbmap.py T, double precision, floor(x + 0.5)) */
static const double kS = SB_LS_S / SB_LS_B;
static s32 sbRnd(double v) { return (s32)floor(v + 0.5); }
static void sbT(const double b[3], double o[3])
{
    o[0] = SB_S_AX - kS * (b[0] - SB_B_AX);
    o[1] = SB_Y_LEDGE + kS * (b[1] - SB_B_AY);
    o[2] = SB_S_AZ - kS * (b[2] - SB_B_AZ);
}
static void sbTi(s32 x, s32 y, s32 z, s32 out[3])
{
    double b[3] = { x, y, z }, o[3];
    sbT(b, o); out[0] = sbRnd(o[0]); out[1] = sbRnd(o[1]); out[2] = sbRnd(o[2]);
}

/* ------------------------------------------------------------------ stan */
static s32 sbIndexTiles(struct StanPrefixRecord *img, StandTile **out, s32 max, const char *what)
{
    u8 *p = (u8 *)img->ptr_firstroom; s32 n = 0;
    while (p && *(u32 *)p) {
        StandTile *t = (StandTile *)p; s32 c = STAN_PTCOUNT(t->tail.half);
        if (n >= max || c < 3 || c > 10) { printf(SB ": %s stan: tile %d bad (count %d)\n", what, n, c); return -1; }
        out[n++] = t; p += list_of_tilesizes[c];
    }
    return n;
}
static s32 sbTileOfLink(StandTile **T, s32 n, u16 link)
{   /* link = (offset from the first tile + 0x80) / 8 */
    s32 off = (s32)link * 8 - 0x80, lo = 0, hi = n - 1;
    u8 *base = (u8 *)T[0];
    while (lo <= hi) {
        s32 mid = (lo + hi) / 2, o = (s32)((u8 *)T[mid] - base);
        if (o == off) return mid;
        if (o < off) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}
typedef struct { u8 src; u16 idx; } SbKey;
static struct { SbKey key[SB_MAXTILES]; s32 n; s32 idxS[SB_S_TILES], idxB[SB_B_TILES], idxG[SB_NGTILES]; s16 pts[SB_MAXTILES][10][3]; s32 lnk[SB_MAXTILES][10]; u8 room[SB_MAXTILES], cnt[SB_MAXTILES]; } A;
static u32 s_fnv;
static void sbPut(u32 v) { s_fnv = (s_fnv ^ (v & 0xff)) * 0x01000193u; s_fnv = (s_fnv ^ ((v >> 8) & 0xff)) * 0x01000193u; }
static s32 *sbIdx(s32 src, s32 i) { return src == 1 ? &A.idxS[i] : src == 2 ? &A.idxB[i] : &A.idxG[i]; }
static s32 sbBDropped(s32 i)
{
    if (!kSbBRoom[N.bT[i]->room]) return 1;
    for (u32 k = 0; k < sizeof kSbBTileDropExtra / sizeof kSbBTileDropExtra[0]; k++) if (kSbBTileDropExtra[k] == i) return 1;
    return 0;
}
static s32 sbRoomOf(s32 src, s32 i)
{
    if (src == 1) return kSbSRoomDrop[N.sT[i]->room] ? 0 : N.sT[i]->room;
    if (src == 2) return sbBDropped(i) ? 0 : kSbBRoom[N.bT[i]->room];
    return kSbTiles[i].room;
}
static s32 sbPrepareStan(void *stanfile)
{
    struct StanPrefixRecord *simg, *bimg;
    u32 *sw, *dw, regions, i, bytes = 0, need;
    s32 r, k, e, src;
    if (!g_portStanFromRom) return sbFail("Surface stan not ROM-served");
    simg = stanfile;
    if (!romdataFileServed(fileGetIndex((u8 *)kBunkStan))) return sbFail("Bunker 1 stan not ROM-served");
    bimg = _fileNameLoadToBank((char *)kBunkStan, 2, 0, 4);
    if (!bimg || !bimg->ptr_firstroom) return sbFail("Bunker 1 stan did not load");
    N.nS = sbIndexTiles(simg, N.sT, SB_S_TILES, "Surface"); N.nB = sbIndexTiles(bimg, N.bT, SB_B_TILES, "Bunker");
    if (N.nS != SB_S_TILES || N.nB != SB_B_TILES) { printf(SB ": stan tiles S %d (want %d) B %d (want %d)\n", N.nS, SB_S_TILES, N.nB, SB_B_TILES); return sbFail("stan not the expected ROM data"); }
    /* order: per room, Surface stock order, Bunker stock order, generated */
    A.n = 0;
    for (i = 0; i < SB_S_TILES; i++) A.idxS[i] = -1;
    for (i = 0; i < SB_B_TILES; i++) A.idxB[i] = -1;
    for (i = 0; i < SB_NGTILES; i++) A.idxG[i] = -1;
    for (r = 1; r <= SB_MAXROOM; r++)
        for (src = 1; src <= 3; src++) {
            s32 n = src == 1 ? SB_S_TILES : src == 2 ? SB_B_TILES : SB_NGTILES;
            for (k = 0; k < n; k++) if (sbRoomOf(src, k) == r) { *sbIdx(src, k) = A.n; A.key[A.n].src = src; A.key[A.n].idx = k; A.room[A.n] = r; A.n++; }
        }
    if (A.n != SB_STAN_TILES) { printf(SB ": combined stan %d tiles, want %d\n", A.n, SB_STAN_TILES); return sbFail("stan assembly"); }
    /* points + links */
    for (k = 0; k < A.n; k++) {
        s32 s = A.key[k].src, ix = A.key[k].idx, c;
        if (s == 3) {
            const SbTile *G = &kSbTiles[ix]; c = G->n;
            for (e = 0; e < c; e++) {
                A.pts[k][e][0] = G->p[e][0]; A.pts[k][e][1] = G->p[e][1]; A.pts[k][e][2] = G->p[e][2];
                A.lnk[k][e] = G->lsrc[e] ? *sbIdx(G->lsrc[e], G->lidx[e]) : -1;
                if (G->lsrc[e] && A.lnk[k][e] < 0) return sbFail("generated tile links a dropped tile");
            }
        } else {
            StandTile *t = s == 1 ? N.sT[ix] : N.bT[ix]; StandTile **TT = s == 1 ? N.sT : N.bT; s32 nn = s == 1 ? SB_S_TILES : SB_B_TILES;
            c = STAN_PTCOUNT(t->tail.half);
            for (e = 0; e < c; e++) {
                if (s == 1) { A.pts[k][e][0] = t->points[e].x; A.pts[k][e][1] = t->points[e].y; A.pts[k][e][2] = t->points[e].z; }
                else { s32 o[3]; sbTi(t->points[e].x, t->points[e].y, t->points[e].z, o); A.pts[k][e][0] = o[0]; A.pts[k][e][1] = o[1]; A.pts[k][e][2] = o[2]; }
                A.lnk[k][e] = -1;
                if (t->points[e].link) {
                    s32 j = sbTileOfLink(TT, nn, t->points[e].link);
                    if (j < 0) return sbFail("stock link unresolved");
                    A.lnk[k][e] = *sbIdx(s, j);   /* -1 when the target was dropped (must be edited below) */
                    if (A.lnk[k][e] < 0) A.lnk[k][e] = -2;
                }
            }
        }
        A.cnt[k] = c;
    }
    for (i = 0; i < SB_NEDITS; i++) {
        const SbEdit *E = &kSbEdits[i]; s32 k2 = *sbIdx(E->lv, E->tile), c, a, b;
        if (k2 < 0) return sbFail("edit on a dropped tile");
        c = A.cnt[k2]; a = E->edge; b = (a + 1) % c;
        if (A.pts[k2][a][0] != E->a[0] || A.pts[k2][a][2] != E->a[1] || A.pts[k2][b][0] != E->b[0] || A.pts[k2][b][2] != E->b[1]) {
            printf(SB ": edit %d: tile %d/%d edge %d is (%d,%d)-(%d,%d), want (%d,%d)-(%d,%d)\n", i, E->lv, E->tile, a,
                   A.pts[k2][a][0], A.pts[k2][a][2], A.pts[k2][b][0], A.pts[k2][b][2], E->a[0], E->a[1], E->b[0], E->b[1]);
            return sbFail("stan edit target moved");
        }
        A.lnk[k2][a] = *sbIdx(E->rsrc, E->ridx);
        if (A.lnk[k2][a] < 0) return sbFail("edit links a dropped tile");
    }
    for (i = 0; i < SB_NYEDITS; i++) { s32 k2 = *sbIdx(kSbYEdits[i].lv, kSbYEdits[i].tile); if (k2 < 0) return sbFail("y edit on a dropped tile"); A.pts[k2][kSbYEdits[i].pt][1] = kSbYEdits[i].y; }
    for (k = 0; k < A.n; k++) for (e = 0; e < A.cnt[k]; e++) if (A.lnk[k][e] == -2) { printf(SB ": tile %d/%d edge %d still links a dropped tile\n", A.key[k].src, A.key[k].idx, e); return sbFail("dangling link"); }
    s_fnv = 0x811c9dc5u;
    for (k = 0; k < A.n; k++) {
        sbPut(A.room[k]); sbPut(A.cnt[k]);
        for (e = 0; e < A.cnt[k]; e++) { sbPut((u16)A.pts[k][e][0]); sbPut((u16)A.pts[k][e][1]); sbPut((u16)A.pts[k][e][2]); sbPut(A.lnk[k][e] < 0 ? 0xffff : (u32)A.lnk[k][e]); }
    }
    if (s_fnv != SB_STAN_FNV) { printf(SB ": combined stan fnv %08x, want %08x\n", s_fnv, SB_STAN_FNV); return sbFail("stan checksum"); }
    /* the image: Surface's header layout, our tiles */
    sw = (u32 *)simg;
    for (regions = 0; regions < 512 && sw[2 + regions]; regions++);
    if (regions == 512) return sbFail("stan header");
    s_firstOff = 8 + (regions + 1) * 4;
    {
        static u32 off[SB_MAXTILES];
        for (k = 0; k < A.n; k++) { off[k] = bytes; bytes += list_of_tilesizes[A.cnt[k]]; }
        need = s_firstOff + bytes + 16;
        if ((bytes + 0x80) / 8 > 0xffff) return sbFail("stan too large for 16-bit links");
        if (need > s_stanCap) { u8 *b = portAllocHigh(need + 4096); if (!b) return sbFail("no memory for the stan"); s_stan = b; s_stanCap = need + 4096; }
        memset(s_stan, 0, need);
        dw = (u32 *)s_stan; dw[0] = sw[0]; dw[1] = (u32)(uintptr_t)(s_stan + s_firstOff);
        for (i = 0; i < regions; i++) dw[2 + i] = dw[1];
        for (k = 0; k < A.n; k++) {
            StandTile *t = (StandTile *)(s_stan + s_firstOff + off[k]); s32 s = A.key[k].src, ix = A.key[k].idx;
            if (s == 3) {
                const SbTile *G = &kSbTiles[ix]; StandTile *m = G->midSrc == 1 ? N.sT[G->midIdx] : N.bT[G->midIdx];
                t->id = 0x5B0000 + ix; t->room = A.room[k];
                t->mid.half = m->mid.half;
                t->tail.half = (s16)(G->n | (G->hdr[0] << 4) | (G->hdr[1] << 8) | (G->hdr[2] << 12));
            } else {
                StandTile *o = s == 1 ? N.sT[ix] : N.bT[ix];
                t->id = o->id; t->room = A.room[k]; t->mid.half = o->mid.half; t->tail.half = o->tail.half;
            }
            for (e = 0; e < A.cnt[k]; e++) {
                t->points[e].x = A.pts[k][e][0]; t->points[e].y = A.pts[k][e][1]; t->points[e].z = A.pts[k][e][2];
                t->points[e].link = A.lnk[k][e] < 0 ? 0 : (u16)((off[A.lnk[k][e]] + 0x80) / 8);
            }
        }
    }
    N.prepared = 1;
    printf(SB ": combined stan prepared: %d tiles (Surface %d, Bunker %d, generated %d), fnv %08x ok\n", A.n, SB_S_TILES, SB_B_TILES, SB_NGTILES, s_fnv);
    return 1;
}

/* ------------------------------------------------------------------ bg */
static s32 sbLoadBunkerBg(void)
{
    s32 idx = fileGetIndex((u8 *)kBunkBg), i;
    u32 *h;
    if (idx < 0 || !romdataFileServed(idx)) return sbFail("Bunker 1 bg not ROM-served");
    N.bbg = obGetBGFileData((u8 *)kBunkBg);
    if (!N.bbg) return sbFail("Bunker 1 bg missing");
    romfileBgConvert(N.bbg, obGetFileRomSize(idx), kBunkBg);
    h = (u32 *)N.bbg;
    N.bRooms = (bg_room_data *)(N.bbg + (h[1] & 0xffffff));
    N.bPortals = (bg_portal_data_entry *)(N.bbg + (h[2] & 0xffffff));
    for (i = 1; i <= SB_B_ROOMS + 1; i++) if (!N.bRooms[i].pPriMappingBin) return sbFail("Bunker room table shorter than expected");
    if (N.bRooms[SB_B_ROOMS + 2].pPriMappingBin) return sbFail("Bunker room table longer than expected");
    for (i = 0; i < SB_B_PORTALS; i++) if (!N.bPortals[i].offset_portal) return sbFail("Bunker portal table shorter than expected");
    if (N.bPortals[SB_B_PORTALS].offset_portal) return sbFail("Bunker portal table longer than expected");
    for (i = 1; i <= SB_B_ROOMS; i++) {
        N.bOrg[i][0] = N.bRooms[i].pos.x; N.bOrg[i][1] = N.bRooms[i].pos.y; N.bOrg[i][2] = N.bRooms[i].pos.z;
        if (kSbBRoom[i]) { s32 o[3]; sbTi((s32)N.bOrg[i][0], (s32)N.bOrg[i][1], (s32)N.bOrg[i][2], o); for (s32 c = 0; c < 3; c++) N.nOrg[kSbBRoom[i]][c] = (f32)o[c]; }
    }
    return 1;
}

void portSurbunkLevelBegin(s32 levelid, void *stanfile)
{
    s_sentry = NULL; s_sentryScan = s_sentryT = s_sentryDeadT = 0; memset(g_PortSentryFx, 0, sizeof g_PortSentryFx);
    s_grateDone = NULL; memset(&g_PortGrateFall, 0, sizeof g_PortGrateFall); s_gfHave = 0; s_shaftOneWay = 0; s_alarmFixed = 0; s_exDown = s_exShownT = s_exClock = 0;
    { extern void portSurbunkRappelReset(void); portSurbunkRappelReset(); }
    memset(&N, 0, sizeof N);
    if (!sbWanted(levelid)) return;
    N.level = 1;
    if (!sbLoadBunkerBg()) return;
    { extern s32 portSurbunkSetupBuild(void); if (!portSurbunkSetupBuild()) { sbFail("merged setup"); return; } }
    sbPrepareStan(stanfile);
}
s32 portSurbunkMemaExtra(s32 stage) { return stage == LEVELID_SURFACE && portS1B1EntrySelected() ? 3 * 1024 * 1024 : 0; }

static s32 sbBunkerRoomOf(s32 room)   /* combined id -> Bunker room, 0 if not a Bunker room */
{
    if (room < 40 || room > 64) return 0;
    for (s32 i = 1; i <= SB_B_ROOMS; i++) if (kSbBRoom[i] == room) return i;
    return 0;
}
static const SbRoom *sbGRoom(s32 room) { for (s32 i = 0; i < SB_NGROOMS; i++) if (kSbRooms[i].room == room) return &kSbRooms[i]; return NULL; }

static s32 sbCsize(bg_room_data *T, s32 i, s32 kind)
{   /* bg.c's compressed-size rule on Bunker's own table */
    s32 p, s;
    if (kind == 0) { if (!T[i].pPointTableBin) return 0; for (p = i + 1; !T[p].pPointTableBin; p++); return (s32)T[p].pPointTableBin - (s32)T[i].pPointTableBin; }
    if (kind == 1) {
        if (!T[i].pPriMappingBin) return 0;
        for (p = i + 1; !T[p].pPriMappingBin; p++);
        for (s = i; !T[s].pSecMappingBin; s++);
        return p <= s ? (s32)T[p].pPriMappingBin - (s32)T[i].pPriMappingBin : (s32)T[s].pSecMappingBin - (s32)T[i].pPriMappingBin;
    }
    if (!T[i].pSecMappingBin) return 0;
    for (p = i + 1; !T[p].pPriMappingBin; p++);
    for (s = i + 1; !T[s].pSecMappingBin; s++);
    return p <= s ? (s32)T[p].pPriMappingBin - (s32)T[i].pSecMappingBin : (s32)T[s].pSecMappingBin - (s32)T[i].pSecMappingBin;
}

static s32 sbPreflight(void)
{   /* every generated floor tile is found at its own centre (and the hole column above Bunker's floor) */
    for (s32 i = 0; i < SB_NGTILES; i++) {
        const SbTile *G = &kSbTiles[i]; f32 c[3] = { 0, 0, 0 }; f32 sc = get_room_data_float2();
        for (s32 e = 0; e < G->n; e++) for (s32 k = 0; k < 3; k++) c[k] += G->p[e][k];
        coord3d pos = { .x = c[0] / G->n * sc, .y = (c[1] / G->n + 20) * sc, .z = c[2] / G->n * sc };
        u8 rooms[2] = { G->room, 0xff };
        StandTile *t = stanFindTileBelowPos(&pos, rooms, NULL);
        if (!t || t->room != G->room || t->id != (u32)(0x5B0000 + i)) {
            printf(SB ": floor preflight FAILED for generated tile %d (room %d): found %p room %d id %x\n", i, G->room, (void *)t, t ? t->room : -1, t ? t->id : 0);
            return 0;
        }
    }
    return 1;
}

void portSurbunkBgReady(void)
{
    s32 n, k, i, saved;
    f32 savedScale = level_scale;
    struct StanPrefixRecord *stockStan;
    if (!N.level || !N.prepared || N.failed) return;
    if (g_MaxNumRooms != SB_S_MAXROOMS || !g_BgPortals || !ptr_bgdata_room_fileposition_list) { printf(SB ": maxrooms %d (want %d)\n", g_MaxNumRooms, SB_S_MAXROOMS); sbFail("Surface BG not as expected"); return; }
    for (n = 0; n < PORTMAX && g_BgPortals[n].offset_portal; n++);
    if (n != SB_S_PORTALS) { printf(SB ": Surface portals %d (want %d)\n", n, SB_S_PORTALS); sbFail("Surface portals"); return; }
    /* stan */
    stockStan = stan_prefix;
    saved = g_portStanFromRom; g_portStanFromRom = 1;
    stanDetermineEOF((struct StanPrefixRecord *)s_stan, 0, s_stan);
    stanLoadFile((struct StanPrefixRecord *)s_stan);
    setLevelScale(savedScale);
    g_portStanFromRom = saved;
    if (!sbPreflight()) {
        saved = g_portStanFromRom; g_portStanFromRom = 1;
        stanDetermineEOF(stockStan, 0, (u8 *)stockStan); stanLoadFile(stockStan); setLevelScale(savedScale);
        g_portStanFromRom = saved;
        sbFail("floor preflight"); return;
    }
    /* room table */
    memset(s_rooms, 0, sizeof s_rooms);
    for (k = 0; k <= SB_S_ROOMS; k++) s_rooms[k] = ptr_bgdata_room_fileposition_list[k];
    s_rooms[SB_MAXROOM + 1] = ptr_bgdata_room_fileposition_list[SB_S_ROOMS + 1];   /* end record */
    for (k = 40; k <= SB_MAXROOM; k++) memset(&g_BgRoomInfo[k], 0, sizeof(s_room_info));
    for (i = 1; i <= SB_B_ROOMS; i++) {
        s32 r = kSbBRoom[i];
        if (!r) continue;
        s_rooms[r] = N.bRooms[i];
        s_rooms[r].pos.x = N.nOrg[r][0]; s_rooms[r].pos.y = N.nOrg[r][1]; s_rooms[r].pos.z = N.nOrg[r][2];
        g_BgRoomInfo[r].csize_point_index_binary = sbCsize(N.bRooms, i, 0);
        g_BgRoomInfo[r].csize_primary_DL_binary = sbCsize(N.bRooms, i, 1);
        g_BgRoomInfo[r].csize_secondary_DL_binary = sbCsize(N.bRooms, i, 2);
        g_BgRoomInfo[r].cur_room_totalsize = -1;
    }
    for (k = 0; k < SB_NGROOMS; k++) {
        s32 r = kSbRooms[k].room;
        memset(&g_BgRoomInfo[r], 0, sizeof(s_room_info));
        s_rooms[r] = ptr_bgdata_room_fileposition_list[1];   /* non-NULL stream words; never read (RoomData serves) */
        s_rooms[r].pSecMappingBin = NULL;
        s_rooms[r].pos.x = kSbRooms[k].org[0]; s_rooms[r].pos.y = kSbRooms[k].org[1]; s_rooms[r].pos.z = kSbRooms[k].org[2];
        g_BgRoomInfo[r].csize_point_index_binary = 1;
        g_BgRoomInfo[r].csize_primary_DL_binary = 1;
        g_BgRoomInfo[r].cur_room_totalsize = -1;
    }
    for (k = 1; k <= SB_MAXROOM; k++) if (!s_rooms[k].pPriMappingBin || !s_rooms[k].pPointTableBin) { printf(SB ": room %d has no streams\n", k); sbFail("room table"); return; }
    /* portals: Surface stock (96 replaced), Bunker moved, new */
    memset(s_portals, 0, sizeof s_portals);
    n = 0;
    for (k = 0; k < SB_S_PORTALS; k++) s_portals[n++] = g_BgPortals[k];
    {   /* Bunker portals after Surface's, then the new ones (indices stable for Surface's special portal lists) */
        s32 m = 0;
        for (k = 0; k < SB_B_PORTALS; k++) {
            bg_portal_data_entry *E = &N.bPortals[k];
            bg_portal_entry *src = (bg_portal_entry *)(N.bbg + ((u32)(uintptr_t)E->offset_portal & 0xffffff));
            s32 r1 = kSbBPortalRoom[E->connectedRoom1], r2 = kSbBPortalRoom[E->connectedRoom2], np = src->numPoints;
            if (kSbBPortalDrop[k]) continue;
            if (!r1 || !r2 || np < 3 || np > 8) { printf(SB ": Bunker portal %d (%d-%d, %d points) unexpected\n", k, E->connectedRoom1, E->connectedRoom2, np); sbFail("Bunker portals"); return; }
            s_portal[m].n = np;
            for (i = 0; i < np; i++) {
                double b[3] = { (&src->point)[i].x, (&src->point)[i].y, (&src->point)[i].z }, o[3];
                sbT(b, o); s_portal[m].p[i][0] = (f32)o[0]; s_portal[m].p[i][1] = (f32)o[1]; s_portal[m].p[i][2] = (f32)o[2];
            }
            s_portals[n].offset_portal = (bg_portal_entry *)&s_portal[m];
            s_portals[n].connectedRoom1 = r1; s_portals[n].connectedRoom2 = r2;
            s_portals[n].controlbytes1 = E->controlbytes1; s_portals[n].controlbytes2 = E->controlbytes2;
            n++; m++;
        }
        for (k = 0; k < SB_NPORTALS; k++) {
            const SbPortal *P = &kSbPortals[k]; s32 slot = P->replaceS >= 0 ? P->replaceS : n++;
            if (P->replaceS >= 0 && !(g_BgPortals[slot].connectedRoom1 == 34 || g_BgPortals[slot].connectedRoom2 == 34)) { sbFail("portal to replace is not the shaft's"); return; }
            s_portal[m].n = 4; memcpy(s_portal[m].p, P->p, sizeof P->p);
            s_portals[slot].offset_portal = (bg_portal_entry *)&s_portal[m];
            s_portals[slot].connectedRoom1 = P->r1; s_portals[slot].connectedRoom2 = P->r2;
            s_portals[slot].controlbytes1 = s_portals[slot].controlbytes2 = 0;
            m++;
        }
        if (n >= PORTMAX) { sbFail("too many portals"); return; }
    }
    ptr_bgdata_room_fileposition_list = s_rooms;
    g_BgPortals = s_portals;
    g_MaxNumRooms = SB_MAXROOM + 1;
    N.live = 1;
    { extern void portSurbunkObjReset(void); portSurbunkObjReset(); }
    printf(SB ": native SurBunk live: %d rooms (Surface 1..39 minus 34/35, Bunker 40..64, generated %d), %d portals, %d stan tiles\n",
           SB_MAXROOM, SB_NGROOMS, n, A.n);
}

/* bg.c room loaders */
const char *portSurbunkRoomFile(s32 room) { return N.live && sbBunkerRoomOf(room) ? kBunkBg : NULL; }

s32 portSurbunkRoomData(s32 room, s32 kind, u8 *dst, s32 len, s32 *size)
{   /* generated rooms: vertex table (kind 0, swapped to host) / primary DL (kind 1) */
    const SbRoom *R;
    s32 bytes, i, f;
    if (!N.live || kind > 1 || !(R = sbGRoom(room))) return 0;
    bytes = kind == 0 ? (s32)R->vtxBytes : (s32)R->dlBytes;
    if (len < bytes) { if (size) *size = -1; return 1; }
    memcpy(dst, kind == 0 ? R->vtx : R->dl, bytes);
    if (kind == 0) for (i = 0; i < bytes; i += 16) for (f = 0; f < 12; f += 2) { u8 t = dst[i + f]; dst[i + f] = dst[i + f + 1]; dst[i + f + 1] = t; }
    if (size) *size = bytes;
    return 1;
}

/* v4 item 8: Surface 36 / 37's tunnel floor re-UVed onto the connector's tile grid (one world-aligned grid from the
 * vestibule to 38's ramp foot). Every vertex is checked first (stock s/t, one common room offset): any mismatch and
 * the room keeps its stock UVs. Colours (36's dark band) are not touched. */
static s32 s_floorFixed;
s32 portSurbunkFloorFixed(void) { return s_floorFixed; }
static void sbFloorFix(s32 room, u8 *dst, s32 bytes)
{
    s32 k, n = 0, ok = 1, have = 0, off[3] = {0, 0, 0};
    for (k = 0; k < SB_NFLOORFIX; k++) {
        const s16 *f = kSbFloorFix[k]; s16 *v;
        if (f[0] != room) continue;
        if ((f[1] + 1) * 16 > bytes) { ok = 0; break; }
        v = (s16 *)(dst + f[1] * 16);
        if (v[4] != f[5] || v[5] != f[6]) { ok = 0; break; }
        if (!have) { off[0] = v[0] - f[2]; off[1] = v[1] - f[3]; off[2] = v[2] - f[4]; have = 1; }
        else if (v[0] - f[2] != off[0] || v[1] - f[3] != off[1] || v[2] - f[4] != off[2]) { ok = 0; break; }
        n++;
    }
    if (!n) return;
    if (!ok) { printf(SB ": room %d floor vertices differ from stock: floor grid kept stock\n", room); return; }
    for (k = 0; k < SB_NFLOORFIX; k++) {
        const s16 *f = kSbFloorFix[k]; s16 *v;
        if (f[0] != room) continue;
        v = (s16 *)(dst + f[1] * 16); v[4] = f[7]; v[5] = f[8];
    }
    s_floorFixed |= room == 36 ? 1 : 2;
    printf(SB ": room %d floor: %d vertices on the connector tile grid\n", room, n);
}

s32 portSurbunkRoomVtx(s32 room, u8 *dst, s32 len, s32 result)
{   /* Bunker rooms: vertices (host order) moved into Surface's space: absolute -> T -> minus the new origin */
    s32 b = N.live ? sbBunkerRoomOf(room) : 0, i;
    (void)len;
    if (N.live && !b && result > 0) sbFloorFix(room, dst, result);
    if (!b || result <= 0) return result;
    for (i = 0; i + 16 <= result; i += 16) {
        s16 *v = (s16 *)(dst + i); s32 o[3];
        sbTi((s32)v[0] + (s32)N.bOrg[b][0], (s32)v[1] + (s32)N.bOrg[b][1], (s32)v[2] + (s32)N.bOrg[b][2], o);
        v[0] = (s16)(o[0] - (s32)N.nOrg[room][0]); v[1] = (s16)(o[1] - (s32)N.nOrg[room][1]); v[2] = (s16)(o[2] - (s32)N.nOrg[room][2]);
    }
    return result;
}

static s32 s_capMasked;
s32 portSurbunkCapMasked(void) { return s_capMasked; }
s32 portSurbunkRoomSecGdl(s32 room, u8 *dst, s32 expanded)
{   /* Bunker 28: the shaft cap and roof (4 tris of the secondary DL) go - the shaft is open into G1 */
    u32 h = 0x811c9dc5u; s32 i;
    if (!N.live || room != kSbBRoom[SB_CAP_ROOM_B]) return expanded;
    if (expanded != SB_CAP_SEC_LEN) { printf(SB ": Bunker 28 secondary DL %d bytes (want %d): cap kept\n", expanded, SB_CAP_SEC_LEN); return expanded; }
    for (i = 0; i < expanded; i++) h = (h ^ dst[i]) * 0x01000193u;
    if (h != SB_CAP_SEC_FNV) { printf(SB ": Bunker 28 secondary DL differs: cap kept\n"); return expanded; }
    for (i = 0; i < SB_NCAPMASK; i++) {
        u8 *c = dst + kSbCapMask[i][0]; s32 k = kSbCapMask[i][1];
        u32 w0 = ((u32)c[0] << 24) | ((u32)c[1] << 16) | ((u32)c[2] << 8) | c[3], w1 = ((u32)c[4] << 24) | ((u32)c[5] << 16) | ((u32)c[6] << 8) | c[7];
        if ((w0 >> 24) != 0xb1) { printf(SB ": cap mask %d not a TRI4\n", i); return expanded; }
        w0 &= ~(0xfu << (k * 4)); w1 &= ~(0xffu << (k * 8));
        c[0] = w0 >> 24; c[1] = w0 >> 16; c[2] = w0 >> 8; c[3] = w0; c[4] = w1 >> 24; c[5] = w1 >> 16; c[6] = w1 >> 8; c[7] = w1;
    }
    s_capMasked++;
    return expanded;
}

/* v2.1: the run's sentry gun hits a third as hard as a stock Control gun (fair on 007: Bond has time to
 * back off or shoot it down); every other autogun stock */
f32 portSurbunkSentryDamageScale(ObjectRecord *o)
{
    return (o && s_sentry && o == s_sentry) ? 0.33f : 1.0f;
}
