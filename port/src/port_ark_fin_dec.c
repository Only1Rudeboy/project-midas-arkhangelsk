/* Facility Finale: the film door decoder (see port_ark_fin_dec.h). Runtime only; the stock setup and the ROM are
 * untouched, the mesh is the self-authored Door Decoder v3 (port/assets/custom_props). */
#include <stdio.h>
#include <string.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern float sqrtf(float);
extern float fabsf(float);
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/chr.h"
#include "game/chraction.h"
#include "game/propobj.h"
#include "game/stan.h"
#include "game/gun.h"
#include "game/matrixmath.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_dec.h"

extern void projectileFree(Projectile *projectile);   /* propobj.c */
extern s32 g_GlobalTimer;

extern f32 get_room_data_float2(void);
extern ObjectRecord *create_new_item_instance_of_model(PROP modelnum, s32 weaponid);
extern PropRecord *chrGiveWeapon(ChrRecord *self, s32 propId, ITEM_IDS item, s32 flags);
extern void gunInitProjectileObject(ObjectRecord *obj, coord3d *pos, StandTile *stan, Mtxf *matrix, coord3d *velocity, Mtxf *arg5, PropRecord *owner);
extern void objFreePermanently(ObjectRecord *obj, bool freeprop);
extern const char *portModelInstObj(Model *m);   /* port_models.c: the replacement OBJ the instance draws */
extern s32 portArkFacendRealDoor(f32 *cx, f32 *cy, f32 *cz, f32 *nx, f32 *nz, f32 *halfW, f32 *floorIn, f32 *floorOut, s32 *roomIn, s32 *roomOut);

#define FDEC "ark: facend: decoder"
/* Door Decoder v3 world model (build_decoder.py to_world: X = x*1.58 + 31.5, Y = -(z + 17.9)*1.58 - 44.5,
 * Z = y*1.58 + 41.5; face -Y, top +Z): the rear socket frame (design z -37.5) round the mount pocket (0, -3) */
#define DEC_SEAT_X   31.5f
#define DEC_SEAT_Y   (-13.53f)
#define DEC_SEAT_Z   36.76f
/* the device centre (design 0, 0, -17.9): held centred on the hand node, keypad out */
#define DEC_MID_X    31.5f
#define DEC_MID_Y    (-44.5f)
#define DEC_MID_Z    41.5f
#define DEC_FLAGS    (PROPFLAG_UNCOLLECTABLE | PROPFLAG_AIUNDROPPABLE | PROPFLAG_INVINCIBLE)

static struct {
    s32 state, n61, nHand, n68, nGone, takeT, plugT, onTicks;
    s32 seat61T;             /* GM-17: g_GlobalTimer when it went into the room-61 plate */
    WeaponObjRecord *slot;   /* SLOT61 / SLOT68 */
    PropRecord *hand;        /* HAND (Alec's GUNLEFT) */
    ChrRecord *alec;
    f32 seat[3], n[2], seatErr, faceDot, upDot;
} D;

static f32 sc(void) { f32 s = get_room_data_float2(); return s > 0.0001f ? s : 1.0f; }
const char *facend_dec_state_name(s32 st)
{
    static const char *const k[] = { "none", "slot61", "hand", "slot68", "gone" };
    return (st >= 0 && st <= FACEND_DEC_GONE) ? k[st] : "?";
}
s32 facend_dec_state(void) { return D.state; }
void facend_dec_note_ticks(s32 takeT, s32 plugT) { if (takeT >= 0) D.takeT = takeT; if (plugT >= 0) D.plugT = plugT; }

/* ours and still in the active prop list (a level load frees every prop: then the pointer is stale) */
static s32 liveObj(WeaponObjRecord *w)
{
    PropRecord *p;
    if (!w) return 0;
    for (p = g_ActivePropsHead; p != NULL; p = p->next)
        if (p->type == PROP_TYPE_WEAPON && p->weapon == w)
            return w->weaponnum == ITEM_DOORDECODER && (w->flags & DEC_FLAGS) == DEC_FLAGS;
    return 0;
}
static s32 handHeld(void)
{
    ChrRecord *a = D.alec;
    s32 i, ok = 0;
    if (!D.hand || !a || !g_ChrSlots) return 0;
    for (i = 0; i < g_NumChrSlots; i++) if (&g_ChrSlots[i] == a) { ok = 1; break; }   /* validate before touching it */
    return ok && a->prop && a->model && a->weapons_held[GUNLEFT] == D.hand && D.hand->weapon && D.hand->weapon->weaponnum == ITEM_DOORDECODER;
}
static void freeSlot(void)
{
    if (liveObj(D.slot)) objFreePermanently((ObjectRecord *)D.slot, TRUE);
    D.slot = NULL;
}
static void freeHand(void)
{
    if (handHeld()) {
        ObjectRecord *o = D.hand->obj;
        chrSetFiring(D.alec, GUNLEFT, FALSE);
        D.alec->weapons_held[GUNLEFT] = NULL;
        if (o) objFreePermanently(o, TRUE);
    }
    D.hand = NULL;
}
void facend_dec_reset(const char *why)
{
    s32 had = D.state;
    if (had != FACEND_DEC_NONE && had != FACEND_DEC_GONE) { freeSlot(); freeHand(); }
    memset(&D, 0, sizeof D);
    if (had != FACEND_DEC_NONE) printf(FDEC ": reset (%s) from %s\n", why ? why : "", facend_dec_state_name(had));
}

/* stage unload / level load (QA 5.4): the stage's objects and chr slots go with it - only the pointers are dropped.
 * facend_dec_reset would walk them and could free a stale object (or one the next stage put at the same address). */
void facend_dec_forget(const char *why)
{
    s32 had = D.state;
    memset(&D, 0, sizeof D);
    if (had != FACEND_DEC_NONE) printf(FDEC ": forgotten (%s) from %s - nothing freed, the stage is gone\n", why ? why : "", facend_dec_state_name(had));
}

/* the plate frame (auth): centre, outward normal of the face (into room 61 / room 68) */
static void plate(s32 inside, f32 *x, f32 *y, f32 *z, f32 *nx, f32 *nz)
{
    f32 cx, cy, cz, dnx = 0.0f, dnz = -1.0f, hw, fi, fo; s32 ri, ro;
    if (portArkFacendRealDoor(&cx, &cy, &cz, &dnx, &dnz, &hw, &fi, &fo, &ri, &ro)) {
        f32 l = sqrtf(dnx * dnx + dnz * dnz);
        if (l > 0.5f) { dnx /= l; dnz /= l; } else { dnx = 0.0f; dnz = -1.0f; }
    }
    *x = FACEND_DEC_PLATE_X; *y = FACEND_DEC_PLATE_Y; *z = inside ? FACEND_DEC_PLATE68_Z : FACEND_DEC_PLATE61_Z;
    *nx = inside ? dnx : -dnx; *nz = inside ? dnz : -dnz;   /* the door normal points into the bottling room */
}
void facend_dec_spot(s32 inside, f32 *x, f32 *z, f32 *fx, f32 *fz)
{
    f32 px, py, pz, nx, nz;
    plate(inside, &px, &py, &pz, &nx, &nz);
    if (x) *x = px + nx * FACEND_DEC_REACH;
    if (z) *z = pz + nz * FACEND_DEC_REACH;
    if (fx) *fx = px;
    if (fz) *fz = pz;
}

/* one decoder seated in a plate: back (+Y) into the wall, top (+Z) up, the socket frame flush on the plate */
static WeaponObjRecord *seatIn(s32 inside)
{
    WeaponObjRecord *w;
    Mtxf m;
    coord3d pos, vel;
    StandTile *t;
    f32 px, py, pz, nx, nz, s = sc(), k, fy = 0.0f;
    plate(inside, &px, &py, &pz, &nx, &nz);
    {   coord3d q; q.x = (px + nx * 16.0f) * s; q.y = (py + 10.0f) * s; q.z = (pz + nz * 16.0f) * s;
        t = stanFindTileBelowPos(&q, NULL, &fy); }
    if (!t) { printf(FDEC ": no floor tile in front of the %s plate\n", inside ? "room-68" : "room-61"); return NULL; }
    w = (WeaponObjRecord *)create_new_item_instance_of_model(PROP_CHRDOORDECODER, ITEM_DOORDECODER);
    if (!w || !w->prop || !w->model) { printf(FDEC ": could not create the decoder prop\n"); return NULL; }
    w->flags |= DEC_FLAGS;
    k = w->model->scale;
    matrix_4x4_set_identity(&m);
    m.m[0][0] = nz;  m.m[0][1] = 0.0f; m.m[0][2] = -nx;   /* model X: along the wall (Y x Z) */
    m.m[1][0] = -nx; m.m[1][1] = 0.0f; m.m[1][2] = -nz;   /* model Y (the back): into the wall */
    m.m[2][0] = 0.0f; m.m[2][1] = 1.0f; m.m[2][2] = 0.0f; /* model Z (the top): up */
    pos.x = px * s - k * (m.m[0][0] * DEC_SEAT_X + m.m[1][0] * DEC_SEAT_Y + m.m[2][0] * DEC_SEAT_Z);
    pos.y = py * s - k * (m.m[0][1] * DEC_SEAT_X + m.m[1][1] * DEC_SEAT_Y + m.m[2][1] * DEC_SEAT_Z);
    pos.z = pz * s - k * (m.m[0][2] * DEC_SEAT_X + m.m[1][2] * DEC_SEAT_Y + m.m[2][2] * DEC_SEAT_Z);
    vel.x = vel.y = vel.z = 0.0f;
    gunInitProjectileObject((ObjectRecord *)w, &pos, t, &m, &vel, &m, NULL);
    if (w->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) {
        /* weaponCreate hands every weapon a projectile; left on, its landing slerp (no throw set it up) collapses
         * obj->mtx to zero within a few frames and the decoder vanishes - it is seated, not thrown */
        projectileFree(w->projectile);
        w->projectile = NULL;
        w->runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE;
    }
    D.n[0] = nx; D.n[1] = nz;
    D.seat[0] = px; D.seat[1] = py; D.seat[2] = pz;
    {   /* read back: the socket centre from the object's own matrix, against the plate */
        f32 *M = &w->mtx.m[0][0], sx, sy, sz, l0, l2;
        sx = (pos.x + M[0] * DEC_SEAT_X + M[4] * DEC_SEAT_Y + M[8] * DEC_SEAT_Z) / s;
        sy = (pos.y + M[1] * DEC_SEAT_X + M[5] * DEC_SEAT_Y + M[9] * DEC_SEAT_Z) / s;
        sz = (pos.z + M[2] * DEC_SEAT_X + M[6] * DEC_SEAT_Y + M[10] * DEC_SEAT_Z) / s;
        D.seatErr = sqrtf((sx - px) * (sx - px) + (sy - py) * (sy - py) + (sz - pz) * (sz - pz));
        l0 = sqrtf(M[4] * M[4] + M[5] * M[5] + M[6] * M[6]); l2 = sqrtf(M[8] * M[8] + M[9] * M[9] + M[10] * M[10]);
        D.faceDot = l0 > 0.0f ? -(M[4] * nx + M[6] * nz) / l0 : 0.0f;
        D.upDot = l2 > 0.0f ? M[9] / l2 : 0.0f;
    }
    printf(FDEC ": seated in the %s reader plate at %.1f %.1f %.1f (normal %.2f %.2f, model scale %.4f, world/auth %.3f, seat err %.2f, back.in %.2f top.up %.2f, mesh %s)\n",
           inside ? "room-68 (bottling room)" : "room-61", px, py, pz, nx, nz, k, s, D.seatErr, D.faceDot, D.upDot,
           portModelInstObj(w->model) ? portModelInstObj(w->model) : "ROM");
    return w;
}

s32 facend_dec_plug_outside(const char *why)
{
    if (D.state != FACEND_DEC_NONE) return 0;
    D.slot = seatIn(0);
    if (!D.slot) return 0;
    D.state = FACEND_DEC_SLOT61; D.n61++; D.seat61T = g_GlobalTimer;
    printf(FDEC ": Bond's decoder sits in the room-61 plate, the door unlocks (%s)\n", why ? why : "");
    return 1;
}
s32 facend_dec_alec_take(ChrRecord *a, const char *why)
{
    PropRecord *p;
    if (!a || !a->prop || !a->model || D.state == FACEND_DEC_HAND || D.state >= FACEND_DEC_SLOT68) return 0;
    if (a->weapons_held[GUNLEFT]) { printf(FDEC ": Alec's left hand is not free\n"); return 0; }
    freeSlot();
    p = chrGiveWeapon(a, PROP_CHRDOORDECODER, ITEM_DOORDECODER, PROPFLAG_WEAPON_LEFTHANDED);
    if (!p || !p->obj || a->weapons_held[GUNLEFT] != p) { printf(FDEC ": Alec could not take the decoder\n"); D.state = FACEND_DEC_NONE; return 0; }
    p->obj->flags |= DEC_FLAGS;
    chrSetFiring(a, GUNLEFT, FALSE);
    D.alec = a; D.hand = p;
    D.state = FACEND_DEC_HAND; D.nHand++;
    printf(FDEC ": Alec takes the decoder %s and holds it in his left hand (%s)\n", D.n61 ? "out of the room-61 plate" : "(his own)", why ? why : "");
    return 1;
}
s32 facend_dec_alec_plug(ChrRecord *a, const char *why)
{
    if (D.state == FACEND_DEC_SLOT68) return 1;
    if (D.state != FACEND_DEC_HAND) { if (!facend_dec_alec_take(a, "plug without a decoder in hand")) return 0; }
    freeHand();
    D.slot = seatIn(1);
    if (!D.slot) { D.state = FACEND_DEC_NONE; return 0; }
    D.state = FACEND_DEC_SLOT68; D.n68++;
    printf(FDEC ": Alec plugs the decoder into the bottling-room plate (%s)\n", why ? why : "");
    return 1;
}
void facend_dec_blast(const char *why)
{
    s32 was = D.state;
    if (was == FACEND_DEC_GONE) return;
    freeSlot(); freeHand();
    D.state = FACEND_DEC_GONE; D.nGone++;
    printf(FDEC ": the blast takes the decoder with the door (was %s, %s)\n", facend_dec_state_name(was), why ? why : "");
}

static s32 hasHq(const char *n) { for (; *n; n++) if (n[0] == '_' && n[1] == 'h' && n[2] == 'q') return 1; return 0; }

void facend_dec_info(FacendDecInfo *o)
{
    PropRecord *p;
    ObjectRecord *ob = NULL;
    f32 s = sc();
    memset(o, 0, sizeof *o);
    o->state = D.state; o->n61 = D.n61; o->nHand = D.nHand; o->n68 = D.n68; o->nGone = D.nGone;
    o->takeT = D.takeT; o->plugT = D.plugT; o->hq = -1;
    o->seat61T = D.n61 ? D.seat61T : -1;
    for (p = g_ActivePropsHead; p != NULL; p = p->next)
        if (p->type == PROP_TYPE_WEAPON && p->weapon && p->weapon->weaponnum == ITEM_DOORDECODER && (p->weapon->flags & DEC_FLAGS) == DEC_FLAGS) o->objs++;
    if (D.state == FACEND_DEC_SLOT61 || D.state == FACEND_DEC_SLOT68) {
        o->alive = liveObj(D.slot);
        if (o->alive) { s32 i; ob = (ObjectRecord *)D.slot; o->pflags = D.slot->prop->flags; o->rbits = (s32)D.slot->runtime_bitflags; o->flags2 = (s32)D.slot->flags2; o->regen = D.slot->prop->timetoregen; if (o->pflags & PROPFLAG_ONSCREEN) D.onTicks++; o->onTicks = D.onTicks; for (i = 0; i < 4; i++) o->rooms[i] = D.slot->prop->rooms[i] == 0xff ? -1 : D.slot->prop->rooms[i]; o->x = D.slot->prop->pos.x / s; o->y = D.slot->prop->pos.y / s; o->z = D.slot->prop->pos.z / s; }
        o->seatErr = D.seatErr; o->faceDot = D.faceDot; o->upDot = D.upDot;
    } else if (D.state == FACEND_DEC_HAND) {
        o->alive = handHeld();
        if (o->alive) {
            Model *m = D.hand->obj->model;
            ob = D.hand->obj;
            o->attached = m && m->attachedto == D.alec->model;
            o->handNode = o->attached && D.alec->model->obj && D.alec->model->obj->numSwitches > 5 && m->attachedto_objinst == D.alec->model->obj->Switches[5];
            o->x = D.alec->prop->pos.x / s; o->y = D.alec->prop->pos.y / s; o->z = D.alec->prop->pos.z / s;
        }
    }
    if (ob && ob->model) {
        const char *n = portModelInstObj(ob->model);
        o->hq = n ? hasHq(n) : -1;
    }
}

/* chrRenderHeldWeapon (propobj.c), after the stock left-hand turn: the decoder sits centred on the hand node with
 * the keypad out of the palm. Hand space is the chr model's; the decoder's own scale is applied after this. */
Mtxf *portArkFinDecoderGrip(ObjectRecord *obj, s32 hand, Mtxf *base)
{
    static Mtxf grip;
    f32 k;
    if (hand != GUNLEFT || D.state != FACEND_DEC_HAND || !D.hand || obj != D.hand->obj || !obj->model || !base) return NULL;
    k = obj->model->scale;
    matrix_4x4_set_identity(&grip);
    grip.m[3][0] = -k * DEC_MID_X;
    grip.m[3][1] = -k * DEC_MID_Y;
    grip.m[3][2] = -k * DEC_MID_Z;
    matrix_4x4_multiply_in_place(base, &grip);
    return &grip;
}
