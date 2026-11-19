/* port_bunker3_guards_v8.inc - NPC bot plan v8 (WACHEN_BUNKER3_PLAN_v8.md section 7): the new calm behaviour
 * of the Bunker 3 guards. Included by port_bunker3_guards.c (not compiled alone; the .inc suffix keeps it out of
 * the CMake *.c glob). Uses the helpers above the include (padRec, nearPad, setIdle, alert, ...).
 *
 * Rules that make it feel like GoldenEye:
 *  - everything is short (2..5 s), rare (25..45 s idles, 1 in 3 anchors) and ends at once when the guard sees or
 *    hears Bond, gets hit, sees a death or the siren runs (noticed() / chrSawDeath -> the stock lists);
 *  - no HUD, no voice, no new spawns; the stock GE anims carry it; missing new anims fall back to stock poses;
 *  - dodge (7.16) and cover (7.17) only on 007, at most twice / once per guard;
 *  - civilians, sleepers, the ambush and claimed (O7) guards are never touched.
 * Engine-free rules and tables: port_bunker3_npc_v8.[ch]. Hooks Main still builds: port_bunker3_hooks_v8.h. */
#include "port_bunker3_npc_v8.h"
#include "port_bunker3_hooks_v8.h"

enum { V8_NONE, V8_IDLE, V8_GO, V8_REACT, V8_LAMP, V8_LOOK, V8_EXAMINE, V8_ALARMANIM, V8_COVER, V8_COVERHOLD,
       V8_FLEE, V8_BACK, V8_TURN, V8_STOP, V8_ANCHOR, V8_FIT, V8_BECKON,     /* v8.3: + FIT, BECKON (appended) */
       V8_LWAIT, V8_LGIVE, V8_LTAKE,     /* v8.3.2: lighter pair (giver waits / gives, taker takes), appended */
       V8_XANIM, V8_LAMPGO };            /* v8.4: a reaction anim 69..75 runs; the lamp guard walks under the grate */
enum { FIT_ANCHOR = 1, FIT_HOME, FIT_LIGHT, FIT_LAMP };   /* v8.3: what a finished fit leads to (v8.3.2: + lighter, v8.4: + lamp spot) */
/* v8.4: what follows a reaction anim */
enum { XT_ALERT = 1, XT_LOOK, XT_SUSP, XT_TURNHOLD };
/* v8.4: Animation Bot ids (anim-v25fix bacf6ff / 9793cb7), literal like 60-68; frames in b3v8AnimFrames */
extern s32 plot_course_for_actor(ChrRecord *self, coord3d *arg1, StandTile *stan, SPEED speed);
#define B3GD_ANIM_AIM_UP 69
#define B3GD_ANIM_FLASHLIGHT_UP 70
#define B3GD_ANIM_LIMP 71
#define B3GD_ANIM_SHOULDER_HOLD 72
#define B3GD_ANIM_RELOAD 73
#define B3GD_ANIM_DUCK 74
#define B3GD_ANIM_HEAD_TURN 75
#define B3V8_LOCKER_BACK_BG 6.2f     /* v8.3: LOCKER_OPEN root 6.2 BG behind W1_locker (Animation Bot gen_b3idle LK_OFF (0, -6.2)) */
#define B3V8_BECKON_GO 88            /* v8.3: the colleague sets off when the 'come here' curls end (BECKON f44, speed 0.5) */
/* v8.6 shift change (7.5): first try 3..4.5 min into the level, retry 20 s, walk cap 40 s, bunk free 30 BG */
#ifndef B3V8_SHIFT_FIRST_SEC
#define B3V8_SHIFT_FIRST_SEC 180
#endif
#define B3V8_SHIFT_RETRY_SEC 20
#define B3V8_SHIFT_WALK_SEC 40
#define B3V8_SHIFT_FREE_BG 30.0f
enum { G_NONE, G_SEARCH, G_BODY, G_HUB, G_POST, G_ANCHOR, G_FETCH, G_ALARM, G_LIGHT };   /* v8.3.2: + G_LIGHT */
#define V8M (53.93f * D.s)   /* 1 m in world units */

static void v8Dark(B3Gd *d);
static void v8Back(B3Gd *d);   /* v8.6 */
static void v8LightFit(B3Gd *d, s32 ok);
static void v8LampUp(B3Gd *d, s32 ok);   /* v8.4 */
static s32 v8SideTurn(B3Gd *d, f32 x, f32 z, s32 then);
static s32 v8Duck(B3Gd *d);
static ModelAnimation *v8X(s32 id);
static void v8XStart(B3Gd *d, s32 id, s32 flip, s32 then, s32 loops);
static const B3NpcRow *v8r(B3Gd *d) { return &g_b3NpcRows[d->row]; }
static const B3V8Row *v8x(B3Gd *d) { return b3v8Row(d->row); }
static f32 v8rand(void) { return b3v8Rand(&D.w.seed); }
static s32 v8CalmListId(B3Gd *d) { return b3v8RowAlarm(d->row, D.diff) ? GAILIST_SIMPLE_GUARD_ALARM_RAISER : GAILIST_SIMPLE_GUARD; }
static s32 v8OnCalmList(B3Gd *d) { return d->c->ailist == ailistFindById(v8CalmListId(d)); }
/* calm = may start / continue a v8 behaviour */
static s32 v8IsCalm(B3Gd *d) {
    if (d->state == S_V8) return d->v.prev != S_ALERT && d->v.goal != G_ALARM && d->v.sub != V8_ALARMANIM;
    return d->state == S_CALM || d->state == S_STOP || d->state == S_SIT;
}
/* calm AND quiet right now: not noticing anything, not running a stock list errand (a Melder running to its alarm
 * keeps its calm list ALARM_RAISER while it runs). Only quiet guards start a v8 behaviour or get one. */
static s32 v8Quiet(B3Gd *d) {
    ChrRecord *c = d->c;
    if (!v8IsCalm(d) || noticed(c) || chrSawDeath(c)) return 0;
    if (d->state == S_V8 || d->state == S_SIT) return 1;
    if (b3nLiveBeh(v8r(d)) == B3N_PATROL) return c->ailist == ailistFindById(GAILIST_SIMPLE_GUARD);
    return c->ailist == ailistFindById(v8CalmListId(d)) && (c->actiontype == ACT_STAND || c->actiontype == ACT_ANIM || c->actiontype == ACT_KNEEL);
}
static s32 v8Fighter(B3Gd *d) {
    const B3NpcRow *r = v8r(d); s32 b = b3nLiveBeh(r);
    return b3nLiveType(r) != B3N_ZIV && b != B3N_CIV && b != B3N_FLEE && b != B3N_AMBUSH && b != B3N_BUNK;
}
/* may leave its pad: not heavy / boss / hold rows / posts far from the waynet */
static s32 v8Walker(B3Gd *d) {
    const B3NpcRow *r = v8r(d); const B3V8Row *x = v8x(d);
    return v8Fighter(d) && b3nLiveType(r) != B3N_HVY && b3nLiveType(r) != B3N_BOS && !(x && (x->hold || x->farWp));
}
/* walking distance estimate: floors count (Bunker 3 has 4 levels stacked; xz alone mixes them) */
static f32 v8Dist(const coord3d *a, const coord3d *b) { return dxz(a, b) + 3.0f * fabsf(a->y - b->y); }
static s32 v8SameFloor(const coord3d *a, const coord3d *b) { return fabsf(a->y - b->y) < 120.0f * D.s; }
static f32 v8YawTo(ChrRecord *c, f32 x, f32 z) { return atan2f(x - c->prop->pos.x, z - c->prop->pos.z); }
static void v8FaceTo(ChrRecord *c, f32 x, f32 z) { if (c->prop && (fabsf(x - c->prop->pos.x) > 1.0f || fabsf(z - c->prop->pos.z) > 1.0f)) face(c, v8YawTo(c, x, z)); }
static s32 v8AnimOver(ChrRecord *c) { return c->actiontype != ACT_ANIM || modelGetAnimFrame(c->model) >= modelGetAnimEndFrame(c->model) - 0.5f; }
static void v8StopAnim(ChrRecord *c) { if (c->actiontype == ACT_ANIM) chrlvIdleAnimationRelated(c, 16.0f); }
static B3Gd *v8ByChr(s32 chrnum) { for (s32 i = 0; i < D.n; i++) if (D.g[i].chrnum == chrnum) return &D.g[i]; return NULL; }
static s32 v8Dead(B3Gd *k) { return k->c && k->c->prop && k->c->model && !alive(k->c); }   /* a body lying in the level */
static s32 v8Bit(const u32 *m, s32 i) { return (m[i >> 5] >> (i & 31)) & 1; }
static void v8SetBit(u32 *m, s32 i) { m[i >> 5] |= 1u << (i & 31); }
static s32 v8HubPad(s32 room) { for (s32 i = 0; i < g_b3v8NHubs; i++) if (D.w.hubRoom[i] == room) return D.w.hubPad[i]; return -1; }

static void v8Ready(void) {
    D.w.ready = 1;
    D.w.seed = 0x0B3D0007u ^ (u32)(D.diff * 7919);
    for (s32 g = 0; g < g_b3v8NGrates; g++) {
        D.w.grateRoom[g] = portBunker3RoomByKey(g_b3v8Grates[g].room);
        D.w.grateSearch[g] = g_b3v8Grates[g].searchWp ? portBunker3PadByName(g_b3v8Grates[g].searchWp) : -1;
    }
    for (s32 i = 0; i < g_b3v8NCovers; i++) {
        s32 p = portBunker3PadByName(g_b3v8Covers[i].pad);
        D.w.coverPad[i] = p; D.w.coverRoom[i] = p >= 0 ? portBunker3RoomByKey(g_b3v8Covers[i].room) : -1;
        if (p >= 0) {
            PadRecord *pr = padRec(p);
            D.w.coverPos[i][0] = pr->pos.x / D.s; D.w.coverPos[i][1] = pr->pos.y / D.s; D.w.coverPos[i][2] = pr->pos.z / D.s;
            D.w.coverLook[i][0] = pr->look.x; D.w.coverLook[i][1] = pr->look.y; D.w.coverLook[i][2] = pr->look.z;
        }
    }
    for (s32 i = 0; i < g_b3v8NHubs; i++) { D.w.hubRoom[i] = portBunker3RoomByKey(g_b3v8Hubs[i].room); D.w.hubPad[i] = portBunker3PadByName(g_b3v8Hubs[i].hub); }
    for (s32 i = 0; i < g_b3v8NFlee; i++) { D.w.fleeRoom[i] = portBunker3RoomByKey(g_b3v8Flee[i].room); D.w.fleePad[i] = portBunker3PadByName(g_b3v8Flee[i].hub); }
    for (s32 i = 0; i < B3V8_MAXGD; i++) D.w.rowGd[i] = -1;
    D.w.radioGuard = -1;
    for (s32 i = 0; i < D.n; i++) {
        if (D.g[i].row < B3V8_MAXGD) D.w.rowGd[D.g[i].row] = (s16)i;
        if (!strcmp(g_b3NpcRows[D.g[i].row].pad, g_b3v8RadioPad)) D.w.radioGuard = i;
        D.g[i].v.next = D.now + b3v8IdleDelay(v8rand());
        D.g[i].v.tgtPad = D.g[i].v.tgtChr = D.g[i].v.grate = -1;
        D.g[i].v.traceT = D.now - 10 * B3V8_TPS;   /* the 5 s danger cooldown starts free */
    }
    D.w.radioNext = b3v8RadioPeriod(D.diff) ? D.now + b3v8RadioPeriod(D.diff) : 0;
    /* v8.3.2 lighter pair: rows by name, the spot pad live by name (never the pad index) */
    D.w.lightG = D.w.lightT = D.w.lightPad = -1; D.w.lightOn = 0;
    for (s32 i = 0; i < g_b3v8NLighter && D.w.lightPad < 0; i++) {
        const B3V8Lighter *l = &g_b3v8Lighter[i]; s32 gi = -1, ti = -1;
        if (D.diff < l->from) continue;
        for (s32 k = 0; k < D.n; k++) {
            if (!strcmp(g_b3NpcRows[D.g[k].row].pad, l->giver)) gi = k;
            if (!strcmp(g_b3NpcRows[D.g[k].row].pad, l->taker)) ti = k;
        }
        s32 sp = portBunker3PadByName(l->spot);
        if (gi >= 0 && ti >= 0 && sp >= 0) { D.w.lightG = gi; D.w.lightT = ti; D.w.lightPad = sp; }
    }
    D.w.lightNext = D.now + (B3V8_LIGHT_FIRST_SEC + 7 * D.diff) * B3V8_TPS;
    /* v8.6 shift change: first try 3..4.5 min into a calm level (rare, once) */
    D.sh.g = D.sh.s = -1; D.sh.ph = 0; D.sh.done = 0; D.sh.next = D.now + (B3V8_SHIFT_FIRST_SEC + (s32)(v8rand() * 90.0f)) * B3V8_TPS;
    printf("bunker3: guards v8: %d grates, %d covers, %d hubs, radio check %s (every %d s)\n", g_b3v8NGrates, g_b3v8NCovers, g_b3v8NHubs,
           D.w.radioGuard >= 0 && D.w.radioNext ? g_b3v8RadioPad : "off", b3v8RadioPeriod(D.diff) / B3V8_TPS);
}

static void v8Begin(B3Gd *d, s32 sub) {
    if (d->state != S_V8) { d->v.prev = d->state; d->state = S_V8; }
    d->v.sub = (s16)sub; d->v.t = D.now;
}
static void v8Susp(B3Gd *d) {   /* 7.8: suspicious for a while: better hearing, looks around now and then */
    const B3NpcType *t = b3nType(b3nLiveType(v8r(d)));
    d->v.susp = 1; d->v.suspUntil = D.now + b3v8SuspTicks(D.diff);
    d->c->hearingscale = t->hearing / 1000.0f * b3v8SuspHearing(D.diff);
}
static void v8Alert(B3Gd *d) {
    s32 wasAlert = d->state == S_V8 && d->v.prev == S_ALERT;
    b3hFlashlightOff(d->c->chrnum);
    v8StopAnim(d->c);
    d->v.sub = V8_NONE; d->v.goal = G_NONE; d->v.idleOn = 0;
    if (wasAlert) { setAi(d->c, GAILIST_STANDARD_GUARD); d->state = S_ALERT; }   /* back to the fight (no second alarm run) */
    else alert(d, v8r(d));
}
static void v8FitPos(B3Gd *d, f32 x, f32 y, f32 z, s32 room, s32 kind);
/* v8.4 (FLASHLIGHT_UP 70): from the search point he walks to the grate's lamp spot (generator: the f0 beam, 55 deg up,
 * meets the grate centre; floor, clearance, straight line from the search point) and shines up. 0 = not possible
 * (no 70 in Main's enum, wall grate, no floor tile of the room there, no course): the stock lamp below */
static s32 v8LampGo(B3Gd *d) {
    const B3V8Grate *g = &g_b3v8Grates[d->v.grate]; ChrRecord *c = d->c;
    if (!v8X(B3GD_ANIM_FLASHLIGHT_UP) || !g->lampOk || !c->prop) return 0;
    coord3d q; q.x = g->lamp[0] * D.s; q.y = g->lamp[1] * D.s; q.z = g->lamp[2] * D.s;
    s32 room = D.w.grateRoom[d->v.grate];
    if (dxz(&c->prop->pos, &q) <= B3V8_FIT_MAX_BG * D.s) { v8FitPos(d, q.x, q.y, q.z, room, FIT_LAMP); return 1; }
    u8 rooms[2] = { (u8)room, 0xff };
    StandTile *t = room >= 0 ? stanFindTileBelowPos(&q, rooms, NULL) : NULL;
    if (!t || t->room != room) return 0;
    setIdle(c);
    if (!plot_course_for_actor(c, &q, t, SPEED_WALK)) return 0;
    d->v.tgt[0] = q.x; d->v.tgt[1] = q.y; d->v.tgt[2] = q.z;
    v8Begin(d, V8_LAMPGO);
    return 1;
}
static void v8Lamp(B3Gd *d) {   /* 7.3: the nearest searcher shines into the grate for 4 s */
    const B3V8Grate *g = &g_b3v8Grates[d->v.grate];
    f32 t[3] = { g->c[0] * D.s, g->c[1] * D.s, g->c[2] * D.s };
    if (v8LampGo(d)) return;   /* v8.4: under the grate, FLASHLIGHT_UP 70 */
    v8FaceTo(d->c, t[0], t[2]);
    b3hFlashlight(d->c->chrnum, t, B3V8_LAMP_TICKS);
    v8Begin(d, V8_LAMP);
}
/* back at the own pad: the calm stock list again (sitters sit down again) */
static void v8Home(B3Gd *d) {
    ChrRecord *c = d->c; const B3NpcRow *r = v8r(d);
    if (d->homePad >= 0) facePadLook(c, d->homePad);
    d->v.sub = V8_NONE; d->v.goal = G_NONE; d->v.idleOn = 0; d->v.next = D.now + b3v8IdleDelay(v8rand());
    /* v8.3: SIT_IDLE is fitted to the seat (root X/Z on the seat pad): only there, else he stays standing (was: sat down
     * wherever V8_BACK stopped, up to 40 BG off the chair) */
    if (b3nLiveBeh(r) == B3N_SIT && nearPad(c, d->homePad, B3V8_FIT_OK_BG)) {
        ModelAnimation *a = ext(PORT_ANIMEXT_GUARD_SIT_IDLE);
        if (a) { setIdle(c); actAnim(c, a, 1); c->visionrange = d->baseVision * 0.5f; d->state = S_SIT; return; }
    }
    c->visionrange = d->baseVision;
    setAi(c, v8CalmListId(d)); d->state = S_CALM;
}
static void v8Back(B3Gd *d) {
    ChrRecord *c = d->c; const B3NpcRow *r = v8r(d);
    b3hFlashlightOff(c->chrnum);
    if (d->v.prev == S_ALERT) { v8Alert(d); return; }
    if (b3nLiveBeh(r) == B3N_PATROL) {
        d->v.sub = V8_NONE; d->v.goal = G_NONE;
        setAi(c, GAILIST_SIMPLE_GUARD); d->state = S_CALM;
        if (d->pads[d->cur] >= 0) chrGoToPad(c, d->pads[d->cur], SPEED_WALK);
        return;
    }
    /* v8.3: on the pad, not within 40 BG of it (the stock walk ends within 30 units; V8_BACK waits for it to end) */
    if (d->homePad < 0 || nearPad(c, d->homePad, B3V8_FIT_OK_BG)) { v8Home(d); return; }
    setIdle(c); chrGoToPad(c, d->homePad, SPEED_WALK);
    d->v.sub = V8_BACK; d->v.t = D.now;
}
static void v8Look(B3Gd *d) {   /* search pose at the current place */
    ChrRecord *c = d->c;
    if (d->v.grate >= 0) v8FaceTo(c, g_b3v8Grates[d->v.grate].c[0] * D.s, g_b3v8Grates[d->v.grate].c[2] * D.s);
    chrTrySurprisedLookAround(c);
    v8Begin(d, V8_LOOK);
}
/* walk / run to a pad or a chr; on arrival v8Arrive(goal) */
static void v8Go(B3Gd *d, s32 pad, s32 chrnum, SPEED sp, s32 goal) {
    ChrRecord *c = d->c;
    v8StopAnim(c); setIdle(c);
    d->v.tgtPad = (s16)pad; d->v.tgtChr = (s16)chrnum; d->v.goal = (s16)goal; d->v.mate = (s16)sp;
    if (pad >= 0) chrGoToPad(c, pad, sp); else chrGoToChr(c, chrnum, sp);
    v8Begin(d, V8_GO);
}
/* a guard that sits stands up first (SIT_WAKE_ALERT), the others react (GRATE_REACT 55 or the stock look) */
static void v8React(B3Gd *d, s32 pad, s32 chrnum, s32 goal, s32 grateAnim) {
    ChrRecord *c = d->c; ModelAnimation *a = NULL;
    if (d->state == S_SIT) a = ext(PORT_ANIMEXT_GUARD_SIT_WAKE_ALERT);
    else if (grateAnim) a = ext(PORT_ANIMEXT_GUARD_GRATE_REACT);   /* 55 (anim-v25fix 1b6b066, in Main's enum since v28.2 c962a51) */
    v8Begin(d, V8_REACT);
    d->v.mate = SPEED_WALK; d->v.reactMin = 20;
    d->v.tgtPad = (s16)pad; d->v.tgtChr = (s16)chrnum; d->v.goal = (s16)goal;
    setIdle(c);
    if (a) actAnim(c, a, 0);
    else if (grateAnim) chrTrySurprisedLookAround(c);
    else v8StopAnim(c);
}
static void v8Continue(B3Gd *d) {
    SPEED sp = d->v.goal == G_BODY || d->v.goal == G_ALARM || d->v.goal == G_FETCH ? SPEED_RUN : (SPEED)d->v.mate;
    if (d->v.tgtPad >= 0 || d->v.tgtChr >= 0) v8Go(d, d->v.tgtPad, d->v.tgtChr, sp, d->v.goal);
    else { s32 g = d->v.goal; d->v.goal = G_NONE; if (g == G_SEARCH && d->v.lamp && d->v.grate >= 0) v8Lamp(d); else v8Look(d); }
}

/* ---------------------------------------------------------------- 7.3 / 7.11 grate */
static void v8GrateRoom(s32 g, s32 shot) {
    s32 room = D.w.grateRoom[g], lamp = -1; f32 best = 0.0f;
    f32 gx = g_b3v8Grates[g].c[0] * D.s, gz = g_b3v8Grates[g].c[2] * D.s;
    s32 role[B3V8_MAXGD];
    if (room < 0) return;
    for (s32 i = 0; i < D.n; i++) {
        B3Gd *d = &D.g[i]; const B3NpcRow *r = v8r(d); const B3V8Row *x = v8x(d);
        role[i] = B3V8_GR_NONE;
        if (!alive(d->c) || !v8Quiet(d) || roomOfChr(d->c) != room || (d->state == S_V8 && d->v.grate == g)) continue;
        role[i] = b3v8GrateRole(b3nLiveType(r), b3nLiveBeh(r), g, x && x->hold && x->idle == B3V8_IDLE_SMOKE);
        if (role[i] == B3V8_GR_SEARCH && x && x->hold) role[i] = B3V8_GR_TURN;
        if (role[i] == B3V8_GR_SEARCH || role[i] == B3V8_GR_STAND) {
            f32 dx = d->c->prop->pos.x - gx, dz = d->c->prop->pos.z - gz, dd = dx * dx + dz * dz;
            if (lamp < 0 || dd < best) { lamp = i; best = dd; }
        }
    }
    /* 7.6 one checks, one secures (SA+): of a pair in the room the partner farther from the grate stays and faces it */
    for (s32 i = 0; D.diff >= 1 && i < D.n; i++) {
        const B3V8Row *x = v8x(&D.g[i]);
        if ((role[i] != B3V8_GR_SEARCH && role[i] != B3V8_GR_STAND) || i == lamp || !x || x->pair < 0 || x->pair >= B3V8_MAXGD || !b3v8PairOn(D.diff, x->pairFrom)) continue;
        s32 j = D.w.rowGd[x->pair];
        if (j < 0 || (role[j] != B3V8_GR_SEARCH && role[j] != B3V8_GR_STAND)) continue;
        f32 ai = (D.g[i].c->prop->pos.x - gx) * (D.g[i].c->prop->pos.x - gx) + (D.g[i].c->prop->pos.z - gz) * (D.g[i].c->prop->pos.z - gz);
        f32 aj = (D.g[j].c->prop->pos.x - gx) * (D.g[j].c->prop->pos.x - gx) + (D.g[j].c->prop->pos.z - gz) * (D.g[j].c->prop->pos.z - gz);
        if (j == lamp || ai > aj || (ai == aj && i > j)) role[i] = B3V8_GR_TURN;
    }
    s32 n = 0;
    for (s32 i = 0; i < D.n; i++) {
        B3Gd *d = &D.g[i];
        if (role[i] == B3V8_GR_NONE) continue;
        n++;
        d->v.gratesSeen |= 1u << g; d->v.grate = (s16)g; d->v.lamp = (u8)(i == lamp);
        if (role[i] == B3V8_GR_TURN) {
            /* v8.4: a bullet out of the shaft overhead: he aims up at it (AIM_UP 69); the grate falling to his side: he
             * turns his head and body to it (HEAD_TURN 75, Main pulls the facing); else as before */
            if (shot && v8X(B3GD_ANIM_AIM_UP) && g_b3v8Grates[g].c[1] * D.s > d->c->prop->pos.y + 100.0f * D.s) {
                v8StopAnim(d->c); d->v.idleOn = 0; v8FaceTo(d->c, gx, gz); setIdle(d->c); v8XStart(d, B3GD_ANIM_AIM_UP, 0, XT_TURNHOLD, B3V8_AIMUP_LOOPS); continue;
            }
            if (!shot && v8SideTurn(d, gx, gz, XT_TURNHOLD)) continue;
            ModelAnimation *a = ext(PORT_ANIMEXT_GUARD_GRATE_REACT);   /* 55 */
            v8StopAnim(d->c); v8FaceTo(d->c, gx, gz);
            v8Begin(d, V8_TURN);
            if (a) actAnim(d->c, a, 0); else chrTrySurprisedLookAround(d->c);
            continue;
        }
        v8FaceTo(d->c, gx, gz);
        v8React(d, D.w.grateSearch[g], -1, G_SEARCH, 1);
        if (shot) d->v.mate = SPEED_RUN;
    }
    printf("bunker3: guards v8: grate %s %s: %d calm guards react in %s (lamp chr %d)\n", g_b3v8Grates[g].name, shot ? "shot through" : "open",
           n, g_b3v8Grates[g].room, lamp >= 0 ? D.g[lamp].chrnum : -1);
}
void b3gdOnGrateOpen(s32 g) {
    if (g < 0 || g >= g_b3v8NGrates || !D.w.ready || (D.w.grateOpen & (1u << g))) return;
    D.w.grateOpen |= 1u << g;
    v8GrateRoom(g, 0);
}
void b3gdOnShotThroughGrate(s32 g) {
    if (g < 0 || g >= g_b3v8NGrates || !D.w.ready) return;
    if (D.w.threatUntil[g] > D.now) { D.w.threatUntil[g] = D.now + b3v8ThreatTicks(D.diff); return; }
    D.w.threatUntil[g] = D.now + b3v8ThreatTicks(D.diff);
    v8GrateRoom(g, 1);
}

/* ---------------------------------------------------------------- 7.1 bodies */
static s32 v8NearestAlarm(ChrRecord *c) {
    s32 best = -1, ap; f32 bd = 0.0f;
    for (s32 i = 0; (ap = portBunker3AlarmPad(i)) >= 0; i++) {
        f32 dd = v8Dist(&c->prop->pos, &padRec(ap)->pos);
        if (best < 0 || dd < bd) { best = ap; bd = dd; }
    }
    return best;
}
static void v8BodyFound(B3Gd *d, B3Gd *k) {
    s32 ki = (s32)(k - D.g);
    v8SetBit(d->v.bodySeen, ki);
    if (!v8Walker(d)) {
        v8Susp(d);
        if (v8SideTurn(d, k->c->prop->pos.x, k->c->prop->pos.z, XT_TURNHOLD)) return;   /* v8.4: HEAD_TURN 75 to a body at his side */
        v8StopAnim(d->c); v8FaceTo(d->c, k->c->prop->pos.x, k->c->prop->pos.z); v8Begin(d, V8_TURN); chrTrySurprisedLookAround(d->c); return; }
    if (D.w.bodyReported[ki]) { v8FaceTo(d->c, k->c->prop->pos.x, k->c->prop->pos.z); v8StopAnim(d->c); setIdle(d->c); d->v.grate = -1; v8Look(d); return; }
    D.w.bodyReported[ki] = 1;
    d->v.grate = -1; d->v.lamp = 0;
    printf("bunker3: guards v8: chr %d finds the body of chr %d\n", d->chrnum, k->chrnum);
    v8React(d, -1, k->chrnum, G_BODY, 0);
}
/* v8.3: free for an errand: not in a v8 behaviour, or only in the calm routine (a stop at a route node, an own-pad
 * idle). Was 'not S_V8': W1_round1 (3 s stop at every node) was nearly never fetched */
static s32 v8Free(B3Gd *o) { return o->state != S_V8 || (o->v.prev != S_ALERT && (o->v.sub == V8_STOP || o->v.sub == V8_IDLE)); }
/* v8.3 (7.1 'Kollegen holen, gemeinsam zum Raum-Hub'): the hub of the room with the body; the finder leads back there */
static s32 v8FetchHub(B3Gd *d) { return d->v.fetchRoom >= 0 ? v8HubPad(d->v.fetchRoom) : -1; }
static void v8FetchBack(B3Gd *d) {
    s32 hub = v8FetchHub(d);
    d->v.grate = -1; d->v.fetchRoom = -1;
    if (hub >= 0 && !nearPad(d->c, hub, B3GD_ARRIVE_BG)) v8Go(d, hub, -1, SPEED_WALK, G_HUB); else v8Look(d);
}
static void v8AfterExamine(B3Gd *d) {
    B3Gd *mate = NULL; f32 bd = B3V8_BODY_HELP_M * V8M;
    for (s32 i = 0; i < D.n; i++) {
        B3Gd *o = &D.g[i];
        if (o == d || !alive(o->c) || !v8Walker(o) || !v8Quiet(o) || !v8Free(o) || !v8SameFloor(&o->c->prop->pos, &d->c->prop->pos)) continue;
        f32 dd = v8Dist(&o->c->prop->pos, &d->c->prop->pos);
        if (dd < bd) { bd = dd; mate = o; }
    }
    if (mate) {   /* v8.3: remembers the body's room: both come back to its hub (was the hub of the room the colleague stood in) */
        d->v.fetchRoom = (s16)roomOfChr(d->c);
        printf("bunker3: guards v8: chr %d fetches chr %d\n", d->chrnum, mate->chrnum); v8Go(d, -1, mate->chrnum, SPEED_RUN, G_FETCH); return; }
    if (b3v8BodySiren(D.diff, 1e9f)) {
        s32 ap = v8NearestAlarm(d->c);
        if (ap >= 0) { printf("bunker3: guards v8: chr %d runs to the alarm\n", d->chrnum); v8Go(d, ap, -1, SPEED_RUN, G_ALARM); return; }
    }
    s32 hub = v8HubPad(roomOfChr(d->c));
    if (hub >= 0) v8Go(d, hub, -1, SPEED_WALK, G_HUB); else v8Look(d);
}

/* ---------------------------------------------------------------- v8.3 furniture anims + fit */
/* the fitted anim of an anchor kind, NULL = stock pose (not delivered / not in Main's enum / LOCKER without Main's door) */
static ModelAnimation *v8AnchorAnim(s32 kind) {
    switch (kind) {
    case B3V8_IDLE_WORKBENCH: return extFr(B3GD_ANIM_WORKBENCH, 163);
    case B3V8_IDLE_COLD: return extFr(B3GD_ANIM_COLD_CORNER, 163);
    case B3V8_IDLE_LOCKER: return B3GD_LOCKER_DOOR && extFr(B3GD_ANIM_LOCKER_RUMMAGE, 120) ? extFr(B3GD_ANIM_LOCKER_OPEN, 72) : NULL;
    case B3V8_IDLE_K1FRONT: return ext(PORT_ANIMEXT_GUARD_STRETCH);   /* 28, Animation Bot: fits at K1_front (f5daf31 README) */
    default: return NULL;
    }
}
/* break windows (Animation Bot README anim_b3idle, 'safe break frames'): a loop ends there after its first pass */
static s32 v8AnchorBreak(ModelAnimation *a, f32 f) {
    if (a == extFr(B3GD_ANIM_WORKBENCH, 163)) return f >= 135.0f;
    if (a == extFr(B3GD_ANIM_COLD_CORNER, 163)) return f >= 147.0f;
    if (a == extFr(B3GD_ANIM_LOCKER_RUMMAGE, 120)) return f >= 104.0f && f <= 117.0f;   /* after 'looks at the item' f88-104 */
    return 0;
}
static void v8AnchorPlay(B3Gd *d, s32 fit) {
    ChrRecord *c = d->c; const B3V8Row *x = v8x(d);
    s32 kind = x && d->v.anchor >= 0 ? x->anchor[d->v.anchor].idle : B3V8_IDLE_NONE;
    ModelAnimation *a = fit ? v8AnchorAnim(kind) : NULL;
    if (d->v.tgtPad >= 0) facePadLook(c, d->v.tgtPad);
    d->v.phase = 0; d->v.phaseT = D.now;
    if (a) actAnim(c, a, kind == B3V8_IDLE_WORKBENCH || kind == B3V8_IDLE_COLD);
    else if (kind == B3V8_IDLE_COLD) check_if_able_to_then_perform_animation(c, ANIM_swatting_flies, 0, -1, ANIM_IDLE_POSE_WHEN_COMPLETE, 16);
    else chrlvIdleAnimationRelated(c, 16.0f);
    if (a) printf("bunker3: guards v8: chr %d at %s: furniture anim %s\n", d->chrnum, x->anchor[d->v.anchor].anchor, kind == B3V8_IDLE_WORKBENCH ? "WORKBENCH" : kind == B3V8_IDLE_COLD ? "COLD_CORNER" : kind == B3V8_IDLE_LOCKER ? "LOCKER" : "STRETCH");
    v8Begin(d, V8_ANCHOR);
}
/* shuffle onto the fitted root of 'pad' ('back' BG behind it along its look) */
static void v8FitStart(B3Gd *d, s32 pad, f32 back, s32 kind) {
    PadRecord *pr = padRec(pad); f32 lx = pr->look.x, lz = pr->look.z, n = sqrtf(lx * lx + lz * lz);
    if (n > 0.0f) { lx /= n; lz /= n; }
    d->v.tgt[0] = pr->pos.x - back * D.s * lx; d->v.tgt[1] = pr->pos.y; d->v.tgt[2] = pr->pos.z - back * D.s * lz;
    d->v.fitPad = (s16)pad; d->v.fitKind = (s16)kind;
    v8Begin(d, V8_FIT);
}
static void v8FitDone(B3Gd *d, s32 ok) {
    if (!ok) printf("bunker3: guards v8: chr %d: no room to stand on the fitted spot of pad %d: stock pose\n", d->chrnum, d->v.fitPad);
    if (d->v.fitKind == FIT_ANCHOR) v8AnchorPlay(d, ok); else if (d->v.fitKind == FIT_LIGHT) v8LightFit(d, ok); else if (d->v.fitKind == FIT_LAMP) v8LampUp(d, ok); else v8Home(d);
}
/* V8_BACK arrived: posts whose own-pad anim is fitted to the pad (B1_maptable, the sitters) shuffle onto it first */
static void v8BackHome(B3Gd *d) {
    const B3V8Row *x = v8x(d); const B3NpcRow *r = v8r(d);
    if (d->homePad >= 0 && !nearPad(d->c, d->homePad, B3V8_FIT_OK_BG) && d->c->actiontype == ACT_STAND &&
        ((x && x->idle == B3V8_IDLE_CLIPBOARD && extFr(B3GD_ANIM_MAPTABLE, 163)) || (b3nLiveBeh(r) == B3N_SIT && ext(PORT_ANIMEXT_GUARD_SIT_IDLE)))) {
        v8FitStart(d, d->homePad, 0.0f, FIT_HOME); return;
    }
    v8Home(d);
}
/* 7.2 M7_post1 puts the hand to the earpiece (RADIO_EAR 66) when the round starts and when a post does not answer */
static void v8RadioEar(B3Gd *rg) {
    ModelAnimation *a = extFr(B3GD_ANIM_RADIO_EAR, 111);
    if (!a || rg->state != S_CALM || rg->c->actiontype != ACT_STAND || !v8OnCalmList(rg)) return;
    if (rg->homePad >= 0) facePadLook(rg->c, rg->homePad);
    actAnim(rg->c, a, 0);
    v8Begin(rg, V8_IDLE);
}

/* ---------------------------------------------------------------- arrival */
static void v8Arrive(B3Gd *d) {
    ChrRecord *c = d->c; s32 g = d->v.goal;
    d->v.goal = G_NONE;
    switch (g) {
    case G_SEARCH:
        if (d->v.lamp && d->v.grate >= 0) { v8Lamp(d); return; }
        v8Look(d); return;
    case G_BODY: {
        B3Gd *k = v8ByChr(d->v.tgtChr);
        ModelAnimation *a = ext(PORT_ANIMEXT_GUARD_FIND_BODY);
        if (k && k->c && k->c->prop) v8FaceTo(c, k->c->prop->pos.x, k->c->prop->pos.z);
        if (a) actAnim(c, a, 0); else check_if_able_to_then_kneel(c);
        v8Begin(d, V8_EXAMINE); return; }
    case G_FETCH: {
        B3Gd *m = v8ByChr(d->v.tgtChr);
        s32 hub = v8FetchHub(d);
        if (m && alive(m->c) && v8Quiet(m)) {
            ModelAnimation *bk = extFr(B3GD_ANIM_BECKON, 66);
            v8FaceTo(m->c, c->prop->pos.x, c->prop->pos.z);
            m->v.grate = -1;
            if (bk && m->c->prop) {   /* v8.3 (7.1): waves him over (BECKON 65); he stops, faces him, sets off when the curls end */
                if (m->c->actiontype == ACT_GOPOS || m->c->actiontype == ACT_PATROL) chrlvIdleAnimationRelated(m->c, 16.0f);
                v8FaceTo(c, m->c->prop->pos.x, m->c->prop->pos.z);
                v8React(m, hub, -1, G_HUB, 0); m->v.reactMin = B3V8_BECKON_GO;
                v8StopAnim(c); actAnim(c, bk, 0);
                d->v.grate = -1;
                v8Begin(d, V8_BECKON); return;
            }
            if (hub >= 0) v8Go(m, hub, -1, SPEED_WALK, G_HUB); else v8Look(m);
        }
        v8FetchBack(d); return; }
    case G_ALARM:   /* like m_SimpleGuardAlarmRaiser: only within 1 m of the alarm (no remote trigger after a timeout) */
        if (d->v.tgtPad >= 0 && nearPad(c, d->v.tgtPad, 1.5f * 53.93f) && chrTryStartAlarm(c, d->v.tgtPad)) { v8Begin(d, V8_ALARMANIM); return; }
        v8Alert(d); return;
    case G_ANCHOR: {   /* v8.3: first onto the fitted root (V8_FIT), then v8AnchorPlay */
        const B3V8Row *x = v8x(d);
        s32 kind = x && d->v.anchor >= 0 ? x->anchor[d->v.anchor].idle : B3V8_IDLE_NONE;
        if (d->v.tgtPad < 0 || !v8AnchorAnim(kind)) { v8AnchorPlay(d, 0); return; }   /* no fitted anim: stock pose where he stands */
        v8FitStart(d, d->v.tgtPad, kind == B3V8_IDLE_LOCKER ? B3V8_LOCKER_BACK_BG : 0.0f, FIT_ANCHOR); return; }
    case G_LIGHT:   /* v8.3.2: the taker is at the spot: onto the fitted root (1 BG), then v8LightFit */
        if (d->v.tgtPad < 0) { v8LightFit(d, 0); return; }
        v8FitStart(d, d->v.tgtPad, 0.0f, FIT_LIGHT); return;
    case G_HUB: case G_POST: default:
        d->v.grate = -1;
        v8Look(d); return;
    }
}

/* ---------------------------------------------------------------- patrol nodes (7.7 stopAll, anchors) */
static s32 v8PatrolArrive(B3Gd *d, const B3NpcRow *r, s32 p) {
    const B3V8Row *x = v8x(d);
    ChrRecord *c = d->c;
    if (!x || alarmIsActive()) return 0;
    for (s32 a = 0; a < x->nanchor; a++) {
        if (strcmp(r->route[d->cur], x->anchor[a].node) || !b3v8AnchorDue(v8rand())) continue;
        s32 ap = portBunker3PadByName(x->anchor[a].anchor);
        if (ap < 0) break;
        d->cur = (s16)((d->cur + 1) % r->nroute);   /* afterwards on to the next node */
        d->v.anchor = (s16)a;
        v8Go(d, ap, -1, SPEED_WALK, G_ANCHOR);
        return 1;
    }
    if (x->stopAll) {
        facePadLook(c, p);
        chrlvIdleAnimationRelated(c, 16.0f);
        v8Begin(d, V8_STOP);   /* the SIMPLE list stays on: the stock reaction stays */
        return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------- v8.4 reactions (Animation Bot 69-75) */
/* anim-v25fix bacf6ff (69 AIM_UP, 70 FLASHLIGHT_UP), 9793cb7 (71 LIMP, 72 SHOULDER_HOLD, 73 RELOAD, 74 DUCK, 75 HEAD_TURN),
 * 68ffd40 (review fix of 36, no id change). Literal ids + delivered frame counts (extFr, fail closed) like 60-68: until
 * Main's enum has them, ext() gives NULL and nothing of this runs. Loops 69-72 = portAnimExtIsLoop (Main loops them
 * centrally; actAnim's loop argument is only the pre-v28.3 path). Every reaction runs as V8_XANIM: the stock list is
 * parked (kGdIdle) and comes back at the end (v8Alert); it breaks only at the Animation Bot's clean frames
 * (b3v8BreakOk), except on a hit / death (the engine has already replaced the anim: at once). */
typedef char b3v84_hit_l[HIT_LEFT_FOOT == 1 && HIT_LEFT_THIGH == 3 && HIT_RIGHT_FOOT == 4 && HIT_RIGHT_THIGH == 6 ? 1 : -1];   /* b3v8HitLeg */
typedef char b3v84_hit_a[HIT_LEFT_HAND == 9 && HIT_LEFT_ARM == 10 && HIT_LEFT_SHOULDER == 11 && HIT_RIGHT_HAND == 12 ? 1 : -1];   /* b3v8HitLeftArm */
static ModelAnimation *v8X(s32 id) { s32 fr = b3v8AnimFrames(id); return fr ? extFr(id, fr) : NULL; }
static s32 v8HitNow(ChrRecord *c) { return !c || c->actiontype == ACT_ARGH || c->actiontype == ACT_PREARGH || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD; }
/* actAnim with the stock mirror (modelSetAnimation flip = model->gunhand): a left-side reaction of an anim built for
 * his right. Same start as actAnim; the loop as Main does it (port_animloop.h from v28.3, else the pre-v28.3 flag). */
/* v28.3: the loop is central (portAnimExtStartLoop / portAnimExtIsLoop, actAnim's loop argument is ignored); only the flip
 * (model->gunhand, Animation Bot: left leg 71 / left noise 75) is ours */
static void v8ActAnimF(ChrRecord *c, ModelAnimation *a, s32 flip) {
    if (!flip) { actAnim(c, a, 0); return; }
    chrStopFiring(c);
    modelSetAnimation(c->model, a, 1, 0.0f, 0.5f, 16.0f);
    portAnimExtStartLoop(c->model, a);
    c->chrflags &= ~CHRFLAG_02000000;
    c->actiontype = ACT_ANIM;
    c->act_anim.unk02c = 0; c->act_anim.holdLastFrame = 1; c->act_anim.playSfx = 0; c->act_anim.idleOnEnd = 0; c->act_anim.noTranslate = 0;
    c->sleep = 0;
}
static const char *v8XName(s32 id) {
    static const char *const n[] = { "AIM_UP", "FLASHLIGHT_UP", "LIMP", "SHOULDER_HOLD", "RELOAD", "DUCK", "HEAD_TURN" };
    return id >= 69 && id <= 75 ? n[id - 69] : "?";
}
/* the caller has parked the stock list (setIdle) and faced him; loops = number of loop passes (one-shots: 0) */
static void v8XStart(B3Gd *d, s32 id, s32 flip, s32 then, s32 loops) {
    ModelAnimation *a = v8X(id);
    if (!a) return;
    v8ActAnimF(d->c, a, flip);
    v8Begin(d, V8_XANIM);
    d->v.xId = (s16)id; d->v.xFlip = (u8)(flip != 0); d->v.xThen = (s16)then; d->v.xAbort = 0; d->v.xUntil = loops; d->v.loops = 0; d->v.xPrevF = -1.0f;
    printf("bunker3: guards v8: chr %d: %s %d%s\n", d->chrnum, v8XName(id), id, flip ? " (flipped)" : "");
}
static void v8XEnd(B3Gd *d) {
    ChrRecord *c = d->c; s32 id = d->v.xId, then = d->v.xThen;
    d->v.xId = -1; d->v.xAbort = 0;
    if (id == B3GD_ANIM_FLASHLIGHT_UP) b3hFlashlightOff(c->chrnum);
    if (c->actiontype == ACT_ANIM) v8StopAnim(c);
    switch (then) {
    case XT_LOOK: d->v.lamp = 0; v8Look(d); return;                 /* 70: the search goes on as before (look, suspicious, back) */
    case XT_SUSP: v8Susp(d); v8Back(d); return;                     /* 69: suspicious, back to the post / route */
    case XT_TURNHOLD: v8Begin(d, V8_TURN); return;                  /* 75 / 69 at a grate / body: holds there, then suspicious + home */
    default: v8Alert(d); return;                                     /* 72 / 73 / 74 and every break by sight: the fight (or the stock alert) */
    }
}
static void v8XCues(B3Gd *d, f32 p, f32 f) {
    for (s32 i = 0; i < g_b3v8NCues; i++) {
        const B3V8Cue *q = &g_b3v8Cues[i]; f32 cf = (f32)q->frame;
        if (q->anim != d->v.xId) continue;
        if (f >= p ? (cf > p && cf <= f) : (cf > p || cf <= f)) {   /* crossed (a loop wrap included) */
            b3hAnimCue(d->chrnum, q->anim, q->cue);
            if (q->cue == B3V8_CUE_MAG_IN) d->v.magAcc = 0;          /* the fresh magazine is in */
        }
    }
}
static void v8XTick(B3Gd *d, s32 dt) {
    ChrRecord *c = d->c; s32 id = d->v.xId;
    ModelAnimation *a = v8X(id);
    if (!a || c->actiontype != ACT_ANIM || objecthandlerGetModelAnim(c->model) != a) { d->v.xThen = XT_ALERT; v8XEnd(d); return; }   /* replaced (stock): at once */
    f32 f = modelGetAnimFrame(c->model);
    if (d->v.xPrevF >= 0.0f) v8XCues(d, d->v.xPrevF, f);
    s32 lp = portAnimExtIsLoop(id);   /* what Main's central table really does (b3v8AnimLoop = the 68ffd40 mirror, check_v84) */
    if (lp && d->v.xPrevF >= 0.0f && f + 0.5f < d->v.xPrevF) d->v.loops++;
    d->v.xPrevF = f;
    /* own break reasons of the fight anims: Bond in sight during the reload, Bond right there during the shoulder hold */
    PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    if (id == B3GD_ANIM_RELOAD && chrCheckTargetInSight(c)) d->v.xAbort = 1;
    if (id == B3GD_ANIM_SHOULDER_HOLD && bp && dxz(&bp->pos, &c->prop->pos) < 2.0f * V8M) d->v.xAbort = 1;
    s32 over = lp ? d->v.loops >= d->v.xUntil : v8AnimOver(c);   /* not looped (table before 68ffd40): once, then on */
    s32 late = dt > 12 * B3V8_TPS;
    if (!over && !d->v.xAbort && !late) return;
    if (!over && !late && !b3v8BreakOk(id, f)) return;   /* wait for the next clean frame */
    if (!over) printf("bunker3: guards v8: chr %d: %s breaks at f%d\n", d->chrnum, v8XName(id), (s32)f);
    v8XEnd(d);
}
/* 70: on (or near) the lamp spot; ok = on the fitted root */
static void v8LampUp(B3Gd *d, s32 ok) {
    const B3V8Grate *g = &g_b3v8Grates[d->v.grate];
    f32 t[3] = { g->c[0] * D.s, g->c[1] * D.s, g->c[2] * D.s };
    if (!ok) v8FaceTo(d->c, t[0], t[2]); else face(d->c, g->lampYaw);   /* 70: the generated facing puts the beam through the grate */
    if (!ok) { b3hFlashlight(d->c->chrnum, t, B3V8_LAMP_TICKS); v8Begin(d, V8_LAMP); return; }   /* the stock lamp as before */
    setIdle(d->c);
    b3hFlashlight(d->c->chrnum, t, B3V8_LAMPUP_LOOPS * 163 * 2);   /* Main: origin / dir from portAnimExtLightRay(70, frame) */
    v8XStart(d, B3GD_ANIM_FLASHLIGHT_UP, 0, XT_LOOK, B3V8_LAMPUP_LOOPS);
}
static void v8FitPos(B3Gd *d, f32 x, f32 y, f32 z, s32 room, s32 kind) {
    d->v.tgt[0] = x; d->v.tgt[1] = y; d->v.tgt[2] = z;
    d->v.fitPad = -2; d->v.fitRoom = (s16)room; d->v.fitKind = (s16)kind;
    if (d->c->actiontype == ACT_GOPOS) chrlvIdleAnimationRelated(d->c, 16.0f);
    v8Begin(d, V8_FIT);
}
/* 75: a noise at (x, z) to his side -> HEAD_TURN, flipped for the left; Main pulls the facing +-90 at the end (b3hHeadTurn) */
static s32 v8SideTurn(B3Gd *d, f32 x, f32 z, s32 then) {
    ChrRecord *c = d->c;
    if (!v8X(B3GD_ANIM_HEAD_TURN) || !c->prop || !c->model) return 0;
    s32 side = b3v8NoiseSide(getsubroty(c->model), x - c->prop->pos.x, z - c->prop->pos.z);
    if (!side) return 0;
    v8StopAnim(c); d->v.idleOn = 0; setIdle(c);
    b3hHeadTurn(c->chrnum, side);
    v8XStart(d, B3GD_ANIM_HEAD_TURN, side < 0, then, 0);
    return 1;
}
/* 74: a shot of Bond just missed him (Main's b3hNearMiss): duck, then the fight / the stock alert. 5 s apart, 3 per guard */
static s32 v8Duck(B3Gd *d) {
    ChrRecord *c = d->c;
    if (!v8X(B3GD_ANIM_DUCK) || v8HitNow(c) || d->v.ducks >= B3V8_DUCK_MAX || (d->v.ducks && D.now - d->v.duckT < B3V8_DUCK_COOL_SEC * B3V8_TPS)) return 0;
    if (c->actiontype == ACT_SIDESTEP || c->actiontype == ACT_STARTALARM || !b3hNearMiss(c->chrnum)) return 0;
    d->v.ducks++; d->v.duckT = D.now;
    b3hFlashlightOff(c->chrnum); v8StopAnim(c); d->v.idleOn = 0; setIdle(c);
    v8XStart(d, B3GD_ANIM_DUCK, 0, XT_ALERT, 0);
    return 1;
}
/* 72: a left arm / shoulder / hand hit (b3gdOnChrHit): when his hit reaction is over (within 4 s) he holds the arm and
 * fires one-handed (cues f6 / f26 / f44 -> Main) for two loops, then the stock fight. Right arm: stock (the rifle hangs on
 * the right hand, Animation Bot). Not the heavy MG guards. */
static s32 v8Shoulder(B3Gd *d) {
    ChrRecord *c = d->c;
    if (!d->v.hurtArm) return 0;
    if (D.now - d->v.armT > 4 * B3V8_TPS || !v8X(B3GD_ANIM_SHOULDER_HOLD)) { d->v.hurtArm = 0; return 0; }
    if (v8HitNow(c) || c->actiontype == ACT_SIDESTEP) return 0;   /* the hit reaction still runs */
    d->v.hurtArm = 0;
    PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    setIdle(c);
    if (bp) v8FaceTo(c, bp->pos.x, bp->pos.z);
    v8XStart(d, B3GD_ANIM_SHOULDER_HOLD, 0, XT_ALERT, B3V8_SHOULDER_LOOPS);
    return 1;
}
/* 73: replacement magazine (B3V8_MAG_TICKS firing ticks, firecount of both hands): empty + out of sight + Bond > 4 m */
static s32 v8Reload(B3Gd *d) {
    ChrRecord *c = d->c;
    for (s32 h = 0; h < 2; h++) {
        u8 now = c->firecount[h], dl = (u8)(now - d->v.magFc[h]);
        if (dl < 128) d->v.magAcc += dl;   /* the engine takes one back when the muzzle is blocked (chraction.c): no count */
        d->v.magFc[h] = now;
    }
    if (d->v.magAcc < B3V8_MAG_TICKS || !v8X(B3GD_ANIM_RELOAD) || v8HitNow(c) || chrCheckTargetInSight(c)) return 0;
    if (c->actiontype != ACT_STAND && c->actiontype != ACT_ATTACK && c->actiontype != ACT_GOPOS && c->actiontype != ACT_RUNPOS) return 0;
    PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    if (bp && dxz(&bp->pos, &c->prop->pos) < B3V8_RELOAD_FREE_M * V8M) return 0;
    setIdle(c);
    v8XStart(d, B3GD_ANIM_RELOAD, 0, XT_ALERT, 0);
    return 1;
}
/* 69: Bond crawls in the shaft right above (Main's b3hShaftNoise): the nearest quiet guard of the room aims up at it for
 * one loop, then suspicious and back. One per room per 20 s. */
static s32 v8AimUp(B3Gd *d, s32 room) {
    f32 np[3];
    if (!v8X(B3GD_ANIM_AIM_UP) || room < 0 || room >= B3V8_MAXROOMS || (D.w.aimRoomT[room] && D.now - D.w.aimRoomT[room] < B3V8_AIMUP_ROOM_SEC * B3V8_TPS)) return 0;
    if (!b3hShaftNoise(room, np)) return 0;
    B3Gd *best = NULL; f32 bd = B3V8_AIMUP_M * V8M;
    for (s32 i = 0; i < D.n; i++) {
        B3Gd *o = &D.g[i]; ChrRecord *c = o->c;
        if (!alive(c) || !v8Fighter(o) || roomOfChr(c) != room || o->state != S_CALM || !v8Quiet(o) || (c->actiontype != ACT_STAND && c->actiontype != ACT_ANIM)) continue;
        if (np[1] < c->prop->pos.y + 100.0f * D.s) continue;   /* above his head */
        coord3d q; q.x = np[0]; q.y = np[1]; q.z = np[2];
        f32 dd = dxz(&q, &c->prop->pos);
        if (dd < bd) { bd = dd; best = o; }
    }
    if (!best) return 0;
    D.w.aimRoomT[room] = D.now;
    v8StopAnim(best->c); best->v.idleOn = 0; setIdle(best->c); v8FaceTo(best->c, np[0], np[2]);
    v8XStart(best, B3GD_ANIM_AIM_UP, 0, XT_SUSP, B3V8_AIMUP_LOOPS);
    return best == d;
}
/* ---- Main -> NPC (port_bunker3_hooks_v8.h v8.4) */
void b3gdOnChrHit(void *chr, s32 hitpart) {
    B3Gd *d = find(chr);
    if (!d || !d->c || !D.w.ready || !v8Fighter(d)) return;
    s32 leg = b3v8HitLeg(hitpart);
    if (leg) { d->v.hurtLeg = (u8)leg; printf("bunker3: guards v8: chr %d hit in the %s leg: limps\n", d->chrnum, leg == 2 ? "left" : "right"); }
    if (b3v8HitLeftArm(hitpart) && b3nLiveType(v8r(d)) != B3N_HVY) { d->v.hurtArm = 1; d->v.armT = D.now; }
    if (d->state == S_V8) {   /* a hit ends every NPC behaviour at once (the engine already plays the hit reaction) */
        if (d->v.sub == V8_XANIM) { d->v.xThen = XT_ALERT; v8XEnd(d); } else v8Alert(d);
    }
}
void b3gdOnNoise(const f32 *pos, s32 room) {
    if (!pos || !D.w.ready || alarmIsActive()) return;
    coord3d q; q.x = pos[0]; q.y = pos[1]; q.z = pos[2];
    for (s32 i = 0; i < D.n; i++) {
        B3Gd *d = &D.g[i]; ChrRecord *c = d->c;
        if (!alive(c) || !v8Fighter(d) || roomOfChr(c) != room || d->state != S_CALM || !v8Quiet(d) || c->actiontype != ACT_STAND) continue;
        if (dxz(&q, &c->prop->pos) > B3V8_NOISE_M * V8M || !v8SameFloor(&q, &c->prop->pos)) continue;
        v8Susp(d); d->v.grate = -1;
        if (v8SideTurn(d, q.x, q.z, XT_TURNHOLD)) continue;
        f32 fw = (q.x - c->prop->pos.x) * sinf(getsubroty(c->model)) + (q.z - c->prop->pos.z) * cosf(getsubroty(c->model));
        if (fw < 0.0f) { v8FaceTo(c, q.x, q.z); setIdle(c); v8Begin(d, V8_TURN); chrTrySurprisedLookAround(c); }   /* behind: the stock turn */
    }
}
s32 b3gdMoveAnim(void *chr, s32 speed, s32 *flip) {
    B3Gd *d = find(chr);
    (void)speed;
    if (flip) *flip = 0;
    if (!d || !d->v.hurtLeg || !alive(d->c) || !v8X(B3GD_ANIM_LIMP)) return -1;
    if (flip) *flip = d->v.hurtLeg == 2;   /* LIMP = right leg hurt; left leg: mirrored */
    return B3GD_ANIM_LIMP;
}

/* ---------------------------------------------------------------- S_V8 tick */
static void v8Tick(B3Gd *d) {
    ChrRecord *c = d->c; const B3NpcRow *r = v8r(d); const B3V8Row *x = v8x(d);
    s32 dt = D.now - d->v.t;
    if (((D.now + (s32)(d - D.g)) % 30) == 0) v8Dark(d);   /* vision only while busy (no new search: state is S_V8) */
    if (d->v.sub == V8_XANIM && v8HitNow(c)) { d->v.xThen = XT_ALERT; v8XEnd(d); return; }   /* v8.4: hit / death: at once */
    if (d->v.sub != V8_XANIM && v8Duck(d)) return;                                            /* v8.4: DUCK 74 */
    if (d->v.prev != S_ALERT && d->v.goal != G_ALARM && d->v.sub != V8_ALARMANIM) {
        AIRecord *l = c->ailist;
        if (l != (AIRecord *)kGdIdle && l != ailistFindById(v8CalmListId(d)) && l != ailistFindById(GAILIST_SIMPLE_GUARD)) {
            b3hFlashlightOff(c->chrnum); d->v.sub = V8_NONE; d->state = S_ALERT; return;   /* the stock list took over */
        }
        if (noticed(c) || chrSawDeath(c)) {
            if (d->v.sub != V8_XANIM) { v8Alert(d); return; }
            d->v.xAbort = 1; d->v.xThen = XT_ALERT;   /* v8.4: a reaction anim ends at its next clean frame (69 / 70: any) */
        }
    } else if (d->v.sub == V8_COVER || d->v.sub == V8_COVERHOLD) {
        PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
        if (bp && dxz(&bp->pos, &c->prop->pos) < 3.0f * V8M) { v8Alert(d); return; }   /* Bond is right there: fight */
    }
    switch (d->v.sub) {
    case V8_IDLE:   /* v8.3: an ext one-shot (CHECK_WATCH 29, RADIO_EAR 66) holds its last frame (actAnim holdLastFrame):
                     * back to the stock idle, else the post stayed in ACT_ANIM and never idled again */
        if (v8AnimOver(c) || dt > 8 * B3V8_TPS) { v8StopAnim(c); v8Home(d); }
        return;
    case V8_STOP:
        if (dt >= (x ? x->stopAll : 0) * B3V8_TPS) {
            d->v.sub = V8_NONE; d->state = S_CALM;
            d->cur = (s16)((d->cur + 1) % r->nroute);
            if (d->pads[d->cur] >= 0) chrGoToPad(c, d->pads[d->cur], SPEED_WALK);
        }
        return;
    case V8_ANCHOR: {
        ModelAnimation *cur = c->actiontype == ACT_ANIM ? objecthandlerGetModelAnim(c->model) : NULL;
        ModelAnimation *open = extFr(B3GD_ANIM_LOCKER_OPEN, 72), *rum = extFr(B3GD_ANIM_LOCKER_RUMMAGE, 120);
        if (B3GD_LOCKER_DOOR && cur && cur == open && rum && v8AnimOver(c)) {   /* LOCKER_OPEN's last frame = RUMMAGE f0 */
            actAnim(c, rum, 1); d->v.phase = 1; d->v.phaseT = D.now; return;
        }
        if (cur && (cur == rum || cur == extFr(B3GD_ANIM_WORKBENCH, 163) || cur == extFr(B3GD_ANIM_COLD_CORNER, 163))) {   /* loops */
            if ((D.now - d->v.phaseT > B3V8_TPS && v8AnchorBreak(cur, modelGetAnimFrame(c->model))) || dt > 10 * B3V8_TPS) { v8StopAnim(c); v8Back(d); }
            return;
        }
        if (cur && cur == open) { if (dt > 10 * B3V8_TPS) { v8StopAnim(c); v8Back(d); } return; }
        if ((dt > 2 * B3V8_TPS && v8AnimOver(c)) || dt > 5 * B3V8_TPS) v8Back(d);
        return; }
    case V8_FIT: {   /* v8.3 */
        f32 dx = d->v.tgt[0] - c->prop->pos.x, dz = d->v.tgt[2] - c->prop->pos.z, dd = sqrtf(dx * dx + dz * dz), st = B3V8_FIT_STEP_BG * D.s;
        PadRecord *fp = d->v.fitPad >= 0 ? padRec(d->v.fitPad) : NULL;
        s32 froom = fp ? (fp->stan ? fp->stan->room : -1) : d->v.fitRoom;   /* v8.4: fitPad -2 = a position fit (lamp spot) */
        if (dd <= B3V8_FIT_OK_BG * D.s) { v8FitDone(d, 1); return; }
        if ((!fp && d->v.fitPad != -2) || dd > B3V8_FIT_MAX_BG * D.s || dt > B3V8_FIT_TICKS || c->actiontype != ACT_STAND) { v8FitDone(d, 0); return; }
        if (st > dd) st = dd;
        if (!stepTo(c, c->prop->pos.x + dx / dd * st, c->prop->pos.z + dz / dd * st, froom)) v8FitDone(d, 0);
        return; }
    case V8_LWAIT: case V8_LGIVE: case V8_LTAKE:   /* v8.3.2: the pair is run by v8Light() (both together) */
        return;
    case V8_XANIM:   /* v8.4 */
        v8XTick(d, dt);
        return;
    case V8_LAMPGO: {   /* v8.4: walking to the lamp spot under the grate */
        f32 dx = d->v.tgt[0] - c->prop->pos.x, dz = d->v.tgt[2] - c->prop->pos.z, dd = sqrtf(dx * dx + dz * dz);
        if (c->actiontype == ACT_GOPOS && dt <= 10 * B3V8_TPS) return;
        if (dd <= B3V8_FIT_MAX_BG * D.s && c->actiontype == ACT_STAND) { v8FitPos(d, d->v.tgt[0], d->v.tgt[1], d->v.tgt[2], D.w.grateRoom[d->v.grate], FIT_LAMP); return; }
        v8LampUp(d, 0);   /* did not get there: the stock lamp where he stands */
        return; }
    case V8_BECKON:   /* v8.3: BECKON 65 ends on stock idle f0 */
        if ((dt > 20 && v8AnimOver(c)) || dt > 3 * B3V8_TPS) { v8StopAnim(c); v8FetchBack(d); }
        return;
    case V8_REACT:
        if ((dt > d->v.reactMin && v8AnimOver(c)) || dt > 3 * B3V8_TPS) v8Continue(d);
        return;
    case V8_GO: {
        s32 arrived = 0;
        if (d->v.tgtPad >= 0) arrived = nearPad(c, d->v.tgtPad, d->v.goal == G_SEARCH && !d->v.lamp ? B3V8_SEARCH_ARRIVE_BG : B3GD_ARRIVE_BG);
        else {
            B3Gd *k = v8ByChr(d->v.tgtChr);
            arrived = !k || !k->c || !k->c->prop || dxz(&k->c->prop->pos, &c->prop->pos) < 70.0f * D.s;
        }
        if (arrived && (d->v.goal == G_ANCHOR || d->v.goal == G_LIGHT) && c->actiontype == ACT_GOPOS && dt <= 20 * B3V8_TPS) arrived = 0;   /* v8.3: the walk ends on the anchor pad */
        if (arrived || dt > 20 * B3V8_TPS) { v8Arrive(d); return; }
        if (chrHasStoppedOrPatroling(c)) {
            if (d->v.tgtPad >= 0) chrGoToPad(c, d->v.tgtPad, (SPEED)d->v.mate); else chrGoToChr(c, d->v.tgtChr, (SPEED)d->v.mate);
        }
        return; }
    case V8_LAMP:
        if (dt >= B3V8_LAMP_TICKS) { b3hFlashlightOff(c->chrnum); d->v.lamp = 0; v8Look(d); }
        return;
    case V8_LOOK:
        if (dt >= B3V8_LOOK_TICKS && (v8AnimOver(c) || dt > 6 * B3V8_TPS)) { v8Susp(d); v8Back(d); }
        return;
    case V8_TURN:
        if (dt >= B3V8_LOOK_TICKS && (v8AnimOver(c) || dt > 6 * B3V8_TPS)) { v8StopAnim(c); v8Susp(d); v8Home(d); }
        return;
    case V8_EXAMINE:
        if (dt > 150 && (v8AnimOver(c) || dt > 5 * B3V8_TPS)) v8AfterExamine(d);
        return;
    case V8_ALARMANIM:
        if (c->actiontype != ACT_STARTALARM || dt > 6 * B3V8_TPS) v8Alert(d);
        return;
    case V8_COVER:
        if (nearPad(c, d->v.tgtPad, B3GD_ARRIVE_BG) || dt > 4 * B3V8_TPS) {
            s32 i;
            for (i = 0; i < g_b3v8NCovers && D.w.coverPad[i] != d->v.tgtPad; i++) {}
            if (i < g_b3v8NCovers && g_b3v8Covers[i].crouch) check_if_able_to_then_kneel(c);
            PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
            if (bp) v8FaceTo(c, bp->pos.x, bp->pos.z);
            v8Begin(d, V8_COVERHOLD);
        } else if (chrHasStoppedOrPatroling(c)) chrGoToPad(c, d->v.tgtPad, SPEED_RUN);
        return;
    case V8_COVERHOLD:
        if (dt >= B3V8_COVER_HOLD) v8Alert(d);
        return;
    case V8_FLEE:
        if (dt >= B3V8_FLEE_TICKS || nearPad(c, d->v.tgtPad, B3GD_ARRIVE_BG)) { if (d->v.prev == S_ALERT) v8Alert(d); else { v8Susp(d); v8Back(d); } }
        else if (chrHasStoppedOrPatroling(c)) chrGoToPad(c, d->v.tgtPad, SPEED_RUN);
        return;
    case V8_BACK:   /* v8.3: let the stock walk end on the pad (it stops within 30 units), then fit if the pad anim needs it */
        if ((nearPad(c, d->homePad, B3GD_ARRIVE_BG) && c->actiontype != ACT_GOPOS) || dt > 20 * B3V8_TPS) v8BackHome(d);
        else if (chrHasStoppedOrPatroling(c)) chrGoToPad(c, d->homePad, SPEED_WALK);
        return;
    default:
        v8Back(d);
        return;
    }
}

/* ---------------------------------------------------------------- 7.18 danger (both calm and alerted) */
static s32 v8Danger(B3Gd *d) {
    ChrRecord *c = d->c; const B3NpcRow *r = v8r(d);
    f32 pos[3], cand[40][3]; s32 pads[40], n = 0, room = roomOfChr(c);
    if (room < 0 || D.now - d->v.traceT < 5 * B3V8_TPS || !b3hDanger(room, pos)) return 0;
    if (fabsf(pos[0] - c->prop->pos.x) > 6.0f * V8M || fabsf(pos[2] - c->prop->pos.z) > 6.0f * V8M) return 0;
    d->v.traceT = D.now;
#define V8ADD(p) do { s32 p_ = (p); if (p_ >= 0 && n < 40) { PadRecord *pr = padRec(p_); pads[n] = p_; cand[n][0] = pr->pos.x / D.s; cand[n][1] = pr->pos.y / D.s; cand[n][2] = pr->pos.z / D.s; n++; } } while (0)
    V8ADD(d->homePad); V8ADD(v8HubPad(room));
    for (s32 k = 0; k < r->nroute && k < B3N_MAXROUTE; k++) V8ADD(d->pads[k]);
    for (s32 g = 0; g < g_b3v8NGrates; g++) if (D.w.grateRoom[g] == room) V8ADD(D.w.grateSearch[g]);
    for (s32 i = 0; i < g_b3v8NCovers; i++) if (D.w.coverRoom[i] == room) V8ADD(D.w.coverPad[i]);
    for (s32 i = 0; i < g_b3v8NFlee; i++) {   /* the doors and hubs here and next door (small rooms): run out */
        PadRecord *fp = D.w.fleePad[i] >= 0 ? padRec(D.w.fleePad[i]) : NULL;
        if (fp && (D.w.fleeRoom[i] == room || (dxz(&fp->pos, &c->prop->pos) < 8.0f * V8M && fabsf(fp->pos.y - c->prop->pos.y) < 100.0f * D.s))) V8ADD(D.w.fleePad[i]);
    }
#undef V8ADD
    f32 dz[3] = { pos[0] / D.s, pos[1] / D.s, pos[2] / D.s };
    s32 k = b3v8FleePick(dz, (const f32 (*)[3])cand, n);
    if (k < 0) return 0;
    printf("bunker3: guards v8: chr %d gets away from a grenade / mine\n", d->chrnum);
    v8StopAnim(c); setIdle(c); chrGoToPad(c, pads[k], SPEED_RUN);
    d->v.tgtPad = (s16)pads[k]; d->v.goal = G_NONE;
    v8Begin(d, V8_FLEE);
    return 1;
}

/* ---------------------------------------------------------------- v8.1 room crossings (door trace filter) */
static void v8TouchRoom(B3Gd *d) {
    s32 room = roomOfChr(d->c);
    if (room == d->v.lastRoom) return;
    if (d->v.lastRoom >= 0 && d->v.lastRoom < B3V8_MAXROOMS) D.w.roomTouch[d->v.lastRoom] = D.now;
    if (room >= 0 && room < B3V8_MAXROOMS) D.w.roomTouch[room] = D.now;
    d->v.lastRoom = (s16)room;
}

/* ---------------------------------------------------------------- 7.15 dark rooms */
static void v8Dark(B3Gd *d) {
    ChrRecord *c = d->c; const B3NpcRow *r = v8r(d);
    if (b3nLiveBeh(r) == B3N_BUNK) return;
    s32 dark = b3hRoomDark(roomOfChr(c));
    f32 base = (f32)b3nType(b3nLiveType(r))->vision * (d->state == S_SIT ? 0.5f : 1.0f);
    if (dark) c->visionrange = base * b3v8DarkVision(D.diff);   /* every scan: alert() resets the vision */
    if (dark && !d->v.dark) {
        d->v.dark = 1;
        if (v8Quiet(d) && d->state != S_V8 && v8Walker(d)) {
            if (b3v8DarkSearch(D.diff) == 1 && d->state == S_CALM && c->actiontype == ACT_STAND) chrTrySurprisedLookAround(c);
            else if (b3v8DarkSearch(D.diff) == 2) { s32 hub = v8HubPad(roomOfChr(c)); d->v.grate = -1; if (hub >= 0) v8React(d, hub, -1, G_HUB, 0); }
        }
    } else if (!dark && d->v.dark) { d->v.dark = 0; c->visionrange = base; }
}

/* ---------------------------------------------------------------- calm tick (S_CALM / S_STOP / S_SIT) */
static void v8CalmTick(B3Gd *d) {
    ChrRecord *c = d->c; const B3NpcRow *r = v8r(d); const B3V8Row *x = v8x(d);
    s32 gi = (s32)(d - D.g), scan = ((D.now + gi) % 30) == 0, room;
    if (!x || !alive(c) || !v8Fighter(d)) return;
    if (d->state != S_SIT && v8Duck(d)) return;   /* v8.4: DUCK 74 (a shot just missed him: then the stock alert) */
    if (d->v.idleOn) {
        if (noticed(c) || chrSawDeath(c)) { v8Alert(d); return; }
        if (x->idle == B3V8_IDLE_TALK || x->idle == B3V8_IDLE_LISTEN) {   /* the partner left or died: stop talking */
            B3Gd *p = x->pair >= 0 && x->pair < B3V8_MAXGD && D.w.rowGd[x->pair] >= 0 ? &D.g[D.w.rowGd[x->pair]] : NULL;
            if (!p || !alive(p->c) || p->state != S_CALM) { v8StopAnim(c); d->v.idleOn = 0; }
        }
    }
    if (d->v.susp && D.now >= d->v.suspUntil) { d->v.susp = 0; c->hearingscale = b3nType(b3nLiveType(r))->hearing / 1000.0f; }
    /* 7.8 suspicious: a short stock look around every 12 s at the own post */
    if (d->v.susp && d->state == S_CALM && b3nLiveBeh(r) != B3N_PATROL && !d->v.idleOn && c->actiontype == ACT_STAND && v8OnCalmList(d) &&
        ((D.now - d->v.suspUntil) % (12 * B3V8_TPS)) == 0 && !alarmIsActive() && !noticed(c)) {
        chrTrySurprisedLookAround(c); v8Begin(d, V8_IDLE); return;
    }
    if (alarmIsActive() || !v8Quiet(d)) return;   /* the stock list is reacting / on an errand: leave it alone */
    if (scan) {
        room = roomOfChr(c);
        v8Dark(d);
        if (d->state == S_V8) return;
        if (v8Danger(d)) return;
        if (v8AimUp(d, room)) return;   /* v8.4: AIM_UP 69 at a noise in the shaft above */
        /* 7.1 bodies */
        for (s32 k = 0; k < D.n; k++) {
            B3Gd *o = &D.g[k];
            if (o == d || v8Bit(d->v.bodySeen, k) || !v8Dead(o) || roomOfChr(o->c) != room) continue;
            if (dxz(&o->c->prop->pos, &c->prop->pos) > B3V8_BODY_SEE_M * V8M || !v8SameFloor(&o->c->prop->pos, &c->prop->pos)) continue;
            v8BodyFound(d, o); return;
        }
        /* 7.9 partner gone */
        if (x->pair >= 0 && b3v8PairOn(D.diff, x->pairFrom) && x->pair < B3V8_MAXGD && D.w.rowGd[x->pair] >= 0 && d->v.partnerT >= 0) {
            B3Gd *p = &D.g[D.w.rowGd[x->pair]];
            if (p->state == S_DONE && p->c && !alive(p->c) && !v8Bit(d->v.bodySeen, D.w.rowGd[x->pair])) {   /* not if it already saw the body */
                if (!d->v.partnerT) d->v.partnerT = D.now;
                else if (D.now - d->v.partnerT >= b3v8PartnerWait(D.diff) && v8Walker(d)) {
                    d->v.partnerT = -1;
                    printf("bunker3: guards v8: chr %d misses its partner chr %d\n", d->chrnum, p->chrnum);
                    if (p->c->prop) {
                        s32 pi = D.w.rowGd[x->pair];
                        v8SetBit(d->v.bodySeen, pi); d->v.grate = -1;
                        if (D.w.bodyReported[pi]) v8React(d, -1, p->chrnum, G_HUB, 0);
                        else { D.w.bodyReported[pi] = 1; v8React(d, -1, p->chrnum, G_BODY, 0); }
                    } else if (p->homePad >= 0) { d->v.grate = -1; v8React(d, p->homePad, -1, G_POST, 0); }
                    return;
                }
            }
        }
        /* 7.10 traces: an open grate (SA+), a door off its rest state (00/007) */
        if (v8Walker(d)) {
            s32 tr = b3v8Traces(D.diff);
            for (s32 g = 0; (tr & B3V8_TRACE_GRATE) && g < g_b3v8NGrates; g++) {
                if (!(D.w.grateOpen & (1u << g)) || (d->v.gratesSeen & (1u << g)) || D.w.grateRoom[g] != room) continue;
                d->v.gratesSeen |= 1u << g; d->v.grate = (s16)g; d->v.lamp = 0;
                v8FaceTo(c, g_b3v8Grates[g].c[0] * D.s, g_b3v8Grates[g].c[2] * D.s);
                v8React(d, D.w.grateSearch[g], -1, G_SEARCH, 1);
                return;
            }
            /* v8.1: not a door a guard (or this patroller itself) just used: Main's hook only sees "open", not who */
            if ((tr & B3V8_TRACE_DOOR) && room >= 0 && room < B3V8_MAXROOMS && !(d->v.doorRoomSeen[room >> 5] & (1u << (room & 31))) &&
                D.now - D.w.roomTouch[room] >= B3V8_DOOR_QUIET_SEC * B3V8_TPS && b3hDoorOffRest(room)) {
                d->v.doorRoomSeen[room >> 5] |= 1u << (room & 31); d->v.grate = -1;
                v8React(d, v8HubPad(room), -1, G_HUB, 0); return;
            }
            /* 7.14 wet footprints (SA+) */
            if (b3v8FootprintsOn(D.diff) && D.now - d->v.fpT > 30 * B3V8_TPS && b3hFootprints(room)) {
                d->v.fpT = D.now; d->v.grate = -1;
                v8React(d, -1, -1, G_HUB, 0); return;
            }
        }
    }
    /* v8.3: if coldBreak is set, after B3V8_SMOKE_CYCLES loops of SMOKE_IDLE, at the loop seam (f0 = stock idle f0),
     * one COLD_CORNER 63 (rubs the hands, stamps); back to smoking at its break f147.
     * v8.3.1: the generator never sets coldBreak (S3_smoker stands at the warm exhaust chimney). */
    if (d->v.idleOn && x->idle == B3V8_IDLE_SMOKE && x->coldBreak && d->state == S_CALM && c->actiontype == ACT_ANIM && v8OnCalmList(d)) {
        ModelAnimation *sm = ext(PORT_ANIMEXT_GUARD_SMOKE_IDLE), *cold = extFr(B3GD_ANIM_COLD_CORNER, 163), *cur = objecthandlerGetModelAnim(c->model);
        f32 f = modelGetAnimFrame(c->model);
        if (cold && sm && (cur == sm || cur == cold)) {
            if (f < d->v.lastFrame) d->v.loops++;
            d->v.lastFrame = f;
            if (cur == sm && d->v.loops >= B3V8_SMOKE_CYCLES && f < 4.0f) { actAnim(c, cold, 1); d->v.loops = 0; d->v.lastFrame = 0.0f; }
            else if (cur == cold && (f >= 147.0f || d->v.loops > 0)) { actAnim(c, sm, 1); d->v.loops = 0; d->v.lastFrame = 0.0f; }
        }
        return;
    }
    if (d->state != S_CALM || c->actiontype != ACT_STAND || !v8OnCalmList(d)) return;
    if (b3nLiveBeh(r) == B3N_PATROL || r->turnEvery) return;
    /* 7.4 talk / listen / smoke loops */
    if (x->idle == B3V8_IDLE_TALK || x->idle == B3V8_IDLE_LISTEN) {
        B3Gd *p = x->pair >= 0 && x->pair < B3V8_MAXGD && D.w.rowGd[x->pair] >= 0 ? &D.g[D.w.rowGd[x->pair]] : NULL;
        if (p && alive(p->c) && p->state == S_CALM && !d->v.idleOn) {
            if (p->c->prop) v8FaceTo(c, p->c->prop->pos.x, p->c->prop->pos.z);
            if (check_if_able_to_then_perform_animation(c, x->idle == B3V8_IDLE_TALK ? ANIM_conversation : ANIM_conversation_listener, 0, -1, 0, 16)) {
                modelSetAnimLooping(c->model, 0.0f, 16.0f);   /* stock talk / listen pair, looped like actAnim(.., 1) */
                d->v.idleOn = 1;
            }
        }
        return;
    }
    if (x->idle == B3V8_IDLE_SMOKE) {
        ModelAnimation *a = ext(PORT_ANIMEXT_GUARD_SMOKE_IDLE);   /* 54 (anim-v25fix 1b6b066, in Main's enum since v28.2 c962a51) */
        /* v8.5: SMOKE_LEAN 76 against the crate - only gated, delivered with its frame count, and on the own pad facing its
         * live look (the crate sits behind him along -look), and only if Main's loop table has 76; otherwise 54 as before */
        ModelAnimation *ln = B3GD_SMOKE_LEAN && portAnimExtIsLoop(B3GD_ANIM_SMOKE_LEAN) ? extFr(B3GD_ANIM_SMOKE_LEAN, B3GD_SMOKE_LEAN_FRAMES) : NULL;   /* a one-shot 76 would freeze on its last frame: loop only */
        if (ln && !d->v.idleOn && d->homePad >= 0 && nearPad(c, d->homePad, B3V8_FIT_OK_BG)) { facePadLook(c, d->homePad); a = ln; }
        if (a && !d->v.idleOn) { actAnim(c, a, 1); d->v.idleOn = 1; d->v.loops = 0; d->v.lastFrame = 0.0f; return; }
    }
    /* v8.3: B1_maptable studies the map (MAPTABLE 64, fitted to the pad: 51 cm off the table edge) - only on the pad */
    if (x->idle == B3V8_IDLE_CLIPBOARD) {
        ModelAnimation *a = extFr(B3GD_ANIM_MAPTABLE, 163);
        if (a && !d->v.idleOn && d->homePad >= 0 && nearPad(c, d->homePad, B3V8_FIT_OK_BG)) { facePadLook(c, d->homePad); actAnim(c, a, 1); d->v.idleOn = 1; return; }
    }
    /* 7.7 bored one-shots at the own pad, every 25..45 s */
    if ((x->idle == B3V8_IDLE_BORED || x->idle == B3V8_IDLE_CLIPBOARD || x->idle == B3V8_IDLE_SMOKE) && D.now >= d->v.next) {
        static const s32 kBored[] = { ANIM_yawning, ANIM_scratching_leg, ANIM_swatting_flies, ANIM_sneeze };
        f32 q = v8rand();
        /* CLIPBOARD (B1_maptable) without MAPTABLE 64 (not in Main's enum / not on its pad): stock bored idles */
        if (q < 0.25f) { ModelAnimation *a = ext(PORT_ANIMEXT_GUARD_CHECK_WATCH); if (a) actAnim(c, a, 0); else chrTrySurprisedLookAround(c); }
        else check_if_able_to_then_perform_animation(c, kBored[(s32)(v8rand() * 4.0f) & 3], 0, -1, ANIM_IDLE_POSE_WHEN_COMPLETE, 16);
        v8Begin(d, V8_IDLE);
    }
}

/* ---------------------------------------------------------------- alerted tick (S_ALERT) */
static void v8AlertTick(B3Gd *d) {
    ChrRecord *c = d->c; const B3NpcRow *r = v8r(d); const B3V8Row *x = v8x(d);
    if (!x || !alive(c) || !v8Fighter(d)) return;
    if (v8Duck(d) || v8Shoulder(d) || v8Reload(d)) return;   /* v8.4: DUCK 74, SHOULDER_HOLD 72, RELOAD 73 */
    if (((D.now + (s32)(d - D.g)) % 30) == 0) {
        v8Dark(d);
        if (v8Danger(d)) return;
        /* hold rows (S3_smoker) never leave their room: Main's leash brings them back */
        if (x->hold && d->homePad >= 0 && d->homeRoom >= 0 && roomOfChr(c) >= 0 && roomOfChr(c) != d->homeRoom) {
            setIdle(c); chrGoToPad(c, d->homePad, SPEED_RUN); d->state = S_LEASH; d->leashT = D.now; return;
        }
    }
    if (D.diff < 3 || !v8Walker(d) || b3nLiveType(r) == B3N_SNP || c->ailist == ailistFindById(GAILIST_SIMPLE_GUARD_ALARM_RAISER)) return;   /* a Melder runs to its alarm first */
    /* 7.16 dodge, 007 */
    if (((D.now + (s32)(d - D.g)) % B3V8_TPS) == 0 && b3hBondAimsAt(c->chrnum) && b3v8DodgeOk(D.diff, d->v.dodges, D.now - d->v.dodgeT, v8rand())) {
        if (v8rand() < 0.33f ? actor_rolls_fires_crouched(c) : actor_steps_sideways(c)) { d->v.dodges++; d->v.dodgeT = D.now; }
    }
    /* 7.17 cover, 007, once per guard, 2 s after it turned hostile */
    if (!d->v.coverTried) {
        PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
        if (!d->v.chk) d->v.chk = D.now;
        else if (bp && D.now - d->v.chk > 2 * B3V8_TPS) {
            f32 gp[3] = { c->prop->pos.x / D.s, c->prop->pos.y / D.s, c->prop->pos.z / D.s }, bq[3] = { bp->pos.x / D.s, bp->pos.y / D.s, bp->pos.z / D.s };
            s32 k = b3v8CoverPick(D.diff, roomOfChr(c), D.w.coverRoom, gp, bq, (const f32 (*)[3])D.w.coverPos, (const f32 (*)[3])D.w.coverLook, D.w.coverUsed, g_b3v8NCovers, v8rand());
            d->v.coverTried = 1;
            if (k >= 0 && D.w.coverPad[k] >= 0) {
                D.w.coverUsed[k] = 1;
                printf("bunker3: guards v8: chr %d takes cover at %s\n", c->chrnum, g_b3v8Covers[k].pad);
                setIdle(c); chrGoToPad(c, D.w.coverPad[k], SPEED_RUN);
                d->v.tgtPad = (s16)D.w.coverPad[k]; d->v.goal = G_NONE;
                v8Begin(d, V8_COVER);
            }
        }
    }
}

/* ---------------------------------------------------------------- v8.3.2 lighter pair (LIGHTER_GIVE 67 / LIGHTER_TAKE 68) */
/* W1_talk2 asks W1_talk1 for a light now and then: he stops listening, walks to W1_lightgive_taker (the fitted root of the
 * Animation Bot's pair, designer c2b0a5b), shuffles onto it (V8_FIT, 1 BG) and faces it (look -Z); the giver stands on
 * his own pad facing his pad look (+Z). Both start their one-shot in the same tick (67 / 68 begin and end on the stock idle
 * f0), then the giver is calm on his pad again and the taker walks back to his. Inert (no walk) unless both anims are in
 * Main's enum with the delivered 112 frames. Ends at once for both when one of them notices Bond / is hit / sees a death or
 * the alarm (v8Tick -> v8Alert), when a body lies in the room, when the other is busy with something else (grate, fetch),
 * or on a timeout. Every difficulty (Bunker 3 is a new level). */
static ModelAnimation *v8LightGive(void) { return extFr(B3GD_ANIM_LIGHTER_GIVE, 112); }
static ModelAnimation *v8LightTake(void) { return extFr(B3GD_ANIM_LIGHTER_TAKE, 112); }
static void v8LightEnd(const char *why) {
    B3Gd *g = &D.g[D.w.lightG], *t = &D.g[D.w.lightT];
    D.w.lightOn = 0; D.w.lightNext = D.now + (B3V8_LIGHT_EVERY_SEC + 7 * D.diff) * B3V8_TPS;
    printf("bunker3: guards v8: lighter chr %d -> chr %d: %s\n", g->chrnum, t->chrnum, why);
    if (alive(g->c) && g->state == S_V8 && (g->v.sub == V8_LWAIT || g->v.sub == V8_LGIVE)) { v8StopAnim(g->c); v8Home(g); }
    if (alive(t->c) && t->state == S_V8 && (t->v.sub == V8_LTAKE || (t->v.sub == V8_GO && t->v.goal == G_LIGHT) ||
                                           (t->v.sub == V8_FIT && t->v.fitKind == FIT_LIGHT))) { v8StopAnim(t->c); v8Back(t); }
}
/* the taker's fit ended: on the root -> both play; blocked / too far -> back */
static void v8LightFit(B3Gd *d, s32 ok) {
    B3Gd *g = D.w.lightOn && D.w.lightG >= 0 ? &D.g[D.w.lightG] : NULL;
    ModelAnimation *ag = v8LightGive(), *at = v8LightTake();
    if (!g || d != &D.g[D.w.lightT] || !ok || !ag || !at || !alive(g->c) || g->state != S_V8 || g->v.sub != V8_LWAIT ||
        !nearPad(g->c, g->homePad, B3V8_FIT_OK_BG)) {
        if (D.w.lightOn && d == &D.g[D.w.lightT]) v8LightEnd(ok ? "giver not ready" : "taker spot blocked");   /* sub is still V8_FIT / FIT_LIGHT: back */
        else v8Back(d);
        return;
    }
    facePadLook(g->c, g->homePad); facePadLook(d->c, D.w.lightPad);
    actAnim(g->c, ag, 0); actAnim(d->c, at, 0);   /* one-shots, same tick */
    v8Begin(g, V8_LGIVE); v8Begin(d, V8_LTAKE);
    D.w.lightOn = 2; D.w.lightT0 = D.now;
    printf("bunker3: guards v8: lighter: chr %d gives chr %d a light\n", g->chrnum, d->chrnum);
}
static s32 v8LightBody(B3Gd *g) {
    s32 room = roomOfChr(g->c);
    for (s32 k = 0; k < D.n; k++) {
        B3Gd *o = &D.g[k];
        if (o != g && v8Dead(o) && roomOfChr(o->c) == room && v8SameFloor(&o->c->prop->pos, &g->c->prop->pos) &&
            dxz(&o->c->prop->pos, &g->c->prop->pos) <= B3V8_BODY_SEE_M * V8M) return 1;
    }
    return 0;
}
static void v8Light(void) {
    if (D.w.lightPad < 0 || D.w.lightG < 0 || D.w.lightT < 0) return;
    B3Gd *g = &D.g[D.w.lightG], *t = &D.g[D.w.lightT];
    if (!D.w.lightOn) {
        if (D.now < D.w.lightNext || alarmIsActive() || !v8LightGive() || !v8LightTake()) return;
        /* both calm on their pads (the talk / listen loop may run), quiet, nothing else going on */
        if (!alive(g->c) || !alive(t->c) || g->state != S_CALM || t->state != S_CALM || !v8Quiet(g) || !v8Quiet(t) || !v8Walker(t) ||
            !nearPad(g->c, g->homePad, B3V8_FIT_OK_BG) || !nearPad(t->c, t->homePad, B3GD_ARRIVE_BG) || v8LightBody(g)) {
            D.w.lightNext = D.now + 10 * B3V8_TPS; return;   /* try again in 10 s */
        }
        g->v.idleOn = t->v.idleOn = 0;
        v8StopAnim(g->c); setIdle(g->c); facePadLook(g->c, g->homePad); v8Begin(g, V8_LWAIT);
        v8Go(t, D.w.lightPad, -1, SPEED_WALK, G_LIGHT);
        D.w.lightOn = 1; D.w.lightT0 = D.now;
        printf("bunker3: guards v8: lighter: chr %d walks over to chr %d for a light\n", t->chrnum, g->chrnum);
        return;
    }
    /* running: both must still be in it */
    s32 gIn = alive(g->c) && g->state == S_V8 && (g->v.sub == V8_LWAIT || g->v.sub == V8_LGIVE);
    s32 tIn = alive(t->c) && t->state == S_V8 && (t->v.sub == V8_LTAKE || (t->v.sub == V8_GO && t->v.goal == G_LIGHT) ||
                                                 (t->v.sub == V8_FIT && t->v.fitKind == FIT_LIGHT));
    if (!gIn || !tIn) { v8LightEnd(!gIn ? "giver broke off" : "taker broke off"); return; }
    if (alarmIsActive() || v8LightBody(g)) { v8LightEnd(alarmIsActive() ? "alarm" : "body in the room"); return; }
    if (D.w.lightOn == 1 && D.now - D.w.lightT0 > (B3V8_LIGHT_GO_SEC + 2) * B3V8_TPS) { v8LightEnd("taker did not get there"); return; }
    if (D.w.lightOn == 2 && ((D.now - D.w.lightT0 > 20 && v8AnimOver(g->c) && v8AnimOver(t->c)) || D.now - D.w.lightT0 > B3V8_LIGHT_PLAY_SEC * B3V8_TPS))
        v8LightEnd("done");
}

/* ---------------------------------------------------------------- 7.2 radio check (M7) */
static void v8Radio(void) {
    s32 per = b3v8RadioPeriod(D.diff);
    if (!per || D.w.radioGuard < 0 || alarmIsActive()) return;
    B3Gd *rg = &D.g[D.w.radioGuard];
    if (!alive(rg->c) || !v8Quiet(rg)) return;   /* nobody (quiet) at the radio: no check */
    if (!D.w.radioOn) {
        if (D.now < D.w.radioNext) return;
        D.w.radioOn = 1; D.w.radioIdx = 0; D.w.radioMissing = -1; D.w.radioNext = D.now;
        b3hRadioText(0, g_b3v8RadioPad);
        v8RadioEar(rg);   /* v8.3: RADIO_EAR 66 (stock stand until Main's enum has it) */
        return;
    }
    if (D.now - D.w.radioNext < b3v8RadioGap()) return;
    D.w.radioNext = D.now;
    for (; D.w.radioIdx < D.n; D.w.radioIdx++) {
        B3Gd *k = &D.g[D.w.radioIdx]; const B3V8Row *x = v8x(k);
        if (!x || !x->radioAsk || k == rg) continue;
        if (!k->c || alive(k->c) || D.w.bodyReported[D.w.radioIdx] || D.w.radioSent[D.w.radioIdx]) { D.w.radioIdx++; return; }   /* answers (or nothing to do) */
        if (D.w.radioMissing < 0) { D.w.radioMissing = D.w.radioIdx; b3hRadioText(1, g_b3NpcRows[k->row].pad); v8RadioEar(rg); }
        D.w.radioIdx++; return;
    }
    D.w.radioOn = 0; D.w.radioNext = D.now + per;
    if (D.w.radioMissing < 0) { b3hRadioText(2, g_b3v8RadioPad); return; }
    B3Gd *m = &D.g[D.w.radioMissing], *best = NULL; f32 bd = 0.0f;
    D.w.radioSent[D.w.radioMissing] = 1;
    if (m->homePad < 0) return;
    for (s32 i = 0; i < D.n; i++) {
        B3Gd *o = &D.g[i];
        if (o == rg || !alive(o->c) || !v8Walker(o) || !v8Quiet(o) || !v8Free(o)) continue;
        f32 dd = v8Dist(&o->c->prop->pos, &padRec(m->homePad)->pos);
        if (!best || dd < bd) { best = o; bd = dd; }
    }
    if (best) {
        printf("bunker3: guards v8: radio check: chr %d goes to look at %s\n", best->chrnum, g_b3NpcRows[m->row].pad);
        best->v.grate = -1;
        v8React(best, m->homePad, -1, G_POST, 0);
    }
}

#ifdef B3GD_TEST   /* harness only (port/tools/bunker3_npc_v8/test_sim.c) */
s32 b3gdTestState(s32 chrnum, s32 *sub, s32 *goal, s32 *prev) {
    B3Gd *d = v8ByChr(chrnum);
    if (!d) return -1;
    if (sub) *sub = d->v.sub;
    if (goal) *goal = d->v.goal;
    if (prev) *prev = d->v.prev;
    return d->state;
}
#endif

/* ---------------------------------------------------------------- v8.6 shift change (plan 7.5) */
/* SH_WALK: the relief guard walks to the sleeper's stand pad (K1_sleeperN, the floor beside the bunk); SH_WAKE: 78 on him
 * and 53 on the sleeper, started in the same tick; then the rows swap (the woken one = the K1_guard1 post, walks there
 * over v8Back; the relief guard = the bunk row); SH_GO: he waits until the bunk is free; SH_DOWN: root onto the bunk pad
 * (facing = the bunk pose yaw, like the spawned sleepers), 77, then 52 looped = a normal sleeper (tickOne / bunkWake).
 * Before the wake an alarm / Bond / a death / the sleeper waking on his own -> he goes back to his post; from the wake
 * on Bond / alarm / a death -> both alerted at once (no anim waits); a body in K1 never starts it, a running one ends. */
enum { SH_IDLE, SH_WALK, SH_WAKE, SH_GO, SH_DOWN, SH_DONE };
static ModelAnimation *shLieDown(void) { return B3GD_SHIFT_CHANGE ? extFr(B3GD_ANIM_BUNK_LIE_DOWN, B3GD_ANIM_LIE_DOWN_FRAMES) : NULL; }
static ModelAnimation *shWaker(void) { return B3GD_SHIFT_CHANGE ? extFr(B3GD_ANIM_WAKE_SLEEPER, B3GD_ANIM_WAKE_SLEEPER_FRAMES) : NULL; }
static s32 shOn(void) { return B3GD_SHIFT_CHANGE && g_b3v8ShiftRelief && D.diff >= 1 && D.bunkLie && shLieDown() && shWaker() && bunkLieAnim() && bunkWakeAnim(); }
static B3Gd *shG(void) { return D.sh.g >= 0 ? &D.g[D.sh.g] : NULL; }
static B3Gd *shS(void) { return D.sh.s >= 0 ? &D.g[D.sh.s] : NULL; }
static s32 shLying(B3Gd *s) {
    return s && alive(s->c) && s->state == S_CALM && b3nLiveBeh(v8r(s)) == B3N_BUNK && s->c->actiontype == ACT_ANIM && objecthandlerGetModelAnim(s->c->model) == bunkLieAnim();
}
static s32 shThreat(B3Gd *d) { return noticed(d->c) || chrSawDeath(d->c); }
static s32 shBodyIn(s32 room) { for (s32 i = 0; i < D.n; i++) if (v8Dead(&D.g[i]) && roomOfChr(D.g[i].c) == room) return 1; return 0; }
static void shEnd(const char *why) {
    printf("bunker3: guards v8: shift change %s\n", why);
    D.sh.ph = SH_DONE; D.sh.done = 1;
}
static void shBack(B3Gd *g, const char *why) {   /* before the wake: he goes back to his post, the sleeper sleeps on */
    if (g && alive(g->c) && g->state == S_SHIFT) { g->state = S_V8; g->v.prev = S_CALM; g->v.sub = V8_NONE; g->v.goal = G_NONE; v8Back(g); }
    shEnd(why);
}
static void shAlert(B3Gd *d) { if (d && alive(d->c) && d->state == S_SHIFT) alert(d, v8r(d)); }
/* radio / wake() on a guard in the shift change */
static void v8ShiftWake(B3Gd *d) {
    if (D.sh.ph == SH_WALK && d == shG()) { alert(d, v8r(d)); shEnd("ended: radio call while walking"); return; }
    shAlert(shG()); shAlert(shS());
    if (D.sh.ph != SH_DONE) shEnd("ended: radio call, both alerted");
}
/* the relief guard is a sleeper now: 52 looped on the bunk, dozing like the spawned ones */
static void shLie(B3Gd *g) {
    ChrRecord *c = g->c; const B3NpcType *t = b3nType(b3nLiveType(v8r(g)));
    setIdle(c); actAnim(c, bunkLieAnim(), 1); face(c, D.sh.bunkYaw);
    c->visionrange = 0.0f; c->hearingscale = t->hearing / 1000.0f * 0.3f;
    g->state = S_CALM; g->v.sub = V8_NONE; g->v.goal = G_NONE; g->v.idleOn = 0;
}
/* root x/z onto a pad (tile below it in the room, no volume test: the bunk pad, where the spawned sleepers stood) */
static s32 shPlace(ChrRecord *c, s32 pad, s32 room) {
    PropRecord *p = c ? c->prop : NULL; PadRecord *r; StandTile *t; coord3d q; u8 rooms[2];
    if (!p || !p->stan || !c->model || pad < 0 || room < 0) return 0;
    r = padRec(pad); q = p->pos; q.x = r->pos.x; q.z = r->pos.z;
    rooms[0] = (u8)room; rooms[1] = 0xff;
    t = stanFindTileBelowPos(&q, rooms, NULL);
    if (!t || t->room != room) return 0;
    sub_GAME_7F03D058(p, FALSE);
    p->pos = q; p->stan = t; c->chrflags |= CHRFLAG_INIT; setsuboffset(c->model, &q); chrDetectRooms(c);
    sub_GAME_7F03D058(p, TRUE);
    return 1;
}
static void shStart(void) {
    B3Gd *g = NULL, *s = NULL; f32 bd = 0.0f;
    D.sh.next = D.now + B3V8_SHIFT_RETRY_SEC * B3V8_TPS;
    for (s32 i = 0; i < D.n; i++) if (!strcmp(g_b3NpcRows[D.g[i].row].pad, g_b3v8ShiftRelief)) g = &D.g[i];
    if (!g || !alive(g->c)) { if (g && !alive(g->c)) shEnd("off: the relief guard is dead"); return; }
    if (alarmIsActive() || g->state != S_CALM || !v8Quiet(g) || !nearPad(g->c, g->homePad, B3V8_FIT_OK_BG) || shBodyIn(g->homeRoom)) return;
    for (s32 i = 0; i < D.n; i++) if (D.g[i].state == S_V8 && D.g[i].v.prev != S_ALERT && D.g[i].v.goal != G_NONE && roomOfChr(D.g[i].c) == g->homeRoom) return;   /* a search in K1 */
    for (s32 k = 0; k < g_b3v8NShiftSleepers; k++)
        for (s32 i = 0; i < D.n; i++) {
            B3Gd *o = &D.g[i]; const B3NpcRow *r = v8r(o); f32 yaw = 0.0f; s32 fp;
            if (strcmp(r->pad, g_b3v8ShiftSleepers[k]) || !shLying(o) || !rowBunkLie(r, &yaw) || !r->alt || (fp = npcPad(r->alt)) < 0) continue;
            f32 dd = dxz(&g->c->prop->pos, &padRec(fp)->pos);
            if (!s || dd < bd) { s = o; bd = dd; D.sh.floorPad = fp; D.sh.bunkPad = npcPad(r->pad); D.sh.bunkYaw = yaw; }
        }
    if (!s || D.sh.bunkPad < 0) return;
    D.sh.g = (s16)(g - D.g); D.sh.s = (s16)(s - D.g); D.sh.room = g->homeRoom; D.sh.t = D.now; D.sh.ph = SH_WALK;
    v8StopAnim(g->c); setIdle(g->c); chrGoToPad(g->c, D.sh.floorPad, SPEED_WALK); g->state = S_SHIFT;
    printf("bunker3: guards v8: shift change: chr %d goes to wake chr %d (%s)\n", g->chrnum, s->chrnum, v8r(s)->pad);
}
static void v8Shift(void) {
    B3Gd *g, *s;
    if (D.sh.done || !shOn()) return;
    if (D.sh.ph == SH_IDLE) { if (D.now >= D.sh.next) shStart(); return; }
    g = shG(); s = shS();
    switch (D.sh.ph) {
    case SH_WALK:
        if (!alive(g->c) || g->state != S_SHIFT) { shEnd("ended: relief guard gone"); return; }
        if (shThreat(g)) { alert(g, v8r(g)); shEnd("ended: relief guard alerted on the way"); return; }
        if (!shLying(s)) { shBack(g, "ended: the sleeper is up / gone"); return; }
        if (shBodyIn(D.sh.room)) { shBack(g, "ended: a body in the room"); return; }
        if (D.now - D.sh.t > B3V8_SHIFT_WALK_SEC * B3V8_TPS) { shBack(g, "ended: did not reach the bunk"); return; }
        if (!nearPad(g->c, D.sh.floorPad, B3GD_ARRIVE_BG)) { if (chrHasStoppedOrPatroling(g->c)) chrGoToPad(g->c, D.sh.floorPad, SPEED_WALK); return; }
        {   /* on the stand pad: step onto it (77 starts there), face the sleeper, 78 + 53 in the same tick */
            PadRecord *fp = padRec(D.sh.floorPad), *bp = padRec(D.sh.bunkPad); const B3NpcType *t = b3nType(b3nLiveType(v8r(s)));
            chrlvIdleAnimationRelated(g->c, 16.0f);
            stepTo(g->c, fp->pos.x, fp->pos.z, D.sh.room);
            v8FaceTo(g->c, bp->pos.x, bp->pos.z);
            actAnim(g->c, shWaker(), 0);
            actAnim(s->c, bunkWakeAnim(), 0); s->state = S_SHIFT;
            s->c->visionrange = (f32)t->vision; s->c->hearingscale = t->hearing / 1000.0f;   /* awake */
            D.sh.ph = SH_WAKE; D.sh.t = D.now;
            printf("bunker3: guards v8: shift change: chr %d wakes chr %d\n", g->chrnum, s->chrnum);
        }
        return;
    case SH_WAKE: {
        s32 cap = (B3GD_ANIM_WAKE_SLEEPER_FRAMES * 2 > B3GD_BUNK_WAKE_SEC * B3GD_TICKS ? B3GD_ANIM_WAKE_SLEEPER_FRAMES * 2 : B3GD_BUNK_WAKE_SEC * B3GD_TICKS) + B3GD_TICKS;
        s32 ga = alive(g->c) && g->state == S_SHIFT, sa = alive(s->c) && s->state == S_SHIFT;
        if (!ga || !sa || shThreat(g) || shThreat(s)) { shAlert(g); shAlert(s); shEnd("ended: Bond / alarm / a death during the wake, both alerted"); return; }
        if (!(animDone(g->c, shWaker()) && animDone(s->c, bunkWakeAnim())) && D.now - D.sh.t <= cap) return;
        {   /* swap rows: the woken one gets the relief post, the relief guard the bunk row */
            s32 gr = g->row, sr = s->row, gi = (s32)(g - D.g), si = (s32)(s - D.g);
            const B3NpcType *t;
            g->row = (s16)sr; s->row = (s16)gr;
            if (gr < B3V8_MAXGD) D.w.rowGd[gr] = (s16)si;
            if (sr < B3V8_MAXGD) D.w.rowGd[sr] = (s16)gi;
            s->homePad = g->homePad; s->homeRoom = g->homeRoom; g->homePad = D.sh.floorPad; g->homeRoom = D.sh.room;
            t = b3nType(b3nLiveType(v8r(s)));
            s->c->visionrange = (f32)t->vision; s->baseVision = s->c->visionrange; s->c->hearingscale = t->hearing / 1000.0f;
            { s32 al = b3v8RowAlarm(s->row, D.diff); s->c->padpreset1 = al ? portBunker3AlarmPad(al - 1) : -1; }
            { s32 al = b3v8RowAlarm(g->row, D.diff); g->c->padpreset1 = al ? portBunker3AlarmPad(al - 1) : -1; }
            if (s->homePad >= 0) { PadRecord *pr = padRec(s->homePad); s->baseYaw = (pr->look.x != 0.0f || pr->look.z != 0.0f) ? atan2f(pr->look.x, pr->look.z) : 0.0f; }
            chrlvIdleAnimationRelated(s->c, 16.0f); chrlvIdleAnimationRelated(g->c, 16.0f);
            s->state = S_V8; s->v.prev = S_CALM; s->v.sub = V8_NONE; s->v.goal = G_NONE; s->v.idleOn = 0;
            s->v.next = D.now + b3v8IdleDelay(v8rand());
            v8Back(s);   /* walks to the post (K1_guard1), v8Home there */
            D.sh.ph = SH_GO; D.sh.t = D.now;
            printf("bunker3: guards v8: shift change: chr %d takes over %s, chr %d takes the bunk %s\n", s->chrnum, v8r(s)->pad, g->chrnum, v8r(g)->pad);
        }
        return; }
    case SH_GO:
        if (!alive(g->c) || g->state != S_SHIFT) { shEnd("ended: relief guard gone before lying down"); return; }
        if (shThreat(g)) { alert(g, v8r(g)); shEnd("ended: Bond / alarm before lying down, alerted"); return; }
        if (s && alive(s->c) && s->c->prop && dxz(&s->c->prop->pos, &padRec(D.sh.bunkPad)->pos) < B3V8_SHIFT_FREE_BG * D.s && D.now - D.sh.t < 10 * B3V8_TPS) return;
        if (!shPlace(g->c, D.sh.bunkPad, D.sh.room)) { alert(g, v8r(g)); g->state = S_ALERT; shEnd("ended: bunk pad has no floor tile, he stays up"); return; }
        face(g->c, D.sh.bunkYaw); actAnim(g->c, shLieDown(), 0);
        D.sh.ph = SH_DOWN; D.sh.t = D.now;
        return;
    case SH_DOWN:
        if (!alive(g->c) || g->state != S_SHIFT) { shEnd("ended: relief guard gone while lying down"); return; }
        if (shThreat(g)) { alert(g, v8r(g)); shEnd("ended: Bond / alarm while lying down, alerted"); return; }
        if (!animDone(g->c, shLieDown()) && D.now - D.sh.t <= B3GD_ANIM_LIE_DOWN_FRAMES * 2 + B3GD_TICKS) return;
        shLie(g);
        shEnd("done: relief guard asleep in the bunk");
        printf("bunker3: guards v8: shift change: chr %d sleeps in %s\n", g->chrnum, v8r(g)->pad);
        return;
    }
}
