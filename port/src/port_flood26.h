/* port_flood26.h - flood_v26: the Caverns flood (007, one player). See port_flood26.c. */
#ifndef PORT_FLOOD26_H
#define PORT_FLOOD26_H

/* water query (world units; -1e30 = no water; t in s after the trigger, any t = prediction) */
s32  portFlood26Active(void);
f32  portFlood26Time(void);                                   /* s since the trigger, -1 = dry */
f32  portFlood26LevelAt(s32 room, f32 t);                     /* the room's level at t (v27.5: the basin model) */
f32  portFlood26LevelW(s32 room);                             /* now */
f32  portFlood26LevelPosAt(s32 room, f32 x, f32 z, f32 t);    /* at a spot (v27.5: = the room level, no front) */
f32  portFlood26WaterAt(StandTile *t, f32 x, f32 z);          /* now, at a spot on a tile */
f32  portFlood26TimeToDepth(s32 room, f32 x, f32 z, f32 floorY, f32 depth);   /* first t with depth there; 1e30 never */

/* hooks */
void portFlood26LevelBegin(s32 levelid, void *stanfile);      /* bg.c, after the stock stan load: S1 stan */
s32  portFlood26RoomVtx(s32 roomnum, u8 *dst, s32 len, s32 result);          /* bg.c room vertices: S1 block */
s32  portFlood26RoomGdl(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded);  /* bg.c room display list: S1 block */
void portFlood26Setup(void);                                  /* prop.c, setup loaded */
void portFlood26Tick(void);                                   /* lv.c */
f32  portFlood26Floor(f32 floorY);                            /* bondview2.c: Bond's floor -> buoyancy */
void portFlood26Drag(void);                                   /* bondview2.c: fall braked in the water */
void portFlood26Gate(void);                                   /* bondview2.c: the climb out */
Gfx *portFlood26ScreenTint(Gfx *gdl);                         /* bondview2.c */
Gfx *portFlood26RoomWater(Gfx *gdl, s32 room);                /* bg.c translucent pass */
f32  portFlood26ChrGround(ChrRecord *chr, f32 x, f32 z, f32 ground);   /* chr.c */
s32  portFlood26AiHold(ChrRecord *chr);                       /* chrai.c */
s32  portFlood26DoorCloseVeto(ObjectRecord *obj);             /* chrai.c AI_DoorClose: 1 = a held door (v27.5) */
s32  portFlood26Driven(ChrRecord *chr);                       /* chraction.c */
s32  portFlood26ConCmd(const char *arg, const char *arg2);    /* port_console.c */

typedef struct {
    s32 armed, phase; f32 t;
    s32 flees, safe, rest, drowned, civDrowned, climbs, chrClimbs, drains, dragClamps, floatAdds, doors, doorOpens, surfTris;
    s32 s1Stan, s1Gdl, s1Pad, s1Wp;
    f32 tRel, t2;                         /* v27.5: the spiral released / stage 2 started (s, -1 = not yet) */
    s32 stage2, gateBlocks, vetoes, nLow, nUp;
} F26Stats;
s32  portFlood26Stats(F26Stats *s);
#endif
