/* Arkhangelsk v0.2.6: dynamic music. One-way Dam -> Facility -> Facility X -> Runway.
 * Newly composed 8-bar bridges are runtime-loaded .bin sequences (raw ALCSeq) into
 * Track 3; stock themes stay in-engine playback only. No ROM extract, no ROM write.
 * Switches are quantized to the next bar downbeat (division 384, 4/4 = 1536 ticks).
 */
#include <stdio.h>
#include <string.h>
#include <ultra64.h>
extern void *memset(void *, int, size_t);
#include "bondconstants.h"
#include "bondtypes.h"
#include "music.h"
#include "game/mp_music.h"
#include "port_ark_geo.h"
#include <string.h>

#ifndef ARK
#define ARK "ge: ark"
#endif

extern FILE *portRootFopen(const char *name, const char *mode);
extern s32 portArkLive(void);
extern s32 musicTrack1GetTicks(void);
extern s32 musicTrack3PlayRaw(const u8 *data, s32 len, s32 volTrack);
extern void musicTrack1PlayFromBar(s32 track, s32 bar);
extern s32 alarm_timer;
extern s32 portArkGasReleased(void);
extern s32 portArkSceneAlecCaught(void);
extern s32 portArkHatchOpen(void);

#define DM_BAR_TICKS 1536
#define DM_MAX_BIN   4000

enum { DM_DAM = 0, DM_FAC = 1, DM_FACX = 2, DM_RUN = 3 };
enum { DM_IDLE = 0, DM_WAIT = 1, DM_BRIDGE = 2, DM_BEATWAIT = 3, DM_BEAT = 4, DM_BEATOUT = 5, DM_RUNXOUT = 6 };
extern MISSION_STATE_ID get_mission_state(void);
extern s32 portArkMusicBondDead(void);
extern void portArkRtMusicResume(void);
#define DM_BEAT_FILE "ark_wait_loop.bin"
#define DM_BEAT_LOOP 6144   /* 4 bars at 135 BPM, 7.11 s, loop 0..6144 */
extern s32 portArkFacendMusicHold(void);
extern s32 portArkFacendMusicCue(void);
static s32 s_leaveRun;   /* door 57/58 crossed while the beat holds the score */
extern s32 portArkFacendHostage(void);
extern s32 musicTrack3GetTicks(void);

static const char *kPhaseName[] = { "Dam", "Facility", "Facility X", "Runway" };

/* Dam bar 0..84 -> variant (0 direct, 1-7 from_A/B/C/D/Eb/Fs/G). */
static const u8 kDamVar[85] = {
    0, 0, 0, 3, 3, 0, 0, 2, 0, 4, 0, 2, 0, 4, 0, 2,
    0, 4, 0, 2, 0, 4, 3, 4, 3, 4, 0, 4, 0, 4, 3, 4,
    3, 4, 0, 4, 0, 4, 0, 4, 0, 4, 2, 1, 7, 6, 6, 0,
    7, 6, 0, 7, 2, 4, 0, 4, 0, 4, 2, 1, 7, 6, 6, 0,
    7, 6, 3, 4, 3, 4, 0, 4, 0, 4, 3, 4, 3, 4, 2, 3,
    4, 5, 0, 2, 2
};
static const char *kDamVarName[] = {
    "direct", "from_A", "from_B", "from_C", "from_D", "from_Eb", "from_Fs", "from_G"
};
static const char *kDamFile[] = {
    "bridge_dam_to_facility_v3.bin",
    "bridge_v3_from_A.bin",
    "bridge_v3_from_B.bin",
    "bridge_v3_from_C.bin",
    "bridge_v3_from_D.bin",
    "bridge_v3_from_Eb.bin",
    "bridge_v3_from_Fs.bin",
    "bridge_v3_from_G.bin"
};

/* Facility X bar 0..25 -> 0 direct, 1 from_Eb, 2 from_F. */
static const u8 kXVar[26] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 1, 2, 1, 1, 1, 2, 0, 0
};
static const char *kXFile[] = {
    "bridge_facilityx_to_runway.bin",
    "bridge_facilityx_to_runway_from_Eb.bin",
    "bridge_facilityx_to_runway_from_F.bin"
};

static struct {
    s32 phase;       /* current settled theme */
    s32 st;          /* idle / wait downbeat / playing bridge */
    s32 pending;     /* target phase of the current transition */
    s32 var;         /* chosen variant */
    s32 startBar;    /* last completed source bar */
    s32 nextBarTicks;
    s32 waitLeft;    /* game-tick fallback if seq ticks do not advance (dummy audio) */
    s32 bridgeLeft;  /* game ticks remaining in the bridge */
    s32 vol;         /* reference volume at trigger */
    s32 volSticky;   /* last healthy Track-1 volume, used if a fade left it at ~0 */
    s32 armedFac, armedX, armedRun;
    s32 queued;      /* next target after the current transition finishes */
    u8  bin[DM_MAX_BIN];
    s32 binLen;
    const char *file;
    s32 noBins;      /* a bridge .bin is missing: the old Track1/Track2 crossfade may run */
    s32 dropTick;    /* v0.2.8: game tick (since reset) at which the Dam -> Facility trigger fired */
    s32 tick;
    s32 beatLoops, beatLast, beatT, beatNext, beatTried, beatXT, beatStartT;   /* v0.3.3c finale beat */
    /* 5.2 (GM-14) transition polish */
    s32 frozen;      /* death / abort (mission state 0 or Bond dead): no cue may start until the level reloads */
    s32 paused;      /* watch pause (mission state 3): Track 3 faded with the stock watch fade, the machine holds */
    s32 pauseSt, pauseVol3, pauseT3;
    s32 bridgeT3Start, bridgeGameT;   /* Track-3 ticks / game ticks of the running bridge (pause resync) */
    s32 bridgeLastT3, bridgeStillT, bridgeStillF;   /* bridge sequence end detection */
    s32 runX;        /* Runway X started (stock escape slot) - once per life */
    s32 nBeat, nFacX, nRun, nRunX, nBridge, nBlocked, nPause, nResume;   /* cue counters per life (arkcheck) */
} DM;
extern s32 g_musicXTrack1CurrentTrackNum, g_musicXTrack2CurrentTrackNum, g_musicXTrack3CurrentTrackNum;
extern ALCSPlayer *g_musicXTrack3SeqPlayer;
static s32 s_gen;    /* bumped on every reset (level load / restart / unload): arkcheck sees the clean reset */

/* 5.2: never cut an audible music player - release it with a short stock fade (the fade stops the cseq player at
 * volume 0, musicFadeTick); a silent or idle player is stopped at once. The stock fade state is cleared first so a
 * fade that is already running (e.g. the Dam wind bed) does not swallow the new, shorter one. */
static void t3Release(f32 sec)
{
    if (g_musicXTrack3CurrentTrackNum && musicTrack3GetVolume() > 0) { g_musicXTrack3Fade = MUSIC_FADESTATE_UNSET; musicTrack3FadeOut(sec); }
    else musicTrack3Stop();
}
static void t2Release(f32 sec)
{
    if (g_musicXTrack2CurrentTrackNum && musicTrack2GetVolume() > 0) { g_musicXTrack2Fade = MUSIC_FADESTATE_UNSET; musicTrack2FadeOut(sec); }
    else musicTrack2Stop();
}
static s32 freezeCheck(void);

static s32 loadBin(const char *name, u8 *dst, s32 cap)
{
    FILE *f = portRootFopen(name, "rb");
    s32 n;
    if (!f) {
        printf(ARK ": music: missing %s (install it next to the exe)\n", name);
        DM.noBins = 1;
        return -1;
    }
    n = (s32)fread(dst, 1, cap, f);
    fclose(f);
    if (n < 16) {
        printf(ARK ": music: %s is too short (%d)\n", name, n);
        return -1;
    }
    return n;
}

static s32 damBarFromTicks(s32 ticks)
{
    s32 bar;
    if (ticks < 0) ticks = 0;
    bar = ticks / DM_BAR_TICKS;
    if (bar >= 85) bar = 14 + (bar - 14) % 71;   /* loop 14-84 */
    if (bar < 0) bar = 0;
    if (bar > 84) bar = 84;
    return bar;
}

static s32 xBarFromTicks(s32 ticks)
{
    s32 bar;
    if (ticks < 0) ticks = 0;
    bar = ticks / DM_BAR_TICKS;
    if (bar >= 26) bar = bar % 26;
    return bar;
}

static s32 facBarFromTicks(s32 ticks)
{
    s32 bar;
    if (ticks < 0) ticks = 0;
    bar = ticks / DM_BAR_TICKS;
    if (bar >= 60) bar = bar % 60;
    return bar;
}

static s32 nextBarTicks(s32 ticks)
{
    s32 t = ticks + 1;
    s32 n = ((t + DM_BAR_TICKS - 1) / DM_BAR_TICKS) * DM_BAR_TICKS;
    if (n <= ticks) n = ticks + DM_BAR_TICKS;
    return n;
}

/* Rough musical length in game ticks (60 Hz), plus a small tail so the last
 * downbeat is reached before we hand off. */
static s32 bridgeDuration(s32 fromPh, s32 var)
{
    if (fromPh == DM_DAM) return (s32)((var == 0 ? 15.11f : 16.82f) * 60.0f) + 8;
    if (fromPh == DM_FAC) return (s32)(14.87f * 60.0f) + 8;
    return (s32)((var == 0 ? 14.93f : 16.70f) * 60.0f) + 8;
}

static s32 s_stockX;
static void request(s32 target, const char *why)
{
    s32 ticks, bar, var, n;
    const char *file;
    if (!portArkLive() || target <= DM.phase || target > DM_RUN) return;
    if (DM.frozen) { printf(ARK ": music: %s ignored (%s): death / abort - the score is frozen until the reload\n", kPhaseName[target], why); return; }
    if (target == DM_FACX && portArkFacendMusicHold() && !portArkFacendHostage() && !s_leaveRun) {
        printf(ARK ": music: Facility X held (%s): the finale plays the beat until Ourumov takes Alec hostage\n", why);
        return;
    }
    /* Door 57/58 is visited mid-Facility in the official route, before the tanks.
     * Runway music only starts once we are already on Facility X. */
    if (target == DM_RUN && DM.phase != DM_FACX && DM.pending != DM_FACX)
        return;
    if (DM.st != DM_IDLE) {
        if (target > DM.pending && (DM.queued == 0 || target < DM.queued)) {
            DM.queued = target;
            printf(ARK ": music: queue %s after the current %s transition (%s)\n",
                   kPhaseName[target], kPhaseName[DM.pending], why);
        }
        return;
    }
    ticks = musicTrack1GetTicks();
    if (DM.phase == DM_DAM) {
        bar = damBarFromTicks(ticks);
        var = kDamVar[bar];
        file = kDamFile[var];
    } else if (DM.phase == DM_FAC) {
        bar = facBarFromTicks(ticks);
        var = 0;
        file = "bridge_facility_to_x.bin";
    } else {
        bar = xBarFromTicks(ticks);
        var = kXVar[bar];
        file = kXFile[var];
    }
    n = loadBin(file, DM.bin, DM_MAX_BIN);
    if (n < 0) {
        /* No bridge file. Still take the phase: otherwise a later Facility
         * stock X trigger is thrown away as "still on the Dam, no Dam X". */
        printf(ARK ": music: %s -> %s skipped (missing %s), phase is now %s (%s)\n",
               kPhaseName[DM.phase], kPhaseName[target], file, kPhaseName[target], why);
        DM.phase = target;
        DM.pending = target;
        DM.st = DM_IDLE;
        DM.noBins = 1;
        if (DM.queued > DM.phase) {
            s32 q = DM.queued;
            DM.queued = 0;
            request(q, "queued after a missing bridge");
        }
        return;
    }
    DM.binLen = n;
    DM.file = file;
    DM.var = var;
    DM.startBar = bar;
    DM.pending = target;
    DM.nextBarTicks = nextBarTicks(ticks);
    {
        f32 bpm = (DM.phase == DM_DAM) ? 140.0f : (DM.phase == DM_FAC) ? 120.0f : 135.0f;
        s32 remain = DM.nextBarTicks - ticks;
        if (remain < 1) remain = DM_BAR_TICKS;
        DM.waitLeft = (s32)((f32)remain * 60.0f * 60.0f / (384.0f * bpm) + 0.5f);
        if (DM.waitLeft < 1) DM.waitLeft = 1;
    }
    {
        s32 cur = (s32)musicTrack1GetVolume();
        if (cur > 1000) DM.volSticky = cur;
        if (DM.volSticky > 1000 && cur < DM.volSticky / 4) DM.vol = DM.volSticky;
        else DM.vol = (cur > 0) ? cur : (DM.volSticky > 0 ? DM.volSticky : 22936);
    }
    DM.st = DM_WAIT;
    printf(ARK ": music: %s -> %s (%s): wait for downbeat (now ticks %d, bar %d, next %d, ~%d game ticks, variant %s, file %s, vol %d)\n",
           kPhaseName[DM.phase], kPhaseName[target], why,
           ticks, bar, DM.nextBarTicks, DM.waitLeft,
           (DM.phase == DM_DAM) ? kDamVarName[var] : (DM.phase == DM_FAC ? "direct" : (var==1?"from_Eb":var==2?"from_F":"direct")),
           file, DM.vol);
}

static void startBridge(void)
{
    s32 volTrack;
    if (DM.phase == DM_DAM) volTrack = M_DAM;
    else if (DM.phase == DM_FAC) volTrack = M_FACILITY;
    else volTrack = M_FACILITYX;
    if (!musicTrack3PlayRaw(DM.bin, DM.binLen, volTrack)) {
        printf(ARK ": music: Track 3 failed to start %s\n", DM.file ? DM.file : "?");
        DM.st = DM_IDLE;
        return;
    }
    musicTrack3ApplySeqpVol((u16)DM.vol);
    /* fade the outgoing theme and (on Dam) the wind bed over the bridge */
    musicTrack1FadeOut(3.5f);
    if (DM.phase == DM_DAM) musicTrack2FadeOut(14.0f);
    else t2Release(0.5f);   /* 5.2: a door bleed / fallback layer on Track 2 fades, no cut */
    DM.bridgeLeft = bridgeDuration(DM.phase, DM.var);
    DM.bridgeT3Start = musicTrack3GetTicks(); DM.bridgeGameT = 0; DM.nBridge++;
    DM.bridgeLastT3 = DM.bridgeT3Start; DM.bridgeStillT = 0; DM.bridgeStillF = 0;
    DM.st = DM_BRIDGE;
    printf(ARK ": music: bridge start %s on Track 3 at downbeat (src ticks %d, dest %s, %d game ticks, vol %d)\n",
           DM.file, musicTrack1GetTicks(), kPhaseName[DM.pending], DM.bridgeLeft, DM.vol);
}

static void handoff(void)
{
    s32 destTrack, destBar;
    /* 5.2: the bridge's last notes release over 0.15 s under the new theme's downbeat instead of a hard
     * alCSPStop (the click at the Dam -> Facility / X -> Runway seams); the Dam wind bed likewise */
    t3Release(0.15f);
    t2Release(0.3f);
    destBar = 0;
    if (DM.pending == DM_FAC) destTrack = M_FACILITY;
    else if (DM.pending == DM_FACX) destTrack = M_FACILITYX;
    else { destTrack = M_RUNWAY; destBar = 6; }   /* hook docks at loop bar 6, not the intro */
    if (destBar > 0) musicTrack1PlayFromBar(destTrack, destBar);
    else musicTrack1Play(destTrack);
    g_musicXTrack1Fade = MUSIC_FADESTATE_UNSET;
    musicTrack1ApplySeqpVol((u16)DM.vol);
    musicTrack1FadeIn(0.3f, (u16)DM.vol);
    if (DM.pending == DM_FACX) DM.nFacX++;
    else if (DM.pending == DM_RUN) DM.nRun++;
    printf(ARK ": music: handoff on downbeat -> %s (track %d bar %d, vol %d, bridge tail released over 0.15 s, no gap / no double-play)\n",
           kPhaseName[DM.pending], destTrack, destBar, DM.vol);
    DM.phase = DM.pending;
    DM.st = DM_IDLE;
    DM.pending = DM.phase;
    if (DM.queued > DM.phase) {
        s32 q = DM.queued; DM.queued = 0;
        request(q, "queued");
    }
}

/* v0.3: the stock AI's music slot 0 (the level's X track; in the merged level that would be Dam X):
 *   Facility (Ourumov holds 006 in the bottling room, stock list 0x417) -> the Facility X bridge, as stock Facility
 *   Runway (the aircraft escape, stock list 0x1008) -> Runway X, as stock Runway
 * 1 = consumed (the stock slot stays closed) */
s32 portArkMusicSlot(s32 slot)
{
    if (!portArkLive() || slot != 0) return 0;
    if (DM.phase == DM_RUN || DM.pending == DM_RUN) {
        if (freezeCheck()) { printf(ARK ": music: stock trigger (Runway escape) ignored - death / abort froze the score\n"); return 1; }
        if (DM.runX || DM.st == DM_RUNXOUT) {   /* 5.2: the escape list may fire the slot again - Runway X must not restart */
            DM.nBlocked++;
            printf(ARK ": music: stock trigger (Runway escape) again - Runway X already %s, double trigger blocked\n", DM.runX ? "plays" : "on its way");
            return 1;
        }
        /* 5.2: the stock X switch: the running theme / bridge / bleed fade out over 0.5 s (as set_missionstate does for
         * a level's X track), then Runway X starts on Track 1 - no three-track hard cut */
        musicTrack1FadeOut(0.5f);
        t3Release(0.5f);
        t2Release(0.5f);
        {   s32 cur = (s32)musicTrack1GetVolume(); if (cur > 1000) DM.volSticky = cur;
            DM.vol = cur > 1000 ? cur : (DM.volSticky > 0 ? DM.volSticky : 22936); }
        DM.st = DM_RUNXOUT; DM.queued = 0; DM.waitLeft = 30; DM.pending = DM_RUN;
        printf(ARK ": music: stock trigger (Runway escape, slot 0) -> Runway X after a 0.5 s fade of the running theme\n");
        return 1;
    }
    if (DM.phase == DM_DAM && DM.pending == DM_DAM) {   /* Dam's own slot 0 (its bungee cinema, list 0x412) is not in the merged level */
        printf(ARK ": music: stock slot 0 while in the Dam - ignored (no Dam X in Arkhangelsk)\n");
        return 1;
    }
    if (!s_stockX) printf(ARK ": music: stock trigger (Facility, slot 0: Ourumov holds 006) -> Facility X\n");
    s_stockX = 1;
    return 1;
}

s32 portArkMusicStockX(void) { return s_stockX; }   /* v0.3 arkcheck */
void portArkMusicReset(void)
{
    memset(&DM, 0, sizeof DM); s_stockX = 0; s_leaveRun = 0;
    DM.phase = DM_DAM;
    s_gen++;
}
/* 5.2: lv.c stage unload (restart / abort / death -> title): nothing of the finale score survives the stage */
void portArkMusicUnload(void)
{
    if (DM.st != DM_IDLE || DM.phase != DM_DAM || DM.frozen || DM.paused)
        printf(ARK ": music: stage unload - %s (state %d%s%s) dropped, clean reset\n", kPhaseName[DM.phase], DM.st, DM.frozen ? ", frozen" : "", DM.paused ? ", paused" : "");
    portArkMusicReset();
}
/* death / abort: the stock state machine has gone to mission state 0 (all three players stopped, the death
 * jingle on Track 1) or Bond is dead. From here no queued / pending cue may start (it would play over the
 * death music or into the title); the level reload resets the machine. 1 = frozen */
static s32 freezeCheck(void)
{
    if (DM.frozen) return 1;
    if (get_mission_state() == MISSION_STATE_0 || portArkMusicBondDead()) {
        DM.frozen = 1;
        printf(ARK ": music: %s (mission state %d) - score frozen in %s (state %d, queued %d): no cue until the reload\n",
               portArkMusicBondDead() ? "Bond dead" : "mission state 0 (abort / death)", (s32)get_mission_state(), kPhaseName[DM.phase], DM.st, DM.queued);
        DM.st = DM_IDLE; DM.queued = 0; DM.pending = DM.phase; DM.paused = 0;
        s_leaveRun = s_leaveRun ? 2 : 0;
        return 1;
    }
    return 0;
}
s32 portArkMusicFreezeNow(void) { return portArkLive() ? freezeCheck() : DM.frozen; }
s32 portArkMusicFrozen(void) { return DM.frozen; }
s32 portArkMusicRunX(void) { return DM.runX || DM.st == DM_RUNXOUT; }
/* arkcheck: gen frozen paused st phase queued vol nBeat nFacX nRun nRunX nBridge nBlocked nPause nResume pauseVol3 noBins */
s32 portArkMusicStats(s32 *o, s32 n)
{
    s32 v[17] = { s_gen, DM.frozen, DM.paused, DM.st, DM.phase, DM.queued, DM.vol, DM.nBeat, DM.nFacX, DM.nRun, DM.nRunX, DM.nBridge, DM.nBlocked, DM.nPause, DM.nResume, DM.pauseVol3, DM.noBins };
    s32 i;
    for (i = 0; i < n && i < 17; i++) o[i] = v[i];
    return 17;
}

/* 5.2 watch pause (mp_music.c sub_GAME_7F0C1310 / 1340). The stock pause only knows Track 1 (fade 0.5 s) and the
 * watch music on Track 2: a bridge or the finale beat on Track 3 kept playing under the watch, its bridge clock ran
 * on (the game clock stops, Track 3 did not -> a gap at the handoff), and the resume faded the faded-out source theme
 * on Track 1 back in on top of the beat. Now: Track 3 fades with the watch (0.5 s) and comes back with the stock
 * 1.0 s resume fade, Track 1 stays silent while Track 3 owns the score, the bridge clock is re-synced. */
void portArkMusicPause(s32 on)
{
    s32 owned;
    if (!portArkLive()) return;
    if (on) {
        if (DM.paused || freezeCheck()) return;
        DM.paused = 1; DM.nPause++;
        DM.pauseSt = DM.st; DM.pauseT3 = musicTrack3GetTicks();
        owned = DM.st == DM_BRIDGE || DM.st == DM_BEAT || DM.st == DM_BEATOUT;
        DM.pauseVol3 = 0;
        if (owned && g_musicXTrack3CurrentTrackNum && musicTrack3GetVolume() > 0) {
            DM.pauseVol3 = musicTrack3GetVolume();
            g_musicXTrack3Fade = MUSIC_FADESTATE_UNSET;
            musicTrack3FadeOut(0.5f);
        }
        printf(ARK ": music: watch pause in %s (state %d): Track 3 %s, machine holds\n", kPhaseName[DM.phase], DM.st,
               DM.pauseVol3 ? "fades with the watch (0.5 s)" : "not in use");
        return;
    }
    if (!DM.paused) return;
    DM.paused = 0; DM.nResume++;
    if (freezeCheck()) return;
    owned = DM.st == DM_BRIDGE || DM.st == DM_BEAT || DM.st == DM_BEATOUT;
    if (owned) {
        /* the stock resume just faded Track 1 (the outgoing theme) back in: it must stay out under Track 3 */
        g_musicXTrack1Fade = MUSIC_FADESTATE_UNSET;
        if (g_musicXTrack1CurrentTrackNum && musicTrack1GetVolume() > 0) musicTrack1FadeOut(0.3f);
        else musicTrack1Stop();
        if (DM.pauseVol3 > 0) { g_musicXTrack3Fade = MUSIC_FADESTATE_UNSET; musicTrack3FadeIn(1.0f, (u16)DM.pauseVol3); }
        if (DM.st == DM_BRIDGE && DM.pauseT3 >= 0 && DM.bridgeT3Start >= 0 && DM.pauseT3 > DM.bridgeT3Start && DM.bridgeGameT > 0) {
            s32 t3 = musicTrack3GetTicks(), d = t3 - DM.pauseT3;
            if (d > 0) {   /* Track 3 played on during the watch fade while the game clock stood still */
                s32 g = (s32)((f32)d * (f32)DM.bridgeGameT / (f32)(DM.pauseT3 - DM.bridgeT3Start) + 0.5f);
                DM.bridgeLeft -= g; if (DM.bridgeLeft < 1) DM.bridgeLeft = 1;
                printf(ARK ": music: bridge clock re-synced after the watch (Track 3 +%d ticks = %d game ticks, %d left)\n", d, g, DM.bridgeLeft);
            }
        }
    }
    portArkRtMusicResume();
    printf(ARK ": music: watch resume in %s (state %d): %s\n", kPhaseName[DM.phase], DM.st,
           owned ? "Track 3 back with the 1.0 s resume fade, Track 1 kept silent" : "stock resume (Track 1)");
}

s32 portArkMusicBusy(void)
{
    return portArkLive() && DM.st != DM_IDLE;
}

/* 1 = the dynamic bridges cannot run (a .bin is missing): rt may use its old 2.5 s crossfade */
s32 portArkMusicFallback(void) { return DM.noBins; }
s32 portArkMusicPhase(void) { return DM.phase; }
s32 portArkMusicDropTick(void) { return DM.armedFac ? DM.dropTick : -1; }

void portArkMusicNotifyLayer(s32 layer)
{
    /* layer 2 = Facility, 3 = Runway. The Dam -> Facility switch is NOT taken from the
     * layer any more (v0.2.8): the layer flips to Facility as soon as stan enters shaft 1,
     * a few units under the plate. Only the drop trigger in portArkMusicTick arms it. */
    if (!portArkLive()) return;
    if (layer == 3 && DM.phase == DM_FAC && portArkFacendMusicHold() && !s_leaveRun) {
        s_leaveRun = 1;   /* leaving for the Runway without a hostage moment: out of the beat via Facility X */
        printf(ARK ": music: door 57/58 while the finale holds the score - Facility X on the next beat downbeat, Runway after it\n");
        return;
    }
    if (layer == 3) request(DM_RUN, "door 57/58");
}

/* v0.2.8: a level start that is already inside the Facility (--ark-spawn-gashall) plays the
 * Facility theme directly; keep the phase in sync so Facility X / Runway still follow. */
void portArkMusicStartIn(s32 layer)
{
    if (!portArkLive() || layer != 2 || DM.phase != DM_DAM || DM.st != DM_IDLE) return;
    DM.phase = DM_FAC; DM.pending = DM_FAC; DM.armedFac = 1; DM.dropTick = DM.tick;
    printf(ARK ": music: level starts inside the Facility - phase Facility, no Dam bridge\n");
}

/* v0.3.3c: the finale beat. Starts on the next Facility downbeat once the finale owns the score (alarm /
 * gallery), loops seamlessly on Track 3 (the .bin's own loop 0..6144), and hands off to Facility X on the
 * next beat-loop bar downbeat when Ourumov takes Alec hostage (same 135 BPM, C minor: no seam). */
static void beatRequest(void)
{
    s32 n, ticks;
    if (DM.beatTried) return;
    DM.beatTried = 1;
    n = loadBin(DM_BEAT_FILE, DM.bin, DM_MAX_BIN);
    if (n < 0) { printf(ARK ": music: finale beat missing (%s) - Facility keeps playing until the hostage moment\n", DM_BEAT_FILE); return; }
    DM.binLen = n; DM.file = DM_BEAT_FILE;
    ticks = musicTrack1GetTicks();
    DM.startBar = facBarFromTicks(ticks);
    DM.nextBarTicks = nextBarTicks(ticks);
    {   s32 remain = DM.nextBarTicks - ticks; if (remain < 1) remain = DM_BAR_TICKS;
        DM.waitLeft = (s32)((f32)remain * 60.0f * 60.0f / (384.0f * 120.0f) + 0.5f); if (DM.waitLeft < 1) DM.waitLeft = 1; }
    {   s32 cur = (s32)musicTrack1GetVolume();
        if (cur > 1000) DM.volSticky = cur;
        DM.vol = (cur > 1000) ? cur : (DM.volSticky > 0 ? DM.volSticky : 22936); }
    DM.st = DM_BEATWAIT; DM.pending = DM_FAC;
    printf(ARK ": music: finale: Facility -> beat (alarm / gallery): wait for downbeat (now ticks %d, bar %d, next %d, ~%d game ticks, file %s)\n",
           ticks, DM.startBar, DM.nextBarTicks, DM.waitLeft, DM_BEAT_FILE);
}
static void beatStart(void)
{
    if (!musicTrack3PlayRaw(DM.bin, DM.binLen, M_FACILITYX)) { printf(ARK ": music: finale beat failed to start on Track 3\n"); DM.st = DM_IDLE; return; }
    musicTrack3ApplySeqpVol((u16)DM.vol);
    musicTrack1FadeOut(1.5f);
    t2Release(0.5f);
    DM.nBeat++;
    DM.st = DM_BEAT; DM.beatLoops = 0; DM.beatLast = musicTrack3GetTicks(); DM.beatT = 0; DM.beatStartT = DM.tick;
    printf(ARK ": music: finale beat start on Track 3 at the Facility downbeat (loop %d ticks = 4 bars @135, vol %d)\n", DM_BEAT_LOOP, DM.vol);
}
static void beatToX(void)
{
    /* 5.2: the beat releases over 0.25 s under Facility X's first downbeat (same 135 BPM / C minor) instead of
     * a hard stop on the bar line (audible click) */
    t3Release(0.25f);
    t2Release(0.3f);
    musicTrack1Play(M_FACILITYX);
    g_musicXTrack1Fade = MUSIC_FADESTATE_UNSET;
    musicTrack1ApplySeqpVol((u16)DM.vol);
    musicTrack1FadeIn(0.1f, (u16)DM.vol);
    DM.phase = DM_FACX; DM.pending = DM_FACX; DM.armedX = 1; DM.st = DM_IDLE; DM.beatXT = DM.tick;
    DM.nFacX++;
    printf(ARK ": music: finale: hostage -> Facility X on the beat downbeat (after %d beat loop(s), track %d bar 0, vol %d, beat released over 0.25 s)\n",
           DM.beatLoops, M_FACILITYX, DM.vol);
    if (DM.queued > DM.phase) { s32 q = DM.queued; DM.queued = 0; request(q, "queued after the beat"); }
}
/* arkcheck: st 3..5 = beat states; loops; game ticks since the beat started; tick of the X handoff (0 none) */
s32 portArkMusicBeatState(s32 *loops, s32 *sinceStart, s32 *xTick)
{
    if (loops) *loops = DM.beatLoops;
    if (sinceStart) *sinceStart = DM.beatStartT ? DM.tick - DM.beatStartT : -1;
    if (xTick) *xTick = DM.beatXT;
    return DM.st;
}
s32 portArkMusicTickNow(void) { return DM.tick; }

/* dropping: Bond is in the scripted shaft drop and his eye has passed below the plate
 * opening (rt decides). room: stan room (Facility vent = landed). */
void portArkMusicTick(s32 dt, s32 room, s32 hatchOpen, s32 dropping)
{
    (void)hatchOpen;
    if (!portArkLive()) return;
    DM.tick += dt > 0 ? dt : 0;
    if (freezeCheck()) return;   /* 5.2: death / abort - nothing may start over the death jingle or into the title */
    if (DM.paused) return;       /* 5.2: watch pause - the machine holds with the music */
    if (DM.st == DM_RUNXOUT) {
        DM.waitLeft -= dt;
        if (DM.waitLeft <= 0) {
            musicTrack3Stop(); musicTrack2Stop(); musicTrack1Stop();   /* all three are at volume 0 by now */
            musicTrack1Play(M_RUNWAYX);
            g_musicXTrack1Fade = MUSIC_FADESTATE_UNSET;
            musicTrack1ApplySeqpVol((u16)DM.vol);
            DM.phase = DM_RUN; DM.pending = DM_RUN; DM.st = DM_IDLE; DM.runX = 1; DM.nRunX++;
            printf(ARK ": music: Runway X (track %d, vol %d) after the 0.5 s fade - no cut, no restart\n", M_RUNWAYX, DM.vol);
        }
        return;
    }

    /* Triggers, one way only. Dam -> Facility: only the real drop into the vent - never
     * the bungee fall, the ledge, the laser or the plate push. */
    if (!DM.armedFac && (dropping || room == (ARK_F_BASE + 13))) {
        DM.armedFac = 1;
        DM.dropTick = DM.tick;
        request(DM_FAC, dropping ? "Bond drops below the plate into the vent" : "Bond in the Facility vent");
    }
    if (!DM.armedX && DM.phase == DM_FAC && portArkFacendMusicHold() && !portArkFacendHostage() && !s_leaveRun) {
        /* the finale: beat instead of Facility X - from the alarm (or any stock X trigger) or the gallery on */
        if (DM.st == DM_IDLE && !DM.beatTried &&
            (portArkFacendMusicCue() || alarm_timer > 0 || portArkGasReleased() || portArkSceneAlecCaught() || s_stockX))
            beatRequest();
    } else if (!DM.armedX && DM.phase == DM_FAC && (DM.st == DM_BEAT || DM.st == DM_BEATWAIT)) {
        /* the hostage moment: out of the beat on its next bar downbeat */
        DM.armedX = 1;
        if (DM.st == DM_BEATWAIT) { DM.st = DM_IDLE; request(DM_FACX, "hostage before the beat started"); }
        else {
            s32 t3 = musicTrack3GetTicks(), rel = t3 >= 0 ? t3 - DM.beatLast : 0, in = rel % DM_BEAT_LOOP;
            s32 nb = ((in / DM_BAR_TICKS) + 1) * DM_BAR_TICKS, remain = nb - in;
            DM.beatNext = t3 >= 0 ? rel / DM_BAR_TICKS : -1;   /* the bar we are in; hand off when it changes */
            DM.waitLeft = (s32)((f32)remain * 60.0f * 60.0f / (384.0f * 135.0f) + 0.5f); if (DM.waitLeft < 1) DM.waitLeft = 1;
            DM.st = DM_BEATOUT;
            printf(ARK ": music: finale: Ourumov takes Alec hostage -> Facility X at the next beat downbeat (beat ticks %d, next %d, ~%d game ticks)\n", in, nb, DM.waitLeft);
        }
    } else if (!DM.armedX && DM.phase >= DM_FAC && !portArkFacendMusicHold()) {
        if (alarm_timer > 0 || portArkGasReleased() || portArkSceneAlecCaught() || s_stockX) {
            DM.armedX = 1;
            request(DM_FACX, s_stockX ? "stock trigger (Ourumov holds 006)" : alarm_timer > 0 ? "alarm" : portArkSceneAlecCaught() ? "alec caught" : "tank destroyed / escape start");
        }
    }
    if (!DM.armedX && DM.phase == DM_FAC && DM.st == DM_IDLE && portArkFacendMusicHold() && (portArkFacendHostage() || s_leaveRun)) {
        DM.armedX = 1;
        request(DM_FACX, s_leaveRun ? "door 57/58 without a hostage moment" : "Ourumov takes Alec hostage");
    }
    if (s_leaveRun == 1 && DM.phase == DM_FACX && DM.st == DM_IDLE) { s_leaveRun = 2; request(DM_RUN, "door 57/58 (after the finale beat)"); }
    /* Runway is armed by NotifyLayer(3) when crossing door 57/58. */

    if (DM.st == DM_WAIT) {
        s32 t = musicTrack1GetTicks();
        s32 barNow = (DM.phase == DM_DAM) ? damBarFromTicks(t) : (DM.phase == DM_FAC) ? facBarFromTicks(t) : xBarFromTicks(t);
        DM.waitLeft -= dt;
        if (t >= DM.nextBarTicks || barNow != DM.startBar || DM.waitLeft <= 0) {
            printf(ARK ": music: downbeat reached (ticks %d -> %d, bar %d -> %d, waitLeft %d)\n",
                   /* start ticks unknown; log current */ t, t, DM.startBar, barNow, DM.waitLeft);
            startBridge();
        }
    } else if (DM.st == DM_BEATWAIT) {
        s32 t = musicTrack1GetTicks();
        DM.waitLeft -= dt;
        if (t >= DM.nextBarTicks || facBarFromTicks(t) != DM.startBar || DM.waitLeft <= 0) beatStart();
    } else if (DM.st == DM_BEAT || DM.st == DM_BEATOUT) {
        s32 t3 = musicTrack3GetTicks();
        DM.beatT += dt;
        /* the cseq tick counter keeps counting through the loop event: a loop pass = 6144 ticks played */
        if (t3 >= 0 && DM.beatLast >= 0 && (t3 - DM.beatLast) / DM_BEAT_LOOP > DM.beatLoops) {
            DM.beatLoops = (t3 - DM.beatLast) / DM_BEAT_LOOP;
            printf(ARK ": music: finale beat loop %d (Track 3 ticks %d since the start tick %d, %.2f s)\n", DM.beatLoops, t3 - DM.beatLast, DM.beatLast, DM.beatT / 60.0f);
        }
        if ((DM.beatT % 300) < (dt > 0 ? dt : 1))
            printf(ARK ": music: finale beat running %.1f s, Track 3 ticks %d, loops %d, vol3=%u\n", DM.beatT / 60.0f, t3, DM.beatLoops, (unsigned)musicTrack3GetVolume());
        if (DM.st == DM_BEATOUT) {
            DM.waitLeft -= dt;
            if ((t3 >= 0 && DM.beatNext >= 0 && (t3 - DM.beatLast) / DM_BAR_TICKS != DM.beatNext) || DM.waitLeft <= 0) beatToX();
        }
    } else if (DM.st == DM_BRIDGE) {
        s32 t3 = musicTrack3GetTicks(), rel = (t3 >= 0 && DM.bridgeT3Start >= 0) ? t3 - DM.bridgeT3Start : -1;
        DM.bridgeLeft -= dt;
        DM.bridgeGameT += dt;
        if ((DM.bridgeLeft % 30) == 0) {
            printf(ARK ": music: bridge %s running, %d ticks left, vol1=%u vol3=%u, Track 3 ticks %d\n",
                   DM.file ? DM.file : "?", DM.bridgeLeft,
                   (unsigned)musicTrack1GetVolume(), (unsigned)musicTrack3GetVolume(), rel);
        }
        /* 5.2: the bridge .bin ends on the destination's downbeat (its last bar line); the old game-tick estimate
         * (bridgeDuration) ran up to ~1.5 s past it - a silent dead gap before the new theme. Hand off as soon
         * as the Track-3 sequence has reached its end (the cseq player went AL_STOPPED on the end-of-track event, the
         * tick counter stands), or its ticks stood still 0.3 s. The game-tick estimate stays as the fallback (dummy audio). */
        if (t3 >= 0 && t3 == DM.bridgeLastT3 && rel >= DM_BAR_TICKS) { DM.bridgeStillT += dt; DM.bridgeStillF++; }
        else { DM.bridgeStillT = 0; DM.bridgeStillF = 0; }
        DM.bridgeLastT3 = t3;
        if (rel >= DM_BAR_TICKS && DM.bridgeStillF >= 1 &&
            ((g_musicXTrack3SeqPlayer && alCSPGetState(g_musicXTrack3SeqPlayer) == AL_STOPPED) || (DM.bridgeStillT >= 18 && DM.bridgeStillF >= 4))) {
            printf(ARK ": music: bridge %s sequence ended at Track 3 ticks %d (%d bars) - handoff now, %d game ticks before the estimate\n",
                   DM.file ? DM.file : "?", rel, rel / DM_BAR_TICKS, DM.bridgeLeft);
            handoff();
        } else if (DM.bridgeLeft <= 0) handoff();
    }
}

/* v0.2.12 console teleports (ark_bungee / ark_gashall). Rudi: "die musik soll ganz normal weiterlaufen, nicht
 * resetten". v0.2.8 stopped all three tracks and restarted the theme from bar 0 on every teleport. Now nothing is
 * stopped or restarted:
 *  - already in (or on the way to) that section's theme: it simply keeps playing; on the Dam the drop trigger is
 *    re-armed so the Dam -> Facility bridge still comes with the real drop;
 *  - Dam theme and ark_gashall (Facility): the normal quantized 8-bar bridge to Facility on the next downbeat
 *    (without the bridge .bins the layer crossfade in port_ark_rt.c setLayer does it);
 *  - a later theme (Facility / Facility X / Runway) and ark_bungee (Dam): the score is one-way, so the running
 *    theme just continues - no jump back, no restart. */
void portArkMusicJumpTo(s32 layer)
{
    s32 want = layer == 2 ? DM_FAC : DM_DAM;
    if (!portArkLive()) return;
    if (want == DM_DAM) {
        if (DM.phase == DM_DAM && DM.st == DM_IDLE) {
            DM.armedFac = 0;
            printf(ARK ": music: console teleport -> Dam theme keeps playing (ticks %d, drop trigger re-armed)\n", musicTrack1GetTicks());
        } else
            printf(ARK ": music: console teleport to the Dam - %s keeps playing (one-way score, no restart)\n", kPhaseName[DM.st == DM_IDLE ? DM.phase : DM.pending]);
        return;
    }
    if (DM.phase >= DM_FAC || (DM.st != DM_IDLE && DM.pending >= DM_FAC)) {
        DM.armedFac = 1;
        printf(ARK ": music: console teleport -> %s keeps playing (no restart)\n", kPhaseName[DM.st == DM_IDLE ? DM.phase : DM.pending]);
        return;
    }
    DM.armedFac = 1; DM.dropTick = DM.tick;
    request(DM_FAC, "console ark_gashall");
    if (DM.st == DM_IDLE)
        printf(ARK ": music: console teleport -> Facility via the layer crossfade (no bridge bins), Dam theme not restarted\n");
}
