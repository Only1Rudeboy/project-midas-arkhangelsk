/* v28.1 bunk placement (anims 52 / 53): which bunks of the live designer data fit, the facing, the stand-up walk. */
#include <stdio.h>
#include <ultra64.h>
#include "port_b3v28.h"
#pragma GCC diagnostic ignored "-Wunused-const-variable"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "port_bunker3_geo.h"
extern int strcmp(const char *, const char *);
extern float sqrtf(float);
extern float fabsf(float);
static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { fails++; printf("FAIL: %s\n", m); } } while (0)
static int fitsByName(const char *n, float *yaw) {
    for (int i = 0; i < B3_NNAMES; i++)
        if (kB3Names[i].kind == 7 && !strcmp(kB3Names[i].name, n)) {
            const B3SitPad *t = &kB3SitPads[B3_NSEATS + kB3Names[i].idx];
            if (yaw) *yaw = b3vBunkYaw(t->look);
            return b3vBunkFits(t->p, t->look, t->bind);
        }
    return -1;
}
int main(void) {
    int nfit = 0, nb = 0;
    char line[160]; int o = 0;
    for (int i = 0; i < B3_NNAMES; i++) {
        if (kB3Names[i].kind != 7) continue;
        const B3SitPad *t = &kB3SitPads[B3_NSEATS + kB3Names[i].idx];
        int f = b3vBunkFits(t->p, t->look, t->bind);
        nb++; nfit += f;
        if (f && o < 120) o += snprintf(line + o, sizeof line - o, " %s", kB3Names[i].name);
    }
    printf("bunk: %d bunks, %d fit the anims:%s\n", nb, nfit, line);
    float y = 0;
    CHECK(fitsByName("K1_bunk1", &y) == 1 && fitsByName("K1_bunk3", NULL) == 1 && fitsByName("K1_bunk5", NULL) == 1 && fitsByName("K1_bunk7", NULL) == 1, "K1_bunk1/3/5/7 fit");
    CHECK(fitsByName("K1_bunk2", NULL) == 0 && fitsByName("K1_bunk8", NULL) == 0, "upper bunks do not fit");
    CHECK(fitsByName("K1_bunk9", NULL) == 0, "mirrored bunk (stand-up on the right) does not fit");
    CHECK(fabsf(y - 3.14159265f) < 1e-4f || fabsf(y + 3.14159265f) < 1e-4f, "K1_bunk1 head +z: faces -z (yaw pi)");
    {   /* surface 32 BG over the floor = 59.3 cm, stand-up 52 BG = 96.4 cm */
        const float s = 1.854206f; float p[3] = { 0, 32, 0 }, h[3] = { 0, 0, 1 }, u[3] = { 52, 0, 0 }, um[3] = { -52, 0, 0 }, uf[3] = { 70, 0, 0 };
        CHECK(b3vBunkFits(p, h, u) && !b3vBunkFits(p, h, um) && !b3vBunkFits(p, h, uf), "synthetic bunk: left only, 52 BG only");
        printf("bunk: surface %.1f cm, stand-up walk %.1f cm, yaw K1_bunk1 %.4f\n", 32 * s, 52 * s, y);
    }
    CHECK(nfit == 4, "exactly the 4 K1 lower bunks on the left fit");
    printf("bunk: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
