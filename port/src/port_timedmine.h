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

/* Read-only (port_mineprops.c countdown ring): 1 while this module runs the
 * mine's fuse, with the ticks left, the current fuse length (6:00 / 3:00 /
 * 0:10 in ticks) and the step (0, 1, 2). 0 = not one of its mines (stock fuse,
 * not armed, exploded); the outputs are then left untouched. Any may be NULL. */
s32 portTimedMineInfo(const struct WeaponObjRecord *w, s32 *remain, s32 *fuse, s32 *step);

/* Rudi (t175u): the countdown runs in TIMEDMINE_TICKS ticks over whatever
 * fuse is running (6:00, 3:00 after the first B, 0:10 after the second; a
 * press starts the count again at 0). Tick k (1..30) falls at a fixed
 * fraction of the fuse, the gaps shrinking geometrically (the first one 16
 * times as long as the last); tick 30 is the moment the mine goes off. The
 * countdown ring shows TIMEDMINE_TICKS - ticks done segments and each tick
 * is one tick sound, so one segment goes dark per tick: 30 -> 29 -> ... -> 0. */
#define TIMEDMINE_TICKS 30
/* ticks done (0..30) after fuse - remain of fuse ticks have run (60 Hz) */
s32 portTimedMineTicksDone(s32 fuse, s32 remain);
/* seconds from tick k-1 to tick k (k = 1..30; tick 0 = the start) */
f32 portTimedMineTickGap(s32 fuse, s32 k);
/* countdown ticks played so far on the mine's current fuse (0..30; one per
 * frame at most, so a slow frame never skips a segment), -1 = not a mine
 * of this module. The ring shows 30 - this. */
s32 portTimedMineTicks(const struct WeaponObjRecord *w);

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
/* dev harness (showcase): jump a module mine's countdown to remain ticks of
 * its current fuse. 1 = done. */
s32 portTimedMineHarnessSetRemain(const struct WeaponObjRecord *w, s32 remain);

#endif
