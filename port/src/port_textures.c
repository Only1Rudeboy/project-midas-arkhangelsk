/**
 * External textures: BMP files under Data/Textures/ that replace or add game
 * textures (see docs/port/external-assets.md).
 *
 * ---- Named images ----
 *   Data/Textures/Base/<name>.bmp  ->  an sImageTableEntry that texSelect /
 *                                       display_image_at_position draw exactly
 *                                       like a ROM image (e.g. the Options and
 *                                       Exit game icons)
 *
 * No renderer change is needed. texSelect (othermodemicrocode.c) accepts an
 * entry whose `index` is either a texture number (< NUM_TEXTURES) or the RAM
 * address of the pixels. For an address it reads a u16 texture number 8 bytes
 * before the pixels, and when no pool holds that number it uses the entry's own
 * format/depth and draws from the address. So a texture made here is a 16-byte
 * 0xFF header (a number no pool holds, since texturenum is 12 bits), then the
 * pixels. This relies on the port being a 32-bit process, so a host pointer
 * fits the entry's u32 `index`.
 *
 * Format: RGBA16 in host byte order (the renderer reads RAM textures as native
 * u16), 1-bit alpha with 128 and over opaque. File: Windows BMP, 24-bit or
 * 32-bit BGRA, uncompressed or BI_BITFIELDS with the standard masks, either row
 * order. Read with plain stdio so it works in every build with no extra
 * dependency. Size: at most 64x64, because texSelect's single gDPLoadBlock has
 * a 12-bit texel count. Names: six characters by convention; up to fifteen
 * letters, digits, - and _ are accepted, and anything with a path separator or
 * dot is refused. A missing file is not an error (the ROM image is drawn), and
 * each name is looked up once per run, hit or miss, so the file system isn't
 * polled every frame.
 *
 * ---- ROM textures by number ----
 *   Data/Textures/Base/t02618.bmp  ->  replaces ROM texture 2618 wherever drawn
 *
 * The name is 't' plus the decimal texture number that GE_TEXDUMP prints. The
 * hook is texLoad (image.c): after a texture is inflated into its pool,
 * portTexReplaceRom rewrites those same bytes from the BMP, keeping the same
 * size, format, mip levels and palette, so nothing downstream notices. Larger
 * art is resampled down, colours are snapped to the format (CI textures keep
 * the ROM palette, each pixel taking the nearest entry), and mip levels are
 * regenerated. The pool layout is re-derived from the tex record and checked
 * against the inflater's byte count; on a mismatch the texture is left alone
 * and logged.
 *
 * ---- Contexts ----
 *   Data/Textures/Base/      always
 *   Data/Textures/Options/   only while the Options folder or one of its
 *                            sheets is the current menu
 *
 * The wallet model's textures are shared by every folder, so the pool bytes are
 * swapped at each menu transition. Every ROM texture with a file in either
 * directory is registered at load with a copy of its ROM bytes and its encoded
 * bytes per context; portTexContextSet rewrites the live pool from the right
 * copy and clears the renderer's address-keyed texture cache. Options/ falls
 * back to Base/ per texture, and Base/ falls back to the ROM.
 */
#include <stdio.h>
#include "port_dev.h" /* v12: PORT_DEV_ENV */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h> /* non-table override scan (mingw has it too) */
#ifdef _WIN32
#include <direct.h> /* _mkdir */
#endif
#include <ultra64.h>
#include <bondtypes.h>
#include <PR/gbi.h>
#include "game/image.h"   /* struct tex, TEXFORMAT_*, PORT_TEXTURES_MAX */

extern const char *portRootPath(const char *name); /* main.c: <exe dir>/name */
extern void portConLogf(const char *fmt, ...);       /* port_console.c */
extern struct sImageTableEntry *crosshairimage;      /* image_bank.c - "crosshair colour", end of file */
void portTexCrosshairRefresh(s32 reorig);

/* The crosshair's texture number, captured while crosshairimage->index still
 * holds a number: after the first texSelect the index becomes a pixel address
 * (anything at or above 0x1000), and pool lookups by it would fail. */
static s32 sXhairNum = -1;

static s32 texCrosshairNum(void)
{
    if (crosshairimage != NULL && (u32) crosshairimage->index < 0x1000u)
    {
        sXhairNum = (s32) crosshairimage->index;
    }
    return sXhairNum;
}

#define PORT_TEX_DIR        "Data/Textures/Base"
#define PORT_TEX_DIR_OPTIONS "Data/Textures/Options"
/* Train v3: Data/Textures/Train/tNNNNN.bmp replaces ROM texture NNNNN only
 * while the Train stage is loaded (other stages share many of these numbers),
 * ahead of Data/Textures/Base. Off: GE_TRAINV3TEX=0 or midas.ini
 * train_textures=0. Cached under Data/Cache/Textures/Train. */
#define PORT_TEX_DIR_TRAIN  "Data/Textures/Train"
static s32 sTrainDir;   /* 1 = the stage being loaded is Train (v4f: always, the switch is live) */
/* v4f: "Train Textures" = Original: every texture whose picture came from
 * Data/Textures/Train shows its ROM bytes (and no HD upload) - switched live by
 * portTexTrainLive, no reload */
static s32 sTrainOrig;
/* the contexts, in fallback order: an Options texture stands in for a Base
 * one, a Base one for the ROM's */
enum { PORT_TEXCTX_BASE, PORT_TEXCTX_OPTIONS, PORT_TEXCTX_COUNT };
static const char *const sCtxDir[PORT_TEXCTX_COUNT] = { PORT_TEX_DIR, PORT_TEX_DIR_OPTIONS };
static s32 sCtx = PORT_TEXCTX_BASE;   /* the menu we are in, as portTexContextSet last said */
/* the directory t<num>.bmp comes from for context ctx: Train v3 first while
 * the Train stage is loaded, else the context's own */
static s32 texIsTrain(s32 ctx, s32 num)
{
    char rel[64];
    struct stat st;

    if (!sTrainDir || ctx != PORT_TEXCTX_BASE) return 0;
    snprintf(rel, sizeof(rel), "%s/t%05d.bmp", PORT_TEX_DIR_TRAIN, num);
    return stat(portRootPath(rel), &st) == 0;
}
static const char *texDirFor(s32 ctx, s32 num)
{
    return texIsTrain(ctx, num) ? PORT_TEX_DIR_TRAIN : sCtxDir[ctx];
}
#define PORT_TEX_MAX        32      /* distinct names per run */
#define PORT_TEX_NAME_MAX   15
#define PORT_TEX_MAX_SIDE   64      /* one load block: 4096 texels */
#define PORT_TEX_HEADER     16      /* bytes before the pixels; texSelect reads a u16 at -8 */

struct portExtTex {
    char name[PORT_TEX_NAME_MAX + 1];
    s32 state;              /* 0 untried, 1 loaded, -1 missing or refused */
    u8 *blob;               /* header + pixels, allocated once, never freed */
    sImageTableEntry entry;
};

static struct portExtTex sTex[PORT_TEX_MAX];
static s32 sTexCount;

/* create <exe dir>/rel when missing, so a fresh install shows where the
 * files go - romdata.c does the same for Data itself */
static void texEnsureDir(const char *rel)
{
    const char *path = portRootPath(rel);
    struct stat st;
    int rc;

    if (stat(path, &st) == 0)
    {
        return;
    }
#ifdef _WIN32
    rc = _mkdir(path);
#else
    rc = mkdir(path, 0755);
#endif
    if (rc == 0)
    {
        portConLogf("ge: textures: created %s\n", path);
    }
}

static u32 bmpU32(const u8 *p) { return (u32) p[0] | ((u32) p[1] << 8) | ((u32) p[2] << 16) | ((u32) p[3] << 24); }
static u16 bmpU16(const u8 *p) { return (u16) (p[0] | (p[1] << 8)); }

/**
 * Decode a BMP into top-down RGBA8. 0 = not a BMP this reader takes; the
 * reason is logged so a player can fix the file rather than guess.
 */
static s32 texDecodeBmp(const char *path, const u8 *f, s32 len, s32 maxside, s32 *outw, s32 *outh, u8 **outrgba)
{
    u32 pixofs, dibsize, bpp, comp, rowbytes;
    s32 w, h, topdown, y, x, anyalpha;
    u8 *rgba;

    if (len < 54 || f[0] != 'B' || f[1] != 'M')
    {
        portConLogf("ge: textures: %s is not a BMP\n", path);
        return 0;
    }
    pixofs  = bmpU32(f + 10);
    dibsize = bmpU32(f + 14);
    w       = (s32) bmpU32(f + 18);
    h       = (s32) bmpU32(f + 22);
    bpp     = bmpU16(f + 28);
    comp    = bmpU32(f + 30);
    topdown = (h < 0);
    if (topdown) h = -h;
    if (dibsize < 40 || w <= 0 || h <= 0 || (bpp != 24 && bpp != 32) || (comp != 0 && comp != 3))
    {
        portConLogf("ge: textures: %s: need an uncompressed 24- or 32-bit BMP (got %u bpp, compression %u)\n",
                    path, (unsigned) bpp, (unsigned) comp);
        return 0;
    }
    if (comp == 3)
    {   /* BI_BITFIELDS is only decoded as plain BGR(A) bytes, so take it
         * only with exactly those masks (in the V2+ header, or the 12 bytes
         * after a 40-byte one; the alpha mask only from a V3+ header) */
        u32 mr = 0, mg = 0, mb = 0, ma = 0;

        if (bpp == 32 && len >= 66)
        {   /* only read what the file holds */
            mr = bmpU32(f + 54);
            mg = bmpU32(f + 58);
            mb = bmpU32(f + 62);
            ma = (dibsize >= 56 && len >= 70) ? bmpU32(f + 66) : 0;
        }
        if (bpp != 32 || len < 66 || mr != 0x00FF0000u || mg != 0x0000FF00u || mb != 0x000000FFu
            || (ma != 0 && ma != 0xFF000000u))
        {
            portConLogf("ge: textures: %s: BI_BITFIELDS with non-standard masks - resave as plain 32-bit BGRA\n",
                        path);
            return 0;
        }
    }
    {   /* maxside 0 = the reader's own 1024 limit; a caller may ask for
         * more (the non-table path below takes up to PORT_TEX_NT_MAX_SIDE) */
        const s32 lim = maxside > 0 ? maxside : 1024;

        if (w > lim || h > lim)
        {
            portConLogf("ge: textures: %s is %dx%d - at most %dx%d\n", path, w, h, lim, lim);
            return 0;
        }
    }
    rowbytes = ((u32) w * (bpp / 8) + 3u) & ~3u;
    if (pixofs > (u32) len || rowbytes * (u32) h > (u32) len - pixofs)   /* no u32 wrap */
    {
        portConLogf("ge: textures: %s is truncated\n", path);
        return 0;
    }
    rgba = (u8 *) malloc((size_t) w * (size_t) h * 4);
    if (rgba == NULL)
    {
        return 0;
    }
    anyalpha = 0;
    for (y = 0; y < h; y++)
    {
        const u8 *row = f + pixofs + rowbytes * (u32) (topdown ? y : (h - 1 - y));
        u8 *out = rgba + (size_t) y * (size_t) w * 4;

        for (x = 0; x < w; x++)
        {
            const u8 *px = row + x * (bpp / 8);
            out[x * 4 + 0] = px[2];   /* BGR(A) on disk */
            out[x * 4 + 1] = px[1];
            out[x * 4 + 2] = px[0];
            out[x * 4 + 3] = (bpp == 32) ? px[3] : 0xFF;
            if (bpp == 32 && px[3] != 0)
            {
                anyalpha = 1;
            }
        }
    }
    if (bpp == 32 && !anyalpha)
    {   /* a 32-bit file whose fourth byte is all zero has no alpha channel
         * in it (BI_RGB writers leave it 0) - treat it as opaque rather than
         * drawing nothing */
        for (x = 0; x < w * h; x++)
        {
            rgba[x * 4 + 3] = 0xFF;
        }
    }
    *outw = w;
    *outh = h;
    *outrgba = rgba;
    return 1;
}

static s32 texNameOk(const char *name)
{
    s32 i;

    if (name == NULL || name[0] == '\0')
    {
        return 0;
    }
    for (i = 0; name[i] != '\0'; i++)
    {
        const char c = name[i];
        const s32 ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';

        if (!ok || i >= PORT_TEX_NAME_MAX)
        {
            return 0;
        }
    }
    return 1;
}

/**
 * Data/Textures/Base/<name>.bmp -> top-down RGBA8, malloc'd. 0 = no file
 * (silent) or a file the reader refused (logged). `maxside` caps the size;
 * 0 = no cap beyond the reader's own sanity limit.
 */
static s32 texReadBmpFile(const char *dir, const char *name, s32 maxside, s32 *w, s32 *h, u8 **rgba)
{
    char rel[128];
    const char *path;
    FILE *f;
    long len;
    u8 *file;

    snprintf(rel, sizeof(rel), "%s/%s.bmp", dir, name);
    path = portRootPath(rel);
    f = fopen(path, "rb");
    if (f == NULL)
    {
        return 0;   /* silently: the ROM image stands */
    }
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    /* room for the decoder's limit, a 32-bit maxside x maxside (1024 x 1024
     * = exactly 4 MB of pixels by default), plus any header (V5, masks, an
     * ICC profile) */
    {
        const long side = maxside > 1024 ? (long) maxside : 1024L;
        const long maxlen = side * side * 4L + 65536L;

        if (len <= 0 || len > maxlen)
        {
            fclose(f);
            portConLogf("ge: textures: %s: bad size %ld (max %ld)\n", path, len, maxlen);
            return 0;
        }
    }
    file = (u8 *) malloc((size_t) len);
    if (file == NULL || fread(file, 1, (size_t) len, f) != (size_t) len)
    {
        fclose(f);
        free(file);
        return 0;
    }
    fclose(f);
    if (!texDecodeBmp(path, file, (s32) len, maxside, w, h, rgba))
    {
        free(file);
        return 0;
    }
    free(file);
    return 1;
}

/** Load one, into slot t. 1 = t->entry is drawable. */
static s32 texLoadSlot(struct portExtTex *t)
{
    char rel[128];
    u8 *rgba = NULL;
    s32 w = 0, h = 0, i, stride;
    u16 *px;
    extern void *portAllocHigh(u32 size); /* pcsched.c */

    if (!texReadBmpFile(PORT_TEX_DIR, t->name, PORT_TEX_MAX_SIDE, &w, &h, &rgba))
    {
        return 0;
    }
    snprintf(rel, sizeof(rel), PORT_TEX_DIR "/%s.bmp", t->name);

    /* Rows are padded to 4 texels to match how texSelect loads 16-bit images.
     * Allocated from the high arena, not the CRT heap, because fast3d's
     * seg_addr reads addresses below 0x10000000 as segment references. */
    stride = (w + 3) & ~3;
    t->blob = (u8 *) portAllocHigh(PORT_TEX_HEADER + (u32) stride * (u32) h * 2);
    if (t->blob == NULL)
    {
        free(rgba);
        return 0;
    }
    memset(t->blob, 0xFF, PORT_TEX_HEADER);   /* aa[-4] = 0xFFFF: no pool texture has this number */
    px = (u16 *) (t->blob + PORT_TEX_HEADER);
    memset(px, 0, (size_t) stride * (size_t) h * 2);   /* the padding texels: transparent */
    for (i = 0; i < w * h; i++)
    {   /* RGBA16 rrrrrgggggbbbbba, stored as the host's own u16 (see above) */
        const u8 r = rgba[i * 4 + 0] >> 3, g = rgba[i * 4 + 1] >> 3, b = rgba[i * 4 + 2] >> 3;
        const u8 a = (rgba[i * 4 + 3] >= 128) ? 1 : 0;

        /* bottom-up, like texRomPicture - the Files bar draws it with
         * flipY, so row 0 is the BOTTOM of the picture as drawn */
        px[(h - 1 - i / w) * stride + (i % w)] = (u16) ((r << 11) | (g << 6) | (b << 1) | a);
    }
    free(rgba);

    memset(&t->entry, 0, sizeof(t->entry));
    t->entry.index  = (u32) (uintptr_t) px;
    t->entry.width  = (u8) w;
    t->entry.height = (u8) h;
    t->entry.level  = 0;
    t->entry.format = G_IM_FMT_RGBA;
    t->entry.depth  = G_IM_SIZ_16b;
    t->entry.flagsS = G_TX_NOMIRROR | G_TX_CLAMP;
    t->entry.flagsT = G_TX_NOMIRROR | G_TX_CLAMP;
    portConLogf("ge: textures: %s %dx%d loaded\n", rel, w, h);
    return 1;
}

/**
 * The external texture called `name`, or NULL if there is none (or the name
 * is refused). Looked up once per name per run.
 */
struct sImageTableEntry *portTexExternal(const char *name)
{
    struct portExtTex *t;
    s32 i;

    if (sizeof(void *) > 4)
    {   /* the entry's index is a u32; a 64-bit host pointer does not fit and
         * the ROM image is the honest answer */
        static s32 said;

        if (!said)
        {
            said = 1;
            portConLogf("ge: textures: external textures need the 32-bit build\n");
        }
        return NULL;
    }
    if (!texNameOk(name))
    {
        return NULL;
    }
    if (sTexCount == 0)
    {
        texEnsureDir("Data/Textures");
        texEnsureDir(PORT_TEX_DIR);
        texEnsureDir(PORT_TEX_DIR_OPTIONS);
    }
    for (i = 0; i < sTexCount; i++)
    {
        if (strcmp(sTex[i].name, name) == 0)
        {
            return (sTex[i].state > 0) ? &sTex[i].entry : NULL;
        }
    }
    if (sTexCount >= PORT_TEX_MAX)
    {
        return NULL;
    }
    t = &sTex[sTexCount++];
    memset(t, 0, sizeof(*t));
    strncpy(t->name, name, PORT_TEX_NAME_MAX);
    t->state = texLoadSlot(t) ? 1 : -1;
    return (t->state > 0) ? &t->entry : NULL;
}

/* ---- ROM textures by number ------------------------------------------- */

/* The registry of every ROM texture with a file in some context: `orig` holds the
 * ROM's pool bytes and `enc[c]` the encoded bytes for context c (NULL if none),
 * all `bytes` long, refreshed each time the texture loads. */
#define PORT_TEX_ROM_MAX 128   /* the first allocation; it grows */
struct portRomTex {
    s32 num;
    s32 bytes;
    u8 *orig;
    u8 *enc[PORT_TEXCTX_COUNT];
    /* GE HD: the replacement picture itself (pool row order, RGBA8, already
     * converted to what the texture's format samples as), uploaded by the
     * renderer at its own size instead of the re-quantised pool bytes - see
     * portTexRomHd. NULL = encoded bytes only. */
    u8 *hd[PORT_TEXCTX_COUNT];
    s32 hdw[PORT_TEXCTX_COUNT], hdh[PORT_TEXCTX_COUNT];
    s32 w, h, fmt, depth;
    const u8 *pool;   /* where texLoad last put level 0 */
    /* v12: hd[c] is freed at every stage start (portTexStageBegin) and read
     * back on demand by portTexRomHd: hdok[c] = "a picture exists and is kept
     * at full precision", hdgen[c] = the stage generation it was last used in */
    u8 hdok[PORT_TEXCTX_COUNT];
    u32 hdgen[PORT_TEXCTX_COUNT];
    /* v24: hdup[c] = uploaded at least once this stage (from then on only the
     * keep budget holds the picture), hduse[c] = upload clock of the last use */
    u8 hdup[PORT_TEXCTX_COUNT];
    u32 hduse[PORT_TEXCTX_COUNT];
    u8 optused;   /* v24: an Options HD picture was handed to the renderer once (sticky) */
    u8 train;   /* v4f: the Base picture is from Data/Textures/Train */
};
static struct portRomTex *sRom;
static s32 sRomCount, sRomCap;

/* one bit per texture number: "looked in every directory, there is none" -
 * so a stage load with 2000 textures costs one fopen per number per
 * directory per RUN, not per load */
static u8 sRomMiss[PORT_TEXTURES_MAX / 8];

/* v12: the registry is read by the render thread (portTexRomHd, from the GL
 * upload) while the game thread loads textures (portTexReplaceRom may realloc
 * sRom and frees pictures), so both sides take this lock. */
static volatile s32 sRomLock;
static void romLock(void)
{
    while (__atomic_exchange_n(&sRomLock, 1, __ATOMIC_ACQUIRE))
    {
        while (__atomic_load_n(&sRomLock, __ATOMIC_RELAXED)) { }
    }
}
static void romUnlock(void) { __atomic_store_n(&sRomLock, 0, __ATOMIC_RELEASE); }

static u32 sRomGen = 1;   /* stage generation, bumped by portTexStageBegin */

/* load statistics per stage (logged at the next stage start) */
static u32 sStatLoads, sStatFiles, sStatReloads, sStatUploads;
static double sStatMs, sStatPicMs, sStatEncMs;
#ifdef GE_VIDEO
/* only the pieces used here: full SDL.h pulls SDL_cpuinfo.h -> mingw intrin.h,
 * whose memset/strlen clash with the decomp's string.h */
#include <SDL_mutex.h>
#include <SDL_thread.h>
#include <SDL_timer.h>
static double texNowMs(void) { return (double) SDL_GetPerformanceCounter() * 1000.0 / (double) SDL_GetPerformanceFrequency(); }
#else
static double texNowMs(void) { return 0.0; }
#endif

/* ini texture_evict (port_options): 1 = free HD pictures at each stage start */
s32 g_PortTexEvict = 1;

/** Area-average resample of top-down RGBA8 src (sw x sh) into dst (dw x dh). */
static void texResample(const u8 *src, s32 sw, s32 sh, u8 *dst, s32 dw, s32 dh)
{
    s32 x, y, c;

    for (y = 0; y < dh; y++)
    {
        const s32 y0 = y * sh / dh;
        s32 y1 = (y + 1) * sh / dh;

        if (y1 <= y0) y1 = y0 + 1;
        for (x = 0; x < dw; x++)
        {
            const s32 x0 = x * sw / dw;
            s32 x1 = (x + 1) * sw / dw;
            s32 sum[4] = { 0, 0, 0, 0 };
            s32 n = 0, sy, sx;

            if (x1 <= x0) x1 = x0 + 1;
            for (sy = y0; sy < y1 && sy < sh; sy++)
            {
                for (sx = x0; sx < x1 && sx < sw; sx++)
                {
                    const u8 *p = src + ((size_t) sy * sw + sx) * 4;
                    for (c = 0; c < 4; c++) sum[c] += p[c];
                    n++;
                }
            }
            for (c = 0; c < 4; c++)
            {
                dst[((size_t) y * dw + x) * 4 + c] = (u8) (n ? sum[c] / n : 0);
            }
        }
    }
}

/* the pool's row stride in bytes for a level of width w, and the level's
 * size - image.c texChannelsToPixels / texAlignIndices, mirrored */
static s32 texRowStride(s32 gbifmt, s32 depth, s32 w)
{
    if (depth == G_IM_SIZ_32b) return ((w + 3) & ~3) * 4;
    if (depth == G_IM_SIZ_16b) return ((w + 3) & ~3) * 2;
    if (depth == G_IM_SIZ_8b)  return (w + 7) & ~7;
    if (gbifmt == G_IM_FMT_CI) return ((w + 1) / 2 + 7) & ~7;   /* texAlignIndices: indices, then 8-align */
    return ((w + 15) & ~15) / 2;                                 /* I4 / IA4 */
}

static u8 texLuma(const u8 *p)
{
    return (u8) ((p[0] * 77 + p[1] * 151 + p[2] * 28) >> 8);
}

/** Nearest palette entry to an RGBA8 pixel, for a CI texture. */
static s32 texNearestPal(const u16 *pal, s32 ncol, s32 isia, const u8 *p)
{
    s32 best = 0, bestd = 0x7FFFFFFF, i;

    for (i = 0; i < ncol; i++)
    {
        s32 d;

        if (isia)
        {
            const s32 di = (pal[i] >> 8) - texLuma(p);
            const s32 da = (pal[i] & 0xFF) - p[3];
            d = di * di + da * da;
        }
        else
        {
            const s32 dr = (((pal[i] >> 11) & 31) << 3) - p[0];
            const s32 dg = (((pal[i] >> 6) & 31) << 3) - p[1];
            const s32 db = (((pal[i] >> 1) & 31) << 3) - p[2];
            const s32 da = ((pal[i] & 1) ? 255 : 0) - (p[3] >= 128 ? 255 : 0);
            d = dr * dr + dg * dg + db * db + da * da * 4;
        }
        if (d < bestd)
        {
            bestd = d;
            best = i;
        }
    }
    return best;
}

/** Write one level's pixels in the pool's own format. */
static void texWriteLevel(u8 *dst, s32 gbifmt, s32 depth, s32 w, s32 h, const u8 *rgba,
                          const u16 *pal, s32 ncol, s32 isia)
{
    const s32 stride = texRowStride(gbifmt, depth, w);
    s32 x, y;

    for (y = 0; y < h; y++)
    {
        u8 *row = dst + (size_t) y * stride;

        for (x = 0; x < w; x++)
        {
            const u8 *p = rgba + ((size_t) y * w + x) * 4;

            if (gbifmt == G_IM_FMT_CI)
            {
                const s32 idx = texNearestPal(pal, ncol, isia, p);

                if (depth == G_IM_SIZ_8b)      row[x] = (u8) idx;
                else if ((x & 1) == 0)         row[x >> 1] = (u8) (idx << 4);
                else                           row[x >> 1] |= (u8) idx;
            }
            else if (gbifmt == G_IM_FMT_RGBA && depth == G_IM_SIZ_32b)
            {
                ((u32 *) row)[x] = ((u32) p[0] << 24) | ((u32) p[1] << 16) | ((u32) p[2] << 8) | p[3];
            }
            else if (gbifmt == G_IM_FMT_RGBA)
            {
                ((u16 *) row)[x] = (u16) ((p[0] >> 3) << 11 | (p[1] >> 3) << 6 | (p[2] >> 3) << 1 | (p[3] >= 128));
            }
            else if (gbifmt == G_IM_FMT_IA && depth == G_IM_SIZ_16b)
            {
                ((u16 *) row)[x] = (u16) (texLuma(p) << 8 | p[3]);
            }
            else if (gbifmt == G_IM_FMT_IA && depth == G_IM_SIZ_8b)
            {
                row[x] = (u8) ((texLuma(p) & 0xF0) | (p[3] >> 4));
            }
            else if (gbifmt == G_IM_FMT_IA)
            {   /* IA4: iii a */
                const u8 v = (u8) (((texLuma(p) >> 5) << 1) | (p[3] >= 128));
                if ((x & 1) == 0) row[x >> 1] = (u8) (v << 4); else row[x >> 1] |= v;
            }
            else if (depth == G_IM_SIZ_8b)
            {
                row[x] = texLuma(p);
            }
            else
            {   /* I4 */
                const u8 v = texLuma(p) >> 4;
                if ((x & 1) == 0) row[x >> 1] = (u8) (v << 4); else row[x >> 1] |= v;
            }
        }
    }
}

/* Groups: one picture the ROM stores as several textures. The folder's Bond photo
 * is four 65x65 I4 tiles (2602 top-left, 2603 top-right, 2604 bottom-left, 2605
 * bottom-right) sharing a one-texel border, so one bondph.bmp is split across
 * them; a per-number t02602.bmp still overrides a single tile. */
struct portTexGroup {
    const char *name;
    s32 cols, rows, tile, overlap;
    s32 nums[4];
};
static const struct portTexGroup sGroups[] = {
    { "bondph", 2, 2, 65, 1, { 2602, 2603, 2604, 2605 } },
    /* v6: the folder's gold royal crest, four 65x65 IA tiles, same layout */
    { "crest", 2, 2, 65, 1, { 2598, 2599, 2600, 2601 } },
};
#define PORT_TEX_GROUPS ((s32) (sizeof(sGroups) / sizeof(sGroups[0])))
static u8 sGroupMiss[PORT_TEXCTX_COUNT][PORT_TEX_GROUPS];

/** The tile of a group picture in `dir` that texture `num` is; 0 = not in a group or no file. */
static s32 texGroupTile(s32 ctx, s32 num, s32 *w, s32 *h, u8 **rgba)
{
    s32 g, k;

    for (g = 0; g < PORT_TEX_GROUPS; g++)
    {
        const struct portTexGroup *gr = &sGroups[g];

        for (k = 0; k < gr->cols * gr->rows; k++)
        {
            u8 *whole = NULL;
            s32 ww = 0, wh = 0, col, row, x0, y0, x1, y1, tw, th, y;
            u8 *tile;

            if (gr->nums[k] != num || sGroupMiss[ctx][g])
            {
                continue;
            }
            if (!texReadBmpFile(sCtxDir[ctx], gr->name, 2048, &ww, &wh, &whole))
            {
                sGroupMiss[ctx][g] = 1;
                return 0;
            }
            /* the grid is cols*tile - (cols-1)*overlap texels across; map
             * the tile's texel span onto the picture. GE HD: the picture is
             * first resampled to exactly k texels per grid texel, so every
             * tile is tile*k across and neighbours share exactly overlap*k
             * columns - no rounding seam where the tiles meet. */
            col = k % gr->cols;
            row = k / gr->cols;
            {
                const s32 gw = gr->cols * gr->tile - (gr->cols - 1) * gr->overlap;
                const s32 gh = gr->rows * gr->tile - (gr->rows - 1) * gr->overlap;
                s32 kk = (ww + gw / 2) / gw;

                if (kk < 1) kk = 1;
                if (kk > 16) kk = 16;
                if (ww != gw * kk || wh != gh * kk)
                {
                    u8 *rs = (u8 *) malloc((size_t) gw * kk * gh * kk * 4);

                    if (rs != NULL)
                    {
                        texResample(whole, ww, wh, rs, gw * kk, gh * kk);
                        free(whole);
                        whole = rs;
                        ww = gw * kk;
                        wh = gh * kk;
                    }
                }
                x0 = col * (gr->tile - gr->overlap) * ww / gw;
                x1 = (col * (gr->tile - gr->overlap) + gr->tile) * ww / gw;
                y0 = row * (gr->tile - gr->overlap) * wh / gh;
                y1 = (row * (gr->tile - gr->overlap) + gr->tile) * wh / gh;
            }
            if (x1 > ww) x1 = ww;
            if (y1 > wh) y1 = wh;
            tw = x1 - x0;
            th = y1 - y0;
            if (tw <= 0 || th <= 0)
            {
                free(whole);
                return 0;
            }
            tile = (u8 *) malloc((size_t) tw * th * 4);
            if (tile == NULL)
            {
                free(whole);
                return 0;
            }
            for (y = 0; y < th; y++)
            {
                memcpy(tile + (size_t) y * tw * 4, whole + ((size_t) (y0 + y) * ww + x0) * 4, (size_t) tw * 4);
            }
            free(whole);
            *w = tw;
            *h = th;
            *rgba = tile;
            return 1;
        }
    }
    return 0;
}

/**
 * The picture for texture `num` in context `ctx` (t<num>.bmp, else its group's
 * picture) as top-down RGBA8 already flipped for the pool, whose row 0 is the
 * bottom of the picture as drawn. 0 = no file.
 */
static s32 texKeepColour(s32 num);
#define texKeepColourNum texKeepColour

/* s1b1 v4 (Rudi: the dossier paperclip renders broken): the HD pack's t01014.bmp (v4ah) is a rusty clip with
 * its inner wire cut out (alpha 0) to fake "behind the photo"; drawn ~30 x 100 px the rust patches read as
 * broken orange segments and the cut-off wire leaves a dangling hook. When that file exists, texture 1014
 * takes a compiled-in clean steel clip instead (s1b1/clip/make_clip.py: the same outline, intact, the outer
 * left leg goes under the photo at its top edge, soft shadow). Not cached (the cache keys on the BMP).
 * GE_S1B1CLIP=0 = the file as before. */
static const u8 s_s1b1Clip[] = {
#include "s1b1_clip.inc"
};
#define S1B1_CLIP_W 256
#define S1B1_CLIP_H 512
static s32 texS1B1Clip(s32 ctx, s32 num)
{
    static s32 on = -1;
    char rel[128];
    struct stat st;

    if (num != 1014 || sizeof s_s1b1Clip != (size_t) S1B1_CLIP_W * S1B1_CLIP_H * 4) return 0;
    if (on < 0)
    {
        const char *e = getenv("GE_S1B1CLIP");
        on = !(e != NULL && e[0] == '0');
    }
    if (!on) return 0;
    snprintf(rel, sizeof(rel), "%s/t%05d.bmp", texDirFor(ctx, num), num);
    return stat(portRootPath(rel), &st) == 0;
}

static s32 texRomPicture(s32 ctx, s32 num, s32 *bw, s32 *bh, u8 **rgba)
{
    char name[16];
    u8 *tmp;
    s32 y;

    snprintf(name, sizeof(name), "t%05d", num);
    if (texS1B1Clip(ctx, num) && (*rgba = (u8 *) malloc(sizeof s_s1b1Clip)) != NULL)
    {
        memcpy(*rgba, s_s1b1Clip, sizeof s_s1b1Clip);
        *bw = S1B1_CLIP_W; *bh = S1B1_CLIP_H;
    }
    else if (!texReadBmpFile(texDirFor(ctx, num), name, 2048, bw, bh, rgba)
        && !texGroupTile(ctx, num, bw, bh, rgba))
    {
        return 0;
    }
    tmp = (u8 *) malloc((size_t) *bw * 4);
    if (tmp != NULL)
    {
        for (y = 0; y < *bh / 2; y++)
        {
            u8 *a = *rgba + (size_t) y * *bw * 4;
            u8 *b = *rgba + (size_t) (*bh - 1 - y) * *bw * 4;
            memcpy(tmp, a, (size_t) *bw * 4);
            memcpy(a, b, (size_t) *bw * 4);
            memcpy(b, tmp, (size_t) *bw * 4);
        }
        free(tmp);
    }
    return 1;
}

/* ---- v12: derived cache + background picture loading ------------------ *
 *
 * Data/Cache/Textures/<Base|Options>/tNNNNN.mtc holds what a load derives from
 * t<NNNNN>.bmp: the encoded pool bytes (texRomEncode's area resample is the
 * slow part of a stage load) plus the picture's size and whether it is kept
 * at full precision. A file is only used when the BMP's size and mtime and a
 * hash of the ROM texture record match, so editing or replacing a BMP simply
 * regenerates it; the BMPs themselves are only ever read. With a cache hit the
 * picture is not read at load time at all: a worker thread reads it in the
 * background (GE_VIDEO builds), and the renderer reads it itself if it gets
 * there first. Group tiles (a texture cut out of a larger picture) keep the
 * old path. ini texture_cache=0 turns all of this off. */
#define MTC_MAGIC   0x3143544Du   /* "MTC1" */
#define MTC_VERSION 1u
struct mtcHead {
    u32 magic, version, bmpsize, mtimelo, mtimehi, key, bytes, bw, bh, hdkeep;
};
s32 g_PortTexCache = 1;      /* ini texture_cache */
s32 g_PortTexHdAfterUpload = 1; /* ini hd_texture_memory: 1 = free the picture once uploaded */
static u32 sStatCacheHits, sStatCacheWrites;

static u32 texFnv(u32 h, const void *p, size_t n)
{
    const u8 *b = (const u8 *) p;
    size_t i;
    for (i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}

/* everything texRomEncode reads besides the picture */
static u32 texEncKey(const struct tex *tex, const u8 *rom, s32 bytes)
{
    extern s32 portTexLodLookup(s32 texturenum, s32 lod, s32 wantheight); /* image.c */
    s32 v[12], i;
    u32 h = 2166136261u;

    v[0] = tex->texturenum; v[1] = tex->gbiformat; v[2] = tex->depth; v[3] = tex->lutmodeindex;
    v[4] = tex->unk0a; v[5] = tex->maxlod; v[6] = tex->width; v[7] = tex->height;
    v[8] = tex->hasExplicitLods; v[9] = bytes; v[10] = texKeepColourNum(tex->texturenum); v[11] = MTC_VERSION;
    h = texFnv(h, v, sizeof(v));
    if (tex->hasExplicitLods)
    {
        for (i = 1; i < (s32) tex->maxlod && i < 8; i++)
        {
            s32 l[2];
            l[0] = portTexLodLookup(tex->texturenum, i, 0);
            l[1] = portTexLodLookup(tex->texturenum, i, 1);
            h = texFnv(h, l, sizeof(l));
        }
    }
    return texFnv(h, rom, (size_t) bytes);
}

static void texCachePath(char *out, size_t n, s32 ctx, s32 num)
{
    snprintf(out, n, "Data/Cache/Textures/%s/t%05d.mtc",
             ctx == PORT_TEXCTX_OPTIONS ? "Options" : texIsTrain(ctx, num) ? "Train" : "Base", num);
}

static s32 texS1B1Clip(s32 ctx, s32 num);
/* the BMP's identity; 0 = no such file */
static s32 texBmpStat(s32 ctx, s32 num, u32 *size, u32 *lo, u32 *hi)
{
    char rel[128];
    struct stat st;
    u64 mt;

    snprintf(rel, sizeof(rel), "%s/t%05d.bmp", texDirFor(ctx, num), num);
    if (stat(portRootPath(rel), &st) != 0)
    {
        return 0;
    }
    if (texS1B1Clip(ctx, num)) return 0;   /* s1b1 v4: the compiled-in clip, not cached */
    mt = (u64) st.st_mtime;
    *size = (u32) st.st_size;
    *lo = (u32) mt;
    *hi = (u32) (mt >> 32);
    return 1;
}

/* 1 = `enc` (bytes long) filled from a valid cache file */
static s32 texCacheRead(s32 ctx, s32 num, u32 key, s32 bytes, const struct mtcHead *want, u8 *enc, struct mtcHead *got)
{
    char rel[128];
    FILE *f;
    s32 ok;

    texCachePath(rel, sizeof(rel), ctx, num);
    f = fopen(portRootPath(rel), "rb");
    if (f == NULL)
    {
        return 0;
    }
    ok = fread(got, sizeof(*got), 1, f) == 1 && got->magic == MTC_MAGIC && got->version == MTC_VERSION
         && got->bmpsize == want->bmpsize && got->mtimelo == want->mtimelo && got->mtimehi == want->mtimehi
         && got->key == key && got->bytes == (u32) bytes && fread(enc, 1, (size_t) bytes, f) == (size_t) bytes;
    fclose(f);
    return ok;
}

static void texMkdir(const char *rel)
{
#ifdef _WIN32
    _mkdir(portRootPath(rel));
#else
    mkdir(portRootPath(rel), 0755);
#endif
}

static void texCacheWrite(s32 ctx, s32 num, const struct mtcHead *h, const u8 *enc)
{
    char rel[128], tmp[140];
    FILE *f;
    s32 ok;

    texMkdir("Data/Cache");
    texMkdir("Data/Cache/Textures");
    texMkdir(ctx == PORT_TEXCTX_OPTIONS ? "Data/Cache/Textures/Options"
             : texIsTrain(ctx, num) ? "Data/Cache/Textures/Train" : "Data/Cache/Textures/Base");
    texCachePath(rel, sizeof(rel), ctx, num);
    snprintf(tmp, sizeof(tmp), "%s.tmp", rel);
    f = fopen(portRootPath(tmp), "wb");
    if (f == NULL)
    {
        return;   /* read-only install: no cache, nothing else changes */
    }
    ok = fwrite(h, sizeof(*h), 1, f) == 1 && fwrite(enc, 1, h->bytes, f) == h->bytes;
    ok = (fclose(f) == 0) && ok;
    if (ok)
    {
        char dst[1200];
        snprintf(dst, sizeof(dst), "%s", portRootPath(rel));
        remove(dst);   /* Windows rename does not replace */
        ok = rename(portRootPath(tmp), dst) == 0;
    }
    if (!ok)
    {
        remove(portRootPath(tmp));
        return;
    }
    sStatCacheWrites++;
}

static void texPrefetchQueue(s32 num, s32 ctx);

/**
 * Encode a picture into `blob`, which holds a copy of the texture's ROM pool
 * bytes (`bytes` long) and keeps its palette. 0 = the pool layout this file
 * derives does not match what the inflater wrote, blob untouched.
 */
static s32 texRomEncode(const struct tex *tex, u8 *blob, s32 bytes, const u8 *rgba, s32 bw, s32 bh)
{
    extern s32 portTexLodLookup(s32 texturenum, s32 lod, s32 wantheight); /* image.c */
    const s32 num = tex->texturenum;
    const s32 gbifmt = tex->gbiformat;
    const s32 depth = tex->depth;
    const s32 isci = (gbifmt == G_IM_FMT_CI);
    const s32 isia = (tex->lutmodeindex == (G_TT_IA16 >> G_MDSFT_TEXTLUT));
    const s32 ncol = isci ? (s32) tex->unk0a + 1 : 0;
    /* Levels: an explicit-lod texture has its own level sizes (recorded by the
     * inflater), while any other texture with maxlod > 0 gets a chain where
     * each level is (w+1)/2 x (h+1)/2 of the last. */
    const s32 nlevels = (tex->maxlod > 0) ? (s32) tex->maxlod : 1;
    s32 lw[8], lh[8], lofs[8];
    s32 total = 0, i;
    u16 pal[256];

    lw[0] = tex->width;
    lh[0] = tex->height;
    for (i = 1; i < nlevels; i++)
    {
        if (tex->hasExplicitLods)
        {
            lw[i] = portTexLodLookup(num, i, 0);
            lh[i] = portTexLodLookup(num, i, 1);
        }
        else
        {
            lw[i] = (lw[i - 1] + 1) >> 1;
            lh[i] = (lh[i - 1] + 1) >> 1;
        }
        if (lw[i] <= 0 || lh[i] <= 0)
        {
            portConLogf("ge: textures: t%05d: level %d size unknown, not replaced\n", num, i);
            return 0;
        }
    }
    for (i = 0; i < nlevels; i++)
    {
        lofs[i] = total;
        total += texRowStride(gbifmt, depth, lw[i]) * lh[i];
    }
    if (((total + ncol * 2 + 7) & ~7) != bytes)
    {
        portConLogf("ge: textures: t%05d: pool layout %d bytes but inflater wrote %d (fmt %d depth %d %dx%d lods %d ncol %d) - not replaced\n",
                    num, (total + ncol * 2 + 7) & ~7, bytes, gbifmt, depth, lw[0], lh[0], nlevels, ncol);
        return 0;
    }
    if (isci)
    {
        memcpy(pal, blob + total, (size_t) ncol * 2);   /* native u16s, image.c writes them so */
    }
    for (i = 0; i < nlevels; i++)
    {
        u8 *lv = (u8 *) malloc((size_t) lw[i] * lh[i] * 4);

        if (lv == NULL)
        {
            return 0;
        }
        texResample(rgba, bw, bh, lv, lw[i], lh[i]);
        memset(blob + lofs[i], 0, (size_t) texRowStride(gbifmt, depth, lw[i]) * lh[i]);
        texWriteLevel(blob + lofs[i], gbifmt, depth, lw[i], lh[i], lv, pal, ncol, isia);
        free(lv);
    }
    portConLogf("ge: textures: t%05d.bmp %dx%d -> ROM texture %d (%dx%d, fmt %d depth %d, %d level%s%s)\n",
                num, bw, bh, num, lw[0], lh[0], gbifmt, depth, nlevels, nlevels == 1 ? "" : "s",
                isci ? ", palette kept" : "");
    return 1;
}

extern int portSwitch(const char *key); /* port_switches.c: the midas.ini value */
/* GE HD: on unless GE_NOHDTEX=1 or midas.ini hd_textures=0 */
static s32 texHdOn(void)
{
    static s32 on = -1;

    if (on < 0)
    {
        const char *e = getenv("GE_NOHDTEX");
        on = (e != NULL && e[0] != '\0') ? !(e[0] == '1') : portSwitch("hd_textures") != 0;
        if (!on) portConLogf("ge: textures: hd_textures=0 / GE_NOHDTEX=1: replacements re-quantised to the ROM format (old path)\n");
    }
    return on;
}

/**
 * GE HD: keep the replacement picture for a full-precision upload? Converts it
 * in place to what the texture's format samples as on the RDP: I = grey with
 * alpha = intensity, IA = grey with the file's alpha, RGBA / CI = the file's
 * colours and alpha. 1 = keep (the caller hands the buffer over).
 */
/* GE HD v7: I / IA textures whose replacement is meant to keep its colours
 * (the dossier folder card, paper sheets, paperclip and crest tiles). The
 * game's combiner still applies its tint on top; GE_TEXCOLOUR=0 = grey. */
static s32 texKeepColour(s32 num)
{
    static s32 on = -1;
    static const s16 list[] = { 1, 4, 1014, 2598, 2599, 2600, 2601, 2626, 2629, 2630 };   /* v9: 1 = X (Exit Game), 4 = tick (Options) */
    u32 i;

    if (on < 0)
    {
        const char *e = PORT_DEV_ENV("GE_TEXCOLOUR");
        on = !(e != NULL && e[0] == '0');
    }
    if (!on) return 0;
    for (i = 0; i < sizeof(list) / sizeof(list[0]); i++)
    {
        if (list[i] == num) return 1;
    }
    return 0;
}

static s32 texHdKeepRaw(s32 num, s32 gbifmt, s32 tw, s32 th, u8 *rgba, s32 bw, s32 bh)
{
    s32 i;
    const s32 colour = texKeepColour(num);

    if (!texHdOn() || bw > 4096 || bh > 4096 || bw < tw || bh < th)
    {
        return 0;
    }
    for (i = 0; i < bw * bh; i++)
    {
        u8 *p = rgba + (size_t) i * 4;
        const u8 l = texLuma(p);

        if (gbifmt == G_IM_FMT_I)
        {
            if (colour) p[3] = l;
            else p[0] = p[1] = p[2] = p[3] = l;
        }
        else if (gbifmt == G_IM_FMT_IA && !colour)
        {
            p[0] = p[1] = p[2] = l;
        }
    }
    return 1;
}

static s32 texHdKeep(const struct tex *tex, u8 *rgba, s32 bw, s32 bh)
{
    return texHdKeepRaw(tex->texturenum, tex->gbiformat, tex->width, tex->height, rgba, bw, bh);
}

static s32 texRomPicture(s32 ctx, s32 num, s32 *bw, s32 *bh, u8 **rgba);

/* v12: read an evicted HD picture back (lock held). 1 = r->hd[c] is set. */
static s32 texHdReload(struct portRomTex *r, s32 c)
{
    u8 *rgba = NULL;
    s32 bw = 0, bh = 0;

    if (!r->hdok[c] || !texRomPicture(c, r->num, &bw, &bh, &rgba))
    {
        r->hdok[c] = 0;
        return 0;
    }
    if (!texHdKeepRaw(r->num, r->fmt, r->w, r->h, rgba, bw, bh))
    {
        free(rgba);
        r->hdok[c] = 0;
        return 0;
    }
    r->hd[c] = rgba;
    r->hdw[c] = bw;
    r->hdh[c] = bh;
    sStatReloads++;
    return 1;
}

/* ---- v12: background picture worker (GE_VIDEO builds) ---- */
#ifdef GE_VIDEO
struct texPrefetchJob { s32 num, ctx; u32 gen; };
#define TEX_PREFETCH_MAX 4096
static struct texPrefetchJob sPfQ[TEX_PREFETCH_MAX];
static u32 sPfHead, sPfTail;          /* under sRomLock */
static SDL_sem *sPfSem;
static SDL_Thread *sPfThread;
static volatile s32 sPfQuit;
static u32 sStatPrefetched;

static int texPrefetchProc(void *unused)
{
    (void) unused;
    for (;;)
    {
        struct texPrefetchJob j;
        struct portRomTex *r = NULL;
        u8 *rgba = NULL;
        s32 bw = 0, bh = 0, i, fmt = 0, w = 0, h = 0, want = 0;

        SDL_SemWait(sPfSem);
        if (sPfQuit) return 0;
        romLock();
        if (sPfHead == sPfTail)
        {
            romUnlock();
            continue;
        }
        j = sPfQ[sPfHead % TEX_PREFETCH_MAX];
        sPfHead++;
        for (i = 0; i < sRomCount; i++)
        {
            if (sRom[i].num == j.num) { r = &sRom[i]; break; }
        }
        if (r != NULL && j.gen == sRomGen && r->hdok[j.ctx] && r->hd[j.ctx] == NULL)
        {
            want = 1; fmt = r->fmt; w = r->w; h = r->h;
        }
        romUnlock();
        if (!want)
        {
            continue;   /* stale (stage changed) or already there */
        }
        if (!texRomPicture(j.ctx, j.num, &bw, &bh, &rgba))
        {
            continue;
        }
        if (!texHdKeepRaw(j.num, fmt, w, h, rgba, bw, bh))
        {
            free(rgba);
            continue;
        }
        romLock();
        r = NULL;
        for (i = 0; i < sRomCount; i++)
        {
            if (sRom[i].num == j.num) { r = &sRom[i]; break; }
        }
        if (r != NULL && j.gen == sRomGen && r->hdok[j.ctx] && r->hd[j.ctx] == NULL && r->fmt == fmt)
        {
            r->hd[j.ctx] = rgba;
            r->hdw[j.ctx] = bw;
            r->hdh[j.ctx] = bh;
            rgba = NULL;
            sStatPrefetched++;
        }
        romUnlock();
        free(rgba);
    }
}

static void texPrefetchStop(void)
{
    if (sPfThread != NULL)
    {
        sPfQuit = 1;
        SDL_SemPost(sPfSem);
        SDL_WaitThread(sPfThread, NULL);
        sPfThread = NULL;
    }
}

/* lock held */
static void texPrefetchQueue(s32 num, s32 ctx)
{
    if (sPfThread == NULL)
    {
        if (sPfSem == NULL) sPfSem = SDL_CreateSemaphore(0);
        if (sPfSem == NULL) return;
        sPfThread = SDL_CreateThread(texPrefetchProc, "ge-texload", NULL);
        if (sPfThread == NULL) return;   /* the renderer reads it at upload */
        atexit(texPrefetchStop);
    }
    if (sPfTail - sPfHead >= TEX_PREFETCH_MAX) return;
    sPfQ[sPfTail % TEX_PREFETCH_MAX].num = num;
    sPfQ[sPfTail % TEX_PREFETCH_MAX].ctx = ctx;
    sPfQ[sPfTail % TEX_PREFETCH_MAX].gen = sRomGen;
    sPfTail++;
    SDL_SemPost(sPfSem);
}
#else
static u32 sStatPrefetched;
static void texPrefetchQueue(s32 num, s32 ctx) { (void) num; (void) ctx; } /* read at upload */
#endif

/* ---- v24: keep uploaded HD pictures within a budget ---- */
static u32 sHdUseClock;          /* lock held */
static u32 sStatKeepFreed;       /* pictures the budget let go this stage */
static double sStatKeepPeakMb;
/* ini hd_texture_keep_mb (port_switches.c), read once: bytes */
static size_t texHdKeepBudget(void)
{
    static s32 mb = -2;

    if (mb == -2)
    {
        mb = portSwitch("hd_texture_keep_mb");
        if (mb < 0) mb = 128;            /* unknown key (old switch table): the default */
        if (mb > 1024) mb = 1024;        /* 32-bit process: never more than 1 GB of pictures */
        portConLogf("ge: textures: uploaded HD pictures kept up to %d MB (hd_texture_keep_mb)\n", (int) mb);
    }
    return (size_t) mb * 1024u * 1024u;
}
/* lock held: free least recently uploaded pictures until the uploaded ones fit `budget` */
static void texHdTrim(size_t budget)
{
    for (;;)
    {
        size_t total = 0;
        s32 i, c, vi = -1, vc = 0;
        u32 oldest = 0;

        for (i = 0; i < sRomCount; i++)
        {
            for (c = 0; c < PORT_TEXCTX_COUNT; c++)
            {
                const struct portRomTex *r = &sRom[i];

                if (r->hd[c] == NULL || !r->hdup[c]) continue;   /* not uploaded yet: this stage needs it */
                total += (size_t) r->hdw[c] * r->hdh[c] * 4;
                if (vi < 0 || r->hduse[c] - oldest > 0x80000000u)
                {
                    vi = i; vc = c; oldest = r->hduse[c];
                }
            }
        }
        if (total <= budget || vi < 0)
        {
            if ((double) total / (1024.0 * 1024.0) > sStatKeepPeakMb) sStatKeepPeakMb = (double) total / (1024.0 * 1024.0);
            return;
        }
        free(sRom[vi].hd[vc]);
        sRom[vi].hd[vc] = NULL;
        sStatKeepFreed++;
    }
}

/**
 * initmttex.c: a stage's texture pool was just set up. Frees every HD picture
 * (the ones this stage loads are read again by texLoad, the persistent model
 * pool's ones on demand at upload), which bounds the memory to one stage's
 * set instead of every stage visited so far.
 */
void portTexStageBegin(void)
{
    s32 i, c, n = 0;
    size_t bytes = 0;

    romLock();
    if (sStatLoads > 0)
    {
        portConLogf("ge: textures: last stage: %u replacement loads, %u pictures read (%.0f ms), encode %.0f ms, total %.0f ms; "
                    "cache %u hits / %u written; %u HD uploads, %u read in the background, %u read at upload; "
                    "kept after upload up to %.1f MB, %u let go\n",
                    (unsigned) sStatLoads, (unsigned) sStatFiles, sStatPicMs, sStatEncMs, sStatMs,
                    (unsigned) sStatCacheHits, (unsigned) sStatCacheWrites,
                    (unsigned) sStatUploads, (unsigned) sStatPrefetched, (unsigned) sStatReloads,
                    sStatKeepPeakMb, (unsigned) sStatKeepFreed);
    }
    sStatLoads = sStatFiles = sStatReloads = sStatUploads = sStatCacheHits = sStatCacheWrites = sStatPrefetched = 0;
    sStatKeepFreed = 0;
    sStatKeepPeakMb = 0.0;
    sStatMs = sStatPicMs = sStatEncMs = 0.0;
    sRomGen++;
    {   /* Train v3: the Train directory applies only to the Train stage (25) */
        extern s32 lvlGetCurrentStageToLoad(void);
        extern s32 portHqMode(void);   /* v14: port_hqmode.c "HQ Mode" */
        const s32 on = portHqMode();
        const s32 want = lvlGetCurrentStageToLoad() == 25 /* LEVELID_TRAIN */;
        sTrainOrig = want && !on;

        if (want != sTrainDir)
        {   /* misses were remembered for the other directory set: look again */
            sTrainDir = want;
            memset(sRomMiss, 0, sizeof(sRomMiss));
            portConLogf("ge: textures: Train v3 directory %s\n", want ? "on (Data/Textures/Train)" : "off");
        }
        else if (lvlGetCurrentStageToLoad() == 25 && !on)
        {
            static s32 said;
            if (!said) { said = 1; portConLogf("ge: textures: hq_mode=0 / GE_TRAINV3TEX=0: Train v3 textures off\n"); }
        }
    }
    if (g_PortTexEvict)
    {
        for (i = 0; i < sRomCount; i++)
        {
            for (c = 0; c < PORT_TEXCTX_COUNT; c++)
            {
                sRom[i].hdup[c] = 0;   /* v24: a new stage - its pictures are needed again */
                if (sRom[i].hd[c] != NULL)
                {
                    bytes += (size_t) sRom[i].hdw[c] * sRom[i].hdh[c] * 4;
                    free(sRom[i].hd[c]);
                    sRom[i].hd[c] = NULL;
                    n++;
                }
            }
        }
    }
    romUnlock();
    if (n > 0)
    {
        portConLogf("ge: textures: stage start: freed %d HD picture%s (%.1f MB)\n", n, n == 1 ? "" : "s",
                    (double) bytes / (1024.0 * 1024.0));
    }
}

/**
 * Renderer hook (gfx_pc.cpp ge_upload): `addr` is level 0 of ROM texture
 * `num` being uploaded as w x h texels (the tile's line, so maybe wider than
 * the texture). If its replacement was kept at full precision, hand back an
 * RGBA8 image of (w*k) x (h*k): the picture scaled to exactly k texels per
 * ROM texel, padding columns/rows clamped from the edge, so the renderer's
 * tile-size UV normalisation lands every texel where the ROM's was.
 */
static int portTexRomHdLocked(int num, const void *addr, unsigned w, unsigned h, const unsigned char **out,
                              unsigned *ow, unsigned *oh, u8 **bufp, size_t *capp);
static int texCrosshairHd(const void *addr, unsigned w, unsigned h, const unsigned char **out,
                          unsigned *ow, unsigned *oh); /* v16, below */

/* Train v4c: a ROM-only alias texture landed at addr - no registry entry may
 * still claim that pool address (its picture would be drawn instead) */
void portTexRomForget(const void *addr)
{
    s32 i;
    romLock();
    for (i = 0; i < sRomCount; i++)
        if (sRom[i].pool == (const u8 *) addr) sRom[i].pool = NULL;
    romUnlock();
}

int portTexRomHd(int num, const void *addr, unsigned w, unsigned h, const unsigned char **out, unsigned *ow, unsigned *oh)
{
    static u8 *buf;      /* render thread only: handed out until the next call */
    static size_t cap;
    s32 ret;

    if (!texHdOn() || sizeof(void *) > 4)
    {
        return 0;
    }
    romLock();
    ret = portTexRomHdLocked(num, addr, w, h, out, ow, oh, &buf, &cap);
    romUnlock();
    if (!ret)
    {   /* v16: no t02236.bmp - the sight is drawn at full resolution instead */
        ret = texCrosshairHd(addr, w, h, out, ow, oh);
    }
    return ret;
}

static int portTexRomHdLocked(int num, const void *addr, unsigned w, unsigned h, const unsigned char **out,
                              unsigned *ow, unsigned *oh, u8 **bufp, size_t *capp)
{
#define buf (*bufp)
#define cap (*capp)
    s32 i, k, pw, ph, x, y;
    struct portRomTex *r = NULL;
    const u8 *pic;
    s32 c;

    for (i = 0; i < sRomCount; i++)
    {
        if ((num < 0 || sRom[i].num == num) && sRom[i].pool == (const u8 *) addr)
        {
            r = &sRom[i];
            break;
        }
    }
    if (r == NULL)
    {
        return 0;
    }
    c = (sCtx == PORT_TEXCTX_OPTIONS && r->hdok[PORT_TEXCTX_OPTIONS]) ? PORT_TEXCTX_OPTIONS : PORT_TEXCTX_BASE;
    if (c == PORT_TEXCTX_BASE && r->train && sTrainOrig)
    {
        return 0;   /* v4f: Train textures "Original": the ROM pixels */
    }
    if (sCtx == PORT_TEXCTX_OPTIONS && !r->hdok[c] && r->enc[PORT_TEXCTX_OPTIONS] != NULL)
    {
        return 0;   /* Options has an encoded-only picture: leave it */
    }
    if (r->hd[c] == NULL && r->hdok[c] && w >= (unsigned) r->w && h >= (unsigned) r->h && w <= 1024 && h <= 1024)
    {
        texHdReload(r, c);   /* evicted at a stage start, still drawn (model pool) */
    }
    r->hdgen[c] = sRomGen;
    if (c == PORT_TEXCTX_OPTIONS) r->optused = 1;
    pic = r->hd[c];
    if (pic == NULL || w < (unsigned) r->w || h < (unsigned) r->h || w > 1024 || h > 1024)
    {
        return 0;
    }
    k = (r->hdw[c] + r->w / 2) / r->w;
    if (k < 1) k = 1;
    while (k > 1 && (w * k > 4096 || h * k > 4096)) k--;
    pw = r->w * k;
    ph = r->h * k;
    if ((size_t) w * k * h * k * 4 > cap)
    {
        free(buf);
        cap = (size_t) w * k * h * k * 4;
        buf = (u8 *) malloc(cap);
        if (buf == NULL)
        {
            cap = 0;
            return 0;
        }
    }
    if (pw == r->hdw[c] && ph == r->hdh[c])
    {
        for (y = 0; y < ph; y++) memcpy(buf + (size_t) y * w * k * 4, pic + (size_t) y * pw * 4, (size_t) pw * 4);
    }
    else
    {   /* resample into the top-left pw x ph, row stride w*k */
        u8 *tmp = (u8 *) malloc((size_t) pw * ph * 4);

        if (tmp == NULL) return 0;
        texResample(pic, r->hdw[c], r->hdh[c], tmp, pw, ph);
        for (y = 0; y < ph; y++) memcpy(buf + (size_t) y * w * k * 4, tmp + (size_t) y * pw * 4, (size_t) pw * 4);
        free(tmp);
    }
    /* padding clamped from the edge: columns past pw repeat the row's last
     * texel, rows past ph repeat the (padded) last row. v24: word stores and
     * whole-row copies instead of one 4-byte memcpy per texel (same bytes;
     * a 975-wide picture on a 128-texel line padded ~2.7 M texels that way) */
    for (y = 0; y < (s32) (h * k); y++)
    {
        u8 *row = buf + (size_t) y * w * k * 4;

        if (y >= ph)
        {
            memcpy(row, buf + (size_t) (ph - 1) * w * k * 4, (size_t) w * k * 4);
            continue;
        }
        if ((s32) (w * k) > pw)
        {
            u32 e, *d = (u32 *) (row + (size_t) pw * 4);
            const s32 n = (s32) (w * k) - pw;

            memcpy(&e, row + (size_t) (pw - 1) * 4, 4);
            for (x = 0; x < n; x++) d[x] = e;
        }
    }
    {
        static s32 said[8], nsaid;
        s32 j, seen = 0;

        for (j = 0; j < nsaid; j++) if (said[j] == r->num) seen = 1;
        if (!seen && nsaid < 8)
        {
            said[nsaid++] = r->num;
            portConLogf("ge: textures: t%05d HD upload %ux%u (x%d, %s)\n", r->num, w * k, h * k, k,
                        r->fmt == G_IM_FMT_I ? "I: alpha = intensity" : r->fmt == G_IM_FMT_IA ? "IA" : "RGBA");
        }
    }
    *out = buf;
    *ow = w * k;
    *oh = h * k;
    sStatUploads++;
    r->hdup[c] = 1;
    r->hduse[c] = ++sHdUseClock;
    if (g_PortTexHdAfterUpload && r->hd[c] != NULL)
    {   /* the GL texture has it now. v24: uploaded pictures stay in RAM up to
         * hd_texture_keep_mb (least recently uploaded go first), so the same
         * texture drawn under another cache key (tile mask, palette), after an
         * LRU eviction or after a menu context swap does not read and decode
         * its BMP again on the render thread; 0 = free it at once (v23) */
        texHdTrim(texHdKeepBudget());
    }
    return 1;
#undef buf
#undef cap
}

/** The bytes texture `r` should show in context `ctx`: that context's, else Base's, else the ROM's. */
static const u8 *texRomBytesFor(const struct portRomTex *r, s32 ctx)
{
    if (ctx == PORT_TEXCTX_OPTIONS && r->enc[PORT_TEXCTX_OPTIONS] != NULL)
    {
        return r->enc[PORT_TEXCTX_OPTIONS];
    }
    if (r->train && sTrainOrig)
    {
        return r->orig;   /* v4f: Train textures "Original" */
    }
    return (r->enc[PORT_TEXCTX_BASE] != NULL) ? r->enc[PORT_TEXCTX_BASE] : r->orig;
}

/**
 * texLoad (image.c): `tex` was just inflated into the pool at `data`, `bytes`
 * long. If Base/ or Options/ has a file for it, register it and write the
 * current context's bytes; returns 1 when the pool was rewritten.
 */
static s32 portTexReplaceRomLocked(struct tex *tex, u8 *data, s32 bytes);

s32 portTexReplaceRom(struct tex *tex, u8 *data, s32 bytes)
{
    const s32 num = tex->texturenum;
    s32 ret;
    double t0;

    if (sizeof(void *) > 4 || num < 0 || num >= PORT_TEXTURES_MAX || data == NULL || bytes <= 0)
    {
        return 0;
    }
    {   /* dev: GE_TEXLOG=1 lists every ROM texture a stage loads, once per number */
        static s32 s_log = -1;
        static u8 s_seen[PORT_TEXTURES_MAX / 8];
        if (s_log < 0) { const char *e = getenv("GE_TEXLOG"); s_log = e != NULL && e[0] == '1'; }
        if (s_log && !(s_seen[num >> 3] & (1u << (num & 7))))
        {
            s_seen[num >> 3] |= (u8) (1u << (num & 7));
            portConLogf("ge: texlog %d %dx%d fmt %d depth %d\n", num, tex->width, tex->height, tex->gbiformat, tex->depth);
        }
    }
    if (sRomMiss[num >> 3] & (1u << (num & 7)))
    {
        return 0;   /* fast path, no lock: only this thread writes the bitset */
    }
    romLock();
    t0 = texNowMs();
    ret = portTexReplaceRomLocked(tex, data, bytes);
    sStatMs += texNowMs() - t0;
    sStatLoads++;
    romUnlock();
    return ret;
}

static s32 portTexReplaceRomLocked(struct tex *tex, u8 *data, s32 bytes)
{
    const s32 num = tex->texturenum;
    struct portRomTex *r = NULL;
    s32 i, c, any = 0, direct = 0;
    u32 key = 0;
    struct mtcHead want;

    memset(&want, 0, sizeof(want));

    if (sizeof(void *) > 4 || num < 0 || num >= PORT_TEXTURES_MAX || data == NULL || bytes <= 0)
    {
        return 0;
    }
    if (sRomMiss[num >> 3] & (1u << (num & 7)))
    {
        return 0;
    }
    for (i = 0; i < sRomCount; i++)
    {
        if (sRom[i].num == num)
        {
            r = &sRom[i];   /* loaded again after a pool reset: refresh it */
            break;
        }
    }
    if (r == NULL)
    {
        if (sRomCount >= sRomCap)
        {   /* grow: entries are never dropped, so a fixed table would fill
             * up after a few stages and later files would silently do nothing */
            const s32 cap = (sRomCap > 0) ? sRomCap * 2 : PORT_TEX_ROM_MAX;
            struct portRomTex *n = (struct portRomTex *) realloc(sRom, (size_t) cap * sizeof(*sRom));

            if (n == NULL)
            {
                static s32 said;

                if (!said)
                {
                    said = 1;
                    portConLogf("ge: textures: registry full (%d), t%05d.bmp not applied\n", sRomCount, num);
                }
                return 0;
            }
            sRom = n;
            sRomCap = cap;
        }
        r = &sRom[sRomCount];
        memset(r, 0, sizeof(*r));
        r->num = num;
    }
    free(r->orig);
    r->orig = NULL;
    for (c = 0; c < PORT_TEXCTX_COUNT; c++)
    {
        u8 *rgba = NULL;
        s32 bw = 0, bh = 0;

        free(r->enc[c]);
        r->enc[c] = NULL;
        free(r->hd[c]);
        r->hd[c] = NULL;
        r->hdok[c] = 0;
        r->hdup[c] = 0;   /* v24: a fresh load is needed again until uploaded */
        if (g_PortTexCache && texBmpStat(c, num, &want.bmpsize, &want.mtimelo, &want.mtimehi))
        {
            struct mtcHead got;

            direct = 1;
            if (key == 0) key = texEncKey(tex, data, bytes);
            r->enc[c] = (u8 *) malloc((size_t) bytes);
            if (r->enc[c] != NULL && texCacheRead(c, num, key, bytes, &want, r->enc[c], &got))
            {
                any = 1;
                sStatCacheHits++;
                if (got.hdkeep && texHdOn())
                {
                    r->hdok[c] = 1;          /* the picture comes later (worker / upload) */
                    r->hdw[c] = (s32) got.bw;
                    r->hdh[c] = (s32) got.bh;
                    r->hdgen[c] = sRomGen;
                    texPrefetchQueue(num, c);
                }
                continue;
            }
            free(r->enc[c]);
            r->enc[c] = NULL;
        }
        else
        {
            direct = 0;
        }
        {
            const double tp = texNowMs();
            const s32 got = texRomPicture(c, num, &bw, &bh, &rgba);
            sStatPicMs += texNowMs() - tp;
            if (!got)
            {
                continue;
            }
        }
        sStatFiles++;
        r->enc[c] = (u8 *) malloc((size_t) bytes);
        if (r->enc[c] != NULL)
        {
            memcpy(r->enc[c], data, (size_t) bytes);   /* the ROM's bytes: the palette comes from here */
            const double te = texNowMs();
            const s32 enc = texRomEncode(tex, r->enc[c], bytes, rgba, bw, bh);
            sStatEncMs += texNowMs() - te;
            if (enc)
            {
                s32 kept;

                any = 1;
                kept = texHdKeep(tex, rgba, bw, bh);
                if (direct && g_PortTexCache)
                {   /* the picture came from t<num>.bmp itself (else a group tile, read every time) */
                    struct mtcHead h = want;
                    h.magic = MTC_MAGIC; h.version = MTC_VERSION; h.key = key; h.bytes = (u32) bytes;
                    h.bw = (u32) bw; h.bh = (u32) bh; h.hdkeep = (u32) kept;
                    texCacheWrite(c, num, &h, r->enc[c]);
                }
                if (kept)
                {
                    r->hd[c] = rgba;   /* ownership moves: not freed below */
                    r->hdw[c] = bw;
                    r->hdh[c] = bh;
                    r->hdok[c] = 1;
                    r->hdgen[c] = sRomGen;
                    rgba = NULL;
                }
            }
            else
            {
                free(r->enc[c]);
                r->enc[c] = NULL;
            }
        }
        free(rgba);
    }
    if (!any)
    {
        sRomMiss[num >> 3] |= (u8) (1u << (num & 7));
        return 0;
    }
    r->orig = (u8 *) malloc((size_t) bytes);
    if (r->orig == NULL)
    {
        return 0;
    }
    memcpy(r->orig, data, (size_t) bytes);
    r->bytes = bytes;
    r->w = tex->width;
    r->h = tex->height;
    r->fmt = tex->gbiformat;
    r->depth = tex->depth;
    r->pool = data;
    {   /* v4p: the Train interior's own textures switch like Data/Textures/Train ones:
         * "Original" = their low-res base bytes (r->orig), no HD picture */
        extern s32 portTrainTexIsVTex(s32 num);
        r->train = (u8) (texIsTrain(PORT_TEXCTX_BASE, num) || (sTrainDir && portTrainTexIsVTex(num)));
    }
    if (r == &sRom[sRomCount])
    {
        sRomCount++;
    }
    memcpy(data, texRomBytesFor(r, sCtx), (size_t) bytes);
    return 1;
}

/**
 * front.c: the menu changed (`options` = the Options folder or a sheet is up).
 * Rewrites every live registered texture that LOOKS different in the two
 * contexts and drops just those from the renderer's address-keyed texture
 * cache. v24: before, every registered texture was rewritten and the whole
 * cache cleared - the next frame re-imported every texture on screen (the
 * menu stutter: "uploads 56 (69 ms)").
 *
 * A texture looks the same in both contexts unless Options has its own
 * encoded bytes (enc[OPTIONS]) or its own HD picture (hdok[OPTIONS]): without
 * either, texRomBytesFor gives the same bytes and portTexRomHd the same Base
 * picture in both, so its pool bytes and its cached GL texture stay valid.
 */
void portTexContextSet(s32 options)
{
    extern struct tex *texFindInPool(s32 texturenum, struct texpool *pool); /* image.c */
    extern struct texpool *portModelTexPool(void);
    extern void gfx_texture_cache_delete_range_c(const void *start, size_t len); /* gfx_pc.cpp (v24) */
    const s32 ctx = options ? PORT_TEXCTX_OPTIONS : PORT_TEXCTX_BASE;
    s32 i, swapped = 0;

    if (ctx == sCtx)
    {
        return;
    }
    sCtx = ctx;
    romLock();
    for (i = 0; i < sRomCount; i++)
    {
        const struct portRomTex *r = &sRom[i];
        /* Every live copy, not just the first found: the wallet draws from the
         * model pool, but MP character select leaves a copy in the global pool */
        struct texpool *pools[2];
        s32 p, here = 0;

        if (r->enc[PORT_TEXCTX_OPTIONS] == NULL && !r->hdok[PORT_TEXCTX_OPTIONS] && !r->optused)
        {
            continue;   /* v24: same bytes, same picture in both contexts */
        }
        pools[0] = NULL;
        pools[1] = portModelTexPool();
        for (p = 0; p < 2; p++)
        {
            struct tex *tex = texFindInPool(r->num, pools[p]);

            if (tex == NULL || tex->data == NULL || r->orig == NULL)
            {
                continue;   /* not loaded right now; the next load writes the right one */
            }
            memcpy(tex->data, texRomBytesFor(r, ctx), (size_t) r->bytes);
            gfx_texture_cache_delete_range_c(tex->data, (size_t) r->bytes);
            swapped++;
            here = 1;
        }
        if (here && crosshairimage != NULL && r->num == texCrosshairNum())
        {   /* the crosshair's own BMP was swapped in untinted: those bytes
             * are the new original, and they want crosshair_color again.
             * ONLY then - any other swap leaves the pool's crosshair tinted,
             * and taking THAT as the original would tint a tint. */
            portTexCrosshairRefresh(1);
        }
    }
    romUnlock();
    if (swapped > 0)
    {
        portConLogf("ge: textures: %s context - %d texture%s swapped\n",
                    options ? "options" : "base", swapped, swapped == 1 ? "" : "s");
    }
}

/**
 * v4f: Options / watch "Train Textures" switched while the Train level runs:
 * rewrite every live Train-directory texture to its HQ or ROM bytes and drop
 * those from the renderer's texture cache (v24: only those, same path as
 * portTexContextSet). 1 = changed.
 */
s32 portTexTrainLive(s32 hq)
{
    extern struct tex *texFindInPool(s32 texturenum, struct texpool *pool); /* image.c */
    extern struct texpool *portModelTexPool(void);
    extern void gfx_texture_cache_delete_range_c(const void *start, size_t len); /* gfx_pc.cpp (v24) */
    const s32 orig = !hq;
    s32 i, swapped = 0;

    if (!sTrainDir || orig == sTrainOrig)
    {
        return 0;
    }
    sTrainOrig = orig;
    romLock();
    for (i = 0; i < sRomCount; i++)
    {
        const struct portRomTex *r = &sRom[i];
        struct texpool *pools[2];
        s32 p;

        if (!r->train || r->orig == NULL)
        {
            continue;
        }
        pools[0] = NULL;
        pools[1] = portModelTexPool();
        for (p = 0; p < 2; p++)
        {
            struct tex *tex = texFindInPool(r->num, pools[p]);

            if (tex == NULL || tex->data == NULL)
            {
                continue;
            }
            memcpy(tex->data, texRomBytesFor(r, sCtx), (size_t) r->bytes);
            gfx_texture_cache_delete_range_c(tex->data, (size_t) r->bytes);   /* v24: only these */
            swapped++;
        }
    }
    romUnlock();
    portConLogf("ge: textures: Train textures %s live - %d texture%s swapped\n",
                hq ? "HQ" : "original", swapped, swapped == 1 ? "" : "s");
    return 1;
}

/* ---- crosshair colour --------------------------------------------------- */

/* Crosshair colour that keeps the sprite's shading.
 *
 * The sight (crosshairimage, 32x32 RGBA32) is red plus a white core: every
 * texel is (p + w, w, w), with p the red part and w the white part. No N64
 * combiner can move p into green or blue, so the texels themselves are
 * recoloured once in the pool as out = colour * p + w per channel (the same
 * split as gunfire.c portDrawTargetPlus), and everything draws the sprite the
 * vanilla way. FF0000 gives back the ROM's own bytes. For byte order see
 * texCrosshairWrite.
 *
 * sXhairOrig is what the pool held before tinting (ROM texels or an external
 * t<num>.bmp), so a second colour never compounds on the first. */
extern struct sImageTableEntry *crosshairimage; /* image_bank.c */
extern s32 portCrosshairColor(void);            /* video.c; weak -1 headless */

static u8 *sXhairOrig;
static s32 sXhairBytes;
static s32 sXhairTinted;   /* the pool's crosshair texels carry a colour right now */

/* Every pool copy the loader tinted is remembered, since texLoad tints the sight
 * in whichever pool loads it (the frontend's included); a colour change
 * rewrites all of them, after checking each entry is still the sight at that
 * address, since pools are reused between stages. */
#define XHAIR_COPIES 4
static struct tex *sXhairTex[XHAIR_COPIES];
static u8 *sXhairData[XHAIR_COPIES];

static s32 texCrosshairCopyLive(s32 k)
{
    return sXhairTex[k] != NULL && crosshairimage != NULL
        && sXhairTex[k]->texturenum == texCrosshairNum()
        && (u8 *) sXhairTex[k]->data == sXhairData[k];
}

static void texCrosshairRemember(struct tex *tex, u8 *data)
{
    s32 k;
    s32 slot = -1;

    for (k = 0; k < XHAIR_COPIES; k++)
    {
        if (sXhairTex[k] == tex || sXhairData[k] == data || !texCrosshairCopyLive(k))
        {   /* the same copy again, or a stale one: take its place */
            slot = k;
            break;
        }
    }
    if (slot < 0)
    {
        slot = 0;   /* four live copies is more than the game makes; recycle */
    }
    sXhairTex[slot] = tex;
    sXhairData[slot] = data;
}

/* When a pool or bank is reset (texInitPool, mempResetBank), drop every remembered
 * copy whose entry or pixels lie in that range: the stale entry can still look
 * valid, and rewriting it would corrupt whatever level texture now lives there.
 * The persistent model pool is never reset, so its copy is kept. */
void portTexCrosshairForget(const void *lo, const void *hi)
{
    const u8 *a = (const u8 *) lo;
    const u8 *b = (const u8 *) hi;
    s32 k;

    for (k = 0; k < XHAIR_COPIES; k++)
    {
        const u8 *t = (const u8 *) sXhairTex[k];
        const u8 *d = sXhairData[k];

        if ((t != NULL && t >= a && t < b) || (d != NULL && d >= a && d < b))
        {
            sXhairTex[k] = NULL;
            sXhairData[k] = NULL;
        }
    }
}

/* Per-player crosshair colours: a player with their own colour draws from a copy
 * of the texels tinted for it (gunfire.c repoints the sight's texture image
 * there). One copy per colour, made on first use and only re-tinted on a
 * texture-pack refresh, so a copy never goes stale. */
#define XHAIR_TINTS 16
static struct { s32 rgb; u8 *buf; } sXhairTints[XHAIR_TINTS];
static s32 sXhairTintCount;

static void texCrosshairTintTo(u8 *data, s32 c);

static void texCrosshairWrite(u8 *data)
{
    const s32 c = portCrosshairColor();

    sXhairTinted = (c >= 0);
    texCrosshairTintTo(data, c);
}

/** A copy of the crosshair's texels tinted `rgb` (-1 = the ROM's own), or NULL. */
const void *portTexCrosshairCopyFor(s32 rgb)
{
    s32 k;
    u8 *buf;

    if (sXhairOrig == NULL || sXhairBytes <= 0)
    {
        return NULL;
    }
    for (k = 0; k < sXhairTintCount; k++)
    {
        if (sXhairTints[k].rgb == rgb)
        {
            return sXhairTints[k].buf;
        }
    }
    if (sXhairTintCount >= XHAIR_TINTS)
    {
        return NULL;
    }
    {   /* From the high arena, not the CRT heap: this address goes into the
         * display list, and below 0x10000000 fast3d's seg_addr reads it as a
         * segment reference and draws the wrong bytes. Never freed. */
        extern void *portAllocHigh(u32 size); /* pcsched.c */

        buf = (u8 *) portAllocHigh((u32) sXhairBytes);
    }
    if (buf == NULL)
    {
        return NULL;
    }
    texCrosshairTintTo(buf, rgb);
    sXhairTints[sXhairTintCount].rgb = rgb;
    sXhairTints[sXhairTintCount].buf = buf;
    sXhairTintCount++;
    return buf;
}

static void texCrosshairTintTo(u8 *data, s32 c)
{
    const s32 cr = (c >> 16) & 0xFF, cg = (c >> 8) & 0xFF, cb = c & 0xFF;
    s32 i;

    memcpy(data, sXhairOrig, (size_t) sXhairBytes);
    /* Byte order: the pool holds RGBA32 as native u32 words with R in the top
     * byte, not as R,G,B,A bytes (indexing bytes on little-endian writes over alpha). */
    for (i = 0; c >= 0 && i + 3 < sXhairBytes; i += 4)
    {
        u32 *px = (u32 *) (data + i);
        const s32 tr = (s32) ((*px >> 24) & 0xFF), tg = (s32) ((*px >> 16) & 0xFF), tb = (s32) ((*px >> 8) & 0xFF);
        /* Split by chroma, not by red: the ROM's (p + w, w, w) texels give the
         * same p and w, and a replacement BMP of any hue also takes the colour */
        const s32 mx = (tr > tg) ? ((tr > tb) ? tr : tb) : ((tg > tb) ? tg : tb);
        const s32 w = (tr < tg) ? ((tr < tb) ? tr : tb) : ((tg < tb) ? tg : tb);
        const s32 p = mx - w;
        s32 r = (cr * p) / 255 + w, g = (cg * p) / 255 + w, b = (cb * p) / 255 + w;

        if (r > 255) { r = 255; }
        if (g > 255) { g = 255; }
        if (b > 255) { b = 255; }
        *px = ((u32) r << 24) | ((u32) g << 16) | ((u32) b << 8) | (*px & 0xFFu);
    }
}

/** texLoad (image.c), after portTexReplaceRom: the crosshair just landed in a pool. */
void portTexCrosshairLoaded(struct tex *tex, u8 *data, s32 bytes)
{
    if (crosshairimage == NULL || tex->texturenum != texCrosshairNum()
        || data == NULL || bytes < 4)
    {
        return;
    }
    if (bytes != sXhairBytes)
    {
        free(sXhairOrig);
        sXhairOrig = (u8 *) malloc((size_t) bytes);
        sXhairBytes = (sXhairOrig != NULL) ? bytes : 0;
        sXhairTintCount = 0;   /* the copies were another size: start over (never freed - an address must not come back with other pixels) */
    }
    if (sXhairOrig == NULL)
    {
        return;
    }
    memcpy(sXhairOrig, data, (size_t) bytes);
    if (bytes != (s32) crosshairimage->width * (s32) crosshairimage->height * 4)
    {   /* not one RGBA32 level after all: leave it alone, the flat draw still colours it */
        static s32 said;

        if (!said)
        {
            said = 1;
            portConLogf("ge: textures: crosshair is %d bytes, not %dx%d RGBA32 - crosshair_color falls back to the flat tint\n",
                        (int) bytes, (int) crosshairimage->width, (int) crosshairimage->height);
        }
        free(sXhairOrig);
        sXhairOrig = NULL;
        sXhairBytes = 0;
        sXhairTinted = 0;
        return;
    }
    texCrosshairWrite(data);
    texCrosshairRemember(tex, data);
    if (getenv("GE_XHAIRDBG") != NULL)
    {
        portConLogf("ge: xhairdbg: LOADED tex=%p data=%p bytes=%d orig0=%08X colour=%d\n",
                    (void *) tex, (void *) data, (int) bytes, (unsigned) *(u32 *) sXhairOrig,
                    (int) portCrosshairColor());
    }
}

/** 1 = the texels carry crosshair_color, so the sprite is drawn the vanilla way (bondwalk2.c). */
s32 portTexCrosshairTinted(void)
{
    return sXhairTinted;
}

/**
 * The colour changed (video.c), or a context swap rewrote the pool under us
 * (`reorig` = take the pool's bytes as the new untinted original first).
 * No-op until the crosshair has been loaded once.
 */
void portTexCrosshairRefresh(s32 reorig)
{
    extern struct tex *texFindInPool(s32 texturenum, struct texpool *pool); /* image.c */
    extern void gfx_texture_cache_delete_range_c(const void *start, size_t len); /* gfx_pc.cpp (v24) */
    struct tex *tex;
    s32 k;
    s32 any = 0;

    if (sXhairOrig == NULL || crosshairimage == NULL)
    {
        return;
    }
    /* the two pools a context swap works on, as before - and whatever they
     * hold joins the remembered copies */
    tex = texFindInPool(texCrosshairNum(), NULL);
    if (tex == NULL)
    {
        extern struct texpool *portModelTexPool(void);

        tex = texFindInPool(texCrosshairNum(), portModelTexPool());
    }
    if (getenv("GE_XHAIRDBG") != NULL)
    {
        portConLogf("ge: xhairdbg: REFRESH reorig=%d pooltex=%p pooldata=%p copies=%p/%p %p/%p live=%d%d orig0=%08X colour=%d\n",
                    (int) reorig, (void *) tex, (tex != NULL) ? (void *) tex->data : NULL,
                    (void *) sXhairTex[0], (void *) sXhairData[0], (void *) sXhairTex[1], (void *) sXhairData[1],
                    (int) texCrosshairCopyLive(0), (int) texCrosshairCopyLive(1),
                    (unsigned) *(u32 *) sXhairOrig, (int) portCrosshairColor());
        if (sXhairTex[0] != NULL)
        {
            portConLogf("ge: xhairdbg: copy0 now num=%d data=%p (want num=%d)\n",
                        (int) sXhairTex[0]->texturenum, (void *) sXhairTex[0]->data, (int) texCrosshairNum());
        }
    }
    if (tex != NULL && tex->data != NULL)
    {
        if (reorig)
        {
            memcpy(sXhairOrig, tex->data, (size_t) sXhairBytes);
            for (k = 0; k < sXhairTintCount; k++)
            {   /* a new original: the per-player copies follow */
                texCrosshairTintTo(sXhairTints[k].buf, sXhairTints[k].rgb);
                gfx_texture_cache_delete_range_c(sXhairTints[k].buf, (size_t) sXhairBytes);   /* v24 */
            }
        }
        texCrosshairRemember(tex, (u8 *) tex->data);
    }
    /* ...then EVERY live copy, the frontend's included */
    for (k = 0; k < XHAIR_COPIES; k++)
    {
        if (texCrosshairCopyLive(k))
        {
            texCrosshairWrite(sXhairData[k]);
            gfx_texture_cache_delete_range_c(sXhairData[k], (size_t) sXhairBytes);   /* v24: only the sight */
            any = 1;
        }
        else
        {
            sXhairTex[k] = NULL;
            sXhairData[k] = NULL;
        }
    }
    if (!any)
    {
        sXhairTinted = 0;   /* not in any pool right now; the next load tints it */
        return;
    }
    /* v24: no whole-cache clear - the sight's ranges were dropped above (keyed
     * by address, the cache would keep the old pixels) */
}

/* ---- Non-table textures by content key ----
 *   Data/Textures/Base/<alias>.bmp   or   Data/Textures/Base/h<hash>.bmp
 *     ->  replaces a texture that is NOT in the ROM texture table, wherever
 *         it is uploaded
 *
 * Some textures never pass through the ROM table (and so through t<n>.bmp
 * above): the title-sequence logos and the legal screen are models compiled
 * into the exe with their texels inline (rarewarelogo.c, the goldeneyelogo /
 * legalpage / nintendologo props). They are caught at the renderer instead:
 * gfx_pc.cpp calls portTexNonTable for every GL upload whose source address
 * is outside the model texture pool (ge_texnum_of == -1).
 *
 * Key: 'h' + 8 lowercase hex digits = 32-bit FNV-1a over the width and height
 * (each as 4 little-endian bytes) followed by the RGBA8 texels exactly as the
 * port would upload them (texel row 0 first). That makes it a pure function
 * of the picture, stable across runs, builds and load addresses, and
 * computable offline from an exported original. The logo pieces also have a
 * readable alias (sNtAlias); either file name works, the alias wins.
 *
 * Orientation:
 *   h<hash>.bmp  texel row 0 at the top of the picture - the same rule as
 *                t<n>.bmp (the texture as stored, which for the logo models
 *                is upside down on screen).
 *   <alias>.bmp  as it appears on screen. The inline logo models map their
 *                textures with T running bottom-up, so for aliases marked
 *                flip below the file is turned over on load (and on dump).
 * Any BMP row order is fine (bottom-up or negative-height top-down); what
 * counts is the picture as an image viewer shows it.
 *
 * Unlike t<n>.bmp the file is NOT resampled down: it is uploaded at its own
 * resolution (up to PORT_TEX_NT_MAX_SIDE a side) and the renderer normalises
 * UVs by the tile's size, so a 4x or 8x redraw just looks sharper. Keep the
 * original aspect ratio. Same BMP rules as above (24/32-bit, 32-bit alpha
 * used when any pixel has non-zero alpha).
 *
 * Data/Textures/Base is scanned once at the first non-table upload, so add
 * files before starting the game; with no h*.bmp / alias file there and no
 * GE_TEXNONTABLE this costs nothing beyond one directory listing.
 *
 * GE_TEXNONTABLE=1 logs every unique non-table upload once:
 *   ge: textures: non-table h1234abcd 128x32 fmt 4 siz 0 [alias]
 * GE_TEXNONTABLE=2 additionally writes each one, unmodified, to
 *   Data/Textures/Dump/<alias or key>.bmp (32-bit, alpha kept) as a template
 *   in the orientation its file name expects.
 * Some screens upload a new texture every frame (the 440x1 intro rows, the
 * 96x80 blood drips); they are listed too, up to PORT_TEX_NT_SLOTS keys.
 */
#define PORT_TEX_NT_MAX_SIDE 4096
#define PORT_TEX_NT_SLOTS    4096   /* power of two; listed keys per run */
#define PORT_TEX_NT_FILES    256    /* override files picked up per run */
#define PORT_TEX_NT_DUMP_DIR "Data/Textures/Dump"

struct portNtAlias {
    u32 hash;
    const char *name;   /* <= 15 chars, [A-Za-z0-9_-], not t<digits> */
    s32 flip;           /* 1: file is upright on screen = texel rows reversed */
};

/* the pieces of the boot / title logos (US ROM, keys from GE_TEXNONTABLE=1) */
static const struct portNtAlias sNtAlias[] = {
    /* legal screen (PlegalpageZ) */
    { 0xebb3c5d1u, "legal_ge007",  1 },  /* 128x32 I4  "GoldenEye 007 TM" logo */
    { 0xb742d87du, "legal_sigs",   1 },  /* 128x32 I4  "James Bond" signatures */
    { 0x8ab22951u, "legal_sig2",   1 },  /* 128x24 I4  second signature */
    { 0xb15b382du, "legal_rare",   1 },  /*  64x64 I4  Rareware "R" badge */
    { 0x68c94b9fu, "legal_rating", 1 },  /*  32x32 RGBA16 "4" rating disc */
    /* Nintendo logo (PnintendologoZ) */
    { 0x101d5989u, "nin_chrome",   0 },  /*  32x32 I8  chrome env map */
    /* Rareware logo (rarewarelogo.c) */
    { 0x95c848ddu, "rare_badge",   0 },  /*  32x32 RGBA16 blue badge env map */
    { 0x2f6ee634u, "rare_env",     0 },  /*  32x3  RGBA16 gold env map strip */
    { 0xa2af5a86u, "rare_RA",      1 },  /*  32x32 RGBA16 "RA" */
    { 0xac454f56u, "rare_RE1",     1 },  /*  32x32 RGBA16 "RE" */
    { 0x8e2e49d4u, "rare_RE2",     1 },  /*  32x32 RGBA16 "RE" */
    { 0xcbb67df2u, "rare_WA",      1 },  /*  32x32 RGBA16 "WA" */
    /* GoldenEye 007 logo (PgoldeneyelogoZ): the letters are polygons */
    { 0x32de2ecdu, "ge_gradient",  0 },  /*  32x32 RGBA16 red-gold env map */
    { 0xa70133acu, "ge_dot",       0 },  /*   4x1  RGBA16 */
    /* v6: gun-barrel background, one 440x299 I8 tile (title2.c, portMenuBgHd) */
    { 0x827e0f6au, "menu_barrel",  0 },  /* 440x299 I8  folder screen / eye intro */
};

/* the keys an override file exists for (filled by texNtScan) */
struct portNtFile {
    u32 hash;
    s32 isalias;
    s32 state;      /* 0 not loaded yet, 1 loaded, -1 failed */
    s32 w, h;
    u8 *rgba;
};

static u32 sNtSeen[PORT_TEX_NT_SLOTS];     /* listed keys, 0 = free */
static s32 sNtSeenCount;
static struct portNtFile sNtFiles[PORT_TEX_NT_FILES];
static s32 sNtFileCount;

static const struct portNtAlias *texNtAliasOf(u32 hash)
{
    u32 i;

    for (i = 0; i < sizeof(sNtAlias) / sizeof(sNtAlias[0]); i++)
    {
        if (sNtAlias[i].hash == hash)
        {
            return &sNtAlias[i];
        }
    }
    return NULL;
}

static void texNtAddFile(u32 hash, s32 isalias)
{
    s32 i;

    for (i = 0; i < sNtFileCount; i++)
    {
        if (sNtFiles[i].hash == hash)
        {
            sNtFiles[i].isalias |= isalias;   /* alias file wins */
            return;
        }
    }
    if (sNtFileCount < PORT_TEX_NT_FILES)
    {
        memset(&sNtFiles[sNtFileCount], 0, sizeof(sNtFiles[0]));
        sNtFiles[sNtFileCount].hash = hash;
        sNtFiles[sNtFileCount].isalias = isalias;
        sNtFileCount++;
    }
}

static s32 texSuffixBmp(const char *s)
{
    return s[0] == '.' && (s[1] | 0x20) == 'b' && (s[2] | 0x20) == 'm' && (s[3] | 0x20) == 'p';
}

static s32 texIsHex8(const char *s)
{
    s32 i;

    for (i = 0; i < 8; i++)
    {
        const char c = s[i];

        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
        {
            return 0;
        }
    }
    return s[8] == '\0';
}

static s32 texStrEqNoCase(const char *a, const char *b)
{
    for (; *a != '\0' && *b != '\0'; a++, b++)
    {
        char x = *a, y = *b;

        if (x >= 'A' && x <= 'Z') x = (char) (x + 32);
        if (y >= 'A' && y <= 'Z') y = (char) (y + 32);
        if (x != y)
        {
            return 0;
        }
    }
    return *a == *b;
}

/* one pass over Data/Textures/Base: which h<hash>.bmp / <alias>.bmp exist */
static void texNtScan(void)
{
    DIR *d = opendir(portRootPath(PORT_TEX_DIR));
    struct dirent *de;

    if (d == NULL)
    {
        return;
    }
    while ((de = readdir(d)) != NULL)
    {
        char stem[32];
        size_t n = strlen(de->d_name);
        u32 i;

        if (n < 5 || n - 4 >= sizeof(stem) || !texSuffixBmp(de->d_name + n - 4))
        {
            continue;
        }
        memcpy(stem, de->d_name, n - 4);
        stem[n - 4] = '\0';
        if (n - 4 == 9 && stem[0] == 'h' && texIsHex8(stem + 1))
        {
            texNtAddFile((u32) strtoul(stem + 1, NULL, 16), 0);
            continue;
        }
        for (i = 0; i < sizeof(sNtAlias) / sizeof(sNtAlias[0]); i++)
        {
            if (texStrEqNoCase(stem, sNtAlias[i].name))
            {
                texNtAddFile(sNtAlias[i].hash, 1);
            }
        }
    }
    closedir(d);
    if (sNtFileCount > 0)
    {
        portConLogf("ge: textures: %d non-table override file(s) in %s\n", (int) sNtFileCount, PORT_TEX_DIR);
    }
}

static void texNtFlipRows(u8 *rgba, u32 w, u32 h)
{
    const size_t stride = (size_t) w * 4;
    u32 y;

    for (y = 0; y < h / 2; y++)
    {
        u8 *a = rgba + (size_t) y * stride;
        u8 *b = rgba + (size_t) (h - 1 - y) * stride;
        size_t x;

        for (x = 0; x < stride; x++)
        {
            const u8 t = a[x];

            a[x] = b[x];
            b[x] = t;
        }
    }
}

static void texNtPut32(u8 *p, u32 v) { p[0] = (u8) v; p[1] = (u8) (v >> 8); p[2] = (u8) (v >> 16); p[3] = (u8) (v >> 24); }

/* a 32-bit BITMAPV4 BI_BITFIELDS file, bottom-up, alpha kept - what
 * texDecodeBmp reads back and what image editors open with transparency.
 * flip: write texel row 0 as the bottom line (upright on screen). */
static void texNtDump(const char *name, const u8 *rgba, u32 w, u32 h, s32 flip)
{
    char rel[128];
    const char *path;
    u8 hdr[122];
    FILE *f;
    u32 y, x;
    const u32 pix = w * h * 4;

    texEnsureDir("Data/Textures");
    texEnsureDir(PORT_TEX_NT_DUMP_DIR);
    snprintf(rel, sizeof(rel), "%s/%s.bmp", PORT_TEX_NT_DUMP_DIR, name);
    path = portRootPath(rel);
    f = fopen(path, "wb");
    if (f == NULL)
    {
        return;
    }
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B';
    hdr[1] = 'M';
    texNtPut32(hdr + 2, (u32) sizeof(hdr) + pix);
    texNtPut32(hdr + 10, (u32) sizeof(hdr));
    texNtPut32(hdr + 14, 108);            /* BITMAPV4HEADER */
    texNtPut32(hdr + 18, w);
    texNtPut32(hdr + 22, h);              /* positive: bottom-up */
    hdr[26] = 1;
    hdr[28] = 32;
    texNtPut32(hdr + 30, 3);              /* BI_BITFIELDS */
    texNtPut32(hdr + 34, pix);
    texNtPut32(hdr + 38, 2835);
    texNtPut32(hdr + 42, 2835);
    texNtPut32(hdr + 54, 0x00FF0000u);
    texNtPut32(hdr + 58, 0x0000FF00u);
    texNtPut32(hdr + 62, 0x000000FFu);
    texNtPut32(hdr + 66, 0xFF000000u);
    texNtPut32(hdr + 70, 0x73524742u);    /* 'sRGB' */
    fwrite(hdr, 1, sizeof(hdr), f);
    for (y = 0; y < h; y++)
    {
        /* file line y counts from the bottom of the picture */
        const u8 *row = rgba + (size_t) (flip ? y : h - 1 - y) * w * 4;

        for (x = 0; x < w; x++)
        {
            const u8 px[4] = { row[x * 4 + 2], row[x * 4 + 1], row[x * 4 + 0], row[x * 4 + 3] };

            fwrite(px, 1, 4, f);
        }
    }
    fclose(f);
}

static u32 texNtHash(const u8 *rgba, u32 w, u32 h)
{
    u32 hash = 2166136261u;
    u8 dim[8];
    size_t i, n;

    texNtPut32(dim, w);
    texNtPut32(dim + 4, h);
    for (i = 0; i < 8; i++)
    {
        hash = (hash ^ dim[i]) * 16777619u;
    }
    n = (size_t) w * h * 4;
    for (i = 0; i < n; i++)
    {
        hash = (hash ^ rgba[i]) * 16777619u;
    }
    return hash;
}

/* GE_TEXNONTABLE listing: 1 the first time this key is seen */
static s32 texNtFirstSeen(u32 hash)
{
    const u32 v = hash ? hash : 1u;   /* 0 marks a free slot */
    const u32 k = (hash ^ (hash >> 16)) & (PORT_TEX_NT_SLOTS - 1);
    u32 i;

    for (i = 0; i < PORT_TEX_NT_SLOTS; i++)
    {
        u32 *s = &sNtSeen[(k + i) & (PORT_TEX_NT_SLOTS - 1)];

        if (*s == v)
        {
            return 0;
        }
        if (*s == 0)
        {
            if (sNtSeenCount >= PORT_TEX_NT_SLOTS * 3 / 4)
            {
                if (sNtSeenCount++ == PORT_TEX_NT_SLOTS * 3 / 4)
                {
                    portConLogf("ge: textures: non-table listing stopped after %d keys\n", (int) (PORT_TEX_NT_SLOTS * 3 / 4));
                }
                return 0;
            }
            *s = v;
            sNtSeenCount++;
            return 1;
        }
    }
    return 0;
}

/**
 * gfx_pc.cpp, before every GL upload of a texture from outside the ROM
 * table (render thread). 1 = upload *outrgba (*outw x *outh, top-down RGBA8,
 * owned here) instead of the given texels.
 */
s32 portTexNonTable(const u8 *rgba, u32 w, u32 h, s32 fmt, s32 siz, const u8 **outrgba, u32 *outw, u32 *outh)
{
    static s32 listmode = -1;
    const struct portNtAlias *al;
    struct portNtFile *f = NULL;
    char key[16];
    u32 hash;
    s32 i;

    if (rgba == NULL || w == 0 || h == 0)
    {
        return 0;
    }
    if (listmode < 0)
    {
        const char *e = PORT_DEV_ENV("GE_TEXNONTABLE");

        listmode = (e != NULL && *e != '\0') ? atoi(e) : 0;
        if (listmode < 0)
        {
            listmode = 0;
        }
        texNtScan();
    }
    if (listmode == 0 && sNtFileCount == 0)
    {
        return 0;
    }
    hash = texNtHash(rgba, w, h);
    al = texNtAliasOf(hash);
    snprintf(key, sizeof(key), "h%08x", (unsigned) hash);
    if (listmode >= 1 && texNtFirstSeen(hash))
    {
        portConLogf("ge: textures: non-table %s %ux%u fmt %d siz %d%s%s%s\n", key, (unsigned) w, (unsigned) h,
                    (int) fmt, (int) siz, al ? " [" : "", al ? al->name : "", al ? "]" : "");
        if (listmode >= 2)
        {
            texNtDump(al ? al->name : key, rgba, w, h, al ? al->flip : 0);
        }
    }
    for (i = 0; i < sNtFileCount; i++)
    {
        if (sNtFiles[i].hash == hash)
        {
            f = &sNtFiles[i];
            break;
        }
    }
    if (f == NULL)
    {
        return 0;
    }
    if (f->state == 0)
    {
        const char *name = (f->isalias && al != NULL) ? al->name : key;
        s32 bw = 0, bh = 0;
        u8 *img = NULL;

        f->state = -1;
        if (!texReadBmpFile(PORT_TEX_DIR, name, PORT_TEX_NT_MAX_SIDE, &bw, &bh, &img)
            && name != key && texReadBmpFile(PORT_TEX_DIR, key, PORT_TEX_NT_MAX_SIDE, &bw, &bh, &img))
        {
            name = key;
        }
        if (img != NULL)
        {
            if (name != key && al->flip)
            {
                texNtFlipRows(img, (u32) bw, (u32) bh);
            }
            if ((s64) bw * h != (s64) bh * w)
            {
                portConLogf("ge: textures: %s.bmp %dx%d is not the %ux%u aspect ratio - stretched\n",
                            name, (int) bw, (int) bh, (unsigned) w, (unsigned) h);
            }
            f->state = 1;
            f->rgba = img;
            f->w = bw;
            f->h = bh;
            portConLogf("ge: textures: %s.bmp %dx%d -> non-table texture %s (%ux%u, fmt %d siz %d)\n",
                        name, (int) bw, (int) bh, key, (unsigned) w, (unsigned) h, (int) fmt, (int) siz);
        }
    }
    if (f->state != 1)
    {
        return 0;
    }
    *outrgba = f->rgba;
    *outw = (u32) f->w;
    *outh = (u32) f->h;
    return 1;
}

/* ---------------------------------------------------------------------------
 * GE HD fonts: Data/Fonts/bankgothic/<index>.bmp and Data/Fonts/zurichbold/
 * <index>.bmp replace a glyph's I8 bitmap at upload time. The replacement
 * must be a whole multiple k (1..32) of the glyph's uploaded block (stride
 * (width+7)&~7 by height), so the text layout - advances, kerning, baseline,
 * the 320x240 rectangle each glyph is drawn into - is untouched; only the
 * texels sampled inside the rectangle get finer. The glyph is matched by its
 * pixeldata address against the two loaded fonts, so it follows the font
 * tables wherever the stage pool puts them. GE_NOHDFONT=1 turns it off.
 * Pictures are read as RGBA; only the alpha (or, for opaque pictures, the
 * luma) is used, as the font combiner takes colour from the primitive.
 * ------------------------------------------------------------------------- */
extern struct fontchar *ptrFontBankGothicChars;
extern struct fontchar *ptrFontZurichBoldChars;
static u8 *sFontHd[2][94];
static s32 sFontHdW[2][94], sFontHdH[2][94];
static u8 sFontHdTried[2][94];
static const void *sFontHdBase[2];

extern int portFont10Hd(const void *addr, unsigned w, unsigned h, const unsigned char **out, unsigned *ow, unsigned *oh);

int portFontHd(const void *addr, unsigned w, unsigned h, const unsigned char **out, unsigned *ow, unsigned *oh)
{
    static s32 on = -1;

    if (portFont10Hd(addr, w, h, out, ow, oh))
    {   /* v10: a Jost glyph cell (port_font10.c) */
        return 1;
    }
    static const char *const dirs[2] = { "Data/Fonts/bankgothic", "Data/Fonts/zurichbold" };
    s32 f, i;

    if (on < 0)
    {
        const char *e = getenv("GE_NOHDFONT");

        on = (e != NULL && e[0] != '\0') ? (e[0] == '0') : portSwitch("hd_fonts") != 0;
        if (!on)
        {
            portConLogf("ge: fonts: hd_fonts=0 / GE_NOHDFONT set - ROM glyphs\n");
        }
    }
    if (!on || addr == NULL)
    {
        return 0;
    }
    for (f = 0; f < 2; f++)
    {
        struct fontchar *ch = f == 0 ? ptrFontBankGothicChars : ptrFontZurichBoldChars;

        if (ch == NULL)
        {
            continue;
        }
        if (sFontHdBase[f] != (const void *) ch)
        {   /* font tables (re)loaded: forget nothing but the address - the
             * pictures depend only on the glyph index */
            sFontHdBase[f] = (const void *) ch;
        }
        for (i = 0; i < 94; i++)
        {
            s32 idx, k, bw = 0, bh = 0, p;
            u8 *pic = NULL;
            char name[8];

            if ((const void *) ch[i].pixeldata != addr)
            {
                continue;
            }
            idx = ch[i].index;
            if (idx < 0 || idx >= 94)
            {
                return 0;
            }
            if (!sFontHdTried[f][idx])
            {
                sFontHdTried[f][idx] = 1;
                snprintf(name, sizeof(name), "%d", (int) idx);
                if (texReadBmpFile(dirs[f], name, 2048, &bw, &bh, &pic))
                {
                    const s32 sw = (ch[i].width + 7) & ~7, sh = ch[i].height;
                    s32 opaque = 1;

                    k = sw > 0 ? bw / sw : 0;
                    if (sw <= 0 || sh <= 0 || k < 1 || k > 32 || bw != sw * k || bh != sh * k)
                    {
                        portConLogf("ge: fonts: %s/%s.bmp is %dx%d, want a multiple of %dx%d - ignored\n",
                                    dirs[f], name, (int) bw, (int) bh, (int) sw, (int) sh);
                        free(pic);
                        pic = NULL;
                    }
                    else
                    {
                        for (p = 0; p < bw * bh && opaque; p++)
                        {
                            opaque = pic[p * 4 + 3] == 255;
                        }
                        for (p = 0; p < bw * bh; p++)
                        {   /* I8 semantics: r = g = b = a = intensity */
                            u8 *q = pic + p * 4;
                            const u8 v = opaque ? (u8) ((q[0] * 77 + q[1] * 150 + q[2] * 29) >> 8) : q[3];

                            q[0] = q[1] = q[2] = q[3] = v;
                        }
                        sFontHd[f][idx] = pic;
                        sFontHdW[f][idx] = bw;
                        sFontHdH[f][idx] = bh;
                    }
                }
            }
            if (sFontHd[f][idx] == NULL || (s32) w != (ch[i].width + 7) / 8 * 8 || (s32) h != ch[i].height)
            {
                return 0;
            }
            *out = sFontHd[f][idx];
            *ow = (unsigned) sFontHdW[f][idx];
            *oh = (unsigned) sFontHdH[f][idx];
            return 1;
        }
    }
    return 0;
}

/* v6: HD gun-barrel background of the folder (file select) screen and the
 * eye intro. The ROM draws the 440x299 I8 picture as 299 separate 440x1
 * row uploads, which no per-texture override can catch. When
 * Data/Textures/Base/menu_barrel.bmp exists (any size up to 4096, upright),
 * title2.c instead loads the whole picture as ONE 440x299 tile; its
 * non-table key is aliased to "menu_barrel" above, so the HD file replaces
 * it. GE_MENUBG=0 forces the ROM rows, GE_MENUBG=1 forces the one-tile
 * path even without the file (for GE_TEXNONTABLE=2 dumps). */
int portMenuBgHd(void)
{
    static s32 on = -1;

    if (on < 0)
    {
        const char *e = getenv("GE_MENUBG");
        FILE *f;

        if (e != NULL && e[0] == '0')
        {
            on = 0;
        }
        else if (e != NULL && e[0] == '1')
        {
            on = 1;
        }
        else if (portSwitch("menu_barrel") >= 0)
        {
            on = portSwitch("menu_barrel") != 0; /* midas.ini menu_barrel=0/1 (auto = -1) */
        }
        else
        {
            f = fopen(portRootPath(PORT_TEX_DIR "/menu_barrel.bmp"), "rb");
            on = f != NULL;
            if (f != NULL)
            {
                fclose(f);
            }
        }
        portConLogf("ge: textures: gun-barrel background %s\n", on ? "HD (one tile)" : "ROM rows");
    }
    return on;
}

/* env alpha of the folder screen's barrel in HD mode: ROM 0x14 (20/255 of
 * the picture over the grey gradient). GE_MENUBG_ALPHA=0..255 overrides. */
int portMenuBgAlpha(void)
{
    static s32 a = -1;

    if (a < 0)
    {
        const char *e = getenv("GE_MENUBG_ALPHA");

        a = (e != NULL && e[0] != '\0') ? (s32) strtol(e, NULL, 0) : portSwitch("menu_barrel_alpha");
        a = a < 0 ? 0 : (a > 255 ? 255 : a);
    }
    return a;
}

/* ---- v16: WQHD crosshair ------------------------------------------------ */

/* The aim sight is a 32x32 texture blitted at 32x32 native units, so at
 * 2560x1440 each texel covers 6x6 pixels and the ring comes out as a blurred
 * upscale. With no t02236.bmp replacement, the renderer asks for an HD copy of
 * the sight (portTexRomHd) and gets one drawn here at XHAIR_HD_K texels per
 * ROM texel: the ROM's own geometry - two 2-texel bars from 1 to 31 with a gap
 * of +-2.5 round the centre, and a ring between radius 8.55 and 10.05 round
 * (16,16), measured from the texture - rasterised with 4x4 coverage, and the
 * colour/white shading interpolated from the loaded texels themselves (so no
 * ROM pixels live in the exe and crosshair_color / per-player tints apply as
 * on the pool bytes, out = colour * p + w). midas.ini hd_crosshair=0 or
 * GE_NOHDXHAIR=1 turns it off (the ROM sprite is drawn as before). */
#define XHAIR_HD_K 8
static u8 *sXhHdBuf;
static size_t sXhHdCap;

static s32 texXhairHdOn(void)
{
    static s32 on = -1;

    if (on < 0)
    {
        const char *e = getenv("GE_NOHDXHAIR");
        on = (e != NULL && e[0] != '\0') ? !(e[0] == '1') : portSwitch("hd_crosshair") != 0;
    }
    return on;
}

/* coverage of the sight at texel position (u, v): 1 inside, 0 outside */
static s32 texXhairInside(f32 u, f32 v)
{
    const f32 du = u - 16.0f, dv = v - 16.0f;
    const f32 d2 = du * du + dv * dv;

    if (u >= 15.0f && u < 17.0f && v >= 1.0f && v < 31.0f && (dv <= -2.5f || dv >= 2.5f)) return 1;
    if (v >= 15.0f && v < 17.0f && u >= 1.0f && u < 31.0f && (du <= -2.5f || du >= 2.5f)) return 1;
    return d2 >= 8.55f * 8.55f && d2 <= 10.05f * 10.05f;
}

/* the ROM texel's red part p and white part w (see texCrosshairTintTo) and alpha */
static void texXhairTexel(const u8 *orig, s32 x, s32 y, s32 *p, s32 *w, s32 *a)
{
    u32 px;
    s32 tr, tg, tb, mx, mn;

    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > 31) x = 31;
    if (y > 31) y = 31;
    memcpy(&px, orig + ((size_t) y * 32 + x) * 4, 4);
    tr = (s32) ((px >> 24) & 0xFF);
    tg = (s32) ((px >> 16) & 0xFF);
    tb = (s32) ((px >> 8) & 0xFF);
    mx = (tr > tg) ? ((tr > tb) ? tr : tb) : ((tg > tb) ? tg : tb);
    mn = (tr < tg) ? ((tr < tb) ? tr : tb) : ((tg < tb) ? tg : tb);
    *p = mx - mn;
    *w = mn;
    *a = (s32) (px & 0xFF);
}

static int texCrosshairHd(const void *addr, unsigned w, unsigned h, const unsigned char **out,
                          unsigned *ow, unsigned *oh)
{
    const u8 *orig = sXhairOrig;
    s32 rgb = -2, k, cr, cg, cb;
    unsigned x, y, W, H;

    if (addr == NULL || orig == NULL || sXhairBytes != 32 * 32 * 4 || w < 32 || h < 32 || w > 64 || h > 64
        || !texXhairHdOn())
    {
        return 0;
    }
    for (k = 0; k < XHAIR_COPIES && rgb == -2; k++)
    {
        if (sXhairData[k] == (const u8 *) addr && texCrosshairCopyLive(k))
        {
            rgb = sXhairTinted ? portCrosshairColor() : -1;
        }
    }
    for (k = 0; k < sXhairTintCount && rgb == -2; k++)
    {
        if (sXhairTints[k].buf == (const u8 *) addr)
        {
            rgb = sXhairTints[k].rgb;
        }
    }
    if (rgb == -2)
    {
        return 0;
    }
    cr = (rgb >> 16) & 0xFF;
    cg = (rgb >> 8) & 0xFF;
    cb = rgb & 0xFF;
    W = w * XHAIR_HD_K;
    H = h * XHAIR_HD_K;
    if ((size_t) W * H * 4 > sXhHdCap)
    {
        free(sXhHdBuf);
        sXhHdCap = (size_t) W * H * 4;
        sXhHdBuf = (u8 *) malloc(sXhHdCap);
        if (sXhHdBuf == NULL)
        {
            sXhHdCap = 0;
            return 0;
        }
    }
    memset(sXhHdBuf, 0, (size_t) W * H * 4);
    for (y = 0; y < 32 * XHAIR_HD_K; y++)
    {
        for (x = 0; x < 32 * XHAIR_HD_K; x++)
        {
            u8 *o = sXhHdBuf + ((size_t) y * W + x) * 4;
            s32 cov = 0, sx, sy, r, g, b;
            f32 u = ((f32) x + 0.5f) / XHAIR_HD_K, v = ((f32) y + 0.5f) / XHAIR_HD_K;

            for (sy = 0; sy < 4; sy++)
            {
                for (sx = 0; sx < 4; sx++)
                {
                    cov += texXhairInside(((f32) x + (sx + 0.5f) * 0.25f) / XHAIR_HD_K,
                                          ((f32) y + (sy + 0.5f) * 0.25f) / XHAIR_HD_K);
                }
            }
            if (cov == 0)
            {
                continue;
            }
            {   /* alpha-weighted bilinear p / w from the four nearest texels */
                const f32 fu = u - 0.5f, fv = v - 0.5f;
                const s32 x0 = (fu < 0.0f) ? -1 : (s32) fu, y0 = (fv < 0.0f) ? -1 : (s32) fv;
                const f32 ax = fu - (f32) x0, ay = fv - (f32) y0;
                f32 sp = 0.0f, sw = 0.0f, sa = 0.0f, amax = 0.0f;
                s32 i, j;

                for (j = 0; j < 2; j++)
                {
                    for (i = 0; i < 2; i++)
                    {
                        s32 tp, tw, ta;
                        const f32 wt = (i ? ax : 1.0f - ax) * (j ? ay : 1.0f - ay);

                        texXhairTexel(orig, x0 + i, y0 + j, &tp, &tw, &ta);
                        sp += wt * (f32) ta * (f32) tp;
                        sw += wt * (f32) ta * (f32) tw;
                        sa += wt * (f32) ta;
                        if ((f32) ta > amax) amax = (f32) ta;
                    }
                }
                if (sa > 1.0f)
                {
                    sp /= sa;
                    sw /= sa;
                }
                else
                {   /* a shape edge the ROM left empty: plain sight red */
                    sp = 245.0f;
                    sw = 0.0f;
                }
                if (rgb < 0)
                {
                    r = (s32) (sp + sw);
                    g = b = (s32) sw;
                }
                else
                {
                    r = (s32) ((f32) cr * sp / 255.0f + sw);
                    g = (s32) ((f32) cg * sp / 255.0f + sw);
                    b = (s32) ((f32) cb * sp / 255.0f + sw);
                }
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
                o[0] = (u8) r;
                o[1] = (u8) g;
                o[2] = (u8) b;
                o[3] = (u8) ((250 * cov) / 16);
            }
        }
    }
    {
        static s32 said;
        if (!said)
        {
            said = 1;
            portConLogf("ge: textures: crosshair drawn at %ux%u (x%d, hd_crosshair)\n", W, H, XHAIR_HD_K);
        }
    }
    *out = sXhHdBuf;
    *ow = W;
    *oh = H;
    return 1;
}
