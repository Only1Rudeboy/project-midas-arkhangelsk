/* Facility Finale package 4: runtime geometry - the conveyor connection, the roller shutter over the conveyor tunnel
 * mouth, the blown decoder-door slab. See port_ark_fin_p4geo.h. Drawn from the one bg.c hook (portArkRoomPreDraw,
 * port_ark_fin_hatch.c) right before the owning room's opaque BG, in that room's matrix, with the stock ROM textures
 * 677 (belt) and 915 (belt frame / rails / steel) loaded into the stage pool by texSelect -> texLoad.
 * The belt pieces are authored in stock Facility coordinates measured from the room geometry (bg_ark rooms 66 / 67,
 * port/tools/bunker3/bgroom.py), 26.11.2026:
 *   E-W belt (room 67)   surface y -417, x 7532 .. 8066 (end roller to x 8080), z -4776 .. -4647,
 *                        rails y -401 on z -4792 .. -4776 and -4647 .. -4631, body down to y -465
 *   N-S belt (room 66)   surface y -449, x 8157 .. 8285, from z -5111 (end roller, crossbar y -433 at z -5087 ..
 *                        -5099) south into the tunnel; rails x 8141 .. 8157 / 8285 .. 8301 at y -433
 * The connection: the E-W surface runs on flush (same plane, it starts on the end roller's top edge: no overlap, no
 * z-fight) to x 8285, its rails to x 8301, and turns south at x 8157 .. 8285: a gentle slope from y -417 down to
 * -430.5 at z -5099 (2.5 above the stock crossbar), then a short chute onto the N-S surface at z -5111 (0.4 above its
 * end roller's top edge). Rails 16 above the surface, the 915 body 48 deep with an underside. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern float sinf(float);
extern float cosf(float);
#include "bondtypes.h"
#include "game/bg.h"
#include "game/dyn.h"
#include "game/bgroomtrans.h"
#include "game/stan.h"
#include "game/matrixmath.h"
#include "game/image.h"
#include "port_ark_geo.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_p4geo.h"

extern f32 get_room_data_float2(void);
extern Mtx *dynAllocateMatrix(void);
extern s32 portArkLive(void);
extern s32 portArkFull(void);
#include "game/othermodemicrocode.h"
#define PG "ark: facend: p4geo"
#define PG_FXS 8.0f

enum { PGM_SHADE, PGM_BELT, PGM_STEEL, PGM_N };
static const u16 kTexId[PGM_N] = { 0, 677, 915 };
static sImageTableEntry s_tex[PGM_N];
static s32 s_texLod[PGM_N];

static struct {
    s32 shutDrawn; f32 shut;
    s32 slabOn, slabRoom; f32 sx, sy, sz, shw, shh, syaw, stilt, sspin;
    s32 draws[3], logged;
} G;

void facend_p4geo_reset(void)
{
    s32 i;
    memset(&G, 0, sizeof G);
    memset(s_tex, 0, sizeof s_tex); memset(s_texLod, 0, sizeof s_texLod);
    for (i = 1; i < PGM_N; i++) { s_tex[i].index = kTexId[i]; s_tex[i].width = s_tex[i].height = 64; s_tex[i].format = G_IM_FMT_RGBA; s_tex[i].depth = G_IM_SIZ_16b; }
}
void facend_p4geo_set_shutter(s32 drawn, f32 open01)
{
    G.shutDrawn = drawn;
    G.shut = open01 < 0.0f ? 0.0f : open01 > 1.0f ? 1.0f : open01;
}
void facend_p4geo_slab(s32 on, f32 x, f32 y, f32 z, f32 halfW, f32 halfH, f32 yaw, f32 tilt, f32 spin, s32 roomDraw)
{
    G.slabOn = on; G.sx = x; G.sy = y; G.sz = z; G.shw = halfW; G.shh = halfH; G.syaw = yaw; G.stilt = tilt; G.sspin = spin; G.slabRoom = roomDraw;
}
s32 facend_p4geo_draws(s32 what) { return (what >= 0 && what < 3) ? G.draws[what] : 0; }
s32 facend_p4geo_belt_on(void) { return portArkLive() && portArkFull(); }

/* ------------------------------------------------------------------ the belt footprint (auth) */
/* two boxes in stock coordinates: the E-W run-on (x 8066 .. 8301, z -4792 .. -4631) and the south turn
 * (x 8141 .. 8301, z -5111 .. -4776); the body hangs from y -401 (rail top) to about -480 */
static const f32 kFoot[2][4] = { { 8066.0f, 8301.0f, -4792.0f, -4631.0f }, { 8141.0f, 8301.0f, -5111.0f, -4776.0f } };
s32 facend_p4geo_belt_block(f32 x, f32 y, f32 z, f32 margin, f32 *ox, f32 *oz)
{
    s32 b;
    if (!facend_p4geo_belt_on()) return 0;
    if (y > FACEND_P4G_AY(-380.0f) || y < FACEND_P4G_AY(-600.0f) - 10.0f) return 0;   /* hall floor level only */
    for (b = 0; b < 2; b++) {
        f32 x0 = FACEND_P4G_AX(kFoot[b][0]) - margin, x1 = FACEND_P4G_AX(kFoot[b][1]) + margin;
        f32 z0 = FACEND_P4G_AZ(kFoot[b][2]) - margin, z1 = FACEND_P4G_AZ(kFoot[b][3]) + margin;
        if (x > x0 && x < x1 && z > z0 && z < z1) {
            /* the nearest free edge; never toward the wall side (x0 of box 0 is the west end, open floor) */
            f32 d[4], best; s32 k, e = 0;
            d[0] = x - x0; d[1] = x1 - x; d[2] = z - z0; d[3] = z1 - z;
            best = d[0];
            for (k = 1; k < 4; k++) if (d[k] < best) { best = d[k]; e = k; }
            if (ox) *ox = e == 0 ? x0 - 0.05f : e == 1 ? x1 + 0.05f : x;
            if (oz) *oz = e == 2 ? z0 - 0.05f : e == 3 ? z1 + 0.05f : z;
            return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ quads (auth) */
#define PG_MAXQ 160
typedef struct { f32 p[4][3]; f32 st[4][2]; u8 c[4][3]; u8 mat; } PGQuad;
static PGQuad s_q[PG_MAXQ];
static s32 s_nq;
static void q4(const f32 a[3], const f32 b[3], const f32 c[3], const f32 d[3], const u8 ca[3], const u8 cb[3], s32 mat, f32 s0, f32 s1, f32 t0, f32 t1)
{
    PGQuad *q;
    if (s_nq >= PG_MAXQ) return;
    q = &s_q[s_nq++];
    memcpy(q->p[0], a, 12); memcpy(q->p[1], b, 12); memcpy(q->p[2], c, 12); memcpy(q->p[3], d, 12);
    memcpy(q->c[0], ca, 3); memcpy(q->c[1], ca, 3); memcpy(q->c[2], cb, 3); memcpy(q->c[3], cb, 3);
    q->st[0][0] = s0; q->st[0][1] = t0; q->st[1][0] = s1; q->st[1][1] = t0; q->st[2][0] = s1; q->st[2][1] = t1; q->st[3][0] = s0; q->st[3][1] = t1;
    q->mat = (u8)mat;
}
/* stock-coordinate helpers */
static void S(f32 o[3], f32 x, f32 y, f32 z) { o[0] = FACEND_P4G_AX(x); o[1] = FACEND_P4G_AY(y); o[2] = FACEND_P4G_AZ(z); }
#define TX 0.25f    /* 915 texels per stock unit */
#define TB 0.5f     /* 677 texels per stock unit across the belt (64 over its 128) */
#define TL 0.18f    /* 677 texels per stock unit along the belt */
/* a quad between two stock points pairs: (x0,y0a,z0)-(x1,y1a,z1) top edge, bottom ya - h */
static void sQuad(f32 ax, f32 ay, f32 az, f32 bx, f32 by, f32 bz, f32 cx, f32 cy, f32 cz, f32 dx, f32 dy, f32 dz,
                  const u8 ca[3], const u8 cb[3], s32 mat, f32 s0, f32 s1, f32 t0, f32 t1)
{
    f32 A[3], B[3], C[3], D[3];
    S(A, ax, ay, az); S(B, bx, by, bz); S(C, cx, cy, cz); S(D, dx, dy, dz);
    q4(A, B, C, D, ca, cb, mat, s0, s1, t0, t1);
}
/* the slope of the south turn: surface height at stock z (z from -4776 down to -5111) */
#define BZ0 (-4776.0f)
#define BZ1 (-5099.0f)
#define BZ2 (-5111.0f)
static f32 surfAt(f32 z)
{
    if (z >= BZ0) return -417.0f;
    if (z >= BZ1) return -417.0f + (z - BZ0) / (BZ1 - BZ0) * (-430.5f + 417.0f);
    return -430.5f + (z - BZ1) / (BZ2 - BZ1) * (-448.6f + 430.5f);
}
static const u8 cTop[3] = { 236, 236, 232 }, cRail[3] = { 196, 198, 200 }, cIn[3] = { 150, 152, 156 }, cOut[3] = { 120, 122, 126 }, cOutLo[3] = { 70, 72, 76 }, cUnder[3] = { 40, 42, 46 };

/* room 67: the E-W run-on and the north part of the south turn (z >= -5064); room 66: the rest */
static void buildBelt67(void)
{
    f32 z, zEnd = -5064.0f;
    /* E-W surface: x 8066 .. 8285, flush with the stock surface */
    sQuad(8066, -417, -4776, 8285, -417, -4776, 8285, -417, -4647, 8066, -417, -4647, cTop, cTop, PGM_BELT, 0.0f, 0.0f, 0.0f, 0.0f);
    /* (texture: s across the belt (z), t along it (x)) - rewrite the st explicitly */
    {
        PGQuad *q = &s_q[s_nq - 1];
        q->st[0][0] = 64.0f; q->st[0][1] = 0.0f; q->st[1][0] = 64.0f; q->st[1][1] = (8285 - 8066) * TL;
        q->st[2][0] = 0.0f; q->st[2][1] = (8285 - 8066) * TL; q->st[3][0] = 0.0f; q->st[3][1] = 0.0f;
    }
    /* north rail z -4647 .. -4631, x 8080 .. 8301: top, inner face, outer face (body depth) */
    sQuad(8080, -401, -4647, 8301, -401, -4647, 8301, -401, -4631, 8080, -401, -4631, cRail, cRail, PGM_STEEL, 0, (8301 - 8080) * TX, 0, 16 * TX);
    sQuad(8080, -401, -4647, 8301, -401, -4647, 8301, -417, -4647, 8080, -417, -4647, cIn, cIn, PGM_STEEL, 0, (8301 - 8080) * TX, 0, 16 * TX);
    sQuad(8080, -401, -4631, 8301, -401, -4631, 8301, -465, -4631, 8080, -465, -4631, cOut, cOutLo, PGM_STEEL, 0, (8301 - 8080) * TX, 0, 64 * TX);
    /* south rail z -4792 .. -4776, x 8080 .. 8141 (it meets the west rail of the turn) */
    sQuad(8080, -401, -4792, 8141, -401, -4792, 8141, -401, -4776, 8080, -401, -4776, cRail, cRail, PGM_STEEL, 0, 61 * TX, 0, 16 * TX);
    sQuad(8080, -401, -4776, 8157, -401, -4776, 8157, -417, -4776, 8080, -417, -4776, cIn, cIn, PGM_STEEL, 0, 77 * TX, 0, 16 * TX);
    sQuad(8080, -401, -4792, 8141, -401, -4792, 8141, -465, -4792, 8080, -465, -4792, cOut, cOutLo, PGM_STEEL, 0, 61 * TX, 0, 64 * TX);
    /* east end rail x 8285 .. 8301, z -4776 .. -4647 */
    sQuad(8285, -401, -4776, 8301, -401, -4776, 8301, -401, -4647, 8285, -401, -4647, cRail, cRail, PGM_STEEL, 0, 16 * TX, 0, 129 * TX);
    sQuad(8285, -401, -4776, 8285, -401, -4647, 8285, -417, -4647, 8285, -417, -4776, cIn, cIn, PGM_STEEL, 0, 129 * TX, 0, 16 * TX);
    sQuad(8301, -401, -4792, 8301, -401, -4631, 8301, -465, -4631, 8301, -465, -4792, cOut, cOutLo, PGM_STEEL, 0, 161 * TX, 0, 64 * TX);
    /* underside of the run-on */
    sQuad(8080, -465, -4792, 8301, -465, -4792, 8301, -465, -4631, 8080, -465, -4631, cUnder, cUnder, PGM_STEEL, 0, 221 * TX, 0, 161 * TX);
    /* the south turn, z -4776 .. -5064 in 4 slices (the slope is linear: one quad per slice is exact) */
    for (z = BZ0; z > zEnd + 0.01f; ) {
        f32 z1 = z - 72.0f < zEnd ? zEnd : z - 72.0f, y0 = surfAt(z), y1 = surfAt(z1);
        f32 t0 = (BZ0 - z) * TL, t1 = (BZ0 - z1) * TL;
        sQuad(8157, y0, z, 8285, y0, z, 8285, y1, z1, 8157, y1, z1, cTop, cTop, PGM_BELT, 0.0f, 64.0f, t0, t1);
        /* rails: top (16 above), inner faces, outer faces (48 deep body below the surface) */
        sQuad(8141, y0 + 16, z, 8157, y0 + 16, z, 8157, y1 + 16, z1, 8141, y1 + 16, z1, cRail, cRail, PGM_STEEL, 0, 16 * TX, (BZ0 - z) * TX, (BZ0 - z1) * TX);
        sQuad(8285, y0 + 16, z, 8301, y0 + 16, z, 8301, y1 + 16, z1, 8285, y1 + 16, z1, cRail, cRail, PGM_STEEL, 0, 16 * TX, (BZ0 - z) * TX, (BZ0 - z1) * TX);
        sQuad(8157, y0 + 16, z, 8157, y1 + 16, z1, 8157, y1, z1, 8157, y0, z, cIn, cIn, PGM_STEEL, 0, (z - z1) * TX, 0, 16 * TX);
        sQuad(8285, y0 + 16, z, 8285, y1 + 16, z1, 8285, y1, z1, 8285, y0, z, cIn, cIn, PGM_STEEL, 0, (z - z1) * TX, 0, 16 * TX);
        sQuad(8141, y0 + 16, z, 8141, y1 + 16, z1, 8141, y1 - 48, z1, 8141, y0 - 48, z, cOut, cOutLo, PGM_STEEL, 0, (z - z1) * TX, 0, 64 * TX);
        sQuad(8301, y0 + 16, z, 8301, y1 + 16, z1, 8301, y1 - 48, z1, 8301, y0 - 48, z, cOut, cOutLo, PGM_STEEL, 0, (z - z1) * TX, 0, 64 * TX);
        sQuad(8141, y0 - 48, z, 8301, y0 - 48, z, 8301, y1 - 48, z1, 8141, y1 - 48, z1, cUnder, cUnder, PGM_STEEL, 0, 160 * TX, 0, (z - z1) * TX);
        z = z1;
    }
    /* the corner: the west rail of the turn starts at the south E-W rail (z -4792 .. -4776, x 8141 .. 8157) */
    sQuad(8141, -401, -4792, 8157, -401, -4792, 8157, -401, -4776, 8141, -401, -4776, cRail, cRail, PGM_STEEL, 0, 16 * TX, 0, 16 * TX);
    sQuad(8141, -401, -4792, 8141, -401, -4776, 8141, -465, -4776, 8141, -465, -4792, cOut, cOutLo, PGM_STEEL, 0, 16 * TX, 0, 64 * TX);
}
static void buildBelt66(void)
{
    /* z -5064 .. -5087: the full section; -5087 .. -5099: over the stock body (its end face / crossbar at -5087 ..
     * -5099, outer faces x 8141 / 8301 from y -433 down): surface, rails and their faces down to the stock rail top
     * only - nothing coplanar with the stock faces; -5099 .. -5111: the chute between the stock rails */
    f32 zs[4] = { -5064.0f, -5087.0f, BZ1, BZ2 };
    s32 i;
    for (i = 0; i < 3; i++) {
        f32 z = zs[i], z1 = zs[i + 1], y0 = surfAt(z), y1 = surfAt(z1);
        f32 t0 = (BZ0 - z) * TL, t1 = (BZ0 - z1) * TL, lo0 = i == 0 ? y0 - 48 : -433.0f, lo1 = i == 0 ? y1 - 48 : -433.0f;
        sQuad(8157, y0, z, 8285, y0, z, 8285, y1, z1, 8157, y1, z1, cTop, cTop, PGM_BELT, 0.0f, 64.0f, t0, t1);
        if (i == 2) break;
        sQuad(8141, y0 + 16, z, 8157, y0 + 16, z, 8157, y1 + 16, z1, 8141, y1 + 16, z1, cRail, cRail, PGM_STEEL, 0, 16 * TX, 0, (z - z1) * TX);
        sQuad(8285, y0 + 16, z, 8301, y0 + 16, z, 8301, y1 + 16, z1, 8285, y1 + 16, z1, cRail, cRail, PGM_STEEL, 0, 16 * TX, 0, (z - z1) * TX);
        sQuad(8157, y0 + 16, z, 8157, y1 + 16, z1, 8157, y1, z1, 8157, y0, z, cIn, cIn, PGM_STEEL, 0, (z - z1) * TX, 0, 16 * TX);
        sQuad(8285, y0 + 16, z, 8285, y1 + 16, z1, 8285, y1, z1, 8285, y0, z, cIn, cIn, PGM_STEEL, 0, (z - z1) * TX, 0, 16 * TX);
        sQuad(8141, y0 + 16, z, 8141, y1 + 16, z1, 8141, lo1, z1, 8141, lo0, z, cOut, cOutLo, PGM_STEEL, 0, (z - z1) * TX, 0, 64 * TX);
        sQuad(8301, y0 + 16, z, 8301, y1 + 16, z1, 8301, lo1, z1, 8301, lo0, z, cOut, cOutLo, PGM_STEEL, 0, (z - z1) * TX, 0, 64 * TX);
        if (i == 0) {
            sQuad(8141, y0 - 48, z, 8301, y0 - 48, z, 8301, y1 - 48, z1, 8141, y1 - 48, z1, cUnder, cUnder, PGM_STEEL, 0, 160 * TX, 0, (z - z1) * TX);
            /* (the stock end face at z -5087, y -433 .. -497, closes the body: nothing drawn there) */
        } else {   /* rail end caps at z -5099, down to the stock rail top */
            sQuad(8141, y1 + 16, z1, 8157, y1 + 16, z1, 8157, -433, z1, 8141, -433, z1, cIn, cIn, PGM_STEEL, 0, 16 * TX, 0, (y1 + 16 + 433) * TX);
            sQuad(8285, y1 + 16, z1, 8301, y1 + 16, z1, 8301, -433, z1, 8285, -433, z1, cIn, cIn, PGM_STEEL, 0, 16 * TX, 0, (y1 + 16 + 433) * TX);
        }
    }
}
/* the roller shutter, recessed in the mouth frame (z -6230, the portal is at -6234): 16-unit slats of 915 with
 * alternating shade; it rolls up into the wall above the mouth (y -272) */
static void buildShutter(void)
{
    static const u8 sA[3] = { 178, 180, 184 }, sB[3] = { 132, 134, 138 }, sBar[3] = { 88, 90, 94 };
    const f32 z = -6230.0f, top = -272.0f, closed = -448.5f;
    f32 yb = closed + (top - closed) * G.shut, y;
    s32 k = 0;
    if (G.shut >= 0.999f) return;
    /* bottom bar (8 units, darker), then slats up to the top; the slats are counted from the bottom edge so they
     * move with it */
    for (y = yb; y < top - 0.01f; k++) {
        f32 h = k == 0 ? 8.0f : 16.0f, y1 = y + h > top ? top : y + h;
        f32 x0 = y1 <= -432.5f + 0.01f ? 8157.0f : FACEND_P4G_MOUTH_X0, x1 = y1 <= -432.5f + 0.01f ? 8285.0f : FACEND_P4G_MOUTH_X1;
        const u8 *c = k == 0 ? sBar : (k & 1) ? sA : sB;
        if (y < -432.5f && y1 > -432.5f) {   /* across the rail tops: the narrow part between the rails, the full width above */
            sQuad(8157, -432.5f, z, 8285, -432.5f, z, 8285, y, z, 8157, y, z, c, c, PGM_STEEL, 0, 128 * TX, 0, (-432.5f - y) * TX);
            sQuad(FACEND_P4G_MOUTH_X0, y1, z, FACEND_P4G_MOUTH_X1, y1, z, FACEND_P4G_MOUTH_X1, -432.5f, z, FACEND_P4G_MOUTH_X0, -432.5f, z, c, c, PGM_STEEL, 0, 160 * TX, 0, (y1 + 432.5f) * TX);
        } else sQuad(x0, y1, z, x1, y1, z, x1, y, z, x0, y, z, c, c, PGM_STEEL, 0, (x1 - x0) * TX, 0, (y1 - y) * TX);
        y = y1;
    }
    /* the side guides (thin steel strips at both jambs, full height) */
    sQuad(FACEND_P4G_MOUTH_X0, top, z + 1.0f, FACEND_P4G_MOUTH_X0 + 6.0f, top, z + 1.0f, FACEND_P4G_MOUTH_X0 + 6.0f, -433.0f, z + 1.0f, FACEND_P4G_MOUTH_X0, -433.0f, z + 1.0f, sBar, sBar, PGM_STEEL, 0, 6 * TX, 0, 161 * TX);
    sQuad(FACEND_P4G_MOUTH_X1 - 6.0f, top, z + 1.0f, FACEND_P4G_MOUTH_X1, top, z + 1.0f, FACEND_P4G_MOUTH_X1, -433.0f, z + 1.0f, FACEND_P4G_MOUTH_X1 - 6.0f, -433.0f, z + 1.0f, sBar, sBar, PGM_STEEL, 0, 6 * TX, 0, 161 * TX);
}
/* the blown door slab: a thin box (halfW x halfH x 1 auth), yawed to the wall normal, tilted forward, spun */
static void buildSlab(void)
{
    static const u8 face[3] = { 96, 92, 88 }, back[3] = { 70, 66, 62 }, edge[3] = { 50, 48, 46 };
    f32 c[8][3], cy = cosf(G.syaw), sy = sinf(G.syaw), ct = cosf(G.stilt), st = sinf(G.stilt), cs = cosf(G.sspin), ss = sinf(G.sspin);
    s32 i;
    for (i = 0; i < 8; i++) {
        /* local: u across the door, v up, w along the normal */
        f32 u = (i & 1) ? G.shw : -G.shw, v = (i & 2) ? G.shh : -G.shh, w = (i & 4) ? 0.6f : -0.6f;
        f32 u1 = u * cs - v * ss, v1 = u * ss + v * cs;            /* spin in the door plane */
        f32 v2 = v1 * ct - w * st, w2 = v1 * st + w * ct;          /* tilt about the u axis (falls along +w) */
        /* world: normal (sin yaw, cos yaw) is w; u is perpendicular (cos yaw, -sin yaw) */
        c[i][0] = G.sx + u1 * cy + w2 * sy;
        c[i][1] = G.sy + v2;
        c[i][2] = G.sz - u1 * sy + w2 * cy;
    }
#define F4(a, b, cc, d, col, s1, t1) q4(c[a], c[b], c[cc], c[d], col, col, PGM_STEEL, 0.0f, s1, 0.0f, t1)
    F4(0, 1, 3, 2, face, 32.0f, 64.0f);
    F4(4, 5, 7, 6, back, 32.0f, 64.0f);
    F4(0, 1, 5, 4, edge, 32.0f, 2.0f);
    F4(2, 3, 7, 6, edge, 32.0f, 2.0f);
    F4(0, 2, 6, 4, edge, 64.0f, 2.0f);
    F4(1, 3, 7, 5, edge, 64.0f, 2.0f);
#undef F4
}

static s16 s16c(f32 v) { if (v > 32767.0f) v = 32767.0f; if (v < -32768.0f) v = -32768.0f; return (s16)(v + (v >= 0 ? 0.5f : -0.5f)); }
static Gfx *emit(Gfx *gdl, const f32 o[3], f32 k, s32 mat)
{
    s32 i = 0;
    while (i < s_nq) {
        s32 idx[4], n = 0, j, v, m;
        Vtx *vt;
        for (; i < s_nq && n < 4; i++) if (s_q[i].mat == mat) idx[n++] = i;
        if (!n) break;
        if (!(vt = dynAllocateVertices(n * 4))) break;
        for (j = 0; j < n; j++) for (v = 0; v < 4; v++) {
            Vtx *q = &vt[j * 4 + v];
            const PGQuad *s = &s_q[idx[j]];
            s32 a;
            for (a = 0; a < 3; a++) q->v.ob[a] = s16c((s->p[v][a] * k - o[a]) * PG_FXS);
            q->v.flag = 0;
            q->v.tc[0] = s16c(s->st[v][0] * 32.0f); q->v.tc[1] = s16c(s->st[v][1] * 32.0f);
            q->v.cn[0] = s->c[v][0]; q->v.cn[1] = s->c[v][1]; q->v.cn[2] = s->c[v][2]; q->v.cn[3] = 0xff;
        }
        gSPVertex(gdl++, osVirtualToPhysical(vt), n * 4, 0);
        for (m = 0; m < n; m++) gSP2Triangles(gdl++, m * 4, m * 4 + 1, m * 4 + 2, 0, m * 4, m * 4 + 2, m * 4 + 3, 0);
    }
    return gdl;
}

Gfx *facend_p4geo_draw(Gfx *gdl, s32 room)
{
    f32 o[3], k, mf[4][4];
    s32 i, j, mat, belt = 0, shut = 0, slab = 0;
    Mtx *m;
    if (!facend_p4geo_belt_on()) return gdl;
    if (room != FACEND_ROOM(66) && room != FACEND_ROOM(67) && !(G.slabOn && room == G.slabRoom)) return gdl;
    k = get_room_data_float2() * get_room_data_float1();
    if (k <= 0.0f) return gdl;
    s_nq = 0;
    if (room == FACEND_ROOM(67)) { buildBelt67(); belt = 1; }
    if (room == FACEND_ROOM(66)) { buildBelt66(); belt = 1; if (G.shutDrawn && G.shut < 0.999f) { buildShutter(); shut = 1; } }
    if (G.slabOn && room == G.slabRoom) { buildSlab(); slab = 1; }
    if (!s_nq) return gdl;
    o[0] = ptr_bgdata_room_fileposition_list[room].pos.x; o[1] = ptr_bgdata_room_fileposition_list[room].pos.y; o[2] = ptr_bgdata_room_fileposition_list[room].pos.z;
    if (!(m = dynAllocateMatrix())) return gdl;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) mf[i][j] = i == j ? 1.0f : 0.0f;
    mf[0][0] = mf[1][1] = mf[2][2] = 1.0f / PG_FXS;
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4])m);
    gdl = bgScissorCurrentPlayerViewDefault(gdl);   /* the previous room's portal scissor is still set: the z-buffer decides */
    gdl = applyRoomMatrixToDisplayList(gdl, room);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_NOPUSH);
    for (mat = PGM_N - 1; mat >= 1; mat--) {
        for (i = 0; i < s_nq; i++) if (s_q[i].mat == mat) break;
        if (i >= s_nq) continue;
        gDPPipeSync(gdl++);
        if (!s_texLod[mat]) {   /* load it now; take its real size / format / mip levels from the pool entry */
            struct tex *t;
            if ((u32)s_tex[mat].index < NUM_TEXTURES) texLoad((s32 *)&s_tex[mat], NULL);
            t = texFindInPool(kTexId[mat], NULL);
            if (t) {
                s_tex[mat].width = t->width; s_tex[mat].height = t->height; s_tex[mat].format = t->gbiformat; s_tex[mat].depth = t->depth;
                if (t->maxlod > 1) s_tex[mat].level = (u8)t->maxlod;
            }
            s_texLod[mat] = 1;
            printf(PG ": texture %d: %s, %dx%d fmt %d depth %d, %d mip levels\n", kTexId[mat], t ? "in the stage pool" : "NOT in the pool",
                   t ? t->width : 0, t ? t->height : 0, t ? (s32)t->gbiformat : -1, t ? (s32)t->depth : -1, t ? (s32)t->maxlod : 0);
        }
        texSelect(&gdl, &s_tex[mat], 1, 1, 0);
        gDPSetCombineLERP(gdl++, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE);
        gDPSetTextureFilter(gdl++, G_TF_BILERP);
        gDPSetTexturePersp(gdl++, G_TP_PERSP);
        gSPClearGeometryMode(gdl++, G_LIGHTING | G_TEXTURE_GEN | G_CULL_BOTH | G_FOG);
        gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
        gdl = emit(gdl, o, k, mat);
    }
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    if (belt) G.draws[0]++;
    if (shut) G.draws[1]++;
    if (slab) G.draws[2]++;
    if (!G.logged) { G.logged = 1; printf(PG ": first draw (room %d): %d quads, textures %d / %d via texSelect\n", room, s_nq, kTexId[1], kTexId[2]); }
    return gdl;
}
