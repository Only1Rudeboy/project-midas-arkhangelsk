/* Arkhangelsk v0.2.7: Facility film scene (runtime only, ROM untouched). */
#ifndef PORT_ARK_SCENE_H
#define PORT_ARK_SCENE_H

#include <ultra64.h>

/* Logical pads from 857, per team/npc/INTEGRATION.md. Spawn is at the authored
 * coordinates; the merged pad table is not rewritten. */
#define ARKSC_PAD_OURUMOV   857
#define ARKSC_PAD_ALEC      858
#define ARKSC_PAD_SHOOTER   859
#define ARKSC_PAD_RING0     860
#define ARKSC_PAD_CART      864
#define ARKSC_PAD_RACK      865
#define ARKSC_PAD_FUSE      866

#define ARKSC_CHR_OURUMOV   0x40
#define ARKSC_CHR_ALEC      0x41
#define ARKSC_CHR_SHOOTER   0x42
#define ARKSC_CHR_RING0     0x43

#define ARKSC_MIN_MINES     4
#define ARKSC_NTANK         12
#define ARKSC_NRING         4
#define ARKSC_NBARREL       4

/* Host / authored units. 100 auth ≈ 4.3 m. Bond peeks from ~6.2 m north of the group. */
#define ARKSC_HALL_Y        (-6725.6f)
#define ARKSC_PEEK_X        1865.0f
#define ARKSC_PEEK_Z        (-955.0f)
#define ARKSC_CART_X        1800.0f
#define ARKSC_CART_Z        (-990.0f)
#define ARKSC_ALEC_X        1888.0f
#define ARKSC_ALEC_Z        (-1100.0f)
#define ARKSC_OURU_X        1838.0f
#define ARKSC_OURU_Z        (-1100.0f)
#define ARKSC_SHOOT_X       1865.0f
#define ARKSC_SHOOT_Z       (-1070.0f)
#define ARKSC_RACK_X        1845.0f
#define ARKSC_RACK_Z        (-1065.0f)
#define ARKSC_LOOK_X        1863.0f
#define ARKSC_LOOK_Z        (-1100.0f)
#define ARKSC_COVER_R       70.0f

enum {
    ARKSC_LOOK_GROUP = 0,
    ARKSC_LOOK_RACK,
    ARKSC_LOOK_FALL,
    ARKSC_LOOK_LAND
};

s32  portArkSceneEnabled(void);   /* v0.2.8: off by default */
void portArkSceneTick(void);
s32  portArkSceneDoorsLocked(void);
s32  portArkSceneAlecCaught(void);
s32  portArkSceneHasEvent(const char *name);
s32  portArkSceneFailed(void);
const char *portArkSceneLastFail(void);

/* arkcheck / --ark-spawn-gashall helpers */
void portArkSceneTestPlantMines(s32 n);
void portArkSceneTestDetonate(void);
void portArkSceneTestHitFuse(void);
void portArkSceneTestFail(const char *kind);
void portArkSceneTestReset(void);
s32 portArkSceneConsoleReset(void);
s32  portArkScenePhase(void);
void portArkSceneGetPeek(f32 *x, f32 *y, f32 *z);
void portArkSceneGetLook(s32 which, f32 *x, f32 *y, f32 *z);
f32  portArkSceneBarrelU(void);

#endif
