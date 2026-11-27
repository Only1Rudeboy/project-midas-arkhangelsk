/**
 * port_bomb6m.c - the Facility 6-minute bomb (Rudi t176u..t184u).
 *
 * "das ist das was man bei facility platzieren muss und bei 0 facility in die
 * luft geht": the film charge Bond sets on a bottling tank. A red 7-segment
 * MM.SS timer counts down from 06.00 in real time; the red plunger on top
 * (action button in use range) cuts it to 03.00 with a click; at 00.00 the
 * Facility goes up - the bomb's massive blast, a chain of blasts along the
 * bottling tanks and the stock "explosions all round Bond" ending
 * (SurroundWithExplosions, the Silo / Frigate timeout one), so Bond dies and
 * the mission is over, wherever in the Arkhangelsk level he is by then.
 *
 * Host: the stock bomb case (ITEM_BOMBCASE). It is placed like the mines
 * (fire button: sticks to a wall, a tank, the floor) and has the stock
 * "timer runs out -> propExplode" fuse in propobj.c, which this module feeds
 * (portBomb6mAdvance) like port_timedmine.c feeds the timed mine. Only while
 * portBomb6mOn(): the Arkhangelsk level, single player, GE_BOMB6M != 0;
 * everywhere else the bomb case is the stock one (stock model, stock fuse).
 *
 * Models (port_pitongun.c kHqObj, Arkhangelsk rows): PchrbombcaseZ draws
 * Data/Models/chrbomb6m[_hq].obj, GbombcaseZ bomb6m[_hq].obj, switched live
 * with HQ Mode (port_models.c portModelHqLive). facility_end/bomb6m_model/
 * build_bomb6m.py v3.1 builds them; export_report.json holds the numbers
 * below (display.*, top_button.*). The OBJ has the dark display glass with
 * faint segment ghosts; this file draws, right after the prop (propobj.c):
 *   - the lit red segments of MM.SS and the decimal dot on the display plane,
 *   - the red plunger cap (a lathe of the report's profile, HQ 56 / LQ 22
 *     segments, with the OBJ's baked light), moved down 3.0 design units
 *     (9.48 model units, along model +Z = down the wall) for a press.
 * Nothing is drawn over the ROM model (GE_NOMODELS / hd_models=0): then the
 * bomb is the stock case with the same timer and ending.
 *
 * Coordinates (world OBJ, model units): X = x*3.16, Y = (z+30)*3.16,
 * Z = -y*3.16 from the design space (x right, y up, z out of the display):
 * a placed bomb case sticks with model +Y out of the surface, -Z up the wall.
 */
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include <PR/gbi.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "snd.h"
#include "game/player.h"
#include "game/bondview.h"
#include "game/propobj.h"
#include "game/chrai.h"
#include "game/gun.h"
#include "game/bondinv.h"
#include "game/bondview_r.h"
#include "game/explosion.h"
#include "game/matrixmath.h"
#include "port_bomb6m.h"

/* include/ shadows the hosted <string.h> for C files: declare what is used */
extern void *memset(void *, int, size_t);
extern char *strstr(const char *, const char *);
extern int snprintf(char *, size_t, const char *, ...);

extern void *portAllocHigh(u32 size);
extern void matrix_4x4_f32_to_s32(f32 mf[4][4], s32 ms[4][4]);
extern Mtx *dynAllocateMatrix(void);
extern const char *portModelInstObj(Model *m);   /* port_models.c */
extern s32 getPlayerCount(void);
extern s32 portArkLive(void);
extern s32 portArkArrived(void);
extern int bondinvAddInvItem(ITEM_IDS item);
extern int bondinvHasInvItem(ITEM_IDS item);
extern void give_cur_player_ammo(s32, s32);
extern ALBank *g_musicSfxBufferPtr;
extern s32 g_ClockTimer;
extern s32 g_GlobalTimer;
extern PropRecord *g_ActivePropsHead;
extern f32 atan2f(f32, f32);
extern f32 sqrtf(f32);
extern f32 sinf(f32);
extern f32 cosf(f32);
extern f32 powf(f32, f32);
extern f32 tanf(f32);

#define BM_N       4
#define BM_PREC    8.0f            /* Vtx = model units x 8, undone in the matrix */
#define BM_SW      3.16f           /* design -> world model units (build_bomb6m.py SW) */
#define BM_ZB      (-30.0f)        /* design z of the back plate (the wall) */
#define BM_STROKE  3.0f            /* plunger travel, design units (x 3.16 = 9.48 model units) */
#define BM_USE_XZ2 (200.0f * 200.0f)
#define BM_USE_Y   200.0f
#define BM_USE_ANG 0.3926991f      /* the stock object use cone */
#define BM_ZERO_HOLD 60            /* 00.00 stays on the display this long before the blast */
#define BM_SOUND_R 2200.0f         /* ticks / clicks audible within this distance */

/* --------------------------------------------------- design constants ---
 * build_bomb6m.py v3.1 (identical in HQ and LQ): the 7-segment digits */
#define BM_DIG_H   11.0f
#define BM_DIG_W   6.0f
#define BM_DIG_T   1.5f
#define BM_DIG_G   0.14f
#define BM_DISP_Y  22.0f
#define BM_DIG_Y0  (BM_DISP_Y - BM_DIG_H / 2.0f)
#define BM_SLANT   0.13962634f      /* 8 deg, right italic */
#define BM_SEG_Z   1.52f            /* on the glass (GLASS_Z 1.5), drawn as a decal */
#define BM_DOT_R   1.05f
static const f32 kDigX[4] = { -12.6f, -4.3f, 5.0f, 13.3f };
/* digit -> segments a..g (bit 0 = a) */
static const u8 kDigSeg[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };

/* the plunger cap: lathe round the design y axis at x 0, z CAP_Z; (r, y) */
#define BM_CAP_Z   (-12.0f)
static const f32 kCapHq[][2] = {
    { 10.0f, 54.2f }, { 11.0f, 55.1f }, { 11.0f, 57.5f }, { 10.55f, 57.8f }, { 10.55f, 58.2f }, { 11.0f, 58.5f },
    { 11.0f, 62.6f }, { 10.9577f, 63.0292f }, { 10.8325f, 63.4419f }, { 10.6292f, 63.8223f }, { 10.3556f, 64.1556f },
    { 10.0223f, 64.4292f }, { 9.6419f, 64.6325f }, { 9.2292f, 64.7577f }, { 8.8f, 64.8f }, { 6.05f, 65.25f },
    { 2.75f, 65.4f }, { 0.0f, 65.45f } };
static const f32 kCapLq[][2] = {
    { 10.0f, 54.2f }, { 11.0f, 55.1f }, { 11.0f, 62.6f }, { 10.7053f, 63.7f }, { 9.9f, 64.5053f }, { 8.8f, 64.8f },
    { 0.0f, 65.3f } };
#define BM_CAP_HQ_N ((s32) (sizeof(kCapHq) / sizeof(kCapHq[0])))
#define BM_CAP_LQ_N ((s32) (sizeof(kCapLq) / sizeof(kCapLq[0])))
#define BM_CAP_HQ_SEGS 56
#define BM_CAP_LQ_SEGS 22

enum { BM_LQ, BM_HQ, BM_NQ };

/* ------------------------------------------------------------- state --- */
typedef struct {
    WeaponObjRecord *w;
    PropRecord *prop;
    s32 remain;      /* ticks to 00.00 */
    s32 hold;        /* ticks 00.00 has been shown */
    s32 pressT;      /* ticks since the last plunger press, -1 none */
    s32 presses;
    s32 lastSec;     /* the second last ticked */
    s32 state;       /* 0 free, 1 counting, 2 at 00.00, 3 gone off */
    s32 damaged;
    /* what the draw hook showed last (the check reads it) */
    char shown[8];
    s32 draws, shownQ;
    f32 plunger;     /* 0..1 of the stroke, last drawn */
    s32 shot;   /* GM-26: set off by Bond's round */
} Bomb;

static Bomb s_bomb[BM_N];

static struct {
    s32 active, t, n, surround, flash;
    coord3d pos;
    StandTile *stan;
    u8 rooms[PROPRECORD_STAN_ROOM_LEN];
    PropRecord *tanks[24];
    s32 ntanks;
} s_det;
static s32 s_detonations;   /* this stage */
static s32 s_holdPlunger;   /* dev check: keep a pressed plunger down for the screenshot */
static s32 s_holdZero;      /* dev check: keep 00.00 on the display for the screenshot */

s32 portBomb6mOn(void)
{
    const char *e = getenv("GE_BOMB6M");
    if (e != NULL && e[0] == '0') return 0;
    return getPlayerCount() == 1 && portArkLive();
}

void portBomb6mReset(void)
{
    memset(s_bomb, 0, sizeof(s_bomb));
    memset(&s_det, 0, sizeof(s_det));
    s_detonations = 0;
}

static s32 bombLive(const Bomb *b)
{
    PropRecord *p;
    if (b->w == NULL || b->state == 0 || b->state == 3) return 0;
    p = b->prop != NULL ? b->prop : b->w->prop;
    if (p == NULL || p->type != PROP_TYPE_WEAPON || p->weapon != b->w) return 0;
    return b->w->weaponnum == ITEM_BOMBCASE && b->w->timer >= 0;
}

static Bomb *findBomb(const WeaponObjRecord *w)
{
    s32 i;
    if (w == NULL) return NULL;
    for (i = 0; i < BM_N; i++)
        if (s_bomb[i].w == w && s_bomb[i].state != 0) return &s_bomb[i];
    return NULL;
}

static void fmtTime(s32 remain, char *out)
{
    s32 s = remain > 0 ? (remain + BOMB6M_SEC - 1) / BOMB6M_SEC : 0;
    snprintf(out, 8, "%02d.%02d", (int) (s / 60) % 100, (int) (s % 60));
}

static f32 distToBond(const PropRecord *p)
{
    PropRecord *b = g_CurrentPlayer != NULL ? g_CurrentPlayer->prop : NULL;
    f32 dx, dy, dz;
    if (b == NULL || p == NULL) return 1.0e9f;
    dx = p->pos.x - b->pos.x; dy = p->pos.y - b->pos.y; dz = p->pos.z - b->pos.z;
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

static void bombSfx(const PropRecord *p, s32 sfx)
{
    if (g_musicSfxBufferPtr == NULL || distToBond(p) > BM_SOUND_R) return;
    sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, (s16) sfx, NULL);
}

s32 portBomb6mOnThrown(WeaponObjRecord *w)
{
    s32 i, slot = -1;
    if (w == NULL || !portBomb6mOn()) return 0;
    for (i = 0; i < BM_N; i++)
        if (s_bomb[i].w == w || (slot < 0 && !bombLive(&s_bomb[i]))) { slot = i; if (s_bomb[i].w == w) break; }
    if (slot < 0) { printf("bomb6m: no free slot, stock bomb case fuse\n"); return 0; }
    memset(&s_bomb[slot], 0, sizeof(Bomb));
    s_bomb[slot].w = w;
    s_bomb[slot].prop = w->prop;
    s_bomb[slot].remain = BOMB6M_FUSE;
    s_bomb[slot].pressT = -1;
    s_bomb[slot].lastSec = BOMB6M_FUSE / BOMB6M_SEC;
    s_bomb[slot].state = 1;
    w->timer = BOMB6M_FUSE;
    printf("bomb6m: placed, 06.00 (%d ticks)\n", (int) BOMB6M_FUSE);
    { extern void facend_bomb_on_thrown(struct WeaponObjRecord *w); facend_bomb_on_thrown(w); }   /* GM-19: the finale's plant */
    return 1;
}

/* ------------------------------------------------------ the detonation --- */
static void detStart(PropRecord *p)
{
    PropRecord *q;
    s32 i;
    memset(&s_det, 0, sizeof(s_det));
    s_det.active = 1;
    s_det.pos = p->pos;
    /* a bomb stuck on a tank hangs off the tank (no tile of its own): the
     * blasts need a tile to start their room search from */
    s_det.stan = p->stan;
    if (s_det.stan == NULL && p->parent != NULL) s_det.stan = p->parent->stan;
    if (s_det.stan == NULL && g_CurrentPlayer != NULL && g_CurrentPlayer->prop != NULL) s_det.stan = g_CurrentPlayer->prop->stan;
    for (i = 0; i < PROPRECORD_STAN_ROOM_LEN; i++) s_det.rooms[i] = (p->stan != NULL || p->parent == NULL) ? p->rooms[i] : p->parent->rooms[i];
    /* the bottling tanks (and every other gas tank prop), nearest first */
    for (q = g_ActivePropsHead; q != NULL && s_det.ntanks < (s32) (sizeof(s_det.tanks) / sizeof(s_det.tanks[0])); q = q->next)
        if (q->type == PROP_TYPE_OBJ && q->obj != NULL && q->obj->obj == PROP_GASTANK) s_det.tanks[s_det.ntanks++] = q;
    for (i = 1; i < s_det.ntanks; i++)
    {
        PropRecord *k = s_det.tanks[i];
        f32 dk = (k->pos.x - s_det.pos.x) * (k->pos.x - s_det.pos.x) + (k->pos.z - s_det.pos.z) * (k->pos.z - s_det.pos.z);
        s32 j = i - 1;
        while (j >= 0)
        {
            PropRecord *o = s_det.tanks[j];
            f32 dj = (o->pos.x - s_det.pos.x) * (o->pos.x - s_det.pos.x) + (o->pos.z - s_det.pos.z) * (o->pos.z - s_det.pos.z);
            if (dj <= dk) break;
            s_det.tanks[j + 1] = o; j--;
        }
        s_det.tanks[j + 1] = k;
    }
    s_detonations++;
    printf("bomb6m: 00.00 -> DETONATION at %.0f %.0f %.0f, %d gas tank(s) in the chain\n", p->pos.x, p->pos.y, p->pos.z, (int) s_det.ntanks);
}

static s32 tankAlive(PropRecord *t)
{
    PropRecord *q;
    for (q = g_ActivePropsHead; q != NULL; q = q->next) if (q == t) return 1;
    return 0;
}

#define BM_DET_LEN   (6 * BOMB6M_SEC)
#define BM_DET_STEP  9
static void detTick(void)
{
    s32 dt = g_ClockTimer > 0 ? g_ClockTimer : 0;
    if (!s_det.active || g_CurrentPlayer == NULL || g_CurrentPlayer->prop == NULL) return;
    if (!s_det.flash)
    {   /* white-hot flash fading through orange */
        currentPlayerSetFadeColour(255, 244, 214, 0.92f);
        currentPlayerAdjustFade(110.0f, 255, 110, 30, 0.0f);
        s_det.flash = 1;
    }
    s_det.t += dt;
    while (s_det.n * BM_DET_STEP <= s_det.t && s_det.t < BM_DET_LEN)
    {
        coord3d pos = s_det.pos;
        StandTile *stan = s_det.stan;
        u8 *rooms = s_det.rooms;
        s32 k = s_det.n++;
        if (k < s_det.ntanks && tankAlive(s_det.tanks[k]))
        {
            PropRecord *tp = s_det.tanks[k];
            pos = tp->pos; pos.y += 60.0f;
            if (tp->stan != NULL) stan = tp->stan;
            rooms = tp->rooms;
        }
        else
        {   /* round the bomb room: a ring growing outwards */
            f32 a = (f32) k * 2.39996f, r = 120.0f + 40.0f * (f32) (k % 9);
            pos.x += r * cosf(a); pos.z += r * sinf(a); pos.y += 40.0f * (f32) ((k % 3) - 1);
        }
        if (stan == NULL) continue;
        explosionCreate(NULL, &pos, stan, EXPLOSION_DEF_MASSIVE, 0, 0, rooms, 0);
    }
    if (!s_det.surround && s_det.t >= 40)
    {   /* the stock ending: explosions all round Bond until he is gone */
        SurroundWithExplosions(0);
        s_det.surround = 1;
        printf("bomb6m: detonation: %d blasts, explosions all round Bond (SurroundWithExplosions)\n", (int) s_det.n);
    }
    if (s_det.t >= BM_DET_LEN) { s_det.active = 0; printf("bomb6m: detonation chain done (%d blasts)\n", (int) s_det.n); }
}

/* ---------------------------------------------------------- the fuse --- */
s32 portBomb6mAdvance(PropRecord *prop, WeaponObjRecord *w)
{
    Bomb *b;
    s32 dt, sec, unit;
    if (w == NULL || w->weaponnum != ITEM_BOMBCASE || (b = findBomb(w)) == NULL || b->state == 3) return 0;
    if (b->prop == NULL) b->prop = prop;
    /* shot / caught in a blast: objApplyDamage zeroes the timer of a bomb case;
     * the film charge does not care, it keeps counting */
    if (w->timer == 0 && b->state == 1 && b->remain > 0)
    {
        if (!b->damaged++) printf("bomb6m: hit with %d ticks left - keeps counting\n", (int) b->remain);
    }
    dt = g_ClockTimer > 0 ? g_ClockTimer : 0;
    if (b->pressT >= 0) b->pressT += dt;
    if (s_holdPlunger && b->pressT > 12) b->pressT = 12;
    if (b->state == 1)
    {
        b->remain -= dt;
        if (b->remain < 0) b->remain = 0;
        /* one tick a second, two a second over the last ten */
        unit = b->remain <= 10 * BOMB6M_SEC ? BOMB6M_SEC / 2 : BOMB6M_SEC;
        sec = (b->remain + unit - 1) / unit + (unit == BOMB6M_SEC ? 0 : 100000);
        if (sec != b->lastSec)
        {
            b->lastSec = sec;
            if (b->remain > 0) bombSfx(prop, unit == BOMB6M_SEC ? BEEP_QUIET_SFX : BEEP_SFX);
        }
        if (b->remain > 0) { w->timer = (s16) b->remain; return 1; }
        b->state = 2; b->hold = 0;
        printf("bomb6m: 00.00\n");
    }
    if (b->state == 2)
    {
        b->hold += dt;
        if (s_holdZero && !b->shot && b->hold > BM_ZERO_HOLD / 2) b->hold = BM_ZERO_HOLD / 2;
        if (b->hold < BM_ZERO_HOLD) { w->timer = 1; return 1; }
        /* the stock bomb case fuse below: timer < 0 -> propExplode; the
         * massive-explosion flag picks EXPLOSION_DEF_MASSIVE (the plastique one) */
        ((ObjectRecord *) w)->flags2 |= PROPFLAG2_DOOR_ALTCOORDSYSTEM;
        detStart(prop);
        b->state = 3; b->w = NULL; b->prop = NULL;   /* propExplode frees the object */
        w->timer = 0;
        return 0;
    }
    return 0;
}

/* GM-26 (finale): objApplyDamage - Bond's round on the planted finale bomb sets it off at once (like the plastique);
 * other bombs keep the film charge's rule (a hit does not stop the count) */
void portBomb6mShot(WeaponObjRecord *w, s32 item, s32 playernum)
{
    Bomb *b;
    extern s32 facend_bomb_shot(struct WeaponObjRecord *w, s32 item);
    if (!portBomb6mOn() || w == NULL || w->weaponnum != ITEM_BOMBCASE || (b = findBomb(w)) == NULL || b->state != 1) return;
    if (playernum < 0) return;   /* only Bond's own rounds / blasts */
    if (!facend_bomb_shot(w, item)) return;
    b->remain = 0; b->state = 2; b->hold = BM_ZERO_HOLD; b->shot = 1;
    printf("bomb6m: shot (item %d) - the charge goes off at once\n", (int) item);
}

/* GM-19 (finale): a placed bomb's countdown for the finale module; 1 if w is a live 6-minute bomb */
s32 portBomb6mInfo(const WeaponObjRecord *w, s32 *remain, s32 *state, s32 *presses)
{
    Bomb *b = findBomb(w);
    if (b == NULL || !bombLive(b)) return 0;
    if (remain) *remain = b->state == 2 ? 0 : b->remain;
    if (state) *state = b->state;
    if (presses) *presses = b->presses;
    return 1;
}
s32 portBomb6mDetonating(void) { return s_det.active; }
/* GM-20 (finale tests): a live bomb's time left to ticks (the 00:00 check on the runway); 1 if w is a live bomb */
s32 portBomb6mSetRemain(const WeaponObjRecord *w, s32 ticks)
{
    Bomb *b = findBomb(w);
    if (b == NULL || !bombLive(b) || b->state != 1) return 0;
    b->remain = ticks > 1 ? ticks : 1; b->lastSec = 0;
    if (b->w != NULL) b->w->timer = (s16) b->remain;
    printf("bomb6m: TEST: timer set to %d ticks\n", (int) b->remain);
    return 1;
}
/* gunfire.c, the fire button on the bomb case: 1 = the place animation may start (the finale's gate) */
s32 portBomb6mPlaceAllowed(void)
{
    extern s32 facend_bomb_place_gate(void);
    if (!portBomb6mOn()) return 1;
    return facend_bomb_place_gate();
}

/* -------------------------------------------------------- the plunger --- */
static s32 inUseRange(PropRecord *p)
{
    PropRecord *player;
    f32 dx, dy, dz, ang, yaw, diff, ux, uy, uz;
    extern s32 facend_bomb_use_point(struct WeaponObjRecord *w, f32 *x, f32 *y, f32 *z);
    if (p == NULL || g_CurrentPlayer == NULL || (player = g_CurrentPlayer->prop) == NULL) return 0;
    if (p->type == PROP_TYPE_WEAPON && p->weapon != NULL)
    {   /* GM-26: the finale bomb has its own generous reach (port_ark_fin_bomb.c) */
        extern s32 facend_bomb_use_range(struct WeaponObjRecord *w);
        s32 r = facend_bomb_use_range(p->weapon);
        if (r >= 0) return r;
    }
    if (p->type == PROP_TYPE_WEAPON && p->weapon != NULL && facend_bomb_use_point(p->weapon, &ux, &uy, &uz)) { dx = ux - player->pos.x; dy = uy - player->pos.y; dz = uz - player->pos.z; }   /* GM-19: the finale bomb's case on the tank face */
    else { dx = p->pos.x - player->pos.x; dy = p->pos.y - player->pos.y; dz = p->pos.z - player->pos.z; }
    if (dx * dx + dz * dz >= BM_USE_XZ2 || dy > BM_USE_Y || dy < -BM_USE_Y) return 0;
    ang = atan2f(dx, dz);
    yaw = bondviewGetPlayerYawRadians();
    diff = ang - yaw;
    if (ang < yaw) diff += 6.28318530718f;
    if (diff > 3.14159265359f) diff = 6.28318530718f - diff;
    return diff <= BM_USE_ANG;
}

static s32 pressBomb(Bomb *b, const char *how)
{
    PropRecord *p = b->prop != NULL ? b->prop : b->w->prop;
    char was[8], now[8];
    s32 before = b->remain;
    fmtTime(b->remain, was);
    b->pressT = 0;
    b->presses++;
    bombSfx(p, ALARM_SWITCH_SFX);
    if (b->state == 1 && b->remain > BOMB6M_SHORT)
    {
        b->remain = BOMB6M_SHORT;
        b->lastSec = BOMB6M_SHORT / BOMB6M_SEC;
        b->w->timer = (s16) b->remain;
    }
    fmtTime(b->remain, now);
    printf("bomb6m: %s: plunger pressed, %s -> %s\n", how, was, now);
    { extern void facend_bomb_on_press(struct WeaponObjRecord *w, s32 before, s32 after); facend_bomb_on_press(b->w, before, b->remain); }
    return 1;
}

s32 portBomb6mTryUse(void)
{
    s32 i;
    if (!portBomb6mOn()) return 0;
    for (i = 0; i < BM_N; i++)
    {
        Bomb *b = &s_bomb[i];
        if (!bombLive(b) || b->state != 1) continue;
        if (b->pressT >= 0 && b->pressT < 40) return 1;   /* still on its way back up */
        if (inUseRange(b->prop != NULL ? b->prop : b->w->prop))
        {   /* GM-19: in the finale the 3:00 switch opens with Ourumov's countdown */
            extern s32 facend_bomb_press_gate(struct WeaponObjRecord *w);
            if (!facend_bomb_press_gate(b->w)) continue;
            return pressBomb(b, "action button");
        }
    }
    return 0;
}

/* 0..1 of the stroke: down in 0.1 s, held 0.35 s, back up in 0.3 s */
static f32 plungerAt(s32 t)
{
    if (t < 0) return 0.0f;
    if (t < 6) return (f32) t / 6.0f;
    if (t < 27) return 1.0f;
    if (t < 45) return 1.0f - (f32) (t - 27) / 18.0f;
    return 0.0f;
}

/* ------------------------------------------------------------ drawing --- */
static Gfx *sSegDl[4][7];
static Gfx *sDotDl;
static Gfx *sCapDl[BM_NQ];
static s32 sReady = -1;

static s16 bmFix(f32 f)
{
    f *= BM_PREC;
    return (s16) (f < 0.0f ? f - 0.5f : f + 0.5f);
}

/* design (x, y, z) -> world model units */
static void bmVtx(Vtx *v, f32 x, f32 y, f32 z, u8 r, u8 g, u8 b)
{
    v->v.ob[0] = bmFix(x * BM_SW);
    v->v.ob[1] = bmFix((z - BM_ZB) * BM_SW);
    v->v.ob[2] = bmFix(-y * BM_SW);
    v->v.flag = 0;
    v->v.tc[0] = v->v.tc[1] = 0;
    v->v.cn[0] = r; v->v.cn[1] = g; v->v.cn[2] = b; v->v.cn[3] = 0xff;
}

/* segment s (0 = a .. 6 = g) of digit i: the build script's hexagon, slanted */
static void segPoly(s32 i, s32 s, f32 out[6][2])
{
    const f32 w = BM_DIG_W, h = BM_DIG_H, t = BM_DIG_T, g = BM_DIG_G, hh = h / 2.0f;
    f32 P[6][2];
    f32 tn = tanf(BM_SLANT), x0 = kDigX[i] - BM_DIG_W / 2.0f;
    s32 k;
    if (s == 0 || s == 3 || s == 6)
    {
        f32 y = s == 0 ? h - t / 2.0f : s == 6 ? hh : t / 2.0f;
        P[0][0] = t / 2 + g;     P[0][1] = y;
        P[1][0] = t + g;         P[1][1] = y - t / 2;
        P[2][0] = w - t - g;     P[2][1] = y - t / 2;
        P[3][0] = w - t / 2 - g; P[3][1] = y;
        P[4][0] = w - t - g;     P[4][1] = y + t / 2;
        P[5][0] = t + g;         P[5][1] = y + t / 2;
    }
    else
    {   /* b (1) c (2) right, e (4) f (5) left; b f upper, c e lower */
        f32 x = (s == 1 || s == 2) ? w - t / 2 : t / 2;
        f32 y0 = (s == 1 || s == 5) ? hh : 0.0f, y1 = (s == 1 || s == 5) ? h : hh;
        P[0][0] = x;         P[0][1] = y0 + g;
        P[1][0] = x + t / 2; P[1][1] = y0 + t / 2 + g;
        P[2][0] = x + t / 2; P[2][1] = y1 - t / 2 - g;
        P[3][0] = x;         P[3][1] = y1 - g;
        P[4][0] = x - t / 2; P[4][1] = y1 - t / 2 - g;
        P[5][0] = x - t / 2; P[5][1] = y0 + t / 2 + g;
    }
    for (k = 0; k < 6; k++)
    {
        out[k][0] = x0 + P[k][0] + P[k][1] * tn - BM_DIG_H / 2.0f * tn;
        out[k][1] = BM_DIG_Y0 + P[k][1];
    }
}

static Gfx *buildSeg(s32 i, s32 s)
{
    Vtx *v = (Vtx *) portAllocHigh(sizeof(Vtx) * 6);
    Gfx *dl = (Gfx *) portAllocHigh(sizeof(Gfx) * 8), *g = dl;   /* F3D: gSP2Triangles = two commands */
    f32 P[6][2];
    s32 k;
    if (v == NULL || dl == NULL) return NULL;
    segPoly(i, s, P);
    for (k = 0; k < 6; k++) bmVtx(&v[k], P[k][0], P[k][1], BM_SEG_Z, 255, 255, 255);
    gSPVertex(g++, v, 6, 0);
    gSP2Triangles(g++, 0, 1, 2, 0, 0, 2, 3, 0);
    gSP2Triangles(g++, 0, 3, 4, 0, 0, 4, 5, 0);
    gSPEndDisplayList(g++);
    return dl;
}

static Gfx *buildDot(void)
{
    enum { N = 12 };
    Vtx *v = (Vtx *) portAllocHigh(sizeof(Vtx) * (N + 1));
    Gfx *dl = (Gfx *) portAllocHigh(sizeof(Gfx) * (N + 4)), *g = dl;
    f32 tn = tanf(BM_SLANT), dy = BM_DOT_R + 0.15f - BM_DIG_H / 2.0f;
    f32 cx = (kDigX[1] + kDigX[2]) / 2.0f + dy * tn, cy = BM_DIG_Y0 + BM_DOT_R + 0.15f;
    s32 k;
    if (v == NULL || dl == NULL) return NULL;
    bmVtx(&v[0], cx, cy, BM_SEG_Z, 255, 255, 255);
    for (k = 0; k < N; k++)
    {
        f32 a = (f32) k * 6.28318530718f / (f32) N;
        bmVtx(&v[1 + k], cx + BM_DOT_R * cosf(a), cy + BM_DOT_R * sinf(a), BM_SEG_Z, 255, 255, 255);
    }
    gSPVertex(g++, v, N + 1, 0);
    for (k = 0; k < N; k++) gSP1Triangle(g++, 0, 1 + k, 1 + (k + 1) % N, 0);
    gSPEndDisplayList(g++);
    return dl;
}

/* the cap's light: build_bomb6m.py shade() for 'cap' (satin burgundy, baked
 * key light + soft highlight, AO ~0.92) times the cap texture (~0.93 grey) */
static void capColour(f32 nx, f32 ny, f32 nz, u8 *rgb)
{
    static const f32 L[3] = { -0.3654f, 0.4872f, 0.8120f };   /* LDIR normalised */
    static const f32 H[3] = { -0.3346f, 0.3953f, 0.8554f };   /* (LDIR + VDIR) normalised */
    static const f32 base[3] = { 0.4784f, 0.0784f, 0.1255f }; /* #7a1420 */
    static const f32 spc[3] = { 1.0f, 0.8f, 0.8f }, tex[3] = { 0.93f, 0.90f, 0.90f };
    f32 lam = nx * L[0] + ny * L[1] + nz * L[2], sh = nx * H[0] + ny * H[1] + nz * H[2];
    f32 k, sp;
    s32 c;
    if (lam < 0.0f) lam = 0.0f;
    if (sh < 0.0f) sh = 0.0f;
    k = 0.60f + 0.55f * lam;
    sp = powf(sh, 26.0f);
    for (c = 0; c < 3; c++)
    {
        f32 v = (base[c] * k * 0.9616f + 0.40f * sp * spc[c] * 0.96f) * tex[c];
        if (v > 1.0f) v = 1.0f;
        rgb[c] = (u8) (v * 255.0f + 0.5f);
    }
}

/* a lathe of the profile: one strip per profile edge (its own normal along
 * the profile, smooth round the axis), loaded 8 + 8 vertices at a time */
static Gfx *buildCap(const f32 (*prof)[2], s32 np, s32 segs)
{
    enum { CH = 7 };   /* quads per load */
    s32 chunks = (segs + CH - 1) / CH, e, c, k;
    Vtx *v = (Vtx *) portAllocHigh(sizeof(Vtx) * (u32) ((np - 1) * chunks * 2 * (CH + 1)));
    Gfx *dl = (Gfx *) portAllocHigh(sizeof(Gfx) * (u32) ((np - 1) * chunks * (1 + 2 * CH) + 1)), *g = dl;   /* F3D: 2 per gSP2Triangles */
    Vtx *vp = v;
    if (v == NULL || dl == NULL) return NULL;
    for (e = 0; e + 1 < np; e++)
    {
        f32 r0 = prof[e][0], y0 = prof[e][1], r1 = prof[e + 1][0], y1 = prof[e + 1][1];
        f32 dr = r1 - r0, dy = y1 - y0, len = sqrtf(dr * dr + dy * dy), nr, ny;
        if (len < 1e-6f) continue;
        nr = dy / len; ny = -dr / len;   /* outward / up */
        for (c = 0; c < chunks; c++)
        {
            s32 a0 = c * CH, n = (segs - a0) < CH ? (segs - a0) : CH;
            Vtx *base = vp;
            for (k = 0; k <= n; k++)
            {
                f32 a = (f32) (a0 + k) * 6.28318530718f / (f32) segs, ca = cosf(a), sa = sinf(a);
                u8 rgb[3];
                capColour(nr * ca, ny, nr * sa, rgb);
                bmVtx(&vp[k], r0 * ca, y0, BM_CAP_Z + r0 * sa, rgb[0], rgb[1], rgb[2]);
                bmVtx(&vp[n + 1 + k], r1 * ca, y1, BM_CAP_Z + r1 * sa, rgb[0], rgb[1], rgb[2]);
            }
            gSPVertex(g++, base, 2 * (n + 1), 0);
            for (k = 0; k < n; k++)
                gSP2Triangles(g++, k, k + 1, n + 2 + k, 0, k, n + 2 + k, n + 1 + k, 0);
            vp += 2 * (n + 1);
        }
    }
    gSPEndDisplayList(g++);
    return dl;
}

static s32 bmInit(void)
{
    s32 i, s;
    if (sReady >= 0) return sReady;
    sReady = 0;
    for (i = 0; i < 4; i++)
        for (s = 0; s < 7; s++)
            if ((sSegDl[i][s] = buildSeg(i, s)) == NULL) return 0;
    if ((sDotDl = buildDot()) == NULL) return 0;
    if ((sCapDl[BM_HQ] = buildCap(kCapHq, BM_CAP_HQ_N, BM_CAP_HQ_SEGS)) == NULL) return 0;
    if ((sCapDl[BM_LQ] = buildCap(kCapLq, BM_CAP_LQ_N, BM_CAP_LQ_SEGS)) == NULL) return 0;
    sReady = 1;
    return 1;
}

static void bmMulf(f32 a[4][4], f32 b[4][4], f32 o[4][4])
{
    s32 i, j, k;
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
        {
            f32 v = 0.0f;
            for (k = 0; k < 4; k++) v += a[i][k] * b[k][j];
            o[i][j] = v;
        }
}

/* the prop's modelview (render_pos[0]: PchrbombcaseZ has one matrix; still
 * float in the opaque pass), Vtx precision undone, moved dz along model Z */
static Mtx *bmMatrix(Model *model, f32 dz)
{
    f32 l[4][4], o[4][4];
    Mtx *m;
    if (model->render_pos == NULL || model->obj == NULL || model->obj->numMatrices < 1) return NULL;
    memset(l, 0, sizeof(l));
    l[0][0] = l[1][1] = l[2][2] = 1.0f / BM_PREC;
    l[3][2] = dz;
    l[3][3] = 1.0f;
    bmMulf(l, model->render_pos[0].pos.m, o);
    if (!(o[3][2] == o[3][2])) return NULL;
    if ((m = dynAllocateMatrix()) == NULL) return NULL;
    matrix_4x4_f32_to_s32(o, (s32 (*)[4]) m);
    return m;
}

static Gfx *bmBegin(Gfx *gdl, Mtx *m, s32 flat)
{
    gDPPipeSync(gdl++);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gSPTexture(gdl++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
    if (flat)
    {   /* the lit segments: the plain colour */
        gDPSetCombineLERP(gdl++, 0, 0, 0, PRIMITIVE, 0, 0, 0, 1, 0, 0, 0, PRIMITIVE, 0, 0, 0, 1);
    }
    else
    {   /* the cap: its baked vertex light */
        gDPSetCombineLERP(gdl++, 0, 0, 0, SHADE, 0, 0, 0, 1, 0, 0, 0, SHADE, 0, 0, 0, 1);
    }
    if (flat)
    {   /* the digits: coplanar with the glass */
        gDPSetRenderMode(gdl++, G_RM_AA_ZB_OPA_DECAL, G_RM_AA_ZB_OPA_DECAL2);
    }
    else
    {
        gDPSetRenderMode(gdl++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    }
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gSPMatrix(gdl++, m, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
    return gdl;
}

static Gfx *bmEnd(Gfx *gdl)
{
    gDPPipeSync(gdl++);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    return gdl;
}

/* which bomb OBJ the instance draws: 0 none (ROM / another model), else 1 + q */
static s32 bmObjQ(Model *m)
{
    const char *obj = portModelInstObj(m);
    if (obj == NULL || strstr(obj, "chrbomb6m") == NULL) return 0;
    return 1 + (strstr(obj, "_hq.obj") != NULL ? BM_HQ : BM_LQ);
}

Gfx *portBomb6mDraw(PropRecord *prop, Gfx *gdl, s32 opaque)
{
    WeaponObjRecord *w;
    Bomb *b;
    Mtx *m, *mc;
    char txt[8];
    s32 q, i, s;
    f32 pl;
    if (!opaque || gdl == NULL || prop == NULL || prop->type != PROP_TYPE_WEAPON || (w = prop->weapon) == NULL) return gdl;
    if (w->weaponnum != ITEM_BOMBCASE || w->model == NULL || !portBomb6mOn()) return gdl;
    if ((q = bmObjQ(w->model)) == 0) return gdl;   /* the ROM case: no overlay */
    q -= 1;
    if (!bmInit()) return gdl;
    b = findBomb(w);
    pl = b != NULL ? plungerAt(b->pressT) : 0.0f;
    if ((m = bmMatrix(w->model, 0.0f)) == NULL) return gdl;
    if ((mc = pl > 0.0f ? bmMatrix(w->model, BM_STROKE * BM_SW * pl) : m) == NULL) return gdl;   /* down = +Z */
    /* the plunger cap (always: it is not in the world OBJ) */
    gdl = bmBegin(gdl, mc, 0);
    gSPDisplayList(gdl++, sCapDl[q]);
    gdl = bmEnd(gdl);
    if (b == NULL || b->state == 0 || b->state == 3) return gdl;   /* a lying (not placed) bomb case: display dark */
    fmtTime(b->state == 2 ? 0 : b->remain, txt);
    gdl = bmBegin(gdl, m, 1);
    gDPSetPrimColor(gdl++, 0, 0, 255, 22, 12, 255);
    for (i = 0; i < 4; i++)
    {
        s32 d = txt[i < 2 ? i : i + 1] - '0', bits = (d >= 0 && d <= 9) ? kDigSeg[d] : 0;
        for (s = 0; s < 7; s++) if (bits & (1 << s)) gSPDisplayList(gdl++, sSegDl[i][s]);
    }
    gSPDisplayList(gdl++, sDotDl);
    gdl = bmEnd(gdl);
    for (i = 0; i < 8; i++) b->shown[i] = txt[i];
    b->draws++; b->shownQ = q; b->plunger = pl;
    return gdl;
}

/* ------------------------------------------------- Facility loadout --- */
#define BM_FAC_AMMO 1
static void bmFacility(void)
{
    static s32 on = -1, given;
    if (on < 0) { const char *e = getenv("GE_BOMB6M_FACILITY"); on = !(e != NULL && e[0] == '0'); }
    if (!on || !portBomb6mOn()) { if (!portArkLive()) given = 0; return; }
    if (!(portArkArrived() & (1 << 2))) { given = 0; return; }   /* not in the Facility yet (or a new load / restart) */
    if (given) return;
    given = 1;
    weaponLoadProjectileModels(ITEM_BOMBCASE);
    if (!bondinvHasInvItem(ITEM_BOMBCASE)) bondinvAddInvItem(ITEM_BOMBCASE);
    give_cur_player_ammo(AMMO_BOMBCASE, BM_FAC_AMMO);
    printf("ge: bomb6m: Facility arrival: the 6-minute bomb (bomb case, %d) added\n", BM_FAC_AMMO);
}

#ifdef MIDAS_DEV_HARNESS
static void bmCheck(void);
#endif

void portBomb6mTick(void)
{
    bmFacility();
    detTick();
#ifdef MIDAS_DEV_HARNESS
    {
        static s32 mode = -1;
        if (mode < 0) { const char *e = getenv("GE_BOMB6M_CHECK"); mode = e != NULL ? atoi(e) : 0; }
        if (mode == 1) bmCheck();
    }
#endif
}


#ifdef MIDAS_DEV_HARNESS
/* GE_BOMB6M_CHECK=1 (dev, box only) with GE_STAGE=dam GE_ARK_SPAWN_GASHALL=1
 * (no GE_TRAINV3TEX - it pins HQ Mode; midas.ini hq_mode=1), 007: the
 * Facility arrival loadout has the bomb; Bond takes it out (held model
 * logged), walks up to the nearest bottling tank and places it on the tank
 * face with the fire button, then
 *   a) 06.00 drawn on the display, 05.59 one second later,
 *   b) the action button: plunger down, 03.00,
 *   c) HQ Mode -> Original -> HQ (the settings switch) on the placed bomb,
 *   d) the timer jumped to 00.04: 00.00, the detonation chain, the stock
 *      explosions round Bond; Bond's invincibility is then dropped - he dies.
 * "bomb6m: shot <name>" lines ask the runner for a screenshot. */
extern s32 portArkConCmd(const char *cmd);
extern s32 g_PortGotoActive, g_PortGotoStickX, g_PortGotoStickY, g_PortTrainFire, g_PortTrainUse;
extern s32 g_SurroundBondWithExplosionsFlag;
extern s32 portSwitchOptionSet(const char *key, s32 value);   /* port_switches.c */
extern s32 portHqMode(void);
extern const char *portModelActiveObj(const ModelFileHeader *hdr, Gfx *mtxCmd);
extern s32 stanTestLineUnobstructed(StandTile **pTile, f32 p_x, f32 p_z, f32 dest_x, f32 dest_z, int cdtypes, f32 unkHeight, f32 unkA, f32 unkB, f32 unkC);
extern void bondviewGetCollisionRadius(PropRecord *prop, f32 *radius, f32 *height, f32 *a);
extern f32 fabsf(f32);
extern int strcmp(const char *, const char *);

#define BC_STANDOFF 190.0f
static PropRecord *bcWalk(PropRecord *p, s32 depth)
{
    for (; p != NULL && depth < 8; p = depth == 0 ? p->next : p->prev)
    {
        PropRecord *c;
        if (p->type == PROP_TYPE_WEAPON && p->weapon != NULL && p->weapon->weaponnum == ITEM_BOMBCASE && findBomb(p->weapon) != NULL) return p;
        if (p->child != NULL && (c = bcWalk(p->child, depth + 1)) != NULL) return c;
    }
    return NULL;
}

static PropRecord *bcPickTank(f32 *sx, f32 *sz)
{
    PropRecord *p, *b = g_CurrentPlayer->prop, *best = NULL;
    f32 bd = 1e30f, r = 0, hh = 0, aa = 0;
    bondviewGetCollisionRadius(b, &r, &hh, &aa);
    for (p = g_ActivePropsHead; p != NULL; p = p->next)
    {
        f32 dx, dz, d, x, z;
        StandTile *st = b->stan;
        if (p->type != PROP_TYPE_OBJ || p->obj == NULL || p->obj->obj != PROP_GASTANK) continue;
        if (fabsf(p->pos.y - b->pos.y) > 400.0f) continue;
        dx = p->pos.x - b->pos.x; dz = p->pos.z - b->pos.z; d = sqrtf(dx * dx + dz * dz);
        if (d < BC_STANDOFF + 40.0f) continue;
        x = p->pos.x - dx / d * BC_STANDOFF; z = p->pos.z - dz / d * BC_STANDOFF;
        if (st == NULL || !stanTestLineUnobstructed(&st, b->pos.x, b->pos.z, x, z, CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER, hh, aa, 0.0f, 1.0f)) continue;
        if (d < bd) { bd = d; best = p; *sx = x; *sz = z; }
    }
    return best;
}

static s32 bcLineBlocked(f32 yaw, f32 len)
{
    PropRecord *b = g_CurrentPlayer->prop;
    StandTile *st = b->stan;
    f32 r = 0, hh = 0, aa = 0, th = yaw * (f32) M_PI / 180.0f;
    bondviewGetCollisionRadius(b, &r, &hh, &aa);
    if (st == NULL) return 0;
    return !stanTestLineUnobstructed(&st, b->pos.x, b->pos.z, b->pos.x - sinf(th) * len, b->pos.z + cosf(th) * len, CDTYPE_OBJS, hh, aa, 0.0f, 1.0f);
}

static s32 bcScanTank(f32 yaw0, f32 *yaw, f32 *dist)
{
    s32 i, best = 1000, lo, hi, k;
    u8 bl[121];
    f32 a, z;
    for (i = 0; i <= 120; i++) bl[i] = (u8) bcLineBlocked(yaw0 - 60.0f + (f32) i, 400.0f);
    for (i = 0; i <= 120; i++)
        if (bl[i] && (best == 1000 || abs(i - 60) < abs(best - 60))) best = i;
    if (best == 1000) return 0;
    for (lo = best; lo > 0 && bl[lo - 1]; lo--) { }
    for (hi = best; hi < 120 && bl[hi + 1]; hi++) { }
    *yaw = yaw0 - 60.0f + (f32) (lo + hi) * 0.5f;
    for (a = 0.0f, z = 400.0f, k = 0; k < 14; k++)
    {
        f32 mm = (a + z) * 0.5f;
        if (bcLineBlocked(*yaw, mm)) z = mm; else a = mm;
    }
    *dist = z;
    return 1;
}

static f32 bcYawTo(f32 x, f32 z)
{
    PropRecord *b = g_CurrentPlayer->prop;
    return atan2f(-(x - b->pos.x), z - b->pos.z) * (180.0f / (f32) M_PI);
}

static s32 bcHandReady(void)
{
    struct player *p = g_CurrentPlayer;
    return getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_BOMBCASE && p->hand_item[GUNRIGHT] == ITEM_BOMBCASE
        && p->field_2A44[GUNRIGHT] == -1 && p->hand_invisible[GUNRIGHT] >= 0;
}

static void bcLog(const char *tag, PropRecord *p)
{
    Bomb *b = p != NULL ? findBomb(p->weapon) : NULL;
    const char *obj = (p != NULL && p->weapon->model != NULL) ? portModelInstObj(p->weapon->model) : NULL;
    if (b == NULL) { printf("bomb6m: check: %s: bomb gone\n", tag); return; }
    printf("bomb6m: check: %s: remain %d ticks, display %s (%d draws, %s cap), plunger %.2f, presses %d, timer %d, model %s, parent %s, dist %.0f\n",
           tag, (int) b->remain, b->draws ? b->shown : "-", (int) b->draws, b->shownQ == BM_HQ ? "HQ" : "LQ", b->plunger, (int) b->presses,
           (int) p->weapon->timer, obj ? obj : "ROM",
           p->parent == NULL ? "none" : (p->parent->type == PROP_TYPE_OBJ && p->parent->obj && p->parent->obj->obj == PROP_GASTANK) ? "bottling tank" : "prop",
           distToBond(p));
}

static void bmCheck(void)
{
    static s32 phase, t, fp, sub, stillT, scans, fails, draws0, pass[5], stock = -1;
    static f32 lastX, lastZ, aimYaw, goX, goZ, surf, maxPl;
    static PropRecord *tank, *bp;
    struct player *pl = g_CurrentPlayer;
    PropRecord *b;
    Bomb *bb;
    if (phase >= 99 || pl == NULL || (b = pl->prop) == NULL) return;
    if (stock < 0) { const char *e = getenv("GE_NOMODELS"); stock = e != NULL && e[0] != '0'; }   /* the ROM bomb case: no OBJ, no overlay */
    if (phase < 20) g_PlayerInvincible = 1;   /* dev check: Bond stands next to the bomb */
    if (g_ClockTimer > 0) t += g_ClockTimer;
    if (phase >= 6 && phase < 20 && bp != NULL)
    {   /* look at the bomb */
        f32 dx = bp->pos.x - b->pos.x, dz = bp->pos.z - b->pos.z;
        pl->vv_theta = bcYawTo(bp->pos.x, bp->pos.z);
        pl->vv_verta = atan2f(bp->pos.y - b->pos.y, sqrtf(dx * dx + dz * dz)) * (180.0f / (f32) M_PI);
    }
    bb = bp != NULL && bp->weapon != NULL ? findBomb(bp->weapon) : NULL;
    switch (phase)
    {
    case 0:
        if (g_CameraMode != CAMERAMODE_FP) { fp = 0; return; }
        if (g_ClockTimer > 0) fp += g_ClockTimer;
        if (fp < 90) return;
        if (!(portArkArrived() & (1 << 2))) printf("bomb6m: check: console ark_gashall %s\n", portArkConCmd("ark_gashall") ? "queued" : "REFUSED");
        phase = 1; t = 0; return;
    case 1:
        if (t < 150) return;
        printf("bomb6m: check: Facility, Bond %.0f %.0f %.0f room %d: bomb in the inventory %d (ammo %d), module %s\n", b->pos.x, b->pos.y, b->pos.z,
               b->stan ? (int) b->stan->room : -1, (int) bondinvHasInvItem(ITEM_BOMBCASE), (int) get_ammo_count_for_weapon(ITEM_BOMBCASE),
               portBomb6mOn() ? "on" : "OFF");
        if (!bondinvHasInvItem(ITEM_BOMBCASE)) fails++;
        currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_BOMBCASE);
        phase = 2; t = 0; return;
    case 2:
        pl->vv_verta = -8.0f;
        if (!bcHandReady() && t < 240) return;
        if (t < 90) return;
        {
            const char *obj = portModelActiveObj(&pl->copy_of_body_obj_header[GUNRIGHT], NULL);
            printf("bomb6m: check: held: weapon %d, model %s\n", (int) getCurrentPlayerWeaponId(GUNRIGHT), obj ? obj : "ROM");
            if (stock ? obj != NULL : (obj == NULL || strstr(obj, "bomb6m_hq.obj") == NULL)) { fails++; printf("bomb6m: check: held model WRONG\n"); }
        }
        printf("bomb6m: shot bomb6m_held\n");
        tank = bcPickTank(&goX, &goZ);
        printf("bomb6m: check: %s\n", tank ? "walking up to the nearest bottling tank" : "no tank reachable - placing from here");
        lastX = b->pos.x; lastZ = b->pos.z; stillT = 0;
        phase = 3; sub = 0; t = 0; return;
    case 3:
        pl->vv_verta = 0.0f;
        if (sub == 0)
        {
            f32 dx = goX - b->pos.x, dz = goZ - b->pos.z, d = sqrtf(dx * dx + dz * dz);
            f32 mv = fabsf(b->pos.x - lastX) + fabsf(b->pos.z - lastZ);
            lastX = b->pos.x; lastZ = b->pos.z;
            if (tank != NULL && d > 12.0f)
            {
                pl->vv_theta = bcYawTo(goX, goZ);
                g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = d > 60.0f ? 60 : 25;
                if (t > 30 && mv < 0.2f) stillT += g_ClockTimer > 0 ? g_ClockTimer : 1; else stillT = 0;
                if (stillT < 20 && t < 12 * 60) return;
            }
            g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
            sub = 1; t = 0; return;
        }
        if (sub == 1)
        {
            f32 y = 0, d = 0;
            aimYaw = tank ? bcYawTo(tank->pos.x, tank->pos.z) : pl->vv_theta;
            if (tank && bcScanTank(aimYaw, &y, &d)) { aimYaw = y; surf = d; } else surf = 0;
            pl->vv_theta = aimYaw;
            sub = (surf > 125.0f && ++scans < 3) ? 2 : 3; t = 0; lastX = b->pos.x; lastZ = b->pos.z; return;
        }
        if (sub == 2)
        {
            f32 dx = b->pos.x - lastX, dz = b->pos.z - lastZ;
            pl->vv_theta = aimYaw;
            if (sqrtf(dx * dx + dz * dz) < surf - 110.0f && t < 4 * 60) { g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 30; return; }
            g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
            sub = 1; t = 0; return;
        }
        pl->vv_theta = aimYaw;
        if (t < 40 || !bcHandReady()) return;
        printf("bomb6m: check: facing the tank face, %.0f away\n", surf);
        phase = 4; sub = 0; t = 0; return;
    case 4:   /* place it with the fire button */
        pl->vv_theta = aimYaw; pl->vv_verta = -2.0f;
        if (sub == 0) { if (t < 20) return; g_PortTrainFire = 1; if (t < 30) return; g_PortTrainFire = 0; sub = 1; t = 0; return; }
        bp = bcWalk(g_ActivePropsHead, 0);
        if (bp == NULL && t < 3 * 60) return;
        printf("bomb6m: check: placed with the fire button: %s\n", bp ? "ok" : "NOT FOUND");
        if (bp == NULL) { fails++; phase = 30; t = 0; return; }
        phase = 5; t = 0; return;
    case 5:   /* settle on the tank */
        if (t < 8) { bcLog("just placed", bp); return; }
        if (t < 20) return;
        bcLog("a) placed", bp);
        pass[0] = bb != NULL && (stock ? bb->draws == 0 && bb->remain > BOMB6M_FUSE - BOMB6M_SEC : bb->draws > 0 && strcmp(bb->shown, "06.00") == 0);
        printf("bomb6m: shot bomb6m_0600\n");
        phase = 6; t = 0; return;
    case 6:   /* a) 05.59 one second in */
        if (bb == NULL) { fails++; phase = 30; return; }
        if ((stock ? bb->remain > BOMB6M_FUSE - BOMB6M_SEC : strcmp(bb->shown, "06.00") == 0) && t < 5 * 60) return;   /* the first frame drawn after the second */
        bcLog("a) one second later", bp);
        pass[0] = pass[0] && (stock || strcmp(bb->shown, "05.59") == 0) && bb->remain > BOMB6M_FUSE - 2 * BOMB6M_SEC;
        printf("bomb6m: check: a) mounted + 06.00 -> 05.59: %s\n", pass[0] ? "PASS" : "FAIL");
        phase = 60; t = 0; return;
    case 60:  /* the showcase: a few steps back, the bomb on the tank in view */
        if (distToBond(bp) < 120.0f && t < 3 * 60) { g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = -40; return; }
        g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
        if (t < 3 * 60 + 40 && distToBond(bp) < 120.0f) return;
        phase = 61; t = 0; return;
    case 61:
        if (t < 40) return;
        bcLog("showcase", bp);
        printf("bomb6m: shot bomb6m_showcase\n");
        phase = 62; t = 0; return;
    case 62:  /* back in, close to it */
        if (t < 90) return;
        if (distToBond(bp) > 60.0f && t < 90 + 3 * 60) { g_PortGotoActive = 1; g_PortGotoStickX = 0; g_PortGotoStickY = 30; return; }
        g_PortGotoActive = 0; g_PortGotoStickX = g_PortGotoStickY = 0;
        phase = 7; t = 0; return;
    case 7:   /* 05.57 or so for the record, then the action button */
        if (t < 150) return;
        bcLog("a) counting", bp);
        printf("bomb6m: shot bomb6m_counting\n");
        phase = 70; t = 0; return;
    case 70:
        if (t < 75) return;
        s_holdPlunger = 1; maxPl = 0.0f;
        g_PortTrainUse = 1; phase = 8; t = 0; return;
    case 8:   /* b) */
        if (t >= 6) g_PortTrainUse = 0;
        if (bb != NULL && bb->plunger > maxPl) maxPl = bb->plunger;
        if (t < 30) return;
        bcLog("b) pressed", bp);
        pass[1] = bb != NULL && bb->presses == 1 && bb->remain <= BOMB6M_SHORT && bb->remain > BOMB6M_SHORT - 2 * BOMB6M_SEC
                  && (stock || ((strcmp(bb->shown, "03.00") == 0 || strcmp(bb->shown, "02.59") == 0) && maxPl > 0.99f));
        printf("bomb6m: check: b) action button: plunger %.2f of the stroke (%.2f model units), display %s: %s\n", maxPl,
               maxPl * BM_STROKE * BM_SW, bb ? bb->shown : "-", pass[1] ? "PASS" : "FAIL");
        printf("bomb6m: shot bomb6m_pressed\n");
        phase = 9; t = 0; return;
    case 9:
        if (t < 60) return;
        s_holdPlunger = 0;
        if (t < 120) return;
        bcLog("b) plunger back up", bp);
        printf("bomb6m: check: settings -> HQ Mode Original (low-poly)\n");
        draws0 = bb ? bb->draws : 0;
        portSwitchOptionSet("hq_mode", 0);
        phase = 10; t = 0; return;
    case 10:  /* c) */
        if (t < 60) return;
        {
            const char *obj = portModelInstObj(bp->weapon->model);
            pass[2] = stock ? obj == NULL : obj != NULL && strstr(obj, "chrbomb6m.obj") != NULL && bb != NULL && bb->draws > draws0 && bb->shownQ == BM_LQ;
            bcLog("c) Original", bp);
        }
        printf("bomb6m: shot bomb6m_lq\n");
        phase = 11; t = 0; return;
    case 11:
        if (t < 45) return;
        printf("bomb6m: check: settings -> HQ Mode HQ\n");
        draws0 = bb ? bb->draws : 0;
        portSwitchOptionSet("hq_mode", 1);
        phase = 12; t = 0; return;
    case 12:
        if (t < 60) return;
        {
            const char *obj = portModelInstObj(bp->weapon->model);
            pass[2] = pass[2] && (stock ? obj == NULL : obj != NULL && strstr(obj, "chrbomb6m_hq.obj") != NULL && bb != NULL && bb->draws > draws0 && bb->shownQ == BM_HQ);
            bcLog("c) HQ again", bp);
        }
        printf("bomb6m: check: c) live HQ Mode switch on the placed bomb: %s\n", pass[2] ? "PASS" : "FAIL");
        printf("bomb6m: shot bomb6m_hq\n");
        phase = 13; t = 0; return;
    case 13:  /* d) jump to 00.04 */
        if (t < 120) return;
        if (bb != NULL) { bb->remain = 4 * BOMB6M_SEC; bb->lastSec = 0; bp->weapon->timer = (s16) bb->remain; }
        printf("bomb6m: check: d) timer set to 00.04\n");
        phase = 14; sub = 0; t = 0; return;
    case 14:
        if (bb != NULL && bb->state == 2)
        {
            /* wait for a draw of 00.00 (slow frames under load) */
            if (sub == 0 && bb->hold >= 6 && (stock || strcmp(bb->shown, "00.00") == 0 || bb->hold >= 24)) {
                s_holdZero = 1; bcLog("d) zero", bp); printf("bomb6m: shot bomb6m_0000\n"); pass[3] = stock || strcmp(bb->shown, "00.00") == 0; sub = 1; t = 0;
            }
            if (sub == 1 && t >= 120) { s_holdZero = 0; sub = 2; }
            return;
        }
        if (bb != NULL && t < 10 * 60) return;
        if (s_detonations == 0 && t < 10 * 60) return;
        printf("bomb6m: check: d) detonations %d, bomb %s\n", (int) s_detonations, bcWalk(g_ActivePropsHead, 0) ? "STILL THERE" : "gone (blown up)");
        bp = NULL;
        phase = 15; t = 0; return;
    case 15:
        if (t == 30 || (t > 30 && t - g_ClockTimer < 30)) printf("bomb6m: shot bomb6m_boom\n");
        if (t < 120) return;
        pass[3] = pass[3] && s_detonations == 1 && g_SurroundBondWithExplosionsFlag && bcWalk(g_ActivePropsHead, 0) == NULL;
        printf("bomb6m: check: d) 00.00 -> detonation: %d blasts so far, explosions round Bond %d: %s\n", (int) s_det.n,
               (int) g_SurroundBondWithExplosionsFlag, pass[3] ? "PASS" : "FAIL");
        printf("bomb6m: check: invincibility off - the blast takes Bond\n");
        phase = 20; t = 0; return;
    case 20:
        g_PlayerInvincible = 0;
        if (!pl->bonddead && t < 20 * 60) return;
        pass[4] = pl->bonddead != 0;
        printf("bomb6m: check: Bond %s after %.1f s\n", pl->bonddead ? "dead - the mission ends (blown up)" : "STILL ALIVE", (f32) t / 60.0f);
        phase = 30; t = 0; return;
    case 30:
        printf("bomb6m: check: result a=%s b=%s c=%s d=%s bond=%s, %d other failure(s): %s\n", pass[0] ? "PASS" : "FAIL", pass[1] ? "PASS" : "FAIL",
               pass[2] ? "PASS" : "FAIL", pass[3] ? "PASS" : "FAIL", pass[4] ? "PASS" : "FAIL", (int) fails,
               (pass[0] && pass[1] && pass[2] && pass[3] && pass[4] && fails == 0) ? "PASS" : "FAIL");
        printf("bomb6m: check: done\n");
        g_PortTrainFire = g_PortTrainUse = 0; g_PortGotoActive = 0;
        phase = 99; return;
    }
}
#endif
