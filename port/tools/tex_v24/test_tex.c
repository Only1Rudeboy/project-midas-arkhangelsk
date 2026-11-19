/* tex_v24 part A: the real port_textures.c (included) with BMPs in a temp
 * Data/Textures tree. Usage: t <root> <hd_texture_keep_mb>
 * stdout is deterministic (O0 = O2, and the pixel hashes equal for every
 * budget); stderr has the timings and the module's own log. */
#include <stdarg.h>
#include <stdio.h>
#include <time.h>

static char g_root[512];
static int g_keep = 128;
static int g_rangeN;
static const void *g_rangeS[64];
static size_t g_rangeL[64];
static int g_clears;

const char *portRootPath(const char *name)
{
    static char buf[4][700];
    static int i;
    i = (i + 1) & 3;
    snprintf(buf[i], sizeof(buf[i]), "%s/%s", g_root, name);
    return buf[i];
}
void portConLogf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fputs("log: ", stderr);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

#include "../../src/port_textures.c"

int portSwitch(const char *key)
{
    if (strcmp(key, "hd_textures") == 0) return 1;
    if (strcmp(key, "hd_texture_keep_mb") == 0) return g_keep;
    return -1;
}
int lvlGetCurrentStageToLoad(void) { return 1; }
s32 portHqMode(void) { return 1; }
s32 portTrainTexIsVTex(s32 num) { (void) num; return 0; }
struct sImageTableEntry *crosshairimage = NULL;
s32 portCrosshairColor(void) { return -1; }
void gfx_texture_cache_delete_range_c(const void *start, size_t len)
{
    if (g_rangeN < 64) { g_rangeS[g_rangeN] = start; g_rangeL[g_rangeN] = len; }
    g_rangeN++;
}
void gfx_texture_cache_clear_c(void) { g_clears++; }

#define NT 16
static struct tex hTex[NT];
static u8 hPool[NT][8192] __attribute__((aligned(16)));
static int sNt;
static char sModelPoolDummy;
struct texpool *portModelTexPool(void) { return (struct texpool *) &sModelPoolDummy; }
struct tex *texFindInPool(s32 num, struct texpool *pool)
{
    int i;
    if (pool != NULL) return NULL;   /* the model pool holds none of them here */
    for (i = 0; i < sNt; i++) if (hTex[i].texturenum == num) return &hTex[i];
    return NULL;
}

static int fails;
#define CHECK(c, ...) do { if (c) { printf("PASS "); printf(__VA_ARGS__); printf("\n"); } else { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static u32 fnv(const u8 *p, size_t n)
{
    u32 h = 2166136261u;
    size_t i;
    for (i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}
static double nowms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}
static struct tex *addtex(int num, int w, int h)
{
    struct tex *t = &hTex[sNt];
    int i;
    memset(t, 0, sizeof(*t));
    t->texturenum = num;
    t->width = w;
    t->height = h;
    t->gbiformat = G_IM_FMT_RGBA;
    t->depth = G_IM_SIZ_16b;
    t->data = hPool[sNt];
    for (i = 0; i < w * h * 2; i++) t->data[i] = (u8) (i * 7 + num);
    sNt++;
    return t;
}
static size_t keptBytes(void)
{
    size_t total = 0;
    int i, c;
    for (i = 0; i < sRomCount; i++)
        for (c = 0; c < PORT_TEXCTX_COUNT; c++)
            if (sRom[i].hd[c] != NULL && sRom[i].hdup[c]) total += (size_t) sRom[i].hdw[c] * sRom[i].hdh[c] * 4;
    return total;
}
/* the v23 padding loop, verbatim, as the reference */
static void oldPad(u8 *buf, int w, int h, int k, int pw, int ph)
{
    int x, y;
    for (y = 0; y < (s32) (h * k); y++)
    {
        u8 *row = buf + (size_t) y * w * k * 4;

        if (y >= ph) memcpy(row, buf + (size_t) (ph - 1) * w * k * 4, (size_t) pw * 4);
        for (x = pw; x < (s32) (w * k); x++) memcpy(row + (size_t) x * 4, row + (size_t) (pw - 1) * 4, 4);
    }
}
static int sBudgetBad, sPadBad, sCalls;
static const char *sTag = "upload";   /* "px": the passes every budget must draw identically */
static double sUpMs;
/* one renderer upload: hash it, check the padding against the v23 loop and the budget */
static u32 upload(struct tex *t, unsigned w, unsigned h, const char *what)
{
    const u8 *out = NULL;
    unsigned ow = 0, oh = 0;
    double t0 = nowms();
    int ok = portTexRomHd(t->texturenum, t->data, w, h, &out, &ow, &oh);
    u32 hs;
    sUpMs += nowms() - t0;
    sCalls++;
    if (!ok) { printf("%s t%05d %ux%u %s: not HD\n", sTag, t->texturenum, w, h, what); return 0; }
    hs = fnv(out, (size_t) ow * oh * 4);
    {
        const int k = (int) (ow / w), pw = t->width * k, ph = t->height * k;
        u8 *ref = (u8 *) malloc((size_t) ow * oh * 4);
        int y;
        memset(ref, 0xAB, (size_t) ow * oh * 4);
        for (y = 0; y < ph; y++) memcpy(ref + (size_t) y * ow * 4, out + (size_t) y * ow * 4, (size_t) pw * 4);
        oldPad(ref, (int) w, (int) h, k, pw, ph);
        if (memcmp(ref, out, (size_t) ow * oh * 4) != 0) sPadBad++;
        free(ref);
    }
    if (keptBytes() > (size_t) g_keep * 1024 * 1024) sBudgetBad++;
    printf("%s t%05d %ux%u %s -> %ux%u hash %08X\n", sTag, t->texturenum, w, h, what, ow, oh, (unsigned) hs);
    return hs;
}

int main(int argc, char **argv)
{
    int i;
    struct tex *A, *B, *C, *R, *X;
    u32 reads0;
    if (argc < 3) return 2;
    snprintf(g_root, sizeof(g_root), "%s", argv[1]);
    g_keep = atoi(argv[2]);
    g_PortTexCache = 0;   /* no Data/Cache writes */
    printf("hd_texture_keep_mb=%d\n", g_keep);

    portTexStageBegin();
    for (i = 0; i < 12; i++) addtex(100 + i, 32, 32);   /* t00100..t00111: Base 512x512 (1 MB each) */
    R = addtex(120, 32, 32);                             /* Base 500x500: the resample path */
    C = addtex(130, 32, 32);                             /* Options only: no HD in the Base context */
    X = addtex(140, 64, 64);                             /* Base 960x960: k=15, a 128 line -> 1920x1920 */
    A = &hTex[0];
    B = &hTex[5];                                        /* t00105: Base and Options */
    for (i = 0; i < sNt; i++)
        CHECK(portTexReplaceRom(&hTex[i], hTex[i].data, hTex[i].width * hTex[i].height * 2) == 1, "t%05d registered", hTex[i].texturenum);

    sTag = "px";
    /* pass 1: first upload of each (the picture from the load is still there) */
    reads0 = sStatReloads;
    for (i = 0; i < sNt; i++) if (&hTex[i] != C) upload(&hTex[i], hTex[i].width, hTex[i].height, "first");
    printf("pass 1 reads at upload: %u\n", (unsigned) (sStatReloads - reads0));
    /* pass 2/3: the same textures under other cache keys (wider line, taller
     * tile): each is a new GL texture of the same picture */
    reads0 = sStatReloads;
    sUpMs = 0;
    for (i = 0; i < sNt; i++) if (&hTex[i] != C) upload(&hTex[i], hTex[i].width * 2, hTex[i].height, "line x2");
    for (i = 0; i < sNt; i++) if (&hTex[i] != C) upload(&hTex[i], hTex[i].width, hTex[i].height + 8, "rows +8");
    upload(R, 48, 40, "resample, padded");
    upload(X, 128, 128, "1920x1920");
    {
        const unsigned rr = sStatReloads - reads0;
        sTag = "upload";
        printf("pass 2/3 re-uploads %d, reads at upload: %u\n", 2 * (sNt - 1) + 2, rr);
        fprintf(stderr, "timing: keep %d MB: %d re-uploads %.1f ms, %u BMP reads\n", g_keep, 2 * (sNt - 1) + 2, sUpMs, rr);
        if (g_keep == 0) CHECK(rr == (unsigned) (2 * (sNt - 1) + 2), "keep 0 = v23: every re-upload reads its BMP again (%u)", rr);
        if (g_keep >= 128) CHECK(rr == 0, "keep %d MB: no re-upload reads a BMP (v23: %d)", g_keep, 2 * (sNt - 1) + 2);
    }
    CHECK(sPadBad == 0, "padding identical to the v23 loop (%d uploads, columns, rows, resample, 1920x1920)", sCalls);
    CHECK(sBudgetBad == 0, "kept pictures never above %d MB after an upload", g_keep);

    /* pad speed: the 1920x1920 upload, new code vs the v23 loop on the same buffer */
    {
        const u8 *out = NULL;
        unsigned ow, oh;
        double t0, tn, to;
        u8 *ref;
        int k;
        portTexRomHd(X->texturenum, X->data, 128, 128, &out, &ow, &oh);
        t0 = nowms();
        for (k = 0; k < 5; k++) portTexRomHd(X->texturenum, X->data, 128, 128, &out, &ow, &oh);
        tn = (nowms() - t0) / 5;
        ref = (u8 *) malloc((size_t) ow * oh * 4);
        memcpy(ref, out, (size_t) ow * oh * 4);
        t0 = nowms();
        for (k = 0; k < 5; k++) oldPad(ref, 128, 128, 15, 960, 960);
        to = (nowms() - t0) / 5;
        fprintf(stderr, "timing: 1920x1920 HD upload (t00140 960x960 on a 128 line): whole call %.2f ms; v23 padding loop alone %.2f ms\n", tn, to);
        free(ref);
    }

    /* LRU order (small budgets): 100,101,102,103 uploaded in order */
    if (g_keep == 3)
    {
        u32 r0;
        portTexStageBegin();
        for (i = 0; i < sNt; i++) portTexReplaceRom(&hTex[i], hTex[i].data, hTex[i].width * hTex[i].height * 2);
        for (i = 0; i < 4; i++) upload(&hTex[i], 32, 32, "lru");
        CHECK(sRom[0].hd[0] == NULL && sRom[1].hd[0] != NULL && sRom[2].hd[0] != NULL && sRom[3].hd[0] != NULL,
              "3 MB: the least recently uploaded picture (t00100) went first, 101-103 kept");
        CHECK(sRom[4].hd[0] != NULL, "pictures not uploaded yet this stage are never let go (t00104 kept)");
        r0 = sStatReloads;
        upload(&hTex[1], 64, 32, "lru again");
        CHECK(sStatReloads == r0, "re-upload of a kept picture: no read");
        upload(&hTex[0], 64, 32, "lru again");
        CHECK(sStatReloads == r0 + 1, "re-upload of a let-go picture: one read (as v23)");
    }

    /* context swap: only textures that look different in Options are rewritten and dropped */
    {
        u32 hA0, hB0, hA1, hB1, hC1;
        u8 a0[2048];
        memcpy(a0, A->data, 2048);
        hA0 = upload(A, 32, 32, "base ctx");
        hB0 = upload(B, 32, 32, "base ctx");
        g_rangeN = 0;
        portTexContextSet(1);
        {
            int okb = 0, okc = 0, r;
            for (r = 0; r < g_rangeN && r < 64; r++)
            {
                if (g_rangeS[r] == B->data && g_rangeL[r] == 2048) okb++;
                if (g_rangeS[r] == C->data && g_rangeL[r] == 2048) okc++;
            }
            CHECK(g_rangeN == 2 && okb == 1 && okc == 1 && g_clears == 0,
                  "to Options: 2 ranges dropped (t00105 Base+Options, t00130 Options only), no whole-cache clear (v23: %d rewritten + clear)", sNt);
        }
        CHECK(memcmp(A->data, a0, 2048) == 0, "t00100 (Base only) not rewritten");
        CHECK(memcmp(B->data, texRomBytesFor(&sRom[5], PORT_TEXCTX_OPTIONS), 2048) == 0 && memcmp(C->data, sRom[13].enc[PORT_TEXCTX_OPTIONS], 2048) == 0,
              "t00105/t00130 now hold their Options bytes");
        hA1 = upload(A, 32, 32, "options ctx");
        hB1 = upload(B, 32, 32, "options ctx");
        hC1 = upload(C, 32, 32, "options ctx");
        CHECK(hA1 == hA0, "t00100 HD picture identical in both contexts (its cached GL texture stays valid)");
        CHECK(hB1 != hB0 && hC1 != 0, "t00105 shows its Options picture, t00130 its Options picture");
        g_rangeN = 0;
        portTexContextSet(0);
        CHECK(g_rangeN == 2 && g_clears == 0 && memcmp(C->data, sRom[13].orig, 2048) == 0 && memcmp(B->data, sRom[5].enc[PORT_TEXCTX_BASE], 2048) == 0,
              "back to Base: the same 2 ranges, t00130 back to the ROM bytes, t00105 to Base");
        CHECK(upload(B, 32, 32, "base again") == hB0, "t00105 Base picture again");
    }
    {
        int any = 0, c;
        portTexStageBegin();
        for (i = 0; i < sRomCount; i++) for (c = 0; c < PORT_TEXCTX_COUNT; c++) any |= sRom[i].hd[c] != NULL;
        CHECK(!any, "stage start frees every picture (v12 eviction unchanged)");
    }
    printf("%s\n", fails ? "SOME tex_v24 checks FAILED" : "ALL tex_v24 checks PASS");
    return fails != 0;
}
