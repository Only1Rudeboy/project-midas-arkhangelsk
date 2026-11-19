/* port_gen19.c - Control room 19: the generator set (designer draft for Main).
 *
 * Runtime hook only, ROM and every stock stream unchanged:
 *  - portGen19RoomGdl: when room 19 of Control loads, its decompressed primary
 *    list gets G_DL(seg 14 + G19_SNAP_TOFF) at the live G_ENDDL and the matrix
 *    tail after it (invisible to every BG walker: bullets, cover, impacts see
 *    the stock list). Checked first, fail closed: live vertex count, FNV-1a of
 *    the stock list up to its end, space in the room buffer, snapshots ready.
 *  - portGen19VtxSeg: while a patched room 19 draws, its vertex segment points
 *    at a snapshot slot (port_gen19_core.h). Everything static is written once
 *    per load / HQ change; per frame only the moving parts' matrices, the
 *    lamp colours when they toggle and room-vertex chunks the rolling compare
 *    found edited.
 *  - HQ Mode (portHqModeRegister "control_gen19") switches only the look: off =
 *    stock vertices + an immediate G_ENDDL tail. The sound runs in both modes.
 *  - portGen19Tick: pose clock from the fractional tick delta, bullet impacts on
 *    the hidden stock block dropped, the two positional ROM loops.
 *  - v18 crane (port_gen19_core.h): the stock bridge crane runs a working
 *    cycle in the snapshot (trolley travel, hook lowered / raised, damped
 *    sway), found by content per load, only while the generator look is
 *    shown; its motor is a positional ROM loop (CAMERA_ZOOM_LOOP_SFX pitched
 *    down) while trolley or hoist move. Look and sound only, all difficulties.
 * Separate from port_controlpatch*: room 19 is not touched by control_v*. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/bg.h"
#include "game/lv.h"
#include "game/player.h"
#include "game/explosion.h"
#include "game/bgroomtrans.h"
#include "game/propobj.h"
#include "snd.h"
#include "music.h"
#include "port_gen19.h"
#include "port_gen19_geo.h"
#include "port_gen19_core.h"

extern void *portAllocHigh(u32 size);
extern s32 portRenderAsyncActive(void);
extern u32 portRenderSubmitCount(void);
extern s32 portHqMode(void);
extern s32 portHqModeRegister(const char *name, s32 level, const char *what, void (*apply)(s32 on));
extern void portRoomCacheRoomFreed(s32 room);
extern s32 sub_GAME_7F053894(coord3d *pos, f32 low, f32 high);   /* propobj.c: distance volume */
extern f32 get_room_data_float2(void);

static G19Snap s_g19;
static G19Crane s_g19crane;   /* v18 */
static s32 s_g19craneLogged;
static struct {
    s32 alloc;            /* -1 no memory (never patch), 0 not tried, 1 ring ready */
    s32 registered;
    s32 patched;          /* the live room 19 list carries our tail */
    const void *list;     /* ... this list (ptr_expanded_mapping_info after the load) */
    s32 listSize;
    const void *vtx;      /* live vertex buffer the snapshot was built from */
    s32 tailOk;           /* -1 unchecked for this list, 0 bad (stock look), 1 ok */
    s32 hq;               /* last HQ value the look was built for */
    s32 stockSeen;        /* room 19 matched the stock FNV this stage (sound + impacts) */
    s32 prevPatched;      /* the last load of room 19 this stage was patched (reload size rule) */
    s32 originOk;         /* getRoomPositionByIndex(19) == kG19Origin */
    f64 t;                /* pose clock, seconds (only advances while the game runs) */
    f64 syncT;            /* single-snapshot mode: pose the slot holds */
    s32 stage;
    s32 logged, failLogged;
    u32 frames;
} s_g19rt;

static s32 g19Level(void) { return lvlGetCurrentStageToLoad() == LEVELID_CONTROL; }
static void g19Apply(s32 on)
{
    (void) on;
    if (!s_g19rt.patched) return;
    s_g19.genNow++;                       /* each slot is rebuilt with the new look at its next refresh */
    portRoomCacheRoomFreed(G19_ROOM);
    printf("control_gen19: HQ %s: room 19 shows the %s\n", on ? "on" : "off", on ? "new generator" : "stock machine");
}
static void g19Register(void)
{
    if (s_g19rt.registered) return;
    s_g19rt.registered = 1;
    portHqModeRegister("control_gen19", LEVELID_CONTROL, "Control room 19: new generator set (model, fans, flywheel; look only)", g19Apply);
}
static s32 g19Alloc(void)
{
    s32 k;
    if (s_g19rt.alloc) return s_g19rt.alloc > 0;
    for (k = 0; k < G19_SNAP_N; k++)
    {
        /* portAllocHigh: the renderer dereferences these (port_hostptr.h); kept for the process */
        s_g19.slot[k] = (u8 *) portAllocHigh(G19_SNAP_BYTES);
        if (!s_g19.slot[k]) { s_g19rt.alloc = -1; printf("control_gen19: no memory for the room 19 snapshots (%d bytes); stock machine\n", G19_SNAP_BYTES); return 0; }
    }
    g19InitSlots(&s_g19);
    s_g19rt.alloc = 1;
    printf("control_gen19: room 19 snapshots ready (%d x %d bytes, %d generator triangles)\n", G19_SNAP_N, G19_SNAP_BYTES, G19_TAIL_TRIS);
    return 1;
}
void portGen19LevelReset(void)
{
    s_g19rt.patched = 0; s_g19rt.list = NULL; s_g19rt.vtx = NULL; s_g19rt.tailOk = -1;
    s_g19rt.stockSeen = 0; s_g19rt.prevPatched = 0; s_g19rt.originOk = 0; s_g19rt.t = 0.0; s_g19rt.logged = 0; s_g19rt.failLogged = 0;
    s_g19rt.stage = lvlGetCurrentStageToLoad();
    s_g19.collapseBad = 0; s_g19.genNow++;
    s_g19.crane = NULL; s_g19crane.ok = 0; s_g19crane.th = s_g19crane.om = s_g19crane.tInt = 0; s_g19craneLogged = 0;
}
static void g19StageCheck(void)
{
    if (s_g19rt.stage != lvlGetCurrentStageToLoad()) portGen19LevelReset();
}

s32 portGen19RoomGdl(s32 roomnum, u8 *dst, s32 allocsize, s32 expanded)
{
    const char *why = NULL;
    s32 out, reload;
    if (roomnum != G19_ROOM || expanded <= 0) return expanded;
    g19StageCheck();
    if (!g19Level()) return expanded;
    g19Register();
    s_g19rt.patched = 0; s_g19rt.list = NULL; s_g19rt.tailOk = -1;
    {   /* the stock room (sound + impacts do not depend on the look or on memory) */
        s32 i;
        for (i = 0; i + 8 <= expanded; i += 8) if (dst[i] == 0xb8) break;
        if (i + 8 <= expanded && g19Fnv(dst, i + 8) == G19_STOCK_DL_FNV) s_g19rt.stockSeen = 1;
    }
    if (!g19Alloc()) return expanded;
    reload = g_BgRoomInfo[G19_ROOM].cur_room_totalsize > 0;
    if (reload && !s_g19rt.prevPatched)
    {   /* the cached room size is the stock one: never grow the list on a reload */
        printf("control_gen19: room 19 gdl: first load this stage was stock - stock machine\n");
        return expanded;
    }
    out = g19PatchDl(dst, allocsize, expanded, g_BgRoomInfo[G19_ROOM].usize_point_index_binary, reload, &why);
    s_g19rt.prevPatched = out >= 0;
    if (out < 0)
    {
        printf("control_gen19: room 19 gdl: %s - stock machine\n", why);
        return expanded;
    }
    s_g19rt.patched = 1; s_g19rt.list = dst; s_g19rt.vtx = NULL;
    s_g19.collapseBad = 0;
    {
        struct coord3d *rp = getRoomPositionByIndex(G19_ROOM);
        s_g19rt.originOk = rp && rp->x == kG19Origin[0] && rp->y == kG19Origin[1] && rp->z == kG19Origin[2];
    }
    printf("control_gen19: room 19 gdl: +%d tris matrix tail after the end (list %d -> %d bytes, alloc %d)\n",
           G19_TAIL_TRIS, expanded, out, allocsize);
    return out;
}

/* the live list and vertices of room 19, only if they are the ones we patched */
static s32 g19Live(const u8 **vtx, const G19Cmd **list, s32 *n)
{
    s_room_info *ri = &g_BgRoomInfo[G19_ROOM];
    if (!s_g19rt.patched || ri->ptr_expanded_mapping_info != s_g19rt.list || !ri->vertices) return 0;
    if (ri->usize_point_index_binary != G19_STOCK_NVTX * 16) return 0;
    *vtx = (const u8 *) ri->vertices; *list = (const G19Cmd *) ri->ptr_expanded_mapping_info; *n = ri->usize_primary_DL_binary / 8;
    return 1;
}

void *portGen19VtxSeg(s32 room, void *vtx)
{
    const u8 *lv; const G19Cmd *list; s32 n, k, hq, show;
    u32 fr;
    if (room != G19_ROOM || !vtx || s_g19rt.alloc != 1 || !g19Level()) return vtx;
    if (!g19Live(&lv, &list, &n) || lv != (const u8 *) vtx) return vtx;   /* not our list: stock (no G_DL into the snapshot) */
    if (s_g19rt.tailOk < 0 || s_g19rt.vtx != lv || s_g19rt.listSize != n)
    {   /* first draw after a (re)load: find the converted tail, rebuild everything */
        const char *why = NULL;
        s32 st = 0, len = 0;
        s_g19rt.tailOk = g19TailFind(list, n, &st, &len, &why);
        s_g19.tailStart = st; s_g19.tailLen = len;
        if (!s_g19rt.tailOk) printf("control_gen19: room 19 tail not found or not ours (%s); stock machine\n", why);
        s_g19rt.vtx = lv; s_g19rt.listSize = n;
        g19Invalidate(&s_g19, lv);
        {   /* v18 crane: found by content in the freshly loaded stock vertices */
            f64 th = s_g19crane.th, om = s_g19crane.om, ti = s_g19crane.tInt;
            s_g19.crane = NULL;
            if (g19CraneFind(&s_g19crane, lv, G19_STOCK_NVTX))
            {
                s_g19crane.th = th; s_g19crane.om = om; s_g19crane.tInt = ti;
                s_g19.crane = (struct G19Crane_s *) &s_g19crane;
                if (!s_g19craneLogged) printf("control_gen19: crane found (%d vertices: trolley %d, hook %d, cable %d+%d; cycle %.1f s)\n",
                                              s_g19crane.n, s_g19crane.nT, s_g19crane.nH, s_g19crane.nCT, s_g19crane.nCB, g19CraneCycle());
            }
            else if (!s_g19craneLogged) printf("control_gen19: crane stays stock (%s)\n", s_g19crane.why);
            s_g19craneLogged = 1;
        }
    }
    hq = portHqMode() != 0;
    show = hq && s_g19rt.tailOk == 1;
    if (show != s_g19.show || hq != s_g19rt.hq) { s_g19.show = show; s_g19rt.hq = hq; s_g19.genNow++; }
    if (portRenderAsyncActive())
    {
        fr = portRenderSubmitCount();
        k = (s32)(fr % G19_SNAP_N);
        if (s_g19.key[k] != fr) { g19Refresh(&s_g19, k, lv, show ? list : NULL, s_g19rt.t); s_g19.key[k] = fr; }
    }
    else
    {
        /* one slot, rewritten for every frame (no frame in flight); the
         * opaque and the translucent pass of the same frame share it */
        k = 0;
        if (s_g19.gen[0] != s_g19.genNow || s_g19rt.syncT != s_g19rt.t || s_g19.key[0] != 0xfffffffeu)
            g19Refresh(&s_g19, 0, lv, show ? list : NULL, s_g19rt.t);
        s_g19.key[0] = 0xfffffffeu; s_g19rt.syncT = s_g19rt.t;
    }
    s_g19rt.frames++;
    if (!s_g19rt.logged)
    {
        s_g19rt.logged = 1;
        printf("control_gen19: room 19 draws the %s (%s)\n", s_g19.shown[k] ? "new generator" : "stock machine",
               portRenderAsyncActive() ? "render thread: snapshot ring" : "single snapshot");
    }
    if (s_g19.collapseBad && !s_g19rt.failLogged) { s_g19rt.failLogged = 1; printf("control_gen19: room 19 stock-block vertices not as expected; stock machine until reload\n"); }
    return s_g19.slot[k];
}

void portGen19RoomEdited(s32 room)
{
    const u8 *lv; const G19Cmd *list; s32 n;
    if (room != G19_ROOM || s_g19rt.alloc != 1 || !g19Live(&lv, &list, &n)) return;
    g19_memcpy(s_g19.shadow, lv, G19_SNAP_VOFF);
    { s32 k; for (k = 0; k < G19_SNAP_N; k++) s_g19.pend[k] = ~0ull; }
}

/* ------------------------------------------------------------ impacts on the hidden stock block */
static s32 g19ClearImpacts(void)
{
    struct coord3d *rp;
    s32 i, k, b, n = 0;
    if (!g_BulletImpactBuffer || !s_g19rt.originOk || !(rp = getRoomPositionByIndex(G19_ROOM))) return 0;
    for (i = 0; i < BULLET_IMPACT_BUFFER_LEN; i++)
    {
        struct BulletImpact *bi = &g_BulletImpactBuffer[i];
        if (bi->room != G19_ROOM || bi->prop) continue;
        for (k = 0; k < 4; k++)
        {   /* impact vertices are relative to the room position (= room-local boxes) */
            f32 x = bi->vertex_list[k].v.ob[0], y = bi->vertex_list[k].v.ob[1], z = bi->vertex_list[k].v.ob[2];
            for (b = 0; b < G19_NOLDBOX; b++)
            {
                const f32 *bx = kG19OldBox[b];
                if (x >= bx[0] && x <= bx[1] && y >= bx[2] && y <= bx[3] && z >= bx[4] && z <= bx[5]) break;
            }
            if (b < G19_NOLDBOX) break;
            if (s_g19.crane && s_g19crane.ok && (g19InBox(s_g19crane.stockBox[0], x, y, z) || g19InBox(s_g19crane.stockBox[1], x, y, z))) break;   /* v18: crane moved away */
        }
        if (k < 4) { bi->room = -1; n++; }
    }
    return n;
}

/* ------------------------------------------------------------ sound: two held ROM loops, both HQ modes */
static struct { ALSoundState *st[G19_NSND]; s32 bank, on[G19_NSND], post, lastTry[G19_NSND], ticks; } s_g19snd;
static void g19MotorTick(const char *why);
static s32 g19SndBankOk(const char **why)
{
    struct ALBankAlt_s *b = (struct ALBankAlt_s *) g_musicSfxBufferPtr;
    ALInstrument *in;
    s32 k;
    if (!b || b->instCount < 1 || !b->instArray[0]) { *why = "no sfx bank"; return 0; }
    in = (ALInstrument *) b->instArray[0];
    for (k = 0; k < G19_NSND; k++)
    {
        ALSound *sd;
        if (in->soundCount <= kG19Snd[k].id) { *why = "sfx bank too small"; return 0; }   /* v18 review: soundArray[id] needs id < count (was <) */
        sd = b->instArray[0]->soundArray[kG19Snd[k].id];
        if (!sd || !sd->envelope || !sd->keyMap || !sd->wavetable || sd->wavetable->len <= 0) { *why = "sound entry missing"; return 0; }
        if (sd->envelope->decayTime != -1) { *why = "not a held loop (not the stock bank)"; return 0; }
    }
    return 1;
}
static void g19SndStop(s32 k, const char *why)
{
    if (s_g19snd.st[k] && sndGetPlayingState(s_g19snd.st[k]) != AL_STOPPED) sndDeactivate(s_g19snd.st[k]);
    s_g19snd.st[k] = NULL; s_g19snd.lastTry[k] = 0;
    if (s_g19snd.on[k]) { s_g19snd.on[k] = 0; if (why) printf("control_gen19: sound %d off (%s)\n", kG19Snd[k].id, why); }
}
static void g19SndPost(s32 k)
{
    f32 s = get_room_data_float2();
    coord3d pos;
    s32 vol;
    pos.x = kG19Snd[k].pos[0] * s; pos.y = kG19Snd[k].pos[1] * s; pos.z = kG19Snd[k].pos[2] * s;
    vol = (s32)(sub_GAME_7F053894(&pos, kG19Snd[k].nearr * s, kG19Snd[k].farr * s) * kG19Snd[k].gain);   /* near/far authored in BG units */
    if (vol < 0) vol = 0;
    sndCreatePostEvent(s_g19snd.st[k], AL_SNDP_VOL_EVT, vol);
    portSndApplyPan(s_g19snd.st[k], &pos);
}
static void g19SndStart(s32 k)
{
    if (s_g19snd.lastTry[k] && s_g19snd.ticks - s_g19snd.lastTry[k] < 15) return;   /* engine ended it early: retry at most every 15 ticks */
    s_g19snd.lastTry[k] = s_g19snd.ticks ? s_g19snd.ticks : 1;
    s_g19snd.st[k] = NULL;
    sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, kG19Snd[k].id, (ALSoundState *) &s_g19snd.st[k]);
    if (!s_g19snd.st[k]) return;
    g19SndPost(k);
    if (kG19Snd[k].pitch != 1.0f)
    {
        union { f32 f; s32 i; } u;
        u.f = kG19Snd[k].pitch;
        sndCreatePostEvent(s_g19snd.st[k], AL_SNDP_PITCH_EVT, u.i);   /* the slot AL_SNDP_PITCH_EVT reads as f32 (as control_v12) */
    }
    if (!s_g19snd.on[k]) { s_g19snd.on[k] = 1; printf("control_gen19: sound: %d on (gain %.2f, pitch %.2f, near/far %.0f/%.0f)\n", kG19Snd[k].id, kG19Snd[k].gain, kG19Snd[k].pitch, kG19Snd[k].nearr, kG19Snd[k].farr); }
}
static void g19SndTick(void)
{
    PropRecord *bp = g_CurrentPlayer ? g_CurrentPlayer->prop : NULL;
    const char *why = NULL;
    s32 k, br;
    if (!g19Level()) why = "left Control";
    else if (!s_g19rt.stockSeen) why = "room 19 not the stock one";
    else if (!bp) why = "no player";
    else if (g_CurrentPlayer->bonddead) why = "Bond dead";
    else if (lvlGetControlsLockedFlag()) why = "controls locked";
    else if (g_CurrentPlayer->watch_animation_state != WATCH_ANIMATION_0x0) why = "paused";
    else if ((br = bp->stan ? (s32) bp->stan->room : -1) != G19_ROOM && br != 14 && br != 18 && br != 76) why = "Bond away from room 19";
    g19MotorTick(why);   /* v18 crane motor: same player / room conditions, own bank check */
    if (!why && s_g19snd.bank == 0)
    {
        const char *bw = "?";
        s_g19snd.bank = g19SndBankOk(&bw) ? 1 : -1;
        if (s_g19snd.bank < 0) printf("control_gen19: sound off for this stage (%s)\n", bw);
    }
    if (!why && s_g19snd.bank < 0) why = "sfx bank";
    if (why) { for (k = 0; k < G19_NSND; k++) g19SndStop(k, why); return; }
    if (g_ClockTimer <= 0) return;
    s_g19snd.ticks += g_ClockTimer;
    for (k = 0; k < G19_NSND; k++)
    {
        if (!s_g19snd.st[k] || sndGetPlayingState(s_g19snd.st[k]) == AL_STOPPED) g19SndStart(k);
        else if ((s_g19snd.post % 2) == 0) g19SndPost(k);
    }
    s_g19snd.post++;
}

/* ------------------------------------------------------------ v18 crane motor (positional ROM loop) */
#define G19C_MOTOR_SFX CAMERA_ZOOM_LOOP_SFX
#define G19C_MOTOR_GAIN 0.38f
#define G19C_MOTOR_P0 0.42f          /* pitch at creep / at full speed: a heavy drive, lower than the v12 lift motor */
#define G19C_MOTOR_P1 0.62f
static struct { ALSoundState *st; s32 bank, on, lastTry, ticks; f32 pitch; } s_g19mot;
static s32 g19MotorBankOk(void)
{
    struct ALBankAlt_s *b = (struct ALBankAlt_s *) g_musicSfxBufferPtr;
    ALSound *sd;
    if (!b || b->instCount < 1 || !b->instArray[0] || ((ALInstrument *) b->instArray[0])->soundCount <= G19C_MOTOR_SFX) return 0;   /* soundArray[id]: needs id < count */
    sd = b->instArray[0]->soundArray[G19C_MOTOR_SFX];
    return sd && sd->envelope && sd->keyMap && sd->wavetable && sd->wavetable->len > 0 && sd->envelope->decayTime == -1;
}
static void g19MotorStop(const char *why)
{
    if (s_g19mot.st && sndGetPlayingState(s_g19mot.st) != AL_STOPPED) sndDeactivate(s_g19mot.st);
    s_g19mot.st = NULL;
    if (s_g19mot.on) { s_g19mot.on = 0; if (why) printf("control_gen19: crane motor off (%s)\n", why); }
}
static void g19MotorTick(const char *why)
{
    f64 dx, drop, acc, spd;
    f32 sp, gain, s = get_room_data_float2(), p;
    coord3d pos;
    s32 vol;
    if (!why && !(s_g19.crane && s_g19crane.ok && s_g19.show && !s_g19.collapseBad)) why = "crane stock";
    if (why) { g19MotorStop(why); return; }
    if (s_g19mot.bank == 0) { s_g19mot.bank = g19MotorBankOk() ? 1 : -1; if (s_g19mot.bank < 0) printf("control_gen19: crane motor off for this stage (sfx bank)\n"); }
    if (s_g19mot.bank < 0) return;
    g19CraneKin(s_g19rt.t, &dx, &drop, &acc, &spd);
    sp = (f32)(spd / G19C_TRAVEL_V);
    if (sp > 1) sp = 1;
    if (sp < 0.03f) { g19MotorStop(NULL); return; }
    s_g19mot.ticks += g_ClockTimer > 0 ? g_ClockTimer : 0;
    pos.x = (kG19Origin[0] + (f32)(s_g19crane.piv[0] + dx)) * s; pos.y = (kG19Origin[1] + (f32) s_g19crane.piv[1]) * s; pos.z = (kG19Origin[2] + (f32) s_g19crane.piv[2]) * s;
    if (!s_g19mot.st || sndGetPlayingState(s_g19mot.st) == AL_STOPPED)
    {
        if (s_g19mot.lastTry && s_g19mot.ticks - s_g19mot.lastTry < 15) return;
        s_g19mot.lastTry = s_g19mot.ticks ? s_g19mot.ticks : 1;
        s_g19mot.st = NULL; s_g19mot.pitch = -1;
        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, G19C_MOTOR_SFX, (ALSoundState *) &s_g19mot.st);
        if (!s_g19mot.st) return;
        if (!s_g19mot.on) { s_g19mot.on = 1; printf("control_gen19: crane motor on (CAMERA_ZOOM_LOOP_SFX, gain %.2f)\n", G19C_MOTOR_GAIN); }
    }
    gain = G19C_MOTOR_GAIN * (0.35f + 0.65f * sp);
    vol = (s32)(sub_GAME_7F053894(&pos, 200.0f * s, 1100.0f * s) * gain);
    if (vol < 0) vol = 0;
    sndCreatePostEvent(s_g19mot.st, AL_SNDP_VOL_EVT, vol);
    portSndApplyPan(s_g19mot.st, &pos);
    p = G19C_MOTOR_P0 + (G19C_MOTOR_P1 - G19C_MOTOR_P0) * sp;
    if (s_g19mot.pitch < 0 || p - s_g19mot.pitch > 0.01f || s_g19mot.pitch - p > 0.01f)
    {
        union { f32 f; s32 i; } u;
        u.f = p; s_g19mot.pitch = p;
        sndCreatePostEvent(s_g19mot.st, AL_SNDP_PITCH_EVT, u.i);   /* the slot reads as f32 (as control_v12) */
    }
}

void portGen19Tick(void)
{
    f32 dt;
    g19StageCheck();
    if (!g19Level()) { if (s_g19snd.on[0] || s_g19snd.on[1]) { g19SndStop(0, "left Control"); g19SndStop(1, "left Control"); } s_g19snd.bank = 0; g19MotorStop("left Control"); s_g19mot.bank = 0; return; }
    g19Register();
    dt = g_GlobalTimerDelta / 60.0f;   /* fractional ticks; 0 while paused */
    if (dt > 0) s_g19rt.t += (f64) dt;
    if (s_g19.crane) g19CraneStep(&s_g19crane, s_g19rt.t);   /* v18: pendulum follows the trolley */
    if (s_g19rt.patched && s_g19.show && !s_g19.collapseBad) g19ClearImpacts();
    g19SndTick();
}
