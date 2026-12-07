/* Facility Finale GM-19 (FINALE_SPEC 5.8): the 6-minute bomb event between package 3 and package 4. See
 * port_ark_fin_bomb.h. Runtime only; the stock setup and the ROM are untouched. Coordinates are auth units (the
 * Facility placement of port_ark_setup.c, world = auth * get_room_data_float2()). The target tank and its faces are
 * read from the live gas-tank props and probed on the live floor (never hard-coded beyond the search point). */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
extern float atan2f(float, float);
extern float sqrtf(float);
extern float fabsf(float);
extern float sinf(float);
extern float cosf(float);
#include "bondtypes.h"
#include "bondconstants.h"
#include "snd.h"
#include "game/chr.h"
#include "game/chrai.h"
#include "game/player.h"
#include "game/bondview.h"
#include "game/propobj.h"
#include "game/stan.h"
#include "game/bg.h"
#include "game/dyn.h"
#include "game/gun.h"
#include "game/bgroomtrans.h"
#include "game/matrixmath.h"
#include "game/explosion.h"
#include "game/glass.h"
#include "port_ark_geo.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_bomb.h"
#include "port_bomb6m.h"

extern f32 get_room_data_float2(void);
extern s32 portArkLive(void);
extern s32 portArkFull(void);
extern s32 getPlayerCount(void);
extern s32 lvlGetControlsLockedFlag(void);
extern int bondinvAddInvItem(ITEM_IDS item);
extern int bondinvHasInvItem(ITEM_IDS item);
extern void give_cur_player_ammo(s32, s32);
extern ALBank *g_musicSfxBufferPtr;
extern s32 g_GlobalTimer;
extern Mtx *dynAllocateMatrix(void);
extern void matrix_4x4_f32_to_s32(f32 mf[4][4], s32 ms[4][4]);
extern void weaponLoadProjectileModels(s32 item);
extern s32 portBomb6mInfo(const struct WeaponObjRecord *w, s32 *remain, s32 *state, s32 *presses);
extern s32 portBomb6mDetonating(void);

#define FB "ark: facend: bomb"
#define TPS 60
#define FB_HALL ((f32)ARK_DY)
#define FB_FXS 8.0f
#define FB_MARK_BACK 0.0f   /* GM-28 #3 (t1018u): the marker box's back face lies on the tank surface */
#define FACEND_BOMB_USE_R 64.0f   /* GM-26: the 3:00 switch within this much of the bomb (auth) - generous: Bond 40 back and nudged by a body still reaches it */
extern void sub_GAME_7F0439B8(ObjectRecord *obj, coord3d *pos, StandTile *stan, coord3d *arg3);
extern void projectileFree(struct Projectile *p);

/* the film beats of this event, in Rudi's order (t888u-t891u). Own wording for every beat (not the film's script
 * text); edit here. */
static const char *const kLine[FBL_N] = {
    "",
    "Trevelyan: That's our cue, James - the party's starting!\n",            /* FBL_CLOSING  the glass is down */
    "Bond: Save me a seat at the bar!\n",                                      /* FBL_PINT */
    "Ourumov: Colonel Ourumov speaking! Drop your weapons and come out!\n",    /* FBL_COMEOUT  Bond on his way to the tank */
    "Bond: Never heard that one before.\n",                                    /* FBL_ORIGINAL */
    "Bond: Alec, mind the door - it's getting breezy in here!\n",              /* FBL_DRAFT    the door blast */
    "Bond: Alec?\n",                                                           /* FBL_ALECQ    the storm comes in */
    "Trevelyan: Don't hold back, James!\n",                                    /* FBL_ENGLAND  right before the shot */
    "Ourumov: Cease fire! One stray round and the tanks go up!\n",             /* FBL_HOLD */
    "Ourumov: Final warning! Step out with your hands where I can see them...\n", /* FBL_LASTCHANCE */
    "Ourumov: Wait!\n",                                                        /* FBL_WAIT */
    "Ourumov: There is no way out for you.\n",                                 /* FBL_CANTWIN  after the execution */
    "",                                                                        /* FBL_TIMER3   (HUD bottom) */
};

#define FB_QN 8
#define FB_GAP 110   /* ticks between two queued lines */
static struct {
    s32 armed, gaveBomb, absT;
    /* the target */
    PropRecord *tank; s32 tankOk, tankRoom, tankTry; f32 tx, tz, mx, my, mz, nx, nz, sx, sz;
    f32 bhx, bhz, bylo, byhi;   /* GM-28 #3: the tank's world box (auth) */
    f32 surfX, surfY, surfZ, surfR; s32 surfOk, surfVerts, surfSlab, surfHull;   /* GM-28 #3 (t1018u): the tank's real surface at the marker */
    f32 tr;   /* GM-28 #3: the tank's measured half-extent along the chosen face normal (auth); 0 = not measured */
    s32 markerOn, markerOnT, markerDraws, markerBeforeGlass, glassDown, glassT;
    /* the gate */
    s32 blockEarly, blockSpot, allowed, lastHintT;
    /* the plant */
    struct WeaponObjRecord *w; s32 thrown, thrownT, planted, plantT, onTank, parentTank; f32 plantDist;
    s32 comeOutDone;
    /* the timer */
    s32 remain, switched, switchT, switchCd, pressBlocked, countdown;
    /* protections */
    s32 shield, shieldHits, tankBlocked, tanksStart, cdSeen;
    /* the nervous soldier's hit */
    PropRecord *hitTank; s32 tankHits, tankFx, tankFxT, tankIdx; f32 hx, hy, hz, hnx, hnz;
    /* lines */
    s32 qId[FB_QN], qDelay[FB_QN], qN, lastLineT; const char *qTxt[FB_QN];
    s32 order[24], nOrder, saidT[FBL_N];
    s32 useOk, useFar, shotDet, shotDetT, snapped, promptOn, promptT, prompts;   /* GM-26 */
} B;

static f32 sc(void) { f32 s = get_room_data_float2(); return s > 0.0001f ? s : 1.0f; }
static s32 live(void) { return portArkLive() && portArkFull() && getPlayerCount() == 1; }
static StandTile *tileAt(f32 x, f32 yAuth, f32 z, f32 *fyWorld)
{
    coord3d q; f32 s = sc(), y = 0; StandTile *t;
    q.x = x * s; q.y = (yAuth + 40.0f) * s; q.z = z * s;
    t = stanFindTileBelowPos(&q, NULL, &y);
    if (fyWorld) *fyWorld = y;
    return t;
}
static s32 bondAuth(f32 *x, f32 *y, f32 *z)
{
    f32 s = sc();
    if (!g_CurrentPlayer || !g_CurrentPlayer->prop) return 0;
    *x = g_CurrentPlayer->prop->pos.x / s; *y = g_CurrentPlayer->prop->pos.y / s; *z = g_CurrentPlayer->prop->pos.z / s;
    return 1;
}
static s32 propListed(PropRecord *p)
{
    PropRecord *q;
    if (!p) return 0;
    for (q = g_ActivePropsHead; q; q = q->next) if (q == p) return 1;
    return 0;
}
static s32 isTank(PropRecord *p) { return p && p->type == PROP_TYPE_OBJ && p->obj && p->obj->obj == PROP_GASTANK; }
static f32 TR(void) { return B.tr > 1.0f ? B.tr : FACEND_BOMB_TANK_R; }
f32 facend_bomb_tank_radius(void) { return TR(); }
/* GM-28 #3 (Rudi t978u: the marker floated next to a pillar): the tank's world box from its own model bbox (the 8
 * corners through the object matrix, auth units) - the marker / stand spot / plant point sit on that box's face,
 * not at a constant radius around the prop origin (the stock tank's origin is not its centre). 1 = measured. */
s32 facend_bomb_tank_box(PropRecord *q, f32 *cx, f32 *cz, f32 *hx, f32 *hz, f32 *ylo, f32 *yhi)
{
    extern struct ModelRoData_BoundingBoxRecord *chrobjGetBboxFromObjectRecord(ObjectRecord *obj);
    struct ModelRoData_BoundingBoxRecord *bb;
    ObjectRecord *o = q ? q->obj : NULL;
    f32 lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, l[3], s = sc();
    s32 i, r;
    if (!o || !o->model || !(bb = chrobjGetBboxFromObjectRecord(o))) return 0;
    for (i = 0; i < 8; i++) {
        l[0] = (i & 1) ? bb->Bounds.xmax : bb->Bounds.xmin; l[1] = (i & 2) ? bb->Bounds.ymax : bb->Bounds.ymin; l[2] = (i & 4) ? bb->Bounds.zmax : bb->Bounds.zmin;
        for (r = 0; r < 3; r++) {
            f32 w = o->mtx.m[0][r] * l[0] + o->mtx.m[1][r] * l[1] + o->mtx.m[2][r] * l[2] + q->pos.f[r];   /* the object matrix is rotation / scale only */
            if (w < lo[r]) lo[r] = w;
            if (w > hi[r]) hi[r] = w;
        }
    }
    for (r = 0; r < 3; r++) { lo[r] /= s; hi[r] /= s; }
    if (!(hi[0] - lo[0] > 4.0f && hi[0] - lo[0] < 200.0f && hi[2] - lo[2] > 4.0f && hi[2] - lo[2] < 200.0f)) return 0;
    *cx = (lo[0] + hi[0]) * 0.5f; *cz = (lo[2] + hi[2]) * 0.5f; *hx = (hi[0] - lo[0]) * 0.5f; *hz = (hi[2] - lo[2]) * 0.5f;
    *ylo = lo[1]; *yhi = hi[1];
    return 1;
}
/* GM-28 #3 (Rudi t1018u: the marker still floated - the model bbox is wider than the drawn tank): the tank's real
 * surface from its own display-list vertices (model space, then the object matrix, auth units). The vertices in a slab around the marker height make a convex outline in x/z (the tank is convex there);
 * the marker ray from the tank axis along the face normal meets that outline at the surface. 1 = found. */
#define FB_SV_MAX 40000
static f32 s_sv[FB_SV_MAX][3];
static s32 s_svN;
static void svWalk(const ModelNode *n, f32 ox, f32 oy, f32 oz, s32 depth)
{
    for (; n != NULL && depth < 64; n = n->Next) {
        u16 op = n->Opcode & 0xff;
        f32 cx = ox, cy = oy, cz = oz;
        const Vertex *v = NULL; s32 nv = 0, i;
        /* (gm28h3: the vertices are in model space already - summing the group origins put them 670 / 2015 off the
         * tank; without them their extent is the model bbox exactly) */
        if (n->Data && op == MODELNODE_OPCODE_DL) { v = n->Data->DisplayList.Vertices; nv = n->Data->DisplayList.numVertices; }
        else if (n->Data && op == MODELNODE_OPCODE_DLPRIMARY) { v = n->Data->DisplayListPrimary.Vertices; nv = n->Data->DisplayListPrimary.numVertices; }
        else if (n->Data && op == MODELNODE_OPCODE_DLCOLLISION) { v = n->Data->DisplayListCollisions.Vertices; nv = (u16)n->Data->DisplayListCollisions.numVertices; }   /* the tank (stock model, or an OBJ replacement port_models.c sets) */
        if (v && nv > 0 && nv < 60000)
            for (i = 0; i < nv && s_svN < FB_SV_MAX; i++) { s_sv[s_svN][0] = v[i].coord.x + ox; s_sv[s_svN][1] = v[i].coord.y + oy; s_sv[s_svN][2] = v[i].coord.z + oz; s_svN++; }
        if (n->Child) svWalk(n->Child, cx, cy, cz, depth + 1);
    }
}
static f32 svCross(const f32 *o, const f32 *a, const f32 *b) { return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]); }
static int svCmp(const void *a, const void *b) { const f32 *p = a, *q = b; return p[0] < q[0] ? -1 : p[0] > q[0] ? 1 : (p[1] < q[1] ? -1 : p[1] > q[1] ? 1 : 0); }
/* the surface point on the ray (cx, cz) + t (nx, nz) at height y (auth); slab = half height of the vertex slab */
static s32 tankSurface(PropRecord *q, f32 cx, f32 cz, f32 nx, f32 nz, f32 y, f32 slab, f32 *t, s32 *verts, s32 *inSlab, s32 *hullN)
{
    static f32 pts[FB_SV_MAX][2], hull[2 * FB_SV_MAX][2];
    ObjectRecord *o = q ? q->obj : NULL;
    f32 s = sc(), best = -1.0f;
    s32 i, n = 0, k = 0, lo;
    if (!o || !o->model || !o->model->obj || !o->model->obj->RootNode) return 0;
    s_svN = 0;
    svWalk(o->model->obj->RootNode, 0.0f, 0.0f, 0.0f, 0);
    *verts = s_svN;
    {   f32 lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
        for (i = 0; i < s_svN; i++) { f32 w[3]; s32 r; for (r = 0; r < 3; r++) { w[r] = (o->mtx.m[0][r] * s_sv[i][0] + o->mtx.m[1][r] * s_sv[i][1] + o->mtx.m[2][r] * s_sv[i][2] + q->pos.f[r]) / s; if (w[r] < lo[r]) lo[r] = w[r]; if (w[r] > hi[r]) hi[r] = w[r]; } }
        printf(FB ": GM-28 #3: tank vertices (%d): x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f (slab y %.1f +- %.1f)\n", s_svN, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], y, slab); }
    for (i = 0; i < s_svN; i++) {
        f32 w[3]; s32 r;
        for (r = 0; r < 3; r++) w[r] = (o->mtx.m[0][r] * s_sv[i][0] + o->mtx.m[1][r] * s_sv[i][1] + o->mtx.m[2][r] * s_sv[i][2] + q->pos.f[r]) / s;
        if (fabsf(w[1] - y) > slab) continue;
        pts[n][0] = w[0]; pts[n][1] = w[2]; n++;
    }
    *inSlab = n;
    if (n < 3) return 0;
    qsort(pts, n, sizeof pts[0], svCmp);
    for (i = 0; i < n; i++) { while (k >= 2 && svCross(hull[k - 2], hull[k - 1], pts[i]) <= 0.0f) k--; hull[k][0] = pts[i][0]; hull[k][1] = pts[i][1]; k++; }
    for (i = n - 2, lo = k + 1; i >= 0; i--) { while (k >= lo && svCross(hull[k - 2], hull[k - 1], pts[i]) <= 0.0f) k--; hull[k][0] = pts[i][0]; hull[k][1] = pts[i][1]; k++; }
    *hullN = k - 1;
    for (i = 0; i + 1 < k; i++) {   /* ray (cx, cz) + t n against hull edge a-b */
        f32 ax = hull[i][0], az = hull[i][1], ex = hull[i + 1][0] - ax, ez = hull[i + 1][1] - az;
        f32 den = nx * ez - nz * ex, tt, u;
        if (fabsf(den) < 1e-6f) continue;
        tt = ((ax - cx) * ez - (az - cz) * ex) / den;
        u = ((ax - cx) * nz - (az - cz) * nx) / den;
        if (u < -1e-4f || u > 1.0001f || tt <= 0.0f) continue;
        if (tt > best) best = tt;
    }
    if (best <= 0.0f) return 0;
    *t = best;
    return 1;
}
static s32 countTanks(void)
{
    PropRecord *q; s32 n = 0;
    for (q = g_ActivePropsHead; q; q = q->next) if (isTank(q) && !(q->obj->state & PROPSTATE_DESTROYED)) n++;
    return n;
}

/* ------------------------------------------------------------------ lines */
void facend_bomb_say(s32 id, const char *line, s32 delay, const char *why)
{
    if (B.qN >= FB_QN) { printf(FB ": line queue full - %s dropped\n", line ? line : "?"); return; }
    B.qId[B.qN] = id; B.qTxt[B.qN] = line ? line : (id > 0 && id < FBL_N ? kLine[id] : ""); B.qDelay[B.qN] = delay; B.qN++;
    printf(FB ": line %d queued (%s, in %d ticks)\n", id, why ? why : "", delay);
}
static void sayNow(s32 id, const char *txt, const char *why)
{
    hudmsgTopShow((char *)txt);
    if (id > 0 && id < FBL_N && !B.saidT[id]) B.saidT[id] = B.absT + 1;
    if (B.nOrder < 24) B.order[B.nOrder++] = id;
    B.lastLineT = B.absT;
    printf(FB ": film line %d (%s): %s", id, why ? why : "", txt);
}
static void tickLines(s32 dt)
{
    s32 k;
    if (!B.qN) return;
    if (B.qDelay[0] > 0) B.qDelay[0] -= dt;   /* the head's own delay; every line keeps FB_GAP to the one before */
    if (B.qDelay[0] > 0 || (B.lastLineT && B.absT - B.lastLineT < FB_GAP)) return;
    sayNow(B.qId[0], B.qTxt[0], "queue");
    for (k = 1; k < B.qN; k++) { B.qId[k - 1] = B.qId[k]; B.qTxt[k - 1] = B.qTxt[k]; B.qDelay[k - 1] = B.qDelay[k]; }
    B.qN--;
}
s32 facend_bomb_said(s32 id) { return (id > 0 && id < FBL_N) ? B.saidT[id] : 0; }

/* ------------------------------------------------------------------ the target */
static void resolveTank(void)
{
    PropRecord *q, *best = NULL;
    f32 bd = 1e30f, s = sc();
    static const f32 kN[4][2] = { { 0.0f, -1.0f }, { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f } };   /* rear (south) face first */
    s32 k;
    if (B.tankOk || B.tankTry > 3) return;
    B.tankTry++;
    if (B.tankTry == 1) for (q = g_ActivePropsHead; q; q = q->next) if (isTank(q)) printf(FB ": gas tank at %.1f %.1f %.1f (room %d)%s\n", q->pos.x / s, q->pos.y / s, q->pos.z / s, q->stan ? (s32)q->stan->room : -1, (q->obj->state & PROPSTATE_DESTROYED) ? " destroyed" : "");
    for (q = g_ActivePropsHead; q; q = q->next) {
        f32 dx, dz, d;
        if (!isTank(q) || (q->obj->state & PROPSTATE_DESTROYED)) continue;
        dx = q->pos.x / s - FACEND_BOMB_TANK_X; dz = q->pos.z / s - FACEND_BOMB_TANK_Z; d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = q; }
    }
    if (!best || bd > 60.0f * 60.0f) { printf(FB ": no gas tank near the rear-right spot %.1f %.1f (best %.1f off) - try %d\n", FACEND_BOMB_TANK_X, FACEND_BOMB_TANK_Z, best ? sqrtf(bd) : -1.0f, B.tankTry); return; }
    B.tank = best; B.tx = best->pos.x / s; B.tz = best->pos.z / s;
    B.tankRoom = best->stan ? (s32)best->stan->room : (s32)best->rooms[0];
    {   f32 cx, cz, hx, hz, ylo, yhi;
        if (facend_bomb_tank_box(best, &cx, &cz, &hx, &hz, &ylo, &yhi)) {
            printf(FB ": GM-28 tank box: centre %.1f %.1f (origin %.1f %.1f), half %.1f x %.1f, y %.1f..%.1f\n", cx, cz, B.tx, B.tz, hx, hz, ylo, yhi);
            B.tx = cx; B.tz = cz; B.bhx = hx; B.bhz = hz; B.bylo = ylo; B.byhi = yhi;
        } else printf(FB ": GM-28 tank box: no bbox - radius %.1f around the origin\n", FACEND_BOMB_TANK_R);
    }
    for (k = 0; k < 4; k++) {   /* the first face with open floor for Bond in front of it */
        f32 nx = kN[k][0], nz = kN[k][1], fx, fz, fy = 0;
        if (B.bhx > 1.0f) B.tr = nx != 0.0f ? B.bhx : B.bhz;
        fx = B.tx + nx * (TR() + FACEND_BOMB_STAND); fz = B.tz + nz * (TR() + FACEND_BOMB_STAND);
        StandTile *t = tileAt(fx, FB_HALL, fz, &fy);
        if (!t || fabsf(fy / s - FB_HALL) > 6.0f) continue;
        B.nx = nx; B.nz = nz; B.sx = fx; B.sz = fz;
        B.mx = B.tx + nx * (TR() + 0.6f); B.mz = B.tz + nz * (TR() + 0.6f); B.my = fy / s + FACEND_BOMB_MARK_UP;
        if (B.byhi > B.bylo + 10.0f && B.my > B.byhi - 6.0f) B.my = (B.bylo + B.byhi) * 0.5f;   /* GM-28: on the tank, not above a short one */
        {   /* GM-28 #3 (t1018u): on the tank's drawn surface - the marker's back face lies on it (no air gap) */
            f32 t = 0; s32 nv = 0, ns = 0, nh = 0;
            B.surfOk = tankSurface(best, B.tx, B.tz, nx, nz, B.my, 4.0f, &t, &nv, &ns, &nh) || tankSurface(best, B.tx, B.tz, nx, nz, B.my, 12.0f, &t, &nv, &ns, &nh);
            B.surfVerts = nv; B.surfSlab = ns; B.surfHull = nh;
            if (B.surfOk && t > 2.0f && t < TR() + 20.0f) {
                B.surfR = t; B.surfX = B.tx + nx * t; B.surfZ = B.tz + nz * t; B.surfY = B.my;
                B.mx = B.surfX - nx * FB_MARK_BACK; B.mz = B.surfZ - nz * FB_MARK_BACK;   /* the marker box's back corners sit FB_MARK_BACK out from its point */
                printf(FB ": GM-28 #3: the tank's drawn surface at the marker height: %.2f from the axis (bbox half %.1f) - %d vertices, %d in the slab, hull %d; marker on it at %.2f %.2f %.2f\n",
                       t, TR(), nv, ns, nh, B.mx, B.my, B.mz);
            } else {
                B.surfOk = 0;
                printf(FB ": GM-28 #3: WARNING: no drawn surface found (%d vertices, %d in the slab, t %.2f) - the bbox face\n", nv, ns, t);
            }
        }
        B.tankOk = 1;
        printf(FB ": target = the rear-right gas tank at %.1f %.1f (room %d, %.1f from the search point), face %s: marker %.1f %.1f %.1f, stand %.1f %.1f\n",
               B.tx, B.tz, B.tankRoom, sqrtf(bd), k == 0 ? "rear (south)" : k == 1 ? "east" : k == 2 ? "west" : "north", B.mx, B.my, B.mz, B.sx, B.sz);
        return;
    }
    printf(FB ": the rear-right tank has no open face - try %d\n", B.tankTry);
}

/* ------------------------------------------------------------------ state */
/* GM-25 (Rudi t917u): prop.c, before the stock propdef load. In Arkhangelsk the bottling room has ten gas tanks
 * (PROPDEF_GAS_RELEASING, model PROP_GASTANK, 2 rows of 5); the bound pad of one of them (2135.8/-1120.5, next to the
 * bomb's target tank) has no stand tile, so the stock load dropped that tank and the rear row had a gap. The tile
 * right below the pad is attached; the difficulty bits are not touched (all ten load on 007 already). */
static s32 s_fixedTanks;
extern s32 portArkSelected(void);
extern stagesetup g_CurrentSetup;
extern f32 get_room_data_float2(void);
void portArkPropdefFixTankPad(ObjectRecord *o)
{
    BoundPadRecord *bp;
    if (!o || !portArkSelected()) return;
    if (o->type != PROPDEF_GAS_RELEASING || o->obj != PROP_GASTANK) return;
    if (o->pad < 10000 || !g_CurrentSetup.boundpads) return;
    bp = &g_CurrentSetup.boundpads[getBoundPadNum(o->pad)];
    if (!bp->stan) {
        coord3d q = bp->pos; f32 fy = 0, k = get_room_data_float2(); StandTile *t;
        q.y += 40.0f * k;
        t = stanFindTileBelowPos(&q, NULL, &fy);
        printf(FB ": gas tank propdef pad %d: its bound pad at %.1f %.1f %.1f has no stand tile - %s\n", (s32)o->pad, bp->pos.x / k, bp->pos.y / k,
               bp->pos.z / k, t ? "tile found below it, attached (all ten tanks stand)" : "no tile below it either");
        if (t) { bp->stan = t; s_fixedTanks++; }
    }
}

/* ------------------------------------------------------------------ GM-25 (Rudi t919u): the plant view */
/* Bond at the green marker presses Z with the bomb: a short locked first-person view on the tank (FP_LEN ticks).
 * He steps up to the tank face and looks at the marker; his own hand (a drawn sleeve / cuff / hand, no ROM model -
 * the stock gun model is hidden meanwhile) carries the bomb case onto the marker, the stock placement sets the real
 * bomb there (the plant: the decoder door blows - package 4 forces the hostage tableau behind him at once), then his
 * index finger presses the red button: 06:00. Stick, buttons and mouse look are locked for it (bondview2.c hooks). */
#define FP_LEN      150
#define FP_BLEND    18     /* ticks: the step up to the tank and the look onto the marker */
#define FP_REACH_T  76     /* the case is on the marker */
#define FP_PLACE_T  78     /* the stock placement (one Z) */
#define FP_PRESS_T0 92     /* the finger goes to the red button */
#define FP_PRESS_T  106    /* ... and presses it: 06:00 */
#define FP_BACK_T   118    /* the hand withdraws */
#define FP_STAND    15.0f  /* auth from the tank face */
#define FP_RIGHT    (-1.0f)   /* screen right = this sign of (fz, -fx) (measured in the plant shots) */
static struct {
    s32 on, t, done, fireT, allow, placeTries, pressed, pressT, placedT, hideGun, draws, blocked, noThrow, absStart;
    f32 x0, z0, x1, z1, th0, vt0, th1, vt1, th, vt, eyeUp;
    StandTile *t1;
} V;
extern s32 g_PortTrainFire;
static f32 angWrap(f32 a) { while (a >= 360.0f) a -= 360.0f; while (a < 0.0f) a += 360.0f; return a; }
static f32 angLerp(f32 a, f32 b, f32 u) { f32 d = b - a; while (d > 180.0f) d -= 360.0f; while (d < -180.0f) d += 360.0f; return angWrap(a + d * u); }
static f32 ease(f32 u) { if (u < 0.0f) u = 0.0f; if (u > 1.0f) u = 1.0f; return u * u * (3.0f - 2.0f * u); }
static StandTile *fpTile(f32 x, f32 yAuth, f32 z, f32 *fy)
{
    coord3d q; f32 s = sc();
    q.x = x * s; q.y = (yAuth + 40.0f) * s; q.z = z * s;
    return stanFindTileBelowPos(&q, NULL, fy);
}
static void fpPutBond(f32 x, f32 z)
{
    f32 s = sc(), fy = 0, bx, by, bz;
    StandTile *t;
    coord3d eye;
    if (!bondAuth(&bx, &by, &bz) || !(t = fpTile(x, g_CurrentPlayer->field_70 / s, z, &fy))) return;
    eye.x = x * s; eye.y = fy + g_CurrentPlayer->eyeheight; eye.z = z * s;
    change_player_pos_to_target(&g_CurrentPlayer->field_488, &eye, t);
    g_CurrentPlayer->prop->pos = eye;
    g_CurrentPlayer->prop->stan = t;
    g_CurrentPlayer->field_70 = fy;
}
s32 facend_bomb_plant_view(void) { return V.on; }
s32 facend_bomb_plant_view_t(void) { return V.on ? V.t : -1; }
/* bondview2.c, before MoveBond: the stick / buttons of a locked tick (the stock placement's Z gets through) */
s32 portArkViewLockInput(s8 *sx, s8 *sy, u16 *buttons)
{
    if (!V.on) return 0;
    if (sx) *sx = 0;
    if (sy) *sy = 0;
    if (buttons) *buttons = V.fireT > 0 ? Z_TRIG : 0;
    V.blocked++;
    return 1;
}
s32 portArkViewLocked(void) { return V.on; }
s32 portArkHideFpGun(void) { return V.on && V.hideGun; }
/* bondview2.c, after MoveBond: the locked view / spot */
void portArkViewLockApply(void)
{
    f32 u;
    if (!V.on || !g_CurrentPlayer || !g_CurrentPlayer->prop) return;
    u = ease((f32)V.t / (f32)FP_BLEND);
    if (V.t <= FP_BLEND + 1) fpPutBond(V.x0 + (V.x1 - V.x0) * u, V.z0 + (V.z1 - V.z0) * u);
    else {
        f32 bx, by, bz;
        if (bondAuth(&bx, &by, &bz) && ((bx - V.x1) * (bx - V.x1) + (bz - V.z1) * (bz - V.z1)) > 0.04f) fpPutBond(V.x1, V.z1);
    }
    V.th = angLerp(V.th0, V.th1, u); V.vt = V.vt0 + (V.vt1 - V.vt0) * u;
    g_CurrentPlayer->vv_theta = V.th; g_CurrentPlayer->vv_verta = V.vt;
}
static void fpTick(s32 dt)
{
    if (!V.on) return;
    V.t += dt;
    portArkViewLockApply();
    if (V.fireT > 0) { V.fireT -= dt; if (V.fireT <= 0) { V.fireT = 0; g_PortTrainFire = 0; } }
    if (!B.thrown && V.t >= FP_PLACE_T && V.placeTries < 3 && V.t >= FP_PLACE_T + 18 * V.placeTries) {   /* the stock placement */
        V.allow = 1; V.fireT = 4; g_PortTrainFire = 1; V.placeTries++;
        printf(FB ": plant view t %d: the hand sets the case on the marker - the stock placement (try %d)\n", V.t, V.placeTries);
    }
    if (B.thrown && !V.placedT) V.placedT = V.t;
    if (!V.pressed && V.t >= FP_PRESS_T) {
        V.pressed = 1; V.pressT = V.t;
        HUDMESSAGEBOTTOM("Timer set: 06:00");
        if (g_musicSfxBufferPtr) sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, (s16)ALARM_SWITCH_SFX, NULL);
        printf(FB ": plant view t %d: Bond presses the red button - 06:00 (bomb %s)\n", V.t, B.planted ? "set" : B.thrown ? "on its way" : "NOT placed");
    }
    if (V.t >= FP_LEN) {
        if (!B.thrown) { V.noThrow = 1; printf(FB ": plant view: WARNING: the stock placement did not happen - the view ends, Z places it as before\n"); }
        V.on = 0; V.done = 1; V.allow = !B.thrown; V.fireT = 0; g_PortTrainFire = 0;
        printf(FB ": PLANT VIEW over after %d ticks: placed at t %d, pressed at t %d, input ticks blocked %d, hand drawn %d frame(s)\n", V.t, V.placedT, V.pressT, V.blocked, V.draws);
    }
}

/* the hand: own boxes in the world pass (z-tested), in front of Bond's eye */
static void v3(f32 *o, f32 x, f32 y, f32 z) { o[0] = x; o[1] = y; o[2] = z; }
static void v3add(f32 *o, const f32 *a, const f32 *b, f32 k) { o[0] = a[0] + b[0] * k; o[1] = a[1] + b[1] * k; o[2] = a[2] + b[2] * k; }
static void v3norm(f32 *a) { f32 l = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); if (l > 1e-6f) { a[0] /= l; a[1] /= l; a[2] /= l; } }
static void v3cross(f32 *o, const f32 *a, const f32 *b) { f32 x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0]; o[0] = x; o[1] = y; o[2] = z; }
#define FP_MAXV 288
static Vtx s_fpv[2][FP_MAXV];
static s32 s_fpBuf, s_fpN;
static f32 s_fpK, s_fpO[3];
/* a box: centre c, unit axes u (side) v (up) w (along), half sizes, colour; 6 quads, the faces shaded by their normal */
static void fpBox(const f32 *c, const f32 *u, const f32 *v, const f32 *w, f32 hu, f32 hv, f32 hw, u8 r, u8 g, u8 b)
{
    static const s32 kF[6][4] = { { 0, 1, 3, 2 }, { 4, 6, 7, 5 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 5, 7, 3 } };
    static const f32 kShade[6] = { 0.62f, 0.80f, 0.70f, 1.00f, 0.55f, 0.88f };
    f32 c8[8][3];
    s32 i, j, e;
    Vtx *vb = s_fpv[s_fpBuf];
    if (s_fpN + 24 > FP_MAXV) return;
    for (i = 0; i < 8; i++) {
        f32 su = (i & 1) ? hu : -hu, sv = (i & 2) ? hv : -hv, sw = (i & 4) ? hw : -hw;
        for (e = 0; e < 3; e++) c8[i][e] = c[e] + u[e] * su + v[e] * sv + w[e] * sw;
    }
    for (j = 0; j < 6; j++) for (i = 0; i < 4; i++) {
        Vtx *q = &vb[s_fpN++];
        const f32 *p = c8[kF[j][i]];
        for (e = 0; e < 3; e++) { f32 x = (p[e] * s_fpK - s_fpO[e]) * FB_FXS; if (x > 32767.0f) x = 32767.0f; if (x < -32768.0f) x = -32768.0f; q->v.ob[e] = (s16)x; }
        q->v.flag = 0; q->v.tc[0] = q->v.tc[1] = 0;
        q->v.cn[0] = (u8)(r * kShade[j]); q->v.cn[1] = (u8)(g * kShade[j]); q->v.cn[2] = (u8)(b * kShade[j]); q->v.cn[3] = 255;
    }
}
static Gfx *fpDraw(Gfx *gdl)
{
    f32 s = sc(), eye[3], F[3], R[3], U[3], up[3] = { 0, 1, 0 }, yaw, pit, mk[3], n[3], side[3], cse[3], wrist[3], w[3], wu[3], wv[3], tmp[3], tip[3], btn[3];
    f32 u, hold[3], press[3], off[3], fe = 0.0f;
    s32 room, i;
    coord3d *rp;
    Mtx *m;
    f32 mf[4][4];
    if (!V.on || !gdl || !g_CurrentPlayer || !g_CurrentPlayer->prop || !g_CurrentPlayer->prop->stan) return gdl;
    room = g_CurrentPlayer->prop->stan->room;
    if (!(rp = getRoomPositionByIndex(room))) return gdl;
    s_fpK = s * get_room_data_float1(); s_fpO[0] = rp->x; s_fpO[1] = rp->y; s_fpO[2] = rp->z;
    s_fpBuf ^= 1; s_fpN = 0;
    v3(eye, g_CurrentPlayer->prop->pos.x / s, g_CurrentPlayer->prop->pos.y / s, g_CurrentPlayer->prop->pos.z / s);
    yaw = g_CurrentPlayer->vv_theta * (M_TAU_F / 360.0f); pit = g_CurrentPlayer->vv_verta * (M_TAU_F / 360.0f);
    v3(F, -sinf(yaw) * cosf(pit), sinf(pit), cosf(yaw) * cosf(pit));
    v3(R, FP_RIGHT * cosf(yaw), 0.0f, FP_RIGHT * sinf(yaw));   /* (fz, -fx) of the flat forward (-sin, cos) */
    v3cross(U, R, F); if (U[1] < 0) { U[0] = -U[0]; U[1] = -U[1]; U[2] = -U[2]; }
    v3(mk, B.mx, B.my, B.mz); v3(n, B.nx, 0.0f, B.nz); v3cross(side, up, n); v3norm(side);
    /* the case: off-screen low right -> carried in -> on the marker */
    v3add(off, eye, F, 9.0f); v3add(off, off, R, 9.0f); v3add(off, off, U, -13.0f);
    v3add(hold, eye, F, 10.0f); v3add(hold, hold, R, 4.5f); v3add(hold, hold, U, -5.5f);
    v3add(press, mk, n, 0.38f + 0.05f);
    if (V.t < 16) { u = ease(V.t / 16.0f); for (i = 0; i < 3; i++) cse[i] = off[i] + (hold[i] - off[i]) * u; }
    else if (V.t < FP_REACH_T) { u = ease((V.t - 16) / (f32)(FP_REACH_T - 16)); for (i = 0; i < 3; i++) cse[i] = hold[i] + (mk[i] - hold[i]) * u; }
    else for (i = 0; i < 3; i++) cse[i] = mk[i];
    /* the arm: from low right behind the eye toward the case */
    v3add(tmp, eye, R, 11.0f); v3add(tmp, tmp, U, -20.0f); v3add(tmp, tmp, F, -2.0f);
    v3(btn, press[0] + up[0] * 0.55f, press[1] + 0.55f, press[2] + up[2] * 0.55f);
    if (V.t >= FP_PRESS_T0) {   /* the index finger to the red button */
        f32 a = V.t < FP_PRESS_T ? ease((V.t - FP_PRESS_T0) / (f32)(FP_PRESS_T - FP_PRESS_T0)) : 1.0f;
        fe = a;
        if (V.t >= FP_BACK_T) fe = 1.0f - ease((V.t - FP_BACK_T) / 16.0f);
    }
    for (i = 0; i < 3; i++) w[i] = cse[i] - tmp[i];
    v3norm(w);
    v3cross(wu, w, up); v3norm(wu); v3cross(wv, wu, w); v3norm(wv);
    if (wv[1] < 0) { for (i = 0; i < 3; i++) { wv[i] = -wv[i]; wu[i] = -wu[i]; } }
    /* the wrist: holding = above / behind the case; pressing = the fingertip on the button */
    for (i = 0; i < 3; i++) wrist[i] = cse[i] - w[i] * 2.2f + wv[i] * 1.5f;
    if (fe > 0.0f) {
        f32 pw[3], ext = 2.6f + 1.4f * fe;
        for (i = 0; i < 3; i++) pw[i] = btn[i] - w[i] * (ext + 0.15f) - wu[i] * 0.55f + wv[i] * 0.2f;
        for (i = 0; i < 3; i++) wrist[i] = wrist[i] + (pw[i] - wrist[i]) * fe;
    }
    if (V.t >= FP_BACK_T) { u = ease((V.t - FP_BACK_T) / (f32)(FP_LEN - FP_BACK_T)); for (i = 0; i < 3; i++) wrist[i] = wrist[i] + (off[i] - wrist[i]) * u; }
    /* the case + its red button (drawn until the real bomb is on the tank; the button glows from the press) */
    if (!B.planted) fpBox(cse, side, up, n, 0.8f, 1.2f, 0.38f, 64, 66, 62);
    {   f32 bc[3]; s32 lit = V.pressed && ((V.t - V.pressT) / 8) % 2 == 0;
        for (i = 0; i < 3; i++) bc[i] = (B.planted ? press[i] + n[i] * 0.06f : cse[i] + n[i] * 0.43f) + up[i] * 0.55f;
        fpBox(bc, side, up, n, 0.28f, 0.22f, 0.12f, lit ? 255 : 170, lit ? 70 : 16, lit ? 40 : 12); }
    /* sleeve, cuff, hand, fingers, index, thumb */
    v3add(tmp, wrist, w, -6.6f); fpBox(tmp, wu, wv, w, 1.15f, 1.0f, 6.0f, 34, 38, 58);
    v3add(tmp, wrist, w, -0.4f); fpBox(tmp, wu, wv, w, 1.22f, 1.08f, 0.38f, 232, 232, 226);
    v3add(tmp, wrist, w, 1.3f); fpBox(tmp, wu, wv, w, 1.1f, 0.42f, 1.25f, 226, 172, 140);
    v3add(tmp, wrist, w, 2.85f); v3add(tmp, tmp, wv, -0.35f * (1.0f - fe)); v3add(tmp, tmp, wu, -0.25f); fpBox(tmp, wu, wv, w, 0.82f, 0.36f, 0.5f, 214, 160, 130);
    v3add(tip, wrist, w, 2.6f + 0.7f * (1.0f + fe)); v3add(tip, tip, wu, 0.55f); fpBox(tip, wu, wv, w, 0.26f, 0.26f, 0.7f + 0.7f * fe, 222, 166, 136);
    v3add(tmp, wrist, w, 1.1f); v3add(tmp, tmp, wu, -1.25f); v3add(tmp, tmp, wv, -0.2f); fpBox(tmp, wu, wv, w, 0.3f, 0.3f, 0.8f, 214, 160, 130);
    if (!(m = dynAllocateMatrix())) return gdl;
    memset(mf, 0, sizeof mf);
    mf[0][0] = mf[1][1] = mf[2][2] = 1.0f / FB_FXS; mf[3][3] = 1.0f;
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4])m);
    gdl = applyRoomMatrixToDisplayList(gdl, room);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_TEXTURE_GEN | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    for (i = 0; i < s_fpN; i += 16) {
        s32 k = s_fpN - i < 16 ? s_fpN - i : 16, q;
        gSPVertex(gdl++, osVirtualToPhysical(&s_fpv[s_fpBuf][i]), k, 0);
        for (q = 0; q + 3 < k; q += 4) gSP2Triangles(gdl++, q, q + 1, q + 2, 0, q, q + 2, q + 3, 0);
    }
    gDPPipeSync(gdl++);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    gSPPopMatrix(gdl++, G_MTX_MODELVIEW);
    if (!V.draws++) printf(FB ": plant view: the hand first drawn (room %d, %d vertices)\n", room, s_fpN);
    return gdl;
}

void facend_bomb_reset(void)
{
    memset(&B, 0, sizeof B);
    if (V.on) g_PortTrainFire = 0;
    memset(&V, 0, sizeof V);
}
void facend_bomb_forget(void) { B.tank = NULL; B.w = NULL; B.hitTank = NULL; B.tankOk = 0; }
s32 facend_bomb_active(void) { return B.armed && live() && portBomb6mOn() && facend_phase() != FACEND_PHASE_IDLE; }
s32 facend_bomb_marker_on(void) { return B.markerOn; }
s32 facend_bomb_planted(void) { return B.planted; }
static s32 bombCount(void)   /* the reserve + the one loaded in Bond's hand */
{
    s32 n = get_ammo_count_for_weapon(ITEM_BOMBCASE);
    if (g_CurrentPlayer && getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_BOMBCASE && g_CurrentPlayer->hands[GUNRIGHT].weapon_ammo_in_magazine > 0)
        n += g_CurrentPlayer->hands[GUNRIGHT].weapon_ammo_in_magazine;
    return n;
}
s32 facend_bomb_available(void)
{
    if (!portBomb6mOn()) return 0;
    if (B.thrown || B.planted) return 1;
    return bondinvHasInvItem(ITEM_BOMBCASE) && bombCount() > 0;
}
void facend_bomb_arm(void)
{
    facend_bomb_reset();
    B.armed = 1;
    if (!live() || !portBomb6mOn()) { printf(FB ": armed, but the 6-minute bomb is off (stock bomb case)\n"); return; }
    weaponLoadProjectileModels(ITEM_BOMBCASE);
    if (!bondinvHasInvItem(ITEM_BOMBCASE)) bondinvAddInvItem(ITEM_BOMBCASE);
    if (bombCount() < 1) { give_cur_player_ammo(AMMO_BOMBCASE, 1); B.gaveBomb = 1; }
    B.tanksStart = countTanks();
    printf(FB ": armed (ark_finale): the 6-minute bomb in the inventory (ammo %d%s), placement locked until the glass is down, %d gas tank(s) protected\n",
           get_ammo_count_for_weapon(ITEM_BOMBCASE), B.gaveBomb ? ", given" : "", B.tanksStart);
}
void facend_bomb_glass_down(void)
{
    if (B.glassDown) return;
    B.glassDown = 1; B.glassT = B.absT;
    resolveTank();
    if (B.tankOk && !B.planted) { B.markerOn = 1; B.markerOnT = B.absT; printf(FB ": the glass is down - green marker on the rear-right tank\n"); }
    B.shield = 1;
    printf(FB ": Bond shielded from the glass break until the storm (the jumpers never hit him)\n");
    facend_bomb_say(FBL_CLOSING, NULL, 0, "the glass is down");
    facend_bomb_say(FBL_PINT, NULL, 0, "Bond's reply");
}
void facend_bomb_shield(s32 on, const char *why)
{
    if (B.shield == on) return;
    B.shield = on;
    printf(FB ": Bond's shield %s (%s)\n", on ? "ON" : "off", why ? why : "");
}
s32 facend_bomb_bond_shield(void)
{
    if (!B.armed || !B.shield || !live() || facend_phase() == FACEND_PHASE_IDLE) return 0;
    {   extern s32 facend_p4_bond_hit_through(void);   /* GM-28 #8: the nervous soldier's burst is real */
        if (facend_p4_bond_hit_through()) return 0; }
    if (B.shieldHits++ < 6) printf(FB ": a hit on Bond during the film beat - no damage (%d)\n", B.shieldHits);
    return 1;
}
s32 facend_bomb_countdown(s32 on)
{
    if (on > 0) B.cdSeen = 1;   /* once Ourumov counts, the 3:00 switch stays open (a late press still works) */
    if (on >= 0 && B.countdown != on) { B.countdown = on; printf(FB ": countdown %s - the 3:00 switch is %s\n", on ? "running" : "over", on ? "open" : "still open"); }
    return B.countdown;
}

/* ------------------------------------------------------------------ the gate */
static s32 atMarker(f32 *dOut, f32 *cosOut)
{
    f32 bx, by, bz, dx, dz, d, along, yaw, lx, lz, mx, mz, md, c;
    if (!B.tankOk || !bondAuth(&bx, &by, &bz)) return 0;
    dx = bx - B.tx; dz = bz - B.tz; d = sqrtf(dx * dx + dz * dz);
    along = d > 0.01f ? (dx * B.nx + dz * B.nz) / d : 0.0f;
    mx = B.mx - bx; mz = B.mz - bz; md = sqrtf(mx * mx + mz * mz);
    yaw = g_CurrentPlayer->vv_theta * (M_TAU_F / 360.0f);
    lx = -sinf(yaw); lz = cosf(yaw);
    c = md > 0.01f ? (mx * lx + mz * lz) / md : 1.0f;
    if (dOut) *dOut = d - TR();
    if (cosOut) *cosOut = c;
    if (fabsf(by - (B.my - FACEND_BOMB_MARK_UP + 22.0f)) > 50.0f) return 0;   /* the hall floor */
    return d - TR() <= FACEND_BOMB_REACH && along >= 0.6f && c >= FACEND_BOMB_FACE_COS;
}
static void hint(const char *txt)
{
    if (B.lastHintT && B.absT - B.lastHintT < 90) return;
    B.lastHintT = B.absT;
    HUDMESSAGEBOTTOM((char *)txt);
}
s32 facend_bomb_place_gate(void)
{
    f32 d = 0, c = 0;
    if (!facend_bomb_active()) return 1;
    if (V.on) return V.allow && !B.thrown;   /* GM-25: the plant view's own placement only */
    if (V.allow && !B.thrown) return 1;      /* (the view ended without it: Z places it as before) */
    if (B.planted || B.thrown) { hint("The bomb is already set."); return 0; }
    if (!B.markerOn) {
        B.blockEarly++;
        printf(FB ": gate: bomb placement refused - the glass is not down yet (%d)\n", B.blockEarly);
        hint("Not yet - keep the bomb for the tanks.");
        return 0;
    }
    if (!atMarker(&d, &c)) {
        B.blockSpot++;
        printf(FB ": gate: bomb placement refused - not at the green marker (%.1f from the tank face, facing cos %.2f) (%d)\n", d, c, B.blockSpot);
        hint("Set the bomb on the green marker.");
        return 0;
    }
    B.allowed++;
    printf(FB ": gate: Bond at the green marker (%.1f from the tank face, facing cos %.2f) - he sets the bomb (no plant view, GM-26)\n", d, c);
    return 1;   /* GM-26 (Rudi t934u): no hand animation / locked view any more - the bomb goes straight onto the tank */
}
void facend_bomb_on_thrown(struct WeaponObjRecord *w)
{
    if (!facend_bomb_active() || !w || B.thrown) return;
    B.w = w; B.thrown = 1; B.thrownT = B.absT;
    printf(FB ": the 6-minute bomb leaves Bond's hand toward the marker (06.00)\n");
}
/* GM-26 (t935u): the 3:00 switch's reach - generous: within FACEND_BOMB_USE_R of the bomb on the tank, facing it
 * roughly (cos >= 0.5, or right at it), on the hall floor. 1 = in reach */
static s32 nearUse(f32 *dOut, f32 *cOut)
{
    f32 bx, by, bz, dx, dz, d, yaw, c;
    if (!B.planted || !B.tankOk || !bondAuth(&bx, &by, &bz)) return 0;
    dx = B.mx - bx; dz = B.mz - bz; d = sqrtf(dx * dx + dz * dz);
    yaw = g_CurrentPlayer->vv_theta * (M_TAU_F / 360.0f);
    c = d > 0.01f ? (dx * -sinf(yaw) + dz * cosf(yaw)) / d : 1.0f;
    if (dOut) *dOut = d;
    if (cOut) *cOut = c;
    if (fabsf(by - (B.my - FACEND_BOMB_MARK_UP + 22.0f)) > 50.0f) return 0;
    return d <= FACEND_BOMB_USE_R && (d < 16.0f || c >= 0.5f);
}
s32 facend_bomb_use_range(struct WeaponObjRecord *w)
{
    s32 ok;
    f32 d = 0, c = 0;
    if (!facend_bomb_active() || !w || w != B.w || !B.planted) return -1;
    ok = nearUse(&d, &c);
    printf(FB ": B at the bomb: %.1f from it, facing cos %.2f - %s\n", d, c, ok ? "in reach" : "out of reach");
    if (ok) B.useOk++; else B.useFar++;
    return ok;
}
/* GM-26 (t935u): Bond's round hits the planted bomb - it goes off at once (like the plastique) */
s32 facend_bomb_shot(struct WeaponObjRecord *w, s32 item)
{
    if (!facend_bomb_active() || !w || w != B.w || !B.planted) return 0;
    B.shotDet++; B.shotDetT = B.absT;
    HUDMESSAGEBOTTOM("The bomb is hit!");
    printf(FB ": Bond's round (item %d) hits the planted bomb - it goes off NOW\n", item);
    return 1;
}
s32 facend_bomb_use_point(struct WeaponObjRecord *w, f32 *x, f32 *y, f32 *z)
{
    f32 s = sc();
    if (!facend_bomb_active() || !w || w != B.w || !B.tankOk || !B.onTank) return 0;
    *x = B.mx * s; *y = B.my * s; *z = B.mz * s;
    return 1;
}
s32 facend_bomb_press_gate(struct WeaponObjRecord *w)
{
    if (!facend_bomb_active() || !w || w != B.w) return 1;
    return 1;   /* GM-26 (Rudi t935u): the 3:00 switch works from the plant on (was: only from Ourumov's countdown) */
}
void facend_bomb_on_press(struct WeaponObjRecord *w, s32 before, s32 after)
{
    if (!facend_bomb_active() || !w || w != B.w || B.switched) return;
    if (after < before) {
        B.switched = 1; B.switchT = B.absT; B.switchCd = B.countdown;
        B.remain = after;
        HUDMESSAGEBOTTOM("Timer set to 3:00.");
        if (B.nOrder < 24) B.order[B.nOrder++] = FBL_TIMER3;
        if (!B.saidT[FBL_TIMER3]) B.saidT[FBL_TIMER3] = B.absT + 1;
        printf(FB ": Bond sets the bomb to 03.00 (%d -> %d ticks)%s\n", before, after, B.countdown ? " during Ourumov's countdown" : "");
    }
}
s32 facend_bomb_test_set_remain(s32 ticks)   /* GM-20 tests: the planted bomb to ticks left */
{
    extern s32 portBomb6mSetRemain(const struct WeaponObjRecord *w, s32 ticks);
    if (!B.planted || !B.w) return 0;
    B.remain = ticks;
    return portBomb6mSetRemain(B.w, ticks);
}
s32 facend_bomb_timer(s32 *remain, s32 *switched)
{
    if (remain) *remain = B.planted ? B.remain : -1;
    if (switched) *switched = B.switched;
    return B.planted && B.remain > 0;
}

/* ------------------------------------------------------------------ protections */
s32 facend_bomb_tank_damage_allowed(struct ObjectRecord *o, s32 item)
{
    (void)item;
    if (!o || o->obj != PROP_GASTANK || !B.armed || !live() || facend_phase() == FACEND_PHASE_IDLE) return 1;
    if (portBomb6mDetonating()) return 1;   /* 00.00: the bomb's own chain takes them */
    if (B.tankBlocked++ < 6) printf(FB ": a gas tank took a hit (item %d) - protected during the finale, no damage\n", item);
    return 0;
}

/* the nervous soldier's round clips a tank: sparks, impacts, smoke - it never blows */
void facend_bomb_tank_hit(const struct ChrRecord *from, f32 tx, f32 tz, const char *why)
{
    PropRecord *q, *best = NULL;
    f32 s = sc(), bd = 1e30f, fx = tx, fz = tz, dx, dz, l;
    s32 idx = 0, i = 0;
    if (from && from->prop) { fx = from->prop->pos.x / s; fz = from->prop->pos.z / s; }
    for (q = g_ActivePropsHead; q; q = q->next, i++) {   /* the tank nearest the line soldier -> target */
        f32 px, pz, vx, vz, ll, u, cx, cz, d;
        if (!isTank(q) || (q->obj->state & PROPSTATE_DESTROYED)) continue;
        px = q->pos.x / s; pz = q->pos.z / s;
        vx = tx - fx; vz = tz - fz; ll = vx * vx + vz * vz;
        u = ll > 1.0f ? ((px - fx) * vx + (pz - fz) * vz) / ll : 1.0f;
        u = u < 0.0f ? 0.0f : u > 1.0f ? 1.0f : u;
        cx = fx + vx * u; cz = fz + vz * u;
        d = (px - cx) * (px - cx) + (pz - cz) * (pz - cz);
        if (d < bd) { bd = d; best = q; idx = i; }
    }
    if (!best) { printf(FB ": the nervous soldier's round: no tank found\n"); return; }
    B.hitTank = best; B.tankIdx = idx; B.tankHits++;
    dx = fx - best->pos.x / s; dz = fz - best->pos.z / s; l = sqrtf(dx * dx + dz * dz);
    if (l < 0.01f) { dx = 0; dz = 1; l = 1; }
    B.hnx = dx / l; B.hnz = dz / l;
    B.hx = best->pos.x / s + B.hnx * (TR() + 0.3f); B.hz = best->pos.z / s + B.hnz * (TR() + 0.3f);
    B.hy = FB_HALL + 30.0f;
    B.tankFx = 1; B.tankFxT = 0;
    printf(FB ": the nervous soldier's round clips the gas tank at %.1f %.1f (%.1f off his line, %s) - damaged, it does NOT blow\n",
           best->pos.x / s, best->pos.z / s, sqrtf(bd), why ? why : "");
}
static void tankFxTick(s32 dt)
{
    coord3d p, n; s32 room; f32 s = sc();
    if (!B.tankFx || !B.hitTank || !propListed(B.hitTank)) return;
    room = B.hitTank->stan ? (s32)B.hitTank->stan->room : (s32)B.hitTank->rooms[0];
    if (B.tankFxT == 0 || (B.tankFxT < 30 && (B.tankFxT / 8) != ((B.tankFxT + dt) / 8))) {   /* the burst: three impacts and sparks */
        s32 k = B.tankFx - 1;
        f32 ox = -B.hnz * (k - 1) * 2.2f, oz = B.hnx * (k - 1) * 2.2f;
        if (B.tankFx <= 3) {
            p.x = (B.hx + ox) * s; p.y = (B.hy + 1.5f * k) * s; p.z = (B.hz + oz) * s;
            n.x = B.hnx; n.y = 0.0f; n.z = B.hnz;
            explosionCreateBulletImpact(&p, &n, 0, (s16)room, NULL, -1, 0);
            bullet_spark_create(&p, 3, 26.0f, (s16)room);
            if (g_musicSfxBufferPtr) sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, (s16)RICO_12_GBU_A_SFX, NULL);
            B.tankFx++;
        }
    }
    if ((B.tankFxT % 50) < dt && B.tankFxT < 8 * TPS && B.hitTank->stan) {   /* a thin smoke wisp from the dent */
        p.x = B.hx * s; p.y = (B.hy + 2.0f) * s; p.z = B.hz * s;
        explosionCreateSmoke(&p, B.hitTank->stan, 2, B.hitTank->rooms, 0);
    }
    B.tankFxT += dt;
}

/* ------------------------------------------------------------------ tick */
/* GM-26 (Rudi t934u): the bomb sits on the rear tank's face, at the marker: the stock wall stick (sub_GAME_7F0439B8:
 * the case's back on the surface along the face normal) at the marker point - whatever the throw hit (the floor,
 * the air next to the tank, a neighbour) */
static s32 bombOnTarget(PropRecord *bp, f32 *dist);
static void snapToTank(PropRecord *bp)
{
    ObjectRecord *obj;
    coord3d pos, n;
    f32 s = sc(), d0 = B.plantDist;
    if (!bp || !bp->obj || !B.tankOk || !B.tank) return;
    if (bp->parent && bp->parent != B.tank) { printf(FB ": WARNING: the bomb hangs on another prop - not moved\n"); return; }
    if (bp->parent == B.tank) return;   /* embedded in the tank already */
    obj = bp->obj;
    if (obj->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE) {
        if (obj->projectile) projectileFree(obj->projectile);
        obj->projectile = NULL;
        obj->runtime_bitflags &= ~RUNTIMEBITFLAG_HASPROJECTILE;
    }
    if (B.surfOk) { pos.x = B.surfX * s; pos.y = B.surfY * s; pos.z = B.surfZ * s; }   /* GM-28 #3: on the drawn surface */
    else { pos.x = (B.mx - B.nx * 0.6f) * s; pos.y = B.my * s; pos.z = (B.mz - B.nz * 0.6f) * s; }
    n.x = B.nx; n.y = 0.0f; n.z = B.nz;
    obj->runtime_pos.f[0] = pos.x; obj->runtime_pos.f[1] = pos.y; obj->runtime_pos.f[2] = pos.z;
    sub_GAME_7F0439B8(obj, &pos, bp->stan ? bp->stan : B.tank->stan, &n);
    bp->pos.x = obj->runtime_pos.f[0]; bp->pos.y = obj->runtime_pos.f[1]; bp->pos.z = obj->runtime_pos.f[2];
    B.snapped = 1;
    B.onTank = 1;
    bombOnTarget(bp, &B.plantDist);
    B.onTank = 1;
    printf(FB ": the bomb set onto the rear tank's face at %.1f %.1f %.1f (it was %.1f off the marker) - on the surface, %.1f above the floor\n",
           bp->pos.x / s, bp->pos.y / s, bp->pos.z / s, d0, bp->pos.y / s - (B.my - FACEND_BOMB_MARK_UP));
}
static s32 bombOnTarget(PropRecord *bp, f32 *dist)
{
    f32 s = sc(), dx, dy, dz;
    PropRecord *p = bp;
    if (!bp) return 0;
    dx = bp->pos.x / s - B.mx; dy = bp->pos.y / s - B.my; dz = bp->pos.z / s - B.mz;
    if (dist) *dist = sqrtf(dx * dx + dy * dy + dz * dz);
    for (; p; p = p->parent) if (p == B.tank) return 1;
    return 0;
}
void facend_bomb_tick(s32 dt)
{
    if (!B.armed || dt <= 0) return;
    B.absT += dt;
    tickLines(dt);
    fpTick(dt);
    tankFxTick(dt);
    if (!B.tankOk && B.glassDown) resolveTank();
    if (B.tank && !propListed(B.tank)) { printf(FB ": the target tank left the prop list\n"); B.tank = NULL; B.tankOk = 0; B.markerOn = 0; }
    if (B.glassDown && B.tankOk && !B.planted && !B.thrown && !B.markerOn) { B.markerOn = 1; B.markerOnT = B.absT; }
    /* Ourumov's demand while Bond goes to the tank (or a few seconds after Bond's reply) */
    if (B.markerOn && !B.comeOutDone && !B.planted && B.saidT[FBL_PINT]) {
        f32 bx, by, bz, d = 1e9f;
        if (bondAuth(&bx, &by, &bz)) d = sqrtf((bx - B.sx) * (bx - B.sx) + (bz - B.sz) * (bz - B.sz));
        if (d < 120.0f || B.absT - B.saidT[FBL_PINT] > 6 * TPS) {
            B.comeOutDone = 1;
            facend_bomb_say(FBL_COMEOUT, NULL, 0, d < 120.0f ? "Bond heads for the tank" : "Bond takes his time");
            facend_bomb_say(FBL_ORIGINAL, NULL, 0, "Bond's retort");
        }
    }
    if (B.thrown && !B.planted) {
        PropRecord *bp = B.w ? B.w->prop : NULL;
        s32 stuck = bp && (bp->parent != NULL || (B.w->runtime_bitflags & RUNTIMEBITFLAG_EMBEDDED) || !(B.w->runtime_bitflags & RUNTIMEBITFLAG_HASPROJECTILE));
        if (stuck || B.absT - B.thrownT >= FACEND_BOMB_PLANT_WAIT) {
            B.planted = 1; B.plantT = B.absT; B.markerOn = 0;
            B.onTank = bombOnTarget(bp, &B.plantDist);
            B.parentTank = bp && bp->parent == B.tank;
            if (!B.onTank || B.plantDist > 3.0f) snapToTank(bp);   /* GM-26 (t934u / t937u): on the tank face, never in the air / on the floor */
            if (!portBomb6mInfo(B.w, &B.remain, NULL, NULL)) B.remain = BOMB6M_FUSE;
            if (bp) printf(FB ": the bomb at %.1f %.1f %.1f (tank centre %.1f %.1f: %.1f off the axis, %.1f above the floor), marker %.1f %.1f %.1f\n", bp->pos.x / sc(), bp->pos.y / sc(), bp->pos.z / sc(), B.tx, B.tz,
                           sqrtf((bp->pos.x / sc() - B.tx) * (bp->pos.x / sc() - B.tx) + (bp->pos.z / sc() - B.tz) * (bp->pos.z / sc() - B.tz)), bp->pos.y / sc() - (B.my - FACEND_BOMB_MARK_UP), B.mx, B.my, B.mz);
            printf(FB ": PLANTED: the 6-minute bomb sits %s (%.1f from the marker, %d ticks after the throw, parent %s), counting from 06.00 - the decoder door blows\n",
                   B.onTank ? "on the rear-right tank" : "NOT on the target tank", B.plantDist, B.absT - B.thrownT,
                   bp && bp->parent ? (isTank(bp->parent) ? "a gas tank" : "a prop") : "none");
            /* Ourumov never got to his demand: the beat is skipped (the blast is now) */
            B.comeOutDone = 1;
        }
    }
    if (B.planted && !B.switched && B.w) {   /* GM-26 (t935u): the clear prompt when Bond is at the bomb */
        s32 near = nearUse(NULL, NULL);
        if (near && (!B.promptOn || B.absT - B.promptT >= 4 * TPS)) { HUDMESSAGEBOTTOM("Press B to set the bomb timer to 3:00."); B.promptT = B.absT; B.prompts++; }
        B.promptOn = near;
    }
    if (B.planted && B.w) {
        s32 r = 0, st = 0;
        if (portBomb6mInfo(B.w, &r, &st, NULL)) B.remain = r;
        else if (B.remain > 0) { B.remain -= dt; if (B.remain < 0) B.remain = 0; }
    }
}

/* ------------------------------------------------------------------ the green ghost (world pass) */
/* a bomb-case-sized box (auth 9 x 7 x 3.6) on the tank face, its handle on top, semi-transparent green,
 * pulsing softly; drawn after the opaque room / prop pass (portArkWorldDraw), z-tested, no z write */
static Gfx *fpDraw(Gfx *gdl);
static Gfx *markerDraw(Gfx *gdl);
Gfx *facend_bomb_draw(Gfx *gdl)
{
    if (!V.on) gdl = markerDraw(gdl);   /* (the ghost is off while the hand sets the real case) */
    return fpDraw(gdl);
}
static Gfx *markerDraw(Gfx *gdl)
{
    static Vtx sv[2][64];
    static s32 buf;
    Vtx *v;
    f32 s = sc(), o[3], rx, rz, hw = 1.3f, hh = 1.9f, dep = 1.2f, k, mf[4][4], cx, cy, cz;
    s32 nv = 0, a, i, j;
    coord3d *rp;
    Mtx *m;
    if (!B.markerOn || !B.tankOk || !B.tank || !gdl || !live()) return gdl;
    if (B.tankRoom < 0 || !getROOMID_isRendered(B.tankRoom)) return gdl;
    if (!(rp = getRoomPositionByIndex(B.tankRoom))) return gdl;
    k = s * get_room_data_float1();   /* auth -> room space (as port_ark_fin_p4geo.c) */
    o[0] = rp->x; o[1] = rp->y; o[2] = rp->z;
    rx = -B.nz; rz = B.nx;
    buf ^= 1; v = sv[buf];
    a = 110 + (s32)(50.0f * sinf((f32)B.absT * 0.08f));
    cx = B.mx; cy = B.my; cz = B.mz;
    {   /* 2 boxes: the case and the handle; each 8 corners, 6 faces as quads (24 vertices) */
        static const s32 kF[6][4] = { { 0, 1, 3, 2 }, { 4, 6, 7, 5 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 5, 7, 3 } };
        f32 box[2][4] = { { hw, hh, dep, 0.0f }, { 0.5f, 0.3f, 0.5f, hh + 0.3f } };   /* half width, half height, depth, lift: ~1.6x the 6-minute bomb as it sits on the tank */
        s32 b;
        for (b = 0; b < 2; b++) {
            f32 c8[8][3];
            for (i = 0; i < 8; i++) {
                f32 sx = (i & 1) ? box[b][0] : -box[b][0], sy = ((i & 2) ? box[b][1] : -box[b][1]) + box[b][3], sd = (i & 4) ? box[b][2] : FB_MARK_BACK;
                c8[i][0] = cx + rx * sx + B.nx * sd; c8[i][1] = cy + sy; c8[i][2] = cz + rz * sx + B.nz * sd;
            }
            for (j = 0; j < 6; j++) for (i = 0; i < 4; i++) {
                Vtx *q = &v[nv++];
                const f32 *c = c8[kF[j][i]];
                s32 e;
                for (e = 0; e < 3; e++) { f32 w = (c[e] * k - o[e]) * FB_FXS; if (w > 32767.0f) w = 32767.0f; if (w < -32768.0f) w = -32768.0f; q->v.ob[e] = (s16)w; }
                q->v.flag = 0; q->v.tc[0] = q->v.tc[1] = 0;
                q->v.cn[0] = j == 1 ? 120 : 40; q->v.cn[1] = 255; q->v.cn[2] = j == 1 ? 140 : 70; q->v.cn[3] = (u8)(j == 1 ? a + 20 : a);
            }
        }
    }
    if (!(m = dynAllocateMatrix())) return gdl;
    memset(mf, 0, sizeof mf);
    mf[0][0] = mf[1][1] = mf[2][2] = 1.0f / FB_FXS; mf[3][3] = 1.0f;
    matrix_4x4_f32_to_s32(mf, (s32 (*)[4])m);
    gdl = applyRoomMatrixToDisplayList(gdl, B.tankRoom);
    gSPMatrix(gdl++, osVirtualToPhysical(m), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
    gDPPipeSync(gdl++);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_TEXTURE_GEN | G_CULL_BOTH);
    gSPSetGeometryMode(gdl++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(gdl++, G_RM_ZB_XLU_SURF, G_RM_ZB_XLU_SURF2);
    for (i = 0; i < nv; i += 16) {
        s32 n = nv - i < 16 ? nv - i : 16, q;
        gSPVertex(gdl++, osVirtualToPhysical(&v[i]), n, 0);
        for (q = 0; q + 3 < n; q += 4) gSP2Triangles(gdl++, q, q + 1, q + 2, 0, q, q + 2, q + 3, 0);
    }
    gDPPipeSync(gdl++);
    gDPSetRenderMode(gdl++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    gSPSetGeometryMode(gdl++, G_CULL_BACK);
    gSPPopMatrix(gdl++, G_MTX_MODELVIEW);
    if (!B.markerDraws++) printf(FB ": green marker first drawn (room %d, %d vertices, alpha %d)\n", B.tankRoom, nv, a);
    if (!B.glassDown) B.markerBeforeGlass++;
    return gdl;
}

/* ------------------------------------------------------------------ info / tests */
void facend_bomb_info(FacendBombInfo *o)
{
    s32 i;
    if (!o) return;
    memset(o, 0, sizeof *o);
    o->active = facend_bomb_active(); o->armed = B.armed; o->gaveBomb = B.gaveBomb;
    o->haveBomb = bondinvHasInvItem(ITEM_BOMBCASE); o->ammo = bombCount();
    o->markerOn = B.markerOn; o->markerOnT = B.markerOn || B.markerOnT ? B.markerOnT : -1; o->markerDraws = B.markerDraws; o->markerBeforeGlass = B.markerBeforeGlass;
    o->surfOk = B.surfOk; o->surfR = B.surfR; o->surfX = B.surfX; o->surfZ = B.surfZ; o->surfVerts = B.surfVerts;
    o->markGap = B.surfOk ? (B.mx - B.surfX) * B.nx + (B.mz - B.surfZ) * B.nz + FB_MARK_BACK : 99.0f;   /* the marker's back face to the surface along the normal */
    o->tankOk = B.tankOk; o->tankRoom = B.tankRoom; o->tankX = B.tx; o->tankZ = B.tz; o->markX = B.mx; o->markY = B.my; o->markZ = B.mz; o->nx = B.nx; o->nz = B.nz;
    o->standX = B.sx; o->standZ = B.sz;
    o->gateBlockedEarly = B.blockEarly; o->gateBlockedSpot = B.blockSpot; o->gateAllowed = B.allowed;
    o->thrown = B.thrown; o->thrownT = B.thrownT; o->planted = B.planted; o->plantT = B.plantT; o->plantOnTank = B.onTank; o->plantParentTank = B.parentTank; o->plantDist = B.plantDist;
    o->remain = B.planted ? B.remain : -1; o->switched = B.switched; o->switchT = B.switchT; o->switchDuringCountdown = B.switchCd; o->pressBlocked = B.pressBlocked; o->countdownOn = B.countdown;
    o->tankHits = B.tankHits; o->tankDamaged = B.hitTank != NULL; o->tankDamagedIdx = B.tankIdx; o->tankFx = B.tankFx > 1 ? B.tankFx - 1 : 0;
    o->fpOn = V.on; o->fpDone = V.done; o->fpT = V.t; o->fpPlacedT = V.placedT; o->fpPressT = V.pressT; o->fpPressed = V.pressed; o->fpBlocked = V.blocked; o->fpDraws = V.draws; o->fpNoThrow = V.noThrow; o->fpTries = V.placeTries; o->fpStartT = V.absStart;
    o->fpX1 = V.x1; o->fpZ1 = V.z1; o->fpTh1 = V.th1; o->fpVt1 = V.vt1;
    o->tanksLive = countTanks(); o->tanksStart = B.tanksStart; o->tanksForced = s_fixedTanks; o->tanksBlocked = B.tankBlocked; o->shieldHits = B.shieldHits;
    o->nLines = B.nOrder;
    for (i = 0; i < B.nOrder && i < 24; i++) o->lineOrder[i] = B.order[i];
    for (i = 0; i < FBL_N; i++) o->lineT[i] = B.saidT[i];
    o->snapped = B.snapped; o->useOk = B.useOk; o->useFar = B.useFar; o->shotDet = B.shotDet; o->prompts = B.prompts;
    if (B.w && B.planted && ((ObjectRecord *)B.w)->prop && (propListed(((ObjectRecord *)B.w)->prop) || ((ObjectRecord *)B.w)->prop->parent)) {   /* embedded: a child of the tank */
        PropRecord *bp = ((ObjectRecord *)B.w)->prop; f32 s = sc();
        o->bombLive = 1; o->bombX = bp->pos.x / s; o->bombY = bp->pos.y / s; o->bombZ = bp->pos.z / s;
        o->bombAxisD = sqrtf((o->bombX - B.tx) * (o->bombX - B.tx) + (o->bombZ - B.tz) * (o->bombZ - B.tz));
        o->bombAboveFloor = o->bombY - (B.my - FACEND_BOMB_MARK_UP);
    }
}
s32 facend_bomb_test_stand(void)
{
    f32 s = sc(), fy = 0;
    StandTile *t;
    coord3d eye;
    if (!B.tankOk || !g_CurrentPlayer || !g_CurrentPlayer->prop) return 0;
    if (!(t = tileAt(B.sx, FB_HALL, B.sz, &fy))) return 0;
    eye.x = B.sx * s; eye.y = fy + g_CurrentPlayer->eyeheight; eye.z = B.sz * s;
    change_player_pos_to_target(&g_CurrentPlayer->field_488, &eye, t);
    g_CurrentPlayer->prop->pos = eye;
    g_CurrentPlayer->prop->stan = t;
    g_CurrentPlayer->field_70 = fy;
    g_CurrentPlayer->vv_theta = atan2f(-(B.mx - B.sx), B.mz - B.sz) * (360.0f / M_TAU_F);
    if (g_CurrentPlayer->vv_theta < 0.0f) g_CurrentPlayer->vv_theta += 360.0f;
    g_CurrentPlayer->vv_verta = -6.0f;
    printf(FB ": TEST: Bond on the stand spot %.1f %.1f, facing the marker (theta %.1f)\n", B.sx, B.sz, g_CurrentPlayer->vv_theta);
    return 1;
}

/* GM-26 (t934u) test: Bond stands `back` auth off the marker along the face normal (shorter if no floor there), his
 * view `offDeg` off the marker - the generous reach of the 3:00 press. Returns the distance used (0 = no spot) */
f32 facend_bomb_test_stand_far(f32 back, f32 offDeg)
{
    f32 s = sc(), fy = 0, d, x = 0, z = 0;
    StandTile *t = NULL;
    coord3d eye;
    if (!B.tankOk || !g_CurrentPlayer || !g_CurrentPlayer->prop) return 0;
    for (d = back; d >= 14.0f; d -= 4.0f) {
        x = B.mx + B.nx * d; z = B.mz + B.nz * d;
        if ((t = tileAt(x, FB_HALL, z, &fy)) != NULL) break;
    }
    if (!t) return 0;
    eye.x = x * s; eye.y = fy + g_CurrentPlayer->eyeheight; eye.z = z * s;
    change_player_pos_to_target(&g_CurrentPlayer->field_488, &eye, t);
    g_CurrentPlayer->prop->pos = eye;
    g_CurrentPlayer->prop->stan = t;
    g_CurrentPlayer->field_70 = fy;
    g_CurrentPlayer->vv_theta = atan2f(-(B.mx - x), B.mz - z) * (360.0f / M_TAU_F) + offDeg;
    while (g_CurrentPlayer->vv_theta < 0.0f) g_CurrentPlayer->vv_theta += 360.0f;
    while (g_CurrentPlayer->vv_theta >= 360.0f) g_CurrentPlayer->vv_theta -= 360.0f;
    g_CurrentPlayer->vv_verta = -6.0f;
    printf(FB ": TEST: Bond %.1f off the marker at %.1f %.1f, view %.0f deg off it\n", d, x, z, offDeg);
    return d;
}
s32 facend_bomb_test_shoot(void)
{
    ObjectRecord *obj;
    coord3d pos;
    if (!B.w || !B.planted || !((ObjectRecord *)B.w)->prop) return 0;
    obj = (ObjectRecord *)B.w;
    pos = obj->prop->pos;
    printf(FB ": TEST: a round of Bond's (PP7) on the planted bomb\n");
    objApplyDamage(obj, 1.0f, &pos, ITEM_WPPK, 0);
    return 1;
}
