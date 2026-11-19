/* port_b3check.h - Bunker 3 self-check: an opt-in, unattended test run (default OFF).
 *
 * Switched on only by the command line (--b3check[=agent|sa|00|007]) or GE_B3CHECK=1; without it every
 * function below is a no-op returning 0 and the game is unchanged. Runtime hooks only, the ROM is never
 * touched. Flow: boot -> straight into Bunker 3 (no menus) at the chosen difficulty -> the intro plays ->
 * Bond is put on one waypoint per room (every room of the generated level, top down) -> per stop: Bond
 * checks, guard checks, a short walk test, N PNG screenshots -> summary.json -> the game quits itself
 * (hard timeout as a backstop). Output: Data/Logs/b3check/<YYYY-MM-DD_HH-MM-SS>/. */
#ifndef PORT_B3CHECK_H
#define PORT_B3CHECK_H
#include <ultra64.h>

void portB3CheckInit(int argc, char **argv);   /* main.c, after the run log is set up */
s32  portB3CheckEnabled(void);
s32  portB3CheckDiffRow(void);                 /* front.c direct launch: 0..3 */
void portB3CheckLaunched(void);                /* front.c: right after the launch request */
void portB3CheckTick(void);                    /* lv.c, after portBunker3GameTick */
s32  portB3CheckQuitCode(void);                /* pcsched.c: >= 0 = leave now with that exit code */
s32  portB3CheckMuted(void);                   /* audio_pc.c: queue silence */
void portB3CheckOnCrash(unsigned long code, const char *what);   /* main.c crash / stall paths */
/* render thread (gfx_sdl2.cpp): pending screenshot path or NULL; done(ok) when written */
const char *portB3CheckShotPending(s32 *maxW, s32 *seq);
void portB3CheckShotDone(s32 seq, s32 ok, s32 blank, s32 w, s32 h);   /* ignored when seq is stale */
#endif
