/* GM-27 batch M2 (perception, stealth & surroundings): the world events the tactical layer (port_ark_ai_tac.c) reacts to.
 * Runtime only, Arkhangelsk solo with ark_combat_ai on (every hook returns at once otherwise; ark_combat_ai=0 = the
 * original N64 AI, nothing here runs).
 *
 *   glass        a pane / window breaks (glass.c, the stock shard spawner)             -> heard nearby, a trace later
 *   camera       Bond shoots a surveillance camera (propobj.c, the stock CCTV hit)     -> heard / missed nearby
 *   explosion    any explosion (explosion.c explosionCreate)                           -> top noise priority (lure)
 *   smoke        explosion / grenade smoke (explosion.c explosionCreateSmoke)          -> a cloud that blocks sight
 *   trace        Bond's bullet impacts (fresh: a flinch; old: holes a patrol notices)
 *   door         a door Bond opened and left open                                      -> a patrol looks in
 *   comrade      a soldier of the layer hit / shot at in front of his comrades
 * plus Bond's motion (speed, heading) for footsteps and the room-to-room warning. Units: auth, 60 Hz ticks. */
#ifndef PORT_ARK_AI_ENV_H
#define PORT_ARK_AI_ENV_H
#include <ultra64.h>
struct coord3d;
struct PropRecord;

enum { ARK_EV_NONE = 0, ARK_EV_STEP, ARK_EV_QUIET, ARK_EV_DOOR, ARK_EV_TRACE, ARK_EV_IMPACT, ARK_EV_GLASS, ARK_EV_CAMERA,
       ARK_EV_RADIO, ARK_EV_COMRADE, ARK_EV_BODY, ARK_EV_LOUD, ARK_EV_EXPLOSION, ARK_EV_N };

typedef struct ArkEnvEv {
    s32 kind, id, t, noticed, trace;   /* trace: 0 = not looked at as a trace yet */
    f32 x, y, z;
    s32 ref;                           /* door: index in the door table; comrade: chrnum */
} ArkEnvEv;

/* engine hooks (all #ifndef TARGET_N64 in the stock files) */
void portArkEnvGlass(const struct coord3d *posW);
void portArkEnvCamera(const struct PropRecord *prop);
void portArkEnvExplosion(const struct coord3d *posW, s32 type);
void portArkEnvSmoke(const struct coord3d *posW, s32 smokeType);

/* from the tactical layer */
void arkEnvFrame(void);                                    /* once per frame (portArkTacFrame) */
void arkEnvReset(void);
s32  arkEnvPush(s32 kind, f32 x, f32 y, f32 z, s32 ref);  /* returns the event id */
void arkEnvTrace(f32 x, f32 y, f32 z);                    /* one of Bond's impacts (a hole; close ones merge) */
s32  arkEnvCount(void);
const ArkEnvEv *arkEnvGet(s32 i);                          /* 0 = newest */
ArkEnvEv *arkEnvById(s32 id);
s32  arkEnvPrio(s32 kind);
const char *arkEnvName(s32 kind);
s32  arkEnvSmokeBlocks(f32 ax, f32 ay, f32 az, f32 bx, f32 by, f32 bz);   /* 1 = a live cloud on the line (auth) */
s32  arkEnvDoorOpen(s32 ref, f32 *x, f32 *y, f32 *z);
s32  arkEnvDoorOpener(s32 ref, s32 *openT);                              /* M3 #43: chrnum of the soldier who opened door ref and it stands open, else -1 */
void arkEnvDoorClose(s32 ref);                                          /* M3 #43: the door swings shut (stock doorActivate CLOSING) */
s32  arkEnvDoorCount(void);                                               /* M3: doors tracked */
s32  arkEnvDoorAt(s32 ref, f32 *x, f32 *y, f32 *z, f32 *frac);          /* M3: door ref's position (auth) + open share; 0 = none */                    /* 1 = that door still stands open */
void arkEnvBond(f32 *speed, f32 *vx, f32 *vz);             /* auth per tick (smoothed), heading (unit, 0 when still) */

typedef struct ArkEnvInfo {
    s32 pushed[ARK_EV_N], smokes, smokeLive, smokeBlocks, doorsTracked, doorOpens, doorCloses;
    f32 bondSpeed, bondSpeedMax;
} ArkEnvInfo;
void arkEnvInfo(ArkEnvInfo *o);
#endif
