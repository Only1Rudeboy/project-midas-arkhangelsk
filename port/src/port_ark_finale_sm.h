/* Facility Finale rebuild (FINALE_SPEC.md, phase 0.4): the central phase state
 * machine and the central NPC / slot manager. Runtime hooks only; the ROM and
 * the stock setup are not modified.
 *
 * The film flow runs in four packages:
 *   package 1  HATCH_APPROACH -> ALEC_LAB_SCIENTIST -> WAIT_DECODER
 *   package 2  SEAL_AND_SPRINT -> BALCONY_AMBUSH (port_ark_fin_p2.c)
 *   package 3  GLASS_VOLLEY
 *   package 4  DOOR_BLAST_STORM -> HOSTAGE_FACILITY_X -> DONE
 * Every phase has a table row: its package, an entry action, a tick, a timeout
 * fallback and its exit. A phase whose package is not built yet is "reserved":
 * the machine refuses to enter it (logged) and stays where it is, so nothing
 * runs half-built. Transitions log "ark: facend: phase <from> -> <to> (<why>)".
 *
 * facend_reset_all() clears this module and the legacy v0.3.3 facend state
 * (portArkFacendReset). It is called from portArkRtReset, which runs on every
 * level load (mission start and every restart / retry).
 *
 * The legacy v0.3.3 flow (port_ark_facend.c, PORT_ARK_FE_* phases: seal at the
 * decoder door, gallery, glass) keeps running unchanged next to this machine
 * until the packages replace it piece by piece. */
#ifndef PORT_ARK_FINALE_SM_H
#define PORT_ARK_FINALE_SM_H

#include <ultra64.h>

struct ChrRecord;

typedef enum FacendPhase {
    FACEND_PHASE_IDLE = 0,
    FACEND_PHASE_HATCH_APPROACH,      /* P1: Bond in room 59/60, floor hatch in room 60 */
    FACEND_PHASE_ALEC_LAB_SCIENTIST,  /* P1: Alec out of the vent, door 61/62, the scientist */
    FACEND_PHASE_WAIT_DECODER,        /* P1: Alec waits at the decoder door 61/68 */
    FACEND_PHASE_SEAL_AND_SPRINT,     /* P2: door seals, alarm, Alec sprints the green path */
    FACEND_PHASE_BALCONY_AMBUSH,      /* P2: the two room-65 guards on the balcony */
    FACEND_PHASE_GLASS_VOLLEY,        /* P3: Ourumov's squad, panes 311/312, the jump */
    FACEND_PHASE_DOOR_BLAST_STORM,    /* P4: decoder door blown, the storm */
    FACEND_PHASE_HOSTAGE_FACILITY_X,  /* P4: Ourumov takes Alec, Facility X */
    FACEND_PHASE_DONE,
    FACEND_PHASE_COUNT
} FacendPhase;

/* Runtime room numbers: Facility plan room n is runtime room 136 + n (ARK_F_BASE). */
#define FACEND_ROOM(n)        (136 + (n))
#define FACEND_ROOM_SPAWN     FACEND_ROOM(59)
#define FACEND_ROOM_HATCH     FACEND_ROOM(60)

/* ark_finale spawn (auth units, the Facility placement of port_ark_setup.c:
 * auth = AX + FA * (stock - FSX), FY + FA * y, AZ + FA * (stock - FSZ)).
 * Stock spot: x 11097 (middle of room 59, x 10897..11298), y -32 (upper
 * floor), z -1987 (axis of portal 76, 59 <-> 60). Facing -X (yaw 90): west
 * through portal 76 into room 60, whose middle (stock 10673, -1987) is the
 * floor hatch. */
#define FACEND_SPAWN_STOCK_X  11097.0f
#define FACEND_SPAWN_STOCK_Y  (-32.0f)
#define FACEND_SPAWN_STOCK_Z  (-1987.0f)
#define FACEND_HATCH_STOCK_X  10673.0f
#define FACEND_HATCH_STOCK_Z  (-1987.0f)
#define FACEND_SPAWN_YAW      90.0f

/* ---- state machine ---- */
void        facend_reset_all(const char *why);
void        facend_tick(s32 dt);                 /* from portArkFacendTick's caller, every live tick */
FacendPhase facend_phase(void);
const char *facend_phase_name(FacendPhase p);
s32         facend_phase_ticks(void);            /* ticks spent in the current phase */
s32         facend_phase_built(FacendPhase p);   /* 1 if that phase's package is built */
/* Ask for a transition. Returns 1 if the phase changed. Refused (0, logged):
 * same phase, out of range, or a reserved phase. */
s32         facend_set_phase(FacendPhase to, const char *why);
/* ark_finale: arm package 1 (IDLE -> HATCH_APPROACH). */
void        facend_arm_finale(const char *why);
s32         facend_hatch_zone_reached(void);
/* GM-28 #11: the finale arms itself in normal play (rooms 59-61 after the Facility arrival) */
/* GM-28 #1 (Rudi t976u): Alec's cover in the bottling hall is at the FRONT tank row (beside the gap between the two
 * front tanks, facing the glass / the landing line below it, a clear line) - was the rear third against the wall */
#define FACEND_ALEC_COVER_X         2003.0f
#define FACEND_ALEC_COVER_Z         (-835.0f)
#define FACEND_AUTO_DOOR_R    50.0f              /* auth round the decoder door: the vent opens (normal play) */
s32         facend_auto_armed(void);
void        facend_hatch_trigger_now(const char *why);   /* normal play only: open the vent now */
void        facend_no_auto(const char *why);             /* ark_finale_door: no auto-arm this load */     /* 1 once Bond stood in room 60 during HATCH_APPROACH */
s32         facend_restart_count(void);          /* resets seen since program start (diagnostics) */
s32         facend_state_text(char *buf, s32 cap);   /* read-only, safe from the console thread */
s32         facend_roles_held(void);              /* role bindings currently held */

/* ---- NPC / slot manager ---- */
typedef enum FacendRole {
    FACEND_ROLE_ALEC = 0,
    FACEND_ROLE_OURUMOV,
    FACEND_ROLE_SCIENTIST,
    FACEND_ROLE_R65_GUARD_A,
    FACEND_ROLE_R65_GUARD_B,
    FACEND_ROLE_R65_GUARD1 = FACEND_ROLE_R65_GUARD_A,   /* package 2: the guard for the balcony stairs */
    FACEND_ROLE_R65_GUARD2 = FACEND_ROLE_R65_GUARD_B,   /* package 2: the guard at the railing */
    FACEND_ROLE_GLASS_0,              /* glass squad 0..11 */
    FACEND_ROLE_GLASS_LAST = FACEND_ROLE_GLASS_0 + 11,
    FACEND_ROLE_STORM_0,              /* storm reinforcements 0..7 */
    FACEND_ROLE_STORM_LAST = FACEND_ROLE_STORM_0 + 7,
    FACEND_ROLE_COUNT
} FacendRole;

const char *facend_role_name(FacendRole r);
/* A chr record that is safe to command: in a slot, model + prop present, not
 * dead / dying, not marked for removal. */
s32  facend_chr_live(const struct ChrRecord *c);
/* Bind a role to a live chr. Refused (0, logged) if the chr is not live, or
 * if it is already bound to another live role. */
s32  facend_role_bind(FacendRole r, struct ChrRecord *c, const char *why);
void facend_role_release(FacendRole r, const char *why);
/* The chr of a role, only if it is still the same chr (same slot, same chrnum)
 * and live. A dead or reused slot drops the binding (logged once) and gives NULL. */
struct ChrRecord *facend_role_chr(FacendRole r);
s32  facend_role_chrnum(FacendRole r);          /* -1 if none */
s32  facend_role_live_count(FacendRole first, FacendRole last);
/* A chr slot the finale may spawn into: empty (no model / prop) and not held by
 * a role. Corpses still in a slot are never handed out. Returns the slot index
 * or -1. */
s32  facend_slot_claimable(void);
/* 1 if chrnum names a live chr that no other role holds (for reusing an
 * existing level chr as a finale role). */
s32  facend_chrnum_usable(s32 chrnum, FacendRole forRole);

#endif
