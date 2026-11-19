/* SurBunk native v5: the hatch grate's deterministic flat fall (port_surbunk.c), read by the box test */
#pragma once
typedef struct PortGrateFall {
    int state;          /* 0 = not yet, 1 = falling (flat), 3 = tipping off the catwalk into the water (v4), 2 = at rest */
    int ticks;
    float startY, floorY, restY, vy;   /* world units; restY = where the flat fall ends (on the catwalk) */
    float tipT, endX, endY, endRoll, scale;   /* v4: the tip (0..1), its end centre (world), roll (rad), the model scale */
    float bbMin[3], bbMax[3];                 /* v4: world bbox at rest */
    void *floorTile;
} PortGrateFall;
extern PortGrateFall g_PortGrateFall;
