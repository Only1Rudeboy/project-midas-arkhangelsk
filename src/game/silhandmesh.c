/* v15: Bond's left hand round the silencer, generated at run time (no ROM
 * data).  See silhandmesh.h for the frame.  Every part is a tube of rings;
 * a band between two rings is one vertex batch (<= 16, the RSP's cache). */
#if defined(__SSE__)
#include <xmmintrin.h>
#endif
#include <string.h>
#include "silhandmesh.h"

#define SHM_PI 3.14159265f

/* Own float math, no libm: the game links its own atan2f/asinf/acosf/asin
 * (N64 semantics), and its x87 stack is not kept clean (callers of f32
 * functions declared implicitly never pop st0), so glibc's i386 functions,
 * which return through st0, came back NaN in game.  All of these inline to
 * SSE code. */
#define SHM_INL static inline __attribute__((always_inline))

SHM_INL float shmSqrt(float x)
{
#if defined(__SSE__)
    return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x > 0.0f ? x : 0.0f)));
#else
    return __builtin_sqrtf(x > 0.0f ? x : 0.0f);
#endif
}

SHM_INL float shmFabs(float x)
{
    return x < 0.0f ? -x : x;
}

/* sin on [-pi, pi] after reduction, |error| < 1e-6 */
SHM_INL float shmSin(float x)
{
    float k = x * (1.0f / (2.0f * SHM_PI)), x2;
    int n = (int) (k < 0.0f ? k - 0.5f : k + 0.5f);

    x -= (float) n * (2.0f * SHM_PI);
    if (x > 0.5f * SHM_PI)
    {
        x = SHM_PI - x;
    }
    else if (x < -0.5f * SHM_PI)
    {
        x = -SHM_PI - x;
    }
    x2 = x * x;
    return x * (1.0f + x2 * (-1.0f / 6.0f + x2 * (1.0f / 120.0f + x2 * (-1.0f / 5040.0f
               + x2 * (1.0f / 362880.0f - x2 * (1.0f / 39916800.0f))))));
}

SHM_INL float shmCos(float x)
{
    return shmSin(x + 0.5f * SHM_PI);
}

/* atan2 in (-pi, pi], |error| < 2e-5 */
SHM_INL float shmAtan2(float y, float x)
{
    float ax = shmFabs(x), ay = shmFabs(y), z, z2, a;

    if (ax < 1e-20f && ay < 1e-20f)
    {
        return 0.0f;
    }
    z = ax > ay ? ay / ax : ax / ay;
    z2 = z * z;
    a = z * (0.99997726f + z2 * (-0.33262347f + z2 * (0.19354346f + z2 * (-0.11643287f
            + z2 * (0.05265332f + z2 * -0.01172120f)))));
    if (ay > ax)
    {
        a = 0.5f * SHM_PI - a;
    }
    if (x < 0.0f)
    {
        a = SHM_PI - a;
    }
    return y < 0.0f ? -a : a;
}

SHM_INL float shmAsin(float x)
{
    x = x > 1.0f ? 1.0f : (x < -1.0f ? -1.0f : x);
    return shmAtan2(x, shmSqrt(1.0f - x * x));
}

/* x^e for x >= 0 */
SHM_INL float shmPow(float x, float e)
{
    union { float f; unsigned int u; } v;
    float m, t, t2, l, y, f, r;
    int k;

    if (x <= 1e-30f)
    {
        return 0.0f;
    }
    v.f = x;
    k = (int) ((v.u >> 23) & 255) - 127;
    v.u = (v.u & 0x007fffffu) | 0x3f800000u;
    m = v.f;                                    /* [1, 2) */
    t = (m - 1.0f) / (m + 1.0f);
    t2 = t * t;
    l = 2.0f * t * (1.0f + t2 * (1.0f / 3.0f + t2 * (1.0f / 5.0f + t2 * (1.0f / 7.0f + t2 * (1.0f / 9.0f)))));
    y = e * ((float) k + l * 1.44269504f);      /* log2(x) * e */
    if (y < -126.0f)
    {
        return 0.0f;
    }
    if (y > 127.0f)
    {
        y = 127.0f;
    }
    k = (int) (y < 0.0f ? y - 1.0f : y);
    if ((float) k > y)
    {
        k--;
    }
    f = (y - (float) k) * 0.69314718f;          /* [0, ln 2) */
    r = 1.0f + f * (1.0f + f * (0.5f + f * (1.0f / 6.0f + f * (1.0f / 24.0f + f * (1.0f / 120.0f + f * (1.0f / 720.0f))))));
    v.u = (unsigned int) (k + 127) << 23;
    return r * v.f;
}


typedef struct
{
    float c[3];
    float rx, ry;       /* rx along the tube's reference axis */
    float ex;           /* superellipse exponent, 2 = ellipse */
    const float *col;
} ShmRing;

static const ShmParams *s_P;

static void v3norm(float *v)
{
    float l = shmSqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

    if (l > 1e-6f)
    {
        v[0] /= l; v[1] /= l; v[2] /= l;
    }
}

static float v3dot(const float *a, const float *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void v3cross(const float *a, const float *b, float *o)
{
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}

static int addVert(ShmMesh *m, const float *p, const float *n, const float *col)
{
    ShmVert *v;
    float d, s;
    const float *L = s_P->light;
    int k;

    if (m->nv >= SHM_MAXV)
    {
        m->overflow = 1;
        return 0;
    }
    v = &m->v[m->nv];
    memcpy(v->p, p, sizeof(v->p));
    memcpy(v->n, n, sizeof(v->n));
    d = v3dot(n, L);
    /* wrapped diffuse: soft, like the game's prelit models */
    s = 0.42f + 0.70f * (d > -0.25f ? (d + 0.25f) / 1.25f : 0.0f);
    for (k = 0; k < 3; k++)
    {
        float c = col[k] * s * 255.0f;
        v->c[k] = (unsigned char) (c > 255.0f ? 255.0f : (c < 0.0f ? 0.0f : c));
    }
    v->c[3] = 255;
    return m->nv++;
}

static void beginBatch(ShmMesh *m)
{
    if (m->nb >= SHM_MAXB)
    {
        m->overflow = 1;
        return;
    }
    m->b[m->nb].v0 = m->nv;
    m->b[m->nb].t0 = m->nt;
    m->b[m->nb].nv = 0;
    m->b[m->nb].nt = 0;
}

static void endBatch(ShmMesh *m)
{
    if (m->nb >= SHM_MAXB)
    {
        return;
    }
    m->b[m->nb].nv = m->nv - m->b[m->nb].v0;
    m->b[m->nb].nt = m->nt - m->b[m->nb].t0;
    if (m->b[m->nb].nv > SHM_BATCH)
    {
        m->overflow = 1;
    }
    m->nb++;
}

/* a triangle of batch-local indices, wound counter-clockwise seen from outside */
static void addTri(ShmMesh *m, int a, int b, int c)
{
    int v0 = m->b[m->nb < SHM_MAXB ? m->nb : 0].v0;
    const ShmVert *A = &m->v[v0 + a], *B = &m->v[v0 + b], *C = &m->v[v0 + c];
    float e1[3], e2[3], n[3], on[3];
    int k;

    if (m->nt >= SHM_MAXT)
    {
        m->overflow = 1;
        return;
    }
    for (k = 0; k < 3; k++)
    {
        e1[k] = B->p[k] - A->p[k];
        e2[k] = C->p[k] - A->p[k];
        on[k] = A->n[k] + B->n[k] + C->n[k];
    }
    v3cross(e1, e2, n);
    if (v3dot(n, on) < 0.0f)
    {
        int t = b; b = c; c = t;
    }
    m->t[m->nt][0] = (unsigned char) a;
    m->t[m->nt][1] = (unsigned char) b;
    m->t[m->nt][2] = (unsigned char) c;
    m->nt++;
}

/* the ring's frame: T along the tube, U the reference axis made normal to it */
static void ringFrame(const ShmRing *r, int nr, int i, const float *ref, float *T, float *U, float *V)
{
    int a = i > 0 ? i - 1 : 0, b = i < nr - 1 ? i + 1 : nr - 1;
    float d;
    int k;

    for (k = 0; k < 3; k++)
    {
        T[k] = r[b].c[k] - r[a].c[k];
    }
    v3norm(T);
    d = v3dot(ref, T);
    for (k = 0; k < 3; k++)
    {
        U[k] = ref[k] - d * T[k];
    }
    v3norm(U);
    v3cross(T, U, V);
}

static void ringPoint(const ShmRing *r, const float *U, const float *V, float th, float *p, float *n)
{
    float cs = shmCos(th), sn = shmSin(th);
    float e = 2.0f / r->ex;
    float x = (cs < 0 ? -1.0f : 1.0f) * shmPow(shmFabs(cs), e);
    float y = (sn < 0 ? -1.0f : 1.0f) * shmPow(shmFabs(sn), e);
    float gx = (cs < 0 ? -1.0f : 1.0f) * shmPow(shmFabs(x), r->ex - 1.0f) / r->rx;
    float gy = (sn < 0 ? -1.0f : 1.0f) * shmPow(shmFabs(y), r->ex - 1.0f) / r->ry;
    int k;

    for (k = 0; k < 3; k++)
    {
        p[k] = r->c[k] + r->rx * x * U[k] + r->ry * y * V[k];
        n[k] = gx * U[k] + gy * V[k];
    }
    v3norm(n);
}

/* a tube through nr rings; cap0 closes the first ring flat, tip ends the
 * last in a point `tip` beyond it */
static void tube(ShmMesh *m, const ShmRing *r, int nr, int ns, const float *ref, int cap0, float tip)
{
    float T[3], U[3], V[3], p[3], n[3];
    int i, k;

    for (i = 0; i + 1 < nr; i++)
    {
        int j;

        beginBatch(m);
        for (j = 0; j < 2; j++)
        {
            ringFrame(r, nr, i + j, ref, T, U, V);
            for (k = 0; k < ns; k++)
            {
                ringPoint(&r[i + j], U, V, (2.0f * SHM_PI * k) / ns, p, n);
                addVert(m, p, n, r[i + j].col);
            }
        }
        for (k = 0; k < ns; k++)
        {
            int k1 = (k + 1) % ns;

            addTri(m, k, k1, ns + k);
            addTri(m, k1, ns + k1, ns + k);
        }
        endBatch(m);
    }
    if (cap0 || tip > 0.0f)
    {
        int end;

        for (end = 0; end < 2; end++)
        {
            int ri = end ? nr - 1 : 0;
            float c[3];

            if ((end == 0 && !cap0) || (end == 1 && tip <= 0.0f))
            {
                continue;
            }
            beginBatch(m);
            ringFrame(r, nr, ri, ref, T, U, V);
            for (k = 0; k < ns; k++)
            {
                ringPoint(&r[ri], U, V, (2.0f * SHM_PI * k) / ns, p, n);
                if (end)
                {   /* round the tip off: lean the normals forward */
                    int q;
                    for (q = 0; q < 3; q++) n[q] += 0.6f * T[q];
                    v3norm(n);
                }
                addVert(m, p, n, r[ri].col);
            }
            for (k = 0; k < 3; k++)
            {
                c[k] = r[ri].c[k] + (end ? tip : 0.0f) * T[k];
                n[k] = end ? T[k] : -T[k];
            }
            addVert(m, c, n, r[ri].col);
            for (k = 0; k < ns; k++)
            {
                addTri(m, k, (k + 1) % ns, ns);
            }
            endBatch(m);
        }
    }
}

/* direction from (px,py) along the tangent to the circle of radius c,
 * going round it clockwise (cw = 1) or anticlockwise */
static float tangentAngle(float px, float py, float c, int cw)
{
    float d = shmSqrt(px * px + py * py);
    float toward = shmAtan2(-py, -px);
    float a;

    if (d <= c + 0.01f)
    {   /* on or inside: tangential */
        float rad = shmAtan2(py, px);
        return cw ? rad - SHM_PI * 0.5f : rad + SHM_PI * 0.5f;
    }
    a = shmAsin(c / d);
    /* clockwise motion has P x d < 0: rotating the inward ray by +a does that */
    return cw ? toward + a : toward - a;
}

/* a finger (or the thumb) wrapped round the cylinder: joints j[0..n] in the
 * grip frame from the knuckle j[0]; z interpolates z0..z1 */
static void wrapChain(float x0, float y0, const float *len, const float *rad, int n, int cw,
                      float open, float opendeg, float curldeg, float z0, float z1, float (*j)[3])
{
    float ang[4], px = x0, py = y0, prev = 0.0f;
    int i;

    /* closed: each phalanx tangent to the cylinder grown by its radius */
    for (i = 0; i < n; i++)
    {
        /* v17: the widest ring of a phalanx (its joint, 1.12 x) on the cylinder */
        ang[i] = tangentAngle(px, py, s_P->radius + rad[i] * 1.12f + 0.3f, cw);
        if (i > 0)
        {   /* keep it from bending backwards */
            float f = ang[i] - prev;

            while (f > SHM_PI) f -= 2.0f * SHM_PI;
            while (f < -SHM_PI) f += 2.0f * SHM_PI;
            if (cw ? f > 0.0f : f < 0.0f)
            {
                f = 0.0f;
            }
            ang[i] = prev + f;
        }
        prev = ang[i];
        px += len[i] * shmCos(ang[i]);
        py += len[i] * shmSin(ang[i]);
    }
    /* open / extra curl: scale each joint's flexion, swing the base out */
    {
        float sgn = cw ? -1.0f : 1.0f, a = ang[0] - sgn * open * opendeg * (SHM_PI / 180.0f);
        float k = 1.0f - 0.85f * open;
        float c = sgn * curldeg * (SHM_PI / 180.0f) * (1.0f - open);

        j[0][0] = x0; j[0][1] = y0; j[0][2] = z0;
        px = x0; py = y0;
        for (i = 0; i < n; i++)
        {
            if (i > 0)
            {
                float f = ang[i] - ang[i - 1];

                while (f > SHM_PI) f -= 2.0f * SHM_PI;
                while (f < -SHM_PI) f += 2.0f * SHM_PI;
                a += f * k + c;
            }
            px += len[i] * shmCos(a);
            py += len[i] * shmSin(a);
            j[i + 1][0] = px;
            j[i + 1][1] = py;
            j[i + 1][2] = z0 + (z1 - z0) * (float) (i + 1) / (float) n;
        }
    }
}

static void lerp3(const float *a, const float *b, float t, float *o)
{
    o[0] = a[0] + (b[0] - a[0]) * t;
    o[1] = a[1] + (b[1] - a[1]) * t;
    o[2] = a[2] + (b[2] - a[2]) * t;
}

static void setRing(ShmRing *r, const float *c, float rx, float ry, float ex, const float *col)
{
    memcpy(r->c, c, sizeof(r->c));
    r->rx = rx;
    r->ry = ry;
    r->ex = ex;
    r->col = col;
}

/* one finger: tube from inside the palm through the three joints to a tip */
static void finger(ShmMesh *m, float (*j)[3], const float *back, const float *rad, int ns)
{
    static const float zref[3] = { 0.0f, 0.0f, 1.0f };
    ShmRing r[9];
    float p[3], d[3];
    int n = 0, k;
    const float *col = s_P->skin;

    for (k = 0; k < 3; k++)
    {
        p[k] = j[0][k] + back[k];
    }
    setRing(&r[n++], p, rad[0] * 1.05f, rad[0] * 0.92f, 2.0f, col);
    setRing(&r[n++], j[0], rad[0] * 1.12f, rad[0] * 1.02f, 2.0f, col);       /* knuckle */
    lerp3(j[0], j[1], 0.5f, p);
    setRing(&r[n++], p, rad[0] * 0.98f, rad[0] * 0.90f, 2.0f, col);
    setRing(&r[n++], j[1], rad[1] * 1.08f, rad[1] * 1.0f, 2.0f, col);        /* PIP */
    lerp3(j[1], j[2], 0.5f, p);
    setRing(&r[n++], p, rad[1] * 0.95f, rad[1] * 0.86f, 2.0f, col);
    setRing(&r[n++], j[2], rad[2] * 1.05f, rad[2] * 0.95f, 2.0f, col);       /* DIP */
    for (k = 0; k < 3; k++)
    {
        d[k] = j[3][k] - j[2][k];
    }
    v3norm(d);
    for (k = 0; k < 3; k++)
    {
        p[k] = j[3][k] - d[k] * rad[2] * 0.75f;
    }
    setRing(&r[n++], p, rad[2] * 0.92f, rad[2] * 0.80f, 2.0f, col);
    tube(m, r, n, ns, zref, 0, rad[2] * 0.75f);
}

void shmDefaults(ShmParams *p, float radius)
{
    memset(p, 0, sizeof(*p));
    p->radius = radius;
    p->open = 0.0f;
    p->curl = 0.0f;
    p->sleeve = 900.0f;
    p->thumbstop = 999.0f;
    p->thumblift = 0.0f;
    p->thumblay = 1.0f;
    p->thumbz = 0.0f;
    p->littlelen = 1.0f;
    p->skin[0] = 0.60f; p->skin[1] = 0.46f; p->skin[2] = 0.34f;   /* matched to the right hand on screen */
    p->cuff[0] = 0.86f; p->cuff[1] = 0.86f; p->cuff[2] = 0.84f;
    p->suit[0] = 0.17f; p->suit[1] = 0.18f; p->suit[2] = 0.22f;
    p->light[0] = -0.45f; p->light[1] = 0.75f; p->light[2] = -0.50f;
}

int shmBuild(ShmMesh *m, const ShmParams *P)
{
    /* finger table: index, middle, ring, little */
    static const float fz[4]   = { 26.0f, 8.0f, -10.0f, -27.0f };
    static const float fphi[4] = { 128.0f, 133.0f, 136.0f, 139.0f };
    static const float flen[4][3] = { { 40, 25, 20 }, { 44, 28, 21 }, { 41, 27, 21 }, { 33, 21, 18 } };
    static const float frad[4][3] = { { 9.0f, 7.9f, 7.0f }, { 9.4f, 8.2f, 7.2f }, { 8.8f, 7.7f, 6.9f }, { 7.8f, 6.9f, 6.2f } };
    static const float zref[3] = { 0.0f, 0.0f, 1.0f };
    float L[3];
    ShmParams pp = *P;
    float R = P->radius, W[3], M[3], K[3], F[3], back[3];
    ShmRing r[16];
    int f, k, n;

    m->nv = m->nt = m->nb = m->overflow = 0;
    memcpy(L, P->light, sizeof(L));
    v3norm(L);
    memcpy(pp.light, L, sizeof(L));
    s_P = &pp;

    /* the palm: wrist W, middle M (against the cylinder), knuckles K */
    W[0] = -R - 18.0f; W[1] = -74.0f; W[2] = -2.0f;
    M[0] = -R - 13.5f; M[1] = -22.0f; M[2] = -1.0f;
    K[0] = -R - 4.0f;  K[1] = R + 9.0f; K[2] = -1.0f;
    for (k = 0; k < 3; k++)
    {
        back[k] = (W[k] - K[k]);
    }
    back[2] = 0.0f;
    v3norm(back);
    for (k = 0; k < 3; k++)
    {
        back[k] *= 13.0f;
    }

    /* fingers */
    for (f = 0; f < 4; f++)
    {
        float j[4][3];
        float a = fphi[f] * (SHM_PI / 180.0f), rho = R + frad[f][0] + 5.0f;
        float fl[3];

        for (k = 0; k < 3; k++)
        {
            fl[k] = flen[f][k] * (f == 3 ? P->littlelen : 1.0f);
        }
        wrapChain(rho * shmCos(a), rho * shmSin(a), fl, frad[f], 3, 1, P->open, 28.0f, P->curl,
                  fz[f], fz[f] - (f == 0 ? 1.5f : 0.0f), j);
        finger(m, j, back, frad[f], 6);
        for (k = 0; k < 3; k++)
        {
            m->tip[f][k] = j[3][k];
        }
    }

    /* thumb: from the heel of the hand round the far side, at the muzzle end */
    {
        static const float tlen[3] = { 40.0f, 30.0f, 25.0f };
        static const float trad[3] = { 12.0f, 10.0f, 8.8f };
        float j[4][3], b[3];

        wrapChain(-R - 16.0f, -46.0f, tlen, trad, 3, 0, P->open, 22.0f, P->curl * 0.5f, 22.0f + P->thumbz, 40.0f + P->thumbz, j);
        if (P->thumbstop < 360.0f)
        {   /* v18: the v17 thumb ended level with the finger tips, right on
             * the silencer's outline seen from the camera, and read as sunk
             * into it.  Past thumbstop it is laid along the surface instead:
             * the angle it would still have wrapped becomes travel towards
             * the muzzle, at the phalanx's own radius plus thumblift. */
            float a0 = shmAtan2(j[0][1], j[0][0]), stop = P->thumbstop * (SHM_PI / 180.0f), w = 1.0f - P->open;
            float dz = 0.0f, prevz = j[0][2];
            int i;

            for (i = 1; i <= 3; i++)
            {
                float rho = shmSqrt(j[i][0] * j[i][0] + j[i][1] * j[i][1]);
                float a = shmAtan2(j[i][1], j[i][0]), over, rmin;

                /* unwrapped ccw from the heel */
                while (a < a0) a += 2.0f * SHM_PI;
                while (a > a0 + 2.0f * SHM_PI) a -= 2.0f * SHM_PI;
                while (stop < a0) stop += 2.0f * SHM_PI;
                over = a - stop;
                if (over > 0.0f)
                {
                    float az = a - w * over;

                    dz = w * over * rho * P->thumblay;
                    rmin = R + trad[i - 1] * 1.12f + 0.3f + P->thumblift * w;
                    if (rho < rmin)
                    {
                        rho = rmin;
                    }
                    j[i][0] = rho * shmCos(az);
                    j[i][1] = rho * shmSin(az);
                    j[i][2] += dz;
                }
                /* never back towards the wrist */
                if (j[i][2] < prevz)
                {
                    j[i][2] = prevz;
                }
                prevz = j[i][2];
            }
        }
        for (k = 0; k < 3; k++)
        {
            m->tip[4][k] = j[3][k];
        }
        /* the metacarpal is buried in the palm: start the tube on it */
        b[0] = -6.0f; b[1] = -12.0f; b[2] = -6.0f;
        finger(m, j, b, trad, 6);
    }

    /* the palm, from inside the wrist to past the knuckles */
    {
        float p0[3], p1[3];

        ShmRing key[5];
        static const int sub[4] = { 1, 3, 5, 3 };   /* v17: bands short enough to follow the cylinder */
        int q;

        lerp3(W, M, -0.15f, p0);
        lerp3(M, K, 0.7f, p1);
        setRing(&key[0], p0, 30.0f, 13.0f, 3.0f, P->skin);
        setRing(&key[1], W, 33.0f, 14.5f, 3.2f, P->skin);
        setRing(&key[2], M, 40.0f, 14.0f, 3.6f, P->skin);
        setRing(&key[3], p1, 43.0f, 12.0f, 3.6f, P->skin);
        setRing(&key[4], K, 42.0f, 10.0f, 3.0f, P->skin);
        n = 0;
        r[n++] = key[0];
        for (k = 0; k < 4; k++)
        {
            for (q = 1; q <= sub[k]; q++)
            {
                float t = (float) q / (float) sub[k];

                r[n] = key[k + 1];
                lerp3(key[k].c, key[k + 1].c, t, r[n].c);
                r[n].rx = key[k].rx + (key[k + 1].rx - key[k].rx) * t;
                r[n].ry = key[k].ry + (key[k + 1].ry - key[k].ry) * t;
                r[n].ex = key[k].ex + (key[k + 1].ex - key[k].ex) * t;
                n++;
            }
        }
        tube(m, r, n, 8, zref, 0, 4.0f);
    }

    /* v17: a hollow grip, never into the silencer: the skin that would reach
     * inside the held cylinder (radius already includes the skin gap) rests
     * on it instead, like flesh pressed on a tube */
    {
        int i;

        for (i = 0; i < m->nv; i++)
        {
            float *q = m->v[i].p, d = shmSqrt(q[0] * q[0] + q[1] * q[1]);

            if (d < R && d > 1e-3f)
            {
                q[0] *= R / d;
                q[1] *= R / d;
            }
        }
    }

    /* forearm, cuff, sleeve: away from the wrist, down and towards the camera */
    F[0] = -0.22f; F[1] = -1.0f; F[2] = -0.62f;
    v3norm(F);
    m->armb = m->nb;
    for (k = 0; k < 3; k++)
    {
        m->wrist[k] = W[k];
    }
    {
        float p[3];
        static const float fref[3] = { 0.0f, 0.0f, 1.0f };
        struct { float t, rx, ry; } sk[] = { { -8, 29, 18 }, { 6, 27, 19 }, { 22, 29, 21 }, { 32, 31, 23 } };
        struct { float t, rx, ry; } cf[] = { { 24, 30, 22 }, { 27, 34, 26 }, { 48, 35, 27 } };
        struct { float t, rx, ry; } sl[] = { { 40, 36, 28 }, { 46, 40, 32 }, { 120, 43, 35 }, { 0, 50, 42 } };

        n = 0;
        for (k = 0; k < 4; k++)
        {
            for (f = 0; f < 3; f++) p[f] = W[f] + F[f] * sk[k].t;
            setRing(&r[n++], p, sk[k].rx, sk[k].ry, 2.2f, P->skin);
        }
        tube(m, r, n, 8, fref, 0, 0.0f);
        n = 0;
        for (k = 0; k < 3; k++)
        {
            for (f = 0; f < 3; f++) p[f] = W[f] + F[f] * cf[k].t;
            setRing(&r[n++], p, cf[k].rx, cf[k].ry, 2.4f, P->cuff);
        }
        tube(m, r, n, 8, fref, 0, 0.0f);
        n = 0;
        sl[3].t = P->sleeve;
        for (k = 0; k < 4; k++)
        {
            for (f = 0; f < 3; f++) p[f] = W[f] + F[f] * sl[k].t;
            setRing(&r[n++], p, sl[k].rx, sl[k].ry, 2.4f, P->suit);
        }
        tube(m, r, n, 8, fref, 0, 0.0f);
    }
    s_P = NULL;
    return m->overflow ? 0 : 1;
}
