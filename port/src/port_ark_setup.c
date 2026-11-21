/* Arkhangelsk v0.3: the FULL setup (default) = Dam + Facility + Runway with their stock guards, AI lists, paths,
 * objects, doors, keys and objectives, built from ops (port_ark_setup3.h, port/tools/arkhangelsk/arksetup3.py:
 * literal blocks + spliced copies of the stock records, every splice checking its stock bytes). Any mismatch ->
 * the walkthrough setup below (fail closed), as does GE_ARK_WALKTHROUGH=1.
 *
 * Arkhangelsk v0.1 (walkthrough): ONE setup for the stacked level, built at LevelBegin from the stock Dam,
 * Facility and Runway setups (+ Train's floor hatch with its bolts) - raw N64 bytes straight from the ROM,
 * each checked by FNV - into a fresh image in the ROM layout, then converted by the genuine
 * romfileSetupConvert and handed to proplvreset2 instead of Dam's own file.
 *
 * Walkthrough = geometry only: pads (Facility / Runway through the stack transforms, stan names renamed to
 * the re-ided tiles), bound pads, doors (keyflags 0, lock links dropped = all unlocked), props, glass,
 * monitors, gas tanks, alarms, the aircraft; NO guards, AI lists, paths, objectives, collectables, briefing
 * objectives or radio. Intro = Dam's (spawn, swirl, start loadout) + the watch laser with 300 rounds.
 * Recipe: port/tools/arkhangelsk/arksetup.py -> port_ark_setup.h (it builds the same image for the FNV,
 * compared as a warning: x87 vs SSE float rounding); any bad source: fail closed (stock Dam). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
extern double sqrt(double);   /* include/math.h (port stub) declares only the float forms */
extern void *memset(void *, int, size_t);
extern char *strcpy(char *, const char *); extern char *strncpy(char *, const char *, size_t); extern int strcmp(const char *, const char *);
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "port_ark_geo.h"
#include "port_ark_setup.h"
#define ARKS3_TABLES
#include "port_ark_setup3.h"
extern int memcmp(const void *, const void *, size_t);   /* the port string.h stub has no memcmp */

extern void *_fileNameLoadToBank(char *filename, s32 loadMethod, s32 size, u8 bank);
extern void *portAllocHigh(u32 size);
extern s32 romfileSetupConvert(u8 *data, u32 size, const char *name, const u8 *compiled);
extern s32 fileGetIndex(u8 *resname);
extern s32 romdataFileServed(s32 index);
extern s32 g_romdataSkipPreprocess;
extern s32 portArkSelected(void);

#define ARK "ge: ark setup"
static s32 slen(const char *a) { s32 n = 0; while (a[n]) n++; return n; }
static u32 be(const u8 *p) { return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3]; }
static void pbe(u8 *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static double bef(const u8 *p) { u32 v = be(p); f32 f; memcpy(&f, &v, 4); return f; }
static void pbef(u8 *p, double d) { f32 f = (f32)d; u32 v; memcpy(&v, &f, 4); pbe(p, v); }
static u32 fnv(const u8 *p, u32 n) { u32 h = 0x811c9dc5u; while (n--) h = (h ^ *p++) * 0x01000193u; return h; }

static const u8 *sSrc[4];
static const u32 kLen[4] = { ARKS_D_LEN, ARKS_F_LEN, ARKS_R_LEN, ARKS_T_LEN }, kFnv[4] = { ARKS_D_FNV, ARKS_F_FNV, ARKS_R_FNV, ARKS_T_FNV };
static u8 *s_img; static u32 s_len, s_cap; static s32 s_ready, bad_;
#define CAP ((ARKS3_M_LEN > ARKS_M_LEN ? ARKS3_M_LEN : ARKS_M_LEN) + 8192)
s32 portArkFullWanted(void);
static s32 s_full;   /* 1 = the v0.3 full setup (guards, AI, objectives, doors); 0 = the walkthrough */
static void put(const void *p, u32 n) { if (s_len + n > s_cap) { bad_ = 1; return; } memcpy(s_img + s_len, p, n); s_len += n; }

/* string fixups: (image offset, name) - strings are pooled at the end */
#define MAXFIX 1200
static struct { u32 at; char s[16]; } s_fix[MAXFIX]; static s32 s_nfix;
static void arkRename(s32 lv, const char *in, char *out)
{
    char *e; long n;
    if (lv == 3) { strcpy(out, ARKS_PLATE_NAME); return; }
    if (lv == 0 || in[0] != 'p' || (n = strtol(in + 1, &e, 10), e == in + 1) || e[0] < 'a' || e[0] > 'z' || slen(e) > 2)
    { strncpy(out, in, 15); out[15] = 0; return; }
    sprintf(out, "q%ld%s", n + (lv == 2 ? 16384 : 0), e);
}
static void padRec(s32 lv, const u8 *D, u32 o, s32 bound)
{
    u8 r[68]; double p[3] = { bef(D + o), bef(D + o + 4), bef(D + o + 8) }, q[3];
    const double sc = lv == 1 ? ARK_FA : lv == 2 ? ARK_FR : ARK_TRA_S;
    u32 n = bound ? 68 : 44, so = be(D + o + 36);
    if (lv == 0) memcpy(r, D + o, n);
    else {
        if (lv == 1) { q[0] = ARK_AX + ARK_FA * (p[0] - ARK_FSX); q[1] = ARK_FY + ARK_FA * p[1]; q[2] = ARK_AZ + ARK_FA * (p[2] - ARK_FSZ); }
        else if (lv == 2) { q[0] = ARK_DX + ARK_FR * (p[0] - ARK_ROX); q[1] = ARK_DY + ARK_FR * (p[1] - ARK_ROY); q[2] = ARK_DZ + ARK_FR * (p[2] - ARK_ROZ); }
        else { q[0] = (double)ARK_PLAT_X + ARK_TRA_SX * (p[0] - ARK_TRA_CX); q[1] = (double)ARK_PT + ARK_HATCH_LIFT + ARK_TRA_SY * (p[1] - ARK_TRA_CY); q[2] = (double)ARK_PLAT_Z + ARK_TRA_SZ * (p[2] - ARK_TRA_CZ); }
        for (s32 k = 0; k < 3; k++) pbef(r + 4 * k, q[k]);
        for (s32 v = 0; v < 2; v++) {
            double a = bef(D + o + 12 + 12 * v), b = bef(D + o + 16 + 12 * v), c = bef(D + o + 20 + 12 * v);
            pbef(r + 12 + 12 * v, a); pbef(r + 16 + 12 * v, b); pbef(r + 20 + 12 * v, c);
        }
        if (bound == 2 && lv == 3) {   /* v0.2.8: per-axis plate scale (the hatch only; bolts keep their uniform shape) (hole = F13 well); bbox axes = side (up x look), up, look */
            double up[3], lk[3], sd[3], f[3], S[3] = { ARK_TRA_SX, ARK_TRA_SY, ARK_TRA_SZ };
            for (s32 k = 0; k < 3; k++) { up[k] = bef(D + o + 12 + 4 * k); lk[k] = bef(D + o + 24 + 4 * k); }
            sd[0] = up[1] * lk[2] - up[2] * lk[1]; sd[1] = up[2] * lk[0] - up[0] * lk[2]; sd[2] = up[0] * lk[1] - up[1] * lk[0];
            for (s32 a = 0; a < 3; a++) { const double *ax = a == 0 ? sd : a == 1 ? up : lk; double q2 = 0;
                for (s32 k = 0; k < 3; k++) q2 += (ax[k] * S[k]) * (ax[k] * S[k]);
                f[a] = sqrt(q2); }
            for (s32 i = 0; i < 6; i++) pbef(r + 44 + 4 * i, bef(D + o + 44 + 4 * i) * f[i / 2]);
        } else if (bound) for (s32 i = 0; i < 6; i++) pbef(r + 44 + 4 * i, bef(D + o + 44 + 4 * i) * sc);
    }
    pbe(r + 36, 0); pbe(r + 40, 0);
    if (s_nfix >= MAXFIX || so >= kLen[lv]) { bad_ = 2; return; }
    s_fix[s_nfix].at = s_len + 36; arkRename(lv, (const char *)D + so, s_fix[s_nfix].s); s_nfix++;
    put(r, n);
}
static s32 countRecs(const u8 *D, u32 len, u32 o, u32 sz)
{
    s32 n = 0;
    for (; o + sz <= len && be(D + o + 36); o += sz) n++;
    return n;
}
static s32 build(void)
{
    static const u8 z[68];
    static const s32 np[3] = { ARKS_NP_D, ARKS_NP_F, ARKS_NP_R }, nb[3] = { ARKS_NB_D, ARKS_NB_F, ARKS_NB_R };
    u32 h[10] = { 0 }, intro0, introEnd;
    s32 lv, k;
    s_len = 0; s_nfix = 0; bad_ = 0;
    put(z, 40);
    for (lv = 0; lv < 3; lv++) {     /* the recipe's counts must match the files */
        const u8 *D = sSrc[lv];
        if (countRecs(D, kLen[lv], be(D + 24), 44) != np[lv] || countRecs(D, kLen[lv], be(D + 28), 68) != nb[lv]) { bad_ = 3; return 0; }
    }
    h[6] = s_len;
    for (lv = 0; lv < 3; lv++) for (k = 0; k < np[lv]; k++) padRec(lv, sSrc[lv], be(sSrc[lv] + 24) + 44 * k, 0);
    put(z, 44);
    h[7] = s_len;
    for (lv = 0; lv < 3; lv++) for (k = 0; k < nb[lv]; k++) padRec(lv, sSrc[lv], be(sSrc[lv] + 28) + 68 * k, 1);
    for (k = 0; k < (s32)(sizeof kArksTBpad / sizeof kArksTBpad[0]); k++) padRec(3, sSrc[3], be(sSrc[3] + 28) + 68 * kArksTBpad[k], k == 0 ? 2 : 1);
    put(z, 68);
    { u8 w[16]; pbe(w, 0xffffffffu); memset(w + 4, 0, 12); h[0] = s_len; put(w, 16); }
    h[1] = s_len; put(z, 12);
    h[4] = s_len; put(z, 8);
    h[5] = s_len; put(z, 8);
    h[3] = s_len;
    for (k = 0; k < ARKS_NPD; k++) {
        const ArksPd *E = &kArksPd[k]; u32 at = s_len;
        if (E->off + 4u * E->words > kLen[E->src]) { bad_ = 4; return 0; }
        put(sSrc[E->src] + E->off, 4u * E->words);
        if (bad_) return 0;
        for (s32 i = 0; i < E->np; i++) pbe(s_img + at + 4 * kArksPatch[E->p0 + i].w, kArksPatch[E->p0 + i].v);
    }
    { u8 w[4]; pbe(w, 48); put(w, 4); }
    /* intro: Dam's minus its END, + the Piton Gun (Grapple Laser, item 36) and a full charge (AMMO_PITON 18, 1000), END.
     * v0.2.11: was the watch laser (23) + 300 (AMMO_WATCH_LASER 24); the plate bolts take the Piton Gun / watch laser */
    {
        static const u8 kInWords[10] = { 3,4,4,8,2,2,10,3,2,1 };
        const u8 *D = sSrc[0]; u32 o;
        intro0 = be(D + 8);
        for (o = intro0; o + 4 <= kLen[0]; ) { u8 t = D[o + 3]; if (t > 9) { bad_ = 5; return 0; } if (t == 9) break; o += 4 * kInWords[t]; }
        introEnd = o;
        h[2] = s_len; put(D + intro0, introEnd - intro0);
        { u8 w[36]; pbe(w, 1); pbe(w + 4, 36); pbe(w + 8, 0xffffffffu); pbe(w + 12, 0);
          pbe(w + 16, 2); pbe(w + 20, 18); pbe(w + 24, 1000); pbe(w + 28, 0); pbe(w + 32, 9); put(w, 36); }
    }
    /* pooled strings, first use order */
    for (k = 0; k < s_nfix; k++) {
        s32 j; u32 so = 0;
        for (j = 0; j < k; j++) if (!strcmp(s_fix[j].s, s_fix[k].s)) { so = be(s_img + s_fix[j].at); break; }
        if (j == k) { so = s_len; put(s_fix[k].s, (u32)slen(s_fix[k].s) + 1); }
        if (bad_) return 0;
        pbe(s_img + s_fix[k].at, so);
    }
    while (s_len & 3) { u8 c = 0; put(&c, 1); }
    for (k = 0; k < 10; k++) pbe(s_img + 4 * k, h[k]);
    return !bad_;
}

/* v0.3: the records the walkthrough build adds to Dam's intro for the laser plate (the "plate tool": its item + ammo)
 * - taken from the walkthrough image just built, so the full setup gets the very same tool (one definition) */
static u8 s_tool[64]; static u32 s_ntool;
static s32 grabTool(void)
{
    static const u8 kW[10] = { 3,4,4,8,2,2,10,3,2,1 };
    const u8 *D = sSrc[0]; u32 o = be(D + 8), w = be(s_img + 8); s32 n = 0;
    s_ntool = 0;
    while (o + 4 <= kLen[0] && D[o + 3] != 9) { if (D[o + 3] > 9) return 0; o += 4 * kW[D[o + 3]]; n++; }   /* Dam's own intro records */
    while (n-- > 0) { if (w + 4 > s_len || s_img[w + 3] > 9) return 0; w += 4 * kW[s_img[w + 3]]; }
    for (o = w; o + 4 <= s_len && s_img[o + 3] != 9; o += 4 * kW[s_img[o + 3]]) if (s_img[o + 3] > 9) return 0;
    if (o + 4 > s_len || o - w > sizeof s_tool) return 0;
    memcpy(s_tool, s_img + w, o - w); s_ntool = o - w;
    return s_ntool > 0;
}
/* v0.3: the full merged setup = ops on the stock setups (port_ark_setup3.h, arksetup3.py): literal blocks,
 * spliced copies (every splice checks its old bytes), the pads / bound pads (padRec, as the walkthrough) and the
 * pooled pad names. Same layout as the tool's image; any mismatch fails closed (-> the walkthrough). */
static s32 build3(void)
{
    static const s32 np[3] = { ARKS_NP_D, ARKS_NP_F, ARKS_NP_R }, nb[3] = { ARKS_NB_D, ARKS_NB_F, ARKS_NB_R };
    s32 lv, k, sp = 0;
    s_len = 0; s_nfix = 0; bad_ = 0;
    for (lv = 0; lv < 3; lv++) {
        const u8 *D = sSrc[lv];
        if (countRecs(D, kLen[lv], be(D + 24), 44) != np[lv] || countRecs(D, kLen[lv], be(D + 28), 68) != nb[lv]) { bad_ = 13; return 0; }
    }
    for (k = 0; k < ARKS3_NSPLICE; k++) {   /* splices: sorted, inside their source, old bytes = the stock bytes */
        const Arks3Splice *S = &kArks3Splice[k];
        if (S->src > 3 || S->off + S->olen > kLen[S->src] || S->data + S->olen + S->nlen > ARKS3_BLOB
            || memcmp(sSrc[S->src] + S->off, kArks3Blob + S->data, S->olen)) { printf(ARK ": splice %d (src %d off %u) does not match\n", k, S->src, S->off); bad_ = 14; return 0; }
        if (k && kArks3Splice[k - 1].src == S->src && kArks3Splice[k - 1].off + kArks3Splice[k - 1].olen > S->off) { bad_ = 15; return 0; }
    }
    for (k = 0; k < ARKS3_NOPS && !bad_; k++) {
        const Arks3Op *O = &kArks3Op[k];
        switch (O->kind) {
        case 0: {
            const u8 *D = sSrc[O->src]; u32 o = O->a;
            if (O->src > 3 || O->a > O->b || O->b > kLen[O->src]) { bad_ = 16; return 0; }
            for (sp = 0; sp < ARKS3_NSPLICE && (kArks3Splice[sp].src < O->src || (kArks3Splice[sp].src == O->src && kArks3Splice[sp].off < O->a)); sp++) ;
            for (; sp < ARKS3_NSPLICE && kArks3Splice[sp].src == O->src && kArks3Splice[sp].off < O->b; sp++) {
                const Arks3Splice *S = &kArks3Splice[sp];
                if (S->off + S->olen > O->b) { bad_ = 17; return 0; }
                put(D + o, S->off - o); put(kArks3Blob + S->data + S->olen, S->nlen); o = S->off + S->olen;
            }
            put(D + o, O->b - o);
            break; }
        case 1: if (O->a + O->b > ARKS3_BLOB) { bad_ = 18; return 0; } put(kArks3Blob + O->a, O->b); break;
        case 2: for (lv = 0; lv < 3; lv++) for (s32 i = 0; i < np[lv]; i++) padRec(lv, sSrc[lv], be(sSrc[lv] + 24) + 44 * i, 0); break;
        case 3:
            for (lv = 0; lv < 3; lv++) for (s32 i = 0; i < nb[lv]; i++) padRec(lv, sSrc[lv], be(sSrc[lv] + 28) + 68 * i, 1);
            for (s32 i = 0; i < (s32)(sizeof kArksTBpad / sizeof kArksTBpad[0]); i++) padRec(3, sSrc[3], be(sSrc[3] + 28) + 68 * kArksTBpad[i], i == 0 ? 2 : 1);
            break;
        case 4:
            for (s32 i = 0; i < s_nfix; i++) {
                s32 j; u32 so = 0;
                for (j = 0; j < i; j++) if (!strcmp(s_fix[j].s, s_fix[i].s)) { so = be(s_img + s_fix[j].at); break; }
                if (j == i) { so = s_len; put(s_fix[i].s, (u32)slen(s_fix[i].s) + 1); }
                if (bad_) return 0;
                pbe(s_img + s_fix[i].at, so);
            }
            break;
        case 5:   /* the walkthrough's plate tool records (grabTool), zeroed here; filled in after the FNV check */
            if (O->a != s_len || O->b != s_ntool || O->b > sizeof s_tool) { printf(ARK ": plate tool records %u bytes, the full setup has room for %u\n", s_ntool, O->b); bad_ = 20; return 0; }
            { static const u8 z[64]; put(z, O->b); }
            break;
        default: bad_ = 19; return 0;
        }
    }
    return !bad_;
}

static const u8 *loadRaw(s32 i)
{
    const char *name = kArksName[i];
    s32 idx = fileGetIndex((u8 *)name);
    u8 *p;
    if (idx < 0 || !romdataFileServed(idx)) { printf(ARK ": %s not ROM-served\n", name); return NULL; }
    g_romdataSkipPreprocess = 1;
    p = _fileNameLoadToBank((char *)name, 1 /* FILELOADMETHOD_DEFAULT */, 256, 4 /* MEMPOOL_STAGE */);
    g_romdataSkipPreprocess = 0;
    if (!p || fnv(p, kLen[i]) != kFnv[i]) { printf(ARK ": %s fnv %08x, want %08x\n", name, p ? fnv(p, kLen[i]) : 0, kFnv[i]); return NULL; }
    return p;
}

/* LevelBegin (port_ark.c): 1 = a setup is ready - the v0.3 full one, or (fail closed / GE_ARK_WALKTHROUGH=1)
 * the v0.2 walkthrough one */
s32 portArkSetupBuild(void)
{
    u32 f;
    s_ready = 0; s_full = 0;
    for (s32 i = 0; i < 4; i++) if (!(sSrc[i] = loadRaw(i))) return 0;
    if (s_cap < CAP) { u8 *b = portAllocHigh(CAP); if (!b) return 0; s_img = b; s_cap = CAP; }
    if (portArkFullWanted()) {
        if (!build() || !grabTool()) printf(ARK ": no plate tool records from the walkthrough build (%d) - walkthrough instead\n", bad_);
        else if (!build3()) printf(ARK ": full setup build failed (%d) - walkthrough instead\n", bad_);
        else if (s_len != ARKS3_M_LEN) printf(ARK ": full setup %u bytes, want %u - walkthrough instead\n", s_len, ARKS3_M_LEN);
        else {
            f = fnv(s_img, s_len);
            if (f != ARKS3_M_FNV) printf(ARK ": WARNING full image fnv %08x, tool %08x (float rounding?)\n", f, ARKS3_M_FNV);
            memcpy(s_img + ARKS3_TOOL_AT, s_tool, s_ntool);   /* the plate tool records (FNV taken with them zeroed) */
            if (getenv("GE_ARK_DUMP")) { FILE *fp = fopen(getenv("GE_ARK_DUMP"), "wb"); if (fp) { fwrite(s_img, 1, s_len, fp); fclose(fp); } }
            if (!romfileSetupConvert(s_img, s_len, "Arkhangelsk setup", NULL)) printf(ARK ": full setup conversion failed - walkthrough instead\n");
            else {
                s_ready = 1; s_full = 1;
                printf(ARK ": full setup ready: %u bytes fnv %08x, %d propdefs, %d pads, %d bound pads, %d objectives\n", s_len, f, ARKS3_NPD, ARKS_NPAD, ARKS_NBPAD, ARKS3_NOBJ);
                return 1;
            }
        }
    }
    if (!build()) { printf(ARK ": build failed (%d)\n", bad_); return 0; }
    f = fnv(s_img, s_len);
    if (s_len != ARKS_M_LEN) { printf(ARK ": %u bytes, want %u\n", s_len, ARKS_M_LEN); return 0; }
    if (f != ARKS_M_FNV) printf(ARK ": WARNING image fnv %08x, tool %08x (float rounding?)\n", f, ARKS_M_FNV);
    if (getenv("GE_ARK_DUMP")) { FILE *fp = fopen(getenv("GE_ARK_DUMP"), "wb"); if (fp) { fwrite(s_img, 1, s_len, fp); fclose(fp); } }
    if (!romfileSetupConvert(s_img, s_len, "Arkhangelsk setup", NULL)) { printf(ARK ": conversion failed\n"); return 0; }
    s_ready = 1;
    printf(ARK ": walkthrough setup ready: %u bytes fnv %08x, %d propdefs, %d pads, %d bound pads\n", s_len, f, ARKS_NPD, ARKS_NPAD, ARKS_NBPAD);
    return 1;
}
/* 1 = the full setup is wanted (the default; GE_ARK_WALKTHROUGH=1 = the v0.2 walkthrough) - for the briefing */
s32 portArkFullWanted(void) { const char *w = getenv("GE_ARK_WALKTHROUGH"); return !(w && w[0] == '1'); }
/* the Facility / Runway text banks: loaded with the full setup (prop.c), cleared at the level's end (lv.c) */
static s32 s_banks;
extern void langLoadToAddr(u32 id); extern void langClearBank(s32 textBank);
void portArkLangLoad(void) { if (!s_full) return; langLoadToAddr(LARK); langLoadToAddr(LRUN); s_banks = 1; }
void portArkLangClear(void) { if (!s_banks) return; langClearBank(LARK); langClearBank(LRUN); s_banks = 0; }
/* 1 = the level runs the v0.3 full setup (valid from LevelBegin on) */
s32 portArkFull(void) { return s_full; }
/* Extra chr slots on top of the stock "setup guard count + 10" when the full
 * setup is in. The ending spawns Ourumov, 20 new guards and 2 gallery soldiers
 * in addition to Facility's own runtime spawns. The same count is added to the
 * spare body-model and prop-model pools (initunk_005520.c) so a spawn can still
 * allocate a model after the level has finished loading. 64 is headroom, not a
 * cap on the level: the arrays that walk guards use g_NumChrSlots. */
s32 portArkChrPoolExtra(void) { return s_full ? 64 : 0; }
u8 *portArkSetupFile(s32 stage)
{
    if (stage != LEVELID_DAM || !s_ready || !portArkSelected()) return NULL;
    s_ready = 0;
    return s_img;
}
s32 portArkSetupReady(void) { return s_ready; }
/* v0.3: after the props are set up - every tag in the game's tag list lies inside the image and its object too */
void portArkSetupTagCheck(void)
{
    extern u32 *ptr_last_tag_entry_type16;
    const u8 *t = (const u8 *)ptr_last_tag_entry_type16; s32 n = 0, bad = 0;
    if (!s_full) return;
    while (t && n < 4000) {
        u32 nx; const u8 *o;
        if (t < s_img || t + 16 > s_img + s_len) { printf(ARK ": tag list: entry %d at %p outside the image\n", n, (void *)t); bad++; break; }
        memcpy(&nx, t + 8, 4); memcpy(&o, t + 12, 4);
        if (getenv("GE_ARK_TAGDUMP")) printf(ARK ": tag %d at +%u id %u off %d next %08x obj %p\n", n, (u32)(t - s_img), *(const u16 *)(t + 4), *(const s16 *)(t + 6), nx, (const void *)o);
        if (o && (o < s_img || o >= s_img + s_len)) { printf(ARK ": tag %d (id %u): object %p outside the image\n", n, *(const u16 *)(t + 4), (const void *)o); bad++; }
        t = (const u8 *)(uintptr_t)nx; n++;
    }
    printf(ARK ": tag list: %d tags, %d bad\n", n, bad);
}
/* v0.3: the item ids of the plate tool records the full setup got from the walkthrough build (for arkcheck) */
s32 portArkStartTools(s32 *items, s32 max)
{
    static const u8 kW[10] = { 3,4,4,8,2,2,10,3,2,1 };
    s32 n = 0;
    for (u32 o = 0; o + 8 <= s_ntool && s_tool[o + 3] <= 9; o += 4 * kW[s_tool[o + 3]])
        if (s_tool[o + 3] == 1 && n < max) items[n++] = (s32)be(s_tool + o + 4);
    return n;
}
