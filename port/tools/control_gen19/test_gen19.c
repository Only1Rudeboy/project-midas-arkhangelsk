/* Offline test of port_gen19_core.h (host build, no game): the same core code
 * port_gen19.c runs, driven with room 19's stock data (dumped by
 * test_gen19.py from the asset C streams = ROM BG).
 *   test_gen19 pose  <times...>      part poses + fixed-point matrices
 *   test_gen19 run   <dir>           DL patch + fail-closed cases + snapshot */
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
static void writef(const char *dir, const char *n, const void *b, long len)
{
    char p[512]; FILE *f;
    snprintf(p, sizeof p, "%s/%s", dir, n);
    f = fopen(p, "wb"); fwrite(b, 1, len, f); fclose(f);
}
/* stand-in for texLoadFromGdl: big-endian bytes -> host command words (the
 * real one also converts the texture commands; the tail check accepts any
 * non-branching opcode there) */
static G19Cmd *convert(const u8 *b, s32 n)
{
    G19Cmd *g = malloc(n / 8 * sizeof *g); s32 i;
    for (i = 0; i < n / 8; i++) { g[i].w0 = g19Get(b + i * 8); g[i].w1 = g19Get(b + i * 8 + 4); }
    return g;
}

static int pose(int argc, char **argv)
{
    int i, k;
    for (i = 2; i < argc; i++)
    {
        f64 t = atof(argv[i]);
        for (k = 0; k < G19_NPART; k++)
        {
            f64 m[4][4]; u32 w[16]; int j;
            g19PartMtxF(k, t, m); g19MtxF2L(m, w);
            printf("%.17g %d %.17g %.17g %d", t, k, g19AngleDeg(k, t), kG19Part[k].kind == G19K_TRANSLATE ? g19Offset(&kG19Part[k], t) : 0.0,
                   kG19Part[k].kind == G19K_BLINK ? g19LampOn(k, t) : -1);
            for (j = 0; j < 16; j++) printf(" %u", w[j]);
            for (j = 0; j < 16; j++) printf(" %.17g", m[j / 4][j % 4]);
            printf("\n");
        }
    }
    return 0;
}

static G19Snap S;
static int run(const char *dir)
{
    long dll, vtl; const char *why;
    u8 *dl0 = readf(dir, "stock_dl.bin", &dll), *vtx = readf(dir, "stock_vtx_host.bin", &vtl);
    s32 alloc = 160000, out, n, st, len, k, i;
    u8 *buf = calloc(1, alloc), *bad;
    G19Cmd *g;

    CHECK(vtl == G19_STOCK_NVTX * 16 && dll == 4176, "stock inputs: %ld vertex bytes, %ld list bytes", vtl, dll);
    /* ---- fail-closed: every check leaves the buffer byte-identical */
#define TRY(label, mod, vb, as) do { memset(buf, 0xcd, alloc); memcpy(buf, dl0, dll); mod; bad = malloc(alloc); memcpy(bad, buf, alloc); \
        out = g19PatchDl(buf, as, (s32) dll, vb, 0, &why); CHECK(out < 0 && !memcmp(bad, buf, alloc), "fail closed: %s -> stock (%s)", label, why ? why : "-"); free(bad); } while (0)
    TRY("live vertex count not 2210", (void)0, (G19_STOCK_NVTX + 1) * 16, alloc);
    TRY("one byte of the stock list changed", buf[100] ^= 1, G19_STOCK_NVTX * 16, alloc);
    TRY("G_ENDDL removed", buf[4160] = 0x00, G19_STOCK_NVTX * 16, alloc);
    TRY("room buffer too small (first load)", (void)0, G19_STOCK_NVTX * 16, (s32)(2 * (dll + 8 + G19_TAIL_BYTES) + G19_GROW_RESERVE - 1));
    {   /* reload: the cached size of a patched first load is enough, one byte less is refused */
        s32 need = (s32)(dll + 8 + G19_TAIL_BYTES + 0x20);
        memset(buf, 0xcd, alloc); memcpy(buf, dl0, dll);
        out = g19PatchDl(buf, need - 1, (s32) dll, G19_STOCK_NVTX * 16, 1, &why);
        CHECK(out < 0 && !memcmp(buf, dl0, dll), "fail closed: reload with a buffer below the patched size -> stock (%s)", why ? why : "-");
        memset(buf, 0xcd, alloc); memcpy(buf, dl0, dll);
        out = g19PatchDl(buf, need, (s32) dll, G19_STOCK_NVTX * 16, 1, &why);
        CHECK(out == (s32)(dll + 8 + G19_TAIL_BYTES), "reload with the cached patched size: patched (%d bytes)", out);
    }
    /* ---- the real patch */
    memset(buf, 0xcd, alloc); memcpy(buf, dl0, dll);
    out = g19PatchDl(buf, alloc, (s32) dll, G19_STOCK_NVTX * 16, 0, &why);
    CHECK(out == dll + 8 + G19_TAIL_BYTES, "patch: list %ld -> %d bytes", dll, out);
    CHECK(!memcmp(buf, dl0, 4160) && g19Get(buf + 4160) == 0x06000000u && g19Get(buf + 4164) == 0x0e000000u + G19_SNAP_TOFF && g19Get(buf + 4168) == 0xb8000000u,
          "patch: stock list byte-identical up to the end, then G_DL(seg14+%d), G_ENDDL", G19_SNAP_TOFF);
    CHECK(!memcmp(buf + 4176 + G19_TAIL_BYTES, dl0 + 4168, 8), "patch: stock padding after the end kept behind the tail");
    {   /* a BG walker stops at the first G_ENDDL and sees exactly the stock triangles */
        s32 a = -1; for (i = 0; i < out; i += 8) if (buf[i] == 0xb8) { a = i; break; }
        CHECK(a == 4168 && g19Fnv(buf, 4160) == g19Fnv(dl0, 4160), "walkers: first G_ENDDL at %d, triangles before it = stock", a);
    }
    writef(dir, "patched_dl.bin", buf, out);
    g = convert(buf, out); n = out / 8;
    CHECK(g19TailFind(g, n, &st, &len, &why) && len * 8 == G19_TAIL_BYTES, "tail found after conversion: start %d, %d commands", st, len);
    /* corrupted tails are refused */
    {
        G19Cmd *c = malloc(n * sizeof *c);
        struct { const char *l; s32 at, which; u32 v; } cs[] = {
            { "G_DL inside the tail", 600, 0, 0x06000000u },
            { "vertex load outside the generator block", -1, 1, 0x0e000000u },
            { "matrix address wrong", -2, 1, 0x0e000000u },
            { "G_DL before the end not ours", -3, 1, 0x0e000010u },
        };
        for (k = 0; k < 4; k++)
        {
            memcpy(c, g, n * sizeof *c);
            if (cs[k].at >= 0) { c[st + cs[k].at].w0 = cs[k].v; c[st + cs[k].at].w1 = 0; }
            else if (cs[k].at == -1) { for (i = st; i < n; i++) if ((c[i].w0 >> 24) == 0x04) { c[i].w1 = cs[k].v; break; } }
            else if (cs[k].at == -2) { for (i = st; i < n; i++) if ((c[i].w0 >> 24) == 0x01) { c[i].w1 += 64; break; } }
            else c[st - 2].w1 = cs[k].v;
            CHECK(!g19TailFind(c, n, &st, &len, &why), "tail refused: %s (%s)", cs[k].l, why);
            g19TailFind(g, n, &st, &len, &why);
        }
        free(c);
    }
    /* ---- snapshot ring */
    for (k = 0; k < G19_SNAP_N; k++) S.slot[k] = malloc(G19_SNAP_BYTES);
    g19InitSlots(&S);
    S.tailStart = st; S.tailLen = len; S.show = 1;
    g19Invalidate(&S, vtx);
    S.written = 0; g19Refresh(&S, 0, vtx, g, 1.2345);
    {
        u32 full = S.written; s32 coll = 1, other = 1;
        for (i = 0; i < G19_NOLD; i++) { s16 v[3]; memcpy(v, S.slot[0] + kG19Old[i][0] * 16, 6); coll &= v[0] == kG19Old[0][1] && v[1] == kG19Old[0][2] && v[2] == kG19Old[0][3]; }
        for (i = 0; i < G19_STOCK_NVTX; i++)
        {
            s32 j, old = 0; for (j = 0; j < G19_NOLD; j++) if (kG19Old[j][0] == i) old = 1;
            if (!old) other &= !memcmp(S.slot[0] + i * 16, vtx + i * 16, 16);
        }
        CHECK(coll && other, "full build: %d stock-block vertices collapsed, the other %d room vertices = live", G19_NOLD, G19_STOCK_NVTX - G19_NOLD);
        CHECK(!memcmp(S.slot[0] + G19_SNAP_TOFF, g + st, len * 8), "full build: converted tail copied (%d bytes)", len * 8);
        printf("INFO bytes written: full build of a slot %u (room vertices %d + matrices %d + tail %d + lamps)\n", full, G19_SNAP_VOFF, G19_NPART * 64, len * 8);
        writef(dir, "slot_t1.2345.bin", S.slot[0], G19_SNAP_BYTES);
    }
    /* steady state: 600 refreshes over the 4 slots at 60 Hz */
    {
        u32 w0, mx = 0; s32 f; f64 t = 1.2345;
        for (k = 1; k < G19_SNAP_N; k++) g19Refresh(&S, k, vtx, g, t);
        S.written = 0; S.lampWrites = 0;
        for (f = 0; f < 600; f++)
        {
            t += 1.0 / 60.0; w0 = S.written;
            g19Refresh(&S, f % G19_SNAP_N, vtx, g, t);
            if (S.written - w0 > mx) mx = S.written - w0;
        }
        CHECK(S.fullBuilds == G19_SNAP_N, "steady state: no full build after the first one per slot (%u)", S.fullBuilds);
        printf("INFO bytes written per frame (600 frames, 4-slot ring): mean %.1f, max %u (moving matrices %d x 64 = %d, lamp colours %u toggles)\n",
               S.written / 600.0, mx, 13, 13 * 64, S.lampWrites);
        CHECK(S.written / 600.0 < 1024.0, "steady state: < 1 KB written per frame (%.1f)", S.written / 600.0);
        g19Refresh(&S, 0, vtx, g, 1.2345); writef(dir, "slot0_again_t1.2345.bin", S.slot[0], G19_SNAP_BYTES);
    }
    /* room vertices edited (a shot-out light darkens colours): found by the rolling compare, copied, collapse kept */
    {
        u8 *v2 = malloc(vtl); s32 f, seen = 0; f64 t = 5.0;
        memcpy(v2, vtx, vtl);
        for (i = 0; i < 40; i++) v2[(100 + i) * 16 + 12] /= 2;     /* vertices 100..139 (not stock-block ones) */
        v2[kG19Old[5][0] * 16 + 13] /= 2;                          /* and a stock-block vertex's colour */
        for (f = 0; f < G19_CHUNKS * G19_SNAP_N + 8; f++) { t += 1.0 / 60; g19Refresh(&S, f % G19_SNAP_N, v2, g, t); }
        for (k = 0; k < G19_SNAP_N; k++) seen += !memcmp(S.slot[k] + 100 * 16, v2 + 100 * 16, 40 * 16);
        CHECK(seen == G19_SNAP_N && !S.collapseBad, "edited room vertices reach all %d slots within %d refreshes (rolling compare), collapse kept", G19_SNAP_N, G19_CHUNKS * G19_SNAP_N);
        { s16 c[3]; memcpy(c, S.slot[0] + kG19Old[5][0] * 16, 6); CHECK(c[0] == kG19Old[0][1] && c[1] == kG19Old[0][2] && c[2] == kG19Old[0][3], "edited stock-block vertex stays collapsed"); }
        /* a stock-block vertex MOVES: fail closed to the stock look */
        v2[kG19Old[7][0] * 16 + 0] ^= 1;
        for (f = 0; f < G19_CHUNKS * G19_SNAP_N + 8; f++) { t += 1.0 / 60; g19Refresh(&S, f % G19_SNAP_N, v2, g, t); }
        {
            s32 stock = 1;
            for (k = 0; k < G19_SNAP_N; k++) stock &= !memcmp(S.slot[k], v2, G19_SNAP_VOFF) && g19Get((u8 *)"\xb8\0\0\0") == 0xb8000000u && *(u32 *)(S.slot[k] + G19_SNAP_TOFF) == 0xb8000000u && !S.shown[k];
            CHECK(S.collapseBad && stock, "stock-block vertex moved -> every slot: stock vertices + tail G_ENDDL (fail closed)");
        }
        free(v2);
    }
    /* HQ off: stock look in every slot, back on: generator again */
    {
        s32 stock = 1, back = 1; f64 t = 9.0; s32 f;
        S.collapseBad = 0; S.show = 0; S.genNow++;
        for (f = 0; f < G19_SNAP_N; f++) g19Refresh(&S, f, vtx, NULL, t);
        for (k = 0; k < G19_SNAP_N; k++) stock &= !memcmp(S.slot[k], vtx, G19_SNAP_VOFF) && *(u32 *)(S.slot[k] + G19_SNAP_TOFF) == 0xb8000000u;
        CHECK(stock, "HQ off: every slot holds the stock vertices and an immediate G_ENDDL tail");
        S.show = 1; S.genNow++;
        for (f = 0; f < G19_SNAP_N; f++) g19Refresh(&S, f, vtx, g, t);
        for (k = 0; k < G19_SNAP_N; k++) back &= S.shown[k] && !memcmp(S.slot[k] + G19_SNAP_TOFF, g + st, len * 8);
        CHECK(back, "HQ on again: generator back in every slot (no reload needed)");
    }
    /* old vertices not where expected at load: stock look from the first build */
    {
        u8 *v3 = malloc(vtl); memcpy(v3, vtx, vtl); v3[kG19Old[0][0] * 16 + 2] ^= 4;
        S.collapseBad = 0; g19Invalidate(&S, v3); g19Refresh(&S, 0, v3, g, 1.0);
        CHECK(S.collapseBad && !S.shown[0] && !memcmp(S.slot[0], v3, G19_SNAP_VOFF) && *(u32 *)(S.slot[0] + G19_SNAP_TOFF) == 0xb8000000u,
              "stock-block vertices not as expected at load -> stock look (fail closed)");
        free(v3);
    }
    printf("%d PASS, %d FAIL\n", passes, fails);
    return fails ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc >= 2 && !strcmp(argv[1], "pose")) return pose(argc, argv);
    if (argc >= 3 && !strcmp(argv[1], "run")) return run(argv[2]);
    fprintf(stderr, "usage: test_gen19 pose t... | run dir\n");
    return 2;
}
