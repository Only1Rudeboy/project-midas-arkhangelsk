/* Facility Finale package 3 (FINALE_SPEC 3.3): bullet holes on the glass panes of room 62 never despawn.
 * The stock impacts live in one 100-entry ring (explosion.c g_BulletImpactBuffer) shared with every wall hit: the
 * ten slots ahead of the write head fade out and the oldest are overwritten, so a long volley wipes its own holes.
 * Runtime fix (no ROM / stock data change): every tick the ring is scanned; an impact on a watched pane is copied
 * into a persistent store (FACEND_DECAL_MAX, a safe fixed limit) and its ring slot is retired, so each hole is drawn
 * exactly once, from the store, by the stock impact renderer (port hook after the pane's own impacts in
 * propobj.c). A pane that shatters drops its holes with it (the shards are clean, as the stock break). */
#ifndef PORT_ARK_FIN_DECALS_H
#define PORT_ARK_FIN_DECALS_H
#include <ultra64.h>
struct PropRecord;

#define FACEND_DECAL_MAX    1000    /* 10 x the stock ring (~80 KB static): a full 15 s volley of 12 + Alec */
#define FACEND_DECAL_PANES  4

void facend_decals_reset(void);
void facend_finale_stage_unload(void);   /* lv.c stage unload: the decoder + pane pointers go with the stage (QA 5.4) */
s32  facend_decals_watch(struct PropRecord *pane);     /* 1 = watched (idempotent) */
void facend_decals_tick(void);                          /* capture new impacts, drop a shattered pane's holes */
s32  facend_decals_count(struct PropRecord *pane);      /* live persistent holes on that pane (NULL: all) */
s32  facend_decals_captured(void);                      /* captured since the reset */
s32  facend_decals_capped(void);                        /* impacts left to the stock ring because the store was full */
s32  facend_decals_cleared(void);                       /* holes dropped with a shattered pane */
s32  facend_decals_oldest_age(void);                    /* ticks the oldest live hole has persisted */
/* propobj.c render hook: the persistent holes of prop for this pass (no-op for any other prop) */
Gfx *portArkFinDecalsDraw(Gfx *gdl, struct PropRecord *prop, s32 pass);
#endif
