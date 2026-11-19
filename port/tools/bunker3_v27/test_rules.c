/* v27 Bunker 3 rules harness (engine-free; real port/src/port_bunker3_rules.c).
 * Built O0 / O2 / ASan+UBSan by test.sh; the three logs must be identical. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "port_bunker3_rules.h"
/* -Iinclude brings the port's minimal <math.h> */
extern float fabsf(float);
extern float hypotf(float, float);
extern float sqrtf(float);
#include "route_tbl.h"   /* gen_route.py: route pads, plan v3 table 4.3a, squad pads */

static int fails, passes;
#define CHECK(c, ...) do { if (c) passes++; else { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void testObjectives(void) {
    static const int want[4] = { 4, 6, 8, 9 };
    for (int d = 0; d < 4; d++) { CHECK(b3rObjCount(d) == want[d], "objective count diff %d = %d", d, b3rObjCount(d)); }
    printf("objectives per difficulty: Agent %d, Secret Agent %d, 00 Agent %d, 007 %d\n", b3rObjCount(0), b3rObjCount(1), b3rObjCount(2), b3rObjCount(3));
    CHECK(!b3rPrisonerFreeable(0) && b3rPrisonerFreeable(1) && b3rPrisonerFreeable(3), "O7 from Secret Agent up");
    CHECK(b3rInRoom(5, 5) && !b3rInRoom(5, 6) && !b3rInRoom(-1, -1) && !b3rInRoom(-1, 5) && !b3rInRoom(5, -1), "v28.1 room match: -1 never matches");
    B3ObjInput in = { 0 };
    in.camsTotal = 18; in.alarmsTotal = 10;
    CHECK(b3rObjStatus(2, 3, &in) == 1, "O3 complete without alarm");
    in.alarmEver = 1;
    CHECK(b3rObjStatus(2, 3, &in) == 2, "O3 failed after any alarm");
    in.camsDestroyed = 18; CHECK(b3rObjStatus(0, 3, &in) == 1, "O1 all cameras");
    in.camsDestroyed = 17; CHECK(b3rObjStatus(0, 3, &in) == 0, "O1 17/18");
    /* O9: only in S1 once every other objective of the difficulty is complete (Agent: O4 O6 O8) */
    B3ObjInput a = { 0 }; a.ventOff = 1; a.data = 1; a.b1Reached = 1; a.bondInS1 = 1;
    CHECK(b3rObjStatus(8, 0, &a) == 1, "O9 Agent");
    CHECK(b3rObjStatus(8, 1, &a) == 0, "O9 Secret Agent needs O1 + O7");
    a.bondInS1 = 0; CHECK(b3rObjStatus(8, 0, &a) == 0, "O9 needs S1");
    a.civiliansKilled = 1; CHECK(b3rMissionFailed(0, &a), "civilian death fails the mission");
    a.civiliansKilled = 0; a.prisonerState = B3P_EXECUTED;
    CHECK(!b3rMissionFailed(0, &a) && b3rMissionFailed(1, &a), "prisoner death fails from SA up (Agent: no O7)");
}

static void testWindowsSquad(void) {
    static const float win[4] = { 2.0f, 1.5f, 1.0f, 0.7f };
    static const int sq[4] = { 0, 2, 3, 4 };
    for (int d = 0; d < 4; d++) {
        CHECK(fabsf(b3rRescueWindowSec(d) - win[d]) < 1e-6f && b3rRescueWindowTicks(d) == (int)(win[d] * 60 + 0.5f), "rescue window diff %d", d);
        CHECK(b3rSquadSize(d) == sq[d], "squad size diff %d", d);
    }
    printf("rescue windows %.1f / %.1f / %.1f / %.1f s; squad 0 / 2 / 3 / 4; order alarm%d alarm%d alarm%d alarm%d\n",
           b3rRescueWindowSec(0), b3rRescueWindowSec(1), b3rRescueWindowSec(2), b3rRescueWindowSec(3),
           b3rSquadAlarmPad(0), b3rSquadAlarmPad(1), b3rSquadAlarmPad(2), b3rSquadAlarmPad(3));
    /* 4 figures at T4_spawn, 2 s apart (007), each sprinting to its Z1_alarm pad at the guard
     * sprint (8.471 / tick, speeds.py). A spawn needs the 20-unit spawn volume free
     * (chrAdjustPosForSpawn): the previous figure must have left it. */
    const float *tgt[5] = { NULL, k_Z1_alarm1, k_Z1_alarm2, k_Z1_alarm3, k_Z1_alarm4 };
    for (int refuse = 0; refuse < 2; refuse++) {
        B3Squad q; float fx[4][3]; int alive = 0, t0 = 1000;
        b3rSquadArm(&q, 3, t0);
        for (int now = t0; now < t0 + 1200; now++) {
            for (int k = 0; k < alive; k++) {   /* move */
                const float *t = tgt[b3rSquadAlarmPad(k)];
                float dx = t[0] - fx[k][0], dz = t[2] - fx[k][2], d = sqrtf(dx * dx + dz * dz);
                if (d > 8.471f) { fx[k][0] += dx / d * 8.471f; fx[k][2] += dz / d * 8.471f; } else { fx[k][0] = t[0]; fx[k][2] = t[2]; }
            }
            int due = b3rSquadDue(&q, now);
            if (due < 0) continue;
            if (refuse && due == 2 && now < q.nextTick + 5) continue;   /* engine refuses 5 ticks (on screen) */
            int clear = 1;
            for (int k = 0; k < alive; k++) clear &= hypotf(fx[k][0] - k_T4_spawn[0], fx[k][2] - k_T4_spawn[2]) > 40.0f;
            CHECK(clear, "T4_spawn free for figure %d", due);
            fx[alive][0] = k_T4_spawn[0]; fx[alive][1] = k_T4_spawn[1]; fx[alive][2] = k_T4_spawn[2]; alive++;
            b3rSquadSpawned(&q, now);
        }
        CHECK(q.spawned == 4, "4 figures spawned");
        for (int k = 1; k < 4; k++) CHECK(q.tick[k] - q.tick[k - 1] == 120 + (refuse && k == 2 ? 5 : 0), "figure %d spacing %d", k, q.tick[k] - q.tick[k - 1]);
        for (int k = 0; k < 4; k++) { const float *t = tgt[b3rSquadAlarmPad(k)]; CHECK(fx[k][0] == t[0] && fx[k][2] == t[2], "figure %d at Z1_alarm%d", k, b3rSquadAlarmPad(k)); }
        printf("squad%s: T4_spawn (%.1f, %.1f, %.1f) spawn ticks +%d +%d +%d +%d -> Z1_alarm%d/%d/%d/%d all reached\n", refuse ? " (2nd spawn refused 5 ticks)" : "",
               k_T4_spawn[0], k_T4_spawn[1], k_T4_spawn[2], q.tick[0] - t0, q.tick[1] - t0, q.tick[2] - t0, q.tick[3] - t0,
               b3rSquadAlarmPad(0), b3rSquadAlarmPad(1), b3rSquadAlarmPad(2), b3rSquadAlarmPad(3));
    }
    B3Squad q; b3rSquadArm(&q, 0, 0); CHECK(b3rSquadDue(&q, 500) < 0, "Agent: no squad");
}

static void testSurround(void) {
    B3Surround s[B3_NROUTE];
    int nr = 0, ng = 0, nz = 0;
    b3rSurroundPlan(kRoute, s);
    for (int i = 0; i < B3_NROUTE; i++) {
        char p = s[i].plan == B3_PLAN_RING ? 'R' : s[i].plan == B3_PLAN_GATHER ? 'G' : 'Z';
        nr += p == 'R'; ng += p == 'G'; nz += p == 'Z';
        if (p == 'G' && kExpPlan[i] == 'G') CHECK(s[i].target == kExpTarget[i] && fabsf(s[i].dist_m - kExpDist[i]) < 0.06f, "route%02d gather route%02d %.2f m, table route%02d %.1f m", i + 1, s[i].target + 1, s[i].dist_m, kExpTarget[i] + 1, kExpDist[i]);
        if (kExpPlan[i] == 'Z') { CHECK(p == 'G' && s[i].target == i && s[i].dist_m == 0.0f && s[i].front < 0 && s[i].back < 0, "route%02d v28.1: gather in place (was pincer)", i + 1); ng--; nz++; }
        else CHECK(p == kExpPlan[i], "route%02d plan %c, table %c", i + 1, p, kExpPlan[i]);
    }
    CHECK(nr == 11 && ng == 14 && nz == 8, "plan counts %d/%d/%d", nr, ng, nz);
    CHECK(s[2].amb == 1 && s[12].amb == 2 && s[25].amb == 3, "ambush kneel pads route03/13/26");
    printf("surround plan: %d ring, %d gather (<= %.0f m), %d gather in place (v3 pincer pads) = plan v7 4.3\n", nr, ng, B3_GATHER_MAX_M, nz);
}

static void testAlarm(void) {
    B3AlarmLatch a; b3rAlarmReset(&a);
    CHECK(b3rAlarmStep(&a, 10, 1, 900) == 1 && a.running && a.ever, "alarm rises");
    /* panel: engine alarm off on tick 20 -> the sound stops, the alarm keeps running */
    CHECK(b3rAlarmStep(&a, 20, 0, 900) == 0 && a.running, "panel stops only the sound");
    CHECK(b3rAlarmStep(&a, 909, 0, 900) == 0 && a.running, "alarm runs its full length");
    CHECK(b3rAlarmStep(&a, 910, 0, 900) == 0 && !a.running && a.ever, "alarm over, O3 stays lost");
    CHECK(b3rAlarmStep(&a, 950, 1, 900) == 1, "a new alarm rises again");
}

static B3PEvents ev(int now) { B3PEvents e = { 0 }; e.now = now; e.guardsLeft = 4; return e; }
static void testPrisoner(void) {
    B3Prisoner p; B3PEvents e;
    /* Agent: stays locked whatever happens */
    b3rPrisonerReset(&p, 0); e = ev(1); e.alarmRising = e.alarmRunning = 1; e.cellOpened = 1;
    CHECK(b3rPrisonerStep(&p, 0, &e) == B3P_LOCKED && !p.squadArmed && !p.o7failed, "Agent: locked, no squad");
    /* alarm before the cell opens: squad, he lives, waits until the alarm is over and unseen */
    b3rPrisonerReset(&p, 3); e = ev(1); b3rPrisonerStep(&p, 3, &e);
    e = ev(2); e.alarmRising = e.alarmRunning = 1;
    CHECK(b3rPrisonerStep(&p, 3, &e) == B3P_LOCKED && p.squadArmed && !p.o7failed, "alarm before opening: squad, alive");
    e = ev(3); e.alarmRunning = 1; e.cellOpened = 1; CHECK(b3rPrisonerStep(&p, 3, &e) == B3P_WAITING, "waits while the alarm runs");
    e = ev(4); e.inSight = 1; CHECK(b3rPrisonerStep(&p, 3, &e) == B3P_WAITING, "waits while seen");
    e = ev(5); CHECK(b3rPrisonerStep(&p, 3, &e) == B3P_STANDUP, "leaves unseen, no alarm");
    e = ev(6); e.standupDone = 1; CHECK(b3rPrisonerStep(&p, 3, &e) == B3P_ESCAPING, "anim 51 -> sprint");
    /* alarm during the escape: dead, failed */
    e = ev(7); e.alarmRising = e.alarmRunning = 1;
    CHECK(b3rPrisonerStep(&p, 3, &e) == B3P_DEAD && p.o7failed && p.why == B3_WHY_ALARM_ESCAPE, "alarm during the escape kills him");
    /* surround -> kneel -> per-kill window -> rescue */
    for (int d = 1; d < 4; d++) {
        int w = b3rRescueWindowTicks(d);
        b3rPrisonerReset(&p, d); p.state = B3P_ESCAPING;
        e = ev(100); e.inSight = 1; CHECK(b3rPrisonerStep(&p, d, &e) == B3P_SURROUND, "spotted -> surround");
        e = ev(101); e.inSight = 1; CHECK(b3rPrisonerStep(&p, d, &e) == B3P_SURROUND, "not seen until 4 surround him");
        e = ev(110); e.ringComplete = 1; CHECK(b3rPrisonerStep(&p, d, &e) == B3P_KNEEL && p.windowEnd == 110 + w, "4 around him = seen: kneel, window");
        int t = 110;
        for (int k = 3; k >= 1; k--) {   /* kill one just before the window ends: the window restarts */
            t += w - 1; e = ev(t); e.guardsLeft = k; e.guardKilled = 1;
            CHECK(b3rPrisonerStep(&p, d, &e) == B3P_KNEEL && p.windowEnd == t + w, "kill resets the window (diff %d, %d left)", d, k);
        }
        e = ev(t + w - 1); e.guardsLeft = 0; e.guardKilled = 1;
        CHECK(b3rPrisonerStep(&p, d, &e) == B3P_STANDUP, "all 4 down -> anim 51");
        e = ev(t + w); e.standupDone = 1; b3rPrisonerStep(&p, d, &e);
        e = ev(t + w + 1); e.reachedExit = 1; CHECK(b3rPrisonerStep(&p, d, &e) == B3P_SAFE && !p.o7failed, "reaches S1: O7");
        /* window runs out: executed */
        b3rPrisonerReset(&p, d); p.state = B3P_ESCAPING;
        e = ev(10); e.inSight = 1; b3rPrisonerStep(&p, d, &e);
        e = ev(20); e.ringComplete = 1; b3rPrisonerStep(&p, d, &e);
        e = ev(20 + w - 1); CHECK(b3rPrisonerStep(&p, d, &e) == B3P_KNEEL, "inside the window");
        e = ev(20 + w); CHECK(b3rPrisonerStep(&p, d, &e) == B3P_EXECUTED && p.o7failed && p.why == B3_WHY_EXECUTED, "window over: executed (diff %d, %d ticks)", d, w);
    }
}

static void testMine(void) {
    /* the engine integrator (propobj.c: trapezoidal y, constant xz), tick by tick */
    const float from[3] = { 0.0f, 120.0f, 0.0f };
    const float tos[4][3] = { { 300.0f, 0.0f, 400.0f }, { 50.0f, 0.0f, 20.0f }, { -2000.0f, 10.0f, 0.0f }, { 600.0f, 200.0f, -100.0f } };
    float range = B3_MINE_RANGE_M * B3_BG_PER_M * 0.5f;   /* world = BG x level scale (example 0.5) */
    for (int c = 0; c < 4; c++) {
        float v[3], land[3], p[3] = { from[0], from[1], from[2] };
        int n = b3rMineVelocity(from, tos[c], range, v, land);
        float vy = v[1];
        for (int t = 0; t < n; t++) {
            float nv = vy - B3_MINE_GRAVITY;
            p[1] += (vy + nv) * 0.5f; vy = nv; p[0] += v[0]; p[2] += v[2];
        }
        float err = sqrtf((p[0] - land[0]) * (p[0] - land[0]) + (p[1] - land[1]) * (p[1] - land[1]) + (p[2] - land[2]) * (p[2] - land[2]));
        float dt = hypotf(land[0] - tos[c][0], land[2] - tos[c][2]), dfull = hypotf(tos[c][0] - from[0], tos[c][2] - from[2]);
        CHECK(err < 0.05f, "mine %d lands on the target (err %.3f)", c, err);
        CHECK(dfull <= range ? dt < 1e-3f : fabsf(hypotf(land[0] - from[0], land[2] - from[2]) - range) < 0.01f, "mine %d as close to Bond as the range allows", c);
        CHECK(n >= B3_MINE_MIN_TICKS && n <= B3_MINE_MAX_TICKS && b3rMineFuseAtRelease(n) - n == 120, "mine %d fuse 2 s after landing", c);
        printf("mine %d: %d flight ticks, v (%.3f, %.3f, %.3f), lands %.1f from Bond, fuse at release %d\n", c, n, v[0], v[1], v[2], dt, b3rMineFuseAtRelease(n));
    }
}

static void testSpeed(void) {
    /* speeds.py measures; here: the factor makes him faster than Bond over the whole route */
    float path = 0.0f;
    for (int i = 1; i < 33; i++) path += sqrtf((kRoute[i][0] - kRoute[i - 1][0]) * (kRoute[i][0] - kRoute[i - 1][0]) + (kRoute[i][1] - kRoute[i - 1][1]) * (kRoute[i][1] - kRoute[i - 1][1]) + (kRoute[i][2] - kRoute[i - 1][2]) * (kRoute[i][2] - kRoute[i - 1][2]));
    float bond = 8.671f, pris = 8.471f * B3_PRISONER_SPEED_FACTOR, trev = 8.792f;
    CHECK(pris > bond && pris >= trev && fabsf(pris / bond - 1.10f) < 0.005f, "prisoner %.3f vs Bond %.3f / Trevelyan %.3f", pris, bond, trev);
    CHECK(fabsf(path - 10939.0f) < 2.0f, "route length %.1f BG", path);
    printf("route %.0f BG: prisoner %.1f s (%.3f/tick, factor %.3f), Bond %.1f s (%.3f/tick), Trevelyan pace %.3f/tick\n",
           path, path / pris / 60.0f, pris, B3_PRISONER_SPEED_FACTOR, path / bond / 60.0f, bond, trev);
}

static void testGrenade(void) {
    CHECK(b3rGrenadeAllowed(-1.0f, -1.0f), "no civilians: grenades allowed");
    CHECK(!b3rGrenadeAllowed(5.0f, -1.0f) && !b3rGrenadeAllowed(-1.0f, 7.9f) && b3rGrenadeAllowed(8.1f, 30.0f), "civilian within 8 m: no grenade");
}

int main(void) {
    testObjectives(); testWindowsSquad(); testSurround(); testAlarm(); testPrisoner(); testMine(); testSpeed(); testGrenade();
    printf("%s: %d checks, %d failed\n", fails ? "FAIL" : "ALL PASS", passes + fails, fails);
    return fails ? 1 : 0;
}
