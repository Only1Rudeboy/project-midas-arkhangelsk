/* v27.4 Bunker 3 Mission Select tile, engine-free part (port_b3menu.h). */
#include "port_b3menu.h"

s32 b3mFrameY(s32 y, s32 r, s32 rows5)
{
    s32 row;
    if (!rows5 || y >= B3M_FT0) return y;                       /* top bar, row 0 top edge */
    if (y < B3M_FB3 || (y == B3M_FB3 && r == B3M_STRIP_R))      /* bottom strip, line, paper */
        return y + B3M_BOTTOM_SHIFT;
    for (row = 0; row < 4; row++) {
        s32 ft = B3M_FT0 - row * B3M_PITCH, fb = ft - B3M_FRAMEH;
        if (y <= ft && y >= fb) return y + row * B3M_SHIFT;     /* a row's frames: rigid */
        if (row < 3 && y < fb && y > fb - B3M_GAP) {           /* the strips below it: scaled */
            s32 nfb = fb + row * B3M_SHIFT;
            return nfb - ((fb - y) * B3M_NGAP + B3M_GAP / 2) / B3M_GAP;
        }
    }
    return y;
}
s32 b3mTileShift(s32 mission, s32 rows5) { return rows5 ? (mission / 5) * B3M_SHIFT : 0; }
f32 b3mScreenY(f32 my) { return B3M_Y0 - B3M_K * my; }
f32 b3mScreenX(f32 mx) { return B3M_X0 + B3M_K * mx; }
f32 b3mTileCentreY(s32 r, s32 rows5)
{
    f32 c = (f32)(B3M_FT0 - 26) - B3M_TILE_H * 0.5f;           /* row 0: 1784.5 */
    return c - r * (f32)(rows5 ? B3M_NPITCH : B3M_PITCH);
}
s32 b3mRowY(s32 r, s32 rows5, const s32 *stock)
{
    if (!rows5) return stock[r];
    { f32 y = b3mScreenY(b3mTileCentreY(r, 1)); return (s32)(y + 0.5f); }
}
s32 b3mPick(f32 h, f32 v, const s32 *xt, const s32 *yt, s32 rows5, B3mUnlocked unlocked, s32 *b3)
{
    s32 col, row, c;
    *b3 = 0;
    if (rows5 && v >= (yt[3] + yt[4]) * 0.5f)
    {   /* rows5: bit 0 slot 1 (Bunker 3), bit 1 slot 2 (s1b1 SurBunk), bit 2 slot 3 (Arkhangelsk): the shown slot
         * nearest to the cursor's column (masks 1 / 2 / 3 pick exactly as before) */
        s32 k, best = 0, bd = 99;
        for (col = 0; col < 4 && !((xt[col] + xt[col + 1]) * 0.5f > h); col++) {}
        for (k = 0; k < 3; k++)
            if (rows5 & (1 << k)) { s32 d = col > k ? col - k : k - col; if (d < bd) { bd = d; best = k + 1; } }
        *b3 = best;
        return -1;
    }
    /* stock (front.c interface_menu07_missionsel) from here */
    for (col = 0; col < 4 && !((xt[col] + xt[col + 1]) * 0.5f > h); col++) {}
    for (row = 0; row < 3 && !((yt[row] + yt[row + 1]) * 0.5f > v); row++) {}
    for (; row > 0; row--) {
        for (c = 0; c < 5; c++) if (unlocked(row * 5 + c) >= 0) break;
        if (c < 5) break;
    }
    for (; col >= 0; col--) if (unlocked(row * 5 + col) >= 0) break;
    if (col < 0) for (col = 0; col < 5; col++) if (unlocked(row * 5 + col) >= 0) break;
    return row * 5 + col;
}
