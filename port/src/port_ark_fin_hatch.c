/* Facility Finale package 1.2: square floor vent hatch in the middle of Facility room 60 (runtime 196) with the
 * vent shaft underneath. Runtime geometry with stock ROM textures (texSelect from the stage pool, nothing copied):
 *   - the opening is exactly the middle film tile of the corridor (FINALE_SPEC 1.1), flush with its grout;
 *   - lid: the stock Facility floor grille 240 (slats) on top, steel edges 673, underside 672;
 *     it lifts 5 auth (0.25 s), slides east by one tile (0.57 s) and settles flat on the next tile, like the
 *     Dam -> Facility plate (port_ark_rt.c HS_*); it stays there (the vent stays open for bonus 5.1);
 *   - shaft: the Facility entrance vent duct panels (671 X-braced panel on top, 672 below, 673 lip around the
 *     opening), vertex-shaded darker toward the bottom, down to the panelled shaft floor.
 * The BG floor of room 60 is drawn over the shaft unless something keeps it out: right before room 60's
 * primary list (bg.c hook portArkRoomPreDraw, BG projection, room matrix) the shaft is drawn first and then an
 * invisible quad at floor level writes depth only, so the floor triangles inside the opening fail the depth test
 * (GL_LESS) and the shaft shows through - no void, no skybox. Chrs in the room are drawn before this (prop pass
 * 0), so Alec inside the shaft stays visible. The lid / lip sit a hair above the floor (no z-fight).
 * The hatch has no collision (Bond and Alec walk over it; nothing can trap them). */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern char *getenv(const char *);
#include "bondtypes.h"
#include "game/bg.h"
#include "game/bgfog.h"
#include "game/bgroomtrans.h"
#include "game/dyn.h"
#include "game/stan.h"
#include "game/matrixmath.h"
#include "game/image.h"
#include "port_ark_geo.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_hatch.h"
#include "port_ark_fin_p4geo.h"

extern f32 get_room_data_float2(void);
extern Mtx *dynAllocateMatrix(void);
#include "game/othermodemicrocode.h"
#define FH "ark: facend: hatch"
#define FH_FXS 8.0f       /* vertex units per BG unit (sub-unit offsets survive the s16) */
#define FH_LIFT 0.25f     /* auth: the resting lid's underside above the floor */
#define FH_PUNCH 0.12f    /* auth: the depth-only quad above the floor */
#define FH_LIP 0.55f      /* auth: steel lip just inside the opening (673) */
#define FH_GAP 0.18f      /* auth: lid smaller than the opening on every side */
#define FH_TH 0.9f        /* auth: lid thickness */

/* stock textures (ROM ids; loaded into the stage pool by texSelect -> texLoad) */
enum { FHM_SHADE, FHM_GRILLE, FHM_PANEL_X, FHM_PANEL, FHM_LIPTEX, FHM_N };
static const u16 kTexId[FHM_N] = { 0, 240, 671, 672, 673 };
static const u8  kTexW[FHM_N] = { 0, 32, 64, 64, 64 }, kTexFmt[FHM_N] = { 0, G_IM_FMT_CI, G_IM_FMT_I, G_IM_FMT_I, G_IM_FMT_I };
static const u8  kTexSz[FHM_N] = { 0, G_IM_SIZ_8b, G_IM_SIZ_4b, G_IM_SIZ_4b, G_IM_SIZ_4b };
static sImageTableEntry s_tex[FHM_N];
static s32 s_texLod[FHM_N];
static void texInit(void)
{
    s32 i;
    memset(s_tex, 0, sizeof s_tex); memset(s_texLod, 0, sizeof s_texLod);
    for (i = 1; i < FHM_N; i++) { s_tex[i].index = kTexId[i]; s_tex[i].width = s_tex[i].height = kTexW[i]; s_tex[i].format = kTexFmt[i]; s_tex[i].depth = kTexSz[i]; }
}

static struct {
    s32 armed, state, t, draws, found, logged;
    f32 frac, slide, dx, dy;   /* lid offset from closed (auth) */
    f32 cx, cz, fy;            /* auth */
} H;

void facend_hatch_reset(void) { memset(&H, 0, sizeof H); texInit(); }
s32 facend_hatch_armed(void) { return H.armed; }
s32 facend_hatch_state(void) { return H.state; }
f32 facend_hatch_open_frac(void) { return H.frac; }
f32 facend_hatch_slide(void) { return H.slide; }
s32 facend_hatch_draws(void) { return H.draws; }

static s32 findFloor(void)
{
    f32 s = get_room_data_float2(), y = 0;
    coord3d q;
    StandTile *t;
    if (H.found) return 1;
    if (s < 0.0001f) return 0;
    H.cx = (f32)(ARK_AX + ARK_FA * (FACEND_HATCH_STOCK_X - ARK_FSX));
    H.cz = (f32)(ARK_AZ + ARK_FA * (FACEND_HATCH_STOCK_Z - ARK_FSZ));
    q.x = H.cx * s; q.y = (f32)(ARK_FY + ARK_FA * FACEND_SPAWN_STOCK_Y + 60.0) * s; q.z = H.cz * s;
    t = stanFindTileBelowPos(&q, NULL, &y);
    if (!t || (s32)t->room != FACEND_ROOM_HATCH) { printf(FH ": no room-60 floor under %.1f %.1f (tile room %d)\n", H.cx, H.cz, t ? (s32)t->room : -1); return 0; }
    H.fy = y / s;
    H.found = 1;
    printf(FH ": centre %.1f %.1f, floor %.2f (room %d), opening %.3f x %.3f auth (= the middle film tile), shaft %.2f deep, "
           "tex grille %d / panel %d %d / lip %d\n", H.cx, H.cz, H.fy, (s32)t->room, FACEND_HATCH_TILE, FACEND_HATCH_TILE, FACEND_HATCH_DEPTH,
           kTexId[FHM_GRILLE], kTexId[FHM_PANEL_X], kTexId[FHM_PANEL], kTexId[FHM_LIPTEX]);
    return 1;
}
s32 facend_hatch_centre(f32 *x, f32 *floorY, f32 *z)
{
    if (!findFloor()) return 0;
    if (x) *x = H.cx;
    if (floorY) *floorY = H.fy;
    if (z) *z = H.cz;
    return 1;
}

void facend_hatch_arm(void)
{
    memset(&H, 0, sizeof H);
    texInit();
    H.armed = 1;
    findFloor();
    printf(FH ": armed, closed\n");
}
void facend_hatch_open(const char *why)
{
    if (!H.armed || H.state) return;
    H.state = 1; H.t = 0;
    printf(FH ": opening (%s): lift %.1f auth / %d ticks, slide east %.2f auth / %d ticks, settle %d ticks\n", why ? why : "",
           FACEND_HATCH_LIFT, FACEND_HATCH_LIFT_TICKS, FACEND_HATCH_TILE, FACEND_HATCH_SLIDE_TICKS, FACEND_HATCH_SETTLE_TICKS);
}
static f32 sm(f32 u) { if (u <= 0.0f) return 0.0f; if (u >= 1.0f) return 1.0f; return u * u * (3.0f - 2.0f * u); }
void facend_hatch_tick(s32 dt)
{
    s32 t;
    if (!H.armed || H.state != 1 || dt <= 0) return;
    H.t += dt;
    t = H.t;
    if (t >= FACEND_HATCH_OPEN_TICKS) { t = FACEND_HATCH_OPEN_TICKS; H.state = 2; }
    H.frac = (f32)t / FACEND_HATCH_OPEN_TICKS;
    H.slide = sm((f32)(t - FACEND_HATCH_LIFT_TICKS) / FACEND_HATCH_SLIDE_TICKS);
    H.dx = FACEND_HATCH_TILE * H.slide;
    if (t <= FACEND_HATCH_LIFT_TICKS) H.dy = FACEND_HATCH_LIFT * sm((f32)t / FACEND_HATCH_LIFT_TICKS);
    else if (t <= FACEND_HATCH_LIFT_TICKS + FACEND_HATCH_SLIDE_TICKS) H.dy = FACEND_HATCH_LIFT;
    else H.dy = FACEND_HATCH_LIFT * (1.0f - sm((f32)(t - FACEND_HATCH_LIFT_TICKS - FACEND_HATCH_SLIDE_TICKS) / FACEND_HATCH_SETTLE_TICKS));
    if (H.state == 2) printf(FH ": open - the lid rests on the east tile (%.2f auth east), the vent stays open\n", H.dx);
}

/* ------------------------------------------------------------------ geometry */
#define FH_MAXQ 96
typedef struct { f32 p[4][3]; f32 st[4][2]; u8 c[4][3]; u8 inv, mat; } FHQuad;   /* st: texels */
static FHQuad s_q[FH_MAXQ];
static s32 s_nq;

/* a, b, c, d in order; colour ca on a/b, cb on c/d; texels (s0,t0) at a, (s1,t0) at b, (s1,t1) at c, (s0,t1) at d */
static void q4(const f32 a[3], const f32 b[3], const f32 c[3], const f32 d[3], const u8 ca[3], const u8 cb[3], s32 mat, f32 s0, f32 s1, f32 t0, f32 t1)
{
    FHQuad *q;
    if (s_nq >= FH_MAXQ) return;
    q = &s_q[s_nq++];
    memcpy(q->p[0], a, 12); memcpy(q->p[1], b, 12); memcpy(q->p[2], c, 12); memcpy(q->p[3], d, 12);
    memcpy(q->c[0], ca, 3); memcpy(q->c[1], ca, 3); memcpy(q->c[2], cb, 3); memcpy(q->c[3], cb, 3);
    q->st[0][0] = s0; q->st[0][1] = t0; q->st[1][0] = s1; q->st[1][1] = t0; q->st[2][0] = s1; q->st[2][1] = t1; q->st[3][0] = s0; q->st[3][1] = t1;
    q->inv = 0; q->mat = (u8)mat;
}
static void flatXZ(f32 x0, f32 x1, f32 z0, f32 z1, f32 y, const u8 col[3], s32 mat, f32 s0, f32 s1, f32 t0, f32 t1)
{
    f32 a[3] = { x0, y, z0 }, b[3] = { x1, y, z0 }, c[3] = { x1, y, z1 }, d[3] = { x0, y, z1 };
    q4(a, b, c, d, col, col, mat, s0, s1, t0, t1);
}
static void shade(u8 o[3], const u8 a[3], const u8 b[3], f32 u)
{
    s32 i;
    for (i = 0; i < 3; i++) o[i] = (u8)(a[i] + (b[i] - a[i]) * u + 0.5f);
}

/* the lid: a grille plate the size of the opening (minus the gap), offset (dx, dy) from closed */
static void buildLid(void)
{
    static const u8 top[3] = { 200, 204, 206 }, under[3] = { 70, 72, 76 }, edge[3] = { 150, 154, 158 };
    f32 L = FACEND_HATCH_HALF - FH_GAP, x0 = H.cx + H.dx - L, x1 = H.cx + H.dx + L, z0 = H.cz - L, z1 = H.cz + L;
    f32 yb = H.fy + FH_LIFT + H.dy, yt = yb + FH_TH, eT = FH_TH / (2 * L) * 64.0f;
    f32 A[3], B[3], C[3], D[3];
    flatXZ(x0, x1, z1, z0, yt, top, FHM_GRILLE, 0.0f, 64.0f, 0.0f, 64.0f);         /* top: 2 x 2 grille repeats, slats across x */
    flatXZ(x0, x1, z0, z1, yb, under, FHM_PANEL, 0.0f, 64.0f, 0.0f, 64.0f);         /* underside */
#define E4(ax, az, bx, bz) do { A[0] = ax; A[1] = yt; A[2] = az; B[0] = bx; B[1] = yt; B[2] = bz; C[0] = bx; C[1] = yb; C[2] = bz; D[0] = ax; D[1] = yb; D[2] = az; \
        q4(A, B, C, D, edge, edge, FHM_LIPTEX, 0.0f, 64.0f, 0.0f, eT); } while (0)
    E4(x0, z0, x1, z0); E4(x1, z0, x1, z1); E4(x1, z1, x0, z1); E4(x0, z1, x0, z0);
#undef E4
}
/* the lip: a thin steel strip on the floor just inside the opening (the shaft walls' top edge), flush with the grout */
static void buildLip(void)
{
    static const u8 lc[3] = { 150, 152, 156 };
    f32 h = FACEND_HATCH_HALF, w = FH_LIP, y = H.fy + 0.05f, sT = 64.0f / FACEND_HATCH_TILE, l = w * sT;
    flatXZ(H.cx - h, H.cx + h, H.cz + h - w, H.cz + h, y, lc, FHM_LIPTEX, 0.0f, 64.0f, 0.0f, l);         /* north */
    flatXZ(H.cx - h, H.cx + h, H.cz - h, H.cz - h + w, y, lc, FHM_LIPTEX, 0.0f, 64.0f, 0.0f, l);         /* south */
    flatXZ(H.cx - h, H.cx - h + w, H.cz - h + w, H.cz + h - w, y, lc, FHM_LIPTEX, 0.0f, l, 0.0f, 64.0f); /* west */
    flatXZ(H.cx + h - w, H.cx + h, H.cz - h + w, H.cz + h - w, y, lc, FHM_LIPTEX, 0.0f, l, 0.0f, 64.0f); /* east */
}
static void buildShaft(void)
{
    static const u8 top[3] = { 190, 194, 198 }, bot[3] = { 46, 48, 54 }, floorC[3] = { 40, 42, 46 };
    f32 h = FACEND_HATCH_HALF, y0 = H.fy, y1 = H.fy - FACEND_HATCH_DEPTH, ym = y0 - FACEND_HATCH_TILE;   /* one square X panel, then plain panel */
    f32 cx[4][2] = { { -h, -h }, { -h, h }, { h, h }, { h, -h } };   /* wall corner pairs (x, z offsets): W, N, E, S */
    f32 tLow = (ym - y1) / FACEND_HATCH_TILE * 64.0f;
    s32 w;
    for (w = 0; w < 4; w++) {
        s32 n = (w + 1) & 3;
        f32 A[3], B[3], C[3], D[3], side = (w == 1 || w == 3) ? 0.88f : 1.0f;
        u8 ca[3], cm[3], cb[3];
        shade(ca, top, bot, 0.0f); shade(cm, top, bot, FACEND_HATCH_TILE / FACEND_HATCH_DEPTH); shade(cb, top, bot, 1.0f);
        { s32 i; for (i = 0; i < 3; i++) { ca[i] = (u8)(ca[i] * side); cm[i] = (u8)(cm[i] * side); cb[i] = (u8)(cb[i] * side); } }
        A[0] = H.cx + cx[w][0]; A[1] = y0; A[2] = H.cz + cx[w][1];
        B[0] = H.cx + cx[n][0]; B[1] = y0; B[2] = H.cz + cx[n][1];
        C[0] = B[0]; C[1] = ym; C[2] = B[2];
        D[0] = A[0]; D[1] = ym; D[2] = A[2];
        q4(A, B, C, D, ca, cm, FHM_PANEL_X, 0.0f, 64.0f, 0.0f, 64.0f);
        A[1] = B[1] = ym; C[1] = D[1] = y1;
        q4(A, B, C, D, cm, cb, FHM_PANEL, 0.0f, 64.0f, 0.0f, tLow);
    }
    flatXZ(H.cx - h, H.cx + h, H.cz - h, H.cz + h, y1, floorC, FHM_PANEL, 0.0f, 64.0f, 0.0f, 64.0f);
}
static void buildPunch(void)
{
    static const u8 k0[3] = { 0, 0, 0 };
    f32 h = FACEND_HATCH_HALF;
    flatXZ(H.cx - h, H.cx + h, H.cz - h, H.cz + h, H.fy + FH_PUNCH, k0, FHM_SHADE, 0, 0, 0, 0);
    s_q[s_nq - 1].inv = 1;
}

static s16 s16c(f32 v) { if (v > 32767.0f) v = 32767.0f; if (v < -32768.0f) v = -32768.0f; return (s16)(v + (v >= 0 ? 0.5f : -0.5f)); }
static Gfx *emit(Gfx *gdl, s32 from, s32 to, const f32 o[3], f32 k, s32 mat, s32 inv)
{
    s32 i = from;
    while (i < to) {
        s32 idx[4], n = 0, j, v, m;
        Vtx *vt;
        for (; i < to && n < 4; i++) if (s_q[i].mat == mat && s_q[i].inv == inv) idx[n++] = i;
        if (!n) break;
        if (!(vt = dynAllocateVertices(n * 4))) break;
        for (j = 0; j < n; j++) for (v = 0; v < 4; v++) {
            Vtx *q = &vt[j * 4 + v];
            const FHQuad *s = &s_q[idx[j]];
            s32 a;
            for (a = 0; a < 3; a++) q->v.ob[a] = s16c((s->p[v][a] * k - o[a]) * FH_FXS);
            q->v.flag = 0;
            q->v.tc[0] = s16c(s->st[v][0] * 32.0f); q->v.tc[1] = s16c(s->st[v][1] * 32.0f);
            q->v.cn[0] = s->c[v][0]; q->v.cn[1] = s->c[v][1]; q->v.cn[2] = s->c[v][2]; q->v.cn[3] = 0xff;
        }
        gSPVertex(gdl++, osVirtualToPhysical(vt), n * 4, 0);
        for (m = 0; m < n; m++) gSP2Triangles(gdl++, m * 4, m * 4 + 1, m * 4 + 2, 0, m * 4, m * 4 + 2, m * 4 + 3, 0);
    }
    return gdl;
}

Gfx *portArkRoomPreDraw(Gfx *gdl, s32 room)
{
    f32 o[3], k, mf[4][4];
    s32 i, j, mat;
    Mtx *m;
    {   /* GM-21: the runtime finale geometry never draws into the last 64 KB gfx / 128 KB vtx of a frame (the dyn
         * pools are unchecked bump allocators - an overrun put vertex data into the display list, crash 015f378) */
        extern s32 portDynFreeBytes(Gfx *gdl, s32 *vtxFree);
        static s32 skipLog;
        s32 vf = 0, gf = portDynFreeBytes(gdl, &vf);
        if (gf < 64 * 1024 || vf < 128 * 1024) {
            if (skipLog++ < 10) printf(FH ": WARNING: room %d pre-draw skipped, dyn pool low (gfx %d / vtx %d bytes free)\n", room, gf, vf);
            return gdl;
        }
    }
    gdl = facend_p4geo_draw(gdl, room);   /* package 4: the belt connection, the shutter, the door slab (rooms 66 / 67 / 68) */
    { extern Gfx *facend_esc_draw(Gfx *gdl, s32 room); gdl = facend_esc_draw(gdl, room); }   /* GM-20: the gas-tank cart, the conveyor panel */
    if (!H.armed || room != FACEND_ROOM_HATCH || !findFloor()) return gdl;
    k = get_room_data_float2() * get_room_data_float1();   /* auth -> BG */
    if (k <= 0.0f) return gdl;
    o[0] = ptr_bgdata_room_fileposition_list[room].pos.x; o[1] = ptr_bgdata_room_fileposition_list[room].pos.y; o[2] = ptr_bgdata_room_fileposition_list[room].pos.z;
    s_nq = 0;
    if (H.state) { buildShaft(); buildLip(); }
    buildLid();
    if (H.state) buildPunch();
    if (!(m = dynAllocateMatrix())) return gdl;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) mf[i][j] = i == j ? 1.0f : 0.0f;
    mf[0][0] = mf[1][1] = mf[2][2] = 1.0f / FH_FXS;
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4])m);
    gdl = applyRoomMatrixToDisplayList(gdl, room);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_NOPUSH);
    for (mat = FHM_N - 1; mat >= 0; mat--) {   /* textured materials first, then the plain shade quads */
        for (i = 0; i < s_nq; i++) if (s_q[i].mat == mat && !s_q[i].inv) break;
        if (i >= s_nq) continue;
        gDPPipeSync(gdl++);
        if (mat != FHM_SHADE) {
            if (!s_texLod[mat]) {   /* load it now and take its mip levels: a CI texture's palette sits after all of them */
                struct tex *t;
                if ((u32)s_tex[mat].index < NUM_TEXTURES) texLoad((s32 *)&s_tex[mat], NULL);
                t = texFindInPool(kTexId[mat], NULL);
                if (t && t->maxlod > 1) s_tex[mat].level = (u8)t->maxlod;
                s_texLod[mat] = 1;
                printf(FH ": texture %d: %s, %dx%d fmt %d depth %d, %d mip levels\n", kTexId[mat], t ? "in the stage pool" : "NOT in the pool",
                       t ? t->width : 0, t ? t->height : 0, t ? (s32)t->gbiformat : -1, t ? (s32)t->depth : -1, t ? (s32)t->maxlod : 0);
            }
            texSelect(&gdl, &s_tex[mat], 1, 1, 0);   /* 1-cycle, G_RM_AA_ZB_OPA_SURF, the stock ROM texture */
            gDPSetCombineLERP(gdl++, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE);
            gDPSetTextureFilter(gdl++, G_TF_BILERP);
            gDPSetTexturePersp(gdl++, G_TP_PERSP);
        } else {
            gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
            gDPSetCycleType(gdl++, G_CYC_1CYCLE);
            gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
            gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
        }
        gSPClearGeometryMode(gdl++, G_LIGHTING | G_TEXTURE_GEN | G_CULL_BOTH | G_FOG);
        gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
        gdl = emit(gdl, 0, s_nq, o, k, mat, 0);
    }
    for (i = 0; i < s_nq; i++) if (s_q[i].inv) break;
    if (i < s_nq) {   /* depth only: keeps room 60's floor out of the opening */
        gDPPipeSync(gdl++);
        gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
        gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
        gDPSetRenderMode(gdl++,
            Z_CMP | Z_UPD | IM_RD | CVG_DST_FULL | ZMODE_OPA | FORCE_BL | GBL_c1(G_BL_CLR_IN, G_BL_0, G_BL_CLR_MEM, G_BL_1MA),
            Z_CMP | Z_UPD | IM_RD | CVG_DST_FULL | ZMODE_OPA | FORCE_BL | GBL_c2(G_BL_CLR_IN, G_BL_0, G_BL_CLR_MEM, G_BL_1MA));
        gdl = emit(gdl, 0, s_nq, o, k, FHM_SHADE, 1);
    }
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    if (!H.logged) { H.logged = 1; printf(FH ": first draw: %d quads, textures %d/%d/%d/%d via texSelect\n", s_nq, kTexId[1], kTexId[2], kTexId[3], kTexId[4]); }
    H.draws++;
    return gdl;
}
