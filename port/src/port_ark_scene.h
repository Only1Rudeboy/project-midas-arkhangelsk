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
s32  portArkScenePhase(void);

#endif
