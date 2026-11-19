/* v28 item 3, updated to NPC plan v8 (designer ef70147): B1_sniper became B1_maptable (a normal guard at the map
 * table), O2_gallery is a rifle gallery guard (Rudi: no sniper in the bunker). No sniper, no cone in Bunker 3. */
#include <stdio.h>
extern int strcmp(const char *, const char *);
#include "port_bunker3_npc.h"
#include "bondconstants.h"
static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { fails++; printf("FAIL: %s\n", m); } } while (0)
int main(void) {
    const B3NpcRow *b1 = 0, *o2 = 0, *old = 0;
    for (int i = 0; i < g_b3NpcNRows; i++) {
        if (!strcmp(g_b3NpcRows[i].pad, "B1_maptable")) b1 = &g_b3NpcRows[i];
        if (!strcmp(g_b3NpcRows[i].pad, "O2_gallery")) o2 = &g_b3NpcRows[i];
        if (!strcmp(g_b3NpcRows[i].pad, "B1_sniper")) old = &g_b3NpcRows[i];
    }
    CHECK(b1 && o2, "rows B1_maptable and O2_gallery");
    CHECK(!old, "no B1_sniper row any more (pad renamed by ef70147)");
    if (!b1 || !o2) return 1;
    CHECK(b1->type == B3N_STD && b1->beh == B3N_POST && b3nLiveType(b1) == B3N_STD && b3nLiveBeh(b1) == B3N_POST, "B1_maptable: standard guard, post");
    CHECK(b3nType(b3nLiveType(b1))->item == ITEM_AK47 && b3nLiveCost(b1) == 3, "B1_maptable: AK47, 3 props");
    CHECK(o2->type == B3N_STD && o2->beh == B3N_POST && b3nLiveType(o2) == B3N_STD, "O2_gallery: standard rifle guard, post (007)");
    printf("sniper: B1_maptable STD/POST (AK47, 3 props); O2_gallery STD/POST; no sniper in Bunker 3\n");
    static const char *const dn[4] = { "Agent", "Secret Agent", "00 Agent", "007" };
    for (int d = 0; d < 4; d++) {
        B3NpcCount a, b; b3nCount(d, &a); b3nCountLive(d, &b);
        printf("sniper: %-12s plan %3d props, live %3d props; live SNP %d STD %d (figures %d = %d)\n", dn[d], a.props, b.props, b.byType[B3N_SNP], b.byType[B3N_STD], b.figures, a.figures);
        CHECK(b.props == a.props, "live props = plan props (nothing converted at runtime any more)");
        CHECK(b.byType[B3N_SNP] == 0 && a.byType[B3N_SNP] == 0, "no snipers on any difficulty");
        CHECK(b.figures == a.figures, "figures unchanged");
    }
    CHECK(b3nConeVision(100, 0, 0, 10) == 200 && b3nConeVision(100, 0, 10, 0) == 100, "b3nConeVision generic (x2 ahead, x1 aside)");
    printf("sniper: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
