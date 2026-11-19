/* Golden Gun headshot stage 2/3: neck stump + hanging shreds (stage 3
 * adds a blood texture on the cut, gravity-swung shreds, and real gib
 * meshes). The stump is drawn at the head-placeholder matrix. Stock
 * arrays and the ROM are not touched. */
#include "port_animext.h"
#include "port_anim_golden_stump_data.h"

#include <ultra64.h>
#include <PR/gbi.h>

#include "game/dyn.h"
#include "game/explosion.h"
#include "game/matrixmath.h"
#include "game/model.h"

extern Mtxf *modelFindNodeMtx(struct Model *model, struct ModelNode *node, s32 arg2);
extern s32 g_FogSkyIsEnabled;

/* Recolor a flying-particle quad to blood red, leaving its alpha. */
void portAnimGoldenTintVerts(Vtx *v, s32 n)
{
    s32 i;
    if (v == NULL || n <= 0)
        return;
    for (i = 0; i < n; i++) {
        s32 shade = (s32)v[i].v.cn[0]; /* stock is greyscale */
        s32 r, g, b;
        /* Keep a little variation so a burst isn't one flat colour. */
        r = 200 - (shade / 3);
        if (r < 120)
            r = 120;
        if (r > 255)
            r = 255;
        g = 12 + (shade / 16);
        b = 8 + (shade / 20);
        v[i].v.cn[0] = (u8)r;
        v[i].v.cn[1] = (u8)g;
        v[i].v.cn[2] = (u8)b;
        if (v[i].v.cn[3] == 0)
            v[i].v.cn[3] = 0xdc;
    }
}

void portAnimGoldenTintLastParticles(s32 count)
{
    s32 i;
    s32 idx;
    s32 cap;

    if (g_FlyingParticlesBuffer == NULL || count <= 0)
        return;
    cap = max_particles;
    if (cap <= 0)
        return;
    idx = g_NumParticleEntries;
    for (i = 0; i < count; i++) {
        idx--;
        if (idx < 0)
            idx = cap - 1;
        portAnimGoldenTintVerts(g_FlyingParticlesBuffer[idx].vertex_list, 4);
    }
}

static Gfx *emit_tris(Gfx *gdl, const u8 *idx, s32 ntri)
{
    s32 t;
    s32 loaded_base = -999;
    s32 loaded_n = 0;

    for (t = 0; t < ntri; t++) {
        s32 a = idx[t * 3 + 0];
        s32 b = idx[t * 3 + 1];
        s32 c = idx[t * 3 + 2];
        s32 lo, hi, base, n;
        lo = a;
        if (b < lo) lo = b;
        if (c < lo) lo = c;
        hi = a;
        if (b > hi) hi = b;
        if (c > hi) hi = c;
        /* Prefer a 32-vert window starting at a 16-aligned base that covers lo..hi. */
        /* Authored tris stay inside a 32-vert window (max span is 24). */
        base = lo;
        n = hi - lo + 1;
        if (n < 3)
            n = 3;
        if (!(loaded_base <= lo && (loaded_base + loaded_n) > hi)) {
            loaded_base = base;
            loaded_n = n;
            gSPVertex(gdl++, osVirtualToPhysical((void *)&port_golden_stump_vtx[base]), n, 0);
        }
        gSP1Triangle(gdl++, a - loaded_base, b - loaded_base, c - loaded_base, 0);
    }
    return gdl;
}

static Mtxf *golden_neck_mtx(ChrRecord *chr)
{
    Model *model;
    ModelNode *node;

    if (chr == NULL)
        return NULL;
    model = chr->model;
    if (model == NULL || model->obj == NULL || model->obj->Switches == NULL
        || model->obj->numSwitches <= 4)
        return NULL;
    node = model->obj->Switches[4];
    if (node == NULL)
        return NULL;
    return modelFindNodeMtx(model, node, 0);
}

Gfx *portAnimGoldenRenderStump(ChrRecord *chr, Gfx *gdl)
{
    Mtxf *neck;
    Mtx *mtx;

    if (gdl == NULL || chr == NULL)
        return gdl;
    if (!portAnimGoldenIsActive(chr))
        return gdl;
    portAnimGoldenStumpEnsure();
    neck = golden_neck_mtx(chr);
    if (neck == NULL)
        return gdl;
    mtx = dynAllocateMatrix();
    if (mtx == NULL)
        return gdl;
    matrix_4x4_f32_to_s32(neck->m, (s32 (*)[4])mtx);

    gDPPipeSync(gdl++);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_TEXTURE_GEN | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH | G_CULL_BACK);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(gdl++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    gSPMatrix(gdl++, osVirtualToPhysical((void *)mtx),
              G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);

    /* v25.1: clean cut - no swinging shreds, no blood on the cut, and no
     * gibs / pool any more (portAnimGoldenHeadshot spawns none). */
    gdl = portAnimGoldenS3RenderStump(gdl);
    return portAnimGoldenRestoreModes(gdl);
}

void portAnimGoldenPriorMode(s32 *fog, s32 *two_cycle)
{
    s32 on = (g_FogSkyIsEnabled != 0);
    if (fog)
        *fog = on;
    if (two_cycle)
        *two_cycle = on;
}

Gfx *portAnimGoldenRestoreModes(Gfx *gdl)
{
    s32 fog;
    s32 two_cycle;

    if (gdl == NULL)
        return gdl;
    /* Derive cycle, fog bit and render mode from the level fog flag,
     * not a hard-coded 2-cycle+fog assumption. */
    portAnimGoldenPriorMode(&fog, &two_cycle);
    (void)two_cycle;
    /* fog and two_cycle stay in lockstep: foggy levels keep the chr
     * 2-cycle FOG_PRIM_A path; fogless levels restore 1-cycle OPA and
     * leave G_FOG off. */
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(gdl++, G_TEXTURE_GEN);
    if (fog) {
        gSPSetGeometryMode(gdl++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH
                           | G_CULL_BACK | G_LIGHTING | G_FOG);
        gDPSetCycleType(gdl++, G_CYC_2CYCLE);
        gDPSetCombineLERP(gdl++,
            TEXEL0, ENVIRONMENT, SHADE_ALPHA, ENVIRONMENT,
            TEXEL0, ENVIRONMENT, SHADE, ENVIRONMENT,
            COMBINED, 0, SHADE, 0,
            0, 0, 0, COMBINED);
        gDPSetRenderMode(gdl++, G_RM_FOG_PRIM_A, G_RM_AA_ZB_OPA_SURF2);
    } else {
        gSPClearGeometryMode(gdl++, G_FOG);
        gSPSetGeometryMode(gdl++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH
                           | G_CULL_BACK | G_LIGHTING);
        gDPSetCycleType(gdl++, G_CYC_1CYCLE);
        gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
        gDPSetRenderMode(gdl++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    }
    return gdl;
}
