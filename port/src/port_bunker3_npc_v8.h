/* port_bunker3_npc_v8: NPC bot plan v8 (WACHEN_BUNKER3_PLAN_v8.md) - the new guard behaviour of
 * Bunker 3, engine-free part: per-row extras (generated port_bunker3_npc_v8_tbl.h), the grate /
 * cover / room-hub tables from the designer data (ef70147, b3_meta.json F + port_bunker3_geo.h),
 * the difficulty rules of plan v8 section 7 and small decision helpers. The engine part runs in
 * port_bunker3_guards.c (block "v8"). Hooks Main still has to build: port_bunker3_hooks_v8.h.
 * GoldenEye feel: everything here is short, rare and stops at once when Bond is seen or heard;
 * no HUD, no new spawns; dodge and cover only on 007. Difficulty 0 Agent .. 3 007.
 * Harness: port/tools/bunker3_npc_v8/test.sh (O0 / O2 / ASan+UBSan). */
#ifndef PORT_BUNKER3_NPC_V8_H
#define PORT_BUNKER3_NPC_V8_H
#include <ultra64.h>
#include "port_bunker3_npc.h"

/* idle kinds (7.4 / 7.7): own-pad idles and furniture anchors */
enum { B3V8_IDLE_NONE, B3V8_IDLE_BORED, B3V8_IDLE_TALK, B3V8_IDLE_LISTEN, B3V8_IDLE_SMOKE, B3V8_IDLE_CLIPBOARD,
       B3V8_IDLE_LOCKER, B3V8_IDLE_COLD, B3V8_IDLE_WORKBENCH, B3V8_IDLE_K1FRONT, B3V8_NIDLE };
#define B3V8_MAXANCHOR 2
typedef struct { const char *node, *anchor; u8 idle; } B3V8Anchor;   /* PATROL: at route node 'node' sometimes walk to 'anchor' */
typedef struct {
    const char *pad;      /* = g_b3NpcRows[i].pad (checked by the harness) */
    u8 idle;              /* own-pad idle (B3V8_IDLE_*) */
    s8 pair;              /* row index of the partner (7.6 / 7.9), -1 none */
    u8 pairFrom;          /* difficulty from which the pair rules apply */
    u8 stopAll;           /* PATROL: stop this many s at EVERY node, facing that node's pad look */
    u8 hold;              /* never leaves its home room (S3_smoker: the S3K waynet is an island, 9f7280a) */
    u8 radioAsk;          /* asked by the M7 radio check (7.2) */
    u8 alarmFrom, alarmExtra;   /* 7.19: an officer without a Melder alarm runs to alarm alarmExtra (1-based) from difficulty alarmFrom */
    u8 nanchor; B3V8Anchor anchor[B3V8_MAXANCHOR];
    u8 farWp;             /* post > 400 BG from its room's waynet (designer audit 9f7280a): no v8 walks, turn / look only */
    u8 coldBreak;         /* v8.3.1: always 0. Smokers never get a COLD_CORNER break (S3_smoker stands at the warm exhaust). */
} B3V8Row;
/* 24 grates, index = the live grate index (kB3Names kind 4 = kB3Grates order) */
typedef struct {
    const char *name, *room;   /* room = the guards' room under / at the grate (never a shaft) */
    const char *searchWp;      /* waynet pad the searchers walk to (b3_meta F nearest_waypoint, same room) */
    f32 c[3];                  /* grate centre (BG): flashlight / aim target */
    u8 smokerSkip;             /* S3_grate_tower: the smoker does not search (plan 3.4.1) */
    f32 lamp[3];               /* v8.4: FLASHLIGHT_UP 70 stand spot (BG, floor) and facing (rad, getsubroty sense): the live f0 */
    f32 lampYaw;               /*       beam (55 deg up, lens 25 cm left of his face) goes through c; lampOk 0 = none */
    u8 lampOk;                 /*       (wall grates, no free floor): the stock lamp from the search point as before */
} B3V8Grate;
typedef struct { const char *pad, *room; f32 h; u8 crouch; } B3V8Cover;   /* B3_cover_* (b3_meta cover_pads) */
typedef struct { const char *room, *hub; } B3V8Hub;                       /* room hub waypoint (role 3) for room searches */
/* v8.3.2: a pad the NPC hook moves at level start (b3gdAppend, before the spawns): Main's order for >= 165 BG floor distance
 * to A1_grate_exit. from = the designer spot (BG x/z, a sanity check: moved only if the live pad is there or already at to),
 * to = the new spot, same room, same height; fail closed (no floor tile of the room there -> stays). */
typedef struct { const char *pad, *room; f32 from[2], to[2]; } B3V8PadMove;
/* v8.3.2: lighter pair (Animation Bot bc8586f: LIGHTER_GIVE 67 / LIGHTER_TAKE 68, one-shots 112 f): the giver row on its own
 * pad, the taker row walks to 'spot' (designer c2b0a5b W1_lightgive_taker, the fitted root, look = -giver look) */
typedef struct { const char *giver, *taker, *spot; u8 from; } B3V8Lighter;

extern const B3V8Row *const g_b3v8Rows;      extern const s32 g_b3v8NRows;   /* = g_b3NpcNRows (harness) */
extern const B3V8Grate *const g_b3v8Grates;   extern const s32 g_b3v8NGrates;
extern const B3V8Cover *const g_b3v8Covers;   extern const s32 g_b3v8NCovers;
extern const B3V8Hub *const g_b3v8Hubs;       extern const s32 g_b3v8NHubs;
extern const B3V8Hub *const g_b3v8Flee;       extern const s32 g_b3v8NFlee;   /* 7.18: door + hub waypoints per room {room, wp} */
extern const char *const g_b3v8RadioPad;      /* "M7_post1" */
extern const B3V8PadMove *const g_b3v8PadMoves; extern const s32 g_b3v8NPadMoves;   /* v8.3.2 */
extern const B3V8Lighter *const g_b3v8Lighter; extern const s32 g_b3v8NLighter;     /* v8.3.2 */
extern const char *const g_b3v8ShiftRelief, *const g_b3v8ShiftPost;   /* v8.6 shift change 7.5 (0 = none) */
extern const char *const *const g_b3v8ShiftSleepers; extern const s32 g_b3v8NShiftSleepers;
const B3V8Row *b3v8Row(s32 row);
const char *b3v8HubOf(const char *room);      /* NULL if the room has no hub */

/* ---- difficulty rules (plan v8 7.x); ticks = 60 per s ---- */
#define B3V8_TPS 60
s32 b3v8RadioPeriod(s32 diff);        /* 7.2: 0 (Agent: off), SA 120 s, 00/007 90 s */
s32 b3v8RadioGap(void);               /* 7.2: 2 s between two asked posts */
s32 b3v8PartnerWait(s32 diff);        /* 7.9: 30 / 20 / 15 / 15 s */
s32 b3v8SuspTicks(s32 diff);          /* 7.8: 30 / 45 / 60 / 60 s */
f32 b3v8SuspHearing(s32 diff);        /* 7.8: hearing factor while suspicious: 1.3 / 1.4 / 1.5 / 1.6 */
f32 b3v8DarkVision(s32 diff);         /* 7.15: x0.4 / 0.5 / 0.5 / 0.6 */
s32 b3v8DarkSearch(s32 diff);         /* 7.15: 0 vision only, 1 short look around (SA), 2 room search (00/007) */
s32 b3v8BodySiren(s32 diff, f32 nearestOtherGuard_m);   /* 7.1: 1 = run to the alarm (00/007, nobody within 15 m) */
#define B3V8_BODY_SEE_M 10.0f          /* 7.1: a calm guard notices a body in its room within 10 m */
#define B3V8_BODY_HELP_M 15.0f         /* 7.1: colleague radius */
enum { B3V8_TRACE_BODY = 1, B3V8_TRACE_GRATE = 2, B3V8_TRACE_DOOR = 4 };
s32 b3v8Traces(s32 diff);             /* 7.10: A body; SA + grate; 00/007 + door */
s32 b3v8FootprintsOn(s32 diff);       /* 7.14: SA+ */
s32 b3v8PairOn(s32 diff, s32 pairFrom);   /* 7.6 / 7.9 */
s32 b3v8ShiftOn(s32 diff);            /* 7.5: SA+ (needs the bunk anims 52/53) */
s32 b3v8ThreatTicks(s32 diff);        /* 7.11: a grate shot through stays a threat 10 s (Agent) / 20 s */
#define B3V8_LAMP_TICKS (4 * B3V8_TPS) /* 7.3: flashlight 4 s */
#define B3V8_LOOK_TICKS (3 * B3V8_TPS) /* search pose / look around at the search point */
#define B3V8_FLEE_TICKS (3 * B3V8_TPS) /* 7.18 */
#define B3V8_SEARCH_ARRIVE_BG 90.0f    /* searchers stop this close to the search waypoint (not all on one pad) */
/* 7.7: next idle after 25..45 s calm (rand in [0,1)); anchors: 1 in 3 at the node */
s32 b3v8IdleDelay(f32 rnd);
s32 b3v8AnchorDue(f32 rnd);
/* 7.16 dodge, 007 only: chance per 1 s check while Bond aims at the guard; at most 2 per guard, 6 s apart */
s32 b3v8DodgeOk(s32 diff, s32 done, s32 sinceLast, f32 rnd);
/* 7.17 cover, 007 only, once per guard, 1 in 3: the nearest free cover of the guard's room within 8 m
 * that has Bond in front (dot(look, bond - cover) > 0). room / coverRoom[] = bg room ids (runtime resolves
 * kB3V8Covers[].room), positions in the same units as lim (BG x scale: pass world/scale or BG). Returns index or -1. */
#define B3V8_COVER_M 8.0f
#define B3V8_COVER_HOLD (3 * B3V8_TPS)
s32 b3v8CoverPick(s32 diff, s32 room, const s32 *coverRoom, const f32 *guard, const f32 *bond, const f32 (*coverPos)[3], const f32 (*coverLook)[3],
                  const u8 *used, s32 n, f32 rnd);
/* 7.3 roles in the grate room: 0 none (civilian / boss stays? no: boss searches), 1 searcher, 2 lamp (the
 * nearest searcher), 3 heavy: turns to the grate at its MG, 4 sitter: stands up, then searcher */
enum { B3V8_GR_NONE, B3V8_GR_SEARCH, B3V8_GR_LAMP, B3V8_GR_TURN, B3V8_GR_STAND };
s32 b3v8GrateRole(s32 type, s32 beh, s32 grate, s32 isSmoker);
/* 7.18: flee target = the waypoint (candidates) farthest from the danger; -1 if none is farther than 3 m */
s32 b3v8FleePick(const f32 *danger, const f32 (*cand)[3], s32 n);
/* deterministic random (per level start) */
f32 b3v8Rand(u32 *seed);
/* 7.19: alarm (1-based) a row raises on this difficulty: its Melder alarm, or the officer's extra from alarmFrom */
s32 b3v8RowAlarm(s32 row, s32 diff);
/* ---- runtime state (owned by port_bunker3_guards.c, block "v8"; engine-free types) ---- */
#define B3V8_MAXGRATES 32
#define B3V8_MAXCOVERS 16
#define B3V8_MAXGD B3N_NROWS_MAX
#define B3V8_MAXHUBS 96
#define B3V8_MAXFLEE 320
#define B3V8_MAXROOMS 128         /* v8.1: bg room ids (Bunker 3 live: 1..108), per-room bit sets */
#define B3V8_DOOR_QUIET_SEC 15    /* v8.1: a door trace only counts when no guard crossed into / out of the room that long */
/* v8.3 fit: the furniture anims (Animation Bot 60-64, K1_front STRETCH 28) are fitted to the anchor pad, but the stock
 * go-to-pad stops up to 30 world units short (chraction.c chrlvIsArrivingLaterallyAtPos(.., 30.0f)). After the walk
 * the guard shuffles the rest on the floor (collision-checked steps); within B3V8_FIT_OK_BG it plays the anim, else
 * the stock pose (fail closed). */
#define B3V8_FIT_OK_BG 1.0f       /* 1.9 cm */
#define B3V8_FIT_MAX_BG 40.0f     /* farther: no shuffle, stock pose */
#define B3V8_FIT_STEP_BG 1.5f     /* per tick: 2.8 cm (1.7 m/s), a short shuffle, no pop */
#define B3V8_FIT_TICKS 45         /* at most 0.75 s */
/* v8.3.2 lighter (7.4 extension): first one 95 s after the level start, then every 185 s (+ 7 s per difficulty); the
 * taker has 20 s to reach the spot, the pair 6 s for the 112 frames at speed 0.5 (3.7 s); else both go back */
#define B3V8_LIGHT_FIRST_SEC 95
#define B3V8_LIGHT_EVERY_SEC 185
#define B3V8_LIGHT_GO_SEC 20
#define B3V8_LIGHT_PLAY_SEC 6
#define B3V8_SMOKE_CYCLES 6       /* v8.3: loops of SMOKE_IDLE 54 before a coldBreak; unused since v8.3.1 (no smoker has the flag) */
/* ---- v8.4 reactions (Animation Bot anim-v25fix bacf6ff 69/70, 9793cb7 71-75): ids, frames, clean break windows ---- */
#define B3V8_LAMPUP_LOOPS 1       /* 70: one 163 f loop (5.4 s) under the grate, then the search goes on as before */
#define B3V8_AIMUP_LOOPS 1        /* 69: one loop aiming up at a noise in the shaft above */
#define B3V8_AIMUP_ROOM_SEC 20    /* 69: one aiming guard per room per 20 s */
#define B3V8_AIMUP_M 5.0f         /* 69: noise within 5 m (xz) and above his head */
#define B3V8_NOISE_M 10.0f        /* 75: a side noise within 10 m in his room */
#define B3V8_SIDE_MIN_DEG 40.0f   /* 75: |angle to the noise| 40..140 deg = "to the side"; in front: suspicious only */
#define B3V8_SIDE_MAX_DEG 140.0f
#define B3V8_SHOULDER_LOOPS 2     /* 72: two 60 f loops (4 s) after a left arm hit, then the stock fight */
#define B3V8_DUCK_COOL_SEC 5      /* 74: at most one duck per 5 s, 3 per guard */
#define B3V8_DUCK_MAX 3
/* 73 RELOAD, replacement rule (GE guards have no magazine / ammo count: chr firecount[2] only counts firing ticks,
 * chraction.c 6875): 'magazine empty' = 120 more firing ticks of both hands since the last reload (u8, wrap-safe). He
 * reloads only out of Bond's sight and > 4 m from Bond; in sight he keeps the stock fight. */
#define B3V8_MAG_TICKS 120
#define B3V8_RELOAD_FREE_M 4.0f
/* cue frames NPC -> Main (b3hAnimCue): reload sounds and the one-handed shots of SHOULDER_HOLD */
enum { B3V8_CUE_MAG_OUT, B3V8_CUE_MAG_IN, B3V8_CUE_MAG_SLAP, B3V8_CUE_SHOT_1H };
typedef struct { s16 anim, frame, cue; } B3V8Cue;
extern const B3V8Cue *const g_b3v8Cues; extern const s32 g_b3v8NCues;
/* clean break frames of an anim (inclusive pairs); 0 windows = any frame. Hit / death break at once (the engine). */
s32 b3v8BreakOk(s32 anim, f32 frame);
s32 b3v8AnimFrames(s32 anim);        /* delivered frame count of 69..75, 0 else */
s32 b3v8AnimLoop(s32 anim);          /* 69 70 71 72 loop (= Animation Bot portAnimExtIsLoop), 73 74 75 one-shots */
/* 71 / 72 from the hit part (bondaicommands.h HIT_*; the chr's own left / right): leg 1 right / 2 left / 0, left arm 1 */
s32 b3v8HitLeg(s32 hitpart);
s32 b3v8HitLeftArm(s32 hitpart);
/* 75: side of a noise for a chr with yaw (facing (sin yaw, cos yaw), his right (cos yaw, -sin yaw) = local +X):
 * +1 right, -1 left, 0 in front / behind (outside 40..140 deg) */
s32 b3v8NoiseSide(f32 yaw, f32 dx, f32 dz);

typedef struct {
    s16 sub, prev, grate, tgtPad, tgtChr, anchor, goal, mate;
    u8 dodges, coverTried, dark, susp, lamp, retPatrol, idleOn, pad_;
    s32 t, next, suspUntil, partnerT, dodgeT, traceT, fpT, chk;
    f32 tgt[3];
    u32 gratesSeen, doorRoomSeen[B3V8_MAXROOMS / 32];   /* v8.1: one bit per room (was room & 31: rooms 1 / 33 / 65 / 97 shared a bit) */
    s16 lastRoom, pad2_;
    u32 bodySeen[(B3V8_MAXGD + 31) / 32];
    s16 reactMin, fitKind;   /* v8.3: ticks before a react goes on (beckoned colleague waits for the wave); what a fit leads to */
    s16 fitPad, phase;       /* v8.3: pad of the running fit; anchor phase (LOCKER: 0 open, 1 rummage) */
    s16 loops, fetchRoom;    /* v8.3: loop wraps of the running own-pad loop; room of the body a G_FETCH is about */
    s32 phaseT;              /* v8.3: start of the anchor phase */
    f32 lastFrame;           /* v8.3: its frame one tick ago (wrap = the frame went down) */
    /* v8.4 reactions */
    s16 xId, xThen;          /* running reaction anim (69..75) and what follows it */
    u8 xFlip, xAbort, hurtLeg, hurtArm;   /* mirrored; break wanted (at the next clean frame); 1 right / 2 left leg; left arm hit pending */
    s32 xUntil, armT, duckT; /* loop end tick; tick of the left arm hit; last duck */
    f32 xPrevF;              /* frame one tick ago (cues) */
    s16 fitRoom, pad4_;      /* v8.4: room of a position fit (fitPad -2) */
    u8 ducks, magFc[2], pad3_; s32 magAcc;   /* duck count; firecount last seen; firing ticks since the last reload */
} B3V8Gd;
typedef struct {
    u32 seed, grateOpen;
    s32 threatUntil[B3V8_MAXGRATES];
    s32 coverRoom[B3V8_MAXCOVERS], coverPad[B3V8_MAXCOVERS];
    u8 coverUsed[B3V8_MAXCOVERS];
    u8 bodyReported[B3V8_MAXGD];
    u8 radioSent[B3V8_MAXGD];
    s32 radioNext, radioIdx, radioOn, radioMissing, radioGuard;
    s32 grateRoom[B3V8_MAXGRATES], grateSearch[B3V8_MAXGRATES];
    f32 coverPos[B3V8_MAXCOVERS][3], coverLook[B3V8_MAXCOVERS][3];
    s32 hubRoom[B3V8_MAXHUBS], hubPad[B3V8_MAXHUBS];
    s32 fleeRoom[B3V8_MAXFLEE], fleePad[B3V8_MAXFLEE];
    s16 rowGd[B3V8_MAXGD];
    s32 roomTouch[B3V8_MAXROOMS];   /* v8.1: last tick a guard entered / left the room (its own doors) */
    s32 ready;
    s32 lightG, lightT, lightPad, lightOn, lightNext, lightT0;
    s32 aimRoomT[B3V8_MAXROOMS];   /* v8.4: last AIM_UP start per room */   /* v8.3.2: lighter pair (gd index giver / taker, spot pad, phase 0 off / 1 go / 2 play) */
} B3V8World;
#endif
