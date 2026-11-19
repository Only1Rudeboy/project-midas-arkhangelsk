#ifndef PORT_DIFF_H
#define PORT_DIFF_H
/* v4f: five difficulties (file.c). DIFFICULTY_007 + g_portDiffMode. */
#define PORT_DIFF_HARD   1   /* new "007" (hardcore) */
#define PORT_DIFF_CUSTOM 2   /* "Benutzerdefiniert" = ROM 007 with sliders */
#define PORT_DIFF_ROW_HARD   3   /* rows on the difficulty screen */
#define PORT_DIFF_ROW_CUSTOM 4

/* new 007, on top of the 00 Agent base values (lv.h DEFAULT_00_*) */
#define PORT_HARD_HEALTH    1.6f   /* enemy health x1.6 (chr maxdamage) */
#define PORT_HARD_DAMAGE    1.5f   /* damage enemies deal to Bond x1.5 */
#define PORT_HARD_ACCURACY  1.35f  /* g_AiAccuracyModifier (00 Agent 1.0) */
#define PORT_HARD_REACTION  0.35f  /* 35% of the way from 00 reaction to instant */
#define PORT_HARD_AMMO      0.7f   /* ammo pickups x0.7 (00 Agent 1.0) */
#define PORT_HARD_ARMOR     0.75f  /* body armour pickups x0.75 */
#define PORT_HARD_EXPLOSION 1.25f  /* explosion damage to Bond x1.25 */
#define PORT_HARD_AUTOGUN   1.25f  /* auto-gun damage x1.25 */

extern s32 g_portDiffMode;
s32 portDiffIsHard(void);
s32 portDiffBestTime(s32 folder, s32 stage, s32 mode);
s32 portCheatTargetTime(s32 stage);
#endif
