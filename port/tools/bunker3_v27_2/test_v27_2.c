/* v27.2 harness: the five NPC-bot points (engine-free parts) and Rudi's rule for an alarm
 * before the cell opens: the Z1 squad (= the extra guards of the rule) walks the plan v3 4.2
 * paths from T4_spawn to Z1_alarm1-4 in front of cell 3 West and the prisoner lives. */
#include <stdio.h>
#include "port_bunker3_npc.h"
#include "port_bunker3_rules.h"
#include "paths_tbl.h"
extern int strcmp(const char *, const char *); extern float sinf(float); extern float cosf(float); extern float fabsf(float); extern float sqrtf(float); extern float hypotf(float, float); extern float atan2f(float, float);
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define SPRINT 8.471f        /* guard sprint per tick (speeds.py) */
#define SEE_BG 809.0f        /* 15 m: a guard sees the prisoner (port_bunker3_game.c B3G_SEE_BG) */
#define ALARM_TICKS 1800     /* CHROBJ_GAS_TIMER (NTSC) */

static void testLeash(void) {
    int out = 0, n = 0;
    CHECK(!b3nLeash(5, 5, &out, 1) && out == 0, "home room");
    for (int t = 0; t < B3N_LEASH_TICKS - 1; t++) n |= b3nLeash(5, 6, &out, 1);
    CHECK(!n, "doorway: not yet");
    CHECK(!b3nLeash(5, 5, &out, 1) && out == 0, "back in: reset");
    for (int t = 0; t < B3N_LEASH_TICKS; t++) n = b3nLeash(5, 6, &out, 1);
    CHECK(n, "out of the room %d ticks -> back to the post", B3N_LEASH_TICKS);
    CHECK(!b3nLeash(-1, 6, &out, 1), "no home room: never");
    printf("heavy: leaves its room for %d ticks (0.5 s) -> runs back to its MG post, fights from there\n", B3N_LEASH_TICKS);
}
static void testCone(void) {
    /* O2_gallery look (1, 0, 0): yaw 90 deg */
    float yaw = atan2f(1.0f, 0.0f), in = 0, out = 0;
    CHECK(b3nConeVision(100, yaw, 10, 0) == 200, "ahead x2");
    CHECK(b3nConeVision(100, yaw, 10, 5.6f) == 200, "29 deg x2");      /* atan(5.6/10) = 29.2 */
    CHECK(b3nConeVision(100, yaw, 10, 6.0f) == 100, "31 deg x1");      /* 31.0 */
    CHECK(b3nConeVision(100, yaw, -10, 0) == 100, "behind x1");
    for (int a = -180; a < 180; a++) { float r = a * 0.0174533f; if (b3nConeVision(100, 0, sinf(r), cosf(r)) > 100) in++; else out++; }
    CHECK(in >= 59 && in <= 61, "cone width %d deg", (int)in);   /* +-30 deg, 1 deg steps (edges float) */
    printf("sniper: vision 200 (x2) inside +-30 deg of the facing (%d of 360 deg), 100 outside\n", (int)in);
    (void)out;
}
static void testRadio(void) {
    CHECK(b3nRadioReaches(7.9f, "K1") && !b3nRadioReaches(8.1f, "K1"), "voice 8 m");
    CHECK(b3nRadioReaches(60.0f, "G8a") && b3nRadioReaches(60.0f, "G1") && !b3nRadioReaches(60.0f, "A3"), "radio: G wing");
    int g[4] = { 0 };
    for (int d = 0; d < 4; d++) for (int i = 0; i < g_b3NpcNRows; i++) {
        const B3NpcRow *r = &g_b3NpcRows[i];
        if (b3nRowActive(r, d) && !b3nType(r->type)->civilian && r->room[0] == 'G' && strcmp(r->pad, B3N_RADIO_PAD)) g[d]++;
    }
    const B3NpcRow *g6 = 0;
    for (int i = 0; i < g_b3NpcNRows; i++) if (!strcmp(g_b3NpcRows[i].pad, B3N_RADIO_PAD)) g6 = &g_b3NpcRows[i];
    CHECK(g6 && g6->type == B3N_OFF && g6->minDiff == 2 && !g6->alarm, "G6_hub: officer from 00, no alarm panel");
    printf("radio: G6_hub (00/007) calls %.1f s after it is alerted: voice 8 m + G-wing fighters (00 %d, 007 %d); no siren\n", B3N_RADIO_TICKS / 60.0f, g[2], g[3]);
}
static void testTurn(void) {
    const B3NpcRow *r = 0;
    for (int i = 0; i < g_b3NpcNRows; i++) if (!strcmp(g_b3NpcRows[i].pad, "L1_post1")) r = &g_b3NpcRows[i];
    CHECK(r && r->turnEvery == 8 && r->turnSec == 4, "L1_post1 turns");
    CHECK(r && fabsf(r->turnLook[0] + 0.4472f) < 0.001f && fabsf(r->turnLook[1] + 0.8944f) < 0.001f, "L1 look (-0.447, -0.894)");
    /* toward L2_T42 (550, 1240) from (780, 1700) */
    float dx = 550 - 780, dz = 1240 - 1700, l = hypotf(dx, dz);
    CHECK(r && fabsf(dx / l - r->turnLook[0]) < 0.001f && fabsf(dz / l - r->turnLook[1]) < 0.001f, "look points at L2_T42");
    int on = 0;
    for (int t = 0; t < 8 * 60; t++) on += b3nTurnPhase(t, 8, 4);
    CHECK(on == 4 * 60 && !b3nTurnPhase(0, 8, 4) && b3nTurnPhase(4 * 60, 8, 4), "4 s of 8");
    printf("L1_post1: every 8 s, 4 s look (%.3f, 0, %.3f) through T42 into L2, then back to its post facing\n", r ? r->turnLook[0] : 0, r ? r->turnLook[1] : 0);
}
static void testReinf(void) {
    CHECK(b3nReinfSize(0) == 0 && b3nReinfSize(1) == 0 && b3nReinfSize(2) == 2 && b3nReinfSize(3) == 2, "reinforcement 0/0/2/2");
    CHECK(b3nReinfProps(3) == 6 && b3nReinfFromT3(1) && !b3nReinfFromT3(0), "props / T3 while the squad uses T4");
    CHECK(b3rSquadSize(3) + b3nReinfSize(3) <= 8 && b3rSquadSize(3) + b3nReinfSize(3) + 1 <= 10, "spawns <= 8, chr slots +10");
    printf("reinforcement: 00 Agent 2, 007 2 standard guards to the alarm room, 2 s apart; T4_spawn, T3_spawn while the Z1 squad runs; spawns 007 %d (limit 8)\n", b3rSquadSize(3) + b3nReinfSize(3));
}
/* Rudi: alarm before the cell opens -> extra guards on post in front of the cell, he lives */
static void testAlarmBeforeCell(void) {
    for (int d = 0; d < 4; d++) {
        B3Prisoner p; B3PEvents e = { 0 }; B3Squad q;
        float fx[4][3]; int seg[4] = { 0 }, on[4] = { 0 }, arrive[4] = { 0 }, alive = 0, t0 = 1000, worst = B3P_LOCKED, everSeen = 0;
        b3rPrisonerReset(&p, d);
        e.now = 1; e.guardsLeft = 4; b3rPrisonerStep(&p, d, &e);
        q.n = 0;
        for (int now = t0; now < t0 + ALARM_TICKS + 600; now++) {
            B3PEvents x = { 0 }; x.now = now; x.guardsLeft = 4;
            x.alarmRising = now == t0; x.alarmRunning = now < t0 + ALARM_TICKS;
            for (int k = 0; k < alive; k++) x.inSight |= hypotf(fx[k][0] - k_Z1_objective1[0], fx[k][2] - k_Z1_objective1[2]) < SEE_BG;
            everSeen |= x.inSight;
            int s = b3rPrisonerStep(&p, d, &x);
            if (s == B3P_DEAD || s == B3P_EXECUTED) worst = s;
            if (p.squadArmed && !q.n && b3rSquadSize(d)) b3rSquadArm(&q, d, now);
            for (int k = 0; k < alive; k++) {   /* walk the plan path at the sprint */
                int pa = b3rSquadAlarmPad(k);
                float step = SPRINT;
                while (step > 0 && seg[k] < kPathLen[pa] - 1) {
                    const float *t = kPath[pa][seg[k] + 1];
                    float dx = t[0] - fx[k][0], dz = t[2] - fx[k][2], l = sqrtf(dx * dx + dz * dz);
                    if (l <= step) { fx[k][0] = t[0]; fx[k][2] = t[2]; step -= l; seg[k]++; }
                    else { fx[k][0] += dx / l * step; fx[k][2] += dz / l * step; step = 0; }
                }
                if (!on[k] && seg[k] == kPathLen[pa] - 1) { on[k] = 1; arrive[k] = now - q.tick[k]; }
            }
            if (q.n && b3rSquadDue(&q, now) >= 0) {
                int k = alive++; fx[k][0] = k_T4_spawn[0]; fx[k][1] = k_T4_spawn[1]; fx[k][2] = k_T4_spawn[2];
                b3rSquadSpawned(&q, now);
            }
        }
        int n = b3rSquadSize(d), allOn = 1;
        for (int k = 0; k < n; k++) allOn &= on[k] && arrive[k] <= 20 * 60;
        CHECK(worst == B3P_LOCKED && p.state == B3P_LOCKED && !p.o7failed, "d%d: prisoner alive and locked (state %d)", d, p.state);
        CHECK(q.n == n && alive == n && allOn, "d%d: %d of %d extra guards on their Z1 post within 20 s", d, alive, n);
        if (d >= 1) {   /* the posts see the cell: he waits; only when they are gone does he leave */
            B3PEvents x = { 0 }; x.guardsLeft = 4; x.now = t0 + ALARM_TICKS + 700; x.cellOpened = 1; x.inSight = 1;
            CHECK(b3rPrisonerStep(&p, d, &x) == B3P_WAITING, "d%d: opened while the posts watch: waits", d);
            x.now++; x.cellOpened = 0; x.inSight = 0;
            CHECK(b3rPrisonerStep(&p, d, &x) == B3P_STANDUP, "d%d: posts down: he stands up", d);
            CHECK(everSeen, "d%d: the posts see the cell", d);
        }
        printf("alarm before the cell opened, d%d: prisoner %s; %d extra guards (Z1 squad) on post", d, worst == B3P_LOCKED ? "alive" : "DEAD", n);
        for (int k = 0; k < n; k++) printf(" Z1_alarm%d +%.1f s", b3rSquadAlarmPad(k), (q.tick[k] - t0 + arrive[k]) / 60.0f);
        printf("%s\n", d ? "" : " (Agent: no O7, no squad, alarm has no consequence)");
    }
}
int main(void) {
    testLeash(); testCone(); testRadio(); testTurn(); testReinf(); testAlarmBeforeCell();
    printf("v27.2 harness: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
