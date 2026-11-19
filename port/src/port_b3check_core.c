/* port_b3check_core.c - Bunker 3 self-check, engine-free part (see port_b3check_core.h). */
#include "port_b3check_core.h"
#ifdef B3C_HOST_TEST
#include <math.h>
#else
extern float sqrtf(float), atan2f(float, float), fabsf(float);
#endif

static s32 cLow(s32 c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static s32 cEqI(const char *a, const char *b) {
    while (*a && *b && cLow((u8)*a) == cLow((u8)*b)) { a++; b++; }
    return *a == '\0' && *b == '\0';
}
static s32 cPrefix(const char *s, const char *p) {
    while (*p) { if (*s != *p) return 0; s++; p++; }
    return 1;
}
static s32 cAtoi(const char *s, s32 *ok) {
    s32 v = 0, any = 0, neg = 0;
    if (*s == '-') { neg = 1; s++; }
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; any = 1; if (v > 100000000) break; }
    *ok = any && *s == '\0';
    return neg ? -v : v;
}
static void cCopy(char *d, s32 cap, const char *s) {
    s32 i = 0;
    if (cap <= 0) return;
    while (s && s[i] && i < cap - 1) { d[i] = s[i]; i++; }
    d[i] = '\0';
}
static s32 cClamp(s32 v, s32 lo, s32 hi) { return v < lo ? lo : v > hi ? hi : v; }

s32 b3cParseDiff(const char *s) {
    if (!s || !*s) return -1;
    if (cEqI(s, "agent") || cEqI(s, "a") || cEqI(s, "0")) return 0;
    if (cEqI(s, "sa") || cEqI(s, "secret") || cEqI(s, "secretagent") || cEqI(s, "1")) return 1;
    if (cEqI(s, "00") || cEqI(s, "00agent") || cEqI(s, "2")) return 2;
    if (cEqI(s, "007") || cEqI(s, "3")) return 3;
    return -1;
}
const char *b3cDiffName(s32 row) {
    static const char *const n[4] = { "Agent", "Secret Agent", "00 Agent", "007" };
    return row >= 0 && row < 4 ? n[row] : "?";
}

static void cfgInt(s32 *dst, const char *v, s32 lo, s32 hi) {
    s32 ok, x;
    if (!v || !*v) return;
    x = cAtoi(v, &ok);
    if (ok) *dst = cClamp(x, lo, hi);
}
/* "1"/"on"/"yes"/"true" = enable, a difficulty name = enable with it, "0"/"" = off */
static void cfgEnable(B3cConfig *c, const char *v) {
    s32 d;
    if (!v) return;
    if (!*v || cEqI(v, "0") || cEqI(v, "off") || cEqI(v, "no") || cEqI(v, "false")) return;
    c->enabled = 1;
    if (cEqI(v, "1") || cEqI(v, "on") || cEqI(v, "yes") || cEqI(v, "true")) return;   /* "1" = enable, not Secret Agent */
    d = b3cParseDiff(v);
    if (d >= 0) c->diffRow = d;
}

s32 b3cParseConfig(B3cConfig *c, int argc, char **argv, B3cGetenv env) {
    s32 i;
    c->enabled = 0; c->diffRow = 3; c->views = 3; c->shotMaxW = 1280; c->timeoutSec = 900;
    c->visible = 0; c->walk = 1; c->introShots = 4; c->rooms[0] = '\0';
    if (env) {
        const char *v;
        cfgEnable(c, env("GE_B3CHECK"));
        if ((v = env("GE_B3CHECK_DIFF")) && b3cParseDiff(v) >= 0) c->diffRow = b3cParseDiff(v);
        cfgInt(&c->views, env("GE_B3CHECK_VIEWS"), 1, B3C_MAX_VIEWS);
        cfgInt(&c->shotMaxW, env("GE_B3CHECK_SHOTW"), 0, 8192);
        cfgInt(&c->timeoutSec, env("GE_B3CHECK_TIMEOUT"), 60, 7200);
        cfgInt(&c->introShots, env("GE_B3CHECK_INTROSHOTS"), 0, 60);
        if ((v = env("GE_B3CHECK_VISIBLE")) && *v && *v != '0') c->visible = 1;
        if ((v = env("GE_B3CHECK_WALK")) && *v == '0') c->walk = 0;
        if ((v = env("GE_B3CHECK_ROOMS"))) cCopy(c->rooms, sizeof(c->rooms), v);
    }
    for (i = 1; argv && i < argc; i++) {
        const char *a = argv[i];
        if (!a) continue;
        if (cEqI(a, "--b3check")) c->enabled = 1;
        else if (cPrefix(a, "--b3check=")) { c->enabled = 1; if (b3cParseDiff(a + 10) >= 0) c->diffRow = b3cParseDiff(a + 10); }
        else if (cPrefix(a, "--b3check-views=")) cfgInt(&c->views, a + 16, 1, B3C_MAX_VIEWS);
        else if (cPrefix(a, "--b3check-shotw=")) cfgInt(&c->shotMaxW, a + 16, 0, 8192);
        else if (cPrefix(a, "--b3check-timeout=")) cfgInt(&c->timeoutSec, a + 18, 60, 7200);
        else if (cPrefix(a, "--b3check-introshots=")) cfgInt(&c->introShots, a + 21, 0, 60);
        else if (cPrefix(a, "--b3check-rooms=")) cCopy(c->rooms, sizeof(c->rooms), a + 16);
        else if (cEqI(a, "--b3check-visible")) c->visible = 1;
        else if (cEqI(a, "--b3check-nowalk")) c->walk = 0;
    }
    return c->enabled;
}

/* ---------------------------------------------------------------- route */
s32 b3cPickStop(s32 room, const f32 org[3], const B3cCand *c, s32 n) {
    static const s32 rank[5] = { 4, 3, 2, 0, 1 };   /* role -> preference (lower is better) */
    s32 best = -1, bestRank = 99, i;
    f32 bestD = 0.0f;
    for (i = 0; i < n; i++) {
        s32 r;
        f32 dx, dz, d;
        if (c[i].room != room) continue;
        r = (c[i].role >= 0 && c[i].role < 5) ? rank[c[i].role] : 5;
        dx = c[i].p[0] - org[0]; dz = c[i].p[2] - org[2];
        d = dx * dx + dz * dz;
        if (best < 0 || r < bestRank || (r == bestRank && d < bestD)) { best = i; bestRank = r; bestD = d; }
    }
    return best;
}

s32 b3cOrderRooms(const char *const *keys, const f32 *orgY, s32 n, const char *filter, s32 *out, s32 maxOut, s32 *unknown) {
    s32 cnt = 0, i, j;
    if (unknown) *unknown = 0;
    if (filter && *filter) {
        char tok[32];
        const char *p = filter;
        while (*p) {
            s32 k = 0, hit = -1;
            while (*p == ',' || *p == ' ') p++;
            if (!*p) break;
            while (*p && *p != ',' && k < (s32)sizeof(tok) - 1) tok[k++] = *p++;
            while (*p && *p != ',') p++;
            while (k > 0 && tok[k - 1] == ' ') k--;
            tok[k] = '\0';
            for (i = 0; i < n && hit < 0; i++) if (cEqI(keys[i], tok)) hit = i;
            if (hit < 0) { if (unknown) (*unknown)++; continue; }
            for (j = 0; j < cnt; j++) if (out[j] == hit) break;   /* each room once */
            if (j == cnt && cnt < maxOut) out[cnt++] = hit;
        }
        return cnt;
    }
    for (i = 0; i < n && cnt < maxOut; i++) {   /* insertion sort: y descending, stable */
        j = cnt;
        while (j > 0 && orgY[out[j - 1]] < orgY[i]) { out[j] = out[j - 1]; j--; }
        out[j] = i;
        cnt++;
    }
    return cnt;
}

f32 b3cViewYaw(f32 baseDeg, s32 k, s32 views) {
    f32 y;
    if (views < 1) views = 1;
    y = baseDeg + 360.0f * (f32)k / (f32)views;
    while (y >= 360.0f) y -= 360.0f;
    while (y < 0.0f) y += 360.0f;
    return y;
}
f32 b3cYawTo(const f32 from[3], const f32 to[3]) {
    f32 dx = to[0] - from[0], dz = to[2] - from[2], y;
    if (dx * dx + dz * dz < 1e-6f) return 0.0f;
    y = 360.0f - (atan2f(dx, dz) * 360.0f / 6.2831855f);   /* lv.c portGotoTick convention */
    while (y >= 360.0f) y -= 360.0f;
    while (y < 0.0f) y += 360.0f;
    return y;
}

/* ---------------------------------------------------------------- checks */
s32 b3cClassifyBond(s32 haveTile, s32 room, s32 wantRoom, f32 y, f32 wantY, f32 fallBg) {
    if (!haveTile) return B3C_BOND_NO_TILE;
    if (y < wantY - fallBg) return B3C_BOND_FELL;
    if (wantRoom >= 0 && room != wantRoom) return B3C_BOND_WRONG_ROOM;
    return B3C_BOND_OK;
}
const char *b3cBondText(s32 code) {
    switch (code) {
    case B3C_BOND_OK: return "ok";
    case B3C_BOND_NO_TILE: return "no_floor_tile";
    case B3C_BOND_WRONG_ROOM: return "wrong_room";
    case B3C_BOND_FELL: return "fell";
    case B3C_BOND_REFUSED: return "teleport_refused";
    }
    return "?";
}
s32 b3cClassifyWalk(f32 d0, f32 d1, f32 path, f32 minY, f32 startY, f32 targetY, f32 arriveBg, f32 fallBg) {
    f32 floorY = startY < targetY ? startY : targetY;
    if (minY < floorY - fallBg) return B3C_WALK_FELL;
    if (d1 <= arriveBg) return B3C_WALK_ARRIVED;
    if (path < 15.0f || d0 - d1 < 15.0f) return B3C_WALK_STUCK;
    return B3C_WALK_PARTIAL;
}
const char *b3cWalkText(s32 code) {
    switch (code) {
    case B3C_WALK_ARRIVED: return "arrived";
    case B3C_WALK_PARTIAL: return "partial";
    case B3C_WALK_STUCK: return "stuck";
    case B3C_WALK_FELL: return "fell";
    case B3C_WALK_SKIPPED: return "skipped";
    }
    return "?";
}
s32 b3cOverlap(const f32 a[3], const f32 b[3], f32 minDist) {
    f32 dx = a[0] - b[0], dz = a[2] - b[2], dy = a[1] - b[1];
    if (dy < 0) dy = -dy;
    return dy < 60.0f && dx * dx + dz * dz < minDist * minDist;
}

/* ---------------------------------------------------------------- text */
void b3cSafeName(char *dst, s32 cap, const char *src) {
    s32 i = 0;
    if (cap <= 0) return;
    while (src && src[i] && i < cap - 1) {
        char ch = src[i];
        s32 ok = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
        dst[i] = ok ? ch : '_';
        i++;
    }
    dst[i] = '\0';
}
s32 b3cJsonEsc(char *dst, s32 cap, const char *src) {
    static const char hx[] = "0123456789abcdef";
    s32 o = 0;
    if (cap <= 0) return 0;
    for (; src && *src; src++) {
        u8 ch = (u8)*src;
        char esc[7];
        s32 k, n = 0;
        if (ch == '"' || ch == '\\') { esc[n++] = '\\'; esc[n++] = (char)ch; }
        else if (ch == '\n') { esc[n++] = '\\'; esc[n++] = 'n'; }
        else if (ch == '\t') { esc[n++] = '\\'; esc[n++] = 't'; }
        else if (ch == '\r') { esc[n++] = '\\'; esc[n++] = 'r'; }
        else if (ch < 0x20) { esc[n++] = '\\'; esc[n++] = 'u'; esc[n++] = '0'; esc[n++] = '0'; esc[n++] = hx[ch >> 4]; esc[n++] = hx[ch & 15]; }
        else esc[n++] = (char)ch;
        if (o + n >= cap) break;
        for (k = 0; k < n; k++) dst[o++] = esc[k];
    }
    dst[o] = '\0';
    return o;
}
void b3cShotName(char *dst, s32 cap, s32 stop, const char *name, s32 view) {
    char safe[B3C_NAME_LEN + 1];
    s32 o = 0, k;
    char num[4];
    if (cap < 16) { if (cap > 0) dst[0] = '\0'; return; }
    b3cSafeName(safe, sizeof(safe), name && *name ? name : "stop");
    if (stop < 0) stop = 0;
    num[0] = (char)('0' + (stop / 100) % 10); num[1] = (char)('0' + (stop / 10) % 10); num[2] = (char)('0' + stop % 10); num[3] = '\0';
    for (k = 0; num[k] && o < cap - 1; k++) dst[o++] = num[k];
    if (o < cap - 1) dst[o++] = '_';
    for (k = 0; safe[k] && o < cap - 8; k++) dst[o++] = safe[k];
    if (o < cap - 7) { dst[o++] = '_'; dst[o++] = 'v'; dst[o++] = (char)('0' + (view % 10)); }
    for (k = 0; ".png"[k] && o < cap - 1; k++) dst[o++] = ".png"[k];
    dst[o] = '\0';
}

/* ---------------------------------------------------------------- image */
s32 b3cDownscale(const u8 *src, s32 w, s32 h, s32 maxW, u8 *dst, s32 *ow, s32 *oh) {
    s32 f = 1, x, y, c, nw, nh;
    if (maxW > 0) while (w / f > maxW) f++;
    nw = w / f; nh = h / f;
    if (nw < 1) nw = 1;
    if (nh < 1) nh = 1;
    for (y = 0; y < nh; y++)
        for (x = 0; x < nw; x++)
            for (c = 0; c < 3; c++) {
                s32 sum = 0, i, j;
                for (j = 0; j < f; j++)
                    for (i = 0; i < f; i++) sum += src[((y * f + j) * w + (x * f + i)) * 3 + c];
                dst[(y * nw + x) * 3 + c] = (u8)(sum / (f * f));
            }
    *ow = nw; *oh = nh;
    return f;
}
s32 b3cIsBlank(const u8 *rgb, s32 w, s32 h, s32 tol) {
    s32 i, n = w * h, c;
    if (n <= 0) return 1;
    for (i = 1; i < n; i += 7)
        for (c = 0; c < 3; c++) {
            s32 d = (s32)rgb[i * 3 + c] - (s32)rgb[c];
            if (d > tol || d < -tol) return 0;
        }
    return 1;
}
