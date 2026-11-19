/* v27.2 copy of the v27.1 harness (sniper base vision 100): port_bunker3_npc.c (rows, types, counts, squad types, facing, side by side, sit). */
#include <stdio.h>
extern float fabsf(float); extern float sqrtf(float); extern float cosf(float);
#include "port_bunker3_npc.h"
#include "port_bunker3_rules.h"
#include "bondconstants.h"
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
int main(void) {
    static const int fig[4] = { 20, 34, 48, 69 }, props[4] = { 50, 90, 123, 174 };
    static const char *dn[4] = { "Agent", "Secret Agent", "00 Agent", "007" };
    for (int d = 0; d < 4; d++) {
        B3NpcCount c; b3nCount(d, &c);
        printf("npc: %-12s %2d figures (%2d fighters, %d civilians, + prisoner), %3d props; STD %d MAN %d ELI %d OFF %d HVY %d SNP %d BOS %d ZIV %d\n",
               dn[d], c.figures, c.fighters, c.civilians, c.props, c.byType[0], c.byType[1], c.byType[2], c.byType[3], c.byType[4], c.byType[5], c.byType[6], c.byType[7]);
        CHECK(c.figures == fig[d], "%s figures %d != plan %d", dn[d], c.figures, fig[d]);
        CHECK(c.props == props[d], "%s props %d != plan %d", dn[d], c.props, props[d]);
        CHECK(c.byType[B3N_BOS] == 1, "one commandant");
    }
    /* types: plan v2 2.1 */
    const B3NpcType *t;
    t = b3nType(B3N_STD); CHECK(t->body == BODY_Arctic_Commando && t->weaponProp == PROP_CHRKALASH && t->hat == PROP_HATFURRYBLACK && t->cost == 3, "STD");
    t = b3nType(B3N_MAN); CHECK(t->body == BODY_Russian_Infantry && t->item == ITEM_TT33 && t->hat < 0 && t->accuracy == -20 && t->cost == 2, "MAN");
    t = b3nType(B3N_ELI); CHECK(t->body == BODY_Siberian_Special_Forces && t->item == ITEM_MP5KSIL && t->health == 6.0f && t->grenade == 0x33 && t->grenade007 == 0x55 && t->cost == 2, "ELI");
    t = b3nType(B3N_OFF); CHECK(t->body == BODY_Russian_Commandant && t->hat == PROP_HATPEAKED && t->vest == 2.0f && t->speed == 50, "OFF");
    t = b3nType(B3N_HVY); CHECK(t->body == BODY_Siberian_Guard_2 && t->item == ITEM_FNP90 && t->hat == PROP_HATHELMET && t->vest == 8.0f, "HVY");
    t = b3nType(B3N_SNP); CHECK(t->item == ITEM_SNIPERRIFLE && t->accuracy == 50 && t->vision == 100 && t->cost == 2, "SNP (v27.2: base vision, x2 in the cone)");
    t = b3nType(B3N_BOS); CHECK(t->body == BODY_Siberian_Guard_1_Mishkin && t->head == BODY_Male_Graeme && t->grenade == 0x80 && t->vest == 8.0f, "BOS");
    t = b3nType(B3N_ZIV); CHECK(t->civilian && t->weaponProp < 0 && t->cost == 1, "ZIV");
    /* rows: civilians are the ZIV rows (technicians + civilians), the bunk rows the odd K1 bunks */
    int nciv = 0, nbunk = 0, nsit = 0, nalarm = 0;
    for (int i = 0; i < g_b3NpcNRows; i++) {
        const B3NpcRow *r = &g_b3NpcRows[i];
        if (r->type == B3N_ZIV) { nciv++; CHECK(r->beh == B3N_CIV || r->beh == B3N_FLEE, "%s civilian behaviour", r->pad); }
        if (r->beh == B3N_BUNK) { nbunk++; CHECK(r->alt != 0, "%s bunk fallback", r->pad); }
        if (r->beh == B3N_SIT) nsit++;
        if (r->alarm) { nalarm++; CHECK(r->alarm >= 1 && r->alarm <= 10, "%s alarm id", r->pad); }
        if (r->beh == B3N_PATROL) CHECK(r->nroute >= 2 && r->nroute <= B3N_MAXROUTE && (r->stopAt < 0 || r->stopAt < r->nroute), "%s route", r->pad);
    }
    printf("npc: rows %d: civilians %d (death fails the mission), sitters %d, bunk sleepers %d (fallback stand), alarm raisers %d\n", g_b3NpcNRows, nciv, nsit, nbunk, nalarm);
    CHECK(nbunk == 3 && nsit == 6 && nalarm == 8, "behaviour counts");
    /* alarm squad types (plan v3 4.2): SA 2 std, 00 + 1 Spetsnaz, 007 2 std + 2 Spetsnaz */
    CHECK(b3nSquadType(0) == B3N_STD && b3nSquadType(1) == B3N_STD && b3nSquadType(2) == B3N_ELI && b3nSquadType(3) == B3N_ELI, "squad types");
    CHECK(b3nSquadProps(0) == 0 && b3nSquadProps(1) == 6 && b3nSquadProps(2) == 8 && b3nSquadProps(3) == 10, "squad props %d %d %d %d", b3nSquadProps(0), b3nSquadProps(1), b3nSquadProps(2), b3nSquadProps(3));
    printf("npc: alarm squad props SA %d, 00 %d, 007 %d (spawned without hats: real cost <= this)\n", b3nSquadProps(1), b3nSquadProps(2), b3nSquadProps(3));
    /* v27.1: the full 007 squad, as squadTick drives it: 4 figures on T4_spawn 2 s apart, types per plan */
    { B3Squad q; int got[4] = { -1, -1, -1, -1 }, k, n = 0;
      b3rSquadArm(&q, 3, 1000);
      for (int now = 1000; now < 1000 + 30 * 60; now++) if ((k = b3rSquadDue(&q, now)) >= 0) { got[k] = now - 1000; b3rSquadSpawned(&q, now); n++; }
      CHECK(n == 4 && got[0] == 0 && got[1] == 120 && got[2] == 240 && got[3] == 360, "007 squad spawn ticks %d %d %d %d", got[0], got[1], got[2], got[3]);
      printf("npc: 007 alarm squad: %d figures on T4_spawn at +%d +%d +%d +%d ticks (2 s apart) -> Z1_alarm%d/%d/%d/%d as %s/%s/%s/%s\n", n, got[0], got[1], got[2], got[3],
             b3rSquadAlarmPad(0), b3rSquadAlarmPad(1), b3rSquadAlarmPad(2), b3rSquadAlarmPad(3),
             b3nType(b3nSquadType(0))->name, b3nType(b3nSquadType(1))->name, b3nType(b3nSquadType(2))->name, b3nType(b3nSquadType(3))->name); }
    /* U5a_hub stop: away from U5a_T23 (-325,-420,990) at the hub (-340,-420,313): yaw = -z */
    { f32 hub[3] = { -340, -420, 313 }, t23[3] = { -325, -420, 990 }; f32 y = b3nFaceYaw(hub, t23, 1);
      CHECK(cosf(y) < -0.99f, "U5a faces away (yaw %.2f)", y); printf("npc: U5a_hub stop yaw %.1f deg (T23 at +z)\n", y * 57.2958f); }
    /* pincer: perpendicular, 40 apart, centred */
    { f32 at[3] = { -325, -420, 975 }, pv[3] = { -175, -420, 990 }, nx[3] = { -325, -420, 60 }, o[2][3];
      b3nSideBySide(at, pv, nx, 40.0f, o);
      f32 dx = o[0][0] - o[1][0], dz = o[0][2] - o[1][2], rx = nx[0] - pv[0], rz = nx[2] - pv[2];
      CHECK(fabsf(sqrtf(dx * dx + dz * dz) - 40.0f) < 0.01f && fabsf(dx * rx + dz * rz) / (40.0f * sqrtf(rx * rx + rz * rz)) < 1e-4f && fabsf((o[0][0] + o[1][0]) * 0.5f - at[0]) < 0.01f, "side by side");
      printf("npc: pincer side by side at O7_route22: (%.1f %.1f) (%.1f %.1f)\n", o[0][0], o[0][2], o[1][0], o[1][2]); }
    /* sit: W1_seat2 p (-1700,117,778) look (0,0,-1): floor 93, yaw 180 */
    { f32 p[3] = { -1700, 117, 778 }, l[3] = { 0, 0, -1 }, f[3], y; b3nSitPlace(p, l, 24.0f, f, &y);
      CHECK(f[0] == -1700 && f[1] == 93 && f[2] == 778 && fabsf(fabsf(y) - 3.14159f) < 0.01f, "sit place");
      printf("npc: sit W1_seat2: chr floor (%.0f %.0f %.0f), yaw %.0f deg; seat %.1f cm\n", f[0], f[1], f[2], y * 57.2958f, 24.0f / 53.93f * 100.0f); }
    printf("npc harness: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
