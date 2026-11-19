/**
 * gunsilencer.c - v13 (port only): screw the silencer on and off.
 *
 * The PP7 (ITEM_WPPK / ITEM_WPPKSIL) and the D5K (ITEM_MP5K / ITEM_MP5KSIL)
 * each exist as a plain and a silenced item; the item decides stats and sound.
 * The [controls] silencer key (default V, rightstick on the Standard pad
 * layouts) swaps the right-hand gun between the two, with a first-person
 * animation:
 *
 *   attach  gun tilts to show the barrel, the silencer comes up from below
 *           the screen, lines up in front of the muzzle, 3.5 turns while the
 *           thread draws it back, a tightening jerk and click, gun back to rest
 *   detach  gun tilts, a break-loose jerk and click, 3.5 turns off, the
 *           silencer pulls off the muzzle and drops out of the frame
 *
 * HOW IT DRAWS. The silenced gun model's silencer is one display list
 * (the DL with the most forward geometry: wppksil 0x3db0, mp5ksil 0xa08). After
 * each load of a silenced model into a hand buffer (gun.c) its G_MTX loads are
 * pointed at one EXTRA matrix slot (numMatrices + 1 in the hand's header copy),
 * which gunUpdateAndFire fills every tick with rwmtx[0] * S. At rest S is the
 * identity, so the drawn gun is bit-identical to the stock one. The gun itself
 * gets gunmtx * L (model space, after sway, bob and the hand pose), so all the
 * usual motion stays on top. Both are pure functions of the move's elapsed
 * seconds, advanced by g_GlobalTimerDelta every tick (sub-ticks included), so
 * the motion is the same at 60, 144 or any tick rate, and frozen while paused.
 *
 * RULES. One player, right hand, no left-hand gun, idle hand state (no reload,
 * switch or fire anim), not in the watch, controls not locked, alive. Firing
 * and reloading wait while a move runs; a weapon switch, the watch, a pause or
 * death cancel it (back to how it was, the gun eases back over 0.2 s). The
 * magazine is untouched (same item family, same 9mm). Inventory: unscrewing
 * the only silenced gun replaces it by the plain one and pockets the silencer
 * (this level); screwing on needs a silenced twin in the inventory, a pocketed
 * silencer or [display] silencer_any=1. Option [display] silencer_removable
 * (default 1) turns the whole feature off; nothing below runs then and no
 * model is patched.
 *
 * Dev harness only (PORT_DEV_ENV, no effect in a release build):
 *   GE_SILENCER_TOGGLE_AT=f1,f2,..  press the silencer key on those ticks
 *   GE_SIL_TIMESCALE=0.25            slow motion of the move only
 *   GE_SIL_DEBUG=1                   log patch and state changes
 *   GE_SIL_FREEZE=t                  hold the move at t (of 2.6) seconds
 *   GE_SIL_HAND=roll,grip,squeeze,curl  tune the left hand's grip
 */
#ifndef TARGET_N64
#include <ultra64.h>
#include "port_dev.h"
#include <stdio.h>
#include <stdlib.h>
#include <bondconstants.h>
#include <bondtypes.h>
#include <bondgame.h>
#include <music.h>
#include <snd.h>
#include "bondview.h"
#include "bondinv.h"
#include "gun.h"
#include "player.h"
#include "lv.h"
#include "matrixmath.h"

extern s32 portVideoSilencerRemovable(void);
extern s32 portVideoSilencerAny(void);
extern s32 portVideoSilencerAnimMs(void);
extern s32 portVideoSilencerHand(void);
extern InvItem *bondinvGetInvItem(ITEM_IDS weapon);
extern ALSoundState *portSndPlaySfxPitched(void *soundBankv, s16 soundIndex, f32 pitch);
extern float expf(float);
extern u8 *getPlayerWeaponBufferForHand(GUNHAND hand);
extern u32 getSizeBufferWeaponInHand(s32 hand);
extern void used_to_load_1st_person_model_on_demand(GUNHAND hand);
extern void bondinvDetermineEquippedItem(void);
extern int strcmp(const char *, const char *);

void gunSilencerCancel(void);

enum { SIL_IDLE = 0, SIL_ATTACH, SIL_DETACH };

/* the base timeline, in seconds at the nominal 1.5 s length */
#define SIL_BASE_LEN   2.6f
#define SIL_STROKES    7          /* grip-twist-regrip cycles of the left hand */
#define SIL_STROKE_DEG 95.0f      /* one twist of the wrist */
#define SIL_TIGHT_DEG  14.0f
#define SIL_FADE_LEN   0.2f

typedef struct
{
    f32 yaw, pitch, roll;   /* gun, degrees, model space about the pivot */
    f32 ox, oy, oz;         /* gun offset, model units */
    f32 spin;               /* silencer about its own axis, radians */
    f32 dz;                 /* silencer distance in front of its seat */
    f32 appr;               /* 0 = on the axis, 1 = out of the frame below */
    f32 wob;                /* axis wobble, radians */
    f32 wobphase;
    /* v14: Bond's left hand */
    f32 hroll;              /* the hand about the silencer axis, radians */
    f32 happr;              /* like appr, for the hand */
    f32 hdz;                /* the hand along the axis */
    f32 hopen;              /* 0 = gripping, 1 = let go */
    s32 hvis;
} SilPose;

typedef struct
{
    s32 mode;
    f32 t;            /* seconds into the move, base timeline */
    s32 plain;
    s32 sil;
    s32 family;       /* 0 PP7, 1 D5K */
    s32 committed;    /* past the point of no return */
    s32 cues;         /* sounds already played (bits) */
    s32 swapped;      /* detach: plain model loaded at the end of the pull */
    f32 fade;         /* seconds left of a cancelled move's ease-back */
    SilPose fadepose;
    SilPose pose;     /* the pose this tick */
    s32 pocket[2];    /* silencers taken off this level, per family */
    s32 trainused[2]; /* v4u: Train's start-of-level pocket silencer is on a gun */
    s32 silidx[2];    /* per hand: the silencer's matrix slot, -1 none */
    s32 silfam[2];
    s32 request;
    f32 hfade;        /* the hand's appr when a move was cancelled */
} SilState;

static SilState s_Sil[4];
static s32 s_SilDebug = -1;

static SilState *silState(void)
{
    s32 p = get_cur_playernum();

    if (p < 0 || p > 3)
    {
        p = 0;
    }
    return &s_Sil[p];
}

static s32 silDbg(void)
{
    if (s_SilDebug < 0)
    {
        const char *e = PORT_DEV_ENV("GE_SIL_DEBUG");
        s_SilDebug = (e != NULL && e[0] != '0');
    }
    return s_SilDebug;
}

static s32 silFamily(s32 item)
{
    if (item == ITEM_WPPK || item == ITEM_WPPKSIL)
    {
        return 0;
    }
    if (item == ITEM_MP5K || item == ITEM_MP5KSIL)
    {
        return 1;
    }
    return -1;
}

static s32 silIsSilenced(s32 item)
{
    return item == ITEM_WPPKSIL || item == ITEM_MP5KSIL;
}

static s32 silPlainOf(s32 family) { return family == 0 ? ITEM_WPPK : ITEM_MP5K; }
static s32 silSilOf(s32 family) { return family == 0 ? ITEM_WPPKSIL : ITEM_MP5KSIL; }

/* ---- easing -------------------------------------------------------------- */

static f32 silClamp01(f32 x)
{
    return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
}

static f32 silSpan(f32 t, f32 a, f32 b)
{
    return silClamp01((t - a) / (b - a));
}

/* quintic smoothstep: zero velocity and acceleration at both ends */
static f32 silEase(f32 x)
{
    x = silClamp01(x);
    return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f);
}

static f32 silEaseOut3(f32 x)
{
    x = 1.0f - silClamp01(x);
    return 1.0f - x * x * x;
}

static f32 silEaseIn3(f32 x)
{
    x = silClamp01(x);
    return x * x * x;
}

/* overshoots a little and settles: a nut snugging home */
static f32 silEaseOutBack(f32 x)
{
    const f32 c = 1.9f;
    x = silClamp01(x) - 1.0f;
    return 1.0f + (c + 1.0f) * x * x * x + c * x * x;
}

/* a damped kick: 0 at dt=0, one sharp swing and a few small ones */
static f32 silKick(f32 dt, f32 period, f32 decay)
{
    if (dt <= 0.0f)
    {
        return 0.0f;
    }
    return expf(-dt / decay) * sinf(M_TAU_F * dt / period);
}

/* the screw as strokes of the hand over [t0, t1]: grip and twist (the
 * silencer turns with the hand), let go and turn the wrist back (the silencer
 * stays), grip again.  prog: thread progress 0..1, it only moves while
 * gripping; hr: the wrist, -0.5 -> 0.5 strokes per twist; open: 0 gripping,
 * 1 let go; react: 0..1 the effort of a twist.  The last stroke ends gripped. */
static void silStrokes(f32 t, f32 t0, f32 t1, s32 n, f32 *prog, f32 *hr, f32 *open, f32 *react)
{
    const f32 tw = 0.62f;
    f32 x = silClamp01((t - t0) / (t1 - t0)) * ((f32) (n - 1) + tw);
    s32 k = (s32) x;
    f32 u = x - (f32) k;

    if (k >= n)
    {
        k = n - 1;
        u = tw;
    }
    if (k == n - 1 && u > tw)
    {
        u = tw;
    }
    if (u < tw || (k == n - 1))
    {
        f32 w = silEase(u / tw);

        *prog = ((f32) k + w) / (f32) n;
        *hr = -0.5f + w;
        *open = 0.0f;
        *react = sinf(3.1415927f * w);
    }
    else
    {
        f32 v = silEase((u - tw) / (1.0f - tw));
        f32 o = sinf(3.1415927f * silClamp01((u - tw) / (1.0f - tw)));

        *prog = ((f32) k + 1.0f) / (f32) n;
        *hr = 0.5f - v;
        *open = o;
        *react = 0.0f;
    }
}

/* ---- the poses ----------------------------------------------------------- */

/* per family: the silencer's seat (rear centre) and the thread length */
static void silSeat(s32 family, f32 *ax, f32 *ay, f32 *az, f32 *len)
{
    if (family == 1)
    {   /* mp5ksil 0xa08: x -20..20, y 44..84, z 310..511 */
        *ax = 0.0f; *ay = 64.0f; *az = 310.0f; *len = 201.0f;
    }
    else
    {   /* wppksil 0x3db0: x -16..16, y 40..73, z 182..331 */
        *ax = 0.0f; *ay = 56.5f; *az = 182.0f; *len = 149.0f;
    }
}

/* the tilted "show the barrel" pose, tunable on the box (GE_SIL_POSE) */
static void silTiltPose(s32 family, SilPose *p)
{
    static s32 init = 0;
    static f32 v[6] = { 32.0f, -10.0f, -14.0f, -30.0f, 25.0f, 40.0f };

    if (!init)
    {
        const char *e = PORT_DEV_ENV("GE_SIL_POSE");
        init = 1;
        if (e != NULL)
        {
            sscanf(e, "%f,%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
        }
    }
    p->yaw = v[0];
    p->pitch = v[1];
    p->roll = v[2];
    p->ox = v[3];
    p->oy = v[4];
    p->oz = v[5] * (family == 1 ? 0.6f : 1.0f);
}

static void silPoseAt(SilState *s, f32 t, SilPose *out)
{
    SilPose tilt;
    f32 w, k, ts, theta, tight, f, stroke;
    f32 len, ax, ay, az, gap;
    f32 prog, hr, op, react;

    silSeat(s->family, &ax, &ay, &az, &len);
    gap = len * 0.11f;                 /* thread travel over the strokes */
    stroke = SIL_STROKE_DEG * (M_TAU_F / 360.0f);
    theta = (f32) SIL_STROKES * stroke;
    tight = SIL_TIGHT_DEG * (M_TAU_F / 360.0f);
    silTiltPose(s->family, &tilt);

    /* tilt in over 0.40 s, back out over the last 0.40 s */
    w = silEase(t / 0.40f);
    f = silEase((SIL_BASE_LEN - t) / 0.40f);
    if (f < w)
    {
        w = f;
    }
    out->yaw = tilt.yaw * w;
    out->pitch = tilt.pitch * w;
    out->roll = tilt.roll * w;
    out->ox = tilt.ox * w;
    out->oy = tilt.oy * w;
    out->oz = tilt.oz * w;
    out->wob = 0.0f;
    out->wobphase = 0.0f;
    out->hvis = 1;

    if (s->mode == SIL_ATTACH)
    {
        f32 g = silEaseOutBack(silSpan(t, 1.94f, 2.06f));

        silStrokes(t, 0.66f, 1.92f, SIL_STROKES, &prog, &hr, &op, &react);
        ts = 2.03f;                                         /* seated */
        out->appr = 1.0f - silEaseOut3(silSpan(t, 0.02f, 0.62f));
        out->spin = -(theta * (1.0f - prog) + tight * (1.0f - g));
        out->dz = gap * (1.0f - prog);
        /* lines up with a settling wobble that the thread straightens out */
        out->wob = (2.2f * (M_TAU_F / 360.0f)) * (1.0f - silEase(silSpan(t, 0.45f, 1.30f)));
        out->wobphase = out->spin * 0.5f + 1.3f;
        /* the hand: carries it in, works it on, lets go and leaves */
        out->hroll = hr * stroke + tight * g;
        out->hdz = out->dz;
        out->hopen = op + silEase(silSpan(t, 2.08f, 2.18f));
        out->happr = (t < 2.0f) ? out->appr : silEaseIn3(silSpan(t, 2.14f, 2.52f));
        out->hvis = t < 2.52f;
        /* each twist works the gun against the right hand a little */
        out->roll -= 1.3f * react;
        out->yaw += 0.4f * react;
        /* the tightening jerk */
        k = silKick(t - ts, 0.20f, 0.085f);
        out->roll += 4.0f * k;
        out->yaw -= 1.8f * k;
        out->oy -= 3.0f * k;
    }
    else
    {
        f32 brk = silEase(silSpan(t, 0.60f, 0.70f));

        silStrokes(t, 0.74f, 1.94f, SIL_STROKES, &prog, &hr, &op, &react);
        ts = 0.64f;                                         /* breaks loose */
        out->spin = -(tight * brk + theta * prog);
        out->dz = gap * prog;
        /* off the thread it sags and swings free */
        out->wob = (2.2f * (M_TAU_F / 360.0f)) * silEase(silSpan(t, 1.80f, 2.00f));
        out->wobphase = out->spin * 0.5f + 1.3f;
        out->appr = silEaseIn3(silSpan(t, 1.98f, 2.42f));
        out->hroll = 0.5f * stroke - tight * brk - (hr + 0.5f) * stroke;
        out->hdz = out->dz;
        out->hopen = (1.0f - silEase(silSpan(t, 0.44f, 0.58f))) + op;
        out->happr = (t < 1.0f) ? 1.0f - silEaseOut3(silSpan(t, 0.05f, 0.50f)) : out->appr;
        out->hvis = t < 2.42f;
        out->roll += 1.3f * react;
        out->yaw -= 0.4f * react;
        k = silKick(t - ts, 0.20f, 0.085f);
        out->roll -= 4.0f * k;
        out->yaw += 1.8f * k;
        out->oy -= 3.0f * k;
        /* the pull jolts the gun forward a little */
        k = silKick(t - 2.00f, 0.26f, 0.10f);
        out->oz += 6.0f * k;
    }
    if (out->hopen > 1.0f)
    {
        out->hopen = 1.0f;
    }
}

/* ---- matrices (Mtxf m[col][row], column vectors) -------------------------- */

static void silIdent(Mtxf *m)
{
    matrix_4x4_set_identity(m);
}

static void silTrans(Mtxf *m, f32 x, f32 y, f32 z)
{
    silIdent(m);
    m->m[3][0] = x;
    m->m[3][1] = y;
    m->m[3][2] = z;
}

/* rotation by a radians about the unit axis (x, y, z) */
static void silRot(Mtxf *m, f32 a, f32 x, f32 y, f32 z)
{
    f32 c = cosf(a), s = sinf(a), t = 1.0f - c;

    silIdent(m);
    m->m[0][0] = t * x * x + c;     m->m[1][0] = t * x * y - s * z; m->m[2][0] = t * x * z + s * y;
    m->m[0][1] = t * x * y + s * z; m->m[1][1] = t * y * y + c;     m->m[2][1] = t * y * z - s * x;
    m->m[0][2] = t * x * z - s * y; m->m[1][2] = t * y * z + s * x; m->m[2][2] = t * z * z + c;
}

/* m = m * r */
static void silMul(Mtxf *m, Mtxf *r)
{
    Mtxf o;

    matrix_4x4_multiply(m, r, &o);
    *m = o;
}

/* the gun: L = T(off) T(pivot) Ry Rx Rz T(-pivot) */
static void silGunMtx(s32 family, const SilPose *p, Mtxf *out)
{
    const f32 d = M_TAU_F / 360.0f;
    const f32 px = 0.0f, py = -30.0f, pz = (family == 1) ? 40.0f : 10.0f; /* the wrist */
    Mtxf r;

    silTrans(out, p->ox + px, p->oy + py, p->oz + pz);
    silRot(&r, p->yaw * d, 0.0f, 1.0f, 0.0f);   silMul(out, &r);
    silRot(&r, p->pitch * d, 1.0f, 0.0f, 0.0f); silMul(out, &r);
    silRot(&r, p->roll * d, 0.0f, 0.0f, 1.0f);  silMul(out, &r);
    silTrans(&r, -px, -py, -pz);                silMul(out, &r);
}

/* a frame on the silencer's axis relative to the gun:
 *   F = T(seat + dz + path(appr)) Rapproach(appr) Rwobble Rz(spin) T(-seat) */
static void silFrameMtx(s32 family, f32 a, f32 dz, f32 wob, f32 wobphase, f32 spin, Mtxf *out)
{
    f32 ax, ay, az, len;
    f32 u = 1.0f - a;
    f32 bx, by, bz;
    Mtxf r;

    silSeat(family, &ax, &ay, &az, &len);
    /* cubic Bezier from the axis (a = 0) down and out of the frame (a = 1):
     * it rises in front of the muzzle and slides back onto it */
    {
        const f32 k = len / 149.0f;
        const f32 p1x = 0.0f,   p1y = -10.0f * k, p1z = 70.0f * k;
        const f32 p2x = -50.0f * k, p2y = -380.0f * k, p2z = 140.0f * k;
        const f32 p3x = -140.0f * k, p3y = -1500.0f * k, p3z = 20.0f * k;
        bx = 3.0f * u * u * a * p1x + 3.0f * u * a * a * p2x + a * a * a * p3x;
        by = 3.0f * u * u * a * p1y + 3.0f * u * a * a * p2y + a * a * a * p3y;
        bz = 3.0f * u * u * a * p1z + 3.0f * u * a * a * p2z + a * a * a * p3z;
    }

    silTrans(out, ax + bx, ay + by, az + dz + bz);
    /* in the hand it is held nose up and turned out a little */
    silRot(&r, -0.95f * a, 1.0f, 0.0f, 0.0f); silMul(out, &r);
    silRot(&r, 0.35f * a, 0.0f, 1.0f, 0.0f);  silMul(out, &r);
    if (wob != 0.0f)
    {
        silRot(&r, wob, cosf(wobphase), sinf(wobphase), 0.0f);
        silMul(out, &r);
    }
    silRot(&r, spin, 0.0f, 0.0f, 1.0f);    silMul(out, &r);
    silTrans(&r, -ax, -ay, -az);           silMul(out, &r);
}

static void silSilMtx(s32 family, const SilPose *p, Mtxf *out)
{
    silFrameMtx(family, p->appr, p->dz, p->wob, p->wobphase, p->spin, out);
}

static void silPoseLerp(const SilPose *a, f32 w, SilPose *o)
{
    /* the fade only ever eases the GUN back; the silencer is seated or gone */
    *o = *a;
    o->yaw *= w; o->pitch *= w; o->roll *= w;
    o->ox *= w; o->oy *= w; o->oz *= w;
}

/* ---- model patch (gun.c, after each first-person model load) -------------- */

static s32 silDlMinZ(struct ModelRoData_DisplayListRecord *dl, s32 *nv)
{
    s32 i, mz = 0x7fff;

    *nv = 0;
    if (dl == NULL || dl->Vertices == NULL)
    {
        return -0x8000;
    }
    *nv = dl->numVertices;
    for (i = 0; i < dl->numVertices; i++)
    {
        if (dl->Vertices[i].coord.z < mz)
        {
            mz = dl->Vertices[i].coord.z;
        }
    }
    return mz;
}

/* point every G_MTX of a DL at slot idx; 0 if it holds anything unexpected */
static s32 silRetargetDl(Gfx *g, s32 idx, s32 dryrun)
{
    s32 i, n = 0;

    if (g == NULL)
    {
        return 1;
    }
    for (i = 0; i < 2048; i++)
    {
        u32 op = (u32) (g[i].words.w0 >> 24) & 0xff;

        if (op == (u32) (G_ENDDL & 0xff))
        {
            return dryrun ? (n > 0) : 1;
        }
        if (op == (u32) (G_MTX & 0xff))
        {
            u32 w1 = (u32) g[i].words.w1;

            if (w1 != 0x03000000u && w1 != 0x03000000u + (u32) idx * 0x40u)
            {
                return 0;   /* a matrix we don't know: leave the model alone */
            }
            if (!dryrun)
            {
                g[i].words.w1 = 0x03000000u + (u32) idx * 0x40u;
            }
            n++;
        }
        if (op == (u32) (G_DL & 0xff))
        {
            return 0;       /* nested lists: not the silencer we know */
        }
    }
    return 0;
}

/* ---- v14: Bond's left hand ----------------------------------------------
 * The PP7's first-person model carries Bond's right hand round the grip.  At
 * load its DL nodes are copied (their G_MTX loads pointed at two new slots,
 * every triangle's winding reversed for the mirror) and called from the
 * silencer's node, so the hand is drawn with the gun's own textures, lights
 * and render mode.  Its matrix mirrors the hand to a left one and puts the
 * grip (a cylinder of the silencer's radius) round the silencer's axis. */

#define SIL_HAND_NODES 8
#define SIL_HAND_GFX   1200

typedef struct
{
    s16 node;   /* depth-first index in the model */
    s16 nv;     /* vertex count, to know it is the model we know */
} SilHandPart;

/* wppksil: palm, fingers, thumb, cuff and sleeve; 27 is the index finger
 * (its own matrix, the trigger finger) */
static const SilHandPart s_HandWppk[SIL_HAND_NODES] = {
    { 14, 63 }, { 20, 30 }, { 21, 42 }, { 22, 42 }, { 27, 57 }, { 31, 73 }, { 35, 87 }, { 38, 130 },
};

typedef struct
{
    s32 ok;
    s32 slot;           /* the hand's matrix, slot + 1 the index finger's */
    s32 fslot;          /* the finger's slot in the source model */
    f32 fo[3];          /* the finger joint relative to matrix 0 */
    Gfx *silorig;       /* the silencer's own list */
    Gfx wrap[SIL_HAND_NODES + 2];
    Gfx gfx[SIL_HAND_GFX];
} SilHand;

static SilHand s_Hand[2];

static f32 s_HandTune[5] = { 225.0f, 0.60f, 1.0f, 0.0f, 0.0f };   /* roll, grip, squeeze, curl, spare */

static void silHandTune(void)
{
    static s32 init = 0;

    if (!init)
    {
        const char *e = PORT_DEV_ENV("GE_SIL_HAND");

        init = 1;
        if (e != NULL)
        {
            sscanf(e, "%f,%f,%f,%f,%f", &s_HandTune[0], &s_HandTune[1], &s_HandTune[2], &s_HandTune[3], &s_HandTune[4]);
        }
    }
}

static ModelNode *silNodeAt(ModelNode *root, s32 want)
{
    ModelNode *node = root;
    s32 i = 0;

    while (node != NULL && i < 4096)
    {
        if (i == want)
        {
            return node;
        }
        i++;
        if (node->Child != NULL)
        {
            node = node->Child;
        }
        else
        {
            while (node != NULL && node->Next == NULL)
            {
                node = node->Parent;
            }
            if (node != NULL)
            {
                node = node->Next;
            }
        }
    }
    return NULL;
}

/* copy one DL for the mirrored hand; the number of commands, 0 = refused */
static s32 silHandCopyDl(SilHand *h, Gfx *src, Gfx *dst, s32 room)
{
    s32 i;

    for (i = 0; i < room; i++)
    {
        u32 w0 = (u32) src[i].words.w0, w1 = (u32) src[i].words.w1;
        u32 op = (w0 >> 24) & 0xff;

        if (op == (u32) (G_MTX & 0xff))
        {
            if (w1 == 0x03000000u)
            {
                w1 = 0x03000000u + (u32) h->slot * 0x40u;
            }
            else if (h->fslot > 0 && w1 == 0x03000000u + (u32) h->fslot * 0x40u)
            {
                w1 = 0x03000000u + (u32) (h->slot + 1) * 0x40u;
            }
            else
            {
                return 0;
            }
        }
        else if (op == 0xbfu)
        {   /* G_TRI1: v0 v1 v2 -> v0 v2 v1 */
            w1 = (w1 & 0xffff0000u) | ((w1 & 0xffu) << 8) | ((w1 >> 8) & 0xffu);
        }
        else if (op == 0xb1u)
        {   /* G_TRI4: swap each triangle's first two corners (the w1 nibbles) */
            w1 = ((w1 & 0x0f0f0f0fu) << 4) | ((w1 >> 4) & 0x0f0f0f0fu);
        }
        else if (op == (u32) (G_DL & 0xff))
        {
            return 0;
        }
        dst[i].words.w0 = src[i].words.w0;
        dst[i].words.w1 = w1;
        if (op == (u32) (G_ENDDL & 0xff))
        {
            return i + 1;
        }
    }
    return 0;
}

/* after the silencer is on slot `slot - 1`: build the hand, 1 if it is drawn */
static s32 silHandBuild(GUNHAND hand, s32 item, ModelFileHeader *hdr, ModelNode *silnode, s32 slot)
{
    SilHand *h = &s_Hand[hand];
    struct ModelRoData_DisplayListRecord *sdl = &silnode->Data->DisplayList;
    const SilHandPart *parts;
    s32 i, used = 0, n = 0;
    Gfx *g;

    h->ok = 0;
    if (item != ITEM_WPPKSIL)
    {
        return 0;     /* the D5K's model has no hand of its own */
    }
    parts = s_HandWppk;
    h->slot = slot;
    h->fslot = -1;
    h->fo[0] = h->fo[1] = h->fo[2] = 0.0f;

    for (i = 0; i < SIL_HAND_NODES; i++)
    {
        ModelNode *nd = silNodeAt(hdr->RootNode, parts[i].node);
        struct ModelRoData_DisplayListRecord *dl;
        s32 k;

        if (nd == NULL || nd->Opcode != 4 || nd->Data == NULL)
        {
            return 0;
        }
        dl = &nd->Data->DisplayList;
        if (dl->numVertices != parts[i].nv || dl->BaseAddr != sdl->BaseAddr || dl->Primary == NULL
            || dl->Secondary != NULL || dl->ModelType != sdl->ModelType)
        {
            return 0;
        }
        /* a list on a matrix of its own: the finger; find its group */
        for (k = 0; k < 512; k++)
        {
            u32 w0 = (u32) dl->Primary[k].words.w0, w1 = (u32) dl->Primary[k].words.w1;

            if (((w0 >> 24) & 0xff) == (u32) (G_ENDDL & 0xff))
            {
                break;
            }
            if (((w0 >> 24) & 0xff) == (u32) (G_MTX & 0xff) && w1 != 0x03000000u)
            {
                s32 fs = (s32) ((w1 - 0x03000000u) / 0x40u);
                ModelNode *p = nd->Parent;

                if (h->fslot >= 0 && h->fslot != fs)
                {
                    return 0;
                }
                if (h->fslot < 0)
                {
                    h->fslot = fs;
                    while (p != NULL && p->Opcode != 2)
                    {
                        p = p->Parent;
                    }
                    if (p == NULL || p->Data == NULL || p->Data->Group.MatrixID0 != fs)
                    {
                        return 0;
                    }
                    /* up to (not including) the group on matrix 0 */
                    while (p != NULL)
                    {
                        if (p->Opcode == 2 && p->Data != NULL)
                        {
                            if (p->Data->Group.MatrixID0 == 0)
                            {
                                break;
                            }
                            h->fo[0] += p->Data->Group.Origin.x;
                            h->fo[1] += p->Data->Group.Origin.y;
                            h->fo[2] += p->Data->Group.Origin.z;
                        }
                        p = p->Parent;
                    }
                }
            }
        }
    }

    g = h->wrap;
    gSPDisplayList(g++, sdl->Primary);
    for (i = 0; i < SIL_HAND_NODES; i++)
    {
        ModelNode *nd = silNodeAt(hdr->RootNode, parts[i].node);
        s32 c = silHandCopyDl(h, nd->Data->DisplayList.Primary, &h->gfx[used], SIL_HAND_GFX - used);

        if (c <= 0)
        {
            return 0;
        }
        gSPDisplayList(g++, &h->gfx[used]);
        used += c;
        n++;
    }
    gSPEndDisplayList(g++);
    h->silorig = sdl->Primary;
    sdl->Primary = h->wrap;
    h->ok = 1;
    if (silDbg())
    {
        fprintf(stderr, "ge: silencer: hand: %d lists, %d cmds, matrices %d/%d, finger slot %d at %.1f %.1f %.1f\n",
                n, used, slot, slot + 1, h->fslot, h->fo[0], h->fo[1], h->fo[2]);
    }
    return 1;
}

/* the hand's grip on the silencer: hand model -> silencer model space
 *   G = T(seat + grip) Rz(roll) T(let go) S(squeeze) Mirror(x) B T(-c)
 * B turns the PP7's grip axis a onto z, c is the grip's centre */
static void silHandGrip(s32 family, f32 open, Mtxf *out)
{
    const f32 d = M_TAU_F / 360.0f;
    f32 ax, ay, az, len, sq;
    Mtxf r;

    silHandTune();
    silSeat(family, &ax, &ay, &az, &len);
    sq = s_HandTune[2] * (family == 1 ? 1.2f : 1.0f) * (1.0f + 0.10f * open);

    silTrans(out, ax, ay, az + len * s_HandTune[1]);
    silRot(&r, s_HandTune[0] * d, 0.0f, 0.0f, 1.0f); silMul(out, &r);
    silTrans(&r, 0.0f, 9.0f * open, 0.0f);          silMul(out, &r);
    silIdent(&r);
    r.m[0][0] = -sq;
    r.m[1][1] = sq;
    silMul(out, &r);
    {   /* rows e1 = x, e2 = a x e1, a = (0, .98, .2) */
        const f32 ay_ = 0.97980f, az_ = 0.19996f;

        silIdent(&r);
        r.m[0][0] = 1.0f;  r.m[1][0] = 0.0f;  r.m[2][0] = 0.0f;
        r.m[0][1] = 0.0f;  r.m[1][1] = az_;   r.m[2][1] = -ay_;
        r.m[0][2] = 0.0f;  r.m[1][2] = ay_;   r.m[2][2] = az_;
        silMul(out, &r);
    }
    silTrans(&r, 3.5f, 6.4f, -46.6f);               silMul(out, &r);   /* the grip centre (box-tuned) */
}

/* slot and slot + 1 for a pose; hidden = all points collapse onto one */
static void silHandWrite(GUNHAND hand, s32 family, const SilPose *p, Mtxf *mtxs)
{
    SilHand *h = &s_Hand[hand];
    Mtxf f, g, t;

    if (p == NULL || !p->hvis)
    {
        s32 k;

        for (k = 0; k < 2; k++)
        {
            Mtxf *m = &mtxs[h->slot + k];

            *m = mtxs[0];
            m->m[0][0] = m->m[0][1] = m->m[0][2] = 0.0f;
            m->m[1][0] = m->m[1][1] = m->m[1][2] = 0.0f;
            m->m[2][0] = m->m[2][1] = m->m[2][2] = 0.0f;
        }
        return;
    }
    silFrameMtx(family, p->happr, p->hdz, p->wob, p->wobphase, p->hroll, &f);
    silHandGrip(family, p->hopen, &g);
    silMul(&f, &g);
    matrix_4x4_multiply(&mtxs[0], &f, &mtxs[h->slot]);
    /* the index finger: its joint, curled in as the hand closes */
    silTrans(&t, h->fo[0], h->fo[1], h->fo[2]);
    if (s_HandTune[3] != 0.0f)
    {
        Mtxf r;

        silRot(&r, s_HandTune[3] * (M_TAU_F / 360.0f) * (1.0f - p->hopen), 0.0f, 1.0f, 0.0f);
        silMul(&t, &r);
    }
    matrix_4x4_multiply(&mtxs[h->slot], &t, &mtxs[h->slot + 1]);
}

void gunSilencerAfterModelLoad(GUNHAND hand, s32 item)
{
    SilState *s = silState();
    ModelFileHeader *hdr;
    ModelNode *node, *best = NULL;
    u8 *buf;
    u32 bufsz;
    s32 bestz = -0x8000, bestnv = 0, idx, fam, guard = 0;

    if ((u32) hand > 1)
    {
        return;
    }
    s->silidx[hand] = -1;

    hdr = &g_CurrentPlayer->copy_of_body_obj_header[hand];
    buf = getPlayerWeaponBufferForHand(hand);
    bufsz = getSizeBufferWeaponInHand(hand);

    {   /* GE_SIL_DUMP=1: every DL node of this model to /tmp/sildump_<item>.txt */
        const char *e = PORT_DEV_ENV("GE_SIL_DUMP");
        if (e != NULL && e[0] == '1')
        {
            char fn[64];
            FILE *f;
            s32 ni = 0, i;
            sprintf(fn, "/tmp/sildump_%d.txt", item);
            f = fopen(fn, "w");
            node = hdr->RootNode;
            guard = 0;
            while (f != NULL && node != NULL && guard++ < 4096)
            {
                fprintf(f, "NODE %d op %d parent %p self %p\n", ni, node->Opcode, (void *) node->Parent, (void *) node);
                if ((node->Opcode & 0xff) == 2 && node->Data != NULL)
                {
                    ModelRoData_GroupRecord *gr = &node->Data->Group;
                    fprintf(f, "GROUP %f %f %f joint %d mtx %d %d\n", gr->Origin.x, gr->Origin.y, gr->Origin.z, gr->JointID, gr->MatrixID0, gr->MatrixID1);
                }
                if ((node->Opcode & 0xff) == 4 && node->Data != NULL)
                {
                    struct ModelRoData_DisplayListRecord *dl = &node->Data->DisplayList;
                    Gfx *lists[2];
                    s32 li;
                    lists[0] = dl->Primary; lists[1] = dl->Secondary;
                    fprintf(f, "DL type %d nv %d base %p vtx %p\n", dl->ModelType, dl->numVertices, dl->BaseAddr, (void *) dl->Vertices);
                    for (i = 0; dl->Vertices != NULL && i < dl->numVertices; i++)
                    {
                        Vertex *v = &dl->Vertices[i];
                        fprintf(f, "V %d %d %d %d %d %d %d %d %d\n", v->coord.x, v->coord.y, v->coord.z, v->s, v->t, v->r, v->g, v->b, v->a);
                    }
                    for (li = 0; li < 2; li++)
                    {
                        Gfx *g = lists[li];
                        for (i = 0; g != NULL && i < 4096; i++)
                        {
                            fprintf(f, "G%d %08x %08x\n", li, (u32) g[i].words.w0, (u32) g[i].words.w1);
                            if (((g[i].words.w0 >> 24) & 0xff) == (G_ENDDL & 0xff)) break;
                        }
                    }
                }
                ni++;
                if (node->Child != NULL) { node = node->Child; }
                else
                {
                    while (node != NULL && node->Next == NULL) { node = node->Parent; }
                    if (node != NULL) { node = node->Next; }
                }
            }
            if (f != NULL) { fclose(f); }
        }
    }

    fam = silFamily(item);
    if (!silIsSilenced(item) || fam < 0 || !portVideoSilencerRemovable() || getPlayerCount() != 1)
    {
        return;
    }

    /* depth-first over the node tree: the silencer is the DL reaching
     * furthest forward (largest minimum z) */
    node = hdr->RootNode;
    while (node != NULL && guard++ < 4096)
    {
        if (node->Opcode == 4 && node->Data != NULL)
        {
            struct ModelRoData_DisplayListRecord *dl = &node->Data->DisplayList;
            s32 nv;
            s32 mz = silDlMinZ(dl, &nv);

            if (nv >= 20 && mz > bestz)
            {
                bestz = mz;
                bestnv = nv;
                best = node;
            }
        }
        if (node->Child != NULL)
        {
            node = node->Child;
        }
        else
        {
            while (node != NULL && node->Next == NULL)
            {
                node = node->Parent;
            }
            if (node != NULL)
            {
                node = node->Next;
            }
        }
    }

    if (best == NULL || bestz < (fam == 1 ? 290 : 160) || hdr->numMatrices < 1 || hdr->numMatrices > 60)
    {
        if (silDbg())
        {
            fprintf(stderr, "ge: silencer: item %d: no silencer DL (best z %d)\n", item, bestz);
        }
        return;
    }

    {
        struct ModelRoData_DisplayListRecord *dl = &best->Data->DisplayList;
        Gfx *gp, *gs = dl->Secondary;

        if (dl->Primary == s_Hand[hand].wrap && s_Hand[hand].silorig != NULL)
        {   /* this node was patched by an earlier load and not reloaded */
            dl->Primary = s_Hand[hand].silorig;
        }
        s_Hand[hand].ok = 0;
        gp = dl->Primary;

        /* the DL must be this load's copy, inside the hand buffer or in the
         * converted-DL heap, never shared ROM data another model still draws:
         * patching is idempotent anyway (slot numMatrices is the same each load) */
        idx = hdr->numMatrices;
        if (!silRetargetDl(gp, idx, 1) || (gs != NULL && !silRetargetDl(gs, idx, 1) && silRetargetDl(gs, idx, 0) == 0))
        {
            if (silDbg())
            {
                fprintf(stderr, "ge: silencer: item %d: silencer DL has unexpected matrices, not patched\n", item);
            }
            return;
        }
        silRetargetDl(gp, idx, 0);
        if (gs != NULL)
        {
            silRetargetDl(gs, idx, 0);
        }
        hdr->numMatrices = idx + 1;
        if (portVideoSilencerHand() && silHandBuild(hand, item, hdr, best, idx + 1))
        {
            hdr->numMatrices = idx + 3;
        }
        s->silidx[hand] = idx;
        s->silfam[hand] = fam;
        if (silDbg())
        {
            fprintf(stderr, "ge: silencer: item %d hand %d: DL z>=%d (%d verts) -> matrix %d (buf %p+%u, dl %p)\n",
                    item, hand, bestz, bestnv, idx, (void *) buf, (unsigned) bufsz, (void *) gp);
        }
    }
}

/* load the right hand's model for item NOW (the vanilla path takes 2-3 ticks
 * with the gun hidden); the magazine and inventory are untouched */
static void silLoadModel(s32 item)
{
    g_CurrentPlayer->hands[GUNRIGHT].weaponnum = item;
    g_CurrentPlayer->field_2A44[GUNRIGHT] = item;
    g_CurrentPlayer->hand_invisible[GUNRIGHT] = -3;
    used_to_load_1st_person_model_on_demand(GUNRIGHT);
    bondinvDetermineEquippedItem();
}

/* ---- the move ------------------------------------------------------------ */

static void silSound(SilState *s, s32 bit, s16 id, f32 pitch)
{
    if (!(s->cues & bit))
    {
        s->cues |= bit;
        portSndPlaySfxPitched(g_musicSfxBufferPtr, id, pitch);
    }
}

static s32 silHasInv(s32 item)
{
    return bondinvGetInvItem(item) != NULL;
}

/* the inventory once a move is done: hold `to`, keep one gun per family */
static void silCommitInventory(SilState *s, s32 from, s32 to)
{
    if (g_CurrentPlayer->equipallguns)
    {
        return;
    }
    if (silIsSilenced(to))
    {   /* on: a pocketed silencer goes on the plain gun */
        if (!silHasInv(to))
        {
            if (silHasInv(from))
            {
                bondinvRemoveItemByID(from);
            }
            bondinvAddInvItem(to);
            if (s->pocket[s->family] > 0)
            {
                s->pocket[s->family]--;
            }
            else
            {
                s->trainused[s->family] = 1;   /* v4u: Train's pocket silencer */
            }
        }
    }
    else
    {   /* off: the silenced gun becomes the plain one, the silencer pocketed */
        if (!silHasInv(to))
        {
            if (silHasInv(from))
            {
                bondinvRemoveItemByID(from);
            }
            bondinvAddInvItem(to);
            s->pocket[s->family]++;
        }
    }
    bondinvDetermineEquippedItem();
}

static s32 silBlocked(void)
{
    struct hand *h = &g_CurrentPlayer->hands[GUNRIGHT];

    return g_CurrentPlayer->bonddead || g_CurrentPlayer->pausing_flag || g_CurrentPlayer->pause_state
        || h->weaponnum_watchmenu >= 0 || lvlGetControlsLockedFlag();
}

static void silFinish(SilState *s)
{
    if (silDbg())
    {
        fprintf(stderr, "ge: silencer: %s done, item %d mag %d\n", s->mode == SIL_ATTACH ? "attach" : "detach",
                g_CurrentPlayer->hands[GUNRIGHT].weaponnum, g_CurrentPlayer->hands[GUNRIGHT].weapon_ammo_in_magazine);
    }
    s->mode = SIL_IDLE;
    s->fade = 0.0f;
}

void gunSilencerCancel(void)
{
    SilState *s = silState();
    struct hand *h = &g_CurrentPlayer->hands[GUNRIGHT];
    s32 watch = h->weaponnum_watchmenu >= 0;

    if (s->mode == SIL_IDLE)
    {
        return;
    }
    if (silDbg())
    {
        fprintf(stderr, "ge: silencer: cancel at %.2f s (committed %d)\n", s->t, s->committed);
    }
    if (s->mode == SIL_ATTACH)
    {
        if (s->committed)
        {
            silCommitInventory(s, s->plain, s->sil);
        }
        else if (h->weaponnum == s->sil)
        {   /* not on yet: back to the plain gun */
            if (watch || g_CurrentPlayer->bonddead) { h->weaponnum = s->plain; }
            else { silLoadModel(s->plain); }
        }
    }
    else
    {
        if (s->committed)
        {
            if (h->weaponnum == s->sil)
            {
                if (watch || g_CurrentPlayer->bonddead) { h->weaponnum = s->plain; }
                else { silLoadModel(s->plain); }
            }
            silCommitInventory(s, s->sil, s->plain);
        }
        /* else: still on, nothing changed */
    }
    s->fadepose = s->pose;
    s->hfade = s->pose.hvis ? s->pose.happr : 1.0f;
    s->fadepose.spin = 0.0f;
    s->fadepose.dz = 0.0f;
    s->fadepose.appr = 0.0f;
    s->fadepose.wob = 0.0f;
    s->fade = SIL_FADE_LEN;
    s->mode = SIL_IDLE;
}

void gunSilencerLevelReset(void)
{
    s32 i;

    for (i = 0; i < 4; i++)
    {
        s_Sil[i].mode = SIL_IDLE;
        s_Sil[i].fade = 0.0f;
        s_Sil[i].pocket[0] = s_Sil[i].pocket[1] = 0;
        s_Sil[i].trainused[0] = s_Sil[i].trainused[1] = 0;
        s_Sil[i].request = 0;
        /* silidx is set again by the level's first model load */
    }
}

void gunSilencerRequest(void)
{
    silState()->request = 1;
}

/* may a new move start now, and which */
static void silTryStart(SilState *s)
{
    struct hand *h = &g_CurrentPlayer->hands[GUNRIGHT];
    s32 item = h->weaponnum;
    s32 fam = silFamily(item);

    if (!portVideoSilencerRemovable() || getPlayerCount() != 1 || fam < 0 || silBlocked()
        || g_CurrentPlayer->hands[GUNLEFT].weaponnum != ITEM_UNARMED
        || h->weapon_current_animation != 0 || h->weapon_action_state != GUN_ANIM_STATE_IDLE
        || g_CurrentPlayer->hand_invisible[GUNRIGHT] != 1 || g_CurrentPlayer->hand_item[GUNRIGHT] != item)
    {
        if (silDbg())
        {
            fprintf(stderr, "ge: silencer: request ignored (item %d anim %d state %d vis %d trig %d handitem %d blocked %d [dead %d pause %d/%d watch %d lock %d] players %d opt %d)\n",
                    item, h->weapon_current_animation, h->weapon_action_state, g_CurrentPlayer->hand_invisible[GUNRIGHT],
                    h->weapon_animation_trigger, g_CurrentPlayer->hand_item[GUNRIGHT], silBlocked(),
                    g_CurrentPlayer->bonddead, g_CurrentPlayer->pausing_flag, g_CurrentPlayer->pause_state,
                    h->weaponnum_watchmenu, lvlGetControlsLockedFlag(), getPlayerCount(), portVideoSilencerRemovable());
        }
        return;
    }

    s->family = fam;
    s->plain = silPlainOf(fam);
    s->sil = silSilOf(fam);
    s->t = 0.0f;
    s->cues = 0;
    s->committed = 0;
    s->swapped = 0;
    s->fade = 0.0f;

    if (silIsSilenced(item))
    {
        if (s->silidx[GUNRIGHT] < 0)
        {
            return;     /* the model could not be patched: no animation */
        }
        s->mode = SIL_DETACH;
    }
    else
    {
        /* v4u (Rudi: "Schalldaempfer wieder einbauen zum hochschrauben"): on Train
         * Bond carries the PP7 / D5K silencer in his pocket from the start */
        extern s32 portTrainActive(void);
        if (!(portVideoSilencerAny() || g_CurrentPlayer->equipallguns || silHasInv(s->sil) || s->pocket[fam] > 0
              || (portTrainActive() && s->pocket[fam] == 0 && !s->trainused[fam])))
        {   /* no silencer to put on: a dry click */
            portSndPlaySfxPitched(g_musicSfxBufferPtr, EMPTY_GUN_FIRE_SFX, 0.8f);
            if (silDbg())
            {
                fprintf(stderr, "ge: silencer: no silencer for item %d\n", item);
            }
            return;
        }
        silLoadModel(s->sil);
        if (s->silidx[GUNRIGHT] < 0)
        {   /* patch refused: put the plain gun back, nothing happened */
            silLoadModel(s->plain);
            return;
        }
        s->mode = SIL_ATTACH;
    }
    silPoseAt(s, 0.0f, &s->pose);
    if (silDbg())
    {
        fprintf(stderr, "ge: silencer: %s start, item %d mag %d\n", s->mode == SIL_ATTACH ? "attach" : "detach",
                item, h->weapon_ammo_in_magazine);
    }
}

/* once per tick from gunUpdateAndFire(GUNRIGHT), before the matrices */
void gunSilencerTick(void)
{
    SilState *s = silState();
    struct hand *h = &g_CurrentPlayer->hands[GUNRIGHT];
    f32 dt = g_GlobalTimerDelta / 60.0f;
    f32 len;

    {   /* dev harness: scripted presses */
        static const char *at = NULL;
        static s32 init = 0;
        static s32 ticks = 0;

        if (!init)
        {
            init = 1;
            at = PORT_DEV_ENV("GE_SILENCER_TOGGLE_AT");
        }
        if (at != NULL && g_ClockTimer != 0)
        {
            const char *c = at;

            ticks++;
            if (silDbg() && (ticks % 20) == 0)
            {
                fprintf(stderr, "ge: silencer: tick %d item %d state %d anim %d vis %d left %d watch %d\n", ticks,
                        h->weaponnum, h->weapon_action_state, h->weapon_current_animation,
                        g_CurrentPlayer->hand_invisible[GUNRIGHT], g_CurrentPlayer->hands[GUNLEFT].weaponnum,
                        h->weaponnum_watchmenu);
            }
            while (*c)
            {
                if (atoi(c) == ticks)
                {
                    s->request = 1;
                }
                while (*c && *c != ',') c++;
                if (*c == ',') c++;
            }
        }
        if (g_ClockTimer != 0)
        {   /* GE_SIL_GIVE=item,tick: hand that gun over at that tick;
             * GE_SIL_SWITCH_AT=tick: a real weapon switch (the cancel test) */
            static s32 gticks = 0;
            static const char *give = NULL, *sw = NULL;
            static s32 ginit = 0;

            if (!ginit)
            {
                ginit = 1;
                give = PORT_DEV_ENV("GE_SIL_GIVE");
                sw = PORT_DEV_ENV("GE_SIL_SWITCH_AT");
            }
            gticks++;
            if (give != NULL)
            {
                s32 gi = 0, gt = 0;

                if (sscanf(give, "%d,%d", &gi, &gt) == 2 && gt == gticks && gi > 0)
                {
                    if (!silHasInv(gi))
                    {
                        bondinvAddInvItem(gi);
                    }
                    silLoadModel(gi);
                    if (silDbg())
                    {
                        fprintf(stderr, "ge: silencer: dev: gave item %d at tick %d\n", gi, gticks);
                    }
                }
            }
            if (sw != NULL && atoi(sw) == gticks)
            {
                extern void advance_through_inventory(void);

                advance_through_inventory();
                if (silDbg())
                {
                    fprintf(stderr, "ge: silencer: dev: weapon switch at tick %d (mode %d t %.2f)\n", gticks, s->mode, s->t);
                }
            }
        }
    }
    {
        static f32 scale = -1.0f;

        if (scale < 0.0f)
        {
            const char *e = PORT_DEV_ENV("GE_SIL_TIMESCALE");
            scale = (e != NULL) ? (f32) atof(e) : 1.0f;
            if (!(scale > 0.01f && scale <= 4.0f))
            {
                scale = 1.0f;
            }
        }
        dt *= scale;
    }

    if (s->fade > 0.0f)
    {
        s->fade -= dt;
        if (s->fade < 0.0f)
        {
            s->fade = 0.0f;
        }
    }

    if (s->mode == SIL_IDLE)
    {
        if (s->request)
        {
            s->request = 0;
            if (s->fade <= 0.0f)
            {
                silTryStart(s);
            }
        }
        return;
    }
    s->request = 0;

    /* a switch, the watch, a pause or death: stop */
    if (silBlocked() || h->weapon_current_animation != 0
        || (h->weaponnum != s->sil && h->weaponnum != s->plain)
        || g_CurrentPlayer->hands[GUNLEFT].weaponnum != ITEM_UNARMED)
    {
        gunSilencerCancel();
        return;
    }

    len = (f32) portVideoSilencerAnimMs() / 1000.0f;
    s->t += dt * (SIL_BASE_LEN / len);
    if (s->t > SIL_BASE_LEN)
    {
        s->t = SIL_BASE_LEN;
    }
    {   /* GE_SIL_FREEZE=t: hold the move at t seconds (stills on the box) */
        static f32 fz = -2.0f;

        if (fz < -1.0f)
        {
            const char *e = PORT_DEV_ENV("GE_SIL_FREEZE");
            fz = (e != NULL) ? (f32) atof(e) : -1.0f;
        }
        if (fz >= 0.0f && s->t > fz)
        {
            s->t = fz;
        }
    }

    if (s->mode == SIL_ATTACH)
    {
        if (s->t >= 0.62f) { silSound(s, 1, ATTACH_MINE_SFX, 1.35f); }   /* contact */
        if (s->t >= 2.03f)
        {
            silSound(s, 2, EMPTY_GUN_FIRE_SFX, 1.15f);                    /* snug */
            if (!s->committed)
            {
                s->committed = 1;
                silCommitInventory(s, s->plain, s->sil);
            }
        }
    }
    else
    {
        if (s->t >= 0.63f) { silSound(s, 1, EMPTY_GUN_FIRE_SFX, 0.95f); } /* breaks loose */
        if (s->t >= 1.93f) { silSound(s, 2, ATTACH_MINE_SFX, 1.6f); }     /* off the thread */
        if (s->t >= 2.42f && !s->swapped)
        {   /* out of the frame: now it is the plain gun */
            s->swapped = 1;
            s->committed = 1;
            silLoadModel(s->plain);
            silCommitInventory(s, s->sil, s->plain);
        }
    }

    silPoseAt(s, s->t, &s->pose);

    if (s->t >= SIL_BASE_LEN)
    {
        silFinish(s);
    }
}

s32 gunSilencerBusy(GUNHAND hand)
{
    return hand == GUNRIGHT && silState()->mode != SIL_IDLE;
}

/* gunfire.c, right after gunmtx's 0.1 scale: gunmtx = gunmtx * L */
void gunSilencerApplyGun(GUNHAND hand, Mtxf *gunmtx)
{
    SilState *s = silState();
    SilPose p;
    Mtxf l, o;

    if (hand != GUNRIGHT)
    {
        return;
    }
    if (s->mode != SIL_IDLE)
    {
        p = s->pose;
    }
    else if (s->fade > 0.0f)
    {
        silPoseLerp(&s->fadepose, silEase(s->fade / SIL_FADE_LEN), &p);
    }
    else
    {
        return;
    }
    silGunMtx(s->family, &p, &l);
    matrix_4x4_multiply(gunmtx, &l, &o);
    *gunmtx = o;
}

/* every user of the hand model's matrices, after slot 0 is final:
 * slot silidx = slot 0 * S (S = identity at rest) */
void gunSilencerWriteMatrix(GUNHAND hand, Mtxf *mtxs)
{
    SilState *s = silState();
    s32 idx;

    if ((u32) hand > 1 || mtxs == NULL)
    {
        return;
    }
    idx = s->silidx[hand];
    if (idx < 0 || idx != g_CurrentPlayer->copy_of_body_obj_header[hand].numMatrices - 1 - (s_Hand[hand].ok ? 2 : 0))
    {
        return;
    }
    if (s_Hand[hand].ok)
    {
        SilPose hp;
        const SilPose *pp = NULL;

        if (hand == GUNRIGHT && s->mode != SIL_IDLE && !(s->mode == SIL_DETACH && s->swapped))
        {
            pp = &s->pose;
        }
        else if (hand == GUNRIGHT && s->fade > 0.0f && s->hfade < 1.0f)
        {   /* cancelled: the hand drops away out of the frame */
            hp = s->fadepose;
            hp.happr = s->hfade + (1.0f - s->hfade) * silEaseIn3(1.0f - s->fade / SIL_FADE_LEN);
            hp.hopen = 1.0f;
            hp.hvis = 1;
            pp = &hp;
        }
        silHandWrite(hand, s->silfam[hand], pp, mtxs);
    }
    if (hand == GUNRIGHT && s->mode != SIL_IDLE && !(s->mode == SIL_DETACH && s->swapped))
    {
        Mtxf sm;

        silSilMtx(s->silfam[hand], &s->pose, &sm);
        matrix_4x4_multiply(&mtxs[0], &sm, &mtxs[idx]);
    }
    else
    {
        mtxs[idx] = mtxs[0];
    }
}
#endif
