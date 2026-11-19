/* bunker3 offline real-ROM regression. NOT the game: no SDL, no startup.
 * Production stan/BG/setup converters, the real stan finder/walker and pad
 * binder, the Bunker 3 hook at Bunker 2's real scale, the ROM room streams.
 * argv: stan, BG, setup, room pack (port/tools/bunker3/extract_rom.py). */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/port_bunker3.c"
extern int memcmp(const void *, const void *, size_t);
extern char *strstr(const char *, const char *);
#include "frametiming.h"
u32 g_PortHwWork[PORTHW_WORK_COUNT];
void portConLogf(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); }

stagesetup g_CurrentSetup;
s_room_info g_BgRoomInfo[400];
bg_room_data *ptr_bgdata_room_fileposition_list;
bg_portal_data_entry *g_BgPortals;
s32 g_MaxNumRooms;
struct player *g_CurrentPlayer;
f32 g_GlobalTimerDelta;
ALBank *g_musicSfxBufferPtr;
void *portAllocHigh(u32 n) { return calloc(1, n); }
static f32 padScale;
f32 get_room_data_float2(void) { return padScale; }
void ge_dbg_vec(const char *t, const f32 *v, s32 n) {}
char *tokenFind(s32 index, const char *str) { return NULL; }
void setCurrentRoom(s32 room) {}
static s32 tcache;
void portRoomCacheRoomFreed(s32 room) { tcache++; }
static s32 tlocked; s32 lvlGetControlsLockedFlag(void) { return tlocked; }
static s32 tplays, tstops, tvol = -1, tplaying, tpans; static u8 tsnd[64];
ALSoundState *sndPlaySfx(struct ALBankAlt_s *b, s16 id, ALSoundState *pending) {
    tplays++; tplaying = 1; if (pending) *(ALSoundState **)pending = (ALSoundState *)tsnd; return (ALSoundState *)tsnd; }
u8 sndGetPlayingState(ALSoundState *st) { return st == (ALSoundState *)tsnd && tplaying; }
void sndDeactivate(ALSoundState *st) { tplaying = 0; tstops++; }
void sndCreatePostEvent(ALSoundState *st, s16 ev, s32 v) { if (ev == AL_SNDP_VOL_EVT) tvol = v; }
void portSndApplyPan(ALSoundState *st, coord3d *pos) { tpans++; }
static PropRecord tbond; static struct player tplayer;
s32 sub_GAME_7F053894(coord3d *pos, f32 lo, f32 hi) {
    f32 dx = tbond.pos.x - pos->x, dy = tbond.pos.y - pos->y, dz = tbond.pos.z - pos->z, d = sqrtf(dx * dx + dy * dy + dz * dz);
    return d >= hi ? 0 : d <= lo ? 0x7fff : (s32)((hi - d) * 0x7fff / (hi - lo)); }

static s32 tplayers = 1; s32 getPlayerCount(void) { return tplayers; }
static s32 tdestroyed; s32 objGetDestroyedLevel(ObjectRecord *o) { return o->model == (Model *)&tdestroyed; }
void osSyncPrintf(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); }
extern void init_path_table_links(void);
extern s32 waypointFindRoute(waypoint *frompoint, waypoint *topoint, waypoint **arr, s32 arrlen);
static void check(s32 ok, const char *why) { if (!ok) { fprintf(stderr, "FAIL: %s\n", why); printf("FAIL: %s\n", why); exit(1); } }
extern s32 init_pathtable_something(PadRecord *, char *, StandTile **);
extern s32 romfileSetupConvert(u8 *, u32, const char *, const u8 *);
extern s32 romfileStanConvert(u8 *, u32, const char *, const u8 *);
extern s32 romfileBgConvert(u8 *, u32, const char *);
extern StandTile *firststaninroom[139];
extern StandTile *standTileStart;
static void *readFile(const char *path, u32 *size) {
    FILE *f = fopen(path, "rb"); check(f != NULL, "input file");
    fseek(f, 0, SEEK_END); *size = ftell(f); rewind(f);
    void *p = malloc(*size + 16); check(fread(p, 1, *size, f) == *size, "input read"); fclose(f); return p;
}
/* ------------------------------------------------ setup pads */
static stagesetup romSetup;
#define TMAXPADS 400
static PadRecord scaledPads[TMAXPADS + 1];
static s32 npads;
static void scaleSetup(void) {
    g_CurrentSetup = romSetup;
    for (npads = 0; romSetup.pads[npads].plink && npads < TMAXPADS; npads++);
    memset(scaledPads, 0, sizeof scaledPads);
    memcpy(scaledPads, romSetup.pads, npads * sizeof(PadRecord));
    for (s32 i = 0; i < npads; i++) for (s32 j = 0; j < 3; j++) scaledPads[i].pos.f[j] *= padScale;
    g_CurrentSetup.pads = scaledPads;
}
static StandTile *floorAt(const coord3d *p, s32 room) {
    u8 r[2] = { room, 0xff }; coord3d q = *p; return stanFindTileBelowPos(&q, room < 0 ? NULL : r, NULL);
}
static StandTile *floorBG(f32 x, f32 y, f32 z, s32 room) {
    coord3d p = { .x = x * padScale, .y = y * padScale, .z = z * padScale }; return floorAt(&p, room);
}
/* ------------------------------------------------ room pack (ROM streams, big-endian) */
typedef struct { u32 room, nv, np, ns; u8 *v, *p, *s; } TRoom;
static TRoom trooms[200]; static s32 ntrooms;
static u32 be32(const u8 *b) { return (b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3]; }
static void loadPack(const char *path) {
    u32 sz; u8 *d = readFile(path, &sz), *p = d + 8;
    check(!memcmp(d, "RPK1", 4), "room pack magic");
    ntrooms = be32(d + 4);
    for (s32 i = 0; i < ntrooms; i++) {
        TRoom *r = &trooms[i]; r->room = be32(p); r->nv = be32(p + 4); r->np = be32(p + 8); r->ns = be32(p + 12); p += 16;
        r->v = p; p += r->nv; r->p = p; p += r->np; r->s = p; p += r->ns;
    }
}
static TRoom *troom(s32 room) { for (s32 i = 0; i < ntrooms; i++) if ((s32)trooms[i].room == room) return &trooms[i]; return NULL; }
/* DL walker: loads in range, TRI indices loaded, state ops whitelisted, ends b8 */
static s32 walkDl(const u8 *dl, u32 size, u32 vtxbytes, const char *name, s32 *ntri) {
    s32 loaded[16] = { 0 }; u32 o, tris = 0;
    for (o = 0; o + 8 <= size; o += 8) {
        u32 w0 = be32(dl + o), w1 = be32(dl + o + 4), op = w0 >> 24;
        if (op == 0x04) { u32 n = ((w0 >> 20) & 15) + 1, idx = (w0 >> 16) & 15, off = w1 & 0xffffff;
            if (!((w1 >> 24) == 0x0e && (w0 & 0xffff) == n * 16 && idx + n <= 16 && off % 16 == 0 && off + n * 16 <= vtxbytes)) { printf("bad G_VTX %s @%u\n", name, o); return 0; }
            for (u32 i = 0; i < n; i++) loaded[idx + i] = 1; }
        else if (op == 0xb1) { for (s32 k = 0; k < 4; k++) { s32 a = (w1 >> (k * 8 + 4)) & 15, b = (w1 >> (k * 8)) & 15, c = (w0 >> (k * 4)) & 15;
            if (!(a | b | c)) continue; if (!(loaded[a] && loaded[b] && loaded[c])) { printf("tri not loaded %s @%u\n", name, o); return 0; } tris++; } }
        else if (op == 0xbf) { s32 a = ((w1 >> 16) & 255) / 10, b = ((w1 >> 8) & 255) / 10, c = (w1 & 255) / 10; if (w1 & 0xffffff) { if (!(loaded[a] && loaded[b] && loaded[c])) return 0; tris++; } }
        else if (op == 0xb8) { if (ntri) *ntri = tris; return o + 8; }
        else if (!(op == 0xe7 || op == 0xba || op == 0xb9 || op == 0xfc || op == 0xbb || op == 0xb7 || op == 0xb6 || op == 0xfb || op == 0xc0 || op == 0xfd || op == 0xf5 || op == 0xf2 || op == 0xf0 || op == 0xf3 || op == 0xe6 || op == 0xe8 || op == 0xf4 || op == 0xe5 || op == 0xfa || op == 0xf8 || op == 0xf7)) { printf("op %02x in %s @%u\n", op, name, o); return 0; }
    }
    printf("no ENDDL in %s\n", name); return 0;
}
/* the loader path of one stock room: vtx (host swap + hook), primary, secondary */
static u8 tbuf[1 << 20];
static s32 loadStock(s32 room, s32 *vbytes, s32 *pbytes, s32 *sbytes, u8 **pri, u8 **sec) {
    TRoom *r = troom(room); s32 res, i, f;
    check(r != NULL, "room in pack");
    memset(tbuf, 0, sizeof tbuf);
    memcpy(tbuf, r->v, r->nv);
    for (i = 0; i < (s32)r->nv; i += 16) for (f = 0; f < 12; f += 2) { u8 t = tbuf[i + f]; tbuf[i + f] = tbuf[i + f + 1]; tbuf[i + f + 1] = t; }
    res = portBunker3RoomVtx(room, tbuf, sizeof tbuf, r->nv); *vbytes = res;
    *pri = tbuf + 0x40000; memcpy(*pri, r->p, r->np);
    *pbytes = portBunker3RoomGdl(room, *pri, 0x40000, r->np);
    *sec = tbuf + 0x80000; memcpy(*sec, r->s, r->ns);
    *sbytes = r->ns ? portBunker3RoomSecGdl(room, *sec, r->ns) : 0;
    return res;
}
/* BFS over the live stan links from one tile; returns tiles reached */
static u8 tseen[1 << 17];
static s32 bfs(StandTile *start, s32 *roomsHit) {
    static StandTile *q[1 << 15]; s32 h = 0, t = 0, n = 0;
    memset(tseen, 0, sizeof tseen);
    q[t++] = start; tseen[((u8 *)start - (u8 *)standTileStart) / 8] = 1;
    while (h < t) {
        StandTile *c = q[h++]; s32 np = STAN_PTCOUNT(c->tail.half); n++;
        if (roomsHit) roomsHit[c->room] = 1;
        for (s32 e = 0; e < np; e++) {
            u32 l = c->points[e].link; StandTile *o;
            if (!(l >> 4)) continue;
            o = (StandTile *)((u8 *)standTileStart + (l << 3));
            if (tseen[((u8 *)o - (u8 *)standTileStart) / 8]) continue;
            tseen[((u8 *)o - (u8 *)standTileStart) / 8] = 1; q[t++] = o;
        }
    }
    return n;
}
static s32 linksReciprocal(void) {   /* every link of the live stan points back */
    s32 bad = 0, n = 0;
    for (StandTile *t = stan_prefix->ptr_firstroom; *(u32 *)t; t = (StandTile *)((u8 *)t + b3TileSize(t))) {
        s32 np = STAN_PTCOUNT(t->tail.half);
        for (s32 e = 0; e < np; e++) {
            u32 l = t->points[e].link; StandTile *o; s32 back = 0;
            if (!(l >> 4)) continue;
            o = (StandTile *)((u8 *)standTileStart + (l << 3)); n++;
            for (s32 m = 0; m < STAN_PTCOUNT(o->tail.half); m++)
                if ((StandTile *)((u8 *)standTileStart + (o->points[m].link << 3)) == t) back = 1;
            if (!back) bad++;
        }
    }
    printf("live stan links: %d, non-reciprocal: %d\n", n, bad);
    return bad;
}

static s32 bfsInRoom(StandTile *start, s32 room, StandTile *target) {   /* flood over stan links inside one room */
    static StandTile *q[1 << 15]; s32 h = 0, t = 0;
    memset(tseen, 0, sizeof tseen);
    q[t++] = start; tseen[((u8 *)start - (u8 *)standTileStart) / 8] = 1;
    while (h < t) {
        StandTile *c = q[h++]; s32 np = STAN_PTCOUNT(c->tail.half);
        if (c == target) return 1;
        for (s32 e = 0; e < np; e++) {
            u32 l = c->points[e].link; StandTile *o;
            if (!(l >> 4)) continue;
            o = (StandTile *)((u8 *)standTileStart + (l << 3));
            if (o->room != room || tseen[((u8 *)o - (u8 *)standTileStart) / 8]) continue;
            tseen[((u8 *)o - (u8 *)standTileStart) / 8] = 1; q[t++] = o;
        }
    }
    return 0;
}
/* vent shafts: every grating opening is crossed by the real walker (room -> shaft); each shaft room has
 * disjoint parts (ducts of one level, split by the corridors): every part, found by a flood fill over
 * the shaft's own floor, joins at least 2 openings (no dead-end bubble). Crawl height: duct 110 BG over
 * the 100 BG opening (port_bunker3_geo.h carries no heights; layout/checks.py checks the ceilings). */
static void testShafts(void) {
    s32 crossings = 0, parts = 0;
    for (s32 k = 0; k < B3_NSHAFTS; k++) {
        s32 sh = kB3ShaftRooms[k], n = 0; StandTile *first = NULL; StandTile *op[B3_NGRATES]; s32 comp[B3_NGRATES], ncomp = 0;
        (void)first;
        for (s32 i = 0; i < B3_NGRATES; i++) {
            const B3Grate *g = &kB3Grates[i];
            if (g->ra != sh && g->rb != sh) continue;
            s32 room = g->ra == sh ? g->rb : g->ra; n++;
            f32 nx = g->up[2], nz = -g->up[0], fy = g->p[1] - g->h / 2 + 10.0f;   /* normal of the opening */
            if (!floorBG(g->p[0] + nx * 30, fy, g->p[2] + nz * 30, sh)) nx = -nx, nz = -nz;
            /* sample points 30 BG either side of the opening, nudged off shared tile edges (the finder is not edge-inclusive) */
            f32 sx = 0, sz = 0, rx = 0, rz = 0; StandTile *ts = NULL, *tr = NULL;
            for (s32 k2 = 0; k2 < 5 && !(ts && tr); k2++) {
                f32 dz = (f32)(k2 == 0 ? 0 : k2 == 1 ? 3 : k2 == 2 ? -3 : k2 == 3 ? 6 : -6);
                sx = g->p[0] + nx * 30 + nz * dz; sz = g->p[2] + nz * 30 + nx * dz; rx = g->p[0] - nx * 30 + nz * dz; rz = g->p[2] - nz * 30 + nx * dz;
                ts = floorBG(sx, fy, sz, sh); tr = floorBG(rx, fy, rz, room);
                if (!(ts && ts->room == sh && tr && tr->room == room)) ts = tr = NULL;
            }
            if (!(ts && tr)) printf("grate %d shaft %d room %d at (%.0f,%.0f,%.0f): no floor on one side\n", i, sh, room, g->p[0], g->p[1], g->p[2]);
            check(ts && tr, "floor on both sides of the grating");
            StandTile *t = tr;
            check(walkTilesBetweenPoints_NoCallback(&t, rx * padScale, rz * padScale, sx * padScale, sz * padScale) && t->room == sh, "real walker through the grating opening");
            crossings++;
            op[n - 1] = ts; comp[n - 1] = -1;
            for (s32 j = 0; j < n - 1 && comp[n - 1] < 0; j++) if (op[j] && ts && bfsInRoom(op[j], sh, ts)) comp[n - 1] = comp[j];
            if (comp[n - 1] < 0) comp[n - 1] = ncomp++;
        }
        for (s32 c = 0; c < ncomp; c++) { s32 m = 0; for (s32 j = 0; j < n; j++) m += comp[j] == c;
            if (m < 2) printf("shaft room %d part %d: only %d opening(s)\n", sh, c, m);
            check(m >= 2, "every shaft part joins at least 2 openings"); }
        parts += ncomp;
        check(n >= 2, "every shaft has an entry and an exit grating");
    }
    printf("PASS shafts: %d vent shaft rooms, %d parts, %d grating openings crossed by the real walker, every part joins >= 2 openings\n", B3_NSHAFTS, parts, crossings);
}
/* ------------------------------------------------ setup hook: doors, waypoints, stealth props */
static BoundPadRecord scaledBPads[TMAXPADS + 1]; static s32 nbpads;
static waypoint *romWp; static waygroup *romGrp; static s32 nromWp, nromGrp;
static void stockSetupState(void) {   /* g_CurrentSetup as proplvreset2 leaves it before the port setup hooks */
    g_CurrentSetup = romSetup; g_CurrentSetup.pads = scaledPads;
    for (nbpads = 0; romSetup.boundpads[nbpads].plink && nbpads < TMAXPADS; nbpads++);
    memset(scaledBPads, 0, sizeof scaledBPads); memcpy(scaledBPads, romSetup.boundpads, nbpads * sizeof(BoundPadRecord));
    for (s32 i = 0; i < nbpads; i++) { for (s32 j = 0; j < 3; j++) scaledBPads[i].pos.f[j] *= padScale;
        for (s32 j = 0; j < 6; j++) (&scaledBPads[i].bbox.xmin)[j] *= padScale;
        init_pathtable_something((PadRecord *)&scaledBPads[i], scaledBPads[i].plink, &scaledBPads[i].stan); }
    g_CurrentSetup.boundpads = scaledBPads;
    for (s32 i = 0; i < nromWp; i++) romWp[i].dist = 0;   /* groupNum as in the file (the ROM setup carries them) */
    g_CurrentSetup.pathwaypoints = romWp; g_CurrentSetup.waypointgroups = romGrp;
}
static s32 isShaft(s32 room) { for (s32 i = 0; i < B3_NSHAFTS; i++) if (kB3ShaftRooms[i] == room) return 1; return 0; }
static u32 sdefs[0x8000]; static s32 sdefWords;
static s32 defWords(PropDefHeaderRecord *p) { s32 w = 0; while (((PropDefHeaderRecord *)((u32 *)p + w))->type != PROPDEF_END) w += sizepropdef((PropDefHeaderRecord *)((u32 *)p + w)); return w; }
static void testSetup(void) {
    stockSetupState();
    sdefWords = defWords(romSetup.propDefs); memcpy(sdefs, romSetup.propDefs, (sdefWords + 1) * 4);
    PadRecord *p0 = g_CurrentSetup.pads; BoundPadRecord *b0 = g_CurrentSetup.boundpads;
    /* multiplayer: doors and waypoints only, no stealth props */
    { s32 d_; tplayers = 2; portBunker3Setup(); tplayers = 1;
      check(portBunker3SetupLive() && portBunker3StealthCount(PROPDEF_CCTV, &d_) == 0 && portBunker3StealthCount(PROPDEF_ALARM, &d_) == 0, "multiplayer: doors only, no stealth props");
      s32 nbm = 0; while (g_CurrentSetup.boundpads[nbm].plink) nbm++;
      check(nbm == nbpads + B3_NLEAVES + B3_NHIDDEN, "multiplayer: only the door leaf + hidden wall bound pads added");
      check(portBunker3AlarmPad(0) == -1 && portBunker3CamPad(0) == -1 && portBunker3GratePad(0) == -1 && portBunker3WaypointPad(0) >= 0, "multiplayer: no camera / alarm / grating ids");
      puts("PASS multiplayer: doors + waypoints live, 0 cameras / alarms / gratings"); }
    stockSetupState(); p0 = g_CurrentSetup.pads; b0 = g_CurrentSetup.boundpads;
    puts("EXPECTED-ERRORS-BEGIN"); fflush(stdout);
    { s32 w = kB3StockLinks[0].stockPad; f32 keep = scaledPads[w].pos.x; scaledPads[w].pos.x += 30;
      portBunker3Setup(); scaledPads[w].pos.x = keep; check(!portBunker3SetupLive() && g_CurrentSetup.pads == p0 && g_CurrentSetup.pathwaypoints == romWp, "moved stock waypoint pad: setup unchanged"); }
    { PropDefHeaderRecord *h; for (h = romSetup.propDefs; h->type != PROPDEF_END; h = (PropDefHeaderRecord *)((u32 *)h + sizepropdef(h))) if (h->type == PROPDEF_DOOR) ((DoorRecord *)h)->obj ^= 0x4000;
      portBunker3Setup(); check(!portBunker3SetupLive() && g_CurrentSetup.propDefs == romSetup.propDefs, "no door template: setup unchanged");
      memcpy(romSetup.propDefs, sdefs, (sdefWords + 1) * 4); }
    { static waypoint none[1] = { { -1, NULL, 0, 0 } };   /* the MP setup (Ump_setupsevbZ) has no waypoints */
      stockSetupState(); g_CurrentSetup.pathwaypoints = none; tplayers = 2; portBunker3Setup(); tplayers = 1;
      check(!portBunker3SetupLive() && g_CurrentSetup.pads == p0 && g_CurrentSetup.pathwaypoints == none, "MP setup without waypoints: setup unchanged"); }
    puts("EXPECTED-ERRORS-END");
    (void)b0; stockSetupState();
    portBunker3Setup(); check(portBunker3SetupLive(), "setup hook live");
    stagesetup *S = &g_CurrentSetup;
    /* all difficulties: no appended record carries a "don't load on Agent/Secret/00/007" bit */
    { s32 nrec = 0, bad = 0; PropDefHeaderRecord *h = (PropDefHeaderRecord *)((u32 *)S->propDefs + sdefWords);
      for (; h->type != PROPDEF_END; h = (PropDefHeaderRecord *)((u32 *)h + sizepropdef(h))) {
          nrec++; for (s32 d = DIFFICULTY_AGENT; d <= DIFFICULTY_007; d++) bad += (((ObjectRecord *)h)->flags2 & (1u << (d + 4))) != 0; }
      check(nrec == B3_NLEAVES + B3_NHIDDEN + B3_NCAMS + B3_NALARMS + B3_NGRATES && !bad, "every Bunker 3 record loads on Agent, Secret Agent, 00 Agent and 007");
      printf("PASS difficulties: %d appended records, none skipped on any of the 4 difficulties\n", nrec); }
    /* stock data unchanged and first */
    check(!memcmp(S->pads, scaledPads, npads * sizeof(PadRecord)), "stock pads unchanged");
    check(!memcmp(S->boundpads, scaledBPads, nbpads * sizeof(BoundPadRecord)), "stock bound pads unchanged");
    check(!memcmp(S->propDefs, sdefs, sdefWords * 4), "stock propdefs unchanged (ours appended)");
    s32 np = 0, nb = 0, nw = 0, ng = 0; while (S->pads[np].plink) np++; while (S->boundpads[nb].plink) nb++;
    while (S->pathwaypoints[nw].padID >= 0) nw++; while (S->waypointgroups[ng].neighbours) ng++;
    check(np == npads + B3_NWPADS + B3_NCAMS + B3_NXPADS + B3_NSITPADS && nb == nbpads + B3_NLEAVES + B3_NHIDDEN + B3_NCAMS + B3_NALARMS + B3_NGRATES, "pad counts");
    check(nw == nromWp + B3_NWPADS && ng == nromGrp + B3_NGROUPS, "waypoint / waygroup counts");
    for (s32 i = 0; i < nromWp; i++) { check(S->pathwaypoints[i].padID == romWp[i].padID, "stock waypoint pad kept");
        s32 m; for (m = 0; romWp[i].neighbours[m] >= 0; m++) check(S->pathwaypoints[i].neighbours[m] == romWp[i].neighbours[m], "stock neighbours kept (ours only appended)"); }
    printf("PASS setup: %d pads (+%d), %d bound pads (+%d), %d waypoints (+%d), %d halls (+%d); stock records byte-identical\n", np, np - npads, nb, nb - nbpads, nw, nw - nromWp, ng, ng - nromGrp);
    /* doors: our records, stock fields, both leaves on the floor, the opening clear when open */
    { s32 nd = 0, k = 0, nh = 0, nsingle = 0; PropDefHeaderRecord *h; DoorRecord *tpl = NULL;
      for (h = S->propDefs; h->type != PROPDEF_END; h = (PropDefHeaderRecord *)((u32 *)h + sizepropdef(h))) {
        if (h->type != PROPDEF_DOOR) continue;
        DoorRecord *d = (DoorRecord *)h;
        if (!tpl && d->obj == B3_TPL_OBJ && d->linkedDoorOffset == 1) tpl = d;
        if (d->pad < nbpads) continue;
        if (d->obj == B3_HIDDEN_OBJ) {   /* hidden wall: the template leaf record, own model, unlinked, on its bound pad */
            check(tpl && d->doorType == tpl->doorType && d->flags == tpl->flags && *(s32 *)&d->maxFrac == *(s32 *)&tpl->maxFrac && d->keyflags == 0 &&
                  d->linkedDoorOffset == 0 && !(d->flags2 & 0xf0) && d->pad == portBunker3HiddenPad(nh) - 10000 && S->boundpads[d->pad].stan, "hidden wall = stock sliding leaf, PROP_ARCHSECDOOR1, own bound pad");
            nh++; continue;
        }
        nd++;
        check(d->obj == tpl->obj && d->doorType == tpl->doorType && d->flags == tpl->flags && d->flags2 == tpl->flags2 && *(s32 *)&d->maxFrac == *(s32 *)&tpl->maxFrac &&
              *(s32 *)&d->maxSpeed == *(s32 *)&tpl->maxSpeed && d->autoCloseFrames == tpl->autoCloseFrames && d->keyflags == 0, "door = stock template (behaviour)");
        check(!(d->flags2 & 0xf0), "door on every difficulty");
        if (d->linkedDoorOffset) {
            DoorRecord *e = (DoorRecord *)((u32 *)h + sizepropdef(h) * d->linkedDoorOffset);
            check(e->type == PROPDEF_DOOR && e->linkedDoorOffset == -d->linkedDoorOffset, "door leaves linked as the stock pairs");
        } else nsingle++;
        BoundPadRecord *bp = &S->boundpads[d->pad]; check(bp->stan != NULL, "door leaf bound to the floor");
        k++;
      }
      { s32 n1 = 0, n2 = 0; for (s32 i = 0; i < B3_NDOORS; i++) { n1 += kB3Doors[i].nleaf == 1; n2 += kB3Doors[i].nleaf == 2; }
        check(nd == B3_NLEAVES && nd == 2 * n2 + n1 && nsingle == n1, "door leaves per frame: stock pairs + unlinked single leaves"); }
      check(nh == B3_NHIDDEN, "one moving wall per hidden opening");
      /* hidden walls: the real walker through the opening (floor 45 BG either side), leaf bbox = the whole opening */
      for (s32 i = 0; i < B3_NHIDDEN; i++) {
        const B3Hidden *H = &kB3Hidden[i]; f32 ux = H->up[0], uz = H->up[2], nx = uz, nz = -ux, cu = (H->box[2] + H->box[3]) * 0.5f;
        f32 cx = H->p[0] + ux * (cu + 7.3f), cz = H->p[2] + uz * (cu + 7.3f), fy = H->p[1] + H->box[4] + 5.0f;
        StandTile *ta = floorBG(cx - nx * 45, fy, cz - nz * 45, -1), *tb = floorBG(cx + nx * 45, fy, cz + nz * 45, -1);
        if (!(ta && tb && ta->room != tb->room)) printf("hidden %d at (%.0f,%.0f,%.0f): side a %d side b %d\n", i, cx, fy, cz, ta ? ta->room : -1, tb ? tb->room : -1);
        check(ta && tb && ta->room != tb->room, "floor in both rooms of a hidden wall");
        StandTile *t = ta;
        check(t && walkTilesBetweenPoints_NoCallback(&t, (cx - nx * 45) * padScale, (cz - nz * 45) * padScale, (cx + nx * 45) * padScale, (cz + nz * 45) * padScale) && tb && t->room == tb->room, "real walker through the hidden wall opening");
        check(H->box[3] - H->box[2] >= 119.0f && H->box[5] - H->box[4] >= 137.0f, "moving wall covers the opening");
      }
      printf("PASS hidden walls: %d PROP_ARCHSECDOOR1 leaves on the stock sliding-door record, walked through by the real walker\n", nh);
      /* open: each leaf slides maxFrac of its width along -up; the gap must hold the walked line (+-14 BG) */
      f32 frac = *(s32 *)&tpl->maxFrac / 65536.0f, minGap = 1e9f;
      s32 ncut = 0, nwalk = 0;
      for (s32 i = 0; i < B3_NDOORS; i++) {
        const B3Door *D_ = &kB3Doors[i];
        const B3WPad *pa = &kB3WPads[2 * i], *pb = &kB3WPads[2 * i + 1];
        s32 ax = fabsf(pa->p[0] - pb->p[0]) > fabsf(pa->p[2] - pb->p[2]) ? 2 : 0;   /* the side pads cross the wall plane: ax = along the wall */
        s32 pl = 2 - ax; f32 lw = kB3LeafBox[3] - kB3LeafBox[2], o0, o1, plane;
        if (D_->nleaf == 2) {
            check(D_->up[0][ax] != 0, "leaf up along the wall");
            f32 out0 = D_->leaf[0][ax] + D_->up[0][ax] * kB3LeafBox[2], out1 = D_->leaf[1][ax] + D_->up[1][ax] * kB3LeafBox[2];   /* jamb edges */
            f32 in0 = D_->leaf[0][ax] + D_->up[0][ax] * kB3LeafBox[3], in1 = D_->leaf[1][ax] + D_->up[1][ax] * kB3LeafBox[3];     /* meeting edges */
            check(D_->up[0][ax] == -D_->up[1][ax] && fabsf(in0 - in1) < 1.0f && fabsf(fabsf(out0 - out1) - 2 * lw) < 1.0f, "closed leaves fill the frame");
            o0 = in0 - D_->up[0][ax] * lw * frac; o1 = in1 - D_->up[1][ax] * lw * frac;   /* open: slid maxFrac towards the jambs */
            plane = D_->leaf[0][pl];
        } else if (D_->nleaf == 1) {   /* one leaf exactly over the narrowed opening; open: slid maxFrac towards its jamb */
            ncut++;
            check(D_->up[0][ax] != 0, "leaf up along the wall");
            f32 jamb = D_->leaf[0][ax] + D_->up[0][ax] * kB3LeafBox[2], edge = D_->leaf[0][ax] + D_->up[0][ax] * kB3LeafBox[3];
            check(fabsf((jamb < edge ? jamb : edge) - D_->span[0]) < 1.0f && fabsf((jamb > edge ? jamb : edge) - D_->span[1]) < 1.0f, "single leaf fills the narrowed opening");
            o0 = edge - D_->up[0][ax] * lw * frac;                 /* open leaf edge */
            o1 = (jamb < edge) ? D_->span[1] : D_->span[0];         /* the far jamb */
            plane = D_->leaf[0][pl];
        } else {   /* doorway: the whole opening */
            ncut++;
            o0 = D_->span[0]; o1 = D_->span[1]; plane = (pa->p[pl] + pb->p[pl]) * 0.5f;
        }
        f32 gap = fabsf(o0 - o1);
        if (gap < minGap) minGap = gap;
        /* the side pads' link (walked by the real walker below) crosses the frame inside the open gap */
        check(pa->role == 0 && pb->role == 0 && (pa->p[pl] - plane) * (pb->p[pl] - plane) < 0, "door side pads on both sides of the frame");
        f32 t = (plane - pa->p[pl]) / (pb->p[pl] - pa->p[pl]), cross = pa->p[ax] + t * (pb->p[ax] - pa->p[ax]);
        if (!(cross >= (o0 < o1 ? o0 : o1) + 14.0f && cross <= (o0 > o1 ? o0 : o1) - 14.0f)) printf("door %d: cross %.1f gap %.1f..%.1f pads (%.0f,%.0f) (%.0f,%.0f)\n", i, cross, o0, o1, pa->p[0], pa->p[2], pb->p[0], pb->p[2]);
        check(cross >= (o0 < o1 ? o0 : o1) + 14.0f && cross <= (o0 > o1 ? o0 : o1) - 14.0f, "side pad link inside the open door gap");
        /* real walker straight through the open gap: middle of the gap, from the depth of one side pad to the other's */
        { f32 m = (o0 + o1) * 0.5f + 0.7f, A[3], B_[3]; A[ax] = B_[ax] = m; A[pl] = pa->p[pl]; B_[pl] = pb->p[pl];
          f32 fy = pa->p[1] + 5.0f; StandTile *ta = floorBG(A[0], fy, A[2], -1), *tb = floorBG(B_[0], pb->p[1] + 5.0f, B_[2], -1), *t = ta;
          s32 ok = ta && tb && ta->room != tb->room && walkTilesBetweenPoints_NoCallback(&t, A[0] * padScale, A[2] * padScale, B_[0] * padScale, B_[2] * padScale) && t->room == tb->room;
          if (!ok) printf("door %d (%d leaves): no walk through the gap at %.0f (ax %d plane %.0f y %.0f): side a %d side b %d\n", i, D_->nleaf, m, ax, plane, fy, ta ? ta->room : -1, tb ? tb->room : -1);
          check(ok, "real walker through the open door gap"); nwalk++; }
      }
      /* gap: Bond's collision radius is 30 world (bondview2.c), guards 20: 2 x 30 world + the walked line margin */
      check(minGap >= 2 * 30.0f * 0.53931433f + 10.0f, "open door gap wide enough for Bond");
      printf("PASS doors: %d frames, %d PROP_SEV_DOOR4_WIND leaves (%d cut frames: %d single, %d doorways), stock behaviour, all difficulties; open gap >= %.0f BG; real walker through all %d gaps\n",
             B3_NDOORS, nd, ncut, nsingle, ncut - nsingle, minGap, nwalk); }
    /* waypoint graph: the real init_path_table_links (hangs on any error -> test.sh timeout) */
    puts("init_path_table_links ..."); init_path_table_links(); puts("init_path_table_links returned");
    for (s32 i = 0; i < nw; i++) check(S->pathwaypoints[i].groupNum >= 0, "every waypoint in a hall");
    s32 walked = 0, routes = 0, doorsThrough = 0;
    for (s32 i = nromWp; i < nw; i++) {
        waypoint *a = &S->pathwaypoints[i]; PadRecord *pa = &S->pads[a->padID];
        check(!isShaft(pa->stan->room), "no waypoint inside a vent shaft");
        for (s32 m = 0; a->neighbours[m] >= 0; m++) {
            waypoint *b = &S->pathwaypoints[a->neighbours[m]]; PadRecord *pb = &S->pads[b->padID]; StandTile *t = pa->stan;
            check(walkTilesBetweenPoints_NoCallback(&t, pa->pos.x, pa->pos.z, pb->pos.x, pb->pos.z) && t->room == pb->stan->room, "real walker along every waypoint link");
            walked++;
        }
    }
    for (s32 i = 0; i < B3_NWPADS; i++) {   /* the real route finder from stock waypoint 0 to each of ours */
        static waypoint *arr[600]; s32 n = waypointFindRoute(&S->pathwaypoints[0], &S->pathwaypoints[nromWp + i], arr, 600);
        check(n >= 2 && arr[n - 1] == NULL && arr[n - 2] == &S->pathwaypoints[nromWp + i], "route from stock waypoint 0 (real waypointFindRoute)");
        for (s32 k = 0; k + 1 < n - 1; k++) {   /* every step of the route is a waypoint link */
            s32 m, hit = 0, to = (s32)(arr[k + 1] - S->pathwaypoints);
            for (m = 0; arr[k]->neighbours[m] >= 0; m++) hit |= arr[k]->neighbours[m] == to;
            check(hit, "route steps along waypoint links");
        }
        routes++;
    }
    for (s32 i = 0; i < B3_NWPADS; i++) if (kB3WPads[i].role == 0) {   /* door side pad: its partner across the frame is a neighbour */
        s32 m, ok = 0; waypoint *a = &S->pathwaypoints[nromWp + i];
        for (m = 0; a->neighbours[m] >= 0; m++) { waypoint *b = &S->pathwaypoints[a->neighbours[m]];
            ok |= S->pads[b->padID].stan->room != S->pads[a->padID].stan->room; }
        check(ok, "door side pad linked through its door"); doorsThrough++;
    }
    printf("PASS waypoints: real init_path_table_links ok, %d links walked by the real walker, %d routes from stock waypoint 0 (real waypointFindRoute), %d door-side pads linked through, none in the %d shafts\n", walked, routes, doorsThrough, B3_NSHAFTS);
    /* stealth props, counted live */
    { s32 d0, nc = portBunker3StealthCount(PROPDEF_CCTV, &d0), da, na = portBunker3StealthCount(PROPDEF_ALARM, &da), ng_ = 0;
      check(nc == B3_NCAMS && d0 == 0 && na == B3_NALARMS && da == 0, "stealth counts live");
      PropDefHeaderRecord *h; for (h = S->propDefs; h->type != PROPDEF_END; h = (PropDefHeaderRecord *)((u32 *)h + sizepropdef(h))) {
        ObjectRecord *o = (ObjectRecord *)h;
        if (h->type == PROPDEF_PROP && o->obj == PROP_HATCHSEVX) { ng_++; check(o->pad >= 10000 && S->boundpads[o->pad - 10000].stan && !(o->flags & PROPFLAG_INVINCIBLE), "grating on its bound pad, shootable"); }
        if (h->type == PROPDEF_CCTV && o->pad - 10000 >= nbpads) { CCTVRecord *c = (CCTVRecord *)h; check(c->lookpad >= npads && c->lookpad < np && S->boundpads[c->pad - 10000].stan, "camera mount + target pad");
            check(*(s32 *)&c->unkCC == 0x1555 && *(s32 *)&c->unkD0 == -0x1555 && *(s32 *)&c->unkE8 < 0, "camera = stock +-30 deg sweep, no range limit (as stealth.py)"); }
        if (h->type == PROPDEF_ALARM) check(o->obj == PROP_ALARM2 && S->boundpads[o->pad - 10000].stan, "alarm on its bound pad");
      }
      check(ng_ == B3_NGRATES, "one grating per shaft opening");
      for (h = S->propDefs; h->type != PROPDEF_END; h = (PropDefHeaderRecord *)((u32 *)h + sizepropdef(h))) if (h->type == PROPDEF_CCTV && ((ObjectRecord *)h)->pad - 10000 >= nbpads) { ((ObjectRecord *)h)->model = (Model *)&tdestroyed; break; }
      portBunker3StealthCount(PROPDEF_CCTV, &d0); check(d0 == 1, "destroyed camera counted live");
      printf("PASS stealth props: %d cameras, %d alarms, %d vent gratings; counts read live (1 destroyed -> %d)\n", nc, na, ng_, d0); }
    /* ---- names for the NPC bot: every name resolves to a live id that is what its table says */
    { s32 nwp = 0, nx = 0, np2 = 0, bad = 0;
      for (s32 i = 0; i < B3_NNAMES; i++) {
          const B3Name *n = &kB3Names[i]; s32 id = portBunker3PadByName(n->name), w = portBunker3WaypointByName(n->name);
          for (s32 j = 0; j < i; j++) bad += b3StrEq(kB3Names[j].name, n->name);
          if (n->kind == 0) { nwp++;
              check(id == npads + n->idx && w == nromWp + n->idx && S->pathwaypoints[w].padID == id, "name -> waypoint pad / id");
              PadRecord *pd = &S->pads[id]; check(pd->stan && pd->stan->room == kB3WPads[n->idx].room, "named waypoint pad on its room floor"); }
          else if (n->kind == 1) { nx++;
              check(id == npads + B3_NWPADS + B3_NCAMS + n->idx && w == -1, "name -> plain pad");
              PadRecord *pd = &S->pads[id]; check(pd->stan && pd->stan->room == kB3XPads[n->idx].room, "named plain pad on its room floor"); }
          else if (n->kind == 5 || n->kind == 7) { s32 si = n->kind == 5 ? n->idx : B3_NSEATS + n->idx; nx++;
              check(id == npads + B3_NWPADS + B3_NCAMS + B3_NXPADS + si && w == -1 && S->pads[id].stan && S->pads[id].stan->room == kB3SitPads[si].room, "name -> seat / bunk pad on its room floor"); }
          else { np2++; check(id >= 10000 + nbpads && id < 10000 + nb && S->boundpads[id - 10000].stan && w == -1, "name -> camera / alarm / grating / hidden wall bound pad"); }
      }
      check(!bad, "names unique");
      check(portBunker3PadByName("nonexistent") == -1 && portBunker3PadByName(NULL) == -1 && portBunker3WaypointPad(B3_NWPADS) == -1, "unknown name / index -> -1");
      check(portBunker3PadByName("B1_post1") >= npads && portBunker3PadByName("bunker3_b1_secret1") == portBunker3PadByName("B1_officer1"), "examples + old pads.json alias");
      for (s32 i = 0; i < B3_NALARMS; i++) { s32 bp = portBunker3AlarmPad(i) - 10000; check(bp >= 0 && S->boundpads[bp].stan && S->boundpads[bp].stan->room == kB3Alarms[i].room, "AlarmPad(i) = alarm i"); }
      for (s32 i = 0; i < B3_NCAMS; i++) { s32 bp = portBunker3CamPad(i) - 10000; check(bp >= 0 && S->boundpads[bp].stan && S->boundpads[bp].stan->room == kB3Cams[i].room, "CamPad(i) = camera i"); }
      /* propdefs point at exactly those bound pads */
      { s32 ci = 0, ai = 0; PropDefHeaderRecord *h;
        for (h = (PropDefHeaderRecord *)((u32 *)S->propDefs + sdefWords); h->type != PROPDEF_END; h = (PropDefHeaderRecord *)((u32 *)h + sizepropdef(h))) {
            if (h->type == PROPDEF_CCTV) check(((ObjectRecord *)h)->pad == portBunker3CamPad(ci++), "camera record pad == CamPad");
            if (h->type == PROPDEF_ALARM) check(((ObjectRecord *)h)->pad == portBunker3AlarmPad(ai++), "alarm record pad == AlarmPad");
        } }
      /* one figure per pad: named posts (role 4) >= 30 BG apart and >= 60 BG from every plain (objective) pad of their room */
      for (s32 i = 0; i < B3_NWPADS; i++) if (kB3WPads[i].role == 4 || kB3WPads[i].role == 3) {
          for (s32 j = i + 1; j < B3_NWPADS; j++) if ((kB3WPads[j].role == 4 || kB3WPads[j].role == 3) && kB3WPads[j].room == kB3WPads[i].room) {
              f32 dx = kB3WPads[i].p[0] - kB3WPads[j].p[0], dz = kB3WPads[i].p[2] - kB3WPads[j].p[2]; check(dx * dx + dz * dz >= 29.9f * 29.9f, "posts >= 30 BG apart"); }
          for (s32 x = 0; x < B3_NXPADS; x++) if (kB3XPads[x].room == kB3WPads[i].room && kB3XPads[x].role == 0) {
              f32 dx = kB3WPads[i].p[0] - kB3XPads[x].p[0], dz = kB3WPads[i].p[2] - kB3XPads[x].p[2]; check(dx * dx + dz * dz >= 59.9f * 59.9f, "no post / hub on an objective pad"); }
      }
      /* every alarm has a waypoint within 150 BG (horizontal) in its room: a guard can run to it */
      for (s32 a = 0; a < B3_NALARMS; a++) { f32 best = 1e9f;
          for (s32 i = 0; i < B3_NWPADS; i++) if (kB3WPads[i].room == kB3Alarms[a].room) {
              f32 dx = kB3WPads[i].p[0] - kB3Alarms[a].p[0], dz = kB3WPads[i].p[2] - kB3Alarms[a].p[2], d = sqrtf(dx * dx + dz * dz); if (d < best) best = d; }
          check(best <= 150.0f, "alarm has a waypoint within 150 BG"); }
      /* seats: 32 cm (17.3 BG) of floor straight ahead of the seat front, real walker; bunks: stand-up floor beside */
      { s32 ns = 0, nfl = 0;
        for (s32 i = 0; i < B3_NSITPADS; i++) {
          const B3SitPad *T_ = &kB3SitPads[i]; f32 lx = T_->look[0], lz = T_->look[2];
          if (i >= B3_NSEATS) { check(floorBG(T_->bind[0], T_->bind[1] + 5, T_->bind[2], T_->room) != NULL, "bunk: stand-up floor beside it"); continue; }
          if (fabsf((T_->p[1] - T_->bind[1]) / 0.53931433f - 45.0f) > 5.0f) { nfl++; }
          f32 sx = T_->bind[0] - lx * 4.0f - lz * 1.3f, sz = T_->bind[2] - lz * 4.0f + lx * 1.3f;   /* 1.3 BG off the centre line: never exactly on a tile edge */
          StandTile *t = floorBG(sx, T_->bind[1] + 5, sz, T_->room);
          if (fabsf((T_->p[1] - T_->bind[1]) / 0.53931433f - 45.0f) <= 5.0f) {
              s32 okw = t && walkTilesBetweenPoints_NoCallback(&t, sx * padScale, sz * padScale, (sx + lx * 17.3f) * padScale, (sz + lz * 17.3f) * padScale) && t->room == T_->room;
              if (!okw) printf("seat %d at (%.1f,%.1f) look (%.2f,%.2f) room %d: front walk failed (start tile %s)\n", i, T_->p[0], T_->p[2], lx, lz, T_->room, floorBG(sx, T_->bind[1] + 5, sz, T_->room) ? "ok" : "none");
              check(okw, "seat: 32 cm free floor in front (real walker)");
              ns++; }
        }
        printf("PASS seats: %d seats at 45 +-5 cm with 32 cm free floor ahead (real walker), %d flagged (bunk / bed edges), %d bunks with stand-up floor\n", ns, nfl, B3_NSITPADS - B3_NSEATS); }
      /* O7 escape route: consecutive route pads joined by the real walker on the centre line and +-24 BG either side (sprint width) */
      { s32 prev = -1, seg = 0;
        for (s32 x = 0; x < B3_NXPADS; x++) {
          if (kB3XPads[x].role != 2) continue;
          if (prev >= 0) {
            const f32 *a = kB3XPads[prev].p, *b = kB3XPads[x].p; f32 dx = b[0] - a[0], dz = b[2] - a[2], L = sqrtf(dx * dx + dz * dz), ox = -dz / L, oz = dx / L;
            for (s32 o = -1; o <= 1; o++) {
              StandTile *t = floorBG(a[0] + ox * 24 * o, a[1] + 5, a[2] + oz * 24 * o, -1); StandTile *tb = floorBG(b[0] + ox * 24 * o, b[1] + 5, b[2] + oz * 24 * o, -1);
              if (!(t && tb && walkTilesBetweenPoints_NoCallback(&t, (a[0] + ox * 24 * o) * padScale, (a[2] + oz * 24 * o) * padScale, (b[0] + ox * 24 * o) * padScale, (b[2] + oz * 24 * o) * padScale) && t->room == tb->room))
                  printf("route segment %d offset %d: (%.0f,%.0f) -> (%.0f,%.0f) not walkable\n", seg, o, a[0], a[2], b[0], b[2]);
              check(t && tb && t->room == tb->room, "O7 route: sprint-wide walk between consecutive route pads (real walker)");
            }
            seg++;
          }
          prev = x;
        }
        check(seg >= 20, "O7 route present");
        check(portBunker3PadByName("S1_exit") == portBunker3PadByName("O7_route33") && portBunker3RoomByKey("S1") > 0 && portBunker3RoomByKey("XX") == -1, "S1_exit alias + RoomByKey");
        printf("PASS O7 route: %d segments walked by the real walker at +-24 BG (sprint width), S1 room id %d\n", seg, portBunker3RoomByKey("S1")); }
      printf("PASS names: %d names (%d waypoints, %d plain pads, %d camera/alarm/grating pads) resolve to live ids; posts 30 BG apart, none on an objective pad; every alarm <= 150 BG from a waypoint\n", B3_NNAMES, nwp, nx, np2);
    }
}


/* ------------------------------------------------ flag 0: Bunker 2 byte-identical stock
 * portBunker3Active() == 0 (Main started Bunker 2, or anything but the new "Bunker 3" slot):
 * every hook runs exactly as Main will call it, and nothing may differ from stock. */
static u8 inStan[1 << 20], inBgInfo[sizeof g_BgRoomInfo], inFirst[sizeof firststaninroom];
static void testInactive(void *fixture, u32 size, bg_room_data *romRooms, bg_portal_data_entry *romPortals, s32 maxr, s32 nport) {
    check(size <= sizeof inStan, "stan snapshot size");
    StandTile *start = standTileStart; f32 scl = level_scale;
    memcpy(inStan, fixture, size); memcpy(inBgInfo, g_BgRoomInfo, sizeof inBgInfo); memcpy(inFirst, firststaninroom, sizeof inFirst);
    bg_portal_data_entry pcopy[PORTMAX + 1]; memcpy(pcopy, romPortals, (nport + 1) * sizeof pcopy[0]);
    bg_room_data rcopy[B3_STOCK_MAXROOMS + 2]; memcpy(rcopy, romRooms, sizeof rcopy);
    portBunker3SetActive(0);
    check(!portBunker3Active(), "flag 0 by SetActive(0)");
    check(portBunker3MemaExtra(LEVELID_BUNKER2) == 0, "flag 0: no extra memory");
    portBunker3LevelBegin(LEVELID_BUNKER2, fixture);
    portBunker3BgReady();
    check(!s_b3Level && !s_b3Prepared && !s_b3Live && !portBunker3Live(), "flag 0: nothing prepared / live");
    check(standTileStart == start && level_scale == scl && !memcmp(inStan, fixture, size) && !memcmp(inFirst, firststaninroom, sizeof inFirst), "flag 0: stan byte-identical");
    check(ptr_bgdata_room_fileposition_list == romRooms && g_BgPortals == romPortals && g_MaxNumRooms == maxr, "flag 0: BG tables are the stock ones");
    check(!memcmp(rcopy, romRooms, sizeof rcopy) && !memcmp(pcopy, romPortals, (nport + 1) * sizeof pcopy[0]) && !memcmp(inBgInfo, g_BgRoomInfo, sizeof inBgInfo), "flag 0: room table, portals, room info byte-identical");
    for (s32 i = 0; i < B3_NROOMS; i++) { s32 sz = 12345; check(portBunker3RoomData(kB3Rooms[i].room, 0, tbuf, sizeof tbuf, &sz) == 0 && sz == 12345, "flag 0: no new room served"); }
    s32 nst = 0;
    for (s32 k = 0; k < ntrooms; k++) {   /* every stock room through the vertex / DL hooks: stock bytes out */
        TRoom *r = &trooms[k]; s32 vb, pb, sb; u8 *pp, *ss;
        static u8 sw[0x40000]; check(r->nv <= sizeof sw, "vtx size");
        memcpy(sw, r->v, r->nv);
        for (u32 i = 0; i < r->nv; i += 16) for (s32 f = 0; f < 12; f += 2) { u8 t = sw[i + f]; sw[i + f] = sw[i + f + 1]; sw[i + f + 1] = t; }
        loadStock(r->room, &vb, &pb, &sb, &pp, &ss);
        check(vb == (s32)r->nv && !memcmp(tbuf, sw, r->nv) && pb == (s32)r->np && !memcmp(pp, r->p, r->np) &&
              sb == (s32)r->ns && !memcmp(ss, r->s, r->ns), "flag 0: stock room streams byte-identical");
        nst++;
    }
    portBunker3Tick();
    stockSetupState();
    stagesetup before = g_CurrentSetup; s32 dW = defWords(romSetup.propDefs); static u32 dcopy[0x8000];
    memcpy(dcopy, romSetup.propDefs, (dW + 1) * 4);
    portBunker3Setup(); s32 d_;
    check(!portBunker3SetupLive() && !memcmp(&before, &g_CurrentSetup, sizeof before) && !memcmp(dcopy, romSetup.propDefs, (dW + 1) * 4) &&
          portBunker3StealthCount(PROPDEF_CCTV, &d_) == 0 && portBunker3StealthCount(PROPDEF_ALARM, &d_) == 0, "flag 0: setup byte-identical (pads, waypoints, props)");
    for (s32 i = 0; i < B3_NNAMES; i++) check(portBunker3PadByName(kB3Names[i].name) == -1 && portBunker3WaypointByName(kB3Names[i].name) == -1, "flag 0: every name -> -1");
    printf("PASS flag 0 (portBunker3Active()==0): Bunker 2 byte-identical stock - stan %u bytes, %d portals, %d room streams, setup %d words, no new room, no memory\n",
           size, nport, nst, dW);
    portBunker3SetActive(1);
    check(portBunker3Active(), "flag 1 by SetActive(1)");
    check(portBunker3MemaExtra(LEVELID_BUNKER2) > 0 && portBunker3MemaExtra(LEVELID_TRAIN) == 0, "flag 1: extra memory only for the Bunker 2 stage");
}
int main(int argc, char **argv) {
    u32 size, bgsize, setupSize;
    const f32 scale = 0.53931433f;
    setvbuf(stdout, NULL, _IONBF, 0);
    check(argc == 5, "stan, BG, setup, room pack");
    u8 *setup = readFile(argv[3], &setupSize);
    check(romfileSetupConvert(setup, setupSize, "UsetupsevbZ", NULL), "production ROM setup conversion");
    for (s32 i = 0; i < 10; i++) ((u32 *)&romSetup)[i] = ((u32 *)setup)[i] ? (u32)(setup + ((u32 *)setup)[i]) : 0;
    for (s32 i = 0; romSetup.pads[i].plink; i++) romSetup.pads[i].plink = (char *)(setup + (u32)romSetup.pads[i].plink);
    for (s32 i = 0; romSetup.boundpads[i].plink; i++) romSetup.boundpads[i].plink = (char *)(setup + (u32)romSetup.boundpads[i].plink);
    romWp = romSetup.pathwaypoints; romGrp = romSetup.waypointgroups;
    for (nromWp = 0; romWp[nromWp].padID >= 0; nromWp++) romWp[nromWp].neighbours = (s32 *)(setup + (u32)romWp[nromWp].neighbours);
    for (nromGrp = 0; romGrp[nromGrp].neighbours; nromGrp++) { romGrp[nromGrp].neighbours = (s32 *)(setup + (u32)romGrp[nromGrp].neighbours); romGrp[nromGrp].waypoints = (s32 *)(setup + (u32)romGrp[nromGrp].waypoints); }
    struct StanPrefixRecord *fixture = readFile(argv[1], &size);
    check(romfileStanConvert((u8 *)fixture, size, "Tbg_sevb_all_p_stanZ", NULL), "production ROM stan conversion");
    u8 *bg = readFile(argv[2], &bgsize);
    check(romfileBgConvert(bg, bgsize, "bg/bg_sevb_all_p.seg"), "production ROM BG conversion");
    loadPack(argv[4]);
    bg_room_data *romRooms = (bg_room_data *)(bg + (((u32 *)bg)[1] & 0xffffff));
    bg_portal_data_entry *romPortals = (bg_portal_data_entry *)(bg + (((u32 *)bg)[2] & 0xffffff));
    s32 nport;
    for (nport = 0; romPortals[nport].offset_portal; nport++)
        romPortals[nport].offset_portal = (bg_portal_entry *)(bg + ((u32)romPortals[nport].offset_portal & 0xffffff));
    s32 maxr = 0; for (s32 i = 1; romRooms[i].pPriMappingBin; i++) maxr++;
    printf("ROM Bunker 2: %d portals, g_MaxNumRooms %d (bg.c count), %d rooms with geometry\n", nport, maxr, ntrooms);
    check(maxr == B3_STOCK_MAXROOMS, "stock g_MaxNumRooms as the generator assumed");
    g_CurrentPlayer = &tplayer; tplayer.prop = &tbond;

    for (s32 pass = 0; pass < 3; pass++) {
        g_portStanFromRom = 1; stanDetermineEOF(fixture, 0, (u8 *)fixture); stanLoadFile(fixture);
        setLevelScale(scale); padScale = 1.0f / scale; scaleSetup();
        ptr_bgdata_room_fileposition_list = romRooms; g_BgPortals = romPortals; g_MaxNumRooms = maxr;
        memset(g_BgRoomInfo, 0, sizeof g_BgRoomInfo);
        StandTile *before[TMAXPADS]; u32 beforeId[TMAXPADS];
        for (s32 i = 0; i < npads; i++) { before[i] = floorAt(&scaledPads[i].pos, -1); beforeId[i] = before[i] ? before[i]->id | (before[i]->room << 24) : 0; }
        s32 nfl = 0; for (s32 i = 0; i < npads; i++) nfl += before[i] != NULL;
        check(!floorBG(kB3Probe[0][0], kB3Probe[0][1], kB3Probe[0][2], -1) || floorBG(kB3Probe[0][0], kB3Probe[0][1], kB3Probe[0][2], -1)->room < B3_FIRST_ROOM, "stock: no new floor");
        if (pass == 0) testInactive(fixture, size, romRooms, romPortals, maxr, nport);
        portBunker3LevelBegin(LEVELID_BUNKER2, fixture); check(s_b3Prepared, "real ROM stan prepared");
        if (pass == 2) {
            StandTile *stockStart = standTileStart;
            puts("EXPECTED-ERRORS-BEGIN"); fflush(stdout);
            setLevelScale(1.0f); portBunker3BgReady();
            check(!s_b3Live && standTileStart == stockStart && g_MaxNumRooms == maxr && g_BgPortals == romPortals, "bad scale fails closed");
            setLevelScale(scale);
            g_MaxNumRooms = maxr + 1; portBunker3BgReady();
            check(!s_b3Live && g_BgPortals == romPortals, "other room count fails closed"); g_MaxNumRooms = maxr;
            /* corrupt one new tile far below: real finder rejects, stock stan back */
            { s32 keep = 0;
              for (s32 j = 0; j < B3_NTILES; j++) if (kB3Tiles[j].room == kB3Rooms[B3_NROOMS / 2].room) {
                  StandTile *t = (StandTile *)(s_b3Stan + s_b3FirstOff + s_b3NewTileOff[j]); keep++;
                  for (s32 k = 0; k < STAN_PTCOUNT(t->tail.half); k++) t->points[k].y += 3000; }
              portBunker3BgReady();
              check(!s_b3Live && standTileStart == stockStart && g_MaxNumRooms == maxr && g_BgPortals == romPortals &&
                    ptr_bgdata_room_fileposition_list == romRooms && !firststaninroom[B3_FIRST_ROOM] && level_scale == scale, "broken candidate floor rolls back");
              (void)keep; }
            for (s32 i = 0; i < npads; i++) { StandTile *a = floorAt(&scaledPads[i].pos, -1); check((a ? a->id | (a->room << 24) : 0) == beforeId[i], "rollback keeps every stock pad floor"); }
            /* other level: nothing */
            portBunker3LevelBegin(LEVELID_TRAIN, fixture); portBunker3BgReady(); check(!s_b3Prepared && !s_b3Live && g_MaxNumRooms == maxr, "other level untouched");
            /* moved stock door edge: stan prepare refuses */
            { StandTile *t = firststaninroom[kB3Bridges[0].room]; s32 hit = 0;
              for (; t && t->room == kB3Bridges[0].room && !hit; t = (StandTile *)((u8 *)t + b3TileSize(t)))
                  for (s32 e = 0; e < STAN_PTCOUNT(t->tail.half); e++) if (b3Is(&t->points[e], kB3Bridges[0].p)) { t->points[e].x++; portBunker3LevelBegin(LEVELID_BUNKER2, fixture); t->points[e].x--; hit = 1; break; }
              check(hit && !s_b3Prepared, "moved stock door edge: stan not prepared"); }
            /* tampered stock streams: patch refused, stock bytes returned */
            portBunker3LevelBegin(LEVELID_BUNKER2, fixture); portBunker3BgReady(); check(s_b3Live, "live again");
            { TRoom *r = troom(kB3Patches[0].room); s32 vb, pb, sb; u8 *p, *s; r->v[100] ^= 1;
              loadStock(r->room, &vb, &pb, &sb, &p, &s); r->v[100] ^= 1;
              check(vb == (s32)r->nv && pb == (s32)r->np && !memcmp(p, r->p, r->np), "tampered vertex table: room stays stock"); }
            /* rotor vertex touched by someone else: fan stops, nothing written */
            /* v27.4 PORTMAX: stock + padding + B3_NPORTALS + terminator at the new limit; the
             * check in portBunker3BgReady (n + B3_NPORTALS + 1 >= PORTMAX) is used unchanged */
            {   static bg_portal_data_entry pad[PORTMAX + 2];
                const s32 okN = PORTMAX - B3_NPORTALS - 2;   /* largest stock count that passes */
                check(okN >= nport && okN - nport <= nport, "padding fits");
                for (s32 tcase = 0; tcase < 2; tcase++) {
                    s32 n = okN + tcase, i;
                    memcpy(pad, romPortals, nport * sizeof pad[0]);
                    for (i = nport; i < n; i++) pad[i] = romPortals[i - nport];   /* each stock portal at most once more */
                    memset(&pad[n], 0, sizeof pad[0]);
                    g_portStanFromRom = 1; stanDetermineEOF(fixture, 0, (u8 *)fixture); stanLoadFile(fixture); setLevelScale(scale);
                    ptr_bgdata_room_fileposition_list = romRooms; g_BgPortals = pad; g_MaxNumRooms = maxr;
                    portBunker3LevelBegin(LEVELID_BUNKER2, fixture); portBunker3BgReady();
                    if (tcase == 0) {
                        s32 m; for (m = 0; g_BgPortals[m].offset_portal; m++);
                        check(s_b3Live && m == n + B3_NPORTALS && m + 1 < PORTMAX + 1 && m <= PORTMAX - 2, "portals up to the new PORTMAX pass");
                        printf("PORTMAX %d: %d stock-side + %d new = %d portals (+ terminator at %d) -> live\n", PORTMAX, n, B3_NPORTALS, m, m);
                    } else {
                        check(!s_b3Live && g_BgPortals == pad && g_MaxNumRooms == maxr && ptr_bgdata_room_fileposition_list == romRooms, "one portal above the limit fails closed");
                        printf("PORTMAX %d: %d stock-side + %d new -> rejected, stock level kept\n", PORTMAX, n, B3_NPORTALS);
                    }
                }
            }
            puts("EXPECTED-ERRORS-END");
            puts("PASS fail-closed: PORTMAX limit (at / above), scale, room count, broken floor (rollback), other level, moved stock edge, tampered stream");
            g_portStanFromRom = 1; stanDetermineEOF(fixture, 0, (u8 *)fixture); stanLoadFile(fixture); setLevelScale(scale);
            ptr_bgdata_room_fileposition_list = romRooms; g_BgPortals = romPortals; g_MaxNumRooms = maxr;
            portBunker3LevelBegin(LEVELID_BUNKER2, fixture);
        }
        portBunker3BgReady(); check(s_b3Live, "real ROM hook live");
        check(level_scale == scale, "collision scale preserved");
        check(g_MaxNumRooms == B3_LAST_ROOM + 1, "g_MaxNumRooms");
        check(!ptr_bgdata_room_fileposition_list[B3_ENDSLOT].pPointTableBin && !ptr_bgdata_room_fileposition_list[B3_ENDSLOT].pPriMappingBin, "slot 69 empty");
        check(ptr_bgdata_room_fileposition_list[B3_LAST_ROOM + 1].pPriMappingBin && !ptr_bgdata_room_fileposition_list[B3_LAST_ROOM + 2].pPriMappingBin, "end record + terminator");
        for (s32 i = 0; i < B3_NROOMS; i++) check(firststaninroom[kB3Rooms[i].room] != NULL, "every new room indexed in the stan");
        { s32 n = 0; for (n = 0; g_BgPortals[n].offset_portal; n++); check(n == nport + B3_NPORTALS && n < PORTMAX, "portals appended, terminator"); }
        for (s32 i = 0; i < nport; i++) check(g_BgPortals[i].offset_portal == romPortals[i].offset_portal, "stock portals kept");
        /* per room portal count (MAXPORTALSPERROOM) */
        { s32 cnt[200] = { 0 }, mx = 0; for (s32 i = 0; g_BgPortals[i].offset_portal; i++) { cnt[g_BgPortals[i].connectedRoom1]++; cnt[g_BgPortals[i].connectedRoom2]++; }
          for (s32 i = 0; i < 200; i++) if (cnt[i] > mx) mx = cnt[i];
          check(mx <= 20, "portals per room <= 20"); if (pass == 0) printf("PASS portals: %d stock + %d new, max %d per room\n", nport, B3_NPORTALS, mx); }
        /* stock pads: same floor tile as before */
        for (s32 i = 0; i < npads; i++) { StandTile *a = floorAt(&scaledPads[i].pos, -1); check((a ? a->id | (a->room << 24) : 0) == beforeId[i], "stock pad keeps its floor tile"); }
        for (s32 i = 0; i < npads; i++) init_pathtable_something(&scaledPads[i], scaledPads[i].plink, &scaledPads[i].stan);
        { s32 b = 0; for (s32 i = 0; i < npads; i++) b += scaledPads[i].stan != NULL; check(b >= nfl, "real stock pad binder: no pad lost");
          if (pass == 0) printf("PASS stock pads: %d pads, %d with floor before, %d bound by the real binder after, all on the same tile\n", npads, nfl, b); }
        /* every new room floor through the real finder (scaled space) */
        for (s32 i = 0; i < B3_NROOMS; i++) { StandTile *t = floorBG(kB3Probe[i][0], kB3Probe[i][1], kB3Probe[i][2], -1); check(t && t->room == kB3Rooms[i].room, "probe floor (any room search)"); }
        /* links reciprocal; everything reachable from the stock level through each door */
        check(linksReciprocal() == 0, "live stan links reciprocal");
        { s32 hit[256] = { 0 }; StandTile *s = floorAt(&scaledPads[0].pos, -1); s32 n, all = 1, nt = 0;
          for (StandTile *t = stan_prefix->ptr_firstroom; *(u32 *)t; t = (StandTile *)((u8 *)t + b3TileSize(t))) nt++;
          check(s != NULL, "pad 0 floor"); n = bfs(s, hit);
          for (s32 i = 0; i < B3_NROOMS; i++) all &= hit[kB3Rooms[i].room];
          check(all, "every new room reachable over stan links from stock pad 0");
          if (pass == 0) printf("PASS stan: %d tiles live, %d reachable from stock pad 0 (room %d), all %d new rooms reached\n", nt, n, s->room, B3_NROOMS); }
        /* the real walker across each stock door line */
        for (s32 k = 0; k < B3_NBRIDGES; k++) {
            const B3Bridge *B = &kB3Bridges[k]; const B3Tile *T = &kB3Tiles[B->tile];
            f32 mx = (B->a[0] + B->b[0]) * 0.5f, mz = (B->a[2] + B->b[2]) * 0.5f, cx = 0, cz = 0;
            for (s32 e = 0; e < T->n; e++) { cx += T->p[e][0]; cz += T->p[e][2]; } cx /= T->n; cz /= T->n;
            f32 sx = mx - (cx - mx) * 0.5f, sz = mz - (cz - mz) * 0.5f;   /* a point on the stock side */
            StandTile *t = floorBG(sx, B->a[1] + 5, sz, -1);
            check(t && t->room == B->room, "stock side of the door has the stock floor");
            check(walkTilesBetweenPoints_NoCallback(&t, sx * padScale, sz * padScale, cx * padScale, cz * padScale) && t->room == T->room, "real walker crosses the door");
            if (pass == 0) printf("PASS walk through door %d: room %d -> room %d\n", k, B->room, T->room);
        }
        if (pass == 1) { testShafts(); testSetup(); }
        if (pass != 1) continue;
        /* ---------------- streams of the new rooms through the hook */
        { s32 tot = 0, totv = 0, mx = 0;
          for (s32 i = 0; i < B3_NROOMS; i++) {
            const B3Room *R = &kB3Rooms[i]; s32 sz = 0, nt = 0; static u8 vb[1 << 20], dl[1 << 16];
            check(portBunker3RoomData(R->room, 0, vb, sizeof vb, &sz) == 1 && sz == (s32)R->vtxBytes, "new room vertex stream");
            check(((s16 *)vb)[0] == (s16)((R->vtx[0] << 8) | R->vtx[1]), "host order");
            check(portBunker3RoomData(R->room, 1, dl, sizeof dl, &sz) == 1 && sz == (s32)R->dlBytes, "new room DL stream");
            check(R->dlBytes <= 4096 * 8, "DL fits bg.c controlScratch");
            check(walkDl(dl, sz, R->vtxBytes, R->name, &nt) == (s32)R->dlBytes, "new room DL valid");
            { s32 small = 0; check(portBunker3RoomData(R->room, 0, vb, R->vtxBytes - 16, &small) == 1 && small < 0, "short buffer refused"); }
            tot += nt; totv += R->vtxBytes / 16; if (nt > mx) mx = nt;
          }
          check(portBunker3RoomData(5, 0, tbuf, sizeof tbuf, NULL) == 0, "stock room not served");
          printf("PASS new room streams: %d rooms, %d triangles (max %d per room), %d vertices, all DLs valid\n", B3_NROOMS, tot, mx, totv); }
        /* ---------------- stock rooms with doors: hashes match the ROM, masks, appended geometry */
        for (s32 k = 0; k < B3_NPATCH; k++) {
            const B3Patch *P = &kB3Patches[k]; TRoom *r = troom(P->room); s32 vb, pb, sb, t0 = 0, t1 = 0; u8 *p, *s;
            check(r && r->nv == P->vtxBytes && r->np == P->priBytes && r->ns == P->secBytes, "stock stream sizes = generator");
            loadStock(P->room, &vb, &pb, &sb, &p, &s);
            check(!s_b3PatchBad[k] && vb == (s32)(P->vtxBytes + P->addVtxBytes) && pb == (s32)(P->priEnd + P->addDlBytes + 8), "stock room patched");
            check(walkDl(r->p, r->np, r->nv, "stock", &t0) > 0 && walkDl(p, pb, vb, "patched", &t1) == pb, "patched DL valid");
            printf("PASS stock room %d: ROM hashes match, %u pri + %u sec tris masked, %d -> %d tris, +%u vertices\n", P->room, P->nMaskPri, P->nMaskSec, t0, t1, P->addVtxBytes / 16);
        }
        /* ---------------- fans */
        { static u8 rb[B3_NROTORS][1 << 19]; s32 moved = 0;
          for (s32 r = 0; r < B3_NROTORS; r++) { const B3Rotor *R = &kB3Rotors[r]; s32 sz;
            portBunker3RoomData(R->room, 0, rb[r], sizeof rb[r], &sz);
            g_BgRoomInfo[R->room].vertices = (Vtx *)rb[r]; g_BgRoomInfo[R->room].model_bin_loaded = 1; g_BgRoomInfo[R->room].usize_point_index_binary = sz; }
          tbond.pos.x = kB3Sounds[0].p[0] * padScale; tbond.pos.y = kB3Sounds[0].p[1] * padScale; tbond.pos.z = kB3Sounds[0].p[2] * padScale;
          g_GlobalTimerDelta = 1.0f;
          for (s32 i = 0; i < 60; i++) portBunker3Tick();
          for (s32 r = 0; r < B3_NROTORS; r++) { const B3Rotor *R = &kB3Rotors[r]; f32 e = 0;
            check(!s_b3Rot[r].bad, "rotor live");
            for (s32 i = 0; i < R->nv; i++) { const s16 *h = (const s16 *)(rb[r] + (R->v0 + i) * 16), *v = kB3RotorRest[R->rest0 + i];
              f32 d0 = 0, d1 = 0; for (s32 a = 0; a < 3; a++) { d0 += (v[a] - R->c[a]) * (v[a] - R->c[a]); d1 += (h[a] - R->c[a]) * (h[a] - R->c[a]); }
              if (fabsf(sqrtf(d0) - sqrtf(d1)) > e) e = fabsf(sqrtf(d0) - sqrtf(d1));
              moved += h[0] != v[0] || h[1] != v[1] || h[2] != v[2];
              check(h[R->axis] == (s16)roundf((f32)v[R->axis]) || fabsf((f32)h[R->axis] - v[R->axis]) <= 1, "axial coordinate kept"); }
            check(e <= 1.0f, "rotation keeps radius (rounding only)");
            printf("PASS rotor %d (room %d, %d vertices, axis %c, %.0f deg/s): radius error %.2f\n", r, R->room, R->nv, "xyz"[R->axis], R->dps, e); }
          check(moved > 0, "fans moved");
          check(tplays >= 1 && tplaying && tvol > 0 && tpans > 0, "machine hum near a source");
          tbond.pos.x += 5000; portBunker3Tick(); check(!tplaying, "hum stops when far");
          puts("EXPECTED-ERRORS-BEGIN");
          { const B3Rotor *R = &kB3Rotors[0]; s16 *h = (s16 *)(rb[0] + R->v0 * 16); h[0] += 7; portBunker3Tick(); check(s_b3Rot[0].bad && h[0] == s_b3RotShadow[R->rest0][0] + 7, "tampered rotor: fan stops, vertex left alone"); }
          puts("EXPECTED-ERRORS-END");
          printf("PASS fans + hum: %d rotors, %d vertex moves, hum plays %d, fail closed\n", B3_NROTORS, moved, tplays); }
    }
    puts("ALL bunker3 runtime checks PASS");
    return 0;
}
