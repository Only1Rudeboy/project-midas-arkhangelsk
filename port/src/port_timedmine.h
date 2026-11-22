/* In-game timed mine. Every placed mine starts at 6:00. The action button
 * (B / use), within the normal use range, drops the remaining time to 3:00
 * and a second press drops it to 0:10. Further presses do nothing.
 * Durations are 60 Hz ticks, the same clock g_ClockTimer advances. */
#ifndef PORT_TIMEDMINE_H
#define PORT_TIMEDMINE_H

struct WeaponObjRecord;
struct PropRecord;

/* Called when Bond throws a timed mine, in place of the stock few-second timer. */
/* 1: the 6:00 fuse runs (007, 1 player). 0: not armed here, keep the stock timer. */
s32 portTimedMineOnThrown(struct WeaponObjRecord *w);

/* Stage load: forget every mine of the previous stage. */
void portTimedMineReset(void);

/* Called from the stock smoke tick. Returns 1 when this module owns the fuse
 * (the stock decrement is skipped). Returns 0 on the frame the mine should
 * explode, with weapon->timer set to 0 so the stock propExplode path runs. */
s32 portTimedMineAdvance(struct PropRecord *prop, struct WeaponObjRecord *w);

/* B / use. 1 if a mine in front of Bond was stepped. */
s32 portTimedMineTryUse(void);

/* Harness. Press ignores facing and steps the nearest armed mine.
 * Remain is ticks left, or -1 if none. Step is 0 (6:00), 1 (3:00), 2 (0:10). */
void portTimedMineHarnessDrop(void);
void portTimedMineHarnessPress(void);
s32 portTimedMineHarnessRemain(void);
s32 portTimedMineHarnessStep(void);
s32 portTimedMineHarnessExploded(void);
/* Beeps since the last fuse start / press, with the first and the latest interval (s). */
s32 portTimedMineHarnessBeeps(f32 *first, f32 *last);

#endif
