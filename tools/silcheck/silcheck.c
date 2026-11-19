/* silcheck - v17: the silencer move's hand, sampled at every frame, for the
 * offline intersection check (silcheck.py).  Runs the game's own timeline and
 * matrices (src/game/silanim.inc) and hand mesh (src/game/silhandmesh.c).
 *
 *   silcheck <family 0|1> <radius> <fps> <out.bin> [GE_SIL_HAND-style env honoured]
 *
 * out.bin: float32 records of 10: mode t part x y z lx ly lz hopen
 *   (x y z in the gun's slot-0 model space, l* in the silencer's own model
 *   space; part = mesh batch index, >= 1000 forearm).  No ROM data: the gun
 *   and silencer geometry come from the game's GE_SIL_DUMP files. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "silhandmesh.h"

typedef float f32;
typedef int s32;
typedef struct { f32 m[4][4]; s32 unused; } Mtxf;
#define M_TAU_F 6.2831855f
#define PORT_DEV_ENV(x) getenv(x)

static void matrix_4x4_set_identity(Mtxf *m)
{
    memset(m, 0, sizeof(*m));
    m->m[0][0] = m->m[1][1] = m->m[2][2] = m->m[3][3] = 1.0f;
}

static void matrix_4x4_multiply(Mtxf *lhs, Mtxf *rhs, Mtxf *result)
{
    s32 i, j;
    Mtxf o;
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            o.m[j][i] = lhs->m[0][i] * rhs->m[j][0] + lhs->m[1][i] * rhs->m[j][1] + lhs->m[2][i] * rhs->m[j][2] + lhs->m[3][i] * rhs->m[j][3];
    *result = o;
}

#include "../../src/game/silanim.inc"

static void xf(const Mtxf *m, const f32 *p, f32 *o)
{
    s32 r;
    for (r = 0; r < 3; r++)
        o[r] = m->m[0][r] * p[0] + m->m[1][r] * p[1] + m->m[2][r] * p[2] + m->m[3][r];
}

static void inv(const Mtxf *A, Mtxf *o)
{
    const f32 (*a)[4] = A->m;
    f32 det = a[0][0] * (a[1][1] * a[2][2] - a[2][1] * a[1][2]) - a[1][0] * (a[0][1] * a[2][2] - a[2][1] * a[0][2])
            + a[2][0] * (a[0][1] * a[1][2] - a[1][1] * a[0][2]);
    s32 i, j;
    matrix_4x4_set_identity(o);
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            o->m[i][j] = (a[(j + 1) % 3][(i + 1) % 3] * a[(j + 2) % 3][(i + 2) % 3] - a[(j + 2) % 3][(i + 1) % 3] * a[(j + 1) % 3][(i + 2) % 3]) / det;
    for (j = 0; j < 3; j++)
        o->m[3][j] = -(o->m[0][j] * a[3][0] + o->m[1][j] * a[3][1] + o->m[2][j] * a[3][2]);
}

static ShmMesh s_M[SIL_HAND_POSES];
static f32 s_V[SIL_HAND_POSES][SHM_MAXV][3];   /* vertex units, rounded like the game's Vtx */

int main(int argc, char **argv)
{
    s32 fam, k, i, mode, nfr, fr;
    f32 fps, wrist[3];
    FILE *out;
    SilState st;

    if (argc < 5)
    {
        fprintf(stderr, "usage: silcheck family radius fps out.bin\n");
        return 2;
    }
    fam = atoi(argv[1]);
    silSetRadius(fam, (f32) atof(argv[2]));
    fps = (f32) atof(argv[3]);
    out = fopen(argv[4], "wb");
    if (out == NULL)
        return 1;
    silHandTune();
    for (k = 0; k < SIL_HAND_POSES; k++)
    {
        ShmParams prm;
        shmDefaults(&prm, silHandRadius(fam));
        prm.open = s_HandOpen[k];
        prm.curl = s_HandTune[3];
        prm.sleeve = s_HandTune[4];
        if (!shmBuild(&s_M[k], &prm))
        {
            fprintf(stderr, "pose %d did not build\n", k);
            return 1;
        }
        {   /* the game's list budget (gunsilencer.c silHandEmit) */
            s32 b, nc = 3 + 2;

            for (b = 0; b < s_M[k].armb; b++)
            {
                nc += 1 + (s_M[k].b[b].nt + 3) / 4;
            }
            if (k == 0 || nc + 4 > SIL_HAND_GFX)
            {
                fprintf(stderr, "pose %d: %d hand commands of %d%s\n", k, nc, SIL_HAND_GFX, nc + 4 > SIL_HAND_GFX ? "  DOES NOT FIT" : "");
            }
        }
        for (i = 0; i < s_M[k].nv; i++)
        {
            s32 c;
            for (c = 0; c < 3; c++)
            {
                f32 v = s_M[k].v[i].p[c] * SIL_HAND_VSC;
                s_V[k][i][c] = (f32) (short) (v < 0.0f ? v - 0.5f : v + 0.5f);
            }
        }
    }
    for (i = 0; i < 3; i++)
        wrist[i] = s_M[0].wrist[i] * SIL_HAND_VSC;
    fprintf(stderr, "silcheck: family %d radius %.2f hand radius %.2f (grip units), %d verts %d tris\n",
            fam, s_SilRadius[fam], silHandRadius(fam), s_M[0].nv, s_M[0].nt);

    nfr = (s32) (SIL_BASE_LEN * fps + 0.5f);
    for (mode = SIL_ATTACH; mode <= SIL_DETACH; mode++)
    {
        memset(&st, 0, sizeof(st));
        st.mode = mode;
        st.family = fam;
        for (fr = 0; fr <= nfr; fr++)
        {
            f32 t = (f32) fr / fps;
            SilPose p;
            Mtxf f, fa, sm, si;
            s32 pk, b;

            silPoseAt(&st, t, &p);
            if (!p.hvis)
                continue;
            silHandMtx(fam, &p, wrist, &f, &fa);
            silSilMtx(fam, &p, &sm);
            inv(&sm, &si);
            pk = silHandPoseOf(p.hopen);
            for (b = 0; b < s_M[0].nb; b++)
            {
                /* the forearm is always pose 0's, on its own matrix */
                const s32 arm = b >= s_M[0].armb;
                const ShmMesh *m = arm ? &s_M[0] : &s_M[pk];
                f32 (*V)[3] = arm ? s_V[0] : s_V[pk];
                const ShmBatch *bt = &m->b[b];
                const Mtxf *mm = arm ? &fa : &f;
                s32 tq;

                for (tq = 0; tq < bt->nt; tq++)
                {
                    const unsigned char *tr = m->t[bt->t0 + tq];
                    const f32 *A = V[bt->v0 + tr[0]], *B = V[bt->v0 + tr[1]], *C = V[bt->v0 + tr[2]];
                    s32 u, v;
                    const s32 N = 4;

                    for (u = 0; u <= N; u++)
                        for (v = 0; v <= N - u; v++)
                        {
                            f32 wa = (f32) u / N, wb = (f32) v / N, wc = 1.0f - wa - wb, q[3], w[3], l[3], rec[10];
                            s32 c;
                            for (c = 0; c < 3; c++)
                                q[c] = wa * A[c] + wb * B[c] + wc * C[c];
                            xf(mm, q, w);
                            xf(&si, w, l);
                            rec[0] = (f32) mode; rec[1] = t; rec[2] = (f32) (arm ? 1000 + b : b);
                            rec[3] = w[0]; rec[4] = w[1]; rec[5] = w[2];
                            rec[6] = l[0]; rec[7] = l[1]; rec[8] = l[2]; rec[9] = p.hopen;
                            fwrite(rec, sizeof(f32), 10, out);
                        }
                }
            }
        }
    }
    fclose(out);
    return 0;
}
