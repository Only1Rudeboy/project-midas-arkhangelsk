/* port_b3v28.c - v28 Bunker 3 phase 1 hooks, engine-free part (see port_b3v28.h). */
#include "port_b3v28.h"
#include "port_b3v28_meta.h"
#include "port_b3v28_alias.h"
#include "bondconstants.h"
extern float sqrtf(float);
extern float sinf(float);
extern float cosf(float);
extern float fabsf(float);
extern float atan2f(float, float);
extern int strcmp(const char *, const char *);
extern void *memset(void *, int, unsigned long);
#define PI_F 3.14159265f

/* ------------------------------------------------------------------ rooms */
static s16 s_roomOfMeta[B3V_META_NROOMS];     /* meta row -> live room */
static s16 s_metaOfRoom[B3V_MAXROOM];         /* live room -> meta row, -1 */
static s32 metaIdx(const char *k) { for (s32 i = 0; i < B3V_META_NROOMS; i++) if (!strcmp(kB3vRoomKeys[i], k)) return i; return -1; }
static s16 s_floor[B3V_MAXROOM], s_tint[B3V_MAXROOM];   /* row index or -1 */
static u8 s_shaft[B3V_MAXROOM], s_outdoor[B3V_MAXROOM], s_cold[B3V_MAXROOM], s_surface[B3V_MAXROOM];
static s16 s_lampRoom[B3V_NLAMPS];
/* not in b3_meta.json yet (LD): open sky = snow, cold = breath, Surface fog/sky */
static const char *const kOutdoor[] = { "S3K" };
static const char *const kCold[] = { "S3K", "S3T", "D0a" };
static const char *const kSurface[] = { "S3K", "S3T" };
s32 b3vRoomOfKey(const char *key) { s32 i = metaIdx(key); return i < 0 ? -1 : s_roomOfMeta[i]; }
const char *b3vKeyOfRoom(s32 room) { return room >= 0 && room < B3V_MAXROOM && s_metaOfRoom[room] >= 0 ? kB3vRoomKeys[s_metaOfRoom[room]] : "?"; }
s32 b3vMetaRoomCount(void) { return B3V_META_NROOMS; }
f32 b3vMetaScale(void) { return B3V_META_SCALE; }
static void flagRooms(u8 *dst, const char *const *k, s32 n) { for (s32 i = 0; i < n; i++) { s32 r = b3vRoomOfKey(k[i]); if (r > 0 && r < B3V_MAXROOM) dst[r] = 1; } }
s32 b3vInit(B3VRoomByKey resolve) {
    s32 bad = 0, i;
    for (i = 0; i < B3V_MAXROOM; i++) { s_metaOfRoom[i] = -1; s_floor[i] = s_tint[i] = -1; s_shaft[i] = s_outdoor[i] = s_cold[i] = s_surface[i] = 0; }
    for (i = 0; i < B3V_META_NROOMS; i++) {
        s32 r = resolve ? resolve(kB3vRoomKeys[i]) : i + 1;
        if (r <= 0 || r >= B3V_MAXROOM) { s_roomOfMeta[i] = -1; bad++; continue; }
        s_roomOfMeta[i] = (s16)r; s_metaOfRoom[r] = (s16)i;
    }
    for (i = 0; i < B3V_NFLOOR; i++) { s32 r = b3vRoomOfKey(kB3vFloor[i].room); if (r > 0) { s_floor[r] = (s16)i; s_shaft[r] = kB3vFloor[i].shaft; } }
    for (i = 0; i < B3V_NSHAFTROOMS; i++) { s32 r = b3vRoomOfKey(kB3vShaftRooms[i]); if (r > 0) s_shaft[r] = 1; }
    for (i = 0; i < B3V_NTINT; i++) { s32 r = b3vRoomOfKey(kB3vTint[i].room); if (r > 0) s_tint[r] = (s16)i; }
    for (i = 0; i < B3V_NLAMPS; i++) s_lampRoom[i] = (s16)b3vRoomOfKey(kB3vLamps[i].room);
    flagRooms(s_outdoor, kOutdoor, sizeof kOutdoor / sizeof *kOutdoor);
    flagRooms(s_cold, kCold, sizeof kCold / sizeof *kCold);
    flagRooms(s_surface, kSurface, sizeof kSurface / sizeof *kSurface);
    b3vBoltsReset(); b3vLightReset(); b3vBreathReset(); b3vSteamReset();
    return bad;
}
static s32 okRoom(s32 r) { return r > 0 && r < B3V_MAXROOM; }

/* ------------------------------------------------------------------ 2) bolts */
static const void *s_boltObj[B3V_NBOLTS_MAX];
static s32 s_boltN;
s32 b3vBoltCount(void) { return B3V_NGRATES * 4; }
const char *b3vBoltName(s32 i, char *buf, s32 n) {
    const char *g = kB3vGrates[i / 4].name; s32 k = 0;
    while (g[k] && k < n - 7) { buf[k] = g[k]; k++; }
    buf[k++] = '_'; buf[k++] = 'b'; buf[k++] = 'o'; buf[k++] = 'l'; buf[k++] = 't'; buf[k++] = (char)('1' + i % 4); buf[k] = 0;
    return buf;
}
void b3vBoltPos(s32 i, f32 out[3]) { for (s32 k = 0; k < 3; k++) out[k] = kB3vGrates[i / 4].bolt[i % 4][k]; }
s32 b3vBoltMatch(const f32 p[3], f32 tol) {
    s32 best = -1; f32 bd = tol * tol;
    for (s32 i = 0; i < b3vBoltCount(); i++) {
        const f32 *b = kB3vGrates[i / 4].bolt[i % 4];
        f32 dx = p[0] - b[0], dy = p[1] - b[1], dz = p[2] - b[2], d = dx * dx + dy * dy + dz * dz;
        if (d <= bd) { bd = d; best = i; }
    }
    return best;
}
void b3vBoltsReset(void) { for (s32 i = 0; i < B3V_NBOLTS_MAX; i++) s_boltObj[i] = 0; s_boltN = 0; }
s32 b3vBoltTag(const void *obj, s32 bolt) {
    if (!obj || bolt < 0 || bolt >= b3vBoltCount() || bolt >= B3V_NBOLTS_MAX) return 0;
    if (!s_boltObj[bolt]) s_boltN++;
    s_boltObj[bolt] = obj;
    return 1;
}
s32 b3vBoltOf(const void *obj) { if (obj) for (s32 i = 0; i < B3V_NBOLTS_MAX; i++) if (s_boltObj[i] == obj) return i; return -1; }
s32 b3vBoltTagged(void) { return s_boltN; }
s32 b3vBoltDamagePasses(const void *obj, s32 item, s32 watchLaserItem) { return !s_boltN || b3vBoltOf(obj) < 0 || item == watchLaserItem; }
f32 b3vLaserReachBg(f32 worldPerBg) { return B3V_LASER_CAP_WORLD / worldPerBg; }

/* ------------------------------------------------------------------ 5) light */
static u8 s_lampShot[B3V_NLAMPS];
static s32 s_alarmL, s_alarmT;
static s32 s_fanLamp = -1; static u16 s_fanQ8 = 256;
s32 b3vLampCount(void) { return B3V_NLAMPS; }
void b3vLightReset(void) {
    for (s32 i = 0; i < B3V_NLAMPS; i++) s_lampShot[i] = 0;
    s_alarmL = 0; s_alarmT = 0; s_fanQ8 = 256; s_fanLamp = -1;
    for (s32 i = 0; i < B3V_NLAMPS; i++) if (!strcmp(kB3vLamps[i].id, kB3vFan.lamp)) s_fanLamp = i;
}
s32 b3vLampsInRoom(s32 room) { s32 n = 0; for (s32 i = 0; i < B3V_NLAMPS; i++) n += s_lampRoom[i] == room; return n; }
s32 b3vLampShotCount(s32 room) { s32 n = 0; for (s32 i = 0; i < B3V_NLAMPS; i++) n += s_lampRoom[i] == room && s_lampShot[i]; return n; }
s32 b3vLampNearest(s32 room, const f32 p[3], f32 maxBg) {
    s32 best = -1; f32 bd = maxBg * maxBg;
    for (s32 i = 0; i < B3V_NLAMPS; i++) {
        if (s_lampRoom[i] != room) continue;
        f32 dx = p[0] - kB3vLamps[i].pos[0], dy = p[1] - kB3vLamps[i].pos[1], dz = p[2] - kB3vLamps[i].pos[2], d = dx * dx + dy * dy + dz * dz;
        if (d <= bd) { bd = d; best = i; }
    }
    return best;
}
s32 b3vLampShoot(s32 l) { if (l < 0 || l >= B3V_NLAMPS || s_lampShot[l]) return 0; s_lampShot[l] = 1; return 1; }
s32 b3vLampRoom(s32 l) { return l >= 0 && l < B3V_NLAMPS ? s_lampRoom[l] : -1; }
s32 b3vLampIsShot(s32 l) { return l >= 0 && l < B3V_NLAMPS && s_lampShot[l]; }
s32 b3vLampByVertex(s32 room, s32 v) {
    for (s32 i = 0; i < B3V_NLAMPS; i++) {
        const B3VLamp *L = &kB3vLamps[i];
        if (s_lampRoom[i] != room) continue;
        for (s32 r = L->r0; r < L->r0 + L->nr; r++) {
            const B3VRange *g = &kB3vLampRanges[r];
            if (g->q8 > 64) break;   /* the fixture ranges come first (factor 0.15) */
            if (v >= g->a && v <= g->b) return i;
        }
    }
    return -1;
}
s32 b3vRoomBrightness(s32 room) {
    s32 n = b3vLampsInRoom(room), s = b3vLampShotCount(room);
    if (!n) return 100;
    return B3V_DARK_FLOOR + (100 - B3V_DARK_FLOOR) * (n - s) / n;
}
s32 b3vRoomDark(s32 room) { return b3vRoomBrightness(room) < B3V_DARK_THRESHOLD; }
f32 b3vVisionFactor(s32 room, s32 diff) {
    static const f32 k[4] = { 0.4f, 0.5f, 0.5f, 0.6f };
    if (!b3vRoomDark(room)) return 1.0f;
    return k[diff < 0 ? 0 : diff > 3 ? 3 : diff];
}
void b3vAlarmTick(s32 on, s32 dt) {
    s32 want = on ? 1024 : 0, d = want - s_alarmL, m = B3V_TINT_RATE * 32 * dt / 4;
    if (m < 1) m = 1;
    if (d > m) d = m;
    if (d < -m) d = -m;
    s_alarmL += d;
    s_alarmT = s_alarmL ? s_alarmT + dt : 0;
}
s32 b3vAlarmLevel(void) { return s_alarmL; }
s32 b3vRoomHasTint(s32 room) { return okRoom(room) && s_tint[room] >= 0 && kB3vTint[s_tint[room]].str > 0; }
s32 b3vAlarmPulse(s32 room) {
    if (!b3vRoomHasTint(room) || !s_alarmL) return 0;
    const B3VTint *t = &kB3vTint[s_tint[room]];
    f32 per = t->hz > 0.0f ? (f32)B3V_TICKS / t->hz : (f32)B3V_TINT_PERIOD;
    s32 ip = (s32)(per + 0.5f); if (ip < 2) ip = 2;
    f32 ph = (f32)(s_alarmT % ip) * (2.0f * PI_F / (f32)ip);
    f32 I = 0.55f + 0.45f * (0.5f - 0.5f * cosf(ph));
    return (s32)(I * (f32)s_alarmL + 0.5f);
}
void b3vTintRGB(const u8 *in, u8 *out, s32 room, s32 level) {
    if (!b3vRoomHasTint(room) || level <= 0) { out[0] = in[0]; out[1] = in[1]; out[2] = in[2]; return; }
    const B3VTint *t = &kB3vTint[s_tint[room]];
    s32 a = t->str * level >> 10;   /* 0..str, Q10 */
    for (s32 k = 0; k < 3; k++) {
        s32 f = 1024 - ((1024 - (s32)t->mul[k]) * a >> 10), v = in[k] * f >> 10;
        if (k == 0 && t->mul[0] >= 1024) v = in[0] + ((255 - in[0]) * a >> 12);   /* red lifts a little (<= +25 % of the headroom x str) */
        out[k] = (u8)(v > 255 ? 255 : v);
    }
}
void b3vFanFlicker(f32 a, s32 on) {
    f32 s = sinf(2.0f * a); if (s < 0) s = -s;   /* 4 blades: 2 shadow passes per half turn */
    s_fanQ8 = on ? (u16)(256 - (s32)(28.0f * s)) : 256;
}
s32 b3vRoomVertexFactors(s32 room, s32 nv, u16 *q) {
    s32 any = 0, i;
    for (i = 0; i < nv; i++) q[i] = 256;
    for (s32 l = 0; l < B3V_NLAMPS; l++) {
        const B3VLamp *L = &kB3vLamps[l];
        s32 fan = l == s_fanLamp && s_fanQ8 < 256 && !s_lampShot[l];
        if (s_lampRoom[l] != room || (!s_lampShot[l] && !fan)) continue;
        for (s32 r = L->r0; r < L->r0 + L->nr; r++) {
            const B3VRange *g = &kB3vLampRanges[r];
            u32 f = fan ? (g->q8 > 64 && g->q8 < 128 ? s_fanQ8 : 256) : g->q8;   /* fan: the core only */
            if (f >= 256) continue;
            for (s32 v = g->a; v <= g->b && v < nv; v++) { u32 x = (u32)q[v] * f >> 8; q[v] = (u16)(x < 26 ? 26 : x); any = 1; }
        }
    }
    return any;
}

/* ------------------------------------------------------------------ 6) acoustics */
static B3VPortal s_por[B3V_MAXPORTALS];
static s32 s_nPor, s_lisRoom = -1;
static f32 s_lis[3], s_pd[B3V_MAXPORTALS];
void b3vAcuSetPortals(const B3VPortal *p, s32 n) { s_nPor = n > B3V_MAXPORTALS ? B3V_MAXPORTALS : n; for (s32 i = 0; i < s_nPor; i++) s_por[i] = p[i]; s_lisRoom = -1; }
s32 b3vGratePortal(s32 r1, s32 r2) {
    for (s32 i = 0; i < B3V_NGRATES; i++) {
        s32 d = b3vRoomOfKey(kB3vGrates[i].duct), b = b3vRoomOfKey(kB3vGrates[i].below);
        if ((d == r1 && b == r2) || (d == r2 && b == r1)) return 1;
    }
    return 0;
}
s32 b3vRoomIsShaft(s32 room) { return okRoom(room) && s_shaft[room]; }
static f32 d3(const f32 *a, const f32 *b) { f32 x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrtf(x * x + y * y + z * z); }
/* a leg of length len inside room; grate = the leg touches a grate portal */
static f32 legCost(s32 room, f32 len, s32 grate) {
    if (!b3vRoomIsShaft(room)) return len;
    if (!grate) return len * B3V_SHAFT_MUFFLE;
    return len <= B3V_GRATE_NEAR_BG ? len : B3V_GRATE_NEAR_BG + (len - B3V_GRATE_NEAR_BG) * B3V_SHAFT_MUFFLE;
}
void b3vAcuListen(s32 room, const f32 p[3]) {
    u8 done[B3V_MAXPORTALS];
    s32 i, j;
    s_lisRoom = room; s_lis[0] = p[0]; s_lis[1] = p[1]; s_lis[2] = p[2];
    for (i = 0; i < s_nPor; i++) {
        done[i] = 0; s_pd[i] = -1.0f;
        if (s_por[i].r1 == room || s_por[i].r2 == room) s_pd[i] = legCost(room, d3(p, s_por[i].c), s_por[i].grate);
    }
    for (;;) {   /* Dijkstra over the portals (<= 256: O(n^2) once per tick) */
        s32 u = -1;
        for (i = 0; i < s_nPor; i++) if (!done[i] && s_pd[i] >= 0.0f && (u < 0 || s_pd[i] < s_pd[u])) u = i;
        if (u < 0) break;
        done[u] = 1;
        for (j = 0; j < s_nPor; j++) {
            s32 shared;
            if (done[j]) continue;
            shared = (s_por[j].r1 == s_por[u].r1 || s_por[j].r2 == s_por[u].r1) ? s_por[u].r1 : (s_por[j].r1 == s_por[u].r2 || s_por[j].r2 == s_por[u].r2) ? s_por[u].r2 : -1;
            if (shared < 0) continue;
            f32 c = s_pd[u] + legCost(shared, d3(s_por[u].c, s_por[j].c), s_por[u].grate || s_por[j].grate);
            if (s_pd[j] < 0.0f || c < s_pd[j]) s_pd[j] = c;
        }
    }
}
f32 b3vAcuDist(s32 room, const f32 p[3]) {
    f32 best = -1.0f;
    if (room == s_lisRoom) return legCost(room, d3(p, s_lis), 0);
    for (s32 i = 0; i < s_nPor; i++) {
        if (s_pd[i] < 0.0f || (s_por[i].r1 != room && s_por[i].r2 != room)) continue;
        f32 c = s_pd[i] + legCost(room, d3(p, s_por[i].c), s_por[i].grate);
        if (best < 0.0f || c < best) best = c;
    }
    return best;
}

/* ------------------------------------------------------------------ 7) footsteps */
s32 b3vFloorMat(s32 room, f32 x, f32 z) {
    if (!okRoom(room) || s_floor[room] < 0) return B3V_MAT_STONE;
    const B3VFloor *F = &kB3vFloor[s_floor[room]];
    for (s32 i = F->s0; i < F->s0 + F->ns; i++) {
        const B3VSurf *S = &kB3vSurf[i];
        if (S->rect ? (x >= S->a[0] && x <= S->a[1] && z >= S->a[2] && z <= S->a[3])
                    : ((x - S->a[0]) * (x - S->a[0]) / (S->a[2] * S->a[2]) + (z - S->a[1]) * (z - S->a[1]) / (S->a[3] * S->a[3]) <= 1.0f)) return S->mat;
    }
    return F->mat;
}
typedef struct { s16 anim; u8 n, file; f32 f[8]; u8 foot[8]; } B3VStep;   /* foot 0 = not given, 'L' / 'R' */
static B3VStep s_steps[B3V_MAXSTEPANIMS];
static s32 s_nSteps, s_stepFile;
/* stock locomotion anims (ANIM_* = animation_table_ptrs1 index): placeholder contacts at 1/4 and
 * 3/4 of the loop until the Animation Bot's frame table arrives. */
static const s16 kStockLoco[] = {
    ANIM_walking, ANIM_running, ANIM_sprinting, ANIM_fire_walking, ANIM_fire_running,
    ANIM_aim_walking_one_handed_weapon, ANIM_aim_running_one_handed_weapon, ANIM_aim_sprinting_one_handed_weapon,
    ANIM_running_one_handed_weapon, ANIM_sprinting_one_handed_weapon, ANIM_walking_unarmed,
    ANIM_fire_walking_dual_wield, ANIM_fire_running_dual_wield, ANIM_fire_sprinting_dual_wield,
    ANIM_walking_female, ANIM_running_female };
void b3vStepTableStock(void) {
    s_nSteps = 0; s_stepFile = 0;
    for (u32 i = 0; i < sizeof kStockLoco / sizeof *kStockLoco; i++) { B3VStep *s = &s_steps[s_nSteps++]; s->anim = kStockLoco[i]; s->n = 2; s->file = 0; s->f[0] = -0.25f; s->f[1] = -0.75f; s->foot[0] = s->foot[1] = 0; }
}
static const char *num(const char *p, f32 *out, s32 *ok) {
    f32 v = 0, sc = 0; s32 neg = 0, any = 0, hex = 0;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '-') { neg = 1; p++; }
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { hex = 1; p += 2; }
    for (;; p++) {
        s32 d = *p >= '0' && *p <= '9' ? *p - '0' : hex && *p >= 'a' && *p <= 'f' ? *p - 'a' + 10 : hex && *p >= 'A' && *p <= 'F' ? *p - 'A' + 10 : -1;
        if (*p == '.' && !hex && !sc) { sc = 1; continue; }
        if (d < 0) break;
        any = 1;
        if (sc) { sc *= 0.1f; v += d * sc; } else v = v * (hex ? 16 : 10) + d;
    }
    *out = neg ? -v : v; *ok = any;
    return p;
}
/* v28.1: stock anim names the Animation Bot's table uses ("stock:<name>", anim table names) */
static const struct { const char *name; s16 anim; } kStockNames[] = {
    { "walking", ANIM_walking }, { "running", ANIM_running }, { "sprinting", ANIM_sprinting },
    { "fire_walking", ANIM_fire_walking }, { "fire_running", ANIM_fire_running },
    { "walking_unarmed", ANIM_walking_unarmed }, { "walking_female", ANIM_walking_female }, { "running_female", ANIM_running_female } };
static s32 same(const char *a, const char *b, s32 n) { for (s32 i = 0; i < n; i++) if (a[i] != b[i]) return 0; return 1; }   /* no strncmp in libultra string.h */
static s32 stockByName(const char *p, const char *e, const char **end) {
    const char *q = p; while (q < e && *q != ' ' && *q != '\t' && *q != '\r') q++;
    *end = q;
    for (u32 i = 0; i < sizeof kStockNames / sizeof *kStockNames; i++) {
        const char *n = kStockNames[i].name; s32 l = 0; while (n[l]) l++;
        if (q - p == l && same(p, n, l)) return kStockNames[i].anim;
    }
    { f32 v; s32 ok; const char *r = num(p, &v, &ok); if (ok && r == q && v >= 0 && v < B3V_STEP_EXT) return (s32)v; }   /* stock:<ANIM_ index> */
    return -1;
}
s32 b3vStepTableParse(const char *t) {
    /* v28.1 (Animation Bot format): "anim <id> <frame> <L|R>" with id = PORT_ANIMEXT_* value (kept as B3V_STEP_EXT + id)
     * or "stock:<name>" (anim table name / ANIM_ index); several frames per line still work. File rows replace the stock
     * placeholder row of the same anim; the other stock placeholders stay. */
    s32 rows = 0;
    b3vStepTableStock();
    while (t && *t) {
        const char *e = t; while (*e && *e != '\n') e++;
        while (*t == ' ' || *t == '\t') t++;
        if (t[0] == 'a' && t[1] == 'n' && t[2] == 'i' && t[3] == 'm' && (t[4] == ' ' || t[4] == '\t')) {
            s32 id = -1, ok = 0; const char *p = t + 4;
            while (*p == ' ' || *p == '\t') p++;
            if (same(p, "stock:", 6)) id = stockByName(p + 6, e, &p);
            else { f32 v; p = num(p, &v, &ok); if (ok && v >= 0 && v < 4096) id = B3V_STEP_EXT + (s32)v; }
            if (id >= 0) {
                B3VStep *s = NULL;
                for (s32 i = 0; i < s_nSteps; i++) if (s_steps[i].anim == (s16)id) s = &s_steps[i];
                if (s && !s->file) { s->n = 0; s->file = 1; }   /* a file row replaces the placeholder */
                if (!s && s_nSteps < B3V_MAXSTEPANIMS) { s = &s_steps[s_nSteps]; s->anim = (s16)id; s->n = 0; s->file = 1; }
                s32 n0 = s ? s->n : 0, isNew = s == &s_steps[s_nSteps];
                while (s && p < e && s->n < 8) {
                    f32 fr; const char *q = num(p, &fr, &ok);
                    if (!ok) break;
                    p = q; while (p < e && (*p == ' ' || *p == '\t')) p++;
                    if (fr < 0) continue;
                    s->f[s->n] = fr; s->foot[s->n] = 0;
                    if (p < e && (*p == 'L' || *p == 'R' || *p == 'l' || *p == 'r') && (p + 1 >= e || p[1] == ' ' || p[1] == '\t' || p[1] == '\r')) { s->foot[s->n] = (u8)(*p & ~0x20); p++; }
                    s->n++;
                }
                if (s && s->n > n0) { if (isNew) s_nSteps++; rows++; }
            }
        }
        t = *e ? e + 1 : e;
    }
    s_stepFile = rows > 0;
    if (!rows) b3vStepTableStock();
    return rows;
}
s32 b3vStepRows(void) { return s_nSteps; }
s32 b3vStepFromFile(void) { return s_stepFile; }
static s32 inWrap(f32 x, f32 a, f32 b, f32 len) {   /* x in (a, b] on a loop of len */
    if (len <= 0) return 0;
    if (b >= a) return x > a && x <= b;
    return x > a || x <= b;   /* wrapped */
}
s32 b3vStepContact(s32 anim, f32 prev, f32 cur, f32 len) {
    for (s32 i = 0; i < s_nSteps; i++) {
        if (s_steps[i].anim != anim) continue;
        for (s32 k = 0; k < s_steps[i].n; k++) {
            f32 f = s_steps[i].f[k] < 0 ? -s_steps[i].f[k] * len : s_steps[i].f[k];   /* < 0: fraction of the loop */
            if (inWrap(f, prev, cur, len)) return s_steps[i].foot[k] == 'L' ? 2 : s_steps[i].foot[k] == 'R' ? 3 : 1;
        }
        return 0;
    }
    return 0;
}
s32 b3vBondStride(f32 *acc, f32 moved, s32 grounded) {
    if (!grounded) { *acc = 0; return 0; }
    *acc += moved;
    if (*acc >= B3V_BOND_STRIDE_BG) { *acc -= B3V_BOND_STRIDE_BG; if (*acc > B3V_BOND_STRIDE_BG) *acc = 0; return 1; }
    return 0;
}
s32 b3vStepVolume(s32 mat, f32 speed, s32 crouched) {
    static const s32 base[B3V_NMAT] = { 9000, 13000, 7000 };   /* stone, metal (shafts ring), snow (soft) */
    f32 s = speed / 4.0f; if (s > 1.5f) s = 1.5f; if (s < 0.35f) s = 0.35f;
    s32 v = (s32)(base[mat < 0 || mat >= B3V_NMAT ? 0 : mat] * s);
    if (crouched) v = v * 2 / 5;
    return v > 32767 ? 32767 : v;
}

/* ------------------------------------------------------------------ 8) snow + breath */
static B3VFlake s_fl[B3V_NFLAKES];
static B3VPuff s_pf[B3V_NPUFFS];
static s32 s_breathNext[128];
static u32 s_rng = 1;
static s32 s_flVis;
static f32 rnd(void) { s_rng = s_rng * 1664525u + 1013904223u; return (f32)(s_rng >> 8) / 16777216.0f; }
s32 b3vRoomOutdoor(s32 room) { return okRoom(room) && s_outdoor[room]; }
s32 b3vRoomCold(s32 room) { return okRoom(room) && s_cold[room]; }
void b3vSnowReset(u32 seed) { s_rng = seed ? seed : 1; for (s32 i = 0; i < B3V_NFLAKES; i++) s_fl[i].alive = 0; s_flVis = 0; }
static void flakeSpawn(B3VFlake *f, const f32 *c, s32 top) {
    f32 h = B3V_FLAKE_BOX_BG * 0.5f;
    f->p[0] = c[0] + (rnd() * 2 - 1) * h; f->p[2] = c[2] + (rnd() * 2 - 1) * h;
    f->p[1] = top ? c[1] + h : c[1] + (rnd() * 2 - 1) * h;
    f->ph = rnd() * 2 * PI_F; f->alive = 1;
}
void b3vSnowTick(const f32 c[3], s32 dt, B3VOutdoorAt at) {
    f32 h = B3V_FLAKE_BOX_BG * 0.5f;
    s_flVis = 0;
    for (s32 i = 0; i < B3V_NFLAKES; i++) {
        B3VFlake *f = &s_fl[i];
        if (!f->alive) flakeSpawn(f, c, 0);
        for (s32 t = 0; t < dt; t++) {   /* ~0.9 BG / tick down (1 m/s), a slow sway; no wind gusts */
            f->ph += 0.035f;
            f->p[0] += 0.22f * sinf(f->ph); f->p[2] += 0.16f * cosf(f->ph * 0.7f); f->p[1] -= 0.9f;
        }
        if (f->p[1] < c[1] - h || fabsf(f->p[0] - c[0]) > h || fabsf(f->p[2] - c[2]) > h) flakeSpawn(f, c, 1);
        f->alive = 1;
        if (at && !at(f->p)) f->alive = 2;   /* 2 = simulated, hidden (inside / under a roof) */
        else s_flVis++;
    }
}
const B3VFlake *b3vFlakes(void) { return s_fl; }
s32 b3vFlakesVisible(void) { return s_flVis; }
void b3vBreathReset(void) { for (s32 i = 0; i < B3V_NPUFFS; i++) s_pf[i].life = 0; for (s32 i = 0; i < 128; i++) s_breathNext[i] = 0; }
void b3vMouthPoint(const f32 c[3], f32 yaw, f32 o[3]) {   /* STUB: 1.62 m eye-line - 8 cm, 9 cm forward */
    o[0] = c[0] + sinf(yaw) * 5.0f; o[1] = c[1] + 83.0f; o[2] = c[2] + cosf(yaw) * 5.0f;
}
void b3vBreathEmit(s32 ci, const f32 m[3], f32 yaw, s32 now, s32 running) {
    if (ci < 0 || ci >= 128 || now < s_breathNext[ci]) return;
    s_breathNext[ci] = now + (running ? 80 : 150) + (s32)(rnd() * 40);   /* 1.3 / 2.5 s + jitter */
    for (s32 k = 0, put = 0; k < B3V_NPUFFS && put < 3; k++) {
        B3VPuff *p = &s_pf[k];
        if (p->life) continue;
        p->p[0] = m[0]; p->p[1] = m[1]; p->p[2] = m[2];
        p->v[0] = sinf(yaw) * (0.35f + 0.1f * put); p->v[1] = 0.05f; p->v[2] = cosf(yaw) * (0.35f + 0.1f * put);
        p->age = (s16)(-6 * put); p->life = 54; p->size = 2.0f;   /* 0.9 s, 3 puffs 0.1 s apart */
        put++;
    }
}
void b3vBreathTick(s32 dt) {
    for (s32 k = 0; k < B3V_NPUFFS; k++) {
        B3VPuff *p = &s_pf[k];
        if (!p->life) continue;
        for (s32 t = 0; t < dt; t++) {
            p->age++;
            if (p->age <= 0) continue;
            p->p[0] += p->v[0]; p->p[1] += p->v[1]; p->p[2] += p->v[2];
            p->v[0] *= 0.95f; p->v[2] *= 0.95f; p->v[1] += 0.004f; p->size += 0.12f;
        }
        if (p->age >= p->life) p->life = 0;
    }
}
const B3VPuff *b3vPuffs(void) { return s_pf; }
/* v28.5 kessel: warm exhaust zone (no breath), steam out of the exhaust stack */
s32 b3vWarmCount(void) { return B3V_NWARM_REAL; }
s32 b3vWarmAt(s32 room, const f32 p[3]) {
    for (s32 i = 0; i < B3V_NWARM_REAL; i++) {
        const B3VWarm *w = &kB3vWarm[i];
        f32 dx = p[0] - w->c[0], dz = p[2] - w->c[1];
        if (room > 0 && b3vRoomOfKey(w->room) == room && p[1] >= w->y[0] && p[1] <= w->y[1] && dx * dx + dz * dz <= w->radius * w->radius) return 1;
    }
    return 0;
}
static B3VPuff s_st[B3V_NSTEAM];
static s16 s_steamNext[B3V_NSTEAMVENTS];
void b3vSteamReset(void) { for (s32 i = 0; i < B3V_NSTEAM; i++) s_st[i].life = 0; for (s32 i = 0; i < B3V_NSTEAMVENTS; i++) s_steamNext[i] = 0; }
s32 b3vSteamVentCount(void) { return B3V_NSTEAMVENTS_REAL; }
const B3VSteamVent *b3vSteamVent(s32 i) { return i >= 0 && i < B3V_NSTEAMVENTS_REAL ? &kB3vSteamVents[i] : NULL; }
static void steamEmit(const B3VSteamVent *sv) {
    f32 d[3] = { sv->dir[0], sv->dir[1], sv->dir[2] }, a[3], b[3], l;
    l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (l < 1e-6f) return;
    d[0] /= l; d[1] /= l; d[2] /= l;
    if (fabsf(d[1]) < 0.9f) { a[0] = d[2]; a[1] = 0; a[2] = -d[0]; } else { a[0] = 1; a[1] = 0; a[2] = 0; }   /* a, b: the stack mouth plane */
    l = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); a[0] /= l; a[1] /= l; a[2] /= l;
    b[0] = d[1] * a[2] - d[2] * a[1]; b[1] = d[2] * a[0] - d[0] * a[2]; b[2] = d[0] * a[1] - d[1] * a[0];
    for (s32 k = 0; k < B3V_NSTEAM; k++) {
        B3VPuff *p = &s_st[k];
        f32 ang = rnd() * 2.0f * PI_F, r = sqrtf(rnd()) * sv->radius * 0.5f, up = 0.55f + 0.15f * rnd();
        if (p->life) continue;
        for (s32 i = 0; i < 3; i++) {
            p->p[i] = sv->pos[i] + (a[i] * cosf(ang) + b[i] * sinf(ang)) * r;
            p->v[i] = d[i] * up + (a[i] * cosf(ang) + b[i] * sinf(ang)) * 0.04f;
        }
        p->age = 1; p->life = (s16)(160 + (s32)(rnd() * 40)); p->size = sv->radius * 0.7f;   /* 2.7-3.3 s */
        return;
    }
}
void b3vSteamTick(s32 dt, s32 active) {
    for (s32 k = 0; k < B3V_NSTEAM; k++) {
        B3VPuff *p = &s_st[k];
        if (!p->life) continue;
        for (s32 t = 0; t < dt && p->age < p->life; t++) {
            p->age++;
            p->p[0] += p->v[0]; p->p[1] += p->v[1]; p->p[2] += p->v[2];
            p->v[0] *= 0.992f; p->v[1] *= 0.992f; p->v[2] *= 0.992f; p->size += 0.09f;   /* slows, spreads */
        }
        if (p->age >= p->life) p->life = 0;
    }
    for (s32 i = 0; i < B3V_NSTEAMVENTS_REAL; i++) {
        if (!active) { s_steamNext[i] = 0; continue; }
        s_steamNext[i] -= (s16)dt;
        while (s_steamNext[i] <= 0) { steamEmit(&kB3vSteamVents[i]); s_steamNext[i] += B3V_STEAM_EVERY; }
    }
}
const B3VPuff *b3vSteam(void) { return s_st; }
s32 b3vSteamAlpha(const B3VPuff *p) {
    if (!p->life || p->age <= 0) return 0;
    f32 u = (f32)p->age / (f32)p->life;
    f32 a = u < 0.12f ? u / 0.12f : 1.0f - (u - 0.12f) / 0.88f;
    return (s32)(a * B3V_STEAM_ALPHA + 0.5f);
}
const B3VSmoker *b3vSmoker(void) {
#ifdef B3V_HAVE_SMOKER
    return &kB3vSmoker;
#else
    return NULL;
#endif
}
s32 b3vPuffAlpha(const B3VPuff *p) {
    if (!p->life || p->age <= 0) return 0;
    f32 u = (f32)p->age / (f32)p->life;
    f32 a = u < 0.15f ? u / 0.15f : 1.0f - (u - 0.15f) / 0.85f;
    return (s32)(a * 70.0f + 0.5f);   /* subtle: at most 27 % */
}

/* ------------------------------------------------------------------ 9) fog, intro, crouch, fan */
s32 b3vEnvForRoom(s32 room) { return okRoom(room) && s_surface[room] ? B3V_ENV_SURFACE : B3V_ENV_BUNKER; }
s32 b3vIntroShot(f32 t, f32 T) { return t < T * 0.5f ? 0 : 1; }
s32 b3vCrouchForced(s32 sp) { return (sp & 15) == 1; }
s32 b3vRopeStart(const f32 spawn[3], f32 yaw, f32 out[3], f32 *outYaw) {
    f32 d = yaw - PI_F;
    while (d > PI_F) d -= 2.0f * PI_F;
    while (d < -PI_F) d += 2.0f * PI_F;
    if (!(d > -0.1f && d < 0.1f)) return 0;   /* also refuses NaN */
    out[0] = spawn[0] - sinf(yaw) * B3V_ROPE_BACK; out[1] = spawn[1]; out[2] = spawn[2] - cosf(yaw) * B3V_ROPE_BACK;
    *outYaw = yaw >= PI_F ? yaw - PI_F : yaw + PI_F;   /* turned round: facing the rock / rope */
    return 1;
}
f32 b3vFanStep(f32 *ang, f32 *speed, s32 on, f32 dt) {
    f32 target = on ? B3V_FAN_DPS : 0.0f, acc = B3V_FAN_DPS / B3V_FAN_SPINDOWN_S * dt;
    if (*speed < target) { *speed += acc; if (*speed > target) *speed = target; }
    else if (*speed > target) { *speed -= acc; if (*speed < target) *speed = target; }
    *ang += *speed * (PI_F / 180.0f) * dt;
    while (*ang >= 2 * PI_F) *ang -= 2 * PI_F;
    return *ang;
}
const B3VFan *b3vFan(void) { return &kB3vFan; }

/* ------------------------------------------------------------------ NPC table names (v27 numbering) */
const char *b3vNpcName(const char *name) {
    if (!name) return name;
    for (s32 i = 0; i < B3V_NALIAS; i++) if (!strcmp(kB3vAlias[i][0], name)) return kB3vAlias[i][1];
    return name;
}
s32 b3vNpcAliasCount(void) { return B3V_NALIAS; }

/* ------------------------------------------------------------------ v28.1 bunks */
s32 b3vBunkFits(const f32 surf[3], const f32 head[3], const f32 standup[3]) {
    f32 dx = standup[0] - surf[0], dz = standup[2] - surf[2], l = sqrtf(dx * dx + dz * dz);
    f32 hl = sqrtf(head[0] * head[0] + head[2] * head[2]);
    if (l < 1.0f || hl < 0.5f) return 0;
    if (fabsf(l - B3V_BUNK_SIDE_BG) > 6.0f) return 0;                              /* stand-up pad 96.4 cm beside */
    if (fabsf(surf[1] - standup[1] - B3V_BUNK_SURF_BG) > 3.0f) return 0;            /* lower bunk only */
    return (dx * head[2] - dz * head[0]) / (l * hl) > 0.95f;                        /* the guard's left: (h.z, 0, -h.x) */
}
f32 b3vBunkYaw(const f32 head[3]) { return atan2f(-head[0], -head[2]); }

/* ------------------------------------------------------------------ v28.3 W1 locker door */
f32 b3vLockerDoorStep(f32 cur, s32 anim, f32 frame, f32 animDeg, f32 dt) {
    f32 shut;
    if (dt < 0.0f) dt = 0.0f;
    shut = (cur * 2.5f > B3V_DOOR_SHUT_MIN_DPS ? cur * 2.5f : B3V_DOOR_SHUT_MIN_DPS) * dt;   /* eases shut, ~1 s from 95 deg */
    if (anim == B3V_ANIM_LOCKER_OPEN) {
        /* before the grip a door still swinging shut from the last visit keeps closing (no pop to the anim's 0 deg);
         * from the grip on the anim leads (the hand is on the handle) */
        if (frame < B3V_DOOR_GRIP_F && cur > animDeg + 0.5f) { cur -= shut; return cur < animDeg ? animDeg : cur; }
        return animDeg;
    }
    if (anim == B3V_ANIM_LOCKER_RUMMAGE) return animDeg;
    cur -= shut;
    return cur < 0.0f ? 0.0f : cur;
}

/* ------------------------------------------------------------------ v28.4 NPC v8.4 seams (engine-free) */
f32 b3vWrapPi(f32 a) {
    if (!(a > -1.0e6f && a < 1.0e6f)) return 0.0f;
    while (a > PI_F) a -= 2 * PI_F;
    while (a <= -PI_F) a += 2 * PI_F;
    return a;
}
f32 b3vHeadTurnPull(f32 startYaw, s32 sign, f32 curYaw, f32 lastFrame) {
    f32 d;
    if ((sign != 1 && sign != -1) || !(lastFrame >= B3V_HT_CLEAN_F)) return 0.0f;
    d = b3vWrapPi(startYaw + sign * (PI_F / 2) - curYaw);
    return fabsf(d) > 115.0f * (PI_F / 180.0f) ? 0.0f : d;
}
static f32 dot3(const f32 a[3], const f32 b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void sub3(const f32 a[3], const f32 b[3], f32 o[3]) { o[0] = a[0] - b[0]; o[1] = a[1] - b[1]; o[2] = a[2] - b[2]; }
static f32 clamp01(f32 x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
f32 b3vSegSegDist(const f32 a0[3], const f32 a1[3], const f32 b0[3], const f32 b1[3]) {
    f32 d1[3], d2[3], r[3], p[3], q[3], s, t;
    sub3(a1, a0, d1); sub3(b1, b0, d2); sub3(a0, b0, r);
    f32 a = dot3(d1, d1), e = dot3(d2, d2), f = dot3(d2, r);
    if (a < 1e-9f && e < 1e-9f) { s = t = 0.0f; }
    else if (a < 1e-9f) { s = 0.0f; t = clamp01(f / e); }
    else {
        f32 c = dot3(d1, r);
        if (e < 1e-9f) { t = 0.0f; s = clamp01(-c / a); }
        else {
            f32 b = dot3(d1, d2), den = a * e - b * b;
            s = den > 1e-9f ? clamp01((b * f - c * e) / den) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) { t = 0.0f; s = clamp01(-c / a); }
            else if (t > 1.0f) { t = 1.0f; s = clamp01((b - c) / a); }
        }
    }
    for (s32 k = 0; k < 3; k++) { p[k] = a0[k] + d1[k] * s; q[k] = b0[k] + d2[k] * t; }
    sub3(p, q, r);
    return sqrtf(dot3(r, r));
}
s32 b3vNearMiss(const f32 gun[3], const f32 end[3], const f32 chrFloor[3]) {
    f32 lo[3] = { chrFloor[0], chrFloor[1] + B3V_BODY_LO_BG, chrFloor[2] }, hi[3] = { chrFloor[0], chrFloor[1] + B3V_BODY_HI_BG, chrFloor[2] };
    f32 d[3], g[3];
    sub3(end, gun, d); sub3(chrFloor, gun, g);
    if (dot3(d, d) < 1.0f || dot3(d, g) <= 0.0f) return 0;   /* no shot / the chr is behind the gun */
    return b3vSegSegDist(gun, end, lo, hi) <= B3V_NEAR_MISS_BG;
}
s32 b3vGrateCount(void) { return B3V_NGRATES; }
const B3VGrate *b3vGrate(s32 g) { return g >= 0 && g < B3V_NGRATES ? &kB3vGrates[g] : 0; }
const char *b3vGrateName(s32 g) { return g >= 0 && g < B3V_NGRATES ? kB3vGrates[g].name : "?"; }
const char *b3vGrateDuct(s32 g) { return g >= 0 && g < B3V_NGRATES ? kB3vGrates[g].duct : "?"; }
s32 b3vShotCrossesGrate(s32 g, const f32 p0[3], const f32 p1[3]) {
    const B3VGrate *G;
    f32 d[3], w[3], t, x[3], lo[3], hi[3];
    if (g < 0 || g >= B3V_NGRATES) return 0;
    G = &kB3vGrates[g];
    sub3(p1, p0, d); sub3(G->c, p0, w);
    f32 dn = dot3(d, G->n);
    if (fabsf(dn) < 1e-6f) return 0;
    t = dot3(w, G->n) / dn;
    if (!(t > 0.0f && t <= 1.0f)) return 0;
    for (s32 k = 0; k < 3; k++) {
        x[k] = p0[k] + d[k] * t; lo[k] = hi[k] = G->bolt[0][k];
        for (s32 b = 1; b < 4; b++) { if (G->bolt[b][k] < lo[k]) lo[k] = G->bolt[b][k]; if (G->bolt[b][k] > hi[k]) hi[k] = G->bolt[b][k]; }
    }
    for (s32 k = 0; k < 3; k++) {
        if (fabsf(G->n[k]) > 0.5f) continue;   /* the plane's own axis */
        if (x[k] < lo[k] - B3V_GRATE_EDGE_BG || x[k] > hi[k] + B3V_GRATE_EDGE_BG) return 0;
    }
    return 1;
}
s32 b3vShaftAbove(const f32 bond[3], const f32 mn[3], const f32 mx[3]) {
    if (!(mx[0] > mn[0] && mx[2] > mn[2])) return 0;
    if (bond[0] < mn[0] || bond[0] > mx[0] || bond[2] < mn[2] || bond[2] > mx[2]) return 0;
    return bond[1] >= mx[1] - B3V_SHAFT_TOL_BG && bond[1] <= mx[1] + B3V_SHAFT_ABOVE_BG;
}
void b3vChrDir(f32 yaw, const f32 l[3], f32 o[3]) {
    f32 sy = sinf(yaw), cy = cosf(yaw);   /* facing (sin, cos), his right (cos, -sin) */
    o[0] = l[0] * cy + l[2] * sy; o[1] = l[1]; o[2] = -l[0] * sy + l[2] * cy;
}
void b3vChrLocal(const f32 fl[3], f32 yaw, f32 s, const f32 l[3], f32 o[3]) {
    f32 r[3] = { l[0] * s, l[1] * s, l[2] * s };
    b3vChrDir(yaw, r, o);
    o[0] += fl[0]; o[1] += fl[1]; o[2] += fl[2];
}
f32 b3vBeamLen(const f32 o[3], const f32 t[3]) {
    f32 d[3]; sub3(t, o, d);
    f32 l = sqrtf(dot3(d, d)) + 60.0f;
    return l < B3V_BEAM_LEN_MIN_BG ? B3V_BEAM_LEN_MIN_BG : l > B3V_BEAM_LEN_MAX_BG ? B3V_BEAM_LEN_MAX_BG : l;
}
static f32 endOn(const f32 p[3], const f32 dir[3], const f32 cam[3]) {   /* |cos| between the beam and the view ray */
    f32 v[3]; sub3(p, cam, v);
    f32 l = sqrtf(dot3(v, v));
    return l < 1e-3f ? 1.0f : fabsf(dot3(v, dir)) / l;
}
s32 b3vBeamQuads(const f32 o[3], const f32 dir[3], f32 len, const f32 cam[3], B3VBeamQuad out[B3V_BEAM_SEG]) {
    f32 dl = sqrtf(dot3(dir, dir)), D[3], tn = sinf(B3V_BEAM_HALF_DEG * (PI_F / 180.0f)) / cosf(B3V_BEAM_HALF_DEG * (PI_F / 180.0f));
    s32 n = 0;
    if (dl < 1e-6f || !(len > 0.0f)) return 0;
    for (s32 k = 0; k < 3; k++) D[k] = dir[k] / dl;
    for (s32 sg = 0; sg < B3V_BEAM_SEG; sg++) {
        f32 t0 = len * sg / B3V_BEAM_SEG, t1 = len * (sg + 1) / B3V_BEAM_SEG, P0[3], P1[3], M[3], v[3], w[3], wl;
        for (s32 k = 0; k < 3; k++) { P0[k] = o[k] + D[k] * t0; P1[k] = o[k] + D[k] * t1; M[k] = (P0[k] + P1[k]) * 0.5f; }
        sub3(M, cam, v);
        w[0] = D[1] * v[2] - D[2] * v[1]; w[1] = D[2] * v[0] - D[0] * v[2]; w[2] = D[0] * v[1] - D[1] * v[0];
        wl = sqrtf(dot3(w, w));
        if (wl < 1e-4f) continue;   /* seen exactly end-on: the glow carries it */
        for (s32 k = 0; k < 3; k++) w[k] /= wl;
        f32 c = endOn(M, D, cam), fade = 1.0f - c * c * c * c;
        f32 r0 = 1.2f + t0 * tn, r1 = 1.2f + t1 * tn;
        u8 a0 = (u8)(B3V_BEAM_ALPHA * fade * (1.0f - t0 / len)), a1 = (u8)(B3V_BEAM_ALPHA * fade * (1.0f - t1 / len));
        for (s32 k = 0; k < 3; k++) {
            out[n].p[0][k] = P0[k] - w[k] * r0; out[n].p[1][k] = P0[k] + w[k] * r0;
            out[n].p[2][k] = P1[k] + w[k] * r1; out[n].p[3][k] = P1[k] - w[k] * r1;
        }
        out[n].a[0] = out[n].a[1] = a0; out[n].a[2] = out[n].a[3] = a1;
        n++;
    }
    return n;
}
s32 b3vBeamGlowAlpha(const f32 o[3], const f32 dir[3], const f32 cam[3]) {
    f32 dl = sqrtf(dot3(dir, dir)), D[3];
    if (dl < 1e-6f) return 0;
    for (s32 k = 0; k < 3; k++) D[k] = dir[k] / dl;
    f32 v[3]; sub3(cam, o, v);
    f32 l = sqrtf(dot3(v, v)), c = l < 1e-3f ? 1.0f : dot3(v, D) / l;   /* + = the lens points at the camera */
    return (s32)(90.0f + 140.0f * clamp01(c));
}
s32 b3vCueSfx(s32 cue, s32 *vol) {
    switch (cue) {
    case 0: if (vol) *vol = 20000; return EMPTY_GUN_FIRE_SFX;    /* mag out f14: the latch */
    case 1: if (vol) *vol = 22000; return PICKUP_AMMO_SFX;       /* mag in f43: the clip seats */
    case 2: if (vol) *vol = 24000; return GUN_RIFLECOCK_SFX;     /* slap f49 */
    default: if (vol) *vol = 0; return -1;                        /* 3 = SHOT_1H: a stock shot (glue), no extra sfx */
    }
}

/* ------------------------------------------------------------------ v28.5 W1 locker move exception (option a) */
void b3vLockerExReset(B3VLockerEx *e) { e->chr = -1; e->phase = 0; e->legal[0] = e->legal[1] = 0.0f; e->held = 0; e->last = B3V_LK_STOCK; }
s32 b3vLockerCorridor(f32 x, f32 z) { return x >= B3V_LK_X0 && x <= B3V_LK_X1 && z >= B3V_LK_Z0 && z <= B3V_LK_Z1; }
s32 b3vLockerExStep(B3VLockerEx *e, s32 chrnum, s32 inAnim, s32 inW1, const f32 src[2], f32 dst[2]) {
    e->last = B3V_LK_STOCK;
    if (e->chr >= 0 && e->chr != chrnum) return B3V_LK_STOCK;   /* one chr at a time; everybody else: stock */
    if (e->chr < 0) {
        if (!inAnim || !inW1 || !b3vLockerCorridor(src[0], src[1])) return B3V_LK_STOCK;
        e->chr = chrnum; e->legal[0] = src[0]; e->legal[1] = src[1]; e->held = 0;   /* he got here by stock moves: legal */
    }
    if (!inW1 || !b3vLockerCorridor(src[0], src[1])) { b3vLockerExReset(e); return B3V_LK_STOCK; }   /* out: stock again */
    e->phase = inAnim ? 1 : 2;
    if (b3vLockerCorridor(dst[0], dst[1])) { e->held = 0; return e->last = B3V_LK_TAKE; }
    if (e->held >= B3V_LK_HELD_MAX) {   /* held at the corridor edge: one step back toward the legal spot */
        f32 sx = dst[0] - src[0], sz = dst[1] - src[1], lx = e->legal[0] - src[0], lz = e->legal[1] - src[1];
        f32 st = sqrtf(sx * sx + sz * sz), ll = sqrtf(lx * lx + lz * lz);
        if (st < 0.5f) st = 0.5f;
        if (ll <= st || ll < 1e-3f) { dst[0] = e->legal[0]; dst[1] = e->legal[1]; }
        else { dst[0] = src[0] + lx / ll * st; dst[1] = src[1] + lz / ll * st; }
        return e->last = B3V_LK_TAKE;   /* src and the legal spot are in the (convex) corridor: so is dst */
    }
    return e->last = B3V_LK_FROM_LEGAL;
}
void b3vLockerExResult(B3VLockerEx *e, s32 chrnum, s32 moved) {
    if (e->chr != chrnum || e->last != B3V_LK_FROM_LEGAL) return;
    if (moved) e->held = 0; else e->held++;
}

/* ------------------------------------------------------------------ v28.5 thermos prop (SMOKE_LEAN 76) */
void b3vThermosOffset(const f32 a[3], const f32 r0[3], f32 yaw, s16 out[3]) {
    f32 dx = (a[0] - r0[0]) / B3V_RAW_PER_BG, dy = (a[1] - r0[1]) / B3V_RAW_PER_BG, dz = (a[2] - r0[2]) / B3V_RAW_PER_BG;
    f32 fx = sinf(yaw), fz = cosf(yaw), w[3];
    w[0] = dx * fz + dz * fx; w[1] = dy; w[2] = -dx * fx + dz * fz;   /* right (cos, -sin), facing (sin, cos) */
    for (s32 k = 0; k < 3; k++) { f32 v = w[k]; if (v != v) v = 0; if (v > 2000) v = 2000; if (v < -2000) v = -2000; out[k] = (s16)(v >= 0 ? v + 0.5f : v - 0.5f); }
}
s32 b3vThermosVerts(s32 *v0, s32 *nv) { *v0 = B3V_THERMOS_V0; *nv = B3V_THERMOS_NV; return B3V_THERMOS_NV > 0; }
s32 b3vPreviewBoltLocked(s32 bolt) { return bolt >= 0 && bolt < b3vBoltCount() && !strcmp(kB3vGrates[bolt / 4].name, B3V_PREVIEW_GRATE); }

/* ------------------------------------------------------------------ v28.5.1 security cameras: own storey, not in the intro */
s32 b3vCctvSees(f32 mountY, f32 lookY, f32 bondY, s32 introRunning, s32 stock) {
    if (!stock || introRunning) return 0;
    return bondY <= mountY + B3V_CCTV_ABOVE_BG && bondY >= lookY - B3V_CCTV_BELOW_BG;
}
