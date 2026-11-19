/* Arkhangelsk v0.1: the Mission Select entry (fifth row, third slot, once Dam is unlocked), its English texts
 * and the walkthrough briefing (no objectives). The entry starts the Dam stage with portArkMenuPicked(1). */
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"

struct mission_folder_setup { void *string_ptr; u16 folder_text_preset; u16 icon_text_preset; s32 stage_id; s32 unknown; s32 type; s32 mission_num; void *briefing_name_ptr; };
extern struct mission_folder_setup mission_folder_setup_entries[];
#define ARK_TEXT_MENU 0x3F2      /* LTITLE slots: 0x3F2 the name, 0x3F3..0x3F6 the briefing pages */
#define ARK_TEXT_PAGE 0x3F3
static const char *const kPage[4] = {
    "Arkhangelsk - WALKTHROUGH BUILD v0.1.\n\nDam, Facility and Runway stacked as one level. No guards, no objectives, no radio: walk the route.\n",
    "Route: dam crest bungee - the laser plate at the dam foot (cut the 20 bolts with the watch laser) - rappel down shaft 1 into the Facility vent.\n",
    "Facility: the exit doors are open. Behind room 69's far wall the freight lift takes you down shaft 2 onto the Runway.\n",
    "Walk to the aircraft. The shafts are one-way.\n",
};
s32 portArkMenuEntry(void)
{
    for (s32 i = 0; mission_folder_setup_entries[i].folder_text_preset && i < 256; i++)
        if (mission_folder_setup_entries[i].folder_text_preset == getStringID(LTITLE, ARK_TEXT_MENU)) return i;
    return -1;
}
const char *portArkLang(s32 slot)
{
    if (slot == (s32)getStringID(LTITLE, ARK_TEXT_MENU)) return "Arkhangelsk\n";
    if (slot >= (s32)getStringID(LTITLE, ARK_TEXT_PAGE) && slot < (s32)getStringID(LTITLE, ARK_TEXT_PAGE + 4)) return kPage[slot - (s32)getStringID(LTITLE, ARK_TEXT_PAGE)];
    return NULL;
}
void portArkPatchBriefing(u16 *brief, u16 *obj, s32 nobj)
{
    for (s32 k = 0; k < 4; k++) brief[k] = (u16)getStringID(LTITLE, ARK_TEXT_PAGE + k);
    for (s32 o = 0; o < nobj; o++) { obj[2 * o] = 0; obj[2 * o + 1] = 0; }
}
