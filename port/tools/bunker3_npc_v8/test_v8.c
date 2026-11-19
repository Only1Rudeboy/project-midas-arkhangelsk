/* NPC bot plan v8: engine-free harness of port_bunker3_npc_v8.c (rules, tables, helpers). Offline, no game. */
#include <stdio.h>
extern int strcmp(const char *, const char *);
#include "port_bunker3_npc.h"
#include "port_bunker3_npc_v8.h"
static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { fails++; printf("FAIL: %s\n", m); } } while (0)
static int rowOf(const char *pad) { for (int i = 0; i < g_b3NpcNRows; i++) if (!strcmp(g_b3NpcRows[i].pad, pad)) return i; return -1; }
int main(void) {
    static const char *const dn[4] = { "Agent", "Secret Agent", "00 Agent", "007" };
    CHECK(g_b3v8NRows == g_b3NpcNRows, "v8 rows = npc rows");
    int same = 1, idles[B3V8_NIDLE] = { 0 }, anchors = 0, pairs = 0, ask = 0, stopAll = 0, hold = 0;
    for (int i = 0; i < g_b3NpcNRows && i < g_b3v8NRows; i++) {
        const B3V8Row *x = b3v8Row(i);
        if (strcmp(x->pad, g_b3NpcRows[i].pad)) { same = 0; printf("FAIL: row %d %s / %s\n", i, x->pad, g_b3NpcRows[i].pad); }
        idles[x->idle]++; anchors += x->nanchor; ask += x->radioAsk; stopAll += x->stopAll != 0; hold += x->hold;
        if (x->pair >= 0) {
            pairs++;
            CHECK(x->pair < g_b3NpcNRows && b3v8Row(x->pair)->pair == i, "pairs are mutual");
            CHECK(b3v8Row(x->pair)->pairFrom == x->pairFrom, "pair partners share pairFrom");
            CHECK(x->pairFrom >= g_b3NpcRows[i].minDiff && x->pairFrom >= g_b3NpcRows[x->pair].minDiff, "pair rules start when both exist");
        }
        if (x->nanchor || x->stopAll) CHECK(b3nLiveBeh(&g_b3NpcRows[i]) == B3N_PATROL, "anchors / stopAll only on patrols");
        for (int a = 0; a < x->nanchor; a++) {
            int on = 0;
            for (int k = 0; k < g_b3NpcRows[i].nroute; k++) on |= !strcmp(g_b3NpcRows[i].route[k], x->anchor[a].node);
            CHECK(on, "anchor node is on the route");
        }
        if (b3nLiveBeh(&g_b3NpcRows[i]) == B3N_BUNK || b3nLiveType(&g_b3NpcRows[i]) == B3N_ZIV) CHECK(!x->radioAsk && x->idle == B3V8_IDLE_NONE, "no radio / idle for sleepers and civilians");
        CHECK(b3nLiveType(&g_b3NpcRows[i]) != B3N_SNP, "no sniper rows");
    }
    CHECK(same, "v8 rows in npc row order");
    printf("v8 rows: %d, pairs %d, anchors %d, stopAll %d, hold %d, radio asks %d; idles bored %d talk %d listen %d smoke %d clipboard %d\n",
           g_b3v8NRows, pairs / 2, anchors, stopAll, hold, ask, idles[B3V8_IDLE_BORED], idles[B3V8_IDLE_TALK], idles[B3V8_IDLE_LISTEN], idles[B3V8_IDLE_SMOKE], idles[B3V8_IDLE_CLIPBOARD]);
    int rr = rowOf(g_b3v8RadioPad);
    CHECK(rr >= 0 && !b3v8Row(rr)->radioAsk, "radio man row exists and does not ask himself");
    /* 7.19 officer alarm */
    int z2 = rowOf("Z2_seat1");
    CHECK(z2 >= 0, "Z2_seat1 row");
    if (z2 >= 0) {
        CHECK(!g_b3NpcRows[z2].alarm && b3v8RowAlarm(z2, 1) == 0 && b3v8RowAlarm(z2, 2) == 2 && b3v8RowAlarm(z2, 3) == 2, "Z2_seat1: alarm A02 from 00 only");
    }
    for (int i = 0; i < g_b3NpcNRows; i++) if (g_b3NpcRows[i].alarm) CHECK(b3v8RowAlarm(i, 0) == g_b3NpcRows[i].alarm, "Melder rows keep their alarm");
    /* difficulty rules */
    for (int d = 0; d < 4; d++) {
        printf("v8 %-12s radio %3d s, partner %2d s, susp %2d s x%.1f, dark x%.1f search %d, traces %d, footprints %d, body siren(20 m) %d, threat %d s\n", dn[d],
               b3v8RadioPeriod(d) / 60, b3v8PartnerWait(d) / 60, b3v8SuspTicks(d) / 60, (double)b3v8SuspHearing(d), (double)b3v8DarkVision(d), b3v8DarkSearch(d),
               b3v8Traces(d), b3v8FootprintsOn(d), b3v8BodySiren(d, 20.0f), b3v8ThreatTicks(d) / 60);
        CHECK((b3v8DodgeOk(d, 0, 0, 0.0f) != 0) == (d == 3), "dodge only on 007");
        CHECK(b3v8BodySiren(d, 5.0f) == 0, "no siren run with a colleague within 15 m");
    }
    CHECK(b3v8RadioPeriod(0) == 150 * 60 && b3v8RadioPeriod(1) == 120 * 60 && b3v8RadioPeriod(3) == 90 * 60, "radio periods (v8.1: also on Agent)");
    for (s32 d = 0; d < 4; d++)   /* v8.1: Bunker 3 novelties on all difficulties */
        CHECK(b3v8RadioPeriod(d) > 0 && b3v8DarkSearch(d) >= 1 && (b3v8Traces(d) & B3V8_TRACE_BODY) && (b3v8Traces(d) & B3V8_TRACE_GRATE) && b3v8FootprintsOn(d) && b3v8ShiftOn(d) && b3v8DarkVision(d) < 1.0f,
              "every difficulty: radio, dark look, body + grate traces, footprints, shift on");
    CHECK(!b3v8DodgeOk(3, 2, 999, 0.0f) && !b3v8DodgeOk(3, 1, 5 * 60, 0.0f) && b3v8DodgeOk(3, 1, 6 * 60, 0.0f) && !b3v8DodgeOk(3, 0, 0, 0.5f), "dodge: max 2, 6 s apart, rare");
    CHECK(b3v8IdleDelay(0.0f) == 25 * 60 && b3v8IdleDelay(0.999f) <= 45 * 60 && b3v8IdleDelay(-1.0f) == 25 * 60, "idle delay 25..45 s");
    CHECK(b3v8AnchorDue(0.2f) && !b3v8AnchorDue(0.5f), "anchor 1 in 3");
    /* grate roles */
    CHECK(b3v8GrateRole(B3N_ZIV, B3N_CIV, 1, 0) == B3V8_GR_NONE && b3v8GrateRole(B3N_STD, B3N_BUNK, 1, 0) == B3V8_GR_NONE, "civilians / sleepers ignore grates");
    CHECK(b3v8GrateRole(B3N_HVY, B3N_POST, 1, 0) == B3V8_GR_TURN && b3v8GrateRole(B3N_BOS, B3N_POST, 1, 0) == B3V8_GR_TURN, "heavy / boss turn only");
    CHECK(b3v8GrateRole(B3N_STD, B3N_SIT, 1, 0) == B3V8_GR_STAND && b3v8GrateRole(B3N_STD, B3N_PATROL, 1, 0) == B3V8_GR_SEARCH, "sitters stand up, others search");
    int skip = -1, open = 0;
    for (int g = 0; g < g_b3v8NGrates; g++) { if (g_b3v8Grates[g].smokerSkip) skip = g; open += g_b3v8Grates[g].searchWp != 0; }
    CHECK(skip >= 0 && !strcmp(g_b3v8Grates[skip].name, "S3_grate_tower") && b3v8GrateRole(B3N_STD, B3N_POST, skip, 1) == B3V8_GR_NONE, "smoker skips the tower grate");
    printf("v8 grates: %d (%d with a search waypoint), covers %d, hubs %d\n", g_b3v8NGrates, open, g_b3v8NCovers, g_b3v8NHubs);
    for (int i = 0; i < g_b3v8NHubs; i++) CHECK(b3v8HubOf(g_b3v8Hubs[i].room) == g_b3v8Hubs[i].hub, "hub lookup");
    CHECK(!b3v8HubOf("nope") && !b3v8HubOf(0), "hub lookup miss");
    /* cover: 007 only, Bond in front, within 8 m, free */
    {
        f32 pos[2][3] = { { 0, 0, 100 }, { 0, 0, -100 } }, look[2][3] = { { 0, 0, 1 }, { 0, 0, 1 } };
        s32 room[2] = { 5, 5 }; u8 used[2] = { 0, 0 };
        f32 g[3] = { 0, 0, 0 }, bond[3] = { 0, 0, 600 };
        CHECK(b3v8CoverPick(2, 5, room, g, bond, (const f32 (*)[3])pos, (const f32 (*)[3])look, used, 2, 0.0f) == -1, "cover off below 007");
        CHECK(b3v8CoverPick(3, 5, room, g, bond, (const f32 (*)[3])pos, (const f32 (*)[3])look, used, 2, 0.5f) == -1, "cover 1 in 3");
        int k = b3v8CoverPick(3, 5, room, g, bond, (const f32 (*)[3])pos, (const f32 (*)[3])look, used, 2, 0.1f);
        CHECK(k == 0 || k == 1, "cover found");
        bond[2] = -600;   /* Bond behind both covers' looks? cover 1 at z -100 looks +z: Bond at -600 is behind it */
        CHECK(b3v8CoverPick(3, 5, room, g, bond, (const f32 (*)[3])pos, (const f32 (*)[3])look, used, 2, 0.1f) == -1, "cover needs Bond in front");
        bond[2] = 600; used[0] = used[1] = 1;
        CHECK(b3v8CoverPick(3, 5, room, g, bond, (const f32 (*)[3])pos, (const f32 (*)[3])look, used, 2, 0.1f) == -1, "used covers stay used");
        used[0] = used[1] = 0;
        CHECK(b3v8CoverPick(3, 6, room, g, bond, (const f32 (*)[3])pos, (const f32 (*)[3])look, used, 2, 0.1f) == -1, "cover in the own room only");
    }
    /* flee: the farthest candidate, > 3 m */
    {
        f32 dz[3] = { 0, 0, 0 }, c[3][3] = { { 50, 0, 0 }, { 400, 0, 0 }, { 0, 0, 300 } };
        CHECK(b3v8FleePick(dz, (const f32 (*)[3])c, 3) == 1, "flee: farthest");
        CHECK(b3v8FleePick(dz, (const f32 (*)[3])c, 1) == -1, "flee: none farther than 3 m");
    }
    u32 s1 = 7, s2 = 7; int eq = 1; for (int i = 0; i < 100; i++) { f32 a = b3v8Rand(&s1), b = b3v8Rand(&s2); eq &= a == b && a >= 0.0f && a < 1.0f; }
    CHECK(eq, "rand deterministic in [0,1)");
    printf("v8: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
