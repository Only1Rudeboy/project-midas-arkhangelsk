/* port_ark.c - Arkhangelsk v0.1 (walkthrough build): Dam + Facility + Runway as ONE native level on the Dam stage.
 *
 * Host = Dam (stock BG, stock rooms 1..136, stock portals first). Facility (rooms 137..213) and Runway (214..230)
 * come from their own ROM BG files and are moved into Dam's space at runtime (Facility x 0.193654, Runway x 2.608421
 * turned 180 deg; layers 20000 live apart, one under the other: Dam - Facility - Runway). New rooms 231..234 (the
 * platform with the laser plate seat at the dam foot, shaft 1, the lift head behind Facility room 69, shaft 2) and
 * the DL masks / stan edits / portals come from port_ark_geo.h (port/tools/arkhangelsk/arkgen.py).
 * Everything is gated to the Arkhangelsk menu entry (or GE_ARK=1 on a direct Dam launch); any mismatch with the
 * expected ROM data fails closed - the stock Dam is kept.
 * Same pattern as SurBunk native (port_surbunk.c). Runtime of the walk (rides, layers, fog, music): port_ark_rt.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern int strcmp(const char *, const char *);   /* include/string.h (port stub) has no strcmp */
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/player.h"
#include "port_ark_geo.h"
extern void *memset(void *, int, size_t);
extern void *memcpy(void *, const void *, size_t);
extern double floor(double);
extern char *getenv(const char *);

struct StanPrefixRecord { s32 stanfile; StandTile *ptr_firstroom; };
extern u8 list_of_tilesizes[];
extern void *portAllocHigh(u32 size);
extern s32 g_portStanFromRom;
extern void stanDetermineEOF(struct StanPrefixRecord *file, s32 origBase, u8 *newBase);
extern void stanLoadFile(struct StanPrefixRecord *file);
extern void setLevelScale(f32 scale);
extern f32 level_scale;
extern struct StanPrefixRecord *stan_prefix;
extern f32 get_room_data_float2(void);
extern s32 getPlayerCount(void);
extern s32 get_is_ramrom_flag(void);
extern void *_fileNameLoadToBank(char *filename, s32 loadMethod, s32 size, u8 bank);
extern u8 *obGetBGFileData(u8 *bgname);
extern s32 fileGetIndex(u8 *resname);
extern s32 romdataFileServed(s32 index);
extern s32 romfileBgConvert(u8 *data, u32 size, const char *name);
extern u32 obGetFileRomSize(s32 index);

#define ARK "ark"
s32 portArkNoTrim(void);
enum { SD_ = 1, SF_ = 2, SR_ = 3, SG_ = 4 };
static const char *const kBg[4] = { NULL, NULL, "bg/bg_ark_all_p.seg", "bg/bg_run_all_p.seg" };
static const char *const kStan[4] = { NULL, NULL, "Tbg_ark_all_p_stanZ", "Tbg_run_all_p_stanZ" };
#define ARK_MAXTILES (ARK_D_TILES + ARK_F_TILES + ARK_R_TILES + ARK_NGTILES)

static struct {
    s32 level, prepared, live, failed;
    u8 *bg[4];                       /* foreign bg files (host front matter) */
    u32 bgSize[4];                   /* v0.3.1.2: their ROM sizes (portal bounds check) */
    bg_room_data *rooms[4];          /* their room tables */
    bg_portal_data_entry *portals[4];
    StandTile *dT[ARK_D_TILES], *fT[ARK_F_TILES], *rT[ARK_R_TILES];
    f32 sOrg[ARK_MAXROOM + 2][3];    /* foreign rooms: stock origin (source authored) */
    f32 nOrg[ARK_MAXROOM + 2][3];    /* foreign rooms: new origin (host authored, integral) */
} N;
static u8 *s_stan; static u32 s_stanCap, s_firstOff;
static bg_room_data s_rooms[ARK_MAXROOM + 3];
static bg_portal_data_entry s_portals[PORTMAX + 1];
static struct { u8 n, pad[3]; f32 p[8][3]; } s_portal[PORTMAX];

s32 portArkLive(void) { return N.live; }
s32 portArkLevel(void) { return N.level; }

/* ------------------------------------------------------------------ gating */
static s32 s_menuPicked;
static s32 s_spawnBungee;
static s32 s_spawnGashall;
static s32 s_spawnBottling;
void portArkMenuPicked(s32 on) { s_menuPicked = on; }
s32 portArkSpawnBungee(void) { return s_spawnBungee || s_spawnGashall || s_spawnBottling; }
s32 portArkSpawnGashall(void) { return s_spawnGashall; }
s32 portArkSpawnBottling(void) { return s_spawnBottling; }
static s32 s_spawnFinale;
s32 portArkSpawnFinale(void) { return s_spawnFinale; }
/* --ark-spawn-bungee (or GE_ARK_SPAWN_BUNGEE=1): start Arkhangelsk directly and
 * spawn on the dam walkway a few steps before pad 330, facing the jump. Default off.
 * --ark-spawn-gashall (or GE_ARK_SPAWN_GASHALL=1): start in the Facility gas hall
 * before mines are placed, for film-scene testing.
 * --ark-spawn-bottling (or GE_ARK_SPAWN_BOTTLING=1): Facility loadout, just outside
 * the bottling-room door-decoder door. Wins over the other two spawn spots.
 * --ark-spawn-finale (or GE_ARK_SPAWN_FINALE=1): the same spot, plus Dr. Doak met, the
 * door decoder handed over and drawn, the objectives before the door complete. */
void portArkSpawnInit(int argc, char **argv)
{
    extern void b3sSetEnv(const char *name, const char *value);
    const char *e = getenv("GE_ARK_SPAWN_BUNGEE");
    const char *g = getenv("GE_ARK_SPAWN_GASHALL");
    const char *b = getenv("GE_ARK_SPAWN_BOTTLING");
    const char *fn = getenv("GE_ARK_SPAWN_FINALE");
    s32 on = (e && e[0] && e[0] != '0'), gas = (g && g[0] && g[0] != '0'), bot = (b && b[0] && b[0] != '0'), i;
    for (i = 1; argv && i < argc; i++) {
        if (!strcmp(argv[i], "--ark-spawn-bungee") || !strcmp(argv[i], "--ark-spawn-test") || !strcmp(argv[i], "--ark-audit"))
            on = 1;
        if (!strcmp(argv[i], "--ark-spawn-gashall") || !strcmp(argv[i], "--ark-scene-test") || !strcmp(argv[i], "--ark-scene-fails"))
            gas = 1;
        if (!strcmp(argv[i], "--ark-spawn-bottling"))
            bot = 1;
        if (!strcmp(argv[i], "--ark-spawn-finale"))
            s_spawnFinale = 1;
        if (!strcmp(argv[i], "--ark-film-scene") || !strcmp(argv[i], "--ark-scene-test") || !strcmp(argv[i], "--ark-scene-fails"))
            b3sSetEnv("GE_ARK_FILMSCENE", "1");   /* v0.2.8: film scene is off unless asked for */
    }
    if (fn && fn[0] && fn[0] != '0') s_spawnFinale = 1;
    if (s_spawnFinale) bot = 1;   /* v0.3.3: the bottling-door spawn, then the finale state (port_ark_rt.c) */
    if (bot) {
        s_spawnBottling = 1;
        s_spawnBungee = 0;
        s_spawnGashall = 0;
        b3sSetEnv("GE_ARK", "1");
        b3sSetEnv("GE_STAGE", "dam");
        printf(ARK ": --ark-spawn-bottling: spawn outside the bottling door-decoder door, Facility loadout\n");
        return;
    }
    if (!on && !gas) return;
    if (gas) {
        s_spawnGashall = 1;
        b3sSetEnv("GE_ARK", "1");
        b3sSetEnv("GE_STAGE", "dam");
        printf(ARK ": --ark-spawn-gashall: spawn in the Facility gas hall (before mines), Arkhangelsk starts directly\n");
    }
    if (on && !gas) {
        s_spawnBungee = 1;
        b3sSetEnv("GE_ARK", "1");
        b3sSetEnv("GE_STAGE", "dam");
        printf(ARK ": --ark-spawn-bungee: spawn on the dam walkway before the jump platform, Arkhangelsk starts directly\n");
    } else if (on && gas) {
        /* gashall placement wins; still mark bungee so older callers start the stage */
        s_spawnBungee = 0;
    }
}
s32 portArkSelected(void)
{
    const char *e = getenv("GE_ARK");
    if (e && e[0] == '0') return 0;
    return s_menuPicked || (e && e[0] == '1');
}
static s32 arkWanted(s32 levelid)
{
    return levelid == LEVELID_DAM && portArkSelected() && getPlayerCount() == 1 && !get_is_ramrom_flag();
}
static s32 arkFail(const char *why) { printf(ARK ": %s; stock Dam kept (Arkhangelsk not built)\n", why); N.failed = 1; return 0; }

/* layer of a combined room: 1 Dam, 2 Facility, 3 Runway, 4 generated */
s32 portArkPart(s32 room)
{
    if (room >= 1 && room <= ARK_D_ROOMS) return SD_;
    if (room > ARK_F_BASE && room <= ARK_F_BASE + ARK_F_ROOMS) return SF_;
    if (room > ARK_R_BASE && room <= ARK_R_BASE + ARK_R_ROOMS) return SR_;
    if (room >= ARK_R_GEN0 && room <= ARK_MAXROOM) return SG_;
    return 0;
}
static s32 arkSrcRoom(s32 room, s32 *lv)
{
    s32 p = portArkPart(room);
    if (lv) *lv = p;
    return p == SF_ ? room - ARK_F_BASE : p == SR_ ? room - ARK_R_BASE : 0;
}

/* ------------------------------------------------------------------ transforms (arkgeo.py TF / TR, double, floor(x + 0.5)) */
static s32 arkRnd(double v) { return (s32)floor(v + 0.5); }
void portArkT(s32 lv, const double p[3], double o[3])
{
    if (lv == SF_) { o[0] = ARK_AX + ARK_FA * (p[0] - ARK_FSX); o[1] = ARK_FY + ARK_FA * p[1]; o[2] = ARK_AZ + ARK_FA * (p[2] - ARK_FSZ); }
    else if (lv == SR_) { o[0] = ARK_DX + ARK_FR * (p[0] - ARK_ROX); o[1] = ARK_DY + ARK_FR * (p[1] - ARK_ROY); o[2] = ARK_DZ + ARK_FR * (p[2] - ARK_ROZ); }   /* v0.2: no rotation, hut door hole -> Facility doorway */
    else { o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; }
}
static void arkTi(s32 lv, s32 x, s32 y, s32 z, s32 out[3])
{
    double b[3] = { x, y, z }, o[3];
    portArkT(lv, b, o); out[0] = arkRnd(o[0]); out[1] = arkRnd(o[1]); out[2] = arkRnd(o[2]);
}

/* ------------------------------------------------------------------ stan */
static s32 arkIndexTiles(struct StanPrefixRecord *img, StandTile **out, s32 max, const char *what)
{
    u8 *p = (u8 *)img->ptr_firstroom; s32 n = 0;
    while (p && *(u32 *)p) {
        StandTile *t = (StandTile *)p; s32 c = STAN_PTCOUNT(t->tail.half);
        if (n >= max || c < 3 || c > 10) { printf(ARK ": %s stan: tile %d bad (count %d)\n", what, n, c); return -1; }
        out[n++] = t; p += list_of_tilesizes[c];
    }
    return n;
}
static s32 arkTileOfLink(StandTile **T, s32 n, u16 link)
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
typedef struct { u8 src; u16 idx; } ArkKey;
static s32 arkDropped(s32 src, s32 i)
{
    for (s32 d = 0; d < ARK_NDROPS; d++) if (kArkDrops[d].lv == src && kArkDrops[d].idx == i) return 1;
    return 0;
}
static struct { ArkKey key[ARK_MAXTILES]; s32 n; s32 idx[5][ARK_D_TILES > ARK_F_TILES ? ARK_D_TILES : ARK_F_TILES]; s16 pts[ARK_MAXTILES][10][3]; s32 lnk[ARK_MAXTILES][10]; u8 room[ARK_MAXTILES], cnt[ARK_MAXTILES]; } A;
static u32 s_fnv;
static void arkPut(u32 v) { s_fnv = (s_fnv ^ (v & 0xff)) * 0x01000193u; s_fnv = (s_fnv ^ ((v >> 8) & 0xff)) * 0x01000193u; }
static s32 arkNTiles(s32 src) { return src == SD_ ? ARK_D_TILES : src == SF_ ? ARK_F_TILES : src == SR_ ? ARK_R_TILES : ARK_NGTILES; }
static StandTile **arkTiles(s32 src) { return src == SD_ ? N.dT : src == SF_ ? N.fT : N.rT; }
static s32 arkRoomOf(s32 src, s32 i)
{
    if (src == SD_) return N.dT[i]->room;
    if (src == SF_) return ARK_F_BASE + N.fT[i]->room;
    if (src == SR_) return ARK_R_BASE + N.rT[i]->room;
    return kArkTiles[i].room;
}
static u32 arkNewId(s32 src, u32 id)
{   /* unique names over the three stans: Facility 'q' + n, Runway 'q' + (n + 16384) (pads are renamed the same way) */
    if (src == SF_) return id | 0x800000u;
    if (src == SR_) return (id + 0x400000u) | 0x800000u;
    return id;
}
u32 portArkTileIdFor(s32 src, u32 id) { return arkNewId(src, id); }
static s32 arkPrepareStan(void *stanfile)
{
    struct StanPrefixRecord *img[4];
    u32 *sw, *dw, regions, i, bytes = 0, need;
    s32 k, e, src;
    if (!g_portStanFromRom) return arkFail("Dam stan not ROM-served");
    img[SD_] = stanfile;
    for (src = SF_; src <= SR_; src++) {
        if (!romdataFileServed(fileGetIndex((u8 *)kStan[src]))) return arkFail("Facility / Runway stan not ROM-served");
        img[src] = _fileNameLoadToBank((char *)kStan[src], 2, 0, 4);
        if (!img[src] || !img[src]->ptr_firstroom) return arkFail("Facility / Runway stan did not load");
    }
    if (arkIndexTiles(img[SD_], N.dT, ARK_D_TILES, "Dam") != ARK_D_TILES || arkIndexTiles(img[SF_], N.fT, ARK_F_TILES, "Facility") != ARK_F_TILES ||
        arkIndexTiles(img[SR_], N.rT, ARK_R_TILES, "Runway") != ARK_R_TILES)
        return arkFail("stan not the expected ROM data (tile counts)");
    /* order: per room, Dam / Facility / Runway stock order, generated */
    A.n = 0;
    for (src = 1; src <= 4; src++) for (i = 0; i < (u32)arkNTiles(src); i++) A.idx[src][i] = -1;
    for (s32 r = 1; r <= ARK_MAXROOM; r++)
        for (src = 1; src <= 4; src++)
            for (k = 0; k < arkNTiles(src); k++)
                if (arkRoomOf(src, k) == r && !(src != SG_ && arkDropped(src, k))) { A.idx[src][k] = A.n; A.key[A.n].src = src; A.key[A.n].idx = k; A.room[A.n] = r; A.n++; }
    if (A.n != ARK_STAN_TILES) { printf(ARK ": combined stan %d tiles, want %d\n", A.n, ARK_STAN_TILES); return arkFail("stan assembly"); }
    for (k = 0; k < A.n; k++) {
        s32 s = A.key[k].src, ix = A.key[k].idx, c;
        if (s == SG_) {
            const ArkTile *G = &kArkTiles[ix]; c = G->n;
            for (e = 0; e < c; e++) {
                A.pts[k][e][0] = G->p[e][0]; A.pts[k][e][1] = G->p[e][1]; A.pts[k][e][2] = G->p[e][2];
                A.lnk[k][e] = G->lsrc[e] ? A.idx[G->lsrc[e]][G->lidx[e]] : -1;
                if (G->lsrc[e] && A.lnk[k][e] < 0) return arkFail("generated tile links a missing tile");
            }
        } else {
            StandTile *t = arkTiles(s)[ix]; StandTile **TT = arkTiles(s);
            c = STAN_PTCOUNT(t->tail.half);
            for (e = 0; e < c; e++) {
                s32 o[3]; arkTi(s, t->points[e].x, t->points[e].y, t->points[e].z, o);
                A.pts[k][e][0] = o[0]; A.pts[k][e][1] = o[1]; A.pts[k][e][2] = o[2];
                A.lnk[k][e] = -1;
                if (t->points[e].link) {
                    s32 j = arkTileOfLink(TT, arkNTiles(s), t->points[e].link);
                    if (j < 0) return arkFail("stock link unresolved");
                    A.lnk[k][e] = A.idx[s][j];
                }
            }
        }
        A.cnt[k] = c;
    }
    for (i = 0; i < ARK_NEDITS; i++) {
        const ArkEdit *E = &kArkEdits[i]; s32 k2 = A.idx[E->lv][E->tile], c, a, b;
        c = A.cnt[k2]; a = E->edge; b = (a + 1) % c;
        if (A.pts[k2][a][0] != E->a[0] || A.pts[k2][a][2] != E->a[1] || A.pts[k2][b][0] != E->b[0] || A.pts[k2][b][2] != E->b[1] || A.lnk[k2][a] >= 0) {
            printf(ARK ": edit %d: tile %d/%d edge %d is (%d,%d)-(%d,%d) link %d\n", i, E->lv, E->tile, a, A.pts[k2][a][0], A.pts[k2][a][2], A.pts[k2][b][0], A.pts[k2][b][2], A.lnk[k2][a]);
            return arkFail("stan edit target moved");
        }
        A.lnk[k2][a] = A.idx[E->rsrc][E->ridx];
    }
    s_fnv = 0x811c9dc5u;
    for (k = 0; k < A.n; k++) {
        arkPut(A.room[k]); arkPut(A.cnt[k]);
        for (e = 0; e < A.cnt[k]; e++) { arkPut((u16)A.pts[k][e][0]); arkPut((u16)A.pts[k][e][1]); arkPut((u16)A.pts[k][e][2]); arkPut(A.lnk[k][e] < 0 ? 0xffff : (u32)A.lnk[k][e]); }
    }
    if (s_fnv != ARK_STAN_FNV) { printf(ARK ": combined stan fnv %08x, want %08x\n", s_fnv, ARK_STAN_FNV); return arkFail("stan checksum"); }
    sw = (u32 *)img[SD_];
    for (regions = 0; regions < 512 && sw[2 + regions]; regions++);
    if (regions == 512) return arkFail("stan header");
    s_firstOff = 8 + (regions + 1) * 4;
    {
        static u32 off[ARK_MAXTILES];
        for (k = 0; k < A.n; k++) { off[k] = bytes; bytes += list_of_tilesizes[A.cnt[k]]; }
        need = s_firstOff + bytes + 16;
        if ((bytes + 0x80) / 8 > 0xffff) return arkFail("stan too large for 16-bit links");
        if (need > s_stanCap) { u8 *b = portAllocHigh(need + 4096); if (!b) return arkFail("no memory for the stan"); s_stan = b; s_stanCap = need + 4096; }
        memset(s_stan, 0, need);
        dw = (u32 *)s_stan; dw[0] = sw[0]; dw[1] = (u32)(uintptr_t)(s_stan + s_firstOff);
        for (i = 0; i < regions; i++) dw[2 + i] = dw[1];
        for (k = 0; k < A.n; k++) {
            StandTile *t = (StandTile *)(s_stan + s_firstOff + off[k]); s32 s = A.key[k].src, ix = A.key[k].idx;
            if (s == SG_) {
                const ArkTile *G = &kArkTiles[ix]; StandTile *m = arkTiles(G->midSrc)[G->midIdx];
                t->id = 0x5B0000 + ix; t->room = A.room[k];
                t->mid.half = m->mid.half;
                t->tail.half = (s16)(G->n | (G->hdr[0] << 4) | (G->hdr[1] << 8) | (G->hdr[2] << 12));
            } else {
                StandTile *o = arkTiles(s)[ix];
                t->id = arkNewId(s, o->id); t->room = A.room[k]; t->mid.half = o->mid.half; t->tail.half = o->tail.half;
            }
            for (e = 0; e < A.cnt[k]; e++) {
                t->points[e].x = A.pts[k][e][0]; t->points[e].y = A.pts[k][e][1]; t->points[e].z = A.pts[k][e][2];
                t->points[e].link = A.lnk[k][e] < 0 ? 0 : (u16)((off[A.lnk[k][e]] + 0x80) / 8);
            }
        }
    }
    N.prepared = 1;
    printf(ARK ": combined stan prepared: %d tiles (Dam %d, Facility %d, Runway %d, generated %d), fnv %08x ok\n", A.n, ARK_D_TILES, ARK_F_TILES, ARK_R_TILES, ARK_NGTILES, s_fnv);
    return 1;
}

/* ------------------------------------------------------------------ bg */
static s32 arkLoadBg(s32 lv, s32 nrooms, s32 nportals)
{
    s32 idx = fileGetIndex((u8 *)kBg[lv]), i, base = lv == SF_ ? ARK_F_BASE : ARK_R_BASE;
    u32 *h;
    if (idx < 0 || !romdataFileServed(idx)) return arkFail("Facility / Runway bg not ROM-served");
    N.bg[lv] = obGetBGFileData((u8 *)kBg[lv]);
    if (!N.bg[lv]) return arkFail("Facility / Runway bg missing");
    N.bgSize[lv] = obGetFileRomSize(idx);
    romfileBgConvert(N.bg[lv], N.bgSize[lv], kBg[lv]);
    h = (u32 *)N.bg[lv];
    /* v0.3.1.2: the served bg is shared with the stock stage. Once Facility / Runway ran as a real stage in this
     * session (attract demo, or played), bg.c's load_bg_file has rewritten its offset_portal words to host
     * pointers in place, so a bare `& 0xffffff` read garbage (Rudi 21.11. 12:49, AV in portArkBgReady).
     * BG_SEG_TO_PTR is bg.c's own rule: offsets resolve against the file, pointers pass through. */
    N.rooms[lv] = (bg_room_data *)BG_SEG_TO_PTR(N.bg[lv], h[1]);
    N.portals[lv] = (bg_portal_data_entry *)BG_SEG_TO_PTR(N.bg[lv], h[2]);
    for (i = 1; i <= nrooms + 1; i++) if (!N.rooms[lv][i].pPriMappingBin) return arkFail("foreign room table shorter than expected");
    if (N.rooms[lv][nrooms + 2].pPriMappingBin) return arkFail("foreign room table longer than expected");
    for (i = 0; i < nportals; i++) if (!N.portals[lv][i].offset_portal) return arkFail("foreign portal table shorter than expected");
    if (N.portals[lv][nportals].offset_portal) return arkFail("foreign portal table longer than expected");
    for (i = 0; i < nportals; i++) {   /* v0.3.1.2: every portal struct inside the file, before anything is changed */
        const u8 *src = (const u8 *)BG_SEG_TO_PTR(N.bg[lv], N.portals[lv][i].offset_portal);
        if (src < N.bg[lv] + 0x14 || src + 4 > N.bg[lv] + N.bgSize[lv] || src[0] < 3 || src[0] > 8 || src + 4 + src[0] * 12 > N.bg[lv] + N.bgSize[lv]) {
            printf(ARK ": %s portal %d at %p outside its bg file (%p + %u) or bad point count\n", lv == SF_ ? "Facility" : "Runway", i, (const void *)src, (void *)N.bg[lv], N.bgSize[lv]);
            return arkFail("foreign portal pointer");
        }
    }
    for (i = 1; i <= nrooms; i++) {
        s32 o[3], c;
        N.sOrg[base + i][0] = N.rooms[lv][i].pos.x; N.sOrg[base + i][1] = N.rooms[lv][i].pos.y; N.sOrg[base + i][2] = N.rooms[lv][i].pos.z;
        arkTi(lv, (s32)N.sOrg[base + i][0], (s32)N.sOrg[base + i][1], (s32)N.sOrg[base + i][2], o);
        for (c = 0; c < 3; c++) N.nOrg[base + i][c] = (f32)o[c];
    }
    return 1;
}

void portArkLevelBegin(s32 levelid, void *stanfile)
{
    { extern void portArkRtReset(void); portArkRtReset(); }
    { extern void portArkAlecReset(void); portArkAlecReset(); }   /* v0.3.1.3 Alec boost: fresh state per load */
    memset(&N, 0, sizeof N);
    if (levelid == LEVELID_DAM) printf(ARK ": Dam load: Arkhangelsk selected %d, players %d, ramrom %d\n", portArkSelected(), getPlayerCount(), get_is_ramrom_flag());
    if (!arkWanted(levelid)) return;
    N.level = 1;
    if (!arkLoadBg(SF_, ARK_F_ROOMS, ARK_F_PORTALS) || !arkLoadBg(SR_, ARK_R_ROOMS, ARK_R_PORTALS)) return;
    { extern s32 portArkSetupBuild(void); if (!portArkSetupBuild()) { arkFail("walkthrough setup"); return; } }
    arkPrepareStan(stanfile);
}
s32 portArkMemaExtra(s32 stage) { return stage == LEVELID_DAM && portArkSelected() ? 8 * 1024 * 1024 : 0; }

static const ArkRoom *arkGRoom(s32 room) { for (s32 i = 0; i < ARK_NGROOMS; i++) if (kArkRooms[i].room == room) return &kArkRooms[i]; return NULL; }
static s32 arkCsize(bg_room_data *T, s32 i, s32 kind)
{   /* bg.c's compressed-size rule on the foreign file's own table */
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
static s32 arkPreflight(void)
{   /* every generated tile is found under its own centre */
    for (s32 i = 0; i < ARK_NGTILES; i++) {
        const ArkTile *G = &kArkTiles[i]; f32 c[3] = { 0, 0, 0 }; f32 sc = get_room_data_float2();
        for (s32 e = 0; e < G->n; e++) for (s32 k = 0; k < 3; k++) c[k] += G->p[e][k];
        coord3d pos = { .x = c[0] / G->n * sc, .y = (c[1] / G->n + 20) * sc, .z = c[2] / G->n * sc };
        u8 rooms[2] = { G->room, 0xff };
        StandTile *t = stanFindTileBelowPos(&pos, rooms, NULL);
        if (!t || t->room != G->room || t->id != (u32)(0x5B0000 + i)) {
            printf(ARK ": floor preflight FAILED for generated tile %d (room %d): found %p room %d id %x\n", i, G->room, (void *)t, t ? t->room : -1, t ? t->id : 0);
            return 0;
        }
    }
    {   /* diag: the Facility vent floor under axis A (shaft 1 landing) */
        extern StanRoomBounds g_StanRoomBounds[]; extern s32 dword_CODE_bss_8007B9DC;
        s32 r = ARK_F_BASE + 13; f32 sc = get_room_data_float2(); StandTile *f = firststaninroom[r];
        coord3d pos = { .x = (f32)ARK_PLAT_X * sc, .y = (ARK_VENT_FLOOR + 30.0f) * sc, .z = (f32)ARK_PLAT_Z * sc };
        StandTile *t = stanFindTileBelowPos(&pos, NULL, NULL);
        printf(ARK ": vent probe: rooms %d, room %d first %p (room %d id %x) bounds x %d..%d y %d..%d z %d..%d, found %p room %d id %x, sc %.4f ls %.5f\n",
               dword_CODE_bss_8007B9DC, r, (void *)f, f ? f->room : -1, f ? f->id : 0, g_StanRoomBounds[r].minX, g_StanRoomBounds[r].maxX,
               g_StanRoomBounds[r].minY, g_StanRoomBounds[r].maxY, g_StanRoomBounds[r].minZ, g_StanRoomBounds[r].maxZ,
               (void *)t, t ? t->room : -1, t ? t->id : 0, sc, level_scale);
    }
    return 1;
}
static s32 s_nPortals;
void portArkBgReady(void)
{
    s32 n, k, i, saved, lv;
    f32 savedScale = level_scale;
    struct StanPrefixRecord *stockStan;
    if (!N.level || !N.prepared || N.failed) return;
    if (g_MaxNumRooms != ARK_D_ROOMS + 1 || !g_BgPortals || !ptr_bgdata_room_fileposition_list) { printf(ARK ": maxrooms %d (want %d)\n", g_MaxNumRooms, ARK_D_ROOMS + 1); arkFail("Dam BG not as expected"); return; }
    for (n = 0; n < PORTMAX && g_BgPortals[n].offset_portal; n++);
    if (n != ARK_D_PORTALS) { printf(ARK ": Dam portals %d (want %d)\n", n, ARK_D_PORTALS); arkFail("Dam portals"); return; }
    /* stan */
    stockStan = stan_prefix;
    saved = g_portStanFromRom; g_portStanFromRom = 1;
    stanDetermineEOF((struct StanPrefixRecord *)s_stan, 0, s_stan);
    stanLoadFile((struct StanPrefixRecord *)s_stan);
    setLevelScale(savedScale);
    g_portStanFromRom = saved;
    if (!arkPreflight()) {
        saved = g_portStanFromRom; g_portStanFromRom = 1;
        stanDetermineEOF(stockStan, 0, (u8 *)stockStan); stanLoadFile(stockStan); setLevelScale(savedScale);
        g_portStanFromRom = saved;
        arkFail("floor preflight"); return;
    }
    /* room table: Dam stock, Facility / Runway entries with moved origins, generated */
    memset(s_rooms, 0, sizeof s_rooms);
    for (k = 0; k <= ARK_D_ROOMS; k++) s_rooms[k] = ptr_bgdata_room_fileposition_list[k];
    s_rooms[ARK_MAXROOM + 1] = ptr_bgdata_room_fileposition_list[ARK_D_ROOMS + 1];   /* end record */
    for (k = ARK_D_ROOMS + 1; k <= ARK_MAXROOM; k++) memset(&g_BgRoomInfo[k], 0, sizeof(s_room_info));
    for (lv = SF_; lv <= SR_; lv++) {
        s32 nr = lv == SF_ ? ARK_F_ROOMS : ARK_R_ROOMS, base = lv == SF_ ? ARK_F_BASE : ARK_R_BASE;
        for (i = 1; i <= nr; i++) {
            s32 r = base + i;
            s_rooms[r] = N.rooms[lv][i];
            s_rooms[r].pos.x = N.nOrg[r][0]; s_rooms[r].pos.y = N.nOrg[r][1]; s_rooms[r].pos.z = N.nOrg[r][2];
            g_BgRoomInfo[r].csize_point_index_binary = arkCsize(N.rooms[lv], i, 0);
            g_BgRoomInfo[r].csize_primary_DL_binary = arkCsize(N.rooms[lv], i, 1);
            g_BgRoomInfo[r].csize_secondary_DL_binary = arkCsize(N.rooms[lv], i, 2);
            g_BgRoomInfo[r].cur_room_totalsize = -1;
        }
    }
    for (k = 0; k < ARK_NGROOMS; k++) {
        s32 r = kArkRooms[k].room;
        memset(&g_BgRoomInfo[r], 0, sizeof(s_room_info));
        s_rooms[r] = ptr_bgdata_room_fileposition_list[1];   /* non-NULL stream words; never read (RoomData serves) */
        s_rooms[r].pSecMappingBin = NULL;
        s_rooms[r].pos.x = kArkRooms[k].org[0]; s_rooms[r].pos.y = kArkRooms[k].org[1]; s_rooms[r].pos.z = kArkRooms[k].org[2];
        g_BgRoomInfo[r].csize_point_index_binary = 1;
        g_BgRoomInfo[r].csize_primary_DL_binary = 1;
        g_BgRoomInfo[r].cur_room_totalsize = -1;
    }
    for (k = 1; k <= ARK_MAXROOM; k++) if (!s_rooms[k].pPriMappingBin || !s_rooms[k].pPointTableBin) { printf(ARK ": room %d has no streams\n", k); arkFail("room table"); return; }
    /* portals: Dam stock (indices stable for Dam's special portal lists), Facility, Runway (moved), new */
    memset(s_portals, 0, sizeof s_portals);
    n = 0;
    for (k = 0; k < ARK_D_PORTALS; k++) s_portals[n++] = g_BgPortals[k];
    {
        s32 m = 0;
        for (lv = SF_; lv <= SR_; lv++) {
            s32 np_ = lv == SF_ ? ARK_F_PORTALS : ARK_R_PORTALS, base = lv == SF_ ? ARK_F_BASE : ARK_R_BASE, nr = lv == SF_ ? ARK_F_ROOMS : ARK_R_ROOMS;
            for (k = 0; k < np_; k++) {
                bg_portal_data_entry *E = &N.portals[lv][k];
                bg_portal_entry *src = (bg_portal_entry *)BG_SEG_TO_PTR(N.bg[lv], E->offset_portal);   /* v0.3.1.2 (see arkLoadBg) */
                s32 np = src->numPoints;
                if (E->connectedRoom1 < 1 || E->connectedRoom1 > nr || E->connectedRoom2 < 1 || E->connectedRoom2 > nr || np < 3 || np > 8 || n >= PORTMAX - ARK_NPORTALS - 1) {
                    printf(ARK ": %s portal %d (%d-%d, %d points) unexpected\n", lv == SF_ ? "Facility" : "Runway", k, E->connectedRoom1, E->connectedRoom2, np); arkFail("foreign portals"); return;
                }
                s_portal[m].n = np;
                for (i = 0; i < np; i++) {
                    double b[3] = { (&src->point)[i].x, (&src->point)[i].y, (&src->point)[i].z }, o[3];
                    portArkT(lv, b, o); s_portal[m].p[i][0] = (f32)o[0]; s_portal[m].p[i][1] = (f32)o[1]; s_portal[m].p[i][2] = (f32)o[2];
                }
                s_portals[n].offset_portal = (bg_portal_entry *)&s_portal[m];
                s_portals[n].connectedRoom1 = base + E->connectedRoom1; s_portals[n].connectedRoom2 = base + E->connectedRoom2;
                for (i = 0; i < ARK_NPREMAP; i++) if (kArkPortalRemap[i].lv == lv && kArkPortalRemap[i].idx == k) {   /* v0.2: rooms 69 / 70 cut off */
                    if (E->connectedRoom1 == kArkPortalRemap[i].from) s_portals[n].connectedRoom1 = kArkPortalRemap[i].to;
                    else if (E->connectedRoom2 == kArkPortalRemap[i].from) s_portals[n].connectedRoom2 = kArkPortalRemap[i].to;
                    else { printf(ARK ": portal remap %d: portal %d is %d-%d\n", i, k, E->connectedRoom1, E->connectedRoom2); arkFail("portal remap"); return; }
                }
                s_portals[n].controlbytes1 = E->controlbytes1; s_portals[n].controlbytes2 = E->controlbytes2;
                n++; m++;
            }
        }
        for (k = 0; k < ARK_NPORTALS; k++) {
            const ArkPortal *P = &kArkPortals[k];
            if (P->trim && portArkNoTrim()) continue;
            if (P->r1 == ARK_R_F70CAP && getenv("GE_ARK_NOBELTP")) continue;   /* diagnostics: belt portal off */
            s_portal[m].n = 4; memcpy(s_portal[m].p, P->p, sizeof P->p);
            s_portals[n].offset_portal = (bg_portal_entry *)&s_portal[m];
            s_portals[n].connectedRoom1 = P->r1; s_portals[n].connectedRoom2 = P->r2;
            s_portals[n].controlbytes1 = 0;
            /* planar shaft portals need a little traversal slack or they fail the
             * behind-test. Keep it short of mid-shaft (v0.2.4's 0x68 = 128 auth
             * pulled Dam room 59 into the well and looked like gaps / void). */
            if ((P->r1 == ARK_LEDGE_ROOM && P->r2 == ARK_R_SHAFT1) ||
                (P->r1 == ARK_R_SHAFT1 && P->r2 == ARK_LEDGE_ROOM))
                s_portals[n].controlbytes2 = 0x40;   /* 64 auth: ledge eye, still short of mid-shaft */
            else if ((P->r1 == ARK_R_SHAFT1 && P->r2 == ARK_F_BASE + 13) ||
                     (P->r1 == ARK_F_BASE + 13 && P->r2 == ARK_R_SHAFT1))
                s_portals[n].controlbytes2 = 0xFF;   /* 255 auth: pull F13 from the ledge (~196) and mid-shaft */
            else
                s_portals[n].controlbytes2 = 0;
            n++; m++;
        }
    }
    s_nPortals = n;
    ptr_bgdata_room_fileposition_list = s_rooms;
    g_BgPortals = s_portals;
    g_MaxNumRooms = ARK_MAXROOM + 1;
    N.live = 1;
    printf(ARK ": Arkhangelsk live: %d rooms (Dam 1..%d, Facility %d..%d, Runway %d..%d, generated %d..%d), %d portals, %d stan tiles\n",
           ARK_MAXROOM, ARK_D_ROOMS, ARK_F_BASE + 1, ARK_F_BASE + ARK_F_ROOMS, ARK_R_BASE + 1, ARK_R_BASE + ARK_R_ROOMS, ARK_R_GEN0, ARK_MAXROOM, n, A.n);
}
s32 portArkPortalCount(void) { return N.live ? s_nPortals : 0; }

/* ------------------------------------------------------------------ bg.c room loaders */
const char *portArkRoomFile(s32 room)
{
    s32 lv;
    if (!N.live || !arkSrcRoom(room, &lv)) return NULL;
    return kBg[lv];
}
s32 portArkRoomData(s32 room, s32 kind, u8 *dst, s32 len, s32 *size)
{   /* generated rooms: vertex table (kind 0, swapped to host) / primary DL (kind 1) */
    const ArkRoom *R;
    s32 bytes, i, f;
    if (!N.live || kind > 1 || !(R = arkGRoom(room))) return 0;
    bytes = kind == 0 ? (s32)R->vtxBytes : (s32)R->dlBytes;
    if (len < bytes) { if (size) *size = -1; return 1; }
    memcpy(dst, kind == 0 ? R->vtx : R->dl, bytes);
    if (kind == 0) for (i = 0; i < bytes; i += 16) for (f = 0; f < 12; f += 2) { u8 t = dst[i + f]; dst[i + f] = dst[i + f + 1]; dst[i + f + 1] = t; }
    if (size) *size = bytes;
    return 1;
}
static s32 s_vfixed, s_wellLit;
s32 portArkVtxFixed(void) { return s_vfixed; }
s32 portArkRoomVtx(s32 room, u8 *dst, s32 len, s32 result)
{   /* Facility / Runway rooms: vertices (host order) moved into Dam's space: absolute -> T -> minus the new origin */
    s32 lv, i;
    (void)len;
    if (!N.live || !arkSrcRoom(room, &lv) || result <= 0) return result;
    if (room == ARK_F_BASE + 13) s_wellLit = 0;
    for (i = 0; i + 16 <= result; i += 16) {
        s16 *v = (s16 *)(dst + i); s32 o[3];
        s32 a0 = (s32)v[0] + (s32)N.sOrg[room][0], a1 = (s32)v[1] + (s32)N.sOrg[room][1], a2 = (s32)v[2] + (s32)N.sOrg[room][2], f;
        arkTi(lv, a0, a1, a2, o);
        for (f = 0; f < ARK_NVFIX; f++)    /* v0.2: Runway room 4's door hole widened / heightened to the Facility doorway */
            if (kArkVtxFix[f].room == room && kArkVtxFix[f].src[0] == a0 && kArkVtxFix[f].src[1] == a1 && kArkVtxFix[f].src[2] == a2) {
                o[0] = kArkVtxFix[f].host[0]; o[1] = kArkVtxFix[f].host[1]; o[2] = kArkVtxFix[f].host[2]; s_vfixed++;
            }
        v[0] = (s16)(o[0] - (s32)N.nOrg[room][0]); v[1] = (s16)(o[1] - (s32)N.nOrg[room][1]); v[2] = (s16)(o[2] - (s32)N.nOrg[room][2]);
        /* v0.2.9: the stock F13 well darkens towards the (now open) cap; its upper wall corners (y >= 657, the dark
         * bands) take the well's own lit blue, so shaft 1's blue -> moss-green tint starts on the same colour */
        if (room == ARK_F_BASE + 13 && (a0 == 72 || a0 == 200) && (a2 == -1218 || a2 == -1090) && a1 >= 657 && a1 <= 1042) {
            u8 *c = dst + i + 12;
            if (c[0] != ARK_SHAFT_BLUE_R || c[1] != ARK_SHAFT_BLUE_G || c[2] != ARK_SHAFT_BLUE_B) { c[0] = ARK_SHAFT_BLUE_R; c[1] = ARK_SHAFT_BLUE_G; c[2] = ARK_SHAFT_BLUE_B; s_wellLit++; }
        }
    }
    if (room == ARK_F_BASE + 13) printf(ARK ": F13 well: %d upper vertices lit (stock dark bands -> blue %d %d %d)\n", s_wellLit, ARK_SHAFT_BLUE_R, ARK_SHAFT_BLUE_G, ARK_SHAFT_BLUE_B);
    return result;
}
/* DL masks: stock triangles cut out (the platform's terrain patch, the vent cap, the Runway rock inside the Facility
 * hall); their remains are re-emitted in the new rooms. The stock DL must match its FNV, else it stays stock. */
static s32 s_masked[ARK_NMASKS];
s32 portArkMaskCount(s32 i) { return i >= 0 && i < ARK_NMASKS ? s_masked[i] : -1; }
s32 portArkNoTrim(void)
{   /* GE_ARK_NOTRIM=1: the Runway rock is left whole inside the Facility hall (no masks, no rock proxy) - comparison renders */
    static s32 v = -1;
    if (v < 0) { const char *e = getenv("GE_ARK_NOTRIM"); v = e && *e && *e != '0'; if (v) printf(ARK ": GE_ARK_NOTRIM: Runway rock untrimmed, no rock cap\n"); }
    return v;
}
static s32 arkMask(s32 room, s32 list, u8 *dst, s32 expanded)
{
    for (s32 m = 0; m < ARK_NMASKS; m++) {
        const ArkMask *M = &kArkMasks[m]; u32 h = 0x811c9dc5u; s32 i;
        if (M->room != room || M->list != list) continue;
        if (portArkPart(room) == SR_ && portArkNoTrim()) continue;
        if ((u32)expanded != M->len) { printf(ARK ": room %d DL %d bytes (want %u): mask skipped\n", room, expanded, M->len); return expanded; }
        for (i = 0; i < expanded; i++) h = (h ^ dst[i]) * 0x01000193u;
        if (h != M->fnv) { printf(ARK ": room %d DL differs from stock: mask skipped\n", room); return expanded; }
        for (i = 0; i < M->n; i++) {
            u8 *c = dst + M->slot[i][0]; s32 k = M->slot[i][1];
            u32 w0 = ((u32)c[0] << 24) | ((u32)c[1] << 16) | ((u32)c[2] << 8) | c[3], w1 = ((u32)c[4] << 24) | ((u32)c[5] << 16) | ((u32)c[6] << 8) | c[7];
            if (k < 4) { if ((w0 >> 24) != 0xb1) { printf(ARK ": room %d mask %d not a TRI4\n", room, i); return expanded; } w0 &= ~(0xfu << (k * 4)); w1 &= ~(0xffu << (k * 8)); }
            else { if ((w0 >> 24) != 0xbf) { printf(ARK ": room %d mask %d not a TRI1\n", room, i); return expanded; } w1 &= 0xff000000u; }
            c[0] = w0 >> 24; c[1] = w0 >> 16; c[2] = w0 >> 8; c[3] = w0; c[4] = w1 >> 24; c[5] = w1 >> 16; c[6] = w1 >> 8; c[7] = w1;
        }
        s_masked[m]++;
    }
    return expanded;
}
s32 portArkRoomGdl(s32 room, u8 *dst, s32 allocsize, s32 expanded)
{
    extern s32 facend_floor_room_gdl(s32 room, u8 *dl, s32 len);   /* finale 1.1: the upper-level film floor */
    (void)allocsize;
    if (!N.live || expanded <= 0) return expanded;
    expanded = arkMask(room, 0, dst, expanded);
    { extern s32 facend_p4geo_room_gdl(s32 room, u8 *dl, s32 len); expanded = facend_p4geo_room_gdl(room, dst, expanded); }   /* GM-23: the stock belt out of rooms 66 / 67 */
    return facend_floor_room_gdl(room, dst, expanded);
}
s32 portArkRoomSecGdl(s32 room, u8 *dst, s32 expanded) { return N.live && expanded > 0 ? arkMask(room, 1, dst, expanded) : expanded; }
/* a stock tile of the combined stan (src 1..3, stock index) / a generated one (src 4) */
StandTile *portArkTile(s32 src, s32 idx)
{
    u8 *p; s32 k;
    if (!N.live || src < 1 || src > 4 || idx < 0 || idx >= arkNTiles(src) || (k = A.idx[src][idx]) < 0) return NULL;
    p = s_stan + s_firstOff;
    for (s32 j = 0; j < k; j++) p += list_of_tilesizes[A.cnt[j]];
    return (StandTile *)p;
}
