/* v28 MAX_PROPS 1024: the real chrprop.c + initobjects.c (prop pool, free list, room prop
 * chunks, roomGetProps lookup list, on-screen list). Buffers come from an exact-size malloc
 * (mempAllocBytesInBank below), so ASan sees any write past the end. Checks:
 *  1 all MAX_PROPS slots allocate, unique, then NULL (pool end)
 *  2 free-list end fix: a level that used every slot, re-init, again every slot unique
 *  3 every prop in 2 rooms of 95 (Bunker 3 after the LD's renumbering + shafts): chunks fit,
 *    roomGetProps over all rooms returns every prop once + the -1 terminator inside the buffer
 *  4 every prop enabled + on screen: g_OnScreenPropCount == MAX_PROPS, NULL terminator in bounds
 *  5 deregister all: every chunk free again
 *  6 v28.5.1: every STAGE allocation is a multiple of 16 bytes. memp (src/memp.c) is a bump allocator
 *    that does not align; the v28 lookup list of MAX_PROPS + 1 s16 (2050 bytes) left every later STAGE
 *    allocation 2 bytes off - the weapon buffers with the intro's third-person Bond body too, whose
 *    misaligned node pointers failed the model audit (v28.5 Bunker 3 crash at the rope landing).
 *    The a07a97f initobjects.c must fail this check (test_props.sh). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/chrai.h"
#include "game/initobjects.h"
#include "memp.h"

s32 g_MaxNumRooms = 150;
static u32 s_stageSizes[16]; static int s_nStage; static u32 s_stagePos;   /* check 6: a memp bump pointer from 0 */
void *mempAllocBytesInBank(u32 bytes, u8 bank) {
    if (bank == MEMPOOL_STAGE) { if (s_nStage < 16) s_stageSizes[s_nStage] = bytes; s_nStage++; s_stagePos += bytes; }
    void *p = malloc(bytes ? bytes : 1); memset(p, 0x5a, bytes); return p;
}
extern PropRecord *g_OnScreenPropList[];
extern s32 g_OnScreenPropCount;
extern u32 num_obj_position_data_entries;
void chraiUpdateOnscreenPropCount(void);
PropRecord *chrpropAllocate(void);
void chrpropFree(PropRecord *);
void chrpropActivate(PropRecord *);
void chrpropDeregisterRoom(PropRecord *prop, s16 room);

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int allocAll(PropRecord **got) {
    int n = 0;
    while (n < MAX_PROPS + 5) { PropRecord *p = chrpropAllocate(); if (!p) break; got[n++] = p; }
    return n;
}
static int unique(PropRecord **got, int n) {
    static unsigned char seen[MAX_PROPS];
    memset(seen, 0, sizeof seen);
    for (int i = 0; i < n; i++) { long k = got[i] - g_Props; if (k < 0 || k >= MAX_PROPS || seen[k]) return 0; seen[k] = 1; }
    return 1;
}
int main(void) {
    static PropRecord *got[MAX_PROPS + 8];
    printf("props: MAX_PROPS %d, lookup list %d, on-screen list %d, room chunks %d x 15\n", MAX_PROPS, PTR_LIST_OBJECT_LOOKUP_INDICES_LEN, ONSCREEN_PROP_LIST_LEN, BSS_8007161C_LEN);
    CHECK(MAX_PROPS >= 658 + 100, "MAX_PROPS %d below the NPC v7 007 peak 658 + reserve", MAX_PROPS);
    CHECK(PTR_LIST_OBJECT_LOOKUP_INDICES_LEN >= MAX_PROPS + 1 && ONSCREEN_PROP_LIST_LEN >= MAX_PROPS + 1, "per-prop lists hold every prop + terminator");
    CHECK(MAX_PROPS < 32767, "prop index fits s16");

    init_load_objpos_table();
    {
        int bad = 0;
        for (int i = 0; i < s_nStage && i < 16; i++) if (s_stageSizes[i] & 0xF) { bad++; printf("props: 6 STAGE allocation %d: %u bytes, not a multiple of 16\n", i, (unsigned)s_stageSizes[i]); }
        CHECK(s_nStage >= 3 && !bad && !(s_stagePos & 0xF), "6: STAGE allocations keep memp 16-aligned (%d allocations, %d odd, pool +%u)", s_nStage, bad, (unsigned)s_stagePos);
        printf("props: 6 %d STAGE allocations, all multiples of 16, pool %u bytes on (stays 16-aligned)\n", s_nStage, (unsigned)s_stagePos);
    }
    int n = allocAll(got);
    CHECK(n == MAX_PROPS && unique(got, n), "1: %d of %d slots, unique", n, MAX_PROPS);
    printf("props: 1 pool: %d slots allocated, unique, then NULL\n", n);
    /* level 1 used every slot: they are active (prev = the previous active prop), as in a level */
    for (int i = 0; i < n; i++) chrpropActivate(got[i]);
    init_load_objpos_table();          /* next level */
    n = allocAll(got);
    CHECK(n == MAX_PROPS && unique(got, n), "2: after a full level: %d slots, unique %d", n, unique(got, n));
    printf("props: 2 next level after a full one: %d slots, unique (free list ends at slot %d)\n", n, MAX_PROPS - 1);

    init_load_objpos_table();
    n = allocAll(got);
    const int nrooms = 95;
    for (int i = 0; i < n; i++) {
        got[i]->flags = PROPFLAG_ENABLED | PROPFLAG_ONSCREEN;
        chrpropActivate(got[i]);
        chrpropRegisterRoom(got[i], (s16)(1 + i % nrooms));
        chrpropRegisterRoom(got[i], (s16)(1 + (i * 7 + 3) % nrooms));
    }
    int used = 0;
    for (int b = 0; b < BSS_8007161C_LEN; b++) used += RoomPropListBlocks[b].propnums[0] != -2;
    CHECK(used < BSS_8007161C_LEN, "3: chunks used %d of %d", used, BSS_8007161C_LEN);
    s32 rooms[200]; int k = 0;
    for (int r = 1; r <= nrooms; r++) rooms[k++] = r;
    rooms[k] = -1;
    roomGetProps(rooms);
    int cnt = 0; while (ptr_list_object_lookup_indices[cnt] >= 0) cnt++;
    CHECK(cnt == MAX_PROPS, "3: roomGetProps %d props of %d", cnt, MAX_PROPS);
    CHECK((int)num_obj_position_data_entries == MAX_PROPS + 1, "3: entries %d", (int)num_obj_position_data_entries);
    printf("props: 3 %d props in 2 of %d rooms: %d chunks of %d, roomGetProps over all rooms %d + terminator\n", n, nrooms, used, BSS_8007161C_LEN, cnt);

    chraiUpdateOnscreenPropCount();
    CHECK(g_OnScreenPropCount == MAX_PROPS && g_OnScreenPropList[MAX_PROPS] == NULL, "4: on screen %d", g_OnScreenPropCount);
    printf("props: 4 on-screen list: %d props + NULL\n", g_OnScreenPropCount);

    for (int i = 0; i < n; i++) { chrpropDeregisterRoom(got[i], (s16)(1 + i % nrooms)); chrpropDeregisterRoom(got[i], (s16)(1 + (i * 7 + 3) % nrooms)); }
    used = 0;
    for (int b = 0; b < BSS_8007161C_LEN; b++) used += RoomPropListBlocks[b].propnums[0] != -2;
    CHECK(used == 0, "5: chunks left %d", used);
    printf("props: 5 all deregistered: %d chunks in use\n", used);
    printf("props: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
