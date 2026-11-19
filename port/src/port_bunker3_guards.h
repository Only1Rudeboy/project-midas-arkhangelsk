/* port_bunker3_guards: v27.1 Bunker 3 guards in the game (rows/types: port_bunker3_npc.h).
 * Setup: GUARD + weapon + hat records appended after Main's records (chrnum 300+row), only
 * the rows of the selected difficulty; the stock Bunker 2 guards stay skipped (prop.c asks
 * portBunker3SkipGuardRec per record). Tick: stats once, posts (stock SIMPLE_GUARD lists),
 * patrols with stops and facing (C while unalerted), sitters (anim 43, wake 45), bunk
 * sleepers (fallback stand pad until the bunk anims 52+ exist), civilians (surrender / flee),
 * ambusher (reacts within 4 m). */
#ifndef PORT_BUNKER3_GUARDS_H
#define PORT_BUNKER3_GUARDS_H
#include <ultra64.h>
#define B3GD_CHRNUM0 300
void b3gdReset(s32 diff);
/* the templates are stock records (guard, a weapon assigned to a chr, a hat assigned to a chr) */
s32  b3gdAppend(const void *guardTpl, const void *weaponTpl, const void *hatTpl);
s32  b3gdFirstWord(void);          /* word index of the first appended record, -1 none */
void b3gdTick(s32 now);
s32  b3gdRingFree(void *chr);      /* O7: may this chr be sent (not boss / civilian / sitting / sleeping / claimed) */
void b3gdClaim(void *chr);         /* O7 took it over (ring, ambush) */
s32  b3gdBlind(void *chr);         /* sleeping: does not see the prisoner */
void b3gdApplyType(void *chr, s32 type, s32 diff);   /* stats for spawned chrs (alarm squad) */
s32  b3gdCount(s32 *props);
s32  b3gdRadioCalled(void);       /* v27.3: the G6 radio call happened (no alarm: see b3nAlarmInputs) */
s32  b3gdRaiserAlarm(void);       /* v27.2: alarm id (0-based) a raiser stands at, -1 none */
s32 b3gdLiveType(void *chr);   /* v28.1: B3N_* type of one of ours, -1 */
/* v28.5.1: the stock radius-20 spawn test failed for one of our guards (GuardRecord *, PadRecord *): retry with the
 * b3rSpawnFallback radii; 1 = *pos (coord3d *) / *stan (StandTile **) are set and the chr may be allocated */
s32 b3gdSpawnFallback(const void *guardRec, void *padRec, void *pos, void *stan);
#endif
