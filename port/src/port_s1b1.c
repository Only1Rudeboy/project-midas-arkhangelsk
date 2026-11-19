/* s1b1: "SurBunk" - Surface 1 and Bunker 1 played as one mission.
 *
 * A Mission Select entry of its own ("SurBunk", the fifth row next to
 * Bunker 3) starts stock Surface 1. Everything there stays stock except the exit:
 * when Bond drops into the vent shaft (Surface's exit list 0x1009 is held and
 * re-implemented here, without the control lock / fade / outro), objective
 * "drop into the shaft" (flag 0x8000) completes exactly as stock; with every
 * objective complete Surface's completion is recorded like the stock debrief does,
 * and while Bond is still falling the stage changes to stock Bunker 1 (the
 * port_egg19.c path: bossSetLoadedStage). Bunker 1 starts without its intro, with
 * Bond in the air inside its own vent shaft (room 28) above the start corridor
 * (room 29): same height above the floor, same fall speed, same view angles, the
 * same relative x/z in the shaft. He lands in the corridor next to the stock spawn;
 * from then on Bunker 1 is stock (objectives, guards, doors, alarms, loadout).
 * Surface's music keeps playing through the load; when Bond lands, Bunker 1's
 * music starts (the stock stage-load music init).
 *
 * With objectives missing, the stock list takes over again (control lock, fade,
 * mission failed) - exactly stock. The stock Surface / Bunker entries are untouched:
 * nothing here is active unless the stage was started from our entry.
 *
 * Hooks:
 *   chrai.c ai()             portS1B1AiHold        Surface exit list
 *   lv.c tick                portS1B1Tick          the stage change, the landing
 *   lv.c unload / mp_music.c portS1B1KeepMusic     Surface's music through the load
 *   bondview_r.c intro       portS1B1StartPad      no intro cinema / swirl
 *   bondview_r.c spawn       portS1B1Spawn         Bond in the air in the shaft
 *   prop.c proplvreset2      portS1B1Setup         every stage load
 *   front.c                  menu entry / briefing / debrief helpers
 *   language.c               portS1B1Lang          the entry name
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
#include "game/player.h"
#include "game/bondview.h"
#include "game/chrai.h"
#include "game/chraction.h"
#include "game/bgfog.h"
#include "game/gun.h"
#include "game/bondinv.h"
#include "game/propobj.h"
#include "game/loadobjectmodel.h"
#include "game/objective_status.h"
#include "game/matrixmath.h"
#include "game/model.h"
#include "port_s1b1probe.h"

#define S1 "s1b1"
extern void *memset(void *, int, size_t);
extern void *memcpy(void *, const void *, size_t);
extern void *memmove(void *, const void *, size_t);

extern s32 lvlGetCurrentStageToLoad(void);
extern s32 getPlayerCount(void);
extern f32 get_room_data_float2(void);
extern s32 g_ClockTimer;
extern struct player *g_CurrentPlayer;
extern stagesetup g_CurrentSetup;
extern s32 g_MainStageNum;
extern s32 selected_stage;
extern s32 briefingpage;
extern void bossSetLoadedStage(LEVELID stage);
extern bool objectiveIsAllComplete(void);
extern DIFFICULTY lvlGetSelectedDifficulty(void);
extern void end_of_mission_briefing(void);
extern s32 get_is_ramrom_flag(void);
extern void sub_GAME_7F0C11FC(s32 stagenum);
extern s32 g_musicXTrack1CurrentTrackNum;
extern char stringbuffer_lowerleft[5][0x65];   /* the bottom HUD message lines (bondview2.c) */
extern s32 status_bar_text_buffer_index, display_statusbar;
extern char stringbuffer_top[2][0x97];          /* the top HUD message (hudmsgTopShow, LEFTOVERDEBUG buffers) */
extern s32 upper_text_buffer_index, display_upper_text_window, upper_text_window_timer;
extern enum CAMERAMODE g_CameraMode;
extern void currentPlayerSetFadeColour(s32 r, s32 g, s32 b, f32 frac);
extern void currentPlayerSetFadeFrac(f32 maxfadetime, f32 frac);
struct mission_folder_setup { void *string_ptr; u16 folder_text_preset; u16 icon_text_preset; s32 stage_id; s32 unknown; s32 type; s32 mission_num; void *briefing_name_ptr; };
extern struct mission_folder_setup mission_folder_setup_entries[];

#define S1B1_TEXT_MENU 0x3F1        /* LTITLE slot: "SurBunk" (0x3F0 = Bunker 3) */
#define S1B1_EXIT_LIST 0x1009       /* Surface: ai_44, the vent shaft exit */
#define S1B1_EXIT_PAD 46            /* Surface: the pad above the shaft */
#define S1B1_EXIT_FLAG 0x8000       /* Surface: objective 4 "drop into the shaft" */
#define S1B1_LOCK_Y 300.0f          /* stock: Bond's eye below this in the pad's room starts the exit */
#define S1B1_DROP_Y 0.0f            /* stock: ... and the objective completes below this (or after 3 s) */
#define S1B1_DROP_TICKS 180         /* stock local timer: 3 s */
#define S1B1_HAND_H 700.0f          /* live: Bond's feet this high above Surface's shaft floor -> Bunker */
#define S1B1_STUCK_TICKS 300        /* objective done, Bond standing above the hand-over height: 5 s */
#define S1B1_MUSIC_FAILSAFE 600     /* Bunker: music switches after 10 s even without a landing */

/* geometry, authored (BG) units; checked against the live setup pads at load */
static const f32 kSurfPad[3] = { 3100.0f, 152.0f, -2475.0f };   /* pad 46 "p912c2" */
static const f32 kSurfFloor = -673.0f;                           /* shaft bottom tiles 92 / 93 (room 34) */
static const f32 kSurfCol[4] = { 3100.5f, -2472.5f, 48.5f, 62.5f };   /* shaft column: centre x/z, half x/z */
#define S1B1_BUNK_PAD 102                                        /* Bunker 1 stock spawn "p120d2" */
static const f32 kBunkPad[3] = { -745.0f, 238.0f, 1232.0f };
static const f32 kBunkFloor = 93.0f;                              /* corridor room 29 */
static const f32 kBunkTop = 590.0f;                               /* vent shaft room 28 top */
static const f32 kBunkCol[4] = { -748.5f, 1250.0f, 18.0f, 95.0f };   /* corridor x -779..-718, z 1127..1373, minus Bond's radius */
/* The two vent shafts are the same model: Bunker 1's (rooms 28 / 29 / 25) is Surface's (rooms 33 / 34 / 35)
 * turned 180 degrees and scaled (live units 0.5258; vertex fit over 264 shared vertices, residual <= 1.2 authored).
 * Bunker(authored) = kShB + kShK * R180 * (Surface(authored) - kShS). Surface's shaft floor (-673) maps onto Bunker's
 * corridor floor (93), Surface's hatch rim onto Bunker's shaft cap (590). Bond's eye is carried over through this map,
 * so the picture at the stage change is the same; his fall speed scales with the shaft. */
static const f32 kShS[3] = { 3097.405f, -445.667f, -2480.148f };
static const f32 kShB[3] = { -746.765f, 234.356f, 1250.845f };
#define kShK 0.623999f              /* authored -> authored */
#define kShKLive 0.525817f          /* live -> live (kShK * Bunker scale / Surface scale) */

enum { S_OFF = 0, S_WAIT, S_LOCKZONE, S_DROPPED, S_GONE, S_RELEASED };

static struct {
    s32 menuPicked;   /* the stage was started from our entry */
    /* Surface */
    s32 surf, phase, timer, stuck;
    void *list;
    /* the hand-over */
    s32 pending, keepMusic;
    f32 h, vy, nx, nz, theta, verta;
    char hud[5][0x65]; s32 hudIdx, hudN, hudCnt;
    char top[2][0x97]; s32 topIdx, topN, topCnt;   /* the bottom HUD message ("objective D completed") runs on */
    f32 eyeh;         /* Bond's eye height (live) at the hand-over: not set yet at Bunker's spawn */
    f32 eye[3];       /* Bond's eye mapped into Bunker's shaft (Bunker authored units) */
    /* v4: Surface's vent grate (tag 5) at the hand-over */
    s32 gState;       /* S1B1_GRATE_CLOSED / _FALLING / _DOWN (none = still in its frame) */
    f32 gPos[3];      /* Surface authored */
    f32 gVy;          /* Surface live units / tick (falling) */
    f32 gRot[3][3];   /* unit rotation (Surface) */
    f32 gScale;       /* model scale (Surface live) */
    f32 gSurfSc;      /* Surface's level scale */
    /* Bunker */
    s32 bunk, bunkerPart, landed, musicTicks, spawnOk, unfaded;
    f32 spawnFeet;
} S;

static s32 s_doorShades, s_grateVtx;   /* polish counters (harness) */
static s32 s1Solo(void) { return getPlayerCount() == 1 && !get_is_ramrom_flag(); }
static f32 clampf(f32 v, f32 lo, f32 hi) { return v < lo ? lo : v > hi ? hi : v; }

s32 portS1B1MenuEntry(void)
{
    for (s32 i = 0; mission_folder_setup_entries[i].folder_text_preset && i < 256; i++)
        if (mission_folder_setup_entries[i].folder_text_preset == getStringID(LTITLE, S1B1_TEXT_MENU)) return i;
    return -1;
}
static s32 s1StockEntry(s32 stage)
{
    for (s32 i = 0; mission_folder_setup_entries[i].folder_text_preset && i < 256; i++)
        if (mission_folder_setup_entries[i].stage_id == stage && mission_folder_setup_entries[i].type == MISSION_PART) return i;
    return -1;
}
/* our entry is the one the menus / the current run use */
s32 portS1B1EntrySelected(void) { s32 e = portS1B1MenuEntry(); return e >= 0 && briefingpage == e; }

/* ---------------------------------------------------------------- one mission: the combined objective list
 * SurBunk has ONE objective list: Surface 1's four (a-d at 007) then Bunker 1's five, stock English texts and
 * difficulties, lettered a, b, c ... over the ones of the chosen difficulty (the stock rule). The stages keep
 * their own objective records; this layer maps the combined index onto them:
 *   Surface part: 0..3 = Surface's live objectives, 4..8 = Bunker's (open: not reached yet)
 *   Bunker part:  0..3 = Surface's statuses frozen at the hand-over, 4..8 = Bunker's live objectives
 * The briefing / debrief (front.c, the loaded briefing copy), the watch, the HUD messages, the AI's
 * objective checks and the mission end (objectiveIsAllComplete) all read it. */
#define S1B1_NOBJ 9
#define S1B1_NSURF 4
#define S1B1_TEXT_OBJ 0x3E0         /* LTITLE 0x3E0..0x3E8: objective texts; 0x3E9..0x3EC: briefing pages */
#define S1B1_TEXT_PAGE 0x3E9
/* generated from assets/obseg/text/LsevxE.c (Surface 1) and LsevE.c (Bunker 1): the stock English texts */
static const struct { const char *text; s8 diff; s8 part; } kS1B1Obj[S1B1_NOBJ] = {
    { "Power down communications dish\n", DIFFICULTY_AGENT, 0 },
    { "Obtain safe key\n", DIFFICULTY_SECRET, 0 },
    { "Steal building plans\n", DIFFICULTY_SECRET, 0 },
    { "Enter base via ventilation tower\n", DIFFICULTY_AGENT, 0 },
    { "Disrupt all surveillance equipment\n", DIFFICULTY_SECRET, 1 },
    { "Copy Goldeneye key and leave original\n", DIFFICULTY_AGENT, 1 },
    { "Get personnel to activate computer\n", DIFFICULTY_00, 1 },
    { "Download data from computer\n", DIFFICULTY_00, 1 },
    { "Photograph main video screen\n", DIFFICULTY_AGENT, 1 },
};
static const char *const kS1B1Page[4] = {
    "A spy satellite has detected increased levels of activity at an old observatory complex near Severnaya (62.08n, 102.58e) in Russia.\n\nOther sources have confirmed the shipment of a large amount of computer hardware to that location, and an influx of skilled personnel.\n",
    "It might be coincidence that there is a new head of the Soviet Space Weapons Division, your old friend General Ourumov, or it might not. Penetrate the base and find out what is going on. Building plans for the underground section would be ideal. They're unlikely to be just lying around so look for a safe - there's bound to be someone you can borrow a key from.\n\n"
    "007, I want you to infiltrate this base and find out what the devil's going on there. The satellite photographs reveal that there has been recent underground excavation. We'd like to know the exact nature and planned extent of the workings.\n\nBy the way, this is a covert operation. You may have to neutralize the security, but try not to be too obvious about it.\n",
    "I've looked over the recon photographs and I advise you to stay clear of the main bunker entrance by the helipad. However, there seems to be a ventilation tower nearby which would make an excellent spot for a covert entry.\nYou ought to power down the comms dish too, no point in letting them tell the whole of Russia you've dropped in.\n\n"
    "You'll be doing some computer hacking on this mission, 007. I know you'd rather be cracking open a bottle of bubbly than cracking passwords, so I've taken the liberty of putting together a little gadget which will do the hard work for you. If you attach the data thief to their mainframe it should override any computer security measures and download the information we require.\n",
    "It's cold in Siberia, James.\n\nMake sure you wrap up warm and take care to protect your extremities.\n\n"
    "Underground in Siberia, James? Some of us don't get further than the Northern Line.\n",
};

static const char *s1Folder(s32 k);
static s32 s_surfFrozen[S1B1_NSURF];          /* Surface's statuses at the hand-over */
static OBJECTIVESTATUS s_objCache[OBJECTIVES_MAX];   /* the HUD's last shown combined statuses */
static s32 s_testBunkerForce = -1;            /* harness: Bunker objectives forced complete (bit mask), -1 off */
/* 1 Surface part, 2 Bunker part, 0 stock */
extern s32 portSurbunkNativeLive(void);
/* native: the merged list's statuses of the last live tick, for the debrief after the stage (its setup memory is gone) */
static s32 s_natSession;
static OBJECTIVESTATUS s_natFinal[OBJECTIVES_MAX];
static s32 s1ObjMode(void)
{
    if (portSurbunkNativeLive() && lvlGetCurrentStageToLoad() == LEVELID_SURFACE) return 3;   /* native: one merged objective list */
    if (s_natSession && portS1B1EntrySelected()) return 4;                                     /* native, after the stage: frozen */
    if (S.surf) return 1;
    if (S.bunkerPart && portS1B1EntrySelected()) return 2;
    return 0;
}
s32 portS1B1ObjMode(void) { return s1ObjMode(); }
const char *portS1B1Lang(s32 slot)
{
    if (slot == (s32)getStringID(LTITLE, S1B1_TEXT_MENU)) return "SurBunk\n";   /* English in every language */
    if (slot >= (s32)getStringID(LTITLE, S1B1_TEXT_OBJ) && slot < (s32)getStringID(LTITLE, S1B1_TEXT_OBJ + S1B1_NOBJ))
        return kS1B1Obj[slot - (s32)getStringID(LTITLE, S1B1_TEXT_OBJ)].text;
    if (slot >= (s32)getStringID(LTITLE, S1B1_TEXT_PAGE) && slot < (s32)getStringID(LTITLE, S1B1_TEXT_PAGE + 4))
        return s1Folder(slot - (s32)getStringID(LTITLE, S1B1_TEXT_PAGE));
    return NULL;
}
/* front.c portB3DrawRow5: SurBunk's Mission Select photo - 68x44 G_IM_FMT_I 8-bit like the stock MP stage photos (rows
 * of 72 bytes as they lie in the texture pool), made from one box screenshot (port/tools/surbunk/make_sentry_photo.py: v4, the
 * tunnel's ceiling sentry gun above the stairs, views run box_2026-11-17_17-3x, src_sentry.png). Compiled in, no ROM data touched: texSelect
 * takes an entry whose index is the pixels' address (16-byte header before it, texture number 0xffff = in no pool, so
 * the entry's own format / size is used). Flags / level as the stock photo's entry. */
static const u8 s_s1b1Photo[] __attribute__((aligned(16))) = {
#include "s1b1_photo.inc"
};
static struct sImageTableEntry s_s1b1PhotoEntry;
struct sImageTableEntry *portS1B1Photo(const struct sImageTableEntry *like)
{
    if (!like || sizeof s_s1b1Photo != 16 + 72 * 44) return NULL;
    s_s1b1PhotoEntry = *like;
    s_s1b1PhotoEntry.index = (u32)(uintptr_t)(s_s1b1Photo + 16);
    s_s1b1PhotoEntry.width = 0x44; s_s1b1PhotoEntry.height = 0x2C;
    s_s1b1PhotoEntry.format = G_IM_FMT_I; s_s1b1PhotoEntry.depth = G_IM_SIZ_8b; s_s1b1PhotoEntry.level = 0;
    return &s_s1b1PhotoEntry;
}
/* s1b1 v4: SurBunk's dossier photo (the briefing title page, Rudi: the same sentry corridor picture as Mission Select).
 * The folder model (PwalletbondZ) shows the photo of mission_num + 0x16 = Bunker 1's, two ROM textures 2564 IMAGE_BUNKERI_U (upper) and
 * 2565 IMAGE_BUNKERI_L (lower half). tex.c texLoadFromGdl reports where it wrote their image commands (G_SETTIMG); while our entry's
 * briefing is up the commands point at our own copy of the picture (same size and format, compiled in: 124x124 4-bit
 * levels s1b1_brief.inc from the same sentry shot, make_sentry_photo.py), otherwise back at the ROM's. Different addresses = different renderer cache entries.
 * Nothing in the ROM data is touched. GE_S1B1BRIEFPHOTO=0 off. */
#include "game/image.h"
extern void portConLogf(const char *fmt, ...);
/* the picture inside the stock white frame (2 texels on every side), display order (row 0 = top), 4-bit levels 0..15
 * already dithered offline (port/tools/surbunk/make_sentry_photo.py); the two ROM halves are stored bottom-up */
#define S1B1_PH_IN 124
static const u8 s_s1b1Brief[S1B1_PH_IN * S1B1_PH_IN] = {
#include "s1b1_brief.inc"
};
#define S1B1_PH_CMDS 8
static struct { s32 num; u8 *stock; u8 *mine; s32 w, h, fmt, siz, line, bytes; Gfx *cmd[S1B1_PH_CMDS]; s32 ncmd; s32 bad; } s_ph[2] = { { 2564 }, { 2565 } };
static void phBuild(s32 k)
{   /* our picture in the ROM texture's own layout (linear rows of `line` bytes on PC); the frame keeps the ROM's texels */
    s32 x, y;
    u8 *raw, *d;
    if (s_ph[k].fmt != G_IM_FMT_I || s_ph[k].siz != G_IM_SIZ_4b || s_ph[k].w != 128 || s_ph[k].h != 64)
    {
        s_ph[k].bad = 1;
        portConLogf("s1b1: dossier photo: texture %d is %dx%d format %d/%d, not the expected 128x64 I4 - stock photo stays\n",
                    s_ph[k].num, s_ph[k].w, s_ph[k].h, s_ph[k].fmt, s_ph[k].siz);
        return;
    }
    raw = (u8 *)malloc((size_t)s_ph[k].bytes + 16);
    if (!raw) { s_ph[k].bad = 1; return; }
    d = (u8 *)(((uintptr_t)raw + 15) & ~(uintptr_t)15);
    memcpy(d, s_ph[k].stock, (size_t)s_ph[k].bytes);
    for (y = 0; y < 64; y++)
    {
        s32 dy = k == 0 ? 63 - y : 127 - y;        /* display row of texture row y */
        s32 sy = dy - 2;
        u8 *row = d + (size_t)y * s_ph[k].line;
        if (sy < 0 || sy >= S1B1_PH_IN) continue;  /* the frame's top / bottom rows */
        for (x = 2; x < 126; x++)
        {
            u8 n = s_s1b1Brief[sy * S1B1_PH_IN + (x - 2)] & 15;
            if (x & 1) row[x >> 1] = (u8)((row[x >> 1] & 0xF0) | n); else row[x >> 1] = (u8)((row[x >> 1] & 0x0F) | (n << 4));
        }
    }
    s_ph[k].mine = d;
}
void portS1B1TexEmitted(s32 texnum, struct tex *tex, Gfx *from, Gfx *to)
{
    s32 k = texnum == 2564 ? 0 : texnum == 2565 ? 1 : -1;
    Gfx *g;
    static s32 dbg = -1;
    if (dbg < 0) dbg = getenv("GE_S1B1TEXLOG") != NULL;
    if (dbg && (texnum == 2564 || texnum == 2565)) portConLogf("s1b1: texlog %d tex %p\n", texnum, (void *)tex);
    if (k < 0 || tex == NULL || tex->data == NULL) return;
    if (s_ph[k].stock != tex->data)
    {   /* a new pool copy (the folder model was reloaded): forget the old commands */
        s32 bits = tex->depth == G_IM_SIZ_4b ? 4 : tex->depth == G_IM_SIZ_8b ? 8 : tex->depth == G_IM_SIZ_16b ? 16 : 32;
        s_ph[k].stock = tex->data; s_ph[k].ncmd = 0;
        if (s_ph[k].w != tex->width || s_ph[k].h != tex->height || s_ph[k].fmt != tex->gbiformat || s_ph[k].siz != tex->depth)
        {
            s_ph[k].w = tex->width; s_ph[k].h = tex->height; s_ph[k].fmt = tex->gbiformat; s_ph[k].siz = tex->depth;
            s_ph[k].line = ((s_ph[k].w * bits + 63) / 64) * 8;
            s_ph[k].bytes = s_ph[k].line * s_ph[k].h;
            if (s_ph[k].mine) s_ph[k].mine = NULL;   /* rebuilt (a tiny leak only if the ROM format changed) */
            portConLogf("s1b1: dossier photo: texture %d is %dx%d fmt %d siz %d (line %d)\n", texnum, s_ph[k].w, s_ph[k].h, s_ph[k].fmt, s_ph[k].siz, s_ph[k].line);
        }
    }
    if (dbg)
    {   /* harness: the ROM picture's bytes, for the offline border measure (s1b1/preview) */
        char fn[64]; FILE *f;
        snprintf(fn, sizeof fn, "s1b1_ph_%d.bin", texnum);
        if ((f = fopen(fn, "wb")) != NULL) { fwrite(tex->data, 1, (size_t)s_ph[k].bytes, f); fclose(f); }
    }
    for (g = from; g < to && s_ph[k].ncmd < S1B1_PH_CMDS; g++)
        if ((u32)(g->words.w0 >> 24) == G_SETTIMG && (g->words.w1 == (uintptr_t)tex->data || (s_ph[k].mine && g->words.w1 == (uintptr_t)s_ph[k].mine)))
            s_ph[k].cmd[s_ph[k].ncmd++] = g;
}
/* front.c: every frame the folder is drawn - on = our entry's briefing title page */
void portS1B1BriefPhoto(s32 on)
{
    static s32 en = -1;
    if (en < 0) { const char *e = getenv("GE_S1B1BRIEFPHOTO"); en = !(e && e[0] == '0'); }
    if (!en) on = 0;
    for (s32 k = 0; k < 2; k++)
    {
        if (on && !s_ph[k].mine && !s_ph[k].bad && s_ph[k].stock && s_ph[k].bytes > 0) phBuild(k);
        for (s32 i = 0; i < s_ph[k].ncmd; i++)
        {
            Gfx *g = s_ph[k].cmd[i];
            uintptr_t want = on && s_ph[k].mine && !s_ph[k].bad ? (uintptr_t)s_ph[k].mine : (uintptr_t)s_ph[k].stock;
            if ((u32)(g->words.w0 >> 24) != G_SETTIMG) continue;   /* the list is gone (model freed / reused) */
            if (g->words.w1 != (uintptr_t)s_ph[k].stock && !(s_ph[k].mine && g->words.w1 == (uintptr_t)s_ph[k].mine)) continue;
            g->words.w1 = want;
        }
    }
}

/* language.c: SurBunk's in-level texts stay English with Deutsch selected (Rudi: level names and HUD / objective texts in
 * English) - the two stages' mission messages (LSEVX / LSEV, e.g. "Radio dish disabled") and the HUD objective line
 * ("OBJECTIVE D: COMPLETED", LMISC 0x2c..0x2f) while one of the two parts runs */
s32 portS1B1English(s32 bank, s32 index)
{
    s32 stage = lvlGetCurrentStageToLoad();
    if (!((S.surf && stage == LEVELID_SURFACE) || (S.bunk && stage == LEVELID_BUNKER1) || s1ObjMode() >= 3)) return 0;
    if (bank == LSEVX || bank == LSEV) return 1;
    return bank == LMISC && index >= 0x2c && index <= 0x2f;
}
/* the Mission Select folder's pages are fixed (no scrolling) and a stock page fills its paper: Background is the
 * same in both levels, M / Q carry Surface's page and Bunker's in short (drawn at S1B1_PAGE_SCALE), Moneypenny both.
 * The watch scrolls: it shows both stock pages in full (kS1B1Page). */
#define S1B1_PAGE_SCALE 0.82f
static const char *const kS1B1Folder[4] = {
    /* v4 (Rudi): own texts for the merged mission - surface, shaft drop, tunnel stairs, sentry, Bunker */
    "Satellite surveys of the Severnaya complex (62.08n, 102.58e) show one facility in two layers: a snowbound "
    "surface compound and, far below it, a bunker cut into the permafrost.\n\n"
    "The only quiet way between the two is a ventilation shaft, followed by a long service tunnel down to the lower levels.\n",
    "007, the surface compound is your way in. Find the guard who carries the safe key, take the building plans and "
    "silence the communications dish before anyone calls for help.\n\n"
    "Then drop down the grated vent shaft and follow the tunnel to the Bunker. Copy their GoldenEye key, photograph the "
    "main screen and get their data out. Quietly, if you can manage it.\n",
    "The hatch on the vent shaft is held by a few locks, 007. Shoot them off and the grate will drop - just don't follow "
    "it down head first.\n\n"
    "Below, the tunnel stairs are long and steep. The support frames give you some cover, and you'll want it: an "
    "automated sentry gun watches the passage.\n\n"
    "Inside, clip the data thief onto their mainframe. It does the clever part for you.\n",
    "A ventilation shaft and a bunker, James? Most men simply ask me out to dinner.\n\n"
    "Do wrap up warm on the surface. I'd hate for anything important to freeze before you come home.\n",
};
static const char *s1Folder(s32 k) { return kS1B1Folder[k] ? kS1B1Folder[k] : kS1B1Page[k]; }
/* front.c briefing page: the text scale of our page k (1 Background .. 4 Moneypenny) */
f32 portS1B1PageScale(s32 page) { return page == 2 || page == 3 ? S1B1_PAGE_SCALE : 1.0f; }
/* front.c load_briefing_text_for_stage: our entry's briefing pages and objective list (the loaded copy) */
void portS1B1PatchBriefing(u16 *brief, u16 *obj, s32 nobj)
{
    for (s32 k = 0; k < 4; k++) brief[k] = (u16)getStringID(LTITLE, S1B1_TEXT_PAGE + k);
    for (s32 o = 0; o < nobj; o++)
    {
        obj[2 * o] = o < S1B1_NOBJ ? (u16)getStringID(LTITLE, S1B1_TEXT_OBJ + o) : 0;
        obj[2 * o + 1] = o < S1B1_NOBJ ? (u16)kS1B1Obj[o].diff : 0;
    }
}
/* front.c print_objectives_and_status_to_menu: our list's text scale (GE_S1B1_LISTSCALE=briefing,debrief to tune) */
s32 portS1B1ListScale(s32 debrief, s32 diff, f32 *scale)
{
    static f32 sb = 0.0f, sd = 0.0f;
    s32 n = 0;
    for (s32 i = 0; i < S1B1_NOBJ; i++) n += kS1B1Obj[i].diff <= diff;
    if (n <= 5) { *scale = 1.0f; return 0; }   /* as many as a stock list: the stock size */
    if (sb == 0.0f)
    {
        const char *e = getenv("GE_S1B1_LISTSCALE");
        sb = 0.86f; sd = 0.78f;
        if (e) sscanf(e, "%f,%f", &sb, &sd);
    }
    *scale = debrief ? sd : sb;
    return *scale != 1.0f;
}
/* objective_status.c */
s32 portS1B1ObjCount(s32 *count) { if (!s1ObjMode()) return 0; *count = S1B1_NOBJ; return 1; }
const char *portS1B1ObjText(s32 i) { return s1ObjMode() && i >= 0 && i < S1B1_NOBJ ? kS1B1Obj[i].text : NULL; }
s32 portS1B1ObjDiff(s32 i, s32 *diff) { if (!s1ObjMode() || i < 0 || i >= S1B1_NOBJ) return 0; *diff = kS1B1Obj[i].diff; return 1; }
/* get_status_of_objective: 1 = *status is the answer; 0 = the stock evaluation of objective *n (local index) */
s32 portS1B1ObjMap(s32 *n, s32 *status)
{
    s32 m = s1ObjMode(), i = *n;
    if (!m) return 0;
    if (i < 0 || i >= S1B1_NOBJ) { *status = OBJECTIVESTATUS_COMPLETE; return 1; }
    if (m == 3) return 0;   /* native: the stock evaluation of the merged record i */
    if (m == 4) { *status = s_natFinal[i]; return 1; }
    if (m == 1)
    {
        if (i < S1B1_NSURF) return 0;
        *status = OBJECTIVESTATUS_INCOMPLETE;   /* Bunker's: not reached yet */
        return 1;
    }
    if (i < S1B1_NSURF) { *status = s_surfFrozen[i]; return 1; }
    if (s_testBunkerForce >= 0 && (s_testBunkerForce & (1 << (i - S1B1_NSURF)))) { *status = OBJECTIVESTATUS_COMPLETE; return 1; }
    *n = i - S1B1_NSURF;
    return 0;
}
/* chrai.c: an AI list's objective number is its stage's own: the combined index */
s32 portS1B1AiObj(s32 n) { return s1ObjMode() == 2 ? n + S1B1_NSURF : n; }
/* display_objective_status_text_on_status_change: the combined statuses last shown (NULL = stock) */
OBJECTIVESTATUS *portS1B1ObjCache(s32 *last)
{
    if (!s1ObjMode()) return NULL;
    *last = S1B1_NOBJ - 1;
    return s_objCache;
}
/* get_ptr_text_for_watch_breifing_page: the watch shows the combined briefing pages */
const char *portS1B1WatchPage(s32 page)
{   /* BRIEFING_TITLE: the level name (Surface's "S E V E R N A Y A" style), then Background / M / Q / Moneypenny */
    if (!s1ObjMode()) return NULL;
    if (page == 0) return "S U R B U N K\n";
    return page >= 1 && page <= 4 ? s1Folder(page - 1) : NULL;   /* v4: the folder's own texts, the same in the watch */
}
/* Surface's own objectives (the record of Surface's completion at the drop, as stock Surface would) */
static s32 s_natSurfRec;
static s32 s1SurfAllComplete(void)
{
    extern s32 get_debug_all_obj_complete_flag(void);
    extern OBJECTIVESTATUS get_status_of_objective(s32 objectiveNum);
    extern int g_portTestObjAll;
    if (g_portTestObjAll) return 1;
    for (s32 i = 0; i < S1B1_NSURF; i++)
        if (kS1B1Obj[i].diff <= lvlGetSelectedDifficulty() && get_status_of_objective(i) != OBJECTIVESTATUS_COMPLETE) return 0;
    return 1;
}
static void s1FreezeSurface(void)
{
    extern OBJECTIVESTATUS get_status_of_objective(s32 objectiveNum);
    for (s32 i = 0; i < S1B1_NSURF; i++) s_surfFrozen[i] = get_status_of_objective(i);
    printf(S1 ": Surface objectives carried into the Bunker part: %d %d %d %d (0 open 1 done 2 failed)\n",
           s_surfFrozen[0], s_surfFrozen[1], s_surfFrozen[2], s_surfFrozen[3]);
}
/* harness */
void portS1B1TestBunkerForce(s32 mask) { s_testBunkerForce = mask; }
s32 portS1B1SurfFrozen(s32 i) { return i >= 0 && i < S1B1_NSURF ? s_surfFrozen[i] : -1; }

static PadRecord *s1Pad(s32 n, const f32 *want, f32 scale)
{
    s32 np = 0;
    PadRecord *pad;
    f32 dx, dy, dz;
    if (g_CurrentSetup.pads) while (g_CurrentSetup.pads[np].plink) np++;
    if (n >= np) { printf(S1 ": pad %d not in the setup (%d pads)\n", n, np); return NULL; }
    pad = &g_CurrentSetup.pads[n];
    dx = pad->pos.x / scale - want[0]; dy = pad->pos.y / scale - want[1]; dz = pad->pos.z / scale - want[2];
    if (dx * dx + dy * dy + dz * dz > 0.25f || !pad->stan)
    {
        printf(S1 ": pad %d differs (%.1f %.1f %.1f, expected %.0f %.0f %.0f)\n", n, pad->pos.x / scale, pad->pos.y / scale,
               pad->pos.z / scale, want[0], want[1], want[2]);
        return NULL;
    }
    return pad;
}

/* Surface's shaft floor tiles 92 / 93 are white; Bunker's corridor tiles under the same spots (246 / 245) carry
 * the shaft's light (the tile colour shades Bond's gun and the props there). SurBunk gives Surface's two
 * tiles Bunker's colours, so the gun / doors keep their shade through the stage change; any other start of
 * Surface puts the stock white back (the stan image can outlive a stage load). */
static void s1TileCol(StandTile *t, u32 id, s32 r, s32 g, s32 b, s32 bxs)
{
    s32 h, sr, sg, sb, want = ((r << 4) | (g << 8) | (b << 12)), stock = (0xf << 4) | (0xf << 8) | (0xf << 12);
    if (!t || t->id != id) { printf(S1 ": shaft tile %06x not found\n", id); return; }
    h = (u16)t->mid.half;
    sr = STAN_MID_NIB(h, 8); sg = STAN_MID_NIB(h, 4); sb = STAN_MID_NIB(h, 0);
    if ((h & 0xfff0) != stock && (h & 0xfff0) != want) { printf(S1 ": shaft tile %06x colour %x%x%x unexpected: left alone\n", id, sr, sg, sb); return; }
    t->mid.half = (s16)((h & 0xf) | (bxs ? want : stock));
}
static void s1ShaftTiles(s32 bxs)
{
    f32 sc = get_room_data_float2();
    PadRecord *pad = s1Pad(S1B1_EXIT_PAD, kSurfPad, sc);
    StandTile *a, *b;
    if (!pad) return;
    a = b = pad->stan;
    walkTilesBetweenPoints_NoCallback(&a, pad->pos.x, pad->pos.z, 3084.3f * sc, -2493.3f * sc);   /* tile 92's centre */
    walkTilesBetweenPoints_NoCallback(&b, pad->pos.x, pad->pos.z, 3116.7f * sc, -2451.7f * sc);   /* tile 93's centre */
    s1TileCol(a, 0x039012, 0xa, 0x9, 0xb, bxs);   /* Bunker tile 246 */
    s1TileCol(b, 0x039011, 0xc, 0x7, 0x8, bxs);   /* Bunker tile 245 */
    if (bxs) printf(S1 ": Surface shaft floor tiles 92 / 93 lit like Bunker's corridor (a9b / c78)\n");
}

/* ---------------------------------------------------------------- v4: the vent grate, one object through both parts
 * Surface: the grate over the shaft is the fallaway door tag 5 (PROP_HATCHSEVX, setup prop 187, padlocks 188 / tags around
 * it). Opened, it becomes a projectile and falls flat down the shaft (x 3100.5 z -2472.5) onto the floor (y -668.2, ~1.8 s).
 * At the hand-over its state (in its frame / falling / down), position, fall speed and rotation are recorded; in the
 * Bunker part the same model is spawned (uncollectable, owner Bond) where it is in Bunker's shaft and falls / lies on the
 * corridor floor. It stays there (respawned lying if it should ever be freed). The shaft cap gets the grate's hole. */
enum { S1B1_GRATE_NONE = 0, S1B1_GRATE_CLOSED, S1B1_GRATE_FALLING, S1B1_GRATE_DOWN };
#define S1B1_GRATE_TAG 5
static const f32 kSurfShC[2] = { 3100.5f, -2479.0f };   /* Surface shaft (room 33 / the room 14 frame): x 2968..3233, z -2611..-2347 */
static const f32 kBunkShC[2] = { -748.5f, 1250.0f };   /* Bunker shaft (room 28 cap): x -880..-617, z 1119..1381 (same model, 1:1 authored) */
static const f32 kSurfHole[4] = { 3052.0f, 3149.0f, -2535.0f, -2410.0f };   /* Surface room 14 frame: the grate's hole x0 x1 z0 z1 */
static struct { ObjectRecord *obj; s32 spawned, respawns, landedLog; f32 rest[3]; f32 bunkScale; Mtxf rot; } s_gr;
static void s1GrateReset(void) { memset(&s_gr, 0, sizeof s_gr); }
static void s1GrateToBunker(const f32 *sp, f32 *bp)   /* Surface authored -> Bunker authored */
{
    bp[0] = kBunkShC[0] - (sp[0] - kSurfShC[0]);
    bp[1] = kShB[1] + kShK * (sp[1] - kShS[1]);
    bp[2] = kBunkShC[1] - (sp[2] - kSurfShC[1]);
}
static void s1GrateRecord(void)
{
    DoorRecord *d = (DoorRecord *)objFindByTagId(S1B1_GRATE_TAG);
    f32 sc = get_room_data_float2();
    s32 i, k;
    S.gState = S1B1_GRATE_NONE;
    if (!d || d->type != PROPDEF_DOOR || !d->prop || !d->model || d->obj != PROP_HATCHSEVX)
    { printf(S1 ": grate (tag %d) not found at the hand-over: nothing carried\n", S1B1_GRATE_TAG); return; }
    S.gSurfSc = sc;
    S.gPos[0] = d->prop->pos.x / sc; S.gPos[1] = d->prop->pos.y / sc; S.gPos[2] = d->prop->pos.z / sc;
    S.gScale = d->model->scale;
    for (i = 0; i < 3; i++)
    {
        f32 l = sqrtf(d->mtx.m[i][0] * d->mtx.m[i][0] + d->mtx.m[i][1] * d->mtx.m[i][1] + d->mtx.m[i][2] * d->mtx.m[i][2]);
        for (k = 0; k < 3; k++) S.gRot[i][k] = l > 0.0f ? d->mtx.m[i][k] / l : (i == k);
    }
    if ((d->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) && d->projectile) { S.gState = S1B1_GRATE_FALLING; S.gVy = d->projectile->speed.y; }
    else if (S.gPos[1] < kSurfFloor + 60.0f) S.gState = S1B1_GRATE_DOWN;
    else S.gState = S1B1_GRATE_CLOSED;
    printf(S1 ": grate at the hand-over: %s at %.1f %.1f %.1f (authored), vy %.2f, scale %.4f, rot x %.2f %.2f %.2f y %.2f %.2f %.2f\n",
           S.gState == S1B1_GRATE_FALLING ? "falling" : S.gState == S1B1_GRATE_DOWN ? "down on the shaft floor" : "still in its frame",
           S.gPos[0], S.gPos[1], S.gPos[2], S.gVy, S.gScale, S.gRot[0][0], S.gRot[0][1], S.gRot[0][2], S.gRot[1][0], S.gRot[1][1], S.gRot[1][2]);
}
static s32 s1GrateHole(void) { return S.gState == S1B1_GRATE_FALLING || S.gState == S1B1_GRATE_DOWN; }
/* spawn the grate in Bunker's shaft: falling (with its speed) or just above the floor (it settles) */
static void s1GrateSpawn(s32 falling, const char *why)
{
    PropRecord *bp = g_CurrentPlayer->prop;
    f32 sc = get_room_data_float2(), b[3], top;
    StandTile *walk = bp->stan;
    WeaponObjRecord *w;
    Mtxf mtx, rot;
    coord3d pos, vel;
    s32 i, k;
    s1GrateToBunker(S.gPos, b);
    top = kBunkTop - 12.0f;
    if (!falling || b[1] < kBunkFloor + 15.0f) b[1] = kBunkFloor + 15.0f;
    if (b[1] > top) b[1] = top;
    if (!walk) { printf(S1 ": grate: Bond has no floor tile: not spawned\n"); s_gr.spawned = -1; return; }
    walkTilesBetweenPoints_NoCallback(&walk, bp->pos.x, bp->pos.z, b[0] * sc, b[2] * sc);
    if (!walk || !isPointInsideTriStandTileUnscaled_Maybe(walk, b[0] * sc, b[2] * sc))
    { printf(S1 ": grate: no floor under %.1f %.1f: not spawned\n", b[0], b[2]); s_gr.spawned = -1; return; }
    w = (WeaponObjRecord *)create_new_item_instance_of_model(PROP_HATCHSEVX, ITEM_UNARMED);
    if (!w || !w->prop || !w->model) { printf(S1 ": grate: no object slot / model: not spawned\n"); s_gr.spawned = -1; return; }
    w->flags |= PROPFLAG_UNCOLLECTABLE;
    w->timer = 0x7fff;   /* weaponCreate never reuses a slot with a running timer (only grenades / mines count it down) */
    s_gr.bunkScale = S.gScale * (sc / (S.gSurfSc > 0.0f ? S.gSurfSc : sc));   /* same authored size: the hole is the same in both */
    modelSetScale(w->model, s_gr.bunkScale);
    matrix_4x4_set_identity(&mtx);
    /* the door's rotation (the grate lies flat in it), turned round about y (R180) */
    for (i = 0; i < 3; i++) for (k = 0; k < 3; k++) mtx.m[i][k] = S.gRot[i][k] * (k == 1 ? 1.0f : -1.0f);
    s_gr.rot = mtx;
    matrix_4x4_set_identity(&rot);
    pos.x = b[0] * sc; pos.y = b[1] * sc; pos.z = b[2] * sc;
    vel.x = 0.0f; vel.z = 0.0f; vel.y = falling ? S.gVy * kShKLive : 0.0f;
    gunInitProjectileObject((ObjectRecord *)w, &pos, walk, &mtx, &vel, &rot, bp);
    s_gr.obj = (ObjectRecord *)w; s_gr.spawned = 1; s_gr.landedLog = 0;
    printf(S1 ": grate in Bunker's shaft (%s): %s at %.1f %.1f %.1f (authored), room %d, vy %.2f, scale %.4f\n", why,
           falling ? "falling" : "lying", b[0], b[1], b[2], (s32)walk->room, vel.y, s_gr.bunkScale);
}
static void s1GrateTick(void)
{
    ObjectRecord *o = s_gr.obj;
    f32 sc = get_room_data_float2();
    if (!s1GrateHole() || s_gr.spawned < 0) return;
    if (!s_gr.spawned) { s1GrateSpawn(S.gState == S1B1_GRATE_FALLING, "carried over"); return; }
    if (!o || !o->prop || o->obj != PROP_HATCHSEVX)
    {   /* freed (should not happen): back where it lay */
        if (s_gr.respawns++ < 3) { s_gr.obj = NULL; S.gState = S1B1_GRATE_DOWN; s1GrateSpawn(0, "freed - respawned lying"); }
        return;
    }
    ((WeaponObjRecord *)o)->timer = 0x7fff;
    if (!s_gr.landedLog && !(o->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE))
    {   /* landed: an object's landing (propobj.c sub_GAME_7F0439B8) turns it onto its side along the floor normal;
         * the grate lies flat as on Surface's floor (its origin 4.8 above the floor there, same authored size here) */
        Mtxf m = s_gr.rot;
        coord3d pos;
        matrix_scalar_multiply(o->model->scale, m.m[0]);
        pos.x = o->prop->pos.x; pos.z = o->prop->pos.z; pos.y = (kBunkFloor + (S.gPos[1] < kSurfFloor + 60.0f ? S.gPos[1] - kSurfFloor : 4.8f)) * sc;
        if (S.gState == S1B1_GRATE_FALLING) pos.y = (kBunkFloor + 4.8f) * sc;
        objChangeShading(o, &pos, &m, o->prop->stan);
        setupUpdateObjectRoomPosition(o);
        chrobjCollisionRelated(o);
        s_gr.landedLog = 1;
        s_gr.rest[0] = o->prop->pos.x / sc; s_gr.rest[1] = o->prop->pos.y / sc; s_gr.rest[2] = o->prop->pos.z / sc;
        printf(S1 ": grate lies in Bunker's corridor at %.1f %.1f %.1f (authored), room %d\n", s_gr.rest[0], s_gr.rest[1], s_gr.rest[2],
               o->prop->stan ? (s32)o->prop->stan->room : -1);
    }
}
/* harness: the grate in the Bunker part (1 = there; position, falling, Surface state at the hand-over) */
s32 portS1B1Grate(f32 *pos, s32 *falling, s32 *surfState, s32 *respawns)
{
    ObjectRecord *o = s_gr.obj;
    f32 sc = get_room_data_float2();
    if (surfState) *surfState = S.gState;
    if (respawns) *respawns = s_gr.respawns;
    if (s_gr.spawned <= 0 || !o || !o->prop || o->obj != PROP_HATCHSEVX) return 0;
    if (pos) { pos[0] = o->prop->pos.x / sc; pos[1] = o->prop->pos.y / sc; pos[2] = o->prop->pos.z / sc; }
    if (falling) *falling = (o->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) ? 1 : 0;
    return 1;
}
/* harness: where the grate should lie in the Bunker part (authored x / z) */
void portS1B1GrateExpect(f32 *x, f32 *z)
{
    f32 b[3]; s1GrateToBunker(S.gPos, b); *x = b[0]; *z = b[2];
}

static s32 s_natMusicArea, s_natMusicWant, s_natMusicT, s_natMusicFade;   /* native music by area (s1NativeMusic) */
static s32 s_natEnvArea, s_natEnvWant, s_natEnvT;   /* native fog by area (s1NativeEnv) */
/* prop.c proplvreset2: every stage load */
void portS1B1Setup(void)
{
    s32 stage = lvlGetCurrentStageToLoad(), entry = portS1B1EntrySelected(), pending = S.pending, keep = S.keepMusic;
    s32 bunkerPart = S.bunkerPart, menuPicked = S.menuPicked;
    if (stage != LEVELID_TITLE && stage != LEVELID_NONE) s_natSession = 0;
    s_natMusicArea = s_natMusicWant = s_natMusicT = s_natMusicFade = 0;
    s_natEnvArea = s_natEnvWant = s_natEnvT = 0;
    static char hud[5][0x65]; s32 hudIdx = S.hudIdx, hudN = S.hudN, hudCnt = S.hudCnt;
    memcpy(hud, S.hud, sizeof hud);
    static char top[2][0x97]; s32 topIdx = S.topIdx, topN = S.topN, topCnt = S.topCnt;
    memcpy(top, S.top, sizeof top);
    f32 h = S.h, vy = S.vy, nx = S.nx, nz = S.nz, th = S.theta, va = S.verta, eye[3] = { S.eye[0], S.eye[1], S.eye[2] }, eyeh = S.eyeh;
    s32 gState = S.gState; f32 gPos[3], gVy = S.gVy, gRot[3][3], gScale = S.gScale, gSurfSc = S.gSurfSc;
    memcpy(gPos, S.gPos, sizeof gPos); memcpy(gRot, S.gRot, sizeof gRot);
    memset(&S, 0, sizeof S);
    s1GrateReset();
    s_doorShades = 0;
    if (stage != LEVELID_BUNKER1) s_grateVtx = 0;
    S.menuPicked = menuPicked;
    S.keepMusic = keep && pending && stage == LEVELID_BUNKER1;
    if (stage == LEVELID_SURFACE && !portSurbunkNativeLive()) s1ShaftTiles(entry && s1Solo());   /* native: tiles 92 / 93 are replaced by the hole column */
    if (!entry || !s1Solo()) { if (pending) printf(S1 ": hand-over pending but not our entry / not solo: stock stage\n"); return; }
    if (stage == LEVELID_SURFACE && portSurbunkNativeLive())
    {   /* native: one level, nothing to hand over (port_surbunk*.c) */
        for (s32 i = 0; i < OBJECTIVES_MAX; i++) s_objCache[i] = OBJECTIVESTATUS_INCOMPLETE;
        s_testBunkerForce = -1;
        s_natSurfRec = 0;
        printf(S1 ": SurBunk native: one level, merged objectives\n");
        { extern void portSurbunkIntroSetup(void); portSurbunkIntroSetup(); }   /* v4.2: the heli intro */
        return;
    }
    if (stage == LEVELID_SURFACE)
    {
        if (!s1Pad(S1B1_EXIT_PAD, kSurfPad, get_room_data_float2())) { printf(S1 ": Surface not as expected: stock Surface\n"); return; }
        S.list = (void *)ailistFindById(S1B1_EXIT_LIST);
        if (!S.list) { printf(S1 ": Surface exit list 0x%x missing: stock Surface\n", S1B1_EXIT_LIST); return; }
        S.surf = 1;
        S.phase = S_WAIT;
        for (s32 i = 0; i < OBJECTIVES_MAX; i++) s_objCache[i] = OBJECTIVESTATUS_INCOMPLETE;
        for (s32 i = 0; i < S1B1_NSURF; i++) s_surfFrozen[i] = OBJECTIVESTATUS_INCOMPLETE;
        s_testBunkerForce = -1;
        printf(S1 ": SurBunk: Surface part (exit list 0x%x held, pad %d)\n", S1B1_EXIT_LIST, S1B1_EXIT_PAD);
        return;
    }
    if (stage == LEVELID_BUNKER1 && pending)
    {
        S.bunkerPart = 1;
        if (!s1Pad(S1B1_BUNK_PAD, kBunkPad, get_room_data_float2()))
        {
            printf(S1 ": Bunker 1 not as expected: stock Bunker 1 start\n");
            S.keepMusic = 0;
            return;
        }
        S.bunk = 1;
        S.pending = 1;
        S.h = h; S.vy = vy; S.nx = nx; S.nz = nz; S.theta = th; S.verta = va;
        S.eye[0] = eye[0]; S.eye[1] = eye[1]; S.eye[2] = eye[2]; S.eyeh = eyeh;
        S.gState = gState; memcpy(S.gPos, gPos, sizeof gPos); S.gVy = gVy; memcpy(S.gRot, gRot, sizeof gRot); S.gScale = gScale; S.gSurfSc = gSurfSc;
        memcpy(S.hud, hud, sizeof hud); S.hudIdx = hudIdx; S.hudN = hudN; S.hudCnt = hudCnt;
        memcpy(S.top, top, sizeof top); S.topIdx = topIdx; S.topN = topN; S.topCnt = topCnt;
        printf(S1 ": SurBunk: Bunker part (h %.0f vy %.2f n %.2f %.2f yaw %.1f)\n", h, vy, nx, nz, th);
        return;
    }
    S.bunkerPart = stage == LEVELID_BUNKER1 && bunkerPart;
}

/* chrai.c ai(): 1 = this chr's list is held this tick */
s32 portS1B1AiHold(ChrRecord *chr)
{
    PropRecord *bp;
    { extern s32 portSurbunkIntroAiHold(ChrRecord *); if (portSurbunkIntroAiHold(chr)) return 1; }   /* v4.3.2: Bond's own list waits out the heli swirl */
    if (!S.surf || !chr || S.list == NULL || (void *)chr->ailist != S.list || S.phase == S_RELEASED) return 0;
    if (lvlGetCurrentStageToLoad() != LEVELID_SURFACE) return 0;
    if (!g_CurrentPlayer || !(bp = g_CurrentPlayer->prop)) return 1;
    if (g_CurrentPlayer->bonddead) return 1;   /* stock: the list ends */
    switch (S.phase)
    {
        case S_WAIT:
            if (check_if_actor_is_at_preset(chr, S1B1_EXIT_PAD) && bp->pos.y < S1B1_LOCK_Y)
            {
                S.phase = S_LOCKZONE; S.timer = 0;
                printf(S1 ": Bond is over the shaft (eye y %.0f): no control lock, he drops\n", bp->pos.y);
            }
            break;
        case S_LOCKZONE:
            S.timer += g_ClockTimer > 0 ? g_ClockTimer : 0;
            if (bp->pos.y < S1B1_DROP_Y || S.timer > S1B1_DROP_TICKS)
            {
                chrSetStageFlags(chr, S1B1_EXIT_FLAG);
                if (s1SurfAllComplete())
                {
                    s32 tmp = briefingpage, stock = s1StockEntry(LEVELID_SURFACE);
                    printf(S1 ": objective \"drop\" complete (eye y %.0f); all Surface objectives complete\n", bp->pos.y);
                    if (stock >= 0)
                    {   /* the stock debrief's record for Surface (time, completion, cheat) */
                        extern void portMissionEndLog(s32 stage, s32 allcomplete);
                        portMissionEndLog(LEVELID_SURFACE, 1);
                        briefingpage = stock;
                        end_of_mission_briefing();
                        briefingpage = tmp;
                    }
                }
                else
                {   /* v4: one mission - the open Surface objectives stay open (and count at the end), Bond drops on */
                    printf(S1 ": objective \"drop\" complete (eye y %.0f); Surface objectives open: on into the Bunker part\n", bp->pos.y);
                }
                S.phase = S_DROPPED; S.stuck = 0;
            }
            else if (!check_if_actor_is_at_preset(chr, S1B1_EXIT_PAD)) S.phase = S_WAIT;
            break;
        default:
            break;
    }
    return 1;
}

static void s1HandOver(void)
{
    f32 sc = get_room_data_float2();
    PropRecord *bp = g_CurrentPlayer->prop;
    f32 floor = kSurfFloor * sc;
    if (g_MainStageNum >= 0) { printf(S1 ": a stage change is already pending (%d): no hand-over\n", g_MainStageNum); S.phase = S_GONE; return; }
    s1FreezeSurface();
    s1GrateRecord();
    S.h = clampf(g_CurrentPlayer->field_70 - floor, 0.0f, S1B1_HAND_H);
    S.vy = g_CurrentPlayer->field_7C * kShKLive;
    S.nx = clampf((bp->pos.x / sc - kSurfCol[0]) / kSurfCol[2], -1.0f, 1.0f);
    S.nz = clampf((bp->pos.z / sc - kSurfCol[1]) / kSurfCol[3], -1.0f, 1.0f);
    S.eye[0] = kShB[0] - kShK * (bp->pos.x / sc - kShS[0]);
    S.eye[1] = kShB[1] + kShK * (bp->pos.y / sc - kShS[1]);
    S.eye[2] = kShB[2] - kShK * (bp->pos.z / sc - kShS[2]);
    S.eyeh = bp->pos.y - g_CurrentPlayer->field_70;
    S.theta = g_CurrentPlayer->vv_theta + 180.0f;
    if (S.theta >= 360.0f) S.theta -= 360.0f;
    S.verta = g_CurrentPlayer->vv_verta;
    memcpy(S.hud, stringbuffer_lowerleft, sizeof S.hud);
    S.hudIdx = status_bar_text_buffer_index; S.hudN = display_statusbar; S.hudCnt = g_CurrentPlayer->bondmesscnt;
    memcpy(S.top, stringbuffer_top, sizeof S.top);
    S.topIdx = upper_text_buffer_index; S.topN = display_upper_text_window; S.topCnt = upper_text_window_timer;
    printf(S1 ": HUD messages run on: bottom %d (timer %d), top %d (timer %d)\n", S.hudN, S.hudCnt, S.topN, S.topCnt);
    S.pending = 1;
    S.keepMusic = 1;
    S.phase = S_GONE;
    printf(S1 ": hand-over to Bunker 1: feet %.0f above the shaft floor, eye %.1f %.1f %.1f -> Bunker %.1f %.1f %.1f (authored), vy %.2f (Bunker), yaw %.1f (Bunker) pitch %.1f, music %d kept\n",
           S.h, bp->pos.x / sc, bp->pos.y / sc, bp->pos.z / sc, S.eye[0], S.eye[1], S.eye[2], S.vy, S.theta, S.verta, g_musicXTrack1CurrentTrackNum);
    bossSetLoadedStage(LEVELID_BUNKER1);
}

static void s1Landed(const char *why)
{
    S.landed = 1;
    S.keepMusic = 0;
    printf(S1 ": Bond %s in Bunker 1 (feet %.0f floor %.0f): Bunker 1 music\n", why, g_CurrentPlayer->field_70, g_CurrentPlayer->stanHeight);
    sub_GAME_7F0C11FC(LEVELID_BUNKER1);   /* the stock stage-load music init */
}

/* ---------------------------------------------------------------- one level: the Bunker shaft looks / falls like Surface's
 * All three only in the Bunker part of SurBunk (S.bunk: our entry, solo, the hand-over happened); every other
 * stage load gets the stock values (rooms reload their vertices from the stage file, shade / gravity are computed). */

/* bondview2.c: fall acceleration. Bunker's shaft is Surface's at 0.5258 of the live size, so the fall keeps Surface's
 * pace relative to the walls (the speed is already scaled at the hand-over). Stock gravity from the landing on. */
f32 portS1B1Gravity(void)
{
    if (S.bunk && S.bunkerPart && !S.landed && lvlGetCurrentStageToLoad() == LEVELID_BUNKER1) return kShKLive;
    return 1.0f;
}

/* propobj.c sub_GAME_7F0402B4: object shade from the floor tile. Bunker's two door props at the shaft bottom stand on
 * the corridor's coloured tiles (c78 / a9b: purple-brown); Surface has flat grey BG doors there (vertex colour 136).
 * In the Bunker part they take no tile shade (as on Surface's white tiles), which matches Surface's doors (seam views). */
#define S1B1_DOOR_SHADE_A 0x00   /* unshaded (as on a white tile): seam view down 16.5 -> 12.8 (alpha 0x1e 14.7, 0x3c 15.9, 0x60 18.0) */
s32 portS1B1DoorShadeCount(void) { return s_doorShades; }
static s32 s1ShaftDoor(PropRecord *prop)
{
    f32 sc = get_room_data_float2(), x, y, z;
    if (!prop || prop->type != PROP_TYPE_DOOR) return 0;
    x = prop->pos.x / sc; y = prop->pos.y / sc; z = prop->pos.z / sc;
    return x > -800.0f && x < -700.0f && y > 60.0f && y < 260.0f && z > 1080.0f && z < 1420.0f;
}
void portS1B1ObjShade(PropRecord *prop, rgba_u8 *c)
{
    if (!S.bunk || !S.bunkerPart || lvlGetCurrentStageToLoad() != LEVELID_BUNKER1 || !s1ShaftDoor(prop)) return;
    if (!s_doorShades++) printf(S1 ": shaft doors shaded like Surface's (was %d %d %d / %d)\n", c->r, c->g, c->b, c->a);
    c->r = c->g = c->b = 0; c->a = S1B1_DOOR_SHADE_A;
}

/* bg.c bgLoadRoomVtxData: Bunker's shaft cap grate (room 28, the 4 vertices at y 590 outside the octagon: x -617 / -880, z 1119 / 1381, colour 68) is dark; Surface's is the
 * light hatch door 181. In the Bunker part the grate's vertices get a light grey.
 * v4: Surface's grate sits in a hole of the frame at the same place (room 14, y 124: frame x 2968..3233, hole x 3052..3149 z -2535..-2410),
 * Bunker's cap is one quad without the hole. Once the grate is open (it fell / falls into the shaft), the Bunker part draws the cap
 * as Surface's frame: 4 quads around the hole (16 vertices appended to room 28, texture / st / colour of the cap; the cap's own 2 tris
 * in the secondary display list are replaced by them), so the view up shows the open hole and the sky above as on Surface. */
#define S1B1_GRATE_COL 0xb4      /* 180: the light grey of Surface's hatch in the view up (140 / 230 farther off) */
#define S1B1_GRATE_ROOM 28
#define S1B1_CAP_NVTX 227        /* room 28's vertices (stock) */
#define S1B1_CAP_V0 223          /* the cap quad: 223 (x1 z1) 224 (x0 z1) 225 (x0 z0) 226 (x1 z0) */
#define S1B1_HOLE_NVTX 16
static s32 s_capVtxOff, s_capHole;   /* appended vertices (byte offset), the hole drawn (harness) */
s32 portS1B1GrateCount(void) { return s_grateVtx; }
s32 portS1B1CapHole(void) { return s_capHole; }
static s32 s1CapRoom(s32 room)
{
    return room == S1B1_GRATE_ROOM && (S.pending || S.bunkerPart) && lvlGetCurrentStageToLoad() == LEVELID_BUNKER1 && portS1B1EntrySelected() && s1Solo();
}
static s32 s1Round(f32 v) { return v >= 0.0f ? (s32)(v + 0.5f) : -(s32)(-v + 0.5f); }
static void s1HoleVerts(s32 room, u8 *dst, s32 result)
{
    const bg_room_data *rd = &ptr_bgdata_room_fileposition_list[room];
    s16 *c[4];
    f32 x0, x1, z0, z1, hx0, hx1, hz0, hz1, q[4][4];
    s32 i, k;
    for (i = 0; i < 4; i++) c[i] = (s16 *)(dst + (S1B1_CAP_V0 + i) * 16);
    x1 = c[0][0] + rd->pos.x; z1 = c[0][2] + rd->pos.z; x0 = c[2][0] + rd->pos.x; z0 = c[2][2] + rd->pos.z;
    if (c[1][0] != c[2][0] || c[0][0] != c[3][0] || c[0][2] != c[1][2] || c[2][2] != c[3][2] || c[0][1] != c[2][1] || x1 - x0 < 200.0f || z1 - z0 < 200.0f
        || c[0][1] + rd->pos.y < kBunkTop - 0.5f || c[0][1] + rd->pos.y > kBunkTop + 0.5f)
    { printf(S1 ": shaft cap not as expected: no hole\n"); return; }
    /* Surface's hole through the shaft centres (1:1, turned round) */
    hx0 = kBunkShC[0] - (kSurfHole[1] - kSurfShC[0]); hx1 = kBunkShC[0] - (kSurfHole[0] - kSurfShC[0]);
    hz0 = kBunkShC[1] - (kSurfHole[3] - kSurfShC[1]); hz1 = kBunkShC[1] - (kSurfHole[2] - kSurfShC[1]);
    /* the 4 frame quads: xa xb za zb */
    q[0][0] = x0; q[0][1] = x1; q[0][2] = z0; q[0][3] = hz0;
    q[1][0] = x0; q[1][1] = x1; q[1][2] = hz1; q[1][3] = z1;
    q[2][0] = x0; q[2][1] = hx0; q[2][2] = hz0; q[2][3] = hz1;
    q[3][0] = hx1; q[3][1] = x1; q[3][2] = hz0; q[3][3] = hz1;
    for (i = 0; i < 4; i++)
        for (k = 0; k < 4; k++)
        {   /* corner order as the cap: (xb zb) (xa zb) (xa za) (xb za) */
            u8 *b = dst + result + (i * 4 + k) * 16;
            s16 *h = (s16 *)b;
            f32 x = (k == 0 || k == 3) ? q[i][1] : q[i][0], z = (k == 0 || k == 1) ? q[i][3] : q[i][2];
            f32 fx = (x - x0) / (x1 - x0), fz = (z - z0) / (z1 - z0);
            memcpy(b, c[2], 16);
            h[0] = (s16)s1Round(x - rd->pos.x); h[2] = (s16)s1Round(z - rd->pos.z);
            h[4] = (s16)s1Round(c[2][4] + (c[1][4] - c[2][4]) * fz + (c[3][4] - c[2][4]) * fx);
            h[5] = (s16)s1Round(c[2][5] + (c[1][5] - c[2][5]) * fz + (c[3][5] - c[2][5]) * fx);
        }
    s_capVtxOff = result;
    printf(S1 ": shaft cap: Surface's grate hole x %.0f..%.0f z %.0f..%.0f in the frame (+%d vertices)\n", hx0, hx1, hz0, hz1, S1B1_HOLE_NVTX);
}
s32 portS1B1RoomVtx(s32 room, u8 *dst, s32 len, s32 result)
{
    s32 i, n = 0;
    if (room == S1B1_GRATE_ROOM) s_capVtxOff = 0;
    if (!s1CapRoom(room) || result <= 0) return result;
    for (i = 0; i + 16 <= result; i += 16)
    {
        s16 *v = (s16 *)(dst + i);
        u8 *cn = dst + i + 12;
        f32 dy = (f32)v[1] + ptr_bgdata_room_fileposition_list[room].pos.y - kBunkTop;
        f32 dx = (f32)v[0] + ptr_bgdata_room_fileposition_list[room].pos.x - kBunkCol[0];
        if (dy > -0.5f && dy < 0.5f && (dx > 125.0f || dx < -125.0f) && cn[0] == 68 && cn[1] == 68 && cn[2] == 68)
        {
            cn[0] = cn[1] = cn[2] = S1B1_GRATE_COL; n++;
        }
    }
    s_grateVtx = n;
    printf(S1 ": Bunker shaft grate: %d vertices lit like Surface's hatch\n", n);
    if (s1GrateHole())
    {
        if (result == S1B1_CAP_NVTX * 16 && len >= result + S1B1_HOLE_NVTX * 16 + 0x20)
        {
            s1HoleVerts(room, dst, result);
            if (s_capVtxOff) result += S1B1_HOLE_NVTX * 16;
        }
        else printf(S1 ": room %d has %d vertices (want %d) / no space: no hole in the cap\n", room, result / 16, S1B1_CAP_NVTX);
    }
    return result;
}
static void s1Put(u8 *c, u32 a, u32 b)
{
    c[0] = a >> 24; c[1] = a >> 16; c[2] = a >> 8; c[3] = a; c[4] = b >> 24; c[5] = b >> 16; c[6] = b >> 8; c[7] = b;
}
static u32 s1Word(const u8 *c) { return ((u32)c[0] << 24) | ((u32)c[1] << 16) | ((u32)c[2] << 8) | c[3]; }
/* bg.c bgLoadRoomSecondaryGdl: room 28's cap tris (G_TRI4 0xb1000076 / 0x00006454 after its texture 0x26b, vertices
 * 219..226 loaded at 0xdb0) -> load the 16 frame vertices, 8 tris */
s32 portS1B1RoomSecGdl(s32 room, u8 *dst, s32 allocsize, s32 expanded)
{
    s32 at, cap = -1;
    u32 w0[2] = { 0xb1000000u, 0xb1000000u }, w1[2] = { 0, 0 };
    s32 t;
    if (room == S1B1_GRATE_ROOM) s_capHole = 0;
    if (!s1CapRoom(room) || expanded <= 0 || !s_capVtxOff) return expanded;
    for (at = 8; at + 8 <= expanded; at += 8)
    {
        if (s1Word(dst + at) == 0xb1000076u && s1Word(dst + at + 4) == 0x00006454u && s1Word(dst + at - 8) == 0xc0080002u && s1Word(dst + at - 4) == 0x0000026bu)
        { cap = at; break; }
        if (dst[at] == 0xb8) break;
    }
    if (cap < 0 || cap < 24 || s1Word(dst + cap - 24) != 0x04700080u || s1Word(dst + cap - 20) != 0x0e000db0u || expanded + 16 + 0x40 > allocsize)
    { printf(S1 ": room 28 secondary display list not as expected / no space: the cap stays closed\n"); return expanded; }
    for (t = 0; t < 8; t++)
    {   /* quad q: (0,1,2) (0,2,3) as the cap */
        s32 q = t / 2, a = q * 4, b = q * 4 + (t & 1 ? 2 : 1), cc = q * 4 + (t & 1 ? 3 : 2), cmd = t / 4, slot = t % 4;
        w1[cmd] |= (u32)((b << 4) | a) << (slot * 8);
        w0[cmd] |= (u32)cc << (slot * 4);
    }
    memmove(dst + cap + 24, dst + cap + 8, expanded - cap - 8);
    s1Put(dst + cap, 0x04000000u | ((u32)(S1B1_HOLE_NVTX - 1) << 20) | (u32)(S1B1_HOLE_NVTX * 16), 0x0e000000u + (u32)s_capVtxOff);
    s1Put(dst + cap + 8, w0[0], w1[0]);
    s1Put(dst + cap + 16, w0[1], w1[1]);
    s_capHole = 1;
    printf(S1 ": shaft cap drawn as Surface's frame with the open grate hole\n");
    return expanded + 16;
}

/* self-check probe: what the stage runs on now (stock or SurBunk) */
extern EnvironmentRecord *g_EnvironmentFoundp;
static EnvironmentRecord s_env;
static s32 s1TileRGB(StandTile *t, u32 id)
{
    s32 h;
    if (!t || t->id != id) return -1;
    h = (u16)t->mid.half;
    return (STAN_MID_NIB(h, 8) << 8) | (STAN_MID_NIB(h, 4) << 4) | STAN_MID_NIB(h, 0);
}
void portS1B1Probe(S1B1Probe *p)
{
    s32 stage = lvlGetCurrentStageToLoad();
    f32 sc = get_room_data_float2();
    memset(p, 0, sizeof *p);
    p->tile92 = p->tile93 = -1;
    p->grav = portS1B1Gravity();
    p->envOurs = g_EnvironmentFoundp == &s_env;
    if (stage == LEVELID_SURFACE)
    {
        PadRecord *pad = s1Pad(S1B1_EXIT_PAD, kSurfPad, sc);
        if (pad)
        {
            StandTile *a = pad->stan, *b = pad->stan;
            walkTilesBetweenPoints_NoCallback(&a, pad->pos.x, pad->pos.z, 3084.3f * sc, -2493.3f * sc);
            walkTilesBetweenPoints_NoCallback(&b, pad->pos.x, pad->pos.z, 3116.7f * sc, -2451.7f * sc);
            p->tile92 = s1TileRGB(a, 0x039012); p->tile93 = s1TileRGB(b, 0x039011);
        }
    }
    if (stage == LEVELID_BUNKER1)
    {
        PropDefHeaderRecord *h = g_CurrentSetup.propDefs;
        s32 n = 0, i;
        while (h && h->type != PROPDEF_END && n++ < 20000)
        {
            if (h->type == PROPDEF_DOOR)
            {
                ObjectRecord *o = (ObjectRecord *)h;
                if (o->prop && s1ShaftDoor(o->prop))
                {
                    u8 e[4];
                    set_color_shading_from_tile(o->prop, e);   /* the stock target (sub_GAME_7F0402B4 without the hook) */
                    e[0] >>= 1; e[1] >>= 1; e[2] >>= 1;
                    p->doorsFound++;
                    if (o->nextcol.r == e[0] && o->nextcol.g == e[1] && o->nextcol.b == e[2] && o->nextcol.a == e[3]) p->doorsStock++;
                    if (o->nextcol.r == 0 && o->nextcol.g == 0 && o->nextcol.b == 0 && o->nextcol.a == S1B1_DOOR_SHADE_A) p->doorsOurs++;
                }
            }
            { s32 w = sizepropdef(h); if (w <= 0) break; h = (PropDefHeaderRecord *)((u32 *)h + w); }
        }
        p->capHole = s_capHole && g_BgRoomInfo[S1B1_GRATE_ROOM].model_bin_loaded;
        p->grate = portS1B1Grate(p->gratePos, &p->grateFalling, &p->grateSurf, NULL);
        portS1B1GrateExpect(&p->grateWant[0], &p->grateWant[1]);
        if (g_BgRoomInfo[S1B1_GRATE_ROOM].vertices && g_BgRoomInfo[S1B1_GRATE_ROOM].usize_point_index_binary > 0)
        {
            u8 *d = (u8 *)g_BgRoomInfo[S1B1_GRATE_ROOM].vertices;
            const bg_room_data *rd = &ptr_bgdata_room_fileposition_list[S1B1_GRATE_ROOM];
            p->grateLoaded = 1;
            for (i = 0; i + 16 <= g_BgRoomInfo[S1B1_GRATE_ROOM].usize_point_index_binary; i += 16)
            {
                s16 *v = (s16 *)(d + i);
                f32 dy = (f32)v[1] + rd->pos.y - kBunkTop, dx = (f32)v[0] + rd->pos.x - kBunkCol[0];
                if (dy > -0.5f && dy < 0.5f && (dx > 125.0f || dx < -125.0f))
                {
                    if (d[i + 12] == 68) p->grateStock++;
                    if (d[i + 12] == S1B1_GRATE_COL) p->grateOurs++;
                }
            }
        }
    }
}

/* lv.c tick */
/* A stage starts with Bond unarmed and the gun pending in weapon_next_weapon: the switch lowers the (empty) hand,
 * loads the model over a few frames and raises the gun with its draw sound, ~28 ticks without a gun. Bunker X
 * Surface is one level: the gun is in his hand as he falls through the swap. Same steps as the switch
 * (gunfire.c SWITCH_LOWER .. SWITCH_RAISE, gun.c model load), done at once and without the draw sound. */
extern void used_to_load_1st_person_model_on_demand(GUNHAND hand);
extern void sub_GAME_7F0649D8(enum GUNHAND hand);
static void s1GunUp(void)
{
    struct hand *h = &g_CurrentPlayer->hands[GUNRIGHT];
    ITEM_IDS w = h->weapon_next_weapon;
    if (h->weaponnum != ITEM_UNARMED || w <= ITEM_UNARMED || h->weapon_action_state > GUN_ANIM_STATE_SWITCH_LOWER
        || g_CurrentPlayer->lock_hand_model[GUNRIGHT] || h->weaponnum_watchmenu >= 0)
    {
        printf(S1 ": gun: stock draw (weapon %d next %d state %d)\n", h->weaponnum, w, h->weapon_action_state);
        return;
    }
    g_CurrentPlayer->cur_item_weapon_getname = bondinvItemAvailable(ITEM_SNIPERRIFLE) ? ITEM_SNIPERRIFLE : ITEM_FIST;
    currentPlayerUnEquipWeaponWrapper(GUNRIGHT, w);
    g_CurrentPlayer->hand_invisible[GUNRIGHT] = -3;
    used_to_load_1st_person_model_on_demand(GUNRIGHT);
    if (!Gun_hand_without_item(GUNRIGHT) || g_CurrentPlayer->hand_item[GUNRIGHT] != w)
    {
        printf(S1 ": gun: model %d not loaded at once: stock draw\n", w);
        h->weapon_action_state = GUN_ANIM_STATE_SWITCH_HOLD; h->field_890 = 0.0f; h->field_88C = 0;
        return;
    }
    sub_GAME_7F0649D8(GUNRIGHT);
    g_CurrentPlayer->trigger_released = 0;
    h->weapon_action_state = GUN_ANIM_STATE_IDLE;
    h->weapon_current_animation = 0;
    h->field_890 = 0.0f; h->field_88C = 0;
    printf(S1 ": gun %d in hand through the swap (magazine %d)\n", w, h->weapon_ammo_in_magazine);
}

/* native: Surface's own record, as v4 does at the drop: once Bond is in the Bunker (objective d) with Surface's
 * objectives complete (the debrief at the helipad records Bunker 1 through the SurBunk entry) */
/* native: music by area - Surface's track (and wind) in Surface rooms 1..39 incl. the shaft, Bunker 1's in Bunker
 * rooms 40..64 and the connector 65..67; 1 s in the new area, then 1 s fade out, then the stock stage music init */
#define S1N_MUSIC_SETTLE 60
#define S1N_MUSIC_FADE 60
extern void musicTrack1FadeOut(f32 fadeTime);
extern void musicTrack3FadeOut(f32 fadeTime);
static s32 s1NatArea(void)
{
    StandTile *t = g_CurrentPlayer->field_488.current_tile_ptr_for_portals;
    s32 r = t ? (s32)t->room : (g_CurrentPlayer->prop->stan ? (s32)g_CurrentPlayer->prop->stan->room : 0);
    return r >= 40 && r <= 67 ? LEVELID_BUNKER1 : LEVELID_SURFACE;
}
static void s1NativeMusic(void)
{
    s32 a;
    if (g_CurrentPlayer->bonddead || g_CameraMode != CAMERAMODE_FP) return;   /* intro / exit cutscenes keep their music */
    a = s1NatArea();
    if (!s_natMusicArea) s_natMusicArea = LEVELID_SURFACE;
    if (s_natMusicFade)
    {
        s_natMusicFade -= g_ClockTimer;
        if (s_natMusicFade > 0) return;
        s_natMusicFade = 0;
        s_natMusicArea = s_natMusicWant;
        printf(S1 ": native: music -> %s\n", s_natMusicArea == LEVELID_BUNKER1 ? "Bunker 1" : "Surface");
        sub_GAME_7F0C11FC(s_natMusicArea);
        return;
    }
    if (a == s_natMusicArea) { s_natMusicT = 0; return; }
    if (a != s_natMusicWant) { s_natMusicWant = a; s_natMusicT = 0; }
    s_natMusicT += g_ClockTimer;
    if (s_natMusicT < S1N_MUSIC_SETTLE) return;
    s_natMusicT = 0;
    musicTrack1FadeOut(1.0f);
    musicTrack3FadeOut(1.0f);
    s_natMusicFade = S1N_MUSIC_FADE;
}
s32 portS1B1NativeMusicArea(void) { return s_natMusicArea ? s_natMusicArea : LEVELID_SURFACE; }

/* native: fog / visibility by area. Surface rooms: Surface's environment (stock). Bunker rooms + connector:
 * the environment v4's Bunker part had (Surface's sky / fog colours, z range scaled to Bunker's live size:
 * near ~9, far ~10800 world) and no near-fog fade of guards / props (Surface's snow fade; stock Bunker 1 has none).
 * bgfog.c fogLoadCurrentEnvironment passes every environment load through portS1B1NativeEnvFilter. */
#define S1N_ENV_SETTLE 15
static EnvironmentRecord s_natEnv;
extern EnvironmentRecord *g_EnvironmentMainp;
extern void fogLoadCurrentEnvironment(EnvironmentRecord *arg0);
EnvironmentRecord *portS1B1NativeEnvFilter(EnvironmentRecord *e)
{
    extern s32 portSurbunkNativeLive(void);
    if (!e || e == &s_natEnv || s_natEnvArea != LEVELID_BUNKER1 || !portSurbunkNativeLive()) return e;
    s_natEnv = *e;
    s_natEnv.Visibility.BlendMultiplier = e->Visibility.BlendMultiplier * 0.8629f;   /* S1B1_TU_KLIVE */
    s_natEnv.Visibility.FarFog = e->Visibility.FarFog * 0.8629f;   /* S1B1_TU_KLIVE */
    s_natEnv.Visibility.Nfd.NearFog = 0.0f;
    s_natEnv.Visibility.Nfd.MaxVisRange = 0.0f;
    s_natEnv.Visibility.Nfd.MaxObfuscationRange = 0.0f;
    return &s_natEnv;
}
s32 portS1B1NativeEnvArea(void) { return s_natEnvArea ? s_natEnvArea : LEVELID_SURFACE; }
static void s1NativeEnv(void)
{
    s32 a = s1NatArea();
    if (!s_natEnvArea) s_natEnvArea = LEVELID_SURFACE;
    if (a == s_natEnvArea) { s_natEnvT = 0; return; }
    if (a != s_natEnvWant) { s_natEnvWant = a; s_natEnvT = 0; }
    s_natEnvT += g_ClockTimer;
    if (s_natEnvT < S1N_ENV_SETTLE || !g_EnvironmentMainp) return;
    s_natEnvT = 0;
    s_natEnvArea = a;
    fogLoadCurrentEnvironment(g_EnvironmentMainp);
    printf(S1 ": native: environment -> %s (z range %.1f..%.1f vi, near fog %s)\n", a == LEVELID_BUNKER1 ? "Bunker" : "Surface",
           (a == LEVELID_BUNKER1 ? s_natEnv.Visibility.BlendMultiplier : g_EnvironmentMainp->Visibility.BlendMultiplier),
           (a == LEVELID_BUNKER1 ? s_natEnv.Visibility.FarFog : g_EnvironmentMainp->Visibility.FarFog), a == LEVELID_BUNKER1 ? "off" : "Surface's");
}

static void s1NativeTick(void)
{
    extern OBJECTIVESTATUS get_status_of_objective(s32 objectiveNum);
    s32 tmp = briefingpage, stock;
    if (lvlGetCurrentStageToLoad() == LEVELID_SURFACE && portS1B1EntrySelected())
    {
        s_natSession = 1;
        for (s32 i = 0; i < S1B1_NOBJ; i++) s_natFinal[i] = get_status_of_objective(i);
    }
    s1NativeMusic();
    s1NativeEnv();
    if (s_natSurfRec || lvlGetCurrentStageToLoad() != LEVELID_SURFACE || !portS1B1EntrySelected()) return;
    if (get_status_of_objective(S1B1_NSURF - 1) != OBJECTIVESTATUS_COMPLETE) return;
    s_natSurfRec = 1;
    if (!s1SurfAllComplete()) { printf(S1 ": native: in the Bunker, Surface objectives open (they count at the end)\n"); return; }
    stock = s1StockEntry(LEVELID_SURFACE);
    printf(S1 ": native: in the Bunker, all Surface objectives complete: Surface recorded\n");
    if (stock < 0) return;
    {
        extern void portMissionEndLog(s32 stage, s32 allcomplete);
        portMissionEndLog(LEVELID_SURFACE, 1);
        briefingpage = stock;
        end_of_mission_briefing();
        briefingpage = tmp;
    }
}

void portS1B1Tick(void)
{
    s32 stage = lvlGetCurrentStageToLoad();
    if (g_ClockTimer <= 0 || !g_CurrentPlayer || !g_CurrentPlayer->prop) return;
    { extern s32 portSurbunkNativeLive(void); if (portSurbunkNativeLive()) { s1NativeTick(); return; } }   /* SurBunk native: one level, no hand-over */
    if (S.surf && stage == LEVELID_SURFACE && S.phase == S_DROPPED)
    {
        f32 floor = kSurfFloor * get_room_data_float2();
        if (g_CurrentPlayer->bonddead) return;
        if (g_CurrentPlayer->field_70 - floor <= S1B1_HAND_H) { s1HandOver(); return; }
        if (g_CurrentPlayer->field_7C == 0.0f) S.stuck += g_ClockTimer; else S.stuck = 0;
        if (S.stuck > S1B1_STUCK_TICKS) { printf(S1 ": Bond stands above the hand-over height: hand-over now\n"); s1HandOver(); }
        return;
    }
    if (S.bunk && stage == LEVELID_BUNKER1 && !S.unfaded && g_CameraMode == CAMERAMODE_FP)
    {   /* the stage start fades in from black (bondview2.c, swirl camera); Bond is in the middle of his fall: no fade */
        S.unfaded = 1;
        currentPlayerSetFadeColour(0, 0, 0, 0.0f);
        currentPlayerSetFadeFrac(0.0f, 0.0f);
        s1GunUp();
        if (S.hudN > 0 && S.hudN <= 5 && S.hudIdx >= 0 && S.hudIdx < 5)
        {   /* Surface's bottom message ("objective ... completed") stays up for the rest of its time */
            memcpy(stringbuffer_lowerleft, S.hud, sizeof S.hud);
            status_bar_text_buffer_index = S.hudIdx; display_statusbar = S.hudN; g_CurrentPlayer->bondmesscnt = S.hudCnt;
        }
        if (S.topN > 0 && S.topN <= 2 && S.topIdx >= 0 && S.topIdx < 2)
        {   /* and the top one (mission text, e.g. "radio dish disabled") */
            memcpy(stringbuffer_top, S.top, sizeof S.top);
            upper_text_buffer_index = S.topIdx; display_upper_text_window = S.topN; upper_text_window_timer = S.topCnt;
        }
    }
    if (S.bunk && stage == LEVELID_BUNKER1 && S.unfaded) s1GrateTick();
    if (S.bunk && stage == LEVELID_BUNKER1 && !S.landed)
    {
        S.musicTicks += g_ClockTimer;
        if (g_CurrentPlayer->field_70 <= g_CurrentPlayer->stanHeight && g_CurrentPlayer->field_7C == 0.0f) s1Landed("landed");
        else if (S.musicTicks > S1B1_MUSIC_FAILSAFE) s1Landed("did not land within 10 s (failsafe)");
    }
}

/* bgfog.c fogLoadLevelEnvironment: Bunker 1 as part of SurBunk takes Surface's environment (sky, clouds,
 * fog): its room 30 (behind the exit door) is Surface's helipad / entrance area, the same model at 0.8629 of
 * Surface's live size (entrance tunnel fit, see port_s1b1check.c kTu*). Distances: Surface's are divided by its
 * visibility scale 0.2, Bunker 1's by 1.0, so z range / fog x 0.8629 x 5; the cloud plane through the same map.
 * The chr range fade stays off as in stock Bunker 1 (no NearFog record). */
#define S1B1_TU_KLIVE 0.8629f
#define S1B1_TU_YLIVE 364.8f          /* Bunker live y of Surface live y 0 through the entrance map */
extern EnvironmentRecord fog_tables[];
EnvironmentRecord *portS1B1Env(s32 level)
{
    EnvironmentRecord *e;
    f32 visS = 0.2f, visB = 1.0f, k;
    if (level != LEVELID_BUNKER1 || !(S.pending || S.bunkerPart) || !portS1B1EntrySelected() || !s1Solo()) return NULL;
    for (e = &fog_tables[0]; e->Id != 0 && e->Id != LEVELID_SURFACE; e++) {}
    if (e->Id != LEVELID_SURFACE) { printf(S1 ": Surface's environment not found: Bunker 1's own\n"); return NULL; }
    k = S1B1_TU_KLIVE * visB / visS;
    s_env = *e;
    s_env.Id = LEVELID_BUNKER1;
    s_env.Visibility.BlendMultiplier = e->Visibility.BlendMultiplier * k;
    s_env.Visibility.FarFog = e->Visibility.FarFog * k;
    s_env.Visibility.Nfd.NearFog = 0.0f;
    s_env.Visibility.Nfd.MaxVisRange = 0.0f;
    s_env.Visibility.Nfd.MaxObfuscationRange = 0.0f;
    s_env.Sky.CloudRepeat = S1B1_TU_YLIVE + e->Sky.CloudRepeat * 0.8629f;   /* S1B1_TU_KLIVE */
    printf(S1 ": Bunker 1 under Surface's sky / fog (z range %.1f..%.1f, clouds at %.0f)\n",
           s_env.Visibility.BlendMultiplier, s_env.Visibility.FarFog, s_env.Sky.CloudRepeat);
    return &s_env;
}

/* lv.c unload and mp_music.c stage-load music init: 1 = leave the music alone */
s32 portS1B1KeepMusic(void) { return S.keepMusic; }

/* bondview_r.c after the intro walk: 1 = no intro cinema / swirl */
s32 portS1B1StartPad(void)
{
    if (!S.bunk || !S.pending || lvlGetCurrentStageToLoad() != LEVELID_BUNKER1) return 0;
    printf(S1 ": Bunker 1 without its intro\n");
    return 1;
}

/* bondview_r.c, the spawn: Bond in the air in Bunker's vent shaft */
void portS1B1Spawn(struct coord3d *pos, StandTile **stan, f32 *stanh, f32 *look)
{
    f32 sc, tx, tz, feet, maxfeet;
    StandTile *walk;
    if (!S.bunk || !S.pending || lvlGetCurrentStageToLoad() != LEVELID_BUNKER1 || !stan || !*stan) return;
    S.pending = 0;
    sc = get_room_data_float2();
    /* Bond's eye through the shaft map; x/z kept over the corridor floor (he lands where Surface's floor was) */
    tx = clampf(S.eye[0], kBunkCol[0] - kBunkCol[2], kBunkCol[0] + kBunkCol[2]) * sc;
    tz = clampf(S.eye[2], kBunkCol[1] - kBunkCol[3], kBunkCol[1] + kBunkCol[3]) * sc;
    walk = *stan;
    walkTilesBetweenPoints_NoCallback(&walk, pos->x, pos->z, tx, tz);
    if (walk && isPointInsideTriStandTileUnscaled_Maybe(walk, tx, tz))
    {
        *stan = walk; pos->x = tx; pos->z = tz; S.spawnOk = 1;
    }
    else printf(S1 ": no floor under the mapped x/z (%.0f %.0f): Bond over the stock spawn pad\n", tx / sc, tz / sc);
    *stanh = bondviewYPositionRelated(*stan, pos->x, pos->z);
    maxfeet = kBunkTop * sc - S.eyeh - 8.0f * sc;   /* eye under the shaft cap */
    feet = clampf(S.eye[1] * sc - S.eyeh, *stanh, maxfeet);
    S.spawnFeet = feet;
    g_CurrentPlayer->field_70 = feet;
    pos->y = S.eyeh + feet;
    g_CurrentPlayer->field_7C = S.vy;
    g_CurrentPlayer->vv_verta = S.verta;
    *look = S.theta * M_TAU_F / 360.0f;
    printf(S1 ": Bond in Bunker's vent shaft at %.0f %.0f %.0f (authored), room %d, feet %.0f above the floor (floor %.0f authored %.0f), vy %.2f\n",
           pos->x / sc, pos->y / sc, pos->z / sc, *stan ? (s32)(*stan)->room : -1, feet - *stanh, *stanh, kBunkFloor, S.vy);
}

/* front.c: our entry picked in Mission Select / a stage started from the menu */
void portS1B1MenuPicked(void) { S.bunkerPart = 0; S.pending = 0; S.keepMusic = 0; S.menuPicked = 1; }
void portS1B1MenuStart(void) { S.bunkerPart = 0; S.pending = 0; S.keepMusic = 0; }
/* front.c load_briefing_text_for_stage: v4 - our entry always loads its own (Surface's) briefing file, then
 * portS1B1PatchBriefing gives it the combined objectives and pages (the debrief after the Bunker part too) */
s32 portS1B1BriefPage(s32 page) { return page; }

/* tests / diagnostics */
s32 portS1B1State(s32 *phase, s32 *pending, s32 *bunk, s32 *landed, s32 *keep, s32 *spawnOk, f32 *spawnFeet)
{
    if (phase) *phase = S.phase;
    if (pending) *pending = S.pending;
    if (bunk) *bunk = S.bunk;
    if (landed) *landed = S.landed;
    if (keep) *keep = S.keepMusic;
    if (spawnOk) *spawnOk = S.spawnOk;
    if (spawnFeet) *spawnFeet = S.spawnFeet;
    return S.surf;
}
