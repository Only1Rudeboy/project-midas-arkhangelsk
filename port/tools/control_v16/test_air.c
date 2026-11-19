/* control_v16 offline real-ROM test: "the air runs out" (port/src/port_control16.c).
 * NOT the game. Real Control setup (pads, waypoints, waygroups, bound pads,
 * door records) and stan from the ROM at Control's scale, the real stock route
 * finder (chraction.c chrlvStanPathRelated + padhalllv.c waypointFindRoute),
 * the real chrSpawnAtCoord with the v16 hook, the real stan floor line.
 * Natalya's run is simulated along the route the game plans (chrGoToPad is the
 * one stand-in: it records the order and the test moves her). */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/stan.h"
#include "game/padhalllv.h"
#include "game/bg.h"
#include "game/player.h"
#include "game/initanitable.h"
#include "bondaicommands.h"
extern s32 romfileSetupConvert(u8 *, u32, const char *, const u8 *);
extern s32 romfileStanConvert(u8 *, u32, const char *, const u8 *);
extern s32 init_pathtable_something(PadRecord *, char *, StandTile **);
extern s32 g_portStanFromRom;
extern void stanDetermineEOF(void *, s32, void *); extern void stanLoadFile(void *); extern void setLevelScale(f32);
extern waypoint *chrlvStanPathRelated(coord3d *, StandTile *);
extern PropRecord *chrSpawnAtCoord(s32 bodynum, s32 headnum, coord3d *pos, StandTile *stan, f32 angle, AIListRecord *ailist, s32 spawnflags);
/* the module under test */
extern void portControl16Tick(void);
extern s32 portControl16BlockSpawn(void);
extern s32 portControl16AiHold(ChrRecord *chr);
extern s32 portControl16Route(coord3d *from, StandTile *fromStan, PadRecord *to, f32 *len, s32 *hasDoor, f32 *doorAt, coord3d *doorPt, s32 *npts);
extern s32 portControl16Stats(s32 *choked, s32 *spawnBlocked, s32 *natState, f32 *routeLen, s32 *natFar, s32 *natHasDoor, f32 *doorAt, f32 *travelled);
extern const char *portControl16NatStateName(s32 st);
extern s32 portControl16ObjectivesFailed(void);
extern s32 portControl16RoutePads(coord3d *from, StandTile *fromStan, PadRecord *to, s32 *pads, s32 max);
extern s32 portControl16BorisStats(s32 *state, s32 *pad, s32 *line, s32 *nmon);
extern s32 portControl16Driven(ChrRecord *chr);
extern s32 portControl16Replots(void);
enum { B_IDLE = 0, B_RUN, B_HANDED, B_GONE, B_UNTOUCHED };
enum { N_IDLE = 0, N_RUN, N_SAFE, N_DEAD, N_UNTOUCHED };

static s32 nfail, npass;
static void check(s32 ok, const char *what) { if (ok) { npass++; printf("PASS %s\n", what); } else { nfail++; printf("FAIL %s\n", what); } }

/* ---------------------------------------------------------------- world */
stagesetup g_CurrentSetup;
f32 padScale; f32 get_room_data_float2(void) { return padScale; }
u32 g_PortHwWork[4096];
void ge_dbg_vec(const char *t, const f32 *v, s32 n) {}
void *portAllocHigh(u32 n) { return calloc(1, n); }
char *tokenFind(s32 i, const char *s) { return NULL; }
void portConLogf(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); }
static s32 np;
static void *rf(const char *p, u32 *n) { FILE *f = fopen(p, "rb"); void *b; if (!f) { perror(p); exit(2); } fseek(f, 0, 2); *n = ftell(f); rewind(f); b = malloc(*n); if (fread(b, 1, *n, f) != *n) exit(2); fclose(f); return b; }

/* game state the module reads */
ChrRecord *g_ChrSlots; s32 g_NumChrSlots;
s32 objectiveregisters1;
s32 display_upper_text_window;
struct player *g_CurrentPlayer; static struct player tplayer;
s32 g_ClockTimer = 1;
static u8 tanims[0x10000]; struct animation_table_data *ptr_animation_table = (struct animation_table_data *) tanims;
static s32 tstage = LEVELID_CONTROL;
s32 lvlGetCurrentStageToLoad(void) { return tstage; }
/* control_v14 accessors (port_controlpatch.c; checked there by the v14 harness) */
static s32 tairOut, texitPad = 168;
s32 portControlAirOut(void) { return tairOut; }
s32 portControlExitPad(void) { return texitPad; }
s32 portControlSafeRoom(void) { return texitPad >= 0 && g_CurrentSetup.pads[168].stan ? g_CurrentSetup.pads[168].stan->room : -1; }
/* stand-ins with the game's contracts */
/* v17.1: c16Choke asks the Animation Bot callbacks (port_animext.c, tested in
 * anim_converter test.sh: 007 = death_choke_wild 96/149, else death_neck 87/203).
 * Here they return the stock entry and count the calls. */
static s32 tchokeCb[3];
struct ModelAnimation *portAnimChokeDeathAnim(void) { tchokeCb[0]++; return (struct ModelAnimation *) &ptr_animation_table->data[PTR_ANIM_death_neck]; }
f32 portAnimChokeDeathThud1(void) { tchokeCb[1]++; return 87.0f; }
f32 portAnimChokeDeathThud2(void) { tchokeCb[2]++; return 203.0f; }
static s32 tnumFree;   /* chrSpawnAtCoord's first call: 0 free slots -> NULL */
s32 chrGetNumFree(void) { tnumFree++; return 0; }
static s32 tstop, tdrop, tkills, tciv, ttops, tgoto, tgotoPad, tgotoRefuse; static char ttop[256];
static struct { void *anim; s32 flip; f32 start, speed, merge; s32 domerge; s32 n; } tanim;
void chrStopFiring(ChrRecord *c) { tstop++; }
/* v25: the run ends through the real chrlvMergeKneelToStand (wallcount uses the game RNG) */
static u32 trand;
u32 randomGetNext(void) { return trand += 7u; }
PropRecord *chrGetEquippedWeaponProp(ChrRecord *c, GUNHAND h) { return NULL; }   /* unarmed: idle_unarmed */
static s32 tidle;
void modelSetAnimation(Model *m, ModelAnimation *a, s32 flip, f32 start, f32 speed, f32 merge)
{ tanim.anim = a; tanim.flip = flip; tanim.start = start; tanim.speed = speed; tanim.merge = merge; tanim.domerge = 0; tanim.n++; tidle++; }
void modelSetAnimLooping(Model *m, f32 loopframe, f32 loopmerge) {}
void modelSetAnimEndFrame(Model *m, f32 endframe) {}
void chrDropItems(ChrRecord *c) { tdrop++; }
void increment_num_kills_display_text_in_MP(void) { tkills++; }
void inc_cur_civilian_casualties(void) { tciv++; }
void modelSetAnimationWithMerge(Model *m, ModelAnimation *a, s32 flip, f32 start, f32 speed, f32 merge, s32 domerge)
{ tanim.anim = a; tanim.flip = flip; tanim.start = start; tanim.speed = speed; tanim.merge = merge; tanim.domerge = domerge; tanim.n++; }
void hudmsgTopShow(char *s) { ttops++; snprintf(ttop, sizeof ttop, "%s", s); display_upper_text_window++; }
static s32 tlangSlot;
static s32 tlangHist[8], tnlang;
u8 *langGet(s32 slot) { static char b[64]; tlangSlot = slot; if (tnlang < 8) tlangHist[tnlang++] = slot; snprintf(b, sizeof b, "[text 0x%04x]", slot); return (u8 *) b; }
bool chrGoToPad(ChrRecord *c, s32 pad, SPEED sp) { tgoto++; tgotoPad = pad; c->actiontype = ACT_GOPOS; return TRUE; }   /* v16 must not need it */
s32 chrlvStanRoomRelated(ChrRecord *c, coord3d *p, StandTile *t) { return 0; }      /* "is the segment in rendered rooms": offline no */
void chrlvSetGoposSegDistTotal(ChrRecord *c, struct waydata *w, coord3d *p) {}
/* Boris's stock lists (Control setup ai_16 = 0x411 at the computer, ai_17 = 0x412 his escape), copied from UsetupcontrolZ.c */
static u8 tBorisPc[] = {
    guard_flags_set_on(0x00080000) label(0x06) ai_sleep if_guard_and_bond_within_line_of_sight(0x2c) goto_first(0x06) label(0x2c)
    guard_try_facing_target(0x0100, 0x0000, 0x2c) label(0x2c) label(0x0e) ai_sleep if_guard_distance_to_bond_less_than(0x3200, 0x2c) goto_first(0x0e)
    label(0x2c) text_print_top(0x2220) local_timer_reset_start label(0x0a) ai_sleep if_local_timer_greater_than(0xf00000, 0x2c) goto_first(0x0a)
    label(0x2c) if_guard_is_on_screen(0x2c) goto_next(0x55) label(0x2c) guard_play_animation(0x4200, 0x0000, 0x1400, 0x04, 0x10) label(0x0b) ai_sleep
    if_guard_has_stopped_moving(0x2c) goto_first(0x0b) label(0x2c) guard_try_spawning_item(0xbf00, 0x04, 0x00000000, 0x2c) label(0x2c)
    guard_play_animation(0x4100, 0x1500, 0x2800, 0x04, 0x10) label(0x0c) ai_sleep if_guard_has_stopped_moving(0x2c) goto_first(0x0c) label(0x2c)
    chr_drop_all_held_items(0xfd) text_print_top(0x1c20) label(0x2c) local_timer_reset_start label(0x0d) ai_sleep if_local_timer_greater_than(0x1e0000, 0x2c)
    goto_first(0x0d) label(0x2c) text_print_top(0x1920) guard_surrenders label(0x08) ai_sleep if_guard_has_stopped_moving(0x55) if_guard_is_on_screen(0x36)
    goto_next(0x55) label(0x36) goto_first(0x08) label(0x55) jump_to_ai_list(0xfd, 0x1204) ai_list_end };
static u8 tBorisEsc[] = {
    label(0x04) if_chr_dying_or_dead(0xfd, 0x08) text_print_top(0x1a20) guard_sprints_to_pad(0xe500) label(0x0a) ai_sleep if_guard_has_stopped_moving(0x2c)
    goto_first(0x0a) label(0x2c) if_chr_distance_to_pad_less_than(0xfd, 0x1e00, 0xe500, 0x2c) goto_first(0x04) label(0x2c)
    objective_bitfield_set_on(0x00000200) guard_remove_fade label(0x08) ai_sleep goto_first(0x08) ai_list_end };
static u8 tNoEsc[] = { label(0x04) ai_sleep goto_first(0x04) ai_list_end };
AIRecord *ailistFindById(s32 id) { return id == 0x0412 ? (AIRecord *) tBorisEsc : id == 0x0411 ? (AIRecord *) tBorisPc : NULL; }
s32 chraiitemsize(u8 *l, s32 o)
{
#define TSZ(n) case n##_ID: return n##_LENGTH;
    switch (l[o]) {
    TSZ(guard_flags_set_on) TSZ(label) TSZ(ai_sleep) TSZ(if_guard_and_bond_within_line_of_sight) TSZ(goto_first) TSZ(guard_try_facing_target)
    TSZ(if_guard_distance_to_bond_less_than) TSZ(text_print_top) TSZ(local_timer_reset_start) TSZ(if_local_timer_greater_than) TSZ(if_guard_is_on_screen)
    TSZ(goto_next) TSZ(guard_play_animation) TSZ(if_guard_has_stopped_moving) TSZ(guard_try_spawning_item) TSZ(chr_drop_all_held_items) TSZ(guard_surrenders)
    TSZ(jump_to_ai_list) TSZ(if_chr_dying_or_dead) TSZ(guard_sprints_to_pad) TSZ(if_chr_distance_to_pad_less_than) TSZ(objective_bitfield_set_on)
    TSZ(guard_remove_fade) TSZ(ai_list_end)
    default: printf("FAIL test: AI command 0x%02x has no size here\n", l[o]); return -1; }
#undef TSZ
}
/* no live portal graph offline: every 3D line is "not traceable" -> the stock floor line (real stan.c) decides */
/* the stan floor line asks for the props of the rooms it crosses: none here (no prop collision offline) */
static s16 tnoProps[1] = { -1 }; s16 *ptr_list_object_lookup_indices = tnoProps; void roomGetProps(s32 *rooms) {}
f32 room_data_float1 = 1.0f;
bg_portal_data_entry *g_BgPortals; s_room_info g_BgRoomInfo[256]; s32 g_MaxNumRooms; bg_room_data *ptr_bgdata_room_fileposition_list;

/* ---------------------------------------------------------------- chrs */
#define NCHR 8
static ChrRecord tchr[NCHR]; static PropRecord tprop[NCHR]; static Model tmodel[NCHR];
static void tChr(s32 i, s32 chrnum, s32 body, s32 pad)
{
    memset(&tchr[i], 0, sizeof tchr[i]); memset(&tprop[i], 0, sizeof tprop[i]);
    tchr[i].chrnum = chrnum; tchr[i].bodynum = body; tchr[i].model = &tmodel[i]; memset(&tmodel[i], 0, sizeof tmodel[i]); tmodel[i].playspeed = 1.0f; tchr[i].prop = &tprop[i];
    tchr[i].actiontype = ACT_STAND; tchr[i].maxdamage = 4.0f; tchr[i].chrheight = 185.0f;
    tprop[i].type = PROP_TYPE_CHR; tprop[i].chr = &tchr[i];
    tprop[i].pos = g_CurrentSetup.pads[pad].pos; tprop[i].stan = g_CurrentSetup.pads[pad].stan;
    tchr[i].ground = tprop[i].pos.y;
}
static void tClear(void) { for (s32 i = 0; i < NCHR; i++) { memset(&tchr[i], 0, sizeof tchr[i]); tchr[i].chrnum = -1; } }
static PropRecord tbondprop;
static void tBondAt(s32 pad) { tbondprop.pos = g_CurrentSetup.pads[pad].pos; tbondprop.pos.y += 60.0f * padScale; tbondprop.stan = g_CurrentSetup.pads[pad].stan; }

/* the stock run action (chrlvTickGoPos) as far as v16 uses it: head for waypoints[curindex] (its pad) or, at
 * NULL, targetpos; arrive -> chrlvActGoposIncCurIndex (curindex < 3: ++, else the stock RE-PLAN) / ACT_STAND.
 * speed: world units a tick. Counts the stock re-plans (v16 must never cause one) and the distance run. */
static s32 treplan; static f32 tran;
static void tMove(ChrRecord *c, f32 speed)
{
    f32 left = speed; s32 guard = 0;
    while (left > 0 && c->actiontype == ACT_GOPOS && guard++ < 64)
    {
        waypoint *w = c->act_gopos.waypoints[c->act_gopos.curindex];
        coord3d *t = w ? &g_CurrentSetup.pads[w->padID].pos : &c->act_gopos.targetpos; StandTile *ts = w ? g_CurrentSetup.pads[w->padID].stan : c->act_gopos.target;
        f32 dx = t->x - c->prop->pos.x, dz = t->z - c->prop->pos.z, d = sqrtf(dx * dx + dz * dz);
        if (d <= left)
        {
            c->prop->pos.x = t->x; c->prop->pos.z = t->z; c->prop->stan = ts; left -= d; tran += d;
            if (!w) { c->actiontype = ACT_STAND; break; }
            if (c->act_gopos.curindex < 3) c->act_gopos.curindex++; else { treplan++; c->act_gopos.curindex = 1; }
        }
        else { c->prop->pos.x += dx / d * left; c->prop->pos.z += dz / d * left; tran += left; left = 0; }
    }
}
static f32 xz(const coord3d *a, const coord3d *b) { f32 x = a->x - b->x, z = a->z - b->z; return sqrtf(x * x + z * z); }
static void tTicks(s32 n, ChrRecord *nat, f32 speed) { for (s32 i = 0; i < n; i++) { portControl16Tick(); if (nat) tMove(nat, speed); if (display_upper_text_window > 0 && i % 120 == 0) display_upper_text_window = 0; } }
static void tTicks2(s32 n, ChrRecord *a, ChrRecord *b, f32 speed) { for (s32 i = 0; i < n; i++) { portControl16Tick(); if (a) tMove(a, speed); if (b) tMove(b, speed * 1.3f); if (display_upper_text_window > 0 && i % 120 == 0) display_upper_text_window = 0; } }
static void tFresh(void)
{   /* a new stage: leave Control for a tick, come back */
    tairOut = 0; tstage = LEVELID_TRAIN; portControl16Tick(); tstage = LEVELID_CONTROL; portControl16Tick();
    tClear(); objectiveregisters1 = 0; display_upper_text_window = 0; ttops = 0; tgoto = 0; tanim.n = 0; texitPad = 168; treplan = 0; tran = 0.0f; tnlang = 0;
}

/* ---------------------------------------------------------------- Natalya scenarios */
static s32 natScenario(const char *name, s32 pad, s32 move, f32 speed, s32 ticks, s32 *outState, f32 *outRoute, s32 *outDoor, f32 *outDoorAt, f32 *outDist)
{
    s32 st, far, hasDoor, choked; f32 route, doorAt, trav; coord3d dpt = { { 0 } }; s32 npts; char what[200];
    tFresh(); tChr(0, 0, BODY_Natalya_Jungle_Fatigues, pad); tBondAt(pad);
    g_ChrSlots = tchr; g_NumChrSlots = NCHR;
    tairOut = 1;
    portControl16Tick();
    portControl16Stats(&choked, NULL, &st, &route, &far, &hasDoor, &doorAt, &trav);
    snprintf(what, sizeof what, "%s: held while running (AI hold on, other chrs never)", name);
    if (st == N_RUN) check(portControl16AiHold(&tchr[0]) && !portControl16AiHold(&tchr[1]), what);
    tTicks(ticks, move ? &tchr[0] : NULL, speed);
    portControl16Stats(&choked, NULL, &st, &route, &far, &hasDoor, &doorAt, &trav);
    if (portControl16Route(&g_CurrentSetup.pads[pad].pos, g_CurrentSetup.pads[pad].stan, &g_CurrentSetup.pads[168], &route, &hasDoor, &doorAt, &dpt, &npts))
        *outDist = hasDoor ? xz(&tchr[0].prop->pos, &dpt) / padScale : -1;
    else *outDist = -1;
    *outState = st; *outRoute = route; *outDoor = hasDoor; *outDoorAt = doorAt;
    printf("  %s: pad %d room %d: route %.0f units (%d waypoints), %s, first blast door %s%.0f; end: %s, ran %.0f (sim %.0f), %.0f from the door crossing, room %d, stock re-plans %d\n", name, pad,
           g_CurrentSetup.pads[pad].stan ? g_CurrentSetup.pads[pad].stan->room : -1, route, npts, far ? "far" : "close", hasDoor ? "at " : "none ", hasDoor ? doorAt : 0.0f,
           portControl16NatStateName(st), trav, tran / padScale, *outDist, tchr[0].prop->stan ? tchr[0].prop->stan->room : -1, treplan);
    return st;
}

/* ---- door audit: every door record the planned route crosses (same crossing as v16's blast-door test:
 * the door's closed leaf in xz, from its bound pad). AI-blocked = flags2 0x20000000 (chraction.c: guards
 * open a door on their way only without it); keyflags = Bond's key lock (propobj.c: Bond only). */
typedef struct { s32 n, ai, key, vert; s32 idx[16]; } TDoors;
static s32 tCross(const coord3d *a, const coord3d *b, BoundPadRecord *bp)
{
    f32 nx = bp->up.y * bp->look.z - bp->up.z * bp->look.y, nz = bp->up.x * bp->look.y - bp->up.y * bp->look.x, nl = sqrtf(nx * nx + nz * nz);
    f32 xm = (bp->bbox.xmin + bp->bbox.xmax) * 0.5f, ox, oz, p0x, p0z, p1x, p1z, rx, rz, qx, qz, den, tt, uu;
    if (nl > 1e-4f) { nx /= nl; nz /= nl; } else nx = nz = 0.0f;
    ox = bp->pos.x + nx * xm; oz = bp->pos.z + nz * xm;
    p0x = ox + bp->up.x * bp->bbox.ymin; p0z = oz + bp->up.z * bp->bbox.ymin; p1x = ox + bp->up.x * bp->bbox.ymax; p1z = oz + bp->up.z * bp->bbox.ymax;
    rx = b->x - a->x; rz = b->z - a->z; qx = p1x - p0x; qz = p1z - p0z; den = rx * qz - rz * qx;
    if ((den < 0.0f ? -den : den) < 1e-6f) return 0;   /* no fabsf: undeclared here (x87 -m32) */
    tt = ((p0x - a->x) * qz - (p0z - a->z) * qx) / den; uu = ((p0x - a->x) * rz - (p0z - a->z) * rx) / den;
    return tt >= 0.0f && tt <= 1.0f && uu >= 0.0f && uu <= 1.0f;
}
static s32 tRouteDoors(s32 pad, TDoors *o)
{
    waypoint *a, *b, *arr[128]; PadRecord *p = &g_CurrentSetup.pads[pad], *to = &g_CurrentSetup.pads[168]; s32 n, i, k; coord3d prev;
    memset(o, 0, sizeof *o);
    if (!p->stan || !(a = chrlvStanPathRelated(&p->pos, p->stan)) || !(b = chrlvStanPathRelated(&to->pos, to->stan))) return 0;
    n = waypointFindRoute(a, b, arr, 128); if (n <= 0) return 0;
    prev = p->pos;
    for (i = 0; i <= n; i++)
    {
        coord3d *next = (i < n && arr[i]) ? &g_CurrentSetup.pads[arr[i]->padID].pos : &to->pos; PropDefHeaderRecord *h; s32 di = 0;
        for (h = g_CurrentSetup.propDefs; h->type != PROPDEF_END; h = (PropDefHeaderRecord *) ((u32 *) h + sizepropdef(h)), di++)
        {
            DoorRecord *d = (DoorRecord *) h; s32 seen = 0;
            if (h->type != PROPDEF_DOOR || d->pad < 0 || !tCross(&prev, next, &g_CurrentSetup.boundpads[d->pad])) continue;
            for (k = 0; k < o->n && k < 16; k++) if (o->idx[k] == di) seen = 1;
            if (seen) continue;
            if (o->n < 16) o->idx[o->n] = di;
            o->n++; if (d->flags2 & PROPFLAG_DOOR_OPENTOFRONT) o->ai++; if (d->keyflags) o->key++; if (d->obj == PROP_VERTDOOR) o->vert++;
        }
        if (i >= n || !arr[i]) break;
        prev = *next;
    }
    return 1;
}
static DoorRecord *tDoorN(s32 di) { PropDefHeaderRecord *h = g_CurrentSetup.propDefs; while (di-- > 0) h = (PropDefHeaderRecord *) ((u32 *) h + sizepropdef(h)); return (DoorRecord *) h; }

int main(int argc, char **argv)
{
    u32 ss, sz; u8 *stan, *set; stagesetup R; s32 i;
    if (argc < 3) { fprintf(stderr, "usage: %s stan.bin setup.bin\n", argv[0]); return 2; }
    stan = rf(argv[1], &ss); set = rf(argv[2], &sz);
    romfileSetupConvert(set, sz, "UsetupcontrolZ", NULL); romfileStanConvert(stan, ss, "Tbg_arec_all_p_stanZ", NULL);
    g_portStanFromRom = 1; stanDetermineEOF(stan, 0, stan); stanLoadFile(stan);
    { f32 sc = 0.49886572f; setLevelScale(sc); padScale = 1.0f / sc; }
    for (i = 0; i < 10; i++) ((u32 *) &R)[i] = ((u32 *) set)[i] ? (u32) (set + ((u32 *) set)[i]) : 0;
    for (i = 0; R.pads[i].plink; i++) R.pads[i].plink = (char *) (set + (u32) R.pads[i].plink); np = i;
    for (i = 0; R.boundpads[i].plink; i++)
    {
        BoundPadRecord *b = &R.boundpads[i]; s32 k;
        b->plink = (char *) (set + (u32) b->plink);
        for (k = 0; k < 3; k++) b->pos.f[k] *= padScale;
        b->bbox.xmin *= padScale; b->bbox.xmax *= padScale; b->bbox.ymin *= padScale; b->bbox.ymax *= padScale; b->bbox.zmin *= padScale; b->bbox.zmax *= padScale;
    }
    for (i = 0; R.pathwaypoints[i].padID >= 0; i++) R.pathwaypoints[i].neighbours = (s32 *) (set + (u32) R.pathwaypoints[i].neighbours);
    for (i = 0; R.waypointgroups[i].neighbours; i++)
    { R.waypointgroups[i].neighbours = (s32 *) (set + (u32) R.waypointgroups[i].neighbours); R.waypointgroups[i].waypoints = (s32 *) (set + (u32) R.waypointgroups[i].waypoints); }
    for (i = 0; i < np; i++) { for (s32 k = 0; k < 3; k++) R.pads[i].pos.f[k] *= padScale; init_pathtable_something(&R.pads[i], R.pads[i].plink, &R.pads[i].stan); }
    g_CurrentSetup = R;
    printf("Control: %d pads, exit lift pad 168 in room %d, scale %.8f\n", np, g_CurrentSetup.pads[168].stan ? g_CurrentSetup.pads[168].stan->room : -1, 1.0f / padScale);
    check(np > 230 && g_CurrentSetup.pads[168].stan && g_CurrentSetup.pads[168].stan->room == 28, "ROM setup: exit lift pad 168 in room 28");
    tplayer.prop = &tbondprop; g_CurrentPlayer = &tplayer; tbondprop.type = PROP_TYPE_PLAYER;
    if (getenv("C16DUMP")) { PropDefHeaderRecord *h; s32 di = 0;
        for (h = g_CurrentSetup.propDefs; h->type != PROPDEF_END; h = (PropDefHeaderRecord *) ((u32 *) h + sizepropdef(h)), di++)
            if (h->type == PROPDEF_GUARD) { GuardRecord *g = (GuardRecord *) h; if (g->BodyID == BODY_Boris || g->AIListID == 0x411) {
                PadRecord *bp = &g_CurrentSetup.pads[g->PadID]; PropDefHeaderRecord *o; s32 oi = 0;
                printf("BORIS chr %d pad %d body %d ai 0x%x pos %.0f %.0f %.0f room %d\n", g->chrnum, g->PadID, g->BodyID, g->AIListID, bp->pos.x / padScale, bp->pos.y / padScale, bp->pos.z / padScale, bp->stan ? bp->stan->room : -1);
                for (o = g_CurrentSetup.propDefs; o->type != PROPDEF_END; o = (PropDefHeaderRecord *) ((u32 *) o + sizepropdef(o)), oi++) {
                    ObjectRecord *ob = (ObjectRecord *) o; coord3d *pp; f32 d;
                    if (o->type == PROPDEF_GUARD || o->type == PROPDEF_DOOR || ob->pad < 0) continue;
                    if (o->type < 1 || o->type > 0x30 || (ob->pad >= np && ob->pad < 10000) || ob->pad >= 10000 + 200) continue;
                    pp = ob->pad >= 10000 ? &g_CurrentSetup.boundpads[ob->pad - 10000].pos : &g_CurrentSetup.pads[ob->pad].pos;
                    d = xz(pp, &bp->pos) / padScale;
                    if (d < 400) printf("  obj #%d type %d model 0x%x pad %d dist %.0f flags 0x%x flags2 0x%x\n", oi, o->type, ob->obj, ob->pad, d, ob->flags, ob->flags2);
                } } } }
    tClear(); g_ChrSlots = tchr; g_NumChrSlots = NCHR;

    /* ---- 1. inert before the air is out / other levels */
    tFresh();
    tChr(0, 0, BODY_Natalya_Jungle_Fatigues, 227); tChr(1, 10, BODY_Russian_Soldier, 112); tBondAt(112); tprop[1].flags |= PROPFLAG_ONSCREEN;
    tTicks(600, NULL, 0);
    { s32 c, sb, st; portControl16Stats(&c, &sb, &st, NULL, NULL, NULL, NULL, NULL);
      check(c == 0 && st == N_IDLE && tchr[1].actiontype == ACT_STAND && tgoto == 0 && ttops == 0 && !portControl16AiHold(&tchr[0]), "air not out: nobody chokes, Natalya untouched, no text"); }
    { s32 f0 = tnumFree; check(chrSpawnAtCoord(0, -1, &g_CurrentSetup.pads[112].pos, g_CurrentSetup.pads[112].stan, 0, NULL, 0) == NULL && tnumFree == f0 + 1, "air not out: chrSpawnAtCoord takes the stock path"); }
    tairOut = 1; tstage = LEVELID_TRAIN; tTicks(60, NULL, 0); tstage = LEVELID_CONTROL;
    { s32 c; portControl16Stats(&c, NULL, NULL, NULL, NULL, NULL, NULL, NULL); check(c == 0 && tchr[1].actiontype == ACT_STAND, "other level: inert"); }

    /* ---- 2. spawn block */
    tFresh(); tairOut = 1;
    { s32 f0 = tnumFree, sb; PropRecord *r = chrSpawnAtCoord(0, -1, &g_CurrentSetup.pads[112].pos, g_CurrentSetup.pads[112].stan, 0, NULL, 0);
      portControl16Stats(NULL, &sb, NULL, NULL, NULL, NULL, NULL, NULL);
      check(r == NULL && tnumFree == f0 && sb >= 1, "air out: chrSpawnAtCoord refuses before touching a slot (every AI spawn, clone, v9 soldier)"); }
    tairOut = 0;
    { s32 f0 = tnumFree; chrSpawnAtCoord(0, -1, &g_CurrentSetup.pads[112].pos, g_CurrentSetup.pads[112].stan, 0, NULL, 0); check(tnumFree == f0 + 1, "air back (restart): spawns allowed again"); }

    /* ---- 3. soldiers: every one suffocates, seen or not; story characters never */
    tFresh();
    tChr(1, 10, BODY_Russian_Soldier, 106);   /* room 45, on screen */
    tChr(2, 11, BODY_Russian_Soldier, 109);   /* room 45, NOT on screen */
    tChr(3, 12, BODY_Russian_Soldier, 168);   /* exit lift, behind walls */
    tChr(4, 2, BODY_Boris, 103);              /* Boris: story character (no escape list here: untouched) */
    tChr(5, 13, BODY_Russian_Soldier, 98);    /* far away, off screen */
    tChr(6, 14, BODY_Trevelyan_Janus, 100);   /* Trevelyan: story character */
    tChr(7, 15, BODY_Russian_Soldier, 60);
    tBondAt(112);
    tprop[1].flags = tprop[4].flags = PROPFLAG_ONSCREEN;
    tairOut = 1; tTicks(1, NULL, 0);
    { s32 c; portControl16Stats(&c, NULL, NULL, NULL, NULL, NULL, NULL, NULL); check(c == 4, "first tick: 4 soldiers choke (C16_CHOKES_PER_TICK), the rest the next tick"); }
    tTicks(2, NULL, 0);
    check(tchr[1].actiontype == ACT_DIE && tchr[2].actiontype == ACT_DIE && tchr[3].actiontype == ACT_DIE && tchr[5].actiontype == ACT_DIE && tchr[7].actiontype == ACT_DIE,
          "every soldier suffocates: on screen, off screen, behind walls, far away");
    check(tanim.anim == (void *) &ptr_animation_table->data[PTR_ANIM_death_neck], "ACT_DIE with the stock choking anim (PTR_ANIM_death_neck)");
    check(tanim.speed == 0.5f && tanim.start == 0.0f && tanim.merge == 16.0f && tanim.domerge && tchr[1].act_die.thudframe1 == 87.0f && tchr[1].act_die.thudframe2 == 203.0f,
          "choke = the stock StruckAnim entry (speed 0.5, thuds 87/203, merge 16), full length (no end frame)");
    check(tchokeCb[0] > 0 && tchokeCb[0] == tchokeCb[1] && tchokeCb[1] == tchokeCb[2], "v17.1: the choke anim and both thud frames come from the animext callbacks (speed, merge, flip unchanged)");
    check(tchr[1].damage == tchr[1].maxdamage && tchr[1].sleep == 0 && tstop >= 1 && tdrop >= 1 && tkills >= 1, "stock death bookkeeping: damage = max, stop firing, drop items, kill count");
    check(tchr[4].actiontype == ACT_STAND && tchr[6].actiontype == ACT_STAND, "Boris and Trevelyan (story characters): never suffocated");
    { s32 n0 = tanim.n; tTicks(60, NULL, 0); check(tanim.n == n0, "a dying soldier is never choked twice"); }
    tChr(0, 16, BODY_Russian_Soldier, 106); tchr[0].chrflags |= CHRFLAG_COUNT_DEATH_AS_CIVILIAN;
    { s32 c0 = tciv; tTicks(2, NULL, 0); check(tchr[0].actiontype == ACT_DIE && tciv == c0 + 1, "a soldier appearing later (e.g. un-hidden) chokes too; civilian-counted: stock civilian casualty count"); }
    check(!portControl16ObjectivesFailed(), "no Natalya in this scene: objectives untouched");

    /* ---- 4. Natalya: route, far/close, blast door, safe, mission-failure path */
    { s32 st, door; f32 route, doorAt, dist;
      natScenario("main control room (hack spot)", 227, 1, 8.0f, 60 * 120, &st, &route, &door, &doorAt, &dist);
      check(route > 1500 && door && st == N_DEAD && tchr[0].actiontype == ACT_DIE && dist <= 41.0f, "main control room: far, runs and suffocates at the first blast door on her route");
      check(tanim.anim == (void *) &ptr_animation_table->data[PTR_ANIM_death_neck] && tchr[0].act_die.thudframe1 == 87.0f, "Natalya: the same stock choking death (stock death -> fade -> removed -> stock mission AI: 'Natalya has been killed!')");
      check(ttops >= 1 && tlangSlot == 0x202E && tgoto == 0, "her line is a normal top text (Larec.46); she runs without the stock chrGoToPad (no guard limit, no re-plan)");
      check(portControl16ObjectivesFailed(), "she aborted: every mission objective reports FAILED");
      check(treplan == 0 && tran / padScale <= route + 1.0f, "main room: the stock run action never re-planned; she ran no further than the shortest route");
      check(!portControl16AiHold(&tchr[0]), "dead: AI hold released");
      natScenario("first hack spot (room 88)", 225, 1, 8.0f, 60 * 120, &st, &route, &door, &doorAt, &dist);
      check(route > 1500 && door && st == N_DEAD && dist <= 41.0f, "room 88: far, suffocates at the first blast door");
      natScenario("arrival lift (room 91)", 224, 1, 8.0f, 60 * 120, &st, &route, &door, &doorAt, &dist);
      check(route > 1500 && st == N_DEAD, "arrival lift: far, suffocates");
      natScenario("room 18 (near the lift)", 193, 1, 8.0f, 60 * 60, &st, &route, &door, &doorAt, &dist);
      check(route <= 1500 && st == N_SAFE && tchr[0].prop->stan->room == 28 && tchr[0].actiontype != ACT_DIE, "close (room 18): she makes it into the exit lift room 28");
      check(tchr[0].actiontype == ACT_STAND && tchr[0].act_stand.prestand == 0 && tchr[0].act_stand.face_entitytype == 0
            && tchr[0].act_stand.face_entityid == 0 && tchr[0].act_stand.reaim == 0 && tchr[0].act_stand.turning == 2
            && tchr[0].act_stand.checkfacingwall == 0 && tchr[0].act_stand.wallcount >= 180 && tchr[0].act_stand.wallcount < 300
            && tidle > 0 && tanim.merge == 16.0f && tanim.anim == (void *) &ptr_animation_table->data[PTR_ANIM_idle_unarmed],
            "v25: safe in the lift = a real stand state (act_stand words reset, not the gopos leftovers; idle blend 16)");
      check(treplan == 0 && tran / padScale <= route + 1.0f && tran / padScale >= route - 60.0f, "room 18: run = the shortest route (no detour, no circling, no stock re-plan)");
      check(portControl16ObjectivesFailed(), "she aborted (even though she is safe): every objective FAILED");
      check(portControl16AiHold(&tchr[0]), "safe in the lift: she waits there (AI held)");
      check(ttops >= 1 && tlangSlot == 0x202E, "close: she says her line too (Larec.46)");
      natScenario("room 24 (lift lobby)", 165, 1, 8.0f, 60 * 60, &st, &route, &door, &doorAt, &dist);
      check(st == N_SAFE, "close (room 24): she makes it");
      natScenario("already in the lift", 168, 1, 8.0f, 120, &st, &route, &door, &doorAt, &dist);
      check(st == N_SAFE && tgoto == 0, "already in room 28: safe, no run");
      natScenario("main room, blocked (never moves)", 227, 0, 0.0f, 60 * 6, &st, &route, &door, &doorAt, &dist);
      check(st == N_DEAD, "blocked on the way (no progress for 4 s): suffocates where she is");
      natScenario("room 18, blocked", 193, 0, 0.0f, 60 * 6, &st, &route, &door, &doorAt, &dist);
      check(st == N_DEAD, "close but blocked (e.g. a locked door): suffocates where she is");
      /* fail closed */
      tFresh(); tChr(0, 0, BODY_Natalya_Jungle_Fatigues, 227); objectiveregisters1 = 0x100000; tairOut = 1; tTicks(120, NULL, 0); portControl16Stats(NULL, NULL, &st, NULL, NULL, NULL, NULL, NULL);
      check(st == N_UNTOUCHED && tgoto == 0 && !portControl16AiHold(&tchr[0]) && tchr[0].actiontype == ACT_STAND, "stock bit 0x100000 (she is safe): untouched");
      tFresh(); tChr(0, 0, BODY_Natalya_Jungle_Fatigues, 227); texitPad = -1; tairOut = 1; tTicks(120, NULL, 0); portControl16Stats(NULL, NULL, &st, NULL, NULL, NULL, NULL, NULL);
      check(st == N_UNTOUCHED && tgoto == 0 && ttops == 0 && !portControl16AiHold(&tchr[0]), "no exit lift pad: fail closed, stock AI keeps her");
      tFresh(); tChr(0, 0, BODY_Natalya_Jungle_Fatigues, 227); tchr[0].actiontype = ACT_DEAD; tairOut = 1; tTicks(120, NULL, 0); portControl16Stats(NULL, NULL, &st, NULL, NULL, NULL, NULL, NULL);
      check(st == N_UNTOUCHED && tgoto == 0, "Natalya already dead: nothing to do");
      /* at the PC (room 88): typing animation, scripted wait (sleep) -> she breaks off in the same tick */
      tFresh(); tChr(0, 0, BODY_Natalya_Jungle_Fatigues, 225); tchr[0].actiontype = ACT_ANIM; tchr[0].sleep = 90; tairOut = 1; tTicks(1, NULL, 0);
      portControl16Stats(NULL, NULL, &st, NULL, NULL, NULL, NULL, NULL);
      check(st == N_RUN && tchr[0].actiontype == ACT_GOPOS && tchr[0].sleep == 0 && portControl16AiHold(&tchr[0]) && xz(&tchr[0].act_gopos.targetpos, &g_CurrentSetup.pads[168].pos) < 1.0f,
            "at the PC (typing animation + scripted wait): she breaks off in the first tick and runs to pad 168, AI held");
      check(portControl16ObjectivesFailed(), "at the PC: every objective FAILED at once");
      tchr[0].actiontype = ACT_SURRENDER; tTicks(1, NULL, 0);
      check(tchr[0].actiontype == ACT_GOPOS, "any other action taking over (stock idle/scripted): the run restarts the next tick");
      tchr[0].actiontype = ACT_ARGH; tTicks(1, NULL, 0);
      check(tchr[0].actiontype == ACT_ARGH, "hit reaction: the stock reaction finishes first");
      tchr[0].actiontype = ACT_STAND; tTicks(1, &tchr[0], 8.0f);
      check(tchr[0].actiontype == ACT_GOPOS, "then she runs on at once");
      check(portControl16Driven(&tchr[0]) && !portControl16Driven(&tchr[1]), "her run is exempt from the stock 10-guards throttle (chrlvTickGoPos), nobody else's");
      tFresh(); tChr(0, 0, BODY_Natalya_Jungle_Fatigues, 227); tairOut = 1; tTicks(1, NULL, 0);
      { waypoint *a, *b = chrlvStanPathRelated(&g_CurrentSetup.pads[168].pos, g_CurrentSetup.pads[168].stan); s32 r0 = portControl16Replots();
        tTicks(30, &tchr[0], 8.0f); a = chrlvStanPathRelated(&tchr[0].prop->pos, tchr[0].prop->stan);
        waypointFindRoute(a, b, tchr[0].act_gopos.waypoints, MAX_CHRWAYPOINTS); tchr[0].act_gopos.curindex = 1;   /* the stock re-plot after a blocked move */
        tTicks(1, NULL, 0);
        check(portControl16Replots() == r0 + 1 && tchr[0].act_gopos.curindex == 0, "a stock re-plot (blocked move) is detected and she is put back on the shortest route");
        tTicks(60 * 20, &tchr[0], 8.0f); portControl16Stats(NULL, NULL, &st, NULL, NULL, NULL, NULL, NULL);
        check(st == N_DEAD && treplan == 0, "after the re-plot she runs on along the shortest route (to the first blast door)"); }
      tairOut = 0; tTicks(2, NULL, 0); portControl16Stats(NULL, NULL, &st, NULL, NULL, NULL, NULL, NULL);
      check(st == N_IDLE && !portControl16AiHold(&tchr[0]), "air state reset (restart): v16 off, her AI runs again");
    }

    /* ---- 5. route table (real route distance, first blast door) */
    { static const s32 pads[] = { 227, 112, 228, 225, 226, 220, 214, 224, 223, 210, 137, 100, 196, 193, 169, 165, 168, -1 };
      printf("route table (authored units, exit lift pad 168 room 28, breath 1500):\n");
      for (i = 0; pads[i] >= 0; i++)
      {
          f32 L, at; s32 d, n; coord3d pt; PadRecord *p = &g_CurrentSetup.pads[pads[i]];
          if (!portControl16Route(&p->pos, p->stan, &g_CurrentSetup.pads[168], &L, &d, &at, &pt, &n)) { printf("  pad %3d room %3d: no route\n", pads[i], p->stan ? p->stan->room : -1); continue; }
          printf("  pad %3d room %3d: %5.0f units, %2d waypoints, %s, first blast door %s\n", pads[i], p->stan ? p->stan->room : -1, L, n, L > 1500 ? "far  " : "close", d ? "yes" : "none");
      }
    }
    /* ---- 6. doors on the routes (locks) + 7. route length per start room (all pads) */
    { static const s32 rep[] = { 227, 225, 224, 193, 165, -1 }; s32 closeBad = 0, closeN = 0, farN = 0, noRoute = 0, aiFar = 0, j, totDoors = 0, totAi = 0, totKey = 0;
      static f32 rmin[256], rmax[256]; static s32 rn[256], rfar[256], rclose[256], rai[256];
      for (j = 0; j < 256; j++) { rmin[j] = 1e9f; rmax[j] = -1.0f; rn[j] = rfar[j] = rclose[j] = rai[j] = 0; }
      printf("doors on her route (AI-blocked = flags2 0x20000000, key = keyflags):\n");
      for (i = 0; rep[i] >= 0; i++)
      {
          TDoors dd; s32 k; tRouteDoors(rep[i], &dd);
          printf("  pad %3d room %3d: %d door(s), %d blast (vert), %d AI-blocked, %d key-locked:", rep[i], g_CurrentSetup.pads[rep[i]].stan->room, dd.n, dd.vert, dd.ai, dd.key);
          for (k = 0; k < dd.n && k < 16; k++) { DoorRecord *d = tDoorN(dd.idx[k]); printf(" [obj 0x%x pad %d flags2 0x%08x key 0x%x]", d->obj, d->pad, d->flags2, d->keyflags); }
          printf("\n");
      }
      for (i = 0; i < np; i++)
      {
          f32 L, at; s32 d, n, r; coord3d pt; TDoors dd; PadRecord *p = &g_CurrentSetup.pads[i];
          if (!p->stan) continue;
          r = p->stan->room & 255;
          if (!portControl16Route(&p->pos, p->stan, &g_CurrentSetup.pads[168], &L, &d, &at, &pt, &n)) { noRoute++; continue; }
          tRouteDoors(i, &dd); totDoors += dd.n; totAi += dd.ai; totKey += dd.key;
          rn[r]++; if (L < rmin[r]) rmin[r] = L; if (L > rmax[r]) rmax[r] = L;
          if (L > 1500) { rfar[r]++; farN++; if (dd.ai) aiFar++; } else { rclose[r]++; closeN++; if (dd.ai) { closeBad++; printf("  AI-BLOCKED door on a close route: pad %d room %d\n", i, r); } }
          rai[r] += dd.ai;
      }
      { PropDefHeaderRecord *h; s32 nd = 0, nai = 0, nkey = 0, nv = 0;
        for (h = g_CurrentSetup.propDefs; h->type != PROPDEF_END; h = (PropDefHeaderRecord *) ((u32 *) h + sizepropdef(h)))
            if (h->type == PROPDEF_DOOR) { DoorRecord *d = (DoorRecord *) h; nd++; nv += d->obj == PROP_VERTDOOR; nai += (d->flags2 & PROPFLAG_DOOR_OPENTOFRONT) != 0; nkey += d->keyflags != 0; }
        printf("  level: %d door records, %d blast doors (vert), %d AI-blocked, %d key-locked (Bond only)\n", nd, nv, nai, nkey);
        check(nd > 0 && nv > 0, "door records read from the ROM setup"); }
      printf("route length per start room (all %d pads, authored units, breath 1500):\n", np);
      for (j = 0; j < 256; j++) if (rn[j])
          printf("  room %3d: %2d pads, %5.0f..%5.0f, %s (far %d / close %d)%s\n", j, rn[j], rmin[j], rmax[j],
                 rfar[j] && rclose[j] ? "MIXED" : rfar[j] ? "far  " : "close", rfar[j], rclose[j], rai[j] ? ", AI-blocked door on the way" : "");
      printf("  %d routes: far %d, close %d, no route %d (fail closed: stock AI); doors crossed %d, AI-blocked %d (all on far routes: %d), key-locked %d (Bond only)\n",
             closeN + farN, farN, closeN, noRoute, totDoors, totAi, aiFar, totKey);
      { s32 mr = g_CurrentSetup.pads[227].stan->room & 255;
        check(rn[mr] > 0 && rclose[mr] == 0, "every pad of the main control room is far (> 1500): she suffocates");
        check(rn[18] > 0 && rfar[18] == 0 && rn[24] > 0 && rfar[24] == 0, "every pad of rooms 18 and 24 is close (<= 1500): she makes it"); }
      check(closeBad == 0, "no close route crosses a door the AI cannot open (no stuck choke where she should make it)");
      check(closeN + farN > 100, "route classified from every pad with a route");
    }
    /* ---- 8. Boris: breaks off, his line, sprints to his stock escape pad, stock list removes him; monitor blinks red */
    { static PropRecord tmonprop; PropDefHeaderRecord *h, *mh = NULL; f32 md = 1e9f; s32 st, pad, line, nmon, hand = -1, off = 0, nst;
      for (h = g_CurrentSetup.propDefs; h->type != PROPDEF_END; h = (PropDefHeaderRecord *) ((u32 *) h + sizepropdef(h)))
          if (h->type == PROPDEF_MONITOR) { ObjectRecord *o = (ObjectRecord *) h; f32 d; o->prop = NULL;
              if (o->pad < 10000) continue; d = xz(&g_CurrentSetup.boundpads[o->pad - 10000].pos, &g_CurrentSetup.pads[2].pos); if (d < md) { md = d; mh = h; } }
      for (off = 0; tBorisEsc[off] != ai_list_end_ID; off += chraiitemsize(tBorisEsc, off)) if (tBorisEsc[off] == objective_bitfield_set_on_ID) { hand = off; break; }
      check(mh != NULL && hand > 0, "ROM setup: a monitor at Boris's computer; his escape list's 'escaped' step (objective bit)");
      tmonprop.pos = g_CurrentSetup.boundpads[((ObjectRecord *) mh)->pad - 10000].pos; ((ObjectRecord *) mh)->prop = &tmonprop;
      printf("  Boris: setup pad 2 room %d, monitor %.0f units away, escape step at offset %d\n", g_CurrentSetup.pads[2].stan->room, md / padScale, hand);
      /* held up (surrendering), previously hit, Natalya at her PC */
      tFresh(); tChr(1, 2, BODY_Boris, 2); tchr[1].ailist = (AIRecord *) tBorisPc; tchr[1].aioffset = 40; tchr[1].actiontype = ACT_SURRENDER;
      tchr[1].damage = 1.0f; tchr[1].chrflags |= CHRFLAG_WAS_DAMAGED;
      tChr(0, 0, BODY_Natalya_Jungle_Fatigues, 225); tchr[0].actiontype = ACT_ANIM;
      tairOut = 1; tTicks(1, NULL, 0); portControl16BorisStats(&st, &pad, &line, &nmon);
      check(st == B_RUN && pad == 229 && tchr[1].actiontype == ACT_GOPOS && tchr[1].act_gopos.unk59 == SPEED_SPRINT && portControl16AiHold(&tchr[1]) && xz(&tchr[1].act_gopos.targetpos, &g_CurrentSetup.pads[229].pos) < 1.0f,
            "Boris held up / previously hit: breaks off in the first tick, SPRINTS to his stock escape pad 229, AI held");
      check(nmon == 1 && ((MonitorObjRecord *) mh)->Monitor.green <= 24 && ((MonitorObjRecord *) mh)->Monitor.red >= 110 && tchr[0].actiontype == ACT_GOPOS, "his monitor turns alarm red; Natalya breaks off too");
      { u8 r0 = ((MonitorObjRecord *) mh)->Monitor.red; tTicks(15, NULL, 0); check(((MonitorObjRecord *) mh)->Monitor.red != r0 && ((MonitorObjRecord *) mh)->Monitor.blue <= 24, "the monitor blinks (red / dark red, 4 changes a second)"); }
      tTicks2(60 * 30, &tchr[0], &tchr[1], 8.0f); nst = portControl16BorisStats(&st, NULL, NULL, NULL);
      check(tnlang >= 2 && tlangHist[0] == 0x202F && tlangHist[1] == 0x202E, "lines: Boris first (Larec.47), Natalya 3 s later (Larec.46), normal top texts");
      check(st == B_HANDED && tchr[1].ailist == (AIRecord *) tBorisEsc && tchr[1].aioffset == hand && !portControl16AiHold(&tchr[1]) && treplan == 0,
            "at his escape pad his stock escape list takes over at 'escaped' (objective bit 0x200, guard_remove_fade): he despawns as in stock");
      check(tchr[1].actiontype == ACT_STAND && tchr[1].act_stand.prestand == 0 && tchr[1].act_stand.face_entitytype == 0
            && tchr[1].act_stand.reaim == 0 && tchr[1].act_stand.turning == 2 && tchr[1].act_stand.wallcount >= 180 && tchr[1].act_stand.wallcount < 300,
            "v25: Boris at his pad = a real stand state (act_stand words reset before his escape list takes over)");
      printf("  Boris ran %.0f units, %d run start(s)\n", tran / padScale, nst);
      /* fail closed */
      tFresh(); tChr(1, 2, BODY_Boris, 2); tchr[1].ailist = (AIRecord *) tNoEsc; tairOut = 1; tTicks(90, NULL, 0); portControl16BorisStats(&st, NULL, &line, NULL);
      check(st == B_UNTOUCHED && line == 0 && tchr[1].actiontype == ACT_STAND && !portControl16AiHold(&tchr[1]) && tnlang == 0, "Boris without a stock escape list: fail closed, untouched, no line");
      tFresh(); tChr(1, 2, BODY_Boris, 2); tchr[1].ailist = (AIRecord *) tBorisPc; tchr[1].actiontype = ACT_DEAD; tairOut = 1; tTicks(90, NULL, 0); portControl16BorisStats(&st, NULL, &line, NULL);
      check(st == B_UNTOUCHED && line == 0, "Boris dead: nothing");
      tFresh(); tChr(1, 2, BODY_Boris, 2); tchr[1].ailist = (AIRecord *) tBorisEsc; tchr[1].aioffset = 9; tchr[1].actiontype = ACT_GOPOS; tairOut = 1; tTicks(1, NULL, 0); portControl16BorisStats(&st, &pad, NULL, NULL);
      check(st == B_RUN && pad == 229, "Boris already on his stock escape: v16 takes over the same way (shortest sprint, its line)");
      ((ObjectRecord *) mh)->prop = NULL;
    }
    /* ---- 9. her route: shortest through the waypoint graph, monotonic towards the lift; vs the stock planner */
    { static const s32 rep[] = { 225, 227, 112, 224, 193, 165, -1 }; static const char *const nm[] = { "PC room 88", "main room 45 (hack)", "main room 45", "arrival lift 91", "room 18", "room 24" };
      s32 allMono = 1, allShort = 1;
      for (i = 0; rep[i] >= 0; i++)
      {
          s32 pp[256], n = portControl16RoutePads(&g_CurrentSetup.pads[rep[i]].pos, g_CurrentSetup.pads[rep[i]].stan, &g_CurrentSetup.pads[168], pp, 256), j, k, mono = 1, dup = 0;
          f32 rem[257], L, at, stockL = 0; s32 d, nn; coord3d pt, prev; waypoint *a, *b, *arr[128]; s32 sn;
          portControl16Route(&g_CurrentSetup.pads[rep[i]].pos, g_CurrentSetup.pads[rep[i]].stan, &g_CurrentSetup.pads[168], &L, &d, &at, &pt, &nn);
          rem[n] = xz(&g_CurrentSetup.pads[pp[n - 1]].pos, &g_CurrentSetup.pads[168].pos);
          for (j = n - 1; j >= 1; j--) rem[j] = rem[j + 1] + xz(&g_CurrentSetup.pads[pp[j - 1]].pos, &g_CurrentSetup.pads[pp[j]].pos);
          rem[0] = rem[1];
          for (j = 1; j < n; j++) if (!(rem[j + 1] < rem[j])) mono = 0;
          for (j = 0; j < n; j++) for (k = j + 1; k < n; k++) if (pp[j] == pp[k]) dup = 1;
          a = chrlvStanPathRelated(&g_CurrentSetup.pads[rep[i]].pos, g_CurrentSetup.pads[rep[i]].stan); b = chrlvStanPathRelated(&g_CurrentSetup.pads[168].pos, g_CurrentSetup.pads[168].stan);
          sn = waypointFindRoute(a, b, arr, 128); prev = g_CurrentSetup.pads[rep[i]].pos;
          for (j = 0; j < sn && arr[j]; j++) { stockL += xz(&prev, &g_CurrentSetup.pads[arr[j]->padID].pos); prev = g_CurrentSetup.pads[arr[j]->padID].pos; }
          stockL += xz(&prev, &g_CurrentSetup.pads[168].pos);
          printf("  %-20s pad %3d: shortest %5.0f units over %2d waypoints (stock planner %5.0f over %2d), %s, %s, pads", nm[i], rep[i], L, n, stockL / padScale, j, mono ? "monotonic" : "NOT MONOTONIC", dup ? "REPEATS" : "no repeat");
          for (j = 0; j < n; j++) printf(" %d", pp[j]); printf("\n");
          if (!mono || dup || n <= 0) allMono = 0;
          if (L > stockL / padScale + 1.0f) allShort = 0;
      }
      check(allMono, "PC room, main room, arrival lift, rooms 18/24: every step strictly closer to the lift, no waypoint twice");
      check(allShort, "never longer than the stock planner's route (the shortest way)");
    }
    printf("ALL %d PASS, %d FAIL\n", npass, nfail);
    return nfail ? 1 : 0;
}
