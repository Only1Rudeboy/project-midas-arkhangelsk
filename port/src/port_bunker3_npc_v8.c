/* port_bunker3_npc_v8.c - NPC bot plan v8: Bunker 3 guard behaviour, engine-free part (see the header). */
#include "port_bunker3_npc_v8.h"
extern int strcmp(const char *, const char *);
extern float sqrtf(float);
#include "port_bunker3_npc_v8_tbl.h"

const B3V8Row *const g_b3v8Rows = kB3V8Rows; const s32 g_b3v8NRows = B3V8_NROWS;
const B3V8Grate *const g_b3v8Grates = kB3V8Grates; const s32 g_b3v8NGrates = B3V8_NGRATES;
const B3V8Cover *const g_b3v8Covers = kB3V8Covers; const s32 g_b3v8NCovers = B3V8_NCOVERS;
const B3V8Hub *const g_b3v8Hubs = kB3V8Hubs;       const s32 g_b3v8NHubs = B3V8_NHUBS;
const B3V8Hub *const g_b3v8Flee = kB3V8Flee;       const s32 g_b3v8NFlee = B3V8_NFLEE;
const char *const g_b3v8RadioPad = B3V8_RADIO_PAD;
const B3V8PadMove *const g_b3v8PadMoves = kB3V8PadMoves; const s32 g_b3v8NPadMoves = B3V8_NPADMOVES;
const B3V8Lighter *const g_b3v8Lighter = kB3V8Lighter; const s32 g_b3v8NLighter = B3V8_NLIGHTER;
const char *const g_b3v8ShiftRelief = B3V8_SHIFT_RELIEF, *const g_b3v8ShiftPost = B3V8_SHIFT_POST;   /* v8.6 */
const char *const *const g_b3v8ShiftSleepers = kB3V8ShiftSleepers; const s32 g_b3v8NShiftSleepers = B3V8_NSHIFTSLEEPERS;

const B3V8Row *b3v8Row(s32 row) { return row >= 0 && row < B3V8_NROWS ? &kB3V8Rows[row] : 0; }
const char *b3v8HubOf(const char *room) {
    for (s32 i = 0; room && i < B3V8_NHUBS; i++) if (!strcmp(kB3V8Hubs[i].room, room)) return kB3V8Hubs[i].hub;
    return 0;
}
static s32 clampd(s32 d) { return d < 0 ? 0 : d > 3 ? 3 : d; }
/* v8.1: Bunker 3 novelties on every difficulty (Rudi 11.11.): Agent keeps the radio check / dark look-around /
 * grate traces / footprints / shift, only gentler; harder steps (dark search walk, door traces, body siren, 007 dodge
 * and cover) stay difficulty scaling */
s32 b3v8RadioPeriod(s32 diff) { static const s32 s[4] = { 150, 120, 90, 90 }; return s[clampd(diff)] * B3V8_TPS; }
s32 b3v8RadioGap(void) { return 2 * B3V8_TPS; }
s32 b3v8PartnerWait(s32 diff) { static const s32 s[4] = { 30, 20, 15, 15 }; return s[clampd(diff)] * B3V8_TPS; }
s32 b3v8SuspTicks(s32 diff) { static const s32 s[4] = { 30, 45, 60, 60 }; return s[clampd(diff)] * B3V8_TPS; }
f32 b3v8SuspHearing(s32 diff) { static const f32 f[4] = { 1.3f, 1.4f, 1.5f, 1.6f }; return f[clampd(diff)]; }
f32 b3v8DarkVision(s32 diff) { static const f32 f[4] = { 0.4f, 0.5f, 0.5f, 0.6f }; return f[clampd(diff)]; }
s32 b3v8DarkSearch(s32 diff) { return diff <= 1 ? 1 : 2; }
s32 b3v8BodySiren(s32 diff, f32 nearestOtherGuard_m) { return diff >= 2 && !(nearestOtherGuard_m <= B3V8_BODY_HELP_M); }
s32 b3v8Traces(s32 diff) {
    return diff <= 1 ? (B3V8_TRACE_BODY | B3V8_TRACE_GRATE) : (B3V8_TRACE_BODY | B3V8_TRACE_GRATE | B3V8_TRACE_DOOR);
}
s32 b3v8FootprintsOn(s32 diff) { (void)diff; return 1; }
s32 b3v8PairOn(s32 diff, s32 pairFrom) { return diff >= pairFrom; }
s32 b3v8ShiftOn(s32 diff) { (void)diff; return 1; }
s32 b3v8ThreatTicks(s32 diff) { return (diff <= 0 ? 10 : 20) * B3V8_TPS; }
s32 b3v8IdleDelay(f32 rnd) { if (rnd < 0.0f) rnd = 0.0f; if (rnd > 1.0f) rnd = 1.0f; return (s32)((25.0f + 20.0f * rnd) * B3V8_TPS); }
s32 b3v8AnchorDue(f32 rnd) { return rnd < (1.0f / 3.0f); }
s32 b3v8DodgeOk(s32 diff, s32 done, s32 sinceLast, f32 rnd) {
    if (diff < 3 || done >= 2) return 0;              /* 007 only, at most twice */
    if (done > 0 && sinceLast < 6 * B3V8_TPS) return 0;
    return rnd < 0.12f;                               /* per 1 s check: rare */
}
s32 b3v8CoverPick(s32 diff, s32 room, const s32 *coverRoom, const f32 *guard, const f32 *bond, const f32 (*coverPos)[3], const f32 (*coverLook)[3],
                  const u8 *used, s32 n, f32 rnd) {
    s32 best = -1; f32 bd = 0.0f, lim = B3V8_COVER_M * 53.93f;
    if (diff < 3 || room < 0 || rnd >= (1.0f / 3.0f)) return -1;
    for (s32 i = 0; i < n; i++) {
        if ((used && used[i]) || coverRoom[i] != room) continue;
        f32 dx = coverPos[i][0] - guard[0], dz = coverPos[i][2] - guard[2], d = sqrtf(dx * dx + dz * dz);
        f32 bx = bond[0] - coverPos[i][0], bz = bond[2] - coverPos[i][2];
        if (d > lim || coverLook[i][0] * bx + coverLook[i][2] * bz <= 0.0f) continue;   /* Bond must be in front of the cover */
        if (best < 0 || d < bd) { best = i; bd = d; }
    }
    return best;
}
s32 b3v8GrateRole(s32 type, s32 beh, s32 grate, s32 isSmoker) {
    if (type == B3N_ZIV) return B3V8_GR_NONE;                         /* civilians carry on (3.4.1) */
    if (beh == B3N_BUNK) return B3V8_GR_NONE;                         /* asleep */
    if (isSmoker && grate >= 0 && grate < B3V8_NGRATES && kB3V8Grates[grate].smokerSkip) return B3V8_GR_NONE;
    if (type == B3N_HVY || type == B3N_BOS) return B3V8_GR_TURN;       /* heavy stays at its MG, the boss at his post: turn only */
    if (beh == B3N_SIT) return B3V8_GR_STAND;
    return B3V8_GR_SEARCH;                                            /* the nearest searcher becomes the lamp (runtime) */
}
s32 b3v8FleePick(const f32 *danger, const f32 (*cand)[3], s32 n) {
    s32 best = -1; f32 bd = 3.0f * 53.93f;
    for (s32 i = 0; i < n; i++) {
        f32 dx = cand[i][0] - danger[0], dz = cand[i][2] - danger[2], d = sqrtf(dx * dx + dz * dz);
        if (d > bd) { bd = d; best = i; }
    }
    return best;
}
f32 b3v8Rand(u32 *seed) { *seed = *seed * 1664525u + 1013904223u; return (f32)((*seed >> 8) & 0xFFFFFF) / 16777216.0f; }
s32 b3v8RowAlarm(s32 row, s32 diff) {
    const B3V8Row *x = b3v8Row(row);
    if (row < 0 || row >= g_b3NpcNRows) return 0;
    if (g_b3NpcRows[row].alarm) return g_b3NpcRows[row].alarm;
    return x && x->alarmExtra && diff >= x->alarmFrom ? x->alarmExtra : 0;
}
typedef char b3v8_assert_grates[B3V8_NGRATES <= B3V8_MAXGRATES ? 1 : -1];
typedef char b3v8_assert_covers[B3V8_NCOVERS <= B3V8_MAXCOVERS ? 1 : -1];
typedef char b3v8_assert_rows[B3V8_NROWS <= B3V8_MAXGD ? 1 : -1];
typedef char b3v8_assert_hubs[B3V8_NHUBS <= B3V8_MAXHUBS ? 1 : -1];
typedef char b3v8_assert_flee[B3V8_NFLEE <= B3V8_MAXFLEE ? 1 : -1];

/* ---- v8.4 reactions (Animation Bot anim-v25fix bacf6ff 69/70, 9793cb7 71-75, README anim_b3aim / anim_b3react) ---- */
static const B3V8Cue kCues[] = {
    { 73, 14, B3V8_CUE_MAG_OUT }, { 73, 43, B3V8_CUE_MAG_IN }, { 73, 49, B3V8_CUE_MAG_SLAP },   /* RELOAD sound cues */
    { 72, 6, B3V8_CUE_SHOT_1H }, { 72, 26, B3V8_CUE_SHOT_1H }, { 72, 44, B3V8_CUE_SHOT_1H },    /* SHOULDER_HOLD one-handed shots */
};
const B3V8Cue *const g_b3v8Cues = kCues; const s32 g_b3v8NCues = (s32)(sizeof kCues / sizeof kCues[0]);
typedef struct { s16 anim, frames, loop, n; s16 w[4][2]; } B3V8Brk;
static const B3V8Brk kBrk[] = {
    { 69, 163, 1, 0, {{0}} },                                        /* AIM_UP: any frame (cleanest f0 / f162) */
    { 70, 163, 1, 0, {{0}} },                                        /* FLASHLIGHT_UP: any frame */
    { 71, 60, 1, 0, {{0}} },                                         /* LIMP: walk cycle, any frame (cleanest f0-11 / f23-39 / f58-59) */
    { 72, 60, 1, 4, {{0, 5}, {14, 25}, {34, 43}, {52, 59}} },        /* SHOULDER_HOLD: between the kicks */
    { 73, 84, 0, 2, {{0, 8}, {61, 83}} },                            /* RELOAD: left hand on the gun */
    { 74, 50, 0, 2, {{0, 3}, {35, 49}} },                            /* DUCK: root near idle height */
    { 75, 72, 0, 2, {{0, 3}, {59, 71}} },                            /* HEAD_TURN: before the head moves / feet planted */
};
static const B3V8Brk *brk(s32 a) { for (u32 i = 0; i < sizeof kBrk / sizeof kBrk[0]; i++) if (kBrk[i].anim == a) return &kBrk[i]; return 0; }
s32 b3v8AnimFrames(s32 a) { const B3V8Brk *b = brk(a); return b ? b->frames : 0; }
s32 b3v8AnimLoop(s32 a) { const B3V8Brk *b = brk(a); return b ? b->loop : 0; }
s32 b3v8BreakOk(s32 a, f32 f) {
    const B3V8Brk *b = brk(a);
    if (!b || !b->n) return 1;
    for (s32 i = 0; i < b->n; i++) if (f >= (f32)b->w[i][0] - 0.01f && f <= (f32)b->w[i][1] + 0.99f) return 1;   /* frame f..f+1 counts as f */
    return 0;
}
/* bondaicommands.h HITTARGET: 1 L foot, 2 L leg, 3 L thigh, 4 R foot, 5 R leg, 6 R thigh, 9 L hand, 10 L arm, 11 L shoulder
 * (asserted against the HIT_* names in port_bunker3_guards_v8.inc) */
s32 b3v8HitLeg(s32 h) { return h >= 1 && h <= 3 ? 2 : h >= 4 && h <= 6 ? 1 : 0; }
s32 b3v8HitLeftArm(s32 h) { return h >= 9 && h <= 11; }
s32 b3v8NoiseSide(f32 yaw, f32 dx, f32 dz) {
    extern float sinf(float); extern float cosf(float); extern float atan2f(float, float);
    f32 fw = dx * sinf(yaw) + dz * cosf(yaw), rt = dx * cosf(yaw) - dz * sinf(yaw);
    f32 deg = atan2f(rt, fw) * 57.29578f, a = deg < 0.0f ? -deg : deg;
    if (a < B3V8_SIDE_MIN_DEG || a > B3V8_SIDE_MAX_DEG) return 0;
    return deg > 0.0f ? 1 : -1;
}
