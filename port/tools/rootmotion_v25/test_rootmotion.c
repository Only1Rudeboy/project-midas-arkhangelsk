/* rootmotion_v25: every port animation played through the REAL game loop of
 * src/game/model.c (animInit, modelSetScale, modelSetAnimation,
 * modelTickAnim -> modelSetAnimFrame2WithChrStuff with its
 * `pos34 += Ry(heading) * d` / `anglecur += angledelta` lines, and the
 * render-side sub_GAME_7F06D490 that refreshes the heading), offline.
 * NOT the game.
 *
 * Per animation and gunhand it prints one ROOT line: total travel (path),
 * net displacement, largest step per tick, total yaw (deg), largest yaw
 * step, in world units at the guard body scale (0.1). check.py compares the
 * numbers with the stock deaths and with the Python engine model
 * (port/tools/anim_converter/rootmotion.py).
 *
 * Runs: "frame" = speed 1.0 from frame 0 without merge (one frame per tick,
 * the per-frame numbers); "death" = the game's death start (speed 0.5,
 * merge 16 out of a playing idle, g_ModelAnimMergingEnabled = 1 as in
 * objecthandler.c) for the totals.
 */
#define _GNU_SOURCE
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <dlfcn.h>
#include "game/model.h"
#include "port_animext.h"

/* the repo's include/math.h shadows libc: use the compiler builtins */
#define T_SQRT(x) __builtin_sqrtf(x)
#define T_FABS(x) __builtin_fabsf(x)
#define T_PI 3.14159265358979f

static s32 s_difficulty = DIFFICULTY_007, s_players = 1;
s32 lvlGetSelectedDifficulty(void) { return s_difficulty; }
s32 getPlayerCount(void) { return s_players; }
int portPtrLooksBad(const void *p) { (void)p; return 0; }
void portModelAuditWalk(const void *a, const void *b) { (void)a; (void)b; }
static s32 s_fail;
void portModelAuditReport(const char *w, const void *a, const void *b, const void *c)
{ (void)a; (void)b; (void)c; s_fail++; printf("FAIL model audit: %s\n", w); }

extern void animInit(struct Model *objinst, struct ModelFileHeader *header, u32 *data);
extern void modelSetScale(Model *objinst, f32 scale);
extern void modelSetAnimation(Model *model, ModelAnimation *anim, s32 flip, f32 startframe, f32 speed, f32 merge);
extern void modelTickAnim(struct Model *model, s32 numticks, s32 update_chrstuff);
extern void sub_GAME_7F06D490(Model *model, ModelNode *modelNode);
extern union ModelRwData *modelGetNodeRwData(Model *objinst, ModelNode *node);
u32 g_ModelAnimMergingEnabled = 1;   /* objecthandler.c value */

static ModelRoData_HeaderRecord s_rohdr;
static ModelNode s_root;
static ModelJoint s_joints[1];
static ModelSkeleton s_skel;
static ModelFileHeader s_file;
static u32 s_rw[256] __attribute__((aligned(16)));
static Model s_m;

static const char *sym(const void *p)
{
    Dl_info di;
    if (dladdr(p, &di) && di.dli_sname && di.dli_saddr == p)
        return di.dli_sname;
    return "?";
}

static void setup(void)
{
    memset(&s_rohdr, 0, sizeof s_rohdr);
    memset(&s_root, 0, sizeof s_root);
    s_rohdr.AnimPart = 0;
    s_rohdr.RwDataIndex = 0;
    s_root.Opcode = MODELNODE_OPCODE_HEADER;
    s_root.Data = (union ModelRoData *) &s_rohdr;
    s_joints[0].NodeType = 0; s_joints[0].mtxA = 0; s_joints[0].mtxB = 0;
    memset(&s_skel, 0, sizeof s_skel);
    s_skel.numjoints = 1;
    s_skel.Joints = s_joints;
    memset(&s_file, 0, sizeof s_file);
    s_file.RootNode = &s_root;
    s_file.Skeleton = &s_skel;
    s_file.numRecords = 1;
    memset(s_rw, 0, sizeof s_rw);
    memset(&s_m, 0, sizeof s_m);
    animInit(&s_m, &s_file, s_rw);
    modelSetScale(&s_m, 0.1f);
}

static void play(ModelAnimation *a, s32 flip, f32 speed, ModelAnimation *before, const char *tag)
{
    ModelRwData_HeaderRecord *h;
    f32 x0, z0, px, pz, prevh, path = 0, step = 0, yawtot = 0, ystep = 0;
    s32 ticks = 0, maxticks, finite = 1;
    f32 last = (f32)(a->unk04 - 1);

    setup();
    h = (ModelRwData_HeaderRecord *) modelGetNodeRwData(&s_m, &s_root);
    if (before) {
        s32 i;
        modelSetAnimation(&s_m, before, flip, 0, 0.5f, 0);
        for (i = 0; i < 20; i++) { modelTickAnim(&s_m, 1, 1); sub_GAME_7F06D490(&s_m, &s_root); }
        modelSetAnimation(&s_m, a, flip, 0, speed, 16.0f);
    } else {
        modelSetAnimation(&s_m, a, flip, 0, speed, 0);
    }
    sub_GAME_7F06D490(&s_m, &s_root);
    x0 = px = h->unk34.x; z0 = pz = h->unk34.z; prevh = h->unk30;
    maxticks = (s32)(last / speed) + 64;
    while (s_m.animframe1 < last && ticks < maxticks) {
        f32 dx, dz, d, dh;
        modelTickAnim(&s_m, 1, 1);
        sub_GAME_7F06D490(&s_m, &s_root);
        ticks++;
        dx = h->unk34.x - px;
        dz = h->unk34.z - pz;
        d = T_SQRT(dx * dx + dz * dz);
        path += d;
        if (d > step) step = d;
        dh = h->unk30 - prevh;
        while (dh > T_PI) dh -= 2.0f * T_PI;
        while (dh < -T_PI) dh += 2.0f * T_PI;
        dh *= 180.0f / T_PI;
        yawtot += dh;
        if (T_FABS(dh) > ystep) ystep = T_FABS(dh);
        px = h->unk34.x;
        pz = h->unk34.z;
        prevh = h->unk30;
        if (!(px == px) || !(pz == pz) || !(prevh == prevh)) finite = 0;
    }
    if (!finite) { s_fail++; printf("FAIL %s %s flip %d: non-finite root\n", tag, sym(a), (int)flip); }
    if (ticks >= maxticks) { s_fail++; printf("FAIL %s %s flip %d: did not reach the last frame\n", tag, sym(a), (int)flip); }
    printf("ROOT %s %s flip %d frames %d ticks %d path %.2f net %.2f step %.2f yaw %.2f ystep %.2f\n",
           tag, sym(a), (int)flip, (int)a->unk04, (int)ticks, path,
           T_SQRT((px - x0) * (px - x0) + (pz - z0) * (pz - z0)),
           step, yawtot, ystep);
}

int main(void)
{
    s32 id, n = 0;
    ModelAnimation *idle;

    setvbuf(stdout, NULL, _IONBF, 0);
    g_ModelAnimMergingEnabled = 1;   /* objecthandler.c sets it for the game */
    idle = portAnimExtAnim(PORT_ANIMEXT_GUARD_LOOKAROUND); /* a playing body anim */
    for (id = 0; id < PORT_ANIMEXT_ANIM_COUNT; id++) {
        ModelAnimation *a = portAnimExtAnim(id);
        if (a == NULL) { s_fail++; printf("FAIL anim id %d missing\n", (int)id); continue; }
        n++;
        play(a, 0, 1.0f, NULL, "frame");
        play(a, 1, 1.0f, NULL, "frame");
        play(a, 0, 0.5f, idle, "death");
        play(a, 1, 0.5f, idle, "death");
    }
    printf("INFO %d port animations\n", (int)n);
    printf("%s rootmotion_v25 harness: %d failed\n", s_fail ? "FAIL" : "DONE", s_fail);
    return s_fail ? 1 : 0;
}
