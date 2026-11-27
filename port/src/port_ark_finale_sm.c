/* Facility Finale rebuild, phase 0.4: the phase state machine and the NPC /
 * slot manager. See port_ark_finale_sm.h. Runtime only. */
#include <stdio.h>
#include <string.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern int snprintf(char *str, size_t size, const char *format, ...);
extern char *getenv(const char *);
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/chr.h"
#include "game/chraction.h"
#include "game/player.h"
#include "port_ark_facend.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_bomb.h"
#include "port_ark_fin_hatch.h"
#include "port_ark_fin_p1.h"
#include "port_ark_fin_p2.h"
#include "port_ark_fin_p3.h"
#include "port_ark_fin_p4.h"
#include "port_ark_fin_gun.h"
#include "port_ark_fin_esc.h"
#include "port_ark_fin_squad.h"

extern s32 portArkLive(void);
extern s32 portArkFull(void);
extern s32 getPlayerCount(void);

#define FSM "ark: facend"

/* ------------------------------------------------------------------ phase table */
typedef struct FacendPhaseRow {
    FacendPhase id;
    const char *name;
    s32 package;          /* 0 = framework, 1..4 = FINALE_SPEC package */
    s32 built;            /* 0 = reserved: the machine will not enter it */
    s32 timeout;          /* ticks (60 Hz) before the fallback; 0 = none */
    FacendPhase fallback; /* where the timeout goes */
    void (*enter)(void);
    void (*tick)(s32 dt);
} FacendPhaseRow;

static void enterIdle(void);
static void enterHatch(void);
static void tickHatch(s32 dt);
static void enterLab(void)  { facend_p1_enter_lab(); }
static void tickLab(s32 dt) { facend_p1_tick_lab(dt); }
static void enterWait(void) { facend_p1_enter_wait(); }
static void tickWait(s32 dt){ facend_p1_tick_wait(dt); }
static void enterSeal(void) { facend_p2_enter_seal(); }
static void tickSeal(s32 dt){ facend_p2_tick_seal(dt); }
static void enterAmbush(void) { facend_p2_enter_ambush(); }
static void tickAmbush(s32 dt){ facend_p2_tick_ambush(dt); }
static void enterGlass(void)  { facend_p3_enter(); }
static void tickGlass(s32 dt) { facend_p3_tick(dt); }
static void enterBlast(void)  { facend_p4_enter_blast(); }
static void tickBlast(s32 dt) { facend_p4_tick_blast(dt); }
static void enterHostage(void)  { facend_p4_enter_hostage(); }
static void tickHostage(s32 dt) { facend_p4_tick_hostage(dt); }
static void enterDone(void)  { facend_p4_enter_done(); }
static void tickDone(s32 dt) { facend_p4_tick_done(dt); }

static const FacendPhaseRow kPhase[FACEND_PHASE_COUNT] = {
    { FACEND_PHASE_IDLE,               "IDLE",               0, 1, 0, FACEND_PHASE_IDLE, enterIdle,  NULL },
    { FACEND_PHASE_HATCH_APPROACH,     "HATCH_APPROACH",     1, 1, 0, FACEND_PHASE_IDLE, enterHatch, tickHatch },
    { FACEND_PHASE_ALEC_LAB_SCIENTIST, "ALEC_LAB_SCIENTIST", 1, 1, 45 * 60, FACEND_PHASE_WAIT_DECODER, enterLab, tickLab },
    { FACEND_PHASE_WAIT_DECODER,       "WAIT_DECODER",       1, 1, 0, FACEND_PHASE_IDLE, enterWait, tickWait },
    { FACEND_PHASE_SEAL_AND_SPRINT,    "SEAL_AND_SPRINT",    2, 1, 60 * 60, FACEND_PHASE_BALCONY_AMBUSH, enterSeal, tickSeal },
    { FACEND_PHASE_BALCONY_AMBUSH,     "BALCONY_AMBUSH",     2, 1, 150 * 60, FACEND_PHASE_GLASS_VOLLEY, enterAmbush, tickAmbush },   /* Alec in cover with the KF7 -> package 3 (safety: 150 s) */
    { FACEND_PHASE_GLASS_VOLLEY,       "GLASS_VOLLEY",       3, 1, 0, FACEND_PHASE_IDLE, enterGlass, tickGlass },   /* the jump, then the handoff to package 4 */
    { FACEND_PHASE_DOOR_BLAST_STORM,   "DOOR_BLAST_STORM",   4, 1, 0, FACEND_PHASE_IDLE, enterBlast, tickBlast },   /* its own storm fallback (FACEND_P4_STORM_TIMEOUT) */
    { FACEND_PHASE_HOSTAGE_FACILITY_X, "HOSTAGE_FACILITY_X", 4, 1, 90 * 60, FACEND_PHASE_DONE, enterHostage, tickHostage },   /* safety: 90 s */
    { FACEND_PHASE_DONE,               "DONE",               0, 1, 0, FACEND_PHASE_DONE, enterDone, tickDone },
};
/* the table must stay in enum order */
typedef char facend_phase_table_check[(FACEND_PHASE_COUNT == 10 && FACEND_PHASE_DONE == 9) ? 1 : -1];

/* ------------------------------------------------------------------ state (all of it cleared by facend_reset_all) */
typedef struct FacendRoleSlot {
    ChrRecord *chr;       /* the slot record */
    s16 chrnum;           /* chrnum when bound: a reused slot has another */
    s16 bound;
} FacendRoleSlot;

static struct {
    FacendPhase phase;
    s32 phaseT;           /* ticks in the phase */
    s32 absT;             /* ticks since reset */
    s32 hatchZone;        /* Bond stood in room 60 during HATCH_APPROACH */
    s32 lastRoom;
    FacendRoleSlot role[FACEND_ROLE_COUNT];
} F;
static s32 s_resets;      /* diagnostics only: survives on purpose */

/* ------------------------------------------------------------------ phase helpers */
const char *facend_phase_name(FacendPhase p)
{
    return (p >= 0 && p < FACEND_PHASE_COUNT) ? kPhase[p].name : "?";
}
FacendPhase facend_phase(void) { return F.phase; }
s32 facend_phase_ticks(void) { return F.phaseT; }
s32 facend_phase_built(FacendPhase p) { return p >= 0 && p < FACEND_PHASE_COUNT && kPhase[p].built; }
s32 facend_hatch_zone_reached(void) { return F.hatchZone; }
s32 facend_restart_count(void) { return s_resets; }

s32 facend_set_phase(FacendPhase to, const char *why)
{
    FacendPhase from = F.phase;
    if (to < 0 || to >= FACEND_PHASE_COUNT) { printf(FSM ": phase %s -> %d refused: out of range (%s)\n", facend_phase_name(from), (s32)to, why ? why : ""); return 0; }
    if (to == from) return 0;
    if (!kPhase[to].built) {
        printf(FSM ": phase %s -> %s refused: package %d not built yet, staying (%s)\n",
               facend_phase_name(from), kPhase[to].name, kPhase[to].package, why ? why : "");
        return 0;
    }
    printf(FSM ": phase %s -> %s (%s, %d ticks in %s)\n", facend_phase_name(from), kPhase[to].name, why ? why : "", F.phaseT, facend_phase_name(from));
    F.phase = to;
    F.phaseT = 0;
    if (kPhase[to].enter) kPhase[to].enter();
    return 1;
}

static void enterIdle(void) { F.hatchZone = 0; }
static void enterHatch(void)
{
    F.hatchZone = 0;
    F.lastRoom = -1;
    facend_p1_arm();   /* package 1: hatch drawn closed, Alec / scientist bound, room-60 guards cleared */
}
static s32 bondRoom(void)
{
    return (g_CurrentPlayer && g_CurrentPlayer->prop && g_CurrentPlayer->prop->stan) ? (s32)g_CurrentPlayer->prop->stan->room : -1;
}
/* package 1 hooks in here: the floor hatch opens when Bond reaches room 60. Until
 * the package is built the trigger is logged once and the phase holds. */
static void tickHatch(s32 dt)
{
    s32 r = bondRoom();
    if (r != F.lastRoom) {
        printf(FSM ": HATCH_APPROACH: Bond room %d -> %d (tick %d)\n", F.lastRoom, r, F.phaseT);
        F.lastRoom = r;
    }
    if (!F.hatchZone && r == FACEND_ROOM_HATCH) {
        F.hatchZone = 1;
        printf(FSM ": HATCH_APPROACH: hatch trigger zone reached (room %d, tick %d) - the vent opens\n", r, F.phaseT);
        facend_p1_hatch_trigger();
    }
    facend_p1_tick_hatch(dt);   /* the swing, Alec's climb; it moves on to ALEC_LAB_SCIENTIST once he is out */
}

void facend_arm_finale(const char *why)
{
    if (F.phase != FACEND_PHASE_IDLE) {
        /* a second ark_finale in the same level: start the flow over */
        printf(FSM ": %s: finale re-armed from %s\n", why ? why : "", facend_phase_name(F.phase));
        F.phase = FACEND_PHASE_IDLE; F.phaseT = 0; enterIdle();
        { s32 r; for (r = 0; r < FACEND_ROLE_COUNT; r++) if (F.role[r].bound) facend_role_release((FacendRole)r, "finale re-armed"); }
        facend_p1_reset();
        facend_p2_reset();
        facend_p3_reset();
        facend_p4_reset();
        facend_gun_reset();
        facend_esc_reset();
    }
    facend_set_phase(FACEND_PHASE_HATCH_APPROACH, why);
    facend_bomb_arm();   /* GM-19: the 6-minute bomb for the tank, the gate, the protections */
}

void facend_reset_all(const char *why)
{
    FacendPhase was = F.phase;
    s32 i, held = 0;
    for (i = 0; i < FACEND_ROLE_COUNT; i++) held += F.role[i].bound;
    memset(&F, 0, sizeof F);
    F.phase = FACEND_PHASE_IDLE;
    F.lastRoom = -1;
    portArkFacendReset();   /* the legacy v0.3.3 flow */
    facend_p1_reset();      /* package 1 (+ the hatch: closed, unarmed) */
    facend_p2_reset();      /* package 2 (the legacy p2 ownership went with portArkFacendReset) */
    facend_p3_reset();      /* package 3 (+ the persistent glass holes; the legacy p3 ownership went with portArkFacendReset) */
    facend_p4_reset();      /* package 4 (+ the exits' lock, the blown door slab) */
    facend_gun_reset();     /* Alec's weapon progression */
    facend_bomb_reset();    /* GM-19: the bomb event (marker, gate, plant, timer, lines) */
    facend_esc_reset();     /* GM-20: the cart, the conveyor panel, the belt ride, the runway pursuit, the clock */
    facend_squad_reset();   /* GM-26: the bottling-room squad's posts and replacements */
    s_resets++;
    printf(FSM ": reset all (%s): phase %s -> IDLE, %d role(s) released, reset #%d\n",
           why ? why : "", facend_phase_name(was), held, s_resets);
}

void facend_tick(s32 dt)
{
    const FacendPhaseRow *row;
    if (!portArkLive() || !portArkFull() || getPlayerCount() != 1) return;
    if (dt <= 0) return;
    F.absT += dt;
    F.phaseT += dt;
    row = &kPhase[F.phase];
    if (F.phase != FACEND_PHASE_IDLE) facend_p2_tick_any(dt);   /* the nearsighted room-65 guards, kills, falls */
    facend_p4_tick_any(dt);   /* exits, the slab, the belt clamps (no-op in IDLE) */
    if (F.phase != FACEND_PHASE_IDLE) facend_bomb_tick(dt);   /* GM-19: lines, the plant, the timer, the tank hit */
    if (F.phase != FACEND_PHASE_IDLE) facend_esc_tick(dt);    /* GM-20: the cart, the panel, the belt, the runway, the clock */
    if (F.phase != FACEND_PHASE_IDLE) facend_squad_tick(dt);  /* GM-26: the squad's posts, deaths and replacements from the back rooms */
    if (row->tick) row->tick(dt);
    else if (facend_hatch_armed()) facend_hatch_tick(dt);   /* the open lid stays drawn in later phases */
    row = &kPhase[F.phase];
    if (row->timeout > 0 && F.phaseT >= row->timeout) {
        printf(FSM ": phase %s timed out after %d ticks\n", row->name, F.phaseT);
        facend_set_phase(row->fallback, "timeout fallback");
    }
}

/* read-only (the console thread calls it): raw bindings, no liveness check */
static s32 peekNum(FacendRole r) { return F.role[r].bound ? (s32)(u16)F.role[r].chrnum : -1; }
static s32 peekCount(FacendRole first, FacendRole last) { s32 n = 0, r; for (r = (s32)first; r <= (s32)last; r++) n += F.role[r].bound; return n; }
s32 facend_state_text(char *buf, s32 cap)
{
    s32 n;
    if (!buf || cap <= 0) return 0;
    n = snprintf(buf, cap, "facend sm: phase %s (%d ticks), hatch zone %d, roles alec %d ouru %d sci %d r65 %d/%d glass %d storm %d, resets %d, hatch %d/%.2f",
                 facend_phase_name(F.phase), F.phaseT, F.hatchZone,
                 peekNum(FACEND_ROLE_ALEC), peekNum(FACEND_ROLE_OURUMOV), peekNum(FACEND_ROLE_SCIENTIST),
                 peekNum(FACEND_ROLE_R65_GUARD_A), peekNum(FACEND_ROLE_R65_GUARD_B),
                 peekCount(FACEND_ROLE_GLASS_0, FACEND_ROLE_GLASS_LAST), peekCount(FACEND_ROLE_STORM_0, FACEND_ROLE_STORM_LAST), s_resets,
                 facend_hatch_state(), (double)facend_hatch_open_frac());
    return n > 0 ? n : 0;
}
/* bindings held (validated) - for the restart check */
s32 facend_roles_held(void) { s32 n = 0, r; for (r = 0; r < FACEND_ROLE_COUNT; r++) n += F.role[r].bound; return n; }

/* ------------------------------------------------------------------ NPC / slot manager */
const char *facend_role_name(FacendRole r)
{
    static char b[4][16]; static s32 k;
    switch (r) {
    case FACEND_ROLE_ALEC: return "alec";
    case FACEND_ROLE_OURUMOV: return "ourumov";
    case FACEND_ROLE_SCIENTIST: return "scientist";
    case FACEND_ROLE_R65_GUARD_A: return "r65_a";
    case FACEND_ROLE_R65_GUARD_B: return "r65_b";
    default: break;
    }
    k = (k + 1) & 3;
    if (r >= FACEND_ROLE_GLASS_0 && r <= FACEND_ROLE_GLASS_LAST) snprintf(b[k], sizeof b[k], "glass_%d", (s32)(r - FACEND_ROLE_GLASS_0));
    else if (r >= FACEND_ROLE_STORM_0 && r <= FACEND_ROLE_STORM_LAST) snprintf(b[k], sizeof b[k], "storm_%d", (s32)(r - FACEND_ROLE_STORM_0));
    else snprintf(b[k], sizeof b[k], "role_%d", (s32)r);
    return b[k];
}

static s32 inSlots(const ChrRecord *c)
{
    return c && g_ChrSlots && g_NumChrSlots > 0 && c >= g_ChrSlots && c < g_ChrSlots + g_NumChrSlots;
}

s32 facend_chr_live(const ChrRecord *c)
{
    if (!inSlots(c) || !c->model || !c->prop) return 0;
    if (c->hidden & CHRHIDDEN_REMOVE) return 0;
    if (c->actiontype == ACT_DIE || c->actiontype == ACT_DEAD || c->actiontype == ACT_PREARGH) return 0;
    return !chrIsDead((ChrRecord *)c);
}

static s32 roleOk(FacendRole r) { return r >= 0 && r < FACEND_ROLE_COUNT; }

ChrRecord *facend_role_chr(FacendRole r)
{
    FacendRoleSlot *s;
    if (!roleOk(r)) return NULL;
    s = &F.role[r];
    if (!s->bound) return NULL;
    if (!inSlots(s->chr) || s->chr->chrnum != s->chrnum || !facend_chr_live(s->chr)) {
        printf(FSM ": slots: %s (chr 0x%x) %s - binding dropped\n", facend_role_name(r), (u32)(u16)s->chrnum,
               !inSlots(s->chr) ? "out of the slot table" : s->chr->chrnum != s->chrnum ? "slot reused by another chr" : "dead or removed");
        memset(s, 0, sizeof *s);
        return NULL;
    }
    return s->chr;
}

s32 facend_role_chrnum(FacendRole r)
{
    ChrRecord *c = facend_role_chr(r);
    return c ? (s32)c->chrnum : -1;
}

s32 facend_role_live_count(FacendRole first, FacendRole last)
{
    s32 n = 0, r;
    for (r = (s32)first; r <= (s32)last && r < (s32)FACEND_ROLE_COUNT; r++) if (facend_role_chr((FacendRole)r)) n++;
    return n;
}

static s32 heldByOther(const ChrRecord *c, FacendRole except)
{
    s32 r;
    for (r = 0; r < FACEND_ROLE_COUNT; r++) {
        if (r == (s32)except || !F.role[r].bound) continue;
        if (F.role[r].chr == c && facend_role_chr((FacendRole)r)) return r + 1;
    }
    return 0;
}

s32 facend_role_bind(FacendRole r, ChrRecord *c, const char *why)
{
    s32 o;
    if (!roleOk(r)) return 0;
    if (!facend_chr_live(c)) {
        printf(FSM ": slots: bind %s refused: chr %s not live (%s)\n", facend_role_name(r), c ? "record" : "NULL", why ? why : "");
        return 0;
    }
    if ((o = heldByOther(c, r))) {
        printf(FSM ": slots: bind %s refused: chr 0x%x already is %s (%s)\n", facend_role_name(r), (u32)(u16)c->chrnum, facend_role_name((FacendRole)(o - 1)), why ? why : "");
        return 0;
    }
    F.role[r].chr = c; F.role[r].chrnum = c->chrnum; F.role[r].bound = 1;
    printf(FSM ": slots: %s = chr 0x%x (slot %d, %s)\n", facend_role_name(r), (u32)(u16)c->chrnum, (s32)(c - g_ChrSlots), why ? why : "");
    return 1;
}

void facend_role_release(FacendRole r, const char *why)
{
    if (!roleOk(r) || !F.role[r].bound) return;
    printf(FSM ": slots: %s (chr 0x%x) released (%s)\n", facend_role_name(r), (u32)(u16)F.role[r].chrnum, why ? why : "");
    memset(&F.role[r], 0, sizeof F.role[r]);
}

s32 facend_slot_claimable(void)
{
    s32 i, r;
    if (!g_ChrSlots) return -1;
    for (i = 0; i < g_NumChrSlots; i++) {
        ChrRecord *c = &g_ChrSlots[i];
        s32 held = 0;
        if (c->model || c->prop) continue;   /* in use, a corpse included */
        for (r = 0; r < FACEND_ROLE_COUNT && !held; r++) held = F.role[r].bound && F.role[r].chr == c;
        if (held) continue;
        return i;
    }
    return -1;
}

s32 facend_chrnum_usable(s32 chrnum, FacendRole forRole)
{
    ChrRecord *c = chrFindByLiteralId(chrnum);
    return c && facend_chr_live(c) && !heldByOther(c, forRole);
}
