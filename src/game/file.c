#include <ultra64.h>
#include "file.h"
#include "file2.h"
#include "front.h"
#ifndef TARGET_N64
#include <stdio.h> /* stderr - mission-end diagnostics */
#include <string.h>
#include "port_diff.h"
#endif

#ifndef TARGET_N64
/* v4f: five difficulties. selected_difficulty keeps the ROM values 0..3; at
 * DIFFICULTY_007 g_portDiffMode tells the two 007 rows apart:
 *   PORT_DIFF_HARD (1)   = the NEW "007": fixed hardcore multipliers (below and
 *                          lv.c), the level's original 007 setup/objectives
 *   PORT_DIFF_CUSTOM (2) = "Benutzerdefiniert": the old ROM 007 mode with the
 *                          four sliders, unchanged. Mode 0 at DIFFICULTY_007
 *                          (demos, old paths) also means the old slider mode,
 *                          so everything that set 007 before still gets it. */
s32 g_portDiffMode = 0;
s32 portDiffIsHard(void) { return lvlGetSelectedDifficulty() == DIFFICULTY_007 && g_portDiffMode == PORT_DIFF_HARD; }
#endif

f32 get_007_reaction_speed(void)
{
    if (lvlGetSelectedDifficulty() == DIFFICULTY_007) {
#ifndef TARGET_N64
        if (g_portDiffMode == PORT_DIFF_HARD) return PORT_HARD_REACTION;
#endif
        return slider_007_mode_reaction;
    }
    return 0.f;
}

f32 get_007_health_mod(void)
{
    if (lvlGetSelectedDifficulty() == DIFFICULTY_007) {
#ifndef TARGET_N64
        if (g_portDiffMode == PORT_DIFF_HARD) return PORT_HARD_HEALTH;
#endif
        return slider_007_mode_health;
    }
    return 1.f;
}

f32 get_007_damage_mod(void)
{
    if (lvlGetSelectedDifficulty() == DIFFICULTY_007) {
#ifndef TARGET_N64
        if (g_portDiffMode == PORT_DIFF_HARD) return PORT_HARD_DAMAGE;
#endif
        return slider_007_mode_damage;
    }
    return 1.f;
}

f32 get_007_accuracy_mod(void)
{
    if (lvlGetSelectedDifficulty() == DIFFICULTY_007) {
#ifndef TARGET_N64
        if (g_portDiffMode == PORT_DIFF_HARD) return 1.0f; /* accuracy via g_AiAccuracyModifier (lv.c) */
#endif
        return slider_007_mode_accuracy;
    }
    return 1.f;
}

#ifndef TARGET_N64
/* ---- v4f: best times for the two 007 rows -------------------------------
 * The 512-byte eeprom has no 007 time field (ROM 007 just reads "unlocked"),
 * so the new 007 and Custom best times live beside it in
 * Data/Saves/difficulty_times.bin: s32 [4 folders][2 rows][20 stages],
 * seconds, 0 = none. eeprom.bin is never touched, so old saves load as before
 * and their 007 status / slider mode simply IS Custom now. */
#define PORT_DT_FILE "Data/Saves/difficulty_times.bin"
static s32 sPortDT[4][2][20];
static s32 sPortDTLoaded;
static void portDTLoad(void)
{
    extern FILE *portRootFopen(const char *name, const char *mode);
    FILE *f;
    if (sPortDTLoaded) return;
    sPortDTLoaded = 1;
    f = portRootFopen(PORT_DT_FILE, "rb");
    if (f) { if (fread(sPortDT, 1, sizeof sPortDT, f) != sizeof sPortDT) memset(sPortDT, 0, sizeof sPortDT); fclose(f); }
}
s32 portDiffBestTime(s32 folder, s32 stage, s32 mode)
{
    if (folder < 0 || folder >= 4 || stage < 0 || stage >= 20 || mode < PORT_DIFF_HARD || mode > PORT_DIFF_CUSTOM) return 0;
    portDTLoad();
    return sPortDT[folder][mode - 1][stage];
}
static void portDiffSetBestTime(s32 folder, s32 stage, s32 mode, s32 secs)
{
    extern FILE *portRootFopen(const char *name, const char *mode);
    FILE *f;
    s32 *t;
    if (folder < 0 || folder >= 4 || stage < 0 || stage >= 20 || mode < PORT_DIFF_HARD || mode > PORT_DIFF_CUSTOM) return;
    portDTLoad();
    t = &sPortDT[folder][mode - 1][stage];
    if (secs < 1) secs = 1;
    if (*t != 0 && *t <= secs) return;
    *t = secs;
    f = portRootFopen(PORT_DT_FILE, "wb");   /* Data/Saves exists: the eeprom write made it */
    if (f) { fwrite(sPortDT, 1, sizeof sPortDT, f); fclose(f); }
    fprintf(stderr, "ge: debrief: new best %s time stage %d folder %d: %ds\n", mode == PORT_DIFF_HARD ? "007" : "custom", stage, folder, secs);
}
/* ---- v27.1 Bunker 3: own best times (the Mission Select entry writes no eeprom) ------
 * Data/Saves/bunker3_times.bin: s32 [4 folders][5 rows: Agent, Secret Agent, 00 Agent,
 * 007, 007 custom], seconds, 0 = none. Written only for a completed run without cheats. */
#define PORT_B3T_FILE "Data/Saves/bunker3_times.bin"
static s32 sPortB3T[4][5];
static s32 sPortB3TLoaded;
static void portB3TLoad(void)
{
    extern FILE *portRootFopen(const char *name, const char *mode);
    FILE *f;
    if (sPortB3TLoaded) return;
    sPortB3TLoaded = 1;
    f = portRootFopen(PORT_B3T_FILE, "rb");
    if (f) { if (fread(sPortB3T, 1, sizeof sPortB3T, f) != sizeof sPortB3T) memset(sPortB3T, 0, sizeof sPortB3T); fclose(f); }
}
/* row: difficulty 0..2, 3 = 007, 4 = 007 custom */
s32 portBunker3BestTime(s32 folder, s32 row)
{
    if (folder < 0 || folder >= 4 || row < 0 || row >= 5) return 0;
    portB3TLoad();
    return sPortB3T[folder][row];
}
s32 portBunker3TimeRow(s32 difficulty)
{
    return difficulty < DIFFICULTY_007 ? difficulty : (g_portDiffMode == PORT_DIFF_HARD ? 3 : 4);
}
static void portBunker3SetBestTime(s32 folder, s32 row, s32 secs)
{
    extern FILE *portRootFopen(const char *name, const char *mode);
    FILE *f;
    s32 *t;
    if (folder < 0 || folder >= 4 || row < 0 || row >= 5) return;
    portB3TLoad();
    t = &sPortB3T[folder][row];
    if (secs < 1) secs = 1;
    if (*t != 0 && *t <= secs) return;
    *t = secs;
    f = portRootFopen(PORT_B3T_FILE, "wb");
    if (f) { fwrite(sPortB3T, 1, sizeof sPortB3T, f); fclose(f); }
    fprintf(stderr, "ge: debrief: Bunker 3 new best time row %d folder %d: %ds (%s)\n", row, folder, secs, f ? "saved" : "NOT saved");
}
/* the stage's cheat target, whatever ROM difficulty column it sits in */
s32 portCheatTargetTime(s32 stage)
{
    s32 i, t = 0;
    for (i = 0; i < 3; i++) if (solo_target_time_array[stage][i] > t) t = solo_target_time_array[stage][i];
    return t;
}
#endif

#ifndef TARGET_N64
/**
 * Mission-end diagnostics, for tracking down a completed mission that fails to
 * unlock the next one (e.g. Aztec). Each mission end writes two lines to the
 * launcher's log:
 *   ge: mission end: ...  from boss.c bossReturnTitleStage: whether all
 *                         objectives were complete (no briefing write if not)
 *   ge: debrief: ...      the end_of_mission_briefing gates (briefingpage,
 *                         difficulty, cheats active), then the stage's status
 *                         and Aztec's status per difficulty after the write
 * Status values: 0 locked, 1 unlocked, 3 completed. file2.c adds a "ge: save:"
 * line when the eeprom write is dropped (no free slot or no pak).
 */
void portMissionEndLog(s32 stage, s32 allcomplete)
{
    fprintf(stderr, "ge: mission end: levelid=%d all_objectives_complete=%d\n", stage, allcomplete);
}
#endif

void end_of_mission_briefing(void)
{
    s16 var1;

#ifndef TARGET_N64
    fprintf(stderr, "ge: debrief: briefingpage=%d stage=%d difficulty=%d cheats_active=%d folder=%d time=%ds\n",
            briefingpage,
            (briefingpage >= 0) ? (s32) mission_folder_setup_entries[briefingpage].mission_num : -1,
            selected_difficulty, g_AppendCheatSinglePlayer, selected_folder_num, getMissiontimer() / 0x3c);
    {   /* egg_v19: the egg run writes no time, completion or cheat */
        extern s32 portEgg19SuppressSave(void);
        if (portEgg19SuppressSave())
        {
            g_NewCheatUnlocked = FALSE;
            return;
        }
    }
    {   /* v27 Bunker 3: the Mission Select entry writes no time, completion or cheat */
        extern s32 portBunker3SuppressSave(void);
        if (portBunker3SuppressSave())
        {
            if (g_AppendCheatSinglePlayer == FALSE)   /* v27.1: its own best time, nothing else */
                portBunker3SetBestTime(selected_folder_num, portBunker3TimeRow(selected_difficulty), getMissiontimer() / 0x3c);
            g_NewCheatUnlocked = FALSE;
            return;
        }
    }
#endif
    if ((-1 < briefingpage) && selected_difficulty != DIFFICULTY_007 && g_AppendCheatSinglePlayer == FALSE)
    {
        var1 = solo_target_time_array[mission_folder_setup_entries[briefingpage].mission_num][selected_difficulty];
        fileUnlockStageInFolderAtDifficulty(selected_folder_num, mission_folder_setup_entries[briefingpage].mission_num, selected_difficulty, getMissiontimer() / 0x3c);
#ifndef TARGET_N64
        fprintf(stderr, "ge: debrief: stage %d @ difficulty %d status=%d; aztec agent=%d secret=%d 00=%d (0 locked 1 unlocked 3 completed)\n",
                mission_folder_setup_entries[briefingpage].mission_num, selected_difficulty,
                fileIsStageUnlockedAtDifficulty(selected_folder_num, mission_folder_setup_entries[briefingpage].mission_num, selected_difficulty),
                fileIsStageUnlockedAtDifficulty(selected_folder_num, SP_LEVEL_AZTEC, DIFFICULTY_AGENT),
                fileIsStageUnlockedAtDifficulty(selected_folder_num, SP_LEVEL_AZTEC, DIFFICULTY_SECRET),
                fileIsStageUnlockedAtDifficulty(selected_folder_num, SP_LEVEL_AZTEC, DIFFICULTY_00));
#endif
        if ((getMissiontimer() / GAME_TICKRATE) <= var1)
        {
#ifndef TARGET_N64
            /* the save's own bit: under Unlock All fileGetIsCheatUnlocked reports
             * every cheat owned, so a target time beaten would never be saved */
            extern bool portFileGetIsCheatUnlockedRaw(save_data *save, s32 cheat);

            if (!portFileGetIsCheatUnlockedRaw(fileGetSaveForFoldernum(selected_folder_num), mission_folder_setup_entries[briefingpage].mission_num))
#else
            if (!fileGetIsCheatUnlocked(fileGetSaveForFoldernum(selected_folder_num), mission_folder_setup_entries[briefingpage].mission_num))
#endif
            {
                fileSaveFolderUnlockCheat(selected_folder_num, mission_folder_setup_entries[briefingpage].mission_num);
                g_NewCheatUnlocked = TRUE;
                return;
            }
        }
#ifdef VERSION_US
        g_NewCheatUnlocked = FALSE;
#endif
    }
#ifndef TARGET_N64
    else if ((-1 < briefingpage) && selected_difficulty == DIFFICULTY_007 && g_AppendCheatSinglePlayer == FALSE)
    {   /* v4f: both 007 rows keep their own best time. The NEW 007 also
         * unlocks the stage's time cheat when beaten under that cheat's
         * target time (it is harder than every ROM difficulty); Custom stays
         * like ROM 007: no cheat unlock (the sliders could be set to easy). */
        s32 stage = mission_folder_setup_entries[briefingpage].mission_num;
        s32 mode = g_portDiffMode == PORT_DIFF_HARD ? PORT_DIFF_HARD : PORT_DIFF_CUSTOM;
        s32 secs = getMissiontimer() / 0x3c;
        portDiffSetBestTime(selected_folder_num, stage, mode, secs);
        g_NewCheatUnlocked = FALSE;
        if (mode == PORT_DIFF_HARD && secs <= portCheatTargetTime(stage)
            && !fileGetIsCheatUnlocked(fileGetSaveForFoldernum(selected_folder_num), stage))
        {
            fileSaveFolderUnlockCheat(selected_folder_num, stage);
            g_NewCheatUnlocked = TRUE;
        }
    }
#endif
}

void fileLoadSaveSettingsForSelectedFolder(void)
{
    fileLoadSettingsForFolder(selected_folder_num);
}

void deleteCurrentSelectedFolder(void)
{
  fileClearSavefileForFolder(selected_folder_num);
}

void fileUpdateBondInCurrentFolder(void)
{
  fileUpdateSelectedBondInSave(selected_folder_num);
}

s32 fileGetBondForCurrentFolder(void)
{
  return fileGetBondForFolder(selected_folder_num);
}

void fileSetCurrentFolder(u32 foldernum)
{
  selected_folder_num = foldernum;
}

void set_selected_difficulty(DIFFICULTY difficulty)
{
#ifndef TARGET_N64
    if (difficulty != DIFFICULTY_007) g_portDiffMode = 0;
#endif
    switch(difficulty)
    {
    case DIFFICULTY_AGENT:
    default:
        selected_difficulty = DIFFICULTY_AGENT;
        return;
    case DIFFICULTY_SECRET:
        selected_difficulty = DIFFICULTY_SECRET;
        return;
    case DIFFICULTY_00:
        selected_difficulty = DIFFICULTY_00;
        return;
    case DIFFICULTY_007:
        selected_difficulty = DIFFICULTY_007;
        return;
    }
}

void set_solo_and_ptr_briefing(LEVELID stage)
{
    gamemode = GAMEMODE_SOLO;
    selected_stage = stage;
#ifdef TARGET_N64
    briefingpage = pull_and_display_text_for_folder_a0(stage);
#else
    /* PORT: the original lookup matched .mission_num against a LEVELID, so it
     * never matched and later crashed loading a NULL briefing filename; match
     * by stage_id instead. */
    {
        s32 i;

        briefingpage = BRIEFING_INVALID;

        for (i = 0; mission_folder_setup_entries[i].folder_text_preset != 0; i++)
        {
            if (mission_folder_setup_entries[i].stage_id == stage)
            {
                briefingpage = i;
                break;
            }
        }
    }
#endif
}

void sub_GAME_7F01D61C(struct save_data *savefile)
{
    fileCopySave(selected_folder_num, savefile);
}



//this feels fake, generated with a permuter session i forgot was running
void set_selected_foldernum_and_copy_demo_eeprom(struct save_data *eeprom)
{
  int new_var;
  long long new_var2;
  new_var2 = (long long) 0x64;
  new_var = new_var2;
  selected_folder_num_copy = (s32) selected_folder_num;
  selected_folder_num = new_var;
  fileCopyDemoSaveToRamRomSave(new_var, eeprom);
}


void store_favorite_weapon_current_player(u32 right,u32 left)
{
  u32 playerNum;

  playerNum = get_cur_playernum();
  array_favweapon[playerNum][GUNRIGHT] = right;
  array_favweapon[playerNum][GUNLEFT] = left;
}

