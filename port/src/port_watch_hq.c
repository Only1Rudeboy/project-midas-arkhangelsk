/**
 * port_watch_hq.c - v4r/v4s/v4t: HQ watch (Omega Seamaster Professional 300M quartz,
 * ref. 2541.80, Bond's GoldenEye watch) for the raised watch arm.
 *
 * Only while HQ Mode is on (v14 portHqMode: midas.ini hq_mode, legacy train_textures, or
 * GE_TRAINV3TEX): the ROM watch (case/strap DL, face DL and the three hand
 * DLs of the watch arm model) is skipped and a new mesh is drawn in the same
 * matrices (arm root for the watch, the ROM hand matrices for the hands, so
 * time, animation, pose and the watch menu are untouched). Original mode
 * draws exactly the ROM model. Mesh: port_watch_hq_mesh.h (gen_mesh.py);
 * dial + bezel picture: port_watch_hq_face.rgb (gen_face.py), uploaded at
 * full size through a 32x32 key texture (portWatchHqTex, gfx_pc ge_upload).
 */
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include <PR/gbi.h>
#include <stdlib.h>
#include "port_watch_hq_mesh.h"
#include "game/image.h"

extern void *portAllocHigh(u32 size);
extern int portSwitch(const char *key);
extern Mtx *dynAllocateMatrix(void);
extern void matrix_4x4_f32_to_s32(f32 mf[4][4], s32 ms[4][4]);
extern void portConLogf(const char *fmt, ...);

#define WHQ_TEXN 1024
#if defined(_WIN32) && !defined(_WIN64)
#define WHQ_SYM "_sWhqFace"
#define WHQ_SEC ".section .rdata,\"dr\"\n"
#else
#define WHQ_SYM "sWhqFace"
#define WHQ_SEC ".section .rodata\n"
#endif
__asm__(WHQ_SEC ".balign 16\n.globl " WHQ_SYM "\n" WHQ_SYM ":\n.incbin \"" WHQ_FACE_PATH "\"\n.text\n");
extern const u8 sWhqFace[WHQ_TEXN * WHQ_TEXN * 3];

static Vtx *sVtx;
static Gfx *sPartDl[WHQ_NPART];
static u16 *sKey;           /* 32x32 RGBA16 stand-in the renderer keys the HQ picture on */
static u8 *sRgba;           /* render thread: the picture as RGBA8 */
static s32 sReady = -1;
s32 g_portWatchHqActive;
static ModelNode *sSkip[5];
static ModelFileHeader *sHdr;

static s32 whqInit(void)
{
    s32 i, p;
    if (sReady >= 0) return sReady;
    sReady = 0;
    sVtx = (Vtx *) portAllocHigh(sizeof(Vtx) * WHQ_NVTX);
    sKey = (u16 *) portAllocHigh(32 * 32 * 2);
    if (sVtx == NULL || sKey == NULL) return 0;
    for (i = 0; i < 32 * 32; i++) sKey[i] = (u16) (0x2A55 ^ (i * 0x9E37));   /* unique content */
    for (i = 0; i < WHQ_NVTX; i++)
    {
        Vtx_t *v = &sVtx[i].v;
        v->ob[0] = sWhqVtx[i][0]; v->ob[1] = sWhqVtx[i][1]; v->ob[2] = sWhqVtx[i][2];
        v->flag = 0; v->tc[0] = sWhqVtx[i][3]; v->tc[1] = sWhqVtx[i][4];
        v->cn[0] = sWhqCol[i][0]; v->cn[1] = sWhqCol[i][1]; v->cn[2] = sWhqCol[i][2]; v->cn[3] = 255;
    }
    for (p = 0; p < WHQ_NPART; p++)
    {
        s32 n = 1, b;
        Gfx *g;
        for (b = sWhqPart[p].first; b < sWhqPart[p].first + sWhqPart[p].count; b++) n += 1 + sWhqBatch[b][3];
        g = sPartDl[p] = (Gfx *) portAllocHigh(sizeof(Gfx) * n);
        if (g == NULL) return 0;
        for (b = sWhqPart[p].first; b < sWhqPart[p].first + sWhqPart[p].count; b++)
        {
            s32 t;
            gSPVertex(g++, &sVtx[sWhqBatch[b][0]], sWhqBatch[b][1], 0);
            for (t = sWhqBatch[b][2]; t < sWhqBatch[b][2] + sWhqBatch[b][3]; t++)
                gSP1Triangle(g++, sWhqTri[t][0], sWhqTri[t][1], sWhqTri[t][2], 0);
        }
        gSPEndDisplayList(g++);
    }
    portConLogf("ge: watch: HQ Seamaster ready (%d verts, %d tris)\n", WHQ_NVTX, WHQ_NTRI);
    sReady = 1;
    return 1;
}

/* HQ = the same live switch as the HQ (Train) textures, on every level */
static s32 whqOn(void)
{
    extern s32 portHqMode(void);   /* v14: port_hqmode.c, env GE_TRAINV3TEX still wins */
    return portHqMode();
}

static ModelNode *childDl(ModelNode *n)
{
    if (n == NULL || n->Child == NULL || (n->Child->Opcode & 0xff) != MODELNODE_OPCODE_DL) return NULL;
    return n->Child;
}

/* before the arm subdraw: 1 = HQ watch replaces the ROM one this frame */
s32 portWatchHqBegin(ModelFileHeader *h)
{
    ModelNode *cs;
    s32 k;
    g_portWatchHqActive = 0;
    if (h == NULL || h->numSwitches < 4 || h->numMatrices < 4 || !whqOn() || !whqInit()) return 0;
    /* the watch nodes, found once per model (a hidden switch unlinks its
     * child while the watch menu is open, so look while it is attached) */
    if (h != sHdr)
    {
        ModelNode *f[5];
        for (k = 0; k < 4; k++)
            if ((f[k] = childDl(h->Switches[k])) == NULL) return 0;
        cs = h->Switches[3]->Prev;
        if (cs == NULL || (cs->Opcode & 0xff) != MODELNODE_OPCODE_DL || cs->Data == NULL
            || cs->Data->DisplayList.numVertices < 100) return 0;
        f[4] = cs;
        for (k = 0; k < 5; k++) sSkip[k] = f[k];
        sHdr = h;
    }
    g_portWatchHqActive = 1;
    return 1;
}

s32 portWatchHqSkip(ModelNode *node)
{
    s32 k;
    for (k = 0; k < 5; k++) if (sSkip[k] == node) return 1;
    return 0;
}

static void mulf(f32 a[4][4], f32 b[4][4], f32 o[4][4])
{
    s32 i, j, k;
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
        {
            f32 s = 0.0f;
            for (k = 0; k < 4; k++) s += a[i][k] * b[k][j];
            o[i][j] = s;
        }
}

/* after the arm subdraw: draw the new watch in the arm's matrices */
static Gfx *whqEmit(Gfx *gdl, Mtx *m[4], s32 zcmp);

Gfx *portWatchHqDraw(Gfx *gdl, Mtxf *matrices, s32 face)
{
    static const f32 c[3] = { -419.4f, 152.24f, 32.18f };   /* ROM dial centre / hand pivot */
    Mtx *m[4];
    s32 k;
    if (!g_portWatchHqActive) return gdl;
    g_portWatchHqActive = 0;
    (void) face;   /* v4s: the dial, indices and hands show in the watch menu too (as the ROM hands/indices do) */
    for (k = 0; k < 4; k++)
    {
        f32 l[4][4] = { { 0 } }, o[4][4];
        l[0][0] = l[1][1] = l[2][2] = 1.0f / WHQ_Q; l[3][3] = 1.0f;
        if (k == 0) { l[3][0] = c[0]; l[3][1] = c[1]; l[3][2] = c[2]; }
        mulf(l, matrices[k].m, o);
        m[k] = dynAllocateMatrix();
        matrix_4x4_f32_to_s32(o, (s32 (*)[4]) m[k]);
    }
    return whqEmit(gdl, m, 0);
}

/* zcmp (laser view): hidden by the other hand, but no depth writes so the
 * back-to-front layers of the watch never fight each other */
static Gfx *whqEmit(Gfx *gdl, Mtx *m[4], s32 zcmp)
{
    s32 p;
    gDPPipeSync(gdl++);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    if (zcmp) { gDPSetRenderMode(gdl++, G_RM_AA_ZB_OPA_SURF & ~Z_UPD, G_RM_AA_ZB_OPA_SURF2 & ~Z_UPD); }
    else { gDPSetRenderMode(gdl++, G_RM_AA_OPA_SURF, G_RM_AA_OPA_SURF2); }
    gSPClearGeometryMode(gdl++, G_ZBUFFER | G_LIGHTING | G_FOG | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR | G_CULL_BOTH);
    if (zcmp) { gSPSetGeometryMode(gdl++, G_ZBUFFER); }
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_CULL_BACK);
    gDPSetTexturePersp(gdl++, G_TP_PERSP);
    gDPSetTextureFilter(gdl++, G_TF_BILERP);
    gDPSetTextureLUT(gdl++, G_TT_NONE);
    gDPSetTextureLOD(gdl++, G_TL_TILE);
    gDPSetTextureDetail(gdl++, G_TD_CLAMP);
    gDPSetTextureConvert(gdl++, G_TC_FILT);
    gDPSetCombineKey(gdl++, G_CK_NONE);
    gDPSetAlphaCompare(gdl++, G_AC_NONE);
    for (p = 0; p < WHQ_NPART; p++)
    {
        gSPMatrix(gdl++, m[sWhqPart[p].mtx], G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
        gDPPipeSync(gdl++);
        if (sWhqPart[p].tex)
        {
            gDPSetCombineMode(gdl++, G_CC_MODULATERGB, G_CC_MODULATERGB);
            gSPTexture(gdl++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
            gDPLoadTextureBlock(gdl++, sKey, G_IM_FMT_RGBA, G_IM_SIZ_16b, 32, 32, 0,
                                G_TX_CLAMP, G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
        }
        else
        {
            gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
            gSPTexture(gdl++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
        }
        gSPDisplayList(gdl++, sPartDl[p]);
    }
    gDPPipeSync(gdl++);
    gSPClearGeometryMode(gdl++, G_CULL_BOTH);
    gSPTexture(gdl++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
    return gdl;
}

/* ---- v4s: the laser watch (first-person ITEM_WATCHLASER view) ----
 * Its ROM watch is part of the hand display lists, so (HQ only) those lists
 * are drawn from a copy without the watch triangles (watch textures 1501-1507,
 * plus anything else inside the dial), and the HQ mesh is drawn in the dial
 * frame measured from the ROM laser model (model space, render_pos[0]). */
#define WHL_NSLOT 8
static const f32 sLX[3] = { -0.460669f, 0.447261f, 0.766643f };   /* 3 o'clock */
static const f32 sLY[3] = { 0.000919f, 0.863993f, -0.503503f };   /* out of the dial */
static const f32 sLZ[3] = { -0.887571f, -0.231244f, -0.398426f }; /* 6 o'clock */
static const f32 sLO[3] = { -2.106736f, 81.134589f, 81.691452f }; /* hand pivot */
static const f32 sLC[3] = { -2.106667f, 81.2f, 81.653333f };      /* dial centre */
#define WHL_S 0.0996149f    /* laser / arm model size */
#define WHL_R2 (21.0f * 21.0f)
static struct { Gfx *src, *dst; } sLSlot[WHL_NSLOT];
static struct { ModelRoData_DisplayListRecord *rec; Gfx *orig; } sLSwap[WHL_NSLOT];
static s32 sLNSwap;
static s32 sLRing;
static s32 sLActive;

extern struct texpool *portModelTexPool(void);
extern struct tex *texFindInPool(s32 texturenum, struct texpool *pool);
extern void matrix_4x4_set_position_and_rotation_around_y(f32 *position, f32 angle, Mtxf *matrix);
extern s32 portWatchTime(void);

static s32 whlNear(ModelRoData_DisplayListRecord *rec, u32 seg, s32 *buf, s32 a)
{
    Vertex *v;
    f32 d[3];
    s32 i = buf[a];
    (void) seg;
    if (i < 0 || i >= rec->numVertices) return 0;
    v = &rec->Vertices[i];
    d[0] = v->coord.AsArray[0] - sLC[0]; d[1] = v->coord.AsArray[1] - sLC[1]; d[2] = v->coord.AsArray[2] - sLC[2];
    return d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < WHL_R2;
}

/* copy of a hand DL without the ROM watch triangles (NULL: nothing to drop) */
static Gfx *whlFilter(ModelRoData_DisplayListRecord *rec, uintptr_t *wtex, s32 nw)
{
    Gfx *g = rec->Primary, *out, *o;
    s32 n = 0, i, k, drop = 0, watchtex = 0, buf[64];
    uintptr_t vbase;
    for (k = 0; k < 64; k++) buf[k] = -1;
    while (n < 20000 && (g[n].words.w0 >> 24) != 0xB8) n++;
    if (n >= 20000) return NULL;
    o = out = (Gfx *) portAllocHigh(sizeof(Gfx) * (n + 1));
    if (out == NULL) return NULL;
    vbase = (uintptr_t) rec->Vertices - (uintptr_t) rec->BaseAddr;
    for (i = 0; i <= n; i++)
    {
        u32 op = g[i].words.w0 >> 24;
        Gfx c = g[i];
        if (op == 0xFD)
        {
            watchtex = 0;
            for (k = 0; k < nw; k++) if ((uintptr_t) g[i].words.w1 == wtex[k]) watchtex = 1;
        }
        else if (op == 0x04)
        {
            /* GE: w0 = 04 [n-1:4 | first:4 ... ] like the ROM dump; decode count/first */
            s32 cnt = ((g[i].words.w0 >> 20) & 0xf) + 1, first = (g[i].words.w0 >> 16) & 0xf;
            s32 idx = (s32) ((((uintptr_t) g[i].words.w1 & 0xffffff) - vbase) / sizeof(Vertex));
            for (k = 0; k < cnt && first + k < 64; k++) buf[first + k] = idx + k;
        }
        else if (op == 0xBF || op == 0xB1)
        {
            if (op == 0xBF)
            {
                s32 a = ((g[i].words.w1 >> 16) & 0xff) / 10, b = ((g[i].words.w1 >> 8) & 0xff) / 10, e = (g[i].words.w1 & 0xff) / 10;
                if (watchtex || (whlNear(rec, 0, buf, a) && whlNear(rec, 0, buf, b) && whlNear(rec, 0, buf, e)))
                { c.words.w0 = 0u; c.words.w1 = 0; drop++; }
            }
            else
            {
                /* TRI4: 4 slots; zero a slot (all indices 0 = degenerate, skipped) */
                u32 w0 = c.words.w0, w1 = c.words.w1;
                s32 t;
                for (t = 0; t < 4; t++)
                {
                    s32 a = (w1 >> (t * 8)) & 0xf, b = (w1 >> (t * 8 + 4)) & 0xf, e = (w0 >> (t * 4)) & 0xf;
                    if (a == 0 && b == 0 && e == 0) continue;
                    if (watchtex || (whlNear(rec, 0, buf, a) && whlNear(rec, 0, buf, b) && whlNear(rec, 0, buf, e)))
                    {
                        w1 &= ~(0xffu << (t * 8)); w0 &= ~(0xfu << (t * 4)); drop++;
                    }
                }
                c.words.w0 = w0; c.words.w1 = w1;
            }
        }
        *o++ = c;
    }
    if (drop == 0) return NULL;
    portConLogf("ge: watch: laser DL %p: %d ROM watch tris hidden\n", (void *) rec->Primary, drop);
    return out;
}

static void whlWalk(ModelNode *nd, uintptr_t *wtex, s32 nw)
{
    for (; nd != NULL; nd = nd->Next)
    {
        if ((nd->Opcode & 0xff) == MODELNODE_OPCODE_DL && nd->Data != NULL && sLNSwap < WHL_NSLOT)
        {
            ModelRoData_DisplayListRecord *rec = &nd->Data->DisplayList;
            Gfx *f = NULL;
            s32 k;
            if (rec->Primary == NULL || rec->Vertices == NULL) continue;
            for (k = 0; k < WHL_NSLOT; k++) if (sLSlot[k].src == rec->Primary) { f = sLSlot[k].dst; break; }
            if (k == WHL_NSLOT)
            {
                f = whlFilter(rec, wtex, nw);
                sLSlot[sLRing].src = rec->Primary; sLSlot[sLRing].dst = f;
                sLRing = (sLRing + 1) % WHL_NSLOT;
            }
            if (f != NULL)
            {
                sLSwap[sLNSwap].rec = rec; sLSwap[sLNSwap].orig = rec->Primary; sLNSwap++;
                rec->Primary = f;
            }
        }
        if (nd->Child) whlWalk(nd->Child, wtex, nw);
    }
}

/* before the laser-watch hand subdraw */
void portWatchHqLaserBegin(Model *model)
{
    uintptr_t wtex[8];
    s32 nw = 0, k;
    sLActive = 0; sLNSwap = 0;
    if (model == NULL || model->obj == NULL || model->obj->numMatrices < 1 || !whqOn() || !whqInit()) return;
    for (k = 1501; k <= 1507; k++)
    {
        struct tex *t = texFindInPool(k, portModelTexPool());
        if (t != NULL && t->data != NULL) wtex[nw++] = (uintptr_t) t->data;
    }
    if (nw == 0) return;
    whlWalk(model->obj->RootNode, wtex, nw);
    if (sLNSwap == 0) return;
    sLActive = 1;
}

/* after it: restore the ROM lists, draw the HQ watch (render_pos still model->view) */
Gfx *portWatchHqLaserDraw(Gfx *gdl, Model *model)
{
    Mtx *m[4];
    Mtxf r;
    f32 ang[4];
    s32 k, i, j, time, ts;
    f32 sa, ma, fr;
    for (k = 0; k < sLNSwap; k++) sLSwap[k].rec->Primary = sLSwap[k].orig;
    sLNSwap = 0;
    if (!sLActive) return gdl;
    sLActive = 0;
    /* hands from the mission watch time, as on the raised arm (bondview2) */
    time = portWatchTime();
    ts = time / 60;
    fr = ((f32) (time % 60)) / 60.0f;
    sa = (-(((f32) (ts % 60)) + fr) * M_TAU_F) / 60.0f;
    ma = ((-((f32) ((ts / 60) % 60))) * M_TAU_F) / 60.0f + sa / 60.0f;
    ang[0] = 0.0f;
    ang[1] = ((-((f32) ((ts / 3600) % 12))) * M_TAU_F) / 12.0f + ma / 12.0f + sa / 720.0f;
    ang[2] = ma; ang[3] = sa;
    for (k = 0; k < 4; k++)
    {
        f32 F[4][4], l[4][4] = { { 0 } }, t1[4][4], t2[4][4], zero[3] = { 0, 0, 0 };
        for (j = 0; j < 3; j++)
        {
            F[0][j] = WHL_S * sLX[j]; F[1][j] = WHL_S * sLY[j]; F[2][j] = WHL_S * sLZ[j]; F[3][j] = sLO[j];
        }
        F[0][3] = F[1][3] = F[2][3] = 0.0f; F[3][3] = 1.0f;
        l[0][0] = l[1][1] = l[2][2] = 1.0f / WHQ_Q; l[3][3] = 1.0f;
        if (k == 0) { for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) t1[i][j] = l[i][j]; }
        else
        {
            matrix_4x4_set_position_and_rotation_around_y(zero, ang[k], &r);
            mulf(l, r.m, t1);
        }
        mulf(t1, F, t2);
        mulf(t2, ((Mtxf *) model->render_pos)[0].m, t1);
        m[k] = dynAllocateMatrix();
        matrix_4x4_f32_to_s32(t1, (s32 (*)[4]) m[k]);
    }
    return whqEmit(gdl, m, 1);
}

/* render thread (gfx_pc ge_upload): the key texture -> the full HQ picture */
int portWatchHqTex(const void *addr, const unsigned char **out, unsigned *ow, unsigned *oh)
{
    s32 i;
    if (sKey == NULL || addr != (const void *) sKey) return 0;
    if (sRgba == NULL)
    {
        u8 *b = (u8 *) malloc(WHQ_TEXN * WHQ_TEXN * 4);
        if (b == NULL) return 0;
        for (i = 0; i < WHQ_TEXN * WHQ_TEXN; i++)
        {
            b[i * 4] = sWhqFace[i * 3]; b[i * 4 + 1] = sWhqFace[i * 3 + 1]; b[i * 4 + 2] = sWhqFace[i * 3 + 2]; b[i * 4 + 3] = 255;
        }
        sRgba = b;
    }
    *out = sRgba; *ow = WHQ_TEXN; *oh = WHQ_TEXN;
    return 1;
}
