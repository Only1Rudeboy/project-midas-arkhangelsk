/**
 * Project Midas v10 font: one typeface (Jost, SIL OFL 1.1 - see
 * Data/Fonts/midas/OFL.txt) for both of GoldenEye's text slots.
 *
 *   gothic slot (was Bank Gothic): caps, lowercase as synthesized small caps -
 *                the game's lower-case strings were designed for small caps
 *   zurich slot (was Zurich Bold): caps and real lowercase
 *
 * Data/Fonts/midas/<slot>.mf10 (made by tools gen.py from the TTF) holds per
 * glyph a fractional advance, a quarter-pixel cell offset and a K-times
 * supersampled I8 cell of fixed height (the baseline is baked in, so every
 * glyph of a slot shares one cell top); plus GPOS pair kerning. Codes are
 * Latin-1 (0x21..0x7E and 0xA1..0xFF), so the German umlauts and ÃŸ are single
 * bytes. The pen is kept in float and every quad is placed in quarter pixels,
 * so kerning and letter spacing are exact rather than whole-pixel.
 *
 * The 1x I8 cell (what the display list loads) is a box-filtered copy; the
 * renderer's upload hook asks portFont10Hd for the K-times cell by address,
 * so at 1440p the glyph is drawn from ~2x supersampled data.
 *
 * GE_FONT10=0 (or missing files) falls back to the ROM fonts + v9 HD glyphs.
 *
 * v11: the 1x cells are referenced from the display list (gDPLoadTextureBlock),
 * so they MUST live at a host address >= 0x10000000: gfx_pc.cpp seg_addr
 * resolves any lower word as an N64 segment reference (port_hostptr.h). v10
 * calloc'd them; the 32-bit Windows CRT heap sits below 0x10000000, so every
 * glyph whose cell landed in an installed segment's range (0x01..0x0F) was
 * read from that segment instead - the grey/green noise blocks seen on the
 * real PC (glibc's heap sits in the never-installed 0x08/0x09 range, which
 * hid it on Linux). They now come from portAllocHigh (pcsched.c, like
 * port_models.c's DLs), and every cell is checked after loading; if any is
 * not a host address the slot is disabled and the v9 HD / ROM fonts draw.
 * GE_FONT10_LOWHEAP=1 (debug) places the cells at 0x03000000 to reproduce
 * the Windows layout on the box (=2: and skip the check, i.e. the v10 bug).
 * Japanese ([data] language=jp) always uses Rare's path.
 */
#include <stdio.h>
extern int portSwitch(const char *key); /* port_switches.c: the midas.ini value */
#include "port_dev.h" /* v12: PORT_DEV_ENV */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include <bondtypes.h>
#include <PR/gbi.h>

extern const char *portRootPath(const char *name);
/* the include path's libultra headers shadow <math.h>/<string.h>: declare
 * what is used (an implicit int floorf would leak the x87 stack) */
#define floorf __builtin_floorf
#define ceilf __builtin_ceilf
#define memcmp __builtin_memcmp
#define memset __builtin_memset
#define memcpy __builtin_memcpy
extern void portConLogf(const char *fmt, ...);
extern void *portAllocHigh(u32 size);   /* pcsched.c: zeroed, never freed, >= 0x10000000 */
#define F10_HOST_ADDR(p) ((uintptr_t) (p) >= 0x10000000u)   /* = port_hostptr.h PORT_IS_HOST_ADDR on PC */
#ifndef _WIN32
#include <sys/mman.h>
#endif
extern s32 text_spacing, text_orientation, text_wordwrap, overlap_correction;
extern s32 text_x, text_y, text_s, text_t;
extern s32 j_text_trigger;
extern struct fontchar *ptrFontBankGothicChars;
extern struct fontchar *ptrFontZurichBoldChars;
extern s16 viGetX(void);
extern s16 viGetY(void);
extern f32 portTextScaleGet(void);
extern const char *portTrText(const char *en);

#define M_COLOR_R(x) (u8)(x >> 0x18)
#define M_COLOR_G(x) (u8)(x >> 0x10)
#define M_COLOR_B(x) (u8)(x >> 0x08)
#define M_COLOR_A(x) (u8)(x >> 0x00)
#define PORT_TEXT_GLYPHS(gdl, on) gDPNoOpTag((gdl)++, 0x47000000u | ((on) ? 1u : 0u))

typedef struct
{
    s16 ox4;        /* cell left - pen, quarter px */
    u16 w;          /* cell width, px */
    u16 stride;     /* (w + 7) & ~7 */
    f32 adv;        /* px */
    const u8 *hd8;  /* K*stride x K*H, I8 (into the file image) */
    u8 *lo;         /* stride x H, I8 */
    u8 *hd;         /* RGBA, made on first upload */
} F10Glyph;

typedef struct
{
    s32 state;      /* 0 untried, 1 ok, -1 failed */
    s32 K, T, H;
    f32 space;
    u8 *file;
    s16 *kern;      /* 256 x 256, 1/64 px */
    F10Glyph g[256];
} F10Font;

static F10Font sF[2];
static s32 sOn = -1;

static u16 rd16(const u8 *p) { return (u16) (p[0] | (p[1] << 8)); }
static u32 rd32(const u8 *p) { return (u32) p[0] | ((u32) p[1] << 8) | ((u32) p[2] << 16) | ((u32) p[3] << 24); }

static s32 f10Load(s32 slot)
{
    static const char *const names[2] = { "Data/Fonts/midas/gothic.mf10", "Data/Fonts/midas/zurich.mf10" };
    F10Font *f = &sF[slot];
    const char *path = portRootPath(names[slot]);
    FILE *fp = fopen(path, "rb");
    long len;
    u8 *d;
    s32 n, i, K, H;
    u32 nk, toff, koff, doff;
    u8 *pool, *poolend;
    s32 skipcheck = 0;

    f->state = -1;
    if (fp == NULL)
    {
        portConLogf("ge: font10: %s missing - ROM fonts\n", path);
        return 0;
    }
    fseek(fp, 0, SEEK_END);
    len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (len < 18 || len > 64L * 1024 * 1024 || (d = (u8 *) malloc((size_t) len)) == NULL)
    {
        fclose(fp);
        return 0;
    }
    if (fread(d, 1, (size_t) len, fp) != (size_t) len || memcmp(d, "MF10", 4) != 0 || rd16(d + 4) != 1)
    {
        fclose(fp);
        free(d);
        portConLogf("ge: font10: %s bad header\n", path);
        return 0;
    }
    fclose(fp);
    K = rd16(d + 6);
    f->T = (s16) rd16(d + 8);
    H = rd16(d + 10);
    f->space = (f32) (s32) rd32(d + 12) / 64.0f;
    n = rd16(d + 16);
    toff = 18;
    koff = toff + (u32) n * 14;
    if (K < 1 || K > 32 || H < 1 || H > 64 || koff + 4 > (u32) len)
    {
        free(d);
        return 0;
    }
    nk = rd32(d + koff);
    doff = koff + 4 + nk * 4;
    if (doff > (u32) len)
    {
        free(d);
        return 0;
    }
    f->K = K;
    f->H = H;
    f->kern = (s16 *) calloc(256 * 256, sizeof(s16));
    if (f->kern == NULL)
    {
        free(d);
        return 0;
    }
    for (i = 0; i < (s32) nk; i++)
    {
        const u8 *p = d + koff + 4 + i * 4;

        f->kern[p[0] * 256 + p[1]] = (s16) rd16(p + 2);
    }
    {   /* every 1x cell in one display-list-safe block (see the header) */
        u32 total = 0;
        const char *lh = PORT_DEV_ENV("GE_FONT10_LOWHEAP");
        const s32 low = (lh != NULL) ? atoi(lh) : 0;

        for (i = 0; i < n; i++)
        {
            const u8 *p = d + toff + i * 14;
            const u32 w = rd16(p + 4);

            if (w >= 1 && w <= 64)
            {
                total += (((w + 7) & ~7u) * (u32) H + 15u) & ~15u;
            }
        }
        pool = NULL;
        if (low == 3)
        {   /* v12 debug: plain malloc - the positive control for the
             * seg_addr HOSTPTR check (run under tools/lowheap) */
            pool = (u8 *) malloc(total + 16);
            portConLogf("ge: font10: GE_FONT10_LOWHEAP=3 - cells from malloc at %p\n", (void *) pool);
        }
#ifndef _WIN32
        if (low > 0 && low < 3)
        {   /* debug: the 32-bit Windows CRT heap's range (segment 3) */
            void *m = mmap((void *) (uintptr_t) (0x03000000u + 0x00400000u * (u32) slot), total + 16,
                           PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

            pool = (m == MAP_FAILED) ? NULL : (u8 *) m;
            portConLogf("ge: font10: GE_FONT10_LOWHEAP=%d - cells at %p\n", (int) low, (void *) pool);
        }
#endif
        if (pool == NULL)
        {
            pool = (u8 *) portAllocHigh(total + 16);
        }
        if (pool == NULL)
        {
            free(f->kern);
            f->kern = NULL;
            free(d);
            portConLogf("ge: font10: no display-list-safe memory for %u bytes - v9/ROM fonts\n", (unsigned) total);
            return 0;
        }
        memset(pool, 0, total + 16);
        poolend = pool + total;
        if (low == 2 || low == 3)
        {
            skipcheck = 1;
        }
    }
    for (i = 0; i < n; i++)
    {
        const u8 *p = d + toff + i * 14;
        const s32 code = p[0];
        F10Glyph *g = &f->g[code];
        const u32 off = rd32(p + 10);
        s32 stride, r, c, yy, xx;

        g->ox4 = (s16) rd16(p + 2);
        g->w = rd16(p + 4);
        g->adv = (f32) (s32) rd32(p + 6) / 64.0f;
        stride = (g->w + 7) & ~7;
        g->stride = (u16) stride;
        if (g->w < 1 || g->w > 64 || doff + off + (u32) (stride * K * H * K) > (u32) len)
        {
            g->w = 0;
            continue;
        }
        g->hd8 = d + doff + off;
        if (pool + stride * H > poolend)
        {
            g->w = 0;
            continue;
        }
        g->lo = pool;
        pool += ((u32) (stride * H) + 15u) & ~15u;
        for (r = 0; r < H; r++)
        {
            for (c = 0; c < g->w; c++)
            {
                u32 sum = 0;

                for (yy = 0; yy < K; yy++)
                {
                    const u8 *row = g->hd8 + (size_t) ((r * K + yy) * stride * K) + c * K;

                    for (xx = 0; xx < K; xx++)
                    {
                        sum += row[xx];
                    }
                }
                g->lo[r * stride + c] = (u8) (sum / (u32) (K * K));
            }
        }
    }
    /* self-check: what the renderer will resolve for each cell must be the
     * cell itself, or the slot is not used at all (v9 HD / ROM fonts draw) */
    for (i = 0x21; i < 256 && !skipcheck; i++)
    {
        if (f->g[i].w > 0 && (f->g[i].lo == NULL || !F10_HOST_ADDR(f->g[i].lo)))
        {
            portConLogf("ge: font10: %s glyph 0x%02x cell at %p is in the N64 segment-word range - "
                        "font disabled, v9/ROM fonts draw\n", names[slot], (unsigned) i, (void *) f->g[i].lo);
            memset(f->g, 0, sizeof(f->g));
            free(f->kern);
            f->kern = NULL;
            free(d);
            return 0;
        }
    }
    f->file = d;
    f->state = 1;
    portConLogf("ge: font10: %s %d glyphs, %u kerning pairs, cell %d px (x%d), cells at %p\n", names[slot], (int) n,
                (unsigned) nk, (int) H, (int) K, (void *) f->g['A'].lo);
    return 1;
}

/* 0 gothic, 1 zurich, -1 = not the v10 font (off, not loaded, Japanese) */
s32 portFont10Slot(const struct fontchar *chars)
{
    s32 slot;

    if (sOn < 0)
    {
        const char *e = getenv("GE_FONT10");

        sOn = (e != NULL) ? !(e[0] == '0') : portSwitch("font_jost") != 0; /* midas.ini font_jost */
        if (!sOn)
        {
            portConLogf("ge: font10: font_jost=0 / GE_FONT10=0 - ROM fonts\n");
        }
    }
    if (!sOn || j_text_trigger || chars == NULL)
    {
        return -1;
    }
    if (chars == ptrFontBankGothicChars)
    {
        slot = 0;
    }
    else if (chars == ptrFontZurichBoldChars)
    {
        slot = 1;
    }
    else
    {
        return -1;
    }
    if (sF[slot].state == 0)
    {
        f10Load(slot);
    }
    return sF[slot].state == 1 ? slot : -1;
}

/* ASCII stand-in for a Latin-1 letter when the ROM fonts draw (they have no
 * accents): Ã„ -> A, ÃŸ -> s ... */
u8 portFont10Fold(u8 c)
{
    static const char map[] = /* 0xC0..0xFF */
        "AAAAAAACEEEEIIII" "DNOOOOOxOUUUUYTs" "aaaaaaaceeeeiiii" "dnooooo/ouuuuyty";

    if (c >= 0xC0)
    {
        return (u8) map[c - 0xC0];
    }
    if (c == 0xAB || c == 0xBB)
    {
        return '"';
    }
    if (c == 0xB0)
    {
        return 'o';
    }
    return c >= 0x80 ? '-' : c;
}

static f32 f10Kern(const F10Font *f, s32 a, s32 b)
{
    if (a <= 0)
    {
        return 0.0f;
    }
    return (f32) f->kern[(a & 0xFF) * 256 + (b & 0xFF)] / 64.0f;
}

static s32 f10IsGlyph(const F10Font *f, u8 c)
{
    return c > 0x20 && c != 0x7F && f->g[c].w > 0;
}

/* one glyph quad at pen (float px); quad rules follow textRenderGlyph */
static Gfx *f10Quad(Gfx *gdl, const F10Font *f, const F10Glyph *g, f32 pen, s32 drawY, s32 clipX, s32 clipY,
                    s32 clipW, s32 clipH, f32 scale, s32 outlined, s32 dx4, s32 dy4)
{
    const s32 xl = (s32) floorf((pen + g->ox4 * 0.25f * scale) * 4.0f + 0.5f) + dx4;
    const s32 wq = (s32) (g->w * 4 * scale + 0.5f);
    const s32 top4 = drawY * 4 + (s32) floorf(f->T * 4 * scale + 0.5f) + dy4;
    const s32 hq = (s32) (f->H * 4 * scale + 0.5f);
    const s32 step = (s32) (0x400 / scale);
    const s32 tx = outlined ? 0 : text_x, ty = outlined ? 0 : text_y;
    const s32 ts = outlined ? 0 : text_s, tt = outlined ? 0 : text_t;
    /* the box top is the first line's 'A' top; let accents on capitals (Ä Ö Ü) rise above it */
    const s32 lift4 = (f->T < 0) ? (s32) (-f->T * 4 * scale + 0.5f) : 0;
    const s32 cl4 = clipX * 4, cr4 = (clipX + clipW) * 4, ct4 = clipY * 4 - lift4, cb4 = (clipY + clipH) * 4;

    /* v12 J fix: the left test is on the pen (the glyph's origin), not on the
     * cell's left edge. Jost's J and j hang their descender hook up to 2.5 px
     * left of the pen (ox4 -8..-10 quarter px, vs -3 for other letters), so
     * at the start of every string / line (pen = clipX) the old test
     * 'xl < cl4 - 8' dropped them: zurich J always, gothic J and both j at
     * text scale 1.5 or with the outline offsets - "James", "JAMES BOND",
     * "Jaws" lost their J. Rare's ROM glyphs have no negative bearing, so the
     * origin test keeps their behaviour. */
    const s32 pen4 = (s32) floorf(pen * 4.0f + 0.5f) + dx4;

    if (xl + wq > cr4 + 8 || pen4 < cl4 - 8)
    {
        return gdl;     /* outside the box, as the ROM renderer drops it */
    }
    if (text_orientation && !outlined)
    {
        gSPTextureRectangleFlip(gdl++,
            (drawY * 4 * 2 - top4 - hq) + ty, xl + tx, (drawY * 4 * 2 - top4) + ty, xl + wq + tx,
            G_TX_RENDERTILE, tt, ((f->H - 1) << 5) + ts, step, (u16) (-step));
        return gdl;
    }
    if (top4 + hq <= ct4 || top4 >= cb4)
    {
        return gdl;
    }
    {
        s32 y0 = top4, y1 = top4 + hq, t = 0;

        if (y0 < ct4)
        {   /* top clipped: start the texture lower (s10.5 texels) */
            t = (s32) ((ct4 - y0) * 8 / scale);
            y0 = ct4;
        }
        if (y1 > cb4)
        {
            y1 = cb4;
        }
        gSPTextureRectangle(gdl++, xl + tx, y0 + ty, xl + wq + tx, y1 + ty, G_TX_RENDERTILE, ts, t + tt, step, step);
    }
    return gdl;
}

static Gfx *f10Load1(Gfx *gdl, const F10Font *f, const F10Glyph *g)
{
    gDPSetTextureLUT(gdl++, G_TT_NONE);
    gDPLoadTextureBlock(gdl++, g->lo, G_IM_FMT_I, G_IM_SIZ_8b, g->stride, f->H, 0, G_TX_NOMIRROR | G_TX_CLAMP,
                        G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, 0, 0);
    return gdl;
}

Gfx *portFont10Render(Gfx *gdl, s32 *x, s32 *y, const char *text0, s32 slot, u32 colour, u32 colour2,
                      s32 width, s32 height, s32 yOffset, s32 lineheight, s32 outlined)
{
    const F10Font *f = &sF[slot];
    const u8 *text = (const u8 *) portTrText(text0);
    const s32 savedx = *x, savedy = *y;
    const f32 scale = outlined ? 1.0f : portTextScaleGet();
    f32 pen = (f32) *x;
    s32 prev = 0;
    s32 linestart = 1;

    PORT_TEXT_GLYPHS(gdl, 1);
    if (!outlined)
    {
        gDPSetPrimColor(gdl++, 0, 0, M_COLOR_R(colour), M_COLOR_G(colour), M_COLOR_B(colour), M_COLOR_A(colour));
    }
    while (*text != '\0')
    {
        const u8 c = *text++;

        if (c == '\n')
        {
            if (!outlined && overlap_correction >= 0 && linestart)
            {
                *y += overlap_correction;
            }
            else
            {
                *y += lineheight;
            }
            pen = (f32) savedx;
            prev = 0;
            linestart = 1;
            continue;
        }
        if (!f10IsGlyph(f, c))
        {
            pen += f->space * scale;
            prev = 0;
            linestart = 0;
            continue;
        }
        {
            const F10Glyph *g = &f->g[c];
            const s32 drawY = *y + yOffset;

            pen += (f10Kern(f, prev, c) - (f32) text_spacing) * scale;
            if (text_orientation || (pen > 0.0f && pen <= (f32) viGetX() && drawY + f->T <= viGetY()))
            {
                gdl = f10Load1(gdl, f, g);
                if (outlined)
                {
                    static const s8 o[8][2] = { { -3, -3 }, { -3, 0 }, { -3, 3 }, { 0, -3 }, { 0, 3 }, { 3, -3 }, { 3, 0 }, { 3, 3 } };
                    s32 k;

                    gDPSetPrimColor(gdl++, 0, 0, M_COLOR_R(colour2), M_COLOR_G(colour2), M_COLOR_B(colour2),
                                    M_COLOR_A(colour2));
                    for (k = 0; k < 8; k++)
                    {
                        gdl = f10Quad(gdl, f, g, pen, drawY, savedx, savedy, width, height, scale, 1, o[k][0], o[k][1]);
                    }
                    gDPSetPrimColor(gdl++, 0, 0, M_COLOR_R(colour), M_COLOR_G(colour), M_COLOR_B(colour),
                                    M_COLOR_A(colour));
                }
                gdl = f10Quad(gdl, f, g, pen, drawY, savedx, savedy, width, height, scale, outlined, 0, 0);
            }
            pen += g->adv * scale;
            prev = c;
            linestart = 0;
        }
    }
    *x = (s32) ceilf(pen - 0.01f);
    PORT_TEXT_GLYPHS(gdl, 0);
    return gdl;
}

/* textMeasure: widest line (rounded up) and lines * lineheight */
void portFont10Measure(s32 *textheight, s32 *textwidth, const char *text0, s32 slot, s32 lineheight)
{
    const F10Font *f = &sF[slot];
    const u8 *text = (const u8 *) portTrText(text0);
    const f32 scale = portTextScaleGet();
    f32 w = 0.0f, longest = 0.0f;
    s32 prev = 0, h = 0;

    while (*text != '\0')
    {
        const u8 c = *text++;

        if (c == '\n')
        {
            if (w > longest)
            {
                longest = w;
            }
            w = 0.0f;
            h += lineheight;
            prev = 0;
        }
        else if (!f10IsGlyph(f, c))
        {
            if (*text != '\n')
            {
                w += f->space * scale;
            }
            prev = 0;
        }
        else
        {
            w += (f10Kern(f, prev, c) - (f32) text_spacing + f->g[c].adv) * scale;
            prev = c;
        }
    }
    if (w > longest)
    {
        longest = w;
    }
    *textwidth = (s32) ceilf(longest - 0.01f);
    *textheight = scale != 1.0f ? (s32) (h * scale) : h;
}

static f32 f10WordWidth(const F10Font *f, const u8 *w, s32 n)
{
    f32 r = 0.0f;
    s32 prev = 0, i;

    for (i = 0; i < n; i++)
    {
        if (!f10IsGlyph(f, w[i]))
        {
            r += f->space;
            prev = 0;
            continue;
        }
        r += f10Kern(f, prev, w[i]) - (f32) text_spacing + f->g[w[i]].adv;
        prev = w[i];
    }
    return r * portTextScaleGet();
}

/* textWrap with the same rules (break at spaces, keep '\n', indent wrapped
 * lines by text_wordwrap spaces), but measured in this font, with single-byte
 * Latin-1 and no 32-byte word limit. dst is written like Rare's: the caller's
 * buffers are sized for the source plus a few breaks. */
void portFont10Wrap(s32 wrapwidth, const char *src0, char *dst0, s32 slot)
{
    const F10Font *f = &sF[slot];
    const u8 *src = (const u8 *) portTrText(src0);
    u8 *dst = (u8 *) dst0;
    const f32 sp = f->space * portTextScaleGet();
    f32 line = 0.0f;
    s32 i;

    for (;;)
    {
        const u8 *word = src;
        s32 n = 0;
        f32 ww;
        s32 fits;

        while (src[n] > ' ' || (src[n] >= 0x80))
        {
            n++;
        }
        if ((dst - (u8 *) dst0) + n + text_wordwrap + 3 > 2900)
        {   /* the callers' buffers are 3000 bytes: stop short, never past them */
            *dst = '\0';
            return;
        }
        ww = f10WordWidth(f, word, n);
        src += n;
        line += ww;
        fits = line <= (f32) wrapwidth + 0.01f || line == ww;
        if (!fits)
        {
            *dst++ = '\n';
            for (i = 0; i < text_wordwrap; i++)
            {
                *dst++ = ' ';
            }
            line = text_wordwrap * sp + ww;
        }
        memcpy(dst, word, (size_t) n);
        dst += n;
        if (*src == '\0')
        {
            *dst = '\0';
            return;
        }
        if (*src == '\n')
        {
            *dst++ = '\n';
            line = 0.0f;
        }
        else
        {
            *dst++ = ' ';
            line += sp;
        }
        src++;
    }
}

/* upload hook (gfx_pc ge_upload): the K-times cell for one of our 1x cells */
int portFont10Hd(const void *addr, unsigned w, unsigned h, const unsigned char **out, unsigned *ow, unsigned *oh)
{
    s32 s, c;

    if (addr == NULL)
    {
        return 0;
    }
    for (s = 0; s < 2; s++)
    {
        F10Font *f = &sF[s];

        if (f->state != 1 || h != (unsigned) f->H)
        {
            continue;
        }
        for (c = 0x21; c < 256; c++)
        {
            F10Glyph *g = &f->g[c];

            if (g->lo != addr)
            {
                continue;
            }
            if (w != g->stride)
            {
                return 0;
            }
            if (g->hd == NULL)
            {
                const size_t px = (size_t) g->stride * f->K * f->H * f->K;
                size_t p;

                g->hd = (u8 *) malloc(px * 4);
                if (g->hd == NULL)
                {
                    return 0;
                }
                for (p = 0; p < px; p++)
                {
                    g->hd[p * 4 + 0] = g->hd[p * 4 + 1] = g->hd[p * 4 + 2] = g->hd[p * 4 + 3] = g->hd8[p];
                }
            }
            *out = g->hd;
            *ow = (unsigned) g->stride * (unsigned) f->K;
            *oh = (unsigned) f->H * (unsigned) f->K;
            return 1;
        }
    }
    return 0;
}
