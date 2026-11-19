/*
 * SurBunk native v4.2 (Rudi 19:52): the heli intro, every difficulty, single player.
 *
 * The level starts with a helicopter (the stock transport heli, model 283 - the Train escape one) coming in over the
 * trees and setting down on Surface's helipad (cinema part of the stock intro, our camera). In the swirl part Bond
 * slides the side hatch open and jumps out onto the snow (stock ANIM_surface_vent_jump on his third-person body).
 * The hatch is a panel drawn here (world quads, as the rappel rope). The pilot gets out and waits by the cockpit
 * (BODY_Helicopter_Pilot, a sleeping AI list, the smoke idle loop): Bond walks up to him and presses B (use) -> a top
 * line from the pilot and, once, a Sniper Rifle with rounds. The heli stays parked (solid, invincible), its rotor
 * spins down a few seconds after Bond has control.
 *
 * Nothing in the ROM is touched: the heli propdef, its pad and AI list are appended to the loaded setup copy
 * (as port_trainpatch.c does for the Train heli); the pilot is spawned at runtime (as the rappel guards).
 *
 * Hooks:
 *   port_s1b1.c portS1B1Setup (native)      portSurbunkIntroSetup     heli propdef / pad / ailist
 *   propobj.c aircraft tick                 portSurbunkHeliTick       the landing, the rotor
 *   bondview2.c intro cinema / swirl        portSurbunkIntroCam       the cameras
 *   bondview2.c swirl start / end           portSurbunkIntroBond(End) Bond's jump
 *   bondview_r.c spawn                      portSurbunkIntroSpawn     Bond's start at the hatch
 *   chrprop.c bond_interact_object          portSurbunkIntroUse       talk to the pilot
 *   port_surbunk.c portSurbunkFrame         portSurbunkIntroTick      the pilot
 *   bg.c world pass                         portSurbunkHatchDraw      the hatch panel
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
extern float powf(float, float);   /* IDO math.h: no float prototypes */
extern float fmaxf(float, float);
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "bondaicommands.h"
#include "game/bg.h"
#include "game/stan.h"
#include "game/chrai.h"
#include "game/chr.h"
#include "game/model.h"
#include "game/player.h"
#include "game/dyn.h"
#include "game/bondview.h"
#include "game/bondinv.h"
#include "game/gun.h"
#include "game/bgroomtrans.h"
#include "game/matrixmath.h"
#include "game/initanitable.h"
#include "port_animext.h"
#include "port_animloop.h"
#include "snd.h"
#include "game/explosion.h"
#include "gbi_extension.h"
#include "port_surbunk_helimesh.h"
#define HM_A(l) ((l) * 0.08333f * s_k / 1.5666667f)   /* hull-node local units -> authored */

/* explicit prototypes: an implicit (int) float function leaks an x87 register per call (see port_surbunk_rappel.c) */
extern float fabsf(float);
extern void *memset(void *, int, size_t);
extern void *memcpy(void *, const void *, size_t);
extern float atan2f(float, float);
extern float sinf(float);
extern float cosf(float);
extern float sqrtf(float);
extern s32 lvlGetCurrentStageToLoad(void);
extern f32 get_room_data_float2(void);
extern s32 getPlayerCount(void);
extern s32 g_ClockTimer;
extern f32 g_GlobalTimerDelta;
extern stagesetup g_CurrentSetup;
extern s32 portSurbunkNativeLive(void);
extern s32 portSurbunkPadIndex(s32 i, s32 bound);
extern s32 sizepropdef(PropDefHeaderRecord *pdef);
extern PropRecord *chrSpawnAtCoord(s32 bodynum, s32 headnum, coord3d *pos, StandTile *stan, f32 angle, AIListRecord *ailist, s32 spawnflags);
extern void chrStopFiring(ChrRecord *self);
extern s32 chrGetNumFree(void);
extern void hudmsgTopShow(char *text);
extern void give_cur_player_ammo(s32, s32);
extern void add_ammo_to_weapon(ITEM_IDS weapon, s32 ammo);
extern void chrobjCollisionRelated(ObjectRecord *obj);
extern struct ALBankAlt_s *g_musicSfxBufferPtr;
extern s32 sub_GAME_7F053894(coord3d *pos, f32 low, f32 high);
extern void portSndApplyPan(ALSoundState *st, coord3d *pos);
extern f32 bondviewGetPlayerYawRadians(void);

#define SB "surbunk intro"
#define SBI_AI_HELI 0x1F60          /* our heli's idle AI list id (not used by Surface / Bunker 1 / the merge) */
#define SBI_HELI_SCALE 470          /* v4.3: Huey class at Bond's scale (model 282 bbox at 300: 360 x 109 x 79 authored;
                                     * 1 m = ~44 authored (Bond's eye 70 over his feet) -> 12.8 m long, 2.8 m wide) */
#define SB_START_X (-4837.0f)       /* Surface's stock start (room 18, floor 0, looking +x) */
#define SB_START_Z (-11570.0f)
#define SBI_MODEL 282               /* PROP_HELICOPTER: the transport heli (283 = the Pirate) */
static char s_padName[] = "p_sbn_heli";
static u8 kHeliAi[] = { label(0x06) ai_sleep goto_first(0x06) ai_list_end };
static u8 kPilotAi[] = { label(0x00) ai_sleep goto_first(0x00) ai_list_end };

/* tunables (authored units): helipad centre, heli yaw (nose direction, rad), hatch side +1 right / -1 left */
static f32 s_hx = -10.0f, s_hz = 891.0f, s_hyaw = 2.0071287f;   /* 115 deg: nose +x/-z, tail away from the west path */
static f32 s_doorSide = -1.0f, s_doorFwd = 45.0f, s_doorOut = 74.0f, s_doorH = 18.0f, s_k = 1.0f, s_scale = SBI_HELI_SCALE;

static struct
{
    s32 on;                         /* the heli was added this load */
    s32 pad;                        /* its pad */
    struct AircraftRecord *air;
    void *airProp;                  /* v4.3.1: its prop (Natalya's stan) */
    f32 padY, y0;                   /* pad floor, the model's height over the pad */
    Mtxf base;
    s32 init;
    f32 t;                          /* intro clock (ticks): 0 = cinema start */
    s32 landed;                     /* 1 = on the pad */
    f32 fpT;                        /* ticks since Bond has control */
    f32 spin;
    f32 hatch;                      /* 0 closed .. 1 open */
    s32 swirl;                      /* Bond's jump set on the body */
    coord3d spawnPos; StandTile *spawnStan;
    ChrRecord *pilot; s32 pilotNum, pilotTries, pilotRetry;
    ChrRecord *dbl; s32 dblNum, dblTries, dblRetry, dblSet; f32 jt0;
    s32 talked, gave, talkT, stripped;
    f32 from[2], to[2];             /* the jump: off the deck (authored xz) to Bond's stock start */
    f32 seq, doneT;                 /* swirl clock; ticks since Bond stands */
    s32 landSwap, ownAnim, cabin; f32 p0[2]; s32 natSet, natLooked; f32 natY0, natG0;
    ALSoundState *snd;              /* v4.3: our rotor loop (the stock one only plays with controls unlocked) */
} I;
s32 g_PortSbIntro[4];
f32 g_PortSbHeli[3];                /* box test: heli centre x, z (authored), yaw (rad) */               /* box test: [0] heli on, [1] landed, [2] pilot chr number+1, [3] rifle given */

static f32 sm(f32 a, f32 b, f32 x) { f32 u = (x - a) / (b - a); if (u <= 0) return 0; if (u >= 1) return 1; return u * u * (3.0f - 2.0f * u); }
static f32 envf(const char *k, f32 d) { const char *e = getenv(k); return e ? (f32)atof(e) : d; }
static s32 s_hdCalls, s_hdDrawn;   /* hatch draw diagnostics */
s32 portSurbunkIntroOn(void) { return I.on && portSurbunkNativeLive() && lvlGetCurrentStageToLoad() == LEVELID_SURFACE && getPlayerCount() == 1; }

/* heli frame: forward f, right r (authored, xz) */
static void heliAxes(f32 f[2], f32 r[2]) { f[0] = sinf(s_hyaw); f[1] = cosf(s_hyaw); r[0] = -f[1]; r[1] = f[0]; }
static void heliPoint(f32 fwd, f32 right, f32 *x, f32 *z) { f32 f[2], r[2]; heliAxes(f, r); *x = s_hx + f[0] * fwd + r[0] * right; *z = s_hz + f[1] * fwd + r[1] * right; }

/* ------------------------------------------------------------------ setup */
void portSurbunkIntroSetup(void)
{
    static AIListRecord s_ai[1024];
    static PadRecord s_pads[4096];
    static u32 s_pd[0x10000];
    u32 *pd = (u32 *)g_CurrentSetup.propDefs, words = 0, *dw;
    s32 nrec = 0, na, np, endw;
    f32 sc = get_room_data_float2(), fy = 0.0f;
    coord3d q;
    StandTile *t;
    memset(&I, 0, sizeof I);
    memset(g_PortSbIntro, 0, sizeof g_PortSbIntro);
    if (getenv("GE_SBINTRO") && getenv("GE_SBINTRO")[0] == '0') { printf(SB ": off (GE_SBINTRO=0)\n"); return; }
    if (getPlayerCount() != 1) return;
    /* v4.3 (Rudi 22:12/22:16): the heli sets down beside Surface's stock start at true scale; its cabin door faces
     * the start, GE_SBJUMP_DIST from it, so Bond jumps out and lands on his own start spot */
    s_scale = envf("GE_SBHELI_SCALE", (f32)SBI_HELI_SCALE); s_k = s_scale / 300.0f;
    s_hyaw = envf("GE_SBHELI_YAW", 90.0f) / 57.29578f;   /* v4.3.2: 90 (was 115: the nose stood over the rising snow bank, survey: 90 keeps every hull point 0.5 m clear over flat floor) */
    s_doorSide = envf("GE_SBHELI_DOORSIDE", -1.0f); s_doorFwd = envf("GE_SBHELI_DOORFWD", 56.0f * s_k);   /* the middle of the cabin opening (model: local z 550..1550) */
    s_doorOut = envf("GE_SBHELI_DOOROUT", 74.0f * s_k); s_doorH = envf("GE_SBHELI_DOORH", 24.0f * s_k);   /* the cabin sill (model: local y -350) */
    if (envf("GE_SBHELI_NEW", 1.0f) != 0.0f)
    {   /* v4.3.1: our own mesh (local units, 528 per metre; 1 local = HM_A authored at scale 470) */
        s_doorFwd = envf("GE_SBHELI_DOORFWD", HM_A((HM_DOOR_Z0 + HM_DOOR_Z1) * 0.5f));
        s_doorOut = envf("GE_SBHELI_DOOROUT", HM_A(HM_DOOR_X) * 2.0f);
        s_doorH = envf("GE_SBHELI_DOORH", HM_A(HM_FLOOR_Y - HM_GROUND_Y));
    }
    {
        f32 f[2], r[2], j = envf("GE_SBJUMP_DIST", 85.0f), nx, nz, dx, dz;
        heliAxes(f, r);
        nx = r[0] * s_doorSide; nz = r[1] * s_doorSide;          /* the door's outward normal */
        dx = SB_START_X - nx * j; dz = SB_START_Z - nz * j;      /* the door point */
        s_hx = dx - f[0] * s_doorFwd - nx * s_doorOut * 0.5f;
        s_hz = dz - f[1] * s_doorFwd - nz * s_doorOut * 0.5f;
    }
    s_hx = envf("GE_SBHELI_X", s_hx); s_hz = envf("GE_SBHELI_Z", s_hz);
    if (!pd || !g_CurrentSetup.pads || !g_CurrentSetup.ailists) { printf(SB ": setup tables missing\n"); return; }
    {   /* the helipad pad of the merged setup (Bunker pad 99 E-mapped onto it): log only */
        s32 hp = portSurbunkPadIndex(99, 0);
        if (hp >= 0 && hp < 4000) printf(SB ": helipad pad %d at %.1f %.1f %.1f\n", hp, g_CurrentSetup.pads[hp].pos.x / sc, g_CurrentSetup.pads[hp].pos.y / sc, g_CurrentSetup.pads[hp].pos.z / sc);
    }
    for (;;)
    {
        PropDefHeaderRecord *h = (PropDefHeaderRecord *)(pd + words);
        s32 sz;
        if (h->type == PROPDEF_END) break;
        sz = sizepropdef(h);
        if (sz <= 0 || words + sz > 0xF000) { printf(SB ": propdef walk failed\n"); return; }
        words += sz; nrec++;
    }
    endw = sizepropdef((PropDefHeaderRecord *)(pd + words));
    if (endw <= 0 || endw > 8) endw = 1;
    for (na = 0; g_CurrentSetup.ailists[na].ailist != NULL; na++)
        if (g_CurrentSetup.ailists[na].ID == SBI_AI_HELI) { printf(SB ": ailist id 0x%x taken\n", SBI_AI_HELI); return; }
    for (np = 0; np < 4000 && g_CurrentSetup.pads[np].plink != NULL; np++) {}
    if (na + 2 > 1024 || np + 2 > 4096 || np >= 4000 || words + 45 + endw > 0x10000) { printf(SB ": no room (ai %d pads %d words %u)\n", na, np, words); return; }
    if (getenv("GE_SBPROBE"))
    {   /* layout probe around a point: floor grid (100 steps) and the pads near it */
        f32 cx = envf("GE_SBPROBE_X", -4837.0f), cz = envf("GE_SBPROBE_Z", -11570.0f);
        for (s32 iz = -10; iz <= 10; iz++)
        {
            char line[400]; s32 n = 0;
            for (s32 ix = -10; ix <= 10; ix++)
            {
                f32 py = 0.0f; StandTile *pt;
                coord3d pq = { .x = (cx + ix * 100.0f) * sc, .y = 300.0f * sc, .z = (cz + iz * 100.0f) * sc };
                pt = stanFindTileBelowPos(&pq, NULL, &py);
                n += snprintf(line + n, sizeof line - n, pt ? " %3d/%-2d" : "   .   ", pt ? (s32)(py / sc) : 0, pt ? (s32)pt->room : 0);
            }
            printf(SB ": probe z %+5d:%s\n", iz * 100, line);
        }
        for (s32 i = 0; i < np; i++)
        {
            f32 ddx = g_CurrentSetup.pads[i].pos.x / sc - cx, ddz = g_CurrentSetup.pads[i].pos.z / sc - cz;
            if (ddx * ddx + ddz * ddz < 1500.0f * 1500.0f) printf(SB ": probe pad %d at %+.0f %+.0f (y %.0f)\n", i, ddx, ddz, g_CurrentSetup.pads[i].pos.y / sc);
        }
    }
    q.x = s_hx * sc; q.y = 200.0f * sc; q.z = s_hz * sc;
    t = stanFindTileBelowPos(&q, NULL, &fy);
    if (!t) { printf(SB ": no floor under the helipad centre (%.0f %.0f)\n", s_hx, s_hz); return; }
    memcpy(s_ai, g_CurrentSetup.ailists, na * sizeof(AIListRecord));
    s_ai[na].ailist = (AIRecord *)kHeliAi; s_ai[na].ID = SBI_AI_HELI;
    s_ai[na + 1].ailist = NULL; s_ai[na + 1].ID = 0;
    g_CurrentSetup.ailists = s_ai;
    memcpy(s_pads, g_CurrentSetup.pads, np * sizeof(PadRecord));
    s_pads[np + 1] = g_CurrentSetup.pads[np];   /* the terminator */
    {
        PadRecord *p = &s_pads[np];
        f32 f[2], r[2];
        heliAxes(f, r);
        p->plink = s_padName;
        p->pos.x = s_hx * sc; p->pos.y = fy; p->pos.z = s_hz * sc;
        p->up.x = 0; p->up.y = 1; p->up.z = 0;
        p->look.x = f[0]; p->look.y = 0; p->look.z = f[1];
        p->stan = t;
    }
    g_CurrentSetup.pads = s_pads;
    memcpy(s_pd, pd, words * 4);
    dw = s_pd + words;
    memset(dw, 0, 45 * 4);
    dw[0] = _mkword((s32)s_scale, _mkshort(0, PROPDEF_AIRCRAFT));
    dw[1] = _mkword((s32)envf("GE_SBHELI_MODEL", SBI_MODEL), np);
    dw[2] = 0x00020000 | 0x00000100;   /* invincible, collision block (hull) */
    dw[3] = 0x00004000;
    dw[29] = 1000u << 16;
    dw[32] = SBI_AI_HELI;
    I.air = (struct AircraftRecord *)dw;
    memcpy(dw + 45, pd + words, endw * 4);
    g_CurrentSetup.propDefs = (PropDefHeaderRecord *)s_pd;
    I.pad = np; I.padY = fy; I.on = 1;
    g_PortSbHeli[0] = s_hx; g_PortSbHeli[1] = s_hz; g_PortSbHeli[2] = s_hyaw;
    g_PortSbIntro[0] = 1;
    printf(SB ": heli added (propdef %d, pad %d at %.0f %.1f %.0f room %d, yaw %.0f deg, scale %.0f, ailists %d+1); stock start %.0f %.0f\n", nrec, np, s_hx, fy / sc, s_hz, (s32)t->room, s_hyaw * 57.29578f, s_scale, na, SB_START_X, SB_START_Z);
}

/* ------------------------------------------------------------------ the heli */
#define T_LAND 330.0f       /* ticks after the cinema start: on the pad (5.5 s: the sound design's touchdown) */
/* v4.3.1 flight path (authored offsets from the pad; yaw offset from the final heading, rad; pitch + = nose down,
 * roll + = right bank). One smooth curve, no phase seams:
 *   u 0 .. 0.72  in from behind and from the door side over the trees, a descending left-hand curve; the nose follows
 *                the flight direction (yaw), banked into the turn, nose down while fast;
 *   u 0.50..0.80 deceleration flare: nose up, the speed bleeds off to zero at u 0.72;
 *   u 0.72..0.985 hover ~2.3 m over the pad with rotor-wash sway (bob, slow drift, roll, yaw), then settles;
 *   u 0.985..1   touchdown: the skids give a few centimetres and come back. */
static f32 s_poseYaw, s_clk;   /* s_clk: ticks since the cinema start (never stops; beat timing log) */
              /* last yaw offset (rad), for the cameras and the cockpit chr */
static void heliPose(f32 t, f32 *dx, f32 *dy, f32 *dz, f32 *pitch, f32 *roll, f32 *yaw)
{
    f32 f[2], r[2], u = t / T_LAND, v, rem, D, S, H0, Hh, back, side, h, hov, fs, ls, w, dyaw, k;
    heliAxes(f, r);
    if (u > 1) u = 1;
    if (u < 0) u = 0;
    D = envf("GE_SBFLY_D", 3000.0f); S = envf("GE_SBFLY_S", 760.0f); H0 = envf("GE_SBFLY_H", 880.0f); Hh = envf("GE_SBFLY_HOVER", 100.0f);
    v = u / 0.72f; if (v > 1) v = 1;
    rem = 1.0f - v;
    back = D * rem * rem;                               /* constant deceleration to the hover */
    side = S * rem * rem * rem;                   /* on the door side, closing in faster than the distance */
    hov = sm(0.55f, 0.80f, u) * (1.0f - sm(0.93f, 1.0f, u));   /* how much it hovers (sway weight) */
    h = H0 * powf(rem, 1.8f) + Hh * (1.0f - sm(0.84f, 0.985f, u));
    h += 3.0f * sinf(t * 0.085f) * hov;                 /* rotor-wash bob */
    side += 7.0f * sinf(t * 0.047f) * hov;              /* slow drift */
    if (u > 0.985f) h -= 2.2f * sinf(3.14159265f * (u - 0.985f) / 0.015f);   /* skids give */
    /* heading: along the flight path while fast, the final heading at the hover */
    fs = 2.0f * D * rem; ls = 3.0f * S * rem * rem;   /* forward and sideways (away from the door side) speed */
    w = atan2f(ls, fs > 1e-3f ? fs : 1e-3f);           /* angle of the flight path to the final heading (rad) */
    /* the side is on the door side (s_doorSide * r); moving away from it is towards -s_doorSide * r: positive yaw turns
     * the nose towards -r (left) */
    *yaw = w * s_doorSide + 0.02f * sinf(t * 0.031f) * hov;
    /* bank: proportional to the turn rate x speed (the path turns back towards the final heading) */
    dyaw = 0.0f;
    if (v < 1.0f)
    {
        f32 du = 0.01f, v2 = (u + du) / 0.72f, rem2, w2;
        if (v2 > 1) v2 = 1;
        rem2 = 1.0f - v2;
        w2 = atan2f(3.0f * S * rem2 * rem2, fmaxf(2.0f * D * rem2, 1e-3f));
        dyaw = (w2 - w) / du * s_doorSide;             /* rad per u */
    }
    k = envf("GE_SBFLY_BANK", 0.55f);
    *roll = -k * dyaw * (fs / (2.0f * D)) * 1.6f + 0.028f * sinf(t * 0.047f + 0.6f) * hov;
    if (*roll > 0.35f) *roll = 0.35f;
    if (*roll < -0.35f) *roll = -0.35f;
    *pitch = 0.15f * rem * rem * (1.0f - sm(0.40f, 0.62f, u) * 0.6f)
           - 0.17f * sm(0.48f, 0.66f, u) * (1.0f - sm(0.70f, 0.86f, u))
           + 0.012f * sinf(t * 0.06f) * hov;
    *dx = -f[0] * back + r[0] * side * s_doorSide;
    *dz = -f[1] * back + r[1] * side * s_doorSide;
    *dy = h;
}
/* v4.3: model 282 at runtime (its file in memory, not the ROM): the hull's 1003 vertices of the built-in cockpit pilot
 * figure (local box x 100..280, y -490..100, z 1925..2190; no hull triangle shares them) become a dark card in the cabin's
 * centre plane (x 0) behind the two open side doors (local z 560..1540, y -360..160). The cockpit is then empty (the
 * pilot stands outside) and the cabin reads as a dark interior instead of a window onto the snow behind. Each vertex
 * goes to one of the card's 4 corners, so every former pilot triangle is degenerate or half of the card. */
extern void portPartCacheVerticesFreed(const void *vtx);
static void cardVerts(Vertex *vv, s32 n)
{
    s32 moved = 0;
    for (s32 i = 0; i < n; i++)
    {
        Vertex *v = &vv[i];
        if (v->coord.x < 100 || v->coord.x > 280 || v->coord.y < -490 || v->coord.y > 100 || v->coord.z < 1925 || v->coord.z > 2190) continue;
        v->coord.x = 0; v->coord.y = -300; v->coord.z = 1000;   /* one point inside the cabin wall: all its triangles vanish */
        v->r = 16; v->g = 18; v->b = 12; v->a = 255;
        moved++;
    }
    portPartCacheVerticesFreed(vv);
    printf(SB ": heli model: %d cockpit pilot vertices folded away\n", moved);
}
/* v4.3: extra geometry drawn with the heli's own node matrices (model.c modelRenderNodeDl hook, after a node's opaque
 * list), so it depth-sorts with the hull and turns with the rotor nodes:
 *   hull node (1624 vertices): a dark cabin wall in the centre plane (x 0) behind the two open side doors (the doors are
 *     holes at local z 550..1550, y -350..150 on both sides; without it the snow behind shows through as a light rect);
 *   main rotor node (30 vertices: mast + translucent blur disc, no blades): two blades + hub (local units, 1 = 1.9 mm:
 *     radius 3500 = 6.7 m, chord 280 = 0.53 m as on the UH-1);
 *   tail rotor: two blades built in the hull space on the fin hub (the tail node spins about a useless axis). */
#define HX_Q(x, y, z, r, g, b) { { { (x), (y), (z) }, 0, { 0, 0 }, { (r), (g), (b), 255 } } }
static Vtx s_hxWall[4] = {
    HX_Q(0, -430, 470, 14, 15, 11), HX_Q(0, -430, 1630, 14, 15, 11), HX_Q(0, 210, 1630, 20, 22, 16), HX_Q(0, 210, 470, 20, 22, 16) };
#define HX_BOX(x0, x1, y0, y1, z0, z1, r, g, b) \
    HX_Q(x0, y0, z0, r, g, b), HX_Q(x1, y0, z0, r, g, b), HX_Q(x1, y0, z1, r, g, b), HX_Q(x0, y0, z1, r, g, b), \
    HX_Q(x0, y1, z0, (r) + 18, (g) + 18, (b) + 18), HX_Q(x1, y1, z0, (r) + 18, (g) + 18, (b) + 18), HX_Q(x1, y1, z1, (r) + 18, (g) + 18, (b) + 18), HX_Q(x0, y1, z1, (r) + 18, (g) + 18, (b) + 18)
static Vtx s_hxMain[3][8] = {
    { HX_BOX(60, 3500, 0, 36, -140, 140, 30, 31, 30) },
    { HX_BOX(-3500, -60, 0, 36, -140, 140, 30, 31, 30) },
    { HX_BOX(-110, 110, -30, 70, -110, 110, 24, 24, 24) } };
static Vtx s_hxTail[2][2][8];      /* [frame parity][blade]: rebuilt each frame in the hull's space */
static Gfx *hxBoxes(Gfx *g, Vtx (*b)[8], s32 n)
{
    for (s32 k = 0; k < n; k++)
    {
        gSPVertex(g++, osVirtualToPhysical(b[k]), 8, 0);
        gSP2Triangles(g++, 4, 5, 6, 0, 4, 6, 7, 0);   /* top */
        gSP2Triangles(g++, 0, 1, 2, 0, 0, 2, 3, 0);   /* bottom */
        gSP2Triangles(g++, 0, 1, 5, 0, 0, 5, 4, 0);   /* sides */
        gSP2Triangles(g++, 3, 2, 6, 0, 3, 6, 7, 0);
        gSP2Triangles(g++, 0, 3, 7, 0, 0, 7, 4, 0);
        gSP2Triangles(g++, 1, 2, 6, 0, 1, 6, 5, 0);
    }
    return g;
}
extern s32 g_PortSbHeliNew;
s32 portSurbunkHeliNodeExtra(Gfx **gdlp, Model *model, ModelNode *node)
{
    static s32 on = -1;
    Gfx *g;
    s32 nv;
    if (on < 0) on = envf("GE_SBHELI_EXTRA", 1.0f) != 0.0f;
    if (!on || g_PortSbHeliNew > 0 || !I.air || model != I.air->model || !node || !node->Data || !portSurbunkIntroOn()) return 0;
    nv = node->Data->DisplayListCollisions.numVertices;
    if (nv != 1624 && nv != 30) return 0;
    g = *gdlp;
    gDPPipeSync(g++);
    gSPTexture(g++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(g++, G_LIGHTING | G_TEXTURE_GEN | G_CULL_BOTH);
    gSPSetGeometryMode(g++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gDPSetCycleType(g++, G_CYC_1CYCLE);
    gDPSetCombineMode(g++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(g++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    if (nv == 1624)
    {
        static s32 par;
        gSPVertex(g++, osVirtualToPhysical(s_hxWall), 4, 0);
        gSP2Triangles(g++, 0, 1, 2, 0, 0, 2, 3, 0);
        /* the tail rotor in the hull's space: the model's tail node spins about the wrong axis for blades, so they are
         * built here each frame on the hub at the left of the fin (local 98, 1109, -4072), turning 2.7 x the main rotor */
        par ^= 1;
        for (s32 k = 0; k < 2; k++)
        {
            f32 a = I.air->rotoryrot * 2.7f + (f32)k * 3.14159265f, cy = cosf(a), sz = sinf(a);
            static const f32 rr[2] = { 40.0f, 680.0f }, xx[2] = { 104.0f, 126.0f };
            Vtx *v = s_hxTail[par][k];
            for (s32 i = 0; i < 8; i++)
            {
                f32 r = rr[(i == 1 || i == 2 || i == 5 || i == 6) ? 1 : 0], c = (i == 2 || i == 3 || i == 6 || i == 7) ? 55.0f : -55.0f;
                u8 sh = i >= 4 ? 88 : 70;
                v[i].v.ob[0] = (s16)xx[i >= 4];
                v[i].v.ob[1] = (s16)(1109.0f + cy * r - sz * c);
                v[i].v.ob[2] = (s16)(-4072.0f + sz * r + cy * c);
                v[i].v.flag = 0; v[i].v.tc[0] = v[i].v.tc[1] = 0;
                v[i].v.cn[0] = sh; v[i].v.cn[1] = sh + 2; v[i].v.cn[2] = sh; v[i].v.cn[3] = 255;
            }
        }
        g = hxBoxes(g, s_hxTail[par], 2);
    }
    else g = hxBoxes(g, s_hxMain, 3);
    gDPPipeSync(g++);
    gSPTexture(g++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gSPSetGeometryMode(g++, G_CULL_BACK);
    *gdlp = g;
    return 1;
}
/* v4.3.1: the heli is our own original mesh (port_surbunk_helimesh.c, generated by port/tools/heli_mesh): it replaces
 * all three display-list nodes of the carrier prop (model 282 keeps its position, matrices, sound and collision). The
 * hull node's matrix is loaded (segment 3, as the stock list does), then: hull + cabin + cockpit (static list), the
 * sliding door, the main rotor (5 blades) and the tail rotor (both turned here, in the hull's space) in the opaque
 * pass; the cockpit glass and the two rotor blur discs (alpha by rotor speed) in the translucent pass. */
extern s32 modelFindNodeMtxIndex(ModelNode *node, s32 arg1);
static Gfx *s_hmHull, *s_hmGlass;
static f32 s_rotAng, s_tailAng, s_rotLastT = -1.0f;
s32 g_PortSbHeliNew = -1;
static Gfx *hmEmit(Gfx *g, const HeliMeshPart *p, Vtx *v)
{
    for (s32 b = 0; b < p->nb; b++)
    {
        s32 v0 = p->b[b][0], nv = p->b[b][1], t0 = p->b[b][2], nt = p->b[b][3];
        gSPVertex(g++, osVirtualToPhysical(&v[v0]), nv, 0);
        for (s32 k = 0; k < nt; k += 4)
        {   /* G_TRI4: unused slots 0,0,0 are skipped */
            static const u8 z[3] = { 0, 0, 0 };
            const u8 *a = p->t[t0 + k], *b1 = k + 1 < nt ? p->t[t0 + k + 1] : z, *c = k + 2 < nt ? p->t[t0 + k + 2] : z, *d = k + 3 < nt ? p->t[t0 + k + 3] : z;
            gSP4Triangles(g++, a[0], a[1], a[2], b1[0], b1[1], b1[2], c[0], c[1], c[2], d[0], d[1], d[2]);
        }
    }
    return g;
}
static Gfx s_hmHullDL[HM_CMDS_HULL + 4], s_hmGlassDL[HM_CMDS_GLASS + 4];
static Vtx s_hmDynV[3][256 + 64 + 96 + 128 + 64];
static Gfx *hmStatic(Gfx *d, const HeliMeshPart *p)
{
    Gfx *g = hmEmit(d, p, p->v);
    gSPEndDisplayList(g++);
    return d;
}
static f32 doorAmt(void);
f32 portSurbunkIntroHeliClearance(s32 *bad, s32 *rotorOff);
s32 portSurbunkHeliNodeReplace(Gfx **gdlp, Model *model, ModelNode *node, s32 flags, s32 unk18)
{
    static s32 ring;
    static s32 logged;
    Gfx *g;
    s32 nv, idx;
    if (g_PortSbHeliNew < 0) g_PortSbHeliNew = envf("GE_SBHELI_NEW", 1.0f) != 0.0f;
    if (!g_PortSbHeliNew || !I.air || model != I.air->model || !node || !node->Data || !portSurbunkIntroOn()) return 0;
    nv = node->Data->DisplayListCollisions.numVertices;
    if (nv != 1624) return 1;              /* the stock rotor nodes: nothing (ours are drawn with the hull) */
    if (unk18) return 1;
    if (!s_hmHull) { s_hmHull = hmStatic(s_hmHullDL, &g_heli_hull); s_hmGlass = hmStatic(s_hmGlassDL, &g_heli_glass); }
    if (g_heli_rotor.nv + g_heli_tail.nv + g_heli_door.nv + g_heli_disc.nv + g_heli_tdisc.nv > (s32)(sizeof s_hmDynV[0] / sizeof(Vtx))) return 0;
    idx = modelFindNodeMtxIndex(node, 0);
    if (!logged) { logged = 1; printf(SB ": heli v4.3.1 mesh: hull %d tris, glass %d, rotor %d, tail %d, door %d (node mtx %d)\n", g_heli_hull.nt, g_heli_glass.nt, g_heli_rotor.nt, g_heli_tail.nt, g_heli_door.nt, idx); }
    g = *gdlp;
    gDPPipeSync(g++);
    gSPMatrix(g++, 0x03000000 + idx * sizeof(Mtx), G_MTX_LOAD | G_MTX_MODELVIEW | G_MTX_NOPUSH);
    gSPTexture(g++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(g++, G_LIGHTING | G_TEXTURE_GEN | G_CULL_BOTH | G_FOG);
    gSPSetGeometryMode(g++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gDPSetCycleType(g++, G_CYC_1CYCLE);
    gDPSetCombineMode(g++, G_CC_SHADE, G_CC_SHADE);
    {
        Vtx *v = s_hmDynV[ring];
        f32 k = I.spin / 0.55f, hub[3] = { HM_HUB_X, HM_HUB_Y, HM_HUB_Z }, th[3] = { HM_TAIL_X, HM_TAIL_Y, HM_TAIL_Z };
        s32 o = 0;
        if (flags & 1)
        {
            ring = (ring + 1) % 3;
            if (I.t != s_rotLastT || 1)
            {   /* the visible blade turn: a readable ~1.3 rev/s at full speed (the blur disc carries the rest) */
                f32 dt = g_GlobalTimerDelta > 0 ? g_GlobalTimerDelta : 1.0f;
                s_rotAng += dt * 0.14f * k * envf("GE_SBROT_VIS", 1.0f);
                s_tailAng += dt * 0.37f * k;
                s_rotLastT = I.t;
            }
            gDPSetRenderMode(g++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
            gSPDisplayList(g++, osVirtualToPhysical(s_hmHull));
            {   /* main rotor: about the mast (y), blades droop a little when slow */
                f32 c = cosf(s_rotAng), sn = sinf(s_rotAng);
                for (s32 i = 0; i < g_heli_rotor.nv; i++)
                {
                    Vtx *d = &v[o + i]; const Vtx *src = &g_heli_rotor.v[i];
                    f32 x = src->v.ob[0] - hub[0], y = src->v.ob[1] - hub[1], z = src->v.ob[2] - hub[2], rr = sqrtf(x * x + z * z) / HM_ROTOR_R;
                    *d = *src;
                    d->v.ob[0] = (s16)(hub[0] + x * c - z * sn);
                    d->v.ob[2] = (s16)(hub[2] + x * sn + z * c);
                    d->v.ob[1] = (s16)(hub[1] + y - 150.0f * rr * rr * (1.0f - k));
                }
                g = hmEmit(g, &g_heli_rotor, &v[o]); o += g_heli_rotor.nv;
            }
            {   /* tail rotor: about the boom's cross axis (x) */
                f32 c = cosf(s_tailAng), sn = sinf(s_tailAng);
                for (s32 i = 0; i < g_heli_tail.nv; i++)
                {
                    Vtx *d = &v[o + i]; const Vtx *src = &g_heli_tail.v[i];
                    f32 y = src->v.ob[1] - th[1], z = src->v.ob[2] - th[2];
                    *d = *src;
                    d->v.ob[1] = (s16)(th[1] + y * c - z * sn);
                    d->v.ob[2] = (s16)(th[2] + y * sn + z * c);
                }
                g = hmEmit(g, &g_heli_tail, &v[o]); o += g_heli_tail.nv;
            }
            {   /* the sliding door: closed in flight, slides aft when the hatch opens */
                f32 dz = HM_DOOR_SLIDE * doorAmt();
                for (s32 i = 0; i < g_heli_door.nv; i++) { v[o + i] = g_heli_door.v[i]; v[o + i].v.ob[2] = (s16)(g_heli_door.v[i].v.ob[2] + dz); }
                g = hmEmit(g, &g_heli_door, &v[o]); o += g_heli_door.nv;
            }
        }
        if (flags & 2)
        {
            o = g_heli_rotor.nv + g_heli_tail.nv + g_heli_door.nv;
            gDPSetRenderMode(g++, G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);
            gSPDisplayList(g++, osVirtualToPhysical(s_hmGlass));
            if (k > 0.02f)
            {
                for (s32 i = 0; i < g_heli_disc.nv; i++) { v[o + i] = g_heli_disc.v[i]; v[o + i].v.cn[3] = (u8)(g_heli_disc.v[i].v.cn[3] * k); }
                g = hmEmit(g, &g_heli_disc, &v[o]); o += g_heli_disc.nv;
                for (s32 i = 0; i < g_heli_tdisc.nv; i++) { v[o + i] = g_heli_tdisc.v[i]; v[o + i].v.cn[3] = (u8)(g_heli_tdisc.v[i].v.cn[3] * k); }
                g = hmEmit(g, &g_heli_tdisc, &v[o]); o += g_heli_tdisc.nv;
            }
        }
    }
    gDPPipeSync(g++);
    gSPTexture(g++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gSPSetGeometryMode(g++, G_CULL_BACK);
    *gdlp = g;
    return 1;
}
static void heliRework(Model *model, ModelNode *n)
{   /* idempotent (moved vertices leave the box), so a restart's reloaded model is reworked again */
    ModelRoData_DisplayList_CollisionRecord *d = &n->Data->DisplayListCollisions;
    ModelRwData_DisplayList_CollisionRecord *rw = &modelGetNodeRwData(model, n)->DisplayListCollisions;
    if (d->Vertices) cardVerts(d->Vertices, d->numVertices);
    if (rw && rw->Vertices && rw->Vertices != d->Vertices) cardVerts(rw->Vertices, d->numVertices);
}
/* at the cut to the swirl (behind the fade to black): the pilot has climbed out of the cockpit and waits by the nose,
 * the cabin card goes in. In the cinema part he still flies the heli. */
static void pilotSpawn(void);
static void natPlace(void);
static void dblTick(void);
static void dblRemove(void);
static void natLook(void);
__attribute__((unused)) static void pilotOut(void)
{
    ModelNode *n;
    s32 k = 0;
    if (!I.air || !I.air->model || !I.air->model->obj || envf("GE_SBHELI_CARD", 1.0f) == 0.0f) return;
    for (n = I.air->model->obj->RootNode; n && k < 64; k++)
    {
        if ((n->Opcode & 0xff) == 0x18 && n->Data && n->Data->DisplayListCollisions.numVertices > 1000) heliRework(I.air->model, n);
        if (n->Child) n = n->Child;
        else { while (n && !n->Next) n = n->Parent; if (n) n = n->Next; }
    }
}
static f32 floorAt(f32 x, f32 z, f32 yHint, f32 dflt);
static void heliPuffs(PropRecord *prop, f32 dy)
{   /* v4.3: snow blown up under the skids in the last metres of the descent (stock white puff smoke, type 7) */
    static f32 last = -100.0f;
    static s32 n;
    f32 sc = get_room_data_float2(), x, z, gy;
    coord3d p;
    if (I.t < 1.0f) { n = 0; last = -100.0f; }
    if (dy > envf("GE_SBPUFF_H", 24.0f) || n >= 10 || I.t - last < 3.0f || envf("GE_SBPUFF", 1.0f) == 0.0f) return;
    last = I.t;
    {   /* on the door side only behind the door (none left where Bond jumps out a moment later) */
        f32 sd = n & 1 ? 1.0f : -1.0f, fw = (f32)((n * 37) % 160 - 80);
        if (sd * s_doorSide > 0.0f) fw = -60.0f - (f32)((n * 13) % 50);
        heliPoint(fw, sd * (envf("GE_SBPUFF_SIDE", 92.0f) + (f32)((n * 23) % 50)), &x, &z);   /* v4.3.1: clear of the wider hull (a sprite poked into the cabin) */
    }
    gy = floorAt(x, z, I.padY / sc + 60.0f, I.padY / sc);
    p.x = x * sc; p.y = (gy + 6.0f + (f32)((n * 7) % 28)) * sc; p.z = z * sc;
    explosionCreateSmoke(&p, prop->stan, (s16)envf("GE_SBPUFF_TYPE", 11.0f), prop->rooms, 0);
    if (n == 0) printf(SB ": snow puffs from t %.0f (dy %.1f)\n", I.t, dy);
    n++;
}
void portSurbunkHeliTick(struct AircraftRecord *air, PropRecord *prop)
{
    f32 sc, dx = 0, dy = 0, dz = 0, pitch = 0, roll = 0, yaw = 0;
    if (!I.on || air != I.air || !prop) return;
    sc = get_room_data_float2();
    if (!I.init)
    {
        I.y0 = air->runtime_pos.f[1] - I.padY;
        I.base = air->mtx;
        I.init = 1; s_clk = 0.0f;
        printf(SB ": heli at the pad: y0 %.1f pos %.1f %.1f %.1f\n", I.y0 / sc, air->runtime_pos.f[0] / sc, air->runtime_pos.f[1] / sc, air->runtime_pos.f[2] / sc);
        if (air->model && air->model->obj)
        {   /* the model's node tree: the switch nodes (a part shown / hidden), logged; GE_SBHELI_HIDE=mask hides them */
            ModelNode *n = air->model->obj->RootNode;
            s32 k = 0, ns = 0, mask = (s32)envf("GE_SBHELI_HIDE", 0.0f);
            while (n && k < 64)
            {
                printf(SB ": heli node %d opcode 0x%x%s\n", k, n->Opcode, (n->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH ? " (switch)" : "");
                if ((n->Opcode & 0xff) == MODELNODE_OPCODE_BBOX && n->Data)
                {
                    struct bbox *b = &n->Data->BoundingBox.Bounds;
                    f32 k2 = air->model->scale / sc;
                    printf(SB ": heli bbox (authored, model scale %.4f): x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f -> %.0f x %.0f x %.0f\n", air->model->scale,
                           b->xmin * k2, b->xmax * k2, b->ymin * k2, b->ymax * k2, b->zmin * k2, b->zmax * k2, (b->xmax - b->xmin) * k2, (b->ymax - b->ymin) * k2, (b->zmax - b->zmin) * k2);
                }
                if ((n->Opcode & 0xff) == 0x18 && n->Data && getenv("GE_SBHELI_VDUMP"))
                {   /* debug: the node's vertices and display list to a file */
                    ModelRoData_DisplayList_CollisionRecord *d = &n->Data->DisplayListCollisions;
                    FILE *fp = fopen(getenv("GE_SBHELI_VDUMP"), "a");
                    if (fp)
                    {
                        fprintf(fp, "node %d nv %d ncv %d prim %p sec %p verts %p\n", k, d->numVertices, d->numCollisionVertices, (void *)d->Primary, (void *)d->Secondary, (void *)d->Vertices);
                        for (s32 q = 0; d->Vertices && q < d->numVertices; q++)
                            fprintf(fp, "v %d %d %d %d st %d %d c %d %d %d %d\n", q, d->Vertices[q].coord.x, d->Vertices[q].coord.y, d->Vertices[q].coord.z,
                                    d->Vertices[q].s, d->Vertices[q].t, d->Vertices[q].r, d->Vertices[q].g, d->Vertices[q].b, d->Vertices[q].a);
                        for (s32 pass = 0; pass < 2; pass++)
                        {
                            Gfx *g = pass ? d->Secondary : d->Primary;
                            for (s32 q = 0; g && q < 4000; q++)
                            {
                                fprintf(fp, "g%d %d %08x %08x\n", pass, q, (u32)g[q].words.w0, (u32)g[q].words.w1);
                                if ((g[q].words.w0 >> 24) == 0xB8) break;
                            }
                        }
                        fclose(fp);
                    }
                }
                if ((n->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH)
                {
                    if (mask & (1 << ns)) { ModelRwData_SwitchRecord *rw = &modelGetNodeRwData(air->model, n)->Switch; rw->visible = 0; printf(SB ": heli switch %d hidden\n", ns); }
                    ns++;
                }
                if (n->Child) n = n->Child;
                else { while (n && !n->Next) n = n->Parent; if (n) n = n->Next; }
                k++;
            }
            printf(SB ": heli model: %d nodes walked, %d switches, numSwitches %d\n", k, ns, air->model->obj->numSwitches);
        }
    }
    if (g_CameraMode == CAMERAMODE_FP || g_CameraMode == CAMERAMODE_NONE) { if (!I.landed) { I.landed = 1; printf(SB ": heli landed (intro skipped or over)\n"); } }
    s_clk += g_GlobalTimerDelta;
    if (g_CameraMode == CAMERAMODE_FP || g_CameraMode == CAMERAMODE_NONE) {}
    else if (!I.landed) { I.t += g_GlobalTimerDelta; if (I.t >= T_LAND) { I.landed = 1; printf(SB ": heli landed (t %.0f, clock %.2f s)\n", I.t, s_clk / 60.0f); portSurbunkIntroHeliClearance(NULL, NULL); } }
    g_PortSbIntro[1] = I.landed;
    if (!I.landed) { heliPose(I.t, &dx, &dy, &dz, &pitch, &roll, &yaw); if (I.t > 200.0f) heliPuffs(prop, dy); }
    if (g_CameraMode == CAMERAMODE_FP) I.fpT += g_GlobalTimerDelta;
    /* rotor: full while flying and in the intro, spins down from 4 s after Bond has control */
    I.spin = 0.55f * (1.0f - sm(240.0f, 600.0f, I.fpT));
    air->runtime_pos.f[0] = s_hx * sc + dx * sc;
    air->runtime_pos.f[1] = I.padY + I.y0 + dy * sc;
    air->runtime_pos.f[2] = s_hz * sc + dz * sc;
    prop->pos = air->runtime_pos;
    air->rotaryspeed = air->rotaryspeedaim = I.spin;
    air->rotaryspeedtime = -1.0f;
    {   /* v4.3 rotor sound from the cinema on: full in flight, fading with the spool-down (the stock loop stays off for
         * this heli, propobj.c portSurbunkHeliOwnSound) */
        f32 k = I.spin / 0.55f;
        s32 vol = (s32)(sub_GAME_7F053894(&air->runtime_pos, 5000.0f, 6000.0f) * (I.landed ? k * (0.6f + 0.4f * k) : 1.0f));
        if (!I.landed && vol < 1200) vol = 1200;   /* v4.3.1: far out on the approach: faint, not on/off each tick */
        if (vol > 200 && I.spin > 0.02f)
        {
            if (I.snd == NULL || sndGetPlayingState(I.snd) == 0)
            {
                static s32 lg;
                sndPlaySfx(g_musicSfxBufferPtr, HELI_RUN_SFX, &I.snd);
                if (lg < 4) { lg++; printf(SB ": rotor sound on (t %.0f, vol %d, %s)\n", I.t, vol, I.snd ? "playing" : "no state"); }
            }
            if (I.snd) { sndCreatePostEvent(I.snd, 8, vol); portSndApplyPan(I.snd, &air->runtime_pos); }
        }
        else if (I.snd && sndGetPlayingState(I.snd)) { sndDeactivate(I.snd); I.snd = NULL; printf(SB ": rotor sound off (rotor stopped, fp %.0f)\n", I.fpT); }
    }
    air->speed = air->speedaim = 0;
    air->speedtime60 = -1.0f;
    {   /* pitch about the heli's right axis, roll about forward: small angles on the base matrix rows */
        Mtxf m = I.base;
        f32 f[2], r[2], cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
        heliAxes(f, r);
        for (s32 row = 0; row < 3; row++)
        {
            f32 v[3] = { I.base.m[row][0], I.base.m[row][1], I.base.m[row][2] }, o[3];
            /* rotate v about the right axis (r[0], 0, r[1]) by pitch (Rodrigues), then about forward by roll */
            f32 ax[3] = { r[0], 0.0f, r[1] }, d = v[0] * ax[0] + v[2] * ax[2], cx[3];
            cx[0] = ax[1] * v[2] - ax[2] * v[1]; cx[1] = ax[2] * v[0] - ax[0] * v[2]; cx[2] = ax[0] * v[1] - ax[1] * v[0];
            for (s32 k = 0; k < 3; k++) o[k] = v[k] * cp + cx[k] * sp + ax[k] * d * (1.0f - cp);
            ax[0] = f[0]; ax[1] = 0.0f; ax[2] = f[1]; d = o[0] * ax[0] + o[2] * ax[2];
            cx[0] = ax[1] * o[2] - ax[2] * o[1]; cx[1] = ax[2] * o[0] - ax[0] * o[2]; cx[2] = ax[0] * o[1] - ax[1] * o[0];
            for (s32 k = 0; k < 3; k++) m.m[row][k] = o[k] * cr + cx[k] * sr + ax[k] * d * (1.0f - cr);
            {   /* v4.3.1: then the yaw offset about the world up (positive turns the nose from f towards -r) */
                f32 cy = cosf(yaw), sy = sinf(yaw), x = m.m[row][0], z = m.m[row][2];
                m.m[row][0] = x * cy + z * sy; m.m[row][2] = -x * sy + z * cy;
            }
        }
        s_poseYaw = yaw;
        air->mtx = m;
    }
    I.airProp = prop;
    if (!I.pilot && I.pilotTries < 20 && envf("GE_SBNAT", 1.0f) != 0.0f)
    {   /* v4.3.1: Natalya at the controls from the first frame of the cinema */
        if (I.pilotRetry > 0) I.pilotRetry--;
        else pilotSpawn();
    }
    natPlace();
    natLook();
    dblTick();
    {   /* solid only on the pad */
        ObjectRecord *o = (ObjectRecord *)air;
        if (I.landed && o->ptr_allocated_collisiondata_block)
        {
            if (!(o->flags & 0x100))
            {
                collision_data *cd = o->ptr_allocated_collisiondata_block;
                o->flags |= 0x100; chrobjCollisionRelated(o);
                printf(SB ": heli solid: %d edges y %.0f..%.0f:", cd->edges, cd->bottom / sc, cd->top / sc);
                for (s32 i = 0; i < cd->edges && i < 12; i++) printf(" (%.0f %.0f)", cd->polygon[i].x / sc, cd->polygon[i].y / sc);
                printf("\n");
            }
        }
        else o->flags &= ~0x100;
    }
}

/* ------------------------------------------------------------------ cameras */
static StandTile *tileAt(f32 x, f32 z, f32 yHint)
{
    f32 sc = get_room_data_float2(), fy = 0.0f;
    coord3d q = { .x = x * sc, .y = yHint * sc, .z = z * sc };
    return stanFindTileBelowPos(&q, NULL, &fy);
}
static f32 floorAt(f32 x, f32 z, f32 yHint, f32 dflt)
{
    f32 sc = get_room_data_float2(), fy = 0.0f;
    coord3d q = { .x = x * sc, .y = yHint * sc, .z = z * sc };
    return stanFindTileBelowPos(&q, NULL, &fy) ? fy / sc : dflt;
}
static void heliNow(f32 *x, f32 *y, f32 *z)
{
    f32 sc = get_room_data_float2();
    if (I.air) { *x = I.air->runtime_pos.f[0] / sc; *y = I.air->runtime_pos.f[1] / sc; *z = I.air->runtime_pos.f[2] / sc; }
    else { *x = s_hx; *y = I.padY / sc; *z = s_hz; }
}
/* the hatch (authored): centre on the hull side, outward normal */
static void doorPoint(f32 *x, f32 *z, f32 *nx, f32 *nz)
{
    f32 f[2], r[2];
    heliAxes(f, r);
    heliPoint(s_doorFwd, s_doorSide * s_doorOut * 0.5f, x, z);
    *nx = r[0] * s_doorSide; *nz = r[1] * s_doorSide;
}
static void camSet(f32 cx, f32 cy, f32 cz, f32 lx, f32 ly, f32 lz, coord3d *pos, coord3d *pos2, StandTile **stan, coord3d *at)
{
    static StandTile *cache; static f32 cxz[2] = { 1e9f, 1e9f };
    f32 sc = get_room_data_float2();
    pos->x = cx * sc; pos->y = cy * sc; pos->z = cz * sc;
    pos2->x = lx * sc; pos2->y = ly * sc; pos2->z = lz * sc;
    if (fabsf(cx - cxz[0]) > 40.0f || fabsf(cz - cxz[1]) > 40.0f || !cache) { cache = tileAt(cx, cz, cy + 50.0f); cxz[0] = cx; cxz[1] = cz; }
    if (cache && stan && at) { f32 fy = 0.0f; coord3d q = { .x = pos->x, .y = pos->y, .z = pos->z }; (void)fy; *stan = cache; *at = q; }
}
/* v4.3.1: a point of the heli mesh (hull-node local units, port_surbunk_helimesh.h) -> world (authored), with the
 * heli's current position, yaw, pitch and roll (the prop matrix rows are the local axes in the world) */
void portSurbunkHeliLocalToWorld(f32 lx, f32 ly, f32 lz, f32 out[3])
{
    f32 sc = get_room_data_float2(), p[3], ax[3][3];
    if (!I.air) { out[0] = s_hx; out[1] = I.padY / sc; out[2] = s_hz; return; }
    for (s32 i = 0; i < 3; i++)
    {
        f32 n = sqrtf(I.air->mtx.m[i][0] * I.air->mtx.m[i][0] + I.air->mtx.m[i][1] * I.air->mtx.m[i][1] + I.air->mtx.m[i][2] * I.air->mtx.m[i][2]);
        for (s32 j = 0; j < 3; j++) ax[i][j] = n > 0 ? I.air->mtx.m[i][j] / n : (i == j);
    }
    p[0] = HM_A(lx); p[1] = HM_A(ly); p[2] = HM_A(lz);
    for (s32 j = 0; j < 3; j++) out[j] = I.air->runtime_pos.f[j] / sc + p[0] * ax[0][j] + p[1] * ax[1][j] + p[2] * ax[2][j];
}
f32 portSurbunkHeliYaw(void) { return s_hyaw + s_poseYaw; }
/* cinema (bondview2.c, after the stock / Train / Bunker 3 cameras): the heli comes in and sets down, seen from the
 * edge of the helipad - a slow push-in that follows it down */
s32 portSurbunkIntroCam(f32 t, f32 T, coord3d *pos, coord3d *pos2, StandTile **stan, coord3d *at)
{
    f32 hx, hy, hz, f[2], r[2], cx, cz, cy, u, gy, look[3], ctr[3], cock[3], w;
    static s32 logged;
    if (!portSurbunkIntroOn()) return 0;
    heliNow(&hx, &hy, &hz);
    heliAxes(f, r);
    if (T <= 0) T = 480.0f;
    u = sm(0.0f, T, t);
    gy = I.padY / get_room_data_float2();
    /* v4.3.1: one continuous ground shot from the snow in front of the door side (no cuts): it watches the heli come
     * in over the trees and follows it down; a slow push-in and a drift towards the nose during the flare so the
     * cockpit (Natalya at the controls) is in frame through the windscreen at the hover and the touchdown */
    {
        f32 dx, dz, nx, nz, k = 1.0f - envf("GE_SBCIN_PUSH", 0.25f) * u;
        f32 co = envf("GE_SBCIN_OUT", 300.0f), cf = envf("GE_SBCIN_FWD", 200.0f);   /* v4.3 spot (more out / forward is inside the snow bank) */
        doorPoint(&dx, &dz, &nx, &nz);
        cx = dx + nx * (envf("GE_SBJUMP_DIST", 85.0f) + co * k) + f[0] * cf * k;
        cz = dz + nz * (envf("GE_SBJUMP_DIST", 85.0f) + co * k) + f[1] * cf * k;
    }
    cy = floorAt(cx, cz, gy + 300.0f, gy) + envf("GE_SBCIN_H", 45.0f);
    /* look: the heli's middle while it flies in, easing onto the cockpit for the hover and touchdown, then back to
     * the cabin (the door Bond will come out of) for the last second */
    portSurbunkHeliLocalToWorld(0.0f, 300.0f, 600.0f, ctr);
    portSurbunkHeliLocalToWorld(HM_SEAT_X, 200.0f, HM_SEAT_Z, cock);
    w = envf("GE_SBCIN_COCK", 0.55f) * sm(0.45f, 0.70f, t / T) * (1.0f - 0.6f * sm(0.86f, 1.0f, t / T));
    for (s32 i = 0; i < 3; i++) look[i] = ctr[i] + (cock[i] - ctr[i]) * w;
    camSet(cx, cy, cz, look[0], look[1], look[2], pos, pos2, stan, at);
    {   static f32 lastLog = -100.0f;
        if (t < lastLog) lastLog = -100.0f;
        if (t - lastLog >= 30.0f) { lastLog = t; printf(SB ": cin t %.0f cam %.0f %.0f %.0f look %.0f %.0f %.0f heli %.0f %.0f %.0f yaw %.2f\n", t, cx, cy, cz, look[0], look[1], look[2], hx, hy, hz, s_poseYaw); } }
    (void)hy; (void)r;
    if (!logged) { logged = 1; printf(SB ": intro camera (cinema, T %.0f)\n", T); }
    return 1;
}
/* swirl (bondview2.c CAMERAMODE_SWIRL, after bondviewCalcIntroSwirlCamera): beside the hatch, Bond jumps out */
s32 portSurbunkIntroSwirlCam(coord3d *pos, coord3d *pos2, StandTile **stan, coord3d *at)
{
    f32 dx, dz, nx, nz, f[2], r[2], gy, cx, cz;
    static s32 logged;
    if (!portSurbunkIntroOn() || !I.swirl) return 0;
    doorPoint(&dx, &dz, &nx, &nz);
    heliAxes(f, r);
    gy = I.padY / get_room_data_float2();
    {   /* v4.3: third person, front quarter on the door side, framing the door and Bond's landing spot; slow drift */
        f32 mx = (I.from[0] + I.to[0]) * 0.5f, mz = (I.from[1] + I.to[1]) * 0.5f, u = sm(0.0f, 420.0f, I.seq);
        f32 co = envf("GE_SBCAM_OUT", 215.0f), cf = envf("GE_SBCAM_FWD", 95.0f) - envf("GE_SBCAM_DRIFT", 55.0f) * u;
        (void)dx; (void)dz;
        cx = mx + nx * co + f[0] * cf;
        cz = mz + nz * co + f[1] * cf;
        camSet(cx, floorAt(cx, cz, gy + 300.0f, gy) + envf("GE_SBCAM_H", 118.0f), cz, mx, gy + envf("GE_SBCAM_LOOKH", 58.0f), mz, pos, pos2, stan, at);
    }
    if (!logged) { logged = 1; printf(SB ": intro camera (swirl: the hatch)\n"); }
    return 1;
}

/* ------------------------------------------------------------------ Bond */
/* bondview_r.c spawn: v4.3 Bond keeps Surface's stock start (the jump lands him there); only recorded */
void portSurbunkIntroSpawn(coord3d *pos, StandTile **stan, f32 *stanh, f32 *look)
{
    f32 sc = get_room_data_float2();
    if (pos && stan && *stan && look && portSurbunkNativeLive())
        printf(SB ": stock start %.1f %.1f %.1f (room %d), look %.1f deg\n", pos->x / sc, pos->y / sc, pos->z / sc, (s32)(*stan)->room, *look * 57.29578f);
    if (!portSurbunkIntroOn() || !pos || !stan || !*stan || !stanh || !look) return;
    I.spawnPos = *pos; I.spawnStan = *stan;
    I.to[0] = pos->x / sc; I.to[1] = pos->z / sc;
    printf(SB ": Bond starts at the stock start %.0f %.0f (the heli door %.0f away)\n", I.to[0], I.to[1], envf("GE_SBJUMP_DIST", 85.0f));
}
s32 portSurbunkHeliOwnSound(struct AircraftRecord *air) { return I.on && air == I.air; }
void portSurbunkIntroCaps(char **cap1, char **cap2)
{   /* the ROM's second line is "Four years ago" (Surface follows the Dam prologue); our intro is the heli insertion.
     * cap2 stays non-NULL so the cinema keeps its 480 ticks. */
    static char line2[] = "Helicopter insertion\n";
    if (!portSurbunkIntroOn() || !cap1 || !cap2 || !*cap2) return;
    *cap2 = line2;
}
s32 portSurbunkIntroHideWeapon(void) { return portSurbunkIntroOn(); }
/* bondview2.c swirl start (after the stock intro anim is set): the jump out of the hatch */
/* v4.3.1: the anim's push-off / touch-down frames (bond_heli_cabin 37/62, the v4.3 bond_heli_jump 21/46) */
#define CAB_STEP0 15.0f
#define CAB_STEP1 26.0f
/* v4.3.1: a frame set straight from the clock skips the engine's root update (it only advances the root while the
 * anim ticks), so the body's height went stale by up to 0.6 m: the root of the new frames a/b is set here */
extern f32 sub_GAME_7F06D3F4(s32 jointnum, s32 flip, ModelSkeleton *skeleton, ModelAnimation *anim, s32 frame, coord3d *pos);
static void animRootFix(Model *m)
{
    ModelRwData_HeaderRecord *rw;
    coord3d pa, pb;
    f32 s;
    if (!m || !m->anim || !m->obj || (m->obj->RootNode->Opcode & 0xff) != MODELNODE_OPCODE_HEADER) return;
    rw = modelGetNodeRwData(m, m->obj->RootNode);
    pa.x = pa.y = pa.z = 0.0f; pb = pa;
    sub_GAME_7F06D3F4(m->obj->RootNode->Data->Header.AnimPart, m->gunhand, m->obj->Skeleton, m->anim, m->framea, &pa);
    sub_GAME_7F06D3F4(m->obj->RootNode->Data->Header.AnimPart, m->gunhand, m->obj->Skeleton, m->anim, m->frameb, &pb);
    s = m->scale * m->anim_translation_scale;
    rw->unk34.x = rw->unk24.x = rw->pos.x;
    rw->unk34.z = rw->unk24.z = rw->pos.z;
    rw->unk34.y = pa.y * s; rw->unk24.y = pb.y * s;
    rw->unk01 = 1;
}
static f32 jA(void) { return envf("GE_SBJUMP_A", I.cabin ? 37.0f : 21.0f); }
static f32 jB(void) { return envf("GE_SBJUMP_B", I.cabin ? 62.0f : 46.0f); }
s32 portSurbunkIntroBond(void)
{
    Model *m; coord3d o; f32 dx, dz, nx, nz, sc;
    ModelAnimation *a;
    I.swirl = 0;
    if (!portSurbunkIntroOn() || !g_CurrentPlayer || !g_CurrentPlayer->prop || !(m = g_CurrentPlayer->bodyModel)) return 0;
    sc = get_room_data_float2();
    /* v4.3: our own jump (PORT_ANIMEXT_BOND_HELI_JUMP: ready in the door on the deck, leap, land, stand) */
    /* v4.3.1: Bond stands in the cabin, steps to the door and jumps (PORT_ANIMEXT_BOND_HELI_CABIN) */
    a = envf("GE_SBCABIN", 1.0f) != 0.0f ? portAnimExtAnim(PORT_ANIMEXT_BOND_HELI_CABIN) : NULL;
    I.cabin = a != NULL;
    if (!a) a = portAnimExtAnim(PORT_ANIMEXT_BOND_HELI_JUMP);
    I.ownAnim = a != NULL;
    if (!a) a = (ModelAnimation *)&ptr_animation_table->data[PTR_ANIM_surface_vent_jump];
    doorPoint(&dx, &dz, &nx, &nz);
    modelSetAnimation(m, a, 0, 0.0f, 0.0f, 0.0f);   /* held at f0 in the door while the hatch slides open */
    modelSetAnimEndFrame(m, 400.0f);   /* never reached in the swirl (chrlvTickBondIntro would swap in the stock draw) */
    getsuboffset(m, &o);
    o.x = (dx - nx * 6.0f) * sc; o.z = (dz - nz * 6.0f) * sc;
    I.from[0] = dx - nx * 6.0f; I.from[1] = dz - nz * 6.0f;
    if (I.cabin)
    {   /* stands GE_SBCABIN_IN inside the door plane (0.64 m), the step brings him to the sill (GE_SBCABIN_SILL) */
        f32 in = envf("GE_SBCABIN_IN", 28.0f), sill = envf("GE_SBCABIN_SILL", 8.0f);
        I.p0[0] = dx - nx * in; I.p0[1] = dz - nz * in;
        I.from[0] = dx - nx * sill; I.from[1] = dz - nz * sill;
        o.x = I.p0[0] * sc; o.z = I.p0[1] * sc;
    }
    if (!I.spawnStan) { I.to[0] = dx + nx * envf("GE_SBJUMP_DIST", 85.0f); I.to[1] = dz + nz * envf("GE_SBJUMP_DIST", 85.0f); }
    I.seq = 0; I.doneT = 0; I.landSwap = 0;
    if (!I.ownAnim) o.y = I.padY + envf("GE_SBHELI_DOORH", s_doorH) * sc;   /* own anim: jumpHeight() lifts him onto the deck */
    setsuboffset(m, &o);
    setsubroty(m, atan2f(nx, nz));
    I.swirl = 1; I.hatch = 0; I.jt0 = -1.0f;
    if (doorAmt() >= 1.0f) I.hatch = 1.0f;   /* v4.3.2: the door opened in the hover already */
    dblRemove();                             /* v4.3.2: the cinema's Bond double hands over to Bond's own body */
    printf(SB ": intro: Bond in the cabin door (anim %s, %d frames) at %.0f %.0f, leaps to %.0f %.0f\n", I.cabin ? "bond_heli_cabin" : I.ownAnim ? "bond_heli_jump" : "surface_vent_jump", (s32)a->unk04, dx, dz, I.to[0], I.to[1]);
    return 1;
}
/* chr.c ground (through portSurbunkChrGround): Bond's intro body stands on the cabin deck until he leaves it, then
 * the stock fall takes him down to the snow */
f32 portSurbunkIntroChrGround(ChrRecord *chr, f32 ground)
{
    Model *m;
    f32 fr, sc, deck, ja, jb, u;
    if (I.pilot && chr == I.pilot && chr->chrnum == I.pilotNum) return chr->manground;
    if (I.dbl && chr == I.dbl && chr->chrnum == I.dblNum) return chr->manground;   /* v4.3.2: Bond's double on the cabin floor */   /* v4.3.1: Natalya on the cockpit seat */
    if (!I.swirl || !g_CurrentPlayer || !g_CurrentPlayer->prop || chr != g_CurrentPlayer->prop->chr || !(m = g_CurrentPlayer->bodyModel)) return ground;
    sc = get_room_data_float2();
    deck = I.padY + envf("GE_SBHELI_DOORH", s_doorH) * sc;
    fr = modelGetAnimFrame(m);
    if (!I.ownAnim) return fr >= envf("GE_SBJUMP_LEAVE", 33.0f) || I.landSwap ? ground : deck;
    /* v4.3 own anim: the boots stand on the deck until the push-off (JA), then the leap's arc (apex
     * GE_SBJUMP_APEX over the straight line deck -> snow) brings them down onto the snow at the touch-down (JB) */
    ja = jA(); jb = jB();
    if (fr <= ja) return deck;
    if (fr >= jb) return ground;
    u = (fr - ja) / (jb - ja);
    return deck + (ground - deck) * u + 4.0f * envf("GE_SBJUMP_APEX", 12.0f) * sc * u * (1.0f - u);
}
/* the same height, set on the chr directly each tick (the engine only lerps a chr UP onto higher ground slowly, and
 * not at all while the anim is held): ground, smoothed ground and the body offset move together */
static void jumpHeight(void)
{
    ChrRecord *c;
    Model *m;
    f32 g, d;
    coord3d o;
    if (!I.ownAnim || !g_CurrentPlayer || !g_CurrentPlayer->prop || !(c = g_CurrentPlayer->prop->chr) || !(m = g_CurrentPlayer->bodyModel)) return;
    g = portSurbunkIntroChrGround(c, I.padY);
    d = g - c->manground;
    if (d == 0.0f) return;
    c->ground = c->manground = g;
    c->sumground = g / 0.100000024f;
    c->fallspeed.y = 0.0f;
    getsuboffset(m, &o);
    o.y += d;
    setsuboffset(m, &o);
}
void portSurbunkIntroBondEnd(void)
{
    if (!I.swirl) return;
    I.swirl = 0; I.hatch = 1;
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop || !I.spawnStan) return;
    g_CurrentPlayer->prop->pos = I.spawnPos;
    g_CurrentPlayer->prop->stan = I.spawnStan;
}

/* ------------------------------------------------------------------ the pilot */
static s32 alive(ChrRecord *c) { return c && c->prop && c->model && c->actiontype != ACT_DIE && c->actiontype != ACT_DEAD; }
static ChrRecord *pilot(void) { return I.pilot && I.pilot->chrnum == I.pilotNum && alive(I.pilot) ? I.pilot : NULL; }
/* v4.3.1 (Rudi 02:00): Natalya flies the heli - the stock Natalya (jungle fatigues body + head) sits in the pilot seat
 * (front right of the cockpit, the door side) in the seated idle loop (PORT_ANIMEXT_GUARD_SIT_IDLE: pelvis on a 45 cm
 * pad, chr ground = the floor, root XZ = the pad), placed every tick on the seat of the moving heli (natPlace, after the
 * heli's pose): ground, smoothed ground, body offset and facing move together, so she rides rigidly with the cockpit.
 * She replaces the old pilot NPC outside; she stays at the controls (invincible, asleep). */
#define NAT_SEAT_PAD (0.45f * HM_L_PER_M)          /* seat pad over the cockpit floor (hull local units) */
static void natPlace(void)
{
    ChrRecord *c = pilot();
    Model *m;
    f32 sc, pad[3], d[3], g, x, z;
    coord3d o;
    if (!c || !(m = c->model) || !I.air) return;
    sc = get_room_data_float2();
    portSurbunkHeliLocalToWorld(HM_SEAT_X + envf("GE_SBNAT_X", 0.0f), HM_FLOOR_Y + NAT_SEAT_PAD, HM_SEAT_Z + envf("GE_SBNAT_Z", 0.0f), pad);
    x = pad[0] * sc; z = pad[2] * sc;
    g = (pad[1] - envf("GE_SBNAT_PADH", HM_A(NAT_SEAT_PAD))) * sc;      /* her "floor": the pad minus the seat height */
    getsuboffset(m, &o);
    d[0] = x - c->prop->pos.x; d[1] = g - c->manground; d[2] = z - c->prop->pos.z;
    if (!I.natSet || I.natSet != c->chrnum + 1) { I.natSet = c->chrnum + 1; I.natY0 = o.y; I.natG0 = c->manground; }
    c->prop->pos.x = x; c->prop->pos.z = z; c->prop->pos.y += d[1];
    c->ground = c->manground = g;
    c->sumground = g / 0.100000024f;
    c->fallspeed.y = 0.0f;
    c->chrflags &= ~CHRFLAG_INIT;
    o.x += d[0]; o.y += d[1]; o.z += d[2];
    setsuboffset(m, &o);
    setsubroty(m, portSurbunkHeliYaw());
    if (I.air && ((PropRecord *)I.airProp) && ((PropRecord *)I.airProp)->stan) c->prop->stan = ((PropRecord *)I.airProp)->stan;
}
/* v4.3.2: after the touchdown (GE_SBNAT_LOOK s on the intro clock, or once Bond has control) Natalya turns her
 * head to the door, to Bond (PORT_ANIMEXT_NATALYA_HELI_LOOK: same hands, merged over 12 ticks) */
static void natLook(void)
{
    ChrRecord *c = pilot();
    ModelAnimation *a;
    if (!c || !c->model || I.natLooked) return;
    if (s_clk / 60.0f < envf("GE_SBNAT_LOOK", 6.3f) && g_CameraMode != CAMERAMODE_FP) return;
    if (!(a = portAnimExtAnim(PORT_ANIMEXT_NATALYA_HELI_LOOK))) return;
    I.natLooked = 1;
    modelSetAnimation(c->model, a, 0, modelGetAnimFrame(c->model), 0.5f, 12.0f);
    portAnimExtStartLoop(c->model, a);
    printf(SB ": natalya: looks to the door (clock %.2f s)\n", s_clk / 60.0f);
}
/* v4.3.2 (Rudi 03:49 "Tür öffnet schon im Endanflug/Schweben, Bond steht sichtbar aufrecht in der Kabine und hält
 * sich fest"): the sliding door runs on the intro clock - it opens from GE_SBDOOR_T0 (3.9 s, the final approach / hover,
 * touchdown at 5.5 s) over GE_SBDOOR_T (0.7 s); after that the swirl's hatch (intro skipped: open) */
static f32 doorAmt(void)
{
    f32 c = sm(envf("GE_SBDOOR_T0", 3.9f), envf("GE_SBDOOR_T0", 3.9f) + envf("GE_SBDOOR_T", 0.7f), s_clk / 60.0f);
    f32 h = sm(0.0f, 1.0f, I.hatch);
    if (!I.init) return h;
    return c > h ? c : h;
}
/* the cinema shows the heli from outside before Bond's own body exists (it is built at the swirl), so a double - the
 * same Parka body and head - stands in the cabin at Bond's swirl start point (0.64 m inside the door plane, under the
 * grab rail) in the first frames of BOND_HELI_CABIN (holding the rail, breathing), riding with the heli like Natalya.
 * At the swirl it is removed and Bond's own body takes over in the same pose at the same spot. */
static ChrRecord *dbl(void) { return I.dbl && I.dbl->chrnum == I.dblNum && alive(I.dbl) ? I.dbl : NULL; }
static void dblRemove(void)
{
    ChrRecord *c = dbl();
    if (!c) { I.dblTries = 99; return; }
    c->hidden |= CHRHIDDEN_REMOVE;
    I.dbl = NULL; I.dblTries = 99;
    printf(SB ": bond double removed (swirl, clock %.2f s)\n", s_clk / 60.0f);
}
static void dblLocal(f32 *lx, f32 *lz)
{
    *lx = HM_DOOR_X - envf("GE_SBCABIN_IN", 28.0f) / HM_A(1.0f);   /* authored -> hull-local */
    *lz = (HM_DOOR_Z0 + HM_DOOR_Z1) * 0.5f;
}
extern s32 portAdzyMode(void);
/* v4.3.2 (Rudi 03:49 "Kopf im Sprung grau"): the swirl wakes Bond's chr (bondview2.c: ACT_BONDINTRO, sleep 0) and the
 * Surface player chr's AI list then starts with a chr_do_animation (a 100-frame stock anim) - it replaced our cabin /
 * jump anim at the swirl's first tick (our clock then scrubbed the stock anim: Bond walked backwards out of the door,
 * the camera saw the back of his hood = the "grey head"). Through chrai.c ai() (portS1B1AiHold): Bond's list is held
 * while our own intro anim runs in the swirl; SurBunk native intro only. */
s32 portSurbunkIntroAiHold(ChrRecord *chr)
{
    if (!I.swirl || !I.ownAnim || !chr || !g_CurrentPlayer || !g_CurrentPlayer->prop || chr != g_CurrentPlayer->prop->chr) return 0;
    if (envf("GE_SBAIHOLD", 1.0f) == 0.0f) return 0;
    {   static s32 said; if (!said) { said = 1; printf(SB ": intro: Bond's AI list held through the swirl (own anim)\n"); } }
    return 1;
}
static void dblTick(void)
{
    ChrRecord *c;
    Model *m;
    ModelAnimation *a;
    f32 sc, lx, lz, p[3], q[3], g, d[3], yaw, fr;
    coord3d o;
    if (I.swirl || I.dblTries >= 20 || envf("GE_SBDBL", 1.0f) == 0.0f || g_CameraMode == CAMERAMODE_FP || !I.air) return;
    if (!(a = portAnimExtAnim(PORT_ANIMEXT_BOND_HELI_CABIN))) { I.dblTries = 99; return; }
    sc = get_room_data_float2();
    dblLocal(&lx, &lz);
    portSurbunkHeliLocalToWorld(lx, HM_FLOOR_Y, lz, p);
    portSurbunkHeliLocalToWorld(lx + 100.0f, HM_FLOOR_Y, lz, q);
    yaw = atan2f(q[0] - p[0], q[2] - p[2]);   /* facing out of the door */
    if (!(c = dbl()))
    {
        f32 fy = 0.0f;
        coord3d pos, qq;
        StandTile *t;
        PropRecord *np;
        s32 body = portAdzyMode() ? BODY_Siberian_Special_Forces : BODY_Parka, head = portAdzyMode() ? -1 : HEAD_Male_Brosnan_Default;
        if (I.dblRetry > 0) { I.dblRetry--; return; }
        if (chrGetNumFree() <= 0) { I.dblTries = 99; printf(SB ": bond double: no free chr slot\n"); return; }
        qq.x = s_hx * sc; qq.y = I.padY + 100.0f * sc; qq.z = s_hz * sc;
        if (!(t = stanFindTileBelowPos(&qq, NULL, &fy))) { I.dblTries = 99; return; }
        pos.x = p[0] * sc; pos.y = fy; pos.z = p[2] * sc;
        np = chrSpawnAtCoord(body, head, &pos, t, yaw, (AIListRecord *)kPilotAi, 0x10);
        if (!np || !np->chr || !np->chr->model) { I.dblRetry = 10; I.dblTries++; return; }
        c = np->chr; I.dbl = c; I.dblNum = c->chrnum; I.dblSet = 0;
        c->padpreset1 = -1; c->chrpreset1 = -1;
        c->chrflags |= CHRFLAG_INVINCIBLE;
        chrStopFiring(c);
        modelSetScale(c->model, c->model->scale * 0.97f);   /* as Bond's own body (bondview2.c solo_char_load) */
        modelSetAnimation(c->model, a, 0, 0.0f, 0.0f, 0.0f);
        modelSetAnimPlaySpeed(c->model, 0.0f, 0.0f);
        c->actiontype = ACT_ANIM;
        c->act_anim.holdLastFrame = 1; c->act_anim.playSfx = 0; c->act_anim.idleOnEnd = 0; c->act_anim.noTranslate = 0;
        c->sleep = 0;
        printf(SB ": bond double chr %d in the cabin (holds the grab rail), clock %.2f s\n", c->chrnum, s_clk / 60.0f);
    }
    m = c->model;
    /* the stand / breath frames 0-15, a slow breath every 2 s */
    fr = fmodf(s_clk / 60.0f, 2.0f) * 7.5f;
    if (fr > CAB_STEP0) fr = CAB_STEP0;
    modelSetAnimFrame(m, fr);
    animRootFix(m);
    g = p[1] * sc;
    getsuboffset(m, &o);
    d[0] = p[0] * sc - c->prop->pos.x; d[1] = g - c->manground; d[2] = p[2] * sc - c->prop->pos.z;
    c->prop->pos.x += d[0]; c->prop->pos.z += d[2]; c->prop->pos.y += d[1];
    c->ground = c->manground = g;
    c->sumground = g / 0.100000024f;
    c->fallspeed.y = 0.0f;
    c->chrflags &= ~CHRFLAG_INIT;
    o.x += d[0]; o.y += d[1]; o.z += d[2];
    setsuboffset(m, &o);
    setsubroty(m, yaw);
    if (((PropRecord *)I.airProp) && ((PropRecord *)I.airProp)->stan) c->prop->stan = ((PropRecord *)I.airProp)->stan;
}
/* v4.3.2 (Rudi 03:49 "Nase im Schlussbild sehr nah an der Schneewand, nichts darf ins Gelände clippen"): the landed
 * heli's footprint against Surface's floor. Hull points (outline at the skids / belly / nose / tail boom, each pushed
 * GE_SBCLR_M outward, default 0.5 m) must stand over walkable floor (the snow banks and rocks are not floor) and not
 * under it; rotor tips over no floor are counted (the banks are lower than the 3.9 m rotor, so this is a warning).
 * Returns the worst hull margin (m: >0 clear) and logs every failing point. */
f32 portSurbunkIntroHeliClearance(s32 *bad, s32 *rotorOff)
{
    static const f32 pts[][3] = {   /* local metres: x (+door side), height over the ground, z (+nose) */
        { 0.0f, 1.05f, 5.72f }, { 0.55f, 0.95f, 5.45f }, { -0.55f, 0.95f, 5.45f }, { 1.0f, 0.75f, 4.6f }, { -1.0f, 0.75f, 4.6f },
        { 1.3f, 0.6f, 3.4f }, { -1.3f, 0.6f, 3.4f }, { 1.3f, 0.6f, 1.5f }, { -1.3f, 0.6f, 1.5f }, { 1.3f, 0.6f, -0.6f }, { -1.3f, 0.6f, -0.6f },
        { 1.3f, 0.0f, 3.0f }, { -1.3f, 0.0f, 3.0f }, { 1.3f, 0.0f, -0.9f }, { -1.3f, 0.0f, -0.9f },   /* skid ends */
        { 0.0f, 1.6f, -2.5f }, { 0.0f, 2.3f, -5.0f }, { 0.0f, 2.8f, -7.5f }, { 0.0f, 3.0f, -9.15f }, { 0.3f, 3.4f, -9.05f },
    };
    f32 sc = get_room_data_float2(), worst = 99.0f, mg = envf("GE_SBCLR_M", 0.5f), f[2], r[2], lp = HM_L_PER_M;
    s32 nb = 0, ro = 0;
    heliAxes(f, r);
    for (u32 i = 0; i < sizeof pts / sizeof pts[0]; i++)
    {
        f32 lx = pts[i][0], lz = pts[i][2], n = sqrtf(lx * lx + (lz - 1.5f) * (lz - 1.5f)), w[3], fy = 0.0f, gy, h;
        StandTile *t;
        coord3d q;
        if (n > 0.01f) { lx += lx / n * mg; lz += (lz - 1.5f) / n * mg; }
        portSurbunkHeliLocalToWorld(lx * lp, HM_GROUND_Y + pts[i][1] * lp, lz * lp, w);
        q.x = w[0] * sc; q.y = (w[1] + 300.0f) * sc; q.z = w[2] * sc;
        t = stanFindTileBelowPos(&q, NULL, &fy);
        gy = fy / sc;
        h = t ? (w[1] - gy) / HM_A(lp) : -9.0f;    /* metres over the floor under it (-9: no floor = bank / rock) */
        if (!t || h < (pts[i][1] < 0.01f ? -0.10f : 0.05f)) { nb++; printf(SB ": clearance: hull point %u (%.2f %.2f %.2f m) %s %.2f m\n", i, lx, pts[i][1], lz, t ? "over floor by" : "over NO floor", h); }
        if (pts[i][1] >= 0.01f && h < worst) worst = t ? h : -9.0f;
    }
    for (s32 k = 0; k < 24; k++)
    {
        f32 a = k * 6.2831853f / 24.0f, w[3], fy = 0.0f;
        coord3d q;
        portSurbunkHeliLocalToWorld(HM_ROTOR_R * sinf(a), HM_HUB_Y, HM_HUB_Z + HM_ROTOR_R * cosf(a), w);
        q.x = w[0] * sc; q.y = (w[1] + 300.0f) * sc; q.z = w[2] * sc;
        if (!stanFindTileBelowPos(&q, NULL, &fy)) ro++;
    }
    (void)f; (void)r;
    if (envf("GE_SBCLR_SURVEY", 0.0f) != 0.0f)
    {   /* the same hull points for other yaws about Bond's start (the door GE_SBJUMP_DIST from it), log only */
        static s32 once;
        if (!once++)
            for (f32 yd = 80.0f; yd <= 150.1f; yd += 5.0f)
            {
                f32 y = yd / 57.29578f, ff[2] = { sinf(y), cosf(y) }, rr[2] = { -cosf(y), sinf(y) }, j = envf("GE_SBJUMP_DIST", 85.0f);
                f32 nx = -rr[0], nz = -rr[1], dx = SB_START_X - nx * j, dz = SB_START_Z - nz * j, cx, cz, g0 = 0.0f, w2 = 99.0f;
                coord3d q; s32 off = 0, ro2 = 0;
                cx = dx - ff[0] * s_doorFwd - nx * s_doorOut * 0.5f; cz = dz - ff[1] * s_doorFwd - nz * s_doorOut * 0.5f;
                q.x = cx * sc; q.y = 300.0f * sc; q.z = cz * sc;
                if (!stanFindTileBelowPos(&q, NULL, &g0)) { printf(SB ": clearance survey yaw %.0f: no floor at the centre\n", yd); continue; }
                for (u32 i = 0; i < sizeof pts / sizeof pts[0]; i++)
                {
                    f32 lx = pts[i][0], lz = pts[i][2], n = sqrtf(lx * lx + (lz - 1.5f) * (lz - 1.5f)), wx, wz, fy = 0.0f, h, a = HM_A(lp);
                    if (pts[i][1] < 0.01f) continue;
                    if (n > 0.01f) { lx += lx / n * mg; lz += (lz - 1.5f) / n * mg; }
                    wx = cx + ff[0] * lz * a - rr[0] * lx * a; wz = cz + ff[1] * lz * a - rr[1] * lx * a;
                    q.x = wx * sc; q.y = (g0 / sc + 300.0f) * sc; q.z = wz * sc;
                    if (!stanFindTileBelowPos(&q, NULL, &fy)) { off++; continue; }
                    h = (g0 / sc + pts[i][1] * a - fy / sc) / a;
                    if (h < w2) w2 = h;
                }
                for (s32 k = 0; k < 24; k++)
                {
                    f32 an = k * 6.2831853f / 24.0f, a = HM_A(lp), fy = 0.0f;
                    f32 lx = HM_ROTOR_R / lp * sinf(an), lz = HM_HUB_Z / lp + HM_ROTOR_R / lp * cosf(an);
                    q.x = (cx + ff[0] * lz * a - rr[0] * lx * a) * sc; q.y = (g0 / sc + 300.0f) * sc; q.z = (cz + ff[1] * lz * a - rr[1] * lx * a) * sc;
                    if (!stanFindTileBelowPos(&q, NULL, &fy)) ro2++;
                }
                printf(SB ": clearance survey yaw %.0f: centre %.0f %.0f, worst hull %.2f m, %d hull points over no floor, rotor tips off %d/24\n", yd, cx, cz, w2, off, ro2);
            }
    }
    printf(SB ": clearance: %d hull points short, worst %.2f m, rotor tips over no floor %d/24 (heli %.0f %.0f yaw %.1f deg)\n", nb, worst, ro, s_hx, s_hz, s_hyaw * 57.29578f);
    if (bad) *bad = nb;
    if (rotorOff) *rotorOff = ro;
    return worst;
}
static void pilotSpawn(void)
{
    f32 sc = get_room_data_float2(), fy = 0.0f, pad[3];
    coord3d q, pos;
    StandTile *t;
    PropRecord *np;
    ChrRecord *c;
    ModelAnimation *a = portAnimExtAnim(PORT_ANIMEXT_NATALYA_HELI_PILOT);   /* v4.3.2: hands on cyclic and collective */
    if (!a) a = portAnimExtAnim(PORT_ANIMEXT_GUARD_SIT_IDLE);
    if (chrGetNumFree() <= 0) { printf(SB ": natalya: no free chr slot\n"); I.pilotTries = 99; return; }
    q.x = s_hx * sc; q.y = I.padY + 100.0f * sc; q.z = s_hz * sc;
    t = stanFindTileBelowPos(&q, NULL, &fy);
    if (!t) { printf(SB ": natalya: no floor under the pad\n"); I.pilotTries = 99; return; }
    portSurbunkHeliLocalToWorld(HM_SEAT_X, HM_FLOOR_Y, HM_SEAT_Z, pad);
    pos.x = pad[0] * sc; pos.y = fy; pos.z = pad[2] * sc;
    /* v4.4.2 (Rudi 06:38): the stock helicopter pilot (body with its own helmeted head) flies the heli instead of
     * Natalya - same seat, same hands-on-controls loop (the guard skeleton is shared); GE_SBPILOT_NAT=1: Natalya */
    if (envf("GE_SBPILOT_NAT", 0.0f) != 0.0f)
        np = chrSpawnAtCoord(BODY_Natalya_Jungle_Fatigues, HEAD_Natalya_Jungle_Fatigues, &pos, t, portSurbunkHeliYaw(), (AIListRecord *)kPilotAi, 0x10);
    else
        np = chrSpawnAtCoord(BODY_Helicopter_Pilot, -1, &pos, t, portSurbunkHeliYaw(), (AIListRecord *)kPilotAi, 0x10);
    if (!np || !np->chr || !np->chr->model) { I.pilotRetry = 10; printf(SB ": natalya: spawn failed (try %d)\n", ++I.pilotTries); return; }
    c = np->chr; I.pilot = c; I.pilotNum = c->chrnum;
    c->padpreset1 = -1; c->chrpreset1 = -1;
    c->chrflags |= CHRFLAG_INVINCIBLE;   /* she waits with the heli */
    chrStopFiring(c);
    if (a)
    {
        modelSetAnimation(c->model, a, 0, 0.0f, 0.5f, 0.0f);
        portAnimExtStartLoop(c->model, a);
        c->actiontype = ACT_ANIM;
        c->act_anim.holdLastFrame = 0; c->act_anim.playSfx = 0; c->act_anim.idleOnEnd = 0;
        c->act_anim.noTranslate = 0;   /* the sit loop's root height (pelvis over the pad) must reach the body */
    }
    c->sleep = 0;
    natPlace();
    g_PortSbIntro[2] = c->chrnum + 1;
    printf(SB ": pilot (natalya slot) chr %d body %d at the controls (seat %.0f %.0f %.0f, t %.0f), idle %s\n", c->chrnum, (s32)c->bodynum, pad[0], pad[1], pad[2], I.t, a ? "sit loop" : "stock");
}
/* box test: Natalya's distance (authored, xz) from the seat pad of the heli now, her height error over the pad's floor
 * and whether she runs the seated loop */
f32 portSurbunkIntroNatCheck(f32 *dy, s32 *sitting)
{
    ChrRecord *c = pilot();
    f32 sc = get_room_data_float2(), pad[3], dx, dz;
    if (!c) return -1.0f;
    portSurbunkHeliLocalToWorld(HM_SEAT_X + envf("GE_SBNAT_X", 0.0f), HM_FLOOR_Y + NAT_SEAT_PAD, HM_SEAT_Z + envf("GE_SBNAT_Z", 0.0f), pad);
    dx = c->prop->pos.x / sc - pad[0]; dz = c->prop->pos.z / sc - pad[2];
    if (dy && c->model)
    {   /* the body as drawn: its root (the pelvis) over the seat pad (the sit loop holds it ~0.1 m over the pad) */
        coord3d o; getsuboffset(c->model, &o);
        *dy = c->manground / sc - (pad[1] - HM_A(NAT_SEAT_PAD));
        printf(SB ": natalya: root %.1f, pad %.1f, floor %.1f (manground), snow %.1f\n", o.y / sc, pad[1], c->manground / sc, I.natG0 / sc);
    }
    if (sitting) *sitting = !c->model ? 0 : c->model->anim == portAnimExtAnim(PORT_ANIMEXT_NATALYA_HELI_LOOK) ? 2 : c->model->anim == portAnimExtAnim(PORT_ANIMEXT_NATALYA_HELI_PILOT) ? 1 : 0;
    return sqrtf(dx * dx + dz * dz);
}
void portSurbunkIntroNatHead(f32 out[3]) { portSurbunkHeliLocalToWorld(HM_SEAT_X, HM_FLOOR_Y + 1.25f * HM_L_PER_M, HM_SEAT_Z, out); }
/* the Sniper Rifle (Surface's start loadout holds it back): from Natalya, once, when Bond has landed and has control */
static void rifleGive(void)
{
    static char msg[] = "Pilot: Your rifle, 007 - eight rounds. I'll keep the rotor warm.";
    if (I.gave) return;
    I.gave = 1; g_PortSbIntro[3]++;
    bondinvAddInvItem(ITEM_SNIPERRIFLE);
    give_cur_player_ammo(AMMO_RIFLE, get_ammo_count_for_weapon(ITEM_SNIPERRIFLE) + 8);
    hudmsgTopShow(msg);
    sndPlaySfx(g_musicSfxBufferPtr, PICKUP_GUN_SFX, NULL);
    printf(SB ": Sniper Rifle + 8 rounds from the pilot (given %d)\n", g_PortSbIntro[3]);
}
/* chrprop.c bond_interact_object (B / use): at the cockpit door, a word from Natalya (the rifle is only given once) */
s32 portSurbunkIntroUse(void)
{
    ChrRecord *c = pilot();
    PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    f32 sc, dx, dz, d;
    static char msg[] = "Pilot: Go, 007. I'll be right here.";
    if (!portSurbunkIntroOn() || !c || !bp || g_CameraMode != CAMERAMODE_FP) return 0;
    sc = get_room_data_float2();
    dx = (c->prop->pos.x - bp->pos.x) / sc; dz = (c->prop->pos.z - bp->pos.z) / sc;
    d = sqrtf(dx * dx + dz * dz);
    if (d > 210.0f) return 0;   /* by the cockpit (she sits behind the glass) */
    I.talked++;
    if (!I.gave) rifleGive();
    else { hudmsgTopShow(msg); printf(SB ": natalya talk %d (rifle already given)\n", I.talked); }
    return 1;
}
/* bondview2.c swirl: hold the stock swirl clock near its end (remaining ticks) until Bond has landed and stood */
s32 portSurbunkIntroSwirlHold(f32 remaining)
{
    if (!portSurbunkIntroOn() || !I.swirl || remaining > envf("GE_SBSWIRL_HOLDAT", 75.0f)) return 0;
    if (I.seq > 1500.0f) return 0;   /* safety */
    return I.doneT < envf("GE_SBSWIRL_STAND", 45.0f);
}
/* port_surbunk.c portSurbunkFrame: the hatch, the jump, the pilot */
void portSurbunkIntroTick(void)
{
    f32 dt = g_GlobalTimerDelta;
    if (!portSurbunkIntroOn()) return;
    if (I.swirl && g_CurrentPlayer && g_CurrentPlayer->bodyModel)
    {
        f32 h0 = I.hatch;
        I.hatch += dt / envf("GE_SBHATCH_T", 34.0f);
        if (h0 == 0.0f && I.hatch > 0.0f && envf("GE_SBHATCH_ON", 0.0f) != 0.0f) sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_OPEN_SFX, NULL);   /* only with the (debug) sliding panel */
        {
            static s32 lg;
            if ((lg++ % 10) == 0)
            {
                coord3d o; f32 sc = get_room_data_float2();
                getsuboffset(g_CurrentPlayer->bodyModel, &o);
                { ChrRecord *cc = g_CurrentPlayer->prop->chr;
                printf(SB ": jump: hatch %.2f frame %.1f body %.1f %.1f %.1f chr %d ground %.1f man %.1f flags %x hatchdraw %d/%d\n", I.hatch, modelGetAnimFrame(g_CurrentPlayer->bodyModel), o.x / sc, o.y / sc, o.z / sc,
                       cc != NULL, cc ? cc->ground / sc : 0.0f, cc ? cc->manground / sc : 0.0f, cc ? (u32) cc->chrflags : 0u, s_hdDrawn, s_hdCalls); }
            }
        }
        {   /* v4.3.1: the jump runs on the intro clock, not the anim rate (which follows the render rate): Bond gathers
             * himself from GE_SBJUMP_AT of the door slide, pushes off (frame JA) at GE_SBBEAT_PUSH and touches the snow
             * (JB) at GE_SBBEAT_LAND - the sound design's 10.4 s / 11.2 s - then stands up at GE_SBJUMP_FPS */
            f32 at = I.cabin ? 0.0f : envf("GE_SBJUMP_AT", 0.5f);
#define t0 I.jt0
            if (I.cabin ? t0 < 0.0f : (I.hatch >= at && h0 < at))
            {
                t0 = s_clk / 60.0f;
                modelSetAnimPlaySpeed(g_CurrentPlayer->bodyModel, 0.0f, 0.0f);
                printf(SB ": intro: Bond starts the jump (hatch %.2f, clock %.2f s)\n", I.hatch, t0);
            }
            if (!I.cabin && h0 < at && I.hatch < at) t0 = -1.0f;
            if (t0 >= 0.0f && I.ownAnim && !I.landSwap)
            {
                Model *bm = g_CurrentPlayer->bodyModel;
                ModelAnimation *ca = bm->anim;
                f32 el = s_clk / 60.0f, tp = envf("GE_SBBEAT_PUSH", 10.4f), tl = envf("GE_SBBEAT_LAND", 11.2f), air = tl - tp, fr;
                f32 ja = jA(), jb = jB(), last = ca ? (f32)ca->unk04 - 1.0f : 76.0f;
                if (air < 0.3f) air = 0.3f;
                if (tp - t0 < 0.6f) { tp = t0 + 0.6f; }   /* late (the intro started late): keep the gather readable */
                tl = tp + air;
                if (I.cabin)
                {   /* stands (f0-15) until the step, which starts (ja-15)/30 s before the push-off; the door must be open */
                    f32 ts = tp - (ja - CAB_STEP0) / 30.0f;
                    if (ts - t0 < 0.3f) { ts = t0 + 0.3f; tp = ts + (ja - CAB_STEP0) / 30.0f; tl = tp + air; }
                    fr = el < ts ? CAB_STEP0 * (el - t0) / (ts - t0) : el < tp ? CAB_STEP0 + (ja - CAB_STEP0) * (el - ts) / (tp - ts)
                       : el < tl ? ja + (jb - ja) * (el - tp) / air : jb + (el - tl) * envf("GE_SBJUMP_FPS", 30.0f);
                    if (I.hatch < 0.9f && fr > CAB_STEP0) fr = CAB_STEP0;
                    {   static s32 st; if (fr < 1.0f) st = 0;
                        if (!st && fr > CAB_STEP0) { st = 1; printf(SB ": beat: Bond steps to the door (clock %.2f s)\n", el); } }
                }
                else
                fr = el < tp ? ja * (el - t0) / (tp - t0) : el < tl ? ja + (jb - ja) * (el - tp) / air : jb + (el - tl) * envf("GE_SBJUMP_FPS", 26.0f);
                if (fr > last - 1.0f) fr = last - 1.0f;   /* v4.3.2: under the anim end (93): chrlvTickBondIntro would swap in the stock stand/kneel at the end frame (Bond popped back) */
                if (fr < 0.0f) fr = 0.0f;
                modelSetAnimFrame(bm, fr);
                animRootFix(bm);
            }
        }
#undef t0
        if (I.hatch >= 1.0f) { I.hatch = 1.0f; if (h0 < 1.0f) printf(SB ": intro: hatch open (clock %.2f s)\n", s_clk / 60.0f); }
        I.seq += dt;
        jumpHeight();
        if (I.cabin && !I.landSwap)
        {   /* the step from the cabin to the sill (frames 15-26), the body's xz carried along */
            Model *m = g_CurrentPlayer->bodyModel;
            f32 fr = modelGetAnimFrame(m), u, sc = get_room_data_float2();
            coord3d o;
            if (fr < jA())
            {
                u = sm(CAB_STEP0, CAB_STEP1, fr);
                getsuboffset(m, &o);
                o.x = (I.p0[0] + (I.from[0] - I.p0[0]) * u) * sc;
                o.z = (I.p0[1] + (I.from[1] - I.p0[1]) * u) * sc;
                setsuboffset(m, &o);
            }
        }
        if (I.hatch >= 1.0f)
        {   /* the leap: off the deck (frame JA) and out to Bond's start (frame JB), the body's xz carried along */
            Model *m = g_CurrentPlayer->bodyModel;
            f32 fr = modelGetAnimFrame(m), ja = jA(), jb = jB(), u, sc = get_room_data_float2();
            coord3d o;
            u = I.landSwap ? 1.0f : (fr <= ja ? 0.0f : fr >= jb ? 1.0f : (fr - ja) / (jb - ja));
            {   static s32 beat; if (I.seq < 2.0f) beat = 0;
                if (beat == 0 && fr > ja) { beat = 1; printf(SB ": beat: push-off (frame %.1f, clock %.2f s)\n", fr, s_clk / 60.0f); }
                if (beat == 1 && fr >= jb) { beat = 2; printf(SB ": beat: touch-down in the snow (frame %.1f, clock %.2f s)\n", fr, s_clk / 60.0f); } }
            u = 1.0f - (1.0f - u) * (1.0f - u);   /* ease-out: out of the door (under its low top) before he straightens up */
            getsuboffset(m, &o);
            o.x = (I.from[0] + (I.to[0] - I.from[0]) * u) * sc;
            o.z = (I.from[1] + (I.to[1] - I.from[1]) * u) * sc;
            setsuboffset(m, &o);
            {   /* optional landing anim (GE_SBLAND_ANIM = an ext anim id, e.g. 56 ROPE_LAND from GE_SBLAND_F0) */
                s32 la = (s32)envf("GE_SBLAND_ANIM", 0.0f);
                if (la > 0 && !I.landSwap && fr >= jb && portAnimExtAnim(la))
                {
                    modelSetAnimation(m, portAnimExtAnim(la), 0, envf("GE_SBLAND_F0", 30.0f), envf("GE_SBJUMP_SPEED", 1.05f), 4.0f);
                    modelSetAnimEndFrame(m, envf("GE_SBLAND_F1", 70.0f));
                    I.landSwap = 1;
                    printf(SB ": intro: landing anim %d from frame %.0f\n", la, envf("GE_SBLAND_F0", 30.0f));
                }
            }
            {
                ModelAnimation *ca = m->anim;
                f32 end = I.landSwap ? envf("GE_SBLAND_F1", 70.0f) - 1.0f : (ca ? (f32)ca->unk04 - 2.0f : 76.0f);
                if (modelGetAnimFrame(m) >= end) I.doneT += dt;
            }
        }
    }
    if (g_CameraMode != CAMERAMODE_FP) return;
    if (I.hatch < 1.0f) I.hatch = 1.0f;   /* intro skipped */
    if (!I.stripped)
    {   /* the Sniper Rifle of Surface's start loadout comes from the pilot instead (its rounds stay) */
        I.stripped = 1;
        if (bondinvItemAvailable(ITEM_SNIPERRIFLE) && getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_SNIPERRIFLE)
        { bondinvRemoveItemByID(ITEM_SNIPERRIFLE); printf(SB ": start loadout: Sniper Rifle held back for the pilot\n"); }
    }
    rifleGive();   /* v4.3.1: Natalya's rifle the moment Bond has landed and has control (after the loadout strip) */
}

/* ------------------------------------------------------------------ the hatch panel */
/* A sliding door on the cabin opening (the model has none): a dark olive panel with a window, closed in flight, slid
 * back along the hull (as on the real transport) when Bond opens it. World quads after the room pass, as the rappel
 * rope; drawn from both sides. */
#define FXS 4.0f
extern Mtx *dynAllocateMatrix(void);
static Vtx s_hv[2][4 * 8];

static s32 s_hvBuf;
s32 g_PortSbHatchQuads;
static void quad(Vtx *v, const f32 P[4][3], const f32 o[3], u8 r, u8 g, u8 b)
{
    for (s32 q = 0; q < 4; q++)
    {
        for (s32 i = 0; i < 3; i++) v[q].v.ob[i] = (s16)((P[q][i] - o[i]) * FXS);
        v[q].v.flag = 0; v[q].v.tc[0] = v[q].v.tc[1] = 0;
        v[q].v.cn[0] = r; v[q].v.cn[1] = g; v[q].v.cn[2] = b; v[q].v.cn[3] = 255;
    }
}
Gfx *portSurbunkHatchDraw(Gfx *gdl)
{
    PropRecord *bp;
    s32 room, nq = 0;
    f32 o[3], sc, hx, hy, hz, f[2], r[2], side, w, h, f0, slide, y0, out;
    Vtx *v;
    Mtx *m; f32 mf[4][4];
    s_hdCalls++;
    if (!portSurbunkIntroOn() || !g_CurrentPlayer || !(bp = g_CurrentPlayer->prop) || !bp->stan) return gdl;
    if (!I.air) return gdl;
    /* v4.3: off by default - the model's own cabin opening is used (open doors, dark cabin card), and these world quads
     * do not depth-sort against the heli prop */
    if (envf("GE_SBHATCH_ON", 0.0f) == 0.0f) return gdl;
    sc = get_room_data_float2();
    room = bp->stan->room;
    (void) room;
    heliNow(&hx, &hy, &hz);
    o[0] = hx; o[1] = hy; o[2] = hz;   /* the vertices relative to the heli (authored x FXS) */
    heliAxes(f, r);
    side = s_doorSide * (s_doorOut * 0.5f + envf("GE_SBHATCH_GAP", 1.2f));
    w = envf("GE_SBHATCH_W", 58.0f * s_k); h = envf("GE_SBHATCH_H", 46.0f * s_k);
    f0 = s_doorFwd - w * 0.5f;                                   /* rear edge when closed */
    slide = w * envf("GE_SBHATCH_SLIDE", 0.95f) * sm(0.0f, 1.0f, I.hatch);
    y0 = hy - I.y0 / sc + s_doorH + envf("GE_SBHATCH_Y", 1.0f);   /* deck height over the pad, the heli's own height added */
    out = 0.0f;
    v = s_hv[s_hvBuf]; s_hvBuf ^= 1;
    {   /* panel (2 quads round a window), window glass */
        f32 a = f0 - slide, b = a + w, wa = a + w * 0.30f, wb = a + w * 0.72f, wy0 = y0 + h * 0.52f, wy1 = y0 + h * 0.86f;
        f32 seg[4][4] = { { a, b, y0, wy0 }, { a, b, wy1, y0 + h }, { a, wa, wy0, wy1 }, { wb, b, wy0, wy1 } };
        for (s32 k = 0; k < 4; k++)
        {
            f32 P[4][3];
            f32 u0 = seg[k][0], u1 = seg[k][1], yy0 = seg[k][2], yy1 = seg[k][3];
            P[0][0] = hx + f[0] * u0 + r[0] * (side + out); P[0][1] = yy0; P[0][2] = hz + f[1] * u0 + r[1] * (side + out);
            P[1][0] = hx + f[0] * u1 + r[0] * (side + out); P[1][1] = yy0; P[1][2] = hz + f[1] * u1 + r[1] * (side + out);
            P[2][0] = P[1][0]; P[2][1] = yy1; P[2][2] = P[1][2];
            P[3][0] = P[0][0]; P[3][1] = yy1; P[3][2] = P[0][2];
            quad(&v[nq * 4], P, o, k < 2 ? 34 : 30, k < 2 ? 40 : 36, k < 2 ? 30 : 27);
            nq++;
        }
        {   /* the glass: dark blue-grey */
            f32 P[4][3];
            P[0][0] = hx + f[0] * wa + r[0] * (side + out); P[0][1] = wy0; P[0][2] = hz + f[1] * wa + r[1] * (side + out);
            P[1][0] = hx + f[0] * wb + r[0] * (side + out); P[1][1] = wy0; P[1][2] = hz + f[1] * wb + r[1] * (side + out);
            P[2][0] = P[1][0]; P[2][1] = wy1; P[2][2] = P[1][2];
            P[3][0] = P[0][0]; P[3][1] = wy1; P[3][2] = P[0][2];
            quad(&v[nq * 4], P, o, 58, 66, 78);
            nq++;
        }
        {   /* the handle: a light strip near the front edge */
            f32 P[4][3], ha = b - w * 0.12f, hb = b - w * 0.08f, hy0 = y0 + h * 0.36f, hy1 = y0 + h * 0.46f, so = side + out + 0.4f * s_doorSide;
            P[0][0] = hx + f[0] * ha + r[0] * so; P[0][1] = hy0; P[0][2] = hz + f[1] * ha + r[1] * so;
            P[1][0] = hx + f[0] * hb + r[0] * so; P[1][1] = hy0; P[1][2] = hz + f[1] * hb + r[1] * so;
            P[2][0] = P[1][0]; P[2][1] = hy1; P[2][2] = P[1][2];
            P[3][0] = P[0][0]; P[3][1] = hy1; P[3][2] = P[0][2];
            quad(&v[nq * 4], P, o, 120, 120, 112);
            nq++;
        }
    }
    if (envf("GE_SBHATCH_FAR", 1.0f) != 0.0f)
    {   /* the far side's door, closed: the cabin reads as a dark interior, not a window onto the snow behind */
        f32 P[4][3], fs = -side - s_doorSide * envf("GE_SBHATCH_FARIN", 2.0f), a = f0 - w * envf("GE_SBHATCH_FARA", 0.06f), b = f0 + w * envf("GE_SBHATCH_FARB", 1.8f);
        P[0][0] = hx + f[0] * a + r[0] * fs; P[0][1] = y0 - 1.0f; P[0][2] = hz + f[1] * a + r[1] * fs;
        P[1][0] = hx + f[0] * b + r[0] * fs; P[1][1] = y0 - 1.0f; P[1][2] = hz + f[1] * b + r[1] * fs;
        P[2][0] = P[1][0]; P[2][1] = y0 + h * 1.04f; P[2][2] = P[1][2];
        P[3][0] = P[0][0]; P[3][1] = y0 + h * 1.04f; P[3][2] = P[0][2];
        quad(&v[nq * 4], P, o, 22, 25, 20);
        nq++;
    }
    g_PortSbHatchQuads = nq; s_hdDrawn++;
    m = dynAllocateMatrix();
    if (!m) return gdl;
    {   /* heli-relative authored x FXS -> world (scaled) -> the current camera (the swirl / cinema camera too: the room
         * matrices are the first-person view's, which is why the quads never showed in the intro) */
        f32 l[4][4], *cm = &camGetWorldToScreenMtxf()->m[0][0];
        for (s32 i = 0; i < 4; i++) for (s32 j = 0; j < 4; j++) l[i][j] = 0.0f;
        l[0][0] = l[1][1] = l[2][2] = sc / FXS; l[3][3] = 1.0f;
        l[3][0] = o[0] * sc; l[3][1] = o[1] * sc; l[3][2] = o[2] * sc;
        for (s32 i = 0; i < 4; i++) for (s32 j = 0; j < 4; j++) { f32 a = 0.0f; for (s32 k = 0; k < 4; k++) a += l[i][k] * cm[k * 4 + j]; mf[i][j] = a; }
    }
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4])m);
    {
        Mtx *id = dynAllocateMatrix(); f32 fi[4][4];
        if (!id) return gdl;
        for (s32 i = 0; i < 4; i++) for (s32 j = 0; j < 4; j++) fi[i][j] = 0.0f; fi[0][0] = fi[1][1] = fi[2][2] = fi[3][3] = 1.0f;
        matrix_4x4_f32_to_s32(fi, (s32 (*)[4])id);
        gSPMatrix(gdl++, osVirtualToPhysical(id), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
    }
    /* the prop pass's projection: its depth range is the one the heli model was drawn with (the BG projection's is
     * not comparable, and the hull would cover the quads everywhere) */
    gSPMatrix(gdl++, osVirtualToPhysical((void *)currentPlayerGetProjectionMatrix()), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_TEXTURE_GEN | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    gSPVertex(gdl++, osVirtualToPhysical(&v[0]), nq * 4 > 16 ? 16 : nq * 4, 0);
    for (s32 k = 0; k < nq && k < 4; k++) gSP2Triangles(gdl++, k * 4, k * 4 + 1, k * 4 + 2, 0, k * 4, k * 4 + 2, k * 4 + 3, 0);
    if (nq > 4)
    {
        gSPVertex(gdl++, osVirtualToPhysical(&v[16]), (nq - 4) * 4, 0);
        for (s32 k = 0; k < nq - 4; k++) gSP2Triangles(gdl++, k * 4, k * 4 + 1, k * 4 + 2, 0, k * 4, k * 4 + 2, k * 4 + 3, 0);
    }
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    gSPPopMatrix(gdl++, G_MTX_MODELVIEW);
    gSPMatrix(gdl++, osVirtualToPhysical((void *)get_BONDdata_field_10E0()), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    return gdl;
}
