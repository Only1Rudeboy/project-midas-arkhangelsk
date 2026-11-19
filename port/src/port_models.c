/**
 * port_models.c - optional replacement meshes for compiled-in models.
 *
 * A compiled-in model (assets/obseg/...Model.c, e.g. the PgoldeneyelogoZ title
 * logo) can be swapped for a denser mesh from
 *
 *     <exe dir>/Data/Models/<name>.obj      name = file name minus the P..Z
 *                                           wrapper, lower case
 *                                           (PgoldeneyelogoZ -> goldeneyelogo)
 *
 * at model load time. Only models with a single DL node are supported. The
 * new geometry is spliced into the original display list without changing
 * any render state:
 *
 *   The original DL is split into "sections". Each one is a run of state commands
 *   (othermode, combiner, texture, geometry mode, matrix ...), then geometry
 *   (G_VTX / TRI1 / TRI4). The OBJ assigns its faces to sections with
 *   "usemtl sec<N>_<lit|vcol>". The new top-level DL is
 *
 *     section 0 state, gSPDisplayList(body 0), section 1 state,
 *     gSPDisplayList(body 1), ..., original trailer, ENDDL
 *
 *   with the bodies built once in portAllocHigh memory (host pointers above
 *   0x10000000, as the renderer requires). The top-level DL stays small, so
 *   the per-load texture conversion copy (portConvertModelGdl) is as cheap as
 *   the stock one.
 *
 * OBJ conventions (see Data/Models/README in the release):
 *   v  x y z [r g b]   N64 model units; r g b 0..1 are the vertex colour
 *   vn x y z           the raw N64 normal / 127. It is not renormalised: the
 *                      length is part of the look, because texgen and lighting
 *                      read the s8 values
 *   usemtl secN_lit    vertex rgb := normal * 127 (lighting / texgen)
 *   usemtl secN_vcol   vertex rgb := colour * 255 (unlit vertex colour)
 *   f a//n b//n c//n   triangles, or polygons that get fan-split
 *
 * If the file is missing, the ROM model is used untouched.
 * GE_NOMODELS=1 disables replacement.
 */
#include <stdio.h>
extern int portSwitch(const char *key); /* port_switches.c: the midas.ini value */
#include "port_dev.h" /* v12: PORT_DEV_ENV */
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include <PR/gbi.h>
#include "port_hostptr.h"

/* The repo's include/ shadows the hosted <string.h>/<math.h> for C TUs with
 * minimal libultra stubs, so declare the few hosted functions used here
 * (an implicit int declaration would truncate pointer returns). */
extern void *memset(void *, int, size_t);
extern int   strcmp(const char *, const char *);
extern int   strncmp(const char *, const char *, size_t);
extern char *strstr(const char *, const char *);
extern char *strtok(char *, const char *);

extern const char *portRootPath(const char *name); /* main.c: <exe dir>/name */
extern void *portAllocHigh(u32 size);              /* pcsched.c */
extern void portConLogf(const char *fmt, ...);     /* port_console.c */

#define PORT_MODEL_DIR      "Data/Models"
#define PORT_MODEL_SECTIONS 8
#define PORT_MODEL_CACHE    8
#define PORT_MODEL_NODES    64
#define OP(g)               ((u8) ((g)->words.w0 >> 24))
#define OP_TRI4             0xB1

typedef struct
{
    char  name[64];
    Gfx  *origPrimary; /* the pristine compiled-in DL (key) */
    Gfx  *top;         /* replacement top-level DL, NULL = file absent/bad */
    Vtx  *verts;
    u32   numVerts;
    s32   precScale;   /* Vtx positions = model units x this (undone by a pushed scale matrix) */
    s32   tried;
    s32   multi;       /* OBJ addresses DL nodes by index ("usemtl dl<K>_sec<N>_...") */
    s32   nnodes;      /* multi: DL node count of the model */
    Gfx  *mtop[PORT_MODEL_NODES];   /* multi: per DL node, NULL = keep the ROM DL */
    Vtx  *mverts[PORT_MODEL_NODES];
    u32   mnum[PORT_MODEL_NODES];
} ModelRepl;

static ModelRepl s_Repl[PORT_MODEL_CACHE];

/* ---------------------------------------------------------------- OBJ --- */

typedef struct { s32 v, n, sec, lit, dl; } Corner;

typedef struct
{
    float *v;  s32 nv, cv;  /* xyz rgb per v (rgb = -1 when absent) */
    float *vn; s32 nn, cn;
    Corner *c; s32 nc, cc;  /* 3 per triangle */
} ObjMesh;

static void *growArr(void *p, s32 *cap, s32 need, size_t elem)
{
    if (need <= *cap) return p;
    while (*cap < need) *cap = *cap ? *cap * 2 : 1024;
    return realloc(p, (size_t) *cap * elem);
}

static void objFree(ObjMesh *m)
{
    free(m->v); free(m->vn); free(m->c);
    memset(m, 0, sizeof(*m));
}

static s32 objParseRef(const char *tok, s32 *vi, s32 *ni)
{
    const char *s;
    *vi = atoi(tok);
    *ni = 0;
    s = strchr(tok, '/');
    if (s != NULL)
    {
        s = strchr(s + 1, '/');
        if (s != NULL) *ni = atoi(s + 1);
    }
    return *vi != 0;
}

static s32 objLoad(const char *path, ObjMesh *m, char *err, size_t errsz)
{
    FILE *f = fopen(path, "rb");
    char line[512];
    s32 sec = 0, lit = 1, lineno = 0, dl = -1;

    memset(m, 0, sizeof(*m));
    if (f == NULL) return 0;

    while (fgets(line, sizeof(line), f) != NULL)
    {
        char *p = line;
        lineno++;
        while (*p == ' ' || *p == '\t') p++;
        if (p[0] == 'v' && (p[1] == ' ' || p[1] == '\t'))
        {
            float x = 0, y = 0, z = 0, r = -1, g = -1, b = -1;
            if (sscanf(p + 2, "%f %f %f %f %f %f", &x, &y, &z, &r, &g, &b) < 3) goto bad;
            m->v = growArr(m->v, &m->cv, (m->nv + 1) * 6, sizeof(float));
            m->v[m->nv * 6 + 0] = x; m->v[m->nv * 6 + 1] = y; m->v[m->nv * 6 + 2] = z;
            m->v[m->nv * 6 + 3] = r; m->v[m->nv * 6 + 4] = g; m->v[m->nv * 6 + 5] = b;
            m->nv++;
        }
        else if (p[0] == 'v' && p[1] == 'n')
        {
            float x = 0, y = 0, z = 0;
            if (sscanf(p + 2, "%f %f %f", &x, &y, &z) != 3) goto bad;
            m->vn = growArr(m->vn, &m->cn, (m->nn + 1) * 3, sizeof(float));
            m->vn[m->nn * 3 + 0] = x; m->vn[m->nn * 3 + 1] = y; m->vn[m->nn * 3 + 2] = z;
            m->nn++;
        }
        else if (strncmp(p, "usemtl", 6) == 0)
        {
            const char *s = strstr(p, "sec");
            const char *d = strstr(p, " dl");
            sec = s ? atoi(s + 3) : 0;
            dl = d ? atoi(d + 3) : -1;
            if (dl >= PORT_MODEL_NODES) goto bad;
            lit = strstr(p, "vcol") == NULL;
            if (sec < 0 || sec >= PORT_MODEL_SECTIONS) goto bad;
        }
        else if (p[0] == 'f' && (p[1] == ' ' || p[1] == '\t'))
        {
            s32 vi[32], ni[32], k = 0, t;
            char *tok = strtok(p + 2, " \t\r\n");
            while (tok != NULL && k < 32)
            {
                if (!objParseRef(tok, &vi[k], &ni[k])) goto bad;
                if (vi[k] < 0) vi[k] = m->nv + 1 + vi[k];
                if (ni[k] < 0) ni[k] = m->nn + 1 + ni[k];
                if (vi[k] < 1 || vi[k] > m->nv || ni[k] > m->nn) goto bad;
                k++;
                tok = strtok(NULL, " \t\r\n");
            }
            if (k < 3) goto bad;
            for (t = 1; t + 1 < k; t++)
            {
                s32 idx[3] = {0, t, t + 1}, j;
                m->c = growArr(m->c, &m->cc, m->nc + 3, sizeof(Corner));
                for (j = 0; j < 3; j++)
                {
                    Corner *c = &m->c[m->nc++];
                    c->v = vi[idx[j]] - 1; c->n = ni[idx[j]] - 1; c->sec = sec; c->lit = lit; c->dl = dl;
                }
            }
        }
    }
    fclose(f);
    return 1;
bad:
    snprintf(err, errsz, "parse error at line %d", lineno);
    fclose(f);
    objFree(m);
    return -1;
}

/* ------------------------------------------------------------ helpers --- */

static s16 clampS16(float f)
{
    long l = (long) (f >= 0.0f ? f + 0.5f : f - 0.5f);
    return (s16) (l < -32768 ? -32768 : l > 32767 ? 32767 : l);
}

static u8 normByte(float f)
{
    long l = (long) (f >= 0.0f ? f * 127.0f + 0.5f : f * 127.0f - 0.5f);
    return (u8) (s8) (l < -128 ? -128 : l > 127 ? 127 : l);
}

static u8 colByte(float f)
{
    long l = (long) (f * 255.0f + 0.5f);
    return (u8) (l < 0 ? 0 : l > 255 ? 255 : l);
}

static ModelNode *findSingleDlNode(ModelNode *root, s32 *count)
{
    ModelNode *n = root, *found = NULL;
    *count = 0;
    while (n != NULL)
    {
        if ((n->Opcode & 0xff) == MODELNODE_OPCODE_DL)
        {
            (*count)++;
            found = n;
        }
        if (n->Child != NULL) { n = n->Child; continue; }
        while (n != NULL && n->Next == NULL)
        {
            n = n->Parent;
            if (n == root) n = NULL;
        }
        if (n != NULL) n = n->Next;
    }
    return *count == 1 ? found : NULL;
}

/* all DL nodes in traversal order (the same order findSingleDlNode walks) */
static s32 findDlNodes(ModelNode *root, ModelNode **out, s32 max)
{
    ModelNode *n = root;
    s32 count = 0;
    while (n != NULL)
    {
        if ((n->Opcode & 0xff) == MODELNODE_OPCODE_DL)
        {
            if (count < max) out[count] = n;
            count++;
        }
        if (n->Child != NULL) { n = n->Child; continue; }
        while (n != NULL && n->Next == NULL)
        {
            n = n->Parent;
            if (n == root) n = NULL;
        }
        if (n != NULL) n = n->Next;
    }
    return count;
}

static s32 isGeom(u8 op)
{
    return op == G_VTX || op == (u8) G_TRI1 || op == OP_TRI4;
}

/* ------------------------------------------------------------- build --- */

/* Builds the replacement top-level DL; returns NULL with a reason on failure. */
static Gfx *buildReplacement(ModelRepl *r, Gfx *orig, const ObjMesh *m, s32 dl, char *err, size_t errsz,
                             u32 *outTris, u32 *outLoads)
{
    s32 secStart[PORT_MODEL_SECTIONS], secEnd[PORT_MODEL_SECTIONS];
    s32 nsec = 0, n = 0, trailerStart, i, s, ntop, t;
    const s32 ntri = m->nc / 3;
    Gfx *body[PORT_MODEL_SECTIONS] = {0};
    Gfx *top;
    Vtx *vbuf, *vp;
    u32 loads = 0, tris = 0;
    s32 precScale = 1;
    Mtx *precMtx = NULL;

    /* 1. split the original DL into state sections and geometry runs */
    {
        s32 inGeom = 0, curStart = 0;
        while (OP(&orig[n]) != (u8) G_ENDDL)
        {
            u8 op = OP(&orig[n]);
            if (n > 0x4000) { snprintf(err, errsz, "original DL has no ENDDL"); return NULL; }
            if (op == G_DL) { snprintf(err, errsz, "original DL calls sub-DLs (unsupported)"); return NULL; }
            if (isGeom(op))
            {
                if (!inGeom)
                {
                    if (nsec >= PORT_MODEL_SECTIONS) { snprintf(err, errsz, "too many DL sections"); return NULL; }
                    secStart[nsec] = curStart; secEnd[nsec] = n; nsec++;
                    inGeom = 1;
                }
            }
            else if (inGeom)
            {
                inGeom = 0;
                curStart = n;
            }
            n++;
        }
        trailerStart = inGeom ? n : curStart;
    }
    if (nsec == 0) { snprintf(err, errsz, "original DL has no geometry"); return NULL; }
    for (i = 0; i < m->nc; i++)
    {
        if (m->c[i].dl == dl && m->c[i].sec >= nsec)
        {
            snprintf(err, errsz, "OBJ uses sec%d but the model has %d section(s)", m->c[i].sec, nsec);
            return NULL;
        }
    }

    /* 2. vertex storage: worst case one Vtx per corner */
    {
        s32 own = 0;
        for (i = 0; i < m->nc; i++) own += m->c[i].dl == dl;
        if (own == 0) { snprintf(err, errsz, "no faces for this DL"); return NULL; }
        vbuf = (Vtx *) portAllocHigh((u32) (own + 16) * sizeof(Vtx));
    }
    if (vbuf == NULL) { snprintf(err, errsz, "out of memory"); return NULL; }
    if (!PORT_IS_HOST_ADDR((uintptr_t) vbuf)) { snprintf(err, errsz, "vertex buffer below 0x10000000"); return NULL; }
    vp = vbuf;

    /* 2b. sub-unit precision: Vtx positions are s16 model units, and a title
     *     logo close-up at 1440p maps one unit to ~0.5 x 1.1 px - rounding to
     *     whole units visibly wobbles fine curves. Store positions scaled by a
     *     power of two (as far as s16 allows) and undo it with one uniform
     *     scale pushed on the modelview stack around each body. Uniform scale
     *     is invisible to lighting/texgen (the light directions are
     *     renormalised in model space). GE_MODEL_PRECISION=0 turns it off. */
    {
        float maxabs = 1.0f;
        const char *e = PORT_DEV_ENV("GE_MODEL_PRECISION");
        for (i = 0; i < m->nc; i++)
        {
            const float *pv = &m->v[m->c[i].v * 6];
            s32 j;
            if (m->c[i].dl != dl) continue;
            for (j = 0; j < 3; j++)
            {
                float a = pv[j] < 0 ? -pv[j] : pv[j];
                if (a > maxabs) maxabs = a;
            }
        }
        precScale = 1;
        while (precScale < 16 && maxabs * (float) (precScale * 2) <= 30000.0f) precScale *= 2;
        if (e != NULL && e[0] == '0') precScale = 1;
        if (precScale > 1)
        {
            u32 *w;
            s32 d;
            precMtx = (Mtx *) portAllocHigh(sizeof(Mtx));
            if (precMtx == NULL || !PORT_IS_HOST_ADDR((uintptr_t) precMtx)) { snprintf(err, errsz, "out of memory"); return NULL; }
            memset(precMtx, 0, sizeof(Mtx));
            w = (u32 *) precMtx; /* s15.16: words 0..7 integer halves, 8..15 fractions; element (i,j) in word i*2+j/2, high half for even j */
            for (d = 0; d < 4; d++)
            {
                u32 fixed = d == 3 ? 0x10000u : (u32) (65536 / precScale);
                u32 ip = fixed >> 16, fp = fixed & 0xffff;
                s32 wi = d * 2 + d / 2;
                if ((d & 1) == 0) { w[wi] |= ip << 16; w[8 + wi] |= fp << 16; }
                else              { w[wi] |= ip;       w[8 + wi] |= fp; }
            }
        }
    }

    /* 3. per section: greedy batches of <=16 distinct vertices, one G_VTX each,
     *    then the batch's triangles packed 4 per G_TRI4 (in file order). */
    for (s = 0; s < nsec; s++)
    {
        s32 cap, nb = 0, own = 0;
        for (i = 0; i < ntri; i++) own += m->c[i * 3].sec == s && m->c[i * 3].dl == dl;
        cap = own * 2 + 8;
        Gfx *b = (Gfx *) portAllocHigh((u32) cap * sizeof(Gfx));
        if (b == NULL || !PORT_IS_HOST_ADDR((uintptr_t) b)) { snprintf(err, errsz, "out of memory"); return NULL; }
        body[s] = b;
        if (precMtx != NULL)
        {
            gSPMatrix(&b[nb], precMtx, G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH); nb++;
        }

        t = 0;
        while (t < ntri)
        {
            s32 keys[16][2], nk = 0, first, last, q, np = 0;
            u8 tri[3];
            u32 w0 = 0, w1 = 0;
            Vtx *batch = vp;

            while (t < ntri && (m->c[t * 3].sec != s || m->c[t * 3].dl != dl)) t++;
            if (t >= ntri) break;

            /* collect triangles until the 17th distinct vertex */
            first = t;
            for (; t < ntri; t++)
            {
                const Corner *c = &m->c[t * 3];
                s32 j, k, need = 0;
                if (c->sec != s || c->dl != dl) continue;
                for (j = 0; j < 3; j++)
                {
                    s32 hit = 0;
                    for (k = 0; k < nk; k++)
                        if (keys[k][0] == c[j].v && keys[k][1] == c[j].n) { hit = 1; break; }
                    /* duplicate corners inside one triangle */
                    for (k = 0; k < j && !hit; k++)
                        if (c[k].v == c[j].v && c[k].n == c[j].n) hit = 1;
                    need += !hit;
                }
                if (nk + need > 16) break;
                for (j = 0; j < 3; j++)
                {
                    s32 hit = 0;
                    for (k = 0; k < nk; k++)
                        if (keys[k][0] == c[j].v && keys[k][1] == c[j].n) { hit = 1; break; }
                    if (!hit)
                    {
                        const float *pv = &m->v[c[j].v * 6];
                        Vtx *o = &batch[nk];
                        memset(o, 0, sizeof(*o));
                        o->v.ob[0] = clampS16(pv[0] * (float) precScale);
                        o->v.ob[1] = clampS16(pv[1] * (float) precScale);
                        o->v.ob[2] = clampS16(pv[2] * (float) precScale);
                        if (c[j].lit)
                        {
                            const float *pn = c[j].n >= 0 ? &m->vn[c[j].n * 3] : NULL;
                            o->v.cn[0] = normByte(pn ? pn[0] : 0.0f);
                            o->v.cn[1] = normByte(pn ? pn[1] : 0.0f);
                            o->v.cn[2] = normByte(pn ? pn[2] : 1.0f);
                        }
                        else
                        {
                            o->v.cn[0] = colByte(pv[3] < 0 ? 1.0f : pv[3]);
                            o->v.cn[1] = colByte(pv[4] < 0 ? 1.0f : pv[4]);
                            o->v.cn[2] = colByte(pv[5] < 0 ? 1.0f : pv[5]);
                        }
                        o->v.cn[3] = 0xFF;
                        keys[nk][0] = c[j].v; keys[nk][1] = c[j].n; nk++;
                    }
                }
            }
            last = t;
            vp += nk;

            gSPVertex(&b[nb], batch, nk, 0); nb++;
            loads++;
            for (q = first; q < last; q++)
            {
                const Corner *c = &m->c[q * 3];
                s32 j, k;
                if (c->sec != s || c->dl != dl) continue;
                for (j = 0; j < 3; j++)
                {
                    for (k = 0; k < nk; k++)
                        if (keys[k][0] == c[j].v && keys[k][1] == c[j].n) break;
                    tri[j] = (u8) k;
                }
                if (tri[0] == 0 && tri[1] == 0 && tri[2] == 0) continue; /* degenerate (and the TRI4 "empty" code) */
                w1 |= ((u32) tri[0] << (8 * np)) | ((u32) tri[1] << (8 * np + 4));
                w0 |= (u32) tri[2] << (4 * np);
                np++;
                tris++;
                if (np == 4)
                {
                    b[nb].words.w0 = ((u32) OP_TRI4 << 24) | w0; b[nb].words.w1 = w1; nb++;
                    np = 0; w0 = w1 = 0;
                }
            }
            if (np > 0)
            {
                b[nb].words.w0 = ((u32) OP_TRI4 << 24) | w0; b[nb].words.w1 = w1; nb++;
            }
            if (nb + 8 > cap) { snprintf(err, errsz, "internal: body overflow"); return NULL; }
        }
        if (precMtx != NULL)
        {
            gSPPopMatrix(&b[nb], G_MTX_MODELVIEW); nb++;
        }
        gSPEndDisplayList(&b[nb]); nb++;
    }

    /* 4. top-level DL: original state sections with G_DL calls, then trailer */
    ntop = 0;
    for (s = 0; s < nsec; s++) ntop += (secEnd[s] - secStart[s]) + 1;
    ntop += (n - trailerStart) + 1;
    top = (Gfx *) portAllocHigh((u32) ntop * sizeof(Gfx));
    if (top == NULL || !PORT_IS_HOST_ADDR((uintptr_t) top)) { snprintf(err, errsz, "out of memory"); return NULL; }
    {
        Gfx *g = top;
        for (s = 0; s < nsec; s++)
        {
            memcpy(g, &orig[secStart[s]], (size_t) (secEnd[s] - secStart[s]) * sizeof(Gfx));
            g += secEnd[s] - secStart[s];
            gSPDisplayList(g, body[s]); g++;
        }
        memcpy(g, &orig[trailerStart], (size_t) (n - trailerStart) * sizeof(Gfx));
        g += n - trailerStart;
        gSPEndDisplayList(g); g++;
    }

    r->verts = vbuf;
    r->numVerts = (u32) (vp - vbuf);
    r->precScale = precScale;
    *outTris = tris;
    *outLoads = loads;
    return top;
}

/* "PgoldeneyelogoZ" -> "goldeneyelogo" */
static void modelBaseName(const char *in, char *out, size_t outsz)
{
    size_t len = strlen(in), i, o = 0;
    size_t b = 0, e = len;
    if (len > 2 && in[0] == 'P' && in[len - 1] == 'Z') { b = 1; e = len - 1; }
    for (i = b; i < e && o + 1 < outsz; i++) out[o++] = (char) tolower((unsigned char) in[i]);
    out[o] = 0;
}

/**
 * Called by load_object_fill_header for compiled-in model files, after the
 * pointer promote and before the texture pass. Safe on every load: the build
 * happens once, and every later load just points the node at the cached DL again.
 */
void portModelReplaceCompiled(ModelFileHeader *hdr, const char *name)
{
    static s32 disabled = -1;
    ModelRepl *r = NULL;
    ModelNode *node;
    struct ModelRoData_DisplayListRecord *rec;
    s32 i, cnt;

    if (disabled < 0)
    {
        const char *e = getenv("GE_NOMODELS");
        disabled = (e != NULL) ? e[0] != '0' : portSwitch("hd_models") == 0; /* midas.ini hd_models */
    }
    if (disabled || hdr == NULL || name == NULL || hdr->RootNode == NULL) return;

    for (i = 0; i < PORT_MODEL_CACHE; i++)
    {
        if (s_Repl[i].tried && strcmp(s_Repl[i].name, name) == 0) { r = &s_Repl[i]; break; }
    }

    if (r == NULL)
    {
        char base[64], rel[128], err[160] = "";
        ObjMesh m;
        s32 rc;
        u32 tris = 0, loads = 0;

        for (i = 0; i < PORT_MODEL_CACHE && s_Repl[i].tried; i++) {}
        if (i == PORT_MODEL_CACHE) return;
        r = &s_Repl[i];
        memset(r, 0, sizeof(*r));
        r->tried = 1;
        snprintf(r->name, sizeof(r->name), "%s", name);

        modelBaseName(name, base, sizeof(base));
        snprintf(rel, sizeof(rel), "%s/%s.obj", PORT_MODEL_DIR, base);
        rc = objLoad(portRootPath(rel), &m, err, sizeof(err));
        if (rc == 0) return; /* no replacement file: ROM model, silently */
        if (rc < 0)
        {
            portConLogf("ge: models: %s: %s - using the ROM model\n", rel, err);
            return;
        }
        for (i = 0; i < m.nc && m.c[i].dl < 0; i++) {}
        if (i < m.nc)
        {
            /* multi-node model (e.g. the BSP-sorted PnintendologoZ): every DL
             * node keeps its own state/matrix and BSP place, only its geometry
             * runs are re-tessellated from the faces tagged dl<K>. */
            ModelNode *nodes[PORT_MODEL_NODES];
            s32 k, nrep = 0;
            u32 vin = 0, vout = 0;
            cnt = findDlNodes(hdr->RootNode, nodes, PORT_MODEL_NODES);
            for (i = 0; i < m.nc; i++)
                if (m.c[i].dl < 0 || m.c[i].dl >= cnt) break;
            if (cnt > PORT_MODEL_NODES || i < m.nc)
            {
                portConLogf("ge: models: %s: OBJ addresses DL nodes the model does not have (%d nodes) - using the ROM model\n", rel, cnt);
                objFree(&m);
                return;
            }
            r->multi = 1;
            r->nnodes = cnt;
            for (k = 0; k < cnt; k++)
            {
                u32 t1 = 0, l1 = 0;
                rec = &nodes[k]->Data->DisplayList;
                for (i = 0; i < m.nc && m.c[i].dl != k; i++) {}
                if (i == m.nc || nodes[k]->Data == NULL) continue;
                r->mtop[k] = buildReplacement(r, rec->Primary, &m, k, err, sizeof(err), &t1, &l1);
                if (r->mtop[k] == NULL)
                {
                    /* all or nothing: a half-replaced model would mix two meshes */
                    portConLogf("ge: models: %s: DL node %d: %s - using the ROM model\n", rel, k, err);
                    memset(r->mtop, 0, sizeof(r->mtop));
                    nrep = 0;
                    break;
                }
                r->mverts[k] = r->verts;
                r->mnum[k] = r->numVerts;
                vin += rec->numVertices; vout += r->numVerts; tris += t1; loads += l1; nrep++;
            }
            if (nrep > 0)
                portConLogf("ge: models: %s replaced from %s (%d of %d DL nodes, %u -> %u verts, %u tris, %u loads)\n", name, rel,
                            (int) nrep, (int) cnt, (unsigned) vin, (unsigned) vout, (unsigned) tris, (unsigned) loads);
            objFree(&m);
            r->top = nrep > 0 ? r->mtop[0] : NULL; /* non-NULL = active */
            if (nrep > 0 && r->top == NULL) r->top = (Gfx *) 1;
            goto apply;
        }
        node = findSingleDlNode(hdr->RootNode, &cnt);
        if (node == NULL || node->Data == NULL)
        {
            portConLogf("ge: models: %s: model has %d DL nodes (need exactly 1) - using the ROM model\n", rel, cnt);
            objFree(&m);
            return;
        }
        rec = &node->Data->DisplayList;
        r->origPrimary = rec->Primary;
        r->top = buildReplacement(r, rec->Primary, &m, -1, err, sizeof(err), &tris, &loads);
        if (r->top == NULL)
        {
            portConLogf("ge: models: %s: %s - using the ROM model\n", rel, err);
        }
        else
        {
            portConLogf("ge: models: %s replaced from %s (%d -> %u verts, %u tris, %u loads, 1/%d unit precision)\n", name, rel,
                        (int) rec->numVertices, (unsigned) r->numVerts, (unsigned) tris, (unsigned) loads, (int) r->precScale);
        }
        objFree(&m);
        if (r->top != NULL && PORT_DEV_ENV("GE_MODELDEBUG") != NULL)
        {
            Gfx *g = r->top;
            u32 k;
            s32 mn[3] = {99999, 99999, 99999}, mx[3] = {-99999, -99999, -99999};
            for (k = 0; k < 64; k++)
            {
                portConLogf("ge: models: top[%u] %08x %08x\n", (unsigned) k, (unsigned) g[k].words.w0, (unsigned) g[k].words.w1);
                if (OP(&g[k]) == (u8) G_ENDDL) break;
                if (OP(&g[k]) == G_DL)
                {
                    Gfx *b = (Gfx *) (uintptr_t) g[k].words.w1;
                    u32 q;
                    for (q = 0; q < 6; q++)
                        portConLogf("ge: models:   body[%u] %08x %08x\n", (unsigned) q, (unsigned) b[q].words.w0, (unsigned) b[q].words.w1);
                }
            }
            for (k = 0; k < r->numVerts; k++)
            {
                s32 a;
                for (a = 0; a < 3; a++)
                {
                    if (r->verts[k].v.ob[a] < mn[a]) mn[a] = r->verts[k].v.ob[a];
                    if (r->verts[k].v.ob[a] > mx[a]) mx[a] = r->verts[k].v.ob[a];
                }
            }
            portConLogf("ge: models: vtx bbox x %d..%d y %d..%d z %d..%d; v0 %d %d %d cn %02x %02x %02x %02x\n",
                        mn[0], mx[0], mn[1], mx[1], mn[2], mx[2], r->verts[0].v.ob[0], r->verts[0].v.ob[1], r->verts[0].v.ob[2],
                        r->verts[0].v.cn[0], r->verts[0].v.cn[1], r->verts[0].v.cn[2], r->verts[0].v.cn[3]);
        }
    }

apply:
    if (r->top == NULL) return;
    if (r->multi)
    {
        ModelNode *nodes[PORT_MODEL_NODES];
        s32 k;
        if (findDlNodes(hdr->RootNode, nodes, PORT_MODEL_NODES) != r->nnodes) return;
        for (k = 0; k < r->nnodes; k++)
        {
            if (r->mtop[k] == NULL || nodes[k]->Data == NULL) continue;
            rec = &nodes[k]->Data->DisplayList;
            rec->Primary = r->mtop[k];
            rec->Vertices = (Vertex *) r->mverts[k];
            rec->numVertices = (u16) (r->mnum[k] > 0xFFFF ? 0xFFFF : r->mnum[k]);
        }
        return;
    }
    node = findSingleDlNode(hdr->RootNode, &cnt);
    if (node == NULL || node->Data == NULL) return;
    rec = &node->Data->DisplayList;
    /* every load: the node may still hold last visit's converted copy */
    rec->Primary = r->top;
    rec->Vertices = (Vertex *) r->verts;
    rec->numVertices = (u16) (r->numVerts > 0xFFFF ? 0xFFFF : r->numVerts);
}

/**
 * Rareware logo (title.c load_display_rare_logo): the badge face/rim
 * (D_020043E8, "usemtl dl0_...") and the chrome R (D_02004758, "dl1_...") are
 * raw segment DLs, not a model file, so they are swapped here instead of in
 * the model loader. Data/Models/rarewarelogo.obj; all or nothing; built once.
 * GE_NOMODELS=1 disables it like every other model override.
 */
void portRareLogoDls(Gfx **badge, Gfx **r)
{
    static s32 state = 0; /* 0 untried, 1 replaced, -1 keep ROM */
    static Gfx *nb = NULL, *nr = NULL;
    if (state == 0)
    {
        const char *e = getenv("GE_NOMODELS");
        char rel[128], err[160] = "";
        ObjMesh m;
        s32 rc, i;
        state = -1;
        if ((e != NULL) ? e[0] != '0' : portSwitch("hd_models") == 0) return;
        snprintf(rel, sizeof(rel), "%s/rarewarelogo.obj", PORT_MODEL_DIR);
        rc = objLoad(portRootPath(rel), &m, err, sizeof(err));
        if (rc == 0) return;
        if (rc < 0) { portConLogf("ge: models: %s: %s - using the ROM logo\n", rel, err); return; }
        for (i = 0; i < m.nc && (m.c[i].dl == 0 || m.c[i].dl == 1); i++) {}
        if (i < m.nc) snprintf(err, sizeof(err), "faces must be tagged dl0 (badge) or dl1 (R)");
        else
        {
            ModelRepl tmp[2];
            u32 t0 = 0, l0 = 0, t1 = 0, l1 = 0;
            memset(tmp, 0, sizeof(tmp));
            nb = buildReplacement(&tmp[0], *badge, &m, 0, err, sizeof(err), &t0, &l0);
            nr = nb ? buildReplacement(&tmp[1], *r, &m, 1, err, sizeof(err), &t1, &l1) : NULL;
            if (nb && nr)
            {
                state = 1;
                portConLogf("ge: models: Rareware logo replaced from %s (badge %u tris, R %u tris, %u loads)\n",
                            rel, t0, t1, l0 + l1);
            }
        }
        if (state != 1) portConLogf("ge: models: %s: %s - using the ROM logo\n", rel, err);
        objFree(&m);
    }
    if (state == 1) { *badge = nb; *r = nr; }
}

/* port (v5 logos): the RAREWARE lettering is drawn opaque (G_RM_OPA_SURF2), which shows the
 * texels around the letters as a solid band over the badge.  Copy DL_RAREWARETEXT once and
 * switch its render mode to translucent so the letter alpha (and any soft glow baked into the
 * Data/Textures overrides) blends over the badge.  GE_RARETEXT_OPAQUE=1 keeps the ROM mode. */
Gfx *portRareTextDl(Gfx *orig)
{
    static s32 state = 0;
    static Gfx *copy = NULL;
    if (state == 0)
    {
        const char *e = getenv("GE_RARETEXT_OPAQUE");
        Gfx opa[] = { gsDPSetRenderMode(G_RM_PASS, G_RM_OPA_SURF2) };
        Gfx xlu[] = { gsDPSetRenderMode(G_RM_PASS, G_RM_XLU_SURF2) };
        s32 n = 0, i, hits = 0;
        state = -1;
        if ((e != NULL) ? e[0] != '0' : portSwitch("rare_logo_opaque") != 0) return orig;
        while (n < 4096 && (u8)(orig[n].words.w0 >> 24) != (u8)G_ENDDL) n++;
        if (n >= 4096) return orig;
        /* v12: the copy is a G_DL target, so it must sit >= 0x10000000 (seg_addr
         * reads lower words as N64 segments; the Windows CRT heap lives there) */
        copy = (Gfx *) portAllocHigh((u32) (sizeof(Gfx) * (n + 1)));
        if (copy == NULL) return orig;
        memcpy(copy, orig, sizeof(Gfx) * (n + 1));
        for (i = 0; i < n; i++)
            if (copy[i].words.w0 == opa[0].words.w0 && copy[i].words.w1 == opa[0].words.w1) { copy[i] = xlu[0]; hits++; }
        if (hits == 0) { copy = NULL; return orig; }   /* arena memory: never freed */
        state = 1;
        portConLogf("ge: models: RAREWARE lettering drawn translucent (%d render-mode cmds patched)\n", hits);
    }
    return state == 1 ? copy : orig;
}

/**
 * v7: the dossier-folder card (PwalletbondZ, IMAGE_FOLDERTEX 2626) maps its
 * 64x64 texture ~1.35 x 1.8 times across the front face, so any unique mark in
 * an HD replacement (a stamp, a coffee ring) shows twice. When an HD t02626
 * override exists, rescale the card vertices' s,t so the face maps the
 * texture exactly once (front: s 0..0xAD4 -> 0..0x800, t 0..0xE70 -> 0..0x800).
 * Matched by the card's unique vertex colour (D5 D5 A5) plus the dark spine
 * strip next to it; patched once per record (value signature, so the shared
 * compiled-in blob is not scaled twice). GE_FOLDERUV=0 disables.
 */
/**
 * v4ag (Rudi: the paperclip lies on the folder above/left of the Bond photo
 * instead of clipping it): PwalletbondZ has one 4-vertex paperclip quad per
 * photo (photo top edge y 2121 -> clip y 1877..2327, x -1456..-1306; second
 * photo -> clip x 450..600; the photo on z 100 (top 2406) -> clip y
 * 2183..2693). Each clip is moved CLIP_DY down and CLIP_DX right so it
 * straddles the photo's top edge: about two thirds over the photo (white
 * border and a little of the picture), the loop still above on the folder.
 * Matched by shape (4 verts, 130..170 wide, 430..530 high, white vertex
 * colour) and by its ROM top edge, so the shared compiled-in blob is moved
 * only once. Photo, card and textures are untouched.
 * v4ah: position unchanged; the HD clip texture t01014.bmp now hides the
 * inner (shorter) wire on the photo (alpha 0 from its top end down to the
 * bottom bend), so the clip reads as clamping: top loop and outer wire in
 * front, inner wire behind the photo.
 */
#define CLIP_DY 60
#define CLIP_DX 120
static void portModelFolderClip(ModelNode **nodes, s32 cnt)
{
    s32 k, i;
    for (k = 0; k < cnt; k++)
    {
        struct ModelRoData_DisplayListRecord *rec;
        Vertex *v;
        s32 x0 = 32767, x1 = -32768, y0 = 32767, y1 = -32768, white = 1;
        if (nodes[k]->Data == NULL) continue;
        rec = &nodes[k]->Data->DisplayList;
        v = rec->Vertices;
        if (v == NULL || rec->numVertices != 4) continue;
        for (i = 0; i < 4; i++)
        {
            if (v[i].coord.x < x0) x0 = v[i].coord.x;
            if (v[i].coord.x > x1) x1 = v[i].coord.x;
            if (v[i].coord.y < y0) y0 = v[i].coord.y;
            if (v[i].coord.y > y1) y1 = v[i].coord.y;
            if (v[i].r < 0xE0 || v[i].g < 0xE0 || v[i].b < 0xE0) white = 0;
        }
        if (!white || x1 - x0 < 130 || x1 - x0 > 170 || y1 - y0 < 430 || y1 - y0 > 530) continue;
        if (y1 != 2327 && y1 != 2693) continue;          /* already moved (shared blob) or not the clip */
        for (i = 0; i < 4; i++)
        {
            v[i].coord.y = (s16) (v[i].coord.y - CLIP_DY);
            v[i].coord.x = (s16) (v[i].coord.x + CLIP_DX);
        }
    }
}

void portModelFolderUv(ModelFileHeader *hdr, const char *name)
{
    static s32 on = -1;
    ModelNode *nodes[64];
    s32 cnt, k, i;

    if (on < 0)
    {
        const char *e = PORT_DEV_ENV("GE_FOLDERUV");
        FILE *f;
        on = !(e != NULL && e[0] == '0');
        if (on)
        {
            f = fopen(portRootPath("Data/Textures/Base/t02626.bmp"), "rb");
            on = f != NULL;
            if (f) fclose(f);
        }
    }
    if (hdr == NULL || name == NULL || hdr->RootNode == NULL) return;
    if (strstr(name, "walletbond") == NULL) return;

    cnt = findDlNodes(hdr->RootNode, nodes, 64);
    if (cnt > 64) cnt = 64;
    portModelFolderClip(nodes, cnt);                     /* v4ag: on with or without HD textures */
    if (!on) return;
    for (k = 0; k < cnt; k++)
    {
        struct ModelRoData_DisplayListRecord *rec;
        Vertex *v;
        s32 n, sig = 0;
        if (nodes[k]->Data == NULL) continue;
        rec = &nodes[k]->Data->DisplayList;
        v = rec->Vertices;
        n = rec->numVertices;
        if (v == NULL || n <= 0 || n > 4096) continue;
        for (i = 0; i < n; i++)
            if (v[i].r == 0xD5 && v[i].g == 0xD5 && v[i].b == 0xA5 &&
                (v[i].s == 0xAD4 || v[i].s == 0xE65)) sig = 1;
        if (!sig) continue;
        for (i = 0; i < n; i++)
        {
            const s32 card  = v[i].r == 0xD5 && v[i].g == 0xD5 && v[i].b == 0xA5;
            const s32 spine = v[i].r == 0x1B && v[i].g == 0x1B && v[i].b == 0x1B && v[i].s <= 0;
            if (!card && !spine) continue;
            v[i].s = (s16) ((s32) v[i].s * 2048 / 2772);
            v[i].t = (s16) ((s32) v[i].t * 2048 / 3696);
        }
    }
}
