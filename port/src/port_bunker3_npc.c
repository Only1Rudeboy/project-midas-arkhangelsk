/* port_bunker3_npc.c - v27.1 Bunker 3 guard rows and types (engine-free; see the header). */
#include "port_bunker3_npc.h"
extern int strcmp(const char *, const char *);
#include "port_bunker3_rules.h"
#include "bondconstants.h"
extern float atan2f(float, float);
extern float sqrtf(float);
extern float sinf(float);
extern float cosf(float);
#include "port_bunker3_npc_tbl.h"

const B3NpcRow *const g_b3NpcRows = kB3NpcRows;
const s32 g_b3NpcNRows = B3N_NROWS;

/* plan v2 2.1 (still valid in v3; v3 1.2: Speznas / sniper without a hat = 2 props) */
static const B3NpcType kTypes[B3N_NTYPES] = {
    /* name           body                              head              hat                weapon                 item               hp   vest acc  spd gren 007  hear  vis cost civ */
    { "standard",     BODY_Arctic_Commando,             -1,               PROP_HATFURRYBLACK, PROP_CHRKALASH,       ITEM_AK47,        4.0f, 0.0f,   0,  0, 0x00, 0x00, 1000, 100, 3, 0 },
    { "off-duty",     BODY_Russian_Infantry,            -1,               -1,                PROP_CHRTT33,          ITEM_TT33,        4.0f, 0.0f, -20,  0, 0x00, 0x00,  700,  70, 2, 0 },
    { "spetsnaz",     BODY_Siberian_Special_Forces,     -1,               -1,                PROP_CHRMP5KSIL,       ITEM_MP5KSIL,     6.0f, 0.0f,  30, 30, 0x33, 0x55, 1200, 125, 2, 0 },
    { "officer",      BODY_Russian_Commandant,          -1,               PROP_HATPEAKED,    PROP_CHRTT33,          ITEM_TT33,        4.0f, 2.0f,   0, 50, 0x00, 0x00, 1000, 100, 3, 0 },
    { "heavy",        BODY_Siberian_Guard_2,            -1,               PROP_HATHELMET,    PROP_CHRFNP90,         ITEM_FNP90,       6.0f, 8.0f, -20,  0, 0x00, 0x00,  800,  80, 3, 0 },
    { "sniper",       BODY_Siberian_Special_Forces,     -1,               -1,                PROP_CHRSNIPERRIFLE,   ITEM_SNIPERRIFLE, 4.0f, 0.0f,  50, 30, 0x00, 0x00,  500, 100, 2, 0 },   /* v27.2: base vision; x2 only in the +-30 deg cone (b3nConeVision) */
    { "commandant",   BODY_Siberian_Guard_1_Mishkin,    BODY_Male_Graeme, PROP_HATPEAKED,    PROP_CHRKALASH,        ITEM_AK47,        6.0f, 8.0f,  50, 50, 0x80, 0x80, 1000, 100, 3, 0 },
    { "civilian",     BODY_Scientist_1_Male,            -1,               -1,                -1,                    -1,               4.0f, 0.0f,   0,  0, 0x00, 0x00, 1000,  80, 1, 1 },
};
const B3NpcType *b3nType(s32 t) { return t >= 0 && t < B3N_NTYPES ? &kTypes[t] : 0; }
s32 b3nRowActive(const B3NpcRow *r, s32 diff) { return r && r->minDiff <= diff; }
s32 b3nRowCost(const B3NpcRow *r) { return kTypes[r->type].cost; }
void b3nCount(s32 diff, B3NpcCount *c) {
    s32 i;
    for (i = 0; i < B3N_NTYPES; i++) c->byType[i] = 0;
    c->rows = c->fighters = c->civilians = c->props = 0;
    for (i = 0; i < B3N_NROWS; i++) {
        const B3NpcRow *r = &kB3NpcRows[i];
        if (!b3nRowActive(r, diff)) continue;
        c->rows++; c->byType[r->type]++; c->props += b3nRowCost(r);
        if (kTypes[r->type].civilian) c->civilians++; else c->fighters++;
    }
    c->figures = c->rows + 1;   /* + the prisoner (unarmed, 1 prop) */
    c->props += 1;
}
s32 b3nSquadType(s32 k) { return k < 2 ? B3N_STD : B3N_ELI; }
s32 b3nSquadProps(s32 diff) { s32 n = b3rSquadSize(diff), p = 0; for (s32 k = 0; k < n; k++) p += kTypes[b3nSquadType(k)].cost; return p; }
f32 b3nFaceYaw(const f32 *from, const f32 *to, s32 away) {
    f32 dx = to[0] - from[0], dz = to[2] - from[2];
    if (away) { dx = -dx; dz = -dz; }
    return atan2f(dx, dz);
}
void b3nSideBySide(const f32 *at, const f32 *prev, const f32 *next, f32 spacing, f32 out[2][3]) {
    f32 dx = next[0] - prev[0], dz = next[2] - prev[2], l = sqrtf(dx * dx + dz * dz);
    if (l < 1e-3f) { dx = 0.0f; dz = 1.0f; l = 1.0f; }
    f32 px = -dz / l * spacing * 0.5f, pz = dx / l * spacing * 0.5f;
    out[0][0] = at[0] + px; out[0][1] = at[1]; out[0][2] = at[2] + pz;
    out[1][0] = at[0] - px; out[1][1] = at[1]; out[1][2] = at[2] - pz;
}
void b3nSitPlace(const f32 *pad, const f32 *look, f32 seatBg, f32 *floorPos, f32 *yaw) {
    floorPos[0] = pad[0]; floorPos[1] = pad[1] - seatBg; floorPos[2] = pad[2];
    *yaw = atan2f(look[0], look[2]);
}

/* ---- v27.2 ---- */
s32 b3nLeash(s32 homeRoom, s32 room, s32 *outTicks, s32 dt) {
    if (homeRoom < 0 || room < 0 || room == homeRoom) { *outTicks = 0; return 0; }
    *outTicks += dt;
    return *outTicks >= B3N_LEASH_TICKS;
}
f32 b3nConeVision(f32 base, f32 facingYaw, f32 dx, f32 dz) {
    f32 l = sqrtf(dx * dx + dz * dz);
    if (l < 1e-3f) return base * 2.0f;
    f32 c = (sinf(facingYaw) * dx + cosf(facingYaw) * dz) / l;
    return c >= cosf(B3N_CONE_DEG * 0.0174532925f) ? base * 2.0f : base;
}
s32 b3nRadioReaches(f32 dist_m, const char *roomKey) {
    return dist_m <= B3N_VOICE_M || (roomKey && roomKey[0] == 'G');
}
s32 b3nTurnPhase(s32 now, s32 every, s32 sec) {
    if (every <= 0 || sec <= 0) return 0;
    s32 t = now % (every * 60);
    return t >= (every - sec) * 60;
}
f32 b3nTurnYaw(s32 phase, f32 padLookX, f32 padLookZ, const B3NpcRow *r) {
    if (!phase) return atan2f(B3N_TURN_REST_X, B3N_TURN_REST_Z);
    if (padLookX != 0.0f || padLookZ != 0.0f) return atan2f(padLookX, padLookZ);
    return atan2f(r->turnLook[0], r->turnLook[1]);
}
s32 b3nReinfSize(s32 diff) { return diff >= 2 ? 2 : 0; }
s32 b3nReinfFromT3(s32 squadActive) { return squadActive != 0; }
s32 b3nReinfProps(s32 diff) { return b3nReinfSize(diff) * kTypes[B3N_STD].cost; }

/* ---- v27.3 ---- */
s32 b3nRadioResponse(const B3NpcRow *r) {
    if (!r || kTypes[r->type].civilian) return B3N_RADIO_NONE;
    return r->type == B3N_HVY ? B3N_RADIO_HOLD : B3N_RADIO_ALERT;
}
s32 b3nHeavyStep(B3NHeavy *h, s32 homeRoom, s32 room, s32 radioCall, s32 dt) {
    if (radioCall) h->alerted = 1;   /* nothing else: no move order, no reset of outT */
    if (b3nLeash(homeRoom, room, &h->outT, dt)) { h->outT = 0; h->returns++; return 1; }
    return 0;
}
void b3nAlarmInputs(s32 sirenRunning, s32 sirenRising, s32 sirenEver, s32 radioCalled, B3PEvents *pe, B3ObjInput *oi) {
    (void)radioCalled;   /* not an alarm (NPC bot, v27.3) */
    if (pe) { pe->alarmRunning = sirenRunning; pe->alarmRising = sirenRising; }
    if (oi) oi->alarmEver = sirenEver;
}

/* v28: live type / behaviour (see the header) */
static s32 exSniper(const B3NpcRow *r) { return r->type == B3N_SNP && !strcmp(r->pad, B3N_EX_SNIPER_PAD); }
s32 b3nLiveType(const B3NpcRow *r) { return exSniper(r) ? B3N_STD : r->type; }
s32 b3nLiveBeh(const B3NpcRow *r) { return exSniper(r) && r->beh == B3N_SNIPER ? B3N_POST : r->beh; }
s32 b3nLiveCost(const B3NpcRow *r) { return kTypes[b3nLiveType(r)].cost; }
void b3nCountLive(s32 diff, B3NpcCount *c) {
    s32 i;
    for (i = 0; i < B3N_NTYPES; i++) c->byType[i] = 0;
    c->rows = c->fighters = c->civilians = c->props = 0;
    for (i = 0; i < B3N_NROWS; i++) {
        const B3NpcRow *r = &kB3NpcRows[i];
        s32 t = b3nLiveType(r);
        if (!b3nRowActive(r, diff)) continue;
        c->rows++; c->byType[t]++; c->props += kTypes[t].cost;
        if (kTypes[t].civilian) c->civilians++; else c->fighters++;
    }
    c->figures = c->rows + 1;
    c->props += 1;
}
