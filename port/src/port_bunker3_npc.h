/* port_bunker3_npc: v27.1 Bunker 3 guards (NPC bot plan v3), engine-free part:
 * the rows (port_bunker3_npc_tbl.h, generated), the types (plan v2 2.1: body, hat, weapon,
 * health, vest, accuracy, speed, grenades, vision/hearing, prop cost), counts per difficulty,
 * the alarm squad's types, facing and the side-by-side pincer points. Harness:
 * port/tools/bunker3_v27_1/test.sh. Difficulty 0 Agent .. 3 007. */
#ifndef PORT_BUNKER3_NPC_H
#define PORT_BUNKER3_NPC_H
#include <ultra64.h>
#include "port_bunker3_rules.h"

enum { B3N_STD, B3N_MAN, B3N_ELI, B3N_OFF, B3N_HVY, B3N_SNP, B3N_BOS, B3N_ZIV, B3N_NTYPES };
enum { B3N_POST, B3N_PATROL, B3N_SIT, B3N_BUNK, B3N_CIV, B3N_FLEE, B3N_SNIPER, B3N_AMBUSH };
#define B3N_MAXROUTE 4
#define B3N_NROWS_MAX 80
typedef struct {
    const char *pad, *room;
    u8 type, minDiff, beh, prio;     /* prio: plan 3.3 cut order (99 = never) */
    u8 alarm;                        /* Melder A01..A10 -> alarm raiser on that alarm; 0 none */
    s16 body;                        /* -1 = the type's body */
    u8 nroute; const char *route[B3N_MAXROUTE];   /* PATROL loop / FLEE target */
    s8 stopAt; u8 stopSec;           /* stop at route[stopAt] for stopSec */
    const char *face; u8 faceAway;   /* during the stop: face this name (or away from it) */
    const char *alt;                 /* BUNK: stand pad until the bunk anims exist (stage 3) */
    u8 turnEvery, turnSec;           /* v27.2 POST: every turnEvery s look turnSec s along turnLook (x, z) */
    f32 turnLook[2];
} B3NpcRow;

typedef struct {
    const char *name;
    s16 body, head;                  /* head -1 = random */
    s16 hat, weaponProp, item;       /* -1 none */
    f32 health, vest;                /* chrSetMaxDamage / chrAddHealth, as the stock AI commands */
    s8 accuracy, speed;
    u8 grenade, grenade007;          /* grenadeprob (0..255) below 007 / on 007 */
    u16 hearing, vision;             /* GuardRecord health (hearing x1000) / ReactionTime (vision) */
    u8 cost;                         /* props: chr + weapon + hat */
    u8 civilian;
} B3NpcType;

extern const B3NpcRow *const g_b3NpcRows;
extern const s32 g_b3NpcNRows;
const B3NpcType *b3nType(s32 t);
s32 b3nRowActive(const B3NpcRow *r, s32 diff);
s32 b3nRowCost(const B3NpcRow *r);
/* figures incl. the prisoner (1 prop), props incl. the prisoner */
typedef struct { s32 rows, figures, fighters, civilians, props, byType[B3N_NTYPES]; } B3NpcCount;
void b3nCount(s32 diff, B3NpcCount *c);
/* alarm squad member k (order Z1_alarm2, 3, 1, 4): SA 2 std, 00 + 1 Speznas, 007 2 std + 2 Speznas */
s32 b3nSquadType(s32 k);
s32 b3nSquadProps(s32 diff);
/* a stop facing: yaw (atan2 x, z) from 'from' to 'to', or the opposite with away */
f32 b3nFaceYaw(const f32 *from, const f32 *to, s32 away);
/* pincer: 2 side by side at 'at', perpendicular to the route (prev -> next), half spacing each side */
void b3nSideBySide(const f32 *at, const f32 *prev, const f32 *next, f32 spacing, f32 out[2][3]);
/* sit (rows SIT): chr floor = seat pad Y - seat height, root X/Z on the pad, facing = look */
#define B3N_SEAT_CM 44.5f
#define B3N_BUNK_LOWER_CM 59.3f
/* ---- v27.2 ---- */
/* 1) heavy guards: alerted, they follow only to their room border. Returns 1 when the chr has
 * been outside its home room for B3N_LEASH_TICKS in a row (doorway hysteresis) -> back to the post. */
#define B3N_LEASH_TICKS 30
s32 b3nLeash(s32 homeRoom, s32 room, s32 *outTicks, s32 dt);
/* 2) sniper: vision x2 only inside +-30 deg of the facing, x1 outside */
#define B3N_CONE_DEG 30.0f
f32 b3nConeVision(f32 base, f32 facingYaw, f32 dx, f32 dz);
/* 3) G6 radio call (Fernmelder: radio instead of the alarm): after B3N_RADIO_TICKS alerted and
 * alive, the voice (8 m) wakes every guard within 8 m and the radio the fighters of the G wing
 * (rooms G*); no siren, O3 unaffected. */
#define B3N_RADIO_TICKS 90
#define B3N_VOICE_M 8.0f
#define B3N_RADIO_PAD "G6_hub"
s32 b3nRadioReaches(f32 dist_m, const char *roomKey);
/* v27.3 (NPC bot): how a reached guard answers the radio call. Heavy guards (G1_mg1, G1_mg2,
 * any heavy) HOLD: they stay at their MG on the stock post list and react only inside their own
 * room - the call sets nothing that could override the 0.5 s room-border return. Civilians: NONE.
 * Everyone else: ALERT (stock attack list; sitters stand up first). */
enum { B3N_RADIO_NONE, B3N_RADIO_HOLD, B3N_RADIO_ALERT };
s32 b3nRadioResponse(const B3NpcRow *r);
/* heavy guard per tick (v27.3): the leash with the radio call as an input that only marks the
 * guard alerted; returns 1 = run back to the MG now. */
typedef struct { s32 outT, alerted, returns; } B3NHeavy;
s32 b3nHeavyStep(B3NHeavy *h, s32 homeRoom, s32 room, s32 radioCall, s32 dt);
/* v27.3 (NPC bot): the radio call is no alarm. The prisoner's and the objectives' alarm inputs
 * come only from the siren (the engine alarm latch); radioCalled is taken and ignored on
 * purpose. The prisoner dies only when a guard sees him (surround -> window -> execution) or the
 * siren runs during the escape. */
void b3nAlarmInputs(s32 sirenRunning, s32 sirenRising, s32 sirenEver, s32 radioCalled, B3PEvents *pe, B3ObjInput *oi);
/* 4) a turning post: 1 while it looks along turnLook (the last turnSec of every turnEvery s) */
s32 b3nTurnPhase(s32 now, s32 every, s32 sec);
/* v27.4: since designer 428f0a1 (B3WPad.look f32) the L1_post1 pad look IS the look into L2
 * (live kB3WPads, = turnLook). Its rest facing between the looks stays what v27.2 used: the
 * former default pad look +Z. Heading of a turning post: phase 1 = the live pad look (x, z;
 * turnLook when the pad has none), phase 0 = the rest facing. */
#define B3N_TURN_REST_X 0.0f
#define B3N_TURN_REST_Z 1.0f
f32 b3nTurnYaw(s32 phase, f32 padLookX, f32 padLookZ, const B3NpcRow *r);
/* 5) general reinforcement (plan v3 1.3 / v2 4.6): on the first alarm, 00 Agent and 007 send 2
 * standard guards to the alarm room, 2 s apart; from T4_spawn, or T3_spawn while the Z1 squad
 * uses T4_spawn. */
s32 b3nReinfSize(s32 diff);
s32 b3nReinfFromT3(s32 squadActive);
s32 b3nReinfProps(s32 diff);
void b3nSitPlace(const f32 *pad, const f32 *look, f32 seatBg, f32 *floorPos, f32 *yaw);
/* ---- v28 (Rudi / NPC plan v7): B1_sniper is a normal guard, no cone in Bunker 3 ----
 * The generated table keeps the plan v3 rows (B1_sniper = SNP / SNIPER; the v27 generator test
 * still reproduces it). Bunker 3 places and runs every row with its live type / behaviour:
 * the row on pad B3N_EX_SNIPER_PAD -> STD (rifle guard: AK47, fur hat, 3 props) / POST (stands at
 * the map table, stock vision, no kneel). O2_gallery (007) stays the plan v7 sniper (rifle,
 * kneels) but without the v27.2 +-30 deg cone: the cone is out of the Bunker 3 code
 * (B3GD_SNIPER_CONE 0 in port_bunker3_guards.c); b3nConeVision stays generic for other levels. */
#define B3N_EX_SNIPER_PAD "B1_sniper"
s32 b3nLiveType(const B3NpcRow *r);
s32 b3nLiveBeh(const B3NpcRow *r);
s32 b3nLiveCost(const B3NpcRow *r);
void b3nCountLive(s32 diff, B3NpcCount *c);   /* b3nCount with the live types (NPC plan v7: 00 / 007 +1 prop for B1_sniper) */
#endif
