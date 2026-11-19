/* v28 item 4: no 20 s limit, the ring waits; the rescue window starts when Bond is present;
 * O7 only from Secret Agent up (Agent: locked). Engine-free state machine (port_bunker3_rules). */
#include <stdio.h>
#include "port_bunker3_rules.h"
static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { fails++; printf("FAIL: %s\n", m); } } while (0)
static B3PEvents ev(int now) { B3PEvents e = { 0 }; e.now = now; e.guardsLeft = 4; return e; }
/* open the cell, stand up, escape, be seen, ring complete at tick t, Bond away or present */
static void toKneel(B3Prisoner *p, int d, int t, int away) {
    B3PEvents e;
    b3rPrisonerReset(p, d);
    e = ev(1); b3rPrisonerStep(p, d, &e);
    e = ev(2); e.cellOpened = 1; b3rPrisonerStep(p, d, &e);
    e = ev(3); e.standupDone = 1; b3rPrisonerStep(p, d, &e);
    e = ev(4); e.inSight = 1; b3rPrisonerStep(p, d, &e);
    e = ev(t); e.inSight = 1; e.ringComplete = 1; e.bondAway = away; b3rPrisonerStep(p, d, &e);
}
int main(void) {
    static const char *const dn[4] = { "Agent", "Secret Agent", "00 Agent", "007" };
    B3Prisoner p; B3PEvents e;
    /* Agent: stays locked, the cell does not open, no consequences */
    b3rPrisonerReset(&p, 0);
    for (int t = 1; t < 50; t++) { e = ev(t); e.cellOpened = 1; e.alarmRising = t == 10; e.alarmRunning = t >= 10; e.inSight = 1; b3rPrisonerStep(&p, 0, &e); }
    CHECK(p.state == B3P_LOCKED && !p.o7failed && !p.squadArmed, "Agent: locked, no O7");
    CHECK(!b3rPrisonerFreeable(0) && b3rPrisonerFreeable(1) && b3rPrisonerFreeable(2) && b3rPrisonerFreeable(3), "O7 from Secret Agent up");
    printf("rescue: Agent: prisoner %s (cell, invincible in the game), O7 off\n", b3rPrisonerStateName(p.state));
    for (int d = 1; d <= 3; d++) {
        int w = b3rRescueWindowTicks(d), t, ex = -1;
        /* 1) Bond away: the ring holds him for 10 min, no window, no execution */
        toKneel(&p, d, 100, 1);
        CHECK(p.state == B3P_KNEEL && !p.windowArmed, "kneel, window waits for Bond");
        for (t = 101; t < 100 + 600 * B3R_TICKS; t++) { e = ev(t); e.bondAway = 1; b3rPrisonerStep(&p, d, &e); if (p.state != B3P_KNEEL) break; }
        CHECK(p.state == B3P_KNEEL && !p.windowArmed, "10 min away: still kneeling (no 20 s limit)");
        /* Bond arrives at tick t0: executed exactly w ticks later */
        int t0 = t;
        for (; t < t0 + 4 * w + 10; t++) { e = ev(t); b3rPrisonerStep(&p, d, &e); if (p.state == B3P_EXECUTED) { ex = t; break; } }
        CHECK(ex == t0 + w, "window starts when Bond arrives");
        printf("rescue: %-12s window %2d ticks (%.1f s): Bond away 10 min -> still kneeling; arrives tick %d -> executed tick %d\n", dn[d], w, b3rRescueWindowSec(d), t0, ex);
        /* 2) Bond present at the ring: immediate window (v27 behaviour) */
        toKneel(&p, d, 100, 0);
        CHECK(p.windowArmed && p.windowEnd == 100 + w, "present at ring complete: window at once");
        /* 3) Bond leaves after it started: the window runs on */
        e = ev(101); e.bondAway = 1; b3rPrisonerStep(&p, d, &e);
        for (t = 102; t <= 100 + w && p.state == B3P_KNEEL; t++) { e = ev(t); e.bondAway = 1; b3rPrisonerStep(&p, d, &e); }
        CHECK(p.state == B3P_EXECUTED, "a started window runs on when Bond leaves");
        /* 4) a kill (Bond shot from cover, not seen) arms / restarts it; all 4 down -> stand up, escape */
        toKneel(&p, d, 100, 1);
        e = ev(150); e.bondAway = 1; e.guardKilled = 1; e.guardsLeft = 3; b3rPrisonerStep(&p, d, &e);
        CHECK(p.windowArmed && p.windowEnd == 150 + w, "a kill arms the window");
        e = ev(150 + w - 1); e.bondAway = 1; e.guardKilled = 1; e.guardsLeft = 2; b3rPrisonerStep(&p, d, &e);
        CHECK(p.windowEnd == 150 + 2 * w - 1, "each kill restarts it");
        e = ev(150 + w); e.guardsLeft = 0; b3rPrisonerStep(&p, d, &e);
        CHECK(p.state == B3P_STANDUP && !p.o7failed, "all 4 down: he stands up");
        /* 5) the sighting itself raises no siren: SURROUND without alarm inputs, no squad */
        toKneel(&p, d, 100, 1);
        CHECK(!p.squadArmed && !p.o7failed, "sighting: surround only, no alarm / squad");
    }
    printf("rescue: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
