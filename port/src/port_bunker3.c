/* port_bunker3.c - Bunker 3 STANDALONE: an own level on the Bunker 2 stage slot.
 *
 * Bunker 3 no longer extends Bunker 2. The BG room table, the portal list, the stan and the setup
 * are REPLACED while portBunker3Active() (Main sets it from the Bunker 3 mission slot):
 * 106 own BG rooms (ids 1..106, room 0 = the stock null record, end record after the last),
 * own portals (wall + horizontal ceiling-grating portals), own stan only (stock tiles dropped;
 * crawl-shaft tiles carry stan special 1 = force crouch in the low nibble of mid.half), the
 * stock global sight command list disabled (dword_CODE_bss_8007FF90 = NULL: Bunker 2's list
 * names stock rooms). Geometry, light, stan and portals come from port/tools/bunker3
 * (layout.py -> build.py -> emit.py) as port_bunker3_geo.h. Lifecycle (control_v9):
 *
 *  LevelBegin  packed stan image of the generated tiles only (links checked, fail closed)
 *  BgReady     live stock counts checked (stage really is Bunker 2), candidate stan
 *              preflighted through the real finder (one probe per room), then room table,
 *              portals and sight list are swapped. Any mismatch: stock Bunker 2 stays.
 *  RoomData    serves the rooms' vertex tables / primary DLs
 *  Tick        fan rotors (rest pose + angle) and machine hum
 *  Setup       pure Bunker 3 setup: stock pads kept as unused padding, NO stock prop records,
 *              stock waypoints/groups dropped; our doors, gratings (Door + 4 PROP_HATCHBOLT +
 *              4 LockDoor each, as Train), cameras, alarms, hidden walls; Bond spawns on S3_start.
 *
 * Single player only (multiplayer keeps stock Bunker 2: portBunker3Active() is never set there by
 * Main; the setup hook refuses getPlayerCount() != 1). Nothing here runs outside LEVELID_BUNKER2;
 * the ROM is never touched. NOT tested in game (offline build + checks only). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/lv.h"
#include "game/player.h"
#include "game/propobj.h"
#include "game/loadobjectmodel.h"
#include "snd.h"
#include "music.h"
#include "port_bunker3.h"
#include "port_bunker3_geo.h"
/* the project's include/ shadows parts of libc (as in port_controlpatch.c) */
extern void *memset(void *, int, size_t);
extern void *memcpy(void *, const void *, size_t);
extern float fabsf(float), sqrtf(float), sinf(float), cosf(float), floorf(float), ceilf(float), fmodf(float, float), roundf(float);
#define B3_PI 3.14159265f

#define B3_LAST_ROOM (B3_FIRST_ROOM + B3_NROOMS - 1)
#define B3_ENDSLOT B3_STOCK_MAXROOMS          /* stock end record slot (69), copied behind our last room */
_Static_assert(B3_LAST_ROOM + 2 <= 139, "room ids stay below the engine room-array limit (firststaninroom[139])");
_Static_assert(B3_FIRST_ROOM == 1 && B3_STANDALONE, "standalone: own room table from id 1");
extern s32 *dword_CODE_bss_8007FF90;   /* bg.c: global sight command list (stock room ids) */

struct StanPrefixRecord { s32 stanfile; StandTile *ptr_firstroom; };
extern u8 list_of_tilesizes[];
extern void *portAllocHigh(u32 size);
extern s32 g_portStanFromRom;
extern struct StanPrefixRecord *portStanPackForProbe(struct StanPrefixRecord *file);
extern void stanDetermineEOF(struct StanPrefixRecord *file, s32 origBase, u8 *newBase);
extern void stanLoadFile(struct StanPrefixRecord *file);
extern f32 get_room_data_float2(void);
extern f32 level_scale;
extern void setLevelScale(f32 scale);
extern struct StanPrefixRecord *stan_prefix;
extern void portRoomCacheRoomFreed(s32 room);
extern s32 sub_GAME_7F053894(coord3d *pos, f32 low, f32 high);
extern void portSndApplyPan(ALSoundState *st, coord3d *pos);
extern f32 g_GlobalTimerDelta;

static s32 s_b3Level, s_b3Prepared, s_b3Live;
static u8 *s_b3Stan;
static u32 s_b3StanCap, s_b3FirstOff;
static bg_room_data s_b3Rooms[B3_LAST_ROOM + 3];   /* + end record copy + zero terminator */
static bg_portal_data_entry s_b3Portals[PORTMAX + 1];
static struct { u8 n, pad[3]; f32 p[4][3]; } s_b3Portal[B3_NPORTALS];

static int s_b3Active;   /* default 0: stock Bunker 2 */
int portBunker3Active(void) { return s_b3Active; }
void portBunker3SetActive(int on) { s_b3Active = on ? 1 : 0; }
s32 portBunker3Live(void) { return s_b3Live; }

static u32 s_b3NewTileOff[B3_NTILES];   /* offsets (from the first tile) of the tiles */

/* The stock stan file only donates its header layout (region slots); the image holds our tiles only. */
static void b3PrepareStan(void *stanfile) {
    struct StanPrefixRecord *src;
    u32 *sw, *dw, need, regions, i, bytes = 0;
    s32 e, k, internal = 0, wantInternal = 0, crouch = 0;
    u8 *nf;
    if (!stanfile) return;
    src = g_portStanFromRom ? stanfile : portStanPackForProbe(stanfile);
    if (!src || !src->ptr_firstroom) return;
    sw = (u32 *)src;
    for (regions = 0; regions < 512 && sw[2 + regions]; regions++);
    if (regions == 512) return;   /* 0 region slots is the normal PC case (romfile stan conversion); only an unterminated header is refused */
    s_b3FirstOff = 8 + (regions + 1) * 4;
    if ((u8 *)src->ptr_firstroom != (u8 *)src + s_b3FirstOff) { printf("bunker3: stan header not as expected; stock level kept\n"); return; }
    for (k = 1; k < B3_NTILES; k++)   /* stanBuildRoomData indexes the first tile of each run: rooms contiguous */
        if (kB3Tiles[k].room < kB3Tiles[k - 1].room) { printf("bunker3: generated tiles not sorted by room; stock level kept\n"); return; }
    for (k = 0; k < B3_NTILES; k++) {
        if (kB3Tiles[k].n < 3 || kB3Tiles[k].n > B3_MAXPTS || kB3Tiles[k].room < B3_FIRST_ROOM || kB3Tiles[k].room > B3_LAST_ROOM) return;
        s_b3NewTileOff[k] = bytes;
        bytes += list_of_tilesizes[kB3Tiles[k].n];
        for (e = 0; e < kB3Tiles[k].n; e++) if (kB3Tiles[k].link[e] >= 0) wantInternal++;
    }
    need = s_b3FirstOff + bytes + 16;
    if ((bytes + 0x80) / 8 > 0xffff) { printf("bunker3: stan too large for 16-bit links; stock level kept\n"); return; }
    if (need > s_b3StanCap) {
        u8 *b = portAllocHigh(need + 4096);
        if (!b) return;
        s_b3Stan = b; s_b3StanCap = need + 4096;
    }
    memset(s_b3Stan, 0, need);
    nf = s_b3Stan + s_b3FirstOff; dw = (u32 *)s_b3Stan;
    dw[0] = sw[0]; dw[1] = (u32)(uintptr_t)nf;
    for (i = 0; i < regions; i++) dw[2 + i] = (u32)(uintptr_t)nf;   /* region slots: only rebased on N64; all point at our first tile */
    for (k = 0; k < B3_NTILES; k++) {
        const B3Tile *T = &kB3Tiles[k];
        StandTile *t = (StandTile *)(nf + s_b3NewTileOff[k]);
        u32 g = T->rgb & 15;
        t->id = B3_TILE_ID_BASE + k; t->room = T->room;
        t->mid.half = (s16)((g << 4) | (g << 8) | (g << 12) | (T->pad[0] & 15));   /* low nibble: stan special (1 = force crouch) */
        crouch += T->pad[0] == 1;
        t->tail.half = (s16)(T->n | (T->hdr[0] << 4) | (T->hdr[1] << 8) | (T->hdr[2] << 12));
        for (e = 0; e < T->n; e++) {
            t->points[e].x = T->p[e][0]; t->points[e].y = T->p[e][1]; t->points[e].z = T->p[e][2];
            t->points[e].link = 0;
        }
    }
    for (k = 0; k < B3_NTILES; k++) {   /* links (generator: exact reversed edges, reciprocal) */
        const B3Tile *T = &kB3Tiles[k];
        StandTile *t = (StandTile *)(nf + s_b3NewTileOff[k]);
        for (e = 0; e < T->n; e++) {
            s32 l = T->link[e], m, back = 0;
            if (l == -1) continue;
            if (l < 0 || l >= B3_NTILES) goto bad;
            for (m = 0; m < kB3Tiles[l].n; m++)
                if (kB3Tiles[l].link[m] == k &&
                    kB3Tiles[l].p[m][0] == T->p[(e + 1) % T->n][0] && kB3Tiles[l].p[m][2] == T->p[(e + 1) % T->n][2] &&
                    kB3Tiles[l].p[(m + 1) % kB3Tiles[l].n][0] == T->p[e][0] && kB3Tiles[l].p[(m + 1) % kB3Tiles[l].n][2] == T->p[e][2]) back++;
            if (back != 1) goto bad;
            t->points[e].link = (s_b3NewTileOff[l] + 0x80) / 8;
            internal++;
        }
    }
    if (internal != wantInternal) {
bad:
        printf("bunker3: stan link mismatch internal=%d/%d; stock level kept\n", internal, wantInternal);
        return;
    }
    s_b3Prepared = 1;
    printf("bunker3: prepared standalone stan (%d tiles in %d rooms, %d links, %d crouch tiles)\n", B3_NTILES, B3_NROOMS, internal, crouch);
}

void portBunker3LevelBegin(s32 levelid, void *stanfile) {
    s_b3Level = levelid == LEVELID_BUNKER2 && portBunker3Active();
    s_b3Prepared = s_b3Live = 0;
    if (s_b3Level) b3PrepareStan(stanfile);
}
s32 portBunker3MemaExtra(s32 stage) {
    return stage == LEVELID_BUNKER2 && portBunker3Active() ? 3 * 1024 * 1024 : 0;
}

static s32 b3Preflight(f32 s) {
    for (s32 i = 0; i < B3_NROOMS; i++) {
        coord3d pos = { .x = kB3Probe[i][0] * s, .y = kB3Probe[i][1] * s, .z = kB3Probe[i][2] * s };
        u8 rooms[2] = { kB3Rooms[i].room, 0xff };
        StandTile *t = stanFindTileBelowPos(&pos, rooms, NULL);
        if (!t || t->room != kB3Rooms[i].room) {
            printf("bunker3: floor preflight FAILED room %d (%s) at (%d,%d,%d)\n", kB3Rooms[i].room, kB3Rooms[i].name,
                   kB3Probe[i][0], kB3Probe[i][1], kB3Probe[i][2]);
            return 0;
        }
    }
    return 1;
}
static void b3RestoreStan(struct StanPrefixRecord *stockStan, f32 savedScale) {
    s32 saved = g_portStanFromRom;
    g_portStanFromRom = 1;
    stanDetermineEOF(stockStan, 0, (u8 *)stockStan);
    stanLoadFile(stockStan); setLevelScale(savedScale);
    g_portStanFromRom = saved;
}
void portBunker3BgReady(void) {
    s32 n, k, saved;
    f32 savedScale = level_scale;
    struct StanPrefixRecord *stockStan;
    if (!s_b3Level || !portBunker3Active()) return;
    if (!s_b3Prepared || g_MaxNumRooms != B3_STOCK_MAXROOMS || !g_BgPortals || !ptr_bgdata_room_fileposition_list) {
        printf("bunker3: BG preflight rejected: prepared=%d maxrooms=%d (want %d) bg=%p rooms=%p; stock level kept\n",
               s_b3Prepared, g_MaxNumRooms, B3_STOCK_MAXROOMS, (void *)g_BgPortals, (void *)ptr_bgdata_room_fileposition_list);
        return;
    }
    for (n = 0; n < PORTMAX && g_BgPortals[n].offset_portal; n++);
    if (n <= 0 || B3_NPORTALS + 1 >= PORTMAX || !ptr_bgdata_room_fileposition_list[B3_ENDSLOT].pPriMappingBin ||
        ptr_bgdata_room_fileposition_list[B3_ENDSLOT + 1].pPriMappingBin || ptr_bgdata_room_fileposition_list[B3_ENDSLOT + 1].pPointTableBin) {
        printf("bunker3: BG baseline rejected: portals=%d (+%d, max %d) slot70=%p; stock level kept\n",
               n, B3_NPORTALS, PORTMAX, (void *)ptr_bgdata_room_fileposition_list[B3_ENDSLOT + 1].pPriMappingBin);
        return;
    }
    for (k = 0; k < B3_NPORTALS; k++) {
        const B3Portal *P = &kB3Portals[k];
        if (P->stock || P->r1 < B3_FIRST_ROOM || P->r1 > B3_LAST_ROOM || P->r2 < B3_FIRST_ROOM || P->r2 > B3_LAST_ROOM) {
            printf("bunker3: portal table inconsistent (%d: %d-%d); stock level kept\n", k, P->r1, P->r2); return;
        }
    }
    if (!(savedScale * get_room_data_float2() > 0.99999f && savedScale * get_room_data_float2() < 1.00001f)) {
        printf("bunker3: scale preflight rejected stan=%.9g pad=%.9g; stock kept\n", savedScale, get_room_data_float2());
        return;
    }
    stockStan = stan_prefix;
    saved = g_portStanFromRom; g_portStanFromRom = 1;
    stanDetermineEOF((struct StanPrefixRecord *)s_b3Stan, 0, s_b3Stan);
    stanLoadFile((struct StanPrefixRecord *)s_b3Stan);
    setLevelScale(savedScale);   /* stanLoadFile resets the collision scale (control_v5 lesson) */
    g_portStanFromRom = saved;
    if (!b3Preflight(get_room_data_float2())) {
        b3RestoreStan(stockStan, savedScale);
        printf("bunker3: candidate floor preflight rejected; stock BG/stan kept\n");
        return;
    }
    /* room table: slot 0 = stock null record, ours 1..N, the stock end record behind, zero terminator */
    memset(s_b3Rooms, 0, sizeof s_b3Rooms);
    s_b3Rooms[0] = ptr_bgdata_room_fileposition_list[0];
    s_b3Rooms[B3_LAST_ROOM + 1] = ptr_bgdata_room_fileposition_list[B3_ENDSLOT];
    for (k = 1; k <= B3_LAST_ROOM + 1 && k < 139; k++) memset(&g_BgRoomInfo[k], 0, sizeof(s_room_info));
    for (k = 0; k < B3_NROOMS; k++) {
        bg_room_data *r = &s_b3Rooms[kB3Rooms[k].room];
        *r = ptr_bgdata_room_fileposition_list[1];   /* non-NULL stream words; never read: RoomData serves the streams */
        r->pos.x = kB3Rooms[k].org[0]; r->pos.y = kB3Rooms[k].org[1]; r->pos.z = kB3Rooms[k].org[2];
        g_BgRoomInfo[kB3Rooms[k].room].csize_point_index_binary = 1;
        g_BgRoomInfo[kB3Rooms[k].room].csize_primary_DL_binary = 1;
        g_BgRoomInfo[kB3Rooms[k].room].cur_room_totalsize = -1;
    }
    /* portals: our list only */
    memset(s_b3Portals, 0, sizeof s_b3Portals);
    for (k = 0; k < B3_NPORTALS; k++) {
        s_b3Portal[k].n = 4;
        memcpy(s_b3Portal[k].p, kB3Portals[k].p, sizeof(s_b3Portal[k].p));
        s_b3Portals[k].offset_portal = (bg_portal_entry *)&s_b3Portal[k];
        s_b3Portals[k].connectedRoom1 = kB3Portals[k].r1;
        s_b3Portals[k].connectedRoom2 = kB3Portals[k].r2;
        s_b3Portals[k].controlbytes1 = s_b3Portals[k].controlbytes2 = 0;
    }
    ptr_bgdata_room_fileposition_list = s_b3Rooms;
    g_BgPortals = s_b3Portals;
    g_MaxNumRooms = B3_LAST_ROOM + 1;
    dword_CODE_bss_8007FF90 = NULL;   /* Bunker 2's global sight commands name stock rooms: off */
    { extern void portBunker3DoorsReset(void); portBunker3DoorsReset(); }   /* v28.3: doors start shut */
    s_b3Live = 1;
    printf("bunker3: standalone live: %d rooms (%d..%d), %d portals (stock %d dropped), maxrooms=%d, %d stan tiles, sight list off\n",
           B3_NROOMS, B3_FIRST_ROOM, B3_LAST_ROOM, B3_NPORTALS, n, g_MaxNumRooms, B3_NTILES);
}

s32 portBunker3RoomData(s32 room, s32 kind, u8 *dst, s32 len, s32 *size) {
    const B3Room *R;
    s32 bytes, i, f;
    if (!s_b3Live || room < B3_FIRST_ROOM || room > B3_LAST_ROOM || kind > 1) return 0;
    R = &kB3Rooms[room - B3_FIRST_ROOM];
    if (R->room != room) { if (size) *size = -1; return 1; }
    bytes = kind == 0 ? (s32)R->vtxBytes : (s32)R->dlBytes;
    if (len < bytes) { if (size) *size = -1; return 1; }
    memcpy(dst, kind == 0 ? R->vtx : R->dl, bytes);
    if (kind == 0) for (i = 0; i < bytes; i += 16) for (f = 0; f < 12; f += 2) {
        u8 t = dst[i + f]; dst[i + f] = dst[i + f + 1]; dst[i + f + 1] = t;
    }
    if (size) *size = bytes;
    return 1;
}

/* v28 (port_b3v28_game.c): the served room data - original vertex bytes (positions big-endian as
 * in kB3Vtx, colours at 12..14), the vertex count before the fan rotor vertices, the room origin */
const u8 *portBunker3RoomOrigVtx(s32 room, s32 *nvtx, s32 *nStatic) {
    const B3Room *R;
    if (!s_b3Live || room < B3_FIRST_ROOM || room > B3_LAST_ROOM) return NULL;
    R = &kB3Rooms[room - B3_FIRST_ROOM];
    if (R->room != room) return NULL;
    *nvtx = (s32)R->vtxBytes / 16; *nStatic = *nvtx;
    for (s32 r = 0; r < B3_NROTORS; r++) if (kB3Rotors[r].room == room && kB3Rotors[r].v0 < *nStatic) *nStatic = kB3Rotors[r].v0;
    return R->vtx;
}
s32 portBunker3RoomOrg(s32 room, f32 out[3]) {
    if (room < B3_FIRST_ROOM || room > B3_LAST_ROOM || kB3Rooms[room - B3_FIRST_ROOM].room != room) return 0;
    for (s32 k = 0; k < 3; k++) out[k] = kB3Rooms[room - B3_FIRST_ROOM].org[k];
    return 1;
}
/* standalone: no stock room is ever loaded, nothing to patch (hooks kept for the caller's ABI) */
s32 portBunker3RoomVtx(s32 roomnum, u8 *dst, s32 len, s32 result) { (void)roomnum; (void)dst; (void)len; return result; }
s32 portBunker3RoomGdl(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded) { (void)roomnum; (void)dst; (void)allocsize; return expanded; }
s32 portBunker3RoomSecGdl(s32 roomnum, u8 *dst, s32 expanded) { (void)roomnum; (void)dst; return expanded; }
/* ------------------------------------------------------------- fans + hum */
static struct { f32 ang; u8 *buf; s32 bad; s32 bounds; f32 wrote; } s_b3Rot[B3_NROTORS];   /* v28.3 wrote: angle in the buffer (doors) */
static s16 s_b3RotShadow[B3_NROTORVTX][3];
static ALSoundState *s_b3Hum;
static s32 s_b3HumTick, s_b3HumSrc = -1;

static void b3RotorPose(s32 r, f32 a, s32 i, s16 o[3]) {
    const B3Rotor *R = &kB3Rotors[r];
    const s16 *v = kB3RotorRest[R->rest0 + i];
    f32 c = cosf(a), s = sinf(a), x = v[0] - R->c[0], y = v[1] - R->c[1], z = v[2] - R->c[2], u, w;
    if (R->axis == 0) { u = y * c - z * s; w = y * s + z * c; y = u; z = w; }
    else if (R->axis == 1) { u = x * c - z * s; w = x * s + z * c; x = u; z = w; }
    else { u = x * c - y * s; w = x * s + y * c; x = u; y = w; }
    o[0] = (s16)roundf(x + R->c[0]); o[1] = (s16)roundf(y + R->c[1]); o[2] = (s16)roundf(z + R->c[2]);
}
/* the rotor's G_VTX batches get the bounds of the whole swept disc */
static void b3RotorBounds(s32 r) {
    const B3Rotor *R = &kB3Rotors[r];
    s_room_info *ri = &g_BgRoomInfo[R->room];
    Gfx *gdl = (Gfx *)ri->ptr_expanded_mapping_info;
    RoomVtxBatchBounds *b = ri->vtx_batch_bounds;
    const bg_room_data *rd = &ptr_bgdata_room_fileposition_list[R->room];
    f32 rad = 0;
    s32 i, k;
    if (!gdl || !b || s_b3Rot[r].bounds) return;
    for (i = 0; i < R->nv; i++) {
        const s16 *v = kB3RotorRest[R->rest0 + i];
        f32 dx = v[0] - R->c[0], dy = v[1] - R->c[1], dz = v[2] - R->c[2], d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d > rad) rad = d;
    }
    for (i = 0; i < ri->num_vtx_batch_bounds; i++) {
        Gfx *c = &gdl[b[i].gdlindex];
        u32 f, cnt;
        if ((s8)(c->words.w0 >> 24) != G_VTX) return;
        f = (c->words.w1 & 0x00ffffffu) / 16; cnt = ((((c->words.w0 >> 16) & 0xFF) >> 4) & 0xf) + 1;
        if (f + cnt <= R->v0 || f >= (u32)(R->v0 + R->nv)) continue;
        for (k = 0; k < 3; k++) {
            s32 lo = (s32)floorf(R->c[k] - rad) - 1, hi = (s32)ceilf(R->c[k] + rad) + 1, o = (s32)(&rd->pos.x)[k];
            if (b[i].min[k] > lo + o) b[i].min[k] = lo + o;
            if (b[i].max[k] < hi + o) b[i].max[k] = hi + o;
        }
    }
    s_b3Rot[r].bounds = 1;
}
/* v28.5: widen the G_VTX batch bounds over vertices v0..v0+nv-1 of a loaded room to a sphere (room-local BG, as kB3Vtx)
 * - the thermos prop of SMOKE_LEAN 76 (port_b3v28_game.c). 1 = done, 0 = room / display list not there (try later) */
s32 portBunker3VtxBounds(s32 room, s32 v0, s32 nv, const f32 c[3], f32 rad) {
    s_room_info *ri;
    Gfx *gdl; RoomVtxBatchBounds *b; const bg_room_data *rd;
    s32 i, k;
    if (room < B3_FIRST_ROOM || room > B3_LAST_ROOM) return 0;
    ri = &g_BgRoomInfo[room]; gdl = (Gfx *)ri->ptr_expanded_mapping_info; b = ri->vtx_batch_bounds; rd = &ptr_bgdata_room_fileposition_list[room];
    if (!gdl || !b) return 0;
    for (i = 0; i < ri->num_vtx_batch_bounds; i++) {
        Gfx *g = &gdl[b[i].gdlindex];
        u32 f, cnt;
        if ((s8)(g->words.w0 >> 24) != G_VTX) return 0;
        f = (g->words.w1 & 0x00ffffffu) / 16; cnt = ((((g->words.w0 >> 16) & 0xFF) >> 4) & 0xf) + 1;
        if (f + cnt <= (u32)v0 || f >= (u32)(v0 + nv)) continue;
        for (k = 0; k < 3; k++) {
            s32 lo = (s32)floorf(c[k] - rad) - 1, hi = (s32)ceilf(c[k] + rad) + 1, o = (s32)(&rd->pos.x)[k];
            if (b[i].min[k] > lo + o) b[i].min[k] = lo + o;
            if (b[i].max[k] < hi + o) b[i].max[k] = hi + o;
        }
    }
    return 1;
}
static void b3Rotors(f32 dt) {
    static s32 on = -1;
    if (on < 0) { const char *e = getenv("GE_BUNKER3_FANS"); on = !(e && e[0] == '0'); }
    for (s32 r = 0; r < B3_NROTORS; r++) {
        const B3Rotor *R = &kB3Rotors[r];
        s_room_info *ri = &g_BgRoomInfo[R->room];
        u8 *vb = (u8 *)ri->vertices;
        s32 i, reload, nvAll;
        if (s_b3Rot[r].bad || (!on && !R->pad)) continue;   /* GE_BUNKER3_FANS=0: fans stand still (no vertex writes); v28.3 doors still turn */
        if (!R->pad) s_b3Rot[r].ang = fmodf(s_b3Rot[r].ang + R->dps * B3_PI / 180.0f * dt, 2.0f * B3_PI);   /* doors: portBunker3DoorSet */
        if (!vb || !ri->model_bin_loaded) { s_b3Rot[r].buf = NULL; continue; }
        nvAll = (s32)ri->usize_point_index_binary / 16;
        if (R->v0 + R->nv > nvAll) { s_b3Rot[r].bad = 1; printf("bunker3: rotor %d outside room %d vertices; fan stopped\n", r, R->room); continue; }
        reload = vb != s_b3Rot[r].buf;
        if (reload) { s_b3Rot[r].bounds = 0; s_b3Rot[r].wrote = 0.0f; }   /* a fresh load holds the rest pose (angle 0) */
        if (R->pad && s_b3Rot[r].ang == s_b3Rot[r].wrote && !reload) continue;   /* v28.3 door: unchanged, no writes / no cache drop */
        for (i = 0; i < R->nv; i++) {   /* fail closed: our vertices only */
            const s16 *h = (const s16 *)(vb + (R->v0 + i) * 16);
            const s16 *want = reload ? kB3RotorRest[R->rest0 + i] : s_b3RotShadow[R->rest0 + i];
            if (h[0] != want[0] || h[1] != want[1] || h[2] != want[2]) {
                s_b3Rot[r].bad = 1; printf("bunker3: room %d rotor vertex %d changed by someone else; fan stopped\n", R->room, R->v0 + i); break;
            }
        }
        if (s_b3Rot[r].bad) continue;
        for (i = 0; i < R->nv; i++) {
            s16 *h = (s16 *)(vb + (R->v0 + i) * 16);
            b3RotorPose(r, s_b3Rot[r].ang, i, h);
            memcpy(s_b3RotShadow[R->rest0 + i], h, 6);
        }
        s_b3Rot[r].buf = vb; s_b3Rot[r].wrote = s_b3Rot[r].ang;
        b3RotorBounds(r);
        portRoomCacheRoomFreed(R->room);
    }
}
/* v28.3: a hinged door rotor (emit.py B3_ROTOR_DOOR_*, pad 1, dps 0): its angle (rad, about +y through the hinge;
 * + = the free edge toward -x, i.e. outward for the W1 locker). The tick writes the vertices when it changed. */
void portBunker3DoorSet(s32 r, f32 rad) {
    if (r < 0 || r >= B3_NROTORS || !kB3Rotors[r].pad) return;
    s_b3Rot[r].ang = rad;
}
void portBunker3DoorsReset(void) { for (s32 r = 0; r < B3_NROTORS; r++) if (kB3Rotors[r].pad) { s_b3Rot[r].ang = 0.0f; s_b3Rot[r].buf = NULL; } }
/* the W1 locker door (geom.py LOCKER_BAYS, Animation Bot 61/62), -1 if the generated level has none */
s32 portBunker3LockerDoorRotor(void) {
#ifdef B3_ROTOR_DOOR_W1_807
    return B3_ROTOR_DOOR_W1_807;
#else
    return -1;
#endif
}
/* the vertex range of a door rotor in a room (colours: port_b3v28_game.c lightRoom), 0 = none */
s32 portBunker3RoomDoorVtx(s32 room, s32 *v0, s32 *nv) {
    for (s32 r = 0; r < B3_NROTORS; r++) if (kB3Rotors[r].pad && kB3Rotors[r].room == room) { *v0 = kB3Rotors[r].v0; *nv = kB3Rotors[r].nv; return 1; }
    return 0;
}
f32 portBunker3DoorGet(s32 r) { return r >= 0 && r < B3_NROTORS && kB3Rotors[r].pad ? s_b3Rot[r].ang : 0.0f; }
static void b3HumStop(void) {
    if (s_b3Hum && sndGetPlayingState(s_b3Hum)) sndDeactivate(s_b3Hum);
    s_b3Hum = NULL; s_b3HumSrc = -1;
}
static void b3Hum(void) {
    PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    f32 s = get_room_data_float2(), best = 1e30f;
    s32 i, src = -1;
    coord3d pos;
    if (!bp || lvlGetControlsLockedFlag()) { b3HumStop(); return; }
    for (i = 0; i < B3_NSOUNDS; i++) {
        f32 dx = kB3Sounds[i].p[0] * s - bp->pos.x, dy = kB3Sounds[i].p[1] * s - bp->pos.y, dz = kB3Sounds[i].p[2] * s - bp->pos.z;
        f32 d = dx * dx + dy * dy + dz * dz;
        if (d < best) { best = d; src = i; }
    }
    if (src < 0 || best > 1100.0f * 1100.0f) { b3HumStop(); return; }
    pos.x = kB3Sounds[src].p[0] * s; pos.y = kB3Sounds[src].p[1] * s; pos.z = kB3Sounds[src].p[2] * s;
    if (!s_b3Hum || !sndGetPlayingState(s_b3Hum)) {
        s_b3Hum = NULL;
        sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, ENGINE_ROOM_SFX, (ALSoundState *)&s_b3Hum);
        s_b3HumTick = 0;
    }
    s_b3HumSrc = src;
    if (s_b3Hum && (s_b3HumTick++ % 6) == 0) {
        f32 gain = kB3Sounds[src].kind == 2 ? 0.55f : kB3Sounds[src].kind == 1 ? 0.45f : 0.30f;
        sndCreatePostEvent(s_b3Hum, AL_SNDP_VOL_EVT, (s32)(sub_GAME_7F053894(&pos, 400.0f, 1100.0f) * gain));
        portSndApplyPan(s_b3Hum, &pos);
    }
}
void portBunker3Tick(void) {
    if (!s_b3Live) { if (s_b3Hum) b3HumStop(); return; }
    b3Rotors(g_GlobalTimerDelta / 60.0f);
    b3Hum();
}

/* ======================================================================== setup hook
 * prop.c proplvreset2, right after portControlSetup(): STANDALONE - the stock prop records,
 * waypoints and groups are dropped (stock pads / bound pads stay as unused padding so the intro
 * stream's pad numbers keep their meaning; its SPAWN records are pointed at S3_start). Ours:
 *  - a stock PROP_SEV_DOOR4_WIND double door (the live prop 46/47 pair copied: stock behaviour,
 *    no key) in every new door frame, every difficulty;
 *  - one waypoint pad on each side of every door / open passage plus a path network per room,
 *    linked into the stock graph at the 3 stock entrances (none in the vent shafts);
 *  - single player only: stock CCTV cameras (live template copied), PROP_ALARM2 wall alarms and
 *    PROP_HATCHSEVX vent gratings.
 * Counts are read live; any mismatch (template missing, stock link pad moved, capacity) keeps
 * the stock setup untouched. */
#define B3_DIFF_NOLOAD 0xF0u  /* flags2 bits 4..7 = don't load on Agent / Secret Agent / 00 Agent / 007 */
#define B3_CAM_SWEEP  0x1555   /* +-30 deg: the stealth analysis (stealth.py SWEEP) assumes exactly this */
#define B3S_MAXPADS   1024
#define B3S_MAXBPADS  1024
#define B3S_MAXWP     768
#define B3S_MAXGRP    160
#define B3S_MAXNB     4096
#define B3S_MAXDEFS   0x10000
static PadRecord s_b3Pads[B3S_MAXPADS + 1];
static BoundPadRecord s_b3BPads[B3S_MAXBPADS + 1];
static waypoint s_b3Wp[B3S_MAXWP + 1];
static waygroup s_b3Grp[B3S_MAXGRP + 1];
static s32 s_b3Nb[B3S_MAXNB];
static u32 s_b3Defs[B3S_MAXDEFS];
static s32 s_b3SetupLive;
static PropDefHeaderRecord *s_b3StockDefs;   /* v28: stock propdef list before the standalone swap */
static s32 s_b3FirstDef, s_b3EndDef;   /* word range of our appended records */
static s32 s_b3Np, s_b3Nw, s_b3CamB, s_b3Sp, s_b3HidB, s_b3GrB, s_b3Bolt0, s_b3GrDef0;   /* live counts the names resolve against */
static char s_b3PadName[] = "b3";      /* already bound; a name no stan tile matches */
s32 portBunker3SetupLive(void) { return s_b3SetupLive; }

static s32 b3SetupFail(const char *why) { printf("bunker3: setup %s; setup unchanged\n", why); return 0; }
static PropDefHeaderRecord *b3NextDef(PropDefHeaderRecord *h) { return (PropDefHeaderRecord *)((u32 *)h + sizepropdef(h)); }
/* The floor tile below a pad, in room ra (or rb). Door leaves and gratings sit in the frame plane,
 * which is a shared tile edge the finder does not include: then the tile 3 BG to either side. */
static StandTile *b3Bind(const coord3d *p, s32 ra, s32 rb) {
    static const s8 off[5][2] = { { 0, 0 }, { 3, 0 }, { -3, 0 }, { 0, 3 }, { 0, -3 } };
    u8 rooms[3] = { (u8)ra, (u8)(rb > 0 ? rb : 0xff), 0xff };
    f32 s = get_room_data_float2();
    for (s32 k = 0; k < 5; k++) {
        coord3d q = *p;
        q.x += off[k][0] * s; q.z += off[k][1] * s;
        StandTile *t = stanFindTileBelowPos(&q, rooms, NULL);
        if (t && (t->room == ra || t->room == rb)) return t;
    }
    return NULL;
}
/* Ceiling gratings and their bolts lie over a hole in the duct stan (the opening), and the room below may
 * have furniture right under it (W1: the table, no stan there): the nearest floor within `reach` BG,
 * searched in rings of 8 BG (8 directions), duct rim or the room's floor beside the furniture. */
static StandTile *b3BindNear(const coord3d *p, s32 ra, s32 rb, f32 reach) {
    f32 s = get_room_data_float2();
    StandTile *t = b3Bind(p, ra, rb);
    for (f32 r = 8.0f; !t && r <= reach; r += 8.0f)
        for (s32 k = 0; k < 8 && !t; k++) {
            static const s8 dir[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };
            coord3d q = *p; q.x += dir[k][0] * r * s; q.z += dir[k][1] * r * s;
            t = b3Bind(&q, ra, rb);
        }
    return t;
}
static void b3Pad(PadRecord *d, const f32 *bg, f32 s, f32 ux, f32 uy, f32 uz, f32 lx, f32 ly, f32 lz) {
    memset(d, 0, sizeof *d);
    d->pos.x = bg[0] * s; d->pos.y = bg[1] * s; d->pos.z = bg[2] * s;
    d->up.x = ux; d->up.y = uy; d->up.z = uz; d->look.x = lx; d->look.y = ly; d->look.z = lz;
    d->plink = s_b3PadName;
}
/* probe: BG distance along `up` (horizontal) where the floor is looked up; wall-mounted props
 * (alarms, cameras) sit on the wall line, their floor is found a little into the room. */
static s32 b3BPad(BoundPadRecord *d, const f32 *bg, f32 s, const f32 *up, const f32 *box, f32 boxScale, s32 ra, s32 rb, f32 probe) {
    b3Pad((PadRecord *)d, bg, s, up[0], up[1], up[2], 0.0f, 1.0f, 0.0f);
    for (s32 j = 0; j < 6; j++) (&d->bbox.xmin)[j] = box[j] * boxScale;
    coord3d q = d->pos;
    q.x += up[0] * probe * s; q.z += up[2] * probe * s;
    d->stan = b3Bind(&q, ra, rb);
    return d->stan != NULL;
}
static s32 b3NewRecord(s32 *o, s32 type, s32 obj, s32 pad, u32 flags) {   /* zeroed object record of `type` at s_b3Defs[*o] */
    PropDefHeaderRecord hdr = { 0 };
    s32 w;
    hdr.type = type; w = sizepropdef(&hdr);
    if (w < 4 || *o + w + 1 >= B3S_MAXDEFS) return -1;
    memset(&s_b3Defs[*o], 0, w * 4);
    ObjectRecord *ob = (ObjectRecord *)&s_b3Defs[*o];
    ob->type = type;
    if (type != PROPDEF_LOCK_DOOR) {
        ob->extrascale = 256; ob->obj = obj; ob->pad = (s16)pad; ob->flags = flags;
        if (w > 29) s_b3Defs[*o + 29] = 1000u << 16;   /* word 29 = _mkword(1000, 0) as every stock object record */
    }
    s32 at = *o; *o += w; return at;
}
static s32 b3SetupBuild(void) {
    stagesetup *S = &g_CurrentSetup;
    f32 s = get_room_data_float2();
    s32 np = 0, nb = 0, nw = 0, ng = 0, nd = 0, nnb = 0, i, j, nrec = 0;
    PropDefHeaderRecord *h, *tplA = NULL, *tplCam = NULL;
    if (getPlayerCount() != 1) return b3SetupFail("single player only");
    if (!S->pads || !S->boundpads || !S->pathwaypoints || !S->waypointgroups || !S->propDefs || !S->intro) return b3SetupFail("tables missing");
    if (!(s > 0.0f)) return b3SetupFail("scale");
    while (S->pads[np].plink) if (++np > B3S_MAXPADS) return b3SetupFail("pad count");
    while (S->boundpads[nb].plink) if (++nb > B3S_MAXBPADS) return b3SetupFail("bound pad count");
    while (S->pathwaypoints[nw].padID >= 0) if (++nw > B3S_MAXWP) return b3SetupFail("waypoint count");
    while (S->waypointgroups[ng].neighbours) if (++ng > B3S_MAXGRP) return b3SetupFail("group count");
    for (h = S->propDefs; h->type != PROPDEF_END; h = b3NextDef(h)) if ((nd += sizepropdef(h)) > B3S_MAXDEFS / 2) return b3SetupFail("propdef size");
    const s32 xp0 = np + B3_NWPADS + B3_NCAMS, sit0 = xp0 + B3_NXPADS, bolt0 = sit0 + B3_NSITPADS;
    if (bolt0 + B3_NBOLTS > B3S_MAXPADS || nb + B3_NLEAVES + B3_NHIDDEN + B3_NCAMS + B3_NALARMS + B3_NGRATES > B3S_MAXBPADS ||
        B3_NWPADS > B3S_MAXWP || B3_NGROUPS > B3S_MAXGRP) return b3SetupFail("capacity");
    /* templates, found by content: the stock double door pair (+1/-1, leaf bbox as Bunker 2) and a stock camera.
     * They are copied; the stock records themselves are NOT carried over (pure Bunker 3 setup). */
    for (h = S->propDefs; h->type != PROPDEF_END; h = b3NextDef(h)) {
        DoorRecord *d = (DoorRecord *)h, *e;
        if (!tplCam && h->type == PROPDEF_CCTV && ((ObjectRecord *)h)->pad >= 10000 && ((ObjectRecord *)h)->pad - 10000 < nb) {
            CCTVRecord *c = (CCTVRecord *)h;   /* the common Bunker 2 camera: sweep +-30 deg (raw 0x1555), unconverted */
            if (c->convert_to_f32 == 0 && *(s32 *)&c->unkCC == B3_CAM_SWEEP && *(s32 *)&c->unkD0 == -B3_CAM_SWEEP) tplCam = h;
        }
        if (tplA || h->type != PROPDEF_DOOR || d->obj != B3_TPL_OBJ || d->linkedDoorOffset != 1 || d->keyflags || d->pad >= nb) continue;
        e = (DoorRecord *)b3NextDef(h);
        if (e->type != PROPDEF_DOOR || e->obj != B3_TPL_OBJ || e->linkedDoorOffset != -1 || e->pad >= nb) continue;
        BoundPadRecord *bp = &S->boundpads[d->pad];
        s32 ok = 1;
        for (j = 0; j < 6; j++) ok &= fabsf((&bp->bbox.xmin)[j] - kB3LeafBox[j] * s) < 0.5f;
        if (ok) tplA = h;
    }
    if (!tplA) return b3SetupFail("no stock double door template");
    if (!tplCam) return b3SetupFail("no stock camera template");
    /* ---- pads: the stock pads stay as unused padding (stock indices keep their meaning for the intro
     * stream), then our waypoint pads, camera look pads, named pads, seat/bunk pads, bolt pads */
    memcpy(s_b3Pads, S->pads, np * sizeof(PadRecord));
    for (i = 0; i < B3_NWPADS; i++) {
        const B3WPad *w = &kB3WPads[i]; PadRecord *d = &s_b3Pads[np + i];
        f32 b[3] = { w->p[0], w->p[1] + 7.0f, w->p[2] };   /* stock waypoint pads sit ~7 BG above the floor */
        b3Pad(d, b, s, 0.0f, 1.0f, 0.0f, w->look[0], w->look[1], w->look[2]);
        if (!(d->stan = b3Bind(&d->pos, w->room, -1))) return b3SetupFail("waypoint pad off the floor");
    }
    for (i = 0; i < B3_NCAMS; i++) {
        PadRecord *d = &s_b3Pads[np + B3_NWPADS + i];
        f32 b[3] = { kB3Cams[i].look[0], kB3Cams[i].look[1] + 7.0f, kB3Cams[i].look[2] };
        b3Pad(d, b, s, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f);
        if (!(d->stan = b3Bind(&d->pos, kB3Cams[i].room, -1))) return b3SetupFail("camera look pad off the floor");
    }
    for (i = 0; i < B3_NXPADS; i++) {   /* named plain pads (start, posts, idle anchors, cover, O7 ...) for the NPC bot */
        PadRecord *d = &s_b3Pads[xp0 + i];
        f32 b[3] = { kB3XPads[i].p[0], kB3XPads[i].p[1] + 7.0f, kB3XPads[i].p[2] };
        b3Pad(d, b, s, 0.0f, 1.0f, 0.0f, kB3XPads[i].look[0], kB3XPads[i].look[1], kB3XPads[i].look[2]);
        d->stan = b3Bind(&d->pos, kB3XPads[i].room, -1);
        if (!d->stan && kB3XPads[i].role != 3) return b3SetupFail("named pad off the floor");   /* role 3: camera / anchor point in the air */
    }
    for (i = 0; i < B3_NSITPADS; i++) {   /* seats and bunks: pad on the surface, stan tile of the floor in front / beside */
        const B3SitPad *t = &kB3SitPads[i]; PadRecord *d = &s_b3Pads[sit0 + i];
        b3Pad(d, t->p, s, 0.0f, 1.0f, 0.0f, t->look[0], t->look[1], t->look[2]);
        coord3d q; q.x = t->bind[0] * s; q.y = (t->bind[1] + 7.0f) * s; q.z = t->bind[2] * s;
        if (!(d->stan = b3Bind(&q, t->room, -1))) return b3SetupFail("seat / bunk pad without floor in front");
    }
    for (i = 0; i < B3_NBOLTS; i++) {   /* bolt pads: on Bond's side of the grating, bound to that room's floor */
        const B3Bolt *t = &kB3Bolts[i]; const B3Grate *g = &kB3Grates[t->grate]; PadRecord *d = &s_b3Pads[bolt0 + i];
        /* v28.2: n runs from ra to rb; 69a3545 swapped ra/rb of L1_grate_obs (Bond in rb), so the side is taken from
         * bondRoom: nb points away from Bond for every wall grating (was -n, which only held while bondRoom == ra) */
        f32 nbs = g->bondRoom == g->ra ? 1.0f : -1.0f;
        if (g->kind) b3Pad(d, t->p, s, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f);                 /* ceiling grating: bolt lies flat */
        else b3Pad(d, t->p, s, 0.0f, 1.0f, 0.0f, -nbs * g->n[0], 0.0f, -nbs * g->n[2]);    /* wall grating: faces Bond */
        /* ceiling grating: the shaft stan has a hole over the opening, so (as the grating door itself) the floor of the room below binds */
        if (!(d->stan = g->kind ? b3BindNear(&d->pos, t->room, g->ra, 80.0f) : b3Bind(&d->pos, t->room, g->ra == t->room ? g->rb : g->ra))) {
            printf("bunker3: bolt %d (grating %d) at (%.0f,%.0f,%.0f)\n", i, t->grate, t->p[0], t->p[1], t->p[2]); return b3SetupFail("bolt pad off the floor"); }
    }
    memset(&s_b3Pads[bolt0 + B3_NBOLTS], 0, sizeof(PadRecord));
    /* ---- bound pads: stock (unused padding), door leaves, hidden walls, camera mounts, alarms, gratings */
    s32 b = nb;
    memcpy(s_b3BPads, S->boundpads, nb * sizeof(BoundPadRecord));
    for (i = 0; i < B3_NDOORS; i++) for (j = 0; j < kB3Doors[i].nleaf; j++) {   /* 2 = stock pair, 1 = single leaf, 0 = doorway */
        f32 up[3] = { kB3Doors[i].up[j][0], kB3Doors[i].up[j][1], kB3Doors[i].up[j][2] };
        if (!b3BPad(&s_b3BPads[b++], kB3Doors[i].leaf[j], s, up, kB3LeafBox, s, kB3Doors[i].ra, kB3Doors[i].rb, 0.0f)) return b3SetupFail("door leaf off the floor");
    }
    s32 hidB = b;
    for (i = 0; i < B3_NHIDDEN; i++) {   /* hidden walls: one leaf over the whole opening */
        f32 up[3] = { kB3Hidden[i].up[0], kB3Hidden[i].up[1], kB3Hidden[i].up[2] };
        if (!b3BPad(&s_b3BPads[b++], kB3Hidden[i].p, s, up, kB3Hidden[i].box, s, kB3Hidden[i].ra, kB3Hidden[i].rb, 0.0f)) return b3SetupFail("hidden wall off the floor");
    }
    s32 camB = b;
    {
        BoundPadRecord *tb = &S->boundpads[((ObjectRecord *)tplCam)->pad - 10000];
        f32 cbox[6] = { tb->bbox.xmin, tb->bbox.xmax, tb->bbox.ymin, tb->bbox.ymax, tb->bbox.zmin, tb->bbox.zmax };   /* already world */
        for (i = 0; i < B3_NCAMS; i++) if (!b3BPad(&s_b3BPads[b++], kB3Cams[i].mount, s, kB3Cams[i].up, cbox, 1.0f, kB3Cams[i].room, -1, 0.0f)) return b3SetupFail("camera mount off the floor");
    }
    for (i = 0; i < B3_NALARMS; i++) {
        f32 up[3] = { kB3Alarms[i].up[0], kB3Alarms[i].up[1], kB3Alarms[i].up[2] };
        if (!b3BPad(&s_b3BPads[b++], kB3Alarms[i].p, s, up, kB3AlarmBox, s, kB3Alarms[i].room, -1, kB3Alarms[i].probe)) return b3SetupFail("alarm off the floor");
    }
    s32 grB = b;
    for (i = 0; i < B3_NGRATES; i++) {   /* grating door leaf: wall = up along the wall, look +Y; ceiling = up +X, look +Z (thin along Y) */
        const B3Grate *g = &kB3Grates[i];
        BoundPadRecord *d = &s_b3BPads[b++];
        f32 box[6] = { -2.0f, 2.0f, -g->w / 2, g->w / 2, -g->h / 2, g->h / 2 };
        if (g->kind) b3Pad((PadRecord *)d, g->p, s, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
        else { f32 nbs = g->bondRoom == g->ra ? 1.0f : -1.0f;   /* v28.2: same orientation as before 69a3545 swapped ra/rb of L1_grate_obs */
               b3Pad((PadRecord *)d, g->p, s, -nbs * g->n[2], 0.0f, nbs * g->n[0], 0.0f, 1.0f, 0.0f); }
        for (j = 0; j < 6; j++) (&d->bbox.xmin)[j] = box[j] * s;
        coord3d q = d->pos;   /* floor: Bond's side (the duct floor for ceiling gratings) */
        if (g->kind) q.y += 4.0f * s;
        else { f32 sg = g->bondRoom == g->ra ? -1.0f : 1.0f; q.x += g->n[0] * sg * 8.0f * s; q.z += g->n[2] * sg * 8.0f * s; }
        if (!(d->stan = g->kind ? b3BindNear(&q, g->bondRoom, g->ra, 80.0f) : b3Bind(&q, g->bondRoom, g->ra == g->bondRoom ? g->rb : g->ra))) return b3SetupFail("grating off the floor");
    }
    memset(&s_b3BPads[b], 0, sizeof(BoundPadRecord));
    /* ---- waypoints / groups: ours only (the stock graph is dropped) */
    for (i = 0; i < B3_NWPADS; i++) {
        const B3WPad *w = &kB3WPads[i]; waypoint *d = &s_b3Wp[i];
        d->padID = np + i; d->groupNum = w->group; d->dist = 0; d->neighbours = &s_b3Nb[nnb];
        if (nnb + w->nnb + 1 >= B3S_MAXNB) return b3SetupFail("neighbour capacity");
        for (j = 0; j < w->nnb; j++) s_b3Nb[nnb++] = kB3WayNb[w->nb0 + j];
        s_b3Nb[nnb++] = -1;
    }
    s_b3Wp[B3_NWPADS].padID = -1; s_b3Wp[B3_NWPADS].neighbours = NULL;
    for (i = 0; i < B3_NGROUPS; i++) {
        const B3Group *G = &kB3Groups[i]; waygroup *d = &s_b3Grp[i];
        if (nnb + G->nn + G->nw + 2 >= B3S_MAXNB) return b3SetupFail("neighbour capacity");
        d->dist = 0; d->neighbours = &s_b3Nb[nnb];
        for (j = 0; j < G->nn; j++) s_b3Nb[nnb++] = kB3GroupN[G->n0 + j];
        s_b3Nb[nnb++] = -1;
        d->waypoints = &s_b3Nb[nnb];
        for (j = 0; j < G->nw; j++) s_b3Nb[nnb++] = kB3GroupW[G->w0 + j];
        s_b3Nb[nnb++] = -1;
    }
    memset(&s_b3Grp[B3_NGROUPS], 0, sizeof(waygroup));
    /* ---- propdefs: ONLY ours: doors (template pair copied), hidden walls, cameras, alarms,
     * gratings (Door + 4 bolts + 4 LockDoor, as Train), END */
    u32 *tA = (u32 *)tplA, *tB = (u32 *)b3NextDef(tplA);
    s32 wA = sizepropdef(tplA), wB = sizepropdef((PropDefHeaderRecord *)tB), o = 0;
    s_b3FirstDef = 0;
    for (i = 0, j = nb; i < B3_NDOORS; i++) {
        if (o + wA + wB + 1 >= B3S_MAXDEFS) return b3SetupFail("propdef capacity");
        if (kB3Doors[i].nleaf >= 1) {
            memcpy(&s_b3Defs[o], tA, wA * 4);
            DoorRecord *dr = (DoorRecord *)&s_b3Defs[o];
            dr->pad = (s16)j++;
            if (kB3Doors[i].nleaf == 1) dr->linkedDoorOffset = 0;   /* single leaf: the template leaf A record, unlinked */
            o += wA; nrec++;
        }
        if (kB3Doors[i].nleaf == 2) { memcpy(&s_b3Defs[o], tB, wB * 4); ((DoorRecord *)&s_b3Defs[o])->pad = (s16)j++; o += wB; nrec++; }
    }
    if (j != hidB) return b3SetupFail("door leaf count");
    for (i = 0; i < B3_NHIDDEN; i++) {   /* the stock sliding leaf A record with the Archives moving-wall model, unlinked */
        if (o + wA + 1 >= B3S_MAXDEFS) return b3SetupFail("propdef capacity");
        memcpy(&s_b3Defs[o], tA, wA * 4);
        DoorRecord *dr = (DoorRecord *)&s_b3Defs[o];
        dr->obj = B3_HIDDEN_OBJ; dr->linkedDoorOffset = 0; dr->pad = (s16)(hidB + i); o += wA; nrec++;
    }
    s32 wc = sizepropdef(tplCam);
    for (i = 0; i < B3_NCAMS; i++) {
        if (o + wc + 1 >= B3S_MAXDEFS) return b3SetupFail("propdef capacity");
        memcpy(&s_b3Defs[o], tplCam, wc * 4);
        CCTVRecord *c = (CCTVRecord *)&s_b3Defs[o];
        c->pad = (s16)(10000 + camB + i); c->lookpad = np + B3_NWPADS + i; o += wc; nrec++;
    }
    for (i = 0; i < B3_NALARMS; i++) {   /* alarm: as Bunker 1 */
        if (b3NewRecord(&o, PROPDEF_ALARM, PROP_ALARM2, 10000 + camB + B3_NCAMS + i, 0x00000002) < 0) return b3SetupFail("propdef capacity");
        nrec++;
    }
    s32 grDef0 = o;
    for (i = 0; i < B3_NGRATES; i++) {
        const B3Grate *g = &kB3Grates[i];
        s32 door = nrec, at;
        if (o + wA + 1 >= B3S_MAXDEFS) return b3SetupFail("propdef capacity");
        memcpy(&s_b3Defs[o], tA, wA * 4);   /* the stock door record (behaviour, sounds), grating model, unlinked, no key */
        DoorRecord *dr = (DoorRecord *)&s_b3Defs[o];
        dr->obj = B3_GRATE_OBJ; dr->linkedDoorOffset = 0; dr->keyflags = 0; dr->pad = (s16)(grB + i);
        o += wA; nrec++;
        for (j = 0; j < g->nbolt; j++) {   /* bolts: plain pads, destructible (no invincible flag) */
            if ((at = b3NewRecord(&o, PROPDEF_PROP, B3_BOLT_OBJ, bolt0 + g->bolt0 + j, 0)) < 0) return b3SetupFail("propdef capacity");
            nrec++;
        }
        for (j = 0; j < g->nbolt; j++) {   /* LockDoor: record-relative indices (prop.c PROPDEF_LOCK_DOOR) */
            if ((at = b3NewRecord(&o, PROPDEF_LOCK_DOOR, 0, 0, 0)) < 0) return b3SetupFail("propdef capacity");
            LockDoorRecord *L = (LockDoorRecord *)&s_b3Defs[at];
            L->Index1 = door - nrec; L->Index2 = (door + 1 + j) - nrec;
            nrec++;
        }
    }
    /* every Bunker 3 object record loads on ALL difficulties: clear the "don't load on Agent/Secret/00/007"
     * bits (prop.c: 1 << (difficulty + 4)) whatever the template carried (object records only) */
    for (s32 q = 0; q < o; q += sizepropdef((PropDefHeaderRecord *)&s_b3Defs[q])) {
        s32 t = ((PropDefHeaderRecord *)&s_b3Defs[q])->type;
        if (t == PROPDEF_DOOR || t == PROPDEF_PROP || t == PROPDEF_ALARM || t == PROPDEF_CCTV) ((ObjectRecord *)&s_b3Defs[q])->flags2 &= ~B3_DIFF_NOLOAD;
    }
    s_b3EndDef = o;
    memcpy(&s_b3Defs[o], h, 4 * sizepropdef(h));   /* the stock END record (h stopped on it) */
    /* ---- Bond spawns on S3_start (every SPAWN record of the intro stream; type packed << 24 on PC) */
    {
        u32 *in = (u32 *)S->intro; s32 w = 0, spawns = 0;
        for (s32 guard = 0; guard < 4096; guard++) {
            u32 t = in[w] >> 24, step;
            if (t == INTROTYPE_END) break;
            switch (t) {
            case INTROTYPE_SPAWN:   step = sizeof(struct SetupIntroSpawn) / 4; ((struct SetupIntroSpawn *)&in[w])->index = xp0 + B3_XPAD_S3_START; spawns++; break;
            case INTROTYPE_ITEM:    step = sizeof(struct SetupIntroItem) / 4; break;
            case INTROTYPE_AMMO:    step = sizeof(struct SetupIntroAmmo) / 4; break;
            case INTROTYPE_SWIRL:   step = sizeof(struct SetupIntroSwirl) / 4; break;
            case INTROTYPE_ANIM:    step = sizeof(struct SetupIntroAnim) / 4; break;
            case INTROTYPE_CUFF:    step = sizeof(struct SetupIntroCuff) / 4; break;
            case INTROTYPE_CAMERA:  step = sizeof(struct SetupIntroCamera) / 4; break;
            case INTROTYPE_WATCH:   step = sizeof(struct SetupIntroWatch) / 4; break;
            case INTROTYPE_CREDITS: step = sizeof(struct SetupIntroCredits) / 4; break;
            default:                step = sizeof(struct SetupIntroEmpty) / 4; break;
            }
            w += step;
        }
        if (!spawns) return b3SetupFail("no intro spawn record");
    }
    /* ---- publish */
    S->pads = s_b3Pads; S->boundpads = s_b3BPads; S->pathwaypoints = s_b3Wp; S->waypointgroups = s_b3Grp;
    s_b3StockDefs = S->propDefs;   /* v28: the stock records stay loaded; Main takes its templates from them */
    S->propDefs = (PropDefHeaderRecord *)s_b3Defs;
    s_b3Np = np; s_b3Nw = 0; s_b3CamB = camB; s_b3Sp = 1; s_b3HidB = hidB; s_b3GrB = grB; s_b3Bolt0 = bolt0; s_b3GrDef0 = grDef0;
    (void)nw; (void)ng; (void)nd;
    printf("bunker3: standalone setup live: %d doors (%d leaves), %d hidden walls, %d waypoints (%d halls), %d named pads, %d seat/bunk pads, "
           "%d cameras, %d alarms, %d gratings (%d bolts, %d locks), %d records, no stock records\n",
           B3_NDOORS, B3_NLEAVES, B3_NHIDDEN, B3_NWPADS, B3_NGROUPS, B3_NXPADS, B3_NSITPADS, B3_NCAMS, B3_NALARMS, B3_NGRATES, B3_NBOLTS, B3_NBOLTS, nrec);
    return 1;
}
static s32 s_b3MainEnd;   /* v27 Main: word index of the END record once Main appended records */
void portBunker3Setup(void) {
    s_b3SetupLive = 0; s_b3StockDefs = NULL; s_b3FirstDef = s_b3EndDef = 0; s_b3MainEnd = 0;
    if (!s_b3Live || !portBunker3Active()) return;
    s_b3SetupLive = b3SetupBuild();
}
/* v27 Main (port_bunker3_game.c): append whole propdef records after the Bunker 3 records,
 * before END, inside s_b3Defs (g_CurrentSetup.propDefs stays s_b3Defs, so b3On() holds and
 * StealthCount still reads only the designer's range s_b3FirstDef..s_b3EndDef). Returns the
 * word index of the copy (pointer via portBunker3DefAt) or -1 (not live / capacity). */
s32 portBunker3AppendDefs(const u32 *words, s32 n) {
    if (!s_b3SetupLive || (PropDefHeaderRecord *)s_b3Defs != g_CurrentSetup.propDefs || n <= 0) return -1;
    s32 at = s_b3MainEnd ? s_b3MainEnd : s_b3EndDef;
    PropDefHeaderRecord *end = (PropDefHeaderRecord *)&s_b3Defs[at];
    s32 we = sizepropdef(end);
    if (end->type != PROPDEF_END || we < 1 || we > 8 || at + n + we >= B3S_MAXDEFS) return -1;
    u32 endrec[8];
    memcpy(endrec, end, we * 4);
    memcpy(&s_b3Defs[at], words, n * 4);
    memcpy(&s_b3Defs[at + n], endrec, we * 4);
    s_b3MainEnd = at + n;
    return at;
}
/* v28: the stock record list (templates for guards, weapons, hats, keys, armour, objectives);
 * NULL when the standalone setup is not live */
PropDefHeaderRecord *portBunker3StockDefs(void) { return s_b3SetupLive ? s_b3StockDefs : NULL; }
u32 *portBunker3DefAt(s32 word) { return word >= 0 && word < B3S_MAXDEFS ? &s_b3Defs[word] : NULL; }
/* ---- name / index lookup for the NPC bot (docs/bunker3_names.json). Live ids, -1 when not live. */
static s32 b3On(void) { return portBunker3Active() && s_b3SetupLive && (PropDefHeaderRecord *)s_b3Defs == g_CurrentSetup.propDefs; }
s32 portBunker3WaypointPad(s32 n) { return b3On() && n >= 0 && n < B3_NWPADS ? s_b3Np + n : -1; }
s32 portBunker3WaypointId(s32 n) { return b3On() && n >= 0 && n < B3_NWPADS ? s_b3Nw + n : -1; }
s32 portBunker3CamPad(s32 i) { return b3On() && s_b3Sp && i >= 0 && i < B3_NCAMS ? 10000 + s_b3CamB + i : -1; }
/* v28.5.1: camera of a CCTV record pad (10000 + bound pad) -> its mount / look floor height (BG), for the storey test */
s32 portBunker3CamHeights(s32 pad, f32 *mountY, f32 *lookY) {
    for (s32 i = 0; pad >= 0 && i < B3_NCAMS; i++) if (portBunker3CamPad(i) == pad) { *mountY = kB3Cams[i].mount[1]; *lookY = kB3Cams[i].look[1]; return i; }
    return -1;
}
s32 portBunker3AlarmPad(s32 i) { return b3On() && s_b3Sp && i >= 0 && i < B3_NALARMS ? 10000 + s_b3CamB + B3_NCAMS + i : -1; }
s32 portBunker3GratePad(s32 i) { return b3On() && i >= 0 && i < B3_NGRATES ? 10000 + s_b3GrB + i : -1; }
s32 portBunker3BoltPad(s32 i) { return b3On() && i >= 0 && i < B3_NBOLTS ? s_b3Bolt0 + i : -1; }
s32 portBunker3HiddenPad(s32 i) { return b3On() && i >= 0 && i < B3_NHIDDEN ? 10000 + s_b3HidB + i : -1; }
s32 portBunker3SitPad(s32 i) { return b3On() && i >= 0 && i < B3_NSITPADS ? s_b3Np + B3_NWPADS + B3_NCAMS + B3_NXPADS + i : -1; }
/* v28.1: a bunk pad's frame in BG (designer data): lying surface, head direction, stand-up point on the floor.
 * 0 when the pad is not a bunk. */
s32 portBunker3BunkFrame(s32 pad, f32 surf[3], f32 head[3], f32 standup[3]) {
    s32 i = pad - portBunker3SitPad(0);
    if (portBunker3SitPad(0) < 0 || i < B3_NSEATS || i >= B3_NSITPADS) return 0;
    for (s32 k = 0; k < 3; k++) { surf[k] = kB3SitPads[i].p[k]; head[k] = kB3SitPads[i].look[k]; standup[k] = kB3SitPads[i].bind[k]; }
    return 1;
}
s32 portBunker3RoomByKey(const char *key) {   /* bg room id of a Bunker 3 room by layout key ("S1", "Z1" ...), -1 if none / not live */
    if (!key || !s_b3Live || !portBunker3Active()) return -1;
    for (s32 i = 0; i < B3_NROOMS; i++) {
        const char *a = kB3RoomKeys[i], *b = key;
        while (*a && *a == *b) { a++; b++; }
        if (*a == *b) return kB3Rooms[i].room;
    }
    return -1;
}
static s32 b3StrEq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static const B3Name *b3Name(const char *name) {
    if (!name) return NULL;
    for (s32 i = 0; i < B3_NNAMES; i++) if (b3StrEq(kB3Names[i].name, name)) return &kB3Names[i];
    return NULL;
}
s32 portBunker3PadByName(const char *name) {
    const B3Name *n = b3Name(name);
    if (!n || !b3On()) return -1;
    switch (n->kind) {
    case 0: return portBunker3WaypointPad(n->idx);
    case 1: return n->idx < B3_NXPADS ? s_b3Np + B3_NWPADS + B3_NCAMS + n->idx : -1;
    case 2: return portBunker3CamPad(n->idx);
    case 3: return portBunker3AlarmPad(n->idx);
    case 4: return portBunker3GratePad(n->idx);
    case 5: return portBunker3SitPad(n->idx);
    case 6: return portBunker3HiddenPad(n->idx);
    case 7: return portBunker3SitPad(B3_NSEATS + n->idx);
    case 8: return portBunker3BoltPad(n->idx);
    }
    return -1;
}
s32 portBunker3WaypointByName(const char *name) {
    const B3Name *n = b3Name(name);
    return n && n->kind == 0 ? portBunker3WaypointId(n->idx) : -1;
}
s32 portBunker3StealthCount(s32 type, s32 *destroyed) {
    s32 n = 0, dn = 0, o;
    if (destroyed) *destroyed = 0;
    if (!s_b3SetupLive || (PropDefHeaderRecord *)s_b3Defs != g_CurrentSetup.propDefs) return 0;
    for (o = s_b3FirstDef; o < s_b3EndDef; o += sizepropdef((PropDefHeaderRecord *)&s_b3Defs[o])) {
        ObjectRecord *ob = (ObjectRecord *)&s_b3Defs[o];
        if (ob->type != type) continue;
        n++;
        if (ob->model && objGetDestroyedLevel(ob) != 0) dn++;
    }
    if (destroyed) *destroyed = dn;
    return n;
}

/* ---- b3check (opt-in self-check, port_b3check.c): read-only views of the generated tables, BG units.
 * Pure lookups, no state; the self-check only runs with --b3check / GE_B3CHECK. */
s32 portBunker3CheckRoomCount(void) { return B3_NROOMS; }
s32 portBunker3CheckRoom(s32 i, const char **key, const char **name, s32 *bgroom, f32 org[3], f32 probe[3]) {
    if (i < 0 || i >= B3_NROOMS) return 0;
    if (key) *key = kB3RoomKeys[i];
    if (name) *name = kB3Rooms[i].name;
    if (bgroom) *bgroom = kB3Rooms[i].room;
    for (s32 k = 0; k < 3; k++) { if (org) org[k] = kB3Rooms[i].org[k]; if (probe) probe[k] = kB3Probe[i][k]; }
    return 1;
}
s32 portBunker3CheckWaypointCount(void) { return B3_NWPADS; }
s32 portBunker3CheckWaypoint(s32 n, f32 p[3], s32 *bgroom, s32 *role, s32 *nb0, s32 *nnb) {
    if (n < 0 || n >= B3_NWPADS) return 0;
    for (s32 k = 0; k < 3; k++) p[k] = kB3WPads[n].p[k];
    *bgroom = kB3WPads[n].room; *role = kB3WPads[n].role; *nb0 = kB3WPads[n].nb0; *nnb = kB3WPads[n].nnb;
    return 1;
}
s32 portBunker3CheckWayNb(s32 k) { return k >= 0 && k < B3_NWAYNB ? kB3WayNb[k] : -1; }
/* primary name of waypoint n ("S3_start" ...), NULL when unnamed */
const char *portBunker3CheckWaypointName(s32 n) {
    for (s32 i = 0; i < B3_NNAMES_PRIMARY; i++) if (kB3Names[i].kind == 0 && kB3Names[i].idx == n) return kB3Names[i].name;
    return NULL;
}
/* name of a live pad id (waypoint / plain / seat / bunk pads), NULL when it is not one of ours */
const char *portBunker3CheckPadName(s32 pad) {
    for (s32 i = 0; pad >= 0 && i < B3_NNAMES_PRIMARY; i++) {
        const B3Name *n = &kB3Names[i];
        if ((n->kind == 0 || n->kind == 1 || n->kind == 5 || n->kind == 7) && portBunker3PadByName(n->name) == pad) return n->name;
    }
    return NULL;
}
/* 1 when the live pad is a seat or bunk pad (guards there sit / lie inside furniture on purpose) */
s32 portBunker3CheckPadIsSit(s32 pad) {
    s32 s0 = portBunker3SitPad(0);
    return s0 >= 0 && pad >= s0 && pad < s0 + B3_NSITPADS;
}
