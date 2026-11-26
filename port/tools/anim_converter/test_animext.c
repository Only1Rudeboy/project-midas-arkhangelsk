/* Tests the runtime append skeleton and the 007-always extra-death list copies.
 * Not the game. Stubs animation_table_ptrs1, g_HitReactionTable and
 * lvlGetSelectedDifficulty so this links without the rest of the port. */
#include "port_animext.h"
#include "port_bunker3.h"
#include "port_anim_golden_stump_data.h"
#include "port_anim_golden_s3_data.h"
#include "bondaicommands.h"
#include "game/chr.h"
#include "game/explosion.h"
#include "game/initanitable.h"
#include <bondconstants.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "game/stan.h"

#ifndef PTR_ANIM_death_neck
#define PTR_ANIM_death_neck 0x2E64
#endif

/* A fake ROM table: 4 real slots, one null (1), terminator 0.
 * Values are distinctive so we can see if the original is ever written. */
s32 animation_table_ptrs1[] = {
    0x11111111,
    0x22222222,
    1,          /* null slot, must stay 1 in the original */
    0x33333333,
    0
};

/* Stock-sized animation data blob. Control v16 reads death_neck from here. */
static struct animation_table_data s_anim_table_blob;
struct animation_table_data *ptr_animation_table = &s_anim_table_blob;

#define STOCK_EXPL_N 8
struct explosion_death_animation D_8002E648[STOCK_EXPL_N + 1];
static struct explosion_death_animation s_snap_expl[STOCK_EXPL_N + 1];

static s8 s_expl_fwd[8]     = {0, 1, 2, 3, 4, 5, 0, 0};
static s8 s_expl_f_left[4]  = {7, 9, 11, 0};
static s8 s_expl_left[4]    = {12, 15, 17, 0};
static s8 s_expl_b_right[4] = {18, 24, 0, 0};
static s8 s_expl_back[4]    = {20, 21, 22, 23};
static s8 s_expl_b_left[4]  = {19, 25, 0, 0};
static s8 s_expl_right[4]   = {13, 14, 16, 0};
static s8 s_expl_f_right[4] = {6, 8, 10, 0};

static s8 s_snap_expl_fwd[8];
static s8 s_snap_expl_f_left[4];
static s8 s_snap_expl_left[4];
static s8 s_snap_expl_b_right[4];
static s8 s_snap_expl_back[4];
static s8 s_snap_expl_b_left[4];
static s8 s_snap_expl_right[4];
static s8 s_snap_expl_f_right[4];

struct explosion_anim_group_info explosion_animation_table[EXPLOSION_ANIMATION_TABLE_LEN];
static s8 *s_group_stock[EXPLOSION_ANIMATION_TABLE_LEN];
static s32 s_group_stock_count[EXPLOSION_ANIMATION_TABLE_LEN];

/* Host stand-in for the hooked lookup in chrlvExplosionDamage. */
s32 chrlvExplosionDamage(ChrRecord *self, coord3d *pos, f32 dmg, s32 arg3)
{
    (void)self;
    (void)pos;
    (void)dmg;
    return portAnimExplEntry(arg3)->anonymous_0;
}

static u32 s_rand = 1;
u32 randomGetNext(void)
{
    return s_rand++;
}

s32 g_bondviewBondDeathAnimations[] = {
    0x10, 0x20, 0x30, 0x40, 0x50, 0x60,
    0x70, 0x80, 0x90, 0xA0, 0xB0, 0xC0,
    0
};
s32 g_bondviewBondDeathAnimationsCount = 12;

static s32 s_fx_puffs;
static s32 s_fx_stains;
static s32 s_fx_parts;
static s32 s_die_merge;
static s32 s_die_merge_flag = -1;
s32 g_GlobalTimer = 100;
s32 g_FogSkyIsEnabled = 1;

void chrStopFiring(ChrRecord *self)
{
    (void)self;
}

void modelSetAnimationWithMerge(Model *model, ModelAnimation *modelAnimation, s32 flip,
    f32 startframe, f32 speed, f32 timemerge, s32 domerge)
{
    (void)model;
    (void)modelAnimation;
    (void)flip;
    (void)startframe;
    (void)speed;
    (void)timemerge;
    (void)domerge;
    s_die_merge++;
    s_die_merge_flag = domerge;
}

void chrCreateHitPuffs(PropRecord *prop, s32 anim_id, coord3d *vec, coord3d *pos)
{
    (void)prop;
    (void)anim_id;
    (void)vec;
    (void)pos;
    s_fx_puffs++;
}

void chrCreateBloodStain(Model *model, s32 arg1, ModelNode *root, struct coord3d *pos)
{
    (void)model;
    (void)arg1;
    (void)root;
    (void)pos;
    s_fx_stains++;
}

void explosionInitFlyingParticles(coord3d *spawnpos, f32 a, f32 b, f32 c, f32 d)
{
    (void)spawnpos;
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    s_fx_parts++;
}

static struct FlyingParticles s_part_store[8];
struct FlyingParticles *g_FlyingParticlesBuffer = s_part_store;
s32 g_NumParticleEntries = 0;
s32 max_particles = 8;

Mtx *dynAllocateMatrix(void)
{
    return NULL;
}

void matrix_4x4_f32_to_s32(f32 mf[4][4], s32 ms[4][4])
{
    (void)mf;
    (void)ms;
}

static Mtxf s_cam_ident;
static s32 s_cam_ready;

Mtxf *camGetWorldToScreenMtxf(void)
{
    s32 i, j;
    if (!s_cam_ready) {
        for (i = 0; i < 4; i++) {
            for (j = 0; j < 4; j++)
                s_cam_ident.m[i][j] = (i == j) ? 1.0f : 0.0f;
        }
        s_cam_ready = 1;
    }
    return &s_cam_ident;
}

void matrix_4x4_set_position_and_rotation_around_xyz(struct coord3d *p, struct coord3d *r, Mtxf *m)
{
    s32 i, j;
    if (m == NULL)
        return;
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++)
            m->m[i][j] = (i == j) ? 1.0f : 0.0f;
    }
    if (p != NULL) {
        m->m[3][0] = p->x;
        m->m[3][1] = p->y;
        m->m[3][2] = p->z;
    }
    (void)r;
}

void matrix_4x4_multiply_homogeneous_in_place(Mtxf *lhs, Mtxf *rhs)
{
    (void)lhs;
    (void)rhs;
}

u32 osVirtualToPhysical(void *p)
{
    return (u32)(uintptr_t)p;
}

Mtxf *modelFindNodeMtx(struct Model *model, struct ModelNode *node, s32 arg2)
{
    (void)model;
    (void)node;
    (void)arg2;
    return NULL;
}

/* v25 stan stubs: a wall at x > s_stan_wall_x (the walk fails), a +40
 * step at z > s_stan_step_z, base floor s_stan_floor. */
static f32 s_stan_floor = 0.0f;
static f32 s_stan_wall_x = 1.0e9f;
static f32 s_stan_step_z = 1.0e9f;
static s32 s_stan_walks;

s32 walkTilesBetweenPoints_NoCallback(StandTile **tileStack, f32 start_x, f32 start_z, f32 dest_x, f32 dest_z)
{
    (void)start_x;
    (void)start_z;
    (void)dest_z;
    s_stan_walks++;
    if (tileStack == NULL || *tileStack == NULL)
        return 0;
    return dest_x > s_stan_wall_x ? 0 : 1;
}

f32 stanGetPositionYValue(StandTile *tile, f32 p_x, f32 p_z)
{
    (void)tile;
    (void)p_x;
    return s_stan_floor + (p_z > s_stan_step_z ? 40.0f : 0.0f);
}

static void zero_mem(void *p, size_t n)
{
    unsigned char *c = (unsigned char *)p;
    while (n-- > 0)
        *c++ = 0;
}

static DIFFICULTY s_difficulty = DIFFICULTY_AGENT;

DIFFICULTY lvlGetSelectedDifficulty(void)
{
    return s_difficulty;
}

static s32 s_players = 1;
s32 getPlayerCount(void)
{
    return s_players;
}

/* Mock hit-reaction table + stock death lists. Unique struck_anim values
 * so we can tell a copy from a write into the original. */
static struct StruckAnim s_stock_left_leg[5];
static struct StruckAnim s_stock_right_leg[5];
static struct StruckAnim s_stock_left_foot[3];
static struct StruckAnim s_stock_chest[3];
static struct StruckAnim s_stock_head[3];
static struct StruckAnim s_stock_pelvis[3];
static struct StruckAnim s_stock_left_arm[3];
static struct StruckAnim s_stock_right_arm[3];

/* Snapshots of the stock arrays taken before any Sync/Patch. */
static struct StruckAnim s_snap_left_leg[5];
static struct StruckAnim s_snap_right_leg[5];
static struct StruckAnim s_snap_left_foot[3];
static struct StruckAnim s_snap_chest[3];
static struct StruckAnim s_snap_head[3];
static struct StruckAnim s_snap_pelvis[3];
static struct StruckAnim s_snap_left_arm[3];
static struct StruckAnim s_snap_right_arm[3];

struct ChrHitReaction g_HitReactionTable[12];

static void zero_struck(struct StruckAnim *e)
{
    unsigned char *p = (unsigned char *)e;
    unsigned i;
    for (i = 0; i < sizeof *e; i++)
        p[i] = 0;
}

static void fill_stock(struct StruckAnim *arr, s32 n, s32 tag)
{
    s32 i;
    for (i = 0; i < n; i++) {
        zero_struck(&arr[i]);
        arr[i].struck_anim = (ModelAnimation *)(intptr_t)(0x1000 + tag * 0x10 + i);
        arr[i].flip = (i & 1);
        arr[i].endframe = -1.0f;
        arr[i].speed = 0.5f;
        arr[i].knockback = 0;
        arr[i].thudframe1 = 20.0f + (f32)i;
        arr[i].thudframe2 = -1.0f;
    }
    zero_struck(&arr[n]);
    arr[n].speed = 0.5f;
    arr[n].thudframe1 = -1.0f;
    arr[n].thudframe2 = -1.0f;
}

static void copy_struck_n(struct StruckAnim *dst, const struct StruckAnim *src, s32 n)
{
    s32 i;
    for (i = 0; i < n; i++)
        dst[i] = src[i];
}

static int struck_eq(const struct StruckAnim *a, const struct StruckAnim *b)
{
    return a->struck_anim == b->struck_anim
        && a->flip == b->flip
        && a->endframe == b->endframe
        && a->speed == b->speed
        && a->knockback == b->knockback
        && a->thudframe1 == b->thudframe1
        && a->thudframe2 == b->thudframe2;
}

static int stock_intact(void)
{
    s32 i;
    for (i = 0; i < 5; i++) {
        if (!struck_eq(&s_stock_left_leg[i], &s_snap_left_leg[i]))
            return 0;
        if (!struck_eq(&s_stock_right_leg[i], &s_snap_right_leg[i]))
            return 0;
    }
    for (i = 0; i < 3; i++) {
        if (!struck_eq(&s_stock_left_foot[i], &s_snap_left_foot[i]))
            return 0;
        if (!struck_eq(&s_stock_chest[i], &s_snap_chest[i]))
            return 0;
        if (!struck_eq(&s_stock_head[i], &s_snap_head[i]))
            return 0;
        if (!struck_eq(&s_stock_pelvis[i], &s_snap_pelvis[i]))
            return 0;
        if (!struck_eq(&s_stock_left_arm[i], &s_snap_left_arm[i]))
            return 0;
        if (!struck_eq(&s_stock_right_arm[i], &s_snap_right_arm[i]))
            return 0;
    }
    return 1;
}

static void copy_s8(s8 *dst, const s8 *src, s32 n)
{
    s32 i;
    for (i = 0; i < n; i++)
        dst[i] = src[i];
}

static int s8_eq(const s8 *a, const s8 *b, s32 n)
{
    s32 i;
    for (i = 0; i < n; i++) {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

static void paint_death_neck(void)
{
    s32 i;
    u8 *p = &ptr_animation_table->data[PTR_ANIM_death_neck];
    for (i = 0; i < 64; i++)
        p[i] = (u8)(0xA0 + (i & 0x0F));
}

static int death_neck_intact(void)
{
    s32 i;
    const u8 *p = &ptr_animation_table->data[PTR_ANIM_death_neck];
    for (i = 0; i < 64; i++) {
        if (p[i] != (u8)(0xA0 + (i & 0x0F)))
            return 0;
    }
    return 1;
}

static void setup_explosions(void)
{
    s32 i;
    unsigned char *p;

    p = (unsigned char *)D_8002E648;
    for (i = 0; i < (int)sizeof D_8002E648; i++)
        p[i] = 0;
    for (i = 0; i < STOCK_EXPL_N; i++) {
        D_8002E648[i].anonymous_0 = 0x1000 + i * 0x10;
        D_8002E648[i].anonymous_1 = i & 1;
        D_8002E648[i].anonymous_2 = 0.5f;
        D_8002E648[i].anonymous_3 = 6.0f;
        D_8002E648[i].anonymous_4 = 18.0f;
        D_8002E648[i].anonymous_5 = 29.0f;
        D_8002E648[i].anonymous_6 = -1.0f;
    }
    D_8002E648[STOCK_EXPL_N].anonymous_2 = 0.5f;
    D_8002E648[STOCK_EXPL_N].anonymous_6 = -1.0f;
    for (i = 0; i < STOCK_EXPL_N + 1; i++)
        s_snap_expl[i] = D_8002E648[i];

    /* Restore group arrays in case a previous test mutated them (should not). */
    {
        static const s8 fwd[8]     = {0, 1, 2, 3, 4, 5, 0, 0};
        static const s8 f_left[4]  = {7, 9, 11, 0};
        static const s8 left[4]    = {12, 15, 17, 0};
        static const s8 b_right[4] = {18, 24, 0, 0};
        static const s8 back[4]    = {20, 21, 22, 23};
        static const s8 b_left[4]  = {19, 25, 0, 0};
        static const s8 right[4]   = {13, 14, 16, 0};
        static const s8 f_right[4] = {6, 8, 10, 0};
        copy_s8(s_expl_fwd, fwd, 8);
        copy_s8(s_expl_f_left, f_left, 4);
        copy_s8(s_expl_left, left, 4);
        copy_s8(s_expl_b_right, b_right, 4);
        copy_s8(s_expl_back, back, 4);
        copy_s8(s_expl_b_left, b_left, 4);
        copy_s8(s_expl_right, right, 4);
        copy_s8(s_expl_f_right, f_right, 4);
    }
    copy_s8(s_snap_expl_fwd, s_expl_fwd, 8);
    copy_s8(s_snap_expl_f_left, s_expl_f_left, 4);
    copy_s8(s_snap_expl_left, s_expl_left, 4);
    copy_s8(s_snap_expl_b_right, s_expl_b_right, 4);
    copy_s8(s_snap_expl_back, s_expl_back, 4);
    copy_s8(s_snap_expl_b_left, s_expl_b_left, 4);
    copy_s8(s_snap_expl_right, s_expl_right, 4);
    copy_s8(s_snap_expl_f_right, s_expl_f_right, 4);

    s_group_stock[0] = s_expl_fwd;     s_group_stock_count[0] = 6;
    s_group_stock[1] = s_expl_f_left;  s_group_stock_count[1] = 3;
    s_group_stock[2] = s_expl_left;    s_group_stock_count[2] = 3;
    s_group_stock[3] = s_expl_b_right; s_group_stock_count[3] = 2;
    s_group_stock[4] = s_expl_back;    s_group_stock_count[4] = 4;
    s_group_stock[5] = s_expl_b_left;  s_group_stock_count[5] = 2;
    s_group_stock[6] = s_expl_right;   s_group_stock_count[6] = 3;
    s_group_stock[7] = s_expl_f_right; s_group_stock_count[7] = 3;
    for (i = 0; i < EXPLOSION_ANIMATION_TABLE_LEN; i++) {
        explosion_animation_table[i].table = s_group_stock[i];
        explosion_animation_table[i].count = s_group_stock_count[i];
    }
}

static int expl_entry_eq(const struct explosion_death_animation *a,
                         const struct explosion_death_animation *b)
{
    return a->anonymous_0 == b->anonymous_0
        && a->anonymous_1 == b->anonymous_1
        && a->anonymous_2 == b->anonymous_2
        && a->anonymous_3 == b->anonymous_3
        && a->anonymous_4 == b->anonymous_4
        && a->anonymous_5 == b->anonymous_5
        && a->anonymous_6 == b->anonymous_6;
}

static int expl_stock_intact(void)
{
    s32 i;
    for (i = 0; i < STOCK_EXPL_N + 1; i++) {
        if (!expl_entry_eq(&D_8002E648[i], &s_snap_expl[i]))
            return 0;
    }
    if (!s8_eq(s_expl_fwd, s_snap_expl_fwd, 8)
        || !s8_eq(s_expl_f_left, s_snap_expl_f_left, 4)
        || !s8_eq(s_expl_left, s_snap_expl_left, 4)
        || !s8_eq(s_expl_b_right, s_snap_expl_b_right, 4)
        || !s8_eq(s_expl_back, s_snap_expl_back, 4)
        || !s8_eq(s_expl_b_left, s_snap_expl_b_left, 4)
        || !s8_eq(s_expl_right, s_snap_expl_right, 4)
        || !s8_eq(s_expl_f_right, s_snap_expl_f_right, 4))
        return 0;
    return 1;
}

static int expl_groups_are_stock(void)
{
    s32 i;
    for (i = 0; i < EXPLOSION_ANIMATION_TABLE_LEN; i++) {
        if (explosion_animation_table[i].table != s_group_stock[i]
            || explosion_animation_table[i].count != s_group_stock_count[i])
            return 0;
    }
    return 1;
}

/* Expected extra counts per group (forward, f_left, left, b_right, back, b_left, right, f_right). */
static const s32 s_expl_nextra[8] = {2, 2, 1, 2, 2, 2, 1, 2};

static int expl_groups_appended(void)
{
    s32 i, k;
    /* The stock struct must still be stock; extras live only on the copies
     * returned by the hooks. */
    if (!expl_groups_are_stock())
        return 0;
    for (i = 0; i < EXPLOSION_ANIMATION_TABLE_LEN; i++) {
        s32 n = portAnimExplGroupCount(i);
        const s8 *t = portAnimExplGroupTable(i);
        if (t == s_group_stock[i] || t == explosion_animation_table[i].table)
            return 0;
        if (n != s_group_stock_count[i] + s_expl_nextra[i])
            return 0;
        for (k = 0; k < s_group_stock_count[i]; k++) {
            if (t[k] != s_group_stock[i][k])
                return 0;
        }
        for (k = s_group_stock_count[i]; k < n; k++) {
            if (t[k] < STOCK_EXPL_N || t[k] >= STOCK_EXPL_N + 6)
                return 0;
        }
    }
    return 1;
}

static void setup_table(void)
{
    s32 i;
    unsigned char *p;

    fill_stock(s_stock_left_leg, 4, 1);
    fill_stock(s_stock_right_leg, 4, 2);
    fill_stock(s_stock_left_foot, 2, 3);
    fill_stock(s_stock_chest, 2, 4);
    fill_stock(s_stock_head, 2, 5);
    fill_stock(s_stock_pelvis, 2, 6);
    fill_stock(s_stock_left_arm, 2, 7);
    fill_stock(s_stock_right_arm, 2, 8);
    copy_struck_n(s_snap_left_leg, s_stock_left_leg, 5);
    copy_struck_n(s_snap_right_leg, s_stock_right_leg, 5);
    copy_struck_n(s_snap_left_foot, s_stock_left_foot, 3);
    copy_struck_n(s_snap_chest, s_stock_chest, 3);
    copy_struck_n(s_snap_head, s_stock_head, 3);
    copy_struck_n(s_snap_pelvis, s_stock_pelvis, 3);
    copy_struck_n(s_snap_left_arm, s_stock_left_arm, 3);
    copy_struck_n(s_snap_right_arm, s_stock_right_arm, 3);
    setup_explosions();
    paint_death_neck();

    p = (unsigned char *)g_HitReactionTable;
    for (i = 0; i < (int)sizeof g_HitReactionTable; i++)
        p[i] = 0;

    g_HitReactionTable[0].hitpart = HIT_LEFT_FOOT;
    g_HitReactionTable[0].deathAnims = s_stock_left_foot;
    g_HitReactionTable[0].deathAnimCount = 2;

    g_HitReactionTable[1].hitpart = HIT_LEFT_LEG;
    g_HitReactionTable[1].deathAnims = s_stock_left_leg;
    g_HitReactionTable[1].deathAnimCount = 4;

    g_HitReactionTable[2].hitpart = HIT_RIGHT_LEG;
    g_HitReactionTable[2].deathAnims = s_stock_right_leg;
    g_HitReactionTable[2].deathAnimCount = 4;

    g_HitReactionTable[3].hitpart = HIT_CHEST;
    g_HitReactionTable[3].deathAnims = s_stock_chest;
    g_HitReactionTable[3].deathAnimCount = 2;

    g_HitReactionTable[4].hitpart = HIT_HEAD;
    g_HitReactionTable[4].deathAnims = s_stock_head;
    g_HitReactionTable[4].deathAnimCount = 2;

    g_HitReactionTable[5].hitpart = HIT_PELVIS;
    g_HitReactionTable[5].deathAnims = s_stock_pelvis;
    g_HitReactionTable[5].deathAnimCount = 2;

    g_HitReactionTable[6].hitpart = HIT_LEFT_ARM;
    g_HitReactionTable[6].deathAnims = s_stock_left_arm;
    g_HitReactionTable[6].deathAnimCount = 2;

    g_HitReactionTable[7].hitpart = HIT_RIGHT_ARM;
    g_HitReactionTable[7].deathAnims = s_stock_right_arm;
    g_HitReactionTable[7].deathAnimCount = 2;

    g_HitReactionTable[8].hitpart = -1;
}

static int lists_are_stock(void)
{
    return g_HitReactionTable[0].deathAnims == s_stock_left_foot
        && g_HitReactionTable[0].deathAnimCount == 2
        && g_HitReactionTable[1].deathAnims == s_stock_left_leg
        && g_HitReactionTable[1].deathAnimCount == 4
        && g_HitReactionTable[2].deathAnims == s_stock_right_leg
        && g_HitReactionTable[2].deathAnimCount == 4
        && g_HitReactionTable[3].deathAnims == s_stock_chest
        && g_HitReactionTable[3].deathAnimCount == 2
        && g_HitReactionTable[4].deathAnims == s_stock_head
        && g_HitReactionTable[4].deathAnimCount == 2
        && g_HitReactionTable[5].deathAnims == s_stock_pelvis
        && g_HitReactionTable[5].deathAnimCount == 2
        && g_HitReactionTable[6].deathAnims == s_stock_left_arm
        && g_HitReactionTable[6].deathAnimCount == 2
        && g_HitReactionTable[7].deathAnims == s_stock_right_arm
        && g_HitReactionTable[7].deathAnimCount == 2;
}

/* Copy of the stock prefix, then each expected extra once, then a terminator. */
static int copy_extras_ok(struct ChrHitReaction *row, struct StruckAnim *stock, s32 n,
                          const s32 *ids, const s32 *flips, s32 nextra)
{
    struct StruckAnim *copy;
    s32 i, k, seen;

    if (row->deathAnims == stock)
        return 0;
    if (row->deathAnimCount != n + nextra)
        return 0;
    copy = row->deathAnims;
    for (i = 0; i < n; i++) {
        if (!struck_eq(&copy[i], &stock[i]))
            return 0;
    }
    for (k = 0; k < nextra; k++) {
        struct ModelAnimation *want = portAnimExtAnim(ids[k]);
        if (copy[n + k].struck_anim != want)
            return 0;
        if (copy[n + k].flip != flips[k])
            return 0;
        if (copy[n + k].speed != 0.5f)
            return 0;
        /* Each extra appears once in this list. */
        seen = 0;
        for (i = 0; i < n + nextra; i++) {
            if (copy[i].struck_anim == want)
                seen++;
        }
        if (seen != 1)
            return 0;
    }
    if (copy[n + nextra].struck_anim != 0)
        return 0;
    return 1;
}

static int anim_absent(struct ChrHitReaction *row, s32 id)
{
    struct StruckAnim *list = row->deathAnims;
    struct ModelAnimation *want = portAnimExtAnim(id);
    s32 i, n = row->deathAnimCount;
    if (list == NULL)
        return 1;
    for (i = 0; i < n; i++) {
        if (list[i].struck_anim == want)
            return 0;
    }
    return 1;
}

static int ram_anim_ok(struct ModelAnimation *a)
{
    return a != NULL && (a->address & 0x80000000) && a->unk0E == 68 * 8
        && a->unk06 == 12 && a->unk04 > 0 && a->bitDescriptors != NULL
        && a->bitStream != NULL;
}

static void reset_original(void)
{
    animation_table_ptrs1[0] = 0x11111111;
    animation_table_ptrs1[1] = 0x22222222;
    animation_table_ptrs1[2] = 1;
    animation_table_ptrs1[3] = 0x33333333;
    animation_table_ptrs1[4] = 0;
}

static int orig_intact(void)
{
    return animation_table_ptrs1[0] == 0x11111111
        && animation_table_ptrs1[1] == 0x22222222
        && animation_table_ptrs1[2] == 1
        && animation_table_ptrs1[3] == 0x33333333
        && animation_table_ptrs1[4] == 0;
}

/* Stored joint channel ch (0..44: 15 joints x 3 euler, 12 bit MSB first) of
 * frame f, as the u16 angle the game reads. */
static u16 anim_chan(struct ModelAnimation *a, s32 f, s32 ch)
{
    const u8 *b = (const u8 *)(uintptr_t)((u32)a->address & 0x7fffffffu)
        + f * (a->unk0E >> 3);
    s32 bit = ch * a->unk06, k;
    u32 v = 0;
    for (k = 0; k < a->unk06; k++, bit++)
        v = (v << 1) | ((b[bit >> 3] >> (7 - (bit & 7))) & 1u);
    return (u16)(v << (16 - a->unk06));
}

/* largest per-channel turn (deg) between frames fa and fb */
static f32 anim_turn(struct ModelAnimation *a, s32 fa, s32 fb)
{
    f32 m = 0.0f;
    s32 ch;
    for (ch = 0; ch < 45; ch++) {
        s32 d = (s32)(s16)(u16)(anim_chan(a, fb, ch) - anim_chan(a, fa, ch));
        f32 deg = (f32)(d < 0 ? -d : d) * (360.0f / 65536.0f);
        if (deg > m)
            m = deg;
    }
    return m;
}

static int g_fail;

static void pass(const char *msg)
{
    printf("PASS %s\n", msg);
}
static void fail(const char *msg)
{
    printf("FAIL %s\n", msg);
    g_fail++;
}

static s32 ram_anim_offset_chk(s32 id)
{
    return (s32)(intptr_t)portAnimExtAnim(id)
        - (s32)(intptr_t)&ptr_animation_table->data;
}

/* v25fix gate: extras live iff switch && solo && (007 || Bunker 3). */
static s32 gate_deaths_live(void)
{
    return !lists_are_stock() && stock_intact() && expl_groups_appended()
        && expl_stock_intact() && death_neck_intact()
        && portAnimExplEntry(0) != &D_8002E648[0]
        && portAnimChokeDeathAnim() == portAnimExtAnim(PORT_ANIMEXT_CHOKE_WILD);
}

static s32 gate_deaths_stock(void)
{
    return lists_are_stock() && stock_intact() && expl_groups_are_stock()
        && expl_stock_intact() && death_neck_intact()
        && portAnimExplEntry(0) == &D_8002E648[0]
        && portAnimChokeDeathAnim()
            == (ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_death_neck];
}

/* Every delivered guard id has an index; reserved ids (NULL) stay -1. */
static s32 gate_guard_live(void)
{
    s32 id;
    for (id = PORT_ANIMEXT_GUARD_FIRST; id < PORT_ANIMEXT_GUARD_FIRST + PORT_ANIMEXT_GUARD_COUNT; id++) {
        if (portAnimExtAnim(id) == NULL) {
            if (portAnimExtGuardIndex(id) != -1)
                return 0;
        } else if (portAnimExtGuardIndex(id) < 0) {
            return 0;
        }
    }
    return 1;
}

static s32 gate_guard_hidden(void)
{
    s32 id;
    for (id = PORT_ANIMEXT_GUARD_FIRST; id < PORT_ANIMEXT_GUARD_FIRST + PORT_ANIMEXT_GUARD_COUNT; id++)
        if (portAnimExtGuardIndex(id) != -1)
            return 0;
    return 1;
}

static void gate_truth_table(void)
{
    static const struct { DIFFICULTY d; int b3; s32 players; s32 sw; const char *name; } rows[] = {
        { DIFFICULTY_AGENT,  0, 1, 1, "gate: Agent, Bunker 3 off -> stock" },
        { DIFFICULTY_SECRET, 0, 1, 1, "gate: Secret Agent, Bunker 3 off -> stock" },
        { DIFFICULTY_00,     0, 1, 1, "gate: 00 Agent, Bunker 3 off -> stock" },
        { DIFFICULTY_AGENT,  1, 1, 1, "gate: Agent, Bunker 3 on -> extras" },
        { DIFFICULTY_SECRET, 1, 1, 1, "gate: Secret Agent, Bunker 3 on -> extras" },
        { DIFFICULTY_00,     1, 1, 1, "gate: 00 Agent, Bunker 3 on -> extras" },
        { DIFFICULTY_007,    0, 1, 1, "gate: 007, Bunker 3 off -> extras" },
        { DIFFICULTY_007,    1, 1, 1, "gate: 007, Bunker 3 on -> extras" },
        { DIFFICULTY_007,    0, 2, 1, "gate: 007 multiplayer -> stock (v21 solo)" },
        { DIFFICULTY_AGENT,  1, 2, 1, "gate: Bunker 3 multiplayer -> stock (v21 solo)" },
        { DIFFICULTY_007,    0, 1, 0, "gate: 007, switch off -> stock (v25 B)" },
        { DIFFICULTY_AGENT,  1, 1, 0, "gate: Bunker 3, switch off -> stock (v25 B)" },
    };
    s32 r, live, ok;
    for (r = 0; r < (s32)(sizeof rows / sizeof rows[0]); r++) {
        s_difficulty = rows[r].d;
        s_players = rows[r].players;
        portBunker3SetActive(rows[r].b3);
        g_PortAnimExtras = rows[r].sw;
        portAnimExtSync();
        live = rows[r].sw && rows[r].players == 1 && (rows[r].d == DIFFICULTY_007 || rows[r].b3);
        ok = live ? (gate_deaths_live() && gate_guard_live()) : (gate_deaths_stock() && gate_guard_hidden());
        if (ok)
            pass(rows[r].name);
        else
            fail(rows[r].name);
    }
    g_PortAnimExtras = 1;
    s_players = 1;
    portBunker3SetActive(0);
    s_difficulty = DIFFICULTY_AGENT;
    portAnimExtSync();
    if (gate_deaths_stock() && gate_guard_hidden())
        pass("gate: leaving Bunker 3 off 007 restores stock deaths and -1 indices");
    else
        fail("gate: leaving Bunker 3 off 007 restores stock deaths and -1 indices");
}

int main(void)
{
    struct ModelAnimation dummy;
    s32 idx;
    s32 *tbl;
    s32 *orig = animation_table_ptrs1;
    s32 i;
    s32 ids[8];
    s32 flips[8];

    {
        unsigned char *p = (unsigned char *)&dummy;
        unsigned i;
        for (i = 0; i < sizeof dummy; i++)
            p[i] = 0;
    }
    dummy.address = 0x80000000; /* RAM bit, as loadAnimationFrame requires */
    dummy.unk04 = 2;
    dummy.unk06 = 12;
    dummy.unk0E = 68 * 8;

    reset_original();
    /* v25 kill switch: on by default, toggles. */
    {
        s32 d = portAnimExtEnabled() == 1 && g_PortAnimExtras == 1, off, on;
        portAnimExtSetEnabled(0);
        off = portAnimExtEnabled() == 0;
        portAnimExtSetEnabled(1);
        on = portAnimExtEnabled() == 1;
        if (d && off && on)
            pass("anim extras kill switch defaults to on and toggles");
        else
            fail("anim extras kill switch defaults to on and toggles");
    }

    if (portAnimExtTable() != orig)
        fail("table pointer starts as the ROM table before install");
    else
        pass("table pointer starts as the ROM table before install");

    if (!orig_intact())
        fail("ROM table unchanged before install");
    else
        pass("ROM table unchanged before install");

    if (!portAnimExtInstall())
        fail("install makes a copy");
    else
        pass("install makes a copy");

    tbl = portAnimExtTable();
    if (tbl == orig)
        fail("installed table is a copy, not the ROM pointer");
    else
        pass("installed table is a copy, not the ROM pointer");

    if (tbl[0] != 0x11111111 || tbl[1] != 0x22222222 || tbl[2] != 1 || tbl[3] != 0x33333333 || tbl[4] != 0)
        fail("copy starts as a faithful clone (including the null slot)");
    else
        pass("copy starts as a faithful clone (including the null slot)");

    if (portAnimExtCount() != 4)
        fail("count is 4 before append");
    else
        pass("count is 4 before append");

    idx = portAnimExtAppend(&dummy);
    if (idx != 4)
        fail("first append lands at index 4 (after the 4 stock slots)");
    else
        pass("first append lands at index 4 (after the 4 stock slots)");

    if (portAnimExtCount() != 5 || tbl[4] != (s32)(intptr_t)&dummy || tbl[5] != 0)
        fail("copy has the new pointer and a 0 terminator");
    else
        pass("copy has the new pointer and a 0 terminator");

    if (!orig_intact())
        fail("ROM table still unchanged after append");
    else
        pass("ROM table still unchanged after append");

    /* A second append grows the copy, still no ROM writes. */
    idx = portAnimExtAppend(&dummy);
    if (idx != 5)
        fail("second append lands at index 5");
    else
        pass("second append lands at index 5");
    if (!orig_intact())
        fail("ROM table still unchanged after second append");
    else
        pass("ROM table still unchanged after second append");

    /* ---- extra-death selection (always on 007, per-hit-part lists) ---- */

    if (portAnimExtIsLegHitpart(HIT_LEFT_FOOT)
        && portAnimExtIsLegHitpart(HIT_LEFT_LEG)
        && portAnimExtIsLegHitpart(HIT_LEFT_THIGH)
        && portAnimExtIsLegHitpart(HIT_RIGHT_FOOT)
        && portAnimExtIsLegHitpart(HIT_RIGHT_LEG)
        && portAnimExtIsLegHitpart(HIT_RIGHT_THIGH))
        pass("leg hitparts are foot/leg/thigh left and right");
    else
        fail("leg hitparts are foot/leg/thigh left and right");

    if (!portAnimExtIsLegHitpart(HIT_NULL_PART)
        && !portAnimExtIsLegHitpart(HIT_PELVIS)
        && !portAnimExtIsLegHitpart(HIT_HEAD)
        && !portAnimExtIsLegHitpart(HIT_CHEST)
        && !portAnimExtIsLegHitpart(HIT_GUN)
        && !portAnimExtIsLegHitpart(HIT_LEFT_ARM)
        && !portAnimExtIsLegHitpart(-1))
        pass("non-leg hitparts are not treated as legs");
    else
        fail("non-leg hitparts are not treated as legs");

    if (portAnimExtIsArmHitpart(HIT_LEFT_HAND)
        && portAnimExtIsArmHitpart(HIT_LEFT_ARM)
        && portAnimExtIsArmHitpart(HIT_LEFT_SHOULDER)
        && portAnimExtIsArmHitpart(HIT_RIGHT_HAND)
        && portAnimExtIsArmHitpart(HIT_RIGHT_ARM)
        && portAnimExtIsArmHitpart(HIT_RIGHT_SHOULDER)
        && !portAnimExtIsArmHitpart(HIT_HEAD)
        && !portAnimExtIsArmHitpart(HIT_CHEST)
        && !portAnimExtIsArmHitpart(HIT_PELVIS)
        && !portAnimExtIsArmHitpart(HIT_LEFT_LEG)
        && !portAnimExtIsArmHitpart(HIT_GUN)
        && !portAnimExtIsArmHitpart(-1))
        pass("arm hitparts are hand/arm/shoulder left and right");
    else
        fail("arm hitparts are hand/arm/shoulder left and right");

    {
        int all_ram = 1;
        for (i = 0; i < PORT_ANIMEXT_ANIM_COUNT; i++) {
            if (i == PORT_ANIMEXT_RESERVED_77 || i == PORT_ANIMEXT_RESERVED_78) {
                if (portAnimExtAnim(i) != NULL) {   /* reserved slots stay empty */
                    printf("  id %d: reserved slot is not NULL\n", i);
                    all_ram = 0;
                }
                continue;
            }
            if (!ram_anim_ok(portAnimExtAnim(i))) {
                struct ModelAnimation *a = portAnimExtAnim(i);
                printf("  id %d: not RAM 68 B/frame (frame bits %d, width %d)\n", i,
                       a ? a->unk0E : -1, a ? a->unk06 : -1);
                all_ram = 0;
            }
        }
        if (all_ram)
            pass("all extra deaths are RAM-resident 68 B/frame guard data");
        else
            fail("all extra deaths are RAM-resident 68 B/frame guard data");
    }


    /* Loop flags: exactly the enum "loop" anims (verified from data: their
     * last frame turns into f0 like a normal frame step), all else 0. */
    {
        static const s32 loops[] = {
            PORT_ANIMEXT_GUARD_BODY_DRAGGED, PORT_ANIMEXT_GUARD_DRAG_BODY,
            PORT_ANIMEXT_GUARD_WATER_WADE, PORT_ANIMEXT_GUARD_WATER_SWIM,
            PORT_ANIMEXT_GUARD_WATER_STRUGGLE, PORT_ANIMEXT_GUARD_SIT_IDLE,
            PORT_ANIMEXT_GUARD_SIT_DOZE, PORT_ANIMEXT_GUARD_SURRENDER_KNEEL_LOOP,
            PORT_ANIMEXT_GUARD_BUNK_LIE, PORT_ANIMEXT_GUARD_SMOKE_IDLE,
            PORT_ANIMEXT_BOND_B3_VENT_CRAWL, PORT_ANIMEXT_GUARD_HEAVY_WALK,
            PORT_ANIMEXT_GUARD_WORKBENCH, PORT_ANIMEXT_GUARD_LOCKER_RUMMAGE,
            PORT_ANIMEXT_GUARD_COLD_CORNER, PORT_ANIMEXT_GUARD_MAPTABLE,
            PORT_ANIMEXT_GUARD_AIM_UP, PORT_ANIMEXT_GUARD_FLASHLIGHT_UP,
            PORT_ANIMEXT_GUARD_LIMP, PORT_ANIMEXT_GUARD_SHOULDER_HOLD,
            PORT_ANIMEXT_GUARD_SMOKE_LEAN,
            PORT_ANIMEXT_NATALYA_HELI_PILOT, PORT_ANIMEXT_NATALYA_HELI_LOOK,
        };
        s32 want[PORT_ANIMEXT_ANIM_COUNT] = {0};
        int ok_flags = 1, ok_seam = 1;
        u32 k;
        for (k = 0; k < sizeof(loops) / sizeof(loops[0]); k++)
            want[loops[k]] = 1;
        for (i = 0; i < PORT_ANIMEXT_ANIM_COUNT; i++) {
            if (portAnimExtIsLoop(i) != want[i]) {
                printf("  id %d: IsLoop %d want %d\n", i, portAnimExtIsLoop(i), want[i]);
                ok_flags = 0;
            }
            if (want[i]) {
                struct ModelAnimation *a = portAnimExtAnim(i);
                s32 n = a->unk04, f;
                f32 step = 0.0f, seam;
                for (f = 0; f + 1 < n; f++) {
                    f32 t = anim_turn(a, f, f + 1);
                    if (t > step)
                        step = t;
                }
                seam = anim_turn(a, n - 1, 0);
                printf("  loop %d: %d frames, last->f0 %.1f deg (max step %.1f)\n",
                       i, n, seam, step);
                /* the wrap is a frame step: no bigger than the anim's own
                 * steps (+3 deg quantisation slack) and at most 15 deg on any
                 * euler channel (one-shots that end elsewhere are 80+) */
                if (!(seam <= step + 3.0f && seam <= 15.0f))
                    ok_seam = 0;
            }
        }
        if (portAnimExtIsLoop(-1) || portAnimExtIsLoop(PORT_ANIMEXT_ANIM_COUNT)
            || portAnimExtIsLoop(9999))
            ok_flags = 0;
        if (ok_flags)
            pass("IsLoop: the 23 loop anims return 1, every other / invalid id 0");
        else
            fail("IsLoop: the 23 loop anims return 1, every other / invalid id 0");
        if (ok_seam)
            pass("IsLoop: every loop's last frame blends into f0");
        else
            fail("IsLoop: every loop's last frame blends into f0");
    }

    /* FLASHLIGHT_UP light ray getter */
    {
        f32 o0[3], d0[3], o1[3], d1[3], oh[3], dh[3], ow[3], dw[3], on[3], dn[3], ox[3], dx[3];
        f32 l0, lh;
        int ok = 1, k;
        ok &= portAnimExtLightRay(PORT_ANIMEXT_GUARD_FLASHLIGHT_UP, 0.0f, o0, d0) == 1;
        ok &= portAnimExtLightRay(PORT_ANIMEXT_GUARD_FLASHLIGHT_UP, 162.0f, o1, d1) == 1;
        ok &= portAnimExtLightRay(PORT_ANIMEXT_GUARD_FLASHLIGHT_UP, 162.5f, oh, dh) == 1;
        ok &= portAnimExtLightRay(PORT_ANIMEXT_GUARD_FLASHLIGHT_UP, 163.0f, ow, dw) == 1;
        ok &= portAnimExtLightRay(PORT_ANIMEXT_GUARD_FLASHLIGHT_UP, -1.0f, on, dn) == 1;
        ok &= portAnimExtLightRay(PORT_ANIMEXT_GUARD_AIM_UP, 10.0f, ox, dx) == 0;
        ok &= portAnimExtLightRay(PORT_ANIMEXT_GUARD_FLASHLIGHT_UP, 5.0f, NULL, NULL) == 1;
        l0 = d0[0] * d0[0] + d0[1] * d0[1] + d0[2] * d0[2];
        lh = dh[0] * dh[0] + dh[1] * dh[1] + dh[2] * dh[2];
        ok &= l0 > 0.999f && l0 < 1.001f && lh > 0.999f && lh < 1.001f;
        /* beam up at 45-65 deg, ahead; lens at chest-head height */
        ok &= d0[1] > 0.70f && d0[1] < 0.91f && d0[2] > 0.3f;
        ok &= o0[1] > 1200.0f && o0[1] < 1800.0f;
        for (k = 0; k < 3; k++) {
            /* loop wrap: 163 = f0, -1 = f162, 162.5 halfway into f0 */
            ok &= ow[k] == o0[k] && dw[k] == d0[k];
            ok &= on[k] > o1[k] - 0.01f && on[k] < o1[k] + 0.01f;
            ok &= oh[k] > 0.5f * (o0[k] + o1[k]) - 0.01f && oh[k] < 0.5f * (o0[k] + o1[k]) + 0.01f;
            ok &= ox[k] == 0.0f && dx[k] == 0.0f;
            /* the seam is a small step (<= 3 cm, <= 3 deg) */
            ok &= o1[k] - o0[k] < 30.0f && o0[k] - o1[k] < 30.0f;
        }
        ok &= d0[0] * d1[0] + d0[1] * d1[1] + d0[2] * d1[2] > 0.9986f;
        printf("  light ray f0: origin (%.0f, %.0f, %.0f) dir (%.3f, %.3f, %.3f)\n",
               o0[0], o0[1], o0[2], d0[0], d0[1], d0[2]);
        if (ok)
            pass("LightRay: FLASHLIGHT_UP lens + unit beam per frame, loop wrap, other ids 0");
        else
            fail("LightRay: FLASHLIGHT_UP lens + unit beam per frame, loop wrap, other ids 0");
    }

    /* Non-007: stock lists unchanged. */
    setup_table();
    s_difficulty = DIFFICULTY_AGENT;
    portAnimExtSync();
    if (lists_are_stock() && stock_intact() && expl_groups_are_stock()
        && expl_stock_intact() && death_neck_intact()
        && portAnimExplEntry(0) == &D_8002E648[0]
        && portAnimExplEntry(STOCK_EXPL_N) == &D_8002E648[STOCK_EXPL_N]
        && portAnimExplGroupTable(0) == explosion_animation_table[0].table
        && portAnimExplGroupCount(0) == explosion_animation_table[0].count
        && chrlvExplosionDamage(NULL, NULL, 0.0f, STOCK_EXPL_N) == 0
        && portAnimChokeDeathAnim()
            == (ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_death_neck]
        && portAnimChokeDeathThud1() == 87.0f
        && portAnimChokeDeathThud2() == 203.0f)
        pass("Agent leaves stock death lists unchanged");
    else
        fail("Agent leaves stock death lists unchanged");

    if (portAnimExtAnim(PORT_ANIMEXT_GUARD_LOOKAROUND) != NULL
        && ram_anim_ok(portAnimExtAnim(PORT_ANIMEXT_GUARD_LOOKAROUND))
        && portAnimExtIsGuardAnim(PORT_ANIMEXT_GUARD_LOOKAROUND)
        && portAnimExtGuardIndex(PORT_ANIMEXT_GUARD_LOOKAROUND) == -1
        && portAnimExtGuardIndex(PORT_ANIMEXT_GUARD_STRETCH) == -1)
        pass("off 007 general guard anims inited but not table-registered");
    else
        fail("off 007 general guard anims inited but not table-registered");

    s_difficulty = DIFFICULTY_SECRET;
    portAnimExtSync();
    if (lists_are_stock() && stock_intact() && expl_groups_are_stock()
        && expl_stock_intact() && death_neck_intact())
        pass("Secret Agent leaves stock death lists unchanged");
    else
        fail("Secret Agent leaves stock death lists unchanged");

    s_difficulty = DIFFICULTY_00;
    portAnimExtSync();
    if (lists_are_stock() && stock_intact() && expl_groups_are_stock()
        && expl_stock_intact() && death_neck_intact())
        pass("00 Agent leaves stock death lists unchanged");
    else
        fail("00 Agent leaves stock death lists unchanged");

    gate_truth_table();

    /* 007: matching lists gain their extras on a COPY; stock arrays stay
     * as they were. */
    s_difficulty = DIFFICULTY_007;
    portAnimExtSync();
    if (!stock_intact())
        fail("stock StruckAnim arrays are never written when patching");
    else
        pass("stock StruckAnim arrays are never written when patching");

    ids[0] = PORT_ANIMEXT_KNEE;
    ids[1] = PORT_ANIMEXT_FACEPLANT;
    ids[2] = PORT_ANIMEXT_LEG_KICK;
    ids[3] = PORT_ANIMEXT_SIT_DOWN;
    ids[4] = PORT_ANIMEXT_KNEE_STRUGGLE;
    flips[0] = 0;
    flips[1] = 0;
    flips[2] = 0;
    flips[3] = 0;
    flips[4] = 0;
    if (copy_extras_ok(&g_HitReactionTable[0], s_stock_left_foot, 2, ids, flips, 5)
        && copy_extras_ok(&g_HitReactionTable[1], s_stock_left_leg, 4, ids, flips, 5))
        pass("007 appends the five leg extras once to copies of left leg lists");
    else
        fail("007 appends the five leg extras once to copies of left leg lists");

    flips[0] = 1;
    flips[1] = 1;
    flips[2] = 1;
    flips[3] = 1;
    flips[4] = 1;
    if (copy_extras_ok(&g_HitReactionTable[2], s_stock_right_leg, 4, ids, flips, 5))
        pass("007 appends the five leg extras (flip=1) to the right-leg copy");
    else
        fail("007 appends the five leg extras (flip=1) to the right-leg copy");

    ids[0] = PORT_ANIMEXT_HEADSHOT_KNEES;
    ids[1] = PORT_ANIMEXT_SLOWMO;
    ids[2] = PORT_ANIMEXT_THROAT_CLUTCH;
    ids[3] = PORT_ANIMEXT_NECK_SPIN_FACE;
    flips[0] = 0;
    flips[1] = 0;
    flips[2] = 0;
    flips[3] = 0;
    if (copy_extras_ok(&g_HitReactionTable[4], s_stock_head, 2, ids, flips, 4))
        pass("007 appends the four head extras once to the head-list copy");
    else
        fail("007 appends the four head extras once to the head-list copy");

    ids[0] = PORT_ANIMEXT_SLOWMO;
    ids[1] = PORT_ANIMEXT_SPIN_FLOP;
    ids[2] = PORT_ANIMEXT_TIMBER;
    ids[3] = PORT_ANIMEXT_HAND_TO_HEART;
    ids[4] = PORT_ANIMEXT_GUT_FOLD;
    ids[5] = PORT_ANIMEXT_STAGGER_STEPS;
    ids[6] = PORT_ANIMEXT_DOUBLE_TAP;
    flips[0] = 0;
    flips[1] = 0;
    flips[2] = 0;
    flips[3] = 0;
    flips[4] = 0;
    flips[5] = 0;
    flips[6] = 0;
    if (copy_extras_ok(&g_HitReactionTable[3], s_stock_chest, 2, ids, flips, 7))
        pass("007 appends the seven chest extras once to the chest-list copy");
    else
        fail("007 appends the seven chest extras once to the chest-list copy");

    ids[0] = PORT_ANIMEXT_SPIN_FLOP;
    ids[1] = PORT_ANIMEXT_TIMBER;
    ids[2] = PORT_ANIMEXT_BACK_STUMBLE;
    ids[3] = PORT_ANIMEXT_SIT_SLIDE;
    ids[4] = PORT_ANIMEXT_DOUBLE_TAP;
    flips[0] = 0;
    flips[1] = 0;
    flips[2] = 0;
    flips[3] = 0;
    flips[4] = 0;
    if (copy_extras_ok(&g_HitReactionTable[5], s_stock_pelvis, 2, ids, flips, 5))
        pass("007 appends the five pelvis extras once to the pelvis-list copy");
    else
        fail("007 appends the five pelvis extras once to the pelvis-list copy");

    ids[0] = PORT_ANIMEXT_ARM_SPINDOWN;
    ids[1] = PORT_ANIMEXT_SHOULDER_THROW;
    flips[0] = 0;
    flips[1] = 0;
    if (copy_extras_ok(&g_HitReactionTable[6], s_stock_left_arm, 2, ids, flips, 2)
        && anim_absent(&g_HitReactionTable[6], PORT_ANIMEXT_KNEE)
        && anim_absent(&g_HitReactionTable[6], PORT_ANIMEXT_THROAT_CLUTCH))
        pass("007 appends the two arm extras (flip=0) once to the left-arm list copy");
    else
        fail("007 appends the two arm extras (flip=0) once to the left-arm list copy");

    flips[0] = 1;
    flips[1] = 1;
    if (copy_extras_ok(&g_HitReactionTable[7], s_stock_right_arm, 2, ids, flips, 2))
        pass("007 appends the two arm extras (flip=1) once to the right-arm list copy");
    else
        fail("007 appends the two arm extras (flip=1) once to the right-arm list copy");

    /* Cross-list: leg extras are not on head/chest/pelvis, etc. */
    if (anim_absent(&g_HitReactionTable[4], PORT_ANIMEXT_KNEE)
        && anim_absent(&g_HitReactionTable[4], PORT_ANIMEXT_FACEPLANT)
        && anim_absent(&g_HitReactionTable[4], PORT_ANIMEXT_SPIN_FLOP)
        && anim_absent(&g_HitReactionTable[4], PORT_ANIMEXT_TIMBER)
        && anim_absent(&g_HitReactionTable[3], PORT_ANIMEXT_KNEE)
        && anim_absent(&g_HitReactionTable[3], PORT_ANIMEXT_FACEPLANT)
        && anim_absent(&g_HitReactionTable[3], PORT_ANIMEXT_HEADSHOT_KNEES)
        && anim_absent(&g_HitReactionTable[5], PORT_ANIMEXT_KNEE)
        && anim_absent(&g_HitReactionTable[5], PORT_ANIMEXT_FACEPLANT)
        && anim_absent(&g_HitReactionTable[5], PORT_ANIMEXT_HEADSHOT_KNEES)
        && anim_absent(&g_HitReactionTable[5], PORT_ANIMEXT_SLOWMO)
        && anim_absent(&g_HitReactionTable[1], PORT_ANIMEXT_HEADSHOT_KNEES)
        && anim_absent(&g_HitReactionTable[1], PORT_ANIMEXT_SLOWMO)
        && anim_absent(&g_HitReactionTable[1], PORT_ANIMEXT_SPIN_FLOP)
        && anim_absent(&g_HitReactionTable[1], PORT_ANIMEXT_TIMBER)
        && anim_absent(&g_HitReactionTable[4], PORT_ANIMEXT_HAND_TO_HEART)
        && anim_absent(&g_HitReactionTable[4], PORT_ANIMEXT_LEG_KICK)
        && anim_absent(&g_HitReactionTable[4], PORT_ANIMEXT_SIT_DOWN)
        && anim_absent(&g_HitReactionTable[5], PORT_ANIMEXT_HAND_TO_HEART)
        && anim_absent(&g_HitReactionTable[5], PORT_ANIMEXT_LEG_KICK)
        && anim_absent(&g_HitReactionTable[5], PORT_ANIMEXT_SIT_DOWN)
        && anim_absent(&g_HitReactionTable[3], PORT_ANIMEXT_LEG_KICK)
        && anim_absent(&g_HitReactionTable[3], PORT_ANIMEXT_SIT_DOWN)
        && anim_absent(&g_HitReactionTable[1], PORT_ANIMEXT_HAND_TO_HEART)
        && anim_absent(&g_HitReactionTable[4], PORT_ANIMEXT_ARM_SPINDOWN)
        && anim_absent(&g_HitReactionTable[4], PORT_ANIMEXT_GUT_FOLD)
        && anim_absent(&g_HitReactionTable[4], PORT_ANIMEXT_BACK_STUMBLE)
        && anim_absent(&g_HitReactionTable[4], PORT_ANIMEXT_SIT_SLIDE)
        && anim_absent(&g_HitReactionTable[3], PORT_ANIMEXT_ARM_SPINDOWN)
        && anim_absent(&g_HitReactionTable[3], PORT_ANIMEXT_THROAT_CLUTCH)
        && anim_absent(&g_HitReactionTable[3], PORT_ANIMEXT_BACK_STUMBLE)
        && anim_absent(&g_HitReactionTable[3], PORT_ANIMEXT_SIT_SLIDE)
        && anim_absent(&g_HitReactionTable[5], PORT_ANIMEXT_ARM_SPINDOWN)
        && anim_absent(&g_HitReactionTable[5], PORT_ANIMEXT_THROAT_CLUTCH)
        && anim_absent(&g_HitReactionTable[5], PORT_ANIMEXT_GUT_FOLD)
        && anim_absent(&g_HitReactionTable[1], PORT_ANIMEXT_ARM_SPINDOWN)
        && anim_absent(&g_HitReactionTable[1], PORT_ANIMEXT_THROAT_CLUTCH)
        && anim_absent(&g_HitReactionTable[1], PORT_ANIMEXT_GUT_FOLD)
        && anim_absent(&g_HitReactionTable[1], PORT_ANIMEXT_BACK_STUMBLE)
        && anim_absent(&g_HitReactionTable[1], PORT_ANIMEXT_SIT_SLIDE)
        && anim_absent(&g_HitReactionTable[6], PORT_ANIMEXT_GUT_FOLD)
        && anim_absent(&g_HitReactionTable[6], PORT_ANIMEXT_SIT_SLIDE)
        && anim_absent(&g_HitReactionTable[6], PORT_ANIMEXT_EXPL_TUMBLE_BACK)
        && anim_absent(&g_HitReactionTable[3], PORT_ANIMEXT_EXPL_FWD_KNOCK)
        && anim_absent(&g_HitReactionTable[4], PORT_ANIMEXT_EXPL_SIDE_ROLL))
        pass("each extra appears only on its matching hit-part lists");
    else
        fail("each extra appears only on its matching hit-part lists");

    /* Control v16 c16Choke plays stock death_neck from ptr_animation_table
     * directly. Throat-clutch is only a HIT_HEAD gun-death extra. */
    {
        ModelAnimation *stock_neck =
            (ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_death_neck];
        s32 want_tumble = ram_anim_offset_chk(PORT_ANIMEXT_EXPL_TUMBLE_BACK);
        if (death_neck_intact()
            && orig_intact()
            && portAnimExtAnim(PORT_ANIMEXT_THROAT_CLUTCH) != stock_neck
            && portAnimExtAnim(PORT_ANIMEXT_THROAT_CLUTCH) != NULL
            && portAnimChokeDeathAnim() == portAnimExtAnim(PORT_ANIMEXT_CHOKE_WILD)
            && portAnimChokeDeathAnim() != stock_neck
            && portAnimChokeDeathThud1() == 85.0f
            && portAnimChokeDeathThud2() == 122.0f
            && anim_absent(&g_HitReactionTable[1], PORT_ANIMEXT_CHOKE_WILD)
            && anim_absent(&g_HitReactionTable[3], PORT_ANIMEXT_CHOKE_WILD)
            && anim_absent(&g_HitReactionTable[4], PORT_ANIMEXT_CHOKE_WILD)
            && anim_absent(&g_HitReactionTable[5], PORT_ANIMEXT_CHOKE_WILD)
            && anim_absent(&g_HitReactionTable[6], PORT_ANIMEXT_CHOKE_WILD)
            && expl_stock_intact()
            && expl_groups_appended()
            && portAnimExplEntry(0) != &D_8002E648[0]
            && portAnimExplEntry(0)->anonymous_0 == D_8002E648[0].anonymous_0
            && portAnimExplEntry(STOCK_EXPL_N) != &D_8002E648[STOCK_EXPL_N]
            && chrlvExplosionDamage(NULL, NULL, 0.0f, STOCK_EXPL_N) == want_tumble)
            pass("007 never writes stock death_neck; choke callback returns death_choke_wild; explosion extras on copies only");
        else
            fail("007 never writes stock death_neck; choke callback returns death_choke_wild; explosion extras on copies only");
    }

    /* Bond extras and the golden-gun death must not sit on any hit-part list. */
    {
        s32 ids[4] = {
            PORT_ANIMEXT_BOND_CLUTCH_KNEES,
            PORT_ANIMEXT_BOND_WALL_SLIDE,
            PORT_ANIMEXT_BOND_SIDE_SPIN,
            PORT_ANIMEXT_GOLDEN_HEADSHOT
        };
        s32 row, k, ok;
        ok = 1;
        for (row = 0; row < 8; row++) {
            for (k = 0; k < 4; k++) {
                if (!anim_absent(&g_HitReactionTable[row], ids[k]))
                    ok = 0;
            }
        }
        if (ok
            && portAnimExtAnim(PORT_ANIMEXT_BOND_CLUTCH_KNEES) != NULL
            && portAnimExtAnim(PORT_ANIMEXT_BOND_WALL_SLIDE) != NULL
            && portAnimExtAnim(PORT_ANIMEXT_BOND_SIDE_SPIN) != NULL
            && portAnimExtAnim(PORT_ANIMEXT_GOLDEN_HEADSHOT) != NULL)
            pass("Bond and golden deaths are registered but not on any hit-part list");
        else
            fail("Bond and golden deaths are registered but not on any hit-part list");
    }

    /* General guard anims: registered, playable via the getter API, never
     * on a death/hit list. No NPC behavior is wired here. */
    {
        s32 id, row, ok, idx_ok;
        ok = 1;
        idx_ok = 1;
        if (PORT_ANIMEXT_GUARD_TAKEDOWN_NECK != 33 || PORT_ANIMEXT_GUARD_FIND_BODY != 37
            || PORT_ANIMEXT_GUARD_WATER_WADE != 38 || PORT_ANIMEXT_GUARD_WATER_DROWN_DEATH != 42
            || PORT_ANIMEXT_GUARD_SIT_IDLE != 43 || PORT_ANIMEXT_GUARD_SIT_DOZE_WAKE != 47
            || PORT_ANIMEXT_GUARD_SURRENDER_KNEEL != 48 || PORT_ANIMEXT_GUARD_SURRENDER_RESCUE_RUN != 51
            || PORT_ANIMEXT_GUARD_BUNK_LIE != 52 || PORT_ANIMEXT_GUARD_BUNK_WAKE != 53
            || PORT_ANIMEXT_GUARD_SMOKE_IDLE != 54 || PORT_ANIMEXT_GUARD_GRATE_REACT != 55
            || PORT_ANIMEXT_BOND_B3_ROPE_LAND != 56 || PORT_ANIMEXT_BOND_B3_VENT_CRAWL != 58
            || PORT_ANIMEXT_GUARD_HEAVY_WALK != 59
            || PORT_ANIMEXT_GUARD_WORKBENCH != 60 || PORT_ANIMEXT_GUARD_LOCKER_OPEN != 61
            || PORT_ANIMEXT_GUARD_LOCKER_RUMMAGE != 62 || PORT_ANIMEXT_GUARD_COLD_CORNER != 63
            || PORT_ANIMEXT_GUARD_MAPTABLE != 64 || PORT_ANIMEXT_GUARD_BECKON != 65
            || PORT_ANIMEXT_GUARD_RADIO_EAR != 66 || PORT_ANIMEXT_GUARD_LIGHTER_GIVE != 67
            || PORT_ANIMEXT_GUARD_LIGHTER_TAKE != 68
            || PORT_ANIMEXT_GUARD_AIM_UP != 69 || PORT_ANIMEXT_GUARD_FLASHLIGHT_UP != 70
            || PORT_ANIMEXT_GUARD_LIMP != 71 || PORT_ANIMEXT_GUARD_SHOULDER_HOLD != 72
            || PORT_ANIMEXT_GUARD_RELOAD != 73 || PORT_ANIMEXT_GUARD_DUCK != 74
            || PORT_ANIMEXT_GUARD_HEAD_TURN != 75
            || PORT_ANIMEXT_GUARD_SMOKE_LEAN != 76)
            ok = 0;
        /* every general guard id is delivered (no reserved NULL ids left) */
        for (id = PORT_ANIMEXT_GUARD_FIRST; id < PORT_ANIMEXT_GUARD_FIRST + PORT_ANIMEXT_GUARD_COUNT; id++) {
            if (!portAnimExtIsGuardAnim(id)
                || !ram_anim_ok(portAnimExtAnim(id)))
                ok = 0;
            if (portAnimExtGuardIndex(id) < 0)
                idx_ok = 0;
            for (row = 0; row < 8; row++) {
                if (!anim_absent(&g_HitReactionTable[row], id))
                    ok = 0;
            }
        }
        if (ok && idx_ok
            && !portAnimExtIsGuardAnim(PORT_ANIMEXT_KNEE)
            && !portAnimExtIsGuardAnim(PORT_ANIMEXT_GOLDEN_HEADSHOT)
            && portAnimExtGuardIndex(PORT_ANIMEXT_KNEE) == -1
            && portAnimExtIsGuardAnim(PORT_ANIMEXT_GUARD_FIRST)
            && portAnimExtIsGuardAnim(PORT_ANIMEXT_GUARD_FIRST
                                      + PORT_ANIMEXT_GUARD_COUNT - 1)
            && !portAnimExtIsGuardAnim(PORT_ANIMEXT_GUARD_FIRST
                                       + PORT_ANIMEXT_GUARD_COUNT))
            pass("general guard anims have a getter API and are on no hit-part list");
        else
            fail("general guard anims have a getter API and are on no hit-part list");
    }

    /* LOCKER_OPEN door prop getter */
    {
        f32 a0 = portAnimExtLockerDoorAngle(PORT_ANIMEXT_GUARD_LOCKER_OPEN, 0.0f);
        f32 a1 = portAnimExtLockerDoorAngle(PORT_ANIMEXT_GUARD_LOCKER_OPEN, 38.0f);
        f32 ah = portAnimExtLockerDoorAngle(PORT_ANIMEXT_GUARD_LOCKER_OPEN, 38.5f);
        f32 a2 = portAnimExtLockerDoorAngle(PORT_ANIMEXT_GUARD_LOCKER_OPEN, 500.0f);
        f32 ar = portAnimExtLockerDoorAngle(PORT_ANIMEXT_GUARD_LOCKER_RUMMAGE, 3.0f);
        f32 ax = portAnimExtLockerDoorAngle(PORT_ANIMEXT_GUARD_WORKBENCH, 3.0f);
        /* v25fix locker refit: centidegree table, the hand's angle during the pull */
#define DOOR_ABSF(x) ((x) < 0.0f ? -(x) : (x))
        if (a0 == 0.0f && DOOR_ABSF(a1 - 28.06f) < 0.005f && DOOR_ABSF(ah - 29.655f) < 0.005f && DOOR_ABSF(a2 - 95.0f) < 0.001f
            && DOOR_ABSF(ar - 95.0f) < 0.001f && ax == 0.0f
            && portAnimExtLockerDoorAngle(PORT_ANIMEXT_GUARD_LOCKER_OPEN, 24.0f) == 0.0f
            && portAnimExtLockerDoorAngle(PORT_ANIMEXT_GUARD_LOCKER_OPEN, -4.0f) == 0.0f)
            pass("locker door angle getter: 0 (grip f24) -> 28.06 deg (release f38) -> 95, rummage 95, other ids 0");
        else
            fail("locker door angle getter: 0 (grip f24) -> 28.06 deg (release f38) -> 95, rummage 95, other ids 0");
#undef DOOR_ABSF
    }

    /* SMOKE_LEAN thermos origin getter */
    {
        f32 p0[3], p1[3], ph[3], pw[3], px[3];
        s32 ok;
        ok = portAnimExtThermosAttach(PORT_ANIMEXT_GUARD_SMOKE_LEAN, 0.0f, p0) == 1;
        ok &= portAnimExtThermosAttach(PORT_ANIMEXT_GUARD_SMOKE_LEAN, 236.0f, p1) == 1;
        ok &= portAnimExtThermosAttach(PORT_ANIMEXT_GUARD_SMOKE_LEAN, 255.5f, ph) == 1;
        ok &= portAnimExtThermosAttach(PORT_ANIMEXT_GUARD_SMOKE_LEAN, 256.0f, pw) == 1;
        ok &= portAnimExtThermosAttach(PORT_ANIMEXT_GUARD_SMOKE_IDLE, 10.0f, px) == 0;
        ok &= portAnimExtThermosAttach(PORT_ANIMEXT_GUARD_SMOKE_LEAN, 5.0f, NULL) == 1;
        /* rest: crate-top short-rounded pad-local origin; wrap equals f0 */
        if (ok
            && p0[0] == -164.0f && p0[1] == 816.0f && p0[2] == -613.0f
            && p1[0] == p0[0] && p1[1] == p0[1] && p1[2] == p0[2]
            && pw[0] == p0[0] && pw[1] == p0[1] && pw[2] == p0[2]
            && px[0] == 0.0f && px[1] == 0.0f && px[2] == 0.0f
            /* 255.5 blends last rest frame into f0, both rest */
            && ph[0] == p0[0] && ph[1] == p0[1] && ph[2] == p0[2])
            pass("thermos attach getter: rest origin on the crate, loop wrap, other ids 0");
        else
            fail("thermos attach getter: rest origin on the crate, loop wrap, other ids 0");
    }

    /* 007 Bond pick: a roll of 12/13/14 (after the 12 stock slots) yields extras. */
    {
        struct ModelAnimation *stock_anim =
            (struct ModelAnimation *)((s32)g_bondviewBondDeathAnimations[3]
                + (s32)&ptr_animation_table->data[0]);
        struct ModelAnimation *got = stock_anim;
        s32 flip = 1;
        s_rand = 12; /* 12 % 15 == 12 -> first extra */
        portAnimApplyBondDeath(&got, &flip);
        if (got == portAnimExtAnim(PORT_ANIMEXT_BOND_CLUTCH_KNEES) && flip == 1) {
            got = stock_anim;
            flip = 0;
            s_rand = 14;
            portAnimApplyBondDeath(&got, &flip);
            if (got == portAnimExtAnim(PORT_ANIMEXT_BOND_SIDE_SPIN) && flip == 0
                && portAnimBondDeathContains((s32)(intptr_t)portAnimExtAnim(PORT_ANIMEXT_BOND_WALL_SLIDE)))
                pass("007 Bond death callback can pick extras and keeps the stock flip");
            else
                fail("007 Bond death callback can pick extras and keeps the stock flip");
        } else
            fail("007 Bond death callback can pick extras and keeps the stock flip");
    }

    /* Golden Gun headshot: only 007 + golden weapon + HIT_HEAD. */
    {
        static ChrRecord chr;
        static PropRecord prop;
        static unsigned char stan_dummy[32];
        s32 hv = 1;
        unsigned char *cp;
        s32 i;
        cp = (unsigned char *)&chr;
        for (i = 0; i < (int)sizeof chr; i++)
            cp[i] = 0;
        cp = (unsigned char *)&prop;
        for (i = 0; i < (int)sizeof prop; i++)
            cp[i] = 0;
        prop.stan = (StandTile *)stan_dummy;
        chr.prop = &prop;
        chr.model = NULL;
        chr.chrheight = 180.0f;
        s_fx_puffs = s_fx_stains = s_fx_parts = s_die_merge = 0;
        /* v17.1 integration: no model -> 0 (the stock death runs), no flag */
        if (portAnimGoldenHeadshot(&chr, ITEM_GOLDENGUN, HIT_HEAD) == 0 && !portAnimGoldenIsActive(&chr))
            pass("golden headshot without a model falls back to the stock death (returns 0, no flag)");
        else
            fail("golden headshot without a model falls back to the stock death (returns 0, no flag)");
        { static Model gmodel; chr.model = &gmodel; }   /* model without an obj: anim set, no neck matrix */
        if (portAnimGoldenHeadshot(&chr, ITEM_WPPK, HIT_HEAD) == 0
            && portAnimGoldenHeadshot(&chr, ITEM_GOLDENGUN, HIT_CHEST) == 0
            && portAnimGoldenHeadshot(&chr, ITEM_GOLDENGUN, HIT_HEAD) == 1
            && portAnimGoldenHeadshot(&chr, ITEM_GOLDWPPK, HIT_HEAD) == 1
            && chr.actiontype == ACT_DIE
            && s_fx_puffs == 0 && s_fx_stains == 0 && s_fx_parts == 0
            && portAnimGoldenS3GibCount() == 0
            && portAnimGoldenS3PoolCount() == 0)
        {
            portAnimChrTickDecap(&chr, &hv);
            if (hv == 0) {
                s32 t;
                for (t = 0; t < 80; t++)
                    portAnimChrTick(&chr); /* v25: spurted every 5 ticks up to 75 */
                if (portAnimGoldenS3GibCount() == 0 && portAnimGoldenS3PoolCount() == 0
                    && s_fx_puffs == 0 && s_fx_stains == 0)
                    pass("v25.1 golden headshot: flag set, head hidden, clean cut (no puffs, stain, gibs, pool or spurts)");
                else
                    fail("v25.1 golden headshot: flag set, head hidden, clean cut (no puffs, stain, gibs, pool or spurts)");
            } else
                fail("v25.1 golden headshot: flag set, head hidden, clean cut (no puffs, stain, gibs, pool or spurts)");
        } else
            fail("v25.1 golden headshot: flag set, head hidden, clean cut (no puffs, stain, gibs, pool or spurts)");
        {
            static Model other;
            if (portAnimGoldenModelHeadless(chr.model) && !portAnimGoldenModelHeadless(&other)
                && !portAnimGoldenModelHeadless(NULL))
                pass("v25.2 render hook hides the head model of the golden-killed chr only");
            else
                fail("v25.2 render hook hides the head model of the golden-killed chr only");
        }
        {   /* v26.1: the reworked golden anim (anim v25fix D, natural fall onto the back): the head stays hidden
             * through its whole length and after the corpse is ACT_DEAD */
            ModelAnimation *ga = portAnimExtAnim(PORT_ANIMEXT_GOLDEN_HEADSHOT);
            s32 t, ok = ga != NULL && ga->unk04 > 0 && portAnimGoldenModelHeadless(chr.model);
            s32 len = ga ? (s32)(ga->unk04 / 0.5f) + 60 : 0;
            for (t = 0; t < len && ok; t++) { portAnimChrTick(&chr); ok = portAnimGoldenModelHeadless(chr.model); }
            if (ok) { chr.actiontype = ACT_DEAD; for (t = 0; t < 60 && ok; t++) { portAnimChrTick(&chr); ok = portAnimGoldenModelHeadless(chr.model); } chr.actiontype = ACT_DIE; }
            if (ok) pass("v26.1 reworked golden anim: head model hidden for its whole length and as a corpse");
            else fail("v26.1 reworked golden anim: head model hidden for its whole length and as a corpse");
        }
        if (portAnimGoldenS3StumpIsClean())
            pass("v25.1 stump is drawn without blood colours");
        else
            fail("v25.1 stump is drawn without blood colours");

        {
            Vtx sample[4];
            Gfx *same = (Gfx *)(intptr_t)0x1234;
            s32 k;
            for (k = 0; k < 4; k++) {
                sample[k].v.cn[0] = 180;
                sample[k].v.cn[1] = 180;
                sample[k].v.cn[2] = 180;
                sample[k].v.cn[3] = 0xdc;
            }
            portAnimGoldenTintVerts(sample, 4);
            if (portAnimGoldenIsActive(&chr)
                && portAnimGoldenRenderStump(NULL, same) == same
                && portAnimGoldenRenderStump(&chr, same) == same /* model without obj: no neck matrix, no draw */
                && sample[0].v.cn[0] > sample[0].v.cn[1]
                && sample[0].v.cn[0] > sample[0].v.cn[2]
                && sample[0].v.cn[3] == 0xdc
                && port_golden_stump_vtx_count > 0
                && port_golden_stump_opa_tri_count > 0)
                pass("stage-2 stump mesh is present; tint is red; render is a no-op without a neck matrix");
            else
                fail("stage-2 stump mesh is present; tint is red; render is a no-op without a neck matrix");
        }

        /* v17.1 integration: a reused slot (chr alive again) keeps its head */
        {
            s32 hv2 = 1;
            chr.actiontype = ACT_STAND;
            portAnimChrTickDecap(&chr, &hv2);
            if (hv2 == 1 && !portAnimGoldenIsActive(&chr) && !portAnimGoldenModelHeadless(chr.model))
                pass("golden flag is dropped when the chr slot is alive again (slot reuse keeps the head)");
            else
                fail("golden flag is dropped when the chr slot is alive again (slot reuse keeps the head)");
            /* v25.1: a golden headshot leaves nothing in the world pass */
            {
                Gfx wbuf[64];
                Gfx *wend = portAnimGoldenRenderWorldFx(wbuf);
                if (portAnimGoldenS3GibCount() == 0 && portAnimGoldenS3PoolCount() == 0 && wend == wbuf)
                    pass("v25.1 no gibs / blood pool after a golden headshot, world pass draws nothing");
                else
                    fail("v25.1 no gibs / blood pool after a golden headshot, world pass draws nothing");
            }
        }

        /* Stump/world restore: foggy levels keep 2-cycle+fog; fogless do not. */
        {
            s32 fog, cyc, ok;
            g_FogSkyIsEnabled = 1;
            portAnimGoldenPriorMode(&fog, &cyc);
            ok = (fog == 1 && cyc == 1);
            g_FogSkyIsEnabled = 0;
            portAnimGoldenPriorMode(&fog, &cyc);
            ok = ok && (fog == 0 && cyc == 0);
            g_FogSkyIsEnabled = 1;
            if (ok)
                pass("stump restore uses 2-cycle+fog only when the level fog flag is on");
            else
                fail("stump restore uses 2-cycle+fog only when the level fog flag is on");
        }

        /* Golden anim always blends; flag1 is respected like the stock path. */
        {
            s32 merge_argh, merge_plain;
            s_die_merge_flag = -1;
            chr.actiontype = ACT_ARGH;
            chr.act_argh.unk30 = g_GlobalTimer;
            if (!portAnimGoldenHeadshot(&chr, ITEM_GOLDENGUN, HIT_HEAD))
                fail("golden anim always blends and respects flag1 like the stock death path");
            else {
                merge_argh = s_die_merge_flag;
                s_die_merge_flag = -1;
                chr.actiontype = ACT_STAND;
                if (!portAnimGoldenHeadshot(&chr, ITEM_GOLDENGUN, HIT_HEAD))
                    fail("golden anim always blends and respects flag1 like the stock death path");
                else {
                    merge_plain = s_die_merge_flag;
                    if (merge_argh == 0 && merge_plain == 1)
                        pass("golden anim always blends and respects flag1 like the stock death path");
                    else
                        fail("golden anim always blends and respects flag1 like the stock death path");
                }
            }
        }

        /* Stage 3: generated blood texture, gibs fall / bounce / settle
         * and stay (no 220/280 fade). Private RNG; oldest recycled at cap. */
        {
            f32 y0 = 9999.0f, y1 = 9999.0f;
            s32 settled = 0, alpha = 0, k, t, any, fallen, settled_n, stayed, recap, priv;
            u16 acc;
            u32 r0, r1;
            portAnimGoldenS3Reset();
            portAnimGoldenBloodEnsure();
            portAnimGoldenGibEnsure();
            acc = 0;
            for (k = 0; k < 32 * 32; k++)
                acc = (u16)(acc | port_golden_blood_tex[k]);
            r0 = randomGetNext();
            portAnimGoldenS3SpawnAt(0.0f, 200.0f, 0.0f, 0.0f, 1);
            r1 = randomGetNext();
            priv = (r1 == r0 + 1);
            any = 0;
            for (k = 0; k < 24; k++) {
                f32 y;
                if (portAnimGoldenS3GibState(k, &y, &settled, &alpha)) {
                    if (!any || y > y0)
                        y0 = y;
                    any = 1;
                }
            }
            for (t = 0; t < 90; t++)
                portAnimGoldenS3Tick();
            fallen = 0;
            settled_n = 0;
            for (k = 0; k < 24; k++) {
                f32 y;
                if (portAnimGoldenS3GibState(k, &y, &settled, &alpha)) {
                    if (y + 8.0f < y0)
                        fallen = 1;
                    if (y < 8.0f)
                        fallen = 1;
                    if (settled)
                        settled_n = 1;
                    y1 = y;
                }
            }
            for (t = 0; t < 400; t++)
                portAnimGoldenS3Tick();
            stayed = (portAnimGoldenS3GibCount() > 0
                      && portAnimGoldenS3PoolCount() >= 1);
            for (k = 0; k < 24; k++) {
                f32 y;
                if (portAnimGoldenS3GibState(k, &y, &settled, &alpha) && alpha < 200)
                    stayed = 0;
            }
            /* Overflow the cap: count stays at 24, oldest recycled. */
            recap = 1;
            for (k = 0; k < 6; k++)
                portAnimGoldenS3SpawnAt(10.0f * (f32)k, 200.0f, 0.0f, 0.0f, 1);
            if (portAnimGoldenS3GibCount() != 24)
                recap = 0;
            if (acc != 0
                && port_golden_stump_cut_tri_count > 0
                && any && y0 > 80.0f
                && fallen && settled_n
                && stayed && recap && priv)
                pass("stage-3 blood texture is present; gibs fall, bounce, settle and stay");
            else
                fail("stage-3 blood texture is present; gibs fall, bounce, settle and stay");
            /* Stage load (Sync) clears the world particles. */
            {
                s32 before = portAnimGoldenS3GibCount();
                portAnimExtSync();
                if (before > 0 && portAnimGoldenS3GibCount() == 0
                    && portAnimGoldenS3PoolCount() == 0)
                    pass("stage load clears gibs and blood pools");
                else
                    fail("stage load clears gibs and blood pools");
            }
        }
    }

    /* v25 B: gibs and pool on the real floor (chr->ground, not prop.y),
     * the pool waits while the body dies and then spreads to <= 44, gibs
     * bounce off stan walls. */
    {
        static ChrRecord vc;
        static PropRecord vp;
        static unsigned char vstan[32];
        static Model vm;
        s32 k, t, n = 0, floor_ok = 1, pool_wait = 0, pool_wait2 = 0, pool_grow = 0;
        s32 walls = 0, inside = 1, settled_all = 1, w, settled, alpha, a1, wt;
        f32 x, z, fy, r1 = 0.0f, px, py, pz, gy;

        zero_mem(&vc, sizeof vc);
        zero_mem(&vp, sizeof vp);
        vp.stan = (StandTile *)vstan;
        vp.pos.x = 50.0f;
        vp.pos.y = 95.0f;      /* floor 10 + pelvis */
        vp.pos.z = 0.0f;
        vc.prop = &vp;
        vc.model = &vm;
        vc.chrheight = 180.0f;
        vc.ground = 10.0f;
        s_stan_floor = 10.0f;
        s_stan_wall_x = 60.0f;
        s_stan_step_z = 100.0f;
        s_stan_walks = 0;
        s_difficulty = DIFFICULTY_007;
        s_players = 1;
        portAnimExtSync();
        portAnimGoldenS3Reset();
        /* v25.1: the headshot itself no longer spawns gibs / a pool; the
         * retained stage-3 module is driven directly (S3Burst) below. */
        if (portAnimGoldenHeadshot(&vc, ITEM_GOLDENGUN, HIT_HEAD) == 1 && vc.actiontype == ACT_DIE
            && portAnimGoldenS3GibCount() == 0 && portAnimGoldenS3PoolCount() == 0) {
            portAnimGoldenS3Burst(&vc, 1);
            for (k = 0; k < 64; k++) {
                if (portAnimGoldenS3GibInfo(k, &x, &z, &fy, &w)) {
                    n++;
                    if (!(fy == 10.0f || fy == 50.0f))
                        floor_ok = 0;
                }
            }
            if (portAnimGoldenS3PoolState(0, &px, &py, &pz, &r1, &alpha, &wt))
                pool_wait = wt == 1 && alpha == 0 && py == 10.0f;
            for (t = 0; t < 30; t++)
                portAnimGoldenS3Tick();
            if (portAnimGoldenS3PoolState(0, NULL, NULL, NULL, NULL, &alpha, &wt))
                pool_wait2 = wt == 1 && alpha == 0;
            vc.actiontype = ACT_DEAD;
            for (t = 0; t < 12; t++)
                portAnimGoldenS3Tick();
            portAnimGoldenS3PoolState(0, NULL, NULL, NULL, NULL, &a1, &wt);
            for (t = 0; t < 400; t++)
                portAnimGoldenS3Tick();
            if (portAnimGoldenS3PoolState(0, NULL, &py, NULL, &r1, &alpha, &wt))
                pool_grow = wt == 0 && a1 > 0 && a1 < 190 && alpha == 190
                    && r1 > 40.0f && r1 <= 44.0f && py == 10.0f;
            for (k = 0; k < 64; k++) {
                if (portAnimGoldenS3GibInfo(k, &x, &z, &fy, &w)) {
                    walls += w;
                    if (x > 60.0f)
                        inside = 0;
                    if (portAnimGoldenS3GibState(k, &gy, &settled, &alpha) && !settled)
                        settled_all = 0;
                }
            }
        }
        printf("  v25 gibs %d floor_ok %d pool wait %d/%d grow %d r %.1f walls %d inside %d settled %d walks %d\n",
               n, floor_ok, pool_wait, pool_wait2, pool_grow, r1, walls, inside, settled_all, s_stan_walks);
        if (n >= 10 && floor_ok)
            pass("v25 golden gibs start on chr->ground / the stan floor, not at prop height");
        else
            fail("v25 golden gibs start on chr->ground / the stan floor, not at prop height");
        if (pool_wait && pool_wait2 && pool_grow)
            pass("v25 golden pool hidden while the body dies, then fades in and spreads to <= 44");
        else
            fail("v25 golden pool hidden while the body dies, then fades in and spreads to <= 44");
        if (walls > 0 && inside && settled_all && s_stan_walks > 0)
            pass("v25 golden gibs bounce off stan walls and come to rest");
        else
            fail("v25 golden gibs bounce off stan walls and come to rest");
        s_stan_floor = 0.0f;
        s_stan_wall_x = 1.0e9f;
        s_stan_step_z = 1.0e9f;
        portAnimGoldenS3Reset();
        portAnimExtSync();
    }

    /* A second Sync must not append twice. */
    portAnimExtSync();
    ids[0] = PORT_ANIMEXT_KNEE;
    ids[1] = PORT_ANIMEXT_FACEPLANT;
    ids[2] = PORT_ANIMEXT_LEG_KICK;
    ids[3] = PORT_ANIMEXT_SIT_DOWN;
    ids[4] = PORT_ANIMEXT_KNEE_STRUGGLE;
    flips[0] = 0;
    flips[1] = 0;
    flips[2] = 0;
    flips[3] = 0;
    flips[4] = 0;
    if (g_HitReactionTable[1].deathAnimCount == 9
        && g_HitReactionTable[3].deathAnimCount == 9
        && g_HitReactionTable[4].deathAnimCount == 6
        && g_HitReactionTable[5].deathAnimCount == 7
        && g_HitReactionTable[6].deathAnimCount == 4
        && copy_extras_ok(&g_HitReactionTable[1], s_stock_left_leg, 4, ids, flips, 5)
        && stock_intact()
        && expl_groups_appended()
        && expl_stock_intact())
        pass("second Sync does not append a second copy of any extra");
    else
        fail("second Sync does not append a second copy of any extra");

    /* v25 kill switch on 007: off = stock lists / groups and no golden
     * kill; on again = the extras come back. */
    {
        static ChrRecord kc;
        static PropRecord kp;
        static Model km;
        s32 off_ok, on_ok;
        zero_mem(&kc, sizeof kc);
        zero_mem(&kp, sizeof kp);
        kc.prop = &kp;
        kc.model = &km;
        kc.chrheight = 180.0f;
        s_difficulty = DIFFICULTY_007;
        portAnimExtSync();
        portAnimExtSetEnabled(0);
        off_ok = lists_are_stock() && stock_intact() && expl_groups_are_stock()
            && portAnimGoldenHeadshot(&kc, ITEM_GOLDENGUN, HIT_HEAD) == 0
            && portAnimGoldenS3GibCount() == 0 && portAnimGoldenS3PoolCount() == 0;
        portAnimExtSetEnabled(1);
        on_ok = g_HitReactionTable[1].deathAnimCount == 9 && stock_intact() && expl_groups_appended();
        if (off_ok && on_ok)
            pass("kill switch off on 007: stock lists, groups, no golden kill; on: extras back");
        else
            fail("kill switch off on 007: stock lists, groups, no golden kill; on: extras back");
    }

    s_difficulty = DIFFICULTY_AGENT;
    portAnimExtSync();
    if (lists_are_stock() && stock_intact() && expl_groups_are_stock()
        && expl_stock_intact() && death_neck_intact()
        && chrlvExplosionDamage(NULL, NULL, 0.0f, STOCK_EXPL_N) == 0
        && portAnimChokeDeathAnim()
            == (ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_death_neck]
        && portAnimChokeDeathThud1() == 87.0f
        && portAnimChokeDeathThud2() == 203.0f)
        pass("leaving 007 restores the stock death list pointers");
    else
        fail("leaving 007 restores the stock death list pointers");

    /* Off 007 the Bond/golden callbacks are no-ops / stock-exact. */
    {
        struct ModelAnimation *stock_anim =
            (struct ModelAnimation *)((s32)g_bondviewBondDeathAnimations[3]
                + (s32)&ptr_animation_table->data[0]);
        struct ModelAnimation *got = stock_anim;
        s32 flip = 1;
        s32 body_anim = 0;
        f32 angle = 0.0f;
        s32 hv = 1;
        static ChrRecord chr;
        unsigned char *cp;
        s32 i;
        s_rand = 7;
        portAnimApplyBondDeath(&got, &flip);
        s_rand = 7;
        portAnimPickBondBodyDeath(&body_anim, &angle);
        cp = (unsigned char *)&chr;
        for (i = 0; i < (int)sizeof chr; i++)
            cp[i] = 0;
        if (got == stock_anim && flip == 1
            && body_anim == (g_bondviewBondDeathAnimations[7 % 12] + ((s32)ptr_animation_table))
            && angle == 0.5f
            && portAnimBondDeathContains((s32)(intptr_t)portAnimExtAnim(PORT_ANIMEXT_BOND_CLUTCH_KNEES)) == 0
            && portAnimGoldenHeadshot(&chr, ITEM_GOLDENGUN, HIT_HEAD) == 0
            && portAnimGoldenIsActive(&chr) == 0)
        {
            portAnimChrTickDecap(&chr, &hv);
            if (hv == 1)
                pass("off 007 Bond/golden callbacks are stock-exact no-ops");
            else
                fail("off 007 Bond/golden callbacks are stock-exact no-ops");
        } else
            fail("off 007 Bond/golden callbacks are stock-exact no-ops");
    }

    /* v21: multiplayer after a 007 mission (the difficulty stays 007): stock */
    {
        struct ModelAnimation *stock_anim =
            (struct ModelAnimation *)((s32)g_bondviewBondDeathAnimations[3]
                + (s32)&ptr_animation_table->data[0]);
        struct ModelAnimation *got = stock_anim;
        s32 flip = 1, body_anim = 0, i;
        f32 angle = 0.0f;
        static ChrRecord chr2;
        unsigned char *cp = (unsigned char *)&chr2;
        for (i = 0; i < (int)sizeof chr2; i++)
            cp[i] = 0;
        s_difficulty = DIFFICULTY_007;
        s_players = 2;
        portAnimExtSync();
        s_rand = 7;
        portAnimApplyBondDeath(&got, &flip);
        s_rand = 7;
        portAnimPickBondBodyDeath(&body_anim, &angle);
        if (lists_are_stock() && stock_intact() && expl_groups_are_stock()
            && portAnimChokeDeathAnim()
                == (ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_death_neck]
            && got == stock_anim && flip == 1
            && body_anim == (g_bondviewBondDeathAnimations[7 % 12] + ((s32)ptr_animation_table))
            && portAnimGoldenHeadshot(&chr2, ITEM_GOLDENGUN, HIT_HEAD) == 0)
            pass("007 with 2 players (MP after a 007 mission): stock lists, deaths and golden kills");
        else
            fail("007 with 2 players (MP after a 007 mission): stock lists, deaths and golden kills");
        s_players = 1;
        portAnimExtSync();
        if (g_HitReactionTable[1].deathAnimCount == 9)
            pass("back to 007 solo: extras again");
        else
            fail("back to 007 solo: extras again");
        s_difficulty = DIFFICULTY_AGENT;
        portAnimExtSync();
    }

    if (g_fail) {
        printf("FAIL test_animext (%d)\n", g_fail);
        return 1;
    }
    printf("PASS test_animext\n");
    return 0;
}
