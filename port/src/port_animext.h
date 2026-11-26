#ifndef PORT_ANIMEXT_H
#define PORT_ANIMEXT_H

#include <ultra64.h>
#include <bondtypes.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Runtime registration of extra character animations.
 *
 * The stock ROM table (animation_table_ptrs1) is NEVER written. A heap
 * COPY of that table is made and new ModelAnimation pointers are
 * appended to the copy only.
 *
 * Extras are live when the v25 conditions hold (kill switch
 * g_PortAnimExtras on, solo: getPlayerCount() == 1) AND either the
 * selected difficulty is 007 or portBunker3Active() (Bunker 3 Mission
 * Select slot, any difficulty; Bunker 3 reuses the Bunker 2 stage; Main's
 * port_bunker3, stub port_bunker3_stub.c until it lands). When live, ONE
 * extra StruckAnim entry per applicable animation is appended to a COPY of
 * the matching per-hit-part death lists in g_HitReactionTable. Stock arrays
 * are never written. The game's normal random pick among that part's
 * animations may then choose them. Other body parts are left alone.
 * Otherwise the stock pointers are restored. portAnimExtSync() applies
 * this; the game calls it from the existing stage-load hook in port/src
 * (no src/ edits).
 *
 * List extras (stable order):
 *   legs (foot/leg/thigh L+R): death_knee_collapse, death_knee_faceplant,
 *                              death_leg_kick, death_sit_down,
 *                              death_knee_struggle
 *                              (flip=1 on the right-side lists)
 *   head:                      death_headshot_knees, death_slowmo_theatrical,
 *                              death_throat_clutch, death_neck_spin_face
 *   chest:                     death_slowmo_theatrical, death_spin_flop,
 *                              death_timber, death_hand_to_heart,
 *                              death_gut_fold, death_stagger_steps,
 *                              death_double_tap
 *   pelvis (stand-in for back): death_spin_flop, death_timber,
 *                              death_back_stumble, death_sit_slide,
 *                              death_double_tap
 *   arms (hand/arm/shoulder L+R): death_arm_spindown, death_shoulder_throw
 *                                (flip=1 on the right-side lists)
 *
 * General (non-death) guard anims are appended to the table copy when the
 * extras are live but are never placed on any death/hit list and do not
 * change NPC behavior. After Sync, portAnimExtAnim(id) returns the RAM
 * ModelAnimation* (any difficulty; init is always run), or NULL for an id
 * that is reserved but not delivered yet. portAnimExtGuardIndex(id) is the
 * appended animation_table copy index while the extras are live; otherwise
 * (and for a reserved id) it is -1.
 *   PORT_ANIMEXT_GUARD_LOOKAROUND, _STRETCH, _CHECK_WATCH,
 *   _SCRATCH_BORED, _FLINCH_CHEST, _FLINCH_LEG,
 *   _TAKEDOWN_NECK, _TAKEDOWN_CHOKE, _BODY_DRAGGED, _DRAG_BODY, _FIND_BODY
 *   (33-37), _WATER_WADE, _WATER_SWIM, _WATER_CLIMB_OUT,
 *   _WATER_STRUGGLE, _WATER_DROWN_DEATH (38-42), _SIT_IDLE, _SIT_DOZE,
 *   _SIT_WAKE_ALERT, _SIT_DOWN, _SIT_DOZE_WAKE (43-47), _SURRENDER_KNEEL,
 *   _SURRENDER_KNEEL_LOOP, _DEATH_EXECUTED, _SURRENDER_RESCUE_RUN (48-51),
 *   _BUNK_LIE, _BUNK_WAKE (52-53), _SMOKE_IDLE, _GRATE_REACT (54-55),
 *   BOND_B3_ROPE_LAND, BOND_B3_GRATE_CROUCH, BOND_B3_VENT_CRAWL (56-58),
 *   _HEAVY_WALK (59), _WORKBENCH, _LOCKER_OPEN, _LOCKER_RUMMAGE,
 *   _COLD_CORNER (60-63), _MAPTABLE (64), _BECKON, _RADIO_EAR (65-66), _LIGHTER_GIVE,
 *   _LIGHTER_TAKE (67-68), _AIM_UP, _FLASHLIGHT_UP (69-70), _LIMP,
 *   _SHOULDER_HOLD, _RELOAD, _DUCK, _HEAD_TURN (71-75), _SMOKE_LEAN (76 loop)
 * Lighter pair (67-68, one-shots 112 f each, start them on the same frame):
 * the TAKER's root is at (-120, 0, 620) raw = (-6.47, 0, 33.44) BG in the
 * GIVER's frame (+X = the giver's right, +Z = his facing), facing the giver
 * (yaw 180 deg); seen from the taker the giver is at the same vector in
 * the taker's frame. Both start and end on stock idle f0. GIVE: lighter out
 * of the breast pocket f8-24, under the taker's cigarette f38, strike
 * f38-41, flame f41-68, shut f70, pocket f84, fore-end f100. TAKE:
 * cigarette to the lips f6-22, leans in f22-36, draws f46-64, straightens
 * f66-78, exhales f84-100 (mouth point puff), fore-end f100.

 * BECKON (65, one-shot 66 f) and RADIO_EAR (66, one-shot 111 f) play
 * anywhere: they start AND end on stock idle f0 (stock idle legs, right arm
 * and rifle in between, root fixed) - chain back to the stock idle loop.
 * BECKON: left hand up f6-18, three 'come here' curls f20-44, back on the
 * fore-end f56. RADIO_EAR: left hand to the left ear (earpiece) f8-27,
 * listens with the head tilted f27-84, nods f60-68, answers (hand toward
 * the mouth) f70-80, back on the fore-end f100.

 * MAPTABLE (64, B1_maptable, loop 163 f, LD 69a3545 final; stock idle legs,
 * right arm and rifle frame for frame, f0 = loop end = stock idle f0, root
 * on the pad): head down over the map, the left hand leaves the fore-end
 * (f28) and points at spots on the map (f42-50, two taps), sweeps (f66-72,
 * f84), goes to the chin (f96-112), back on the fore-end f126, glances up at
 * the north screens f128-152. The pad is 51 cm off the table edge: no hand
 * touches the map.

 * Bunker 3 furniture idles (60-63, Level Designer 9f7280a anchors; root
 * X/Z on the anchor pad facing its look unless noted). WORKBENCH (G9, loop
 * 163 f, the stock idle legs frame for frame): leans over the 55 BG bench
 * (front 24 BG ahead), rifle laid on the top, wipes it (f10-34, f40-64),
 * lifts the rifle and works the bolt (f78-132), glances round (f138-160).
 * LOCKER_OPEN (W1, one-shot 72 f, root travels; play with the chr root
 * 6.2 BG BEHIND the W1 pad, x -1566.0: the pad itself puts the idle body
 * 8 cm into the locker): lowers the rifle, steps up beside the door (root
 * stays outside the leaf sweep, >= 35 BG from the hinge at x -1510, z 808.5),
 * puts the left hand on the recessed handle (-1510, 155, 839.5) f24, pulls
 * the door to 28 deg by f38 (the door follows the hand), lets go and steps
 * aside while it swings on to 95 deg (f58), then steps to the open bay
 * (yaw +20, toward the hinge); its last frame is LOCKER_RUMMAGE f0. Door
 * prop: portAnimExtLockerDoorAngle(). LOCKER_RUMMAGE (loop 120 f, root
 * fixed where LOCKER_OPEN ended: world (-1527.8, 838.7), yaw +20; spec
 * offset -6.9 BG right / 32.0 BG forward of the W1 pad): the left hand
 * searches the top, middle and low shelves of the bay, takes something out
 * and looks at it (f88-104). The door
 * stays open (no close anim: the right-hinged door cannot be shut from the
 * handle side without the rifle hand). COLD_CORNER (W2, loop 163 f): hunched,
 * rubs the hands (f10-52, f98-122), blows into the cupped left hand
 * (f68-84), stamps RT f126-133 / LF f137-144, shivers (f148-158); breath
 * puffs f72-84, f24-30, f110-116.

 * HEAVY_WALK (59, loop, 56 f) is the Bunker 3 heavy MG guards' walk: the
 * stock walking cycle at 1.5x the cycle time, trunk forward, softer knees,
 * small arm swing; the root travels +Z (stance feet locked). Play it like the
 * stock walk (Main sets the move speed from the root travel).
 * Bunker 3 Bond intro (56-58, third person, Bond's B3 body snowbond +
 * headbrosnansnow; play on Bond's chr with his pov scale, the stored root is
 * divided by 1.0438; hide the held weapon). ROPE_LAND (100 f) starts hanging
 * on the rope facing +Z (the rock, S3_rope_foot look (0,0,1)) with the chr
 * root 14.0 BG in front of the rope line (root Y 2400 true = 129 BG over the
 * floor), drops, lands, turns 180 deg in four steps and ends on S3_start
 * facing the tower grate in stock idle_unarmed f0. GRATE_CROUCH (48 f) starts
 * on idle_unarmed f0 and ends on stock draw_one_handed_weapon_and_stand_up f0
 * (the stage-intro crouch); its root goes 18.7 cm forward. VENT_CRAWL is a
 * loop (40 f, 48 cm / cycle, 12 raw/frame +Z), hands and knees.
 * Bunker 3 guard (54-55, 76): SMOKE_IDLE is a loop (163 f, the stock idle loop
 * frame for frame, left hand with a cigarette: lips f20-54, exhale f52-70,
 * ash flick f104-112); root fixed, play on the pad (S3_smoker). SMOKE_LEAN
 * (76, loop 256 f, LD f4f42dc crate, approved, unwired: Main hooks the smoker)
 * leans the back on the crate front plane (12 BG behind the pad, blades within
 * 1.5 BG, no penetration), smokes like 54 (puff f52-66), a warm-hands break
 * (f80-132), then turns left, sips from the thermos on the crate top (left
 * hand within 2 BG f164-176, at the mouth f200-216, back on the same spot
 * f236; puff f208-224) and leans again. Break frames f0-16, f66-80, f124-132,
 * f250-255. Prop: portAnimExtThermosAttach(). Mouth point: joint 3 + (0,-20,135).
 * GRATE_REACT
 * (32 f, one-shot) starts on stock idle f0 (head-only glance up f0-5,
 * startle f8-11 with a half step back, rifle up toward the grate, hold) and
 * its LAST FRAME IS stock look_around f17: chain the stock search entry
 * (look_around from frame 17, as chrlvActorLookFlustered) with merge 0.
 * Bunk (52-53, Bunker 3 LOWER bunks K1_bunk1/3/5/7 only: surface 59.3 cm,
 * upper bunk underside 148.3 cm, stand-up pad 96.4 cm to the side): play
 * with the chr's ground on the FLOOR (pad y - 32 BG) and root X/Z on the
 * bunk pad, the chr FACING THE FOOT END (-head). BUNK_LIE is a loop on the
 * back (breathing, head roll). BUNK_WAKE starts on BUNK_LIE f0, sits up with
 * the head kept under the upper bunk, turns -90 deg to the stand-up side
 * (the guard's left: standup_side == (head.z, 0, -head.x)), perches on the
 * edge bent forward and ends in stock idle on the stand-up pad, facing
 * standup_side (root travels 96.4 cm; the chr follows it). Mirrored bunks
 * do not fit.
 * Prisoner (48-51): SURRENDER_KNEEL starts in the stock run (frame 18 pose),
 * stops 140 cm on and kneels, hands behind the head (one-shot, root travels;
 * the chr follows it); SURRENDER_KNEEL_LOOP is its loop. DEATH_EXECUTED and
 * SURRENDER_RESCUE_RUN start on KNEEL_LOOP f0. DEATH_EXECUTED is not a
 * hit-reaction death; it ends still, face down. RESCUE_RUN gets up and
 * sprints (peak 25.62 engine units/frame, faster than Bond's 25.44) and ends
 * pose-matched on stock running f18 with its root step, so the engine run
 * cycle takes over.
 * Sit (43-47, Bunker 3 seats: 44.5 cm, no backrest, pad at the seat centre):
 * play with the chr's ground on the FLOOR and root X/Z on the seat pad,
 * facing the pad's look direction. SIT_IDLE / SIT_DOZE are loops, buttocks
 * mesh on the 44.5 cm surface (root Y 656), feet on the floor. SIT_DOWN starts
 * standing 25 cm in front of the pad (stock idle) and ends on SIT_IDLE f0;
 * SIT_WAKE_ALERT (from SIT_IDLE) and SIT_DOZE_WAKE (from SIT_DOZE) end in the
 * stock idle 25 cm in front of the pad. Feet stay within 49 cm of the pad
 * (bench front edge 18.5 cm + 32 cm clear floor).
 * Takedown (33-37): TAKEDOWN_NECK / TAKEDOWN_CHOKE are the victim side of a
 * stealth takedown from behind (one-shots, end lying face up, still);
 * BODY_DRAGGED (limp body, heels on the floor) and DRAG_BODY (dragger walking
 * backward, ~3.0 engine units/frame -Z) are a paired loop; FIND_BODY is a
 * one-shot (walk up, kneel, check, stand alert) ending in the idle stance.
 * Water (Caverns flood, v26): WADE, SWIM and STRUGGLE are loops. WADE walks
 * on the flooded floor (feet on Y 0, ~2.0 engine units/frame); SWIM keeps
 * root Y near idle, Main places the head just above the water. CLIMB_OUT
 * climbs onto a ledge 45 cm (450 raw) above the water and ends standing on
 * it (root Y 1083 + 850 in the authored scene). STRUGGLE and DROWN_DEATH
 * keep root Y neutral (idle) for Main's buoyancy; DROWN_DEATH is not a
 * hit-reaction death and ends still, face up.
 * Aim up (69-70, loops of 163 f, Bunker 3 ceiling grates / vents): the
 * guard aims (AIM_UP) or shines a torch (FLASHLIGHT_UP) up at ~55 deg
 * (51-59 with the scan), trunk arched back, head up; both share one back
 * bend. Stance = stock fire_standing_aiming_down_sights f60 (legs, pelvis),
 * stock idle breathing on the trunk. Any frame is a safe break (no
 * contacts besides the gun); f0 / f162 are scan-centred. FLASHLIGHT_UP:
 * the torch is in the LEFT fist beside the fore-end (16 cm left of the
 * barrel, 33 cm behind the right hand), beam parallel to the barrel:
 * portAnimExtLightRay() gives its lens origin + beam direction per frame.
 * Hit reactions (71-75; extras gate as all animext: 007 or Bunker 3, solo).
 * Built for the RIGHT side; play LIMP / HEAD_TURN flipped (the stock anim
 * flip) for the left. LIMP (71, loop 60 f): walk after a right leg hit,
 * short stiff-kneed stance on the hurt leg, ~9.8 raw/frame root +Z,
 * stance feet locked. SHOULDER_HOLD (72, loop 60 f): after a LEFT arm hit
 * (the rifle is on the right hand, so a right-arm hit has no one-handed
 * variant): left arm cradled (stock hit_left_arm end), rifle fired
 * one-handed at the shoulder, muzzle flashes at f6, f26, f44. RELOAD (73,
 * 84 f): mag out f14, in f43, slap f49. DUCK (74, 50 f): near-miss flinch,
 * ~11 cm down by f7, back up by f40. HEAD_TURN (75, 72 f): noise on his
 * right: head, trunk, then feet; ends on idle f0 with root yaw +90.
 * One-shots start and end on stock idle f0.
 * PORT_ANIMEXT_GUARD_FIRST / PORT_ANIMEXT_GUARD_COUNT mark the range.
 *
 * Extra explosion deaths are appended to heap COPIES of D_8002E648 and
 * of the explosion_animation_table group lists on 007. Stock arrays are
 * never written. chrlvExplosionDamage looks entries up through
 * portAnimExplEntry() and the group list through portAnimExplGroupTable()
 * / portAnimExplGroupCount() (MIDAS ANIM HOOK). Off 007 the hooks return
 * the stock addresses and counts (bit-exact); on 007 they return the copies.
 *
 * Control v16 suffocation (c16Choke in port_control16.c) uses
 * portAnimChokeDeathAnim() as of v17.1 (including Natalya; intended).
 * This module never writes the stock death_neck blob and never overwrites
 * the PTR_ANIM_death_neck slot. On 007 the callback returns death_choke_wild;
 * otherwise it returns the stock death_neck pointer. death_throat_clutch
 * is only an extra on 007 HIT_HEAD list copies (gun deaths) and is not
 * used for air-loss.
 */

/* Historical compile-time switch; ignored. Extras are always on for 007. */
#ifndef PORT_ANIMEXT_DEFAULT_ENABLED
#define PORT_ANIMEXT_DEFAULT_ENABLED 1
#endif

enum {
    PORT_ANIMEXT_KNEE = 0,
    PORT_ANIMEXT_FACEPLANT,
    PORT_ANIMEXT_HEADSHOT_KNEES,
    PORT_ANIMEXT_SLOWMO,
    PORT_ANIMEXT_SPIN_FLOP,
    PORT_ANIMEXT_TIMBER,
    PORT_ANIMEXT_LEG_KICK,
    PORT_ANIMEXT_HAND_TO_HEART,
    PORT_ANIMEXT_SIT_DOWN,
    PORT_ANIMEXT_ARM_SPINDOWN,
    PORT_ANIMEXT_BACK_STUMBLE,
    PORT_ANIMEXT_GUT_FOLD,
    PORT_ANIMEXT_THROAT_CLUTCH,
    PORT_ANIMEXT_SIT_SLIDE,
    PORT_ANIMEXT_EXPL_TUMBLE_BACK,
    PORT_ANIMEXT_EXPL_SIDE_ROLL,
    PORT_ANIMEXT_EXPL_FWD_KNOCK,
    PORT_ANIMEXT_CHOKE_WILD,
    PORT_ANIMEXT_BOND_CLUTCH_KNEES,
    PORT_ANIMEXT_BOND_WALL_SLIDE,
    PORT_ANIMEXT_BOND_SIDE_SPIN,
    PORT_ANIMEXT_GOLDEN_HEADSHOT,
    PORT_ANIMEXT_NECK_SPIN_FACE,
    PORT_ANIMEXT_SHOULDER_THROW,
    PORT_ANIMEXT_KNEE_STRUGGLE,
    PORT_ANIMEXT_STAGGER_STEPS,
    PORT_ANIMEXT_DOUBLE_TAP,
    PORT_ANIMEXT_GUARD_LOOKAROUND,
    PORT_ANIMEXT_GUARD_STRETCH,
    PORT_ANIMEXT_GUARD_CHECK_WATCH,
    PORT_ANIMEXT_GUARD_SCRATCH_BORED,
    PORT_ANIMEXT_GUARD_FLINCH_CHEST,
    PORT_ANIMEXT_GUARD_FLINCH_LEG,
    PORT_ANIMEXT_GUARD_TAKEDOWN_NECK,   /* 33 */
    PORT_ANIMEXT_GUARD_TAKEDOWN_CHOKE,  /* 34 */
    PORT_ANIMEXT_GUARD_BODY_DRAGGED,    /* 35 loop */
    PORT_ANIMEXT_GUARD_DRAG_BODY,       /* 36 loop */
    PORT_ANIMEXT_GUARD_FIND_BODY,       /* 37 */
    PORT_ANIMEXT_GUARD_WATER_WADE,         /* 38 loop */
    PORT_ANIMEXT_GUARD_WATER_SWIM,         /* 39 loop */
    PORT_ANIMEXT_GUARD_WATER_CLIMB_OUT,    /* 40 */
    PORT_ANIMEXT_GUARD_WATER_STRUGGLE,     /* 41 loop */
    PORT_ANIMEXT_GUARD_WATER_DROWN_DEATH,  /* 42 */
    PORT_ANIMEXT_GUARD_SIT_IDLE,           /* 43 loop */
    PORT_ANIMEXT_GUARD_SIT_DOZE,           /* 44 loop */
    PORT_ANIMEXT_GUARD_SIT_WAKE_ALERT,     /* 45 */
    PORT_ANIMEXT_GUARD_SIT_DOWN,           /* 46 */
    PORT_ANIMEXT_GUARD_SIT_DOZE_WAKE,      /* 47 */
    PORT_ANIMEXT_GUARD_SURRENDER_KNEEL,        /* 48 */
    PORT_ANIMEXT_GUARD_SURRENDER_KNEEL_LOOP,   /* 49 loop */
    PORT_ANIMEXT_GUARD_DEATH_EXECUTED,         /* 50 */
    PORT_ANIMEXT_GUARD_SURRENDER_RESCUE_RUN,   /* 51 */
    PORT_ANIMEXT_GUARD_BUNK_LIE,               /* 52 loop */
    PORT_ANIMEXT_GUARD_BUNK_WAKE,              /* 53 */
    PORT_ANIMEXT_GUARD_SMOKE_IDLE,             /* 54 loop */
    PORT_ANIMEXT_GUARD_GRATE_REACT,            /* 55 */
    PORT_ANIMEXT_BOND_B3_ROPE_LAND,            /* 56 */
    PORT_ANIMEXT_BOND_B3_GRATE_CROUCH,         /* 57 */
    PORT_ANIMEXT_BOND_B3_VENT_CRAWL,           /* 58 loop */
    PORT_ANIMEXT_GUARD_HEAVY_WALK,             /* 59 loop */
    PORT_ANIMEXT_GUARD_WORKBENCH,              /* 60 loop */
    PORT_ANIMEXT_GUARD_LOCKER_OPEN,            /* 61 */
    PORT_ANIMEXT_GUARD_LOCKER_RUMMAGE,         /* 62 loop */
    PORT_ANIMEXT_GUARD_COLD_CORNER,            /* 63 loop */
    PORT_ANIMEXT_GUARD_MAPTABLE,               /* 64 loop */
    PORT_ANIMEXT_GUARD_BECKON,                 /* 65 */
    PORT_ANIMEXT_GUARD_RADIO_EAR,              /* 66 */
    PORT_ANIMEXT_GUARD_LIGHTER_GIVE,           /* 67 */
    PORT_ANIMEXT_GUARD_LIGHTER_TAKE,           /* 68 */
    PORT_ANIMEXT_GUARD_AIM_UP,                 /* 69 loop */
    PORT_ANIMEXT_GUARD_FLASHLIGHT_UP,          /* 70 loop */
    PORT_ANIMEXT_GUARD_LIMP,                   /* 71 loop */
    PORT_ANIMEXT_GUARD_SHOULDER_HOLD,          /* 72 loop */
    PORT_ANIMEXT_GUARD_RELOAD,                 /* 73 */
    PORT_ANIMEXT_GUARD_DUCK,                   /* 74 */
    PORT_ANIMEXT_GUARD_HEAD_TURN,              /* 75 */
    PORT_ANIMEXT_GUARD_SMOKE_LEAN,             /* 76 loop */
    PORT_ANIMEXT_RESERVED_77,                  /* 77 reserved: GUARD_BUNK_LIE_DOWN on anim-v25fix (c2cb6cb) */
    PORT_ANIMEXT_RESERVED_78,                  /* 78 reserved */
    PORT_ANIMEXT_BOND_HELI_JUMP,               /* 79 SurBunk v4.3: out of the heli cabin door onto the snow (was 77) */
    PORT_ANIMEXT_BOND_HELI_CABIN,              /* 80 SurBunk v4.3.1: stands in the cabin, steps to the door, jumps out */
    PORT_ANIMEXT_NATALYA_HELI_PILOT,           /* 81 loop SurBunk v4.3.2: seated pilot, hands on cyclic and collective */
    PORT_ANIMEXT_NATALYA_HELI_LOOK,            /* 82 loop SurBunk v4.3.2: the same, head turned to the door */
    PORT_ANIMEXT_ALEC_VENT_CLIMB,              /* 83 finale GM-6: Alec climbs out of the room-60 floor vent */
    PORT_ANIMEXT_R65_STAIR_FALL,               /* 84 finale GM-9: balcony guard 1 shot, falls backwards down the stairs (in place + path) */
    PORT_ANIMEXT_R65_RAIL_FALL,                /* 85 finale GM-9: balcony guard 2 shot, over the railing to the hall floor (in place + path) */
    PORT_ANIMEXT_P3_GLASS_JUMP,                /* 86 finale GM-9: squad soldier out through the glass, over the catwalk rail, ~5.6 m drop */
    PORT_ANIMEXT_ANIM_COUNT
};

/* GM-9 finale clips play in place; their pelvis X/Z per clip frame (raw mm, clip space: x = his left, z = forward) */
extern const short port_anim_r65_stair_fall_path[96][3];
extern const short port_anim_r65_rail_fall_path[96][3];
extern const short port_anim_p3_glass_jump_path[120][3];

#define PORT_ANIMEXT_GUARD_FIRST  PORT_ANIMEXT_GUARD_LOOKAROUND
#define PORT_ANIMEXT_GUARD_COUNT  50

struct ChrHitReaction; /* game/chr.h */

/* v25 kill switch: g_PortAnimExtras (default 1; midas.ini [display]
 * anim_extras, console cl_anim_extras). 0 = stock animations everywhere.
 * SetEnabled changes it and re-syncs the tables (portAnimExtSync); a change
 * drops running golden effects. */
extern s32 g_PortAnimExtras;
s32  portAnimExtEnabled(void);
void portAnimExtSetEnabled(s32 on);

/* The table a hook would use: the copy after install, otherwise the
 * original ROM table. */
s32 *portAnimExtTable(void);

/* Number of slots in portAnimExtTable() excluding the 0 terminator. */
s32  portAnimExtCount(void);

/* Make a heap copy of animation_table_ptrs1 if none exists.
 * Returns 1 if a copy is in place, 0 if allocation failed.
 * Never writes the original table. */
s32  portAnimExtInstall(void);

/* Append a RAM-resident ModelAnimation to the copy. Returns the new
 * index (>= ANIM_MAX for the first extra), or -1 on failure.
 * The original ROM table is not modified. */
s32  portAnimExtAppend(struct ModelAnimation *anim);

/* HIT_LEFT_FOOT .. HIT_RIGHT_THIGH (bondaicommands.h HITTARGET 1..6). */
s32  portAnimExtIsLegHitpart(s32 hitpart);

/* The RAM death_knee_collapse animation (address bit 0x80000000 set). */
struct ModelAnimation *portAnimExtKneeAnim(void);

/* RAM ModelAnimation for a PORT_ANIMEXT_* id, after init. NULL if bad id.
 * Valid after Sync on any difficulty (init always runs). */
struct ModelAnimation *portAnimExtAnim(s32 id);

/* 1 if id is one of the six general (non-death) guard anims. */
s32  portAnimExtIsGuardAnim(s32 id);

/* Appended animation_table copy index for a general guard anim, after a
 * 007 Sync has registered the extras. Returns -1 for a bad id, or if
 * the table copy has not been registered yet (non-007, or install failed). */
s32  portAnimExtGuardIndex(s32 id);

/* FLASHLIGHT_UP torch: fills origin[3] (lens, chr local raw: +Z facing,
 * +X his right, floor y 0; 10 raw = 1 cm) and dir[3] (unit beam
 * direction, chr local) at the given frame (loop: wrapped, linear between
 * frames, the last frame blends into f0) and returns 1. Any other id:
 * zeros, returns 0. Either pointer may be NULL. */
s32  portAnimExtLightRay(s32 id, f32 frame, f32 *origin, f32 *dir);

/* 1 if animext id is a loop (cycle: after the last frame play frame 0
 * again), 0 for one-shots and invalid ids. The stored anims carry no loop
 * flag (unk07 = 0): Main must loop these itself. */
s32  portAnimExtIsLoop(s32 id);
/* LOCKER_OPEN door prop: the W1 locker door angle in degrees (0 closed,
 * 95 open, outward toward the chr around the hinge on the chr's right) at
 * the given frame (clamped, linear between frames; 0 until the grip f24,
 * the hand's angle during the pull f24-38, 95 from f58). LOCKER_RUMMAGE: 95.
 * Any other id: 0. */
f32  portAnimExtLockerDoorAngle(s32 id, f32 frame);

/* SMOKE_LEAN thermos prop: fills out_pos[3] with the thermos origin (base
 * centre, pad-local raw: +Z = the S3_smoker pad facing, +X his right, floor
 * y 0; 10 raw = 1 cm) at the given frame (loop: wrapped, linear between
 * frames, the last frame blends into f0) and returns 1. At rest: the crate-
 * top spot. While held: follows the left-hand grip. Any other id: zeros,
 * returns 0. out_pos may be NULL. */
s32  portAnimExtThermosAttach(s32 id, f32 frame, f32 *out_pos);

/* apply=1: for each applicable hit-part row, point deathAnims at a COPY
 * of the stock list plus the matching extra entries; update deathAnimCount.
 * apply=0: restore the original pointers and counts.
 * Never writes the original StruckAnim arrays.
 * Returns 1 if this table is currently patched, 0 if stock pointers. */
s32  portAnimExtPatchDeaths(struct ChrHitReaction *table, s32 apply);

/* Backward-compatible alias: same as portAnimExtPatchDeaths. */
s32  portAnimExtPatchLegDeaths(struct ChrHitReaction *table, s32 apply);

/* If difficulty is 007, register the RAM anims on the table copy and
 * patch g_HitReactionTable; otherwise restore the lists.
 * Safe to call more than once (will not append twice). */
void portAnimExtSync(void);

/* HIT_LEFT_HAND .. HIT_RIGHT_SHOULDER. */
s32  portAnimExtIsArmHitpart(s32 hitpart);

/* apply=1: copy D_8002E648 + group lists, append explosion extras.
 * chrlvExplosionDamage then indexes the copies via portAnimExplEntry and
 * portAnimExplGroupTable/Count. apply=0: drop the copies. Stock untouched.
 * Returns 1 if currently patched. */
s32  portAnimExtPatchExplosions(s32 apply);

/* Lookups used by chrlvExplosionDamage. Off 007 / inactive: the stock
 * D_8002E648 entry and explosion_animation_table fields (bit-exact).
 * On 007 with the copy active: the heap copies. Stock is never written. */
struct explosion_death_animation;
struct explosion_death_animation *portAnimExplEntry(s32 idx);
const s8 *portAnimExplGroupTable(s32 group);
s32  portAnimExplGroupCount(s32 group);

/* 007: death_choke_wild. Otherwise the stock death_neck pointer.
 * Does not write death_neck. Used by Control v16 c16Choke (v17.1). */
struct ModelAnimation *portAnimChokeDeathAnim(void);
f32  portAnimChokeDeathThud1(void);
f32  portAnimChokeDeathThud2(void);

/* Bond player-death extras. On 007, replace *anim with a uniform pick
 * from the 12 stock bond deaths plus the 3 extras. Off 007 this is a
 * no-op so the already-chosen stock anim/flip stay bit-exact. Hooked
 * from bheadStartDeathAnimation. */
void portAnimApplyBondDeath(struct ModelAnimation **anim, s32 *flip);

/* 1 if cur is one of the 007 Bond extra death anims (RAM pointers).
 * Off 007 always returns 0, so the stock membership loop is unchanged. */
s32  portAnimBondDeathContains(s32 cur);

/* MP body re-pick. Off 007: the exact stock formula
 *   g_bondviewBondDeathAnimations[randomGetNext() % count] + ptr_animation_table
 *   *angle = 0.5f
 * On 007: the same, plus the 3 extras in the pool. */
void portAnimPickBondBodyDeath(s32 *anim, f32 *angle);

/* Golden Gun / Golden PP7 headshot, stage 1. Returns 1 if this callback
 * took the death (007 + ITEM_GOLDENGUN/ITEM_GOLDWPPK + HIT_HEAD): sets a
 * per-chr flag, plays death_golden_headshot (not on the normal head list),
 * and starts the blood/gib burst. Otherwise returns 0 and does nothing.
 * Hook is in triggered_on_shot_hit (v17.1). The anim always blends
 * and respects flag1 like the stock death path. */
s32  portAnimGoldenHeadshot(struct ChrRecord *chr, s32 weaponid, s32 hitpart);

/* chrTick: hide the head (and allow the caller to skip the hat) when the
 * golden-headshot flag is set. Off 007 / no flag: leave *headVisible. */
void portAnimChrTickDecap(struct ChrRecord *chr, s32 *headVisible);
s32  portAnimGoldenModelHeadless(struct Model *model);  /* v25.2 render hook: hide the head model */

/* chrTick: repeated neck spurt for ~1.5 s after a golden headshot. No-op
 * when the flag is not set. */
void portAnimChrTick(struct ChrRecord *chr);

/* 1 if this chr is in the golden-headshot stage (head hidden, stump drawn). */
s32  portAnimGoldenIsActive(struct ChrRecord *chr);

/* chrRenderProp: draw the stage-2 neck stump and shreds at the head
 * placeholder matrix. Off 007 / no flag: returns gdl unchanged.
 * Gibs and the blood pool are drawn separately by
 * portAnimGoldenRenderWorldFx (they outlive the corpse). */
Gfx *portAnimGoldenRenderStump(struct ChrRecord *chr, Gfx *gdl);

/* Recolor stock flying-particle quads to blood red (port-side tint).
 * Kept for compatibility; stage 3 no longer uses those billboards for
 * the golden-headshot burst. */
void portAnimGoldenTintVerts(Vtx *v, s32 n);
void portAnimGoldenTintLastParticles(s32 count);

/* Stage 3: real gib meshes, blood texture, floor pool, shred swing. */
void portAnimGoldenS3Reset(void);
void portAnimGoldenS3Burst(struct ChrRecord *chr, s32 heavy);
void portAnimGoldenS3BurstAt(struct ChrRecord *chr, f32 x, f32 y, f32 z, f32 floor_y, s32 heavy);
void portAnimGoldenS3SpawnAt(f32 x, f32 y, f32 z, f32 floor_y, s32 heavy);
void portAnimGoldenS3Tick(void);
void portAnimGoldenS3TickChr(struct ChrRecord *chr);
void portAnimGoldenS3TickFrame(void);
void portAnimGoldenS3DetachChr(struct ChrRecord *chr);
s32  portAnimGoldenS3GibCount(void);
s32  portAnimGoldenS3PoolCount(void);
s32  portAnimGoldenS3GibState(s32 i, f32 *y, s32 *settled, s32 *alpha);
/* v25 test accessors: pool on the real floor (waiting = hidden while the
 * death plays), gib position / floor / wall bounces. */
s32  portAnimGoldenS3PoolState(s32 i, f32 *x, f32 *y, f32 *z, f32 *r, s32 *alpha, s32 *waiting);
s32  portAnimGoldenS3GibInfo(s32 i, f32 *x, f32 *z, f32 *floor_y, s32 *walls);
/* v25: burst / pool origin (head switch, else neck joint, else prop height) */
void portAnimGoldenNeckPos(struct ChrRecord *chr, struct coord3d *out);
s32  portAnimGoldenTicks(struct ChrRecord *chr);
void portAnimGoldenS3ApplyShreds(s32 ticks);
Gfx *portAnimGoldenS3RenderStump(Gfx *gdl);
s32  portAnimGoldenS3StumpIsClean(void);   /* v25.1 test accessor */
Gfx *portAnimGoldenS3RenderFx(struct ChrRecord *chr, Gfx *gdl);

/* World-space pass: all live gibs and blood pools, independent of the
 * corpse / chr slot. Hooked once into the room/prop render loop. */
Gfx *portAnimGoldenRenderWorldFx(Gfx *gdl);

/* Restore geometry / combine / render mode after a golden draw. Cycle,
 * fog bit and render mode follow the level fog flag (g_FogSkyIsEnabled)
 * so fogless stages are not forced into 2-cycle+fog. */
void portAnimGoldenPriorMode(s32 *fog, s32 *two_cycle);
Gfx *portAnimGoldenRestoreModes(Gfx *gdl);

#ifdef __cplusplus
}
#endif

#endif
