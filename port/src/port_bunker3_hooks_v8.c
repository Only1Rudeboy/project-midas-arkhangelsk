/* port_bunker3_hooks_v8.c - default stubs for the v8 guard hooks (see port_bunker3_hooks_v8.h). Main replaces them
 * by defining B3V8_MAIN_HOOKS (build flag) and implementing the functions in his own files. Each stub logs once. */
#include <stdio.h>
#include "port_bunker3_hooks_v8.h"
#ifndef B3V8_MAIN_HOOKS
static u32 s_logged;
static void once(s32 bit, const char *what) {
    if (s_logged & (1u << bit)) return;
    s_logged |= 1u << bit;
    printf("bunker3: v8 hook stub: %s (Main hook not built yet)\n", what);
}
void b3hFlashlight(s32 chrnum, const f32 *target, s32 ticks) { (void)target; (void)ticks; once(0, "flashlight cone"); (void)chrnum; }
void b3hFlashlightOff(s32 chrnum) { (void)chrnum; }
void b3hRadioText(s32 kind, const char *post) { printf("bunker3: v8 radio check: %s %s\n", kind == 1 ? "no answer from" : kind == 2 ? "all quiet," : "asks", post ? post : "-"); }
s32 b3hRoomDark(s32 room) { (void)room; once(1, "room brightness / dark rooms"); return 0; }
s32 b3hFootprints(s32 room) { (void)room; once(2, "wet footprints"); return 0; }
s32 b3hBondAimsAt(s32 chrnum) { (void)chrnum; once(3, "Bond aims at chr (007 dodge)"); return 0; }
s32 b3hDanger(s32 room, f32 *pos) { (void)room; (void)pos; once(4, "grenade / mine on the floor"); return 0; }
s32 b3hDoorOffRest(s32 room) { (void)room; once(5, "door open against its rest state"); return 0; }
s32 b3hNearMiss(s32 chrnum) { (void)chrnum; return 0; }
#endif
/* v8.4 seams: their own switch, so Main's B3V8_MAIN_HOOKS build keeps linking until he has them (B3V8_MAIN_HOOKS_V84) */
#ifndef B3V8_MAIN_HOOKS_V84
static u32 s_logged84;
static void once84(s32 bit, const char *what) {
    if (s_logged84 & (1u << bit)) return;
    s_logged84 |= 1u << bit;
    printf("bunker3: v8.4 hook stub: %s (Main hook not built yet)\n", what);
}
void b3hHeadTurn(s32 chrnum, s32 sign) { (void)chrnum; (void)sign; once84(0, "head turn 75: facing not pulled (Main: +-90 at the end)"); }
void b3hAnimCue(s32 chrnum, s32 anim, s32 cue) { (void)chrnum; (void)anim; (void)cue; once84(1, "anim cue (reload sound / one-handed shot) not played"); }
s32 b3hShaftNoise(s32 room, f32 *pos) { (void)room; (void)pos; return 0; }
#endif
