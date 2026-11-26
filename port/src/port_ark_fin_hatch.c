/* Facility Finale package 1.2: square floor vent hatch in the middle of Facility room 60 (runtime 196) with a
 * recessed vent shaft underneath. Runtime geometry only (vertex-coloured quads, no ROM data):
 *   - a steel frame flush around the opening and a slatted lid hinged on its north edge;
 *   - when open, the shaft: four ribbed steel walls fading dark toward the bottom, the bottom and the duct mouth.
 * The BG floor of room 60 is drawn over the shaft unless something keeps it out: right before room 60's
 * primary list (bg.c hook portArkRoomPreDraw, BG projection, room matrix) the shaft is drawn first and then an
 * invisible quad at floor level writes depth only, so the floor triangles inside the opening fail the depth test
 * (GL_LESS) and the shaft shows through - no void, no skybox. Chrs in the room are drawn before this (prop pass
 * 0), so Alec inside the shaft stays visible. The lid / frame sit a hair above the floor (no z-fight).
 * The hatch has no collision (Bond and Alec walk over it; nothing can trap them). */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern float cosf(float);
extern float sinf(float);
extern char *getenv(const char *);
#include "bondtypes.h"
#include "game/bg.h"
#include "game/bgfog.h"
#include "game/bgroomtrans.h"
#include "game/dyn.h"
#include "game/stan.h"
#include "game/matrixmath.h"
#include "port_ark_geo.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_hatch.h"

extern f32 get_room_data_float2(void);
extern Mtx *dynAllocateMatrix(void);
#define FH "ark: facend: hatch"
#define FH_FXS 8.0f       /* vertex units per BG unit (sub-unit offsets survive the s16) */
#define FH_LIFT 0.25f     /* auth: frame / closed lid above the floor */
#define FH_PUNCH 0.12f    /* auth: the depth-only quad above the floor */

static struct {
    s32 armed, state, t, draws, found;
    f32 ang;              /* degrees */
    f32 cx, cz, fy;       /* auth */
} H;

void facend_hatch_reset(void) { memset(&H, 0, sizeof H); }
s32 facend_hatch_armed(void) { return H.armed; }
s32 facend_hatch_state(void) { return H.state; }
f32 facend_hatch_angle(void) { return H.ang; }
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
    printf(FH ": centre %.1f %.1f, floor %.2f (room %d), opening %.0f x %.0f auth, shaft %.0f deep\n", H.cx, H.cz, H.fy, (s32)t->room,
           2 * FACEND_HATCH_HALF, 2 * FACEND_HATCH_HALF, FACEND_HATCH_DEPTH);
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
    H.armed = 1;
    findFloor();
    printf(FH ": armed, closed\n");
}
void facend_hatch_open(const char *why)
{
    if (!H.armed || H.state) return;
    H.state = 1; H.t = 0;
    printf(FH ": opening (%s)\n", why ? why : "");
}
void facend_hatch_tick(s32 dt)
{
    f32 u;
    if (!H.armed || H.state != 1 || dt <= 0) return;
    H.t += dt;
    u = (f32)H.t / FACEND_HATCH_OPEN_TICKS;
    if (u >= 1.0f) { u = 1.0f; H.state = 2; printf(FH ": open (%.0f deg), stays open\n", FACEND_HATCH_OPEN_DEG); }
    u = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);   /* ease out: a heavy lid thrown up */
    H.ang = FACEND_HATCH_OPEN_DEG * u;
}

/* ------------------------------------------------------------------ geometry */
#define FH_MAXQ 96
typedef struct { f32 p[4][3]; u8 c[4][3]; u8 inv; } FHQuad;
static FHQuad s_q[FH_MAXQ];
static s32 s_nq;

static void q4(const f32 a[3], const f32 b[3], const f32 c[3], const f32 d[3], const u8 ca[3], const u8 cb[3])
{   /* a, b: first edge with colour ca; c, d: second edge with colour cb */
    FHQuad *q;
    if (s_nq >= FH_MAXQ) return;
    q = &s_q[s_nq++];
    memcpy(q->p[0], a, 12); memcpy(q->p[1], b, 12); memcpy(q->p[2], c, 12); memcpy(q->p[3], d, 12);
    memcpy(q->c[0], ca, 3); memcpy(q->c[1], ca, 3); memcpy(q->c[2], cb, 3); memcpy(q->c[3], cb, 3);
    q->inv = 0;
}
static void boxXZ(f32 x0, f32 x1, f32 z0, f32 z1, f32 y, const u8 col[3])
{
    f32 a[3] = { x0, y, z0 }, b[3] = { x1, y, z0 }, c[3] = { x1, y, z1 }, d[3] = { x0, y, z1 };
    q4(a, b, c, d, col, col);
}
static void shade(u8 o[3], const u8 a[3], const u8 b[3], f32 u)
{
    s32 i;
    for (i = 0; i < 3; i++) o[i] = (u8)(a[i] + (b[i] - a[i]) * u + 0.5f);
}

/* the lid: a plate on the hinge (north edge), rotated by ang about the hinge line */
static void lidPt(f32 x, f32 dz, f32 dy, f32 hz, f32 hy, f32 ca, f32 sa, f32 o[3])
{
    o[0] = x;
    o[1] = hy - dz * sa + dy * ca;
    o[2] = hz + dz * ca - dy * sa;
}
static void buildLid(void)
{
    static const u8 top[3] = { 132, 138, 140 }, slat[3] = { 64, 68, 72 }, under[3] = { 52, 54, 57 }, edge[3] = { 92, 96, 100 };
    f32 L = FACEND_HATCH_HALF + FACEND_HATCH_FRAME * 0.5f, th = 0.9f;
    f32 hz = H.cz + L, hy = H.fy + FH_LIFT, a = H.ang * 0.0174533f, ca = cosf(a), sa = sinf(a);
    f32 x0 = H.cx - L, x1 = H.cx + L, P[8][3];
    s32 k;
    /* corners: dz in [-2L, 0], dy in [0, th] */
    lidPt(x0, -2 * L, th, hz, hy, ca, sa, P[0]); lidPt(x1, -2 * L, th, hz, hy, ca, sa, P[1]);
    lidPt(x1, 0, th, hz, hy, ca, sa, P[2]);      lidPt(x0, 0, th, hz, hy, ca, sa, P[3]);
    lidPt(x0, -2 * L, 0, hz, hy, ca, sa, P[4]);  lidPt(x1, -2 * L, 0, hz, hy, ca, sa, P[5]);
    lidPt(x1, 0, 0, hz, hy, ca, sa, P[6]);       lidPt(x0, 0, 0, hz, hy, ca, sa, P[7]);
    q4(P[0], P[1], P[2], P[3], top, top);        /* top */
    q4(P[4], P[5], P[6], P[7], under, under);    /* underside */
    q4(P[0], P[1], P[5], P[4], edge, edge);      /* free edge */
    q4(P[3], P[0], P[4], P[7], edge, edge);
    q4(P[1], P[2], P[6], P[5], edge, edge);
    for (k = 0; k < 6; k++) {   /* six vent slats across the top (dark, a hair proud of it) */
        f32 d0 = -2 * L + 2 * L * (k + 0.85f) / 6.6f, d1 = d0 + 2 * L * 0.075f, A[3], B[3], C[3], D[3];
        lidPt(x0 + 1.4f, d0, th + 0.08f, hz, hy, ca, sa, A); lidPt(x1 - 1.4f, d0, th + 0.08f, hz, hy, ca, sa, B);
        lidPt(x1 - 1.4f, d1, th + 0.08f, hz, hy, ca, sa, C); lidPt(x0 + 1.4f, d1, th + 0.08f, hz, hy, ca, sa, D);
        q4(A, B, C, D, slat, slat);
    }
    {   /* two hinge knuckles */
        f32 A[3], B[3], C[3], D[3];
        for (k = 0; k < 2; k++) {
            f32 xa = k ? x1 - 5.0f : x0 + 2.0f, xb = xa + 3.0f;
            A[0] = xa; A[1] = hy + 0.05f; A[2] = hz + 0.9f; B[0] = xb; B[1] = A[1]; B[2] = A[2];
            C[0] = xb; C[1] = hy + 1.3f; C[2] = hz + 0.9f; D[0] = xa; D[1] = C[1]; D[2] = C[2];
            q4(A, B, C, D, slat, slat);
        }
    }
}
static void buildFrame(void)
{
    static const u8 fr[3] = { 84, 88, 93 };
    f32 h = FACEND_HATCH_HALF, w = FACEND_HATCH_FRAME, y = H.fy + FH_LIFT * 0.6f;
    boxXZ(H.cx - h - w, H.cx + h + w, H.cz + h, H.cz + h + w, y, fr);   /* north */
    boxXZ(H.cx - h - w, H.cx + h + w, H.cz - h - w, H.cz - h, y, fr);   /* south */
    boxXZ(H.cx - h - w, H.cx - h, H.cz - h, H.cz + h, y, fr);           /* west */
    boxXZ(H.cx + h, H.cx + h + w, H.cz - h, H.cz + h, y, fr);           /* east */
}
static void buildShaft(void)
{
    static const u8 top[3] = { 112, 117, 122 }, bot[3] = { 16, 17, 20 }, floorC[3] = { 9, 10, 12 }, duct[3] = { 3, 3, 4 };
    f32 h = FACEND_HATCH_HALF, y0 = H.fy, y1 = H.fy - FACEND_HATCH_DEPTH;
    f32 cx[4][2] = { { -h, -h }, { -h, h }, { h, h }, { h, -h } };   /* wall corner pairs (x, z offsets): W, N, E, S */
    s32 w, b, nb = 6;
    for (w = 0; w < 4; w++) {
        s32 n = (w + 1) & 3;
        for (b = 0; b < nb; b++) {   /* bands: ribbed panels, darker every other band, fading down */
            f32 ya = y0 - (y0 - y1) * b / nb, yb = y0 - (y0 - y1) * (b + 1) / nb, A[3], B[3], C[3], D[3];
            u8 ca[3], cb[3];
            f32 k = (b & 1) ? 0.82f : 1.0f, ua = (f32)b / nb, ub = (f32)(b + 1) / nb;
            shade(ca, top, bot, ua); shade(cb, top, bot, ub);
            ca[0] = (u8)(ca[0] * k); ca[1] = (u8)(ca[1] * k); ca[2] = (u8)(ca[2] * k);
            cb[0] = (u8)(cb[0] * k); cb[1] = (u8)(cb[1] * k); cb[2] = (u8)(cb[2] * k);
            if (w == 1 || w == 3) { ca[0] = (u8)(ca[0] * 0.9f); cb[0] = (u8)(cb[0] * 0.9f); ca[1] = (u8)(ca[1] * 0.9f); cb[1] = (u8)(cb[1] * 0.9f); ca[2] = (u8)(ca[2] * 0.9f); cb[2] = (u8)(cb[2] * 0.9f); }
            A[0] = H.cx + cx[w][0]; A[1] = ya; A[2] = H.cz + cx[w][1];
            B[0] = H.cx + cx[n][0]; B[1] = ya; B[2] = H.cz + cx[n][1];
            C[0] = B[0]; C[1] = yb; C[2] = B[2];
            D[0] = A[0]; D[1] = yb; D[2] = A[2];
            q4(A, B, C, D, ca, cb);
        }
    }
    boxXZ(H.cx - h, H.cx + h, H.cz - h, H.cz + h, y1, floorC);
    {   /* the duct mouth low in the west wall (the long vent leads west / back into the level, bonus 5.1) */
        f32 A[3] = { H.cx - h + 0.15f, y1 + 13.0f, H.cz - 7.0f }, B[3] = { H.cx - h + 0.15f, y1 + 13.0f, H.cz + 7.0f };
        f32 C[3] = { H.cx - h + 0.15f, y1, H.cz + 7.0f }, D[3] = { H.cx - h + 0.15f, y1, H.cz - 7.0f };
        q4(A, B, C, D, duct, duct);
    }
    {   /* a ladder: rungs on the east wall (Alec's way up) */
        static const u8 rung[3] = { 70, 72, 70 };
        s32 r;
        for (r = 1; r <= 5; r++) {
            f32 y = y0 - 7.5f * r, A[3] = { H.cx + h - 0.6f, y, H.cz - 4.0f }, B[3] = { H.cx + h - 0.6f, y, H.cz + 4.0f };
            f32 C[3] = { H.cx + h - 0.6f, y - 0.8f, H.cz + 4.0f }, D[3] = { H.cx + h - 0.6f, y - 0.8f, H.cz - 4.0f };
            q4(A, B, C, D, rung, rung);
        }
    }
}
static void buildPunch(void)
{
    static const u8 k0[3] = { 0, 0, 0 };
    f32 h = FACEND_HATCH_HALF;
    boxXZ(H.cx - h, H.cx + h, H.cz - h, H.cz + h, H.fy + FH_PUNCH, k0);
    s_q[s_nq - 1].inv = 1;
}

static Gfx *emit(Gfx *gdl, s32 from, s32 to, const f32 o[3], f32 k)
{
    s32 i = from;
    while (i < to) {
        s32 n = to - i > 4 ? 4 : to - i, j, v;
        Vtx *vt = dynAllocateVertices(n * 4);
        if (!vt) break;
        for (j = 0; j < n; j++) for (v = 0; v < 4; v++) {
            Vtx *q = &vt[j * 4 + v];
            s32 a;
            for (a = 0; a < 3; a++) q->v.ob[a] = (s16)((s_q[i + j].p[v][a] * k - o[a]) * FH_FXS + (s_q[i + j].p[v][a] * k - o[a] >= 0 ? 0.5f : -0.5f));
            q->v.flag = 0; q->v.tc[0] = q->v.tc[1] = 0;
            q->v.cn[0] = s_q[i + j].c[v][0]; q->v.cn[1] = s_q[i + j].c[v][1]; q->v.cn[2] = s_q[i + j].c[v][2]; q->v.cn[3] = 0xff;
        }
        gSPVertex(gdl++, osVirtualToPhysical(vt), n * 4, 0);
        for (j = 0; j < n; j++) gSP2Triangles(gdl++, j * 4, j * 4 + 1, j * 4 + 2, 0, j * 4, j * 4 + 2, j * 4 + 3, 0);
        i += n;
    }
    return gdl;
}

Gfx *portArkRoomPreDraw(Gfx *gdl, s32 room)
{
    f32 o[3], k, mf[4][4];
    s32 i, j, nOpa, nInv;
    Mtx *m;
    if (!H.armed || room != FACEND_ROOM_HATCH || !findFloor()) return gdl;
    k = get_room_data_float2() * get_room_data_float1();   /* auth -> BG */
    if (k <= 0.0f) return gdl;
    o[0] = ptr_bgdata_room_fileposition_list[room].pos.x; o[1] = ptr_bgdata_room_fileposition_list[room].pos.y; o[2] = ptr_bgdata_room_fileposition_list[room].pos.z;
    s_nq = 0;
    if (H.state) buildShaft();
    buildFrame();
    buildLid();
    nOpa = s_nq;
    if (H.state) buildPunch();
    nInv = s_nq - nOpa;
    if (!(m = dynAllocateMatrix())) return gdl;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) mf[i][j] = i == j ? 1.0f : 0.0f;
    mf[0][0] = mf[1][1] = mf[2][2] = 1.0f / FH_FXS;
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4])m);
    gdl = applyRoomMatrixToDisplayList(gdl, room);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_NOPUSH);
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_TEXTURE_GEN | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    gdl = emit(gdl, 0, nOpa, o, k);
    if (nInv > 0) {   /* depth only: keeps room 60's floor out of the opening */
        gDPPipeSync(gdl++);
        gDPSetRenderMode(gdl++,
            Z_CMP | Z_UPD | IM_RD | CVG_DST_FULL | ZMODE_OPA | FORCE_BL | GBL_c1(G_BL_CLR_IN, G_BL_0, G_BL_CLR_MEM, G_BL_1MA),
            Z_CMP | Z_UPD | IM_RD | CVG_DST_FULL | ZMODE_OPA | FORCE_BL | GBL_c2(G_BL_CLR_IN, G_BL_0, G_BL_CLR_MEM, G_BL_1MA));
        gdl = emit(gdl, nOpa, s_nq, o, k);
    }
    gDPPipeSync(gdl++);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    H.draws++;
    return gdl;
}
