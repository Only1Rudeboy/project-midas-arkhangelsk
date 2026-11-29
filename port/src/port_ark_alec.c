/* Arkhangelsk v0.3.1.3: Alec Trevelyan (006) in the Facility fight - much better hit rate, more kills, faster
 * reaction (Rudi 21.11. 14:49). Runtime only; the ROM, the setup and Alec's stock AI lists are not touched.
 *
 * Stock (Facility chr 0x43 -> Ark 0x83, lists 0x413..0x416 -> 0x427..0x42a): after the ~30 s talk in list 0x428 the
 * alarm goes, Ourumov + 5 soldiers spawn (Facility 0x44..0x48 -> 0x84..0x88), Alec runs to pad 0x7c, kneel-AIMS 1 s
 * at the first soldier whose model still exists (corpses count - he keeps aiming at the dead), fires one burst, and
 * repeats until Ourumov sets his flags2 bit 1 (capture -> list 0x429). A chr-vs-chr shot is the stock ray along his
 * lagging aim (accuracyrating only scales shots at Bond), a hit = HIT_CHEST (x2) via CHRFLAG_CAN_SHOOT_CHRS.
 *
 * Boost - ONLY while portArkLive() + full setup + chr 0x83 runs his fight list 0x428 + not captured + not dying:
 *   aim      every round at a hittable soldier (alive, armed, not invincible / civilian / scripted, Bond and Ourumov
 *            not within ALEC_SAFE_R of the line) CONNECTS when his line of fire is open - railings / grates / fences
 *            included (Rudi 15:01: "wallbang" through thin see-through geometry). Line of fire = the stock portal walk
 *            (bgFindRoomsAlongSegment) reaches the target's room (no wall between rooms), no closed door on the line,
 *            and any background geometry the round crosses inside those rooms is thin (front and back face of
 *            the first hit <= ALEC_RAIL_THICK apart, e.g. a railing) - solid walls, pillars, closed doors still stop him
 *   damage   ALEC_HEAD_PCT % of his hits on soldiers count as head hits (x4 instead of x2)
 *   reaction speedrating ALEC_SPEEDRATING (anim speed of aim / fire / kneel), aim snaps (no 10-tick aim lag), and a
 *            kneel-AIM at a live target turns into firing after ALEC_AIM_TICKS (stock script: 60 ticks)
 *   targets  a dead / missing target, or the fallback aim at pad 0x6d, switches to the nearest live armed soldier in
 *            line of sight within ALEC_RANGE (never Bond, Ourumov, invincible chrs, unarmed / civilian chrs)
 * Outside the fight (talk, capture, the Ourumov scene, a hostile 006 after Bond shot him) everything is stock, and
 * his stock speedrating is restored. GE_ARK_ALECSTOCK=1 switches the boost off (box before/after test). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "game/chr.h"
#include "game/chrai.h"
#include "game/chraction.h"
#include "game/stan.h"
#include "game/bondview.h"
#include "game/bg.h"
#include "port_ark_setup3.h"
#include "port_ark_finale_sm.h"
#include "game/gun.h"
extern char *getenv(const char *);
extern float sqrtf(float);
extern float fabsf(float);
extern float atan2f(float, float);
extern PropRecord *chrSpawnAtCoord(s32 bodynum, s32 headnum, coord3d *pos, StandTile *stan, f32 angle, AIListRecord *ailist, s32 spawnflags);
extern s32 portArkLive(void);
extern s32 portArkFull(void);
extern f32 get_room_data_float2(void);
extern s32 g_ClockTimer;
extern ChrRecord *chrFindByLiteralId(s32 index);

#define TPS 60
/* ---- tunables ---- */
#define ALEC_HIT_PCT       100     /* % of rounds at a hittable soldier with an open line of fire that connect */
#define ALEC_RAIL_THICK    14.0f   /* max thickness (authored units) of background geometry a round passes (railings) */
#define ALEC_HEAD_PCT      50      /* % of hits on soldiers counted as head hits (x4) */
#define ALEC_SPEEDRATING   100     /* 0..100: aim / fire / kneel anim speed */
#define ALEC_AIM_TICKS     12      /* kneel-aim ticks before he fires (stock 60) */
#define ALEC_RANGE         1500.0f /* retarget range, authored units */
/* arrest top-up (Rudi 21.11. 17:20, lean - the scene is rebuilt later): Ourumov's arrest squad = Facility chrs 0x44..0x49
 * (stock ai_41 spawns them with Ourumov ~17 s before the arrest; Alec kills them freely). ALEC_TOPUP_T after Ourumov
 * appears, every dead / missing member is replaced by a fresh one (same chr number and stock ai list 0x419+i, so it runs
 * to its stock surround pad) at a pad out of Bond's view: a room not drawn this frame, never Alec's room, same floor,
 * ALEC_TOPUP_RMIN..RMAX from Alec. From then on Alec holds fire on the squad (the arrest is happening). */
#define ALEC_TOPUP_T       (11 * TPS)  /* arrest ~16 s after Ourumov appears; Alec kills at ~7..13 s */
#define ALEC_TOPUP_RMIN    450.0f
#define ALEC_TOPUP_RMAX    2500.0f
#define ALEC_SQUAD_BODY    0x02    /* ai_41's body for the squad */
#define ALEC_SAFE_R        20.0f   /* no round while Bond stands right in the line (authored units; cosmetic - his rounds can never damage Bond) */

#define ALEC_CHR      (ARKS3_CHR_F + 0x43)
#define OURU_CHR      (ARKS3_CHR_F + 0x4e)
#define ESC_LO        (ARKS3_CHR_F + 0x44)   /* arrest squad (Facility ai_41 spawns, objective 0x02000000) */
#define ESC_HI        (ARKS3_CHR_F + 0x49)
#define FIGHT_LIST    (0x415 + 0x414 - 0x401)   /* Facility 0x414 -> 0x428 */

typedef struct {
    s32 on, shots, hits, kills, head, straight, retargets, early, bondRay, ouruHits, otherShots;
    s32 spawnT, firstShotT, nAtt, attLat, nKillLat, killLat, t, stockSpeed, stockAcc, fightT, endT;
    s32 valid, validHits, rail, blockedWall, blockedDoor, blockedThick, blockedFriend;
    s32 spared, escortShots, squadKills, topups, topupInView, topupFail;
} ArkAlecStats;
static s32 s_stock = -1, s_attStart = -1, s_attShot, s_killPending = -1, s_speedSet, s_prevAct = -1, s_lastLvl;
static ArkAlecStats A = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -1, -1, 0, 0, 0, 0, 0, -999, -999, -1, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
static PropRecord *s_eval;
static s32 s_ouruT = -1, s_topup, s_topupLast; static PropRecord *s_newProp[6]; static s32 s_newT[6];   /* the target of an open-line round (both modes) */
static PropRecord *s_forced; static s32 s_forcedRail;
static u32 s_rng = 0x2545F491u;
static s32 alecDbg(void);
static ChrRecord *s_alec;

static u32 rnd(void) { s_rng ^= s_rng << 13; s_rng ^= s_rng >> 17; s_rng ^= s_rng << 5; return s_rng; }
static f32 SC(void) { return get_room_data_float2(); }
static s32 boostWanted(void) { if (s_stock < 0) { const char *e = getenv("GE_ARK_ALECSTOCK"); s_stock = (e && e[0] == '1'); } return !s_stock; }

static ChrRecord *alec(void)
{
    ChrRecord *c = chrFindByLiteralId(ALEC_CHR);
    return (c && c->model && c->prop) ? c : NULL;
}
/* Alec in his stock fight: list 0x428, not captured, alive */
static s32 inFight(ChrRecord *c)
{
    static AIRecord *fl; static s32 flLvl = -1;
    if (!c || c->chrnum != ALEC_CHR || !portArkLive() || !portArkFull()) return 0;
    if (flLvl != s_lastLvl || !fl) { fl = ailistFindById(FIGHT_LIST); flLvl = s_lastLvl; }
    return fl && c->ailist == fl && !(c->flags2 & 1) && !chrIsDead(c) && c->prop;
}
static s32 boostOn(ChrRecord *c) { return boostWanted() && inFight(c); }

static s32 isEscort(const ChrRecord *t) { return t && t->chrnum >= ESC_LO && t->chrnum <= ESC_HI; }
static f32 distXZ(const PropRecord *p, const PropRecord *q) { f32 dx = p->pos.x - q->pos.x, dz = p->pos.z - q->pos.z; return sqrtf(dx * dx + dz * dz); }
static s32 squadAlive(void)
{
    s32 n = 0;
    for (s32 id = ESC_LO; id <= ESC_HI; id++) { ChrRecord *c = chrFindByLiteralId(id); if (c && c->model && c->prop && !chrIsDead(c)) n++; }
    return n;
}
/* the top-up has started: Alec holds fire on the squad */
static s32 squadLocked(const ChrRecord *t) { return isEscort(t) && s_topup; }
static s32 enemyOk(ChrRecord *self, ChrRecord *t)
{
    if (!t || t == self || !t->model || !t->prop || chrIsDead(t)) return 0;
    if (t->chrnum == ALEC_CHR || t->chrnum == OURU_CHR) return 0;
    if (boostWanted() && squadLocked(t)) return 0;   /* the arrest squad, once the top-up runs */
    if (t->chrnum < ARKS3_CHR_F || t->chrnum >= ARKS3_CHR_R) return 0;   /* Facility chrs only */
    if (t->chrflags & (CHRFLAG_INVINCIBLE | CHRFLAG_COUNT_DEATH_AS_CIVILIAN | CHRFLAG_HIDDEN)) return 0;
    if (t->actiontype == ACT_SURRENDER) return 0;
    if (!chrGetEquippedWeaponProp(t, GUNRIGHT) && !chrGetEquippedWeaponProp(t, GUNLEFT)) return 0;
    return 1;
}
static f32 segDist2(const coord3d *a, const coord3d *b, const coord3d *p)
{
    f32 d[3] = { b->x - a->x, b->y - a->y, b->z - a->z }, w[3] = { p->x - a->x, p->y - a->y, p->z - a->z };
    f32 l = d[0] * d[0] + d[1] * d[1] + d[2] * d[2], u = l > 0 ? (w[0] * d[0] + w[1] * d[1] + w[2] * d[2]) / l : 0;
    if (u < 0) u = 0; if (u > 1) u = 1;
    { f32 x = a->x + u * d[0] - p->x, y = a->y + u * d[1] - p->y, z = a->z + u * d[2] - p->z; return x * x + y * y + z * z; }
}
/* closed doors near the segment (setup doors, cached per load) */
#define MAXDOORS 160
static s16 s_door[MAXDOORS]; static s32 s_nDoor = -1;
extern void *setupGetPtrToCommandByIndex(s32 index);
extern bool doorIsClosed(DoorRecord *door);
static s32 doorOnLine(const coord3d *a, const coord3d *b)
{
    f32 sc = SC();
    if (s_nDoor < 0) { s_nDoor = 0;
        for (s32 i = 0; i < ARKS3_NPD && s_nDoor < MAXDOORS; i++) { DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(i);
            if (d && d->type == PROPDEF_DOOR) s_door[s_nDoor++] = (s16)i; } }
    for (s32 k = 0; k < s_nDoor; k++) {
        DoorRecord *d = (DoorRecord *)setupGetPtrToCommandByIndex(s_door[k]); BoundPadRecord *bp; f32 hw, hh;
        if (!d || !d->prop || d->openPosition >= 0.8f * (d->maxFrac > 0 ? d->maxFrac : 1.0f)) continue;   /* open (or nearly) */
        bp = &g_CurrentSetup.boundpads[d->pad];
        hw = 0.5f * (bp->bbox.xmax - bp->bbox.xmin); hh = 0.5f * (bp->bbox.ymax - bp->bbox.ymin); if (hh > hw) hw = hh;
        if (hw < 20.0f) hw = 20.0f;
        if (segDist2(a, b, &d->prop->pos) < (hw * sc) * (hw * sc)) {
            /* GM-25: only a segment that crosses the door's slab (the pad's look axis = the door normal); a shooter
             * standing next to a closed door fires past it, not through it */
            f32 ex = bp->bbox.xmax - bp->bbox.xmin, ey = bp->bbox.ymax - bp->bbox.ymin, ez = bp->bbox.zmax - bp->bbox.zmin, n[3], sa, sb;
            if (ez <= ex && ez <= ey) { n[0] = bp->look.x; n[1] = bp->look.y; n[2] = bp->look.z; }   /* the thin bbox axis */
            else if (ey <= ex) { n[0] = bp->up.x; n[1] = bp->up.y; n[2] = bp->up.z; }
            else { n[0] = bp->up.y * bp->look.z - bp->up.z * bp->look.y; n[1] = bp->up.z * bp->look.x - bp->up.x * bp->look.z; n[2] = bp->up.x * bp->look.y - bp->up.y * bp->look.x; }
            sa = (a->x - d->prop->pos.x) * n[0] + (a->y - d->prop->pos.y) * n[1] + (a->z - d->prop->pos.z) * n[2];
            sb = (b->x - d->prop->pos.x) * n[0] + (b->y - d->prop->pos.y) * n[1] + (b->z - d->prop->pos.z) * n[2];
            if ((sa > 0.0f) == (sb > 0.0f)) continue;
            return 1;
        }
    }
    return 0;
}
/* Alec's line of fire to t: 0 = blocked (wall / door / thick geometry), 1 = open, 2 = open through railing-like geometry */
static s32 fireLine(ChrRecord *self, const coord3d *from, ChrRecord *t, s32 count)
{
    u8 fr[8], fin[16]; s32 trav[24], n = 0, inRoom = 0, rail = 0; coord3d a = *from, b = t->prop->pos;
    StandTile *st = self->prop->stan, *tt = t->prop->stan; f32 sc2 = get_room_data_float2(), sc = SC();
    if (!st || !tt) return 0;
    fr[0] = (u8)st->room; fr[1] = 0xff;
    for (s32 i = 0; i < 16; i++) fin[i] = 0xff;
    bgFindRoomsAlongSegment(&a, &b, fr, fin, trav, &n, 20);
    if (n > 20) n = 20;
    if ((s32)st->room == (s32)tt->room) inRoom = 1;
    for (s32 i = 0; i < 16 && fin[i] != 0xff && !inRoom; i++) if (fin[i] == (u8)tt->room) inRoom = 1;
    for (s32 i = 0; i < n && !inRoom; i++) if (trav[i] == (s32)tt->room) inRoom = 1;
    if (!inRoom) { static s32 lastDbg[256]; if (count) A.blockedWall++;
        if (alecDbg() && (count || A.t - lastDbg[t->chrnum & 0xff] > 120)) { char rb[160]; s32 q = 0; lastDbg[t->chrnum & 0xff] = A.t;
            for (s32 i = 0; i < 16 && fin[i] != 0xff && q < 140; i++) q += snprintf(rb + q, sizeof rb - q, "%d ", fin[i]);
            q += snprintf(rb + q, sizeof rb - q, "| ");
            for (s32 i = 0; i < n && q < 150; i++) q += snprintf(rb + q, sizeof rb - q, "%d ", trav[i]);
            printf("ge: alec: blocked wall (room %d -> chr 0x%x room %d, dist %.0f dy %.0f) rooms %s\n", st->room, t->chrnum, tt->room,
                   sqrtf((b.x - a.x) * (b.x - a.x) + (b.z - a.z) * (b.z - a.z)) / sc, (b.y - a.y) / sc, rb); }
        return 0; }
    if (doorOnLine(&a, &b)) { if (count) A.blockedDoor++; return 0; }
    {   s32 rooms[24], nr = 0; rooms[nr++] = st->room;
        for (s32 i = 0; i < n && nr < 24; i++) rooms[nr++] = trav[i];
        if ((s32)tt->room != (s32)st->room && nr < 24) rooms[nr++] = tt->room;
        f32 L, dir[3]; s32 steps = 0;
        dir[0] = b.x - a.x; dir[1] = b.y - a.y; dir[2] = b.z - a.z; L = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        if (!(L > 1.0f)) return 1;
        dir[0] /= L; dir[1] /= L; dir[2] /= L;
        for (s32 i = 0; i < nr; i++) { s32 dup = 0; coord3d p = a;
            for (s32 j = 0; j < i; j++) dup |= rooms[j] == rooms[i];
            if (dup || rooms[i] < 0) continue;
            /* march through this room: each background face the round meets must have its back face within
             * ALEC_RAIL_THICK (a railing / grate / fence bar); otherwise it is solid and stops the round */
            while (steps++ < 16) {
                struct HitThing h1, h2; coord3d hp, hq, p2; f32 ht = ALEC_RAIL_THICK * sc, nd, thick = 0;
                if (!bgTestBulletHitBackground(&p, &b, rooms[i], &h1)) break;
                hp.x = h1.hitpos.x * sc2; hp.y = h1.hitpos.y * sc2; hp.z = h1.hitpos.z * sc2;
                { f32 dx = hp.x - a.x, dy = hp.y - a.y, dz = hp.z - a.z; if (sqrtf(dx * dx + dy * dy + dz * dz) >= L - 1.0f) break; }   /* at / behind the target */
                rail = 1;
                nd = h1.normal.x * dir[0] + h1.normal.y * dir[1] + h1.normal.z * dir[2];
                p2.x = hp.x + dir[0] * 0.5f; p2.y = hp.y + dir[1] * 0.5f; p2.z = hp.z + dir[2] * 0.5f;
                if (nd < 0 && bgTestBulletHitBackground(&p2, &b, rooms[i], &h2)) {   /* entering a body: where does it end? */
                    f32 n2 = h2.normal.x * dir[0] + h2.normal.y * dir[1] + h2.normal.z * dir[2];
                    hq.x = h2.hitpos.x * sc2; hq.y = h2.hitpos.y * sc2; hq.z = h2.hitpos.z * sc2;
                    if (n2 > 0) {   /* its back face */
                        f32 dx = hq.x - hp.x, dy = hq.y - hp.y, dz = hq.z - hp.z; thick = sqrtf(dx * dx + dy * dy + dz * dz);
                        if (thick > ht) {
                            if (count) A.blockedThick++;
                            if (count && alecDbg()) printf("ge: alec: blocked solid room %d (from room %d to chr 0x%x room %d) at %.0f %.0f %.0f thick %.0f tex %d fmt %d\n", rooms[i], st->room, t->chrnum, tt->room,
                                hp.x / sc, hp.y / sc, hp.z / sc, thick / sc, h1.texturenum, h1.tileformat);
                            return 0;
                        }
                        p2.x = hq.x + dir[0] * 0.5f; p2.y = hq.y + dir[1] * 0.5f; p2.z = hq.z + dir[2] * 0.5f;
                    }
                }
                if (count && alecDbg()) printf("ge: alec: thin bg room %d at %.0f %.0f %.0f thick %.1f nd %.2f tex %d fmt %d\n", rooms[i], hp.x / sc, hp.y / sc, hp.z / sc, thick / sc, nd, h1.texturenum, h1.tileformat);
                p = p2;   /* continue behind the bar / panel */
            }
        }
    }
    if (!rail) {   /* the stock floor walk stopping at a balcony / walkway edge = a railing in between as well */
        StandTile *s2 = st; f32 y = from->y;
        if (!stanTestLineUnobstructed(&s2, a.x, a.z, b.x, b.z, CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER, y, y, b.y, b.y)) rail = 1;
    }
    return rail ? 2 : 1;
}
/* Bond right in the line from -> to (authored ALEC_SAFE_R) */
static s32 friendNearLine(const coord3d *from, const coord3d *to)
{
    f32 r = ALEC_SAFE_R * SC(); PropRecord *bp = getCurrentPlayerProp();
    return bp && segDist2(from, to, &bp->pos) < r * r;
}
static s32 alecDbg(void) { static s32 d = -1; if (d < 0) { const char *e = getenv("GE_ARK_ALECDBG"); d = e && e[0] == '1'; } return d; }
static ChrRecord *pickTarget(ChrRecord *self)
{
    static const s32 kOrder[5] = { 0x48, 0x46, 0x45, 0x47, 0x44 };   /* the stock list's order first */
    ChrRecord *best = NULL; f32 bd = ALEC_RANGE * SC(); bd *= bd;
    for (s32 i = 0; i < 5; i++) { ChrRecord *t = chrFindByLiteralId(ARKS3_CHR_F + kOrder[i]);
        if (enemyOk(self, t) && fireLine(self, &self->prop->pos, t, 0)) {
            f32 dx = t->prop->pos.x - self->prop->pos.x, dz = t->prop->pos.z - self->prop->pos.z;
            if (dx * dx + dz * dz < bd) return t; } }
    for (s32 i = 0; i < g_NumChrSlots; i++) { ChrRecord *t = &g_ChrSlots[i]; f32 dx, dz, d;
        if (!enemyOk(self, t)) continue;
        dx = t->prop->pos.x - self->prop->pos.x; dz = t->prop->pos.z - self->prop->pos.z; d = dx * dx + dz * dz;
        if (d < bd && fireLine(self, &self->prop->pos, t, 0)) { bd = d; best = t; } }
    return best;
}

/* GM-25 (Rudi t914u): Alec as Bond's companion (port_ark_fin_p1.c) - an open line of fire from Alec to t (rooms along
 * the segment, no closed door on it); no stats counted */
s32 portArkAlecLine(ChrRecord *self, ChrRecord *t)
{
    if (!self || !t || !self->prop || !t->prop || !self->prop->stan || !t->prop->stan) return 0;
    {   /* GM-25: chest height on both ends (a feet-level ray grazes the floor faces); t's y is put back at once */
        coord3d from = self->prop->pos; f32 up = 30.0f * SC(), ty = t->prop->pos.y; s32 ok;
        from.y += up; t->prop->pos.y += up;
        ok = fireLine(self, &from, t, 0) != 0;
        t->prop->pos.y = ty;
        return ok;
    }
}
const ArkAlecStats *portArkAlecStats(void) { return &A; }
/* port_ark.c portArkLevelBegin: every load / restart starts fresh (chr pointers and lists are new) */
void portArkAlecReset(void)
{
    { static const ArkAlecStats z; A = z; } A.spawnT = A.firstShotT = A.fightT = A.endT = -1; A.stockSpeed = A.stockAcc = -999;
    s_attStart = -1; s_killPending = -1; s_speedSet = 0; s_prevAct = -1; s_lastLvl++; s_alec = NULL;
    s_ouruT = -1; s_topup = 0; s_topupLast = 0; for (s32 i = 0; i < 6; i++) { s_newProp[i] = NULL; s_newT[i] = 0; }
}
s32 portArkAlecChr(void) { return ALEC_CHR; }

/* a pad out of Bond's view for a fresh squad member (see ALEC_TOPUP_*); -1 = none */
static s32 hiddenPad(ChrRecord *a, const u8 *used)
{
    s32 drawn[64], nd = bgCopyDrawnRoomsToList(drawn, 64), best = -1; f32 sc = SC(), bd = 1e30f;
    for (s32 i = 0; i < 4096 && g_CurrentSetup.pads && g_CurrentSetup.pads[i].plink; i++) {
        PadRecord *p = &g_CurrentSetup.pads[i]; s32 r, vis = 0; f32 dx, dz, d;
        if (!p->stan || used[i >> 3] & (1 << (i & 7))) continue;
        r = p->stan->room;
        if (a->prop->stan && r == (s32)a->prop->stan->room) continue;
        for (s32 k = 0; k < nd; k++) vis |= drawn[k] == r;
        if (vis) continue;
        if (fabsf(p->pos.y - a->prop->pos.y) > 60.0f * sc) continue;
        dx = p->pos.x - a->prop->pos.x; dz = p->pos.z - a->prop->pos.z; d = sqrtf(dx * dx + dz * dz);
        if (d < ALEC_TOPUP_RMIN * sc || d > ALEC_TOPUP_RMAX * sc) continue;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}
static s32 roomDrawn(s32 r) { s32 drawn[64], nd = bgCopyDrawnRoomsToList(drawn, 64); for (s32 k = 0; k < nd; k++) if (drawn[k] == r) return 1; return 0; }
/* the arrest top-up (single player, boosted Alec only; stock keeps the stock arrest) */
static void topupTick(ChrRecord *a)
{
    ChrRecord *o = chrFindByLiteralId(OURU_CHR);
    for (s32 i = 0; i < 6; i++) if (s_newProp[i] && A.t - s_newT[i] >= 3) {   /* seen on screen right after the spawn? */
        ChrRecord *n = s_newProp[i]->chr;
        if (n && (n->chrflags & CHRFLAG_HAS_BEEN_ON_SCREEN)) { A.topupInView++; printf("ge: alec: topup chr 0x%x was on screen within 3 ticks of its spawn\n", n->chrnum); }
        s_newProp[i] = NULL; }
    if (!boostWanted() || !a->prop || (a->flags2 & 1) || !inFight(a)) return;
    if (!o || !o->model || !o->prop) return;
    if (s_ouruT < 0) s_ouruT = A.t;
    if (A.t - s_ouruT < ALEC_TOPUP_T) return;
    if (!s_topup) { s_topup = 1; printf("ge: alec: arrest top-up starts %.1f s after Ourumov appeared (squad alive %d)\n", (A.t - s_ouruT) / (f32)TPS, squadAlive()); }
    if (A.t - s_topupLast < TPS / 2) return;
    s_topupLast = A.t;
    {
        u8 used[512] = { 0 };
        for (s32 i = 0; i < 6; i++) {
            s32 id = ESC_LO + i, pad, list = 0x415 + (0x419 - 0x401) + i; ChrRecord *c = chrFindByLiteralId(id); AIRecord *ai; PropRecord *np; PadRecord *p;
            if (c && c->model && c->prop && !chrIsDead(c)) continue;
            pad = hiddenPad(a, used);
            if (pad < 0) { A.topupFail++; continue; }
            used[pad >> 3] |= 1 << (pad & 7);
            p = &g_CurrentSetup.pads[pad];
            ai = ailistFindById(list);
            if (!ai) { A.topupFail++; continue; }
            if (c && c->model) c->chrnum = (s16)(0x3e00 + i);   /* the corpse gives the number back (stock ai_41 would wait for it to fade) */
            np = chrSpawnAtCoord(ALEC_SQUAD_BODY, -1, &p->pos, p->stan, atan2f(a->prop->pos.x - p->pos.x, a->prop->pos.z - p->pos.z), (AIListRecord *)ai, 0);
            if (!np || !np->chr) { if (c && c->model) c->chrnum = (s16)id; A.topupFail++; continue; }
            np->chr->chrnum = (s16)id;   /* before ai_41 looks again; its list sets the same number and the surround pad */
            A.topups++; s_newProp[i] = np; s_newT[i] = A.t;
            if (roomDrawn(p->stan->room)) A.topupInView++;
            printf("ge: alec: topup chr 0x%x at pad %d room %d, %.0f from Alec (drawn rooms checked)\n", id, pad, p->stan->room, distXZ(np, a->prop) / SC());
        }
    }
}
void portArkAlecTick(void)
{
    ChrRecord *c;
    s32 dt = g_ClockTimer > 0 ? g_ClockTimer : 0;
    if (!portArkLive() || !portArkFull()) { s_alec = NULL; return; }
    A.t += dt;
    c = alec(); s_alec = c;
    if (!c) return;
    if (A.stockSpeed == -999) { A.stockSpeed = c->speedrating; A.stockAcc = c->accuracyrating; }
    if (A.spawnT < 0) for (s32 i = 0x44; i <= 0x48; i++) { ChrRecord *g = chrFindByLiteralId(ARKS3_CHR_F + i); if (g && g->model) { A.spawnT = A.t; break; } }
    if (alecDbg() && inFight(c) && (A.t / 60) != ((A.t - dt) / 60)) { ChrRecord *o = chrFindByLiteralId(OURU_CHR);
        printf("ge: alec: fight t %d squad alive %d Ourumov %.0f (exists %d)\n", A.t, squadAlive(), o && o->model && o->prop ? distXZ(o->prop, c->prop) / SC() : -1.0f, o && o->model ? 1 : 0); }
    topupTick(c);
    if (inFight(c)) { if (A.fightT < 0) A.fightT = A.t; }
    else if (A.fightT >= 0 && A.endT < 0 && (c->flags2 & 1)) A.endT = A.t;
    /* attack episodes (reaction: attack start -> first shot), counted stock and boosted alike */
    if (c->actiontype == ACT_ATTACK && s_prevAct != ACT_ATTACK && inFight(c)) { s_attStart = A.t; s_attShot = 0; }
    s_prevAct = c->actiontype;
    if (!boostOn(c)) {
        if (s_speedSet) { c->speedrating = (s8)A.stockSpeed; s_speedSet = 0; }
        A.on = 0; return;
    }
    A.on = 1;
    if (!s_speedSet) { c->speedrating = ALEC_SPEEDRATING; s_speedSet = 1; }
    if (c->actiontype != ACT_ATTACK) return;
    c->aimendcount = 0;   /* snap the aim */
    {
        u32 ty = c->act_attack.attacktype; ChrRecord *t = (ty & TARGET_CHR) ? chrFindByLiteralId((s32)c->act_attack.entityid) : NULL;
        if (ty & TARGET_BOND) return;
        if (((ty & TARGET_CHR) && (!enemyOk(c, t) || ((A.t / 6) != ((A.t - dt) / 6) && !fireLine(c, &c->prop->pos, t, 0)))) || (ty & TARGET_PAD)) {
            ChrRecord *n = pickTarget(c);
            if (n && n != t) { c->act_attack.attacktype = (ty & ~(TARGET_PAD | TARGET_COMPASS | TARGET_FRONT_OF_CHR)) | TARGET_CHR;
                     c->act_attack.entityid = n->chrnum; A.retargets++; t = n; ty = c->act_attack.attacktype; }
        }
        if ((ty & TARGET_AIM_ONLY) && (ty & TARGET_CHR) && enemyOk(c, t) && s_attStart >= 0 && A.t - s_attStart >= ALEC_AIM_TICKS) {
            if (actor_fire_or_aim_at_target_update(c, ty & ~(TARGET_AIM_ONLY | TARGET_DONTTURN), t->chrnum)) A.early++;
        }
    }
}

/* chraction.c chrlvFireWeaponRelated: a fired round, muzzle + direction. Returns the soldier's prop when the round
 * connects (direction turned onto it; chraction puts the hit there instead of the stock floor-walk result), else NULL */
PropRecord *portArkAlecShot(ChrRecord *self, coord3d *from, coord3d *dir)
{
    s_forced = NULL; s_forcedRail = 0; s_eval = NULL;
    {   /* GM-18: the finale's balcony ambush - Alec's one round per room-65 guard flies straight at him (port_ark_fin_p2.c) */
        extern PropRecord *facend_p2_alec_round(ChrRecord *self, f32 *from, f32 *dir);
        PropRecord *fp = facend_p2_alec_round(self, from ? from->f : NULL, dir ? dir->f : NULL);
        if (fp) return fp;
    }
    {   /* GM-25 (t914u): Alec the companion - his rounds at the guard he engages (port_ark_fin_p1.c) */
        extern PropRecord *facend_p1_buddy_round(ChrRecord *self, f32 *from, f32 *dir);
        PropRecord *bp = facend_p1_buddy_round(self, from ? from->f : NULL, dir ? dir->f : NULL);
        if (bp) return bp;
    }
    if (!self || self->chrnum != ALEC_CHR || !portArkLive() || !portArkFull()) return NULL;
    if (!inFight(self)) { A.otherShots++; return NULL; }
    A.shots++;
    if (A.spawnT >= 0 && A.firstShotT < 0) A.firstShotT = A.t;
    if (s_attStart >= 0 && !s_attShot) { s_attShot = 1; A.nAtt++; A.attLat += A.t - s_attStart; }
    if (s_killPending >= 0) { A.nKillLat++; A.killLat += A.t - s_killPending; s_killPending = -1; }
    /* stock mode measures the same open-line rounds (no forcing) so before/after hit rates compare */
    if (self->actiontype != ACT_ATTACK || !(self->act_attack.attacktype & TARGET_CHR) || (self->act_attack.attacktype & TARGET_BOND)) return NULL;
    {
        ChrRecord *t = chrFindByLiteralId((s32)self->act_attack.entityid); coord3d to; f32 d[3], l; s32 fl;
        if (boostWanted() && isEscort(t)) A.escortShots++;   /* rounds at squad members (spared ones get no hit) */
        if (!enemyOk(self, t)) return NULL;
        to = t->prop->pos;
        if (friendNearLine(from, &to)) { A.blockedFriend++; return NULL; }
        if (!(fl = fireLine(self, from, t, 1))) return NULL;
        A.valid++; s_eval = t->prop;
        if (alecDbg()) printf("ge: alec: open-line round at chr 0x%x squad t+%.1f s\n", t->chrnum, A.spawnT >= 0 ? (A.t - A.spawnT) / (f32)TPS : -1.0f);
        if (!boostWanted()) { if (fl == 2) A.rail++; return NULL; }
        if ((s32)(rnd() % 100u) >= ALEC_HIT_PCT) return NULL;
        d[0] = to.x - from->x; d[1] = to.y - from->y; d[2] = to.z - from->z; l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (!(l > 1.0f)) return NULL;
        dir->x = d[0] / l; dir->y = d[1] / l; dir->z = d[2] / l; A.straight++;
        if (fl == 2) { A.rail++; s_forcedRail = 1; }
        s_forced = t->prop;
        return t->prop;
    }
}
/* the ray's first prop (stanSavedColl_posData) - Bond must never be it while Alec fights */
void portArkAlecRay(ChrRecord *self, PropRecord *hit)
{
    if (!self || self->chrnum != ALEC_CHR || !hit || !inFight(self)) return;
    if (hit->type == PROP_TYPE_VIEWER) A.bondRay++;
}
/* before handles_shot_actors on a chr hit by Alec: the hit part */
s32 portArkAlecHitPart(ChrRecord *self, ChrRecord *victim, s32 part)
{
    if (!self || self->chrnum != ALEC_CHR || !victim || !inFight(self)) return part;
    A.hits++;
    if (s_eval && victim->prop == s_eval) A.validHits++;
    if (victim->chrnum == OURU_CHR) { A.ouruHits++; return part; }
    if (boostWanted() && enemyOk(self, victim) && (s32)(rnd() % 100u) < ALEC_HEAD_PCT) { A.head++; return HIT_HEAD; }
    return part;
}
/* GM-28 #2 (Rudi t977u): Alec's rounds hurt like Bond's - every guard takes 3 or 4 of his hits (3 + chrnum & 1),
 * never one (the head share, his item's raw damage at 007). The hit is a chest hit whose damage is set to
 * maxdamage / N; Bond's own hits on the same guard add as usual. Guards a finale package counts itself (boosted
 * maxdamage, the room-65 guards / jumpers) and Ourumov are left alone. Kills are logged with their hit count. */
#define ALEC_GM28_SLOTS 48
static struct { s16 num; s16 hits; } s_gh[ALEC_GM28_SLOTS];
static s32 s_ghKills, s_ghMin = 99, s_ghMax, s_ghOne, s_ghN;
static s32 ghSlot(ChrRecord *v, s32 make)
{
    s32 i;
    for (i = 0; i < s_ghN; i++) if (s_gh[i].num == v->chrnum) return i;
    if (!make) return -1;
    if (s_ghN < ALEC_GM28_SLOTS) { s_gh[s_ghN].num = v->chrnum; s_gh[s_ghN].hits = 0; return s_ghN++; }
    return -1;
}
static s32 isFinAlec(ChrRecord *self)
{
    return self && (self->chrnum == ALEC_CHR || self == facend_role_chr(FACEND_ROLE_ALEC));
}
s32 portArkAlecPreHit(ChrRecord *self, ChrRecord *victim, s32 part, s32 item)
{
    f32 mx, want, have;
    s32 n, k;
    if (!portArkLive() || !isFinAlec(self) || !victim || !victim->prop || victim->prop->type == PROP_TYPE_VIEWER) return part;
    if (victim->chrnum == OURU_CHR || victim == facend_role_chr(FACEND_ROLE_OURUMOV) || chrIsDead(victim) || victim->actiontype == ACT_DIE || victim->actiontype == ACT_DEAD) return part;
    if ((victim->chrflags & CHRFLAG_INVINCIBLE) || victim->maxdamage >= 999.0f) return part;
    if (part == HIT_GUN || part == HIT_HAT) return part;   /* the stock no-damage parts stay */
    mx = victim->maxdamage > 0.5f ? victim->maxdamage : 4.0f;
    n = 3 + (victim->chrnum & 1);
    want = mx / (f32)n * 1.001f;
    have = gunItemGetDestructionAmount((ITEM_IDS)item) * 2.0f;   /* HIT_CHEST below */
    victim->damage += want - have;
    k = ghSlot(victim, 1);
    if (k >= 0) s_gh[k].hits++;
    return HIT_CHEST;
}
void portArkAlecKillHits(s32 *kills, s32 *minHits, s32 *maxHits, s32 *oneShots)
{
    if (kills) *kills = s_ghKills;
    if (minHits) *minHits = s_ghKills ? s_ghMin : 0;
    if (maxHits) *maxHits = s_ghMax;
    if (oneShots) *oneShots = s_ghOne;
}
void portArkAlecKillHitsReset(void) { s_ghKills = 0; s_ghMin = 99; s_ghMax = 0; s_ghOne = 0; s_ghN = 0; }
void portArkAlecAfterHit(ChrRecord *self, ChrRecord *victim, s32 wasDead)
{
    if (isFinAlec(self) && victim && !wasDead && chrIsDead(victim)) {
        s32 k = ghSlot(victim, 0);
        if (k >= 0) {
            s32 h = s_gh[k].hits;
            s_ghKills++; if (h < s_ghMin) s_ghMin = h; if (h > s_ghMax) s_ghMax = h; if (h <= 1) s_ghOne++;
            printf("ge: alec: GM-28 kill: chr 0x%x down after %d of Alec's hits (maxdamage %.2f)\n", (u32)(u16)victim->chrnum, h, victim->maxdamage);
            s_gh[k] = s_gh[--s_ghN];
        }
    }

    if (!self || self->chrnum != ALEC_CHR || !victim || !inFight(self)) return;
    if (!wasDead && chrIsDead(victim)) { A.kills++; s_killPending = A.t;
        if (isEscort(victim)) A.squadKills++;
        if (alecDbg()) { ChrRecord *o = chrFindByLiteralId(OURU_CHR); printf("ge: alec: killed chr 0x%x at squad t+%.1f s (squad alive now %d, Ourumov %.0f)\n", victim->chrnum, (A.t - A.spawnT) / (f32)TPS, squadAlive(), o && o->prop ? distXZ(o->prop, self->prop) / SC() : -1.0f); } }
}
/* chraction.c, before a chr hit by Alec's round is applied: 1 = the round leaves this chr unhurt (a squad member he must
 * leave for the arrest; when they are all he can see, his stock rounds still fly at them, harmlessly) */
s32 portArkAlecSpare(ChrRecord *self, ChrRecord *victim)
{
    {   /* GM-18: a room-65 guard Alec's one round already killed takes no second (stock) hit */
        extern s32 facend_p2_alec_spare(ChrRecord *self, ChrRecord *victim);
        if (facend_p2_alec_spare(self, victim)) return 1;
    }
    if (!self || self->chrnum != ALEC_CHR || !victim || !boostOn(self)) return 0;
    if (!squadLocked(victim) || chrIsDead(victim)) return 0;
    A.spared++;
    return 1;
}
