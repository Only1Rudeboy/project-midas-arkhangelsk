/* SurBunk native (P3): ONE setup for the one level - Surface 1's setup with Bunker 1's appended.
 *
 * Built once per level load from the two stock setup files (raw N64 bytes, checked by FNV) into a single
 * setup image in the ROM layout, then converted by the genuine romfileSetupConvert and handed to
 * proplvreset2 instead of Surface's own file. Everything after that is the stock setup pipeline.
 *
 * Layout: Surface's file is copied whole (its arrays, strings and AI lists stay where they are), the new
 * sections follow: pads (Surface, Bunker through T or - tunnel / outside rooms 2-4, 30 - through the
 * entrance fit E, 2 connector pads), bound pads, waypoints / groups / paths (Bunker +offsets, connector
 * links), AI entries (Bunker's lists copied behind), propdefs (Surface + Bunker), intro (Surface + Bunker's
 * gadgets), strings, arrays. Every semantic edit (chr / tag / pad / AI id / path / objective / stage flag /
 * key remaps, the exit at the helipad, door 185) is a splice from port/tools/surbunk/sbsetup.py with the
 * old bytes checked; the final image's FNV must equal the tool's (sbsetupverify.py: 0 dangling refs).
 * Any mismatch: fail closed (the caller keeps the v4 SurBunk path). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern void *memset(void *, int, size_t);
extern int memcmp(const void *, const void *, size_t);
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "port_surbunk_setup.h"

extern void *_fileNameLoadToBank(char *filename, s32 loadMethod, s32 size, u8 bank);
extern void *portAllocHigh(u32 size);
extern s32 romfileSetupConvert(u8 *data, u32 size, const char *name, const u8 *compiled);
extern s32 fileGetIndex(u8 *resname);
extern s32 romdataFileServed(s32 index);
extern s32 g_romdataSkipPreprocess;

#define SB "surbunk"
static const char kSetS[] = "UsetupsevxZ", kSetB[] = "UsetupsevbunkerZ";
static u8 *s_img; static u32 s_cap, s_len; static s32 s_ready;
static const u8 *sS, *sB;

static u32 be(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static void pbe(u8 *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static f32 bef(const u8 *p) { u32 v = be(p); f32 f; memcpy(&f, &v, 4); return f; }
static void pbef(u8 *p, f32 f) { u32 v; memcpy(&v, &f, 4); pbe(p, v); }
static u32 fnv(const u8 *p, u32 n) { u32 h = 0x811c9dc5u; while (n--) h = (h ^ *p++) * 0x01000193u; return h; }

static u32 o_;           /* write cursor */
static s32 bad_;
static void put(const void *src, u32 n) { if (o_ + n > s_cap) { bad_ = 1; return; } memcpy(s_img + o_, src, n); o_ += n; }
static void al4(void) { while (o_ & 3) { if (o_ >= s_cap) { bad_ = 1; return; } s_img[o_++] = 0; } }
static void put32(u32 v) { u8 b[4]; pbe(b, v); put(b, 4); }

/* copy D[start, end) of file b (0 Surface, 1 Bunker) applying its splices; an insert at start counts */
static void copySpliced(const u8 *D, s32 b, u32 start, u32 end)
{
    u32 o = start;
    for (u32 i = 0; i < sizeof kSbsSplice / sizeof kSbsSplice[0]; i++)
    {
        u32 so = kSbsSplice[i].off;
        if (kSbsSplice[i].b != b || !((so >= start && so < end) || (so == start && kSbsSplice[i].olen == 0))) continue;
        if (so < o) { bad_ = 2; return; }
        put(D + o, so - o);
        if (memcmp(D + so, kSbsBlob + kSbsSplice[i].data, kSbsSplice[i].olen)) { printf(SB ": setup edit at %s+%u: stock bytes differ\n", b ? kSetB : kSetS, so); bad_ = 3; return; }
        put(kSbsBlob + kSbsSplice[i].data + kSbsSplice[i].olen, kSbsSplice[i].nlen);
        o = so + kSbsSplice[i].olen;
    }
    put(D + o, end - o);
}

/* section walkers on the raw files */
struct sec { u32 hdr[10]; u32 padsEnd, bpadsEnd, wpEnd, wgEnd, pathsEnd, aiEnd, pdEnd, introEnd; s32 nP, nBP, nW, nG, nPa, nAi; };
enum { H_WP, H_WG, H_INTRO, H_PD, H_PATHS, H_AI, H_PADS, H_BPADS };
extern s32 sizepropdef(PropDefHeaderRecord *pdef);
static const u8 kPdWords[49] = { 1,64,2,32,33,32,59,33,34,7,64,149,32,54,3,1,1,32,3,4,45,34,4,4,1,2,2,2,2,2,4,1,4,5,1,4,32,10,4,44,45,1,32,32,5,56,7,37,1 };
static const u8 kInWords[10] = { 3,4,4,8,2,2,10,3,2,1 };
static s32 walk(const u8 *D, u32 len, struct sec *s)
{
    u32 o;
    for (s32 k = 0; k < 10; k++) s->hdr[k] = be(D + 4 * k);
    for (o = s->hdr[H_PADS], s->nP = 0; o + 44 <= len && be(D + o + 36); o += 44) s->nP++;
    s->padsEnd = o;
    for (o = s->hdr[H_BPADS], s->nBP = 0; o + 68 <= len && be(D + o + 36); o += 68) s->nBP++;
    s->bpadsEnd = o;
    for (o = s->hdr[H_WP], s->nW = 0; o + 16 <= len && (s32)be(D + o) >= 0; o += 16) s->nW++;
    s->wpEnd = o;
    for (o = s->hdr[H_WG], s->nG = 0; o + 12 <= len && be(D + o); o += 12) s->nG++;
    s->wgEnd = o;
    for (o = s->hdr[H_PATHS], s->nPa = 0; o + 8 <= len && be(D + o); o += 8) s->nPa++;
    s->pathsEnd = o;
    for (o = s->hdr[H_AI], s->nAi = 0; o + 8 <= len && be(D + o); o += 8) s->nAi++;
    s->aiEnd = o;
    for (o = s->hdr[H_PD]; o + 4 <= len; ) { u8 t = D[o + 3]; if (t > 48) return 0; o += 4 * kPdWords[t]; if (t == 48) break; }
    s->pdEnd = o;
    for (o = s->hdr[H_INTRO]; o + 4 <= len; ) { u8 t = D[o + 3]; if (t > 9) return 0; o += 4 * kInWords[t]; if (t == 9) break; }
    s->introEnd = o;
    return s->padsEnd < len && s->bpadsEnd < len && s->pdEnd <= len && s->introEnd <= len;
}

/* Bunker authored -> Surface authored: T (Bunker in place) and E (entrance-tunnel fit) */
static const double kSC = 0.45445713 / 0.53931433;
static const double kTUS[3] = { 0.048, -71.241, -442.341 }, kTUB[3] = { -0.048, 123.772, -881.917 }, kTUK = 1.023936;
static void mapPos(s32 e, const double b[3], f32 o[3], double dz)
{
    if (e) { o[0] = (f32)(kTUS[0] - (b[0] - kTUB[0]) / kTUK); o[1] = (f32)(kTUS[1] + (b[1] - kTUB[1]) / kTUK); o[2] = (f32)(kTUS[2] - (b[2] - kTUB[2]) / kTUK); }
    else { o[0] = (f32)(3100 - kSC * (b[0] + 748)); o[1] = (f32)(-451 + kSC * (b[1] - 590)); o[2] = (f32)(-2479 - kSC * (b[2] - 1250) + dz); }
}
static void padRec(const u8 *p, s32 e, s32 bound, double dz)
{
    u8 r[68];
    double b[3] = { bef(p), bef(p + 4), bef(p + 8) };
    f32 q[3];
    mapPos(e, b, q, e ? 0.0 : dz);
    for (s32 k = 0; k < 3; k++) pbef(r + 4 * k, q[k]);
    for (s32 v = 0; v < 2; v++)
    {
        pbef(r + 12 + 12 * v, -bef(p + 12 + 12 * v)); pbef(r + 16 + 12 * v, bef(p + 16 + 12 * v)); pbef(r + 20 + 12 * v, -bef(p + 20 + 12 * v));
    }
    memset(r + 36, 0, 8);
    if (bound) { double k = e ? 1.0 / kTUK : kSC; for (s32 i = 0; i < 6; i++) pbef(r + 44 + 4 * i, (f32)(bef(p + 44 + 4 * i) * k)); }
    put(r, bound ? 68 : 44);
}

/* arrays and strings patched in at the end */
#define MAXFIX 1024
static struct { u32 at; s32 kind; s32 a, b; } s_fix[MAXFIX];   /* kind 0: string (a = file, b = offset); 1: list (a = src file/-1 override, b = offset/index) */
static s32 s_nfix;
static void fix(u32 at, s32 kind, s32 a, s32 b) { if (s_nfix >= MAXFIX) { bad_ = 4; return; } s_fix[s_nfix].at = at; s_fix[s_nfix].kind = kind; s_fix[s_nfix].a = a; s_fix[s_nfix].b = b; s_nfix++; }
static const s16 *ovWp(s32 w) { for (u32 i = 0; i < sizeof kSbsWpOv / 2; i += 2 + kSbsWpOv[i + 1]) if (kSbsWpOv[i] == w) return &kSbsWpOv[i + 1]; return NULL; }
static const s16 *ovWg(s32 g) { for (u32 i = 0; i < sizeof kSbsWgOv / 2; ) { if (kSbsWgOv[i] == g) return &kSbsWgOv[i + 1]; i += 1 + 1 + kSbsWgOv[i + 1]; i += 1 + kSbsWgOv[i]; } return NULL; }

static s32 build(const u8 *DS, const u8 *DB)
{
    struct sec S, B;
    u32 hdr[10] = { 0 }, start, i;
    s32 k;
    if (!walk(DS, SBS_S_LEN, &S) || !walk(DB, SBS_B_LEN, &B)) return 0;
    if (B.nP != (s32)sizeof kSbsPadE || B.nBP != (s32)sizeof kSbsBPadE || B.nAi != (s32)(sizeof kSbsAiId / 2)) return 0;
    o_ = 0; bad_ = 0; s_nfix = 0;
    copySpliced(DS, 0, 0, SBS_S_LEN);
    if (o_ != SBS_S_LEN) return 0;
    al4();
    const u8 *base = s_img;                       /* the spliced Surface copy */
    /* pads */
    hdr[H_PADS] = o_; put(base + S.hdr[H_PADS], S.padsEnd - S.hdr[H_PADS]);
    for (k = 0; k < B.nP; k++) { fix(o_ + 36, 0, 1, be(DB + B.hdr[H_PADS] + 44 * k + 36)); padRec(DB + B.hdr[H_PADS] + 44 * k, kSbsPadE[k], 0, 0.0); }
    {
        const u8 *ref = DB + B.hdr[H_PADS] + 44 * SBS_XPAD_REF;
        for (k = 0; k < (s32)(sizeof kSbsXPad / sizeof kSbsXPad[0]); k++)
        {
            u8 r[44];
            for (s32 c = 0; c < 3; c++) pbef(r + 4 * c, kSbsXPad[k][c]);
            for (s32 v = 0; v < 2; v++) { pbef(r + 12 + 12 * v, -bef(ref + 12 + 12 * v)); pbef(r + 16 + 12 * v, bef(ref + 16 + 12 * v)); pbef(r + 20 + 12 * v, -bef(ref + 20 + 12 * v)); }
            memset(r + 36, 0, 8);
            fix(o_ + 36, 0, -1, 0); put(r, 44);
        }
    }
    put(base + S.padsEnd, 44);
    /* bound pads */
    hdr[H_BPADS] = o_; put(base + S.hdr[H_BPADS], S.bpadsEnd - S.hdr[H_BPADS]);
    for (k = 0; k < B.nBP; k++) { fix(o_ + 36, 0, 1, be(DB + B.hdr[H_BPADS] + 68 * k + 36)); padRec(DB + B.hdr[H_BPADS] + 68 * k, kSbsBPadE[k], 1, k < SBS_DOOR_NBPAD ? SBS_DOOR_DZ : 0.0); }   /* v2: the blast door onto the vestibule entrance */
    put(base + S.bpadsEnd, 68);
    /* waypoints */
    hdr[H_WP] = o_;
    for (k = 0; k < S.nW; k++) { if (ovWp(k)) fix(o_ + 4, 1, -1, k); put(base + S.hdr[H_WP] + 16 * k, 16); }
    for (k = 0; k < B.nW; k++)
    {
        const u8 *w = DB + B.hdr[H_WP] + 16 * k;
        s32 pad = (s32)be(w), m = S.nW + k;
        put32(pad >= 10000 ? (u32)(10000 + S.nBP + pad - 10000) : pad >= 9000 ? (u32)pad : (u32)(S.nP + pad));
        if (ovWp(m)) fix(o_, 1, -1, m); else fix(o_, 1, 1 | (S.nW << 8), be(w + 4));
        put32(0); put32(be(w + 8) + S.nG); put32(0);
    }
    for (k = 0; k < (s32)(sizeof kSbsXWp / sizeof kSbsXWp[0]); k++)
    {
        s32 m = (o_ - hdr[H_WP]) / 16;
        put32(kSbsXWp[k][0]); fix(o_, 1, -1, m); put32(0); put32(kSbsXWp[k][1]); put32(0);
    }
    put(base + S.wpEnd, 16);
    /* waypoint groups */
    hdr[H_WG] = o_;
    for (k = 0; k < S.nG; k++) { if (ovWg(k)) { fix(o_, 2, -1, k); fix(o_ + 4, 3, -1, k); } put(base + S.hdr[H_WG] + 12 * k, 12); }
    for (k = 0; k < B.nG; k++)
    {
        const u8 *g = DB + B.hdr[H_WG] + 12 * k;
        s32 m = S.nG + k;
        if (ovWg(m)) { fix(o_, 2, -1, m); fix(o_ + 4, 3, -1, m); }
        else { fix(o_, 1, 1 | (S.nG << 8), be(g)); fix(o_ + 4, 1, 1 | (S.nW << 8), be(g + 4)); }
        put32(0); put32(0); put32(0);
    }
    put(base + S.wgEnd, 12);
    /* paths */
    hdr[H_PATHS] = o_; put(base + S.hdr[H_PATHS], S.pathsEnd - S.hdr[H_PATHS]);
    for (k = 0; k < B.nPa; k++)
    {
        const u8 *p = DB + B.hdr[H_PATHS] + 8 * k;
        u8 r[8];
        fix(o_, 1, 1 | (S.nW << 8), be(p));
        memcpy(r, p, 8); memset(r, 0, 4); r[4] = (u8)(p[4] + SBS_PATH_OFS);
        put(r, 8);
    }
    put(base + S.pathsEnd, 8);
    /* AI lists */
    hdr[H_AI] = o_; put(base + S.hdr[H_AI], S.aiEnd - S.hdr[H_AI]);
    start = o_;
    for (k = 0; k < B.nAi; k++) { put32(0); put32(kSbsAiId[k]); }
    put(base + S.aiEnd, 8);
    for (k = 0; k < B.nAi; k++)
    {
        extern s32 chraiitemsize(u8 *AIList, s32 offset);
        u32 lo = be(DB + B.hdr[H_AI] + 8 * k), e = lo;
        for (i = 0; i < 4096 && e < SBS_B_LEN; i++) { u8 op = DB[e]; e += chraiitemsize((u8 *)DB, e); if (op == SBS_AI_ENDLIST) break; }
        if (i >= 4096 || e > SBS_B_LEN) return 0;
        pbe(s_img + start + 8 * k, o_);
        copySpliced(DB, 1, lo, e); al4();
    }
    /* propdefs */
    hdr[H_PD] = o_; put(base + S.hdr[H_PD], S.pdEnd - 4 - S.hdr[H_PD]);
    copySpliced(DB, 1, B.hdr[H_PD], B.pdEnd - 4);
    {   /* v2.1: the sentry gun (its pads: the extra pads behind Surface's + Bunker's) */
        u8 r[4 * 54]; u32 pb = (u32)(S.nP + B.nP);
        for (k = 0; k < 54; k++) pbe(r + 4 * k, kSbsXObj[k] + (k == 1 || k == 32 ? pb : 0u));
        put(r, sizeof r);
    }
    put(DB + B.pdEnd - 4, 4); al4();
    /* intro */
    hdr[H_INTRO] = o_; put(base + S.hdr[H_INTRO], S.introEnd - 4 - S.hdr[H_INTRO]);
    for (i = 0; i < sizeof kSbsIntro / sizeof kSbsIntro[0]; i++) { u8 t = DB[kSbsIntro[i] + 3]; if (t > 9) return 0; put(DB + kSbsIntro[i], 4 * kInWords[t]); }
    put(base + S.introEnd - 4, 4);
    /* strings and arrays */
    for (k = 0; k < s_nfix && !bad_; k++)
    {
        u32 at = s_fix[k].at;
        pbe(s_img + at, o_);
        if (s_fix[k].kind == 0)
        {
            if (s_fix[k].a < 0) { put("", 1); }
            else { const char *str = (const char *)DB + s_fix[k].b; u32 n = 0; while (n < 64 && str[n]) n++; if (n >= 64) return 0; put(str, n + 1); }
            al4();
        }
        else if (s_fix[k].a >= 0)
        {   /* copy a Bunker list, + offset */
            s32 add = s_fix[k].a >> 8;
            u32 so = (u32)s_fix[k].b;
            for (i = 0; i < 512 && so + 4 * i + 4 <= SBS_B_LEN && (s32)be(DB + so + 4 * i) >= 0; i++) put32(be(DB + so + 4 * i) + add);
            if (i >= 512) return 0;
            put32(0xffffffffu);
        }
        else
        {   /* override list */
            const s16 *L = s_fix[k].kind == 1 ? ovWp(s_fix[k].b) : ovWg(s_fix[k].b);
            if (!L) return 0;
            if (s_fix[k].kind == 3) L += 1 + L[0];
            for (i = 0; i < (u32)L[0]; i++) put32((u32)(s32)L[1 + i]);
            put32(0xffffffffu);
        }
    }
    for (k = 0; k < 10; k++) pbe(s_img + 4 * k, hdr[k]);
    s_len = o_;
    return !bad_;
}

static const u8 *loadRaw(const char *name, u32 len, u32 want)
{
    s32 idx = fileGetIndex((u8 *)name);
    u8 *p;
    if (idx < 0 || !romdataFileServed(idx)) { printf(SB ": setup %s not ROM-served\n", name); return NULL; }
    g_romdataSkipPreprocess = 1;
    p = _fileNameLoadToBank((char *)name, 1 /* FILELOADMETHOD_DEFAULT */, 256, 4 /* MEMPOOL_STAGE */);
    g_romdataSkipPreprocess = 0;
    if (!p || fnv(p, len) != want) { printf(SB ": setup %s fnv %08x, want %08x\n", name, p ? fnv(p, len) : 0, want); return NULL; }
    return p;
}

/* LevelBegin (port_surbunk.c): 1 = the merged setup is ready */
s32 portSurbunkSetupBuild(void)
{
    s_ready = 0;
    if (!(sS = loadRaw(kSetS, SBS_S_LEN, SBS_S_FNV)) || !(sB = loadRaw(kSetB, SBS_B_LEN, SBS_B_FNV))) return 0;
    if (s_cap < SBS_M_LEN + 4096) { u8 *b = portAllocHigh(SBS_M_LEN + 4096); if (!b) return 0; s_img = b; s_cap = SBS_M_LEN + 4096; }
    if (!build(sS, sB)) { printf(SB ": merged setup build failed (%d)\n", bad_); return 0; }
    if (s_len != SBS_M_LEN || fnv(s_img, s_len) != SBS_M_FNV) { printf(SB ": merged setup %u bytes fnv %08x, want %u / %08x\n", s_len, fnv(s_img, s_len), SBS_M_LEN, SBS_M_FNV); return 0; }
    if (getenv("GE_SBN_DUMP")) { FILE *f = fopen(getenv("GE_SBN_DUMP"), "wb"); if (f) { fwrite(s_img, 1, s_len, f); fclose(f); } }
    if (!romfileSetupConvert(s_img, s_len, "SurBunk merged setup", NULL)) { printf(SB ": merged setup conversion failed\n"); return 0; }
    s_ready = 1;
    printf(SB ": merged setup ready: %u bytes, fnv %08x ok (Surface + Bunker 1, %d edits)\n", s_len, SBS_M_FNV, (s32)(sizeof kSbsSplice / sizeof kSbsSplice[0]));
    return 1;
}
/* prop.c proplvreset2: the setup file to use (NULL = stock); one use per build */
u8 *portSurbunkSetupFile(s32 stage)
{
    extern s32 portSurbunkNativeLive(void);
    if (stage != LEVELID_SURFACE || !s_ready || !portSurbunkNativeLive()) return NULL;
    s_ready = 0;
    return s_img;
}

/* the test's pad room audit: Bunker pad i's stock room (-1 past the end), *e = 1 for the entrance fit E */
s32 portSurbunkPadRoom(s32 i, s32 bound, s32 *e)
{
    if (i < 0 || i >= (bound ? (s32)sizeof kSbsBPadRoom : (s32)sizeof kSbsPadRoom)) return -1;
    if (e) *e = bound ? kSbsBPadE[i] : kSbsPadE[i];
    return bound ? kSbsBPadRoom[i] : kSbsPadRoom[i];
}
s32 portSurbunkPadIndex(s32 i, s32 bound) { return i + (bound ? SBS_S_NBPAD : SBS_S_NPAD); }
/* the test's object audit: Bunker propdef i's stock room (0 = carried / inside / none, -1 past the end), merged index */
s32 portSurbunkPdRoom(s32 i) { return i < 0 || i >= (s32)sizeof kSbsPdRoom ? -1 : kSbsPdRoom[i]; }
s32 portSurbunkPdBase(void) { return SBS_S_NPD; }
