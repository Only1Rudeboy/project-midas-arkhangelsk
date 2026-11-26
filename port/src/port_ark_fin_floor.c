/* Facility Finale package 1.1: the upper level (Facility rooms 50..62) floor in the bright film terrazzo.
 * Runtime only: when a room's primary display list is loaded (bg.c -> portArkRoomGdl), the settex words of
 * that room's FLOOR batches are rewritten to another stock ROM texture and the floor vertices get a lighter
 * shade. A batch counts as floor when (almost) all of its triangles are horizontal and lie on the room's
 * lowest walkable level. The ROM and its files are not modified. */
#include <stdio.h>
#include <string.h>
#include <ultra64.h>
extern char *getenv(const char *);
extern float fabsf(float);
extern void *memset(void *, int, size_t);
#include "bondtypes.h"
#include "game/bg.h"
#include "port_ark_finale_sm.h"
#include "port_ark_fin_floor.h"

#define FF "ark: facend: floor"

static s32 s_on = -1, s_rooms, s_batches, s_verts;
static s32 floorOn(void)
{
    if (s_on < 0) { const char *e = getenv("GE_ARK_FILMFLOOR"); s_on = !(e && e[0] == '0'); }
    return s_on;
}
s32 facend_floor_stats(s32 *rooms, s32 *batches, s32 *verts) { if (rooms) *rooms = s_rooms; if (batches) *batches = s_batches; if (verts) *verts = s_verts; return s_rooms; }

static u32 be32(const u8 *c) { return ((u32)c[0] << 24) | ((u32)c[1] << 16) | ((u32)c[2] << 8) | c[3]; }

#define FF_MAXB 64
typedef struct { s32 at; u16 tex; s32 tris, flat, low, fl; } FFBatch;

/* The film floor: stock texture 901 (32x32, the same format as the Facility floors 311 / 695 / 696 - a light
 * marble tile with fine grout) in place of the grey Facility floor tiles; floor vertex shades lifted toward white. */
#define FF_TEX_FILM   901
#define FF_LIFT       0.45f   /* share of the way to white for the floor vertex colours */
static s32 floorTex(u16 t) { return t == 311 || t == 695 || t == 696 || t == 235; }

/* one pass over the DL: per settex batch, its triangles (flat = horizontal, low = on the room floor level) */
static s32 scan(s32 room, const u8 *dl, s32 len, FFBatch *b, s32 *nb, f32 *floorY, s32 pass, u8 *vmark, s32 nvtx)
{
    Vtx *vt = g_BgRoomInfo[room].vertices;
    s32 cache[16], i, cur = -1;
    f32 lo = 1e30f;
    if (!vt) return 0;
    for (i = 0; i < 16; i++) cache[i] = -1;
    for (i = 0; i + 8 <= len; i += 8) {
        const u8 *c = dl + i;
        u32 w0 = be32(c), w1 = be32(c + 4);
        u8 op = c[0];
        if (op == 0xb8) break;
        if (op == 0xc0) {
            if (pass == 0) { if (*nb < FF_MAXB) { cur = (*nb)++; memset(&b[cur], 0, sizeof b[cur]); b[cur].at = i; b[cur].tex = (u16)(w1 & 0xfff); } else cur = -1; }
            else { s32 k; cur = -1; for (k = 0; k < *nb; k++) if (b[k].at == i) cur = k; }
            continue;
        }
        if (op == 0x04) {
            s32 n = (s32)((w0 & 0xffff) / 16), d = (s32)((w0 >> 16) & 0xf), off = (s32)((w1 & 0xffffff) / 16), k;
            for (k = 0; k < n && d + k < 16; k++) cache[d + k] = (off + k < nvtx) ? off + k : -1;
            continue;
        }
        if (op == 0xb1 || op == 0xbf) {
            s32 t, nt = op == 0xb1 ? 4 : 1;
            for (t = 0; t < nt; t++) {
                s32 ix[3], k, ok = 1; f32 p[3][3], ux, uy, uz, vx, vy, vz, nx, ny, nz, l;
                if (op == 0xb1) { ix[0] = (w1 >> (t * 8)) & 0xf; ix[1] = (w1 >> (t * 8 + 4)) & 0xf; ix[2] = (w0 >> (t * 4)) & 0xf; if (!ix[0] && !ix[1] && !ix[2]) continue; }
                else { ix[0] = ((w1 >> 16) & 0xff) / 10; ix[1] = ((w1 >> 8) & 0xff) / 10; ix[2] = (w1 & 0xff) / 10; }
                for (k = 0; k < 3; k++) { s32 v = ix[k] < 16 ? cache[ix[k]] : -1; if (v < 0) { ok = 0; break; } p[k][0] = vt[v].v.ob[0]; p[k][1] = vt[v].v.ob[1]; p[k][2] = vt[v].v.ob[2]; }
                if (!ok) continue;
                ux = p[1][0] - p[0][0]; uy = p[1][1] - p[0][1]; uz = p[1][2] - p[0][2];
                vx = p[2][0] - p[0][0]; vy = p[2][1] - p[0][1]; vz = p[2][2] - p[0][2];
                nx = uy * vz - uz * vy; ny = uz * vx - ux * vz; nz = ux * vy - uy * vx;
                l = nx * nx + ny * ny + nz * nz;
                if (l < 1e-6f) continue;
                if (pass == 0) {
                    if (cur >= 0) b[cur].tris++;
                    if (ny * ny > 0.97f * l) { f32 y = (p[0][1] + p[1][1] + p[2][1]) / 3.0f; if (cur >= 0) b[cur].flat++; if (y < lo) lo = y; }
                } else if (pass == 1) {
                    if (cur >= 0 && ny * ny > 0.97f * l && fabsf((p[0][1] + p[1][1] + p[2][1]) / 3.0f - *floorY) < 12.0f) b[cur].low++;
                } else if (pass == 2) {   /* 1 = used by a floor batch, 2 = used by anything else */
                    for (k = 0; k < 3; k++) { s32 v = cache[ix[k]]; if (v >= 0 && v < nvtx) vmark[v] |= (cur >= 0 && b[cur].fl) ? 1 : 2; }
                }
            }
        }
    }
    if (pass == 0) *floorY = lo;
    return 1;
}

s32 facend_floor_room_gdl(s32 room, u8 *dl, s32 len)
{
    static FFBatch b[FF_MAXB];
    static u8 vmark[4096];
    s32 nb = 0, k, changed = 0, nv = 0, nvtx;
    f32 fy = 0;
    if (room < FACEND_ROOM(50) || room > FACEND_ROOM(62) || !dl || len <= 0 || !floorOn()) return len;
    nvtx = (s32)(g_BgRoomInfo[room].usize_point_index_binary / 16);
    if (nvtx <= 0 || nvtx > 4096) nvtx = 4096;
    if (!scan(room, dl, len, b, &nb, &fy, 0, NULL, nvtx)) { printf(FF ": room %d: no vertices at DL load, left stock\n", room); return len; }
    scan(room, dl, len, b, &nb, &fy, 1, NULL, nvtx);
    for (k = 0; k < nb; k++) {
        FFBatch *q = &b[k];
        q->fl = q->tris > 0 && floorTex(q->tex) && q->flat * 10 >= q->tris * 9;
        if (q->fl) {
            u8 *c = dl + q->at + 4;
            u32 w1 = be32(c);
            w1 = (w1 & ~0xfffu) | FF_TEX_FILM;
            c[0] = (u8)(w1 >> 24); c[1] = (u8)(w1 >> 16); c[2] = (u8)(w1 >> 8); c[3] = (u8)w1;
            changed++;
        }
    }
    if (changed) {
        Vtx *vt = g_BgRoomInfo[room].vertices;
        memset(vmark, 0, nvtx);
        scan(room, dl, len, b, &nb, &fy, 2, vmark, nvtx);
        for (k = 0; k < nvtx; k++) {
            s32 j;
            if (vmark[k] != 1) continue;
            for (j = 0; j < 3; j++) { s32 cc = vt[k].v.cn[j]; cc = cc + (s32)((255 - cc) * FF_LIFT); vt[k].v.cn[j] = (u8)(cc > 255 ? 255 : cc); }
            nv++;
        }
        s_rooms++; s_batches += changed; s_verts += nv;
    }
    printf(FF ": room %d (fac %d): %d of %d batches -> film floor tex %d, %d floor vertices lifted\n", room, room - FACEND_ROOM(0), changed, nb, FF_TEX_FILM, nv);
    return len;
}
