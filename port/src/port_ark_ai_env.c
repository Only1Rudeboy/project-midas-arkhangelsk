/* GM-27 batch M2: the world events of the tactical layer - see port_ark_ai_env.h. Runtime only. */
#include <stdio.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern float sqrtf(float);
extern float fabsf(float);
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/chr.h"
#include "game/chraction.h"
#include "game/chrai.h"
#include "game/player.h"
#include "game/explosion.h"
#include "game/propobj.h"
#include "port_ark_ai.h"
#include "port_ark_ai_tac.h"
#include "port_ark_ai_env.h"

extern f32 get_room_data_float2(void);
extern s32 g_GlobalTimer;
extern ChrRecord *g_ChrSlots;
extern s32 g_NumChrSlots;
extern s32 portArkPart(s32 room);
extern s_smoketype g_SmokeTypes[];
extern s_explosiontype g_ExplosionTypes[];

#define ENV "ark: env"
#define ENV_N      48
#define SMOKE_N    8
#define DOOR_N     160
#define DOOR_BOND  120.0f   /* Bond this close (and nearer than any chr) when a door starts to open: he opened it */
#define DOOR_LEFT  180      /* open this long after Bond opened it: "left open" */

typedef struct { f32 x, y, z, r; s32 t0, t1; } Smoke;
typedef struct { DoorRecord *d; f32 last; s32 openT, bond, pushed, opener; } Door;   /* opener: chrnum of the soldier who opened it (-1 none / Bond) */

static struct {
    ArkEnvEv ev[ENV_N];
    s32 head, n, nextId;
    Smoke sm[SMOKE_N];
    Door door[DOOR_N]; s32 nDoor;
    f32 bx, bz, speed, vx, vz; s32 lastT, haveB, frameN;
    ArkEnvInfo st;
} E;

static const s32 kPrio[ARK_EV_N] = { 0, 1, 2, 2, 3, 3, 4, 4, 4, 5, 5, 5, 6 };
static const char *const kName[ARK_EV_N] = { "none", "footsteps", "a quiet shot", "an open door", "bullet holes", "an impact",
    "breaking glass", "a camera", "a radio call", "a comrade under fire", "a body", "a loud shot", "an explosion" };

static f32 sc(void) { f32 s = get_room_data_float2(); return s > 0.0001f ? s : 1.0f; }
static s32 on(void) { return arkTacActive(); }
s32 arkEnvPrio(s32 kind) { return (kind > 0 && kind < ARK_EV_N) ? kPrio[kind] : 0; }
const char *arkEnvName(s32 kind) { return (kind > 0 && kind < ARK_EV_N) ? kName[kind] : "?"; }

s32 arkEnvPush(s32 kind, f32 x, f32 y, f32 z, s32 ref)
{
    ArkEnvEv *e;
    if (kind <= 0 || kind >= ARK_EV_N) return 0;
    E.head = (E.head + 1) % ENV_N;
    if (E.n < ENV_N) E.n++;
    e = &E.ev[E.head];
    memset(e, 0, sizeof *e);
    e->kind = kind; e->id = ++E.nextId; e->t = g_GlobalTimer; e->x = x; e->y = y; e->z = z; e->ref = ref;
    E.st.pushed[kind]++;
    if (kind != ARK_EV_TRACE && kind != ARK_EV_STEP) printf(ENV ": %s at %.0f %.0f %.0f (event %d)\n", kName[kind], x, y, z, e->id);
    return e->id;
}
s32 arkEnvCount(void) { return E.n; }
const ArkEnvEv *arkEnvGet(s32 i) { return (i >= 0 && i < E.n) ? &E.ev[(E.head - i + ENV_N) % ENV_N] : NULL; }
ArkEnvEv *arkEnvById(s32 id)
{
    s32 i;
    for (i = 0; i < E.n; i++) { ArkEnvEv *e = &E.ev[(E.head - i + ENV_N) % ENV_N]; if (e->id == id) return e; }
    return NULL;
}
/* the same kind close by a moment ago: one event (a pane breaks into many shard calls) */
static s32 recent(s32 kind, f32 x, f32 z, f32 r, s32 ticks)
{
    s32 i;
    for (i = 0; i < E.n; i++) {
        const ArkEnvEv *e = arkEnvGet(i);
        if (g_GlobalTimer - e->t > ticks) break;
        if (e->kind == kind && fabsf(e->x - x) < r && fabsf(e->z - z) < r) return 1;
    }
    return 0;
}

void arkEnvTrace(f32 x, f32 y, f32 z)
{
    if (!on() || recent(ARK_EV_TRACE, x, z, 40.0f, 600)) return;
    arkEnvPush(ARK_EV_TRACE, x, y, z, 0);
}

/* ------------------------------------------------------------------ engine hooks */
void portArkEnvGlass(const coord3d *w)
{
    f32 s = sc(), x, y, z;
    if (!w || !on()) return;
    x = w->x / s; y = w->y / s; z = w->z / s;
    if (recent(ARK_EV_GLASS, x, z, 60.0f, 30) || recent(ARK_EV_CAMERA, x, z, 60.0f, 30)) return;
    arkEnvPush(ARK_EV_GLASS, x, y, z, 0);
}
void portArkEnvCamera(const PropRecord *p)
{
    f32 s = sc(), x, y, z;
    if (!p || !on()) return;
    x = p->pos.x / s; y = p->pos.y / s; z = p->pos.z / s;
    if (recent(ARK_EV_CAMERA, x, z, 60.0f, 60)) return;
    arkEnvPush(ARK_EV_CAMERA, x, y, z, 0);
}
void portArkEnvExplosion(const coord3d *w, s32 type)
{
    f32 s = sc(), x, y, z;
    if (!w || !on()) return;
    if (type < 0 || type > 20 || g_ExplosionTypes[type].dmg_range < 40.0f) return;   /* 21 stock types */   /* impact puffs / sparks are no blast */
    x = w->x / s; y = w->y / s; z = w->z / s;
    if (recent(ARK_EV_EXPLOSION, x, z, 80.0f, 20)) return;
    arkEnvPush(ARK_EV_EXPLOSION, x, y, z, type);
}
void portArkEnvSmoke(const coord3d *w, s32 type)
{
    f32 s = sc(), r;
    s32 i, k = 0, life;
    if (!w || !on() || type < 1 || type > 10) return;
    if (g_SmokeTypes[type].size < 60 || g_SmokeTypes[type].duration < 400) return;   /* puffs and sparks do not hide anyone */
    r = (f32)g_SmokeTypes[type].size / s * 0.9f;
    if (r < 60.0f) r = 60.0f;
    if (r > 220.0f) r = 220.0f;
    life = g_SmokeTypes[type].duration * 6 / 10; if (life > 420) life = 420;
    for (i = 0; i < SMOKE_N; i++) if (E.sm[i].t1 < E.sm[k].t1) k = i;   /* the oldest slot */
    E.sm[k].x = w->x / s; E.sm[k].y = w->y / s; E.sm[k].z = w->z / s; E.sm[k].r = r;
    E.sm[k].t0 = g_GlobalTimer + 20; E.sm[k].t1 = g_GlobalTimer + 20 + life;   /* the cloud needs a moment to build */
    E.st.smokes++;
    printf(ENV ": smoke cloud type %d at %.0f %.0f %.0f, %.0f auth, %d ticks\n", type, E.sm[k].x, E.sm[k].y, E.sm[k].z, r, life);
}

/* ------------------------------------------------------------------ queries */
s32 arkEnvSmokeBlocks(f32 ax, f32 ay, f32 az, f32 bx, f32 by, f32 bz)
{
    s32 i, now = g_GlobalTimer;
    f32 dx = bx - ax, dy = by - ay, dz = bz - az, l2 = dx * dx + dy * dy + dz * dz;
    if (l2 < 1.0f) return 0;
    for (i = 0; i < SMOKE_N; i++) {
        Smoke *m = &E.sm[i];
        f32 k, px, py, pz, r = m->r;
        if (now < m->t0 || now > m->t1) continue;
        if (now > m->t1 - 90) r *= (f32)(m->t1 - now) / 90.0f;   /* thinning out */
        k = ((m->x - ax) * dx + (m->y - ay) * dy + (m->z - az) * dz) / l2;
        if (k < 0.0f) k = 0.0f;
        if (k > 1.0f) k = 1.0f;
        px = ax + dx * k - m->x; py = ay + dy * k - m->y; pz = az + dz * k - m->z;
        if (px * px + py * py * 0.5f + pz * pz < r * r) { E.st.smokeBlocks++; return 1; }
    }
    return 0;
}
static f32 doorFrac(const DoorRecord *d) { return d->maxFrac > 0.0001f ? d->openPosition / d->maxFrac : (d->openPosition > 0.0f ? 1.0f : 0.0f); }
s32 arkEnvDoorOpen(s32 ref, f32 *x, f32 *y, f32 *z)
{
    f32 s = sc();
    Door *o;
    if (ref < 0 || ref >= E.nDoor || !(o = &E.door[ref])->d || !o->d->prop) return 0;
    if (x) { *x = o->d->prop->pos.x / s; *y = o->d->prop->pos.y / s; *z = o->d->prop->pos.z / s; }
    return doorFrac(o->d) >= 0.5f;
}
/* M3 #17: the tracked doors (position, open share) */
s32 arkEnvDoorCount(void) { return E.nDoor; }
s32 arkEnvDoorAt(s32 ref, f32 *x, f32 *y, f32 *z, f32 *frac)
{
    f32 s = sc();
    Door *o;
    if (ref < 0 || ref >= E.nDoor || !(o = &E.door[ref])->d || !o->d->prop) return 0;
    *x = o->d->prop->pos.x / s; *y = o->d->prop->pos.y / s; *z = o->d->prop->pos.z / s;
    if (frac) *frac = doorFrac(o->d);
    return 1;
}
void arkEnvBond(f32 *speed, f32 *vx, f32 *vz) { if (speed) *speed = E.speed; if (vx) *vx = E.vx; if (vz) *vz = E.vz; }
void arkEnvInfo(ArkEnvInfo *o)
{
    s32 i;
    if (!o) return;
    *o = E.st;
    o->smokeLive = 0;
    for (i = 0; i < SMOKE_N; i++) if (g_GlobalTimer >= E.sm[i].t0 && g_GlobalTimer <= E.sm[i].t1) o->smokeLive++;
    o->doorsTracked = E.nDoor; o->bondSpeed = E.speed;
}
void arkEnvReset(void) { memset(&E, 0, sizeof E); }

/* ------------------------------------------------------------------ per frame: Bond's motion, the doors */
static s32 bondOpened(const DoorRecord *d)
{
    f32 s = sc(), dx, dz, bd;
    s32 i;
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop || !d->prop) return 0;
    dx = (g_CurrentPlayer->prop->pos.x - d->prop->pos.x) / s; dz = (g_CurrentPlayer->prop->pos.z - d->prop->pos.z) / s;
    bd = sqrtf(dx * dx + dz * dz);
    if (bd > DOOR_BOND) { printf(ENV ": a door opens %.0f auth from Bond (not his)\n", bd); return 0; }
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        f32 cx, cz, cd;
        if (!c->model || !c->prop || chrIsDead(c) || (c->hidden & CHRHIDDEN_REMOVE) || c->chrnum < 0) continue;
        cx = (c->prop->pos.x - d->prop->pos.x) / s; cz = (c->prop->pos.z - d->prop->pos.z) / s;
        cd = sqrtf(cx * cx + cz * cz);
        if (cd < bd && fabsf(c->prop->pos.y - g_CurrentPlayer->prop->pos.y) / s < 150.0f) {   /* a soldier is nearer: he opened it */
            printf(ENV ": a door opens %.0f auth from Bond, chr 0x%x is nearer (%.0f)\n", bd, (u32)(u16)c->chrnum, cd);
            return 0;
        }
    }
    printf(ENV ": Bond opens a door (%.0f auth)\n", bd);
    return 1;
}
/* M3 #43: the soldier who opened a door (nearest live chr within 80 auth, nearer than Bond) */
static s32 chrOpener(const DoorRecord *d)
{
    f32 s = sc(), best = 80.0f, bd = 1e9f;
    s32 i, who = -1;
    if (!d->prop) return -1;
    if (g_CurrentPlayer && g_CurrentPlayer->prop) { f32 dx = (g_CurrentPlayer->prop->pos.x - d->prop->pos.x) / s, dz = (g_CurrentPlayer->prop->pos.z - d->prop->pos.z) / s; bd = sqrtf(dx * dx + dz * dz); }
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        f32 cx, cz, cd;
        if (!c->model || !c->prop || chrIsDead(c) || (c->hidden & CHRHIDDEN_REMOVE) || c->chrnum < 0) continue;
        cx = (c->prop->pos.x - d->prop->pos.x) / s; cz = (c->prop->pos.z - d->prop->pos.z) / s;
        cd = sqrtf(cx * cx + cz * cz);
        if (cd < best && cd < bd) { best = cd; who = c->chrnum; }
    }
    return who;
}
s32 arkEnvDoorOpener(s32 ref, s32 *openT)
{
    Door *o;
    if (ref < 0 || ref >= E.nDoor || !(o = &E.door[ref])->d || !o->d->prop) return -1;
    if (openT) *openT = o->openT;
    return doorFrac(o->d) >= 0.5f ? o->opener : -1;
}
void arkEnvDoorClose(s32 ref)
{
    Door *o;
    if (ref < 0 || ref >= E.nDoor || !(o = &E.door[ref])->d) return;
    doorActivate(o->d, DOORSTATE_CLOSING);
    o->opener = -1; E.st.doorCloses++;
}
static void doorsTick(void)
{
    PropRecord *p;
    s32 i, now = g_GlobalTimer;
    f32 s = sc();
    for (p = chrpropGetActiveTail(); p; p = p->prev) {
        DoorRecord *d;
        Door *o = NULL;
        f32 f;
        if (p->type != PROP_TYPE_DOOR || !(d = p->door)) continue;
        for (i = 0; i < E.nDoor; i++) if (E.door[i].d == d) { o = &E.door[i]; break; }
        if (!o) {
            if (E.nDoor >= DOOR_N) continue;
            o = &E.door[E.nDoor++]; memset(o, 0, sizeof *o); o->d = d; o->last = doorFrac(d); o->opener = -1;
            continue;
        }
        f = doorFrac(d);
        if (o->last < 0.1f && f >= 0.1f) {   /* starts to open */
            o->openT = now; o->bond = bondOpened(d); o->pushed = 0; o->opener = o->bond ? -1 : chrOpener(d);
            if (o->bond) E.st.doorOpens++;
        }
        if (f < 0.5f) { if (f < 0.1f) o->bond = 0; o->pushed = 0; }
        else if (o->bond && !o->pushed && now - o->openT > DOOR_LEFT) {
            o->pushed = 1;
            arkEnvPush(ARK_EV_DOOR, p->pos.x / s, p->pos.y / s, p->pos.z / s, (s32)(o - E.door));
        }
        o->last = f;
    }
}
void arkEnvFrame(void)
{
    f32 s = sc(), x, z;
    s32 now = g_GlobalTimer, dt;
    if (!on() || !g_CurrentPlayer || !g_CurrentPlayer->prop) { E.haveB = 0; return; }
    x = g_CurrentPlayer->prop->pos.x / s; z = g_CurrentPlayer->prop->pos.z / s;
    dt = now - E.lastT;
    if (E.haveB && dt > 0 && dt < 30) {
        f32 dx = (x - E.bx) / (f32)dt, dz = (z - E.bz) / (f32)dt, v = sqrtf(dx * dx + dz * dz), k = dt >= 6 ? 1.0f : (f32)dt / 6.0f;
        if (v > 30.0f) v = 0.0f;   /* a warp, not a run */
        E.speed += (v - E.speed) * k;
        if (v > 0.05f) { E.vx += (dx / v - E.vx) * k; E.vz += (dz / v - E.vz) * k; }
        if (E.speed > E.st.bondSpeedMax) E.st.bondSpeedMax = E.speed;
    } else if (dt != 0) E.speed = 0.0f;
    if (dt != 0) { E.bx = x; E.bz = z; E.lastT = now; E.haveB = 1; }
    if ((++E.frameN % 10) == 0) doorsTick();
}
