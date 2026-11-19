/* bunker3 tool: dump the converted ROM Bunker 2 setup (doors, CCTV, alarms, pads, waypoints) as JSON. Offline, NOT the game. */
#include <stdio.h>
#include <stdlib.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
extern s32 romfileSetupConvert(u8 *, u32, const char *, const u8 *);
extern s32 sizepropdef(PropDefHeaderRecord *);
stagesetup g_CurrentSetup;
void portConLogf(const char *fmt, ...) { (void)fmt; }
int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "rb"); u32 sz; fseek(f, 0, SEEK_END); sz = ftell(f); rewind(f);
    u8 *s = malloc(sz + 16); fread(s, 1, sz, f); fclose(f);
    if (!romfileSetupConvert(s, sz, "UsetupsevbZ", NULL)) return 1;
    stagesetup S; for (int i = 0; i < 10; i++) ((u32 *)&S)[i] = ((u32 *)s)[i] ? (u32)(s + ((u32 *)s)[i]) : 0;
#define P(o) ((void *)(s + (u32)(o)))
    printf("{\"pads\":[");
    int np = 0; for (; S.pads[np].plink; np++) { PadRecord *p = &S.pads[np];
        printf("%s[%g,%g,%g,%g,%g,%g,%g,%g,%g]", np ? "," : "", p->pos.x, p->pos.y, p->pos.z, p->up.x, p->up.y, p->up.z, p->look.x, p->look.y, p->look.z); }
    printf("],\"boundpads\":[");
    int nb = 0; for (; S.boundpads[nb].plink; nb++) { BoundPadRecord *p = &S.boundpads[nb];
        printf("%s[%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g]", nb ? "," : "", p->pos.x, p->pos.y, p->pos.z, p->up.x, p->up.y, p->up.z, p->look.x, p->look.y, p->look.z,
               p->bbox.xmin, p->bbox.xmax, p->bbox.ymin, p->bbox.ymax, p->bbox.zmin, p->bbox.zmax); }
    printf("],\"props\":[");
    int i = 0; PropDefHeaderRecord *h;
    for (h = S.propDefs; h->type != PROPDEF_END; h = (PropDefHeaderRecord *)((u32 *)h + sizepropdef(h)), i++) {
        printf("%s{\"i\":%d,\"type\":%d,\"words\":%d", i ? "," : "", i, h->type, sizepropdef(h));
        if (h->type == PROPDEF_DOOR) { DoorRecord *d = (DoorRecord *)h;
            printf(",\"obj\":%d,\"pad\":%d,\"flags\":%u,\"flags2\":%u,\"link\":%d,\"maxFrac\":%d,\"perimFrac\":%d,\"accel\":%d,\"decel\":%d,\"maxSpeed\":%d,\"doorFlags\":%u,\"doorType\":%u,\"keyflags\":%u,\"autoClose\":%u,\"sound\":%u",
                d->obj, d->pad, d->flags, d->flags2, d->linkedDoorOffset, *(s32 *)&d->maxFrac, *(s32 *)&d->perimFrac, *(s32 *)&d->accel, *(s32 *)&d->decel, *(s32 *)&d->maxSpeed, d->doorFlags, d->doorType, d->keyflags, d->autoCloseFrames, d->doorOpenSound); }
        else if (h->type == PROPDEF_CCTV) { CCTVRecord *c = (CCTVRecord *)h;
            printf(",\"obj\":%d,\"pad\":%d,\"flags\":%u,\"flags2\":%u,\"lookpad\":%d,\"words_raw\":[", c->obj, c->pad, c->flags, c->flags2, c->lookpad);
            for (int k = 0; k < sizepropdef(h); k++) printf("%s%d", k ? "," : "", ((s32 *)h)[k]); printf("]"); }
        else if (sizepropdef(h) >= 4 && h->type != PROPDEF_GUARD && h->type < PROPDEF_OBJECTIVE_START) { ObjectRecord *o = (ObjectRecord *)h; printf(",\"obj\":%d,\"pad\":%d,\"flags\":%u", o->obj, o->pad, o->flags); }
        else if (h->type == PROPDEF_GUARD) { GuardRecord *g = (GuardRecord *)h; printf(",\"pad\":%d", g->PadID); }
        printf("}");
    }
    printf("],\"waypoints\":[");
    int nw = 0; if (S.pathwaypoints) for (; S.pathwaypoints[nw].padID >= 0; nw++) { waypoint *w = &S.pathwaypoints[nw]; s32 *n = P(w->neighbours);
        printf("%s{\"pad\":%d,\"g\":%d,\"n\":[", nw ? "," : "", w->padID, w->groupNum); for (int k = 0; n[k] >= 0; k++) printf("%s%d", k ? "," : "", n[k]); printf("]}"); }
    printf("],\"groups\":[");
    int ng = 0; if (S.waypointgroups) for (; S.waypointgroups[ng].neighbours; ng++) { waygroup *g = &S.waypointgroups[ng]; s32 *n = P(g->neighbours), *w = P(g->waypoints);
        printf("%s{\"n\":[", ng ? "," : ""); for (int k = 0; n[k] >= 0; k++) printf("%s%d", k ? "," : "", n[k]); printf("],\"w\":[");
        for (int k = 0; w[k] >= 0; k++) printf("%s%d", k ? "," : "", w[k]); printf("]}"); }
    printf("]}\n");
    return 0;
}
