/**
 * port_trainpatch.c - "Train v1" load-time patch (Project Midas).
 *
 * Train (LEVELID_TRAIN) only, applied at stage load from data already in
 * memory (ROM-served or compiled-in). Every piece is validated against the
 * exact original it replaces; any mismatch logs "trainv1:" and leaves the
 * original data untouched. GE_TRAINV1=0 disables the whole patch.
 *
 *  - room 54 (green car): cargo-hold interior (extra Vtx + primary-DL cmds,
 *    port_trainpatch_geo.h), 8 stan tiles linked to ROM tile 85 (room 52
 *    side of door 348), a portal 52<->54 in the door plane.
 *  - door 348 gets tag 47 (new tag propdef) so AI can drive it.
 *  - a Tiger helicopter (model 283, aircraft propdef, ailist 0x422) parked
 *    in the car; scripted take-off through the open roof when Bond reaches
 *    the door after Natalya has cracked the computer.
 *  - AI: shutters stay open, Trevelyan/Xenia are invincible and flee
 *    through door 348 after some hits, countdown 3:00, door 348 opens after
 *    the hack. Floor escape (ai_34) untouched = the only ending.
 *
 * Copies only: ailists/propdefs are not snapshot-restored, so the originals
 * are never written; g_CurrentSetup.ailists/.propDefs are re-derived from the
 * stage file on every load and re-pointed here each time.
 */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/chrai.h"
#include "game/chraction.h"
#include "game/loadobjectmodel.h"
#include "game/player.h"
#include "game/lv.h"
#include "game/chr.h"
#include "game/mp_music.h"
#include "game/propobj.h"
#include "game/math_atan2f.h"
#include "game/objective_status.h"
#include "game/bgfog.h"
#include "game/bondinv.h"
#include "port_trainpatch_geo.h"
#include "port_trainpatch_tex.h"
#include "port_trainpatch_loco.h"
#include "port_trainpatch_r53.h"
#include "port_trainpatch_wheels.h"
#define TP_WHL_TEX (TP_VTEX_FIRST + TP_VTEX_COUNT)   /* v4p3: intro wheel disc (0xFA3) */
#define TP_ROOM_EXT 0x35   /* room 53: outside of Natalya's car + the car in front */
#define TP_R53_ENABLE 0    /* v4b: exteriors stay ROM-original - no mirrored -z skins in room 53 */
static s32 s_tpR53VtxOk;
#include "game/image.h"
#include "game/bondview.h"
#include "game/language.h"
#include "snd.h"
static void *s_tfDoor;   /* v4o: door 346 held unlocked + open after train_finale */
static f32 s_tfDoorF;   /* v4ac: game time, was a tick count */
static s32 s_tfOpened;
static DoorRecord *s_tpV4nDone;   /* v4ac: file scope so a level restart clears them (a stale */
static f32 s_tpV4nFreeT = -1;      /* door pointer could match the reloaded door and skip the safety) */
#include "music.h"
#include "game/explosion.h"
#include "game/cheat.h"
#include "game/gun.h"

struct StanPrefixRecord { s32 stanfile; StandTile *ptr_firstroom; };
extern u8 list_of_tilesizes[];
extern void *portAllocHigh(u32 size);
extern s32 g_portStanFromRom;
extern struct StanPrefixRecord *portStanPackForProbe(struct StanPrefixRecord *file);
extern void stanDetermineEOF(struct StanPrefixRecord *file, s32 origBase, u8 *newBase);
extern void stanLoadFile(struct StanPrefixRecord *file);
extern f32 get_room_data_float2(void);
extern s32 portLangCfg(void);

#define TP_ROOM_A     0x34   /* room 52 */
#define TP_ROOM_CAR   0x36   /* room 54, green car */
#define TP_ROOM_LOCO  0x37   /* room 55, the loco (v4) */
#define TP_DOOR_IDX   348
#define TP_DOOR_PAD   158
#define TP_DOOR_TAG   47
#define TP_PAD_FLEE   206    /* appended pad: must equal the original pad count */
#define TP_PAD_W      ((((TP_PAD_FLEE) & 0xff) << 8) | ((TP_PAD_FLEE) >> 8))
#define TP_AI_TREV    0x0420
#define TP_AI_XENIA   0x0421
#define TP_AI_HELI    0x0422
#define TP_AI_CTLROM  0x0423   /* v4f: the ROM ai_29 (shutter ending), kept callable */
#define TP_KEYBIT     0x40   /* v3b: door 348 keyflag = the heli wagon key */
#define TP_TREV_ID    0x45
#define TP_KEY_WORDS  33
#define TP_HELI_SCALE 300

static s32 s_tpEnabled = -1;   /* env */
static s32 s_tpLevel;          /* load_bg_file saw LEVELID_TRAIN */
static s32 s_tpStanOk;
static s32 s_tpPortalOk;
static s32 s_tpVtxOk;          /* this room-54 load got the extra verts */
static s32 s_tpSetupOk;        /* AI/propdef patch live */
static s32 s_tpHeliOk;         /* v4h: heli prop live (every difficulty) */
static s32 s_tpHeliOk;         /* v4h: heli prop live (every difficulty) */
static s32 s_tpRomTrain;       /* v4f: train level on a non-007 difficulty (ROM AI) */
extern const unsigned char *g_portVtxFBase;
extern float g_portAlarmRed;
static void tpV4kReset(void);
static void *s_tpDoor348;      /* v4f: the sealed door on that ROM train */
/* v4f: propobj.c - the UNLOCK DOORS cheat must not open the heli wagon door
 * outside the new 007 (our rooms exist there only) */
s32 portTrainDoorSealed(void *door) { return s_tpRomTrain && door != NULL && door == s_tpDoor348; }
static StandTile *s_tpFleeTile;
static StandTile *s_tpBayTile;
/* v4: the loco (room 55) */
static s32 s_tpLocoEnv = -1;   /* GE_TRAINV4LOCO=0 keeps the v3c state (loco locked, ROM room 55) */
static s32 s_tpLocoStan;       /* room-55 tiles inserted, gangway linked */
static s32 s_tpLocoPortal;     /* portal 54<->55 live */
static s32 s_tpR55VtxOk, s_tpR55Live;
static u16 *s_tpDynA, *s_tpDynB;  /* door-plane edge pair in room 54 (0 while the door is shut) */
static u16 s_tpDynAV, s_tpDynBV;
static s32 tpLocoEnabled(void)
{
    if (s_tpLocoEnv < 0) { const char *e = getenv("GE_TRAINV4LOCO"); s_tpLocoEnv = !(e != NULL && e[0] == '0'); }
    return s_tpLocoEnv;
}

static s32 tpEnabled(void)
{
    if (s_tpEnabled < 0)
    {
        const char *e = getenv("GE_TRAINV1");
        s_tpEnabled = !(e != NULL && e[0] == '0');
    }
    return s_tpEnabled;
}

s32 portTrainActive(void) { return s_tpLevel; }
/* v4ab: GE_TRAINV1_LOG read once (was getenv() on hot paths every frame) */
static s32 tpLogOn(void) { static s32 on = -1; if (on < 0) on = getenv("GE_TRAINV1_LOG") != NULL; return on; }

/* v4: the loco adds ~240 KB of room-55 vertices and room 54 ~65 KB; the Train
 * room heap (-ma200, doubled on PC = 400 KB) then cannot hold room 55 next to
 * its neighbours and memaAlloc fails silently (loco not drawn). Called from
 * boss.c before memaReset: extra room-heap bytes for this stage. */
s32 portTrainMemaExtra(s32 stagenum)
{
    if (stagenum != LEVELID_TRAIN || !tpEnabled() || !tpLocoEnabled()) return 0;
    printf("trainv4: room heap +1024 KB for the loco\n");
    return 1024 * 1024;
}

static s32 s_tpFarWant;
static s32 s_tpHq = 1;
static EnvironmentRecord *s_tpFogLast;
static ALSoundState *s_tpAlarmSnd;
static s32 s_tpAlarmOn;
static void tpBoomReset(void);
static s32 s_tpLGN;
static void tpNoiseReset(void);
static void tpHingeReset(void);

static s32 s_tpTrainLvl;   /* train level even with GE_TRAINV1=0 (test-only debug cam for ROM "before" stills) */
void portTrainLevelBegin(s32 levelid)
{
    s_tpTrainLvl = (levelid == LEVELID_TRAIN);
    s_tpLevel = s_tpTrainLvl && tpEnabled();
    s_tpStanOk = s_tpPortalOk = s_tpVtxOk = s_tpSetupOk = s_tpHeliOk = 0;
    s_tpFleeTile = s_tpBayTile = NULL;
    s_tpLocoStan = s_tpLocoPortal = s_tpR55VtxOk = s_tpR55Live = 0;
    s_tpDynA = s_tpDynB = NULL;
    s_tpFarWant = 0; s_tpFogLast = NULL;
    s_tpAlarmSnd = NULL; s_tpAlarmOn = 0; g_portAlarmRed = 0.0f; s_tpLGN = -1; tpNoiseReset(); tpHingeReset(); tpBoomReset();
    {   /* v3b: Options "Train Textures" (midas.ini train_textures, env
         * GE_TRAINV3TEX wins) - latched per level load, also for room 54 */
        extern s32 portHqMode(void);   /* v14: port_hqmode.c "HQ Mode" */
        s_tpHq = portHqMode();
        if (s_tpLevel) printf("trainv3b: textures %s (room 54 %s)\n", s_tpHq ? "HQ" : "original", s_tpHq ? "v2 materials" : "v2 materials, low-res base");
    }
}

/* ------------------------------------------------------------------ stan -- */

#define TP_TILE_SZ 0x20  /* 3-point tile */

static s32 tpTileSize(u8 *p)
{
    s32 n = STAN_PTCOUNT(((StandTile *) p)->tail.half);
    return (n >= 1 && n <= 10) ? list_of_tilesizes[n] : 0;
}

static s32 tpPointInTri(const s16 *t, f32 x, f32 z)
{
    s32 k, neg = 0, pos = 0;
    for (k = 0; k < 3; k++)
    {
        f32 ax = t[k * 2], az = t[k * 2 + 1];
        f32 bx = t[((k + 1) % 3) * 2], bz = t[((k + 1) % 3) * 2 + 1];
        f32 c = (bx - ax) * (z - az) - (bz - az) * (x - ax);
        if (c < 0) neg = 1;
        if (c > 0) pos = 1;
    }
    return !(neg && pos);
}

void portTrainStanPatch(void *stanfile)
{
    static u8 *s_buf;
    static u32 s_cap;
    struct StanPrefixRecord *src;
    u32 *sw;
    u8 *first, *p, *end, *t85 = NULL, *ins = NULL;
    u32 nrooms, o_first, tilebytes, add, need, i, p54, p55, a54, a55, base54, base55;
    s32 k, n55rom = 0, loco;
    u8 *first55 = NULL, *ins55 = NULL;

    if (!s_tpLevel || stanfile == NULL) return;
    src = g_portStanFromRom ? (struct StanPrefixRecord *) stanfile
                            : portStanPackForProbe((struct StanPrefixRecord *) stanfile);
    if (src == NULL || src->ptr_firstroom == NULL) { printf("trainv1: stan: no packed image\n"); return; }
    sw = (u32 *) src;
    for (nrooms = 0; sw[2 + nrooms] != 0 && nrooms < 512; nrooms++);
    o_first = 8 + (nrooms + 1) * 4;
    first = (u8 *) src->ptr_firstroom;
    if (first != (u8 *) src + o_first) { printf("trainv1: stan: unexpected layout\n"); return; }

    for (p = first; *(u32 *) p != 0; )
    {
        StandTile *t = (StandTile *) p;
        s32 sz = tpTileSize(p);
        if (sz == 0) { printf("trainv1: stan: bad tile\n"); return; }
        if (t->room == TP_ROOM_CAR) ins = p + sz; /* after the last room-54 tile */
        if (t->room == TP_ROOM_LOCO)
        {   /* v4: the ROM room 55 = loco shell + the trackside ground beside it */
            if (first55 == NULL) first55 = p;
            ins55 = p + sz;
            n55rom++;
        }
        if (t->id == 0x06e129 && t->room == TP_ROOM_A && STAN_PTCOUNT(t->tail.half) == 3
            && t->points[0].x == -2503 && t->points[0].z == -39 && t->points[0].link == 0
            && t->points[1].x == -2503 && t->points[1].z == -20)
            t85 = p;
        p += sz;
    }
    end = p;
    if (t85 == NULL) { printf("trainv1: stan: tile 85 not found/changed\n"); return; }
    if (ins == NULL) ins = end;
    /* room-54 tiles must stay contiguous: refuse if any lies after ins */
    for (p = ins; p < end; p += tpTileSize(p))
        if (((StandTile *) p)->room == TP_ROOM_CAR) { printf("trainv1: stan: room 54 not contiguous\n"); return; }
    /* v4: the loco floor goes right behind the ROM's room-55 tiles (ground
     * beside the loco), so room 55 stays one contiguous run */
    loco = tpLocoEnabled();
    if (loco && first55 != NULL)
    {
        for (p = first55; p < ins55; p += tpTileSize(p))
            if (((StandTile *) p)->room != TP_ROOM_LOCO) { printf("trainv4: stan: ROM room 55 not contiguous - loco stays locked\n"); loco = 0; break; }
        for (p = ins55; p < end && loco; p += tpTileSize(p))
            if (((StandTile *) p)->room == TP_ROOM_LOCO) { printf("trainv4: stan: ROM room 55 not contiguous - loco stays locked\n"); loco = 0; }
    }
    if (ins55 == NULL) ins55 = ins;
    /* orientation of our tris must match tile 85 */
    {
        StandTile *t = (StandTile *) t85;
        f32 c85 = (f32)(t->points[1].x - t->points[0].x) * (t->points[2].z - t->points[0].z)
                - (f32)(t->points[1].z - t->points[0].z) * (t->points[2].x - t->points[0].x);
        for (k = 0; k < TP_R54_NSTAN; k++)
        {
            const s16 *q = kTpR54Stan[k];
            f32 c = (f32)(q[2] - q[0]) * (q[5] - q[1]) - (f32)(q[3] - q[1]) * (q[4] - q[0]);
            if ((c < 0) != (c85 < 0)) { printf("trainv1: stan: winding mismatch tile %d\n", k); return; }
        }
        for (k = 0; k < TP_R55_NSTAN && loco; k++)
        {
            const s16 *q = kTpR55Stan[k];
            f32 c = (f32)(q[2] - q[0]) * (q[5] - q[1]) - (f32)(q[3] - q[1]) * (q[4] - q[0]);
            if ((c < 0) != (c85 < 0)) { printf("trainv4: stan: winding mismatch loco tile %d - loco stays locked\n", k); loco = 0; }
        }
    }

    tilebytes = (u32)(end - first);
    p54 = (u32)(ins - first); p55 = (u32)(ins55 - first);
    a54 = TP_R54_NSTAN * TP_TILE_SZ; a55 = loco ? TP_R55_NSTAN * TP_TILE_SZ : 0;
    add = a54 + a55;
#define TP_NEWOFF(o) ((o) + ((o) >= p54 ? a54 : 0) + ((o) >= p55 ? a55 : 0))
    base54 = p54 + (p55 < p54 ? a55 : 0);
    base55 = p55 + (p54 <= p55 ? a54 : 0);
    need = o_first + tilebytes + add + 16;
    if ((o_first + tilebytes + add + 0x80) / 8 > 0xffff) { printf("trainv1: stan: link range\n"); return; }
    if (s_buf == NULL || need > s_cap)
    {
        s_buf = portAllocHigh(need + 4096);
        s_cap = s_buf ? need + 4096 : 0;
        if (s_buf == NULL) { printf("trainv1: stan: no memory\n"); return; }
    }
    memset(s_buf, 0, need);
    {
        u8 *nfirst = s_buf + o_first;
        u32 *dw = (u32 *) s_buf;

        dw[0] = sw[0];
        dw[1] = (u32)(uintptr_t) nfirst;
        for (i = 0; i < nrooms; i++)
        {
            u32 off = (u32)((u8 *)(uintptr_t) sw[2 + i] - first);
            if (off > tilebytes) { printf("trainv1: stan: bad room ptr\n"); return; }
            dw[2 + i] = (u32)(uintptr_t)(nfirst + TP_NEWOFF(off));
        }
        /* copy the ROM tiles to their new places, re-pointing every link */
        for (p = first; p < end; p += tpTileSize(p))
        {
            u32 off = (u32)(p - first);
            s32 sz = tpTileSize(p), n;
            StandTile *t = (StandTile *)(nfirst + TP_NEWOFF(off));
            memcpy(t, p, sz);
            n = STAN_PTCOUNT(t->tail.half);
            for (k = 0; k < n; k++)
            {
                u32 L = t->points[k].link;
                if ((L >> 4) != 0 && (s32)(L * 8) - 0x80 >= 0)
                {
                    u32 tg = L * 8 - 0x80;
                    t->points[k].link = (u16)((TP_NEWOFF(tg) + 0x80) / 8);
                }
            }
        }

        /* our tiles */
        {
            StandTile *t85n;
            u32 t85off = TP_NEWOFF((u32)(t85 - first));
            t85n = (StandTile *)(nfirst + t85off);
            for (k = 0; k < TP_R54_NSTAN; k++)
            {
                StandTile *t = (StandTile *)(nfirst + base54 + k * TP_TILE_SZ);
                const s16 *q = kTpR54Stan[k];
                s32 e;
                t->id = 0x36F000 + k;
                t->room = TP_ROOM_CAR;
                t->mid.half = t85n->mid.half;
                t->tail.half = t85n->tail.half;
                for (e = 0; e < 3; e++)
                {
                    s32 l = q[6 + e];
                    t->points[e].x = q[e * 2];
                    t->points[e].y = 25;
                    t->points[e].z = q[e * 2 + 1];
                    if (l == -1) t->points[e].link = 0;
                    else if (l == -85) t->points[e].link = (u16)((t85off + 0x80) / 8);
                    else if (l == -55) t->points[e].link = loco ? (u16)((base55 + TP_R55_GANG_TILE * TP_TILE_SZ + 0x80) / 8) : 0;
                    else t->points[e].link = (u16)((base54 + l * TP_TILE_SZ + 0x80) / 8);
                }
                if (tpPointInTri(q, -2570.0f, -30.0f) && s_tpFleeTile == NULL) s_tpFleeTile = t;
                if (tpPointInTri(q, -2728.0f, -29.5f) && s_tpBayTile == NULL) s_tpBayTile = t;
            }
            t85n->points[0].link = (u16)((base54 + TP_R54_DOOR_TILE * TP_TILE_SZ + 0x80) / 8);
            for (k = 0; k < TP_R55_NSTAN && loco; k++)
            {   /* v4: the loco floor (engine room + cab), y 25 like the car */
                StandTile *t = (StandTile *)(nfirst + base55 + k * TP_TILE_SZ);
                const s16 *q = kTpR55Stan[k];
                s32 e;
                t->id = 0x37F000 + k;
                t->room = TP_ROOM_LOCO;
                t->mid.half = t85n->mid.half;
                t->tail.half = t85n->tail.half;
                for (e = 0; e < 3; e++)
                {
                    s32 l = q[6 + e];
                    t->points[e].x = q[e * 2];
                    t->points[e].y = 25;
                    t->points[e].z = q[e * 2 + 1];
                    if (l == -1) t->points[e].link = 0;
                    else if (l == -54) t->points[e].link = (u16)((base54 + TP_R54_GANG_TILE * TP_TILE_SZ + 0x80) / 8);
                    else t->points[e].link = (u16)((base55 + l * TP_TILE_SZ + 0x80) / 8);
                }
            }
            {   /* the door plane (x -2945) inside room 54: linked only while the
                 * door is open (never without the loco: then it stays locked) */
                StandTile *ta = (StandTile *)(nfirst + base54 + TP_R54_DYN_A_TILE * TP_TILE_SZ);
                StandTile *tb = (StandTile *)(nfirst + base54 + TP_R54_DYN_B_TILE * TP_TILE_SZ);
                ta->points[TP_R54_DYN_A_EDGE].link = 0;
                tb->points[TP_R54_DYN_B_EDGE].link = 0;
                if (loco)
                {
                    s_tpDynA = &ta->points[TP_R54_DYN_A_EDGE].link;
                    s_tpDynB = &tb->points[TP_R54_DYN_B_EDGE].link;
                    s_tpDynAV = (u16)((base54 + TP_R54_DYN_B_TILE * TP_TILE_SZ + 0x80) / 8);
                    s_tpDynBV = (u16)((base54 + TP_R54_DYN_A_TILE * TP_TILE_SZ + 0x80) / 8);
                }
            }
        }
        if (s_tpFleeTile == NULL || s_tpBayTile == NULL) { printf("trainv1: stan: pad tiles not found\n"); return; }
    }
#undef TP_NEWOFF
    {
        s32 saved = g_portStanFromRom;
        g_portStanFromRom = 1;
        stanDetermineEOF((struct StanPrefixRecord *) s_buf, 0, s_buf);
        stanLoadFile((struct StanPrefixRecord *) s_buf);
        g_portStanFromRom = saved;
    }
    s_tpStanOk = 1;
    s_tpLocoStan = loco;
    printf("trainv1: stan: +%d tiles in room 54 (insert @%u of %u bytes)\n", TP_R54_NSTAN,
           (u32)(ins - first), tilebytes);
    if (loco) printf("trainv4: stan: +%d tiles in room 55 (loco floor behind %d ROM room-55 ground tiles, @%u), gangway 54/%d <-> 55/%d\n",
                     TP_R55_NSTAN, n55rom, p55, TP_R54_GANG_TILE, TP_R55_GANG_TILE);
}

/* --------------------------------------------------------------- portals -- */

static struct { u8 n; u8 pad[3]; f32 p[4][3]; } s_tpPortal4 = {
    4, {0, 0, 0},
    {{-2503.0f, 25.0f, -39.0f}, {-2503.0f, 62.0f, -39.0f}, {-2503.0f, 62.0f, -20.0f}, {-2503.0f, 25.0f, -20.0f}}
};

/* v4: the heli car's loco-side end face (the gangway opening) */
static struct { u8 n; u8 pad[3]; f32 p[4][3]; } s_tpPortal55 = {
    4, {0, 0, 0},
    {{TP_R55_PORTAL_X, TP_R55_PORTAL_Y0, TP_R55_PORTAL_Z0}, {TP_R55_PORTAL_X, TP_R55_PORTAL_Y1, TP_R55_PORTAL_Z0},
     {TP_R55_PORTAL_X, TP_R55_PORTAL_Y1, TP_R55_PORTAL_Z1}, {TP_R55_PORTAL_X, TP_R55_PORTAL_Y0, TP_R55_PORTAL_Z1}}
};

void portTrainPortals(void)
{
    static bg_portal_data_entry s_list[PORTMAX + 1];
    s32 n, has55 = 0;

    if (!s_tpLevel || !s_tpStanOk || g_BgPortals == NULL) return;
    for (n = 0; g_BgPortals[n].offset_portal != NULL; n++)
    {
        bg_portal_data_entry *e = &g_BgPortals[n];
        if ((e->connectedRoom1 == TP_ROOM_A && e->connectedRoom2 == TP_ROOM_CAR) ||
            (e->connectedRoom1 == TP_ROOM_CAR && e->connectedRoom2 == TP_ROOM_A))
        { printf("trainv1: portal 52-54 already exists\n"); return; }
        if (e->connectedRoom1 == TP_ROOM_LOCO || e->connectedRoom2 == TP_ROOM_LOCO)
        {
            printf("trainv4: ROM portal %d: %d<->%d n%d:", n, e->connectedRoom1, e->connectedRoom2, e->offset_portal->numPoints);
            {
                s32 q; f32 *pt = &e->offset_portal->point.x;
                for (q = 0; q < e->offset_portal->numPoints && q < 8; q++) printf(" (%.0f %.0f %.0f)", pt[q * 3], pt[q * 3 + 1], pt[q * 3 + 2]);
                printf("\n");
            }
            if ((e->connectedRoom1 == TP_ROOM_CAR && e->connectedRoom2 == TP_ROOM_LOCO) ||
                (e->connectedRoom1 == TP_ROOM_LOCO && e->connectedRoom2 == TP_ROOM_CAR)) has55 = 1;
        }
    }
    if (n + 2 >= PORTMAX) { printf("trainv1: portals full\n"); return; }
    memcpy(s_list, g_BgPortals, n * sizeof(bg_portal_data_entry));
    s_list[n].offset_portal = (bg_portal_entry *) &s_tpPortal4;
    s_list[n].connectedRoom1 = TP_ROOM_A;
    s_list[n].connectedRoom2 = TP_ROOM_CAR;
    s_list[n].controlbytes1 = 0;
    s_list[n].controlbytes2 = 0;
    memset(&s_list[n + 1], 0, sizeof(bg_portal_data_entry));
    if (s_tpLocoStan && !has55)
    {
        s_list[n + 1].offset_portal = (bg_portal_entry *) &s_tpPortal55;
        s_list[n + 1].connectedRoom1 = TP_ROOM_CAR;
        s_list[n + 1].connectedRoom2 = TP_ROOM_LOCO;
        memset(&s_list[n + 2], 0, sizeof(bg_portal_data_entry));
        s_tpLocoPortal = 1;
        printf("trainv4: portal %d added (54<->55, gangway x %d)\n", n + 1, TP_R55_PORTAL_X);
    }
    else if (s_tpLocoStan) { s_tpLocoPortal = 1; printf("trainv4: portal 54<->55 from the ROM kept\n"); }
    g_BgPortals = s_list;
    s_tpPortalOk = 1;
    printf("trainv1: portal %d added (52<->54)\n", n);
}

/* --------------------------------------------------------- room geometry -- */

static s32 s_tpR54Live;  /* room 54 currently holds the v2 interior (vtx + gdl) */

static void tpPutVtx(u8 *dst, const s16 (*vt)[8], s32 n)
{
    s32 i;
    for (i = 0; i < n; i++)
    {
        u8 *b = dst + i * 16;
        s16 *h = (s16 *) b;
        const s16 *v = vt[i];
        h[0] = v[0]; h[1] = v[1]; h[2] = v[2];
        h[3] = v[3]; h[4] = v[4]; h[5] = v[5];
        b[12] = (u8)((u16) v[6] >> 8); b[13] = (u8)(v[6] & 0xff);
        b[14] = (u8)((u16) v[7] >> 8); b[15] = (u8)(v[7] & 0xff);
    }
}

static s32 tpRoomVtx0(s32 roomnum, u8 *dst, s32 len, s32 result)
{
    s32 i;
    if (roomnum == TP_ROOM_LOCO)
    {   /* v4: the new loco shell + interior (the ROM loco tris are dropped in the gdl hooks) */
        s_tpR55VtxOk = 0; s_tpR55Live = 0;
        if (!s_tpLevel || !s_tpLocoPortal) return result;
        if (result != TP_R55_NV0 * 16) { printf("trainv4: room55 vtx count %d != %d - ROM loco kept\n", result >> 4, TP_R55_NV0); return result; }
        if (len < result + TP_R55_NVTX * 16 + 0x800)
        { printf("trainv4: room55 vtx no space (%d < %d) - ROM loco kept\n", len, result + TP_R55_NVTX * 16 + 0x800); return result; }
        tpPutVtx(dst + result, kTpR55Vtx, TP_R55_NVTX);
        s_tpR55VtxOk = 1;
        printf("trainv4: room55 vtx +%d (alloc %d bytes, %d used)\n", TP_R55_NVTX, len, result + TP_R55_NVTX * 16);
        return result + TP_R55_NVTX * 16;
    }
    if (roomnum == TP_ROOM_EXT)
    {   /* v4: close the cars from outside - the ROM has their skins/roofs only on +z */
        s_tpR53VtxOk = 0;
        if (!TP_R53_ENABLE || !s_tpLevel || !tpLocoEnabled()) return result;
        if (result != TP_R53_NV0 * 16) { printf("trainv4: room53 vtx count %d != %d - kept\n", result >> 4, TP_R53_NV0); return result; }
        if (len < result + TP_R53_NVTX * 16 + 0x800) { printf("trainv4: room53 vtx no space (%d)\n", len); return result; }
        tpPutVtx(dst + result, kTpR53Vtx, TP_R53_NVTX);
        s_tpR53VtxOk = 1;
        return result + TP_R53_NVTX * 16;
    }
    if (roomnum != TP_ROOM_CAR) return result;
    s_tpVtxOk = 0;
    s_tpR54Live = 0;
    if (!s_tpLevel || !s_tpPortalOk) return result;
    if (result != TP_R54_NV0 * 16) { printf("trainv1: room54 vtx count %d != %d\n", result >> 4, TP_R54_NV0); return result; }
    if (len < result + TP_R54_NVTX * 16 + 0x800) { printf("trainv1: room54 vtx no space\n"); return result; }
    for (i = 0; i < TP_R54_NVTX; i++)
    {
        u8 *b = dst + result + i * 16;
        s16 *h = (s16 *) b;
        const s16 *v = kTpR54Vtx[i];
        h[0] = v[0]; h[1] = v[1]; h[2] = v[2];
        h[3] = v[3]; h[4] = v[4]; h[5] = v[5];
        b[12] = (u8)((u16) v[6] >> 8); b[13] = (u8)(v[6] & 0xff);
        b[14] = (u8)((u16) v[7] >> 8); b[15] = (u8)(v[7] & 0xff);
    }
    s_tpVtxOk = 1;
    return result + TP_R54_NVTX * 16;
}

/* ------------------------------------------- Train v2: room-54 materials --
 * New texture numbers TP_VTEX_FIRST.. (above the 2699 ROM textures, inside
 * PORT_TEXTURES_MAX) used only by the room-54 interior DL. texLoad asks here
 * before it would read g_Textures[]; the pool entry is a 32x32 RGBA16 base
 * (port_trainpatch_tex.h, generated, not ROM data) and portTexReplaceRom then
 * swaps in Data/Textures/Base/tNNNNN.bmp (the WQHD picture) exactly like any
 * ROM texture. GE_TRAINV2TEX=0 (or a missing pool slot) keeps the v1 ROM
 * textures instead (remapped in portTrainRoomGdl). */
static const u16 kTpVTexFallback[TP_VTEX_COUNT] = {
    0x595, 0x595, 0x595, 0x592, 0x434, 0x434, 0x101, 0x434, 0x592, 0x434,
    0x434, 0x101, 0x434,  /* T9: sign plates, beacon lens, extinguisher */
    /* v4 loco 0xF8D..: armor roof louvre uframe wheel inwall cheq engine cylhead pipe */
    0x592, 0x434, 0x350, 0x35d, 0x35d, 0x592, 0x595, 0x434, 0x434, 0x434,
    /* gauges desktop cabwall seat cabinet rubber bellows radiator marks cabfloor gener beam */
    0x434, 0x434, 0x592, 0x434, 0x434, 0x35d, 0x35d, 0x350, 0x592, 0x595, 0x434, 0x35d
};
static s32 s_tpVTexEnv = -1;

static s32 tpVTexOn(void)
{
    if (s_tpVTexEnv < 0)
    {
        const char *e = getenv("GE_TRAINV2TEX");
        s_tpVTexEnv = !(e != NULL && e[0] == '0');
        if (!s_tpVTexEnv) printf("trainv2: GE_TRAINV2TEX=0 - room 54 keeps the v1 ROM textures\n");
    }
    /* v4p: also with "Train Textures" = Original - the new interior textures (heli car
     * floor with the yellow warning stripes / tie-down eyes, its walls, the loco cab)
     * then show only their 32x32 box-averaged base (ROM-like resolution, no HD
     * picture: port_textures.c treats these numbers like Data/Textures/Train) */
    return s_tpVTexEnv && s_tpLevel;
}

/* v4p: texture numbers served by portTrainTexLoad (the HQ picture only with HQ on) */
s32 portTrainTexIsVTex(s32 num)
{
    return s_tpLevel && num >= TP_VTEX_FIRST && num < TP_VTEX_FIRST + TP_VTEX_COUNT;
}

s32 portTrainTexLoad(s32 num, struct texpool *pool, s32 *updateword)
{
    extern s32 portTexReplaceRom(struct tex *t, u8 *data, s32 bytes);
    const s32 bytes = TP_VTEX_W * TP_VTEX_H * 2;
    s16 *texnumptr;
    struct tex *tex;

    if (pool == NULL || ((num < TP_VTEX_FIRST || num >= TP_VTEX_FIRST + TP_VTEX_COUNT) && num != TP_WHL_TEX)) return 0;
    if (!tpVTexOn())
    {   /* not ours to serve (fallback remap normally keeps these IDs out of DLs) */
        *updateword = osVirtualToPhysical(pool->start);
        return 1;
    }
    if (texFreeBytesInBuffer(pool) < bytes + 8 + (s32) sizeof(struct tex) + 0x40)
    {
        static s32 warned;
        if (warned++ < 4) printf("trainv2: tex %#x: pool full (%d free)\n", num, texFreeBytesInBuffer(pool));
        *updateword = osVirtualToPhysical(pool->start);
        return 1;
    }
    texnumptr = (s16 *) pool->leftpos;
    *texnumptr = (s16) num;
    pool->leftpos += 8;
    pool->rightpos--;
    tex = pool->rightpos;
    memset(tex, 0, sizeof(*tex));
    tex->texturenum = num;
    tex->data = pool->leftpos;
    tex->width = TP_VTEX_W;
    tex->height = TP_VTEX_H;
    tex->unk0a = 0;
    tex->maxlod = 1;          /* one level (texWriteTileLods loops over maxlod) */
    tex->gbiformat = G_IM_FMT_RGBA;
    tex->depth = G_IM_SIZ_16b;
    tex->lutmodeindex = 0;
    tex->hasExplicitLods = 0;
    memcpy(pool->leftpos, num == TP_WHL_TEX ? kTpWhlTex : kTpVTex[num - TP_VTEX_FIRST], bytes);
    portTexReplaceRom(tex, pool->leftpos, bytes);   /* tNNNNN.bmp -> HD + re-encoded base */
    pool->leftpos += (bytes + 7) & ~7;
    *updateword = osVirtualToPhysical(tex->data);
    return 1;
}

/* ------------------------------------- v4c: train exterior = ROM textures --
 * Rudi: the outside of the train must look exactly like the original even with
 * "Train Textures" (Data/Textures/Train) on. Those pictures replace ROM texture
 * numbers that the exterior rooms (53 cars, 54 heli car, 55 loco) share with the
 * interiors. With HQ on, the exterior rooms' G_SETTEX words for the train-body
 * textures below are rewritten to alias numbers TP_ALIAS_FIRST+i; texLoad reads
 * the ROM bytes of the real number for an alias and never applies a replacement
 * picture to it, so the exterior always shows the ROM texture while the
 * interiors keep the HQ one. Track/scenery (760 980 1080 1082 284 61) is not
 * part of the train and stays under the toggle. HQ off: nothing is touched. */
#define TP_ALIAS_FIRST 0xE00   /* 12-bit texnum (texLoadFromGdl masks 0xfff), below TP_VTEX_FIRST */
static const u16 kTpBodyTex[] = {
    5, 6, 228, 299, 824, 848, 861, 862, 863, 864, 865, 1261, 1268, 1384, 1426, 1430, 1431, 1438,
    /* track/scenery seen next to the train: only with GE_TRAINV4C_EXTROM=2 (test) */
    61, 284, 760, 980, 1080, 1082
};
#define TP_NALIAS ((s32) (sizeof(kTpBodyTex) / sizeof(kTpBodyTex[0])))
#define TP_NBODY (TP_NALIAS - 6)
static s32 s_tpAliasMode = -1;

s32 portTrainTexAlias(s32 num)
{
    if (num >= TP_ALIAS_FIRST && num < TP_ALIAS_FIRST + TP_NALIAS) return kTpBodyTex[num - TP_ALIAS_FIRST];
    return -1;
}

static s32 tpAliasOn(s32 roomnum)
{
    if (s_tpAliasMode < 0)
    {
        const char *e = getenv("GE_TRAINV4C_EXTROM");   /* test only: 0 = v4b behaviour, 2 = scenery too */
        /* v4g: on again - the exterior keeps the ROM look; with HQ on its alias numbers get
         * Data/Textures/Train/t035xx.bmp = 4x Scale4x upscales of exactly those ROM textures */
        s_tpAliasMode = (e != NULL && e[0] == '0') ? 0 : (e != NULL && e[0] == '2') ? 2 : 1;
    }
    return s_tpAliasMode && s_tpTrainLvl && s_tpHq && roomnum >= 53 && roomnum <= 55;
}

/* rewrite the train-body G_SETTEX words in [from, to) to their alias numbers */
static s32 tpAliasDl(u8 *dst, s32 from, s32 to)
{
    s32 i, k, n = 0;
    for (i = from; i + 8 <= to; i += 8)
    {
        u8 *c = dst + i;
        u32 t;
        if (c[0] != 0xc0) continue;
        t = ((u32) (c[6] & 0x0f) << 8) | c[7];
        for (k = 0; k < (s_tpAliasMode == 2 ? TP_NALIAS : TP_NBODY); k++)
            if (kTpBodyTex[k] == t)
            {
                const u32 a = TP_ALIAS_FIRST + (u32) k;
                c[6] = (u8) ((c[6] & 0xf0) | (a >> 8));
                c[7] = (u8) (a & 0xff);
                n++;
                break;
            }
    }
    return n;
}

static s32 tpEndDl(const u8 *dst, s32 expanded)
{
    s32 i;
    for (i = 0; i + 8 <= expanded; i += 8)
        if (dst[i] == 0xb8) return i;
    return expanded;
}

/* drop listed ROM tri4 slots (gdl words must still match, else nothing is touched) */
static s32 tpDropTris(u8 *dst, s32 lim, const u32 (*rem)[5], s32 nrem, u32 sec)
{
    s32 i, n = 0;
    for (i = 0; i < nrem; i++)
    {
        s32 o = (s32) rem[i][1];
        u8 *c = dst + o;
        u32 w0, w1;
        if (rem[i][0] != sec) continue;
        if (o < 0 || o + 8 > lim || (o & 7)) return -1;
        w0 = ((u32) c[0] << 24) | ((u32) c[1] << 16) | ((u32) c[2] << 8) | c[3];
        w1 = ((u32) c[4] << 24) | ((u32) c[5] << 16) | ((u32) c[6] << 8) | c[7];
        if (w0 != rem[i][3] || w1 != rem[i][4]) return -1;
    }
    for (i = 0; i < nrem; i++)
    {
        u8 *c;
        s32 k;
        u32 w0, w1;
        if (rem[i][0] != sec) continue;
        c = dst + rem[i][1];
        k = (s32) rem[i][2];
        w0 = ((u32) c[0] << 24) | ((u32) c[1] << 16) | ((u32) c[2] << 8) | c[3];
        w1 = ((u32) c[4] << 24) | ((u32) c[5] << 16) | ((u32) c[6] << 8) | c[7];
        w0 &= ~(0xfu << (k * 4));
        w1 &= ~(0xffu << (k * 8));
        c[0] = w0 >> 24; c[1] = w0 >> 16; c[2] = w0 >> 8; c[3] = w0;
        c[4] = w1 >> 24; c[5] = w1 >> 16; c[6] = w1 >> 8; c[7] = w1;
        n++;
    }
    return n;
}

/* copy our DL in front of the enddl at `at` (vtex -> ROM fallback when HQ is off) */
static void tpPutDl(u8 *dst, s32 at, s32 expanded, const u32 (*dl)[2], s32 ndl)
{
    s32 i;
    memmove(dst + at + ndl * 8, dst + at, expanded - at);
    for (i = 0; i < ndl; i++)
    {
        u8 *c = dst + at + i * 8;
        u32 a = dl[i][0], b = dl[i][1];
        if ((a >> 24) == 0xc0 && (b & 0xfff) >= TP_VTEX_FIRST && (b & 0xfff) < TP_VTEX_FIRST + TP_VTEX_COUNT && !tpVTexOn())
        {
            const u16 rom = kTpVTexFallback[(b & 0xfff) - TP_VTEX_FIRST];
            b = (b & ~0xfffu) | rom;
            if (rom == 0x595 && i > 0 && (dl[i - 1][0] >> 24) == 0xfc)
            {   /* the floor texture's v1 combine mode */
                u8 *pc = c - 8;
                pc[4] = 0x1f; pc[5] = 0xfc; pc[6] = 0x93; pc[7] = 0xfc;
            }
        }
        c[0] = a >> 24; c[1] = a >> 16; c[2] = a >> 8; c[3] = a;
        c[4] = b >> 24; c[5] = b >> 16; c[6] = b >> 8; c[7] = b;
    }
}

/* ------------------------------------------ v4p3: intro rolling wheels --
 * The ROM wheels are flat decals (t1438: bogie frame + concentric rings, the
 * secondary lists of rooms 53/54/55) - rings look the same at every angle.
 * port_trainpatch_wheels.h (gen_wheels.py) has one disc per decal wheel
 * (12-gon fan, 1 raw unit outside the decal, the decal's ellipse and vertex
 * colours) and a 32x32 texture from the ROM rings with three holes and a hub.
 * The discs are appended to the room's vertices/primary DL but stay collapsed
 * to their centre point (invisible, ROM look) except during the intro, where
 * tpWhlApply opens them and turns their UVs with the distance the train has
 * driven. GE_TRAINV4P3_WHEELS=0: no discs. */
#define TP_WHL_NV (TP_WHL_SEG + 1)
extern void portRoomCacheRoomFreed(s32 room);
/* v4p6/v4p7 waited for the render thread before rewriting intro vertices
 * (the scenery shift raced the draw at tickhz != 60 = image shake). That wait
 * is gone in v4p9: Rudi measured ~1 s keyboard lag in gameplay on Windows with
 * v4p6+ vs none with v4p5, same ini - the wait is the only gameplay-adjacent
 * change in that range, so it is removed. Intro jitter is solved by per-frame
 * vertex snapshots instead (portTrainVtxSeg). */
static s32 s_tpIntroSeen;
/* v4p9: the render thread (render_thread auto = on whenever tickhz != 60)
 * draws frame k while the game thread already runs tick k+1, and the intro
 * rewrites the vertices of rooms 52..57 every tick (scenery shift, wheels).
 * Instead of waiting for the renderer (v4p6/v4p7), each frame built during the
 * intro points the room's vertex segment at its own copy: a ring of 4 slots
 * per room. With the single-slot hand-off at most 2 earlier frames are still
 * in flight (one drawing, one queued), so a slot is never rewritten while it
 * is read. Outside the intro, or without the render thread, the ROM buffer is
 * used as before (gameplay unchanged). GE_TRAINV4P9_SNAP=0: off (A/B). */
#define TP_SNAP_N 4
void *portTrainVtxSeg(s32 room, void *vtx)
{
    extern s32 portRenderAsyncActive(void);
    extern u32 portRenderSubmitCount(void);
    static s32 off = -1;
    static u8 *ring[6][TP_SNAP_N];
    static s32 cap[6][TP_SNAP_N];
    static u32 key[6][TP_SNAP_N];
    s32 r, k, n;
    u32 fr;
    if (off < 0) { const char *e = getenv("GE_TRAINV4P9_SNAP"); off = e != NULL && e[0] == '0'; }
    if (off || !s_tpTrainLvl || !s_tpIntroSeen || vtx == NULL || room < 52 || room > 57 || !portRenderAsyncActive()) return vtx;
    r = room - 52;
    n = (s32) g_BgRoomInfo[room].usize_point_index_binary;
    if (n <= 0) return vtx;
    fr = portRenderSubmitCount();
    k = (s32) (fr % TP_SNAP_N);
    if (cap[r][k] < n)
    {   /* the old buffer may still be read by a frame in flight: never freed */
        u8 *nb = (u8 *) malloc((size_t) n);
        if (nb == NULL) return vtx;
        ring[r][k] = nb; cap[r][k] = n; key[r][k] = fr + 1u;
    }
    if (key[r][k] != fr || ring[r][k] == NULL)
    {   /* once per frame and room (primary and translucent lists share it) */
        memcpy(ring[r][k], vtx, (size_t) n);
        key[r][k] = fr;
    }
    return ring[r][k];
}
static s32 s_tpWhlOff[3] = { -1, -1, -1 };   /* rooms 53/54/55: byte offset of disc 0 in the vertex buffer */
static s32 s_tpWhlPend[3];
static s32 tpWhlOn(void)
{
    static s32 on = -1;
    if (on < 0) { const char *e = getenv("GE_TRAINV4P3_WHEELS"); on = !(e && e[0] == '0'); }
    return on && s_tpLevel && tpVTexOn();
}
static s32 tpWhlRnd(f32 x) { return (s32) (x >= 0.0f ? x + 0.5f : x - 0.5f); }
static s32 tpWhlRoomIdx(s32 roomnum) { return roomnum >= 53 && roomnum <= 55 ? roomnum - 53 : -1; }

/* write the discs of one room: open = 0 -> all vertices on the centre */
static void tpWhlWrite(u8 *vb, s32 roomnum, s32 open, f32 ang)
{
    s32 w, k, n = 0;
    const f32 ca = cosf(ang), sa = sinf(ang);
    for (w = 0; w < TP_WHL_N; w++)
    {
        const s16 *d = kTpWhl[w];
        const f32 cx = d[1] * 0.25f, cy = d[2] * 0.25f, rx = d[4] / 16.0f, ry = d[5] / 16.0f;
        if (d[0] != roomnum) continue;
        for (k = 0; k < TP_WHL_NV; k++)
        {
            u8 *b = vb + (n * TP_WHL_NV + k) * 16;
            s16 *h = (s16 *) b;
            f32 a = 0.0f, c = 0.0f, x = cx, y = cy, u, v;
            if (k > 0 && open)
            {
                const f32 t = 6.2831853f * (f32) (k - 1) / (f32) TP_WHL_SEG;
                x = (f32) tpWhlRnd(cx + rx * cosf(t));
                y = (f32) tpWhlRnd(cy + ry * sinf(t));
                if (y < (f32) d[6]) y = (f32) d[6];   /* flat on the rail */
                a = (x - cx) / rx; c = (y - cy) / ry;
            }
            u = a * ca - c * sa; v = a * sa + c * ca;   /* texture turned by ang */
            h[0] = (s16) tpWhlRnd(x); h[1] = (s16) tpWhlRnd(y); h[2] = d[3];
            h[3] = 0;
            h[4] = (s16) ((16.0f + 12.0f * u) * 32.0f);
            h[5] = (s16) ((16.0f - 12.0f * v) * 32.0f);
            {   /* v4p4: the black-shaded rear car's discs get the lit first car's wheel colour */
                const u16 rg = (open && d[8] == 0) ? 6939 : (u16) d[8], ba = (open && d[8] == 0) ? 7167 : (u16) d[9];
                b[12] = (u8) (rg >> 8); b[13] = (u8) (rg & 0xff);
                b[14] = (u8) (ba >> 8); b[15] = (u8) (ba & 0xff);
            }
        }
        n++;
    }
}

static s32 tpWhlCount(s32 roomnum)
{
    s32 w, n = 0;
    for (w = 0; w < TP_WHL_N; w++) n += kTpWhl[w][0] == roomnum;
    return n;
}

static s32 tpCarAppend(s32 roomnum, u8 *dst, s32 len, s32 result);
static s32 tpRailAppend(s32 roomnum, u8 *dst, s32 len, s32 result);
static s32 tpWhlAppend(s32 roomnum, u8 *dst, s32 len, s32 result)
{
    const s32 ri = tpWhlRoomIdx(roomnum);
    s32 n, bytes;
    if (ri < 0) return result;
    s_tpWhlPend[ri] = 0;
    s_tpWhlOff[ri] = -1;
    if (!tpWhlOn() || (result & 15)) return result;
    n = tpWhlCount(roomnum);
    bytes = n * TP_WHL_NV * 16;
    if (n <= 0 || len < result + bytes + 0x800) { printf("trainv4p3: room%d wheels: no vtx space\n", roomnum); return result; }
    tpWhlWrite(dst + result, roomnum, 0, 0.0f);
    s_tpWhlOff[ri] = result;
    s_tpWhlPend[ri] = 1;
    return result + bytes;
}
s32 portTrainRoomVtx(s32 roomnum, u8 *dst, s32 len, s32 result)
{
    result = tpRoomVtx0(roomnum, dst, len, result);
    return tpRailAppend(roomnum, dst, len, tpCarAppend(roomnum, dst, len, tpWhlAppend(roomnum, dst, len, result)));
}

/* v4p5: intro-only exteriors of cars D, C, B, A (port_trainpatch_cars.h, from the
 * Depot train car).  Appended to room 53 after the discs, collapsed to one point
 * (invisible) except during the intro.  GE_TRAINV4P5_CARS=0: none. */
#include "port_trainpatch_cars.h"
static s32 s_tpCarOff = -1, s_tpCarPend;
static s32 tpCarOn(void)
{
    static s32 on = -1;
    if (on < 0) { const char *e = getenv("GE_TRAINV4P5_CARS"); on = !(e && e[0] == '0'); }
    return on && s_tpLevel && tpVTexOn();
}
static void tpCarVtx1(u8 *b, s32 c, s32 i, s32 open)
{
    const s16 *v = kTpCarVtx[c][open ? i : 0];
    s16 *h = (s16 *) b;
    h[0] = v[0]; h[1] = v[1]; h[2] = v[2];
    h[3] = kTpCarVtx[c][i][3]; h[4] = kTpCarVtx[c][i][4]; h[5] = kTpCarVtx[c][i][5];
    memcpy(b + 12, kTpCarCol[i], 4);
}
static void tpCarWrite(u8 *vb, s32 open)
{
    s32 c, i;
    for (c = 0; c < TP_CAR_N; c++)
        for (i = 0; i < TP_CAR_NV; i++) tpCarVtx1(vb + (c * TP_CAR_NV + i) * 16, c, i, open);
}
static s32 tpCarAppend(s32 roomnum, u8 *dst, s32 len, s32 result)
{
    const s32 bytes = TP_CAR_N * TP_CAR_NV * 16;
    if (roomnum != 53) return result;
    s_tpCarPend = 0; s_tpCarOff = -1;
    if (!tpCarOn() || (result & 15)) return result;
    if (len < result + bytes + 0x800) { printf("trainv4p5: room53 cars: no vtx space (%d)\n", len); return result; }
    tpCarWrite(dst + result, 0);
    s_tpCarOff = result; s_tpCarPend = 1;
    return result + bytes;
}
static s32 tpCarGdl(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded)
{
    static u32 dl[TP_CAR_NDL + 1][2];
    s32 c, i, at, tot = 0;
    if (roomnum != 53 || !s_tpCarPend) return expanded;
    s_tpCarPend = 0;
    for (c = 0; c < TP_CAR_N; c++)
    {
        at = tpEndDl(dst, expanded);
        if (s_tpCarOff < 0 || at < 0 || at >= expanded || dst[at] != 0xb8 || expanded + (TP_CAR_NDL + 1) * 8 + 0x40 > allocsize)
        { printf("trainv4p5: room53 cars: no enddl/space\n"); s_tpCarOff = -1; return expanded; }
        for (i = 0; i < TP_CAR_NDL; i++)
        {
            dl[i][0] = kTpCarDl[i][0];
            dl[i][1] = (kTpCarDl[i][0] >> 24) == 0x04 ? 0x0e000000u + (u32) (s_tpCarOff + c * TP_CAR_NV * 16) + kTpCarDl[i][1] : kTpCarDl[i][1];
        }
        dl[i][0] = 0xe7000000u; dl[i][1] = 0;   /* pipe sync after the Depot render modes */
        tpPutDl(dst, at, expanded, (const u32 (*)[2]) dl, TP_CAR_NDL + 1);
        expanded += (TP_CAR_NDL + 1) * 8; tot += TP_CAR_NDL + 1;
    }
    printf("trainv4p5: room53: %d intro car exteriors (%d vtx, +%d dl cmds, collapsed until the intro)\n", TP_CAR_N, TP_CAR_N * TP_CAR_NV, tot);
    return expanded;
}
static void tpCarApply(s32 open)
{
    s_room_info *rinfo = &g_BgRoomInfo[53];
    u8 *vb = (u8 *) rinfo->vertices, ref[2][16];
    if (s_tpCarOff < 0 || vb == NULL || !rinfo->model_bin_loaded) return;
    tpCarVtx1(ref[0], 0, 0, 0); tpCarVtx1(ref[1], 0, 1, 0);
    if (memcmp(vb + s_tpCarOff, ref[0], 16) != 0) return;            /* not our buffer */
    tpCarVtx1(ref[1], 0, 1, open);
    if (memcmp(vb + s_tpCarOff + 16, ref[1], 16) == 0) return;   /* already in that state */
    if (open) tpCarVtx1(ref[0], 0, 0, 1);
    tpCarWrite(vb + s_tpCarOff, open);
    portRoomCacheRoomFreed(53);
}

static s32 tpWhlGdl(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded)
{
    static u32 dl[4 + 16 * 4][2];
    const s32 ri = tpWhlRoomIdx(roomnum);
    s32 n, w, k, nd = 0, at;
    if (ri < 0 || !s_tpWhlPend[ri]) return expanded;
    s_tpWhlPend[ri] = 0;
    n = tpWhlCount(roomnum);
    if (n > 16 || s_tpWhlOff[ri] < 0) { s_tpWhlOff[ri] = -1; return expanded; }
    at = tpEndDl(dst, expanded);
    if (at < 0 || at >= expanded || dst[at] != 0xb8 || expanded + (4 + n * 4) * 8 + 0x40 > allocsize)
    { printf("trainv4p3: room%d wheels: no enddl/space\n", roomnum); s_tpWhlOff[ri] = -1; return expanded; }
    dl[nd][0] = 0xe7000000u; dl[nd++][1] = 0;
    dl[nd][0] = 0xfc26a004u; dl[nd++][1] = 0x1f1093ffu;
    dl[nd][0] = 0xbb002801u; dl[nd++][1] = 0xffffffffu;
    dl[nd][0] = 0xc0080002u; dl[nd++][1] = TP_WHL_TEX;
    for (w = 0; w < n; w++)
    {
        s32 side = 1, m = 0, ww;
        for (ww = 0; ww < TP_WHL_N; ww++) if (kTpWhl[ww][0] == roomnum && m++ == w) { side = kTpWhl[ww][7]; break; }
        dl[nd][0] = 0x04000000u | ((u32) (TP_WHL_NV - 1) << 20) | (u32) (TP_WHL_NV * 16);
        dl[nd++][1] = 0x0e000000u + (u32) (s_tpWhlOff[ri] + w * TP_WHL_NV * 16);
        for (k = 0; k < 3; k++)
        {   /* tri4: 4 fan triangles (0, a, b), CCW seen from outside */
            u32 w0 = 0xb1000000u, w1 = 0;
            s32 j;
            for (j = 0; j < 4; j++)
            {
                const s32 a = 1 + k * 4 + j, b = a % TP_WHL_SEG + 1;
                const s32 p = side > 0 ? a : b, q = side > 0 ? b : a;
                w1 |= (u32) ((p & 0xf) << 4 | 0) << (8 * j);    /* x = centre 0, y = p */
                w0 |= (u32) (q & 0xf) << (4 * j);               /* z = q */
            }
            dl[nd][0] = w0; dl[nd++][1] = w1;
        }
    }
    tpPutDl(dst, at, expanded, (const u32 (*)[2]) dl, nd);
    printf("trainv4p3: room%d: %d intro wheel discs (+%d dl cmds, collapsed until the intro)\n", roomnum, n, nd);
    return expanded + nd * 8;
}

/* intro: open + turn (open = 1) or collapse (open = 0) the discs of the loaded rooms */
static void tpWhlApply(s32 open, f32 ang)
{
    s32 ri;
    for (ri = 0; ri < 3; ri++)
    {
        const s32 room = 53 + ri;
        s_room_info *rinfo = &g_BgRoomInfo[room];
        u8 *vb = (u8 *) rinfo->vertices;
        const s16 *d0 = NULL;
        s32 w;
        if (s_tpWhlOff[ri] < 0 || vb == NULL || !rinfo->model_bin_loaded) continue;
        for (w = 0; w < TP_WHL_N && d0 == NULL; w++) if (kTpWhl[w][0] == room) d0 = kTpWhl[w];
        if (d0 == NULL || ((s16 *) (vb + s_tpWhlOff[ri]))[2] != d0[3]) continue;   /* not our buffer */
        tpWhlWrite(vb + s_tpWhlOff[ri], room, open, ang);
        portRoomCacheRoomFreed(room);
    }
}


/* v4p14: intro steel rail profile (port_trainpatch_rails.h). Room 53 only;
 * continuous I-beam with ROM tex 1082. Collapsed until intro; slides +x with
 * scenery. GE_TRAINV4P14_RAILS=0 disables. */
#include "port_trainpatch_rails.h"
static s32 s_tpRailOff = -1, s_tpRailPend;
static s32 s_tpRailOpen = -1, s_tpRailO = 0x7fffffff;
static s32 tpRailOn(void)
{
    static s32 on = -1;
    if (on < 0) { const char *e = getenv("GE_TRAINV4P14_RAILS"); on = !(e && e[0] == '0'); }
    return on && s_tpLevel && tpVTexOn();
}
static void tpRailVtx1(u8 *b, s32 i, s32 open, s32 off)
{
    const s16 *v = kTpRailVtx[open ? i : 0];
    s16 *h = (s16 *) b;
    h[0] = (s16) (v[0] + (open ? off : 0));
    h[1] = v[1]; h[2] = v[2];
    h[3] = 0;
    h[4] = kTpRailVtx[i][3]; h[5] = kTpRailVtx[i][4];
    memcpy(b + 12, kTpRailCol[i], 4);
}
static void tpRailWrite(u8 *vb, s32 open, s32 off)
{
    s32 i;
    for (i = 0; i < TP_RAIL_NV; i++) tpRailVtx1(vb + i * 16, i, open, off);
}
static s32 tpRailAppend(s32 roomnum, u8 *dst, s32 len, s32 result)
{
    const s32 bytes = TP_RAIL_NV * 16;
    if (roomnum != 53) return result;
    s_tpRailPend = 0; s_tpRailOff = -1; s_tpRailOpen = -1; s_tpRailO = 0x7fffffff;
    if (!tpRailOn() || (result & 15)) return result;
    if (len < result + bytes + 0x800)
    {
        printf("trainv4p14: room53 rails: no vtx space (%d need %d)\n", len, result + bytes + 0x800);
        return result;
    }
    tpRailWrite(dst + result, 0, 0);
    s_tpRailOff = result; s_tpRailPend = 1; s_tpRailOpen = 0; s_tpRailO = 0;
    return result + bytes;
}
static s32 tpRailGdl(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded)
{
    static u32 dl[TP_RAIL_NDL + 1][2];
    s32 i, at, need;
    if (roomnum != 53 || !s_tpRailPend) return expanded;
    s_tpRailPend = 0;
    at = tpEndDl(dst, expanded);
    need = (TP_RAIL_NDL + 1) * 8;
    if (s_tpRailOff < 0 || at < 0 || at >= expanded || dst[at] != 0xb8 || expanded + need + 0x40 > allocsize)
    {
        printf("trainv4p14: room53 rails: no enddl/space (alloc %d used %d need +%d)\n",
               allocsize, expanded, need);
        s_tpRailOff = -1;
        return expanded;
    }
    for (i = 0; i < TP_RAIL_NDL; i++)
    {
        dl[i][0] = kTpRailDl[i][0];
        dl[i][1] = (kTpRailDl[i][0] >> 24) == 0x04
            ? 0x0e000000u + (u32) s_tpRailOff + (kTpRailDl[i][1] & 0x00ffffffu)
            : kTpRailDl[i][1];
    }
    dl[i][0] = 0xe7000000u; dl[i][1] = 0;
    tpPutDl(dst, at, expanded, (const u32 (*)[2]) dl, TP_RAIL_NDL + 1);
    expanded += need;
    printf("trainv4p14: room53: intro steel rails (%d vtx, +%d dl cmds, collapsed until the intro)\n",
           TP_RAIL_NV, TP_RAIL_NDL + 1);
    return expanded;
}
static void tpRailApply(s32 open, s32 off)
{
    s_room_info *rinfo = &g_BgRoomInfo[53];
    u8 *vb = (u8 *) rinfo->vertices, ref[16];
    if (s_tpRailOff < 0 || vb == NULL || !rinfo->model_bin_loaded) return;
    if (s_tpRailOpen == open && s_tpRailO == off) return;
    tpRailVtx1(ref, 0, s_tpRailOpen > 0, s_tpRailOpen > 0 ? s_tpRailO : 0);
    if (memcmp(vb + s_tpRailOff, ref, 16) != 0) return;
    tpRailWrite(vb + s_tpRailOff, open, off);
    s_tpRailOpen = open; s_tpRailO = off;
    portRoomCacheRoomFreed(53);
}

static s32 s_tpR55SecWant;
static s32 tpRoomGdl(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded);
static s32 tpRoomGdlA(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded);
s32 portTrainRoomGdl(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded)
{
    return tpRailGdl(roomnum, dst, allocsize, tpCarGdl(roomnum, dst, allocsize, tpWhlGdl(roomnum, dst, allocsize, tpRoomGdlA(roomnum, dst, allocsize, expanded))));
}
static s32 tpRoomGdlA(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded)
{
    s32 rom = 0, ours = 0, at, out;
    if (!tpAliasOn(roomnum)) return tpRoomGdl(roomnum, dst, allocsize, expanded);
    at = tpEndDl(dst, expanded);
    rom = tpAliasDl(dst, 0, at);                 /* the ROM room's own faces */
    out = tpRoomGdl(roomnum, dst, allocsize, expanded);
    if (out > expanded)                          /* our DL went in at `at`: its ROM-textured pieces */
        ours = tpAliasDl(dst, at, at + (out - expanded));   /* (loco rear/deck, heli-car roof flaps) */
    printf("trainv4c: room%d exterior: %d+%d ROM-texture settex -> ROM aliases\n", roomnum, rom, ours);
    return out;
}

static s32 tpRoomGdl(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded)
{
    s32 i, at = -1;
    if (roomnum == TP_ROOM_LOCO)
    {
        s32 n;
        if (!s_tpR55VtxOk) return expanded;
        s_tpR55VtxOk = 0;
        for (i = 0; i + 8 <= expanded; i += 8)
            if (dst[i] == 0xb8) { at = i; break; }
        if (at < 0) { printf("trainv4: room55 gdl: no enddl\n"); return expanded; }
        if (expanded + TP_R55_NDL * 8 + 0x40 > allocsize) { printf("trainv4: room55 gdl: no space (%d)\n", allocsize); return expanded; }
        n = tpDropTris(dst, at, kTpR55Rem, TP_R55_NREM, 0);
        if (n < 0) { printf("trainv4: room55 gdl: ROM loco triangles not as expected - new loco not added\n"); return expanded; }
        tpPutDl(dst, at, expanded, kTpR55Dl, TP_R55_NDL);
        s_tpR55Live = 1;
        s_tpR55SecWant = 1;
        printf("trainv4: room55 loco: -%d ROM tris (pri), +%d vtx, +%d dl cmds @%d (gdl alloc %d, used %d)\n",
               n, TP_R55_NVTX, TP_R55_NDL, at / 8, allocsize, expanded + TP_R55_NDL * 8);
        return expanded + TP_R55_NDL * 8;
    }
    if (roomnum == TP_ROOM_EXT)
    {
        if (!s_tpR53VtxOk) return expanded;
        s_tpR53VtxOk = 0;
        for (i = 0; i + 8 <= expanded; i += 8)
            if (dst[i] == 0xb8) { at = i; break; }
        if (at < 0 || expanded + TP_R53_NDL * 8 + 0x40 > allocsize) { printf("trainv4: room53 gdl: no enddl/space\n"); return expanded; }
        tpPutDl(dst, at, expanded, kTpR53Dl, TP_R53_NDL);
        printf("trainv4: room53 exterior: +%d vtx, +%d dl cmds (-z car skins)\n", TP_R53_NVTX, TP_R53_NDL);
        return expanded + TP_R53_NDL * 8;
    }
    if (roomnum != TP_ROOM_CAR || !s_tpVtxOk) return expanded;
    s_tpVtxOk = 0;
    for (i = 0; i + 8 <= expanded; i += 8)
        if (dst[i] == 0xb8) { at = i; break; }
    if (at < 0) { printf("trainv1: room54 gdl: no enddl\n"); return expanded; }
    if (expanded + TP_R54_NDL * 8 + 0x40 > allocsize) { printf("trainv1: room54 gdl: no space\n"); return expanded; }
#if TP_R54_NREM > 0
    {   /* drop the ROM's one-sided roof flaps (replaced by the animated slabs):
         * every listed tri4 must still hold its original words, else none is touched */
        s32 ok = 1;
        for (i = 0; i < TP_R54_NREM && ok; i++)
        {
            s32 o = (s32) kTpR54Rem[i][1];
            u8 *c = dst + o;
            u32 w0, w1;
            if (kTpR54Rem[i][0] != 0 || o < 0 || o + 8 > at || (o & 7)) { ok = 0; break; }
            w0 = ((u32) c[0] << 24) | ((u32) c[1] << 16) | ((u32) c[2] << 8) | c[3];
            w1 = ((u32) c[4] << 24) | ((u32) c[5] << 16) | ((u32) c[6] << 8) | c[7];
            if (w0 != kTpR54Rem[i][3] || w1 != kTpR54Rem[i][4]) ok = 0;
        }
        if (ok)
        {
            for (i = 0; i < TP_R54_NREM; i++)
            {
                u8 *c = dst + kTpR54Rem[i][1];
                s32 k = (s32) kTpR54Rem[i][2];
                u32 w0 = ((u32) c[0] << 24) | ((u32) c[1] << 16) | ((u32) c[2] << 8) | c[3];
                u32 w1 = ((u32) c[4] << 24) | ((u32) c[5] << 16) | ((u32) c[6] << 8) | c[7];
                w0 &= ~(0xfu << (k * 4));
                w1 &= ~(0xffu << (k * 8));
                c[0] = w0 >> 24; c[1] = w0 >> 16; c[2] = w0 >> 8; c[3] = w0;
                c[4] = w1 >> 24; c[5] = w1 >> 16; c[6] = w1 >> 8; c[7] = w1;
            }
        }
        else printf("trainv2: room54 gdl: ROM flap triangles not as expected - kept\n");
    }
#endif
    tpPutDl(dst, at, expanded, kTpR54Dl, TP_R54_NDL);
    s_tpR54Live = 1;
    printf("trainv1: room54 interior: +%d vtx, +%d dl cmds @%d\n", TP_R54_NVTX, TP_R54_NDL, at / 8);
    return expanded + TP_R54_NDL * 8;
}

/* bg.c bgLoadRoomSecondaryGdl: the ROM loco's xlu/secondary tris go too
 * (only when the primary hook put the new loco in) */
s32 portTrainRoomSecGdl(s32 roomnum, u8 *dst, s32 expanded)
{
    s32 n;
    if (tpAliasOn(roomnum))
        printf("trainv4c: room%d sec: %d ROM-texture settex -> ROM aliases\n", roomnum, tpAliasDl(dst, 0, tpEndDl(dst, expanded)));
    if (roomnum != TP_ROOM_LOCO || !s_tpLevel || !s_tpR55SecWant || !s_tpR55Live) return expanded;
    s_tpR55SecWant = 0;
    n = tpDropTris(dst, expanded, kTpR55Rem, TP_R55_NREM, 1);
    printf("trainv4: room55 sec gdl: %s%d ROM tris\n", n < 0 ? "NOT as expected, kept " : "-", n < 0 ? 0 : n);
    return expanded;
}

/* -------------------------------------------------------------- AI lists -- */

static u8 kTpCtl[] = {
    chr_flags_set_on(0x45, 0x10000000)
    chr_flags_set_on(0x48, 0x10000000)
    /* v3b: door 348 is locked by the heli wagon key (Trevelyan drops it) */
    door_unset_lock(0x2f, 0x01)
    door_set_lock(0x2f, TP_KEYBIT)
    label(0x06)
    ai_sleep
    if_objective_bitfield_is_set_on(0x00080000, 0x01)
    goto_first(0x06)
    label(0x01)
    /* v4h (Rudi: on 007 the shutters stayed down, no way into the heli
     * wagon/cab): every flow - Trevelyan provoked (0x200), Ourumov shot
     * (0x100), Xenia shot (0x400) or the talk timer ran out (0x800 only) -
     * now takes the heli flight. v4f sent all but the 0x200 flow into the ROM
     * ai_29: end doors 0/1 shut for good and 348 locked. */
    label(0x3a)
    local_timer_reset_start
    label(0x14)
    ai_sleep
    if_local_timer_greater_than(0xb40000, 0x01)
    goto_first(0x14)
    label(0x01)
    /* original ai_29 minus door_close(0)/(1): the shutters stay open */
    door_close(0x02)
    door_close(0x03)
    door_close(0x04)
    door_close(0x05)
    door_close(0x06)
    door_close(0x07)
    door_close(0x2e)
    /* wait until one of them flees */
    label(0x20)
    ai_sleep
    if_objective_bitfield_is_set_on(0x01000000, 0x21)
    if_objective_bitfield_is_set_on(0x02000000, 0x21)
    goto_first(0x20)
    label(0x21)
    door_unset_lock(0x2f, 0x01)
    door_open(0x2f)
    local_timer_reset_start
    /* both gone (fled+removed or never there)? 20 s fallback */
    label(0x22)
    ai_sleep
    /* (kept open for the runners by tpDoorGuard: never while Bond, without
     * the key, stands at the door) */
    if_chr_does_not_exist(0x45, 0x23)
    goto_next(0x24)
    label(0x23)
    if_chr_does_not_exist(0x48, 0x25)
    label(0x24)
    if_local_timer_greater_than(0xb00400, 0x26)
    goto_first(0x22)
    label(0x26)
    /* only force-remove someone who is already running away */
    if_objective_bitfield_is_set_on(0x01000000, 0x27)
    goto_next(0x28)
    label(0x27)
    chr_remove_instant(0x45)
    label(0x28)
    if_objective_bitfield_is_set_on(0x02000000, 0x29)
    goto_next(0x2a)
    label(0x29)
    chr_remove_instant(0x48)
    label(0x2a)
    goto_first(0x22)
    label(0x25)
    /* close behind them (not locked: Bond may open it any time), then arm the
     * heli: it takes off once door 348 is opened again / Bond is in the car */
    door_close(0x2f)
    local_timer_reset_start
    label(0x33)
    ai_sleep
    if_door_state_equal(0x2f, AI_DOOR_STATE_CLOSED, 0x34)
    if_bond_in_room_with_pad(TP_PAD_W, 0x34)
    if_local_timer_greater_than(0x2c0100, 0x34)
    goto_first(0x33)
    label(0x34)
    door_unset_lock(0x2f, 0x01)
    objective_bitfield_set_on(0x04000000)
    label(0x32)
    ai_sleep
    goto_first(0x32)
    ai_list_end
};

/* Trevelyan (entered from the end of ai_18) / Xenia: fight (invincible),
 * flee after NHITS hits (or 20 s), sprint through door 348 into the car and
 * vanish there. v3b: Xenia flees on the first hit with her original line
 * 0x900e "Wait for me Alec, I'm hit!"; Trevelyan takes 3 hits and drops the
 * heli wagon key (his concealed item) when he runs - also on the 20 s
 * fallback, so the key always comes. */
#define TP_FLEE_HEAD(NHITS)                                  \
    local_byte_1_set(0x00)                                   \
    local_timer_reset_start                                  \
    guard_try_fire_or_aim_at_target(0x0100, 0x0000, 0x01)    \
    label(0x01)                                              \
    label(0x06)                                              \
    ai_sleep                                                 \
    if_chr_was_shot_since_last_check(0xfd, 0x10)             \
    goto_next(0x11)                                          \
    label(0x10)                                              \
    local_byte_1_add(0x01)                                   \
    label(0x11)                                              \
    if_local_byte_1_less_than(NHITS, 0x12)                   \
    goto_next(0x1f)                                          \
    label(0x12)                                              \
    if_local_timer_greater_than(0xb00400, 0x20)              \
    if_guard_has_stopped_moving(0x13)                        \
    goto_first(0x06)                                         \
    label(0x13)                                              \
    guard_try_fire_or_aim_at_target(0x0100, 0x0000, 0x14)    \
    label(0x14)                                              \
    goto_first(0x06)

#define TP_FLEE_RUN(FLAG)                                    \
    objective_bitfield_set_on(FLAG)                          \
    local_timer_reset_start                                  \
    guard_sprints_to_pad(TP_PAD_W)                           \
    label(0x21)                                              \
    ai_sleep                                                 \
    if_chr_distance_to_pad_less_than(0xfd, 0x1000, TP_PAD_W, 0x22) \
    if_local_timer_greater_than(0x580200, 0x22)              \
    if_guard_has_stopped_moving(0x24)                        \
    goto_first(0x21)                                         \
    label(0x24)                                              \
    guard_sprints_to_pad(TP_PAD_W)                           \
    goto_first(0x21)                                         \
    label(0x22)                                              \
    chr_remove_instant(0xfd)                                 \
    label(0x25)                                              \
    ai_sleep                                                 \
    goto_first(0x25)                                         \
    ai_list_end

static u8 kTpTrev[] = {
    /* v4h: always the flight (v4f: ROM tail unless the 0x200 flow) */
    label(0x3a)
    TP_FLEE_HEAD(0x03)
    label(0x1f)
    label(0x20)
    chr_drop_all_concealed_items(0xfd)
    TP_FLEE_RUN(0x01000000)
};

static u8 kTpXenia[] = {
    guard_flags_set_on(0x00080000)
    label(0x04)
    ai_sleep
    if_objective_bitfield_is_set_on(0x00080000, 0x29)
    if_objective_bitfield_is_set_on(0x00010000, 0x29)
    if_objective_bitfield_is_set_on(0x00020000, 0x29)
    if_guard_shot_from_bond_missed(0x2a)
    if_chr_was_damaged_since_last_check(0xfd, 0x2a)
    goto_first(0x04)
    label(0x2a)
    objective_bitfield_set_on(0x00040000)
    objective_bitfield_set_on(0x00080000)
    label(0x29)
    /* v4h: always the flight (v4f: ROM ai_22 tail unless the 0x200 flow) */
    label(0x3a)
    TP_FLEE_HEAD(0x01)
    label(0x1f)
    text_print_top(0x0e90)
    label(0x20)
    TP_FLEE_RUN(0x02000000)
};

static u8 kTpHeli[] = {
    label(0x06)
    ai_sleep
    goto_first(0x06)
    ai_list_end
};

/* v3c: Natalya (ai_20, 0x415). In the ROM list her hack loop leaves the PC
 * for good in two cases, both long before the hack is finished:
 *  - Bond enters room 53 (pad 98) -> ai_21 "follow Bond" (never returns),
 *  - computer 0x29/0x2a destroyed (stray fire in the v3 fight) -> ai_27.
 * Here both branches only exist once the "Boris" objective is done (stage
 * flag 0x100, 00 Agent 0x200); then the ROM follow (room 53 -> ai_21 -> floor
 * escape) applies unchanged. While hacking she also walks back to pad 81 if
 * she was pushed/knocked away. Startup, timers, texts, objectives and her
 * vulnerability are the ROM's. */
static u8 kTpNat[] = {
    guard_flags_set_on(0x00080000)
    guard_flags_set_on(0x80000000)
    guard_surrenders
    label(0x06)
    ai_sleep
    if_objective_bitfield_is_set_on(0x00100000, 0x01)
    if_chr_does_not_exist(0x47, 0x02)
    if_chr_dying_or_dead(0x47, 0x02)
    goto_first(0x06)
    label(0x01)
    chr_hit_body_part_with_item_damage(0xfd, 0x08, 0x06)
    objective_bitfield_set_on(0x00400000)
    jump_to_ai_list(0xfd, 0x0100)
    label(0x02)
    guard_looks_around_self
    label(0x19)
    ai_sleep
    if_objective_bitfield_is_set_on(0x00080000, 0x01)
    goto_first(0x19)
    label(0x01)
    local_timer_reset_start
    label(0x12)
    ai_sleep
    if_local_timer_greater_than(0xb00400, 0x01)
    goto_first(0x12)
    label(0x01)
    guard_walks_to_pad(0x5100)
    label(0x04)
    ai_sleep
    /* v3c: follow Bond only after the hack */
    if_objective_bitfield_is_set_on(0x00000100, 0x3c)
    if_objective_bitfield_is_set_on(0x00000200, 0x3c)
    goto_next(0x3d)
    label(0x3c)
    if_bond_in_room_with_pad(0x6200, 0x08)
    label(0x3d)
    if_guard_is_on_screen(0x35)
    chr_try_teleporting_to_pad(0x46, 0x5100, 0x35)
    label(0x35)
    ai_sleep
    /* v3c: (ROM: wrecked computer -> ai_27) she keeps on hacking */
    if_game_difficulty_less_than(0x02, 0x35)
    if_local_timer_greater_than(0x941100, 0x2f)
    if_local_timer_greater_than(0x3c0f00, 0x2e)
    label(0x35)
    if_local_timer_greater_than(0xb80b00, 0x2d)
    if_local_timer_greater_than(0x600900, 0x2c)
    label(0x05)
    ai_sleep
    if_guard_has_stopped_moving(0x01)
    goto_first(0x04)
    label(0x01)
    /* v3c: pushed away from the PC: walk back first */
    if_objective_bitfield_is_set_on(0x00000100, 0x3e)
    if_objective_bitfield_is_set_on(0x00000200, 0x3e)
    if_chr_distance_to_pad_greater_than(0x46, 0x0f00, 0x5100, 0x3b)
    label(0x3e)
    random_generate_seed
    if_random_seed_greater_than(0x64, 0x01)
    guard_play_animation(0xac00, 0x0000, 0x4500, 0x00, 0x10)
    objective_bitfield_set_on(0x00002000)
    goto_first(0x04)
    label(0x01)
    if_random_seed_greater_than(0x96, 0x01)
    guard_play_animation(0xad00, 0x0000, 0x4a00, 0x00, 0x10)
    objective_bitfield_set_on(0x00002000)
    goto_first(0x04)
    label(0x01)
    if_random_seed_greater_than(0xc8, 0x01)
    guard_play_animation(0xae00, 0x0000, 0x4f00, 0x00, 0x10)
    objective_bitfield_set_on(0x00002000)
    goto_first(0x04)
    label(0x01)
    guard_play_animation(0xaf00, 0x0000, 0x5900, 0x00, 0x10)
    objective_bitfield_set_on(0x00002000)
    goto_first(0x04)
    label(0x3b)
    guard_walks_to_pad(0x5100)
    goto_first(0x04)
    label(0x2c)
    if_local_timer_greater_than(0x9c0900, 0x01)
    text_print_top(0x1490)
    label(0x01)
    goto_first(0x05)
    label(0x2d)
    if_local_timer_greater_than(0xf40b00, 0x01)
    text_print_top(0x1590)
    objective_bitfield_set_on(0x00000100)
    label(0x01)
    goto_first(0x05)
    label(0x2e)
    if_local_timer_greater_than(0x780f00, 0x01)
    text_print_top(0x1690)
    label(0x01)
    goto_first(0x05)
    label(0x2f)
    if_local_timer_greater_than(0xd01100, 0x01)
    text_print_top(0x1790)
    objective_bitfield_set_on(0x00000200)
    label(0x01)
    goto_first(0x05)
    label(0x08)
    jump_to_ai_list(0xfd, 0x1604)
    ai_list_end
};
/* fragments of the ROM ai_20 that the replacement stands in for */
static const u8 kNat20A[] = { label(0x04) ai_sleep if_bond_in_room_with_pad(0x6200, 0x08) if_guard_is_on_screen(0x35) };
static const u8 kNat20B[] = { if_object_not_destroyed(0x2a, 0x35) goto_next(0x0a) };
static const u8 kNat20C[] = { label(0x2d) if_local_timer_greater_than(0xf40b00, 0x01) text_print_top(0x1590) objective_bitfield_set_on(0x00000100) };
static const u8 kNat20D[] = { label(0x08) jump_to_ai_list(0xfd, 0x1604) label(0x0a) jump_to_ai_list(0xfd, 0x1c04) ai_list_end };

static const u8 kPat18Tail[] = { jump_to_ai_list(0xfd, 0x0100) ai_list_end };
static const u8 kRep18Tail[] = { jump_to_ai_list(0xfd, 0x2004) ai_list_end };
/* v3b: ai_31 (train countdown) runs exactly as in the ROM again: 60 s on all
 * difficulties, lock sounds at 30/23 s, heli sound at 20 s (the v2 sound
 * patches are gone). */

static s32 tpListLen(u8 *l, s32 max)
{
    s32 off = 0;
    while (off < max)
    {
        s32 sz;
        if (l[off] == ai_list_end_ID) return off + 1;
        sz = chraiitemsize(l, off);
        if (sz <= 0) return -1;
        off += sz;
    }
    return -1;
}

/* replace one command-aligned occurrence of pat (same length) */
static s32 tpPatchCmd(u8 *l, s32 len, const u8 *pat, const u8 *rep, s32 n)
{
    s32 off = 0, hits = 0, at = -1;
    while (off < len)
    {
        if (off + n <= len && memcmp(l + off, pat, n) == 0) { hits++; at = off; }
        if (l[off] == ai_list_end_ID) break;
        off += chraiitemsize(l, off);
    }
    if (hits != 1) return 0;
    memcpy(l + at, rep, n);
    return 1;
}

/* command-aligned occurrences of pat */
static s32 tpCountCmd(const u8 *l, s32 len, const u8 *pat, s32 n)
{
    s32 off = 0, hits = 0;
    while (off < len)
    {
        if (off + n <= len && memcmp(l + off, pat, n) == 0) hits++;
        if (l[off] == ai_list_end_ID) break;
        off += chraiitemsize((u8 *) l, off);
    }
    return hits;
}

static AIRecord *tpFind(s32 id, s32 *idx)
{
    s32 i;
    for (i = 0; g_CurrentSetup.ailists[i].ailist != NULL; i++)
        if (g_CurrentSetup.ailists[i].ID == id) { if (idx) *idx = i; return g_CurrentSetup.ailists[i].ailist; }
    return NULL;
}

/* --------------------------------------------------------------- setup -- */

static u32 s_tpPd[0x10000];
static s32 s_tpExtraN, s_tpExtraW;
static PadRecord s_tpPads[TP_PAD_FLEE + 2];
static char s_tpPadName[] = "p_trainv1_car";
static void tpMusicReset(void);
static struct AircraftRecord *s_tpHeli;
static ObjectRecord *s_tpKey;          /* v3b: heli wagon key (Trevelyan's) */
static textoverride s_tpKeyTxt, s_tpDoorTxt;
static s32 s_tpCmdArm;                 /* v4m: a teleport command opened 348 for Bond - wagon entry may start the hatch */
static s32 s_tpKeyState;               /* 0 carried, 1 dropped, 2 picked up, 9 fallback */
static s32 s_tpKeyT, s_tpLockMsg;

static s32 s_hState, s_hInit, s_hOut;   /* v4h: s_hOut = take-off seen from outside (floor escape) */
static f32 s_hT, s_hY0, s_hPadY;
/* v4i (Rudi: "das oeffnen der luke und der heli animation soll immer
 * syncron sein"): ONE take-off clock s_hT (ticks, 60/s, game clock) drives
 * the roof hatches, their sound and the heli. The hatch/heli sounds are the
 * ROM ones of ai_31 (0x1003), on its channels and from its pad 0x47:
 *   t 0    0xd6 HEAVY_SLIDE_OPEN (ch 3) + 0xd8 HEAVY_SINGLE_LOOP (ch 1)  = countdown 30 s
 *   t 420  stop ch 1 + 0xd7 HEAVY_SLIDE_CLOSE (ch 2)                   = countdown 23 s
 *   t 600  0x3a HELI_RUN (ch 0), fading to 0 over 3600 ticks           = countdown 20 s
 * The hatches open over exactly t 0..420 (the slide sound, open clunk to
 * end-stop clunk); the heli phase (rotor spin-up, lift, departure: the v4h
 * trajectories) starts with the heli sound at TP_HELI_T.
 * s_hMode 1: started by ai_31 itself at 30 s - its sounds play untouched and
 *            s_hT is read off the countdown (1800 - countdown ticks), so the
 *            hatches/heli can never drift from them.
 * s_hMode 2: Bond entered the loco (new 007) before 30 s: the same sounds are
 *            played by us on s_hT (same ids/channels/pad), ai_31's suppressed.
 * s_hMode 3: fallback, Bond outside after the floor escape before 30 s (the
 *            outro would come first): as 2, heli phase right after the
 *            hatches (t 420) so the lift is still seen. */
#define TP_HATCH_T 420.0f
#define TP_HELI_T 600.0f
static s32 s_hMode, s_hSndPh;
static f32 s_hHeliT = TP_HELI_T;
static s32 s_tpBeacOn;                 /* beacon colours currently written */
static f32 s_tpDustT;                  /* last s_hT the dust schedule saw */
static Mtxf s_hBase;


/* ===================================== v4v: random soldier positions (007) ==
 * Each run the plain wagon soldiers (ailist 0x401/0x404, incl. the v4u extras)
 * draw their spot from a prepared set of floor pads of THEIR OWN wagon
 * (wagons 1-5; the Natalya/Trevelyan wagon, heli car and loco stay as built).
 * Never moved: key carriers, preset/patrol guards (0x407...), story chars. */
static const u16 kTpRndPad[] = { 1, 18, 14, 10, 11, 12, 13, 9, 27, 28, 25, 26, 22, 23,
                                 50, 42, 37, 39, 35, 41, 43, 46, 51,
                                 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66 };
static s32 tpWagonOfRoom(s32 r);
static s32 s_tpRndMoved;
static void tpRandomizeGuards(void)
{
    u16 pool[5][64]; s32 np[5] = { 0 };
    GuardRecord *gs[5][32]; s32 ng[5] = { 0 };
    u16 keych[16]; s32 nk = 0, w, i, k;
    u32 seed;
    const char *e = getenv("GE_TRAINV4V_SEED");
    PropDefHeaderRecord *h;
    seed = e ? (u32) atoi(e) : (u32) time(NULL) ^ (u32) clock() * 2654435761u;
    s_tpRndMoved = 0;
    for (h = (PropDefHeaderRecord *) s_tpPd; h->type != PROPDEF_END; h = (PropDefHeaderRecord *) ((u32 *) h + sizepropdef(h)))
        if (h->type == PROPDEF_KEY && (((u32 *) h)[2] & 0x4000) && nk < 16) keych[nk++] = (u16) (((u32 *) h)[1] >> 16);   /* pad field = carrier chr */
    for (h = (PropDefHeaderRecord *) s_tpPd; h->type != PROPDEF_END; h = (PropDefHeaderRecord *) ((u32 *) h + sizepropdef(h)))
    {
        GuardRecord *g = (GuardRecord *) h;
        PadRecord *q;
        if (h->type != PROPDEF_GUARD || g->BodyID != 17 || (g->AIListID != 0x401 && g->AIListID != 0x404)) continue;
        if (g->PadID >= TP_PAD_FLEE) continue;
        for (k = 0; k < nk && keych[k] != g->chrnum; k++) ;
        if (k < nk) continue;
        q = &g_CurrentSetup.pads[g->PadID];
        w = q->stan ? tpWagonOfRoom(q->stan->room) : 7;
        if (w > 4 || ng[w] >= 32) continue;
        gs[w][ng[w]++] = g;
        if (np[w] < 64) pool[w][np[w]++] = g->PadID;
    }
    for (i = 0; i < (s32) (sizeof(kTpRndPad) / sizeof(kTpRndPad[0])); i++)
    {
        PadRecord *q = &g_CurrentSetup.pads[kTpRndPad[i]];
        w = q->stan ? tpWagonOfRoom(q->stan->room) : 7;
        if (w > 4 || np[w] >= 64) continue;
        for (k = 0; k < np[w] && pool[w][k] != kTpRndPad[i]; k++) ;
        if (k == np[w]) pool[w][np[w]++] = kTpRndPad[i];
    }
    for (w = 0; w < 5; w++)
    {
        for (i = np[w] - 1; i > 0; i--)
        {   /* Fisher-Yates */
            u16 t;
            seed = seed * 1103515245u + 12345u;
            k = (s32) ((seed >> 8) % (u32) (i + 1));
            t = pool[w][i]; pool[w][i] = pool[w][k]; pool[w][k] = t;
        }
        for (i = 0; i < ng[w] && i < np[w]; i++)
        {
            if (gs[w][i]->PadID != pool[w][i]) s_tpRndMoved++;
            gs[w][i]->PadID = pool[w][i];
        }
    }
    printf("trainv4v: soldier spots shuffled (%d moved; per wagon %d/%d %d/%d %d/%d %d/%d %d/%d)\n", s_tpRndMoved,
           ng[0], np[0], ng[1], np[1], ng[2], np[2], ng[3], np[3], ng[4], np[4]);
}

void portTrainSetup(void)
{
    static AIListRecord s_ai[1024];
    static u8 s_ai18[4096], s_ai31[4096];
    s32 i, n, i18 = -1, i20 = -1, i22 = -1, i29 = -1, i31 = -1, len;
    AIRecord *a18, *a31;
    DoorRecord *door348 = NULL;
    u32 *pd, *dw;
    s32 words, nrec, endw;
    PadRecord *pad;
    f32 s = get_room_data_float2();

    s_tpHeli = NULL;
    s_tpKey = NULL; s_tpKeyState = 0; s_tpKeyT = 0; s_tpLockMsg = 0; s_tpCmdArm = 0;
    s_hState = s_hInit = s_hOut = 0;
    s_hMode = 0; s_hSndPh = 0; s_hHeliT = TP_HELI_T; s_tpBeacOn = 0; s_tpDustT = -1;
    s_tpAlarmSnd = NULL; s_tpAlarmOn = 0; g_portAlarmRed = 0.0f; s_tpLGN = -1; tpNoiseReset(); tpHingeReset(); tpBoomReset();
    s_tpSetupOk = 0; s_tpHeliOk = 0; s_tpRomTrain = 0; s_tpDoor348 = NULL; s_tfDoor = NULL;
    g_portVtxFBase = NULL; tpV4kReset();
    tpMusicReset();
    if (!s_tpLevel) return;
    if (!s_tpStanOk || !s_tpPortalOk) { printf("trainv1: setup skipped (stan/portal patch missing)\n"); return; }
    if (g_CurrentSetup.ailists == NULL || g_CurrentSetup.propDefs == NULL || g_CurrentSetup.pads == NULL)
    { printf("trainv1: setup: missing tables\n"); return; }

    /* propdefs: index 348 = door at pad 158, no tag 47 */
    pd = (u32 *) g_CurrentSetup.propDefs;
    words = 0; nrec = 0;
    for (;;)
    {
        PropDefHeaderRecord *h = (PropDefHeaderRecord *)(pd + words);
        s32 sz;
        if (h->type == PROPDEF_END) break;
        if (nrec == TP_DOOR_IDX && h->type == PROPDEF_DOOR) door348 = (DoorRecord *) h;
        if (nrec == TP_DOOR_IDX && (h->type != PROPDEF_DOOR || ((ObjectRecord *) h)->pad != TP_DOOR_PAD))
        { printf("trainv1: setup: propdef 348 is not door@158\n"); return; }
        if (h->type == PROPDEF_TAG && ((TagObjectRecord *) h)->ID == TP_DOOR_TAG)
        { printf("trainv1: setup: tag 47 already used\n"); return; }
        sz = sizepropdef(h);
        if (sz <= 0 || words + sz > 0xF000) { printf("trainv1: setup: propdef walk failed\n"); return; }
        words += sz; nrec++;
    }
    if (nrec <= TP_DOOR_IDX) { printf("trainv1: setup: too few propdefs\n"); return; }
    {   /* test only: GE_TRAINV4H_AIDUMP=file writes every ROM ailist (id, len, bytes) */
        const char *e = getenv("GE_TRAINV4H_AIDUMP");
        FILE *f = e ? fopen(e, "wb") : NULL;
        if (f)
        {
            s32 k;
            for (k = 0; g_CurrentSetup.ailists[k].ailist != NULL; k++)
            {
                s32 l = tpListLen((u8 *) g_CurrentSetup.ailists[k].ailist, 8192);
                u16 h[2]; h[0] = (u16) g_CurrentSetup.ailists[k].ID; h[1] = (u16) (l < 0 ? 0 : l);
                fwrite(h, 2, 2, f);
                if (l > 0) fwrite(g_CurrentSetup.ailists[k].ailist, 1, l, f);
            }
            fclose(f);
            printf("trainv4h: ailists dumped to %s\n", e);
            {
                static const s32 pp[] = { 0x52, 0x53, 0x58, 0x5e, 0x62, 0xba, 0xcb, 0x1d, 0x47 };
                for (k = 0; k < (s32) (sizeof pp / sizeof pp[0]); k++)
                {
                    PadRecord *q = &g_CurrentSetup.pads[pp[k]];
                    printf("trainv4h: pad 0x%x raw (%.1f %.1f %.1f) room %d\n", pp[k], q->pos.f[0] / s, q->pos.f[1] / s, q->pos.f[2] / s, q->stan ? (s32) q->stan->room : -1);
                }
            }
        }
    }
    {   /* v4f: the heli wagon + cab/loco (our new rooms, only reachable through
         * door 348) exist for the NEW 007 difficulty only. Every other
         * difficulty keeps the ROM AI/props/objectives untouched; 348 just
         * gets a key bit nobody carries, so it stays shut like in the ROM.
         * GE_TRAINV4F_ALLDIFF=1 (test only) = patch on every difficulty. */
        extern s32 portDiffIsHard(void);
        extern s32 g_portDiffMode;
        const char *e = getenv("GE_TRAINV4F_ALLDIFF");
        if (!portDiffIsHard() && !(e && e[0] == '1'))
        {
            if (door348) door348->keyflags |= TP_KEYBIT;
            s_tpRomTrain = 1; s_tpDoor348 = door348;
            printf("trainv4f: difficulty %d (mode %d) is not the new 007 - ROM train, door 348 locked (kf %x)\n",
                   (s32) lvlGetSelectedDifficulty(), (s32) g_portDiffMode, door348 ? (u32) door348->keyflags : 0u);
            {   /* v4h (Rudi: on Agent..00 Agent, outside after the escape with
                 * Natalya, no hatches opening, no heli): the heli alone - its
                 * propdef, pad TP_PAD_FLEE and the idle ailist - is added on
                 * these difficulties too; ROM AI/objectives stay untouched,
                 * 348 stays locked. portTrainHeliTick starts it. */
                s32 na, k, w2;
                for (na = 0; g_CurrentSetup.ailists[na].ailist != NULL; na++)
                    if (g_CurrentSetup.ailists[na].ID == TP_AI_HELI) { printf("trainv4h: heli ailist id taken\n"); return; }
                for (k = 0; k < 4096 && g_CurrentSetup.pads[k].plink != NULL; k++) {}
                w2 = sizepropdef((PropDefHeaderRecord *)(pd + words));
                if (w2 <= 0 || w2 > 8) w2 = 1;
                if (na + 2 > 1024 || k != TP_PAD_FLEE || words + 45 + w2 > 0x10000 || s_tpFleeTile == NULL ||
                    tpListLen(kTpHeli, sizeof(kTpHeli)) != (s32) sizeof(kTpHeli))
                { printf("trainv4h: heli setup skipped (ai %d pads %d)\n", na, k); return; }
                memcpy(s_ai, g_CurrentSetup.ailists, na * sizeof(AIListRecord));
                s_ai[na].ailist = (AIRecord *) kTpHeli; s_ai[na].ID = TP_AI_HELI;
                s_ai[na + 1].ailist = NULL; s_ai[na + 1].ID = 0;
                g_CurrentSetup.ailists = s_ai;
                memcpy(s_tpPd, pd, words * 4);
                dw = s_tpPd + words;
                memset(dw, 0, 45 * 4);
                dw[0] = _mkword(TP_HELI_SCALE, _mkshort(0, PROPDEF_AIRCRAFT));
                dw[1] = _mkword(283, TP_PAD_FLEE);
                dw[2] = 0x00020000;
                dw[3] = 0x0000C000;
                dw[29] = 1000u << 16;
                dw[32] = TP_AI_HELI;
                s_tpHeli = (struct AircraftRecord *) dw;
                dw += 45;
                memcpy(dw, pd + words, w2 * 4);
                g_CurrentSetup.propDefs = (PropDefHeaderRecord *) s_tpPd;
                memcpy(s_tpPads, g_CurrentSetup.pads, TP_PAD_FLEE * sizeof(PadRecord));
                s_tpPads[TP_PAD_FLEE + 1] = g_CurrentSetup.pads[TP_PAD_FLEE];
                g_CurrentSetup.pads = s_tpPads;
                pad = &g_CurrentSetup.pads[TP_PAD_FLEE];
                pad->plink = s_tpPadName;
                pad->pos.f[0] = -2570.0f * s; pad->pos.f[1] = 25.0f * s; pad->pos.f[2] = -30.0f * s;
                pad->up.f[0] = 0; pad->up.f[1] = 1; pad->up.f[2] = 0;
                pad->look.f[0] = -1; pad->look.f[1] = 0; pad->look.f[2] = 0;
                pad->stan = s_tpFleeTile;
                s_tpHeliOk = 1;
                printf("trainv4h: heli added on the ROM train (ailists %d+1, propdefs %d+1)\n", na, nrec);
            }
            return;
        }
    }
    endw = sizepropdef((PropDefHeaderRecord *)(pd + words));
    if (endw <= 0 || endw > 8) endw = 1;

    /* ailists */
    for (n = 0; g_CurrentSetup.ailists[n].ailist != NULL; n++)
    {
        s32 id = g_CurrentSetup.ailists[n].ID;
        if (id == 0x413) i18 = n;
        if (id == 0x415) i20 = n;
        if (id == 0x417) i22 = n;
        if (id == 0x1001) i29 = n;
        if (id == 0x1003) i31 = n;
        if (id == TP_AI_TREV || id == TP_AI_XENIA || id == TP_AI_HELI || id == TP_AI_CTLROM) { printf("trainv1: setup: ailist id taken\n"); return; }
    }
    if (i18 < 0 || i22 < 0 || i29 < 0 || i31 < 0 || n + 5 >= 1024) { printf("trainv1: setup: ailists missing\n"); return; }
    a18 = g_CurrentSetup.ailists[i18].ailist;
    a31 = g_CurrentSetup.ailists[i31].ailist;
    len = tpListLen((u8 *) a18, sizeof(s_ai18));
    if (len < (s32) sizeof(kPat18Tail) || memcmp((u8 *) a18 + len - sizeof(kPat18Tail), kPat18Tail, sizeof(kPat18Tail)) != 0)
    { printf("trainv1: setup: ai_18 tail changed\n"); return; }
    memcpy(s_ai18, a18, len);
    memcpy(s_ai18 + len - sizeof(kRep18Tail), kRep18Tail, sizeof(kRep18Tail));
    len = tpListLen((u8 *) a31, sizeof(s_ai31));
    if (len < 0) { printf("trainv1: setup: ai_31 walk\n"); return; }
    memcpy(s_ai31, a31, len);
    printf("trainv3b: ai_31 original (60 s countdown, ROM sound timing)\n");
    if (i20 >= 0 && getenv("GE_TRAINV3C_ROMNAT") != NULL) { printf("trainv3c: test: ROM ai_20 kept\n"); i20 = -1; }
    else if (i20 >= 0)
    {   /* v3c: Natalya stays at the PC until the hack is done */
        u8 *a20 = (u8 *) g_CurrentSetup.ailists[i20].ailist;
        s32 l20 = tpListLen(a20, 4096);
        if (l20 < 0 || tpCountCmd(a20, l20, kNat20A, sizeof(kNat20A)) != 1 || tpCountCmd(a20, l20, kNat20B, sizeof(kNat20B)) != 1 ||
            tpCountCmd(a20, l20, kNat20C, sizeof(kNat20C)) != 1 || tpCountCmd(a20, l20, kNat20D, sizeof(kNat20D)) != 1 ||
            tpListLen(kTpNat, sizeof(kTpNat)) != (s32) sizeof(kTpNat))
        { printf("trainv3c: ai_20 differs - Natalya left as in the ROM\n"); i20 = -1; }
        else printf("trainv3c: ai_20 patched (%d -> %d bytes): Natalya stays at the PC until the hack is done\n", l20, (s32) sizeof(kTpNat));
    }
    else printf("trainv3c: ai_20 missing\n");
    if (tpListLen(kTpCtl, sizeof(kTpCtl)) != (s32) sizeof(kTpCtl) || tpListLen(kTpTrev, sizeof(kTpTrev)) != (s32) sizeof(kTpTrev) ||
        tpListLen(kTpXenia, sizeof(kTpXenia)) != (s32) sizeof(kTpXenia) || tpListLen(kTpHeli, sizeof(kTpHeli)) != (s32) sizeof(kTpHeli))
    { printf("trainv1: setup: own ailists malformed\n"); return; }
    for (i = 0; i < 4096 && g_CurrentSetup.pads[i].plink != NULL; i++) {}
    if (i != TP_PAD_FLEE) { printf("trainv1: setup: pad count %d != %d\n", i, TP_PAD_FLEE); return; }

    /* ---- all checks passed: build copies ---- */
    memcpy(s_ai, g_CurrentSetup.ailists, n * sizeof(AIListRecord));
    s_ai[i18].ailist = (AIRecord *) s_ai18;
    if (i20 >= 0) s_ai[i20].ailist = (AIRecord *) kTpNat;
    s_ai[i22].ailist = (AIRecord *) kTpXenia;
    s_ai[i29].ailist = (AIRecord *) kTpCtl;
    s_ai[i31].ailist = (AIRecord *) s_ai31;
    s_ai[n].ailist = (AIRecord *) kTpTrev;  s_ai[n].ID = TP_AI_TREV;
    s_ai[n + 1].ailist = (AIRecord *) kTpXenia; s_ai[n + 1].ID = TP_AI_XENIA;
    s_ai[n + 2].ailist = (AIRecord *) kTpHeli;  s_ai[n + 2].ID = TP_AI_HELI;
    s_ai[n + 3].ailist = g_CurrentSetup.ailists[i29].ailist; s_ai[n + 3].ID = TP_AI_CTLROM;
    s_ai[n + 4].ailist = NULL; s_ai[n + 4].ID = 0;
    g_CurrentSetup.ailists = s_ai;

    memcpy(s_tpPd, pd, words * 4);
    dw = s_tpPd + words;
    /* Tiger helicopter, final (post-fixup) form */
    memset(dw, 0, 45 * 4);
    dw[0] = _mkword(TP_HELI_SCALE, _mkshort(0, PROPDEF_AIRCRAFT));
    dw[1] = _mkword(283, TP_PAD_FLEE);
    /* v4l: solid while parked (0x100 = collision block, hull polygon set in
     * tpHeliSolid) and shootable: no longer shoot-through (flags2 0x8000),
     * still invincible (0x20000) so it always takes off */
    dw[2] = 0x00020000 | 0x00000100;
    dw[3] = 0x00004000;
    dw[29] = 1000u << 16;
    dw[32] = TP_AI_HELI;
    s_tpHeli = (struct AircraftRecord *) dw;
    dw += 45;
    /* tag 47 -> propdef 348 */
    dw[0] = _mkword(0, _mkshort(0, PROPDEF_TAG));
    dw[1] = _mkword(TP_DOOR_TAG, (u16)(TP_DOOR_IDX - (nrec + 1)));
    dw[2] = 0; dw[3] = 0;
    dw += 4;
    /* v3b: the heli wagon key, carried (concealed) by Trevelyan; same form as
     * the ROM's train door key (propdef 167): model 243, assigned to chr */
    if (sizeof(KeyRecord) == TP_KEY_WORDS * 4)
    {
        memset(dw, 0, TP_KEY_WORDS * 4);
        dw[0] = _mkword(256, _mkshort(0, PROPDEF_KEY));
        dw[1] = _mkword(243, TP_TREV_ID);
        dw[2] = 0x00004000;          /* PROPFLAG_ASSIGNEDTOCHR */
        dw[29] = 1000u << 16;
        ((KeyRecord *) dw)->keyflags = TP_KEYBIT;
        s_tpKey = (ObjectRecord *) dw;
        dw += TP_KEY_WORDS;
    }
    else printf("trainv3b: KeyRecord size %d - no key, door 348 stays unlocked\n", (s32) sizeof(KeyRecord));
    s_tpExtraN = 0; s_tpExtraW = 0;
    {   /* v4u: extra soldiers at fixed, previously empty floor pads (007 only).
         * Clones of the ROM's own wagon guard (chr 22: body 17, ailist 0x401),
         * new chrnums, no items - scripts, keys and doors never refer to them. */
        static const u16 kXPad[] = { 12, 10, 26, 37, 56, 62, 64 };
        GuardRecord *tmpl = NULL;
        s32 w = 0, k;
        for (;;)
        {
            PropDefHeaderRecord *h = (PropDefHeaderRecord *)(pd + w);
            if (h->type == PROPDEF_END) break;
            if (h->type == PROPDEF_GUARD && ((GuardRecord *) h)->chrnum == 22) { tmpl = (GuardRecord *) h; break; }
            w += sizepropdef(h);
        }
        if (tmpl != NULL)
            for (k = 0; k < (s32) (sizeof(kXPad) / sizeof(kXPad[0])); k++)
            {
                GuardRecord *g = (GuardRecord *) dw;
                memcpy(g, tmpl, sizeof(GuardRecord));
                g->chrnum = (u16) (90 + k);
                g->PadID = kXPad[k];
                g->AIListID = (k & 1) ? 0x404 : 0x401;
                dw += sizeof(GuardRecord) / 4;
                s_tpExtraN++;
                {   /* v4x: give the clone the template's own carried weapon(s): every
                     * object assigned to chr 22 (flags 0x4000, chr in the pad field = high half of word 1)
                     * is copied with the new chrnum - without it the clone stood
                     * unarmed (v4u bug) */
                    s32 w2 = 0, nw = 0;
                    for (;;)
                    {
                        PropDefHeaderRecord *h2 = (PropDefHeaderRecord *)(pd + w2);
                        s32 sz2;
                        if (h2->type == PROPDEF_END) break;
                        sz2 = sizepropdef(h2);
                        if (h2->type != PROPDEF_GUARD && h2->type != PROPDEF_KEY && sz2 > 3 &&
                            (((u32 *) h2)[2] & 0x4000) && (((u32 *) h2)[1] >> 16) == 22)
                        {
                            memcpy(dw, h2, sz2 * 4);
                            dw[1] = (dw[1] & 0xffffu) | ((u32) (90 + k) << 16);   /* pad field (high half) = carrier chr */
                            dw += sz2; nw++; s_tpExtraW++;
                        }
                        w2 += sz2;
                    }
                    (void) nw;
                }
            }
        else printf("trainv4u: guard template chr 22 missing - no extra soldiers\n");
    }
    memcpy(dw, pd + words, endw * 4);
    g_CurrentSetup.propDefs = (PropDefHeaderRecord *) s_tpPd;

    /* new pad TP_PAD_FLEE (appended) inside the car: flee target + heli */
    memcpy(s_tpPads, g_CurrentSetup.pads, TP_PAD_FLEE * sizeof(PadRecord));
    s_tpPads[TP_PAD_FLEE + 1] = g_CurrentSetup.pads[TP_PAD_FLEE]; /* terminator */
    g_CurrentSetup.pads = s_tpPads;
    pad = &g_CurrentSetup.pads[TP_PAD_FLEE];
    pad->plink = s_tpPadName;
    pad->pos.f[0] = -2570.0f * s; pad->pos.f[1] = 25.0f * s; pad->pos.f[2] = -30.0f * s;
    pad->up.f[0] = 0; pad->up.f[1] = 1; pad->up.f[2] = 0;
    pad->look.f[0] = -1; pad->look.f[1] = 0; pad->look.f[2] = 0;
    pad->stan = s_tpFleeTile;

    tpRandomizeGuards();
    s_tpSetupOk = 1; s_tpHeliOk = 1;
    printf("trainv1: setup patched (ailists %d+3, propdefs %d+%d, extra soldiers %d with %d weapons, scale %.4f)\n", n, nrec, s_tpKey ? 3 : 2, s_tpExtraN, s_tpExtraW, s);
}

/* ---------------------------------------------------------- helicopter -- */

static f32 tpSmooth(f32 a, f32 b, f32 t)
{
    f32 u = (t - a) / (b - a);
    if (u < 0) u = 0;
    if (u > 1) u = 1;
    return u * u * (3 - 2 * u);
}

/* ------------------------------------------------------ roof flaps -- *
 * The flap vertices (kTpR54FlapV) are stored open (ROM pose); while the heli
 * waits they are rotated closed about their hinges, during the take-off they
 * swing open (t 10..170). Applied to the loaded room-54 vertex buffer, re-done
 * whenever the room is reloaded; on any mismatch they simply stay open. */
extern void portRoomCacheRoomFreed(s32 room);
static f32 s_tpFlapDone = -1;
static const void *s_tpFlapBuf;
static s16 s_tpFlapY0;
static s32 s_tpFlapProbe = -1;
/* no floorf/fabsf here: this file sees the libultra math.h (i386: an implicit
 * float function corrupts the x87 stack) */
static s16 tpRound(f32 x)
{
    return (s16) (x >= 0 ? (s32) (x + 0.5f) : -(s32) (-x + 0.5f));
}
/* v4k: float copy of the hatch + ram vertices for the renderer (gfx_pc.cpp
 * gfx_sp_vertex): the s16 buffer only moves in whole units, the float copy
 * gives one smooth motion per frame */
extern const unsigned char *g_portVtxFBase;
extern unsigned g_portVtxFN;
extern const float (*g_portVtxF)[3];
extern const unsigned char *g_portVtxFMask;
static float s_tpVtxF[TP_R54_NVTX][3];
static unsigned char s_tpVtxM[TP_R54_NVTX];
/* v4p5: room 54 = ROM + v2 interior (+ the v4p3 intro wheel discs since v4p3:
 * the plain size test failed with them, so the flaps / loco door / beacons
 * stood still in the built (open) pose) */
static s32 tpR54SizeOk(const s_room_info *ri)
{
    const s32 b = (TP_R54_NV0 + TP_R54_NVTX) * 16;
    return (s32) ri->usize_point_index_binary == b ||
           (s_tpWhlOff[1] == b && (s32) ri->usize_point_index_binary == b + tpWhlCount(TP_ROOM_CAR) * TP_WHL_NV * 16);
}
static void tpFlapTick(void)
{
    s_room_info *ri = &g_BgRoomInfo[TP_ROOM_CAR];
    u8 *base;
    f32 open;
    s32 i;
    if (!s_tpR54Live || ri->vertices == NULL) { s_tpFlapBuf = NULL; g_portVtxFBase = NULL; return; }
    if (!tpR54SizeOk(ri)) { g_portVtxFBase = NULL; return; }
    open = s_hState == 0 ? 0.0f : s_hState == 2 ? 1.0f : tpSmooth(0, TP_HATCH_T, s_hT);   /* v4i: = the ROM slide sound */
    base = (u8 *) ri->vertices + TP_R54_NV0 * 16;
    if (s_tpFlapProbe < 0)
    {   /* the flap vertex farthest from its hinge detects a reload */
        f32 best = -1;
        for (i = 0; i < TP_R54_NFLAPV; i++)
        {
            const s16 *v = kTpR54Vtx[kTpR54FlapV[i][0]];
            f32 dy = v[1] - TP_R54_FLAPN_HY, dz = v[2] - (kTpR54FlapV[i][1] > 0 ? TP_R54_FLAPP_HZ : TP_R54_FLAPN_HZ);
            f32 d = dy * dy + dz * dz;
            if (d > best) { best = d; s_tpFlapProbe = kTpR54FlapV[i][0]; }
        }
    }
    if (s_tpFlapBuf == (const void *) ri->vertices && open == s_tpFlapDone &&
        ((s16 *) (base + s_tpFlapProbe * 16))[1] == s_tpFlapY0)
        return;   /* unchanged and not reloaded (first flap vertex still as written) */
    for (i = 0; i < TP_R54_NFLAPV; i++)
    {
        s32 vi = kTpR54FlapV[i][0];
        const s16 *v = kTpR54Vtx[vi];
        f32 hy = kTpR54FlapV[i][1] > 0 ? TP_R54_FLAPP_HY : TP_R54_FLAPN_HY;
        f32 hz = kTpR54FlapV[i][1] > 0 ? TP_R54_FLAPP_HZ : TP_R54_FLAPN_HZ;
        f32 a = (kTpR54FlapV[i][1] > 0 ? TP_R54_FLAPP_ANG : TP_R54_FLAPN_ANG) * (1.0f - open);
        f32 c = cosf(a), sn = sinf(a), dy = v[1] - hy, dz = v[2] - hz;
        s16 *h;
        if (vi < 0 || vi >= TP_R54_NVTX) return;
        h = (s16 *) (base + vi * 16);
        s_tpVtxF[vi][0] = h[0];
        s_tpVtxF[vi][1] = hy + dy * c - dz * sn;
        s_tpVtxF[vi][2] = hz + dy * sn + dz * c;
        s_tpVtxM[vi] = s_tpSetupOk != 0;   /* v4k: smooth only on the new 007 */
        h[1] = tpRound(s_tpVtxF[vi][1]);
        h[2] = tpRound(s_tpVtxF[vi][2]);
    }
#ifdef TP_R54_NARM
    /* v4e hydraulic rams, kinematically tied to the hatch angle: the rod eye rides on the hatch lug
     * (same rotation as the flap vertices), the cylinder pivots on its wall foot and points at the eye,
     * the rod slides out of the cylinder (fixed cylinder/rod lengths along the base->eye axis) */
    for (i = 0; i < TP_R54_NARMV; i++)
    {
        const s16 *e = kTpR54ArmV[i];
        const f32 *A = kTpR54Arm[e[1]];
        f32 hy = A[0] > 0 ? TP_R54_FLAPP_HY : TP_R54_FLAPN_HY;
        f32 hz = A[0] > 0 ? TP_R54_FLAPP_HZ : TP_R54_FLAPN_HZ;
        f32 a = (A[0] > 0 ? TP_R54_FLAPP_ANG : TP_R54_FLAPN_ANG) * (1.0f - open);
        f32 c = cosf(a), sn = sinf(a), dy = A[3] - hy, dz = A[4] - hz;
        f32 ty = hy + dy * c - dz * sn, tz = hz + dy * sn + dz * c;
        f32 uy = ty - A[1], uz = tz - A[2], L = sqrtf(uy * uy + uz * uz), py, pz;
        s16 *h;
        if (e[0] < 0 || e[0] >= TP_R54_NVTX || L < 1.0f) continue;
        uy /= L; uz /= L;
        if (e[2] == 1) { py = A[1] + uy * A[5]; pz = A[2] + uz * A[5]; }
        else if (e[2] == 2) { py = ty - uy * A[6]; pz = tz - uz * A[6]; }
        else { py = ty; pz = tz; }
        h = (s16 *) (base + e[0] * 16);
        s_tpVtxF[e[0]][0] = h[0];
        s_tpVtxF[e[0]][1] = py;
        s_tpVtxF[e[0]][2] = pz + e[3];
        s_tpVtxM[e[0]] = s_tpSetupOk != 0;
        h[1] = tpRound(py);
        h[2] = (s16) (tpRound(pz) + e[3]);
    }
#endif
    if (tpLogOn())
    {
        const s16 *v = kTpR54Vtx[s_tpFlapProbe];
        s16 *h = (s16 *) (base + s_tpFlapProbe * 16);
        printf("trainv2: flaps open=%.2f (probe v%d %d,%d,%d -> %d,%d,%d)\n", open, s_tpFlapProbe, v[0], v[1], v[2], h[0], h[1], h[2]);
    }
    g_portVtxF = (const float (*)[3]) s_tpVtxF;
    g_portVtxFMask = s_tpVtxM;
    g_portVtxFN = TP_R54_NVTX;
    g_portVtxFBase = s_tpSetupOk ? (const unsigned char *) base : NULL;
    s_tpFlapBuf = ri->vertices;
    s_tpFlapDone = open;
    s_tpFlapY0 = ((s16 *) (base + s_tpFlapProbe * 16))[1];
    portRoomCacheRoomFreed(TP_ROOM_CAR);
}

/* ------------------------------------------------------- loco door -- *
 * Rudi 11:16: a riveted steel door in the car's far end wall (XE, the loco
 * side; room 55 = loco interior lies beyond x -2952). It is closed and
 * LOCKED: B in front of it plays the original lock sound (DOOR_LOCK_SFX, the
 * clunk ai_31 uses) and shows the original "This door is locked." text, like
 * a locked ROM door (propdoorInteract). No stan change, so the floor stays
 * exactly as it was.
 * Prepared for later: the leaf + its hardware are one vertex group
 * (kTpR54LokV, built closed) with a vertical hinge (TP_R54_LOK_HX/HZ) and a
 * swing angle; tpLokDoorTick rotates them by s_tpLokOpen (0..1) like the
 * flaps. TP_LOKDOOR_OPENABLE 1 makes B toggle it (the loco side then still
 * needs its room/portal/stan link through the opening). */
#define TP_LOK_SWING 180.0f    /* v4d: 3.0 s full swing (was 45 frames = 0.75 s) */
#define TP_LOKDOOR_OPENABLE 1   /* v4: opens when the loco (room 55) is live, else locked as v3c */
static f32 tpAbs(f32 x);
static s32 tpFinite(f32 x);
static f32 tpAngWrap(f32 a);
static f32 s_tpLokOpen, s_tpLokWant;   /* 0 = closed (as built) .. 1 = open */
static f32 s_tpLokDone = -1;
static const void *s_tpLokBuf;
static s16 s_tpLokZ0;
static s32 s_tpLokProbe = -1;
/* ---------------------------------------- v4v: hinge laser (007) -- *
 * Rudi (Nightfire): heat the loco door's two hinges with the watch laser -
 * they glow redder and redder, break off and drop, then the door tips over
 * into the car (not exploding, not vanishing) and the way into the cab is
 * free. Only on the closed door, only 007 (s_tpSetupOk). */
#define TP_HN 5   /* v4y: five thin cylindrical hinge pins */
static f32 s_tpHHeat[TP_HN];
static s32 s_tpHBroken[TP_HN], s_tpHLastHit[TP_HN];
static f32 s_tpLokFall, s_tpLokFallV, s_tpLokFallDone = -1;
static s16 s_tpLokFallPX = 0x7fff;
static f32 s_tpLeafY0, s_tpLeafY1, s_tpLeafPX;
static s32 s_tpLeafOk;
static void tpHingeReset(void)
{
    s32 i;
    for (i = 0; i < TP_HN; i++) { s_tpHHeat[i] = 0; s_tpHBroken[i] = 0; s_tpHLastHit[i] = -1000; }
    s_tpLokFall = s_tpLokFallV = 0; s_tpLokFallDone = -1; s_tpLokFallPX = 0x7fff;
    s_tpLokOpen = s_tpLokWant = 0; s_tpLokDone = -1; s_tpLokBuf = NULL;   /* v4ab: no door state across restarts */
}
static void tpLeafBounds(void)
{
    s32 i;
    if (s_tpLeafOk) return;
    s_tpLeafY0 = 1e9f; s_tpLeafY1 = -1e9f; s_tpLeafPX = -1e9f;
    for (i = 0; i < TP_R54_NLOKV; i++)
    {
        const s16 *v = kTpR54Vtx[kTpR54LokV[i]];
        if (v[1] < s_tpLeafY0) s_tpLeafY0 = v[1];
        if (v[1] > s_tpLeafY1) s_tpLeafY1 = v[1];
        if (v[0] > s_tpLeafPX) s_tpLeafPX = v[0];
    }
    s_tpLeafOk = 1;
}
/* hinge knuckle centre, room-54 local units */
/* v4aa: new modelled loco cab door (007), room 54 local units. The ROM
 * opening: leaf x -222..-218 (Bond's side is +x), y -172..-137, z -17..0,
 * hinge edge z = 0; bulkhead face around it at x ~ -222. */
#define TP_DOOR_X0 (-221.6f)   /* leaf back */
#define TP_DOOR_X1 (-218.3f)   /* leaf front face */
#define TP_DOOR_Y0 (-171.8f)
#define TP_DOOR_Y1 (-137.3f)
#define TP_DOOR_Z0 (-16.7f)    /* latch edge */
#define TP_DOOR_Z1 (-0.65f)    /* hinge edge */
#define TP_DOOR_AX (-217.72f)  /* hinge pin axis: proud of the leaf, flush with the jamb face */
#define TP_DOOR_AZ (-0.30f)
static void tpHingePos(s32 k, f32 *x, f32 *y, f32 *z)
{
    tpLeafBounds();
    *x = TP_DOOR_AX;
    *y = TP_DOOR_Y0 + (TP_DOOR_Y1 - TP_DOOR_Y0) * (0.1f + 0.2f * k);   /* evenly along the leaf height */
    *z = TP_DOOR_AZ;
    (void) s_tpLeafPX;
}
static void tpLokFallApply(s_room_info *ri, u8 *base)
{
    s32 i, last = -1;
    f32 u = s_tpLokFall > 1 ? 1 : s_tpLokFall, a = u * 1.5533f, c = cosf(a), sn = sinf(a);   /* 89 deg: lies on the floor */
    (void) ri;
    tpLeafBounds();
    if (s_tpLokFallDone == s_tpLokFall && s_tpLokProbe >= 0 && ((s16 *) (base + s_tpLokProbe * 16))[0] == s_tpLokFallPX) return;
    for (i = 0; i < TP_R54_NLOKV; i++)
    {
        s32 vi = kTpR54LokV[i];
        const s16 *v;
        f32 dx, dy;
        s16 *h;
        if (vi < 0 || vi >= TP_R54_NVTX) return;   /* v4ab: checked before the table read */
        v = kTpR54Vtx[vi]; dx = v[0] - s_tpLeafPX; dy = v[1] - s_tpLeafY0;
        h = (s16 *) (base + vi * 16);
        h[0] = tpRound(s_tpLeafPX + dx * c + dy * sn);   /* top tips into the car (+x) */
        h[1] = tpRound(s_tpLeafY0 - dx * sn + dy * c);
        h[2] = v[2];
        last = vi;
    }
    if (s_tpLokProbe < 0) s_tpLokProbe = last;
    s_tpLokFallPX = ((s16 *) (base + s_tpLokProbe * 16))[0];
    s_tpLokFallDone = s_tpLokFall;
    portRoomCacheRoomFreed(TP_ROOM_CAR);
}
/* gunfire.c: every watch-laser beam update (world start, unit dir, length) */
void portTrainWatchLaserBeam(const coord3d *p, const coord3d *d, f32 len)
{
    f32 s, rx, ry, rz;
    s32 k;
    if (!s_tpLevel || !s_tpSetupOk || !s_tpR54Live || s_tpLokFall > 0) return;
    if (s_tpLokOpen != 0.0f || s_tpLokWant != 0.0f) return;     /* closed door only */
    s = get_room_data_float2();
    if (!(s > 0.1f)) return;
    rx = ptr_bgdata_room_fileposition_list[TP_ROOM_CAR].pos.f[0];
    ry = ptr_bgdata_room_fileposition_list[TP_ROOM_CAR].pos.f[1];
    rz = ptr_bgdata_room_fileposition_list[TP_ROOM_CAR].pos.f[2];
    {
        s32 best = -1;
        f32 bt = 1e30f;
        for (k = 0; k < TP_HN; k++)
        {
            f32 hx, hy, hz, vx, vy, vz, t, ex, ey, ez;
            if (s_tpHBroken[k]) continue;
            tpHingePos(k, &hx, &hy, &hz);
            hx = (hx + rx) * s; hy = (hy + ry) * s; hz = (hz + rz) * s;
            vx = hx - p->f[0]; vy = hy - p->f[1]; vz = hz - p->f[2];
            t = vx * d->f[0] + vy * d->f[1] + vz * d->f[2];
            if (t < 0 || t > len + 3.0f * s) continue;
            ex = vx - t * d->f[0]; ey = vy - t * d->f[1]; ez = vz - t * d->f[2];
            /* v4y: fair hit area around the thin pin (radius 0.7, 3 tall) -
             * only the nearest pin under the beam heats */
            if (ex * ex + ez * ez < (2.0f * s) * (2.0f * s) && (ey < 0 ? -ey : ey) < 2.2f * s && t < bt) { bt = t; best = k; }
        }
        if (best >= 0) s_tpHLastHit[best] = g_GlobalTimer;
    }
}
static void tpHingeTick(void)
{
    s32 k;
    f32 dt = (g_GlobalTimerDelta > 0 && g_GlobalTimerDelta < 10) ? g_GlobalTimerDelta : 1.0f;
    if (!s_tpSetupOk || !s_tpR54Live) return;
    for (k = 0; k < TP_HN; k++)
    {
        if (s_tpHBroken[k]) continue;   /* v4y: a melted pin is simply gone */
        if (g_GlobalTimer - s_tpHLastHit[k] < 8) s_tpHHeat[k] += dt / 300.0f;     /* v4y: ~5 s of laser per hinge */
        else if (s_tpHHeat[k] > 0) { s_tpHHeat[k] -= dt / 1800.0f; if (s_tpHHeat[k] < 0) s_tpHHeat[k] = 0; }
        if (s_tpHHeat[k] >= 1.0f)
        {
            s_tpHHeat[k] = 1.0f; s_tpHBroken[k] = 1;   /* silent despawn */
            if (tpLogOn()) printf("trainv4y: loco door hinge %d melted\n", k);
        }
    }
    for (k = 0; k < TP_HN && s_tpHBroken[k]; k++) ;
    if (k == TP_HN && s_tpLokFall < 1.0f)
    {   /* all hinges gone: the heavy leaf tips over into the car */
        if (s_tpLokFall == 0.0f && tpLogOn()) printf("trainv4v: loco door tips over\n");
        s_tpLokFallV += 0.0009f * dt;
        s_tpLokFall += s_tpLokFallV * dt;
        if (s_tpLokFall >= 1.0f)
        {
            s_tpLokFall = 1.0f;   /* v4x: no landing clunk (too loud) */
        }
    }
}

static void tpLokDoorTick(void)
{
    s_room_info *ri = &g_BgRoomInfo[TP_ROOM_CAR];
    u8 *base;
    s32 i;
    f32 a, c, sn;
    if (!s_tpR54Live || ri->vertices == NULL) { s_tpLokBuf = NULL; s_tpLokDone = -1; return; }
    if (!tpR54SizeOk(ri) || TP_R54_NLOKV <= 0) return;
    {   /* v4d (Rudi: "langsam, wie eine schwere Metalltuer"): full swing in
         * TP_LOK_SWING ticks (60/s) on the game clock, eased below */
        f32 st = (g_GlobalTimerDelta > 0 && g_GlobalTimerDelta < 10 ? g_GlobalTimerDelta : 1.0f) / TP_LOK_SWING;
        if (s_tpLokOpen < s_tpLokWant) { s_tpLokOpen += st; if (s_tpLokOpen > s_tpLokWant) s_tpLokOpen = s_tpLokWant; }
        if (s_tpLokOpen > s_tpLokWant)
        {
            s_tpLokOpen -= st;
            if (s_tpLokOpen <= s_tpLokWant)
            {   /* leaf hits the frame: the original metal door close clunk */
                s_tpLokOpen = s_tpLokWant;
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE_SFX, NULL);
            }
        }
    }
    base = (u8 *) ri->vertices + TP_R54_NV0 * 16;
    if (s_tpSetupOk)
    {   /* v4aa (007): the ROM leaf is replaced by the new modelled cab door
         * (portTrainLampDraw) - collapse its vertices into one hidden point
         * (re-done whenever the room buffer is rebuilt) */
        s16 *h0 = (s16 *) (base + kTpR54LokV[0] * 16);
        if (h0[0] != -221 || h0[1] != -170 || h0[2] != -8 || s_tpLokBuf != (const void *) ri->vertices)
        {
            for (i = 0; i < TP_R54_NLOKV; i++)
            {
                s16 *h = (s16 *) (base + kTpR54LokV[i] * 16);
                if (kTpR54LokV[i] < 0 || kTpR54LokV[i] >= TP_R54_NVTX) return;
                h[0] = -221; h[1] = -170; h[2] = -8;
            }
            s_tpLokBuf = ri->vertices;
            portRoomCacheRoomFreed(TP_ROOM_CAR);
        }
        return;
    }
    if (s_tpLokFall > 0.0f) { tpLokFallApply(ri, base); return; }
    if (s_tpLokProbe < 0)
    {   /* the leaf vertex farthest from the hinge detects a reload */
        f32 best = -1;
        for (i = 0; i < TP_R54_NLOKV; i++)
        {
            const s16 *v = kTpR54Vtx[kTpR54LokV[i]];
            f32 dx = v[0] - TP_R54_LOK_HX, dz = v[2] - TP_R54_LOK_HZ, d = dx * dx + dz * dz;
            if (d > best) { best = d; s_tpLokProbe = kTpR54LokV[i]; }
        }
    }
    if (s_tpLokProbe < 0 || s_tpLokProbe >= TP_R54_NVTX) return;
    if (s_tpLokBuf != (const void *) ri->vertices ||
        ((s16 *) (base + s_tpLokProbe * 16))[2] != s_tpLokZ0)
        s_tpLokDone = 0;      /* (re)loaded buffer: holds the closed pose as built */
    s_tpLokBuf = ri->vertices;
    if (s_tpLokOpen == s_tpLokDone) { s_tpLokZ0 = ((s16 *) (base + s_tpLokProbe * 16))[2]; return; }
    {   /* smootherstep: slow start, heavy soft stop (zero speed + accel at both ends) */
        f32 u = s_tpLokOpen < 0 ? 0 : s_tpLokOpen > 1 ? 1 : s_tpLokOpen;
        a = TP_R54_LOK_ANG * (u * u * u * (u * (u * 6 - 15) + 10));
    }
    c = cosf(a); sn = sinf(a);
    for (i = 0; i < TP_R54_NLOKV; i++)
    {
        s32 vi = kTpR54LokV[i];
        const s16 *v = kTpR54Vtx[vi];
        f32 dx = v[0] - TP_R54_LOK_HX, dz = v[2] - TP_R54_LOK_HZ;
        s16 *h;
        if (vi < 0 || vi >= TP_R54_NVTX) return;
        h = (s16 *) (base + vi * 16);
        h[0] = tpRound(TP_R54_LOK_HX + dx * c - dz * sn);   /* + = the free edge swings into the car */
        h[2] = tpRound(TP_R54_LOK_HZ + dx * sn + dz * c);
    }
    if (tpLogOn()) printf("trainv2: loco door open=%.2f\n", s_tpLokOpen);
    s_tpLokDone = s_tpLokOpen;
    s_tpLokZ0 = ((s16 *) (base + s_tpLokProbe * 16))[2];
    portRoomCacheRoomFreed(TP_ROOM_CAR);
}

/* lv.c: Bond pressed B and no prop took it (bond_interact_object found
 * nothing). Returns 1 when the B went to the loco door (no reload then, as
 * with a real door). */
s32 portTrainUseNothing(void)
{
    PropRecord *bp;
    f32 s, dx, dz, dy, want, d;
    if (!s_tpLevel || !s_tpR54Live || g_CurrentPlayer == NULL || (bp = g_CurrentPlayer->prop) == NULL) return 0;
    s = get_room_data_float2();
    if (!(s > 0.1f) || !tpFinite(bp->pos.f[0]) || !tpFinite(bp->pos.f[2])) return 0;
    dx = bp->pos.f[0] / s - (TP_R54_LOK_X + 1);
    dz = bp->pos.f[2] / s - (TP_R54_LOK_Z0 + TP_R54_LOK_Z1) * 0.5f;
    dy = bp->pos.f[1] / s - 25.0f;                          /* car floor (raw y 25) */
    if (dx < (s_tpLocoStan ? -24 : 0) || dx > 20 || dz > 14 || dz < -14 || dy < -30 || dy > 80) return 0;
    want = 360.0f - atan2f(-dx, -dz) * 57.29578f;           /* heading Bond -> door */
    d = tpAngWrap(want - g_CurrentPlayer->vv_theta);
    if (tpAbs(d) > 60.0f) return 0;
#if TP_LOKDOOR_OPENABLE
    if (s_tpLokFall > 0.0f) return 0;   /* v4v: door lies on the floor - nothing to use */
    if (s_tpLocoStan && s_tpLocoPortal && !s_tpSetupOk)   /* v4x: on 007 locked until both hinges are lasered off */
    {
        if (s_tpLokOpen != s_tpLokWant) return 1;          /* still swinging */
        if (s_tpLokWant > 0.5f && dx > -12 && dx < 6) return 1;   /* v4d: Bond stands in the door plane - don't close on him */
        s_tpLokWant = s_tpLokWant > 0.5f ? 0.0f : 1.0f;
        /* v4d: the original swing-metal-door sound set (DOOR_OPEN_SOUND_METAL_2):
         * the creaking open at the start of either swing, the clunk when it shuts */
        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_OPEN_SFX, NULL);
        printf("trainv4: loco door %s (B at %.0f,%.0f)\n", s_tpLokWant > 0.5f ? "opens" : "closes", dx, dz);
        return 1;
    }
#endif
    sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_LOCK_SFX, NULL);
#ifdef VERSION_US
    hudmsgBottomShow((char *) langGet(0xA440));     /* "This door is locked." (as propdoorInteract) */
#else
    jp_hudmsgBottomShow((char *) langGet(0xA440));
#endif
    printf("trainv2: loco door locked (B at %.0f,%.0f, heading off %.0f)\n", dx, dz, d);
    return 1;
}

/* ------------------------------------------- T9: take-off effects --
 * Rudi 12:07 "baue weiter ... was auch mega waere": everything below only
 * runs during the heli take-off (s_hState 1) and only touches sound,
 * vertex colours, smoke props and the view - no gameplay state. */

/* v4i: the ROM hatch + heli sounds on s_hT when we own them (s_hMode 2/3),
 * done exactly like ai_31's sfx_play / sfx_emit_from_pad / sfx_stop_channel /
 * sfx_set_channel_volume (chrai.c). Replaces the v4e gas hiss + hydraulic
 * door loop (not original). */
void audioPlayFromProp(s32 slot, s16 soundIndex);   /* v4ac: real prototype (was implicitly declared) */
void audioPlayFromProp2(s32 slot);
void sub_GAME_7F0349BC(s32 slot);
static void tpRomSfx(s32 slot, s32 id, s32 pad)
{
    audioPlayFromProp(slot, (s16) id);
    if (pad >= 0)
    {
        sfx_related[slot].sfxID = 0;
        sfx_related[slot].pos = (coord3d *) &g_CurrentSetup.pads[pad];   /* PadRecord starts with its position */
        sfx_related[slot].Obj = NULL;
        audioPlayFromProp2(slot);
    }
    if (tpLogOn()) printf("trainv4i: own sound 0x%x ch %d at t %.1f (countdown %.2f)\n", id, slot, s_hT, countdownTimerIsRunning() ? countdownTimerGetValue() / 60.0f : -1.0f);
}
/* v4l: the hatch sounds (ch 1-3, emitted from pad 0x47 at door 348) were
 * distance-faded by audioPlayFromProp2 (full only within 200 units; from the
 * loco / far end of the car ~40 %, under the train noise) - Rudi did not hear
 * them. Keep the pad's pan but never below TP_HATCH_VOL. */
#define TP_HATCH_VOL 32767   /* full, as heard next to the pad */
static void tpHatchSndKeep(void)
{
    static s32 lastK = -1;
    s32 ch, k = (s32) (s_hT / 60.0f);
    coord3d *p = (coord3d *) &g_CurrentSetup.pads[0x47];
    if (s_hState != 1 || (s_hMode != 2 && s_hMode != 3) || s_hSndPh < 1) return;
    for (ch = 1; ch <= 3; ch++)
    {
        sfxRecord *sx = &sfx_related[ch];
        s32 v;
        if (sx->state == NULL || !sndGetPlayingState(sx->state)) continue;
        v = sub_GAME_7F0539E4(p);
        if (v < TP_HATCH_VOL) v = TP_HATCH_VOL;
        sx->pos = NULL; sx->Obj = NULL; sx->Volume = v;
        portSndApplyPan(sx->state, p);
    }
    if (k != lastK && s_hT <= TP_HATCH_T + 120 && tpLogOn())
    {
        printf("trainv4lsnd t=%.1f", s_hT);
        for (ch = 1; ch <= 3; ch++)
            printf(" ch%d[%s vol %d out %d]", ch, sfx_related[ch].state && sndGetPlayingState(sfx_related[ch].state) ? "playing" : "-",
                   sfx_related[ch].Volume, sfx_related[ch].Volume2);
        printf(" padvol %d\n", sub_GAME_7F0539E4(p));
    }
    lastK = k;
}
static void tpFlapSound(void)
{
    if (s_hState != 1 || (s_hMode != 2 && s_hMode != 3)) return;
    tpHatchSndKeep();
    if (s_hSndPh == 0) { tpRomSfx(3, 0xd6, 0x47); s_hSndPh = 1; return; }   /* ai_31 sleeps one tick in between */
    if (s_hSndPh == 1) { tpRomSfx(1, 0xd8, 0x47); s_hSndPh = 2; }
    if (s_hSndPh == 2 && s_hT >= TP_HATCH_T) { sub_GAME_7F0349BC(1); tpRomSfx(2, 0xd7, 0x47); s_hSndPh = 3; }
    if (s_hSndPh == 3 && s_hT >= s_hHeliT)
    {
        tpRomSfx(0, 0x3a, -1);
        sfx_related[0].sfxID = 3600; sfx_related[0].Volume = 0; sfx_related[0].pos = NULL; sfx_related[0].Obj = NULL;
        s_hSndPh = 4;
    }
}

/* two red rotating warning beacons under the ridge: lens vertices brighten
 * with the rotating mirror, every surface vertex around them (kTpR54Glow,
 * weighted by distance and facing) gets the red sweep. 90 rpm, opposite
 * phase, on for the whole take-off; base colours restored afterwards. */
static u8 tpClampU8(f32 v) { return (u8) (v <= 0 ? 0 : v >= 255 ? 255 : (s32) (v + 0.5f)); }
static void tpBeaconTick(void)
{
    s_room_info *ri = &g_BgRoomInfo[TP_ROOM_CAR];
    u8 *base;
    s32 i, on = s_hState == 1;
    f32 amp = 0, th = 0;
    s32 nlit = 0;
    static s32 s_dbgT = -1;
    if (!s_tpR54Live || ri->vertices == NULL) { s_tpBeacOn = 0; return; }
    if (!tpR54SizeOk(ri)) return;
    if (!on && !s_tpBeacOn) return;
    base = (u8 *) ri->vertices + TP_R54_NV0 * 16;
    if (on)
    {
        amp = tpSmooth(0, 20, s_hT) * (1.0f - tpSmooth(s_hHeliT + 800, s_hHeliT + 840, s_hT));
        th = s_hT * (1.5f * 360.0f / 60.0f);
    }
    for (i = 0; i < TP_R54_NGLOW; i++)
    {
        s32 vi = kTpR54Glow[i][0], b = kTpR54Glow[i][1] & 1, lens = kTpR54Glow[i][1] >> 1;
        const s16 *v;
        u8 *c;
        f32 r0, g0, b0;
        if (vi < 0 || vi >= TP_R54_NVTX) return;   /* v4ab: checked before the table read */
        v = kTpR54Vtx[vi]; c = base + vi * 16;
        r0 = (f32) (((u16) v[6]) >> 8); g0 = (f32) (v[6] & 0xff); b0 = (f32) (((u16) v[7]) >> 8);
        if (on)
        {
            f32 d = (kTpR54Glow[i][2] - th - b * 180.0f) * (3.14159265f / 180.0f);
            f32 cs = cosf(d), lobe = cs > 0 ? cs * cs * cs : 0;
            if (lens)
            {
                f32 k = amp * (195.0f * lobe + 60.0f);   /* v4f: brighter, redder lens (was 175/55, white) */
                r0 += k; g0 += 0.78f * k; b0 += 0.72f * k;
            }
            else
            {
                f32 w = kTpR54Glow[i][3] * (1.0f / 255.0f) * amp * (0.15f + 0.85f * (0.25f + 0.5f * cs + 0.25f * cs * cs));   /* wide, soft sweep */
                if (w > 1.2f) w = 1.2f;
                f32 k = w > 1 ? 0.62f : 0.62f * w;   /* the lamp-lit base is already warm: pull g/b down too (v4f 0.55->0.62) */
                r0 += 230.0f * w;   /* v4f: richer red (was 200) */ g0 *= 1.0f - k; b0 *= 1.0f - k;
                if (w > 0.3f) nlit++;
            }
        }
        c[12] = tpClampU8(r0); c[13] = tpClampU8(g0); c[14] = tpClampU8(b0);
    }
    if (on && tpLogOn() && (s32) (s_hT / 60) != s_dbgT)
    { s_dbgT = (s32) (s_hT / 60); printf("trainv2: beacons t %.0f amp %.2f, %d glow verts lit > 0.3\n", s_hT, amp, nlit); }
    if (on != s_tpBeacOn && tpLogOn()) printf("trainv2: beacons %s (t %.0f)\n", on ? "on" : "off", s_hT);
    s_tpBeacOn = on;
    portRoomCacheRoomFreed(TP_ROOM_CAR);
}

/* rotor downwash: grey dust puffs kicked up from the floor around the skids
 * while the rotor spins up and the heli lifts (original smoke types 2/3) */
static void tpHeliDust(f32 s, f32 t0, f32 t1)
{
    static const s16 kDust[][4] = {   /* t, dx, dz, type (raw units around the heli) */
        { 45, 22, 10, 2 }, { 60, -22, -10, 2 }, { 75, 18, -12, 2 }, { 90, -18, 12, 2 },
        { 105, 10, 0, 3 }, { 120, 0, 14, 2 }, { 135, 0, -14, 2 }, { 150, -10, 0, 3 },
        { 170, 30, 4, 2 }, { 190, -30, -4, 2 },
    };
    s32 i;
    PropRecord *bp = g_CurrentPlayer != NULL ? g_CurrentPlayer->prop : NULL;
    if (bp == NULL) return;
    for (i = 0; i < (s32) (sizeof(kDust) / sizeof(kDust[0])); i++)
    {
        if (kDust[i][0] > t0 && kDust[i][0] <= t1)
        {
            coord3d p;
            u8 rooms[2];
            rooms[0] = TP_ROOM_CAR; rooms[1] = 0xFF;
            p.f[0] = (-2728.0f + kDust[i][1]) * s;
            p.f[1] = 27.0f * s;
            p.f[2] = (-29.5f + kDust[i][2]) * s;
            explosionCreateSmoke(&p, bp->stan, kDust[i][3], rooms, 0);
        }
    }
}

/* camera rumble (bondview2.c hook, after the player view is set up): soft
 * vibration while the rotor spins up, strong at lift-off, fading as the heli
 * climbs out; full inside the car, none beyond ~170 raw from the heli */
/* v4 TEST ONLY: GE_TRAINV4_CAM="x,y,z,tx,ty,tz" (raw room units) puts the
 * view camera there, looking at (tx,ty,tz) - a debug free cam for the exterior
 * stills (combine with GE_ALLROOMS=1 / GE_FORCEROOM=..., else portal culling
 * hides what Bond's room cannot see). Gameplay (Bond, stan) is untouched. */
static void tpSnap(s32 frame, const char *what);
static s32 tpDebugCam(coord3d *p, coord3d *look)
{   /* GE_TRAINV4_CAM may hold several cams "a;b;c": each is held for 45 frames
     * (after a 150-frame settle) and snapped once (with GE_TRAINV3B_SNAP=1) */
    static s32 init, ncam, calls;
    static f32 c[16][6];
    f32 s, dx, dy, dz, l, *q;
    s32 k;
    if (!init)
    {
        const char *e = getenv("GE_TRAINV4_CAM");
        init = 1;
        while (e != NULL && *e && ncam < 16)
        {
            q = c[ncam];
            if (sscanf(e, "%f,%f,%f,%f,%f,%f", &q[0], &q[1], &q[2], &q[3], &q[4], &q[5]) != 6) break;
            printf("trainv4: DEBUG free cam %d at (%.0f %.0f %.0f) -> (%.0f %.0f %.0f)\n", ncam, q[0], q[1], q[2], q[3], q[4], q[5]);
            ncam++;
            e = strchr(e, ';');
            if (e) e++;
        }
    }
    {   /* v4f TEST ONLY: GE_TRAINV4F_HELICAM="x,y,z,tx,ty,tz": outside cam held
         * from the heli take-off on (snaps at take-off +1/+3/+6/+10 s) */
        static s32 hi = -1; static f32 h[6];
        if (hi < 0) { const char *e = getenv("GE_TRAINV4F_HELICAM"); hi = e && sscanf(e, "%f,%f,%f,%f,%f,%f", &h[0], &h[1], &h[2], &h[3], &h[4], &h[5]) == 6; }
        if (hi == 1 && s_hState >= 1 && p != NULL && look != NULL && (s = get_room_data_float2()) > 0)
        {
            static s32 hn;
            hn++;
            if (hn == 60 || hn == 180 || hn == 360 || hn == 600) { char nm[24]; snprintf(nm, sizeof nm, "helicam_%d", hn); tpSnap(hn, nm); }
            dx = h[3] - h[0]; dy = h[4] - h[1]; dz = h[5] - h[2];
            l = sqrtf(dx * dx + dy * dy + dz * dz);
            p->f[0] = h[0] * s; p->f[1] = h[1] * s; p->f[2] = h[2] * s;
            look->f[0] = dx / l; look->f[1] = dy / l; look->f[2] = dz / l;
            return 1;
        }
    }
    if (ncam == 0 || p == NULL || look == NULL) return 0;
    s = get_room_data_float2();
    if (!(s > 0)) return 0;
    calls++;
    k = calls < 150 ? 0 : (calls - 150) / 45;
    if (k >= ncam) k = ncam - 1;
    if (calls >= 150 && (calls - 150) % 45 == 40 && (calls - 150) / 45 < ncam)
    {
        char nm[32];
        snprintf(nm, sizeof nm, "v4_cam%d", k);
        tpSnap(calls, nm);
    }
    q = c[k];
    dx = q[3] - q[0]; dy = q[4] - q[1]; dz = q[5] - q[2];
    l = sqrtf(dx * dx + dy * dy + dz * dz);
    if (!(l > 0.01f)) return 0;
    p->f[0] = q[0] * s; p->f[1] = q[1] * s; p->f[2] = q[2] * s;
    look->f[0] = dx / l; look->f[1] = dy / l; look->f[2] = dz / l;
    return 1;
}

/* v4p6: no camera shake or sway anywhere (Rudi: "das Bild zittern muss weg");
 * only the debug camera is left in this hook */
void portTrainCamShake(coord3d *p, coord3d *look)
{
    if (s_tpTrainLvl && p != NULL && look != NULL) tpDebugCam(p, look);
}

/* v4l: Bond is in the heli wagon (room 54, through door 348) */
static s32 tpBondInWagon(f32 s)
{
    PropRecord *bp = g_CurrentPlayer->prop;
    f32 bx = bp->pos.f[0] / s, bz = bp->pos.f[2] / s, by = bp->pos.f[1] / s;
    if (bp->stan != NULL && bp->stan->room == TP_ROOM_CAR) return 1;
    return bx < -2508.0f && bx > -2945.0f && bz > -90.0f && bz < 30.0f && by < 150.0f;
}
/* v4i: take-off armed? (new 007: villains aboard, flag 4; ROM train: always) */
static s32 tpHeliArmed(void) { return s_tpHeliOk && s_hInit && (!s_tpSetupOk || s_tpCmdArm || chrHasStageFlag(NULL, 4)); }
static void tpHeliStart(s32 mode, const char *why)
{
    f32 s = get_room_data_float2();
    s32 inCar = 0, opened = 0, out = (objectiveregisters1 & 0x100000) != 0;
    if (s_hState != 0) return;
    if (g_CurrentPlayer != NULL && g_CurrentPlayer->prop != NULL && s > 0)
    {
        DoorRecord *d = (DoorRecord *) objFindByTagId(TP_DOOR_TAG);
        f32 bx = g_CurrentPlayer->prop->pos.f[0] / s, bz = g_CurrentPlayer->prop->pos.f[2] / s, by = g_CurrentPlayer->prop->pos.f[1] / s;
        inCar = tpBondInWagon(s) || (bx < -2504.0f && bx > -2960.0f && bz > -90.0f && bz < 30.0f && by < 150.0f);
        opened = d != NULL && d->openPosition > 0.05f && bx < -2380.0f && bx > -2960.0f && bz > -120.0f && bz < 60.0f;
    }
    s_hState = 1;
    s_hT = 0;
    s_hMode = mode;
    s_hSndPh = 0;
    s_hHeliT = mode == 3 ? TP_HATCH_T : TP_HELI_T;
    s_hOut = out && !inCar && !opened;
    printf("trainv4i: heli take-off (%s, mode %d) at countdown %.2f s, bond %s, view %s\n", why, mode,
           countdownTimerIsRunning() ? countdownTimerGetValue() / 60.0f : -1.0f, inCar ? "in car" : opened ? "at door 348" : out ? "outside" : "elsewhere", s_hOut ? "outside" : "inside");
}

/* v4l: the parked heli is solid (Bond and guards collide with its hull,
 * like any prop with a collision block) until the vertical lift starts,
 * then the block is switched off so it can never trap or hold anybody. */
void chrobjCollisionRelated(ObjectRecord *obj);
static void tpHeliSolid(struct AircraftRecord *air, f32 s, s32 parked)
{
    ObjectRecord *o = (ObjectRecord *) air;
    collision_data *cd = o->ptr_allocated_collisiondata_block;
    static s32 wasOn = -1;
    if (cd == NULL || !s_tpSetupOk) return;
    if (!parked)
    {
        o->flags &= ~0x100;
        if (wasOn == 1) printf("trainv4l: heli collision off (lift)\n");
        wasOn = 0;
        return;
    }
    o->flags |= 0x100;
    chrobjCollisionRelated(o);   /* the hull bbox (rotor excluded) at its current place */
    if (wasOn != 1)
    {
        s32 i;
        printf("trainv4l: heli collision on: %d edges y %.0f..%.0f:", cd->edges, cd->bottom / s, cd->top / s);
        for (i = 0; i < cd->edges && i < 8; i++) printf(" (%.0f %.0f)", cd->polygon[i].x / s, cd->polygon[i].y / s);
        printf("\n");
    }
    wasOn = 1;
}

void portTrainObjHit(ObjectRecord *obj, coord3d *pos, s32 pen)
{   /* v4l log: a shot hit the heli (objHit made its spark / impact) */
    f32 s = get_room_data_float2();
    { extern void portArkObjHit(ObjectRecord *obj, s32 pen); portArkObjHit(obj, pen); }   /* Arkhangelsk: laser-plate diagnostics */
    if (obj != (ObjectRecord *) s_tpHeli || s_tpHeli == NULL || !tpLogOn()) return;
    printf("trainv4l: shot hit the heli at (%.0f %.0f %.0f) pen %d -> spark%s\n", pos->f[0] / s, pos->f[1] / s, pos->f[2] / s, pen, pen ? " + hit sfx/decal" : " + bullet impact");
}

void portTrainHeliTick(struct AircraftRecord *air, PropRecord *prop)
{
    f32 s, x, y, z, tilt, spin;
    if (!s_tpHeliOk || air != s_tpHeli || prop == NULL) return;
    s = get_room_data_float2();
    if (!s_hInit)
    {
        s_hPadY = g_CurrentSetup.pads[TP_PAD_FLEE].pos.f[1];
        s_hY0 = air->runtime_pos.f[1] - s_hPadY;
        s_hBase = air->mtx;
        s_hInit = 1;
        s_hState = 0;
        s_hT = 0;
        printf("trainv1: heli at pad: y0=%.1f pos=(%.1f %.1f %.1f)\n", s_hY0, air->runtime_pos.f[0], air->runtime_pos.f[1], air->runtime_pos.f[2]);
    }
    x = -2728.0f * s; y = s_hPadY + s_hY0; z = -29.5f * s;
    tilt = 0; spin = 0;
    if (s_hState == 0)
    {
        /* v4i triggers (whichever first; on the new 007 only once the villains
         * are aboard, flag 4): ai_31's 30 s hatch sound (portTrainSfxEvent,
         * s_hMode 1), Bond in the loco (2), countdown already < 30 s when
         * armed (2), Bond outside after the floor escape (3, fallback) */
        if (g_CurrentPlayer != NULL && g_CurrentPlayer->prop != NULL && s_tpHeliOk && s_hInit && (objectiveregisters1 & 0x100000) != 0 && !tpHeliArmed())
            tpHeliStart(3, "Bond outside (fallback)");   /* as v4h: also before flag 4 */
        else if (g_CurrentPlayer != NULL && g_CurrentPlayer->prop != NULL && tpHeliArmed())
        {
            f32 bx = g_CurrentPlayer->prop->pos.f[0] / s, bz = g_CurrentPlayer->prop->pos.f[2] / s;
            f32 by = g_CurrentPlayer->prop->pos.f[1] / s;
            s32 inLoco = s_tpSetupOk && bx < -2955.0f && bx > -3300.0f && bz > -80.0f && bz < 15.0f && by > 30.0f && by < 150.0f;
            if (getenv("GE_TRAINV1_HELITEST") != NULL) tpHeliStart(2, "test");
            else if (s_tpSetupOk && !s_tpRomTrain && tpBondInWagon(s))
                tpHeliStart(2, "Bond entered the heli wagon");   /* v4l: hatch opens at once */
            else if (inLoco) tpHeliStart(2, "Bond in the loco");
            else if (countdownTimerIsRunning() && countdownTimerGetValue() < 29.5f * 60.0f) tpHeliStart(2, "countdown < 30 s");
            else if ((objectiveregisters1 & 0x100000) != 0) tpHeliStart(3, "Bond outside (fallback)");
        }
    }
    else if (s_hState == 1)
    {
        /* one clock: s_hT (hatches 0..420 with their sound), heli phase
         * th = s_hT - s_hHeliT (from the heli sound on): rotor spin-up
         * 0-1.5 s, vertical lift through the opened roof 2-5.5 s, nose down
         * 5-6.7 s, then accelerating forward climb */
        f32 t, u;
        if (s_hMode == 1 && countdownTimerIsRunning())
        {   /* locked to ai_31's countdown (its sounds fire on it) */
            f32 ct = 30.0f * 60.0f - countdownTimerGetValue();
            if (ct > s_hT) s_hT = ct;
        }
        else s_hT += g_GlobalTimerDelta;
        t = s_hT - s_hHeliT;
        if (t < 0) goto heli_out;   /* parked, rotor still, while the hatches open */
        tpHeliDust(s, s_tpDustT, t);
        s_tpDustT = t;
        spin = 0.55f * tpSmooth(0, 90, t);
        if (s_hOut)
        {   /* v4h, seen from beside the track: higher out of the roof, then
             * a long flat run forward over the loco - stays in the view of
             * a Bond running to the exit instead of climbing out of it */
            /* up out of the roof hatch, then dip a little so a level
             * first-person view (narrow vertical fov) keeps it in frame */
            y += (160.0f * tpSmooth(130, 310, t) - 20.0f * tpSmooth(300, 450, t)) * s;
            tilt = 0.15f * tpSmooth(260, 360, t);
            u = (t - 280.0f) / 650.0f;
            if (u > 0)
            {   /* ahead of a running Bond (~1.5 units/tick), low at first */
                if (u > 1) u = 1;
                x += -3000.0f * u * sqrtf(u) * s;
                y += (30.0f * u + 250.0f * u * u * u) * s;
                tilt = 0.15f + 0.05f * tpSmooth(0.0f, 0.4f, u);
            }
            if (t >= 930) { s_hState = 2; printf("trainv1: heli gone\n"); }
            goto heli_out;
        }
        y += 130.0f * tpSmooth(120, 330, t) * s;
        tilt = 0.15f * tpSmooth(300, 400, t);
        u = (t - 330.0f) / 510.0f;
        if (u > 0)
        {
            if (u > 1) u = 1;
            x += -900.0f * u * u * s;
            y += 300.0f * u * sqrtf(u) * s;
            tilt = 0.15f + 0.05f * tpSmooth(0.0f, 0.4f, u);
        }
        if (t >= 840)
        {
            s_hState = 2;
            printf("trainv1: heli gone\n");
        }
    }
heli_out:
    if (s_hState == 2)
    {
        x += (s_hOut ? -3000.0f : -900.0f) * s;
        y += 3000.0f * s;
        spin = 0;
    }
    {   /* v4i sync log (GE_TRAINV1_LOG): hatch, heli phase and lift on the one clock */
        static f32 lastT = -1, lastDy = 0;
        static s32 lastK = -1;
        if (s_hState == 1 && tpLogOn())
        {
            f32 op = tpSmooth(0, TP_HATCH_T, s_hT), dy = (y - (s_hPadY + s_hY0)) / s;
            s32 k = (s32) (s_hT / 60.0f);
            if (k != lastK || (lastT < TP_HATCH_T && s_hT >= TP_HATCH_T) || (lastT < s_hHeliT && s_hT >= s_hHeliT) || (lastDy <= 0.05f && dy > 0.05f))
                printf("trainv4isync t=%.1f hatch=%.4f heliphase=%.1f lift=%.2f spin=%.2f countdown=%.2f mode=%d\n", s_hT, op, s_hT - s_hHeliT, dy, spin,
                       countdownTimerIsRunning() ? countdownTimerGetValue() / 60.0f : -1.0f, s_hMode);
            lastK = k; lastT = s_hT; lastDy = dy;
        }
    }
    air->runtime_pos.f[0] = x; air->runtime_pos.f[1] = y; air->runtime_pos.f[2] = z;
    prop->pos = air->runtime_pos;
    air->rotaryspeed = spin;
    air->rotaryspeedaim = spin;
    air->rotaryspeedtime = -1.0f;
    air->speed = air->speedaim = 0;
    air->speedtime60 = -1.0f;
    {
        Mtxf m = s_hBase;
        f32 c = cosf(tilt), sn = sinf(tilt);
        s32 r;
        for (r = 0; r < 3; r++)
        {
            f32 vx = s_hBase.m[r][0], vy = s_hBase.m[r][1];
            m.m[r][0] = vx * c - vy * sn;
            m.m[r][1] = vx * sn + vy * c;
        }
        air->mtx = m;
    }
    tpHeliSolid(air, s, s_hState == 0 || (s_hState == 1 && s_hT - s_hHeliT < 120.0f));
}

/* ------------------------------------------------------------- text -- */

const char *portTrainLang(s32 slot)
{
    /* v3b: the heli wagon key (bank 36 = Ltra, new slots 45..47; German in
     * port_lang_de.c sDe_Ltra) - all other texts are the original ones */
    switch (slot)
    {
    case 0x902D: return "Locked. You need the heli wagon key.\n";
    case 0x902E: return "Heli wagon key\n";
    case 0x902F: return "Picked up the heli wagon key.\n";
    default: return NULL;
    }
}

/* v3b: key/door text overrides (like a setup Rename record, but without its
 * side effects on the door), the door guard and the no-softlock fallbacks */
static ChrRecord *tpChr(s32 id);
s32 g_PortTrainStart;
/* test only: GE_TRAINV3B_SNAP=1 forces a screenshot at the gameplay events
 * (Xenia's line, key falling / on the floor, picked up, watch inventory) */
static void tpSnap(s32 frame, const char *what)
{
    static s32 on = -1;
    if (on < 0) { const char *e = getenv("GE_TRAINV3B_SNAP"); on = e && e[0] != '0'; }
    if (!on) return;
    { extern int ge_shot_force; ge_shot_force = 1; }
    printf("trainv3b: snap %s f=%d\n", what, frame);
}
static void tpKeyEvents(s32 frame)
{
    static s32 xf = -1, pf = -1;
    if (frame < 2) xf = pf = -1;
    if (xf < 0 && (objectiveregisters1 & 0x2))
    { xf = frame; printf("trainv3b: Xenia hit - \"%s\" - she runs for door 348\n", (char *) langGet(0x900e)); }
    if (xf >= 0 && (frame == xf + 15 || frame == xf + 45)) tpSnap(frame, "xenia");
    if (s_tpKeyState == 1 && (frame == s_tpKeyT + 60 || frame == s_tpKeyT + 120)) tpSnap(frame, "keyfloor");
    if (pf < 0 && s_tpKeyState == 2) pf = frame;
    if (pf >= 0 && (frame == pf + 8 || frame == pf + 40)) tpSnap(frame, "pickup");
    {   static s32 st = -1;
        if (st < 0) { const char *e = getenv("GE_TRAINV3B_WATCH"); st = e && e[0] != '0'; }
        g_PortTrainStart = st && pf >= 0 && frame >= pf + 90 && frame < pf + 93;
    }
}
static void tpKeyTick(s32 logon, s32 frame)
{
    DoorRecord *d = (DoorRecord *) objFindByTagId(TP_DOOR_TAG);
    PropRecord *bp = g_CurrentPlayer->prop;
    f32 s = get_room_data_float2();
    s32 has;
    if (s_tpKey == NULL || d == NULL || d->prop == NULL) return;
    if (bondinvGetTextbyObj(s_tpKey) != &s_tpKeyTxt)
    {
        memset(&s_tpKeyTxt, 0, sizeof(s_tpKeyTxt));
        s_tpKeyTxt.weapon = ITEM_KEYYALE;
        s_tpKeyTxt.titletext1 = 0x9027;   /* "\n" as the ROM key */
        s_tpKeyTxt.titletext2 = 0x902E;
        s_tpKeyTxt.shorttext = 0x902E;
        s_tpKeyTxt.longtext = 0x902E;
        s_tpKeyTxt.pickuptext = 0x902F;
        s_tpKeyTxt.obj = s_tpKey;
        bondinvAddTextOverride(&s_tpKeyTxt);
    }
    if (bondinvGetTextbyObj((ObjectRecord *) d) != &s_tpDoorTxt)
    {
        memset(&s_tpDoorTxt, 0, sizeof(s_tpDoorTxt));
        s_tpDoorTxt.weapon = -1;
        s_tpDoorTxt.pickuptext = 0x902D;
        s_tpDoorTxt.obj = (ObjectRecord *) d;
        bondinvAddTextOverride(&s_tpDoorTxt);
    }
    has = bondinvCheckHasKeyFlags(TP_KEYBIT);
    tpKeyEvents(frame);
    if (s_tpKeyState == 0 && s_tpKey->prop != NULL && s_tpKey->prop->parent == NULL)
    {
        s_tpKeyState = 1; s_tpKeyT = frame;
        printf("trainv3b: heli wagon key dropped at (%.0f %.0f %.0f) room %d\n", s_tpKey->prop->pos.f[0] / s,
               s_tpKey->prop->pos.f[1] / s, s_tpKey->prop->pos.f[2] / s, s_tpKey->prop->stan ? s_tpKey->prop->stan->room : -1);
    }
    if (s_tpKeyState == 1 && frame == s_tpKeyT + 120 && s_tpKey->prop != NULL)
        printf("trainv3b: heli wagon key on the floor at (%.0f %.0f %.0f) room %d\n", s_tpKey->prop->pos.f[0] / s,
               s_tpKey->prop->pos.f[1] / s, s_tpKey->prop->pos.f[2] / s, s_tpKey->prop->stan ? s_tpKey->prop->stan->room : -1);
    if (has && s_tpKeyState < 2) { s_tpKeyState = 2; printf("trainv3b: heli wagon key picked up (in inventory)\n"); }
    if ((d->flags2 & PROPFLAG2_00000008) && !s_tpLockMsg && (d->keyflags & TP_KEYBIT) && !has)
    { s_tpLockMsg = frame; printf("trainv3b: door 348 locked - message \"%s\"\n", (char *) langGet(0x902D)); }
    if (s_tpLockMsg > 0 && (frame == s_tpLockMsg + 10 || frame == s_tpLockMsg + 40)) tpSnap(frame, "locked");
    if (!(d->keyflags & TP_KEYBIT) || s_tpKeyState >= 2) return;
    /* no softlock: the key can only come from Trevelyan - if he is gone with it
     * still on him (or never existed), or it ends up off the floor, 348 opens
     * without it */
    if (s_tpKeyState < 9)
    {
        s32 lost = 0;
        if (s_tpKey->prop == NULL) lost = 1;
        else if (s_tpKeyState == 0 && tpChr(TP_TREV_ID) == NULL && frame > 300) lost = 2;
        else if (s_tpKeyState == 1 && frame > s_tpKeyT + 180 && (s_tpKey->prop->stan == NULL || s_tpKey->prop->pos.f[1] < bp->pos.f[1] - 300.0f * s)) lost = 3;
        if (lost)
        {
            d->keyflags &= ~TP_KEYBIT;
            s_tpKeyState = 9;
            printf("trainv3b: key fallback %d - door 348 unlocked without the key\n", lost);
            return;
        }
    }
    {   /* runners: keep 348 open for them, but never while Bond (no key) is at it */
        f32 dx = (bp->pos.f[0] - d->prop->pos.f[0]) / s, dz = (bp->pos.f[2] - d->prop->pos.f[2]) / s;
        s32 near = dx * dx + dz * dz < 170.0f * 170.0f;
        s32 run = (objectiveregisters1 & 0x3) && !chrHasStageFlag(NULL, 4) &&
                  (((objectiveregisters1 & 0x1) && tpChr(TP_TREV_ID)) || ((objectiveregisters1 & 0x2) && tpChr(0x48)));
        if (near && d->openPosition > 0.0f && d->openstate != DOORSTATE_CLOSING)
        {
            doorActivate(d, DOORSTATE_CLOSING);
            if (logon) printf("trainv3b: 348 closed (bond at the door without the key)\n");
        }
        else if (run && !near && d->openstate != DOORSTATE_OPENING && d->openPosition < 0.99f)
            doorActivate(d, DOORSTATE_OPENING);
    }
}

/* ------------------------------------------------- test-only harness -- */
/* GE_TRAINV1_LOG=1: state line every 30 frames.  GE_TRAINV1_DRIVE=1: a
 * scripted Bond for headless sequence renders (aim+fire at Xenia/Trevelyan,
 * wait for the hack, walk into the open door, watch the heli, look around).
 * Both are env-gated and do nothing in normal play. */
s32 g_PortTrainFire;
s32 g_ArkShotDiag;   /* Arkhangelsk laser diagnostics (chrprop.c / propobj.c, GE_ARK_SHOTDIAG) */
s32 g_PortTrainUse;
s32 g_PortTrainA;   /* v0.3.3c harness: A (next weapon) */
extern s32 g_PortGotoActive, g_PortGotoStickX, g_PortGotoStickY;
static s32 s_dState, s_dTick, s_dWait;
static s32 s_tpFlow = -2, s_tpFlowWalk, s_tpFlowShut;   /* v4h GE_TRAINV4H_FLOW */
static f32 s_dYaw, s_dPitch;

static f32 tpAbs(f32 x) { return x < 0 ? -x : x; }
static s32 tpFinite(f32 x) { return x == x && x < 1.0e7f && x > -1.0e7f; }
static f32 tpAng360(f32 a) { if (!tpFinite(a)) return 0; a -= 360.0f * (f32)(s32)(a / 360.0f); if (a < 0) a += 360.0f; return a; }
static f32 tpAngWrap(f32 a) { a = tpAng360(a); return a > 180.0f ? a - 360.0f : a; }

static void tpLook(f32 tx, f32 ty, f32 tz, f32 rate)
{
    PropRecord *bp = g_CurrentPlayer->prop;
    f32 dx = tx - bp->pos.f[0], dz = tz - bp->pos.f[2];
    f32 dy = ty - bp->pos.f[1];
    f32 want = 360.0f - atan2f(dx, dz) * 57.29578f;
    f32 d = tpAngWrap(want - g_CurrentPlayer->vv_theta);
    f32 h = sqrtf(dx * dx + dz * dz);
    f32 wp = tpAngWrap(atan2f(dy, h > 1 ? h : 1) * 57.29578f);
    if (d > rate) d = rate; if (d < -rate) d = -rate;
    g_CurrentPlayer->vv_theta += d;
    g_CurrentPlayer->vv_theta = tpAng360(g_CurrentPlayer->vv_theta);
    s_dYaw = tpAngWrap(want - g_CurrentPlayer->vv_theta);
    { static s32 n; if ((n++ % 60) == 0 && tpLogOn()) printf("trainv1dbg look want=%.1f th=%.1f yaw=%.1f dx=%.0f dz=%.0f p=%p\n", want, g_CurrentPlayer->vv_theta, s_dYaw, dx, dz, (void *) &g_CurrentPlayer->vv_theta); }
    d = wp - g_CurrentPlayer->vv_verta;
    if (d > rate) d = rate; if (d < -rate) d = -rate;
    g_CurrentPlayer->vv_verta += d;
    s_dPitch = wp - g_CurrentPlayer->vv_verta;
}

/* walk towards raw (x,z); returns 1 when there */
static s32 tpWalk(f32 rx, f32 rz, f32 s)
{
    PropRecord *bp = g_CurrentPlayer->prop;
    f32 dx = rx * s - bp->pos.f[0], dz = rz * s - bp->pos.f[2];
    if (sqrtf(dx * dx + dz * dz) < 10.0f * s) { g_PortGotoStickY = 0; return 1; }
    tpLook(rx * s, bp->pos.f[1], rz * s, 4.0f);
    g_PortGotoStickY = (tpAbs(s_dYaw) < 30.0f) ? 60 : 0;
    return 0;
}

/* room 52 has a table hole in the middle (stan sliver -2474..-2454,
 * z -39..-20): route along the window side */
static s32 s_dWp;
static const f32 s_tpIn[][2]  = { { -2440, -28 }, { -2448, -11 }, { -2488, -11 }, { -2500, -29 } };
static const f32 s_tpOut[][2] = { { -2520, -29 }, { -2500, -29 }, { -2488, -11 }, { -2448, -11 }, { -2425, -28 } };
static s32 tpRoute(const f32 (*wp)[2], s32 n, f32 s)
{
    if (s_dWp >= n) return 1;
    if (tpWalk(wp[s_dWp][0], wp[s_dWp][1], s)) s_dWp++;
    return s_dWp >= n;
}

static ChrRecord *tpChr(s32 id)
{
    ChrRecord *c = chrFindByLiteralId(id);
    if (c == NULL || c->prop == NULL) return NULL;
    return c;
}

/* ---------------------------------------------------------- v3c: Natalya -- */
/* log her ailist / distance to the PC; test hooks (GE_TRAINV3C_*):
 *  WRECK=F  destroy computers 0x29/0x2a at frame F (as stray fire would)
 *  PUSH=F   knock her off the PC (teleport to pad 83) at frame F
 *  WANDER=F Bond walks off to WANDERXZ (room 53 by default) at F and stays
 *           there until the hack is done (drive harness) */
s32 portTrainRank(s32 secs, s32 target, f32 acc, s32 heads, s32 hits, char *out);
static s32 tpEnvI(const char *n) { const char *e = getenv(n); return e ? atoi(e) : -1; }

static s32 tpAiId(AIRecord *l)
{
    s32 i;
    if (l == NULL) return -1;
    for (i = 0; g_CurrentSetup.ailists[i].ailist != NULL; i++)
    {
        u8 *b = (u8 *) g_CurrentSetup.ailists[i].ailist;
        if ((u8 *) l >= b && (u8 *) l < b + 4096 && tpListLen(b, 4096) > (s32)((u8 *) l - b)) return g_CurrentSetup.ailists[i].ID;
    }
    return -2;
}

static s32 tpPadRoom(s32 p)
{
    StandTile *t = g_CurrentSetup.pads[p].stan;
    return t ? (s32) t->room : -1;
}

static void tpTeleChr(ChrRecord *chr, s32 padnum)
{
    PadRecord *pad = &g_CurrentSetup.pads[padnum];
    f32 dir = atan2f(pad->look.f[0], pad->look.f[2]);
    coord3d pos;
    StandTile *stan = pad->stan;
    pos.f[0] = pad->pos.f[0]; pos.f[1] = pad->pos.f[1]; pos.f[2] = pad->pos.f[2];
    sub_GAME_7F03D058(chr->prop, FALSE);
    if (chrAdjustPosForSpawn(&pos, &stan, dir, TRUE))
    {
        chr->prop->pos = pos;
        chr->prop->stan = stan;
        chr->chrflags |= CHRFLAG_INIT;
        setsubroty(chr->model, dir);
        setsuboffset(chr->model, &pos);
        chrDetectRooms(chr);
    }
    sub_GAME_7F03D058(chr->prop, TRUE);
}

/* test only: put Bond on a pad (as the ROM's chr teleport does for Bond) */
static s32 tpTeleBond(s32 padnum)
{
    PadRecord *pad = &g_CurrentSetup.pads[padnum];
    PropRecord *bp = g_CurrentPlayer->prop;
    coord3d pos;
    StandTile *stan = pad->stan;
    pos.f[0] = pad->pos.f[0]; pos.f[1] = pad->pos.f[1]; pos.f[2] = pad->pos.f[2];
    if (!chrAdjustPosForSpawn(&pos, &stan, 0.0f, TRUE)) { printf("trainv3c: test: tele to pad %d refused\n", padnum); return 0; }
    bp->pos = pos;
    bp->stan = stan;
    g_CurrentPlayer->field_488.collision_position.x = pos.x;
    g_CurrentPlayer->field_488.collision_position.y = pos.y;
    g_CurrentPlayer->field_488.collision_position.z = pos.z;
    g_CurrentPlayer->field_488.current_tile_ptr = stan;
    return 1;
}

static s32 s_tpWander;                 /* v3c test: 1 away, 2 back */

/* v4h TEST ONLY: GE_TRAINV4H_ESC=F puts Bond at frame F where the floor escape
 * lands him (pad 0xcb, under the car: the ROM escape list 0x1006 fires from
 * there) and lets the outro run without the level's objectives. */
int g_portTestObjAll;
/* v4h log: the train's shutters/doors (tags 0-7, 0x2e, 47) on every change */
static void tpDoorLog(s32 frame)
{
    static const s32 tags[] = { 0, 1, 2, 3, 4, 5, 6, 7, 0x2e, TP_DOOR_TAG };
    static s32 last[10];
    s32 i;
    f32 sc = get_room_data_float2();
    if (!tpLogOn()) return;
    if (frame <= 2) for (i = 0; i < 10; i++) last[i] = -99;
    for (i = 0; i < 10; i++)
    {
        DoorRecord *d = (DoorRecord *) objFindByTagId(tags[i]);
        s32 st = d ? d->openstate * 1000 + (s32) (d->openPosition * 10.0f) : -1;
        if (st == last[i]) continue;
        last[i] = st;
        if (d == NULL) { printf("trainv4hdoor f=%d tag 0x%x missing\n", frame, tags[i]); continue; }
        printf("trainv4hdoor f=%d tag 0x%x os%d fr%.2f kf%x room %d pos=(%.0f %.0f %.0f)\n", frame, tags[i], d->openstate, d->openPosition, d->keyflags,
               d->prop && d->prop->stan ? (s32) d->prop->stan->room : -1,
               d->prop ? d->prop->pos.f[0] / sc : 0.0f, d->prop ? d->prop->pos.f[1] / sc : 0.0f, d->prop ? d->prop->pos.f[2] / sc : 0.0f);
    }
}

static void tpEscTestTick(s32 frame)
{
    static s32 ef = -2, objall = 1, look = 0, t0 = -1, done, bit0;
    f32 s = get_room_data_float2();
    tpDoorLog(frame);
    if (ef == -2)
    {
        const char *e = getenv("GE_TRAINV4H_ESCOBJ");
        ef = tpEnvI("GE_TRAINV4H_ESC");
        if (e) objall = e[0] == '1';
        e = getenv("GE_TRAINV4H_ESCLOOK"); look = e ? e[0] - '0' : 0;
    }
    if (!bit0 && (objectiveregisters1 & 0x100000))
    {
        bit0 = 1;
        printf("trainv4h: Bond outside (0x100000) f=%d bond=(%.0f %.0f %.0f) room %d heli state %d\n", frame,
               g_CurrentPlayer->prop->pos.f[0] / s, g_CurrentPlayer->prop->pos.f[1] / s, g_CurrentPlayer->prop->pos.f[2] / s,
               g_CurrentPlayer->prop->stan ? (s32) g_CurrentPlayer->prop->stan->room : -1, s_hState);
    }
    if (ef < 0) return;
    if (frame == ef)
    {   /* realistic floor escape: Bond lands beside the track at pad 0x62
         * (ROM 0x1009 trigger) and runs forward to the exit at pad 0xcb */
        g_portTestObjAll = objall;
        tpTeleBond(0x62);
        t0 = frame;
        printf("trainv4h: test: Bond dropped out of the car (pad 0x62, room %d) f=%d countdown %s %.1f s\n",
               g_CurrentPlayer->prop->stan ? (s32) g_CurrentPlayer->prop->stan->room : -1, frame,
               countdownTimerIsRunning() ? "running" : "off", countdownTimerGetValue() / 60.0f);
        return;
    }
    if (t0 < 0 || frame <= t0) return;
    {
        s32 t = frame - t0;
        PropRecord *bp = g_CurrentPlayer->prop;
        g_PortGotoActive = 1;
        if (look == 2 && s_tpHeli)
        {   /* GE_TRAINV4H_ESCLOOK=2: stand where he landed and watch */
            done = 1;
            tpLook(s_tpHeli->runtime_pos.f[0], s_tpHeli->runtime_pos.f[1], s_tpHeli->runtime_pos.f[2], 4.0f);
        }
        if (!done && tpWalk(-3413.0f, 28.0f, s)) { done = 1; printf("trainv4h: test: Bond at the exit pad 0xcb f=%d (t=%d) heli state %d t=%.0f\n", frame, t, s_hState, s_hT); }
        if (look == 1 && s_tpHeli && s_hState >= 1)
        {   /* look at the heli while running (stick stays forward) */
            tpLook(s_tpHeli->runtime_pos.f[0], s_tpHeli->runtime_pos.f[1], s_tpHeli->runtime_pos.f[2], 4.0f);
        }
        if (!done && g_PortGotoStickY > 0) g_PortGotoStickY = 80;   /* full run, like a player */
        if (done) g_PortGotoStickY = 0;
        if ((t % 30) == 0)
            printf("trainv4hesc t=%d bond=(%.0f %.0f %.0f) room %d heli st%d t=%.0f pos=(%.0f %.0f) cd=%.1f\n", t, bp->pos.f[0] / s, bp->pos.f[1] / s, bp->pos.f[2] / s,
                   bp->stan ? (s32) bp->stan->room : -1, s_hState, s_hT, s_tpHeli ? s_tpHeli->runtime_pos.f[0] / s : 0.0f, s_tpHeli ? s_tpHeli->runtime_pos.f[1] / s : 0.0f,
                   countdownTimerIsRunning() ? countdownTimerGetValue() / 60.0f : -1.0f);
        if ((t % 30) == 15 && t < 1500) { char nm[24]; snprintf(nm, sizeof nm, "esc_%04d", t); tpSnap(frame, nm); }
    }
}

static void tpNatTick(s32 logon, s32 frame)
{
    static s32 wreck = -2, push = -2, lid = -9, ldone = 0, once = 0;
    ChrRecord *nat = tpChr(0x46);
    f32 s = get_room_data_float2();
    s32 done = (objectiveregisters1 & 0x30000) != 0;
    if (wreck == -2) { wreck = tpEnvI("GE_TRAINV3C_WRECK"); push = tpEnvI("GE_TRAINV3C_PUSH"); }
    if (logon && !once)
    {
        once = 1;
        printf("trainv3c: pads 81 room %d, 98 room %d (%.0f %.0f %.0f), 203 room %d, 204 room %d\n", tpPadRoom(81), tpPadRoom(98),
               g_CurrentSetup.pads[98].pos.f[0] / s, g_CurrentSetup.pads[98].pos.f[1] / s, g_CurrentSetup.pads[98].pos.f[2] / s,
               tpPadRoom(203), tpPadRoom(204));
    }
    if (frame == wreck)
    {
        s32 t;
        for (t = 0x29; t <= 0x2a; t++)
        {
            ObjectRecord *o = objFindByTagId(t);
            if (o && o->prop && !objGetDestroyedLevel(o))
                objApplyDamage(o, ((o->damage - o->maxdamage) + 1) / 250.0f, &o->runtime_pos, 0x1D, -1);
            printf("trainv3c: test: computer %x %s\n", t, o ? (objIsHealthy(o) ? "still healthy" : "destroyed") : "missing");
        }
    }
    if (frame == push && nat)
    {
        s32 pp = tpEnvI("GE_TRAINV3C_PUSHPAD");
        if (pp < 0) pp = 83;
        tpTeleChr(nat, pp);
        printf("trainv3c: test: Natalya knocked to pad %d (%.0f %.0f)\n", pp, nat->prop->pos.f[0] / s, nat->prop->pos.f[2] / s);
    }
    if (!logon) return;
    if (nat == NULL)
    {
        if (lid != -1) printf("trainv3c: natalya f=%d gone/removed\n", frame);
        lid = -1;
        return;
    }
    {
        s32 id = tpAiId(nat->ailist);
        f32 d = chrGetDistanceToPad(nat, 81) / s;
        s32 br = g_CurrentPlayer->prop->stan ? (s32) g_CurrentPlayer->prop->stan->room : -1;
        if (id != lid || done != ldone || (frame % 150) == 0 || (push >= 0 && frame > push && frame < push + 400 && (frame % 15) == 0))
            printf("trainv3c: natalya f=%d ai=%x dpc=%.0f pos=(%.0f %.0f) dmg=%.1f dead=%d hack=%s bondroom=%d pc=%d/%d\n", frame, id, d,
                   nat->prop->pos.f[0] / s, nat->prop->pos.f[2] / s, nat->damage, chrIsDead(nat) ? 1 : 0, done ? "done" : "running", br,
                   objFindByTagId(0x29) ? objIsHealthy(objFindByTagId(0x29)) : -1, objFindByTagId(0x2a) ? objIsHealthy(objFindByTagId(0x2a)) : -1);
        lid = id; ldone = done;
    }
}


/* ========================================= v4u: finale warning lamps (007) ==
 * Real red warning lamps on the wagon ceilings (TP_LAMP_N fixtures: housing
 * plus red dome lens). Dark before T-10; from T-10 s of the HUD countdown
 * (train_t30 / ai_31 / natural) the lenses light up and a rotating mirror
 * sweeps red light over the room vertices around each lamp. No global tint.
 * Sound: ALARM1_SFX (the game's own "last 10 seconds" alarm), started once.
 * 007 only (s_tpSetupOk). Countdown/finale logic unchanged. */
#include "port_trainpatch_lamps.h"
#include "game/dyn.h"
#include "game/bgroomtrans.h"
#include "game/matrixmath.h"
extern float g_portAlarmRed;
extern void portRoomCacheClear(void);
#define TP_LG_SEG 8
#define TP_LG_MAX 16384
#define TP_BC_SEG 24
#define TP_BC_MAXV 12000
static Vtx s_tpBeac[2][TP_BC_MAXV];   /* v4w beacon, independent triangles: [0] off, [1] lit */
static s32 s_tpBeacNV, s_tpBcN1, s_tpBcN2;   /* v4z: [0,N1) fixed, [N1,N2) rotating, [N2,NV) glass */
static s32 s_tpLampGeoOk;
static f32 s_tpLampClock;   /* v4ac: in 60 Hz ticks of game time (was ++ per tick: 4x speed at tickhz 240) */
static s32 s_tpLampGlowPh = -1;
typedef struct { u8 *c; u8 r, g, b; u8 lamp; u8 room; f32 ang, w; } TpLampGlow;
static const void *s_tpLGBuf[64];   /* v4x: room vertex buffer each entry was captured from */
static TpLampGlow s_tpLG[TP_LG_MAX];
static u8 s_tpLGBoss[64];   /* v4y: Trevelyan/Ourumov rooms with the full red wash */
/* s_tpLGN: -1 = not captured (declared at the top) */
static u8 s_tpLGRoom[64];

static void tpLampVtx(Vtx *v, f32 x, f32 y, f32 z, u8 r, u8 g, u8 b)
{
    v->v.ob[0] = (s16) (x * 16); v->v.ob[1] = (s16) (y * 16); v->v.ob[2] = (s16) (z * 16);
    v->v.flag = 0; v->v.tc[0] = v->v.tc[1] = 0;
    v->v.cn[0] = r; v->v.cn[1] = g; v->v.cn[2] = b; v->v.cn[3] = 255;
}
/* v4w: round industrial warning beacon (Rudi: smaller, much rounder and more
 * detailed). Hangs from the ceiling (y 0 down): mounting flange with bolt
 * ring, ribbed cylindrical housing, chrome lens collar, 16x6 glass dome with
 * an inner reflector, wire guard (4 curved bars + ring). Lit: the dome
 * glows, one bright lobe = the rotating mirror. Built at 64 vertex units per unit for fine detail. */
typedef struct { f32 r, g, b; } TpCol;
static void tpBcTri(const f32 *p0, const f32 *p1, const f32 *p2, TpCol c0off, TpCol c0on, TpCol c1off, TpCol c1on, TpCol c2off, TpCol c2on)
{
    const f32 *p[3] = { p0, p1, p2 };
    TpCol co[3] = { c0off, c1off, c2off }, cn[3] = { c0on, c1on, c2on };
    s32 k;
    if (s_tpBeacNV + 3 > TP_BC_MAXV) return;
    for (k = 0; k < 3; k++)
    {
        tpLampVtx(&s_tpBeac[0][s_tpBeacNV + k], 8 * p[k][0], 8 * p[k][1], 8 * p[k][2], tpClampU8(co[k].r), tpClampU8(co[k].g), tpClampU8(co[k].b));
        tpLampVtx(&s_tpBeac[1][s_tpBeacNV + k], 8 * p[k][0], 8 * p[k][1], 8 * p[k][2], tpClampU8(cn[k].r), tpClampU8(cn[k].g), tpClampU8(cn[k].b));
    }
    s_tpBeacNV += 3;
}
/* surface of revolution band between (r0,y0) and (r1,y1); colour by angle */
static void tpBcBand(f32 r0, f32 y0, f32 r1, f32 y1, TpCol off, TpCol on, s32 lens)
{
    s32 i;
    for (i = 0; i < TP_BC_SEG; i++)
    {
        f32 a0 = i * (6.2831853f / TP_BC_SEG), a1 = (i + 1) * (6.2831853f / TP_BC_SEG);
        f32 A[3] = { r0 * cosf(a0), y0, r0 * sinf(a0) }, B[3] = { r0 * cosf(a1), y0, r0 * sinf(a1) };
        f32 C[3] = { r1 * cosf(a1), y1, r1 * sinf(a1) }, D[3] = { r1 * cosf(a0), y1, r1 * sinf(a0) };
        TpCol o0 = off, o1 = off, n0 = on, n1 = on;
        f32 s0 = 0.78f + 0.22f * cosf(a0 - 0.8f), s1 = 0.78f + 0.22f * cosf(a1 - 0.8f);   /* soft key light */
        o0.r *= s0; o0.g *= s0; o0.b *= s0; o1.r *= s1; o1.g *= s1; o1.b *= s1;
        if (lens)
        {   /* lit lens: base glow + mirror lobe around angle 0 */
            f32 c0 = cosf(a0), c1 = cosf(a1), l0 = c0 > 0 ? c0 * c0 * c0 : 0, l1 = c1 > 0 ? c1 * c1 * c1 : 0;
            n0.r = 255; n0.g = on.g + 200 * l0; n0.b = on.b + 170 * l0;
            n1.r = 255; n1.g = on.g + 200 * l1; n1.b = on.b + 170 * l1;
        }
        else { n0.r *= s0; n0.g *= s0; n0.b *= s0; n1.r *= s1; n1.g *= s1; n1.b *= s1; }
        tpBcTri(A, B, C, o0, n0, o1, n1, o1, n1);
        tpBcTri(A, C, D, o0, n0, o1, n1, o0, n0);
    }
}
/* v4aa: beacon rebuilt from lathe profiles with per-vertex normal shading
 * (light from below/front), 32 sides. Fixed: bolted flange, housing, chrome
 * collar, motor post, bulb. Rotating: chrome parabolic
 * reflector only. Glass: smooth 32x10 hemisphere drawn per frame (fixed mesh,
 * translucent), lit where the reflector currently points. */
#define TP_DOME_SEG 32
#define TP_DOME_RING 10
static f32 s_tpDomeP[TP_DOME_RING + 1][TP_DOME_SEG + 1][4];   /* x, y, z, shade */
static f32 tpBcShade(f32 nx, f32 ny, f32 nz, f32 spec)
{
    static const f32 L[3] = { 0.42f, -0.78f, 0.46f };
    f32 l = sqrtf(nx * nx + ny * ny + nz * nz), d;
    if (l < 1e-6f) return 0.6f;
    d = (nx * L[0] + ny * L[1] + nz * L[2]) / l;
    if (d < 0) d = 0;
    return 0.38f + 0.62f * d + spec * d * d * d * d * d * d;
}
static TpCol tpBcMul(TpCol c, f32 k) { c.r *= k; c.g *= k; c.b *= k; return c; }
/* lathe between profile points (r, y); normal from the profile slope */
static s32 s_tpBcSeg = TP_BC_SEG;
static void tpBcLathe(const f32 (*pr)[2], s32 n, TpCol off, TpCol on, f32 spec, f32 onemit)
{
    s32 i, j;
    const s32 SEG = s_tpBcSeg;
    for (j = 0; j + 1 < n; j++)
    {
        f32 r0 = pr[j][0], y0 = pr[j][1], r1 = pr[j + 1][0], y1 = pr[j + 1][1];
        f32 tr = r1 - r0, ty = y1 - y0, nr = ty, ny = -tr;   /* outward normal (y down = -) */
        if (nr < 0 || (nr == 0 && ny > 0)) { nr = -nr; ny = -ny; }
        for (i = 0; i < SEG; i++)
        {
            f32 a0 = i * (6.2831853f / SEG), a1 = (i + 1) * (6.2831853f / SEG);
            f32 A[3] = { r0 * cosf(a0), y0, r0 * sinf(a0) }, B[3] = { r0 * cosf(a1), y0, r0 * sinf(a1) };
            f32 C[3] = { r1 * cosf(a1), y1, r1 * sinf(a1) }, D[3] = { r1 * cosf(a0), y1, r1 * sinf(a0) };
            f32 s0 = tpBcShade(nr * cosf(a0), ny, nr * sinf(a0), spec), s1 = tpBcShade(nr * cosf(a1), ny, nr * sinf(a1), spec);
            TpCol o0 = tpBcMul(off, s0), o1 = tpBcMul(off, s1);
            TpCol n0 = tpBcMul(on, onemit + (1 - onemit) * s0), n1 = tpBcMul(on, onemit + (1 - onemit) * s1);
            tpBcTri(A, B, C, o0, n0, o1, n1, o1, n1);
            tpBcTri(A, C, D, o0, n0, o1, n1, o0, n0);
        }
    }
}
/* small box (axis aligned) with face shading */
static void tpBcBox(f32 x0, f32 y0, f32 z0, f32 x1, f32 y1, f32 z1, TpCol c)
{
    static const s32 F[6][4] = { {0,1,3,2}, {4,6,7,5}, {0,4,5,1}, {2,3,7,6}, {0,2,6,4}, {1,5,7,3} };
    static const f32 N[6][3] = { {-1,0,0}, {1,0,0}, {0,-1,0}, {0,1,0}, {0,0,-1}, {0,0,1} };
    f32 P[8][3];
    s32 f, k;
    for (k = 0; k < 8; k++) { P[k][0] = (k & 4) ? x1 : x0; P[k][1] = (k & 2) ? y1 : y0; P[k][2] = (k & 1) ? z1 : z0; }
    for (f = 0; f < 6; f++)
    {
        TpCol t = tpBcMul(c, tpBcShade(N[f][0], N[f][1], N[f][2], 0.0f));
        tpBcTri(P[F[f][0]], P[F[f][1]], P[F[f][2]], t, t, t, t, t, t);
        tpBcTri(P[F[f][0]], P[F[f][2]], P[F[f][3]], t, t, t, t, t, t);
    }
}
static void tpLampGeo(void)
{
    static const TpCol steel = { 112, 116, 120 }, paint = { 58, 60, 62 }, chrome = { 200, 204, 212 }, black = { 30, 30, 32 };
    static const TpCol bolt = { 150, 152, 156 }, bulboff = { 80, 62, 54 }, bulbon = { 255, 246, 220 };
    static const TpCol refoff = { 150, 150, 156 }, refon = { 255, 236, 205 };
    s32 k, j;
    s_tpBeacNV = 0;
    {   /* bolted ceiling flange: disc with a rolled rim */
        static const f32 pf[][2] = { {0.001f, 0.25f}, {1.55f, 0.25f}, {1.55f, -0.10f}, {1.50f, -0.16f}, {1.38f, -0.19f}, {1.12f, -0.20f} };
        tpBcLathe(pf, 6, steel, steel, 0.25f, 0.0f);
    }
    for (k = 0; k < 6; k++)
    {   /* 6 hex-ish bolt heads on the flange */
        f32 a = k * 1.0472f + 0.26f, bx = 1.32f * cosf(a), bz = 1.32f * sinf(a);
        static const f32 pb[][2] = { {0.11f, -0.19f}, {0.11f, -0.25f}, {0.07f, -0.28f}, {0.001f, -0.29f} };
        s32 n0 = s_tpBeacNV, q;
        s_tpBcSeg = 8; tpBcLathe(pb, 4, bolt, bolt, 0.4f, 0.0f); s_tpBcSeg = TP_BC_SEG;
        for (q = n0; q < s_tpBeacNV; q++)
        {   /* move the lathe to the bolt position (vertices are 4x units) */
            s_tpBeac[0][q].v.ob[0] += (s16) (bx * 128); s_tpBeac[0][q].v.ob[2] += (s16) (bz * 128);
            s_tpBeac[1][q].v.ob[0] += (s16) (bx * 128); s_tpBeac[1][q].v.ob[2] += (s16) (bz * 128);
        }
    }
    {   /* painted housing with two rolled ribs, then the chrome lens collar */
        static const f32 ph[][2] = { {1.12f, -0.20f}, {1.06f, -0.24f}, {1.04f, -0.40f}, {1.10f, -0.44f}, {1.10f, -0.52f}, {1.04f, -0.56f},
                                     {1.04f, -0.74f}, {1.10f, -0.78f}, {1.10f, -0.86f}, {1.04f, -0.90f}, {1.04f, -0.96f} };
        static const f32 pc[][2] = { {1.04f, -0.96f}, {1.12f, -1.00f}, {1.14f, -1.06f}, {1.12f, -1.12f}, {1.02f, -1.15f}, {0.96f, -1.15f} };
        tpBcLathe(ph, 11, paint, paint, 0.15f, 0.0f);
        tpBcLathe(pc, 6, chrome, chrome, 1.2f, 0.0f);
    }
    s_tpBcSeg = 16;
    {   /* inside: base plate, motor post, socket and bulb (fixed) */
        static const f32 pi_[][2] = { {0.96f, -1.15f}, {0.001f, -1.16f} };
        static const f32 pp[][2] = { {0.10f, -1.16f}, {0.10f, -1.38f} };
        static const f32 ps[][2] = { {0.20f, -1.38f}, {0.20f, -1.48f}, {0.14f, -1.52f} };
        static const f32 pl[][2] = { {0.14f, -1.52f}, {0.18f, -1.58f}, {0.20f, -1.66f}, {0.18f, -1.74f}, {0.12f, -1.80f}, {0.001f, -1.83f} };
        tpBcLathe(pi_, 2, black, black, 0.0f, 0.0f);
        tpBcLathe(pp, 2, steel, steel, 0.5f, 0.0f);
        tpBcLathe(ps, 3, chrome, chrome, 0.8f, 0.0f);
        tpBcLathe(pl, 6, bulboff, bulbon, 0.3f, 1.0f);
    }
    s_tpBcSeg = TP_BC_SEG;
    s_tpBcN1 = s_tpBeacNV;
    /* ROTATING: chrome parabolic dish around the bulb, opening towards +x */
    for (j = 0; j < 5; j++)
        for (k = 0; k < 16; k++)
        {
            f32 u0 = j / 5.0f, u1 = (j + 1) / 5.0f, v0 = k * (3.14159f / 16) - 1.5708f, v1 = (k + 1) * (3.14159f / 16) - 1.5708f;
            /* half dish (back hemisphere of the axis) so the bulb stays visible from the front */
            f32 R = 0.62f;
            f32 x00 = -0.40f + 0.40f * u0 * u0, x10 = -0.40f + 0.40f * u1 * u1;
            f32 A[3] = { x00, -1.66f + R * u0 * sinf(v0), R * u0 * cosf(v0) }, B[3] = { x00, -1.66f + R * u0 * sinf(v1), R * u0 * cosf(v1) };
            f32 C[3] = { x10, -1.66f + R * u1 * sinf(v1), R * u1 * cosf(v1) }, D[3] = { x10, -1.66f + R * u1 * sinf(v0), R * u1 * cosf(v0) };
            f32 sh0 = 0.55f + 0.45f * (1 - u0) , sh1 = 0.55f + 0.45f * (1 - u1);
            f32 rim = 0.75f + 0.25f * cosf(v0 * 2.0f);
            TpCol o0 = tpBcMul(refoff, sh0 * rim), o1 = tpBcMul(refoff, sh1 * rim), n0 = tpBcMul(refon, 0.75f + 0.25f * sh0), n1 = tpBcMul(refon, 0.75f + 0.25f * sh1);
            tpBcTri(A, B, C, o0, n0, o0, n0, o1, n1);
            tpBcTri(A, C, D, o0, n0, o1, n1, o1, n1);
        }
    {   /* reflector carrier arm to the motor post */
        tpBcBox(-0.42f, -1.40f, -0.03f, -0.05f, -1.36f, 0.03f, steel);
    }
    s_tpBcN2 = s_tpBeacNV;
    for (j = 0; j <= TP_DOME_RING; j++)
        for (k = 0; k <= TP_DOME_SEG; k++)
        {   /* glass: smooth squashed hemisphere from the collar */
            f32 t = j * (1.5708f / TP_DOME_RING), a = k * (6.2831853f / TP_DOME_SEG);
            f32 r = 0.95f * cosf(t), y = -1.15f - 1.02f * sinf(t);
            s_tpDomeP[j][k][0] = r * cosf(a); s_tpDomeP[j][k][1] = y; s_tpDomeP[j][k][2] = r * sinf(a);
            s_tpDomeP[j][k][3] = tpBcShade(cosf(t) * cosf(a), -sinf(t), cosf(t) * sinf(a), 1.5f);
        }
    if (tpLogOn()) printf("trainv4aa: beacon %d/%d/%d vertices\n", s_tpBcN1, s_tpBcN2, s_tpBeacNV);
    s_tpLampGeoOk = 1;
}
/* per-frame dome: fixed mesh, colours follow the reflector angle phi */
static Vtx s_tpDomeOff[TP_DOME_RING * 8][2 * (TP_DOME_SEG / 8 + 1)];   /* v4ab: the unlit dome never changes - built once */
static s32 s_tpDomeOffOk;
static Gfx *tpDomeDraw(Gfx *gdl, s32 lit, f32 phi)
{
    s32 j, k;
    if (!lit && s_tpDomeOffOk)
    {
        s32 n = TP_DOME_SEG / 8 + 1, q, c;
        for (c = 0; c < TP_DOME_RING * 8; c++)
        {
            gSPVertex(gdl++, osVirtualToPhysical(s_tpDomeOff[c]), 2 * n, 0);
            for (q = 0; q + 1 < n; q++)
                gSP2Triangles(gdl++, q * 2, q * 2 + 2, q * 2 + 3, 0, q * 2, q * 2 + 3, q * 2 + 1, 0);
        }
        return gdl;
    }
    for (j = 0; j < TP_DOME_RING; j++)
    {   /* each ring in eighths: 2 x 5 vertices per load (TRI4 indices 0-15) */
        s32 h;
        for (h = 0; h < 8; h++)
        {
            s32 k0 = h * (TP_DOME_SEG / 8), n = TP_DOME_SEG / 8 + 1, q;
            Vtx *v = lit ? dynAllocateVertices(2 * n) : s_tpDomeOff[j * 8 + h];
            if (v == NULL) return gdl;
            for (q = 0; q < n; q++)
                for (k = 0; k < 2; k++)
                {
                    f32 *P = s_tpDomeP[j + k][k0 + q];
                    f32 a = (k0 + q) * (6.2831853f / TP_DOME_SEG), sh = P[3], cs = cosf(a - phi), lobe = cs > 0 ? cs * cs * cs * cs : 0;
                    f32 r, g, b, al;
                    if (lit)
                    {
                        f32 hot = lobe * (0.55f + 0.45f * (1.0f - (f32) (j + k) / TP_DOME_RING));
                        r = 150 + 90 * sh + 60 * hot; g = 10 + 25 * sh + 190 * hot; b = 8 + 20 * sh + 150 * hot; al = 120 + 110 * hot;
                    }
                    else { r = 38 + 120 * sh; g = 6 + 30 * sh * sh; b = 6 + 30 * sh * sh; al = 205; }
                    tpLampVtx(&v[q * 2 + k], 8 * P[0], 8 * P[1], 8 * P[2], tpClampU8(r), tpClampU8(g), tpClampU8(b));
                    v[q * 2 + k].v.cn[3] = tpClampU8(al);
                }
            gSPVertex(gdl++, osVirtualToPhysical(v), 2 * n, 0);
            for (q = 0; q + 1 < n; q++)
                gSP2Triangles(gdl++, q * 2, q * 2 + 2, q * 2 + 3, 0, q * 2, q * 2 + 3, q * 2 + 1, 0);
        }
    }
    if (!lit) s_tpDomeOffOk = 1;
    return gdl;
}

/* ===================== v4aa: modelled loco cab door (007) =====================
 * Rudi: "die tuere komplett neu designen und logisch von vornherein". The ROM
 * leaf (a flat riveted slab) is hidden on 007 and this door is drawn in its
 * place: a steel jamb/header frame in the bulkhead, a 3.3-unit thick leaf
 * filling the opening (perimeter flat bar, two stiffeners, kick plate, rivet
 * rows, wired cab window, lock case with lever handle) and five real butt
 * hinges on the hinge edge - two frame knuckles + one leaf knuckle each, strap
 * plates bolted to leaf and jamb, a thin pin with a head through all three.
 * Leaf parts follow the ROM tip-over (pivot = ROM leaf bottom front edge).
 * Vertices are 32/unit; GE's TRI4 only indexes vertices 0-15, so quads are
 * batched 4 per load. */
#define TD_CACHE_MAX 12000
static Vtx s_tdCache[2][TD_CACHE_MAX];   /* [0] frame side, [1] leaf (unrotated) */
static s32 s_tdCacheN[2] = { -1, -1 };
static s32 s_tdRec = -1;                 /* >= 0: tdQuadN records quads of that side */
static Vtx *s_tdB;
static s32 s_tdN;
static Gfx *s_tdG;
static f32 s_tdC = 1.0f, s_tdS = 0.0f;   /* leaf tip rotation */
static void tdFlush(void)
{
    s32 q;
    if (s_tdB == NULL || s_tdN == 0) return;
    gSPVertex(s_tdG++, osVirtualToPhysical(s_tdB), s_tdN, 0);
    for (q = 0; q + 4 <= s_tdN; q += 4) gSP2Triangles(s_tdG++, q, q + 1, q + 2, 0, q, q + 2, q + 3, 0);
    s_tdB = NULL; s_tdN = 0;
}
static f32 tdShade(f32 nx, f32 ny, f32 nz)
{
    static const f32 L[3] = { 0.78f, 0.36f, 0.50f };
    f32 l = sqrtf(nx * nx + ny * ny + nz * nz), d;
    if (l < 1e-6f) return 0.7f;
    d = (nx * L[0] + ny * L[1] + nz * L[2]) / l;
    return 0.34f + 0.66f * (d > 0 ? d : 0) + 0.10f * (d < 0 ? -d : 0);
}
static void tdV(Vtx *v, f32 x, f32 y, f32 z, s32 door, f32 r, f32 g, f32 b)
{
    if (door == 1 && (s_tdC != 1.0f || s_tdS != 0.0f))
    {   /* ROM tip-over: top falls towards +x about the leaf's bottom front edge */
        f32 dx = x - (-218.0f), dy = y - (-172.0f);
        x = -218.0f + dx * s_tdC + dy * s_tdS;
        y = -172.0f - dx * s_tdS + dy * s_tdC;
    }
    v->v.ob[0] = (s16) (x * 32); v->v.ob[1] = (s16) (y * 32); v->v.ob[2] = (s16) (z * 32);
    v->v.flag = 0; v->v.tc[0] = v->v.tc[1] = 0;
    v->v.cn[0] = tpClampU8(r); v->v.cn[1] = tpClampU8(g); v->v.cn[2] = tpClampU8(b); v->v.cn[3] = 255;
}
/* quad with per-corner normals (n: 4 x 3) */
static void tdQuadN(const f32 (*p)[3], const f32 (*n)[3], const TpCol *c, s32 door)
{
    s32 k;
    Vtx *dst;
    if (s_tdRec >= 0)
    {   /* v4ab: building the static caches - door 0 -> frame, 1 -> leaf */
        s32 w = door ? 1 : 0;
        if (s_tdCacheN[w] + 4 > TD_CACHE_MAX) return;
        dst = &s_tdCache[w][s_tdCacheN[w]];
        s_tdCacheN[w] += 4;
    }
    else
    {
        if (s_tdN + 4 > 16) tdFlush();
        if (s_tdB == NULL) { s_tdB = dynAllocateVertices(16); s_tdN = 0; if (s_tdB == NULL) return; }
        dst = &s_tdB[s_tdN];
        s_tdN += 4;
    }
    for (k = 0; k < 4; k++)
    {
        f32 sh = tdShade(n[k][0], n[k][1], n[k][2]);
        /* wear: grime towards the floor, blotchy paint, rust bloom low down */
        f32 hy = (p[k][1] + 172.0f) * (1.0f / 35.0f), w, rr, rust;
        u32 hs = (u32) (s32) (p[k][0] * 7.0f) * 73856093u ^ (u32) (s32) (p[k][1] * 3.0f) * 19349663u ^ (u32) (s32) (p[k][2] * 3.0f) * 83492791u;
        rr = (f32) ((hs >> 8) & 1023) * (1.0f / 1023.0f);
        if (hy < 0) hy = 0;
        if (hy > 1) hy = 1;
        w = (0.74f + 0.26f * hy) * (0.90f + 0.16f * rr);
        rust = (rr > 0.72f) ? (rr - 0.72f) * 2.2f * (1.0f - hy) : 0.0f;
        if (c->b < 40 && c->r < 40) { w = 0.8f + 0.5f * hy; rust = 0; }   /* glass / keyhole: sky sheen up top */
        sh *= w;
        tdV(&dst[k], p[k][0], p[k][1], p[k][2], door,
            (c->r * (1 - rust) + 96 * rust) * sh, (c->g * (1 - rust) + 58 * rust) * sh, (c->b * (1 - rust) + 34 * rust) * sh);
    }
}
static void tdBox(f32 x0, f32 y0, f32 z0, f32 x1, f32 y1, f32 z1, TpCol c, s32 door)
{
    static const s32 F[6][4] = { {0,1,3,2}, {4,6,7,5}, {0,4,5,1}, {2,3,7,6}, {0,2,6,4}, {1,5,7,3} };
    static const f32 N[6][3] = { {-1,0,0}, {1,0,0}, {0,-1,0}, {0,1,0}, {0,0,-1}, {0,0,1} };
    f32 P[8][3];
    s32 f, k;
    for (k = 0; k < 8; k++) { P[k][0] = (k & 4) ? x1 : x0; P[k][1] = (k & 2) ? y1 : y0; P[k][2] = (k & 1) ? z1 : z0; }
    for (f = 0; f < 6; f++)
    {
        f32 q[4][3], n[4][3];
        for (k = 0; k < 4; k++) { q[k][0] = P[F[f][k]][0]; q[k][1] = P[F[f][k]][1]; q[k][2] = P[F[f][k]][2]; n[k][0] = N[f][0]; n[k][1] = N[f][1]; n[k][2] = N[f][2]; }
        tdQuadN((const f32 (*)[3]) q, (const f32 (*)[3]) n, &c, door);
    }
}
/* round cylinder along y (axis cx, cz), smooth normals, flat caps */
static void tdCylY(f32 cx, f32 cz, f32 r, f32 y0, f32 y1, TpCol c, s32 door, s32 seg)
{
    s32 k;
    for (k = 0; k < seg; k++)
    {
        f32 a0 = k * (6.2831853f / seg), a1 = (k + 1) * (6.2831853f / seg);
        f32 c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        f32 q[4][3] = { { cx + r * c0, y0, cz + r * s0 }, { cx + r * c1, y0, cz + r * s1 }, { cx + r * c1, y1, cz + r * s1 }, { cx + r * c0, y1, cz + r * s0 } };
        f32 n[4][3] = { { c0, 0, s0 }, { c1, 0, s1 }, { c1, 0, s1 }, { c0, 0, s0 } };
        f32 t[4][3] = { { cx, y1, cz }, { cx + r * c0, y1, cz + r * s0 }, { cx + r * c1, y1, cz + r * s1 }, { cx, y1, cz } };
        f32 u[4][3] = { { cx, y0, cz }, { cx + r * c1, y0, cz + r * s1 }, { cx + r * c0, y0, cz + r * s0 }, { cx, y0, cz } };
        f32 nu[4][3] = { { 0.2f * c0, 1, 0.2f * s0 }, { 0.2f * c0, 1, 0.2f * s0 }, { 0.2f * c1, 1, 0.2f * s1 }, { 0, 1, 0 } };
        f32 nd[4][3] = { { 0, -1, 0 }, { 0, -1, 0 }, { 0, -1, 0 }, { 0, -1, 0 } };
        tdQuadN((const f32 (*)[3]) q, (const f32 (*)[3]) n, &c, door);
        tdQuadN((const f32 (*)[3]) t, (const f32 (*)[3]) nu, &c, door);
        tdQuadN((const f32 (*)[3]) u, (const f32 (*)[3]) nd, &c, door);
    }
}
/* round cylinder along z (lever handle) */
static void tdCylZ(f32 cx, f32 cy, f32 r, f32 z0, f32 z1, TpCol c, s32 door, s32 seg)
{
    s32 k;
    for (k = 0; k < seg; k++)
    {
        f32 a0 = k * (6.2831853f / seg), a1 = (k + 1) * (6.2831853f / seg);
        f32 c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        f32 q[4][3] = { { cx + r * c0, cy + r * s0, z0 }, { cx + r * c1, cy + r * s1, z0 }, { cx + r * c1, cy + r * s1, z1 }, { cx + r * c0, cy + r * s0, z1 } };
        f32 n[4][3] = { { c0, s0, 0 }, { c1, s1, 0 }, { c1, s1, 0 }, { c0, s0, 0 } };
        f32 e[4][3] = { { cx, cy, z1 }, { cx + r * c0, cy + r * s0, z1 }, { cx + r * c1, cy + r * s1, z1 }, { cx, cy, z1 } };
        f32 ne[4][3] = { { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 } };
        tdQuadN((const f32 (*)[3]) q, (const f32 (*)[3]) n, &c, door);
        tdQuadN((const f32 (*)[3]) e, (const f32 (*)[3]) ne, &c, door);
    }
}
/* domed rivet head on a +x facing surface at x */
static void tdRivet(f32 x, f32 y, f32 z, f32 r, TpCol c, s32 door)
{
    s32 k, j;
    for (j = 0; j < 2; j++)
        for (k = 0; k < 8; k++)
        {
            f32 a0 = k * 0.785398f, a1 = (k + 1) * 0.785398f, t0 = j * 0.785398f, t1 = (j + 1) * 0.785398f;
            f32 r0 = r * cosf(t0), r1 = r * cosf(t1), h0 = r * 0.7f * sinf(t0), h1 = r * 0.7f * sinf(t1);
            f32 q[4][3] = { { x + h0, y + r0 * cosf(a0), z + r0 * sinf(a0) }, { x + h0, y + r0 * cosf(a1), z + r0 * sinf(a1) },
                            { x + h1, y + r1 * cosf(a1), z + r1 * sinf(a1) }, { x + h1, y + r1 * cosf(a0), z + r1 * sinf(a0) } };
            f32 n[4][3] = { { sinf(t0), cosf(t0) * cosf(a0), cosf(t0) * sinf(a0) }, { sinf(t0), cosf(t0) * cosf(a1), cosf(t0) * sinf(a1) },
                            { sinf(t1), cosf(t1) * cosf(a1), cosf(t1) * sinf(a1) }, { sinf(t1), cosf(t1) * cosf(a0), cosf(t1) * sinf(a0) } };
            tdQuadN((const f32 (*)[3]) q, (const f32 (*)[3]) n, &c, door);
        }
}
static void tdFlat(f32 x, f32 y0, f32 z0, f32 y1, f32 z1, TpCol c, s32 door)
{   /* +x facing flat quad */
    f32 q[4][3] = { { x, y0, z0 }, { x, y0, z1 }, { x, y1, z1 }, { x, y1, z0 } };
    f32 n[4][3] = { { 1, 0, 0 }, { 1, 0, 0 }, { 1, 0, 0 }, { 1, 0, 0 } };
    tdQuadN((const f32 (*)[3]) q, (const f32 (*)[3]) n, &c, door);
}
/* v4ab: the door model. pins = 0: frame (door 0) + leaf (door 1) parts,
 * built once into static vertex caches; pins = 1: only the five pins (their
 * colour follows the heat), rebuilt per frame. */
static void tdModel(s32 pins)
{
    static const TpCol frame = { 66, 72, 62 }, leaf = { 92, 98, 78 }, bar = { 82, 88, 70 }, kick = { 70, 74, 60 };
    static const TpCol rivet = { 104, 108, 92 }, hinge = { 78, 80, 76 }, glass = { 20, 26, 30 }, wframe = { 58, 62, 56 };
    static const TpCol lock = { 46, 48, 46 }, lever = { 132, 134, 128 }, keyh = { 8, 8, 8 };
    const f32 X1 = TP_DOOR_X1, Y0 = TP_DOOR_Y0, Y1 = TP_DOOR_Y1, Z0 = TP_DOOR_Z0, Z1 = TP_DOOR_Z1, AX = TP_DOOR_AX, AZ = TP_DOOR_AZ;
    const f32 JF = -217.55f;   /* jamb front face */
    f32 y, z;
    s32 i;
    if (!pins)
    {
    /* ---- frame: jambs, header, threshold, rivets (fixed) */
    tdBox(-222.4f, -172.0f, 0.0f, JF, -134.6f, 2.4f, frame, 0);
    tdBox(-222.4f, -172.0f, -19.1f, JF, -134.6f, -16.95f, frame, 0);
    tdBox(-222.4f, -137.05f, -16.95f, JF, -134.6f, 0.0f, frame, 0);
    tdBox(-222.0f, -172.05f, -16.95f, -217.9f, -171.85f, 0.0f, kick, 0);
    for (y = -170.4f; y < -135.5f; y += 3.1f) { tdRivet(JF, y, 1.6f, 0.30f, rivet, 0); tdRivet(JF, y, -18.2f, 0.30f, rivet, 0); }
    for (z = -15.6f; z < -0.8f; z += 3.0f) tdRivet(JF, -135.8f, z, 0.30f, rivet, 0);
    /* ---- leaf (tips with the ROM fall) */
    tdBox(TP_DOOR_X0, Y0, Z0, X1, Y1, Z1, leaf, 1);
    tdBox(X1, Y1 - 1.1f, Z0, X1 + 0.22f, Y1, Z1, bar, 1);
    tdBox(X1, Y0, Z0, X1 + 0.22f, Y0 + 1.2f, Z1, bar, 1);
    tdBox(X1, Y0 + 1.2f, Z1 - 1.1f, X1 + 0.22f, Y1 - 1.1f, Z1, bar, 1);
    tdBox(X1, Y0 + 1.2f, Z0, X1 + 0.22f, Y1 - 1.1f, Z0 + 1.1f, bar, 1);
    tdBox(X1, -159.3f, Z0 + 1.1f, X1 + 0.18f, -158.5f, Z1 - 1.1f, bar, 1);
    tdBox(X1, -150.0f, Z0 + 1.1f, X1 + 0.18f, -149.2f, Z1 - 1.1f, bar, 1);
    tdBox(X1, Y0 + 1.2f, Z0 + 1.1f, X1 + 0.12f, Y0 + 3.6f, Z1 - 1.1f, kick, 1);
    for (z = Z0 + 0.55f; z < Z1 - 0.3f; z += 2.3f) { tdRivet(X1 + 0.22f, Y1 - 0.55f, z, 0.26f, rivet, 1); tdRivet(X1 + 0.22f, Y0 + 0.6f, z, 0.26f, rivet, 1); }
    for (y = Y0 + 3.0f; y < Y1 - 1.5f; y += 2.6f) tdRivet(X1 + 0.22f, y, Z0 + 0.55f, 0.26f, rivet, 1);
    {   /* cab-side face (seen once the leaf lies face down): framed, two stiffeners, window back */
        const f32 X0 = TP_DOOR_X0, B = X0 - 0.2f;
        tdBox(B, Y1 - 1.1f, Z0, X0, Y1, Z1, bar, 1);
        tdBox(B, Y0, Z0, X0, Y0 + 1.2f, Z1, bar, 1);
        tdBox(B, Y0 + 1.2f, Z1 - 1.1f, X0, Y1 - 1.1f, Z1, bar, 1);
        tdBox(B, Y0 + 1.2f, Z0, X0, Y1 - 1.1f, Z0 + 1.1f, bar, 1);
        tdBox(B, -159.3f, Z0 + 1.1f, X0, -158.5f, Z1 - 1.1f, bar, 1);
        tdBox(B, -150.0f, Z0 + 1.1f, X0, -149.2f, Z1 - 1.1f, bar, 1);
        tdBox(X0 - 0.3f, -147.2f, -12.8f, X0, -140.2f, -4.4f, wframe, 1);
        tdBox(X0 - 0.31f, -146.5f, -12.1f, X0 - 0.3f, -140.9f, -5.1f, glass, 1);
        tdBox(X0 - 0.4f, -157.0f, -15.0f, X0, -153.0f, -13.6f, lock, 1);
    }
    /* wired cab window, upper half */
    tdBox(X1, -147.2f, -12.8f, X1 + 0.34f, -146.5f, -4.4f, wframe, 1);
    tdBox(X1, -140.9f, -12.8f, X1 + 0.34f, -140.2f, -4.4f, wframe, 1);
    tdBox(X1, -146.5f, -12.8f, X1 + 0.34f, -140.9f, -12.1f, wframe, 1);
    tdBox(X1, -146.5f, -5.1f, X1 + 0.34f, -140.9f, -4.4f, wframe, 1);
    tdFlat(X1 + 0.02f, -146.5f, -12.1f, -140.9f, -5.1f, glass, 1);
    tdBox(X1, -146.5f, -8.68f, X1 + 0.08f, -140.9f, -8.52f, wframe, 1);   /* glazing bar */
    /* lock case + lever handle on the latch side */
    tdBox(X1, -157.4f, -15.3f, X1 + 0.55f, -152.4f, -13.3f, lock, 1);
    tdBox(X1 + 0.55f, -154.6f, -14.7f, X1 + 1.05f, -153.8f, -13.9f, lock, 1);
    tdCylZ(X1 + 0.85f, -154.2f, 0.27f, -14.3f, -10.9f, lever, 1, 10);
    tdFlat(X1 + 0.56f, -156.7f, -14.5f, -155.7f, -14.1f, keyh, 1);
    }
    /* ---- five butt hinges on the hinge edge */
    for (i = 0; i < TP_HN; i++)
    {
        f32 hx, hy, hz, h = s_tpHHeat[i], r, g, b;
        TpCol pc;
        tpHingePos(i, &hx, &hy, &hz);
        if (!pins)
        {
        /* leaf: strap plate bolted to the leaf face + middle knuckle */
        tdBox(X1, hy - 0.62f, -4.9f, X1 + 0.16f, hy + 0.62f, Z1, hinge, 1);
        tdRivet(X1 + 0.16f, hy, -2.4f, 0.22f, rivet, 1);
        tdRivet(X1 + 0.16f, hy, -4.1f, 0.22f, rivet, 1);
        tdBox(X1, hy - 0.62f, Z1, AX, hy + 0.62f, AZ, hinge, 1);   /* plate wraps to the knuckle */
        tdCylY(AX, AZ, 0.50f, hy - 0.62f, hy + 0.62f, hinge, 1, 12);
        /* frame: two knuckles + strap plates on the jamb face */
        tdCylY(AX, AZ, 0.50f, hy + 0.72f, hy + 2.05f, hinge, 0, 12);
        tdCylY(AX, AZ, 0.50f, hy - 2.05f, hy - 0.72f, hinge, 0, 12);
        tdBox(JF, hy + 0.72f, AZ, JF + 0.16f, hy + 2.05f, 2.1f, hinge, 0);
        tdBox(JF, hy - 2.05f, AZ, JF + 0.16f, hy - 0.72f, 2.1f, hinge, 0);
        tdRivet(JF + 0.16f, hy + 1.38f, 1.35f, 0.22f, rivet, 0);
        tdRivet(JF + 0.16f, hy - 1.38f, 1.35f, 0.22f, rivet, 0);
            continue;
        }
        if (s_tpHBroken[i]) continue;   /* melted pin: gone */
        /* pin: steel -> dull red -> bright red -> orange-white */
        if (h < 0.4f) { f32 t = h / 0.4f; r = 150 + 10 * t; g = 154 - 129 * t; b = 162 - 146 * t; }
        else if (h < 0.75f) { f32 t = (h - 0.4f) / 0.35f; r = 160 + 95 * t; g = 25 + 30 * t; b = 16 - 6 * t; }
        else { f32 t = (h - 0.75f) / 0.25f; r = 255; g = 55 + 125 * t; b = 10 + 60 * t; }
        if (h > 0.3f) { f32 fl = 0.9f + 0.1f * sinf(s_tpLampClock * 0.9f + i); r *= fl; g *= fl; b *= fl; }
        if (h > 0.05f) { r = r * 1.35f; g = g * 1.35f; b = b * 1.35f; }   /* glowing: brighter than the shading */
        pc.r = r; pc.g = g; pc.b = b;
        tdCylY(AX, AZ, 0.24f, hy - 2.35f, hy + 2.12f, pc, 2, 12);
        tdCylY(AX, AZ, 0.40f, hy + 2.12f, hy + 2.36f, pc, 2, 12);   /* pin head */
    }
}
static Gfx *tdDrawCache(Gfx *gdl, s32 w, f32 c, f32 sn)
{   /* one matrix per side; 4 quads (16 vertices, TRI4 limit) per load */
    Mtx *m = dynAllocateMatrix();
    f32 mf[4][4];
    s32 q, k;
    if (m == NULL || s_tdCacheN[w] <= 0) return gdl;
    memset(mf, 0, sizeof(mf));
    /* v' = v/32 rotated about the ROM leaf's bottom front edge (-218, -172), as tdV did per vertex */
    mf[0][0] = c / 32.0f; mf[0][1] = -sn / 32.0f;
    mf[1][0] = sn / 32.0f; mf[1][1] = c / 32.0f;
    mf[2][2] = 1.0f / 32.0f;
    mf[3][0] = -218.0f - c * -218.0f - sn * -172.0f;
    mf[3][1] = -172.0f + sn * -218.0f - c * -172.0f;
    mf[3][3] = 1.0f;
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4]) m);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
    for (q = 0; q < s_tdCacheN[w]; q += 16)
    {
        s32 n = s_tdCacheN[w] - q > 16 ? 16 : s_tdCacheN[w] - q;
        gSPVertex(gdl++, osVirtualToPhysical(&s_tdCache[w][q]), n, 0);
        for (k = 0; k + 4 <= n; k += 4) gSP2Triangles(gdl++, k, k + 1, k + 2, 0, k, k + 2, k + 3, 0);
    }
    gSPPopMatrix(gdl++, G_MTX_MODELVIEW);
    return gdl;
}
static Gfx *tpCabDoorDraw(Gfx *gdl)
{
    f32 u = s_tpLokFall > 1 ? 1 : s_tpLokFall;
    s32 i;
    if (s_tdCacheN[0] < 0)
    {   /* v4ab: static geometry built once (was ~9000 vertices with trig per frame) */
        s_tdC = 1.0f; s_tdS = 0.0f;
        for (i = 0; i < 2; i++) s_tdCacheN[i] = 0;
        s_tdRec = 0; tdModel(0); s_tdRec = -1;
        if (tpLogOn()) printf("trainv4ab: cab door cache %d/%d vertices\n", s_tdCacheN[0], s_tdCacheN[1]);
    }
    gdl = tdDrawCache(gdl, 0, 1.0f, 0.0f);
    gdl = tdDrawCache(gdl, 1, cosf(u * 1.5533f), sinf(u * 1.5533f));
    for (i = 0; i < TP_HN && s_tpHBroken[i]; i++) ;
    if (i == TP_HN) return gdl;   /* all pins gone */
    {   /* pins: per-frame colour */
        Mtx *m = dynAllocateMatrix();
        f32 mf[4][4];
        if (m == NULL) return gdl;
        memset(mf, 0, sizeof(mf));
        mf[0][0] = mf[1][1] = mf[2][2] = 1.0f / 32.0f; mf[3][3] = 1.0f;
        matrix_4x4_f32_to_s32(mf, (s32 (*)[4]) m);
        gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
        s_tdG = gdl; s_tdB = NULL; s_tdN = 0; s_tdC = 1.0f; s_tdS = 0.0f;
        tdModel(1);
        tdFlush();
        gdl = s_tdG;
        gSPPopMatrix(gdl++, G_MTX_MODELVIEW);
    }
    return gdl;
}

static Gfx *tpBcDraw(Gfx *gdl, Vtx *buf, s32 a, s32 b)
{   /* independent triangles, 5 per vertex load: GE's TRI4 command only
     * addresses vertices 0-15 (v4aa: the older 30-vertex loads garbled the
     * triangles - the "crystal" facets of the v4w-v4z lamp) */
    s32 k;
    for (k = a; k + 15 <= b; k += 15)
    {
        gSPVertex(gdl++, osVirtualToPhysical(&buf[k]), 15, 0);
        gSP2Triangles(gdl++, 0, 1, 2, 0, 3, 4, 5, 0);
        gSP2Triangles(gdl++, 6, 7, 8, 0, 9, 10, 11, 0);
        gSP1Triangle(gdl++, 12, 13, 14, 0);
    }
    if (k < b)
    {
        s32 n = b - k, t;
        gSPVertex(gdl++, osVirtualToPhysical(&buf[k]), n, 0);
        for (t = 0; t + 3 <= n; t += 3) gSP1Triangle(gdl++, t, t + 1, t + 2, 0);
    }
    return gdl;
}

/* drawn from bgRenderRoomsAndProps after the room pass (world projection) */
Gfx *portTrainLampDraw(Gfx *gdl)
{
    s32 i, k, lit = s_tpAlarmOn, lastroom = -1;
    f32 inv = 1.5f / 128.0f;   /* v4aa: beacon built at 128/unit (finer vertex grid); dome ~1.4 room units */
    if (!s_tpLevel || !s_tpSetupOk || s_tpRomTrain || g_CurrentPlayer == NULL) return gdl;
    if (!s_tpLampGeoOk) tpLampGeo();
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_TEXTURE_GEN | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    for (i = 0; i < TP_LAMP_N; i++)
    {
        s32 room = kTpLamp[i][0];
        Mtx *m;
        f32 mf[4][4], th = lit ? (s_tpLampClock * 6.0f + i * 37.0f) * (3.14159265f / 180.0f) : i * 0.7f;   /* reflector angle */
        f32 c = cosf(th), sn = sinf(th);
        if (!getROOMID_isRendered(room)) continue;
        if (room != lastroom) { gdl = applyRoomMatrixToDisplayList(gdl, room); lastroom = room; }
        {   /* fixed housing, rotating reflector only, then the glass */
            s32 part;
            for (part = 0; part < 3; part++)
            {
                f32 pc = part == 1 ? c : 1.0f, ps = part == 1 ? sn : 0.0f;
                m = dynAllocateMatrix();
                if (m == NULL) break;
                memset(mf, 0, sizeof(mf));
                mf[0][0] = pc * inv; mf[0][2] = -ps * inv;
                mf[1][1] = inv;
                mf[2][0] = ps * inv; mf[2][2] = pc * inv;
                mf[3][0] = kTpLamp[i][1]; mf[3][1] = kTpLamp[i][2] - 0.55f; mf[3][2] = kTpLamp[i][3]; mf[3][3] = 1.0f;   /* v4aa: clear of the slanted ceiling panels */
                matrix_4x4_f32_to_s32(mf, (s32 (*)[4]) m);
                if (part == 2) { gDPPipeSync(gdl++); gDPSetRenderMode(gdl++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2); }
                gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
                if (part == 2) gdl = tpDomeDraw(gdl, lit, -th);   /* reflector +x maps to angle -th */
                else gdl = tpBcDraw(gdl, s_tpBeac[lit ? 1 : 0], part == 0 ? 0 : s_tpBcN1, part == 0 ? s_tpBcN1 : s_tpBcN2);
                gSPPopMatrix(gdl++, G_MTX_MODELVIEW);
                if (part == 2) { gDPPipeSync(gdl++); gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2); }
            }
        }
    }
    if (s_tpR54Live && getROOMID_isRendered(TP_ROOM_CAR))
    {   /* v4aa: the modelled cab door with its five hinges */
        gdl = applyRoomMatrixToDisplayList(gdl, TP_ROOM_CAR);
        gdl = tpCabDoorDraw(gdl);
    }
    gDPPipeSync(gdl++);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    return gdl;
}

/* capture the room vertices around every lamp (base colours kept for restore) */
static void tpLampGlowCapture(void)
{
    s32 i, j;
    s_tpLGN = 0;
    memset(s_tpLGRoom, 0, sizeof(s_tpLGRoom));
    for (i = 0; i < TP_LAMP_N; i++) s_tpLGBuf[kTpLamp[i][0]] = g_BgRoomInfo[kTpLamp[i][0]].vertices;
    {   /* v4y: the Trevelyan/Ourumov compartment gets a room-wide red wash -
         * the v4u-v4x glow only reached vertices within 30 units of a lamp,
         * and with the lamps on the aisle ceiling no wall vertex is that close,
         * so the room stayed unlit. Rooms: 51 (Trevelyan pad 71) plus wherever
         * Trevelyan (0x45) / Ourumov (0x47) actually stand, if in 49-52. */
        static const s32 ids[2] = { 0x45, 0x47 };
        memset(s_tpLGBoss, 0, sizeof(s_tpLGBoss));
        for (i = 49; i <= 52; i++) s_tpLGBoss[i] = 1;   /* v4z: the whole Trevelyan wagon (Rudi: "der raum bitte auch") */
        for (i = 0; i < 2; i++)
        {
            ChrRecord *c = tpChr(ids[i]);
            if (c != NULL && c->prop != NULL && c->prop->stan != NULL && c->prop->stan->room >= 49 && c->prop->stan->room <= 52)
                s_tpLGBoss[c->prop->stan->room] = 1;
        }
    }
    for (i = 0; i < TP_LAMP_N; i++)
    {
        s32 room = kTpLamp[i][0];
        f32 rad = s_tpLGBoss[room] ? 150.0f : 30.0f;
        s_room_info *ri = &g_BgRoomInfo[room];
        u8 *vb = (u8 *) ri->vertices;
        s32 nv;
        if (vb == NULL) continue;
        nv = (s32) (ri->usize_point_index_binary / 16);
        for (j = 0; j < nv && s_tpLGN < TP_LG_MAX; j++)
        {
            s16 *p = (s16 *) (vb + j * 16);
            f32 dx = p[0] - kTpLamp[i][1], dy = p[1] - (kTpLamp[i][2] - 3), dz = p[2] - kTpLamp[i][3];
            f32 d = sqrtf(dx * dx + dy * dy + dz * dz);
            TpLampGlow *g;
            s32 q;
            if (d > rad) continue;
            for (q = s_tpLGN - 1; q >= 0 && s_tpLG[q].room == room && s_tpLG[q].c != vb + j * 16 + 12; q--) ;
            if (q >= 0 && s_tpLG[q].room != room) q = -1;
            if (q >= 0)
            {   /* vertex already listed: keep the nearer lamp */
                f32 w2 = 1.0f - d / rad; w2 = s_tpLGBoss[room] ? 0.3f + 0.7f * w2 : w2 * (0.6f + 0.4f * w2);
                if (w2 > s_tpLG[q].w) { s_tpLG[q].w = w2; s_tpLG[q].lamp = (u8) i; s_tpLG[q].ang = atan2f(dz, dx); }
                continue;
            }
            g = &s_tpLG[s_tpLGN++];
            g->c = vb + j * 16 + 12; g->r = g->c[0]; g->g = g->c[1]; g->b = g->c[2];
            g->lamp = (u8) i; g->room = (u8) room; g->ang = atan2f(dz, dx);
            g->w = 1.0f - d / rad;
            g->w = s_tpLGBoss[room] ? 0.3f + 0.7f * g->w : g->w * (0.6f + 0.4f * g->w);   /* v4y: whole compartment reflects */
            s_tpLGRoom[room] = 1;
        }
    }
}
static void tpLampGlowApply(s32 on)
{
    s32 i;
    if (s_tpLGN < 0) { if (!on) return; tpLampGlowCapture(); }
    else
    {   /* v4x crash fix: the game streams room geometry in and out, so a room's
         * vertex buffer can be freed or reallocated while the lamps are on.
         * The v4u code kept writing colours through the captured pointers
         * into freed memory (crash at/after T-10 on Windows). Now every room
         * buffer is re-checked each pass: if one moved, the still-valid rooms
         * are restored and everything is recaptured from the live buffers. */
        s32 moved = 0;
        for (i = 0; i < TP_LAMP_N; i++)
            if (g_BgRoomInfo[kTpLamp[i][0]].vertices != s_tpLGBuf[kTpLamp[i][0]]) moved = 1;
        if (moved)
        {
            for (i = 0; i < s_tpLGN; i++)
            {
                TpLampGlow *g = &s_tpLG[i];
                if (g_BgRoomInfo[g->room].vertices == s_tpLGBuf[g->room]) { g->c[0] = g->r; g->c[1] = g->g; g->c[2] = g->b; }
            }
            if (!on) { s_tpLGN = -1; return; }
            tpLampGlowCapture();
        }
    }
    for (i = 0; i < s_tpLGN; i++)
    {
        TpLampGlow *g = &s_tpLG[i];
        if (g_BgRoomInfo[g->room].vertices != s_tpLGBuf[g->room]) continue;
        if (on)
        {
            f32 th = (s_tpLampClock * 6.0f + g->lamp * 37.0f) * (3.14159265f / 180.0f);
            f32 cs = cosf(g->ang + th), lobe = cs > 0 ? cs * cs * cs : 0;
            f32 k = g->w * (110.0f + 330.0f * lobe);
            g->c[0] = tpClampU8(g->r * (1.0f - 0.25f * g->w) + k);
            g->c[1] = tpClampU8(g->g * (1.0f - 0.55f * g->w) + 0.10f * k);
            g->c[2] = tpClampU8(g->b * (1.0f - 0.55f * g->w) + 0.08f * k);
        }
        else { g->c[0] = g->r; g->c[1] = g->g; g->c[2] = g->b; }
    }
    for (i = 1; i < 64; i++) if (s_tpLGRoom[i] && g_BgRoomInfo[i].vertices != NULL) portRoomCacheRoomFreed(i);
    if (!on) s_tpLGN = -1;
}

static void tpFinaleAlarmStop(void)
{
    if (s_tpAlarmSnd != NULL)
    {
        if (sndGetPlayingState(s_tpAlarmSnd)) sndDeactivate(s_tpAlarmSnd);
        s_tpAlarmSnd = NULL;
    }
    if (s_tpAlarmOn)
    {
        s_tpAlarmOn = 0;
        if (s_tpLevel) tpLampGlowApply(0);
        else s_tpLGN = -1;
        if (tpLogOn()) printf("trainv4u: warning lamps off\n");
    }
    g_portAlarmRed = 0.0f;   /* v4u: no interior-wide tint any more */
}

/* v4z: the Trevelyan wagon goes up - TP_BOOM_N explosions spread over
 * rooms 49-52 (pads in those rooms, cycling the rooms), every ~12 ticks,
 * with the game's own explosion (visual + sound). */
#define TP_BOOM_N 14
static s32 s_tpBoomDone, s_tpBoomK, s_tpBoomNP;
static f32 s_tpBoomT = -1;   /* v4ac: float 60 Hz ticks - at tickhz 240 the old (s32) 0.25 step was 0 and the sequence stalled */
static s16 s_tpBoomPad[TP_BOOM_N];
static f32 s_tpCdLast = -1.0f;   /* v4ab: countdown value of the previous tick */
static void tpBoomReset(void) { s_tpCdLast = -1.0f; s_tpBoomT = -1; s_tpBoomDone = 0; s_tpBoomK = s_tpBoomNP = 0; }
static void tpWagonBoomStart(void)
{
    s32 r, i, n = 0, rr;
    s16 per[4][16];
    s32 np[4] = { 0, 0, 0, 0 };
    for (i = 0; i < TP_PAD_FLEE; i++)
    {
        PadRecord *pp = &g_CurrentSetup.pads[i];
        if (pp->stan == NULL) continue;
        rr = pp->stan->room;
        if (rr >= 49 && rr <= 52 && np[rr - 49] < 16) per[rr - 49][np[rr - 49]++] = (s16) i;
    }
    for (i = 0; n < TP_BOOM_N && i < 64; i++)
    {   /* round robin 51, 49, 52, 50 so the whole wagon goes */
        static const s32 ord[4] = { 2, 0, 3, 1 };
        r = ord[i & 3];
        if (np[r] == 0) continue;
        s_tpBoomPad[n++] = per[r][(i >> 2) % np[r]];
    }
    s_tpBoomNP = n; s_tpBoomK = 0; s_tpBoomT = 0;
    if (tpLogOn()) printf("trainv4z: wagon explosions start (%d spots, rooms 49-52 pads %d/%d/%d/%d)\n", n, np[0], np[1], np[2], np[3]);
}
static s32 tpWagonBoomTick(void)
{   /* returns 1 once the last explosion has burnt out */
    f32 dt = (g_GlobalTimerDelta >= 0 && g_GlobalTimerDelta < 10) ? g_GlobalTimerDelta : 1.0f;
    s_tpBoomT += dt;
    while (s_tpBoomK < s_tpBoomNP && s_tpBoomT >= s_tpBoomK * 12)
    {
        PadRecord *pp = &g_CurrentSetup.pads[s_tpBoomPad[s_tpBoomK]];
        coord3d pos;
        u8 rooms[2];
        f32 j = (f32) ((s_tpBoomK * 37) % 11) - 5.0f;
        pos.f[0] = pp->pos.f[0] + j * 12.0f; pos.f[1] = pp->pos.f[1] + 40.0f + (s_tpBoomK % 3) * 30.0f; pos.f[2] = pp->pos.f[2] - j * 8.0f;
        rooms[0] = (u8) pp->stan->room; rooms[1] = 0xFF;
        explosionCreate(NULL, &pos, pp->stan, EXPLOSION_DEF_STANDARD, 0, get_cur_playernum(), rooms, 0);
        s_tpBoomK++;
    }
    return s_tpBoomK >= s_tpBoomNP && s_tpBoomT >= s_tpBoomNP * 12 + 150;   /* + ~2.5 s burn-out */
}

static void tpFinaleAlarmTick(void)
{
    s32 want;
    f32 cd;
    s_tpLampClock += (g_GlobalTimerDelta >= 0 && g_GlobalTimerDelta < 10) ? g_GlobalTimerDelta : 1.0f;
    if (s_tpLampClock >= 3600.0f) s_tpLampClock -= 3600.0f;   /* keep float precision: 60 s = whole reflector turns */
    if (!s_tpSetupOk || s_tpRomTrain)
    {
        tpFinaleAlarmStop();
        return;
    }
    cd = countdownTimerIsRunning() ? countdownTimerGetValue() : -1.0f;
    /* v4z: on at T-10 (lamps, red wash, ALARM1) and up through the countdown
     * and the explosion sequence; off once the last wagon explosion is over.
     * T-0 in the ROM: the train AI fires AI_TriggerExplosionsAroundBond
     * (SurroundWithExplosions -> g_SurroundBondWithExplosionsFlag), which only
     * blows up around Bond. That same moment (or the timer reaching 0) now
     * also starts tpWagonBoomTick: staggered explosions through rooms 49-52. */
    if (s_tpBoomDone) { tpFinaleAlarmStop(); return; }
    /* v4ab: a countdown the script STOPS (cd -1) is not T-0 - only a running
     * timer at 0, or one that stopped within the last ~0.5 s before 0 */
    if (s_tpAlarmOn && s_tpBoomT < 0 && (g_SurroundBondWithExplosionsFlag || (cd >= 0.0f ? cd <= 0.0f : (s_tpCdLast >= 0.0f && s_tpCdLast <= 30.0f)))) tpWagonBoomStart();
    else if (s_tpAlarmOn && s_tpBoomT < 0 && cd < 0.0f) { s_tpCdLast = cd; tpFinaleAlarmStop(); return; }   /* timer stopped by the script: alarm off */
    s_tpCdLast = cd;
    if (s_tpBoomT >= 0 && tpWagonBoomTick())
    {
        s_tpBoomDone = 1;
        if (tpLogOn()) printf("trainv4z: wagon explosions over - alarm and lamps off\n");
        tpFinaleAlarmStop();
        return;
    }
    want = s_tpAlarmOn || (cd > 0.0f && cd <= 10.0f * 60.0f);
    if (!want)
    {
        tpFinaleAlarmStop();
        return;
    }
    g_portAlarmRed = 0.0f;
    if (!s_tpAlarmOn)
    {
        s_tpAlarmOn = 1;
        if (tpLogOn())
            printf("trainv4u: warning lamps on (%d lamps, countdown %.2f s, ALARM1)\n", TP_LAMP_N, cd / 60.0f);
    }
    if (s_tpAlarmSnd == NULL || !sndGetPlayingState(s_tpAlarmSnd))
    {   /* (re)start only once the previous ALARM1 has ended - no per-frame spam */
        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, ALARM1_SFX, &s_tpAlarmSnd);
        if (tpLogOn()) { static s32 n; if ((n++ % 8) == 0) printf("trainv4y: ALARM1 (re)start #%d (countdown %.2f s)\n", n, cd / 60.0f); }
    }
    {   /* glow refresh every 2nd 60 Hz tick of game time, as before at 60 Hz */
        s32 ph = (s32) (s_tpLampClock * 0.5f);
        if (ph != s_tpLampGlowPh) { s_tpLampGlowPh = ph; tpLampGlowApply(1); }
    }
}

/* ======================================== v4u: gunfire noise alerts (007) ==
 * Unsilenced firearm shots raise a noise score. Stage 1 (score >= 4, decays
 * 1/s): every soldier in Bond's CURRENT wagon is alerted to his position.
 * Stage 2, armed only after stage 1 (score >= 15, decays 1 per 4 s): every
 * remaining soldier on the whole train comes. Silenced guns, knives, throws
 * and gadgets do not count. Story characters are never pushed. */
static s32 s_tpNzLast = -1, s_tpNzWagonDone[8], s_tpNzTrainDone, s_tpNzMax;
static f32 s_tpNzW, s_tpNzT;
static s32 tpWagonOfRoom(s32 r)
{
    if (r >= 1 && r <= 6) return 0;
    if (r >= 7 && r <= 12) return 1;
    if (r >= 13 && r <= 27) return 2;
    if (r >= 28 && r <= 42) return 3;
    if (r >= 43 && r <= 48) return 4;
    if (r >= 49 && r <= 52) return 5;
    if (r == 53 || r == 54) return 6;
    return 7;
}
static s32 tpLoudGun(s32 w)
{
    if (w < ITEM_WPPK || w > ITEM_ROCKETLAUNCH) return 0;
    if (w == ITEM_WPPKSIL || w == ITEM_MP5KSIL || w == ITEM_LASER || w == ITEM_WATCHLASER) return 0;
    return 1;
}
static void tpNoiseReset(void)
{
    s_tpNzLast = -1; s_tpNzW = s_tpNzT = 0; s_tpNzTrainDone = 0; s_tpNzMax = 0;
    memset(s_tpNzWagonDone, 0, sizeof(s_tpNzWagonDone));
}
static s32 tpNoisePush(s32 wagon)
{
    s32 i, n = 0;
    for (i = 0; i < g_NumChrSlots; i++)
    {
        ChrRecord *c = &g_ChrSlots[i];
        if (c->model == NULL || c->prop == NULL || chrIsDead(c)) continue;
        if (c->bodynum != 17) continue;   /* soldiers only: never Natalya/Trevelyan/Xenia/Ourumov */
        if (wagon >= 0)
        {
            s32 r = c->prop->stan ? (s32) c->prop->stan->room : -1;
            if (tpWagonOfRoom(r) != wagon) continue;
        }
        chrlvAlertGuardToPlayerPosition(c);
        n++;
    }
    return n;
}
static void tpNoiseTick(void)
{
    s32 shots = get_curplayer_shot_register(SHOT_REGISTER_TOTAL), d, w, room, wagon;
    if (s_tpNzLast < 0 || shots < s_tpNzLast) { s_tpNzLast = shots; return; }
    d = shots - s_tpNzLast; s_tpNzLast = shots;
    {   /* v4ac: decay per 60 Hz tick of game time (was per tick: 4x faster at tickhz 240) */
        f32 nd = (g_GlobalTimerDelta >= 0 && g_GlobalTimerDelta < 10) ? g_GlobalTimerDelta : 1.0f;
        s_tpNzW -= nd / 60.0f; if (s_tpNzW < 0) s_tpNzW = 0;
        s_tpNzT -= nd / 240.0f; if (s_tpNzT < 0) s_tpNzT = 0;
    }
    w = getCurrentPlayerWeaponId(GUNRIGHT);
    if (d <= 0 || !tpLoudGun(w)) return;
    s_tpNzW += d;
    if (s_tpNzWagonDone[0] | s_tpNzWagonDone[1] | s_tpNzWagonDone[2] | s_tpNzWagonDone[3] |
        s_tpNzWagonDone[4] | s_tpNzWagonDone[5] | s_tpNzWagonDone[6] | s_tpNzWagonDone[7]) s_tpNzT += d;
    room = g_CurrentPlayer->prop->stan ? (s32) g_CurrentPlayer->prop->stan->room : -1;
    wagon = tpWagonOfRoom(room);
    if (s_tpNzW >= 4.0f && !s_tpNzWagonDone[wagon])
    {
        s32 n = tpNoisePush(wagon);
        s_tpNzWagonDone[wagon] = 1;
        if (s_tpNzMax < 1) s_tpNzMax = 1;
        if (tpLogOn()) printf("trainv4u: noise alert WAGON %d (room %d): %d soldiers\n", wagon, room, n);
    }
    if (s_tpNzT >= 15.0f && !s_tpNzTrainDone)
    {
        s32 n = tpNoisePush(-1);
        s_tpNzTrainDone = 1;
        s_tpNzMax = 2;
        if (tpLogOn()) printf("trainv4u: noise alert TRAIN: %d soldiers\n", n);
    }
}

/* ------------------------------------------------------------- fog -- */
/* Train's far clip is 1500 (cars are short). The cargo hold is ~2760 long,
 * so its far end fell behind the far plane (black). While Bond is in room
 * 52 or 54 the far distance is raised to 3300; every env load (incl. sky
 * switches) passes through portTrainFogFilter, so nothing else changes. */
static EnvironmentRecord s_tpFogCopy;
static s32 s_tpIntroFrame;
/* v4p8 (Rudi: "renderdistanz/sichtweite im intro wesentlich erhoehen"): while
 * the intro runs (s_tpIntroSeen) the far clip = fog band = room cull radius is
 * TP_INTRO_FAR; back to 2000 the tick the intro ends. GE_TRAINV4P8_FAR=N test. */
#define TP_INTRO_FAR 9000.0f
static f32 tpIntroFar(void)
{
    static f32 f = -1.0f;
    if (f < 0.0f) { const char *e = getenv("GE_TRAINV4P8_FAR"); f = e ? (f32) atof(e) : TP_INTRO_FAR; if (f < 2000.0f) f = 2000.0f; }
    return f;
}
EnvironmentRecord *portTrainFogFilter(EnvironmentRecord *e)
{
    f32 far;
    if (e != &s_tpFogCopy) s_tpFogLast = e;
    if (!s_tpLevel || !s_tpFarWant || e == NULL) return e;
    /* v2: room 52 keeps 3300; the heli car (54) gets 6000 (the fog band moves
     * out with it: clearer hangar instead of the dark haze). Note: moving the fog
     * start register (996) any closer to 1000 fogs the whole room black. */
    /* v4f: one view distance for the whole level - 2000 (ROM 1500), the fog
     * band scales with it, so every room has the same haze */
    far = s_tpFarWant == 2 ? tpIntroFar() : 2000.0f;
    s_tpFogCopy = *e;
    if (s_tpFogCopy.Visibility.FarFog < far) s_tpFogCopy.Visibility.FarFog = far;
    return &s_tpFogCopy;
}
extern void fogLoadCurrentEnvironment(EnvironmentRecord *arg0);
static void tpFogTick(void)
{
    PropRecord *bp = g_CurrentPlayer->prop;
    s32 r = bp->stan ? bp->stan->room : -1;
    static s32 v2fog = -1;
    s32 want;
    if (v2fog < 0) { const char *e = getenv("GE_TRAINV2FOG"); v2fog = !(e && e[0] == '0'); }
    want = v2fog ? 1 : 0;   /* v4f: 2000 everywhere (GE_TRAINV2FOG=0 = ROM 1500) */
    if (r < 0 || r == 255) return;
    {   /* test only (v4c stills): GE_TRAINV4C_FOGORIG=1 keeps the ROM far clip everywhere */
        static s32 fo = -1;
        if (fo < 0) { const char *e = getenv("GE_TRAINV4C_FOGORIG"); fo = e && e[0] == '1'; }
        if (fo) want = 0;
    }
    if (s_tpIntroSeen) want = 2;   /* v4p8: intro view distance (all difficulties) */
    if (want != s_tpFarWant && s_tpFogLast != NULL)
    {
        s_tpFarWant = want;
        fogLoadCurrentEnvironment(s_tpFogLast);
        if (tpLogOn()) printf("trainv1: far clip %s (room %d, far %.0f)\n", want == 2 ? "intro" : want ? "2000" : "orig", r, (double) s_tpFogLast->Visibility.FarFog);
    }
}

/* -------------------------------------------- v4f: cheat Regeneration -- */
/* lv.c, every game tick (any level, solo only - the cheat is SPGAME):
 * after ~3 s without losing health, health refills at ~4 %/s up to full.
 * Armour is never touched. */
void portCheatRegenTick(void)
{
    extern s32 g_ClockTimer;
    static f32 last = -1.0f;
    static f32 calm;   /* v4ac: game time in 60 Hz ticks (g_ClockTimer is 0 on most ticks at tickhz 240) */
    f32 h, dt = (g_GlobalTimerDelta >= 0 && g_GlobalTimerDelta < 10) ? g_GlobalTimerDelta : 1.0f;

    if (g_CurrentPlayer == NULL || !cheatIsActive(CHEAT_PORT_REGEN)) { last = -1.0f; calm = 0; return; }
    h = g_CurrentPlayer->bondhealth;
    if (h <= 0.0f) { last = h; calm = 0; return; }       /* dead stays dead */
    if (last >= 0.0f && h < last - 0.0001f) calm = 0;     /* just hit */
    else calm += dt;
    if (calm > 180 && h < 1.0f)
    {
        h += 0.00066f * dt;
        if (h > 1.0f) h = 1.0f;
        g_CurrentPlayer->bondhealth = h;
    }
    last = h;
}

/* ------------------------------------------- v4f: sparks on train metal -- */
/* chrprop.c, a player shot that hit the background with sparks on: on the
 * Train level a hit on metal (ROM material metal / metal object, the train
 * body textures, the room-54 steel materials) gets the GoldenEye metal look
 * from the game's own effects - a bright flare and a few spark flecks
 * (bullet_spark_create types 4 / 3) and a metal bullet hole (impact type 7)
 * even where the ROM texture is tagged default. GE_TRAINV4F_SPARKS=0 = off. */
s32 portTrainBgHit(struct coord3d *pos, struct coord3d *normal, s32 texnum, s32 material, s32 room, s32 hadMetalHole)
{
    extern struct s_bullet_spark *bullet_spark_create(struct coord3d *arg0, s32 arg1, f32 arg2, s16 arg3);
    extern void explosionCreateBulletImpact(struct coord3d *pos, struct coord3d *arg1, s16 impact_type, s16 room, PropRecord *prop, s8 model_render_pos_index, s8 room_clear_flag);
    extern u32 randomGetNext(void);
    static s32 on = -1;
    s32 metal = material == 3 || material == 10, k;
    struct coord3d p;

    if (on < 0) { const char *e = getenv("GE_TRAINV4F_SPARKS"); on = !(e && e[0] == '0'); }
    if (pos == NULL || normal == NULL || room < 0 || room == 255) return 0;
    if (cheatIsActive(CHEAT_PORT_SPARK_SHOW)) metal = 1;   /* cheat: every wall, every level */
    else if (!on || !s_tpTrainLvl) return 0;
    if (texnum >= TP_VTEX_FIRST && texnum < TP_VTEX_FIRST + TP_VTEX_COUNT) metal = 1;
    for (k = 0; !metal && k < TP_NBODY; k++)
        if (kTpBodyTex[k] == texnum) metal = 1;
    if (texnum == 1082) metal = 1;   /* the rails */
    if (!metal) return 0;
    if (!hadMetalHole) explosionCreateBulletImpact(pos, normal, 7, (s16) room, NULL, -1, 0);
    p.x = pos->x + normal->x * 6.0f; p.y = pos->y + normal->y * 6.0f; p.z = pos->z + normal->z * 6.0f;
    bullet_spark_create(&p, 4, 22.0f, (s16) room);   /* flare flash */
    for (k = 0; k < 2; k++)
    {
        f32 rx = (f32) (randomGetNext() % 1000) * 0.012f - 6.0f, ry = (f32) (randomGetNext() % 1000) * 0.012f - 4.0f;
        struct coord3d q;
        q.x = p.x + normal->x * (6.0f + 8.0f * k) + rx; q.y = p.y + normal->y * (6.0f + 8.0f * k) + ry; q.z = p.z + normal->z * (6.0f + 8.0f * k) - rx;
        bullet_spark_create(&q, 3, 9.0f + 4.0f * k, (s16) room);   /* spark flecks */
    }
    return 1;
}

/* ---------------------------------------------------- v4f: intro camera -- */
/* The Train intro (CAMERAMODE_INTRO, bondview2.c) shows the train from
 * outside on the open cutting in front of the tunnel (v4p4: one fixed camera
 * from the front, the train drives past it). The train itself is ROM
 * geometry that never moves, so the motion is the scenery's: every ROM vertex
 * of rooms 53-57 drawn only by rail / ballast / rock / shed triangles
 * (port_trainpatch_intro.h, gen_intro.py - none is shared with a train
 * triangle) slides along +x while the intro runs. Restored the frame the
 * intro ends or is skipped. Player start, timer, objectives and the skip are
 * untouched (all difficulties).
 * GE_TRAINV4F_INTRO=0 = ROM intro camera. */
#include "port_trainpatch_intro.h"
extern s32 g_PortAllRooms;   /* bg.c: every portal visible (the cams sit outside the pad's room) */
static f32 s_tpIntroO;            /* scenery offset (raw x) applied right now */
static s32 s_tpIntroApplied;      /* offset is in the vertex buffers */
static const void *s_tpIntroBuf[TP_INTRO_NROOMS];
static f32 s_tpIntroU;            /* intro progress 0..1 (wheel roll) */
/* v4p4: the Train outro camera's view (setup cutscene 435: low, in front of
 * the loco on the +z side, looking back along the train, +x), in landscape
 * coordinates 200 further toward the tunnel so the whole train can pass it */
static f32 s_tpCam[6] = { -3500.0f, 26.0f, 52.0f, -3405.0f, 29.0f, 20.0f };
#define TP_CAM_X s_tpCam[0]
#define TP_CAM_Y s_tpCam[1]
#define TP_CAM_Z s_tpCam[2]
#define TP_CAM_TX s_tpCam[3]
#define TP_CAM_TY s_tpCam[4]
#define TP_CAM_TZ s_tpCam[5]

/* v4p13: intro-only landscape. Rooms 56/57 (tunnel) collapse. Room 55 -x
 * tunnel-mouth slab drops. Man-made (star/shed/bridge, hide=1) buried.
 * Tex760 canyon walls/mountains (hide=2) flatten to the track-bed floor so
 * the ground continues cleanly into the haze with the ROM rock texture - no
 * black voids. Rails 1082 + sleepers 1080 kept at ROM (v4p11) placement.
 * Remaining keep-verts still get the v4p11 world-space *11/8 about the track
 * bed (widens the floor strip). land=0 = ROM y/z. */
/* ROM bg_tra room origins (world = room_pos + local). */
static void tpRoomPosYz(s32 room, s16 *py, s16 *pz)
{
    switch (room) {
    case 53: *py = 214; *pz = -11; break;
    case 54: *py = 197; *pz = -21; break;
    case 55: *py = 197; *pz =  -5; break;
    case 56: *py = 192; *pz =  -7; break;
    case 57: *py = 197; *pz =   2; break;
    default: *py = 0;   *pz =   0; break;
    }
}
/* Local track-bed floor y per exterior room (ROM tex760 / sleeper height). */
static s16 tpFloorY(s32 room)
{
    switch (room) {
    case 53: return -224;
    case 54: return -207;
    case 55: return -207;
    case 56: return -202;
    case 57: return -207;
    default: return -224;
    }
}
/* World-space track bed / rail midline used as the common scale origin. */
#define TP_LAND_OY (-3)
#define TP_LAND_OZ (-30)
static void tpIntroLandYz(s32 room, s16 rx, s16 ry, s16 rz, s16 *oy, s16 *oz, s32 land, s32 hide)
{
    s16 py, pz;
    s32 wy, wz;
    if (!land) { *oy = ry; *oz = rz; return; }
    if (hide == 1)
    {   /* star fittings / shed-bridge: bury */
        *oy = -2000; *oz = 0; return;
    }
    if (room >= 56)
    {   /* whole tunnel rooms out of view */
        *oy = -224; *oz = 0; return;
    }
    /* Room 55 -x slab is the tunnel mouth (world x ~-3851, behind the front
     * cam). Drop only the far mouth (rx < -180). */
    if (room == 55 && rx < -180)
    {
        *oy = -2000; *oz = 0; return;
    }
    tpRoomPosYz(room, &py, &pz);
    /* v4p13: tex760 mountains/walls -> flat ground. Drop to floor y and widen
     * |z| about the track midline so the ROM rock texture fills the sides
     * out to the haze (no black voids where the canyon walls stood). */
    if (hide == 2)
    {
        s16 mid = (s16) (TP_LAND_OZ - (s32) pz);
        s32 dz = (s32) rz - (s32) mid;
        ry = tpFloorY(room);
        rz = (s16) (mid + (dz * 5) / 2);
    }
    /* World-space *11/8 about the shared track origin - widens the floor and
     * keeps room 53/54/55 borders aligned (no seams). */
    wy = (s32) py + (s32) ry;
    wz = (s32) pz + (s32) rz;
    *oy = (s16) (TP_LAND_OY + ((wy - TP_LAND_OY) * 11) / 8 - (s32) py);
    *oz = (s16) (TP_LAND_OZ + ((wz - TP_LAND_OZ) * 11) / 8 - (s32) pz);
}

static void tpIntroApply(s32 off, s32 land)
{
    s32 r, k;
    {   /* GE_TRAINV4P10_LAND=0: A/B without the tunnel/mountain reshape */
        static s32 offL = -1;
        if (offL < 0) {
            const char *e = getenv("GE_TRAINV4P11_LAND");
            if (e == NULL) e = getenv("GE_TRAINV4P10_LAND");
            offL = e != NULL && e[0] == '0';
        }
        if (offL) land = 0;
    }
    for (r = 0; r < TP_INTRO_NROOMS; r++)
    {
        const TpIntroRoom *ir = &kTpIntroRooms[r];
        s_room_info *ri = &g_BgRoomInfo[ir->room];
        u8 *base = (u8 *) ri->vertices;
        s32 any = 0;
        if (base == NULL || !ri->model_bin_loaded) { s_tpIntroBuf[r] = NULL; continue; }
        for (k = 0; k < ir->n; k++)
        {
            s16 *h = (s16 *) (base + ir->v[k][0] * 16);
            const s16 rx = ir->v[k][1], ry = ir->v[k][2], rz = ir->v[k][3];
            s16 nx = (s16) (rx + off), ny, nz, ly, lz;
            {
                s32 hd = (ir->hide != NULL) ? (s32) ir->hide[k] : 0;
                tpIntroLandYz(ir->room, rx, ry, rz, &ny, &nz, land, hd);
                /* intro-shaped yz (so restore can find verts we reshaped) */
                tpIntroLandYz(ir->room, rx, ry, rz, &ly, &lz, 1, hd);
            }
            /* ROM, already at target, or currently holding the intro shape */
            if (!((h[1] == ry && h[2] == rz) ||
                  (h[1] == ny && h[2] == nz) ||
                  (h[1] == ly && h[2] == lz))) continue;
            if (h[0] == nx && h[1] == ny && h[2] == nz) continue;
            h[0] = nx; h[1] = ny; h[2] = nz; any = 1;
        }
        s_tpIntroBuf[r] = base;
        if (any) portRoomCacheRoomFreed(ir->room);
    }
}

/* v4p4: the ROM shades the second car of room 53 down to black (it stands in
 * the black end sleeve and is never seen lit in the game). For the intro its
 * vertices get the colours of the lit first car (port_trainpatch_relight.h,
 * gen_relight.py: nearest lit vertex of the same texture by height/side);
 * on = 0 puts the ROM colours back. Only vertices still holding the ROM (or
 * the relit) colour are touched. */
#include "port_trainpatch_relight.h"
static void tpRelightApply(s32 on)
{
    s_room_info *ri = &g_BgRoomInfo[TP_RELIGHT_ROOM];
    u8 *base = (u8 *) ri->vertices;
    s32 k, any = 0;
    if (base == NULL || !ri->model_bin_loaded) return;
    for (k = 0; k < TP_RELIGHT_N; k++)
    {
        u8 *b = base + kTpRelight[k][0] * 16;
        const u16 rg = (u16) (b[12] << 8 | b[13]), ba = (u16) (b[14] << 8 | b[15]);
        const u16 nrg = on ? kTpRelight[k][3] : kTpRelight[k][1], nba = on ? kTpRelight[k][4] : kTpRelight[k][2];
        if (!((rg == kTpRelight[k][1] && ba == kTpRelight[k][2]) || (rg == kTpRelight[k][3] && ba == kTpRelight[k][4]))) continue;
        if (rg == nrg && ba == nba) continue;
        b[12] = (u8) (nrg >> 8); b[13] = (u8) (nrg & 0xff);
        b[14] = (u8) (nba >> 8); b[15] = (u8) (nba & 0xff);
        any = 1;
    }
    if (any) portRoomCacheRoomFreed(TP_RELIGHT_ROOM);
}

static void tpIntroTick(void)
{   /* game tick: the camera hook did not run this frame -> put the scenery back */
    s_tpIntroFrame++;
    if (s_tpIntroSeen && s_tpIntroFrame - s_tpIntroSeen > 2)
    {
        if (s_tpIntroApplied) { tpIntroApply(0, 0); s_tpIntroApplied = 0; }
        tpRelightApply(0);
        tpWhlApply(0, 0.0f);
        tpCarApply(0);
        tpRailApply(0, 0);
        s_tpIntroSeen = 0;
        g_PortAllRooms = 0;
        printf("trainv4f: intro done, scenery restored\n");
    }
}

/* v4p5: during the intro the guards and the crates/doors/props of the cars and
 * the trackside (rooms up to 53) are not drawn; the heli (room 54) stays.  Draw only - no
 * game state is touched, so they are all back after the intro or a skip. */
s32 portTrainIntroHideProp(const PropRecord *prop)
{
    if (!s_tpIntroSeen || !s_tpTrainLvl || prop == NULL) return 0;
    if (prop->type == PROP_TYPE_CHR) return 1;
    if (prop->type == PROP_TYPE_OBJ || prop->type == PROP_TYPE_WEAPON || prop->type == PROP_TYPE_DOOR)
        return prop->obj != (ObjectRecord *) s_tpHeli && (prop->rooms[0] == 0xff || prop->rooms[0] < 54);
    return 0;
}

static void tpIntroLook(coord3d *pos, coord3d *pos2, f32 s, f32 o, f32 x, f32 y, f32 z, f32 tx, f32 ty, f32 tz)
{   /* (x,y,z) / (tx,ty,tz) are landscape coordinates: the camera rides with the
     * shifted scenery (+o), so on screen the landscape is static and only the
     * train moves */
    pos->f[0] = (x + o) * s; pos->f[1] = y * s; pos->f[2] = z * s;
    pos2->f[0] = (tx + o) * s; pos2->f[1] = ty * s; pos2->f[2] = tz * s;
}

/* bondview2.c: CAMERAMODE_INTRO / FADESWIRL, after the ROM pos/look were
 * set. t = camera_transition_timer, T = its end (300 or 480). 1 = replaced.
 * v4p2: tracks and landscape stand still, only the train drives (as in
 * reality): the scenery vertices are shifted by o and the camera is moved by
 * the same o, so relative to the landscape (= on screen) the camera is fixed
 * and the train (which with its props, guards and the heli is untouched ROM)
 * drives by -o.
 * v4p4: one fixed camera from the front (the outro's view, see s_tpCam),
 * looking +x at the oncoming train. o runs linearly from TP_INTRO_O0 to
 * TP_INTRO_O1: at the start the loco nose (x -3295) is 550 raw in front of
 * the camera, at the end the rear of the last car with an exterior (x -1608,
 * room 53 - the ROM has no outside for the cars behind it) is 100 raw behind
 * it, so the whole rendered train (loco, heli car, both cars) passes in the
 * intro - 2337 raw in 480 ticks, 4.9 raw per tick (v4p3: 1.9). The camera
 * stands 350 raw in front of the tunnel mouth (landscape x -3851) and looks
 * away from it; ahead the landscape runs out in the dark (x > -1600). Parts of
 * the train that have passed the camera stand in the shifted tunnel rooms,
 * always behind the camera. */
#define TP_WHL_DIR (-1.0f)   /* train runs -x: CCW seen from +z */
static f32 s_tpIntroO0 = -345.0f, s_tpIntroO1 = 3815.0f;   /* v4p5: 1992 + the cars D..A (1823 raw) */   /* scenery offset at t=0 / t=T (raw x) */
#define TP_INTRO_O0 s_tpIntroO0
#define TP_INTRO_O1 s_tpIntroO1
/* wheel roll: the true rate (distance / radius 3.25) is ~1.5 rad per tick at
 * this speed (86 deg) - with the disc's three holes (120 deg period) it would strobe
 * backwards, so the shown rate is capped at 40 deg per tick: reads as fast
 * forward rolling (the film-camera convention) */
#define TP_WHL_MAXRATE 0.70f
static s32 tpIntroOn(void)
{
    static s32 on = -1;
    if (on < 0) { const char *e = getenv("GE_TRAINV4F_INTRO"); on = !(e && e[0] == '0'); }
    return on;
}

/* v4p3: bondview2.c, CAMERAMODE_INTRO captions (bottom HUD line, Zurich Bold,
 * the ROM level-intro captions). Train: the title at t=120, the ROM caption
 * ("Umgebauter Raketenzug ...") at t=300 and the intro runs to 480, as every
 * ROM intro with two captions. Other levels: untouched. */
static char s_tpIntroTitle[] = "\n";
static char s_tpIntroDesig[] = "Heavy Armoured Missile Train, heading east\n";
void portTrainIntroCaps(char **cap1, char **cap2)
{
    if (!tpIntroOn() || !s_tpTrainLvl || cap1 == NULL || cap2 == NULL) return;
    if (*cap2 != NULL) return;   /* the ROM has two captions already: leave it */
    /* v4z: the designation only once (Rudi): slot 1 stays empty (timing of
     * the two-caption intro unchanged), slot 2 shows the designation */
    *cap2 = s_tpIntroDesig;
    *cap1 = s_tpIntroTitle;
}

s32 portTrainIntroCam(f32 t, f32 T, coord3d *pos, coord3d *pos2)
{
    f32 s, u, o;

    if (!tpIntroOn() || !s_tpTrainLvl || g_CurrentPlayer == NULL) return 0;
    s = get_room_data_float2();
    if (s <= 0.0f || T <= 0.0f) return 0;
    if (!s_tpIntroSeen)
    {   /* test knobs: GE_TRAINV4P4_CAM=x,y,z,tx,ty,tz (raw landscape coords),
         * GE_TRAINV4P4_O=o0,o1 (scenery offset at the start / end) */
        const char *e = getenv("GE_TRAINV4P4_CAM");
        f32 c[6];
        if (e && sscanf(e, "%f,%f,%f,%f,%f,%f", &c[0], &c[1], &c[2], &c[3], &c[4], &c[5]) == 6) memcpy(s_tpCam, c, sizeof(c));
        e = getenv("GE_TRAINV4P4_O");
        if (e && sscanf(e, "%f,%f", &c[0], &c[1]) == 2) { s_tpIntroO0 = c[0]; s_tpIntroO1 = c[1]; }
        printf("trainv4p4: intro camera on (T=%.0f, one fixed front cam, static landscape, train drives %.0f..%.0f)\n",
               (double) T, (double) TP_INTRO_O0, (double) TP_INTRO_O1);
    }
    s_tpIntroSeen = s_tpIntroFrame ? s_tpIntroFrame : 1;
    g_PortAllRooms = 1;
    /* v4p9: o follows the (at tickhz 120/240 fractional) timer every tick at
     * the v4p6/v4p7 speed (a whole number of raw units per 60 Hz field), so
     * the train moves on every rendered frame instead of once per field. No
     * waiting for the renderer: the frames in flight read their own snapshot
     * of the intro rooms' vertices (portTrainVtxSeg). */
    if (t < 0.0f) t = 0.0f;
    if (t > T) t = T;
    u = t / T;
    {
        s32 step = tpWhlRnd((TP_INTRO_O1 - TP_INTRO_O0) / T);
        if (step < 1) step = 1;
        o = (f32) tpWhlRnd(TP_INTRO_O0 + (f32) step * t);
    }
    s_tpIntroU = u;
    tpIntroLook(pos, pos2, s, o, TP_CAM_X, TP_CAM_Y, TP_CAM_Z, TP_CAM_TX, TP_CAM_TY, TP_CAM_TZ);
    {
        s32 oi = (s32) o;
        if (!s_tpIntroApplied || oi != (s32) s_tpIntroO) tpIntroApply(oi, 1);
        s_tpIntroO = (f32) oi;
        s_tpIntroApplied = 1;
    }
    tpRelightApply(1);
    {   /* the wheels roll with the distance driven (radius 3.25 raw: the ROM decal), rate capped */
        f32 rate = (TP_INTRO_O1 - TP_INTRO_O0) / T / 3.25f;
        if (rate > TP_WHL_MAXRATE) rate = TP_WHL_MAXRATE;
        if (rate < -TP_WHL_MAXRATE) rate = -TP_WHL_MAXRATE;
        tpWhlApply(1, TP_WHL_DIR * rate * u * T);
    }
    tpCarApply(1);
    tpRailApply(1, (s32) s_tpIntroO);
    if (s_tpR54Live) tpFlapTick();   /* v4p5: the heli-car hatch closed (s_hState 0) during the intro */
    return 1;
}

/* ---------------------------------------------- v4f: live texture switch -- */
/* Options / watch "Train Textures" changed mid-level: the Train-directory
 * pictures are swapped in the texture pool (port_textures.c), and the rooms
 * carrying the v2/v4 material lists (53 cars, 54 heli car, 55 loco) are
 * dropped so they rebuild with the matching G_SETTEX ids on their next draw -
 * no level reload. Rooms are only freed once the render thread is idle.
 * Test: GE_TRAINV4F_TEXFLIP=f1,f2,... toggles at those frames. */
static void tpTexLiveTick(s32 frame)
{
    extern s32 portHqMode(void), portHqModeEnvFixed(void);
    extern s32 portTexTrainLive(s32 hq);
    extern void portRenderWaitIdle(void);
    extern void delete_room_data(s32 roomID);
    static s32 envfix = -1, flip[8], nflip = -1, flipped;
    s32 want, k;

    if (!s_tpTrainLvl) return;
    if (envfix < 0)
    {
        envfix = portHqModeEnvFixed();
    }
    if (nflip < 0)
    {
        const char *e = getenv("GE_TRAINV4F_TEXFLIP");
        nflip = 0;
        while (e != NULL && *e && nflip < 8)
        {
            flip[nflip++] = atoi(e);
            e = strchr(e, ',');
            if (e) e++;
        }
    }
    want = (envfix || flipped) ? s_tpHq : portHqMode();
    for (k = 0; k < nflip; k++)
        if (frame == flip[k]) { want = !s_tpHq; flipped = 1; }
    if (want == s_tpHq) return;
    s_tpHq = want;
    portTexTrainLive(want);
    portRenderWaitIdle();
    for (k = TP_ROOM_EXT; k <= TP_ROOM_LOCO; k++)
    {
        if (g_BgRoomInfo[k].model_bin_loaded) delete_room_data(k);
        /* the texture-processed lists change size with the texture set: drop the
         * cached size so the reload sizes itself from the longest free block */
        g_BgRoomInfo[k].cur_room_totalsize = 0;
    }
    printf("trainv4f: textures %s live (f=%d)\n", want ? "HQ" : "original", frame);
}


/* ------------------------------------------------ v4f: boss music -- */
/* v4f-v4ac switched the xtrack to the extended loop when Bond reached
 * Trevelyan (stage bit 0x200). v4ad replaces that with "007: always". */
extern s32 g_portTrainXExt, g_portTrainXExtBar, g_musicXTrack2CurrentTrackNum;
static s32 s_tmLogged;
extern s32 music_slot_active_0[4], music_slot_seconds_0[4];
extern MISSION_STATE_ID get_mission_state(void);
static void tpMusicReset(void) { g_portTrainXExt = 0; g_portTrainXExtBar = 0; s_tmLogged = 0; }
/* v4af (Rudi: "erst dann starten wenn man den waggon betritt ... genau so wie
 * im original"): 007 starts Train X Extended exactly where the ROM starts
 * Train X - Trevelyan's AI list (0x413) "Do come in", when Bond enters the room
 * of pad 0x5e, opens music slot 0 (musicPlaySlot(0,0,255)); the mission-state
 * machine then plays the xtrack, which on 007 is the extended loop
 * (g_portTrainXExt). Nothing is started here. Once the original trigger has
 * opened the slot it is kept open (its 255 s timer is topped up, and its stop
 * is ignored in mp_music.c), so the loop never falls back to the Train track
 * and a second "Do come in" is a no-op. Death: original (slot cleared by the
 * game, X again from bar 0 when the trigger fires). Other difficulties: not
 * called - original music and the original Train X. */
s32 portTrainXAlways(void) { return s_tpLevel && s_tpSetupOk && !s_tpRomTrain && music_slot_active_0[0]; }
static void tpMusic007Tick(s32 frame)
{
    MISSION_STATE_ID st = get_mission_state();
    static s32 lastSt = -1;
    if (tpLogOn() && (s32) st != lastSt)
    {
        printf("trainv4af: music: mission state %d -> %d f=%d (slot0 %d, xtrack %d)\n", lastSt, (s32) st, frame, music_slot_active_0[0], g_musicXTrack2CurrentTrackNum);
        lastSt = (s32) st;
    }
    if (!s_tpLevel || !s_tpSetupOk || s_tpRomTrain) return;
    g_portTrainXExt = 1;                       /* xtrack = extended loop when the ROM starts it */
    if (!music_slot_active_0[0]) return;       /* not in the wagon yet: regular Train music */
    music_slot_seconds_0[0] = 255 * 60;        /* started by the original trigger: never runs out */
    if (!s_tmLogged && (st == MISSION_STATE_2 || st == MISSION_STATE_5))
    {
        s_tmLogged = 1;
        printf("trainv4af: music: 007 - Train X Extended started by the original Train X trigger (xtrack %d, ext %d) f=%d\n", g_musicXTrack2CurrentTrackNum, g_portTrainXExt, frame);
    }
}

static void tpMusTestTick(s32 frame)
{
    {   /* test only: GE_TRAINV4F_MUSTEST=F,mode: F tele Bond to pad 0x5e (Train X
         * starts), F+300 mode 1 = tele to pad 0x53 next to Trevelyan (reach),
         * mode 2 = raise the Ourumov-hit bit 0x900 as a shot at him would */
        static s32 mf = -2, mm;
        if (mf == -2) { const char *e = getenv("GE_TRAINV4F_MUSTEST"); mf = -1; if (e) { mf = atoi(e); mm = strchr(e, ',') ? atoi(strchr(e, ',') + 1) : 1; } }
        if (mf >= 0 && frame == mf) tpTeleBond(0x5e);
        if (mf >= 0 && frame == mf + 300) { if (mm == 1) tpTeleBond(0x52); else objectiveregisters1 |= 0x900; }
    }
}

/* v4i TEST ONLY: GE_TRAINV4I_SFXLOG=1 logs the AI sound commands (chrai.c
 * hooks: op 0 play, 1 stop channel, 2 channel volume, 3 emit from pad) with
 * the countdown and the sample data of each sound played on an AI channel
 * (wave length, loop, pitch, envelope). Logging only. */
static s32 s_tpTickN;
static f32 s_tpTickT;
static s32 tpSfxLogOn(void) { static s32 on = -1; if (on < 0) { const char *e = getenv("GE_TRAINV4I_SFXLOG"); on = e && e[0] != '0'; } return on; }
static void tpSfxInfo(s32 id)
{
    struct ALBankAlt_s *b = (struct ALBankAlt_s *) g_musicSfxBufferPtr;
    ALSound *snd;
    ALWaveTable *w;
    f32 pitch, n, sec;
    if (b == NULL || b->instArray[0] == NULL) return;
    snd = b->instArray[0]->soundArray[id];
    if (snd == NULL || snd->wavetable == NULL || snd->keyMap == NULL || snd->envelope == NULL) return;
    w = snd->wavetable;
    pitch = alCents2Ratio(snd->keyMap->keyBase * 100 + ((snd->keyMap->keyMax & 0x20) ? 0 : snd->keyMap->detune) - 6000);
    n = w->type == AL_ADPCM_WAVE ? (f32) (w->len / 9) * 16.0f : (f32) (w->len / 2);
    sec = n / (22050.0f * pitch);
    printf("trainv4isfx: sound %d (0x%x): wave %d bytes type %d -> %.0f samples, keyBase %d detune %d keyMax %02x pitch %.4f -> %.3f s = %.1f ticks @22050 Hz;"
           " loop %s; env attack %d decay %d release %d us vol %d/%d; bank rate %d\n",
           id, id, w->len, w->type, n, snd->keyMap->keyBase, snd->keyMap->detune, snd->keyMap->keyMax, pitch, sec, sec * 60.0f,
           w->type == AL_ADPCM_WAVE && w->waveInfo.adpcmWave.loop ? "yes" : w->type != AL_ADPCM_WAVE && w->waveInfo.rawWave.loop ? "yes(raw)" : "no",
           snd->envelope->attackTime, snd->envelope->decayTime, snd->envelope->releaseTime, snd->envelope->attackVolume, snd->envelope->decayVolume, b->sampleRate);
    if (w->type == AL_ADPCM_WAVE && w->waveInfo.adpcmWave.loop)
        printf("trainv4isfx:   loop start %u end %u count %u\n", w->waveInfo.adpcmWave.loop->start, w->waveInfo.adpcmWave.loop->end, w->waveInfo.adpcmWave.loop->count);
}
s32 portTrainSfxEvent(s32 op, s32 slot, s32 a, s32 b)
{
    static const char *const kOp[4] = { "play", "stop", "volume", "emit-pad" };
    f32 cd = countdownTimerIsRunning() ? countdownTimerGetValue() / 60.0f : -1.0f;
    s32 pass = 1;
    /* v4i: channels 0-3 are only used by ai_31's hatch/heli sounds. Its 30 s
     * sound starts the take-off (mode 1, sounds untouched); if we already own
     * them (mode 2/3) or the take-off is not armed yet, they are held back
     * and play later on the take-off clock instead (always with the hatches) */
    if (s_tpHeliOk && slot >= 0 && slot <= 3 && op >= 0 && op <= 3)
    {
        if (s_hState == 0 && op == 0 && a == 0xd6 && tpHeliArmed()) tpHeliStart(1, "ai_31 hatch sound at 30 s");
        pass = s_hState != 0 && s_hMode == 1;
        if (!pass && tpLogOn()) printf("trainv4i: ai_31 sound command %d ch %d 0x%x held (take-off %s)\n", op, slot, a, s_hState ? "on own clock" : "not armed");
    }
    if (!tpSfxLogOn() || op < 0 || op > 3) return pass;
    printf("trainv4isfx f=%d t=%.0f countdown=%.2f %s%s slot %d a=0x%x b=%d", s_tpTickN, s_tpTickT, cd, pass ? "" : "HELD ", kOp[op], slot, a, b);
    if (op == 3 && a >= 0 && a < 4096)
    {
        PadRecord *p = &g_CurrentSetup.pads[a];
        f32 s = get_room_data_float2();
        printf(" pad (%.0f %.0f %.0f)", p->pos.f[0] / s, p->pos.f[1] / s, p->pos.f[2] / s);
    }
    printf("\n");
    if (op == 0 && slot >= 0) tpSfxInfo(a);
    fflush(stdout);
    return pass;
}
static void tpSfxWatch(void) { s_tpTickN++; s_tpTickT += g_GlobalTimerDelta; }

/* ------------------------------------------- v4j: console test commands -- */
static void tpV4jDump(s32 frame)
{   /* test only: GE_TRAINV4J_DUMP=F prints the chrs and the pads of rooms 45..53 at frame F */
    static s32 df = -2;
    s32 i;
    f32 s = get_room_data_float2();
    if (df == -2) df = tpEnvI("GE_TRAINV4J_DUMP");
    if (df < 0 || frame != df) return;
    for (i = 0; i < g_NumChrSlots; i++)
    {
        ChrRecord *c = &g_ChrSlots[i];
        if (c->chrnum >= 0 && c->ailist == ailistFindById(0x1003)) printf("trainv4jdump ai31 runner chr 0x%x off %d prop %p\n", c->chrnum, (s32) c->aioffset, (void *) c->prop);
        if (c->chrnum < 0 || c->prop == NULL) continue;
        printf("trainv4jdump chr 0x%x room %d pos (%.1f %.1f %.1f) ai %d act %d\n", c->chrnum, c->prop->stan ? (s32) c->prop->stan->room : -1,
               c->prop->pos.f[0] / s, c->prop->pos.f[1] / s, c->prop->pos.f[2] / s, tpAiId(c->ailist), c->actiontype);
    }
    for (i = 0; i < 4096 && g_CurrentSetup.pads[i].plink != NULL; i++)
    {
        PadRecord *q = &g_CurrentSetup.pads[i];
        s32 r = q->stan ? (s32) q->stan->room : -1;
        if (r >= 45 && r <= 55) printf("trainv4jdump pad 0x%x room %d (%.1f %.1f %.1f)\n", i, r, q->pos.f[0] / s, q->pos.f[1] / s, q->pos.f[2] / s);
    }
}

/* ------------------------------------------- v4j: console test commands -- */
/* port_console.c: train_finale / train_t30 / train_boss [0|1]. The console
 * only queues the command (portTrainConCmd); portTrainTick runs it on the
 * game thread, on every difficulty (ROM train and the new 007). Outside the
 * Train level portTrainConCmd returns 0 and the console prints a hint.
 * TEST ONLY: GE_TRAINV4J_CMD="F:cmd arg;F:cmd" queues them at train frame F,
 * GE_TRAINV4J_STAT=N logs Bond/NPC/countdown/music every N frames. */
extern void portConPrintf(s32 showmsg, const char *fmt, ...);
extern s32 music_slot_active_0[4];
#define TP_FINALE_DOORX (-2247.0f)  /* the door 50 -> 51 (the last car) */
#define TP_FINALE_DOORZ (-29.0f)
#define TP_FINALE_PAD  0xbe     /* room 50, the wagon end in front of the last car (room 51) */
static const s32 kTpFinaleAlt[] = { 0xc1, 0x43, 0x46 };   /* room 50 too */
static s32 s_tcPend, s_tcArg;
static char s_tcCmd[16];

static s32 tpInTrain(void)
{
    return s_tpLevel && (s_tpSetupOk || s_tpRomTrain) && lvlGetCurrentStageToLoad() == LEVELID_TRAIN &&
           g_CurrentPlayer != NULL && g_CurrentPlayer->prop != NULL;
}

s32 portTrainConCmd(const char *cmd, const char *arg)
{
    if (!tpInTrain()) return 0;
    snprintf(s_tcCmd, sizeof s_tcCmd, "%s", cmd);
    s_tcArg = (arg != NULL && arg[0] != '\0') ? atoi(arg) : -1;
    s_tcPend = 1;
    return 1;
}

static void tcOut(const char *fmt, ...)
{
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    printf("trainv4j: %s\n", b);
    portConPrintf(1, "%s\n", b);
}

static ChrRecord *tpAi31Runner(void)
{
    AIRecord *l = ailistFindById(0x1003);
    s32 i;
    if (l == NULL || g_ActiveChrs == NULL) return NULL;
    for (i = 0; i < g_ActiveChrsCount; i++) if (g_ActiveChrs[i].ailist == l) return &g_ActiveChrs[i];
    return NULL;
}

/* offset of ai_31's hud_countdown_start (right after its hud_countdown_set 60) */
static s32 tpAi31StartOff(void)
{
    u8 *l = (u8 *) ailistFindById(0x1003);
    s32 off = 0, prev = -1;
    if (l == NULL) return -1;
    while (off < 4096 && l[off] != ai_list_end_ID)
    {
        if (l[off] == hud_countdown_start_ID && prev == hud_countdown_set_ID) return off;
        prev = l[off];
        off += chraiitemsize(l, off);
    }
    return -1;
}

static const char *tpChrState(s32 id)
{
    ChrRecord *c = tpChr(id);
    if (c == NULL || c->prop == NULL) return "fehlt";
    if (c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD) return "tot";
    return "da";
}

static DoorRecord *tpNearDoor(f32 maxd, s32 *idx, f32 *dist);
static DoorRecord *tpNearDoorXZ(f32 x, f32 z, f32 maxd, s32 *idx, f32 *dist);
static KeyRecord *tpFindKey(u32 kf);
extern bool bondinvCheckHasKeyFlags(u32 wantkeyflags);

/* v4m (Rudi: after train_finale door 348 would not open - the command only
 * took the ROM key for the last car, the heli wagon key (TP_KEYBIT) stayed on
 * Trevelyan): teleport commands hand Bond Trevelyan's key the game's own way
 * and, as a fallback, clear 348's lock bits; after train_finale (arm) the
 * wagon entry starts the hatch even before the villains are aboard. New 007 only; normal play (key from Trevelyan) is untouched. */
static const char *tpOpen348(const char *why, s32 arm)
{
    DoorRecord *d = (DoorRecord *) objFindByTagId(TP_DOOR_TAG);
    s32 got = 0;
    if (!s_tpSetupOk || s_tpRomTrain || d == NULL) return "";
    if (s_tpKey != NULL && s_tpKey->prop != NULL && !bondinvCheckHasKeyFlags(TP_KEYBIT))
    {
        TICKOP op = propPickupByPlayer(s_tpKey->prop, TRUE);
        propExecuteTickOperation(s_tpKey->prop, op);
        got = 1;
    }
    d->keyflags &= ~(TP_KEYBIT | 0x01);
    if (s_tpKeyState < 2) s_tpKeyState = bondinvCheckHasKeyFlags(TP_KEYBIT) ? 2 : 9;
    if (arm) s_tpCmdArm = 1;
    printf("trainv4m: %s: door 348 open for Bond (key %s, havekey %d, kf %x, state %d)\n", why,
           got ? "taken from Trevelyan" : "-", (s32) bondinvCheckHasKeyFlags(TP_KEYBIT), (u32) d->keyflags, s_tpKeyState);
    return got ? " - Heli-Wagen-Schluessel genommen, Tuer 348 offen" : " - Tuer 348 offen";
}

static void tcFinale(void)
{
    static const s32 ids[4] = { 0x45, 0x48, 0x47, 0x46 };
    static const char *const names[4] = { "Trevelyan", "Xenia", "Ourumov", "Natalya" };
    f32 s = get_room_data_float2();
    PropRecord *bp = g_CurrentPlayer->prop;
    u32 obj = (u32) objectiveregisters1;
    s32 k, ok, pad = TP_FINALE_PAD;
    char st[160];
    if (g_CurrentPlayer->bonddead || g_CameraMode != CAMERAMODE_FP)
    { tcOut("train_finale: geht gerade nicht (Bond tot oder Zwischensequenz)"); return; }
    ok = tpTeleBond(pad);
    for (k = 0; !ok && k < (s32) (sizeof kTpFinaleAlt / sizeof kTpFinaleAlt[0]); k++) { pad = kTpFinaleAlt[k]; ok = tpTeleBond(pad); }
    if (!ok) { tcOut("train_finale: kein freier Platz vor dem letzten Wagen - Bond bleibt wo er ist"); return; }
    g_CurrentPlayer->vv_theta = 90.0f;     /* facing -x: the door into the last car */
    g_CurrentPlayer->vv_verta = 0.0f;
    st[0] = '\0';
    {   /* the last car's door is locked (ROM: a guard drops its key on the way):
         * Bond gets that key the game's own way (AI bond_collect_object) */
        s32 di = -1;
        DoorRecord *dr = tpNearDoorXZ(TP_FINALE_DOORX, TP_FINALE_DOORZ, 60.0f, &di, NULL);
        printf("trainv4j: finale: door %d keyflags %x havekey %d\n", di, dr ? (u32) dr->keyflags : 0u,
               (dr && dr->keyflags) ? (s32) bondinvCheckHasKeyFlags(dr->keyflags) : -1);
        if (dr && dr->keyflags && !bondinvCheckHasKeyFlags(dr->keyflags))
        {
            KeyRecord *key = tpFindKey(dr->keyflags);
            if (key && key->prop)
            {
                PropRecord *par = key->prop->parent;
                s32 from = (par && par->type == PROP_TYPE_CHR && par->chr) ? (s32) par->chr->chrnum : -1;
                TICKOP op = propPickupByPlayer(key->prop, TRUE);
                propExecuteTickOperation(key->prop, op);
                snprintf(st, sizeof st, "Tuerschluessel genommen%s - ", from >= 0 ? " (von einer Wache)" : "");
                printf("trainv4j: finale: key %x from chr %d, havekey %d\n", (u32) dr->keyflags, from, (s32) bondinvCheckHasKeyFlags(dr->keyflags));
            }
            else snprintf(st, sizeof st, "Tuer zu, kein Schluessel gefunden - ");
        }
        if (dr)
        {   /* v4o: the door itself stays unlocked and open (whatever locked it) */
            dr->keyflags = 0;
            if (dr->openstate != DOORSTATE_OPENING) doorActivate(dr, DOORSTATE_OPENING);
            s_tfDoor = dr; s_tfDoorF = 0; s_tfOpened = 0;
            printf("trainv4o: finale: door %d unlocked + opening (os %d fr %.2f)\n", di, (s32) dr->openstate, dr->openPosition);
        }
    }
    for (k = 0; k < 4; k++)
        snprintf(st + strlen(st), sizeof st - strlen(st), "%s%s %s", k ? ", " : "", names[k], tpChrState(ids[k]));
    tcOut("train_finale: Bond vor dem letzten Wagen (pad 0x%x, room %d, %.0f %.0f %.0f) - %s%s%s", pad,
          bp->stan ? (s32) bp->stan->room : -1, bp->pos.f[0] / s, bp->pos.f[1] / s, bp->pos.f[2] / s, st,
          (obj & 0xf00) ? " - Szene lief schon (Flags gesetzt)" : "", tpOpen348("train_finale", 1));
}

static void tcT30(void)
{
    ChrRecord *r;
    s32 off;
    if (g_CurrentPlayer->bonddead || g_CameraMode != CAMERAMODE_FP)
    { tcOut("train_t30: geht gerade nicht (Bond tot oder Zwischensequenz)"); return; }
    if (s_hMode != 0 || s_hState != 0) { tcOut("train_t30: Luke/Heli laufen schon"); return; }
    if (countdownTimerIsRunning())
    {
        f32 v = countdownTimerGetValue();
        if (v <= 30.0f * 60.0f) { tcOut("train_t30: T-30 ist schon vorbei (Countdown %.1f s)", v / 60.0f); return; }
        countdownTimerSetValue(30.0f * 60.0f);
        tcOut("train_t30: Countdown %.1f -> 30.0 s, Luke + Heli starten jetzt", v / 60.0f);
        return;
    }
    r = tpAi31Runner();
    off = tpAi31StartOff();
    if (r == NULL || off < 0) { tcOut("train_t30: Countdown-Skript nicht gefunden"); return; }
    /* ai_31 continues at its own hud_countdown_start / show and its 30/23/20/0 s
     * loop - exactly as after flag 0x800, only the value is 30 s instead of 60 */
    countdownTimerSetValue(30.0f * 60.0f);
    r->aioffset = off;
    tcOut("train_t30: Countdown gestartet bei 30.0 s (wie nach Flag 0x800), Luke + Heli starten jetzt");
}

static void tcBoss(s32 on, s32 frame)
{   /* v4af test command: "train_boss 1" opens the X slot like Trevelyan's
     * "Do come in" (original trigger) - 007 then plays the extended loop */
    (void) frame;
    if (!s_tpLevel || !s_tpSetupOk || s_tpRomTrain) { tcOut("train_boss: Train X Extended gibt es nur auf 007 - hier originale Musik"); return; }
    if (!on) { tcOut(music_slot_active_0[0] ? "train_boss 0: Train X Extended laeuft und bleibt an (wie ab Waggon)" : "train_boss 0: Train X Extended laeuft nicht (startet beim Betreten des Waggons)"); return; }
    if (music_slot_active_0[0]) { tcOut("train_boss: Train X Extended laeuft schon"); return; }
    g_portTrainXExt = 1;
    musicPlaySlot(0, 0, 255);
    tcOut("train_boss: Train X Extended startet (wie beim Betreten des Waggons)");
}

/* v4j: propdef walk helpers - the door next to Bond, the key for it */
extern TICKOP propdoorInteract(PropRecord *doorprop);
extern bool bondinvCheckHasKeyFlags(u32 wantkeyflags);
static DoorRecord *tpNearDoor(f32 maxd, s32 *idx, f32 *dist)
{
    f32 s = get_room_data_float2();
    PropRecord *bp = g_CurrentPlayer->prop;
    if (bp == NULL) return NULL;
    return tpNearDoorXZ(bp->pos.f[0] / s, bp->pos.f[2] / s, maxd, idx, dist);
}

/* x/z in level units (pad coordinates) */
static DoorRecord *tpNearDoorXZ(f32 x, f32 z, f32 maxd, s32 *idx, f32 *dist)
{
    u32 *pd = (u32 *) g_CurrentSetup.propDefs;
    f32 s = get_room_data_float2(), best = maxd * maxd;
    DoorRecord *bd = NULL;
    s32 words = 0, nrec = 0;
    if (pd == NULL) return NULL;
    for (;;)
    {
        PropDefHeaderRecord *h = (PropDefHeaderRecord *)(pd + words);
        s32 sz;
        if (h->type == PROPDEF_END) break;
        if (h->type == PROPDEF_DOOR && ((DoorRecord *) h)->prop)
        {
            PropRecord *dp = ((DoorRecord *) h)->prop;
            f32 dx = dp->pos.f[0] / s - x, dz = dp->pos.f[2] / s - z;
            if (dx * dx + dz * dz < best) { best = dx * dx + dz * dz; bd = (DoorRecord *) h; if (idx) *idx = nrec; }
        }
        sz = sizepropdef(h);
        if (sz <= 0 || words + sz > 0xF000) break;
        words += sz; nrec++;
    }
    if (dist) *dist = sqrtf(best);
    return bd;
}

/* the key prop opening keyflags kf (NULL: none left in the level) */
static KeyRecord *tpFindKey(u32 kf)
{
    u32 *pd = (u32 *) g_CurrentSetup.propDefs;
    s32 words = 0;
    if (pd == NULL || kf == 0) return NULL;
    for (;;)
    {
        PropDefHeaderRecord *h = (PropDefHeaderRecord *)(pd + words);
        s32 sz;
        if (h->type == PROPDEF_END) break;
        if (h->type == PROPDEF_KEY && ((KeyRecord *) h)->prop && (((KeyRecord *) h)->keyflags & kf) == kf)
            return (KeyRecord *) h;
        sz = sizepropdef(h);
        if (sz <= 0 || words + sz > 0xF000) break;
        words += sz;
    }
    return NULL;
}

/* test-only: "use" in GE_TRAINV4J_CMD = B on the nearest door (the game's own
 * propdoorInteract: keys/locks as for the player) */
static void tpTestUse(void)
{
    s32 bi = -1;
    f32 d = 0.0f;
    DoorRecord *bd = tpNearDoor(250.0f, &bi, &d);
    if (bd == NULL) { printf("trainv4j: test: use - no door near Bond\n"); return; }
    printf("trainv4j: test: use door %d (dist %.0f keyflags %x open %.2f state %d havekey %d)\n", bi, d, (u32) bd->keyflags,
           bd->openPosition, (s32) bd->openstate, bd->keyflags ? (s32) bondinvCheckHasKeyFlags(bd->keyflags) : 1);
    propdoorInteract(bd->prop);
}

/* ================================================================ v4k ==
 * New 007 only (s_tpSetupOk, never the ROM train): Russian PA with a top
 * screen text (as NPC speech, hudmsgTopShow) and the console commands
 * train_brake / train_loco. v4l: no camera / view motion at all. */
#include "port_trainpa_data.h"
extern void hudmsgTopShow(char *mess);
static f32 s_vkT, s_vkStopT = -1, s_vkFpT;
static s32 s_vkStopped, s_vkPaStage, s_vkCdSeen;
static volatile s32 s_vkPaReq = -1, s_vkPaCur = -1;
static volatile u32 s_vkPaPos;

static void tpV4kReset(void)
{
    s_tpV4nDone = NULL; s_tpV4nFreeT = -1;   /* v4ac */
    s_vkT = 0; s_vkStopT = -1; s_vkFpT = 0;
    s_vkStopped = 0; s_vkPaStage = 0; s_vkCdSeen = 0; s_vkPaReq = -1; s_vkPaCur = -1;
}

/* the PA lines as top text: German when the game is German, else English (Latin-1).
 * v4p2: line breaks + final LF as the ROM NPC / info strings of the original top
 * text window (hudmsgTopShow centres every line; one long line got clipped). */
static const char *const kTpPaTxt[4][2] = {
    { "Attention, passengers.\nThis train runs through without stopping.\n", "Achtung, Fahrg\344ste.\nDieser Zug f\344hrt ohne Halt durch.\n" },
    { "Passengers are not permitted\nto move between the carriages.\n",     "Fahrg\344sten ist das Wechseln\nzwischen den Wagen nicht gestattet.\n" },
    { "Emergency braking!\nEverybody hold on!\n",                           "Notbremsung!\nAlle gut festhalten!\n" },
    { "Alert! Everybody leave\nthe train immediately!\n",                   "Alarm! Alle sofort\nden Zug verlassen!\n" },
};

static void tpPaSay(s32 n)
{
    const char *t;
    if (n < 0 || n > 3) return;
    s_vkPaReq = n;
    t = kTpPaTxt[n][portLangCfg() ? 1 : 0];
    hudmsgTopShow((char *) t);
    if (tpLogOn()) printf("trainv4k: PA clip %d queued (fp t %.1f s) text[%s] \"%s\"\n", n, s_vkFpT / 60.0f, portLangCfg() ? "de" : "en", t);
}

/* audio_pc.c portAudioPump: mixes the PA clip (11025 Hz mono) into the
 * 22050 Hz stereo frame after the synth, low volume */
void portTrainPaMix(s16 *buf, u32 samples)
{
    u32 i;
    s32 cur = s_vkPaCur;
    if (cur < 0 && s_vkPaReq >= 0) { cur = s_vkPaCur = s_vkPaReq; s_vkPaReq = -1; s_vkPaPos = 0; }
    if (cur < 0 || buf == NULL) return;
    for (i = 0; i < samples; i++)
    {
        u32 k = (s_vkPaPos + i) >> 1;
        s32 v, l, r;
        if (k >= (u32) kTpPaN[cur]) { s_vkPaCur = -1; return; }
        v = k + 1 < (u32) kTpPaN[cur] && ((s_vkPaPos + i) & 1) ? (kTpPa[cur][k] + kTpPa[cur][k + 1]) >> 1 : kTpPa[cur][k];
        v = (v * 13) >> 5;   /* ~0.4 */
        l = buf[i * 2] + v; r = buf[i * 2 + 1] + v;
        buf[i * 2] = (s16) (l > 32767 ? 32767 : l < -32768 ? -32768 : l);
        buf[i * 2 + 1] = (s16) (r > 32767 ? 32767 : r < -32768 ? -32768 : r);
    }
    s_vkPaPos += samples;
}

static s32 tpBrakeGone(void) { return get_status_of_objective(0) == OBJECTIVESTATUS_COMPLETE; }

static void tpV4kTick(s32 frame)
{
    f32 dt = g_GlobalTimerDelta > 0 && g_GlobalTimerDelta < 10 ? g_GlobalTimerDelta : 0.0f;
    s32 fp = g_CameraMode == CAMERAMODE_FP && !g_CurrentPlayer->bonddead;
    s_vkT += dt;
    if (fp) s_vkFpT += dt;
    /* emergency stop: the brake units (objective 0) destroyed (ROM ai_32 plays the screech) */
    if (!s_vkStopped && tpBrakeGone())
    {
        s_vkStopped = 1; s_vkStopT = 0;
        printf("trainv4k: emergency stop (brake destroyed) f=%d\n", frame);
        if (s_vkPaStage < 3) { s_vkPaStage = 3; s_vkPaReq = -1; }
    }
    /* PA: start, one ride line, brake, countdown */
    if (s_vkPaStage == 0 && s_vkFpT >= 360) { tpPaSay(0); s_vkPaStage = 1; }
    if (s_vkPaStage == 1 && s_vkFpT >= 360 + 4200 && !s_vkStopped) { tpPaSay(1); s_vkPaStage = 2; }
    if (s_vkStopped && s_vkStopT >= 0 && s_vkStopT < 999 && s_vkStopT + dt >= 120 && s_vkPaStage <= 3) { tpPaSay(2); s_vkPaStage = 4; }
    if (!s_vkCdSeen && countdownTimerIsRunning()) { s_vkCdSeen = 1; tpPaSay(3); }
    if (s_vkStopT >= 0) s_vkStopT += dt;
}

static void tcBrake(void)
{
    static const s32 tags[6] = { 8, 9, 10, 11, 12, 13 };
    s32 i, n = 0;
    if (!s_tpSetupOk) { tcOut("train_brake: nur auf 007"); return; }
    for (i = 0; i < 6; i++)
    {
        ObjectRecord *obj = objFindByTagId(tags[i]);
        if (obj && obj->prop && !objGetDestroyedLevel(obj))
        {   /* as AI_DestroyObject (chrai.c) */
            f32 damage = ((obj->damage - obj->maxdamage) + 1) / 250.0f;
            objApplyDamage(obj, damage, &obj->runtime_pos, 0x1D, -1);
            n++;
        }
    }
    tcOut("train_brake: %d Bremseinheiten zerstoert%s", n, n ? " - Notbremsung" : " (schon kaputt)");
}

static void tcLoco(void)
{
    f32 s = get_room_data_float2();
    PropRecord *bp = g_CurrentPlayer->prop;
    s32 i, best = -1;
    f32 bd = 1e30f, tx = -2930.0f, tz = -29.5f;
    if (!s_tpSetupOk) { tcOut("train_loco: nur auf 007"); return; }
    if (g_CurrentPlayer->bonddead || g_CameraMode != CAMERAMODE_FP) { tcOut("train_loco: geht gerade nicht"); return; }
    for (i = 0; i < 4096 && g_CurrentSetup.pads[i].plink != NULL; i++)
    {
        PadRecord *q = &g_CurrentSetup.pads[i];
        f32 dx, dz, d;
        if (q->stan == NULL || q->stan->room != TP_ROOM_CAR) continue;
        dx = q->pos.f[0] / s - tx; dz = q->pos.f[2] / s - tz; d = dx * dx * 0.01f + dz * dz;   /* stay on the door axis (the car centre line) */
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0 || !tpTeleBond(best)) { tcOut("train_loco: kein Platz im Heli-Wagen gefunden"); return; }
    {   /* from the nearest car pad walk the stan tiles to just in front of the loco door */
        StandTile *stan = bp->stan;
        if (stan != NULL && walkTilesBetweenPoints_NoCallback(&stan, bp->pos.f[0], bp->pos.f[2], tx * s, tz * s) && stan != NULL)
        {
            bp->pos.f[0] = tx * s; bp->pos.f[2] = tz * s; bp->stan = stan;
            g_CurrentPlayer->field_488.collision_position.x = bp->pos.f[0];
            g_CurrentPlayer->field_488.collision_position.z = bp->pos.f[2];
            g_CurrentPlayer->field_488.current_tile_ptr = stan;
        }
        else printf("trainv4k: train_loco: stan walk to the door failed, Bond stays on pad 0x%x\n", best);
    }
    g_CurrentPlayer->vv_theta = 90.0f;   /* facing -x: the loco door */
    g_CurrentPlayer->vv_verta = 0.0f;
    {
        const char *o = tpOpen348("train_loco", 0);
        tcOut("train_loco: Bond vor der Lok-Tuer (%.0f %.0f %.0f) - B oeffnet sie%s", bp->pos.f[0] / s, bp->pos.f[1] / s, bp->pos.f[2] / s, o);
    }
}

/* TEST ONLY (v4l): "wagon" puts Bond just inside door 348 (room 54),
 * "wagon_out" just outside it (room 52), facing the heli (-x) */
static void tcWagon(s32 out)
{
    f32 s = get_room_data_float2();
    PropRecord *bp = g_CurrentPlayer->prop;
    s32 i, best = -1, room = out ? 52 : TP_ROOM_CAR;
    f32 bd = 1e30f, tx = out ? -2485.0f : -2540.0f, tz = -29.5f;
    for (i = 0; i < 4096 && g_CurrentSetup.pads[i].plink != NULL; i++)
    {
        PadRecord *q = &g_CurrentSetup.pads[i];
        f32 dx, dz, d;
        if (q->stan == NULL || q->stan->room != room) continue;
        dx = q->pos.f[0] / s - tx; dz = q->pos.f[2] / s - tz; d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0 || !tpTeleBond(best)) { printf("trainv4l: test: wagon%s: no pad\n", out ? "_out" : ""); return; }
    {
        StandTile *stan = bp->stan;
        if (stan != NULL && walkTilesBetweenPoints_NoCallback(&stan, bp->pos.f[0], bp->pos.f[2], tx * s, tz * s) && stan != NULL)
        {
            bp->pos.f[0] = tx * s; bp->pos.f[2] = tz * s; bp->stan = stan;
            g_CurrentPlayer->field_488.collision_position.x = bp->pos.f[0];
            g_CurrentPlayer->field_488.collision_position.z = bp->pos.f[2];
            g_CurrentPlayer->field_488.current_tile_ptr = stan;
        }
    }
    g_CurrentPlayer->vv_theta = 90.0f;
    g_CurrentPlayer->vv_verta = 0.0f;
    printf("trainv4l: test: wagon%s: Bond at (%.0f %.0f %.0f) room %d, heli state %d\n", out ? "_out" : "", bp->pos.f[0] / s, bp->pos.f[1] / s, bp->pos.f[2] / s,
           bp->stan ? (s32) bp->stan->room : -1, s_hState);
}


/* ================================================================ v4n ==
 * TEST ONLY: GE_TRAINV4N_KEYLOG=N logs every key propdef (holder chr, pos,
 * room) and the last-car door every N frames; ops "killk" (the key carrier
 * dies the game's way: chrlvExplosionDamage -> chrDropItems), "gokey" (Bond
 * walks to the dropped last-car key like a player). */
extern s32 chrlvExplosionDamage(ChrRecord *self, coord3d *arg1, f32 damage, s32 arg3);
static s32 s_tnGoKey;
static void tpV4nLog(s32 frame, const char *why)
{
    u32 *pd = (u32 *) g_CurrentSetup.propDefs;
    f32 s = get_room_data_float2();
    s32 words = 0, nrec = 0, di = -1;
    DoorRecord *dr;
    if (pd == NULL) return;
    for (;;)
    {
        PropDefHeaderRecord *h = (PropDefHeaderRecord *)(pd + words);
        s32 sz;
        if (h->type == PROPDEF_END) break;
        if (h->type == PROPDEF_GUARD && ((GuardRecord *) h)->chrnum == 66 && why[0] == 's')
            printf("trainv4nguard66 #%d pad %d ai %x flags %x preset %x\n", nrec, (s32) ((GuardRecord *) h)->PadID, (u32) ((GuardRecord *) h)->AIListID,
                   (u32) ((GuardRecord *) h)->bitflags, (u32) ((GuardRecord *) h)->Preset);
        if (h->type == PROPDEF_TAG && why[0] == 's')
        {
            TagObjectRecord *tg = (TagObjectRecord *) h;
            s32 tgt = nrec + (s32) (s16) tg->OffsetToObj;
            if (tgt >= 340 && tgt <= 350) printf("trainv4ntag id %x -> #%d\n", (u32) tg->ID, tgt);
        }
        if (h->type == PROPDEF_DOOR && why[0] != 't' && ((DoorRecord *) h)->prop)
        {
            DoorRecord *d = (DoorRecord *) h;
            PropRecord *dp = d->prop;
            f32 x = dp->pos.f[0] / s;
            if (x > -2400 && x < -2050)
                printf("trainv4ndoors f=%d #%d pos (%.0f %.0f %.0f) room %d kf %x fl %x fl2 %x os %d fr %.2f max %.2f\n", frame, nrec, x, dp->pos.f[1] / s, dp->pos.f[2] / s,
                       dp->stan ? (s32) dp->stan->room : -1, (u32) d->keyflags, (u32) d->flags, (u32) d->flags2, (s32) d->openstate, d->openPosition, d->maxFrac);
        }
        if (h->type == PROPDEF_KEY)
        {
            KeyRecord *k = (KeyRecord *) h;
            PropRecord *kp = k->prop, *par = kp ? kp->parent : NULL;
            printf("trainv4nkey f=%d %s #%d kf %x pad %d fl %x fl2 %x prop %s parent %s chr %d pos (%.0f %.0f %.0f) room %d bond (%.0f %.0f %.0f)\n",
                   frame, why, nrec, (u32) k->keyflags, (s32) k->pad, (u32) k->flags, (u32) k->flags2, kp ? "yes" : "no",
                   par ? (par->type == PROP_TYPE_CHR ? "chr" : "obj") : "-", (par && par->type == PROP_TYPE_CHR && par->chr) ? (s32) par->chr->chrnum : -1,
                   kp ? kp->pos.f[0] / s : 0.0f, kp ? kp->pos.f[1] / s : 0.0f, kp ? kp->pos.f[2] / s : 0.0f, (kp && kp->stan) ? (s32) kp->stan->room : -1,
                   g_CurrentPlayer->prop->pos.f[0] / s, g_CurrentPlayer->prop->pos.f[1] / s, g_CurrentPlayer->prop->pos.f[2] / s);
        }
        sz = sizepropdef(h);
        if (sz <= 0 || words + sz > 0xF000) break;
        words += sz; nrec++;
    }
    {
        ChrRecord *c = chrFindByLiteralId(66);
        if (c && c->prop) printf("trainv4nchr66 f=%d pos (%.0f %.0f %.0f) room %d act %d dmg %.1f/%.1f hidden %x ai %p\n", frame, c->prop->pos.f[0] / s, c->prop->pos.f[1] / s,
                                 c->prop->pos.f[2] / s, c->prop->stan ? (s32) c->prop->stan->room : -1, (s32) c->actiontype, c->damage, c->maxdamage, (u32) c->hidden, (void *) c->ailist);
        else printf("trainv4nchr66 f=%d gone\n", frame);
    }
    printf("trainv4nobj f=%d obj0 %d count %d\n", frame, (s32) get_status_of_objective(0), (s32) objectiveGetCount());
    dr = tpNearDoorXZ(TP_FINALE_DOORX, TP_FINALE_DOORZ, 60.0f, &di, NULL);
    if (dr) printf("trainv4ndoor f=%d #%d kf %x fl %x fl2 %x os %d fr %.2f havekey %d\n", frame, di, (u32) dr->keyflags, (u32) dr->flags, (u32) dr->flags2,
                   (s32) dr->openstate, dr->openPosition, dr->keyflags ? (s32) bondinvCheckHasKeyFlags(dr->keyflags) : 1);
}

static void tpV4nTick(s32 frame, const char *op)
{
    static s32 n = -2;
    f32 s = get_room_data_float2();
    if (n == -2) { n = tpEnvI("GE_TRAINV4N_KEYLOG"); if (n > 0) tpV4nLog(frame, "start"); }
    if (op && strcmp(op, "killk") == 0)
    {
        s32 di = -1;
        DoorRecord *dr = tpNearDoorXZ(TP_FINALE_DOORX, TP_FINALE_DOORZ, 60.0f, &di, NULL);
        KeyRecord *k = dr ? tpFindKey(dr->keyflags) : NULL;
        PropRecord *par = (k && k->prop) ? k->prop->parent : NULL;
        if (par && par->type == PROP_TYPE_CHR && par->chr)
        {
            printf("trainv4n: test: killk chr %d at (%.0f %.0f %.0f) room %d\n", (s32) par->chr->chrnum, par->pos.f[0] / s, par->pos.f[1] / s, par->pos.f[2] / s,
                   par->stan ? (s32) par->stan->room : -1);
            chrlvExplosionDamage(par->chr, &g_CurrentPlayer->prop->pos, 1000.0f, 0);
        }
        else printf("trainv4n: test: killk - key %s not on a chr\n", k ? "found but" : "not found,");
    }
    if (op && strcmp(op, "gokey") == 0) s_tnGoKey = 1;
    if (op && strcmp(op, "brakes") == 0 && objective_ptrs[0] != NULL)
    {   /* objective 0 (brake units): shoot its objects to pieces as the player would */
        MissionObjectiveRecord *o;
        extern void objApplyDamage(ObjectRecord *obj, f32 damage, coord3d *pos, ITEM_IDS itemnum, s32 playernum);
        for (o = (MissionObjectiveRecord *) objective_ptrs[0]; o->type != PROPDEF_OBJECTIVE_END; o = (MissionObjectiveRecord *) ((u32 *) o + sizepropdef((PropDefHeaderRecord *) o)))
            if (o->type == PROPDEF_OBJECTIVE_DESTROY_OBJECT)
            {
                ObjectRecord *ob = objFindByTagId(o->ObjRefID);
                printf("trainv4n: test: brakes tag %x obj %s\n", (u32) o->ObjRefID, (ob && ob->prop) ? "hit" : "-");
                if (ob && ob->prop) objApplyDamage(ob, 1000.0f, &ob->prop->pos, ITEM_UNARMED, 0);
            }
    }
    if (s_tnGoKey == 1)
    {
        s32 di = -1;
        DoorRecord *dr = tpNearDoorXZ(TP_FINALE_DOORX, TP_FINALE_DOORZ, 60.0f, &di, NULL);
        KeyRecord *k = dr ? tpFindKey(dr->keyflags) : NULL;
        if (k == NULL || k->prop == NULL || k->prop->parent != NULL || (dr && bondinvCheckHasKeyFlags(dr->keyflags)))
        {
            s_tnGoKey = 2; g_PortGotoActive = 0; g_PortGotoStickY = 0;
            printf("trainv4n: test: gokey end f=%d havekey %d\n", frame, dr ? (s32) bondinvCheckHasKeyFlags(dr->keyflags) : -1);
        }
        else { g_PortGotoActive = 1; g_PortGotoStickX = 0; tpWalk(k->prop->pos.f[0] / s, k->prop->pos.f[2] / s, s); }
    }
    if (n > 0 && frame > 0 && (frame % n) == 0) tpV4nLog(frame, "tick");
}

/* v4n (Rudi: killed the guard, still could not get into the last car):
 * New 007 only. Door 346 (room 50 -> 51) needs the key guard 66 drops. If the
 * dropped key is out of Bond's reach - it lies behind the locked door (guard
 * killed in the doorway, door shut again), fell out of the cars / below the
 * floor, vanished, or lay 20 s without being picked up - the lock is lifted so
 * the last car can still be entered. Key in hand: the door opens with it as in
 * the ROM. */
static void tpV4oFinaleDoor(s32 frame)
{
    DoorRecord *dr = (DoorRecord *) s_tfDoor;
    PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    if (dr == NULL || bp == NULL || dr->prop == NULL) return;
    if (dr->keyflags) { printf("trainv4o: door relocked (kf %x) - unlocked again f=%d\n", (u32) dr->keyflags, frame); dr->keyflags = 0; }
    if (dr->openstate == DOORSTATE_STATIONARY && dr->openPosition >= dr->maxFrac - 0.01f)
    {
        if (!s_tfOpened) { dr->flags |= PROPFLAG_DOOR_KEEPOPEN; s_tfOpened = 1; printf("trainv4o: door open, kept open (no auto-close) f=%d\n", frame); }
    }
    else if (!s_tfOpened && dr->openstate != DOORSTATE_OPENING)
        doorActivate(dr, DOORSTATE_OPENING);   /* until it is fully open once; then B works normally */
    if (bp->stan && bp->stan->room == 51 && (s_tfDoorF += (g_GlobalTimerDelta >= 0 && g_GlobalTimerDelta < 10) ? g_GlobalTimerDelta : 1.0f) > 60.0f)
    {   /* Bond is through: hand the door back to the game (stays open, unlocked) */
        printf("trainv4o: Bond in room 51 - finale door released f=%d\n", frame);
        s_tfDoor = NULL;
    }
}

static void tpV4nDoorSafe(s32 frame)
{
#define done s_tpV4nDone
#define freeF s_tpV4nFreeT
    DoorRecord *dr;
    KeyRecord *key;
    PropRecord *kp;
    s32 di = -1, room = -1, why = 0;
    f32 s = get_room_data_float2(), y = 0.0f;
    if ((frame % 15) != 0) return;
    dr = tpNearDoorXZ(TP_FINALE_DOORX, TP_FINALE_DOORZ, 60.0f, &di, NULL);
    if (dr == NULL || dr == done || dr->keyflags == 0) { freeF = -1; return; }
    if (bondinvCheckHasKeyFlags(dr->keyflags)) return;
    key = tpFindKey(dr->keyflags);
    kp = key ? key->prop : NULL;
    if (kp != NULL && kp->parent != NULL) { freeF = -1; return; }       /* still carried */
    if (kp == NULL) why = 1;
    else
    {
        room = kp->stan ? (s32) kp->stan->room : -1;
        y = kp->pos.f[1] / s;
        if (freeF < 0) freeF = s_tpTickT;   /* v4ac: game time (60 Hz ticks), not tick count */
        if (room != 49 && room != 50) why = 2;
        else if (y < 15.0f) why = 3;
        else if (s_tpTickT - freeF >= 1200.0f) why = 4;
    }
    if (!why) return;
    printf("trainv4n: door %d unlocked (key %s room %d y %.0f, reason %d) f=%d\n", di, kp ? "dropped" : "gone", room, y, why, frame);
    dr->keyflags = 0;
    done = dr;
}
#undef done
#undef freeF

static void tpV4jTick(s32 frame)
{
    static s32 init, nq, stat;
    static s32 qf[8], qa[8];
    static char qc[8][16];
    s32 i;
    if (!init)
    {
        const char *e = getenv("GE_TRAINV4J_CMD");
        init = 1;
        stat = tpEnvI("GE_TRAINV4J_STAT");
        while (e && *e && nq < 8)
        {
            const char *c = strchr(e, ':'), *n = strchr(e, ';');
            s32 l;
            if (c == NULL) break;
            qf[nq] = atoi(e);
            c++;
            l = (s32) ((n ? n : c + strlen(c)) - c);
            if (l > 15) l = 15;
            memcpy(qc[nq], c, l); qc[nq][l] = '\0';
            { char *sp = strchr(qc[nq], ' '); qa[nq] = -1; if (sp) { *sp = '\0'; qa[nq] = atoi(sp + 1); } }
            nq++;
            e = n ? n + 1 : NULL;
        }
    }
    for (i = 0; i < nq; i++)
        if (qf[i] == frame && strcmp(qc[i], "lok") == 0) printf("trainv4k: test: B at loco door -> %d\n", portTrainUseNothing());
        else if (qf[i] == frame && strcmp(qc[i], "flag4") == 0) objectiveregisters1 |= 0x4;
        else if (qf[i] == frame && strcmp(qc[i], "use") == 0) tpTestUse();
        else if (qf[i] == frame && strcmp(qc[i], "use348") == 0)
        {   /* TEST ONLY (v4m): B on door 348 (propdoorInteract, keys/locks as for the player) */
            DoorRecord *d = (DoorRecord *) objFindByTagId(TP_DOOR_TAG);
            if (d != NULL && d->prop != NULL)
            {
                f32 s = get_room_data_float2();
                printf("trainv4m: test: use348 (Bond %.0f %.0f, keyflags %x open %.2f state %d havekey %d)\n", g_CurrentPlayer->prop->pos.f[0] / s,
                       g_CurrentPlayer->prop->pos.f[2] / s, (u32) d->keyflags, d->openPosition, (s32) d->openstate, (s32) bondinvCheckHasKeyFlags(TP_KEYBIT));
                propdoorInteract(d->prop);
            }
        }
        else if (qf[i] == frame && (strcmp(qc[i], "killk") == 0 || strcmp(qc[i], "gokey") == 0 || strcmp(qc[i], "brakes") == 0 || strcmp(qc[i], "keylog") == 0))
        { if (strcmp(qc[i], "keylog") == 0) tpV4nLog(frame, "op"); else tpV4nTick(frame, qc[i]); }
        else if (qf[i] == frame && strcmp(qc[i], "wagon") == 0) tcWagon(0);
        else if (qf[i] == frame && strcmp(qc[i], "wagon_out") == 0) tcWagon(1);
        else if (qf[i] == frame) { snprintf(s_tcCmd, sizeof s_tcCmd, "%s", qc[i]); s_tcArg = qa[i]; s_tcPend = 1; printf("trainv4j: test: queue \"%s %d\" f=%d\n", qc[i], qa[i], frame); }
    if (s_tcPend)
    {
        s_tcPend = 0;
        if (strcmp(s_tcCmd, "train_finale") == 0) tcFinale();
        else if (strcmp(s_tcCmd, "train_t30") == 0) tcT30();
        else if (strcmp(s_tcCmd, "train_boss") == 0) tcBoss(s_tcArg != 0, frame);
        else if (strcmp(s_tcCmd, "train_brake") == 0) tcBrake();
        else if (strcmp(s_tcCmd, "train_loco") == 0) tcLoco();
    }
    {   /* TEST ONLY: GE_TRAINV4J_WALK=F,X,Z: from frame F Bond walks to raw (X,Z) like a player */
        static s32 wf = -2, wd;
        static f32 wx, wz;
        if (wf == -2)
        {
            const char *e = getenv("GE_TRAINV4J_WALK");
            wf = -1;
            if (e && sscanf(e, "%d,%f,%f", &wf, &wx, &wz) != 3) wf = -1;
        }
        if (wf >= 0 && frame >= wf && !wd)
        {
            g_PortGotoActive = 1; g_PortGotoStickX = 0;
            if (tpWalk(wx, wz, get_room_data_float2()))
            {
                PropRecord *bp = g_CurrentPlayer->prop;
                wd = 1; g_PortGotoActive = 0; g_PortGotoStickY = 0;
                printf("trainv4j: test: walk done f=%d room %d\n", frame, bp->stan ? (s32) bp->stan->room : -1);
            }
        }
    }
    tpV4nTick(frame, NULL);
    if (stat > 0 && (frame % stat) == 0)
    {
        f32 s = get_room_data_float2();
        PropRecord *bp = g_CurrentPlayer->prop;
        printf("trainv4jstat f=%d bond room %d pos (%.0f %.0f %.0f) th %.0f trev %s xen %s our %s nat %s cd %s %.2f xtrack %d ext %d bar %d slot0 %d obj %x hmode %d cam %d\n",
               frame, bp->stan ? (s32) bp->stan->room : -1, bp->pos.f[0] / s, bp->pos.f[1] / s, bp->pos.f[2] / s, g_CurrentPlayer->vv_theta,
               tpChrState(0x45), tpChrState(0x48), tpChrState(0x47), tpChrState(0x46),
               countdownTimerIsRunning() ? "on" : "off", countdownTimerGetValue() / 60.0f,
               g_musicXTrack2CurrentTrackNum, g_portTrainXExt, g_portTrainXExtBar, music_slot_active_0[0], (u32) objectiveregisters1, s_hMode, (s32) g_CameraMode);
    }
}

void portTrainTick(void)
{
    static s32 logon = -1, drive = -1;
    static s32 frame;
    f32 s;
    if (logon < 0) logon = tpLogOn();
    if (drive < 0) { const char *e = getenv("GE_TRAINV1_DRIVE"); drive = e && e[0] != '0'; }
    if (!s_tpLevel || !s_tpSetupOk || s_tpRomTrain)
    {   /* v4k2: smooth vertices only on Train 007 - never leak into other levels/menus */
        g_portVtxFBase = NULL;
        if (s_tpAlarmOn || g_portAlarmRed != 0.0f || s_tpAlarmSnd != NULL) tpFinaleAlarmStop();
    }
    if ((!s_tpSetupOk && !s_tpRomTrain) || g_CurrentPlayer == NULL || g_CurrentPlayer->prop == NULL) return;
    s = get_room_data_float2();
    frame++;
    tpSfxWatch();
    tpTexLiveTick(frame);
    tpIntroTick();
    tpFogTick();
    tpV4jDump(frame);
    tpV4jTick(frame);
    if (s_tpSetupOk) tpV4nDoorSafe(frame);
    if (s_tpSetupOk) tpV4oFinaleDoor(frame);
    if (!s_tpSetupOk)
    {   /* v4f: ROM train (not the new 007): only looks, intro and music */
        tpMusTestTick(frame);
        tpEscTestTick(frame);
        if (s_tpHeliOk) { tpFlapTick(); tpBeaconTick(); tpFlapSound(); }   /* v4h: heli on every difficulty */
        return;
    }
    tpV4kTick(frame);
    tpFinaleAlarmTick();
    tpNoiseTick();
    tpFlapTick();
    tpBeaconTick();
    tpFlapSound();
    {   /* stills only: GE_TRAINV4D_DOOROPEN=1 starts with door B open */
        static s32 dopen = -1;
        if (dopen < 0) { const char *e = getenv("GE_TRAINV4D_DOOROPEN"); dopen = e && e[0] == '1'; }
        if (dopen == 1 && s_tpLocoStan && s_tpLocoPortal) { s_tpLokWant = s_tpLokOpen = 1.0f; dopen = 2; }
    }
    tpHingeTick();
    tpLokDoorTick();
    if (s_tpDynA != NULL && s_tpDynB != NULL)
    {   /* v4: walkable through the door plane only once the leaf is (mostly) open */
        s32 pass = s_tpLokOpen >= 0.999f || s_tpLokFall >= 1.0f;   /* v4v: or the leaf lies on the floor */
        u16 va = pass ? s_tpDynAV : 0, vb = pass ? s_tpDynBV : 0;   /* v4d: only once the leaf is fully open and clear */
        if (*s_tpDynA != va || *s_tpDynB != vb)
        {
            *s_tpDynA = va; *s_tpDynB = vb;
            if (logon) printf("trainv4: loco door plane %s (f=%d)\n", va ? "passable" : "blocked", frame);
        }
    }
    tpKeyTick(logon, frame);
    tpNatTick(logon, frame);
    tpMusic007Tick(frame);   /* v4af: Train X Extended from the original Train X trigger, 007 only */
    tpMusTestTick(frame);
    tpEscTestTick(frame);
    {   /* test shortcut: GE_TRAINV1_HELITEST=1 raises the heli flag at once */
        static s32 ht = -1;
        if (ht < 0) { const char *e = getenv("GE_TRAINV1_HELITEST"); ht = e && e[0] != '0'; }
        if (ht && frame == 60) objectiveregisters1 |= 0x4;
    }
    if (logon)
    {
        static s32 los = -1, lkf = -1; static f32 lfr = -9;
        DoorRecord *d = (DoorRecord *) objFindByTagId(TP_DOOR_TAG);
        if (d && (d->openstate != los || d->keyflags != lkf || (d->openPosition > lfr + 0.2f || d->openPosition < lfr - 0.2f)))
        {
            printf("trainv1door f=%d os%d kf%x fr%.2f max%.2f fl=%x pos=(%.0f %.0f %.0f)\n", frame, d->openstate, d->keyflags, d->openPosition, d->maxFrac, d->flags, d->prop ? d->prop->pos.f[0] : 0.0f, d->prop ? d->prop->pos.f[1] : 0.0f, d->prop ? d->prop->pos.f[2] : 0.0f);
            los = d->openstate; lkf = d->keyflags; lfr = d->openPosition;
        }
    }
    if (logon && (frame % 30) == 0)
    {
        s32 k;
        static const s32 ids[4] = { 0x45, 0x46, 0x48, 0x47 };
        PropRecord *bp = g_CurrentPlayer->prop;
        printf("trainv1dbg f=%d bond=(%.0f %.0f %.0f) th=%.0f flags=%08x heli=%d t=%.0f timer=%.1f drv=%d",
               frame, bp->pos.f[0] / s, bp->pos.f[1] / s, bp->pos.f[2] / s, g_CurrentPlayer->vv_theta,
               (u32) objectiveregisters1, s_hState, s_hT, countdownTimerGetValue() / 60.0f, s_dState);
        for (k = 0; k < 4; k++)
        {
            ChrRecord *c = tpChr(ids[k]);
            if (c) printf(" c%02x=(%.0f %.0f %.0f d%.1f)", ids[k], c->prop->pos.f[0] / s, c->prop->pos.f[1] / s, c->prop->pos.f[2] / s, c->damage);
            else printf(" c%02x=-", ids[k]);
        }
        {
            DoorRecord *dr = (DoorRecord *) objFindByTagId(TP_DOOR_TAG);
            if (dr) printf(" door=(fr%.2f os%d kf%x ac%d ty%d)", dr->frac, dr->openstate, dr->keyflags, dr->autoCloseFrames, dr->doorType);
            printf(" va=%.1f", g_CurrentPlayer->vv_verta);
        }
        printf("\n");
        fflush(stdout);
    }
    {   /* test only: GE_TRAINV2_LOKTEST=F taps B at frame F (no drive harness);
         * GE_TRAINV2_LOKDOOR=0..1 poses the (normally locked) leaf, for checks */
        static s32 lt = -2;
        if (lt == -2)
        {
            const char *e = getenv("GE_TRAINV2_LOKTEST"), *o = getenv("GE_TRAINV2_LOKDOOR");
            lt = e ? atoi(e) : -1;
            if (o) { s_tpLokWant = s_tpLokOpen = (f32) atof(o); if (s_tpLokOpen < 0 || s_tpLokOpen > 1) s_tpLokWant = s_tpLokOpen = 0; }
        }
        if (lt >= 0 && !drive) g_PortTrainUse = (frame >= lt && frame < lt + 3);
    }
    if (!drive) return;
    if (frame < 30 || !tpFinite(g_CurrentPlayer->vv_theta) || !tpFinite(g_CurrentPlayer->vv_verta))
    {
        if (logon && (frame % 30) == 0) printf("trainv1dbg drive wait th=%g va=%g\n", g_CurrentPlayer->vv_theta, g_CurrentPlayer->vv_verta);
        return;
    }
    g_PortGotoActive = 1;
    g_PortGotoStickX = 0;
    g_PortTrainFire = 0;
    g_PortTrainUse = 0;
    s_dTick++;
    if (s_dState >= 2)
    {   /* stuck in front of a closed door (347 between the cars)? press B once */
        static f32 lx, lz; static s32 still, cool;
        PropRecord *bp = g_CurrentPlayer->prop;
        f32 mx = bp->pos.f[0] - lx, mz = bp->pos.f[2] - lz;
        lx = bp->pos.f[0]; lz = bp->pos.f[2];
        if (cool > 0) cool--;
        if (mx * mx + mz * mz < 1.0f) still++; else still = 0;
        if (still > 20 && cool == 0) { cool = 90; still = 0; }
        if (cool > 84) g_PortTrainUse = 1;
    }
    {   /* v4d walk test (Rudi 21:14 "ich stucke hier fest"): GE_TRAINV4D_WALK=F
         * starts at frame F a scripted walk with GE_TRAINV4D_ROUTE
         *   0: room 54 middle -> door B (B, then keep pushing into the swinging
         *      leaf: must stay blocked until fully open) -> gangway -> cab ->
         *      bulkhead doorway -> vestibule -> both engine-room walkways -> back
         *   1: cab -> gangway: B, wait for the slow swing, walk through -> room 54
         *   2: off-centre / angled approaches through every opening (in and out)
         * Each waypoint has a stuck detector (no 0.5 raw progress in 120 frames
         * = STUCK, test FAILs). Logs: trainv4dwalk lines with pos/room/door. */
        typedef struct { f32 x, z; s32 act; const char *tag; } TpWp;   /* act 1 = door B */
        static const TpWp r0[] = {
            { -2928, -29.5f, 1, "door_B_room54" }, { -2960, -29.5f, 0, "gangway" }, { -2994, -29.5f, 0, "cab" },
            { -3021, -29, 0, "bulkhead_doorway" }, { -3036, -29, 0, "vestibule" }, { -3036, -47.5f, 0, "walkway_L" },
            { -3150, -47.5f, 0, "engine_L" }, { -3036, -47.5f, 0, "vestibule_L" }, { -3036, -12, 0, "vestibule_R" },
            { -3150, -12, 0, "engine_R" }, { -3036, -12, 0, "vestibule_R2" }, { -3021, -29, 0, "bulkhead_back" },
            { -2994, -29.5f, 0, "cab_back" }, { -2960, -29.5f, 0, "gangway_back" }, { -2930, -29.5f, 0, "room54_door" },
            { -2728, -29.5f, 0, "room54_middle" } };
        static const TpWp r1[] = {   /* in, close B behind from the gangway, then the real test from the cab */
            { -2928, -29.5f, 1, "door_B_room54" }, { -2960, -29.5f, 0, "gangway" }, { -2994, -29.5f, 0, "cab" },
            { -2964, -29.5f, 2, "close_B_from_gangway" }, { -2994, -29.5f, 0, "cab_START" },
            { -2964, -29.5f, 1, "door_B_gangway" }, { -2930, -29.5f, 0, "room54_door" }, { -2728, -29.5f, 0, "room54_middle" } };
        static const TpWp r2[] = {
            { -2900, -37, 0, "room54_offc" }, { -2928, -36, 1, "door_B_offc" }, { -2985, -22, 0, "cab_angled" },
            { -3005, -38, 0, "cab_desk_L" }, { -3040, -22, 0, "bulkhead_angled" }, { -3040, -50, 0, "vestibule_L" },
            { -3100, -50, 0, "engine_L" }, { -3040, -50, 0, "vestibule_back" }, { -3005, -20, 0, "bulkhead_angled_back" },
            { -2975, -37, 0, "cab_rear" }, { -2930, -22, 0, "gangway_angled" }, { -2728, -29.5f, 0, "room54_middle" } };
        static const TpWp r3[] = {   /* v4e: tool board, cables, oil drum corner (act 3 = push into the drum 90 frames) */
            { -2877, -50, 0, "toolboard" }, { -2889, -40, 0, "cable_board" }, { -2910, -21, 0, "cable_door" },
            { -2728, -29.5f, 0, "room54_middle" }, { -2592, -38, 0, "cable_drum" }, { -2575, -17, 0, "cable_drum_R" },
            { -2556, -50, 0, "drum_front" }, { -2538, -50, 3, "push_drum_x" }, { -2545, -36, 0, "drum_side" },
            { -2538, -50, 3, "push_drum_z" }, { -2560, -30, 0, "drum_out" }, { -2728, -29.5f, 0, "room54_middle" } };
        static s32 wf = -2, rt, wi, wt, ws, fail, done, push, pmin;
        static f32 best, tOpen;
        const TpWp *R; s32 n;
        if (wf == -2) { wf = tpEnvI("GE_TRAINV4D_WALK"); rt = tpEnvI("GE_TRAINV4D_ROUTE"); if (rt < 0 || rt > 3) rt = 0; }
        if (s_tpFlowWalk > 0 && wf < 0) { wf = s_tpFlowWalk; rt = 0; }
        R = rt == 1 ? r1 : rt == 2 ? r2 : rt == 3 ? r3 : r0;
        n = rt == 1 ? (s32) (sizeof r1 / sizeof r1[0]) : rt == 3 ? (s32) (sizeof r3 / sizeof r3[0]) : rt == 2 ? (s32) (sizeof r2 / sizeof r2[0]) : (s32) (sizeof r0 / sizeof r0[0]);
        if (wf >= 0 && frame >= wf)
        {
            PropRecord *bp = g_CurrentPlayer->prop;
            s32 room = bp->stan ? bp->stan->room : -1;
            f32 px = bp->pos.f[0] / s, pz = bp->pos.f[2] / s;
            if (done) { g_PortGotoStickY = 0; return; }
            wt++;
            if ((frame % 10) == 0)
                printf("trainv4dwalk f=%d route=%d wp=%d(%s) st=%d room=%d pos=(%.1f %.1f %.1f) door=%.3f\n", frame, rt, wi, R[wi].tag, ws,
                       room, px, bp->pos.f[1] / s, pz, s_tpLokOpen);
            if (ws == 0)
            {   /* walking to R[wi] */
                f32 dx = R[wi].x - px, dz = R[wi].z - pz, d = sqrtf(dx * dx + dz * dz);
                if (wt == 1 || d < best - 0.5f) { best = d; wt = 1; }
                if (R[wi].act == 3)
                {   /* v4e drum collision: push into the drum, must stay outside its hole */
                    tpLook(R[wi].x * s, bp->pos.f[1], R[wi].z * s, 4.0f);
                    g_PortGotoStickY = 60;
                    if (px > TP_R54_DRUM_X0 && pz < TP_R54_DRUM_Z1)
                    {
                        printf("trainv4dwalk RESULT route=%d FAIL (inside drum pos=(%.1f %.1f))\n", rt, px, pz); fail = 1; done = 1; return;
                    }
                    if (wt > 90)
                    {
                        printf("trainv4dwalk DRUM %s f=%d pos=(%.1f %.1f) dist=%.1f blocked\n", R[wi].tag, frame, px, pz, d);
                        g_PortGotoStickY = 0; wt = 0;
                        if (++wi >= n) { printf("trainv4dwalk RESULT route=%d PASS (f=%d)\n", rt, frame); done = 1; }
                    }
                    return;
                }
                if (wt > 120)
                {
                    printf("trainv4dwalk STUCK route=%d wp=%d(%s) pos=(%.1f %.1f) room=%d dist=%.1f\n", rt, wi, R[wi].tag, px, pz, room, d);
                    printf("trainv4dwalk RESULT route=%d FAIL\n", rt); fail = 1; done = 1; return;
                }
                {   /* own steering: slow down near the point, door points within 2.5 raw */
                    tpLook(R[wi].x * s, bp->pos.f[1], R[wi].z * s, 4.0f);
                    g_PortGotoStickY = (tpAbs(s_dYaw) < 30.0f) ? (d < 8.0f ? 25 : 60) : 0;
                }
                if (d < (R[wi].act ? 2.5f : 5.0f))
                {
                    g_PortGotoStickY = 0;
                    printf("trainv4dwalk REACHED route=%d wp=%d(%s) f=%d pos=(%.1f %.1f) room=%d\n", rt, wi, R[wi].tag, frame, px, pz, room);
                    if (!strcmp(R[wi].tag, "cab") || !strcmp(R[wi].tag, "bulkhead_doorway") || !strcmp(R[wi].tag, "cab_angled")) tpSnap(frame, R[wi].tag);
                    if ((R[wi].act == 1 && s_tpLokOpen < 0.999f) || (R[wi].act == 2 && s_tpLokOpen > 0.001f)) { ws = 1; wt = 0; push = 0; pmin = 0; }
                    else if (++wi >= n)
                    {
                        printf("trainv4dwalk RESULT route=%d PASS (f=%d)\n", rt, frame); done = 1;
                        if (s_tpFlowWalk > 0)
                            printf("trainv4hflow RESULT mode=%d %s (end doors 0/1 %s, heli wagon + cab walked, f=%d)\n", s_tpFlow,
                                   s_tpFlowShut ? "FAIL" : "PASS", s_tpFlowShut ? "CLOSED" : "stayed open", frame);
                    }
                    else wt = 0;
                }
            }
            else
            {   /* at door B: face it, B once, then wait (route 1/2) or push into the leaf (route 0) */
                f32 side = px > TP_R54_LOK_X ? 1.0f : -1.0f;   /* +1 = room 54 side */
                g_PortGotoStickY = 0;
                if (wt < 40) tpLook((TP_R54_LOK_X + 1) * s, bp->pos.f[1], -29.5f * s, 4.0f);
                g_PortTrainUse = (wt >= 25 && wt < 28);
                if (wt == 28) { tOpen = 0; printf("trainv4dwalk B pressed f=%d door=%.3f\n", frame, s_tpLokOpen); }
                if (wt > 28 && s_tpLokOpen > 0.001f && s_tpLokOpen < 0.999f) tOpen += g_GlobalTimerDelta > 0 ? g_GlobalTimerDelta : 1;
                if (wt > 28 && rt == 0 && s_tpLokOpen < 0.999f)
                {   /* push straight into the swinging leaf */
                    tpLook(-2990.0f * s, bp->pos.f[1], -29.5f * s, 4.0f);
                    g_PortGotoStickY = 60; push++;
                    if (side * (px - TP_R54_LOK_X) < 0.5f) pmin = 1;
                }
                if (wt > 28 && R[wi].act == 2 && s_tpLokOpen <= 0.001f && s_tpLokWant <= 0.001f)
                {
                    printf("trainv4dwalk door closed again f=%d swing=%.0f ticks (%.2f s)\n", frame, tOpen, tOpen / 60.0f);
                    ws = 0; wt = 0; ++wi;
                }
                else if (wt > 28 && R[wi].act == 1 && s_tpLokOpen >= 0.999f)
                {
                    printf("trainv4dwalk door fully open f=%d swing=%.0f ticks (%.2f s)%s\n", frame, tOpen, tOpen / 60.0f,
                           rt == 0 ? (pmin ? " PUSH: PASSED THROUGH THE SWINGING LEAF" : " push: blocked by the leaf until fully open") : "");
                    if (rt == 0 && pmin) { printf("trainv4dwalk RESULT route=%d FAIL (leaf)\n", rt); done = 1; return; }
                    ws = 0; wt = 0;
                    if (++wi >= n) { printf("trainv4dwalk RESULT route=%d PASS (f=%d)\n", rt, frame); done = 1; }
                }
                if (wt > 600) { printf("trainv4dwalk RESULT route=%d FAIL (door did not open)\n", rt); done = 1; }
            }
            return;
        }
    }
    {   /* v3c test: wander off while she hacks, come back after */
        static s32 wf = -2; static f32 wx, wz;
        if (wf == -2)
        {
            const char *e = getenv("GE_TRAINV3C_WANDERXZ");
            wf = tpEnvI("GE_TRAINV3C_WANDER");
            wx = -2254.0f; wz = 43.0f;
            if (e) sscanf(e, "%f,%f", &wx, &wz);
        }
        static s32 tf = -2, tback;
        if (tf == -2) tf = tpEnvI("GE_TRAINV3C_TELE53");
        if (wf >= 0 && frame >= wf && s_tpWander == 0) { s_tpWander = 1; printf("trainv3c: test: Bond wanders to (%.0f %.0f)\n", wx, wz); }
        if (tf >= 0 && frame >= tf && s_tpWander == 0)
        {
            s_tpWander = 3; tback = 0;
            tpTeleBond(98);
            printf("trainv3c: test: Bond put into room %d (pad 98, Natalya's follow trigger)\n", g_CurrentPlayer->prop->stan ? (s32) g_CurrentPlayer->prop->stan->room : -1);
        }
        if (s_tpWander == 1)
        {
            if (objectiveregisters1 & 0x30000) { s_tpWander = 2; printf("trainv3c: test: hack done, Bond returns to the plan\n"); }
            else
            {   /* arrived: keep an eye on her (test stills) */
                ChrRecord *nc = chrFindByLiteralId(0x46);
                if (tpWalk(wx, wz, s) && nc && nc->prop) tpLook(nc->prop->pos.f[0], nc->prop->pos.f[1] + 20.0f * s, nc->prop->pos.f[2], 4.0f);
                return;
            }
        }
        if (s_tpWander == 3)
        {   /* stay in room 53 until the hack is done and a bit beyond (she
             * should follow then, as in the ROM), then back to the car */
            g_PortGotoStickY = 0;
            if (objectiveregisters1 & 0x30000) tback++;
            if (tback > 600) { s_tpWander = 2; tpTeleBond(83); printf("trainv3c: test: Bond back at pad 83\n"); }
            else return;
        }
    }
    {   /* v4h realistic flow test (Rudi: "die Jalousien bleiben unten"):
         * GE_TRAINV4H_FLOW=1 Ourumov shot first, 2 Bond just watches the talk
         * until its timer runs out, 3 Xenia shot first. Bond comes in at the
         * car entrance (pad 0x5e, room 51) like a player, not next to
         * Trevelyan (the old harness always gave the 0x200 flow). Then the
         * normal harness: fight, key, 348, heli, room 54, cab (route 0). The
         * end doors 0/1 (the shutters) must never close. */
        static s32 fs, ft;
        if (s_tpFlow == -2) s_tpFlow = tpEnvI("GE_TRAINV4H_FLOW");
        if (s_tpFlow > 0)
        {
            s32 k;
            for (k = 0; k < 2; k++)
            {
                DoorRecord *d = (DoorRecord *) objFindByTagId(k);
                if (d && (d->openstate == DOORSTATE_CLOSING || d->openPosition < 0.5f) && !(s_tpFlowShut & (1 << k)))
                { s_tpFlowShut |= 1 << k; printf("trainv4hflow SHUTTER: end door %d closing f=%d (os%d fr%.2f)\n", k, frame, d->openstate, d->openPosition); }
            }
        }
        if (s_tpFlow > 0 && fs < 2)
        {
            u32 bit = s_tpFlow == 1 ? 0x100 : s_tpFlow == 3 ? 0x400 : 0x800;
            ChrRecord *t = tpChr(s_tpFlow == 1 ? 0x47 : s_tpFlow == 3 ? 0x48 : 0x45);
            ft++;
            g_PortGotoStickY = 0;
            if (fs == 0)
            {
                tpTeleBond(0x5e); fs = 1; ft = 0;
                printf("trainv4hflow mode=%d start f=%d Bond at pad 0x5e room %d\n", s_tpFlow, frame, g_CurrentPlayer->prop->stan ? (s32) g_CurrentPlayer->prop->stan->room : -1);
                return;
            }
            if (s_tpFlow != 2 && fs == 1 && ft < 400 && !tpWalk(-2290.0f, s_tpFlow == 1 ? -12.0f : -40.0f, s))
                return;   /* step to the side first: Ourumov holds Natalya as a shield */
            if (t != NULL)
            {
                ChrRecord *nat = tpChr(0x46);
                PropRecord *bp = g_CurrentPlayer->prop;
                s32 clear = 1;
                /* head height (Natalya is the shorter one in front of him) */
                tpLook(t->prop->pos.f[0], t->prop->pos.f[1] + (s_tpFlow == 1 ? 9.5f * s : 30.0f), t->prop->pos.f[2], 3.0f);
                if (nat != NULL)
                {
                    f32 nx = nat->prop->pos.f[0] - bp->pos.f[0], nz = nat->prop->pos.f[2] - bp->pos.f[2];
                    f32 tx = t->prop->pos.f[0] - bp->pos.f[0], tz = t->prop->pos.f[2] - bp->pos.f[2];
                    f32 an = tpAngWrap((atan2f(nx, nz) - atan2f(tx, tz)) * 57.29578f);
                    if (tpAbs(an) < 5.0f && nx * nx + nz * nz < (tx * tx + tz * tz) * 1.2f) clear = 0;
                }
                if (s_tpFlow != 2 && ft > 60 && clear) g_PortTrainFire = (tpAbs(s_dYaw) < 3.0f && (ft % 40) < 6);
                if (s_tpFlow != 2 && ft > 150 && !clear && (ft % 60) == 0) printf("trainv4hflow Natalya in the line of fire f=%d\n", frame);
            }
            if ((objectiveregisters1 & bit) || ft > 3600)
            {
                fs = 2; s_dTick = 0;
                printf("trainv4hflow mode=%d trigger f=%d flags=%08x (0x200 %s) c47 %s\n", s_tpFlow, frame, (u32) objectiveregisters1,
                       (objectiveregisters1 & 0x200) ? "SET" : "not set", tpChr(0x47) ? "alive" : "gone");
            }
            return;
        }
    }
    switch (s_dState)
    {
    case 0: /* fight: aim at whichever of Xenia/Trevelyan is still around */
    {
        ChrRecord *t = NULL;
        if (!(objectiveregisters1 & 0x2)) t = tpChr(0x48);
        if (t == NULL && !(objectiveregisters1 & 0x1)) t = tpChr(0x45);
        if (s_dTick == 1)
        {   /* test shortcut: the run spawns past the car's guards, drop them */
            s32 k;
            for (k = 0; k < g_NumChrSlots; k++)
            {
                ChrRecord *c = &g_ChrSlots[k];
                if (c->prop != NULL && c->chrnum != 0x45 && c->chrnum != 0x46 && c->chrnum != 0x48 && !(s_tpFlow > 0 && c->chrnum == 0x47))
                    c->hidden |= CHRHIDDEN_REMOVE;
            }
        }
        if (t != NULL)
        {
            ChrRecord *nat = tpChr(0x46);
            s32 clear = 1;
            tpLook(t->prop->pos.f[0], t->prop->pos.f[1] + 30.0f, t->prop->pos.f[2], 3.0f);
            if (nat != NULL)
            {   /* never fire with Natalya near the line of fire */
                PropRecord *bp = g_CurrentPlayer->prop;
                f32 nx = nat->prop->pos.f[0] - bp->pos.f[0], nz = nat->prop->pos.f[2] - bp->pos.f[2];
                f32 tx = t->prop->pos.f[0] - bp->pos.f[0], tz = t->prop->pos.f[2] - bp->pos.f[2];
                f32 a = tpAngWrap((atan2f(nx, nz) - atan2f(tx, tz)) * 57.29578f);
                if (tpAbs(a) < 15.0f && nx * nx + nz * nz < (tx * tx + tz * tz) * 1.2f) clear = 0;
            }
            if (!clear && s_dTick > 60) g_PortGotoStickX = 50; /* side-step out of her line */
            if ((objectiveregisters1 & 0x800) && s_dTick > 90 && clear)
                g_PortTrainFire = (tpAbs(s_dYaw) < 3.0f && (s_dTick % 40) < 6);
        }
        else if ((objectiveregisters1 & 0x3) == 0x3) { s_dState = 1; s_dTick = 0; }
        break;
    }
    case 1: /* wait for Natalya's hack (door 348 opens); v3b: first look at
             * Trevelyan's dropped key on the floor */
        if (s_tpKeyState == 1 && s_tpKey != NULL && s_tpKey->prop != NULL && s_dTick <= 100)
        {
            tpLook(s_tpKey->prop->pos.f[0], s_tpKey->prop->pos.f[1], s_tpKey->prop->pos.f[2], 2.0f);
            if (s_dTick == 80) tpSnap(s_dTick, "keyfloor_look");
            break;
        }
        tpLook(-2503.0f * s, g_CurrentPlayer->prop->pos.f[1], -23.0f * s, 2.0f);
        if (objectiveregisters1 & 0x4) { s_dState = 2; s_dTick = 0; }
        break;
    case 2: /* to the door (v3b: pick up the heli wagon key on the way) */
        if (s_tpKeyState == 1 && s_tpKey != NULL && s_tpKey->prop != NULL && s_dTick < 900)
        {
            PropRecord *kp = s_tpKey->prop, *bp = g_CurrentPlayer->prop;
            f32 tx = kp->pos.f[0], tz = kp->pos.f[2];
            f32 dx, dz;
            /* along the aisle first (seats/desk in between), then sideways to it */
            if (tpAbs(tx - bp->pos.f[0]) > 12.0f * s && tpAbs(tz - bp->pos.f[2]) > 6.0f * s) tz = -26.0f * s;
            dx = tx - bp->pos.f[0]; dz = tz - bp->pos.f[2];
            tpLook(tx, bp->pos.f[1], tz, 4.0f);
            g_PortGotoStickY = (tpAbs(s_dYaw) < 30.0f) ? (dx * dx + dz * dz < 400.0f * s * s ? 30 : 60) : 0;
            break;
        }
        if (s_tpFlow > 0)
        {   /* v4h stills: end door 1 (51->52) passed, then the open 348 */
            static s32 sn;
            f32 bx = g_CurrentPlayer->prop->pos.f[0] / s;
            if (sn == 0 && bx < -2340.0f) { sn = 1; tpSnap(frame, "flow_enddoor1_open"); }
            if (sn == 1 && bx < -2430.0f) { sn = 2; tpSnap(frame, "flow_room52_to_348"); }
        }
        if (tpRoute(s_tpIn, 4, s)) { s_dState = 3; s_dTick = 0; s_dWp = 0; if (s_tpFlow > 0) printf("trainv4hflow at door 348 f=%d room %d\n", frame, g_CurrentPlayer->prop->stan ? (s32) g_CurrentPlayer->prop->stan->room : -1); }
        break;
    case 3: /* step into the doorway, watch the heli */
        if (s_tpFlow > 0 && (s_dTick == 20 || s_dTick == 200)) tpSnap(frame, "flow_door348_open");
        /* walk slowly up the gangway while it lifts (heli is straight ahead) */
        g_PortGotoStickY = (g_CurrentPlayer->prop->pos.f[0] > -2595.0f * s) ? 60 : 0;
        if (s_tpHeli) tpLook(s_tpHeli->runtime_pos.f[0], s_tpHeli->runtime_pos.f[1], s_tpHeli->runtime_pos.f[2], 1.5f);
        { f32 pm = (g_CurrentPlayer->prop->pos.f[0] > -2585.0f * s) ? 6.0f : 45.0f; if (g_CurrentPlayer->vv_verta > pm) g_CurrentPlayer->vv_verta = pm; }
        if (s_hState == 2) { if (++s_dWait > 60) { s_dState = 4; s_dTick = 0; } }
        /* v4i TEST ONLY: GE_TRAINV4I_LOCO=1 goes straight on to the loco cab
         * (take-off by "Bond in the loco" before the 30 s mark) */
        if (getenv("GE_TRAINV4I_LOCO") && s_dTick > 20) { s_dState = 4; s_dTick = 0; }
        break;
    case 4: /* walk in and look around the empty car */
        if (tpWalk(-2700.0f, -28.0f, s)) { s_dState = 5; s_dTick = 0; s_dWp = 0; }
        break;
    case 5:
        if (s_tpFlow > 0 && (s_dTick == 1 || s_dTick == 120)) tpSnap(frame, "flow_heliwagon_inside");
        g_CurrentPlayer->vv_theta = tpAng360(g_CurrentPlayer->vv_theta + 1.5f);
        g_CurrentPlayer->vv_verta *= 0.95f;
        if (s_dTick > (getenv("GE_TRAINV4I_LOCO") ? 30 : 240)) { s_dState = 6; s_dTick = 0; if (s_tpFlow > 0 || getenv("GE_TRAINV4I_LOCO")) { s_dState = 7; s_tpFlowWalk = frame + 1; printf("trainv4hflow room 54 reached f=%d -> door B + cab (route 0)\n", frame); } }
        break;
    case 6: /* back out */
        if (tpRoute(s_tpOut, 5, s)) s_dState = 7;
        break;
    default:
        break;
    }
}


/* ================================================= v4v: C-S rank (Train) ==
 * front.c mission-complete screen. 100 points:
 *   time      40  (<= target 40, <= 1.5x 30, <= 2x 20, <= 3x 10)
 *   accuracy  30  (>= 70% 30, >= 50% 22, >= 35% 15, >= 20% 8)
 *   head hits 15  (>= 40% of body hits 15, >= 25% 10, >= 10% 5)
 *   stealth   15  (no noise alert 15, only a wagon alert 7, train alert 0)
 * S >= 85, A >= 70, B >= 50, else C. Target = the stage's target time, or
 * 5:25 (Train's cheat time) when the stage has none. */
s32 portTrainRank(s32 secs, s32 target, f32 acc, s32 heads, s32 hits, char *out)
{
    s32 p = 0, pt, pa, ph, ps;
    f32 hr = hits > 0 ? (f32) heads / (f32) hits : 0.0f;
    if (target <= 0) target = 325;
    pt = secs <= target ? 40 : secs * 2 <= target * 3 ? 30 : secs <= target * 2 ? 20 : secs <= target * 3 ? 10 : 0;
    pa = acc >= 70.0f ? 30 : acc >= 50.0f ? 22 : acc >= 35.0f ? 15 : acc >= 20.0f ? 8 : 0;
    ph = hr >= 0.40f ? 15 : hr >= 0.25f ? 10 : hr >= 0.10f ? 5 : 0;
    ps = s_tpNzMax == 0 ? 15 : s_tpNzMax == 1 ? 7 : 0;
    p = pt + pa + ph + ps;
    out[0] = p >= 85 ? 'S' : p >= 70 ? 'A' : p >= 50 ? 'B' : 'C';
    out[1] = '\n'; out[2] = '\0';
    {
        static s32 logged = -1;
        if (logged != p * 10000 + secs) { logged = p * 10000 + secs;
            printf("trainv4v: rank %c = %d (time %d/%d s:%d acc %.1f:%d head %d/%d:%d noise %d:%d)\n", out[0], p, secs, target, pt, acc, pa, heads, hits, ph, s_tpNzMax, ps); }
    }
    return p;
}
