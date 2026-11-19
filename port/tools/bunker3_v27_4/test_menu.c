/* v27.4 Mission Select harness (engine-free, port_b3menu.c with the walletbond geometry of
 * Model.c): projection vs the cursor tables, stock layout untouched while Bunker 2 is locked,
 * the five-row layout (frames rigid, tiles / frames / names same size, strips continuous,
 * fifth row and its name on screen, the cursor reaches it), the stock highlight walk moved
 * into b3mPick unchanged, navigation down / up to the Bunker 3 tile, locked = hidden. */
#include <stdio.h>
#include "port_b3menu.h"
#include "menu_tbl.h"
extern float fabsf(float);
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static unsigned mask;   /* unlocked missions (bit = mission 0..19) */
static s32 unl(s32 lv) { return lv >= 0 && lv < 20 && ((mask >> lv) & 1) ? 0 : -1; }
/* verbatim copy of the stock walk of interface_menu07_missionsel (front.c, TARGET_N64 branch) */
static s32 stockPick(f32 h, f32 v, const s32 *xt, const s32 *yt) {
    s32 var_s4, var_s2, var_s1;
    for (var_s4 = 0; var_s4 < 5; ) { if (var_s4 < 4) { if (!((xt[var_s4] + xt[var_s4 + 1]) * 0.5f > h)) { var_s4++; continue; } } break; }
    for (var_s2 = 0; var_s2 < 4; ) { if (var_s2 < 3) { if (!((yt[var_s2] + yt[var_s2 + 1]) * 0.5f > v)) { var_s2++; continue; } } break; }
    for (; var_s2 > 0; var_s2--) { for (var_s1 = 0; var_s1 < 5; var_s1++) if (unl((var_s2 * 5) + var_s1) >= 0) break; if (var_s1 < 5) break; }
    for (; var_s4 >= 0; var_s4--) if (unl((var_s2 * 5) + var_s4) >= 0) break;
    if (var_s4 < 0) for (var_s4 = 0; var_s4 < 5; var_s4++) if (unl((var_s2 * 5) + var_s4) >= 0) break;
    return (var_s2 * 5) + var_s4;
}
int main(void) {
    s32 xt[5], yt[4], y5[5], i, r, t, b3;
    for (i = 0; i < 5; i++) xt[i] = kXt[i];
    for (i = 0; i < 4; i++) yt[i] = kYt[0][i];
    /* 1 projection: stock tile centres on the cursor tables */
    for (t = 0; t < 20; t++) {
        f32 cx = 0, cy = 0;
        for (i = 0; i < 4; i++) { cx += kTile[t * 4 + i][0] * 0.25f; cy += kTile[t * 4 + i][1] * 0.25f; }
        CHECK(fabsf(b3mScreenX(cx) - xt[t % 5]) < 1.6f && fabsf(b3mScreenY(cy) - yt[t / 5]) < 1.6f && fabsf(b3mScreenY(cy) - kYt[1][t / 5]) < 1.6f,   /* Rare's hand-set tables: <= 1.5 px off */
              "tile %d centre (%.1f %.1f) vs cursor (%d %d)", t, b3mScreenX(cx), b3mScreenY(cy), xt[t % 5], yt[t / 5]);
        CHECK(fabsf(cy - b3mTileCentreY(t / 5, 0)) < 0.01f, "tile %d centre y model", t);
    }
    printf("projection: 20 stock tile centres = cursor tables within 1.5 px (Rare rounded them by hand) (x = 220 + %.6f mx, y = %.2f - %.6f my)\n", B3M_K, B3M_Y0, B3M_K);
    /* 2 rows5 off (Bunker 2 locked): stock untouched */
    for (i = 0; i < NFRAME; i++) CHECK(b3mFrameY(kFrame[i][1], kFrame[i][3], 0) == kFrame[i][1], "stock frame vertex %d", i);
    for (t = 0; t < 20; t++) CHECK(b3mTileShift(t, 0) == 0, "stock tile shift");
    for (r = 0; r < 4; r++) CHECK(b3mRowY(r, 0, yt) == yt[r], "stock row y");
    {   s32 diff = 0, n = 0; unsigned masks[] = { 1u, 0x1Fu, 0x1FFu, 0xFFFFFu, 0x8421u, 0x100u, 0xF0F0Fu };
        for (unsigned m = 0; m < sizeof masks / sizeof masks[0]; m++) { mask = masks[m];
            for (f32 v = 20; v <= 310; v += 1) for (f32 h = 20; h <= 420; h += 2) { s32 a = b3mPick(h, v, xt, yt, 0, unl, &b3), s = stockPick(h, v, xt, yt); diff += a != s || b3; n++; } }
        CHECK(diff == 0, "b3mPick(rows5 0) == stock walk (%d of %d differ)", diff, n);
        printf("stock walk: b3mPick with Bunker 2 locked = the stock walk on %d cursor positions x unlock masks, Bunker 3 never highlighted\n", n); }
    /* 3 five rows */
    for (r = 0; r < 5; r++) y5[r] = b3mRowY(r, 1, yt);
    printf("five rows: cursor / name y %d %d %d %d %d (stock %d %d %d %d), pitch %.1f px (stock %.1f)\n", y5[0], y5[1], y5[2], y5[3], y5[4],
           yt[0], yt[1], yt[2], yt[3], B3M_K * B3M_NPITCH, B3M_K * B3M_PITCH);
    CHECK(y5[0] == yt[0], "row 1 stays");
    for (t = 0; t < 20; t++) {
        f32 ymax = -1e9f, ymin = 1e9f, cy = 0;
        for (i = 0; i < 4; i++) { f32 y = kTile[t * 4 + i][1] + b3mTileShift(t, 1); if (y > ymax) ymax = y; if (y < ymin) ymin = y; cy += y * 0.25f; }
        CHECK(ymax - ymin == B3M_TILE_H, "tile %d height", t);
        CHECK(fabsf(b3mScreenY(cy) - y5[t / 5]) < 0.6f, "tile %d on its five-row cursor y", t);
    }
    {   s32 rigid = 1, mono = 1, gapc = 0;
        for (i = 0; i < NFRAME; i++) for (s32 j = 0; j < NFRAME; j++) {
            s32 a = kFrame[i][1], b = kFrame[j][1];
            if (a > b && b3mFrameY(a, kFrame[i][3], 1) < b3mFrameY(b, kFrame[j][3], 1)) mono = 0; }
        for (r = 0; r < 4; r++) { s32 ft = B3M_FT0 - r * B3M_PITCH;
            for (i = 0; i < NFRAME; i++) if (kFrame[i][3] == 27 && kFrame[i][1] <= ft && kFrame[i][1] >= ft - B3M_FRAMEH)
                rigid &= b3mFrameY(kFrame[i][1], 27, 1) == kFrame[i][1] + r * B3M_SHIFT; }
        for (r = 0; r < 3; r++) { s32 fb = B3M_FT0 - r * B3M_PITCH - B3M_FRAMEH;
            gapc += b3mFrameY(fb - B3M_GAP, B3M_STRIP_R, 1) == b3mFrameY(fb - B3M_GAP, 27, 1) && b3mFrameY(fb, B3M_STRIP_R, 1) == b3mFrameY(fb, 27, 1); }
        CHECK(mono, "frame node keeps its order (no fold)");
        CHECK(rigid, "frames rigid per row");
        CHECK(gapc == 3, "strips continuous at both ends");
        printf("frames: %d vertices; each row's frames move %d units x row (rigid), strips 197 -> %d units, order kept\n", NFRAME, B3M_SHIFT, B3M_NGAP);
    }
    {   f32 fb3 = B3M_FT0 - 3 * B3M_NPITCH - B3M_FRAMEH, ft4 = fb3 - B3M_NGAP, fb4 = ft4 - B3M_FRAMEH;
        f32 bot = b3mFrameY(-670, 183, 1), stripTop = b3mFrameY(B3M_FB3, B3M_STRIP_R, 1), f3 = b3mFrameY(B3M_FB3, 27, 1);
        CHECK(f3 == fb3, "row 4 frame bottom = 2D strip top");
        CHECK(stripTop == fb4, "bottom strip right under the fifth row");
        CHECK(b3mScreenY(bot) <= 330.0f - 3.0f, "grid ends on screen");
        CHECK(y5[4] + 0x1D <= 330 - 3, "fifth row name on screen");
        CHECK(y5[4] <= 330 - 20, "cursor reaches the fifth row (max 310)");
        for (r = 0; r < 4; r++) { f32 nb = y5[r] + 0x1D, nft = b3mScreenY(B3M_FT0 - (r + 1) * B3M_NPITCH); CHECK(nft - nb >= 2.0f, "row %d name clear of the next frames (%.1f)", r, nft - nb); }
        f32 tx0 = b3mScreenX(B3M_TILE_X0), tx1 = b3mScreenX(B3M_TILE_X1), ty0 = b3mScreenY(b3mTileCentreY(4, 1) + B3M_TILE_H * 0.5f), ty1 = b3mScreenY(b3mTileCentreY(4, 1) - B3M_TILE_H * 0.5f);
        printf("Bunker 3 tile: x %.1f..%.1f, y %.1f..%.1f (%.1f x %.1f px, = stock tiles), centre (%.1f, %.1f); frame y %.1f..%.1f; name x %d, bottom %d; grid ends %.1f of 330\n",
               tx0, tx1, ty0, ty1, tx1 - tx0, ty1 - ty0, (tx0 + tx1) * 0.5f, (ty0 + ty1) * 0.5f, b3mScreenY(ft4), b3mScreenY(fb4), xt[0] - 0x1F, y5[4] + 0x1D, b3mScreenY(bot));
        printf("LAYOUT {\"rows\": [%d, %d, %d, %d, %d], \"stock\": [%d, %d, %d, %d], \"k\": %.6f, \"y0\": %.2f, \"pitch\": %d, \"npitch\": %d}\n",
               y5[0], y5[1], y5[2], y5[3], y5[4], yt[0], yt[1], yt[2], yt[3], B3M_K, B3M_Y0, B3M_PITCH, B3M_NPITCH);
    }
    /* 4 navigation (five rows; all 20 missions and Bunker 2 open) */
    {   s32 seq[400], n = 0, last = -2, cur, reached = 0, back = 0;
        mask = 0xFFFFFu;
        for (f32 v = (f32)y5[3]; v <= 310; v += 0.5f) { cur = b3mPick(xt[0], v, xt, y5, 1, unl, &b3); cur = b3 ? 100 : cur; if (cur != last && n < 400) seq[n++] = cur; last = cur; if (b3) reached = 1; }
        CHECK(n == 2 && seq[0] == 15 && seq[1] == 100 && reached, "down from row 4 column 1 (15) -> Bunker 3");
        for (f32 v = 310; v >= y5[3]; v -= 0.5f) { cur = b3mPick(xt[0], v, xt, y5, 1, unl, &b3); if (!b3 && cur == 15) { back = 1; break; } }
        CHECK(back, "up from Bunker 3 -> row 4 column 1 (15)");
        s32 snap = 1; for (i = 0; i < 5; i++) { b3mPick(xt[i], (f32)y5[4], xt, y5, 1, unl, &b3); snap &= b3; }
        CHECK(snap, "any column of row 5 snaps to the Bunker 3 tile");
        mask = 0x1FFu;   /* up to Bunker 2: rows 3 / 4 locked -> the walk snaps up, row 5 still Bunker 3 */
        cur = b3mPick(xt[2], (f32)y5[3], xt, y5, 1, unl, &b3);
        CHECK(!b3 && cur == 7, "locked rows snap up to the last open row (%d)", cur);
        b3mPick(xt[0], (f32)y5[4], xt, y5, 1, unl, &b3);
        CHECK(b3, "Bunker 3 with Bunker 2 open, rows 3 / 4 locked");
        mask = 0xFFu;    /* Bunker 2 locked: front.c keeps rows5 0 -> no tile, never highlighted */
        s32 any = 0; for (f32 v = 20; v <= 310; v += 1) { b3mPick(xt[0], v, xt, yt, unl(8) >= 0, unl, &b3); any |= b3; }
        CHECK(!any, "Bunker 2 locked: Bunker 3 hidden / never highlighted");
        printf("navigation: down from row 4 column 1 -> BUNKER 3 at v >= %.1f, up -> mission 15 (row 4, column 1) again; row 5 any column snaps; Bunker 2 locked -> hidden\n", (y5[3] + y5[4]) * 0.5f);
    }
    printf("menu harness: %d checks, %d fails\n", checks, fails);
    return fails != 0;
}
