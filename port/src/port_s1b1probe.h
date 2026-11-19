/* s1b1: state probe for the self-check (port_s1b1.c -> port_s1b1check.c) */
#ifndef PORT_S1B1PROBE_H
#define PORT_S1B1PROBE_H
typedef struct S1B1Probe {
    s32 tile92, tile93;                 /* Surface shaft floor tiles' colour (0xRGB), -1 = not Surface / not found */
    s32 envOurs;                        /* Bunker 1 runs on SurBunk's environment record */
    s32 doorsFound, doorsStock, doorsOurs;   /* Bunker shaft-bottom door props: target shade stock / ours */
    s32 grateLoaded, grateStock, grateOurs; /* Bunker room 28 grate vertices (colour 68 stock / ours) */
    s32 capHole;                        /* v4: room 28 cap drawn with the grate hole */
    s32 grate, grateFalling, grateSurf; /* v4: the carried grate in the Bunker part (present, falling, Surface state 1 closed 2 falling 3 down) */
    f32 gratePos[3], grateWant[2];      /* its position / expected x z (authored) */
    f32 grav;                           /* fall acceleration factor now */
} S1B1Probe;
void portS1B1Probe(S1B1Probe *p);
#endif
