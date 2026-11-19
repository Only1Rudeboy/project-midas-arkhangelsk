/* Golden Gun headshot stage 3: real gib meshes with gravity / bounce,
 * a generated blood texture on the stump cut / spurts / floor pool
 * (permanent, oldest recycled at the cap), and a light gravity swing
 * on the hanging shreds. Port-side only. Stock arrays and the ROM are
 * not touched.
 *
 * v25: everything sits on the real floor. Before, the "floor" was
 * chr->prop->pos.y (floor + pelvis height): the pool, a 150-unit quad drawn
 * from both sides at hip height, read as a huge stretched red polygon
 * shooting through the room, and gibs landed on that invisible plane and
 * slid through walls. Now: floor = chr->ground / the stan tile under the
 * point; the pool waits (hidden) while the death plays and follows the
 * neck, then grows (ease-out, fade-in) to a small soft disc; gibs walk the
 * stan tiles (wall bounce, steps, ledges) and settle; the FX set their own
 * render state. */
#include "port_animext.h"
#include "port_anim_golden_stump_data.h"
#include "port_anim_golden_s3_data.h"

#include <ultra64.h>
#include <PR/gbi.h>

#include <bondconstants.h>
#include "game/dyn.h"
#include "game/matrixmath.h"
#include "game/stan.h"
#include <math.h>

extern Mtxf *camGetWorldToScreenMtxf(void);
extern Mtxf *modelFindNodeMtx(struct Model *model, struct ModelNode *node, s32 arg2);
#define GOLDEN_GIB_MAX      24
#define GOLDEN_POOL_MAX     8
#define GOLDEN_GRAVITY      1.35f
#define GOLDEN_RESTITUTION  0.38f
#define GOLDEN_FRICTION     0.55f
#define GOLDEN_SETTLE_VY    1.8f
#define GOLDEN_POOL_GROW    150     /* ticks from first drop to full size */
#define GOLDEN_POOL_R0      4.0f
#define GOLDEN_POOL_R1      44.0f   /* was 150: about 0.45 m under the head */
#define GOLDEN_POOL_ALPHA   190
#define GOLDEN_POOL_FADEIN  24
#define GOLDEN_POOL_WAIT    240     /* longest wait for the death to end */
#define GOLDEN_POOL_LIFT    1.0f    /* above the floor (z-fight) */
#define GOLDEN_POOL_SEG     12      /* rim vertices of the soft disc */
#define GOLDEN_GIB_SEG      6.0f    /* longest stan walk per sub-step */
#define GOLDEN_GIB_STEP_UP  18.0f   /* higher floor = a wall for a gib */
#define GOLDEN_WALL_BOUNCE  0.35f

struct GoldenGib {
    ChrRecord *chr;
    s32 alive;
    s32 type;
    f32 x, y, z;
    f32 vx, vy, vz;
    f32 rx, ry, rz;
    f32 wrx, wry, wrz;
    f32 floor_y;
    s32 age;
    s32 life;
    s32 settled;
    u8  alpha;
    StandTile *tile;   /* v25: stan tile under the gib (NULL = free flight) */
    s32 walls;         /* v25: wall bounces (test accessor) */
};

struct GoldenPool {
    ChrRecord *chr;
    s32 alive;
    f32 x, z;
    f32 floor_y;
    s32 age;
    s32 grow;          /* v25: ticks since the pool started to spread */
    s32 waiting;       /* v25: hidden while its chr is still dying */
};

static struct GoldenGib s_gibs[GOLDEN_GIB_MAX];
static struct GoldenPool s_pools[GOLDEN_POOL_MAX];
static s32 s_fx_tick_at = -1;
/* Per-draw copies so vertex colours can change without writing templates. */
static Vtx s_gib_draw[GOLDEN_GIB_MAX][12];
static Vtx s_pool_vtx[GOLDEN_POOL_MAX][GOLDEN_POOL_SEG + 1];

void portAnimGoldenS3BurstAt(ChrRecord *chr, f32 x, f32 y, f32 z, f32 floor_y, s32 heavy);

/* Private LCG, not the game RNG. Seeded once; bursts stay deterministic
 * for a given run without consuming randomGetNext(). */
static u32 s_gib_rng = 0xA3C59AC5u;

static f32 frand(void)
{
    s_gib_rng = s_gib_rng * 1664525u + 1013904223u;
    return (f32)(s_gib_rng >> 16) * (1.0f / 65535.0f);
}

static f32 frands(void)
{
    return frand() * 2.0f - 1.0f;
}

void portAnimGoldenS3Reset(void)
{
    s32 i;
    for (i = 0; i < GOLDEN_GIB_MAX; i++)
        s_gibs[i].alive = 0;
    for (i = 0; i < GOLDEN_POOL_MAX; i++)
        s_pools[i].alive = 0;
    s_fx_tick_at = -1;
}

s32 portAnimGoldenS3GibCount(void)
{
    s32 i, n = 0;
    for (i = 0; i < GOLDEN_GIB_MAX; i++) {
        if (s_gibs[i].alive)
            n++;
    }
    return n;
}

s32 portAnimGoldenS3GibState(s32 i, f32 *y, s32 *settled, s32 *alpha)
{
    if (i < 0 || i >= GOLDEN_GIB_MAX || !s_gibs[i].alive)
        return 0;
    if (y)
        *y = s_gibs[i].y;
    if (settled)
        *settled = s_gibs[i].settled;
    if (alpha)
        *alpha = (s32)s_gibs[i].alpha;
    return 1;
}

static s32 gib_alloc(void)
{
    s32 i, oldest, old_age;
    for (i = 0; i < GOLDEN_GIB_MAX; i++) {
        if (!s_gibs[i].alive)
            return i;
    }
    oldest = 0;
    old_age = s_gibs[0].age;
    for (i = 1; i < GOLDEN_GIB_MAX; i++) {
        if (s_gibs[i].age > old_age) {
            old_age = s_gibs[i].age;
            oldest = i;
        }
    }
    return oldest;
}

/* Floor height of the stan tile under (x, z), walked from the chr's own
 * tile. Returns 0 when there is no stan / the point is not reachable. */
static s32 stan_floor_at(ChrRecord *chr, f32 x, f32 z, StandTile **tile, f32 *floor_y)
{
    StandTile *t;

    if (chr == NULL || chr->prop == NULL || chr->prop->stan == NULL)
        return 0;
    t = chr->prop->stan;
    if (!walkTilesBetweenPoints_NoCallback(&t, chr->prop->pos.x, chr->prop->pos.z, x, z) || t == NULL)
        return 0;
    *tile = t;
    *floor_y = stanGetPositionYValue(t, x, z);
    return 1;
}

static void gib_spawn_one(ChrRecord *chr, f32 x, f32 y, f32 z, f32 floor_y,
                          s32 type, f32 speed)
{
    struct GoldenGib *g;
    s32 i;
    StandTile *tile = NULL;
    f32 fy = floor_y;

    i = gib_alloc();
    g = &s_gibs[i];
    g->chr = chr;
    g->alive = 1;
    g->type = type;
    if (g->type < 0)
        g->type = 0;
    if (g->type >= PORT_GOLDEN_GIB_TYPE_COUNT)
        g->type = PORT_GOLDEN_GIB_TYPE_COUNT - 1;
    /* v25: start on a reachable tile; behind a wall -> the chr's own spot */
    if (!stan_floor_at(chr, x, z, &tile, &fy)) {
        if (chr != NULL && chr->prop != NULL && chr->prop->stan != NULL) {
            x = chr->prop->pos.x;
            z = chr->prop->pos.z;
            tile = chr->prop->stan;
            fy = floor_y;
        }
    }
    if (y < fy)
        y = fy;
    g->tile = tile;
    g->walls = 0;
    g->x = x;
    g->y = y;
    g->z = z;
    g->vx = frands() * speed;
    g->vy = (0.35f + frand() * 0.85f) * speed;
    g->vz = frands() * speed;
    g->rx = frands() * 3.0f;
    g->ry = frands() * 3.0f;
    g->rz = frands() * 3.0f;
    g->wrx = frands() * 0.18f;
    g->wry = frands() * 0.22f;
    g->wrz = frands() * 0.18f;
    g->floor_y = fy;
    g->age = 0;
    g->settled = 0;
    g->alpha = 255;
}

static void pool_spawn(ChrRecord *chr, f32 x, f32 z, f32 floor_y)
{
    s32 i, slot, oldest, old_age;
    slot = -1;
    for (i = 0; i < GOLDEN_POOL_MAX; i++) {
        if (s_pools[i].alive && s_pools[i].chr == chr) {
            slot = i;
            break;
        }
        if (slot < 0 && !s_pools[i].alive)
            slot = i;
    }
    if (slot < 0) {
        oldest = 0;
        old_age = s_pools[0].age;
        for (i = 1; i < GOLDEN_POOL_MAX; i++) {
            if (s_pools[i].age > old_age) {
                old_age = s_pools[i].age;
                oldest = i;
            }
        }
        slot = oldest;
    }
    if (!(s_pools[slot].alive && s_pools[slot].chr == chr)) {
        s_pools[slot].age = 0;
        s_pools[slot].grow = 0;
    }
    s_pools[slot].waiting = (chr != NULL);
    s_pools[slot].chr = chr;
    s_pools[slot].alive = 1;
    s_pools[slot].x = x;
    s_pools[slot].z = z;
    s_pools[slot].floor_y = floor_y;
}

void portAnimGoldenS3SpawnAt(f32 x, f32 y, f32 z, f32 floor_y, s32 heavy)
{
    portAnimGoldenS3BurstAt(NULL, x, y, z, floor_y, heavy);
}

void portAnimGoldenS3BurstAt(ChrRecord *chr, f32 x, f32 y, f32 z, f32 floor_y, s32 heavy)
{
    s32 n, i, type;
    f32 speed;

    portAnimGoldenBloodEnsure();
    portAnimGoldenGibEnsure();
    if (heavy) {
        n = 10;
        speed = 18.0f;
        pool_spawn(chr, x, z, floor_y);
    } else {
        n = 3;
        speed = 9.0f;
    }
    for (i = 0; i < n; i++) {
        if (heavy) {
            /* Mix of skull fragments and flesh lumps; drops only as leftovers. */
            type = (i < 3) ? (i & 1) : ((i < 8) ? 2 : 3);
            gib_spawn_one(chr, x + frands() * 8.0f, y + frand() * 10.0f,
                          z + frands() * 8.0f, floor_y, type, speed);
        } else {
            type = 3;
            gib_spawn_one(chr, x + frands() * 4.0f, y + frand() * 6.0f,
                          z + frands() * 4.0f, floor_y, type, speed);
        }
    }
}

/* v25: the real floor. prop->pos.y is floor + pelvis height (model.c
 * sub_GAME_7F06D490: pos.y = anim root Y + ground). chr->ground is the stan
 * floor under the chr. Without a stan: half the body height below the prop. */
static f32 golden_floor_y(ChrRecord *chr)
{
    if (chr == NULL || chr->prop == NULL)
        return 0.0f;
    if (chr->prop->stan != NULL)
        return chr->ground;
    return chr->prop->pos.y - 0.5f * (chr->chrheight > 0.0f ? chr->chrheight : 160.0f);
}

void portAnimGoldenS3Burst(ChrRecord *chr, s32 heavy)
{
    coord3d pos;

    if (chr == NULL)
        return;
    /* Head switch matrix, else the neck joint (bodies without a head switch,
     * e.g. Natalya), else prop + 0.84 height (port_animext.c). */
    portAnimGoldenNeckPos(chr, &pos);
    portAnimGoldenS3BurstAt(chr, pos.x, pos.y, pos.z, golden_floor_y(chr), heavy);
}

/* v25: horizontal move along the stan. A blocked walk or a floor more than
 * a step higher is a wall (bounce back, damped); a lower floor makes the
 * gib fall again (ledge). Long moves walk in sub-steps. */
static void gib_move_xz(struct GoldenGib *g)
{
    f32 dist = sqrtf(g->vx * g->vx + g->vz * g->vz);
    s32 n = (s32)(dist / GOLDEN_GIB_SEG) + 1, k;
    f32 sx, sz;

    if (n > 8)
        n = 8;
    sx = g->vx / (f32)n;
    sz = g->vz / (f32)n;
    for (k = 0; k < n; k++) {
        f32 nx = g->x + sx, nz = g->z + sz;
        StandTile *t = g->tile;
        f32 fy;
        if (t == NULL) {
            g->x = nx;
            g->z = nz;
            continue;
        }
        if (walkTilesBetweenPoints_NoCallback(&t, g->x, g->z, nx, nz) && t != NULL
            && (fy = stanGetPositionYValue(t, nx, nz)) <= g->y + GOLDEN_GIB_STEP_UP) {
            g->x = nx;
            g->z = nz;
            g->tile = t;
            if (fy < g->floor_y - 0.5f && g->settled)
                g->settled = 0;     /* over a ledge: fall */
            g->floor_y = fy;
            if (g->y < fy)
                g->y = fy;
        } else {
            g->vx = -g->vx * GOLDEN_WALL_BOUNCE;
            g->vz = -g->vz * GOLDEN_WALL_BOUNCE;
            g->walls++;
            break;
        }
    }
}

static void tick_one_gib(struct GoldenGib *g)
{
    f32 rest;

    if (!g->alive)
        return;
    g->age++;
    g->alpha = 255;
    if (g->settled) {
        g->vx *= 0.85f;
        g->vz *= 0.85f;
        g->wrx *= 0.8f;
        g->wry *= 0.8f;
        g->wrz *= 0.8f;
        if (g->vx * g->vx + g->vz * g->vz < 0.05f * 0.05f) {
            g->vx = g->vz = 0.0f;   /* at rest: no more creeping */
        } else {
            gib_move_xz(g);
        }
        if (!g->settled)
            return;                 /* slid over a ledge */
        g->y = g->floor_y;
        g->rx += g->wrx;
        g->ry += g->wry;
        g->rz += g->wrz;
        return;
    }
    g->vy -= GOLDEN_GRAVITY;
    gib_move_xz(g);
    g->y += g->vy;
    g->rx += g->wrx;
    g->ry += g->wry;
    g->rz += g->wrz;
    if (g->y <= g->floor_y) {
        g->y = g->floor_y;
        rest = GOLDEN_RESTITUTION;
        /* Drops flatten sooner. */
        if (g->type == 3)
            rest *= 0.6f;
        g->vy = -g->vy * rest;
        g->vx *= GOLDEN_FRICTION;
        g->vz *= GOLDEN_FRICTION;
        g->wrx *= 0.6f;
        g->wry *= 0.7f;
        g->wrz *= 0.6f;
        if (g->vy < GOLDEN_SETTLE_VY && g->vy > -GOLDEN_SETTLE_VY) {
            g->vy = 0.0f;
            g->settled = 1;
        }
    }
}

/* v25: hidden while its chr is still dying (follows the neck, so the pool
 * starts under the head where the body comes to rest), then spreads. */
static void tick_one_pool(struct GoldenPool *pl)
{
    pl->age++;
    if (pl->waiting) {
        ChrRecord *c = pl->chr;
        if (c != NULL && c->actiontype == ACT_DIE && pl->age < GOLDEN_POOL_WAIT) {
            coord3d n;
            portAnimGoldenNeckPos(c, &n);
            pl->x = n.x;
            pl->z = n.z;
            {
                StandTile *t;
                f32 fy;
                if (stan_floor_at(c, n.x, n.z, &t, &fy))
                    pl->floor_y = fy;
                else
                    pl->floor_y = golden_floor_y(c);
            }
            return;
        }
        pl->waiting = 0;
    }
    pl->grow++;
}

void portAnimGoldenS3Tick(void)
{
    s32 i;
    for (i = 0; i < GOLDEN_GIB_MAX; i++) {
        if (s_gibs[i].alive)
            tick_one_gib(&s_gibs[i]);
    }
    for (i = 0; i < GOLDEN_POOL_MAX; i++) {
        if (!s_pools[i].alive)
            continue;
        tick_one_pool(&s_pools[i]);
    }
}

void portAnimGoldenS3TickChr(ChrRecord *chr)
{
    s32 i;
    for (i = 0; i < GOLDEN_GIB_MAX; i++) {
        if (s_gibs[i].alive && (chr == NULL || s_gibs[i].chr == chr || s_gibs[i].chr == NULL))
            tick_one_gib(&s_gibs[i]);
    }
    for (i = 0; i < GOLDEN_POOL_MAX; i++) {
        if (!s_pools[i].alive)
            continue;
        if (chr != NULL && s_pools[i].chr != NULL && s_pools[i].chr != chr)
            continue;
        tick_one_pool(&s_pools[i]);
    }
}

void portAnimGoldenS3TickFrame(void)
{
    extern s32 g_GlobalTimer;

    if (s_fx_tick_at == g_GlobalTimer)
        return;
    s_fx_tick_at = g_GlobalTimer;
    portAnimGoldenS3Tick();
}

void portAnimGoldenS3DetachChr(ChrRecord *chr)
{
    s32 i;

    if (chr == NULL)
        return;
    for (i = 0; i < GOLDEN_GIB_MAX; i++) {
        if (s_gibs[i].alive && s_gibs[i].chr == chr)
            s_gibs[i].chr = NULL;
    }
    for (i = 0; i < GOLDEN_POOL_MAX; i++) {
        if (s_pools[i].alive && s_pools[i].chr == chr)
            s_pools[i].chr = NULL;
    }
}


/* v25: radius (ease-out) and alpha (fade-in) of a pool; 0 alpha = hidden */
static void pool_size(const struct GoldenPool *pl, f32 *r, s32 *alpha)
{
    f32 t, e;
    s32 a;

    if (pl->waiting) {
        *r = 0.0f;
        *alpha = 0;
        return;
    }
    t = (f32)pl->grow / (f32)GOLDEN_POOL_GROW;
    if (t > 1.0f)
        t = 1.0f;
    e = 1.0f - (1.0f - t) * (1.0f - t);
    *r = GOLDEN_POOL_R0 + (GOLDEN_POOL_R1 - GOLDEN_POOL_R0) * e;
    a = (pl->grow >= GOLDEN_POOL_FADEIN) ? GOLDEN_POOL_ALPHA
        : (GOLDEN_POOL_ALPHA * pl->grow) / GOLDEN_POOL_FADEIN;
    *alpha = a;
}

/* v25 test accessors */
s32 portAnimGoldenS3PoolState(s32 i, f32 *x, f32 *y, f32 *z, f32 *r, s32 *alpha, s32 *waiting)
{
    f32 rr;
    s32 aa;
    if (i < 0 || i >= GOLDEN_POOL_MAX || !s_pools[i].alive)
        return 0;
    pool_size(&s_pools[i], &rr, &aa);
    if (x) *x = s_pools[i].x;
    if (y) *y = s_pools[i].floor_y;
    if (z) *z = s_pools[i].z;
    if (r) *r = rr;
    if (alpha) *alpha = aa;
    if (waiting) *waiting = s_pools[i].waiting;
    return 1;
}

s32 portAnimGoldenS3GibInfo(s32 i, f32 *x, f32 *z, f32 *floor_y, s32 *walls)
{
    if (i < 0 || i >= GOLDEN_GIB_MAX || !s_gibs[i].alive)
        return 0;
    if (x) *x = s_gibs[i].x;
    if (z) *z = s_gibs[i].z;
    if (floor_y) *floor_y = s_gibs[i].floor_y;
    if (walls) *walls = s_gibs[i].walls;
    return 1;
}

static Gfx *load_blood_tex(Gfx *gdl)
{
    portAnimGoldenBloodEnsure();
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gDPSetCombineMode(gdl++, G_CC_MODULATERGBA, G_CC_MODULATERGBA);
    gDPLoadTextureBlock(gdl++, port_golden_blood_tex,
                        G_IM_FMT_RGBA, G_IM_SIZ_16b,
                        PORT_GOLDEN_BLOOD_TEX_W, PORT_GOLDEN_BLOOD_TEX_H, 0,
                        G_TX_WRAP, G_TX_WRAP, 5, 5,
                        G_TX_NOLOD, G_TX_NOLOD);
    return gdl;
}

static Gfx *tex_off(Gfx *gdl)
{
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    return gdl;
}

/* Emit a run of triangles from a packed u8 index list, base-relative. */
static Gfx *emit_idx(Gfx *gdl, Vtx *vtx, const u8 *idx, s32 ntri)
{
    s32 t, loaded_base, loaded_n;
    loaded_base = -999;
    loaded_n = 0;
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
        base = lo;
        n = hi - lo + 1;
        if (n < 3)
            n = 3;
        if (!(loaded_base <= lo && (loaded_base + loaded_n) > hi)) {
            loaded_base = base;
            loaded_n = n;
            gSPVertex(gdl++, osVirtualToPhysical((void *)&vtx[base]), n, 0);
        }
        gSP1Triangle(gdl++, a - loaded_base, b - loaded_base, c - loaded_base, 0);
    }
    return gdl;
}

void portAnimGoldenS3ApplyShreds(s32 ticks)
{
    s32 s, k;
    f32 t, downx, downz, amp;

    portAnimGoldenStumpEnsure();
    if (port_golden_stump_shred_count <= 0)
        return;
    t = (f32)ticks;
    /* World-down, expressed loosely in neck space: bias the tips toward -X/-Z
     * with a pendulum. Roots stay put. */
    downx = 0.55f;
    downz = 0.20f;
    for (s = 0; s < port_golden_stump_shred_count; s++) {
        f32 phase = (f32)s * 0.9f;
        f32 swing = sinf(t * 0.11f + phase);
        f32 sway  = cosf(t * 0.08f + phase * 1.3f);
        /* mid = indices 2,3; tip = 4,5. Weight 0.45 / 1.0. */
        for (k = 2; k < 6; k++) {
            u8 vi = port_golden_stump_shred[s][k];
            f32 w = (k < 4) ? 0.45f : 1.0f;
            amp = (10.0f + (f32)(s * 2)) * w;
            port_golden_stump_vtx[vi].v.ob[0] = (s16)(port_golden_stump_rest[vi][0]
                + (s16)(amp * (swing + downx) * 0.65f));
            port_golden_stump_vtx[vi].v.ob[1] = (s16)(port_golden_stump_rest[vi][1]
                - (s16)(amp * 0.15f * w * (0.4f + swing * 0.3f)));
            port_golden_stump_vtx[vi].v.ob[2] = (s16)(port_golden_stump_rest[vi][2]
                + (s16)(amp * (sway + downz) * 0.5f));
        }
    }
}

/* v25.1 (Rudi 17:10): a clean cut, no blood. Only the neck wall and the
 * cut face are drawn, untextured, from a copy of the stump vertices with
 * skin / dark neutral colours (no blood texture, no red, no hanging
 * shreds). */
#define GOLDEN_CLEAN_WALL_R 150
#define GOLDEN_CLEAN_WALL_G 112
#define GOLDEN_CLEAN_WALL_B 92
#define GOLDEN_CLEAN_CUT_R  58
#define GOLDEN_CLEAN_CUT_G  44
#define GOLDEN_CLEAN_CUT_B  40
static Vtx s_clean_stump[96];
static s32 s_clean_ready;

static void clean_stump_ensure(void)
{
    s32 i, t, n = port_golden_stump_vtx_count;
    const u8 *opa = port_golden_stump_opa_tri;
    s32 cut0 = port_golden_stump_cut_tri_first;
    s32 cutn = port_golden_stump_cut_tri_count;

    if (s_clean_ready)
        return;
    if (n > (s32)(sizeof s_clean_stump / sizeof s_clean_stump[0]))
        n = (s32)(sizeof s_clean_stump / sizeof s_clean_stump[0]);
    for (i = 0; i < n; i++) {
        s_clean_stump[i] = port_golden_stump_vtx[i];
        s_clean_stump[i].v.cn[0] = GOLDEN_CLEAN_WALL_R;
        s_clean_stump[i].v.cn[1] = GOLDEN_CLEAN_WALL_G;
        s_clean_stump[i].v.cn[2] = GOLDEN_CLEAN_WALL_B;
        s_clean_stump[i].v.cn[3] = 255;
    }
    /* vertices only used by the cut face get the dark cut colour */
    for (t = cut0; t < cut0 + cutn; t++) {
        s32 k;
        for (k = 0; k < 3; k++) {
            s32 v = opa[t * 3 + k], w, shared = 0;
            for (w = 0; w < port_golden_stump_wall_tri_count * 3; w++) {
                if (opa[w] == v) { shared = 1; break; }
            }
            if (!shared && v < n) {
                s_clean_stump[v].v.cn[0] = GOLDEN_CLEAN_CUT_R;
                s_clean_stump[v].v.cn[1] = GOLDEN_CLEAN_CUT_G;
                s_clean_stump[v].v.cn[2] = GOLDEN_CLEAN_CUT_B;
            }
        }
    }
    s_clean_ready = 1;
}

/* v25.1 test accessor: 1 when no clean stump vertex is blood red */
s32 portAnimGoldenS3StumpIsClean(void)
{
    s32 i;
    portAnimGoldenStumpEnsure();
    clean_stump_ensure();
    for (i = 0; i < port_golden_stump_vtx_count && i < 96; i++) {
        const u8 *c = s_clean_stump[i].v.cn;
        if (c[0] > 2 * c[1] + 20)
            return 0;
    }
    return 1;
}

Gfx *portAnimGoldenS3RenderStump(Gfx *gdl)
{
    const u8 *opa = port_golden_stump_opa_tri;
    s32 wall = port_golden_stump_wall_tri_count;
    s32 cutn = port_golden_stump_cut_tri_count;

    clean_stump_ensure();
    gdl = tex_off(gdl);
    gDPSetRenderMode(gdl++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    /* wall tris come first, the cut face right after them (gen_golden_stump.py) */
    gdl = emit_idx(gdl, s_clean_stump, opa, wall + cutn);
    return gdl;
}

static Gfx *draw_one_gib(Gfx *gdl, struct GoldenGib *g, s32 slot)
{
    Mtxf local;
    Mtx *mtx;
    Mtxf *cam;
    coord3d pos, rot;
    Vtx *src;
    Vtx *dst;
    const u8 *idx;
    s32 nv, nt, i, type;
    u8 a;

    cam = camGetWorldToScreenMtxf();
    if (cam == NULL)
        return gdl;
    mtx = dynAllocateMatrix();
    if (mtx == NULL)
        return gdl;
    type = g->type;
    src = port_golden_gib_vtx_tab[type];
    idx = port_golden_gib_tri_tab[type];
    nv = *port_golden_gib_vtx_count_tab[type];
    nt = *port_golden_gib_tri_count_tab[type];
    if (src == NULL || idx == NULL || nv <= 0 || nt <= 0)
        return gdl;
    a = g->alpha;
    dst = s_gib_draw[slot];
    for (i = 0; i < nv && i < 12; i++) {
        dst[i] = src[i];
        dst[i].v.cn[3] = a;
    }
    pos.x = g->x;
    pos.y = g->y;
    pos.z = g->z;
    rot.x = g->rx;
    rot.y = g->ry;
    rot.z = g->rz;
    matrix_4x4_set_position_and_rotation_around_xyz(&pos, &rot, &local);
    /* in-place: local = cam * local (same pattern as explosion particles). */
    matrix_4x4_multiply_homogeneous_in_place(cam, &local);
    matrix_4x4_f32_to_s32(local.m, (s32 (*)[4])mtx);
    gSPMatrix(gdl++, osVirtualToPhysical((void *)mtx),
              G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
    if (type >= 2) {
        /* Flesh types: modulate with the blood texture. */
        gdl = load_blood_tex(gdl);
    } else {
        gdl = tex_off(gdl);
    }
    if (a < 255) {
        gDPSetRenderMode(gdl++, G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);
    } else {
        gDPSetRenderMode(gdl++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    }
    gdl = emit_idx(gdl, dst, idx, nt);
    return gdl;
}

static Gfx *draw_pools(Gfx *gdl, ChrRecord *chr)
{
    s32 i, k;
    Mtxf *cam;

    cam = camGetWorldToScreenMtxf();
    if (cam == NULL)
        return gdl;
    for (i = 0; i < GOLDEN_POOL_MAX; i++) {
        Mtxf local;
        Mtx *mtx;
        coord3d pos, rot;
        Vtx *v;
        f32 r;
        s32 a;
        if (!s_pools[i].alive)
            continue;
        /* v17.1 integration: only this chr's pools (as the gibs) - with two
         * golden kills on screen every pool was drawn once per chr */
        if (chr != NULL && s_pools[i].chr != NULL && s_pools[i].chr != chr)
            continue;
        pool_size(&s_pools[i], &r, &a);
        if (a <= 0 || r <= 0.5f)
            continue;           /* v25: hidden while the death plays */
        mtx = dynAllocateMatrix();
        if (mtx == NULL)
            continue;
        pos.x = s_pools[i].x;
        pos.y = s_pools[i].floor_y + GOLDEN_POOL_LIFT;
        pos.z = s_pools[i].z;
        rot.x = 0.0f;
        rot.y = (f32)i * 0.7f;  /* vary the rim between pools */
        rot.z = 0.0f;
        matrix_4x4_set_position_and_rotation_around_xyz(&pos, &rot, &local);
        matrix_4x4_multiply_homogeneous_in_place(cam, &local);
        matrix_4x4_f32_to_s32(local.m, (s32 (*)[4])mtx);
        v = s_pool_vtx[i];
        /* v25: a soft disc (centre opaque, rim alpha 0) lying on the floor:
         * no hard quad edge, readable from every side. */
        v[0].v.ob[0] = 0; v[0].v.ob[1] = 0; v[0].v.ob[2] = 0;
        v[0].v.tc[0] = 16 * 32; v[0].v.tc[1] = 16 * 32;
        v[0].v.cn[0] = 170; v[0].v.cn[1] = 12; v[0].v.cn[2] = 8; v[0].v.cn[3] = (u8)a;
        v[0].v.flag = 0;
        for (k = 0; k < GOLDEN_POOL_SEG; k++) {
            f32 ang = (f32)k * (6.2831855f / (f32)GOLDEN_POOL_SEG);
            f32 wob = 1.0f + 0.12f * sinf((f32)k * 2.3f + (f32)i);
            f32 cx = cosf(ang), sz = sinf(ang);
            Vtx *w = &v[k + 1];
            w->v.ob[0] = (s16)(cx * r * wob);
            w->v.ob[1] = 0;
            w->v.ob[2] = (s16)(sz * r * wob);
            w->v.tc[0] = (s16)((16.0f + cx * 16.0f) * 32.0f);
            w->v.tc[1] = (s16)((16.0f + sz * 16.0f) * 32.0f);
            w->v.cn[0] = 150; w->v.cn[1] = 10; w->v.cn[2] = 6; w->v.cn[3] = 0;
            w->v.flag = 0;
        }
        gSPMatrix(gdl++, osVirtualToPhysical((void *)mtx),
                  G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
        gdl = load_blood_tex(gdl);
        gDPSetRenderMode(gdl++, G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);
        gSPClearGeometryMode(gdl++, G_CULL_BOTH);
        gSPVertex(gdl++, osVirtualToPhysical((void *)v), GOLDEN_POOL_SEG + 1, 0);
        for (k = 0; k < GOLDEN_POOL_SEG; k++) {
            s32 b = k + 1, c = (k + 1) % GOLDEN_POOL_SEG + 1;
            gSP1Triangle(gdl++, 0, b, c, 0);
        }
        gSPSetGeometryMode(gdl++, G_CULL_BACK);
    }
    return gdl;
}

Gfx *portAnimGoldenS3RenderFx(ChrRecord *chr, Gfx *gdl)
{
    s32 i;

    if (gdl == NULL)
        return gdl;
    portAnimGoldenBloodEnsure();
    portAnimGoldenGibEnsure();
    /* v25: own geometry state. The FX used to inherit lighting / texgen /
     * fog from whatever was drawn before (model parts): lit or texgen'd
     * vertices stretched the pool and gibs across the screen. */
    gDPPipeSync(gdl++);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR | G_FOG | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH | G_CULL_BACK);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gdl = draw_pools(gdl, chr);
    for (i = 0; i < GOLDEN_GIB_MAX; i++) {
        if (!s_gibs[i].alive)
            continue;
        if (chr != NULL && s_gibs[i].chr != NULL && s_gibs[i].chr != chr)
            continue;
        gdl = draw_one_gib(gdl, &s_gibs[i], i);
    }
    return gdl;
}

Gfx *portAnimGoldenRenderWorldFx(Gfx *gdl)
{
    if (gdl == NULL)
        return gdl;
    if (portAnimGoldenS3GibCount() == 0 && portAnimGoldenS3PoolCount() == 0)
        return gdl;
    /* chr == NULL: every live particle, including those whose corpse
     * has left the screen or whose slot was reused. */
    gdl = portAnimGoldenS3RenderFx(NULL, gdl);
    return portAnimGoldenRestoreModes(gdl);
}

s32 portAnimGoldenS3PoolCount(void)
{
    s32 i, n = 0;
    for (i = 0; i < GOLDEN_POOL_MAX; i++) {
        if (s_pools[i].alive)
            n++;
    }
    return n;
}
