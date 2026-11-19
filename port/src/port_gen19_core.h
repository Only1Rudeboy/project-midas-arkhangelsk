/* port_gen19_core.h - game-independent core of port_gen19.c (Control room 19
 * generator set): pose math (= port/tools/control_gen19/motion.py), the
 * primary-DL patch, the converted-tail check and the draw snapshot.
 *
 * No game state in here: port_gen19.c supplies the live values (room info,
 * HQ switch, tick time) and port/tools/control_gen19/test_gen19.c drives the
 * same code offline against the ROM-derived room 19 data.
 * Needs: u8/s16/u16/s32/u32/f32/f64, <string.h>, <math.h>, port_gen19_geo.h.
 *
 * Snapshot (one slot, G19_SNAP_BYTES, segment 14 while room 19 draws):
 *   [0, VOFF)        room 19 vertices (live copy; stock-block vertices
 *                    collapsed onto one point while the generator is shown)
 *   [VOFF, MOFF)     generator vertices, host order (static, written once at
 *                    allocation; only the two lamp parts' colours change)
 *   [MOFF, TOFF)     one matrix per part (static parts written at a full
 *                    build, moving parts on every refresh)
 *   [TOFF, +CAP)     copy of the tail as texLoadFromGdl converted it, or an
 *                    immediate G_ENDDL (stock look)
 * Per refresh only the moving parts' matrices, changed lamp colours and
 * the room-vertex chunks found edited by the rolling compare are written. */
#ifndef PORT_GEN19_CORE_H
#define PORT_GEN19_CORE_H

/* the project's include/ string.h / math.h shadow the C library ones and do
 * not declare everything; -ffreestanding: call the compiler builtins (they
 * lower to the C library) so every prototype is exact (f64, not int) */
#define g19_memcpy __builtin_memcpy
#define g19_memmove __builtin_memmove
#define g19_memset __builtin_memset
#define g19_memcmp __builtin_memcmp
#define g19_sin __builtin_sin
#define g19_cos __builtin_cos
#define g19_asin __builtin_asin
#define g19_sqrt __builtin_sqrt
#define g19_fmod __builtin_fmod
#ifndef G19_PI
#define G19_PI 3.141592653589793
#endif
#define G19_SNAP_N 4                 /* ring slots (render thread: frame k drawn while tick k+1 runs) */
#define G19_CHUNKS 64                /* rolling compare of the live room vertices: 1/64 per refresh */
#define G19_CHUNK_BYTES ((((G19_SNAP_VOFF + G19_CHUNKS - 1) / G19_CHUNKS) + 15) & ~15)
#define G19_GROW_RESERVE (G19_TAIL_CAP - G19_TAIL_BYTES + 256)   /* texLoadFromGdl growth of the materials */
enum { G19K_STATIC, G19K_ROTATE, G19K_OSC, G19K_LINKED, G19K_TRANSLATE, G19K_BLINK };
_Static_assert(G19_CHUNK_BYTES * G19_CHUNKS >= G19_SNAP_VOFF, "chunks cover the room vertices");
_Static_assert(G19_SNAP_BYTES < 0x800000 && G19_SNAP_TOFF + G19_TAIL_CAP == G19_SNAP_BYTES, "snapshot layout");

/* ------------------------------------------------------------ pose (= motion.py) */
static f64 g19PyMod(f64 x, f64 m) { f64 r = g19_fmod(x, m); if (r < 0) r += m; return r; }   /* Python % for floats */
static f64 g19Offset(const G19Part *p, f64 t) { return p->p[0] * g19_sin(2 * G19_PI * t / p->p[1]); }
static f64 g19AngleDeg(s32 k, f64 t)
{
    const G19Part *p = &kG19Part[k];
    switch (p->kind)
    {
    case G19K_ROTATE: return g19PyMod(p->p[0] * t, 360.0);
    case G19K_OSC:
        return p->p[0] + p->p[1] * g19_sin(2 * G19_PI * p->p[2] * t) + 0.35 * p->p[1] * g19_sin(2 * G19_PI * p->p[2] * 4.3 * t + 1.1);
    case G19K_LINKED:
    {
        f64 d = g19Offset(&kG19Part[p->link], t) / p->p[0];
        if (d > 1.0) d = 1.0;
        if (d < -1.0) d = -1.0;
        return g19_asin(d) * (180.0 / G19_PI);
    }
    }
    return 0.0;
}
static s32 g19LampOn(s32 k, f64 t) { const G19Part *p = &kG19Part[k]; return g19PyMod(t / p->p[0] + p->p[1], 1.0) < 0.5; }
static s32 g19Moving(s32 k) { s32 kd = kG19Part[k].kind; return kd != G19K_STATIC && kd != G19K_BLINK; }

/* row-vector matrix of part k at time t: room-local = tail * (1/K) * R + T */
static void g19PartMtxF(s32 k, f64 t, f64 m[4][4])
{
    const G19Part *p = &kG19Part[k];
    f64 ik = 1.0 / (f64) G19_K, R[3][3], tr[3];
    s32 i, j;
    for (i = 0; i < 3; i++) { for (j = 0; j < 3; j++) R[i][j] = i == j; tr[i] = p->piv[i]; }
    if (p->kind == G19K_ROTATE || p->kind == G19K_OSC || p->kind == G19K_LINKED)
    {
        f64 n = g19_sqrt(p->axis[0] * p->axis[0] + p->axis[1] * p->axis[1] + p->axis[2] * p->axis[2]);
        f64 a[3] = { p->axis[0] / n, p->axis[1] / n, p->axis[2] / n };
        f64 th = g19AngleDeg(k, t) * (G19_PI / 180.0), c = g19_cos(th), s = g19_sin(th), C = 1.0 - c;
        /* Rodrigues (column form, p' = R p) as motion.rotate */
        R[0][0] = c + a[0] * a[0] * C;        R[0][1] = a[0] * a[1] * C - a[2] * s; R[0][2] = a[0] * a[2] * C + a[1] * s;
        R[1][0] = a[1] * a[0] * C + a[2] * s; R[1][1] = c + a[1] * a[1] * C;        R[1][2] = a[1] * a[2] * C - a[0] * s;
        R[2][0] = a[2] * a[0] * C - a[1] * s; R[2][1] = a[2] * a[1] * C + a[0] * s; R[2][2] = c + a[2] * a[2] * C;
    }
    else if (p->kind == G19K_TRANSLATE)
    {
        f64 d = g19Offset(p, t);
        for (i = 0; i < 3; i++) tr[i] += p->axis[i] * d;   /* motion.py: p + axis*offset (axis as authored) */
    }
    g19_memset(m, 0, sizeof(f64) * 16);
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) m[i][j] = R[j][i] * ik;   /* row vectors: transpose */
    for (i = 0; i < 3; i++) m[3][i] = tr[i];
    m[3][3] = 1.0;
}
static s32 g19RoundL(f64 x) { return x >= 0 ? (s32)(x + 0.5) : -(s32)(-x + 0.5); }
/* guMtxF2L layout exactly as gfx_pc.cpp gfx_sp_matrix reads it (host words) - as control_v13 cpMtxF2L */
static void g19MtxF2L(f64 m[4][4], u32 *w)
{
    s32 i, j;
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j += 2)
        {
            s32 a = g19RoundL(m[i][j] * 65536.0), b = g19RoundL(m[i][j + 1] * 65536.0);
            w[i * 2 + j / 2] = ((u32) a & 0xffff0000u) | (((u32) b >> 16) & 0xffffu);
            w[8 + i * 2 + j / 2] = ((u32) a << 16) | ((u32) b & 0xffffu);
        }
}

/* ------------------------------------------------------------ DL patch (raw big-endian list, before texLoadFromGdl) */
static u32 g19Fnv(const u8 *b, s32 n) { u32 h = 0x811c9dc5u; s32 i; for (i = 0; i < n; i++) h = (h ^ b[i]) * 0x01000193u; return h; }
static void g19Put(u8 *c, u32 a, u32 b) { c[0] = a >> 24; c[1] = a >> 16; c[2] = a >> 8; c[3] = a; c[4] = b >> 24; c[5] = b >> 16; c[6] = b >> 8; c[7] = b; }
static u32 g19Get(const u8 *c) { return ((u32) c[0] << 24) | ((u32) c[1] << 16) | ((u32) c[2] << 8) | c[3]; }
/* Returns the new size, or -1 and the buffer untouched (stock room). The
 * stock list [0, at] stays byte-identical; at `at` goes G_DL(seg14+TOFF),
 * then the stock G_ENDDL, the relocated tail, then the stock bytes that
 * followed the end (padding). */
/* reload = the room was loaded before this stage (bg.c then passes the cached
 * cur_room_totalsize, i.e. exactly what the patched first load used): the same
 * size rule as the stock list; first load (memaGetLongestFree): room for the
 * texCopyGdls scratch copy and the material growth as well. */
static s32 g19PatchDl(u8 *dst, s32 allocsize, s32 expanded, s32 vtxbytes, s32 reload, const char **why)
{
    s32 at = -1, i, nsz;
    if (!dst || expanded <= 0 || (expanded & 7)) { *why = "no list"; return -1; }
    if (vtxbytes != G19_STOCK_NVTX * 16) { *why = "room 19 vertex count is not the stock one"; return -1; }
    for (i = 0; i + 8 <= expanded; i += 8) if (dst[i] == 0xb8) { at = i; break; }
    if (at < 0) { *why = "no G_ENDDL"; return -1; }
    if (g19Fnv(dst, at + 8) != G19_STOCK_DL_FNV) { *why = "room 19 primary list is not the stock one (FNV)"; return -1; }
    nsz = expanded + 8 + G19_TAIL_BYTES;
    if (reload ? nsz + 0x20 > allocsize : (s64) nsz * 2 + G19_GROW_RESERVE > allocsize) { *why = "no room in the room buffer"; return -1; }
    g19_memmove(dst + at + 16 + G19_TAIL_BYTES, dst + at + 8, expanded - at - 8);   /* stock padding after the end */
    g19Put(dst + at, 0x06000000u, 0x0e000000u + G19_SNAP_TOFF);                 /* G_DL */
    g19Put(dst + at + 8, 0xb8000000u, 0);                                       /* G_ENDDL (as stock) */
    for (i = 0; i < G19_TAIL_BYTES; i += 8)
    {
        u32 w0 = g19Get(kG19Tail + i), w1 = g19Get(kG19Tail + i + 4);
        u8 op = (u8)(w0 >> 24);
        if (op == 0x04) w1 = 0x0e000000u | (G19_SNAP_VOFF + (w1 & 0x7fffffu));
        else if (op == 0x01) w1 = 0x0e000000u | (G19_SNAP_MOFF + (w1 & 0x7fffffu));
        g19Put(dst + at + 16 + i, w0, w1);
    }
    *why = NULL;
    return nsz;
}

/* ------------------------------------------------------------ converted tail check (host words, after texLoadFromGdl) */
typedef struct { u32 w0, w1; } G19Cmd;
/* start index of the tail and its length (commands, incl. its G_ENDDL), or 0 */
static s32 g19TailFind(const G19Cmd *g, s32 n, s32 *start, s32 *len, const char **why)
{
    s32 i, j, mtx = 0, pop = 0, tris = 0;
    for (i = 0; i < n && (u8)(g[i].w0 >> 24) != 0xb8; i++);
    if (i >= n || i < 1 || (u8)(g[i - 1].w0 >> 24) != 0x06 || g[i - 1].w1 != 0x0e000000u + G19_SNAP_TOFF) { *why = "no G_DL to the snapshot tail before the end"; return 0; }
    for (j = i + 1; j < n; j++)
    {
        u32 w0 = g[j].w0, w1 = g[j].w1;
        u8 op = (u8)(w0 >> 24);
        if (op == 0xb8) break;
        if (op == 0x04)
        {
            u32 cnt = ((w0 >> 20) & 15) + 1, off = w1 & 0xffffffu;
            if ((w1 >> 24) != 0x0e || off < G19_SNAP_VOFF || off + cnt * 16 > G19_SNAP_MOFF || ((off - G19_SNAP_VOFF) & 15)) { *why = "tail vertex load outside the generator block"; return 0; }
        }
        else if (op == 0x01)
        {
            if (((w0 >> 16) & 0xff) != 0x04 || w1 != 0x0e000000u + G19_SNAP_MOFF + mtx * 64 || mtx != pop) { *why = "tail matrix not ours / out of order"; return 0; }
            mtx++;
        }
        else if (op == 0xbd) { if (++pop != mtx) { *why = "tail pop without push"; return 0; } }
        else if (op == 0xb1) tris++;
        else if (op == 0x06 || op == 0x05 || op == 0xb0 || op == 0x07) { *why = "tail branches"; return 0; }
    }
    if (j >= n || mtx != G19_NPART || pop != G19_NPART || (j + 1 - (i + 1)) * 8 > G19_TAIL_CAP || tris == 0) { *why = "tail incomplete / too large"; return 0; }
    *start = i + 1; *len = j + 1 - (i + 1); *why = NULL;
    return 1;
}

/* ------------------------------------------------------------ snapshot */
typedef struct {
    u8 *slot[G19_SNAP_N];
    u32 key[G19_SNAP_N];             /* frame key of the last refresh */
    u32 gen[G19_SNAP_N];             /* full-build generation the slot holds */
    s8 lamp[G19_SNAP_N][G19_NLAMP];  /* lamp state the slot holds (-1 unknown) */
    u64 pend[G19_SNAP_N];            /* room-vertex chunks to re-copy into the slot */
    s8 shown[G19_SNAP_N];            /* the slot draws the generator (collapse + tail) */
    u8 shadow[G19_SNAP_VOFF];        /* last seen live room vertices */
    u32 genNow;                      /* bumped on load / HQ change / fail / edit: full build */
    s32 show;                        /* 1 = generator drawn (collapse + tail), 0 = stock look */
    s32 tailStart, tailLen;          /* converted tail in the live list (commands) */
    s32 chunk;                       /* rolling compare position */
    s32 collapseBad;                 /* stock-block vertices not where expected: stock look until reload */
    u32 written, fullBuilds, refreshes, chunkCopies, lampWrites;   /* byte / event counters (tests, log) */
    struct G19Crane_s *crane;        /* v18: animated stock crane (NULL / not ok = stock crane) */
} G19Snap;

/* host-order generator vertices (BE table -> s16/u16 pairs swapped, colours as is) */
static void g19FillGenVtx(u8 *dst)
{
    s32 i, k;
    for (i = 0; i < G19_NVTX; i++)
    {
        const u8 *src = kG19Vtx + i * 16;
        u8 *d = dst + i * 16;
        for (k = 0; k < 12; k += 2) { u16 h = (u16)((src[k] << 8) | src[k + 1]); g19_memcpy(d + k, &h, 2); }
        g19_memcpy(d + 12, src + 12, 4);
    }
}
static void g19InitSlots(G19Snap *S)
{
    s32 k;
    for (k = 0; k < G19_SNAP_N; k++)
    {
        g19FillGenVtx(S->slot[k] + G19_SNAP_VOFF);
        S->key[k] = 0xffffffffu; S->gen[k] = 0; S->shown[k] = 0; g19_memset(S->lamp[k], -1, sizeof S->lamp[k]); S->pend[k] = 0;
    }
    S->genNow = 1;
}
/* do the live stock-block vertices sit where the generator expects them? */
static s32 g19OldOk(const u8 *vtx)
{
    s32 i;
    for (i = 0; i < G19_NOLD; i++)
    {
        s16 v[3];
        g19_memcpy(v, vtx + kG19Old[i][0] * 16, 6);
        if (v[0] != kG19Old[i][1] || v[1] != kG19Old[i][2] || v[2] != kG19Old[i][3]) return 0;
    }
    return 1;
}
/* collapse the stock-block vertices with index in [lo, hi) onto old vertex 0 */
static void g19Collapse(u8 *room, s32 lo, s32 hi)
{
    s16 c[3] = { kG19Old[0][1], kG19Old[0][2], kG19Old[0][3] };
    s32 i;
    for (i = 0; i < G19_NOLD; i++) if (kG19Old[i][0] >= lo && kG19Old[i][0] < hi) g19_memcpy(room + kG19Old[i][0] * 16, c, 6);
}
static void g19WriteMtx(G19Snap *S, u8 *slot, s32 k, f64 t)
{
    f64 m[4][4];
    g19PartMtxF(k, t, m);
    g19MtxF2L(m, (u32 *)(slot + G19_SNAP_MOFF + k * 64));
    S->written += 64;
}
static void g19WriteLamps(G19Snap *S, s32 slotk, f64 t)
{
    s32 l, i;
    u8 *gv = S->slot[slotk] + G19_SNAP_VOFF;
    for (l = 0; l < G19_NLAMP; l++)
    {
        s32 part = kG19Lamp[l][0], on = g19LampOn(part, t);
        const G19Part *p = &kG19Part[part];
        if (S->lamp[slotk][l] == on) continue;
        for (i = p->v0; i < p->v0 + p->nv; i++)
        {
            if (on) g19_memcpy(gv + i * 16 + 12, kG19Vtx + i * 16 + 12, 3);   /* baked "on" colour */
            else g19_memcpy(gv + i * 16 + 12, &kG19Lamp[l][4], 3);             /* off rgb (motion.py rgb_off) */
        }
        S->lamp[slotk][l] = (s8) on; S->written += p->nv * 3; S->lampWrites++;
    }
}
/* full build of one slot: room vertices, static matrices, tail (or G_ENDDL) */
static void g19FullBuild(G19Snap *S, s32 k, const u8 *vtx, const G19Cmd *list, f64 t)
{
    u8 *slot = S->slot[k];
    s32 p, show;
    if (S->show && !S->collapseBad && !g19OldOk(vtx)) S->collapseBad = 1;   /* fail closed: stock look */
    show = S->show && !S->collapseBad && list != NULL;
    g19_memcpy(slot, vtx, G19_SNAP_VOFF); S->written += G19_SNAP_VOFF;
    if (show) g19Collapse(slot, 0, G19_STOCK_NVTX);
    for (p = 0; p < G19_NPART; p++) g19WriteMtx(S, slot, p, t);
    if (show) { g19_memcpy(slot + G19_SNAP_TOFF, list + S->tailStart, S->tailLen * 8); S->written += S->tailLen * 8; }
    else { u32 *w = (u32 *)(slot + G19_SNAP_TOFF); w[0] = 0xb8000000u; w[1] = 0; S->written += 8; }
    g19_memset(S->lamp[k], -1, sizeof S->lamp[k]);
    g19WriteLamps(S, k, t);
    S->shown[k] = (s8) show; S->gen[k] = S->genNow; S->pend[k] = 0; S->fullBuilds++;
}
/* rolling compare: one chunk of the live room vertices against the shadow;
 * an edited chunk (shot-out light, colour change) is re-copied into every slot
 * when it is next refreshed. Returns 0 if the stock-block vertices moved. */
static s32 g19RollCompare(G19Snap *S, const u8 *vtx)
{
    s32 c = S->chunk, lo = c * G19_CHUNK_BYTES, n = G19_CHUNK_BYTES, k;
    S->chunk = (S->chunk + 1) % G19_CHUNKS;
    if (lo >= G19_SNAP_VOFF) return 1;
    if (lo + n > G19_SNAP_VOFF) n = G19_SNAP_VOFF - lo;
    if (!g19_memcmp(S->shadow + lo, vtx + lo, n)) return 1;
    g19_memcpy(S->shadow + lo, vtx + lo, n);
    for (k = 0; k < G19_SNAP_N; k++) S->pend[k] |= 1ull << c;
    return g19OldOk(vtx);
}
static void g19ApplyPending(G19Snap *S, s32 k)
{
    s32 c;
    for (c = 0; c < G19_CHUNKS && S->pend[k]; c++)
    {
        s32 lo = c * G19_CHUNK_BYTES, n = G19_CHUNK_BYTES;
        if (!(S->pend[k] & (1ull << c))) continue;
        S->pend[k] &= ~(1ull << c);
        if (lo >= G19_SNAP_VOFF) continue;
        if (lo + n > G19_SNAP_VOFF) n = G19_SNAP_VOFF - lo;
        g19_memcpy(S->slot[k] + lo, S->shadow + lo, n); S->written += n; S->chunkCopies++;
        if (S->shown[k]) g19Collapse(S->slot[k], lo / 16, (lo + n) / 16);
    }
}
/* the per-frame refresh of slot k: moving matrices, lamps, edited chunks */
static void g19CraneWrite(struct G19Crane_s *C, u8 *room, f64 t);
static void g19RefreshBody(G19Snap *S, s32 k, const u8 *vtx, const G19Cmd *list, f64 t)
{
    s32 p;
    if (S->gen[k] != S->genNow) { g19FullBuild(S, k, vtx, list, t); S->refreshes++; return; }
    if (!g19RollCompare(S, vtx) && S->shown[k] && !S->collapseBad) { S->collapseBad = 1; S->genNow++; g19FullBuild(S, k, vtx, list, t); S->refreshes++; return; }
    g19ApplyPending(S, k);
    for (p = 0; p < G19_NPART; p++) if (g19Moving(p)) g19WriteMtx(S, S->slot[k], p, t);
    g19WriteLamps(S, k, t);
    S->refreshes++;
}
/* the per-frame refresh of slot k: moving matrices, lamps, edited chunks,
 * v18: then the crane over whatever the slot's room copy holds (only while
 * the slot shows the generator; a stock-look slot keeps the stock crane) */
static void g19Refresh(G19Snap *S, s32 k, const u8 *vtx, const G19Cmd *list, f64 t)
{
    g19RefreshBody(S, k, vtx, list, t);
    if (S->crane && S->shown[k]) g19CraneWrite(S->crane, S->slot[k], t);
}
/* a new room load / list: everything is rebuilt from the live data */
static void g19Invalidate(G19Snap *S, const u8 *vtx)
{
    S->genNow++;
    if (vtx) g19_memcpy(S->shadow, vtx, G19_SNAP_VOFF);
}
/* ------------------------------------------------------------ v18 crane (stock room 19 crane, animated in the snapshot)
 * The stock bridge crane over the generator hall (yellow girder, trolley,
 * cable, hook block, hook) gets a working cycle: the trolley travels along
 * the fixed girder with accelerate / cruise / brake, stops, the hook is
 * lowered and raised again, and the hook block swings on its cable like a
 * damped pendulum driven by the trolley's acceleration. Look only: the
 * stock vertices in the live buffer (bullets, cover, impacts, stan) stay;
 * only the snapshot copy moves, and only in slots that show the generator
 * (HQ on: the tail loads matrices, so the room cache never retains room 19).
 * Found by content at every (re)load, no index table: vertices inside the
 * stock trolley / hook boxes; grey (r==g==b>0) = cable/hook steel, so a
 * shot-out light (colours >>2) does not change the split. Any doubt ->
 * crane stays stock (ok = 0, reason logged). */
#define G19_CRANE_CAP 256            /* capacity only (stock room: logged count), more -> fail closed */
enum { G19C_TROLLEY, G19C_CABLETOP, G19C_HOOK, G19C_CABLEBOT };
/* room-local boxes (room origin -1233,180,-1316): stock trolley incl. the
 * cable anchors, stock hook block + hook + cable below the trolley */
static const f32 kG19CraneTrolleyBox[6] = { 152.0f, 176.0f, 57.5f, 91.0f, -257.0f, -233.0f };
static const f32 kG19CraneHookBox[6] = { 157.0f, 171.0f, -20.0f, 57.5f, -250.0f, -240.0f };
/* zone the moving crane must stay in (= checks.py C2 crane zone, room-local) */
static const f32 kG19CraneZone[6] = { -354.0f, 365.0f, -180.0f, 100.0f, -306.0f, -184.0f };
#define G19C_G 490.0                 /* gravity in BG units/s^2 (1 BG ~ 2 cm: door portal 0..106) */
#define G19C_ZETA 0.06               /* pendulum damping ratio (sway dies out in a few swings) */
#define G19C_HOOK_MIN_Y -55.0        /* lowest hook point, room-local (BG y 125: ~2.5 m, above every head) */
/* working cycle: travel (trolley dx, room-local X), hoist (drop), pause */
enum { G19CS_PAUSE, G19CS_TRAVEL, G19CS_HOIST };
typedef struct { s32 kind; f64 to, dur; } G19CraneSeg;
static const G19CraneSeg kG19CraneProg[] = {
    { G19CS_PAUSE, 0, 4.0 }, { G19CS_TRAVEL, -411.0, 0 }, { G19CS_PAUSE, 0, 2.5 }, { G19CS_HOIST, 42.0, 0 }, { G19CS_PAUSE, 0, 5.0 },
    { G19CS_HOIST, 0.0, 0 }, { G19CS_PAUSE, 0, 2.0 }, { G19CS_TRAVEL, 129.0, 0 }, { G19CS_PAUSE, 0, 2.5 }, { G19CS_HOIST, 30.0, 0 },
    { G19CS_PAUSE, 0, 4.0 }, { G19CS_HOIST, 0.0, 0 }, { G19CS_PAUSE, 0, 2.0 }, { G19CS_TRAVEL, 0.0, 0 }, { G19CS_PAUSE, 0, 3.0 } };
#define G19C_NSEG ((s32)(sizeof kG19CraneProg / sizeof kG19CraneProg[0]))
#define G19C_TRAVEL_V 32.0           /* BG/s (~0.65 m/s), accel 16 BG/s^2 */
#define G19C_TRAVEL_A 16.0
#define G19C_HOIST_V 9.0             /* BG/s (~0.18 m/s), accel 6 BG/s^2 */
#define G19C_HOIST_A 6.0
typedef struct G19Crane_s {
    s32 ok;                          /* 1 = found and checked, 0 = stock crane */
    const char *why;                 /* reason when not ok */
    s32 n, nT, nCT, nH, nCB;
    u16 idx[G19_CRANE_CAP];
    u8 role[G19_CRANE_CAP];
    s16 base[G19_CRANE_CAP][3];
    s16 baseV[G19_CRANE_CAP], topV[G19_CRANE_CAP];
    f64 piv[3], len0, cable0;        /* stock pivot (cable anchors), pivot->hook centre, cable length */
    f64 th, om, tInt;                /* pendulum angle (rad, +X swing), rate, time integrated up to */
    f32 stockBox[2][6];              /* stock trolley / hook AABBs (impacts on them are dropped while the crane moves) */
    u32 writes;
} G19Crane;
static s32 g19InBox(const f32 *b, f64 x, f64 y, f64 z) { return x >= b[0] && x <= b[1] && y >= b[2] && y <= b[3] && z >= b[4] && z <= b[5]; }
static s32 g19CraneFind(G19Crane *C, const u8 *vtx, s32 nvtx)
{
    s32 i, j, nold = 0;
    f64 hy = 0, cby = 0;
    g19_memset(C, 0, sizeof *C);
    for (i = 0; i < 2; i++) { C->stockBox[i][0] = C->stockBox[i][2] = C->stockBox[i][4] = 1e9f; C->stockBox[i][1] = C->stockBox[i][3] = C->stockBox[i][5] = -1e9f; }
    for (i = 0; i < nvtx; i++)
    {
        s16 v[3]; u8 c[3]; s32 grey, role, b;
        g19_memcpy(v, vtx + i * 16, 6); g19_memcpy(c, vtx + i * 16 + 12, 3);
        grey = c[0] == c[1] && c[1] == c[2] && c[0] > 0;
        if (g19InBox(kG19CraneTrolleyBox, v[0], v[1], v[2])) role = grey ? G19C_CABLETOP : G19C_TROLLEY;
        else if (g19InBox(kG19CraneHookBox, v[0], v[1], v[2])) role = grey && v[1] >= 10 ? G19C_CABLEBOT : G19C_HOOK;
        else continue;
        if (C->n >= G19_CRANE_CAP) { C->why = "more crane vertices than the capacity"; return 0; }
        for (j = 0; j < G19_NOLD; j++) if (kG19Old[j][0] == i) nold++;
        C->idx[C->n] = (u16) i; C->role[C->n] = (u8) role;
        g19_memcpy(C->base[C->n], v, 6); g19_memcpy(&C->baseV[C->n], vtx + i * 16 + 10, 2);
        b = role == G19C_TROLLEY || role == G19C_CABLETOP ? 0 : 1;
        if (v[0] < C->stockBox[b][0]) C->stockBox[b][0] = v[0];
        if (v[0] > C->stockBox[b][1]) C->stockBox[b][1] = v[0];
        if (v[1] < C->stockBox[b][2]) C->stockBox[b][2] = v[1];
        if (v[1] > C->stockBox[b][3]) C->stockBox[b][3] = v[1];
        if (v[2] < C->stockBox[b][4]) C->stockBox[b][4] = v[2];
        if (v[2] > C->stockBox[b][5]) C->stockBox[b][5] = v[2];
        if (role == G19C_TROLLEY) C->nT++;
        else if (role == G19C_CABLETOP) { C->nCT++; C->piv[0] += v[0]; C->piv[1] += v[1]; C->piv[2] += v[2]; }
        else if (role == G19C_HOOK) { C->nH++; hy += v[1]; }
        else { C->nCB++; cby += v[1]; }
        C->n++;
    }
    if (nold) { C->why = "crane vertices shared with the hidden stock block"; return 0; }
    if (C->nT < 8 || C->nH < 4 || C->nCT < 2 || C->nCB != C->nCT) { C->why = "crane parts incomplete (trolley / hook / cable pairs)"; return 0; }
    for (i = 0; i < 3; i++) C->piv[i] /= C->nCT;
    hy /= C->nH; cby /= C->nCB;
    C->len0 = C->piv[1] - hy; C->cable0 = C->piv[1] - cby;
    if (C->len0 < 10 || C->cable0 < 10) { C->why = "hook not below the trolley"; return 0; }
    for (i = 0; i < C->n; i++)
    {
        if (C->role[i] == G19C_CABLETOP && C->base[i][1] != (s16) C->piv[1]) { C->why = "cable anchors not level"; return 0; }
        if (C->role[i] != G19C_CABLEBOT) continue;
        for (j = 0; j < C->n; j++)
            if (C->role[j] == G19C_CABLETOP && C->base[j][0] == C->base[i][0] && C->base[j][2] == C->base[i][2]) break;
        if (j >= C->n) { C->why = "cable bottom without its anchor"; return 0; }
        C->topV[i] = C->baseV[j];
    }
    for (i = 0; i < 2; i++) { C->stockBox[i][0] -= 2; C->stockBox[i][1] += 2; C->stockBox[i][2] -= 2; C->stockBox[i][3] += 2; C->stockBox[i][4] -= 2; C->stockBox[i][5] += 2; }
    C->ok = 1;
    return 1;
}
/* trapezoid move of length d (sign kept): position / acceleration at u; total time */
static f64 g19TrapT(f64 d, f64 v, f64 a)
{
    f64 D = d < 0 ? -d : d, ta = v / a;
    if (D <= 0) return 0;
    if (D < v * ta) return 2 * g19_sqrt(D / a);
    return 2 * ta + (D - v * ta) / v;
}
static void g19Trap(f64 d, f64 v, f64 a, f64 u, f64 *pos, f64 *acc)
{
    f64 sg = d < 0 ? -1 : 1, D = d * sg, ta = v / a, T = g19TrapT(d, v, a), p, ac;
    if (D <= 0) { *pos = 0; *acc = 0; return; }
    if (D < v * ta) { ta = T / 2; v = a * ta; }
    if (u <= 0) { p = 0; ac = 0; }
    else if (u >= T) { p = D; ac = 0; }
    else if (u < ta) { p = 0.5 * a * u * u; ac = a; }
    else if (u > T - ta) { f64 r = T - u; p = D - 0.5 * a * r * r; ac = -a; }
    else { p = 0.5 * a * ta * ta + v * (u - ta); ac = 0; }
    *pos = p * sg; *acc = ac * sg;
}
static f64 g19CraneSegDur(s32 k, f64 fromX, f64 fromD)
{
    const G19CraneSeg *s = &kG19CraneProg[k];
    if (s->kind == G19CS_PAUSE) return s->dur;
    if (s->kind == G19CS_TRAVEL) return g19TrapT(s->to - fromX, G19C_TRAVEL_V, G19C_TRAVEL_A);
    return g19TrapT(s->to - fromD, G19C_HOIST_V, G19C_HOIST_A);
}
static f64 g19CraneCycle(void)
{
    f64 x = 0, d = 0, T = 0; s32 k;
    for (k = 0; k < G19C_NSEG; k++)
    {
        T += g19CraneSegDur(k, x, d);
        if (kG19CraneProg[k].kind == G19CS_TRAVEL) x = kG19CraneProg[k].to;
        else if (kG19CraneProg[k].kind == G19CS_HOIST) d = kG19CraneProg[k].to;
    }
    return T;
}
/* trolley dx, hook drop, trolley acceleration and speed at time t (cycle from t = 0 at the stock pose) */
static void g19CraneKin(f64 t, f64 *dx, f64 *drop, f64 *acc, f64 *spd)
{
    f64 x = 0, d = 0, T = g19CraneCycle(), u;
    s32 k;
    *acc = 0; *spd = 0;
    u = t <= 0 ? 0 : g19PyMod(t, T);
    for (k = 0; k < G19C_NSEG; k++)
    {
        const G19CraneSeg *s = &kG19CraneProg[k];
        f64 du = g19CraneSegDur(k, x, d);
        if (u < du)
        {
            f64 p, a, p2, a2;
            if (s->kind == G19CS_TRAVEL)
            {
                g19Trap(s->to - x, G19C_TRAVEL_V, G19C_TRAVEL_A, u, &p, &a); x += p; *acc = a;
                g19Trap(s->to - x + p, G19C_TRAVEL_V, G19C_TRAVEL_A, u + 1e-3, &p2, &a2); *spd = (p2 - p) / 1e-3;
            }
            else if (s->kind == G19CS_HOIST)
            {   /* hoist drive: reported as an equivalent travel speed (motor sound) */
                g19Trap(s->to - d, G19C_HOIST_V, G19C_HOIST_A, u, &p, &a); d += p;
                g19Trap(s->to - d + p, G19C_HOIST_V, G19C_HOIST_A, u + 1e-3, &p2, &a2); *spd = (p2 - p) / 1e-3 * (G19C_TRAVEL_V / G19C_HOIST_V) * 0.8;
            }
            break;
        }
        u -= du;
        if (s->kind == G19CS_TRAVEL) x = s->to;
        else if (s->kind == G19CS_HOIST) d = s->to;
    }
    *dx = x; *drop = d;
    if (*spd < 0) *spd = -*spd;
}
/* advance the pendulum to time t (sim tick; substeps <= 1/240 s; a long gap is not replayed) */
static void g19CraneStep(G19Crane *C, f64 t)
{
    f64 from = C->tInt;
    if (!C->ok) return;
    if (t < from || t - from > 0.5) from = t - (t - from > 0.5 ? 0.5 : 0);   /* reset / huge gap: settle from the last 0.5 s only */
    while (from < t)
    {
        f64 h = t - from, dx, drop, acc, spd, L, w2;
        if (h > 1.0 / 240) h = 1.0 / 240;
        g19CraneKin(from + h * 0.5, &dx, &drop, &acc, &spd);
        L = C->len0 + drop; w2 = G19C_G / L;
        C->om += h * (-w2 * g19_sin(C->th) - acc / L * g19_cos(C->th) - 2.0 * G19C_ZETA * g19_sqrt(w2) * C->om);
        C->th += h * C->om;
        from += h;
    }
    C->tInt = t;
}
/* posed vertex i of the crane at time t (room-local, rounded); V coordinate for cable bottoms */
static void g19CranePose(const G19Crane *C, s32 i, f64 t, s16 out[3], s16 *vOut)
{
    f64 dx, drop, acc, spd;
    g19CraneKin(t, &dx, &drop, &acc, &spd);
    *vOut = C->baseV[i];
    if (C->role[i] == G19C_TROLLEY || C->role[i] == G19C_CABLETOP)
    {
        out[0] = (s16) g19RoundL(C->base[i][0] + dx); out[1] = C->base[i][1]; out[2] = C->base[i][2];
        return;
    }
    {
        f64 rx = C->base[i][0] - C->piv[0], ry = C->base[i][1] - C->piv[1] - drop, c = g19_cos(C->th), s = g19_sin(C->th);
        out[0] = (s16) g19RoundL(C->piv[0] + dx + rx * c - ry * s);
        out[1] = (s16) g19RoundL(C->piv[1] + rx * s + ry * c);
        out[2] = C->base[i][2];
        if (C->role[i] == G19C_CABLEBOT)
        {
            f64 v = C->topV[i] + (C->baseV[i] - C->topV[i]) * ((C->cable0 + drop) / C->cable0);
            if (v > 32767) v = 32767;
            if (v < -32768) v = -32768;
            *vOut = (s16) g19RoundL(v);
        }
    }
}
static void g19CraneWrite(struct G19Crane_s *C, u8 *room, f64 t)
{
    s32 i;
    if (!C->ok) return;
    for (i = 0; i < C->n; i++)
    {
        s16 p[3], v;
        g19CranePose(C, i, t, p, &v);
        g19_memcpy(room + C->idx[i] * 16, p, 6);
        g19_memcpy(room + C->idx[i] * 16 + 10, &v, 2);
    }
    C->writes++;
}
#endif
