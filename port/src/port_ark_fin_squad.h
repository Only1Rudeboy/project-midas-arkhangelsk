/* GM-26 (Rudi t933u / t934u / t937u): the bottling-room squad - the film formation and its reinforcements, on the
 * Arkhangelsk AI layer (port_ark_ai.c). Runtime only; the ROM and the stock setup are untouched.
 *   - posts: an UPPER line (the hall's catwalk, room 68 - "oben am oberen Gang"), a LOWER line (the bottling floor
 *     below the glass, the jumpers' landings) and room 62 behind the glass (until the decoder door is blown the only
 *     way in) - nobody else, no ring round Bond, never two on one spot;
 *   - every soldier of the finale squad (the landed jumpers, the storm, the reinforcements) is a member with a post;
 *   - a member who dies is replaced at once: a fresh soldier starts at the deepest spawn source behind the lab rooms
 *     that Bond cannot see (rooms 59 / 60 east, the back of room 62 west), walks his route in DIRECTOR mode and takes
 *     the free post (catwalk / floor only once the decoder door is blown - until then room 62 behind the glass);
 *   - nobody ever appears in front of Bond: spawn spots in a room drawn this frame are skipped. */
#ifndef PORT_ARK_FIN_SQUAD_H
#define PORT_ARK_FIN_SQUAD_H
#include <ultra64.h>
struct ChrRecord;
enum { SQT_UPPER = 0, SQT_LOWER = 1, SQT_GLASS = 2, SQT_N };   /* the catwalk, the line below the glass, room 62 behind the glass */
enum { SQB_AIM_ALEC = 0, SQB_AIM_BOND, SQB_FIGHT, SQB_LOOK, SQB_SPLIT };   /* what a squad soldier on his post does; SPLIT (GM-28 t997u Q2): odd posts on Alec, even on Bond */
#define FACEND_SQUAD_RESPAWN   20      /* ticks after a death: the replacement starts (Rudi: "sofort") */
#define FACEND_SQUAD_MAXREPL   48      /* replacements per run at most */
#define FACEND_SQUAD_FREESLOTS 5       /* chr slots always left free */
#define FACEND_SQUAD_LINE      10      /* GM-28 #6 (Rudi t982u): men sent up onto the catwalk line after the blast */
#define FACEND_SQUAD_LINE_MAX  30      /* GM-28 #6: men sent up onto the line per run at most (the fallen are replaced) */
#define FACEND_SQUAD_LINE_GAP  32.0f   /* auth between two men of the line */
void facend_squad_reset(void);
void facend_squad_tick(s32 dt);                                  /* every finale tick (phase != IDLE) */
/* a scene soldier joins on a post: tier SQT_*, the post nearest (x, z) of that tier that is free; 1 = joined.
 * *px, *pz = his post. byScene 1: the scene keeps commanding him (the squad only watches his post / death) */
s32  facend_squad_join(struct ChrRecord *c, s32 tier, f32 x, f32 z, f32 *px, f32 *pz, s32 byScene, const char *why);
void facend_squad_leave(struct ChrRecord *c);                     /* he is no squad member any more (no replacement) */
void facend_squad_replace(s32 on, const char *why);              /* replacements on / off */
s32  facend_squad_member(const struct ChrRecord *c);             /* 1 = a live member */
s32  facend_squad_scene_take(struct ChrRecord *c, s32 onPostOnly);   /* GM-28: the p4 scene commands him from now on */
s32  facend_squad_tier(const struct ChrRecord *c);               /* his SQT_*, -1 = no member */
typedef struct FacendSquadInfo {
    s32 posts[SQT_N], members, live, onPost, deaths, replSpawned, replArrived, replLive, replUpper, replLower, replWait, replSeenSkips, replFails;
    s32 behave, replaceOn, nearestSpawnToBond; f32 minSpawnDist, minPairDist;
    s32 stuckHolds, enRoute;
    f32 lineZ, lineOff, lineMinGap; s32 lineSpawned, lineFails, lineMen;   /* GM-28 #6: the catwalk line */
    s32 lineWorstNum, lineWorstScene, lineWorstPost; f32 lineWorstX;   /* (the man worst off the line) */
} FacendSquadInfo;
void facend_squad_info(FacendSquadInfo *o);
s32  facend_squad_post_of(const struct ChrRecord *c);            /* GM-28: his post index, -1 = no member */
s32  facend_squad_split_alec(const struct ChrRecord *c, s32 fallback);   /* GM-28 Q2: 1 = his gun belongs on Alec */
s32  facend_squad_rail(void);                                    /* GM-28 t997u: live men standing on a catwalk (railing) post */
s32  facend_squad_test_kill_rail(void);                         /* GM-28 test: Bond shoots one railing man */
void facend_squad_rail_other_diag(void);   /* GM-28 #12 diag */
void facend_squad_rail_aims(s32 *onAlec, s32 *onBond, s32 *other);   /* GM-28 test: what the railing men aim at */
s32  facend_squad_post_xz(s32 tier, s32 k, f32 *x, f32 *z, s32 *taken);   /* tests */
#endif
