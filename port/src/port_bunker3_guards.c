/* port_bunker3_guards.c - v27.1 Bunker 3 guards (see port_bunker3_guards.h). */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "game/prop.h"
#include "game/loadobjectmodel.h"
#include "game/stan.h"
#include "game/chrai.h"
#include "game/chraction.h"
#include "game/chr.h"
#include "game/model.h"
#include "game/player.h"
#include "port_bunker3.h"
#include "port_bunker3_npc.h"
#include "port_bunker3_guards.h"
#include "port_animext.h"
#include "port_animloop.h"   /* v28.3: loops from portAnimExtIsLoop */
#include "port_bunker3_hooks_v8.h"
#include "port_bunker3_npc_v8.h"   /* v8 (NPC bot plan v8): guards_v8.inc below */

extern void *memset(void *, int, size_t);
extern int strcmp(const char *, const char *);
extern float fabsf(float);
extern float atan2f(float, float);
extern f32 get_room_data_float2(void);
extern bool alarmIsActive(void);
extern bool chrGoToPad(ChrRecord *self, s32 padid, SPEED speed);
extern bool check_if_able_to_then_kneel(ChrRecord *self);
extern bool chrHasStoppedOrPatroling(ChrRecord *self);
extern void chrStopFiring(ChrRecord *self);
extern void chrlvIdleAnimationRelated(ChrRecord *self, f32 duration);
extern s32 g_ClockTimer;

#define B3GD_ARRIVE_BG 40.0f
#define B3GD_AMBUSH_BG 215.7f      /* 4 m */
#define B3GD_CIV_SEE_BG 1078.6f    /* 20 m: a civilian notices Bond (clear line) */
#define B3GD_TICKS 60

enum { S_INIT, S_CALM, S_STOP, S_SIT, S_WAKE, S_ALERT, S_CLAIMED, S_FLEE, S_DONE, S_LEASH, S_V8, S_SHIFT };   /* v8.6: + S_SHIFT (appended) */
typedef struct {
    s16 row, chrnum, state, cur, pads[B3N_MAXROUTE], target;
    s32 t;
    ChrRecord *c;
    /* v27.2 */
    s32 homeRoom, homePad, outT, leashT, radioT, radioDone, turn;
    B3NHeavy hv; s32 radioIn;   /* v27.3 */
    f32 baseVision, baseYaw;
    B3V8Gd v;                   /* v8 */
} B3Gd;
/* v28: the plan-v8 table (NPC bot a192467) already names the ef70147 doors, so no v27 alias here
 * (b3vNpcName / gen_aliases.py stay for the v27 tools only); every row lookup still goes through here */
static s32 npcPad(const char *n) { return portBunker3PadByName(n); }
static struct {
    s32 diff, n, first, props, now, radioCalled;
    s32 bunkLie;                /* v8.1: sleepers lie in the bunk (anims 52 + 53 both there), decided once at append */
    f32 s;
    B3Gd g[B3N_NROWS_MAX];
    B3V8World w;                /* v8 */
    struct { s16 g, s; s8 ph; u8 done; s32 t, next, floorPad, bunkPad, room; f32 bunkYaw; } sh;   /* v8.6 shift change */
} D;

static u8 kGdIdle[] = { label(0x00) ai_sleep goto_first(0x00) ai_list_end };

void b3gdReset(s32 diff) { memset(&D, 0, sizeof D); D.diff = diff; D.first = -1; D.s = get_room_data_float2(); }
s32 b3gdFirstWord(void) { return D.first; }
s32 b3gdCount(s32 *props) { if (props) *props = D.props; return D.n; }

static PadRecord *padRec(s32 id) { return isNotBoundPad(id) ? &g_CurrentSetup.pads[id] : (PadRecord *)&g_CurrentSetup.boundpads[getBoundPadNum(id)]; }
static f32 dxz(const coord3d *a, const coord3d *b) { f32 x = a->x - b->x, z = a->z - b->z; return sqrtf(x * x + z * z); }
static s32 nearPad(ChrRecord *c, s32 pad, f32 bg) {
    PadRecord *r;
    if (!c || !c->prop || pad < 0) return 0;   /* v28.1 */
    r = padRec(pad);
    return dxz(&c->prop->pos, &r->pos) < bg * D.s && fabsf(c->prop->pos.y - r->pos.y) < 150.0f * D.s;
}
static s32 roomOfChr(ChrRecord *c) { return c && c->prop && c->prop->stan ? c->prop->stan->room : -1; }
static s32 alive(ChrRecord *c) { return c && c->prop && c->model && c->actiontype != ACT_DIE && c->actiontype != ACT_DEAD; }
static void setAi(ChrRecord *c, s32 id) { c->ailist = ailistFindById(id); c->aioffset = 0; c->sleep = 0; }
static void setIdle(ChrRecord *c) { c->ailist = (AIRecord *)kGdIdle; c->aioffset = 0; c->sleep = 0; }
/* v8.1: the bound is the compiled enum (ids the Animation Bot delivered but Main has not merged give NULL = stock
 * fallback); B3GD_ANIM_COUNT only for the offline sim (test_sim.c, bunk anims 52/53) */
#ifndef B3GD_ANIM_COUNT
#define B3GD_ANIM_COUNT PORT_ANIMEXT_ANIM_COUNT
#endif
static ModelAnimation *ext(s32 id) { return id >= 0 && id < B3GD_ANIM_COUNT ? portAnimExtAnim(id) : NULL; }
/* v8.3: the Animation Bot's ids 60-68 (anim-v25fix f5daf31 60-63, aaddfbf 64, 44b3263 65/66, bc8586f 67/68; enum
 * names PORT_ANIMEXT_GUARD_*) are not in Main's enum yet (v28_2 c962a51 ends at 59). Until Main merges them ext()
 * gives NULL (bound = the compiled enum) and every user falls back to today's stock pose. extFr() also wants the
 * delivered frame count (ModelAnimation.unk04): an id that Main fills with another anim stays on the fallback too
 * (fail closed). check_v83.py pins ids, names and frame counts to the Animation Bot's commits. */
#define B3GD_ANIM_WORKBENCH 60        /* GUARD_WORKBENCH, loop 163 f, G9_workbench */
#define B3GD_ANIM_LOCKER_OPEN 61      /* GUARD_LOCKER_OPEN, 72 f, root 6.2 BG behind W1_locker */
#define B3GD_ANIM_LOCKER_RUMMAGE 62   /* GUARD_LOCKER_RUMMAGE, loop 120 f, where LOCKER_OPEN ended */
#define B3GD_ANIM_COLD_CORNER 63      /* GUARD_COLD_CORNER, loop 163 f, W2_coldcorner only */
#define B3GD_ANIM_MAPTABLE 64         /* GUARD_MAPTABLE, loop 163 f, B1_maptable */
#define B3GD_ANIM_BECKON 65           /* GUARD_BECKON, 66 f, anywhere (idle f0 -> idle f0) */
#define B3GD_ANIM_RADIO_EAR 66        /* GUARD_RADIO_EAR, 111 f, anywhere (idle f0 -> idle f0) */
#define B3GD_ANIM_LIGHTER_GIVE 67     /* GUARD_LIGHTER_GIVE, 112 f, v8.3.2: W1_talk1 on its pad (giver) */
#define B3GD_ANIM_LIGHTER_TAKE 68     /* GUARD_LIGHTER_TAKE, 112 f, v8.3.2: W1_talk2 on W1_lightgive_taker (taker) */
static ModelAnimation *extFr(s32 id, s32 frames) { ModelAnimation *a = ext(id); return a && a->unk04 == frames ? a : NULL; }
/* v8.3: LOCKER_OPEN / RUMMAGE need Main's locker door prop (portAnimExtLockerDoorAngle) and a recessed bay behind the
 * door (the 69a3545 lockers are solid boxes; the arm reaches 14.3 cm in, Animation Bot README). Off until Main has
 * both: build with -DB3GD_LOCKER_DOOR=1. Off = the W1 round stands at the locker in the stock pose as before. */
#ifndef B3GD_LOCKER_DOOR
#define B3GD_LOCKER_DOOR 0
#endif
/* v8.5: GUARD_SMOKE_LEAN 76 (Animation Bot, announced 12.11., not delivered yet): S3_smoker leans with his back on the
 * af45042 smoker crate (b3_meta smoker_spot: lean_gap 12 BG behind him along -look). Off until the anim is in Main's enum:
 * build with -DB3GD_SMOKE_LEAN=1 -DB3GD_SMOKE_LEAN_FRAMES=<delivered frame count> (no default: the count is never guessed;
 * extFr() fails closed on any other count). Off / not fitted = SMOKE_IDLE 54 as before. */
#define B3GD_ANIM_SMOKE_LEAN 76
#ifndef B3GD_SMOKE_LEAN
#define B3GD_SMOKE_LEAN 0
#endif
#if B3GD_SMOKE_LEAN && !defined(B3GD_SMOKE_LEAN_FRAMES)
#error "B3GD_SMOKE_LEAN=1 needs -DB3GD_SMOKE_LEAN_FRAMES (the delivered frame count of GUARD_SMOKE_LEAN 76)"
#endif
#ifndef B3GD_SMOKE_LEAN_FRAMES
#define B3GD_SMOKE_LEAN_FRAMES (-1)
#endif
/* v8.6: shift change (plan 7.5, Main 12.11.): the relief guard K1_guard1 (SA+) wakes a K1 sleeper (GUARD_WAKE_SLEEPER 78,
 * in sync with the sleeper's BUNK_WAKE 53), the woken one takes over his post, he lies down in the freed bunk
 * (BUNK_LIE_DOWN 77 -> BUNK_LIE 52) and is a sleeper from then on. 77 / 78 are not delivered yet: off until Main sets
 * -DB3GD_SHIFT_CHANGE=1 -DB3GD_ANIM_LIE_DOWN_FRAMES=<n> -DB3GD_ANIM_WAKE_SLEEPER_FRAMES=<n> (no defaults: counts never
 * guessed; extFr fails closed). Off: K1_guard1 stands guard in the barracks corner from SA (a plain quiet post). */
#define B3GD_ANIM_BUNK_LIE_DOWN 77
#define B3GD_ANIM_WAKE_SLEEPER 78
#ifndef B3GD_SHIFT_CHANGE
#define B3GD_SHIFT_CHANGE 0
#endif
#if B3GD_SHIFT_CHANGE && (!defined(B3GD_ANIM_LIE_DOWN_FRAMES) || !defined(B3GD_ANIM_WAKE_SLEEPER_FRAMES))
#error "B3GD_SHIFT_CHANGE=1 needs -DB3GD_ANIM_LIE_DOWN_FRAMES and -DB3GD_ANIM_WAKE_SLEEPER_FRAMES (delivered counts of 77 / 78)"
#endif
#ifndef B3GD_ANIM_LIE_DOWN_FRAMES
#define B3GD_ANIM_LIE_DOWN_FRAMES (-1)
#endif
#ifndef B3GD_ANIM_WAKE_SLEEPER_FRAMES
#define B3GD_ANIM_WAKE_SLEEPER_FRAMES (-1)
#endif
/* v8.3: a short step on the floor (the fit of the furniture anims, port_bunker3_npc_v8.h B3V8_FIT_*). The same as the
 * stock end of a magic move (chraction.c, segdistdone >= segdisttotal) and Main's chr placements (port_trainpatch.c
 * tpTeleChr, port_flood26.c): own collision off, the guard's volume at the new point free of objects / doors / Bond /
 * chrs / path blockers on a floor tile, then pos + stan, CHRFLAG_INIT, setsuboffset, chrDetectRooms. The tile must stay
 * in 'room' (the anchor pad's room). 0 = blocked, nothing moved. */
static s32 stepTo(ChrRecord *c, f32 x, f32 z, s32 room) {
    PropRecord *p = c ? c->prop : NULL; StandTile *t; coord3d q; s32 ok;
    if (!p || !p->stan || !c->model) return 0;
    t = p->stan;
    sub_GAME_7F03D058(p, FALSE);
    ok = stanTestVolume(&t, x, z, c->chrwidth, CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PLAYERS | CDTYPE_CHRS | CDTYPE_PATHBLOCKER, 0.0f, 1.0f) < 0 &&
         t && (room < 0 || t->room == room);
    if (ok) {
        q = p->pos; q.x = x; q.z = z;
        p->pos = q; p->stan = t; c->chrflags |= CHRFLAG_INIT;
        setsuboffset(c->model, &q);
        chrDetectRooms(c);
    }
    sub_GAME_7F03D058(p, TRUE);
    return ok;
}
static void actAnim(ChrRecord *c, ModelAnimation *a, s32 loop) {
    chrStopFiring(c);
    modelSetAnimation(c->model, a, 0, 0.0f, 0.5f, 16.0f);
    (void)loop;   /* v28.3: the loop comes from the anim itself (portAnimExtIsLoop, Animation Bot b5d2935), not the caller */
    portAnimExtStartLoop(c->model, a);
    c->chrflags &= ~CHRFLAG_02000000;
    c->actiontype = ACT_ANIM;
    c->act_anim.unk02c = 0; c->act_anim.holdLastFrame = 1; c->act_anim.playSfx = 0; c->act_anim.idleOnEnd = 0; c->act_anim.noTranslate = 0;
    c->sleep = 0;
}
static s32 animDone(ChrRecord *c, ModelAnimation *a) { return !a || objecthandlerGetModelAnim(c->model) != a || modelGetAnimFrame(c->model) >= modelGetAnimEndFrame(c->model) - 0.5f; }
static void face(ChrRecord *c, f32 yaw) { if (c->model) setsubroty(c->model, yaw); }
static void facePadLook(ChrRecord *c, s32 pad) { PadRecord *r; if (pad < 0) return; r = padRec(pad); if (r->look.x != 0.0f || r->look.z != 0.0f) face(c, atan2f(r->look.x, r->look.z)); }
/* v8.1: the Animation Bot delivered BUNK_LIE 52 (loop) / BUNK_WAKE 53 (anim-v25fix f31527a: chr root on the bunk pad,
 * ground = floor, facing the bunk pad look = foot end, wake ends standing beside the bunk). They go live by themselves
 * once Main merges them into the enum (ext() bound); until then the sleepers stand at their K1_sleeperN pad (stock
 * idle, low vision / hearing) as before. Spawn pad and init use the same decision (D.bunkLie, taken once at append). */
#define B3GD_ANIM_BUNK_LIE PORT_ANIMEXT_GUARD_BUNK_LIE     /* 52, v8.3: by name (in Main's enum since v28.1) */
#define B3GD_ANIM_BUNK_WAKE PORT_ANIMEXT_GUARD_BUNK_WAKE   /* 53 */
#define B3GD_BUNK_WAKE_SEC 6   /* 115 frames at speed 0.5 = 3.8 s, plus margin */
/* v28 (Rudi): no sniper cone in Bunker 3 (was v27.2: vision x2 inside +-30 deg) */
#ifndef B3GD_SNIPER_CONE
#define B3GD_SNIPER_CONE 0
#endif
static ModelAnimation *bunkLieAnim(void) { return ext(B3GD_ANIM_BUNK_LIE); }
static ModelAnimation *bunkWakeAnim(void) { return ext(B3GD_ANIM_BUNK_WAKE); }
/* v28.1 (Main, merge v8.1): one decision per row - anims there AND the bunk fits them (lower bunk, stand-up 52 BG on
 * the guard's left: K1_bunk1/3/5/7; portBunker3BunkPose on the designer frame). The bunk pad look is the HEAD
 * direction, so the chr faces the foot end: yaw = atan2(-head.x, -head.z) (Animation Bot placement), not the look. */
static s32 rowBunkLie(const B3NpcRow *r, f32 *yaw) {
    s32 bp;
    if (!D.bunkLie || b3nLiveBeh(r) != B3N_BUNK || (bp = npcPad(r->pad)) < 0) return 0;
    return portBunker3BunkPose(bp, yaw);
}

/* ------------------------------------------------------------------ setup records */
/* v8.3.2 (Main order 12.11.): runtime pad moves (port_bunker3_npc_v8_tbl.h kB3V8PadMoves, generated from verteilung_v8.py
 * PAD_MOVES) before any guard spawns on them; the designer data / ROM stay untouched. Only if the live pad still is at the
 * designer spot (or already at the new one: level restart), the new spot has a floor tile of the pad's room (as b3Bind in
 * port_bunker3.c) - else it stays (fail closed). x / z only; height and look are the designer's. */
static void padMoves(void) {
    for (s32 i = 0; i < g_b3v8NPadMoves; i++) {
        const B3V8PadMove *m = &g_b3v8PadMoves[i];
        s32 pad = npcPad(m->pad), room = portBunker3RoomByKey(m->room);
        if (pad < 0 || room < 0 || !(isNotBoundPad(pad))) { printf("bunker3: guards: pad move %s: pad / room missing\n", m->pad); continue; }
        PadRecord *pr = padRec(pad);
        f32 fx = m->from[0] * D.s, fz = m->from[1] * D.s, tx = m->to[0] * D.s, tz = m->to[1] * D.s;
        s32 atFrom = fabsf(pr->pos.x - fx) < 1.0f * D.s && fabsf(pr->pos.z - fz) < 1.0f * D.s;
        s32 atTo = fabsf(pr->pos.x - tx) < 0.01f * D.s && fabsf(pr->pos.z - tz) < 0.01f * D.s;
        if (atTo) continue;
        if (!atFrom) { printf("bunker3: guards: pad move %s: pad not at the designer spot (%.1f, %.1f); left\n", m->pad, pr->pos.x / D.s, pr->pos.z / D.s); continue; }
        coord3d q = pr->pos; q.x = tx; q.z = tz;
        u8 rooms[2] = { (u8)room, 0xff };
        StandTile *t = stanFindTileBelowPos(&q, rooms, NULL);
        if (!t || t->room != room) { printf("bunker3: guards: pad move %s: no floor of %s at (%.1f, %.1f); left\n", m->pad, m->room, m->to[0], m->to[1]); continue; }
        pr->pos = q; pr->stan = t;
        printf("bunker3: guards: pad %s moved to (%.1f, %.1f)\n", m->pad, m->to[0], m->to[1]);
    }
}
s32 b3gdAppend(const void *guardTpl, const void *weaponTpl, const void *hatTpl) {
    s32 skipped = 0;
    if (!guardTpl) { printf("bunker3: guards: no stock guard template; none placed\n"); return 0; }
    padMoves();
    D.bunkLie = bunkLieAnim() && bunkWakeAnim();
    if (D.bunkLie) printf("bunker3: guards: bunk anims 52/53 live: K1 sleepers lie in their bunks\n");
    for (s32 i = 0; i < g_b3NpcNRows && D.n < B3N_NROWS_MAX; i++) {
        const B3NpcRow *r = &g_b3NpcRows[i];
        const B3NpcType *t = b3nType(b3nLiveType(r));
        if (!b3nRowActive(r, D.diff)) continue;
        s32 pad = npcPad(b3nLiveBeh(r) == B3N_BUNK && !rowBunkLie(r, NULL) && r->alt ? r->alt : r->pad);
        if (pad < 0) { printf("bunker3: guards: pad %s missing; row skipped\n", r->pad); skipped++; continue; }
        u32 buf[64]; s32 n = sizepropdef((PropDefHeaderRecord *)guardTpl), w;
        if (n > 64) return D.n;
        memcpy(buf, guardTpl, n * 4);
        GuardRecord *g = (GuardRecord *)buf;
        s32 chrnum = B3GD_CHRNUM0 + i;
        s32 al = b3v8RowAlarm(i, D.diff);   /* v8 7.19: + the officer alarm from 00 */
        s32 ai = al ? GAILIST_SIMPLE_GUARD_ALARM_RAISER : GAILIST_SIMPLE_GUARD;
        g->chrnum = (u16)chrnum; g->PadID = (u16)pad;
        g->BodyID = (u16)(r->body >= 0 ? r->body : t->body);
        g->HeadID = t->head;
        g->AIListID = (u16)ai;
        g->Preset = (u16)(al ? portBunker3AlarmPad(al - 1) : 0xFFFF);
        g->chrpreset1 = 0xFFFF;
        g->health = t->hearing; g->ReactionTime = t->vision;
        g->bitflags = 0; g->Data = NULL;
        w = portBunker3AppendDefs(buf, n);
        if (w < 0) { printf("bunker3: guards: setup capacity; stopped at row %d\n", i); break; }
        if (D.first < 0) D.first = w;
        D.props++;
        if (t->weaponProp >= 0 && weaponTpl && (n = sizepropdef((PropDefHeaderRecord *)weaponTpl)) <= 64) {
            memcpy(buf, weaponTpl, n * 4);
            ObjectRecord *o = (ObjectRecord *)buf;
            o->obj = t->weaponProp; o->pad = chrnum; o->flags |= PROPFLAG_ASSIGNEDTOCHR; o->flags2 &= ~0xF0u;
            ((WeaponObjRecord *)buf)->weaponnum = (s8)t->item;
            if (portBunker3AppendDefs(buf, n) >= 0) D.props++;
        }
        if (t->hat >= 0 && hatTpl && (n = sizepropdef((PropDefHeaderRecord *)hatTpl)) <= 64) {
            memcpy(buf, hatTpl, n * 4);
            ObjectRecord *o = (ObjectRecord *)buf;
            o->obj = t->hat; o->pad = chrnum; o->flags |= PROPFLAG_ASSIGNEDTOCHR; o->flags2 &= ~0xF0u;
            if (portBunker3AppendDefs(buf, n) >= 0) D.props++;
        }
        B3Gd *d = &D.g[D.n++];
        d->row = (s16)i; d->chrnum = (s16)chrnum; d->state = S_INIT; d->target = -1;
        for (s32 k = 0; k < r->nroute && k < B3N_MAXROUTE; k++) d->pads[k] = (s16)npcPad(r->route[k]);
    }
    B3NpcCount cnt; b3nCountLive(D.diff, &cnt);   /* v28: B1_sniper is a rifle guard */
    printf("bunker3: guards: %d figures placed (+ prisoner = %d, plan %d), %d props (+ prisoner = %d, plan %d), %d rows skipped\n",
           D.n, D.n + 1, cnt.figures, D.props, D.props + 1, cnt.props, skipped);
    return D.n;
}

/* ------------------------------------------------------------------ v28.5.1 spawn fallback */
typedef struct { PadRecord *pad; coord3d *pos; StandTile **stan; } B3GdSpawnCtx;
static s32 spawnFits(void *ctx, f32 r) { B3GdSpawnCtx *c = ctx; return getposstan(&c->pad->pos, c->pad->stan, r, c->pos, c->stan) != 0; }
s32 b3gdSpawnFallback(const void *guardRec, void *padRec, void *pos, void *stan) {
    const GuardRecord *g = guardRec; B3GdSpawnCtx c; f32 r = -1.0f; B3Gd *d = NULL;
    if (!g || !padRec || !pos || !stan) return 0;
    for (s32 i = 0; i < D.n; i++) if (D.g[i].chrnum == (s16)g->chrnum && !D.g[i].c && D.g[i].state == S_INIT) { d = &D.g[i]; break; }
    if (!d || !((PadRecord *)padRec)->stan) return 0;   /* not one of ours (or already placed), or no floor: stock */
    c.pad = padRec; c.pos = pos; c.stan = stan;
    if (!b3rSpawnFallback(spawnFits, &c, &r)) return 0;
    printf("bunker3: guards: chr %d (%s) placed on pad %d with spawn radius %.0f (radius 20 blocked)\n", d->chrnum, g_b3NpcRows[d->row].pad, g->PadID, (double)r);
    return 1;
}

/* ------------------------------------------------------------------ stats */
void b3gdApplyType(void *chr, s32 type, s32 diff) {
    ChrRecord *c = chr; const B3NpcType *t = b3nType(type);
    if (!c || !t) return;
    chrSetMaxDamage(c, t->health);
    if (t->vest > 0.0f) chrAddHealth(c, t->vest);
    c->accuracyrating = t->accuracy; c->speedrating = t->speed;
    c->grenadeprob = diff >= 3 ? t->grenade007 : t->grenade;
    c->hearingscale = t->hearing / 1000.0f; c->visionrange = (f32)t->vision;
    if (t->civilian) c->chrflags |= CHRFLAG_COUNT_DEATH_AS_CIVILIAN;
}
static B3Gd *find(ChrRecord *c) { for (s32 i = 0; i < D.n; i++) if (D.g[i].c == c && c) return &D.g[i]; return NULL; }
s32 b3gdRingFree(void *chr) {
    B3Gd *d = find(chr);
    if (!d) return 1;
    const B3NpcRow *r = &g_b3NpcRows[d->row];
    if (b3nLiveType(r) == B3N_BOS || b3nLiveType(r) == B3N_ZIV) return 0;
    if (b3nLiveBeh(r) == B3N_BUNK && d->state != S_ALERT) return 0;   /* asleep */
    if (d->state == S_V8) return d->v.prev != S_ALERT;   /* v8: a calm guard busy with a v8 behaviour */
    return d->state == S_CALM || d->state == S_STOP || d->state == S_ALERT;
}
void b3gdClaim(void *chr) { B3Gd *d = find(chr); if (d) { if (d->state == S_V8) b3hFlashlightOff(d->chrnum); d->state = S_CLAIMED; } }
s32 b3gdLiveType(void *chr) { B3Gd *d = find(chr); return d ? b3nLiveType(&g_b3NpcRows[d->row]) : -1; }   /* v28.1 (Main move-anim hook) */
s32 b3gdBlind(void *chr) { B3Gd *d = find(chr); return d && b3nLiveBeh(&g_b3NpcRows[d->row]) == B3N_BUNK && (d->state == S_CALM || d->state == S_SIT); }

/* ------------------------------------------------------------------ tick */
static s32 noticed(ChrRecord *c) {
    return alarmIsActive() || (c->chrflags & CHRFLAG_WAS_DAMAGED) || chrCheckTargetInSight(c) || chrHeardTargetRecently(c) || chrSawTargetRecently(c);
}
static void alert(B3Gd *d, const B3NpcRow *r) {
    ChrRecord *c = d->c;
    c->visionrange = (f32)b3nType(b3nLiveType(r))->vision; c->hearingscale = b3nType(b3nLiveType(r))->hearing / 1000.0f;
    (void)r; setAi(c, b3v8RowAlarm(d->row, D.diff) ? GAILIST_SIMPLE_GUARD_ALARM_RAISER : GAILIST_STANDARD_GUARD);
    d->state = S_ALERT;
}
static void initOne(B3Gd *d, const B3NpcRow *r) {
    ChrRecord *c = d->c;
    b3gdApplyType(c, b3nLiveType(r), D.diff);
    { s32 al = b3v8RowAlarm(d->row, D.diff); c->padpreset1 = al ? portBunker3AlarmPad(al - 1) : -1; }
    s32 pad = portBunker3PadByName(b3nLiveBeh(r) == B3N_BUNK && r->alt ? r->alt : r->pad);   /* home: the floor pad */
    f32 bunkYaw = 0.0f;
    s32 bunkLie = rowBunkLie(r, &bunkYaw);   /* v8.1 / v28.1 */
    if (pad >= 0) facePadLook(c, pad);
    d->state = S_CALM;
    d->homeRoom = portBunker3RoomByKey(r->room); d->homePad = pad;
    d->baseVision = c->visionrange;
    if (pad >= 0) { PadRecord *pr = padRec(pad); d->baseYaw = (pr->look.x != 0.0f || pr->look.z != 0.0f) ? atan2f(pr->look.x, pr->look.z) : 0.0f; }
    if (r->turnEvery) { d->baseYaw = b3nTurnYaw(0, 0.0f, 0.0f, r); d->turn = -1; }   /* v27.4: pad look = the L2 look now; rest +Z, first tick sets the phase */
    switch (b3nLiveBeh(r)) {
    case B3N_SIT: {
        ModelAnimation *a = ext(PORT_ANIMEXT_GUARD_SIT_IDLE);
        setIdle(c); c->visionrange *= 0.5f;   /* plan v2 2.1: sitting vision x0.5 */
        if (a) actAnim(c, a, 1);
        if (pad >= 0) facePadLook(c, pad);    /* root x/z on the pad, chr on the floor, facing = look */
        d->state = S_SIT; break; }
    case B3N_BUNK:
        setIdle(c); c->visionrange = 0.0f; c->hearingscale *= 0.3f;   /* dozing: vision 0, hearing x0.3 */
        if (bunkLie) { actAnim(c, bunkLieAnim(), 1); face(c, bunkYaw); }   /* v8.1: root on the bunk pad, facing the foot end */
        break;
    case B3N_CIV: case B3N_FLEE: case B3N_AMBUSH:
        setIdle(c); break;
    case B3N_SNIPER:   /* v28: only O2_gallery (007); B1_sniper runs as POST (b3nLiveBeh) */
        check_if_able_to_then_kneel(c);
        break;
    }
}
/* v8.1: a sleeper that lies in the bunk sits up and stands beside it (BUNK_WAKE 53) before it fights; hit out of the
 * lie anim (damage anim running) or without the anims: at once, as before */
static void bunkWake(B3Gd *d, const B3NpcRow *r) {
    ChrRecord *c = d->c;
    if (bunkLieAnim() && c->actiontype == ACT_ANIM && objecthandlerGetModelAnim(c->model) == bunkLieAnim()) {
        actAnim(c, bunkWakeAnim(), 0); d->state = S_WAKE; d->t = D.now;
        printf("bunker3: guards: sleeper chr %d wakes up in its bunk\n", c->chrnum);
    } else alert(d, r);
}
#include "port_bunker3_guards_v8.inc"
static void tickOne(B3Gd *d) {
    const B3NpcRow *r = &g_b3NpcRows[d->row];
    ChrRecord *c = d->c;
    if (!alive(c)) { d->state = S_DONE; return; }
    switch (d->state) {
    case S_CALM: case S_STOP:
        if (b3nLiveBeh(r) == B3N_PATROL) {
            if (c->ailist != ailistFindById(GAILIST_SIMPLE_GUARD)) { d->state = S_ALERT; return; }   /* the stock list took over */
            if (d->state == S_STOP) {
                if (D.now - d->t >= r->stopSec * B3GD_TICKS) { d->state = S_CALM; d->cur = (s16)((d->cur + 1) % r->nroute); chrGoToPad(c, d->pads[d->cur], SPEED_WALK); }
                return;
            }
            s32 p = d->pads[d->cur];
            if (p < 0) return;
            if (nearPad(c, p, B3GD_ARRIVE_BG)) {
                if (!(d->cur == r->stopAt && r->stopSec) && v8PatrolArrive(d, r, p)) return;   /* v8 7.7: stop at every node / anchors */
                if (d->cur == r->stopAt && r->stopSec) {
                    d->state = S_STOP; d->t = D.now;
                    if (r->face) {
                        s32 fp = npcPad(r->face);
                        if (fp >= 0) {
                            PadRecord *a = padRec(p), *b = padRec(fp);
                            f32 from[3] = { a->pos.x, a->pos.y, a->pos.z }, to[3] = { b->pos.x, b->pos.y, b->pos.z };
                            chrlvIdleAnimationRelated(c, 16.0f);
                            face(c, b3nFaceYaw(from, to, r->faceAway));
                        }
                    }
                    return;
                }
                d->cur = (s16)((d->cur + 1) % r->nroute);
                chrGoToPad(c, d->pads[d->cur], SPEED_WALK);
            } else if (chrHasStoppedOrPatroling(c)) chrGoToPad(c, p, SPEED_WALK);
            return;
        }
        if (b3nLiveBeh(r) == B3N_BUNK) { if (noticed(c)) bunkWake(d, r); return; }
        if (b3nLiveBeh(r) == B3N_AMBUSH) {
            PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
            if ((bp && dxz(&bp->pos, &c->prop->pos) < B3GD_AMBUSH_BG * D.s) || alarmIsActive() || (c->chrflags & CHRFLAG_WAS_DAMAGED) || chrHeardTargetRecently(c)) alert(d, r);
            return;
        }
        if (b3nLiveBeh(r) == B3N_CIV || b3nLiveBeh(r) == B3N_FLEE) {
            PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
            s32 n = alarmIsActive() || (c->chrflags & CHRFLAG_WAS_DAMAGED) || chrHeardTargetRecently(c) ||
                    (bp && dxz(&bp->pos, &c->prop->pos) < B3GD_CIV_SEE_BG * D.s && chrCheckTargetInSight(c));
            if (!n) return;
            if (b3nLiveBeh(r) == B3N_FLEE && d->pads[0] >= 0) { d->state = S_FLEE; d->t = D.now; chrGoToPad(c, d->pads[0], SPEED_RUN); printf("bunker3: guards: civilian chr %d flees to %s\n", c->chrnum, r->route[0]); }
            else if (chrTrySurrender(c)) { d->state = S_DONE; printf("bunker3: guards: civilian chr %d surrenders\n", c->chrnum); }
            return;
        }
        return;   /* posts, snipers: the stock lists */
    case S_SIT:
        if (c->actiontype != ACT_ANIM) { alert(d, r); return; }   /* hit out of the seat */
        if (noticed(c)) {
            ModelAnimation *a = ext(PORT_ANIMEXT_GUARD_SIT_WAKE_ALERT);
            if (a) { actAnim(c, a, 0); d->state = S_WAKE; d->t = D.now; } else alert(d, r);
        }
        return;
    case S_WAKE:
        {   /* v8.1: sitters SIT_WAKE_ALERT (3 s cap), sleepers BUNK_WAKE (B3GD_BUNK_WAKE_SEC cap) */
            s32 bunk = b3nLiveBeh(r) == B3N_BUNK;
            if (animDone(c, bunk ? bunkWakeAnim() : ext(PORT_ANIMEXT_GUARD_SIT_WAKE_ALERT)) || D.now - d->t > (bunk ? B3GD_BUNK_WAKE_SEC : 3) * B3GD_TICKS) { chrlvIdleAnimationRelated(c, 16.0f); alert(d, r); }
        }
        return;
    case S_FLEE:
        if (nearPad(c, d->pads[0], B3GD_ARRIVE_BG) || D.now - d->t > 20 * B3GD_TICKS) { if (chrTrySurrender(c)) d->state = S_DONE; }
        else if (chrHasStoppedOrPatroling(c)) chrGoToPad(c, d->pads[0], SPEED_RUN);
        return;
    }
}
/* ------------------------------------------------------------------ v27.2 */
/* wake a calm guard (radio call): sitters stand up first, civilians are not called */
static s32 wake(B3Gd *d) {
    const B3NpcRow *r = &g_b3NpcRows[d->row];
    ModelAnimation *a;
    s32 resp = b3nRadioResponse(r);
    if (!alive(d->c) || resp == B3N_RADIO_NONE) return resp;
    if (resp == B3N_RADIO_HOLD) { d->radioIn = 1; return resp; }   /* v27.3: heavy stays at its MG, stock post list, leash untouched */
    switch (d->state) {
    case S_SIT:
        if ((a = ext(PORT_ANIMEXT_GUARD_SIT_WAKE_ALERT))) { actAnim(d->c, a, 0); d->state = S_WAKE; d->t = D.now; } else alert(d, r);
        break;
    case S_CALM: case S_STOP:
        if (b3nLiveBeh(r) == B3N_BUNK) bunkWake(d, r); else alert(d, r);   /* v8.1 */
        break;
    case S_V8:   /* v8: a calm guard busy with a v8 behaviour */
        if (d->v.prev != S_ALERT) v8Alert(d);
        break;
    case S_SHIFT:   /* v8.6: in the shift change: wakes like any calm guard; v8Shift() handles the other one */
        v8ShiftWake(d);
        break;
    }
    return resp;
}
static void radioCall(B3Gd *from) {
    s32 n = 0, hold = 0;
    f32 m = 53.93f * D.s;
    for (s32 i = 0; i < D.n; i++) {
        B3Gd *d = &D.g[i];
        if (d == from || !alive(d->c) || (d->state != S_SIT && d->state != S_CALM && d->state != S_STOP && !(d->state == S_V8 && d->v.prev != S_ALERT))) continue;
        if (!b3nRadioReaches(dxz(&d->c->prop->pos, &from->c->prop->pos) / m, g_b3NpcRows[d->row].room)) continue;
        s32 rs = wake(d);
        n += rs == B3N_RADIO_ALERT; hold += rs == B3N_RADIO_HOLD;
    }
    D.radioCalled = 1;
    printf("bunker3: guards: G6 radio call (chr %d): %d guards alerted, %d heavy guards hold their MG (voice 8 m + G wing); no siren, no alarm for the prisoner / O3\n", from->c->chrnum, n, hold);
}
/* runs every tick for calm and alerted guards: leash, sniper cone, radio, turning post */
static void v2Tick(B3Gd *d, s32 dt) {
    const B3NpcRow *r = &g_b3NpcRows[d->row];
    ChrRecord *c = d->c;
    AIRecord *simple = ailistFindById(GAILIST_SIMPLE_GUARD);
    s32 rin = d->radioIn; d->radioIn = 0;
    if (b3nLiveType(r) == B3N_HVY && (d->state == S_ALERT || d->state == S_CALM) && b3nHeavyStep(&d->hv, d->homeRoom, roomOfChr(c), rin, dt) && d->homePad >= 0) {
        setIdle(c); chrGoToPad(c, d->homePad, SPEED_RUN); d->state = S_LEASH; d->leashT = D.now; d->outT = 0;
        printf("bunker3: guards: heavy chr %d left %s: back to its post\n", c->chrnum, r->room);
        return;
    }
    if (d->state == S_LEASH) {
        if (nearPad(c, d->homePad, B3GD_ARRIVE_BG) || D.now - d->leashT > 20 * B3GD_TICKS) {
            facePadLook(c, d->homePad); setAi(c, GAILIST_SIMPLE_GUARD); d->state = S_ALERT;   /* fights from its post again */
        } else if (chrHasStoppedOrPatroling(c)) chrGoToPad(c, d->homePad, SPEED_RUN);
        return;
    }
    {   /* v28: dark rooms (all lamps shot): vision x0.4 / 0.5 / 0.5 / 0.6 (NPC plan v7 7.15) */
        extern f32 portB3vVisionFactor(void *chr);
        s32 b = b3nLiveBeh(r);
        if (b != B3N_SIT && b != B3N_BUNK && (d->state == S_CALM || d->state == S_ALERT) && d->baseVision > 0.0f)
            c->visionrange = d->baseVision * portB3vVisionFactor(c);
    }
#if B3GD_SNIPER_CONE   /* v28: off - the v27.2 cone is out of Bunker 3; b3nConeVision stays generic */
    if (b3nLiveType(r) == B3N_SNP && c->model) {
        PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
        if (bp) c->visionrange = b3nConeVision(d->baseVision, getsubroty(c->model), bp->pos.x - c->prop->pos.x, bp->pos.z - c->prop->pos.z);
    }
#endif
    if (!d->radioDone && !strcmp(r->pad, B3N_RADIO_PAD) && c->ailist != simple && d->state != S_INIT && !(d->state == S_V8 && d->v.prev != S_ALERT)) {   /* v8: kGdIdle of a calm v8 behaviour is no alert */
        if (!d->radioT) d->radioT = D.now;
        else if (D.now - d->radioT >= B3N_RADIO_TICKS) { d->radioDone = 1; radioCall(d); }
    }
    if (r->turnEvery && d->state == S_CALM && c->ailist == simple && c->actiontype == ACT_STAND) {
        s32 ph = b3nTurnPhase(D.now, r->turnEvery, r->turnSec);
        if (ph != d->turn) { PadRecord *pr = d->homePad >= 0 ? padRec(d->homePad) : NULL; d->turn = ph; face(c, b3nTurnYaw(ph, pr ? pr->look.x : 0.0f, pr ? pr->look.z : 0.0f, r)); }   /* v27.4: look = live kB3WPads look */
    }
}
void b3gdTick(s32 now) {
    D.now = now;
    for (s32 i = 0; i < D.n; i++) {
        B3Gd *d = &D.g[i];
        if (!d->c) {
            d->c = chrFindByLiteralId(d->chrnum);
            if (!d->c) { if (d->state == S_INIT && now > 5 * B3GD_TICKS) { d->state = S_DONE; printf("bunker3: guards: chr %d did not spawn\n", d->chrnum); } continue; }
        }
        if (d->state == S_INIT) { if (d->c->model) initOne(d, &g_b3NpcRows[d->row]); continue; }
        if (d->state == S_CLAIMED || d->state == S_DONE) { if (!alive(d->c)) d->state = S_DONE; continue; }
        if (!alive(d->c)) { if (d->state == S_V8) b3hFlashlightOff(d->chrnum); d->state = S_DONE; continue; }
        if (!D.w.ready) v8Ready();
        v8TouchRoom(d);   /* v8.1 */
        v2Tick(d, g_ClockTimer);
        if (d->state == S_SHIFT) continue;   /* v8.6: driven by v8Shift() below */
        if (d->state == S_V8) { v8Tick(d); continue; }   /* v8 */
        if (d->state == S_ALERT) { v8AlertTick(d); continue; }
        if (d->state == S_LEASH) continue;
        tickOne(d);
        /* v8: a post's stock list took over (posts stay S_CALM in tickOne): count it as alerted */
        if (d->state == S_CALM && b3nLiveBeh(&g_b3NpcRows[d->row]) == B3N_POST && d->c->ailist != (AIRecord *)kGdIdle &&
            d->c->ailist != ailistFindById(v8CalmListId(d))) { d->state = S_ALERT; continue; }
        if (d->state == S_CALM || d->state == S_STOP || d->state == S_SIT) v8CalmTick(d);
    }
    if (D.w.ready) v8Radio();
    if (D.w.ready) v8Light();   /* v8.3.2 lighter pair 67/68 */
    if (D.w.ready) v8Shift();   /* v8.6 shift change 7.5 */
}

/* v27.2: the alarm a raiser is at right now (0-based), -1 none: the reinforcement's target */
s32 b3gdRaiserAlarm(void) {
    for (s32 i = 0; i < D.n; i++) {
        const B3NpcRow *r = &g_b3NpcRows[D.g[i].row];
        s32 ap;
        s32 al = b3v8RowAlarm(D.g[i].row, D.diff); (void)r;
        if (!al || !alive(D.g[i].c) || (ap = portBunker3AlarmPad(al - 1)) < 0) continue;
        if (nearPad(D.g[i].c, ap, 2.0f * 53.93f)) return al - 1;
    }
    return -1;
}
s32 b3gdRadioCalled(void) { return D.radioCalled; }
