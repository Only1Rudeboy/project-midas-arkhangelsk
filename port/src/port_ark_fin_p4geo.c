/* Facility Finale package 4: runtime geometry - the conveyor of the bottling room (GM-23: rebuilt from scratch, one
 * belt "wie aus einem Guss"), the blown decoder-door slab (GM-23, Rudi t923u / t924u: no roller shutter over the
 * conveyor tunnel mouth any more - the belt runs out through the open passage, like the film). See
 * port_ark_fin_p4geo.h. Drawn from the one bg.c hook (portArkRoomPreDraw, port_ark_fin_hatch.c) right before the
 * owning room's opaque BG, in that room's matrix, with the stock ROM textures 677 (belt) and 915 (steel) loaded into
 * the stage pool by texSelect -> texLoad. Nothing of the ROM is copied or changed.
 *
 * GM-23 (Rudi t907u: "designe das foerderband von grund auf neu sodass es wie aus einem Guss aussieht - momentan
 * siehts komisch aus"). Before: the stock E-W belt of room 67 (orange 708 legs, rounded end roller at the wall
 * opening), a runtime run-on + slope + chute with a floating 915 body (no legs), and the stock N-S belt of room 66
 * (915 block legs, its own end roller and crossbar) - three styles, steps at the joints. Now: when rooms 66 / 67 load
 * their display list (bg.c -> portArkRoomGdl -> facend_p4geo_room_gdl) the stock belt triangles (textures 677 / 915
 * / 708 inside the belt volume only; walls, floor and the mouth surround stay) are cut out of the room DL in RAM, and
 * ONE conveyor is drawn along one path with one profile:
 *   path (stock Facility coordinates; centreline, belt surface height)
 *     S0  out of the niche: x 7532 .. 8121 at z -4711.5, y -417 (the stock E-W belt line; the niche back wall x 7532)
 *     S1  a 90-degree curve, centre (8121, -4811.5), radius 100 (inner rail 20, outer rail 180 from the centre)
 *     S2  the incline: z -4811.5 .. -5087 at x 8221, y -417 -> -449 (cosine eased, max 10 degrees)
 *     S3  the N-S run: z -5087 .. -6234 (the tunnel mouth, portal 97) at y -449 - exactly the stock N-S belt line,
 *         so its stock collision (Bond rides on it) and the 5.9 ride stay as they were
 *   profile (the stock belts' measures: belt 128 wide, rails 16 wide / 16 above the belt, body 48 below)
 *     belt surface 677 (dark rubber shade, the splice seams across the belt every 248 units), the side channels 915
 *     (top cap, chamfer, outer web with the texture's light top / dark bottom band, bottom flange, inner web), the
 *     return run 20 below the belt; a drum at each end (the belt wraps round it), bearing blocks on the outer webs;
 *     legs every ~240 units along the path (two posts flush with the outer webs, foot plates flush on the floor
 *     y -577, a cross tie) with a return idler under each; the niche part fades into the dark like the stock shading.
 *   The belt surface and the return run scroll with the 5.9 belt (80 auth/s) once it runs; still before that. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern float atan2f(float, float);
extern void *memset(void *, int, size_t);
extern float sinf(float);
extern float cosf(float);
extern float floorf(float);
extern float fabsf(float);
#include "bondtypes.h"
#include "game/bg.h"
#include "game/dyn.h"
#include "game/bgroomtrans.h"
#include "game/stan.h"
#include "game/player.h"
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
static const f32 kTexW[PGM_N] = { 32.0f, 64.0f, 32.0f }, kTexH[PGM_N] = { 32.0f, 32.0f, 32.0f };   /* whole repeats (s, t) */
static sImageTableEntry s_tex[PGM_N];
static s32 s_texLod[PGM_N];

static struct {
    s32 slabOn, slabRoom; f32 sx, sy, sz, shw, shh, syaw, stilt, sspin;
    s32 draws[3], logged;
    f32 phase; s32 running, runTicks;       /* the belt's travel (stock units, wrapped to one seam period) */
    s32 tvOn, tvRun;            /* arkcheck finbelt: view override */
    s32 beltFloorTicks;         /* GM-26: ticks Bond stood on the runtime belt surface */
} G;
/* the DL masks survive facend_p4geo_reset (a finale restart keeps the loaded room DLs): set on every DL load */
static struct { s32 loads, found, masked, applied; } s_mask[2];   /* [0] room 66, [1] room 67 */

void facend_p4geo_reset(void)
{
    s32 i;
    memset(&G, 0, sizeof G);
    memset(s_tex, 0, sizeof s_tex); memset(s_texLod, 0, sizeof s_texLod);
    for (i = 1; i < PGM_N; i++) { s_tex[i].index = kTexId[i]; s_tex[i].width = s_tex[i].height = 64; s_tex[i].format = G_IM_FMT_RGBA; s_tex[i].depth = G_IM_SIZ_16b; }
}
void facend_p4geo_slab(s32 on, f32 x, f32 y, f32 z, f32 halfW, f32 halfH, f32 yaw, f32 tilt, f32 spin, s32 roomDraw)
{
    G.slabOn = on; G.sx = x; G.sy = y; G.sz = z; G.shw = halfW; G.shh = halfH; G.syaw = yaw; G.stilt = tilt; G.sspin = spin; G.slabRoom = roomDraw;
}
s32 facend_p4geo_draws(s32 what) { return (what >= 0 && what < 3) ? G.draws[what] : 0; }
s32 facend_p4geo_belt_on(void) { return portArkLive() && portArkFull(); }

/* ------------------------------------------------------------------ the path (stock units) */
#define PB_HW      64.0f      /* half width of the belt surface */
#define PB_RO      80.0f      /* rail outer offset (rails 64 .. 80) */
#define PB_RT      16.0f      /* rail top above the belt */
#define PB_CH      2.0f       /* the rail's outer chamfer */
#define PB_BB      48.0f      /* body bottom below the belt */
#define PB_DR      10.0f      /* drum radius: the return run is 2 * PB_DR below the belt */
#define PB_FLOOR   (-577.0f)  /* the bottling-room / niche floor */
#define PB_YEW     (-417.0f)
#define PB_YNS     (-449.0f)
#define PB_X0      7532.0f    /* the niche back wall */
#define PB_ZEW     (-4711.5f)
#define PB_XC      8121.0f    /* the curve centre */
#define PB_ZC      (-4811.5f)
#define PB_R       100.0f
#define PB_XNS     8221.0f
#define PB_ZINC    (-5087.0f) /* the incline ends where the stock N-S belt started */
#define PB_ZEND    (-6234.0f) /* the tunnel mouth (portal 97): the belt runs on in the ark's tunnel room (ARK_R_F70CAP,
                                 * F70's stock section lofted to the Runway) - the same section at the mouth */
#define PB_ZROOM   (-5064.0f) /* room 67 | room 66 */
#define PB_XWALL   8080.0f    /* the niche opening in the hall's west wall */
#define PB_U0      (PB_XC - PB_X0)                     /* 589 */
#define PB_U1      (PB_U0 + 1.57079633f * PB_R)       /* 746.08 */
#define PB_U2      (PB_U1 + (PB_ZC - PB_ZINC))         /* 1021.58 */
#define PB_U3      (PB_U2 + (PB_ZINC - PB_ZEND))       /* 2168.58 */
#define PB_UT      (PB_DR + 2.0f)                      /* the tail drum's centre (2 off the back wall) */
#define PB_TL      0.129f     /* 677 texels per unit along the belt (the stock belts' 68.7 over 534) */
#define PB_SEAM    (32.0f / PB_TL)                     /* one 677 repeat along = one splice seam */
#define PB_TX      0.25f      /* 915 texels per unit */
#define PB_SPEED   (80.0f / (f32)ARK_FA)               /* the 5.9 belt: 80 auth/s in stock units */

/* centre (x, z), surface height y, unit heading (tx, tz) at arc length u */
static void pathAt(f32 u, f32 *x, f32 *z, f32 *y, f32 *tx, f32 *tz)
{
    if (u <= PB_U0) { *x = PB_X0 + u; *z = PB_ZEW; *y = PB_YEW; *tx = 1.0f; *tz = 0.0f; return; }
    if (u <= PB_U1) { f32 a = (u - PB_U0) / PB_R; *x = PB_XC + PB_R * sinf(a); *z = PB_ZC + PB_R * cosf(a); *y = PB_YEW; *tx = cosf(a); *tz = -sinf(a); return; }
    *x = PB_XNS; *tx = 0.0f; *tz = -1.0f; *z = PB_ZC - (u - PB_U1);
    if (u <= PB_U2) { f32 a = (u - PB_U1) / (PB_U2 - PB_U1); *y = PB_YEW + (PB_YNS - PB_YEW) * 0.5f * (1.0f - cosf(3.14159265f * a)); return; }
    *y = PB_YNS;
}
/* the stock point at arc length u, offset o to the outside (+: north on S0, east on S3), height h above the belt */
static void secPt(f32 u, f32 o, f32 h, f32 out[3])
{
    f32 x, z, y, tx, tz;
    pathAt(u, &x, &z, &y, &tx, &tz);
    out[0] = x - tz * o; out[1] = y + h; out[2] = z + tx * o;
}
/* the niche is dark (the stock E-W belt's shade ran from 0 at the back wall to full at the opening) */
static f32 lightAt(f32 u)
{
    f32 a;
    if (u >= PB_XWALL - PB_X0) return 1.0f;
    a = u / (PB_XWALL - PB_X0); if (a < 0.0f) a = 0.0f;
    return 0.08f + 0.92f * a * a * (3.0f - 2.0f * a);
}
static s32 roomOfZ(f32 z) { return z > PB_ZROOM ? 1 : 0; }

/* ------------------------------------------------------------------ the belt footprint (auth) */
/* two boxes in stock coordinates: the curve with the end of the niche run (x 8066 .. 8301, z -4811.5 .. -4631) and
 * the incline (x 8141 .. 8301, z -5111 .. -4811.5); the N-S run and the niche part have the stock collision */
static const f32 kFoot[2][4] = { { 8066.0f, 8301.0f, -4811.5f, -4631.0f }, { 8141.0f, 8301.0f, -5111.0f, -4811.5f } };
s32 facend_p4geo_belt_block(f32 x, f32 y, f32 z, f32 margin, f32 *ox, f32 *oz)
{
    s32 b;
    if (!facend_p4geo_belt_on()) return 0;
    if (y > FACEND_P4G_AY(-380.0f) || y < FACEND_P4G_AY(-600.0f) - 10.0f) return 0;   /* hall floor level only */
    for (b = 0; b < 2; b++) {
        f32 x0 = FACEND_P4G_AX(kFoot[b][0]) - margin, x1 = FACEND_P4G_AX(kFoot[b][1]) + margin;
        f32 z0 = FACEND_P4G_AZ(kFoot[b][2]) - margin, z1 = FACEND_P4G_AZ(kFoot[b][3]) + margin;
        if (x > x0 && x < x1 && z > z0 && z < z1) {
            /* the nearest free edge */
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

/* ------------------------------------------------------------------ GM-26 (Rudi t936u): the walkable belt */
/* the belt surface under (x, z) auth: the niche run, the 90-degree curve, the incline and the N-S run to the tunnel
 * mouth - the runtime pieces have no collision, so Bond's floor comes from here (bondview2.c, portArkBeltFloor).
 * 1 = on the surface (|lateral| <= half width), *y = its height (auth), *u = arc length (stock) */
s32 facend_p4geo_belt_surface(f32 x, f32 z, f32 *y, f32 *u)
{
    f32 sx = (f32)ARK_FSX + (x - (f32)ARK_AX) / (f32)ARK_FA, sz = (f32)ARK_FSZ + (z - (f32)ARK_AZ) / (f32)ARK_FA, uu = -1.0f, px, pz, py, tx, tz;
    if (!facend_p4geo_belt_on()) return 0;
    if (sx >= PB_X0 && sx <= PB_XC && fabsf(sz - PB_ZEW) <= PB_HW) uu = sx - PB_X0;
    else if (sx >= PB_XC && sz >= PB_ZC) {
        f32 dx = sx - PB_XC, dz = sz - PB_ZC, r = sqrtf(dx * dx + dz * dz);
        if (fabsf(r - PB_R) <= PB_HW) uu = PB_U0 + atan2f(dx, dz) * PB_R;
    } else if (fabsf(sx - PB_XNS) <= PB_HW && sz <= PB_ZC && sz >= PB_ZEND) uu = PB_U1 + (PB_ZC - sz);
    if (uu < 0.0f) return 0;
    pathAt(uu, &px, &pz, &py, &tx, &tz);
    if (y) *y = FACEND_P4G_AY(py);
    if (u) *u = uu;
    return 1;
}
/* the nearest point on the belt's centre strip (|lateral| <= half width - inset) to (x, z) auth, within reach;
 * the hop onto it from the floor beside it */
s32 facend_p4geo_belt_nearest(f32 x, f32 z, f32 reach, f32 inset, f32 *ox, f32 *oy, f32 *oz)
{
    f32 sx = (f32)ARK_FSX + (x - (f32)ARK_AX) / (f32)ARK_FA, sz = (f32)ARK_FSZ + (z - (f32)ARK_AZ) / (f32)ARK_FA;
    f32 bu = 0.0f, bd = 1e30f, u;
    f32 px, pz, py, tx, tz, lat, hw = PB_HW - inset / (f32)ARK_FA;
    if (!facend_p4geo_belt_on()) return 0;
    for (u = 0.0f; u <= PB_U3; u += 8.0f) {
        f32 d;
        pathAt(u, &px, &pz, &py, &tx, &tz);
        d = (px - sx) * (px - sx) + (pz - sz) * (pz - sz);
        if (d < bd) { bd = d; bu = u; }
    }
    if (sqrtf(bd) * (f32)ARK_FA > reach + PB_HW * (f32)ARK_FA) return 0;
    pathAt(bu, &px, &pz, &py, &tx, &tz);
    lat = (sx - px) * -tz + (sz - pz) * tx;   /* signed lateral offset (outside +) */
    if (lat > hw) lat = hw;
    if (lat < -hw) lat = -hw;
    if (ox) *ox = FACEND_P4G_AX(px - tz * lat);
    if (oz) *oz = FACEND_P4G_AZ(pz + tx * lat);
    if (oy) *oy = FACEND_P4G_AY(py);
    return 1;
}
/* bondview2.c bondviewUpdatePlayerY: the floor under Bond -> the belt surface when he is on it (his feet at or above
 * it, a step of 8 auth at most) - no-op elsewhere */
f32 portArkBeltFloor(f32 floorY)
{
    f32 s, y, feet;
    if (!g_CurrentPlayer || !facend_p4geo_belt_on() || facend_phase() == FACEND_PHASE_IDLE) return floorY;
    s = get_room_data_float2(); if (s < 0.0001f) s = 1.0f;
    if (!facend_p4geo_belt_surface(g_CurrentPlayer->field_488.collision_position.x / s, g_CurrentPlayer->field_488.collision_position.z / s, &y, NULL)) return floorY;
    y *= s;
    if (y <= floorY) return floorY;
    feet = g_CurrentPlayer->field_70;
    if (feet < y - 8.0f * s) return floorY;   /* below it (walking beside it on the floor): the side keeps him off */
    G.beltFloorTicks++;
    return y;
}
s32 facend_p4geo_belt_floor_ticks(void) { return G.beltFloorTicks; }

/* ------------------------------------------------------------------ the stock belt out of the room DLs */
/* stock-coordinate boxes (x0 x1, y0 y1, z0 z1) per room: everything of 677 / 915 / 708 completely inside is the
 * stock belt (room 67: the E-W belt in the niche with its 708 legs and the 677 stub at x 8125 .. 8141; room 66:
 * the N-S belt from its end roller at z -5111 / crossbar -5087 to the mouth). 915 elsewhere in room 66 (y > 0, the
 * upper level) is outside the boxes. */
static const f32 kCut[2][6] = { { 8135.0f, 8307.0f, -580.0f, -428.0f, -6236.0f, -5080.0f },
                                { 7525.0f, 8150.0f, -580.0f, -396.0f, -4800.0f, -4622.0f } };
static s32 cutTex(u32 t) { return t == 677 || t == 915 || t == 708; }
static u32 be32(const u8 *c) { return ((u32)c[0] << 24) | ((u32)c[1] << 16) | ((u32)c[2] << 8) | c[3]; }
static void wbe32(u8 *c, u32 w) { c[0] = (u8)(w >> 24); c[1] = (u8)(w >> 16); c[2] = (u8)(w >> 8); c[3] = (u8)w; }
s32 facend_p4geo_room_gdl(s32 room, u8 *dl, s32 len)
{
    s32 ri = room == FACEND_ROOM(66) ? 0 : room == FACEND_ROOM(67) ? 1 : -1, cache[16], i, nvtx, tex = 0, found = 0, cut = 0, other = 0;
    Vtx *vt;
    f32 k, ox, oy, oz;
    if (ri < 0 || !dl || len <= 0) return len;
    s_mask[ri].loads++; s_mask[ri].applied = 0; s_mask[ri].found = s_mask[ri].masked = 0;
    if (!facend_p4geo_belt_on()) return len;
    vt = g_BgRoomInfo[room].vertices;
    k = get_room_data_float2() * get_room_data_float1();
    if (!vt || k <= 0.0f) { printf(PG ": room %d DL: no vertices / room scale at load - stock belt left in, new belt off here\n", room); return len; }
    nvtx = (s32)(g_BgRoomInfo[room].usize_point_index_binary / 16);
    if (nvtx <= 0 || nvtx > 8192) nvtx = 8192;
    ox = ptr_bgdata_room_fileposition_list[room].pos.x; oy = ptr_bgdata_room_fileposition_list[room].pos.y; oz = ptr_bgdata_room_fileposition_list[room].pos.z;
    for (i = 0; i < 16; i++) cache[i] = -1;
    for (i = 0; i + 8 <= len; i += 8) {
        u8 *c = dl + i;
        u32 w0 = be32(c), w1 = be32(c + 4);
        u8 op = c[0];
        if (op == 0xb8) break;
        if (op == 0xc0) { tex = (s32)(w1 & 0xfff); continue; }
        if (op == 0x04) {
            s32 n = (s32)((w0 & 0xffff) / 16), d = (s32)((w0 >> 16) & 0xf), off = (s32)((w1 & 0xffffff) / 16), j;
            for (j = 0; j < n && d + j < 16; j++) cache[d + j] = (off + j < nvtx) ? off + j : -1;
            continue;
        }
        if (op == 0xb1 || op == 0xbf) {
            s32 t, nt = op == 0xb1 ? 4 : 1;
            for (t = 0; t < nt; t++) {
                s32 ix[3], j, in = 1, ok = 1;
                if (op == 0xb1) { ix[0] = (w1 >> (t * 8)) & 0xf; ix[1] = (w1 >> (t * 8 + 4)) & 0xf; ix[2] = (w0 >> (t * 4)) & 0xf; if (!ix[0] && !ix[1] && !ix[2]) continue; }
                else { ix[0] = ((w1 >> 16) & 0xff) / 10; ix[1] = ((w1 >> 8) & 0xff) / 10; ix[2] = (w1 & 0xff) / 10; if (!ix[0] && !ix[1] && !ix[2]) continue; }
                for (j = 0; j < 3; j++) {
                    s32 v = ix[j] < 16 ? cache[ix[j]] : -1;
                    f32 sx, sy, sz;
                    if (v < 0) { ok = 0; break; }
                    /* BG -> auth -> stock */
                    sx = (f32)ARK_FSX + ((vt[v].v.ob[0] + ox) / k - (f32)ARK_AX) / (f32)ARK_FA;
                    sy = ((vt[v].v.ob[1] + oy) / k - (f32)ARK_FY) / (f32)ARK_FA;
                    sz = (f32)ARK_FSZ + ((vt[v].v.ob[2] + oz) / k - (f32)ARK_AZ) / (f32)ARK_FA;
                    if (sx < kCut[ri][0] || sx > kCut[ri][1] || sy < kCut[ri][2] || sy > kCut[ri][3] || sz < kCut[ri][4] || sz > kCut[ri][5]) in = 0;
                }
                if (!ok) continue;
                if (!in || !cutTex((u32)tex)) { if (in) other++; continue; }
                found++;
                if (op == 0xb1) { w0 &= ~(0xfu << (t * 4)); w1 &= ~(0xffu << (t * 8)); }
                else w1 &= 0xff000000u;
                cut++;
            }
            wbe32(c, w0); wbe32(c + 4, w1);
        }
    }
    s_mask[ri].found = found; s_mask[ri].masked = cut; s_mask[ri].applied = cut > 0;
    printf(PG ": room %d (fac %d) DL load %d: %d stock belt triangle(s) cut out (%d other in the belt volume kept)%s\n", room, room - FACEND_ROOM(0),
           s_mask[ri].loads, cut, other, cut ? "" : " - NONE: the new belt stays off in this room");
    return len;
}

/* ------------------------------------------------------------------ quads (auth) */
typedef struct { f32 p[4][3]; f32 st[4][2]; u8 c[4][3]; u8 mat; s8 scroll; u8 room; } PGQuad;
#define PG_MAXQ 160
static PGQuad s_q[PG_MAXQ];   /* the per-frame pieces (the slab) */
static s32 s_nq;
#define PB_MAXQ 1100
static PGQuad s_bq[PB_MAXQ];  /* the conveyor, built once */
static s32 s_nbq, s_bBuilt, s_bOver, s_bRoomQ[2], s_drawsR[2];   /* s_bBuilt: 0 not yet, 2 built */
static PGQuad *qNew(void) { return s_nq < PG_MAXQ ? &s_q[s_nq++] : NULL; }
static void q4(const f32 a[3], const f32 b[3], const f32 c[3], const f32 d[3], const u8 ca[3], const u8 cb[3], s32 mat, f32 s0, f32 s1, f32 t0, f32 t1)
{
    PGQuad *q = qNew();
    if (!q) return;
    memcpy(q->p[0], a, 12); memcpy(q->p[1], b, 12); memcpy(q->p[2], c, 12); memcpy(q->p[3], d, 12);
    memcpy(q->c[0], ca, 3); memcpy(q->c[1], ca, 3); memcpy(q->c[2], cb, 3); memcpy(q->c[3], cb, 3);
    q->st[0][0] = s0; q->st[0][1] = t0; q->st[1][0] = s1; q->st[1][1] = t0; q->st[2][0] = s1; q->st[2][1] = t1; q->st[3][0] = s0; q->st[3][1] = t1;
    q->mat = (u8)mat; q->scroll = 0; q->room = 0;
}
/* stock-coordinate helpers */
static void S(f32 o[3], f32 x, f32 y, f32 z) { o[0] = FACEND_P4G_AX(x); o[1] = FACEND_P4G_AY(y); o[2] = FACEND_P4G_AZ(z); }
#define TX 0.25f    /* 915 texels per stock unit */
static void sQuad(f32 ax, f32 ay, f32 az, f32 bx, f32 by, f32 bz, f32 cx, f32 cy, f32 cz, f32 dx, f32 dy, f32 dz,
                  const u8 ca[3], const u8 cb[3], s32 mat, f32 s0, f32 s1, f32 t0, f32 t1)
{
    f32 A[3], B[3], C[3], D[3];
    S(A, ax, ay, az); S(B, bx, by, bz); S(C, cx, cy, cz); S(D, dx, dy, dz);
    q4(A, B, C, D, ca, cb, mat, s0, s1, t0, t1);
}

/* the conveyor: one quad from four stock points, a shade per corner, st per corner; its room by the mean z */
static void bQuad(const f32 a[3], const f32 b[3], const f32 c[3], const f32 d[3], const f32 sh[4], f32 base,
                  s32 mat, const f32 st[4][2], s32 scroll)
{
    PGQuad *q;
    const f32 *P[4];
    s32 v, j;
    if (s_nbq >= PB_MAXQ) { s_bOver++; return; }
    q = &s_bq[s_nbq++];
    P[0] = a; P[1] = b; P[2] = c; P[3] = d;
    for (v = 0; v < 4; v++) {
        f32 cc = base * sh[v];
        S(q->p[v], P[v][0], P[v][1], P[v][2]);
        q->st[v][0] = st[v][0]; q->st[v][1] = st[v][1];
        if (cc > 255.0f) cc = 255.0f;
        if (cc < 0.0f) cc = 0.0f;
        for (j = 0; j < 3; j++) { f32 cj = j == 2 ? cc * 1.04f + 2.0f : cc; q->c[v][j] = (u8)(cj > 255.0f ? 255.0f : cj); }   /* a cool steel tint like the stock 915 shades */
    }
    q->mat = (u8)mat; q->scroll = (s8)scroll;
    q->room = (u8)roomOfZ(0.25f * (a[2] + b[2] + c[2] + d[2]));
    s_bRoomQ[q->room]++;
}
/* a strip between two path stations (u0, u1) across two profile points (o0, h0) -> (o1, h1) */
static void strip(f32 u0, f32 u1, f32 o0, f32 h0, f32 o1, f32 h1, f32 base0, f32 base1, s32 mat, f32 sA, f32 sB, f32 tAlong, s32 scroll, s32 alongIsS)
{
    f32 a[3], b[3], c[3], d[3], sh[4], st[4][2], l0 = lightAt(u0), l1 = lightAt(u1);
    secPt(u0, o0, h0, a); secPt(u0, o1, h1, b); secPt(u1, o1, h1, c); secPt(u1, o0, h0, d);
    sh[0] = l0 * base0; sh[1] = l0 * base1; sh[2] = l1 * base1; sh[3] = l1 * base0;
    if (alongIsS) {   /* 915: s along the path, t across the profile */
        st[0][0] = u0 * tAlong; st[0][1] = sA; st[1][0] = u0 * tAlong; st[1][1] = sB;
        st[2][0] = u1 * tAlong; st[2][1] = sB; st[3][0] = u1 * tAlong; st[3][1] = sA;
    } else {          /* 677: s across the belt, t along it */
        st[0][0] = sA; st[0][1] = u0 * tAlong; st[1][0] = sB; st[1][1] = u0 * tAlong;
        st[2][0] = sB; st[2][1] = u1 * tAlong; st[3][0] = sA; st[3][1] = u1 * tAlong;
    }
    bQuad(a, b, c, d, sh, 1.0f, mat, st, scroll);
}
/* an axis-aligned-in-the-path-frame box: centre at path u, offset o, height range y0 .. y1 (absolute stock y),
 * half sizes along the path (ha) and across (hc); faces: 1 top, 2 bottom, 4 the four sides */
static void pbox(f32 u, f32 o, f32 y0, f32 y1, f32 ha, f32 hc, f32 base, s32 faces, f32 tScale)
{
    f32 x, z, y, tx, tz, c[8][3], sh[4] = { 1, 1, 1, 1 }, st[4][2];
    s32 i;
    f32 L = lightAt(u);
    pathAt(u, &x, &z, &y, &tx, &tz);
    for (i = 0; i < 8; i++) {
        f32 da = (i & 1) ? ha : -ha, dc = o + ((i & 2) ? hc : -hc);
        c[i][0] = x + tx * da - tz * dc; c[i][2] = z + tz * da + tx * dc; c[i][1] = (i & 4) ? y1 : y0;
    }
    for (i = 0; i < 4; i++) sh[i] = L;
#define STQ(w, h) do { st[0][0] = 0; st[0][1] = 0; st[1][0] = (w) * tScale; st[1][1] = 0; st[2][0] = (w) * tScale; st[2][1] = (h) * tScale; st[3][0] = 0; st[3][1] = (h) * tScale; } while (0)
    if (faces & 1) { STQ(2 * ha, 2 * hc); bQuad(c[4], c[5], c[7], c[6], sh, base, PGM_STEEL, st, 0); }
    if (faces & 2) { STQ(2 * ha, 2 * hc); bQuad(c[0], c[1], c[3], c[2], sh, base * 0.45f, PGM_STEEL, st, 0); }
    if (faces & 4) {
        f32 h = y1 - y0;
        STQ(2 * ha, h); bQuad(c[4], c[5], c[1], c[0], sh, base * 0.80f, PGM_STEEL, st, 0);   /* inner side (-o) */
        STQ(2 * ha, h); bQuad(c[6], c[7], c[3], c[2], sh, base * 0.92f, PGM_STEEL, st, 0);   /* outer side (+o) */
        STQ(2 * hc, h); bQuad(c[4], c[6], c[2], c[0], sh, base * 0.70f, PGM_STEEL, st, 0);   /* back (-u) */
        STQ(2 * hc, h); bQuad(c[5], c[7], c[3], c[1], sh, base * 1.00f, PGM_STEEL, st, 0);   /* front (+u) */
    }
#undef STQ
}
/* a roller across the belt: an n-sided prism, axis across the path at u, height hc (relative to the belt), radius r,
 * from offset -w to +w; mat / scroll for the belt wrap */
static void roller(f32 u, f32 hc, f32 r, f32 w, s32 n, f32 base)
{
    s32 i;
    for (i = 0; i < n; i++) {
        f32 a0 = 6.2831853f * i / n, a1 = 6.2831853f * (i + 1) / n, p[4][3], sh[4], st[4][2], L = lightAt(u);
        f32 du0 = r * sinf(a0), dh0 = r * cosf(a0), du1 = r * sinf(a1), dh1 = r * cosf(a1);
        secPt(u + du0, -w, hc + dh0, p[0]); secPt(u + du0, w, hc + dh0, p[1]); secPt(u + du1, w, hc + dh1, p[2]); secPt(u + du1, -w, hc + dh1, p[3]);
        sh[0] = sh[1] = sh[2] = sh[3] = L * (0.55f + 0.45f * (0.5f + 0.5f * cosf(0.5f * (a0 + a1))));
        st[0][0] = 0; st[0][1] = 2.0f * w * PB_TX; st[1][0] = 0; st[1][1] = 0; st[2][0] = 4; st[2][1] = 0; st[3][0] = 4; st[3][1] = 2.0f * w * PB_TX;
        bQuad(p[0], p[1], p[2], p[3], sh, base, PGM_STEEL, st, 0);
    }
}
/* the belt wrapping round a drum (centre u, axis PB_DR below the belt): dir +1 head (wraps forward), -1 tail */
static void drumWrap(f32 uc, s32 dir, s32 n)
{
    s32 i;
    for (i = 0; i < n; i++) {
        f32 a0 = 3.14159265f * i / n, a1 = 3.14159265f * (i + 1) / n, p[4][3], sh[4], st[4][2], L = lightAt(uc);
        f32 du0 = dir * PB_DR * sinf(a0), dh0 = -PB_DR + PB_DR * cosf(a0), du1 = dir * PB_DR * sinf(a1), dh1 = -PB_DR + PB_DR * cosf(a1);
        f32 t0 = (uc + dir * PB_DR * a0) * PB_TL, t1 = (uc + dir * PB_DR * a1) * PB_TL;   /* arc length on from the top tangent */
        secPt(uc + du0, -PB_HW, dh0, p[0]); secPt(uc + du0, PB_HW, dh0, p[1]); secPt(uc + du1, PB_HW, dh1, p[2]); secPt(uc + du1, -PB_HW, dh1, p[3]);
        sh[0] = sh[1] = sh[2] = sh[3] = L * (0.35f + 0.65f * (0.5f + 0.5f * cosf(0.5f * (a0 + a1))));
        st[0][0] = 0; st[0][1] = t0; st[1][0] = 64; st[1][1] = t0; st[2][0] = 64; st[2][1] = t1; st[3][0] = 0; st[3][1] = t1;
        bQuad(p[0], p[1], p[2], p[3], sh, 205.0f, PGM_BELT, st, 1);
    }
}
/* one leg station at path u: two posts under the side channels (flush with the outer webs), foot plates on the
 * floor, a cross tie, a return idler between the channels */
static void leg(f32 u)
{
    f32 x, z, y, tx, tz, yb;
    s32 sd;
    pathAt(u, &x, &z, &y, &tx, &tz);
    yb = y - PB_BB;                                                                 /* the channels' underside */
    for (sd = -1; sd <= 1; sd += 2) {
        f32 o = sd * (PB_RO - 6.0f);                                                 /* flush with the outer web */
        pbox(u, o, PB_FLOOR + 3.0f, yb, 6.0f, 6.0f, 150.0f, 4, PB_TX);              /* the post */
        pbox(u, o, PB_FLOOR, PB_FLOOR + 3.0f, 11.0f, 11.0f, 132.0f, 1 | 4, PB_TX);  /* the foot plate, flush on the floor */
    }
    pbox(u, 0.0f, PB_FLOOR + 26.0f, PB_FLOOR + 34.0f, 3.0f, 70.0f, 128.0f, 1 | 2 | 4, PB_TX);     /* the cross tie */
    roller(u, -2.0f * PB_DR - 4.5f, 4.0f, PB_HW - 1.0f, 6, 150.0f);                              /* the return idler */
}
/* the side channel between stations u0 .. u1 on side sd (+1 outer / -1 inner) */
static void channel(f32 u0, f32 u1, s32 sd)
{
    f32 i0 = sd * PB_HW, o1 = sd * (PB_RO - PB_CH), o2 = sd * PB_RO;
    /* inner web: from the body bottom up to the rail top, facing the belt */
    strip(u0, u1, i0, -PB_BB, i0, PB_RT, 108.0f, 150.0f, PGM_STEEL, 4.0f, 28.0f, PB_TX, 0, 1);
    /* top cap and the chamfer */
    strip(u0, u1, i0, PB_RT, o1, PB_RT, 214.0f, 214.0f, PGM_STEEL, 1.0f, 4.5f, PB_TX, 0, 1);
    strip(u0, u1, o1, PB_RT, o2, PB_RT - PB_CH, 184.0f, 184.0f, PGM_STEEL, 4.5f, 5.0f, PB_TX, 0, 1);
    /* outer web: the 915 bands top (light) -> bottom (dark) over its full height */
    strip(u0, u1, o2, PB_RT - PB_CH, o2, -PB_BB, 140.0f, 104.0f, PGM_STEEL, 0.0f, 32.0f, PB_TX, 0, 1);
    /* bottom flange */
    strip(u0, u1, o2, -PB_BB, i0, -PB_BB, 64.0f, 64.0f, PGM_STEEL, 29.0f, 31.0f, PB_TX, 0, 1);
}
static f32 s_bU[64]; static s32 s_nbU;
static void station(f32 u) { if (s_nbU < 64) s_bU[s_nbU++] = u; }
static void buildConveyor(void)
{
    static const f32 kLeg[] = { 118.0f, 318.0f, 500.0f, PB_U0 + 0.5f * (PB_U1 - PB_U0), PB_U1 + 148.5f, 1180.0f, 1420.0f, 1660.0f, 1900.0f, 2110.0f };
    s32 i, k;
    s_nbq = 0; s_bOver = 0; s_bRoomQ[0] = s_bRoomQ[1] = 0; s_nbU = 0;
    /* stations: the niche (the shade ramp), the curve (8 steps), the incline (6 steps + the room boundary), the run */
    station(0.0f); station(PB_UT);
    for (k = 1; k <= 6; k++) station(PB_UT + (PB_XWALL - PB_X0 - PB_UT) * k / 6.0f);
    station(PB_U0);
    for (k = 1; k <= 8; k++) station(PB_U0 + (PB_U1 - PB_U0) * k / 8.0f);
    for (k = 1; k <= 6; k++) {
        f32 u = PB_U1 + (PB_U2 - PB_U1) * k / 6.0f, ub = PB_U1 + (PB_ZC - PB_ZROOM);
        if (s_bU[s_nbU - 1] < ub - 0.5f && u > ub + 0.5f) station(ub);
        station(u);
    }
    station(1300.0f); station(1580.0f); station(1860.0f); station(PB_U3);
    for (i = 0; i + 1 < s_nbU; i++) {
        f32 u0 = s_bU[i], u1 = s_bU[i + 1];
        channel(u0, u1, 1); channel(u0, u1, -1);
        if (u0 >= PB_UT - 0.01f) {   /* to the mouth: the tunnel's belt carries on from there */
            /* the belt (dark rubber; splice seams every PB_SEAM) and its return run */
            strip(u0, u1, -PB_HW, 0.0f, PB_HW, 0.0f, 205.0f, 205.0f, PGM_BELT, 0.0f, 64.0f, PB_TL, 1, 0);
            strip(u0, u1, PB_HW, -2.0f * PB_DR, -PB_HW, -2.0f * PB_DR, 96.0f, 96.0f, PGM_BELT, 64.0f, 0.0f, PB_TL, -1, 0);
        }
    }
    /* the drums: belt wrap, the drum's steel ends inside the channels, bearing blocks on the outer webs */
    drumWrap(PB_UT, -1, 6);   /* the tail drum only: at the mouth the belt runs on into the tunnel */
    {
        f32 uc = PB_UT;
        s32 sd;
        for (sd = -1; sd <= 1; sd += 2) pbox(uc, sd * (PB_RO + 1.5f), -PB_DR - 7.0f + PB_YEW, -PB_DR + 7.0f + PB_YEW, 7.0f, 1.5f, 175.0f, 1 | 2 | 4, PB_TX);
    }
    /* no head drum, no end faces: at the mouth the belt, the rails and the return run hand over to the tunnel's belt
     * (ARK_R_F70CAP: F70's stock section, the same 128 belt / 16 rails at the same heights) without a joint */
    for (k = 0; k < (s32)(sizeof kLeg / sizeof kLeg[0]); k++) leg(kLeg[k]);
    s_bBuilt = 2;
    printf(PG ": conveyor built: %d quads (room 66 %d, room 67 %d), %d stations, %d legs, path %.1f units%s\n", s_nbq, s_bRoomQ[0], s_bRoomQ[1], s_nbU,
           (s32)(sizeof kLeg / sizeof kLeg[0]), PB_U3, s_bOver ? " - QUAD BUFFER FULL" : "");
}

/* the belt's travel: from the 5.9 escape tick (on = the belt runs) */
void facend_p4geo_belt_run(s32 on, s32 dt)
{
    G.running = on || (G.tvOn && G.tvRun);
    if (!G.running || dt <= 0) return;
    G.runTicks += dt;
    G.phase += PB_SPEED * (f32)dt / 60.0f;
    while (G.phase >= PB_SEAM) G.phase -= PB_SEAM;
}
void facend_p4geo_test_view(s32 on, s32 run) { G.tvOn = on; G.tvRun = run; }
void facend_p4geo_info(FacendP4GeoInfo *o)
{
    s32 r;
    memset(o, 0, sizeof *o);
    o->on = facend_p4geo_belt_on();
    for (r = 0; r < 2; r++) { o->masked[r] = s_mask[r].masked; o->found[r] = s_mask[r].found; o->loads[r] = s_mask[r].loads; o->quads[r] = s_bRoomQ[r]; o->drawsR[r] = s_drawsR[r]; } o->quadMax = PB_MAXQ; o->over = s_bOver;
    o->draws = G.draws[0]; o->running = G.running; o->runTicks = G.runTicks;
    o->phase = G.phase;
    o->travel = (f32)G.runTicks * PB_SPEED / 60.0f;
    o->pathLen = PB_U3;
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
/* emit the quads of one material from a list (room < 0: all; else the conveyor quads of that room); the belt's st
 * move by tOff (texels) on scroll +1 and back on -1; each quad's st drop whole texture repeats (small s10.5 values,
 * seamless: whole repeats only) */
static Gfx *emitList(Gfx *gdl, const f32 o[3], f32 k, s32 mat, const PGQuad *L, s32 nL, s32 room, f32 tOff)
{
    s32 i = 0;
    while (i < nL) {
        s32 idx[4], n = 0, j, v, m;
        Vtx *vt;
        for (; i < nL && n < 4; i++) if (L[i].mat == mat && (room < 0 || L[i].room == room)) idx[n++] = i;
        if (!n) break;
        if (!(vt = dynAllocateVertices(n * 4))) break;
        for (j = 0; j < n; j++) {
            const PGQuad *s = &L[idx[j]];
            f32 st[4][2], ms = 1e30f, mt = 1e30f, bs, bt;
            for (v = 0; v < 4; v++) {
                st[v][0] = s->st[v][0]; st[v][1] = s->st[v][1] - (f32)s->scroll * tOff;
                if (st[v][0] < ms) ms = st[v][0];
                if (st[v][1] < mt) mt = st[v][1];
            }
            bs = floorf(ms / kTexW[mat]) * kTexW[mat]; bt = floorf(mt / kTexH[mat]) * kTexH[mat];
            for (v = 0; v < 4; v++) {
                Vtx *q = &vt[j * 4 + v];
                s32 a;
                for (a = 0; a < 3; a++) q->v.ob[a] = s16c((s->p[v][a] * k - o[a]) * PG_FXS);
                q->v.flag = 0;
                q->v.tc[0] = s16c((st[v][0] - bs) * 32.0f); q->v.tc[1] = s16c((st[v][1] - bt) * 32.0f);
                q->v.cn[0] = s->c[v][0]; q->v.cn[1] = s->c[v][1]; q->v.cn[2] = s->c[v][2]; q->v.cn[3] = 0xff;
            }
        }
        gSPVertex(gdl++, osVirtualToPhysical(vt), n * 4, 0);
        for (m = 0; m < n; m++) gSP2Triangles(gdl++, m * 4, m * 4 + 1, m * 4 + 2, 0, m * 4, m * 4 + 2, m * 4 + 3, 0);
    }
    return gdl;
}

Gfx *facend_p4geo_draw(Gfx *gdl, s32 room)
{
    f32 o[3], k, mf[4][4];
    s32 i, j, mat, belt = 0, slab = 0, ri = room == FACEND_ROOM(66) ? 0 : room == FACEND_ROOM(67) ? 1 : room == FACEND_ROOM(70) ? 2 : -1;
    Mtx *m;
    if (!facend_p4geo_belt_on()) return gdl;
    if (ri < 0 && !(G.slabOn && room == G.slabRoom)) return gdl;
    k = get_room_data_float2() * get_room_data_float1();
    if (k <= 0.0f) return gdl;
    if (!s_bBuilt) buildConveyor();
    s_nq = 0;
    if (ri >= 0 && s_mask[ri].applied && s_bRoomQ[ri] > 0) belt = 1;   /* never on top of a stock belt that was not cut out */
    if (G.slabOn && room == G.slabRoom) { buildSlab(); slab = 1; }
    if (!s_nq && !belt) return gdl;
    o[0] = ptr_bgdata_room_fileposition_list[room].pos.x; o[1] = ptr_bgdata_room_fileposition_list[room].pos.y; o[2] = ptr_bgdata_room_fileposition_list[room].pos.z;
    if (!(m = dynAllocateMatrix())) return gdl;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) mf[i][j] = i == j ? 1.0f : 0.0f;
    mf[0][0] = mf[1][1] = mf[2][2] = 1.0f / PG_FXS;
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4])m);
    gdl = bgScissorCurrentPlayerViewDefault(gdl);   /* the previous room's portal scissor is still set: the z-buffer decides */
    gdl = applyRoomMatrixToDisplayList(gdl, room);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_NOPUSH);
    for (mat = PGM_N - 1; mat >= 1; mat--) {
        s32 any = 0;
        for (i = 0; i < s_nq && !any; i++) if (s_q[i].mat == mat) any = 1;
        if (belt) for (i = 0; i < s_nbq && !any; i++) if (s_bq[i].mat == mat && s_bq[i].room == ri) any = 1;
        if (!any) continue;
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
        if (belt) gdl = emitList(gdl, o, k, mat, s_bq, s_nbq, ri, G.phase * PB_TL);
        gdl = emitList(gdl, o, k, mat, s_q, s_nq, -1, 0.0f);
    }
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    if (belt) { G.draws[0]++; s_drawsR[ri]++; }
    if (slab) G.draws[2]++;
    if (!G.logged && belt) { G.logged = 1; printf(PG ": first conveyor draw (room %d): %d + %d quads, textures %d / %d via texSelect\n", room, s_bRoomQ[ri], s_nq, kTexId[1], kTexId[2]); }
    return gdl;
}

/* GM-26 tests: a point on the belt's centre line at path length u (stock units, 0 = the niche end), auth; the length */
s32 facend_p4geo_belt_point(f32 u, f32 *x, f32 *y, f32 *z)
{
    f32 px, pz, py, tx, tz;
    if (u < 0.0f) u = 0.0f;
    if (u > PB_U3) u = PB_U3;
    pathAt(u, &px, &pz, &py, &tx, &tz);
    if (x) *x = FACEND_P4G_AX(px);
    if (y) *y = FACEND_P4G_AY(py);
    if (z) *z = FACEND_P4G_AZ(pz);
    return facend_p4geo_belt_on();
}
f32 facend_p4geo_belt_len(s32 part) { return part == 0 ? PB_U0 : part == 1 ? PB_U1 : part == 2 ? PB_U2 : PB_U3; }
