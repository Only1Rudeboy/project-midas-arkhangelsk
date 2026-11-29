/* GM-26: the bottling-room squad (see port_ark_fin_squad.h). Runtime only; the ROM and the stock setup are untouched.
 * Coordinates are auth units (the Facility placement of port_ark_setup.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern float sqrtf(float);
extern float fabsf(float);
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "game/chr.h"
#include "game/chraction.h"
#include "game/player.h"
#include "game/stan.h"
#include "port_ark_geo.h"
#include "port_ark_facend.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_p3.h"
#include "port_ark_fin_p4.h"
#include "port_ark_fin_esc.h"
#include "port_ark_ai.h"
#include "port_ark_fin_squad.h"

extern f32 get_room_data_float2(void);
extern s32 g_GlobalTimer;
extern s32 portArkLive(void);
extern s32 portArkFull(void);
extern s32 getPlayerCount(void);
extern s32 chrGetNumFree(void);
extern void chrStopFiring(ChrRecord *self);
extern ChrRecord *portArkFacendSpawnSoldier(s32 body, s32 chrnum);
extern s32 portArkFacendGlassBroken(void);

#define SQL "ark: facend: squad"
#define TPS 60
#define SQ_UPPER_FLOOR ((f32)ARK_FY)
#define SQ_HALL_FLOOR  ((f32)ARK_DY)
#define SQ_NPOST   12
#define SQ_MAXM    40
#define SQ_CHR0    0x180       /* replacement chrnums 0x180 .. 0x1bf (storm 0xd0.., pursuers 0x140..) */
#define SQ_ALEC    0x83

#define FE_T(x) ((u16)((((u16)(x) & 0xffu) << 8) | (((u16)(x) >> 8) & 0xffu)))
static const u8 kSqFight[] = {
    label(0x00)
    guard_try_fire_or_aim_at_target(FE_T(TARGET_BOND), 0, 0x02)
    label(0x01)
    ai_sleep
    goto_first(0x00)
    label(0x02)
    ai_sleep
    if_guard_is_firing(0x12)
    goto_first(0x01)
    label(0x12)
    goto_first(0x02)
    ai_list_end
};

enum { MS_NONE, MS_ROUTE, MS_POST, MS_DEAD };
typedef struct {
    ChrRecord *c; s16 num; s32 st, tier, post, byScene, repl, leg, nLeg, t, applied, src, splitAlec, drifts;
    f32 lx[ARK_AI_MAX_LEGS + 4], lz[ARK_AI_MAX_LEGS + 4];
} SqMember;
typedef struct { f32 x, z; s32 ok, member; } SqPost;

static struct {
    s32 absT, built, srcDone, replaceOn, behave, lastBehave, nextNum;
    f32 lineZ; s32 lineSpawned, lineT, lineFails, slides;   /* GM-28 #6 */
    SqPost post[SQT_N][SQ_NPOST]; s32 nPost[SQT_N];
    SqMember m[SQ_MAXM]; s32 nM;
    s32 pending[SQ_MAXM]; s32 pendTier[SQ_MAXM], pendPost[SQ_MAXM], nPend;   /* replacements waiting (tick due, tier, post) */
    s32 deaths, replSpawned, replArrived, replUpper, replLower, replSeenSkips, replFails, replWaitLog;
    f32 minSpawnDist; s32 stuckHolds;
} S;

static const char *tierName(s32 t) { return t == SQT_UPPER ? "catwalk" : t == SQT_LOWER ? "floor" : "room-62"; }
static f32 sc(void) { f32 s = get_room_data_float2(); return s > 0.0001f ? s : 1.0f; }
static s32 live(void) { return portArkLive() && portArkFull() && getPlayerCount() == 1; }
static s32 dying(ChrRecord *c) { return !c || chrIsDead(c) || c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD || c->actiontype == ACT_PREARGH || (c->hidden & CHRHIDDEN_REMOVE); }
static s32 liveChr(ChrRecord *c) { return facend_chr_live(c) && !dying(c); }
static void authOf(ChrRecord *c, f32 *x, f32 *y, f32 *z) { f32 s = sc(); *x = c->prop->pos.x / s; *y = c->prop->pos.y / s; *z = c->prop->pos.z / s; }
static f32 distTo(ChrRecord *c, f32 x, f32 z) { f32 ax, ay, az; authOf(c, &ax, &ay, &az); return sqrtf((ax - x) * (ax - x) + (az - z) * (az - z)); }
static s32 bondAuth(f32 *x, f32 *y, f32 *z)
{
    f32 s = sc();
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop) return 0;
    *x = g_CurrentPlayer->prop->pos.x / s; *y = g_CurrentPlayer->prop->pos.y / s; *z = g_CurrentPlayer->prop->pos.z / s;
    return 1;
}

void facend_squad_reset(void)
{
    memset(&S, 0, sizeof S);
    S.replaceOn = 0; S.minSpawnDist = 1e9f; S.lastBehave = -1;
}

/* ------------------------------------------------------------------ spawn sources (the lab rooms behind) */
static void sources(void)
{
    /* zone 0: the upper lab rooms behind the decoder door; each route ends in room 61 (the squad adds the rest) */
    static const ArkAiSource kSrc[] = {
        { "lab room 59 (east, deep)", 2150.0f, 0, -447.0f, 4, { { 2012.0f, -447.0f }, { 1985.0f, -447.0f }, { 1950.0f, -520.0f }, { 1905.0f, -547.0f } }, 0 },
        { "lab room 59 (east)",       2110.0f, 0, -447.0f, 4, { { 2012.0f, -447.0f }, { 1985.0f, -447.0f }, { 1950.0f, -520.0f }, { 1905.0f, -547.0f } }, 0 },
        { "lab room 60 (east)",       2012.0f, 0, -447.0f, 3, { { 1985.0f, -447.0f }, { 1950.0f, -520.0f }, { 1905.0f, -547.0f } }, 0 },
        { "lab room 62 (west, back)", 1600.0f, 0, -470.0f, 1, { { 1848.0f, -547.0f } }, 0 },
    };
    s32 i;
    if (S.srcDone) return;
    S.srcDone = 1;
    arkAiSourcesClear();
    for (i = 0; i < (s32)(sizeof kSrc / sizeof kSrc[0]); i++) { ArkAiSource q = kSrc[i]; q.y = SQ_UPPER_FLOOR; arkAiSourceAdd(&q); }
    printf(SQL ": %d spawn sources in the lab rooms behind (never one Bond can see)\n", (s32)(sizeof kSrc / sizeof kSrc[0]));
}
/* ------------------------------------------------------------------ posts */
static StandTile *tileAt(f32 x, f32 yAuth, f32 z, f32 *fyWorld)
{
    coord3d q; f32 s = sc(), y = 0; StandTile *t;
    q.x = x * s; q.y = (yAuth + 15.0f) * s; q.z = z * s;
    t = stanFindTileBelowPos(&q, NULL, &y);
    if (fyWorld) *fyWorld = y;
    return t;
}
static void addPost(s32 t, f32 x, f32 z)
{
    if (S.nPost[t] >= SQ_NPOST) return;
    S.post[t][S.nPost[t]].x = x; S.post[t][S.nPost[t]].z = z; S.post[t][S.nPost[t]].ok = 1; S.post[t][S.nPost[t]].member = -1;
    S.nPost[t]++;
}
/* the upper line: the catwalk of the bottling hall (room 68, the decoder door's hall side - "der obere Gang"), found on
 * the runtime floor: upper-floor tiles of room 68 away from the door frame and the stair head, spread out (farthest
 * point first). Fallback: room 62's window spots behind the glass. */
static s32 catwalkPosts(void)
{
    static f32 cx[900], cz[900];
    s32 n = 0, i, k, room = FACEND_ROOM(68);
    f32 x, z, fy, s = sc(), fx = 1910.2f, fz = -569.6f;
    /* the walkway: room 68's catwalk along the glass wall (x 1520..2140, z -720..-580) and the west gallery (rooms 199 /
     * 200 of the ark = Facility 63 / 64, x 1450..1510, z -1210..-450), flat tiles at the upper floor (+-30: the
     * gallery sits a little off ARK_FY) */
    for (x = 1450.0f; x <= 2250.0f && n < 900; x += 10.0f)
        for (z = -1350.0f; z <= -450.0f && n < 900; z += 10.0f) {
            StandTile *t = tileAt(x, SQ_UPPER_FLOOR, z, &fy), *t2;
            f32 fy2 = 0, a = fy / s;
            s32 r, flat = 1, q;
            if (!t || fabsf(a - SQ_UPPER_FLOOR) > 30.0f) continue;
            r = (s32)t->room;
            if (r != room && r != FACEND_ROOM(63) && r != FACEND_ROOM(64)) continue;
            for (q = 0; q < 4 && flat; q++) {   /* no stair / ramp tiles: the floor 8 auth round is level */
                f32 ox = q == 0 ? 8.0f : q == 1 ? -8.0f : 0.0f, oz = q == 2 ? 8.0f : q == 3 ? -8.0f : 0.0f;
                t2 = tileAt(x + ox, SQ_UPPER_FLOOR, z + oz, &fy2);
                if (!t2 || fabsf(fy2 / s - a) > 2.0f) flat = 0;
            }
            if (!flat) continue;
            if ((x - fx) * (x - fx) + (z - fz) * (z - fz) < 30.0f * 30.0f) continue;          /* the way in through the door */
            if ((x - 1910.0f) * (x - 1910.0f) + (z + 604.0f) * (z + 604.0f) < 26.0f * 26.0f) continue;   /* the door slab after the blast */
            if ((x - 1904.0f) * (x - 1904.0f) + (z + 652.0f) * (z + 652.0f) < 22.0f * 22.0f) continue;   /* the stair head */
            cx[n] = x; cz[n] = z; n++;
        }
    if (getenv("GE_ARK_SQDUMP")) {   /* dev: which rooms carry upper-floor tiles over the hall */
        s32 cnt[300]; f32 mnx[300], mxx[300], mnz[300], mxz[300]; f32 xx, zz, yy;
        memset(cnt, 0, sizeof cnt);
        for (xx = 1450.0f; xx <= 2350.0f; xx += 10.0f) for (zz = -1400.0f; zz <= -380.0f; zz += 10.0f) {
            StandTile *t = tileAt(xx, SQ_UPPER_FLOOR, zz, &yy); s32 r;
            if (!t || fabsf(yy / s - SQ_UPPER_FLOOR) > 30.0f) continue;
            r = (s32)t->room; if (r < 0 || r >= 300) continue;
            if (!cnt[r]) { mnx[r] = mxx[r] = xx; mnz[r] = mxz[r] = zz; }
            cnt[r]++; if (xx < mnx[r]) mnx[r] = xx; if (xx > mxx[r]) mxx[r] = xx; if (zz < mnz[r]) mnz[r] = zz; if (zz > mxz[r]) mxz[r] = zz;
        }
        for (i = 0; i < 300; i++) if (cnt[i]) printf(SQL ": DUMP upper tiles room %d: %d points x %.0f..%.0f z %.0f..%.0f\n", i, cnt[i], mnx[i], mxx[i], mnz[i], mxz[i]);
    }
    if (n < 2) { printf(SQL ": WARNING: no catwalk floor found (room %d, %d tiles) - no upper line, the squad uses the floor / room 62\n", room, n); return 0; }
    {   /* GM-28 #6 (Rudi t982u): ONE clean line along the room-68 catwalk over the glass wall - the row (constant z) in the
         * middle of the walkway, the men evenly spaced along it (FACEND_SQUAD_LINE_GAP), all of them on it */
        static s32 rowN[200]; f32 zlo = 1e30f, zhi = -1e30f, zl; s32 rmax = 0, r, nl = 0;
        memset(rowN, 0, sizeof rowN);
        for (i = 0; i < n; i++) { StandTile *t = tileAt(cx[i], SQ_UPPER_FLOOR, cz[i], &fy); r = (s32)((cz[i] + 1350.0f) / 10.0f + 0.5f);
            if (t && (s32)t->room == room && r >= 0 && r < 200) rowN[r]++; }
        for (r = 0; r < 200; r++) if (rowN[r] > rmax) rmax = rowN[r];
        for (r = 0; r < 200; r++) if (rmax > 0 && rowN[r] * 10 >= rmax * 8) { f32 zz = -1350.0f + r * 10.0f; if (zz < zlo) zlo = zz; if (zz > zhi) zhi = zz; }
        if (rmax >= 6) {
            f32 runA = 0, prevX = -1e30f, xs[100]; s32 nx = 0, j;
            r = (s32)(((zlo + zhi) * 0.5f + 1350.0f) / 10.0f + 0.5f); zl = -1350.0f + r * 10.0f;
            for (i = 0; i < n; i++) if (fabsf(cz[i] - zl) < 1.0f && nx < 100) { StandTile *t = tileAt(cx[i], SQ_UPPER_FLOOR, cz[i], &fy); if (t && (s32)t->room == room) xs[nx++] = cx[i]; }
            for (i = 1; i < nx; i++) for (j = i; j > 0 && xs[j - 1] > xs[j]; j--) { f32 t0 = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t0; }
            /* contiguous runs (gap <= 10): posts every FACEND_SQUAD_LINE_GAP, 12 auth in from each end */
            for (i = 0; i <= nx && S.nPost[SQT_UPPER] < SQ_NPOST; i++) {
                if (i < nx && (i == 0 || xs[i] - prevX <= 10.5f)) { if (i == 0 || xs[i] - prevX > 10.5f) runA = xs[i]; prevX = xs[i]; continue; }
                if (i > 0) {
                    f32 a0 = runA + 12.0f, a1 = prevX - 12.0f, xp;
                    for (xp = a0; xp <= a1 + 0.1f && S.nPost[SQT_UPPER] < SQ_NPOST; xp += FACEND_SQUAD_LINE_GAP) { addPost(SQT_UPPER, xp, zl); nl++; }
                }
                if (i < nx) { runA = xs[i]; prevX = xs[i]; }
            }
            if (nl >= 3) {
                S.lineZ = zl;
                printf(SQL ": catwalk: %d floor points; the line at z %.1f (walkway z %.0f..%.0f): %d posts, %.0f apart, x %.1f .. %.1f\n", n, zl, zlo, zhi, nl,
                       FACEND_SQUAD_LINE_GAP, S.post[SQT_UPPER][0].x, S.post[SQT_UPPER][S.nPost[SQT_UPPER] - 1].x);
                return S.nPost[SQT_UPPER];
            }
            S.nPost[SQT_UPPER] = 0;
            printf(SQL ": catwalk: the line row z %.1f has only %d post(s) - the old spread\n", zl, nl);
        }
    }
    {   /* farthest-point spread, starting next to the door (the first men stop close to where they came in) */
        s32 used[900]; f32 bd = 1e30f; s32 b = 0;
        memset(used, 0, sizeof used);
        for (i = 0; i < n; i++) { f32 d = (cx[i] - fx) * (cx[i] - fx) + (cz[i] - fz) * (cz[i] - fz); if (d < bd) { bd = d; b = i; } }
        used[b] = 1; addPost(SQT_UPPER, cx[b], cz[b]);
        for (k = 1; k < 8; k++) {
            f32 far = -1.0f; b = -1;
            for (i = 0; i < n; i++) {
                s32 j; f32 m = 1e30f;
                if (used[i]) continue;
                for (j = 0; j < S.nPost[SQT_UPPER]; j++) { f32 d = (cx[i] - S.post[SQT_UPPER][j].x) * (cx[i] - S.post[SQT_UPPER][j].x) + (cz[i] - S.post[SQT_UPPER][j].z) * (cz[i] - S.post[SQT_UPPER][j].z); if (d < m) m = d; }
                if (m > far) { far = m; b = i; }
            }
            if (b < 0 || far < 20.0f * 20.0f) break;
            used[b] = 1; addPost(SQT_UPPER, cx[b], cz[b]);
        }
    }
    printf(SQL ": catwalk: %d floor points in room %d -> %d upper posts\n", n, room, S.nPost[SQT_UPPER]);
    return S.nPost[SQT_UPPER];
}
static void build(void)
{
    s32 k;
    f32 x, z, x2, z2;
    if (S.built) return;
    if (!facend_p3_lanes() && facend_phase() < FACEND_PHASE_DOOR_BLAST_STORM) return;   /* the lanes come with the jump */
    S.nPost[0] = S.nPost[1] = S.nPost[2] = 0;
    catwalkPosts();
    for (k = 0; k < FACEND_P3_JUMPERS; k++) if (facend_p3_post(k, 1, &x, &z)) addPost(SQT_GLASS, x, z);
    for (k = 0; k < FACEND_P3_JUMPERS; k++) if (facend_p3_post(k, 0, &x, &z)) addPost(SQT_LOWER, x, z);
    for (k = 0; k + 1 < FACEND_P3_JUMPERS && S.nPost[SQT_LOWER] < SQ_NPOST; k += 2) {   /* a second row, a step further out */
        f32 ux, uz, dx, dz, l;
        if (!facend_p3_post(k, 0, &x, &z) || !facend_p3_post(k, 1, &ux, &uz) || !facend_p3_post(k + 1, 0, &x2, &z2)) continue;
        dx = x - ux; dz = z - uz; l = sqrtf(dx * dx + dz * dz); if (l < 1.0f) continue;
        addPost(SQT_LOWER, (x + x2) * 0.5f + dx / l * 22.0f, (z + z2) * 0.5f + dz / l * 22.0f);
    }
    S.built = S.nPost[0] > 0 || S.nPost[1] > 0 || S.nPost[2] > 0;
    if (S.built) printf(SQL ": posts: %d upper (the catwalk), %d lower (the line below the glass + a second row), %d in room 62 behind the glass%s\n", S.nPost[0], S.nPost[1], S.nPost[2], facend_p3_lanes() ? "" : " - from the panes");
}
static s32 postFree(s32 t, s32 k) { return k >= 0 && k < S.nPost[t] && S.post[t][k].ok && S.post[t][k].member < 0; }
static s32 nearestPost(s32 t, f32 x, f32 z)
{
    s32 k, best = -1; f32 bd = 1e30f;
    for (k = 0; k < S.nPost[t]; k++) {
        f32 d = (S.post[t][k].x - x) * (S.post[t][k].x - x) + (S.post[t][k].z - z) * (S.post[t][k].z - z);
        if (postFree(t, k) && d < bd) { bd = d; best = k; }
    }
    return best;
}
s32 facend_squad_post_xz(s32 tier, s32 k, f32 *x, f32 *z, s32 *taken)
{
    if (tier < 0 || tier >= SQT_N || k < 0 || k >= S.nPost[tier]) return 0;
    if (x) *x = S.post[tier][k].x;
    if (z) *z = S.post[tier][k].z;
    if (taken) *taken = S.post[tier][k].member >= 0;
    return 1;
}
static s32 findMember(const ChrRecord *c)
{
    s32 i;
    for (i = 0; i < S.nM; i++) if (S.m[i].st != MS_DEAD && S.m[i].st != MS_NONE && S.m[i].c == c && S.m[i].num == c->chrnum) return i;
    return -1;
}
static s32 newMember(void)
{
    s32 i;
    for (i = 0; i < S.nM; i++) if (S.m[i].st == MS_DEAD || S.m[i].st == MS_NONE) { if (!S.m[i].repl || S.m[i].st == MS_NONE || 1) return i; }
    return S.nM < SQ_MAXM ? S.nM++ : -1;
}
s32 facend_squad_member(const ChrRecord *c) { return c && findMember(c) >= 0; }
/* GM-28: the p4 scene takes one member over (a stand-in for the storm): 1 = taken; onPostOnly - only a man on his post */
s32 facend_squad_scene_take(ChrRecord *c, s32 onPostOnly)
{
    s32 i = c ? findMember(c) : -1;
    if (i < 0 || S.m[i].st == MS_DEAD || S.m[i].st == MS_NONE) return 0;
    if (onPostOnly && S.m[i].st != MS_POST) return 0;
    S.m[i].byScene = 1;
    return 1;
}
s32 facend_squad_tier(const ChrRecord *c) { s32 i = c ? findMember(c) : -1; return i >= 0 ? S.m[i].tier : -1; }
s32 facend_squad_join(ChrRecord *c, s32 tier, f32 x, f32 z, f32 *px, f32 *pz, s32 byScene, const char *why)
{
    s32 i, k;
    SqMember *m;
    if (!live() || !liveChr(c) || tier < 0 || tier >= SQT_N) return 0;
    build(); sources();
    if ((i = findMember(c)) >= 0) { m = &S.m[i]; if (px) *px = S.post[m->tier][m->post].x; if (pz) *pz = S.post[m->tier][m->post].z; return 1; }
    k = nearestPost(tier, x, z);
    if (k < 0 && tier != SQT_GLASS) { tier = 1 - tier; k = nearestPost(tier, x, z); }
    if (k < 0 || (i = newMember()) < 0) { printf(SQL ": chr 0x%x (%s): no free post - not in the squad\n", (u32)(u16)c->chrnum, why ? why : ""); return 0; }
    m = &S.m[i];
    memset(m, 0, sizeof *m);
    m->c = c; m->num = c->chrnum; m->tier = tier; m->post = k; m->byScene = byScene; m->st = byScene ? MS_POST : MS_ROUTE;
    S.post[tier][k].member = i;
    if (px) *px = S.post[tier][k].x;
    if (pz) *pz = S.post[tier][k].z;
    printf(SQL ": chr 0x%x joins (%s): %s post %d at %.1f %.1f\n", (u32)(u16)c->chrnum, why ? why : "", tierName(tier), k, S.post[tier][k].x, S.post[tier][k].z);
    return 1;
}
void facend_squad_leave(ChrRecord *c)
{
    s32 i = c ? findMember(c) : -1;
    if (i < 0) return;
    if (S.post[S.m[i].tier][S.m[i].post].member == i) S.post[S.m[i].tier][S.m[i].post].member = -1;
    S.m[i].st = MS_NONE;
}
void facend_squad_replace(s32 on, const char *why)
{
    if (S.replaceOn == on) return;
    S.replaceOn = on;
    printf(SQL ": replacements %s (%s)\n", on ? "ON - every fallen soldier is replaced from the lab rooms behind" : "off", why ? why : "");
}

/* ------------------------------------------------------------------ replacements */
static s32 claimNum(void)
{
    s32 n;
    for (n = 0; n < 64; n++) {
        s32 num = SQ_CHR0 + (S.nextNum++ & 0x3f), i, used = 0;
        for (i = 0; i < g_NumChrSlots; i++) if (g_ChrSlots[i].model && g_ChrSlots[i].chrnum == num) { used = 1; break; }
        if (!used) return num;
    }
    return SQ_CHR0 + 0x3f;
}
static void spawnRepl(s32 tier, s32 post)
{
    s32 si, seen = 0, i, k, n, blasted = facend_p4_blasted();
    const ArkAiSource *q;
    ChrRecord *c;
    SqMember *m;
    f32 bx = 0, by = 0, bz = 0, d, down[12][2];
    if (!blasted) { if (tier != SQT_GLASS) post = -1; tier = SQT_GLASS; }   /* no way out of the lab rooms but room 62 before the door is blown */
    else if (tier == SQT_GLASS) { tier = S.nPost[SQT_UPPER] ? SQT_UPPER : SQT_LOWER; post = -1; }   /* the glass room's dead: the catwalk now */
    if (post < 0 || !postFree(tier, post)) {
        s32 t2, tries[3];
        tries[0] = tier; tries[1] = blasted ? (tier == SQT_UPPER ? SQT_LOWER : SQT_UPPER) : SQT_GLASS; tries[2] = blasted ? SQT_GLASS : SQT_GLASS;
        post = -1;
        for (t2 = 0; t2 < 3 && post < 0; t2++) for (k = 0; k < S.nPost[tries[t2]]; k++) if (postFree(tries[t2], k)) { tier = tries[t2]; post = k; break; }
        if (post < 0) return;
    }
    si = arkAiSourcePick(1u << 0, 110.0f, &seen);
    S.replSeenSkips += seen;
    if (si < 0 || !(q = arkAiSource(si))) { if (S.replWaitLog++ < 4) printf(SQL ": replacement waits - every spawn source is in Bond's view (%d)\n", seen); S.replFails++; return; }
    if (chrGetNumFree() < FACEND_SQUAD_FREESLOTS || facend_slot_claimable() < 0) { S.replFails++; return; }
    if (!(c = portArkFacendSpawnSoldier(BODY_Russian_Soldier, claimNum()))) { S.replFails++; return; }
    if (!arkAiPlace(c, q->x, q->y, q->z)) { c->hidden |= CHRHIDDEN_REMOVE; S.replFails++; printf(SQL ": WARNING: no floor at spawn source %s\n", q->name); return; }
    if ((i = newMember()) < 0) { c->hidden |= CHRHIDDEN_REMOVE; return; }
    m = &S.m[i];
    memset(m, 0, sizeof *m);
    m->c = c; m->num = c->chrnum; m->tier = tier; m->post = post; m->repl = 1; m->st = MS_ROUTE; m->src = si;
    S.post[tier][post].member = i;
    if (!(tier == SQT_GLASS && q->x < 1700.0f))   /* (from the back of room 62 into room 62: straight to the post) */
        for (k = 0; k < q->nLeg; k++) { m->lx[m->nLeg] = q->leg[k][0]; m->lz[m->nLeg] = q->leg[k][1]; m->nLeg++; }
    if (tier == SQT_GLASS) { if (q->x >= 1700.0f) { m->lx[m->nLeg] = 1848.0f; m->lz[m->nLeg] = -547.0f; m->nLeg++; } }   /* room 61 -> room 62 (portal 79) */
    else { n = facend_p4_route_down(down, 12, tier == SQT_LOWER); for (k = 0; k < n && m->nLeg < ARK_AI_MAX_LEGS + 2; k++) { m->lx[m->nLeg] = down[k][0]; m->lz[m->nLeg] = down[k][1]; m->nLeg++; } }
    m->lx[m->nLeg] = S.post[tier][post].x; m->lz[m->nLeg] = S.post[tier][post].z; m->nLeg++;
    c->alertness = 255;
    c->chrflags &= ~CHRFLAG_CAN_SHOOT_CHRS;
    chrStopFiring(c);
    arkAiDirGoto(c, m->lx[0], m->lz[0], SPEED_SPRINT, 8.0f);
    S.replSpawned++;
    if (tier == SQT_UPPER) S.replUpper++; else S.replLower++;
    if (bondAuth(&bx, &by, &bz)) { d = sqrtf((q->x - bx) * (q->x - bx) + (q->z - bz) * (q->z - bz)); if (d < S.minSpawnDist) S.minSpawnDist = d; } else d = -1.0f;
    printf(SQL ": REPLACEMENT %d: chr 0x%x starts in %s (%.0f from Bond, out of his view) -> %s post %d (%.1f %.1f), %d legs\n",
           S.replSpawned, (u32)(u16)c->chrnum, q->name, d, tierName(tier), post, S.post[tier][post].x, S.post[tier][post].z, m->nLeg);
}
static s32 onRail(SqMember *m);
/* GM-28 (t997u Q2): the men on the railing, by post along the line, alternate Bond / Alec - the split stays half / half
 * however many stand there; the rest (floor, room 62, on the way) by post parity */
static void splitAssign(void)
{
    s32 i, p, k = 0;
    for (i = 0; i < S.nM; i++) if (S.m[i].st != MS_DEAD && S.m[i].st != MS_NONE && !onRail(&S.m[i])) S.m[i].splitAlec = S.m[i].post & 1;
    for (p = 0; p < SQ_NPOST; p++)
        for (i = 0; i < S.nM; i++) {
            SqMember *m = &S.m[i];
            s32 want;
            if (m->post != p || !onRail(m)) continue;
            want = k++ & 1;
            if (want != m->splitAlec) { m->splitAlec = want; if (S.behave == SQB_SPLIT && !m->byScene && m->st == MS_POST) m->applied = -1; }
        }
}
static void applyBehave(SqMember *m)
{
    ChrRecord *c = m->c;
    switch (S.behave) {
    case SQB_FIGHT:
        if (arkAiMode(c) != ARK_AI_COMBAT) {
            chrStopFiring(c);
            c->ailist = (AIRecord *)kSqFight; c->aioffset = 0; c->sleep = 0; c->chrflags |= CHRFLAG_00040000;
            c->seen_bond_time = g_GlobalTimer;
            arkAiSetMode(c, ARK_AI_COMBAT, "squad: fight");
        }
        break;
    case SQB_AIM_ALEC: {
        ChrRecord *a = facend_role_chr(FACEND_ROLE_ALEC);
        if (a) arkAiDirAim(c, TARGET_CHR, a->chrnum, 0); else arkAiDirAim(c, TARGET_BOND, 0, 0);
        break; }
    case SQB_SPLIT: {   /* GM-28 (t997u Q2): half the guns on Alec, half on Bond - by post, so the line alternates */
        ChrRecord *a = facend_role_chr(FACEND_ROLE_ALEC);
        if (a && liveChr(a) && m->splitAlec) arkAiDirAim(c, TARGET_CHR, a->chrnum, 0); else arkAiDirAim(c, TARGET_BOND, 0, 0);
        break; }
    case SQB_LOOK: {
        f32 x = 0, y = 0, z = 0; facend_p4_mouth_centre(&x, &y, &z);
        arkAiDirHold(c); arkAiDirFace(c, x, z);
        break; }
    default:
        arkAiDirAim(c, TARGET_BOND, 0, 0);
        break;
    }
    m->applied = S.behave;
}
static void tickMember(SqMember *m, s32 i, s32 dt)
{
    ChrRecord *c = m->c;
    if (m->st == MS_DEAD || m->st == MS_NONE) return;
    if (!c || c->chrnum != m->num || !liveChr(c)) {
        if (S.post[m->tier][m->post].member == i) S.post[m->tier][m->post].member = -1;
        m->st = MS_DEAD; S.deaths++;
        printf(SQL ": %s chr 0x%x down (%s post %d)%s\n", m->repl ? "replacement" : "squad soldier", (u32)(u16)m->num, tierName(m->tier), m->post,
               S.replaceOn ? " - a replacement comes from the lab rooms behind" : "");
        if (facend_p3_respawn_on() && facend_p3_num_jumper(m->num)) { printf(SQL ": chr 0x%x was a jumper - the glass room replaces him (package 3)\n", (u32)(u16)m->num); return; }   /* GM-28 t1016u */
        if (S.replaceOn && S.nPend < SQ_MAXM && S.replSpawned + S.nPend < FACEND_SQUAD_MAXREPL) { S.pending[S.nPend] = S.absT + FACEND_SQUAD_RESPAWN; S.pendTier[S.nPend] = m->tier; S.pendPost[S.nPend] = m->post; S.nPend++; }
        return;
    }
    m->t += dt;
    if (m->byScene) return;   /* the scene commands him */
    if (m->st == MS_ROUTE) {
        s32 last = m->leg >= m->nLeg - 1;
        s32 ds = arkAiDirState(c);
        f32 r = last ? 4.0f : 9.0f;
        if (distTo(c, m->lx[m->leg], m->lz[m->leg]) <= r || (ds == ARK_DIR_ARRIVED && !last)) {
            if (last) {
                m->st = MS_POST; m->applied = -1;
                if (m->repl) S.replArrived++;
                printf(SQL ": chr 0x%x on his %s post %d after %d ticks\n", (u32)(u16)c->chrnum, tierName(m->tier), m->post, m->t);
                arkAiDirHold(c);
                applyBehave(m);
                return;
            }
            m->leg++;
            arkAiDirGoto(c, m->lx[m->leg], m->lz[m->leg], SPEED_SPRINT, m->leg >= m->nLeg - 1 ? 4.0f : 8.0f);
            return;
        }
        if (ds == ARK_DIR_BLOCKED) {   /* the stuck guard gave up on this leg: set him on its point (open floor on the route) */
            S.stuckHolds++;
            f32 ax, ay, az; authOf(c, &ax, &ay, &az);
            if (arkAiPlace(c, m->lx[m->leg], ay - 22.0f, m->lz[m->leg]) || arkAiPlace(c, m->lx[m->leg], m->tier == SQT_LOWER ? SQ_HALL_FLOOR : SQ_UPPER_FLOOR, m->lz[m->leg]))
                printf(SQL ": chr 0x%x blocked on leg %d - set on the leg point\n", (u32)(u16)c->chrnum, m->leg);
            if (m->leg < m->nLeg - 1) { m->leg++; arkAiDirGoto(c, m->lx[m->leg], m->lz[m->leg], SPEED_SPRINT, 8.0f); }
            else { m->st = MS_POST; m->applied = -1; applyBehave(m); }
            return;
        }
        if (arkAiDirState(c) != ARK_DIR_MOVING) arkAiDirGoto(c, m->lx[m->leg], m->lz[m->leg], SPEED_SPRINT, last ? 4.0f : 8.0f);
        return;
    }
    if (m->tier == SQT_UPPER) {   /* GM-28 #6: the catwalk men keep their place in the line (no shove, back onto the post) */
        f32 pd = distTo(c, S.post[SQT_UPPER][m->post].x, S.post[SQT_UPPER][m->post].z);
        arkAiAnchor(c, 1);
        if (pd > 2.5f && pd <= 16.0f) {   /* a small creep (the aim anim / a shove): slid back, his aim goes on (a walk back broke the line for seconds) */
            f32 ax, ay, az, st = 0.5f * (f32)dt;
            authOf(c, &ax, &ay, &az);
            if (st > pd - 1.0f) st = pd - 1.0f;
            arkAiPlace(c, ax + (S.post[SQT_UPPER][m->post].x - ax) / pd * st, ay - 22.0f, az + (S.post[SQT_UPPER][m->post].z - az) / pd * st);
            S.slides++;
        } else if (pd > 16.0f) {
            if (m->drifts++ < 3) printf(SQL ": chr 0x%x %.1f off his catwalk post %d - walks back onto it\n", (u32)(u16)c->chrnum, pd, m->post);
            m->st = MS_ROUTE; m->leg = m->nLeg - 1;
            arkAiDirGoto(c, m->lx[m->leg], m->lz[m->leg], SPEED_WALK, 4.0f);
            return;
        }
    }
    if (S.behave == SQB_SPLIT && m->applied == S.behave && c->actiontype != ACT_ATTACK && (m->t % 30) < dt) {   /* GM-28 Q2: the aim did not take - again */
        if (arkAiDirState(c) == ARK_DIR_MOVING) arkAiDirHold(c);
        m->applied = -1;
    }
    if (m->applied != S.behave) applyBehave(m);
}
static s32 upperLive(void)
{
    s32 i, n = 0;
    for (i = 0; i < S.nM; i++) { SqMember *m = &S.m[i]; if (m->st != MS_DEAD && m->st != MS_NONE && m->tier == SQT_UPPER && liveChr(m->c) && m->c->chrnum == m->num) n++; }
    return n;
}
void facend_squad_tick(s32 dt)
{
    s32 i, k;
    if (!live() || dt <= 0) return;
    S.absT += dt;
    if (facend_phase() >= FACEND_PHASE_GLASS_VOLLEY) { build(); sources(); }
    {   /* replacements: from the broken glass on, while Bond is in the bottling hall (not on the belt's far end / the runway) */
        f32 bx = 0, by = 0, bz = 0;
        s32 inHall = bondAuth(&bx, &by, &bz) && bx > 1480.0f && bx < 2300.0f && bz > -1330.0f && bz < -380.0f;
        s32 want = portArkFacendGlassBroken() && inHall && facend_phase() != FACEND_PHASE_IDLE && !facend_esc_riding();
        if (want != S.replaceOn) facend_squad_replace(want, want ? "the glass is down, Bond in the bottling hall" : "Bond left the bottling hall");
    }
    {   /* GM-28 #6: after the blast the catwalk line fills up - one man per free post, out of Bond's view (spawnRepl) */
        FacendPhase ph = facend_phase();
        if (S.built && S.lineZ != 0.0f && facend_p4_blasted() && (ph == FACEND_PHASE_DOOR_BLAST_STORM || ph == FACEND_PHASE_HOSTAGE_FACILITY_X)
            && upperLive() < FACEND_SQUAD_LINE && S.lineSpawned < FACEND_SQUAD_LINE_MAX && S.absT - S.lineT >= 30) {   /* GM-28 #6: kept full (the fallen too) */
            s32 k2, fr = -1;
            S.lineT = S.absT;
            for (k2 = 0; k2 < S.nPost[SQT_UPPER]; k2++) if (postFree(SQT_UPPER, k2)) { fr = k2; break; }
            if (fr >= 0) {
                s32 before = S.replSpawned;
                spawnRepl(SQT_UPPER, fr);
                if (S.replSpawned > before) { S.lineSpawned++; printf(SQL ": GM-28 catwalk line: man %d to post %d\n", S.lineSpawned, fr); }
                else S.lineFails++;
            }
        }
    }
    S.behave = facend_p4_squad_behave();
    if (S.behave != S.lastBehave) { printf(SQL ": behaviour -> %s\n", S.behave == SQB_FIGHT ? "fight Bond" : S.behave == SQB_AIM_ALEC ? "guns on Alec (aim only)" : S.behave == SQB_LOOK ? "look at the conveyor" : S.behave == SQB_SPLIT ? "half the guns on Alec, half on Bond (aim only)" : "guns on Bond (aim only)"); S.lastBehave = S.behave; }
    splitAssign();
    for (i = 0; i < S.nM; i++) tickMember(&S.m[i], i, dt);
    for (k = 0; k < S.nPend; ) {
        if (!S.replaceOn) { S.nPend = 0; break; }
        if (S.absT < S.pending[k]) { k++; continue; }
        spawnRepl(S.pendTier[k], S.pendPost[k]);
        S.pending[k] = S.pending[S.nPend - 1]; S.pendTier[k] = S.pendTier[S.nPend - 1]; S.pendPost[k] = S.pendPost[S.nPend - 1]; S.nPend--;
    }
    if (S.absT % 600 < dt && S.nM) {
        FacendSquadInfo q; facend_squad_info(&q);
        printf(SQL ": t %d: members %d live %d on post %d en route %d, deaths %d, replacements %d (arrived %d, live %d, waiting %d), closest pair %.1f\n",
               S.absT, q.members, q.live, q.onPost, q.enRoute, q.deaths, q.replSpawned, q.replArrived, q.replLive, q.replWait, q.minPairDist);
    }
}
void facend_squad_info(FacendSquadInfo *o)
{
    s32 i, n;
    if (!o) return;
    memset(o, 0, sizeof *o);
    o->posts[0] = S.nPost[0]; o->posts[1] = S.nPost[1]; o->posts[2] = S.nPost[2];
    for (i = 0; i < S.nM; i++) {
        SqMember *m = &S.m[i];
        if (m->st == MS_NONE) continue;
        o->members++;
        if (m->st == MS_DEAD) continue;
        if (!liveChr(m->c) || m->c->chrnum != m->num) continue;
        o->live++;
        if (m->st == MS_POST) o->onPost++; else o->enRoute++;
        if (m->repl) o->replLive++;
    }
    o->deaths = S.deaths; o->replSpawned = S.replSpawned; o->replArrived = S.replArrived; o->replUpper = S.replUpper; o->replLower = S.replLower;
    o->replWait = S.nPend; o->replSeenSkips = S.replSeenSkips; o->replFails = S.replFails; o->behave = S.behave; o->replaceOn = S.replaceOn;
    o->minSpawnDist = S.minSpawnDist; o->stuckHolds = S.stuckHolds;
    {   /* GM-28 #6: the catwalk line - men on an upper post, their worst offset from the line, the spacing */
        f32 xs[SQ_NPOST]; s32 nn = 0, a, b;
        o->lineZ = S.lineZ; o->lineSpawned = S.lineSpawned; o->lineFails = S.lineFails; o->lineOff = 0.0f; o->lineMinGap = 1e9f;
        for (i = 0; i < S.nM; i++) {
            SqMember *m = &S.m[i]; f32 ax, ay, az;
            if (m->st != MS_POST || m->tier != SQT_UPPER || !liveChr(m->c) || m->c->chrnum != m->num) continue;
            authOf(m->c, &ax, &ay, &az);
            if (S.lineZ != 0.0f && fabsf(az - S.lineZ) > o->lineOff) { o->lineOff = fabsf(az - S.lineZ); o->lineWorstNum = (s32)(u16)m->num; o->lineWorstScene = m->byScene; o->lineWorstPost = m->post; o->lineWorstX = ax; }
            if (nn < SQ_NPOST) xs[nn++] = ax;
        }
        o->lineMen = nn;
        for (a = 0; a < nn; a++) for (b = a + 1; b < nn; b++) if (fabsf(xs[a] - xs[b]) < o->lineMinGap) o->lineMinGap = fabsf(xs[a] - xs[b]);
        if (nn < 2) o->lineMinGap = 0.0f;
    }
    o->minPairDist = arkAiClosestPair(1500.0f, -1400.0f, 2250.0f, -380.0f, &n);
}

/* ------------------------------------------------------------------ GM-28 (Rudi t997u / t998u): the railing */
static SqMember *memberOf(const ChrRecord *c)
{
    s32 i;
    if (!c) return NULL;
    for (i = 0; i < S.nM; i++) if (S.m[i].c == c && S.m[i].st != MS_DEAD && S.m[i].st != MS_NONE && c->chrnum == S.m[i].num) return &S.m[i];
    return NULL;
}
s32 facend_squad_post_of(const ChrRecord *c) { SqMember *m = memberOf(c); return m ? m->post : -1; }
s32 facend_squad_split_alec(const ChrRecord *c, s32 fallback) { SqMember *m = memberOf(c); return m ? m->splitAlec : (fallback & 1); }
static s32 onRail(SqMember *m)
{
    if (m->st == MS_DEAD || m->st == MS_NONE || m->tier != SQT_UPPER || !liveChr(m->c) || m->c->chrnum != m->num) return 0;
    if (m->byScene && (m->c->actiontype == ACT_GOPOS || m->c->actiontype == ACT_RUNPOS)) return 0;   /* GM-28 #12: a scene man the finale still walks (stand-in / walk-back) is not on it yet, even on a post */
    if (m->byScene && facend_p4_storm_in_transit(m->c)) return 0;   /* GM-28 #12: a storm man passing / blocked on his way is not on the line */
    if (m->st == MS_POST) return 1;
    return m->byScene && m->c->actiontype != ACT_GOPOS && m->c->actiontype != ACT_RUNPOS   /* (a scene man still walking onto it: not yet) */
        && distTo(m->c, S.post[SQT_UPPER][m->post].x, S.post[SQT_UPPER][m->post].z) <= 10.0f;
}
s32 facend_squad_rail(void)
{
    s32 i, n = 0;
    for (i = 0; i < S.nM; i++) if (onRail(&S.m[i])) n++;
    return n;
}
void facend_squad_rail_aims(s32 *onAlec, s32 *onBond, s32 *other)
{
    s32 i, na = 0, nb = 0, no = 0;
    ChrRecord *a = facend_role_chr(FACEND_ROLE_ALEC);
    for (i = 0; i < S.nM; i++) {
        ChrRecord *c;
        if (!onRail(&S.m[i])) continue;
        c = S.m[i].c;
        if (c->actiontype != ACT_ATTACK && c->actiontype != ACT_ATTACKWALK) { no++; continue; }
        if ((c->act_attack.attacktype & TARGET_BOND)) nb++;
        else if ((c->act_attack.attacktype & TARGET_CHR) && a && (s32)(u16)c->act_attack.entityid == (s32)(u16)a->chrnum) na++;
        else no++;
    }
    if (onAlec) *onAlec = na; if (onBond) *onBond = nb; if (other) *other = no;
}
/* GM-28 #12 diag: who on the railing aims at nobody (chr, action, member state, scene man, behaviour applied) */
void facend_squad_rail_other_diag(void)
{
    s32 i;
    for (i = 0; i < S.nM; i++) {
        ChrRecord *c;
        if (!onRail(&S.m[i])) continue;
        c = S.m[i].c;
        if (c->actiontype == ACT_ATTACK || c->actiontype == ACT_ATTACKWALK) continue;
        printf(SQL ": GM-28 #12 diag: chr 0x%x on the railing aims at nobody: act %d, st %d, byScene %d, applied %d (behave %d), dir %d, mode %d\n",
               (u32)(u16)c->chrnum, c->actiontype, S.m[i].st, S.m[i].byScene, S.m[i].applied, S.behave, arkAiDirState(c), arkAiMode(c));
    }
}
/* GM-28 test (t998u): Bond shoots one man off the railing (a real stock hit by the player) */
s32 facend_squad_test_kill_rail(void)
{
    s32 i;
    for (i = 0; i < S.nM; i++) {
        SqMember *m = &S.m[i]; coord3d dir;
        if (!onRail(m)) continue;
        m->c->chrflags &= ~CHRFLAG_INVINCIBLE;
        m->c->damage = m->c->maxdamage > 0.5f ? m->c->maxdamage : 4.0f;
        dir.x = 0.0f; dir.y = 0.0f; dir.z = 1.0f;
        if (g_CurrentPlayer && g_CurrentPlayer->prop) { dir.x = m->c->prop->pos.x - g_CurrentPlayer->prop->pos.x; dir.z = m->c->prop->pos.z - g_CurrentPlayer->prop->pos.z; }
        handles_shot_actors(m->c, HIT_CHEST, &dir, ITEM_WPPK, 1);
        printf(SQL ": TEST: Bond shoots chr 0x%x off the railing (post %d)\n", (u32)(u16)m->num, m->post);
        return 1;
    }
    return 0;
}
