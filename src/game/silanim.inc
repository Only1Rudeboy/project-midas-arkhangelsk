/* silanim.inc - v17: the silencer move's timeline and matrices, free of game
 * state: included by gunsilencer.c and by tools/silcheck (the offline
 * intersection check), so both run the very same math.  Needs Mtxf, f32/s32,
 * matrix_4x4_set_identity/multiply, sinf/cosf/expf, M_TAU_F, PORT_DEV_ENV,
 * sscanf. */
enum { SIL_IDLE = 0, SIL_ATTACH, SIL_DETACH };

/* the base timeline, in seconds at the nominal 1.5 s length */
#define SIL_HAND_OPEN  0.50f    /* how far a regrip opens the fingers */
#define SIL_BASE_LEN   2.6f
#define SIL_STROKES    7          /* grip-twist-regrip cycles of the left hand */
#define SIL_STROKE_DEG 95.0f      /* one twist of the wrist */
#define SIL_TIGHT_DEG  14.0f
static f32 s_FamTune[5];
static f32 s_CarryTune[2];
static void silHandTune(void);
static f32 s_HandTune3[7];
static f32 s_HandAppr(s32 family);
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
    f32 happr;              /* v17: the hand on its own way in/out, 0 = at the grip, 1 = out of the frame */
    f32 hdz;                /* the hand along the axis */
    f32 hopen;              /* v17: how open the fingers are, 0 = gripping, 0.5 = regrip, 1 = wide open */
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
    s32 silidx[2];    /* per hand: the silencer's matrix slot, -1 none */
    s32 silfam[2];
    s32 request;
    f32 hfade;        /* the hand's appr when a move was cancelled */
} SilState;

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
    silHandTune();
    p->roll = v[2] + (family == 1 ? s_FamTune[2] : 0.0f);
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
    silHandTune();
    stroke = s_HandTune3[0] * (M_TAU_F / 360.0f);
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
        out->hroll = hr * stroke + s_HandTune3[1] * tight * g;
        out->hdz = out->dz;
        /* v17: the hand carries it in closed (it rides the silencer's own
         * path), lets go wide open, backs off straight out from the palm
         * side and only relaxes once clear */
        out->hopen = SIL_HAND_OPEN * op + silEase(silSpan(t, 2.08f, 2.20f)) - 0.65f * silEase(silSpan(t, 2.40f, 2.52f));
        out->happr = silEaseIn3(silSpan(t, 2.18f, 2.52f));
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
        out->hroll = 0.5f * stroke - s_HandTune3[1] * tight * brk - (hr + 0.5f) * stroke;
        out->hdz = out->dz;
        /* v17: relaxed on the way up, opens wide once clear of the gun,
         * comes in straight from the palm side, closes round the silencer */
        out->hopen = (0.35f + 0.65f * silEase(silSpan(t, 0.10f, 0.26f))) * (1.0f - silEase(silSpan(t, 0.47f, 0.58f)))
                   + SIL_HAND_OPEN * op;
        out->happr = 1.0f - silEaseOut3(silSpan(t, 0.05f, 0.47f));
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
    /* v18: how wide the D5K hand opens (its open fingers rose through the
     * front-sight ring on screen) */
    /* v18: carried off the gun the view of the silencer swings; the hand
     * turns it a little so the finger tips stay on its face */
    {
        f32 cr = s_HandAppr(s->family) * (M_TAU_F / 360.0f) * out->appr;

        out->hroll += cr;
        out->spin += cr;    /* the silencer turns in the hand, nothing slides */
    }
    if (s->family == 1 && out->hopen > s_HandTune3[5])
    {
        out->hopen = s_HandTune3[5];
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
    silHandTune();
    silRot(&r, s_CarryTune[0] * a, 1.0f, 0.0f, 0.0f); silMul(out, &r);
    silRot(&r, s_CarryTune[1] * a, 0.0f, 1.0f, 0.0f); silMul(out, &r);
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

#define SIL_HAND_POSES 9        /* v17: gripped .. regrip (0.5) .. wide open (1), see s_HandOpen */
#define SIL_HAND_GFX   420
#define SIL_HAND_ARMGFX 64
#define SIL_HAND_VSC   4.0f     /* vertex units per model unit */

static const f32 s_HandOpen[SIL_HAND_POSES] = { 0.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.65f, 0.8f, 1.0f };

/* the built pose nearest an open amount */
static s32 silHandPoseOf(f32 open)
{
    s32 k, best = 0;
    f32 bd = 9.0f;

    for (k = 0; k < SIL_HAND_POSES; k++)
    {
        f32 d = open - s_HandOpen[k];

        d = d < 0.0f ? -d : d;
        if (d < bd)
        {
            bd = d;
            best = k;
        }
    }
    return best;
}
#define SIL_HAND_ARMTW 0.25f    /* share of a twist the forearm follows */

/* roll (deg), grip (fraction along the silencer), scale, finger curl (deg), sleeve length */
/* v16: held nearer the gun (0.30, was 0.5) and a little smaller (0.9, was 1),
 * so the silencer sticks out of the fist towards the muzzle instead of
 * disappearing behind the back of the hand */
/* v18: rolled 77 -> 59 deg about the silencer: seen from the camera the
 * finger tips and the thumb tip now sit on the face turned towards it all
 * through a twist (v17 had them on the outline at one end of each stroke,
 * where they read as sunk into the silencer) */
/* (59 = tuned on the box with tools/contactcheck.py) */
static f32 s_HandTune[5] = { 59.0f, 0.30f, 0.90f, 0.0f, 900.0f };
/* v18: where the hand holds it, per family (fraction from the rear): further
 * forward than v16/v17's 0.30, so carried off the gun the silencer's rear end
 * comes out of the fist past the little finger, and on the D5K the hand
 * stays clear of the front-sight ring */
static f32 s_HandAlong[2] = { 0.52f, 0.56f };
/* v18: the thumb: wrapped up to this angle (grip frame, deg), then laid
 * along the silencer, this far off its surface (grip units) */
static f32 s_ThumbTune[2] = { -16.25f, 1.5f };
/* v18: stroke (deg), share of the tightening jerk the hand follows,
 * thumb lay factor, thumb z shift (grip units), little finger length scale,
 * D5K max finger opening, carry roll (deg at appr 1, PP7) */
static f32 s_HandTune3[7] = { 14.0f, 0.0f, 0.3f, -18.0f, 1.2f, 0.6f, 60.0f };
/* v18: D5K roll offset against the PP7's (deg), its own thumb stop, extra
 * gun cant in the tilt pose (deg, keeps the hand off the sight ring on
 * screen), hand compensation for that cant, carry roll (deg at appr 1) */
static f32 s_FamTune[5] = { -18.0f, -8.0f, 16.0f, 0.0f, 60.0f };
/* the carried silencer's tilt in the hand, rad at appr 1: nose up, turned out */
static f32 s_CarryTune[2] = { -1.3f, 0.6f };
static f32 s_HandAppr(s32 family) { return (family == 1) ? s_FamTune[4] : s_HandTune3[6]; }

static f32 silHandRoll(s32 family)
{
    return s_HandTune[0] + (family == 1 ? s_FamTune[0] + s_FamTune[3] * s_FamTune[2] : 0.0f);
}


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
            /* the v17 form: one grip fraction for both families */
            s_HandAlong[0] = s_HandAlong[1] = s_HandTune[1];
        }
        e = PORT_DEV_ENV("GE_SIL_HAND2");
        if (e != NULL)
        {   /* v18: pp7 along, d5k along, thumb stop, thumb lift */
            sscanf(e, "%f,%f,%f,%f", &s_HandAlong[0], &s_HandAlong[1], &s_ThumbTune[0], &s_ThumbTune[1]);
        }
        e = PORT_DEV_ENV("GE_SIL_HAND3");
        if (e != NULL)
        {
            sscanf(e, "%f,%f,%f,%f,%f,%f,%f", &s_HandTune3[0], &s_HandTune3[1], &s_HandTune3[2], &s_HandTune3[3], &s_HandTune3[4], &s_HandTune3[5], &s_HandTune3[6]);
        }
        e = PORT_DEV_ENV("GE_SIL_HAND4");
        if (e != NULL)
        {
            sscanf(e, "%f,%f,%f,%f,%f", &s_FamTune[0], &s_FamTune[1], &s_FamTune[2], &s_FamTune[3], &s_FamTune[4]);
        }
        e = PORT_DEV_ENV("GE_SIL_HAND5");
        if (e != NULL)
        {
            sscanf(e, "%f,%f", &s_CarryTune[0], &s_CarryTune[1]);
        }
    }
}

/* v16: the fingers and palm sit SIL_HAND_GAP outside the silencer's surface:
 * built tangent to it they shared its depth, and its faces flickered through
 * the fingers (z-fighting) */
#define SIL_HAND_GAP 1.2f

/* the cylinder the hand is built round, in grip-frame units (before the scale) */
/* v17: the silencer's real radius, measured from its display list's
 * vertices at load (gunsilencer.c); these are the measured stock values */
static f32 s_SilRadius[2] = { 16.62f, 20.0f };

static void silSetRadius(s32 family, f32 r)
{
    if (family >= 0 && family <= 1 && r > 4.0f && r < 60.0f)
    {
        s_SilRadius[family] = r;
    }
}

static f32 silHandRadius(s32 family)
{
    const f32 r = s_SilRadius[family == 1 ? 1 : 0] + SIL_HAND_GAP;
    const f32 sc = s_HandTune[2];

    return (sc > 0.2f) ? r / sc : r;
}

/* the hand's grip: grip frame -> silencer model space
 *   G = T(axis + grip) Rz(roll) T(let go) S(scale / VSC) */
static void silHandGrip(s32 family, f32 open, Mtxf *out)
{
    const f32 d = M_TAU_F / 360.0f;
    f32 ax, ay, az, len, sc;
    Mtxf r;

    silHandTune();
    silSeat(family, &ax, &ay, &az, &len);
    sc = s_HandTune[2] / SIL_HAND_VSC;
    silTrans(out, ax, ay, az + len * s_HandAlong[family == 1 ? 1 : 0]);
    silRot(&r, silHandRoll(family) * d, 0.0f, 0.0f, 1.0f); silMul(out, &r);
    silTrans(&r, -14.0f * open, -6.0f * open, 0.0f); silMul(out, &r);   /* off the cylinder, palm side */
    silIdent(&r);
    r.m[0][0] = r.m[1][1] = r.m[2][2] = sc;
    silMul(out, &r);
}

/* v17: the hand's way in and out, model units relative to its grip: straight
 * out from the palm side first (the open fingers clear the silencer, nothing
 * slides along it), then down and out of the frame */
static void silHandPath(s32 family, f32 a, f32 hroll, f32 *o)
{
    const f32 d2r = M_TAU_F / 360.0f;
    f32 ax, ay, az, len, k, u = 1.0f - a, dx, dy, c;
    f32 p1[3], p2[3], p3[3];
    s32 i;

    silSeat(family, &ax, &ay, &az, &len);
    k = len / 149.0f;
    c = silHandRoll(family) * d2r + hroll;
    dx = -cosf(c);              /* the grip frame's -x (the palm) in model space */
    dy = -sinf(c);
    p1[0] = dx * 60.0f; p1[1] = dy * 60.0f; p1[2] = 0.0f;
    p2[0] = dx * 150.0f; p2[1] = dy * 150.0f - 120.0f * k; p2[2] = -10.0f * k;
    p3[0] = -140.0f * k; p3[1] = -1500.0f * k; p3[2] = -60.0f * k;
    for (i = 0; i < 3; i++)
    {
        o[i] = 3.0f * u * u * a * p1[i] + 3.0f * u * a * a * p2[i] + a * a * a * p3[i];
    }
}

/* the hand's matrices relative to slot 0: f = the hand, fa = the forearm
 * (it pivots at `wrist`, vertex units, and takes only part of each twist) */
static void silHandMtx(s32 family, const SilPose *p, const f32 *wrist, Mtxf *f, Mtxf *fa)
{
    Mtxf g, a, r, t;
    f32 o[3];

    /* gripping it rides the silencer's frame, its own way in and out on top */
    silFrameMtx(family, p->appr, p->hdz, p->wob, p->wobphase, p->hroll, &t);
    silHandPath(family, p->happr, p->hroll, o);
    silTrans(f, o[0], o[1], o[2]);
    silMul(f, &t);
    silHandGrip(family, p->hopen, &g);
    silMul(f, &g);
    silTrans(&a, wrist[0], wrist[1], wrist[2]);
    silRot(&r, -(1.0f - SIL_HAND_ARMTW) * p->hroll, 0.0f, 0.0f, 1.0f); silMul(&a, &r);
    silTrans(&r, -wrist[0], -wrist[1], -wrist[2]);                    silMul(&a, &r);
    *fa = *f;
    silMul(fa, &a);
}
