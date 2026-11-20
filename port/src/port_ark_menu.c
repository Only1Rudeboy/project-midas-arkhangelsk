/* Arkhangelsk v0.1: the Mission Select entry (fifth row, third slot, once Dam is unlocked), its English texts
 * and the briefing: v0.3 full setup = own pages + the stock Dam, Facility and Runway objectives (13);
 * walkthrough (GE_ARK_WALKTHROUGH=1) = no objectives. The entry starts the Dam stage with portArkMenuPicked(1). */
#include <stdio.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"

struct mission_folder_setup { void *string_ptr; u16 folder_text_preset; u16 icon_text_preset; s32 stage_id; s32 unknown; s32 type; s32 mission_num; void *briefing_name_ptr; };
extern struct mission_folder_setup mission_folder_setup_entries[];
#define ARK_TEXT_MENU 0x3F2      /* LTITLE slots: 0x3F2 the name, 0x3F3..0x3F6 the briefing pages */
#define ARK_TEXT_PAGE 0x3F3
static const char *const kPage[4] = {
    "Arkhangelsk v0.3.\n\nDam, Facility and Runway stacked as one level, with their original guards, objects, doors and objectives - one mission, no loading between the parts.\n",
    "Route: dam crest bungee - the laser plate at the dam foot (cut the 20 bolts with the watch laser) - drop into the Facility vent.\n",
    "Facility: as briefed by M. The exit doors lead into the Runway hut.\n",
    "Runway: as briefed. The aircraft ends the mission. The shafts are one-way: what is left behind in the Dam or the Facility stays undone.\n",
};
static const char *const kPageWalk[4] = {
    "Arkhangelsk - WALKTHROUGH BUILD v0.1.\n\nDam, Facility and Runway stacked as one level. No guards, no objectives, no radio: walk the route.\n",
    "Route: dam crest bungee - the laser plate at the dam foot (cut the 20 bolts with the watch laser) - rappel down shaft 1 into the Facility vent.\n",
    "Facility: the exit doors are open. Behind room 69's far wall the freight lift takes you down shaft 2 onto the Runway.\n",
    "Walk to the aircraft. The shafts are one-way.\n",
};
extern s32 portArkFullWanted(void);
s32 portArkMenuEntry(void)
{
    for (s32 i = 0; mission_folder_setup_entries[i].folder_text_preset && i < 256; i++)
        if (mission_folder_setup_entries[i].folder_text_preset == getStringID(LTITLE, ARK_TEXT_MENU)) return i;
    return -1;
}
const char *portArkLang(s32 slot)
{
    if (slot == (s32)getStringID(LTITLE, ARK_TEXT_MENU)) return "Arkhangelsk\n";
    if (slot >= (s32)getStringID(LTITLE, ARK_TEXT_PAGE) && slot < (s32)getStringID(LTITLE, ARK_TEXT_PAGE + 4)) return (portArkFullWanted() ? kPage : kPageWalk)[slot - (s32)getStringID(LTITLE, ARK_TEXT_PAGE)];
    return NULL;
}
/* v0.3 full: the briefing's objective list = the stock Dam, Facility and Runway briefing files' lists one after the
 * other (Dam a-d, Facility e-i, Runway j-m, as numbered in the merged setup); the Facility and Runway text banks
 * are loaded too so their objective lines resolve (port buffers; the stage loads its own copies) */
extern void *_fileNameLoadToAddr(char *filename, s32 loadMethod, u8 *ptrdata, s32 size);
extern void langLoadToBank(int id, u8 *target, int size);
extern void *portAllocHigh(u32 size);
#define ARK_BRIEF_BYTES 0x200
#define ARK_BANK_BYTES 0x4000
static u8 *s_briefBuf, *s_bankBuf[2];
static s32 arkStockEntry(s32 stage)
{
    for (s32 i = 0; mission_folder_setup_entries[i].folder_text_preset && i < 256; i++)
        if (mission_folder_setup_entries[i].stage_id == stage && mission_folder_setup_entries[i].briefing_name_ptr) return i;
    return -1;
}
void portArkPatchBriefing(u16 *brief, u16 *obj, s32 nobj)
{
    static const s32 kStage[3] = { LEVELID_DAM, LEVELID_FACILITY, LEVELID_RUNWAY }, kWant[3] = { 4, 5, 4 };
    s32 n = 0;
    for (s32 k = 0; k < 4; k++) brief[k] = (u16)getStringID(LTITLE, ARK_TEXT_PAGE + k);
    for (s32 o = 0; o < nobj; o++) { obj[2 * o] = 0; obj[2 * o + 1] = 0; }
    if (!portArkFullWanted()) return;
    if (nobj < 13) { printf("ge: ark menu: %d briefing objective slots, 13 needed - none listed\n", nobj); return; }
    if (!s_briefBuf) { s_briefBuf = portAllocHigh(ARK_BRIEF_BYTES); s_bankBuf[0] = portAllocHigh(ARK_BANK_BYTES); s_bankBuf[1] = portAllocHigh(ARK_BANK_BYTES); }
    if (!s_briefBuf || !s_bankBuf[0] || !s_bankBuf[1]) return;
    for (s32 lv = 0; lv < 3; lv++) {
        s32 e = arkStockEntry(kStage[lv]), m = 0; const u16 *src;
        if (e < 0 || !_fileNameLoadToAddr(mission_folder_setup_entries[e].briefing_name_ptr, 1, s_briefBuf, ARK_BRIEF_BYTES)) { printf("ge: ark menu: no briefing file for stage %d\n", kStage[lv]); n = -1; break; }
        src = (const u16 *)s_briefBuf + 4;   /* struct BriefingData: brief[4], then {textid, difficulty} x 10 */
        while (m < 10 && src[2 * m]) m++;
        if (m != kWant[lv]) { printf("ge: ark menu: stage %d briefing has %d objectives, %d expected\n", kStage[lv], m, kWant[lv]); n = -1; break; }
        for (s32 i = 0; i < m; i++, n++) { obj[2 * n] = src[2 * i]; obj[2 * n + 1] = src[2 * i + 1]; }
    }
    if (n != 13) { for (s32 o = 0; o < nobj; o++) { obj[2 * o] = 0; obj[2 * o + 1] = 0; } return; }
    langLoadToBank(LARK, s_bankBuf[0], ARK_BANK_BYTES);
    langLoadToBank(LRUN, s_bankBuf[1], ARK_BANK_BYTES);
}
