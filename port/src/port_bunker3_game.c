/**
 * port_bunker3_game.c - v27 Bunker 3 mission layer (Main) on top of the designer's
 * port_bunker3.c (geometry, doors, cameras, alarms, gratings, named pads).
 *
 * Single player only, the Mission Select entry "Bunker 3" (portBunker3SetActive only for it).
 * Runtime hooks only; the ROM setup records are never written (we publish copies).
 *  - setup: stock guards not expanded (and with them the 81 objects they carry), the stock
 *    Natalya / alarm-spawner / exit background lists idle (ai_24..27 = 0x1000..0x1003, our exit
 *    list in 0x1003), the intro copy adds a silenced PP7 + 9 mm (and the camera from 00 Agent),
 *    own records: one body armour at Z1_cover1, objectives O1-O9 (watch menus 0-8); no keys
 *    (v28.5.1: the v27 keys 0x4 / 0x8 for the stock Bunker 2 start room lay on S3_start since v28 and
 *    were picked up at once - no Bunker 3 door takes a key, check_v2851_keys.py)
 *  - tick: alarm latch (the panel only stops the sound), alarm squad (T4_spawn, 2 s apart),
 *    interactions O4/O5/O6, rooms O8/O9, the O7 prisoner (port_bunker3_rules.c state machine,
 *    plan v3 surround, rescue window, execution + timed mine at Bond), civilian fail
 *  - hooks: objective status / text, grenade gate, offscreen travel factor, mine velocity,
 *    camera photo, menu entry, no save writes for Bunker 3.
 * Rules (numbers, state machine, plans, ballistics) are engine-free in port_bunker3_rules.c
 * and harness-tested (port/tools/bunker3_v27/test.sh).
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/prop.h"
#include "game/loadobjectmodel.h"
#include "game/chrai.h"
#include "game/chraction.h"
#include "game/propobj.h"
#include "game/lv.h"
#include "game/chr.h"
#include "game/model.h"
#include "game/player.h"
#include "game/front.h"
#include "port_bunker3.h"
#include "port_bunker3_rules.h"
#include "port_animext.h"
#include "port_animloop.h"   /* v28.3: loops from portAnimExtIsLoop */
#include "port_bunker3_npc.h"
#include "port_bunker3_guards.h"

/* the port's <string.h> / <math.h> are the minimal libultra ones */
extern void *memset(void *, int, size_t);
extern char *strncpy(char *, const char *, size_t);
extern float fabsf(float);
extern float atan2f(float, float);

extern f32 get_room_data_float2(void);
extern void hudmsgBottomShow(char *mess);
extern s32 get_civilian_casualties(void);
extern void inc_cur_civilian_casualties(void);
extern void increment_num_kills_display_text_in_MP(void);
extern bool alarmIsActive(void);
extern u16 joyGetButtonsPressedThisFrame(s32 controller, u16 mask);
extern s32 getPlayerCount(void);
extern s32 portLangIsDe(void);
extern s32 briefingpage;
extern s32 plot_course_for_actor(ChrRecord *self, coord3d *arg1, StandTile *stan, SPEED speed);
extern bool handles_shot_actors(ChrRecord *self, s32 hitpart, coord3d *vector, s32 weaponid, bool isPlayer);
extern bool actor_aim_at_actor(ChrRecord *self, s32 attack_type, s32 b);
extern void chrlvThrowGrenade(ChrRecord *self, PropRecord *prop, GUNHAND hand, s32 startframe);
extern PropRecord *chrGiveWeapon(ChrRecord *self, s32 PropID, ITEM_IDS ItemID, s32 flags);
extern PropRecord *chrSpawnAtPad(ChrRecord *self, s32 bodynum, s32 headnum, s32 padid, AIListRecord *ailist, s32 flags);
extern bool chrGoToPad(ChrRecord *self, s32 padid, SPEED speed);
extern bool check_if_able_to_then_kneel(ChrRecord *self);
extern bool chrIsDead(ChrRecord *self);
extern bool chrHasStoppedOrPatroling(ChrRecord *self);
extern void chrStopFiring(ChrRecord *self);
extern void chrDropItems(ChrRecord *self);
extern void chrlvIdleAnimationRelated(ChrRecord *self, f32 duration);
extern void modelSetAnimationWithMerge(Model *model, ModelAnimation *anim, s32 flip, f32 startframe, f32 speed, f32 merge, s32 arg6);
extern f32 animation_rate;
extern s32 g_ClockTimer;
extern void portB3vTick(void);    /* v28 port_b3v28_game.c */
extern void portB3vSetup(void);

/* own props (prop_count.py reads these) */
#define B3G_OWN_KEYS 0                /* v28.5.1: no keys (v27-v28.5: 2, keys 0x4 + 0x8 on Bond's start pad) */
#define B3G_OWN_ARMOUR 1
#define B3G_OWN_MINE 1
#define B3G_START_PAD 49              /* the stock intro spawn pad (Bond's start room 40) */
#define B3G_TEXT_OBJ 0x300            /* LSEVB slots 0x300.. (ours, answered before the bank) */
#define B3G_TEXT_MENU 0x3F0           /* LTITLE slot: "Bunker 3" */
#define B3G_PRISONER_BODY BODY_Civilian_2
#define B3G_PRISONER_HEAD BODY_Male_Karl
#define B3G_USE_BG 100.0f             /* interaction radius (BG) */
#define B3G_SEE_BG 809.0f             /* 15 m: a guard sees the prisoner (plus a clear line) */
#define B3G_ARRIVE_BG 40.0f
#define B3G_RING_BG 75.5f             /* 140 cm ring / brake distance (plan v3, anim 48 travel) */
#define B3G_DATA_TICKS (3 * B3R_TICKS)
/* v28 (NPC plan v7 4.2): no 20 s surround limit any more - the ring waits for its 4 guards */
#define B3G_VIEW_BG 60.0f             /* v28: Bond 'at the view pad' (O7_ambN_view / Z1_view_a/b) */
#define B3G_EXEC_FORCE_TICKS 30       /* shots first; then the executed death is forced */

static const char *const kObjEn[B3R_NOBJ] = {
    "Destroy all security cameras\n", "Destroy all alarm panels\n", "Do not trigger the alarm\n",
    "Shut down the ventilation\n", "Photograph the wiring diagram\n", "Download the data\n",
    "Free the prisoner\n", "Reach the command bunker\n", "Exit the bunker\n" };
static const char *const kObjDe[B3R_NOBJ] = {
    "Alle \334berwachungskameras zerst\366ren\n", "Alle Alarmanlagen zerst\366ren\n", "Keinen Alarm ausl\366sen\n",
    "L\374ftung abschalten\n", "Schaltplan fotografieren\n", "Daten herunterladen\n",
    "Gefangenen befreien\n", "Kommandobunker erreichen\n", "Bunker verlassen\n" };

/* v27.1: briefing pages (Background, M, Q Branch, Moneypenny) in LSEVB 0x310..0x313 */
#define B3G_TEXT_BRIEF 0x310
static const char *const kBriefEn[4] = {
    "The Severnaya complex has a third bunker level below the satellite control centre: "
    "barracks, mess, armoury, ventilation and generator rooms and a command bunker. "
    "A Western agent is held in its cells.\n",
    "Get in unseen. Destroy the security cameras and alarm panels, shut down the ventilation, "
    "photograph the wiring diagram and download the data. Free the prisoner and bring him out "
    "alive: if the alarm sounds while he is with you, they will kill him. "
    "Technicians and civilians must not be harmed.\n",
    "Your silenced PP7, 007, and from 00 Agent up a camera for the wiring diagram. The guards change shifts, so "
    "some will be asleep in the barracks - let them sleep.\n",
    "Do try to come back in one piece, James.\n" };
static const char *const kBriefDe[4] = {
    "Unter dem Satelliten-Kontrollzentrum von Severnaya liegt eine dritte Bunkerebene: "
    "Unterk\374nfte, Kantine, Waffenkammer, L\374ftungs- und Generatorr\344ume und ein Kommandobunker. "
    "In den Zellen wird ein westlicher Agent festgehalten.\n",
    "Dringen Sie unbemerkt ein. Zerst\366ren Sie die \334berwachungskameras und Alarmanlagen, schalten "
    "Sie die L\374ftung ab, fotografieren Sie den Schaltplan und laden Sie die Daten herunter. Befreien "
    "Sie den Gefangenen und bringen Sie ihn lebend hinaus: Geht der Alarm los, w\344hrend er bei Ihnen "
    "ist, wird er erschossen. Techniker und Zivilisten d\374rfen nicht verletzt werden.\n",
    "Ihre schallged\344mpfte PP7, 007, und ab 00 Agent eine Kamera f\374r den Schaltplan. Die Wachen arbeiten in "
    "Schichten, einige schlafen in den Unterk\374nften - lassen Sie sie schlafen.\n",
    "Kommen Sie bitte heil zur\374ck, James.\n" };
void portBunker3PatchBriefing(u16 *brief, u16 *obj, s32 nobj) {
    for (s32 k = 0; k < 4; k++) brief[k] = (u16)getStringID(LSEVB, B3G_TEXT_BRIEF + k);
    for (s32 o = 0; o < nobj; o++) {
        obj[2 * o] = o < B3R_NOBJ ? (u16)getStringID(LSEVB, B3G_TEXT_OBJ + o) : 0;
        obj[2 * o + 1] = o < B3R_NOBJ ? (u16)b3rObjMinDiff(o) : 0;
    }
    printf("bunker3: briefing: own pages 0x%x-0x%x, objectives O1-O%d\n", B3G_TEXT_BRIEF, B3G_TEXT_BRIEF + 3, B3R_NOBJ);
}

static u8 kIdleAi[] = { label(0x00) ai_sleep goto_first(0x00) ai_list_end };
/* the stock exit (ai_27, 0x1003) needs Natalya; ours: all objectives complete (O9 = Bond in S1
 * after all others), then the stock fade + level end. The pad is patched at setup (offset 6..7). */
static u8 s_exitAi[] = {
    label(0x04) ai_sleep if_bond_is_dead(0x3e) if_bond_in_room_with_pad(0x0000, 0x2a) goto_first(0x04)
    label(0x2a) if_objective_all_completed(0x2b) goto_first(0x04)
    label(0x2b) bond_disable_damage_and_pickups hud_hide_and_lock_controls_and_pause_mission_time(0x00) screen_fade_to_black
    label(0x08) ai_sleep if_screen_fade_completed(0x2c) goto_first(0x08)
    label(0x2c) exit_level
    label(0x3e) ai_sleep goto_first(0x3e)
    ai_list_end };

typedef struct { PropRecord *p; s32 pad; s32 arrived; } B3GChr;
static struct {
    s32 live, diff, now, setupOk;
    s32 skipGuards;
    f32 s;                               /* BG -> world */
    s32 tplBody, tplHead;
    s32 pad[B3_NROUTE], padT4, padAlarm[5], padCell, padL3, padG2, padG5, padCover, padAmb[B3_NAMB][6], padView[B3_NAMB + 2];   /* amb: kneel brake g1..g4; v28 views amb1..3, Z1_view_a/b */
    s32 roomB1, roomS1, roomZ1, roomG2;
    B3Surround plan[B3_NROUTE];
    B3AlarmLatch alarm;
    B3Squad squad; B3GChr sq[4];
    s32 padT3, reinfT0, reinfArmed, reinfDone, reinfNext, reinfPad, reinfFrom; B3GChr rf[2];   /* v27.2 */
    B3Prisoner pr; PropRecord *pp; s32 next, goal, kneelAnim, standT, kneeling;
    B3GChr ring[4]; s32 ringN, ringT, ambDone[B3_NAMB], ambActive;
    s32 execT, mineT; PropRecord *mineBy; s32 mineDone;
    s32 ventOff, photo, data, dataT, b1, inS1, civ0;
    s32 msgFail;
} G;

static s32 b3gOn(void) { return G.live && portBunker3Active() && portBunker3SetupLive(); }
s32 portBunker3SkipGuards(void) { return G.skipGuards && portBunker3Active(); }
/* v27.1: only the stock Bunker 2 guard records are skipped; ours (b3gdAppend) come after them */
s32 portBunker3SkipGuardRec(const void *rec) {
    if (!portBunker3SkipGuards()) return 0;
    const u32 *first = b3gdFirstWord() >= 0 ? portBunker3DefAt(b3gdFirstWord()) : NULL;
    return !first || (const u32 *)rec < first;
}

/* ------------------------------------------------------------------ menu / stage selection */
s32 portBunker3MenuEntry(void) {
    for (s32 i = 0; mission_folder_setup_entries[i].folder_text_preset; i++)
        if (mission_folder_setup_entries[i].folder_text_preset == getStringID(LTITLE, B3G_TEXT_MENU)) return i;
    return -1;
}
void portBunker3GameSelectStage(s32 stage) {
    s32 on = stage == LEVELID_BUNKER2 && briefingpage >= 0 && briefingpage == portBunker3MenuEntry() && getPlayerCount() == 1;
    if (on != portBunker3Active()) printf("bunker3: mission %s\n", on ? "Bunker 3 (Mission Select entry)" : "stock");
    portBunker3SetActive(on);
}
s32 portBunker3SuppressSave(void) { return briefingpage >= 0 && briefingpage == portBunker3MenuEntry(); }

const char *portBunker3Lang(s32 slot) {
    if (slot == (s32)getStringID(LTITLE, B3G_TEXT_MENU)) return "Bunker 3\n";   /* level name: English in every language */
    if (!portBunker3Active() && !portBunker3SuppressSave()) return NULL;   /* in the game, or our entry in the menus (briefing) */
    if (slot >= (s32)getStringID(LSEVB, B3G_TEXT_OBJ) && slot < (s32)getStringID(LSEVB, B3G_TEXT_OBJ + B3R_NOBJ))
        return (portLangIsDe() ? kObjDe : kObjEn)[slot - getStringID(LSEVB, B3G_TEXT_OBJ)];
    if (slot >= (s32)getStringID(LSEVB, B3G_TEXT_BRIEF) && slot < (s32)getStringID(LSEVB, B3G_TEXT_BRIEF + 4))
        return (portLangIsDe() ? kBriefDe : kBriefEn)[slot - getStringID(LSEVB, B3G_TEXT_BRIEF)];
    return NULL;
}

/* ------------------------------------------------------------------ setup */
static PropDefHeaderRecord *nextDef(PropDefHeaderRecord *h) { return (PropDefHeaderRecord *)((u32 *)h + sizepropdef(h)); }
/* v28.5.1: the intro records are walked and written the INTRO_TYPE way (port_bunker3_rules.h b3rIntro*) */
_Static_assert(sizeof(struct SetupIntroSpawn) == 3 * 4 && sizeof(struct SetupIntroItem) == 4 * 4 && sizeof(struct SetupIntroAmmo) == 4 * 4
               && sizeof(struct SetupIntroSwirl) == 8 * 4 && sizeof(struct SetupIntroAnim) == 2 * 4 && sizeof(struct SetupIntroCuff) == 2 * 4
               && sizeof(struct SetupIntroCamera) == 10 * 4 && sizeof(struct SetupIntroWatch) == 3 * 4, "b3rIntroWords = bondtypes.h");
_Static_assert(INTROTYPE_SPAWN == B3R_INTRO_SPAWN && INTROTYPE_ITEM == B3R_INTRO_ITEM && INTROTYPE_AMMO == B3R_INTRO_AMMO
               && INTROTYPE_CREDITS == B3R_INTRO_CREDITS && INTROTYPE_END == B3R_INTRO_END, "intro type numbers");
static void setupIntro(void) {
    static u32 s_intro[512];
    u32 extra[12]; s32 ne = 0, n;
    if (!g_CurrentSetup.intro) { printf("bunker3: intro missing; no start weapons added\n"); return; }
    {   /* the start weapons: silenced PP7 + 56 rounds, the camera from the photo objective's difficulty up */
        struct SetupIntroItem it = { .type = (s32)b3rIntroTypeWord(INTROTYPE_ITEM), .item_right = ITEM_WPPKSIL, .item_left = -1 };
        struct SetupIntroAmmo am = { .type = (s32)b3rIntroTypeWord(INTROTYPE_AMMO), .ammo_type = AMMO_9MM, .ammo_amount = 56 };
        memcpy(extra + ne, &it, sizeof it); ne += sizeof it / 4;
        memcpy(extra + ne, &am, sizeof am); ne += sizeof am / 4;
        if (G.diff >= b3rObjMinDiff(4)) { struct SetupIntroItem cam = { .type = (s32)b3rIntroTypeWord(INTROTYPE_ITEM), .item_right = ITEM_CAMERA, .item_left = -1 }; memcpy(extra + ne, &cam, sizeof cam); ne += sizeof cam / 4; }
    }
    n = b3rIntroRebuild((const u32 *)g_CurrentSetup.intro, s_intro, (s32)(sizeof s_intro / 4), extra, ne);
    if (n < 0) { printf("bunker3: intro record unreadable; no start weapons added\n"); return; }
    printf("bunker3: intro: stock records kept (camera, watch, spawn, swirl), %d start records added, %d words\n", ne == 12 ? 3 : 2, n);
    g_CurrentSetup.intro = (void *)s_intro;
}
static void setupAi(void) {
    static AIListRecord s_ai[256];
    s32 n = 0, idled = 0;
    if (!g_CurrentSetup.ailists) return;
    while (g_CurrentSetup.ailists[n].ailist && n < 254) n++;
    memcpy(s_ai, g_CurrentSetup.ailists, (n + 1) * sizeof *s_ai);
    for (s32 i = 0; i < n; i++) {
        s32 id = s_ai[i].ID;
        if (id == 0x1000 || id == 0x1001 || id == 0x1002) { s_ai[i].ailist = (AIRecord *)kIdleAi; idled++; }   /* Natalya text, alarm spawner (ai_25), countdown */
        if (id == 0x1003) { s_ai[i].ailist = (AIRecord *)s_exitAi; idled++; }                              /* exit */
    }
    s_exitAi[6] = (u8)(G.pad[B3_NROUTE - 1] >> 8); s_exitAi[7] = (u8)G.pad[B3_NROUTE - 1];   /* if_bond_in_room_with_pad(S1 exit) */
    g_CurrentSetup.ailists = s_ai;
    printf("bunker3: ai lists: %d of 0x1000-0x1003 replaced (ai_25 alarm spawner idle, exit = room of O7_route33 with all objectives)\n", idled);
}
static void setupDefs(void) {
    PropDefHeaderRecord *h, *objTpl = NULL, *objEnd = NULL, *armTpl = NULL;
    PropDefHeaderRecord *gTpl = NULL, *wTpl = NULL, *hTpl = NULL;
    s32 w, startPad;
    /* v28: since ef70147 the live list holds only Bunker 3 records; the templates come from the stock list */
    extern PropDefHeaderRecord *portBunker3StockDefs(void);
    PropDefHeaderRecord *h0 = portBunker3StockDefs();
    if (!h0) h0 = g_CurrentSetup.propDefs;
    startPad = portBunker3PadByName("S3_start");   /* v28: Bond spawns on S3_start (stock pad 49 is Bunker 2 padding now) */
    if (startPad < 0) startPad = B3G_START_PAD;
    for (h = h0; h->type != PROPDEF_END; h = nextDef(h)) {
        if (h->type == PROPDEF_GUARD && !G.tplBody && ((GuardRecord *)h)->chrnum != 0) { G.tplBody = ((GuardRecord *)h)->BodyID; G.tplHead = ((GuardRecord *)h)->HeadID; gTpl = h; }
        if (h->type == PROPDEF_COLLECTABLE && !wTpl && (((ObjectRecord *)h)->flags & PROPFLAG_ASSIGNEDTOCHR)) wTpl = h;
        if (h->type == PROPDEF_HAT && !hTpl && (((ObjectRecord *)h)->flags & PROPFLAG_ASSIGNEDTOCHR)) hTpl = h;
        if (h->type == PROPDEF_OBJECTIVE_START && !objTpl) objTpl = h;
        if (h->type == PROPDEF_OBJECTIVE_END && !objEnd) objEnd = h;
        if (h->type == PROPDEF_ARMOUR && !armTpl) armTpl = h;
    }
    b3gdAppend(gTpl, wTpl, hTpl);   /* v27.1: the guard plan v3 rows of this difficulty */
    if (armTpl && G.padCover >= 0) {
        u32 buf[64]; s32 n = sizepropdef(armTpl);
        if (n <= 64) { memcpy(buf, armTpl, n * 4); ((ObjectRecord *)buf)->pad = (s16)G.padCover; ((ObjectRecord *)buf)->flags2 &= ~0xF0u; portBunker3AppendDefs(buf, n); }
    }
    if (!objTpl || !objEnd || sizepropdef(objTpl) != (s32)(sizeof(struct objective_entry) / 4) || sizepropdef(objEnd) != 1) {
        printf("bunker3: objective template mismatch; stock objectives stay\n"); return;
    }
    for (s32 o = 0; o < B3R_NOBJ; o++) {
        u32 buf[8];
        struct objective_entry *e = (struct objective_entry *)buf;
        memcpy(buf, objTpl, sizeof *e);
        e->menu = (enum WATCH_BRIEFING_PAGE)o; e->text = (u16)getStringID(LSEVB, B3G_TEXT_OBJ + o); e->difficulty = (s8)b3rObjMinDiff(o);
        memcpy(buf + sizeof *e / 4, objEnd, 4);
        w = portBunker3AppendDefs(buf, sizeof *e / 4 + 1);
        if (w < 0) { printf("bunker3: objective %d not appended\n", o + 1); return; }
    }
    printf("bunker3: own records: no keys (start pad %d), body armour on Z1_cover1 (pad %d), objectives O1-O9 (Agent %d, Secret Agent %d, 00 Agent %d, 007 %d)\n",
           startPad, G.padCover, b3rObjCount(0), b3rObjCount(1), b3rObjCount(2), b3rObjCount(3));
}
static s32 padByName(const char *n) { s32 p = portBunker3PadByName(n); if (p < 0) printf("bunker3: pad %s missing\n", n); return p; }
void portBunker3GameSetup(void) {
    char nm[32];
    s32 ok = 1;
    memset(&G, 0, sizeof G);
    if (!portBunker3Active() || !portBunker3SetupLive() || getPlayerCount() != 1) return;
    G.live = 1; G.diff = lvlGetSelectedDifficulty(); if (G.diff > DIFFICULTY_007) G.diff = DIFFICULTY_007;
    G.s = get_room_data_float2(); G.skipGuards = 1; G.tplBody = 0;
    b3gdReset(G.diff);
    for (s32 i = 0; i < B3_NROUTE; i++) { sprintf(nm, "O7_route%02d", i + 1); ok &= (G.pad[i] = padByName(nm)) >= 0; }
    ok &= (G.padT4 = padByName("T4_spawn")) >= 0;
    G.padT3 = padByName("T3_spawn");
    for (s32 i = 1; i <= 4; i++) { sprintf(nm, "Z1_alarm%d", i); ok &= (G.padAlarm[i] = padByName(nm)) >= 0; }
    ok &= (G.padCell = padByName("Z1_objective1")) >= 0;
    ok &= (G.padL3 = padByName("L3_objective1")) >= 0; ok &= (G.padG2 = padByName("G2_objective1")) >= 0; ok &= (G.padG5 = padByName("G5_objective1")) >= 0;
    G.padCover = padByName("Z1_cover1");
    for (s32 a = 0; a < B3_NAMB; a++) {
        static const char *const sfx[6] = { "kneel", "brake", "guard1", "guard2", "guard3", "guard4" };
        for (s32 k = 0; k < 6; k++) { sprintf(nm, "O7_amb%d_%s", a + 1, sfx[k]); ok &= (G.padAmb[a][k] = padByName(nm)) >= 0; }
    }
    for (s32 a = 0; a < B3_NAMB + 2; a++) {   /* v28: optional - without a view pad only the line of sight counts */
        if (a < B3_NAMB) sprintf(nm, "O7_amb%d_view", a + 1); else sprintf(nm, "Z1_view_%c", 'a' + a - B3_NAMB);
        G.padView[a] = padByName(nm);
    }
    G.roomB1 = portBunker3RoomByKey("B1"); G.roomS1 = portBunker3RoomByKey("S1"); G.roomZ1 = portBunker3RoomByKey("Z1"); G.roomG2 = portBunker3RoomByKey("G2");
    ok &= G.roomB1 >= 0 && G.roomS1 >= 0;
    G.setupOk = ok;
    if (ok) {
        f32 pos[B3_NROUTE][3]; f32 inv = 1.0f / G.s;
        for (s32 i = 0; i < B3_NROUTE; i++) { PadRecord *p = &g_CurrentSetup.pads[G.pad[i]]; pos[i][0] = p->pos.x * inv; pos[i][1] = p->pos.y * inv; pos[i][2] = p->pos.z * inv; }
        b3rSurroundPlan((const f32 (*)[3])pos, G.plan);
    }
    setupDefs(); setupIntro(); if (ok) setupAi();
    portB3vSetup();   /* v28 */
    b3rAlarmReset(&G.alarm); b3rPrisonerReset(&G.pr, G.diff); G.squad.n = 0;
    G.civ0 = get_civilian_casualties();
    printf("bunker3: game setup live: difficulty %d, %d objectives, stock guards off (plan v3 guards on), prisoner %s, pads %s, guard template body %d head %d\n",
           G.diff, b3rObjCount(G.diff), b3rPrisonerFreeable(G.diff) ? "freeable (O7)" : "stays locked (Agent)", ok ? "ok" : "MISSING (O7/exit off)", G.tplBody, G.tplHead);
}

/* ------------------------------------------------------------------ helpers */
static PropRecord *bondProp(void) { return g_CurrentPlayer ? g_CurrentPlayer->prop : NULL; }
static s32 roomOf(PropRecord *p) { return p && p->stan ? p->stan->room : -1; }
static PadRecord *padRec(s32 id) { return isNotBoundPad(id) ? &g_CurrentSetup.pads[id] : (PadRecord *)&g_CurrentSetup.boundpads[getBoundPadNum(id)]; }
static f32 dxz(const coord3d *a, const coord3d *b) { f32 x = a->x - b->x, z = a->z - b->z; return sqrtf(x * x + z * z); }
static s32 near(PropRecord *p, s32 pad, f32 bg) {
    PadRecord *r;
    if (!p || pad < 0) return 0;   /* v28.1: a missing pad (LD rename) is never near; padRec(-1) read pads[-1] */
    r = padRec(pad);
    return dxz(&p->pos, &r->pos) < bg * G.s && fabsf(p->pos.y - r->pos.y) < 150.0f * G.s;
}
static ChrRecord *chrOf(PropRecord *p) { return p && p->type == PROP_TYPE_CHR ? p->chr : NULL; }
static s32 alive(PropRecord *p) { ChrRecord *c = chrOf(p); return c && c->prop == p && c->model && c->actiontype != ACT_DIE && c->actiontype != ACT_DEAD; }
static void say(const char *t) { static char b[96]; strncpy(b, t, sizeof b - 1); hudmsgBottomShow(b); printf("bunker3: hud: %s\n", t); }
static void setAi(ChrRecord *c, s32 id) { c->ailist = ailistFindById(id); c->aioffset = 0; c->sleep = 0; }
static ModelAnimation *ext(s32 id) { return id < PORT_ANIMEXT_ANIM_COUNT ? portAnimExtAnim(id) : NULL; }
static void actAnim(ChrRecord *c, ModelAnimation *a, s32 loop) {
    chrStopFiring(c);
    modelSetAnimation(c->model, a, 0, 0.0f, 0.5f, 16.0f);
    (void)loop;   /* v28.3: the loop comes from the anim itself (portAnimExtIsLoop, Animation Bot b5d2935), not the caller */
    portAnimExtStartLoop(c->model, a);
    c->chrflags &= ~CHRFLAG_02000000;
    c->actiontype = ACT_ANIM;
    c->act_anim.unk02c = 0; c->act_anim.holdLastFrame = 1; c->act_anim.playSfx = 0; c->act_anim.idleOnEnd = 0; c->act_anim.noTranslate = 0;
    c->sleep = 0;
}
static s32 animDone(ChrRecord *c, ModelAnimation *a) { return !a || objecthandlerGetModelAnim(c->model) != a || modelGetAnimFrame(c->model) >= modelGetAnimEndFrame(c->model) - 0.5f; }
/* a line of sight on the floor (doors block) and within 15 m */
static s32 sees(PropRecord *from, PropRecord *to) {
    StandTile *t = from->stan;
    if (!t || !to->stan || dxz(&from->pos, &to->pos) > B3G_SEE_BG * G.s || fabsf(from->pos.y - to->pos.y) > 150.0f * G.s) return 0;
    return stanTestLineUnobstructed(&t, from->pos.x, from->pos.z, to->pos.x, to->pos.z, CDTYPE_DOORS, 0.0f, 1.0f, 0.0f, 1.0f) != 0;
}
/* v27.1: the alarm squad has the plan v3 types (b3nSquadType: 2 standard, then Spetsnaz) */
static PropRecord *spawnGuard(s32 pad, s32 flags, s32 type) {
    const B3NpcType *t = b3nType(type);
    PropRecord *np = chrSpawnAtPad(NULL, t->body, t->head, pad, (AIListRecord *)kIdleAi, flags);
    if (!np || !np->chr) return NULL;
    np->chr->padpreset1 = -1; np->chr->chrpreset1 = -1;
    if (t->weaponProp >= 0) chrGiveWeapon(np->chr, t->weaponProp, t->item, 0);
    b3gdApplyType(np->chr, type, G.diff);
    return np;
}
static s32 isOurs(PropRecord *p) {
    if (p == G.pp) return 1;
    return 0;
}
/* the prisoner's sprint: anim 51 and the stock sprint at the same tunable factor */
static void prisonerSpeed(s32 fast) {
    ChrRecord *c = chrOf(G.pp);
    if (c && c->model) modelSetAnimPlaySpeed(c->model, animation_rate * (fast ? B3_PRISONER_SPEED_FACTOR : 1.0f), 0.0f);
}
f32 portBunker3MoveFactor(void *chr) {
    ChrRecord *c = chr;
    extern f32 portB3vMoveFactor(void *chr);   /* v28.2: heavy walk 59 */
    if (!G.live || !G.pp || !c || c->prop != G.pp) return G.live ? portB3vMoveFactor(chr) : 1.0f;
    return (G.pr.state == B3P_STANDUP || G.pr.state == B3P_ESCAPING || G.pr.state == B3P_SURROUND) ? B3_PRISONER_SPEED_FACTOR : 1.0f;
}

/* ------------------------------------------------------------------ alarm squad */
static void squadTick(void) {
    s32 k = b3rSquadDue(&G.squad, G.now);
    if (k >= 0) {
        PropRecord *np = spawnGuard(G.padT4, 0, b3nSquadType(k));
        if (np) {
            G.sq[k].p = np; G.sq[k].pad = G.padAlarm[b3rSquadAlarmPad(k)]; G.sq[k].arrived = 0;
            chrGoToPad(np->chr, G.sq[k].pad, SPEED_SPRINT);
            b3rSquadSpawned(&G.squad, G.now);
            printf("bunker3: alarm squad %d/%d (%s) spawned on T4_spawn (tick %d) -> Z1_alarm%d\n", k + 1, G.squad.n, b3nType(b3nSquadType(k))->name, G.now, b3rSquadAlarmPad(k));
        }
    }
    for (k = 0; k < G.squad.spawned; k++) {
        B3GChr *g = &G.sq[k];
        if (g->arrived || !alive(g->p)) continue;
        /* v27.2: Rudi's rule - an alarm before the cell opens puts these extra guards on post in
         * front of the cell (Z1_alarm1-4, the LD's posts for cell 3 West); the prisoner lives.
         * On arrival they hold the post (SIMPLE_GUARD, facing the pad look) instead of roaming. */
        if (near(g->p, g->pad, B3G_ARRIVE_BG) || G.now - G.squad.tick[k] > 20 * B3R_TICKS) {
            PadRecord *r = padRec(g->pad);
            g->arrived = 1; setAi(g->p->chr, GAILIST_SIMPLE_GUARD);
            if (g->p->chr->model && (r->look.x != 0.0f || r->look.z != 0.0f)) setsubroty(g->p->chr->model, atan2f(r->look.x, r->look.z));
            printf("bunker3: alarm squad %d on post Z1_alarm%d in front of the cell (tick %d)\n", k + 1, b3rSquadAlarmPad(k), G.now);
        }
        else if (chrHasStoppedOrPatroling(g->p->chr)) chrGoToPad(g->p->chr, g->pad, SPEED_SPRINT);
    }
}

/* ------------------------------------------------------------------ v27.2 general reinforcement */
/* plan v3 1.3: on the first alarm (anywhere), 00 Agent and 007 send 2 standard guards to the
 * alarm room, 2 s apart: from T4_spawn, or T3_spawn while the Z1 squad uses T4_spawn. Target:
 * the alarm a raiser stands at, else the alarm panel nearest Bond. Once per mission. */
static void reinfTick(void) {
    s32 n = b3nReinfSize(G.diff);
    if (!n || G.reinfArmed == 2) return;
    if (!G.reinfArmed) {
        if (G.alarm.risingTick != G.now || !G.alarm.running) return;
        s32 a = b3gdRaiserAlarm();
        PropRecord *bp = bondProp();
        if (a < 0 && bp) {
            f32 bd = 0.0f;
            for (s32 i = 0; i < 10; i++) { s32 ap = portBunker3AlarmPad(i); if (ap < 0) continue; f32 d = dxz(&padRec(ap)->pos, &bp->pos) + fabsf(padRec(ap)->pos.y - bp->pos.y); if (a < 0 || d < bd) { a = i; bd = d; } }
        }
        if (a < 0) return;
        G.reinfArmed = 1; G.reinfPad = portBunker3AlarmPad(a);
        G.reinfFrom = b3nReinfFromT3(G.squad.n > G.squad.spawned || (G.squad.n && G.now - G.squad.tick[0] < 8 * B3R_TICKS)) && G.padT3 >= 0 ? G.padT3 : G.padT4;
        G.reinfNext = G.now; G.reinfT0 = G.now;
        printf("bunker3: reinforcement: alarm A%02d, %d standard guards from %s\n", a + 1, n, G.reinfFrom == G.padT3 ? "T3_spawn" : "T4_spawn");
    }
    if (G.reinfDone < n && G.now >= G.reinfNext) {
        PropRecord *np = spawnGuard(G.reinfFrom, 0, B3N_STD);
        if (np) {
            G.rf[G.reinfDone].p = np; G.rf[G.reinfDone].pad = G.reinfPad; G.rf[G.reinfDone].arrived = 0;
            chrGoToPad(np->chr, G.reinfPad, SPEED_RUN);
            G.reinfDone++; G.reinfNext = G.now + 2 * B3R_TICKS;
        } else if (G.now - G.reinfT0 > 20 * B3R_TICKS) { printf("bunker3: reinforcement: only %d of %d spawned (chr slots / spawn volume)\n", G.reinfDone, n); G.reinfArmed = 2; return; }
        else G.reinfNext = G.now + 5;   /* spawn volume busy: try again */
    }
    for (s32 k = 0; k < G.reinfDone; k++) {
        B3GChr *g = &G.rf[k];
        if (g->arrived || !alive(g->p)) continue;
        if (near(g->p, g->pad, 3.0f * B3G_ARRIVE_BG)) { g->arrived = 1; setAi(g->p->chr, GAILIST_STANDARD_GUARD); }
        else if (chrHasStoppedOrPatroling(g->p->chr)) chrGoToPad(g->p->chr, g->pad, SPEED_RUN);
    }
}

/* ------------------------------------------------------------------ O7 prisoner */
static void ringRelease(void) {
    for (s32 i = 0; i < G.ringN; i++) if (alive(G.ring[i].p)) setAi(G.ring[i].p->chr, GAILIST_STANDARD_GUARD);
    G.ringN = 0; G.ambActive = 0;
}
static void ringPoint(s32 pad, s32 k, f32 rotDeg, coord3d *out, StandTile **st) {
    PadRecord *r = padRec(pad);
    f32 a = (rotDeg + 90.0f * k) * (M_PI / 180.0f);
    StandTile *t = r->stan;
    out->x = r->pos.x + cosf(a) * B3G_RING_BG * G.s; out->y = r->pos.y; out->z = r->pos.z + sinf(a) * B3G_RING_BG * G.s;
    if (!walkTilesBetweenPoints_NoCallback(&t, r->pos.x, r->pos.z, out->x, out->z)) { *out = r->pos; t = r->stan; }
    *st = t;
}
/* v28.1 gather in place (plan v7 4.3, no pincer): a narrow pad with no wide pad within 12 m - the 4 stand
 * around him along (k 0 / 2) and across (k 1 / 3) the route; a blocked cross point goes along the route at
 * twice the ring distance, a blocked point stays on the pad */
static void gatherPoint(s32 ri, s32 k, coord3d *out, StandTile **st) {
    PadRecord *r = padRec(G.pad[ri]), *a = padRec(G.pad[ri > 0 ? ri - 1 : ri]), *b = padRec(G.pad[ri + 1 < B3_NROUTE ? ri + 1 : ri]);
    f32 ax = b->pos.x - a->pos.x, az = b->pos.z - a->pos.z, l = sqrtf(ax * ax + az * az), d = B3G_RING_BG * G.s;
    StandTile *t;
    if (l < 1.0f) { ax = 1.0f; az = 0.0f; } else { ax /= l; az /= l; }
    for (s32 pass = 0; pass < 2; pass++) {
        f32 ux = ax, uz = az, m = (k & 2) ? -1.0f : 1.0f, f = 1.0f;
        if ((k & 1) && pass == 0) { ux = -az; uz = ax; }    /* across */
        else if (k & 1) f = 2.0f;                         /* across blocked: along, second rank */
        else if (pass) break;
        out->x = r->pos.x + ux * d * m * f; out->y = r->pos.y; out->z = r->pos.z + uz * d * m * f;
        t = r->stan;
        if (walkTilesBetweenPoints_NoCallback(&t, r->pos.x, r->pos.z, out->x, out->z)) { *st = t; return; }
    }
    *out = r->pos; *st = r->stan;
}
/* send 4 existing guards (v27.1: no spawns, plan v3 4.3): ring / gather around the plan's wide
 * pad, v28.1 gather in place on a narrow pad (no pincer), or ambush a (1..) on O7_ambA_guard1-4.
 * Not the commandant, civilians, sitting / sleeping guards. */
static s32 ringStart(s32 amb) {
    PropRecord *cand[4]; f32 cd[4]; s32 n = 0;
    s32 i = G.next < B3_NROUTE ? G.next : B3_NROUTE - 1;
    const B3Surround *pl = &G.plan[i];
    PadRecord *ap = amb ? padRec(G.padAmb[amb - 1][0]) : NULL;
    for (s32 c = 0; c < g_NumChrSlots; c++) {
        ChrRecord *ch = &g_ChrSlots[c];
        if (!ch->prop || isOurs(ch->prop) || !alive(ch->prop) || (ch->chrflags & CHRFLAG_COUNT_DEATH_AS_CIVILIAN) || !b3gdRingFree(ch)) continue;
        f32 d = dxz(&ch->prop->pos, ap ? &ap->pos : &G.pp->pos);
        s32 j = n < 4 ? n++ : -1;
        if (j < 0) { s32 m = 0; for (s32 q = 1; q < 4; q++) if (cd[q] > cd[m]) m = q; if (d >= cd[m]) continue; j = m; }
        cand[j] = ch->prop; cd[j] = d;
    }
    if (n < 4) return 0;   /* "seen" means 4 guards around him: fewer can not surround */
    G.goal = amb ? G.next : pl->target;
    for (s32 k = 0; k < 4; k++) {
        coord3d pos; StandTile *st;
        G.ring[k].p = cand[k]; G.ring[k].arrived = 0;
        b3gdClaim(cand[k]->chr);
        if (amb) { G.ring[k].pad = G.padAmb[amb - 1][2 + k]; pos = padRec(G.ring[k].pad)->pos; st = padRec(G.ring[k].pad)->stan; }
        else if (pl->amb) { G.ring[k].pad = G.padAmb[pl->amb - 1][2 + k]; pos = padRec(G.ring[k].pad)->pos; st = padRec(G.ring[k].pad)->stan; }
        else if (!kB3RouteWide[pl->target]) { G.ring[k].pad = -1; gatherPoint(pl->target, k, &pos, &st); }
        else { G.ring[k].pad = -1; ringPoint(G.pad[pl->target], k, pl->target == 3 ? 30.0f : 0.0f, &pos, &st); }
        cand[k]->chr->ailist = (AIRecord *)kIdleAi; cand[k]->chr->aioffset = 0; cand[k]->chr->sleep = 0;
        plot_course_for_actor(cand[k]->chr, &pos, st, SPEED_RUN);
    }
    G.ringN = 4; G.ringT = G.now;
    if (amb) printf("bunker3: O7: ambush %d: 4 existing guards sent to O7_amb%d_guard1-4\n", amb, amb);
    else printf("bunker3: O7: prisoner seen near O7_route%02d: %s, 4 guards sent\n", i + 1,
           pl->plan == B3_PLAN_RING ? "ring" : pl->target == i ? "gather in place (narrow, no wide pad within 12 m)" : "gather");
    return 1;
}
static void prisonerKneel(void) {
    ChrRecord *c = chrOf(G.pp);
    ModelAnimation *a = ext(PORT_ANIMEXT_GUARD_SURRENDER_KNEEL);
    prisonerSpeed(0);
    if (a) actAnim(c, a, 0); else check_if_able_to_then_kneel(c);
    G.kneelAnim = 1; G.kneeling = 1;
}
static void prisonerExecute(void) {
    ChrRecord *c = chrOf(G.pp);
    ModelAnimation *a = ext(PORT_ANIMEXT_GUARD_DEATH_EXECUTED);
    if (!c || !alive(G.pp)) return;
    if (a) {   /* not a hit reaction: the stock death action with the executed anim (f26Drown pattern) */
        c->damage = c->maxdamage; c->chrflags |= CHRFLAG_WAS_DAMAGED;
        chrStopFiring(c);
        c->actiontype = ACT_DIE; c->act_die.notifychrindex = 0; c->act_die.thudframe1 = c->act_die.thudframe2 = 99999.0f;
        c->sleep = 0; c->act_die.timeextra = 0.0f;
        modelSetAnimationWithMerge(c->model, a, 0, 0.0f, 0.5f, 16.0f, TRUE);
        chrDropItems(c);
        increment_num_kills_display_text_in_MP();
        if (c->chrflags & CHRFLAG_COUNT_DEATH_AS_CIVILIAN) inc_cur_civilian_casualties();
    } else {
        coord3d v; v.x = 0.0f; v.y = 0.0f; v.z = 1.0f;
        c->chrflags &= ~CHRFLAG_INVINCIBLE;
        handles_shot_actors(c, HIT_HEAD, &v, ITEM_AK47, FALSE);
    }
}
static void mineThrow(void) {
    PropRecord *bp = bondProp(), *best = NULL; f32 bd = 0.0f;
    for (s32 k = 0; k < G.ringN; k++) {
        if (!alive(G.ring[k].p)) continue;
        f32 d = dxz(&G.ring[k].p->pos, &bp->pos);
        if (!best || d < bd) { best = G.ring[k].p; bd = d; }
    }
    if (!best) { G.mineDone = 1; return; }
    ChrRecord *c = best->chr;
    PropRecord *right = chrGetEquippedWeaponProp(c, GUNRIGHT), *left = chrGetEquippedWeaponProp(c, GUNLEFT);
    if (left && right) { G.mineDone = 1; return; }
    PropRecord *m = chrGiveWeapon(c, PROP_CHRTIMEDMINE, ITEM_TIMEDMINE, right ? 0x10000000 : 0);
    if (!m) { G.mineDone = 1; return; }
    m->weapon->timer = -1;   /* armed only by the throw (frame 61) and our release fuse */
    chrlvThrowGrenade(c, m, right ? GUNLEFT : GUNRIGHT, 1);
    G.mineBy = best; G.mineDone = 1;
    printf("bunker3: O7: timed mine thrown by chr %d (stock throw anim) at Bond\n", c->chrnum);
}
/* propobj.c objDrop: our timed mine leaves the hand: aim at Bond's position now, on the floor */
void portBunker3ThrowRelease(void *propv, void *ownerv, f32 *speed) {
    PropRecord *prop = propv, *owner = ownerv, *bp = bondProp();
    if (!G.live || !G.mineBy || owner != G.mineBy || !prop || !prop->weapon || prop->weapon->weaponnum != ITEM_TIMEDMINE || !bp || !bp->stan) return;
    f32 from[3] = { prop->pos.x, prop->pos.y, prop->pos.z }, to[3], v[3], land[3];
    StandTile *t = bp->stan;
    to[0] = bp->pos.x; to[2] = bp->pos.z; to[1] = stanGetPositionYValue(t, to[0], to[2]);
    f32 range = B3_MINE_RANGE_M * B3_BG_PER_M * G.s;
    s32 n = b3rMineVelocity(from, to, range, v, land);
    if (land[0] != to[0] || land[2] != to[2]) {   /* out of range: the reachable floor point closest to Bond */
        for (s32 k = 0; k < 8; k++) {
            StandTile *u = bp->stan;
            if (stanTestLineUnobstructed(&u, to[0], to[2], land[0], land[2], CDTYPE_DOORS, 0.0f, 1.0f, 0.0f, 1.0f)) { land[1] = stanGetPositionYValue(u, land[0], land[2]); break; }
            land[0] = land[0] + (to[0] - land[0]) * 0.25f; land[2] = land[2] + (to[2] - land[2]) * 0.25f;
        }
        n = b3rMineVelocity(from, land, range * 2.0f, v, land);
    }
    speed[0] = v[0]; speed[1] = v[1]; speed[2] = v[2];
    prop->weapon->timer = b3rMineFuseAtRelease(n);
    G.mineBy = NULL;
    printf("bunker3: O7: mine released: %d ticks to (%.0f %.0f %.0f), Bond at (%.0f %.0f %.0f), fuse %d\n", n, land[0], land[1], land[2], bp->pos.x, bp->pos.y, bp->pos.z, prop->weapon->timer);
}
/* v28 (NPC plan v7 4.2): Bond is present at the ambush when he stands at its view pad (the
 * active ambush's O7_ambN_view; Z1_view_a/b for a ring in Z1 or when no ambush runs) or has a line
 * of sight to the prisoner or one of the ring guards. */
static s32 bondPresent(void) {
    PropRecord *bp = bondProp();
    if (!bp) return 0;
    for (s32 a = 0; a < B3_NAMB + 2; a++) {
        s32 use = a < B3_NAMB ? G.ambActive == a + 1 : !G.ambActive || b3rInRoom(roomOf(G.pp), G.roomZ1);
        if (use && G.padView[a] >= 0 && near(bp, G.padView[a], B3G_VIEW_BG)) return 1;
    }
    if (G.pp && sees(bp, G.pp)) return 1;
    for (s32 i = 0; i < G.ringN; i++) if (alive(G.ring[i].p) && sees(bp, G.ring[i].p)) return 1;
    return 0;
}
static void prisonerTick(void) {
    ChrRecord *c;
    B3PEvents e; s32 st0 = G.pr.state, armed0 = G.pr.windowArmed, i;
    memset(&e, 0, sizeof e); e.now = G.now; e.guardsLeft = 4;
    if (!G.pp) {
        PropRecord *np = chrSpawnAtPad(NULL, B3G_PRISONER_BODY, B3G_PRISONER_HEAD, G.padCell, (AIListRecord *)kIdleAi, 0x10);
        if (!np || !np->chr) return;
        G.pp = np; c = np->chr; c->padpreset1 = -1; c->chrpreset1 = -1;
        c->chrflags |= CHRFLAG_COUNT_DEATH_AS_CIVILIAN;
        if (!b3rPrisonerFreeable(G.diff)) c->chrflags |= CHRFLAG_INVINCIBLE;   /* Agent: scenery */
        G.next = 1;
        if (ext(PORT_ANIMEXT_GUARD_SURRENDER_KNEEL_LOOP)) actAnim(c, ext(PORT_ANIMEXT_GUARD_SURRENDER_KNEEL_LOOP), 1);   /* kneels in the cell: 51 starts on loop f0 */
        printf("bunker3: O7: prisoner (chr %d) in the cell on Z1_objective1\n", c->chrnum);
    }
    c = chrOf(G.pp);
    e.dead = !alive(G.pp);
    b3nAlarmInputs(G.alarm.running, G.alarm.risingTick == G.now, G.alarm.ever, b3gdRadioCalled(), &e, NULL);   /* v27.3: siren only, the radio call is no alarm */
    if (!e.dead) {
        for (i = 0; i < g_NumChrSlots && !e.inSight; i++) {
            ChrRecord *h = &g_ChrSlots[i];
            if (h->prop && h->prop != G.pp && alive(h->prop) && !(h->chrflags & CHRFLAG_COUNT_DEATH_AS_CIVILIAN) && !b3gdBlind(h) && sees(h->prop, G.pp)) e.inSight = 1;
        }
    }
    if (G.pr.state == B3P_LOCKED || G.pr.state == B3P_NONE) {
        PropRecord *bp = bondProp();
        if (near(bp, G.padCell, B3G_USE_BG) && joyGetButtonsPressedThisFrame(0, B_BUTTON) && !lvlGetControlsLockedFlag()) {
            if (b3rPrisonerFreeable(G.diff)) { e.cellOpened = 1; say("Prisoner released - get him out unseen"); }
            else say("The cell is locked");
        }
    }
    switch (G.pr.state) {
    case B3P_STANDUP: e.standupDone = animDone(c, ext(PORT_ANIMEXT_GUARD_SURRENDER_RESCUE_RUN)) && G.now > G.standT; break;
    case B3P_ESCAPING: case B3P_SURROUND:
        e.reachedExit = b3rInRoom(roomOf(G.pp), G.roomS1) && near(G.pp, G.pad[B3_NROUTE - 1], 80.0f);
        if (G.pr.state == B3P_ESCAPING && e.inSight && !G.ringN) { if (!ringStart(0)) e.inSight = 0; }
        if (G.pr.state == B3P_SURROUND) {
            s32 in = 0, lost = 0;
            for (i = 0; i < G.ringN; i++) {
                if (!alive(G.ring[i].p)) { lost = 1; continue; }
                if (G.ring[i].arrived || chrHasStoppedOrPatroling(G.ring[i].p->chr)) { G.ring[i].arrived = 1; in++; }
            }
            if (lost) { ringRelease(); e.guardsLeft = 0; e.inSight = 0; }   /* v28: no time limit */
            else e.ringComplete = in == 4 && G.kneeling;
            e.bondAway = !bondPresent();
        }
        break;
    case B3P_KNEEL: {
        s32 left = 0;
        for (i = 0; i < G.ringN; i++) {
            s32 al = alive(G.ring[i].p);
            if (G.ring[i].arrived && !al) { e.guardKilled = 1; G.ring[i].arrived = 0; }
            left += al;
        }
        e.guardsLeft = left;
        e.bondAway = !bondPresent();
        break; }
    }
    b3rPrisonerStep(&G.pr, G.diff, &e);
    if (G.pr.state != st0) printf("bunker3: O7: prisoner %s -> %s (tick %d)\n", b3rPrisonerStateName(st0), b3rPrisonerStateName(G.pr.state), G.now);
    if (G.pr.state == B3P_KNEEL && G.pr.windowArmed && !armed0) printf("bunker3: O7: Bond present - rescue window %d ticks (tick %d)\n", b3rRescueWindowTicks(G.diff), G.now);
    if (G.pr.squadArmed && !G.squad.n && b3rSquadSize(G.diff) > 0) {
        b3rSquadArm(&G.squad, G.diff, G.now);
        printf("bunker3: alarm before the cell opened: squad of %d from T4_spawn, 2 s apart; O3 lost\n", G.squad.n);
    }
    if (!c || e.dead) {
        if (G.pr.state == B3P_EXECUTED && !G.mineDone && G.now - G.execT > 20) mineThrow();
        if (G.pr.state == B3P_EXECUTED && G.mineDone && !G.mineBy && G.ringN) ringRelease();
        return;
    }
    /* actions on the new state */
    switch (G.pr.state) {
    case B3P_STANDUP:
        if (st0 != B3P_STANDUP) {
            ModelAnimation *a = ext(PORT_ANIMEXT_GUARD_SURRENDER_RESCUE_RUN);
            if (G.ringN) ringRelease();
            G.kneeling = 0; G.standT = G.now;
            if (a) actAnim(c, a, 0);
        }
        prisonerSpeed(1);   /* every tick: an anim change resets the play speed */
        break;
    case B3P_ESCAPING:
        prisonerSpeed(1);
        if (st0 == B3P_STANDUP || st0 == B3P_SURROUND || chrHasStoppedOrPatroling(c)) {
            if (G.next < B3_NROUTE && near(G.pp, G.pad[G.next], B3G_ARRIVE_BG)) G.next++;
            if (G.next < B3_NROUTE) chrGoToPad(c, G.pad[G.next], SPEED_SPRINT);
        } else if (G.next < B3_NROUTE && near(G.pp, G.pad[G.next], B3G_ARRIVE_BG)) { G.next++; if (G.next < B3_NROUTE) chrGoToPad(c, G.pad[G.next], SPEED_SPRINT); }
        /* ambushes (v27.1, plan v3 4.3: no spawns): the 4 nearest free guards run to O7_ambN_guard1-4
         * as he nears the kneel pad; they surround him there */
        for (s32 a = 0; a < B3_NAMB; a++) {
            if (G.ambDone[a] || G.next >= B3_NROUTE || kB3RouteAmb[G.next] != a + 1 || G.ringN) continue;
            G.ambDone[a] = 1;   /* one try */
            if (ringStart(a + 1)) { G.ambActive = a + 1; G.pr.state = B3P_SURROUND; }
            else printf("bunker3: O7: ambush %d: fewer than 4 free guards; no ambush\n", a + 1);
        }
        break;
    case B3P_SURROUND:
        if (!G.kneeling) {
            if (G.goal < 0) prisonerKneel();   /* no goal pad: kneels where he is */
            else {
                PadRecord *gp = padRec(G.pad[G.goal]);
                if (dxz(&G.pp->pos, &gp->pos) <= (B3G_RING_BG + 10.0f) * G.s) prisonerKneel();   /* anim 48 travels the last 140 cm */
                else if (chrHasStoppedOrPatroling(c) || st0 != B3P_SURROUND) { prisonerSpeed(1); chrGoToPad(c, G.pad[G.goal], SPEED_SPRINT); }
            }
        }
        break;
    case B3P_KNEEL:
        if (G.kneelAnim) {
            ModelAnimation *k48 = ext(PORT_ANIMEXT_GUARD_SURRENDER_KNEEL), *k49 = ext(PORT_ANIMEXT_GUARD_SURRENDER_KNEEL_LOOP);
            if (k49 && animDone(c, k48)) { actAnim(c, k49, 1); G.kneelAnim = 0; }
            if (!k49) G.kneelAnim = 0;
        }
        for (i = 0; i < G.ringN; i++) if (alive(G.ring[i].p) && st0 != B3P_KNEEL) actor_aim_at_actor(G.ring[i].p->chr, TARGET_CHR | TARGET_AIM_ONLY, c->chrnum);
        if (G.next < B3_NROUTE && G.goal >= 0) G.next = G.goal + 1 < B3_NROUTE ? G.goal + 1 : G.goal;
        break;
    case B3P_EXECUTED:
        if (st0 != B3P_EXECUTED) {
            PropRecord *ex = NULL; f32 bd = 0.0f;
            for (i = 0; i < G.ringN; i++) if (alive(G.ring[i].p)) { f32 d = dxz(&G.ring[i].p->pos, &G.pp->pos); if (!ex || d < bd) { ex = G.ring[i].p; bd = d; } }
            if (ex) actor_aim_at_actor(ex->chr, TARGET_CHR, c->chrnum);
            G.execT = G.now;
            say("The prisoner has been executed");
        } else if (G.now - G.execT >= B3G_EXEC_FORCE_TICKS) prisonerExecute();
        break;
    case B3P_DEAD:
        if (st0 != B3P_DEAD && G.pr.why == B3_WHY_ALARM_ESCAPE) { say("Alarm - the prisoner has been killed"); prisonerExecute(); }
        break;
    case B3P_SAFE:
        if (st0 != B3P_SAFE) { prisonerSpeed(0); chrlvIdleAnimationRelated(c, 16.0f); c->chrflags |= CHRFLAG_INVINCIBLE; say("The prisoner is safe"); }
        break;
    }
}

/* ------------------------------------------------------------------ objectives O4/O5/O6/O8/O9 */
static void objTick(void) {
    PropRecord *bp = bondProp();
    s32 b = joyGetButtonsPressedThisFrame(0, B_BUTTON) && !lvlGetControlsLockedFlag();
    if (!bp) return;
    if (!G.ventOff && b && near(bp, G.padL3, B3G_USE_BG)) { G.ventOff = 1; say("Ventilation shut down"); }
    if (!G.data && !G.dataT && b && near(bp, G.padG5, B3G_USE_BG)) { G.dataT = G.now; say("Downloading data..."); }
    if (G.dataT && !G.data) {
        if (!near(bp, G.padG5, 1.5f * B3G_USE_BG)) { G.dataT = 0; say("Download aborted"); }
        else if (G.now - G.dataT >= B3G_DATA_TICKS) { G.data = 1; say("Data downloaded"); }
    }
    if (b3rInRoom(roomOf(bp), G.roomB1)) G.b1 = 1;   /* v28.1: -1 == -1 (no stan / missing room) no longer counts */
    G.inS1 = b3rInRoom(roomOf(bp), G.roomS1);
}
void portBunker3PhotoTaken(void) {
    PropRecord *bp = bondProp();
    if (!b3gOn() || G.photo || !bp || !G.setupOk || G.diff < b3rObjMinDiff(4)) return;
    PadRecord *p = padRec(G.padG2);
    f32 dx = p->pos.x - bp->pos.x, dz = p->pos.z - bp->pos.z, d = sqrtf(dx * dx + dz * dz);
    f32 fx = -g_CurrentPlayer->vv_sintheta, fz = g_CurrentPlayer->vv_costheta;
    if (b3rInRoom(roomOf(bp), G.roomG2) && d < 600.0f * G.s && d > 1.0f && (dx * fx + dz * fz) / d > cosf(25.0f * (M_PI / 180.0f))) { G.photo = 1; say("Wiring diagram photographed"); }
}
static void objInput(B3ObjInput *in) {
    memset(in, 0, sizeof *in);
    in->camsTotal = portBunker3StealthCount(PROPDEF_CCTV, &in->camsDestroyed);
    in->alarmsTotal = portBunker3StealthCount(PROPDEF_ALARM, &in->alarmsDestroyed);
    b3nAlarmInputs(G.alarm.running, 0, G.alarm.ever, b3gdRadioCalled(), NULL, in);   /* v27.3: O3 = siren only */
    in->ventOff = G.ventOff; in->photo = G.photo; in->data = G.data;
    in->prisonerState = G.pr.state; in->b1Reached = G.b1; in->bondInS1 = G.inS1;
    in->civiliansKilled = get_civilian_casualties() - G.civ0;
}
s32 portBunker3ObjectiveStatus(s32 n, s32 *status) {
    B3ObjInput in;
    if (!b3gOn() || n < 0 || n >= B3R_NOBJ || !status) return 0;
    objInput(&in);
    *status = b3rMissionFailed(G.diff, &in) ? OBJECTIVESTATUS_FAILED : b3rObjStatus(n, G.diff, &in);
    return 1;
}
s32 portBunker3GrenadeBlocked(void *chr) {
    ChrRecord *g = chr; PropRecord *bp = bondProp();
    f32 dg = -1.0f, db = -1.0f, m = B3_BG_PER_M * G.s;
    if (!b3gOn() || !g || !g->prop || !bp) return 0;
    for (s32 i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        if (!c->prop || !(c->chrflags & CHRFLAG_COUNT_DEATH_AS_CIVILIAN) || !alive(c->prop)) continue;
        f32 a = dxz(&c->prop->pos, &g->prop->pos) / m, b = dxz(&c->prop->pos, &bp->pos) / m;
        if (dg < 0.0f || a < dg) dg = a;
        if (db < 0.0f || b < db) db = b;
    }
    return !b3rGrenadeAllowed(dg, db);
}

/* v28 (port_b3v28_game.c) */
s32 portBunker3GameOn(void) { return b3gOn(); }
/* v28.5.1: chraction.c expand_09_characters, after the stock radius-20 spawn test failed (our guards only) */
s32 portBunker3GuardSpawnFallback(const void *guardRec, void *padRec, void *pos, void *stan) { return b3gOn() && getPlayerCount() == 1 ? b3gdSpawnFallback(guardRec, padRec, pos, stan) : 0; }
s32 portBunker3GameVentOff(void) { return b3gOn() && G.ventOff; }
s32 portBunker3GameAlarm(void) { return b3gOn() && (G.alarm.running || alarmIsActive()); }
s32 portBunker3GameDiff(void) { return G.diff; }
s32 portBunker3GameNow(void) { return G.now; }
void portBunker3GameTick(void) {
    if (!b3gOn()) return;
    portB3vTick();   /* v28 */
    G.now += g_ClockTimer;
    if (b3rAlarmStep(&G.alarm, G.now, alarmIsActive(), B3_ALARM_RUN_TICKS ? B3_ALARM_RUN_TICKS : CHROBJ_GAS_TIMER))
        printf("bunker3: alarm (tick %d): O3 lost; runs %d ticks whatever the panel does\n", G.now, CHROBJ_GAS_TIMER);
    objTick();
    b3gdTick(G.now);
    if (G.setupOk) { prisonerTick(); squadTick(); reinfTick(); }
    if (!G.msgFail) {
        B3ObjInput in; objInput(&in);
        if (b3rMissionFailed(G.diff, &in)) { G.msgFail = 1; say(in.civiliansKilled > 0 ? "Civilian killed - mission failed" : "Mission failed"); }
    }
}
