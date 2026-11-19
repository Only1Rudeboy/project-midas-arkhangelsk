/* v27.3 harness (NPC bot additions to the G6 radio call):
 *  1) heavy guards (G1_mg1, G1_mg2, every heavy) HOLD on a radio call: stock post list at their
 *     MG; the call never overrides the 0.5 s room-border return (b3nHeavyStep);
 *  2) the radio call is no alarm for the prisoner or O3/O7 (b3nAlarmInputs): he dies only when a
 *     guard sees him (surround, window, execution) or the siren runs during the escape. */
#include <stdio.h>
#include "port_bunker3_npc.h"
#include "port_bunker3_rules.h"
extern int strcmp(const char *, const char *);
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void testHeavyHold(void) {
    int heavyG = 0, hold = 0, none = 0, alert = 0;
    for (int i = 0; i < g_b3NpcNRows; i++) {
        const B3NpcRow *r = &g_b3NpcRows[i];
        int rs = b3nRadioResponse(r);
        if (r->type == B3N_HVY) CHECK(rs == B3N_RADIO_HOLD, "%s heavy holds", r->pad);
        if (r->type == B3N_HVY && r->room[0] == 'G') { heavyG++; printf("radio: %s (%s, heavy, from d%d) -> HOLD at its MG\n", r->pad, r->room, r->minDiff); }
        if (b3nType(r->type)->civilian) CHECK(rs == B3N_RADIO_NONE, "%s civilian not called", r->pad);
        if (r->room[0] == 'G' && strcmp(r->pad, B3N_RADIO_PAD)) { hold += rs == B3N_RADIO_HOLD; none += rs == B3N_RADIO_NONE; alert += rs == B3N_RADIO_ALERT; }
    }
    CHECK(heavyG == 2, "G-wing heavies %d (G1_mg1, G1_mg2)", heavyG);
    printf("radio: G wing (007): %d alerted, %d heavy hold, %d civilians not called\n", alert, hold, none);
    /* the call does not override the 0.5 s return: out of the room, call in the middle, back at 30 ticks */
    for (int when = 0; when < B3N_LEASH_TICKS; when += 7) {
        B3NHeavy h = { 0 }; int back = -1;
        for (int t = 0; t < 60 && back < 0; t++) if (b3nHeavyStep(&h, 111, 112, t == when, 1)) back = t;
        CHECK(back == B3N_LEASH_TICKS - 1 && h.alerted && h.returns == 1, "call at tick %d: back after %d ticks", when, back + 1);
    }
    /* inside its room the call changes nothing: never sent back, stays */
    { B3NHeavy h = { 0 }; int back = 0; for (int t = 0; t < 600; t++) back |= b3nHeavyStep(&h, 111, 111, t == 10, 1);
      CHECK(!back && h.alerted && h.outT == 0, "in its room: holds"); }
    /* a call while already outside does not reset the count (outT) */
    { B3NHeavy h = { 0 }; for (int t = 0; t < 20; t++) b3nHeavyStep(&h, 111, 112, 0, 1);
      int o = h.outT; b3nHeavyStep(&h, 111, 112, 1, 1); CHECK(h.outT == o + 1, "call keeps the count %d -> %d", o, h.outT); }
    printf("heavy: radio call at any tick of the 0.5 s: back to the MG after exactly %d ticks; inside its room it never moves on the call\n", B3N_LEASH_TICKS);
}
static B3PEvents ev(int now) { B3PEvents e = { 0 }; e.now = now; e.guardsLeft = 4; return e; }
static void testRadioNoAlarm(void) {
    for (int d = 1; d < 4; d++) {
        B3Prisoner p; B3PEvents e; B3ObjInput oi = { 0 };
        /* before the cell opens: a radio call arms no squad */
        b3rPrisonerReset(&p, d); e = ev(1); b3rPrisonerStep(&p, d, &e);
        e = ev(2); b3nAlarmInputs(0, 0, 0, 1, &e, &oi);
        CHECK(b3rPrisonerStep(&p, d, &e) == B3P_LOCKED && !p.squadArmed && !p.o7failed && !oi.alarmEver, "d%d: radio before opening: no squad, O3 kept", d);
        /* escaping: the radio call alone changes nothing (whole call + 30 s of alerted guards) */
        b3rPrisonerReset(&p, d); p.state = B3P_ESCAPING;
        int worst = B3P_ESCAPING;
        for (int t = 10; t < 10 + 1800; t++) { e = ev(t); b3nAlarmInputs(0, 0, 0, 1, &e, &oi); int s = b3rPrisonerStep(&p, d, &e); if (s != B3P_ESCAPING) worst = s; }
        CHECK(worst == B3P_ESCAPING && !p.o7failed && !oi.alarmEver, "d%d: radio during the escape: still escaping, O7/O3 not failed", d);
        CHECK(b3rObjStatus(2, d, &oi) != 2, "d%d: O3 not failed by the radio call", d);
        /* seen by a guard: surround (not executed on the spot) */
        e = ev(2000); b3nAlarmInputs(0, 0, 0, 1, &e, &oi); e.inSight = 1;
        CHECK(b3rPrisonerStep(&p, d, &e) == B3P_SURROUND && !p.o7failed, "d%d: seen -> surround", d);
        /* the siren during the escape kills him */
        b3rPrisonerReset(&p, d); p.state = B3P_ESCAPING;
        e = ev(3000); b3nAlarmInputs(1, 1, 1, 1, &e, &oi);
        CHECK(b3rPrisonerStep(&p, d, &e) == B3P_DEAD && p.o7failed && p.why == B3_WHY_ALARM_ESCAPE && oi.alarmEver, "d%d: siren -> dead", d);
        CHECK(b3rObjStatus(2, d, &oi) == 2 || d < 3, "d%d: siren fails O3 (007 objective)", d);
        printf("prisoner d%d: radio call -> no alarm (locked: no squad; escaping: still escaping, O3/O7 intact); seen -> surround; siren -> dead (alarm during the escape)\n", d);
    }
}
int main(void) {
    testHeavyHold(); testRadioNoAlarm();
    printf("v27.3 harness: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
