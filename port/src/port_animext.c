#include "port_animext.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <bondconstants.h>
#include "bondaicommands.h"
#include "game/chr.h"
#include "game/explosion.h"
#include "game/initanitable.h"
#include "game/lv.h"
#include "port_bunker3.h"
#include "game/model.h"
#include <random.h>

#ifndef PTR_ANIM_death_neck
#define PTR_ANIM_death_neck 0x2E64
#endif

extern s32 animation_table_ptrs1[];
extern struct animation_table_data *ptr_animation_table;
extern s32 g_bondviewBondDeathAnimations[];
extern s32 g_bondviewBondDeathAnimationsCount;
extern u32 randomGetNext(void);
extern void chrStopFiring(struct ChrRecord *self);
extern void explosionInitFlyingParticles(coord3d *spawnpos, f32 a, f32 b, f32 c, f32 d);
extern Mtxf *modelFindNodeMtx(struct Model *model, struct ModelNode *node, s32 arg2);

extern struct ModelAnimation port_anim_death_knee_collapse;
extern const s32 port_anim_death_knee_thudframe;
extern void portAnimDeathKneeInit(void);

extern struct ModelAnimation port_anim_death_knee_faceplant;
extern const s32 port_anim_death_knee_faceplant_thudframe;
extern void portAnimDeathKneeFaceplantInit(void);

extern struct ModelAnimation port_anim_death_headshot_knees;
extern const s32 port_anim_death_headshot_knees_thudframe;
extern void portAnimDeathHeadshotKneesInit(void);

extern struct ModelAnimation port_anim_death_slowmo_theatrical;
extern const s32 port_anim_death_slowmo_theatrical_thudframe;
extern void portAnimDeathSlowmoInit(void);

extern struct ModelAnimation port_anim_death_spin_flop;
extern const s32 port_anim_death_spin_flop_thudframe;
extern void portAnimDeathSpinFlopInit(void);

extern struct ModelAnimation port_anim_death_timber;
extern const s32 port_anim_death_timber_thudframe;
extern void portAnimDeathTimberInit(void);

extern struct ModelAnimation port_anim_death_leg_kick;
extern const s32 port_anim_death_leg_kick_thudframe;
extern void portAnimDeathLegKickInit(void);

extern struct ModelAnimation port_anim_death_hand_to_heart;
extern const s32 port_anim_death_hand_to_heart_thudframe;
extern void portAnimDeathHandToHeartInit(void);

extern struct ModelAnimation port_anim_death_sit_down;
extern const s32 port_anim_death_sit_down_thudframe;
extern void portAnimDeathSitDownInit(void);

extern struct ModelAnimation port_anim_death_arm_spindown;
extern const s32 port_anim_death_arm_spindown_thudframe;
extern void portAnimDeathArmSpindownInit(void);

extern struct ModelAnimation port_anim_death_back_stumble;
extern const s32 port_anim_death_back_stumble_thudframe;
extern void portAnimDeathBackStumbleInit(void);

extern struct ModelAnimation port_anim_death_gut_fold;
extern const s32 port_anim_death_gut_fold_thudframe;
extern void portAnimDeathGutFoldInit(void);

extern struct ModelAnimation port_anim_death_throat_clutch;
extern const s32 port_anim_death_throat_clutch_thudframe;
extern void portAnimDeathThroatClutchInit(void);

extern struct ModelAnimation port_anim_death_sit_slide;
extern const s32 port_anim_death_sit_slide_thudframe;
extern void portAnimDeathSitSlideInit(void);

extern struct ModelAnimation port_anim_death_expl_tumble_back;
extern const s32 port_anim_death_expl_tumble_back_thudframe;
extern void portAnimDeathExplTumbleBackInit(void);

extern struct ModelAnimation port_anim_death_expl_side_roll;
extern const s32 port_anim_death_expl_side_roll_thudframe;
extern void portAnimDeathExplSideRollInit(void);

extern struct ModelAnimation port_anim_death_expl_fwd_knock;
extern const s32 port_anim_death_expl_fwd_knock_thudframe;
extern void portAnimDeathExplFwdKnockInit(void);

extern struct ModelAnimation port_anim_death_choke_wild;
extern const s32 port_anim_death_choke_wild_thudframe;
extern void portAnimDeathChokeWildInit(void);

extern struct ModelAnimation port_anim_death_bond_clutch_knees;
extern const s32 port_anim_death_bond_clutch_knees_thudframe;
extern void portAnimDeathBondClutchKneesInit(void);

extern struct ModelAnimation port_anim_death_bond_wall_slide;
extern const s32 port_anim_death_bond_wall_slide_thudframe;
extern void portAnimDeathBondWallSlideInit(void);

extern struct ModelAnimation port_anim_death_bond_side_spin;
extern const s32 port_anim_death_bond_side_spin_thudframe;
extern void portAnimDeathBondSideSpinInit(void);

extern struct ModelAnimation port_anim_death_golden_headshot;
extern const s32 port_anim_death_golden_headshot_thudframe;
extern void portAnimDeathGoldenHeadshotInit(void);

extern struct ModelAnimation port_anim_death_neck_spin_face;
extern const s32 port_anim_death_neck_spin_face_thudframe;
extern void portAnimDeathNeckSpinFaceInit(void);

extern struct ModelAnimation port_anim_death_shoulder_throw;
extern const s32 port_anim_death_shoulder_throw_thudframe;
extern void portAnimDeathShoulderThrowInit(void);

extern struct ModelAnimation port_anim_death_knee_struggle;
extern const s32 port_anim_death_knee_struggle_thudframe;
extern void portAnimDeathKneeStruggleInit(void);

extern struct ModelAnimation port_anim_death_stagger_steps;
extern const s32 port_anim_death_stagger_steps_thudframe;
extern void portAnimDeathStaggerStepsInit(void);

extern struct ModelAnimation port_anim_death_double_tap;
extern const s32 port_anim_death_double_tap_thudframe;
extern void portAnimDeathDoubleTapInit(void);

extern struct ModelAnimation port_anim_guard_look_around;
extern const s32 port_anim_guard_look_around_thudframe;
extern void portAnimGuardLookAroundInit(void);

extern struct ModelAnimation port_anim_guard_stretch;
extern const s32 port_anim_guard_stretch_thudframe;
extern void portAnimGuardStretchInit(void);

extern struct ModelAnimation port_anim_guard_check_watch;
extern const s32 port_anim_guard_check_watch_thudframe;
extern void portAnimGuardCheckWatchInit(void);

extern struct ModelAnimation port_anim_guard_scratch_bored;
extern const s32 port_anim_guard_scratch_bored_thudframe;
extern void portAnimGuardScratchBoredInit(void);

extern struct ModelAnimation port_anim_guard_flinch_chest;
extern const s32 port_anim_guard_flinch_chest_thudframe;
extern void portAnimGuardFlinchChestInit(void);

extern struct ModelAnimation port_anim_guard_flinch_leg;
extern const s32 port_anim_guard_flinch_leg_thudframe;
extern void portAnimGuardFlinchLegInit(void);

extern struct ModelAnimation port_anim_guard_wade;
extern const s32 port_anim_guard_wade_thudframe;
extern void portAnimGuardWadeInit(void);

extern struct ModelAnimation port_anim_guard_swim_surface;
extern const s32 port_anim_guard_swim_surface_thudframe;
extern void portAnimGuardSwimSurfaceInit(void);

extern struct ModelAnimation port_anim_guard_climb_out;
extern const s32 port_anim_guard_climb_out_thudframe;
extern void portAnimGuardClimbOutInit(void);

extern struct ModelAnimation port_anim_guard_swim_struggle;
extern const s32 port_anim_guard_swim_struggle_thudframe;
extern void portAnimGuardSwimStruggleInit(void);

extern struct ModelAnimation port_anim_guard_death_drown;
extern const s32 port_anim_guard_death_drown_thudframe;
extern void portAnimGuardDeathDrownInit(void);

extern struct ModelAnimation port_anim_guard_takedown_neck;
extern const s32 port_anim_guard_takedown_neck_thudframe;
extern void portAnimGuardTakedownNeckInit(void);

extern struct ModelAnimation port_anim_guard_takedown_choke;
extern const s32 port_anim_guard_takedown_choke_thudframe;
extern void portAnimGuardTakedownChokeInit(void);

extern struct ModelAnimation port_anim_guard_body_dragged;
extern const s32 port_anim_guard_body_dragged_thudframe;
extern void portAnimGuardBodyDraggedInit(void);

extern struct ModelAnimation port_anim_guard_drag_body;
extern const s32 port_anim_guard_drag_body_thudframe;
extern void portAnimGuardDragBodyInit(void);

extern struct ModelAnimation port_anim_guard_find_body;
extern const s32 port_anim_guard_find_body_thudframe;
extern void portAnimGuardFindBodyInit(void);

extern struct ModelAnimation port_anim_guard_sit_idle;
extern const s32 port_anim_guard_sit_idle_thudframe;
extern void portAnimGuardSitIdleInit(void);

extern struct ModelAnimation port_anim_guard_sit_doze;
extern const s32 port_anim_guard_sit_doze_thudframe;
extern void portAnimGuardSitDozeInit(void);

extern struct ModelAnimation port_anim_guard_sit_wake_alert;
extern const s32 port_anim_guard_sit_wake_alert_thudframe;
extern void portAnimGuardSitWakeAlertInit(void);

extern struct ModelAnimation port_anim_guard_sit_down;
extern const s32 port_anim_guard_sit_down_thudframe;
extern void portAnimGuardSitDownInit(void);

extern struct ModelAnimation port_anim_guard_sit_doze_wake;
extern const s32 port_anim_guard_sit_doze_wake_thudframe;
extern void portAnimGuardSitDozeWakeInit(void);

extern struct ModelAnimation port_anim_guard_surrender_kneel;
extern const s32 port_anim_guard_surrender_kneel_thudframe;
extern void portAnimGuardSurrenderKneelInit(void);

extern struct ModelAnimation port_anim_guard_surrender_kneel_loop;
extern const s32 port_anim_guard_surrender_kneel_loop_thudframe;
extern void portAnimGuardSurrenderKneelLoopInit(void);

extern struct ModelAnimation port_anim_guard_death_executed;
extern const s32 port_anim_guard_death_executed_thudframe;
extern void portAnimGuardDeathExecutedInit(void);

extern struct ModelAnimation port_anim_guard_surrender_rescue_run;
extern const s32 port_anim_guard_surrender_rescue_run_thudframe;
extern void portAnimGuardSurrenderRescueRunInit(void);

extern struct ModelAnimation port_anim_guard_bunk_lie;
extern const s32 port_anim_guard_bunk_lie_thudframe;
extern void portAnimGuardBunkLieInit(void);

extern struct ModelAnimation port_anim_guard_bunk_wake;
extern const s32 port_anim_guard_bunk_wake_thudframe;
extern void portAnimGuardBunkWakeInit(void);

extern struct ModelAnimation port_anim_guard_smoke_idle;
extern const s32 port_anim_guard_smoke_idle_thudframe;
extern void portAnimGuardSmokeIdleInit(void);

extern struct ModelAnimation port_anim_guard_grate_react;
extern const s32 port_anim_guard_grate_react_thudframe;
extern void portAnimGuardGrateReactInit(void);

extern struct ModelAnimation port_anim_bond_b3_rope_land;
extern const s32 port_anim_bond_b3_rope_land_thudframe;
extern void portAnimBondB3RopeLandInit(void);

extern struct ModelAnimation port_anim_bond_b3_grate_crouch;
extern const s32 port_anim_bond_b3_grate_crouch_thudframe;
extern void portAnimBondB3GrateCrouchInit(void);

extern struct ModelAnimation port_anim_bond_b3_vent_crawl;
extern const s32 port_anim_bond_b3_vent_crawl_thudframe;
extern void portAnimBondB3VentCrawlInit(void);

extern struct ModelAnimation port_anim_guard_heavy_walk;
extern const s32 port_anim_guard_heavy_walk_thudframe;
extern void portAnimGuardHeavyWalkInit(void);
extern struct ModelAnimation port_anim_guard_workbench;
extern const s32 port_anim_guard_workbench_thudframe;
extern void portAnimGuardWorkbenchInit(void);
extern struct ModelAnimation port_anim_guard_locker_open;
extern const s32 port_anim_guard_locker_open_thudframe;
extern void portAnimGuardLockerOpenInit(void);
extern struct ModelAnimation port_anim_guard_locker_rummage;
extern const s32 port_anim_guard_locker_rummage_thudframe;
extern void portAnimGuardLockerRummageInit(void);
extern struct ModelAnimation port_anim_guard_cold_corner;
extern const s32 port_anim_guard_cold_corner_thudframe;
extern void portAnimGuardColdCornerInit(void);
extern struct ModelAnimation port_anim_guard_maptable;
extern const s32 port_anim_guard_maptable_thudframe;
extern void portAnimGuardMaptableInit(void);
extern struct ModelAnimation port_anim_guard_beckon;
extern const s32 port_anim_guard_beckon_thudframe;
extern void portAnimGuardBeckonInit(void);
extern struct ModelAnimation port_anim_guard_radio_ear;
extern const s32 port_anim_guard_radio_ear_thudframe;
extern void portAnimGuardRadioEarInit(void);
extern struct ModelAnimation port_anim_guard_lighter_give;
extern const s32 port_anim_guard_lighter_give_thudframe;
extern void portAnimGuardLighterGiveInit(void);
extern struct ModelAnimation port_anim_guard_lighter_take;
extern const s32 port_anim_guard_lighter_take_thudframe;
extern void portAnimGuardLighterTakeInit(void);
extern struct ModelAnimation port_anim_guard_aim_up;
extern const s32 port_anim_guard_aim_up_thudframe;
extern void portAnimGuardAimUpInit(void);
extern struct ModelAnimation port_anim_guard_flashlight_up;
extern const s32 port_anim_guard_flashlight_up_thudframe;
extern void portAnimGuardFlashlightUpInit(void);
extern struct ModelAnimation port_anim_guard_limp;
extern const s32 port_anim_guard_limp_thudframe;
extern void portAnimGuardLimpInit(void);
extern struct ModelAnimation port_anim_guard_shoulder_hold;
extern const s32 port_anim_guard_shoulder_hold_thudframe;
extern void portAnimGuardShoulderHoldInit(void);
extern struct ModelAnimation port_anim_guard_reload;
extern const s32 port_anim_guard_reload_thudframe;
extern void portAnimGuardReloadInit(void);
extern struct ModelAnimation port_anim_guard_duck;
extern const s32 port_anim_guard_duck_thudframe;
extern void portAnimGuardDuckInit(void);
extern struct ModelAnimation port_anim_guard_head_turn;
extern const s32 port_anim_guard_head_turn_thudframe;
extern void portAnimGuardHeadTurnInit(void);
extern struct ModelAnimation port_anim_guard_smoke_lean;
extern const s32 port_anim_guard_smoke_lean_thudframe;
extern void portAnimGuardSmokeLeanInit(void);
extern struct ModelAnimation port_anim_bond_heli_jump;
extern void portAnimBondHeliJumpInit(void);
extern struct ModelAnimation port_anim_bond_heli_cabin;
extern void portAnimBondHeliCabinInit(void);
extern struct ModelAnimation port_anim_natalya_heli_pilot, port_anim_natalya_heli_look;
extern void portAnimNatalyaHeliPilotInit(void);
extern void portAnimNatalyaHeliLookInit(void);
extern struct ModelAnimation port_anim_alec_vent_climb;
extern void portAnimAlecVentClimbInit(void);
extern struct ModelAnimation port_anim_r65_stair_fall, port_anim_r65_rail_fall, port_anim_p3_glass_jump;
extern void portAnimR65StairFallInit(void);
extern void portAnimR65RailFallInit(void);
extern void portAnimP3GlassJumpInit(void);
extern const short port_anim_guard_flashlight_up_ray[163][6];
extern const short port_anim_guard_locker_open_door_cdeg[72];
extern const short port_anim_guard_smoke_lean_thermos[256][3];

static s32 *s_copy;
static s32  s_count; /* slots, excluding the 0 terminator */
static s32  s_cap;
static s32  s_deaths_registered;
static s32  s_table_index[PORT_ANIMEXT_ANIM_COUNT];

/* 007 solo only. The difficulty is not reset for multiplayer (front.c only
 * sets it on a solo mission start), so after a 007 mission an MP game still
 * reports 007: the extras must not reach MP bodies, golden kills or the MP
 * third-person death pick (bondview2.c, other players). */
extern s32 getPlayerCount(void);

/* v25 kill switch (midas.ini [display] anim_extras, console cl_anim_extras):
 * 1 = the extras on 007 solo (default), 0 = stock only everywhere (stock
 * death lists and explosion groups, no golden headshot / stump / gibs /
 * pools, stock Bond deaths, choke_wild -> stock death_neck, no idles). */
s32 g_PortAnimExtras = 1;

/* Extras live: the v25 conditions (switch on, solo) AND (007 OR the Bunker 3
 * Mission Select slot, any difficulty; Bunker 3 reuses the Bunker 2 stage).
 * portBunker3Active() comes from Main's port_bunker3 (stub until it lands). */
static s32 animext_live(void)
{
    return g_PortAnimExtras && getPlayerCount() == 1
        && (lvlGetSelectedDifficulty() == DIFFICULTY_007 || portBunker3Active());
}

s32 portAnimExtEnabled(void)
{
    return g_PortAnimExtras != 0;
}

void portAnimExtSetEnabled(s32 on)
{
    s32 v = on ? 1 : 0;
    if (v == (g_PortAnimExtras != 0))
        return;
    g_PortAnimExtras = v;
    printf("animext: anim extras %s\n", v ? "on (007 or Bunker 3, solo)" : "off (stock animations only)");
    portAnimExtSync();
}

static s32 table_len(s32 *t)
{
    s32 n = 0;
    if (t == NULL)
        return 0;
    while (t[n] != 0)
        n++;
    return n;
}

s32 *portAnimExtTable(void)
{
    return s_copy ? s_copy : animation_table_ptrs1;
}

s32 portAnimExtCount(void)
{
    return s_copy ? s_count : table_len(animation_table_ptrs1);
}

s32 portAnimExtInstall(void)
{
    s32 n, i;
    s32 *src;
    s32 *copy;

    if (s_copy)
        return 1;

    src = animation_table_ptrs1;
    n = table_len(src);
    /* room for a handful of extras before the next realloc */
    s_cap = n + 48;
    copy = (s32 *)malloc((size_t)(s_cap + 1) * sizeof(s32));
    if (copy == NULL)
        return 0;
    for (i = 0; i < n; i++)
        copy[i] = src[i];
    copy[n] = 0;
    s_copy = copy;
    s_count = n;
    return 1;
}

s32 portAnimExtAppend(struct ModelAnimation *anim)
{
    s32 *grown;
    s32 newcap, i;

    if (anim == NULL)
        return -1;
    if (s_copy == NULL && !portAnimExtInstall())
        return -1;
    if (s_count + 1 >= s_cap) {
        newcap = s_cap * 2;
        if (newcap < s_count + 16)
            newcap = s_count + 16;
        grown = (s32 *)malloc((size_t)(newcap + 1) * sizeof(s32));
        if (grown == NULL)
            return -1;
        for (i = 0; i < s_count; i++)
            grown[i] = s_copy[i];
        grown[s_count] = 0;
        free(s_copy);
        s_copy = grown;
        s_cap = newcap;
    }
    s_copy[s_count] = (s32)(intptr_t)anim;
    s_count++;
    s_copy[s_count] = 0;
    return s_count - 1;
}

s32 portAnimExtIsLegHitpart(s32 hitpart)
{
    return hitpart == HIT_LEFT_FOOT
        || hitpart == HIT_LEFT_LEG
        || hitpart == HIT_LEFT_THIGH
        || hitpart == HIT_RIGHT_FOOT
        || hitpart == HIT_RIGHT_LEG
        || hitpart == HIT_RIGHT_THIGH;
}

static void init_all_deaths(void)
{
    portAnimDeathKneeInit();
    portAnimDeathKneeFaceplantInit();
    portAnimDeathHeadshotKneesInit();
    portAnimDeathSlowmoInit();
    portAnimDeathSpinFlopInit();
    portAnimDeathTimberInit();
    portAnimDeathLegKickInit();
    portAnimDeathHandToHeartInit();
    portAnimDeathSitDownInit();
    portAnimDeathArmSpindownInit();
    portAnimDeathBackStumbleInit();
    portAnimDeathGutFoldInit();
    portAnimDeathThroatClutchInit();
    portAnimDeathSitSlideInit();
    portAnimDeathExplTumbleBackInit();
    portAnimDeathExplSideRollInit();
    portAnimDeathExplFwdKnockInit();
    portAnimDeathChokeWildInit();
    portAnimDeathBondClutchKneesInit();
    portAnimDeathBondWallSlideInit();
    portAnimDeathBondSideSpinInit();
    portAnimDeathGoldenHeadshotInit();
    portAnimDeathNeckSpinFaceInit();
    portAnimDeathShoulderThrowInit();
    portAnimDeathKneeStruggleInit();
    portAnimDeathStaggerStepsInit();
    portAnimDeathDoubleTapInit();
    portAnimGuardLookAroundInit();
    portAnimGuardStretchInit();
    portAnimGuardCheckWatchInit();
    portAnimGuardScratchBoredInit();
    portAnimGuardFlinchChestInit();
    portAnimGuardFlinchLegInit();
    portAnimGuardWadeInit();
    portAnimGuardSwimSurfaceInit();
    portAnimGuardClimbOutInit();
    portAnimGuardSwimStruggleInit();
    portAnimGuardDeathDrownInit();
    portAnimGuardTakedownNeckInit();
    portAnimGuardTakedownChokeInit();
    portAnimGuardBodyDraggedInit();
    portAnimGuardDragBodyInit();
    portAnimGuardFindBodyInit();
    portAnimGuardSitIdleInit();
    portAnimGuardSitDozeInit();
    portAnimGuardSitWakeAlertInit();
    portAnimGuardSitDownInit();
    portAnimGuardSitDozeWakeInit();
    portAnimGuardSurrenderKneelInit();
    portAnimGuardSurrenderKneelLoopInit();
    portAnimGuardDeathExecutedInit();
    portAnimGuardSurrenderRescueRunInit();
    portAnimGuardBunkLieInit();
    portAnimGuardBunkWakeInit();
    portAnimGuardSmokeIdleInit();
    portAnimGuardGrateReactInit();
    portAnimBondB3RopeLandInit();
    portAnimBondB3GrateCrouchInit();
    portAnimBondB3VentCrawlInit();
    portAnimGuardHeavyWalkInit();
    portAnimGuardWorkbenchInit();
    portAnimGuardLockerOpenInit();
    portAnimGuardLockerRummageInit();
    portAnimGuardColdCornerInit();
    portAnimGuardMaptableInit();
    portAnimGuardBeckonInit();
    portAnimGuardRadioEarInit();
    portAnimGuardLighterGiveInit();
    portAnimGuardLighterTakeInit();
    portAnimGuardAimUpInit();
    portAnimGuardFlashlightUpInit();
    portAnimGuardLimpInit();
    portAnimGuardShoulderHoldInit();
    portAnimGuardReloadInit();
    portAnimGuardDuckInit();
    portAnimGuardHeadTurnInit();
    portAnimGuardSmokeLeanInit();
    portAnimBondHeliJumpInit();
    portAnimBondHeliCabinInit();
    portAnimNatalyaHeliPilotInit();
    portAnimNatalyaHeliLookInit();
    portAnimAlecVentClimbInit();
    portAnimR65StairFallInit();
    portAnimR65RailFallInit();
    portAnimP3GlassJumpInit();
}

struct ModelAnimation *portAnimExtAnim(s32 id)
{
    init_all_deaths();
    switch (id) {
    case PORT_ANIMEXT_KNEE:
        return &port_anim_death_knee_collapse;
    case PORT_ANIMEXT_FACEPLANT:
        return &port_anim_death_knee_faceplant;
    case PORT_ANIMEXT_HEADSHOT_KNEES:
        return &port_anim_death_headshot_knees;
    case PORT_ANIMEXT_SLOWMO:
        return &port_anim_death_slowmo_theatrical;
    case PORT_ANIMEXT_SPIN_FLOP:
        return &port_anim_death_spin_flop;
    case PORT_ANIMEXT_TIMBER:
        return &port_anim_death_timber;
    case PORT_ANIMEXT_LEG_KICK:
        return &port_anim_death_leg_kick;
    case PORT_ANIMEXT_HAND_TO_HEART:
        return &port_anim_death_hand_to_heart;
    case PORT_ANIMEXT_SIT_DOWN:
        return &port_anim_death_sit_down;
    case PORT_ANIMEXT_ARM_SPINDOWN:
        return &port_anim_death_arm_spindown;
    case PORT_ANIMEXT_BACK_STUMBLE:
        return &port_anim_death_back_stumble;
    case PORT_ANIMEXT_GUT_FOLD:
        return &port_anim_death_gut_fold;
    case PORT_ANIMEXT_THROAT_CLUTCH:
        return &port_anim_death_throat_clutch;
    case PORT_ANIMEXT_SIT_SLIDE:
        return &port_anim_death_sit_slide;
    case PORT_ANIMEXT_EXPL_TUMBLE_BACK:
        return &port_anim_death_expl_tumble_back;
    case PORT_ANIMEXT_EXPL_SIDE_ROLL:
        return &port_anim_death_expl_side_roll;
    case PORT_ANIMEXT_EXPL_FWD_KNOCK:
        return &port_anim_death_expl_fwd_knock;
    case PORT_ANIMEXT_CHOKE_WILD:
        return &port_anim_death_choke_wild;
    case PORT_ANIMEXT_BOND_CLUTCH_KNEES:
        return &port_anim_death_bond_clutch_knees;
    case PORT_ANIMEXT_BOND_WALL_SLIDE:
        return &port_anim_death_bond_wall_slide;
    case PORT_ANIMEXT_BOND_SIDE_SPIN:
        return &port_anim_death_bond_side_spin;
    case PORT_ANIMEXT_GOLDEN_HEADSHOT:
        return &port_anim_death_golden_headshot;
    case PORT_ANIMEXT_NECK_SPIN_FACE:
        return &port_anim_death_neck_spin_face;
    case PORT_ANIMEXT_SHOULDER_THROW:
        return &port_anim_death_shoulder_throw;
    case PORT_ANIMEXT_KNEE_STRUGGLE:
        return &port_anim_death_knee_struggle;
    case PORT_ANIMEXT_STAGGER_STEPS:
        return &port_anim_death_stagger_steps;
    case PORT_ANIMEXT_DOUBLE_TAP:
        return &port_anim_death_double_tap;
    case PORT_ANIMEXT_GUARD_LOOKAROUND:
        return &port_anim_guard_look_around;
    case PORT_ANIMEXT_GUARD_STRETCH:
        return &port_anim_guard_stretch;
    case PORT_ANIMEXT_GUARD_CHECK_WATCH:
        return &port_anim_guard_check_watch;
    case PORT_ANIMEXT_GUARD_SCRATCH_BORED:
        return &port_anim_guard_scratch_bored;
    case PORT_ANIMEXT_GUARD_FLINCH_CHEST:
        return &port_anim_guard_flinch_chest;
    case PORT_ANIMEXT_GUARD_FLINCH_LEG:
        return &port_anim_guard_flinch_leg;
    case PORT_ANIMEXT_GUARD_WATER_WADE:
        return &port_anim_guard_wade;
    case PORT_ANIMEXT_GUARD_WATER_SWIM:
        return &port_anim_guard_swim_surface;
    case PORT_ANIMEXT_GUARD_WATER_CLIMB_OUT:
        return &port_anim_guard_climb_out;
    case PORT_ANIMEXT_GUARD_WATER_STRUGGLE:
        return &port_anim_guard_swim_struggle;
    case PORT_ANIMEXT_GUARD_WATER_DROWN_DEATH:
        return &port_anim_guard_death_drown;
    case PORT_ANIMEXT_GUARD_TAKEDOWN_NECK:
        return &port_anim_guard_takedown_neck;
    case PORT_ANIMEXT_GUARD_TAKEDOWN_CHOKE:
        return &port_anim_guard_takedown_choke;
    case PORT_ANIMEXT_GUARD_BODY_DRAGGED:
        return &port_anim_guard_body_dragged;
    case PORT_ANIMEXT_GUARD_DRAG_BODY:
        return &port_anim_guard_drag_body;
    case PORT_ANIMEXT_GUARD_FIND_BODY:
        return &port_anim_guard_find_body;
    case PORT_ANIMEXT_GUARD_SIT_IDLE:
        return &port_anim_guard_sit_idle;
    case PORT_ANIMEXT_GUARD_SIT_DOZE:
        return &port_anim_guard_sit_doze;
    case PORT_ANIMEXT_GUARD_SIT_WAKE_ALERT:
        return &port_anim_guard_sit_wake_alert;
    case PORT_ANIMEXT_GUARD_SIT_DOWN:
        return &port_anim_guard_sit_down;
    case PORT_ANIMEXT_GUARD_SIT_DOZE_WAKE:
        return &port_anim_guard_sit_doze_wake;
    case PORT_ANIMEXT_GUARD_SURRENDER_KNEEL:
        return &port_anim_guard_surrender_kneel;
    case PORT_ANIMEXT_GUARD_SURRENDER_KNEEL_LOOP:
        return &port_anim_guard_surrender_kneel_loop;
    case PORT_ANIMEXT_GUARD_DEATH_EXECUTED:
        return &port_anim_guard_death_executed;
    case PORT_ANIMEXT_GUARD_SURRENDER_RESCUE_RUN:
        return &port_anim_guard_surrender_rescue_run;
    case PORT_ANIMEXT_GUARD_BUNK_LIE:
        return &port_anim_guard_bunk_lie;
    case PORT_ANIMEXT_GUARD_BUNK_WAKE:
        return &port_anim_guard_bunk_wake;
    case PORT_ANIMEXT_GUARD_SMOKE_IDLE:
        return &port_anim_guard_smoke_idle;
    case PORT_ANIMEXT_GUARD_GRATE_REACT:
        return &port_anim_guard_grate_react;
    case PORT_ANIMEXT_BOND_B3_ROPE_LAND:
        return &port_anim_bond_b3_rope_land;
    case PORT_ANIMEXT_BOND_B3_GRATE_CROUCH:
        return &port_anim_bond_b3_grate_crouch;
    case PORT_ANIMEXT_BOND_B3_VENT_CRAWL:
        return &port_anim_bond_b3_vent_crawl;
    case PORT_ANIMEXT_GUARD_HEAVY_WALK:
        return &port_anim_guard_heavy_walk;
    case PORT_ANIMEXT_GUARD_WORKBENCH:
        return &port_anim_guard_workbench;
    case PORT_ANIMEXT_GUARD_LOCKER_OPEN:
        return &port_anim_guard_locker_open;
    case PORT_ANIMEXT_GUARD_LOCKER_RUMMAGE:
        return &port_anim_guard_locker_rummage;
    case PORT_ANIMEXT_GUARD_COLD_CORNER:
        return &port_anim_guard_cold_corner;
    case PORT_ANIMEXT_GUARD_MAPTABLE:
        return &port_anim_guard_maptable;
    case PORT_ANIMEXT_GUARD_BECKON:
        return &port_anim_guard_beckon;
    case PORT_ANIMEXT_GUARD_RADIO_EAR:
        return &port_anim_guard_radio_ear;
    case PORT_ANIMEXT_GUARD_LIGHTER_GIVE:
        return &port_anim_guard_lighter_give;
    case PORT_ANIMEXT_GUARD_LIGHTER_TAKE:
        return &port_anim_guard_lighter_take;
    case PORT_ANIMEXT_GUARD_AIM_UP:
        return &port_anim_guard_aim_up;
    case PORT_ANIMEXT_GUARD_FLASHLIGHT_UP:
        return &port_anim_guard_flashlight_up;
    case PORT_ANIMEXT_GUARD_LIMP:
        return &port_anim_guard_limp;
    case PORT_ANIMEXT_GUARD_SHOULDER_HOLD:
        return &port_anim_guard_shoulder_hold;
    case PORT_ANIMEXT_GUARD_RELOAD:
        return &port_anim_guard_reload;
    case PORT_ANIMEXT_GUARD_DUCK:
        return &port_anim_guard_duck;
    case PORT_ANIMEXT_GUARD_HEAD_TURN:
        return &port_anim_guard_head_turn;
    case PORT_ANIMEXT_GUARD_SMOKE_LEAN:
        return &port_anim_guard_smoke_lean;
    case PORT_ANIMEXT_BOND_HELI_JUMP:
        return &port_anim_bond_heli_jump;
    case PORT_ANIMEXT_BOND_HELI_CABIN:
        return &port_anim_bond_heli_cabin;
    case PORT_ANIMEXT_NATALYA_HELI_PILOT:
        return &port_anim_natalya_heli_pilot;
    case PORT_ANIMEXT_NATALYA_HELI_LOOK:
        return &port_anim_natalya_heli_look;
    case PORT_ANIMEXT_ALEC_VENT_CLIMB:
        return &port_anim_alec_vent_climb;
    case PORT_ANIMEXT_R65_STAIR_FALL:
        return &port_anim_r65_stair_fall;
    case PORT_ANIMEXT_R65_RAIL_FALL:
        return &port_anim_r65_rail_fall;
    case PORT_ANIMEXT_P3_GLASS_JUMP:
        return &port_anim_p3_glass_jump;
    default:
        return NULL;
    }
}

struct ModelAnimation *portAnimExtKneeAnim(void)
{
    return portAnimExtAnim(PORT_ANIMEXT_KNEE);
}

static s32 anim_thud(s32 id)
{
    switch (id) {
    case PORT_ANIMEXT_KNEE:
        return port_anim_death_knee_thudframe;
    case PORT_ANIMEXT_FACEPLANT:
        return port_anim_death_knee_faceplant_thudframe;
    case PORT_ANIMEXT_HEADSHOT_KNEES:
        return port_anim_death_headshot_knees_thudframe;
    case PORT_ANIMEXT_SLOWMO:
        return port_anim_death_slowmo_theatrical_thudframe;
    case PORT_ANIMEXT_SPIN_FLOP:
        return port_anim_death_spin_flop_thudframe;
    case PORT_ANIMEXT_TIMBER:
        return port_anim_death_timber_thudframe;
    case PORT_ANIMEXT_LEG_KICK:
        return port_anim_death_leg_kick_thudframe;
    case PORT_ANIMEXT_HAND_TO_HEART:
        return port_anim_death_hand_to_heart_thudframe;
    case PORT_ANIMEXT_SIT_DOWN:
        return port_anim_death_sit_down_thudframe;
    case PORT_ANIMEXT_ARM_SPINDOWN:
        return port_anim_death_arm_spindown_thudframe;
    case PORT_ANIMEXT_BACK_STUMBLE:
        return port_anim_death_back_stumble_thudframe;
    case PORT_ANIMEXT_GUT_FOLD:
        return port_anim_death_gut_fold_thudframe;
    case PORT_ANIMEXT_THROAT_CLUTCH:
        return port_anim_death_throat_clutch_thudframe;
    case PORT_ANIMEXT_SIT_SLIDE:
        return port_anim_death_sit_slide_thudframe;
    case PORT_ANIMEXT_EXPL_TUMBLE_BACK:
        return port_anim_death_expl_tumble_back_thudframe;
    case PORT_ANIMEXT_EXPL_SIDE_ROLL:
        return port_anim_death_expl_side_roll_thudframe;
    case PORT_ANIMEXT_EXPL_FWD_KNOCK:
        return port_anim_death_expl_fwd_knock_thudframe;
    case PORT_ANIMEXT_CHOKE_WILD:
        return port_anim_death_choke_wild_thudframe;
    case PORT_ANIMEXT_BOND_CLUTCH_KNEES:
        return port_anim_death_bond_clutch_knees_thudframe;
    case PORT_ANIMEXT_BOND_WALL_SLIDE:
        return port_anim_death_bond_wall_slide_thudframe;
    case PORT_ANIMEXT_BOND_SIDE_SPIN:
        return port_anim_death_bond_side_spin_thudframe;
    case PORT_ANIMEXT_GOLDEN_HEADSHOT:
        return port_anim_death_golden_headshot_thudframe;
    case PORT_ANIMEXT_NECK_SPIN_FACE:
        return port_anim_death_neck_spin_face_thudframe;
    case PORT_ANIMEXT_SHOULDER_THROW:
        return port_anim_death_shoulder_throw_thudframe;
    case PORT_ANIMEXT_KNEE_STRUGGLE:
        return port_anim_death_knee_struggle_thudframe;
    case PORT_ANIMEXT_STAGGER_STEPS:
        return port_anim_death_stagger_steps_thudframe;
    case PORT_ANIMEXT_DOUBLE_TAP:
        return port_anim_death_double_tap_thudframe;
    default:
        return -1;
    }
}

s32 portAnimExtIsArmHitpart(s32 hitpart)
{
    return hitpart == HIT_LEFT_HAND
        || hitpart == HIT_LEFT_ARM
        || hitpart == HIT_LEFT_SHOULDER
        || hitpart == HIT_RIGHT_HAND
        || hitpart == HIT_RIGHT_ARM
        || hitpart == HIT_RIGHT_SHOULDER;
}

/* Extras for a hit-part, in the order they are written onto the copy. */
#define PORT_ANIMEXT_MAX_EXTRAS 8

static s32 extras_for_hitpart(s32 hitpart, s32 *out)
{
    s32 n = 0;
    if (portAnimExtIsLegHitpart(hitpart)) {
        out[n++] = PORT_ANIMEXT_KNEE;
        out[n++] = PORT_ANIMEXT_FACEPLANT;
        out[n++] = PORT_ANIMEXT_LEG_KICK;
        out[n++] = PORT_ANIMEXT_SIT_DOWN;
        out[n++] = PORT_ANIMEXT_KNEE_STRUGGLE;
    } else if (hitpart == HIT_HEAD) {
        out[n++] = PORT_ANIMEXT_HEADSHOT_KNEES;
        out[n++] = PORT_ANIMEXT_SLOWMO;
        /* gun-death extra only; Control v16 c16Choke uses stock death_neck directly */
        out[n++] = PORT_ANIMEXT_THROAT_CLUTCH;
        out[n++] = PORT_ANIMEXT_NECK_SPIN_FACE;
    } else if (hitpart == HIT_CHEST) {
        out[n++] = PORT_ANIMEXT_SLOWMO;
        out[n++] = PORT_ANIMEXT_SPIN_FLOP;
        out[n++] = PORT_ANIMEXT_TIMBER;
        out[n++] = PORT_ANIMEXT_HAND_TO_HEART;
        out[n++] = PORT_ANIMEXT_GUT_FOLD;
        out[n++] = PORT_ANIMEXT_STAGGER_STEPS;
        out[n++] = PORT_ANIMEXT_DOUBLE_TAP;
    } else if (hitpart == HIT_PELVIS) {
        out[n++] = PORT_ANIMEXT_SPIN_FLOP;
        out[n++] = PORT_ANIMEXT_TIMBER;
        out[n++] = PORT_ANIMEXT_BACK_STUMBLE;
        out[n++] = PORT_ANIMEXT_SIT_SLIDE;
        out[n++] = PORT_ANIMEXT_DOUBLE_TAP;
    } else if (portAnimExtIsArmHitpart(hitpart)) {
        out[n++] = PORT_ANIMEXT_ARM_SPINDOWN;
        out[n++] = PORT_ANIMEXT_SHOULDER_THROW;
    }
    return n;
}

#define PORT_ANIMEXT_MAX_PATCH 20

struct PortAnimExtPatch {
    struct ChrHitReaction *table;
    s32 hitpart;
    struct StruckAnim *orig;
    s32 orig_count;
    struct StruckAnim *copy;
};

static struct PortAnimExtPatch s_patches[PORT_ANIMEXT_MAX_PATCH];
static s32 s_npatch;

static void copy_struck(struct StruckAnim *dst, const struct StruckAnim *src)
{
    dst->struck_anim = src->struck_anim;
    dst->flip = src->flip;
    dst->endframe = src->endframe;
    dst->speed = src->speed;
    dst->knockback = src->knockback;
    dst->thudframe1 = src->thudframe1;
    dst->thudframe2 = src->thudframe2;
}

static s32 right_side_part(s32 hitpart)
{
    return hitpart == HIT_RIGHT_FOOT
        || hitpart == HIT_RIGHT_LEG
        || hitpart == HIT_RIGHT_THIGH
        || hitpart == HIT_RIGHT_HAND
        || hitpart == HIT_RIGHT_ARM
        || hitpart == HIT_RIGHT_SHOULDER;
}

static s32 flip_for(s32 id, s32 hitpart)
{
    if (!right_side_part(hitpart))
        return 0;
    if (id == PORT_ANIMEXT_KNEE || id == PORT_ANIMEXT_FACEPLANT
        || id == PORT_ANIMEXT_LEG_KICK || id == PORT_ANIMEXT_SIT_DOWN
        || id == PORT_ANIMEXT_ARM_SPINDOWN
        || id == PORT_ANIMEXT_KNEE_STRUGGLE
        || id == PORT_ANIMEXT_SHOULDER_THROW)
        return 1;
    return 0;
}

static void fill_extra_entry(struct StruckAnim *dst, s32 id, s32 hitpart)
{
    dst->struck_anim = portAnimExtAnim(id);
    /* Mirror on the right-side leg/arm lists, matching stock left/right pairing. */
    dst->flip = flip_for(id, hitpart);
    dst->endframe = -1.0f;
    dst->speed = 0.5f;
    dst->knockback = 0;
    dst->thudframe1 = (f32)anim_thud(id);
    dst->thudframe2 = -1.0f;
}


static void restore_table(struct ChrHitReaction *table)
{
    s32 i, w;

    w = 0;
    for (i = 0; i < s_npatch; i++) {
        if (s_patches[i].table != table) {
            if (w != i)
                s_patches[w] = s_patches[i];
            w++;
            continue;
        }
        if (s_patches[i].orig != NULL) {
            /* Put the stock pointer and count back. The copy is ours. */
            s32 r;
            for (r = 0; table[r].hitpart != -1; r++) {
                if (table[r].hitpart == s_patches[i].hitpart) {
                    table[r].deathAnims = s_patches[i].orig;
                    table[r].deathAnimCount = s_patches[i].orig_count;
                    break;
                }
            }
        }
        if (s_patches[i].copy != NULL)
            free(s_patches[i].copy);
    }
    s_npatch = w;
}

static s32 table_is_patched(struct ChrHitReaction *table)
{
    s32 i;
    for (i = 0; i < s_npatch; i++) {
        if (s_patches[i].table == table)
            return 1;
    }
    return 0;
}

s32 portAnimExtPatchDeaths(struct ChrHitReaction *table, s32 apply)
{
    s32 i;

    if (table == NULL)
        return 0;

    if (!apply) {
        restore_table(table);
        return 0;
    }

    if (table_is_patched(table))
        return 1;

    for (i = 0; table[i].hitpart != -1; i++) {
        struct StruckAnim *orig;
        struct StruckAnim *copy;
        struct PortAnimExtPatch *slot;
        s32 extras[PORT_ANIMEXT_MAX_EXTRAS];
        s32 nextra, n, k;

        nextra = extras_for_hitpart(table[i].hitpart, extras);
        if (nextra <= 0)
            continue;
        orig = table[i].deathAnims;
        n = table[i].deathAnimCount;
        if (orig == NULL || n < 0)
            continue;
        /* stock + extras + terminator */
        copy = (struct StruckAnim *)malloc((size_t)(n + nextra + 1) * sizeof(struct StruckAnim));
        if (copy == NULL)
            continue;
        for (k = 0; k < n; k++)
            copy_struck(&copy[k], &orig[k]);
        for (k = 0; k < nextra; k++)
            fill_extra_entry(&copy[n + k], extras[k], table[i].hitpart);
        /* terminator: struck_anim == 0, as initResolveAnimTable expects */
        {
            struct StruckAnim term;
            unsigned char *p = (unsigned char *)&term;
            unsigned ti;
            for (ti = 0; ti < sizeof term; ti++)
                p[ti] = 0;
            term.speed = 0.5f;
            term.thudframe1 = -1.0f;
            term.thudframe2 = -1.0f;
            copy_struck(&copy[n + nextra], &term);
        }
        if (s_npatch >= PORT_ANIMEXT_MAX_PATCH) {
            free(copy);
            continue;
        }
        slot = &s_patches[s_npatch++];
        slot->table = table;
        slot->hitpart = table[i].hitpart;
        slot->orig = orig;
        slot->orig_count = n;
        slot->copy = copy;
        /* Swap the table pointer only; the stock array is not written. */
        table[i].deathAnims = copy;
        table[i].deathAnimCount = n + nextra;
    }
    return table_is_patched(table);
}

s32 portAnimExtPatchLegDeaths(struct ChrHitReaction *table, s32 apply)
{
    return portAnimExtPatchDeaths(table, apply);
}

s32 portAnimExtIsGuardAnim(s32 id)
{
    return id >= PORT_ANIMEXT_GUARD_FIRST
        && id < PORT_ANIMEXT_GUARD_FIRST + PORT_ANIMEXT_GUARD_COUNT;
}

f32 portAnimExtLockerDoorAngle(s32 id, f32 frame)
{
    s32 f0;
    f32 t;

    if (id == PORT_ANIMEXT_GUARD_LOCKER_RUMMAGE)
        return (f32)port_anim_guard_locker_open_door_cdeg[71] * 0.01f;
    if (id != PORT_ANIMEXT_GUARD_LOCKER_OPEN)
        return 0.0f;
    if (!(frame > 0.0f))
        return (f32)port_anim_guard_locker_open_door_cdeg[0] * 0.01f;
    if (frame >= 71.0f)
        return (f32)port_anim_guard_locker_open_door_cdeg[71] * 0.01f;
    f0 = (s32)frame;
    t = frame - (f32)f0;
    return ((f32)port_anim_guard_locker_open_door_cdeg[f0] * (1.0f - t)
        + (f32)port_anim_guard_locker_open_door_cdeg[f0 + 1] * t) * 0.01f;
}


s32 portAnimExtThermosAttach(s32 id, f32 frame, f32 *out_pos)
{
    const s32 n = 256;
    s32 f0, f1, k;
    f32 t;

    for (k = 0; k < 3; k++) {
        if (out_pos)
            out_pos[k] = 0.0f;
    }
    if (id != PORT_ANIMEXT_GUARD_SMOKE_LEAN)
        return 0;
    if (!(frame > -1.0e6f && frame < 1.0e6f))
        frame = 0.0f;
    if (frame < 0.0f || frame >= (f32)n) {
        s32 w = (s32)(frame / (f32)n);
        if (frame < 0.0f)
            w -= 1;
        frame -= (f32)(w * n);
        if (!(frame >= 0.0f) || frame >= (f32)n)
            frame = 0.0f;
    }
    f0 = (s32)frame;
    f1 = f0 + 1 < n ? f0 + 1 : 0;
    t = frame - (f32)f0;
    if (out_pos) {
        for (k = 0; k < 3; k++) {
            out_pos[k] = (f32)port_anim_guard_smoke_lean_thermos[f0][k] * (1.0f - t)
                + (f32)port_anim_guard_smoke_lean_thermos[f1][k] * t;
        }
    }
    return 1;
}

/* Per-anim loop flag (the stored ModelAnimation carries none: unk07 = 0).
 * 1 = the anim is a cycle: after its last frame play frame 0 again (the
 * last frame blends into f0, tested); 0 = one-shot, hold / hand over at the
 * end. Must match the "N loop" enum comments (test_loop_table.py). */
static const u8 s_anim_loop[PORT_ANIMEXT_ANIM_COUNT] = {
    [PORT_ANIMEXT_GUARD_BODY_DRAGGED] = 1,   /* 35 */
    [PORT_ANIMEXT_GUARD_DRAG_BODY] = 1,   /* 36 */
    [PORT_ANIMEXT_GUARD_WATER_WADE] = 1,   /* 38 */
    [PORT_ANIMEXT_GUARD_WATER_SWIM] = 1,   /* 39 */
    [PORT_ANIMEXT_GUARD_WATER_STRUGGLE] = 1,   /* 41 */
    [PORT_ANIMEXT_GUARD_SIT_IDLE] = 1,   /* 43 */
    [PORT_ANIMEXT_GUARD_SIT_DOZE] = 1,   /* 44 */
    [PORT_ANIMEXT_GUARD_SURRENDER_KNEEL_LOOP] = 1,   /* 49 */
    [PORT_ANIMEXT_GUARD_BUNK_LIE] = 1,   /* 52 */
    [PORT_ANIMEXT_GUARD_SMOKE_IDLE] = 1,   /* 54 */
    [PORT_ANIMEXT_BOND_B3_VENT_CRAWL] = 1,   /* 58 */
    [PORT_ANIMEXT_GUARD_HEAVY_WALK] = 1,   /* 59 */
    [PORT_ANIMEXT_GUARD_WORKBENCH] = 1,   /* 60 */
    [PORT_ANIMEXT_GUARD_LOCKER_RUMMAGE] = 1,   /* 62 */
    [PORT_ANIMEXT_GUARD_COLD_CORNER] = 1,   /* 63 */
    [PORT_ANIMEXT_GUARD_MAPTABLE] = 1,   /* 64 */
    [PORT_ANIMEXT_GUARD_AIM_UP] = 1,   /* 69 */
    [PORT_ANIMEXT_GUARD_FLASHLIGHT_UP] = 1,   /* 70 */
    [PORT_ANIMEXT_GUARD_LIMP] = 1,   /* 71 */
    [PORT_ANIMEXT_GUARD_SHOULDER_HOLD] = 1,   /* 72 */
    [PORT_ANIMEXT_GUARD_SMOKE_LEAN] = 1,   /* 76 */
    [PORT_ANIMEXT_NATALYA_HELI_PILOT] = 1,   /* 81 */
    [PORT_ANIMEXT_NATALYA_HELI_LOOK] = 1,   /* 82 */
};

s32 portAnimExtIsLoop(s32 id)
{
    if (id < 0 || id >= PORT_ANIMEXT_ANIM_COUNT)
        return 0;
    return s_anim_loop[id];
}

/* FLASHLIGHT_UP torch ray: chr local raw (+Z facing, +X his right,
 * floor y 0), lens origin xyz and beam direction xyz * 16384, per stored
 * frame (computed from the stored data as the game decodes it). */
s32 portAnimExtLightRay(s32 id, f32 frame, f32 *origin, f32 *dir)
{
    const s32 n = 163;
    s32 f0, f1, k;
    f32 t, len;

    for (k = 0; k < 3; k++) {
        if (origin)
            origin[k] = 0.0f;
        if (dir)
            dir[k] = 0.0f;
    }
    if (id != PORT_ANIMEXT_GUARD_FLASHLIGHT_UP)
        return 0;
    /* loop: wrap the frame into [0, n), the last frame blends into f0 */
    if (!(frame > -1.0e6f && frame < 1.0e6f))
        frame = 0.0f;                       /* NaN / absurd */
    if (frame < 0.0f || frame >= (f32)n) {
        s32 w = (s32)(frame / (f32)n);
        if (frame < 0.0f)
            w -= 1;
        frame -= (f32)(w * n);
        if (!(frame >= 0.0f) || frame >= (f32)n)
            frame = 0.0f;
    }
    f0 = (s32)frame;
    f1 = f0 + 1 < n ? f0 + 1 : 0;
    t = frame - (f32)f0;
    len = 0.0f;
    for (k = 0; k < 3; k++) {
        f32 o = (f32)port_anim_guard_flashlight_up_ray[f0][k] * (1.0f - t)
            + (f32)port_anim_guard_flashlight_up_ray[f1][k] * t;
        f32 d = (f32)port_anim_guard_flashlight_up_ray[f0][3 + k] * (1.0f - t)
            + (f32)port_anim_guard_flashlight_up_ray[f1][3 + k] * t;
        if (origin)
            origin[k] = o;
        if (dir)
            dir[k] = d;
        len += d * d;
    }
    /* neighbouring frames differ by < 2 deg, so |d|^2 is (16384^2)(1 - <1e-3):
     * one Newton step for 1/|d| is exact to < 1e-6 (no libm) */
    if (dir && len > 0.0f) {
        f32 u = len * (1.0f / (16384.0f * 16384.0f));
        f32 inv = (1.5f - 0.5f * u) * (1.0f / 16384.0f);
        for (k = 0; k < 3; k++)
            dir[k] *= inv;
    }
    return 1;
}

s32 portAnimExtGuardIndex(s32 id)
{
    if (!portAnimExtIsGuardAnim(id))
        return -1;
    if (!s_deaths_registered || !animext_live())
        return -1;
    return s_table_index[id];
}

static void register_death_anims(void)
{
    s32 i;
    s32 idx;
    if (s_deaths_registered)
        return;
    if (!portAnimExtInstall())
        return;
    for (i = 0; i < PORT_ANIMEXT_ANIM_COUNT; i++) {
        /* A reserved id (no data yet) keeps index -1 and does not stop the
         * ids after it from registering. */
        if (portAnimExtAnim(i) == NULL) {
            s_table_index[i] = -1;
            continue;
        }
        idx = portAnimExtAppend(portAnimExtAnim(i));
        if (idx < 0)
            return;
        s_table_index[i] = idx;
    }
    s_deaths_registered = 1;
}


#define PORT_ANIMEXT_NEW_EXPL 6

static struct explosion_death_animation *s_expl_copy;
static s32 s_expl_copy_n;
static s32 s_expl_active;

static s8 *s_group_copy[EXPLOSION_ANIMATION_TABLE_LEN];
static s32 s_group_copy_n[EXPLOSION_ANIMATION_TABLE_LEN];
static const s8 *s_group_orig[EXPLOSION_ANIMATION_TABLE_LEN];
static s32 s_group_orig_count[EXPLOSION_ANIMATION_TABLE_LEN];

static void copy_expl(struct explosion_death_animation *d,
                      const struct explosion_death_animation *s)
{
    d->anonymous_0 = s->anonymous_0;
    d->anonymous_1 = s->anonymous_1;
    d->anonymous_2 = s->anonymous_2;
    d->anonymous_3 = s->anonymous_3;
    d->anonymous_4 = s->anonymous_4;
    d->anonymous_5 = s->anonymous_5;
    d->anonymous_6 = s->anonymous_6;
}

static s32 stock_expl_count(void)
{
    s32 n = 0;
    /* Terminator is the first slot with anonymous_0 == 0. */
    while (D_8002E648[n].anonymous_0 != 0)
        n++;
    return n;
}

static s32 ram_anim_offset(const ModelAnimation *anim)
{
    if (anim == NULL || ptr_animation_table == NULL)
        return 0;
    return (s32)(uintptr_t)anim - (s32)(uintptr_t)&ptr_animation_table->data;
}

static void fill_expl_entry(struct explosion_death_animation *e,
                            s32 id, s32 flip)
{
    s32 thud = anim_thud(id);
    e->anonymous_0 = ram_anim_offset(portAnimExtAnim(id));
    e->anonymous_1 = flip;
    e->anonymous_2 = 0.5f;
    e->anonymous_3 = 0.0f;
    e->anonymous_4 = (f32)(thud > 8 ? thud / 2 : thud);
    e->anonymous_5 = (f32)thud;
    e->anonymous_6 = -1.0f;
}

/* New D_8002E648 indices: base+0/1 tumble, +2/3 side roll, +4/5 forward knock. */
static s32 extras_for_expl_group(s32 g, s32 base, s8 *out)
{
    s32 n = 0;
    switch (g) {
    case 0: /* forward */
        out[n++] = (s8)(base + 4);
        out[n++] = (s8)(base + 5);
        break;
    case 1: /* f_left */
        out[n++] = (s8)(base + 2);
        out[n++] = (s8)(base + 4);
        break;
    case 2: /* left */
        out[n++] = (s8)(base + 2);
        break;
    case 3: /* b_right */
        out[n++] = (s8)(base + 1);
        out[n++] = (s8)(base + 3);
        break;
    case 4: /* back */
        out[n++] = (s8)(base + 0);
        out[n++] = (s8)(base + 1);
        break;
    case 5: /* b_left */
        out[n++] = (s8)(base + 0);
        out[n++] = (s8)(base + 2);
        break;
    case 6: /* right */
        out[n++] = (s8)(base + 3);
        break;
    case 7: /* f_right */
        out[n++] = (s8)(base + 3);
        out[n++] = (s8)(base + 5);
        break;
    default:
        break;
    }
    return n;
}

/* chrlvExplosionDamage looks up an entry through this hook (MIDAS ANIM HOOK).
 * Off 007 / inactive copy: exact stock address. On 007: the heap copy, so
 * every field (+0/+4/+8/+0xC/+0x14) comes from the same extra or stock slot. */
struct explosion_death_animation *portAnimExplEntry(s32 idx)
{
    if (s_expl_active && s_expl_copy != NULL && idx >= 0 && idx < s_expl_copy_n)
        return &s_expl_copy[idx];
    return &D_8002E648[idx];
}

/* chrlvExplosionDamage reads group table/count through these (MIDAS ANIM HOOK).
 * Off 007 / inactive: the stock struct fields, bit-exact. On 007: the heap
 * copies. The stock explosion_animation_table is never written. */
const s8 *portAnimExplGroupTable(s32 i)
{
    if (i < 0 || i >= EXPLOSION_ANIMATION_TABLE_LEN)
        return explosion_animation_table[0].table;
    if (s_expl_active && s_group_copy[i] != NULL)
        return s_group_copy[i];
    return explosion_animation_table[i].table;
}

s32 portAnimExplGroupCount(s32 i)
{
    if (i < 0 || i >= EXPLOSION_ANIMATION_TABLE_LEN)
        return 0;
    if (s_expl_active && s_group_copy[i] != NULL)
        return s_group_copy_n[i];
    return explosion_animation_table[i].count;
}

static void free_expl_copies(void)
{
    s32 i;
    if (s_expl_copy != NULL) {
        free(s_expl_copy);
        s_expl_copy = NULL;
    }
    s_expl_copy_n = 0;
    for (i = 0; i < EXPLOSION_ANIMATION_TABLE_LEN; i++) {
        if (s_group_copy[i] != NULL) {
            free(s_group_copy[i]);
            s_group_copy[i] = NULL;
        }
        s_group_orig[i] = NULL;
        s_group_orig_count[i] = 0;
        s_group_copy_n[i] = 0;
    }
}

static void restore_explosions(void)
{
    /* The stock explosion_animation_table was never written. */
    free_expl_copies();
    s_expl_active = 0;
}

s32 portAnimExtPatchExplosions(s32 apply)
{
    s32 stock_n;
    s32 i;
    s8 extra[4];

    if (!apply) {
        if (s_expl_active)
            restore_explosions();
        return 0;
    }
    if (s_expl_active)
        return 1;
    if (ptr_animation_table == NULL)
        return 0;

    stock_n = stock_expl_count();
    if (stock_n <= 0 || stock_n + PORT_ANIMEXT_NEW_EXPL > 127)
        return 0;

    s_expl_copy = (struct explosion_death_animation *)malloc(
        (size_t)(stock_n + PORT_ANIMEXT_NEW_EXPL) * sizeof(*s_expl_copy));
    if (s_expl_copy == NULL)
        return 0;
    for (i = 0; i < stock_n; i++)
        copy_expl(&s_expl_copy[i], &D_8002E648[i]);
    fill_expl_entry(&s_expl_copy[stock_n + 0], PORT_ANIMEXT_EXPL_TUMBLE_BACK, 0);
    fill_expl_entry(&s_expl_copy[stock_n + 1], PORT_ANIMEXT_EXPL_TUMBLE_BACK, 1);
    fill_expl_entry(&s_expl_copy[stock_n + 2], PORT_ANIMEXT_EXPL_SIDE_ROLL, 0);
    fill_expl_entry(&s_expl_copy[stock_n + 3], PORT_ANIMEXT_EXPL_SIDE_ROLL, 1);
    fill_expl_entry(&s_expl_copy[stock_n + 4], PORT_ANIMEXT_EXPL_FWD_KNOCK, 0);
    fill_expl_entry(&s_expl_copy[stock_n + 5], PORT_ANIMEXT_EXPL_FWD_KNOCK, 1);
    s_expl_copy_n = stock_n + PORT_ANIMEXT_NEW_EXPL;

    for (i = 0; i < EXPLOSION_ANIMATION_TABLE_LEN; i++) {
        s32 nextra = extras_for_expl_group(i, stock_n, extra);
        s32 n = explosion_animation_table[i].count;
        s8 *orig = explosion_animation_table[i].table;
        s8 *copy;
        s32 k;
        if (orig == NULL || n < 0 || nextra <= 0) {
            s_group_orig[i] = orig;
            s_group_orig_count[i] = n;
            s_group_copy[i] = NULL;
            s_group_copy_n[i] = 0;
            continue;
        }
        copy = (s8 *)malloc((size_t)(n + nextra) * sizeof(s8));
        if (copy == NULL) {
            restore_explosions();
            return 0;
        }
        for (k = 0; k < n; k++)
            copy[k] = orig[k];
        for (k = 0; k < nextra; k++)
            copy[n + k] = extra[k];
        s_group_orig[i] = orig;
        s_group_orig_count[i] = n;
        s_group_copy[i] = copy;
        s_group_copy_n[i] = n + nextra;
    }
    s_expl_active = 1;
    return 1;
}


/* Authored second impact: the body hits the floor (knees land at frame 85, GM-13 physics re-time).
 * port_anim_death_choke_wild_thudframe is the detected body-hit (122). */
#define PORT_ANIM_CHOKE_WILD_THUD1 85
#define PORT_ANIM_CHOKE_WILD_THUD2 122
#define PORT_ANIM_STOCK_NECK_THUD1 87
#define PORT_ANIM_STOCK_NECK_THUD2 203

struct ModelAnimation *portAnimChokeDeathAnim(void)
{
    init_all_deaths();
    if (animext_live())
        return &port_anim_death_choke_wild;
    if (ptr_animation_table == NULL)
        return NULL;
    return (struct ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_death_neck];
}

f32 portAnimChokeDeathThud1(void)
{
    if (animext_live())
        return (f32)PORT_ANIM_CHOKE_WILD_THUD1;
    return (f32)PORT_ANIM_STOCK_NECK_THUD1;
}

f32 portAnimChokeDeathThud2(void)
{
    if (animext_live())
        return (f32)PORT_ANIM_CHOKE_WILD_THUD2;
    return (f32)PORT_ANIM_STOCK_NECK_THUD2;
}


/* Per-chr golden-headshot flag (no ChrRecord layout change). */
#define GOLDEN_SLOTS 32

static struct {
    ChrRecord *chr;
    s32 ticks;
} s_golden[GOLDEN_SLOTS];

static void golden_clear_all(void)
{
    s32 i;
    for (i = 0; i < GOLDEN_SLOTS; i++) {
        s_golden[i].chr = NULL;
        s_golden[i].ticks = 0;
    }
    portAnimGoldenS3Reset();
}

static s32 golden_find(ChrRecord *chr)
{
    s32 i;
    if (chr == NULL)
        return -1;
    for (i = 0; i < GOLDEN_SLOTS; i++) {
        if (s_golden[i].chr == chr)
            return i;
    }
    return -1;
}

static s32 golden_has(ChrRecord *chr)
{
    return golden_find(chr) >= 0;
}

s32 portAnimGoldenTicks(ChrRecord *chr)
{
    s32 i = golden_find(chr);
    if (i < 0)
        return 0;
    return s_golden[i].ticks;
}

static s32 golden_set(ChrRecord *chr)
{
    s32 i, free_i;
    if (chr == NULL)
        return -1;
    i = golden_find(chr);
    if (i >= 0) {
        s_golden[i].ticks = 0;
        return i;
    }
    free_i = -1;
    for (i = 0; i < GOLDEN_SLOTS; i++) {
        if (s_golden[i].chr == NULL) {
            free_i = i;
            break;
        }
    }
    if (free_i < 0) {
        /* Recycle the oldest. */
        free_i = 0;
        for (i = 1; i < GOLDEN_SLOTS; i++) {
            if (s_golden[i].ticks > s_golden[free_i].ticks)
                free_i = i;
        }
    }
    s_golden[free_i].chr = chr;
    s_golden[free_i].ticks = 0;
    return free_i;
}

/* v25: the group node of a joint (depth-first over the model tree). */
static ModelNode *golden_find_joint(Model *model, u16 jointid)
{
    ModelNode *n;
    s32 guard = 0;

    if (model == NULL || model->obj == NULL)
        return NULL;
    n = model->obj->RootNode;
    while (n != NULL && guard++ < 4096) {
        if ((n->Opcode & 0xFF) == MODELNODE_OPCODE_GROUP && n->Data != NULL
            && n->Data->Group.JointID == jointid)
            return n;
        if (n->Child != NULL) {
            n = n->Child;
            continue;
        }
        while (n != NULL && n->Next == NULL)
            n = n->Parent;
        if (n != NULL)
            n = n->Next;
    }
    return NULL;
}

/* Where the golden burst / pool come from: the head switch matrix; bodies
 * without a head switch (Natalya: Switches[4] = NULL) use the neck joint
 * (JointID 3) moved up its own Y axis (v25; before: prop + 0.84 height,
 * which is the ceiling for a falling body); no model: prop + 0.84 height. */
void portAnimGoldenNeckPos(ChrRecord *chr, coord3d *out)
{
    Model *model;
    ModelNode *node;
    Mtxf *mtx;

    out->x = 0.0f;
    out->y = 0.0f;
    out->z = 0.0f;
    if (chr == NULL)
        return;
    if (chr->prop != NULL) {
        out->x = chr->prop->pos.x;
        out->y = chr->prop->pos.y + (chr->chrheight > 0.0f ? chr->chrheight * 0.84f : 160.0f);
        out->z = chr->prop->pos.z;
    }
    model = chr->model;
    if (model == NULL || model->obj == NULL)
        return;
    node = NULL;
    if (model->obj->Switches != NULL && model->obj->numSwitches > 4)
        node = model->obj->Switches[4];
    if (node != NULL) {
        mtx = modelFindNodeMtx(model, node, 0);
        if (mtx != NULL) {
            out->x = mtx->m[3][0];
            out->y = mtx->m[3][1];
            out->z = mtx->m[3][2];
        }
        return;
    }
    node = golden_find_joint(model, 3);
    if (node == NULL)
        return;
    mtx = modelFindNodeMtx(model, node, 0);
    if (mtx == NULL)
        return;
    out->x = mtx->m[3][0] + 70.0f * mtx->m[1][0];
    out->y = mtx->m[3][1] + 70.0f * mtx->m[1][1];
    out->z = mtx->m[3][2] + 70.0f * mtx->m[1][2];
}


/* v25.1 (Rudi 17:10): the golden headshot is a clean cut - the head is
 * simply gone, no blood. The puffs, the blood stain on the body, the gibs,
 * the floor pool and the spurts (golden_spawn_fx) are no longer spawned;
 * the stump is drawn without blood (port_anim_golden_s3.c). */

static s32 golden_play_anim(ChrRecord *chr)
{
    ModelAnimation *anim;
    Model *model;

    if (chr == NULL)
        return 0;
    model = chr->model;
    anim = portAnimExtAnim(PORT_ANIMEXT_GOLDEN_HEADSHOT);
    if (model == NULL || anim == NULL)
        return 0;
    /* flag1 must be sampled before we overwrite actiontype, same as
     * triggered_on_shot_hit: merge only when it is 0. Always blend
     * (WithMerge, 16-frame merge window) like the stock death path. */
    {
        s32 flag1 = (chr->actiontype == ACT_ARGH)
            && (g_GlobalTimer == chr->act_argh.unk30);
        chrStopFiring(chr);
        chr->actiontype = ACT_DIE;
        chr->act_die.notifychrindex = 0;
        chr->act_die.thudframe1 = (f32)anim_thud(PORT_ANIMEXT_GOLDEN_HEADSHOT);
        chr->act_die.thudframe2 = -1.0f;
        chr->act_die.timeextra = 0.0f;
        chr->sleep = 0;
        modelSetAnimationWithMerge(model, anim, 0, 0.0f, 0.5f, 16.0f, flag1 == 0);
    }
    return 1;
}

void portAnimApplyBondDeath(struct ModelAnimation **anim, s32 *flip)
{
    s32 n;
    s32 pick;
    s32 extra;

    if (anim == NULL || flip == NULL)
        return;
    if (!animext_live())
        return;
    n = g_bondviewBondDeathAnimationsCount + 3;
    if (n <= 0)
        return;
    pick = (s32)((u32)randomGetNext() % (u32)n);
    if (pick < g_bondviewBondDeathAnimationsCount) {
        if (ptr_animation_table == NULL)
            return;
        *anim = (struct ModelAnimation *)((s32)g_bondviewBondDeathAnimations[pick]
            + (s32)&ptr_animation_table->data[0]);
        return;
    }
    extra = PORT_ANIMEXT_BOND_CLUTCH_KNEES + (pick - g_bondviewBondDeathAnimationsCount);
    if (portAnimExtAnim(extra) != NULL)
        *anim = portAnimExtAnim(extra);
}

s32 portAnimBondDeathContains(s32 cur)
{
    s32 i;
    struct ModelAnimation *a;

    if (!animext_live())
        return 0;
    for (i = 0; i < 3; i++) {
        a = portAnimExtAnim(PORT_ANIMEXT_BOND_CLUTCH_KNEES + i);
        if (a != NULL && cur == (s32)(intptr_t)a)
            return 1;
    }
    return 0;
}

void portAnimPickBondBodyDeath(s32 *anim, f32 *angle)
{
    s32 n;
    s32 pick;
    struct ModelAnimation *a;

    if (anim == NULL || angle == NULL)
        return;
    if (!animext_live()) {
        *anim = g_bondviewBondDeathAnimations[randomGetNext() % g_bondviewBondDeathAnimationsCount]
            + ((s32)ptr_animation_table);
        *angle = 0.5f;
        return;
    }
    n = g_bondviewBondDeathAnimationsCount + 3;
    pick = randomGetNext() % n;
    if (pick < g_bondviewBondDeathAnimationsCount) {
        *anim = g_bondviewBondDeathAnimations[pick] + ((s32)ptr_animation_table);
    } else {
        a = portAnimExtAnim(PORT_ANIMEXT_BOND_CLUTCH_KNEES
            + (pick - g_bondviewBondDeathAnimationsCount));
        *anim = (s32)(intptr_t)a;
    }
    *angle = 0.5f;
}

s32 portAnimGoldenIsActive(ChrRecord *chr)
{
    return golden_has(chr);
}

/* v25.2: the body's head is a separate head model (HEAD placeholder in
 * Switches[4], all guards); bodies with a built-in head (Natalya, Boris,
 * Trevelyan, ...) have none and keep their head. */
static s32 golden_has_head_model(ChrRecord *chr)
{
    ModelFileHeader *obj;
    ModelNode *node;

    if (chr == NULL || chr->model == NULL || chr->model->obj == NULL)
        return 0;
    obj = chr->model->obj;
    if (obj->Switches == NULL || obj->numSwitches <= 4 || obj->Switches[4] == NULL)
        return 0;
    node = obj->Switches[4];
    return (node->Opcode & 0xFF) == MODELNODE_OPCODE_HEAD;
}

/* v25.2: one log line per golden kill (only the golden weapons, only on the
 * killing shot: the caller runs this when damage >= maxdamage). */
static void golden_log(ChrRecord *chr, s32 weaponid, s32 hitpart, const char *result)
{
    fprintf(stderr, "ge: animext: golden kill chr %d weapon %d hitpart %d%s gate extras=%d diff=%d(007=%d) players=%d -> %s head %s\n",
            (s32)chr->chrnum, weaponid, hitpart, hitpart == HIT_HEAD ? " (head)" : "",
            g_PortAnimExtras ? 1 : 0, (s32)lvlGetSelectedDifficulty(), DIFFICULTY_007, (s32)getPlayerCount(), result,
            golden_has(chr) ? (golden_has_head_model(chr) ? "hidden (head model off)" : "kept (body has a built-in head)") : "kept");
}

s32 portAnimGoldenHeadshot(ChrRecord *chr, s32 weaponid, s32 hitpart)
{
    if (chr == NULL)
        return 0;
    if (weaponid != ITEM_GOLDENGUN && weaponid != ITEM_GOLDWPPK)
        return 0;
    if (!animext_live()) {
        golden_log(chr, weaponid, hitpart, "stock death (gate closed)");
        return 0;
    }
    if (hitpart != HIT_HEAD) {
        golden_log(chr, weaponid, hitpart, "stock death (not a head hit)");
        return 0;
    }
    /* MIDAS integration (v17.1): no anim / model -> 0, so the caller's stock
     * death runs (returning 1 here would skip every death branch) */
    if (!golden_play_anim(chr)) {
        golden_log(chr, weaponid, hitpart, "stock death (no model / anim)");
        return 0;
    }
    golden_set(chr);
    golden_log(chr, weaponid, hitpart, "anim death_golden_headshot");
    return 1;
}

/* v25.2: render hook (model.c, HEAD placeholder). The stock head switch
 * (headfile->Switches[1], used for peaked hats) only hides the hair, so the
 * v25.1 head-hide left the face on. A golden-killed chr renders its HEAD
 * placeholder without the head model. Render pass only: matrices, hit
 * tests and other chrs sharing the body are unaffected (the placeholder's
 * child is re-linked per chr on every render). */
s32 portAnimGoldenModelHeadless(Model *model)
{
    s32 i;

    if (model == NULL)
        return 0;
    for (i = 0; i < GOLDEN_SLOTS; i++) {
        if (s_golden[i].chr != NULL && s_golden[i].chr->model == model)
            return 1;
    }
    return 0;
}

/* MIDAS integration (v17.1): GE reuses ChrRecord slots (removed bodies,
 * spawned clones). A flagged slot whose chr is no longer dying/dead is a new
 * chr: drop the flag so it keeps its head. */
static void golden_drop_if_revived(ChrRecord *chr)
{
    s32 i = golden_find(chr);
    if (i >= 0 && chr->actiontype != ACT_DIE && chr->actiontype != ACT_DEAD) {
        s_golden[i].chr = NULL;
        s_golden[i].ticks = 0;
        /* Particles stay in the world; just drop the chr pointer so a reused
         * slot cannot drag or hide them. */
        portAnimGoldenS3DetachChr(chr);
    }
}

void portAnimChrTickDecap(ChrRecord *chr, s32 *headVisible)
{
    if (chr == NULL || headVisible == NULL)
        return;
    golden_drop_if_revived(chr);
    if (!golden_has(chr))
        return;
    *headVisible = 0;
}

void portAnimChrTick(ChrRecord *chr)
{
    s32 i;

    /* World-space gibs/pools tick once per game tick, even after the
     * corpse is off-screen or the slot is reused. */
    portAnimGoldenS3TickFrame();
    if (chr == NULL)
        return;
    golden_drop_if_revived(chr);
    i = golden_find(chr);
    if (i < 0)
        return;
    s_golden[i].ticks++;
}


void portAnimExtSync(void)
{
    init_all_deaths();
    golden_clear_all();
    if (animext_live()) {
        register_death_anims();
        portAnimExtPatchDeaths(g_HitReactionTable, 1);
        portAnimExtPatchExplosions(1);
    } else {
        portAnimExtPatchDeaths(g_HitReactionTable, 0);
        portAnimExtPatchExplosions(0);
    }
}

