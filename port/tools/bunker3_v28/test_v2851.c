/* v28.5.1 regression tests, engine-free (port_bunker3_rules.c, port_b3v28.c):
 *  intro: the stock Bunker 2 intro as romfile_setup.c lays it out on the PC (SPAWN type word native,
 *         every other type word N64 byte order = type << 24), rebuilt by b3rIntroRebuild with the
 *         start weapons, then walked the INTRO_TYPE way (bondview.h) - every stock record, the added
 *         ITEM / AMMO records and END come out; v28.5 read the raw word and stopped at CAMERA.
 *  cctv:  b3vCctvSees with the real cameras (port_bunker3_geo.h): Bond on S3_start (surface) is in the
 *         stock 2D view of the W1 camera below him (the v28.5 alarm at tick 300) - now seen by none; on
 *         each camera's own floor he is seen, one storey down not, and never during the intro.
 *  spawn: b3rSpawnFallback tries 10 / 5 / 0 after the stock radius 20 (engine side: test_sim). */
#include <stdio.h>
#include <ultra64.h>
#include "port_bunker3_rules.h"
#include "port_b3v28.h"
#pragma GCC diagnostic ignored "-Wunused-const-variable"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "port_bunker3_geo.h"
#include <math.h>
extern int strcmp(const char *, const char *);
extern float atan2f(float, float);
extern float sqrtf(float);
extern float fabsf(float);

static int fails, passes;
#define CHECK(c, ...) do { if (c) passes++; else { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ------------------------------------------------------------------ intro */
#define WALK_TYPE(w) ((s32)((u32)(w) >> 24))   /* = bondview.h INTRO_TYPE on the PC */
static int same(const void *a, const void *b, s32 n) { const u8 *x = a, *y = b; for (s32 i = 0; i < n; i++) if (x[i] != y[i]) return 0; return 1; }
static u32 K8(s32 t) { return (u32)t << 24; }
static s32 put(u32 *w, s32 o, s32 type, s32 nwords, s32 a1, s32 a2) {
    w[o] = type == 0 ? 0u : K8(type);
    for (s32 i = 1; i < nwords; i++) w[o + i] = 0;
    if (nwords > 1) w[o + 1] = (u32)a1;
    if (nwords > 2) w[o + 2] = (u32)a2;
    return o + nwords;
}
/* the stock Bunker 2 intro (Ub2 setup): CAMERA x3, WATCH, SPAWN 0x31, ITEM 0x1, ITEM 0x3c, AMMO, CUFF 3, SWIRL x9, END */
static s32 stockIntro(u32 *w) {
    s32 o = 0;
    for (s32 i = 0; i < 3; i++) o = put(w, o, 6, 10, 100 * i, 200);
    o = put(w, o, 7, 3, 10, 30);
    o = put(w, o, 0, 3, 0x31, 0);
    o = put(w, o, 1, 4, 0x1, -1);
    o = put(w, o, 1, 4, 0x3c, -1);
    o = put(w, o, 2, 4, 1, 7);
    o = put(w, o, 5, 2, 3, 0);
    for (s32 i = 0; i < 9; i++) o = put(w, o, 3, 8, i, 0);
    w[o++] = K8(9);
    return o;
}
static s32 walk(const u32 *w, s32 *types, s32 max) {   /* the engine walkers: by INTRO_TYPE until END */
    s32 o = 0, n = 0, t;
    while ((t = WALK_TYPE(w[o])) != B3R_INTRO_END && n < max) { types[n++] = t; if (b3rIntroWords(t) <= 0) return -1; o += b3rIntroWords(t); }
    return n < max ? n : -1;
}
static void testIntro(void) {
    u32 src[256], dst[256];
    s32 ns = stockIntro(src);
    s32 st[64], nt = walk(src, st, 64);
    CHECK(nt == 18 && st[0] == 6 && st[3] == 7 && st[4] == 0 && st[8] == 5 && st[17] == 3, "stock intro walks: %d records", nt);
    /* v28.5: the raw word of the first record is 0x06000000, no intro type -> "intro type 100663296 unknown" */
    CHECK(src[0] == 100663296u && b3rIntroWords((s32)src[0]) == 0, "v28.5 raw read: first record 0x%08x unknown", src[0]);
    CHECK(b3rIntroType(src[0]) == 6 && b3rIntroTypeWord(0) == 0 && b3rIntroTypeWord(1) == 0x01000000u && b3rIntroTypeWord(9) == 0x09000000u, "type words: SPAWN native, others << 24");
    /* the start weapons (setupIntro): ITEM silenced PP7 (0x4), AMMO 9mm 56, ITEM camera (from Secret Agent) */
    u32 extra[12]; s32 ne = 0;
    ne = put(extra, ne, 1, 4, 0x4, -1); ne = put(extra, ne, 2, 4, 1, 56); ne = put(extra, ne, 1, 4, 0x1d, -1);
    s32 n = b3rIntroRebuild(src, dst, 256, extra, ne);
    CHECK(n == ns + ne, "rebuild: %d words (stock %d + %d)", n, ns, ne);
    s32 dt[64], nd = walk(dst, dt, 64);
    CHECK(nd == nt + 3 && same(dt, st, nt * (s32)sizeof *st) && dt[nt] == 1 && dt[nt + 1] == 2 && dt[nt + 2] == 1, "rebuilt intro walks: %d records, stock order kept, ITEM AMMO ITEM appended", nd);
    CHECK(same(dst, src, (ns - 1) * 4) && dst[n - 1] == 0x09000000u, "stock words unchanged, END = 0x09000000");
    s32 o = ns - 1;
    CHECK(dst[o] == 0x01000000u && dst[o + 1] == 0x4 && dst[o + 4] == 0x02000000u && dst[o + 6] == 56, "PP7 + 56 rounds read back");
    CHECK(b3rIntroRebuild(src, dst, ns + ne - 1, extra, ne) == -1 && b3rIntroRebuild(src, dst, ns + ne, extra, ne) == ns + ne, "capacity: END counted");
    u32 bad[4] = { K8(12), 0, 0, K8(9) };
    CHECK(b3rIntroRebuild(bad, dst, 256, extra, ne) == -1, "unknown record type refused");
    printf("intro: stock %d records / %d words -> %d records / %d words (ITEM PP7, AMMO 56, ITEM camera, END 0x%08x)\n", nt, ns, nd, n, dst[n - 1]);
}

/* ------------------------------------------------------------------ cctv */
static int stockYawSees(const B3Cam *c, const f32 p[3]) {   /* the stock test without range: yaw +-45 deg of the camera's aim, 2D */
    f32 aim = atan2f(c->look[0] - c->mount[0], c->look[2] - c->mount[2]), to = atan2f(p[0] - c->mount[0], p[2] - c->mount[2]);
    f32 d = to - aim; while (d > 3.14159265f) d -= 6.2831853f; while (d < -3.14159265f) d += 6.2831853f;
    return fabsf(d) <= 0.78539816f;
}
static void testCctv(void) {
    s32 st = -1;
    for (s32 i = 0; i < B3_NNAMES; i++) if (kB3Names[i].kind == 1 && !strcmp(kB3Names[i].name, "S3_start")) st = kB3Names[i].idx;
    CHECK(st >= 0, "S3_start found (%d)", st);
    if (st < 0) return;
    const f32 *p = kB3XPads[st].p;
    f32 eye = p[1] + B3V_BOND_EYE_BG;
    s32 stock2d = 0, seen = 0, own = 0, below = 0, intro = 0;
    for (s32 i = 0; i < B3_NCAMS; i++) {
        const B3Cam *c = &kB3Cams[i];
        f32 dx = p[0] - c->mount[0], dz = p[2] - c->mount[2];
        if (stockYawSees(c, p)) { stock2d++; printf("cctv: camera %d (room %d, mount y %.0f) has S3_start in its stock 2D view (%.0f BG away, Bond eye y %.0f)\n", i, c->room, (double)c->mount[1], (double)sqrtf(dx * dx + dz * dz), (double)eye); }
        seen += b3vCctvSees(c->mount[1], c->look[1], eye, 0, 1) + b3vCctvSees(c->mount[1], c->look[1], p[1], 0, 1);
        f32 floorEye = c->look[1] + B3V_BOND_EYE_BG;
        own += b3vCctvSees(c->mount[1], c->look[1], floorEye, 0, 1) && b3vCctvSees(c->mount[1], c->look[1], floorEye - 60.0f, 0, 1) && !b3vCctvSees(c->mount[1], c->look[1], floorEye, 0, 0);
        below += b3vCctvSees(c->mount[1], c->look[1], floorEye - 420.0f, 0, 1);
        intro += b3vCctvSees(c->mount[1], c->look[1], floorEye, 1, 1);
    }
    CHECK(stock2d >= 1, "the stock 2D test has S3_start in view of %d camera(s) (the v28.5 alarm)", stock2d);
    CHECK(seen == 0, "Bond on S3_start: seen by %d cameras (must be 0)", seen);
    CHECK(own == B3_NCAMS, "Bond on the camera's own floor (eye, crouched): seen by %d of %d", own, B3_NCAMS);
    CHECK(below == 0 && intro == 0, "one storey down: %d, during the intro: %d (must be 0)", below, intro);
    printf("cctv: S3_start in %d stock 2D view(s), seen by %d; own floor %d / %d, a storey down %d, intro %d\n", stock2d, seen, own, B3_NCAMS, below, intro);
}

/* ------------------------------------------------------------------ spawn */
static f32 s_free; static s32 s_tries;
static s32 fitsBelow(void *ctx, f32 r) { (void)ctx; s_tries++; return r <= s_free; }
static void testSpawn(void) {
    f32 r = -2; s32 ok;
    CHECK(b3rSpawnFallbackRadius(0) == 10.0f && b3rSpawnFallbackRadius(1) == 5.0f && b3rSpawnFallbackRadius(2) == 0.0f && b3rSpawnFallbackRadius(3) < 0, "radii 10 / 5 / 0");
    s_free = 12; s_tries = 0; ok = b3rSpawnFallback(fitsBelow, NULL, &r);
    CHECK(ok && r == 10.0f && s_tries == 1, "free up to 12: radius 10");
    s_free = 6; s_tries = 0; ok = b3rSpawnFallback(fitsBelow, NULL, &r);
    CHECK(ok && r == 5.0f && s_tries == 2, "free up to 6 (a seat): radius 5");
    s_free = 0; s_tries = 0; ok = b3rSpawnFallback(fitsBelow, NULL, &r);
    CHECK(ok && r == 0.0f && s_tries == 3, "blocked circle (a bunk): radius 0");
    s_free = -1; r = -2; ok = b3rSpawnFallback(fitsBelow, NULL, &r);
    CHECK(!ok && r == -2 && !b3rSpawnFallback(NULL, NULL, &r), "nothing fits: not placed, radius untouched");
    printf("spawn: fallback radii 10 / 5 / 0 after the stock 20\n");
}

int main(void) {
    testIntro(); testCctv(); testSpawn();
    printf("%s: %d checks, %d failed\n", fails ? "FAIL" : "ALL PASS", passes + fails, fails);
    return fails ? 1 : 0;
}
