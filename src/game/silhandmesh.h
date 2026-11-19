#ifndef _SILHANDMESH_H_
#define _SILHANDMESH_H_
/* v15: Bond's left hand, forearm, shirt cuff and suit sleeve, generated at
 * run time round a cylinder (the silencer).  Plain C, no game types, so the
 * same file builds the box preview tool.  Grip frame: the cylinder's axis is
 * z (+z = towards the muzzle), the palm on the -x side, the fingers wrap over
 * +y, the thumb sits at the muzzle end, the forearm leaves towards -y/-z. */

#define SHM_MAXV   900
#define SHM_MAXT   1500
#define SHM_MAXB   96
#define SHM_BATCH  16   /* the vertex cache a batch's triangles index */

typedef struct
{
    float p[3];
    float n[3];
    unsigned char c[4];     /* shaded colour */
} ShmVert;

typedef struct
{
    int v0, nv;             /* the batch's vertices (<= SHM_BATCH) */
    int t0, nt;             /* its triangles, indices local to the batch */
} ShmBatch;

typedef struct
{
    ShmVert v[SHM_MAXV];
    unsigned char t[SHM_MAXT][3];
    ShmBatch b[SHM_MAXB];
    int nv, nt, nb;
    int armb;               /* batches armb.. are the forearm, cuff and sleeve */
    float wrist[3];         /* where the forearm leaves the palm (its pivot) */
    float tip[5][3];        /* v18: the finger tips (index..little) and the thumb tip */
    int overflow;
} ShmMesh;

typedef struct
{
    float radius;           /* the cylinder held */
    float open;             /* 0 = gripped, 1 = fingers open */
    float curl;             /* extra finger flexion, degrees (tuning) */
    float sleeve;           /* sleeve length */
    float skin[3], cuff[3], suit[3];
    float light[3];         /* prelit light direction, grip frame */
    /* v18: the thumb wraps from the heel of the hand round the cylinder only
     * up to the angle thumbstop (deg about z from +x, ccw); the rest of it
     * lies along the surface towards the muzzle, thumblift further out.
     * thumbstop >= 360 = off (the v17 thumb) */
    float thumbstop, thumblift;
    /* v18: thumb travel along the surface per unwrapped angle (1 = v18a),
     * thumb shift along z, little finger length scale */
    float thumblay, thumbz, littlelen;
} ShmParams;

void shmDefaults(ShmParams *p, float radius);
int shmBuild(ShmMesh *m, const ShmParams *p);

#endif
