/* v18 offline test of the room 19 crane (port_gen19_core.h g19Crane*), host
 * build, no game: driven with room 19's stock vertices + list (dumped by
 * test_crane.py from the asset C streams = ROM BG).
 *   test_crane run <dir>   C checks + crane_poses.txt (t dx drop th, then every crane vertex) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
typedef uint8_t u8; typedef int8_t s8; typedef uint16_t u16; typedef int16_t s16; typedef uint32_t u32; typedef int32_t s32;
typedef uint64_t u64; typedef int64_t s64; typedef float f32; typedef double f64;
#define MAGNETIC_HUM_SFX 246
#define ENGINE_ROOM_SFX 60
#include "../../src/port_gen19_geo.h"
#include "../../src/port_gen19_core.h"

static int fails, passes;
#define CHECK(c, ...) do { if (c) { passes++; printf("PASS "); } else { fails++; printf("FAIL "); } printf(__VA_ARGS__); printf("\n"); } while (0)
static u8 *readf(const char *dir, const char *n, long *len)
{
    char p[512]; FILE *f; u8 *b;
    snprintf(p, sizeof p, "%s/%s", dir, n);
    f = fopen(p, "rb"); if (!f) { perror(p); exit(2); }
    fseek(f, 0, SEEK_END); *len = ftell(f); fseek(f, 0, SEEK_SET);
    b = malloc(*len + 1); if (fread(b, 1, *len, f) != (size_t)*len) exit(2); fclose(f);
    return b;
}
static G19Cmd *convert(const u8 *b, s32 n)
{
    G19Cmd *g = malloc(n / 8 * sizeof *g); s32 i;
    for (i = 0; i < n / 8; i++) { g[i].w0 = g19Get(b + i * 8); g[i].w1 = g19Get(b + i * 8 + 4); }
    return g;
}
static G19Snap S;
static G19Crane C, C2;
int main(int argc, char **argv)
{
    long dll, vtl; const char *why; const char *dir;
    u8 *dl0, *vtx, *buf, *v2; G19Cmd *g;
    s32 alloc = 160000, out, n, st = 0, len = 0, k, i, f;
    f64 t, T, maxTh = 0, maxStep = 0, minHookY = 1e9, maxV = 0;
    FILE *o; char p[512];
    if (argc < 3 || strcmp(argv[1], "run")) { fprintf(stderr, "usage: test_crane run <dir>\n"); return 2; }
    dir = argv[2];
    dl0 = readf(dir, "stock_dl.bin", &dll); vtx = readf(dir, "stock_vtx_host.bin", &vtl);
    CHECK(vtl == G19_STOCK_NVTX * 16, "stock vertices: %ld bytes", vtl);
    /* ---- find by content */
    CHECK(g19CraneFind(&C, vtx, G19_STOCK_NVTX), "crane found by content: %d vertices (trolley %d, cable anchors %d, hook %d, cable bottoms %d)%s%s",
          C.n, C.nT, C.nCT, C.nH, C.nCB, C.why ? " - " : "", C.why ? C.why : "");
    CHECK(fabs(C.len0 - 59.6) < 15 && fabs(C.cable0 - 42) < 1e-9, "crane: pendulum length %.2f (anchor -> hook centre), cable %.1f", C.len0, C.cable0);
    T = g19CraneCycle();
    CHECK(T > 40 && T < 120, "crane: working cycle %.2f s", T);
    /* ---- shot-out lights (colours >>2) do not change the split */
    v2 = malloc(vtl); memcpy(v2, vtx, vtl);
    for (i = 0; i < G19_STOCK_NVTX; i++) { v2[i * 16 + 12] >>= 2; v2[i * 16 + 13] >>= 2; v2[i * 16 + 14] >>= 2; }
    CHECK(g19CraneFind(&C2, v2, G19_STOCK_NVTX) && C2.n == C.n && !memcmp(C2.role, C.role, C.n) && !memcmp(C2.idx, C.idx, C.n * 2), "crane: same split with every colour >>2 (shot-out lights)");
    /* ---- fail closed */
    memcpy(v2, vtx, vtl);
    for (i = 0; i < C.n; i++) if (C.role[i] == G19C_CABLEBOT) { s16 x; memcpy(&x, v2 + C.idx[i] * 16, 2); x += 1; memcpy(v2 + C.idx[i] * 16, &x, 2); break; }
    CHECK(!g19CraneFind(&C2, v2, G19_STOCK_NVTX), "fail closed: cable bottom moved off its anchor -> stock crane (%s)", C2.why ? C2.why : "-");
    memcpy(v2, vtx, vtl);
    for (i = 0; i < C.n; i++) if (C.role[i] == G19C_HOOK) { s16 y = 500; memcpy(v2 + C.idx[i] * 16 + 2, &y, 2); }
    CHECK(!g19CraneFind(&C2, v2, G19_STOCK_NVTX), "fail closed: hook missing -> stock crane (%s)", C2.why ? C2.why : "-");
    memcpy(v2, vtx, vtl);
    for (i = 0; i < 300; i++) { s16 q[3] = { 160, 70, -245 }; memcpy(v2 + (600 + i) * 16, q, 6); }
    CHECK(!g19CraneFind(&C2, v2, G19_STOCK_NVTX), "fail closed: more vertices in the crane boxes than the capacity -> stock crane (%s)", C2.why ? C2.why : "-");
    memcpy(v2, vtx, vtl);
    {   /* an old-block vertex placed in the trolley box */
        s16 q[3] = { 160, 70, -245 }; memcpy(v2 + kG19Old[3][0] * 16, q, 6);
        CHECK(!g19CraneFind(&C2, v2, G19_STOCK_NVTX), "fail closed: hidden stock-block vertex inside the crane -> stock crane (%s)", C2.why ? C2.why : "-");
    }
    /* ---- motion: t = 0 is the stock pose; per-tick continuity; envelope */
    snprintf(p, sizeof p, "%s/crane_poses.txt", dir); o = fopen(p, "w");
    g19CraneFind(&C, vtx, G19_STOCK_NVTX);
    {
        s32 same = 1; s16 prev[G19_CRANE_CAP][3];
        for (i = 0; i < C.n; i++) { s16 q[3], v; g19CranePose(&C, i, 0.0, q, &v); same &= !memcmp(q, C.base[i], 6) && v == C.baseV[i]; memcpy(prev[i], q, 6); }
        CHECK(same, "crane: pose at t = 0 = stock vertices (positions + UVs)");
        for (f = 1, t = 0; t < 2.2 * T; f++)
        {
            f64 dx, drop, acc, spd;
            t = f / 60.0; g19CraneStep(&C, t); g19CraneKin(t, &dx, &drop, &acc, &spd);
            if (fabs(C.th) > maxTh) maxTh = fabs(C.th);
            if (spd > maxV) maxV = spd;
            if (f % 6 == 0) fprintf(o, "P %.6f %.6f %.6f %.9f %.6f\n", t, dx, drop, C.th, spd);
            for (i = 0; i < C.n; i++)
            {
                s16 q[3], v; f64 d;
                g19CranePose(&C, i, t, q, &v);
                d = sqrt((double)(q[0] - prev[i][0]) * (q[0] - prev[i][0]) + (double)(q[1] - prev[i][1]) * (q[1] - prev[i][1]) + (double)(q[2] - prev[i][2]) * (q[2] - prev[i][2]));
                if (d > maxStep) maxStep = d;
                memcpy(prev[i], q, 6);
                if (C.role[i] == G19C_HOOK && q[1] < minHookY) minHookY = q[1];
                if (f % 6 == 0) fprintf(o, "V %d %d %d %d %d %d\n", C.idx[i], C.role[i], q[0], q[1], q[2], v);
            }
        }
    }
    fclose(o);
    CHECK(maxStep <= 2.0, "crane: smooth - largest vertex move between two 60 Hz frames %.2f units (<= 2)", maxStep);
    CHECK(maxTh > 0.004 && maxTh < 0.09, "crane: hook sway visible but small: max %.2f deg", maxTh * 180 / G19_PI);
    CHECK(minHookY >= G19C_HOOK_MIN_Y - 0.5, "crane: lowest hook point y %.1f room-local (BG %.1f, limit %.1f)", minHookY, minHookY + kG19Origin[1], G19C_HOOK_MIN_Y + kG19Origin[1]);
    CHECK(fabs(maxV - G19C_TRAVEL_V) < 0.5, "crane: trolley top speed %.1f BG/s", maxV);
    {   /* periodic: back at the stock place at the end of each cycle */
        f64 dx, drop, acc, spd; g19CraneKin(T - 0.01, &dx, &drop, &acc, &spd);
        CHECK(fabs(dx) < 1e-6 && fabs(drop) < 1e-6, "crane: cycle ends at the stock place (dx %.2g, drop %.2g)", dx, drop);
    }
    /* ---- snapshot: crane written only into slots that show the generator, after the chunk copies, colours untouched */
    buf = calloc(1, alloc); memcpy(buf, dl0, dll);
    out = g19PatchDl(buf, alloc, (s32) dll, G19_STOCK_NVTX * 16, 0, &why);
    g = convert(buf, out); n = out / 8;
    CHECK(out > 0 && g19TailFind(g, n, &st, &len, &why), "snapshot setup: list patched, tail found");
    for (k = 0; k < G19_SNAP_N; k++) S.slot[k] = malloc(G19_SNAP_BYTES);
    g19InitSlots(&S); S.tailStart = st; S.tailLen = len; S.show = 1; S.crane = &C;
    g19Invalidate(&S, vtx);
    t = 20.0; g19CraneStep(&C, t);
    for (k = 0; k < G19_SNAP_N; k++) g19Refresh(&S, k, vtx, g, t);
    {
        s32 good = 1, col = 1, other = 1;
        for (k = 0; k < G19_SNAP_N; k++)
            for (i = 0; i < C.n; i++) { s16 q[3], v; g19CranePose(&C, i, t, q, &v); good &= !memcmp(S.slot[k] + C.idx[i] * 16, q, 6) && !memcmp(S.slot[k] + C.idx[i] * 16 + 10, &v, 2); col &= !memcmp(S.slot[k] + C.idx[i] * 16 + 12, vtx + C.idx[i] * 16 + 12, 4); }
        for (i = 0; i < G19_STOCK_NVTX; i++)
        {
            s32 j, crane = 0, old = 0;
            for (j = 0; j < C.n; j++) if (C.idx[j] == i) crane = 1;
            for (j = 0; j < G19_NOLD; j++) if (kG19Old[j][0] == i) old = 1;
            if (!crane && !old) other &= !memcmp(S.slot[0] + i * 16, vtx + i * 16, 16);
        }
        CHECK(good && col, "snapshot: every slot holds the posed crane at t=%.1f, colours as live", t);
        CHECK(other, "snapshot: every other non-block room vertex = live (crane writes nothing else)");
    }
    {   /* a shot-out light re-copies a chunk from the shadow: the crane is posed again on top */
        memcpy(v2, vtx, vtl);
        for (i = 0; i < C.n; i++) v2[C.idx[i] * 16 + 12] >>= 2;
        for (f = 0; f < G19_CHUNKS * G19_SNAP_N + 8; f++) { t += 1.0 / 60; g19CraneStep(&C, t); g19Refresh(&S, f % G19_SNAP_N, v2, g, t); }
        {
            s32 good = 1, col = 1;
            for (i = 0; i < C.n; i++) { s16 q[3], v; g19CranePose(&C, i, t, q, &v); k = (f - 1) % G19_SNAP_N; good &= !memcmp(S.slot[k] + C.idx[i] * 16, q, 6); col &= S.slot[k][C.idx[i] * 16 + 12] == v2[C.idx[i] * 16 + 12]; }
            CHECK(good && col, "snapshot: shot-out crane colours reach the slot, crane still posed over the re-copied chunk");
        }
    }
    {   /* HQ off: the stock crane in every slot */
        s32 good = 1;
        S.show = 0; S.genNow++;
        for (k = 0; k < G19_SNAP_N; k++) g19Refresh(&S, k, v2, NULL, t + 1);
        for (k = 0; k < G19_SNAP_N; k++) for (i = 0; i < C.n; i++) good &= !memcmp(S.slot[k] + C.idx[i] * 16, v2 + C.idx[i] * 16, 16);
        CHECK(good, "HQ off: every slot shows the stock crane (look only)");
    }
    printf("%d PASS, %d FAIL\n", passes, fails);
    return fails != 0;
}
