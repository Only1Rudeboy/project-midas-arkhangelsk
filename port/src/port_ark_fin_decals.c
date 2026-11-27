/* Facility Finale package 3: persistent glass bullet holes (see port_ark_fin_decals.h). Runtime only. */
#include <stdio.h>
#include <string.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/explosion.h"
#include "port_ark_fin_decals.h"

#define DC "ark: facend: decals"
#define CHUNK BULLET_IMPACT_BUFFER_LEN
typedef char facend_decal_chunk_check[(FACEND_DECAL_MAX % CHUNK) == 0 ? 1 : -1];

extern s32 g_GlobalTimer;

static struct BulletImpact s_store[FACEND_DECAL_MAX];
static s32 s_born[FACEND_DECAL_MAX];
static PropRecord *s_seenP[CHUNK];   /* the ring slot already counted as capped (one count per impact) */
static s16 s_seenV[CHUNK];
static struct {
    PropRecord *pane[FACEND_DECAL_PANES];
    s32 nPane, n, captured, capped, cleared, cappedLogged;
} D;

void facend_decals_reset(void)
{
    s32 i;
    memset(&D, 0, sizeof D);
    memset(s_store, 0, sizeof s_store);
    memset(s_seenP, 0, sizeof s_seenP); memset(s_seenV, 0, sizeof s_seenV);
    for (i = 0; i < FACEND_DECAL_MAX; i++) s_store[i].room = -1;   /* the stock renderer skips room < 0 */
}

/* stage unload (QA 5.4): the panes and their holes belong to the stage that goes */
void facend_finale_stage_unload(void)
{
    extern void facend_dec_forget(const char *why);
    extern void facend_bomb_forget(void);
    facend_dec_forget("stage unload");
    facend_bomb_forget();   /* GM-19: the target tank / the planted bomb belong to the stage that goes */
    if (D.nPane || D.n) printf(DC ": stage unload - %d watched pane(s), %d stored hole(s) dropped\n", D.nPane, D.n);
    facend_decals_reset();
}

static s32 watched(PropRecord *p)
{
    s32 k;
    if (!p) return -1;
    for (k = 0; k < D.nPane; k++) if (D.pane[k] == p) return k;
    return -1;
}

s32 facend_decals_watch(PropRecord *pane)
{
    if (!pane || !pane->obj) return 0;
    if (watched(pane) >= 0) return 1;
    if (D.nPane >= FACEND_DECAL_PANES) return 0;
    D.pane[D.nPane++] = pane;
    printf(DC ": watching pane prop %p (pad %d) - its bullet holes persist until it shatters\n", (void *)pane, (s32)pane->obj->pad);
    return 1;
}

static s32 paneGone(PropRecord *p) { return !p || !p->obj || p->obj->prop != p || (p->obj->state & PROPSTATE_DESTROYED); }

void facend_decals_tick(void)
{
    s32 i, k;
    if (!D.nPane || !g_BulletImpactBuffer) return;
    for (k = 0; k < D.nPane; k++) {   /* a shattered pane: its holes go with the glass */
        PropRecord *p = D.pane[k];
        s32 n = 0;
        if (!paneGone(p)) continue;
        for (i = 0; i < D.n; i++) if (s_store[i].prop == p && s_store[i].room >= 0) { s_store[i].room = -1; n++; }
        D.cleared += n;
        printf(DC ": pane prop %p shattered - %d persistent hole(s) dropped with it\n", (void *)p, n);
        D.pane[k] = D.pane[--D.nPane]; k--;
    }
    for (i = 0; i < CHUNK; i++) {   /* new impacts on a watched pane: into the store, the ring slot retired */
        struct BulletImpact *e = &g_BulletImpactBuffer[i];
        s32 v;
        if (e->room < 0 || watched(e->prop) < 0) continue;
        if (D.n >= FACEND_DECAL_MAX) {
            if (s_seenP[i] == e->prop && s_seenV[i] == e->vertex_list[0].v.ob[0]) continue;
            s_seenP[i] = e->prop; s_seenV[i] = e->vertex_list[0].v.ob[0];
            D.capped++;
            if (!D.cappedLogged) { D.cappedLogged = 1; printf(DC ": store full (%d) - further holes stay stock (they fade as usual)\n", FACEND_DECAL_MAX); }
            continue;
        }
        s_store[D.n] = *e;
        for (v = 0; v < 4; v++) s_store[D.n].vertex_list[v].v.cn[3] = 0xff;   /* the ring fades the slots ahead of its head */
        s_born[D.n] = g_GlobalTimer;
        D.n++; D.captured++;
        e->room = -1;
    }
}

s32 facend_decals_count(PropRecord *pane)
{
    s32 i, n = 0;
    for (i = 0; i < D.n; i++) if (s_store[i].room >= 0 && (!pane || s_store[i].prop == pane)) n++;
    return n;
}
s32 facend_decals_captured(void) { return D.captured; }
s32 facend_decals_capped(void) { return D.capped; }
s32 facend_decals_cleared(void) { return D.cleared; }
s32 facend_decals_oldest_age(void)
{
    s32 i;
    for (i = 0; i < D.n; i++) if (s_store[i].room >= 0) return g_GlobalTimer - s_born[i];
    return 0;
}

/* GM-21: the stock renderer re-selects the texture whenever impact_type changes from one hole to the next and the
 * matrix whenever the model node changes - with hundreds of mixed holes on a pane that was ~6 extra GBI commands per
 * hole (the 015f378 crash frame: 750 stored holes = ~70 KB of the 140 KB gfx pool). The holes are drawn grouped by
 * (impact_type, model node) instead: the other groups are hidden (room -1) for the call and restored after, so the
 * stored vertices never move or change (the display list points into s_store). Chunks without a hole of the group
 * on this pane are skipped. Same holes, same order inside a group, same pass split. */
static s16 s_roomSave[FACEND_DECAL_MAX];
static s32 s_draws, s_groupsMax;
Gfx *portArkFinDecalsDraw(Gfx *gdl, PropRecord *prop, s32 pass)
{
    struct BulletImpact *saved;
    u8 state;
    s32 c, i, g, chunks, nKey = 0;
    s32 key[16];
    if (!D.n || !prop || !prop->obj || watched(prop) < 0 || paneGone(prop)) return gdl;
    for (i = 0; i < D.n; i++) {   /* the groups present on this pane */
        s32 k, kk;
        if (s_store[i].prop != prop || s_store[i].room < 0) continue;
        kk = ((s32)(u16)s_store[i].impact_type << 8) | (u8)s_store[i].model_render_pos_index;
        for (k = 0; k < nKey && key[k] != kk; k++) {}
        if (k == nKey) { if (nKey < 16) key[nKey++] = kk; else { nKey = 0; break; } }   /* > 16 groups: plain stock order */
    }
    saved = g_BulletImpactBuffer;
    state = prop->obj->state;   /* the renderer clears the pass bit when a chunk has nothing: keep the stock state */
    chunks = (D.n + CHUNK - 1) / CHUNK;
    if (nKey == 0) {
        for (c = 0; c < chunks; c++) { g_BulletImpactBuffer = &s_store[c * CHUNK]; gdl = explosionRenderBulletImpactOnProp(gdl, prop, pass); }
    } else {
        if (nKey > s_groupsMax) s_groupsMax = nKey;
        for (i = 0; i < D.n; i++) s_roomSave[i] = s_store[i].room;
        for (g = 0; g < nKey; g++) {
            for (c = 0; c < chunks; c++) {
                s32 any = 0, e = (c + 1) * CHUNK < D.n ? (c + 1) * CHUNK : D.n;
                for (i = c * CHUNK; i < e; i++) {
                    s32 kk = ((s32)(u16)s_store[i].impact_type << 8) | (u8)s_store[i].model_render_pos_index;
                    s32 on = s_roomSave[i] >= 0 && s_store[i].prop == prop && kk == key[g];
                    s_store[i].room = on ? s_roomSave[i] : -1;
                    any |= on;
                }
                if (!any) continue;
                g_BulletImpactBuffer = &s_store[c * CHUNK];
                gdl = explosionRenderBulletImpactOnProp(gdl, prop, pass);
            }
        }
        for (i = 0; i < D.n; i++) s_store[i].room = s_roomSave[i];
    }
    g_BulletImpactBuffer = saved;
    prop->obj->state = state;
    if ((s_draws++ % 600) == 0 && D.n >= CHUNK) printf(DC ": draw: %d stored hole(s), %d group(s) on pane %p (pass %d)\n", facend_decals_count(prop), nKey, (void *)prop, pass);
    return gdl;
}
