/* v27.4 look harness (designer 428f0a1, B3WPad.look f32): the seven plan-v3 posts face their
 * live kB3WPads look (initOne/facePadLook heading = atan2(look.x, look.z)); L1_post1 keeps the
 * v27.2 rhythm (every 8 s, 4 s) and now takes the look into L2 from its pad (kB3WPads), the
 * rest facing stays +Z. Engine-free: b3nTurnYaw / b3nTurnPhase with the real rows table. */
#include <stdio.h>
#include "port_bunker3_npc.h"
#include "looks_tbl.h"
extern int strcmp(const char *, const char *); extern float fabsf(float); extern float hypotf(float, float); extern float atan2f(float, float);
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static const B3NpcRow *row(const char *p) { for (int i = 0; i < g_b3NpcNRows; i++) if (!strcmp(g_b3NpcRows[i].pad, p)) return &g_b3NpcRows[i]; return 0; }
static const LookPad *lp(const char *n) { for (int i = 0; i < NLOOK; i++) if (!strcmp(kLook[i].name, n)) return &kLook[i]; return 0; }
int main(void) {
    for (int i = 0; i < NLOOK - 1; i++) {
        const LookPad *p = &kLook[i]; const B3NpcRow *r = row(p->name);
        float l = hypotf(p->look[0], p->look[2]), h = atan2f(p->look[0], p->look[2]) * 57.29578f;
        CHECK(r && r->beh == B3N_POST, "%s is a POST row", p->name);
        CHECK(fabsf(l - 1.0f) < 0.001f && fabsf(p->look[1]) < 0.0001f, "%s unit horizontal look", p->name);
        CHECK(strcmp(p->name, "M7_post1") || (fabsf(p->look[0]) < 0.0001f && p->look[2] > 0.999f), "M7_post1 north +Z");
        printf("post %-8s look (%.4f, %.4f, %.4f) -> heading %7.2f deg at the post%s\n", p->name, p->look[0], p->look[1], p->look[2], h,
               r && r->turnEvery ? " (turning post)" : "");
    }
    const B3NpcRow *r = row("L1_post1"); const LookPad *a = lp("L1_post1"), *t = lp("L2_T42");
    float dx = t->p[0] - a->p[0], dz = t->p[2] - a->p[2], l = hypotf(dx, dz);
    CHECK(fabsf(a->look[0] - dx / l) < 0.0005f && fabsf(a->look[2] - dz / l) < 0.0005f, "L1_post1 kB3WPads look = live L1_post1->L2_T42");
    CHECK(fabsf(a->look[0] + 0.4472f) < 0.0001f && fabsf(a->look[2] + 0.8944f) < 0.0001f, "(-0.4472, 0, -0.8944)");
    CHECK(r && r->turnEvery == 8 && r->turnSec == 4, "8 s / 4 s kept");
    CHECK(r && fabsf(r->turnLook[0] - a->look[0]) < 0.0001f && fabsf(r->turnLook[1] - a->look[2]) < 0.0001f, "table turnLook = kB3WPads look");
    float yl = b3nTurnYaw(1, a->look[0], a->look[2], r), yr = b3nTurnYaw(0, a->look[0], a->look[2], r), yt = b3nTurnYaw(1, 0, 0, r);
    CHECK(fabsf(yl - atan2f(dx, dz)) < 0.001f, "look phase heading at L2_T42");
    CHECK(fabsf(yr - 0.0f) < 0.0001f, "rest phase +Z (v27.2 rest facing)");
    CHECK(fabsf(yt - yl) < 0.001f, "pad without look -> table turnLook, same heading");
    /* 16 s of ticks the way v2Tick runs it: the facing changes exactly at 0, 4, 8, 12 s */
    int prev = -1, changes = 0, look = 0;
    for (int tk = 0; tk < 16 * 60; tk++) { int ph = b3nTurnPhase(tk, r->turnEvery, r->turnSec); if (ph != prev) { prev = ph; changes++; } look += ph; }
    CHECK(changes == 4 && look == 8 * 60, "16 s: 4 facing changes, 8 s looking");
    printf("L1_post1: rest %.1f deg (+Z) for 4 s, then %.2f deg into L2 (T42) for 4 s, every 8 s; look from kB3WPads\n", yr * 57.29578f, yl * 57.29578f);
    printf("look harness: %d checks, %d fails\n", checks, fails);
    return fails != 0;
}
