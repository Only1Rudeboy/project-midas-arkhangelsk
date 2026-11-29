/**
 * port_pitongun.c - v-piton: the Piton Gun (ITEM_PITONGUN, 36) as a working
 * "Grapple Laser", made to feel like a stock weapon.
 *
 *  - stats: the watch laser's (damage, held fire, energy use) with the PP7's
 *    hand position and play; one-handed, no dual wield. Held fire 4x the
 *    watch laser's rate (GM-22 t944u: 2400 instead of 600 RPM, portPitonRefire).
 *  - ammo: its own ammo type AMMO_PITON (the watch laser's charge stays
 *    separate), max 1000 = one full charge like the watch laser's 1000; a
 *    piton gun pickup or drop fills the charge to max. The HUD uses the
 *    watch laser's ammo icon.
 *  - beam: the watch laser's hit-scan + beam pipeline (gunfire.c hooks), but a
 *    steady green laser (GM-22; v0.3.1 film teal before) from the model's
 *    muzzle to the hit point for as long as the trigger is held (no flicker,
 *    no random tint); out at once on release or a weapon switch.
 *  - no bullet holes (GM-22): explosion.c drops every bullet-hole decal of a
 *    Piton Gun round (portPitonImpactBlock); damage and hits unchanged.
 *  - watch: upper "Grapple Laser" (own LGUN slot), lower the ROM's
 *    "Piton Gun" (GUN_STR_59); watch / equip positions set below.
 *  - drops: Bond's death drop and the MP third-person model use
 *    PchrpitongunZ (player.c getPropForHeldItem).
 *  - glove: midas.ini [display] piton_gloves (Port Options "Piton Gun Gloves",
 *    default off = Bond's own hand) makes port_models.c load
 *    Data/Models/pitongun_glove.obj instead of pitongun.obj (fallback: the
 *    standard OBJ); it applies on the next weapon load.
 *
 * GE_PITONGUN=0 turns all of it off (the ROM piton gun: flare-style grenade).
 * Harness builds (MIDAS_DEV_HARNESS, port_dev.h) only:
 * GE_PITONGUN_GIVE=1 puts the gun (full charge) in Bond's inventory each stage;
 * GE_PITONCHECK=1 prints the item table check at start-up and exits
 * (=2: print and continue); GE_PITONLOG=1 logs the first beams.
 */
#include <stdio.h>
#include <stdlib.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/gun.h"
#include "game/bondview.h"
#include "game/player.h"
#include "game/bondinv.h"
#include "game/matrixmath.h"
#include "assets/obseg/text/LgunE.h"
#include "port_dev.h" /* PORT_DEV_ENV: the dev switches exist only in harness builds */

extern int   strcmp(const char *, const char *);
extern void *memcpy(void *, const void *, size_t);
extern int   portSwitch(const char *key);                 /* port_switches.c */
extern s32   portModelMuzzle(const char *base, f32 *out); /* port_models.c */
extern s32   check_cur_player_ammo_amount_in_inventory(AMMOTYPE type);
extern s32   bondinvHasInvItem(ITEM_IDS item);
extern s32   getPlayerCount(void);

extern WeaponStats watchlaser_stats;
extern WeaponStats wppk_stats;
extern WeaponStats pitongun_stats;
extern GunModelFileRecord gitem_structs[];
extern AmmoStats ammo_related[];

#define PITON_MAXAMMO     1000
#define PITON_TEXT_SLOT   0x3E0   /* LGUN: past the bank's 0xDF strings, served by portPitonLang */
#define PITON_BEAM_IDLE   8       /* fields without a shot before the beam goes out (held refire is ~4) */
#define PITON_BEAM_RADIUS 4.0f    /* the watch laser's is 10 */
#define PITON_TRACER_PULL 26.0f   /* GM-22: chrprop.c / propobj.c set the tracer target this far before the hit */

static s32 s_On = -1;
static s32 s_Done;

s32 portPitonOn(void)
{
    if (s_On < 0)
    {
        const char *e = getenv("GE_PITONGUN");
        s_On = !(e != NULL && e[0] == '0');
    }
    return s_On;
}

/** the piton gun with the laser behaviour (every hook asks this first) */
s32 portPitonLaser(s32 item)
{
    return item == ITEM_PITONGUN && portPitonOn();
}

s32 portPitonGlove(void)
{
    const char *e = getenv("GE_PITON_GLOVE");
    if (e != NULL && e[0] != 0) return e[0] != '0';
    return portSwitch("piton_gloves") > 0;
}

/* hq_mode pairs: <base>.obj is the low-poly mesh (HQ Mode = Original), <base>_hq.obj
 * the dense one (HQ Mode = HQ); a missing _hq file falls back to <base>.obj.
 * The world props (chr*) and the held models (G*Z) of the three mines and the
 * door decoder. port_models.c portModelHqLive swaps loaded ones on a switch.
 * A row may draw OBJs named after something else (column 1/2 instead of the
 * model's base name) and only on one level (ark = Arkhangelsk only): the bomb
 * case is the 6-minute bomb there (port_bomb6m.c), the stock case elsewhere.
 * GM-24: ark 2 = single player in Facility / Runway / Arkhangelsk only - the white gas canisters
 * (bottling tanks, single drums, drum clusters) become Rudi's canister (build_canisters.py); elsewhere
 * (multiplayer, other levels) they stay the stock models. */
#define PORT_HQ_OBJS 12
static const struct { const char *base, *lq, *hq; s32 ark; } kHqObj[PORT_HQ_OBJS] = {
    { "chrremotemine", "chrremotemine", "chrremotemine_hq", 0 }, { "remotemine", "remotemine", "remotemine_hq", 0 },
    { "chrtimedmine",  "chrtimedmine",  "chrtimedmine_hq", 0 },  { "timedmine",  "timedmine",  "timedmine_hq", 0 },
    { "chrproximitymine", "chrproximitymine", "chrproximitymine_hq", 0 }, { "proximitymine", "proximitymine", "proximitymine_hq", 0 },
    { "chrdoordecoder", "chrdoordecoder", "chrdoordecoder_hq", 0 }, { "doordecoder", "doordecoder", "doordecoder_hq", 0 },
    { "chrbombcase", "chrbomb6m", "chrbomb6m_hq", 1 }, { "bombcase", "bomb6m", "bomb6m_hq", 1 },
    /* GM-28 #4 (Rudi t979u): the bottling tanks are the stock tank model again - only drums / drum clusters swap */
    { "gasbarrel", "ge_canister_barrel", "ge_canister_barrel_hq", 2 },
    { "gasbarrels", "ge_canister_barrels", "ge_canister_barrels_hq", 2 },
};
/* GM-24: the canister rows (ark 2) - single player in Facility, Runway or Arkhangelsk */
static s32 canisterLevel(void)
{
    extern s32 portArkLive(void);
    extern LEVELID bossGetStageNum(void);
    LEVELID lv;
    if (getPlayerCount() != 1) return 0;
    if (portArkLive()) return 1;
    lv = bossGetStageNum();
    return lv == LEVELID_FACILITY || lv == LEVELID_RUNWAY;
}

static s32 hqRow(const char *base)
{
    extern s32 portArkLive(void);
    s32 i;
    if (base == NULL) return -1;
    for (i = 0; i < PORT_HQ_OBJS; i++)
        if (strcmp(base, kHqObj[i].base) == 0)
            return (!kHqObj[i].ark || (kHqObj[i].ark == 2 ? canisterLevel() : portArkLive())) ? i : -1;
    return -1;
}

/** port_models.c (GM-26): 1 = <base> is one of the mod's content models on this level (an ark row of kHqObj: the
 *  6-minute bomb, the finale canisters) - loaded even with hd_models=0 */
s32 portModelContentRow(const char *base)
{
    s32 i = hqRow(base);
    return i >= 0 && kHqObj[i].ark != 0;
}

/** port_models.c: 1 = <base> has an hq_mode pair (kHqObj) and swaps live */
s32 portModelHqSwitchable(const char *base)
{
    return hqRow(base) >= 0;
}

/** port_models.c (live swap): the low-poly OBJ name of a switchable model,
 *  "<name>" for Data/Models/<name>.obj / <name>_hq.obj; NULL = not switchable */
const char *portModelHqLqName(const char *base)
{
    s32 i = hqRow(base);
    return i >= 0 ? kHqObj[i].lq : NULL;
}

/** port_models.c: the OBJ to try for a model base name, NULL = <base>.obj */
const char *portModelVariant(const char *base)
{
    extern s32 portArkLive(void);
    /* v0.3.1: the Arkhangelsk laser plate (the Train hatch's model) - own steel plate, Arkhangelsk only */
    if (strcmp(base, "hatchdoor") == 0 && portArkLive()) return "ark_plate";
    if (portPitonOn() && strcmp(base, "pitongun") == 0 && portPitonGlove()) return "pitongun_glove";
    /* mine props (port_mineprops.c), the door decoder and (Arkhangelsk) the
     * 6-minute bomb: the dense meshes with hq_mode, else the low-poly OBJ */
    {
        extern s32 portHqMode(void);
        s32 i = hqRow(base);
        if (i >= 0)
        {
            if (portHqMode()) return kHqObj[i].hq;
            return strcmp(kHqObj[i].lq, base) != 0 ? kHqObj[i].lq : NULL;
        }
    }
    return NULL;
}

void portPitonInit(void)
{
    WeaponStats *s = &pitongun_stats;
    GunModelFileRecord *g = &gitem_structs[ITEM_PITONGUN];

    if (s_Done || !portPitonOn()) return;
    s_Done = 1;

    /* the watch laser's weapon: damage, rates, sound, recoil, noise */
    memcpy(s, &watchlaser_stats, sizeof(*s));
    /* held like the PP7 */
    s->PosX = wppk_stats.PosX; s->PosY = wppk_stats.PosY; s->PosZ = wppk_stats.PosZ;
    s->PlayX = wppk_stats.PlayX; s->PlayY = wppk_stats.PlayY; s->PlayZ = wppk_stats.PlayZ;
    s->AmmoType = AMMO_PITON;
    s->MagSize = PITON_MAXAMMO;
    s->BitFlags &= ~(u32) (WEAPONSTATBITFLAG_MIRROR_DUAL | WEAPONSTATBITFLAG_DUAL_WIELD_ALTERNATING_FIRE);

    ammo_related[AMMO_PITON].MaxAmmo = PITON_MAXAMMO;
    if (ammo_related[AMMO_PITON].IconImage == 0)
    {
        ammo_related[AMMO_PITON].IconImage = ammo_related[AMMO_WATCH_LASER].IconImage;
        ammo_related[AMMO_PITON].IconYOffset = ammo_related[AMMO_WATCH_LASER].IconYOffset;
    }

    g->upper_watch_text = (u16) getStringID(LGUN, PITON_TEXT_SLOT);
    g->watch_pos_x = 40.0f; g->watch_pos_y = 110.0f; g->watch_pos_z = 760.0f;
    g->x_rotation = 0.0f; g->y_rotation = 0.0f;
    g->equip_watch_x = 110.0f; g->equip_watch_y = 20.0f; g->equip_watch_z = 520.0f;
}

/* -------------------------------------------------------- item check --- */

static s32 pitonCheck(void)
{
    const WeaponStats *s = &pitongun_stats, *w = &watchlaser_stats;
    const GunModelFileRecord *g = &gitem_structs[ITEM_PITONGUN];
    s32 bad = 0;
#define CHK(cond, what) do { s32 ok_ = (cond) ? 1 : 0; bad += !ok_; printf("pitoncheck: %-44s %s\n", what, ok_ ? "ok" : "FAIL"); } while (0)
    printf("pitoncheck: item %d stats pos %.1f %.1f %.1f ammo %d max %u mag %d flags %08x\n", ITEM_PITONGUN,
           (double) s->PosX, (double) s->PosY, (double) s->PosZ, (int) s->AmmoType,
           (unsigned) ammo_related[AMMO_PITON].MaxAmmo, (int) s->MagSize, (unsigned) s->BitFlags);
    printf("pitoncheck: watch %.0f %.0f %.0f rot %.0f %.0f equip %.0f %.0f %.0f text %#x/%#x \"%s\"\n",
           (double) g->watch_pos_x, (double) g->watch_pos_y, (double) g->watch_pos_z, (double) g->x_rotation,
           (double) g->y_rotation, (double) g->equip_watch_x, (double) g->equip_watch_y, (double) g->equip_watch_z,
           (unsigned) g->upper_watch_text, (unsigned) g->lower_watch_text, "Grapple Laser");
    CHK(g->item_weapon_stats == &pitongun_stats, "record 36 uses pitongun_stats");
    CHK(s->PosX == 11.0f && s->PosY > -20.81f && s->PosY < -20.79f && s->PosZ == -33.5f, "hand position = PP7 (11, -20.8, -33.5)");
    CHK(g->watch_pos_x == 40.0f && g->watch_pos_y == 110.0f && g->watch_pos_z == 760.0f, "watch_pos (40, 110, 760)");
    CHK(g->x_rotation == 0.0f && g->y_rotation == 0.0f, "watch rotation (0, 0)");
    CHK(g->equip_watch_x == 110.0f && g->equip_watch_y == 20.0f && g->equip_watch_z == 520.0f, "equip_watch (110, 20, 520)");
    CHK(g->upper_watch_text == getStringID(LGUN, PITON_TEXT_SLOT), "upper text = Grapple Laser slot");
    CHK(g->lower_watch_text == getStringID(LGUN, GUN_STR_59_PITONGUN_LF), "lower text = GUN_STR_59 Piton Gun");
    CHK(s->DestructionAmount == w->DestructionAmount && s->AutomaticFiringRate == w->AutomaticFiringRate &&
        s->SingleFiringRate == w->SingleFiringRate && s->Sound == w->Sound, "damage / fire rate / sound = watch laser");
    CHK(s->AmmoType == AMMO_PITON && w->AmmoType == AMMO_WATCH_LASER, "own ammo type, watch laser's untouched");
    CHK(ammo_related[AMMO_PITON].MaxAmmo == PITON_MAXAMMO && ammo_related[AMMO_WATCH_LASER].MaxAmmo == 1000, "max ammo 1000 / watch laser 1000");
    CHK(!(s->BitFlags & WEAPONSTATBITFLAG_MIRROR_DUAL) && (s->BitFlags & WEAPONSTATBITFLAG_ONLY_1_HANDED), "one-handed, no dual wield");
    CHK(wppk_stats.PosX == 11.0f && watchlaser_stats.PosX == -2.0f && wppk_stats.AmmoType == AMMO_9MM, "PP7 / watch laser stats unchanged");
    CHK(gitem_structs[ITEM_WATCHLASER].item_weapon_stats == &watchlaser_stats &&
        gitem_structs[ITEM_FLAREPISTOL].item_weapon_stats != &pitongun_stats, "other records unchanged");
    {   /* the "Piton Gun Gloves" option (port_options.c sOpts -> port_switches.c) */
        extern s32 portOptFind(const char *key);
        extern s32 portOptGet(s32 i);
        extern const char *portOptValueText(s32 i);
        extern s32 portSwitchOptionSet(const char *key, s32 value);
        const s32 o = portOptFind("piton_gloves");
        s32 on, off;
        CHK(o >= 0 && portSwitch("piton_gloves") == 0 && portOptGet(o) == 0 && strcmp(portOptValueText(o), "Off\n") == 0 && !portPitonGlove(),
            "option piton_gloves: row, default Off");
        portSwitchOptionSet("piton_gloves", 1);
        on = portOptGet(o) == 1 && strcmp(portOptValueText(o), "On\n") == 0 && portPitonGlove() == (getenv("GE_PITON_GLOVE") ? portPitonGlove() : 1) &&
             strcmp(portModelVariant("pitongun") ? portModelVariant("pitongun") : "", "pitongun_glove") == 0;
        portSwitchOptionSet("piton_gloves", 0);
        off = portOptGet(o) == 0 && portModelVariant("pitongun") == NULL && portModelVariant("wppk") == NULL;
        CHK(on && off, "option piton_gloves: On -> pitongun_glove, Off -> std");
    }
#undef CHK
    printf("pitoncheck: %s (%d failed)\n", bad ? "FAIL" : "PASS", bad);
    return bad;
}

/* before main: the tables are static data, nothing else has read them yet */
__attribute__((constructor)) static void portPitonCtor(void)
{
    const char *c = PORT_DEV_ENV("GE_PITONCHECK");
    portPitonInit();
    if (c != NULL && c[0] != '0')
    {
        s32 bad = portPitonOn() ? pitonCheck() : (printf("pitoncheck: GE_PITONGUN=0 - off\n"), 0);
        fflush(stdout);
        if (c[0] == '1') exit(bad ? 1 : 0);
    }
}

/* ------------------------------------------------------------- text --- */

const char *portPitonLang(s32 slot)
{
    if (slot == (s32) getStringID(LGUN, PITON_TEXT_SLOT) && portPitonOn()) return "Grapple Laser\n";
    return NULL;
}

/* ------------------------------------------------------------- beam --- */

/** gunfire.c, the hand model pass without a flash node: B58/B64 = the muzzle. 1 = done. */
s32 portPitonMuzzle(s32 item, const Mtxf *gunmtx, coord3d *outWorld, f32 *outDepth)
{
    f32 p[3] = {0.0f, 38.0f, 292.0f};  /* stage_v3; the OBJ's "muzzle point" comment wins */
    coord3d c;
    if (!portPitonLaser(item)) return 0;
    portModelMuzzle("pitongun", p);
    c.x = p[0] * gunmtx->m[0][0] + p[1] * gunmtx->m[1][0] + p[2] * gunmtx->m[2][0] + gunmtx->m[3][0];
    c.y = p[0] * gunmtx->m[0][1] + p[1] * gunmtx->m[1][1] + p[2] * gunmtx->m[2][1] + gunmtx->m[3][1];
    c.z = p[0] * gunmtx->m[0][2] + p[1] * gunmtx->m[1][2] + p[2] * gunmtx->m[2][2] + gunmtx->m[3][2];
    *outDepth = -c.z;
    mtx4TransformVecInPlace(currentPlayerGetViewToWorldMtxf(), &c);
    *outWorld = c;
    return 1;
}

/** CapBeamLengthAndDecideIfRendered: a steady beam over its whole length. 1 = done. */
s32 portPitonBeamCap(BeamRecord *b, s32 item)
{
    if (!portPitonLaser(item)) return 0;
    /* GM-22: the stock tracer target sits 26 units short of a wall / object (chrprop.c, propobj.c); the beam runs on
     * to the surface (pitonBeamDraw keeps it 2.5 off, against z-fighting). No-hit beams (10000) stay as they are. */
    if (b->unk1c < 9999.0f) b->unk1c += PITON_TRACER_PULL;
    b->unk24 = b->unk1c;  /* drawn length = hit distance (capped at 10000) */
    b->unk20 = 0.0f;      /* never runs out by itself: portPitonTick ends it */
    b->unk28 = 0.0f;      /* starts at the muzzle */
    {   /* harness: GE_PITONLOG=1 logs the first beams */
        static s32 log = -1, n;
        if (log < 0) { const char *e = PORT_DEV_ENV("GE_PITONLOG"); log = e != NULL && e[0] == '1'; }
        if (log && n < 12)
        {
            n++;
            printf("ge: piton: beam %d from (%.1f %.1f %.1f) dir (%.3f %.3f %.3f) len %.1f\n", (int) n, (double) b->pos.x, (double) b->pos.y,
                   (double) b->pos.z, (double) b->delta.x, (double) b->delta.y, (double) b->delta.z, (double) b->unk1c);
        }
    }
    return 1;
}

/** sub_GAME_7F061E18: thinner than the watch laser, constant green (GM-22), no flicker. 1 = ours. */
s32 portPitonBeamStyle(const BeamRecord *b, f32 *radius, Vtx *tmpl)
{
    if (b->item_id != ITEM_PITONGUN || !portPitonOn()) return 0;
    *radius = PITON_BEAM_RADIUS;
    tmpl->v.cn[0] = 40; tmpl->v.cn[1] = 225; tmpl->v.cn[2] = 60; tmpl->v.cn[3] = 210;
    return 1;
}

/* v0.3.1 measured the film laser as a teal-green (core 55,200,180, all beam pixels 78,198,176; ref/beam_crop.png).
 * GM-22 (Rudi): a clearly GREEN, continuous laser beam - a bright green-white core inside a saturated green glow,
 * and a green-white glow where it hits (no warm spark). The v0.3.1 teal values, for a way back:
 * core 56,192,174 / glow 110,222,200 / hit 255,214,150. */
#define PITON_CORE_RGB   170, 255, 150
#define PITON_GLOW_RGB   40, 225, 60
#define PITON_HIT_RGB    190, 255, 170
#define PITON_CORE_A     255
#define PITON_GLOW_A     215
#define PITON_HIT_A      200
#define PITON_GLOW_R    11.0f     /* 1/10 world units, as the stock beam radius */
#define PITON_CORE_R     3.4f
#define PITON_IMPACT_R  16.0f
s32 portPitonBeamLook(const BeamRecord *b, u8 glow[4], u8 core[4], u8 hit[4], f32 *glowR, f32 *coreR, f32 *impactR)
{
    static const u8 c[3] = {PITON_CORE_RGB}, g[3] = {PITON_GLOW_RGB}, h[3] = {PITON_HIT_RGB};
    if (b->item_id != ITEM_PITONGUN || !portPitonOn()) return 0;
    core[0] = c[0]; core[1] = c[1]; core[2] = c[2]; core[3] = PITON_CORE_A;
    glow[0] = g[0]; glow[1] = g[1]; glow[2] = g[2]; glow[3] = PITON_GLOW_A;
    hit[0] = h[0]; hit[1] = h[1]; hit[2] = h[2]; hit[3] = PITON_HIT_A;
    *glowR = PITON_GLOW_R; *coreR = PITON_CORE_R;
    *impactR = (b->unk1c < 9999.0f) ? PITON_IMPACT_R : 0.0f;  /* only where it hits something */
    return 1;
}

/* ------------------------------------------------- GM-22: no holes --- */
/* chrprop.c chraiCheckUseHeldItem marks the player's hit-scan round (portPitonShotBegin/End); explosion.c
 * explosionCreateBulletImpact asks portPitonImpactBlock first, so a Grapple Laser round leaves no bullet-hole
 * decal anywhere (background walls / floors, glass, metal, props, doors, a guard's gun or hat). Damage, sparks,
 * hit sounds and every other weapon (watch laser, Moonraker laser, guns) are untouched. */
static s32 s_ShotItem = -1;          /* the item of the player's round being resolved, -1 = none */
static s32 s_HolesBlocked, s_HolesMade, s_BeamEnds, s_Rounds, s_NoHitRounds;
extern void portGunBeamStart(s32 hand, coord3d *out);   /* gunfire.c */

#define PITON_NO_TRACER (-1.0e30f)   /* the tracer target's x while a round has set none */
static s32 s_ShotHand;
extern void bullet_path_from_screen_center(coord3d *arg0, coord3d *arg1, s32 arg2);   /* gunfire.c */
extern void gunSetTracerTarget(coord3d *pos);
extern s32 portCav15BgRay(const coord3d *from, const coord3d *dir, f32 len, f32 *dist, s32 *room);

void portPitonShotBegin(s32 item, s32 hand)
{
    s_ShotItem = item; s_ShotHand = hand;
    if (!portPitonLaser(item) || g_CurrentPlayer == NULL) return;
    s_Rounds++;
    g_CurrentPlayer->hands[hand & 1].item_related.x = PITON_NO_TRACER;   /* gunSetTracerTarget overwrites it on any hit */
}

/** after the round: one that set no tracer target (it hit nothing the stock hit-scan reports - the sky, or no
 *  background found) still gets a beam end: along the aim to the background (BG ray) or out to the 10000 cap */
void portPitonShotEnd(void)
{
    coord3d *t, o, d, w0, w1, dir;
    f32 l, dist = 0.0f;
    s32 room = 0;
    if (!portPitonLaser(s_ShotItem) || g_CurrentPlayer == NULL) { s_ShotItem = -1; return; }
    s_ShotItem = -1;
    t = &g_CurrentPlayer->hands[s_ShotHand & 1].item_related;
    if (t->x != PITON_NO_TRACER) return;
    bullet_path_from_screen_center(&o, &d, s_ShotHand & 1);
    w0 = o; w1.x = o.x + d.x * 100.0f; w1.y = o.y + d.y * 100.0f; w1.z = o.z + d.z * 100.0f;
    mtx4TransformVecInPlace(currentPlayerGetViewToWorldMtxf(), &w0);
    mtx4TransformVecInPlace(currentPlayerGetViewToWorldMtxf(), &w1);
    dir.x = w1.x - w0.x; dir.y = w1.y - w0.y; dir.z = w1.z - w0.z;
    l = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (l < 1e-6f) { gunSetTracerTarget(&w0); return; }   /* never leave the marker: at the eye = no beam of its own (portPitonBeamMiss) */
    dir.x /= l; dir.y /= l; dir.z /= l;
    if (portCav15BgRay(&w0, &dir, 10000.0f, &dist, &room) && room > 0 && dist > PITON_TRACER_PULL) dist -= PITON_TRACER_PULL;
    else dist = 20000.0f;   /* nothing: CapBeam caps it at 10000 = a beam without an impact glow */
    w1.x = w0.x + dir.x * dist; w1.y = w0.y + dir.y * dist; w1.z = w0.z + dir.z * dist;
    gunSetTracerTarget(&w1);
    s_NoHitRounds++;
}

/** explosion.c: 1 = drop this bullet impact (a Piton Gun round) */
s32 portPitonImpactBlock(void)
{
    if (s_ShotItem < 0) return 0;
    if (portPitonLaser(s_ShotItem)) { s_HolesBlocked++; return 1; }
    s_HolesMade++;
    return 0;
}

/** arkcheck: bullet holes dropped from Piton Gun rounds / made by the player's other rounds; beams ended; Piton rounds */
/*
 * GM-22 (Rudi t944u): 4x the Piton Gun's fire rate (RPM).
 * Stock held cycle (the watch laser's): FIRE (the round) -> RECOIL1 next field -> the held refire
 * wait GUN_LASER_HELD_WAIT = 4 fields -> IDLE -> FIRE: one round every 6 fields at 60 Hz
 * = 10 rounds/s = 600 RPM. That state machine cannot go below 2 fields, so the Piton Gun stays in
 * FIRE while the trigger is held and refires every PITON_REFIRE fields of hand time (field_890,
 * g_ClockTimer, so tick-rate independent): 1.5 fields = 40 rounds/s = 2400 RPM (rounds alternate
 * 1 / 2 fields). Each round is a stock round (ammo, sound, hit, damage, beam); only the Piton Gun.
 * Returns 1 = fire a round now, 2 = held but not due yet (stay in FIRE), 0 = stock (RECOIL1).
 */
#define PITON_STOCK_CYCLE 6.0f                       /* fields per round, stock held fire */
#define PITON_RATE_X      4.0f                       /* Rudi: 4x RPM */
#define PITON_REFIRE      (PITON_STOCK_CYCLE / PITON_RATE_X)
s32 portPitonRefire(s32 hand, s32 item, s32 c88c, f32 t890, s32 held)
{
    static f32 next[2];
    s32 h = hand & 1;
    if (!portPitonLaser(item)) return 0;
    if (c88c == 0) { next[h] = PITON_REFIRE; return 1; }   /* the stock first round of the press */
    if (!held || g_CurrentPlayer == NULL || g_CurrentPlayer->hands[h].weapon_ammo_in_magazine <= 0) return 0;
    if (t890 + 0.001f < next[h]) return 2;
    next[h] += PITON_REFIRE;   /* a 2-field frame (below 60 fps) leaves a round owed: the next frame fires it (1 round per frame max) */
    if (next[h] < t890 - 2.0f * PITON_REFIRE) next[h] = t890 + PITON_REFIRE;   /* a real hitch: no long catch-up run */
    return 1;
}

void portPitonImpactStats(s32 *blocked, s32 *made, s32 *beamEnds, s32 *rounds, s32 *noHit)
{
    if (rounds) *rounds = s_Rounds;
    if (noHit) *noHit = s_NoHitRounds;
    if (blocked) *blocked = s_HolesBlocked;
    if (made) *made = s_HolesMade;
    if (beamEnds) *beamEnds = s_BeamEnds;
}

static s32 pitonLog(void)
{
    static s32 log = -1;
    if (log < 0) { const char *e = PORT_DEV_ENV("GE_PITONLOG"); log = e != NULL && e[0] == '1'; }
    return log;
}
/** gunfire.c gunCreateBeamForHand: a round with no usable hit point this field (the stock hit-scan found no
 *  background - seen on floor shots across a room boundary - so the tracer target is stale / at the eye) draws no
 *  beam of its own. GM-22: the steady beam stays on at its last hit point instead of going out for a field or ten. */
void portPitonBeamMiss(s32 hand, f32 depth, f32 muzzle)
{
    static s32 n;
    BeamRecord *b;
    if (g_CurrentPlayer == NULL || hand < 0 || hand > 1 || !portPitonLaser(getCurrentPlayerWeaponId(hand))) return;
    b = &g_CurrentPlayer->hands[hand].weapon_beam;
    if (pitonLog() && n < 40) { n++; printf("ge: piton: round without a hit point: depth %.1f < muzzle %.1f, beam %s\n", (double) depth, (double) muzzle, b->unk00 >= 0 ? "kept" : "off"); }
    if (b->unk00 >= 0 && b->item_id == ITEM_PITONGUN) b->unk00 = 0;
}

static void beamTrack(BeamRecord *b, const coord3d *from)
{
    coord3d end;
    f32 len;
    end.x = b->pos.x + b->delta.x * b->unk1c;
    end.y = b->pos.y + b->delta.y * b->unk1c;
    end.z = b->pos.z + b->delta.z * b->unk1c;
    b->pos = *from;
    b->delta.x = end.x - from->x; b->delta.y = end.y - from->y; b->delta.z = end.z - from->z;
    len = sqrtf(b->delta.x * b->delta.x + b->delta.y * b->delta.y + b->delta.z * b->delta.z);
    if (len < 1.0f) return;
    b->delta.x /= len; b->delta.y /= len; b->delta.z /= len;
    b->unk1c = b->unk24 = len;
}

#ifdef MIDAS_DEV_HARNESS
/* v0.2.11 harness only (compiled out of release builds): GE_PITON_DROPTEST=n - on tick n Bond drops the Piton Gun and
 * the sniper rifle through the stock MP death-drop path (player.c getPropForHeldItem -> something_with_generating_object
 * -> propobjSetDropped -> objDrop, as bondview2.c drop_inventory; needs a player chr, so MP: GE_MP=...), each set down ahead (left / right) so the
 * world models PchrpitongunZ / PchrsniperrifleZ lie on the floor in view; both leave the inventory, so walking over them
 * is a real pickup (logged when they come back). */
#include "game/propobj.h"
#include "game/stan.h"
extern PROP getPropForHeldItem(ITEM_IDS item);
extern float sinf(float); extern float cosf(float);
#ifndef M_TAU_F
#define M_TAU_F 6.2831855f
#endif
extern void bondinvRemoveItemByID(ITEM_IDS weaponnum);
extern s32 g_PortGotoActive, g_PortGotoStickX, g_PortGotoStickY;
extern s32 get_cur_playernum(void);   /* the drop needs a player chr: MP (GE_MP), player 1 */
static void pitonDropTest(void)
{
    static s32 at = -1, tick, done, had[2], walkT;
    static PropRecord *drop[2];
    static coord3d last[2];
    static const ITEM_IDS kIt[2] = { ITEM_PITONGUN, ITEM_SNIPERRIFLE };
    s32 i;
    if (at < 0) { const char *e = PORT_DEV_ENV("GE_PITON_DROPTEST"); at = e != NULL ? atoi(e) : 0; }
    if (at <= 0 || g_CurrentPlayer == NULL || g_CurrentPlayer->prop == NULL || g_CurrentPlayer->prop->chr == NULL || get_cur_playernum() != 0) return;
    tick++;
    if (!done && tick == at - 30)
    {   /* turn round first (MP spawns often face a wall), then the two guns go down ahead of Bond */
        const char *e = PORT_DEV_ENV("GE_PITON_DROPYAW");
        g_CurrentPlayer->vv_theta = e != NULL ? (f32) atoi(e) : g_CurrentPlayer->vv_theta + 180.0f;
        if (g_CurrentPlayer->vv_theta >= 360.0f) g_CurrentPlayer->vv_theta -= 360.0f;
    }
    if (!done && tick >= at)
    {
        f32 yaw = g_CurrentPlayer->vv_theta * (M_TAU_F / 360.0f);
        done = 1;
        currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_UNARMED);
        for (i = 0; i < 2; i++)
        {
            s32 propid = (s32) getPropForHeldItem(kIt[i]);
            PropRecord *pr;
            if (!bondinvHasInvItem(kIt[i])) bondinvAddInvItem(kIt[i]);
            pr = propid >= 0 ? something_with_generating_object(g_CurrentPlayer->prop->chr, propid, kIt[i], 0x20000000, NULL, NULL) : NULL;
            if (pr == NULL) { printf("ge: piton: droptest: item %d (prop %d) - no drop\n", kIt[i], propid); continue; }
            propobjSetDropped(pr, DROPTYPE_DEFAULT);
            objDrop(pr);
            if (pr->obj != NULL && (pr->obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) && pr->obj->projectile != NULL)
            {   /* set down ahead of Bond, a little to either side (else he stands on them and the stock pickup takes them at once) */
                const char *e = PORT_DEV_ENV("GE_PITON_DROPDIST");
                f32 a = yaw + (i ? -0.25f : 0.25f), d = e != NULL ? (f32) atoi(e) : 120.0f;
                pr->pos.x += -sinf(a) * d; pr->pos.z += cosf(a) * d;
                if (pr->obj != NULL) { pr->obj->runtime_pos.x = pr->pos.x; pr->obj->runtime_pos.z = pr->pos.z; }   /* the pickup / draw position */
                { f32 x = pr->pos.x, y = pr->pos.y, z = pr->pos.z; struct StandTile *t = sub_GAME_7F0AFB78(&x, &y, &z, 30.0f); if (t != NULL) pr->stan = t; }   /* its floor tile there (pickup line test) */
                pr->obj->projectile->speed.x = 0.0f; pr->obj->projectile->speed.z = 0.0f;
            }
            bondinvRemoveItemByID(kIt[i]);
            drop[i] = pr; last[i] = pr->pos;
            printf("ge: piton: droptest: item %d dropped as prop %d at (%.0f %.0f %.0f), in inventory %d\n", kIt[i], propid,
                   pr->pos.x, pr->pos.y, pr->pos.z, bondinvHasInvItem(kIt[i]));
        }
    }
    if (!done) return;
    for (i = 0; i < 2; i++)
    {
        s32 h = bondinvHasInvItem(kIt[i]);
        if (h && !had[i])
        {
            printf("ge: piton: droptest: item %d picked up at tick %d (Bond at %.0f %.0f %.0f, it lay at %.0f %.0f %.0f), charge %d\n", kIt[i], tick,
                   g_CurrentPlayer->prop->pos.x, g_CurrentPlayer->prop->pos.y, g_CurrentPlayer->prop->pos.z, last[i].x, last[i].y, last[i].z,
                   kIt[i] == ITEM_PITONGUN ? check_cur_player_ammo_amount_in_inventory(AMMO_PITON) : -1);
            drop[i] = NULL;
        }
        had[i] = h;
        if (drop[i] != NULL) last[i] = drop[i]->pos;
        if (drop[i] != NULL && (tick - at) % 60 == 0)
            printf("ge: piton: droptest: tick %d item %d prop at %.1f %.1f %.1f flags %x onscreen %d\n", tick, kIt[i], last[i].x, last[i].y, last[i].z,
                   (unsigned) drop[i]->flags, (drop[i]->flags & PROPFLAG_ONSCREEN) != 0);
    }
    {   /* GE_PITON_DROPWALK=t: from t ticks after the drop walk straight ahead over the two guns (the stock pickup takes them) */
        static s32 wa = -1;
        if (wa < 0) { const char *e = PORT_DEV_ENV("GE_PITON_DROPWALK"); wa = e != NULL ? atoi(e) : 0; }
        if (wa > 0 && tick - at >= wa && (drop[0] != NULL || drop[1] != NULL) && ++walkT < 600) { g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 45; }
        else if (wa > 0 && tick - at >= wa) { g_PortGotoActive = 0; g_PortGotoStickY = 0; }
    }
}
#endif

/** gunUpdateAndFireBothHands, after both hands: keep the beam on the muzzle while firing, end it after. */
void portPitonTick(void)
{
    s32 h;
    if (!portPitonOn() || g_CurrentPlayer == NULL) return;
#ifdef MIDAS_DEV_HARNESS
    pitonDropTest();
#endif
    {
        static s32 give = -1;
        if (give < 0) { const char *e = PORT_DEV_ENV("GE_PITONGUN_GIVE"); give = e != NULL && e[0] == '1'; }
        static s32 retry;
        if (give && g_CurrentPlayer->prop != NULL && !bondinvHasInvItem(ITEM_PITONGUN))
        {
            bondinvAddInvItem(ITEM_PITONGUN);
            give_cur_player_ammo(AMMO_PITON, PITON_MAXAMMO);
            printf("ge: piton: GE_PITONGUN_GIVE - added to the inventory\n");
        }
        if (give && g_CurrentPlayer->prop != NULL && getCurrentPlayerWeaponId(GUNRIGHT) != ITEM_PITONGUN && ++retry >= 60)
        {   /* draw it (retried: the stage intro ignores weapon requests) */
            retry = 0;
            currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_PITONGUN);
        }
    }
    for (h = 0; h < 2; h++)
    {
        struct hand *hp = &g_CurrentPlayer->hands[h];
        BeamRecord *b = &hp->weapon_beam;
        if (b->item_id != ITEM_PITONGUN || b->unk00 < 0) continue;
        /* GM-22: out at once when the trigger is let go (weapon_hold_time = this tick's trigger), on a weapon
         * switch (the gun going down, also the auto-switch on an empty charge), or when no round came for
         * PITON_BEAM_IDLE fields (hit too close to draw) */
        if (b->unk00 > PITON_BEAM_IDLE || getCurrentPlayerWeaponId(h) != ITEM_PITONGUN || !hp->weapon_hold_time
            || hp->weapon_action_state >= GUN_ANIM_STATE_SWITCH_LOWER)   /* lowering / swapping / raising, dry fire, watch */
        {
            if (pitonLog()) printf("ge: piton: beam out: idle %d, weapon %d, trigger %d, state %d\n", (int) b->unk00, (int) getCurrentPlayerWeaponId(h),
                                   (int) hp->weapon_hold_time, (int) hp->weapon_action_state);
            b->unk00 = -1;
            if (g_CurrentPlayer->prop != NULL && g_CurrentPlayer->prop->chr != NULL)
                g_CurrentPlayer->prop->chr->beams[h].unk00 = -1;
            s_BeamEnds++;
            continue;
        }
        {   /* the start where the gun is drawn, as every shot's own beam (no jump between rounds) */
            coord3d from;
            portGunBeamStart(h, &from);
            beamTrack(b, &from);
        }
    }
}

/* --------------------------------------------------------- pickups --- */

/** propobj.c weapon pickup: a piton gun is a full charge. Returns the qty left for the stock path. */
s32 portPitonPickupQty(s32 weaponnum, s32 qty)
{
    if (!portPitonLaser(weaponnum)) return qty;
    give_cur_player_ammo(AMMO_PITON, PITON_MAXAMMO);   /* clamps like any give; no "1000 pitons" text */
    return 0;
}

/** player.c getPropForHeldItem: the world model for drops / third person. -1 = not ours. */
s32 portPitonPropForItem(s32 item)
{
    return portPitonLaser(item) ? (s32) PROP_CHRPITONGUN : -1;
}
