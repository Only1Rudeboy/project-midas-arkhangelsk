/* port_b3check_core.h - Bunker 3 self-check (opt-in test mode), engine-free part.
 *
 * Everything here is pure C on plain arrays so the box tests (port/tools/b3check) run it
 * without the game. The game side is port_b3check.c. Nothing in this file is reachable
 * unless the self-check is switched on (--b3check / GE_B3CHECK=1). */
#ifndef PORT_B3CHECK_CORE_H
#define PORT_B3CHECK_CORE_H

#ifdef B3C_HOST_TEST
#include <stdint.h>
typedef int32_t s32;
typedef uint8_t u8;
typedef float f32;
#else
#include <ultra64.h>
#endif

/* ---------------------------------------------------------------- configuration */
#define B3C_MAX_STOPS   160
#define B3C_MAX_VIEWS   8
#define B3C_NAME_LEN    40

typedef struct {
    s32 enabled;        /* 1 = self-check run */
    s32 diffRow;        /* 0 Agent, 1 Secret Agent, 2 00 Agent, 3 007 (default) */
    s32 views;          /* screenshots per stop (1..8, default 3) */
    s32 shotMaxW;       /* PNG width cap in px (0 = native, default 1280) */
    s32 timeoutSec;     /* hard timeout for the whole run (default 900) */
    s32 visible;        /* 1 = guards can see Bond (default 0: invisible + invincible) */
    s32 walk;           /* 1 = walk test from every stop to a neighbour waypoint (default 1) */
    s32 introShots;     /* seconds between intro screenshots (0 = none, default 4) */
    char rooms[256];    /* optional comma list of room keys (order kept); empty = all rooms */
} B3cConfig;

/* defaults, then GE_B3CHECK* env values (getenv-style callback, may be NULL), then argv flags:
 *   --b3check            enable (difficulty 007)
 *   --b3check=<diff>     enable with difficulty agent|sa|00|007 (or 0..3)
 *   --b3check-views=N  --b3check-rooms=S3K,S1  --b3check-timeout=SEC  --b3check-visible
 *   --b3check-nowalk   --b3check-shotw=PX
 * env: GE_B3CHECK=1|<diff>, GE_B3CHECK_DIFF, GE_B3CHECK_VIEWS, GE_B3CHECK_ROOMS, GE_B3CHECK_TIMEOUT,
 *      GE_B3CHECK_VISIBLE=1, GE_B3CHECK_WALK=0, GE_B3CHECK_SHOTW, GE_B3CHECK_INTROSHOTS.
 * Returns cfg->enabled. */
typedef const char *(*B3cGetenv)(const char *name);
s32 b3cParseConfig(B3cConfig *cfg, int argc, char **argv, B3cGetenv env);
/* "agent"/"a"/"0" -> 0, "sa"/"secret"/"1" -> 1, "00"/"2" -> 2, "007"/"3" -> 3, else -1 */
s32 b3cParseDiff(const char *s);
const char *b3cDiffName(s32 row);

/* ---------------------------------------------------------------- route */
typedef struct {            /* one waypoint candidate (BG units) */
    f32 p[3];
    s32 room;               /* bg room id */
    s32 role;               /* B3WPad role: 0 door side, 1 open passage side, 2 path, 3 room hub, 4 named */
} B3cCand;

/* best stop waypoint for `room`: room hub first, then named, path, passage, door side; ties
 * by xz distance to the room origin `org`. -1 when the room has no waypoint. */
s32 b3cPickStop(s32 room, const f32 org[3], const B3cCand *c, s32 n);

/* route order over n rooms (keys[i], org y orgY[i]); writes room table indices to out[], returns
 * the count. filter == NULL / "": every room, top down (org y descending, table order on ties).
 * filter "S3K,S1,K1": those rooms in that order; unknown keys are skipped and counted in *unknown. */
s32 b3cOrderRooms(const char *const *keys, const f32 *orgY, s32 n, const char *filter, s32 *out, s32 maxOut, s32 *unknown);

/* view yaw k of `views` around a base yaw (degrees, 0..360) */
f32 b3cViewYaw(f32 baseDeg, s32 k, s32 views);
/* game yaw (vv_theta degrees, same convention as lv.c GE_GOTO) to look from `from` at `to` */
f32 b3cYawTo(const f32 from[3], const f32 to[3]);

/* ---------------------------------------------------------------- checks */
enum {
    B3C_BOND_OK = 0,
    B3C_BOND_NO_TILE,      /* no stan tile under Bond (fell through / off the mesh) */
    B3C_BOND_WRONG_ROOM,   /* stands, but in another room than the stop's */
    B3C_BOND_FELL,         /* y dropped far below the stop's floor */
    B3C_BOND_REFUSED       /* the teleport found no free spot */
};
/* classify Bond after the settle at a stop: tile 0/1, his room, the stop room, his floor y and the
 * stop's floor y (BG). fallBg = drop that counts as a fall (BG units). */
s32 b3cClassifyBond(s32 haveTile, s32 room, s32 wantRoom, f32 y, f32 wantY, f32 fallBg);
const char *b3cBondText(s32 code);

enum { B3C_WALK_ARRIVED = 0, B3C_WALK_PARTIAL, B3C_WALK_STUCK, B3C_WALK_FELL, B3C_WALK_SKIPPED };
/* walk test result: start-target distance, end-target distance, the walked path length, the
 * lowest y seen vs the start and target floors (BG). */
s32 b3cClassifyWalk(f32 d0, f32 d1, f32 path, f32 minY, f32 startY, f32 targetY, f32 arriveBg, f32 fallBg);
const char *b3cWalkText(s32 code);

/* guards: overlap of two chrs (xz distance below minDist and |dy| below 60 BG) */
s32 b3cOverlap(const f32 a[3], const f32 b[3], f32 minDist);

/* ---------------------------------------------------------------- text */
/* file-name safe copy (A-Z a-z 0-9 _ - kept, everything else '_'), always terminated */
void b3cSafeName(char *dst, s32 cap, const char *src);
/* JSON string body escape (no quotes added); returns the length written */
s32 b3cJsonEsc(char *dst, s32 cap, const char *src);
/* "<nn>_<name>_v<k>.png" (nn = 3 digits) */
void b3cShotName(char *dst, s32 cap, s32 stop, const char *name, s32 view);

/* ---------------------------------------------------------------- image */
/* box-filter an RGB image (rows top-down) by an integer factor so the width is <= maxW (0 = none);
 * in place is fine (dst may equal src). Returns the factor, *ow / *oh the new size. */
s32 b3cDownscale(const u8 *src, s32 w, s32 h, s32 maxW, u8 *dst, s32 *ow, s32 *oh);
/* 1 when the image is one flat colour (every channel within tol of the first pixel): blank shot */
s32 b3cIsBlank(const u8 *rgb, s32 w, s32 h, s32 tol);

#endif
