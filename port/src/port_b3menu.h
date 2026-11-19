/* v27.4 Bunker 3 Mission Select tile (engine-free part, see front.c).
 *
 * The 5 x 4 grid is the walletbond model (Switches 0x13 frames / strips, 0x15 the 20 photo
 * tiles), seen by frontSetupMenuBackground's camera: 0.25 scale, 712.5 units away, FOV 60 on
 * 440 x 330, so a model point (x, y) lands at screen (220 + K x, Y0 - K y) for every folder.
 * The stock grid has no room for a fifth row (row 4's frames end at 295 px, the paper starts
 * at 308, the screen at 330), so with the Bunker 3 tile shown the rows move up: pitch 690 ->
 * 560 units (69.2 -> 56.2 px). Tiles, frames and names keep their size; only the brown
 * strips between the rows get shorter (197 -> 67 units, strip / line / strip scaled alike);
 * row 0 and the top bar stay. The fifth row (Bunker 3 in column 1) and the strip above it are
 * drawn 2D in the same colours; the stock bottom strip and the paper move down below it.
 * Bunker 2 locked = no tile = the stock layout untouched. */
#ifndef PORT_B3MENU_H
#define PORT_B3MENU_H
#include <ultra64.h>

#define B3M_K        0.100277f   /* px per model unit: 165 * sqrt(3) * 0.25 / 712.5 */
#define B3M_X0       220.0f
#define B3M_Y0       241.21f     /* 165 + 165 * sqrt(3) * 190 / 712.5 (camera 190 above) */
#define B3M_PITCH    690         /* stock row pitch (model units) */
#define B3M_NPITCH   560         /* five-row pitch */
#define B3M_SHIFT    (B3M_PITCH - B3M_NPITCH)
#define B3M_FT0      2023        /* row 0 frame top; frame = tile + 26 top, + 42 bottom, 28 sides */
#define B3M_FRAMEH   493
#define B3M_GAP      197         /* stock strip / line / strip between two rows' frames */
#define B3M_NGAP     (B3M_NPITCH - B3M_FRAMEH)   /* 67 */
#define B3M_FB3      (B3M_FT0 - 3 * B3M_PITCH - B3M_FRAMEH)          /* -540 row 3 frame bottom */
#define B3M_BOTTOM_SHIFT (-(B3M_NGAP + B3M_FRAMEH) + 3 * B3M_SHIFT)  /* -170: bottom strip, paper */
#define B3M_STRIP_R  106         /* vertex colour of the brown strips (106, 102, 83) */
#define B3M_TILE_X0  (-1793)     /* column 0 tile left / right / grid edges */
#define B3M_TILE_X1  (-1127)
#define B3M_GRID_X0  (-1821)
#define B3M_GRID_X1  1679
#define B3M_TILE_H   425

/* the frame / strip node's y for a stock vertex (r = its red: 106 strips, 27 frames) */
s32 b3mFrameY(s32 y, s32 r, s32 rows5);
/* the photo tile of stock mission `mission` (0..19): its y shift */
s32 b3mTileShift(s32 mission, s32 rows5);
/* screen y / x of a model y / x */
f32 b3mScreenY(f32 my);
f32 b3mScreenX(f32 mx);
/* cursor row y (the cursor / name table), r 0..4 (row 4 only with rows5) */
s32 b3mRowY(s32 r, s32 rows5, const s32 *stock);
/* model y of row r's tile centre / frame top in the five-row layout */
f32 b3mTileCentreY(s32 r, s32 rows5);
/* Mission Select highlight (the stock interface_menu07_missionsel walk, moved here unchanged,
 * plus the fifth row): returns the mission (row * 5 + column) or -1; *b3 = 1 on the Bunker 3
 * tile (rows5 and the cursor below the middle of rows 4 and 5, any column snaps to it).
 * s1b1: rows5 is a mask (bit 0 Bunker 3 in slot 1, bit 1 SurBunk in slot 2); with
 * both, columns 2-5 snap to slot 2 (*b3 = 2). */
typedef s32 (*B3mUnlocked)(s32 level);
s32 b3mPick(f32 h, f32 v, const s32 *xt, const s32 *yt, s32 rows5, B3mUnlocked unlocked, s32 *b3);
#endif
