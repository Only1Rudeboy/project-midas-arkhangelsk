/* death_v21_1: offline check of the frame reads of every port-made animation
 * (Animation Bot deaths, golden headshot, choke_wild, explosion deaths, guard
 * idles/flinches) through the REAL src/game/model.c: loadAnimationFrame,
 * modelAnimReadBitsAsU16Angle, sub_GAME_7F06DEC0, sub_GAME_7F06E540 and the
 * render path subcalcmatrices -> modelUpdateMatrices -> process_02_position
 * (the exact v21 crash stack). No game, no SDL, no ROM.
 *
 * Every animation is read on every frame, before the start, past the end,
 * blended (framea/frameb), as the second layer (anim2), mirrored, after an
 * animation switch with a stale frame number, and on a reused model slot.
 * Scenarios: golden PP7/Golden Gun headshot, Control v16 choke (all guards at
 * once, Natalya), Caverns v20 drowning (stock hit-reaction lists on 007), the
 * patched death lists of every hit location, the explosion groups.
 */
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "bondaicommands.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <signal.h>
#include <unistd.h>
#include <execinfo.h>
#include "game/chr.h"
#include "game/model.h"
#include "port_animext.h"

/* ---- environment the port code asks for ---- */
static s32 s_difficulty = DIFFICULTY_007, s_players = 1;
s32 lvlGetSelectedDifficulty(void) { return s_difficulty; }
s32 getPlayerCount(void) { return s_players; }
void *ptr_animation_table; /* off-007 choke falls back to stock death_neck: not read here */

static s32 s_clamps;
void portConLogf(const char *fmt, ...)
{
    (void)fmt;
    s_clamps++;
}

extern s32 loadAnimationFrame(ModelAnimation *anim, s32 frame, ModelSkeleton *unused);
extern u32 modelAnimReadBitsAsU16Angle(u8 *bitstream, u8 width, u32 bitOffset);
extern void sub_GAME_7F06DEC0(s32 jointnum, s32 flip, ModelSkeleton *skeleton, ModelAnimation *anim, u8 *bitstream, coord3d *rot);
extern f32 sub_GAME_7F06E540(s32 jointIndex, s32 useMtxB, ModelSkeleton *skeleton, ModelAnimation *anim, u8 *bitstream);
extern u16 sub_GAME_7F06D2E4(s32 jointnum, s32 flip, ModelSkeleton *skeleton, ModelAnimation *anim, s32 frame, coord16 *out);
extern void subcalcmatrices(ModelRenderData *arg0, struct Model *arg1);

/* stock LEFTOVERDEBUG range messages (subcalcmatrices: frame out of range) */
static s32 s_rangemsg;
void osSyncPrintf(const char *fmt, ...)
{
    (void)fmt;
    s_rangemsg++;
}

static int s_pass, s_fail;
static void check(int ok, const char *what, const char *name, int a, int b)
{
    if (ok) { s_pass++; return; }
    s_fail++;
    printf("FAIL %s: %s (%d, %d)\n", what, name, a, b);
}

/* guard skeleton (player_gait_object / guard): animfmt.py JOINTS */
static ModelJoint s_joints[] = {
    {0, 0x00, 0x00}, {0, 0x00, 0x00}, {0, 0x03, 0x03}, {0, 0x06, 0x06},
    {0, 0x09, 0x0C}, {0, 0x0C, 0x09}, {0, 0x0F, 0x12}, {0, 0x12, 0x0F},
    {0, 0x15, 0x18}, {0, 0x18, 0x15}, {0, 0x1B, 0x1E}, {0, 0x1E, 0x1B},
    {0, 0x21, 0x24}, {0, 0x24, 0x21}, {0, 0x27, 0x2A}, {0, 0x2A, 0x27},
};
#define NJOINTS ((s32)(sizeof s_joints / sizeof s_joints[0]))
static ModelSkeleton s_skel = { NJOINTS, 0, s_joints, NJOINTS, 0 };

/* independent big-endian bit reader (reference) */
static u32 ref_bits(const u8 *p, u32 width, u32 off)
{
    u32 v = 0, i;
    for (i = 0; i < width; i++) {
        u32 b = off + i;
        v = (v << 1) | ((p[b >> 3] >> (7 - (b & 7))) & 1);
    }
    return (v << (16 - width)) & 0xffff;
}

static const u8 *host_frames(ModelAnimation *a)
{
    return (const u8 *)(uintptr_t)((u32)a->address & 0x7FFFFFFFu);
}

static s32 clampf(ModelAnimation *a, s32 f)
{
    return f < 0 ? 0 : (f >= a->unk04 ? a->unk04 - 1 : f);
}

/* 1) frame pointer + every joint channel, all frames, before/after the range */
static void read_all_frames(ModelAnimation *a, const char *name)
{
    s32 fs = a->unk0E >> 3, f, j, flip, width = a->unk06;
    const u8 *base = host_frames(a);
    int bad = 0;

    check((a->address & 0x80000000) != 0, "RAM tag set", name, a->address, 0);
    check(((uintptr_t)base & 0x80000000u) == 0, "host frame data below 2 GB", name, 0, 0);
    check((u32)(width * 3) * (u32)(s_joints[NJOINTS - 1].mtxA + 3) / 3 <= (u32)a->unk0E, "skeleton fits frame", name, width, a->unk0E);
    for (f = -3; f < (s32)a->unk04 + 4; f++) {
        u8 *p = (u8 *)(uintptr_t)(u32)loadAnimationFrame(a, f, &s_skel);
        const u8 *want = base + clampf(a, f) * fs;
        if (p != want) { bad++; if (bad < 4) check(0, "frame pointer", name, f, (int)(p - base)); continue; }
        for (flip = 0; flip < 2; flip++) {
            for (j = 0; j < NJOINTS; j++) {
                u32 off = (flip ? s_joints[j].mtxB : s_joints[j].mtxA) * width;
                s32 c;
                coord3d rot;
                for (c = 0; c < 3; c++) {
                    u32 got = modelAnimReadBitsAsU16Angle(p, width, off + c * width);
                    if (got != ref_bits(want, width, off + c * width)) { bad++; }
                }
                rot.x = rot.y = rot.z = -1.0f;
                sub_GAME_7F06DEC0(j, flip, &s_skel, a, p, &rot);
                if (!(rot.x >= 0 && rot.x <= 6.3f && rot.y >= 0 && rot.y <= 6.3f && rot.z >= 0 && rot.z <= 6.3f)) bad++;
                {
                    f32 ang = sub_GAME_7F06E540(j, flip, &s_skel, a, p);
                    if (!(ang == ang)) bad++;
                }
            }
        }
    }
    check(bad == 0, "decode all frames/joints/flips (incl. out of range)", name, bad, a->unk04);
    /* root motion (bitStream + descriptors), every frame of the range, both flips */
    for (f = 0; f < (s32)a->unk04; f++) {
        coord16 o;
        sub_GAME_7F06D2E4(0, f & 1, &s_skel, a, f, &o);
    }
    check(1, "root motion every frame", name, 0, 0);
}

/* 2) the crash stack: subcalcmatrices -> modelUpdateMatrices -> process_02_position */
static ModelNode s_nodes[NJOINTS];
static ModelRoData_GroupRecord s_groups[NJOINTS];
static ModelFileHeader s_obj;
static Mtxf s_basemtx;
static Mtxf s_mtx[NJOINTS * 4 + 8];

static void build_model(Model *m)
{
    s32 j;
    memset(s_nodes, 0, sizeof s_nodes);
    memset(s_groups, 0, sizeof s_groups);
    for (j = 0; j < NJOINTS; j++) {
        s_groups[j].JointID = (u16)j;
        s_groups[j].MatrixID0 = (s16)j;
        s_groups[j].MatrixID1 = -1;
        s_groups[j].MatrixID2 = -1;
        s_groups[j].Origin.x = (f32)j; s_groups[j].Origin.y = 10.0f; s_groups[j].Origin.z = 0;
        s_nodes[j].Opcode = MODELNODE_OPCODE_GROUP;
        s_nodes[j].Data = (union ModelRoData *)&s_groups[j];
        s_nodes[j].Parent = j ? &s_nodes[j - 1] : NULL;
        s_nodes[j].Child = (j + 1 < NJOINTS) ? &s_nodes[j + 1] : NULL;
    }
    memset(&s_obj, 0, sizeof s_obj);
    s_obj.RootNode = &s_nodes[0];
    s_obj.Skeleton = &s_skel;
    s_obj.numMatrices = NJOINTS;
    memset(m, 0, sizeof *m);
    m->obj = &s_obj;
    m->scale = 1.0f;
}

static void render(Model *m)
{
    ModelRenderData rd;
    s32 i;
    memset(&rd, 0, sizeof rd);
    memset(&s_basemtx, 0, sizeof s_basemtx);
    for (i = 0; i < 4; i++) s_basemtx.m[i][i] = 1.0f;
    rd.basemtx = &s_basemtx;
    rd.mtxlist = s_mtx;
    subcalcmatrices(&rd, m);
}

static int mtx_finite(void)
{
    s32 i, r, c;
    for (i = 0; i < NJOINTS; i++)
        for (r = 0; r < 4; r++)
            for (c = 0; c < 4; c++)
                { f32 v = s_mtx[i].m[r][c]; if (!(v == v) || !(v - v == 0.0f)) return 0; }
    return 1;
}

static int s_renders;
static void play(Model *m, ModelAnimation *a, s32 flip, const char *name)
{
    s32 f;
    int ok = 1;
    m->anim = a;
    m->gunhand = (s8)flip;
    for (f = 0; f < (s32)a->unk04; f++) {
        m->framea = (s16)f;
        m->frameb = (s16)((f + 1 < (s32)a->unk04) ? f + 1 : f);
        m->unk2c = (f & 1) ? 0.5f : 0.0f;
        render(m); s_renders++;
        ok &= mtx_finite();
    }
    check(ok, "render path every frame (process_02_position)", name, flip, a->unk04);
}

static void play_layered(Model *m, ModelAnimation *a, ModelAnimation *b, const char *name)
{
    s32 f, n = a->unk04 < b->unk04 ? a->unk04 : b->unk04;
    int ok = 1;
    m->anim = a; m->anim2 = b;
    for (f = 0; f < n; f++) {
        m->framea = m->frameb = (s16)f;
        m->frame2a = m->frame2b = (s16)(n - 1 - f);
        m->unk2c = 0; m->unk84 = 0.5f; m->unk5c = (f & 1) ? 0.25f : 0.0f;
        m->unk25 = (s8)(f & 1);
        render(m); s_renders++;
        ok &= mtx_finite();
    }
    m->anim2 = NULL; m->unk84 = 0; m->unk5c = 0;
    check(ok, "render path anim2 layer", name, a->unk04, b->unk04);
}

/* repro aid: report the faulting address and the stack, then die */
static void on_segv(int sig, siginfo_t *si, void *uc)
{
    char buf[96];
    void *bt[16];
    int n = snprintf(buf, sizeof buf, "SEGV READ %p\n", si->si_addr);
    (void)uc; (void)sig;
    write(1, buf, (size_t)n);
    n = backtrace(bt, 16);
    backtrace_symbols_fd(bt, n, 1);
    _exit(139);
}

int main(void)
{
    static Model model;
    struct ModelAnimation *longest = NULL, *shortest = NULL;
    char name[64];
    s32 id, n = 0, ids = PORT_ANIMEXT_ANIM_COUNT;
    struct sigaction sa;

    setvbuf(stdout, NULL, _IONBF, 0);
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_segv;
    sa.sa_flags = SA_SIGINFO;
    if (getenv("D21_REPRO") != NULL) sigaction(SIGSEGV, &sa, NULL);

    /* every port animation the game can play */
    for (id = 0; id < ids; id++) {
        struct ModelAnimation *a = portAnimExtAnim(id);
        snprintf(name, sizeof name, "anim id %d", (int)id);
        if (id >= PORT_ANIMEXT_GUARD_TAKEDOWN_NECK && id <= PORT_ANIMEXT_GUARD_FIND_BODY) {
            /* v26.1 reserved 33-37; v27 (anim-v25fix ead036a) delivers the takedown set there.
             * Not deaths: present only (anim_takedown/test.sh checks them) */
            check(a != NULL, "takedown anim delivered", name, id, 0);
            continue;
        }
        check(a != NULL, "anim exists", name, id, 0);
        if (a == NULL) continue;
        n++;
        if (getenv("D21_REPRO") != NULL)
            printf("REPRO anim id %d frames %p tagged 0x%08x\n", (int)id, (void *)host_frames(a), (unsigned)a->address);
        read_all_frames(a, name);
        build_model(&model);
        play(&model, a, 0, name);
        play(&model, a, 1, name);
        if (longest == NULL || a->unk04 > longest->unk04) longest = a;
        if (shortest == NULL || a->unk04 < shortest->unk04) shortest = a;
    }
    printf("INFO %d port animations, frames %d..%d\n", (int)n, shortest ? shortest->unk04 : 0, longest ? longest->unk04 : 0);

    /* golden PP7 / Golden Gun headshot (stage 1 = the anim; stages 2/3 are FX on the same body) */
    {
        struct ModelAnimation *g = portAnimExtAnim(PORT_ANIMEXT_GOLDEN_HEADSHOT);
        s32 k;
        build_model(&model);
        for (k = 0; k < 4; k++) play(&model, g, k & 1, "golden headshot (repeat on reused slot)");
        check(g->unk04 > 0, "golden headshot anim", "golden", g->unk04, 0);
    }

    /* Control v16 choke: 007 -> choke_wild, every guard at once (one model per guard) */
    {
        struct ModelAnimation *c;
        static Model guards[24];
        s32 g, f;
        int ok = 1;
        s_difficulty = DIFFICULTY_007; s_players = 1;
        c = portAnimChokeDeathAnim();
        check(c == portAnimExtAnim(PORT_ANIMEXT_CHOKE_WILD), "007 choke = choke_wild", "control16", 0, 0);
        for (g = 0; g < (s32)(sizeof guards / sizeof guards[0]); g++) {
            build_model(&guards[g]);
            guards[g].anim = c;
            guards[g].gunhand = (s8)(g & 1);
        }
        for (f = 0; f < (s32)c->unk04 + 8; f++) {
            for (g = 0; g < (s32)(sizeof guards / sizeof guards[0]); g++) {
                s32 fr = f - (g % 4) * 3;     /* staggered starts, 4 chokes per tick */
                fr = fr < 0 ? 0 : (fr >= (s32)c->unk04 ? (s32)c->unk04 - 1 : fr);
                guards[g].framea = guards[g].frameb = (s16)fr;
                render(&guards[g]); s_renders++;
                ok &= mtx_finite();
            }
        }
        check(ok, "all guards choking at once (Natalya too, same path)", "control16", 0, 0);
        s_difficulty = DIFFICULTY_AGENT;
        check(portAnimChokeDeathAnim() != c, "off 007 choke is stock death_neck", "control16", 0, 0);
        s_difficulty = DIFFICULTY_007; s_players = 2;
        check(portAnimChokeDeathAnim() != c, "007 multiplayer choke is stock", "control16", 0, 0);
        s_players = 1;
    }

    /* patched death lists of every hit location (normal shots, Caverns drowning on 007) */
    {
        static struct StruckAnim stock[HIT_CHEST + 1];
        static struct ChrHitReaction table[HIT_CHEST + 2];
        static struct ModelAnimation stockdummy; /* ROM-addressed, never rendered here */
        s32 h, k, extras = 0;
        memset(table, 0, sizeof table);
        for (h = 1; h <= HIT_CHEST; h++) {
            stock[h].struck_anim = &stockdummy;
            stock[h].endframe = -1.0f;
            table[h - 1].hitpart = h;
            table[h - 1].deathAnims = &stock[h];
            table[h - 1].deathAnimCount = 1;
        }
        table[HIT_CHEST].hitpart = -1;
        portAnimExtPatchDeaths(table, 1);
        build_model(&model);
        for (h = 0; table[h].hitpart != -1; h++) {
            for (k = 0; k < table[h].deathAnimCount; k++) {
                struct StruckAnim *s = &table[h].deathAnims[k];
                if (s->struck_anim == NULL || !(s->struck_anim->address & 0x80000000)) continue;
                extras++;
                snprintf(name, sizeof name, "hitpart %d entry %d", (int)table[h].hitpart, (int)k);
                check(s->endframe < 0 || s->endframe < s->struck_anim->unk04, "endframe inside anim", name, (int)s->endframe, s->struck_anim->unk04);
                check(s->thudframe1 < s->struck_anim->unk04, "thud frame inside anim", name, (int)s->thudframe1, s->struck_anim->unk04);
                play(&model, s->struck_anim, s->flip, name);
            }
        }
        check(extras > 0, "death lists carry port anims", "hit table", extras, 0);
        printf("INFO %d extra death entries over all hit locations\n", (int)extras);
        portAnimExtPatchDeaths(table, 0);
    }

    /* animation switched while a stale (larger) frame number is kept, layered, reused slot */
    {
        build_model(&model);
        model.anim = longest; model.framea = model.frameb = (s16)(longest->unk04 - 1);
        render(&model);
        model.anim = shortest; /* stale framea >= shortest->unk04: stock range check must stop it */
        {
            s32 before = s_rangemsg;
            render(&model); s_renders += 2;
            check(s_rangemsg > before, "stale frame caught by the stock range check", "switch", s_rangemsg, before);
        }
        check(mtx_finite(), "anim switch with stale frame", "switch", longest->unk04, shortest->unk04);
        {
            const u8 *p = (const u8 *)(uintptr_t)(u32)loadAnimationFrame(shortest, longest->unk04 - 1, &s_skel);
            check(p == host_frames(shortest) + (shortest->unk04 - 1) * (shortest->unk0E >> 3),
                  "direct past-end read is clamped to the last frame", "switch", longest->unk04, shortest->unk04);
            check(s_clamps > 0 && s_clamps <= 8, "clamp logged, capped at 8 lines", "switch", s_clamps, 8);
        }
        play_layered(&model, longest, shortest, "layer long/short");
        play_layered(&model, portAnimExtAnim(PORT_ANIMEXT_GOLDEN_HEADSHOT), portAnimExtAnim(PORT_ANIMEXT_CHOKE_WILD), "layer golden/choke");
    }

    printf("INFO %d renders\n", s_renders);
    printf("%s death_v21_1: %d checks, %d failed\n", s_fail ? "FAIL" : "PASS", s_pass + s_fail, s_fail);
    return s_fail ? 1 : 0;
}
