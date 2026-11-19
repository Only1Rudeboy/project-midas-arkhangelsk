/*
 * SurBunk native v4.4: the objectives one by one, with radio calls from M and Q.
 *
 * - An on-screen objective list (upper left, under the top text box) shows only the OPEN objectives (letters as in the
 *   watch, difficulty filtered). The pause watch keeps the stock full list.
 * - When an objective is completed (or failed), Bond first gets a radio call: the watch static crackle plus the stock
 *   top text box ("M: ..." / "Q: ..."), then the list updates: the objective shows green (red if failed) with the stock
 *   bottom line "OBJECTIVE X: COMPLETED", then it disappears from the list.
 * - One call at a time: events queue (each objective at most once, no duplicates when several finish together), a call
 *   only starts when the top text box is free and Bond is in first person outside the watch.
 * - At level start (after the heli intro) a first call introduces the list; when all are done a last call sends Bond to
 *   the extraction (the helipad).
 * Runtime only (port code); all texts English. GE_SBOBJ=0 turns it off (stock behaviour).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ultra64.h>
#include "bondtypes.h"
#include "bondconstants.h"
#include "game/lv.h"
#include "game/player.h"
#include "game/bondview.h"
#include "game/textrelated.h"
#include "game/objective_status.h"
#include "snd.h"
#include "fr.h"
#include "game/language.h"
#include "assets/obseg/text/LmiscE.h"

#define SO "surbunk obj"
#define SO_MAX 10
#define EV_START 100
#define EV_ALL 101
#define HI_GREEN 90
#define HI_FADE 30
static s32 envf_obj(const char *k, s32 d) { const char *v = getenv(k); return v && *v ? (s32)strtol(v, NULL, 0) : d; }

extern struct ALBankAlt_s *g_musicSfxBufferPtr;
extern s32 portSurbunkNativeLive(void);
extern s32 lvlGetCurrentStageToLoad(void);
extern s32 getPlayerCount(void);
extern OBJECTIVESTATUS get_status_of_objective(s32 n);
extern s32 get_difficulty_for_objective(s32 n);
extern s32 objectiveGetCount(void);
extern u8 *get_text_for_objective(int objectiveIndex);
extern void hudmsgTopShow(char *text);
extern void hudmsgBottomShow(char *text);
extern s32 display_upper_text_window;
extern s32 upper_text_window_timer;
extern enum CAMERAMODE g_CameraMode;
extern void portS1B1CheckObjShot(const char *name);   /* box test harness (no-op when it is off) */

/* the calls: [objective] = completion line; who speaks is part of the text */
static const char *const kDone[9] = {
    "Q: Dish is down. Nobody on the surface can call for help now.",
    "M: That's the safe key. The building plans are in that safe.",
    "M: We have the plans. Now we know the layout down there.",
    "M: You're inside, 007. Follow the tunnel down - and mind that sentry gun.",
    "Q: All their cameras are dead. They're blind down there, 007.",
    "Q: Copy made, original back in place. They'll never know.",
    "M: The computer is awake. Now get that data out.",
    "Q: The data thief did its job. Every last file, copied.",
    "M: Main screen photographed. That's the picture we needed.",
};
/* v4.4.1: short labels for the compact on-screen list (the watch keeps the full stock texts) */
static const char *const kShort[9] = {
    "Power down the dish", "Get the safe key", "Steal building plans", "Enter via vent tower", "Disable cameras",
    "Swap GoldenEye key", "Activate computer", "Download data", "Photograph screen",
};
static const char *shortText(s32 i) { return i >= 0 && i < 9 ? kShort[i] : (const char *)get_text_for_objective(i); }
#define LIST_SCALE 0.6f
static const char kStart[] = "M: Your objectives are on screen, 007. We'll be on this channel.";
static const char kAll[] = "M: That's everything, 007. Get to the helipad for extraction.";
static const char kFail[] = "M: We've lost that one, 007. Finish what you can and get out.";

enum { PH_WAIT, PH_IDLE, PH_RADIO, PH_LIST };
static struct
{
    s32 on, ph, t, fpT, clock;
    s32 known[SO_MAX], announced[SO_MAX], removed[SO_MAX], letter[SO_MAX], n;
    s32 q[24], qn;
    s32 ev, hi, hiFailed, listT, listShown, allQueued, started;
    s32 radios, radioStart, lastListStart, overlaps, dups, wide;
    char text[200];
    s32 shotsDone, crackles, listOn, hudBox[4], hudBad, hudFrames, hudHidden;
    s32 said[SO_MAX + 2];          /* calls per event: [SO_MAX] start, [SO_MAX+1] all done */
} O;

static s32 applicable(s32 i) { return get_difficulty_for_objective(i) <= lvlGetSelectedDifficulty(); }

void portSurbunkObjReset(void)
{
    __builtin_memset(&O, 0, sizeof O);
    O.hi = -1;
    O.lastListStart = -100000;
    O.on = !(getenv("GE_SBOBJ") && getenv("GE_SBOBJ")[0] == '0');
}
static s32 active(void)
{
    return O.on && portSurbunkNativeLive() && lvlGetCurrentStageToLoad() == LEVELID_SURFACE && getPlayerCount() == 1;
}
/* objective_status.c: the stock bottom line comes from us, after the call */
s32 portSurbunkObjQuiet(void) { return active() && O.started; }

/* word wrap to the top box's width (the box is as wide as the screen, text from x 30) */
static void wrap(const char *src, char *dst, s32 cap)
{
    s32 maxw = viGetViewLeft() + viGetViewWidth() - 0x1e - 10, o = 0, lineStart = 0, lastSpace = -1;
    for (s32 i = 0; src[i] && o < cap - 2; i++)
    {
        char tmp[200];
        s32 w = 0, h = 0, len;
        dst[o++] = src[i];
        if (src[i] == ' ') lastSpace = o - 1;
        len = o - lineStart;
        if (len >= (s32)sizeof tmp) len = sizeof tmp - 1;
        memcpy(tmp, dst + lineStart, len); tmp[len] = '\0';
        textMeasure(&h, &w, tmp, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        if (w > maxw && lastSpace > lineStart) { dst[lastSpace] = '\n'; lineStart = lastSpace + 1; lastSpace = -1; }
    }
    dst[o++] = '\n';
    dst[o] = '\0';
}
static s32 textWidest(const char *s)
{   /* widest line of a wrapped text */
    char tmp[200];
    s32 best = 0, k = 0;
    for (s32 i = 0;; i++)
    {
        if (s[i] == '\n' || s[i] == '\0')
        {
            s32 w = 0, h = 0;
            tmp[k] = '\0';
            textMeasure(&h, &w, tmp, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
            if (w > best) best = w;
            k = 0;
            if (!s[i]) break;
        }
        else if (k < (s32)sizeof tmp - 1) tmp[k++] = s[i];
    }
    return best;
}
static void enqueue(s32 ev)
{
    for (s32 k = 0; k < O.qn; k++) if (O.q[k] == ev) { O.dups++; printf(SO ": event %d already queued (not repeated)\n", ev); return; }
    if (O.qn < (s32)(sizeof O.q / sizeof O.q[0])) O.q[O.qn++] = ev;
}
static s32 bondFree(void)
{
    return g_CurrentPlayer && g_CurrentPlayer->prop && !g_CurrentPlayer->bonddead && g_CameraMode == CAMERAMODE_FP
        && g_CurrentPlayer->watch_animation_state == 0;
}
static void shotName(const char *what, s32 ev)
{
    char n[48];
    if (ev == EV_START) snprintf(n, sizeof n, "obj_%s_start", what);
    else if (ev == EV_ALL) snprintf(n, sizeof n, "obj_%s_all", what);
    else snprintf(n, sizeof n, "obj_%s_%c", what, 'a' + O.letter[ev]);
    portS1B1CheckObjShot(n);
}

void portSurbunkObjTick(void)
{
    s32 n, dt = g_ClockTimer > 0 ? g_ClockTimer : 0, open = 0;
    if (!active()) return;
    O.clock += dt;
    n = objectiveGetCount();
    if (n > SO_MAX) n = SO_MAX;
    O.n = n;
    if (O.ph == PH_WAIT)
    {   /* the list starts once Bond has control after the intro */
        if (g_CameraMode == CAMERAMODE_FP) O.fpT += dt;
        if (O.fpT < 150) return;
        for (s32 i = 0, l = 0; i < n; i++)
        {
            O.known[i] = get_status_of_objective(i);
            O.letter[i] = l; if (applicable(i)) l++;
            O.removed[i] = O.known[i] != OBJECTIVESTATUS_INCOMPLETE;   /* (none at the start) */
            O.announced[i] = O.removed[i];
        }
        O.started = 1;
        enqueue(EV_START);
        O.ph = PH_IDLE;
        printf(SO ": on, %d objectives (%d for this difficulty)\n", n, O.letter[n - 1] + applicable(n - 1));
        for (s32 i = 0; i < 12; i++)
        {
            char b[200];
            const char *src = i < 9 ? kDone[i] : i == 9 ? kStart : i == 10 ? kAll : kFail;
            s32 lines = 0;
            wrap(src, b, sizeof b);
            for (const char *c = b; *c; c++) lines += *c == '\n';
            if (textWidest(b) > viGetViewLeft() + viGetViewWidth() - 0x1e - 10 || lines > 2) { O.wide++; printf(SO ": text %d too wide or %d lines\n", i, lines); }
        }
    }
    /* status changes -> events (each objective once) */
    for (s32 i = 0; i < n; i++)
    {
        s32 st = get_status_of_objective(i);
        if (!applicable(i)) continue;
        if (st != OBJECTIVESTATUS_COMPLETE) open++;
        if (st == O.known[i]) continue;
        printf(SO ": objective %c status %d -> %d (t %d)\n", 'A' + O.letter[i], O.known[i], st, O.clock);
        O.known[i] = st;
        if (st != OBJECTIVESTATUS_INCOMPLETE && !O.announced[i]) { O.announced[i] = 1; enqueue(i); }
        else if (st != OBJECTIVESTATUS_INCOMPLETE) { O.dups++; printf(SO ": objective %c again (already announced, no second call)\n", 'A' + O.letter[i]); }
        else if (O.removed[i]) { O.removed[i] = 0; printf(SO ": objective %c open again: back in the list\n", 'A' + O.letter[i]); }
    }
    if (!open && !O.allQueued) { O.allQueued = 1; enqueue(EV_ALL); }

    if (O.listT > 0) O.listT -= dt;
    switch (O.ph)
    {
    case PH_IDLE:
        if (!O.qn || !bondFree() || display_upper_text_window != 0) break;
        O.ev = O.q[0];
        for (s32 k = 1; k < O.qn; k++) O.q[k - 1] = O.q[k];
        O.qn--;
        {
            const char *src = O.ev == EV_START ? kStart : O.ev == EV_ALL ? kAll
                            : O.known[O.ev] == OBJECTIVESTATUS_FAILED ? kFail : (O.ev < 9 ? kDone[O.ev] : kFail);
            wrap(src, O.text, sizeof O.text);
        }
        if (O.clock < O.lastListStart) O.overlaps++;
        {   /* the crackle: the watch static (sfx 236), its sound state logged for the box test */
            ALSoundState *ss = sndPlaySfx(g_musicSfxBufferPtr, WATCH_STATIC_SFX, NULL);
            O.crackles += ss != NULL;
            printf(SO ": crackle sfx %d %s\n", WATCH_STATIC_SFX, ss ? "playing" : "NOT started");
        }
        hudmsgTopShow(O.text);
        O.said[O.ev == EV_START ? SO_MAX : O.ev == EV_ALL ? SO_MAX + 1 : O.ev]++;
        O.radios++; O.radioStart = O.clock; O.ph = PH_RADIO; O.t = 0; O.shotsDone = 0;
        O.listT = 0;   /* the list waits for the call */
        printf(SO ": radio %d (event %d) at t %d: %s", O.radios, O.ev, O.clock, O.text);
        break;
    case PH_RADIO:
        O.t += dt;
        if (O.t >= 45 && !(O.shotsDone & 1)) { O.shotsDone |= 1; shotName("radio", O.ev); }
        if (O.t < 30 || (display_upper_text_window != 0 && O.t < 900)) break;
        printf(SO ": radio %d over after %d ticks\n", O.radios, O.t);
        O.ph = PH_LIST; O.t = 0; O.lastListStart = O.clock;
        if (O.ev == EV_ALL) { O.ph = PH_IDLE; break; }
        if (O.ev < SO_MAX)
        {
            char b[64];
            O.hi = O.ev; O.hiFailed = O.known[O.ev] == OBJECTIVESTATUS_FAILED;
            snprintf(b, sizeof b, "%s %c: %s", langGet(getStringID(LMISC, MISC_STR_2C_OBJECTIVE)), 'a' + O.letter[O.ev],
                     langGet(getStringID(LMISC, (O.hiFailed ? MISC_STR_2F_FAILED_LF : MISC_STR_2D_COMPLETED_LF))));
            hudmsgBottomShow(b);
        }
        O.listT = 1;
        break;
    case PH_LIST:
        /* v4.4.1: the list stays on screen (top right); the finished objective is green (red: failed) for HI_GREEN
         * ticks (1.5 s), fades over HI_FADE and leaves the list (the rows below move up) */
        O.t += dt;
        if (O.ev == EV_START)
        {
            O.listOn = 1;
            if (O.t >= 60 && !(O.shotsDone & 2)) { O.shotsDone |= 2; shotName("list", O.ev); }
            if (O.t >= 90) { O.ph = PH_IDLE; }
            break;
        }
        if (O.t >= 45 && !(O.shotsDone & 2)) { O.shotsDone |= 2; shotName("list_before", O.ev); }
        if (O.t >= HI_GREEN + HI_FADE && O.hi >= 0) { O.removed[O.hi] = 1; O.hi = -1; printf(SO ": objective %c off the list\n", 'A' + O.letter[O.ev]); }
        if (O.t >= HI_GREEN + HI_FADE + 30 && !(O.shotsDone & 4)) { O.shotsDone |= 4; shotName("list_after", O.ev); }
        if (O.t >= HI_GREEN + HI_FADE + 40) O.ph = PH_IDLE;
        break;
    }
}

/* bondview2.c HUD, after the top text box. v4.4.1 (Rudi 05:41 "Liste verdeckt die Bildmitte"): a compact list of the
 * OPEN objectives in the top right corner, under the (full width, max 2 lines) radio box, small font (Zurich, the top
 * box's), a light narrow strip behind it; on screen while objectives are open, Bond in first person and not in the
 * watch / pause; gone when all are done. */
static s32 hudGeom(s32 *x1, s32 *y0, s32 *lh)
{
    s32 h = 0, w = 0;
    (void)w;
    h = 2 * 11;                     /* the radio box: two lines at most, 11 px pitch (Zurich), from y 13 */
    *lh = 11;
    *y0 = viGetViewTop() + 0xd + h + 6;
    *x1 = viGetViewLeft() + viGetViewWidth() - 10;
    return h;
}
extern s16 viGetViewHeight(void);
extern f32 portTextScaleGet(void);
static s32 hudVisible(void)
{
    return active() && O.started && O.listOn && bondFree() && !g_CurrentPlayer->pausing_flag && g_CurrentPlayer->mpmenuon == 0
        && g_CurrentPlayer->healthshowtime < 0;   /* the health / armour arcs (after a hit) reach up into the corner */
}
Gfx *portSurbunkObjHud(Gfx *gdl)
{
    s32 x, y, x0, y0, x1, y1, rows = 0, widest = 0, h = 0, w = 0, lh;
    char line[120];
    if (!hudVisible()) { if (active() && O.listOn && g_CurrentPlayer && (g_CurrentPlayer->watch_animation_state || g_CurrentPlayer->pausing_flag || g_CurrentPlayer->healthshowtime >= 0)) O.hudHidden++; return gdl; }
    hudGeom(&x1, &y0, &lh);
    portTextScale(envf_obj("GE_SBOBJ_SCALE100", (s32)(LIST_SCALE * 100)) / 100.0f);
    lh = (s32)(11.0f * portTextScaleGet() + 0.99f);   /* the top box's line pitch (11), scaled */
    for (s32 i = 0; i < O.n; i++)
    {
        if (!applicable(i) || (O.removed[i] && i != O.hi)) continue;
        snprintf(line, sizeof line, "%c  %s", 'A' + O.letter[i], shortText(i));
        textMeasure(&h, &w, line, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        if (w > widest) widest = w;
        rows++;
    }
    if (!rows) { portTextScale(1.0f); return gdl; }
    x0 = x1 - widest - 8;
    y1 = y0 + rows * lh + 4;
    if (x0 != O.hudBox[0] || y1 != O.hudBox[3])
    {   /* the crosshair zone (the middle quarter: x0 right of centre + 1/8 width) must stay free; logged on every size change */
        s32 cx = viGetViewLeft() + viGetViewWidth() / 2, bad = x0 < cx + viGetViewWidth() / 8;
        O.hudBad += bad;
        printf(SO ": list box %d,%d-%d,%d (%d rows, line %d) view %d+%d x %d+%d%s\n", x0, y0, x1, y1, rows, lh,
               viGetViewLeft(), viGetViewWidth(), viGetViewTop(), viGetViewHeight(), bad ? " - INTO THE MIDDLE" : "");
    }
    O.hudBox[0] = x0; O.hudBox[1] = y0; O.hudBox[2] = x1; O.hudBox[3] = y1;
    O.hudFrames++;
    gdl = microcode_constructor(gdl);
    gdl = microcode_constructor_related_to_menus(gdl, x0, y0, x1, y1, envf_obj("GE_SBOBJ_BG", 0x48));   /* light strip */
    y = y0 + 2;
    for (s32 i = 0; i < O.n; i++)
    {
        u32 col = 0xE8E8E8E0, a;
        if (!applicable(i) || (O.removed[i] && i != O.hi)) continue;
        if (i == O.hi)
        {
            col = O.hiFailed ? 0xFF5040FF : 0x50FF50FF;
            if (O.ph == PH_LIST && O.t > HI_GREEN) { a = O.t >= HI_GREEN + HI_FADE ? 0 : 255 - 255 * (O.t - HI_GREEN) / HI_FADE; col = (col & 0xFFFFFF00) | a; }
        }
        snprintf(line, sizeof line, "%c  %s", 'A' + O.letter[i], shortText(i));
        textMeasure(&h, &w, line, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        x = x1 - 4 - w;   /* right aligned */
        { s32 yy = y; gdl = textRender(gdl, &x, &yy, line, ptrFontZurichBoldChars, ptrFontZurichBold, col, viGetX(), viGetY(), 0, 0); }
        y += lh;
    }
    portTextScale(1.0f);
    return combiner_bayer_lod_perspective(gdl);
}

/* the box test: the calls made, duplicates, overlaps, too wide texts, events still waiting */
s32 portSurbunkObjCrackles(void) { return O.crackles; }
void portSurbunkObjHudStats(s32 *frames, s32 *bad, s32 *hidden) { *frames = O.hudFrames; *bad = O.hudBad; *hidden = O.hudHidden; }
void portSurbunkObjAudit(s32 *radios, s32 *dups, s32 *overlaps, s32 *wide, s32 *pending, s32 *announced)
{
    s32 a = 0;
    for (s32 i = 0; i < O.n; i++) a += O.said[i] > 0 && applicable(i);
    s32 d = 0;
    for (s32 k = 0; k < SO_MAX + 2; k++) d += O.said[k] > 1;
    *radios = O.radios; *dups = d; *overlaps = O.overlaps; *wide = O.wide; *pending = O.qn + (O.ph == PH_RADIO); *announced = a;
}
